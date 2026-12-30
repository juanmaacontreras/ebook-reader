// deno test supabase/functions/kobo
import { assertEquals } from 'jsr:@std/assert@1'
import said from '../../../kobo/test/talk.json' with { type: 'json' }
import { colorOf, counts, elsewhere, fractionOf, highlightFrom, type Hour, langOf, lastSitting, type Mark, markFor, paceOf, readPackage, readTalk, type Row, sentencePath, speedOf, summaryOf, thisMonday, type Timed, wordsKept, type Talk } from './addon.ts'
import type { AtrilPosition, KepubMap, Manifest } from './logic.ts'

const map: KepubMap = { v: 1, files: [{ p: 'OEBPS/Text/cap1.xhtml', i: 2, n: 3 }, { p: 'OEBPS/Text/cap2.xhtml', i: 3, n: 2 }] }
const text: Manifest = { v: 1, lang: 'es', sections: [
  { i: 2, label: 'Uno', sentences: [
    { c: 'epubcfi(/6/6[id2]!/4/2[p,^]1]/6,/1:10,/3:25)', t: 'Era un hombre de aspecto patibulario.' },
    { c: 'epubcfi(/6/6[id2]!/4/2[p,^]1]/6,/3:26,/3:40)', t: 'Nadie lo saludó.' },
    { c: 'epubcfi(/6/6[id2]!/4/2[p,^]1]/8,/1:0,/1:12)', t: 'Pasó de largo.' },
  ] },
  { i: 3, label: '', sentences: [{ c: 'epubcfi(/6/8!/4/2,/1:0,/1:4)', t: 'Dos.' }, { c: 'epubcfi(/6/8!/4/4,/1:0,/1:5)', t: 'Tres.' }] },
] }
const mark = (more: Partial<Mark>): Mark => ({
  id: 'a', book: 'b', file: 'OEBPS/Text/cap1.xhtml', text: 'patibulario', note: null, made: '', n: 1, n2: 1,
  from: '/4/2/6/3:13', to: '/4/2/6/3:24', start: '/4/2/6/1:10', start2: '/4/2/6/1:10', ...more,
})

Deno.test('where a sentence begins and ends, without the names of its elements', () => {
  assertEquals(sentencePath(text.sections[0].sentences[0].c), { base: '/6/6', start: '/4/2/6/1:10', end: '/4/2/6/3:25' })
  assertEquals(sentencePath('epubcfi(/6/6!/4/2/1:3)'), null)
})

Deno.test('a mark goes to the same letters', () => {
  assertEquals(highlightFrom(mark({}), map, text), { cfi: 'epubcfi(/6/6!/4/2/6,/3:13,/3:24)', section: 2, chapter: 'Uno', exact: true })
  // From one paragraph to the next.
  assertEquals(highlightFrom(mark({ n: 2, n2: 3, start: '/4/2/6/3:26', start2: '/4/2/8/1:0', from: '/4/2/6/3:32', to: '/4/2/8/1:4' }), map, text)?.cfi, 'epubcfi(/6/6!/4/2,/6/3:32,/8/1:4)')
  // No name of its own: the chapter goes without one.
  assertEquals(highlightFrom(mark({ file: 'Text/cap2.xhtml', start: '/4/2/1:0', start2: '/4/2/1:0', from: '/4/2/1:0', to: '/4/2/1:3' }), map, text), { cfi: 'epubcfi(/6/8!/4/2,/1:0,/1:3)', section: 3, chapter: null, exact: true })
})

Deno.test('a mark whose chapter counts otherwise goes to its whole sentences, never lost', () => {
  const cfi = 'epubcfi(/6/6!/4/2/6,/1:10,/3:25)'
  assertEquals(highlightFrom(mark({ start: '/4/4/6/1:10', start2: '/4/4/6/1:10' }), map, text), { cfi, section: 2, chapter: 'Uno', exact: false })
  assertEquals(highlightFrom(mark({ from: '', to: '' }), map, text)?.cfi, cfi)
  assertEquals(highlightFrom(mark({ from: '/4/2/6/3:24', to: '/4/2/6/3:13' }), map, text)?.cfi, cfi)          // back to front
  assertEquals(highlightFrom(mark({ n: 9, n2: 9 }), map, text)?.cfi, 'epubcfi(/6/6!/4/2/8,/1:0,/1:12)')       // past the end
  assertEquals(highlightFrom(mark({ file: 'OEBPS/Text/nada.xhtml' }), map, text), null)
})

