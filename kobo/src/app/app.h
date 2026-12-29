// Decides what is on the screen: listens to Nickel, reads the library and shows the screens of ui/. One class, in parts:
// app.cc (the library and what goes where), alone.cc (what comes by itself: sleep, cable, battery, Kobo's questions), settings.cc, book.cc (over the page), page.cc (what the page has besides words),
// marks.cc (words and phrases), search.cc and atril.cc (the link with Atril).
#pragma once
#include <QObject>
#include <QPointer>
#include <QSet>
#include "../atril/count.h"
#include "../atril/pace.h"
#include "../atril/talk.h"
#include "../nickel/letters.h"
#include "../nickel/nickel.h"
#include "../ui/screens.h"
#include "library.h"
#include "meaning.h"
#include "panel.h"
#include "words.h"

void later(QObject *owner, int ms, const ui::Act &act);

struct Coming { nickel::Kept mark; QString drop; Coming() { mark.n = 0; } };       // a mark of another device on its way into Kobo's: one to keep, one to drop, or one in place of the other

class App : public QObject {
public:
    App(QWidget *window);
    static App *it;                                        // the only one, once Nickel's window exists
    static Meaning look(const QString &word);              // in Kobo's dictionary, also by the word it comes from

    // what Nickel tells by its hooks (src/main.cc)
    void barAsked();                                       // the middle of the page was touched
    void defined(const QString &word, const QString &html);        // what the dictionary says of what is chosen
    void chosen(QObject *selection);                       // a word or a phrase was chosen on the page

    bool linkTouched(const void *mark);                    // false: don't follow it, it was a note
    void webTouched(const QString &address);
    bool pictureHeld(const QPoint &at);                    // false: there is none there
    void ended(bool closing = false);                      // the page after the last one was asked for, or the book is being closed
    enum Rest { Awake, Asleep, Off, Empty, Lent };         // Lent: the storage is in the PC's hands
    void resting() { keepPlace(); keepPage(); under(true); }           // Kobo is about to show that it sleeps
    void rests(Rest why);
    void keepPlace();                                      // where the open book is, before its page goes
    void keepPage();                                       // and how it looks, for the next time that it is opened
    void plugged(bool toPc);                               // a cable that charges
    void tells(QWidget *dialog);                           // Kobo made a window that only tells something
    void resumes(QWidget *dialog);                         // Kobo asks whether to go on where the book was left elsewhere

protected:
    bool eventFilter(QObject *o, QEvent *e);
    void timerEvent(QTimerEvent *e);

private:
    // app.cc
    void attach();                                         // finds Nickel's stack of views
    void viewChanged();                                    // it went to a book or came back from it
    ui::Status status() const;
    void readBooks(); void fill(ui::Book *b, QString *chapter = 0) const;           // fill: the time left of a book and the chapter one is in
    void showShelf(bool flash); QVector<ui::Book> shelved(); void drawShelf(bool flash = false);
    void under(bool draws);                                // whether Nickel draws its own screens, under ours
    void open(const ui::Book &b); void bookOptions(const ui::Book &b); void setState(const ui::Book &b, int state); void libraryChanged();
    QImage pageImage();                                    // the page, without what we put over it
    double light() const; void setLight(qreal at, bool done);

    // alone.cc
    void listenAlone(); void wakes(); void cover(Rest why); void notice(const ui::Strip &s, const char *what); void noticeWaiting(); void noticeOver(const char *what); void goesAlone(); void batteryIs(int level);
    void sheet(const Panel::Sheet &s, const ui::Act &outside); void asks(QWidget *dialog); void answer(QWidget *dialog, bool yes);

    // summary.cc
    void showSummary(); void drawSummary();

    // settings.cc
    void showSettings(); void fillSettings(); void settingsChanged(); void applyTheme(); void syncNow(); void askStock(); void listenToKobo();
    qreal warmth() const;
    void showNetworks(); void drawNetworks(); void showKey(const QString &network, const QString &problem); void writeKey(const QString &network, const QString &problem, bool asks, bool user); void joined(bool well);

    // book.cc
    void enterBook(QWidget *view); void opened(); void reveal(); void calm(); void closeBook(); void leaveBook(); void turned();      // opened: its page is ready, under the shelf; reveal: and it shows; calm: no blink now
    void showBar(); void drawBar(); void fillBar(); void closeOver();
    void whole(const Panel::Screen &screen);               // a whole screen over the book
    void backToPage();                                     // and its end
    struct Way { int page, file, n, m, offset; Way() : page(0), file(0), n(0), m(0), offset(0) {} };     // to a place in the book: its page is only for people, Kobo's numbers are an estimate
    Way here() const; void go(const Way &w); void goToPage(int page);
    void remember(); void goBack();                        // before a jump; the way back, that the bar offers
    int chapterOf(int file, int at) const;                 // the entry of the index a place belongs to
    void readContents(); void showIndex(); void openChapter(int i); void showLetters();
    void needText(const ui::Act &then);                    // reads the book's words once
    int minutes(int words, const QString &language) const;

