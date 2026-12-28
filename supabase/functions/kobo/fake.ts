// Supabase in memory, for the tests: the few things of PostgREST and Storage that index.ts asks for, with the
// triggers of supabase/schema.sql that decide what is kept (`synced`, `lww`, `place`). Not part of what is deployed.

// deno-lint-ignore no-explicit-any
export type Row = Record<string, any>
const SYNCED = ['books', 'positions', 'highlights', 'reading_sessions'], KEYS: Record<string, string> = { positions: 'book_id' }

export class Fake {
  tables: Record<string, Row[]> = {}
  files = new Map<string, Uint8Array>()        // Storage: "<user>/<book>/kepub.json"
  asked: string[] = []                         // what came from outside Supabase: the store's requests
  reads: string[] = []                         // each time that a file was read
  outside: (url: string, init?: RequestInit) => Response | null = () => null
  private clock = 0

  constructor(readonly base: string) {}

  table(name: string): Row[] { return this.tables[name] ??= [] }
  add(name: string, row: Row): Row { const r = { ...row }; this.stamp(name, r); this.table(name).push(r); return r }

  // Each write a little later than the one before, as in the database.
  private stamp(name: string, r: Row) { if (SYNCED.includes(name) || name === 'deleted_books') r.synced_at = new Date(this.clock = Math.max(Date.now(), this.clock + 1)).toISOString() }

  async fetch(url: string, init: RequestInit = {}): Promise<Response> {
    const u = new URL(url)
    if (u.origin !== new URL(this.base).origin) { this.asked.push(url); return this.outside(url, init) ?? new Response('', { status: 404 }) }
    const [, , , name, rpc] = u.pathname.split('/')
    if (u.pathname.startsWith('/storage/v1/object/library/')) {
      const name = decodeURIComponent(u.pathname.slice('/storage/v1/object/library/'.length)), f = this.files.get(name); this.reads.push(name)
      return f ? new Response(f as BodyInit, { headers: { 'content-length': String(f.length) } }) : new Response('', { status: 404 })
    }
    if (name === 'rpc') return Response.json(rpc === 'kobo_kepub_sizes' ? [...this.files].filter(([p]) => p.endsWith('/book.kepub.epub')).map(([p, f]) => ({ book_id: p.split('/')[1], bytes: f.length })) : [])
    const method = init.method ?? 'GET', body = init.body ? JSON.parse(await new Response(init.body).text()) : null
    const prefer = new Headers(init.headers).get('prefer') ?? ''
    if (method === 'POST') {
      const kept = this.insert(name, Array.isArray(body) ? body : [body], u.searchParams.get('on_conflict')?.split(',') ?? null, prefer)
      return prefer.includes('return=representation') ? Response.json(kept, { status: 201 }) : new Response(null, { status: 201 })
    }
    const found = (name === 'reading_hours' ? byHour(this.table('reading_sessions')) : this.table(name)).filter(r => matches(r, u.searchParams))
    if (method === 'PATCH') { for (const r of found) this.update(name, r, body); return prefer.includes('return=representation') ? Response.json(found) : new Response(null, { status: 204 }) }
    if (method === 'DELETE') { this.tables[name] = this.table(name).filter(r => !found.includes(r)); return new Response(null, { status: 204 }) }
    const order = (u.searchParams.get('order') ?? '').split(',').filter(Boolean).map(x => x.split('.'))
    if (order.length) found.sort((a, b) => order.reduce((n, [by, down]) => n || compare(a[by], b[by]) * (down === 'desc' ? -1 : 1), 0))
    const columns = u.searchParams.get('select')?.split(',')
    return Response.json(found.slice(0, Number(u.searchParams.get('limit') ?? 1000)).map(r => columns ? Object.fromEntries(columns.map(c => column(r, c))) : r))
  }

  // The rows that were kept: a trigger may leave one as it was.
  private insert(name: string, rows: Row[], conflict: string[] | null, prefer: string): Row[] {
    const keys = conflict ?? [KEYS[name] ?? 'id']
    return rows.filter(row => {
      const there = keys.every(k => row[k] !== undefined) ? this.table(name).find(r => keys.every(k => r[k] === row[k])) : undefined
      if (!there) return this.add(name, row)
      if (prefer.includes('merge-duplicates')) return this.update(name, there, row)
      if (!prefer.includes('ignore-duplicates')) throw new Error(`duplicate key in ${name}`)
      return false
    })
  }
  private update(name: string, r: Row, to: Row): boolean {
    if (SYNCED.includes(name) && to.updated_at && r.updated_at && Date.parse(to.updated_at) < Date.parse(r.updated_at)) return false      // lww_guard
    if (name === 'positions' && to.base && to.device !== r.device && Date.parse(r.updated_at) > Date.parse(to.base) && (to.section < r.section || (to.section === r.section && to.sentence < r.sentence))) return false      // place_guard
    Object.assign(r, to); if (name === 'positions') r.base = null; this.stamp(name, r)
    return true
  }
}

