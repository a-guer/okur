#include "arayuz/Tema.h"

#include "arayuz/Ayarlar.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QJSEngine>

#include <algorithm>

namespace kelam {

namespace {

QColor rgba(int r, int g, int b, float a)
{
    QColor c(r, g, b);
    c.setAlphaF(a);
    return c;
}

QColor hex(const char* h) { return QColor::fromString(QLatin1StringView(h)); }

QList<QColor> renkler(std::initializer_list<const char*> liste)
{
    QList<QColor> l;
    for (const char* h : liste)
        l.append(hex(h));
    return l;
}

} // namespace

// herkul.org paleti, açık
TemaDegerleri TemaDegerleri::t04()
{
    TemaDegerleri t;
    t.zemin = hex("#F7F8FB");
    t.desen = {{{0.12, 0.18}, rgba(205, 213, 239, .55f), 0.38},
               {{0.88, 0.26}, rgba(158, 175, 224, .30f), 0.42},
               {{0.50, 1.00}, rgba(232, 236, 248, .80f), 0.45}};
    t.yuzey = rgba(255, 255, 255, .72f);
    t.yuzey2 = hex("#E8ECF8");
    t.icYuzey = hex("#F7F8FB");
    t.murekkep = hex("#121C3A");
    t.soluk = hex("#5A6480");
    t.dahaSoluk = hex("#7A85A3");
    t.enSoluk = hex("#9EAFE0");
    t.vurgu = hex("#2D458E");
    t.gucluVurgu = hex("#243770");
    t.yumusakVurgu = hex("#E8ECF8");
    t.vurguCizgisi = hex("#CDD5EF");
    t.vurguYazi = hex("#FFFFFF");
    t.cizgi = hex("#DFE4F2");
    t.yumusakCizgi = hex("#E6EAF5");
    t.kalin = 1;
    t.yaricap = 18;
    t.bulaniklik = 22;
    t.doygunluk = 1.5;
    t.kartGolgesi = {{2, 4, rgba(18, 28, 58, .04f)}, {6, 16, rgba(18, 28, 58, .06f)}};
    t.golgeY = 6;
    t.golgeBulanik = 16;
    t.golgeRenk = t.kartGolgesi.at(1).renk;
    t.metin = 20;
    t.satir = 1.8;
    t.boya = rgba(45, 69, 142, .10f);
    t.isaret = rgba(255, 214, 102, .65f);
    t.ust = rgba(247, 248, 251, .72f);
    t.ustYazi = hex("#121C3A");
    t.kagit = hex("#FFFFFF");   // opak (herkul.org kâğıdı)
    t.kagitYazi = hex("#4A5470");
    t.kagitSoluk = hex("#5A6480");
    t.kapaklar = renkler({"#2D5BD7", "#C4553A", "#2E7F72", "#5B4BD1", "#9A6A08", "#14202B", "#2D5BD7"});
    t.kapakYazi = hex("#FFFFFF");
    t.hata = hex("#B42318");
    t.yerTutucu = hex("#757575");
    t.bagli = hex("#2E9E5B");
    return t;
}

// herkul.org paleti, koyu
TemaDegerleri TemaDegerleri::t11()
{
    TemaDegerleri t;
    t.zemin = hex("#0B1020");
    t.desen = {{{0.12, 0.18}, rgba(45, 69, 142, .30f), 0.40},
               {{0.88, 0.26}, rgba(108, 133, 208, .16f), 0.44},
               {{0.50, 1.00}, rgba(27, 42, 85, .50f), 0.46}};
    t.yuzey = rgba(18, 28, 58, .72f);
    t.yuzey2 = hex("#1B2A55");
    t.icYuzey = hex("#0F1730");
    t.murekkep = hex("#E8ECF8");
    t.soluk = hex("#AEBBDF");
    t.dahaSoluk = hex("#9EAFE0");
    t.enSoluk = hex("#6C85D0");
    t.vurgu = hex("#6C85D0");
    t.gucluVurgu = hex("#9EAFE0");
    t.yumusakVurgu = hex("#1B2A55");
    t.vurguCizgisi = hex("#2D458E");
    t.vurguYazi = hex("#0B1020");
    t.cizgi = hex("#1B2A55");
    t.yumusakCizgi = hex("#16204A");
    t.kalin = 1;
    t.yaricap = 18;
    t.bulaniklik = 22;
    t.doygunluk = 1.5;
    t.kartGolgesi = {{2, 4, rgba(0, 0, 0, .30f)}, {6, 16, rgba(0, 0, 0, .35f)}};
    t.golgeY = 6;
    t.golgeBulanik = 16;
    t.golgeRenk = t.kartGolgesi.at(1).renk;
    t.metin = 20;
    t.satir = 1.8;
    t.boya = rgba(108, 133, 208, .20f);
    t.isaret = rgba(255, 214, 102, .32f);
    t.ust = rgba(11, 16, 32, .72f);
    t.ustYazi = hex("#E8ECF8");
    t.kagit = hex("#121C3A");   // opak
    t.kagitYazi = hex("#CDD5EF");
    t.kagitSoluk = hex("#AEBBDF");
    t.kapaklar = renkler({"#3A5BD9", "#B5523C", "#2E7F72", "#5B4BD1", "#8A5E08", "#1E2740", "#3A5BD9"});
    t.kapakYazi = hex("#FFFFFF");
    t.hata = hex("#FF9C8F");
    t.yerTutucu = hex("#757575");
    t.bagli = hex("#2E9E5B");
    return t;
}

OkuyucuPaleti OkuyucuPaleti::al(int okumaTemasi, bool risale)
{
    const int i = okumaTemasi < 0 || okumaTemasi > 2 ? 0 : okumaTemasi;
    auto h = [i](const char* acik, const char* sepya, const char* koyu) {
        return hex(i == 0 ? acik : i == 1 ? sepya : koyu);
    };
    OkuyucuPaleti p;
    p.koyu = i == KARANLIK;
    p.sayfa = h("#F7F8FB", "#EDE4D3", "#0E1119");
    p.yuzey = h("#FFFFFF", "#FBF5E9", "#171C28");
    p.ic = h("#F7F8FB", "#EDE4D3", "#202737");
    p.cizgi = h("#DFE4F2", "#DED0B8", "#252C3C");
    p.yumusakCizgi = h("#E6EAF5", "#E7DCC6", "#202737");
    p.murekkep = h("#121C3A", "#2E2417", "#F2F5FC");
    p.govde = h("#2A3450", "#443728", "#C4CBDB");
    p.soluk = h("#4A5470", "#6B5C46", "#98A3BC");
    p.cokSoluk = h("#7A85A3", "#8A7A62", "#7A85A3");
    p.silik = h("#9EAFE0", "#A08F74", "#6C85D0");
    p.vurgu = h("#2D458E", "#8A5A2B", "#9EAFE0");
    p.gucluVurgu = h("#243770", "#6E4620", "#CDD5EF");
    p.yumusakVurgu = h("#E8ECF8", "#E7DCC6", "#202737");
    p.vurguCizgisi = h("#CDD5EF", "#DED0B8", "#2D458E");
    p.vurgulu = h("#B91C1C", "#A62018", "#F87171");
    p.anlamCizgisi = h("#FBBF24", "#FBBF24", "#D97706");
    p.vurguYazi = h("#FFFFFF", "#FFFFFF", "#0E1119");   // normal ve Risale vurgusunda ≥ 5.1:1 (tst_tema)
    if (risale) {
        p.vurgu = h("#AD5414", "#A04C10", "#E8A567");
        p.gucluVurgu = h("#8F4210", "#823C0A", "#F4C89B");
        p.yumusakVurgu = h("#FAF0E5", "#F3E5CD", "#2B2117");
        p.vurguCizgisi = h("#ECD8BF", "#E2CDAC", "#7A4A20");
    }
    return p;
}

QVariantMap OkuyucuPaleti::sozluk() const
{
    // Vurgu notlarının renkleri (Görev 9b, §7.10): yuva sırasıyla kenar (doygun) ve not kartının zemini.
    QVariantList kenarlar, zeminler, acik, karanlik;
    for (int y = 0; y < 6; ++y) {
        kenarlar << vurguKenarRengi(y, koyu);
        zeminler << vurguZeminRengi(y, yuzey, koyu);
        acik << vurguKenarRengi(y, false);      // açık zemin üstünde okunan (koyu) ton
        karanlik << vurguKenarRengi(y, true);   // koyu zemin üstünde okunan (açık) ton: seçim çubuğu
    }
    QVariantMap m{{QStringLiteral("sayfa"), sayfa},       {QStringLiteral("yuzey"), yuzey},
                       {QStringLiteral("ic"), ic},             {QStringLiteral("cizgi"), cizgi},
                       {QStringLiteral("yumusakCizgi"), yumusakCizgi}, {QStringLiteral("murekkep"), murekkep},
                       {QStringLiteral("govde"), govde},       {QStringLiteral("soluk"), soluk},
                       {QStringLiteral("cokSoluk"), cokSoluk}, {QStringLiteral("silik"), silik},
                       {QStringLiteral("vurgu"), vurgu},       {QStringLiteral("gucluVurgu"), gucluVurgu},
                       {QStringLiteral("yumusakVurgu"), yumusakVurgu}, {QStringLiteral("vurguCizgisi"), vurguCizgisi},
                       {QStringLiteral("vurgulu"), vurgulu},   {QStringLiteral("anlamCizgisi"), anlamCizgisi},
                       {QStringLiteral("vurguYazi"), vurguYazi}, {QStringLiteral("koyu"), koyu}};
    m.insert(QStringLiteral("vurguKenarlari"), kenarlar);
    m.insert(QStringLiteral("vurguZeminleri"), zeminler);
    m.insert(QStringLiteral("vurguAdlari"), VURGU_RENK_ADLARI);
    // Temadan bağımsız iki ton (koyu çubukta açık, açık çubukta koyu): seçim çubuğunun renk noktalarının kenarı (m8).
    m.insert(QStringLiteral("vurguKenarlariKoyu"), acik);
    m.insert(QStringLiteral("vurguKenarlariAcik"), karanlik);
    return m;
}

Tema* Tema::ornek()
{
    static Tema* tema = new Tema(Ayarlar::ornek());
    return tema;
}

Tema* Tema::create(QQmlEngine*, QJSEngine*)
{
    Tema* t = ornek();
    QJSEngine::setObjectOwnership(t, QJSEngine::CppOwnership);
    return t;
}

Tema::Tema(Ayarlar* ayarlar, QObject* ebeveyn) : QObject(ebeveyn), ayarlar_(ayarlar), d_(TemaDegerleri::t04())
{
    koyu_ = uygulamaKoyu();
    kitapYazisi_ = ayarlar_->kitapYazisi();
    d_ = koyu_ ? TemaDegerleri::t11() : TemaDegerleri::t04();
    okuma_ = etkinOkumaTemasi();
    connect(ayarlar_, &Ayarlar::degisti, this, &Tema::guncelle);
}

void Tema::sistemKoyuAyarla(bool koyu)
{
    if (sistemKoyu_ == koyu)
        return;
    sistemKoyu_ = koyu;
    guncelle();
}

void Tema::okumaCercevesiAyarla(bool izle)
{
    if (okumaCercevesi_ == izle)
        return;
    okumaCercevesi_ = izle;
    emit okumaCercevesiDegisti();
    guncelle();
}

void Tema::guncelle()
{
    const int okuma = etkinOkumaTemasi();
    const bool koyu = okumaCercevesi_ ? okuma == OkuyucuPaleti::KARANLIK : uygulamaKoyu();
    const int yazi = ayarlar_->kitapYazisi();
    const bool renk = koyu != koyu_;
    const bool yaziDegisti = yazi != kitapYazisi_;
    const bool okumaDegisti = okuma != okuma_;
    koyu_ = koyu;
    kitapYazisi_ = yazi;
    okuma_ = okuma;
    if (renk) {
        d_ = koyu_ ? TemaDegerleri::t11() : TemaDegerleri::t04();
        emit degisti();
    }
    if (yaziDegisti)
        emit kitapYazisiDegisti();
    if (okumaDegisti)
        emit okumaTemasiDegisti();
}

bool Tema::uygulamaKoyu() const
{
    const int kip = ayarlar_->temaKipi();
    return kip == 1 || (kip == 2 && sistemKoyu_);
}

// Ayar -1 iken okuma teması uygulamanınkini izler (açık → Aydınlık, koyu → Karanlık).
int Tema::etkinOkumaTemasi() const
{
    const int ayar = ayarlar_->okumaTemasi();
    return ayar >= 0 ? ayar : (uygulamaKoyu() ? 2 : 0);
}

SayfaRenkleri Tema::sayfaRenkleri(bool risale) const
{
    const OkuyucuPaleti p = okuyucuPaleti(risale);
    return {.yazi = p.govde, .murekkep = p.murekkep, .soluk = p.cokSoluk, .vurgu = p.vurgu, .yumusakVurgu = p.yumusakVurgu,
            .vurguCizgisi = p.vurguCizgisi, .cizgi = p.cizgi, .vurgulu = p.vurgulu, .anlamCizgisi = p.anlamCizgisi,
            .ikincil = p.soluk, .altyazi = p.soluk};
}

GovdeYazisi Tema::govdeYazisi() const
{
    return kitapYazisi_ == 1 ? GovdeYazisi::HerkulSouven : kitapYazisi_ == 0 ? GovdeYazisi::Literata : GovdeYazisi::Lora;
}

namespace {
QVariantList golgeListesi(const QList<GolgeKatmani>& katmanlar)
{
    QVariantList l;
    for (const GolgeKatmani& k : katmanlar)
        l.append(QVariantMap{{QStringLiteral("y"), k.y}, {QStringLiteral("bulanik"), k.bulanik},
                             {QStringLiteral("renk"), k.renk}});
    return l;
}
} // namespace

QVariantList Tema::kartGolgesi() const { return golgeListesi(d_.kartGolgesi); }

QVariantList Tema::kapaklar() const
{
    QVariantList l;
    for (const QColor& c : d_.kapaklar)
        l.append(c);
    return l;
}

namespace {
// CSS kaynak-üstü bileşimi (opak zemin üstünde yarı saydam renk).
QColor bilesim(const QColor& ust, const QColor& alt)
{
    const qreal a = ust.alphaF();
    return QColor::fromRgbF(ust.redF() * a + alt.redF() * (1 - a), ust.greenF() * a + alt.greenF() * (1 - a),
                            ust.blueF() * a + alt.blueF() * (1 - a));
}
} // namespace

QVariantMap Tema::ornekler() const
{
    const TemaDegerleri a = TemaDegerleri::t04(), k = TemaDegerleri::t11();
    return QVariantMap{{QStringLiteral("acik"), bilesim(a.kagit, a.zemin)},
                       {QStringLiteral("koyu"), k.zemin}};   // koyu panel (kagit) üstünde seçilebilir kalsın diye sayfa zemini
}

QString Tema::arayuzAilesi() const { return YaziTipleri::arayuzAilesi(); }
QString Tema::govdeAilesi() const { return YaziTipleri::govdeAilesi(govdeYazisi()); }
QString Tema::yaziAilesi(int kitapYazisi) { return YaziTipleri::govdeAilesi(GovdeYazisi(std::clamp(kitapYazisi, 0, 2))); }
bool Tema::govdeEksenli() const { return govdeYazisi() != GovdeYazisi::HerkulSouven; }
bool Tema::govdeOptikBoy() const { return govdeYazisi() == GovdeYazisi::Literata; }
QString Tema::arapcaAilesi() const { return YaziTipleri::arapcaAilesi(); }

} // namespace kelam
