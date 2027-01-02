#include "cekirdek/anytype/NotBloklari.h"

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QList>
#include <QStringList>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

// ---- Satır içi işaretleme ----

struct Oge {
    enum Tur { Yazi, Ac, Kapat } tur = Yazi;
    QString metin;      // Yazi: kaçışsız yazı; Ac/Kapat: `*` ya da `**`
    bool eslesti = false;   // Ac: kapanışı var (yoksa yazıdır)
    bool operator==(const Oge&) const = default;
};

struct Satir {
    QList<Oge> ogeler;          // eşleşmeyen Ac kalmaz: yazıya çevrilir, komşu yazılar birleşir
    bool yabanci = false;       // düzenleme metninde karşılığı olmayan işaretleme (bağlantı, renk, kod…)
};

enum class Kip {
    Duzenleme,   // yalnız `*`, `**` ve `\`
    Anytype      // motorun verdiği metin: öbür işaretler tanınır (yabanci), düz metinden ayıklanır
};

bool asciiNoktalama(QChar c)
{
    const ushort u = c.unicode();
    return (u >= 0x21 && u <= 0x2f) || (u >= 0x3a && u <= 0x40) || (u >= 0x5b && u <= 0x60) || (u >= 0x7b && u <= 0x7e);
}

bool asciiHarf(QChar c) { return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z'); }

// `m[i]`de başlayan `c` dizisinin boyu.
int dizi(const QString& m, int i, QChar c)
{
    int n = 0;
    while (i + n < m.size() && m[i + n] == c) ++n;
    return n;
}

// Etiket biçimli dizinin ("<", isteğe bağlı "/", harf…) sonu (">" sonrası; tırnak içi atlanır); etiket değilse -1.
int etiketSonu(const QString& m, int i)
{
    int j = i + 1;
    if (j < m.size() && m[j] == u'/') ++j;
    if (j >= m.size() || !asciiHarf(m[j])) return -1;
    QChar tirnak;
    for (; j < m.size(); ++j) {
        if (!tirnak.isNull()) {
            if (m[j] == tirnak) tirnak = QChar();
        } else if (m[j] == u'"' || m[j] == u'\'') {
            tirnak = m[j];
        } else if (m[j] == u'>') {
            return j + 1;
        }
    }
    return int(m.size());
}

// "](hedef)": kapanan ayraçtan sonraki konum; bağlantı hedefi değilse -1.
int baglantiSonu(const QString& m, int i)
{
    if (i + 1 >= m.size() || m[i + 1] != u'(') return -1;
    int derinlik = 0;
    for (int j = i + 1; j < m.size(); ++j) {
        if (m[j] == u'\\') {
            ++j;
        } else if (m[j] == u'(') {
            ++derinlik;
        } else if (m[j] == u')' && --derinlik == 0) {
            return j + 1;
        }
    }
    return -1;
}

Satir satirCoz(const QString& m, Kip kip)
{
    Satir s;
    QList<Oge> l;
    QList<int> yigin;   // açık `*` / `**` ögeleri
    int baglanti = 0;
    auto yazi = [&](const QString& t) {
        if (t.isEmpty()) return;
        if (!l.isEmpty() && l.last().tur == Oge::Yazi)
            l.last().metin += t;
        else
            l << Oge{Oge::Yazi, t, false};
    };
    for (int i = 0; i < m.size();) {
        const QChar c = m[i];
        if (c == u'\\') {
            if (i + 1 < m.size() && asciiNoktalama(m[i + 1])) {
                yazi(m.mid(i + 1, 1));
                i += 2;
            } else {
                yazi(u"\\"_s);
                ++i;
            }
            continue;
        }
        if (c == u'*') {
            const int boy = dizi(m, i, c);
            const bool acar = i + boy < m.size() && !m[i + boy].isSpace();
            const bool kapar = i > 0 && !m[i - 1].isSpace();
            int n = boy;
            while (n > 0) {
                // Motorun sırası: en üstteki açık işaret sığıyorsa kapanır, yoksa kalanla yenisi açılır. Boş vurgu (`****`)
                // motorda yazıyı siler; burada yazı kalır.
                const bool bos = !yigin.isEmpty() && yigin.last() == l.size() - 1;
                if (kapar && !yigin.isEmpty() && !bos && l[yigin.last()].metin.size() <= n) {
                    const QString isaret = l[yigin.last()].metin;
                    l[yigin.takeLast()].eslesti = true;
                    l << Oge{Oge::Kapat, isaret, true};
                    n -= int(isaret.size());
                } else if (acar) {
                    const int en = n >= 2 ? 2 : 1;
                    yigin << int(l.size());
                    l << Oge{Oge::Ac, QString(en, u'*'), false};
                    n -= en;
                } else {
                    yazi(QString(n, u'*'));
                    n = 0;
                }
            }
            i += boy;
            continue;
        }
        if (kip == Kip::Anytype) {
            if (c == u'`') {
                const int n = dizi(m, i, c);
                int j = i + n;
                while (j < m.size()) {
                    const int k = dizi(m, j, c);
                    if (k == n) break;
                    j += k > 0 ? k : 1;
                }
                if (j < m.size()) {
                    s.yabanci = true;
                    yazi(m.mid(i + n, j - i - n));
                    i = j + n;
                } else {
                    yazi(m.mid(i, n));
                    i += n;
                }
                continue;
            }
            if (c == u'~' && dizi(m, i, c) == 2) {
                s.yabanci = true;
                i += 2;
                continue;
            }
            if (c == u'<') {
                if (const int son = etiketSonu(m, i); son > 0) {
                    s.yabanci = true;
                    i = son;
                    continue;
                }
            }
            if (c == u'[') {
                s.yabanci = true;
                ++baglanti;
                ++i;
                continue;
            }
            if (c == u']' && baglanti > 0) {
                if (const int son = baglantiSonu(m, i); son > 0) {
                    --baglanti;
                    i = son;
                    continue;
                }
            }
        }
        yazi(QString(c));
        ++i;
    }
    for (Oge& o : l)
        if (o.tur == Oge::Ac && !o.eslesti) o.tur = Oge::Yazi;
    for (const Oge& o : std::as_const(l)) {
        if (o.tur == Oge::Yazi && !s.ogeler.isEmpty() && s.ogeler.last().tur == Oge::Yazi)
            s.ogeler.last().metin += o.metin;
        else
            s.ogeler << Oge{o.tur, o.metin, o.tur != Oge::Yazi};
    }
    return s;
}

template <typename F>
QString yazdir(const Satir& s, F yaziBicimi)
{
    QString r;
    for (const Oge& o : s.ogeler) r += o.tur == Oge::Yazi ? yaziBicimi(o.metin) : o.metin;
    return r;
}

// Motora yazılan biçim: işaretler aynen, yazı kaçışlı.
QString anytypeMetni(const Satir& s) { return yazdir(s, [](const QString& t) { return kacis(t); }); }

QString duzYazi(const Satir& s)
{
    QString r;
    for (const Oge& o : s.ogeler)
        if (o.tur == Oge::Yazi) r += o.metin;
    return r;
}

// Özetin metni: kalın ve eğik, iç içe geçişlerine göre değil aralıklarına göre yazılır. Motor vurguyu kendi sırasıyla
// okutur ("*a **b***" → "*a* ***b***", "**a****b**" → "**ab**"; anyblockjson/inline.go): kalın dışta, eğik onun sınırlarında
// bölünür, aralık kenarındaki boşluk vurgulanmaz. İç içe olmayan vurguda sonuç anytypeMetni ile aynıdır.
QString ozetMetni(const Satir& s)
{
    QString yazi;
    QList<int> kalin, egik;   // karakter başına: aralık numarası, 0 → yok
    int k = 0, e = 0;
    for (const Oge& o : s.ogeler) {
        if (o.tur == Oge::Yazi) {
            yazi += o.metin;
            kalin.resize(yazi.size(), k > 0);
            egik.resize(yazi.size(), e > 0);
        } else {
            (o.metin.size() == 2 ? k : e) += o.tur == Oge::Ac ? 1 : -1;
        }
    }
    const int n = int(yazi.size());
    // `acik` olan en uzun dizileri (sinir: dizinin bölündüğü aralıklar) kenar boşlukları kırpılmış hâlde numaralar.
    auto numarala = [&](QList<int>& acik, const QList<int>* sinir) {
        int no = 0;
        for (int i = 0; i < n;) {
            if (!acik[i]) {
                ++i;
                continue;
            }
            int j = i + 1;
            while (j < n && acik[j] && (!sinir || (*sinir)[j] == (*sinir)[i])) ++j;
            int a = i, z = j;
            while (a < z && yazi[a].isSpace()) acik[a++] = 0;
            while (z > a && yazi[z - 1].isSpace()) acik[--z] = 0;
            ++no;
            for (; a < z; ++a) acik[a] = no;
            i = j;
        }
    };
    numarala(kalin, nullptr);
    numarala(egik, &kalin);
    QString r;
    for (int i = 0; i < n;) {
        int j = i + 1;
        while (j < n && kalin[j] == kalin[i] && egik[j] == egik[i]) ++j;
        const int oncekiK = i > 0 ? kalin[i - 1] : 0, oncekiE = i > 0 ? egik[i - 1] : 0;
        if (kalin[i] && kalin[i] != oncekiK) r += u"**"_s;
        if (egik[i] && egik[i] != oncekiE) r += u'*';
        r += kacis(yazi.mid(i, j - i));
        if (egik[i] && (j == n || egik[j] != egik[i])) r += u'*';
        if (kalin[i] && (j == n || kalin[j] != kalin[i])) r += u"**"_s;
        i = j;
    }
    return r;
}

QString duzenlemeSatiri(const Satir& s)
{
    // Yalın hâl aynı anlama geliyorsa kaçış gösterilmez ("2 * 3").
    const QString yalin = yazdir(s, [](const QString& t) { return t; });
    if (satirCoz(yalin, Kip::Duzenleme).ogeler == s.ogeler) return yalin;
    return yazdir(s, [](QString t) { return t.replace(u"\\"_s, u"\\\\"_s).replace(u"*"_s, u"\\*"_s); });
}

// ---- Blok türleri ----

struct Onek {
    QString metin, tur;
    int isaretli = -1;   // checkbox: 0/1
};
const QList<Onek>& onekler()
{
    static const QList<Onek> l{{u"### "_s, u"heading_3"_s}, {u"## "_s, u"heading_2"_s}, {u"# "_s, u"heading_1"_s},
        {u"- "_s, u"bulleted_list_item"_s}, {u"1. "_s, u"numbered_list_item"_s}, {u"> "_s, u"quote"_s},
        {u"[ ] "_s, u"checkbox"_s, 0}, {u"[x] "_s, u"checkbox"_s, 1}};
    return l;
}

QString turu(const QJsonObject& b) { return b.value(u"type"_s).toString(u"paragraph"_s); }
QString yazisi(const QJsonObject& b) { return b.value(u"text"_s).toString(); }

bool yaziTuru(const QString& t)
{
    return t == u"paragraph"_s
        || std::any_of(onekler().begin(), onekler().end(), [&](const Onek& o) { return o.tur == t; });
}

// Blok zemini: yoksa, "default" ya da Okur'un vurgu zeminiyse boş.
QString kullaniciZemini(const QJsonObject& b)
{
    const QString r = b.value(u"background_color"_s).toString();
    return r.isEmpty() || r == u"default"_s || NotBloklari::okurZemini(r) ? QString() : r;
}

bool renkli(const QJsonObject& b)
{
    if (const QString r = b.value(u"color"_s).toString(); !r.isEmpty() && r != u"default"_s) return true;
    return !kullaniciZemini(b).isEmpty();
}

// Yazısı olmayan blok `not.note`ta görünsün (metin boş kalıp not silinmiş sayılmasın).
QString yerTutucu(const QString& tur)
{
    static const QHash<QString, QString> adlar{{u"image"_s, u"resim"_s}, {u"file"_s, u"dosya"_s}, {u"video"_s, u"video"_s},
        {u"audio"_s, u"ses"_s}, {u"pdf"_s, u"pdf"_s}, {u"table"_s, u"tablo"_s}, {u"bookmark"_s, u"bağlantı"_s},
        {u"divider"_s, u"ayraç"_s}, {u"dataview"_s, u"liste"_s}, {u"equation"_s, u"formül"_s}};
    return u"[%1]"_s.arg(adlar.value(tur, u"içerik"_s));
}

// Satırın HTML'i: kalın ve eğik etiketleri düzgün iç içe (kapanış, açılışın tersi sırada: satirCoz yığınla eşler).
QString htmlYazisi(const Satir& s)
{
    QString r;
    for (const Oge& o : s.ogeler) {
        const QString ad = o.metin.size() == 2 ? u"b"_s : u"i"_s;
        r += o.tur == Oge::Yazi ? o.metin.toHtmlEscaped() : o.tur == Oge::Ac ? u'<' + ad + u'>' : u"</"_s + ad + u'>';
    }
    return r;
}

// Ekranda görünen satır: blok türü, imi ("• ", "2. ", "☑ ") ve yazısı. Numara, ardışık numaralı satırlarda artar.
struct GorunenSatir {
    QString tur, im;
    Satir yazi;
    bool bitti = false;
};
QList<GorunenSatir> gorunenSatirlar(const QJsonArray& bloklar)
{
    QList<GorunenSatir> l;
    int no = 0;
    for (const QJsonValue& v : bloklar) {
        const QJsonObject b = v.toObject();
        GorunenSatir g;
        g.tur = turu(b);
        no = g.tur == u"numbered_list_item"_s ? no + 1 : 0;
        if (g.tur == u"bulleted_list_item"_s)
            g.im = u"• "_s;
        else if (no > 0)
            g.im = u"%1. "_s.arg(no);
        else if (g.tur == u"checkbox"_s)
            g.im = (g.bitti = b.value(u"checked"_s).toBool()) ? u"☑ "_s : u"☐ "_s;
        g.yazi = satirCoz(yazisi(b), Kip::Anytype);
        if (g.yazi.ogeler.isEmpty() && !b.contains(u"text"_s) && !yaziTuru(g.tur))
            g.yazi.ogeler << Oge{Oge::Yazi, yerTutucu(g.tur), false};
        l << g;
    }
    return l;
}

QStringList sade(const QString& m)
{
    QStringList l;
    for (const QString& satir : m.split(u'\n'))
        if (const QString s = satir.trimmed(); !s.isEmpty()) l << s;
    return l;
}

}  // namespace

