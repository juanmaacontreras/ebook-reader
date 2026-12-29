// Between Atril and Bitácora (the time tracker, a separate project with its own Supabase), both ways:
// the reading and listening sessions go to the inbox row `<BITACORA_BUCKET>::atril` of its `buckets` table, and what he
// timed there by hand under "Libro", a book on paper, comes back as sessions of his here. Called every minute by pg_cron
// (supabase/bitacora.sql): three tiny reads when there is nothing new, and it writes only what changed. See docs/bitacora.md.
//
// Secrets (supabase secrets set): BITACORA_URL, BITACORA_KEY (its anon key), BITACORA_BUCKET
// (its USER_KEY), BITACORA_PROFILE (the Bitácora profile that receives them, "default"),
// ATRIL_USER (whose sessions) and BITACORA_CRON_SECRET (what pg_cron sends).

import { type BookRow, buildInbox, onPaper, type Paper, paperChanges, sameInbox, type SessionRow, since, type Span, type Tracker } from './logic.ts'

const env = (k: string) => Deno.env.get(k) ?? ''
const URL_BASE = env('SUPABASE_URL')
function secretKey(): string {
  try {
    const keys = JSON.parse(env('SUPABASE_SECRET_KEYS') || '{}') as Record<string, string>
    const k = keys.default ?? Object.values(keys)[0]
    if (k) return k
  } catch { /* not set */ }
  return env('SUPABASE_SERVICE_ROLE_KEY')
}
const KEY = secretKey()

function auth(key: string, extra: Record<string, string> = {}): Record<string, string> {
  const h: Record<string, string> = { apikey: key, ...extra }
  if (key.startsWith('eyJ')) h.Authorization = `Bearer ${key}`
  return h
}

async function get<T>(url: string, key: string): Promise<T> {
  const res = await fetch(url, { headers: auth(key, { Accept: 'application/json' }) })
  if (!res.ok) throw new Error(`GET ${url.split('?')[0]}: ${res.status} ${await res.text()}`)
  return await res.json() as T
}

// All the rows: the server gives a thousand at a time at most.
async function every<T>(url: string, key: string): Promise<T[]> {
  const out: T[] = []
  for (;;) {
    const some = await get<T[]>(`${url}&limit=1000&offset=${out.length}`, key)
    out.push(...some)
    if (some.length < 1000) return out
  }
}

async function post(url: string, key: string, body: unknown): Promise<void> {
  const res = await fetch(url, { method: 'POST', headers: auth(key, { 'Content-Type': 'application/json', Prefer: 'resolution=merge-duplicates,return=minimal' }), body: JSON.stringify(body) })
  if (!res.ok) throw new Error(`POST ${url.split('?')[0]}: ${res.status} ${await res.text()}`)
}

const user = env('ATRIL_USER'), profile = env('BITACORA_PROFILE') || 'default', there = env('BITACORA_URL').replace(/\/$/, ''), bkey = env('BITACORA_KEY'), base = env('BITACORA_BUCKET')
const mine = `user_id=eq.${user}`, OURS = 'or=(device_kind.is.null,device_kind.neq.paper)'         // not the ones that came from there
const row = (k: string) => `${there}/rest/v1/buckets?user_key=eq.${encodeURIComponent(k)}`

async function send(books: BookRow[]): Promise<boolean> {
  const sessions = await every<SessionRow>(
    `${URL_BASE}/rest/v1/reading_sessions?select=id,book_id,kind,started_at,seconds,updated_at&${mine}&${OURS}&started_at=gte.${encodeURIComponent(since(new Date()))}&order=started_at,id`, KEY)
  const inbox = buildInbox(sessions, books, profile), inboxKey = `${base}::atril`
  const rows = await get<{ data: unknown }[]>(`${row(inboxKey)}&select=data`, bkey)
  if (sameInbox(rows[0]?.data, inbox)) return false
  await post(`${there}/rest/v1/buckets?on_conflict=user_key`, bkey, [{ user_key: inboxKey, data: inbox, updated_at: Date.now() }])
  return true
}

async function take(books: BookRow[], from: string): Promise<number> {
  const [rows, read, have] = await Promise.all([
    get<Tracker[]>(`${row(from)}&select=activities:data->activities,categories:data->categories,sessions:data->sessions`, bkey),
    every<Span>(`${URL_BASE}/rest/v1/reading_sessions?select=started_at,seconds&${mine}&${OURS}&seconds=gt.0&order=started_at,id`, KEY),
    every<Paper>(`${URL_BASE}/rest/v1/reading_sessions?select=id,book_id,title,started_at,ended_at,seconds&${mine}&device_kind=eq.paper&order=started_at,id`, KEY),
  ])
  if (!rows.length) return 0                                 // no such row is not the same as nothing read
  const changes = paperChanges(await onPaper(rows[0], books, read), have)
  if (changes.length) await post(`${URL_BASE}/rest/v1/reading_sessions?on_conflict=id`, KEY,
    changes.map(p => ({ ...p, user_id: user, kind: 'read', device: 'bitacora', device_kind: 'paper', updated_at: new Date().toISOString() })))
  return changes.length
}

interface State { sessions_at: string | null; books_at: string | null; bucket_at: number | null }

Deno.serve(async req => {
  const secret = env('BITACORA_CRON_SECRET')
  if (!secret || req.headers.get('x-cron-secret') !== secret) return new Response('forbidden', { status: 403 })
  try {
    const from = profile === 'default' ? base : `${base}::${profile}`
    const newest = (table: string, and = '') => get<{ synced_at: string }[]>(`${URL_BASE}/rest/v1/${table}?select=synced_at&${mine}${and}&order=synced_at.desc&limit=1`, KEY)
    const [was, sessions, book, bucket] = await Promise.all([
      get<State[]>(`${URL_BASE}/rest/v1/bitacora_sync?select=sessions_at,books_at,bucket_at&${mine}`, KEY),
      newest('reading_sessions', `&${OURS}`), newest('books'), get<{ updated_at: number }[]>(`${row(from)}&select=updated_at`, bkey),
    ])
    const now: State = { sessions_at: sessions[0]?.synced_at ?? null, books_at: book[0]?.synced_at ?? null, bucket_at: bucket[0]?.updated_at ?? null }
    if (was[0] && was[0].sessions_at === now.sessions_at && was[0].books_at === now.books_at && was[0].bucket_at === now.bucket_at) return Response.json({ news: false })
    const books = await every<BookRow>(`${URL_BASE}/rest/v1/books?select=id,title,author,subject&${mine}&order=id`, KEY)
    // One that fails doesn't stop the other; what was looked at is noted only if both went well, so the next minute tries again.
    const [sent, taken] = await Promise.allSettled([send(books), take(books, from)])
    for (const r of [sent, taken]) if (r.status === 'rejected') throw r.reason
    await post(`${URL_BASE}/rest/v1/bitacora_sync?on_conflict=user_id`, KEY, [{ user_id: user, ...now }])
    return Response.json({ news: true, sent: (sent as PromiseFulfilledResult<boolean>).value, taken: (taken as PromiseFulfilledResult<number>).value })
  } catch (e) {
    console.error(e)
    return new Response(String(e), { status: 500 })
  }
})
