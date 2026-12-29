// A pretend Atril for the simulated Kobo: the real function (supabase/functions/kobo) over a database in memory, and the whole
// internet of its small network. kobo.py starts it. What it can be given, as environment:
//   BOOKS    the ones he has, by their folder in books/ or in $ATRIL_LAB/books (luz)      WORDS    kept words, with commas
//   HISTORY  1: weeks of reading and two finished books, for the summary                   PACKAGE  a folder with kobo.json and KoboRoot.tgz: a new version
//   OLD      1: a function that doesn't know this interface
// And from outside, /admin/…: what happens on the other devices (kobo.py, "place", "mark", "unmark", "book", "status", "word", "slow", "down").
import { cloud, kept, touch } from './cloud.ts'
import { Fake, serve } from '../../supabase/functions/kobo/fake.ts'
const HERE = import.meta.dirname, LAB = Deno.env.get('ATRIL_LAB'), BASE = 'http://192.168.1.50:8123', TOKEN = 'token-de-prueba-0123456789', USER = 'user-1', DEVICE = 'abcdef01-0000-4000-8000-000000000000'
// Always the same id for the same folder, as a UUID.
const IDS: Record<string, string> = {}
const idOf = async (name: string) => (await hex(name)).replace(/^(.{8})(.{4}).(.{3}).(.{3})(.{12}).*/, '$1-$2-4$3-8$4-$5')
const dirOf = (name: string) => [`${HERE}/books/${name}`, `${LAB}/books/${name}`].find(d => { try { return Deno.statSync(d).isDirectory } catch { return false } }) ?? ''
const hex = async (s: string) => Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(s))), b => b.toString(16).padStart(2, '0')).join('')
const fake = new Fake(BASE), handler = await serve(fake)
fake.add('kobo_devices', { id: DEVICE, user_id: USER, token_hash: await hex(TOKEN) })
const old = new Date(Date.now() - 40 * 864e5).toISOString()
async function addBook(name: string) {
  const dir = dirOf(name), m = JSON.parse(Deno.readTextFileSync(`${dir}/result.json`)).meta, id = IDS[name] = await idOf(name)
  for (const [f, as] of [['book.kepub.epub', 'book.kepub.epub'], ['kepub.json', 'kepub.json'], ['text.json.gz', 'text.json.gz'], ['cover', 'cover.jpg']]) try { fake.files.set(`${USER}/${id}/${as}`, Deno.readFileSync(`${dir}/${f}`)) } catch { /* no cover */ }
  fake.add('books', { id, user_id: USER, title: m.title.replace(/ \(.*/, ''), author: m.author, language: m.language, status: 'to_read', added_at: old, finished_at: null, updated_at: old, kepub_path: `${USER}/${id}/book.kepub.epub`, sha256: m.sha256, subject: null })
}
const mine = (Deno.env.get('BOOKS') ?? 'luz,muestra').split(',')
for (const b of mine) await addBook(b)
const first = IDS[mine[0]]
fake.add('reading_sessions', { id: 's1', user_id: USER, book_id: first, kind: 'read', device: 'movil', device_kind: 'phone', started_at: new Date(Date.now() - 864e5).toISOString(), ended_at: new Date(Date.now() - 864e5 + 3e6).toISOString(), seconds: 3000, words: 9000, pace_words: 9000, pace_seconds: 2700, updated_at: new Date().toISOString() })
for (const w of (Deno.env.get('WORDS') ?? '').split(',').filter(Boolean)) fake.add('highlights', { id: crypto.randomUUID(), user_id: USER, book_id: first, text: w, chapter: 'Capítulo 5', color: 'blue', deleted: false, updated_at: new Date().toISOString() })
if (Deno.env.get('HISTORY')) {
  const now = new Date(), at = (ago: number, hour: number) => new Date(now.getFullYear(), now.getMonth(), now.getDate() - ago, Math.floor(hour), hour % 1 * 60)
  fake.table('books').find(b => b.id === first)!.status = 'reading'
  ;[35, 52, 38, 70, 45, 0, 65, 40, 30, 55, 48, 62, 0, 35, 75, 50, 44, 58, 41, 66, 30, 0, 72, 49, 57].forEach((minutes, ago) => {
    const from = at(ago, ago ? 22 : .1), to = new Date(from.getTime() + minutes * 6e4), words = minutes * (205 + ago % 4 * 4); if (!minutes || to > now) return
    fake.add('reading_sessions', { id: crypto.randomUUID(), user_id: USER, book_id: first, kind: 'read', device: 'movil', device_kind: 'phone', started_at: from.toISOString(), ended_at: to.toISOString(), seconds: minutes * 60, words, pace_words: words, pace_seconds: minutes * 60, updated_at: to.toISOString() })
  })
  ;[['Frankenstein', 'Mary Shelley', 40], ['Facundo', 'Domingo F. Sarmiento', 90]].forEach(([title, author, ago]) =>
    fake.add('books', { id: crypto.randomUUID(), user_id: USER, title, author, language: 'es', status: 'finished', added_at: old, finished_at: at(ago as number, 21).toISOString(), updated_at: old, kepub_path: null, sha256: null, subject: null }))
}
const OLD = !!Deno.env.get('OLD')
fake.outside = url => url.endsWith('/kobo.json') && Deno.env.get('PACKAGE') ? new Response(Deno.readFileSync(Deno.env.get('PACKAGE') + '/kobo.json')) : url.endsWith('/KoboRoot.tgz') && Deno.env.get('PACKAGE') ? new Response(Deno.readFileSync(Deno.env.get('PACKAGE') + '/KoboRoot.tgz')) : null
await handler(new Request(`${BASE}/functions/v1/kobo/ping`))
let slow = 0, down = false
// how far in the book a sentence is
// deno-lint-ignore no-explicit-any
const texts: Record<string, any> = {}
const textOf = async (name: string) => texts[name] ??= await new Response(new Blob([Deno.readFileSync(`${dirOf(name)}/text.json.gz`)]).stream().pipeThrough(new DecompressionStream('gzip'))).json()
async function part(name: string, section: number, sentence: number) {
  const t = await textOf(name); let all = 0, before = 0
  for (const s of t.sections) s.sentences.forEach((x: { t: string }, k: number) => { all += x.t.length; if (s.i < section || (s.i === section && k < sentence)) before += x.t.length })
  return before / all
}
Deno.serve({ port: 8123, hostname: '0.0.0.0', onListen: () => console.log('listening') }, async req => {
  const u = new URL(req.url), t = new Date().toISOString().slice(11, 23)
  if (u.pathname.startsWith('/admin/')) {                       // from the outside: the phone's side of things
    const what = u.pathname.slice(7), body = req.method === 'POST' ? await req.json() : {}
    if (what === 'dump') return Response.json(fake.table(u.searchParams.get('t')!))
    if (what === 'place') { const book_id = IDS[body.book]; const r = fake.table('positions').find(p => p.book_id === book_id); const bk = fake.table('books').find(b => b.id === book_id); if (bk && bk.status === 'to_read') { bk.status = 'reading'; bk.updated_at = new Date().toISOString() } const row = { book_id, user_id: USER, section: body.section, sentence: body.sentence, fraction: body.fraction ?? await part(body.book, body.section, body.sentence), cfi: 'x', device: 'movil', updated_at: new Date(Date.now() + (body.ago ?? 0) * -1000).toISOString() }; if (r) fake.tables.positions = fake.table('positions').filter(p => p !== r); fake.add('positions', row); return Response.json(row) }
    if (what === 'book') { await addBook(body.book); return Response.json('ok') }
    if (what === 'status') { const b = fake.table('books').find(b => b.id === IDS[body.book])!; fake.tables.books = fake.table('books').filter(x => x !== b); fake.add('books', { ...b, status: body.status, updated_at: new Date().toISOString() }); return Response.json('ok') }
    if (what === 'name') { const b = fake.table('books').find(b => b.id === IDS[body.book])!; fake.tables.books = fake.table('books').filter(x => x !== b); fake.add('books', { ...b, title: body.title, author: body.author ?? b.author, updated_at: new Date().toISOString() }); return Response.json('ok') }
    if (what === 'word') { fake.add('highlights', { id: crypto.randomUUID(), user_id: USER, book_id: IDS[body.book], text: body.text, chapter: body.chapter, color: 'blue', deleted: false, updated_at: new Date().toISOString() }); return Response.json('ok') }
    // A highlight made there: of a whole sentence, or of some of its words. Taken away: { id }.
    if (what === 'mark') {
      const t = await textOf(body.book), s = t.sections.find((x: { i: number }) => x.i === body.section).sentences[body.sentence], w = body.words ? s.t.indexOf(body.words) : 0, [, base, from, to] = /^(epubcfi\([^,]*),([^,]*),([^)]*)\)$/.exec(s.c)!
      const [path, letter] = from.split(':'), at = Number(letter) + w, cfi = body.words && path === to.split(':')[0] ? `${base},${path}:${at},${path}:${at + body.words.length})` : s.c, now = new Date().toISOString()
      const row = { id: body.id ?? crypto.randomUUID(), user_id: USER, book_id: IDS[body.book], text: body.words ?? s.t, note: null, cfi, section: body.section, chapter: null, color: 'blue', deleted: false, created_at: now, updated_at: now }
      fake.add('highlights', row); return Response.json(row)
    }
    if (what === 'unmark') { const h = fake.table('highlights').find(h => h.id === body.id)!; fake.tables.highlights = fake.table('highlights').filter(x => x !== h); fake.add('highlights', { ...h, deleted: true, updated_at: new Date().toISOString() }); return Response.json('ok') }
    if (what === 'touch') { touch(IDS[body.book] ?? body.book); return Response.json(kept()) }
    if (what === 'slow') { slow = body.ms; return Response.json('ok') }
    if (what === 'down') { down = body.down; return Response.json('ok') }
    return new Response('?', { status: 404 })
  }
  const body = req.method === 'POST' || req.method === 'PUT' ? await req.text() : ''
  const path = u.pathname.split(TOKEN)[1] ?? u.pathname
  if (down) { console.log(t, req.method, path, 'DOWN'); return new Response('', { status: 503 }) }
  if (slow) await new Promise(r => setTimeout(r, slow))
  if (OLD && path.startsWith('/atril')) { console.log(t, req.method, path, 'OLD'); return Response.json({}) }
  const res = u.pathname.startsWith('/functions/v1/kobo/') ? await handler(new Request(req.url, { method: req.method, headers: req.headers, ...(body ? { body } : {}) })) : new Response('', { status: 404 })
  if (path === '/v1/initialization') return new Response((await res.text()).replaceAll('https://', 'http://'), { status: res.status, headers: res.headers })      // no certificates here
  const note = fake.table('kobo_log').at(-1)?.note
  console.log(t, req.method, path + u.search.slice(0, 80), res.status, path.startsWith('/atril') || path.includes('state') || path.includes('sync') ? note ?? '' : '', path === '/atril' ? body : '')
  if (path === '/atril') console.log('   ->', await res.clone().text())
  return res
})

