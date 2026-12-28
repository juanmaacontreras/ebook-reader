#include "letters.h"
#include <QAbstractSlider>
#include "nickel.h"

namespace nickel {

Letters::Letters(QWidget *v) : size(0), sizes(1), spacing(0), spacings(1), margins(0), marginSteps(1), canWeigh(false), weight(0), view(v), menu(0), control(0) {
    if (!N.fontMenuNew || !N.fontMenuLoad || !N.families || !N.sizeSlider || !N.spacingSlider || !N.marginsSlider || !N.fontList || !N.familyNow) return;
    control = ::operator new(1024); memset(control, 0, 1024);                      // it belongs to the view, and goes with it
    N.fontMenuNew(control, view, view); N.fontMenuLoad(control);
    foreach (QWidget *w, view->window()->findChildren<QWidget *>()) if (is(w, "ReadingMenuFontSettingsView")) menu = w;
    if (menu) menu->hide(); read();
}

static void where(QWidget *w, int *at, int *steps) { QAbstractSlider *s = qobject_cast<QAbstractSlider *>(w); if (s) { *at = s->value() - s->minimum(); *steps = s->maximum() - s->minimum() + 1; } }

void Letters::read() {
    if (!menu) return;
    QStringList all; N.fontList(all); families = QStringList(QString());
    foreach (const QString &f, all) if (!f.startsWith("AR ") && !f.startsWith("KBJ")) families << f;       // those are for Chinese and Japanese
    QVariant now = N.familyNow(N.families(menu)); family = now.type() == QVariant::String ? now.toString() : now.toStringList().value(0); if (family == "default") family.clear();
    where(N.sizeSlider(menu), &size, &sizes); where(N.spacingSlider(menu), &spacing, &spacings); where(N.marginsSlider(menu), &margins, &marginSteps);
    weigh();
    log("letters: '%s' of %s, size %d/%d, spacing %d/%d, margins %d/%d, weight %.2f", qPrintable(family), qPrintable(families.join("|")), size, sizes, spacing, spacings, margins, marginSteps, weight);
}

void Letters::weigh() {
    canWeigh = !family.isEmpty() && N.canWeigh && N.weight && N.setWeight && N.canWeigh(family);
    if (canWeigh) { Options o(N.readingPrefs); double w = o.at() ? N.weight(o.at(), family) * 25 : 0; weight = qBound(0., (40 + (w > 0 ? w / 4 : w / 2)) / 120, 1.); }
}

void Letters::setFamily(const QString &f) { if (N.setFamily) N.setFamily(control, f.isEmpty() ? QString("default") : f); family = f; weigh(); }
void Letters::setSize(int i) { if (N.setSize) N.setSize(control, i); }
void Letters::setSpacing(int i) { if (N.setSpacing) N.setSpacing(control, i); }
void Letters::setMargins(int i) { if (N.setMargins) N.setMargins(control, i); }
void Letters::setJustified(bool on) { QWidget *b = on ? (N.justifyButton ? N.justifyButton(menu) : 0) : (N.raggedButton ? N.raggedButton(menu) : 0); if (b && N.setJustified) N.setJustified(control, b); }
void Letters::setWeight(double at) {                       // the scale of Kobo's own slider: 120 steps, the font as it comes at 40
    int i = qRound(at * 120); double w = (i - 40) * (i > 40 ? 4 : 2) / 25.; Options o(N.readingPrefs);
    if (o.at() && N.setWeight) { N.setWeight(o.at(), family, w); if (N.fontMenuApply) N.fontMenuApply(control); }
}

}