QJsonArray NotBloklari::bloklar(const QString& duzenlemeMetni)
{
    QJsonArray l;
    for (const QString& satir : duzenlemeMetni.split(u'\n')) {
        QJsonObject b{{u"type"_s, u"paragraph"_s}};
        QString govde = satir;
        for (const Onek& o : onekler()) {
            if (!satir.startsWith(o.metin)) continue;
            b[u"type"_s] = o.tur;
            if (o.isaretli >= 0) b[u"checked"_s] = o.isaretli == 1;
            govde = satir.mid(o.metin.size());
            break;
        }
        b[u"text"_s] = anytypeMetni(satirCoz(govde, Kip::Duzenleme));
        l << b;
    }
    return l;
}

std::optional<QString> NotBloklari::metin(const QJsonArray& bloklar)
{
    QStringList satirlar;
    const int girinti = bloklar.isEmpty() ? 0 : bloklar[0].toObject().value(u"indent"_s).toInt();
    for (const QJsonValue& v : bloklar) {
        const QJsonObject b = v.toObject();
        const QString tur = turu(b);
        if (!yaziTuru(tur) || renkli(b) || b.value(u"indent"_s).toInt() != girinti || yazisi(b).contains(u'\n'))
            return std::nullopt;
        const Satir s = satirCoz(yazisi(b), Kip::Anytype);
        if (s.yabanci) return std::nullopt;
        QString satir = duzenlemeSatiri(s);
        if (tur == u"paragraph"_s) {
            // Önek gibi başlayan paragraf: noktalama işareti kaçışlı ("\- x", "1\. x").
            for (const Onek& o : onekler())
                if (satir.startsWith(o.metin)) {
                    satir.insert(o.metin.startsWith(u'1') ? 1 : 0, u'\\');
                    break;
                }
        } else {
            const int isaretli = tur == u"checkbox"_s ? int(b.value(u"checked"_s).toBool()) : -1;
            for (const Onek& o : onekler())
                if (o.tur == tur && o.isaretli == isaretli) satir.prepend(o.metin);
        }
        satirlar << satir;
    }
    return satirlar.join(u'\n');
}

