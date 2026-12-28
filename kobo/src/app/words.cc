#include "words.h"
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QThread>
#include <QUrl>
#include <QtEndian>
#include <zlib.h>
#include "../nickel/nickel.h"
#include "library.h"

// --- the file: a zip -------------------------------------------------------------------------------------------------------

namespace {
struct Zip {
    struct Entry { quint32 at, packed, size; int method; };
    QFile file; const uchar *d; qint64 n; QHash<QByteArray, Entry> entries;
    static quint32 u32(const uchar *p) { return qFromLittleEndian<quint32>(p); }
    static quint16 u16(const uchar *p) { return qFromLittleEndian<quint16>(p); }
    explicit Zip(const QString &path) : file(path), d(0), n(0) {
        if (!file.open(QIODevice::ReadOnly)) return;
        n = file.size(); d = n > 22 ? file.map(0, n) : 0; if (!d) return;
        qint64 end = n - 22; while (end >= 0 && end > n - 66000 && u32(d + end) != 0x06054b50) end--;
        if (end < 0 || u32(d + end) != 0x06054b50) return;
        qint64 p = u32(d + end + 16); int count = u16(d + end + 10);
        for (int i = 0; i < count && p + 46 <= n && u32(d + p) == 0x02014b50; i++) {
            int name = u16(d + p + 28); if (p + 46 + name > n) break;
            Entry e = { u32(d + p + 42), u32(d + p + 20), u32(d + p + 24), u16(d + p + 10) };
            entries.insert(QByteArray((const char *)d + p + 46, name), e); p += 46 + name + u16(d + p + 30) + u16(d + p + 32);
        }
    }
    QByteArray read(const QByteArray &name) const {
        QHash<QByteArray, Entry>::const_iterator i = entries.find(name); if (i == entries.end()) return QByteArray();
        const Entry &e = *i; if (qint64(e.at) + 30 > n) return QByteArray();
        qint64 from = qint64(e.at) + 30 + u16(d + e.at + 26) + u16(d + e.at + 28);
        if (from + e.packed > n || e.size > 64u << 20) return QByteArray();
        if (e.method == 0) return QByteArray((const char *)d + from, e.packed);
        if (e.method != 8) return QByteArray();
        QByteArray out(e.size, Qt::Uninitialized); z_stream z; memset(&z, 0, sizeof z);
        if (inflateInit2(&z, -15) != Z_OK) return QByteArray();
        z.next_in = const_cast<Bytef *>(d + from); z.avail_in = e.packed; z.next_out = (Bytef *)out.data(); z.avail_out = out.size();
        int r = inflate(&z, Z_FINISH); inflateEnd(&z); return r == Z_STREAM_END ? out : QByteArray();
    }
};

// --- a page of it ------------------------------------------------------------------------------------------------------------

QChar entity(const QByteArray &e, uint *wide) {
    *wide = 0;
    if (e.startsWith('#')) { uint c = e.startsWith("#x") || e.startsWith("#X") ? e.mid(2).toUInt(0, 16) : e.mid(1).toUInt(); if (c > 0xffff) { *wide = c; return QChar(); } return QChar(ushort(c)); }
    static const struct { const char *n; ushort c; } K[] = { { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xa0 }, { "shy", 0xad }, { "mdash", 0x2014 }, { "ndash", 0x2013 }, { "hellip", 0x2026 }, { "laquo", 0xab }, { "raquo", 0xbb }, { "iexcl", 0xa1 }, { "iquest", 0xbf } };
    for (uint i = 0; i < sizeof K / sizeof *K; i++) if (e == K[i].n) return QChar(K[i].c);
    return QChar();
}

void decode(const char *p, const char *end, QString *out) {
    while (p < end) {
        const char *amp = (const char *)memchr(p, '&', end - p);
        out->append(QString::fromUtf8(p, (amp ? amp : end) - p)); if (!amp) return;
        const char *semi = (const char *)memchr(amp, ';', qMin<qint64>(end - amp, 12)); uint wide = 0; QChar c = semi ? entity(QByteArray(amp + 1, semi - amp - 1), &wide) : QChar();
        if (wide) { out->append(QChar::highSurrogate(wide)); out->append(QChar::lowSurrogate(wide)); p = semi + 1; }
        else if (!c.isNull()) { out->append(c); p = semi + 1; } else { out->append('&'); p = amp + 1; }
    }
}

// Only what is inside a sentence counts (a note's little number isn't). A file without sentences gives all its text.
void parse(const QByteArray &page, Words::File *f) {
    const char *p = page.constData(), *end = p + page.size(); bool sentences = page.contains("koboSpan"), gap = false, body = false; int depth = 0, skip = 0;
    f->text.reserve(page.size() / 2);
    while (p < end) {
        if (*p != '<') {
            const char *to = (const char *)memchr(p, '<', end - p); if (!to) to = end;
            if (body && !skip && (depth || !sentences)) { if (gap) { if (!f->text.isEmpty() && !f->text[f->text.size() - 1].isSpace()) f->text += ' '; gap = false; if (depth && !f->spans.isEmpty()) f->spans.last().at = f->text.size(); } decode(p, to, &f->text); }
            else if (!skip) for (const char *q = p; q < to; q++) if (uchar(*q) <= ' ') { gap = true; break; }
            p = to; continue;
        }
        if (!strncmp(p, "<!--", 4)) { const char *q = strstr(p, "-->"); p = q ? q + 3 : end; continue; }
        const char *to = (const char *)memchr(p, '>', end - p); if (!to) break;
        bool close = p[1] == '/', empty = to[-1] == '/'; const char *a = p + 1 + close, *b = a; while (b < to && uchar(*b) > ' ' && *b != '/') b++;
        QByteArray name = QByteArray::fromRawData(a, b - a), tag = QByteArray::fromRawData(p, to - p);
        if (name == "body") body = !close;
        else if (name == "style" || name == "script" || name == "rt") { if (!empty) skip = close ? 0 : 1; }
        else if (name == "span") {
            if (close) { if (depth) depth--; }
            else if (depth) { if (!empty) depth++; }
            else if (!empty) {
                int k = tag.indexOf("\"kobo."); if (k < 0) k = tag.indexOf("'kobo.");
                if (k >= 0) { int dot = tag.indexOf('.', k + 6); Words::Span s = { atoi(tag.constData() + k + 6), dot > 0 ? atoi(tag.constData() + dot + 1) : 1, f->text.size() }; f->spans << s; depth = 1; }
            }
        } else if (name != "a" && name != "b" && name != "i" && name != "em" && name != "strong" && name != "sup" && name != "sub" && name != "small" && name != "u" && name != "font" && name != "code") gap = true;
        p = to + 1;
    }
    bool in = false; foreach (const QChar &c, f->text) { bool s = c.isSpace(); if (!s && !in) f->words++; in = !s; }
}

QByteArray pageOf(const Zip &z, const QString &id) {
    QString inside = Words::insideOf(id); QByteArray page = z.read(inside.toUtf8());
    return page.isEmpty() ? z.read(QByteArray::fromPercentEncoding(inside.toUtf8())) : page;
}

// --- a note ------------------------------------------------------------------------------------------------------------------

QString bare(const QByteArray &from) {                     // without its tags
    QString r; const char *p = from.constData(), *end = p + from.size();
    while (p < end) {
        const char *to = (const char *)memchr(p, *p == '<' ? '>' : '<', end - p); if (!to) to = end;
        if (*p == '<') { static const QRegularExpression WITHIN("^</?(a|span|b|i|em|strong|sup|sub|small|u|font|code)\\b"); if (!WITHIN.match(QString::fromLatin1(p, qMin<int>(12, to - p))).hasMatch()) r += ' '; p = to < end ? to + 1 : end; }
        else { decode(p, to, &r); p = to; }
    }
    return r.simplified();
}

QByteArray value(const QByteArray &tag, const char *name) {
    for (int i = 0; (i = tag.indexOf(name, i)) >= 0; i++) {
        int q = i + qstrlen(name); if (i && uchar(tag[i - 1]) > ' ') continue;
        while (q < tag.size() && (uchar(tag[q]) <= ' ' || tag[q] == '=')) q++;
        if (q < tag.size() && (tag[q] == '"' || tag[q] == '\'')) { int e = tag.indexOf(tag[q], q + 1); if (e > 0) return tag.mid(q + 1, e - q - 1); }
    }
    return QByteArray();
}

bool block(const QByteArray &name) {
    for (const char *k : { "p", "li", "div", "aside", "dd", "td", "blockquote", "section" }) if (name == k) return true;
    return false;
}

// The element with that id, or the paragraph it is in when it only marks a place. `said`: the book calls it a note; `title`: it is a heading.
QByteArray elementWith(const QByteArray &page, const QByteArray &id, bool *said, bool *title) {
    struct Open { QByteArray name; int from; bool note; }; QVector<Open> open; int found = -1;
    for (int p = page.indexOf("<body"); p >= 0 && (p = page.indexOf('<', p)) >= 0;) {
        if (page.mid(p, 4) == "<!--") { p = page.indexOf("-->", p); continue; }
        int to = page.indexOf('>', p); if (to < 0) break;
        QByteArray tag = page.mid(p + 1, to - p - 1), name; bool close = tag.startsWith('/'), empty = tag.endsWith('/'); int n = close; while (n < tag.size() && (isalnum(uchar(tag[n])) || tag[n] == ':')) n++; name = tag.mid(close, n - close);
        if (close) {
            int k = open.size() - 1; while (k >= 0 && open[k].name != name) k--;
            if (k >= 0) { if (found >= k) { *said = open[found].note; return page.mid(open[found].from, p - open[found].from); } open.resize(k); }
        } else {
            QByteArray type = value(tag, "epub:type") + ' ' + value(tag, "role"); Open o = { name, to + 1, name == "aside" || type.contains("note") };
            bool here = found < 0 && (value(tag, "id") == id || (name == "a" && value(tag, "name") == id)); if (!empty) open << o;
            if (here) {
                found = open.size() - 1; while (found >= 0 && !block(open[found].name)) { if (open[found].name.size() == 2 && open[found].name[0] == 'h') *title = true; found--; }
                if (found < 0) return QByteArray();
            }
        }
        p = to + 1;
    }
    return QByteArray();
}

class Reader : public QThread {
public:
    QString path; QStringList ids; QSharedPointer<Words> text;
    void run() { text = Words::readNow(path, ids); }
};
}

