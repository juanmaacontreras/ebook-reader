#include "app.h"
#include <QApplication>
#include <QBackingStore>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QStackedWidget>
#include <QTimer>
#include <QTimerEvent>
#include <QTouchEvent>
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "lastpage.h"
#include "store.h"

using namespace ui;
using nickel::N;

App *App::it = 0;

void later(QObject *owner, int ms, const Act &act) {
    QTimer *t = new QTimer(owner); t->setSingleShot(true);
    QObject::connect(t, &QTimer::timeout, [t, act]() { t->deleteLater(); act(); }); t->start(ms);
}

App::App(QWidget *window) : QObject(window), base(new Panel(window)), over(new Panel(window)), top(new Panel(window)), lid(new Panel(window)), book(0), where(SHELF), keyed(false), searched(false), syncing(false), syncFailed(false), turns(0), letters(0), hit(0), resultsPage(1), allBook(false), rest(Awake), zoom(1), lamp(0), ours(false), barOpen(false), following(false), refreshing(false), taking(false), stale(false), swallow(false), minute(0), lines(0), talking(false), again(false), behind(false), tries(0), ready(false), touched(false), moved(false), away(false), atFile(0), atPage(0), trip(0), keeping(false), keepMore(false), keptHere(false), marksDue(false), naming(false), rounds(0) {
    it = this; if (!loadFonts()) nickel::log("the letters didn't load");
    Panel::page = [this]() { return pageImage(); };
    home.cover = library::cover; home.go = [this](int p) { home.page = p; drawShelf(); };
    home.open = [this](const Book &b) { open(b); }; home.hold = [this](const Book &b) { bookOptions(b); };
    if (N.lightNew && N.light && N.minLight && N.maxLight && N.setLight) { lamp = ::operator new(256); memset(lamp, 0, 256); N.lightNew(lamp, this); }
    static const char *const NEWS[] = { "volumeChanged(Volume)", "volumeRemoved(Volume)", "volumeAddedOrRemoved()", "volumeDownloadStatusChanged()" };
    if (N.volumes) for (int i = 0; i < 4; i++) nickel::listen(N.volumes(), NEWS[i], [this](void **) { libraryChanged(); });
    home.summary = [this]() { showSummary(); }; home.settings = [this]() { showSettings(); }; applyTheme(); listenToKobo(); listenAlone(); later(this, 4000, [this]() { talk(); });       // the Wi-Fi may have come before this
    qApp->installEventFilter(this); attach();
}

void App::attach() {
    foreach (QStackedWidget *s, parent()->findChildren<QStackedWidget *>()) if (s->parentWidget() && s->parentWidget()->parentWidget() == parent()) {
        connect(s, &QStackedWidget::currentChanged, this, [this](int) {
            if (rest != Awake && rest != Lent && nickel::view() != restView) wakes();      // in the same drawing as the page: one refresh, not two
            later(this, 0, [this]() { viewChanged(); });
        });
        viewChanged(); return;
    }
    later(this, 200, [this]() { attach(); });
}

// Under a whole screen of ours Nickel goes on drawing its own, and the e-ink blinks for what nobody sees: there it stops.
void App::under(bool draws) {
    foreach (QObject *o, parent()->children()) if (o->isWidgetType() && (nickel::is(o, "StatusBarView") || o->findChild<QStackedWidget *>())) static_cast<QWidget *>(o)->setUpdatesEnabled(draws);
}

// Nickel paints its window on an image: while nothing of ours is over the page, the page is there, ready to take.
QImage App::pageImage() {
    if (base->isVisible()) return base->shot();
    if (!page.isNull() || !book || nickel::reading() != book) return page;       // one being closed has no page any more
    QWidget *w = book->window(); QPaintDevice *d = w->backingStore() ? w->backingStore()->paintDevice() : 0;
    if (!over->isVisible() && !top->isVisible() && !base->isVisible() && d && d->devType() == QInternal::Image) page = static_cast<QImage *>(d)->convertToFormat(QImage::Format_RGB32);
    else { taking = true; page = QImage(w->size(), QImage::Format_RGB32); page.fill(Panel::look(Paper)); book->render(&page, book->mapTo(w, QPoint())); taking = false; }
    return page;
}

void App::viewChanged() {
    QWidget *v = nickel::view(), *r = nickel::reading();
    nickel::log("view: %s", v ? v->metaObject()->className() : "none");
    if (!v || rest == Lent) return;
    if (rest != Awake) return;
    if (N.firstTime && N.firstTimeOver && !N.firstTimeOver(N.firstTime())) { base->putAway(); ours = false; return; }        // a Kobo just out of its box, or reset: its first steps are Kobo's
    if (r && r != book) enterBook(r);
    else if (!r) { bool was = book; if (book) leaveBook(); if (!ours || (was && where == PAGE)) showShelf(true); }
}

