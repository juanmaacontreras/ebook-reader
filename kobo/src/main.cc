// The add-on's door into Nickel: NickelHook loads us with it (as if we were a plugin for pictures) and changes the calls
// listed here. If Nickel dies in its first seconds, NickelHook takes us out by itself.
#include <QApplication>
#include <QEvent>
#include <QLayout>
#include <QUrl>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include "../NickelHook/NickelHook.h"
#include "app/app.h"
#include "app/library.h"
#include "app/store.h"
#include "nickel/nickel.h"
#include "ui/strings.h"

static const char *const STOCK = "/mnt/onboard/.adds/atril/stock";     // he asked for Kobo's own interface
// Each start leaves a letter here and takes them all away after its first minute, or when it is turned off in order: three
// starts that died young, and Kobo's own interface is what shows, until "Atril" is touched in its "Más".
static const char *const STARTS = "/mnt/onboard/.adds/atril/starts";
static bool trusted() {
    struct stat s; if (!stat(STARTS, &s) && s.st_size >= 3) { nickel::log("three starts went wrong: Kobo's own interface stays"); return false; }
    if (FILE *f = fopen(STARTS, "a")) { fputc('x', f); fclose(f); }
    return true;
}

// Nickel's window appears a while after its start.
class Waiter : public QObject {
public:
    bool eventFilter(QObject *o, QEvent *e) {
        if (e->type() == QEvent::Show && !App::it && nickel::is(o, "MainWindowView")) { qApp->removeEventFilter(this); deleteLater(); new App(static_cast<QWidget *>(o)); later(App::it, 60000, []() { unlink(STARTS); }); }
        return false;
    }
};

// While that one is on, its "Más" has one more line: the way back to ours.
static void wayBack(QWidget *more) {
    QWidget *box = more->findChild<QWidget *>("moreContainer"); if (!box || !box->layout() || !nickel::N.rowNew || !nickel::N.restart) return;
    void *room = ::operator new(256); memset(room, 0, 256); nickel::N.rowNew(room, box); QWidget *row = static_cast<QWidget *>(room);
    QImage im(70, 70, QImage::Format_ARGB32); im.fill(0); { ui::Canvas c(&im, ui::LIGHT, 2); c.icon("book", 5.5, 5.5, 24, ui::Text); }
    row->setObjectName("atrilButton"); row->setProperty("text", say::atril()); row->setProperty("pixmap", QPixmap::fromImage(im)); box->layout()->addWidget(row);
    nickel::listen(row, "tapped()", [](void **) { unlink(STOCK); unlink(STARTS); nickel::N.restart(nickel::N.power()); });
}

