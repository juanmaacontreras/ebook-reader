// Numbers for the "Resumen" screen, computed on the device from the synced
// reading sessions (data/sessions.ts), books, positions and highlights.

import { gunzipJson } from '../book/manifest'
import { kv } from './db'
import { local } from './files'
import { langOf, PACE, sessions, withEreaderPace, wordIndex } from './sessions'
import { books, highlights, positions } from './store'
import type { Book, DeviceKind, Manifest, ReadingSession } from './types'

export type Period = 'week' | 'month' | 'year'
export interface Split { read: number; listen: number }
export interface Bucket extends Split { label: string; title: string; current: boolean }

export interface BookStats {
  book: Book
  seconds: number
  first: Date | null
  last: Date | null
  highlights: number
  notes: number
  wpm: number | null          // clean pages of this book
}

// Reading speed in one language: now (last 30 days, or 90 if that's too little),
// a reference to compare with (3 months earlier, else the first month with
// data) and its evolution week by week (month by month after half a year).
export interface LangPace {
  lang: string
  now: number | null
  lately: number | null                       // in the last two hours of reading, as on the Kobo; null while there aren't two
  days: number                                // what `now` covers
  before: number | null
  beforeKind: 'months3' | 'start'
  series: { start: Date; wpm: number; minutes: number }[]
  monthly: boolean
  basis: number                               // seconds of clean reading behind `now`
  spread: [number, number] | null             // where most sessions fall (last 90 days)
  devices: { kind: DeviceKind; wpm: number }[]  // last 90 days, most read first
}

export interface Stats {
  empty: boolean
  sessions: ReadingSession[]
  daily: Map<string, Split>                   // local date key → seconds
  finished: Book[]                            // this year, newest first
  goal: number | null
  pace: { read: LangPace[]; listen: number | null }  // words per minute; read per language, most read first; listen at the current rate
  rate: number
  reading: { book: Book; seconds: number; fraction: number; left: number | null }[]  // the open ones, last read first; seconds so far and to the end (listening, with no reading speed yet)
  sittings: Sitting[]                         // newest first
  hours: number[]                             // seconds per hour of day
  devices: [DeviceKind, number][]             // seconds, most used first
  perBook: BookStats[]
}

export const dayKey = (d: Date) => `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`
export const splitTotal = (s: Split) => s.read + s.listen
const DAY = 86400e3
const PACE_MIN_SECONDS = 10 * 60     // a speed needs at least this much clean reading
const POINT_MIN_SECONDS = 20 * 60    // a week (or month) in the chart too
const SESSION_MIN_SECONDS = 5 * 60   // a session counted for the usual range
const SPREAD_MIN_SESSIONS = 8
const LATELY_SECONDS = 2 * 3600      // why two hours: docs/decisions.md, 2026-12-30

