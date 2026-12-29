// What comes by itself: sleep and what shows meanwhile, the cable, the battery, and the questions that Kobo's program asks.
#include <QApplication>
#include <QLabel>
#include <QRegularExpression>
#include <QStackedWidget>
#include <algorithm>
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "store.h"

using namespace ui;
using nickel::N;

void App::listenAlone() {
    QObject *h = N.hardware ? N.hardware() : 0, *p = N.plug ? N.plug() : 0;
    nickel::listen(h, "battery_level(int)", [this](void **a) { int level = a ? *static_cast<int *>(a[1]) : status().battery; later(this, 0, [this, level]() { batteryIs(level); }); });
    nickel::listen(h, "usb_ac_plugged()", [this](void **) { later(this, 1500, [this]() { plugged(false); }); });
    static const char *const GONE[] = { "usb_ac_unplugged()", "usb_unplugged()" };
    for (int i = 0; i < 2; i++) nickel::listen(h, GONE[i], [this](void **) { later(this, 0, [this]() { noticeOver("cable"); if (ours && where == SHELF && rest == Awake) drawShelf(); }); });
    nickel::listen(p, "aboutToConnect()", [this](void **) { rests(Lent); });
    nickel::listen(p, "aboutToUnplug()", [this](void **) { if (rest == Lent) lid->show([](Canvas &c) { message(c, "book", say::looking(), say::lookingText()); }); });
    nickel::listen(p, "doneProcessing()", [this](void **) { later(this, 0, [this]() { if (rest != Lent) return; library::forgetCovers(); ours = false; wakes(); viewChanged(); }); });
}

// --- asleep, off, out of battery, lent to the PC -----------------------------------------------------------------------------

struct Marked { QString text, book, title, file, chapter; };
static bool isWord(const QString &s) { if (s.isEmpty() || s.size() > 24) return false; foreach (QChar c, s) if (!c.isLetter() && c != '-') return false; return true; }
static bool byHash(const Marked &a, const Marked &b) { return qHash(a.book + a.text) < qHash(b.book + b.text); }

// The next of the words that he kept, in an order that looks like chance and shows them all before starting again.
static bool nextWord(ui::Rest *r) {
    QVector<Marked> l; QVariantMap known = store::get("words").toMap();
    library::ask("SELECT b.Text, b.VolumeID, v.Title, b.ContentID FROM Bookmark b JOIN content v ON v.ContentID = b.VolumeID AND v.ContentType = '6' WHERE b.Type = 'highlight' AND b.Text IS NOT NULL AND " + library::SEEN, QVariantList(), [&l](QSqlQuery &q) {
        static const QRegularExpression EDGES("^\\W+|\\W+$", QRegularExpression::UseUnicodePropertiesOption);
        Marked m; m.text = q.value(0).toString().remove(EDGES); m.book = q.value(1).toString(); m.title = library::titleOf(m.book, q.value(2).toString()); m.file = q.value(3).toString(); if (isWord(m.text)) l << m;
    });
    // And the ones kept on other devices (atril.cc).
    foreach (const QVariant &v, store::get("wordsElsewhere").toList()) {
        QVariantMap w = v.toMap(); Marked m; m.text = w["text"].toString(); m.book = w["book"].toString(); m.title = w["title"].toString(); m.chapter = w["chapter"].toString(); bool have = !isWord(m.text);
        foreach (const Marked &o, l) if (o.book == m.book && !o.text.compare(m.text, Qt::CaseInsensitive)) have = true;
        if (!have) l << m;
    }
    if (l.isEmpty()) return false;
    std::sort(l.begin(), l.end(), byHash); uint last = store::get("lastWord").toUInt(); int at = 0; while (at < l.size() && qHash(l[at].book + l[at].text) <= last) at++;
    for (int tries = 0; tries < qMin(6, l.size()); tries++) {
        const Marked &m = l[(at + tries) % l.size()]; QVariantMap k = known.value(m.book + '|' + m.text).toMap();
        if (k.isEmpty()) {                                 // kept before us, or on another device: what it means, once
            nickel::Dictionary its(m.book); if (!its.ok) continue;
            Meaning found = App::look(m.text); library::Contents c = library::contents(m.book); QString chapter = m.chapter; int file = m.file.isEmpty() ? -1 : c.files.indexOf(m.file);
            foreach (const library::Entry &e, c.entries) { int f = c.files.indexOf(e.place.section('#', 0, 0)); if (f >= 0 && f <= file) chapter = e.title; }
            k["word"] = found.empty() ? m.text : found.word; k["meaning"] = found.senses.value(0); k["chapter"] = chapter; known[m.book + '|' + m.text] = k; store::set("words", known);
        }
        if (k["meaning"].toString().isEmpty()) continue;
        r->word = k["word"].toString(); r->meaning = k["meaning"].toString(); r->book = m.title; r->chapter = k["chapter"].toString(); store::set("lastWord", qHash(m.book + m.text)); return true;
    }
    return false;
}