static int init() {
    if (!nickel::lookUp()) { nh_log("this version of Kobo's program isn't known: its own interface stays"); return 0; }
    nickel::noteDeaths("/mnt/onboard/.adds/atril/crash"); nickel::brought(store::get("theirs").toMap());
    if (access(STOCK, F_OK) && trusted()) qApp->installEventFilter(new Waiter);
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
HOOK(void, navigateToURL, (QWidget *view, const QUrl &to)) { if (App::it) App::it->webTouched(to.toString()); else real_navigateToURL(view, to); }
HOOK(void, startSelection, (QObject *selection, const void *gesture)) { if (!App::it || !nickel::N.fingerAt || !App::it->pictureHeld(nickel::N.fingerAt(gesture))) real_startSelection(selection, gesture); }
HOOK(void, zoomImageAtPoint, (QObject *reader, const QPoint &at)) { if (!App::it || !App::it->pictureHeld(at)) real_zoomImageAtPoint(reader, at); }
HOOK(void, showEndOfBookView, (QWidget *view)) { if (App::it) App::it->ended(); else real_showEndOfBookView(view); }
// A book past its 90 % was closed: Kobo would ask whether it is finished. Ours does.
HOOK(bool, askFinished, (const void *volume)) { if (!App::it) return real_askFinished(volume); App::it->ended(true); return false; }
// Two fingers on the page don't change the letters: "Letra" does.
HOOK(void, processPinch, (QWidget *view, void *gesture)) { if (!App::it) real_processPinch(view, gesture); }
// The Kobo goes to sleep, off or runs out of battery: our screen goes over the one it shows for that.
HOOK(void, showSleepView, (QObject *power)) { if (App::it) App::it->keepPlace(); real_showSleepView(power); if (App::it) App::it->rests(App::Asleep); }
HOOK(void, showPowerOffView, (QObject *power)) { if (App::it) App::it->keepPlace(); real_showPowerOffView(power); unlink(STARTS); if (App::it) App::it->rests(App::Off); }
HOOK(void, showBatteryLowView, (QObject *power)) { if (App::it) App::it->keepPlace(); real_showBatteryLowView(power); if (App::it) App::it->rests(App::Empty); }
// A cable to a PC: one keeps on reading, and the files are lent only if asked.
HOOK(void, doPluggedConnection, (QObject *plug)) { if (App::it) App::it->plugged(true); else real_doPluggedConnection(plug); }
// Its windows with nothing but an OK.
HOOK(QWidget *, okDialog, ()) { QWidget *d = real_okDialog(); if (App::it) App::it->tells(d); return d; }
HOOK(QWidget *, showOKDialog, (const QString &title, const QString &text)) { QWidget *d = real_showOKDialog(title, text); if (App::it) App::it->tells(d); return d; }
HOOK(QWidget *, showErrorDialog, (const QString &title, const QString &text)) { QWidget *d = real_showErrorDialog(title, text); if (App::it) App::it->tells(d); return d; }
// Kobo saw that the open book went on elsewhere, and asks whether to go there: Atril knows better.
HOOK(QWidget *, showNewReadBookmarkDialog, ()) { QWidget *d = real_showNewReadBookmarkDialog(); if (App::it) App::it->resumes(d); return d; }
// Kobo's own reminders and its search for a new version of itself: ours is made for the one that is here.
HOOK(void, toast, (QObject *window, const QString &title, const QString &text, int ms)) { if (App::it) nickel::log("Kobo says: %s. %s", qPrintable(title), qPrintable(text)); else real_toast(window, title, text, ms); }
HOOK(void, maybeRemindWifi, (const void *since)) { if (!App::it) real_maybeRemindWifi(since); }
HOOK(void, addUpgradeCheck, (QObject *client, bool a, int b)) { if (!App::it) real_addUpgradeCheck(client, a, b); }
// Kobo's own cloud of marks asks which ones to send, and which to take off. Also while its interface is on (nickel.h, `brought`).
HOOK(void, marksToSend, (void *marks, const void *device, const QString &book)) { real_marksToSend(marks, device, book); nickel::leaveOut(marks); }
HOOK(void, dropOtherMarks, (const QString &book, const void *marks, const void *device)) { nickel::WithBrought all(marks, book); real_dropOtherMarks(book, all.at(), device); }
// Kobo takes a finished book for one being read as soon as it is opened, and from then on it keeps its place. It stays finished, wherever it
// is left: that changes only by hand, held on the shelf or in Atril, and neither comes through here.
HOOK(bool, readStatus, (QObject *volumes, const QString &book, int state, const void *device)) { return (App::it && state == ui::Reading && library::finished(book)) || real_readStatus(volumes, book, state, device); }
HOOK(void, moreView, (QWidget *view, QWidget *parent)) { real_moreView(view, parent); if (!App::it) wayBack(view); }

#define TAKE(name, symbol) { symbol, "atril_" #name, "libnickel.so.1.0.0", (void **)&real_##name, #name, true }
static struct nh_hook hooks[] = {
    TAKE(openFooterMenu, "_ZN11ReadingView14openFooterMenuE13QLatin1String"),
    TAKE(handleDogEarTap, "_ZN11ReadingView15handleDogEarTapERK6QPoint"),
    TAKE(inlineDefinitionResults, "_ZN20InlineDictionaryView23inlineDefinitionResultsERK7QStringS2_RK10Dictionary"),
    TAKE(showSelectionMenu, "_ZN19SelectionController17showSelectionMenuEv"),
    TAKE(showFootnoteDialog, "_ZN11ReadingView18showFootnoteDialogERK8Bookmark"),
    TAKE(followLink, "_ZN11ReadingView10followLinkERK8Bookmark"),
    TAKE(navigateToURL, "_ZN11ReadingView13navigateToURLERK4QUrl"),
    TAKE(startSelection, "_ZN19SelectionController14startSelectionEP10TapGesture"),
    TAKE(zoomImageAtPoint, "_ZN15KepubBookReader16zoomImageAtPointERK6QPoint"),
    TAKE(showEndOfBookView, "_ZN11ReadingView17showEndOfBookViewEv"),
    TAKE(askFinished, "_ZN31FinishedReadingDialogController9maybeShowERK6Volume"),
    TAKE(processPinch, "_ZN11ReadingView12processPinchEP12PinchGesture"),
    TAKE(showSleepView, "_ZN22N3PowerWorkflowManager13showSleepViewEv"),
    TAKE(showPowerOffView, "_ZN22N3PowerWorkflowManager16showPowerOffViewEv"),
    TAKE(showBatteryLowView, "_ZN22N3PowerWorkflowManager18showBatteryLowViewEv"),
    TAKE(doPluggedConnection, "_ZN19PlugWorkflowManager19doPluggedConnectionEv"),
    TAKE(okDialog, "_ZN25ConfirmationDialogFactory11getOKDialogEv"),
    TAKE(showOKDialog, "_ZN25ConfirmationDialogFactory12showOKDialogERK7QStringS2_"),
    TAKE(showErrorDialog, "_ZN25ConfirmationDialogFactory15showErrorDialogERK7QStringS2_"),
    TAKE(showNewReadBookmarkDialog, "_ZN25ConfirmationDialogFactory25showNewReadBookmarkDialogEv"),
    TAKE(toast, "_ZN20MainWindowController5toastERK7QStringS2_i"),
    TAKE(maybeRemindWifi, "_ZN18WifiReminderDialog9maybeShowERK9QDateTime"),
    TAKE(addUpgradeCheck, "_ZN10SyncClient15addUpgradeCheckEbi"),
    TAKE(marksToSend, "_ZN15BookmarkManager29retrieveAnnotationSyncUpdatesERK6DeviceRK7QString"),
    TAKE(dropOtherMarks, "_ZN15BookmarkManager21removeStaleByVolumeIdERK7QStringRK7QVectorI8BookmarkERK6Device"),
    TAKE(readStatus, "_ZN13VolumeManager19updateReadingStatusERK7QString13ReadingStatusRK6Device"),
    TAKE(moreView, "_ZN8MoreViewC1EP7QWidget"),
    { 0, 0, 0, 0, 0, false }
};
static struct nh_dlsym symbols[] = { { 0, 0, 0, false } };
static struct nh_info info = { "Atril", "Atril's own interface", "/mnt/onboard/.adds/atril/uninstall", 0, 3 };

extern "C" __attribute__((visibility("default"))) struct nh NickelHook;
struct nh NickelHook = { init, &info, hooks, symbols, 0 };
