// What a word means, out of the page Kobo's dictionary writes for it: its kind and its senses, without the examples, the
// synonyms and the sayings. Pure text: test/ checks it on any computer.
#pragma once
#include <QString>
#include <QStringList>

struct Meaning {
    QString word, kind; QStringList senses;
    explicit Meaning(const QString &html = QString());
    bool empty() const { return senses.isEmpty(); }
    // The dictionary has only "anunciar" and "curioso": where "anunció" and "curiosos" may come from, the likeliest first.
    static QStringList bases(const QString &word);
};
