// Over the page: the bar, and what comes up from it.
#include <QRegularExpression>
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "lastpage.h"
#include "store.h"

using namespace ui;
using nickel::N;

static const int KEEP_WAY_BACK = 12;                       // page turns after which a jump is where one reads

void App::enterBook(QWidget *view) {
    book = view; bookId = nickel::openBook(); way = Way(); away = false; turns = 0; text.clear(); chapter.clear(); hits.clear(); readContents(); arriving = Act(); pace.begin(paceIn(contents.language));
    ready = touched = moved = marksDue = false; spot = Way(); offered.clear(); turnedAt.clear();
    nickel::listen(view, "readerDoneLoading()", [this, view](void **) { later(this, 0, [this, view]() { if (book == view) opened(); }); });
    nickel::listen(view, "pageChanged(int)", [this](void **) { later(this, 0, [this]() { turned(); }); });
    later(this, 6000, [this, view]() { if (book == view) opened(); });       // a book that never says it is ready
    talk();                                                // while it loads: where it goes on is usually known before its page is there
}

// Its page is ready, and the shelf still over it: one sees at once the page where it goes on, not another one first.
void App::opened() {
    if (ready) return;
    ready = true; atFile = N.fileIndex(book); atPage = N.chapterPage(book); if (goOn()) return;
    reveal();                                              // if Atril is still to answer, it goes there then
}
// Nickel counts the pages since the whole screen last blinked, and it blinks at 0. This page comes with that blink, which
// cleans the shelf from under it, and not the first one turned; after that, the next is a chapter away. If its picture was
// already there it had that blink: the real one takes its place and nothing is seen.
void App::reveal() {
    if (!ours) return;
    Way now = here(), left = leftAt(); bool there = where == PAGE && now.n && now.file == left.file && now.n == left.n && now.m == left.m && now.offset == left.offset; if (where == PAGE) nickel::log("its page was %s", there ? "there" : "another");
    ours = false; if (there) calm(); else { if (N.blinkNow && N.blinkLater) N.blinkNow(book); later(this, 300, [this]() { calm(); }); }
    base->putAway(); atFile = N.fileIndex(book); atPage = N.chapterPage(book); timePage(); if (marksDue) showMarks();
    if (there) later(this, 0, [this]() { for (int i = 0; i < early.size(); i++) nickel::touch(early[i].first, early[i].second); early.clear(); }); else early.clear();
}

void App::calm() { if (book && N.blinkNow && N.blinkLater) { N.blinkNow(book); N.blinkLater(book); } }

// Not drawing already when Nickel goes to its own first screen: ours comes over it, with one blink and not two.
void App::closeBook() { under(false); N.closeBook(); later(this, 1500, [this]() { under(rest != Awake || !base->isVisible()); }); }

void App::leaveBook() {
    keepPace(); keepPlace(); arriving = Act();
    closeOver(); if (!ours) base->putAway(); book = 0; bookId.clear(); ready = false; letters = 0; text.clear(); chapter.clear(); hits.clear(); sendNow();
}

void App::turned() {
    if (!book) return;
    page = QImage(); int file = N.fileIndex(book), at = N.chapterPage(book); bool same = file == atFile && at == atPage;
    if (arriving) { if (!same) { int its = ++trip; later(this, 300, [this, its]() { if (trip == its) arrived(); }); } return; }       // it may go by the beginning of its chapter
    if (ours || same) return;                              // it is still being opened, or only drawn again
    atFile = file; atPage = at; turnedAt = QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"); touched = moved = true; spot = Way();
    timePage(); if (way.page && ++turns > KEEP_WAY_BACK) { way = Way(); away = false; }
    if (barOpen) drawBar(); else goOn();
}

void App::closeOver() { barOpen = false; over->outside = Act(); over->putAway(); top->putAway(); page = QImage(); pace.disturb(); if (home.notice && ours && where == SHELF && !base->outside) drawShelf(); }
void App::whole(const Panel::Screen &s) { closeOver(); base->show(s); }
void App::backToPage() { base->putAway(); }

void App::needText(const Act &then) {
    if (text) { then(); return; }
    QString id = bookId; Words::read(this, id, contents.files, [this, id, then](QSharedPointer<Words> t) { if (bookId != id) return; text = t; then(); });
}

// --- the bar ---------------------------------------------------------------------------------------------------------------

// At the pace Atril measured in all his devices, or at a usual one.
int App::minutes(int words, const QString &language) const { int pace = paceIn(language); return qMax(1, qRound(words / (pace ? double(pace) : 230.))); }

int App::chapterOf(int file, int at) const {
    int best = -1; (void)at;
    for (int i = 0; i < contents.entries.size(); i++) { int f = contents.files.indexOf(contents.entries[i].place.section('#', 0, 0)); if (f >= 0 && f <= file) best = i; }
    return best;
}

