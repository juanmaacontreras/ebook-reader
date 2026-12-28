// A word or a phrase chosen on the page: what it means, keeping it, and taking the mark away.
#include <QDir>
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "store.h"

using namespace ui;
using nickel::N;

static QObjectList kobos(const char *className) { QObjectList l; foreach (QObject *o, nickel::window()->findChildren<QObject *>()) if (nickel::is(o, className)) l << o; return l; }
static QObject *menuOf(QObject *selection) { foreach (QObject *o, selection->findChildren<QObject *>() + kobos("SelectionMenuController")) if (nickel::is(o, "SelectionMenuController")) return o; return 0; }

// Kobo looks for a word only as it is written, or as if it had no accents: "anunció" would be an "anuncio". `html`: what it found.
static Meaning meaningOf(const QString &w, const QString &html) {
    Meaning m(html); if (w.contains(' ') || html.contains("name=\"" + w + '"', Qt::CaseInsensitive)) return m;
    foreach (const QString &b, Meaning::bases(w).mid(0, 30)) { Meaning of(nickel::define(b)); if (!of.empty() && of.word == b) return of; }
    return m;
}
// Kobo brings the dictionary of its own language along with the books.
static bool hasDictionary(const QString &book) {
    QString l = "es"; library::ask("SELECT Language FROM content WHERE ContentID = ? AND ContentType = '6'", QVariantList() << book, [&l](QSqlQuery &q) { if (!q.value(0).toString().isEmpty()) l = q.value(0).toString().left(2).toLower(); });
    QStringList names("dicthtml-" + l + "*.zip"); if (l == "en") names << "dicthtml.zip"; return !QDir("/mnt/onboard/.kobo/dict").entryList(names, QDir::Files).isEmpty();
}
Meaning App::look(const QString &word) { return meaningOf(word, nickel::define(word)); }
void App::defined(const QString &what, const QString &html) { chosenText = what.simplified(); meaning = meaningOf(chosenText, html); }

// Kobo has just looked it up and would show its own window: ours takes its place. It comes here again each time the ends
// of what is chosen are moved, and when a mark already made is touched.
void App::chosen(QObject *selection) {
    foreach (QObject *o, kobos("InlineDictionaryView")) static_cast<QWidget *>(o)->hide();
    if (!book || chosenText.isEmpty()) return;
    if (over->isVisible()) closeOver();
    pace.disturb(); choice = selection; QObject *menu = menuOf(selection); bool marked = menu && N.chosenMark && !N.chosenMark(menu).isEmpty(); page = QImage();
    over->outside = [this]() { choiceOver(); };
    if (chosenText.contains(' ')) {
        Act go = [this, marked]() { mark(marked); };
        over->show(Panel::Screen(), [this, marked, go](Canvas &c) {
            Strip s; s.wide = true; s.quiet = marked; s.button = marked ? say::unhighlight() : say::highlight(); s.buttonIcon = marked ? "trash" : "highlighter"; s.press = go; s.close = [this]() { choiceOver(); }; return strip(c, s);
        });
        return;
    }
    word = Word(); word.word = meaning.empty() ? chosenText : meaning.word; word.kind = meaning.kind; word.senses = meaning.senses; word.kept = marked; word.missing = !meaning.empty() || hasDictionary(bookId) ? say::noDefinition() : say::noDictionary();
    int low = 0; foreach (QObject *o, kobos("SelectionHandle")) { QWidget *h = static_cast<QWidget *>(o); if (h->isVisible()) low = qMax(low, h->mapTo(nickel::window(), h->rect().bottomLeft()).y()); }
    if (low) word.room = HEIGHT - low / 2 - 6;
    word.keep = [this, marked]() { mark(marked); }; word.search = [this]() { query = chosenText; choiceOver(); search(); };
    word.go = [this](int part) { word.part = part; over->redraw(); };
    over->show(Panel::Screen(), [this](Canvas &c) { return ui::word(c, word); });
}

void App::choiceOver(bool gone) {
    closeOver();
    if (choice && !gone && N.redrawMark) N.redrawMark(choice);          // Kobo takes a mark off the page while it is chosen
    if (choice && N.choiceOver) N.choiceOver(choice);
    choice = 0;
}

void App::mark(bool marked) {
    if (book && !chosenText.contains(' ')) {               // for the asleep screen: what it means and where it was
        QVariantMap words = store::get("words").toMap(), k; int c = N.tocIndex(book); if (c < 0 || c >= contents.entries.size()) c = chapterOf(N.fileIndex(book), 0);
        k["word"] = meaning.empty() ? chosenText : meaning.word; k["meaning"] = meaning.senses.value(0); k["chapter"] = c >= 0 && c < contents.entries.size() ? contents.entries[c].title : QString();
        if (marked) words.remove(bookId + '|' + chosenText); else words[bookId + '|' + chosenText] = k;
        store::set("words", words);
    }
    if (choice && !marked && N.markChosen) N.markChosen(choice, false);
    if (choice && marked && N.unmarkChosen) if (QObject *menu = menuOf(choice)) { if (N.chosenMark) unmarked(N.chosenMark(menu)); N.unmarkChosen(menu); }
    if (atril::isBook(bookId)) later(this, 3000, [this]() { talk(true); });         // one may be marking several
    choiceOver(marked);
}