// "…epub!OEBPS!c1.xhtml", or "…epub!!OEBPS/c1.xhtml" in a link
QString Words::insideOf(const QString &id) { QString s = id.section('!', 1).replace('!', '/').section('#', 0, 0); while (s.startsWith('/')) s.remove(0, 1); return s; }
QString Words::fileOf(const QString &book) { return book.startsWith("file://") ? book.mid(7) : library::ROOT + "/.kobo/kepub/" + book; }

QSharedPointer<Words> Words::readNow(const QString &path, const QStringList &ids) {
    QSharedPointer<Words> t(new Words); Zip z(path);
    foreach (const QString &id, ids) {
        File f; f.id = id; QByteArray page = pageOf(z, id);
        if (!page.isEmpty()) parse(page, &f);
        t->files << f;
    }
    return t;
}

void Words::read(QObject *owner, const QString &book, const QStringList &ids, const std::function<void(QSharedPointer<Words>)> &done) {
    Reader *r = new Reader; r->path = fileOf(book); r->ids = ids;
    QObject::connect(r, &QThread::finished, owner, [r, done]() { done(r->text); r->deleteLater(); });
    r->start(QThread::LowPriority);
}

Words::Note Words::note(const QString &path, const QString &from, const QString &to) {
    static const QRegularExpression MARK(QString::fromUtf8("^[\\[(]?\\s*(\\d{1,4}|[*†‡§]{1,4}|[a-z])\\s*[\\])]?\\.?$")), BACK(QString::fromUtf8("^[↩↑⤴⬆^]\uFE0E?\\s*|\\s*[↩↑⤴⬆^]\uFE0E?$"));
    Note r; Zip z(path); QByteArray id = QByteArray::fromPercentEncoding(to.section('#', 1).toUtf8()), page = pageOf(z, from); if (id.isEmpty()) return r;
    QString file = QUrl::fromPercentEncoding(insideOf(to).toUtf8()); bool same = file == QUrl::fromPercentEncoding(insideOf(from).toUtf8());
    bool ref = false, said = false, title = false;
    for (int p = 0; (p = page.indexOf("<a", p)) >= 0;) {
        int e = page.indexOf('>', p), end = e < 0 ? -1 : page.indexOf("</a", e); if (end < 0) break;
        QByteArray tag = page.mid(p, e - p), href = QByteArray::fromPercentEncoding(value(tag, "href")); int hash = href.indexOf('#');
        if (hash >= 0 && href.mid(hash + 1) == id && (hash ? QString::fromUtf8(href.left(hash)).section('/', -1) == file.section('/', -1) : same)) {
            QRegularExpressionMatch m = MARK.match(bare(page.mid(e + 1, end - e - 1))); if (m.hasMatch()) r.mark = m.captured(1);
            ref = (value(tag, "epub:type") + value(tag, "role") + value(tag, "class")).contains("noteref"); if (ref || !r.mark.isEmpty()) break;
        }
        p = end;
    }
    QString text = bare(elementWith(same ? page : pageOf(z, to), id, &said, &title)).remove(BACK);
    if (!ref && !said && (r.mark.isEmpty() || title || text.size() > 1500)) return Note();
    if (!r.mark.isEmpty()) text.remove(QRegularExpression("^[\\[(]?" + QRegularExpression::escape(r.mark) + QString::fromUtf8("(?!\\w)[\\])]?\\s*[.:)–—-]?\\s*(?=\\S)")));
    r.text = text; return r;
}

