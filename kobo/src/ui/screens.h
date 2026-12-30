// The screens of the approved design (docs/kobo-interface.md numbers them), each a function that draws itself from plain
// data. Nothing here knows about Nickel or Atril: src/app decides what they show, the gallery shows them with samples.
#pragma once
#include <QDateTime>
#include "canvas.h"

namespace ui {

enum State { ToRead, Reading, Finished };

struct Book {
    QString id, title, author;
    State state; qreal read; bool fresh;       // read: 0 to 1; fresh: just arrived, never opened
    int page, pages, minutes;                  // 0 and -1: not known
    Book() : state(ToRead), read(0), fresh(false), page(0), pages(0), minutes(-1) {}
};
// A cover at a width in the design's units, already in the panel's greys; none, an empty image.
typedef std::function<QImage(const Book &book, int width, int height)> Covers;

struct Status { QString time; int battery; bool charging; Status() : battery(100), charging(false) {} };

// --- pieces shared by several screens ---
void status(Canvas &c, const Status &s, const Act &summary, const Act &settings);
void header(Canvas &c, const QString &title, const Act &back, const Act &close = Act());
void pager(Canvas &c, int page, int pages, const std::function<void(int)> &go);

// --- 1, 2, 21: the library. Notices leave it without the page numbers and the last row's lines ---
struct Home {
    Status status; const Book *card; QVector<Book> shelf; int page, pages; bool notice; Covers cover;
    std::function<void(const Book &)> open, hold; std::function<void(int)> go; Act summary, settings;
    Home() : card(0), page(1), pages(1), notice(false) {}
    static const int FIRST = 8, NEXT = 12;     // books of the first page (under the card) and of the others
};
void home(Canvas &c, const Home &h);

// What comes up from the bottom returns where it begins; it always ends at the bottom edge.
qreal bookSheet(Canvas &c, const Book &b, const Covers &cover, const std::function<void(int)> &set, const Act &close);  // 3

// --- 5, 6: the bar over the page ---
struct Bar {
    Status status; QString chapter; qreal at; QString left, right; int backTo; qreal light;
    Act back, search, index, type, returnTo; Slide move, brightness;
    Bar() : at(0), backTo(0), light(0) {}
};
void barTop(Canvas &c, const Bar &b);
const qreal BAR_TOP = 76;                      // its height
qreal barBottom(Canvas &c, const Bar &b);

// --- 7: the index ---
struct Chapter { QString number, title; int minutes, page; int depth; Chapter() : minutes(-1), page(0), depth(0) {} };
struct Index { QVector<Chapter> chapters; int current, page; std::function<void(int)> open, go; Act close; static const int ROWS = 10; Index() : current(-1), page(1) {} };
void index(Canvas &c, const Index &x);

// --- 8: the letters of the book ---
struct Letters {
    QString family; qreal size, weight; int spacing, margins; bool justified, canWeigh;
    std::function<void(int)> font, setSpacing, setMargins; Slide setSize, setWeight; Act justify;
    Letters() : size(0), weight(0), spacing(1), margins(1), justified(true), canWeigh(true) {}
};
qreal letters(Canvas &c, const Letters &l);

// --- 9, 29, 30: a question ---
struct Ask { QString question, text, no, yes; const char *icon; Act onNo, onYes; Ask() : icon("") {} };
qreal ask(Canvas &c, const Ask &a);

// --- 10: a word ---
struct Word {
    QString word, kind; QStringList senses; QString missing; bool kept; int part;       // part: which stretch of a long definition
    qreal room;                                // under the word on the page, so as not to cover it; 0: no matter
    Act search, keep; std::function<void(int)> go;
    Word() : kept(false), part(0), room(0) {}
};
qreal word(Canvas &c, const Word &w);

// --- 11, 12, 14, 18, 19, 20, 26, 27, 28: one line at the bottom ---
struct Strip {
    const char *icon; qreal iconSize; QString title, text; QString button; const char *buttonIcon; bool quiet, wide, goes; qreal least;        // goes: by itself, in a while
    Act press, close, prev, next; QString count;
    Strip() : icon(""), iconSize(26), buttonIcon(""), quiet(false), wide(false), goes(false), least(0) {}
};
const qreal STRIP = 82;                        // its height
qreal strip(Canvas &c, const Strip &s);

qreal footnote(Canvas &c, const QString &mark, const QString &text, int part = 0, const std::function<void(int)> &go = std::function<void(int)>());     // `part`: which stretch of a long one
void figure(Canvas &c, const QImage &image, const QString &caption, const Act &close);                           // 15
QRectF figureRoom();

// --- 16, 25: letters to touch ---
struct Keys { enum Set { Letters, Numbers, Password, PasswordMore } set; bool upper; QString done; std::function<void(QString)> type; Act erase, shift, other, enter; Keys() : set(Letters), upper(false) {} };
qreal searchBox(Canvas &c, const QString &text, const Keys &k, const Act &close);                                 // 16
void password(Canvas &c, const QString &network, const QString &text, const QString &problem, const Keys &k, const Act &back, bool user = false);  // 25; user: the name that some networks ask for before the key

// --- 17: what was found ---
struct Found { QString number, title; int count; QString before, hit, after; Found() : count(0) {} };
struct Results { QString query; bool all; QVector<Found> found; int page, pages; QString none; std::function<void(int)> open, go; std::function<void(bool)> scope; Act edit, close; static const int ROWS = 5; Results() : all(false), page(1), pages(1) {} };
void results(Canvas &c, const Results &r);

// --- 22: asleep, with a word kept while reading ---
struct Rest { QString word, meaning, book, chapter; };
void rest(Canvas &c, const Rest &r);
void restCover(Canvas &c, const Book &b, const Covers &cover, const QString &chapter);  // no words yet: the book's cover

// --- 23: settings ---
struct Settings {
    qreal light, warmth; bool autoWarm; int theme; QString network, sync, about; bool canWarm;
    Slide setLight, setWarmth; Act toggleWarm, wifi, syncNow, stock, back; std::function<void(int)> setTheme;
    Settings() : light(0), warmth(0), autoWarm(true), theme(0), canWarm(true) {}
};
void settings(Canvas &c, const Settings &s);

// --- 24: networks ---
struct Network { QString name; int bars; bool locked, connected; QString note; Network() : bars(4), locked(false), connected(false) {} };
struct Wifi { bool on; QVector<Network> networks; QString note; Act toggle, back; std::function<void(const Network &)> join; Wifi() : on(false) {} };
void wifi(Canvas &c, const Wifi &w);

// --- 35: the summary of the reading ---
struct Summary {
    QString today, when, lasted; Book last;    // how much today; the last sitting: when, how long (empty: none yet) and with which book
    QVector<int> days; int day; QString week;  // how much was read each day of this week; which one is today; all of it
    int pace, usual;                           // words a minute, now and usually; 0: not known
    const Book *book; QString read; int finished;        // the one being read, if any, and for how long so far; the books finished this year
    Covers cover; Act open, back;              // open: the one being read
    Summary() : day(0), pace(0), usual(0), book(0), finished(0) {}
};
void summary(Canvas &c, const Summary &s);

// --- 31, 32, 33 and the rest that fill the screen with one thing said ---
void message(Canvas &c, const char *icon, const QString &title, const QString &text);

}