Deno.test('words in blue, phrases in green', () => {
  assertEquals(colorOf('patibulario'), 'blue')
  assertEquals(colorOf('de aspecto patibulario'), 'green')
})

Deno.test('a mark of another device goes to the page by its letters, or by its words', () => {
  const h = { id: 'x', cfi: 'epubcfi(/6/6[id2]!/4/2,/6/3:32,/8/1:4)', text: 'saludó.\nPasó', note: null, section: 2, deleted: false, created_at: '2026-12-20T21:14:00+00:00' }
  assertEquals(markFor(h, 'b', map), { id: 'x', book: 'b', file: 'OEBPS/Text/cap1.xhtml', from: '/4/2/6/3:32', to: '/4/2/8/1:4', text: 'saludó.\nPasó', note: '', made: '2026-12-20T21:14:00.000Z' })
  assertEquals(markFor({ ...h, cfi: 'epubcfi(/6/6!/4/2/6)' }, 'b', map)?.from, '')
  assertEquals([markFor({ ...h, section: 9 }, 'b', map), markFor(h, 'b', null), markFor({ ...h, deleted: true }, 'b', null)], [null, null, { id: 'x', book: 'b', gone: true }])
  // There and back it is the same one.
  const back = highlightFrom(mark({ n: 2, n2: 3, start: '/4/2/6/3:26', start2: '/4/2/8/1:0', from: '/4/2/6/3:32', to: '/4/2/8/1:4' }), map, text)!
  assertEquals(back.cfi, 'epubcfi(/6/6!/4/2,/6/3:32,/8/1:4)')
})

Deno.test('the last place counts, unless it takes back one that this Kobo had not heard of', () => {
  const T = (h: number) => `2026-12-28T${String(h).padStart(2, '0')}:00:00.000Z`, at = (section: number, sentence: number, device = 'pc1'): AtrilPosition => ({ section, sentence, fraction: 0, device, updated_at: T(12) })
  const back = { section: 2, sentence: 1 }, on = { section: 3, sentence: 1 }
  assertEquals([counts(back, null, 'kobo:1', null), counts(back, at(3, 0, 'kobo:1'), 'kobo:1', null)], [true, true])
  assertEquals([counts(back, at(3, 0), 'kobo:1', null), counts(back, at(3, 0), 'kobo:1', T(11)), counts(back, at(3, 0), 'kobo:1', T(12))], [false, false, true])        // told, and he went back
  assertEquals([counts(on, at(3, 0), 'kobo:1', null), counts({ section: 3, sentence: 0 }, at(3, 0), 'kobo:1', null)], [true, false])        // past it; the very same place
  assertEquals([fractionOf(text, { section: 2, sentence: 0 }), fractionOf(text, on)], [0, .8])
})

Deno.test('where the book is on another device (version 1)', () => {
  const at = (section: number, sentence: number, when: string, device = 'phone1'): AtrilPosition => ({ section, sentence, fraction: .5, device, updated_at: when })
  const here = (file: string, n: number, when: string | null) => ({ file: `OEBPS/Text/${file}.xhtml`, n, when })
  const T = (h: number) => `2026-12-28T${String(h).padStart(2, '0')}:00:00.000Z`
  // Read on there after the last page turned here: there it goes, on or back.
  assertEquals(elsewhere(map, at(3, 1, T(12)), 'kobo:1', here('cap1', 2, T(10)), null), { file: 'OEBPS/Text/cap2.xhtml', n: 2, at: T(12), newer: true })
  assertEquals(elsewhere(map, at(2, 0, T(12)), 'kobo:1', here('cap2', 1, T(10)), null)?.newer, true)
  // Read on here since, but behind that place: only offered. And past it: nothing.
  assertEquals(elsewhere(map, at(3, 1, T(9)), 'kobo:1', here('cap1', 2, T(10)), null)?.newer, false)
  assertEquals(elsewhere(map, at(2, 0, T(9)), 'kobo:1', here('cap1', 2, T(10)), null), null)
  // Told once is enough; a later place there is another one.
  assertEquals(elsewhere(map, at(3, 1, T(12)), 'kobo:1', here('cap1', 2, T(10)), '2026-12-28T12:00:00.000Z'), null)
  assertEquals(elsewhere(map, at(3, 1, '2026-12-28T12:00:00+00:00'), 'kobo:1', here('cap1', 2, T(10)), T(12)), null)
  assertEquals(elsewhere(map, at(3, 1, T(13)), 'kobo:1', here('cap1', 2, T(10)), T(12))?.n, 2)
  // Its own place, the same sentence, or none.
  assertEquals(elsewhere(map, at(3, 1, T(12), 'kobo:1'), 'kobo:1', here('cap1', 2, T(10)), null), null)
  assertEquals(elsewhere(map, at(2, 1, T(12)), 'kobo:1', here('cap1', 2, T(10)), null), null)
  assertEquals(elsewhere(map, null, 'kobo:1', here('cap1', 2, T(10)), null), null)
  // Not known where it is here, or since when.
  assertEquals(elsewhere(map, at(3, 1, T(12)), 'kobo:1', null, null)?.newer, true)
  assertEquals(elsewhere(map, at(2, 0, T(1)), 'kobo:1', here('cap1', 3, null), null)?.newer, true)
})