// --- places --------------------------------------------------------------------------------------------------------------------

int Words::fileWith(const QString &id) const { QString i = id.section('#', 0, 0); for (int k = 0; k < files.size(); k++) if (files[k].id == i) return k; return -1; }

Words::Point Words::point(int file, int at) const {
    Point p; if (file < 0 || file >= files.size() || files[file].spans.isEmpty()) return p;
    const QVector<Span> &s = files[file].spans; int a = 0, b = s.size() - 1;
    while (a < b) { int m = (a + b + 1) / 2; if (s[m].at <= at) a = m; else b = m - 1; }
    p.file = file; p.n = s[a].n; p.m = s[a].m; p.offset = qMax(0, at - s[a].at); return p;
}
int Words::at(int file, int n, int m, int offset) const {
    if (file < 0 || file >= files.size()) return -1;
    foreach (const Span &s, files[file].spans) if (s.n == n && s.m == m) return s.at + offset;
    return -1;
}
int Words::wordsBefore(int file, int at) const {
    const QString &t = files[file].text; int n = 0; bool in = false;
    for (int i = 0; i < t.size() && i < at; i++) { bool s = t[i].isSpace(); if (!s && !in) n++; in = !s; }
    return n;
}

int Words::atWord(int file, int word) const {
    const QString &t = files[file].text; int n = 0; bool in = false;
    for (int i = 0; i < t.size(); i++) { bool s = t[i].isSpace(); if (!s && !in && n++ == word) return i; in = !s; }
    return 0;
}

