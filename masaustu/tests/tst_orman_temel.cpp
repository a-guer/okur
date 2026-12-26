#include <QtTest>

#include <QJsonArray>

#include <bit>
#include <cmath>
#include <limits>

#include "cekirdek/orman/Fdlibm.h"
#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/SahneTurleri.h"
#include "cekirdek/orman/SplitMix.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

// Orman üreticisinin temelleri: Kotlin SplitMix, Java StrictMath sin/cos (fdlibm 5.3) ve Java/Kotlin anlambilimi
// yardımcıları, altın fikstür temel.json.qz'e karşı (MasaustuAltinDokumTest); sahne okuyucu ve özet sahne-*.json.qz'e.
class TstOrmanTemel : public QObject {
    Q_OBJECT
private slots:
    void splitmix_altin()
    {
        const QJsonArray tohumlar = fiksturOku(u"temel.json.qz"_s)[u"splitmix"].toArray();
        QCOMPARE(tohumlar.size(), 6);
        for (const QJsonValue& t : tohumlar) {
            const QJsonObject o = t.toObject();
            const qint64 tohum = o[u"seed"].toString().toLongLong();
            {
                SplitMix r(tohum);
                for (const QJsonValue& d : o[u"nextLong"].toArray())
                    QCOMPARE(r.nextLong(), d.toString().toLongLong());
            }
            for (const QJsonValue& n : o[u"nextInt"].toArray()) {
                SplitMix r(tohum);
                const int ust = n[u"n"].toInt();
                for (const QJsonValue& d : n[u"values"].toArray())
                    QCOMPARE(r.nextInt(ust), d.toInt());
            }
            {
                const QJsonObject aralik = o[u"nextIntRange"].toObject();
                SplitMix r(tohum);
                for (const QJsonValue& d : aralik[u"values"].toArray())
                    QCOMPARE(r.nextInt(aralik[u"from"].toInt(), aralik[u"until"].toInt()), d.toInt());
            }
            {
                SplitMix r(tohum);
                for (const QJsonValue& d : o[u"nextFloat"].toArray())
                    QCOMPARE(fMetin(r.nextFloat()), d.toString());
            }
        }
    }

    void fdlibm_altin()
    {
        const QJsonArray girdiler = fiksturOku(u"temel.json.qz"_s)[u"fdlibm"].toArray();
        QCOMPARE(girdiler.size(), 4000);
        for (const QJsonValue& g : girdiler) {
            const QJsonArray a = g.toArray();
            const double x = fD(a[0]);
            const QString sinus = dMetin(fdlibm::sin(x));
            const QString kosinus = dMetin(fdlibm::cos(x));
            QVERIFY2(sinus == a[1].toString(), qPrintable(u"sin(%1 = %2): beklenen %3, bulunan %4"_s.arg(
                                                   a[0].toString()).arg(x, 0, 'g', 17).arg(a[1].toString(), sinus)));
            QVERIFY2(kosinus == a[2].toString(), qPrintable(u"cos(%1 = %2): beklenen %3, bulunan %4"_s.arg(
                                                     a[0].toString()).arg(x, 0, 'g', 17).arg(a[2].toString(), kosinus)));
        }
    }

