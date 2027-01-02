// SayfaOgesi'nin çizdiği pikseller (tst_okuyucu yalnız dikdörtgenlere bakar). OpenGL'li Qt Quick ister: yazılım
// çizicisi geometri düğümlerini çizmez (xvfb-run yoksa atlanır).

#include <QImage>
#include <QPainter>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTextBlock>
#include <QTextDocument>
#include <QtTest>

#include <array>
#include <cmath>

#include "arayuz/Ayarlar.h"
#include "arayuz/BolumHtml.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/SayfaOgesi.h"
#include "arayuz/Tema.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QSizeF KUTU(660, 800);
const QString SOZLER = u"herkul:risale:sozler"_s;

OkuyucuBaglantilari bosBaglantilar()
{
    OkuyucuBaglantilari b;
    b.saat = [] { return qint64(1'764'600'000'000); };
    b.durum = [](const QString& k) {
        KitapDurumu d;
        d.kimlik = k;
        return d;
    };
    b.konumYaz = [](const QString&, const QString&, double) {};
    b.oturumYaz = [](const QString&, qint64, qint64, int, int) {};
    b.bolumOkundu = [](const QString&, int, qint64) {};
    return b;
}

// Okuyucunun gösterdiği sayfa, beyaz pencerede (0,0)'dan.
struct Gorunum {
    OkuyucuDenetleyici d{std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku()), bosBaglantilar(), Ayarlar::ornek(), Tema::ornek()};
    QQuickWindow pencere;
    SayfaOgesi oge{pencere.contentItem()};

    bool ac(const QString& kitap, int bolum, int ham = 0)
    {
        d.kutuAyarla(KUTU, {});
        d.ac(kitap);
        if (!bekle())
            return false;
        d.konumaGit(bolum, ham);
        if (!bekle())
            return false;
        pencere.setColor(Qt::white);
        pencere.resize(KUTU.toSize());
        oge.setDenetleyici(&d);
        oge.setSira(d.sira());
        oge.setSize(QSizeF(KUTU.width(), oge.icerikYuksekligi()));
        pencere.show();
        return QTest::qWaitForWindowExposed(&pencere);
    }
    bool bekle() const
    {
        return QTest::qWaitFor([this] { return d.hazir() && d.bosta(); }, 120000);
    }
    bool cizebilir() const { return pencere.rendererInterface()->graphicsApi() != QSGRendererInterface::Software; }
    QImage al()
    {
        pencere.grabWindow();
        return pencere.grabWindow().convertToFormat(QImage::Format_RGB32);
    }
    // Sayfanın y'den sonrası görünür (pencere sanal ekrandan uzun olamaz); pikselin sayfadaki yeri + kayma = görüntüdeki.
    int kaydir(qreal y)
    {
        oge.setSize(QSizeF(KUTU.width(), oge.icerikYuksekligi()));
        const int k = std::min(0, -qFloor(y));
        oge.setY(k);
        return k;
    }
    const EkranSayfasi& sayfa() const { return *d.sayfa(d.sira()); }
};

// Rengin beyaz pencerede göründüğü hâl.
QColor beyazda(const QColor& renk)
{
    QImage i(1, 1, QImage::Format_RGB32);
    i.fill(Qt::white);
    QPainter p(&i);
    p.fillRect(0, 0, 1, 1, renk);
    p.end();
    return i.pixelColor(0, 0);
}

int renkFarki(const QColor& a, const QColor& b)
{
    return std::max({qAbs(a.red() - b.red()), qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue())});
}

// Dikdörtgenin içinde zeminden çok yazının rengine yakın piksel sayısı.
int yaziPikseli(const QImage& g, const QRectF& r, const QColor& renk, const QColor& zemin)
{
    int n = 0;
    for (int y = qCeil(r.top()); y < r.bottom(); ++y)
        for (int x = qCeil(r.left()); x < r.right(); ++x)
            n += renkFarki(g.pixelColor(x, y), renk) < renkFarki(g.pixelColor(x, y), zemin);
    return n;
}

// WCAG karşıtlık oranı (göreli parlaklıkların oranı).
double kontrast(const QColor& a, const QColor& b)
{
    const auto parlaklik = [](const QColor& c) {
        const auto d = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * d(c.redF()) + 0.7152 * d(c.greenF()) + 0.0722 * d(c.blueF());
    };
    const double x = parlaklik(a), y = parlaklik(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

// İki rengin algılanan farkı (CIE76: CIELAB uzaklığı, D65).
double algilananFark(const QColor& a, const QColor& b)
{
    const auto lab = [](const QColor& c) -> std::array<double, 3> {
        const auto d = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        const auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116; };
        const double r = d(c.redF()), g = d(c.greenF()), m = d(c.blueF());
        const double x = f((0.4124 * r + 0.3576 * g + 0.1805 * m) / 0.95047), y = f(0.2126 * r + 0.7152 * g + 0.0722 * m),
                     z = f((0.0193 * r + 0.1192 * g + 0.9505 * m) / 1.08883);
        return {116 * y - 16, 500 * (x - y), 200 * (y - z)};
    };
    const auto p = lab(a), q = lab(b);
    return std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
}

// Dikdörtgende en sık görülen renk (dolgu; yazının pikselleri azınlıktadır).
QColor enSik(const QImage& g, const QRectF& r)
{
    QHash<QRgb, int> say;
    for (int y = qCeil(r.top()); y < r.bottom(); ++y)
        for (int x = qCeil(r.left()); x < r.right(); ++x)
            ++say[g.pixel(x, y)];
    QRgb en = 0;
    int n = -1;
    for (auto it = say.cbegin(); it != say.cend(); ++it)
        if (it.value() > n) {
            n = it.value();
            en = it.key();
        }
    return QColor(en);
}

// Masaüstünün yapacağı gibi (planlayıcı + planiHazirla) yeni bir işaret.
Isaret yeniIsaret(const Bolum& b, int bas, int son, const QString& renk, const QString& tur, const QString& kitap = SOZLER)
{
    constexpr qint64 ZAMAN = 1'764'600'000'000;
    IsaretPlani p = araligiDegistir({}, b.metin, kitap, b.sira, bas, son, tur, renk, ZAMAN);
    planiHazirla(p, b.metin, b.sira, ZAMAN);
    return p.eklenen.first();
}

} // namespace

