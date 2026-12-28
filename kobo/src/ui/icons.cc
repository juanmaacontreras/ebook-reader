#include "icons.h"
#include <QHash>
#include <cstdlib>

namespace ui {

static const struct { const char *name, *path; bool solid; } DRAWN[] = {
#include "icons.inc"
};

static QPainterPath read(const char *s) {
    QPainterPath p; p.setFillRule(Qt::WindingFill);
    while (*s) {
        char op = *s++; double v[6]; int n = op == 'C' ? 6 : op == 'Z' ? 0 : 2;
        for (int i = 0; i < n; i++) { char *end; v[i] = strtod(s, &end); s = end; }
        if (op == 'M') p.moveTo(v[0], v[1]);
        else if (op == 'L') p.lineTo(v[0], v[1]);
        else if (op == 'C') p.cubicTo(v[0], v[1], v[2], v[3], v[4], v[5]);
        else if (op == 'Z') p.closeSubpath();
        while (*s == ' ') s++;
    }
    return p;
}

const Icon *icon(const char *name) {
    static QHash<QByteArray, Icon> all;
    if (all.isEmpty()) for (size_t i = 0; i < sizeof DRAWN / sizeof *DRAWN; i++) { Icon d = { read(DRAWN[i].path), DRAWN[i].solid }; all.insert(DRAWN[i].name, d); }
    QHash<QByteArray, Icon>::const_iterator it = all.constFind(name);
    return it == all.constEnd() ? 0 : &*it;
}

}
