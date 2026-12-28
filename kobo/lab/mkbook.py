"""A small EPUB of our own with everything a finger can find: figures, notes, links, parts in its index and a cover. mkbook.py OUT.epub
books/luz is this one as Atril converts it (README.md, "Other books")."""
import io, os, sys, zipfile
from PIL import Image, ImageDraw, ImageFont
W = 'http://www.w3.org/1999/xhtml'
font = lambda n: ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../res/fonts/Atril500.ttf'), n)
def spectrum():
    im = Image.new('RGB', (1400, 620), 'white'); d = ImageDraw.Draw(im)
    x = [60, 330, 560, 760, 900, 1130, 1340]; names = ['Radio', 'Microondas', 'Infrarrojo', 'Visible', 'Ultravioleta', 'Rayos X']
    for i, n in enumerate(names):
        g = 235 - i * 26; d.rectangle((x[i], 200, x[i + 1], 380), fill=(g, g, g), outline='black', width=3); d.text(((x[i] + x[i + 1]) / 2, 290), n, font=font(28), fill='black' if g > 130 else 'white', anchor='mm')
    d.line((980, 130, 980, 470), fill='black', width=5); d.text((960, 110), 'no ionizantes', font=font(34), fill='black', anchor='ra'); d.text((1000, 110), 'ionizantes', font=font(34), fill='black', anchor='la')
    d.text((60, 520), '10⁶ Hz', font=font(30), fill='black'); d.text((1340, 520), '10¹⁸ Hz', font=font(30), fill='black', anchor='ra'); return im
def cover():
    im = Image.new('RGB', (900, 1300), '#4c4d4f'); d = ImageDraw.Draw(im); d.text((80, 160), 'Luz y ondas', font=font(120), fill='white'); d.text((80, 1160), 'Apunte de prueba', font=font(52), fill='#bdbec0')
    for i in range(9): d.arc((150 + i * 30, 420 + i * 30, 750 - i * 30, 1020 - i * 30), 0, 360, fill='#bdbec0', width=8)
    return im
def png(im): b = io.BytesIO(); im.save(b, 'PNG'); return b.getvalue()
P = lambda *t: ''.join(f'<p>{x}</p>' for x in t)
long = P(*['La energía de cada fotón depende solo de la frecuencia: cuanto más alta, más energía lleva. Por eso una lámpara muy potente de luz visible calienta la piel pero no arranca electrones, mientras que una fuente débil de rayos X sí puede hacerlo, aunque entregue mil veces menos energía en total.',
  'En la práctica se mide la dosis, que es la energía absorbida por cada kilogramo de tejido. El daño depende también del tipo de radiación, del órgano y del tiempo en que se recibe. Los límites para el público son veinte veces más bajos que los de quienes trabajan con ella.',
  'Quien prepara el examen conviene que separe las dos ideas: cuánta energía llega y cuánta trae cada paquete. La primera se arregla con distancia y blindaje; la segunda, no.'] * 3)
CH = [('mapa', 'Mapa del parcial', '<ul>' + ''.join(f'<li><a href="{h}.xhtml">{t}</a></li>' for h, t in [('luz', 'Qué es la luz'), ('ion', 'Ionizantes y no ionizantes'), ('tox', 'Toxicología'), ('fin', 'Repaso')]) + '</ul>' + P('Cada tema dura una clase. Los que están arriba entraron siempre; el de toxicología, una de cada dos veces.')),
  ('luz', 'Qué es la luz', P('La luz es una onda que no necesita nada para viajar.<a epub:type="noteref" href="#n1">1</a> Se la describe por su frecuencia o por su longitud de onda.', 'Hertz la produjo por primera vez en un laboratorio en 1887<a epub:type="noteref" href="#n34">34</a>, veinte años después de que Maxwell la calculara.') + long + '<aside epub:type="footnote" id="n1"><p>1. En el vacío va a 299.792 kilómetros por segundo, siempre.</p></aside><aside epub:type="footnote" id="n34"><p>«No dos veces por lo mismo»: a nadie se lo puede juzgar dos veces por el mismo delito.</p></aside>'),
  ('ion', 'Ionizantes y no ionizantes', P('El límite está cerca de los 10 electronvoltios: por encima, un fotón arranca electrones.') + '<figure><img src="fig.png" alt="espectro"/><figcaption>Ionizantes y no ionizantes: el UV queda partido</figcaption></figure>' + long),
  ('tox', 'Toxicología', P('La dosis hace al veneno. Volvé al <a href="mapa.xhtml">mapa</a> cuando termines, o saltá <a href="#cierre">al cierre</a>.<a epub:type="noteref" href="notas.xhtml#larga">*</a>') + long * 2 + '<p id="cierre">Con esto termina la toxicología.</p>' + P('Queda la guía.')),
  ('fin', 'Repaso', P('Tres preguntas alcanzan para saber si quedó: qué es un fotón, dónde está el límite y qué se hace con la distancia.', 'Fin.')),
  ('notas', 'Notas', '<ol><li id="larga"><p>* ' + ' '.join(f'Esta es la oración número {i} de una nota larga, de esas que un autor escribe cuando no se anima a borrar nada.' for i in range(1, 15)) + ' <a href="tox.xhtml">↩</a></p></li></ol>')]
doc = lambda t, b, h=1: f'<?xml version="1.0" encoding="utf-8"?><!DOCTYPE html><html xmlns="{W}" xmlns:epub="http://www.idpf.org/2007/ops" lang="es" xml:lang="es"><head><title>{t}</title></head><body><section><h{h}>{t}</h{h}>{b}</section></body></html>'
nav = '<nav epub:type="toc"><ol><li><a href="mapa.xhtml">Mapa del parcial</a></li><li><a href="luz.xhtml">Primera parte</a><ol><li><a href="luz.xhtml">Qué es la luz</a></li><li><a href="ion.xhtml">Ionizantes y no ionizantes</a></li></ol></li><li><a href="tox.xhtml">Toxicología</a></li><li><a href="fin.xhtml">Repaso</a></li></ol></nav>'
items = ''.join(f'<item id="{i}" href="{i}.xhtml" media-type="application/xhtml+xml"/>' for i, _, _ in CH)
opf = f'<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id" xml:lang="es"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="id">urn:prueba:luz</dc:identifier><dc:title>Luz y ondas</dc:title><dc:creator>Apunte de prueba</dc:creator><dc:language>es</dc:language><meta property="dcterms:modified">2026-01-01T00:00:00Z</meta></metadata><manifest><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/><item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/><item id="fig" href="fig.png" media-type="image/png"/>{items}</manifest><spine>' + ''.join(f'<itemref idref="{i}"/>' for i, _, _ in CH) + '</spine></package>'
with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('mimetype', 'application/epub+zip', zipfile.ZIP_STORED)
    z.writestr('META-INF/container.xml', '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
    z.writestr('OEBPS/content.opf', opf); z.writestr('OEBPS/nav.xhtml', doc('Índice', nav)); z.writestr('OEBPS/fig.png', png(spectrum())); z.writestr('OEBPS/cover.png', png(cover()))
    for i, t, b in CH: z.writestr(f'OEBPS/{i}.xhtml', doc(t, b))