QString NotBloklari::duzMetin(const QJsonArray& bloklar)
{
    QStringList satirlar;
    for (const QJsonValue& v : bloklar) {
        const QJsonObject b = v.toObject();
        const QString t = duzYazi(satirCoz(yazisi(b), Kip::Anytype));
        satirlar << (t.isEmpty() && !b.contains(u"text"_s) && !yaziTuru(turu(b)) ? yerTutucu(turu(b)) : t);
    }
    return satirlar.join(u'\n');
}

QString NotBloklari::gorunenMetin(const QJsonArray& bloklar)
{
    QStringList l;
    for (const GorunenSatir& g : gorunenSatirlar(bloklar)) l << g.im + duzYazi(g.yazi);
    return l.join(u'\n');
}

QString NotBloklari::html(const QJsonArray& bloklar)
{
    static const QHash<QString, QString> etiketler{{u"heading_1"_s, u"h1"_s}, {u"heading_2"_s, u"h2"_s}, {u"heading_3"_s, u"h3"_s},
        {u"bulleted_list_item"_s, u"li"_s}, {u"numbered_list_item"_s, u"li"_s}, {u"quote"_s, u"blockquote"_s}};
    QString r, liste;   // açık liste: ul, ol
    auto listeyeGec = [&](const QString& yeni) {
        if (yeni == liste) return;
        if (!liste.isEmpty()) r += u"</"_s + liste + u'>';
        if (!yeni.isEmpty()) r += u'<' + yeni + u'>';
        liste = yeni;
    };
    for (const GorunenSatir& g : gorunenSatirlar(bloklar)) {
        listeyeGec(g.tur == u"bulleted_list_item"_s ? u"ul"_s : g.tur == u"numbered_list_item"_s ? u"ol"_s : QString());
        const QString e = etiketler.value(g.tur, u"p"_s);
        r += u'<' + e + u'>' + (liste.isEmpty() ? g.im : QString()) + htmlYazisi(g.yazi) + u"</"_s + e + u'>';
    }
    listeyeGec({});
    return r;
}

