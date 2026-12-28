// The settings, the networks, and the way back to Kobo's own interface.
#include <QApplication>
#include <QFile>
#include <QTime>
#include <sys/statvfs.h>
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "store.h"

using namespace ui;
using nickel::N;

static QString freeSpace() {
    struct statvfs s; if (statvfs("/mnt/onboard", &s)) return QString();
    double b = double(s.f_bavail) * s.f_frsize; return b >= 1e9 ? QString("%1 GB").arg(qRound(b / 1e9)) : QString("%1 MB").arg(qRound(b / 1e6));
}

// --- the look --------------------------------------------------------------------------------------------------------------

// "Auto" is dark at night. The page has its own dark in Kobo's settings: both go together.
void App::applyTheme() {
    int theme = store::get("theme").toInt(), h = QTime::currentTime().hour(); bool dark = theme == 1 || (theme == 2 && (h >= 20 || h < 7));
    Panel::look = dark ? DARK : LIGHT;
    nickel::Options o(N.readingPrefs); if (!o.at() || !N.dark || !N.setDark || N.dark(o.at()) == dark) return;
    N.setDark(o.at(), dark); if (book && N.darkChanged) N.darkChanged(book);
}

// --- the settings ----------------------------------------------------------------------------------------------------------

// Kobo counts the warmth as the temperature of the light: the lower, the warmer.
qreal App::warmth() const { int a = N.minWarmth(lamp), b = N.maxWarmth(lamp); return b > a ? qBound<qreal>(0, qreal(b - N.warmth(lamp)) / (b - a), 1) : 0; }

void App::showSettings() {
    where = SETTINGS; set = Settings(); set.back = [this]() { showShelf(false); };
    set.light = light(); set.canWarm = lamp && N.warmth && N.minWarmth && N.maxWarmth && N.setWarmth && N.maxWarmth(lamp) > N.minWarmth(lamp);
    if (set.canWarm) { set.warmth = warmth(); nickel::Options o(N.powerPrefs); set.autoWarm = o.at() && N.autoWarm && N.autoWarm(o.at()); }
    set.setLight = [this](qreal at, bool done) { set.light = at; setLight(at, done); base->redraw(); };
    set.setWarmth = [this](qreal at, bool done) {
        int a = N.minWarmth(lamp), b = N.maxWarmth(lamp), t = b - qRound(at * (b - a)); set.warmth = at; N.setWarmth(lamp, t, true, 0); base->redraw();
        if (done && N.saveWarmth) { nickel::Options o(N.powerPrefs); if (o.at()) N.saveWarmth(o.at(), t); }
    };
    set.toggleWarm = [this]() {
        nickel::Options o(N.powerPrefs); if (!o.at() || !N.setAutoWarm) return;
        set.autoWarm = !set.autoWarm; N.setAutoWarm(o.at(), set.autoWarm);
        if (set.autoWarm && N.warmByHour) foreach (QObject *b, qApp->findChildren<QObject *>()) if (nickel::is(b, "BedtimeManager")) N.warmByHour(b);       // what this hour asks for, now
        set.warmth = warmth(); base->redraw();
    };
    set.setTheme = [this](int i) { if (i == set.theme) return; store::set("theme", i); set.theme = i; applyTheme(); base->redraw(true); };
    set.theme = store::get("theme").toInt(); set.wifi = [this]() { showNetworks(); }; set.syncNow = [this]() { syncNow(); }; set.stock = [this]() { askStock(); };
    fillSettings(); base->outside = Act(); base->show([this](Canvas &c) { ui::settings(c, set); });
}

void App::fillSettings() {
    set.network = nickel::wifiOn() ? nickel::networkNow() : say::off();
    QDateTime last; { nickel::Options o(N.appPrefs); if (o.at() && N.lastSync) last = N.lastSync(o.at()); }
    set.sync = syncing ? say::syncing() : syncFailed ? say::offline() : last.isValid() ? say::upToDate(qMax(0, int(last.secsTo(QDateTime::currentDateTime()) / 60))) : say::never();
    set.about = say::about(status().battery, freeSpace(), VERSION);
}

void App::syncNow() {
    if (syncing || !N.syncer || !N.sync) return;
    if (!nickel::wifiOn()) { showNetworks(); return; }     // there is nothing to sync with
    syncing = true; syncFailed = false; settingsChanged(); N.sync(N.syncer()); talk(true);
}

void App::settingsChanged() { if (!ours || base->outside) return; if (where == SETTINGS) { fillSettings(); base->redraw(); } else if (where == NETWORKS) drawNetworks(); }

