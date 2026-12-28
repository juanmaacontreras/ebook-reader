// What Atril's own interface on the Kobo (kobo/) and Atril tell each other, without I/O; tested by addon_test.ts.
// One request says it all (docs/kobo-interface.md, "What it says to Atril"), with the Kobo's Wi-Fi already on:
//   POST atril  →  the marks made and taken away, how fast each page was read, the open book and its page
//               ←  where the book is on another device, the reader's pace, the words kept elsewhere, the summary of the
//                  reading, whether the library changed and whether there is a new version of the interface
// The Kobo's own requests (its place, status and minutes; the books) go on as they were: this only adds.

import { type AtrilPosition, before, deviceTime, fileFor, type KepubMap, type Manifest, placeForKobo } from './logic.ts'

export const CONTRACT = 1

export interface Mark {
  id: string; book: string; file: string; text: string; note: string | null; made: string
  n: number; n2: number                       // the sentences of its two ends (kobo.N)
  from: string; to: string                    // its two ends, as paths of the chapter's document: "/4/2/6/1:14"
  start: string; start2: string               // where those two sentences begin, to know that both count alike
}
export interface Gone { id: string; when: string }
export interface Read { id: string; book: string; from: string; to: string; words: number; seconds: number }
export interface Here { file: string; n: number; when: string | null }   // the page it shows: its first sentence, and when it was turned
export interface Talk { version: number; book: string | null; here: Here | null; seen: string | null; marks: Mark[]; gone: Gone[]; read: Read[]; words: boolean; zone: number | null }

const UUID = /^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i
const PATH = /^(\/\d{1,6}){1,60}:\d{1,7}$/
const MOST = 200                               // of each kind in one request; the rest comes in the next one

// deno-lint-ignore no-explicit-any
type Raw = any
const text = (v: unknown, most: number) => typeof v === 'string' ? v.slice(0, most) : ''
const whole = (v: unknown, least = 0) => Number.isInteger(v) && (v as number) >= least ? v as number : null
const list = (v: unknown): Raw[] => Array.isArray(v) ? v.slice(0, MOST) : []

// What the Kobo sent, each part checked: what can't be understood is left out, never half taken.
export function readTalk(raw: Raw, now = new Date()): Talk | null {
  if (!raw || typeof raw !== 'object' || raw.atril !== CONTRACT) return null
  const time = (v: unknown) => deviceTime(v, now)?.toISOString() ?? null
  const seen = typeof raw.seen === 'string' ? Date.parse(raw.seen) : NaN       // as it was told, a clock ahead and all
  const marks = list(raw.marks).flatMap((m): Mark[] => {
    const made = time(m?.made), n = whole(m?.n, 1), n2 = whole(m?.n2, 1), said = text(m?.text, 5000).replace(/\s+/g, ' ').trim()
    if (!UUID.test(m?.id) || !UUID.test(m?.book) || !made || !n || !n2 || !said) return []
    return [{
      id: m.id.toLowerCase(), book: m.book, file: text(m.file, 500), text: said, note: text(m.note, 5000).trim() || null, made, n, n2,
      from: text(m.from, 500), to: text(m.to, 500), start: text(m.start, 500), start2: text(m.start2, 500),
    }]
  })
  const gone = list(raw.gone).flatMap((g): Gone[] => { const when = time(g?.when); return UUID.test(g?.id) && when ? [{ id: g.id.toLowerCase(), when }] : [] })
  const read = list(raw.read).flatMap((r): Read[] => {
    const from = time(r?.from), to = time(r?.to), words = whole(r?.words, 1), seconds = whole(r?.seconds, 1)
    return UUID.test(r?.id) && UUID.test(r?.book) && from && to && from <= to && words && seconds && words <= 1e6 && seconds <= 86400 ? [{ id: r.id.toLowerCase(), book: r.book, from, to, words, seconds }] : []
  })
  const n = whole(raw.here?.n, 1)
  return {
    version: whole(raw.version) ?? 0, book: UUID.test(raw.book) ? raw.book : null, seen: isNaN(seen) ? null : new Date(seen).toISOString(), marks, gone, read, words: raw.words === true,
    zone: Number.isInteger(raw.zone) && Math.abs(raw.zone) <= 14 * 60 ? raw.zone : null,
    here: n && typeof raw.here.file === 'string' ? { file: text(raw.here.file, 500), n, when: time(raw.here.when) } : null,
  }
}

// ---- Marks: the same letters on the Kobo's page and in Atril ------------------------------

// "epubcfi(/6/14!/4/2[p6]/6,/1:10,/3:25)" → its book part and both ends as paths of the chapter.
export function sentencePath(cfi: string): { base: string; start: string; end: string } | null {
  const m = /^epubcfi\(([^!]*)!([^!]*)\)$/.exec(cfi.replace(/\[(?:\^.|[^\]^])*\]/g, ''))
  const [parent, a, b, more] = m?.[2].split(',') ?? []
  return m && b !== undefined && more === undefined && PATH.test(parent + a) && PATH.test(parent + b) ? { base: m[1], start: parent + a, end: parent + b } : null
}

