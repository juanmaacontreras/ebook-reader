// What a word means, out of the page Kobo's dictionary writes for it: its kind and its senses, without the examples, the
// synonyms and the sayings. Pure text: test/ checks it on any computer.
#pragma once
#include <QString>
#include <QStringList>
#include <functional>

struct Meaning {
    typedef std::function<QString(const QString &word)> Dictionary;       // the page it gives for a word
    QString word, kind; QStringList senses; bool abroad;   // abroad: its first sense is only said in some other country
    explicit Meaning(const QString &html = QString());
    bool empty() const { return senses.isEmpty(); }
    static Meaning of(const QString &written, const QString &html, const Dictionary &define);          // as it is written in a book; html: what the dictionary gave for that
    // The dictionary has only "anunciar" and "curioso": where "anunció" and "curiosos" may come from, the likeliest first.
    static QStringList bases(const QString &word);
};
