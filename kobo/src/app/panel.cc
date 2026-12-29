#include "panel.h"
#include <QPaintEvent>
#include <QPainter>
#include <QTouchEvent>
#include <cmath>
#include "../nickel/nickel.h"

using namespace ui;

ui::Look Panel::look = LIGHT;
std::function<QImage()> Panel::page;
static const qreal SCALE = 2;
static const qreal LINE = 3;                   // units: the frame around what is touched
static const int HOLD = 500;                   // ms
static const int STAYS = 6000;                 // ms: what was touched stays marked while it does its work (a book that opens), and this at most
static const qreal NEAR = 10;                  // units: a finger that misses by this still counts

Panel::Panel(QWidget *window) : QWidget(window), lets(false), height(0), top(0), lid(0), down(false), used(false), dragging(false), pulling(false), apart(0), timer(0), stays(0) {
    setAttribute(Qt::WA_OpaquePaintEvent); setAttribute(Qt::WA_NoSystemBackground); setAttribute(Qt::WA_AcceptTouchEvents);
    setFocusPolicy(Qt::NoFocus); hide();
}

void Panel::show(const Screen &s, const Sheet &over) { lets = false; screen = s; sheet = over; height = 0; redraw(); }
void Panel::showTop(const Screen &s, qreal h) { screen = s; sheet = Sheet(); height = h; redraw(); }
void Panel::putAway() { lets = false; screen = Screen(); sheet = Sheet(); outside = Act(); stretch = 0; spots.clear(); image = QImage(); pressed = QRect(); down = false; hide(); }

// What changed between two images of the same size: bands of rows, each as wide as its change.
static QRegion changed(const QImage &a, const QImage &b) {
    QRegion r; int w = a.width(), h = a.height(), first = -1, last = 0, left = w, right = 0;
    for (int y = 0; y <= h; y++) {
        const QRgb *p = y < h ? (const QRgb *)a.constScanLine(y) : 0, *q = y < h ? (const QRgb *)b.constScanLine(y) : 0;
        bool same = y == h || !memcmp(p, q, w * sizeof(QRgb));
        if (!same) {
            int l = 0, e = w; while (p[l] == q[l]) l++; while (p[e - 1] == q[e - 1]) e--;
            if (first < 0) first = y;
            left = qMin(left, l); right = qMax(right, e); last = y + 1;
        } else if (first >= 0 && (y == h || y - last > 32)) { r += QRect(left, first, right - left, last - first); first = -1; left = w; right = 0; }
    }
    return r;
}

// A line of text that the edge of a sheet would cut goes away whole: from `y`, the rows it takes up and down.
static void cutLine(const QImage &page, int y, QRgb paper, int *from, int *to) {
    const int FAR = 150; *from = *to = y; if (page.isNull() || y <= 0 || y >= page.height()) return;
    struct { const QImage &im; int paper; bool operator()(int r) const { const QRgb *p = (const QRgb *)im.constScanLine(r); for (int x = 0; x < im.width(); x++) if (qAbs(qGray(p[x]) - paper) > 24) return false; return true; } } blank = { page, qGray(paper) };
    if (blank(y - 1) || blank(y)) return;
    int a = y - 1, b = y; while (a > 0 && y - a < FAR && !blank(a - 1)) a--; while (b < page.height() && b - y < FAR && !blank(b)) b++;
    if (y - a < FAR && b - y < FAR) { *from = a; *to = b; }
}

