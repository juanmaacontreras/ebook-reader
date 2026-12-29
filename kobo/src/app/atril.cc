// The link with Atril: what was marked and read here goes up, and what happened on the other devices comes down. One short
// request and never two at a time, while the Wi-Fi is on: Kobo turns it on by itself when a book is opened, closed or the Kobo
// wakes up, and here only when he leaves something behind that Atril doesn't have.
#include <algorithm>
#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <QUuid>
#include <unistd.h>
#include "../atril/line.h"
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "lastpage.h"
#include "store.h"

using namespace ui;
using nickel::N;

static QString stamp(const QDateTime &t) { return t.toUTC().toString("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"); }
static QString today() { return QDate::currentDate().toString(Qt::ISODate); }
// Kobo only says that there is internet after a test of its own, which it doesn't do when the Wi-Fi came back by itself. Being
// connected is enough here: the request is the test.
static bool online() { return N.wireless && N.connected && nickel::wifiOn() && N.connected(N.wireless()); }
static const int OURS_NOW = QString(VERSION).toInt(), MARKS = 100;           // MARKS: in one request
static const char *iconOf(const QString &device) { return device == "tablet" ? "tablet" : device == "pc" ? "screen" : "phone"; }

// --- what goes up ------------------------------------------------------------------------------------------------------------

static QString shortId(const QString &id) { return id.left(8); }       // enough to know which marks went, in little room

// "span#kobo\\.12\\.1", as Kobo writes the ends of a mark.
static bool pieceIn(const QString &path, int *n, int *m) { static const QRegularExpression PIECE("kobo\\\\?\\.(\\d+)\\\\?\\.(\\d+)"); QRegularExpressionMatch k = PIECE.match(path); *n = k.captured(1).toInt(); *m = k.captured(2).toInt(); return k.hasMatch(); }

// The marks of Atril's books that it doesn't have yet, also those made before this interface.
static QVector<atril::Mark> marksToSend() {
    QVector<atril::Mark> l; QSet<QString> sent = store::get("sent").toStringList().toSet();
    library::ask("SELECT BookmarkID, VolumeID, ContentID, Text, Annotation, DateCreated, StartContainerPath, StartOffset, EndContainerPath, EndOffset FROM Bookmark WHERE Type IN ('highlight', 'note') AND Text IS NOT NULL AND " + library::SEEN + " ORDER BY ContentID", QVariantList(), [&](QSqlQuery &q) {
        atril::Mark m; m.id = q.value(0).toString(); m.book = q.value(1).toString(); if (!atril::isBook(m.id) || !atril::isBook(m.book) || sent.contains(shortId(m.id))) return;
        if (!pieceIn(q.value(6).toString(), &m.n, &m.m) || !pieceIn(q.value(8).toString(), &m.n2, &m.m2)) return;
        QString text = q.value(3).toString(); int first = 0, last = text.size(); while (first < last && text[first].isSpace()) first++; while (last > first && text[last - 1].isSpace()) last--;
        m.file = q.value(2).toString(); m.text = text.mid(first, last - first); m.note = q.value(4).toString(); m.made = q.value(5).toString(); if (m.made.isEmpty()) m.made = stamp(QDateTime::currentDateTime()); else if (!m.made.endsWith('Z')) m.made += 'Z';
        m.at = q.value(7).toInt() + first; m.at2 = q.value(9).toInt() - (text.size() - last); if (!m.text.isEmpty()) l << m;       // Kobo takes the blank before a word along
    });
    return l;
}

// Finding where each mark is in its chapter takes a while: apart from the page.
class Packer : public QThread {
public:
    atril::Talk talk; QByteArray json;
    void run() {
        QString file; Words::Spots s;
        for (int i = 0; i < talk.marks.size(); i++) {
            atril::Mark &m = talk.marks[i]; if (m.file != file) { file = m.file; s = Words::spots(Words::fileOf(m.book), file); }
            Words::settle(s, &m.n, &m.m, &m.at, false); Words::settle(s, &m.n2, &m.m2, &m.at2, true);
            m.from = Words::spot(s, m.n, m.m, m.at); m.to = Words::spot(s, m.n2, m.m2, m.at2); m.start = Words::spot(s, m.n, 1, 0); m.start2 = Words::spot(s, m.n2, 1, 0); m.file = Words::insideOf(m.file);
        }
        json = atril::write(talk);
    }
};

static QString nameOf(const QVariantMap &m) { return m.contains("id") ? m["id"].toString() : m["book"].toString() + m["state"].toString() + m["when"].toString(); }       // a place, or a state, is another one each time

