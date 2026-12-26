#include <QtTest>

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <cmath>

#include "cekirdek/orman/AdaYerleri.h"
#include "cekirdek/orman/AdaYuzeyi.h"
#include "cekirdek/orman/Biyom.h"
#include "cekirdek/orman/DunyaPlani.h"
#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/Levha.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

// BENIOKU "Vakalar". uzun-1800'de yüzey, çıkıntı ve plaka yok; yerler ve biyom var (114 ada).
const QStringList VAKALAR{u"bos"_s,       u"tek-gun"_s,  u"ada-doluyor"_s, u"cok-kuru"_s,
                          u"ayni-tarih"_s, u"uzun-260"_s, u"bugunlu"_s,     u"uzun-1800"_s};
constexpr int PLAN_SAYISI = 4;

const QJsonObject& adaOku(const QString& vaka)
{
    static QHash<QString, QJsonObject> onbellek;
    auto it = onbellek.find(vaka);
    if (it == onbellek.end())
        it = onbellek.insert(vaka, fiksturOku(u"ada-%1.json.qz"_s.arg(vaka)).object());
    return *it;
}

QString biyomAdi(Biyom b)
{
    switch (b) {
    case Biyom::Yesil: return u"GREEN"_s;
    case Biyom::Turkuaz: return u"TEAL"_s;
    case Biyom::Sonbahar: return u"AUTUMN"_s;
    case Biyom::Cicekli: return u"BLOSSOM"_s;
    }
    return {};
}

QString yonAdi(Yon y)
{
    switch (y) {
    case Yon::Kuzey: return u"NORTH"_s;
    case Yon::Dogu: return u"EAST"_s;
    case Yon::Guney: return u"SOUTH"_s;
    case Yon::Bati: return u"WEST"_s;
    }
    return {};
}

QString aileAdi(AgacAilesi a)
{
    switch (a) {
    case AgacAilesi::Cam: return u"PINE"_s;
    case AgacAilesi::Yuvarlak: return u"ROUND"_s;
    case AgacAilesi::Kubik: return u"BLOCKY"_s;
    case AgacAilesi::Semsiye: return u"UMBRELLA"_s;
    }
    return {};
}

QString jsonMetni(const QJsonArray& a)
{
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}

// BENIOKU "Levha": [model, width, depth, height, centerX, centerZ, baseY, yaw, top] → yerel arazi.
DogaArazisi araziOku(const QJsonObject& ada)
{
    QList<Levha> levhalar;
    for (const QJsonValue& v : ada[u"slabs"].toArray()) {
        const QJsonArray a = v.toArray();
        const Levha l{a[1].toInt(), a[2].toInt(), a[3].toInt(), fF(a[4]), fF(a[5]), fF(a[6])};
        if (l.model() != a[0].toString() || fMetin(l.tepe()) != a[8].toString())
            qFatal("ada levhası okunamadı: %s", qPrintable(jsonMetni(a)));
        levhalar.append(l);
    }
    return DogaArazisi(levhalar);
}

QString yerMetni(const Yer& y)
{
    return jsonMetni(QJsonArray{y.no, fMetin(y.x), fMetin(y.y), fMetin(y.z), y.koru, aileAdi(y.aile)});
}

QJsonArray sayilar(const QList<int>& l)
{
    QJsonArray a;
    for (int i : l)
        a.append(i);
    return a;
}

} // namespace

