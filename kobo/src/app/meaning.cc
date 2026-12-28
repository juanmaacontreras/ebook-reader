#include "meaning.h"
#include <QRegularExpression>
#include <QSet>

typedef QRegularExpression Re;
static QString u(const char *s) { return QString::fromUtf8(s); }

// "adj./n. m. y f." -> "adjetivo y sustantivo"
static QString kindOf(const QString &abbr) {
    static const char *const K[][2] = { { "n. f.", "sustantivo femenino" }, { "n. m.", "sustantivo masculino" }, { "n.", "sustantivo" }, { "adj.", "adjetivo" }, { "v. tr.", "verbo transitivo" },
        { "v. intr.", "verbo intransitivo" }, { "v. prnl.", "verbo pronominal" }, { "v.", "verbo" }, { "adv.", "adverbio" }, { "prep.", "preposición" }, { "conj.", "conjunción" }, { "int.", "interjección" },
        { "pron.", "pronombre" }, { "det.", "determinante" }, { "art.", "artículo" }, { "part.", "participio" }, { "num.", "numeral" }, { "loc.", "locución" }, { "pref.", "prefijo" }, { "suf.", "sufijo" }, { "contr.", "contracción" } };
    QStringList kinds, first;
    foreach (QString a, abbr.simplified().split('/', QString::SkipEmptyParts)) {
        a = a.trimmed(); if (a.startsWith("n. m. y f.")) a = "n.";
        for (size_t i = 0; i < sizeof K / sizeof *K; i++) if (a.startsWith(K[i][0])) { QString k = u(K[i][1]); if (!kinds.contains(k)) { kinds << k; first << k.section(' ', 0, 0); } break; }
    }
    first.removeDuplicates(); return kinds.size() < 2 ? kinds.join("") : first.join(" y ");
}

static QString plain(QString s) {
    s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&nbsp;", " ").replace("&amp;", "&"); return s;
}

static QString tidy(QString s) {
    static const Re WHOSE("^(?:\\(([^)]*)\\)\\s*)?\\[([^\\]]*)\\]\\s*(.*)$"), LOOSE("\\s+([,.;:)])");
    s = plain(s).simplified(); QRegularExpressionMatch m = WHOSE.match(s);
    if (m.hasMatch()) {                                    // "(formal) [voz, grito] Que retumba"; that it is said of people goes without saying
        QStringList about; if (!m.captured(1).isEmpty()) about << m.captured(1);
        if (m.captured(3).startsWith("Que ") && m.captured(2) != "persona" && m.captured(2) != "cosa" && m.captured(2) != "persona, cosa") about << m.captured(2);
        s = (about.isEmpty() ? QString() : '(' + about.join(", ") + ") ") + m.captured(3);
    }
    s.remove('[').remove(']').replace(LOOSE, "\\1"); while (!s.isEmpty() && QString(":;, ").contains(s[s.size() - 1])) s.chop(1);
    if (s.size() < 2) return QString();
    s[0] = s[0].toUpper(); return s.endsWith('.') || s.endsWith(')') ? s : s + '.';
}

