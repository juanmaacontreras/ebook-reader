// A pretend readingservices.kobo.com: where Kobo's own program keeps the marks, by itself and with his Kobo account. It has what it
// is sent. When it is asked for a book, or says that one changed, the program takes off the Kobo every mark that isn't here.
type Mark = Record<string, unknown> & { id: string }
const books = new Map<string, { version: number; marks: Map<string, Mark> }>()
const its = (id: string) => books.get(id) ?? books.set(id, { version: 1, marks: new Map() }).get(id)!
const tag = (id: string) => `W/"${its(id).version}"`

/** What it already had: { book: marks }. */
export function remember(before: Record<string, Mark[]>) { for (const [id, marks] of Object.entries(before)) its(id).marks = new Map(marks.map(m => [m.id, m])) }
/** Someone changed that book elsewhere. */
export const touch = (id: string) => { its(id).version++ }
export const kept = () => Object.fromEntries([...books].map(([id, b]) => [id, [...b.marks.keys()]]))

export async function cloud(req: Request, path: string, say: (...words: unknown[]) => void): Promise<Response> {
  const id = /\/content\/([^/]+)\/annotations/.exec(path)?.[1]
  if (!id) {
    const asked = await req.json().catch(() => []) as { ContentId: string; etag: string }[], changed = asked.filter(b => b.etag !== tag(b.ContentId)).map(b => b.ContentId)
    say('CLOUD', asked.length, 'books asked,', changed.length, 'changed'); return Response.json(changed)
  }
  if (req.method === 'PATCH') {
    const { updatedAnnotations: more = [], deletedAnnotationIds: less = [] } = await req.json() as { updatedAnnotations?: Mark[]; deletedAnnotationIds?: string[] }
    for (const m of more) its(id).marks.set(m.id, m)
    for (const m of less) its(id).marks.delete(m)
    its(id).version++; say('CLOUD', id, 'gets', more.length, 'marks and loses', less.length, JSON.stringify(more[0] ?? less[0] ?? ''))
    return Response.json({ failures: [] }, { headers: { etag: tag(id) } })
  }
  if (req.headers.get('if-none-match') === tag(id)) { say('CLOUD', id, 'as it was'); return new Response(null, { status: 304 }) }
  say('CLOUD', id, 'gives', its(id).marks.size, 'marks')
  return Response.json({ annotations: [...its(id).marks.values()], nextPageOffsetToken: null }, { headers: { etag: tag(id) } })
}
