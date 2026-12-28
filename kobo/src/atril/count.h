// The numbers of the summary: what Atril added up last, from all the devices (docs/kobo-interface.md, "What it says to
// Atril"), and what was read on this Kobo since then. So they hold without Wi-Fi, and from one day to the next.
#pragma once
#include <QDateTime>
#include <QMap>
#include <QVariant>
#include <QVector>

namespace atril {

struct Count {                                 // in seconds
    QVector<int> days; int today;              // this week's, from Monday; which of them is today
    int week, before;                          // all of it; last week's up to this same moment, -1 if nothing was read then
    int book, daily, pace; QDate since;        // the book's: its whole time and since when, how much a day lately, words a minute; 0: not known
    int finished; QVariantList last;           // the books of this year, and the last of them: { book, title, author }
    Count() : days(7, 0), today(0), week(0), before(-1), book(0), daily(0), pace(0), finished(0) {}
};
// `told`: the summary as it came, with `asked`, when (milliseconds since 1970). `own`: the minutes that this Kobo counts for each book.
Count count(const QVariantMap &told, const QDateTime &now, const QMap<QString, int> &own, const QString &book);

}
