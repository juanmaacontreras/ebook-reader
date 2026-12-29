// Atril → Bitácora: the inbox Atril publishes in Bitácora's `buckets` table, row
// `<USER_KEY>::atril`. Atril is its only writer; Bitácora (app and web) only reads it and
// turns it into its own activities and sessions (AtrilImport in the time-tracker repo).
// The format is the contract between the two projects: docs/bitacora.md here and
// docs/atril.md there. Pure, so it is tested without the network (logic_test.ts).
// And the way back: what he timed there by hand is a book on paper, and it is reading too (`onPaper`).

export const VERSION = 1
export const DAYS = 60

export interface SessionRow {
  id: string; book_id: string | null; kind: 'read' | 'listen'
  started_at: string; seconds: number; updated_at: string
}
export interface BookRow { id: string; title: string; author: string | null; subject: string | null }

export interface Inbox {
  v: number
  profile: string
  books: { id: string; title: string; author: string | null; subject: string | null }[]
  sessions: { id: string; bookId: string; kind: 'read' | 'listen'; start: number; seconds: number; updatedAt: number }[]
}

/** The inbox for these rows: sessions with a book and some time, the books they use, both
 *  in a stable order so that the same data always gives the same JSON. */
export function buildInbox(sessions: SessionRow[], books: BookRow[], profile: string): Inbox {
  const byId = new Map(books.map(b => [b.id, b]))
  const out = sessions
    .filter(s => s.book_id && byId.has(s.book_id) && s.seconds > 0)
    .map(s => ({
      id: s.id, bookId: s.book_id!, kind: s.kind, start: Date.parse(s.started_at),
      seconds: Math.round(s.seconds), updatedAt: Date.parse(s.updated_at),
    }))
    .filter(s => Number.isFinite(s.start) && Number.isFinite(s.updatedAt))
    .sort((a, b) => a.start - b.start || (a.id < b.id ? -1 : 1))
  const used = new Set(out.map(s => s.bookId))
  const bookList = books
    .filter(b => used.has(b.id))
    .map(b => ({ id: b.id, title: b.title, author: b.author || null, subject: b.subject || null }))
    .sort((a, b) => (a.id < b.id ? -1 : 1))
  return { v: VERSION, profile, books: bookList, sessions: out }
}

/** JSON with object keys sorted: Postgres keeps jsonb keys in its own order, so the row read
 *  back never matches JSON.stringify of what was written. */
export function canonical(x: unknown): string {
  if (Array.isArray(x)) return `[${x.map(canonical).join(',')}]`
  if (x && typeof x === 'object') {
    const o = x as Record<string, unknown>
    return `{${Object.keys(o).sort().map(k => `${JSON.stringify(k)}:${canonical(o[k])}`).join(',')}}`
  }
  return JSON.stringify(x ?? null)
}

/** Same content: writing it again would only wake Bitácora's devices for nothing. */
export function sameInbox(a: unknown, b: Inbox): boolean {
  return canonical(a) === canonical(b)
}

/** Oldest start sent: sessions older than this stay in Bitácora but leave the inbox. */
export function since(now: Date): string {
  return new Date(now.getTime() - DAYS * 86400e3).toISOString()
}

// ---- Bitácora → Atril: books on paper --------------------------------------------------------

/** What is read of Bitácora's own row, as it keeps it (its docs/atril.md, "El camino de vuelta"). */
export interface Tracker {
  activities: { id: string; name?: string; type?: string; deleted?: boolean }[] | null
  categories: { id: string; name?: string; deleted?: boolean }[] | null
  sessions: { id: string; actId?: string; start?: number; end?: number; deleted?: boolean }[] | null
}
export interface Span { started_at: string; seconds: number }
/** A row of `reading_sessions`. `title`: how Bitácora calls it, when it is no book of Atril's. */
export interface Paper { id: string; book_id: string | null; title: string | null; started_at: string; ended_at: string; seconds: number }

const LEAST = 60_000

/** A name to compare: Bitácora's own rule (AtrilImport.key), so both sides pair the same ones. */
export function key(s: string): string {
  return s.toLowerCase().normalize('NFD').replace(/\p{M}+/gu, '').replace(/\([^)]*\)/g, ' ').replace(/[^a-z0-9]+/g, ' ')
    .split(' ').filter(w => w.length > 2).join(' ')
}

/** Always the same id for the same session there. */
export async function idOf(session: string): Promise<string> {
  const b = new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(`bitacora|${session}`))).slice(0, 16)
  b[6] = b[6] & 0x0f | 0x80; b[8] = b[8] & 0x3f | 0x80
  const h = [...b].map(x => x.toString(16).padStart(2, '0')).join('')
  return `${h.slice(0, 8)}-${h.slice(8, 12)}-${h.slice(12, 16)}-${h.slice(16, 20)}-${h.slice(20)}`
}

/** The sessions timed by hand of the activities under "Libro". `read`: every session of Atril's own. The stopwatch may have
 *  been running while he read here: that time is counted already, and if it is half of the session or more, all of it is. */
export async function onPaper(from: Tracker, books: BookRow[], read: Span[]): Promise<Paper[]> {
  const libro = new Set((from.categories ?? []).filter(c => !c.deleted && key(c.name ?? '') === 'libro').map(c => c.id))
  const acts = new Map((from.activities ?? []).filter(a => !a.deleted && libro.has(a.type ?? '')).map(a => [a.id, a.name ?? '']))
  const byName = new Map(books.map(b => [key(b.title), b.id]))
  const spans = read.filter(r => r.seconds > 0).map(r => [Date.parse(r.started_at), Date.parse(r.started_at) + r.seconds * 1000]).sort((a, b) => a[0] - b[0])
  const out: Paper[] = []
  for (const s of from.sessions ?? []) {
    const name = acts.get(s.actId ?? ''), start = s.start ?? 0, end = s.end ?? 0
    if (name === undefined || s.deleted || s.id.startsWith('atril-') || end - start < LEAST) continue
    let known = 0, upTo = start
    for (const [a, b] of spans) { if (a >= end) break; const x = Math.max(a, upTo), y = Math.min(b, end); if (y > x) { known += y - x; upTo = y } }
    if (known * 2 >= end - start || end - start - known < LEAST) continue
    const book = byName.get(key(name)) ?? null
    out.push({ id: await idOf(s.id), book_id: book, title: book ? null : name.replace(/\s*\([^)]*\)\s*$/, '').trim() || name,
      started_at: new Date(start).toISOString(), ended_at: new Date(end).toISOString(), seconds: Math.round((end - start - known) / 1000) })
  }
  return out
}

/** What has to be written: the new ones, those that changed, and with no time the ones that are not there any more (a row
 *  that goes leaves the devices nothing to hear of). */
export function paperChanges(want: Paper[], have: Paper[]): Paper[] {
  const at = (t: string) => Date.parse(t), old = new Map(have.map(p => [p.id, p])), ids = new Set(want.map(p => p.id))
  const same = (a: Paper, b: Paper) => a.book_id === b.book_id && a.title === b.title && a.seconds === b.seconds && at(a.started_at) === at(b.started_at) && at(a.ended_at) === at(b.ended_at)
  return [...want.filter(p => { const o = old.get(p.id); return !o || !same(p, o) }), ...have.filter(p => p.seconds > 0 && !ids.has(p.id)).map(p => ({ ...p, seconds: 0 }))]
}
