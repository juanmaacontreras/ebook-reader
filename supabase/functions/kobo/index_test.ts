// deno test --allow-env supabase/functions/kobo
// The whole function against a database in memory (fake.ts): what a Kobo with Atril's interface asks, start to end.
import { assert, assertEquals } from 'jsr:@std/assert@1'
import { Fake, serve } from './fake.ts'

const BASE = 'https://atril.test', TOKEN = 'token-de-prueba-0123456789', USER = 'user-1', DEVICE = 'abcdef01-0000-4000-8000-000000000000', TAG = 'kobo:abcdef01'
const BOOK = '0c2f6f0e-5a7b-4c1d-9e8f-102030405060', OTHER = '1d30701f-6b8c-4d2e-8f90-213141516171', THEIRS = '2e418120-7c9d-4e3f-90a1-324252627282'
const id = (n: number) => `4b1c7a52-9d0e-4f6b-8a3c-${String(n).padStart(12, '0')}`
const hex = async (s: string) => Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(s))), b => b.toString(16).padStart(2, '0')).join('')
const gzip = async (v: unknown) => new Uint8Array(await new Response(new Blob([JSON.stringify(v)]).stream().pipeThrough(new CompressionStream('gzip'))).arrayBuffer())

const map = { v: 1, files: [{ p: 'OEBPS/c1.xhtml', i: 1, n: 2 }, { p: 'OEBPS/c2.xhtml', i: 2, n: 2 }] }
const text = { v: 1, lang: 'es', sections: [
  { i: 1, label: 'Uno', sentences: [{ c: 'epubcfi(/6/4!/4/2,/1:0,/1:30)', t: 'Era un hombre patibulario.' }, { c: 'epubcfi(/6/4!/4/4,/1:0,/1:15)', t: 'Nadie lo saludó.' }] },
  { i: 2, label: 'Dos', sentences: [{ c: 'epubcfi(/6/6!/4/2,/1:0,/1:14)', t: 'Pasó de largo.' }, { c: 'epubcfi(/6/6!/4/4,/1:0,/1:4)', t: 'Fin.' }] },
] }

const fake = new Fake(BASE), ask = await serve(fake)
const book = (more: object) => ({ user_id: USER, title: 'Luz', author: 'A', language: 'es', status: 'reading', added_at: '2026-12-01T00:00:00Z', finished_at: null, updated_at: '2026-12-01T00:00:00Z', kepub_path: `${USER}/x/book.kepub.epub`, sha256: 's1', subject: null, ...more })
fake.add('kobo_devices', { id: DEVICE, user_id: USER, token_hash: await hex(TOKEN) })
fake.add('books', book({ id: BOOK })); fake.add('books', book({ id: OTHER, title: 'Moby Dick', language: 'en', kepub_path: null })); fake.add('books', book({ id: THEIRS, user_id: 'user-2' }))
fake.files.set(`${USER}/${BOOK}/kepub.json`, new TextEncoder().encode(JSON.stringify(map))); fake.files.set(`${USER}/${BOOK}/text.json.gz`, await gzip(text))
fake.add('kobo_books', { device_id: DEVICE, book_id: BOOK, removed: false, told: [], confirmed_at: '2026-12-02T00:00:00Z' })

// deno-lint-ignore no-explicit-any
const talk = async (said: object, token = TOKEN): Promise<{ status: number; body: any }> => {
  const res = await ask(new Request(`${BASE}/functions/v1/kobo/${token}/atril`, { method: 'POST', body: JSON.stringify({ atril: 1, version: 1, ...said }) }))
  return { status: res.status, body: await res.json() }
}
const HOUR_AGO = Date.now() - 3600_000, T = (m: number) => new Date(HOUR_AGO + m * 60_000).toISOString()
const mark = (n: number, more: object = {}) => ({ id: id(n), book: BOOK, file: 'OEBPS/c1.xhtml', text: 'patibulario', note: '', made: T(1), n: 1, n2: 1, from: '/4/2/1:14', to: '/4/2/1:25', start: '/4/2/1:0', start2: '/4/2/1:0', ...more })
const rows = (name: string) => fake.table(name)

Deno.test('nobody without a token, nothing without the contract', async () => {
  assertEquals((await talk({}, 'otro-token-de-prueba-0123456789')).status, 401)
  assertEquals((await talk({ atril: 9 })).status, 400)
})

