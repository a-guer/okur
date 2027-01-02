#include "cekirdek/anytype/AnyBlockCevirici.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QColor>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <optional>

namespace kelam::anytype {

namespace {

// Anytype'ın on rengi için başvuru RGB'leri (Anytype'ın metin renk paleti; arka plan tonları aynı tonun açığıdır).
struct AnytypeRengiGirdisi {
    const char* ad;
    int r, g, b;
};
constexpr AnytypeRengiGirdisi ANYTYPE_RENKLERI[] = {
    {"grey", 182, 182, 182},  {"yellow", 236, 217, 27}, {"orange", 255, 181, 34}, {"red", 245, 85, 34},
    {"pink", 229, 28, 160},   {"purple", 171, 80, 204}, {"blue", 62, 88, 235},    {"ice", 42, 167, 238},
    {"teal", 15, 200, 186},   {"lime", 93, 212, 0},
};

struct Lab {
    double l, a, b;
};

// sRGB (D65) → CIE Lab.
Lab laba(int r, int g, int b)
{
    auto dogrusal = [](int v) {
        const double c = v / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    const double R = dogrusal(r), G = dogrusal(g), B = dogrusal(b);
    const double x = (0.4124564 * R + 0.3575761 * G + 0.1804375 * B) / 0.95047;
    const double y = (0.2126729 * R + 0.7151522 * G + 0.0721750 * B);
    const double z = (0.0193339 * R + 0.1191920 * G + 0.9503041 * B) / 1.08883;
    auto f = [](double t) { return t > 216.0 / 24389.0 ? std::cbrt(t) : (24389.0 / 27.0 * t + 16.0) / 116.0; };
    const double fx = f(x), fy = f(y), fz = f(z);
    return {116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz)};
}

// Okur'un vurgu renkleri soluk (düşük doygunluklu) tonlardır; doygun Anytype başvurularına Lab uzaklığıyla
// bakılırsa hepsi grey'e düşer. Bu yüzden önce kroma bakılır: eşiğin altı (nötr/topraksı gri) grey'dir; üstünde
// Lab'daki ton açısı (a*, b* düzleminde) en yakın olan kromatik renk seçilir. Açıklık sonucu etkilemez.
constexpr double NOTR_KROMA_ESIGI = 9.0;

double kroma(const Lab& x) { return std::hypot(x.a, x.b); }

double tonFarki(const Lab& x, const Lab& y)
{
    double f = std::fabs(std::atan2(x.b, x.a) - std::atan2(y.b, y.a));
    if (f > M_PI)
        f = 2 * M_PI - f;
    return f;
}

const QString UST_SIMGE_RAKAMLARI = QStringLiteral("⁰¹²³⁴⁵⁶⁷⁸⁹");

QString ustSimge(const QString& rakamlar)
{
    QString s;
    for (const QChar c : rakamlar)
        s += UST_SIMGE_RAKAMLARI[c.unicode() - u'0'];
    return s;
}

bool yalnizRakam(const QString& s)
{
    if (s.isEmpty())
        return false;
    return std::all_of(s.cbegin(), s.cend(), [](QChar c) { return c >= u'0' && c <= u'9'; });
}

// Dipnot işaretinin görünen hâli (ham, kaçışsız): "[12]" → "¹²"; sayı değilse parçanın metni olduğu gibi.
QString dipnotIsareti(const QString& metin)
{
    QString m = metin.trimmed();
    if (m.size() >= 2 && m.startsWith(u'[') && m.endsWith(u']'))
        m = m.mid(1, m.size() - 2).trimmed();
    return yalnizRakam(m) ? ustSimge(m) : metin;
}

QString baglantiKapanisi(const QString& nesne)
{
    return QStringLiteral("](anytype://object?objectId=%1)").arg(QString::fromLatin1(QUrl::toPercentEncoding(nesne)));
}

// Parçanın vurgu sınırlarıyla kesilmiş tek biçimli dilimi.
struct Dilim {
    QString metin;
    bool kalin = false;
    bool egik = false;
    QString arkaPlan;       // Anytype rengi; boşsa yok
    QString renk;           // yazı rengi (Anytype rengi; dipnotlarda "grey"); boşsa yok
    bool altiCizili = false;
    QString nesne;          // kelime nesnesi kimliği (parçanın TÜM sözcüğünden bulunur); boşsa bağlantı yok
    int parcaNo = -1;       // yalnız bağlantı kimliği için: farklı parçaların bağlantıları birleşmez
};

// Bitişik bağlantısız dilimler aynı biçimdeyse birleşir (parçadan bağımsız).
bool birlesir(const Dilim& a, const Dilim& b)
{
    return a.nesne.isEmpty() && b.nesne.isEmpty() && a.kalin == b.kalin && a.egik == b.egik
        && a.arkaPlan == b.arkaPlan && a.renk == b.renk && a.altiCizili == b.altiCizili;
}

// Dilimin bir işareti: `kimlik` iki bitişik dilimde aynıysa işaret açık kalır (SPEC §8.3 adım 5, "maximal runs").
struct Isaret {
    QString kimlik, ac, kapat;
};

struct Parca2 {
    QString metin;   // ham
    Dilim ozellik;   // bindiği biçimler (metin/parcaNo kullanılmaz)
    bool vurgulu = false;   // ** ve * bu parçada geçerli mi (baştaki/sondaki boşlukta değil)
};

// Aynı değerli bitişik parçaların en uzun koşusunun [bas, son] sınırları; değer boşsa koşu yok ({-1,-1}).
QList<std::pair<qsizetype, qsizetype>> kosular(const QList<Parca2>& l, const std::function<QString(const Parca2&)>& deger)
{
    QList<std::pair<qsizetype, qsizetype>> k(l.size(), {-1, -1});
    for (qsizetype i = 0; i < l.size();) {
        const QString v = deger(l[i]);
        qsizetype j = i;
        while (j + 1 < l.size() && deger(l[j + 1]) == v)
            ++j;
        if (!v.isEmpty())
            for (qsizetype m = i; m <= j; ++m)
                k[m] = {i, j};
        i = j + 1;
    }
    return k;
}

// Sabit iç içe geçme sırası (SPEC §8.3 adım 5, dıştan içe): bağlantı > <font color> > <font background> (aralıkları
// çakışıyorsa TEK etikette birleşir) > <u> > ** > *.
QList<QList<Isaret>> tumIsaretler(const QList<Parca2>& l)
{
    const auto renkKosu = kosular(l, [](const Parca2& p) { return p.ozellik.renk; });
    const auto arkaKosu = kosular(l, [](const Parca2& p) { return p.ozellik.arkaPlan; });
    QList<QList<Isaret>> sonuc;
    for (qsizetype i = 0; i < l.size(); ++i) {
        const Dilim& d = l[i].ozellik;
        QList<Isaret> r;
        if (!d.nesne.isEmpty())
            r << Isaret{QStringLiteral("L%1:%2").arg(d.parcaNo).arg(d.nesne), QStringLiteral("["), baglantiKapanisi(d.nesne)};
        const bool birlesik = !d.renk.isEmpty() && !d.arkaPlan.isEmpty() && renkKosu[i] == arkaKosu[i];
        if (birlesik) {
            r << Isaret{QStringLiteral("FM:%1|%2").arg(d.renk, d.arkaPlan),
                QStringLiteral("<font color=\"%1\" background=\"%2\">").arg(d.renk, d.arkaPlan), QStringLiteral("</font>")};
        } else {
            if (!d.renk.isEmpty())
                r << Isaret{QStringLiteral("FC:") + d.renk, QStringLiteral("<font color=\"%1\">").arg(d.renk),
                    QStringLiteral("</font>")};
            if (!d.arkaPlan.isEmpty())
                r << Isaret{QStringLiteral("FB:") + d.arkaPlan, QStringLiteral("<font background=\"%1\">").arg(d.arkaPlan),
                    QStringLiteral("</font>")};
        }
        if (d.altiCizili)
            r << Isaret{QStringLiteral("U"), QStringLiteral("<u>"), QStringLiteral("</u>")};
        // Markdown işaretleri baştaki/sondaki boşlukta durmaz (SPEC §8.3 adım 2).
        if (l[i].vurgulu && d.kalin)
            r << Isaret{QStringLiteral("B"), QStringLiteral("**"), QStringLiteral("**")};
        if (l[i].vurgulu && d.egik)
            r << Isaret{QStringLiteral("I"), QStringLiteral("*"), QStringLiteral("*")};
        sonuc << r;
    }
    return sonuc;
}

// Parçalar arası ortak işaretler açık kalır: `**a***b*` (kalın→eğik) ve `***x***` (kalın+eğik) SPEC §8.3 adım 5'in
// ve "ayrıştırıcı kanonik çıktının tam tersidir" kuralının (SPEC §8.3, "Parser discipline") kanonik çıktısıdır.
QString yaz(const QList<Parca2>& parcalar)
{
    const QList<QList<Isaret>> hepsi = tumIsaretler(parcalar);
    QString cikti;
    QList<Isaret> acik;
    for (qsizetype n = 0; n < parcalar.size(); ++n) {
        const Parca2& p = parcalar[n];
        const QList<Isaret>& isaretler = hepsi[n];
        qsizetype ortak = 0;
        while (ortak < acik.size() && ortak < isaretler.size() && acik[ortak].kimlik == isaretler[ortak].kimlik)
            ++ortak;
        while (acik.size() > ortak)
            cikti += acik.takeLast().kapat;
        for (qsizetype i = ortak; i < isaretler.size(); ++i) {
            cikti += isaretler[i].ac;
            acik << isaretler[i];
        }
        cikti += kacis(p.metin);
    }
    while (!acik.isEmpty())
        cikti += acik.takeLast().kapat;
    return cikti;
}

// Dilimi baştaki boşluk / çekirdek / sondaki boşluk olarak böler; boşluklar Markdown işareti taşımaz.
void dilimiEkle(const Dilim& d, QList<Parca2>& cikti)
{
    int bas = 0;
    int son = int(d.metin.size());
    while (bas < son && d.metin[bas].isSpace())
        ++bas;
    while (son > bas && d.metin[son - 1].isSpace())
        --son;
    auto ekle = [&](const QString& m, bool vurgulu) {
        if (!m.isEmpty())
            cikti << Parca2{m, d, vurgulu};
    };
    if (bas == son) {
        ekle(d.metin, false);
        return;
    }
    ekle(d.metin.left(bas), false);
    ekle(d.metin.mid(bas, son - bas), true);
    ekle(d.metin.mid(son), false);
}

// Kesim noktası taban karakter ile birleştirici işaretinin (Mn/Mc/Me) ya da vekil çiftin arasına düşmesin: ileri it.
int kesimiKaydir(const QString& m, int k)
{
    const int n = int(m.size());
    while (k > 0 && k < n) {
        const QChar c = m[k];
        const bool isaret = c.isLowSurrogate() || c.category() == QChar::Mark_NonSpacing
            || c.category() == QChar::Mark_SpacingCombining || c.category() == QChar::Mark_Enclosing;
        if (!isaret)
            break;
        ++k;
    }
    return k;
}

class Cevirici {
public:
    Cevirici(const CeviriAyari& ayar, int girinti) : m_ayar(ayar), m_girinti(girinti) {}

