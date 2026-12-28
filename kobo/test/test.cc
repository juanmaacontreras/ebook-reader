// The parts of the add-on that need no Kobo: what it says to Atril, the places of a chapter, the pace and what a word means.
// Built and run on a PC, with its own Qt 5: `make test`.
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdarg>
#include <cstdio>
#include "../src/app/library.h"
#include "../src/app/meaning.h"
#include "../src/app/words.h"
#include "../src/atril/pace.h"
#include "../src/atril/talk.h"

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
    QJsonObject both = QJsonDocument::fromJson(file("test/talk.json")).object(), q = both["request"].toObject(), here = q["here"].toObject(); OK(!q.isEmpty());
    atril::Talk t; t.version = 1; t.book = q["book"].toString(); t.file = here["file"].toString(); t.n = here["n"].toDouble(); t.when = here["when"].toString(); t.seen = q["seen"].toString(); t.words = true;
    foreach (const QJsonValue &v, q["marks"].toArray()) {
        QJsonObject o = v.toObject(); atril::Mark m; m.id = o["id"].toString(); m.book = o["book"].toString(); m.file = o["file"].toString(); m.text = o["text"].toString(); m.note = o["note"].toString(); m.made = o["made"].toString();
        m.n = o["n"].toDouble(); m.n2 = o["n2"].toDouble(); m.from = o["from"].toString(); m.to = o["to"].toString(); m.start = o["start"].toString(); m.start2 = o["start2"].toString(); t.marks << m;
    }
    t.gone = q["gone"].toArray().toVariantList(); t.read = q["read"].toArray().toVariantList();
    SAME(QString::fromUtf8(atril::write(t)), QString::fromUtf8(QJsonDocument(q).toJson(QJsonDocument::Compact)));

    atril::Answer a = atril::read(QJsonDocument(both["answer"].toObject()).toJson()); OK(a.ok); SAME(a.done.size(), 4);
    SAME(a.place.file, QString("OEBPS/Text/cap2.xhtml")); SAME(a.place.n, 2); SAME(a.place.by, QString("phone")); OK(a.place.newer); SAME(a.place.at, QString("2026-12-28T14:30:00.000Z"));
    SAME(a.pace["es"], 199); SAME(a.pace["en"], 174); OK(a.toldWords); SAME(a.words.size(), 1); SAME(a.words[0].toMap()["text"].toString(), QString("sotavento"));
    OK(!a.library.isEmpty()); SAME(a.update.n, 2); SAME(int(a.update.size), 812345); SAME(a.update.sha256.size(), 64);

    // An Atril that doesn't know this interface, one of another time, and no answer at all.
    OK(!atril::read("{}").ok); OK(!atril::read("{\"atril\":2,\"done\":[]}").ok); OK(!atril::read("").ok); OK(!atril::read("<html>").ok);
    atril::Answer least = atril::read("{\"atril\":1,\"place\":null,\"update\":null,\"pace\":{\"es\":9000}}"); OK(least.ok); SAME(least.place.n, 0); SAME(least.update.n, 0); OK(!least.toldWords); OK(least.pace.isEmpty());
    // A book copied by cable is no book of Atril's.
    atril::Talk none; none.book = "file:///mnt/onboard/Libros/x.epub"; none.n = 3; OK(!atril::write(none).contains("here"));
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
    SAME(m.senses.value(0), QString("Poste alto con una luz en la punta, que alumbra una calle.")); SAME(m.senses.value(1), QString("Persona que cuida un faro."));
    OK(!m.senses.join(" ").contains("prueba")); OK(!m.senses.join(" ").contains("De otro lado")); OK(Meaning("").empty()); OK(Meaning("<p>Nada</p>").senses.isEmpty());

    static const char *const FROM[][2] = { { "anunció", "anunciar" }, { "luces", "luz" }, { "quepo", "caber" }, { "sentándose", "sentarse" }, { "dijeron", "decir" }, { "tirones", "tirón" }, { "encantadas", "encantado" }, { "vuelve", "volver" }, { "pidió", "pedir" }, { "durmió", "dormir" },
        { "fríamente", "frío" }, { "bellísima", "bello" }, { "pueblecito", "pueblo" }, { "saloncito", "salón" }, { "busqué", "buscar" }, { "llegué", "llegar" }, { "empecé", "empezar" }, { "conozco", "conocer" }, { "leyó", "leer" }, { "huyeron", "huir" }, { "atrevió", "atreverse" }, { "farolas", "farola" } };
    for (size_t i = 0; i < sizeof FROM / sizeof *FROM; i++) { QStringList b = Meaning::bases(QString::fromUtf8(FROM[i][0])).mid(0, 30); if (!b.contains(QString::fromUtf8(FROM[i][1]))) SAME(b, QStringList(QString::fromUtf8(FROM[i][1]))); else checks++; }
    OK(Meaning::bases("a").isEmpty());
}

int main() { talk(); places(); pace(); meaning(); printf("%d checks, %d wrong\n", checks, wrong); return wrong ? 1 : 0; }
