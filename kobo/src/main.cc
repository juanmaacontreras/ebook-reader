// The add-on's door into Nickel: NickelHook loads us with it (as if we were a plugin for pictures) and changes the calls
// listed here. If Nickel dies in its first seconds, NickelHook takes us out by itself.
#include <QApplication>
#include <QEvent>
#include <unistd.h>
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
    nickel::noteDeaths("/mnt/onboard/.adds/atril/crash");
    if (access("/mnt/onboard/.adds/atril/stock", F_OK)) qApp->installEventFilter(new Waiter);         // he asked for Kobo's own interface
    return 0;
}

#define HOOK(ret, name, args) static ret (*real_##name) args; extern "C" __attribute__((visibility("default"))) ret atril_##name args
// The middle of the page was touched, or a finger went up from the bottom (`how`, a text by its length and its letters).
HOOK(void, openFooterMenu, (QWidget *view, int length, const char *how)) { if (App::it) App::it->barAsked(); else real_openFooterMenu(view, length, how); }
// The page's corner folds no more: it is one more place to turn the page.
HOOK(bool, handleDogEarTap, (QWidget *view, const void *at)) { return App::it ? false : real_handleDogEarTap(view, at); }
// A word or a phrase was chosen: Kobo's dictionary says what it means, and we show it.
HOOK(void, inlineDefinitionResults, (QObject *view, const QString &word, const QString &html, const void *dictionary)) { if (App::it) App::it->defined(word, html); real_inlineDefinitionResults(view, word, html, dictionary); }
HOOK(void, showSelectionMenu, (QObject *selection)) { if (App::it) App::it->chosen(selection); else real_showSelectionMenu(selection); }
// What touching the page finds: a note, a link, a picture, the end.
HOOK(void, followLink, (QWidget *view, const void *mark)) { if (!App::it || App::it->linkTouched(mark)) real_followLink(view, mark); }
HOOK(void, showFootnoteDialog, (QWidget *view, const void *mark)) { if (App::it) atril_followLink(view, mark); else real_showFootnoteDialog(view, mark); }
HOOK(void, startSelection, (QObject *selection, const void *gesture)) { if (!App::it || !nickel::N.fingerAt || !App::it->pictureHeld(nickel::N.fingerAt(gesture))) real_startSelection(selection, gesture); }
HOOK(void, zoomImageAtPoint, (QObject *reader, const QPoint &at)) { if (!App::it || !App::it->pictureHeld(at)) real_zoomImageAtPoint(reader, at); }
HOOK(void, showEndOfBookView, (QWidget *view)) { if (App::it) App::it->ended(); else real_showEndOfBookView(view); }
// Two fingers on the page don't change the letters: "Letra" does.
HOOK(void, processPinch, (QWidget *view, void *gesture)) { if (!App::it) real_processPinch(view, gesture); }
// The Kobo goes to sleep, off or runs out of battery: our screen goes over the one it shows for that.
HOOK(void, showSleepView, (QObject *power)) { real_showSleepView(power); if (App::it) App::it->rests(App::Asleep); }
HOOK(void, showPowerOffView, (QObject *power)) { real_showPowerOffView(power); if (App::it) App::it->rests(App::Off); }
HOOK(void, showBatteryLowView, (QObject *power)) { real_showBatteryLowView(power); if (App::it) App::it->rests(App::Empty); }
// A cable to a PC: one keeps on reading, and the files are lent only if asked.
HOOK(void, doPluggedConnection, (QObject *plug)) { if (App::it) App::it->plugged(true); else real_doPluggedConnection(plug); }
// Kobo's own reminders and its search for a new version of itself: ours is made for the one that is here.
HOOK(void, toast, (QObject *window, const QString &title, const QString &text, int ms)) { if (App::it) nickel::log("Kobo says: %s. %s", qPrintable(title), qPrintable(text)); else real_toast(window, title, text, ms); }
HOOK(void, maybeRemindWifi, (const void *since)) { if (!App::it) real_maybeRemindWifi(since); }
HOOK(void, addUpgradeCheck, (QObject *client, bool a, int b)) { if (!App::it) real_addUpgradeCheck(client, a, b); }

#define TAKE(name, symbol) { symbol, "atril_" #name, "libnickel.so.1.0.0", (void **)&real_##name, #name, true }
static struct nh_hook hooks[] = {
    TAKE(openFooterMenu, "_ZN11ReadingView14openFooterMenuE13QLatin1String"),
    TAKE(handleDogEarTap, "_ZN11ReadingView15handleDogEarTapERK6QPoint"),
    TAKE(inlineDefinitionResults, "_ZN20InlineDictionaryView23inlineDefinitionResultsERK7QStringS2_RK10Dictionary"),
    TAKE(showSelectionMenu, "_ZN19SelectionController17showSelectionMenuEv"),
    TAKE(showFootnoteDialog, "_ZN11ReadingView18showFootnoteDialogERK8Bookmark"),
    TAKE(followLink, "_ZN11ReadingView10followLinkERK8Bookmark"),
    TAKE(startSelection, "_ZN19SelectionController14startSelectionEP10TapGesture"),
    TAKE(zoomImageAtPoint, "_ZN15KepubBookReader16zoomImageAtPointERK6QPoint"),
    TAKE(showEndOfBookView, "_ZN11ReadingView17showEndOfBookViewEv"),
    TAKE(processPinch, "_ZN11ReadingView12processPinchEP12PinchGesture"),
    TAKE(showSleepView, "_ZN22N3PowerWorkflowManager13showSleepViewEv"),
    TAKE(showPowerOffView, "_ZN22N3PowerWorkflowManager16showPowerOffViewEv"),
    TAKE(showBatteryLowView, "_ZN22N3PowerWorkflowManager18showBatteryLowViewEv"),
    TAKE(doPluggedConnection, "_ZN19PlugWorkflowManager19doPluggedConnectionEv"),
    TAKE(toast, "_ZN20MainWindowController5toastERK7QStringS2_i"),
    TAKE(maybeRemindWifi, "_ZN18WifiReminderDialog9maybeShowERK9QDateTime"),
    TAKE(addUpgradeCheck, "_ZN10SyncClient15addUpgradeCheckEbi"),
    { 0, 0, 0, 0, 0, false }
};
static struct nh_dlsym symbols[] = { { 0, 0, 0, false } };
static struct nh_info info = { "Atril", "Atril's own interface", "/mnt/onboard/.adds/atril/uninstall", 0, 10 };

extern "C" __attribute__((visibility("default"))) struct nh NickelHook;
struct nh NickelHook = { init, &info, hooks, symbols, 0 };
