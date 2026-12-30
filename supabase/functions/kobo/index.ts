// Atril as a Kobo's store: a Kobo whose eReader.conf has
//   [OneStoreServices] api_endpoint=https://<project>.supabase.co/functions/v1/kobo/<token>
// gets the Atril library over Wi-Fi (as KEPUBs, client/src/book/kepub.ts) and
// syncs its reading place, status and reading time with every other device.
// The protocol is Kobo's store API as reverse-engineered by Calibre-Web.
//
//   GET  v1/initialization        Kobo's own resource list, with the library pointing here
//   GET  v1/library/sync          new/changed/removed books and places from other devices
//   GET  v1/library/<id>/metadata
//   GET  v1/library/<id>/state    PUT: the device's place, status and reading minutes
//   DELETE v1/library/<id>        removed on the device: not offered again
//   GET  download/<id>            the KEPUB
//   GET  <id>/<w>/<h>/.../image.jpg  the cover
//
// And for Atril's own interface on the Kobo (kobo/, optional), which Kobo's program knows nothing of:
//
//   POST atril                    all it and Atril have to tell each other (addon.ts)
//   GET  atril/package            its newest version, from this repo's last release
//
// Sign-in, dictionaries and highlights ("reading services") stay Kobo's.
// Deployed with verify_jwt off (the device sends no Supabase token); the token
// in the path is the credential, kept hashed in kobo_devices. This is the one
// place that uses the service role: every query below is limited to the
// token's user. Requests are logged in kobo_log (no token; reading-state bodies
// as sent; the time to answer, ms).
//
// Speed: every request reads what it needs in one go (parallel queries), then
// writes in one go; a device's own lookups are cached in the instance.

import {
  colorOf, CONTRACT, counts, elsewhere, fractionOf, highlightFrom, thisMonday, type Left, markFor, PACE_DAYS, type Package, paceOf, readPackage, readTalk, type Since,
  type Summary, summaryOf, type Timed, wordsKept, type Stated,
} from './addon.ts'
import {
  type AtrilBook, type AtrilPosition, deviceTime, entitlement, type KepubMap, type KoboState, type Manifest,
  metadata, offerNewer, placeForKobo, placeFromKobo, readCursor, readingState, removedEntitlement, replacedOnDevice, samePlace, seriesNumbers, START, startOf, statusChange,
  type SyncCursor, takesPlace, tell, toldAfter, wordsBetween, writeCursor, type BookStatus,
} from './logic.ts'

const URL_BASE = Deno.env.get('SUPABASE_URL')!
// The project's secret key: the new-style one when Supabase provides it, else
// the legacy service_role JWT.
function secretKey(): string {
  try {
    const keys = JSON.parse(Deno.env.get('SUPABASE_SECRET_KEYS') ?? '{}') as Record<string, string>
    const k = keys.default ?? Object.values(keys)[0]
    if (k) return k
  } catch { /* not set */ }
  return Deno.env.get('SUPABASE_SERVICE_ROLE_KEY')!
}
const KEY = secretKey()
const KOBO_STORE = 'https://storeapi.kobo.com'
const LIMIT = 100

interface Device { id: string; user_id: string; tag: string }

// ---- Supabase (PostgREST + Storage) with the service role -----------------------

function headers(extra: Record<string, string> = {}): Record<string, string> {
  const h: Record<string, string> = { apikey: KEY, 'Content-Type': 'application/json', ...extra }
  if (KEY.startsWith('eyJ')) h.Authorization = `Bearer ${KEY}`
  return h
}

// deno-lint-ignore no-explicit-any
async function rest<T = any>(path: string, init: RequestInit & { prefer?: string } = {}): Promise<T> {
  const res = await fetch(`${URL_BASE}/rest/v1/${path}`, {
    ...init,
    headers: headers(init.prefer ? { Prefer: init.prefer } : {}),
  })
  if (!res.ok) throw new Error(`${init.method ?? 'GET'} ${path.split('?')[0]}: ${res.status} ${await res.text()}`)
  const text = await res.text()
  return (text ? JSON.parse(text) : null) as T
}

function storage(path: string): Promise<Response> {
  return fetch(`${URL_BASE}/storage/v1/object/library/${path}`, { headers: headers() })
}

const q = encodeURIComponent

// Small per-instance caches: a sync touches the same few books many times, and often at once (hundreds of highlights of ten
// books). What is on its way is shared; what failed is asked for again the next time.
const cache = new Map<string, { at: number; value: Promise<unknown> }>()
function cached<T>(key: string, ms: number, load: () => Promise<T>, good: (value: T) => boolean = () => true): Promise<T> {
  const hit = cache.get(key)
  if (hit && Date.now() - hit.at < ms) return hit.value as Promise<T>
  if (cache.size > 40) cache.clear()
  const value = load(), forget = () => { if (cache.get(key)?.value === value) cache.delete(key) }
  cache.set(key, { at: Date.now(), value })
  value.then(v => { if (!good(v)) forget() }, forget)
  return value
}

// What a book has in the storage: null when it can't be read now.
const fileOf = <T>(key: string, load: () => Promise<T | null>): Promise<T | null> => cached(key, 10 * 60_000, load, v => v !== null)

async function kepubMap(uid: string, book: string): Promise<KepubMap | null> {
  return fileOf(`map:${book}`, async () => {
    const res = await storage(`${uid}/${book}/kepub.json`)
    return res.ok ? await res.json() as KepubMap : null
  })
}

async function manifest(uid: string, book: string): Promise<Manifest | null> {
  return fileOf(`text:${book}`, async () => {
    const res = await storage(`${uid}/${book}/text.json.gz`)
    if (!res.ok || !res.body) return null
    return JSON.parse(await new Response(res.body.pipeThrough(new DecompressionStream('gzip'))).text()) as Manifest
  })
}

// The map and the text kept above belong to one version of the book. True when the book
// has another now (replaced in place): they are dropped, read them again.
const versions = new Map<string, string>()
function replaced(book: { id: string; sha256: string | null }): boolean {
  const now = book.sha256 ?? ''
  const before = versions.get(book.id)
  versions.set(book.id, now)
  if (before === undefined || before === now) return false
  cache.delete(`map:${book.id}`)
  cache.delete(`text:${book.id}`)
  return true
}

async function sha256(s: string): Promise<string> {
  const d = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(s))
  return Array.from(new Uint8Array(d), b => b.toString(16).padStart(2, '0')).join('')
}

// Five minutes: a removed device (its row deleted) stops working within that.
async function deviceFor(token: string): Promise<Device | null> {
  if (!/^[A-Za-z0-9_-]{20,100}$/.test(token)) return null
  return cached(`dev:${token}`, 5 * 60_000, async () => {
    const rows = await rest<{ id: string; user_id: string }[]>(`kobo_devices?select=id,user_id&token_hash=eq.${await sha256(token)}`)
    return rows[0] ? { ...rows[0], tag: `kobo:${rows[0].id.slice(0, 8)}` } : null
  })
}

const BOOK_COLUMNS = 'id,title,author,language,status,added_at,finished_at,updated_at,synced_at,kepub_path,subject,sha256'
type BookRow = AtrilBook & { synced_at: string; kepub_path: string | null; sha256: string | null }

const UUID = /^[0-9a-f-]{36}$/i

async function bookOf(dev: Device, id: string): Promise<BookRow | null> {
  if (!UUID.test(id)) return null
  const rows = await rest<BookRow[]>(`books?select=${BOOK_COLUMNS}&id=eq.${id}&user_id=eq.${dev.user_id}&kepub_path=not.is.null`)
  return rows[0] ?? null
}

// Each book's number in its subject's series (logic.ts, seriesNumbers). Never fails a sync:
// without it the books go as number 1.
function seriesOf(dev: Device): Promise<Map<string, number>> {
  return cached(`series:${dev.user_id}`, 60_000, async () =>
    seriesNumbers(await rest<{ id: string; subject: string | null; added_at: string }[]>(`books?select=id,subject,added_at&user_id=eq.${dev.user_id}&subject=not.is.null`)),
  ).catch(e => { console.error('kobo: series', e); return new Map<string, number>() })
}