    QJsonArray bolum(const Bolum& b)
    {
        for (const Sayfa& s : b.sayfalar) {
            for (const Blok& blok : s.bloklar)
                govdeBlogu(blok);
            for (qsizetype i = 0; i < s.dipnotlar.size(); ++i)
                dipnotBlogu(s.dipnotlar[i], int(i) + 1);
            if (s.no && *s.no > 0)   // basılı sayfa numarası yoksa ayraç da yok
                sayfaAyraci(*s.no);
        }
        return m_bloklar;
    }

private:
    void ekle(const QString& tur, const QString& metin, const QString& hiza)
    {
        QJsonObject o;
        o[QStringLiteral("type")] = tur;
        o[QStringLiteral("text")] = metin;
        o[QStringLiteral("indent")] = m_girinti;
        if (!hiza.isEmpty())
            o[QStringLiteral("align")] = hiza;
        m_bloklar.append(o);
    }

    static QString hizaAdi(Hiza h)
    {
        switch (h) {
        case Hiza::IkiYana: return QStringLiteral("justify");
        case Hiza::Orta: return QStringLiteral("center");
        case Hiza::Sag: return QStringLiteral("right");
        case Hiza::Sol: break;
        }
        return {};
    }

    // Parçayı vurgu sınırlarından keser; her dilim için bindiği vurgulardan renk/altçizgi çıkarır. Bağlantı
    // kimliği parçanın tüm sözcüğünden bir kez bulunur ve bütün dilimlere verilir.
    void parcaDilimle(const Parca& p, int parcaNo, bool gri, QList<Dilim>& cikti) const
    {
        Dilim taban;
        if (gri)
            taban.renk = QStringLiteral("grey");
        taban.kalin = p.kalin;
        taban.egik = p.egik;
        taban.parcaNo = parcaNo;
        if (!p.anlam.isEmpty() && m_ayar.kelimeNesnesi && !p.metin.trimmed().isEmpty())
            taban.nesne = m_ayar.kelimeNesnesi(katliAnahtar(p.metin));
        const int n = int(p.metin.size());
        QList<int> kesimler{0, n};
        for (const VurguAraligi& v : m_ayar.vurgular) {
            for (const int k : {v.bas - p.bas, v.son - p.bas})
                if (k > 0 && k < n)
                    kesimler << kesimiKaydir(p.metin, k);
        }
        std::sort(kesimler.begin(), kesimler.end());
        kesimler.erase(std::unique(kesimler.begin(), kesimler.end()), kesimler.end());
        for (qsizetype i = 0; i + 1 < kesimler.size(); ++i) {
            Dilim d = taban;
            const int a = kesimler[i], z = kesimler[i + 1];
            if (a >= z)
                continue;
            d.metin = p.metin.mid(a, z - a);
            for (const VurguAraligi& v : m_ayar.vurgular) {
                // Dilim, (kaydırılmış) aralığın içinde mi: kaydırma yalnız birleştirici işaretleri ileri taşır.
                if (v.bas >= v.son || kesimiKaydir(p.metin, std::clamp(v.bas - p.bas, 0, n)) > a
                    || kesimiKaydir(p.metin, std::clamp(v.son - p.bas, 0, n)) < z)
                    continue;
                if (!v.renk.isEmpty() && d.arkaPlan.isEmpty())
                    d.arkaPlan = anytypeRengi(v.renk);
                d.altiCizili = d.altiCizili || v.altiCizili;
            }
            if (!cikti.isEmpty() && birlesir(cikti.last(), d))
                cikti.last().metin += d.metin;
            else
                cikti << d;
        }
    }

