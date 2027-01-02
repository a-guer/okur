#include <QtTest>

#include <QImage>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <memory>

#include "arayuz/orman/OrmanCizici.h"
#include "arayuz/orman/OrmanKamerasi.h"
#include "arayuz/orman/OrmanOgesi.h"
#include "cekirdek/orman/OrmanModelleri.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam;
using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

const QSize BOYUT(640, 400);
// Pencerenin zemini: sahnede olmayan bir renk (öğe saydam temizler, ormanın dışı bu renkte kalır).
const QColor ZEMIN(255, 0, 255);

OrmanSahnesi sahne(const QString& vaka, const QString& anahtar = u"island"_s)
{
    return sahneOku(fiksturOku(u"sahne-%1.json.qz"_s.arg(vaka)).object()[anahtar].toObject());
}

bool zeminMi(QRgb p)
{
    return std::abs(qRed(p) - ZEMIN.red()) <= 8 && std::abs(qGreen(p) - ZEMIN.green()) <= 8 &&
           std::abs(qBlue(p) - ZEMIN.blue()) <= 8;
}

double parlaklik(QRgb p)
{
    return 0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p);
}

std::shared_ptr<const OrmanSahnesi> paylas(const OrmanSahnesi& s)
{
    return std::make_shared<const OrmanSahnesi>(s);
}

// Ekran dışı bir pencerede BOYUT'ta tek bir OrmanCizimi.
struct CizimPenceresi {
    QQuickWindow pencere;
    OrmanOgesi* oge = nullptr;

    CizimPenceresi(std::shared_ptr<const OrmanSahnesi> s, bool gece)
    {
        pencere.setColor(ZEMIN);
        pencere.resize(BOYUT);
        oge = new OrmanOgesi(pencere.contentItem());
        oge->setSize(BOYUT);
        oge->setSahne(QVariant::fromValue(OrmanSahnesiKutusu{std::move(s)}));
        oge->setGece(gece);
    }

    // Pencereyi açar; RHI yoksa (yazılım çizicisi) false ve iletisi `neden`de.
    bool ac(QString* neden)
    {
        pencere.show();
        if (!QTest::qWaitForWindowExposed(&pencere)) {
            *neden = u"pencere açılmadı"_s;
            return false;
        }
        const QSGRendererInterface* ri = pencere.rendererInterface();
        if (!ri || ri->graphicsApi() == QSGRendererInterface::Software) {
            *neden = u"Qt Quick RHI'siz (yazılım çizicisi)"_s;
            return false;
        }
        return true;
    }

    // Bir kare çizip alır; öğe çizemiyorsa boş görüntü. İlk kare kaynakları kurar (MSAA desteklenmiyorsa örnek sayısı
    // 1'e iner ve bir kare daha gerekir): değişiklikten sonraki ilk kare atılır.
    QImage al(QString* neden)
    {
        pencere.grabWindow();
        QImage g = pencere.grabWindow().convertToFormat(QImage::Format_RGB32);
        if (!oge->cizilebilir()) {
            *neden = u"öğe çizilebilir değil"_s;
            return {};
        }
        return g;
    }
};

// Sahneyi bir kez çizer; olmazsa boş görüntü (çağıran QVERIFY eder, iletiyi `neden` verir).
QImage ciz(const OrmanSahnesi& s, bool gece, QString* neden)
{
    CizimPenceresi p(paylas(s), gece);
    return p.ac(neden) ? p.al(neden) : QImage();
}

double ortalamaParlaklik(const QImage& g)
{
    double toplam = 0;
    qsizetype n = 0;
    for (int y = 0; y < g.height(); ++y)
        for (int x = 0; x < g.width(); ++x) {
            const QRgb p = g.pixel(x, y);
            if (zeminMi(p))
                continue;
            toplam += parlaklik(p);
            ++n;
        }
    return n ? toplam / double(n) : 0;
}

