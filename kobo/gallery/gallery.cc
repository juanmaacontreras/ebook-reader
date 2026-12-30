// Draws every screen of the interface with sample data, each to a PNG at the panel's size. It runs on a PC under
// qemu-arm with the very Qt the Kobo has, so what it shows is what the device draws. To look at a change, and in CI.
//   gallery OUT [--dark] [--covers DIR] [--pages DIR] [SCREEN ...]
// --covers: pictures named KEY-WIDTH.png instead of drawn covers; --pages: N.png, what is under the sheets.
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QHash>
#include <QMap>
#include <cstdio>
#include "../src/ui/screens.h"
#include "../src/ui/strings.h"

using namespace ui;

static QString covers, pages;
static Look look = LIGHT;

static Book book(const char *id, const char *title, const char *author, State state, qreal read) {
    Book b; b.id = id; b.title = QString::fromUtf8(title); b.author = QString::fromUtf8(author); b.state = state; b.read = read; return b;
}
static QImage cover(const Book &b, int w, int h) {
    if (covers.isEmpty()) return QImage();
    QImage im(QString("%1/%2-%3.png").arg(covers, b.id).arg(w)); (void)h; return im.convertToFormat(QImage::Format_RGB32);
}
static Book first() { Book b = book("1", "El conde de Montecristo", "Alexandre Dumas", Reading, .506); b.page = 1385; b.pages = 2736; b.minutes = 20 * 60; return b; }
static QVector<Book> library() {
    QVector<Book> l;
    l << book("2", "Análisis Matemático II", "Segundo parcial", Reading, .507) << book("3", "La isla del tesoro", "Robert Louis Stevenson", Finished, 1) << book("4", "Drácula", "Bram Stoker", Finished, 1)
      << book("5", "Martín Fierro", "José Hernández", Finished, 1) << book("6", "Alicia en el país de las maravillas", "Lewis Carroll", Finished, 1) << book("7", "La guerra de los mundos", "H. G. Wells", Finished, 1)
      << book("8", "Frankenstein", "Mary Shelley", Finished, 1) << book("9", "Veinte mil leguas de viaje submarino", "Julio Verne", Finished, 1) << book("10", "Facundo", "Domingo F. Sarmiento", Finished, 1)
      << book("11", "Física III", "Segundo parcial", Finished, 1) << book("12", "Física III", "Resumen", Finished, 1) << book("13", "Historia Argentina", "Segundo parcial", Finished, 1) << book("14", "Historia Argentina", "Tema 1", Finished, 1);
    return l;
}
static Status now() { Status s; s.time = "23:40"; s.battery = 82; return s; }
static const Act NOTHING = []() {};

static void under(Canvas &c, QImage &im, const char *page) {
    QImage p(QString("%1/%2%3.png").arg(pages, page, look.dark ? "-dark" : ""));
    if (!p.isNull()) { c.picture(p.convertToFormat(QImage::Format_RGB32), 0, 0); return; }
    static const char *TEXT = "Faltaban tres minutos para las siete cuando Elena apoyó la mano en la puerta. Del otro lado no se escuchaba nada, y eso era lo raro: en esa casa siempre se escuchaba algo.";
    qreal y = 60; for (int i = 0; i < 4; i++) y += c.text(QString::fromUtf8(TEXT), Type(400, 23.5, 0, 1.435), 38, y, 460, Text) + 6; (void)im;
}