// What Atril was told and couldn't take goes again with the next request, but it is no reason for one, nor for the Wi-Fi.
bool App::pending() const {
    foreach (const QVariant &v, store::get("places").toMap().values() + store::get("states").toMap().values() + store::get("gone").toList() + store::get("read").toList()) if (!refused.contains(nameOf(v.toMap()))) return true;
    foreach (const atril::Mark &m, marksToSend()) if (!refused.contains(m.id)) return true;
    return false;
}

// `news`: there is something to say or he asked for it; otherwise once every few seconds is enough.
void App::talk(bool news) {
    if (talking) { again = again || news || askedFor != bookId; return; }
    if (!news && askedFor == bookId && answered.isValid() && answered.elapsed() < 5000) return;
    if ((rest != Awake && (rest != Asleep || !news)) || !online() || !atril::linked()) { heard(atril::Answer(), atril::Talk()); return; }
    talking = true; again = false; Packer *p = new Packer; atril::Talk &t = p->talk; t.version = OURS_NOW;
    t.marks = marksToSend().mid(0, MARKS); t.gone = store::get("gone").toList(); t.read = store::get("read").toList(); t.words = store::get("wordsAsked").toString() != today();
    t.places = store::get("places").toMap().values(); t.states = store::get("states").toMap().values(); t.since = store::get("since").toMap(); if (!keeping) t.fresh = fresh();
    // The summary: each time it is on the screen, and now and then for when there is no Wi-Fi.
    QDateTime now = QDateTime::currentDateTime(); t.summary = (ours && where == SUMMARY) || now.toMSecsSinceEpoch() - store::get("summary").toMap()["asked"].toLongLong() > 3600000; t.zone = now.offsetFromUtc() / 60;
    askedFor = bookId; bool busy = keeping;
    connect(p, &QThread::finished, this, [this, p, busy]() {
        QByteArray json = p->json; atril::Talk said = p->talk; p->deleteLater();
        atril::post(this, "atril", json, [this, said, busy](bool ok, const QByteArray &body) {
            talking = false; if (ok) answered.start(); atril::Answer a = ok ? atril::read(body) : atril::Answer(); if (a.ok && !busy && !keeping) takeMarks(a); heard(a, said);
            if (a.ok) tries = 0; else if (tries > 0) { tries--; later(this, 2000, [this]() { talk(true); }); }       // the Wi-Fi has just come: the way to Atril may take a little more
        });
    });
    p->start(QThread::LowPriority);
}

// He leaves the book or puts the Kobo to sleep: what was done goes now. Kobo turns the Wi-Fi on by itself when the place changed;
// for the rest it is asked to. Once said, a Kobo that sleeps needs it no more: it goes off without waiting Kobo's two minutes.
void App::sendNow() {
    if (!pending()) return;
    tries = 3; if (online()) { talk(true); return; }
    later(this, 2000, [this]() { if ((rest == Awake || rest == Asleep) && nickel::wifiOn() && !online() && N.connect && N.connecting && !N.connecting(N.internet()) && pending()) { nickel::log("asking for the Wi-Fi"); N.connect(N.internet()); } });
}

// --- what comes down -----------------------------------------------------------------------------------------------------------

static void without(const char *key, const QStringList &done) {
    QVariantList l = store::get(key).toList(), rest; foreach (const QVariant &v, l) if (!done.contains(v.toMap()["id"].toString())) rest << v;
    if (rest.size() != l.size()) store::set(key, rest);
}