Deno.test('marks made on the Kobo are in Atril once, and never over what was changed there', async () => {
  const { body } = await talk({ marks: [mark(1), mark(2, { text: 'Era un hombre', from: '/4/2/1:0', to: '/4/2/1:13', note: 'el conde' })] })
  assertEquals(body.done, [id(1), id(2)])
  assertEquals(rows('highlights').map(h => [h.id, h.book_id, h.user_id, h.color, h.text, h.note, h.cfi, h.section, h.chapter]), [
    [id(1), BOOK, USER, 'blue', 'patibulario', null, 'epubcfi(/6/4!/4/2,/1:14,/1:25)', 1, 'Uno'],
    [id(2), BOOK, USER, 'green', 'Era un hombre', 'el conde', 'epubcfi(/6/4!/4/2,/1:0,/1:13)', 1, 'Uno'],
  ])
  Object.assign(rows('highlights')[0], { color: 'orange', note: 'mía', updated_at: T(5) })
  await talk({ marks: [mark(1)] })
  assertEquals(rows('highlights').length, 2)
  assertEquals(rows('highlights')[0].note, 'mía')
})

Deno.test('a word already kept on another device is not kept twice', async () => {
  const there = { user_id: USER, book_id: BOOK, text: 'Fin', section: 2, color: 'blue', updated_at: T(0) }
  fake.add('highlights', { ...there, id: id(70), cfi: 'epubcfi(/6/6!/4/4,/1:0,/1:3)', deleted: false }); fake.add('highlights', { ...there, id: id(71), cfi: 'epubcfi(/6/6!/4/2,/1:0,/1:4)', deleted: true })
  const at = { file: 'OEBPS/c2.xhtml', from: '/4/4/1:0', to: '/4/4/1:3', start: '/4/4/1:0', start2: '/4/4/1:0' }
  const { body } = await talk({ marks: [mark(72, { ...at, text: 'Fin', n: 2, n2: 2 }), mark(73, { ...at, text: 'Pasó', from: '/4/2/1:0', to: '/4/2/1:4', start: '/4/2/1:0', start2: '/4/2/1:0' })] })
  assertEquals(body.done, [id(72), id(73)])
  assertEquals(rows('highlights').filter(h => !h.deleted && h.section === 2).map(h => h.id), [id(70), id(73)])        // the one deleted there is marked again here
  fake.tables.highlights = rows('highlights').filter(h => h.section !== 2)
})

Deno.test('taking a mark away on the Kobo takes it away in Atril, unless it was changed there later', async () => {
  const { body } = await talk({ gone: [{ id: id(2), when: T(10) }, { id: id(1), when: T(2) }, { id: id(9), when: T(10) }] })
  assertEquals(body.done.length, 3)
  assertEquals(rows('highlights').map(h => h.deleted), [false, true])
})

Deno.test('a finished book opened for a look keeps the date it was finished', async () => {
  const b = rows('books').find(b => b.id === BOOK)!, was = { ...b }, day = 864e5, at = (ago: number) => new Date(Date.now() - ago).toISOString()
  const state = async (Status: string, when: string) => {
    const res = await ask(new Request(`${BASE}/functions/v1/kobo/${TOKEN}/v1/library/${BOOK}/state`, { method: 'PUT', body: JSON.stringify({ ReadingStates: [{ EntitlementId: BOOK, LastModified: when, StatusInfo: { Status, LastModified: when } }] }) }))
    assertEquals(res.status, 200); return [b.status, b.finished_at]
  }
  Object.assign(b, { status: 'reading', finished_at: null, updated_at: at(60 * day) })
  const first = at(20 * day), later = at(day)
  assertEquals(await state('Finished', first), ['finished', first])
  assertEquals((await state('Reading', at(10 * day)))[0], 'reading')                       // Kobo does it by itself on turning a page of it
  assertEquals(await state('Finished', at(10 * day - 6000)), ['finished', first])
  assertEquals((await state('Reading', at(9 * day)))[0], 'reading')
  assertEquals(await state('Finished', later), ['finished', later])                          // read again, for days
  Object.assign(b, was); fake.tables.kobo_books = rows('kobo_books').map(k => ({ ...k, state: null, told: [] })); fake.tables.reading_sessions = []
})

