// Okudukça rengin solması: saf kural (tasarım 2026-12-26 Okur Sunum §5). Telefonla ortak örnekler
// e2e/src/test/resources/solma-ornekleri.json: puan ve adım birebir.

#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include "cekirdek/sozluk/KelimeSolmasi.h"

#include <algorithm>

using namespace kelam;
using namespace kelam::kelime_solma;
using namespace Qt::StringLiterals;

namespace {

QJsonArray ornekler()
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/e2e/src/test/resources/solma-ornekleri.json"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Ortak örnekler yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object().value(u"ornekler"_s).toArray();
}

QList<qint64> sayilar(const QJsonValue& v)
{
    QList<qint64> l;
    for (const QJsonValue& s : v.toArray())
        l << s.toInteger();
    return l;
}

} // namespace

class TstKelimeSolma : public QObject {
    Q_OBJECT

private slots:
    void ortak_ornekler_data()
    {
        QTest::addColumn<QString>("yazilis");
        QTest::addColumn<QJsonObject>("o");
        const QJsonArray l = ornekler();
        QVERIFY(l.size() >= 32);
        for (const QJsonValue& v : l) {
            const QJsonObject yazilislar = v[u"yazilislar"_s].toObject();
            QVERIFY(!yazilislar.isEmpty());
            for (auto it = yazilislar.begin(); it != yazilislar.end(); ++it)
                QTest::newRow(qPrintable(v[u"ad"_s].toString() + u" / "_s + it.key())) << it.key() << it.value().toObject();
        }
    }
    void ortak_ornekler()
    {
        QFETCH(QString, yazilis);
        QFETCH(QJsonObject, o);
        const QJsonObject k = o.value(u"kayit"_s).toObject();
        const std::optional<RenkKaydi> kayit =
            k.isEmpty() ? std::nullopt : std::optional(RenkKaydi{k.value(u"kapali"_s).toBool(), k.value(u"tarih"_s).toInteger(), yazilis});
        const QJsonValue baslik = o.value(u"baslikBakisi"_s);
        QList<qint64> bakislar = sayilar(o.value(u"bakislar"_s)), gunler = sayilar(o.value(u"gunler"_s));
        const auto bul = [&] {
            return puan(bakislar, gunler, kayit, baslik.isDouble() ? std::optional(baslik.toInteger()) : std::nullopt);
        };
        const std::optional<int> p = bul();
        const QJsonValue beklenen = o.value(u"puan"_s);
        QCOMPARE(p.has_value(), beklenen.isDouble());
        if (p) {
            QCOMPARE(*p, beklenen.toInt());
            QCOMPARE(adim(*p), o.value(u"adim"_s).toInt());
        }
        // Sıra ve yineleme sonucu değiştirmez.
        std::ranges::reverse(bakislar);
        std::ranges::reverse(gunler);
        bakislar += bakislar;
        gunler += gunler;
        QCOMPARE(bul(), p);
    }

    void gun_asagi_yuvarlanir()
    {
        QCOMPARE(gun(0), 0);
        QCOMPARE(gun(GUN_MS - 1), 0);
        QCOMPARE(gun(GUN_MS), 1);
        QCOMPARE(gun(-1), -1);
        QCOMPARE(gun(-GUN_MS), -1);
        QCOMPARE(gun(-GUN_MS - 1), -2);
    }

    void belge_artan_tekil_ve_bilinmeyen_alan_kalir()
    {
        const QJsonObject b = belge({20815, 20813, 20815}, QJsonObject{{u"gelecek"_s, 1}, {u"gunler"_s, QJsonArray{1}}});
        QCOMPARE(b, (QJsonObject{{u"gelecek"_s, 1}, {u"gunler"_s, QJsonArray{20813, 20815}}}));
        QCOMPARE(gunleri(b), (QList<qint64>{20813, 20815}));
        QCOMPARE(gunleri(QJsonObject{{u"gunler"_s, QJsonArray{3, u"x"_s, QJsonValue(), 1.5, 2, 3}}}), (QList<qint64>{2, 3}));
        QCOMPARE(gunleri(QJsonObject{{u"gunler"_s, QJsonArray{}}}), QList<qint64>());
        QCOMPARE(gunleri(QJsonObject{}), std::nullopt);
        QCOMPARE(gunleri(QJsonObject{{u"gunler"_s, 5}}), std::nullopt);
        QCOMPARE(birlestir({1, 3}, {2, 3}), (QList<qint64>{1, 2, 3}));
    }
};

QTEST_APPLESS_MAIN(TstKelimeSolma)
#include "tst_kelime_solma.moc"