    void java_anlambilimi()
    {
        // Math.round(float): yarım yukarı (pozitif sonsuza), NaN 0, taşma doyurur.
        QCOMPARE(roundF(-0.5f), 0);
        QCOMPARE(roundF(0.5f), 1);
        QCOMPARE(roundF(-2.5f), -2);
        QCOMPARE(roundF(2.5f), 3);
        QCOMPARE(roundF(-1.5f), -1);
        QCOMPARE(roundF(0.49999997f), 0);
        QCOMPARE(roundF(std::numeric_limits<float>::quiet_NaN()), 0);
        QCOMPARE(roundF(3e9f), std::numeric_limits<int>::max());
        QCOMPARE(roundF(-3e9f), std::numeric_limits<int>::min());

        // Math.min/max(float): NaN yayar, -0 < +0.
        const float nan = std::numeric_limits<float>::quiet_NaN();
        QVERIFY(std::signbit(minF(-0.0f, 0.0f)));
        QVERIFY(std::signbit(minF(0.0f, -0.0f)));
        QVERIFY(!std::signbit(maxF(-0.0f, 0.0f)));
        QVERIFY(!std::signbit(maxF(0.0f, -0.0f)));
        QVERIFY(std::isnan(minF(nan, 1.0f)));
        QVERIFY(std::isnan(minF(1.0f, nan)));
        QVERIFY(std::isnan(maxF(nan, 1.0f)));
        QVERIFY(std::isnan(maxF(1.0f, nan)));
        QCOMPARE(minF(2.0f, 1.0f), 1.0f);
        QCOMPARE(maxF(2.0f, 1.0f), 2.0f);

        // Math.floorMod: sonuç bölenin işaretini alır.
        QCOMPARE(floorMod(-7, 3), 2);
        QCOMPARE(floorMod(7, -3), -2);
        QCOMPARE(floorMod(-7, -3), -1);
        QCOMPARE(floorMod(6, 3), 0);
        QCOMPARE(floorMod(std::numeric_limits<int>::min(), -1), 0);
        QCOMPARE(floorMod(qint64(-7), qint64(3)), qint64(2));
        QCOMPARE(floorMod(std::numeric_limits<qint64>::min(), qint64(-1)), qint64(0));

        // Float.compare: -0 < +0, NaN en büyük ve kendine eşit.
        QVERIFY(compareF(-0.0f, 0.0f) < 0);
        QVERIFY(compareF(0.0f, -0.0f) > 0);
        QCOMPARE(compareF(1.0f, 1.0f), 0);
        QVERIFY(compareF(nan, std::numeric_limits<float>::infinity()) > 0);
        QCOMPARE(compareF(nan, -nan), 0);

        // Kotlin coerceIn: sınırlar dahil, NaN olduğu gibi kalır.
        QCOMPARE(coerceIn(1.5f, 0.0f, 1.0f), 1.0f);
        QCOMPARE(coerceIn(-0.5f, 0.0f, 1.0f), 0.0f);
        QCOMPARE(coerceIn(0.25f, 0.0f, 1.0f), 0.25f);
        QVERIFY(std::isnan(coerceIn(nan, 0.0f, 1.0f)));

        // Kotlin sortedBy: kararlı; eşit anahtarlar giriş sırasını korur.
        struct Oge {
            float anahtar;
            int sira;
        };
        QList<Oge> ogeler{{2.0f, 0}, {1.0f, 1}, {2.0f, 2}, {0.0f, 3}, {1.0f, 4}, {-0.0f, 5}, {2.0f, 6}, {1.0f, 7}};
        kararliSirala(ogeler, [](const Oge& o) { return o.anahtar; });
        QList<int> siralar;
        for (const Oge& o : ogeler)
            siralar.append(o.sira);
        QCOMPARE(siralar, (QList<int>{5, 3, 1, 4, 7, 0, 2, 6})); // -0 < +0 (Float.compareTo)
        // Çok anahtarlı (compareBy({a}, {b})): çift anahtar sözlük sırasıyla.
        QList<QPair<int, bool>> ciftler{{2, true}, {1, false}, {2, false}, {1, true}};
        kararliSirala(ciftler, [](const QPair<int, bool>& c) { return std::pair(c.first, !c.second); });
        QCOMPARE(ciftler, (QList<QPair<int, bool>>{{1, true}, {1, false}, {2, true}, {2, false}}));

        // Kotlin sortedByDescending: kararlı; eşit anahtarlar giriş sırasında kalır (ters çevrilmez).
        QList<Oge> azalan{{2.0f, 0}, {1.0f, 1}, {2.0f, 2}, {0.0f, 3}, {1.0f, 4}, {-0.0f, 5}, {2.0f, 6}, {1.0f, 7}};
        kararliTersSirala(azalan, [](const Oge& o) { return o.anahtar; });
        siralar.clear();
        for (const Oge& o : azalan)
            siralar.append(o.sira);
        QCOMPARE(siralar, (QList<int>{0, 2, 6, 1, 4, 7, 3, 5})); // +0 > -0; eşitler 0,2,6 ve 1,4,7 sırasında

        // Ortak sayı yardımcıları (Java.cpp): Kotlin sqrt(Float), Long çarpımı ve sola kaydırma taşmada sarar.
        QCOMPARE(kok(2.0f), 1.41421354f);
        QCOMPARE(std::bit_cast<quint32>(kok(-0.0f)), 0x80000000u);
        QCOMPARE(carp(std::numeric_limits<qint64>::max(), qint64(2)), qint64(-2));
        QCOMPARE(carp(qint64(20458), -0x61c8864680b583ebLL), qint64(quint64(20458) * quint64(-0x61c8864680b583ebLL)));
        QCOMPARE(solaKaydir(qint64(3), 62), std::numeric_limits<qint64>::min() + (qint64(1) << 62));

        // minByOrNull/maxByOrNull: eşitlikte ilk; boş listede -1.
        const QList<float> degerler{3.0f, 1.0f, 4.0f, 1.0f, 4.0f};
        const auto ozdes = [](float f) { return f; };
        QCOMPARE(ilkMin(degerler, ozdes), 1);
        QCOMPARE(ilkMax(degerler, ozdes), 2);
        QCOMPARE(ilkMin(QList<float>{}, ozdes), -1);
        QCOMPARE(ilkMax(QList<float>{}, ozdes), -1);
    }

