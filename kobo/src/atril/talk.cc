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

static const QStringList STATES = QStringList() << "to_read" << "reading" << "finished";
QString stateName(int state) { return STATES.value(state); }

QByteArray write(const Talk &t) {
    QJsonObject o; QJsonArray marks;
    foreach (const Mark &m, t.marks.mid(0, MOST)) {
        QJsonObject x; x["id"] = m.id; x["book"] = m.book; x["file"] = m.file; x["text"] = m.text; x["note"] = m.note; x["made"] = m.made; x["n"] = m.n; x["n2"] = m.n2;
        x["from"] = m.from; x["to"] = m.to; x["start"] = m.start; x["start2"] = m.start2; marks.append(x);
    }
    o["atril"] = CONTRACT; o["version"] = t.version; o["marks"] = marks; o["gone"] = QJsonArray::fromVariantList(t.gone.mid(0, MOST)); o["read"] = QJsonArray::fromVariantList(t.read.mid(0, MOST)); o["words"] = t.words; if (t.summary) o["zone"] = t.zone;
    o["places"] = QJsonArray::fromVariantList(t.places.mid(0, MOST)); o["states"] = QJsonArray::fromVariantList(t.states.mid(0, MOST)); o["since"] = QJsonObject::fromVariantMap(t.since); o["fresh"] = QJsonArray::fromStringList(t.fresh.mid(0, MOST));
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

Answer read(const QByteArray &body) {
    Answer a; QJsonObject o = QJsonDocument::fromJson(body).object(); if (o["atril"].toDouble() != CONTRACT) return a;
    a.ok = true; foreach (const QJsonValue &v, o["done"].toArray()) a.done << v.toString();
    QJsonObject w = o["pace"].toObject(), u = o["update"].toObject();
    foreach (const QJsonValue &v, o["places"].toArray()) {
        QJsonObject p = v.toObject(); Answer::Place x; x.book = p["book"].toString(); x.file = p["file"].toString(); x.n = p["n"].toDouble(); x.at = p["at"].toString(); x.by = p["by"].toString(); if (isBook(x.book) && x.n >= 1 && !x.file.isEmpty() && !x.at.isEmpty()) a.places << x;
    }
    foreach (const QJsonValue &v, o["marks"].toArray()) {
        QJsonObject m = v.toObject(); Answer::Theirs x; x.id = m["id"].toString().toLower(); x.book = m["book"].toString(); x.gone = m["gone"].toBool(); x.file = m["file"].toString(); x.from = m["from"].toString(); x.to = m["to"].toString(); x.text = m["text"].toString(); x.note = m["note"].toString(); x.made = m["made"].toString();
        if (isBook(x.id) && isBook(x.book) && (x.gone || (!x.file.isEmpty() && !x.text.trimmed().isEmpty()))) a.marks << x;
    }
    foreach (const QJsonValue &v, o["states"].toArray()) { QString book = v.toObject()["book"].toString(); int state = STATES.indexOf(v.toObject()["state"].toString()); if (isBook(book) && state >= 0) a.states[book] = state; }
    foreach (const QJsonValue &v, o["known"].toArray()) a.known << v.toString();
    a.since = o["since"].toObject().toVariantMap(); a.more = o["more"].toBool();
    foreach (const QString &l, w.keys()) if (w[l].toDouble() >= 40 && w[l].toDouble() <= 1200) a.pace[l] = w[l].toDouble();
    a.toldWords = o["words"].isArray(); a.words = o["words"].toArray().toVariantList(); a.summary = o["summary"].toObject().toVariantMap(); a.library = o["library"].toString();
    if (u["n"].toDouble() >= 1 && u["size"].toDouble() > 0 && u["sha256"].toString().size() == 64) { a.update.n = u["n"].toDouble(); a.update.what = u["what"].toString(); a.update.size = u["size"].toDouble(); a.update.sha256 = u["sha256"].toString(); }
    return a;
}

Name nameIn(const QByteArray &body) {
    QJsonObject o = QJsonDocument::fromJson(body).array().at(0).toObject(); Name n; n.title = o["Title"].toString().trimmed(); QStringList by;
    foreach (const QJsonValue &v, o["Contributors"].toArray()) by << v.toString().trimmed();
    n.author = by.join(", "); return n;
}

}
