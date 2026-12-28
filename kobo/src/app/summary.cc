// The summary: the book being read and when it ends at this pace, the week, and the books of the year. Atril adds it up from
// all the devices and tells it with the rest (atril.cc); what it told last is kept, so it is there without Wi-Fi.
#include "../atril/count.h"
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
    QString id = home.card ? card.id : QString(); QDate today = QDate::currentDate(); atril::Count n = atril::count(store::get("summary").toMap(), QDateTime::currentDateTime(), own, id);
    sum = Summary(); sum.back = [this]() { showShelf(false); }; sum.cover = library::cover; sum.days = n.days; sum.today = n.today; sum.week = say::exactly(minutesOf(n.week));
    sum.against = say::thisWeek(minutesOf(n.week), n.before < 0 ? -1 : minutesOf(n.before)); sum.finished = n.finished;
    foreach (const QVariant &v, n.last) { QVariantMap m = v.toMap(); Book b; b.id = m["book"].toString(); b.title = m["title"].toString(); b.author = m["author"].toString(); sum.last << b; }
    if (home.card) {
        sum.book = &card; sum.open = [this]() { open(card); }; int read = atril::isBook(id) ? n.book : 60 * own.value(id);       // of one that came by cable, only this Kobo knows
        if (read >= 60) sum.about << say::readSince(minutesOf(read), n.since, today);
        if (n.pace) sum.about << say::paceOf(n.pace);
        int days = n.daily > 0 && card.minutes >= 0 ? 60 * card.minutes / n.daily : -1; if (days >= 0 && days <= 300) sum.ends = say::ends(today.addDays(days), today);
    }
    bool nothing = sum.about.isEmpty() && !n.week && n.before < 0 && !n.finished;
    base->show([this, nothing](Canvas &c) { if (nothing) { header(c, say::summary(), sum.back); message(c, "chart", say::noReading(), say::noReadingText()); } else ui::summary(c, sum); });
}
