// The books, read from Kobo's own database, which is never written: it is opened for each question and closed at once,
// because with the cable plugged in nobody may hold a file of the storage.
#pragma once
#include <QSqlQuery>
#include "../ui/screens.h"

namespace library {

extern const QString ROOT, OURS;               // the user's storage and our folder in it
extern const QString SEEN;                     // of the marks, the ones that weren't taken away: Kobo keeps some of those, hidden

typedef std::function<void(QSqlQuery &)> Row;
bool ask(const QString &sql, const QVariantList &values, const Row &row);

// Every downloaded book: the ones being read, the ones to read and the finished ones, each group by its last date.
QVector<ui::Book> books();
QString titleOf(const QString &book, const QString &koboSays);       // as he has it in Atril: Kobo keeps the one that came inside the file

QImage cover(const ui::Book &b, int width, int height);    // in the design's units
void forgetCovers();
QImage toPanel(const QImage &from);                         // in the sixteen greys of the panel

QString placeOf(const QString &book);                      // where Kobo goes on with it: "c5.xhtml#kobo.12.3"
bool finished(const QString &book);                        // now, whoever said so

// The index of a book. `place` is the text file it begins in; words, what it holds until the next entry (-1: not counted).
struct Entry { QString title, place; int depth, words, before; };  // before: words of the book up to here
struct Contents { QVector<Entry> entries; QStringList files; QVector<int> words; int total; QString language; Contents() : total(0) {} };
Contents contents(const QString &book);

}
