// The summary: today and the last sitting, the week, and the book being read. Atril adds it up from all the devices and tells it
// with the rest (atril.cc); what it told last is kept, and this Kobo counts on from there, so it is right without Wi-Fi.
#include "../nickel/nickel.h"
#include "../ui/strings.h"
#include "app.h"
#include "store.h"

using namespace ui;

static int minutesOf(int seconds) { return (seconds + 30) / 60; }

void App::showSummary() { where = SUMMARY; base->outside = Act(); drawSummary(); talk(true); }

void App::drawSummary() {
    shelved();
    QMap<QString, int> own; library::ask("SELECT ContentID, TimeSpentReading FROM content WHERE ContentType = '6' AND TimeSpentReading >= 60", QVariantList(), [&own](QSqlQuery &q) { own[q.value(0).toString()] = q.value(1).toInt() / 60; });
    QString id = home.card ? card.id : QString(); QDateTime now = QDateTime::currentDateTime(); atril::Count n = atril::count(store::get("summary").toMap(), now, own, id, atril::Sitting::of(store::get("sat").toMap()));
    sum = Summary(); sum.back = [this]() { showShelf(false); }; sum.cover = library::cover; sum.days = n.days; sum.day = n.today; sum.today = say::exactly(minutesOf(n.days[n.today])); sum.week = say::exactly(minutesOf(n.week)); sum.finished = n.finished; sum.pace = n.pace; sum.usual = n.usual;
    if (n.last.counts()) {
        sum.last.id = n.last.book; sum.last.title = n.last.title; sum.last.author = n.last.author; foreach (const Book &b, books) if (b.id == n.last.book) sum.last = b;
        sum.when = say::sat(n.last.from, n.last.to, now.date()); sum.lasted = say::exactly(minutesOf(n.last.seconds()));
    }
    if (home.card) {
        sum.book = &card; sum.open = [this]() { open(card); }; int read = atril::isBook(id) ? n.book : 60 * own.value(id);       // of one that came by cable, only this Kobo knows
        if (read >= 60) sum.read = say::readSoFar(minutesOf(read));
    }
    bool nothing = !n.week && !n.last.counts() && sum.read.isEmpty() && !n.finished;
    base->show([this, nothing](Canvas &c) { if (nothing) { header(c, say::summary(), sum.back); message(c, "chart", say::noReading(), say::noReadingText()); } else ui::summary(c, sum); });
}