    // Blok metni (işaretli) ve görünür içerik olup olmadığı. Birden çok akış (tablo satırının hücreleri) " | " ile ayrılır.
    QString metinYaz(const QList<QList<Parca>>& akislar, bool* bos, bool gri = false, const QString& onEk = {})
    {
        QList<Parca2> parca2;
        Dilim griOzellik;
        if (gri)
            griOzellik.renk = QStringLiteral("grey");
        if (!onEk.isEmpty())
            parca2 << Parca2{onEk, griOzellik, false};
        bool icerikVar = false;
        QList<Dilim> dilimler;
        auto bosalt = [&] {
            for (const Dilim& d : dilimler)
                dilimiEkle(d, parca2);
            dilimler.clear();
        };
        int parcaNo = 0;   // satırın bütün hücrelerinde artar: parça bağlantıları hücreler arasında birleşmez
        for (qsizetype a = 0; a < akislar.size(); ++a) {
            if (a > 0)
                parca2 << Parca2{QStringLiteral(" | "), {}, false};
            for (const Parca& p : akislar[a]) {
                const int no = parcaNo++;
                if (p.tur == ParcaTuru::SatirSonu) {
                    bosalt();
                    parca2 << Parca2{QStringLiteral("\n"), {}, false};
                    continue;
                }
                if (p.tur == ParcaTuru::DipnotIsareti) {
                    bosalt();
                    const QString isaret = dipnotIsareti(p.metin);
                    icerikVar = icerikVar || !isaret.trimmed().isEmpty();
                    parca2 << Parca2{isaret, griOzellik, false};
                    continue;
                }
                for (const QChar c : p.metin)
                    icerikVar = icerikVar || !c.isSpace();
                parcaDilimle(p, no, gri, dilimler);
            }
            bosalt();
        }
        if (bos)
            *bos = !icerikVar;
        return yaz(parca2);
    }

