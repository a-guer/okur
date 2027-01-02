// Tema değerleri herkul.org paletiyle (tasarım tablosu) aynı mı, kontrastlar yeterli mi; arka plan CSS radial-gradient gibi mi çiziliyor;
// ayarlar sınırlanıyor ve kalıcı mı.

#include "arayuz/ArkaPlan.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/CizimDugumleri.h"
#include "arayuz/Tema.h"

#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <utility>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

QColor rgba(int r, int g, int b, float a)
{
    QColor c(r, g, b);
    c.setAlphaF(a);
    return c;
}

void renkEsit(const QColor& gercek, const QColor& beklenen, const char* ad)
{
    if (gercek.rgba() != beklenen.rgba() || std::abs(gercek.alphaF() - beklenen.alphaF()) > 1e-3)
        QFAIL(qPrintable(u"%1: %2 ≠ beklenen %3"_s.arg(QLatin1StringView(ad), gercek.name(QColor::HexArgb),
                                                       beklenen.name(QColor::HexArgb))));
}

// `ust`, `alt`ın üstünde `a` alfayla.
QColor karisim(const QColor& alt, const QColor& ust, qreal a)
{
    return QColor::fromRgbF(float(ust.redF() * a + alt.redF() * (1 - a)), float(ust.greenF() * a + alt.greenF() * (1 - a)),
                            float(ust.blueF() * a + alt.blueF() * (1 - a)));
}

// CSS modeli (Chrome): background-color, üstüne radial-gradient katmanları sondan başa kaynak-üstü.
// `circle at x% y%` → yarıçap farthest-corner; renk 0'da tam, `transparent durak%`'ta alfa 0 (öncül çarpımlı
// ara değer: renk sabit, alfa doğrusal).
QColor cssArkaPlan(const TemaDegerleri& t, const QSizeF& boyut, QPointF p)
{
    double r = t.zemin.redF(), g = t.zemin.greenF(), b = t.zemin.blueF();
    for (qsizetype i = t.desen.size() - 1; i >= 0; --i) {
        const RadyalLeke& l = t.desen.at(i);
        const QPointF m(l.merkez.x() * boyut.width(), l.merkez.y() * boyut.height());
        const double rx = std::max(m.x(), boyut.width() - m.x()), ry = std::max(m.y(), boyut.height() - m.y());
        const double yaricap = std::hypot(rx, ry);
        const double tt = std::hypot(p.x() - m.x(), p.y() - m.y()) / yaricap;
        const double a = tt >= l.durak ? 0 : l.renk.alphaF() * (1 - tt / l.durak);
        r = l.renk.redF() * a + r * (1 - a);
        g = l.renk.greenF() * a + g * (1 - a);
        b = l.renk.blueF() * a + b * (1 - a);
    }
    return QColor::fromRgbF(float(r), float(g), float(b));
}

void yakin(const QColor& gercek, const QColor& beklenen, int tolerans, const QString& yer)
{
    const int fark = std::max({std::abs(gercek.red() - beklenen.red()), std::abs(gercek.green() - beklenen.green()),
                               std::abs(gercek.blue() - beklenen.blue())});
    if (fark > tolerans)
        QFAIL(qPrintable(u"%1: %2 ≠ beklenen %3 (fark %4)"_s.arg(yer, gercek.name(), beklenen.name()).arg(fark)));
}

} // namespace

class TstTema : public QObject {
    Q_OBJECT

private slots:
    void palet_herkul_tablosu_data()
    {
        QTest::addColumn<bool>("koyu");
        QTest::newRow("acik") << false;
        QTest::newRow("koyu") << true;
    }