void App::rests(Rest why) {
    if (minute) { killTimer(minute); minute = 0; }
    under(true); if (book) keepPace(); if (why == Lent) keepPlace(); arriving = Act(); applyTheme(); restView = nickel::view(); rest = why;
    if (why == Lent && book) leaveBook();
    if (why == Asleep && !nextWord(&kept)) {
        kept = ui::Rest(); QVector<Book> all = library::books(); last = Book(); lastChapter.clear();
        if (!all.isEmpty()) { last = all[0]; fill(&last, &lastChapter); }
    }
    lid->show([this, why](Canvas &c) {
        if (why == Off) message(c, "power", say::offTitle(), say::offText());
        else if (why == Empty) message(c, "battery-charging", say::emptyBattery(), say::emptyBatteryText());
        else if (why == Lent) message(c, "usb", say::onPc(), say::onPcText());
        else if (!kept.word.isEmpty()) ui::rest(c, kept);
        else if (!last.id.isEmpty()) restCover(c, last, library::cover, lastChapter);
        else message(c, "book", say::emptyTitle(), say::emptyText());
    });
    lid->redraw(true); if (why == Asleep) sendNow();
}

void App::wakes() {
    rest = Awake; restView = 0; under(!base->isVisible()); lid->putAway(); applyTheme(); touched = false; if (book && ready) { timePage(); goOn(); } later(this, 1200, [this]() { if (marksDue) showMarks(); talk(pending()); });
    if (ours && where == SHELF) showShelf(false); else if (ours && where == SUMMARY) drawSummary(); else if (ours) base->redraw();        // it may be another day, or night
    noticeWaiting();
}

// --- one line at the bottom ------------------------------------------------------------------------------------------------------

// One at a time, over the page or the shelf; touching anything else puts it away. A question goes first.
void App::notice(const Strip &s, const char *what) {
    if (rest != Awake || asking) { waiting = s; waits = what; return; }
    if (choice) choiceOver(); else closeOver(); note = s; noted = what; if (!note.close && note.button.isEmpty()) note.close = [this]() { closeOver(); };
    over->show(Panel::Screen(), [this](Canvas &c) { return strip(c, note); }); over->outside = [this]() { closeOver(); };
    if (note.goes) goesAlone();
    if (ours && where == SHELF && !base->outside) drawShelf();        // the shelf makes room for it
}

// What only tells doesn't wait to be answered: it goes in a while, or when the page is touched, which does what it always does.
void App::goesAlone() { over->lets = true; int its = ++lines; later(this, 8000, [this, its]() { if (its == lines && over->lets) closeOver(); }); }
void App::noticeWaiting() { if (waits.isEmpty()) return; Strip s = waiting; QByteArray what = waits.toLatin1(); waits.clear(); notice(s, what); }
void App::noticeOver(const char *what) { if (waits == what) waits.clear(); if (noted == what && over->isVisible()) closeOver(); }

void App::batteryIs(int level) {
    bool charging = status().charging, told = store::get("batteryTold").toBool();
    if (charging || level > 15) { if (told) store::set("batteryTold", false); if (charging) noticeOver("battery"); return; }
    if (level > 10 || told) return;
    store::set("batteryTold", true); Strip s; s.icon = "battery-low"; s.iconSize = 29; s.title = say::batteryLow(level); notice(s, "battery");
}

