// The add-on's door into Nickel: NickelHook loads us with it (as if we were a plugin for pictures) and changes the calls
// listed here. If Nickel dies in its first seconds, NickelHook takes us out by itself.
#include <QApplication>
#include <QEvent>
#include "../NickelHook/NickelHook.h"
#include "app/app.h"
#include "nickel/nickel.h"

// Nickel's window appears a while after its start.
class Waiter : public QObject {
public:
    bool eventFilter(QObject *o, QEvent *e) {
        if (e->type() == QEvent::Show && !App::it && nickel::is(o, "MainWindowView")) { qApp->removeEventFilter(this); deleteLater(); new App(static_cast<QWidget *>(o)); }
        return false;
    }
};

static int init() {
    if (!nickel::lookUp()) { nh_log("this version of Kobo's program isn't known: its own interface stays"); return 0; }
    qApp->installEventFilter(new Waiter); return 0;
}

#define HOOK(ret, name, args) static ret (*real_##name) args; extern "C" __attribute__((visibility("default"))) ret atril_##name args
HOOK(void, openReadingMenu, (QWidget *view)) { if (App::it) App::it->barAsked(); else real_openReadingMenu(view); }

#define TAKE(name, symbol) { symbol, "atril_" #name, "libnickel.so.1.0.0", (void **)&real_##name, #name, true }
static struct nh_hook hooks[] = {
    TAKE(openReadingMenu, "_ZN11ReadingView15openReadingMenuEv"),
    { 0, 0, 0, 0, 0, false }
};
static struct nh_dlsym symbols[] = { { 0, 0, 0, false } };
static struct nh_info info = { "Atril", "Atril's own interface", "/mnt/onboard/.adds/atril/uninstall", 0, 10 };

extern "C" __attribute__((visibility("default"))) struct nh NickelHook;
struct nh NickelHook = { init, &info, hooks, symbols, 0 };