// Ada: Kotlin IslandSurface, IslandSpots (SpotPlanner, SpotFill) ve Biome'un çevirisi altın ada-<vaka>.json.qz ve
// plan-<n>.json.qz'e karşı (MasaustuAltinDokumTest). Ada girdisi fikstürdeki yerel levhalar, tohum ve ada sırası.
class TstOrmanAda : public QObject {
    Q_OBJECT
private slots:
    void yuzey_altin()
    {
        int adaSayisi = 0;
        for (const QString& vaka : VAKALAR) {
            for (const QJsonValue& av : adaOku(vaka)[u"islands"].toArray()) {
                const QJsonObject ada = av.toObject();
                if (!ada.contains(u"surface"))
                    continue;
                const DogaArazisi arazi = araziOku(ada);
                const QJsonArray sinir = ada[u"bounds"].toArray();
                QCOMPARE(fMetin(arazi.minX), sinir[0].toString());
                QCOMPARE(fMetin(arazi.maxX), sinir[1].toString());
                QCOMPARE(fMetin(arazi.minZ), sinir[2].toString());
                QCOMPARE(fMetin(arazi.maxZ), sinir[3].toString());

                const AdaYuzeyi yuzey(arazi);
                const QJsonObject y = ada[u"surface"].toObject();
                QCOMPARE(fF(y[u"x0"]), arazi.minX);
                QCOMPARE(fF(y[u"z0"]), arazi.minZ);
                QCOMPARE(fF(y[u"step"]), 0.25f);
                const int en = y[u"width"].toInt();
                const int boy = y[u"height"].toInt();
                const QJsonArray yukseklikler = y[u"heights"].toArray();
                const QString dikilebilir = y[u"plantable"].toString();
                QCOMPARE(yukseklikler.size(), qsizetype(en) * boy);
                QCOMPARE(dikilebilir.size(), qsizetype(en) * boy);
                int dolu = 0;
                for (int j = 0; j < boy; ++j) {
                    for (int i = 0; i < en; ++i) {
                        const float x = arazi.minX + static_cast<float>(i) * 0.25f;
                        const float z = arazi.minZ + static_cast<float>(j) * 0.25f;
                        const qsizetype n = qsizetype(j) * en + i;
                        const std::optional<float> h = yuzey.yukseklik(x, z);
                        const QString bulunan = h ? fMetin(*h) : u"null"_s;
                        const QString beklenen =
                            yukseklikler[n].isNull() ? u"null"_s : yukseklikler[n].toString();
                        const QChar d(u'0' + (yuzey.dikilebilir(x, z) ? 1 : 0) + (yuzey.dikilebilir(x, z, 0.6f) ? 2 : 0));
                        if (bulunan != beklenen || d != dikilebilir[n]) {
                            QFAIL(qPrintable(u"%1 ada %2 (%3, %4): yükseklik beklenen %5 bulunan %6, dikilebilir "
                                             "beklenen %7 bulunan %8"_s.arg(vaka)
                                                 .arg(ada[u"index"].toInt())
                                                 .arg(i)
                                                 .arg(j)
                                                 .arg(beklenen, bulunan, dikilebilir[n], d)));
                        }
                        if (h)
                            ++dolu;
                    }
                }
                QVERIFY(dolu > 0);
                ++adaSayisi;
            }
        }
        QCOMPARE(adaSayisi, 25);
    }

    void cikintilar_altin()
    {
        int toplam = 0;
        QSet<QString> turler;
        for (const QString& vaka : VAKALAR) {
            for (const QJsonValue& av : adaOku(vaka)[u"islands"].toArray()) {
                const QJsonObject ada = av.toObject();
                if (!ada.contains(u"ledges"))
                    continue;
                const AdaYuzeyi yuzey(araziOku(ada));
                const QList<Cikinti> bulunan = yuzey.cikintilar();
                const QJsonArray beklenen = ada[u"ledges"].toArray();
                const QString yer = u"%1 ada %2"_s.arg(vaka).arg(ada[u"index"].toInt());
                QVERIFY2(bulunan.size() == beklenen.size(),
                         qPrintable(u"%1 çıkıntı sayısı: beklenen %2, bulunan %3"_s.arg(yer)
                                        .arg(beklenen.size())
                                        .arg(bulunan.size())));
                for (qsizetype i = 0; i < bulunan.size(); ++i) {
                    const Cikinti& c = bulunan[i];
                    const QString tur = c.tur == CikintiTuru::DuvarDibi ? u"WALL_FOOT"_s : u"DROP_EDGE"_s;
                    const QString b = jsonMetni(QJsonArray{fMetin(c.x), fMetin(c.z), fMetin(c.y), fMetin(c.disX),
                                                           fMetin(c.disZ), tur});
                    const QString e = jsonMetni(beklenen[i].toArray());
                    QVERIFY2(b == e, qPrintable(u"%1 çıkıntı %2: beklenen %3, bulunan %4"_s.arg(yer).arg(i).arg(e, b)));
                    turler.insert(tur);
                }
                toplam += bulunan.size();
            }
        }
        QVERIFY(toplam > 0);
        QCOMPARE(turler.size(), 2); // iki tür de altında var
    }