QString NotBloklari::ekranHtml(const QJsonArray& bloklar, const QString& soluk)
{
    QString r;
    for (const GorunenSatir& g : gorunenSatirlar(bloklar)) {
        QString y = htmlYazisi(g.yazi);
        if (g.tur.startsWith(u"heading_"_s)) y = u"<b>"_s + y + u"</b>"_s;
        if (g.bitti) y = u"<s>"_s + y + u"</s>"_s;
        if (g.bitti || g.tur == u"quote"_s) y = u"<span style=\"color:%1\">%2</span>"_s.arg(soluk, y);
        QString im = g.im;
        im.replace(u' ', QChar(QChar::Nbsp));
        // Satır aralığı düzenlenen nottaki gibi (NotBicimleyici::SATIR_YUZDESI). Boş satır da yer tutar (QTextDocument boş <p>'yi böyle ister).
        const QString ek = y.isEmpty() && im.isEmpty() ? u" -qt-paragraph-type:empty;"_s : QString();
        r += u"<p style=\"margin:0;%1 line-height:122%;%2\">%3%4</p>"_s.arg(
            im.isEmpty() ? QString() : u" margin-left:16px; text-indent:-16px;"_s, ek, im, y + (ek.isEmpty() ? QString() : u"<br/>"_s));
    }
    return r;
}

