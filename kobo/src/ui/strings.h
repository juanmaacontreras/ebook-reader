// Every word the interface says, in one place: Spanish of the River Plate, in the voice of a published product.
#pragma once
#include <QDate>
#include <QString>
#include <QStringList>

namespace say {

// 1385 -> "1.385"
inline QString number(int n) { QString s = QString::number(n); for (int i = s.size() - 3; i > (n < 0 ? 1 : 0); i -= 3) s.insert(i, '.'); return s; }
inline QString of(int n, int all) { return number(n) + " de " + number(all); }
inline QString page(int n) { return "Página " + number(n); }
// Minutes as the app writes them; from three hours on, whole hours.
inline QString duration(int min) {
    if (min < 60) return QString("%1 min").arg(qMax(1, min));
    if (min >= 180) return QString("%1 h").arg((min + 30) / 60);
    return min % 60 ? QString("%1 h %2 min").arg(min / 60).arg(min % 60) : QString("%1 h").arg(min / 60);
}
inline QString left(int min) { return (min == 1 ? "Queda " : "Quedan ") + duration(min); }
inline QString leftInChapter(int min) { return left(min) + " del capítulo"; }
inline QString leftInBook(int min) { return duration(min) + " del libro"; }
inline QString ago(int min) {
    if (min < 1) return "recién";
    if (min < 60) return QString("hace %1 min").arg(min);
    if (min < 1440) return QString("hace %1 h").arg((min + 30) / 60);
    int d = (min + 720) / 1440; return d == 1 ? QString("hace 1 día") : QString("hace %1 días").arg(d);
}

// home
#define SAY(name, text) inline QString name() { return QString::fromUtf8(text); }
SAY(fresh, "Nuevo")
inline QStringList states() { return QStringList() << "Por leer" << "Leyendo" << "Terminado"; }
SAY(emptyTitle, "Tu biblioteca está vacía")
SAY(emptyText, "Agregá un EPUB en Atril y aparece acá.")

// reading
inline QString backTo(int page) { return "Volver a la " + number(page); }
SAY(index, "Índice")
SAY(font, "Letra") SAY(bookFont, "La del libro") SAY(size, "Tamaño") SAY(weight, "Grosor") SAY(spacing, "Interlineado") SAY(margins, "Márgenes") SAY(justified, "Justificado")
inline QStringList spacings() { return QStringList() << "Justo" << "Normal" << "Amplio"; }
inline QStringList marginSizes() { return QStringList() << "Chicos" << "Medios" << "Grandes"; }
SAY(finished, "¿Lo terminaste?") SAY(notYet, "Todavía no") SAY(yesFinished, "Sí, terminado")

// words, phrases, links
SAY(keep, "Guardar") SAY(remove, "Quitar") SAY(search, "Buscar") SAY(noDefinition, "No está en el diccionario.")
SAY(noDictionary, "Falta el diccionario. Se descarga con Wi-Fi.")
SAY(highlight, "Resaltar") SAY(unhighlight, "Quitar resaltado") SAY(back, "Volver") SAY(go, "Ir")

// search
SAY(soFar, "Hasta donde leíste") SAY(wholeBook, "Todo el libro") SAY(space, "espacio")
SAY(notSoFar, "No aparece hasta donde leíste.") SAY(notFound, "No aparece en el libro.") SAY(searching, "Buscando…")

// read somewhere else. `where`: "phone", "tablet", "pc" or nothing
inline QString readOn(const QString &where) { return where == "tablet" ? "Seguiste en la tablet" : where == "pc" ? "Seguiste en la PC" : where == "phone" ? "Seguiste en el celular" : "Seguiste en otro dispositivo"; }
inline QString wereAt(const QString &place) { return "Acá ibas por " + place; }
inline QString theChapter(const QString &number) { return QString::fromUtf8("el capítulo ") + number; }
inline QString thePage(int n) { return QString::fromUtf8("la página ") + number(n); }
inline QString quoted(const QString &title) { return QString::fromUtf8("«") + title + QString::fromUtf8("»"); }
inline QString chapter(const QString &number) { return QString::fromUtf8("Capítulo ") + number; }
inline QString pageOf(const QString &chapter, int n) { return chapter + QString::fromUtf8(", página ") + number(n); }

// the summary
SAY(summary, "Resumen") SAY(noReading, "Todavía no hay lecturas") SAY(noReadingText, "Se completa a medida que leés, cuando el Kobo se conecta con Atril.")
inline QString exactly(int min) { return min < 60 ? QString("%1 min").arg(min) : min % 60 ? QString("%1 h %2 min").arg(min / 60).arg(min % 60) : QString("%1 h").arg(min / 60); }
inline QString day(const QDate &d, const QDate &today) {
    static const char *const MONTHS[] = { "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre" };
    int away = int(today.daysTo(d)); if (away >= -1 && away <= 1) return QString::fromUtf8(away < 0 ? "ayer" : away ? "mañana" : "hoy");
    return QString("el %1 de %2").arg(d.day()).arg(MONTHS[d.month() - 1]) + (qAbs(away) > 330 ? QString(" de %1").arg(d.year()) : QString());
}
// "20 h leídas desde el 2 de diciembre", "45 min leídos hoy"
inline QString readSince(int min, const QDate &since, const QDate &today) {
    bool hours = min >= 180 || min % 60 == 0; bool one = min == (hours ? 60 : 1);
    QString s = duration(min) + QString::fromUtf8(hours ? " leída" : " leído") + (one ? "" : "s"); return !since.isValid() ? s : s + (since == today ? QString(" hoy") : " desde " + day(since, today));
}
inline QString paceOf(int n) { return number(n) + " palabras por minuto"; }
inline QString ends(const QDate &d, const QDate &today) { return QString::fromUtf8("Lo terminás ") + day(d, today); }
// Under the week's time, line by line; `before`: last week's minutes up to the same moment, -1 if there is nothing to compare with.
inline QStringList thisWeek(int min, int before) {
    if (before < 0 || (!min && !before)) return QStringList("esta semana");
    return QStringList("esta semana,") << (min == before ? QStringList("igual que la anterior") : QStringList(exactly(qAbs(min - before)) + (min > before ? QString::fromUtf8(" más") : QString(" menos"))) << "que la anterior");
}
inline QString finishedBooks(int n) { return QString::fromUtf8(n == 1 ? "libro terminado este año" : "libros terminados este año"); }
inline QStringList weekdays() { return QStringList() << "L" << "M" << "M" << "J" << "V" << "S" << "D"; }

// settings
SAY(settings, "Ajustes") SAY(brightness, "Brillo") SAY(nightWarmth, "Luz cálida de noche") SAY(warmth, "Calidez")
inline QStringList themes() { return QStringList() << "Claro" << "Oscuro" << "Auto"; }
SAY(wifi, "Wi-Fi") SAY(wifiOff, "Encendelo para sincronizar con Atril.") SAY(wifiSearching, "Buscando redes…") SAY(noNetworks, "No hay redes cerca.") SAY(connected, "Conectado") SAY(connecting, "Conectando…")
SAY(connect, "Conectar") SAY(user, "Usuario") SAY(next, "Seguir") SAY(wrongKey, "No se pudo conectar. Revisá la clave.") SAY(off, "Apagado")
SAY(atril, "Atril") SAY(syncing, "Sincronizando…") SAY(offline, "Sin conexión") SAY(never, "Sin sincronizar")
inline QString upToDate(int min) { return "Al día, " + ago(min); }
SAY(stock, "Interfaz de Kobo")
inline QString about(int battery, const QString &freeSpace, const QString &version) { return QString("Batería %1 %").arg(battery) + QString::fromUtf8(" · ") + freeSpace + QString::fromUtf8(" libres · Versión ") + version; }

// notices
SAY(newVersion, "Versión nueva") SAY(update, "Actualizar")
inline QString batteryLow(int p) { return QString("Queda %1 % de batería").arg(p); }
SAY(charging, "Cargando") SAY(charged, "Batería completa") SAY(copyFiles, "Pasar archivos")
inline QString fullIn(int min) { return "Completa en " + (min < 60 ? QString("%1 min").arg(min) : min < 90 ? QString("1 hora") : QString("%1 horas").arg((min + 30) / 60)); }

// once in a while
SAY(startOver, "¿Volver a empezar?") SAY(startOverText, "Tu lugar vuelve al principio en todos tus dispositivos.") SAY(startOverYes, "Volver a empezar")
SAY(toStock, "¿Volver a la interfaz de Kobo?")
SAY(toStockText, "El Kobo se reinicia. Tus libros y tu lugar no cambian. Para volver acá, entrá a Más y tocá Atril.")
SAY(restart, "Reiniciar") SAY(cancel, "Cancelar")
SAY(offTitle, "Apagado") SAY(offText, "Mantené apretado el botón para encenderlo.")
SAY(emptyBattery, "Sin batería") SAY(emptyBatteryText, "Conectá el cargador.")
SAY(updateFailed, "No se pudo actualizar") SAY(updateFailedText, "Probá de nuevo en un rato.")
SAY(updating, "Actualizando") SAY(updatingText, "El Kobo se reinicia solo. No lo apagues.")
SAY(looking, "Revisando tus libros") SAY(lookingText, "Un momento.")
SAY(onPc, "Conectado a la PC") SAY(onPcText, "Para volver a leer, expulsalo en la PC y desconectá el cable.")
#undef SAY

}