// --- the same places for Atril ---------------------------------------------------------------------------------------------------

Words::Spots Words::spots(const QString &path, const QString &id) { return spotsIn(pageOf(Zip(path), id)); }
QString Words::spot(const Spots &s, int n, int m, int offset) { Spots::const_iterator i = s.find(qMakePair(n, m)); return i == s.end() ? QString() : i->path + ':' + QString::number(i->letters + offset); }

// Kobo may give the end of a paragraph as the beginning of the next one, and a beginning as the end of what comes before.
void Words::settle(const Spots &s, int *n, int *m, int *at, bool end) {
    for (Spots::const_iterator k = s.find(qMakePair(*n, *m)); k != s.end() && (end ? *at <= 0 : *at >= k->size); ) {
        int a = *n, b = *m;
        if (!end) { if (s.contains(qMakePair(a, b + 1))) b++; else { a++; b = 1; } }
        else if (b > 1) b--; else { a--; while (s.contains(qMakePair(a, b + 1))) b++; }
        k = s.find(qMakePair(a, b)); if (k == s.end()) return;
        *n = a; *m = b; *at = end ? k->solid : 0; if (!end && k->solid) return;
    }
}

bool Words::piece(const Spots &s, const QString &spot, bool end, int *n, int *m, int *at) {
    QString path = spot.section(':', 0, 0); int letter = spot.section(':', 1).toInt(), best = -1; if (path.isEmpty()) return false;
    for (Spots::const_iterator i = s.begin(); i != s.end(); ++i) {
        if (i->path != path) continue;
        int a = i->letters, b = a + i->size, away = end ? (letter <= a ? a - letter + 1 : qMax(0, letter - b)) : (letter < a ? a - letter : qMax(0, letter - b + 1));       // 0: in it
        if (best >= 0 && away >= best) continue;
        best = away; *n = i.key().first; *m = i.key().second; *at = qBound(0, letter - a, i->size);
    }
    return best >= 0;
}

