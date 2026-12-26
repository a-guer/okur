#include "cekirdek/kulliyat/HtmlBloklari.h"

#include "cekirdek/kulliyat/MetinKurucu.h"

#include <QRegularExpression>
#include <QSet>

#include <initializer_list>

namespace kelam {
namespace html {

namespace {

using Kume = QSet<QString>;

Kume kume(std::initializer_list<const char*> adlar)
{
    Kume k;
    for (const char* a : adlar)
        k.insert(QString::fromLatin1(a));
    return k;
}

const Kume& bosOgeler()
{
    static const Kume k = kume({"area", "base", "basefont", "bgsound", "br", "col", "embed", "hr", "img",
                                "input", "keygen", "link", "meta", "param", "source", "track", "wbr"});
    return k;
}

// Açılışı, açık bir p'yi (düğme kapsamında) kapatan öğeler. h1–h6 ayrıca ele alınır.
const Kume& pKapatanlar()
{
    static const Kume k = kume({"address", "article", "aside", "blockquote", "center", "details", "dialog",
                                "dir", "div", "dl", "fieldset", "figcaption", "figure", "footer", "form",
                                "header", "hgroup", "hr", "listing", "main", "menu", "nav", "ol", "p", "pre",
                                "search", "section", "summary", "table", "ul", "xmp"});
    return k;
}

// Kapanışı "kapsamdaysa örtük kapanışları üret, o öğeye dek kapat" kuralıyla işlenen öğeler.
const Kume& blokKapanislari()
{
    static const Kume k = kume({"address", "article", "aside", "blockquote", "button", "center", "details",
                                "dialog", "dir", "div", "dl", "fieldset", "figcaption", "figure", "footer",
                                "header", "hgroup", "listing", "main", "menu", "nav", "ol", "pre", "search",
                                "section", "summary", "ul"});
    return k;
}

// HTML5 "special" öğeleri: eşsiz kapanış etiketinin aramasını durdurur.
const Kume& ozelOgeler()
{
    static const Kume k = kume(
        {"address", "applet", "area", "article", "aside", "base", "basefont", "bgsound", "blockquote", "body",
         "br", "button", "caption", "center", "col", "colgroup", "dd", "details", "dir", "div", "dl", "dt",
         "embed", "fieldset", "figcaption", "figure", "footer", "form", "frame", "frameset", "h1", "h2", "h3",
         "h4", "h5", "h6", "head", "header", "hgroup", "hr", "html", "iframe", "img", "input", "keygen", "li",
         "link", "listing", "main", "marquee", "menu", "meta", "nav", "noembed", "noframes", "noscript",
         "object", "ol", "p", "param", "plaintext", "pre", "script", "search", "section", "select", "source",
         "style", "summary", "table", "tbody", "td", "template", "textarea", "tfoot", "th", "thead", "title",
         "tr", "track", "ul", "wbr", "xmp"});
    return k;
}

const Kume& kapsamSinirlari()
{
    static const Kume k = kume({"applet", "caption", "html", "table", "td", "th", "marquee", "object", "template"});
    return k;
}

const Kume& ortukKapananlar()
{
    static const Kume k = kume({"dd", "dt", "li", "optgroup", "option", "p", "rb", "rp", "rt", "rtc"});
    return k;
}

// İçeriği etiket olarak okunmayan öğeler (RAWTEXT); RCDATA'da varlıklar çözülür.
const Kume& hamMetinOgeleri()
{
    static const Kume k = kume({"script", "style", "xmp", "iframe", "noembed", "noframes"});
    return k;
}
const Kume& rcdataOgeleri()
{
    static const Kume k = kume({"title", "textarea"});
    return k;
}

bool baslikMi(const QString& ad)
{
    return ad.size() == 2 && ad[0] == u'h' && ad[1] >= u'1' && ad[1] <= u'6';
}

bool asciiHarf(QChar c)
{
    return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
}

bool asciiRakam(QChar c)
{
    return c >= u'0' && c <= u'9';
}

bool onaltilik(QChar c)
{
    return asciiRakam(c) || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F');
}

bool etiketBoslugu(QChar c)
{
    return c == u' ' || c == u'\t' || c == u'\n' || c == u'\f' || c == u'\r';
}

// HTML5'in 0x80–0x9F sayısal başvuruları için Windows-1252 eşlemesi (Jsoup da uygular).
const char16_t win1252[32] = {0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                              0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
                              0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                              0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};

// s[i] == '&'. Çözülen metni verir, i'yi ilerletir. Tanınmayan başvuru "&" olarak kalır.
QString varlik(const QString& s, qsizetype& i, bool nitelikte)
{
    const qsizetype n = s.size();
    qsizetype k = i + 1;
    if (k < n && s[k] == u'#') {
        ++k;
        const bool hex = k < n && (s[k] == u'x' || s[k] == u'X');
        if (hex)
            ++k;
        const qsizetype basla = k;
        char32_t deger = 0;
        bool tasti = false;
        while (k < n && (hex ? onaltilik(s[k]) : asciiRakam(s[k]))) {
            const char16_t r = s[k].unicode();
            const char32_t basamak = r <= u'9' ? r - u'0' : (r | 0x20) - u'a' + 10;
            deger = deger * (hex ? 16 : 10) + basamak;
            if (deger > 0x10FFFF) {   // taşmayı önle; sonuç U+FFFD olur
                tasti = true;
                deger = 0x110000;
            }
            ++k;
        }
        if (k == basla) {
            ++i;
            return QStringLiteral("&");
        }
        if (k < n && s[k] == u';')
            ++k;
        i = k;
        if (tasti || deger == 0 || deger > 0x10FFFF || (deger >= 0xD800 && deger <= 0xDFFF))
            return QString(QChar(0xFFFD));
        if (deger >= 0x80 && deger <= 0x9F)
            return QString(QChar(win1252[deger - 0x80]));
        return QString::fromUcs4(&deger, 1);
    }
    while (k < n && asciiHarf(s[k]))
        ++k;
    while (k < n && asciiRakam(s[k]))
        ++k;
    const QString ad = s.mid(i + 1, k - i - 1);
    const bool noktaliVirgul = k < n && s[k] == u';';
    QString karsilik;
    if (ad == u"amp")
        karsilik = QStringLiteral("&");
    else if (ad == u"lt")
        karsilik = QStringLiteral("<");
    else if (ad == u"gt")
        karsilik = QStringLiteral(">");
    else if (ad == u"quot")
        karsilik = QStringLiteral("\"");
    else if (ad == u"nbsp")
        karsilik = QString(QChar(0x00A0));
    else if (ad == u"apos" && noktaliVirgul)   // HTML5 genişletilmiş varlık: ';' ister
        karsilik = QStringLiteral("'");
    if (karsilik.isNull()
        || (nitelikte && !noktaliVirgul && k < n && (s[k].isLetterOrNumber() || s[k] == u'='))) {
        ++i;
        return QStringLiteral("&");
    }
    i = noktaliVirgul ? k + 1 : k;
    return karsilik;
}

QString varliklariCoz(const QString& s, bool nitelikte)
{
    if (!s.contains(u'&'))
        return s;
    QString cikti;
    qsizetype i = 0;
    while (i < s.size()) {
        if (s[i] == u'&')
            cikti += varlik(s, i, nitelikte);
        else
            cikti += s[i++];
    }
    return cikti;
}

struct Etiket {
    QString ad;
    QList<std::pair<QString, QString>> oznitelikler;
    bool kendiKapanan = false;
};

// s[i] == '<' ve ad başlangıcı i+bas'ta. Etiketi okur; metin sonunda biterse nullopt (HTML5: atılır).
std::optional<Etiket> etiketOku(const QString& s, qsizetype& i, qsizetype bas)
{
    const qsizetype n = s.size();
    qsizetype j = i + bas;
    Etiket e;
    while (j < n && !etiketBoslugu(s[j]) && s[j] != u'/' && s[j] != u'>' && s[j] != u'<')
        e.ad += s[j++];
    e.ad = e.ad.toLower();
    while (true) {
        while (j < n && etiketBoslugu(s[j]))
            ++j;
        if (j >= n)
            return std::nullopt;
        const QChar c = s[j];
        if (c == u'>') {
            ++j;
            break;
        }
        if (c == u'<')   // Jsoup: belirtim dışı ama yazarın niyeti açık; etiket burada biter
            break;
        if (c == u'/') {
            ++j;
            if (j < n && s[j] == u'>') {
                e.kendiKapanan = true;
                ++j;
                break;
            }
            continue;
        }
        QString ad;
        ad += s[j++];   // ilk karakter '=' bile olsa adın parçasıdır
        while (j < n && !etiketBoslugu(s[j]) && s[j] != u'/' && s[j] != u'>' && s[j] != u'=')
            ad += s[j++];
        while (j < n && etiketBoslugu(s[j]))
            ++j;
        QString deger;
        if (j < n && s[j] == u'=') {
            ++j;
            while (j < n && etiketBoslugu(s[j]))
                ++j;
            if (j >= n)
                return std::nullopt;
            if (s[j] == u'"' || s[j] == u'\'') {
                const QChar tirnak = s[j++];
                const qsizetype kapanis = s.indexOf(tirnak, j);
                if (kapanis < 0)
                    return std::nullopt;
                deger = s.mid(j, kapanis - j);
                j = kapanis + 1;
            } else {
                while (j < n && !etiketBoslugu(s[j]) && s[j] != u'>')
                    deger += s[j++];
            }
            deger = varliklariCoz(deger, true);
        }
        ad = ad.toLower();
        bool var = false;
        for (const auto& [a, d] : e.oznitelikler)
            var = var || a == ad;
        if (!var)
            e.oznitelikler.append({ad, deger});
    }
    i = j;
    return e;
}

class Kurucu {
public:
    Agac agac;