    void sahne_okuyucu_ozeti_altin_data()
    {
        QTest::addColumn<QString>("dosya");
        QTest::addColumn<QString>("anahtar");
        for (const char* vaka : {"bos", "tek-gun", "ada-doluyor", "cok-kuru", "ayni-tarih", "uzun-260", "bugunlu"}) {
            for (const char* anahtar : {"island", "world", "sapling", "saplingLook"})
                QTest::addRow("%s/%s", vaka, anahtar) << u"sahne-%1.json.qz"_s.arg(QLatin1String(vaka))
                                                      << QString::fromLatin1(anahtar);
        }
    }

    // Fikstür sahnesi OrmanSahnesi'ne okunup özetlenince Kotlin'in sha256'sını verir (okuyucu ve özet düzeni doğru),
    // kendisiyle karşılaştırılınca fark yoktur.
    void sahne_okuyucu_ozeti_altin()
    {
        QFETCH(QString, dosya);
        QFETCH(QString, anahtar);
        const QJsonObject beklenen = fiksturOku(dosya)[anahtar].toObject();
        QVERIFY(!beklenen.isEmpty());
        const OrmanSahnesi sahne = sahneOku(beklenen);
        QCOMPARE(sahne.ornekler.size(), beklenen[u"instances"].toArray().size());
        QCOMPARE(sahneOzetiMetni(sahne), beklenen[u"sha256"].toString());
        QCOMPARE(sahneFarki(sahne, beklenen), QString());
        ayniSahne(sahne, beklenen);
    }

    void sahne_farki_ilk_farki_bildirir()
    {
        const QJsonObject beklenen = fiksturOku(u"sahne-bugunlu.json.qz"_s)[u"island"].toObject();
        const OrmanSahnesi asil = sahneOku(beklenen);
        QVERIFY(asil.ornekler.size() > 40);
        QVERIFY(!asil.kapaklar.isEmpty());
        QVERIFY(asil.maske.has_value());

        OrmanSahnesi s = asil;
        const float eski = s.ornekler[40].yaw;
        s.ornekler[40].yaw = std::nextafter(eski, 100.0f);
        s.ornekler[41].x += 1.0f; // ilk fark bildirilir
        QCOMPARE(sahneFarki(s, beklenen), u"örnek 40 alan yaw: beklenen %1, bulunan %2"_s.arg(
                                              fMetin(eski).mid(2), fMetin(s.ornekler[40].yaw).mid(2)));

        s = asil;
        s.cerceve.removeLast();
        QCOMPARE(sahneFarki(s, beklenen),
                 u"çerçeve sayısı: beklenen %1, bulunan %2"_s.arg(asil.cerceve.size()).arg(s.cerceve.size()));

        s = asil;
        s.kapaklar[0].indeksler[5] += 1;
        QCOMPARE(sahneFarki(s, beklenen), u"kapak 0 alan indeksler[5]: beklenen %1, bulunan %2"_s.arg(
                                              asil.kapaklar[0].indeksler[5]).arg(s.kapaklar[0].indeksler[5]));

        s = asil;
        s.maske->seviyeler[7] = char(s.maske->seviyeler[7] ^ 1);
        QVERIFY(sahneFarki(s, beklenen).startsWith(u"maske alan seviyeler[7]: "_s));

        s = asil;
        s.maxY = -s.maxY;
        QVERIFY(sahneFarki(s, beklenen).startsWith(u"sınırlar alan maxY: "_s));
    }
};

QTEST_GUILESS_MAIN(TstOrmanTemel)
#include "tst_orman_temel.moc"