// Parça gölgelendiricisinin (ForestRenderer FRAGMENT_SHADER) düz bir üst yüz için hesabı: n = (0, 1, 0), örtme 1,
// kenar ışığı [egim] derecelik bakıştan. [golgede]: önü kapalı (lit = 0, shaded = 1: gök ışığı gölge rengiyle çarpılır,
// doğrudan güneş yok); değilse tam güneşte. [albedo] dokunun ekran değeri (0..1); sonuç 0..255.
QVector3D ustYuzRengi(QVector3D albedo, const OrmanIsigi& isik, float egim, bool golgede)
{
    auto us = [](QVector3D v, float k) {
        return QVector3D(std::pow(v.x(), k), std::pow(v.y(), k), std::pow(v.z(), k));
    };
    const QVector3D a = us(albedo, 2.2f);
    const QVector3D gok = isik.gok * isik.ortamGucu;
    const float dogrudan = golgede ? 0.0f : std::max(isik.gunesYonu.y() * 0.75f + 0.25f, 0.0f);
    QVector3D renk = a * ((golgede ? gok * isik.golge : gok) + isik.gunes * isik.gunesGucu * dogrudan);
    const float kenar = std::pow(1.0f - std::sin(egim * float(M_PI) / 180.0f), 3.0f);
    renk += gok * a * kenar * 0.3f;
    for (int i = 0; i < 3; ++i)
        if (renk[i] >= 0.7f)
            renk[i] = 0.7f + 0.3f * (1.0f - std::exp(-(renk[i] - 0.7f) / 0.3f));
    renk = us(renk, 1.0f / 2.2f);
    for (int i = 0; i < 3; ++i)
        renk[i] = std::clamp(renk[i], 0.0f, 1.0f);
    const float luma = QVector3D::dotProduct(renk, QVector3D(0.299f, 0.587f, 0.114f));
    for (int i = 0; i < 3; ++i) {
        renk[i] = std::clamp(luma + (renk[i] - luma) * 1.15f, 0.0f, 1.0f);
        renk[i] = renk[i] + (renk[i] * renk[i] * (3.0f - 2.0f * renk[i]) - renk[i]) * 0.18f;
    }
    return renk * isik.ton * 255.0f;
}

bool yakinRenk(QRgb p, QVector3D r, int tolerans)
{
    return std::abs(qRed(p) - r.x()) <= tolerans && std::abs(qGreen(p) - r.y()) <= tolerans &&
           std::abs(qBlue(p) - r.z()) <= tolerans;
}

// [secili] piksellerin (satır satır) en büyük 4-bitişik kümesinin boyu.
qsizetype enBuyukKume(const QList<bool>& secili, int en, int boy)
{
    qsizetype enBuyuk = 0;
    QList<bool> gorulen(secili.size(), false);
    QList<qsizetype> yigin;
    for (qsizetype i = 0; i < secili.size(); ++i) {
        if (!secili[i] || gorulen[i])
            continue;
        qsizetype boyut = 0;
        yigin = {i};
        gorulen[i] = true;
        while (!yigin.isEmpty()) {
            const qsizetype j = yigin.takeLast();
            ++boyut;
            const int x = int(j % en), y = int(j / en);
            const std::pair<int, int> komsular[] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
            for (const auto& [kx, ky] : komsular) {
                if (kx < 0 || ky < 0 || kx >= en || ky >= boy)
                    continue;
                const qsizetype n = qsizetype(ky) * en + kx;
                if (secili[n] && !gorulen[n]) {
                    gorulen[n] = true;
                    yigin.append(n);
                }
            }
        }
        enBuyuk = std::max(enBuyuk, boyut);
    }
    return enBuyuk;
}

// Bir kenar modelinin üstündeki çimenin (Kotlin ForestRenderer CAP_U, CAP_INSIDE_V) [renk] kaydırmalı doku rengi.
QVector3D cimenDokusu(int renk)
{
    const auto modeller = OrmanModelleri::yukle();
    const OrmanModeli* m = modeller->bul(u"Hill_4x4x2"_s);
    const QImage doku = ormanDokusu();
    const QVector2D uv = QVector2D(0.0355f, 0.0894f) + m->renkKaydirma[renk - 1];
    const QColor c = doku.pixelColor(int(uv.x() * float(doku.width())), int(uv.y() * float(doku.height())));
    return {float(c.redF()), float(c.greenF()), float(c.blueF())};
}

} // namespace

