// The way to Atril: the address this Kobo already has as its store, with its key in it. That address is never written nor
// logged, and nothing here turns the Wi-Fi on.
#pragma once
#include <QByteArray>
#include <QObject>
#include <functional>

namespace atril {

typedef std::function<void(bool ok, const QByteArray &body)> Then;      // ok: it answered, and well

bool linked();                                 // this Kobo's store is Atril
void post(QObject *owner, const QString &path, const QByteArray &json, const Then &then);
void get(QObject *owner, const QString &path, int seconds, const Then &then);

}