    void metin(const QString& m)
    {
        if (m.isEmpty())
            return;
        Dugum d;
        d.metinMi = true;
        d.metin = m;
        ekle(std::move(d));
    }

    // Açılan öğenin ham metin olup olmadığını bildirir (içeriği etiket diye okunmaz).
    void baslangic(const Etiket& e)
    {
        const QString& ad = e.ad;
        if (ad == u"html" || ad == u"body" || ad == u"head" || ad == u"frameset")
            return;
        if (ad == u"li" || ad == u"dd" || ad == u"dt") {
            for (qsizetype i = m_yigin.size() - 1; i >= 0; --i) {
                const QString& dugum = ad_(m_yigin[i]);
                const bool eslesir = ad == u"li" ? dugum == u"li" : (dugum == u"dd" || dugum == u"dt");
                if (eslesir) {
                    ortukKapat(dugum);
                    kapatDek([&](const QString& a) { return a == dugum; });
                    break;
                }
                if (ozelOgeler().contains(dugum) && dugum != u"address" && dugum != u"div" && dugum != u"p")
                    break;
            }
            pKapsamdaysaKapat();
        } else if (baslikMi(ad)) {
            pKapsamdaysaKapat();
            if (!m_yigin.isEmpty() && baslikMi(ad_(m_yigin.last())))
                m_yigin.removeLast();
        } else if (pKapatanlar().contains(ad)) {
            pKapsamdaysaKapat();
        }
        Dugum d;
        d.ad = ad;
        d.oznitelikler = e.oznitelikler;
        const int sira = ekle(std::move(d));
        if (bosOgeler().contains(ad))
            return;
        m_yigin.append(sira);
        if (e.kendiKapanan)   // Jsoup: kendinden kapanan etiketin ardından sahte kapanış gönderir
            bitis(ad);
    }

