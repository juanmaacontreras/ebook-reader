#include "library.h"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QVariant>
#include <algorithm>
#include "../nickel/nickel.h"
#include "store.h"

namespace library {

const QString ROOT = "/mnt/onboard", OURS = ROOT + "/.adds/atril", SEEN = "COALESCE(Hidden, 0) NOT IN ('true', '1', 1)";

bool ask(const QString &sql, const QVariantList &values, const Row &row) {
    static int n = 0; QString name = QString("atril%1").arg(++n); bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
        db.setDatabaseName(ROOT + "/.kobo/KoboReader.sqlite"); db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=1500");
        if (db.open()) {
            QSqlQuery q(db); q.setForwardOnly(true); q.prepare(sql);
            foreach (const QVariant &v, values) q.addBindValue(v);
            ok = q.exec();
            if (!ok) nickel::log("database: %s", qPrintable(q.lastError().text())); else while (q.next()) row(q);
        } else nickel::log("database: %s", qPrintable(db.lastError().text()));
    }
    QSqlDatabase::removeDatabase(name);
    return ok;
}

struct Dated { ui::Book book; QString date; int group; };
static bool sooner(const Dated &a, const Dated &b) { return a.group != b.group ? a.group < b.group : a.date != b.date ? a.date > b.date : a.book.title.localeAwareCompare(b.book.title) < 0; }

QString titleOf(const QString &book, const QString &koboSays) { QString t = store::get("names").toMap().value(book).toMap()["title"].toString(); return t.isEmpty() ? koboSays.trimmed() : t; }

QVector<ui::Book> books() {
    const QVariantMap names = store::get("names").toMap();
    QVector<Dated> l;
    ask("SELECT ContentID, Title, Attribution, Subtitle, ReadStatus, ___PercentRead, DateLastRead, COALESCE(DateAdded, DateCreated, ''), DateCreated FROM content "
        "WHERE ContentType = '6' AND BookID IS NULL AND ___UserID IS NOT NULL AND ___UserID <> '' AND IsDownloaded IN ('true', '1', 1) "
        "AND COALESCE(Accessibility, 0) NOT IN (4, 6) AND MimeType LIKE '%epub%'", QVariantList(), [&l, &names](QSqlQuery &q) {
        Dated d; ui::Book &b = d.book; b.id = q.value(0).toString(); b.title = titleOf(b.id, q.value(1).toString()); b.author = q.value(2).toString().trimmed();
        if (names.contains(b.id)) b.author = names[b.id].toMap()["author"].toString();
        // "Dumas, Alexandre" is a librarian's way; a summary's author is what it is about
        QStringList name = b.author.split(", "); if (name.size() == 2 && !name[0].contains(' ')) b.author = name[1] + ' ' + name[0];
        b.state = ui::State(qBound(0, q.value(4).toInt(), 2)); b.read = b.state == ui::Finished ? 1 : qBound(0, q.value(5).toInt(), 100) / 100.;
        QString read = q.value(6).toString(); if (read == q.value(8).toString()) read.clear();        // what the sync gives a book that nobody opened
        b.fresh = b.state == ui::ToRead && read.isEmpty() && b.read == 0;
        d.group = b.state == ui::Reading ? 0 : b.state == ui::ToRead ? 1 : 2; d.date = d.group == 1 || read.isEmpty() ? q.value(7).toString() : read; l << d;
    });
    std::sort(l.begin(), l.end(), sooner);
    QVector<ui::Book> r; foreach (const Dated &d, l) r << d.book; return r;
}

// --- covers ----------------------------------------------------------------------------------------------------------------