// The internet of this small network: every name is this machine, and Kobo's own test of the connection is answered.
const dns = Deno.listenDatagram({ port: 53, hostname: '0.0.0.0', transport: 'udp' })
;(async () => { for await (const [q, from] of dns) {
  let e = 12; const labels: string[] = []; while (q[e]) { labels.push(new TextDecoder().decode(q.subarray(e + 1, e + 1 + q[e]))); e += q[e] + 1 } e += 5
  const type = q[e - 3], a = type === 1, out = new Uint8Array(e + (a ? 16 : 0)); out.set(q.subarray(0, e)); out[2] = 0x81; out[3] = 0x80; out[7] = a ? 1 : 0; out[8] = out[9] = out[10] = out[11] = 0
  if (a) out.set([0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 1, 50], e)
  if (a) console.log(new Date().toISOString().slice(11, 23), 'DNS', labels.join('.')); await dns.send(out, from)
} })()
const b64 = (o: unknown) => btoa(JSON.stringify(o)).replaceAll('+', '-').replaceAll('/', '_').replaceAll('=', '')
Deno.serve({ port: 80, hostname: '0.0.0.0', onListen: () => { } }, async req => { const u = new URL(req.url); console.log(new Date().toISOString().slice(11, 23), 'WEB', req.method, u.host + u.pathname + u.search.slice(0, 60))
  if (u.pathname.endsWith('/openid-configuration')) return Response.json({ issuer: 'http://oauth.kobo.com', authorization_endpoint: 'http://oauth.kobo.com/authorize', token_endpoint: 'http://oauth.kobo.com/token', userinfo_endpoint: 'http://oauth.kobo.com/me' })
  if (u.host.startsWith('readingservices')) return await cloud(req, u.pathname, (...w) => console.log('   ', ...w))
  if (u.pathname === '/authorize') { console.log('   ', u.search.slice(0, 500)); return new Response(null, { status: 302, headers: { location: (u.searchParams.get('redirect_uri') ?? 'kobo://x') + '?code=abc&state=' + (u.searchParams.get('state') ?? '') } }) }
  if (u.pathname === '/token') { console.log('   ', (await req.text()).slice(0, 400)); const now = Math.floor(Date.now() / 1000), jwt = `${b64({ alg: 'none', typ: 'JWT' })}.${b64({ iss: 'http://oauth.kobo.com', aud: 'x', sub: '11111111-2222-4333-8444-555555555555', iat: now, nbf: now, exp: now + 36000 })}.x`; return Response.json({ access_token: jwt, id_token: jwt, refresh_token: 'r', token_type: 'Bearer', expires_in: 36000 }) }
  return u.pathname === '/generate_204' ? new Response(null, { status: 204 }) : new Response('<?xml version="1.0"?><buildinfo/>', { headers: { 'content-type': 'text/xml' } }) })
