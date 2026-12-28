// How the book's letters look: Kobo's own menu does the work, without ever being shown.
#pragma once
#include <QStringList>
#include <QWidget>

namespace nickel {

class Letters {
public:
    explicit Letters(QWidget *view);
    bool ok() const { return menu; }
    void read();

    QStringList families; QString family, name;            // name: as it is shown
    int size, sizes, spacing, spacings, margins, marginSteps; bool justified, canWeigh; double weight;    // where each one is, and how many there are

    void setFamily(const QString &f); void setSize(int i); void setSpacing(int i); void setMargins(int i); void setJustified(bool on);
    void setWeight(double at);                             // 0 to 1
private:
    QWidget *view, *menu; void *control;
};

}