    void plakalar_altin()
    {
        int birlesen = 0;
        for (const QString& vaka : VAKALAR) {
            for (const QJsonValue& av : adaOku(vaka)[u"islands"].toArray()) {
                const QJsonObject ada = av.toObject();
                if (!ada.contains(u"plates"))
                    continue;
                const DogaArazisi arazi = araziOku(ada);
                const QList<int> plakalar = YerPlanlayici::plakalar(arazi);
                QCOMPARE(jsonMetni(sayilar(plakalar)), jsonMetni(ada[u"plates"].toArray()));
                for (qsizetype i = 0; i < plakalar.size(); ++i)
                    birlesen += plakalar[i] != i ? 1 : 0;
                // plakaNo: bir levhanın ortası o levhanın ya da onu örten daha yüksek bir levhanın plakasında.
                for (const Levha& l : arazi.levhalar)
                    QVERIFY(YerPlanlayici::plakaNo(arazi, l.merkezX, l.merkezZ, plakalar) >= 0);
                QCOMPARE(YerPlanlayici::plakaNo(arazi, arazi.minX - 1.0f, arazi.minZ - 1.0f, plakalar), -1);
            }
        }
        QVERIFY(birlesen > 0); // birleşme yolu gerçekten sınandı
    }

    void yerler_altin()
    {
        QSet<QPair<qint64, int>> gorulen;
        int adaSayisi = 0;
        for (const QString& vaka : VAKALAR) {
            const QJsonObject& o = adaOku(vaka);
            const qint64 tohum = o[u"seed"].toString().toLongLong();
            for (const QJsonValue& av : o[u"islands"].toArray()) {
                const QJsonObject ada = av.toObject();
                const int no = ada[u"index"].toInt();
                // Aynı tohumlu vakalar (bos/tek-gun, ada-doluyor/bugunlu) aynı adaları taşır: bir kez koş.
                if (gorulen.contains({tohum, no}))
                    continue;
                gorulen.insert({tohum, no});
                const DogaArazisi arazi = araziOku(ada);
                const AdaYuzeyi yuzey(arazi);
                const AdaPlani plan = yerleriPlanla(tohum, no, arazi, yuzey);
                const QJsonObject beklenen = ada[u"spots"].toObject();
                const QString yer = u"%1 ada %2"_s.arg(vaka).arg(no);

                QVERIFY2(yonAdi(plan.colYonu) == beklenen[u"desertSide"].toString(),
                         qPrintable(u"%1 çöl yanı: beklenen %2, bulunan %3"_s.arg(
                             yer, beklenen[u"desertSide"].toString(), yonAdi(plan.colYonu))));
                const QJsonArray liste = beklenen[u"list"].toArray();
                QVERIFY2(plan.yerler.size() == liste.size(),
                         qPrintable(u"%1 yer sayısı: beklenen %2, bulunan %3"_s.arg(yer)
                                        .arg(liste.size())
                                        .arg(plan.yerler.size())));
                for (qsizetype i = 0; i < liste.size(); ++i) {
                    const QString b = yerMetni(plan.yerler[i]);
                    const QString e = jsonMetni(liste[i].toArray());
                    QVERIFY2(b == e, qPrintable(u"%1 yer %2: beklenen %3, bulunan %4"_s.arg(yer).arg(i).arg(e, b)));
                }
                const QString yesil = jsonMetni(sayilar(plan.yesilSira));
                const QString kuru = jsonMetni(sayilar(plan.kuruSira));
                QVERIFY2(yesil == jsonMetni(beklenen[u"greenOrder"].toArray()),
                         qPrintable(u"%1 yeşil sıra: beklenen %2, bulunan %3"_s.arg(
                             yer, jsonMetni(beklenen[u"greenOrder"].toArray()), yesil)));
                QVERIFY2(kuru == jsonMetni(beklenen[u"dryOrder"].toArray()),
                         qPrintable(u"%1 kuru sıra: beklenen %2, bulunan %3"_s.arg(
                             yer, jsonMetni(beklenen[u"dryOrder"].toArray()), kuru)));
                // İki sıra aynı numaraların sıralaması.
                QList<int> a = plan.yesilSira;
                QList<int> b = plan.kuruSira;
                std::sort(a.begin(), a.end());
                std::sort(b.begin(), b.end());
                QCOMPARE(a, b);
                ++adaSayisi;
            }
        }
        QCOMPARE(adaSayisi, 1 + 1 + 3 + 1 + 17 + 114);
    }