export async function loadStats(): Promise<Stats> {
  const lib = await books.all()
  const bookById = new Map(lib.map(b => [b.id, b]))
  const all = withEreaderPace((await sessions.all()).filter(s => s.seconds > 0 || s.pace_seconds > 0), id => langOf(bookById.get(id ?? '')))
  const year = new Date().getFullYear()
  const daily = new Map<string, Split>()
  const hours = Array(24).fill(0) as number[]
  const devices = new Map<DeviceKind, number>()
  const byBook = new Map<string, { seconds: number; first: Date; last: Date }>()
  const since = Date.now() - PACE.habitualDays * DAY
  const listen = [0, 0]
  for (const s of all) {
    if (!s.seconds) continue                   // only a speed (the Kobo's timed pages): its time is in other rows
    const start = new Date(s.started_at)
    const k = dayKey(start)
    const d = daily.get(k) ?? { read: 0, listen: 0 }
    d[s.kind] += s.seconds
    daily.set(k, d)
    hours[start.getHours()] += s.seconds
    if (s.device_kind) devices.set(s.device_kind, (devices.get(s.device_kind) ?? 0) + s.seconds)
    if (s.book_id) {
      const b = byBook.get(s.book_id)
      const end = new Date(s.ended_at)
      if (!b) byBook.set(s.book_id, { seconds: s.seconds, first: start, last: end })
      else { b.seconds += s.seconds; if (start < b.first) b.first = start; if (end > b.last) b.last = end }
    }
    if (s.kind === 'listen' && start.getTime() > since && s.pace_seconds > 0) { listen[0] += s.pace_words; listen[1] += s.pace_seconds }
  }
  const wpm = ([w, sec]: number[]) => sec >= PACE_MIN_SECONDS ? Math.round(w / (sec / 60)) : null

  const clean = all.filter(s => s.kind === 'read' && s.pace_seconds > 0 && s.book_id && bookById.has(s.book_id))
  const langs = new Map<string, ReadingSession[]>()
  for (const s of clean) {
    const l = langOf(bookById.get(s.book_id!))
    langs.set(l, [...(langs.get(l) ?? []), s])
  }
  const read = [...langs].map(([l, ss]) => langPace(l, ss))
    .sort((a, b) => clean.filter(s => langOf(bookById.get(s.book_id!)) === b.lang).length - clean.filter(s => langOf(bookById.get(s.book_id!)) === a.lang).length)
  const bookPace = (id: string) => wpm(clean.filter(s => s.book_id === id).reduce((a, s) => [a[0] + s.pace_words, a[1] + s.pace_seconds], [0, 0]))
  const hls = await highlights.all()
  const finished = lib.filter(b => b.status === 'finished' && b.finished_at && new Date(b.finished_at).getFullYear() === year)
    .sort((a, b) => b.finished_at!.localeCompare(a.finished_at!))
  const perBook: BookStats[] = lib
    .filter(b => byBook.has(b.id) || b.status !== 'to_read')
    .map(b => {
      const x = byBook.get(b.id)
      const mine = hls.filter(h => h.book_id === b.id)
      return { book: b, seconds: x?.seconds ?? 0, first: x?.first ?? null, last: x?.last ?? (b.finished_at ? new Date(b.finished_at) : null),
        highlights: mine.length, notes: mine.filter(h => h.note).length, wpm: bookPace(b.id) }
    })
    .sort((a, b) => (b.last?.getTime() ?? 0) - (a.last?.getTime() ?? 0))

  const habitual = (b: Book) => {
    const ss = langs.get(langOf(b)) ?? []
    return wpm(ss.filter(s => Date.parse(s.started_at) > since).reduce((a, s) => [a[0] + s.pace_words, a[1] + s.pace_seconds], [0, 0]))
  }
  const rate = (await kv.get<number>('rate')) ?? 1
  const at1x = wpm(listen)
  const p = { read, listen: at1x ? Math.round(at1x * rate) : null }
  const reading: Stats['reading'] = []
  for (const { book, seconds } of perBook.filter(x => x.book.status === 'reading')) {
    const words = await wordsLeft(book), pace = habitual(book) ?? p.listen
    reading.push({ book, seconds, fraction: (await positions.get(book.id))?.fraction ?? 0, left: words !== null && pace ? words / pace * 60 : null })
  }

  return {
    empty: all.length === 0,
    sessions: all, daily, finished,
    goal: (await kv.get<number>('yearGoal')) ?? null,
    pace: p, rate, reading, sittings: sittings(all), hours,
    devices: [...devices].sort((a, b) => b[1] - a[1]),
    perBook,
  }
}

