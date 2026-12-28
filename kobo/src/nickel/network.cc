// Networks, by Kobo's own functions.
#include <algorithm>
#include <cmath>
#include "nickel.h"

namespace nickel {

bool wifiOn() { return N.internet && N.airplane && !N.airplane(N.internet()); }
void setWifi(bool on) { if (N.internet && N.setAirplane) N.setAirplane(N.internet(), !on); }
void findNetworks() { if (N.internet && N.scan) N.scan(N.internet(), false); }

static int barsOf(const void *net) { return qBound(1, int(std::ceil(N.netQuality(net) * 4)), 4); }
static bool ready() { return N.wireless && N.wirelessUp && N.netNow && N.netNull && N.netName && N.netGone && N.netQuality && N.wirelessUp(N.wireless()); }

// Asking which one is in use makes Nickel ask the service that keeps the connection: only while the antenna is on.
static bool now(QString *name, int *bars) {
    if (!ready()) return false;
    Net n; N.netNow(n.at(), N.wireless()); bool some = !N.netNull(n.at());
    if (some) { *name = N.netName(n.at()); *bars = barsOf(n.at()); }
    N.netGone(n.at()); return some;
}
QString networkNow() { QString s; int b; now(&s, &b); return s; }
int bars() { QString s; int b = 0; return now(&s, &b) ? b : 0; }

static bool sooner(const Network &a, const Network &b) { return a.now != b.now ? a.now : a.bars > b.bars; }
QVector<Network> networks() {
    QVector<Network> l; if (!ready() || !N.netsKnown || !N.netsOther || !N.netLocked) return l;
    QString in = networkNow(); const QVector<Net> *lists[] = { &N.netsKnown(N.wireless()), &N.netsOther(N.wireless()) };
    for (int k = 0; k < 2; k++) for (int i = 0; i < lists[k]->size(); i++) {
        const void *n = &lists[k]->at(i); Network x; x.name = N.netName(n); x.bars = barsOf(n); x.known = !k; x.locked = k && N.netLocked(n); x.wantsUser = x.locked && N.netWantsUser && N.netWantsUser(n); x.now = x.name == in;
        bool seen = x.name.isEmpty(); foreach (const Network &o, l) seen = seen || o.name == x.name;       // a house with two boxes is one network
        if (!seen) l << x;
    }
    std::stable_sort(l.begin(), l.end(), sooner); return l;
}

bool join(const QString &name, const QString &key, const QString &user) {
    if (!ready() || !N.netsKnown || !N.netsOther || !N.join) return false;
    const void *net = 0; const QVector<Net> *lists[] = { &N.netsKnown(N.wireless()), &N.netsOther(N.wireless()) };
    for (int k = 0; k < 2 && !net; k++) for (int i = 0; i < lists[k]->size() && !net; i++) if (N.netName(&lists[k]->at(i)) == name) net = &lists[k]->at(i);
    if (!net) return false;
    if (key.isEmpty()) { N.join(N.internet(), net, false); return true; }
    if (!N.netKeyed || !N.netSaved || !N.netForget || !N.netWep) return false;
    // Each kind of lock takes the key in its own place, and one in the old kind's place makes it that kind.
    QString no; bool old = N.netWep(net), asks = !user.isEmpty(); Net with, was; N.netKeyed(with.at(), net, old || asks ? no : key, old ? key : no, asks ? user : no, asks ? key : no);
    N.netSaved(was.at(), N.wireless(), name); if (!N.netNull(was.at())) N.netForget(N.wireless(), was.at());
    N.netGone(was.at()); N.join(N.internet(), with.at(), false); N.netGone(with.at()); return true;
}

}