// Orman çizicisi (ForestRenderer'ın QRhi çevirisi) offscreen QQuickWindow'da: ada sahnesi çizilir, gölge düşer,
// kuruyan günlerin kumu görünür, gece tonu karartır. Ayrıntılı benzerlik araclar/orman-karsilastir.sh'tadır
// (Android preview.html ile yan yana).
class TstOrmanCizim : public QObject {
    Q_OBJECT

    QImage adaDoluyor_;

private slots:
    void initTestCase()
    {
        QString neden;
        adaDoluyor_ = ciz(sahne(u"ada-doluyor"_s), false, &neden);
        QVERIFY2(!adaDoluyor_.isNull(), qPrintable(neden));
    }

    // ada-doluyor adası 640×400'de: pencerenin zemini dışında kalan pikseller %20–90.
    void cizim_bos_degil()
    {
        qsizetype dolu = 0;
        for (int y = 0; y < adaDoluyor_.height(); ++y)
            for (int x = 0; x < adaDoluyor_.width(); ++x)
                dolu += zeminMi(adaDoluyor_.pixel(x, y)) ? 0 : 1;
        const double oran = double(dolu) / double(adaDoluyor_.width() * adaDoluyor_.height());
        QVERIFY2(oran >= 0.20 && oran <= 0.90, qPrintable(u"dolu oran %1"_s.arg(oran)));
    }

    // Aynı görüntüde düşen gölge. Güneşi gören ama önü kapalı yüzler (gölge haritası) güneşsiz kalır ve gök ışıkları
    // gölge rengiyle (#9EA3E0) çarpılır; güneşe sırtını dönen yüzler (kendi gölgesi) bu çarpanı almaz. Böylece adanın
    // çimeninin gölgedeki rengi (güneşlisinden ≥ %25 koyu) yalnız güneşin karşı yanına düşen gölgede çıkar: o renkteki
    // (±12) piksellerin bitişik en büyük kümesi en az 300 piksel (gölgesiz çizimde ~30).
    void cizim_golge_var()
    {
        const OrmanSahnesi s = sahne(u"ada-doluyor"_s);
        const KameraSonucu k = kameraKur(s, OrmanGorusu{}, float(BOYUT.width()) / float(BOYUT.height()));
        // Adanın çimen rengi (renk 1..8): levhaların en çok rastlanan rengi.
        QHash<int, int> renkler;
        for (const ModelOrnegi& m : s.ornekler)
            if (m.zemin)
                ++renkler[m.renk];
        int cimen = 0;
        for (auto i = renkler.cbegin(); i != renkler.cend(); ++i)
            if (cimen == 0 || i.value() > renkler[cimen])
                cimen = i.key();
        const QVector3D gunesli = ustYuzRengi(cimenDokusu(cimen), GUNDUZ_ISIGI, k.egim, false);
        const QVector3D golgeli = ustYuzRengi(cimenDokusu(cimen), GUNDUZ_ISIGI, k.egim, true);
        const auto parlak = [](QVector3D r) { return 0.299 * r.x() + 0.587 * r.y() + 0.114 * r.z(); };
        QVERIFY2(parlak(golgeli) <= 0.75 * parlak(gunesli),
                 qPrintable(u"gölgeli çimen %1, güneşli %2"_s.arg(parlak(golgeli)).arg(parlak(gunesli))));

        const int en = adaDoluyor_.width();
        const int boy = adaDoluyor_.height();
        QList<bool> golge(qsizetype(en) * boy, false);
        for (int y = 0; y < boy; ++y)
            for (int x = 0; x < en; ++x)
                golge[qsizetype(y) * en + x] = yakinRenk(adaDoluyor_.pixel(x, y), golgeli, 12);
        const qsizetype kume = enBuyukKume(golge, en, boy);
        QVERIFY2(kume >= 300, qPrintable(u"gölgeli çimen (%1, %2, %3) rengindeki en büyük küme %4 piksel"_s
                                             .arg(golgeli.x())
                                             .arg(golgeli.y())
                                             .arg(golgeli.z())
                                             .arg(kume)));
    }