export function langPace(lang: string, ss: ReadingSession[], now = Date.now()): LangPace {
  const win = (from: number, to: number) => {
    let w = 0, sec = 0
    for (const s of ss) { const t = Date.parse(s.started_at); if (t >= from && t < to) { w += s.pace_words; sec += s.pace_seconds } }
    return sec >= PACE_MIN_SECONDS ? Math.round(w / (sec / 60)) : null
  }
  const days = win(now - 30 * DAY, now) !== null ? 30 : 90
  const current = win(now - days * DAY, now)
  const recent = (d: number) => ss.filter(s => Date.parse(s.started_at) >= now - d * DAY)
  const basis = recent(days).reduce((a, s) => a + s.pace_seconds, 0)
  // The usual range: the middle 80% of the reading time, session by session.
  const sorted = recent(90).filter(s => s.pace_seconds >= SESSION_MIN_SECONDS)
    .map(s => ({ wpm: Math.round(s.pace_words / (s.pace_seconds / 60)), minutes: s.pace_seconds / 60 })).sort((a, b) => a.wpm - b.wpm)
  const total = sorted.reduce((a, x) => a + x.minutes, 0)
  const quantile = (f: number) => { let acc = 0; for (const x of sorted) { acc += x.minutes; if (acc >= f * total) return x.wpm } return sorted.at(-1)!.wpm }
  const spread: LangPace['spread'] = sorted.length >= SPREAD_MIN_SESSIONS ? [quantile(0.1), quantile(0.9)] : null
  const byDevice = new Map<DeviceKind, [number, number]>()
  for (const s of recent(90)) if (s.device_kind) {
    const a = byDevice.get(s.device_kind) ?? [0, 0]
    byDevice.set(s.device_kind, [a[0] + s.pace_words, a[1] + s.pace_seconds])
  }
  const devices = [...byDevice].filter(([, a]) => a[1] >= PACE_MIN_SECONDS).sort((a, b) => b[1][1] - a[1][1])
    .map(([kind, a]) => ({ kind, wpm: Math.round(a[0] / (a[1] / 60)) }))
  let before = win(now - 120 * DAY, now - 90 * DAY)
  let beforeKind: LangPace['beforeKind'] = 'months3'
  const first = Math.min(...ss.map(s => Date.parse(s.started_at)))
  if (before === null && first < now - 60 * DAY) { before = win(first, first + 30 * DAY); beforeKind = 'start' }
  // Weekly points for the last half year; monthly when the history is longer.
  const monthly = first < now - 182 * DAY
  const buckets = new Map<number, { start: Date; w: number; s: number }>()
  for (const s of ss) {
    const d = new Date(s.started_at)
    const start = monthly ? new Date(d.getFullYear(), d.getMonth(), 1) : new Date(d.getFullYear(), d.getMonth(), d.getDate() - (d.getDay() + 6) % 7)
    const b = buckets.get(start.getTime()) ?? { start, w: 0, s: 0 }
    b.w += s.pace_words; b.s += s.pace_seconds
    buckets.set(start.getTime(), b)
  }
  const series = [...buckets.values()].filter(b => b.s >= POINT_MIN_SECONDS)
    .sort((a, b) => a.start.getTime() - b.start.getTime())
    .slice(monthly ? -24 : -26)
    .map(b => ({ start: b.start, wpm: Math.round(b.w / (b.s / 60)), minutes: Math.round(b.s / 60) }))
  let words = 0, seconds = 0
  for (const s of recent(90).sort((a, b) => Date.parse(b.started_at) - Date.parse(a.started_at))) {
    const part = Math.min(s.pace_seconds, LATELY_SECONDS - seconds)      // of the one that doesn't fit whole, its share
    words += s.pace_words * part / s.pace_seconds; seconds += part
    if (seconds >= LATELY_SECONDS) break
  }
  const lately = seconds >= LATELY_SECONDS ? Math.round(words / (seconds / 60)) : null
  return { lang, now: current, lately, days, before, beforeKind, series, monthly, basis, spread, devices }
}

export const setGoal = (n: number | null) => kv.set('yearGoal', n)

// Words from the synced position to the end, from the manifest on this device
// (never downloaded just for this).
async function wordsLeft(b: Book): Promise<number | null> {
  try {
    const blob = await local.get(`text:${b.id}`)
    if (!blob) return null
    const m = await gunzipJson<Manifest>(blob)
    const at = wordIndex(m)
    const last = m.sections[m.sections.length - 1]
    const end = (at(last.i, last.sentences.length - 1) ?? 0) + (last.sentences.at(-1)?.t.split(/\s+/).length ?? 0)
    const pos = await positions.get(b.id)
    const here = pos?.section != null ? at(pos.section, pos.sentence ?? 0) ?? 0 : 0
    return Math.max(0, end - here)
  } catch { return null }
}

