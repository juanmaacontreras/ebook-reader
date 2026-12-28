// What touching the page finds besides words: a note, a link, a picture, the end of the book.
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "store.h"

using namespace ui;
using nickel::N;

// A note is read without leaving the page. After any other link the way back stays at hand.
bool App::linkTouched(const void *mark) {
    if (!book || !N.markFile) return false;
    Words::Note note = Words::note(Words::fileOf(bookId), contents.files.value(N.fileIndex(book)), N.markFile(mark) + N.markPath(mark));
    if (!note.text.isEmpty()) { closeOver(); showNote(note, 0); return false; }
    Way from = here(); int c = N.tocIndex(book); if (c < 0) c = chapterOf(N.fileIndex(book), 0);
    QString title = c >= 0 && c < chapters.chapters.size() ? chapters.chapters[c].title : QString();
    following = true;                                      // Kobo would open its bar once there
    later(this, 700, [this, from, title]() {
        following = false; if (!book || (N.page(book) == from.page && N.fileIndex(book) == from.file)) return;
        way = from; turns = 0; closeOver();
        over->show(Panel::Screen(), [this, title](Canvas &c) {
            Strip s; s.icon = "undo"; s.title = title.isEmpty() ? say::page(way.page) : title; if (!title.isEmpty()) s.text = say::page(way.page); s.button = say::back(); s.quiet = true;
            s.press = [this]() { closeOver(); goBack(); }; return strip(c, s);
        });
        goesAlone();
    });
    return true;
}

// A page of the web: there is no browser here, so its address is read, like a note.
void App::webTouched(const QString &address) { Words::Note n; n.text = address.section("://", -1); closeOver(); showNote(n, 0); }

void App::showNote(const Words::Note &note, int part) { over->show(Panel::Screen(), [this, note, part](Canvas &c) { return footnote(c, note.mark, note.text, part, [this, note](int p) { showNote(note, p); }); }); }

// --- a picture at full screen ----------------------------------------------------------------------------------------------

bool App::pictureHeld(const QPoint &at) {
    if (!book || !nickel::picture(at, &picture, &caption)) return false;
    if (picture.width() < 40 || picture.height() < 40) return false;       // an ornament between paragraphs
    zoom = 1; middle = QPointF(.5, .5); closeOver(); drawPicture();
    base->stretch = [this](qreal times, QPointF by, bool done) {
        static qreal zoomWas; static QPointF middleWas; static bool going = false;
        if (!going) { going = true; zoomWas = zoom; middleWas = middle; }
        QRectF r = figureRoom(); qreal fit = qMin(r.width() / picture.width(), r.height() / picture.height());
        zoom = qBound<qreal>(1, zoomWas * times, 6); middle = middleWas - QPointF(by.x() / (picture.width() * fit * zoom), by.y() / (picture.height() * fit * zoom));
        if (done) going = false;
        drawPicture(!done);
    };
    return true;
}

void App::drawPicture(bool fast) {
    QRectF r = figureRoom(); QSizeF room = r.size() * 2; qreal k = qMin(room.width() / picture.width(), room.height() / picture.height()) * zoom;       // panel pixels
    QSizeF seen(qMin<qreal>(room.width() / k, picture.width()), qMin<qreal>(room.height() / k, picture.height()));                 // the part of the picture that fits
    middle = QPointF(qBound(seen.width() / 2, middle.x() * picture.width(), picture.width() - seen.width() / 2) / picture.width(), qBound(seen.height() / 2, middle.y() * picture.height(), picture.height() - seen.height() / 2) / picture.height());
    QRect part = QRectF(QPointF(middle.x() * picture.width() - seen.width() / 2, middle.y() * picture.height() - seen.height() / 2), seen).toAlignedRect() & picture.rect();
    QImage shown = picture.copy(part).scaled((seen * k).toSize(), Qt::KeepAspectRatio, fast ? Qt::FastTransformation : Qt::SmoothTransformation);
    if (shown.hasAlphaChannel()) { QImage on(shown.size(), QImage::Format_RGB32); on.fill(Qt::white); QPainter(&on).drawImage(0, 0, shown); shown = on; }
    shown = shown.convertToFormat(QImage::Format_RGB32); if (Panel::look.dark) shown.invertPixels();
    if (!fast) shown = library::toPanel(shown);
    base->show([this, shown](Canvas &c) { figure(c, shown, zoom > 1 ? QString() : caption, [this]() { picture = QImage(); base->putAway(); }); });
}

// --- the end ---------------------------------------------------------------------------------------------------------------

static const int NEAR_END = 97;                            // of a hundred: what is left from here on is mostly notes and credits

// Whether it is finished is asked once when there are no more pages, and once if it is closed near its end before that.
void App::ended(bool closing) {
    if (!book || (closing && 100 * N.page(book) < NEAR_END * N.pages(book))) return;
    QString id = bookId, mark = closing ? id + " closed" : id; QStringList asked = store::get("askedEnd").toStringList();
    if (library::finished(id) || asked.contains(id) || asked.contains(mark)) return;
    store::set("askedEnd", (QStringList() << mark) + asked.mid(0, 49)); closeOver();
    Ask a; a.question = say::finished(); a.no = say::notYet(); a.yes = say::yesFinished(); a.icon = "check";
    if (!closing) {
        a.onNo = [this]() { closeOver(); }; a.onYes = [this, id]() { closeOver(); closeBook(); later(this, 600, [this, id]() { chose(id, Finished); showShelf(false); }); };
        over->show(Panel::Screen(), [a](Canvas &c) { return ask(c, a); }); return;
    }
    a.onNo = [this]() { drawShelf(); }; a.onYes = [this, id]() { chose(id, Finished); readBooks(); drawShelf(); };
    later(this, 900, [this, a]() {                         // over the shelf, once it is there
        if (!ours || where != SHELF || rest != Awake || base->outside) return;
        closeOver(); base->outside = a.onNo; base->show([this](Canvas &c) { ui::home(c, home); }, [a](Canvas &c) { return ask(c, a); });
    });
}
