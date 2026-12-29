// A window of ours inside Nickel's: shows a screen of ui/, sends the e-ink only what changed and turns fingers into acts.
#pragma once
#include <QElapsedTimer>
#include <QImage>
#include <QWidget>
#include "../ui/canvas.h"

// In this Qt one that hasn't started holds whatever was in memory, and may say that it has.
struct Stopwatch : QElapsedTimer { Stopwatch() { invalidate(); } };

class Panel : public QWidget {
public:
    typedef std::function<void(ui::Canvas &)> Screen;
    typedef std::function<qreal(ui::Canvas &)> Sheet;      // returns where it begins; it ends at the bottom edge

    Panel(QWidget *window);

    // A whole screen, a sheet over it, or a sheet alone over the page (then it covers only its own part).
    void show(const Screen &screen, const Sheet &sheet = Sheet());
    void showTop(const Screen &screen, qreal height);      // a strip from the top edge, `height` units
    void redraw(bool flash = false);                       // after a change; flash: clean the whole panel
    void putAway();
    QImage shot() const;                                   // what it shows, without the finger's mark

    static ui::Look look;
    static std::function<QImage()> page;                   // what is under the sheets, the whole of it, in the panel's pixels
    std::function<void()> outside;                         // a sheet over a screen: what touching the rest does
    bool lets;                                             // a line that only tells: the page under it stays in use
    std::function<void(qreal times, QPointF by, bool done)> stretch;       // a picture under the fingers: two of them apart or together, or one that drags

protected:
    bool event(QEvent *e);
    void paintEvent(QPaintEvent *e);
    void timerEvent(QTimerEvent *e);

private:
    void begin(const QPointF &at); void move(const QPointF &at); void end(const QPointF &at);
    void press(const ui::Spot &s); void lift();             // what a finger touches turns black at once, until the screen changes or the finger leaves without doing anything
    const ui::Spot *find(const QPointF &at, ui::Spot::Kind kind) const;

    Screen screen; Sheet sheet; qreal height, top;
    qreal lid;                                             // where the sheet over a screen begins
    QImage image; QVector<ui::Spot> spots; ui::Act before, after;
    bool down, used; QPointF from; ui::Spot held; bool dragging, pulling; qreal apart; int timer, stays; Stopwatch last;
    QRect pressed; QImage under;                           // the part of the image that is black under the finger, and how it was
};
