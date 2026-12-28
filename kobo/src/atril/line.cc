#include "line.h"
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include "../nickel/nickel.h"

namespace atril {

// From Kobo's settings, by hand: they are its own, and QSettings would share them with it.
static QString door() {
    QFile f("/mnt/onboard/.kobo/Kobo/Kobo eReader.conf"); if (!f.open(QIODevice::ReadOnly)) return QString();
    bool in = false;
    foreach (const QByteArray &l, f.readAll().split('\n')) {
        QByteArray s = l.trimmed(); if (s.startsWith('[')) in = s == "[OneStoreServices]";
        else if (in && s.startsWith("api_endpoint=")) { QString u = QString::fromUtf8(s.mid(13)); if (u.startsWith('"')) u = u.mid(1, u.size() - 2); while (u.endsWith('/')) u.chop(1); return u.contains("/functions/v1/kobo/") ? u : QString(); }
    }
    return QString();
}
bool linked() { return !door().isEmpty(); }

// Its own manager for each request: once answered, no connection of ours stays open.
static void send(QObject *owner, const QString &path, const QByteArray *json, int seconds, const Then &then) {
    QString to = door(); if (to.isEmpty()) { then(false, QByteArray()); return; }
    QNetworkAccessManager *m = new QNetworkAccessManager(owner); QNetworkRequest q(QUrl(to + '/' + path)); q.setRawHeader("User-Agent", "Atril on Kobo/" VERSION);
    if (json) q.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *r = json ? m->post(q, *json) : m->get(q); QTimer *t = new QTimer(r); t->setSingleShot(true); QObject::connect(t, &QTimer::timeout, r, &QNetworkReply::abort); t->start(seconds * 1000);
    QObject::connect(r, &QNetworkReply::finished, owner, [m, r, path, then]() {
        int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); bool ok = r->error() == QNetworkReply::NoError && status == 200;
        if (!ok) nickel::log("Atril, %s: %d, error %d", qPrintable(path), status, r->error());
        QByteArray body = r->readAll(); m->deleteLater(); then(ok, body);
    });
}
void post(QObject *owner, const QString &path, const QByteArray &json, const Then &then) { send(owner, path, &json, 20, then); }
void get(QObject *owner, const QString &path, int seconds, const Then &then) { send(owner, path, 0, seconds, then); }

}