static const Act &tap() { return NOTHING; }
static Home shelfOf(bool notice = false) {
    static Book card; card = first(); Home h; h.status = now(); h.card = &card; h.shelf = library().mid(0, 8); h.pages = 2; h.cover = cover; h.summary = h.settings = tap(); h.notice = notice; return h;
}
static Bar bar() { Bar b; b.status = now(); b.chapter = "Capítulo 55. El mayor Cavalcanti"; b.at = .506; b.left = say::leftInChapter(16); b.right = say::leftInBook(20 * 60); b.light = .28; b.back = b.search = b.index = b.type = tap(); return b; }
static Index chapters() {
    static const struct { const char *n, *t; int m; } T[] = { { "46", "El crédito ilimitado", 22 }, { "47", "El tiro de caballos tordos", 21 }, { "48", "Ideología", 24 }, { "49", "Haydea", 8 }, { "50", "La familia Morrel", 18 },
        { "51", "Píramo y Tisbe", 20 }, { "52", "Toxicología", 34 }, { "53", "Roberto el Diablo", 27 }, { "54", "El alza y la baja", 21 }, { "55", "El mayor Cavalcanti", 16 } };
    Index x; for (int i = 0; i < 118; i++) { Chapter c; if (i >= 40 && i < 50) { c.number = T[i - 40].n; c.title = QString::fromUtf8(T[i - 40].t); c.minutes = T[i - 40].m; } x.chapters << c; }
    x.current = 49; x.page = 5; x.close = tap(); return x;
}
static Letters type() { Letters l; l.family = "Vollkorn"; l.size = .44; l.weight = .3; return l; }
static Word ribete(bool kept) {
    Word w; w.word = "ribete"; w.kind = "sustantivo masculino"; w.senses << "Cinta que se cose al borde de una prenda para adornarla o reforzarla." << "Adorno que se agrega a lo que se cuenta."; w.kept = kept; return w;
}
static Strip line(const char *icon, const QString &title, const QString &text, const QString &button, bool quiet) { Strip s; s.icon = icon; s.title = title; s.text = text; s.button = button; s.quiet = quiet; return s; }
static Results found() {
    static const struct { const char *n, *t; int c; const char *a, *b, *z; } F[] = {
        { "2", "El padre y el hijo", 19, "la cabeza negra y barbuda de ", "Caderousse", "" }, { "3", "Los Catalanes", 28, "el tercero, ", "Caderousse", ", estaba ya casi borracho" }, { "4", "Complot", 27, "—¿Qué dice? —preguntó ", "Caderousse", "" },
        { "5", "La comida de esponsales", 28, "", "Caderousse", ", que había venido con su mejor traje" }, { "9", "La tarde de los esponsales", 1, "y a ", "Caderousse", ", que seguía sentado a la mesa" } };
    Results r; r.query = "caderousse"; r.pages = 3; r.close = tap();
    for (int i = 0; i < 5; i++) { Found f; f.number = F[i].n; f.title = QString::fromUtf8(F[i].t); f.count = F[i].c; f.before = QString::fromUtf8(F[i].a); f.hit = F[i].b; f.after = QString::fromUtf8(F[i].z); r.found << f; }
    return r;
}
static Settings options(bool manual, const char *sync) {
    Settings s; s.light = .28; s.warmth = .62; s.autoWarm = !manual; s.theme = look.dark ? 1 : 0; s.network = "Casa"; s.sync = QString::fromUtf8(sync); s.about = say::about(82, "26 GB", "1"); s.back = tap(); return s;
}
static Wifi networks() {
    static const struct { const char *n; int b; bool l, c; } N[] = { { "Casa", 4, 0, 1 }, { "Casa 5G", 4, 1, 0 }, { "Celular", 3, 1, 0 }, { "Vecinos", 2, 1, 0 }, { "Biblioteca", 1, 0, 0 } };
    Wifi w; w.on = true; w.back = tap(); for (int i = 0; i < 5; i++) { Network n; n.name = N[i].n; n.bars = N[i].b; n.locked = N[i].l; n.connected = N[i].c; w.networks << n; } return w;
}
static Ask question(const QString &q, const QString &t, const QString &yes) { Ask a; a.question = q; a.text = t; a.no = say::cancel(); a.yes = yes; return a; }

static Summary reading() {
    static Book b; b = first(); b.minutes = 20 * 60; static const int WEEK[] = { 52, 38, 70, 45, 64, 0, 0 }; const QDate today(2026, 12, 18); Summary s; s.book = &b; s.last = b; s.cover = cover; s.back = s.open = tap();
    s.today = say::exactly(64); s.when = say::sat(QDateTime(today, QTime(22, 41)), QDateTime(today, QTime(23, 27)), today); s.lasted = say::exactly(46); for (int i = 0; i < 7; i++) s.days << WEEK[i] * 60;
    s.day = 4; s.week = say::exactly(269); s.read = say::readSoFar(20 * 60); s.finished = 12; s.pace = 223; s.usual = 212; return s;
}
// A long title, a Tuesday of much reading, a printed book that isn't in Atril, and a single one finished.
static Summary early() {
    static Book b; b = book("2", "Análisis Matemático II: integrales múltiples, series y ecuaciones diferenciales", "Segundo parcial", Reading, .5); const QDate today(2026, 9, 22); Summary s = reading(); s.book = &b;
    s.today = say::exactly(820); s.last = book("", "Los escarabajos vuelan al atardecer", "", Reading, 0); s.when = say::sat(QDateTime(today.addDays(-6), QTime(20, 41)), QDateTime(today.addDays(-6), QTime(23, 27)), today); s.lasted = say::exactly(166);
    s.days = QVector<int>(7, 0); s.days[0] = 5 * 60; s.days[1] = 820 * 60; s.day = 1; s.week = say::exactly(825); s.read = say::readSoFar(155); s.finished = 1; return s;
}