const steps = (path: string) => path.match(/\/\d+(:\d+)?/g) ?? []
function order(a: string, b: string): number {
  const x = a.match(/\d+/g)!.map(Number), y = b.match(/\d+/g)!.map(Number)
  for (let i = 0; i < Math.min(x.length, y.length); i++) if (x[i] !== y[i]) return x[i] - y[i]
  return x.length - y.length
}
function rangeCfi(base: string, from: string, to: string): string {
  const a = steps(from), b = steps(to)
  let k = 0
  while (k < a.length - 1 && k < b.length - 1 && a[k] === b[k]) k++
  return `epubcfi(${base}!${a.slice(0, k).join('')},${a.slice(k).join('')},${b.slice(k).join('')})`
}

// Where a mark of the Kobo goes in Atril: the very letters when both see the chapter alike (the sentences begin at the
// same place), else its whole sentences, so that no mark is lost. null: no such chapter.
export function highlightFrom(mark: Mark, map: KepubMap, manifest: Manifest): { cfi: string; section: number; chapter: string | null; exact: boolean } | null {
  const file = fileFor(map, mark.file)
  const s = file && manifest.sections.find(x => x.i === file.i)
  if (!s?.sentences.length) return null
  const at = (n: number) => sentencePath(s.sentences[Math.min(n, s.sentences.length) - 1].c)
  const a = at(Math.min(mark.n, mark.n2)), b = at(Math.max(mark.n, mark.n2))
  if (!a || !b) return null
  const exact = mark.start === a.start && mark.start2 === b.start && PATH.test(mark.from) && PATH.test(mark.to) && order(mark.from, mark.to) < 0
  return { cfi: exact ? rangeCfi(a.base, mark.from, mark.to) : rangeCfi(a.base, a.start, b.end), section: s.i, chapter: s.label || null, exact }
}

// A word is kept in blue, a phrase in green.
export const colorOf = (said: string): 'blue' | 'green' => /\s/.test(said) ? 'green' : 'blue'

// ---- The place on another device ------------------------------------------------------------

export interface Elsewhere { file: string; n: number; at: string; newer: boolean }

// Where the open book was left on another device, when this Kobo should know: a place it wasn't told yet (`seen`: the last
// one it was) and that is newer than the page it shows, or older but further on (it missed that reading; `newer` false: it
// went on reading here since, so it is only offered).
export function elsewhere(map: KepubMap, position: AtrilPosition | null, device: string, here: Here | null, seen: string | null): Elsewhere | null {
  if (!position || position.device === device || position.section === null || position.sentence === null) return null
  const at = new Date(position.updated_at).getTime()
  if (seen && Date.parse(seen) === at) return null
  const place = placeForKobo(map, position.section, position.sentence)
  const file = place && fileFor(map, place.location.Source)
  if (!place || !file) return null
  const n = Number(place.location.Value.split('.')[1])
  const mine = here ? fileFor(map, here.file) : null
  let newer = true
  if (here && mine) {
    const a = { section: mine.i, sentence: here.n - 1 }, b = { section: file.i, sentence: n - 1 }
    if (a.section === b.section && a.sentence === b.sentence) return null
    newer = !here.when || at > Date.parse(here.when)
    if (!newer && !before(a, b)) return null
  }
  return { file: file.p, n, at: new Date(at).toISOString(), newer }
}

// ---- The reader's pace and words -------------------------------------------------------------

export const PACE_DAYS = 90
const PACE_SECONDS = 10 * 60                   // less clean reading than this says nothing (client/src/data/sessions.ts, PACE)

export const langOf = (l: string | null | undefined) => (l ?? 'es').split('-')[0].toLowerCase()

// Words a minute in each language, out of the pages that were timed (pace_words, pace_seconds): as the app counts it.
export function paceOf(rows: { book_id: string | null; pace_words: number; pace_seconds: number }[], language: Map<string, string | null>): Record<string, number> {
  const sum = new Map<string, [number, number]>()
  for (const r of rows) {
    const l = langOf(language.get(r.book_id ?? '')), s = sum.get(l) ?? [0, 0]
    sum.set(l, [s[0] + r.pace_words, s[1] + r.pace_seconds])
  }
  return Object.fromEntries([...sum].filter(([, s]) => s[1] >= PACE_SECONDS).map(([l, s]) => [l, Math.round(s[0] / (s[1] / 60))]))
}

export interface KeptWord { text: string; book: string; title: string; chapter: string | null }

// The single words marked in blue, newest first, each once per book: for the Kobo's screen while it sleeps.
export function wordsKept(rows: { book_id: string; text: string; chapter: string | null }[], titles: Map<string, string>, most = 100): KeptWord[] {
  const out = new Map<string, KeptWord>()
  for (const r of rows) {
    const word = r.text.replace(/^[^\p{L}]+|[^\p{L}]+$/gu, ''), title = titles.get(r.book_id), key = `${r.book_id}|${word.toLowerCase()}`
    if (title && /^\p{L}[\p{L}-]{1,23}$/u.test(word) && !out.has(key) && out.size < most) out.set(key, { text: word, book: r.book_id, title, chapter: r.chapter })
  }
  return [...out.values()]
}