    // Kuruyan günlerin kumu (çöl maskesi). cok-kuru: maskenin tam kum (≥ 250) tekselleri kendi seviyelerinin üstünde
    // ekrana izdüşürülür; görüşe düşenlerin en az %15'inde piksel güneşli kum üstü rengindedir (renk 5 sütunu, ±12;
    // ağaçlar, otlar ve gölgeler kalanını örter; kumsuz çizimde ~%1). tek-gun (hiç kurumamış, maskesiz): o renkte hiç
    // piksel yok.
    void cizim_col_kum_data()
    {
        QTest::addColumn<QString>("vaka");
        QTest::addColumn<bool>("kumlu");
        QTest::newRow("cok-kuru") << u"cok-kuru"_s << true;
        QTest::newRow("tek-gun") << u"tek-gun"_s << false;
    }

    void cizim_col_kum()
    {
        QFETCH(QString, vaka);
        QFETCH(bool, kumlu);
        const OrmanSahnesi s = sahne(vaka);
        QCOMPARE(s.maske.has_value(), kumlu);
        QString neden;
        const QImage g = ciz(s, false, &neden);
        QVERIFY2(!g.isNull(), qPrintable(neden));
        const KameraSonucu k = kameraKur(s, OrmanGorusu{}, float(BOYUT.width()) / float(BOYUT.height()));
        const QVector3D kum = ustYuzRengi(cimenDokusu(5), GUNDUZ_ISIGI, k.egim, false);
        if (!kumlu) {
            qsizetype sayi = 0;
            for (int y = 0; y < g.height(); ++y)
                for (int x = 0; x < g.width(); ++x)
                    sayi += yakinRenk(g.pixel(x, y), kum, 12) ? 1 : 0;
            QVERIFY2(sayi == 0, qPrintable(u"%1: kum renginde %2 piksel"_s.arg(vaka).arg(sayi)));
            return;
        }
        const KurulukMaskesiVerisi& m = *s.maske;
        qsizetype gorunen = 0;
        qsizetype kumRenginde = 0;
        for (int j = 0; j < m.boy; ++j)
            for (int i = 0; i < m.en; ++i) {
                const qsizetype t = qsizetype(j) * m.en + i;
                const int seviye = quint8(m.seviyeler[t]);
                if (quint8(m.kum[t]) < 250 || seviye < 2)
                    continue;
                // DryMask.levelCode(y) = floor(y·4 + 0,5) + 128: seviyenin tepesi.
                const QVector3D yer(m.minX + (float(i) + 0.5f) * (m.maxX - m.minX) / float(m.en),
                                    float(seviye - 128) / 4.0f,
                                    m.minZ + (float(j) + 0.5f) * (m.maxZ - m.minZ) / float(m.boy));
                const QVector4D c = k.gorunumIzdusum.map(QVector4D(yer, 1.0f));
                const float px = (c.x() / c.w() * 0.5f + 0.5f) * float(g.width());
                const float py = (0.5f - c.y() / c.w() * 0.5f) * float(g.height());
                if (px < 0 || py < 0 || px >= float(g.width()) || py >= float(g.height()))
                    continue;
                ++gorunen;
                kumRenginde += yakinRenk(g.pixel(int(px), int(py)), kum, 12) ? 1 : 0;
            }
        QVERIFY2(gorunen > 100 && double(kumRenginde) >= 0.15 * double(gorunen),
                 qPrintable(u"%1: kum rengi (%2, %3, %4), görüşteki %5 kum tekselinin %6'sı kum renginde"_s.arg(vaka)
                                .arg(kum.x())
                                .arg(kum.y())
                                .arg(kum.z())
                                .arg(gorunen)
                                .arg(kumRenginde)));
    }

