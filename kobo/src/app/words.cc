#include "words.h"
#include <QFile>
#include <QHash>
#include <QThread>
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

class Reader : public QThread {
public:
    QString path; QStringList ids; QSharedPointer<Words> text;
    void run() { text = Words::readNow(path, ids); }
};
}

QString Words::fileOf(const QString &book) { return book.startsWith("file://") ? book.mid(7) : library::ROOT + "/.kobo/kepub/" + book; }

QSharedPointer<Words> Words::readNow(const QString &path, const QStringList &ids) {
    QSharedPointer<Words> t(new Words); Zip z(path);
    foreach (const QString &id, ids) {
        File f; f.id = id; QString inside = id.section('!', 1).replace('!', '/').section('#', 0, 0);
        QByteArray page = z.read(inside.toUtf8()); if (page.isEmpty()) page = z.read(QByteArray::fromPercentEncoding(inside.toUtf8()));
        if (!page.isEmpty()) parse(page, &f);
        t->files << f;
    }
    int n = 0; foreach (const File &f, t->files) n += f.words;
    nickel::log("words: %d in %d files, %d in the zip", n, t->files.size(), z.entries.size());
    return t;
}

void Words::read(QObject *owner, const QString &book, const QStringList &ids, const std::function<void(QSharedPointer<Words>)> &done) {
    Reader *r = new Reader; r->path = fileOf(book); r->ids = ids;
    QObject::connect(r, &QThread::finished, owner, [r, done]() { done(r->text); r->deleteLater(); });
    r->start(QThread::LowPriority);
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