Meaning::Meaning(const QString &html) : abroad(false) {
    static const Re TOKEN("<(/?)(\\w+)([^>]*)>|([^<]+)"), NUMBER("^\\s*\\d+\\s*$"), SAYING("\\G\\s*(?:<i>[^<]*</i>\\s*)?<b>\\s*([^<]*)</b>"), MORE(u("^(?:sin|ant|der|nota:?|▪.*)$")), KIND("^\\s*(?:n|adj|v|adv|prep|conj|int|pron|det|art|part|num|loc)\\.(?:[ /]|$)");
    QString sense, now; bool on = false, done = false; int skip = 0; QStringList inside; QString small;        // on: the word was read; done: only examples follow
    QRegularExpressionMatchIterator it = TOKEN.globalMatch(html);
    struct { void operator()(QStringList *l, QString *s) { QString t = tidy(*s); if (!t.isEmpty() && !l->contains(t)) *l << t; s->clear(); } } keep;
    while (it.hasNext()) {
        QRegularExpressionMatch m = it.next(); QString tag = m.captured(2), text = m.captured(4); bool closes = !m.captured(1).isEmpty();
        if (skip) { if (tag == "p") skip += closes ? -1 : 1; continue; }              // a saying, with everything it has inside
        if (tag == "p") {
            if (closes) continue;
            QRegularExpressionMatch s = SAYING.match(html, m.capturedEnd()); if (s.hasMatch() && !NUMBER.match(s.captured(1)).hasMatch()) skip = 1;
            continue;
        }
        if (tag == "a" && !closes) { keep(&senses, &sense); on = false; continue; }    // another word written the same
        if (tag == "span" && !closes) { now = m.captured(3).contains("word") ? "word" : "small"; small.clear(); continue; }
        if (tag == "span" && closes) {
            if (now == "word") { if (word.isEmpty()) word = plain(small).section(',', 0, 0).trimmed(); on = true; done = false; }
            else if (on && !done) { QString s = small.simplified(); if (MORE.match(s).hasMatch()) done = true; else if (!sense.trimmed().isEmpty()) sense += s.toUpper(); else if (senses.isEmpty() && s.contains(Re("^[A-Z]")) && !s.contains(Re("Arg|Amér|Esp"))) abroad = true; }      // "mar", "Esp": where it is said
            now.clear(); continue;
        }
        if (!now.isEmpty()) { small += text; continue; }
        if (tag == "b" || tag == "i" || tag == "sup" || tag == "sub") {
            if (closes) inside.removeOne(tag); else { inside << tag; if (tag == "i" && sense.trimmed().endsWith(':')) done = true; }
            continue;
        }
        if (text.isEmpty() || !on) continue;
        if (inside.contains("b") && NUMBER.match(text).hasMatch()) { keep(&senses, &sense); done = false; continue; }
        if (done) continue;
        if (inside.contains("i") && (sense.trimmed().isEmpty() ? text.contains('.') : kind.isEmpty() && senses.isEmpty() && KIND.match(text).hasMatch())) { if (kind.isEmpty()) kind = kindOf(text); sense.clear(); continue; }
        if (inside.contains("b") && sense.trimmed().isEmpty()) continue;                 // which form of the word this sense is for
        sense += text;
    }
    keep(&senses, &sense);
}

// --- from a word as it is written to the one in the dictionary -------------------------------------------------------------

static QString bare(QString s) { static const QString A = u("áéíóú"), B = "aeiou"; for (int i = 0; i < s.size(); i++) { int k = A.indexOf(s[i]); if (k >= 0) s[i] = B[k]; } return s; }

// Whether a page is of this very word: Kobo looks for a word as it is written or as if it had no accents, and "anunció" would
// be an "anuncio". variant: as another way of writing the one it is about, "rala" of "ralo".
static bool names(const QString &html, const QString &w, bool variant = false) { return html.contains((variant ? "<variant name=\"" : "name=\"") + w + '"', Qt::CaseInsensitive); }

// "rala" is some excrement in a far country, and what a beard is: the adjective, unless it is surely the thing ("música", "mirada").
static Meaning likelier(const Meaning &m, const QString &w, const Meaning::Dictionary &define) {
    static const Re THING("(?:ica|ada|ida)$"); if (!w.endsWith('a') || !m.kind.startsWith("sustantivo") || THING.match(w).hasMatch()) return m;
    QString html = define(w.left(w.size() - 1) + 'o'); Meaning a(html); return names(html, w, true) && a.kind.startsWith("adjetivo") && (m.abroad || a.senses.size() >= m.senses.size()) ? a : m;
}

