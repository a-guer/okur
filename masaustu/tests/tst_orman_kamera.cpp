#include <QtTest>

#include <QJsonArray>
#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "arayuz/orman/OrmanKamerasi.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

constexpr double GORELI_TOLERANS = 1e-5;

// Göreli fark: |a - b| ≤ 1e-5 · max(|b|, olcek). Matrislerde ve vektörlerde olcek bütün beklenen değerlerin en büyük
// mutlağıdır (0 olan öğeler o ölçekle karşılaştırılır), tek sayılarda |b|.
bool yakin(double a, double b, double olcek)
{
    return std::abs(a - b) <= GORELI_TOLERANS * std::max(std::abs(b), olcek);
}

QString diziFarki(const QString& ad, const float* bulunan, const QJsonArray& beklenen)
{
    double olcek = 0;
    for (const QJsonValue& d : beklenen)
        olcek = std::max(olcek, std::abs(double(fF(d))));
    for (qsizetype i = 0; i < beklenen.size(); ++i) {
        const float b = fF(beklenen[i]);
        if (!yakin(bulunan[i], b, olcek))
            return u"%1[%2]: beklenen %3, bulunan %4"_s.arg(ad).arg(i).arg(double(b), 0, 'g', 9).arg(double(bulunan[i]), 0,
                                                                                                    'g', 9);
    }
    return {};
}

QString sayiFarki(const QString& ad, float bulunan, const QJsonValue& beklenen)
{
    const float b = fF(beklenen);
    if (!yakin(bulunan, b, 0))
        return u"%1: beklenen %2, bulunan %3"_s.arg(ad).arg(double(b), 0, 'g', 9).arg(double(bulunan), 0, 'g', 9);
    return {};
}

} // namespace

// Orman kamerası (ForestViewpoint.camera + ForestCamera + ForestRenderer.lightMatrices): kamera.json.qz'in 12 görüşü
// (MasaustuAltinDokumTest; ada, dünya, fidan sahneleri, üç en/boy oranı) matrisleri 1e-5 göreli toleransla.
class TstOrmanKamera : public QObject {
    Q_OBJECT
private slots:
    void kamera_altin()
    {
        const QJsonObject f = fiksturOku(u"kamera.json.qz"_s).object();
        const QVector3D gunesYonu = GUNDUZ_ISIGI.gunesYonu;
        const QJsonArray yon = f[u"sunDirection"].toArray();
        for (int i = 0; i < 3; ++i)
            QCOMPARE(fMetin(gunesYonu[i]), yon[i].toString());

        const QJsonArray gorusler = f[u"views"].toArray();
        QCOMPARE(gorusler.size(), 12);
        QHash<QString, QJsonObject> dosyalar;
        for (qsizetype g = 0; g < gorusler.size(); ++g) {
            const QJsonObject v = gorusler[g].toObject();
            const QJsonObject sahneYeri = v[u"scene"].toObject();
            const QString dosya = sahneYeri[u"file"].toString();
            if (!dosyalar.contains(dosya))
                dosyalar.insert(dosya, fiksturOku(dosya).object());
            const OrmanSahnesi sahne = sahneOku(dosyalar[dosya][sahneYeri[u"key"].toString()].toObject());

            const QJsonObject bakis = v[u"viewpoint"].toObject();
            OrmanGorusu gorus;
            gorus.yaw = fF(bakis[u"yaw"]);
            gorus.egim = 35.0f + fF(bakis[u"pitch"]);
            gorus.yakinlik = fF(bakis[u"zoom"]);
            gorus.kaydirma = QVector2D(fF(bakis[u"panX"]), fF(bakis[u"panZ"]));
            const KameraSonucu k = kameraKur(sahne, gorus, fF(v[u"aspect"]));

            const QJsonObject kamera = v[u"camera"].toObject();
            const float hedef[3] = {k.hedef.x(), k.hedef.y(), k.hedef.z()};
            const float goz[3] = {k.goz.x(), k.goz.y(), k.goz.z()};
            const float gunes[3] = {k.gunesYonu.x(), k.gunesYonu.y(), k.gunesYonu.z()};
            const QStringList farklar = {
                diziFarki(u"hedef"_s, hedef, kamera[u"target"].toArray()),
                sayiFarki(u"uzaklık"_s, k.uzaklik, kamera[u"distance"]),
                sayiFarki(u"yaw"_s, k.yaw, kamera[u"yaw"]),
                sayiFarki(u"eğim"_s, k.egim, kamera[u"pitch"]),
                sayiFarki(u"ışık dönüşü"_s, k.isikDonusu, kamera[u"lightTurn"]),
                sayiFarki(u"yakın"_s, k.yakin, kamera[u"near"]),
                sayiFarki(u"uzak"_s, k.uzak, kamera[u"far"]),
                diziFarki(u"göz"_s, goz, v[u"eye"].toArray()),
                diziFarki(u"görünüm"_s, k.gorunum.constData(), v[u"view"].toArray()),
                diziFarki(u"izdüşüm"_s, k.izdusum.constData(), v[u"projection"].toArray()),
                diziFarki(u"görünüm·izdüşüm"_s, k.gorunumIzdusum.constData(), v[u"viewProjection"].toArray()),
                diziFarki(u"güneş yönü"_s, gunes, v[u"sun"].toArray()),
                sayiFarki(u"güneş yarıçapı"_s, k.gunesYaricapi, v[u"sunRadius"]),
                diziFarki(u"güneş matrisi"_s, k.gunes.constData(), v[u"sunMatrix"].toArray()),
            };
            for (const QString& fark : farklar)
                if (!fark.isEmpty())
                    QFAIL(qPrintable(u"görüş %1 (%2/%3): %4"_s.arg(g).arg(dosya, sahneYeri[u"key"].toString(), fark)));
        }
    }