// `said`: what was asked.
void App::heard(const atril::Answer &a, const atril::Talk &said) {
    if (a.ok) {
        store::Together once; without("gone", a.done); without("read", a.done); QStringList sent = store::get("sent").toStringList(); int had = sent.size();
        foreach (const atril::Mark &m, said.marks) if (a.done.contains(m.id)) sent << shortId(m.id); else refused << m.id;
        foreach (const QVariant &v, said.gone + said.read + said.places) { QVariantMap m = v.toMap(); if (!a.done.contains(m[m.contains("id") ? "id" : "book"].toString())) refused << nameOf(m); }
        if (sent.size() != had) { store::set("sent", sent); again = again || said.marks.size() == MARKS; }
        if (a.toldWords) { store::set("wordsElsewhere", a.words); store::set("wordsAsked", today()); }
        if (!a.summary.isEmpty()) { QVariantMap s = a.summary; s["asked"] = QDateTime::currentMSecsSinceEpoch(); store::set("summary", s); if (ours && where == SUMMARY && rest == Awake) drawSummary(); }
        QVariantMap pace; foreach (const QString &l, a.pace.keys()) pace[l] = a.pace[l];
        if (!pace.isEmpty() && pace != store::get("pace").toMap()) { store::set("pace", pace); if (book) readContents(); else libraryChanged(); }
        if (a.update.n > OURS_NOW) { QVariantMap u; u["n"] = a.update.n; u["what"] = a.update.what; u["size"] = a.update.size; u["sha256"] = a.update.sha256; store::set("update", u); offerVersion(); }
        heardStates(a, said);
        // The books themselves come by Kobo's own way, and so does how far each one was read on the other devices.
        behind = heardPlaces(a, said) || behind || (!a.library.isEmpty() && a.library != store::get("library").toString());
        if (behind && rest == Awake && !syncing && N.sync && N.syncer) { behind = false; bringing = a.library; N.sync(N.syncer()); }
    }
    if (a.ok && rest == Awake && !a.library.isEmpty()) askNames(a.library);
    if (book && ready && rest == Awake && !goOn() && !again) reveal();
    if (resume) {                                          // Kobo's own question about it: answered by ours, unless there is no Atril to ask
        QPointer<QWidget> d = resume; resume = 0;
        if (a.ok) answer(d, false);
        else {
            Strip s; s.icon = "phone"; s.title = say::readOn(QString()); s.button = say::go(); s.least = 100; s.press = [this, d]() { closeOver(); if (d) { follow(QString(), QString(), 4000); answer(d, true); } }; s.close = [this, d]() { closeOver(); if (d) answer(d, false); };
            notice(s, "place"); over->outside = s.close;
        }
    }
    if (again && a.ok) { again = false; talk(true); return; }
    again = false; if (a.ok && rest == Asleep && N.wifiOver) later(this, 4000, [this]() { if (rest == Asleep && !talking && !keeping && !syncing) N.wifiOver(N.power()); });
}

// --- the names ------------------------------------------------------------------------------------------------------------------------

// A book is called here what he calls it in Atril. Kobo keeps the name that came with the file, whatever it is told later, so each
// one is asked for once; and those he hasn't finished, again when something changed in his library.
void App::askNames(const QString &library) {
    if (naming) return;
    QVariantMap names = store::get("names").toMap(); bool changed = library != store::get("namesOf").toString(); QStringList ids;
    foreach (const Book &b, library::books()) if (atril::isBook(b.id) && nameless.value(b.id) < 3 && (!names.contains(b.id) || (changed && b.state != Finished))) ids << b.id;
    naming = true; askName(ids, library);
}
void App::askName(const QStringList &ids, const QString &library) {
    if (ids.isEmpty()) { naming = false; if (library != store::get("namesOf").toString()) store::set("namesOf", library); return; }
    atril::get(this, "v1/library/" + ids[0] + "/metadata", 20, [this, ids, library](bool ok, const QByteArray &body) {
        atril::Name its = atril::nameIn(body); if (!ok || its.title.isEmpty()) { nameless[ids[0]]++; naming = false; return; }       // the next time that he and Atril talk
        QVariantMap names = store::get("names").toMap(), n; n["title"] = its.title; n["author"] = its.author;
        if (names.value(ids[0]).toMap() != n) { names[ids[0]] = n; store::set("names", names); libraryChanged(); }
        askName(ids.mid(1), library);
    });
}

// --- the place -----------------------------------------------------------------------------------------------------------------------
//
// One place for every device, the last one read. In the store: `places`, where each book was left here, until Atril has it;
// `elsewhere`, where each one goes on by another device, until he is taken there; `seen`, the newest of those that he knows of:
// reading behind one that he doesn't takes nobody back (addon.ts, `counts`); `left`, the last page that showed here.

void App::notePlace(const Way &w) {
    QString file = Words::insideOf(contents.files.value(w.file)); if (!w.n || file.isEmpty() || !atril::isBook(bookId)) return;
    QVariantMap p, all = store::get("places").toMap(); QString seen = store::get("seen").toMap().value(bookId).toString();
    p["book"] = bookId; p["file"] = file; p["n"] = w.n; p["when"] = turnedAt; if (!seen.isEmpty()) p["seen"] = seen; all[bookId] = p; store::set("places", all); moved = false;
}

