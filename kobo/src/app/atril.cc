// The link with Atril: what was marked and read here goes up, and what happened on the other devices comes down. One short
// request and never two at a time, only while the Wi-Fi is already on: nothing here turns it on or waits for it.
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
#include "store.h"

using namespace ui;
using nickel::N;

static QString stamp(const QDateTime &t) { return t.toUTC().toString("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"); }
static QString today() { return QDate::currentDate().toString(Qt::ISODate); }
// Kobo only says that there is internet after a test of its own, which it doesn't do when the Wi-Fi came back by itself. Being
// connected is enough here: the request is the test.
static bool online() { return N.wireless && N.connected && nickel::wifiOn() && N.connected(N.wireless()); }
static const int OURS_NOW = QString(VERSION).toInt();
static const char *iconOf(const QString &device) { return device == "tablet" ? "tablet" : device == "pc" ? "screen" : "phone"; }

// --- what goes up ------------------------------------------------------------------------------------------------------------

static QString shortId(const QString &id) { return id.left(8); }       // enough to know which marks went, in little room

// The marks of Atril's books that it doesn't have yet, also those made before this interface.
static QVector<atril::Mark> marksToSend() {
    static const QRegularExpression PIECE("kobo\\\\?\\.(\\d+)\\\\?\\.(\\d+)"); QVector<atril::Mark> l; QSet<QString> sent = store::get("sent").toStringList().toSet();
    library::ask("SELECT BookmarkID, VolumeID, ContentID, Text, Annotation, DateCreated, StartContainerPath, StartOffset, EndContainerPath, EndOffset FROM Bookmark WHERE Type IN ('highlight', 'note') AND Text IS NOT NULL ORDER BY ContentID", QVariantList(), [&](QSqlQuery &q) {
        atril::Mark m; m.id = q.value(0).toString(); m.book = q.value(1).toString(); if (!atril::isBook(m.id) || !atril::isBook(m.book) || sent.contains(shortId(m.id))) return;
        QRegularExpressionMatch a = PIECE.match(q.value(6).toString()), b = PIECE.match(q.value(8).toString()); if (!a.hasMatch() || !b.hasMatch()) return;
        QString text = q.value(3).toString(); int first = 0, last = text.size(); while (first < last && text[first].isSpace()) first++; while (last > first && text[last - 1].isSpace()) last--;
        m.file = q.value(2).toString(); m.text = text.mid(first, last - first); m.note = q.value(4).toString(); m.made = q.value(5).toString(); if (!m.made.endsWith('Z')) m.made += 'Z';
        m.n = a.captured(1).toInt(); m.m = a.captured(2).toInt(); m.at = q.value(7).toInt() + first; m.n2 = b.captured(1).toInt(); m.m2 = b.captured(2).toInt(); m.at2 = q.value(9).toInt() - (text.size() - last); if (!m.text.isEmpty()) l << m;       // Kobo takes the blank before a word along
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

// `news`: there is something to say or he asked for it; otherwise once every few seconds is enough.
void App::talk(bool news) {
    if (talking) { again = again || news || askedFor != bookId; return; }
    if (!news && askedFor == bookId && answered.isValid() && answered.elapsed() < 5000) return;
    if (rest != Awake || !online() || !atril::linked()) { heard(atril::Answer(), QString(), QStringList()); return; }
    talking = true; again = false; Packer *p = new Packer; atril::Talk &t = p->talk; t.version = OURS_NOW;
    QVector<atril::Mark> marks = marksToSend(); t.marks = marks.mid(0, 100); again = marks.size() > 100; t.gone = store::get("gone").toList(); t.read = store::get("read").toList(); t.words = store::get("wordsAsked").toString() != today();
    // The summary: each time it is on the screen, and now and then for when there is no Wi-Fi.
    QDateTime now = QDateTime::currentDateTime(); t.summary = (ours && where == SUMMARY) || now.toMSecsSinceEpoch() - store::get("summary").toMap()["asked"].toLongLong() > 3600000; t.zone = now.offsetFromUtc() / 60;
    if (book && atril::isBook(bookId)) { Way w = here(); t.book = bookId; t.file = Words::insideOf(contents.files.value(w.file)); t.n = w.n; t.when = turnedAt; t.seen = store::get("seen").toMap().value(bookId).toString(); }
    askedFor = bookId; QString asked = t.book; QStringList ids; foreach (const atril::Mark &m, t.marks) ids << m.id;
    connect(p, &QThread::finished, this, [this, p, asked, ids]() {
        QByteArray json = p->json; p->deleteLater();
        atril::post(this, "atril", json, [this, asked, ids](bool ok, const QByteArray &body) { talking = false; if (ok) answered.start(); heard(ok ? atril::read(body) : atril::Answer(), asked, ids); });
    });
    p->start(QThread::LowPriority);
}

// --- what comes down -----------------------------------------------------------------------------------------------------------

static void without(const char *key, const QStringList &done) {
    QVariantList l = store::get(key).toList(), rest; foreach (const QVariant &v, l) if (!done.contains(v.toMap()["id"].toString())) rest << v;
    if (rest.size() != l.size()) store::set(key, rest);
}

// `asked`: the book the question was about; `marks`: those that went with it.
void App::heard(const atril::Answer &a, const QString &asked, const QStringList &marks) {
    if (a.ok) {
        without("gone", a.done); without("read", a.done); QStringList sent = store::get("sent").toStringList(); int had = sent.size();
        foreach (const QString &id, marks) if (a.done.contains(id)) sent << shortId(id);
        if (sent.size() != had) store::set("sent", sent);
        if (a.toldWords) { store::set("wordsElsewhere", a.words); store::set("wordsAsked", today()); }
        if (!a.summary.isEmpty()) { QVariantMap s = a.summary; s["asked"] = QDateTime::currentMSecsSinceEpoch(); store::set("summary", s); if (ours && where == SUMMARY && rest == Awake) drawSummary(); }
        QVariantMap pace; foreach (const QString &l, a.pace.keys()) pace[l] = a.pace[l];
        if (!pace.isEmpty() && pace != store::get("pace").toMap()) { store::set("pace", pace); if (book) readContents(); else libraryChanged(); }
        if (a.update.n > OURS_NOW) { QVariantMap u; u["n"] = a.update.n; u["what"] = a.update.what; u["size"] = a.update.size; u["sha256"] = a.update.sha256; store::set("update", u); offerVersion(); }
        if (!a.library.isEmpty() && a.library != store::get("library").toString() && !syncing && N.sync && N.syncer) { bringing = a.library; N.sync(N.syncer()); }       // the books themselves come by Kobo's own way
        if (a.place.n && book && asked == bookId) {
            QVariantMap seen = store::get("seen").toMap(); seen[bookId] = a.place.at; store::set("seen", seen); goOn(a.place);
        }
    }
    if (resume) {                                          // Kobo's own question about it: answered by ours, unless there is no Atril to ask
        QPointer<QWidget> d = resume; resume = 0;
        if (a.ok) answer(d, false);
        else {
            Strip s; s.icon = "phone"; s.title = say::readOn(QString()); s.button = say::go(); s.least = 100; s.press = [this, d]() { closeOver(); if (d) { followed(); answer(d, true); } }; s.close = [this, d]() { closeOver(); if (d) answer(d, false); };
            notice(s, "place"); over->outside = s.close;
        }
    }
    if (again && a.ok) { again = false; talk(true); } else again = false;
}

// --- the place on another device ---------------------------------------------------------------------------------------------------

QString App::chapterName(int file, bool inText) const {
    int c = chapterOf(file, 0); if (c < 0 || c >= chapters.chapters.size()) return QString();
    const Chapter &x = chapters.chapters[c]; return x.number.isEmpty() ? (inText ? say::quoted(x.title) : x.title) : inText ? say::theChapter(x.number) : say::chapter(x.number);
}

// The page is about to go where the book was left elsewhere: once there, a line tells where one was, and how to go back.
void App::followed(const QString &by) {
    Way from = here(); int was = N.chapterPage(book); QWidget *in = book; arriving = [this, from, was, by, in]() {
        if (book != in || (N.fileIndex(book) == from.file && N.chapterPage(book) == was)) return;       // it was this same page
        if (from.page <= 1) return;                        // it had never been read here
        way = from; turns = 0; int file = N.fileIndex(book); QString name = file == from.file ? QString() : chapterName(from.file, true);
        Strip s; s.icon = iconOf(by); s.title = say::readOn(by); s.text = say::wereAt(name.isEmpty() ? say::thePage(from.page) : name); s.button = say::back(); s.quiet = true; s.press = [this]() { closeOver(); goBack(); }; notice(s, "place");
    };
    later(this, 4000, [this]() { arrived(); });             // the same page tells nothing
}
void App::arrived() { if (!arriving) return; Act f = arriving; arriving = Act(); f(); touched = true; pace.lose(); }

void App::goOn(const atril::Answer::Place &p) {
    int file = -1; for (int i = 0; i < contents.files.size() && file < 0; i++) { QString inside = Words::insideOf(contents.files[i]); if (inside == p.file || inside.endsWith('/' + p.file) || p.file.endsWith('/' + inside)) file = i; }
    if (file < 0) return;
    Way to; to.page = 1; to.file = file; to.n = p.n; to.m = 1; bool still = !touched && !over->isVisible() && !base->isVisible() && !choice;
    if (p.newer && still) { followed(p.by); go(to); return; }
    if (choice || base->isVisible()) return;
    // He is reading here: it is only offered, and not when it is on the very page that shows.
    QSharedPointer<Words> t = Words::readNow(Words::fileOf(bookId), QStringList(contents.files[file])); int at = t->at(0, p.n, 1, 0), its = N.pagesOf ? qMax(1, N.pagesOf(book, qMax(0, contents.words.value(file)))) : 1, all = qMax(1, t->files[0].words), before = at < 0 ? 0 : t->wordsBefore(0, at);
    if (file == N.fileIndex(book)) { Way now = here(); int d = before - t->wordsBefore(0, qMax(0, t->at(0, now.n, now.m, now.offset))); if (d >= 0 && d < all / its) return; }
    to.page = qBound(1, 1 + int(qint64(before) * its / all), its); QString name = chapterName(file, false);
    Strip s; s.icon = iconOf(p.by); s.title = say::readOn(p.by); s.text = name.isEmpty() ? say::page(to.page) : say::pageOf(name, to.page); s.button = say::go(); s.least = 100;
    s.press = [this, to]() { closeOver(); remember(); go(to); }; notice(s, "place");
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

// --- his pace ------------------------------------------------------------------------------------------------------------------------

int App::paceIn(const QString &language) const { return store::get("pace").toMap().value(language.isEmpty() ? QString("es") : language.left(2).toLower()).toInt(); }

// A page was turned. Where it begins is asked once it is drawn, not to make it wait.
void App::timePage() {
    if (!atril::isBook(bookId)) return;
    static Stopwatch clock; if (!clock.isValid()) clock.start();
    qint64 now = clock.elapsed(); QWidget *in = book;
    later(this, 400, [this, now, in]() {
        if (book != in || rest != Awake) return;
        Way w = here(); QString id = contents.files.value(w.file); if (!w.n || id.isEmpty()) { pace.lose(); return; }
        QSharedPointer<Words> t = text; int f = w.file; if (!t) { f = 0; if (!chapter || chapter->files[0].id != id) chapter = Words::readNow(Words::fileOf(bookId), QStringList(id)); t = chapter; }
        int at = f < t->files.size() ? t->at(f, w.n, w.m, w.offset) : -1; if (at < 0) { pace.lose(); return; }
        pace.page(now, w.file, t->wordsBefore(f, at), t->files[f].words);
    });
}

// The book is closed or the Kobo goes to sleep: what was timed waits here for the Wi-Fi.
void App::keepPace() {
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