Deno.test("only this user's books and marks", async () => {
  fake.add('highlights', { id: id(50), user_id: 'user-2', book_id: THEIRS, deleted: false, updated_at: T(0) })
  const { body } = await talk({ marks: [mark(3, { book: THEIRS }), mark(50)], gone: [{ id: id(50), when: T(20) }], read: [{ id: id(60), book: THEIRS, from: T(0), to: T(5), words: 500, seconds: 200 }] })
  assertEquals(body.done.length, 4)                             // nothing left to send again
  assertEquals([rows('highlights').length, rows('highlights')[2].deleted, rows('highlights')[2].book_id, rows('reading_sessions').length], [3, false, THEIRS, 0])
})

Deno.test('pages timed one by one give the pace, and no time of their own', async () => {
  const { body } = await talk({ read: [{ id: id(61), book: BOOK, from: T(0), to: T(20), words: 3000, seconds: 900 }] })
  assertEquals(body.done, [id(61)])
  const { id: _, user_id: __, synced_at: ___, updated_at: ____, ...r } = rows('reading_sessions')[0]
  assertEquals(r, { book_id: BOOK, kind: 'read', device: TAG, device_kind: 'ereader', started_at: T(0), ended_at: T(20), seconds: 0, words: 0, pace_words: 3000, pace_seconds: 900 })
  await talk({ read: [{ id: id(61), book: BOOK, from: T(0), to: T(20), words: 3000, seconds: 900 }] })
  assertEquals(rows('reading_sessions').length, 1)
})

Deno.test('the place on the phone comes with the open book, once', async () => {
  fake.add('reading_sessions', { id: id(70), user_id: USER, book_id: BOOK, kind: 'read', device: 'movil', device_kind: 'phone', started_at: T(29), ended_at: T(30), seconds: 60, words: 100, pace_words: 0, pace_seconds: 0 })
  fake.add('positions', { book_id: BOOK, user_id: USER, section: 2, sentence: 1, fraction: .9, device: 'movil', updated_at: T(30), cfi: 'x' })
  const here = { file: 'OEBPS/c1.xhtml', n: 1, when: T(20) }
  const { body } = await talk({ book: BOOK, here })
  assertEquals(body.place, { file: 'OEBPS/c2.xhtml', n: 2, at: T(30), newer: true, by: 'phone' })
  assertEquals((await talk({ book: BOOK, here, seen: body.place.at })).body.place, null)
  assertEquals((await talk({ here })).body.place, null)       // no book open
  // Kobo's own report of that place makes it the Kobo's: nothing to tell.
  const put = await ask(new Request(`${BASE}/functions/v1/kobo/${TOKEN}/v1/library/${BOOK}/state`, { method: 'PUT', body: JSON.stringify({ ReadingStates: [{
    CurrentBookmark: { LastModified: T(31), ProgressPercent: 95, Location: { Source: 'OEBPS/c2.xhtml', Type: 'KoboSpan', Value: 'kobo.1.1' } }, StatusInfo: { Status: 'Reading', LastModified: T(31) },
  }] }) }))
  assertEquals((await put.json()).RequestResult, 'Success')
  assertEquals([rows('positions')[0].device, rows('positions')[0].sentence], ['movil', 1])     // it hadn't got there: kept
})

Deno.test('whether the library changed, the words of other books, and no more than asked', async () => {
  const a = (await talk({})).body
  assertEquals([a.words, a.done], [undefined, []])
  assertEquals((await talk({})).body.library, a.library)
  fake.add('books', book({ id: id(80), title: 'Nuevo' }))
  assert((await talk({})).body.library !== a.library)
  fake.add('highlights', { id: id(90), user_id: USER, book_id: OTHER, text: 'sotavento', chapter: 'Capítulo 3', color: 'blue', deleted: false, updated_at: T(0) })
  assertEquals((await talk({ words: true })).body.words, [{ text: 'sotavento', book: OTHER, title: 'Moby Dick', chapter: 'Capítulo 3' }])
})