    // Anytype tablosu yazılmaz (tasarım §10 Anytype planında): her satır bir paragraf.
    void tabloBloklari(const Tablo& tablo)
    {
        for (const TabloSatiri& satir : tablo.satirlar) {
            QList<QList<Parca>> akislar;
            for (const TabloHucresi& h : satir.hucreler)
                akislar << h.parcalar;
            bool bos = false;
            const QString metin = metinYaz(akislar, &bos);
            if (!bos)
                ekle(QStringLiteral("paragraph"), metin, {});
        }
    }

    void govdeBlogu(const Blok& blok)
    {
        if (blok.tablo) {
            tabloBloklari(*blok.tablo);
            return;
        }
        bool bos = false;   // resim ve sayfa işareti metinsizdir: atlanır
        const QString metin = metinYaz({blok.parcalar}, &bos);
        if (bos)
            return;
        const QString hiza = hizaAdi(blok.hiza);
        if (blok.tur == BlokTuru::Baslik) {
            const int d = std::clamp(blok.derinlik, 1, 3);
            ekle(QStringLiteral("heading_%1").arg(d), metin, hiza);
        } else {
            // Paragraf, Arapça (yazı tipi custom.css'te), Şiir (satırlar \n ile), gövdedeki Pırlanta dipnotu ve eklenen
            // kitabın liste maddesi, alıntısı, altyazısı.
            ekle(QStringLiteral("paragraph"), metin, hiza);
        }
    }