void Panel::redraw(bool flash) {
    if (!screen && !sheet) return;
    const int W = qRound(WIDTH * SCALE), H = qRound(HEIGHT * SCALE); QRect area(0, 0, W, H); QImage im;
    if (screen && !height) { im = QImage(W, H, QImage::Format_RGB32); im.fill(look(Paper)); }
    else {
        // Over the page: its own part, with the page showing around the rounded corners.
        QImage under = page ? page() : QImage(); int edge, from, to;
        if (height) edge = qRound(height * SCALE); else { Canvas m(0, look, SCALE); edge = qRound(std::floor(sheet(m)) * SCALE); }
        cutLine(under, edge, look(Paper), &from, &to); area = height ? QRect(0, 0, W, to) : QRect(0, from, W, H - from);
        im = QImage(area.size(), QImage::Format_RGB32); im.fill(look(Paper));
        if (!under.isNull()) { QPainter p(&im); p.drawImage(QPoint(), under, area); if (to > from) p.fillRect(QRect(0, from - area.top(), W, to - from), QColor(look(Paper))); }
    }
    {
        Canvas c(&im, look, SCALE, QPointF(0, area.top() / SCALE));
        if (screen) { screen(c); if (sheet) { c.spots.clear(); c.before = c.after = Act(); lid = sheet(c); } } else sheet(c);
        spots = c.spots; before = c.before; after = c.after;
    }
    bool moved = area != geometry() || isHidden(); QRegion r = !moved && image.size() == im.size() ? changed(image, im) : QRegion(QRect(QPoint(), area.size()));
    image = im; pressed = QRect(); top = area.top() / SCALE;            // the finger's mark, if any, is one more thing that changed
    if (moved) { setGeometry(area); QWidget::show(); raise(); }
    if (r.isEmpty() && !flash) return;
    if (!flash) { update(r); return; }
    setAttribute(Qt::WA_KoboEpdUpdateModeFull); setAttribute(Qt::WA_KoboEpdWfModeGC16); repaint();
    setAttribute(Qt::WA_KoboEpdUpdateModeFull, false); setAttribute(Qt::WA_KoboEpdWfModeGC16, false);
}

void Panel::paintEvent(QPaintEvent *e) {
    QPainter p(this); foreach (const QRect &r, e->region().rects()) p.drawImage(r.topLeft(), image, r);
}

// The e-ink takes about half a second for greys and half of that for plain black and white: so there is no grey in the frame, and
// it goes with the quick way of drawing, as Kobo's own buttons do. Only its edge is sent: what is inside stays as it is.
void Panel::press(const Spot &s) {
    lift(); QRect r = QRectF(s.seen.x() * SCALE, (s.seen.y() - top) * SCALE, s.seen.width() * SCALE, s.seen.height() * SCALE).toAlignedRect() & image.rect(); if (r.isEmpty()) return;
    under = image.copy(r); pressed = r; qreal line = LINE * SCALE, round = qMin(s.round * SCALE, qMin(r.width(), r.height()) / 2.), in = qMax<qreal>(round - line, 0);
    int light = 0, dark = 0; for (int x = under.width() / 4; x < under.width() * 3 / 4; x++) for (int k = 0; k < 2; k++) (qGray(under.pixel(x, k ? under.height() - 1 - line / 2 : line / 2)) > 127 ? light : dark)++;
    QPainterPath f; f.setFillRule(Qt::OddEvenFill); f.addRoundedRect(r, round, round); f.addRoundedRect(QRectF(r).adjusted(line, line, -line, -line), in, in);
    QPainter(&image).fillPath(f, light >= dark ? Qt::black : Qt::white); int edge = std::ceil(line + .3 * round);
    setAttribute(Qt::WA_KoboEpdWfModeDirect); foreach (const QRect &side, (QRegion(r) - r.adjusted(edge, edge, -edge, -edge)).rects()) repaint(side); setAttribute(Qt::WA_KoboEpdWfModeDirect, false);
}
void Panel::lift() {
    if (stays) { killTimer(stays); stays = 0; }
    if (pressed.isNull()) return;
    QRect r = pressed; pressed = QRect(); QPainter(&image).drawImage(r.topLeft(), under); update(r);
}
QImage Panel::shot() const { if (pressed.isNull()) return image; QImage im = image; QPainter(&im).drawImage(pressed.topLeft(), under); return im; }

const Spot *Panel::find(const QPointF &at, Spot::Kind kind) const {
    const Spot *best = 0; qreal far = NEAR;
    for (int i = spots.size() - 1; i >= 0; i--) {
        const Spot &s = spots[i]; if (s.kind != kind) continue;
        if (s.at.contains(at)) return &s;
        qreal dx = qMax<qreal>(qMax(s.at.left() - at.x(), at.x() - s.at.right()), 0), dy = qMax<qreal>(qMax(s.at.top() - at.y(), at.y() - s.at.bottom()), 0), d = qMax(dx, dy);
        if (d < far) { far = d; best = &s; }
    }
    return best;
}