void App::plugged(bool toPc) {
    Strip s; s.icon = "usb"; ui::Status now = status(); int left = N.timeToFull && nickel::is(N.hardware(), "MTK") ? N.timeToFull(N.hardware()) / 60 : 0;
    s.title = now.battery >= 100 ? say::charged() : say::charging(); if (left > 0 && now.battery < 100) s.text = say::fullIn(left);
    if (toPc) { s.button = say::copyFiles(); s.quiet = true; s.press = [this]() { closeOver(); if (N.plug && N.connectToPc) N.connectToPc(N.plug()); }; }
    if (ours && where == SHELF && rest == Awake) drawShelf();
    notice(s, "cable");
}

// --- what Kobo's program asks ------------------------------------------------------------------------------------------------------

void App::sheet(const Panel::Sheet &s, const Act &outside) { closeOver(); noted.clear(); over->show(Panel::Screen(), s); over->outside = outside; }

static QString plain(QWidget *label) {
    QLabel *l = qobject_cast<QLabel *>(label); if (!l || l->isHidden()) return QString();
    QString s = l->text(); s.replace(QRegularExpression("<br ?/?>|\\s+", QRegularExpression::CaseInsensitiveOption), " ").remove(QRegularExpression("<[^>]*>")).replace("&nbsp;", " ").replace("&amp;", "&"); return s.trimmed();
}

// A window of Kobo's is about to show. Its questions are asked by ours, in its own words, and the answer goes to its buttons,
// only to one that it shows. What it just tells (`told`: tips about its own screens, a sync that failed) isn't shown: ours says
// it in its place. Except why a book that was just touched doesn't open. Any other, even with a single button, is his to
// answer: one of them deletes what is on the Kobo ("Critical Error").
void App::asks(QWidget *d) {
    if (d->findChild<QStackedWidget *>()) return;            // where its views live
    if (!nickel::is(d, "ConfirmationDialog")) { nickel::log("Kobo's window: %s %s", d->metaObject()->className(), qPrintable(d->objectName())); return; }
    d->setFixedSize(0, 0); QPointer<QWidget> dialog(d);        // it is there and it waits for its answer, but takes no room
    later(this, 0, [this, dialog]() {
        if (!dialog || !dialog->isVisible() || !N.yesOf || !N.noOf || dialog == resume) return;
        if (rest == Awake && book && nickel::reading() != book) { later(this, 200, [this, dialog]() { if (dialog) asks(dialog); }); return; }       // a book is being closed: once the shelf is there
        Ask a; a.yes = plain(N.yesOf(dialog)); a.no = plain(N.noOf(dialog)); QStringList texts;
        foreach (QLabel *l, dialog->findChildren<QLabel *>()) { QString t = plain(l); if (l->isVisibleTo(dialog) && !t.isEmpty() && l != N.yesOf(dialog) && l != N.noOf(dialog)) texts << t; }
        a.question = texts.value(0); a.text = QStringList(texts.mid(1)).join(" "); bool single = a.yes.isEmpty() || a.no.isEmpty(), yes = !a.yes.isEmpty(), only = dialog == told;       // yes: which one a single button is
        nickel::log("Kobo %s: %s | %s | %s | %s", only ? "says" : "asks", qPrintable(a.question), qPrintable(a.text), qPrintable(a.no), qPrintable(a.yes));
        if (single && only && !(opening.isValid() && opening.elapsed() < 10000)) { answer(dialog, yes); return; }
        if (single) { a.yes = yes ? a.yes : a.no.isEmpty() ? "OK" : a.no; a.no.clear(); } else yes = true;
        if (ours && where == PAGE && !book) showShelf(false);       // the book that was touched doesn't open
        Act over = [this]() { asking = 0; closeOver(); later(this, 1000, [this]() { noticeWaiting(); }); };
        a.onYes = [this, dialog, yes, over]() { over(); if (dialog) answer(dialog, yes); }; a.onNo = [this, dialog, over]() { over(); if (dialog) answer(dialog, false); };
        sheet([a](Canvas &c) { return ask(c, a); }, !single ? a.onNo : only ? a.onYes : Act([]() { })); asking = dialog;
    });
}

void App::tells(QWidget *d) { told = d; }

void App::answer(QWidget *d, bool yes) {
    QWidget *b = yes ? N.yesOf(d) : N.noOf(d); QPointer<QWidget> dialog(d);
    if (b && b->isVisibleTo(d)) QMetaObject::invokeMethod(b, "tapped", Q_ARG(bool, true));
    if (dialog && dialog->isVisible()) QMetaObject::invokeMethod(dialog.data(), yes ? "accept" : "reject");
}