QString NotBloklari::ozet(const QJsonArray& bloklar)
{
    const int girinti = bloklar.isEmpty() ? 0 : bloklar[0].toObject().value(u"indent"_s).toInt();
    QJsonArray n;
    for (const QJsonValue& v : bloklar) {
        QJsonObject b = v.toObject();
        const QString tur = turu(b);
        const int g = b.value(u"indent"_s).toInt() - girinti;
        if (yaziTuru(tur)) {
            const Satir s = satirCoz(yazisi(b), Kip::Anytype);
            QJsonArray x{tur, g, s.yabanci ? yazisi(b) : ozetMetni(s)};
            if (tur == u"checkbox"_s) x << b.value(u"checked"_s).toBool();
            if (renkli(b)) x << b.value(u"color"_s).toString() << kullaniciZemini(b);
            n << x;
        } else {
            // Öbür türler bütünüyle; kimlik, konum, hiza ve oturuma göre değişen adres dışında.
            for (const QString& a : {u"id"_s, u"indent"_s, u"align"_s, u"url"_s}) b.remove(a);
            n << QJsonArray{tur, g, b};
        }
    }
    return ozet16(QString::fromUtf8(QJsonDocument(n).toJson(QJsonDocument::Compact)));
}

bool NotBloklari::okurZemini(const QString& anytypeRengi)
{
    static const QStringList zeminler = [] {
        QStringList l;
        for (const QString& r : kelam::VARSAYILAN_PALET)
            l << kelam::anytype::anytypeRengi(r);
        l.removeDuplicates();
        return l;
    }();
    return zeminler.contains(anytypeRengi);
}