Deno.test('the summary comes when it is asked for, with what this Kobo has told', async () => {
  assertEquals((await talk({})).body.summary, undefined)
  const report = (minutes: number, m: number) => ask(new Request(`${BASE}/functions/v1/kobo/${TOKEN}/v1/library/${BOOK}/state`, { method: 'PUT', body: JSON.stringify({ ReadingStates: [{
    EntitlementId: BOOK, LastModified: T(m), Statistics: { LastModified: T(m), SpentReadingMinutes: minutes }, CurrentBookmark: { LastModified: T(m), ProgressPercent: 95, Location: { Source: 'OEBPS/c2.xhtml', Type: 'KoboSpan', Value: 'kobo.1.1' } },
  }] }) }))
  const told = () => rows('reading_sessions').filter(r => r.seconds > 0 && r.device === TAG).map(r => r.seconds / 60)
  await report(31, 40); await Promise.all([report(35, 45), report(35, 45)]); await report(36, 46)
  assertEquals(told(), [31, 4, 1])                                                // the same report twice at once counts once
  fake.add('books', book({ id: id(81), title: 'Facundo', status: 'finished', finished_at: new Date().toISOString(), kepub_path: null }))
  const s = (await talk({ zone: -180 })).body.summary
  const phone = rows('reading_sessions').filter(r => r.device !== TAG && r.user_id === USER).reduce((n, r) => n + r.seconds, 0) / 60        // from the test above
  assertEquals([s.days.reduce((a: number, b: number) => a + b, 0) / 60, s.known, s.finished], [36 + phone, { [BOOK]: 36 }, { count: 1 }])
  assertEquals([s.last.book, s.last.to], [BOOK, T(46)])
  // The speed counts the pages told in the same request, once.
  const pages = { id: id(62), book: BOOK, from: T(41), to: T(46), words: 2000, seconds: 300 }, speed = (words: number, seconds: number) => Math.round(words / (seconds / 60))
  assertEquals(s.pace, { now: speed(3000, 900), usual: speed(3000, 900) })
  for (let i = 0; i < 2; i++) assertEquals((await talk({ zone: -180, read: [pages] })).body.summary.pace, { now: speed(5000, 1200), usual: speed(5000, 1200) })
  assertEquals([s.books.length, s.books[0].book, s.books[0].seconds / 60], [1, BOOK, 36 + phone])
  // Were it to fail, the rest goes on.
  const table = fake.table.bind(fake); fake.table = name => { if (name === 'reading_sessions') throw new Error('gone'); return table(name) }
  const error = console.error; console.error = () => {}
  try { const a = await talk({ zone: -180, words: true }); assertEquals([a.status, a.body.summary, a.body.words.length > 0], [200, undefined, true]) } finally { fake.table = table; console.error = error }
})

Deno.test('a new version is told to the ones that are behind, and comes from the last release', async () => {
  const update = { n: 2, what: 'Índice más claro', size: 3, sha256: '9'.repeat(64) }
  fake.outside = url => url.endsWith('/kobo.json') ? Response.json(update) : url.endsWith('/KoboRoot.tgz') ? new Response('tgz') : null
  assertEquals((await ask(new Request(`${BASE}/functions/v1/kobo/ping`))).status, 204)
  // The first requests of these tests had already looked, and found none: an hour before looking again.
  assertEquals((await talk({})).body.update, null)
  const real = Date.now; Date.now = () => real() + 2 * 3600_000
  try {
    await ask(new Request(`${BASE}/functions/v1/kobo/ping`))
    assertEquals((await talk({})).body.update, update)
    assertEquals((await talk({ version: 2 })).body.update, null)
  } finally { Date.now = real }
  assertEquals(await (await ask(new Request(`${BASE}/functions/v1/kobo/${TOKEN}/atril/package`))).text(), 'tgz')
})

// --- version 2: every place and every mark, both ways ---

const place = (section: number, sentence: number, when: string, device = 'pc1', book_id = BOOK) => {
  fake.tables.positions = rows('positions').filter(p => p.book_id !== book_id)
  return fake.add('positions', { book_id, user_id: USER, section, sentence, cfi: 'x', fraction: .5, device, updated_at: when, base: null })
}
const now = () => rows('positions').find(p => p.book_id === BOOK)!
const say = (more: object = {}) => talk({ version: 2, places: [], since: {}, fresh: [], ...more }).then(r => r.body)
const here = (file: string, n: number, when: string, seen?: string) => ({ places: [{ book: BOOK, file: `OEBPS/${file}.xhtml`, n, when, ...(seen ? { seen } : {}) }] })

Deno.test('the place where the Kobo was left is everyone\'s at once', async () => {
  place(1, 0, T(1))
  const a = await say(here('c2', 1, T(2)))
  assertEquals([a.done, a.places, 'place' in a], [[BOOK], [], false])
  assertEquals([now().section, now().sentence, now().cfi, now().fraction, now().device, now().updated_at], [2, 0, 'epubcfi(/6/6!/4/2,/1:0,/1:14)', .5, TAG, T(2)])
  // Kobo's own report of it comes a while later: nothing changes for the others.
  assertEquals((await say(here('c2', 1, T(3)))).done, [BOOK])
  assertEquals(now().updated_at, T(2))
})