    void dipnotBlogu(const Blok& blok, int sira)
    {
        qsizetype ilk = 0;
        while (ilk < blok.parcalar.size() && blok.parcalar[ilk].tur != ParcaTuru::DipnotIsareti
               && blok.parcalar[ilk].metin.trimmed().isEmpty())
            ++ilk;
        const bool isaretli = ilk < blok.parcalar.size() && blok.parcalar[ilk].tur == ParcaTuru::DipnotIsareti;
        bool bos = false;
        // Gri yazı rengi dilim katmanında verilir (SPEC §8.3 adım 5 sırası); satır sonu rengi keser, her satır ayrı sarılır.
        const QString onEk = isaretli ? QString() : ustSimge(QString::number(sira)) + QStringLiteral(" ");
        const QString metin = metinYaz({blok.parcalar}, &bos, true, onEk);
        if (bos)
            return;
        ekle(QStringLiteral("paragraph"), metin, hizaAdi(blok.hiza));
    }

    void sayfaAyraci(int no)
    {
        ekle(QStringLiteral("paragraph"),
             QStringLiteral("<font color=\"grey\">— %1 —</font>").arg(no), QStringLiteral("center"));
    }

    const CeviriAyari& m_ayar;
    int m_girinti;
    QJsonArray m_bloklar;
};

} // namespace

namespace {
// `&` bir varlık başlatıyor mu: lt gt amp quot apos nbsp ya da sayısal (&#65; &#x41;) + `;` (SPEC §8.2).
bool varlikBaslar(const QString& m, qsizetype i)
{
    static const QRegularExpression desen(
        QStringLiteral("^&(?:lt|gt|amp|quot|apos|nbsp|#[0-9]+|#[xX][0-9a-fA-F]+);"));
    return desen.match(m.mid(i, 40)).hasMatch();
}
}  // namespace

// SPEC §8.2: `*` `\` `` ` `` `[` `]` `~` `<` `_` her zaman kaçışlanır (kanonikten geniş, güvenli). `&` yalnız geçerli bir
// varlığın başında kaçışlanır (`&amp;` metni görünür kalsın diye); motor kanonik okumada başka `&`'in kaçışını
// zaten kaldırır (`\&` → `&`), bu yüzden her `&`'i kaçışlamak okuma metnini bozardı (uyum testiyle doğrulandı).
QString kacis(const QString& metin)
{
    static const QString ozel = QStringLiteral("*\\`[]~<_");
    QString s;
    s.reserve(metin.size());
    for (qsizetype i = 0; i < metin.size(); ++i) {
        const QChar c = metin[i];
        if (ozel.contains(c) || (c == u'&' && varlikBaslar(metin, i)))
            s += u'\\';
        s += c;
    }
    return s;
}

QString nesneBaglantisi(const QString& etiket, const QString& nesne)
{
    return QStringLiteral("[%1").arg(kacis(etiket)) + baglantiKapanisi(nesne);
}

QString anytypeRengi(const QString& okurRengi)
{
    // Paletin altı yuvası açık tabloyla (Görev 9b düzeltme turu 1, m3): kahvenin kroması nötr eşiğinin altında kalıp griye
    // düşüyordu. Anytype'ta kahve yok; en yakın sıcak ton orange (kırmızıdan ve sarıdan ayrı). Altısı da ayrı renk.
    static const char* const YUVALAR[] = {"yellow", "red", "lime", "ice", "orange", "grey"};
    if (const std::optional<int> yuva = renkYuvasi(okurRengi))
        return QString::fromLatin1(YUVALAR[*yuva]);
    const QColor renk = renkCoz(okurRengi, false);
    const Lab hedef = laba(renk.red(), renk.green(), renk.blue());
    const AnytypeRengiGirdisi* en = &ANYTYPE_RENKLERI[0];   // grey
    if (kroma(hedef) >= NOTR_KROMA_ESIGI) {
        double enKucuk = 1e300;
        for (const AnytypeRengiGirdisi& g : ANYTYPE_RENKLERI) {
            if (std::strcmp(g.ad, "grey") == 0)
                continue;
            const double f = tonFarki(hedef, laba(g.r, g.g, g.b));
            if (f < enKucuk) {
                enKucuk = f;
                en = &g;
            }
        }
    }
    return QString::fromLatin1(en->ad);
}

QJsonArray bolumBloklari(const Bolum& bolum, const CeviriAyari& ayar, int girinti)
{
    return Cevirici(ayar, girinti).bolum(bolum);
}

} // namespace kelam::anytype
