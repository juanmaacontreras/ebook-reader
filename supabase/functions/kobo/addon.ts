// What Atril's own interface on the Kobo (kobo/) and Atril tell each other, without I/O; tested by addon_test.ts.
// One request says it all (docs/kobo-interface.md, "What it says to Atril"), with the Kobo's Wi-Fi already on:
//   POST atril  →  where each book was left, the states chosen by hand, the marks made and taken away, how fast each page was read
//               ←  where the books are on other devices, the states and marks changed there, the reader's pace, the words
//                  kept elsewhere, the summary of the reading, whether the library changed and whether there is a new version
// The Kobo's own requests (its place, status and minutes; the books) go on as they were: this only adds.
// Version 1 of the interface only named the open book (`book`, `here`, `seen` → `place`): it is still answered.

import { type AtrilPosition, before, type BookStatus, deviceTime, fileFor, type KepubMap, type Manifest, type Place, placeForKobo } from './logic.ts'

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
export interface Left { book: string; file: string; n: number; when: string; seen: string | null }        // where a book was left there and when, and the newest place of another device that it had by then
export interface Stated { book: string; state: BookStatus; when: string }          // chosen by hand on the Kobo's shelf, or at the end of the book
export interface Since { at: string; id: string | null }                 // up to where the marks were told: a time of the database, and which one of that same time
export interface Talk {
  version: number; book: string | null; here: Here | null; seen: string | null; marks: Mark[]; gone: Gone[]; read: Read[]; words: boolean; zone: number | null
  places: Left[] | null; states: Stated[]; since: { places: string | null; marks: Since | null; states: string | null }; fresh: string[]           // places: null, version 1; fresh: the books whose marks it doesn't have yet
}