Status App::status() const {
    Status s; s.time = QTime::currentTime().toString("H:mm");
    foreach (const QString &n, QDir("/sys/class/power_supply").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile c("/sys/class/power_supply/" + n + "/capacity"), t("/sys/class/power_supply/" + n + "/status");
        if (!c.open(QIODevice::ReadOnly)) continue;
        s.battery = c.readAll().trimmed().toInt(); if (t.open(QIODevice::ReadOnly)) s.charging = t.readAll().trimmed() == "Charging"; break;
    }
    return s;
}

void App::readBooks() { books = library::books(); if (!books.isEmpty() && books[0].state == Reading) fill(&books[0]); }
void App::fill(Book *b, QString *chapter) const {
    library::Contents c = library::contents(b->id); if (c.total > 0) b->minutes = minutes((1 - b->read) * c.total, c.language);
    if (!chapter) return;
    QString at = library::placeOf(b->id).section('#', 0, 0);
    int file = -1; for (int i = 0; i < c.files.size() && !at.isEmpty(); i++) if (c.files[i] == at || c.files[i].endsWith('!' + at.section('/', -1)) || c.files[i].endsWith('/' + at.section('/', -1))) file = i;
    foreach (const library::Entry &e, c.entries) { int f = c.files.indexOf(e.place.section('#', 0, 0)); if (f >= 0 && f <= file) *chapter = e.title; }
}

// --- the library -----------------------------------------------------------------------------------------------------------

void App::showShelf(bool flash) {
    ours = true; where = SHELF; applyTheme(); readBooks(); home.card = 0; home.shelf.clear(); home.page = 1;
    if (!minute) minute = startTimer(1000 * (60 - QTime::currentTime().second()) + 200);
    drawShelf(flash); offerVersion();
}

// The card is the last book opened that isn't finished; the shelf, all the rest.
QVector<Book> App::shelved() {
    QVector<Book> rest = books; home.card = 0;
    if (!rest.isEmpty() && rest[0].state == Reading) { card = rest[0]; rest.remove(0); home.card = &card; }
    return rest;
}

void App::drawShelf(bool flash) {
    base->outside = Act(); QVector<Book> rest = shelved();
    int first = home.card ? Home::FIRST : Home::NEXT, n = rest.size();
    home.pages = 1 + qMax(0, n - first + Home::NEXT - 1) / Home::NEXT; home.page = qBound(1, home.page, home.pages);
    home.notice = over->isVisible(); home.shelf = home.page == 1 ? rest.mid(0, first) : rest.mid(first + (home.page - 2) * Home::NEXT, Home::NEXT);
    home.status = status();
    base->show([this](Canvas &c) {
        if (books.isEmpty()) { ui::status(c, home.status, home.summary, home.settings); message(c, "book", say::emptyTitle(), say::emptyText()); } else ui::home(c, home);
    });
    if (flash) base->redraw(true);
}

void App::open(const Book &b) {
    opening.start(); early.clear(); QImage page = goesOn(b.id) || library::finished(b.id) ? QImage() : lastpage::of(b.id, library::placeOf(b.id));
    // Kobo takes a while to load a book. If it goes on where it was left here, its page is already known: it is there at once, to be read.
    if (!page.isNull() && page.size() == base->window()->size()) {
        closeOver(); where = PAGE; base->outside = Act(); base->show([page](Canvas &c) { c.picture(page, 0, 0); }); base->redraw(true);
        later(this, 15000, [this]() { if (ours && where == PAGE && !book) showShelf(true); });
    }
    if (nickel::open(b.id)) return;
    nickel::log("couldn't open the book"); if (where == PAGE) showShelf(false);
}

void App::bookOptions(const Book &b) {
    held = b; Act away = [this]() { drawShelf(); };
    base->outside = away;
    base->show([this](Canvas &c) { ui::home(c, home); }, [this, away](Canvas &c) { return bookSheet(c, held, home.cover, [this](int s) { setState(held, s); }, away); });
}

void App::setState(const Book &b, int state) {
    QString id = b.id; Act away = [this]() { drawShelf(); }, set = [this, id, state]() {
        chose(id, state); readBooks(); drawShelf();
    };
    if (state == b.state) { away(); return; }
    if (state != ToRead || b.read <= 0) { set(); return; }
    base->outside = away;                                  // its place goes back to the beginning everywhere: it asks first
    base->show([this](Canvas &c) { ui::home(c, home); }, [away, set](Canvas &c) {
        Ask a; a.question = say::startOver(); a.text = say::startOverText(); a.no = say::cancel(); a.yes = say::startOverYes(); a.onNo = away; a.onYes = set; return ask(c, a);
    });
}