    void bitis(const QString& ad)
    {
        if (ad == u"br") {
            baslangic(Etiket{ad, {}, false});
        } else if (ad == u"p") {
            if (!kapsamda([](const QString& a) { return a == u"p"; }, {QStringLiteral("button")})) {
                Dugum d;
                d.ad = ad;
                ekle(std::move(d));   // HTML5: eşsiz </p> boş bir p açıp kapatır
            } else {
                pKapat();
            }
        } else if (ad == u"li") {
            if (kapsamda([](const QString& a) { return a == u"li"; }, {QStringLiteral("ol"), QStringLiteral("ul")})) {
                ortukKapat(ad);
                kapatDek([](const QString& a) { return a == u"li"; });
            }
        } else if (ad == u"dd" || ad == u"dt" || blokKapanislari().contains(ad)) {
            if (kapsamda([&](const QString& a) { return a == ad; })) {
                ortukKapat(ad);
                kapatDek([&](const QString& a) { return a == ad; });
            }
        } else if (baslikMi(ad)) {
            if (kapsamda(baslikMi)) {
                ortukKapat({});
                kapatDek(baslikMi);
            }
        } else if (ad == u"table") {
            bool var = false;
            for (qsizetype i = m_yigin.size() - 1; i >= 0 && !var; --i) {
                const QString& a = ad_(m_yigin[i]);
                if (a == u"table")
                    var = true;
                else if (a == u"html" || a == u"template")
                    break;
            }
            if (var)
                kapatDek([](const QString& a) { return a == u"table"; });
        } else if (ad == u"body" || ad == u"html") {
            // Gövde parçasında yok sayılır.
        } else {
            // "Başka her kapanış etiketi" (biçim öğeleri dahil; benimseme algoritması yok).
            for (qsizetype i = m_yigin.size() - 1; i >= 0; --i) {
                const QString& a = ad_(m_yigin[i]);
                if (a == ad) {
                    ortukKapat(ad);
                    m_yigin.resize(i);
                    return;
                }
                if (ozelOgeler().contains(a))
                    return;
            }
        }
    }

private:
    QList<int> m_yigin;