typedef std::function<void(Canvas &, QImage &)> Draw;
static QMap<QString, Draw> all() {
    QMap<QString, Draw> s;
    #define ON(id) s[id] = [](Canvas &c, QImage &im)
    ON("1") { (void)im; home(c, shelfOf()); };
    ON("2") { (void)im; Home h = shelfOf(); h.page = 2; h.shelf = library().mid(8); home(c, h); };
    ON("3") { (void)im; home(c, shelfOf()); bookSheet(c, library()[0], cover, 0, tap()); };
    ON("5") { under(c, im, "4"); barTop(c, bar()); barBottom(c, bar()); };
    ON("6") { under(c, im, "p31"); Bar b = bar(); b.chapter = "Capítulo 31. Italia. Simbad el Marino"; b.at = .238; b.left = say::page(651); b.right = "de " + say::number(2736); b.backTo = 1385; barTop(c, b); barBottom(c, b); };
    ON("7") { (void)im; index(c, chapters()); };
    ON("8") { under(c, im, "4"); letters(c, type()); };
    ON("9") { under(c, im, "pend"); Ask a; a.question = say::finished(); a.no = say::notYet(); a.yes = say::yesFinished(); a.icon = "check"; ask(c, a); };
    ON("10") { under(c, im, "p55w"); word(c, ribete(false)); };
    ON("10b") { under(c, im, "p55s"); word(c, ribete(true)); };
    ON("10c") { under(c, im, "p55b"); Word w; w.word = "Bertuccio"; w.missing = say::noDefinition(); word(c, w); };
    ON("11") { under(c, im, "p55e"); Strip t; t.button = say::highlight(); t.buttonIcon = "highlighter"; t.wide = true; strip(c, t); };
    ON("12") { under(c, im, "p55m"); Strip t; t.button = say::unhighlight(); t.buttonIcon = "trash"; t.wide = t.quiet = true; strip(c, t); };
    ON("13") { under(c, im, "p48"); footnote(c, "34", "«No dos veces por lo mismo»: a nadie se lo puede juzgar dos veces por el mismo delito."); };
    ON("14") { under(c, im, "ph6"); strip(c, line("undo", "Mapa del parcial", say::page(91), say::back(), true)); };
    ON("15") { (void)im; QImage f(covers + "/fig.png"); f = f.convertToFormat(QImage::Format_RGB32); if (look.dark) f.invertPixels(); figure(c, f, "Ionizantes y no ionizantes: el UV queda partido", tap()); };
    ON("16") { under(c, im, "4"); Keys k; k.done = say::search(); searchBox(c, "caderou", k, tap()); };
    ON("16b") { under(c, im, "4"); Keys k; k.done = say::search(); k.set = Keys::Numbers; searchBox(c, "1838", k, tap()); };
    ON("17") { (void)im; results(c, found()); };
    ON("17b") { (void)im; Results r = found(); r.query = "meridiano"; r.found.clear(); r.none = say::notSoFar(); results(c, r); };
    ON("18") { under(c, im, "p2"); Strip t; t.title = "Caderousse"; t.count = "1 de 274"; t.next = t.prev = t.close = tap(); strip(c, t); };
    ON("19") { under(c, im, "4"); strip(c, line("phone", say::readOn("phone"), say::wereAt("el capítulo 54"), say::back(), true)); };
    ON("20") { under(c, im, "4"); Strip t = line("phone", say::readOn("phone"), "Capítulo 55, página 9", say::go(), false); t.least = 100; strip(c, t); };
    ON("21") { (void)im; Home h = shelfOf(); Book n = book("new", "Los tres mosqueteros", "Alexandre Dumas", ToRead, 0); n.fresh = true; h.shelf = library().mid(0, 1) << n; h.shelf += library().mid(1, 6); home(c, h); };
    ON("22C") { (void)im; Rest r; r.word = "patibulario"; r.meaning = "Que por su aspecto da miedo, como el de un condenado."; r.book = "El conde de Montecristo"; r.chapter = "Capítulo 34. Aparición"; rest(c, r); };
    ON("22B") { (void)im; Book b = first(); restCover(c, b, cover, "Capítulo 55"); };
    ON("23") { (void)im; settings(c, options(false, "Al día, hace 5 min")); };
    ON("23b") { (void)im; settings(c, options(true, "Al día, hace 5 min")); };
    ON("23c") { (void)im; settings(c, options(false, "Sincronizando…")); };
    ON("23d") { (void)im; settings(c, options(false, "Sin conexión")); };
    ON("24") { (void)im; wifi(c, networks()); };
    ON("24b") { (void)im; Wifi w; w.back = tap(); wifi(c, w); };
    ON("25") { (void)im; Keys k; k.set = Keys::Password; k.done = say::connect(); password(c, "Celular", "naranja24", "", k, tap()); };
    ON("25b") { (void)im; Keys k; k.set = Keys::Password; k.done = say::connect(); password(c, "Celular", "naranja24", say::wrongKey(), k, tap()); };
    ON("26") { (void)im; home(c, shelfOf(true)); Strip t = line("update", say::newVersion(), "Índice más claro", say::update(), false); t.close = tap(); strip(c, t); };
    ON("26b") { (void)im; message(c, "update", say::updating(), say::updatingText()); };
    ON("27") { under(c, im, "4"); Strip t = line("battery-low", say::batteryLow(10), "", "", false); t.iconSize = 29; t.close = tap(); strip(c, t); };
    ON("28") { (void)im; Home h = shelfOf(true); h.status.charging = true; home(c, h); strip(c, line("usb", say::charging(), say::fullIn(120), say::copyFiles(), true)); };
    ON("28b") { (void)im; message(c, "usb", say::onPc(), say::onPcText()); };
    ON("29") { (void)im; home(c, shelfOf()); ask(c, question(say::startOver(), say::startOverText(), say::startOverYes())); };
    ON("30") { (void)im; settings(c, options(false, "Al día, hace 5 min")); ask(c, question(say::toStock(), say::toStockText(), say::restart())); };
    ON("31") { (void)im; status(c, now(), tap(), tap()); message(c, "book", say::emptyTitle(), say::emptyText()); };
    ON("32") { (void)im; message(c, "power", say::offTitle(), say::offText()); };
    ON("33") { (void)im; message(c, "battery-charging", say::emptyBattery(), say::emptyBatteryText()); };
    ON("35") { (void)im; summary(c, reading()); };
    ON("35b") { (void)im; summary(c, early()); };
    ON("35c") { (void)im; Summary s = reading(); s.book = 0; s.lasted.clear(); s.days = QVector<int>(7, 0); s.day = s.pace = 0; s.today = s.week = say::exactly(0); summary(c, s); };
    ON("35d") { (void)im; header(c, say::summary(), tap()); message(c, "chart", say::noReading(), say::noReadingText()); };
    #undef ON
    return s;
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv); QStringList a = app.arguments().mid(1); QString out; QStringList only;
    while (!a.isEmpty()) {
        QString x = a.takeFirst();
        if (x == "--dark") look = DARK; else if (x == "--covers") covers = a.takeFirst(); else if (x == "--pages") pages = a.takeFirst(); else if (out.isEmpty()) out = x; else only << x;
    }
    if (!loadFonts()) { fprintf(stderr, "the letters didn't load\n"); return 1; }
    QDir().mkpath(out); QMap<QString, Draw> s = all();
    for (QMap<QString, Draw>::iterator i = s.begin(); i != s.end(); ++i) {
        if (!only.isEmpty() && !only.contains(i.key())) continue;
        QImage im(WIDTH * 2, HEIGHT * 2, QImage::Format_RGB32); im.fill(look(Paper));
        QElapsedTimer t; t.start(); int spots; { Canvas c(&im, look); i.value()(c, im); spots = c.spots.size(); }
        qint64 ms = t.elapsed();
        if (!im.convertToFormat(QImage::Format_RGB888).save(QString("%1/%2%3.png").arg(out, i.key(), look.dark ? "-dark" : ""), "PNG", 60)) { fprintf(stderr, "could not write %s\n", qPrintable(i.key())); return 1; }
        printf("%s %d spots %lld ms\n", qPrintable(i.key()), spots, ms);
    }
    return 0;
}
