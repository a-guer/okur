#include <QtTest>

#include <QFile>
#include <QJsonArray>

#include <cstring>

#include "cekirdek/orman/OrmanModelleri.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

QByteArray kaynakOku(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Kaynak okunamadı: %s", qPrintable(yol));
    return f.readAll();
}

// Birleşik tampondaki köşe → fikstür Köşe dizisi biçimi ([x F, y F, z F, nx, ny, nz, pad, u, v]) ile karşılaştırma.
QString koseFarki(const QByteArray& koseler, qsizetype sira, const QJsonArray& beklenen)
{
    const char* k = koseler.constData() + sira * OrmanModelleri::KOSE_BAYTI;
    float xyz[3];
    std::memcpy(xyz, k, sizeof xyz);
    for (int i = 0; i < 3; ++i)
        if (fMetin(xyz[i]) != beklenen[i].toString())
            return u"köşe %1 konum %2: beklenen %3, bulunan %4"_s.arg(sira).arg(i).arg(beklenen[i].toString(),
                                                                                   fMetin(xyz[i]));
    for (int i = 0; i < 4; ++i)
        if (static_cast<qint8>(k[12 + i]) != beklenen[3 + i].toInt())
            return u"köşe %1 normal %2: beklenen %3, bulunan %4"_s.arg(sira).arg(i).arg(beklenen[3 + i].toInt()).arg(
                static_cast<qint8>(k[12 + i]));
    quint16 uv[2];
    std::memcpy(uv, k + 16, sizeof uv);
    for (int i = 0; i < 2; ++i)
        if (uv[i] != beklenen[7 + i].toInt())
            return u"köşe %1 uv %2: beklenen %3, bulunan %4"_s.arg(sira).arg(i).arg(beklenen[7 + i].toInt()).arg(uv[i]);
    return {};
}

} // namespace

// KayKit modelleri (KayKitModels.read): models.bin + hills.bin birleşik tablosu ve tamponları, altın fikstür
// modeller.json.qz'e (MasaustuAltinDokumTest) karşı; orman dokusu.
class TstOrmanModeller : public QObject {
    Q_OBJECT
private slots:
    void model_tablosu_altin()
    {
        const QJsonObject f = fiksturOku(u"modeller.json.qz"_s).object();
        QCOMPARE(f[u"vertexBytes"].toInt(), OrmanModelleri::KOSE_BAYTI);
        const auto modeller = OrmanModelleri::yukle();
        QVERIFY(modeller);
        QCOMPARE(modeller->koseler().size(), qsizetype(f[u"vertexCount"].toInt()) * OrmanModelleri::KOSE_BAYTI);
        QCOMPARE(modeller->indeksler().size(), qsizetype(f[u"indexCount"].toInt()));
        const QJsonArray tablo = f[u"models"].toArray();
        QCOMPARE(modeller->modelSayisi(), int(tablo.size()));
        for (const QJsonValue& d : tablo) {
            const QJsonObject b = d.toObject();
            const QString ad = b[u"name"].toString();
            const OrmanModeli* m = modeller->bul(ad);
            QVERIFY2(m, qPrintable(ad));
            QCOMPARE(m->ad, ad);
            QCOMPARE(m->ilkKose, quint32(b[u"firstVertex"].toInt()));
            QCOMPARE(m->koseSayisi, quint32(b[u"vertexCount"].toInt()));
            QCOMPARE(m->ilkIndeks, quint32(b[u"firstIndex"].toInt()));
            QCOMPARE(m->indeksSayisi, quint32(b[u"indexCount"].toInt()));
            const QJsonArray s = b[u"bounds"].toArray();
            const float sinirlar[6] = {m->minX, m->minY, m->minZ, m->maxX, m->maxY, m->maxZ};
            for (int i = 0; i < 6; ++i)
                QCOMPARE(fMetin(sinirlar[i]), s[i].toString());
            QCOMPARE(fMetin(m->minY), b[u"minY"].toString());
            QCOMPARE(fMetin(m->maxY), b[u"maxY"].toString());
            QCOMPARE(fMetin(m->yaricap), b[u"radius"].toString());
            const QJsonArray k = b[u"colourShifts"].toArray();
            QCOMPARE(k.size(), 16);
            for (int renk = 0; renk < 8; ++renk) {
                QCOMPARE(fMetin(m->renkKaydirma[renk].x()), k[renk * 2].toString());
                QCOMPARE(fMetin(m->renkKaydirma[renk].y()), k[renk * 2 + 1].toString());
            }
        }
        QVERIFY(!modeller->bul(u"Yok_Boyle_Model"_s));
    }