    // Kotlin SpotFill: her adanın dikimleri, fikstürdeki yerlerden yeni bir dolumun take(completed) sırasıyla.
    void yer_dolumu_altin()
    {
        int dikim = 0;
        int doluAda = 0;
        for (const QString& vaka : VAKALAR) {
            for (const QJsonValue& av : adaOku(vaka)[u"islands"].toArray()) {
                const QJsonObject ada = av.toObject();
                AdaPlani plan;
                plan.colYonu = Yon::Kuzey;
                for (const QJsonValue& v : ada[u"spots"][u"list"].toArray()) {
                    const QJsonArray a = v.toArray();
                    plan.yerler.append(Yer{a[0].toInt(), fF(a[1]), fF(a[2]), fF(a[3]), a[4].toInt(), AgacAilesi::Cam});
                }
                for (const QJsonValue& v : ada[u"spots"][u"greenOrder"].toArray())
                    plan.yesilSira.append(v.toInt());
                for (const QJsonValue& v : ada[u"spots"][u"dryOrder"].toArray())
                    plan.kuruSira.append(v.toInt());
                YerDolumu dolum(plan);
                for (const QJsonValue& v : ada[u"plantings"].toArray()) {
                    const QJsonArray p = v.toArray();
                    QVERIFY(!dolum.dolu());
                    const bool tamam = p[2].toBool();
                    const std::optional<Yer> yesil = dolum.yesilBak();
                    const std::optional<Yer> alinan = dolum.al(tamam);
                    QVERIFY(alinan.has_value());
                    QCOMPARE(alinan->no, p[0].toInt());
                    if (tamam)
                        QCOMPARE(yesil->no, alinan->no);
                    ++dikim;
                }
                QCOMPARE(dolum.dolu(), ada[u"isFull"].toBool());
                if (dolum.dolu()) {
                    QVERIFY(!dolum.yesilBak().has_value());
                    QVERIFY(!dolum.al(true).has_value());
                    ++doluAda;
                }
            }
        }
        QVERIFY(dikim > 1800);
        QVERIFY(doluAda > 100);
    }

    void biyom_altin()
    {
        QSet<QString> adlar;
        for (int n = 0; n < PLAN_SAYISI; ++n) {
            const QJsonObject o = fiksturOku(u"plan-%1.json.qz"_s.arg(n)).object();
            const qint64 tohum = o[u"seed"].toString().toLongLong();
            // Biomes.at ızgarası
            const QJsonObject b = o[u"biomes"].toObject();
            const float x0 = fF(b[u"x0"]);
            const float z0 = fF(b[u"z0"]);
            const float adim = fF(b[u"step"]);
            const int en = b[u"width"].toInt();
            const QJsonArray degerler = b[u"values"].toArray();
            QCOMPARE(degerler.size(), qsizetype(en) * b[u"height"].toInt());
            for (qsizetype k = 0; k < degerler.size(); ++k) {
                const float x = x0 + adim * static_cast<float>(k % en);
                const float z = z0 + adim * static_cast<float>(k / en);
                const QString bulunan = biyomAdi(biyomAt(tohum, x, z));
                QVERIFY2(bulunan == degerler[k].toString(),
                         qPrintable(u"plan-%1 (%2, %3): beklenen %4, bulunan %5"_s.arg(n)
                                        .arg(double(x))
                                        .arg(double(z))
                                        .arg(degerler[k].toString(), bulunan)));
                adlar.insert(bulunan);
            }
            // Biomes.ofPiece
            for (const QJsonValue& pv : o[u"pieces"].toArray()) {
                const QJsonObject p = pv.toObject();
                const QJsonArray m = p[u"centre"].toArray();
                QCOMPARE(biyomAdi(parcaBiyomu(tohum, p[u"index"].toInt(), fF(m[0]), fF(m[1]))),
                         p[u"biome"].toString());
            }
        }
        QCOMPARE(adlar.size(), 4); // dört biyom da ızgarada var

        // Adalar: parça ortası DunyaPlani'dan.
        int adaSayisi = 0;
        for (const QString& vaka : VAKALAR) {
            const QJsonObject& o = adaOku(vaka);
            const qint64 tohum = o[u"seed"].toString().toLongLong();
            DunyaPlani plan(tohum);
            for (const QJsonValue& av : o[u"islands"].toArray()) {
                const QJsonObject ada = av.toObject();
                const int no = ada[u"index"].toInt();
                const QPointF m = plan.merkez(no);
                QCOMPARE(biyomAdi(parcaBiyomu(tohum, no, float(m.x()), float(m.y()))), ada[u"biome"].toString());
                ++adaSayisi;
            }
        }
        QVERIFY(adaSayisi > 130);
    }