    // marks.cc
    void choiceOver(bool gone = false); void mark(bool marked);        // nothing is chosen any more (gone: nor marked); keeps what is chosen, or lets go of it

    // page.cc
    void showNote(const Words::Note &note, int part);
    void drawPicture(bool fast = false);

    // atril.cc
    void talk(bool news = false); void heard(const atril::Answer &a, const atril::Talk &said); void askNames(const QString &library); void askName(const QStringList &ids, const QString &library); void sendNow(); bool pending() const;       // pending: something was done here that Atril doesn't know
    void notePlace(const Way &w); void stay(const Way &w); void saw(const QString &at); Way leftAt() const;       // stay: he chose this page, for every device; saw: he knows of that place of another one; leftAt: where the open book was left here
    bool heardPlaces(const atril::Answer &a, const atril::Talk &said); bool goesOn(const QString &id) const; bool goOn(); void follow(const QString &by, const QString &at, int wait); void arrived(); bool shows(const Way &w) const;      // goesOn: that book was left further on another device; goOn: true, on its way to where the book was left elsewhere; shows: that place is on this page
    void chose(const QString &id, int state); void heardStates(const atril::Answer &a, const atril::Talk &said); void upTo(const atril::Answer &a, const QString &what);
    QStringList fresh() const; void takeMarks(const atril::Answer &a); void keepMarks(); void showMarks();        // the marks of the other devices, into Kobo's
    QString chapterName(int file, bool inText) const;      // "Capítulo 54", or its title; inText: as the middle of a sentence says it
    void unmarked(const QString &id); int paceIn(const QString &language) const; void timePage(); void keepPace();
    void offerVersion(); void getVersion();

    // search.cc
    void showSearch(); void drawKeys(); void search(); void showResults(); void drawResults(); void openHit(int i); void showHit(); void leaveHits();

    Panel *base, *over, *top, *lid;                        // a whole screen; what comes up over it or over the page; the bar's upper part; over everything, while nobody can use it
    QWidget *book; QString bookId;                         // Nickel's view of the open book
    enum { SHELF, SUMMARY, SETTINGS, NETWORKS, KEY, PAGE } where;   // which of our whole screens, while no book is open; PAGE: the picture of where the one being opened was left
    ui::Summary sum; ui::Settings set; ui::Wifi nets; QString joining, person, secret; bool keyed, searched, syncing, syncFailed;       // joining: the network we are waiting for; keyed: with a key just written
    ui::Home home; QVector<ui::Book> books; ui::Book card, held;
    ui::Bar bar; library::Contents contents; Way way; int turns; ui::Index chapters; ui::Letters type; nickel::Letters *letters;
    QSharedPointer<Words> text; QString query; ui::Keys keys; ui::Results results; QVector<Words::Hit> everywhere, hits; int hit, resultsPage; Way hitFrom; bool allBook;
    Rest rest; QPointer<QWidget> restView, asking, told; ui::Rest kept; ui::Book last; QString lastChapter; ui::Strip note, waiting; QString noted, waits;      // asking: Kobo's window that our question speaks for; told: its last one that only tells; noted: what the line at the bottom is about; waiting: the one for when it wakes up
    QPointer<QObject> choice; QString chosenText; Meaning meaning; ui::Word word;      // what is chosen on the page
    QImage picture; QString caption; qreal zoom; QPointF middle;       // the picture at full screen
    QImage page;                                           // the page as it was before anything went over it
    void *lamp;                                            // Nickel's light
    Stopwatch opening;                                     // since a book was touched
    QPointF finger; QList<QPair<QPointF, QPointF> > early;         // the fingers on that picture, from where to where: they are for the page
    bool ours, barOpen, following, refreshing, taking, stale, swallow; int minute, lines;        // ours: the shelf is what shows; following: a link; refreshing: the shelf is about to be read again; taking: the page's image is being made; stale: it has to be; swallow: this finger isn't for the page
    bool talking, again, behind; int tries; QString bringing, askedFor; QSet<QString> refused; Stopwatch answered; QPointer<QWidget> resume;       // behind: Kobo's own sync has something to bring; tries: left for a Wi-Fi that has just come; refused: what Atril was told and couldn't take; bringing: what the sync that runs is to bring; askedFor, answered: the book of the last talk and how long ago it was
    bool ready, touched, moved, away; int atFile, atPage, trip; Way spot; QString turnedAt, offered; ui::Act arriving;       // ready: its page is there; touched: he turned a page since the book was opened or the Kobo woke up; moved: since its place was last noted; away: the way back is to where one was here, before going where another device was; atFile, atPage: the page that shows, spot: where it begins, turnedAt: since when; offered: the place that was offered; arriving: what to do once at the place read elsewhere
    QList<Coming> found; bool keeping; QVariantMap keptUpTo; QStringList keptOf; bool keepMore, keptHere, marksDue, naming; int rounds; QHash<QString, int> nameless;       // keeping: they are being found and written; the rest, what to note once they are all there
    atril::Pace pace; QSharedPointer<Words> chapter;       // how fast he reads, by the text of the chapter that is open
    atril::Sitting sat;                                    // this time with the open book
};