static qreal along(const Spot &s, const QPointF &at) { return qBound<qreal>(0, (at.x() - s.from) / s.length, 1); }

void Panel::begin(const QPointF &at) {
    down = true; used = dragging = false; from = at;
    if (const Spot *s = find(at, Spot::Drag)) { held = *s; dragging = true; last.start(); Slide f = held.slide; f(along(held, at), false); return; }
    if (find(at, Spot::Hold)) { if (timer) killTimer(timer); timer = startTimer(HOLD); }
    if (const Spot *s = find(at, Spot::Tap)) if (s->act) press(*s);
}
void Panel::move(const QPointF &at) {
    if (!down) return;
    if (dragging) { if (last.elapsed() > 90) { last.restart(); Slide f = held.slide; f(along(held, at), false); } return; }
    if (timer && (at - from).manhattanLength() > 14) { killTimer(timer); timer = 0; }
}
void Panel::end(const QPointF &at) {
    if (!down) return;
    down = false; if (timer) { killTimer(timer); timer = 0; }
    if (dragging) { dragging = false; Slide f = held.slide; f(along(held, at), true); return; }
    if (used) { lift(); return; }
    QPointF d = at - from;
    if (qAbs(d.x()) > 60 && qAbs(d.x()) > 2 * qAbs(d.y())) { Act f = d.x() > 0 ? before : after; if (f) f(); lift(); return; }
    if (d.y() > 60 && sheet && outside) { Act f = outside; f(); lift(); return; }        // a sheet swept down
    const Spot *a = find(from, Spot::Tap), *b = find(at, Spot::Tap);
    if (a && a == b) { Act f = a->act; f(); if (!pressed.isNull()) { if (stays) killTimer(stays); stays = startTimer(STAYS); } return; }
    lift();
    if (!a && !b && sheet && screen && outside && from.y() < lid) { Act f = outside; f(); }
}
void Panel::timerEvent(QTimerEvent *e) {
    if (e->timerId() == stays) { lift(); return; }
    if (e->timerId() != timer) return;
    killTimer(timer); timer = 0;
    if (const Spot *s = down ? find(from, Spot::Hold) : 0) { used = true; Act f = s->act; f(); }
}

bool Panel::event(QEvent *e) {
    switch (e->type()) {
    case QEvent::TouchBegin: case QEvent::TouchUpdate: case QEvent::TouchEnd: {
        QTouchEvent *t = static_cast<QTouchEvent *>(e); e->accept();
        if (t->touchPoints().isEmpty()) return true;
        QPointF at = t->touchPoints().first().pos() / SCALE + QPointF(0, top);
        if (stretch && e->type() != QEvent::TouchBegin) {
            bool over = e->type() == QEvent::TouchEnd, two = t->touchPoints().size() > 1; qreal now = two ? QLineF(t->touchPoints()[0].pos(), t->touchPoints()[1].pos()).length() : 0;
            if (two && !apart && now > 20) { apart = now; pulling = true; from = at; last.start(); }
            if (!two && !pulling && (at - from).manhattanLength() > 16) { pulling = true; last.start(); }
            if (pulling) {
                if (two && now > 0) held.length = now / apart; else if (!apart) held.length = 1;
                if (over || last.elapsed() > 300) { last.restart(); std::function<void(qreal, QPointF, bool)> f = stretch; f(apart ? held.length : 1, apart ? QPointF() : at - from, over); }
                if (over) { pulling = down = false; apart = 0; }
                return true;
            }
        }
        if (e->type() == QEvent::TouchBegin) begin(at); else if (e->type() == QEvent::TouchUpdate) move(at); else end(at);
        return true;
    }
    case QEvent::TouchCancel: down = false; lift(); if (timer) { killTimer(timer); timer = 0; } return true;
    default: return QWidget::event(e);
    }
}
