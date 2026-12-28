// How fast he reads, page by page, as the app measures it (client/src/data/sessions.ts, SessionTracker): only clean
// stretches count, from one page to a later one, at a speed that can be believed.
#pragma once
#include <QtGlobal>

namespace atril {

class Pace {
public:
    Pace() { begin(0); }
    void begin(int habitual);                  // a book was opened; habitual: his words a minute in its language, 0 if not known
    // The page that shows begins after `words` words of the text file `file`, which has `all`; `now` in milliseconds.
    void page(qint64 now, int file, int words, int all);
    void lose() { going = false; }             // what follows isn't one page after the other: it slept, he jumped
    void disturb() { clean = false; }          // there was something over the page: it isn't timed
    int words; int seconds() const { return int((spent + 500) / 1000); }          // what was timed
    qint64 from, to;                           // when the first page that counts was opened and the last one was turned
private:
    bool good(int words, qint64 ms) const;
    void restart(qint64 now) { began = now; passed = 0; clean = true; }
    int habitual; bool going, clean; int file, at, all, passed; qint64 last, began, spent;
};

}
