#include "nickel.h"
#include <sys/time.h>
#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QHash>
#include <QMetaMethod>
#include <QMutex>
#include <QSet>
#include <QThread>
#include <QTouchDevice>
#include <QWindow>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <dlfcn.h>
#include <qpa/qwindowsysteminterface.h>
#include <unistd.h>
#include "../../NickelHook/NickelHook.h"

namespace nickel {

Functions N;

bool lookUp() {
    #define NICKEL_FIND(ret, name, args, symbol) *(void **)&N.name = dlsym(RTLD_DEFAULT, symbol); if (!N.name) log("missing: %s", symbol);
    NICKEL(NICKEL_FIND)
    #undef NICKEL_FIND
    return N.controller && N.currentView && N.volumeById && N.volumeValid && N.readAction && N.readActionGo && N.closeBook;
}

bool is(const QObject *o, const char *className) {
    for (const QMetaObject *m = o ? o->metaObject() : 0; m; m = m->superClass()) if (!strcmp(m->className(), className)) return true;
    return false;
}

QWidget *window() {
    foreach (QWidget *w, QApplication::topLevelWidgets()) if (is(w, "MainWindowView")) return w;
    return 0;
}
QWidget *view() { return window() ? N.currentView(N.controller()) : 0; }
QWidget *reading() { QWidget *v = view(); return is(v, "ReadingView") ? v : 0; }

bool open(const QString &id) {
    Volume v; QString db; N.volumeById(v.at(), &id, &db);
    bool ok = N.volumeValid(v.at());
    if (ok) {
        void *action = ::operator new(256);            // Nickel's object: small, and it belongs to its parent
        memset(action, 0, 256); N.readAction(action, window(), v.at()); N.readActionGo(action);
    }
    if (N.volumeGone) N.volumeGone(v.at());
    return ok;
}
void touch(const QPointF &from, const QPointF &to) {
    QWidget *w = window(); if (!w || !w->windowHandle() || QTouchDevice::devices().isEmpty()) return;
    typedef QWindowSystemInterface::TouchPoint Point; Point p; p.id = 1; p.pressure = 1; p.state = Qt::TouchPointPressed; p.area = QRectF(from - QPointF(1, 1), QSizeF(2, 2));
    QTouchDevice *d = const_cast<QTouchDevice *>(QTouchDevice::devices().first()); QWindowSystemInterface::handleTouchEvent(w->windowHandle(), d, QList<Point>() << p);
    p.state = Qt::TouchPointReleased; p.area.moveCenter(to); QWindowSystemInterface::handleTouchEvent(w->windowHandle(), d, QList<Point>() << p);
}
QString openBook() { QWidget *r = reading(); return r && N.viewVolume && N.contentId ? N.contentId(N.viewVolume(r)) : QString(); }

void setState(const QString &id, int state) {
    if (!N.volumes || !N.device) return;
    if (state == 1) { if (N.setBookState) N.setBookState(N.volumes(), id, state, N.device()); return; }
    Volume v; QString db; N.volumeById(v.at(), &id, &db); void (*f)(QObject *, void *, const void *) = state == 2 ? N.finishBook : N.unreadBook;
    if (N.volumeValid(v.at()) && f) f(N.volumes(), v.at(), N.device());
    if (N.volumeGone) N.volumeGone(v.at());
}

QObject *reader() { if (QWidget *r = reading()) foreach (QObject *o, r->findChildren<QObject *>()) if (is(o, "KepubBookReader")) return o; return 0; }

bool picture(const QPoint &at, QImage *image, QString *caption) {
    QObject *reader = nickel::reader(); if (!reader || !N.hit || !N.hitGone || !N.hitPicture) return false;
    typedef Room<16> Any; Any hit; N.hit(hit.at(), reader, at); *image = N.hitPicture(hit.at()).toImage();
    if (!image->isNull() && N.hitElement && N.elementGone && N.elementParent && N.elementFind && N.elementTag && N.elementText) {
        // Its caption: the one of the figure it is in.
        Any now; N.hitElement(now.at(), hit.at()); bool found = false;
        for (int up = 0; up < 4 && !found; up++) {
            Any over; N.elementParent(over.at(), now.at()); found = !N.elementTag(over.at()).compare("figure", Qt::CaseInsensitive);
            if (found) { Any c; N.elementFind(c.at(), over.at(), "figcaption"); *caption = N.elementText(c.at()).simplified(); N.elementGone(c.at()); }
            N.elementGone(now.at()); now = over;
        }
        N.elementGone(now.at());
    }
    N.hitGone(hit.at()); return !image->isNull();
}

QString define(const QString &word) {
    if (!N.dictionaryNow || !N.define) return QString();
    QSharedPointer<QObject> d; N.dictionaryNow(&d); return d ? N.define(d.data(), word, false) : QString();
}

Dictionary::Dictionary(const QString &book) : ok(false) {
    if (!N.dictionaryNow || !N.dictionaryOpen || !N.dictionaryOf || !N.openDictionary || !N.dictionaryGone) return;
    N.dictionaryNow(&parser); if (!parser) return;
    N.dictionaryOpen(before.at(), parser.data()); Volume v; QString db; N.volumeById(v.at(), &book, &db);
    if (N.volumeValid(v.at())) { Room<16> its; N.dictionaryOf(its.at(), v.at()); ok = N.openDictionary(parser.data(), its.at()); N.dictionaryGone(its.at()); }
    if (N.volumeGone) N.volumeGone(v.at());
}
Dictionary::~Dictionary() { if (parser) { N.openDictionary(parser.data(), before.at()); N.dictionaryGone(before.at()); } }

Options::Options(void *kind) : ok(kind && N.device && N.prefsNew && N.prefsGone) {
    if (!ok) return;
    N.prefsNew(prefs.at(), N.device(), false); *(void **)prefs.at() = (char *)kind + 2 * sizeof(void *);     // as the constructors of its kinds do
}
Options::~Options() { if (ok) N.prefsGone(prefs.at()); }

static QString container(int n, int m) { return QString("span#kobo\\.%1\\.%2").arg(n).arg(m); }
Place::Place(const QString &book, const QString &file, int n, int m, int offset, int n2, int m2, int offset2) {
    N.markNew(mark.at()); void *k = mark.at(); N.nameMark(k, QString("atril"));           // without a name it doesn't move within a chapter
    N.setMarkBook(k, book); N.setMarkFile(k, file); N.setMarkStart(k, container(n, m)); N.setMarkStartChild(k, -99); N.setMarkStartAt(k, offset);
    N.setMarkEnd(k, container(n2 ? n2 : n, n2 ? m2 : m)); N.setMarkEndChild(k, -99); N.setMarkEndAt(k, n2 ? offset2 : offset);
    if (n2 && N.setMarkOrigin) N.setMarkOrigin(k, 1);       // something found, not something he marked: that is how it can be taken away
}
bool keepMark(const Kept &k) {
    if (!N.saveMark || !N.setMarkText || !N.setMarkKind || !N.setMarkMade || !N.setMarkChanged || !N.setMarkUser) return false;
    Mark mark; N.markNew(mark.at()); void *i = mark.at(); N.nameMark(i, k.id); N.setMarkBook(i, k.book); N.setMarkFile(i, k.file); N.setMarkUser(i, k.user);
    N.setMarkStart(i, container(k.n, k.m)); N.setMarkStartChild(i, -99); N.setMarkStartAt(i, k.at); N.setMarkEnd(i, container(k.n2, k.m2)); N.setMarkEndChild(i, -99); N.setMarkEndAt(i, k.at2);
    N.setMarkText(i, k.text); if (!k.note.isEmpty() && N.setMarkNote) N.setMarkNote(i, k.note); N.setMarkKind(i, QString(k.note.isEmpty() ? "highlight" : "note")); N.setMarkMade(i, k.made); N.setMarkChanged(i, k.made);
    if (N.setMarkProgress) N.setMarkProgress(i, k.progress); if (N.setMarkColor) N.setMarkColor(i, 4);       // the grey of a screen without colours
    bool ok = N.saveMark(i, QString()); if (N.markGone) N.markGone(i); return ok;
}
bool dropMark(const QString &id) {
    if (!N.markNamed || !N.markName || !N.deleteMark || !N.device) return false;
    Mark mark; N.markNamed(mark.at(), id, QString(), false); bool some = !N.markName(mark.at()).compare(id, Qt::CaseInsensitive); if (some) N.deleteMark(mark.at(), N.device());
    if (N.markGone) N.markGone(mark.at()); return some;
}

static QMutex guard; static QHash<QString, QStringList> theirs;       // Nickel may ask from another of its threads
void brought(const QVariantMap &names) { QHash<QString, QStringList> l; foreach (const QString &book, names.keys()) l[book] = names[book].toStringList(); QMutexLocker lock(&guard); theirs = l; }
static QStringList broughtTo(const QString &book) { QMutexLocker lock(&guard); return theirs.value(book); }

void leaveOut(void *marks) {
    QSet<QString> out; { QMutexLocker lock(&guard); foreach (const QStringList &l, theirs) out += l.toSet(); }
    QVector<WithBrought::Slot> &l = *static_cast<QVector<WithBrought::Slot> *>(marks); int had = l.size(); if (out.isEmpty() || !N.markName || !N.markGone) return;
    for (int i = had - 1; i >= 0; i--) if (out.contains(N.markName(&l.at(i)))) { N.markGone(&l[i]); l.remove(i); }
    if (l.size() < had) log("%d marks of the other devices stay out of Kobo's cloud", had - l.size());
}
WithBrought::WithBrought(const void *marks, const QString &book) : all(*static_cast<const QVector<Slot> *>(marks)) {
    if (N.markNew && N.nameMark && N.markGone) foreach (const QString &id, broughtTo(book)) { Slot s; N.markNew(&s); N.nameMark(&s, id); own << s; }
    if (!own.isEmpty()) all += own;
}
WithBrought::~WithBrought() { for (int i = 0; i < own.size(); i++) N.markGone(&own[i]); }

void redrawMarks() { QWidget *r = reading(); QObject *its = reader(); if (r && its && N.viewVolume && N.marksChanged) N.marksChanged(its, N.viewVolume(r)); }

bool here(QString *file, int *n, int *m, int *offset) {
    QWidget *r = reading(); if (!r || !N.here || !N.markPath) return false;
    Mark k; N.here(k.at(), r); *file = N.markFile(k.at()); QStringList p = QString(N.markPath(k.at())).remove('\\').section("kobo.", 1).split('.'); *offset = N.markOffset(k.at());
    if (N.markGone) N.markGone(k.at());
    *n = p.value(0).toInt(); *m = qMax(1, p.value(1).toInt()); return *n > 0;
}

// As QSignalSpy does it: a receiver with one method more than QObject's, connected by number. Some signals come from Nickel's
// other threads (its sync): those are heard a moment later, in the one that draws, and without their arguments.
class Listener : public QObject {
public:
    Listener(QObject *from, const Heard &act) : QObject(from), act(act) {}
    int qt_metacall(QMetaObject::Call call, int id, void **args) {
        id = QObject::qt_metacall(call, id, args);
        if (id < 0 || call != QMetaObject::InvokeMetaMethod) return id;
        if (id == 0) { if (QThread::currentThread() != thread()) QCoreApplication::postEvent(this, new QEvent(QEvent::User)); else { Heard a = act; a(args); } }
        return id - 1;
    }
    void customEvent(QEvent *) { Heard a = act; a(0); }
    Heard act;
};
bool listen(QObject *from, const char *signal, const Heard &act) {
    if (!from) return false;
    int i = from->metaObject()->indexOfSignal(QMetaObject::normalizedSignature(signal));
    if (i < 0) { log("no signal %s in %s", signal, from->metaObject()->className()); return false; }
    Listener *l = new Listener(from, act);
    return QMetaObject::connect(from, i, l, QObject::staticMetaObject.methodCount(), Qt::DirectConnection, 0);
}

void log(const char *format, ...) {
    char s[230]; va_list a; va_start(a, format); vsnprintf(s, sizeof s, format, a); va_end(a); nh_log("%s", s);
    // To look into something: a file with this name, made by hand, collects what the add-on says.
    static const char *FILE_NAME = "/mnt/onboard/.adds/atril/log";
    if (access(FILE_NAME, W_OK)) return;
    if (FILE *f = fopen(FILE_NAME, "a")) { struct timeval t; gettimeofday(&t, 0); char d[24]; strftime(d, sizeof d, "%F %T", localtime(&t.tv_sec)); fprintf(f, "%s.%03d %s\n", d, int(t.tv_usec / 1000), s); fclose(f); }
}

}