// "minutes:state->Statistics->SpentReadingMinutes": a name of its own for what is inside a column.
function column(r: Row, asked: string): [string, unknown] {
  const [, as, path] = /^(?:(\w+):)?(.+)$/.exec(asked)!
  return [as ?? path, path.split('->').reduce((v, k) => v?.[k], r) ?? null]
}

// The view `reading_hours`.
function byHour(rows: Row[]): Row[] {
  const out = new Map<string, Row>()
  for (const r of rows) {
    const hour = r.started_at.slice(0, 13) + ':00:00+00:00', key = [r.user_id, r.book_id, hour].join()
    const h = out.get(key) ?? { user_id: r.user_id, book_id: r.book_id, hour, seconds: 0, pace_words: 0, pace_seconds: 0 }
    h.seconds += r.seconds; if (r.kind === 'read') { h.pace_words += r.pace_words; h.pace_seconds += r.pace_seconds }
    out.set(key, h)
  }
  return [...out.values()]
}

const isTime = (v: unknown) => typeof v === 'string' && /^\d{4}-\d\d-\d\dT/.test(v)
const compare = (a: unknown, b: unknown) => { const [x, y] = isTime(a) && isTime(b) ? [Date.parse(a as string), Date.parse(b as string)] : [a ?? '', b ?? '']; return (x as string) < (y as string) ? -1 : (x as string) > (y as string) ? 1 : 0 }

// "a.gt.1,and(b.eq.2,c.lt.3)" → its parts, those in brackets whole.
function parts(s: string): string[] {
  const out = ['']; let depth = 0, quoted = false
  for (const c of s) { if (c === '"') quoted = !quoted; if (!quoted) depth += c === '(' ? 1 : c === ')' ? -1 : 0; if (c === ',' && !depth && !quoted) out.push(''); else out[out.length - 1] += c }
  return out
}
const either = (r: Row, s: string): boolean => parts(s).some(x => x.startsWith('and(') ? parts(x.slice(4, -1)).every(y => either(r, y)) : passes(r, x.slice(0, x.indexOf('.')), x.slice(x.indexOf('.') + 1)))

function matches(r: Row, asked: URLSearchParams): boolean {
  for (const [column, filter] of asked) {
    if (['select', 'order', 'limit', 'on_conflict'].includes(column)) continue
    if (!(column === 'or' ? either(r, filter.slice(1, -1)) : passes(r, column, filter))) return false
  }
  return true
}

function passes(r: Row, column: string, filter: string): boolean {
  const [, not, op, said] = /^(not\.)?(\w+)\.(.*)$/s.exec(filter)!, v = r[column] ?? null, value = /^".*"$/s.test(said) ? said.slice(1, -1) : said
  const same = (x: string) => v !== null && (isTime(v) && isTime(x) ? Date.parse(v) === Date.parse(x) : String(v) === x)
  const than = () => { const [x, y] = isTime(v) || isNaN(Number(v)) ? [v, value] : [Number(v), Number(value)]; return v === null ? NaN : compare(x, y) }
  const yes = op === 'is' ? (value === 'null' ? v === null : String(v ?? false) === value)
    : op === 'eq' ? same(value) : op === 'neq' ? v !== null && !same(value) : op === 'in' ? value.slice(1, -1).split(',').some(same)
    : op === 'gt' ? than() > 0 : op === 'gte' ? than() >= 0 : op === 'lt' ? than() < 0
    : (() => { throw new Error(`the fake database doesn't know "${op}"`) })()
  return yes !== !!not
}

// The function itself, answering without a network: its fetch goes to `fake`, and what it would serve comes back.
export async function serve(fake: Fake): Promise<(req: Request) => Promise<Response>> {
  let handler: ((req: Request) => Promise<Response>) | null = null
  const real = Deno.serve
  Deno.env.set('SUPABASE_URL', fake.base); Deno.env.set('SUPABASE_SERVICE_ROLE_KEY', 'test')
  globalThis.fetch = ((url: string | URL | Request, init?: RequestInit) => fake.fetch(String(url instanceof Request ? url.url : url), init)) as typeof fetch
  // deno-lint-ignore no-explicit-any
  ;(Deno as any).serve = (h: typeof handler) => { handler = h }
  try { await import('./index.ts') } finally { (Deno as { serve: typeof real }).serve = real }
  return handler!
}