void App::keepPlace() {
    if (!book || !ready || library::finished(bookId)) return;       // where a finished one is left is no one's place
    if (nickel::reading() == book) spot = here();
    QString file = contents.files.value(spot.file); if (!spot.n || file.isEmpty()) return;
    store::Together once; QVariantMap p, all = store::get("left").toMap(); p["file"] = file; p["n"] = spot.n; p["m"] = spot.m; p["at"] = spot.offset; p["page"] = spot.page; all[bookId] = p; store::set("left", all);
    if (moved) notePlace(spot);
}
void App::keepPage() {
    if (!book || !ready || base->isVisible() || library::finished(bookId)) return;
    Way w = leftAt(); if (w.n) lastpage::keep(bookId, QString("%1#kobo.%2.%3").arg(contents.files.value(w.file)).arg(w.n).arg(w.m), pageImage());
}
App::Way App::leftAt() const { QVariantMap p = store::get("left").toMap().value(bookId).toMap(); Way w; w.file = contents.files.indexOf(p["file"].toString()); if (w.file < 0) return Way(); w.page = p["page"].toInt(); w.n = p["n"].toInt(); w.m = p["m"].toInt(); w.offset = p["at"].toInt(); return w; }

void App::stay(const Way &w) { turnedAt = stamp(QDateTime::currentDateTime()); notePlace(w); talk(true); }

void App::saw(const QString &at) {
    QVariantMap seen = store::get("seen").toMap(), others = store::get("elsewhere").toMap(); if (at.isEmpty()) return;
    store::Together once; if (seen.value(bookId).toString() < at) { seen[bookId] = at; store::set("seen", seen); }
    if (others.value(bookId).toMap()["at"].toString() <= at && others.remove(bookId)) store::set("elsewhere", others);
}

// The places it took are everyone's now; each of those it tells is where that book goes on. True if any is of a book that isn't open.
bool App::heardPlaces(const atril::Answer &a, const atril::Talk &said) {
    QVariantMap mine = store::get("places").toMap(), others = store::get("elsewhere").toMap(), seen = store::get("seen").toMap(); bool away = false;
    foreach (const QVariant &v, said.places) { QVariantMap p = v.toMap(); QString id = p["book"].toString(); if (!a.done.contains(id)) continue; if (mine.value(id).toMap() == p) mine.remove(id); others.remove(id); }
    foreach (const atril::Answer::Place &p, a.places) {
        QVariantMap o; o["file"] = p.file; o["n"] = p.n; o["at"] = p.at; o["by"] = p.by; if (p.at <= seen.value(p.book).toString() || others.value(p.book).toMap()["at"].toString() == p.at) continue;
        others[p.book] = o; away = away || p.book != bookId; nickel::log("%s went on in %s", qPrintable(p.book.left(8)), qPrintable(p.by));
    }
    store::set("places", mine); store::set("elsewhere", others); upTo(a, "places");
    return away;
}
void App::upTo(const atril::Answer &a, const QString &what) { if (a.since[what].toString().isEmpty()) return; QVariantMap s = store::get("since").toMap(); s[what] = a.since[what]; store::set("since", s); }

// Read again: at its end it is asked again (`App::ended`).
static void unfinished(const QString &id) { QStringList asked; foreach (const QString &s, store::get("askedEnd").toStringList()) if (!s.startsWith(id)) asked << s; store::set("askedEnd", asked); }

// A state chosen by hand, here or on another device, is every device's: the last one chosen. In the store, `states`: those of here, until Atril has them.
void App::chose(const QString &id, int state) {
    if (state != Finished) unfinished(id); nickel::setState(id, state); if (!atril::isBook(id)) return;
    QVariantMap s, all = store::get("states").toMap(); s["book"] = id; s["state"] = atril::stateName(state); s["when"] = stamp(QDateTime::currentDateTime()); all[id] = s; store::set("states", all); if (online()) talk(true);
}
void App::heardStates(const atril::Answer &a, const atril::Talk &said) {
    QVariantMap mine = store::get("states").toMap();
    foreach (const QVariant &v, said.states) { QVariantMap s = v.toMap(); QString id = s["book"].toString(); if (!a.done.contains(id + ":state")) refused << nameOf(s); else if (mine.value(id).toMap() == s) mine.remove(id); }
    store::set("states", mine); upTo(a, "states");
    // Kobo's own sync brings them, but it leaves as it was a finished book that is being read again.
    foreach (const QString &id, a.states.keys()) if (a.states[id] == Reading && !mine.contains(id) && library::finished(id)) { unfinished(id); nickel::setState(id, Reading); nickel::log("%s is being read again", qPrintable(id.left(8))); libraryChanged(); }
}

