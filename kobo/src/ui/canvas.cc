#include "canvas.h"
#include <QCache>
#include <QFontDatabase>
#include <QGlyphRun>
#include <QHash>
#include <QRawFont>
#include <QTextLayout>
#include <cmath>
#include "icons.h"

namespace ui {

//                    paper card  track mark  text  soft  muted accent on it
const Look LIGHT = {{ 0xff, 0xee, 0xcc, 0xcc, 0x00, 0x33, 0x55, 0x44, 0xff }, false};
const Look DARK  = {{ 0x00, 0x22, 0x44, 0x44, 0xdd, 0xbb, 0x99, 0xbb, 0x00 }, true};

// --- letters -------------------------------------------------------------------------------------------------------

// Each weight is its own family (tools/fonts.py).
static QString family(const Type &t) { return t.face.isEmpty() ? QString("Atril%1").arg(t.weight) : t.face; }

bool loadFonts() {
    static int state = -1;
    if (state < 0) {
        state = 1;
        foreach (const char *f, QList<const char *>() << "Atril400" << "Atril500" << "Atril600" << "Atril700" << "Atril800")
            if (QFontDatabase::addApplicationFont(QString(":/atril/fonts/%1.ttf").arg(f)) < 0) state = 0;
    }
    return state == 1;
}

struct Shaped {                      // a text already turned into letters in place, in panel pixels
    struct Line { QList<QGlyphRun> runs; qreal base, width; };  // base: where Qt put the letters' foot
    QVector<Line> lines;
};

static Shaped *lay(const QString &text, const Type &t, qreal width, qreal scale) {
    QFont f(family(t));
    f.setPixelSize(qRound(t.size * scale)); f.setHintingPreference(QFont::PreferNoHinting); f.setKerning(true);
    f.setStyleStrategy(QFont::StyleStrategy(QFont::PreferOutline | QFont::ForceOutline));
    if (t.spacing) { f.setLetterSpacing(QFont::AbsoluteSpacing, t.spacing * scale); f.setWordSpacing(2 * t.spacing * scale); }  // Qt 5.2 forgets both sides of a space
    QTextOption o; o.setUseDesignMetrics(true); o.setWrapMode(width > 0 ? QTextOption::WordWrap : QTextOption::NoWrap);
    QTextLayout l(text, f); l.setTextOption(o); l.setCacheEnabled(false);
    Shaped *s = new Shaped;
    l.beginLayout();
    for (;;) {
        QTextLine line = l.createLine();
        if (!line.isValid()) break;
        line.setLineWidth(width > 0 ? width * scale : 1e6); line.setPosition(QPointF(0, 0));
        Shaped::Line r; r.runs = line.glyphRuns(); r.base = r.runs.isEmpty() || r.runs[0].positions().isEmpty() ? 0 : r.runs[0].positions()[0].y(); r.width = line.naturalTextWidth() - t.spacing * scale;
        s->lines << r;
        if (width <= 0) break;
    }
    l.endLayout();
    return s;
}

static QCache<QString, Shaped> &cache() { static QCache<QString, Shaped> c(1200); return c; }
static const Shaped &laid(const QString &text, const Type &t, qreal width, qreal scale) {
    QString key = QString("%1 %2 %3 %4 %5|").arg(t.weight).arg(t.size).arg(t.spacing).arg(width).arg(scale) + t.face + '|' + text;
    Shaped *s = cache().object(key);
    if (!s) { s = lay(text, t, width, scale); cache().insert(key, s); }
    return *s;
}

// Outlines, once for each letter of each font and size.
static const QPainterPath &outline(const QRawFont &font, quint32 glyph) {
    static QList<QRawFont> fonts; static QHash<quint64, QPainterPath> paths;
    int i = 0;
    while (i < fonts.size() && !(fonts[i] == font)) i++;
    if (i == fonts.size()) fonts << font;
    quint64 key = quint64(i) << 32 | glyph;
    QHash<quint64, QPainterPath>::iterator it = paths.find(key);
    if (it == paths.end()) { QPainterPath p = font.pathForGlyph(glyph); p.setFillRule(Qt::WindingFill); it = paths.insert(key, p); }
    return *it;
}

static const qreal UP = 1984 / 2048., DOWN = 494 / 2048.;  // of the font, over and under the line
// Where the letters rest when a line's box is centred at `middle`: a whole unit, by the rule of the browser the design was
// drawn with (when the part under the line is rounded down, the line goes up by one).
qreal baseline(const Type &t, qreal middle) {
    qreal line = t.line * t.size; int up = qRound(UP * t.size), down = qRound(DOWN * t.size);
    if (down < DOWN * t.size) { up--; down++; }
    return std::floor(middle - line / 2 + std::floor((line - up - down) / 2) + .5) + up;
}

qreal Canvas::width(const QString &text, const Type &t) { return text.isEmpty() ? 0 : laid(text, t, 0, 2).lines[0].width / 2; }

void Canvas::glyphs(const Shaped &s, int n, qreal x, qreal base, Ink ink) {
    if (!painter || n >= s.lines.size()) return;
    const Shaped::Line &l = s.lines[n];
    painter->save(); painter->resetTransform();
    painter->setPen(Qt::NoPen); painter->setBrush(QColor(look(ink)));
    QPointF o = (QPointF(x, base) - corner) * scale; o.setY(std::floor(o.y() + .5) - l.base);
    foreach (const QGlyphRun &r, l.runs) {
        QRawFont f = r.rawFont(); QVector<quint32> g = r.glyphIndexes(); QVector<QPointF> p = r.positions();
        for (int i = 0; i < g.size(); i++) {
            const QPainterPath &path = outline(f, g[i]);
            if (path.isEmpty()) continue;
            QPointF at = o + p[i];
            painter->translate(at); painter->drawPath(path); painter->translate(-at);
        }
    }
    painter->restore();
}

static QString cut(const QString &text, const Type &t, qreal w) {
    int a = 0, b = text.size();
    while (a < b) { int m = (a + b + 1) / 2; if (Canvas::width(text.left(m).trimmed() + QChar(0x2026), t) <= w) a = m; else b = m - 1; }
    return text.left(a).trimmed() + QChar(0x2026);
}

qreal Canvas::line(const QString &text, const Type &t, qreal x, qreal y, qreal w, qreal h, Ink ink, Align align) {
    if (text.isEmpty()) return 0;
    QString s = text; qreal n = width(s, t);
    if (n > w + .3) { s = cut(s, t, w); n = width(s, t); }
    glyphs(laid(s, t, 0, scale), 0, align == Left ? x : align == Center ? x + (w - n) / 2 : x + w - n, baseline(t, y + h / 2), ink);
    return n;
}

qreal Canvas::at(const QString &text, const Type &t, qreal x, qreal base, qreal w, Ink ink) {
    QString s = width(text, t) > w + .3 ? cut(text, t, w) : text; glyphs(laid(s, t, 0, scale), 0, x, base, ink); return width(s, t);
}

qreal Canvas::line(const QVector<Span> &spans, qreal x, qreal y, qreal w, qreal h) {
    qreal at = x;
    foreach (const Span &s, spans) {
        qreal n = width(s.text, s.type), left = x + w - at;
        if (n > left) { at += line(s.text, s.type, at, y, left, h, s.ink); break; }
        // the space at the end of a piece is part of its width
        at += line(s.text, s.type, at, y, n, h, s.ink);
    }
    return at - x;
}

qreal Canvas::text(const QString &text, const Type &t, qreal x, qreal y, qreal w, Ink ink, Align align, bool even, int most) {
    if (text.isEmpty()) return 0;
    const Shaped *s = &laid(text, t, w, scale); int n = s->lines.size(); QString body = text;
    if (most && n > most) {   // cut at the last line allowed
        int a = 0, b = text.size();
        while (a < b) { int m = (a + b + 1) / 2; if (laid(text.left(m).trimmed() + QChar(0x2026), t, w, scale).lines.size() <= most) a = m; else b = m - 1; }
        body = text.left(a).trimmed() + QChar(0x2026); s = &laid(body, t, w, scale); n = s->lines.size();
    }
    if (even && n > 1 && n < 5) {
        // "El conde / de Montecristo", not "El conde de / Montecristo": a short word goes with the next one, if there's room
        QString kept = body; int word = 0;
        for (int i = 0; i < kept.size(); i++) if (kept[i] == ' ') { if (i - word < 4 && i > word) kept[i] = QChar(0xA0); word = i + 1; }
        const Shaped &q = laid(kept, t, w, scale); bool fits = q.lines.size() <= n; foreach (const Shaped::Line &l, q.lines) if (l.width > w * scale) fits = false;
        if (fits) body = kept;
        qreal a = w / n, b = w;
        for (int i = 0; i < 9; i++) { qreal m = (a + b) / 2; const Shaped &q = laid(body, t, m, scale); bool fits = q.lines.size() <= n; foreach (const Shaped::Line &l, q.lines) if (l.width > m * scale) fits = false; if (fits) b = m; else a = m; }
        s = &laid(body, t, b, scale);
    }
    qreal step = t.line * t.size;
    for (int i = 0; i < s->lines.size(); i++) {
        qreal lw = s->lines[i].width / scale;
        glyphs(*s, i, align == Left ? x : align == Center ? x + (w - lw) / 2 : x + w - lw, baseline(t, y + step * (i + .5)), ink);
    }
    return step * s->lines.size();
}

int Canvas::fitting(const QString &text, const Type &t, qreal w, int lines) {
    if (laid(text, t, w, 2).lines.size() <= lines) return text.size();
    int a = 0, b = text.size(); while (a < b) { int m = (a + b + 1) / 2; if (laid(text.left(m), t, w, 2).lines.size() <= lines) a = m; else b = m - 1; }
    int word = text.lastIndexOf(' ', a); return word > 0 ? word : qMax(1, a);
}

// --- shapes --------------------------------------------------------------------------------------------------------

Canvas::Canvas(QImage *image, const Look &look, qreal scale, QPointF corner) : look(look), scale(scale), corner(corner), painter(0) {
    if (!image) return;
    painter = new QPainter(image); painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter->scale(scale, scale); painter->translate(-corner);
}
Canvas::~Canvas() { delete painter; }

void Canvas::shape(const QPainterPath &path, Ink ink) { if (painter) painter->fillPath(path, QColor(look(ink))); }
// Boxes start and end on whole pixels of the panel: on e-ink a half covered edge is one more grey line.
static void snap(qreal &x, qreal &w, qreal scale, qreal corner) {
    qreal a = qRound((x - corner) * scale) / scale + corner, b = qRound((x + w - corner) * scale) / scale + corner; x = a; w = b - a;
}
void Canvas::fill(qreal x, qreal y, qreal w, qreal h, Ink ink, qreal round) {
    if (!painter || w <= 0 || h <= 0) return;
    snap(x, w, scale, corner.x()); snap(y, h, scale, corner.y());
    if (round <= 0) { painter->fillRect(QRectF(x, y, w, h), QColor(look(ink))); return; }
    QPainterPath p; round = qMin(round, qMin(w, h) / 2); p.addRoundedRect(QRectF(x, y, w, h), round, round); shape(p, ink);
}
void Canvas::frame(qreal x, qreal y, qreal w, qreal h, Ink ink, qreal line, qreal round) {
    if (!painter) return;
    snap(x, w, scale, corner.x()); snap(y, h, scale, corner.y());
    QPainterPath p; p.setFillRule(Qt::OddEvenFill); qreal in = qMax<qreal>(round - line, 0);
    p.addRoundedRect(QRectF(x, y, w, h), round, round); p.addRoundedRect(QRectF(x + line, y + line, w - 2 * line, h - 2 * line), in, in); shape(p, ink);
}
void Canvas::circle(qreal cx, qreal cy, qreal r, Ink ink) { QPainterPath p; p.addEllipse(QPointF(cx, cy), r, r); shape(p, ink); }

void Canvas::icon(const char *name, qreal x, qreal y, qreal size, Ink ink) {
    if (!painter) return;
    const Icon *i = ui::icon(name);
    if (!i) return;
    painter->save(); painter->translate(x, y); painter->scale(size / 24, size / 24);
    if (i->solid) painter->fillPath(i->path, QColor(look(ink)));
    else painter->strokePath(i->path, QPen(QColor(look(ink)), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->restore();
}

void Canvas::picture(const QImage &image, qreal x, qreal y, qreal round) {
    if (!painter || image.isNull()) return;
    QPointF at = (QPointF(x, y) - corner) * scale; QPoint o(qRound(at.x()), qRound(at.y()));
    painter->save(); painter->resetTransform();
    if (round <= 0) painter->drawImage(o, image);
    else {
        QPainterPath p; p.addRoundedRect(QRectF(o, image.size()), round * scale, round * scale);
        QBrush b(image); QTransform t; t.translate(o.x(), o.y()); b.setTransform(t); painter->setRenderHint(QPainter::SmoothPixmapTransform, false); painter->fillPath(p, b);
    }
    painter->restore();
}

// --- what can be touched ----------------------------------------------------------------------------------------------

void Canvas::tap(qreal x, qreal y, qreal w, qreal h, const Act &act, const QRectF &seen, qreal round) { Spot s = { Spot::Tap, QRectF(x, y, w, h), act, Slide(), 0, 0, seen, round }; spots << s; }
void Canvas::hold(qreal x, qreal y, qreal w, qreal h, const Act &act) { Spot s = { Spot::Hold, QRectF(x, y, w, h), act, Slide(), 0, 0, QRectF(), 0 }; spots << s; }
void Canvas::drag(qreal x, qreal y, qreal w, qreal h, qreal from, qreal length, const Slide &slide) { Spot s = { Spot::Drag, QRectF(x, y, w, h), Act(), slide, from, length, QRectF(), 0 }; spots << s; }

qreal Canvas::measure(const Look &look, const std::function<qreal(Canvas &)> &draw) { Canvas c(0, look); return draw(c); }

}
