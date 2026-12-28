"""The letters of the add-on: static cuts of Adwaita Sans (Inter with another l, OFL 1.1), only the characters that
Latin languages use. Qt 5.2 reads neither variable fonts nor optical sizes, so each use has its own file and its own
family name, always "regular": Qt then never fattens or slants one by itself.
Run when a weight changes: uv run --with fonttools python kobo/tools/fonts.py [AdwaitaSans-Regular.ttf]"""
import sys
from pathlib import Path
from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

SRC = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/Adwaita/AdwaitaSans-Regular.ttf'
OUT = Path(__file__).resolve().parent.parent / 'res/fonts'
LATIN = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x218, 0x219, 0x21A, 0x21B, *range(0x2010, 0x2027), 0x202F, 0x2030, 0x2032, 0x2033,
         0x2039, 0x203A, 0x2044, 0x20AC, 0x2116, 0x2122, *range(0x2190, 0x2194), 0x2212, 0x2260, 0x2264, 0x2265]
# family: weight, figures all of one width. The optical size is the smallest for all of them: the one the design was drawn
# with, and the one that reads best on e-ink.
CUTS = {'Atril400': (400, 1), 'Atril500': (500, 0), 'Atril600': (600, 1), 'Atril700': (700, 0), 'Atril800': (800, 0)}
total = 0
for family, (weight, tabular) in CUTS.items():
    f = instantiateVariableFont(TTFont(SRC), {'wght': weight, 'opsz': 14})
    if tabular:                                  # Qt 5.2 can't ask for "tnum": the wide figures become the figures
        g, figures = f['GSUB'].table, {}
        for rec in g.FeatureList.FeatureRecord:
            if rec.FeatureTag == 'tnum':
                for i in rec.Feature.LookupListIndex:
                    for st in g.LookupList.Lookup[i].SubTable: figures.update(getattr(st, 'ExtSubTable', st).mapping)
        for table in f['cmap'].tables:
            for code, name in list(table.cmap.items()):
                if 0x30 <= code <= 0x39 and name in figures: table.cmap[code] = figures[name]
    o = Options(); o.layout_features = ['kern', 'mark', 'ccmp']; o.hinting = False; o.name_IDs = [0, 13, 14]; o.notdef_outline = True; o.drop_tables += ['STAT', 'MVAR', 'HVAR', 'avar']
    s = Subsetter(o); s.populate(unicodes=LATIN); s.subset(f)
    for nid, text in ((1, family), (2, 'Regular'), (4, family), (6, family), (3, f'{family}; from Adwaita Sans, https://gitlab.gnome.org/GNOME/adwaita-fonts')):
        f['name'].setName(text, nid, 3, 1, 0x409); f['name'].setName(text, nid, 1, 0, 0)
    f['OS/2'].usWeightClass = 400; f['OS/2'].fsSelection = 0x40; f['head'].macStyle = 0
    OUT.mkdir(parents=True, exist_ok=True); f.save(OUT / f'{family}.ttf'); n = (OUT / f'{family}.ttf').stat().st_size; total += n
    print(family, len(f.getGlyphOrder()), 'glyphs', n // 1024, 'KB')
print('all', total // 1024, 'KB')
