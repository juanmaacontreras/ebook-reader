// A word or a phrase chosen on the page: what it means, keeping it, and taking the mark away.
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"

using namespace ui;
using nickel::N;

static QObjectList kobos(const char *className) { QObjectList l; foreach (QObject *o, nickel::window()->findChildren<QObject *>()) if (nickel::is(o, className)) l << o; return l; }
static QObject *menuOf(QObject *selection) { foreach (QObject *o, selection->findChildren<QObject *>() + kobos("SelectionMenuController")) if (nickel::is(o, "SelectionMenuController")) return o; return 0; }

void App::defined(const QString &what, const QString &html) {
    chosenText = what.simplified(); meaning = Meaning(html);
    if (chosenText.contains(' ') || html.contains("name=\"" + chosenText + '"', Qt::CaseInsensitive)) return;
    // Kobo looks for it only as it is written, or as if it had no accents: "anunció" would be an "anuncio".
    foreach (const QString &w, Meaning::bases(chosenText).mid(0, 30)) { Meaning m(nickel::define(w)); if (!m.empty() && m.word == w) { meaning = m; return; } }
}

// Kobo has just looked it up and would show its own window: ours takes its place. It comes here again each time the ends
// of what is chosen are moved, and when a mark already made is touched.
void App::chosen(QObject *selection) {
    foreach (QObject *o, kobos("InlineDictionaryView")) static_cast<QWidget *>(o)->hide();
    if (!book || chosenText.isEmpty()) return;
    if (over->isVisible()) closeOver();
    choice = selection; QObject *menu = menuOf(selection); bool marked = menu && N.chosenMark && !N.chosenMark(menu).isEmpty(); page = QImage();
    nickel::log("chosen '%s', menu %d, marked %d", qPrintable(chosenText), menu != 0, marked);
    over->outside = [this]() { choiceOver(); };
    if (chosenText.contains(' ')) {
        Act go = [this, marked]() { mark(marked); };
        over->show(Panel::Screen(), [this, marked, go](Canvas &c) {
            Strip s; s.wide = true; s.quiet = marked; s.button = marked ? say::unhighlight() : say::highlight(); s.buttonIcon = marked ? "trash" : "highlighter"; s.press = go; s.close = [this]() { choiceOver(); }; return strip(c, s);
        });
        return;
    }
    word = Word(); word.word = meaning.empty() ? chosenText : meaning.word; word.kind = meaning.kind; word.senses = meaning.senses; word.kept = marked; word.missing = say::noDefinition();
    int low = 0; foreach (QObject *o, kobos("SelectionHandle")) { QWidget *h = static_cast<QWidget *>(o); if (h->isVisible()) low = qMax(low, h->mapTo(nickel::window(), h->rect().bottomLeft()).y()); }
    if (low) word.room = HEIGHT - low / 2 - 6;
    word.keep = [this, marked]() { mark(marked); }; word.search = [this]() { query = chosenText; choiceOver(); search(); };
    word.go = [this](int part) { word.part = part; over->redraw(); };
    over->show(Panel::Screen(), [this](Canvas &c) { return ui::word(c, word); });
}

void App::choiceOver() {
    closeOver();
    if (choice && N.choiceOver) N.choiceOver(choice);
    choice = 0;
}

void App::mark(bool marked) {
    if (choice && !marked && N.markChosen) N.markChosen(choice, false);
    if (choice && marked && N.unmarkChosen) if (QObject *menu = menuOf(choice)) N.unmarkChosen(menu);
    choiceOver();
}
