// deno test supabase/functions/bitacora
import { assertEquals } from 'jsr:@std/assert@1'
import { type BookRow, buildInbox, idOf, onPaper, paperChanges, sameInbox, type SessionRow, since, type Tracker } from './logic.ts'

const books: BookRow[] = [
  { id: 'b2', title: 'Fundación', author: 'Isaac Asimov', subject: null },
  { id: 'b1', title: 'Sistemas de Comunicaciones — Segundo parcial', author: '', subject: 'Sistemas de Comunicaciones' },
  { id: 'b3', title: 'Sin sesiones', author: null, subject: null },
]
const row = (id: string, book: string | null, start: string, seconds = 600): SessionRow => ({
  id, book_id: book, kind: 'listen', started_at: start, seconds, updated_at: '2026-11-09T20:00:00Z',
})

Deno.test('the inbox carries sessions with a book and time, and only the books they use', () => {
  const inbox = buildInbox([
    row('s2', 'b2', '2026-11-09T18:00:00Z'),
    row('s1', 'b1', '2026-11-09T11:15:00Z', 2999.6),
    row('s3', null, '2026-11-09T12:00:00Z'),        // book deleted from the library
    row('s4', 'b1', '2026-11-09T13:00:00Z', 0),     // nothing counted
  ], books, 'default')
  assertEquals(inbox.v, 1)
  assertEquals(inbox.profile, 'default')
  assertEquals(inbox.sessions.map(s => [s.id, s.bookId, s.seconds]), [['s1', 'b1', 3000], ['s2', 'b2', 600]])
  assertEquals(inbox.sessions[0].start, Date.parse('2026-11-09T11:15:00Z'))
  assertEquals(inbox.sessions[0].updatedAt, Date.parse('2026-11-09T20:00:00Z'))
  assertEquals(inbox.books, [
    { id: 'b1', title: 'Sistemas de Comunicaciones — Segundo parcial', author: null, subject: 'Sistemas de Comunicaciones' },
    { id: 'b2', title: 'Fundación', author: 'Isaac Asimov', subject: null },
  ])
})

Deno.test('the same data gives the same inbox, in any order: nothing to write', () => {
  const a = buildInbox([row('s1', 'b1', '2026-11-09T11:15:00Z'), row('s2', 'b2', '2026-11-09T18:00:00Z')], books, 'default')
  const b = buildInbox([row('s2', 'b2', '2026-11-09T18:00:00Z'), row('s1', 'b1', '2026-11-09T11:15:00Z')], [...books].reverse(), 'default')
  assertEquals(sameInbox(JSON.parse(JSON.stringify(a)), b), true)
  assertEquals(sameInbox(null, b), false)
  // Read back from jsonb, keys come in Postgres's order (shorter first): still the same.
  const reordered = JSON.parse(JSON.stringify({ sessions: a.sessions.map(s => ({ updatedAt: s.updatedAt, id: s.id, kind: s.kind,
    start: s.start, bookId: s.bookId, seconds: s.seconds })), v: a.v, books: a.books, profile: a.profile }))
  assertEquals(sameInbox(reordered, b), true)
  assertEquals(sameInbox(a, buildInbox([row('s1', 'b1', '2026-11-09T11:15:00Z', 900)], books, 'default')), false)
})

Deno.test('sixty days back', () => {
  assertEquals(since(new Date('2026-11-09T00:00:00Z')), '2026-09-10T00:00:00.000Z')
})

const T = (hm: string) => Date.parse(`2026-12-20T${hm}:00Z`), iso = (hm: string) => new Date(T(hm)).toISOString()
const tracker = (sessions: Tracker['sessions']): Tracker => ({
  categories: [{ id: 'L', name: 'Libro' }, { id: 'M', name: 'Materia' }],
  activities: [{ id: 'fun', name: 'Fundacion (Isaac Asimov)', type: 'L' }, { id: 'otro', name: 'Los escarabajos vuelan al atardecer (María Gripe)', type: 'L' },
    { id: 'sis', name: 'Sistemas de Comunicaciones', type: 'M' }, { id: 'ido', name: 'Fundación', type: 'L', deleted: true }],
  sessions,
})

Deno.test('what was timed by hand under "Libro" is a book on paper', async () => {
  const got = await onPaper(tracker([
    { id: 'a', actId: 'fun', start: T('10:00'), end: T('10:45') },
    { id: 'b', actId: 'otro', start: T('11:00'), end: T('11:30') },         // not in Atril: it keeps its name
    { id: 'c', actId: 'sis', start: T('12:00'), end: T('13:00') },          // a subject is study, not a book
    { id: 'd', actId: 'fun', start: T('14:00'), end: T('15:00'), deleted: true },
    { id: 'atril-x', actId: 'fun', start: T('16:00'), end: T('17:00') },    // went from here
    { id: 'e', actId: 'ido', start: T('18:00'), end: T('19:00') }, { id: 'f', actId: 'fun', start: T('20:00'), end: T('20:00') + 30_000 },
  ]), books, [])
  assertEquals(got, [
    { id: await idOf('a'), book_id: 'b2', title: null, started_at: iso('10:00'), ended_at: iso('10:45'), seconds: 2700 },
    { id: await idOf('b'), book_id: null, title: 'Los escarabajos vuelan al atardecer', started_at: iso('11:00'), ended_at: iso('11:30'), seconds: 1800 },
  ])
  assertEquals(/^[0-9a-f]{8}-[0-9a-f]{4}-8[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/.test(got[0].id), true)
})

Deno.test('the stopwatch running while he read in Atril is not counted twice', async () => {
  const hand = tracker([{ id: 'a', actId: 'fun', start: T('10:00'), end: T('11:00') }]), read = (from: string, minutes: number) => ({ started_at: iso(from), seconds: minutes * 60 })
  const seconds = async (...r: { started_at: string; seconds: number }[]) => (await onPaper(hand, books, r)).map(p => p.seconds)
  assertEquals(await seconds(read('10:02', 55)), [])                        // the same reading, with its edges
  assertEquals(await seconds(read('09:30', 40)), [50 * 60])                 // only the ten minutes they share
  assertEquals(await seconds(read('10:10', 10), read('10:15', 10)), [45 * 60])        // two that overlap are counted once
  assertEquals(await seconds(read('11:00', 30), read('09:00', 60)), [60 * 60])
})

Deno.test('only what changed is written, and what is gone is left without time', async () => {
  const [a, b] = await onPaper(tracker([{ id: 'a', actId: 'fun', start: T('10:00'), end: T('10:45') }, { id: 'b', actId: 'otro', start: T('11:00'), end: T('11:30') }]), books, [])
  const stored = { ...a, started_at: '2026-12-20T10:00:00+00:00', ended_at: '2026-12-20T10:45:00+00:00' }             // as Postgres says it
  assertEquals(paperChanges([a, b], [stored]), [b])
  assertEquals(paperChanges([a], [stored, b]), [{ ...b, seconds: 0 }])
  assertEquals(paperChanges([a], [stored, { ...b, seconds: 0 }]), [])
  assertEquals(paperChanges([{ ...a, seconds: 60 }], [stored]).map(p => p.seconds), [60])
})
