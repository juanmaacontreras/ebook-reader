import { describe, expect, it, vi } from 'vitest'

const rows: ReadingSession[] = []
vi.mock('../src/data/db', () => ({ db: { all: async () => rows }, kv: { get: async () => undefined } }))
vi.mock('../src/data/files', () => ({ local: {} }))
vi.mock('../src/data/store', () => ({ books: { all: async () => [{ id: 'b', language: 'es', status: 'to_read' }] }, highlights: { all: async () => [] }, positions: {} }))
vi.mock('../src/data/sync', () => ({ syncSoon: () => {} }))

const { langPace, loadStats, sittings } = await import('../src/data/stats')
import type { ReadingSession } from '../src/data/types'

const NOW = new Date('2026-10-22T12:00:00').getTime()
const DAY = 86400e3
// A session `daysAgo` with `minutes` of clean reading at `wpm`.
const s = (daysAgo: number, minutes: number, wpm: number): ReadingSession => ({
  id: String(Math.random()), book_id: 'b', kind: 'read', device: null, device_kind: null,
  started_at: new Date(NOW - daysAgo * DAY).toISOString(), ended_at: '', seconds: minutes * 60, words: 0,
  pace_words: wpm * minutes, pace_seconds: minutes * 60, updated_at: '',
})

describe('langPace', () => {
  it('compares the last 30 days with 3 months earlier', () => {
    const p = langPace('es', [s(100, 30, 200), s(10, 30, 250)], NOW)
    expect(p).toMatchObject({ now: 250, before: 200, beforeKind: 'months3', monthly: false })
  })

  it('falls back to the first month when there is nothing 3 months back', () => {
    const p = langPace('es', [s(70, 30, 220), s(10, 30, 240)], NOW)
    expect(p).toMatchObject({ now: 240, before: 220, beforeKind: 'start' })
  })

  it('says the speed of the last two hours of reading, once there are two', () => {
    const p = langPace('es', [s(20, 300, 180), s(3, 60, 200), s(1, 90, 240)], NOW)       // of the one before, only half an hour
    expect(p).toMatchObject({ lately: 230, now: Math.round((300 * 180 + 60 * 200 + 90 * 240) / 450), days: 30 })
    expect(langPace('es', [s(3, 60, 200), s(1, 50, 240)], NOW).lately).toBeNull()
    expect(langPace('es', [s(80, 120, 210), s(1, 5, 300)], NOW)).toMatchObject({ days: 90 })
  })

  it('needs 10 minutes for a number and 20 for a point in the chart', () => {
    const p = langPace('es', [s(10, 5, 250)], NOW)
    expect(p.now).toBeNull()
    const q = langPace('es', [s(3, 15, 250), s(10, 25, 230), s(17, 25, 210)], NOW)
    expect(q.now).toBe(Math.round((15 * 250 + 25 * 230 + 25 * 210) / 65))
    expect(q.series.map(x => x.wpm)).toEqual([210, 230])
  })

  it('switches to monthly points after half a year', () => {
    const p = langPace('es', [s(250, 30, 200), s(220, 30, 210), s(10, 30, 250)], NOW)
    expect(p.monthly).toBe(true)
    expect(p.series).toHaveLength(3)
  })

  it('says where most sessions fall, how much reading is behind the number, and the speed per device', () => {
    const on = (kind: 'phone' | 'ereader', x: ReadingSession): ReadingSession => ({ ...x, device_kind: kind })
    const phone = [180, 190, 195, 200, 200, 205, 210, 220, 260].map((w, i) => on('phone', s(i + 1, 20, w)))
    const p = langPace('es', [...phone, on('ereader', s(3, 60, 210)), s(2, 2, 400)], NOW)
    expect(p.spread).toEqual([190, 220])            // the middle 80% of the time; the 2 min session doesn't count
    expect(p.basis).toBe((9 * 20 + 60 + 2) * 60)
    expect(p.devices).toEqual([{ kind: 'phone', wpm: 207 }, { kind: 'ereader', wpm: 210 }])
  })

  it('gives no usual range from a handful of sessions', () => {
    expect(langPace('es', [s(3, 30, 200), s(2, 30, 220)], NOW).spread).toBeNull()
  })
})

describe('loadStats', () => {
  it("counts the Kobo's minutes once, and the speed of its timed pages", async () => {
    const at = (min: number) => new Date(Date.now() - 86400e3 + min * 60_000).toISOString()
    const kobo = { book_id: 'b', kind: 'read', device: 'kobo:1', device_kind: 'ereader', words: 0, updated_at: '' } as const
    rows.push(
      { ...kobo, id: 'minutes', started_at: at(0), ended_at: at(30), seconds: 1800, words: 6000, pace_words: 0, pace_seconds: 0 },
      { ...kobo, id: 'pages', started_at: at(2), ended_at: at(28), seconds: 0, pace_words: 4400, pace_seconds: 1200 })
    const st = await loadStats()
    expect([...st.daily.values()]).toEqual([{ read: 1800, listen: 0 }])
    expect(st.devices).toEqual([['ereader', 1800]])
    expect(st.perBook[0]).toMatchObject({ seconds: 1800, wpm: 220 })
    expect(st.pace.read[0].now).toBe(220)
  })
})

describe('sittings', () => {
  const at = (min: number, minutes: number, more: Partial<ReadingSession> = {}): ReadingSession => ({ ...s(0, minutes, 200), device_kind: 'ereader',
    started_at: new Date(NOW + min * 60_000).toISOString(), ended_at: new Date(NOW + (min + minutes) * 60_000).toISOString(), ...more })
  const brief = (rows: ReadingSession[]) => sittings(rows).map(x => [x.device, (x.start.getTime() - NOW) / 60_000, (x.end.getTime() - NOW) / 60_000, x.seconds / 60])

  it('joins what the Kobo told in many rows, newest first', () => {
    expect(brief([at(12, 3), at(0, 1), at(1, 10), at(40, 5)])).toEqual([['ereader', 40, 45, 5], ['ereader', 0, 15, 14]])
  })
  it('keeps apart another book, another device and paper, and leaves out what lasted seconds', () => {
    expect(brief([at(0, 10), at(10, 5, { device_kind: 'phone' }), at(16, 0.5, { book_id: 'c' }), at(20, 30, { device_kind: 'paper', book_id: null, title: 'Los escarabajos' })]))
      .toEqual([['paper', 20, 50, 30], ['phone', 10, 15, 5], ['ereader', 0, 10, 10]])
  })
  it('ignores the rows that carry only a speed', () => expect(brief([at(0, 10), at(2, 5, { seconds: 0 })])).toEqual([['ereader', 0, 10, 10]]))
})
