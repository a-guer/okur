#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>

#include "cekirdek/orman/DunyaPlani.h"
#include "cekirdek/orman/Levha.h"
#include "cekirdek/orman/ParcaArazi.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

constexpr int PLAN_SAYISI = 4;
constexpr int PARCA_SAYISI = 12;

QJsonObject planOku(int n)
{
    return fiksturOku(u"plan-%1.json.qz"_s.arg(n)).object();
}

// BENIOKU "Levha": [model, width, depth, height, centerX, centerZ, baseY, yaw, top].
QString levhaMetni(const Levha& l)
{
    const QJsonArray a{l.model(),          l.en,
                       l.derinlik,         l.yukseklik,
                       fMetin(l.merkezX),  fMetin(l.merkezZ),
                       fMetin(l.tabanY),   fMetin(l.yaw()),
                       fMetin(l.tepe())};
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}

QString jsonMetni(const QJsonValue& v)
{
    return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
}

// Levha listeleri sırasıyla aynı mı; ilk farkı bildirir (QFAIL; çağıran currentTestFailed'e bakar).
void ayniLevhalar(const QList<Levha>& bulunan, const QJsonArray& beklenen, const QString& yer)
{
    QVERIFY2(bulunan.size() == beklenen.size(), qPrintable(u"%1 levha sayısı: beklenen %2, bulunan %3"_s.arg(
                                                    yer).arg(beklenen.size()).arg(bulunan.size())));
    for (qsizetype i = 0; i < bulunan.size(); ++i) {
        const QString b = levhaMetni(bulunan[i]);
        const QString e = jsonMetni(beklenen[i]);
        QVERIFY2(b == e, qPrintable(u"%1 levha %2: beklenen %3, bulunan %4"_s.arg(yer).arg(i).arg(e, b)));
    }
}

// Kotlin underside girdisi: ilk parcaSayisi parçanın taban levhaları (baseY == -4), dünya koordinatında, parça
// sırasıyla.
QList<Levha> tabanLevhalari(DunyaPlani& plan, int parcaSayisi = PARCA_SAYISI)
{
    QList<Levha> taban;
    for (int no = 0; no < parcaSayisi; ++no) {
        const PlanParcasi& p = plan.parca(no);
        for (const Levha& l : p.arazi.levhalar) {
            if (l.tabanY != -static_cast<float>(ParcaArazi::TABAN_YUKSEKLIGI))
                continue;
            Levha d = l;
            d.merkezX = l.merkezX + p.offX;
            d.merkezZ = l.merkezZ + p.offZ;
            taban.append(d);
        }
    }
    return taban;
}

} // namespace

// Yer şekli: Kotlin Slab, PieceTerrain, WorldPlan'ın çevirisi altın plan-<n>.json.qz'e karşı (MasaustuAltinDokumTest).
class TstOrmanArazi : public QObject {
    Q_OBJECT
private slots:
    void levha_anlambilimi()
    {
        const Levha genis{8, 4, 2, 1.0f, -3.0f, -4.0f};
        QCOMPARE(genis.model(), u"Hill_8x4x2"_s);
        QCOMPARE(fMetin(genis.yaw()), u"f:00000000"_s);
        QCOMPARE(genis.tepe(), -2.0f);
        QCOMPARE(genis.minX(), -3.0f);
        QCOMPARE(genis.maxX(), 5.0f);
        QCOMPARE(genis.minZ(), -5.0f);
        QCOMPARE(genis.maxZ(), -1.0f);
        const Levha derin{4, 8, 2, 0.0f, 0.0f, 0.0f};
        QCOMPARE(derin.model(), u"Hill_8x4x2"_s); // uzun kenar önce
        QCOMPARE(fMetin(derin.yaw()), u"f:3fc90fdb"_s); // (PI / 2).toFloat()

        // covers: kenarlar dahil; iceri her yandan daraltır (eksi: genişletir).
        QVERIFY(genis.ortuyor(-3.0f, -5.0f));
        QVERIFY(genis.ortuyor(5.0f, -1.0f));
        QVERIFY(!genis.ortuyor(5.01f, -1.0f));
        QVERIFY(!genis.ortuyor(-3.0f, -5.0f, 0.5f));
        QVERIFY(genis.ortuyor(-2.5f, -4.5f, 0.5f));
        QVERIFY(genis.ortuyor(-3.25f, -5.25f, -LEVHA_DUDAGI));

        // overlaps: yalnız pozitif alan; değen kenarlar sayılmaz.
        const Levha sag{4, 4, 2, 7.0f, -3.0f, 0.0f}; // x 5..9: genis'e değer
        QVERIFY(!genis.cakisiyor(sag));
        QVERIFY(!sag.cakisiyor(genis));
        const Levha ic{4, 4, 2, 6.9f, -3.0f, 0.0f};
        QVERIFY(genis.cakisiyor(ic));
        QVERIFY(ic.cakisiyor(genis));

        // NatureTerrain: dudaklı sınırlar, ayrı tepeler küçükten büyüğe.
        const DogaArazisi arazi(QList<Levha>{genis, derin, sag});
        QCOMPARE(arazi.minX, -3.25f);
        QCOMPARE(arazi.maxX, 9.25f);
        QCOMPARE(arazi.minZ, -5.25f);
        QCOMPARE(arazi.maxZ, 4.25f);
        QCOMPARE(arazi.tepeSeviyeleri, (QList<float>{-2.0f, 2.0f}));
    }

