// Inside the book: what is written, where it appears, and going from one place to the next.
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"

using namespace ui;
using nickel::N;

void App::showSearch() {
    keys = Keys(); keys.done = say::search();
    keys.type = [this](QString s) { query += keys.upper ? s.toUpper() : s; keys.upper = false; drawKeys(); };
    keys.erase = [this]() { query.chop(1); drawKeys(); }; keys.shift = [this]() { keys.upper = !keys.upper; drawKeys(); };
    keys.other = [this]() { keys.set = keys.set == Keys::Letters ? Keys::Numbers : Keys::Letters; drawKeys(); }; keys.enter = [this]() { search(); };
    needText([]() {});                                     // it reads while one writes
    closeOver(); drawKeys();
}
void App::drawKeys() { over->show(Panel::Screen(), [this](Canvas &c) { return searchBox(c, query, keys, [this]() { closeOver(); }); }); }

void App::search() {
    if (query.trimmed().isEmpty()) return;
    allBook = false; resultsPage = 1; results = Results(); results.query = query.trimmed(); results.none = say::searching(); drawResults();
    needText([this]() { hits = text->find(query); showResults(); });
}

// One line for each chapter where it appears, with the first of its places.
void App::showResults() {
    results.found.clear(); results.all = allBook; int file = N.fileIndex(book), fp = N.filePage(book), fps = N.filePages(book), end = file >= 0 && file < text->files.size() ? text->files[file].text.size() : 0, upTo = fps > 0 ? qreal(end) * fp / fps : end;
    QVector<int> first; int last = -2;
    for (int i = 0; i < hits.size(); i++) {
        const Words::Hit &h = hits[i]; if (!allBook && (h.file > file || (h.file == file && h.at > upTo))) break;
        int c = chapterOf(h.file, h.at);
        if (c != last) {
            Found f; if (c >= 0) { Chapter x = chapters.chapters.value(c); f.number = x.number; f.title = x.title; } text->around(h, &f.before, &f.hit, &f.after);
            results.found << f; first << i; last = c;
        }
        results.found.last().count++;
    }
    results.pages = qMax(1, (results.found.size() + Results::ROWS - 1) / Results::ROWS); results.page = resultsPage = qBound(1, resultsPage, results.pages);
    results.none = allBook ? say::notFound() : say::notSoFar(); results.open = [this, first](int i) { openHit(first[i]); };
    drawResults();
}
void App::drawResults() {
    results.go = [this](int p) { results.page = resultsPage = p; base->redraw(); }; results.scope = [this](bool all) { allBook = all; resultsPage = 1; if (text) showResults(); };
    results.edit = [this]() { backToPage(); showSearch(); }; results.close = [this]() { backToPage(); hits.clear(); };
    whole([this](Canvas &c) { ui::results(c, results); });
}

void App::openHit(int i) { hitFrom = N.page(book); hit = i; showHit(); later(this, 300, [this]() { backToPage(); }); }

void App::showHit() {
    const Words::Hit &h = hits[hit]; Words::Point a = text->point(h.file, h.at), b = text->point(h.file, h.at + h.length - 1); QString file = text->files[h.file].id;
    nickel::Place p(bookId, file, a.n, a.m, a.offset, b.n, b.m, b.offset + 1); N.goToMark(book, p.at());
    if (N.showFound) later(this, 400, [this, file, a, b]() { if (!book || hits.isEmpty()) return; nickel::Place p(bookId, file, a.n, a.m, a.offset, b.n, b.m, b.offset + 1); N.showFound(book, p.at()); });
    Act leave = [this]() { leaveHits(); };
    over->show(Panel::Screen(), [this, leave](Canvas &c) {
        Strip s; s.title = results.query; s.count = say::of(hit + 1, hits.size()); s.close = leave;
        s.prev = [this]() { hit = (hit + hits.size() - 1) % hits.size(); showHit(); }; s.next = [this]() { hit = (hit + 1) % hits.size(); showHit(); }; return strip(c, s);
    });
}

// The cross goes back to where one was reading.
void App::leaveHits() { if (N.hideFound) N.hideFound(book); hits.clear(); closeOver(); N.goToPage(book, hitFrom); }