Deno.test('it takes nobody back from a place it had not heard of, and is told where that is', async () => {
  place(2, 1, T(10))
  const a = await say(here('c1', 2, T(12)))
  assertEquals([a.done, now().section, now().device], [[BOOK], 2, 'pc1'])
  assertEquals(a.places, [{ book: BOOK, file: 'OEBPS/c2.xhtml', n: 2, at: T(10), by: null }])
  // Also when it had been told before: it says again where it is.
  assertEquals((await say({ ...here('c1', 2, T(13)), since: { places: new Date().toISOString() } })).places.length, 1)
  // Told, and back to where he was: that counts, also with a clock behind.
  const b = await say(here('c1', 2, T(9), T(10)))
  assertEquals([b.places, now().section, now().sentence, now().device, now().updated_at], [[], 1, 1, TAG, new Date(Date.parse(T(10)) + 1).toISOString()])
})

Deno.test('another device that moves in the middle is not taken back', async () => {
  place(2, 0, T(20)); const real = fake.fetch.bind(fake)
  fake.fetch = (url, init) => { if (init?.method === 'POST' && url.includes('/positions')) { fake.fetch = real; place(2, 1, T(21)) } return real(url, init) }
  const a = await say(here('c1', 1, T(22), T(20)))
  assertEquals([now().section, now().sentence, now().device], [2, 1, 'pc1'])
  assertEquals(a.places.map((p: { at: string }) => p.at), [T(21)])      // and this one is told where that is
})

Deno.test('read earlier and told later: the last one read stays, and this Kobo is told', async () => {
  place(1, 1, T(20)); const a = await say(here('c2', 1, T(15)))
  assertEquals([now().section, now().sentence, now().device, a.done, a.places.map((p: { n: number; at: string }) => [p.n, p.at])], [1, 1, 'pc1', [BOOK], [[2, T(20)]]])
})

Deno.test('the places of every book, since the last time it asked', async () => {
  const SECOND = '3f529231-8dae-4f40-a1b2-435363738393'
  fake.add('books', book({ id: SECOND, title: 'Otro', kepub_path: `${USER}/${SECOND}/book.kepub.epub` })); fake.files.set(`${USER}/${SECOND}/kepub.json`, fake.files.get(`${USER}/${BOOK}/kepub.json`)!)
  fake.add('kobo_books', { device_id: DEVICE, book_id: SECOND, kid: 'aaaaaaaa-0000-4000-8000-000000000001', removed: false, told: [] })
  fake.add('reading_sessions', { id: id(900), user_id: USER, book_id: SECOND, kind: 'read', device: 'tab1', device_kind: 'tablet', started_at: T(0), ended_at: T(1), seconds: 0, words: 0, pace_words: 0, pace_seconds: 0, updated_at: T(1) })
  place(2, 1, T(30)); place(1, 1, T(31), 'tab1', SECOND); place(1, 0, T(31), 'tab1', THEIRS)
  const a = await say()
  assertEquals(a.places.map((p: { book: string; n: number; by: string }) => [p.book, p.n, p.by]), [['aaaaaaaa-0000-4000-8000-000000000001', 2, 'tablet'], [BOOK, 2, null]])
  // Nothing new; then only what moved. (The last ten seconds are told again: a write may show up late.)
  for (const p of rows('positions')) p.synced_at = new Date(Date.now() - 60_000).toISOString()
  assertEquals((await say({ since: { places: new Date(Date.now() - 30_000).toISOString() } })).places, [])
  place(1, 1, T(32)); const b = await say({ since: { places: new Date(Date.now() - 30_000).toISOString() } })
  assertEquals(b.places.map((p: { book: string }) => p.book), [BOOK])
  assert(Date.parse(b.since.places) <= Date.now() - 10_000)
  fake.tables.positions = []; for (const t of ['books', 'kobo_books']) fake.tables[t] = rows(t).filter(r => (r.book_id ?? r.id) !== SECOND)
})