    void plan_seviyeleri_altin_data()
    {
        QTest::addColumn<int>("n");
        for (int n = 0; n < PLAN_SAYISI; ++n)
            QTest::addRow("plan-%d", n) << n;
    }

    // WorldPlan.levels(-40, -40, 81, 81) aynı; level(x, z) hücre hücre de aynı (seyrek örnek).
    void plan_seviyeleri_altin()
    {
        QFETCH(int, n);
        const QJsonObject o = planOku(n);
        const DunyaPlani plan(o[u"seed"].toString().toLongLong());
        const QJsonObject p = o[u"window"].toObject();
        const int x0 = p[u"x0"].toInt(), z0 = p[u"z0"].toInt(), en = p[u"width"].toInt(), boy = p[u"height"].toInt();
        const QJsonArray beklenen = o[u"levels"].toArray();
        QCOMPARE(beklenen.size(), en * boy);
        const QList<int> bulunan = plan.seviyeler(x0, z0, en, boy);
        QCOMPARE(bulunan.size(), en * boy);
        bool yuksekVar = false;
        for (int t = 0; t < en * boy; ++t) {
            QVERIFY2(bulunan[t] == beklenen[t].toInt(),
                     qPrintable(u"hücre (%1, %2): beklenen %3, bulunan %4"_s.arg(x0 + t % en).arg(z0 + t / en).arg(
                         beklenen[t].toInt()).arg(bulunan[t])));
            yuksekVar |= bulunan[t] >= 1;
        }
        QVERIFY(yuksekVar);
        for (int t = 0; t < en * boy; t += 37)
            QCOMPARE(plan.seviye(x0 + t % en, z0 + t / en), beklenen[t].toInt());
    }

    void parca_hucreleri_altin_data() { plan_seviyeleri_altin_data(); }

    // pieceOf penceresi, node, cells (z dış, x iç) ve centre aynı.
    void parca_hucreleri_altin()
    {
        QFETCH(int, n);
        const QJsonObject o = planOku(n);
        DunyaPlani plan(o[u"seed"].toString().toLongLong());
        for (const QJsonValue& pv : o[u"pieces"].toArray()) {
            const QJsonObject p = pv.toObject();
            const int no = p[u"index"].toInt();
            const QJsonArray dugum = p[u"node"].toArray();
            QCOMPARE(plan.dugum(no), QPoint(dugum[0].toInt(), dugum[1].toInt()));
            const QPointF m = plan.merkez(no);
            QCOMPARE(fMetin(float(m.x())), p[u"centre"].toArray()[0].toString());
            QCOMPARE(fMetin(float(m.y())), p[u"centre"].toArray()[1].toString());
            const QList<QPoint> hucreler = plan.hucreler(no);
            const QJsonArray beklenen = p[u"cells"].toArray();
            QCOMPARE(hucreler.size(), beklenen.size());
            for (qsizetype i = 0; i < hucreler.size(); ++i) {
                const QJsonArray h = beklenen[i].toArray();
                QCOMPARE(hucreler[i], QPoint(h[0].toInt(), h[1].toInt()));
            }
        }
        const QJsonObject p = o[u"window"].toObject();
        const int x0 = p[u"x0"].toInt(), z0 = p[u"z0"].toInt(), en = p[u"width"].toInt(), boy = p[u"height"].toInt();
        const QJsonArray parcaNo = o[u"pieceOf"].toArray();
        for (int t = 0; t < en * boy; ++t) {
            const int bulunan = plan.parcaNo(x0 + t % en, z0 + t / en);
            QVERIFY2(bulunan == parcaNo[t].toInt(),
                     qPrintable(u"hücre (%1, %2) parçası: beklenen %3, bulunan %4"_s.arg(x0 + t % en).arg(
                         z0 + t / en).arg(parcaNo[t].toInt()).arg(bulunan)));
        }
    }