type KoboBook = {
  book_id: string; removed: boolean; state: KoboState | null; state_at: string | null; confirmed_at: string | null
  told: string[]; told_at: string | null; has_sha: string | null; resend_at: string | null
  // The id this device knows the book by: the book's own until it is replaced in place,
  // then a new one per version (the device keeps the file of an id it already has).
  kid: string | null
  // The place of another device last handed to it as new (that place's updated_at) and
  // when: offered until it reports after that (logic.ts, offerNewer).
  offered?: string | null; offered_at?: string | null
}

// The book as this device knows it: its ids are the device's (`kid`).
const asKnown = <T extends { id: string }>(b: T, known: KoboBook | undefined): T => known?.kid ? { ...b, id: known.kid } : b

// The book an id from the device stands for; null for the id of a version it should no
// longer have (replaced since). An id that is nothing of this device's is returned as it
// came (a store book: the lookups that follow find nothing). Kept a minute per instance;
// an id it doesn't know (a version handed out by another instance) is looked up again.
type Ids = { byKid: Map<string, string>; replaced: Set<string>; own: Set<string> }
function idsOf(dev: Device): Promise<Ids> {
  return cached(`ids:${dev.id}`, 60_000, async () => {
    const rows = await rest<{ book_id: string; kid: string | null }[]>(`kobo_books?select=book_id,kid&device_id=eq.${dev.id}`)
    return {
      byKid: new Map(rows.filter(r => r.kid).map(r => [r.kid!, r.book_id])),
      replaced: new Set(rows.filter(r => r.kid).map(r => r.book_id)),
      own: new Set(rows.map(r => r.book_id)),
    }
  })
}
// The same, sure to know these ones if the device has them.
async function idsWith(dev: Device, books: string[]): Promise<Ids> {
  const known = await idsOf(dev)
  if (books.every(b => known.own.has(b))) return known
  cache.delete(`ids:${dev.id}`)
  return idsOf(dev)
}
async function bookId(dev: Device, id: string): Promise<string | null> {
  if (!UUID.test(id)) return id
  const find = (k: Ids) => k.byKid.get(id) ?? (k.replaced.has(id) ? null : k.own.has(id) ? id : undefined)
  let found = find(await idsOf(dev))
  if (found === undefined) {
    cache.delete(`ids:${dev.id}`)
    found = find(await idsOf(dev))
  }
  return found === undefined ? id : found
}

// The device showed it has the book: later syncs send it as changed, not new.
// `sha`: the version of the file it downloaded.
async function confirm(dev: Device, book: string, sha: string | null): Promise<void> {
  await rest('kobo_books?on_conflict=device_id,book_id', {
    method: 'POST', prefer: 'resolution=merge-duplicates',
    body: JSON.stringify({ device_id: dev.id, book_id: book, confirmed_at: new Date().toISOString(), has_sha: sha }),
  })
}

async function koboBooks(dev: Device, ids: string[]): Promise<Map<string, KoboBook>> {
  if (!ids.length) return new Map()
  const rows = await rest<KoboBook[]>(`kobo_books?select=book_id,removed,state,state_at,confirmed_at,told,told_at,has_sha,resend_at,kid,offered,offered_at&device_id=eq.${dev.id}&book_id=in.(${ids.join(',')})`)
  return new Map(rows.map(r => [r.book_id, r]))
}

// Reading states handed to the device: remember the statuses it was told, so
// they don't come back as changes made on it (logic.ts, statusChange). One
// write for all of them, only when something changed (a status changed in
// Atril since the device's last report: rare).
function told(dev: Device, handed: { book: string; known: KoboBook | undefined; state: KoboState }[]): Promise<unknown> {
  const rows = handed.flatMap(({ book, known, state }) => {
    const status = state.StatusInfo?.Status
    const before = known?.told ?? []
    const after = status ? tell(before, known?.state?.StatusInfo?.Status, status) : before
    return after === before ? [] : [{ device_id: dev.id, book_id: book, told: after, told_at: new Date().toISOString() }]
  })
  if (!rows.length) return Promise.resolve()
  return rest('kobo_books?on_conflict=device_id,book_id', { method: 'POST', prefer: 'resolution=merge-duplicates', body: JSON.stringify(rows) })
}

async function positionsOf(dev: Device, ids: string[]): Promise<Map<string, AtrilPosition & { book_id: string }>> {
  if (!ids.length) return new Map()
  const rows = await rest<(AtrilPosition & { book_id: string })[]>(`positions?select=book_id,section,sentence,fraction,device,updated_at&user_id=eq.${dev.user_id}&book_id=in.(${ids.join(',')})`)
  return new Map(rows.map(r => [r.book_id, r]))
}

function json(body: unknown, status = 200, extra: Record<string, string> = {}): Response {
  return new Response(JSON.stringify(body), { status, headers: { 'Content-Type': 'application/json; charset=utf-8', ...extra } })
}

// When it was finished. Put back within a day it was a slip, or only a look (Kobo's own interface takes a finished book for one being
// read as soon as a page of it is turned): the date stays.
const finishedAt = (was: { finished_at: string | null; updated_at: string }, status: BookStatus, when: Date) =>
  status === 'to_read' ? null : status === 'finished' && !(was.finished_at && when.getTime() - Date.parse(was.updated_at) < 864e5) ? when.toISOString() : was.finished_at

// Work to finish after answering: at once where Supabase can wait for it, else before.
function behind(work: Promise<unknown>): Promise<unknown> | void {
  // @ts-ignore EdgeRuntime exists on Supabase.
  if (typeof EdgeRuntime === 'undefined') return work
  // @ts-ignore the same
  EdgeRuntime.waitUntil(work)
}

// ---- Initialization ---------------------------------------------------------------

// Used only when Kobo's own list can't be fetched: enough for the library.
const FALLBACK_RESOURCES: Record<string, string> = {
  oauth_host: 'https://oauth.kobo.com',
  dictionary_host: 'https://ereaderfiles.kobo.com',
  userguide_host: 'https://ereaderfiles.kobo.com',
  reading_services_host: 'https://readingservices.kobo.com',
  store_host: 'www.kobo.com',
  kobo_audiobooks_enabled: 'False',
  kobo_subscriptions_enabled: 'False',
  kobo_wishlist_enabled: 'False',
  kobo_superpoints_enabled: 'False',
  kobo_display_price: 'False',
  use_one_store: 'True',
}

async function initialization(req: Request, base: string): Promise<Response> {
  let resources: Record<string, unknown> | null = null
  let why = ''  // why Kobo's own list wasn't used, for the log
  try {
    const fwd = new Headers()
    for (const [k, v] of req.headers) if (k === 'authorization' || k.startsWith('x-kobo-') || k === 'user-agent') fwd.set(k, v)
    const res = await fetch(`${KOBO_STORE}/v1/initialization`, { headers: fwd, signal: AbortSignal.timeout(6000) })
    if (res.ok) resources = (await res.json())?.Resources ?? null
    // Why, as Kobo says it (never the token): whether the device sent one, and the reason
    // in WWW-Authenticate ("invalid_token", "expired"...).
    if (!resources) {
      const reason = (res.headers.get('www-authenticate') ?? '').replace(/\s+/g, ' ').slice(0, 90)
      why = `Kobo answered ${res.status}${fwd.has('authorization') ? '' : ', the device sent no sign-in'}${reason ? ` (${reason})` : ''}`
    }
  } catch (e) {
    why = (e as Error)?.name === 'TimeoutError' ? 'Kobo timed out' : `Kobo unreachable (${(e as Error)?.name ?? 'error'})`
  }
  const local = !resources
  resources ??= { ...FALLBACK_RESOURCES, device_auth: `${base}/v1/auth/device`, device_refresh: `${base}/v1/auth/refresh` }
  Object.assign(resources, {
    library_sync: `${base}/v1/library/sync`,
    library_metadata: `${base}/v1/library/{Ids}/metadata`,
    library_book: `${base}/v1/library/{LibraryItemId}`,
    delete_entitlement: `${base}/v1/library/{Ids}`,
    reading_state: `${base}/v1/library/{Ids}/state`,
    tags: `${base}/v1/library/tags`,
    create_tag: `${base}/v1/library/tags`,
    delete_tag: `${base}/v1/library/tags/{TagId}`,
    rename_tag: `${base}/v1/library/tags/{TagId}`,
    tag_items: `${base}/v1/library/tags/{TagId}/items`,
    delete_tag_items: `${base}/v1/library/tags/{TagId}/items/delete`,
    image_host: base,
    image_url_template: `${base}/{ImageId}/{Width}/{Height}/false/image.jpg`,
    image_url_quality_template: `${base}/{ImageId}/{Width}/{Height}/{Quality}/{IsGreyscale}/image.jpg`,
  })
  return json({ Resources: resources }, 200, { 'x-kobo-apitoken': 'e30=', 'x-atril-resources': local ? `fallback, ${why}` : 'kobo' })
}

