// deno test supabase/functions/kobo
import { assertEquals } from 'jsr:@std/assert@1'
import said from '../../../kobo/test/talk.json' with { type: 'json' }
import { colorOf, elsewhere, highlightFrom, langOf, type Mark, paceOf, readPackage, readTalk, sentencePath, wordsKept } from './addon.ts'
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

Deno.test('where the book is on another device', () => {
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

// The very words that the add-on writes and reads: kobo/test/ checks its side against the same file.
Deno.test('both sides understand the same request', () => {
  const now = new Date('2026-12-28T15:00:00Z'), t = readTalk(said.request, now)!
  assertEquals([t.version, t.words, t.marks.length, t.gone.length, t.read.length], [1, true, 2, 1, 1])
  assertEquals(t.here, { file: 'OEBPS/Text/cap1.xhtml', n: 2, when: '2026-12-28T14:03:00.000Z' })
  assertEquals(t.marks[0], { ...said.request.marks[0], note: null, made: '2026-12-28T14:01:00.000Z' })
  assertEquals(Object.keys(said.answer).sort(), ['atril', 'done', 'library', 'pace', 'place', 'update', 'words'])
  assertEquals(readPackage(said.answer.update), said.answer.update)
})

Deno.test('what can not be understood is left out', () => {
  const now = new Date('2026-12-28T15:00:00Z'), id = '4b1c7a52-9d0e-4f6b-8a3c-2d5e6f708192'
  for (const x of [null, 'x', {}, { atril: 2 }]) assertEquals(readTalk(x, now), null)
  assertEquals(readTalk({ atril: 1 }, now), { version: 0, book: null, here: null, seen: null, marks: [], gone: [], read: [], words: false })
  const t = readTalk({
    atril: 1, book: '../x', here: { n: 1 }, seen: '2027-01-01T00:00:00Z', marks: [{ id, book: id, text: ' ', n: 1, n2: 1, made: '2026-12-28T14:00:00Z' }, { id: 'x' }, null],
    gone: [{ id, when: '2030-01-01T00:00:00Z' }, { id }], read: [{ id, book: id, from: '2026-12-28T14:00:00Z', to: '2026-12-28T13:00:00Z', words: 10, seconds: 5 }],
  }, now)!
  assertEquals([t.book, t.here, t.marks.length, t.read.length], [null, null, 0, 0])
  assertEquals(t.gone, [{ id, when: now.toISOString() }])         // a clock ahead never wins
  assertEquals(t.seen, '2027-01-01T00:00:00.000Z')               // but what it was told comes back as it was
  assertEquals(readPackage({ n: 2, size: 10, sha256: 'x' }), null)
})