void App::listenToKobo() {
    QObject *w = N.wireless ? N.wireless() : 0, *i = N.internet ? N.internet() : 0, *s = N.syncer ? N.syncer() : 0;
    static const char *const CHANGES[] = { "scanningFinished()", "networkConnected()", "networkDisconnected()", "wifiEnabled(bool)" };
    // A Wi-Fi that came back by itself is just connected: Kobo says that there is internet only when something asked it to connect.
    for (int k = 0; k < 4; k++) nickel::listen(w, CHANGES[k], [this, k](void **) { if (!k) searched = true; later(this, 0, [this]() { settingsChanged(); }); if (k == 1) { tries = 3; later(this, 300, [this]() { talk(pending()); }); } });
    nickel::listen(i, "internetIsAccessible()", [this](void **) { joined(true); later(this, 500, [this]() { talk(); }); });
    nickel::listen(i, "joinFailed()", [this](void **) { joined(false); });
    nickel::listen(i, "connectingFailed()", [this](void **) { joined(false); });
    nickel::listen(w, "networkFailedToConnect()", [this](void **) { joined(false); });
    nickel::listen(s, "syncStarted(SyncState::SyncType)", [this](void **) { syncing = true; syncFailed = false; later(this, 0, [this]() { settingsChanged(); }); });
    nickel::listen(s, "finished()", [this](void **) {
        later(this, 0, [this]() {
            nickel::Options o(N.appPrefs); QDateTime last = o.at() && N.lastSync ? N.lastSync(o.at()) : QDateTime(); syncing = false;
            syncFailed = !last.isValid() || last.secsTo(QDateTime::currentDateTime()) > 120; settingsChanged(); libraryChanged();
            if (!bringing.isEmpty() && !syncFailed) store::set("library", bringing);
            bringing.clear();
        });
    });
}

// --- the networks ----------------------------------------------------------------------------------------------------------

void App::showNetworks() {
    where = NETWORKS; joining.clear(); searched = false; nets = Wifi(); nets.back = [this]() { showSettings(); };
    nets.toggle = [this]() { bool on = !nickel::wifiOn(); joining.clear(); searched = false; nickel::setWifi(on); if (on) nickel::findNetworks(); drawNetworks(); };
    nets.join = [this](const Network &n) {
        if (n.connected || !joining.isEmpty()) return;
        if (n.locked) showKey(n.name, QString()); else { joining = n.name; keyed = false; drawNetworks(); if (!nickel::join(n.name)) joined(false); }
    };
    drawNetworks(); if (nickel::wifiOn()) nickel::findNetworks();
}

void App::drawNetworks() {
    where = NETWORKS; nets.on = nickel::wifiOn(); nets.networks.clear();
    if (nets.on) foreach (const nickel::Network &n, nickel::networks()) {
        Network u; u.name = n.name; u.bars = n.bars; u.locked = n.locked; u.connected = n.now; if (n.name == joining) { u.note = say::connecting(); u.connected = false; } nets.networks << u;
    }
    nets.note = searched ? say::noNetworks() : say::wifiSearching(); base->outside = Act(); base->show([this](Canvas &c) { ui::wifi(c, nets); });
}

// The end of joining a network. One with a lock that didn't let us in asks for its key again.
void App::joined(bool well) {
    if (joining.isEmpty()) { later(this, 0, [this]() { if (syncing && N.syncing && !N.syncing(N.syncer())) { syncing = false; syncFailed = true; } settingsChanged(); }); return; }
    QString name = joining; joining.clear(); bool locked = keyed; foreach (const nickel::Network &n, nickel::networks()) if (n.name == name && (n.known || n.locked)) locked = true;
    later(this, 0, [this, name, well, locked]() { if (!ours || where != NETWORKS) return; if (well || !locked) drawNetworks(); else showKey(name, say::wrongKey()); });
}

void App::showKey(const QString &name, const QString &problem) {
    bool asks = false; foreach (const nickel::Network &n, nickel::networks()) if (n.name == name) asks = n.wantsUser;
    if (problem.isEmpty()) { person.clear(); secret.clear(); }                // wrong ones stay, to correct them
    writeKey(name, problem, asks, asks);
}
// Some networks, like those of a university, ask who one is first.
void App::writeKey(const QString &name, const QString &problem, bool asks, bool user) {
    where = KEY; QString *s = user ? &person : &secret;
    keys = Keys(); keys.set = Keys::Password; keys.done = user ? say::next() : say::connect();
    Act back = [this, name, problem, asks, user]() { if (asks && !user) { writeKey(name, problem, asks, true); return; } secret.clear(); drawNetworks(); };
    Act draw = [this, name, problem, user, s, back]() { base->show([this, name, problem, user, s, back](Canvas &c) { ui::password(c, name, *s, problem, keys, back, user); }); };
    keys.type = [this, s, draw](QString k) { *s += keys.upper ? k.toUpper() : k; keys.upper = false; draw(); }; keys.erase = [s, draw]() { s->chop(1); draw(); };
    keys.shift = [this, draw]() { keys.upper = !keys.upper; draw(); }; keys.other = [this, draw]() { keys.set = keys.set == Keys::Password ? Keys::PasswordMore : Keys::Password; draw(); };
    keys.enter = [this, name, problem, asks, user, s]() {
        if (s->isEmpty()) return;
        if (user) { writeKey(name, problem, asks, false); return; }
        joining = name; keyed = true; drawNetworks(); if (!nickel::join(name, secret, person)) joined(false);
    };
    base->outside = Act(); draw();
}

// --- Kobo's own interface --------------------------------------------------------------------------------------------------

// The file is what the next start looks at (main.cc). Taking it away, from "Más" in Kobo's, brings ours back.
void App::askStock() {
    Act away = [this]() { showSettings(); }; base->outside = away;
    base->show([this](Canvas &c) { ui::settings(c, set); }, [away](Canvas &c) {
        Ask a; a.question = say::toStock(); a.text = say::toStockText(); a.no = say::cancel(); a.yes = say::restart(); a.onNo = away;
        a.onYes = []() { QFile f(library::OURS + "/stock"); if (f.open(QIODevice::WriteOnly)) f.close(); if (N.power && N.restart) N.restart(N.power()); }; return ask(c, a);
    });
}
