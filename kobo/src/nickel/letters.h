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

    QStringList families; QString family;                  // empty: the book's own
    int size, sizes, spacing, spacings, margins, marginSteps; bool canWeigh; double weight;    // where each one is, and how many there are

    void setFamily(const QString &f); void setSize(int i); void setSpacing(int i); void setMargins(int i); void setJustified(bool on);
    void setWeight(double at);                             // 0 to 1
private:
    void weigh();
    QWidget *view, *menu; void *control;
};

}