Meaning Meaning::of(const QString &written, const QString &html, const Dictionary &define) {
    Meaning m(html); QString w = written.toLower(); if (w.contains(' ')) return m;
    if (!m.empty() && names(html, w)) return likelier(m, w, define);
    QStringList tries = bases(w).mid(0, 30); QString her = w.endsWith('s') ? w.left(w.size() - 1) : w, his = her.endsWith('a') ? her.left(her.size() - 1) + 'o' : QString();
    if (bare(w) == w) for (int i = 0; i < w.size(); i++) { int k = QString("aeiou").indexOf(w[i]); if (k >= 0) tries << QString(w).replace(i, 1, u("áéíóú")[k]); }       // the book forgot the accent
    foreach (const QString &b, tries) {
        QString page = define(b); if (b == his && !names(page, her, true)) continue;             // "urdida" isn't an "urdido"
        Meaning o(page); if (o.empty() || !names(page, b)) continue;
        if (b.endsWith('r') && w != b + "es" && !o.kind.startsWith("verbo")) foreach (const QString &one, page.split("<a ")) { Meaning verb("<a " + one); if (verb.kind.startsWith("verbo")) return verb; }        // "trocó" is of the verb, not of the tool written the same
        return likelier(o, b, define);
    }
    return m;
}

QStringList Meaning::bases(const QString &from) {
    QString w = from.toLower(); QStringList out; if (w.size() < 2) return out;
    struct Add { QStringList &out; const QString &w; void operator()(const QString &s) { if (s.size() > 1 && s != w && !out.contains(s)) out << s; } } add = { out, w };

    // The verbs that go their own way: how a tense begins or what a whole word is, also with something before ("detuvo").
    static const char *const ODD[][2] = { { "ser", "soy eres es somos sois son era eras éramos erais eran fui fuiste fue fuimos fuisteis fueron seré será serás seremos serán sería serían sea seas seamos sean fuera fueras fuéramos fueran fuese fuesen sido siendo sé" },
        { "ir", "voy vas va vamos vais van iba ibas íbamos ibais iban iré irás irá iremos irán iría irían vaya vayas vayamos vayan ve yendo ido" }, { "haber", "he has ha hemos habéis han hubo hube hubimos hubieron haya hayas hayamos hayan habrá habré habrás habremos habrán habría habrían hubiera hubieras hubiéramos hubieran hubiese hubiesen había habías habíamos habían habido hay" },
        { "ver", "veo ves vemos veis ven vi vio vimos vieron veía veías veíamos veían vea veas veamos vean visto vista vistos vistas viendo viese viera vieran viesen veré verás verá veremos verán vería verían" }, { "dar", "doy das da damos dais dan di dio dimos dieron dé des den diera dieras dieran diese diesen daba dabas dábamos daban dando dado dada dados dadas daré darás dará daremos darán daría darías darían" },
        { "estar", "estoy estás está están esté estés estén" }, { "saber", "sé sepa sepas sepamos sepan" }, { "caber", "quepo quepa quepan" }, { u8"oír", "oigo oyes oye oyen oyó oyeron oiga oigan oyendo oyera oyese oído oía oías oíamos oían oiré oirás oirá oirán oiría" }, { 0, 0 } };
    static const char *const ROOTS[][2] = { { "tuv", "tener" }, { "teng", "tener" }, { "tien", "tener" }, { "tendr", "tener" }, { "pus", "poner" }, { "pong", "poner" }, { "pondr", "poner" }, { "puest", "poner" }, { "hic", "hacer" }, { "hiz", "hacer" }, { "hag", "hacer" }, { "har", "hacer" }, { "hech", "hacer" },
        { "dij", "decir" }, { "dig", "decir" }, { "dic", "decir" }, { "dir", "decir" }, { "dich", "decir" }, { "quis", "querer" }, { "quier", "querer" }, { "adquier", "adquirir" }, { "querr", "querer" }, { "pud", "poder" }, { "pued", "poder" }, { "podr", "poder" }, { "sup", "saber" }, { "sabr", "saber" }, { "cup", "caber" }, { "cabr", "caber" }, { "vin", "venir" }, { "veng", "venir" }, { "vien", "venir" }, { "vendr", "venir" },
        { "traj", "traer" }, { "traig", "traer" }, { "duj", "ducir" }, { "duzc", "ducir" }, { "anduv", "andar" }, { "estuv", "estar" }, { "salg", "salir" }, { "saldr", "salir" }, { "valg", "valer" }, { "valdr", "valer" }, { "caig", "caer" }, { "cay", "caer" }, { "ley", "leer" }, { "crey", "creer" }, { "escrit", "escribir" }, { "abiert", "abrir" }, { "cubiert", "cubrir" }, { "muert", "morir" },
        { "vuelt", "volver" }, { "suelt", "solver" }, { "rot", "romper" }, { "vist", "ver" }, { "rig", "regir" }, { "yerg", "erguir" }, { "arguy", "argüir" }, { "irgui", "erguir" }, { "yerr", "errar" }, { "huel", "oler" }, { "jueg", "jugar" }, { "ri", "reír" }, { "rí", "reír" }, { "re", "reír" }, { "fri", "freír" }, { "frí", "freír" }, { "ve", "ver" }, { 0, 0 } };
    static const Re TENSE(u("^(o|a|as|amos|áis|an|e|es|en|emos|ió|ieron|e|iste|imos|isteis|eron|ó|é|ás|á|án|éis|ía|ías|íamos|ían|iera|ieras|iéramos|ieran|iese|ieses|iesen|era|eran|ese|esen|os|as|iendo|yendo|endo|)$"));

    // What hangs from a verb: "decirle", "sentándose", "quédese".
    static const Re TAIL(u("^(.*?(?:[aeiáéí]r|ndo|[aeiou]d|[aeounsz]))((?:me|te|se|nos|os)?(?:lo|la|le|los|las|les)|me|te|se|nos|os)$"));
    QStringList forms; forms << w; QRegularExpressionMatch t = TAIL.match(w);
    if (t.hasMatch()) { QString v = t.captured(1); bool sure = Re(u("(?:[aeiáéí]r|ndo)$")).match(v).hasMatch() || v != bare(v) || w.contains(u("ó")) ; if (sure && v.size() > 2) { forms << bare(v) << v; if (v.endsWith('r')) { add(bare(v)); add(v); } } }
    foreach (const QString &v, forms) for (int i = 0; ODD[i][0]; i++) if (u(ODD[i][1]).split(' ').contains(v)) add(u(ODD[i][0]));
    foreach (const QString &v, forms) for (int i = 0; ROOTS[i][0]; i++) {
        QString r = u(ROOTS[i][0]); int at = v.lastIndexOf(r); if (at < 0 || at > 6 || !TENSE.match(v.mid(at + r.size())).hasMatch()) continue;
        QString to = v.left(at) + u(ROOTS[i][1]); add(to); if (at) add(to + "se");
    }

    // Many and feminine: "luces", "tirones", "encantadas".
    if (w.endsWith('s')) {
        if (w.endsWith("ces")) add(w.left(w.size() - 3) + 'z');
        static const Re STRESSED("([aeiou])(n|s)es$"); QRegularExpressionMatch m = STRESSED.match(w);
        add(w.left(w.size() - 1)); if (w.endsWith("as")) add(w.left(w.size() - 2) + 'o');
        if (m.hasMatch()) add(w.left(m.capturedStart()) + u("áéíóú")[QString("aeiou").indexOf(m.captured(1))] + m.captured(2));
        if (w.endsWith("es")) { add(w.left(w.size() - 2)); add(bare(w.left(w.size() - 2))); }
    }
    if (w.endsWith('a') && w.size() > 3) add(w.left(w.size() - 1) + 'o');

    // The rest of the verbs, by how they end. Each ending says which infinitives it can come from.
    static const char *const ENDS[][2] = {
        { "ar", "aríamos aremos arían arías aría arán arás ará aré aréis aríais áramos ásemos aran aras ara asen ases ase aron asteis aste ábamos abais aban abas aba ando ados adas ado ada ad amos áis an as a o é ó e es en emos éis" },
        { "er", "eríamos eremos erían erías ería erán erás erá eré eréis iéramos iésemos ieran ieras iera iesen ieses iese ieron isteis iste íamos íais ían ías ía iendo yendo idos idas ido ida ídos ídas ído ída ed emos éis en es e o a as amos áis an ió yó yeron yera yeran yese í endo eron era eran ese" },
        { "ir", "iríamos iremos irían irías iría irán irás irá iré iréis iéramos iésemos ieran ieras iera iesen ieses iese ieron isteis iste íamos íais ían ías ía iendo yendo idos idas ido ida ídos ídas ído ída id imos ís en es e o a as amos áis an ió yó yeron yera yeran yese í endo eron era eran ese" }, { 0, 0 } };
    QStringList sure, maybe, last;
    foreach (const QString &v, forms) for (int i = 0; ENDS[i][0]; i++) foreach (const QString &e, u(ENDS[i][1]).split(' ')) {
        if (!v.endsWith(e) || v.size() - e.size() < 2) continue;
        QString root = v.left(v.size() - e.size()), end = ENDS[i][0]; bool long_ = e.size() > 2;
        QStringList roots; bool front = QString(u("eéií")).contains(e[0]);
        if (end == "ar" && front) { if (root.endsWith("qu")) roots << root.left(root.size() - 2) + 'c'; else if (root.endsWith("gu")) roots << root.left(root.size() - 1); else if (root.endsWith('c')) roots << root.left(root.size() - 1) + 'z'; }
        if (end != "ar" && !front) { if (root.endsWith("zc")) roots << root.left(root.size() - 2) + 'c'; else if (root.endsWith('j')) roots << root.left(root.size() - 1) + 'g'; else if (root.endsWith("g")) roots << root + 'u'; else if (root.endsWith('y')) roots << root.left(root.size() - 1); }
        if (end == "ir" && root.endsWith('y')) roots << root.left(root.size() - 1);
        roots << root;
        foreach (const QString &r, roots) (long_ ? sure : maybe) << r + end;
        // The root's last vowel changes when it is stressed: "piensa", "vuelve", "pidió", "murió".
        static const Re SPLIT("^(.*)(ie|ue|i|u)([^aeiou]{1,3}u?)$"); QRegularExpressionMatch m = SPLIT.match(roots.first());
        if (m.hasMatch()) { QString from = m.captured(2), to = from[0] == 'i' ? "e" : "o"; if (from.size() == 2 || end == "ir") {
            QString r = m.captured(1) + to + m.captured(3) + end; static const Re IR("(?:mient|.sient|muer|hier|duerm|.viert|fier|gier)$");      // "miente" is of "mentir", not of "mentar"
            if (from.size() == 1) last << r; else if (end == "ir" && IR.match(roots.first()).hasMatch()) maybe.prepend(r); else maybe << r;
        } }
        if (roots.first().startsWith("hue")) last << "o" + roots.first().mid(3) + end;
    }
    foreach (const QString &s, sure + maybe + last) { add(s); if (s.contains(Re(u("[áéíóú]")))) add(bare(s)); }
    foreach (const QString &s, sure + maybe) add(s + "se");                                                 // "atreverse"

    // Small ones and how things are done: "pueblecito", "fríamente", "bellísima".
    if (w.endsWith("mente") && w.size() > 8) { QString a = w.left(w.size() - 5); if (a.endsWith('a')) add(a.left(a.size() - 1) + 'o'); add(a); }
    static const Re SMALL(u("^(.{3,}?)(ec|c)?(?:it|ill|uch)([oa])s?$")), VERY(u("^(.{2,})ísim([oa])s?$")); QRegularExpressionMatch s = SMALL.match(w), v = VERY.match(w);
    if (s.hasMatch()) {
        QString r = s.captured(1), a = s.captured(3), last = r.right(2).left(1); int vowel = QString("aeiou").indexOf(last);
        if (r.endsWith("qu")) add(r.left(r.size() - 2) + 'c' + a);
        if (s.captured(2) != "c") { add(r + a); add(r + 'o'); add(r + 'e'); }
        add(r); if (vowel >= 0) add(r.left(r.size() - 2) + u("áéíóú")[vowel] + r.right(1));                 // "saloncito"
    }
    if (v.hasMatch()) { add(v.captured(1) + v.captured(2)); add(v.captured(1) + 'o'); add(v.captured(1) + 'e'); add(v.captured(1)); }
    return out;
}
