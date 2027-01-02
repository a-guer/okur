// Kelime kartlarının kuralı (tasarım 2026-12-26). Telefonla ortak örnekler e2e/src/test/resources/tekrar-ornekleri.json:
// aralıklar, bütün basışlar ve bütün sıralar birebir (Europe/Berlin yaz ve kış saati geçişleri dahil).

#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include "cekirdek/sozluk/KelimeTekrar.h"

using namespace kelam;
using namespace kelam::kelime_tekrar;
using namespace Qt::StringLiterals;

namespace {

QJsonObject ornekler()
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/e2e/src/test/resources/tekrar-ornekleri.json"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Ortak örnekler yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object();
}

std::optional<TekrarKaydi> kayit(const QJsonValue& v)
{
    return v.isObject() ? std::optional(TekrarKaydi::belgeden(v.toObject())) : std::nullopt;
}

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

qint64 an(const QTimeZone& d, int y, int a, int g, int s = 0, int dk = 0)
{
    return QDateTime(QDate(y, a, g), QTime(s, dk), d).toMSecsSinceEpoch();
}

const QTimeZone ISTANBUL("Europe/Istanbul");
const QTimeZone BERLIN("Europe/Berlin");

} // namespace

class TstKelimeTekrar : public QObject {
    Q_OBJECT

private slots:
    void araliklar_ortak()
    {
        QJsonArray a;
        for (int g : ARALIKLAR)
            a.append(g);
        QCOMPARE(a, ornekler().value(u"aralik"_s).toArray());
    }

    void basislar_data()
    {
        QTest::addColumn<QJsonObject>("o");
        const QJsonArray l = ornekler().value(u"basislar"_s).toArray();
        QVERIFY(l.size() >= 18);
        for (const QJsonValue& v : l)
            QTest::newRow(qPrintable(v[u"ad"_s].toString())) << v.toObject();
    }
    void basislar()
    {
        QFETCH(QJsonObject, o);
        const QTimeZone dilim(o.value(u"dilim"_s).toString().toLatin1());
        QVERIFY(dilim.isValid());
        const QString d = o.value(u"dugme"_s).toString();
        QVERIFY(d == u"biliyorum"_s || d == u"tekrar"_s || d == u"sorma"_s);
        const Dugme dugme = d == u"biliyorum"_s ? Dugme::Biliyorum : d == u"tekrar"_s ? Dugme::TekrarSor : Dugme::Sorma;
        const TekrarKaydi sonra = basildi(kayit(o.value(u"once"_s)), dugme, o.value(u"simdi"_s).toInteger(), dilim);
        QCOMPARE(json(sonra.belge()), json(o.value(u"sonra"_s).toObject()));
    }

    void siralar_data()
    {
        QTest::addColumn<QJsonObject>("o");
        const QJsonArray l = ornekler().value(u"siralar"_s).toArray();
        QVERIFY(l.size() >= 6);
        for (const QJsonValue& v : l)
            QTest::newRow(qPrintable(v[u"ad"_s].toString())) << v.toObject();
    }
    void siralar()
    {
        QFETCH(QJsonObject, o);
        const QTimeZone dilim(o.value(u"dilim"_s).toString().toLatin1());
        QVERIFY(dilim.isValid());
        QList<Aday> adaylar;
        for (const QJsonValue& v : o.value(u"sozcukler"_s).toArray())
            adaylar.append(Aday{v[u"anahtar"_s].toString(), v[u"sonBakis"_s].toInteger(), v[u"kubbealti"_s].toBool(),
                                v[u"tdvTur"_s].toString(), v[u"tdvGizli"_s].toBool(), kayit(v[u"kayit"_s])});
        QStringList beklenen;
        for (const QJsonValue& v : o.value(u"sira"_s).toArray())
            beklenen << v.toString();
        const qint64 simdi = o.value(u"simdi"_s).toInteger();
        QCOMPARE(sira(adaylar, simdi, dilim), beklenen);
        // Girdinin sırası sonucu değiştirmez.
        std::reverse(adaylar.begin(), adaylar.end());
        QCOMPARE(sira(adaylar, simdi, dilim), beklenen);
    }

