#include "count.h"

namespace atril {

Count count(const QVariantMap &told, const QDateTime &now, const QMap<QString, int> &own, const QString &book) {
    Count c; QDate today = now.date(), monday = today.addDays(1 - today.dayOfWeek()), asked = QDateTime::fromMSecsSinceEpoch(told["asked"].toLongLong()).date(); c.today = today.dayOfWeek() - 1;
    // Its days start on a Monday: this week's are further on the longer ago it was told.
    QVariantList days = told["days"].toList(); QDate first = QDate::fromString(told["monday"].toString(), Qt::ISODate); int at = first.isValid() ? int(first.daysTo(monday)) : days.size() + 7, whole = 0, same = 0;
    for (int i = 0; i < 7; i++) { c.days[i] = days.value(at + i).toInt(); int then = days.value(at - 7 + i).toInt(); whole += then; if (i <= c.today) same += then; }
    if (whole > 0) c.before = asked == today ? told["before"].toInt() : same;
    // What was read here since goes to today, as Atril takes it when it hears of it.
    QVariantMap known = told["known"].toMap(); int here = 0;
    for (QMap<QString, int>::const_iterator i = own.begin(); i != own.end(); ++i) if (known.contains(i.key())) { int more = 60 * qMax(0, i.value() - known[i.key()].toInt()); c.days[c.today] += more; if (i.key() == book) here = more; }
    foreach (int s, c.days) c.week += s;
    foreach (const QVariant &v, told["books"].toList()) {
        QVariantMap b = v.toMap(); if (b["book"].toString() != book) continue;
        c.book = b["seconds"].toInt(); c.daily = b["daily"].toInt(); c.pace = b["pace"].toInt(); c.since = QDate::fromString(b["first"].toString(), Qt::ISODate);
    }
    c.book += here; if (here && !c.since.isValid()) c.since = today;
    if (asked.year() == today.year()) { QVariantMap f = told["finished"].toMap(); c.finished = f["count"].toInt(); c.last = f["last"].toList(); }
    return c;
}

}
