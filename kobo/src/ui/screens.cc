#include "screens.h"
#include <cmath>
#include "strings.h"

namespace ui {

// --- pieces ----------------------------------------------------------------------------------------------------------

static const Type LABEL(600, 19), BODY(400, 19, 0, 1.42), BUTTON(700, 18.5), TITLE(800, 25, -.6, 1.15), HEAD(800, 27, -.7), CAPTION(400, 17), FIGURE(600, 17);

// Where something of `size` starts so that it ends up in the middle.
static qreal mid(qreal from, qreal room, qreal size) { return from + (room - size) / 2; }
// The same for icons, which rest on whole units.
static qreal midIcon(qreal from, qreal room, qreal size) { return std::floor(mid(from, room, size) + .5); }

static void iconButton(Canvas &c, const char *icon, qreal x, qreal y, const Act &act, Ink ink = Soft, qreal size = 27) {
    c.icon(icon, midIcon(x, 56, size), midIcon(y, 56, size), size, ink); c.tap(x, y, 56, 56, act, QRectF(x + 4, y + 4, 48, 48), 14);
}

static void battery(Canvas &c, qreal x, qreal y, int percent) {
    c.frame(x, y, 27, 15, Muted, 2, 4.5);
    c.fill(x + 3.5, y + 3.5, 20 * qBound(0, percent, 100) / 100., 8, Muted, 1);
    QPainterPath nub; nub.moveTo(x + 27.5, y + 5); nub.lineTo(x + 28, y + 5); nub.arcTo(QRectF(x + 26, y + 5, 4, 4), 90, -90); nub.lineTo(x + 30, y + 8);
    nub.arcTo(QRectF(x + 26, y + 6, 4, 4), 0, -90); nub.lineTo(x + 27.5, y + 10); nub.closeSubpath(); c.shape(nub, Muted);
}

// Width of what a button says, with its icon.
static qreal inside(const QString &text, const char *icon) { return Canvas::width(text, BUTTON) + (*icon ? 32 : 0); }
static void button(Canvas &c, const QString &text, qreal x, qreal y, qreal w, qreal h, bool main, const Act &act, const char *icon = "") {
    c.fill(x, y, w, h, main ? Accent : Card, h / 2);
    Ink ink = main ? OnAccent : Text; qreal n = qMin(inside(text, icon), w - 24), at = mid(x, w, n);
    if (*icon) { c.icon(icon, at, mid(y, h, 22), 22, ink); at += 32; n -= 32; }
    c.line(text, BUTTON, at, y, n + 1, h, ink); c.tap(x, y, w, h, act, h / 2);
}
// Two buttons side by side across a sheet, the second wider.
static void pair(Canvas &c, qreal y, const QString &a, const char *ai, const Act &onA, const QString &b, const char *bi, const Act &onB, bool quietB, qreal more) {
    qreal share = (480 - 12 - 96) / (1 + more), wa = share + 48;
    button(c, a, 28, y, wa, 58, false, onA, ai); button(c, b, 28 + wa + 12, y, 480 - 12 - wa, 58, !quietB, onB, bi);
}

static void segments(Canvas &c, qreal x, qreal y, qreal w, const QStringList &options, int on, const std::function<void(int)> &set, const char *const *icons = 0) {
    c.fill(x, y, w, 60, Card, 18);
    qreal each = (w - 10) / options.size();
    for (int i = 0; i < options.size(); i++) {
        qreal at = x + 5 + each * i; Type t(600, 18); Ink ink = i == on ? OnAccent : Soft;
        if (i == on) c.fill(at, y + 5, each, 50, Accent, 13);
        if (icons) {
            qreal size = i ? 21 : 22, n = Canvas::width(options[i], t) + size + 10, l = mid(at, each, n);
            c.icon(icons[i], l, mid(y + 5, 50, size), size, ink); c.line(options[i], t, l + size + 10, y + 5, each, 50, ink);
        } else c.line(options[i], t, at, y + 5, each, 50, ink, Center);
        if (set) c.tap(at, y + 2, each, 56, [set, i]() { set(i); }, QRectF(at, y + 5, each, 50), 13);
    }
}

static void progress(Canvas &c, qreal x, qreal y, qreal w, qreal at, qreal h = 6) {
    c.fill(x, y, w, h, Track, h / 2);
    if (at > 0) c.fill(x, y, qMax(w * qMin<qreal>(at, 1), h), h, Accent, h / 2);
}
// The track is as wide as `w`; the finger may land a knob's width outside of it.
static void slider(Canvas &c, qreal x, qreal y, qreal w, qreal at, const Slide &slide, Ink ground = Paper) {
    at = qBound<qreal>(0, at, 1); progress(c, x, y + 24, w, at, 8);
    c.circle(x + w * at, y + 28, 15, ground); c.circle(x + w * at, y + 28, 11, Accent);
    if (slide) c.drag(x - 18, y, w + 36, 56, x, w, slide);
}
static void toggle(Canvas &c, qreal x, qreal y, bool on, const Act &act) {
    c.fill(x, y, 64, 38, on ? Accent : Track, 19); c.circle(on ? x + 45 : x + 19, y + 19, 14, on ? OnAccent : Soft); c.tap(x - 8, y - 9, 80, 56, act, QRectF(x, y, 64, 38), 19);
}

// The edge of what comes up from the bottom, and the paper under it.
static void sheet(Canvas &c, qreal top) { c.fill(-2, top, 540, HEIGHT - top + 40, Text, 28); c.fill(0, top + 2, 536, HEIGHT - top + 40, Paper, 26); }

// Returns where it is: a picture may be smaller than its place.
static QRectF coverAt(Canvas &c, const Book &b, const Covers &covers, qreal x, qreal y, qreal w, qreal h, bool low) {
    QImage im = covers ? covers(b, qRound(w), qRound(h)) : QImage(); qreal k = c.scale;
    if (!im.isNull()) {
        qreal iw = im.width() / k, ih = im.height() / k; x = mid(x, w, iw); y = low ? y + h - ih : mid(y, h, ih);
        c.picture(im, x, y, 6); c.frame(x, y, iw, ih, Track, 1, 6); return QRectF(x, y, iw, ih);
    }
    qreal s = w / 96;                          // no picture: its title and its author, as on a spine
    h = qMin(h, 144 * s); c.fill(x, y, w, h, Card, 6); c.frame(x, y, w, h, Track, 1, 6);
    qreal head = c.text(b.title, Type(800, 12.5 * s, -.4 * s, 1.2), x + 10 * s, y + 11 * s, w - 20 * s, Text, Left, false, 5);
    Type by(600, 11.5 * s); qreal room = h - 22 * s - head;
    int lines = qMin(3, int(room / (by.line * by.size)));
    if (lines > 0 && !b.author.isEmpty()) {
        Canvas *p = &c; const QString &who = b.author;
        qreal tall = Canvas::measure(c.look, [&, p](Canvas &m) { return m.text(who, by, 0, 0, w - 20 * s, Muted, Left, false, lines); });
        c.text(b.author, by, x + 10 * s, y + h - 11 * s - tall, w - 20 * s, Muted, Left, false, lines);
    }
    return QRectF(x, y, w, h);
}

void status(Canvas &c, const Status &s, const Act &summary, const Act &settings) {
    c.line(s.time, FIGURE, 28, 0, 200, 60, Muted);
    if (s.charging) c.icon("bolt", 352, 21, 19, Muted);
    battery(c, 377, 23, s.battery);
    if (summary) iconButton(c, "chart", 413, 2, summary);
    if (settings) iconButton(c, "settings", 467, 2, settings);
}

void header(Canvas &c, const QString &title, const Act &back, const Act &close) {
    if (back) iconButton(c, "back", 13, 12, back);
    c.line(title, HEAD, back ? 73 : 32, 0, close ? 467 - 36 : 523 - (back ? 73 : 32), 80, Text);
    if (close) iconButton(c, "close", 467, 12, close);
}

void pager(Canvas &c, int page, int pages, const std::function<void(int)> &go) {
    if (pages < 2) return;
    if (page > 1) c.before = [go, page]() { go(page - 1); };
    if (page < pages) c.after = [go, page]() { go(page + 1); };
    QString s = say::of(page, pages); qreal w = Canvas::width(s, FIGURE), x = mid(0, WIDTH, w);
    c.line(s, FIGURE, x, 662, w + 1, 56, Muted);
    if (page > 1) { c.icon("back", x - 50, 678, 24, Muted); c.tap(x - 106, 656, 106, 68, [go, page]() { go(page - 1); }, QRectF(x - 62, 666, 48, 48), 14); }
    if (page < pages) { c.icon("forward", x + w + 26, 678, 24, Muted); c.tap(x + w, 656, 106, 68, [go, page]() { go(page + 1); }, QRectF(x + w + 14, 666, 48, 48), 14); }
}

// --- the library -----------------------------------------------------------------------------------------------------

// A book that is touched: the frame goes around its cover, a little apart, so it is seen over any of them.
static QRectF around(const QRectF &cover) { return cover.adjusted(-7, -7, 7, 7); }

static QRectF card(Canvas &c, const Home &h) {
    const Book &b = *h.card;
    c.fill(28, 60, 480, 220, Card, 24); QRectF cover = coverAt(c, b, h.cover, 46, 78, 120, 184, false);
    qreal y = 82 + c.text(b.title, Type(800, 29, -.6, 1.15), 188, 82, 298, Text, Left, true, 3);
    if (!b.author.isEmpty() && y < 176) c.line(b.author, Type(400, 18), 188, y + 9, 298, 23.4, Muted);
    progress(c, 188, 219.9, 298, b.read);
    QString right = b.state == Finished ? say::states()[Finished] : b.minutes >= 0 ? say::left(b.minutes) : QString();
    qreal w = right.isEmpty() ? 0 : c.line(right, CAPTION, 188, 237.9, 298, 22.1, Soft, Right);
    c.line(b.pages ? say::of(qMax(b.page, 1), b.pages) : QString("%1 %").arg(qRound(b.read * 100)), CAPTION, 188, 237.9, 298 - w - 12, 22.1, Soft);
    return cover;
}

static QVector<QRectF> shelf(Canvas &c, const Home &h, qreal top, qreal pitch, int rows) {
    QVector<QRectF> covers;
    for (int i = 0; i < h.shelf.size() && i < rows * 4; i++) {
        const Book &b = h.shelf[i]; qreal x = 28 + 128 * (i % 4), y = top + pitch * (i / 4);
        covers << coverAt(c, b, h.cover, x, y, 96, 144, true);
        if (h.notice && i / 4 == rows - 1) continue;             // a notice covers this row's lines
        if (b.fresh) c.line(say::fresh(), Type(700, 16), x, y + 153, 96, 16, Text);
        else if (b.state == Finished) c.line(say::states()[Finished], Type(400, 16), x, y + 153, 110, 16, Muted);
        else progress(c, x, y + 153, 96, b.read);
    }
    return covers;
}

void home(Canvas &c, const Home &h) {
    status(c, h.status, h.summary, h.settings);
    if (!h.card && h.shelf.isEmpty()) return;
    qreal top, pitch; int rows; QRectF first;
    if (h.page == 1 && h.card) { first = card(c, h); top = 304; pitch = 184; rows = 2; } else { top = 68; pitch = 194; rows = 3; }
    QVector<QRectF> covers = shelf(c, h, top, pitch, rows);
    if (!h.notice) pager(c, h.page, h.pages, h.go);
    // What can be touched: a book opens; held, its state comes up.
    if (h.page == 1 && h.card) { Book b = *h.card; std::function<void(const Book &)> open = h.open, hold = h.hold; c.tap(28, 60, 480, 220, [open, b]() { open(b); }, around(first), 13); c.hold(28, 60, 480, 220, [hold, b]() { hold(b); }); }
    for (int i = 0; i < h.shelf.size() && i < rows * 4; i++) {
        Book b = h.shelf[i]; std::function<void(const Book &)> open = h.open, hold = h.hold; qreal x = 28 + 128 * (i % 4) - 14, y = top + pitch * (i / 4) - 6;
        c.tap(x, y, 124, 180, [open, b]() { open(b); }, around(covers[i]), 13); c.hold(x, y, 124, 180, [hold, b]() { hold(b); });
    }
}

qreal bookSheet(Canvas &c, const Book &b, const Covers &cover, const std::function<void(int)> &set, const Act &close) {
    Type t(800, 23, -.5, 1.15), by(400, 18);
    qreal title = Canvas::measure(c.look, [&](Canvas &m) { return m.text(b.title, t, 0, 0, 338, Text, Left, false, 2); });
    qreal text = title + (b.author.isEmpty() ? 0 : 5 + by.line * by.size), tall = qMax<qreal>(86.5, text), top = HEIGHT + 2 - (2 + 26 + tall + 24 + 60 + 28 + 2), y = top + 28;
    sheet(c, top); coverAt(c, b, cover, 28, y, 64, 96 < tall ? 96 : tall, false);
    qreal at = mid(y, tall, text); c.text(b.title, t, 110, at, 338, Text, Left, false, 2);
    if (!b.author.isEmpty()) c.line(b.author, by, 110, at + title + 5, 338, by.line * by.size, Muted);
    iconButton(c, "close", 466, top + 6, close);
    segments(c, 28, y + tall + 24, 480, say::states(), b.state, set);
    return top;
}

// --- over the page -----------------------------------------------------------------------------------------------------

void barTop(Canvas &c, const Bar &b) {
    c.fill(-2, -40, 540, 40 + 76, Text, 28); c.fill(0, -40, 536, 40 + 74, Paper, 26);
    iconButton(c, "back", 15, 9, b.back);
    qreal w = c.line(b.status.time, FIGURE, 73, 9, 120, 56, Muted); battery(c, std::floor(73 + w + 12 + .5), 30, b.status.battery);
    if (b.status.charging) c.icon("bolt", std::floor(73 + w + 48.5), 28, 19, Muted);
    iconButton(c, "search", 349, 9, b.search); iconButton(c, "list", 407, 9, b.index); iconButton(c, "type", 465, 9, b.type);
}

qreal barBottom(Canvas &c, const Bar &b) {
    qreal top = b.backTo ? 426.55 : 490.55, y = 514.55;
    if (b.backTo) top = y - 88;
    sheet(c, top);
    if (b.backTo) {
        c.fill(28, top + 18, 480, 56, Card, 28); c.icon("undo", 50, top + 35, 22, Text); c.line(say::backTo(b.backTo), BUTTON, 84, top + 18, 400, 56, Text);
        c.tap(28, top + 18, 480, 56, b.returnTo, 28);
    }
    c.line(b.chapter, Type(700, 19.5, -.3), 28, y, 480, 25.35, Text);
    slider(c, 28, y + 25.35, 480, b.at, b.move);
    qreal w = c.line(b.right, CAPTION, 28, y + 81.35, 480, 22.1, Soft, Right); c.line(b.left, CAPTION, 28, y + 81.35, 480 - w - 12, 22.1, Soft);
    c.fill(28, 636, 480, 2, Track); c.icon("sun", 28, 665, 26, Soft); slider(c, 72, 650, 436, b.light, b.brightness);
    return top;
}

void index(Canvas &c, const Index &x) {
    header(c, say::index(), Act(), x.close);
    int first = (x.page - 1) * Index::ROWS;
    for (int i = first; i < x.chapters.size() && i < first + Index::ROWS; i++) {
        const Chapter &h = x.chapters[i]; qreal y = 80 + 57 * (i - first); bool on = i == x.current;
        if (on) c.fill(14, y, 508, 57, Accent, 16);
        qreal left = 28 + 16 * qMin(h.depth, 3);
        if (!h.number.isEmpty()) { c.line(h.number, LABEL, left, y, 42, 57, on ? OnAccent : Muted); left += 48; }
        qreal w = h.minutes < 0 ? 0 : c.line(say::duration(h.minutes), CAPTION, 14, y, 494, 57, on ? OnAccent : Muted, Right);
        c.line(h.title, Type(on ? 700 : 500, 20), left, y, 508 - w - 14 - left, 57, on ? OnAccent : Text);
        std::function<void(int)> open = x.open; c.tap(14, y, 508, 57, [open, i]() { open(i); });
    }
    pager(c, x.page, (x.chapters.size() + Index::ROWS - 1) / Index::ROWS, x.go);
}

qreal letters(Canvas &c, const Letters &l) {
    const int rows = l.canWeigh ? 6 : 5; const qreal top = HEIGHT + 2 - (2 + 16 + 66 * rows + 18 + 2); qreal y = top + 18;
    sheet(c, top);
    std::function<void(int)> font = l.font;
    c.line(say::font(), LABEL, 28, y, 118, 66, Text);
    iconButton(c, "back", 146, y + 5, [font]() { font(-1); }); iconButton(c, "forward", 466, y + 5, [font]() { font(1); });
    Type sample(400, 25); sample.face = l.family; c.line(l.family.isEmpty() ? say::bookFont() : l.family, sample, 210, y, 248, 66, Text, Center); y += 66;
    c.line(say::size(), LABEL, 28, y, 118, 66, Text);
    qreal small = c.line("A", Type(700, 17), 160, y, 40, 66, Text), big = Canvas::width("A", Type(700, 26));
    c.line("A", Type(700, 26), 508 - big, y, 40, 66, Text); slider(c, 160 + small + 12, y + 5, 348 - small - big - 24, l.size, l.setSize); y += 66;
    if (l.canWeigh) {
        c.line(say::weight(), LABEL, 28, y, 118, 66, Text);
        c.icon("a-thin", 155.4, y + 20.5, 24, Text); c.icon("a-black", 487.25, y + 20.5, 24, Text); slider(c, 186.83, y + 5, 291.67, l.weight, l.setWeight); y += 66;
    }
    c.line(say::spacing(), LABEL, 28, y, 118, 66, Text); segments(c, 160, y + 3, 348, say::spacings(), l.spacing, l.setSpacing); y += 66;
    c.line(say::margins(), LABEL, 28, y, 118, 66, Text); segments(c, 160, y + 3, 348, say::marginSizes(), l.margins, l.setMargins); y += 66;
    c.line(say::justified(), LABEL, 28, y, 118, 66, Text); toggle(c, 444, y + 14, l.justified, l.justify);
    return top;
}

qreal ask(Canvas &c, const Ask &a) {
    struct { qreal operator()(Canvas &c, const Ask &a, qreal y) {
        y += c.text(a.question, TITLE, 28, y, 480, Text, Left, false, 2);
        if (!a.text.isEmpty()) y += 12 + c.text(a.text, BODY, 28, y + 12, 480, Soft) + 2;
        return y + 22;
    } } body;
    qreal tall = Canvas::measure(c.look, [&](Canvas &m) { return body(m, a, 0); }), top = HEIGHT + 2 - (28 + tall + 58 + 30);
    sheet(c, top); body(c, a, top + 28);
    if (a.no.isEmpty()) button(c, a.yes, 28, 638, 480, 58, true, a.onYes, a.icon); else pair(c, 638, a.no, "", a.onNo, a.yes, a.icon, a.onYes, false, a.text.isEmpty() ? 1.25 : 1.35);
    return top;
}

// --- words ---------------------------------------------------------------------------------------------------------------

static const Type SENSE(400, 20, 0, 1.42);
static const int SENSE_LINES = 11;            // what fits without covering the line being read

// Senses that fit together: a long definition is read in parts.
static QVector<QPair<int, int> > stretches(const QStringList &senses, int most) {
    QVector<QPair<int, int> > out; int from = 0, lines = 0;
    for (int i = 0; i < senses.size(); i++) {
        int n = qRound(Canvas::measure(LIGHT, [&](Canvas &m) { return m.text(senses[i], SENSE, 0, 0, senses.size() > 1 ? 456 : 480, Text); }) / (SENSE.line * SENSE.size));
        if (i > from && lines + n > most) { out << qMakePair(from, i); from = i; lines = 0; }
        lines += n;
    }
    out << qMakePair(from, senses.size()); return out;
}

qreal word(Canvas &c, const Word &w) {
    QVector<QPair<int, int> > parts = stretches(w.senses, w.room > 0 ? qBound(4, int((w.room - 198) / (SENSE.line * SENSE.size)), SENSE_LINES) : SENSE_LINES); int part = qBound(0, w.part, parts.size() - 1);
    struct { qreal operator()(Canvas &c, const Word &w, QPair<int, int> r, qreal y) {
        Type t(800, 31, -.6, 1.15); qreal n = c.line(w.word, t, 28, y, 480, 35.65, Text);
        if (!w.kind.isEmpty() && n < 380) c.at(w.kind, Type(400, 18), 28 + n + 12, baseline(t, y + 35.65 / 2), 480 - n - 12, Muted);
        y += 35.65 + 14;
        if (w.senses.isEmpty()) return y + c.text(w.missing, Type(400, 20), 28, y, 480, Soft);
        bool many = w.senses.size() > 1;
        for (int i = r.first; i < r.second; i++) {
            if (many) c.line(QString::number(i + 1), Type(600, 20), 28, y, i < 9 ? 24 : 30, SENSE.line * SENSE.size, Muted);
            y += c.text(w.senses[i], SENSE, many ? 52 : 28, y, many ? 456 : 480, Text, Left, false, SENSE_LINES) + (i < r.second - 1 ? 8 : 0);
        }
        return y;
    } } body;
    qreal tall = Canvas::measure(c.look, [&](Canvas &m) { return body(m, w, parts[part], 0); }), top = HEIGHT + 2 - (28 + tall + 24 + 58 + 30);
    sheet(c, top); body(c, w, parts[part], top + 28);
    if (parts.size() > 1) {                    // the rest of a long definition
        std::function<void(int)> go = w.go;
        if (part > 0) iconButton(c, "back", 410, top + 14, [go, part]() { go(part - 1); }, Muted, 24);
        if (part < parts.size() - 1) iconButton(c, "forward", 466, top + 14, [go, part]() { go(part + 1); }, Muted, 24);
    }
    pair(c, 638, say::search(), "search", w.search, w.kept ? say::remove() : say::keep(), w.kept ? "trash" : "highlighter", w.keep, w.kept, 1.25);
    return top;
}

qreal strip(Canvas &c, const Strip &s) {
    const qreal top = HEIGHT + 2 - 84, y = top + 14; qreal left = 24, right = 522;
    sheet(c, top);
    if (s.wide) {                              // one thing to do, all across
        button(c, s.button, 18, y, 434, 56, !s.quiet, s.press, s.buttonIcon); iconButton(c, "close", 466, y, s.close); return top;
    }
    if (s.next) {                              // from one result to the next
        iconButton(c, "close", 466, y, s.close); iconButton(c, "forward", 396, y, s.next); Type t(700, 19); qreal w = Canvas::width(s.count, t);
        c.line(s.count, t, 382 - w, y, w + 1, 56, Text); iconButton(c, "back", 382 - w - 14 - 56, y, s.prev); c.line(s.title, t, left, y, 382 - w - 14 - 56 - 14 - left, 56, Text); return top;
    }
    if (!s.button.isEmpty()) { qreal w = qMax(s.least, inside(s.button, s.buttonIcon) + 48); right -= w; button(c, s.button, right, y, w, 56, !s.quiet, s.press, s.buttonIcon); right -= 6; }
    if (s.close) { right -= 56; iconButton(c, "close", right, y, s.close); right -= 14; } else right -= 8;
    if (*s.icon) { c.icon(s.icon, left, mid(y, 56, s.iconSize), s.iconSize, Soft); left += s.iconSize + 14; }
    if (s.text.isEmpty()) c.line(s.title, Type(700, 19), left, y, right - left, 56, Text);
    else { c.line(s.title, Type(700, 19), left, y + 5.5, right - left, 23.75, Text); c.line(s.text, CAPTION, left, y + 29.25, right - left, 21.25, Muted); }
    return top;
}

qreal footnote(Canvas &c, const QString &mark, const QString &all, int part, const std::function<void(int)> &go) {
    const int MOST = 16; Type n(600, 20, 0, 1.42); qreal x = mark.isEmpty() ? 28 : 28 + Canvas::width(mark, n) + 16;
    int from = 0, length = Canvas::fitting(all, SENSE, 508 - x, MOST); for (int i = 0; i < part && from + length < all.size(); i++) { from += length; length = Canvas::fitting(all.mid(from).trimmed(), SENSE, 508 - x, MOST); }
    QString text = all.mid(from, length + 1).trimmed(); bool before = from > 0, after = from + length + 1 < all.size();
    qreal tall = Canvas::measure(c.look, [&](Canvas &m) { return m.text(text, SENSE, 0, 0, 508 - x, Text); }) + (before || after ? 34 : 0), top = HEIGHT + 2 - (26 + tall + 32);
    sheet(c, top); if (!mark.isEmpty()) c.line(mark, n, 28, top + 26, 100, n.line * n.size, Muted);
    c.text(text, SENSE, x, top + 26, 508 - x, Text);
    if (before) iconButton(c, "back", 410, HEIGHT - 64, [go, part]() { go(part - 1); }, Muted, 24);
    if (after) iconButton(c, "forward", 466, HEIGHT - 64, [go, part]() { go(part + 1); }, Muted, 24);
    return top;
}

QRectF figureRoom() { return QRectF(20, 76, 496, 570); }
void figure(Canvas &c, const QImage &image, const QString &caption, const Act &close) {
    iconButton(c, "close", 472, 8, close);
    QRectF r = figureRoom(); qreal w = image.width() / c.scale, h = image.height() / c.scale;
    c.picture(image, mid(r.x(), r.width(), w), mid(r.y(), r.height(), h));
    if (!caption.isEmpty()) c.text(caption, CAPTION, 28, 673.9, 480, Muted, Center, false, 2);
}

// --- letters to touch -------------------------------------------------------------------------------------------------------

static const qreal KEY = (512 - 19 * 5) / 20., STEP = KEY + 5;
struct Board {
    Canvas &c; qreal x, y; const Keys &k;
    Board(Canvas &c, qreal y, const Keys &k) : c(c), x(12), y(y), k(k) {}
    void put(int span, const QString &text, const char *icon, const Type &t, Ink ground, Ink ink, const Act &act) {
        qreal w = span * KEY + (span - 1) * 5;
        c.fill(x, y, w, 52, ground, 11);
        if (*icon) c.icon(icon, mid(x, w, 27), mid(y, 52, 27), 27, ink); else c.line(text, t, x, y, w, 52, ink, Center);
        c.tap(x - 2.5, y - 4, w + 5, 60, act, QRectF(x, y, w, 52), 11); x += span * STEP;
        if (x > 520) { x = 12; y += 60; }
    }
    void letters(const QString &row) {
        std::function<void(QString)> type = k.type;
        foreach (QChar q, row) { QString s = k.upper ? QString(q).toUpper() : QString(q); put(2, s, "", Type(500, 22), Card, Text, [type, s]() { type(s); }); }
    }
    void last(int a, const QString &other, int b, int d) {
        std::function<void(QString)> type = k.type; Type t(600, 17.5);
        put(a, other, "", t, Card, Soft, k.other); put(b, say::space(), "", t, Card, Soft, [type]() { type(" "); }); put(d, k.done, "", BUTTON, Accent, OnAccent, k.enter);
    }
};
static void field(Canvas &c, qreal y, qreal w, const char *icon, const QString &text, bool caret, qreal room) {
    c.fill(28, y, w, 60, Card, 18); c.icon(icon, 46, y + 18, 24, Muted);
    Type t(600, 21); QString s = text; bool cut = false;
    while (Canvas::width(s, t) > room && s.size() > 1) { s.remove(0, 1); cut = true; }          // what is being written stays in sight
    qreal n = c.line(cut ? QString(QChar(0x2026)) + s.mid(1) : s, t, 82, y, room + 12, 60, Text);
    if (text.endsWith(' ')) n += 5;
    if (caret) c.fill(82 + (n ? n + 2 : 0), y + 15.35, 2.5, 27, Text);
}

qreal searchBox(Canvas &c, const QString &text, const Keys &k, const Act &close) {
    const qreal top = 370; sheet(c, top); field(c, 394, 480, "search", text, true, 340); iconButton(c, "close", 444, 396, close);
    Board b(c, 472, k); bool n = k.set == Keys::Numbers;
    b.letters(n ? QString::fromUtf8("1234567890") : "qwertyuiop"); b.letters(n ? QString::fromUtf8("¿?¡!():;\"'") : QString::fromUtf8("asdfghjklñ")); b.letters(n ? QString::fromUtf8(".,-—«»/") : "zxcvbnm");
    b.put(6, "", "erase", BUTTON, Card, Text, k.erase); b.last(3, n ? "abc" : "123", 10, 7);
    return top;
}

void password(Canvas &c, const QString &network, const QString &text, const QString &problem, const Keys &k, const Act &back, bool user) {
    header(c, network, back); field(c, 98, 480, user ? "user" : "lock", text, true, 408);
    if (user && text.isEmpty()) c.line(say::user(), Type(400, 21), 90, 98, 400, 60, Muted);
    if (!problem.isEmpty()) c.line(problem, Type(400, 19), 32, 174, 472, 24.7, Soft);
    Board b(c, 410, k); bool more = k.set == Keys::PasswordMore;
    b.letters("1234567890"); b.letters(more ? QString::fromUtf8("@#$%&*+=_~") : "qwertyuiop"); b.letters(more ? QString::fromUtf8("¿?¡!()[]{}") : QString::fromUtf8("asdfghjklñ"));
    b.put(3, "", "caps", BUTTON, k.upper ? Accent : Card, k.upper ? OnAccent : Text, k.shift); b.letters(more ? QString::fromUtf8(".,:;-/\\") : "zxcvbnm"); b.put(3, "", "erase", BUTTON, Card, Text, k.erase);
    b.last(4, more ? "abc" : "#+=", 9, 7);
}

void results(Canvas &c, const Results &r) {
    field(c, 14, 437, "search", r.query, false, 370); c.tap(28, 14, 437, 60, r.edit, 18); iconButton(c, "close", 467, 16, r.close);
    std::function<void(bool)> scope = r.scope; segments(c, 28, 88, 480, QStringList() << say::soFar() << say::wholeBook(), r.all, [scope](int i) { scope(i == 1); });
    if (!r.none.isEmpty()) { c.line(r.none, Type(400, 19), 28, 178, 480, 24.7, Muted); return; }
    for (int i = 0; i < r.found.size() && i < Results::ROWS; i++) {
        const Found &f = r.found[i]; bool last = i == qMin(r.found.size(), int(Results::ROWS)) - 1; qreal y = 152 + 98 * i, at = y + (last && i == Results::ROWS - 1 ? 22.13 : 21.13);
        qreal left = f.number.isEmpty() ? 28 : 58; Type n(600, 20);
        if (!f.number.isEmpty()) { c.line(f.number, n, 28, at, 40, 26, Muted); left = qMax<qreal>(58, 28 + Canvas::width(f.number, n) + 10); }
        QString count = say::number(f.count); qreal w = Canvas::width(count, FIGURE);
        c.at(count, FIGURE, 508 - w, baseline(Type(700, 20), at + 13), w + 1, Muted);
        c.line(f.title, Type(700, 20), left, at, 508 - w - 10 - left, 26, Text);
        Type t(400, 17.5), b(700, 17.5); QVector<Span> s; s << Span(f.before, t, Soft) << Span(f.hit, b, Soft) << Span(f.after, t, Soft);
        c.line(s, left, at + 31, 508 - left, 22.75);
        if (!last) c.fill(28, y + 96, 480, 2, Card);
        std::function<void(int)> open = r.open; c.tap(14, y, 508, 98, [open, i]() { open(i); }, QRectF(14, y + 1, 508, 94), 16);
    }
    pager(c, r.page, r.pages, r.go);
}

// --- asleep --------------------------------------------------------------------------------------------------------------------

void rest(Canvas &c, const Rest &r) {
    qreal size = 54; while (size > 28 && Canvas::width(r.word, Type(800, size, -2 * size / 54)) > 424) size -= 2;
    Type w(800, size, -2 * size / 54, 1.15), m(400, 26, 0, 1.42), f(400, 18, 0, 1.45);
    qreal tall = Canvas::measure(c.look, [&](Canvas &k) { return k.text(r.meaning, m, 0, 0, 424, Soft, Left, false, 9); }), y = (HEIGHT - (w.line * size + 22 + tall)) / 2;
    c.line(r.word, w, 56, y, 424, w.line * size, Text); c.text(r.meaning, m, 56, y + w.line * size + 22, 424, Soft, Left, false, 9);
    c.line(r.book, f, 56, r.chapter.isEmpty() ? 645.9 : 619.8, 424, 26.1, Muted); c.line(r.chapter, f, 56, 645.9, 424, 26.1, Muted);
}
void restCover(Canvas &c, const Book &b, const Covers &cover, const QString &chapter) {
    QImage im = cover ? cover(b, 300, 460) : QImage(); qreal ih = im.isNull() ? 450 : im.height() / c.scale, y = (HEIGHT - (ih + 36 + 6 + 14 + 23.4)) / 2;
    coverAt(c, b, cover, 118, y, 300, ih, false); y += ih + 36; progress(c, 118, y, 300, b.read);
    Type t(400, 18); qreal w = b.minutes < 0 ? 0 : c.line(say::left(b.minutes), t, 118, y + 20, 300, 23.4, Soft, Right); c.line(chapter, t, 118, y + 20, 300 - w - 12, 23.4, Soft);
}

// --- settings --------------------------------------------------------------------------------------------------------------------

static void rowIcon(Canvas &c, const char *icon, qreal y) { c.icon(icon, 48, y + 20.5, 25, Soft); }
static void rowForward(Canvas &c, qreal y) { c.icon("forward", 470, y + 21.5, 23, Muted); }

void settings(Canvas &c, const Settings &s) {
    static const char *const ICONS[] = { "sun", "moon", "clock" };
    header(c, say::settings(), s.back); qreal y = 84; const int lines = s.canWarm ? s.autoWarm ? 2 : 3 : 1;
    c.fill(28, y, 480, 16 + 66 * lines, Card, 24); qreal row = y + 8;
    rowIcon(c, "sun", row); c.line(say::brightness(), LABEL, 87, row, 80, 66, Text); slider(c, 173, row + 5, 315, s.light, s.setLight, Card); row += 66;
    if (s.canWarm) { rowIcon(c, "warm", row); c.line(say::nightWarmth(), LABEL, 87, row, 320, 66, Text); toggle(c, 424, row + 14, s.autoWarm, s.toggleWarm); row += 66; }
    if (lines == 3) { c.line(say::warmth(), LABEL, 87, row, 80, 66, Text); slider(c, 173, row + 5, 315, s.warmth, s.setWarmth, Card); }
    y += 16 + 66 * lines + 16; segments(c, 28, y, 480, say::themes(), s.theme, s.setTheme, ICONS); y += 76;
    c.fill(28, y, 480, 148, Card, 24); row = y + 8;
    rowIcon(c, "wifi", row); qreal w = c.line(s.network, Type(400, 18), 160, row, 296, 66, Muted, Right); c.line(say::wifi(), LABEL, 87, row, 456 - w - 87 - 14, 66, Text); rowForward(c, row); c.tap(28, row - 8, 480, 74, s.wifi, QRectF(34, row + 2, 468, 62), 18); row += 66;
    rowIcon(c, "update", row); c.line(s.sync, Type(400, 18), 160, row, 328, 66, Muted, Right); c.line(say::atril(), LABEL, 87, row, 70, 66, Text); c.tap(28, row, 480, 74, s.syncNow, QRectF(34, row + 2, 468, 62), 18);
    y += 164; c.fill(28, y, 480, 82, Card, 24); rowIcon(c, "undo", y + 8); c.line(say::stock(), LABEL, 87, y + 8, 360, 66, Text); rowForward(c, y + 8); c.tap(28, y, 480, 82, s.stock, 24);
    c.line(s.about, CAPTION, 28, 675.9, 480, 22.1, Muted, Center);
}

static void networkRow(Canvas &c, const Network &n, qreal y, const std::function<void(const Network &)> &join) {
    static const char *const LEVEL[] = { "wifi-weak", "wifi-weak", "wifi-fair", "wifi-good", "wifi" };
    c.icon("wifi", 462, y + 20, 26, Track); c.icon(LEVEL[qBound(0, n.bars, 4)], 462, y + 20, 26, Soft);
    qreal right = 448; if (n.locked) { c.icon("lock", 428, y + 23, 20, Muted); right = 414; }
    QString note = n.connected && n.note.isEmpty() ? say::connected() : n.note;
    if (!note.isEmpty()) right -= c.line(note, Type(400, 18), 200, y, right - 200, 66, Soft, Right) + 14;
    c.line(n.name, LABEL, 48, y, right - 48, 66, Text); Network copy = n; c.tap(28, y, 480, 66, [join, copy]() { join(copy); }, QRectF(34, y + 2, 468, 62), 18);
}
void wifi(Canvas &c, const Wifi &w) {
    header(c, say::wifi(), w.back); toggle(c, 444, 21, w.on, w.toggle);
    if (!w.on) { c.line(say::wifiOff(), Type(400, 19), 28, 94, 480, 24.7, Muted); return; }
    qreal y = 84; QVector<Network> near;
    foreach (const Network &n, w.networks) if (n.connected) { c.fill(28, y, 480, 82, Card, 24); networkRow(c, n, y + 8, w.join); y += 98; } else near << n;
    if (near.isEmpty()) { if (!w.note.isEmpty()) c.line(w.note, Type(400, 19), 28, y + 10, 480, 24.7, Muted); return; }
    int rows = qMin(near.size(), int((HEIGHT - 28 - y - 16) / 66)); c.fill(28, y, 480, 16 + 66 * rows, Card, 24);
    for (int i = 0; i < rows; i++) networkRow(c, near[i], y + 8 + 66 * i, w.join);
}

// --- the summary -----------------------------------------------------------------------------------------------------

// Today and the last sitting; the week; the book being read. Always in the same places.
void summary(Canvas &c, const Summary &s) {
    const Type EYE(700, 17), HUGE_(800, 46, -2.2, 1.05), BIG(800, 31, -1, 1.15); header(c, say::summary(), s.back); qreal y = 80, h = s.lasted.isEmpty() ? 110 : 224;
    c.fill(28, y, 480, h, Card, 24); c.line(say::today(), EYE, 52, y + 18, 200, 24, Muted); c.line(s.today, HUGE_, 52, y + 42, s.pace ? 290 : 432, 50, Text);
    if (s.pace) {                              // how fast he reads, in the other corner
        const Type NUMBER(800, 31, -1, 1.05), UNIT(600, 18); const QString n = QString::number(s.pace); qreal unit = Canvas::width(say::wordsAMinute(), UNIT), w = Canvas::width(n, NUMBER), at = 484 - unit - 6 - w, base = baseline(NUMBER, y + 58);
        c.line(say::paceNow(), EYE, 344, y + 18, 140, 24, Muted, Right); c.at(n, NUMBER, at, base, w + 2, Text); c.at(say::wordsAMinute(), UNIT, at + w + 6, base, unit + 2, Soft);
        if (s.usual) c.line(say::usualPace(s.usual), CAPTION, 344, y + 74, 140, 22, Soft, Right);
    }
    if (!s.lasted.isEmpty()) {
        c.fill(52, y + 108, 432, 2, Track); coverAt(c, s.last, s.cover, 52, y + 123, 58, 87, false);
        qreal n = c.line(s.lasted, Type(800, 21, -.4), 128, y + 142, 356, 48, Text, Right), w = 356 - n - 14;
        c.line(say::lastSitting(), Type(700, 19, -.3), 128, y + 142, w, 25, Text); c.line(s.when, CAPTION, 128, y + 168, w, 22, Soft);
    }
    y += h + 16;
    // Day by day: today's in the accent, a line where nothing was read, nothing on the days to come.
    c.fill(28, y, 480, 168, Card, 24); c.line(say::thisWeek(), EYE, 52, y + 18, 200, 24, Muted);
    Type big = BIG; qreal w = Canvas::width(s.week, big); if (w > 190) { big.spacing *= 190 / w; big.size *= 190 / w; } c.line(s.week, big, 52, y + 44, 200, 38, Text);
    int most = 30 * 60; foreach (int v, s.days) most = qMax(most, v);
    for (int i = 0; i < 7; i++) {
        qreal x = 256 + 33.5 * i, tall = qMax<qreal>(4, 98 * s.days.value(i) / most); bool now = i == s.day;
        if (i <= s.day) c.fill(x, y + 120 - tall, 27, tall, now ? Accent : Track, qMin<qreal>(9, tall / 2));
        c.line(say::weekdays()[i], Type(now ? 800 : 600, 16), x - 3, y + 128, 33, 20.8, now ? Text : Muted, Center);
    }
    y += 184; qreal at = y + 18; if (!s.book && s.finished <= 0) return;
    c.fill(28, y, 480, (s.book ? 90 : 0) + (s.finished > 0 ? 40 : 0) + (s.book ? 18 : 24), Card, 24);
    if (s.book) {
        c.line(s.book->title, Type(800, 21, -.4), 52, at, 432, 27, Text); progress(c, 52, at + 37, 432, s.book->read);
        qreal left = s.book->minutes >= 0 ? c.line(say::left(s.book->minutes), CAPTION, 52, at + 52, 432, 22, Soft, Right) : 0;
        c.line(s.read.isEmpty() ? QString("%1 %").arg(qRound(s.book->read * 100)) : s.read, CAPTION, 52, at + 52, 418 - left, 22, Soft);
        if (s.open) c.tap(28, y, 480, 108, s.open, 24); at += 86;
    }
    if (s.finished > 0) c.line(say::finishedBooks(s.finished), CAPTION, 52, at, 432, 22, Muted);
}

void message(Canvas &c, const char *icon, const QString &title, const QString &text) {
    qreal tall = Canvas::measure(c.look, [&](Canvas &m) { return m.text(text, BODY, 0, 0, 396, Muted, Center, true); }), y = (HEIGHT - 30 - (52 + 22 + 28.75 + 10 + tall)) / 2;
    c.icon(icon, 242, y, 52, Muted); c.text(title, TITLE, 70, y + 74, 396, Text, Center); c.text(text, BODY, 70, y + 112.75, 396, Muted, Center, true);
}

}
