// The Kobo's "Resumen" says what the app's says: the same sessions, added up by the function (supabase/functions/kobo/addon.ts)
// and by the app (data/stats.ts).
import { afterEach, describe, expect, it, vi } from 'vitest'
import { type Hour, lastMonday, summaryOf } from '../../supabase/functions/kobo/addon.ts'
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
const { loadStats, periodBuckets, periodTotals, splitTotal } = await import('../src/data/stats')

const MIN = 60_000, HOUR = 60 * MIN, DAY = 24 * HOUR, WEEK = 7 * DAY
let seed = 7
const random = (n: number) => (seed = (seed * 48271) % 2147483647) % n

// As the view `reading_hours` and the query of the last hour give them (index.ts, summary).
function byHour(l: ReadingSession[]): Hour[] {
  const out = new Map<string, Hour>()
  for (const r of l) {
    const hour = new Date(Math.floor(Date.parse(r.started_at) / HOUR) * HOUR).toISOString(), key = `${r.book_id}|${hour}`
    const h = out.get(key) ?? { book_id: r.book_id, hour, seconds: 0, pace_words: 0, pace_seconds: 0 }
    h.seconds += r.seconds; if (r.kind === 'read') { h.pace_words += r.pace_words; h.pace_seconds += r.pace_seconds }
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
    const st = await loadStats(), since = lastMonday(now, zone), from = (l: ReadingSession[], a: number, b = Infinity) => l.filter(r => Date.parse(r.started_at) >= a && Date.parse(r.started_at) < b)
    const s = summaryOf({ books: lib, device: [], hours: byHour(from(rows, since)), late: from(rows, now - WEEK - (now - WEEK) % HOUR, now - WEEK), all: byHour(rows.filter(r => r.book_id === 'a' || r.book_id === 'b')) }, now, zone)

    const week = periodTotals(st, 'week'), days = periodBuckets(st, 'week')
    expect(s.days.length).toBe(8 + (new Date(now).getDay() + 6) % 7)
    expect(s.days.slice(7)).toEqual(days.slice(0, s.days.length - 7).map(splitTotal))
    expect(s.days.slice(7).reduce((a, b) => a + b, 0)).toBe(splitTotal(week.now))
    expect(s.before).toBe(splitTotal(week.before))
    expect([s.finished.count, s.finished.last.map(b => b.title)]).toEqual([st.finished.length, st.finished.map(b => b.title)])
    for (const id of ['a', 'b']) {
      const x = st.perBook.find(p => p.book.id === id)!, y = s.books.find(b => b.book === id)!, first = x.first!
      expect([y.seconds, y.first, y.pace]).toEqual([x.seconds, `${first.getFullYear()}-${String(first.getMonth() + 1).padStart(2, '0')}-${String(first.getDate()).padStart(2, '0')}`, x.wpm])
    }
  })
})
