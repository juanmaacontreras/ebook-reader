// The places of a chapter as Atril's own interface on the Kobo finds them in the KEPUB (kobo/src/app/words.cc). What both
// must agree on is in kobo/test/places.json, which the add-on's tests read too; `vitest -u` writes it again.
import * as CFI from 'foliate-js/epubcfi.js'
import { expect, it } from 'vitest'
import { addKoboSpans } from '../src/book/kepub'
import { segmentDocument } from '../src/book/sentences'

const CHAPTER = `<?xml version="1.0" encoding="utf-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops" lang="es"><head><title>El faro</title><style>p { margin: 0 }</style></head>
<body class="cap">
  <!-- lo que nadie lee -->
  <section epub:type="chapter" id="c1">
    <h1>Capítulo 2 <br/><small>El faro</small></h1>
    <p>Llovía sobre el puerto. El farero <i>no</i> bajó:   miraba las <b>luces de <em>la otra orilla</em></b>, inmóvil<a epub:type="noteref" href="#n1">1</a>.
      —¿Vos lo viste? —preguntó.</p>
    <p></p>
    <div>Suelto &amp; sin párrafo.<p id="p[3]">Agua&#160;y sal &lt;todo&gt; el año: 299.792 pasos.</p> Después, nada. <img src="faro.jpg" alt="El faro"/> Ni un barco 🚢 pasó.</div>
    <blockquote><p><span class="a"><span>Dos</span> <span>veces.</span></span> <!-- y otra --> Tres veces.</p></blockquote>
    <aside epub:type="footnote" id="n1"><p>1. Así lo contaba <i>ella</i>.</p></aside>
  </section>
</body></html>`

it('names each piece of a chapter as the Kobo does', async () => {
  const doc = new DOMParser().parseFromString(CHAPTER, 'application/xhtml+xml')
  const sentences = segmentDocument(doc, 'es')
  const places = sentences.flatMap((s, k) => s.pieces.map(([node, from, to], j) => {
    const r = doc.createRange()
    r.setStart(node, from)
    r.setEnd(node, to)
    const [parent, start] = CFI.fromRange(r).replace(/\[(?:\^.|[^\]^])*\]/g, '').slice('epubcfi('.length, -1).split(',')
    return { n: k + 1, m: j + 1, path: parent + start, text: node.data.slice(from, to) }
  }))
  expect(places.length).toBeGreaterThan(12)
  addKoboSpans(doc, sentences)
  const page = new XMLSerializer().serializeToString(doc)
  await expect(JSON.stringify({ page, places }, null, 1) + '\n').toMatchFileSnapshot('../../kobo/test/places.json')
})
