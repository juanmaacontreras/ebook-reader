// Drawing for the panel, and what a finger finds under it. Everything is measured in the design's units: the screen is
// 536 wide and 724 high, two panel pixels each. A screen is a function that draws itself on a Canvas and, as it goes,
// says which parts can be touched; it is drawn again whole after every change, and only what differs reaches the panel.
#pragma once
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QVector>
#include <functional>

namespace ui {

const int WIDTH = 536, HEIGHT = 724;

// The family's look (~/projects/estilo, Carbon) in the panel's sixteen greys. The only colours there are.
enum Ink { Paper, Card, Track, Mark, Text, Soft, Muted, Accent, OnAccent };
struct Look { uchar grey[9]; bool dark; QRgb operator()(Ink i) const { return qRgb(grey[i], grey[i], grey[i]); } };
extern const Look LIGHT, DARK;

// A letter: weight, size, space between letters, height of a line (in sizes).
struct Type {
    int weight; qreal size, spacing, line; QString face;  // face: another family (only to show how it looks)
    Type(int weight = 400, qreal size = 17, qreal spacing = 0, qreal line = 1.3) : weight(weight), size(size), spacing(spacing), line(line) {}
};
struct Span { QString text; Type type; Ink ink; Span(const QString &text = QString(), const Type &type = Type(), Ink ink = Text) : text(text), type(type), ink(ink) {} };  // a piece of a line written in several ways

enum Align { Left, Center, Right };

typedef std::function<void()> Act;
typedef std::function<void(qreal at, bool done)> Slide;  // where the finger is, 0 to 1; done when it leaves

struct Spot {               // something that can be touched
    enum Kind { Tap, Hold, Drag } kind;
    QRectF at;              // in design units, from the screen's corner
    Act act; Slide slide;
    qreal from, length;     // Drag: the track
    QRectF seen; qreal round;  // Tap: what gets a frame under the finger, and its corners
};

class Canvas {
public:
    // Draws on an image whose corner is at `corner` of the screen. Without an image it only measures.
    Canvas(QImage *image, const Look &look, qreal scale = 2, QPointF corner = QPointF());
    ~Canvas();

    const Look look;
    const qreal scale;
    QVector<Spot> spots;
    Act before, after;      // a finger swept to the right or to the left: the page before, the one after

    void fill(qreal x, qreal y, qreal w, qreal h, Ink ink, qreal round = 0);
    void frame(qreal x, qreal y, qreal w, qreal h, Ink ink, qreal line, qreal round = 0);  // drawn inwards
    void circle(qreal cx, qreal cy, qreal r, Ink ink);
    void shape(const QPainterPath &path, Ink ink);                                         // in design units
    void icon(const char *name, qreal x, qreal y, qreal size, Ink ink);                    // by its corner
    void picture(const QImage &image, qreal x, qreal y, qreal round = 0);                  // already at the panel's size

    static qreal width(const QString &text, const Type &type);
    // One line centred in the height of its box; what doesn't fit ends in "…". Returns the width written.
    qreal line(const QString &text, const Type &type, qreal x, qreal y, qreal w, qreal h, Ink ink, Align align = Left);
    qreal line(const QVector<Span> &spans, qreal x, qreal y, qreal w, qreal h);
    qreal at(const QString &text, const Type &type, qreal x, qreal baseline, qreal w, Ink ink);  // resting on a line given
    // Text that wraps. Returns its height. `even`: lines of similar length (titles). `most`: lines at most, 0 = all.
    qreal text(const QString &text, const Type &type, qreal x, qreal y, qreal w, Ink ink, Align align = Left, bool even = false, int most = 0);

    static int fitting(const QString &text, const Type &type, qreal w, int lines);         // how many of its letters go in that many lines, up to the end of a word

    void tap(qreal x, qreal y, qreal w, qreal h, const Act &act, const QRectF &seen, qreal round);         // `seen`: the thing itself, that a finger may miss by a little
    void tap(qreal x, qreal y, qreal w, qreal h, const Act &act, qreal round = 16) { tap(x, y, w, h, act, QRectF(x, y, w, h), round); }
    void hold(qreal x, qreal y, qreal w, qreal h, const Act &act);
    void drag(qreal x, qreal y, qreal w, qreal h, qreal from, qreal length, const Slide &slide);

    bool measuring() const { return !painter; }
    // Lays the same thing out without drawing it, to know how tall it is.
    static qreal measure(const Look &look, const std::function<qreal(Canvas &)> &draw);

private:
    Canvas(const Canvas &); Canvas &operator=(const Canvas &);
    void glyphs(const struct Shaped &s, int line, qreal x, qreal baseline, Ink ink);
    QPointF corner;
    QPainter *painter;
};

// Loads the letters (from the resources built into the library). Once, before the first Canvas.
bool loadFonts();
qreal baseline(const Type &type, qreal middle);  // where letters rest in a line centred at `middle`

}