QString App::chapterName(int file, bool inText) const {
    int c = chapterOf(file, 0); if (c < 0 || c >= chapters.chapters.size()) return QString();
    const Chapter &x = chapters.chapters[c]; return x.number.isEmpty() ? (inText ? say::quoted(x.title) : x.title) : inText ? say::theChapter(x.number) : say::chapter(x.number);
}

// Whether a place is on the page that shows: Kobo gives each page about the same words.
bool App::shows(const Way &w) const {
    if (w.file != N.fileIndex(book)) return false;
    Way now = here(); if (now.n == w.n && now.m == w.m) return true;
    QSharedPointer<Words> t = Words::readNow(Words::fileOf(bookId), QStringList(contents.files.value(w.file))); int its = N.pagesOf ? qMax(1, N.pagesOf(book, qMax(0, contents.words.value(w.file)))) : 1, all = qMax(1, t->files[0].words);
    int d = t->wordsBefore(0, qMax(0, t->at(0, w.n, w.m, w.offset))) - t->wordsBefore(0, qMax(0, t->at(0, now.n, now.m, now.offset))); return d >= 0 && d < all / its;
}

// The page is about to go where the book was left elsewhere: once there, a line tells where one was, and how to go back.
void App::follow(const QString &by, const QString &at, int wait) {
    Way from = here(); QWidget *in = book; int its = ++trip; arriving = [this, from, by, at, in]() {
        if (book != in) return;
        bool same = N.fileIndex(book) == atFile && N.chapterPage(book) == atPage; Way was = same ? leftAt() : from;        // the same: Kobo's own sync had already brought it here
        saw(at); reveal(); atFile = N.fileIndex(book); atPage = N.chapterPage(book); touched = true; pace.lose(); nickel::log("place of %s: %s", qPrintable(by), same ? "it was this page" : "there");
        if (was.page <= 1 || (same && shows(was))) return;       // it had never been read here, or it was this same page
        way = was; away = true; turns = 0; QString name = was.file == atFile ? QString() : chapterName(was.file, true);
        Strip s; s.icon = iconOf(by); s.title = say::readOn(by); s.text = say::wereAt(name.isEmpty() ? say::thePage(was.page) : name); s.button = say::back(); s.quiet = s.goes = true; s.press = [this]() { closeOver(); goBack(); }; notice(s, "place");
    };
    later(this, wait, [this, its]() { if (trip == its) arrived(); });       // the same page tells nothing
}
void App::arrived() { if (!arriving) return; Act f = arriving; arriving = Act(); f(); }

bool App::goesOn(const QString &id) const { return store::get("elsewhere").toMap().contains(id); }

// The open book went on by another device: to that place, while nothing was read here since it was opened; else it is offered.
bool App::goOn() {
    if (arriving) return true;
    QVariantMap p = store::get("elsewhere").toMap().value(bookId).toMap(); QString at = p["at"].toString(), by = p["by"].toString(), its = p["file"].toString(); if (!book || at.isEmpty() || at == offered) return false;
    if (library::finished(bookId)) { saw(at); return false; }       // nor is it anything to follow
    int file = -1; for (int i = 0; i < contents.files.size() && file < 0; i++) { QString inside = Words::insideOf(contents.files[i]); if (inside == its || inside.endsWith('/' + its) || its.endsWith('/' + inside)) file = i; }
    if (file < 0 || choice || (!ours && base->isVisible())) return false;
    Way to; to.page = 1; to.file = file; to.n = p["n"].toInt(); to.m = 1;
    if (!touched && !over->isVisible()) { follow(by, at, file != N.fileIndex(book) ? 6000 : shows(to) ? 500 : 900); go(to); return true; }
    if (ours) return false;
    if (shows(to)) { saw(at); return false; }
    // He is reading here: it is only offered.
    QSharedPointer<Words> t = Words::readNow(Words::fileOf(bookId), QStringList(contents.files[file])); int first = t->at(0, to.n, 1, 0), pages = N.pagesOf ? qMax(1, N.pagesOf(book, qMax(0, contents.words.value(file)))) : 1, all = qMax(1, t->files[0].words);
    to.page = qBound(1, 1 + int(qint64(first < 0 ? 0 : t->wordsBefore(0, first)) * pages / all), pages); QString name = chapterName(file, false); offered = at; nickel::log("place of %s: offered", qPrintable(by));
    Strip s; s.icon = iconOf(by); s.title = say::readOn(by); s.text = name.isEmpty() ? say::page(to.page) : say::pageOf(name, to.page); s.button = say::go(); s.least = 100; s.goes = true;
    s.press = [this, to]() { closeOver(); remember(); go(to); }; notice(s, "place"); return false;
}