bool NotBloklari::yaziBlogu(const QJsonObject& blok) { return yaziTuru(turu(blok)); }

QJsonArray NotBloklari::zeminli(const QJsonArray& bloklar, const QString& zemin)
{
    if (zemin.isEmpty()) return bloklar;
    QJsonArray l;
    for (const QJsonValue& v : bloklar) {
        QJsonObject b = v.toObject();
        if (yaziTuru(turu(b)) && kullaniciZemini(b).isEmpty()) b[u"background_color"_s] = zemin;
        l << b;
    }
    return l;
}

QJsonArray NotBloklari::duzMetinden(const QString& notMetni)
{
    QJsonArray l;
    auto ekle = [&](const QString& s) { l << QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, kacis(s)}}; };
    for (const QString& satir : notMetni.split(u'\n'))
        if (const QString s = satir.trimmed(); !s.isEmpty()) ekle(s);
    if (l.isEmpty()) ekle(QString());   // boş not da bir blokla görünür
    return l;
}

QString NotBloklari::duzdenMetin(const QString& duz)
{
    QJsonArray l;
    for (const QString& s : duz.split(u'\n'))
        l << QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, kacis(s)}};
    return metin(l).value_or(duz);
}

bool NotBloklari::duzYazilabilir(const QJsonArray& bloklar)
{
    // A2-29: satır kenarı boşluğu ve yazısız yazı blokları (boş paragraf) sayılmaz; tür, girinti, renk, zemin ve vurgu sayılır.
    QJsonArray yazili;
    for (const QJsonValue& v : bloklar) {
        QJsonObject b = v.toObject();
        if (yaziTuru(turu(b))) {
            if (duzYazi(satirCoz(yazisi(b), Kip::Anytype)).trimmed().isEmpty()) continue;
            b[u"text"_s] = yazisi(b).trimmed();
        }
        yazili << b;
    }
    if (yazili.isEmpty()) return true;   // yazısız not: düz metni boştur
    return ozet(duzMetinden(duzMetin(yazili))) == ozet(yazili);
}

bool NotBloklari::ayniMetin(const QString& a, const QString& b) { return sade(a) == sade(b); }

std::optional<QString> NotBloklari::ekleriBirlestir(const QString& taban, const QString& oteki, const QString& yeni)
{
    struct Metin {
        QStringList ham, duz;    // bütün satırlar; yazısı olanların düz hâli
        QList<int> yer;          // düz satır → ham satır
        explicit Metin(const QString& m) : ham(m.split(u'\n'))
        {
            for (int i = 0; i < ham.size(); ++i)
                if (const QString d = duzMetin(bloklar(ham[i])).trimmed(); !d.isEmpty()) {
                    duz << d;
                    yer << i;
                }
        }
        int ekBasi(int satir) const { return satir < 0 ? 0 : yer[satir] + 1; }
    };
    const QStringList t = sade(taban);
    Metin o(oteki);
    const Metin y(yeni);
    const int n = int(t.size());
    // Kullanıcı: taban olduğu gibi duruyor, yalnız son satırı uzamış olabilir.
    if (y.duz.size() < n) return std::nullopt;
    for (int i = 0; i < n; ++i)
        if (i < n - 1 ? y.duz[i] != t[i] : !y.duz[i].startsWith(t[i])) return std::nullopt;
    // Öteki: taban'ın satırları aynı sırayla içinde (sondan eşlenir: ek, taban'ın satırını yinelemiş olabilir).
    QList<int> es(n);
    for (int i = n - 1, j = int(o.duz.size()) - 1; i >= 0; --i, --j) {
        while (j >= 0 && o.duz[j] != t[i]) --j;
        if (j < 0) return std::nullopt;
        es[i] = j;
    }
    const int son = n > 0 ? es.last() : -1;
    const QStringList otekiEki = o.duz.mid(son + 1), benim = y.duz.mid(n);
    if (son == n - 1 && icerir(benim, otekiEki)) return yeni;
    for (int i = 0; i < n; ++i) o.ham[o.yer[es[i]]] = y.ham[y.yer[i]];   // biçimi de kullanıcının gördüğü
    if (icerir(otekiEki, benim)) return o.ham.join(u'\n');
    while (!o.ham.isEmpty() && o.ham.last().trimmed().isEmpty()) o.ham.removeLast();
    return (o.ham + y.ham.mid(y.ekBasi(n - 1))).join(u'\n');
}

