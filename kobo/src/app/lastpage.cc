#include "lastpage.h"
#include <QCryptographicHash>
#include <QDir>
#include <QRunnable>
#include <QThreadPool>
#include "library.h"
#include "panel.h"

namespace lastpage {

static const int KEPT = 6;                                 // books

static QString folder() { return library::OURS + "/pages"; }
static QString fileOf(const QString &book) { return folder() + '/' + QCryptographicHash::hash(book.toUtf8(), QCryptographicHash::Md5).toHex() + ".png"; }
static QString lastBook, lastKey; static QImage last;      // the one just closed is the one most often opened again

// Kobo's database names the text file from inside the book, and Nickel with the book before it: its own name is enough.
static QString keyOf(const QString &place) { return place.section('#', 0, 0).section('/', -1).section('!', -1) + '#' + place.section('#', 1) + (Panel::look.dark ? " dark" : ""); }

struct Writer : QRunnable {
    QString file, key; QImage page;
    void run() {
        QImage g(page.size(), QImage::Format_Indexed8); QVector<QRgb> greys; for (int i = 0; i < 256; i++) greys << qRgb(i, i, i);
        g.setColorTable(greys); g.setText("place", key);
        for (int y = 0; y < g.height(); y++) { const QRgb *p = (const QRgb *)page.constScanLine(y); uchar *q = g.scanLine(y); for (int x = 0; x < g.width(); x++) q[x] = qGray(p[x]); }
        QDir().mkpath(folder()); if (!g.save(file + ".new", "PNG", 70)) { QFile::remove(file + ".new"); return; }
        QFile::remove(file); QFile::rename(file + ".new", file);
        QStringList all = QDir(folder()).entryList(QStringList("*.png"), QDir::Files, QDir::Time); foreach (const QString &old, all.mid(KEPT)) QFile::remove(folder() + '/' + old);
    }
};

void keep(const QString &book, const QString &place, const QImage &page) {
    QString key = keyOf(place); if (page.isNull() || (book == lastBook && key == lastKey && page == last)) return;
    lastBook = book; lastKey = key; last = page.convertToFormat(QImage::Format_RGB32);
    Writer *w = new Writer; w->file = fileOf(book); w->key = key; w->page = last; QThreadPool::globalInstance()->start(w);
}

QImage of(const QString &book, const QString &place) {
    QString key = keyOf(place); if (book == lastBook) return key == lastKey ? last : QImage();
    QImage im(fileOf(book)); return im.text("place") == key ? im.convertToFormat(QImage::Format_RGB32) : QImage();
}

void forget() { lastBook.clear(); last = QImage(); foreach (const QString &f, QDir(folder()).entryList(QDir::Files)) QFile::remove(folder() + '/' + f); }

}