    void parca_levhalari_altin_data() { plan_seviyeleri_altin_data(); }

    // piece(i): offset, centre, sınırlar ve levhalar (sıra dahil) aynı. Parçalar sondan başa kurulur: plan okuma
    // sırasından bağımsızdır.
    void parca_levhalari_altin()
    {
        QFETCH(int, n);
        const QJsonObject o = planOku(n);
        DunyaPlani plan(o[u"seed"].toString().toLongLong());
        const QJsonArray parcalar = o[u"pieces"].toArray();
        QCOMPARE(parcalar.size(), PARCA_SAYISI);
        for (qsizetype k = parcalar.size() - 1; k >= 0; --k) {
            const QJsonObject p = parcalar[k].toObject();
            const int no = p[u"index"].toInt();
            const PlanParcasi& parca = plan.parca(no);
            QCOMPARE(parca.no, no);
            QVERIFY(&plan.parca(no) == &parca); // bir kez kurulur
            QCOMPARE(fMetin(parca.offX), p[u"offset"].toArray()[0].toString());
            QCOMPARE(fMetin(parca.offZ), p[u"offset"].toArray()[1].toString());
            QCOMPARE(fMetin(parca.merkezX), p[u"centre"].toArray()[0].toString());
            QCOMPARE(fMetin(parca.merkezZ), p[u"centre"].toArray()[1].toString());
            const QJsonArray sinir = p[u"bounds"].toArray();
            QCOMPARE(fMetin(parca.arazi.minX), sinir[0].toString());
            QCOMPARE(fMetin(parca.arazi.maxX), sinir[1].toString());
            QCOMPARE(fMetin(parca.arazi.minZ), sinir[2].toString());
            QCOMPARE(fMetin(parca.arazi.maxZ), sinir[3].toString());
            ayniLevhalar(parca.arazi.levhalar, p[u"slabs"].toArray(), u"parça %1"_s.arg(no));
            if (QTest::currentTestFailed())
                return;
        }
    }

    void alt_yuz_altin_data() { plan_seviyeleri_altin_data(); }

    // PieceTerrain.underside(12 parçanın taban levhaları, dünya koordinatında) aynı, sıra dahil.
    void alt_yuz_altin()
    {
        QFETCH(int, n);
        const QJsonObject o = planOku(n);
        DunyaPlani plan(o[u"seed"].toString().toLongLong());
        const QList<Levha> taban = tabanLevhalari(plan);
        QVERIFY(!taban.isEmpty());
        ayniLevhalar(ParcaArazi::altYuz(taban), o[u"underside"].toArray(), u"alt yüz"_s);
        QVERIFY(ParcaArazi::altYuz({}).isEmpty());
    }

    void arama_butcesi_data() { plan_seviyeleri_altin_data(); }