// ---- The summary of the reading ------------------------------------------------------------------
// The numbers of the app's "Resumen" (client/src/data/stats.ts) that the Kobo shows, in the reader's own days: `zone`, how
// many minutes its clock is ahead of UTC. It keeps them and counts on by itself until the next ones (kobo/src/atril/count.cc).

const MINUTE = 60_000, DAY = 1440 * MINUTE, WEEK = 7 * DAY
const LATELY = 14                              // days that say how much is read a day
const LEAST = 30 * 60                          // seconds of reading in them, to say when a book ends
export const LAST_FINISHED = 6

export interface Hour { book_id: string | null; hour: string; seconds: number; pace_words: number; pace_seconds: number }         // the view `reading_hours`
export interface Summary {
  monday: string                               // last week's: "2026-12-21"
  days: number[]                               // seconds of each day, from that Monday to today
  before: number                               // seconds of last week up to this same moment of it
  books: { book: string; seconds: number; first: string; daily: number; pace: number }[]       // the ones being read: in all, since when, a day lately, words a minute (0: not known yet)
  finished: { count: number; last: { book: string; title: string; author: string }[] }         // this year
  known: Record<string, number>                // the minutes of each book that this Kobo has already told
}

/** When last week began, for that clock. */
export function lastMonday(now: number, zone: number): number {
  const today = Math.floor((now + zone * MINUTE) / DAY)            // 1970 began on a Thursday
  return (today - (today + 3) % 7 - 7) * DAY - zone * MINUTE
}

export function summaryOf(from: {
  books: { id: string; title: string; author: string | null; status: string; finished_at: string | null }[]
  device: { book_id: string; kid: string | null; minutes: number | null }[]        // what this Kobo calls them, and what it told
  hours: Hour[]                                // of all books, since last Monday
  late: { seconds: number }[]                  // of last week's same hour, up to this minute
  all: Hour[]                                  // of the ones being read, since always
}, now: number, zone: number): Summary {
  const monday = lastMonday(now, zone), dayOf = (t: number) => Math.floor((t - monday) / DAY), today = dayOf(now)
  const date = (t: number) => new Date(t + zone * MINUTE).toISOString().slice(0, 10)
  const days = Array<number>(today + 1).fill(0), names = new Map(from.device.map(d => [d.book_id, d.kid ?? d.book_id])), name = (id: string) => names.get(id) ?? id
  const thisHour = Math.floor((now - WEEK) / (60 * MINUTE)) * 60 * MINUTE
  let before = from.late.reduce((n, r) => n + r.seconds, 0)
  for (const h of from.hours) {
    const t = Date.parse(h.hour), d = dayOf(t)
    if (d >= 0) days[Math.min(d, today)] += h.seconds
    if (d >= 0 && t < thisHour) before += h.seconds
  }
  const books = from.books.filter(b => b.status === 'reading').flatMap(b => {
    const its = from.all.filter(h => h.book_id === b.id), read = its.filter(h => h.seconds > 0), first = Math.min(...read.map(h => Date.parse(h.hour)))
    if (!read.length) return []
    const sum = (l: Hour[], of: 'seconds' | 'pace_words' | 'pace_seconds') => l.reduce((n, h) => n + h[of], 0)
    const lately = sum(read.filter(h => dayOf(Date.parse(h.hour)) > today - LATELY), 'seconds'), timed = sum(its, 'pace_seconds')
    return [{
      book: name(b.id), seconds: sum(read, 'seconds'), first: date(first), daily: lately >= LEAST ? Math.round(lately / Math.min(LATELY, today - dayOf(first) + 1)) : 0,
      pace: timed >= PACE_SECONDS ? Math.round(sum(its, 'pace_words') / (timed / 60)) : 0,
    }]
  })
  const year = date(now).slice(0, 4), done = from.books.filter(b => b.status === 'finished' && b.finished_at && date(Date.parse(b.finished_at)).startsWith(year))
    .sort((a, b) => Date.parse(b.finished_at!) - Date.parse(a.finished_at!))
  return {
    monday: date(monday), days, before, books,
    finished: { count: done.length, last: done.slice(0, LAST_FINISHED).map(b => ({ book: name(b.id), title: b.title, author: b.author ?? '' })) },
    known: Object.fromEntries(from.device.map(d => [name(d.book_id), Number(d.minutes) || 0])),
  }
}

// ---- New versions of the interface --------------------------------------------------------------

// kobo.json of the last release: `n` its number, `what` it brings, and the package to check it against.
export interface Package { n: number; what: string; size: number; sha256: string }
export function readPackage(raw: Raw): Package | null {
  const n = whole(raw?.n, 1), size = whole(raw?.size, 1)
  return n && size && /^[0-9a-f]{64}$/.test(raw.sha256) ? { n, what: text(raw.what, 80), size, sha256: raw.sha256 } : null
}