// ---- Library sync -----------------------------------------------------------------

async function librarySync(req: Request, dev: Device, base: string): Promise<Response> {
  const cursor: SyncCursor = readCursor(req.headers.get('x-kobo-synctoken')) ?? { ...START }
  const fresh = cursor.books === START.books
  const out: KoboState[] = []
  let more = false

  // The three feeds at once: books, removals, places; and the books taken off this
  // device to send again (a replaced one) that it hasn't downloaded yet.
  const [feed, deleted, moved, waiting] = await Promise.all([
    rest<BookRow[]>(`books?select=${BOOK_COLUMNS}&user_id=eq.${dev.user_id}&kepub_path=not.is.null&synced_at=gt.${q(cursor.books)}&order=synced_at&limit=${LIMIT}`),
    rest<{ book_id: string; synced_at: string }[]>(`deleted_books?select=book_id,synced_at&user_id=eq.${dev.user_id}&synced_at=gt.${q(cursor.deleted)}&order=synced_at&limit=${LIMIT}`),
    rest<(AtrilPosition & { book_id: string; synced_at: string })[]>(`positions?select=book_id,section,sentence,fraction,device,updated_at,synced_at&user_id=eq.${dev.user_id}&synced_at=gt.${q(cursor.positions)}&order=synced_at&limit=${LIMIT}`),
    rest<{ book_id: string }[]>(`kobo_books?select=book_id&device_id=eq.${dev.id}&confirmed_at=is.null&resend_at=not.is.null&removed=is.false&limit=${LIMIT}`),
  ])

  // 1. Books added or changed (title, status, a KEPUB just built), then those waiting.
  if (feed.length === LIMIT) more = true
  const again = waiting.map(w => w.book_id).filter(id => !feed.some(b => b.id === id))
  const books = again.length
    ? [...feed, ...await rest<BookRow[]>(`books?select=${BOOK_COLUMNS}&id=in.(${again.join(',')})&user_id=eq.${dev.user_id}&kepub_path=not.is.null`)]
    : feed
  const ids = books.map(b => b.id)
  const [series, kb, pos, sizes, maps] = await Promise.all([
    ids.length ? seriesOf(dev) : Promise.resolve(new Map<string, number>()),
    koboBooks(dev, ids),
    positionsOf(dev, ids),
    ids.length ? rest<{ book_id: string; bytes: number }[]>('rpc/kobo_kepub_sizes', { method: 'POST', body: JSON.stringify({ uid: dev.user_id }) }) : Promise.resolve([]),
    Promise.all(ids.map(id => kepubMap(dev.user_id, id))),
  ])
  const size = new Map(sizes.map(s => [s.book_id, s.bytes]))
  const sent: string[] = []
  const handed: { book: string; known: KoboBook | undefined; state: KoboState }[] = []
  const inEntitlements = new Set<string>()
  const resend: { book_id: string; kid: string }[] = []
  for (const [k, b] of books.entries()) {
    let known = kb.get(b.id)
    if (known?.removed) continue
    // Replaced in place since the device downloaded it. It keeps the file of an id it
    // has, whatever it is told (changed, or removed and new again: seen 2026-11-10), so
    // the version it has goes as removed and the book comes as a new one under a new id.
    if (known && replacedOnDevice(known, b.sha256)) {
      out.push(removedEntitlement(known.kid ?? b.id, new Date().toISOString()))
      known = { ...known, kid: crypto.randomUUID(), confirmed_at: null, has_sha: null, state: null, told: [] }
      resend.push({ book_id: b.id, kid: known.kid! })
    }
    const map = replaced(b) ? await kepubMap(dev.user_id, b.id) : maps[k]
    const mine = asKnown(b, known)
    const state = readingState(mine, pos.get(b.id) ?? null, map, { state: known?.state ?? null, device: dev.tag })
    out.push({ [known?.confirmed_at ? 'ChangedEntitlement' : 'NewEntitlement']: { BookEntitlement: entitlement(mine), BookMetadata: metadata(mine, base, size.get(b.id) ?? null, series.get(b.id)), ReadingState: state } })
    inEntitlements.add(b.id)
    if (!known) sent.push(b.id)
    handed.push({ book: b.id, known, state })
  }
  if (feed.length) cursor.books = feed[feed.length - 1].synced_at
  if (resend.length) {
    cache.delete(`ids:${dev.id}`)
    const now = new Date().toISOString()
    await rest('kobo_books?on_conflict=device_id,book_id', {
      method: 'POST', prefer: 'resolution=merge-duplicates',
      body: JSON.stringify(resend.map(r => ({ device_id: dev.id, ...r, confirmed_at: null, has_sha: null, state: null, told: [], resend_at: now }))),
    })
  }
  if (sent.length) {
    await rest('kobo_books?on_conflict=device_id,book_id', {
      method: 'POST', prefer: 'resolution=ignore-duplicates',
      body: JSON.stringify(sent.map(book_id => ({ device_id: dev.id, book_id }))),
    })
  }

  // 2. Books removed from the library (a first sync has nothing to remove).
  if (deleted.length === LIMIT) more = true
  // Known gap: a book the device knows by another id (replaced once) and then removed
  // from the library stays on the device: its kobo_books row, with that id, went with it.
  if (!fresh) for (const d of deleted) out.push(removedEntitlement(d.book_id, d.synced_at))
  if (deleted.length) cursor.deleted = deleted[deleted.length - 1].synced_at

  // 3. Places that changed elsewhere (a phone, the PC) in books the Kobo has.
  if (moved.length === LIMIT) more = true
  const others = moved.filter(p => p.device !== dev.tag && !inEntitlements.has(p.book_id))
  if (others.length && !fresh) {
    const ids = others.map(p => p.book_id)
    const [has, rows, maps] = await Promise.all([
      koboBooks(dev, ids),
      rest<BookRow[]>(`books?select=${BOOK_COLUMNS}&id=in.(${ids.join(',')})&user_id=eq.${dev.user_id}&kepub_path=not.is.null`),
      Promise.all(ids.map(id => kepubMap(dev.user_id, id))),
    ])
    const byId = new Map(rows.map(b => [b.id, b]))
    for (const [k, p] of others.entries()) {
      const known = has.get(p.book_id)
      const book = byId.get(p.book_id)
      if (!known || known.removed || !book) continue
      const state = readingState(asKnown(book, known), p, replaced(book) ? await kepubMap(dev.user_id, book.id) : maps[k], { state: known.state, device: dev.tag })
      out.push({ ChangedReadingState: { ReadingState: state } })
      handed.push({ book: book.id, known, state })
    }
  }
  if (moved.length) cursor.positions = moved[moved.length - 1].synced_at
  await told(dev, handed).catch(e => console.error('kobo: told', e))

  const extra: Record<string, string> = { 'x-kobo-synctoken': writeCursor(cursor) }
  if (more) extra['x-kobo-sync'] = 'continue'
  return json(out, 200, extra)
}

// ---- Reading state from the device ------------------------------------------------