    // PieceTerrain.search 20 000 adımda keser ve o ana dek bulduğu en iyi örtüyü döndürür. İlk k parçanın birleşik alt
    // yüzlerinden (k = 1..12) bazılarının dolgusu bütçeye takılır; bazıları daha çok adımla başka sonuç verirdi
    // (plan-2'de k = 6: 20 915. adımda iyileşir; plan-0/1/3'te k = 5: 14 609. adımda): Kotlin'le aynı olmaları bütçeyi
    // 14 609..20 914 aralığına sabitler. Parçaların kendi dolguları bütçe içinde biter.
    void arama_butcesi()
    {
        QFETCH(int, n);
        const QJsonObject o = planOku(n);
        DunyaPlani plan(o[u"seed"].toString().toLongLong());
        const QJsonArray altYuzler = o[u"undersides"].toArray();
        QCOMPARE(altYuzler.size(), PARCA_SAYISI - 1);
        int takilan = 0;
        for (int k = 1; k <= PARCA_SAYISI; ++k) {
            ParcaArazi::AramaSayaci sayac;
            const QList<Levha> altYuz = ParcaArazi::altYuz(tabanLevhalari(plan, k), &sayac);
            QCOMPARE(sayac.aramalar, ParcaArazi::KUSAKLAR);
            if (k == PARCA_SAYISI)
                QCOMPARE(sayac.butceyeTakilan, 2);
            takilan += sayac.butceyeTakilan;
            ayniLevhalar(altYuz, k < PARCA_SAYISI ? altYuzler[k - 1].toArray() : o[u"underside"].toArray(),
                         u"ilk %1 parçanın alt yüzü"_s.arg(k));
            if (QTest::currentTestFailed())
                return;
        }
        QVERIFY(takilan > 2);

        // Parçaların kendi dolguları: piece()'ın girdisi (düğümün karesi ve dilleri: KENAR + 2·CIKINTI hücre kare kutu).
        constexpr int K = DunyaPlani::KENAR + 2 * DunyaPlani::CIKINTI;
        for (int no = 0; no < PARCA_SAYISI; ++no) {
            const PlanParcasi& p = plan.parca(no);
            const QPoint d = plan.dugum(no);
            const int x0 = d.x() * DunyaPlani::KENAR - DunyaPlani::KENAR / 2 - DunyaPlani::CIKINTI;
            const int z0 = d.y() * DunyaPlani::KENAR - DunyaPlani::KENAR / 2 - DunyaPlani::CIKINTI;
            QList<bool> ic(K * K);
            for (int t = 0; t < K * K; ++t)
                ic[t] = plan.parcaNo(x0 + t % K, z0 + t / K) == no;
            ParcaArazi::AramaSayaci sayac;
            const DogaArazisi arazi =
                ParcaArazi::kur(x0, z0, K, K, ic, plan.seviyeler(x0, z0, K, K), p.offX, p.offZ, &sayac);
            QCOMPARE(sayac.aramalar, 3); // taban, seviye 1, seviye 2
            QCOMPARE(sayac.butceyeTakilan, 0);
            QCOMPARE(arazi.levhalar.size(), p.arazi.levhalar.size());
            for (qsizetype i = 0; i < arazi.levhalar.size(); ++i)
                QCOMPARE(levhaMetni(arazi.levhalar[i]), levhaMetni(p.arazi.levhalar[i]));
        }
    }

    void yukselti_merkezi_data() { plan_seviyeleri_altin_data(); }

    // raisedCentre: pencerenin içinde kalan (kenarına değmeyen) her yükselti bileşeninin ortası, altın seviyelerden
    // bağımsız hesapla aynı; bileşenin her hücresi aynı ortayı verir.
    void yukselti_merkezi()
    {
        QFETCH(int, n);
        const QJsonObject o = planOku(n);
        DunyaPlani plan(o[u"seed"].toString().toLongLong());
        const QJsonObject p = o[u"window"].toObject();
        const int x0 = p[u"x0"].toInt(), z0 = p[u"z0"].toInt(), en = p[u"width"].toInt(), boy = p[u"height"].toInt();
        const QJsonArray seviyeler = o[u"levels"].toArray();
        int sinanan = 0;
        for (int seviye = 1; seviye <= 2; ++seviye) {
            QList<bool> gorulen(en * boy, false);
            for (int bas = 0; bas < en * boy; ++bas) {
                if (gorulen[bas] || seviyeler[bas].toInt() < seviye)
                    continue;
                QList<int> parca{bas};
                gorulen[bas] = true;
                bool kenar = false;
                for (qsizetype k = 0; k < parca.size(); ++k) {
                    const int a = parca[k] % en, b = parca[k] / en;
                    kenar |= a == 0 || b == 0 || a == en - 1 || b == boy - 1;
                    const int komsu[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& d : komsu) {
                        const int u = a + d[0], v = b + d[1];
                        if (u < 0 || v < 0 || u >= en || v >= boy)
                            continue;
                        const int t = v * en + u;
                        if (!gorulen[t] && seviyeler[t].toInt() >= seviye) {
                            gorulen[t] = true;
                            parca.append(t);
                        }
                    }
                }
                if (kenar)
                    continue;
                double sx = 0, sz = 0;
                for (int t : parca) {
                    sx += x0 + t % en;
                    sz += z0 + t / en;
                }
                const auto beklenenX = float((sx / parca.size()) * 2 + 1);
                const auto beklenenZ = float((sz / parca.size()) * 2 + 1);
                for (qsizetype k = 0; k < parca.size(); k += 5) {
                    const auto m = plan.yukseltiMerkezi(seviye, x0 + parca[k] % en, z0 + parca[k] / en);
                    QCOMPARE(fMetin(m.first), fMetin(beklenenX));
                    QCOMPARE(fMetin(m.second), fMetin(beklenenZ));
                }
                ++sinanan;
            }
        }
        QVERIFY(sinanan > 0);
    }
};

QTEST_GUILESS_MAIN(TstOrmanArazi)
#include "tst_orman_arazi.moc"