const UUID = /^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i
const PATH = /^(\/\d{1,6}){1,60}:\d{1,7}$/
const SINCE = /^(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d{1,6})?(?:Z|\+00:00))(?:\|([0-9a-f-]{36}))?$/       // as the database writes them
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
  const told = (v: unknown) => { const t = typeof v === 'string' ? Date.parse(v) : NaN; return isNaN(t) ? null : new Date(t).toISOString() }       // as it was told, a clock ahead and all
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
  const places = !Array.isArray(raw.places) ? null : list(raw.places).flatMap((p): Left[] => {
    const n = whole(p?.n, 1), when = time(p?.when), file = text(p?.file, 500)
    return UUID.test(p?.book) && n && when && file ? [{ book: p.book, file, n, when, seen: told(p.seen) }] : []
  })
  const states = list(raw.states).flatMap((s): Stated[] => {
    const when = time(s?.when)
    return UUID.test(s?.book) && when && ['to_read', 'reading', 'finished'].includes(s?.state) ? [{ book: s.book, state: s.state, when }] : []
  })
  const n = whole(raw.here?.n, 1), [, at, id] = SINCE.exec(text(raw.since?.marks, 100)) ?? []
  return {
    version: whole(raw.version) ?? 0, book: UUID.test(raw.book) ? raw.book : null, seen: told(raw.seen), marks, gone, read, words: raw.words === true,
    places, states, since: { places: SINCE.exec(text(raw.since?.places, 50))?.[1] ?? null, marks: at ? { at, id: id ?? null } : null, states: SINCE.exec(text(raw.since?.states, 50))?.[1] ?? null }, fresh: list(raw.fresh).filter(id => UUID.test(id)),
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

export interface Theirs { id: string; book: string; gone?: boolean; file?: string; from?: string; to?: string; text?: string; note?: string; made?: string }

// A mark of another device, as the Kobo finds it in its own page: its ends as paths of the chapter, and the words in case its
// chapter counts otherwise. `book`: the name that device knows it by. null: in no chapter of the Kobo's.
export function markFor(h: { id: string; cfi: string; text: string; note: string | null; section: number | null; deleted: boolean; created_at: string }, book: string, map: KepubMap | null): Theirs | null {
  if (h.deleted) return { id: h.id, book, gone: true }
  const file = map?.files.find(f => f.i === h.section && f.n), ends = sentencePath(h.cfi)
  return file ? { id: h.id, book, file: file.p, from: ends?.start ?? '', to: ends?.end ?? '', text: h.text, note: h.note ?? '', made: new Date(h.created_at).toISOString() } : null
}

// ---- The place on another device ------------------------------------------------------------

// Whether where this Kobo left a book is now its place for everyone. Reading behind a place of another device that it hadn't
// heard of takes nobody back; past it, or knowing it, it does. The apps go by the same rule (client/src/data/places.ts, and
// `place` in supabase/schema.sql).
export function counts(to: Place, current: AtrilPosition | null, device: string, seen: string | null): boolean {
  if (!current || current.device === device || current.section === null || current.sentence === null) return true
  return (!!seen && Date.parse(current.updated_at) <= Date.parse(seen)) || before({ section: current.section, sentence: current.sentence }, to)
}

/** 0..1 through the whole book, counted in sentences: as the apps do (client/src/book/remap.ts). */
export function fractionOf(m: Manifest, at: Place): number {
  const all = m.sections.reduce((n, s) => n + s.sentences.length, 0)
  return all ? (m.sections.reduce((n, s) => s.i < at.section ? n + s.sentences.length : n, 0) + at.sentence) / all : 0
}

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

// ---- How fast he reads now, for the summary

export interface Timed { book_id: string | null; device: string | null; device_kind: string | null; started_at: string; ended_at: string; seconds: number; words: number; pace_words: number; pace_seconds: number }
export interface Speed { now: number; usual: number }                          // words a minute: in the last two hours of reading, and the app's own number

// Two hours: one sitting is some 14 minutes and says little (it misses the next hour's speed by 26 words a minute), one hour misses it
// by 14, two or three by 12, and two notice a change sooner. Measured on 51 hours of his (docs/decisions.md, 2026-12-30).
const NOW_SECONDS = 2 * 3600, USUAL_DAYS = 30
const wpm = (rows: Timed[]) => rows.reduce((n, r) => n + r.pace_words, 0) / (rows.reduce((n, r) => n + r.pace_seconds, 0) / 60)

// The Kobo's reports from before its pages were timed count as in the app (client/src/data/sessions.ts, `withEreaderPace`): those that
// follow one another are one stretch, with a speed if it is long enough, can be believed and has no timed pages.
function withStretches(rows: Timed[], lang: (book: string | null) => string): Timed[] {
  const usual = new Map<string, number>(), timed = rows.filter(r => r.pace_seconds > 0), out = [...timed]
  for (const l of new Set(timed.map(r => lang(r.book_id)))) { const its = timed.filter(r => lang(r.book_id) === l); if (its.reduce((n, r) => n + r.pace_seconds, 0) >= PACE_SECONDS) usual.set(l, wpm(its)) }
  type Stretch = { first: Timed; words: number; seconds: number; end: number }
  const open = new Map<string, Stretch>()
  const settle = (s: Stretch | undefined) => {
    if (!s || s.seconds < 5 * 60 || !s.words) return
    const speed = s.words / (s.seconds / 60), its = usual.get(lang(s.first.book_id)), [least, most] = its ? [its * .4, its * 2.2] : [80, 700]
    if (speed < Math.max(least, 40) || speed > Math.min(most, 1200)) return
    if (timed.some(t => t.device_kind === 'ereader' && t.book_id === s.first.book_id && Date.parse(t.started_at) < s.end && Date.parse(t.ended_at) > Date.parse(s.first.started_at))) return
    out.push({ ...s.first, pace_words: s.words, pace_seconds: s.seconds })
  }
  for (const r of rows.filter(r => r.device_kind === 'ereader' && !r.pace_seconds && r.seconds > 0).sort((a, b) => Date.parse(a.started_at) - Date.parse(b.started_at))) {
    const key = `${r.device}|${r.book_id}`, end = Date.parse(r.ended_at), lost = !r.words && r.seconds >= 3 * 60, s = open.get(key)
    if (s && !lost && Date.parse(r.started_at) - s.end <= 90_000) { s.words += r.words; s.seconds += r.seconds; s.end = end; continue }
    settle(s)
    if (lost) open.delete(key)
    else open.set(key, { first: r, words: r.words, seconds: r.seconds, end })
  }
  for (const s of open.values()) settle(s)
  return out
}

/** How fast he reads now, in the language he read last, on any device. `rows`: those of the last PACE_DAYS. Nothing with too little reading. */
export function speedOf(rows: Timed[], language: Map<string, string | null>, now: number): Speed | null {
  const lang = (book: string | null) => langOf(language.get(book ?? ''))
  const all = withStretches(rows, lang).filter(r => r.book_id && language.has(r.book_id)).sort((a, b) => Date.parse(b.started_at) - Date.parse(a.started_at))
  const its = all.filter(r => lang(r.book_id) === lang(all[0].book_id)), enough = (l: Timed[]) => l.reduce((n, r) => n + r.pace_seconds, 0) >= PACE_SECONDS
  if (!enough(its)) return null
  let words = 0, seconds = 0
  for (const r of its) {                       // of the one that doesn't fit whole, its share
    const part = Math.min(r.pace_seconds, NOW_SECONDS - seconds)
    words += r.pace_words * part / r.pace_seconds; seconds += part
    if (seconds >= NOW_SECONDS) break
  }
  const month = its.filter(r => Date.parse(r.started_at) >= now - USUAL_DAYS * DAY)
  return { now: Math.round(words / (seconds / 60)), usual: Math.round(wpm(enough(month) ? month : its)) }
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

const MINUTE = 60_000, DAY = 1440 * MINUTE
const SAME_SITTING = 10 * MINUTE, LEAST_SITTING = 60         // a longer break starts another one; seconds: less is a book opened to look at something

export interface Hour { book_id: string | null; hour: string; seconds: number }         // the view `reading_hours`
export interface Row { book_id: string | null; title: string | null; kind: string; device_kind: string | null; started_at: string; ended_at: string; seconds: number }
export interface Summary {
  monday: string                               // this week's: "2026-12-28"
  days: number[]                               // seconds of each day, from that Monday to today
  last: { book: string; title: string; author: string; from: string; to: string; seconds: number } | null       // the last time he sat down with a book, on any device; `book` empty: it isn't in Atril
  books: { book: string; seconds: number }[]   // the ones being read, in all
  finished: { count: number }                  // this year
  pace: Speed | null
  known: Record<string, number>                // the minutes of each book that this Kobo has already told
}

/** When this week began, for that clock. */
export function thisMonday(now: number, zone: number): number {
  const today = Math.floor((now + zone * MINUTE) / DAY)            // 1970 began on a Thursday
  return (today - (today + 3) % 7) * DAY - zone * MINUTE
}

/** The last sitting, by the app's rule (client/src/data/stats.ts, `sittings`): a Kobo reports one in many rows. */
export function lastSitting(rows: Row[]): Row | null {
  let at: Row | null = null, last: Row | null = null, end = 0
  for (const r of rows.filter(r => r.seconds > 0).sort((a, b) => Date.parse(a.started_at) - Date.parse(b.started_at))) {
    const start = Date.parse(r.started_at), its = Math.max(Date.parse(r.ended_at) || 0, start + r.seconds * 1000)
    if (at && at.book_id === r.book_id && at.title === r.title && at.kind === r.kind && at.device_kind === r.device_kind && start - end <= SAME_SITTING) {
      at.seconds += r.seconds; end = Math.max(end, its)
    } else { at = { ...r }; end = its }
    at.ended_at = new Date(end).toISOString()
    if (at.seconds >= LEAST_SITTING) last = at
  }
  return last
}

export function summaryOf(from: {
  books: { id: string; title: string; author: string | null; language?: string | null; status: string; finished_at: string | null }[]
  device: { book_id: string; kid: string | null; minutes: number | null }[]        // what this Kobo calls them, and what it told
  hours: Hour[]                                // of all books, since Monday
  rows: Row[]                                  // the last ones
  all: Hour[]                                  // of the ones being read, since always
  timed: Timed[]                               // what tells a speed, of the last PACE_DAYS
}, now: number, zone: number): Summary {
  const monday = thisMonday(now, zone), dayOf = (t: number) => Math.floor((t - monday) / DAY), today = dayOf(now)
  const date = (t: number) => new Date(t + zone * MINUTE).toISOString().slice(0, 10)
  const days = Array<number>(today + 1).fill(0), names = new Map(from.device.map(d => [d.book_id, d.kid ?? d.book_id])), name = (id: string) => names.get(id) ?? id
  for (const h of from.hours) { const d = dayOf(Date.parse(h.hour)); if (d >= 0) days[Math.min(d, today)] += h.seconds }
  const books = from.books.filter(b => b.status === 'reading').flatMap(b => {
    const read = from.all.filter(h => h.book_id === b.id && h.seconds > 0)
    return read.length ? [{ book: name(b.id), seconds: read.reduce((n, h) => n + h.seconds, 0) }] : []
  })
  const year = date(now).slice(0, 4), done = from.books.filter(b => b.status === 'finished' && b.finished_at && date(Date.parse(b.finished_at)).startsWith(year))
  const s = lastSitting(from.rows), its = s && from.books.find(b => b.id === s.book_id)
  return {
    monday: date(monday), days,
    last: s && { book: s.book_id ? name(s.book_id) : '', title: its?.title ?? s.title ?? '', author: its?.author ?? '', from: new Date(s.started_at).toISOString(), to: new Date(s.ended_at).toISOString(), seconds: s.seconds },
    books, finished: { count: done.length }, pace: speedOf(from.timed, new Map(from.books.map(b => [b.id, b.language ?? null])), now),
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