function taken(id: string): Response {
  return json({
    RequestResult: 'Success',
    UpdateResults: [{
      EntitlementId: id,
      CurrentBookmarkResult: { Result: 'Success' },
      StatisticsResult: { Result: 'Success' },
      StatusInfoResult: { Result: 'Success' },
    }],
  })
}

type Routed = { res: Response; note?: string; body?: unknown }

// `asked`: the id the device used; `id`: the book it stands for.
// The same id for the same text.
async function idFrom(text: string): Promise<string> {
  const h = Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text))).slice(0, 16), b => b.toString(16).padStart(2, '0')).join('')
  return `${h.slice(0, 8)}-${h.slice(8, 12)}-8${h.slice(13, 16)}-a${h.slice(17, 20)}-${h.slice(20)}`
}

async function putState(req: Request, dev: Device, asked: string): Promise<Routed> {
  const id = await bookId(dev, asked)
  if (!id || !UUID.test(id)) return { res: taken(asked), note: id ? 'not ours' : 'a replaced version: not taken' }
  // Everything this needs, at once (the map and the text are cached).
  // deno-lint-ignore no-explicit-any
  // deno-lint-ignore prefer-const
  let [book, body, kb, map, text, places]: [BookRow | null, any, Map<string, KoboBook>, KepubMap | null, Manifest | null, Map<string, AtrilPosition>] = await Promise.all([
    bookOf(dev, id), req.json().catch(() => null), koboBooks(dev, [id]), kepubMap(dev.user_id, id), manifest(dev.user_id, id),
    positionsOf(dev, [id]),
  ])
  if (!book) return { res: taken(asked), note: 'not ours' }  // a store book, or one removed from Atril
  if (replaced(book)) [map, text] = await Promise.all([kepubMap(dev.user_id, id), manifest(dev.user_id, id)])
  const incoming: KoboState | undefined = body?.ReadingStates?.[0]
  if (!incoming) return { res: json({ error: 'missing ReadingStates' }, 400), body }
  const sent = structuredClone(incoming)
  const known = kb.get(id)
  const previous = known?.state ?? null
  // What a report leaves out stays as it was.
  for (const part of ['Statistics', 'CurrentBookmark', 'StatusInfo']) if (!incoming[part] && previous?.[part]) incoming[part] = previous[part]
  const now = new Date()
  const notes: string[] = []
  const writes: Promise<unknown>[] = []

  const to = map ? placeFromKobo(map, incoming.CurrentBookmark?.Location) : null
  const from = map && previous ? placeFromKobo(map, previous.CurrentBookmark?.Location) : null
  const when = deviceTime(incoming.CurrentBookmark?.LastModified, now) ?? deviceTime(incoming.LastModified, now) ?? now

  const moved = !!to && !samePlace(previous, incoming)
  const current = places.get(id) ?? null
  const place = (p: { section: number; sentence: number; cfi: string }, fraction: number | null, at: Date) =>
    writes.push(rest('positions?on_conflict=book_id', {
      method: 'POST', prefer: 'resolution=merge-duplicates',
      body: JSON.stringify({
        book_id: id, user_id: dev.user_id, cfi: p.cfi, section: p.section, sentence: p.sentence, fraction,
        device: dev.tag, updated_at: at.toISOString(), base: null,
      }),
    }))

  // Status: only a change made on the device, not one Atril told it (`told`).
  // Its time is when it was made there: a status changed in the device's
  // library reaches here at its next sync.
  const told = known?.told ?? []
  const status = statusChange(previous?.StatusInfo?.Status, incoming.StatusInfo?.Status, book.status, moved, told)
  const decided = deviceTime(incoming.StatusInfo?.LastModified, now) ?? now
  // "Por leer" takes the book back to its start, as in the apps (user
  // decision 2026-11-02); not over reading done on another device after it.
  const newerElsewhere = !!current && current.device !== dev.tag && Date.parse(current.updated_at) > decided.getTime()
  const applies = !!status && decided.toISOString() > book.updated_at && !(status === 'to_read' && newerElsewhere)
  if (status && applies) {
    writes.push(rest(`books?id=eq.${id}&user_id=eq.${dev.user_id}`, {
      method: 'PATCH',
      body: JSON.stringify({ status, updated_at: decided.toISOString(), finished_at: finishedAt(book, status, decided) }),
    }))
    notes.push(`status ${status}`)
  } else if (status) notes.push(`status ${status}: older, kept`)
  const start = status === 'to_read' && applies && text ? startOf(text) : null

  // Place: from the start after "Por leer"; else only a real move (not the
  // same place reported again on open/close), and never back past a newer
  // place this device hadn't reached (takesPlace).
  if (start) {
    place(start, 0, decided)
    notes.push(`place ${start.section}.0 (from the start)`)
  } else if (to && moved && !takesPlace(to, from, current, dev.tag)) notes.push(`behind ${current?.section}.${current?.sentence}: kept`)
  else if (to && moved) {
    const cfi = text?.sections.find(s => s.i === to.section)?.sentences[to.sentence]?.c
    if (cfi) {
      const pct = Number(incoming.CurrentBookmark?.ProgressPercent)
      place({ ...to, cfi }, Number.isFinite(pct) ? Math.min(Math.max(pct / 100, 0), 1) : null, when)
      notes.push(`place ${to.section}.${to.sentence}`)
    }
  }

  // Reading time: the minutes the device added since its last report.
  const minutes = Number(incoming.Statistics?.SpentReadingMinutes) || 0
  const before = Number(previous?.Statistics?.SpentReadingMinutes) || 0
  const delta = minutes - before
  if (delta > 0 && delta <= 12 * 60) {
    let words = text && to && from ? wordsBetween(text, from, to) : 0
    if (words > delta * 1000) words = 0  // a jump, not reading
    // Named after the report it goes on from: the device sometimes sends the same one twice at once, and those minutes count once.
    writes.push(rest('reading_sessions?on_conflict=id', {
      method: 'POST', prefer: 'resolution=ignore-duplicates',
      body: JSON.stringify({
        id: await idFrom(`${dev.id}|${asked}|${before}|${previous?.LastModified ?? ''}`), user_id: dev.user_id, book_id: id, kind: 'read', device: dev.tag, device_kind: 'ereader',
        started_at: new Date(when.getTime() - delta * 60_000).toISOString(), ended_at: when.toISOString(),
        seconds: delta * 60, words, pace_words: 0, pace_seconds: 0, updated_at: now.toISOString(),
      }),
    }))
    notes.push(`+${delta} min, ${words} words`)
  }

  // What it was told and has now reported is done; `told` is written only
  // when that changes (a state handed out meanwhile must not be overwritten).
  // A report made after it was told (10 s for the clocks) without it: dropped.
  // A report doesn't show the device has the book while it is being sent again (taken
  // off it minutes ago, not downloaded yet): one still on its way must not stop that.
  const resending = !!known?.resend_at && !known.confirmed_at
  const fresh = applies || !known?.told_at || decided.getTime() > Date.parse(known.told_at) + 10_000
  const left = toldAfter(told, previous?.StatusInfo?.Status, incoming.StatusInfo?.Status, fresh)
  writes.push(rest('kobo_books?on_conflict=device_id,book_id', {
    method: 'POST', prefer: 'resolution=merge-duplicates',
    body: JSON.stringify({
      // state_at: when it last reported a move (or a status that moved the place), the
      // only report that shows it had a place it was offered (logic.ts, hadPlace).
      device_id: dev.id, book_id: id, state: incoming, ...(moved || start ? { state_at: now.toISOString() } : {}),
      ...(resending ? {} : { confirmed_at: now.toISOString() }),
      ...(left === told ? {} : { told: left }),
    }),
  }))
  await Promise.all(writes)
  return { res: taken(asked), note: notes.join('; ') || 'no change', body: sent }
}

// ---- Files --------------------------------------------------------------------------