    void gun_basi()
    {
        QCOMPARE(gunBasi(an(ISTANBUL, 2026, 12, 26, 14, 30), ISTANBUL), an(ISTANBUL, 2026, 12, 26));
        QCOMPARE(gunBasi(an(ISTANBUL, 2026, 12, 26), ISTANBUL), an(ISTANBUL, 2026, 12, 26));
        QCOMPARE(gunBasi(an(ISTANBUL, 2026, 12, 26) - 1, ISTANBUL, 1), an(ISTANBUL, 2026, 12, 26));
        // 28 Mart 2027 Berlin'de 23, 31 Ekim 2027 25 saattir: vade 24 saatin katı değil, günün başı.
        QCOMPARE(gunBasi(an(BERLIN, 2027, 3, 28, 12), BERLIN, 1) - gunBasi(an(BERLIN, 2027, 3, 28, 12), BERLIN), 23 * 3'600'000);
        QCOMPARE(gunBasi(an(BERLIN, 2027, 10, 31, 12), BERLIN, 1) - gunBasi(an(BERLIN, 2027, 10, 31, 12), BERLIN), 25 * 3'600'000);
        // Gün 00:00'da başlamıyorsa (Santiago, 2027-09-05 00:00 → 01:00) başladığı an.
        const QTimeZone santiago("America/Santiago");
        const QDateTime bas = QDate(2027, 9, 5).startOfDay(santiago);
        QCOMPARE(gunBasi(bas.addSecs(7200).toMSecsSinceEpoch(), santiago), bas.toMSecsSinceEpoch());
    }

    // Eşitlenen belge telefonun yeni sürümünden ya da bozuk gelebilir.
    void belge_alanlari()
    {
        QCOMPARE(TekrarKaydi::belgeden({}), TekrarKaydi{});
        const QJsonObject tam{{u"basamak"_s, 3}, {u"vade"_s, 100}, {u"ilk"_s, 10}, {u"son"_s, 90}, {u"sayi"_s, 4}, {u"kapali"_s, true}};
        QCOMPARE(TekrarKaydi::belgeden(tam), (TekrarKaydi{3, 100, 10, 90, 4, true}));
        QCOMPARE(json(TekrarKaydi::belgeden(tam).belge()), json(tam));
        QCOMPARE(json((TekrarKaydi{1, 2, 3, 4, 5, false}).belge({{u"gelecek"_s, u"x"_s}, {u"sayi"_s, 9}})),
                 json({{u"basamak"_s, 1}, {u"vade"_s, 2}, {u"ilk"_s, 3}, {u"son"_s, 4}, {u"sayi"_s, 5}, {u"kapali"_s, false}, {u"gelecek"_s, u"x"_s}}));
        QCOMPARE(TekrarKaydi::belgeden({{u"basamak"_s, 99}}).basamak, 6);
        QCOMPARE(TekrarKaydi::belgeden({{u"basamak"_s, -4}}).basamak, 0);
        QCOMPARE(TekrarKaydi::belgeden({{u"basamak"_s, u"abc"_s}, {u"vade"_s, QJsonValue::Null}, {u"kapali"_s, u"evet"_s}}), TekrarKaydi{});
    }

    // "Tekrar sor" ile kart bugün yeniden sorulur, yarının sırası vadeyle açılır.
    void ertesi_gun()
    {
        const qint64 simdi = an(ISTANBUL, 2026, 12, 26, 23, 50);
        const auto aday = [](const QString& a, const std::optional<TekrarKaydi>& k) { return Aday{a, 1, true, {}, false, k}; };
        const QList<Aday> l{aday(u"|1"_s, basildi(std::nullopt, Dugme::Biliyorum, simdi, ISTANBUL)),
                            aday(u"|2"_s, basildi(std::nullopt, Dugme::TekrarSor, simdi, ISTANBUL)),
                            aday(u"|3"_s, basildi(std::nullopt, Dugme::Sorma, simdi, ISTANBUL))};
        QCOMPARE(sira(l, simdi, ISTANBUL), QStringList{u"|2"_s});
        QCOMPARE(sira(l, gunBasi(simdi, ISTANBUL, 1) - 1, ISTANBUL), QStringList{u"|2"_s});
        QCOMPARE(sira(l, gunBasi(simdi, ISTANBUL, 1), ISTANBUL), (QStringList{u"|2"_s, u"|1"_s}));
    }

