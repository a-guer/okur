// Eşleme kaydı sürüm 3: 📖 okuma günlüğü ve bitirmeler (Aşama 3 Görev 4; Ek §6; ruling A3-1: C1, C6, C7). Örnek kayıt
// (yardimci/OrtakSenaryo.h gunlukluKayit) kayit.json'a da yazılır (tst_anytype_ortak). Aşama 1–2 kayıt sınamaları
// tst_anytype_sayfa ve tst_anytype_cift'te (dalga dosyaları; yeni kayıt sınaması buraya, K19).

#include "cekirdek/anytype/EslemeKaydi.h"
#include "yardimci/OrtakSenaryo.h"

#include <QJsonDocument>
#include <QtTest>

#include <functional>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
namespace o = kelam::anytype::ortak;

namespace {

QJsonObject nesne(const QMap<QString, QString>& m)
{
    QJsonObject x;
    for (auto it = m.cbegin(); it != m.cend(); ++it) x.insert(it.key(), it.value());
    return x;
}

// Ayın parçası: "g:<yyyy-MM>"nin ozet(…, 8)'i mod 15, + 1 (bölüm ve not parçalarıyla aynı kural).
QString ayParcasi(const QString& ay)
{
    const quint32 h = ozet(u"g:"_s + ay, 8).toUInt(nullptr, 16);
    return EslemeKaydi::parcaAnahtari(int(h % quint32(EslemeKaydi::PARCA_SAYISI - 1)) + 1);
}

QString sikiJson(const QJsonObject& x) { return QString::fromUtf8(QJsonDocument(x).toJson(QJsonDocument::Compact)); }

qint64 utc(int ay, int gun, int saat, int dakika)
{
    return QDateTime(QDate(2026, ay, gun), QTime(saat, dakika), QTimeZone::UTC).toMSecsSinceEpoch();
}

// Aralık ayının parçasındaki ay girdisini (ya da "a"yı) bozar.
using AyBozucu = std::function<void(QJsonObject& a)>;

}  // namespace

Q_DECLARE_METATYPE(AyBozucu)

class KayitSinamasi : public QObject {
    Q_OBJECT

private slots:
    void test_kayit_s3_gidis_donus()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        QCOMPARE(k.gerekliSurum(), 3);
        const QString j = k.yaz();
        QVERIFY2(j.contains(u"\"s\":3"_s), qPrintable(j));
        const EslemeKaydi c = EslemeKaydi::coz(j);
        QVERIFY(!c.bozuk && !c.yeniSurum && !c.eksikParca);
        QCOMPARE(c.gunluk, k.gunluk);
        QCOMPARE(c.bitirmeler, k.bitirmeler);
        QVERIFY(c == k);
        QCOMPARE(c.yaz(), j);

        const QMap<QString, QString> p = k.parcalar();
        const EslemeKaydi pc = EslemeKaydi::parcalardan(nesne(p));
        QVERIFY(!pc.bozuk && !pc.eksikParca && !pc.yeniSurum);
        QCOMPARE(pc.okunanSurum, 3);
        QCOMPARE(pc.gunluk, k.gunluk);
        QVERIFY(pc == k);
        QCOMPARE(pc.parcalar(), p);