static QString letters(const QString &s) { QString r; r.reserve(s.size()); foreach (const QChar &c, s) if (!c.isSpace() && c.unicode() != 0xad) r += c; return r; }

Words::Stretch Words::trimmed(int file, Stretch s) const {
    const QString &t = files[file].text; if (s.from < 0) return s;
    while (s.from < s.to && t[s.from].isSpace()) s.from++;
    while (s.to > s.from && t[s.to - 1].isSpace()) s.to--;
    return s;
}

Words::Stretch Words::stretch(int file, const Spots &s, const QString &from, const QString &to, const QString &words) const {
    Stretch r; const QString &t = files[file].text;
    if (piece(s, from, false, &r.n, &r.m, &r.at) && piece(s, to, true, &r.n2, &r.m2, &r.at2)) { r.from = at(file, r.n, r.m, r.at); r.to = at(file, r.n2, r.m2, r.at2); }
    if (r.from >= 0 && r.to > r.from && r.to <= t.size() && letters(t.mid(r.from, r.to - r.from)) == letters(words)) return r;
    // Its chapter counts otherwise: the same words, the nearest to there. Without a place, only if they are said once.
    int near = r.from; const Hit *best = 0; QVector<Hit> all = find(words); r = Stretch();
    for (int i = 0; i < all.size(); i++) if (all[i].file == file && (!best || qAbs(all[i].at - near) < qAbs(best->at - near))) best = &all[i];
    if (!best || (near < 0 && all.size() > 1)) return r;
    Point a = point(file, best->at), b = point(file, best->at + best->length - 1); r.from = best->at; r.to = best->at + best->length; r.n = a.n; r.m = a.m; r.at = a.offset; r.n2 = b.n; r.m2 = b.m; r.at2 = b.offset + 1; return r;
}

// Elements have even numbers and the text between them odd ones, whatever pieces it was cut into (foliate-js, epubcfi.js).
Words::Spots Words::spotsIn(const QByteArray &page) {
    struct Level { int elements, letters; };               // of an element that is open: those it has so far, and the letters since the last one
    Spots r; QVector<Level> levels; QVector<bool> open; QString text; const char *p = page.constData(), *end = p + page.size();       // open: whether each tag is of the original document
    Spots::iterator piece = r.end();                        // the one whose text comes next
    while (p < end) {
        if (*p != '<') {
            const char *to = (const char *)memchr(p, '<', end - p); if (!to) to = end;
            if (!levels.isEmpty()) { text.resize(0); decode(p, to, &text); levels.last().letters += text.size(); if (piece != r.end()) { int k = text.size(); while (k > 0 && text[k - 1].isSpace()) k--; if (k) piece->solid = piece->size + k; piece->size += text.size(); } }
            p = to; continue;
        }
        if (!strncmp(p, "<!--", 4)) { const char *q = strstr(p, "-->"); p = q ? q + 3 : end; continue; }
        if (!strncmp(p, "<![CDATA[", 9)) { const char *q = strstr(p, "]]>"); if (!q) break; if (!levels.isEmpty()) levels.last().letters += QString::fromUtf8(p + 9, q - p - 9).size(); p = q + 3; continue; }
        const char *to = (const char *)memchr(p, '>', end - p); if (!to) break;
        if (p[1] == '!' || p[1] == '?') { p = to + 1; continue; }
        piece = r.end();
        if (p[1] == '/') { if (open.isEmpty()) break; if (open.last()) levels.remove(levels.size() - 1); open.remove(open.size() - 1); p = to + 1; continue; }
        QByteArray tag = QByteArray::fromRawData(p, to - p); bool empty = to[-1] == '/', span = tag.startsWith("<span") && tag.contains("koboSpan"), ours = span || tag.contains("id=\"book-columns\"") || tag.contains("id=\"book-inner\"");
        if (span && !levels.isEmpty()) {
            int k = tag.indexOf("\"kobo."), dot = k < 0 ? -1 : tag.indexOf('.', k + 6);
            if (dot > 0) { QString path; for (int i = 1; i < levels.size(); i++) path += '/' + QString::number(levels[i - 1].elements * 2); Spot s = { path + '/' + QString::number(levels.last().elements * 2 + 1), levels.last().letters, 0, 0 }; piece = r.insert(qMakePair(atoi(tag.constData() + k + 6), atoi(tag.constData() + dot + 1)), s); }
        }
        if (!ours) { if (!levels.isEmpty()) { levels.last().elements++; levels.last().letters = 0; } if (!empty) { Level l = { 0, 0 }; levels << l; } }
        if (!empty) open << !ours;
        p = to + 1;
    }
    return r;
}