    void koseler_altin()
    {
        const QJsonObject f = fiksturOku(u"modeller.json.qz"_s).object();
        const auto modeller = OrmanModelleri::yukle();
        QVERIFY(modeller);
        const QByteArray& koseler = modeller->koseler();
        const qsizetype koseSayisi = koseler.size() / OrmanModelleri::KOSE_BAYTI;
        const QJsonArray ilkK = f[u"firstVertices"].toArray();
        const QJsonArray sonK = f[u"lastVertices"].toArray();
        QCOMPARE(ilkK.size(), 50);
        QCOMPARE(sonK.size(), 50);
        for (qsizetype i = 0; i < 50; ++i) {
            const QString fark = koseFarki(koseler, i, ilkK[i].toArray());
            QVERIFY2(fark.isEmpty(), qPrintable(fark));
            const QString sonFark = koseFarki(koseler, koseSayisi - 50 + i, sonK[i].toArray());
            QVERIFY2(sonFark.isEmpty(), qPrintable(sonFark));
        }
        const QList<quint32>& indeksler = modeller->indeksler();
        const QJsonArray ilkI = f[u"firstIndices"].toArray();
        const QJsonArray sonI = f[u"lastIndices"].toArray();
        QCOMPARE(ilkI.size(), 50);
        QCOMPARE(sonI.size(), 50);
        for (qsizetype i = 0; i < 50; ++i) {
            QCOMPARE(indeksler[i], quint32(ilkI[i].toInt()));
            QCOMPARE(indeksler[indeksler.size() - 50 + i], quint32(sonI[i].toInt()));
        }
        // Her indeks birleşik köşe tamponunun içinde.
        for (quint32 i : indeksler)
            QVERIFY(i < quint32(koseSayisi));
    }

    void bir_kez_yuklenir()
    {
        const auto a = OrmanModelleri::yukle();
        const auto b = OrmanModelleri::yukle();
        QVERIFY(a);
        QCOMPARE(a.get(), b.get());
    }

    void cift_ad_reddedilir()
    {
        const QByteArray modeller = kaynakOku(u":/orman/models.bin"_s);
        QString hata;
        QVERIFY(!OrmanModelleri::oku({modeller, modeller}, &hata));
        QVERIFY2(hata.contains(u"Bush_1_A"_s), qPrintable(hata));
        // Tek paket tek başına geçerli.
        QVERIFY(OrmanModelleri::oku({modeller}, &hata));
    }

    void bozuk_paket_reddedilir()
    {
        const QByteArray tepeler = kaynakOku(u":/orman/hills.bin"_s);
        QString hata;
        QVERIFY(!OrmanModelleri::oku({QByteArray("KKF2") + tepeler.mid(4)}, &hata));
        QVERIFY(!hata.isEmpty());
        hata.clear();
        QVERIFY(!OrmanModelleri::oku({tepeler.left(tepeler.size() - 1)}, &hata));
        QVERIFY(!hata.isEmpty());
        hata.clear();
        QVERIFY(!OrmanModelleri::oku({tepeler.left(3)}, &hata));
        QVERIFY(!hata.isEmpty());
    }

    void doku_1024()
    {
        const QImage doku = ormanDokusu();
        QVERIFY(!doku.isNull());
        QCOMPARE(doku.size(), QSize(1024, 1024));
        QCOMPARE(doku.format(), QImage::Format_RGBA8888);
        QCOMPARE(ormanDokusu().cacheKey(), doku.cacheKey());   // bir kez okunur, paylaşılır
    }
};

QTEST_GUILESS_MAIN(TstOrmanModeller)
#include "tst_orman_modeller.moc"