// Kobo spreads the pictures it keeps over folders named after a hash of the book's picture id.
static QString pictureFor(const QString &book) {
    QString id; ask("SELECT ImageId FROM content WHERE ContentID = ? AND ContentType = '6'", QVariantList() << book, [&id](QSqlQuery &q) { id = q.value(0).toString(); });
    if (id.isEmpty()) return QString();
    quint32 h = 0; foreach (QChar c, id) { h = (h << 4) + c.unicode(); h ^= (h & 0xf0000000) >> 23; h &= 0x0fffffff; }      // by letters, not bytes: an accent is one
    QDir d(QString("%1/.kobo-images/%2/%3").arg(ROOT).arg(h & 0xff).arg((h >> 8) & 0xff)); QString best; qint64 size = 0;
    foreach (const QFileInfo &f, d.entryInfoList(QDir::Files)) if (f.fileName().startsWith(id + " - ") && f.size() > size) { size = f.size(); best = f.filePath(); }
    return best;
}

// The panel has sixteen greys: spreading the rounding error keeps skies and faces smooth.
QImage toPanel(const QImage &from) {
    QImage g = from.convertToFormat(QImage::Format_RGB32); int w = g.width(), h = g.height(); QVector<int> now(w + 2), next(w + 2);
    for (int y = 0; y < h; y++) {
        QRgb *p = (QRgb *)g.scanLine(y); next.fill(0);
        for (int x = 0; x < w; x++) {
            int v = qGray(p[x]) + now[x + 1] / 16, q = qBound(0, (v + 8) / 17, 15) * 17, e = v - q; p[x] = qRgb(q, q, q);
            now[x + 2] += e * 7; next[x] += e * 3; next[x + 1] += e * 5; next[x + 2] += e;
        }
        qSwap(now, next);
    }
    return g;
}

static QHash<QString, QImage> kept;
void forgetCovers() { kept.clear(); }
QImage cover(const ui::Book &b, int w, int h) {
    QString key = QString("%1|%2|%3").arg(b.id).arg(w).arg(h); QHash<QString, QImage>::iterator i = kept.find(key);
    if (i != kept.end()) return *i;
    QImage im(pictureFor(b.id));
    if (!im.isNull()) im = toPanel(im.scaled(w * 2, h * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    kept.insert(key, im); return im;
}

// --- the index -------------------------------------------------------------------------------------------------------------

QString placeOf(const QString &book) {
    QString at; ask("SELECT ChapterIDBookmarked FROM content WHERE ContentID = ? AND ContentType = '6'", QVariantList() << book, [&at](QSqlQuery &q) { at = q.value(0).toString(); }); return at;
}

bool finished(const QString &book) {
    bool is = false; ask("SELECT ReadStatus FROM content WHERE ContentID = ? AND ContentType = '6'", QVariantList() << book, [&is](QSqlQuery &q) { is = q.value(0).toInt() == ui::Finished; }); return is;
}

Contents contents(const QString &book) {
    Contents c; QHash<QString, int> at; QVector<int> before;
    ask("SELECT ContentID, WordCount FROM content WHERE ContentType = '9' AND BookID = ? ORDER BY VolumeIndex", QVariantList() << book, [&](QSqlQuery &q) {
        at[q.value(0).toString()] = c.files.size(); c.files << q.value(0).toString(); before << c.total; int w = q.value(1).toInt(); c.words << w; c.total += qMax(0, w);
    });
    ask("SELECT Language FROM content WHERE ContentID = ? AND ContentType = '6'", QVariantList() << book, [&c](QSqlQuery &q) { c.language = q.value(0).toString(); });
    ask("SELECT Title, ChapterIDBookmarked, Depth FROM content WHERE ContentType = '899' AND BookID = ? ORDER BY VolumeIndex", QVariantList() << book, [&](QSqlQuery &q) {
        Entry e; e.title = q.value(0).toString().simplified(); e.place = q.value(1).toString(); e.depth = q.value(2).toInt() - 1; e.words = -1;
        e.before = at.contains(e.place.section('#', 0, 0)) ? before[at[e.place.section('#', 0, 0)]] : -1; c.entries << e;
    });
    if (c.total > 0) for (int i = 0; i < c.entries.size(); i++) {
        int to = c.total; for (int k = i + 1; k < c.entries.size(); k++) if (c.entries[k].before >= 0) { to = c.entries[k].before; break; }
        if (c.entries[i].before >= 0) c.entries[i].words = qMax(0, to - c.entries[i].before);
    }
    return c;
}

}