    // Eğim 15–70'e, yakınlık 0,8–6'ya kırpılır (Kotlin coerceIn; yakınlık sınırı masaüstü etkileşiminindir).
    void sinirlar()
    {
        const OrmanSahnesi sahne = sahneOku(fiksturOku(u"sahne-bugunlu.json.qz"_s).object()[u"island"].toObject());
        OrmanGorusu dik;
        dik.egim = 90;
        OrmanGorusu yetmis;
        yetmis.egim = 70;
        QCOMPARE(kameraKur(sahne, dik, 1.6f).egim, 70.0f);
        QCOMPARE(kameraKur(sahne, dik, 1.6f).gorunumIzdusum, kameraKur(sahne, yetmis, 1.6f).gorunumIzdusum);
        OrmanGorusu yakin;
        yakin.yakinlik = 100;
        OrmanGorusu alti;
        alti.yakinlik = 6;
        QCOMPARE(kameraKur(sahne, yakin, 1.6f).uzaklik, kameraKur(sahne, alti, 1.6f).uzaklik);
        OrmanGorusu uzak;
        uzak.yakinlik = 0.1f;
        OrmanGorusu sekiz;
        sekiz.yakinlik = 0.8f;
        QCOMPARE(kameraKur(sahne, uzak, 1.6f).uzaklik, kameraKur(sahne, sekiz, 1.6f).uzaklik);
    }

    // Çerçevelenecek model yoksa (boş sahne) Kotlin'in yedek kamerası: hedef 0, uzaklık 10.
    void bos_sahne()
    {
        const KameraSonucu k = kameraKur(OrmanSahnesi{}, OrmanGorusu{}, 1.0f);
        QCOMPARE(k.hedef, QVector3D(0, 0, 0));
        QCOMPARE(k.uzaklik, 10.0f);
    }

    // Sabit yüz (masaüstü etkileşimi: eğim sürüklenirken yüz yeniden seçilmez): yüz ve güneş eğimden bağımsız kalır.
    // Sabitsiz seçim bu sahnede eğimle değişir (anlamlı sınama); seçilen yüz sabit verilince sonuç aynıdır.
    void sabit_yuz()
    {
        const OrmanSahnesi sahne =
            sahneOku(fiksturOku(u"sahne-ada-doluyor.json.qz"_s).object()[u"island"].toObject());
        QSet<float> serbest;
        const KameraSonucu ilk = kameraKur(sahne, OrmanGorusu{}, 1.6f, 110.0f);
        for (int e = 15; e <= 70; e += 5) {
            OrmanGorusu g;
            g.egim = float(e);
            g.yaw = 30;
            const KameraSonucu k = kameraKur(sahne, g, 1.6f);
            serbest.insert(k.yuz);
            QCOMPARE(kameraKur(sahne, g, 1.6f, k.yuz).gorunumIzdusum, k.gorunumIzdusum);
            const KameraSonucu s = kameraKur(sahne, g, 1.6f, 110.0f);
            QCOMPARE(s.yuz, 110.0f);
            QCOMPARE(s.isikDonusu, 65.0f);
            QCOMPARE(s.yaw, 140.0f);
            QCOMPARE(s.gunesYonu, ilk.gunesYonu);
            QCOMPARE(s.gunes, ilk.gunes);
        }
        QVERIFY2(serbest.size() > 1, "bu sahnede serbest yüz eğimle değişmeli");
    }

    // Ekran noktası ↔ hedefin yüksekliğindeki yatay düzlem: gidiş-dönüş, düzlem yüksekliği, ekran ortası hedeftir.
    void zemin_noktasi()
    {
        const OrmanSahnesi sahne =
            sahneOku(fiksturOku(u"sahne-ada-doluyor.json.qz"_s).object()[u"island"].toObject());
        OrmanGorusu g;
        g.yaw = -20;
        g.egim = 50;
        g.yakinlik = 2;
        g.kaydirma = QVector2D(1.5f, -2);
        const KameraSonucu k = kameraKur(sahne, g, 1.6f);
        const auto orta = zeminNoktasi(k, QPointF(0, 0));
        QVERIFY(orta);
        QVERIFY(qAbs(orta->x() - k.hedef.x()) < 1e-3f && qAbs(orta->z() - k.hedef.z()) < 1e-3f);
        for (const QPointF n : {QPointF(-0.8, -0.7), QPointF(0.5, 0.6), QPointF(0.9, -0.2)}) {
            const auto p = zeminNoktasi(k, n);
            QVERIFY(p);
            QVERIFY(qAbs(p->y() - k.hedef.y()) < 1e-3f);
            const QPointF geri = ndcNoktasi(k, *p);
            QVERIFY2(qAbs(geri.x() - n.x()) < 1e-4 && qAbs(geri.y() - n.y()) < 1e-4,
                     qPrintable(u"%1,%2 → %3,%4"_s.arg(n.x()).arg(n.y()).arg(geri.x()).arg(geri.y())));
        }
    }

