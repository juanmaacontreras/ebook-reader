// What the add-on keeps for itself: one small file next to the books, which survives its updates.
#pragma once
#include <QVariant>

namespace store {
QVariant get(const QString &key);
void set(const QString &key, const QVariant &value);           // writes it at once
struct Together { Together(); ~Together(); };                 // or, while one of these lives, all at its end
}
