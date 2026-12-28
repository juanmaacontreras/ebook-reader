"""The add-on's icons: the family's own (~/projects/estilo, Lucide), as absolute moves, lines and curves that ui/icons.cc
reads without an SVG library. The two letters of the "Grosor" slider come from the font, at the weights it moves between.
Run when an icon is added: uv run --with fonttools python kobo/tools/icons.py"""
import re, tomllib
from pathlib import Path
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.svgLib.path import SVGPath
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

LOOK = Path.home() / 'projects/estilo/src/estilo'
FONT = '/usr/share/fonts/Adwaita/AdwaitaSans-Regular.ttf'
USED = '''back forward close check search settings list type sun moon warm wifi wifi-good wifi-fair wifi-weak lock phone trash update
bolt usb undo highlighter caps erase battery-low battery-charging book clock power user screen tablet chart'''.split()
names = tomllib.loads((LOOK / 'icons.toml').read_text())['icons']

def num(v): return re.sub(r'\.?0+$', '', f'{v:.3f}') if '.' in f'{v:.3f}' else str(v)
def text(pen):
    out, at = [], None
    for op, pts in pen.value:
        if op == 'moveTo': out.append('M' + ' '.join(num(v) for v in pts[0])); at = pts[0]
        elif op == 'lineTo': out.append('L' + ' '.join(num(v) for v in pts[0])); at = pts[0]
        elif op == 'curveTo': out.append('C' + ' '.join(num(v) for p in pts for v in p)); at = pts[-1]
        elif op == 'qCurveTo':
            pts = list(pts)
            for i, c in enumerate(pts[:-1]):
                n = pts[-1] if i == len(pts) - 2 else ((c[0] + pts[i + 1][0]) / 2, (c[1] + pts[i + 1][1]) / 2)
                a = [(at[k] + 2 * (c[k] - at[k]) / 3) for k in (0, 1)]; b = [(n[k] + 2 * (c[k] - n[k]) / 3) for k in (0, 1)]
                out.append('C' + ' '.join(num(v) for p in (a, b, n) for v in p)); at = n
        elif op == 'closePath': out.append('Z')
    return ' '.join(out)

rows = []
for name in USED:
    drawn = names[name]; drawn = drawn if isinstance(drawn, str) else drawn['from']
    pen = DecomposingRecordingPen(None); SVGPath.fromstring((LOOK / 'lucide' / f'{drawn}.svg').read_bytes()).draw(pen); rows.append((name, text(pen), 'false'))
for name, weight in (('a-thin', 300), ('a-black', 900)):      # 22 px letters in a 24 px box, resting on y = 20
    f = instantiateVariableFont(TTFont(FONT), {'wght': weight, 'opsz': 22}); g = f.getGlyphSet()['A']; k = 22 / f['head'].unitsPerEm
    pen = DecomposingRecordingPen(f.getGlyphSet()); g.draw(TransformPen(pen, (k, 0, 0, -k, 12 - g.width * k / 2, 20))); rows.append((name, text(pen), 'true'))
out = Path(__file__).resolve().parent.parent / 'src/ui/icons.inc'
out.write_text('// Written by tools/icons.py. The drawings are Lucide\'s (https://lucide.dev), ISC licence.\n'
               + ''.join(f'{{"{n}", "{d}", {fill}}},\n' for n, d, fill in rows))
print(len(rows), 'icons', out.stat().st_size, 'bytes')
