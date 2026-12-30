// The numbers of the summary: what Atril added up last, from all the devices (docs/kobo-interface.md, "What it says to
// Atril"), and what was read on this Kobo since then. So they hold without Wi-Fi, and from one day to the next.
#pragma once
#include <QDateTime>
#include <QMap>
#include <QVariant>
#include <QVector>

namespace atril {

// One time sitting down with a book here, by the app's rule (client/src/data/stats.ts, `sittings`). It is known without Wi-Fi.
struct Sitting {
    QString book, title, author; QDateTime from, to; qint64 spent;       // spent: in milliseconds
    Sitting() : spent(0) {}
    int seconds() const { return int((spent + 500) / 1000); }
    bool counts() const { return seconds() >= 60; }                      // less is a book opened to look at something
    void page(const QString &book, const QDateTime &now);                // a page of it shows: it goes on, or another one begins
    void stops(const QDateTime &now);                                    // it was closed, or the Kobo sleeps
    QVariantMap kept() const; static Sitting of(const QVariantMap &kept);        // as it is written, here and by Atril; empty if there is none
};

struct Count {                                 // in seconds
    QVector<int> days; int today, week;        // this week's, from Monday; which of them is today; all of it
    int book, finished;                        // the book's whole time; the books finished this year
    int pace, usual;                           // words a minute, in the last hours of reading and usually; 0: not known
    Sitting last;                              // on any device
    Count() : days(7, 0), today(0), week(0), book(0), finished(0), pace(0), usual(0) {}
};
// `told`: the summary as it came, with `asked`, when (milliseconds since 1970). `own`: the minutes that this Kobo counts for each book.
// `here`: the last sitting on this Kobo.
Count count(const QVariantMap &told, const QDateTime &now, const QMap<QString, int> &own, const QString &book, const Sitting &here);

}