async function download(dev: Device, asked: string): Promise<Response> {
  const id = await bookId(dev, asked)
  const book = id ? await bookOf(dev, id) : null
  if (!book?.kepub_path) return new Response('not found', { status: 404 })
  const res = await storage(book.kepub_path)
  if (!res.ok || !res.body) return new Response('not found', { status: 404 })
  await confirm(dev, book.id, book.sha256)
  const h = new Headers({ 'Content-Type': 'application/epub+zip', 'Content-Disposition': 'attachment; filename="book.kepub.epub"' })
  const len = res.headers.get('content-length')
  if (len) h.set('Content-Length', len)
  return new Response(res.body, { headers: h })
}

async function cover(dev: Device, id: string): Promise<Response> {
  if (!/^[0-9a-f-]{36}$/i.test(id)) return new Response('not found', { status: 404 })
  const res = await storage(`${dev.user_id}/${id}/cover.jpg`)
  if (!res.ok || !res.body) return new Response('not found', { status: 404 })
  return new Response(res.body, { headers: { 'Content-Type': 'image/jpeg', 'Cache-Control': 'max-age=86400' } })
}

// ---- Atril's own interface on the Kobo ------------------------------------------------

const RELEASE = 'https://github.com/juanmaacontreras/ebook-reader/releases/download/kobo'

// Asked for behind an answer, or by the call that keeps this warm: it must not make the Kobo wait.
let newest: { at: number; value: Package | null } = { at: 0, value: null }
async function lookForPackage(): Promise<void> {
  if (Date.now() - newest.at < 60 * 60_000) return
  newest = { ...newest, at: Date.now() }
  const res = await fetch(`${RELEASE}/kobo.json`, { signal: AbortSignal.timeout(10_000) }).catch(() => null)
  if (res?.ok) newest.value = readPackage(await res.json().catch(() => null))
  else await res?.body?.cancel()
}

// deno-lint-ignore no-explicit-any
type Rows = any[]
const last = (table: string, dev: Device, more = '') =>
  rest<{ synced_at: string }[]>(`${table}?select=synced_at&user_id=eq.${dev.user_id}${more}&order=synced_at.desc&limit=1`).then(r => r[0]?.synced_at ?? '')

// What kind of device a place comes from, by the sessions it reported.
const kindOf = (dev: Device, device: string) => cached(`kind:${dev.user_id}:${device}`, 60 * 60_000, async () =>
  (await rest<{ device_kind: string | null }[]>(`reading_sessions?select=device_kind&user_id=eq.${dev.user_id}&device=eq.${q(device)}&device_kind=not.is.null&order=started_at.desc&limit=1`))[0]?.device_kind ?? null)

const paces = (dev: Device) => cached(`pace:${dev.user_id}`, 10 * 60_000, async () => {
  const since = new Date(Date.now() - PACE_DAYS * 864e5).toISOString()
  const [rows, books] = await Promise.all([
    rest<Rows>(`reading_sessions?select=book_id,pace_words,pace_seconds&user_id=eq.${dev.user_id}&kind=eq.read&pace_seconds=gt.0&started_at=gt.${q(since)}&order=started_at.desc&limit=1000`),
    rest<Rows>(`books?select=id,language&user_id=eq.${dev.user_id}`),
  ])
  return paceOf(rows, new Map(books.map(b => [b.id, b.language])))
})

async function words(dev: Device) {
  const [rows, books] = await Promise.all([
    rest<Rows>(`highlights?select=book_id,text,chapter&user_id=eq.${dev.user_id}&deleted=is.false&color=eq.blue&order=updated_at.desc&limit=300`),
    rest<Rows>(`books?select=id,title&user_id=eq.${dev.user_id}`),
  ])
  return wordsKept(rows, new Map(books.map(b => [b.id, b.title])))
}

// The summary of the reading. The sessions come added up by hour (a view of supabase/schema.sql): a Kobo reports every minute or so, a row each.
// `read`: the pages it tells now, which aren't written yet.
async function summary(dev: Device, zone: number, read: (Timed & { id: string })[]): Promise<Summary> {
  const now = Date.now(), mine = `user_id=eq.${dev.user_id}`, hours = 'reading_hours?select=book_id,hour,seconds'
  const [books, device, recent, rows, timed] = await Promise.all([
    rest<Rows>(`books?select=id,title,author,language,status,finished_at&${mine}`),
    rest<Rows>(`kobo_books?select=book_id,kid,minutes:state->Statistics->SpentReadingMinutes&device_id=eq.${dev.id}`),
    rest<Rows>(`${hours}&${mine}&hour=gte.${q(new Date(thisMonday(now, zone)).toISOString())}`),
    rest<Rows>(`reading_sessions?select=book_id,title,kind,device_kind,started_at,ended_at,seconds&${mine}&seconds=gt.0&order=started_at.desc&limit=400`),       // a long afternoon on the Kobo is a few hundred
    rest<(Timed & { id: string })[]>(`reading_sessions?select=id,book_id,device,device_kind,started_at,ended_at,seconds,words,pace_words,pace_seconds&${mine}&kind=eq.read&or=(pace_seconds.gt.0,device_kind.eq.ereader)&started_at=gt.${q(new Date(now - PACE_DAYS * 864e5).toISOString())}&order=started_at.desc&limit=1000`),
  ])
  const open = books.filter(b => b.status === 'reading').map(b => b.id)
  const all = open.length ? await rest<Rows>(`${hours}&${mine}&book_id=in.(${open.join(',')})`) : []
  const had = new Set(timed.map(r => r.id))
  return summaryOf({ books, device, hours: recent, rows, all, timed: [...timed, ...read.filter(r => !had.has(r.id))] } as Parameters<typeof summaryOf>[0], now, zone)
}

// Where this Kobo left its books: everyone's place from now on, when it counts (addon.ts). The rest are told where they are.
async function takePlaces(dev: Device, places: Left[], ours: Map<string, string>, current: Map<string, AtrilPosition>): Promise<{ done: string[]; taken: Set<string>; refused: string[]; notes: string[] }> {
  const done: string[] = [], taken = new Set<string>(), refused: string[] = [], notes: string[] = []
  await Promise.all(places.map(async p => {
    const id = ours.get(p.book), [files, body] = id ? await Promise.all([kepubMap(dev.user_id, id), manifest(dev.user_id, id)]) : [null, null]
    if (id && (!files || !body)) return                                 // can't be read now: next time
    done.push(p.book)
    const to = files && placeFromKobo(files, { Source: p.file, Type: 'KoboSpan', Value: `kobo.${p.n}.1` }), was = current.get(id!) ?? null
    const cfi = to && body!.sections.find(s => s.i === to.section)?.sentences[to.sentence]?.c
    if (!id || !to || !cfi) return
    if (was && was.section === to.section && was.sentence === to.sentence) { taken.add(id); return }
    // A move made knowing the other place comes after it, whatever the clocks say. `base`: another device may move meanwhile.
    // The database has the last word (`lww`, `place`): what it didn't keep doesn't come back.
    const after = was && was.device !== dev.tag && p.seen && Date.parse(was.updated_at) <= Date.parse(p.seen) ? Date.parse(was.updated_at) + 1 : 0
    const kept = counts(to, was, dev.tag, p.seen) && await rest<Rows>('positions?on_conflict=book_id&select=book_id', {
      method: 'POST', prefer: 'resolution=merge-duplicates,return=representation',
      body: JSON.stringify({
        book_id: id, user_id: dev.user_id, cfi, ...to, fraction: fractionOf(body!, to), device: dev.tag,
        updated_at: new Date(Math.max(Date.parse(p.when), after)).toISOString(), base: was?.updated_at ?? null,
      }),
    })
    if (kept && kept.length) { taken.add(id); notes.push(`place ${to.section}.${to.sentence}`) }
    else { refused.push(id); notes.push(`${to.section}.${to.sentence} doesn't take back ${was?.section}.${was?.sentence}`) }
  }))
  return { done, taken, refused, notes }
}

