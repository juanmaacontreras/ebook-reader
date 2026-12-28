#include "pace.h"

namespace atril {

// The same numbers as in the app (PACE).
static const int LEAST = 40, JUMP = 1500; static const qint64 IDLE = 5 * 60000;

void Pace::begin(int h) { habitual = h; going = false; clean = true; file = at = all = passed = 0; last = began = spent = 0; words = 0; from = to = 0; }

bool Pace::good(int w, qint64 ms) const {
    double wpm = w / (ms / 60000.), least = habitual ? habitual * .4 : 80, most = habitual ? habitual * 2.2 : 700;
    return wpm >= qMax(least, 40.) && wpm <= qMin(most, 1200.);
}

void Pace::page(qint64 now, int f, int w, int its) {
    int d = !going ? -1 : f == file ? w - at : f == file + 1 ? all - at + w : -1; bool idle = now - last > IDLE || now < last;
    file = f; at = w; all = its; last = now;
    if (!going || idle || d < 0 || d > JUMP) { going = true; restart(now); return; }
    passed += d; if (passed < LEAST) return;                 // a page with a title joins the next one
    if (clean && now > began && good(passed, now - began)) { words += passed; spent += now - began; if (!from) from = began; to = now; }
    restart(now);
}

}