    // Aynı öğede: görüş değişince başka, ilk görünüşe dönünce aynı görüntü (yalnız uniform'lar); başka sahne
    // verilince yeniden kurulur (maskesiz sahneden maskeliye dönüş dahil); canlıyken rüzgâr kıpırdatır, durunca durur.
    void degisiklikler()
    {
        const auto ada = paylas(sahne(u"ada-doluyor"_s));
        CizimPenceresi p(ada, false);
        QString neden;
        QVERIFY2(p.ac(&neden), qPrintable(neden));
        const QImage ilk = p.al(&neden);
        QVERIFY2(!ilk.isNull(), qPrintable(neden));
        QCOMPARE(ilk, adaDoluyor_);

        p.oge->setYaw(90);
        p.oge->setYakinlik(1.5);
        QVERIFY(p.al(&neden) != ilk);
        p.oge->ilkGorunus();
        QCOMPARE(p.al(&neden), ilk);

        p.oge->setSahne(QVariant::fromValue(OrmanSahnesiKutusu{paylas(sahne(u"tek-gun"_s))}));
        const QImage baska = p.al(&neden);
        QVERIFY2(!baska.isNull(), qPrintable(neden));
        QVERIFY(baska != ilk);
        p.oge->setSahne(QVariant::fromValue(OrmanSahnesiKutusu{ada}));
        QCOMPARE(p.al(&neden), ilk);

        p.oge->setCanli(true);
        QTest::qWait(300);
        QVERIFY(p.al(&neden) != ilk);
        p.oge->setCanli(false);
        const QImage durgun = p.al(&neden);
        QTest::qWait(100);
        QCOMPARE(p.al(&neden), durgun);
        QVERIFY(p.oge->cizilebilir());
    }

    // Pencerenin QRhi'si varken çizicinin kaynakları kurulamazsa: öğe çizilebilir değil olur, bunu bir kez bildirir
    // ve boş (saydam) çizer.
    void kaynak_hatasi()
    {
        struct Geri {
            ~Geri() { OrmanCizici::kaynakHatasiDenemesi = false; }
        } geri;
        OrmanCizici::kaynakHatasiDenemesi = true;
        CizimPenceresi p(paylas(sahne(u"ada-doluyor"_s)), false);
        QVERIFY(p.oge->cizilebilir());
        QSignalSpy bildirim(p.oge, &OrmanOgesi::cizilebilirDegisti);
        QString neden;
        QVERIFY2(p.ac(&neden), qPrintable(neden));   // pencere RHI'li
        QTRY_VERIFY(!p.oge->cizilebilir());
        QCOMPARE(bildirim.count(), 1);
        const QImage g = p.pencere.grabWindow().convertToFormat(QImage::Format_RGB32);
        QVERIFY(!g.isNull());
        QVERIFY(zeminMi(g.pixel(g.width() / 2, g.height() / 2)));
        QCOMPARE(bildirim.count(), 1);   // her karede yeniden bildirilmez
    }

    // Gece ışığı (ton #C9D2E8) aynı sahneyi gündüzden karanlık çizer.
    void gece_tonu()
    {
        QString neden;
        const QImage gece = ciz(sahne(u"ada-doluyor"_s), true, &neden);
        QVERIFY2(!gece.isNull(), qPrintable(neden));
        const double gunduzOrtalama = ortalamaParlaklik(adaDoluyor_);
        const double geceOrtalama = ortalamaParlaklik(gece);
        QVERIFY2(geceOrtalama < gunduzOrtalama,
                 qPrintable(u"gece %1, gündüz %2"_s.arg(geceOrtalama).arg(gunduzOrtalama)));
    }
};

QTEST_MAIN(TstOrmanCizim)
#include "tst_orman_cizim.moc"
