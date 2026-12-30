// The parts of the add-on that need no Kobo: what it says to Atril, the places of a chapter, the pace and what a word means.
// Built and run on a PC, with its own Qt 5: `make test`.
#include <QHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdarg>
#include <cstdio>
#include "../src/app/library.h"
#include "../src/app/meaning.h"
#include "../src/app/words.h"
#include "../src/atril/count.h"
#include "../src/atril/pace.h"
#include "../src/atril/talk.h"
#include "../src/ui/strings.h"

namespace nickel { void log(const char *, ...) {} }        // what those parts ask of the rest
namespace library { const QString ROOT = ".", OURS = "."; }

static int checks = 0, wrong = 0;
static QString show(const QString &s) { return s; }
static QString show(int n) { return QString::number(n); }
static QString show(const QStringList &l) { return l.join(" | "); }
template <class A, class B> void same(int line, const A &is, const B &should) { checks++; if (is == should) return; wrong++; printf("line %d: \"%s\" instead of \"%s\"\n", line, qPrintable(show(is)), qPrintable(show(should))); }
#define SAME(is, should) same(__LINE__, is, should)
#define OK(what) same(__LINE__, QString((what) ? "yes" : "no"), QString("yes"))

static QByteArray file(const char *name) { QFile f(name); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

// --- what both say (talk.json, also in supabase/functions/kobo/addon_test.ts) ------------------------------------------------------

static void talk() {
    QStringList version = QString::fromUtf8(file("VERSION")).split('\n'); OK(version[0].toInt() > 0); OK(!version.value(1).isEmpty() && version.value(1).size() <= 28);       // what it offers fits in its line
    QJsonObject both = QJsonDocument::fromJson(file("test/talk.json")).object(), q = both["request"].toObject(); OK(!q.isEmpty());
    atril::Talk t; t.version = 2; t.places = q["places"].toArray().toVariantList(); t.states = q["states"].toArray().toVariantList(); t.since = q["since"].toObject().toVariantMap(); foreach (const QJsonValue &v, q["fresh"].toArray()) t.fresh << v.toString(); t.words = t.summary = true; t.zone = -180;
    foreach (const QJsonValue &v, q["marks"].toArray()) {
        QJsonObject o = v.toObject(); atril::Mark m; m.id = o["id"].toString(); m.book = o["book"].toString(); m.file = o["file"].toString(); m.text = o["text"].toString(); m.note = o["note"].toString(); m.made = o["made"].toString();
        m.n = o["n"].toDouble(); m.n2 = o["n2"].toDouble(); m.from = o["from"].toString(); m.to = o["to"].toString(); m.start = o["start"].toString(); m.start2 = o["start2"].toString(); t.marks << m;
    }
    t.gone = q["gone"].toArray().toVariantList(); t.read = q["read"].toArray().toVariantList();
    SAME(QString::fromUtf8(atril::write(t)), QString::fromUtf8(QJsonDocument(q).toJson(QJsonDocument::Compact)));

    atril::Answer a = atril::read(QJsonDocument(both["answer"].toObject()).toJson()); OK(a.ok); SAME(a.done.size(), 6); SAME(a.states.size(), 1); SAME(a.states["0c2f6f0e-5a7b-4c1d-9e8f-102030405060"], 1); SAME(atril::stateName(2), QString("finished")); OK(atril::stateName(3).isEmpty()); SAME(a.places.size(), 1); SAME(a.marks.size(), 2);
    const QString MOBY = "1d30701f-6b8c-4d2e-8f90-213141516171"; atril::Answer::Place place = a.places.value(0); SAME(place.book, MOBY); SAME(place.file, QString("OEBPS/Text/cap2.xhtml")); SAME(place.n, 2); SAME(place.by, QString("phone")); SAME(place.at, QString("2026-12-28T14:30:00.000Z"));
    atril::Answer::Theirs mark = a.marks.value(0); SAME(mark.id, QString("9061cfa7-e253-4ebf-9f81-720314253647")); SAME(mark.book, MOBY); SAME(mark.file, QString("OEBPS/Text/cap2.xhtml")); SAME(mark.from, QString("/4/2/1:0")); SAME(mark.to, QString("/4/2/1:9")); SAME(mark.text, QString("sotavento")); SAME(mark.made, QString("2026-12-20T21:14:00.000Z")); OK(!mark.gone); OK(a.marks.value(1).gone);
    SAME(a.known, QStringList(MOBY)); OK(!a.more); SAME(a.since["places"].toString(), QString("2026-12-28T14:30:00.51+00:00")); SAME(a.since["marks"].toString(), QString("2026-12-28T14:29:50.002Z"));
    SAME(a.pace["es"], 199); SAME(a.pace["en"], 174); OK(a.toldWords); SAME(a.words.size(), 1); SAME(a.words[0].toMap()["text"].toString(), QString("sotavento"));
    OK(!a.library.isEmpty()); SAME(a.update.n, 2); SAME(int(a.update.size), 812345); SAME(a.update.sha256.size(), 64);

    SAME(a.summary["days"].toList().size(), 1); SAME(a.summary["last"].toMap()["title"].toString(), QString("El conde de Montecristo"));

    // An Atril that doesn't know this interface, one of another time, and no answer at all.
    atril::Name its = atril::nameIn("[{\"Title\":\" El conde de Montecristo \",\"Contributors\":[\"Alexandre Dumas\",\"Auguste Maquet\"]}]"); SAME(its.title, QString("El conde de Montecristo")); SAME(its.author, QString("Alexandre Dumas, Auguste Maquet"));
    OK(atril::nameIn("[]").title.isEmpty()); OK(atril::nameIn("<html>").title.isEmpty()); OK(atril::nameIn("{\"Title\":1}").title.isEmpty());
    OK(!atril::read("{}").ok); OK(!atril::read("{\"atril\":2,\"done\":[]}").ok); OK(!atril::read("").ok); OK(!atril::read("<html>").ok);
    atril::Answer least = atril::read("{\"atril\":1,\"update\":null,\"pace\":{\"es\":9000}}"); OK(least.ok); OK(least.places.isEmpty()); OK(least.marks.isEmpty()); OK(least.since.isEmpty()); SAME(least.update.n, 0); OK(!least.toldWords); OK(least.pace.isEmpty()); OK(least.summary.isEmpty());
    // What can't be a place or a mark isn't one.
    atril::Answer odd = atril::read("{\"atril\":1,\"places\":[{\"book\":\"../x\",\"file\":\"a\",\"n\":1,\"at\":\"2026\"},{\"book\":\"1d30701f-6b8c-4d2e-8f90-213141516171\",\"file\":\"a\",\"n\":0,\"at\":\"2026\"}],"
                                    "\"marks\":[{\"id\":\"1\",\"book\":\"1d30701f-6b8c-4d2e-8f90-213141516171\",\"gone\":true},{\"id\":\"9061cfa7-e253-4ebf-9f81-720314253647\",\"book\":\"1d30701f-6b8c-4d2e-8f90-213141516171\",\"file\":\"a\",\"text\":\" \"}]}");
    OK(odd.ok); OK(odd.places.isEmpty()); OK(odd.marks.isEmpty());
    OK(atril::read("{\"atril\":1,\"states\":[{\"book\":\"../x\",\"state\":\"reading\"},{\"book\":\"1d30701f-6b8c-4d2e-8f90-213141516171\",\"state\":\"read\"}]}").states.isEmpty());
    // A book copied by cable is no book of Atril's.
    OK(atril::isBook("0c2f6f0e-5a7b-4c1d-9e8f-102030405060")); OK(!atril::isBook("file:///mnt/onboard/x.epub"));
}

// --- the places of a chapter (places.json, made by client/tests/kobo.test.ts) --------------------------------------------------------

// A zip with one file, as it is.
static void zip(const char *to, const QByteArray &name, const QByteArray &data) {
    struct { QByteArray b; void n(quint32 v, int bytes) { while (bytes--) { b += char(v); v >>= 8; } } } z;
    for (int central = 0; central < 2; central++) {
        z.n(central ? 0x02014b50 : 0x04034b50, 4); if (central) z.n(20, 2); z.n(20, 2); z.n(0, 2); z.n(0, 2); z.n(0, 4); z.n(0, 4); z.n(data.size(), 4); z.n(data.size(), 4); z.n(name.size(), 2); z.n(0, 2);
        if (central) { z.n(0, 2); z.n(0, 2); z.n(0, 2); z.n(0, 4); z.n(0, 4); }
        z.b += name; if (!central) z.b += data;
    }
    int at = 30 + name.size() + data.size(), size = z.b.size() - at; z.n(0x06054b50, 4); z.n(0, 4); z.n(1, 2); z.n(1, 2); z.n(size, 4); z.n(at, 4); z.n(0, 2);
    QFile f(to); if (f.open(QIODevice::WriteOnly)) f.write(z.b);
}

static void places() {
    QJsonObject o = QJsonDocument::fromJson(file("test/places.json")).object(); QByteArray page = o["page"].toString().toUtf8(); QJsonArray all = o["places"].toArray(); OK(all.size() > 12);
    const QString BOOK = "build/test.epub", ID = "b!OEBPS!c1.xhtml"; zip(qPrintable(BOOK), "OEBPS/c1.xhtml", page);
    Words::Spots spots = Words::spots(BOOK, ID); QSharedPointer<Words> t = Words::readNow(BOOK, QStringList(ID)); SAME(spots.size(), all.size()); SAME(t->files[0].spans.size(), all.size());
    foreach (const QJsonValue &v, all) {
        QJsonObject p = v.toObject(); int n = p["n"].toDouble(), m = p["m"].toDouble(), at = t->at(0, n, m, 0); QString text = p["text"].toString();
        SAME(Words::spot(spots, n, m, 0), p["path"].toString()); SAME(t->files[0].text.mid(at, text.size()), text);
        Words::Point back = t->point(0, at); SAME(back.n * 100 + back.m, n * 100 + m); SAME(back.offset, 0);
    }
    SAME(Words::spot(spots, 3, 3, 5), QString("/4/2/4/3:5")); SAME(Words::spot(spots, 99, 1, 0), QString()); SAME(t->at(0, 99, 1, 0), -1);
    // The ends of a mark as Kobo may give them: { n, m, letter } and what is meant.
    const int ENDS[][7] = { { 1, 4, 1, 0, 3, 7, 1 }, { 1, 5, 1, -4, 4, 1, 26 }, { 1, 3, 2, 0, 3, 1, 9 }, { 1, 3, 3, 5, 3, 3, 5 }, { 1, 1, 1, 0, 1, 1, 0 }, { 1, 99, 1, 0, 99, 1, 0 },
                            { 0, 1, 1, 11, 1, 2, 0 }, { 0, 2, 1, 27, 3, 1, 0 }, { 0, 3, 3, 1, 3, 3, 1 }, { 0, 3, 1, 9, 3, 1, 9 } };
    for (unsigned i = 0; i < sizeof ENDS / sizeof *ENDS; i++) { const int *e = ENDS[i]; int n = e[1], m = e[2], at = e[3]; Words::settle(spots, &n, &m, &at, e[0]); SAME(QString("%1.%2:%3").arg(n).arg(m).arg(at), QString("%1.%2:%3").arg(e[4]).arg(e[5]).arg(e[6])); }
    // The way back of each letter's place, for the beginning and for the end of a mark.
    for (Words::Spots::const_iterator i = spots.begin(); i != spots.end(); ++i) for (int k = 0; k <= i->size; k++) for (int end = 0; end < 2; end++) {
        if (k == (end ? 0 : i->size)) continue;            // it is the piece before, or the next one
        int n = 0, m = 0, at = 0; OK(Words::piece(spots, Words::spot(spots, i.key().first, i.key().second, k), end, &n, &m, &at)); SAME(QString("%1.%2:%3").arg(n).arg(m).arg(at), QString("%1.%2:%3").arg(i.key().first).arg(i.key().second).arg(k));
    }
    { int n, m, at; OK(!Words::piece(spots, "/4/2/99/1:3", false, &n, &m, &at)); OK(!Words::piece(spots, "", true, &n, &m, &at)); }
    // The marks of another device: at their places, across pieces and with other blanks; when the places say other words, the same words the nearest; and when it can't be told which, none.
    struct { const char *from, *to, *words, *is; } THEIRS[] = { { "3.1:0", "3.5:14", "El farero no bajó: miraba las luces de la otra orilla", "El farero no bajó:   miraba las luces de la otra orilla" }, { "3.3:1", "3.3:5", "bajó", "bajó" }, { "2.1:0", "2.1:23", "Llovía sobre el puerto.", "Llovía sobre el puerto." },
                                                                 { "2.1:0", "2.1:6", "la otra orilla", "la otra orilla" }, { "", "", "miraba las luces", "miraba las luces" }, { "", "", "el", "" }, { "2.1:0", "2.1:6", "no está escrito", "" } };
    for (unsigned i = 0; i < sizeof THEIRS / sizeof *THEIRS; i++) {
        QString ends[2] = { THEIRS[i].from, THEIRS[i].to }; for (int e = 0; e < 2; e++) if (!ends[e].isEmpty()) ends[e] = Words::spot(spots, ends[e].section('.', 0, 0).toInt(), ends[e].section('.', 1).section(':', 0, 0).toInt(), ends[e].section(':', 1).toInt());
        Words::Stretch x = t->stretch(0, spots, ends[0], ends[1], QString::fromUtf8(THEIRS[i].words)); QString is = x.from < 0 ? QString() : t->files[0].text.mid(x.from, x.to - x.from); SAME(is, QString::fromUtf8(THEIRS[i].is));
        if (x.from >= 0) { SAME(t->at(0, x.n, x.m, x.at), x.from); SAME(t->at(0, x.n2, x.m2, x.at2), x.to); }
    }
    SAME(Words::spots(BOOK, "b!OEBPS!no.xhtml").size(), 0); SAME(Words::readNow("build/nothing.epub", QStringList(ID))->files[0].words, 0);

    // The words before a place, and the note.
    SAME(t->wordsBefore(0, t->at(0, 2, 1, 0)), 4); SAME(t->wordsBefore(0, t->at(0, 4, 1, 0)), 20); OK(t->atWord(0, 4) == t->at(0, 2, 1, 0));
    Words::Note note = Words::note(BOOK, ID, "b!!OEBPS/c1.xhtml#n1"); SAME(note.mark, QString("1")); SAME(note.text, QString::fromUtf8("Así lo contaba ella."));
    OK(Words::note(BOOK, ID, "b!!OEBPS/c1.xhtml#c1").text.isEmpty());

    // Searching: whatever its capitals, accents and blanks, from where a word begins.
    SAME(t->find("INMOVIL").size(), 1); SAME(t->find(QString::fromUtf8("capitúlo 2")).size(), 1); SAME(t->find("illa").size(), 0); SAME(t->find("bajo miraba").size(), 0); SAME(t->find(QString::fromUtf8("bajó: miraba")).size(), 1);
    SAME(Words::plain(QString::fromUtf8("ÑANDÚ’s")), QString::fromUtf8("ñandu's"));
}

// --- the pace (as client/tests/sessions.test.ts) -----------------------------------------------------------------------------------

static void pace() {
    atril::Pace p; p.page(1000, 3, 0, 900); p.page(61000, 3, 200, 900); p.page(121000, 3, 400, 900); SAME(p.words, 400); SAME(p.seconds(), 120); SAME(int(p.from), 1000); SAME(int(p.to), 121000);
    p.page(181000, 4, 50, 700); SAME(p.words, 950 - 400 + 400); SAME(p.seconds(), 180);                       // into the next chapter: 500 words of this one and 50 of that one
    p.begin(0); p.page(0, 0, 0, 900); p.page(5000, 0, 12, 900); p.page(65000, 0, 220, 900); SAME(p.words, 220); SAME(p.seconds(), 65);      // a title's page joins the next one
    p.begin(0); p.page(0, 0, 0, 900); p.page(4000, 0, 200, 900); SAME(p.words, 0); p.page(304000, 0, 260, 900); SAME(p.words, 0);          // too fast; too slow
    p.begin(200); p.page(0, 0, 0, 900); p.page(20000, 0, 200, 900); SAME(p.words, 0); p.page(65000, 0, 400, 900); SAME(p.words, 200);      // 600 a minute, for one who reads 200
    p.begin(0); p.page(0, 0, 0, 900); p.page(400000, 0, 700, 900); SAME(p.words, 0); p.page(460000, 0, 900, 900); SAME(p.words, 200);      // nobody was there for a while
    p.begin(0); p.page(0, 0, 0, 9000); p.page(60000, 0, 3000, 9000); p.page(120000, 0, 2800, 9000); SAME(p.words, 0); p.page(180000, 0, 3000, 9000); SAME(p.words, 200);      // jumps, and going back
    p.begin(0); p.page(0, 0, 0, 900); p.disturb(); p.page(60000, 0, 200, 900); SAME(p.words, 0); p.page(120000, 0, 400, 900); SAME(p.words, 200);        // something was open over the page
    p.begin(0); p.page(0, 0, 0, 900); p.lose(); p.page(60000, 0, 200, 900); SAME(p.words, 0); p.page(120000, 0, 400, 900); SAME(p.words, 200);           // it slept
}

// --- what a word means ---------------------------------------------------------------------------------------------------------------

// Made up, written as Kobo's dictionary writes: forms, kinds, sayings, examples, where it is said, another word written the same.
static const char *const FAROLA = "<w><p><a name=\"farola\"/><var> </var><span class=\"word\">farola</span> <i>n. f.</i> <b>1</b> Poste alto con una luz en la punta, que alumbra una calle: <i>la farola de la esquina. </i> <p><b>2 </b> <span class=\"sc\">mar</span> [persona] Que cuida un faro. </p><p><b>a la farola</b> Dicho de prueba que no es un sentido: <i>se fue a la farola. </i></p>"
    "<p><span class=\"sc\"><b>▪ farol </b></span>De otro lado.</p></p></w><w><p><a name=\"farola\"/><var> </var><span class=\"word\">farola</span> <i>v. tr.</i> <b>1</b> Otra palabra que se escribe igual. </p></w>";

static void meaning() {
    Meaning m(QString::fromUtf8(FAROLA)); SAME(m.word, QString("farola")); SAME(m.kind, QString("sustantivo femenino")); OK(m.senses.size() >= 2);
    SAME(m.senses.value(0), QString("Poste alto con una luz en la punta, que alumbra una calle.")); SAME(m.senses.value(1), QString("Que cuida un faro.")); OK(!m.abroad);
    OK(!m.senses.join(" ").contains("prueba")); OK(!m.senses.join(" ").contains("De otro lado")); OK(Meaning("").empty()); OK(Meaning("<p>Nada</p>").senses.isEmpty());

    static const char *const FROM[][2] = { { "anunció", "anunciar" }, { "luces", "luz" }, { "quepo", "caber" }, { "sentándose", "sentarse" }, { "dijeron", "decir" }, { "tirones", "tirón" }, { "encantadas", "encantado" }, { "vuelve", "volver" }, { "pidió", "pedir" }, { "durmió", "dormir" },
        { "fríamente", "frío" }, { "bellísima", "bello" }, { "pueblecito", "pueblo" }, { "saloncito", "salón" }, { "busqué", "buscar" }, { "llegué", "llegar" }, { "empecé", "empezar" }, { "conozco", "conocer" }, { "leyó", "leer" }, { "huyeron", "huir" }, { "atrevió", "atreverse" }, { "farolas", "farola" }, { "arguyó", "argüir" }, { "torpemente", "torpe" }, { "fríamente", "frío" } };
    for (size_t i = 0; i < sizeof FROM / sizeof *FROM; i++) { QStringList b = Meaning::bases(QString::fromUtf8(FROM[i][0])).mid(0, 30); if (!b.contains(QString::fromUtf8(FROM[i][1]))) SAME(b, QStringList(QString::fromUtf8(FROM[i][1]))); else checks++; }
    OK(Meaning::bases("a").isEmpty());

    // As they are written in a book, with a dictionary made up too: each page, with the ways of writing its word.
    QHash<QString, QString> pages; Meaning::Dictionary define = [&pages](const QString &w) { return pages.value(w); };
    static const char *const PAGES[][4] = { { "fala", "", "n. f.", "<span class=\"sc\">Colomb</span> Hoja seca." }, { "falo", "fala", "adj.", "[barba, pelo] Que tiene claros." }, { "tolva", "", "n. f.", "Embudo grande. <p><b>2 </b> Viento fuerte. </p>" }, { "tolvo", "tolva", "adj.", "Que asusta." },
        { "bélica", "", "n. f.", "Arte de la guerra." }, { "bélico", "bélica", "adj.", "Que es de la guerra." }, { "tejido", "", "n. m.", "Tela." }, { "tejer", "", "v. tr.", "Hacer una tela." }, { "nipón", "nipona", "adj./n. m. y f.", "(formal) [arte, cocina] Que es del Japón." }, { "retahíla", "", "n. f.", "Serie larga." },
        { "raído", "raída", "adj./n. m. y f.", "[persona] Que va mal vestido." }, { "carta", "", "n. f.", "Papel escrito." }, { "carto", "", "n. m.", "Otra cosa." }, { "trocar", "", "n. m.", "Punzón." }, { "trocar", "", "v. tr.", "Cambiar una cosa por otra." } };
    for (size_t i = 0; i < sizeof PAGES / sizeof *PAGES; i++) {
        QString w = QString::fromUtf8(PAGES[i][0]), also = QString::fromUtf8(PAGES[i][1]), page = "<a name=\"" + w + "\"/><var>" + (also.isEmpty() ? QString() : "<variant name=\"" + also + "\"/>") + " </var><span class=\"word\">" + w + "</span> " + (w == QString::fromUtf8("raído") ? "(también <b>raydo</b>) " : "") + "<i>" + PAGES[i][2] + "</i> " + QString::fromUtf8(PAGES[i][3]) + " </w>";
        pages[w] += page; if (!also.isEmpty()) pages[also] += page;
    }
    static const char *const SAID[][3] = { { "fala", "falo", "(barba, pelo) Que tiene claros." }, { "Falas", "falo", "(barba, pelo) Que tiene claros." }, { "tolva", "tolva", "Embudo grande." }, { "bélica", "bélica", "Arte de la guerra." }, { "tejida", "tejer", "Hacer una tela." },
        { "niponas", "nipón", "(formal, arte, cocina) Que es del Japón." }, { "retahila", "retahíla", "Serie larga." }, { "raída", "raído", "Que va mal vestido." }, { "cartas", "carta", "Papel escrito." }, { "trocó", "trocar", "Cambiar una cosa por otra." }, { "trocares", "trocar", "Punzón." }, { "xyz", "", "" } };
    for (size_t i = 0; i < sizeof SAID / sizeof *SAID; i++) {
        QString w = QString::fromUtf8(SAID[i][0]); Meaning is = Meaning::of(w, pages.value(w), define); SAME(is.word, QString::fromUtf8(SAID[i][1])); SAME(is.senses.value(0), QString::fromUtf8(SAID[i][2]));
    }
    SAME(Meaning::of(QString::fromUtf8("raída"), pages.value(QString::fromUtf8("raída")), define).kind, QString("adjetivo y sustantivo"));
}

// --- the summary ---------------------------------------------------------------------------------------------------------------------

static void summary() {
    const QString MONTE = "0c2f6f0e-5a7b-4c1d-9e8f-102030405060", MOBY = "1d30701f-6b8c-4d2e-8f90-213141516171"; const QDate MONDAY(2026, 12, 28); QMap<QString, int> own;
    QVariantMap told = atril::read(QJsonDocument(QJsonDocument::fromJson(file("test/talk.json")).object()["answer"].toObject()).toJson()).summary; told["asked"] = QDateTime(MONDAY, QTime(15, 0)).toMSecsSinceEpoch();
    const atril::Sitting none; auto at = [&MONDAY](int day, int h, int m, int sec = 0) { return QDateTime(MONDAY.addDays(day), QTime(h, m, sec)); };
    // As it was told, that same day.
    own[MONTE] = 640; own["file:///mnt/onboard/x.epub"] = 500; atril::Count c = atril::count(told, at(0, 15, 5), own, MONTE, none);
    SAME(c.today, 0); SAME(c.week, 1500); SAME(c.days[0], 1500); SAME(c.book, 72000); SAME(c.finished, 12); SAME(c.last.book, MONTE); SAME(c.last.seconds(), 1500); OK(c.last.to.toUTC() == QDateTime(MONDAY, QTime(14, 25), Qt::UTC));
    // What this Kobo read since is today's, of any of Atril's books; what came by cable doesn't count.
    own[MONTE] = 650; own[MOBY] = 3; c = atril::count(told, at(0, 16, 0), own, MONTE, none); SAME(c.week, 1500 + 780); SAME(c.book, 72600);
    c = atril::count(told, at(0, 16, 0), own, MOBY, none); SAME(c.book, 180);
    // Without Wi-Fi since Monday; the next week, another year; from an Atril that still tells last week too; nothing told yet.
    own.clear(); own[MONTE] = 660; c = atril::count(told, at(2, 9, 0), own, MONTE, none); SAME(c.today, 2); SAME(c.days[0], 1500); SAME(c.days[1], 0); SAME(c.days[2], 1200); SAME(c.week, 2700);
    c = atril::count(told, at(8, 9, 0), QMap<QString, int>(), MONTE, none); SAME(c.today, 1); SAME(c.week, 0); SAME(c.finished, 0);
    QVariantMap older = told; older["monday"] = "2026-12-21"; older["days"] = QVariantList() << 1 << 2 << 3 << 4 << 5 << 6 << 7 << 60; c = atril::count(older, at(0, 16, 0), QMap<QString, int>(), MONTE, none); SAME(c.week, 60);
    c = atril::count(QVariantMap(), at(0, 9, 0), own, MONTE, none); SAME(c.week, 0); SAME(c.book, 0); SAME(c.finished, 0); SAME(c.days.size(), 7); OK(!c.last.counts());

    // How fast he reads: as it was told, also days later. A server that doesn't say it, or not enough reading yet: nothing.
    c = atril::count(told, at(2, 9, 0), own, MONTE, none); SAME(c.pace, 223); SAME(c.usual, 212);
    QVariantMap quiet = told; quiet["pace"] = QVariant(); c = atril::count(quiet, at(0, 16, 0), own, MONTE, none); SAME(c.pace, 0); SAME(c.usual, 0); quiet.remove("pace"); SAME(atril::count(quiet, at(0, 16, 0), own, MONTE, none).pace, 0);

    // A sitting here: the pages one after the other; a while without turning any isn't counted, and a longer one begins another.
    atril::Sitting s; s.page(MONTE, at(0, 22, 0)); SAME(s.seconds(), 0); OK(!s.counts()); s.page(MONTE, at(0, 22, 0, 40)); s.page(MONTE, at(0, 22, 2)); SAME(s.seconds(), 120); s.stops(at(0, 22, 3)); SAME(s.seconds(), 180);
    s.page(MONTE, at(0, 22, 11)); SAME(s.seconds(), 180); s.page(MONTE, at(0, 22, 12)); SAME(s.seconds(), 240); s.stops(at(0, 22, 30)); SAME(s.seconds(), 240); OK(s.to == at(0, 22, 12)); OK(s.from == at(0, 22, 0));
    atril::Sitting next = s; next.page(MOBY, at(0, 22, 13)); SAME(next.seconds(), 0); SAME(next.book, MOBY); next = s; next.page(MONTE, at(0, 22, 23)); SAME(next.seconds(), 0); OK(next.from == at(0, 22, 23)); next = s; next.page(MONTE, at(0, 21, 0)); SAME(next.seconds(), 0);       // the clock was put back
    s.title = "T"; atril::Sitting back = atril::Sitting::of(s.kept()); OK(back.from == s.from); OK(back.to == s.to); SAME(back.seconds(), 240); SAME(back.title, QString("T")); SAME(back.book, MONTE); OK(!atril::Sitting::of(QVariantMap()).counts());
    // The last one is this Kobo's, unless another began after it. And today has at least that one.
    c = atril::count(QVariantMap(), at(0, 23, 0), own, MONTE, s); SAME(c.last.seconds(), 240); SAME(c.days[0], 240); SAME(c.week, 240);
    c = atril::count(told, at(0, 23, 0), QMap<QString, int>(), MONTE, s); SAME(c.last.seconds(), 240); SAME(c.days[0], 1500);
    QVariantMap later = told, phone = told["last"].toMap(); phone["from"] = "2026-12-29T14:00:00.000Z"; phone["to"] = "2026-12-29T14:30:00.000Z"; later["last"] = phone; c = atril::count(later, at(1, 23, 0), QMap<QString, int>(), MONTE, s); SAME(c.last.seconds(), 1500); SAME(c.days[1], 0);

    #define SAYS(is, should) SAME(QString(is), QString::fromUtf8(should))
    SAYS(say::readSoFar(1200), "20 h leídas"); SAYS(say::readSoFar(60), "1 h leída"); SAYS(say::readSoFar(45), "45 min leídos"); SAYS(say::readSoFar(1), "1 min leído"); SAYS(say::readSoFar(155), "2 h 35 min leídos");
    SAYS(say::sat(at(0, 22, 41), at(0, 23, 27), MONDAY), "Hoy, de 22:41 a 23:27"); SAYS(say::sat(at(-1, 23, 50), at(0, 0, 5), MONDAY), "Ayer, de 23:50 a 0:05"); SAYS(say::sat(at(-6, 8, 5), at(-6, 8, 30), MONDAY), "Martes, de 8:05 a 8:30");
    SAYS(say::sat(at(-8, 8, 5), at(-8, 8, 30), MONDAY), "20 de diciembre, de 8:05 a 8:30");
    SAYS(say::exactly(0), "0 min"); SAYS(say::exactly(300), "5 h"); SAYS(say::exactly(340), "5 h 40 min"); SAYS(say::finishedBooks(1), "1 libro terminado este año"); SAYS(say::finishedBooks(12), "12 libros terminados este año");
}

int main() { talk(); places(); pace(); meaning(); summary(); printf("%d checks, %d wrong\n", checks, wrong); return wrong ? 1 : 0; }