void App::barAsked() { if (following) return; if (over->isVisible()) closeOver(); else if (book) showBar(); }

void App::showBar() {
    barOpen = true; bar.back = [this]() { keepPlace(); keepPage(); closeBook(); };
    bar.search = [this]() { showSearch(); }; bar.index = [this]() { showIndex(); }; bar.type = [this]() { showLetters(); };
    bar.move = [this](qreal at, bool done) {
        if (!book) return;
        int all = N.pages(book), p = 1 + qRound(at * (all - 1)), now = N.page(book); bar.at = at; bar.left = say::page(p); bar.right = "de " + say::number(all);
        if (contents.total > 0) { int w = at * contents.total, c = -1; for (int i = 0; i < contents.entries.size(); i++) if (contents.entries[i].before >= 0 && contents.entries[i].before <= w) c = i; if (c >= 0) bar.chapter = contents.entries[c].title; }
        if (!done) { over->redraw(); return; }
        if (p != now) { remember(); goToPage(p); } else drawBar();
    };
    bar.returnTo = [this]() { goBack(); };
    bar.brightness = [this](qreal at, bool done) { bar.light = at; setLight(at, done); over->redraw(); };
    drawBar();
}

void App::fillBar() {
    int p = N.page(book), all = N.pages(book), file = N.fileIndex(book), c = N.tocIndex(book);
    bar.status = status(); bar.at = all > 1 ? qBound(0., qreal(p - 1) / (all - 1), 1.) : 0; bar.backTo = way.page; bar.light = light();
    if (c < 0 || c >= contents.entries.size()) c = chapterOf(file, 0);
    bar.chapter = c >= 0 && c < contents.entries.size() ? contents.entries[c].title : N.chapterTitle(book);
    bar.left = say::page(p); bar.right = "de " + say::number(all);
    if (contents.total <= 0) readContents();                              // Nickel counts the words the first time a book is opened
    if (way.page || contents.total <= 0) return;
    int read = qreal(p - 1) / qMax(1, all) * contents.total;                 // Nickel's pages all have the same words
    int end = contents.total; for (int i = c + 1; c >= 0 && i < contents.entries.size(); i++) if (contents.entries[i].before > read) { end = contents.entries[i].before; break; }
    bar.left = say::leftInChapter(minutes(end - read, contents.language)); bar.right = say::leftInBook(minutes(contents.total - read, contents.language));
}

void App::drawBar() {
    if (!book) return;
    fillBar();
    top->showTop([this](Canvas &c) { barTop(c, bar); }, BAR_TOP);
    over->show(Panel::Screen(), [this](Canvas &c) { return barBottom(c, bar); });
}


// --- jumps -------------------------------------------------------------------------------------------------------------------

App::Way App::here() const { Way w; QString file; w.page = N.page(book); w.file = N.fileIndex(book); if (!nickel::here(&file, &w.n, &w.m, &w.offset)) w.n = 0; return w; }
void App::go(const Way &w) {
    if (!book || !w.page) return;
    if (w.n && w.file < contents.files.size()) { nickel::Place p(bookId, contents.files[w.file], w.n, w.m, w.offset); N.goToMark(book, p.at()); } else goToPage(w.page);
}
void App::remember() { turns = 0; if (!way.page) way = here(); saw(offered); }       // a jump of his own, with that place offered: he chose
void App::goBack() { Way w = way; bool chosen = away; way = Way(); away = false; go(w); if (chosen) stay(w); }

// Kobo gives each file of the book as many pages as its words fill, whatever it really takes. Within the chapter one is in it is
// enough to turn its pages; to another one, by a sentence of that page: asked for a chapter's first page, Kobo goes to one before it, empty.
void App::goToPage(int p) {
    if (contents.total <= 0 || !N.pagesOf) { N.goToPage(book, p); return; }
    int f = 0, its = 1; for (; f < contents.words.size(); f++) { its = N.pagesOf(book, qMax(0, contents.words[f])); if (p <= its || f == contents.words.size() - 1) break; p -= its; }
    if (f == N.fileIndex(book)) { int k = N.chapterPages(book); N.goToChapterPage(book, qBound(1, 1 + (p - 1) * k / its, k)); return; }
    QSharedPointer<Words> t = Words::readNow(Words::fileOf(bookId), QStringList(contents.files[f])); Words::Point there = t->point(0, t->atWord(0, (p - .5) / its * t->files[0].words));
    Way w; w.page = p; w.file = f; w.n = qMax(1, there.n); w.m = qMax(1, there.m); go(w);
}

// --- the index ---------------------------------------------------------------------------------------------------------------

