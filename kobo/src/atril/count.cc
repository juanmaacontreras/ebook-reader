#include "count.h"

namespace atril {

static const qint64 IDLE = 5 * 60000, BREAK = 10 * 60000;            // longer than the first isn't counted; than the second, it is another sitting

void Sitting::page(const QString &id, const QDateTime &now) {
    qint64 gap = to.isValid() ? to.msecsTo(now) : -1;
    if (id != book || gap < 0 || gap > BREAK) { *this = Sitting(); book = id; from = to = now; return; }
    if (gap <= IDLE) spent += gap; to = now;
}

void Sitting::stops(const QDateTime &now) { qint64 gap = to.isValid() ? to.msecsTo(now) : -1; if (gap >= 0 && gap <= IDLE) { spent += gap; to = now; } }

QVariantMap Sitting::kept() const {
    QVariantMap m; m["book"] = book; m["title"] = title; m["author"] = author; m["from"] = from.toUTC().toString(Qt::ISODate); m["to"] = to.toUTC().toString(Qt::ISODate); m["seconds"] = seconds(); return m;
}

Sitting Sitting::of(const QVariantMap &m) {
    Sitting s; QDateTime a = QDateTime::fromString(m["from"].toString().left(19), Qt::ISODate), b = QDateTime::fromString(m["to"].toString().left(19), Qt::ISODate); if (!a.isValid() || !b.isValid()) return s;
    a.setTimeSpec(Qt::UTC); b.setTimeSpec(Qt::UTC); s.from = a.toLocalTime(); s.to = b.toLocalTime(); s.spent = 1000 * m["seconds"].toLongLong(); s.book = m["book"].toString(); s.title = m["title"].toString(); s.author = m["author"].toString(); return s;
}

Count count(const QVariantMap &told, const QDateTime &now, const QMap<QString, int> &own, const QString &book, const Sitting &here) {
    Count c; QDate today = now.date(), monday = today.addDays(1 - today.dayOfWeek()), asked = QDateTime::fromMSecsSinceEpoch(told["asked"].toLongLong()).date(); c.today = today.dayOfWeek() - 1;
    // Its days start on a Monday: this week's are further on the longer ago it was told.
    QVariantList days = told["days"].toList(); QDate first = QDate::fromString(told["monday"].toString(), Qt::ISODate); int at = first.isValid() ? int(first.daysTo(monday)) : days.size();
    for (int i = 0; i < 7; i++) c.days[i] = days.value(at + i).toInt();
    foreach (const QVariant &v, told["books"].toList()) if (v.toMap()["book"].toString() == book) c.book = v.toMap()["seconds"].toInt();
    // What was read here since goes to today, as Atril takes it when it hears of it.
    QVariantMap known = told["known"].toMap();
    for (QMap<QString, int>::const_iterator i = own.begin(); i != own.end(); ++i) if (known.contains(i.key())) { int more = 60 * qMax(0, i.value() - known[i.key()].toInt()); c.days[c.today] += more; if (i.key() == book) c.book += more; }
    // The last sitting: this Kobo's, unless another one began after it. Kobo counts whole minutes: today has at least that one.
    c.last = Sitting::of(told["last"].toMap()); if (here.counts() && (!c.last.counts() || c.last.from <= here.to)) c.last = here;
    if (here.counts() && here.from.date() == today) c.days[c.today] = qMax(c.days[c.today], here.seconds());
    foreach (int s, c.days) c.week += s;
    QVariantMap pace = told["pace"].toMap(); c.pace = pace["now"].toInt(); c.usual = pace["usual"].toInt();
    if (asked.year() == today.year()) c.finished = told["finished"].toMap()["count"].toInt();
    return c;
}

}