    // Sınamanın kendi tablosu (üretim kodundan bağımsız; plan P5, P6, P7).
    void palet_herkul_tablosu()
    {
        QFETCH(bool, koyu);
        const TemaDegerleri t = koyu ? TemaDegerleri::t11() : TemaDegerleri::t04();
        auto r = [&](int ar, int ag, int ab, int kr, int kg, int kb, float a = 1.0f) {
            return koyu ? rgba(kr, kg, kb, a) : rgba(ar, ag, ab, a);
        };
#define RENK(alan, beklenen) renkEsit(t.alan, beklenen, #alan); if (QTest::currentTestFailed()) return
        RENK(zemin, r(247, 248, 251, 11, 16, 32));
        RENK(kagit, r(255, 255, 255, 18, 28, 58));   // opak
        RENK(yuzey, r(255, 255, 255, 18, 28, 58, .72f));
        RENK(icYuzey, r(247, 248, 251, 15, 23, 48));
        RENK(yuzey2, r(232, 236, 248, 27, 42, 85));
        RENK(cizgi, r(223, 228, 242, 27, 42, 85));
        RENK(yumusakCizgi, r(230, 234, 245, 22, 32, 74));
        RENK(murekkep, r(18, 28, 58, 232, 236, 248));
        RENK(ustYazi, r(18, 28, 58, 232, 236, 248));
        RENK(kagitYazi, r(74, 84, 112, 205, 213, 239));
        RENK(soluk, r(90, 100, 128, 174, 187, 223));
        RENK(kagitSoluk, r(90, 100, 128, 174, 187, 223));
        RENK(dahaSoluk, r(122, 133, 163, 158, 175, 224));
        RENK(enSoluk, r(158, 175, 224, 108, 133, 208));
        RENK(vurgu, r(45, 69, 142, 108, 133, 208));
        RENK(gucluVurgu, r(36, 55, 112, 158, 175, 224));
        RENK(yumusakVurgu, r(232, 236, 248, 27, 42, 85));
        RENK(vurguCizgisi, r(205, 213, 239, 45, 69, 142));
        RENK(vurguYazi, r(255, 255, 255, 11, 16, 32));
        RENK(ust, r(247, 248, 251, 11, 16, 32, .72f));
        RENK(boya, r(45, 69, 142, 108, 133, 208, koyu ? .20f : .10f));
#undef RENK
        // P6: zemin geçişi (konum ve duraklar aynı, renkler palete çekilmiş)
        QCOMPARE(t.desen.size(), 3);
        const QPointF merkez[3] = {{0.12, 0.18}, {0.88, 0.26}, {0.50, 1.00}};
        const qreal durak[2][3] = {{.38, .42, .45}, {.40, .44, .46}};
        const QColor leke[2][3] = {{rgba(205, 213, 239, .55f), rgba(158, 175, 224, .30f), rgba(232, 236, 248, .80f)},
                                   {rgba(45, 69, 142, .30f), rgba(108, 133, 208, .16f), rgba(27, 42, 85, .50f)}};
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(t.desen.at(i).merkez, merkez[i]);
            QCOMPARE(t.desen.at(i).durak, durak[koyu][i]);
            renkEsit(t.desen.at(i).renk, leke[koyu][i], "desen.renk");
            if (QTest::currentTestFailed())
                return;
        }
        // P7: gölgeler
        const QColor g = koyu ? rgba(0, 0, 0, 1) : rgba(18, 28, 58, 1);
        auto al = [&](float acik, float k) { QColor c = g; c.setAlphaF(koyu ? k : acik); return c; };
        struct Beklenen { qreal y, bulanik; QColor renk; };
        const Beklenen kart[2] = {{2, 4, al(.04f, .30f)}, {6, 16, al(.06f, .35f)}};
        QCOMPARE(t.kartGolgesi.size(), 2);
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(t.kartGolgesi.at(i).y, kart[i].y);
            QCOMPARE(t.kartGolgesi.at(i).bulanik, kart[i].bulanik);
            renkEsit(t.kartGolgesi.at(i).renk, kart[i].renk, "kartGolgesi.renk");
            if (QTest::currentTestFailed())
                return;
        }
        QCOMPARE(t.golgeY, 6.0);
        QCOMPARE(t.golgeBulanik, 16.0);
        renkEsit(t.golgeRenk, t.kartGolgesi.at(1).renk, "golgeRenk");
        // Değişmeyen ölçüler
        QCOMPARE(t.kalin, 1.0);
        QCOMPARE(t.yaricap, 18.0);
        QCOMPARE(t.bulaniklik, 22.0);
        QCOMPARE(t.doygunluk, 1.5);
        QCOMPARE(t.metin, 20.0);
        QCOMPARE(t.satir, 1.8);
    }

    void kontrastlar_data() { palet_herkul_tablosu_data(); }

    // WCAG göreli parlaklık oranı; kâğıt, zeminin üstünde bileşik.
    void kontrastlar()
    {
        QFETCH(bool, koyu);
        const TemaDegerleri t = koyu ? TemaDegerleri::t11() : TemaDegerleri::t04();
        auto dogrusal = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        auto parlaklik = [&](const QColor& c) {
            return 0.2126 * dogrusal(c.redF()) + 0.7152 * dogrusal(c.greenF()) + 0.0722 * dogrusal(c.blueF());
        };
        auto k = [&](const QColor& a, const QColor& b) {
            const qreal la = parlaklik(a), lb = parlaklik(b);
            return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
        };
        auto bilesik = [](const QColor& ust, const QColor& alt) {
            const qreal a = ust.alphaF();
            return QColor::fromRgbF(ust.redF() * a + alt.redF() * (1 - a), ust.greenF() * a + alt.greenF() * (1 - a),
                                    ust.blueF() * a + alt.blueF() * (1 - a));
        };
        const QColor kagit = bilesik(t.kagit, t.zemin);
        QVERIFY2(k(t.kagitYazi, kagit) >= 7, qPrintable(QString::number(k(t.kagitYazi, kagit))));
        QVERIFY2(k(t.murekkep, kagit) >= 7, qPrintable(QString::number(k(t.murekkep, kagit))));
        QVERIFY2(k(t.murekkep, t.zemin) >= 7, qPrintable(QString::number(k(t.murekkep, t.zemin))));
        QVERIFY2(k(t.soluk, kagit) >= 4.5, qPrintable(QString::number(k(t.soluk, kagit))));
        QVERIFY2(k(t.soluk, t.zemin) >= 4.5, qPrintable(QString::number(k(t.soluk, t.zemin))));
        QVERIFY2(k(t.vurgu, kagit) >= 4.5, qPrintable(QString::number(k(t.vurgu, kagit))));
        QVERIFY2(k(t.vurguYazi, t.vurgu) >= 4.5, qPrintable(QString::number(k(t.vurguYazi, t.vurgu))));
        QVERIFY2(k(t.dahaSoluk, kagit) >= 3.6, qPrintable(QString::number(k(t.dahaSoluk, kagit))));   // onay kutusu kenarı, sayfa numarası
        QCOMPARE(t.kagit.alphaF(), 1.0);   // çerçeve kâğıdı opak
    }

    void okuyucu_paleti_data()
    {
        QTest::addColumn<int>("tema");
        QTest::newRow("aydinlik") << 0;
        QTest::newRow("sepya") << 1;
        QTest::newRow("karanlik") << 2;
        QTest::newRow("parsomen") << 3;
        QTest::newRow("adacayi") << 4;
        QTest::newRow("kul") << 5;
        QTest::newRow("kestane") << 6;
        QTest::newRow("gece") << 7;
    }

    // Araştırma raporu §1.3 tablosu ve tasarım 2027-01-01 §3.1 (üretim kodundan bağımsız elle kopya); sütun = okuma teması.
    void okuyucu_paleti()
    {
        QFETCH(int, tema);
        struct Satir { const char* ad; const char* renk[8]; };   // sıra: Ayarlar.okumaTemasi 0..7
        static const Satir tablo[] = {
            {"sayfa", {"#F7F8FB", "#EDE4D3", "#0E1119", "#ECE2CB", "#DDE6D6", "#E1E3E7", "#15100C", "#000000"}},
            {"yuzey", {"#FFFFFF", "#FBF5E9", "#171C28", "#F4E9D0", "#EBF1E5", "#ECEDF0", "#211A14", "#0A0A0B"}},
            {"ic", {"#F7F8FB", "#EDE4D3", "#202737", "#ECE2CB", "#DDE6D6", "#E1E3E7", "#2B221A", "#161618"}},
            {"cizgi", {"#DFE4F2", "#DED0B8", "#252C3C", "#D8C9A8", "#C8D5BE", "#CDD0D7", "#3A2E24", "#26262A"}},
            {"yumusakCizgi", {"#E6EAF5", "#E7DCC6", "#202737", "#E3D6B9", "#D5E0CC", "#D8DBE0", "#30261D", "#1D1D20"}},
            {"murekkep", {"#121C3A", "#2E2417", "#F2F5FC", "#2B2113", "#16241A", "#1A1D24", "#F6EDE0", "#DEDAD2"}},
            {"govde", {"#2A3450", "#443728", "#C4CBDB", "#3F3322", "#2A3A2E", "#30343D", "#D6C8B4", "#B8B3A9"}},
            {"soluk", {"#4A5470", "#6B5C46", "#98A3BC", "#64553D", "#4A5D4E", "#535863", "#AD9C85", "#97938A"}},
            {"cokSoluk", {"#7A85A3", "#8A7A62", "#7A85A3", "#6F5F45", "#55695A", "#5C616D", "#94846E", "#827E76"}},
            {"silik", {"#9EAFE0", "#A08F74", "#6C85D0", "#9C8A68", "#86A08B", "#8E95A5", "#8A7355", "#6F6B64"}},
            {"vurgu", {"#2D458E", "#8A5A2B", "#9EAFE0", "#7D4F1E", "#2F6045", "#35507F", "#D9AE74", "#A9B4CF"}},
            {"gucluVurgu", {"#243770", "#6E4620", "#CDD5EF", "#603B14", "#234A35", "#284066", "#EBCFA3", "#CBD3E6"}},
            {"yumusakVurgu", {"#E8ECF8", "#E7DCC6", "#202737", "#E6D8BA", "#D6E3D0", "#DADFE9", "#33281D", "#1B1E26"}},
            {"vurguCizgisi", {"#CDD5EF", "#DED0B8", "#2D458E", "#D2BF98", "#B7CDB3", "#BCC6D9", "#6B4D2B", "#3A4560"}},
            {"vurgulu", {"#B91C1C", "#A62018", "#F87171", "#9C1C14", "#A31D1D", "#A81C1C", "#F58A7C", "#EE7B7B"}},
            {"anlamCizgisi", {"#FBBF24", "#FBBF24", "#D97706", "#B45309", "#A85A08", "#A85A08", "#D08A2C", "#C77A1E"}},
            // Sitede yok, uygulama eki (tur 3, madde 4): kâğıt üstündeki birincil düğmenin (vurgu dolgulu) yazısı.
            {"vurguYazi", {"#FFFFFF", "#FFFFFF", "#0E1119", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#15100C", "#000000"}},
        };
        const QVariantMap p = OkuyucuPaleti::al(tema).sozluk();
        QCOMPARE(p.size(), 24);   // 16 renk + solma + vurguYazi + koyu + vurgu notu renkleri ve adları (vurguKenarlari, vurguZeminleri,
                                  // vurguAdlari, vurguKenarlariAcik, vurguKenarlariKoyu)
        QCOMPARE(p.value(u"vurguKenarlari"_s).toList().size(), 6);
        QCOMPARE(p.value(u"vurguZeminleri"_s).toList().size(), 6);
        for (const Satir& s : tablo)
            QCOMPARE(p.value(QLatin1StringView(s.ad)).value<QColor>(), QColor(QLatin1StringView(s.renk[tema])));
        QColor solma = p.value(u"solma"_s).value<QColor>();   // vurgunun yarı saydamı
        QVERIFY(solma.alphaF() > 0.2f && solma.alphaF() < 0.6f);
        solma.setAlpha(255);
        QCOMPARE(solma, p.value(u"vurgu"_s).value<QColor>());
        QCOMPARE(p.value(u"koyu"_s).toBool(), tema == 2 || tema >= 6);   // Karanlık, Kestane, Gece (dipnot penceresinin yükseltilmiş yüzeyi)
        // Risale sıcak tonu yalnız dört rolü değiştirir.
        static const Satir sicak[] = {
            {"vurgu", {"#AD5414", "#A04C10", "#E8A567", "#96440C", "#8F4512", "#96480F", "#EDA56B", "#D9A066"}},
            {"gucluVurgu", {"#8F4210", "#823C0A", "#F4C89B", "#783507", "#73360C", "#7A390A", "#F6C79C", "#EBC597"}},
            {"yumusakVurgu", {"#FAF0E5", "#F3E5CD", "#2B2117", "#F0DDBC", "#EEE3CF", "#EDE2D6", "#38261A", "#241B12"}},
            {"vurguCizgisi", {"#ECD8BF", "#E2CDAC", "#7A4A20", "#D9BE93", "#D6C3A0", "#D9C3A9", "#7E4A22", "#6A4320"}},
        };
        const QVariantMap r = OkuyucuPaleti::al(tema, true).sozluk();
        for (const Satir& s : sicak)
            QCOMPARE(r.value(QLatin1StringView(s.ad)).value<QColor>(), QColor(QLatin1StringView(s.renk[tema])));
        for (auto it = p.cbegin(); it != p.cend(); ++it) {
            const bool degisen = it.key() == u"vurgu"_s || it.key() == u"gucluVurgu"_s ||
                                 it.key() == u"yumusakVurgu"_s || it.key() == u"vurguCizgisi"_s
                                 || it.key() == u"solma"_s;   // vurgunun yarı saydamı
            if (!degisen)
                QCOMPARE(r.value(it.key()), it.value());
        }
    }

    void okuyucu_kontrastlari_data() { okuyucu_paleti_data(); }

    // Okuyucu paletinin gövde/zemin çiftleri, üç tema, normal ve Risale tonu.
    void okuyucu_kontrastlari()
    {
        QFETCH(int, tema);
        auto dogrusal = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        auto parlaklik = [&](const QColor& c) {
            return 0.2126 * dogrusal(c.redF()) + 0.7152 * dogrusal(c.greenF()) + 0.0722 * dogrusal(c.blueF());
        };
        auto k = [&](const QColor& a, const QColor& b) {
            const qreal la = parlaklik(a), lb = parlaklik(b);
            return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
        };
        for (const bool risale : {false, true}) {
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema, risale);
            const QString ad = u"tema %1 risale %2: "_s.arg(tema).arg(risale);
            auto en = [&](const QColor& a, const QColor& b, qreal alt, const char* ne) {
                const qreal v = k(a, b);
                QVERIFY2(v >= alt, qPrintable(ad + QLatin1StringView(ne) + u" %1 < %2"_s.arg(v).arg(alt)));
            };
            en(p.govde, p.yuzey, 7, "govde/yuzey");
            en(p.govde, p.sayfa, 7, "govde/sayfa");
            en(p.murekkep, p.yuzey, 7, "murekkep/yuzey");
            en(p.murekkep, p.sayfa, 7, "murekkep/sayfa");
            en(p.soluk, p.yuzey, 4.5, "soluk/yuzey");
            en(p.soluk, p.ic, 4.5, "soluk/ic");   // salt okunur düzenleme kutusu (Bağlantı, Ekle sürerken)
            en(p.vurgu, p.yuzey, 4.5, "vurgu/yuzey");
            en(p.vurguYazi, p.vurgu, 4.5, "vurguYazi/vurgu");   // kâğıt üstündeki birincil düğme (Bağlantı taslağı)
            en(p.cokSoluk, p.yuzey, 3.6, "cokSoluk/yuzey");   // sayfa numarası: sitede de kasıtlı soluk
            // %80 opaklıkta gövde (ikincil metin) de okunur kalır.
            QColor seyrek = p.govde;
            seyrek.setAlphaF(0.8f);
            const qreal a = seyrek.alphaF();
            const QColor bilesikGovde = QColor::fromRgbF(p.govde.redF() * a + p.yuzey.redF() * (1 - a),
                                                         p.govde.greenF() * a + p.yuzey.greenF() * (1 - a),
                                                         p.govde.blueF() * a + p.yuzey.blueF() * (1 - a));
            en(bilesikGovde, p.yuzey, 4.5, "govde%80/yuzey");
            // Dipnot hapı (küçük rakam): sitenin ölçülmüş sepya değerleri en düşük 4.32 verir (#8A5A2B / #E7DCC6).
            en(p.vurgu, p.yumusakVurgu, 4.3, "vurgu/yumusakVurgu");
            en(p.gucluVurgu, p.yumusakVurgu, 4.5, "gucluVurgu/yumusakVurgu");
            en(p.gucluVurgu, p.yuzey, 4.5, "gucluVurgu/yuzey");
            en(p.vurgulu, p.yuzey, 4.5, "vurgulu/yuzey");   // emphasis: eğik vurgu, Arapça
            en(p.vurgulu, p.sayfa, 4.5, "vurgulu/sayfa");
            if (tema < 3)
                continue;
            // Tasarım 2027-01-01 §3.2: yeni beş temanın sınırları sitenin üç temasındakinden sıkıdır.
            en(p.soluk, p.sayfa, 4.5, "soluk/sayfa");
            en(p.cokSoluk, p.yuzey, 4.5, "cokSoluk/yuzey");
            en(p.vurgu, p.yumusakVurgu, 4.5, "vurgu/yumusakVurgu");
            en(p.anlamCizgisi, p.yuzey, 3, "anlamCizgisi/yuzey");
            // Zeminin lekeleri (arkadan öne) tek tek ve üst üste en yoğun yerlerinde.
            const std::pair<QColor, qreal> lekeler[] = {{p.yumusakVurgu, .80}, {p.vurguCizgisi, .30}, {p.yumusakVurgu, .55}};
            for (int k = 0; k < 8; ++k) {
                QColor zemin = p.sayfa;
                for (int l = 0; l < 3; ++l)
                    if (k & (1 << l))
                        zemin = karisim(zemin, lekeler[l].first, lekeler[l].second);
                en(p.soluk, zemin, 4.5, "soluk/leke");
            }
        }
    }

    void okuma_temasi_ayari_ve_izleme()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar ayarlar(dosya);
            QCOMPARE(ayarlar.okumaTemasi(), -1);   // varsayılan: uygulama temasını izle
            Tema tema(&ayarlar);
            QSignalSpy okuma(&tema, &Tema::okumaTemasiDegisti);
            QSignalSpy renk(&tema, &Tema::degisti);
            ayarlar.temaKipiAyarla(0);
            QCOMPARE(tema.okumaTemasi(), 0);
            ayarlar.temaKipiAyarla(1);
            QCOMPARE(tema.okumaTemasi(), 2);   // izler: koyu → Karanlık
            QCOMPARE(okuma.size(), 1);
            ayarlar.temaKipiAyarla(0);
            QCOMPARE(tema.okumaTemasi(), 0);
            // Sepya yalnız okuma alanını etkiler: çerçeve renkleri (degisti) değişmez, aydınlık kalır.
            const int renkOnce = int(renk.size());
            const QColor zemin = tema.zemin();
            ayarlar.okumaTemasiAyarla(1);
            QCOMPARE(tema.okumaTemasi(), 1);
            QCOMPARE(renk.size(), renkOnce);
            QCOMPARE(tema.zemin(), zemin);
            QVERIFY(!tema.koyu());
            QCOMPARE(tema.okuyucu().value(u"yuzey"_s).value<QColor>(), QColor(u"#FBF5E9"_s));
            QCOMPARE(tema.okuyucuRisale().value(u"vurgu"_s).value<QColor>(), QColor(u"#A04C10"_s));
            // Açıkça seçilmiş okuma teması uygulama temasından bağımsızdır.
            ayarlar.temaKipiAyarla(1);
            QCOMPARE(tema.okumaTemasi(), 1);
            ayarlar.okumaTemasiAyarla(8);   // geçersiz: değişmez
            QCOMPARE(ayarlar.okumaTemasi(), 1);
            ayarlar.okumaTemasiAyarla(7);
            QCOMPARE(tema.okumaTemasi(), 7);
            ayarlar.okumaTemasiAyarla(2);
            ayarlar.okumaTemasiAyarla(-1);
            QCOMPARE(tema.okumaTemasi(), 2);   // izle → uygulama koyu
        }
        {
            Ayarlar a(dosya);
            QCOMPARE(a.okumaTemasi(), -1);
            a.okumaTemasiAyarla(1);
        }
        Ayarlar b(dosya);
        QCOMPARE(b.okumaTemasi(), 1);
        {
            QSettings s(dosya, QSettings::IniFormat);
            s.setValue(u"gorunum/okumaTemasi"_s, 9);
        }
        {
            Ayarlar c(dosya);
            QCOMPARE(c.okumaTemasi(), -1);
            c.okumaTemasiAyarla(7);
        }
        QCOMPARE(Ayarlar(dosya).okumaTemasi(), 7);
    }

    // Seçim ve kısayol sırası açıktan koyuya; uçta durur (Gece'den Aydınlık'a sıçramaz).
    void okuma_temalari_sirasi()
    {
        QTemporaryDir dizin;
        Ayarlar ayarlar(dizin.filePath(u"ayarlar.ini"_s));
        const QVariantList l = Tema(&ayarlar).okumaTemalari();
        QStringList adlar;
        QList<int> temalar;
        for (const QVariant& v : l) {
            const QVariantMap m = v.toMap();
            const int t = m.value(u"tema"_s).toInt();
            const OkuyucuPaleti p = OkuyucuPaleti::al(t);
            temalar << t;
            adlar << m.value(u"ad"_s).toString();
            QCOMPARE(m.value(u"koyu"_s).toBool(), p.koyu);
            QCOMPARE(m.value(u"zemin"_s).value<QColor>(), p.yuzey);
            QCOMPARE(m.value(u"yazi"_s).value<QColor>(), p.murekkep);
            QVERIFY(m.value(u"cerceve"_s).value<QColor>().isValid());
        }
        QCOMPARE(adlar, (QStringList{u"Aydınlık"_s, u"Sepya"_s, u"Adaçayı"_s, u"Kül"_s, u"Parşömen"_s, u"Karanlık"_s, u"Kestane"_s, u"Gece"_s}));
        QCOMPARE(temalar, (QList<int>{0, 1, 4, 5, 3, 2, 6, 7}));
        for (int i = 0; i < temalar.size(); ++i) {
            QCOMPARE(Tema::komsuOkumaTemasi(temalar[i], 1), temalar[std::min(i + 1, 7)]);
            QCOMPARE(Tema::komsuOkumaTemasi(temalar[i], -1), temalar[std::max(i - 1, 0)]);
        }
    }

    void okuma_cercevesi_turetilir_data()
    {
        QTest::addColumn<int>("tema");
        for (int t = 3; t < OkuyucuPaleti::SAYI; ++t)
            QTest::addRow("%d", t) << t;
    }
    // Yeni temaların çerçevesi kendi paletinden (tasarım 2027-01-01 §3.3): yanlarında lacivert cam ya da mavi düğme kalmaz.
    void okuma_cercevesi_turetilir()
    {
        QFETCH(int, tema);
        const TemaDegerleri t = TemaDegerleri::okuma(tema);
        const OkuyucuPaleti p = OkuyucuPaleti::al(tema);
        const auto alfali = [](QColor c, float a) { c.setAlphaF(a); return c; };
        const std::tuple<const char*, QColor, QColor> esleme[] = {
            {"zemin", t.zemin, p.sayfa}, {"ust", t.ust, alfali(p.sayfa, .72f)}, {"yuzey", t.yuzey, alfali(p.yuzey, .72f)},
            {"kagit", t.kagit, p.yuzey}, {"yuzey2", t.yuzey2, p.yumusakVurgu}, {"yumusakVurgu", t.yumusakVurgu, p.yumusakVurgu},
            {"icYuzey", t.icYuzey, p.ic}, {"murekkep", t.murekkep, p.murekkep}, {"ustYazi", t.ustYazi, p.murekkep},
            {"kagitYazi", t.kagitYazi, p.govde}, {"soluk", t.soluk, p.soluk}, {"kagitSoluk", t.kagitSoluk, p.soluk},
            {"yerTutucu", t.yerTutucu, p.soluk}, {"dahaSoluk", t.dahaSoluk, p.cokSoluk}, {"enSoluk", t.enSoluk, p.silik},
            {"vurgu", t.vurgu, p.vurgu}, {"gucluVurgu", t.gucluVurgu, p.gucluVurgu}, {"vurguCizgisi", t.vurguCizgisi, p.vurguCizgisi},
            {"vurguYazi", t.vurguYazi, p.vurguYazi}, {"cizgi", t.cizgi, p.cizgi}, {"yumusakCizgi", t.yumusakCizgi, p.yumusakCizgi},
            {"boya", t.boya, alfali(p.vurgu, p.koyu ? .20f : .10f)}, {"isaret", t.isaret, rgba(255, 214, 102, p.koyu ? .18f : .65f)},
            {"hata", t.hata, QColor(p.koyu ? u"#FF9C8F"_s : u"#A31515"_s)}, {"bagli", t.bagli, QColor(p.koyu ? u"#2E9E5B"_s : u"#237A46"_s)}};
        for (const auto& [ad, gercek, beklenen] : esleme) {
            renkEsit(gercek, beklenen, ad);
            if (QTest::currentTestFailed())
                return;
        }
        const TemaDegerleri taban = p.koyu ? TemaDegerleri::t11() : TemaDegerleri::t04();
        QCOMPARE(t.kapaklar, taban.kapaklar);
        QCOMPARE(t.kapakYazi, taban.kapakYazi);
        QCOMPARE(t.yaricap, taban.yaricap);
        QCOMPARE(t.golgeRenk, taban.golgeRenk);

        // İçindekiler ve Notlar okumadan açılınca zemin doğrudan çerçevenin deseninden çizilir: okuma ekranınınkiyle aynı.
        const TemaDegerleri dogrudan = ArkaPlan::zeminDegerleri(t, -1), okumada = ArkaPlan::zeminDegerleri(t, tema);
        QCOMPARE(dogrudan.zemin, okumada.zemin);
        QCOMPARE(dogrudan.desen.size(), 3);
        for (int i = 0; i < 3; ++i)
            QCOMPARE(dogrudan.desen.at(i).renk, okumada.desen.at(i).renk);

        QList<QColor> hepsi{t.zemin, t.yuzey, t.yuzey2, t.murekkep, t.soluk, t.vurgu, t.vurguYazi, t.cizgi, t.icYuzey, t.yumusakCizgi,
                            t.dahaSoluk, t.enSoluk, t.gucluVurgu, t.yumusakVurgu, t.vurguCizgisi, t.boya, t.isaret, t.ust, t.ustYazi,
                            t.kagit, t.kagitYazi, t.kagitSoluk, t.hata, t.yerTutucu, t.bagli};
        for (const RadyalLeke& l : t.desen)
            hepsi << l.renk;
        for (const QColor& c : std::as_const(hepsi))
            for (const QString& lacivert : {u"#121C3A"_s, u"#2D458E"_s, u"#6C85D0"_s, u"#1B2A55"_s, u"#0B1020"_s})
                QVERIFY2(QColor(c.rgb()) != QColor(lacivert), qPrintable(c.name()));

        const auto en = [&](const QColor& a, const QColor& b, qreal alt, const QString& ne) {
            const double v = cizim::karsitlik(a, b);
            QVERIFY2(v >= alt, qPrintable(u"tema %1 %2: %3 < %4"_s.arg(tema).arg(ne).arg(v).arg(alt)));
        };
        // Cam panel (%72 kâğıt) üç lekeli zeminin her yerinde okunur; hata ve bağlı noktası kâğıtta ve zeminde de.
        const QSize boyut(1440, 900);
        const QImage zemin = ArkaPlan::goruntu(boyut, QRectF(QPointF(), boyut), dogrudan);
        for (int y = 0; y < boyut.height(); y += 20)
            for (int x = 0; x < boyut.width(); x += 20) {
                const QColor z = zemin.pixelColor(x, y), cam = karisim(z, t.yuzey, t.yuzey.alphaF());
                for (const auto& [ad, renk] : {std::pair{u"hata/cam"_s, t.hata}, {u"yerTutucu/cam"_s, t.yerTutucu},
                                               {u"soluk/cam"_s, t.soluk}, {u"vurgu/cam"_s, t.vurgu}})
                    en(renk, cam, 4.5, ad);
                en(t.hata, z, 4.5, u"hata/zemin"_s);
                en(t.bagli, z, 3, u"bağlı/zemin"_s);
                en(t.bagli, cam, 3, u"bağlı/cam"_s);
                if (QTest::currentTestFailed())
                    return;
            }
        en(t.hata, t.kagit, 4.5, u"hata/kâğıt"_s);
        en(t.bagli, t.kagit, 3, u"bağlı/kâğıt"_s);
        // Arama vurgusunun üstündeki kitap yazısı.
        const QColor isaretli = karisim(p.yuzey, t.isaret, t.isaret.alphaF());
        en(p.govde, isaretli, 4.5, u"gövde/işaret"_s);
        en(p.vurgulu, isaretli, 4.5, u"kırmızı/işaret"_s);
        en(p.vurgu, isaretli, 4.5, u"bağlantı/işaret"_s);
        en(OkuyucuPaleti::al(tema, true).vurgu, isaretli, 4.5, u"Risale bağlantısı/işaret"_s);
    }

    // Karanlık, Kestane, Gece: üçü de koyu kipte ama çerçeveleri ayrıdır; Aydınlık ile Sepya'nınki ortaktır.
    void koyu_temalar_arasi_cerceve()
    {
        QTemporaryDir dizin;
        Ayarlar ayarlar(dizin.filePath(u"ayarlar.ini"_s));
        ayarlar.temaKipiAyarla(0);
        ayarlar.okumaTemasiAyarla(0);
        Tema tema(&ayarlar);
        tema.okumaCercevesiAyarla(true);
        QSignalSpy degisti(&tema, &Tema::degisti);
        ayarlar.okumaTemasiAyarla(1);
        QCOMPARE(degisti.size(), 0);
        QCOMPARE(tema.zemin(), TemaDegerleri::t04().zemin);
        ayarlar.okumaTemasiAyarla(2);
        QCOMPARE(tema.zemin(), TemaDegerleri::t11().zemin);
        QCOMPARE(degisti.size(), 1);
        for (const int t : {6, 7, 2}) {
            const QColor once = tema.zemin();
            degisti.clear();
            ayarlar.okumaTemasiAyarla(t);
            QCOMPARE(degisti.size(), 1);
            QVERIFY(tema.koyu());
            QVERIFY(tema.okumaKoyu());
            QVERIFY(tema.zemin() != once);
        }
        // Okumadan çıkınca uygulamanın çerçevesi; okuma teması dışarıda çerçeveyi değiştirmez.
        tema.okumaCercevesiAyarla(false);
        QCOMPARE(tema.zemin(), TemaDegerleri::t04().zemin);
        degisti.clear();
        ayarlar.okumaTemasiAyarla(7);
        QCOMPARE(degisti.size(), 0);
        QVERIFY(!tema.koyu());
    }

    // Uygulama teması kartı okuma temasını da izlemeye döndürür: iki ayar tek `degisti` ile. Okuma teması seçimi ise
    // uygulamanınkini yazmaz (karar O12); daha önce birlikte yazılmış çift aynen okunur.
    void tema_secimleri()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            // Yayın anında ikisi de yenidir (ara değer görülmez).
            QList<std::pair<int, int>> gorulen;
            connect(&a, &Ayarlar::degisti, this, [&] { gorulen << std::pair{a.okumaTemasi(), a.temaKipi()}; });
            a.okumaTemasiAyarla(1);
            a.temaKipiSec(1);
            a.temaKipiSec(2);
            a.okumaTemasiAyarla(2);
            QCOMPARE(gorulen, (QList<std::pair<int, int>>{{1, 2}, {-1, 1}, {-1, 2}, {2, 2}}));
            a.temaKipiSec(2);
            QCOMPARE(a.okumaTemasi(), -1);
            QCOMPARE(degisti.size(), 5);
            // Aynı seçim ve geçersiz değer: yazım ve sinyal yok.
            a.temaKipiSec(2);
            a.temaKipiSec(3);
            a.temaKipiSec(-1);
            QCOMPARE(degisti.size(), 5);
        }
        for (const auto& [okuma, kip] : {std::pair{1, 0}, std::pair{2, 1}, std::pair{0, 0}, std::pair{-1, 1}}) {
            QSettings s(dosya, QSettings::IniFormat);
            s.setValue(u"gorunum/okumaTemasi"_s, okuma);
            s.setValue(u"gorunum/temaKipi"_s, kip);
            s.sync();
            const Ayarlar b(dosya);
            QCOMPARE(b.okumaTemasi(), okuma);
            QCOMPARE(b.temaKipi(), kip);
        }
    }

    // Karar O11: okuma ekranında çerçeve etkin okuma temasının kipindedir; üst çubuk (cam) ve alt satır yazıları gerçek
    // zeminde (ArkaPlan, lekeleriyle) okunur.
    void okuma_cercevesi_data()
    {
        QTest::addColumn<int>("kip");
        QTest::addColumn<int>("okuma");
        for (const int kip : {0, 1})
            for (const int okuma : {-1, 0, 1, 2, 3, 4, 5, 6, 7})
                QTest::addRow("uygulama %d okuma %d", kip, okuma) << kip << okuma;
    }
    void okuma_cercevesi()
    {
        QFETCH(int, kip);
        QFETCH(int, okuma);
        QTemporaryDir dizin;
        Ayarlar ayarlar(dizin.filePath(u"ayarlar.ini"_s));
        ayarlar.temaKipiAyarla(kip);
        ayarlar.okumaTemasiAyarla(okuma);
        Tema tema(&ayarlar);
        QCOMPARE(tema.koyu(), kip == 1);
        const int etkin = tema.okumaTemasi();
        QCOMPARE(etkin, okuma >= 0 ? okuma : kip == 1 ? 2 : 0);
        QSignalSpy renk(&tema, &Tema::degisti);
        tema.okumaCercevesiAyarla(true);
        QCOMPARE(tema.koyu(), etkin == 2 || etkin >= 6);
        QCOMPARE(renk.size(), etkin >= 3 || (etkin == 2) != (kip == 1) ? 1 : 0);
        QCOMPARE(tema.okumaTemasi(), etkin);   // okuma teması çerçeveden etkilenmez

        auto dogrusal = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        auto parlaklik = [&](const QColor& c) {
            return 0.2126 * dogrusal(c.redF()) + 0.7152 * dogrusal(c.greenF()) + 0.0722 * dogrusal(c.blueF());
        };
        auto k = [&](const QColor& a, const QColor& b) {
            const qreal la = parlaklik(a), lb = parlaklik(b);
            return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
        };
        const QSize boyut(1440, 900);
        const QImage zemin = ArkaPlan::goruntu(boyut, QRectF(QPointF(), boyut), ArkaPlan::zeminDegerleri(tema.degerler(), etkin));
        qreal alt = 100, ust = 100;
        for (int x = 0; x < boyut.width(); x += 8) {
            for (int y = 856; y < 896; y += 8)
                for (const QColor& yazi : {tema.murekkep(), OkuyucuPaleti::al(etkin).soluk})
                    alt = std::min(alt, k(yazi, zemin.pixelColor(x, y)));
            for (int y = 0; y < 60; y += 8) {
                const QColor z = zemin.pixelColor(x, y), c = tema.ust();
                const float a = c.alphaF();
                const QColor cam = QColor::fromRgbF(c.redF() * a + z.redF() * (1 - a), c.greenF() * a + z.greenF() * (1 - a),
                                                    c.blueF() * a + z.blueF() * (1 - a));
                for (const QColor& yazi : {tema.ustYazi(), tema.soluk()})
                    ust = std::min(ust, k(yazi, cam));
            }
        }
        QVERIFY2(ust >= 4.5, qPrintable(u"üst çubuk %1"_s.arg(ust)));
        QVERIFY2(alt >= 4.5, qPrintable(u"alt satır %1"_s.arg(alt)));

        // Okumadan çıkınca uygulamanın çerçevesi.
        tema.okumaCercevesiAyarla(false);
        QCOMPARE(tema.koyu(), kip == 1);
    }

    void kip_degisince_renk_degisir()
    {
        QTemporaryDir dizin;
        Ayarlar ayarlar(dizin.filePath(u"ayarlar.ini"_s));
        Tema tema(&ayarlar);
        QSignalSpy degisti(&tema, &Tema::degisti);

        ayarlar.temaKipiAyarla(1);
        QVERIFY(tema.koyu());
        QCOMPARE(tema.zemin(), QColor(u"#0B1020"_s));
        QCOMPARE(degisti.size(), 1);

        ayarlar.temaKipiAyarla(2);
        tema.sistemKoyuAyarla(false);
        QVERIFY(!tema.koyu());
        QCOMPARE(tema.zemin(), QColor(247, 248, 251));
        tema.sistemKoyuAyarla(true);
        QCOMPARE(tema.zemin(), QColor(u"#0B1020"_s));

        ayarlar.temaKipiAyarla(0);   // açık: sistem koyu olsa da açık
        QCOMPARE(tema.zemin(), QColor(247, 248, 251));
        const int once = int(degisti.size());
        tema.sistemKoyuAyarla(false);   // açık kipte sistem değişikliği temayı değiştirmez
        QCOMPARE(degisti.size(), once);

        // sayfa renkleri dizgiciye okuyucu paletinden gider (kâğıdın üstündeki her şey); Risale'de sıcak vurgu
        for (const int okuma : {0, 1, 2, 3, 4, 5, 6, 7}) {
            ayarlar.okumaTemasiAyarla(okuma);
            for (const bool risale : {false, true}) {
                const OkuyucuPaleti p = OkuyucuPaleti::al(okuma, risale);
                const SayfaRenkleri sr = tema.sayfaRenkleri(risale);
                QCOMPARE(sr.yazi, p.govde);
                QCOMPARE(sr.murekkep, p.murekkep);
                QCOMPARE(sr.soluk, p.cokSoluk);
                QCOMPARE(sr.vurgu, p.vurgu);
                QCOMPARE(sr.yumusakVurgu, p.yumusakVurgu);
                QCOMPARE(sr.vurguCizgisi, p.vurguCizgisi);
                QCOMPARE(sr.cizgi, p.cizgi);
                QCOMPARE(sr.vurgulu, p.vurgulu);
                QCOMPARE(sr.anlamCizgisi, p.anlamCizgisi);
                // Görev 14: PDF denetim satırı küçük yazıdır; kâğıtta ≥ 4.5 kontrastlı soluk (cokSoluk değil).
                QCOMPARE(sr.ikincil, p.soluk);
                // Ruling B34: altyazı (0,85 em, normal metin) bağlantı panelinin önizlemesiyle aynı rol (palet soluk);
                // kâğıtta, sayfa zemininde ve üstüne gelme zemininde (%55 yumuşak vurgu) ≥ 4.5:1.
                QCOMPARE(sr.altyazi, p.soluk);
                QCOMPARE(sr.altyazi, p.sozluk().value(u"soluk"_s).value<QColor>());   // panel: Tema.okuyucu.soluk
                const auto karsitlik = [](const QColor& a, const QColor& b) {
                    const auto d = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
                    const auto l = [&](const QColor& c) {
                        return 0.2126 * d(c.redF()) + 0.7152 * d(c.greenF()) + 0.0722 * d(c.blueF());
                    };
                    return (std::max(l(a), l(b)) + 0.05) / (std::min(l(a), l(b)) + 0.05);
                };
                const auto karisim = [](const QColor& alt, const QColor& ust, qreal t) {
                    return QColor::fromRgbF(alt.redF() + (ust.redF() - alt.redF()) * t,
                                            alt.greenF() + (ust.greenF() - alt.greenF()) * t,
                                            alt.blueF() + (ust.blueF() - alt.blueF()) * t);
                };
                for (const auto& [zemin, ne] : {std::pair{p.yuzey, "yuzey"}, std::pair{p.sayfa, "sayfa"},
                                                std::pair{karisim(p.yuzey, p.yumusakVurgu, 0.55), "ustuneGelme"}}) {
                    const qreal v = karsitlik(sr.altyazi, zemin);
                    QVERIFY2(v >= 4.5, qPrintable(u"okuma %1 risale %2 altyazı/%3 %4"_s.arg(okuma).arg(risale)
                                                      .arg(QLatin1StringView(ne)).arg(v)));
                }
            }
        }
        ayarlar.okumaTemasiAyarla(-1);

        // kitap yazısı ailesi: yalnız kitapYazisiDegisti yayılır; renkler (degisti) değişmez, ArkaPlan yeniden
        // çizilmez, cam kopyaları yeniden alınmaz.
        QSignalSpy yaziDegisti(&tema, &Tema::kitapYazisiDegisti);
        const int renkOnce = int(degisti.size());
        ayarlar.kitapYazisiAyarla(1);
        QCOMPARE(yaziDegisti.size(), 1);
        QCOMPARE(degisti.size(), renkOnce);
        QCOMPARE(tema.govdeAilesi(), YaziTipleri::govdeAilesi(GovdeYazisi::HerkulSouven));
        ayarlar.kitapYazisiAyarla(0);
        QCOMPARE(tema.govdeAilesi(), u"Literata"_s);
        QCOMPARE(tema.govdeYazisi(), GovdeYazisi::Literata);
        QCOMPARE(tema.arayuzAilesi(), u"Plus Jakarta Sans"_s);
        ayarlar.kitapYazisiAyarla(2);
        QCOMPARE(tema.govdeAilesi(), u"Lora"_s);
        QCOMPARE(tema.govdeYazisi(), GovdeYazisi::Lora);
        QCOMPARE(yaziDegisti.size(), 3);

        // Değişken eksenler: Lora yalnız wght, Literata wght + opsz, Souven ikisi de değil.
        ayarlar.kitapYazisiAyarla(2);
        QVERIFY(tema.govdeEksenli());
        QVERIFY(!tema.govdeOptikBoy());
        ayarlar.kitapYazisiAyarla(0);
        QVERIFY(tema.govdeEksenli());
        QVERIFY(tema.govdeOptikBoy());
        ayarlar.kitapYazisiAyarla(1);
        QVERIFY(!tema.govdeEksenli());
        QVERIFY(!tema.govdeOptikBoy());
    }

    void arka_plan_css_gibi_data()
    {
        QTest::addColumn<bool>("koyu");
        QTest::newRow("t04") << false;
        QTest::newRow("t11") << true;
    }

    void arka_plan_css_gibi()
    {
        QFETCH(bool, koyu);
        const TemaDegerleri t = koyu ? TemaDegerleri::t11() : TemaDegerleri::t04();
        const QSize boyut(1440, 900);
        const QImage resim = ArkaPlan::goruntu(boyut, QRectF(QPointF(), boyut), t);
        QCOMPARE(resim.size(), boyut);
        if (!koyu) {
            // (173,162) leke 1'in merkezi: zemin üstüne ilk lekenin rengi kaynak-üstü
            const QColor leke = t.desen.at(0).renk;
            const qreal a = leke.alphaF();
            const QColor beklenen = QColor::fromRgbF(float(a * leke.redF() + (1 - a) * t.zemin.redF()),
                                                     float(a * leke.greenF() + (1 - a) * t.zemin.greenF()),
                                                     float(a * leke.blueF() + (1 - a) * t.zemin.blueF()));
            yakin(resim.pixelColor(173, 162), beklenen, 3, u"(173,162)"_s);
        }
        // Izgara: her noktada CSS modeliyle ±3
        for (int y = 0; y < boyut.height(); y += 45)
            for (int x = 0; x < boyut.width(); x += 60) {
                yakin(resim.pixelColor(x, y), cssArkaPlan(t, boyut, QPointF(x + 0.5, y + 0.5)), 3,
                      u"(%1,%2)"_s.arg(x).arg(y));
                if (QTest::currentTestFailed())
                    return;
            }
        yakin(resim.pixelColor(720, 0), cssArkaPlan(t, boyut, QPointF(720.5, 0.5)), 3, u"(720,0)"_s);
        yakin(resim.pixelColor(1439, 899), cssArkaPlan(t, boyut, QPointF(1439.5, 899.5)), 3, u"(1439,899)"_s);

        // Taşma: daha büyük alan, aynı başvuru kutusu → kutu içi aynı, dışı devam eder (kesik yok)
        const QImage tasan = ArkaPlan::goruntu(boyut + QSize(160, 160), QRectF(QPointF(80, 80), boyut), t);
        yakin(tasan.pixelColor(80 + 173, 80 + 162), cssArkaPlan(t, boyut, QPointF(173.5, 162.5)), 2, u"taşma içi"_s);
        yakin(tasan.pixelColor(80 + 720, 40), cssArkaPlan(t, boyut, QPointF(720.5, -39.5)), 3, u"taşma dışı"_s);
    }

    // Okuma ekranında zemin okuyucu paletinden: sayfa rengi ve üç lekesi (yumuşak vurgu .55, vurgu çizgisi .30, yumuşak
    // vurgu .80); lekelerin yeri ve durağı çerçeveninki.
    void arka_plan_okuma_temasi()
    {
        ArkaPlan oge;
        QCOMPARE(oge.okumaTemasi(), -1);
        QSignalSpy degisti(&oge, &ArkaPlan::okumaTemasiDegisti);
        oge.okumaTemasiAyarla(1);
        oge.okumaTemasiAyarla(1);
        QCOMPARE(degisti.size(), 1);
        for (const int okuma : {0, 1, 2, 3, 4, 5, 6, 7}) {
            const TemaDegerleri cerceve = TemaDegerleri::okuma(okuma);
            const TemaDegerleri z = ArkaPlan::zeminDegerleri(cerceve, okuma);
            const OkuyucuPaleti p = OkuyucuPaleti::al(okuma);
            QCOMPARE(z.zemin, p.sayfa);
            QCOMPARE(z.desen.size(), 3);
            const std::pair<QColor, float> beklenen[3] = {{p.yumusakVurgu, .55f}, {p.vurguCizgisi, .30f}, {p.yumusakVurgu, .80f}};
            for (int i = 0; i < 3; ++i) {
                QColor c = beklenen[i].first;
                c.setAlphaF(beklenen[i].second);
                renkEsit(z.desen.at(i).renk, c, "okuma lekesi");
                if (QTest::currentTestFailed())
                    return;
                QCOMPARE(z.desen.at(i).merkez, cerceve.desen.at(i).merkez);
                QCOMPARE(z.desen.at(i).durak, cerceve.desen.at(i).durak);
            }
        }
        const TemaDegerleri cerceve = TemaDegerleri::t04();
        QCOMPARE(ArkaPlan::zeminDegerleri(cerceve, -1).zemin, cerceve.zemin);
        QCOMPARE(ArkaPlan::zeminDegerleri(cerceve, -1).desen.at(0).renk, cerceve.desen.at(0).renk);
    }

    void sayfa_genisligi_siniri_ve_kaliciligi()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QCOMPARE(a.metinGenisligi(), 0);   // Otomatik
            QCOMPARE(a.sayfaGenisligi(), 1);
            QCOMPARE(a.metinOlcusu(), 660);
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.sayfaGenisligiAyarla(0);
            QCOMPARE(a.metinOlcusu(), 560);
            a.sayfaGenisligiAyarla(3);   // geçersiz: değişmez
            a.sayfaGenisligiAyarla(-1);
            QCOMPARE(a.sayfaGenisligi(), 0);
            a.sayfaGenisligiAyarla(2);
            QCOMPARE(a.metinOlcusu(), 780);
            QCOMPARE(degisti.size(), 2);
        }
        {
            Ayarlar b(dosya);
            QCOMPARE(b.sayfaGenisligi(), 2);
        }
        for (const QVariant& bozuk : {QVariant(3), QVariant(-1), QVariant(u"geniş"_s)}) {
            {
                QSettings s(dosya, QSettings::IniFormat);
                s.remove(u"gorunum/metinGenisligi"_s);   // eski sürümün dosyası (yeni anahtar varken: tst_okuma_olculeri)
                s.setValue(u"gorunum/sayfaGenisligi"_s, bozuk);
            }
            Ayarlar c(dosya);
            QCOMPARE(c.sayfaGenisligi(), 1);
        }
    }

    // Chrome degradeleri titreştirir (dither); 8 bitlik düz yuvarlama koyu temada halka halka kuşak yapar (ölçüldü).
    // Titreşimli çizimde 16×16 bloğun ortalaması CSS değerine LSB'nin çok altında yaklaşır; düz yuvarlamada blok
    // ortalamasının hatası tekdüze ±0.5 dağılır (ortalama mutlak ≈ 0.25).
    void arka_plan_kusaksiz_data() { arka_plan_css_gibi_data(); }
    void arka_plan_kusaksiz()
    {
        QFETCH(bool, koyu);
        const TemaDegerleri t = koyu ? TemaDegerleri::t11() : TemaDegerleri::t04();
        const QSize boyut(1440, 900);
        const QImage resim = ArkaPlan::goruntu(boyut, QRectF(QPointF(), boyut), t);
        double toplamHata = 0;
        int blok = 0;
        for (int by = 0; by + 16 <= boyut.height(); by += 64)
            for (int bx = 0; bx + 16 <= boyut.width(); bx += 64) {
                double gercek[3] = {0, 0, 0}, beklenen[3] = {0, 0, 0};
                for (int y = by; y < by + 16; ++y)
                    for (int x = bx; x < bx + 16; ++x) {
                        const QRgb p = resim.pixel(x, y);
                        const QColor c = cssArkaPlan(t, boyut, QPointF(x + 0.5, y + 0.5));
                        gercek[0] += qRed(p); gercek[1] += qGreen(p); gercek[2] += qBlue(p);
                        beklenen[0] += c.redF() * 255; beklenen[1] += c.greenF() * 255; beklenen[2] += c.blueF() * 255;
                    }
                for (int k = 0; k < 3; ++k)
                    toplamHata += std::abs(gercek[k] - beklenen[k]) / 256;
                ++blok;
            }
        const double ortalama = toplamHata / (3 * blok);
        QVERIFY2(ortalama < 0.12, qPrintable(u"blok ortalaması hatası %1 LSB"_s.arg(ortalama)));
    }

    void ayarlar_sinirlari_ve_kaliciligi()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QCOMPARE(a.temaKipi(), 2);
            QCOMPARE(a.kitapYazisi(), 2);   // Lora
            QCOMPARE(a.punto(), 19);
            QCOMPARE(a.satir(), 1.85);
            QVERIFY(a.ikiYana());
            QVERIFY(!a.ciftSayfa());

            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.puntoAyarla(40);
            QCOMPARE(a.punto(), 27);
            a.puntoAyarla(10);
            QCOMPARE(a.punto(), 15);
            a.satirAyarla(1.83);
            QCOMPARE(a.satir(), 1.85);
            a.satirAyarla(9);
            QCOMPARE(a.satir(), 2.2);
            a.satirAyarla(1.0);
            QCOMPARE(a.satir(), 1.2);
            a.satirAyarla(1.63);
            QCOMPARE(a.satir(), 1.65);
            a.temaKipiAyarla(7);
            QCOMPARE(a.temaKipi(), 2);   // geçersiz: değişmez
            a.temaKipiAyarla(1);
            a.kitapYazisiAyarla(1);
            a.ikiYanaAyarla(false);
            a.ciftSayfaAyarla(true);
            a.puntoAyarla(24);
            const int sayi = int(degisti.size());
            a.puntoAyarla(24);   // aynı değer: sinyal yok
            QCOMPARE(degisti.size(), sayi);
        }
        Ayarlar b(dosya);
        QCOMPARE(b.temaKipi(), 1);
        QCOMPARE(b.kitapYazisi(), 1);
        QCOMPARE(b.punto(), 24);
        QCOMPARE(b.satir(), 1.65);
        QVERIFY(!b.ikiYana());
        QVERIFY(b.ciftSayfa());

        // Elle bozulmuş dosya da sınırlanarak okunur
        {
            QSettings s(dosya, QSettings::IniFormat);
            s.setValue(u"gorunum/punto"_s, 99);
            s.setValue(u"gorunum/satir"_s, u"abc"_s);
        }
        Ayarlar c(dosya);
        QCOMPARE(c.punto(), 27);
        QCOMPARE(c.satir(), 1.85);   // geçersiz → yeni varsayılan

        // Kitap yazısı: kayıtlı değer 0, 1, 2 aynen; sınır dışı ve sayı olmayan değer Lora'ya düşer.
        const QList<std::pair<QVariant, int>> yazilar{{0, 0}, {1, 1}, {2, 2}, {5, 2}, {-1, 2}, {u"abc"_s, 2}};
        for (const auto& [kayit, beklenen] : yazilar) {
            QSettings s(dosya, QSettings::IniFormat);
            s.setValue(u"gorunum/kitapYazisi"_s, kayit);
            s.sync();
            QCOMPARE(Ayarlar(dosya).kitapYazisi(), beklenen);
        }
        // Kayıtlı değerler yuvarlanmaz: 20 px ve 1.8 aynen kalır (yalnız anahtarı olmayan yeni varsayılanı alır).
        {
            QSettings s(dosya, QSettings::IniFormat);
            s.setValue(u"gorunum/punto"_s, 20);
            s.setValue(u"gorunum/satir"_s, 1.8);
        }
        const Ayarlar d(dosya);
        QCOMPARE(d.punto(), 20);
        QCOMPARE(d.satir(), 1.8);
        // Eski sınırlardan kalan boy yeni sınıra çekilir.
        const QList<std::pair<int, int>> boylar{{30, 27}, {14, 15}, {20, 20}};
        for (const auto& [kayit, beklenen] : boylar) {
            QSettings s(dosya, QSettings::IniFormat);
            s.setValue(u"gorunum/punto"_s, kayit);
            s.sync();
            QCOMPARE(Ayarlar(dosya).punto(), beklenen);
        }
    }
};

QTEST_MAIN(TstTema)
#include "tst_tema.moc"