Deno.test('the pace of each language', () => {
  const books = new Map<string, string | null>([['a', 'es-AR'], ['b', 'en'], ['c', null]])
  const r = (book_id: string | null, pace_words: number, pace_seconds: number) => ({ book_id, pace_words, pace_seconds })
  assertEquals(paceOf([r('a', 2000, 600), r('c', 1000, 300), r('b', 500, 200)], books), { es: 200 })   // little English yet
  assertEquals(paceOf([], books), {})
  assertEquals([langOf('ES-ar'), langOf(null)], ['es', 'es'])
})

Deno.test('single words kept elsewhere', () => {
  const w = (book_id: string, text: string, chapter: string | null = null) => ({ book_id, text, chapter })
  assertEquals(wordsKept([w('a', '«patibulario»', 'Uno'), w('a', 'Patibulario'), w('a', 'de aspecto'), w('b', 'x'), w('z', 'nadie'), w('b', 'teórico-práctico')], new Map([['a', 'A'], ['b', 'B']])),
    [{ text: 'patibulario', book: 'a', title: 'A', chapter: 'Uno' }, { text: 'teórico-práctico', book: 'b', title: 'B', chapter: null }])
})

Deno.test('the week begins on Monday, by the clock of the reader', () => {
  const at = (now: string, zone: number) => new Date(thisMonday(Date.parse(now), zone)).toISOString()
  assertEquals(at('2026-12-28T15:00:00Z', -180), '2026-12-28T03:00:00.000Z')     // a Monday
  assertEquals(at('2026-12-28T02:00:00Z', -180), '2026-12-21T03:00:00.000Z')     // still Sunday night there
  assertEquals(at('2027-01-03T23:59:00Z', 0), '2026-12-28T00:00:00.000Z')        // the Sunday that ends that week
})

const row = (book_id: string | null, from: string, minutes: number, more: Partial<Row> = {}): Row => {
  const at = Date.parse(`2026-12-${from}Z`)
  return { book_id, title: null, kind: 'read', device_kind: 'ereader', started_at: new Date(at).toISOString(), ended_at: new Date(at + minutes * 60_000).toISOString(), seconds: minutes * 60, ...more }
}

Deno.test('the last sitting: what the Kobo told in many rows is one', () => {
  const of = (...l: Row[]) => { const s = lastSitting(l); return s && [s.book_id, s.started_at.slice(8, 16), s.ended_at.slice(8, 16), s.seconds / 60] }
  const night = [row('m', '30T01:41', 20), row('m', '30T02:03', 10), row('m', '30T02:20', 7)]
  assertEquals(of(...night), ['m', '30T01:41', '30T02:27', 37])
  assertEquals(of(night[2], night[0], night[1]), ['m', '30T01:41', '30T02:27', 37])                  // in any order
  assertEquals(of(...night, row('m', '30T02:38', 5)), ['m', '30T02:38', '30T02:43', 5])              // eleven minutes later
  assertEquals(of(...night, row('n', '30T02:28', .5)), ['m', '30T01:41', '30T02:27', 37])            // another one, opened for a moment
  assertEquals(of(...night, row('m', '30T02:28', 9, { device_kind: 'phone' })), ['m', '30T02:28', '30T02:37', 9])
  assertEquals(of(), null)
})

