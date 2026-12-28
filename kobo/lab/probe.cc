// Only for the simulated Kobo: looks inside Nickel and makes things happen in it. Commands arrive in a file, answers leave in another.
//   tree | treeall             the widgets that show, or all           objs         every object, by class and name
//   battery N                  the battery says N %                    dialog TITLE|TEXT|YES[|NO]   one of Kobo's own questions
//   emit SINGLETON METHOD      a method or signal of one of its objects, by the mangled name of the function that gives it
//   peek CLASS OFFSET          the number that its widgets keep there, in hexadecimal (nickel.py calls -v tells the offsets)
//   call FUNCTION [SINGLETON]  a function, by its mangled name         metas        the signals and slots of the classes listed in metas.txt
#include <QtWidgets>
#include <QMetaObject>
#include <dlfcn.h>
#include <cxxabi.h>
#include <functional>
#include "NickelHook.h"
static const char *DIRP = "/mnt/onboard/.adds/probe";
static void tree(QWidget *w, int d, QTextStream &o, bool all) {
    if (!all && !w->isVisible()) return;
    QRect g(w->mapToGlobal(QPoint(0, 0)), w->size());
    o << QString(d * 2, ' ') << w->metaObject()->className() << " #" << w->objectName() << " " << g.width() << "x" << g.height() << "+" << g.x() << "+" << g.y()
      << (w->isVisible() ? "" : " hidden") << " @" << QString::number((quintptr)w, 16);
    for (int a = Qt::WA_KoboEpdScreenFlush; a <= Qt::WA_KoboDontFlushBackingStore; a++) if (w->testAttribute(Qt::WidgetAttribute(a))) o << " epd" << a;        // how it asks the e-ink to draw it
    if (QLabel *l = qobject_cast<QLabel *>(w)) if (!l->text().isEmpty()) o << " «" << l->text().left(60).replace("\n", "|") << "»";
    o << "\n";
    foreach (QObject *c, w->children()) if (QWidget *k = qobject_cast<QWidget *>(c)) if (!k->isWindow()) tree(k, d + 1, o, all);
}
static void meta(const QMetaObject *m, QTextStream &o) {
    o << "class " << m->className() << " : " << (m->superClass() ? m->superClass()->className() : "") << "\n";
    for (int i = m->propertyOffset(); i < m->propertyCount(); i++) o << "  P " << m->property(i).typeName() << " " << m->property(i).name() << "\n";
    for (int i = m->methodOffset(); i < m->methodCount(); i++) {
        QMetaMethod k = m->method(i);
        o << "  " << (k.methodType() == QMetaMethod::Signal ? "signal " : k.methodType() == QMetaMethod::Slot ? "slot   " : "method ") << k.typeName() << " " << k.methodSignature() << "\n";
    }
}
static QString run(const QString &line) {
    QString out; QTextStream o(&out);
    QStringList a = line.split(' ', QString::SkipEmptyParts);
    if (a.isEmpty()) return out;
    if (a[0] == "tree" || a[0] == "treeall") foreach (QWidget *w, QApplication::topLevelWidgets()) tree(w, 0, o, a[0] == "treeall");
    else if (a[0] == "metas") {
        QFile f(QString(DIRP) + "/metas.txt"); f.open(QIODevice::ReadOnly);
        foreach (QByteArray s, f.readAll().split('\n')) if (!s.isEmpty()) if (void *p = dlsym(RTLD_DEFAULT, s.constData())) meta((const QMetaObject *)p, o);
    } else if (a[0] == "objs") {  // every QObject reachable from the application and the windows
        QList<QObject *> l; l << qApp; foreach (QWidget *w, QApplication::topLevelWidgets()) l << w;
        for (int i = 0; i < l.size(); i++) { o << l[i]->metaObject()->className() << " #" << l[i]->objectName() << " @" << QString::number((quintptr)l[i], 16) << "\n"; l += l[i]->children(); }
    }
    else if (a[0] == "peek") { foreach (QWidget *w, QApplication::allWidgets()) if (a.value(1) == w->metaObject()->className()) o << *(const int *)((const char *)w + a.value(2).toInt(0, 16)) << "\n"; }
    else if (a[0] == "battery") { void *h = ((void *(*)())dlsym(RTLD_DEFAULT, "_ZN15HardwareFactory14sharedInstanceEv"))(); QMetaObject::invokeMethod((QObject *)h, "battery_level", Q_ARG(int, a.value(1).toInt())); o << "told\n"; }
    else if (a[0] == "emit") { void *h = ((void *(*)())dlsym(RTLD_DEFAULT, a.value(1).toLatin1()))(); o << QMetaObject::invokeMethod((QObject *)h, a.value(2).toLatin1()) << "\n"; }     // emit SINGLETON METHOD
    else if (a[0] == "call") { void *h = a.size() > 2 ? ((void *(*)())dlsym(RTLD_DEFAULT, a.value(2).toLatin1()))() : 0; void *f = dlsym(RTLD_DEFAULT, a[1].toLatin1()); if (f) ((void (*)(void *, int))f)(h, a.value(3).toInt()); o << (f ? "called\n" : "no such function\n"); }     // call FUNCTION [SINGLETON]
    else if (a[0] == "dialog") {
        QStringList t = line.mid(7).split('|'); typedef QDialog *(*Make)(QWidget *); typedef void (*Set)(QDialog *, const QString &);
        QDialog *d = ((Make)dlsym(RTLD_DEFAULT, "_ZN25ConfirmationDialogFactory21getConfirmationDialogEP7QWidget"))(0);
        ((Set)dlsym(RTLD_DEFAULT, "_ZN18ConfirmationDialog8setTitleERK7QString"))(d, t.value(0)); ((Set)dlsym(RTLD_DEFAULT, "_ZN18ConfirmationDialog7setTextERK7QString"))(d, t.value(1));
        ((Set)dlsym(RTLD_DEFAULT, "_ZN18ConfirmationDialog19setAcceptButtonTextERK7QString"))(d, t.value(2)); if (t.size() > 3) ((Set)dlsym(RTLD_DEFAULT, "_ZN18ConfirmationDialog19setRejectButtonTextERK7QString"))(d, t.value(3));
        QObject::connect(d, &QDialog::finished, [d](int r) { QFile f(QString(DIRP) + "/answer"); f.open(QIODevice::WriteOnly); f.write(QByteArray::number(r)); d->deleteLater(); }); d->open(); o << "opened\n";
    }
    o.flush(); return out;
}
struct Tick : QObject { bool event(QEvent *e) { if (e->type() == QEvent::Timer) go(); return QObject::event(e); }
    void go() {
        QFile f(QString(DIRP) + "/cmd"); if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
        QString c = QString::fromUtf8(f.readAll()); f.close(); f.remove(); QString r;
        foreach (QString l, c.split('\n')) r += run(l.trimmed());
        QFile t(QString(DIRP) + "/out.tmp"); t.open(QIODevice::WriteOnly); t.write(r.toUtf8()); t.close(); QFile::remove(QString(DIRP) + "/out"); t.rename(QString(DIRP) + "/out");
    } };
static int init() { QDir().mkpath(DIRP); Tick *t = new Tick; t->moveToThread(qApp->thread()); QMetaObject::invokeMethod(t, "objectName", Qt::QueuedConnection); 
    struct Start : QObject { Tick *t; bool event(QEvent *e) { if (e->type() == QEvent::User) { t->startTimer(100); deleteLater(); return true; } return QObject::event(e); } };
    Start *s = new Start; s->t = t; s->moveToThread(qApp->thread()); QCoreApplication::postEvent(s, new QEvent(QEvent::User)); return 0; }
static struct nh_info info = { "Probe", "", 0, 0, 1 };
static struct nh_hook hooks[] = { {0} };
static struct nh_dlsym syms[] = { {0} };
NickelHook(init, &info, hooks, syms, 0)