Deno.test('the marks of other devices: all those of a book it has just got, then what changes', async () => {
  fake.tables.highlights = []
  const add = (n: number, more: object = {}) => { const h = fake.add('highlights', { id: id(n), user_id: USER, book_id: BOOK, text: 'patibulario', note: null, color: 'blue', section: 1, chapter: 'Uno', cfi: 'epubcfi(/6/4!/4/2,/1:14,/1:25)', deleted: false, created_at: T(1), updated_at: T(1), ...more }); h.synced_at = new Date(Date.now() - 60_000).toISOString(); return h }
  add(40); add(41, { deleted: true }); add(42, { book_id: THEIRS, user_id: 'user-2' }); add(43, { section: 9 })
  const a = await say({ fresh: [BOOK, THEIRS] })
  assertEquals(a.marks, [{ id: id(40), book: BOOK, file: 'OEBPS/c1.xhtml', from: '/4/2/1:14', to: '/4/2/1:25', text: 'patibulario', note: '', made: T(1) }])
  assertEquals([a.known, a.more], [[BOOK, THEIRS], false])
  // From then on, what changed: one more, and one taken away.
  add(44, { text: 'Fin', section: 2 }).synced_at = new Date().toISOString(); Object.assign(rows('highlights')[0], { deleted: true, synced_at: new Date().toISOString() })
  const b = await say({ since: a.since })
  assertEquals(b.marks.map((m: { id: string; gone?: boolean }) => [m.id, !!m.gone]).sort(), [[id(40), true], [id(44), false]])
  // As many as fit, and the rest after them, none twice though they have the same time.
  const at = new Date(Date.now() - 50_000).toISOString(); fake.tables.highlights = []
  for (let n = 1000; n < 1950; n++) add(n).synced_at = at
  const got: string[] = []; let since = { marks: new Date(Date.now() - 55_000).toISOString() }, rounds = 0, more = true
  while (more && rounds < 9) { const r = await say({ since }); got.push(...r.marks.map((m: { id: string }) => m.id)); since = r.since; more = r.more; rounds++ }
  assertEquals([got.length, new Set(got).size, rounds], [950, 950, 3])
  assertEquals((await say({ since })).marks, [])
  fake.tables.highlights = []
})

Deno.test('a book that can\'t be read now: nothing of it is taken for told, and it comes the next time', async () => {
  const NEW = '4a63a342-9ebf-4051-82c3-546474849404', file = `${USER}/${NEW}/kepub.json`, ago = (s: number) => new Date(Date.now() - s * 1000).toISOString()
  fake.add('books', book({ id: NEW, title: 'Tercero', kepub_path: `${USER}/${NEW}/book.kepub.epub` })); fake.add('kobo_books', { device_id: DEVICE, book_id: NEW, removed: false, told: [] })
  const h = { user_id: USER, book_id: NEW, text: 'Fin', note: null, color: 'blue', section: 2, cfi: 'epubcfi(/6/6!/4/4,/1:0,/1:3)', deleted: false, created_at: T(1), updated_at: T(1) }
  Object.assign(fake.add('highlights', { ...h, id: id(60) }), { synced_at: ago(30) }); place(1, 1, T(33), 'tab1', NEW)
  const seen = { places: ago(60), marks: ago(60) }, a = await say({ fresh: [NEW] }), b = await say({ since: seen })
  assertEquals([a.known, a.marks, a.places, a.since.places], [[], [], [], null])
  assertEquals([b.marks, b.places, b.since.places, b.since.marks, b.more], [[], [], seen.places, seen.marks, false])
  fake.files.set(file, fake.files.get(`${USER}/${BOOK}/kepub.json`)!)
  const c = await say({ fresh: [NEW], since: a.since }), d = await say({ since: b.since })
  assertEquals([c.known, c.marks.length, c.places.length, d.marks.length, d.places.length], [[NEW], 1, 1, 1, 1])
  assert(Date.parse(d.since.marks) > Date.parse(seen.marks) && Date.parse(d.since.places) > Date.parse(seen.places))
  fake.files.delete(file); fake.tables.highlights = []; fake.tables.positions = []; for (const t of ['books', 'kobo_books']) fake.tables[t] = rows(t).filter(r => (r.book_id ?? r.id) !== NEW)
})

