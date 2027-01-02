#include "arayuz/Tema.h"

#include "arayuz/Ayarlar.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QJSEngine>

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace kelam {

namespace {

QColor rgba(int r, int g, int b, float a)
{
    QColor c(r, g, b);
    c.setAlphaF(a);
    return c;
}

QColor alfali(QColor c, float a)
{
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

void TemaDegerleri::lekeleriBoya(const OkuyucuPaleti& p)
{
    const std::pair<QColor, float> lekeler[] = {{p.yumusakVurgu, .55f}, {p.vurguCizgisi, .30f}, {p.yumusakVurgu, .80f}};
    for (qsizetype i = 0; i < std::min<qsizetype>(desen.size(), std::size(lekeler)); ++i)
        desen[i].renk = alfali(lekeler[i].first, lekeler[i].second);
}

TemaDegerleri TemaDegerleri::okuma(int tema)
{
    const OkuyucuPaleti p = OkuyucuPaleti::al(tema);
    TemaDegerleri t = p.koyu ? t11() : t04();
    if (tema <= OkuyucuPaleti::KARANLIK || tema >= OkuyucuPaleti::SAYI)
        return t;
    // Yeni temaların bütün çerçeve renkleri kendi paletinden; gölge, köşe, bulanıklık ve kapaklar kipininki.
    t.zemin = p.sayfa;
    t.lekeleriBoya(p);
    t.ust = alfali(p.sayfa, .72f);
    t.yuzey = alfali(p.yuzey, .72f);
    t.kagit = p.yuzey;
    t.yuzey2 = t.yumusakVurgu = p.yumusakVurgu;
    t.icYuzey = p.ic;
    t.murekkep = t.ustYazi = p.murekkep;
    t.kagitYazi = p.govde;
    t.soluk = t.kagitSoluk = t.yerTutucu = p.soluk;
    t.dahaSoluk = p.cokSoluk;
    t.enSoluk = p.silik;
    t.vurgu = p.vurgu;
    t.gucluVurgu = p.gucluVurgu;
    t.vurguCizgisi = p.vurguCizgisi;
    t.vurguYazi = p.vurguYazi;
    t.cizgi = p.cizgi;
    t.yumusakCizgi = p.yumusakCizgi;
    t.boya = alfali(p.vurgu, p.koyu ? .20f : .10f);
    t.isaret = rgba(255, 214, 102, p.koyu ? .18f : .65f);   // koyuda %28'de kırmızı yazı 3,35'e iniyordu
    t.hata = hex(p.koyu ? "#FF9C8F" : "#A31515");
    t.bagli = hex(p.koyu ? "#2E9E5B" : "#237A46");
    return t;
}

QString OkuyucuPaleti::ad(int tema)
{
    static const QStringList adlar{QStringLiteral("Aydınlık"), QStringLiteral("Sepya"), QStringLiteral("Karanlık"), QStringLiteral("Parşömen"),
                                   QStringLiteral("Adaçayı"), QStringLiteral("Kül"), QStringLiteral("Kestane"), QStringLiteral("Gece")};
    return adlar.value(tema, adlar.first());
}

OkuyucuPaleti OkuyucuPaleti::al(int okumaTemasi, bool risale)
{
    const int i = okumaTemasi < 0 || okumaTemasi >= SAYI ? 0 : okumaTemasi;
    // Sıra: Aydınlık, Sepya, Karanlık (herkul.org), Parşömen, Adaçayı, Kül, Kestane, Gece (tasarım 2027-01-01 §3.1).
    const auto h = [i](const std::array<const char*, SAYI>& temalar) { return hex(temalar[size_t(i)]); };
    OkuyucuPaleti p;
    p.koyu = koyuMu(i);
    p.sayfa = h({"#F7F8FB", "#EDE4D3", "#0E1119", "#ECE2CB", "#DDE6D6", "#E1E3E7", "#15100C", "#000000"});
    p.yuzey = h({"#FFFFFF", "#FBF5E9", "#171C28", "#F4E9D0", "#EBF1E5", "#ECEDF0", "#211A14", "#0A0A0B"});
    p.ic = h({"#F7F8FB", "#EDE4D3", "#202737", "#ECE2CB", "#DDE6D6", "#E1E3E7", "#2B221A", "#161618"});
    p.cizgi = h({"#DFE4F2", "#DED0B8", "#252C3C", "#D8C9A8", "#C8D5BE", "#CDD0D7", "#3A2E24", "#26262A"});
    p.yumusakCizgi = h({"#E6EAF5", "#E7DCC6", "#202737", "#E3D6B9", "#D5E0CC", "#D8DBE0", "#30261D", "#1D1D20"});
    p.murekkep = h({"#121C3A", "#2E2417", "#F2F5FC", "#2B2113", "#16241A", "#1A1D24", "#F6EDE0", "#DEDAD2"});
    p.govde = h({"#2A3450", "#443728", "#C4CBDB", "#3F3322", "#2A3A2E", "#30343D", "#D6C8B4", "#B8B3A9"});
    p.soluk = h({"#4A5470", "#6B5C46", "#98A3BC", "#64553D", "#4A5D4E", "#535863", "#AD9C85", "#97938A"});
    p.cokSoluk = h({"#7A85A3", "#8A7A62", "#7A85A3", "#6F5F45", "#55695A", "#5C616D", "#94846E", "#827E76"});
    p.silik = h({"#9EAFE0", "#A08F74", "#6C85D0", "#9C8A68", "#86A08B", "#8E95A5", "#8A7355", "#6F6B64"});
    p.vurgu = h({"#2D458E", "#8A5A2B", "#9EAFE0", "#7D4F1E", "#2F6045", "#35507F", "#D9AE74", "#A9B4CF"});
    p.gucluVurgu = h({"#243770", "#6E4620", "#CDD5EF", "#603B14", "#234A35", "#284066", "#EBCFA3", "#CBD3E6"});
    p.yumusakVurgu = h({"#E8ECF8", "#E7DCC6", "#202737", "#E6D8BA", "#D6E3D0", "#DADFE9", "#33281D", "#1B1E26"});
    p.vurguCizgisi = h({"#CDD5EF", "#DED0B8", "#2D458E", "#D2BF98", "#B7CDB3", "#BCC6D9", "#6B4D2B", "#3A4560"});
    p.vurgulu = h({"#B91C1C", "#A62018", "#F87171", "#9C1C14", "#A31D1D", "#A81C1C", "#F58A7C", "#EE7B7B"});
    p.anlamCizgisi = h({"#FBBF24", "#FBBF24", "#D97706", "#B45309", "#A85A08", "#A85A08", "#D08A2C", "#C77A1E"});
    p.vurguYazi = h({"#FFFFFF", "#FFFFFF", "#0E1119", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#15100C", "#000000"});   // normal ve Risale vurgusunda ≥ 5.1:1 (tst_tema)
    if (risale) {
        p.vurgu = h({"#AD5414", "#A04C10", "#E8A567", "#96440C", "#8F4512", "#96480F", "#EDA56B", "#D9A066"});
        p.gucluVurgu = h({"#8F4210", "#823C0A", "#F4C89B", "#783507", "#73360C", "#7A390A", "#F6C79C", "#EBC597"});
        p.yumusakVurgu = h({"#FAF0E5", "#F3E5CD", "#2B2117", "#F0DDBC", "#EEE3CF", "#EDE2D6", "#38261A", "#241B12"});
        p.vurguCizgisi = h({"#ECD8BF", "#E2CDAC", "#7A4A20", "#D9BE93", "#D6C3A0", "#D9C3A9", "#7E4A22", "#6A4320"});
    }
    // Dört adım kâğıtta gözle ayrılsın (tst_sayfa_cizimi solma_adimlari).
    p.solma = p.vurgu;
    p.solma.setAlphaF(0.36f);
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
                       {QStringLiteral("solma"), solma},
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
    cerceve_ = koyu_ ? OkuyucuPaleti::KARANLIK : OkuyucuPaleti::AYDINLIK;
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
    // Çerçevenin kimliği: yalnız açık/koyu kip yetmez, Karanlık → Kestane → Gece geçişinde de çerçeve değişir.
    const int cerceve = okumaCercevesi_ ? (okuma == OkuyucuPaleti::SEPYA ? OkuyucuPaleti::AYDINLIK : okuma)
                        : uygulamaKoyu() ? OkuyucuPaleti::KARANLIK
                                         : OkuyucuPaleti::AYDINLIK;
    const int yazi = ayarlar_->kitapYazisi();
    const bool renk = cerceve != cerceve_;
    const bool yaziDegisti = yazi != kitapYazisi_;
    const bool okumaDegisti = okuma != okuma_;
    cerceve_ = cerceve;
    koyu_ = OkuyucuPaleti::koyuMu(cerceve);
    kitapYazisi_ = yazi;
    okuma_ = okuma;
    if (renk) {
        d_ = TemaDegerleri::okuma(cerceve_);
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

QVariantList Tema::okumaTemalari() const
{
    QVariantList l;
    for (const int t : OkuyucuPaleti::SIRA) {
        const OkuyucuPaleti p = OkuyucuPaleti::al(t);
        l.append(QVariantMap{{QStringLiteral("tema"), t}, {QStringLiteral("ad"), OkuyucuPaleti::ad(t)},
                             {QStringLiteral("koyu"), p.koyu}, {QStringLiteral("zemin"), p.yuzey},
                             {QStringLiteral("yazi"), p.murekkep}, {QStringLiteral("cerceve"), p.vurguCizgisi}});
    }
    return l;
}

int Tema::komsuOkumaTemasi(int tema, int yon)
{
    const auto& sira = OkuyucuPaleti::SIRA;
    const auto yer = std::ranges::find(sira, tema);
    if (yer == sira.end())
        return tema;
    const int i = int(yer - sira.begin()) + (yon > 0 ? 1 : yon < 0 ? -1 : 0);
    return sira[size_t(std::clamp(i, 0, OkuyucuPaleti::SAYI - 1))];
}

QString Tema::arayuzAilesi() const { return YaziTipleri::arayuzAilesi(); }
QString Tema::govdeAilesi() const { return YaziTipleri::govdeAilesi(govdeYazisi()); }
QString Tema::yaziAilesi(int kitapYazisi) { return YaziTipleri::govdeAilesi(GovdeYazisi(std::clamp(kitapYazisi, 0, 2))); }
bool Tema::govdeEksenli() const { return govdeYazisi() != GovdeYazisi::HerkulSouven; }
bool Tema::govdeOptikBoy() const { return govdeYazisi() == GovdeYazisi::Literata; }
QString Tema::arapcaAilesi() const { return YaziTipleri::arapcaAilesi(); }

} // namespace kelam
