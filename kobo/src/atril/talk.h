// What this interface and Atril tell each other, in one request (docs/kobo-interface.md, "What it says to Atril"). The other
// half is supabase/functions/kobo/addon.ts; test/talk.json, the sample that both are tested with. Nothing here touches Nickel.
#pragma once
#include <QMap>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace atril {

// A word or a phrase he marked. Its ends as Kobo keeps them (sentence, piece, letter) and as Atril names them (`from`…: paths
// of the chapter, words.h), with where both sentences begin, so that Atril knows whether it counts letters as we do.
struct Mark { QString id, book, file, text, note, made; int n, m, at, n2, m2, at2; QString from, to, start, start2; Mark() : n(0), m(1), at(0), n2(0), m2(1), at2(0) {} };

QString stateName(int state);                  // 0, 1, 2: to read, being read, finished; as Atril calls them

struct Talk {
    int version; QVariantList places;          // where each book was left here, until Atril has it: { book, file, n, when, seen }, seen: the newest place of another device that this one had by then
    QVariantList states;                       // chosen by hand here, until Atril has them: { book, state, when }
    bool words, summary; int zone;             // also the words kept on other devices; the summary of the reading, for a clock that many minutes ahead of UTC
    QVector<Mark> marks; QVariantList gone, read;       // gone: { id, when }; read: { id, book, from, to, words, seconds }
    QVariantMap since; QStringList fresh;      // since: what the last answer said, as it said it: up to where we were told; fresh: the books whose marks aren't here yet
    Talk() : version(0), words(false), summary(false), zone(0) {}
};
QByteArray write(const Talk &t);

struct Answer {
    bool ok;                                   // false: no answer, or not from an Atril that knows us
    QStringList done;                          // the places (by their book), states ("book:state"), marks and pages that need not be sent again
    struct Place { QString book, file, at, by; int n; Place() : n(0) {} }; QVector<Place> places;      // the books that were read on other devices, or whose place there is still the good one; by: "phone", "tablet", "pc" or nothing
    struct Theirs { QString id, book, file, from, to, text, note, made; bool gone; Theirs() : gone(false) {} }; QVector<Theirs> marks;      // made on other devices, or taken away there
    QMap<QString, int> states;                 // what the books that changed there are now
    QStringList known; QVariantMap since; bool more;       // known: the fresh books that came with all their marks; more: there are more marks to ask for
    QMap<QString, int> pace;                   // words a minute by language, "es"
    bool toldWords; QVariantList words;        // { text, book, title, chapter }
    QVariantMap summary;                       // as it is kept (count.h)
    QString library;                           // changes when Kobo's own sync has something to bring
    struct Update { int n; QString what; qint64 size; QString sha256; Update() : n(0), size(0) {} } update;
    Answer() : ok(false), more(false), toldWords(false) {}
};
Answer read(const QByteArray &body);

struct Name { QString title, author; };        // of a book, as he has it in Atril
Name nameIn(const QByteArray &body);           // out of what the function answers when it is asked for a book's data, as Kobo's shop would

bool isBook(const QString &id);                // one of Atril's: Kobo names them by a UUID, and by their file the ones copied by cable

}