// ---- Periods ------------------------------------------------------------------

function startOf(p: Period, d = new Date()): Date {
  const x = new Date(d.getFullYear(), p === 'year' ? 0 : d.getMonth(), p === 'year' ? 1 : p === 'month' ? 1 : d.getDate())
  if (p === 'week') x.setDate(x.getDate() - (x.getDay() + 6) % 7)  // Monday
  return x
}

function shift(p: Period, d: Date, n: number): Date {
  const x = new Date(d)
  if (p === 'week') x.setDate(x.getDate() + 7 * n)
  else if (p === 'month') x.setMonth(x.getMonth() + n)
  else x.setFullYear(x.getFullYear() + n)
  return x
}

function sum(st: Stats, from: Date, to: Date): Split {
  const out = { read: 0, listen: 0 }
  for (const s of st.sessions) {
    const t = new Date(s.started_at)
    if (t >= from && t < to) out[s.kind] += s.seconds
  }
  return out
}

/** This period so far. */
export const periodTotal = (st: Stats, p: Period): Split => sum(st, startOf(p), new Date())

const WEEKDAYS = ['L', 'M', 'M', 'J', 'V', 'S', 'D']
const MONTHS = ['ene', 'feb', 'mar', 'abr', 'may', 'jun', 'jul', 'ago', 'sep', 'oct', 'nov', 'dic']
export const fmtDate = (d: Date) => `${d.getDate()} ${MONTHS[d.getMonth()]}`

/** Bars for the period: days of the week or month, months of the year. */
export function periodBuckets(st: Stats, p: Period): Bucket[] {
  const from = startOf(p)
  const today = dayKey(new Date())
  if (p === 'year') return MONTHS.map((m, i) => {
    const s = sum(st, new Date(from.getFullYear(), i, 1), new Date(from.getFullYear(), i + 1, 1))
    return { ...s, label: m[0].toUpperCase(), title: m, current: i === new Date().getMonth() }
  })
  const out: Bucket[] = []
  const end = shift(p, from, 1)
  for (let d = new Date(from), i = 0; d < end; d.setDate(d.getDate() + 1), i++) {
    const k = dayKey(d)
    const s = st.daily.get(k) ?? { read: 0, listen: 0 }
    out.push({ ...s, label: p === 'week' ? WEEKDAYS[i] : (d.getDate() === 1 || d.getDate() % 5 === 0 ? String(d.getDate()) : ''),
      title: fmtDate(d), current: k === today })
  }
  return out
}

// ---- Sittings -----------------------------------------------------------------

/** One time sitting down with a book. The app writes a row for each; a Kobo, one every minute or so.
 *  The Kobo's summary says the last one by the same rule (supabase/functions/kobo/addon.ts, `lastSitting`). */
export interface Sitting { book: string | null; title: string | null; kind: 'read' | 'listen'; device: DeviceKind | null; start: Date; end: Date; seconds: number }
const SAME_SITTING = 10 * 60_000     // a longer break starts another one, as in data/sessions.ts
const LEAST_SITTING = 60             // seconds: less is a book opened to look at something

export function sittings(rows: ReadingSession[]): Sitting[] {
  const out: Sitting[] = []
  for (const r of rows.filter(r => r.seconds > 0).sort((a, b) => Date.parse(a.started_at) - Date.parse(b.started_at))) {
    const start = new Date(r.started_at), end = new Date(Math.max(Date.parse(r.ended_at) || 0, start.getTime() + r.seconds * 1000)), last = out.at(-1), title = r.title ?? null
    if (last && last.book === r.book_id && last.title === title && last.kind === r.kind && last.device === r.device_kind && start.getTime() - last.end.getTime() <= SAME_SITTING) {
      last.seconds += r.seconds
      if (end > last.end) last.end = end
    } else out.push({ book: r.book_id, title, kind: r.kind, device: r.device_kind, start, end, seconds: r.seconds })
  }
  return out.filter(x => x.seconds >= LEAST_SITTING).reverse()
}