// The states chosen by hand on the Kobo. The last thing said about a book wins, wherever it was said; "Por leer" starts it over.
// The Kobo's own report says them too, but it can't always be told there from a state that Atril gave it (`statusChange`).
type Row = { id: string; sha256: string | null; status: BookStatus; finished_at: string | null; updated_at: string }
async function takeStates(dev: Device, states: Stated[], ours: Map<string, string>, have: Map<string, Row>): Promise<{ done: string[]; taken: Set<string>; notes: string[] }> {
  const done: string[] = [], taken = new Set<string>(), notes: string[] = []
  await Promise.all(states.map(async ({ book, state, when }) => {
    const id = ours.get(book), was = id ? have.get(id) : undefined, body = was && state === 'to_read' ? await manifest(dev.user_id, was.id) : null
    if (was && state === 'to_read' && !body) return                       // can't be read now: next time
    done.push(`${book}:state`)
    if (!was) return
    const kept = Date.parse(was.updated_at) < Date.parse(when) && await rest<Rows>(`books?id=eq.${was.id}&user_id=eq.${dev.user_id}&updated_at=lt.${q(when)}&select=id`, {
      method: 'PATCH', prefer: 'return=representation', body: JSON.stringify({ status: state, updated_at: when, finished_at: finishedAt(was, state, new Date(when)) }),
    })
    if (!kept || !kept.length) { notes.push(`${state}: older than ${was.status}`); return }
    taken.add(was.id); notes.push(`status ${state}`)
    const start = body && startOf(body)
    if (start) await rest('positions?on_conflict=book_id', {
      method: 'POST', prefer: 'resolution=merge-duplicates',
      body: JSON.stringify({ book_id: was.id, user_id: dev.user_id, ...start, fraction: 0, device: dev.tag, updated_at: when, base: null }),
    })
  }))
  return { done, taken, notes }
}

// Up to where something was told: a little before now, since a write that began earlier may still show up with its time.
const upTo = (last: string | null | undefined) => { const now = new Date(Date.now() - 10_000).toISOString(); return last && Date.parse(last) < Date.parse(now) ? last : now }

// The marks of other devices: what changed since the last time, and all those of the books that it has just got.
const MOST_MARKS = 400
async function marksFrom(dev: Device, since: Since | null, fresh: string[]): Promise<{ rows: Rows; before: string | null; since: string; fresh: Set<string>; known: string[]; more: boolean }> {
  const mine = `highlights?select=id,book_id,cfi,text,note,section,deleted,created_at,synced_at&user_id=eq.${dev.user_id}`, at = q(`"${since?.at}"`)
  const [changed, all] = await Promise.all([
    since ? rest<Rows>(`${mine}&${since.id ? `or=(synced_at.gt.${at},and(synced_at.eq.${at},id.gt.${since.id}))` : `synced_at=gt.${q(since.at)}`}&order=synced_at,id&limit=${MOST_MARKS}`) : [],
    fresh.length ? rest<Rows>(`${mine}&deleted=is.false&book_id=in.(${fresh.join(',')})&order=book_id,id&limit=1000`) : [],
  ])
  const full = changed.length === MOST_MARKS, end = changed.at(-1)
  // The last book may have come cut: it goes whole in the next answer.
  const cut = all.length === 1000 && all[0].book_id !== all[999].book_id ? all[999].book_id as string : null
  return {
    rows: [...all.filter(h => h.book_id !== cut), ...changed.filter(h => !fresh.includes(h.book_id))], fresh: new Set(fresh), known: fresh.filter(id => id !== cut), more: full || !!cut,
    before: since && (since.id ? `${since.at}|${since.id}` : since.at),
    since: full ? `${end.synced_at}|${end.id}` : upTo(end?.synced_at ?? since?.at),
  }
}