class TstSayfaCizimi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QVERIFY(YaziTipleri::yukle()); }

    void init()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->puntoAyarla(19);
        a->satirAyarla(1.85);
        a->kitapYazisiAyarla(2);
        a->ciftSayfaAyarla(false);
        a->temaKipiAyarla(0);
        a->okumaTemasiAyarla(-1);
        a->solmaAyarla(false);
    }

    // Bölüm başlığının çizgisi tam opak okuyucu vurgusudur (sitenin görüntülerindeki gibi).
    void baslik_cizgisi_opak()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        for (const int tema : {0, 1, 2}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(g.bekle());
            QRectF cizgi;
            for (const SusKutusu& k : g.sayfa().susler)
                if (k.tur == SusKutusu::BaslikCizgisi)
                    cizgi = k.kutu;
            QCOMPARE(cizgi.size(), QSizeF(64, 2));
            QCOMPARE(g.al().pixelColor(cizgi.center().toPoint()), OkuyucuPaleti::al(tema, true).vurgu);
        }
    }

    // Dipnot hapı: yumuşak vurgu kutu, vurgu rengi rakam; üstüne gelince kutu vurgu, rakam kâğıt rengi (yalnız hap
    // yeniden çizilir). Listenin üstündeki çizgi tam genişlikte, tek piksel ve çizgi rengindedir.
    void hap_ve_dipnot_cizgisi()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 0));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        for (const int tema : {0, 1, 2}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(g.bekle());
            g.kaydir(0);
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema, true);
            QVERIFY(!g.sayfa().haplar.isEmpty());
            const Hap h = g.sayfa().haplar.first();
            const QRectF ic = h.kutu.adjusted(1, 1, -1, -1);
            const QPoint kenar(qCeil(h.kutu.left()) + 1, qRound(h.kutu.center().y()));
            QImage s = g.al();
            QCOMPARE(renkFarki(s.pixelColor(kenar), beyazda(p.yumusakVurgu)) <= 2, true);
            QCOMPARE(renkFarki(s.pixelColor(QPoint(qRound(h.kutu.center().x()), int(h.kutu.top()) - 1)), Qt::white) <= 2, true);
            const int rakam = yaziPikseli(s, ic, p.vurgu, beyazda(p.yumusakVurgu));
            QVERIFY2(rakam >= 5 && rakam < 60, qPrintable(QString::number(rakam)));
            // Köşe yuvarlaktır.
            QVERIFY(renkFarki(s.pixelColor(QPoint(qFloor(h.kutu.left()), int(h.kutu.top()))), Qt::white)
                    < renkFarki(beyazda(p.yumusakVurgu), Qt::white));
            QRectF cizgi;
            for (const SusKutusu& k : g.sayfa().susler)
                if (k.tur == SusKutusu::DipnotCizgisi)
                    cizgi = k.kutu;
            QCOMPARE(cizgi.width(), 660.0);
            const int kayma = g.kaydir(cizgi.top() - 100);
            s = g.al();
            for (const int x : {1, 330, 658}) {
                int satir = 0;
                for (int y = int(cizgi.top()) - 2; y < cizgi.top() + 4; ++y)
                    satir += renkFarki(s.pixelColor(x, y + kayma), beyazda(p.cizgi)) <= 2;
                QCOMPARE(satir, 1);
            }
            g.kaydir(0);
            const quint64 kurulum = g.oge.dugumKurulumu();
            g.oge.setVurguluHap(h.bas);
            s = g.al();
            QVERIFY(renkFarki(s.pixelColor(kenar), p.vurgu) <= 2);
            QVERIFY(yaziPikseli(s, ic, p.yuzey, p.vurgu) >= 5);
            g.oge.setVurguluHap(-1);
            s = g.al();
            QVERIFY(renkFarki(s.pixelColor(kenar), beyazda(p.yumusakVurgu)) <= 2);
            QCOMPARE(g.oge.dugumKurulumu(), kurulum);
        }
    }

    // Lügat panelinin seçili kelimesinin çerçevesi (1 px boşluk + 2 px çizgi) satırın iki ucundaki kelimede de kelimenin
    // dışında çizilir: kâğıdın yan iç boşluğuna taşar, kelimenin son harfinin üstüne binmez (Görev 7 Minor 5).
    void secili_halkasi_satir_ucunda_disarida()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const int pay = 20;   // öğenin iki yanında pencere (kâğıdın iç boşluğu yerine)
        g.pencere.resize(int(KUTU.width()) + 2 * pay, int(KUTU.height()));
        g.oge.setX(pay);
        QTRY_COMPARE(g.al().width(), int(KUTU.width()) + 2 * pay);
        const QColor halka = beyazda(OkuyucuPaleti::al(0, true).vurgu);
        int denenen = 0;
        for (const bool sag : {true, false}) {
            QVariantMap d;
            for (const SatirYeri& s : g.sayfa().satirYerleri) {
                if (s.alt > KUTU.height() - 10)
                    break;
                d = g.oge.kelimeAt(QPointF(sag ? KUTU.width() - 2 : 2, (s.ust + s.alt) / 2));
                const QRectF r = d.value(u"sinir"_s).toRectF();
                if (!d.isEmpty() && d.value(u"kelime"_s).toString().size() >= 4
                    && (sag ? r.right() > KUTU.width() - 1 : r.left() < 1))
                    break;
                d.clear();
            }
            QVERIFY2(!d.isEmpty(), sag ? "satır sonunda kelime yok" : "satır başında kelime yok");
            g.d.seciliAyarla(g.d.bolum(), d.value(u"bas"_s).toInt(), d.value(u"son"_s).toInt());
            const QRectF r = d.value(u"sinir"_s).toRectF().translated(pay, 0);
            const QImage s = g.al();
            // Kelimenin dışındaki 3 px'lik bantta çerçevenin dikey kenarı.
            int disarida = 0;
            for (int y = qCeil(r.top()) + 3; y < r.bottom() - 3; ++y)
                for (int x = 1; x <= 3; ++x)
                    disarida += renkFarki(s.pixelColor(sag ? qFloor(r.right()) + x : qCeil(r.left()) - x - 1, y), halka) <= 40;
            QVERIFY2(disarida >= int(r.height() - 6), qPrintable(u"%1: %2 piksel (%3)"_s.arg(sag ? u"sağ"_s : u"sol"_s)
                                                                 .arg(disarida).arg(d.value(u"kelime"_s).toString())));
            g.d.seciliTemizle();
            ++denenen;
        }
        QCOMPARE(denenen, 2);
    }

    // Sayfa öğesi altta ve üstte kendi kutusunda kırpar (yeniden dizgi sürerken uymayan eski sayfa taşmaz, İnceleme 7);
    // yalnız yanlarda seçili halkanın payı kadar dışarı çizilebilir.
    void sayfa_altta_kirpilir()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        QVERIFY(g.oge.icerikYuksekligi() > 400);
        g.oge.setHeight(200);
        QTRY_VERIFY(g.oge.height() == 200);
        const QImage s = g.al();
        int ust = 0, alt = 0;
        for (int y = 0; y < s.height(); ++y)
            for (int x = 0; x < s.width(); ++x)
                (y < 200 ? ust : alt) += renkFarki(s.pixelColor(x, y), Qt::white) > 30;
        QVERIFY2(ust > 500, qPrintable(QString::number(ust)));
        QCOMPARE(alt, 0);
    }

    // Lügat çizgisi: 1 px, 3 dolu 2 boş, anlam çizgisi renginde; kutu (zemin) yok.
    void lugat_cizgisi_kesik()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 0));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        for (const int tema : {0, 1, 2}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(g.bekle());
            g.kaydir(0);
            const QColor renk = beyazda(OkuyucuPaleti::al(tema, true).anlamCizgisi);
            const auto v = g.d.sayfaVerisi(g.d.sira());
            const QList<QLineF>& l = v.bolum->lugatCizgileri.at(v.alt);
            const QImage s = g.al();
            int duzgun = 0, gorunen = 0;
            for (const QLineF& c : l) {
                const int x0 = qRound(c.x1()), y = int(c.y1());
                if (y + 2 > s.height())
                    continue;
                ++gorunen;
                bool uygun = true;
                for (int x = x0; x < qFloor(c.x2()); ++x)   // harfin kuyruğu üstünden geçebilir: o sözcük sayılmaz
                    uygun = uygun && (renkFarki(s.pixelColor(x, y), renk) <= 2) == ((x - x0) % 5 < 3);
                duzgun += uygun;
                QVERIFY(renkFarki(s.pixelColor(x0 + 1, y + 1), renk) > 20);
            }
            QVERIFY2(gorunen > 10 && duzgun > gorunen / 2, qPrintable(u"%1 / %2"_s.arg(duzgun).arg(gorunen)));
        }
    }

    void solma_adimlari_data()
    {
        QTest::addColumn<QString>("kitap");
        QTest::addColumn<int>("bolum");
        QTest::addColumn<bool>("risale");
        QTest::newRow("risale") << SOZLER << 22 << true;
        QTest::newRow("pirlanta") << u"herkul:pirlanta:sonsuz-nur1-148"_s << 3 << false;
    }
    // Okudukça solan renk: dört adım açık, sepya ve koyu kâğıtta gözle ayrılır (komşu adımlar ve en soluğu ile kâğıt), yazı en
    // az 4.5 karşıtlıkta kalır; son adımda dolgu yok, altta küçük kırmızı işaret. Ayar kapalıyken sayfa bugünkü pikselleriyle
    // aynı; değişince metin düğümü kurulmaz.
    void solma_adimlari()
    {
        sinama::kulliyatGerek();
        QFETCH(QString, kitap);
        QFETCH(int, bolum);
        QFETCH(bool, risale);
        Gorunum g;
        QVERIFY(g.ac(kitap, bolum));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        // Başlığın altında görünen, en az 5 harfli, anlam çizgisi olmayan beş yazılış (adım 0–4).
        QStringList kelimeler;
        {
            const auto v = g.d.sayfaVerisi(g.d.sira());
            const QString& metin = v.bolum->bolum->metin;
            for (auto it = kelimeDeseni().globalMatch(metin, v.sayfa().hamBas); it.hasNext() && kelimeler.size() < 5;) {
                const auto m = it.next();
                const int bas = int(m.capturedStart()), son = int(m.capturedEnd());
                const QString k = katliAnahtar(m.captured().remove(QChar(0x00AD)));
                const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son);
                const bool anlamda = std::ranges::any_of(v.sayfa().etkinler, [&](const EtkinAralik& e) { return e.bas < son && bas < e.son; });
                if (k.size() >= 5 && !k.contains(u' ') && r.size() == 1 && r.first().top() > 250 && r.first().bottom() < KUTU.height() - 10 && !anlamda
                    && m.captured().front().script() == QChar::Script_Latin && !kelimeler.contains(k))
                    kelimeler << k;
            }
        }
        QCOMPARE(kelimeler.size(), 5);
        const auto resimler = [&] {
            QList<QImage> l;
            for (const int tema : {0, 1, 2, 3, 4, 5, 6, 7}) {
                Ayarlar::ornek()->okumaTemasiAyarla(tema);
                if (!g.bekle())
                    qFatal("dizgi bitmedi");
                g.pencere.setColor(OkuyucuPaleti::al(tema, risale).yuzey);
                g.oge.setSira(g.d.sira());
                g.kaydir(0);
                l << g.al();
            }
            return l;
        };
        g.d.boyamaKumesiAyarla(QSet<QString>(kelimeler.begin(), kelimeler.end()));
        QTRY_VERIFY(!g.d.sayfaVerisi(g.d.sira()).bolum->boyaAraliklari.at(g.d.sayfaVerisi(g.d.sira()).alt).isEmpty());
        const QList<QImage> kapali = resimler();
        QHash<QString, int> adimlar;
        for (int i = 1; i < 5; ++i)
            adimlar.insert(kelimeler[i], i);
        g.d.solmaAdimlariAyarla(adimlar);
        QVERIFY(resimler() == kapali);

        Ayarlar::ornek()->okumaTemasiAyarla(2);
        QVERIFY(g.bekle());
        const quint64 dizgi = Dizgici::toplamDizmeSayaci();
        (void)g.al();
        const quint64 kurulum = g.oge.dugumKurulumu();
        Ayarlar::ornek()->solmaAyarla(true);
        (void)g.al();
        g.d.solmaAdimlariAyarla({});
        (void)g.al();
        g.d.solmaAdimlariAyarla(adimlar);
        (void)g.al();
        QCOMPARE(g.oge.dugumKurulumu(), kurulum);
        QCOMPARE(Dizgici::toplamDizmeSayaci(), dizgi);

        const QList<QImage> acik = resimler();
        for (const int tema : {0, 1, 2, 3, 4, 5, 6, 7}) {
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema, risale);
            const QImage& s = acik[tema];
            const auto v = g.d.sayfaVerisi(g.d.sira());
            QList<QColor> renkler(5);
            for (const SolmaCizimi& k : v.solma) {
                if (k.kutu.bottom() > s.height())
                    continue;
                if (k.adim < 4) {
                    if (k.yazi.isValid() && k.yazi != p.govde)
                        continue;   // rengi başka yazı (kırmızı) kendi başlangıcıyla: aşağıdaki sınama
                    renkler[k.adim] = enSik(s, k.kutu.adjusted(3, 1, -3, -1));
                    QVERIFY2(kontrast(renkler[k.adim], p.govde) >= 4.5, qPrintable(renkler[k.adim].name()));
                } else {
                    renkler[4] = s.pixelColor(k.kutu.center().toPoint());
                    QCOMPARE(enSik(s, k.kutu.adjusted(-2, -20, 2, -4)), p.yuzey);   // dolgu yok
                }
            }
            QString adlar;
            for (const QColor& c : std::as_const(renkler)) {
                adlar += c.isValid() ? c.name() + u' ' : u"yok "_s;
            }
            QVERIFY2(!adlar.contains(u"yok"_s), qPrintable(u"%1: %2 (%3 kutu)"_s.arg(kelimeler.join(u' '), adlar).arg(v.solma.size())));
            QVERIFY2(renkFarki(renkler[4], p.vurgulu) <= 2, qPrintable(adlar));
            for (int i = 0; i < 4; ++i) {
                const QColor sonraki = i < 3 ? renkler[i + 1] : p.yuzey;
                const double fark = algilananFark(renkler[i], sonraki);
                QVERIFY2(fark >= 4.5, qPrintable(u"tema %1, adım %2: %3 (%4)"_s.arg(tema).arg(i).arg(fark).arg(adlar)));
            }
        }
    }

    // Kırmızı yazıda ve kullanıcının vurgusunun üstünde de solan kelime okunur; adımlar birbirinden ayrı kalır.
    void solma_kirmizi_yazida_ve_vurguda_okunur()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        // Sayfanın bütün kelimeleri boyalı, tam renkte; ortadaki satırlar vurgulu.
        QSet<QString> hepsi;
        const QString& metin = v0.bolum->bolum->metin;
        for (auto it = kelimeDeseni().globalMatch(metin, v0.sayfa().hamBas); it.hasNext();)
            hepsi.insert(katliAnahtar(it.next().captured()));
        const QList<SatirYeri> satirlar = v0.sayfa().satirYerleri;
        QVERIFY(satirlar.size() > 14);
        g.d.isaretlerAyarla({yeniIsaret(*v0.bolum->bolum, satirlar[4].ham, satirlar[8].ham, u"#DDC07E"_s, TUR_VURGU),
                             yeniIsaret(*v0.bolum->bolum, satirlar[8].ham, satirlar[12].ham, renkBasvurusu(3, TUR_VURGU), TUR_VURGU)});
        g.d.boyamaKumesiAyarla(hepsi);
        Ayarlar::ornek()->solmaAyarla(true);
        for (const int tema : {0, 1, 2, 3, 4, 5, 6, 7}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QTest::qWait(200);
            QVERIFY(g.bekle());
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema, true);
            g.pencere.setColor(p.yuzey);
            g.kaydir(0);
            const QImage s = g.al();
            int govde = 0, kirmizi = 0;
            for (const SolmaCizimi& k : g.d.sayfaVerisi(g.d.sira()).solma) {
                if (k.kutu.bottom() > s.height() || k.kutu.width() < 30)
                    continue;
                const QColor yazi = k.yazi.isValid() ? k.yazi : p.govde;
                const QColor dolgu = enSik(s, k.kutu.adjusted(3, 1, -3, -1));
                // Kullanıcının vurgusu sınırı tek başına doldurabilir: üstündeki solan kelimenin belli belirsiz izi kalır.
                const auto v = g.d.sayfaVerisi(g.d.sira());
                const bool vurguda = std::ranges::any_of(v.vurgular, [&](const VurguCizimi& z) { return z.kutu.intersects(k.kutu); });
                QVERIFY2(kontrast(dolgu, yazi) >= (vurguda ? 4.25 : 4.45),
                         qPrintable(u"tema %1, y %2: %3 / %4: %5"_s.arg(tema).arg(k.kutu.top()).arg(yazi.name(), dolgu.name())
                                        .arg(kontrast(dolgu, yazi))));
                (yazi == p.vurgulu ? kirmizi : govde) += 1;
            }
            QVERIFY2(govde > 20 && kirmizi > 3, qPrintable(u"%1 %2"_s.arg(govde).arg(kirmizi)));
        }
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }

    // Eski opak vurgu (#DDC07E) her temada okunur (Görev 6 Minor 1): yazı dolguda en az 4.5 karşıtlıkta; lügat çizgisi
    // dolguda kâğıttakinin en az %80'i (en çok 3 istenir) karşıtlıkta seçilir. Kâğıt okuyucu paletinin yüzeyidir (QML'de öğenin altında).
    void opak_vurguda_yazi_ve_lugat_cizgisi_okunur()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        const Bolum& b = *v0.bolum->bolum;
        g.d.isaretlerAyarla({yeniIsaret(b, v0.sayfa().hamBas, v0.sayfa().hamSon, u"#DDC07E"_s, TUR_VURGU)});
        for (const int tema : {0, 1, 2}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(g.bekle());
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema, true);
            g.pencere.setColor(p.yuzey);
            g.kaydir(0);
            const auto v = g.d.sayfaVerisi(g.d.sira());
            QVERIFY(!v.vurgular.isEmpty());
            const QImage s = g.al();
            int denenen = 0;
            for (const VurguCizimi& z : v.vurgular) {
                if (z.kutu.bottom() > s.height() || z.kutu.width() < 100)
                    continue;
                const QColor dolgu = enSik(s, z.kutu);
                QVERIFY2(kontrast(dolgu, p.govde) >= 4.5,
                         qPrintable(u"tema %1: yazı %2 / dolgu %3: %4"_s.arg(tema).arg(p.govde.name(), dolgu.name())
                                        .arg(kontrast(dolgu, p.govde))));
                ++denenen;
            }
            QVERIFY(denenen > 5);
            const double istenen = std::min(3.0, 0.8 * kontrast(p.anlamCizgisi, p.yuzey)) - 0.05;
            int cizgi = 0;
            for (const QLineF& c : v.bolum->lugatCizgileri.at(v.alt)) {
                const int x0 = qRound(c.x1()), y = int(c.y1());
                if (y + 2 > s.height() || c.length() < 12)
                    continue;
                QHash<QRgb, int> bosluk;   // kesiklerin arasındaki pikseller: çizginin altındaki zemin
                for (int x = x0 + 3; x < qFloor(c.x2()); x += 5)
                    ++bosluk[s.pixel(x, y)];
                const QRgb zemin = std::max_element(bosluk.cbegin(), bosluk.cend()) == bosluk.cend()
                                       ? 0
                                       : bosluk.key(*std::max_element(bosluk.cbegin(), bosluk.cend()));
                const QColor dolu = s.pixelColor(x0 + 1, y);
                QVERIFY2(kontrast(dolu, QColor(zemin)) >= istenen,
                         qPrintable(u"tema %1: çizgi %2 / zemin %3: %4"_s.arg(tema).arg(dolu.name(), QColor(zemin).name())
                                        .arg(kontrast(dolu, QColor(zemin)))));
                ++cizgi;
            }
            QVERIFY(cizgi > 5);
        }
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }

    // Kullanıcının vurguları her temada okunur: paletin altı rengi (yeni vurgu, %25), eski opak vurgu ve üst üste binen
    // vurgular; gövde ve kırmızı (eğik, Arapça) yazı dolguda en az 4.5 karşıtlıkta. Dolgu kâğıttan yine seçilir.
    void vurgularda_govde_ve_kirmizi_okunur()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        const Bolum& b = *v0.bolum->bolum;
        const QList<SatirYeri> satirlar = v0.sayfa().satirYerleri;
        QVERIFY2(satirlar.size() > 20, qPrintable(QString::number(satirlar.size())));
        QList<Isaret> isaretler;
        const auto isaretle = [&](int ilk, int son, const QString& renk) {   // satırlar [ilk, son)
            isaretler << yeniIsaret(b, satirlar[ilk].ham, satirlar[son].ham, renk, TUR_VURGU);
        };
        for (int yuva = 0; yuva < 6; ++yuva)
            isaretle(2 * yuva, 2 * yuva + 2, renkBasvurusu(yuva, TUR_VURGU));
        isaretle(12, 14, u"#DDC07E"_s);
        isaretle(14, 18, renkBasvurusu(0, TUR_VURGU));   // üst üste: iki, üç kat
        isaretle(15, 18, renkBasvurusu(3, TUR_VURGU));
        isaretle(16, 18, u"#DDC07E"_s);
        g.d.isaretlerAyarla(isaretler);
        for (const int tema : {0, 1, 2}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(g.bekle());
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema, true);
            g.pencere.setColor(p.yuzey);
            g.kaydir(0);
            const auto v = g.d.sayfaVerisi(g.d.sira());
            QVERIFY(v.vurgular.size() >= 20);
            const QImage s = g.al();
            int denenen = 0;
            for (const VurguCizimi& z : v.vurgular) {
                if (z.kutu.bottom() > s.height() || z.kutu.width() < 100)
                    continue;
                const QColor dolgu = enSik(s, z.kutu);
                for (const QColor& yazi : {p.govde, p.vurgulu})
                    QVERIFY2(kontrast(dolgu, yazi) >= 4.5,
                             qPrintable(u"tema %1, y %2: yazı %3 / dolgu %4: %5"_s.arg(tema).arg(z.kutu.top())
                                            .arg(yazi.name(), dolgu.name()).arg(kontrast(dolgu, yazi))));
                QVERIFY2(kontrast(dolgu, p.yuzey) >= 1.1, qPrintable(u"tema %1: dolgu %2 seçilmiyor"_s.arg(tema).arg(dolgu.name())));
                ++denenen;
            }
            QVERIFY2(denenen >= 16, qPrintable(QString::number(denenen)));
        }
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }

    // Paletin altı rengi yan yana ayırt edilir: ikili farkların en küçüğü ve ortalaması. Açık ve sepyada ölçü yeni
    // vurgunun (%25) kendi farkıdır; koyuda karşıtlık sınırı alfayı düşürür, ayrımı doygunluk taşır.
    // O18 (e1f7c6c minor 1): Risale ve Pırlanta kâğıdında (koyu zeminleri farklı) ayrı ayrı.
    void vurgu_renkleri_ayirt_edilir_data()
    {
        QTest::addColumn<QString>("kitap");
        QTest::addColumn<int>("bolum");
        QTest::addColumn<bool>("risale");
        QTest::newRow("risale") << SOZLER << 22 << true;
        QTest::newRow("pirlanta") << u"herkul:pirlanta:sonsuz-nur1-148"_s << 3 << false;
    }

    void vurgu_renkleri_ayirt_edilir()
    {
        sinama::kulliyatGerek();
        QFETCH(QString, kitap);
        QFETCH(int, bolum);
        QFETCH(bool, risale);
        Gorunum g;
        QVERIFY(g.ac(kitap, bolum));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        const QList<SatirYeri> satirlar = v0.sayfa().satirYerleri;
        QVERIFY(satirlar.size() > 12);
        QList<Isaret> isaretler;
        for (int yuva = 0; yuva < 6; ++yuva)
            isaretler << yeniIsaret(*v0.bolum->bolum, satirlar[2 * yuva].ham, satirlar[2 * yuva + 2].ham,
                                    renkBasvurusu(yuva, TUR_VURGU), TUR_VURGU, kitap);
        g.d.isaretlerAyarla(isaretler);
        struct Sinir { double enKucuk, ortalama; };
        for (const int tema : {0, 1, 2, 3, 4, 5, 6, 7}) {
            const bool koyu = OkuyucuPaleti::al(tema).koyu;
            const Sinir sinir = koyu ? Sinir{3.0, 10.0} : Sinir{1.9, 5.0};
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(g.bekle());
            g.pencere.setColor(OkuyucuPaleti::al(tema, risale).yuzey);
            g.kaydir(0);
            const auto v = g.d.sayfaVerisi(g.d.sira());
            const QImage s = g.al();
            QList<QColor> dolgular;
            for (int yuva = 0; yuva < 6; ++yuva) {
                const QColor renk = renkCoz(renkBasvurusu(yuva, TUR_VURGU), koyu);
                for (const VurguCizimi& z : v.vurgular)
                    if (z.renk == renk && z.kutu.width() >= 100 && z.kutu.bottom() <= s.height()) {
                        dolgular << enSik(s, z.kutu);
                        break;
                    }
            }
            QCOMPARE(dolgular.size(), 6);
            double enKucuk = 1000, toplam = 0;
            QString adlar;
            for (int i = 0; i < 6; ++i) {
                adlar += dolgular[i].name() + u' ';
                for (int j = i + 1; j < 6; ++j) {
                    const double f = algilananFark(dolgular[i], dolgular[j]);
                    enKucuk = std::min(enKucuk, f);
                    toplam += f;
                }
            }
            QVERIFY2(enKucuk >= sinir.enKucuk && toplam / 15 >= sinir.ortalama,
                     qPrintable(u"tema %1: en küçük %2, ortalama %3 (%4)"_s.arg(tema).arg(enKucuk).arg(toplam / 15).arg(adlar)));
        }
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }

    // Üst üste binen vurgularda en yeni en üsttedir (işaret listesi yeniden eskiye sıralı, IsaretOzeti): eski opak
    // vurgu, üstüne sonradan konan %25 vurguyu örtmez; sonradan konan opak vurgu altındakini örter.
    void en_yeni_vurgu_ustte()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        const Bolum& b = *v0.bolum->bolum;
        const QList<SatirYeri> satirlar = v0.sayfa().satirYerleri;
        QVERIFY(satirlar.size() > 6);
        const auto vurgu = [&](int ilk, int son, const QString& renk) {   // satırlar [ilk, son)
            return yeniIsaret(b, satirlar[ilk].ham, satirlar[son].ham, renk, TUR_VURGU);
        };
        const QString opak = u"#DDC07E"_s, mavi = renkBasvurusu(3, TUR_VURGU);
        const auto renkler = [&](const QList<Isaret>& yenidenEskiye) {   // satır 1 (yalnız biri) ve satır 3 (ikisi)
            g.d.isaretlerAyarla(yenidenEskiye);
            const bool hazir = g.bekle();
            g.kaydir(0);
            const QImage s = g.al();
            const auto v = g.d.sayfaVerisi(g.d.sira());
            QList<QColor> sonuc;
            for (const int k : {1, 3})
                for (const VurguCizimi& z : v.vurgular)
                    if (hazir && z.kutu.center().y() > satirlar[k].ust && z.kutu.center().y() < satirlar[k].alt) {
                        sonuc << enSik(s, z.kutu);
                        break;
                    }
            return sonuc;
        };
        QList<QColor> r = renkler({vurgu(2, 5, mavi), vurgu(0, 5, opak)});
        QCOMPARE(r.size(), 2);
        QVERIFY2(renkFarki(r[0], r[1]) > 8, qPrintable(u"yeni mavi görünmüyor: "_s + r[0].name() + u' ' + r[1].name()));
        r = renkler({vurgu(0, 5, opak), vurgu(2, 5, mavi)});
        QCOMPARE(r.size(), 2);
        QVERIFY2(renkFarki(r[0], r[1]) <= 2, qPrintable(u"eski mavi üstte: "_s + r[0].name() + u' ' + r[1].name()));
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }

    // Birleşme (okuma-duzeni → anytype; e1f7c6c minor 2): Defter'deki kitap metninin vurgu zemini (BolumHtml) sayfanın
    // çizdiği dolguyla aynı renkte: okunurluk, koyuda doygunluk ve eski opak vurgu tek kuralla (cizim::vurguDolgusu).
    void defterle_ayni_vurgu_rengi_data()
    {
        QTest::addColumn<int>("tema");
        QTest::newRow("aydınlık") << 0;
        QTest::newRow("sepya") << 1;
        QTest::newRow("karanlık") << 2;
    }
    void defterle_ayni_vurgu_rengi()
    {
        sinama::kulliyatGerek();
        QFETCH(int, tema);
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        const Bolum& b = *v0.bolum->bolum;
        const QList<SatirYeri> satirlar = v0.sayfa().satirYerleri;
        QVERIFY(satirlar.size() > 16);
        QStringList renkler{u"#DDC07E"_s};
        for (int yuva = 0; yuva < 6; ++yuva)
            renkler << renkBasvurusu(yuva, TUR_VURGU);
        QList<Isaret> isaretler;
        for (int i = 0; i < renkler.size(); ++i)
            isaretler << yeniIsaret(b, satirlar[2 * i].ham, satirlar[2 * i + 2].ham, renkler[i], TUR_VURGU);
        g.d.isaretlerAyarla(isaretler);
        Ayarlar::ornek()->okumaTemasiAyarla(tema);
        QVERIFY(g.bekle());
        g.pencere.setColor(OkuyucuPaleti::al(tema, true).yuzey);
        g.kaydir(0);
        const auto v = g.d.sayfaVerisi(g.d.sira());
        const QImage s = g.al();
        const BolumHtml::Ayar ayar = BolumHtml::gecerliAyar(Bicim::Risale);
        for (int i = 0; i < renkler.size(); ++i) {
            const int bas = satirlar[2 * i].ham, son = satirlar[2 * i + 2].ham;
            QColor sayfada;
            for (const VurguCizimi& z : v.vurgular)
                if (!z.altCizgi && z.kutu.width() >= 100 && z.kutu.bottom() <= s.height()
                    && z.kutu.center().y() > satirlar[2 * i].ust && z.kutu.center().y() < satirlar[2 * i].alt) {
                    sayfada = enSik(s, z.kutu);
                    break;
                }
            QVERIFY2(sayfada.isValid(), qPrintable(renkler[i]));
            anytype::VurguAraligi a;
            a.bas = bas;
            a.son = son;
            a.renk = renkler[i];
            QTextDocument d;
            d.setHtml(BolumHtml::uret(b, bas, son, {a}, ayar));
            QColor defterde;
            for (QTextBlock t = d.begin(); t.isValid() && !defterde.isValid(); t = t.next())
                for (auto f = t.begin(); !f.atEnd(); ++f)
                    if (f.fragment().charFormat().background().style() != Qt::NoBrush) {
                        defterde = f.fragment().charFormat().background().color();
                        break;
                    }
            QVERIFY2(defterde.isValid(), qPrintable(renkler[i]));
            QVERIFY2(renkFarki(sayfada, defterde) <= 2,
                     qPrintable(u"tema %1, %2: sayfada %3, Defter'de %4"_s.arg(tema).arg(renkler[i], sayfada.name(), defterde.name())));
        }
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }

    // Seçim ve arama işareti lügat kesiğinin altındadır: kesik solmaz (kendi renginde ya da yazı renginde).
    void lugat_cizgisi_secimde_ve_aramada_solmaz()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        const int bas = v0.sayfa().hamBas, son = v0.sayfa().hamSon;
        for (const bool secim : {true, false}) {
            if (secim) {
                g.d.secimAyarla(22, bas, son);
            } else {
                g.d.secimTemizle();
                g.d.konumaGit(22, bas, son - bas);
            }
            for (const int tema : {0, 1, 2}) {
                Ayarlar::ornek()->okumaTemasiAyarla(tema);
                QVERIFY(g.bekle());
                if (secim)
                    g.d.secimAyarla(22, bas, son);   // yeniden dizgi seçimi kapatır
                const OkuyucuPaleti p = OkuyucuPaleti::al(tema, true);
                g.pencere.setColor(p.yuzey);
                g.kaydir(0);
                const auto v = g.d.sayfaVerisi(g.d.sira());
                QVERIFY(!(secim ? v.secim : v.isaret).isEmpty());
                const QImage s = g.al();
                int cizgi = 0;
                for (const QLineF& c : v.bolum->lugatCizgileri.at(v.alt)) {
                    const int x0 = qRound(c.x1()), y = int(c.y1());
                    if (y + 2 > s.height() || c.length() < 12)
                        continue;
                    const QColor dolu = s.pixelColor(x0 + 1, y);
                    QVERIFY2(std::min(renkFarki(dolu, p.anlamCizgisi), renkFarki(dolu, p.govde)) <= 2,
                             qPrintable(u"%1, tema %2: çizgi %3"_s.arg(secim ? u"seçim"_s : u"arama"_s).arg(tema).arg(dolu.name())));
                    ++cizgi;
                }
                QVERIFY(cizgi > 5);
            }
        }
    }

    // Kullanıcının alt çizgisi (2 px) olan yerde lügat kesiği onun en az 2 px altındadır (Görev 6 Minor 1: 15 px'te
    // bitişiyordu); alt çizgisiz yerde yeri değişmez (sitedeki gibi inişin altında: lugat_cizgisi_kesik).
    void lugat_cizgisi_kullanici_alt_cizgisinden_ayrilir()
    {
        sinama::kulliyatGerek();
        Gorunum g;
        QVERIFY(g.ac(SOZLER, 22));
        if (!g.cizebilir())
            QSKIP("Qt Quick RHI'siz (yazılım çizicisi).");
        const auto v0 = g.d.sayfaVerisi(g.d.sira());
        g.d.isaretlerAyarla({yeniIsaret(*v0.bolum->bolum, v0.sayfa().hamBas, v0.sayfa().hamSon, u"#2E7D32"_s, TUR_ALT_CIZGI)});
        const QColor kesik = beyazda(OkuyucuPaleti::al(0, true).anlamCizgisi);
        for (const int punto : {15, 19, 27}) {
            Ayarlar::ornek()->puntoAyarla(punto);
            QVERIFY(g.bekle());
            g.kaydir(0);
            const auto v = g.d.sayfaVerisi(g.d.sira());
            const QImage s = g.al();
            int denenen = 0;
            for (const QLineF& c : v.bolum->lugatCizgileri.at(v.alt)) {
                const int x = qRound(c.x1()) + 1;
                for (const VurguCizimi& z : v.vurgular) {
                    if (!z.altCizgi || z.kutu.left() > x || z.kutu.right() < x || qAbs(z.kutu.top() - c.y1()) > 8
                        || z.kutu.bottom() + 8 > s.height())
                        continue;
                    int y = qFloor(z.kutu.top());
                    while (y < z.kutu.bottom() + 8 && renkFarki(s.pixelColor(x, y), kesik) > 2)
                        ++y;
                    QVERIFY2(y >= z.kutu.bottom() + 2 && y < z.kutu.bottom() + 6,
                             qPrintable(u"%1 px: alt çizginin altı %2, kesik %3"_s.arg(punto).arg(z.kutu.bottom()).arg(y)));
                    ++denenen;
                }
            }
            QVERIFY2(denenen > 5, qPrintable(QString::number(denenen)));
        }
        g.d.isaretlerAyarla({});
        QVERIFY(g.bekle());
    }
};

QTEST_MAIN(TstSayfaCizimi)
#include "tst_sayfa_cizimi.moc"