// Kobo's own question about it (main.cc): it stays unseen until Atril has been asked.
void App::resumes(QWidget *d) { resume = d; later(this, 0, [this]() { talk(true); }); }

// --- marks ---------------------------------------------------------------------------------------------------------------------------

// Taken away here: said once, by its name. What isn't in Kobo's list is never taken for something he took away.
void App::unmarked(const QString &id) {
    if (!atril::isBook(id)) return;
    QVariantMap g; g["id"] = id.toLower(); g["when"] = stamp(QDateTime::currentDateTime()); store::set("gone", store::get("gone").toList() << QVariant(g));
    QVariantList words = store::get("wordsElsewhere").toList(), left; foreach (const QVariant &v, words) if (v.toMap()["book"].toString() != bookId || v.toMap()["text"].toString().compare(chosenText, Qt::CaseInsensitive)) left << v;
    if (left.size() != words.size()) store::set("wordsElsewhere", left);
}

// Every book of Atril's that is here and whose marks were never asked for. One that left takes its marks along: they are asked for again if it comes back.
QStringList App::fresh() const {
    QStringList here, known, l; foreach (const Book &b, library::books()) if (atril::isBook(b.id)) here << b.id;
    foreach (const QString &id, store::get("known").toStringList()) if (here.contains(id)) known << id;
    if (!here.isEmpty() && known.size() != store::get("known").toStringList().size()) { QVariantMap theirs = store::get("theirs").toMap(); foreach (const QString &id, theirs.keys()) if (!here.contains(id)) theirs.remove(id); store::set("known", known); store::set("theirs", theirs); }
    foreach (const QString &id, here) if (!known.contains(id)) l << id;
    return l;
}

// Finding in their pages the marks made on the other devices: apart from the page that shows.
class Finder : public QThread {
public:
    struct Its { QString id; int n, m, at, n2, m2, at2; };
    QVector<atril::Answer::Theirs> marks; QHash<QString, QStringList> files; QHash<QString, QString> users; QHash<QString, QVector<Its> > here;       // here: those that Kobo has, by their file
    QList<Coming> found; int lost;
    void run() {
        QSet<QString> live, have; foreach (const atril::Answer::Theirs &m, marks) if (!m.gone) live << m.id;
        foreach (const QVector<Its> &l, here) foreach (const Its &i, l) have << i.id;
        QString now; QSharedPointer<Words> t; Words::Spots s; QHash<QPair<int, int>, QString> there; lost = 0;       // there: which mark is on those letters
        foreach (const atril::Answer::Theirs &m, marks) {
            Coming f; if (m.gone) { if (have.contains(m.id)) { f.drop = m.id; f.mark.book = m.book; found << f; } continue; }
            if (have.contains(m.id)) continue;
            QString id; foreach (const QString &x, files.value(m.book)) { QString inside = Words::insideOf(x); if (inside == m.file || inside.endsWith('/' + m.file) || m.file.endsWith('/' + inside)) { id = x; break; } }
            if (id.isEmpty()) { lost++; continue; }
            if (id != now) {
                now = id; QString path = Words::fileOf(m.book); t = Words::readNow(path, QStringList(id)); s = Words::spots(path, id); there.clear();
                foreach (const Its &i, here.value(id)) { Words::Stretch x; x.from = t->at(0, i.n, i.m, i.at); x.to = t->at(0, i.n2, i.m2, i.at2); if (x.from < 0 || x.to > t->files[0].text.size()) continue; x = t->trimmed(0, x); there[qMakePair(x.from, x.to)] = i.id; }
            }
            Words::Stretch x = t->stretch(0, s, m.from, m.to, m.text); if (x.from < 0) { lost++; continue; }
            Words::Stretch solid = t->trimmed(0, x); QPair<int, int> key(solid.from, solid.to); QString was = there.value(key); if (live.contains(was)) continue;       // marked twice on the other devices: once is enough
            there[key] = m.id; f.drop = was; nickel::Kept &k = f.mark;       // marked on both sides: the one that Atril has stays
            k.id = m.id; k.book = m.book; k.file = id; k.user = users.value(m.book); k.text = m.text; k.note = m.note; k.made = QDateTime::fromString(m.made, Qt::ISODate).toUTC(); if (!k.made.isValid()) k.made = QDateTime::currentDateTimeUtc();
            k.n = x.n; k.m = x.m; k.at = x.at; k.n2 = x.n2; k.m2 = x.m2; k.at2 = x.at2; k.progress = double(t->wordsBefore(0, x.from)) / qMax(1, t->files[0].words); found << f;
        }
    }
};

