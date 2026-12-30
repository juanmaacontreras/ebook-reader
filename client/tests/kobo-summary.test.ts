// The Kobo's "Resumen" says what the app's says: the same sessions, added up by the function (supabase/functions/kobo/addon.ts)
// and by the app (data/stats.ts).
import { afterEach, describe, expect, it, vi } from 'vitest'
import { type Hour, type Row, summaryOf, thisMonday, type Timed } from '../../supabase/functions/kobo/addon.ts'
import type { Book, ReadingSession } from '../src/data/types'

const rows: ReadingSession[] = []
const lib = [
  { id: 'a', title: 'A', author: 'Aa', language: 'es', status: 'reading', finished_at: null }, { id: 'b', title: 'B', author: null, language: 'es', status: 'reading', finished_at: null },
  { id: 'c', title: 'C', author: null, language: 'en', status: 'finished', finished_at: '2026-05-10T12:00:00Z' }, { id: 'd', title: 'D', author: null, language: 'es', status: 'finished', finished_at: '2026-11-10T12:00:00Z' },
  { id: 'e', title: 'E', author: null, language: 'es', status: 'finished', finished_at: '2025-11-10T12:00:00Z' },
] as unknown as Book[]
vi.mock('../src/data/db', () => ({ db: { all: async () => rows }, kv: { get: async () => undefined } }))
vi.mock('../src/data/files', () => ({ local: { get: async () => null } }))
vi.mock('../src/data/store', () => ({ books: { all: async () => lib }, highlights: { all: async () => [] }, positions: { get: async () => null }, deviceId: async () => 'x' }))
vi.mock('../src/data/sync', () => ({ syncSoon: () => {}, pushSoon: () => {} }))
const { loadStats, periodBuckets, periodTotal, splitTotal } = await import('../src/data/stats')

const MIN = 60_000, HOUR = 60 * MIN
let seed = 7
const random = (n: number) => (seed = (seed * 48271) % 2147483647) % n

// As the view `reading_hours` gives them (index.ts, summary).
function byHour(l: ReadingSession[]): Hour[] {
  const out = new Map<string, Hour>()
  for (const r of l) {
    const hour = new Date(Math.floor(Date.parse(r.started_at) / HOUR) * HOUR).toISOString(), key = `${r.book_id}|${hour}`
    const h = out.get(key) ?? { book_id: r.book_id, hour, seconds: 0 }
    h.seconds += r.seconds
    out.set(key, h)
  }
  return [...out.values()]
}

describe("the Kobo's summary", () => {
  afterEach(() => vi.useRealTimers())

  for (const when of ['2026-12-28T00:40:00', '2026-12-30T22:31:00', '2027-01-03T23:59:00', '2026-12-31T09:05:00']) it(`says what the app says, ${when}`, async () => {
    const now = new Date(when).getTime(), zone = -new Date(now).getTimezoneOffset()
    vi.useFakeTimers({ now, toFake: ['Date'] })
    rows.length = 0
    for (let i = 0; i < 600; i++) {
      const start = now - (1 + random(24 * 60 * 21)) * MIN, minutes = 1 + random(25), timed = random(3) === 0, book_id = ['a', 'b', 'd', null][random(4)], listen = random(6) === 0
      rows.push({
        id: String(i), book_id, kind: listen ? 'listen' : 'read', device: 'x', device_kind: 'phone', started_at: new Date(start).toISOString(), ended_at: new Date(start + minutes * MIN).toISOString(),
        seconds: minutes * 60, words: 0, pace_words: timed ? minutes * (180 + random(60)) : 0, pace_seconds: timed ? minutes * 60 : 0, updated_at: '',
      })
    }
    // The Kobo's: reports one after the other with no speed of their own, and some with their pages timed.
    for (let i = 0; i < 60; i++) {
      let at = now - (60 + random(24 * 60 * 40)) * MIN
      const book_id = ['a', 'b'][random(2)], timed = random(3) === 0, from = at
      const kobo = (start: number, minutes: number, words: number, pace: number) => rows.push({
        id: `k${rows.length}`, book_id, kind: 'read', device: 'k', device_kind: 'ereader', started_at: new Date(start).toISOString(), ended_at: new Date(start + minutes * MIN).toISOString(),
        seconds: pace ? 0 : minutes * 60, words, pace_words: pace, pace_seconds: pace ? minutes * 60 : 0, updated_at: '',
      })
      for (let n = 1 + random(6); n; n--) { const minutes = 1 + random(6); kobo(at, minutes, random(8) ? minutes * (150 + random(120)) : 0, 0); at += minutes * MIN + random(3) * 60_000 }
      if (timed) kobo(from, Math.max(1, Math.round((at - from) / MIN)), 0, Math.max(1, Math.round((at - from) / MIN)) * (190 + random(50)))
    }
    const st = await loadStats(), since = thisMonday(now, zone), told = rows.map(r => ({ ...r, title: null })) as Row[]
    const s = summaryOf({ books: lib, device: [], hours: byHour(rows.filter(r => Date.parse(r.started_at) >= since)), rows: told, all: byHour(rows.filter(r => r.book_id === 'a' || r.book_id === 'b')), timed: rows.filter(r => r.kind === 'read') as Timed[] }, now, zone)

    const days = periodBuckets(st, 'week')
    expect(s.days.length).toBe(1 + (new Date(now).getDay() + 6) % 7)
    expect(s.days).toEqual(days.slice(0, s.days.length).map(splitTotal))
    expect(s.days.reduce((a, b) => a + b, 0)).toBe(splitTotal(periodTotal(st, 'week')))
    expect(s.finished.count).toBe(st.finished.length)
    for (const id of ['a', 'b']) expect(s.books.find(b => b.book === id)!.seconds).toBe(st.reading.find(p => p.book.id === id)!.seconds)
    expect(s.pace).toEqual({ now: st.pace.read[0].lately, usual: st.pace.read[0].now })
    const last = st.sittings[0]
    expect(s.last).toMatchObject({ book: last.book ?? '', from: last.start.toISOString(), to: last.end.toISOString(), seconds: last.seconds })
  })
})
