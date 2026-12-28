// Decides what is on the screen: listens to Nickel, reads the library and shows the screens of ui/. One class, in parts:
// app.cc (the library and what goes where), alone.cc (what comes by itself: sleep, cable, battery, Kobo's questions), settings.cc, book.cc (over the page), page.cc (what the page has besides words),
// marks.cc (words and phrases), search.cc and atril.cc (the link with Atril).
#pragma once
#include <QObject>
#include <QPointer>
#include "../atril/pace.h"
#include "../atril/talk.h"
#include "../nickel/letters.h"
#include "../ui/screens.h"
#include "library.h"
#include "meaning.h"
#include "panel.h"
#include "words.h"

void later(QObject *owner, int ms, const ui::Act &act);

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
    void ended();                                          // the page after the last one was asked for
    enum Rest { Awake, Asleep, Off, Empty, Lent };         // Lent: the storage is in the PC's hands
    void rests(Rest why);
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
    void open(const ui::Book &b); void bookOptions(const ui::Book &b); void setState(const ui::Book &b, int state); void libraryChanged();
    QImage pageImage();                                    // the page, without what we put over it
    double light() const; void setLight(qreal at, bool done);

    // alone.cc
    void listenAlone(); void wakes(); void cover(Rest why); void notice(const ui::Strip &s, const char *what); void noticeWaiting(); void noticeOver(const char *what); void batteryIs(int level);
    void sheet(const Panel::Sheet &s, const ui::Act &outside); void asks(QWidget *dialog); void answer(QWidget *dialog, bool yes);

    // summary.cc
    void showSummary(); void drawSummary();

    // settings.cc
    void showSettings(); void fillSettings(); void settingsChanged(); void applyTheme(); void syncNow(); void askStock(); void listenToKobo();
    qreal warmth() const;
    void showNetworks(); void drawNetworks(); void showKey(const QString &network, const QString &problem); void writeKey(const QString &network, const QString &problem, bool asks, bool user); void joined(bool well);

    // book.cc
    void enterBook(QWidget *view); void leaveBook(); void turned();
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
    void talk(bool news = false); void heard(const atril::Answer &a, const QString &asked, const QStringList &marks);
    void goOn(const atril::Answer::Place &p); void followed(const QString &by = QString()); void arrived();
    QString chapterName(int file, bool inText) const;      // "Capítulo 54", or its title; inText: as the middle of a sentence says it
    void unmarked(const QString &id); int paceIn(const QString &language) const; void timePage(); void keepPace();
    void offerVersion(); void getVersion();

    // search.cc
    void showSearch(); void drawKeys(); void search(); void showResults(); void drawResults(); void openHit(int i); void showHit(); void leaveHits();

    Panel *base, *over, *top, *lid;                        // a whole screen; what comes up over it or over the page; the bar's upper part; over everything, while nobody can use it
    QWidget *book; QString bookId;                         // Nickel's view of the open book
    enum { SHELF, SUMMARY, SETTINGS, NETWORKS, KEY } where;         // which of our whole screens, while no book is open
    ui::Summary sum; ui::Settings set; ui::Wifi nets; QString joining, person, secret; bool keyed, searched, syncing, syncFailed;       // joining: the network we are waiting for; keyed: with a key just written
    ui::Home home; QVector<ui::Book> books; ui::Book card, held;
    ui::Bar bar; library::Contents contents; Way way; int turns; ui::Index chapters; ui::Letters type; nickel::Letters *letters;
    QSharedPointer<Words> text; QString query; ui::Keys keys; ui::Results results; QVector<Words::Hit> everywhere, hits; int hit, resultsPage; Way hitFrom; bool allBook;
    Rest rest; QPointer<QWidget> restView, asking, told; ui::Rest kept; ui::Book last; QString lastChapter; ui::Strip note, waiting; QString noted, waits;      // asking: Kobo's window that our question speaks for; told: its last one that only tells; noted: what the line at the bottom is about; waiting: the one for when it wakes up
    QPointer<QObject> choice; QString chosenText; Meaning meaning; ui::Word word;      // what is chosen on the page
    QImage picture; QString caption; qreal zoom; QPointF middle;       // the picture at full screen
    QImage page;                                           // the page as it was before anything went over it
    void *lamp;                                            // Nickel's light
    QElapsedTimer opening;                                 // since a book was touched
    bool ours, barOpen, following, refreshing, taking, stale, swallow; int minute;        // ours: the shelf is what shows; following: a link; refreshing: the shelf is about to be read again; taking: the page's image is being made; stale: it has to be; swallow: this finger isn't for the page
    bool talking, again, touched; QString turnedAt, bringing, askedFor; QElapsedTimer answered; int atFile, atPage; QPointer<QWidget> resume; ui::Act arriving;      // touched: he turned a page since the book was opened or the Kobo woke up; turnedAt: when the page that shows was; bringing: what the sync that runs is to bring; arriving: what to do once at the place read elsewhere; askedFor, answered: the book of the last talk and how long ago it was; atFile, atPage: the page that shows
    atril::Pace pace; QSharedPointer<Words> chapter;       // how fast he reads, by the text of the chapter that is open
};
