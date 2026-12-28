#include "talk.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace atril {

static const int CONTRACT = 1, MOST = 200;     // of each kind in one request

bool isBook(const QString &id) {
    static const QRegularExpression UUID("^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$", QRegularExpression::CaseInsensitiveOption);
    return UUID.match(id).hasMatch();
}

QByteArray write(const Talk &t) {
    QJsonObject o, here; QJsonArray marks;
    foreach (const Mark &m, t.marks.mid(0, MOST)) {
        QJsonObject x; x["id"] = m.id; x["book"] = m.book; x["file"] = m.file; x["text"] = m.text; x["note"] = m.note; x["made"] = m.made; x["n"] = m.n; x["n2"] = m.n2;
        x["from"] = m.from; x["to"] = m.to; x["start"] = m.start; x["start2"] = m.start2; marks.append(x);
    }
    o["atril"] = CONTRACT; o["version"] = t.version; o["marks"] = marks; o["gone"] = QJsonArray::fromVariantList(t.gone.mid(0, MOST)); o["read"] = QJsonArray::fromVariantList(t.read.mid(0, MOST)); o["words"] = t.words; if (t.summary) o["zone"] = t.zone;
    if (isBook(t.book)) {
        o["book"] = t.book; if (!t.seen.isEmpty()) o["seen"] = t.seen;
        if (t.n > 0) { here["file"] = t.file; here["n"] = t.n; if (!t.when.isEmpty()) here["when"] = t.when; o["here"] = here; }
    }
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

Answer read(const QByteArray &body) {
    Answer a; QJsonObject o = QJsonDocument::fromJson(body).object(); if (o["atril"].toDouble() != CONTRACT) return a;
    a.ok = true; foreach (const QJsonValue &v, o["done"].toArray()) a.done << v.toString();
    QJsonObject p = o["place"].toObject(), w = o["pace"].toObject(), u = o["update"].toObject();
    if (p["n"].toDouble() >= 1 && !p["file"].toString().isEmpty()) { a.place.file = p["file"].toString(); a.place.n = p["n"].toDouble(); a.place.at = p["at"].toString(); a.place.by = p["by"].toString(); a.place.newer = p["newer"].toBool(); }
    foreach (const QString &l, w.keys()) if (w[l].toDouble() >= 40 && w[l].toDouble() <= 1200) a.pace[l] = w[l].toDouble();
    a.toldWords = o["words"].isArray(); a.words = o["words"].toArray().toVariantList(); a.summary = o["summary"].toObject().toVariantMap(); a.library = o["library"].toString();
    if (u["n"].toDouble() >= 1 && u["size"].toDouble() > 0 && u["sha256"].toString().size() == 64) { a.update.n = u["n"].toDouble(); a.update.what = u["what"].toString(); a.update.size = u["size"].toDouble(); a.update.sha256 = u["sha256"].toString(); }
    return a;
}

}