Deno.test('the summary of the reading', () => {
  const now = Date.parse('2026-12-30T01:30:00Z')                                  // Tuesday 29, 22:30 there
  const hour = (book_id: string | null, hour: string, minutes: number): Hour => ({ book_id, hour: `2026-12-${hour}:00:00+00:00`, seconds: minutes * 60 })
  const monte = [hour('m', '03T01', 60), hour('m', '21T23', 40), hour('m', '29T01', 50)]
  const books = [
    { id: 'm', title: 'Montecristo', author: 'Dumas', status: 'reading', finished_at: null }, { id: 'n', title: 'Sin abrir', author: null, status: 'reading', finished_at: null },
    { id: 'a', title: 'A', author: null, status: 'finished', finished_at: '2026-03-01T12:00:00Z' }, { id: 'b', title: 'B', author: 'Bb', status: 'finished', finished_at: '2026-11-01T12:00:00Z' },
    { id: 'c', title: 'C', author: '', status: 'finished', finished_at: '2026-01-01T02:00:00Z' },        // on New Year's Eve, there
  ]
  const device = [{ book_id: 'm', kid: 'k', minutes: 90 }, { book_id: 'a', kid: null, minutes: null }]
  const of = (...rows: Row[]) => summaryOf({ books, device, hours: [monte[2], hour(null, '28T04', 5), hour('x', '30T00', 20)], rows, all: monte, timed: [] }, now, -180)
  const s = of(row('m', '30T00:10', 20))
  assertEquals([s.monday, s.days.map(d => d / 60)], ['2026-12-28', [55, 20]])     // 29T01 is Monday 28 there
  assertEquals([s.books, s.finished, s.known], [[{ book: 'k', seconds: 150 * 60 }], { count: 2 }, { k: 90, a: 0 }])
  assertEquals(s.last, { book: 'k', title: 'Montecristo', author: 'Dumas', from: '2026-12-30T00:10:00.000Z', to: '2026-12-30T00:30:00.000Z', seconds: 1200 })
  assertEquals(of(row(null, '30T00:10', 20, { device_kind: 'paper', title: 'Los escarabajos' })).last?.title, 'Los escarabajos')
  assertEquals([of().last, of().pace], [null, null])
})

Deno.test('how fast he reads now, and usually', () => {
  const now = Date.parse('2026-12-30T12:00:00Z'), books = new Map<string, string | null>([['a', 'es'], ['b', 'es-AR'], ['e', 'en']])
  const read = (book_id: string | null, daysAgo: number, minutes: number, speed: number, more: Partial<Timed> = {}): Timed => {
    const at = now - daysAgo * 864e5
    return { book_id, device: 'm', device_kind: 'phone', started_at: new Date(at).toISOString(), ended_at: new Date(at + minutes * 6e4).toISOString(), seconds: minutes * 60, words: 0, pace_words: minutes * speed, pace_seconds: minutes * 60, ...more }
  }
  // The last two hours: of the sitting that crosses them, only its share. The usual one, of the last thirty days.
  assertEquals(speedOf([read('a', 1, 60, 240), read('b', 2, 40, 210), read('a', 3, 60, 180), read('a', 40, 600, 100)], books, now), { now: 220, usual: 210 })
  assertEquals(speedOf([read('a', 1, 5, 240)], books, now), null)                                      // too little
  assertEquals(speedOf([read('a', 1, 5, 240), read('a', 50, 10, 180)], books, now), { now: 200, usual: 200 })       // little this month: all there is
  assertEquals(speedOf([read('e', 1, 20, 150), read('a', 2, 60, 240)], books, now), { now: 150, usual: 150 })       // the language he reads now
  assertEquals(speedOf([read('x', 1, 60, 300), read(null, 1, 60, 300), read('a', 2, 60, 240)], books, now), { now: 240, usual: 240 })       // not Atril's
  // The Kobo's reports without timed pages: one after the other make a stretch; where its pages were timed, those say it.
  const kobo = (minute: number, minutes: number, words: number): Timed => ({ ...read('a', 1 - minute / 1440, minutes, 0), device: 'k', device_kind: 'ereader', words, pace_words: 0, pace_seconds: 0 })
  assertEquals(speedOf([read('a', 2, 60, 200), kobo(0, 30, 6600), kobo(30, 30, 6600)], books, now), { now: 210, usual: 210 })
  assertEquals(speedOf([read('a', 2, 60, 200), kobo(0, 30, 6600), read('a', 1, 20, 230, { device: 'k', device_kind: 'ereader' })], books, now), { now: 208, usual: 208 })
  assertEquals(speedOf([read('a', 2, 60, 200), kobo(0, 4, 900), kobo(10, 30, 60000)], books, now), { now: 200, usual: 200 })       // too short; can't be believed
})