    const QString& ad_(int sira) const { return agac.dugumler[sira].ad; }

    int ekle(Dugum d)
    {
        const int sira = int(agac.dugumler.size());
        agac.dugumler.append(std::move(d));
        if (m_yigin.isEmpty())
            agac.kokler.append(sira);
        else
            agac.dugumler[m_yigin.last()].cocuklar.append(sira);
        return sira;
    }

    template <typename Kosul>
    bool kapsamda(Kosul kosul, std::initializer_list<QString> ekSinirlar = {}) const
    {
        for (qsizetype i = m_yigin.size() - 1; i >= 0; --i) {
            const QString& a = ad_(m_yigin[i]);
            if (kosul(a))
                return true;
            if (kapsamSinirlari().contains(a))
                return false;
            for (const QString& s : ekSinirlar)
                if (a == s)
                    return false;
        }
        return false;
    }

    template <typename Kosul>
    void kapatDek(Kosul kosul)
    {
        while (!m_yigin.isEmpty()) {
            const bool son = kosul(ad_(m_yigin.last()));
            m_yigin.removeLast();
            if (son)
                return;
        }
    }

    void ortukKapat(const QString& haric)
    {
        while (!m_yigin.isEmpty()) {
            const QString& a = ad_(m_yigin.last());
            if (a == haric || !ortukKapananlar().contains(a))
                return;
            m_yigin.removeLast();
        }
    }

    void pKapat()
    {
        ortukKapat(QStringLiteral("p"));
        kapatDek([](const QString& a) { return a == u"p"; });
    }