        // Baş parçada başlık ("g") ve bitirmeler ("bt", [an, bölüm]); aylar kendi parçalarında ("a").
        const QString bas = p.value(EslemeKaydi::parcaAnahtari(0));
        QVERIFY2(bas.contains(u"\"g\":{\"b\":\"g0\",\"o\":\"01234567\",\"u\":\"0123456789ab\"}"_s), qPrintable(bas));
        QVERIFY2(bas.contains(u"\"bt\":[[%1,24],[%2,-1]]"_s.arg(utc(10, 20, 18, 0)).arg(utc(12, 14, 8, 10))), qPrintable(bas));
        QVERIFY(bas.contains(u"\"s\":3"_s));
        QVERIFY(!bas.contains(u"\"a\":"_s));
        const QString A = cihazOzeti(u"cihazA"_s);
        const QString kasim = u"\"2026-11\":{\"c\":{\"30\":{\"%1\":[2100000,%2,1,%3,2]}},\"i\":\"g11\",\"o\":\"89abcdef\","
                              "\"u\":\"aaaaaaaaaaaa\"}"_s.arg(A).arg(utc(11, 30, 8, 0)).arg(utc(11, 30, 8, 40));
        QVERIFY2(p.value(ayParcasi(u"2026-11"_s)).contains(kasim), qPrintable(p.value(ayParcasi(u"2026-11"_s))));
        // Katkısız ay boş "c" ile; bilinmeyen okunan özet '-' ile.
        QVERIFY(p.value(ayParcasi(u"2026-10"_s)).contains(u"\"2026-10\":{\"c\":{},\"i\":\"g10\""_s));
        QVERIFY(p.value(ayParcasi(u"2026-12"_s)).contains(u"\"i\":\"g12\",\"o\":\"--------\",\"u\":\"bbbbbbbbbbbb\"}"_s));
        // Ay girdisi tam olarak bir parçada.
        for (const QString& ay : k.gunluk.aylar.keys()) {
            int n = 0;
            for (auto it = p.cbegin(); it != p.cend(); ++it) n += it.value().contains(u"\"%1\":{"_s.arg(ay));
            QCOMPARE(n, 1);
        }
    }

    void test_s1_kaydi_okunur()
    {
        const EslemeKaydi a1 = o::ornekKayit();
        QCOMPARE(a1.gerekliSurum(), 1);
        const QString j = a1.yaz();
        QVERIFY(j.contains(u"\"s\":1"_s));
        const EslemeKaydi c = EslemeKaydi::coz(j);
        QVERIFY(!c.bozuk && !c.yeniSurum);
        QCOMPARE(c.gunluk, EslemeKaydi::Gunluk{});
        QVERIFY(c.bitirmeler.isEmpty());
        QVERIFY(c == a1);
        const EslemeKaydi p = EslemeKaydi::parcalardan(nesne(a1.parcalar()));
        QVERIFY(!p.bozuk && !p.yeniSurum && !p.eksikParca);
        QCOMPARE(p.okunanSurum, 1);
        QVERIFY(p == a1);
    }

    void test_s2_kaydi_okunur()
    {
        EslemeKaydi a2 = o::kelimeliKayit();
        a2.tasinan = o::tasinanliKayit().tasinan;
        QCOMPARE(a2.gerekliSurum(), 2);
        const QString j = a2.yaz();
        QVERIFY(j.contains(u"\"s\":2"_s));
        const EslemeKaydi c = EslemeKaydi::coz(j);
        QVERIFY(!c.bozuk && !c.yeniSurum);
        QCOMPARE(c.gerekliSurum(), 2);
        QCOMPARE(c.gunluk, EslemeKaydi::Gunluk{});
        QVERIFY(c == a2);
        const EslemeKaydi p = EslemeKaydi::parcalardan(nesne(a2.parcalar()));
        QVERIFY(!p.bozuk && !p.yeniSurum && !p.eksikParca);
        QCOMPARE(p.okunanSurum, 2);
        QCOMPARE(p.gerekliSurum(), 2);
    }

    void test_s4_kaydi_yazilmaz()
    {
        const EslemeKaydi c = EslemeKaydi::coz(u"{\"s\":4,\"b\":\"başka biçim\"}"_s);
        QVERIFY(c.yeniSurum && !c.bozuk);
        QVERIFY(c.kimlikler().isEmpty());
        const EslemeKaydi p = EslemeKaydi::parcalardan(QJsonObject{{EslemeKaydi::parcaAnahtari(0), u"{\"s\":4,\"q\":16}"_s}});
        QVERIFY(p.yeniSurum && !p.bozuk);
        // s:3 artık okunur.
        QVERIFY(!EslemeKaydi::coz(o::gunlukluKayit().yaz()).yeniSurum);
        QCOMPARE(EslemeKaydi::SURUM, 3);
    }

    // Günlüksüz kayıtların baytları (s dahil) A2 kodunun yazdığıyla aynı (P47; kayit.json'daki A2 çıktısı).
    void test_gunluksuz_kayit_bayt_bayt_ayni()
    {
        const EslemeKaydi a1 = o::ornekKayit();
        const QString notlar =
            uR"("n":{"n1":{"a":["x","z"],"b":["x"],"d":"01234567","h":"h","k":["önce",""],"kk":["","öte"],"t":5,"v":{"s1":"01234567","s2":"-"},"w":"1","z":"ff"},"n2":{"b":["y"],"h":"h","t":5,"z":"ff"}})"_s;
        const QString bolum =
            uR"({"k":"0.0-0.19","m":["m1","m2"],"n":["n1"],"o":"89abcdef01234567--------","t":"t","u":"aaaaaaaaaaaa------------bbbbbbbbbbbb"})"_s;
        const QString yer = uR"("y":{"b":"a","l":"b","o":"----------------","u":"0123456789ab------------"})"_s;
        QCOMPARE(a1.yaz(), u"{\"b\":["_s + bolum + u"],"_s + notlar + uR"(,"p":{"okur_yazar":"Y"},"s":1,)"_s + yer + u"}"_s);
        const QMap<QString, QString> p1 = a1.parcalar();
        QCOMPARE(p1.value(EslemeKaydi::parcaAnahtari(0)),
            uR"({"d":[3,9],"p":{"okur_yazar":"Y"},"q":16,"s":1,)"_s + yer + u"}"_s);
        QCOMPARE(p1.value(EslemeKaydi::parcaAnahtari(3)), uR"({"b":[],"n":{"n2":{"b":["y"],"h":"h","t":5,"z":"ff"}}})"_s);
        QCOMPARE(p1.value(EslemeKaydi::parcaAnahtari(9)),
            u"{\"b\":["_s + bolum + u"],"_s + notlar.left(notlar.indexOf(u",\"n2\""_s)) + u"}}"_s);
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i)
            if (i != 3 && i != 9) QVERIFY(p1.value(EslemeKaydi::parcaAnahtari(i)).isEmpty());

        EslemeKaydi a2 = o::kelimeliKayit();
        a2.tasinan = o::tasinanliKayit().tasinan;
        const QString kl = uR"("kl":{"b":"kb","l":["kl1","kl2"],"n":{"hakikat":"nesne-1"},"o":"--------01234567--------","u":"0123456789ab------------ba9876543210"})"_s;
        const QString ta = uR"("ta":{"F":{"b1":"0123456789ab","b2":"ba9876543210"}})"_s;
        QCOMPARE(a2.yaz(), u"{\"b\":["_s + bolum + u"],"_s + kl + u","_s + notlar + uR"(,"p":{"okur_yazar":"Y"},"s":2,)"_s + ta
                + u","_s + yer + u"}"_s);
        const QMap<QString, QString> p2 = a2.parcalar();
        QCOMPARE(p2.value(EslemeKaydi::parcaAnahtari(0)),
            uR"({"d":[3,5,9],"kl":{"b":"kb","l":["kl1","kl2"],"o":"--------01234567--------","u":"0123456789ab------------ba9876543210"},"p":{"okur_yazar":"Y"},"q":16,"s":2,)"_s
                + ta + u","_s + yer + u"}"_s);
        QCOMPARE(p2.value(EslemeKaydi::parcaAnahtari(5)), uR"({"b":[],"kn":{"hakikat":"nesne-1"},"n":{}})"_s);

        // Günlük ve bitirmeler silinince kayıt eski baytlarına döner.
        EslemeKaydi k = o::gunlukluKayit();
        k.gunluk = {};
        k.bitirmeler.clear();
        QCOMPARE(k.gerekliSurum(), 1);
        QCOMPARE(k.yaz(), a1.yaz());
        QCOMPARE(k.parcalar(), p1);
    }

    void test_gunluk_varsa_s3()
    {
        EslemeKaydi k = o::ornekKayit();
        k.gunluk.baslik = u"g0"_s;
        QCOMPARE(k.gerekliSurum(), 3);
        QVERIFY(k.parcalar().value(EslemeKaydi::parcaAnahtari(0)).contains(u"\"g\":{\"b\":\"g0\",\"o\":\"--------\",\"u\":\"------------\"}"_s));
        // Yalnız ay (başlık yazılamamış): "g" yok, ay parçada; yine s:3.
        EslemeKaydi ay = o::ornekKayit();
        ay.gunluk.aylar[u"2026-12"_s].blok = u"g12"_s;
        QCOMPARE(ay.gerekliSurum(), 3);
        const QMap<QString, QString> p = ay.parcalar();
        QVERIFY(!p.value(EslemeKaydi::parcaAnahtari(0)).contains(u"\"g\":"_s));
        QVERIFY(p.value(EslemeKaydi::parcaAnahtari(0)).contains(u"\"s\":3"_s));
        QVERIFY(p.value(ayParcasi(u"2026-12"_s)).contains(u"\"a\":{\"2026-12\":{\"c\":{},\"i\":\"g12\""_s));
        const EslemeKaydi c = EslemeKaydi::parcalardan(nesne(p));
        QVERIFY(!c.bozuk && !c.eksikParca);
        QVERIFY(c == ay);
        // Aşama 2 bilgisiyle birlikte de 3.
        EslemeKaydi kl = o::kelimeliKayit();
        kl.gunluk.baslik = u"g0"_s;
        QCOMPARE(kl.gerekliSurum(), 3);
    }

    void test_yalniz_bitirme_varsa_s3()
    {
        const EslemeKaydi a1 = o::ornekKayit();
        EslemeKaydi k = a1;
        k.bitirmeler = {Bitirme{1'765'000'000'000, 7}};
        QCOMPARE(k.gerekliSurum(), 3);
        const QMap<QString, QString> p = k.parcalar(), p1 = a1.parcalar();
        const QString bas = p.value(EslemeKaydi::parcaAnahtari(0));
        QVERIFY2(bas.contains(u"\"bt\":[[1765000000000,7]]"_s), qPrintable(bas));
        QVERIFY(!bas.contains(u"\"g\":"_s));
        // Yalnız baş parça değişir.
        QCOMPARE(k.degisenParcalar(nesne(p1)).keys(), QStringList{EslemeKaydi::parcaAnahtari(0)});
        const EslemeKaydi c = EslemeKaydi::coz(k.yaz());
        QVERIFY(!c.bozuk);
        QCOMPARE(c.bitirmeler, k.bitirmeler);
        EslemeKaydi kl = o::kelimeliKayit();
        kl.bitirmeler = k.bitirmeler;
        QCOMPARE(kl.gerekliSurum(), 3);
    }

    void test_yalniz_bu_ayin_parcasi_degisir()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        const QJsonObject eski = nesne(k.parcalar());
        // Bugün (14 Ara) yeniden okundu: yalnız Aralık'ın parçası.
        EslemeKaydi bugun = k;
        bugun.gunluk.aylar[u"2026-12"_s].katkilar[u"14"_s][cihazOzeti(u"cihazA"_s)] =
            GunKatkisi{3 * 60'000, utc(12, 14, 20, 0), 24, utc(12, 14, 20, 3), 24};
        QCOMPARE(bugun.degisenParcalar(eski).keys(), QStringList{ayParcasi(u"2026-12"_s)});
        // Aynı günün süresi büyüdü: yine yalnız o parça.
        EslemeKaydi buyudu = k;
        buyudu.gunluk.aylar[u"2026-12"_s].katkilar[u"14"_s][cihazOzeti(u"cihazB"_s)].sure += 60'000;
        QCOMPARE(buyudu.degisenParcalar(eski).keys(), QStringList{ayParcasi(u"2026-12"_s)});
        // Yeni ay: o ayın parçası; parça boştuysa baştaki "d" de değişir.
        EslemeKaydi yeniAy = k;
        yeniAy.gunluk.aylar[u"2027-01"_s].blok = u"g01"_s;
        const QStringList d = yeniAy.degisenParcalar(eski).keys();
        QStringList beklenen{ayParcasi(u"2027-01"_s)};
        if (eski.value(ayParcasi(u"2027-01"_s)).toString().isEmpty()) beklenen << EslemeKaydi::parcaAnahtari(0);
        beklenen.sort();
        QCOMPARE(d, beklenen);
        // Yeni bitirme: yalnız baş.
        EslemeKaydi bitti = k;
        bitti.bitirmeler << Bitirme{utc(12, 20, 9, 0), 30};
        QCOMPARE(bitti.degisenParcalar(eski).keys(), QStringList{EslemeKaydi::parcaAnahtari(0)});
    }

    void test_bozuk_ay_girdisi_eksik_parca_data()
    {
        QTest::addColumn<AyBozucu>("boz");
        QTest::addColumn<QString>("dusenAy");   // okunmayan ay ("*": parçanın bütün ayları)
        const auto ayi = [](const std::function<void(QJsonObject& ay)>& f) {
            return AyBozucu([f](QJsonObject& a) {
                QJsonObject ay = a.value(u"2026-12"_s).toObject();
                f(ay);
                a[u"2026-12"_s] = ay;
            });
        };
        const auto katki = [&](const QJsonValue& v) {
            return ayi([v](QJsonObject& ay) {
                QJsonObject c = ay.value(u"c"_s).toObject();
                QJsonObject gun = c.value(u"01"_s).toObject();
                gun[gun.keys().constFirst()] = v;
                c[u"01"_s] = gun;
                ay[u"c"_s] = c;
            });
        };
        QTest::newRow("dizi boyu 4") << katki(QJsonArray{1, 2, 3, 4}) << u"2026-12"_s;
        QTest::newRow("dizi boyu 6") << katki(QJsonArray{1, 2, 3, 4, 5, 6}) << u"2026-12"_s;
        QTest::newRow("sayı değil") << katki(QJsonArray{u"x"_s, 2, 3, 4, 5}) << u"2026-12"_s;
        QTest::newRow("tam sayı değil") << katki(QJsonArray{1.5, 2, 3, 4, 5}) << u"2026-12"_s;
        QTest::newRow("katkı dizi değil") << katki(QJsonObject{}) << u"2026-12"_s;
        QTest::newRow("gün nesne değil") << ayi([](QJsonObject& ay) {
            QJsonObject c = ay.value(u"c"_s).toObject();
            c[u"01"_s] = 5;
            ay[u"c"_s] = c;
        }) << u"2026-12"_s;
        QTest::newRow("gün geçersiz") << ayi([](QJsonObject& ay) {
            QJsonObject c = ay.value(u"c"_s).toObject();
            c[u"32"_s] = c.take(u"01"_s);
            ay[u"c"_s] = c;
        }) << u"2026-12"_s;
        QTest::newRow("c nesne değil") << ayi([](QJsonObject& ay) { ay[u"c"_s] = QJsonArray{}; }) << u"2026-12"_s;
        QTest::newRow("blok metin değil") << ayi([](QJsonObject& ay) { ay[u"i"_s] = 5; }) << u"2026-12"_s;
        QTest::newRow("özet boyu yanlış") << ayi([](QJsonObject& ay) { ay[u"u"_s] = u"abc"_s; }) << u"2026-12"_s;
        QTest::newRow("ay nesne değil") << AyBozucu([](QJsonObject& a) { a[u"2026-12"_s] = 1; }) << u"2026-12"_s;
        QTest::newRow("ay anahtarı geçersiz") << AyBozucu([](QJsonObject& a) { a[u"2026-13"_s] = a.take(u"2026-12"_s); })
                                             << u"2026-13"_s;
        // Katkısız ayda gün denetimi yok: ay anahtarının kendisi denetlenir.
        const auto katkisizAdla = [](const QString& ad) {
            return AyBozucu([ad](QJsonObject& a) {
                QJsonObject ay = a.take(u"2026-12"_s).toObject();
                ay[u"c"_s] = QJsonObject{};
                a[ad] = ay;
            });
        };
        QTest::newRow("katkısız ay anahtarı geçersiz") << katkisizAdla(u"2026-13"_s) << u"2026-13"_s;
        QTest::newRow("katkısız ay anahtarı tek haneli") << katkisizAdla(u"2026-1"_s) << u"2026-1"_s;
        QTest::newRow("gün tek haneli") << ayi([](QJsonObject& ay) {
            QJsonObject c = ay.value(u"c"_s).toObject();
            c[u"1"_s] = c.take(u"01"_s);
            ay[u"c"_s] = c;
        }) << u"2026-12"_s;
        QTest::newRow("a nesne değil") << AyBozucu({}) << u"*"_s;
    }
    // A3-8/K2: okunamayan ay girdisi kaydı bozmaz, eksik parçalı da saymaz: girdi aynen saklanır (gunlukEksik), her yazımda
    // aynı baytlarla geri yazılır. Nesne olmayan "a" (parçanın hangi ayları taşıdığı bilinmez) eksik parçadır (C7).
    void test_bozuk_ay_girdisi_eksik_parca()
    {
        QFETCH(AyBozucu, boz);
        QFETCH(QString, dusenAy);
        const EslemeKaydi k = o::gunlukluKayit();
        QJsonObject oz = nesne(k.parcalar());
        const QString anahtar = ayParcasi(u"2026-12"_s);
        QJsonObject parca = QJsonDocument::fromJson(oz.value(anahtar).toString().toUtf8()).object();
        QVERIFY(parca.value(u"a"_s).toObject().value(u"2026-12"_s).toObject().value(u"c"_s).toObject().contains(u"01"_s));
        if (boz) {
            QJsonObject a = parca.value(u"a"_s).toObject();
            boz(a);
            parca[u"a"_s] = a;
        } else {
            parca[u"a"_s] = QJsonArray{};
        }
        oz[anahtar] = sikiJson(parca);
        const EslemeKaydi c = EslemeKaydi::parcalardan(oz);
        QVERIFY(!c.bozuk && !c.yeniSurum);
        const QString dusen = dusenAy == u"*"_s ? u"2026-12"_s : dusenAy;
        QVERIFY(!c.gunluk.aylar.contains(dusen));
        QVERIFY(!c.gunluk.aylar.contains(u"2026-12"_s));
        if (dusenAy == u"*"_s) {
            // "a" nesne değil: eksik parça; saklanacak ay girdisi yok.
            QVERIFY(c.eksikParca);
            QVERIFY(!c.gunlukEksik());
            QVERIFY(!c.kimlikler().contains(u"g12"_s));
        } else {
            QVERIFY(!c.eksikParca);
            QVERIFY(c.gunlukEksik());
            const QJsonValue ham = parca.value(u"a"_s).toObject().value(dusen);
            QCOMPARE(c.gunluk.okunamayan.keys(), QStringList{dusen});
            QCOMPARE(c.gunluk.okunamayan.value(dusen), ham);
            QCOMPARE(c.gerekliSurum(), 3);
            // Anahtarı değiştirilen girdi bu sınamada 2026-12'nin parçasında kaldı; yazan, girdiyi hep kendi anahtarının
            // parçasına koyar. Yanlış parçada bulunan girdi değeri değişmeden kendi parçasına taşınır; ondan sonrası bayt bayt.
            if (dusen != u"2026-12"_s) {
                oz = nesne(c.parcalar());
                const QJsonObject yeri = QJsonDocument::fromJson(oz.value(ayParcasi(dusen)).toString().toUtf8()).object();
                QCOMPARE(yeri.value(u"a"_s).toObject().value(dusen), ham);
                const EslemeKaydi t = EslemeKaydi::parcalardan(oz);
                QVERIFY(!t.bozuk && !t.eksikParca);
                QCOMPARE(t, c);
                QCOMPARE(nesne(t.parcalar()), oz);
            }
            // Bayt bayt: parçalar okunduğu gibi geri yazılır (hiçbir parça değişmez), tek JSON gidiş dönüşü de aynı.
            QCOMPARE(nesne(c.parcalar()), oz);
            QVERIFY(c.degisenParcalar(oz).isEmpty());
            const EslemeKaydi c2 = EslemeKaydi::coz(c.yaz());
            QVERIFY(!c2.bozuk && !c2.eksikParca && c2.gunlukEksik());
            QCOMPARE(c2.yaz(), c.yaz());
            QCOMPARE(c2, c);
            QCOMPARE(nesne(c2.parcalar()), oz);
            // Okunamayan ayın katkıları hesaba girmez; "i"si dize olan girdinin bloğu yine Okur'undur.
            for (const QString& gun : c.katkilar().keys()) QVERIFY2(!gun.startsWith(u"2026-12"_s), qPrintable(gun));
            const bool blokBilinir = ham.toObject().value(u"i"_s).isString();
            QCOMPARE(c.kimlikler().contains(u"g12"_s), blokBilinir);
            QCOMPARE(c.tasimaGirdisi().okurBloklari.contains(u"g12"_s), blokBilinir);
            QVERIFY(!c.tasimaGirdisi().eksikParca);
            QVERIFY(!c.kimlikler().contains(QString()));
        }
        // Öbür parçadaki aylar, başlık, bitirmeler ve kaydın gerisi okunur.
        for (const QString& ay : {u"2026-10"_s, u"2026-11"_s})
            if (ayParcasi(ay) != anahtar) QCOMPARE(c.gunluk.aylar.value(ay), k.gunluk.aylar.value(ay));
        QCOMPARE(c.gunluk.baslik, k.gunluk.baslik);
        QCOMPARE(c.bitirmeler, k.bitirmeler);
        QCOMPARE(c.notlar, k.notlar);
        QCOMPARE(c.bolumler, k.bolumler);
    }

    void test_bozuk_ay_girdisi_tek_json()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        QJsonObject j = QJsonDocument::fromJson(k.yaz().toUtf8()).object();
        QJsonObject a = j.value(u"a"_s).toObject();
        a[u"2026-12"_s] = u"bozuk"_s;
        j[u"a"_s] = a;
        const EslemeKaydi c = EslemeKaydi::coz(sikiJson(j));
        QVERIFY(!c.bozuk && !c.eksikParca && c.gunlukEksik());
        QVERIFY(!c.gunluk.aylar.contains(u"2026-12"_s));
        QCOMPARE(c.gunluk.okunamayan.value(u"2026-12"_s), QJsonValue(u"bozuk"_s));
        QCOMPARE(c.gunluk.aylar.value(u"2026-11"_s), k.gunluk.aylar.value(u"2026-11"_s));
        QCOMPARE(c.yaz(), sikiJson(j));   // aynen
        // Tek JSON'da "a" nesne değil: aylar bilinmez, eksik parça (C7); saklanacak girdi yok.
        j[u"a"_s] = 5;
        const EslemeKaydi d = EslemeKaydi::coz(sikiJson(j));
        QVERIFY(!d.bozuk && d.eksikParca && !d.gunlukEksik());
        QVERIFY(d.gunluk.aylar.isEmpty());
    }

    // Okunamayan tek ay girdisi (bloksuz, başlıksız kayıtta) kaydı s:3 tutar; kayıt karşılaştırması girdiyi de sayar.
    void test_okunamayan_ay_surum_ve_esitlik()
    {
        EslemeKaydi k = o::ornekKayit();
        QVERIFY(k.gerekliSurum() < 3);
        QVERIFY(!k.gunlukEksik());
        k.gunluk.okunamayan.insert(u"2026-12"_s, QJsonObject{{u"i"_s, u"gx"_s}, {u"c"_s, 5}});
        QVERIFY(k.gunlukEksik());
        QCOMPARE(k.gerekliSurum(), 3);
        QVERIFY(k != o::ornekKayit());
        QVERIFY(k.kimlikler().contains(u"gx"_s));
        const EslemeKaydi c = EslemeKaydi::parcalardan(nesne(k.parcalar()));
        QVERIFY(!c.bozuk && !c.eksikParca && c.gunlukEksik());
        QCOMPARE(c.okunanSurum, 3);
        QCOMPARE(c, k);
        QCOMPARE(c.parcalar(), k.parcalar());
        // Girdi anahtarının parçasında durur ("g:<anahtar>"; okunabilen ayla aynı kural).
        const QJsonObject parca = QJsonDocument::fromJson(k.parcalar().value(ayParcasi(u"2026-12"_s)).toUtf8()).object();
        QCOMPARE(parca.value(u"a"_s).toObject().value(u"2026-12"_s), k.gunluk.okunamayan.value(u"2026-12"_s));
        // Tek JSON'da da, okunabilen hiç ay yokken: girdi düşmez.
        QVERIFY(k.gunluk.aylar.isEmpty());
        const EslemeKaydi t = EslemeKaydi::coz(k.yaz());
        QVERIFY(!t.bozuk && t.gunlukEksik());
        QCOMPARE(t, k);
    }

    void test_eksik_ay_parcasi()
    {
        // Aralık'ın parçası inmemiş: "d"ye göre eksik; o parçadaki aylar okunmaz.
        const EslemeKaydi k = o::gunlukluKayit();
        QJsonObject oz = nesne(k.parcalar());
        oz.remove(ayParcasi(u"2026-12"_s));
        const EslemeKaydi c = EslemeKaydi::parcalardan(oz);
        QVERIFY(!c.bozuk && c.eksikParca);
        QVERIFY(!c.gunluk.aylar.contains(u"2026-12"_s));
        QCOMPARE(c.gunluk.baslik, u"g0"_s);
    }

    void test_kimlikler_gunlugu_icerir()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        const QSet<QString> s = k.kimlikler();
        for (const QString& id : {u"g0"_s, u"g10"_s, u"g11"_s, u"g12"_s}) QVERIFY2(s.contains(id), qPrintable(id));
        QVERIFY(!s.contains(QString()));
        QCOMPARE(s - o::ornekKayit().kimlikler(), (QSet<QString>{u"g0"_s, u"g10"_s, u"g11"_s, u"g12"_s}));
        // Bloğu henüz yazılmamış ay ("") kimlik değildir.
        EslemeKaydi bos = o::ornekKayit();
        bos.gunluk.aylar[u"2026-12"_s].katkilar[u"01"_s][u"x"_s] = GunKatkisi{1, 1, -1, 1, -1};
        QCOMPARE(bos.kimlikler(), o::ornekKayit().kimlikler());
    }

    void test_tasima_girdisi_gunlugu_icerir()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        const QSet<QString> s = k.tasimaGirdisi().okurBloklari;
        QCOMPARE(s - o::ornekKayit().tasimaGirdisi().okurBloklari,
            (QSet<QString>{u"g0"_s, u"g10"_s, u"g11"_s, u"g12"_s}));
        QVERIFY(!s.contains(QString()));
    }

    void test_katkilar_tam_tarihle()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        const GunlukKatkilari g = k.katkilar();
        QCOMPARE(g.keys(), (QStringList{u"2026-11-30"_s, u"2026-12-01"_s, u"2026-12-14"_s}));
        QCOMPARE(g.value(u"2026-11-30"_s), k.gunluk.aylar.value(u"2026-11"_s).katkilar.value(u"30"_s));
        QCOMPARE(g.value(u"2026-12-01"_s).size(), 2);
        QCOMPARE(g.value(u"2026-12-14"_s), k.gunluk.aylar.value(u"2026-12"_s).katkilar.value(u"14"_s));
        QVERIFY(EslemeKaydi{}.katkilar().isEmpty());
    }

    void test_bitirme_bicimi()
    {
        const EslemeKaydi k = o::gunlukluKayit();
        const QString j = k.yaz();
        const qint64 b1 = utc(10, 20, 18, 0), b2 = utc(12, 14, 8, 10);
        const QString bt = u"\"bt\":[[%1,24],[%2,-1]]"_s.arg(b1).arg(b2);
        QVERIFY2(j.contains(bt), qPrintable(j));
        // Eski tek değerli öğe okunur (bölüm bilinmiyor).
        const EslemeKaydi eski = EslemeKaydi::coz(QString(j).replace(bt, u"\"bt\":[%1,[%2,5]]"_s.arg(b1).arg(b2)));
        QVERIFY(!eski.bozuk);
        QCOMPARE(eski.bitirmeler, (QList<Bitirme>{{b1, -1}, {b2, 5}}));
        // Biçimi bozuk "bt" ve "g" baş parçayı bozar (aylardan farklı olarak tek parça).
        for (const QString& b : {u"\"bt\":[\"x\"]"_s, u"\"bt\":[[1,2,3]]"_s, u"\"bt\":[[1.5,2]]"_s, u"\"bt\":[[1,\"a\"]]"_s,
                 u"\"bt\":{}"_s, u"\"bt\":[1.5]"_s})
            QVERIFY2(EslemeKaydi::coz(QString(j).replace(bt, b)).bozuk, qPrintable(b));
        const QString g = u"\"g\":{\"b\":\"g0\",\"o\":\"01234567\",\"u\":\"0123456789ab\"}"_s;
        QVERIFY(j.contains(g));
        QVERIFY(EslemeKaydi::coz(QString(j).replace(g, u"\"g\":[]"_s)).bozuk);
        QVERIFY(EslemeKaydi::coz(QString(j).replace(g, u"\"g\":{\"b\":5}"_s)).bozuk);
    }
};

QTEST_GUILESS_MAIN(KayitSinamasi)
#include "tst_anytype_kayit.moc"