// The very words that the add-on writes and reads: kobo/test/ checks its side against the same file.
Deno.test('both sides understand the same request', () => {
  const now = new Date('2026-12-28T15:00:00Z'), t = readTalk(said.request, now)!
  assertEquals([t.version, t.words, t.zone, t.marks.length, t.gone.length, t.read.length], [2, true, -180, 2, 1, 1])
  assertEquals(t.places, [{ ...said.request.places[0], when: '2026-12-28T14:03:00.000Z' }])
  assertEquals(t.states, [{ ...said.request.states[0], when: '2026-12-28T14:02:50.000Z' }])
  assertEquals([t.since, t.fresh], [{ places: said.request.since.places, marks: { at: '2026-12-28T13:21:40.7+00:00', id: '8f50be96-d142-4dae-8e70-619203142536' }, states: said.request.since.states }, said.request.fresh])
  assertEquals(markFor({ id: said.answer.marks[0].id, cfi: 'epubcfi(/6/8!/4/2,/1:0,/1:9)', text: 'sotavento', note: null, section: 3, deleted: false, created_at: '2026-12-20T21:14:00Z' }, said.answer.marks[0].book, map), said.answer.marks[0])
  assertEquals(t.marks[0], { ...said.request.marks[0], note: null, made: '2026-12-28T14:01:00.000Z' })
  assertEquals(Object.keys(said.answer).sort(), ['atril', 'done', 'known', 'library', 'marks', 'more', 'pace', 'places', 'since', 'states', 'summary', 'update', 'words'])
  assertEquals(Object.keys(said.answer.summary), Object.keys(summaryOf({ books: [], device: [], hours: [], rows: [], all: [], timed: [] }, now.getTime(), -180)))
  assertEquals(readPackage(said.answer.update), said.answer.update)
})

Deno.test('what can not be understood is left out', () => {
  const now = new Date('2026-12-28T15:00:00Z'), id = '4b1c7a52-9d0e-4f6b-8a3c-2d5e6f708192'
  for (const x of [null, 'x', {}, { atril: 2 }]) assertEquals(readTalk(x, now), null)
  assertEquals(readTalk({ atril: 1 }, now), { version: 0, book: null, here: null, seen: null, marks: [], gone: [], read: [], words: false, zone: null, places: null, states: [], since: { places: null, marks: null, states: null }, fresh: [] })
  const here = { book: id, file: 'c1.xhtml', n: 1, when: '2026-12-28T14:00:00Z' }
  assertEquals(readTalk({ atril: 1, places: [here, { ...here, n: 0 }, { ...here, book: 'x' }, { ...here, when: 'x' }, null], since: { places: "x' or 1", marks: '2026-12-28T14:00:00Z|x' }, fresh: ['x', id] }, now),
    { ...readTalk({ atril: 1 }, now)!, places: [{ ...here, when: '2026-12-28T14:00:00.000Z', seen: null }], fresh: [id] })
  const chosen = { book: id, state: 'reading', when: '2026-12-28T14:00:00Z' }
  assertEquals(readTalk({ atril: 1, states: [chosen, { ...chosen, state: 'read' }, { ...chosen, when: '' }, { ...chosen, book: 'x' }, null], since: { states: 'x' } }, now), { ...readTalk({ atril: 1 }, now)!, states: [{ ...chosen, when: '2026-12-28T14:00:00.000Z' }] } as Talk)
  for (const zone of ['x', 1.5, 9000]) assertEquals(readTalk({ atril: 1, zone }, now)?.zone, null)
  const t = readTalk({
    atril: 1, book: '../x', here: { n: 1 }, seen: '2027-01-01T00:00:00Z', marks: [{ id, book: id, text: ' ', n: 1, n2: 1, made: '2026-12-28T14:00:00Z' }, { id: 'x' }, null],
    gone: [{ id, when: '2030-01-01T00:00:00Z' }, { id }], read: [{ id, book: id, from: '2026-12-28T14:00:00Z', to: '2026-12-28T13:00:00Z', words: 10, seconds: 5 }],
  }, now)!
  assertEquals([t.book, t.here, t.marks.length, t.read.length], [null, null, 0, 0])
  assertEquals(t.gone, [{ id, when: now.toISOString() }])         // a clock ahead never wins
  assertEquals(t.seen, '2027-01-01T00:00:00.000Z')               // but what it was told comes back as it was
  assertEquals(readPackage({ n: 2, size: 10, sha256: 'x' }), null)
})