async function talk(req: Request, dev: Device): Promise<Routed> {
  const said = readTalk(await req.json().catch(() => null))
  if (!said) return { res: json({ error: 'not understood' }, 400), note: 'not understood' }
  // The books by the ids this device knows them by (`kid`): ours, and only the ones of this user.
  const left = said.places ?? []
  const named = [...new Set([said.book, ...said.marks.map(m => m.book), ...said.read.map(r => r.book), ...left.map(p => p.book), ...said.states.map(s => s.book), ...said.fresh].filter((id): id is string => !!id))]
  const ours = new Map((await Promise.all(named.map(async id => [id, await bookId(dev, id)] as const))).filter((x): x is [string, string] => !!x[1]))
  const ids = [...new Set(ours.values())].filter(id => UUID.test(id)), open = said.book ? ours.get(said.book) ?? null : null
  // Pages timed one by one: rows with a pace and no time of their own (the time comes in the Kobo's reports, putState).
  const reading = said.read.flatMap(r => {
    const id = ours.get(r.book)
    return id ? [{
      id: r.id, user_id: dev.user_id, book_id: id, kind: 'read', device: dev.tag, device_kind: 'ereader', started_at: r.from, ended_at: r.to,
      seconds: 0, words: 0, pace_words: r.words, pace_seconds: r.seconds, updated_at: r.to,
    }] : []
  })
  const [books, places, moved, turned, map, pace, kept, sum, news] = await Promise.all([
    ids.length ? rest<Row[]>(`books?select=id,sha256,status,finished_at,updated_at&user_id=eq.${dev.user_id}&kepub_path=not.is.null&id=in.(${ids.join(',')})`) : [],
    positionsOf(dev, [...new Set([open, ...left.map(p => ours.get(p.book))])].filter((id): id is string => !!id && UUID.test(id))),
    // The places read on other devices since the last time it asked.
    said.places ? rest<(AtrilPosition & { book_id: string; synced_at: string })[]>(`positions?select=book_id,section,sentence,fraction,device,updated_at,synced_at&user_id=eq.${dev.user_id}&device=neq.${q(dev.tag)}${said.since.places ? `&synced_at=gt.${q(said.since.places)}` : ''}&order=synced_at.desc&limit=30`) : [],
    // The books that changed since then: their state may be another one.
    said.since.states ? rest<{ id: string; status: BookStatus; synced_at: string }[]>(`books?select=id,status,synced_at&user_id=eq.${dev.user_id}&kepub_path=not.is.null&synced_at=gt.${q(said.since.states)}&order=synced_at.desc`) : [],
    open ? kepubMap(dev.user_id, open) : null,
    paces(dev),
    said.words ? words(dev) : undefined,
    said.zone === null ? undefined : summary(dev, said.zone, reading).catch(e => { console.error('kobo: summary', e); return null }),       // the rest never waits for it to work
    // What the Kobo's own sync would bring: a book or a state changed, one that left; for version 1, also a place read elsewhere.
    Promise.all([last('books', dev, '&kepub_path=not.is.null'), last('deleted_books', dev), ...(said.places ? [] : [last('positions', dev, `&device=neq.${q(dev.tag)}`)])]),
  ])
  const have = new Map(books.map(b => [b.id, b])), notes: string[] = [], done: string[] = [], writes: Promise<unknown>[] = []
  const stale = new Set(books.filter(b => replaced(b)).map(b => b.id))
  for (const [name, id] of ours) if (!have.has(id)) ours.delete(name)       // none of Atril's, or not this user's
  const taking = Promise.all([takePlaces(dev, left, ours, places), takeStates(dev, said.states, ours, have)])

  // Marks: new rows only. One already there (sent before, or changed or deleted in Atril since) stays as it is, and so does
  // the same one made on another device: two rows for one place would show it twice.
  let rows: Rows = []
  let whole = 0
  for (const m of said.marks) {
    const id = ours.get(m.book)
    if (!id) { done.push(m.id); continue }                              // not one of Atril's books: nothing to keep, ever
    const [files, body] = await Promise.all([kepubMap(dev.user_id, id), manifest(dev.user_id, id)])
    if (!files || !body) continue                                       // can't be read now: next time
    const at = highlightFrom(m, files, body)
    done.push(m.id)
    if (!at) { notes.push(`no place for a mark in ${m.file}`); continue }
    if (!at.exact) whole++
    rows.push({
      id: m.id, user_id: dev.user_id, book_id: id, cfi: at.cfi, text: m.text, note: m.note, color: colorOf(m.text), section: at.section, chapter: at.chapter,
      deleted: false, created_at: m.made, updated_at: m.made,
    })
  }
  const place = (h: Rows[number]) => `${h.book_id} ${h.cfi}`
  if (rows.length) {
    const each = (column: string) => [...new Set(rows.map(r => r[column]))].join(',')
    const there = new Set((await rest<Rows>(`highlights?select=book_id,cfi&user_id=eq.${dev.user_id}&deleted=is.false&book_id=in.(${each('book_id')})&section=in.(${each('section')})`)).map(place))
    const all = rows.length
    rows = rows.filter(r => !there.has(place(r)))
    if (rows.length < all) notes.push(`${all - rows.length} already kept`)
  }
  if (rows.length) writes.push(rest('highlights?on_conflict=id', { method: 'POST', prefer: 'resolution=ignore-duplicates', body: JSON.stringify(rows) }))
  // Taken away: with any other one that was on those very letters, or the page would still show it marked on the other devices.
  if (said.gone.length) {
    const when = new Map(said.gone.map(g => [g.id, g.when])), mine = `highlights?user_id=eq.${dev.user_id}&deleted=is.false`
    const those = await rest<Rows>(`${mine}&select=id,book_id,cfi&id=in.(${said.gone.map(g => g.id).join(',')})`)
    for (const h of those) writes.push(rest(`${mine}&book_id=eq.${h.book_id}&cfi=eq.${q(h.cfi)}`, { method: 'PATCH', body: JSON.stringify({ deleted: true, updated_at: when.get(h.id) }) }))
    done.push(...said.gone.map(g => g.id))
  }

  done.push(...said.read.map(r => r.id))
  const timed = reading.filter(r => have.has(r.book_id))
  if (timed.length) writes.push(rest('reading_sessions?on_conflict=id', { method: 'POST', prefer: 'resolution=ignore-duplicates', body: JSON.stringify(timed) }))
  // What it says first, what it is told after: a mark it took away doesn't come back.
  const [[took, chosen]] = await Promise.all([taking, ...writes])
  done.push(...took.done, ...chosen.done); notes.push(...took.notes, ...chosen.notes)

  // Told by the names it knows them by, and only of books that it has.
  // A book that can't be read now is told about the next time: nothing of it is noted as told.
  const unread = new Set<string>(), files = async (book: string) => { const m = await kepubMap(dev.user_id, book); if (!m) unread.add(book); return m }
  const byKind = (device: string | null) => device ? kindOf(dev, device).catch(() => null) : null
  const marks = said.places ? await marksFrom(dev, said.since.marks, said.fresh.map(name => ours.get(name)).filter((id): id is string => !!id)) : null
  const held = await positionsOf(dev, took.refused)                     // as it is now, not as it was before asking
  const now = [...held.values(), ...moved.filter(p => !held.has(p.book_id) && !took.taken.has(p.book_id))].filter(p => p.device !== dev.tag)
  // One that Atril didn't take is told as it is there, and so is one that changed on another device.
  const states = [...turned, ...said.states.flatMap(s => have.get(ours.get(s.book) ?? '') ?? [])].filter((b, i, all) => !chosen.taken.has(b.id) && all.findIndex(o => o.id === b.id) === i).map(b => ({ book_id: b.id, state: b.status }))
  const names = marks && await idsWith(dev, [...now, ...marks.rows, ...states].map(r => r.book_id)), kids = new Map([...names?.byKid ?? []].map(([kid, id]) => [id, kid]))
  const its = <T extends { book_id: string }>(rows: T[]) => rows.filter(r => names?.own.has(r.book_id)).map(r => [r, kids.get(r.book_id) ?? r.book_id] as const)
  const [toldPlaces, toldMarks] = await Promise.all([
    Promise.all(its(now).map(async ([p, book]) => {
      const map = await files(p.book_id), at = map && placeForKobo(map, p.section, p.sentence)
      return at ? [{ book, file: at.location.Source, n: Number(at.location.Value.split('.')[1]), at: new Date(p.updated_at).toISOString(), by: await byKind(p.device) }] : []
    })).then(l => l.flat()),
    Promise.all(its((marks?.rows ?? []) as { book_id: string; deleted: boolean }[]).map(async ([h, book]) => markFor(h as unknown as Parameters<typeof markFor>[0], book, h.deleted ? null : await files(h.book_id)))).then(l => l.filter(m => !!m)),
  ])

  const noPlace = now.some(p => unread.has(p.book_id)), noMark = !!marks?.rows.some(h => !h.deleted && unread.has(h.book_id) && !marks.fresh.has(h.book_id))
  // Version 1: only where the open book is.
  const pos = open && have.has(open) && !said.places ? places.get(open) ?? null : null
  const pages = pos && open ? stale.has(open) ? await files(open) : map : null
  const there = pos && pages ? elsewhere(pages, pos, dev.tag, said.here, said.seen) : null
  const by = there && pos ? await byKind(pos.device) : null
  const update = newest.value && newest.value.n > said.version ? newest.value : null
  behind(lookForPackage())
  if (rows.length) notes.push(`${rows.length} marks${whole ? `, ${whole} by whole sentences` : ''}`)
  if (said.gone.length) notes.push(`${said.gone.length} taken away`)
  if (timed.length) notes.push(`${timed.reduce((n, r) => n + r.pace_words, 0)} words timed`)
  if (sum === null) notes.push('no summary')
  if (there) notes.push(`place of ${by ?? pos?.device}${there.newer ? '' : ', further on'}: kobo.${there.n} in ${there.file}`)
  for (const p of toldPlaces) notes.push(`told the place of ${p.by}: kobo.${p.n} in ${p.file}`)
  if (toldMarks.length) notes.push(`told ${toldMarks.length} marks of ${new Set(toldMarks.map(m => m.book)).size} books${marks?.more ? ', and more' : ''}`)
  if (unread.size) notes.push(`${unread.size} books could not be read now`)
  return {
    res: json({
      atril: CONTRACT, done, ...(said.places ? {} : { place: there && { ...there, by } }), pace, ...(kept ? { words: kept } : {}), ...(sum ? { summary: sum } : {}), library: news.join('|'), update,
      ...(marks ? {
        places: toldPlaces, states: its(states).map(([s, book]) => ({ book, state: s.state })), marks: toldMarks, known: said.fresh.filter(name => !ours.has(name) || (marks.known.includes(ours.get(name)!) && !unread.has(ours.get(name)!))), more: marks.more && !noMark,
        since: { places: noPlace ? said.since.places : upTo(moved[0]?.synced_at ?? said.since.places), marks: noMark ? marks.before : marks.since, states: upTo(turned[0]?.synced_at ?? said.since.states) },
      } : {}),
    }),
    note: `interface ${said.version}${notes.length ? `: ${notes.join('; ')}` : ''}`.slice(0, 1000),
  }
}

async function koboPackage(): Promise<Response> {
  const res = await fetch(`${RELEASE}/KoboRoot.tgz`)
  if (!res.ok || !res.body) return new Response('not found', { status: 404 })
  const h = new Headers({ 'Content-Type': 'application/gzip' }), size = res.headers.get('content-length')
  if (size) h.set('Content-Length', size)
  return new Response(res.body, { headers: h })
}

// ---- Router -------------------------------------------------------------------------

// A book from Kobo's store (one bought or sampled before): Kobo answers, as before.
function toKobo(path: string, url: URL): { res: Response; note: string } {
  return { res: Response.redirect(`${KOBO_STORE}/${path}${url.search}`, 307), note: 'store book' }
}

