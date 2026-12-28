#include "store.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include "library.h"

namespace store {

static QVariantMap &all() {
    static QVariantMap m; static bool read = false;
    if (!read) { read = true; foreach (const QString &n, QStringList() << "/atril.json" << "/atril.json.new") { QFile f(library::OURS + n); if (m.isEmpty() && f.open(QIODevice::ReadOnly)) m = QJsonDocument::fromJson(f.readAll()).object().toVariantMap(); } }
    return m;
}
QVariant get(const QString &key) { return all().value(key); }
void set(const QString &key, const QVariant &value) {
    if (all().value(key) == value) return;
    all()[key] = value;
    // Whole under another name first: a battery that dies halfway leaves the one before.
    QString name = library::OURS + "/atril.json"; QFile f(name + ".new");
    if (!f.open(QIODevice::WriteOnly)) return;                 // with the storage lent to a PC it waits for the next time
    QByteArray b = QJsonDocument(QJsonObject::fromVariantMap(all())).toJson(QJsonDocument::Compact); bool ok = f.write(b) == b.size() && f.flush(); f.close();
    if (ok) { QFile::remove(name); QFile::rename(name + ".new", name); }
}

}