static int roman(const QString &s) {
    static const char *N = "IVXLCDM"; static const int V[] = { 1, 5, 10, 50, 100, 500, 1000 }; int r = 0, last = 0;
    for (int i = s.size() - 1; i >= 0; i--) { const char *p = strchr(N, s[i].toLatin1()); if (!p || !*p) return 0; int v = V[p - N]; r += v < last ? -v : v; last = qMax(last, v); }
    return r;
}
// "Capítulo 46. El crédito ilimitado" is the number 46 and a title.
static void split(const QString &whole, QString *number, QString *title) {
    static const QRegularExpression CHAPTER(QString::fromUtf8("^(?:cap[ií]tulo|chapter|cap\\.?)\\s+(\\d+|[IVXLCDM]+)\\b\\s*[.:–—-]*\\s*(\\S.*)$"), QRegularExpression::CaseInsensitiveOption),
        PLAIN(QString::fromUtf8("^(\\d+|[IVXLCDM]+)\\s*[.):–—-]+\\s*(\\D.*)$"));
    *title = whole; QRegularExpressionMatch m = CHAPTER.match(whole); if (!m.hasMatch()) m = PLAIN.match(whole);
    if (!m.hasMatch()) return;
    QString n = m.captured(1); if (!n[0].isDigit()) { int r = roman(n.toUpper()); if (!r) return; n = QString::number(r); }
    if (n.size() > 3) return;
    *number = n; *title = m.captured(2); (*title)[0] = (*title)[0].toUpper();
}

void App::readContents() {
    contents = library::contents(bookId); chapters = Index();
    foreach (const library::Entry &e, contents.entries) { Chapter c; split(e.title, &c.number, &c.title); c.minutes = e.words < 0 ? -1 : minutes(e.words, contents.language); c.depth = e.depth; chapters.chapters << c; }
}

void App::showIndex() {
    int now = N.tocIndex(book); if (now < 0) now = chapterOf(N.fileIndex(book), 0);
    chapters.current = now; chapters.page = 1 + qMax(0, now) / Index::ROWS; chapters.close = [this]() { backToPage(); };
    chapters.go = [this](int p) { chapters.page = p; base->redraw(); }; chapters.open = [this](int i) { openChapter(i); };
    whole([this](Canvas &c) { ui::index(c, chapters); });
}

void App::openChapter(int i) {
    if (!book || i < 0 || i >= contents.entries.size()) return;
    nickel::Place p(bookId, contents.entries[i].place, 1, 1, 0);
    remember(); barOpen = true; N.goToMark(book, p.at()); later(this, 300, [this]() { backToPage(); if (barOpen) drawBar(); });
}

// --- the letters ---------------------------------------------------------------------------------------------------------------

static int third(int at, int steps) { return steps < 2 ? 1 : qBound(0, int(3. * at / steps), 2); }
static int fromThird(int i, int steps) { return qBound(0, qRound((i * 2 + 1) / 6. * steps - .5), steps - 1); }

void App::showLetters() {
    if (!letters) letters = new nickel::Letters(book);
    lastpage::forget();                                    // they are of every book: no page is as it was
    if (!letters->ok()) return;
    type = ui::Letters(); letters->read(); type.size = letters->sizes > 1 ? qreal(letters->size) / (letters->sizes - 1) : 0;
    type.spacing = third(letters->spacing, letters->spacings); type.margins = third(letters->margins, letters->marginSteps);
    { nickel::Options o(N.readingPrefs); type.justified = !o.at() || !N.alignment || N.alignment(o.at()) != "left"; }        // what a book whose letters were never touched has
    library::ask("SELECT ReadingAlignment FROM content_settings WHERE ContentID = ?", QVariantList() << bookId, [this](QSqlQuery &q) { type.justified = q.value(0).toString() != "left"; });
    Act draw = [this]() { type.family = letters->family; type.weight = letters->weight; type.canWeigh = letters->canWeigh; over->show(Panel::Screen(), [this](Canvas &c) { return ui::letters(c, type); }); };
    type.font = [this, draw](int d) { int n = letters->families.size(); letters->setFamily(letters->families[(qMax(0, letters->families.indexOf(letters->family)) + d + n) % n]); draw(); };
    type.setSize = [this, draw](qreal at, bool done) { type.size = at; draw(); if (done) letters->setSize(qRound(at * (letters->sizes - 1))); };
    type.setWeight = [this, draw](qreal at, bool done) { letters->weight = at; draw(); if (done) letters->setWeight(at); };
    type.setSpacing = [this, draw](int i) { if (i == type.spacing) return; type.spacing = i; draw(); letters->setSpacing(fromThird(i, letters->spacings)); };
    type.setMargins = [this, draw](int i) { if (i == type.margins) return; type.margins = i; draw(); letters->setMargins(fromThird(i, letters->marginSteps)); };
    type.justify = [this, draw]() { type.justified = !type.justified; draw(); letters->setJustified(type.justified); };
    closeOver(); draw();
}
