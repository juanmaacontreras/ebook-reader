// The words of a book, out of its own file: to search them, to tell how much is left and to find a place by the name both
// Kobo and Atril give it, the sentence ("kobo.N.M": the piece M of the sentence N of that file).
#pragma once
#include <QHash>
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
    static QString insideOf(const QString &id);            // the file of the book that an id of Kobo's names: "OEBPS/c1.xhtml"

    // Its places as Atril names them, EPUB CFIs: the path to a stretch of text in the chapter's document and the letters of it
    // before that place, "/4/2/6/1:14". What the conversion for the Kobo added to the document isn't counted.
    struct Spot { QString path; int letters, size, solid; };           // size: of the piece; solid: without the blanks it ends with
    typedef QHash<QPair<int, int>, Spot> Spots;            // of each piece "kobo.N.M" of a file
    static Spots spots(const QString &path, const QString &id);
    static Spots spotsIn(const QByteArray &page);
    static QString spot(const Spots &s, int n, int m, int offset);      // empty: there is no such piece
    static void settle(const Spots &s, int *n, int *m, int *at, bool end);      // an end of a mark, said by a letter that is in it
    static bool piece(const Spots &s, const QString &spot, bool end, int *n, int *m, int *at);       // the way back of `spot`; end: what ends there

    // What a link of the page `from` leads to, when it is a note (its number and its text); without text it leads elsewhere in the book.
    struct Note { QString mark, text; };
    static Note note(const QString &path, const QString &from, const QString &to);

    Point point(int file, int at) const;                   // the sentence and the letter in it
    int at(int file, int n, int m, int offset) const;      // the way back; -1 when there is no such sentence
    int fileWith(const QString &id) const;
    int wordsBefore(int file, int at) const;               // in that file
    int atWord(int file, int word) const;                  // where that one begins

    // Where a mark of another device is, from one letter to another of the file: by its places while they hold the same words, else by its words.
    struct Stretch { int from, to, n, m, at, n2, m2, at2; Stretch() : from(-1), to(-1), n(0), m(0), at(0), n2(0), m2(0), at2(0) {} };
    Stretch stretch(int file, const Spots &s, const QString &from, const QString &to, const QString &words) const;      // from -1: it isn't there
    Stretch trimmed(int file, Stretch s) const;               // without blanks around it

    struct Hit { int file, at, length; };
    QVector<Hit> find(const QString &what, int most = 5000) const;     // whatever its capitals and accents (ñ is another letter)
    void around(const Hit &h, QString *before, QString *hit, QString *after) const;
    static QString plain(const QString &s);                // the same length, small letters without accents
};