    // Yerleşim (masaüstü Orman Task 12, tuvalin çerçeve kuralı): kutu hedefe tek ölçekle sığar, merkez hedefin
    // ortasına gelir; çarpan büyütür.
    void yerlesim_matrisi()
    {
        const QSizeF boyut(400, 200);
        const auto piksel = [&](const QMatrix4x4& m, QPointF p) {
            const QVector3D n(float(2 * p.x() / boyut.width() - 1), float(1 - 2 * p.y() / boyut.height()), 0.5f);
            const QVector3D d = m.map(n);
            return QPointF((d.x() + 1) / 2 * boyut.width(), (1 - d.y()) / 2 * boyut.height());
        };
        const auto ayni = [](QPointF a, QPointF b) { return qAbs(a.x() - b.x()) < 1e-3 && qAbs(a.y() - b.y()) < 1e-3; };
        const QRectF kutu(100, 50, 100, 40);
        const QRectF hedef(20, 20, 300, 160);   // s = min(3, 4) = 3; orta (170, 100)
        QMatrix4x4 m = yerlesimMatrisi(kutu, kutu.center(), hedef, 1, boyut);
        QVERIFY(ayni(piksel(m, kutu.center()), hedef.center()));
        QVERIFY(ayni(piksel(m, kutu.topLeft()), QPointF(20, 40)));
        QVERIFY(ayni(piksel(m, kutu.bottomRight()), QPointF(320, 160)));
        QCOMPARE(m.map(QVector3D(0, 0, 0.25f)).z(), 0.25f);   // derinlik aynı
        m = yerlesimMatrisi(kutu, QPointF(110, 60), hedef, 0.5, boyut);
        QVERIFY(ayni(piksel(m, QPointF(110, 60)), hedef.center()));
        QVERIFY(ayni(piksel(m, QPointF(120, 60)), QPointF(185, 100)));
        QVERIFY(yerlesimMatrisi(QRectF(), QPointF(), hedef, 1, boyut).isIdentity());
    }

    // Konu kutusu: çerçeve modellerinin köşeleri ekranda kutunun içinde, kutunun kenarlarına değen köşeler var.
    void konu_kutusu()
    {
        const OrmanSahnesi sahne =
            sahneOku(fiksturOku(u"sahne-ada-doluyor.json.qz"_s).object()[u"island"].toObject());
        const QSizeF boyut(1440, 823);
        const KameraSonucu k = kameraKur(sahne, OrmanGorusu{}, float(boyut.width() / boyut.height()));
        const auto kutu = konuKutusu(k, sahne.cerceve, boyut);
        QVERIFY(kutu);
        QVERIFY(kutu->width() > 100 && kutu->height() > 100);
        // Kameranın kendi çerçevesi (Kotlin framing: 0,04 pay, dikeyde erimin 0,6'sı) kutuyu aşağı yukarı görüntüye
        // sığdırır (kutu dikeyde tam erimle ölçüldüğünden biraz taşabilir).
        QVERIFY2(QRectF(-0.1 * boyut.width(), -0.1 * boyut.height(), 1.2 * boyut.width(), 1.2 * boyut.height()).contains(*kutu),
                 qPrintable(u"%1,%2 %3×%4"_s.arg(kutu->x()).arg(kutu->y()).arg(kutu->width()).arg(kutu->height())));
        QVERIFY(!konuKutusu(k, {}, boyut));
        // Yerleşimden sonra kutu hedefe sığar.
        const QRectF hedef(40, 100, 1440 - 80, 823 - 148);
        KameraSonucu y = k;
        y.gorunumIzdusum = yerlesimMatrisi(*kutu, kutu->center(), hedef, 1, boyut) * k.gorunumIzdusum;
        const auto yeni = konuKutusu(y, sahne.cerceve, boyut);
        QVERIFY(yeni);
        QVERIFY(qAbs(yeni->center().x() - hedef.center().x()) < 0.01 && qAbs(yeni->center().y() - hedef.center().y()) < 0.01);
        QVERIFY(qAbs(yeni->width() - hedef.width()) < 0.01 || qAbs(yeni->height() - hedef.height()) < 0.01);
        QVERIFY(yeni->width() <= hedef.width() + 0.01 && yeni->height() <= hedef.height() + 0.01);
    }
};

QTEST_GUILESS_MAIN(TstOrmanKamera)
#include "tst_orman_kamera.moc"
