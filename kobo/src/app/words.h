// The words of a book, out of its own file: to search them, to tell how much is left and to find a place by the name both
// Kobo and Atril give it, the sentence ("kobo.N.M": the piece M of the sentence N of that file).
#pragma once
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

class QObject;

class Words {
public:
    struct Span { int n, m, at; };
    struct File { QString id, text; QVector<Span> spans; int words; File() : words(0) {} };   // the text as the page has it, letter by letter
    struct Point { int file, n, m, offset; Point() : file(-1), n(0), m(0), offset(0) {} };

    QVector<File> files;

    // Reads the files of a book (their ids as Kobo writes them, in reading order) on another thread; `done` runs on this one.
    static void read(QObject *owner, const QString &book, const QStringList &ids, const std::function<void(QSharedPointer<Words>)> &done);
    static QSharedPointer<Words> readNow(const QString &path, const QStringList &ids);
    static QString fileOf(const QString &book);            // where Kobo keeps it

    // What a link of the page `from` leads to, when it is a note (its number and its text); without text it leads elsewhere in the book.
    struct Note { QString mark, text; };
    static Note note(const QString &path, const QString &from, const QString &to);

    Point point(int file, int at) const;                   // the sentence and the letter in it
    int at(int file, int n, int m, int offset) const;      // the way back; -1 when there is no such sentence
    int fileWith(const QString &id) const;
    int wordsBefore(int file, int at) const;               // in that file
    int atWord(int file, int word) const;                  // where that one begins

    struct Hit { int file, at, length; };
    QVector<Hit> find(const QString &what, int most = 5000) const;     // whatever its capitals and accents (ñ is another letter)
    void around(const Hit &h, QString *before, QString *hit, QString *after) const;
    static QString plain(const QString &s);                // the same length, small letters without accents
};