static bool byFile(const atril::Answer::Theirs &a, const atril::Answer::Theirs &b) { return a.book != b.book ? a.book < b.book : a.file < b.file; }

void App::takeMarks(const atril::Answer &a) {
    if (a.since["marks"].toString().isEmpty()) return;
    keeping = true; keptUpTo = a.since; keptOf = a.known; keepMore = a.more; keptHere = false; found.clear(); if (a.marks.isEmpty()) { keepMarks(); return; }
    Finder *f = new Finder; f->marks = a.marks; std::stable_sort(f->marks.begin(), f->marks.end(), byFile); QString open = bookId; std::stable_partition(f->marks.begin(), f->marks.end(), [open](const atril::Answer::Theirs &m) { return m.book == open; });        // the open book's first
    foreach (const atril::Answer::Theirs &m, f->marks) if (!f->files.contains(m.book)) {
        f->files[m.book] = library::contents(m.book).files; library::ask("SELECT ___UserID FROM content WHERE ContentID = ? AND ContentType = '6'", QVariantList() << m.book, [&](QSqlQuery &q) { f->users[m.book] = q.value(0).toString(); });
        library::ask("SELECT BookmarkID, ContentID, StartContainerPath, StartOffset, EndContainerPath, EndOffset FROM Bookmark WHERE VolumeID = ? AND Type IN ('highlight', 'note') AND " + library::SEEN, QVariantList() << m.book, [&](QSqlQuery &q) {
            Finder::Its i; i.id = q.value(0).toString().toLower(); if (pieceIn(q.value(2).toString(), &i.n, &i.m) && pieceIn(q.value(4).toString(), &i.n2, &i.m2)) { i.at = q.value(3).toInt(); i.at2 = q.value(5).toInt(); f->here[q.value(1).toString()] << i; }
        });
    }
    connect(f, &QThread::finished, this, [this, f]() { found = f->found; nickel::log("%d marks of the other devices: %d to write, %d without a place here", f->marks.size(), found.size(), f->lost); f->deleteLater(); keepMarks(); });
    f->start(QThread::LowPriority);
}

// A few at a time: turning a page doesn't wait for them. What was taken away here meanwhile stays away.
void App::keepMarks() {
    if (rest == Lent || rest == Off || rest == Empty) { found.clear(); keeping = false; return; }        // not noted: they are asked for again
    QSet<QString> gone; if (!found.isEmpty()) foreach (const QVariant &v, store::get("gone").toList()) gone << v.toMap()["id"].toString();
    QStringList sent = store::get("sent").toStringList(); int had = sent.size(); QVariantMap theirs = store::get("theirs").toMap(); store::Together once;
    // Which ones came from Atril is said first: Kobo's program may be about to look at them.
    foreach (const Coming &f, found.mid(0, 4)) { QStringList l = theirs[f.mark.book].toStringList(); l.removeAll(f.drop); if (f.mark.n > 0 && !l.contains(f.mark.id)) l << f.mark.id; theirs[f.mark.book] = l; }
    if (!found.isEmpty()) { store::set("theirs", theirs); nickel::brought(theirs); }
    for (int i = 0; i < 4 && !found.isEmpty(); i++) {
        Coming f = found.takeFirst(); bool keep = f.mark.n > 0 && !gone.contains(f.mark.id); if (f.mark.n > 0 && !keep) continue;
        if (!f.drop.isEmpty()) nickel::dropMark(f.drop);
        if (keep) { if (nickel::keepMark(f.mark)) sent << shortId(f.mark.id); else nickel::log("Kobo didn't keep the mark %s", qPrintable(f.mark.id.left(8))); }
        keptHere = keptHere || f.mark.book == bookId;
    }
    if (sent.size() != had) store::set("sent", sent);
    if (!found.isEmpty()) { later(this, 60, [this]() { keepMarks(); }); return; }
    keeping = false; QVariantMap s = store::get("since").toMap(); s["marks"] = keptUpTo["marks"]; store::set("since", s); store::set("known", QStringList((store::get("known").toStringList() + keptOf).toSet().toList()));
    if (keptHere) showMarks();
    rounds = keepMore ? rounds + 1 : 0; if (rounds > 0 && rounds < 30) talk(true);
}

