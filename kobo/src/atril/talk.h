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

struct Talk {
    int version; QString book;                 // the open one, if any, and the page it shows: its first sentence and when it was turned
    QString file; int n; QString when, seen;    // seen: the last place read elsewhere that we were told for this book
    bool words, summary; int zone;             // also the words kept on other devices; the summary of the reading, for a clock that many minutes ahead of UTC
    QVector<Mark> marks; QVariantList gone, read;       // gone: { id, when }; read: { id, book, from, to, words, seconds }
    Talk() : version(0), n(0), words(false), summary(false), zone(0) {}
};
QByteArray write(const Talk &t);

struct Answer {
    bool ok;                                   // false: no answer, or not from an Atril that knows us
    QStringList done;                          // the marks and pages that need not be sent again
    struct Place { QString file, at, by; int n; bool newer; Place() : n(0), newer(false) {} } place;       // where the open book is on another device; by: "phone", "tablet", "pc" or nothing
    QMap<QString, int> pace;                   // words a minute by language, "es"
    bool toldWords; QVariantList words;        // { text, book, title, chapter }
    QVariantMap summary;                       // as it is kept (count.h)
    QString library;                           // changes when Kobo's own sync has something to bring
    struct Update { int n; QString what; qint64 size; QString sha256; Update() : n(0), size(0) {} } update;
    Answer() : ok(false), toldWords(false) {}
};
Answer read(const QByteArray &body);

bool isBook(const QString &id);                // one of Atril's: Kobo names them by a UUID, and by their file the ones copied by cable

}