bool NotBloklari::icerir(const QStringList& l, const QStringList& parca)
{
    for (qsizetype i = 0; i + parca.size() <= l.size(); ++i)
        if (l.mid(i, parca.size()) == parca) return true;
    return false;
}

bool NotBloklari::kapsar(const QString& uzun, const QString& kisa) { return icerir(sade(uzun), sade(kisa)); }

namespace {

// Düzenleme metninin satırları ve yazısı olanların düz hâli (ekleriBirlestir'deki gibi).
struct Satirlar {
    QStringList ham, duz;
    QList<int> yer;   // düz satır → ham satır
    explicit Satirlar(const QString& m) : ham(m.split(u'\n'))
    {
        for (int i = 0; i < ham.size(); ++i)
            if (const QString d = NotBloklari::duzMetin(NotBloklari::bloklar(ham[i])).trimmed(); !d.isEmpty()) {
                duz << d;
                yer << i;
            }
    }
};

// `ekleyen` (düzenleme metni) `taban`a yalnız eklemişse (son satırını uzatmış olabilir) eki `hedef`in (düzenleme metni)
// sonuna, uzantıyı hedefteki aynı satıra koyar; ekleyen tabana dokunmuşsa ya da uzatılan satır hedefte yoksa nullopt.
std::optional<QString> ekiEkle(const QString& taban, const QString& hedef, const QString& ekleyen)
{
    const QStringList t = sade(taban);
    const Satirlar e(ekleyen);
    const qsizetype n = t.size();
    if (e.duz.size() < n) return std::nullopt;
    for (qsizetype i = 0; i < n; ++i)
        if (i < n - 1 ? e.duz[i] != t[i] : !e.duz[i].startsWith(t[i])) return std::nullopt;
    const QString uzanti = n > 0 ? e.duz[n - 1].mid(t[n - 1].size()) : QString();
    QStringList ekHam = n > 0 ? e.ham.mid(e.yer[n - 1] + 1) : e.ham;
    while (!ekHam.isEmpty() && ekHam.last().trimmed().isEmpty()) ekHam.removeLast();
    const QStringList ekDuz = e.duz.mid(n);
    Satirlar h(hedef);
    if (uzanti.trimmed().isEmpty() && (ekDuz.isEmpty() || NotBloklari::icerir(h.duz, ekDuz))) return hedef;
    if (!uzanti.trimmed().isEmpty()) {
        qsizetype j = h.duz.size() - 1;
        while (j >= 0 && h.duz[j] != t[n - 1] && h.duz[j] != e.duz[n - 1]) --j;
        if (j < 0) return std::nullopt;
        if (h.duz[j] == t[n - 1]) h.ham[h.yer[j]] += NotBloklari::duzdenMetin(uzanti);
    }
    while (!h.ham.isEmpty() && h.ham.last().trimmed().isEmpty()) h.ham.removeLast();
    if (!ekDuz.isEmpty() && !NotBloklari::icerir(h.duz, ekDuz)) h.ham << ekHam;
    return h.ham.join(u'\n');
}

}  // namespace

std::optional<QString> NotBloklari::uzakEkiniEkle(const QString& taban, const QString& yerel, const QString& uzakDuz)
{
    return ekiEkle(taban, yerel, duzdenMetin(uzakDuz));
}

std::optional<QString> NotBloklari::yerelEkiniEkle(const QString& taban, const QString& yerel, const QString& uzakDuz)
{
    return ekiEkle(taban, duzdenMetin(uzakDuz), yerel);
}

QString NotBloklari::duzOzet(const QString& metin) { return anytype::ozet(sade(metin).join(u'\n'), 8); }

}  // namespace kelam::anytype