// On the page that shows, now or as soon as it does: Kobo asleep, a book that is being opened, something chosen on the page.
void App::showMarks() { marksDue = book; if (!book || !ready || ours || choice || rest != Awake) return; marksDue = false; nickel::redrawMarks(); }

// --- his pace ------------------------------------------------------------------------------------------------------------------------

int App::paceIn(const QString &language) const { return store::get("pace").toMap().value(language.isEmpty() ? QString("es") : language.left(2).toLower()).toInt(); }

// A page was turned. Where it begins is asked once it is drawn, not to make it wait.
void App::timePage() {
    if (!atril::isBook(bookId)) return;
    sat.page(bookId, QDateTime::currentDateTime()); static Stopwatch clock; if (!clock.isValid()) clock.start();
    qint64 now = clock.elapsed(); QWidget *in = book;
    later(this, 400, [this, now, in]() {
        if (book != in || rest != Awake) return;
        Way w = here(); QString id = contents.files.value(w.file); if (!w.n || id.isEmpty()) { pace.lose(); return; }
        QSharedPointer<Words> t = text; int f = w.file; if (!t) { f = 0; if (!chapter || chapter->files[0].id != id) chapter = Words::readNow(Words::fileOf(bookId), QStringList(id)); t = chapter; }
        spot = w; int at = f < t->files.size() ? t->at(f, w.n, w.m, w.offset) : -1; if (at < 0) { pace.lose(); return; }
        pace.page(now, w.file, t->wordsBefore(f, at), t->files[f].words);
    });
}

// The book is closed or the Kobo goes to sleep: what was timed waits here for the Wi-Fi.
void App::keepPace() {
    if (sat.book == bookId) {
        sat.stops(QDateTime::currentDateTime()); foreach (const ui::Book &b, books) if (b.id == bookId) { sat.title = b.title; sat.author = b.author; }
        if (sat.counts()) store::set("sat", sat.kept());
    }
    pace.lose(); if (pace.words <= 0 || pace.seconds() <= 0 || !atril::isBook(bookId)) return;
    QDateTime now = QDateTime::currentDateTime(); QVariantMap r; r["id"] = QUuid::createUuid().toString().mid(1, 36); r["book"] = bookId; r["to"] = stamp(now); r["from"] = stamp(now.addMSecs(pace.from - pace.to)); r["words"] = pace.words; r["seconds"] = pace.seconds();
    QVariantList l = store::get("read").toList(); l << QVariant(r); store::set("read", l.mid(qMax(0, l.size() - 200))); pace.begin(paceIn(contents.language));
}

// --- a new version of this interface ----------------------------------------------------------------------------------------------------

void App::offerVersion() {
    QVariantMap u = store::get("update").toMap(); Status s = status();
    if (u["n"].toInt() <= OURS_NOW || store::get("updateLater").toString() == today() || !ours || where != SHELF || rest != Awake || over->isVisible() || base->outside || (s.battery < 15 && !s.charging)) return;
    Strip l; l.icon = "update"; l.title = say::newVersion(); l.text = u["what"].toString(); l.button = say::update(); l.press = [this]() { closeOver(); getVersion(); };
    l.close = [this]() { store::set("updateLater", today()); closeOver(); }; notice(l, "version");
}

// Kobo installs by itself, on its next start, a package with that name. It gets it whole, checked and under another name first.
static bool install(const QByteArray &package) {
    const QString TO = library::ROOT + "/.kobo/KoboRoot.tgz", AS = library::OURS + "/new.tgz"; if (QFile::exists(TO)) return false;
    QFile f(AS); if (!f.open(QIODevice::WriteOnly)) return false;
    bool ok = f.write(package) == package.size() && f.flush() && !fsync(f.handle()); f.close(); return (ok && QFile::rename(AS, TO)) || (QFile::remove(AS), false);
}

void App::getVersion() {
    if (!online()) { showNetworks(); return; }
    QVariantMap u = store::get("update").toMap(); base->show([](Canvas &c) { message(c, "update", say::updating(), say::updatingText()); });
    atril::get(this, "atril/package", 120, [this, u](bool ok, const QByteArray &b) {
        bool good = ok && b.size() == u["size"].toInt() && QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex() == u["sha256"].toByteArray().toLower();
        nickel::log("version %d: %d bytes, %s", u["n"].toInt(), b.size(), good ? "as it should be" : "not what was expected");
        if (good && N.power && N.restart && install(b)) { N.restart(N.power()); return; }
        showShelf(false); Strip s; s.icon = "update"; s.title = say::updateFailed(); s.text = say::updateFailedText(); notice(s, "version");
    });
}