// Something changed in Kobo's library: a new book, one that finished downloading, a state set in Atril.
void App::libraryChanged() {
    if (refreshing) return;
    refreshing = true; later(this, 400, [this]() { refreshing = false; if (!ours || (where != SHELF && where != SUMMARY)) return; library::forgetCovers(); readBooks(); if (where == SUMMARY) drawSummary(); else if (!base->outside) drawShelf(); });
}

// --- the light ---------------------------------------------------------------------------------------------------------------

double App::light() const { int a = lamp ? N.minLight(lamp) : 0, b = lamp ? N.maxLight(lamp) : 1; return lamp && b > a ? qBound(0., double(N.light(lamp) - a) / (b - a), 1.) : 0; }
void App::setLight(qreal at, bool done) {
    if (!lamp) return;
    int a = N.minLight(lamp), b = N.maxLight(lamp), v = a + qRound(at * (b - a)); N.setLight(lamp, v, 0);
    if (done && N.saveLight) { nickel::Options o(N.powerPrefs); if (o.at()) N.saveLight(o.at(), v); }
}

// --- events ------------------------------------------------------------------------------------------------------------------

bool App::eventFilter(QObject *o, QEvent *e) {
    // While something of ours is over the page, a finger on the page only puts it away. Qt makes the finger into a gesture
    // before asking here, so the gesture is stopped too, until that finger leaves.
    bool sheet = over->isVisible();
    switch (e->type()) {
    case QEvent::Hide: if (o == base) under(true); if (o == asking) { asking = 0; later(this, 0, [this]() { if (!asking) closeOver(); }); } break;     // Kobo took its question back
    case QEvent::Show: if (o == base) under(rest != Awake); if (o->isWidgetType() && o->parent() == parent() && o != base && o != over && o != top && o != lid) asks(static_cast<QWidget *>(o)); break;
    case QEvent::TouchBegin: case QEvent::MouseButtonPress: case QEvent::TouchUpdate: case QEvent::TouchEnd: case QEvent::MouseMove: case QEvent::MouseButtonRelease: {
        bool begins = e->type() == QEvent::TouchBegin || e->type() == QEvent::MouseButtonPress;
        if (o == base && ours && where == PAGE) {          // he already reads, and turns the page: Kobo gets that finger once it can take it (`reveal`)
            QTouchEvent *t = static_cast<QTouchEvent *>(e); e->accept(); if ((e->type() != QEvent::TouchBegin && e->type() != QEvent::TouchEnd) || t->touchPoints().isEmpty()) return true;
            QPointF at = t->touchPoints().first().screenPos(); if (begins) finger = at; else if (!finger.isNull()) { early << qMakePair(finger, at); finger = QPointF(); }
            return true;
        }
        if (begins && (!sheet || over->lets)) swallow = false;
        if (!sheet && !swallow) break;
        QWidget *w = qobject_cast<QWidget *>(o); if (!w || w == over || w == top || w == lid) break;
        if (nickel::is(w, "SelectionHandle")) { if (begins) later(this, 0, [this]() { closeOver(); }); break; }      // a word grows into a phrase
        if (over->lets) { if (begins) later(this, 0, [this]() { if (over->lets) closeOver(); }); break; }       // unless what was touched already put something else there
        if (begins && !swallow) { swallow = true; later(this, 0, [this]() { if (over->outside) { Act f = over->outside; f(); } else closeOver(); }); }
        e->accept(); return true;
    }
    case QEvent::Gesture: case QEvent::GestureOverride: if ((sheet && !over->lets) || swallow) return true; break;
    case QEvent::Paint: {                                  // the page changed under a sheet: so do the lines its edge cuts
        if (!sheet || taking || stale || !book || !o->isWidgetType() || !book->isAncestorOf(static_cast<QWidget *>(o))) break;
        stale = true; later(this, 250, [this]() { stale = false; page = QImage(); if (over->isVisible()) { over->redraw(); if (top->isVisible()) top->redraw(); } });
        break;
    }
    default: break;
    }
    return QObject::eventFilter(o, e);
}

void App::timerEvent(QTimerEvent *e) {
    if (e->timerId() != minute) return;
    killTimer(minute); minute = 0; if (rest != Awake || (!(ours && where == SHELF) && !barOpen)) return;       // nobody sees the clock: no more waking up
    minute = startTimer(1000 * (60 - QTime::currentTime().second()) + 200);
    if (ours) { home.status = status(); base->redraw(); } else { bar.status = status(); top->redraw(); }
}
