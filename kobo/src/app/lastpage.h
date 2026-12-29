// The page where each book was left, as a picture: it shows as soon as the book is touched, while Kobo loads the real one.
#pragma once
#include <QImage>
#include <QString>

namespace lastpage {
void keep(const QString &book, const QString &place, const QImage &page);      // written apart, without making anyone wait
QImage of(const QString &book, const QString &place);      // none if the book was left at another place since, or looked otherwise
void forget();                                             // the letters are about to change: every one is old
}