Deno.test('hundreds of marks at once read their book once', async () => {
  const MANY = '5b74b453-a0c0-4162-93d4-657585950515', file = `${USER}/${MANY}/kepub.json`
  fake.add('books', book({ id: MANY, title: 'Cuarto', kepub_path: `${USER}/${MANY}/book.kepub.epub` })); fake.add('kobo_books', { device_id: DEVICE, book_id: MANY, removed: false, told: [] })
  fake.files.set(file, fake.files.get(`${USER}/${BOOK}/kepub.json`)!); fake.reads = []
  for (let n = 2000; n < 2300; n++) fake.add('highlights', { id: id(n), user_id: USER, book_id: MANY, text: 'Fin', note: null, color: 'blue', section: 2, cfi: 'epubcfi(/6/6!/4/4,/1:0,/1:3)', deleted: false, created_at: T(1), updated_at: T(1) })
  const a = await say({ fresh: [MANY] })
  assertEquals([a.marks.length, a.known, fake.reads.filter(f => f === file).length], [300, [MANY], 1])
  fake.files.delete(file); fake.tables.highlights = []; for (const t of ['books', 'kobo_books']) fake.tables[t] = rows(t).filter(r => (r.book_id ?? r.id) !== MANY)
})

Deno.test('a state chosen by hand is every device\'s: the last one chosen', async () => {
  const b = rows('books').find(b => b.id === BOOK)!, was = { ...b }, places = [...rows('positions')], at = (minutes: number) => new Date(Date.now() - minutes * 60_000).toISOString()
  const chose = async (state: string, when: string, since: object = {}) => (await talk({ version: 2, places: [], since, states: [{ book: BOOK, state, when }] })).body
  const done = [`${BOOK}:state`]
  // Finished on the phone, and the Kobo never said so: its own report that it is being read tells nothing new (`statusChange`).
  Object.assign(b, { status: 'finished', finished_at: at(5000), updated_at: at(5000) })
  let said = await chose('reading', at(50))
  assertEquals([said.done, said.states, b.status, b.updated_at === at(50) || Date.now() - Date.parse(b.updated_at) > 49 * 60_000], [done, [], 'reading', true])
  said = await chose('finished', at(60))                                                     // chosen before that, told after
  assertEquals([said.done, said.states, b.status], [done, [{ book: BOOK, state: 'reading' }], 'reading'])
  const end = at(40)
  said = await chose('finished', end)
  assertEquals([said.states, b.status, b.finished_at === end], [[], 'finished', false])                   // put back within a day: the date it had
  said = await chose('to_read', at(30))
  const start = rows('positions').find(p => p.book_id === BOOK)!
  assertEquals([said.done, b.status, b.finished_at, start.section, start.sentence, start.fraction, start.device], [done, 'to_read', null, 1, 0, 0, TAG])
  // The other way: nothing the first time, then each one that changes, once.
  const { since } = (await talk({ version: 2, places: [] })).body
  assert(since.states)
  Object.assign(b, { status: 'finished', updated_at: at(1), synced_at: new Date().toISOString() })
  const next = (await talk({ version: 2, places: [], since })).body
  assertEquals(next.states, [{ book: BOOK, state: 'finished' }])
  assertEquals((await talk({ version: 2, places: [], states: [{ book: THEIRS, state: 'to_read', when: at(1) }] })).body.done, [`${THEIRS}:state`])
  assertEquals(rows('books').find(b => b.id === THEIRS)!.status, 'reading')
  Object.assign(b, was); fake.tables.positions = places
})

Deno.test('a mark taken away on the Kobo goes with its twin, and does not come back', async () => {
  const h = { user_id: USER, book_id: BOOK, text: 'Fin', note: null, color: 'blue', section: 2, cfi: 'epubcfi(/6/6!/4/4,/1:0,/1:3)', deleted: false, created_at: T(1), updated_at: T(1) }
  fake.add('highlights', { ...h, id: id(50) }); fake.add('highlights', { ...h, id: id(51) }); fake.add('highlights', { ...h, id: id(52), cfi: 'epubcfi(/6/6!/4/2,/1:0,/1:4)' })
  const a = await say({ gone: [{ id: id(50), when: T(40) }], fresh: [BOOK] })
  assertEquals([a.done, rows('highlights').map(h => h.deleted), a.marks.map((m: { id: string }) => m.id)], [[id(50)], [true, true, false], [id(52)]])
  fake.tables.highlights = []
})

Deno.test('the log says what happened, never the token nor the words', () => {
  const said = JSON.stringify(rows('kobo_log'))
  assert(said.includes('2 marks') && said.includes('place of phone'))
  assert(!said.includes(TOKEN) && !said.includes('patibulario'))
})