async function route(req: Request, url: URL, dev: Device, path: string, base: string): Promise<Routed> {
  const m = req.method
  let x: RegExpExecArray | null
  if (path === 'v1/initialization') {
    const res = await initialization(req, base)
    return { res, note: `resources: ${res.headers.get('x-atril-resources')}` }
  }
  if (path === 'v1/library/sync') {
    const res = await librarySync(req, dev, base)
    return { res, note: `${(await res.clone().json()).length} items${res.headers.get('x-kobo-sync') ? ', continue' : ''}` }
  }
  if ((x = /^v1\/library\/([^/]+)\/metadata$/.exec(path))) {
    const id = await bookId(dev, x[1])
    const [book, series, sizes] = await Promise.all([
      id ? bookOf(dev, id) : Promise.resolve(null),
      seriesOf(dev),
      rest<{ book_id: string; bytes: number }[]>('rpc/kobo_kepub_sizes', { method: 'POST', body: JSON.stringify({ uid: dev.user_id }) }),
    ])
    if (!book) return toKobo(path, url)
    return { res: json([metadata({ ...book, id: x[1] }, base, sizes.find(s => s.book_id === book.id)?.bytes ?? null, series.get(book.id))]) }
  }
  if ((x = /^v1\/library\/([^/]+)\/state$/.exec(path))) {
    if (m === 'PUT') return await putState(req, dev, x[1])
    const asked = x[1]
    const id = await bookId(dev, asked)
    if (!id || !UUID.test(id)) return toKobo(path, url)
    // The device waits for this one (opening a book): all of it at once.
    // deno-lint-ignore prefer-const
    let [book, kb, places, map] = await Promise.all([bookOf(dev, id), koboBooks(dev, [id]), positionsOf(dev, [id]), kepubMap(dev.user_id, id)])
    if (!book) return toKobo(path, url)
    if (replaced(book)) map = await kepubMap(dev.user_id, id)
    const known = kb.get(id)
    const pos = places.get(id)
    const own = { state: known?.state ?? null, device: dev.tag, state_at: known?.state_at, offered: known?.offered, offered_at: known?.offered_at }
    const plain = readingState({ ...book, id: asked }, pos ?? null, map, own)
    const state = offerNewer(plain, pos ?? null, own)
    // Remember which place was offered and when (the first time it is): once the device
    // reports after that, it has had it.
    const first = state !== plain && pos && (!known?.offered || Date.parse(known.offered) !== Date.parse(pos.updated_at))
    await Promise.all([
      told(dev, [{ book: id, known, state }]),
      first ? rest('kobo_books?on_conflict=device_id,book_id', {
        method: 'POST', prefer: 'resolution=merge-duplicates',
        body: JSON.stringify({ device_id: dev.id, book_id: id, offered: pos!.updated_at, offered_at: new Date().toISOString() }),
      }) : null,
    ]).catch(e => console.error('kobo: told/offered', e))
    const loc = state.CurrentBookmark?.Location
    const status = state.StatusInfo?.Status !== known?.state?.StatusInfo?.Status ? `, ${state.StatusInfo?.Status}` : ''
    const offered = state !== plain ? ', offered as new' : ''
    return { res: json([state]), note: (loc ? `sent ${loc.Value} in ${loc.Source} (from ${pos?.device ?? '?'})` : 'sent no place') + offered + status }
  }
  if (path.startsWith('v1/library/tags')) {
    // Collections stay on the device; acknowledge so it doesn't retry.
    if (m === 'POST' && path === 'v1/library/tags') return { res: json(crypto.randomUUID(), 201) }
    return { res: new Response(null, { status: m === 'POST' ? 201 : 200 }) }
  }
  if ((x = /^v1\/library\/([^/]+)$/.exec(path)) && m === 'DELETE') {
    const ids = x[1].split(',').filter(id => /^[0-9a-f-]{36}$/i.test(id))
    const real = (await Promise.all(ids.map(id => bookId(dev, id)))).filter((id): id is string => !!id)
    const known = await koboBooks(dev, real)
    let kept = 0
    for (const id of real) {
      if (!(await bookOf(dev, id))) continue
      // Not the user's doing: the device answering a book this sync just took off it to
      // send again (were it to say so). The book must still be offered.
      const kb = known.get(id)
      if (kb?.resend_at && !kb.confirmed_at && Date.now() - Date.parse(kb.resend_at) < 10 * 60_000) { kept++; continue }
      await rest('kobo_books?on_conflict=device_id,book_id', {
        method: 'POST', prefer: 'resolution=merge-duplicates',
        body: JSON.stringify({ device_id: dev.id, book_id: id, removed: true }),
      })
    }
    return { res: new Response(null, { status: 204 }), note: `removed ${ids.length - kept}` + (kept ? `, ${kept} being sent again: kept` : '') }
  }
  if ((x = /^download\/([^/]+)$/.exec(path))) return { res: await download(dev, x[1]) }
  if (path === 'atril' && m === 'POST') return await talk(req, dev)
  if (path === 'atril/package') return { res: await koboPackage() }
  if ((x = /^([0-9a-f-]{36})\/.*image\.jpg$/i.exec(path))) {
    // A cover of a Kobo store book: Kobo's image server.
    const id = await bookId(dev, x[1])
    if (!id || !(await bookOf(dev, id))) return { res: Response.redirect(`https://cdn.kobo.com/book-images/${path}`, 307), note: 'store cover' }
    return { res: await cover(dev, id) }
  }
  if (path === 'v1/auth/device' || path === 'v1/auth/refresh') {
    // Only reached with the fallback resources (Kobo's sign-in unreachable).
    const body = await req.json().catch(() => ({}))
    const rnd = () => crypto.randomUUID().replaceAll('-', '')
    return { res: json({ AccessToken: rnd(), RefreshToken: rnd(), TokenType: 'Bearer', TrackingId: crypto.randomUUID(), UserKey: body?.UserKey ?? '' }) }
  }
  if (path === 'v1/user/loyalty/benefits') return { res: json({ Benefits: {} }) }
  if (path === 'v1/analytics/gettests') return { res: json({ Result: 'Success', TestKey: req.headers.get('x-kobo-userkey') ?? '', Tests: {} }) }
  // Anything else: an empty answer, so the device carries on.
  return { res: json({}), note: 'unhandled' }
}

Deno.serve(async (req: Request) => {
  const t0 = performance.now()
  const url = new URL(req.url)
  const rest_ = url.pathname.split('/kobo/')[1] ?? ''
  // Kept warm by a scheduled call every minute (supabase/kobo.sql): a function left idle
  // starts cold, which the Kobo pays when it opens a book (about 0.9 s against 0.15 s,
  // measured 2026-11-10). One small query so the way to the database is warm too.
  if (rest_ === 'ping') {
    await Promise.all([rest('kobo_devices?select=id&limit=1').catch(() => null), lookForPackage()])
    return new Response(null, { status: 204 })
  }
  const slash = rest_.indexOf('/')
  const token = slash < 0 ? rest_ : rest_.slice(0, slash)
  const path = slash < 0 ? '' : rest_.slice(slash + 1).replace(/\/+$/, '')
  let dev: Device | null = null
  try {
    dev = await deviceFor(token)
  } catch (e) {
    console.error('kobo: device lookup failed', e)
    return json({ error: 'unavailable' }, 503)
  }
  if (!dev) return json({ error: 'unknown device' }, 401)
  const base = `${URL_BASE}/functions/v1/kobo/${token}`
  let res: Response
  let note: string | undefined
  let body: unknown
  try {
    ;({ res, note, body } = await route(req, url, dev, path, base))
  } catch (e) {
    console.error('kobo:', req.method, path, e)
    res = json({ error: 'failed' }, 500)
    note = String(e).slice(0, 300)
  }
  // The log: never the token (it is in the path's first segment, left out).
  const logged = rest('kobo_log', {
    method: 'POST',
    body: JSON.stringify({
      device_id: dev.id, method: req.method, path: path.slice(0, 200), status: res.status, note: note ?? null, body: body ?? null,
      ms: Math.round(performance.now() - t0),
    }),
  }).then(() => rest(`kobo_devices?id=eq.${dev!.id}`, { method: 'PATCH', body: JSON.stringify({ last_seen: new Date().toISOString() }) }))
    .then(() => Math.random() < 0.02 ? rest(`kobo_log?at=lt.${q(new Date(Date.now() - 14 * 864e5).toISOString())}`, { method: 'DELETE' }) : null)
    .catch(e => console.error('kobo: log failed', e))
  await behind(logged)
  return res
})