// --- searching -------------------------------------------------------------------------------------------------------------------

QString Words::plain(const QString &s) {
    static ushort table[0x250]; static bool made = false;
    if (!made) {
        for (int i = 0; i < 0x250; i++) {
            QChar c = QChar(ushort(i)).toLower(); QString d = c.decomposition();
            table[i] = c.unicode() == 0xf1 || d.isEmpty() || !d[0].isLetter() ? c.unicode() : d[0].unicode();
        }
        table[0xa0] = ' '; made = true;
    }
    QString r = s; QChar *p = r.data();
    for (int i = 0; i < r.size(); i++) { ushort c = p[i].unicode(); if (c < 0x250) p[i] = QChar(table[c]); else if (c == 0x2019 || c == 0x2018) p[i] = '\''; else if (c == 0x201c || c == 0x201d) p[i] = '"'; else p[i] = p[i].toLower(); }
    return r;
}

QVector<Words::Hit> Words::find(const QString &what, int most) const {
    QVector<Hit> r; QStringList words = plain(what).simplified().split(' ', QString::SkipEmptyParts); if (words.isEmpty()) return r;
    for (int f = 0; f < files.size() && r.size() < most; f++) {
        QString t = plain(files[f].text); int i = 0;
        while ((i = t.indexOf(words[0], i)) >= 0 && r.size() < most) {
            int e = i + words[0].size(); bool ok = !i || !t[i - 1].isLetterOrNumber();      // where a word begins; the others follow, whatever the blank between them
            for (int w = 1; ok && w < words.size(); w++) { int g = e; while (g < t.size() && t[g].isSpace()) g++; ok = g > e && t.midRef(g, words[w].size()) == words[w]; e = g + words[w].size(); }
            if (ok) { Hit h = { f, i, e - i }; r << h; i = e; } else i++;
        }
    }
    return r;
}

void Words::around(const Hit &h, QString *before, QString *hit, QString *after) const {
    const QString &t = files[h.file].text; int a = h.at, b = h.at + h.length;
    // back to the beginning of its sentence, or to a word some thirty letters before
    int from = a; while (from > 0 && a - from < 34) { QChar c = t[from - 1]; if (c == '.' || c == '\n' || c == '!' || c == '?') break; from--; }
    if (from > 0 && a - from >= 34) while (from < a && !t[from].isSpace()) from++;
    while (from < a && t[from].isSpace()) from++;
    QString x = t.mid(from, a - from), y = t.mid(b, 90); bool space = !y.isEmpty() && y[0].isSpace(), gap = !x.isEmpty() && x[x.size() - 1].isSpace();
    *before = x.simplified() + (gap ? " " : ""); *hit = t.mid(a, b - a).simplified() + (space ? " " : ""); *after = y.simplified();
}