    void pKapsamdaysaKapat()
    {
        if (kapsamda([](const QString& a) { return a == u"p"; }, {QStringLiteral("button")}))
            pKapat();
    }
};

} // namespace

QString Dugum::oznitelik(QStringView ad) const
{
    for (const auto& [a, d] : oznitelikler)
        if (a == ad)
            return d;
    return {};
}

bool Agac::metniVar(int i) const
{
    for (int c : dugumler[i].cocuklar) {
        const Dugum& d = dugumler[c];
        if (d.metinMi) {
            for (QChar ch : d.metin) {
                // Jsoup StringUtil.isActuallyWhitespace
                if (!(ch == u' ' || ch == u'\t' || ch == u'\n' || ch == u'\f' || ch == u'\r' || ch == QChar(0xA0)))
                    return true;
            }
        } else if (metniVar(c)) {
            return true;
        }
    }
    return false;
}

Agac parcala(const QString& s)
{
    Kurucu kurucu;
    QString metin;
    const auto metniVer = [&] {
        kurucu.metin(metin);
        metin.clear();
    };
    const qsizetype n = s.size();
    qsizetype i = 0;
    while (i < n) {
        const QChar c = s[i];
        if (c == u'&') {
            metin += varlik(s, i, false);
            continue;
        }
        if (c != u'<') {
            metin += c;
            ++i;
            continue;
        }
        const QChar sonraki = i + 1 < n ? s[i + 1] : QChar();
        if (asciiHarf(sonraki)) {
            const auto e = etiketOku(s, i, 1);
            if (!e)
                break;
            metniVer();
            kurucu.baslangic(*e);
            const bool ham = hamMetinOgeleri().contains(e->ad);
            if ((ham || rcdataOgeleri().contains(e->ad)) && !e->kendiKapanan) {
                // İçerik, eşleşen kapanış etiketine dek metindir.
                qsizetype son = i;
                while ((son = s.indexOf(QStringLiteral("</") + e->ad, son, Qt::CaseInsensitive)) >= 0) {
                    const qsizetype ardi = son + 2 + e->ad.size();
                    if (ardi >= n || etiketBoslugu(s[ardi]) || s[ardi] == u'/' || s[ardi] == u'>')
                        break;
                    son = ardi;
                }
                const QString icerik = s.mid(i, (son < 0 ? n : son) - i);
                kurucu.metin(ham ? icerik : varliklariCoz(icerik, false));
                i = son < 0 ? n : son;
            }
            continue;
        }
        if (sonraki == u'/') {
            const QChar ucuncu = i + 2 < n ? s[i + 2] : QChar();
            if (asciiHarf(ucuncu)) {
                const auto e = etiketOku(s, i, 2);
                if (!e)
                    break;
                metniVer();
                kurucu.bitis(e->ad);
            } else if (ucuncu == u'>') {
                i += 3;
            } else if (i + 2 >= n) {
                metin += QStringLiteral("</");
                i = n;
            } else {   // sahte yorum
                metniVer();
                const qsizetype son = s.indexOf(u'>', i);
                i = son < 0 ? n : son + 1;
            }
            continue;
        }
        if (sonraki == u'!' || sonraki == u'?') {
            metniVer();
            if (QStringView(s).mid(i).startsWith(u"<!--")) {
                const qsizetype son = s.indexOf(QStringLiteral("-->"), i + 4);
                i = son < 0 ? n : son + 3;
            } else {
                const qsizetype son = s.indexOf(u'>', i);
                i = son < 0 ? n : son + 1;
            }
            continue;
        }
        metin += c;
        ++i;
    }
    metniVer();
    return std::move(kurucu.agac);
}

} // namespace html

namespace {

const QSet<QString>& atlananlar()
{
    static const QSet<QString> k = html::kume({"script", "iframe", "object", "img", "style"});
    return k;
}

const QSet<QString>& blokOgeleri()
{
    static const QSet<QString> k =
        html::kume({"p", "h1", "h2", "h3", "h4", "h5", "h6", "div", "li", "blockquote", "pre", "section",
                    "article", "figure", "figcaption", "dt", "dd", "td", "th", "center", "header", "footer"});
    return k;
}

// Java String.trim(): baştaki ve sondaki <= ' ' karakterler.
QString javaKirp(const QString& s)
{
    qsizetype b = 0, e = s.size();
    while (b < e && s[b].unicode() <= u' ')
        ++b;
    while (e > b && s[e - 1].unicode() <= u' ')
        --e;
    return s.mid(b, e - b);
}

bool farscaMi(const html::Dugum& d)
{
    return d.oznitelik(u"lang").startsWith(u"fa", Qt::CaseInsensitive)
           || d.oznitelik(u"xml:lang").startsWith(u"fa", Qt::CaseInsensitive);
}

// En az bir harf var ve hepsi Arap yazısından. Dipnot işaretleri sayılmaz.
bool butunHarfleriArapca(const QList<Parca>& parcalar)
{
    bool harfVar = false;
    for (const Parca& p : parcalar) {
        if (p.tur == ParcaTuru::DipnotIsareti)
            continue;
        const QString& m = p.metin;
        for (qsizetype i = 0; i < m.size(); ++i) {
            char32_t c = m[i].unicode();
            if (m[i].isHighSurrogate() && i + 1 < m.size() && m[i + 1].isLowSurrogate()) {
                c = QChar::surrogateToUcs4(m[i], m[i + 1]);
                ++i;
            }
            if (!QChar::isLetter(c))
                continue;
            // Uzatma çizgisi (U+0640) Unicode'da harftir ama yazısı "ortak"tır.
            if (QChar::script(c) != QChar::Script_Arabic && c != 0x0640)
                return false;
            harfVar = true;
        }
    }
    return harfVar;
}

// Görev 9 (O14): InDesign (_idFootnoteLink; Kırık Testi 19'da href başka dosyayı da adlar), Word (#_ftnN, #_ednN) ve
// Calibre (#dipnotlarN, #defaultN, #footnote-…) işaretinin hedefi: href'te '#'ten sonrası. Geri bağlantılar (…-backlink,
// #_ftnrefN, #_dipnotlarN) işaret değildir. Değilse boş.
QString yeniIsaretHedefi(const QString& href, const QString& siniflar)
{
    const qsizetype diyez = href.lastIndexOf(u'#');
    if (diyez < 0)
        return {};
    const QString hedef = href.mid(diyez + 1);
    if (hedef.isEmpty() || hedef.endsWith(u"-backlink"))
        return {};
    static const QRegularExpression word(QStringLiteral("^_(ftn|edn)\\d+$"));
    static const QRegularExpression calibre(QStringLiteral("^(dipnotlar|default)\\d+$"));
    const bool yerel = diyez == 0;
    if (siniflar.contains(u"_idfootnotelink") || word.match(hedef).hasMatch()
        || (yerel && (calibre.match(hedef).hasMatch() || hedef.startsWith(u"footnote-"))))
        return hedef;
    return {};
}

// Word notunun çapası (<a name="_ftn5">): notun Notice bloğundaki başı.
bool wordNotCapasi(const QString& kimlik)
{
    static const QRegularExpression k(QStringLiteral("^_(ftn|edn)\\d+$"));
    return k.match(kimlik).hasMatch();
}

// Not bağlantısı içindeki parçalardan yalnız Dipnot bloğunun ilk yazısı not numarasıdır.
void numarayiBirak(QList<Parca>& parcalar, bool dipnot)
{
    bool basta = dipnot;
    for (Parca& p : parcalar) {
        const bool yazi = p.tur != ParcaTuru::SatirSonu && !ic::kotlinBos(p.metin);
        p.numara = p.numara && basta && yazi;
        basta = basta && !yazi;
    }
}

} // namespace

QList<Blok> HtmlBloklari::ayristir(const QString& kaynak)
{
    m_agac = html::parcala(kaynak);
    m_bloklar.clear();
    m_blokCapasi.clear();
    m_capaKumeleri = {QSet<QString>()};
    m_capa = 0;
    m_parcalar.reset();
    m_bekleyenNotlar.clear();
    m_notCapalari.clear();
    m_dogrulanacak.clear();
    for (int k : m_agac.kokler)
        gez(k, Bicem{});
    bosalt();
    for (qsizetype i = 0; i < m_bloklar.size(); ++i)
        m_bloklar[i].capalar = m_capaKumeleri[m_blokCapasi[i]];
    return std::move(m_bloklar);
}

void HtmlBloklari::gez(int sira, const Bicem& bicem)
{
    const html::Dugum& d = m_agac.dugum(sira);
    if (!d.metinMi) {
        oge(sira, bicem);
        return;
    }
    QString deger = d.metin;
    deger.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(u'\r', u'\n');
    if (!m_parcalar) {
        m_metin.atla(deger);
        return;
    }
    const ParcaTuru tur = bicem.hedef ? ParcaTuru::DipnotIsareti
                          : bicem.arapca ? ParcaTuru::Arapca
                                         : ParcaTuru::Metin;
    m_parcalar->append(m_metin.parca(deger, tur, {}, bicem.kalin, bicem.egik, bicem.hedef.value_or(QString())));
    m_parcalar->last().numara = bicem.notBagi;
}

void HtmlBloklari::oge(int sira, const Bicem& bicem)
{
    const html::Dugum& d = m_agac.dugum(sira);
    const QString& ad = d.ad;
    if (atlananlar().contains(ad))
        return;
    if (ad == u"br") {
        if (m_parcalar)
            m_parcalar->append(m_metin.satirSonu());
        return;
    }
    // Kaynakta bozulmuş <br class="calibre1">: adı "class=calibre1" olan öğe. İçi varsa yine gezilir.
    if (ad.startsWith(u"class=calibre") && m_parcalar)
        m_parcalar->append(m_metin.satirSonu());
    const QString siniflar = javaKirp(d.oznitelik(u"class")).toLower();
    QString kimlik = d.oznitelik(u"id");
    if (kimlik.isEmpty())
        kimlik = d.oznitelik(u"name");
    if (!kimlik.isEmpty())   // Kotlin'deki gibi flush/start'tan önce: blok öğesinin kimliği önceki kümeye düşer
        m_capaKumeleri[m_capa].insert(kimlik);

    Bicem ic = bicem;
    ic.kalin = bicem.kalin || ad == u"b" || ad == u"strong" || siniflar.contains(u"bold");
    ic.egik = bicem.egik || ad == u"em" || ad == u"i" || siniflar.contains(u"vurgu") || siniflar.contains(u"ital")
              || siniflar.contains(u"talik") || siniflar.contains(u"talic");   // "İtalik"in bozuk yazımı: x-talik, Metin--talic
    ic.arapca = bicem.arapca || siniflar.contains(u"arabic") || d.oznitelik(u"lang").startsWith(u"ar");
    ic.alinti = bicem.alinti || ad == u"blockquote";
    ic.notBagi = bicem.notBagi
                 || (ad == u"a" && (siniflar.contains(u"footnote-anchor") || siniflar.contains(u"footnoteanchor")
                                    || siniflar.contains(u"footnote-link")));
    if (!bicem.hedef && ad == u"a") {
        const QString href = d.oznitelik(u"href");
        if (href.startsWith(u'#') && (siniflar.contains(u"footnote-link") || d.oznitelik(u"role") == u"doc-noteref")) {
            ic.hedef = href.mid(1);
        } else if (const QString hedef = yeniIsaretHedefi(href, siniflar); !hedef.isEmpty()) {
            ic.hedef = hedef;
            m_dogrulanacak.insert(hedef);
        }
    }

    const QList<int>& cocuklar = d.cocuklar;   // gezinti sırasında m_agac değişmez
    if (blokOgeleri().contains(ad)) {
        bosalt();
        // InDesign notunun kimliği: notun önündeki (KT14'te notu saran) _idFootnote div'i; not sonraki bloktur.
        if (ad == u"div" && !kimlik.isEmpty() && siniflar.split(u' ', Qt::SkipEmptyParts).contains(u"_idfootnote"))
            m_bekleyenNotlar << kimlik;
        basla(ad, siniflar, farscaMi(d), bicem.alinti);
        for (int c : cocuklar)
            gez(c, ic);
        bosalt();
    } else {
        if (!m_parcalar && m_agac.metniVar(sira))
            basla(QStringLiteral("p"), {});
        if (m_parcalar && ad == u"a" && wordNotCapasi(kimlik) && !m_notCapalari.contains(kimlik))
            m_notCapalari.insert(kimlik, int(m_metin.metin().size()));
        for (int c : cocuklar)
            gez(c, ic);
    }
}

void HtmlBloklari::basla(const QString& ad, const QString& siniflar, bool farsca, bool alinti)
{
    m_parcalar = QList<Parca>();
    m_notCapalari.clear();
    m_wordNotu = siniflar.split(u' ', Qt::SkipEmptyParts).contains(u"notice");
    m_capaKumeleri.append(QSet<QString>());
    m_capa = int(m_capaKumeleri.size()) - 1;
    m_derinlik = ad.size() == 2 && ad[0] == u'h' && ad[1].isDigit() ? ad[1].digitValue() : 1;
    if (m_derinlik > 1 || ad == u"h1") {
        m_tur = BlokTuru::Baslik;
    } else if (siniflar.contains(u"baslik") || siniflar.contains(u"ba-l-k")) {
        m_tur = BlokTuru::Baslik;
        m_derinlik = 3;
    } else if (siniflar.contains(u"dipnot") || siniflar.contains(u"dip-siir")) {
        m_tur = BlokTuru::Dipnot;
    } else if (farsca || siniflar.contains(u"farsca")) {
        m_tur = BlokTuru::Farsca;
    } else if (siniflar.contains(u"arabic")) {
        m_tur = BlokTuru::Arapca;
    } else if (siniflar.contains(u"siir") || siniflar.contains(u"x-iir") || (alinti && ad == u"p")) {
        m_tur = BlokTuru::Siir;
    } else if (siniflar.contains(u"takdim-isim") || siniflar.contains(u"takdim_isim")) {
        m_tur = BlokTuru::Imza;
    } else if (siniflar.contains(u"bibliyografya")) {
        m_tur = BlokTuru::Kaynakca;
    } else if (ad == u"li") {
        m_tur = BlokTuru::Liste;
    } else {
        m_tur = BlokTuru::Paragraf;
    }
    // Hiza Android'deki türlerden gelir (orada şiir yalnız Spot-Siir'dir); Anytype çıktısı buna bağlıdır.
    // Yeni türlerin hizasını Dizgici türden verir.
    const bool ortali = m_tur == BlokTuru::Baslik
                        || (m_tur != BlokTuru::Dipnot && siniflar.contains(u"spot-siir"));
    m_hiza = ortali ? Hiza::Orta : Hiza::IkiYana;
}

void HtmlBloklari::bosalt()
{
    if (!m_parcalar)
        return;
    QList<Parca> parcalar = std::move(*m_parcalar);
    m_parcalar.reset();
    bool dolu = false;
    for (const Parca& p : parcalar)
        dolu = dolu || (p.tur != ParcaTuru::SatirSonu && !ic::kotlinBos(p.metin));
    if (!dolu)
        return;
    if ((m_tur == BlokTuru::Paragraf || m_tur == BlokTuru::Siir) && butunHarfleriArapca(parcalar))
        m_tur = BlokTuru::Arapca;
    numarayiBirak(parcalar, m_tur == BlokTuru::Dipnot);
    Blok b;
    b.tur = m_tur;
    b.derinlik = m_derinlik;
    b.hiza = m_hiza;
    b.parcalar = std::move(parcalar);
    b.notCapalari = std::exchange(m_notCapalari, {});
    b.wordNotu = m_wordNotu;
    for (const QString& k : std::exchange(m_bekleyenNotlar, {}))
        b.notCapalari.insert(k, b.bas());
    m_bloklar.append(std::move(b));
    m_blokCapasi.append(m_capa);
}

} // namespace kelam