    // Yeniden sor yalnız kapali'yı kaldırır: kart kaldığı basamaktan ve günden sürer, hiç sorulmamışsa yeni kart olur.
    void yeniden_sor()
    {
        const qint64 simdi = an(ISTANBUL, 2026, 12, 26, 14, 0);
        const TekrarKaydi k{3, 111, 222, 333, 4, false};
        const TekrarKaydi kapali = basildi(k, Dugme::Sorma, simdi, ISTANBUL);
        QVERIFY(kapali.kapali);
        QCOMPARE(basildi(kapali, Dugme::YenidenSor, simdi + 5000, ISTANBUL), k);
        QCOMPARE(basildi(basildi(std::nullopt, Dugme::Sorma, simdi, ISTANBUL), Dugme::YenidenSor, simdi, ISTANBUL), TekrarKaydi{});
    }

    // "Tekrar sor" denen kart yenilerin de arkasına geçer; birden çoksa basış sırasıyla. Ertesi gün olağan sırasına döner.
    void tekrar_sor_denen_sona_gecer()
    {
        const qint64 simdi = an(ISTANBUL, 2026, 12, 26, 10);
        const auto aday = [](const QString& a, qint64 bakis, const std::optional<TekrarKaydi>& k) { return Aday{a, bakis, true, {}, false, k}; };
        const auto sor = [&](qint64 t) { return basildi(std::nullopt, Dugme::TekrarSor, t, ISTANBUL); };
        const QList<Aday> l{aday(u"|1"_s, 1, sor(simdi + 2)), aday(u"|2"_s, 1, sor(simdi + 1)), aday(u"|3"_s, 5, std::nullopt),
                            aday(u"|4"_s, 1, TekrarKaydi{2, gunBasi(simdi, ISTANBUL, -1), 1, 2, 2, false})};
        QCOMPARE(sira(l, simdi + 3, ISTANBUL), (QStringList{u"|4"_s, u"|1"_s, u"|2"_s, u"|3"_s}));
        QCOMPARE(gostermeSirasi(l, simdi + 3, ISTANBUL), (QStringList{u"|4"_s, u"|3"_s, u"|2"_s, u"|1"_s}));
        const qint64 yarin = gunBasi(simdi, ISTANBUL, 1);
        QCOMPARE(gostermeSirasi(l, yarin, ISTANBUL), sira(l, yarin, ISTANBUL));
    }

    void kalan_gun()
    {
        const qint64 simdi = an(BERLIN, 2027, 3, 27, 23, 30);
        QCOMPARE(kalanGun(basildi(std::nullopt, Dugme::Biliyorum, simdi, BERLIN), simdi, BERLIN), 1);
        QCOMPARE(kalanGun(basildi(TekrarKaydi{1, 0, 1, 1, 1, false}, Dugme::Biliyorum, simdi, BERLIN), simdi, BERLIN), 3);   // araya 23 saatlik gün
        QCOMPARE(kalanGun(basildi(std::nullopt, Dugme::TekrarSor, simdi, BERLIN), simdi, BERLIN), 0);
        QCOMPARE(kalanGun(TekrarKaydi{1, gunBasi(simdi, BERLIN, -5), 1, 1, 1, false}, simdi, BERLIN), 0);
    }
};

QTEST_GUILESS_MAIN(TstKelimeTekrar)
#include "tst_kelime_tekrar.moc"
