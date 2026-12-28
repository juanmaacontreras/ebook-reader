// Decides what is on the screen: listens to Nickel, reads the library and shows the screens of ui/. One class, in parts:
// app.cc (the library and what goes where), book.cc (over the page), search.cc (inside the book).
#pragma once
#include <QObject>
#include "../nickel/letters.h"
#include "../ui/screens.h"
#include "library.h"
#include "panel.h"
#include "words.h"

void later(QObject *owner, int ms, const ui::Act &act);

class App : public QObject {
public:
    App(QWidget *window);
    static App *it;                                        // the only one, once Nickel's window exists

    // what Nickel tells by its hooks (src/main.cc)
    void barAsked();                                       // the middle of the page was touched

protected:
    bool eventFilter(QObject *o, QEvent *e);
    void timerEvent(QTimerEvent *e);

private:
    // app.cc
    void attach();                                         // finds Nickel's stack of views
    void viewChanged();                                    // it went to a book or came back from it
    ui::Status status() const;
    void showShelf(bool flash); void drawShelf(bool flash = false);
    void open(const ui::Book &b); void bookOptions(const ui::Book &b); void setState(const ui::Book &b, int state);
    QImage pageImage();                                    // the page, without what we put over it
    double light() const; void setLight(qreal at, bool done);

    // book.cc
    void enterBook(QWidget *view); void leaveBook(); void turned();
    void showBar(); void drawBar(); void fillBar(); void closeOver();
    void whole(const Panel::Screen &screen);               // a whole screen over the book
    void backToPage();                                     // and its end
    void jumped(int from);                                 // the page changed by a jump: the bar offers the way back
    int chapterOf(int file, int at) const;                 // the entry of the index a place belongs to
    void showIndex(); void openChapter(int i); void showLetters();
    void needText(const ui::Act &then);                    // reads the book's words once
    int minutes(int words) const;

    // search.cc
    void showSearch(); void drawKeys(); void search(); void showResults(); void drawResults(); void openHit(int i); void showHit(); void leaveHits();

    Panel *base, *over, *top;                              // a whole screen; what comes up over the page; the bar's upper part
    QWidget *book; QString bookId;                         // Nickel's view of the open book
    ui::Home home; QVector<ui::Book> books; ui::Book card, held;
    ui::Bar bar; library::Contents contents; int backTo, turns; ui::Index chapters; ui::Letters type; nickel::Letters *letters;
    QSharedPointer<Words> text; QString query; ui::Keys keys; ui::Results results; QVector<Words::Hit> hits; int hit, hitFrom, resultsPage; bool allBook;
    QImage page;                                           // the page as it was before anything went over it
    void *lamp;                                            // Nickel's light
    bool ours, barOpen; int minute;                        // ours: the shelf is what shows
};