    // BiomePalette.tier, Kotlin NatureForest.colours üstünden (plan-<n> "colours"): yükseltilmiş levha rengini
    // yükselti bileşeninin ortasındaki biyomun katından alır. DunyaPlani::yukseltiMerkezi'ni de altına bağlar.
    void palet_altin()
    {
        int yukseltilmis = 0;
        for (int n = 0; n < PLAN_SAYISI; ++n) {
            const QJsonObject o = fiksturOku(u"plan-%1.json.qz"_s.arg(n)).object();
            const qint64 tohum = o[u"seed"].toString().toLongLong();
            DunyaPlani plan(tohum);
            for (const QJsonValue& pv : o[u"pieces"].toArray()) {
                const QJsonObject p = pv.toObject();
                const PlanParcasi& parca = plan.parca(p[u"index"].toInt());
                const QJsonArray renkler = p[u"colours"].toArray();
                QCOMPARE(renkler.size(), parca.arazi.levhalar.size());
                for (qsizetype i = 0; i < renkler.size(); ++i) {
                    const Levha& s = parca.arazi.levhalar[i];
                    const int seviye =
                        toIntF(std::floor(s.tepe() / static_cast<float>(DunyaPlani::HUCRE) + 0.5f));
                    int renk = TABAN_ZEMINI;
                    if (seviye > 0) {
                        const int cx = floorDiv(toIntF(s.minX() + parca.offX), DunyaPlani::HUCRE);
                        const int cz = floorDiv(toIntF(s.minZ() + parca.offZ), DunyaPlani::HUCRE);
                        const auto [x, z] = plan.yukseltiMerkezi(seviye, cx, cz);
                        renk = palet(biyomAt(tohum, x, z)).kat(seviye);
                        ++yukseltilmis;
                    }
                    QCOMPARE(renk, renkler[i].toInt());
                }
            }
        }
        QVERIFY(yukseltilmis > 0);

        // ground: seviye = floor(tepe / 2 + 0.5); tabanın altı taban, son katın üstü son kat.
        const BiyomPaleti& yesil = palet(Biyom::Yesil);
        QCOMPARE(yesil.zemin(-4.0f), 1);
        QCOMPARE(yesil.zemin(0.0f), 1);
        QCOMPARE(yesil.zemin(2.0f), 3);
        QCOMPARE(yesil.zemin(4.0f), 1);
        QCOMPARE(yesil.zemin(8.0f), 1);
        const BiyomPaleti& cicek = palet(Biyom::Cicekli);
        QCOMPARE(cicek.zemin(2.0f), 8);
        QCOMPARE(cicek.zemin(6.0f), 8);
        QCOMPARE(cicek.taclar, (QList<int>{8, 8, 8, 1, 3}));
        QCOMPARE(palet(Biyom::Turkuaz).kat(2), 3);
        QCOMPARE(palet(Biyom::Sonbahar).kaya, 7);
        QCOMPARE(palet(Biyom::Sonbahar).cali, 6);
    }

    void aile_modelleri()
    {
        QCOMPARE(aileModelleri(AgacAilesi::Cam).size(), 9);
        QCOMPARE(aileModelleri(AgacAilesi::Cam).first(), u"Tree_5_A"_s);
        QCOMPARE(aileModelleri(AgacAilesi::Cam).last(), u"Tree_4_C"_s);
        QCOMPARE(aileModelleri(AgacAilesi::Yuvarlak), (QStringList{u"Tree_1_A"_s, u"Tree_1_B"_s, u"Tree_1_C"_s,
                                                                    u"Tree_7_A"_s, u"Tree_7_B"_s, u"Tree_7_C"_s}));
        QCOMPARE(aileModelleri(AgacAilesi::Kubik).size(), 8);
        QCOMPARE(aileModelleri(AgacAilesi::Semsiye), (QStringList{u"Tree_3_A"_s, u"Tree_3_B"_s, u"Tree_3_C"_s}));
    }
};

QTEST_GUILESS_MAIN(TstOrmanAda)
#include "tst_orman_ada.moc"
