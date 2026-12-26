// Kitap özellikleri, bitirme ve Durum (Aşama 3 Görev 3; Ek §4.2, §4.3; ruling A3-1: K3, K4, K15, K16). Örnekler
// (ozellikler.json) yardimci/OrtakSenaryo.h'de; tst_anytype_ortak aynı örnekleri fikstüre yazar.

#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/KitapOzellikleri.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/Varlik.h"

#include <QJsonDocument>
#include <QtTest>

#include <cmath>
#include <limits>
#include <numeric>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
namespace o = kelam::anytype::ortak;

namespace {

QByteArray json(const QJsonObject& x) { return QJsonDocument(x).toJson(QJsonDocument::Compact); }
QByteArray json(const QList<Bitirme>& l) { return QJsonDocument(o::bitirmelerJson(l)).toJson(QJsonDocument::Compact); }
QList<Bitirme> eski(const QList<qint64>& l)
{
    QList<Bitirme> r;
    for (qint64 x : l) r << Bitirme{x, -1};
    return r;
}

o::OzellikOrnegi ornek(const QString& ad)
{
    sinama::kulliyatGerek();
    for (const o::OzellikOrnegi& x : o::ozellikOrnekleri())
        if (x.ad == ad) return x;
    qFatal("ozellik örneği yok: %s", qPrintable(ad));
}

o::SayimOrnegi sayim(const QString& ad)
{
    sinama::kulliyatGerek();
    for (const o::SayimOrnegi& x : o::sayimOrnekleri())
        if (x.ad == ad) return x;
    qFatal("sayım örneği yok: %s", qPrintable(ad));
}

// Örneğin beklenen sonucu birebir.
bool dogrula(const o::OzellikOrnegi& x)
{
    const KitapOzellikSonucu s = kitapOzellikleri(x.girdi);
    if (json(s.ozellikler) != json(x.beklenen)) {
        qWarning().noquote() << x.ad << "\n  bulunan:" << json(s.ozellikler) << "\n  beklenen:" << json(x.beklenen);
        return false;
    }
    if (s.bitirmeler != x.beklenenBitirmeler) {
        qWarning().noquote() << x.ad << "bitirmeler" << json(s.bitirmeler) << "beklenen" << json(x.beklenenBitirmeler);
        return false;
    }
    return true;
}

int say(const o::SayimOrnegi& x)
{
    return x.islem == u"notSayisi"_s ? notSayisi(x.isaretler, o::sozlerIlkBolumleri()) : vurguSayisi(x.isaretler);
}

}  // namespace

class OzellikSinamasi : public QObject {
    Q_OBJECT

private slots:
    void test_ornekler_data()
    {
        sinama::kulliyatGerek();
        QTest::addColumn<int>("sira");
        const QList<o::OzellikOrnegi> l = o::ozellikOrnekleri();
        for (int i = 0; i < l.size(); ++i) QTest::newRow(qPrintable(l[i].ad)) << i;
    }
    void test_ornekler()
    {
        QFETCH(int, sira);
        QVERIFY(dogrula(o::ozellikOrnekleri().at(sira)));
    }

    void test_sayim_ornekleri_data()
    {
        sinama::kulliyatGerek();
        QTest::addColumn<int>("sira");
        const QList<o::SayimOrnegi> l = o::sayimOrnekleri();
        for (int i = 0; i < l.size(); ++i) QTest::newRow(qPrintable(l[i].ad)) << i;
    }
    void test_sayim_ornekleri()
    {
        QFETCH(int, sira);
        const o::SayimOrnegi x = o::sayimOrnekleri().at(sira);
        QCOMPARE(say(x), x.beklenen);
    }

    void test_sozler_uzunluklari()
    {
        sinama::kulliyatGerek();
        const QList<int>& l = o::sozlerBolumUzunluklari();
        QCOMPARE(l.size(), 36);
        for (int x : l) QVERIFY(x > 0);
    }

    void test_yuzde_doksan_metin_bitirmedir()
    {
        sinama::kulliyatGerek();
        const QList<int>& L = o::sozlerBolumUzunluklari();
        const o::OzellikOrnegi az = ornek(u"yuzde_doksan_metin_bitirmedir_89"_s);
        const o::OzellikOrnegi tam = ornek(u"yuzde_doksan_metin_bitirmedir_90"_s);
        const double a = buOkumadaOran(L, az.girdi.okunan, std::nullopt), t = buOkumadaOran(L, tam.girdi.okunan, std::nullopt);
        QVERIFY2(a >= 0.89 && a < BITIRME_ORANI, qPrintable(QString::number(a)));
        QVERIFY2(t >= BITIRME_ORANI && t < 0.91, qPrintable(QString::number(t)));
        QCOMPARE(yeniBitirme(L, az.girdi.okunan, {}), std::nullopt);
        // Anı sayılan kayıtların en büyük son'u: sonradan yeniden açılan 5. bölüm, sıradaki son bölüm (35.) değil; bölümü
        // o kaydınki.
        QCOMPARE(yeniBitirme(L, tam.girdi.okunan, {}), std::optional<Bitirme>(Bitirme{o::utcAni(2026, 12, 3, 21, 15), 5}));
        QVERIFY(dogrula(az));
        QVERIFY(dogrula(tam));
    }

    void test_sona_atlamak_bitirme_degil()
    {
        const o::OzellikOrnegi x = ornek(u"sona_atlamak_bitirme_degil"_s);
        QVERIFY(buOkumadaOran(x.girdi.bolumUzunluklari, x.girdi.okunan, std::nullopt) < 0.1);
        QCOMPARE(yeniBitirme(x.girdi.bolumUzunluklari, x.girdi.okunan, {}), std::nullopt);
        QVERIFY(dogrula(x));
    }

    void test_kucuk_son_bolum_okunmadan_bitirme() { QVERIFY(dogrula(ornek(u"kucuk_son_bolum_okunmadan_bitirme"_s))); }

    void test_ikinci_okuma_ikinci_bitirme()
    {
        const o::OzellikOrnegi x = ornek(u"ikinci_okuma_ikinci_bitirme"_s);
        // Bu okuma: ilk bitirmeden sonra son'u ilerleyenler (35. bölümün son'u tam bitirme anında: sayılmaz).
        const double oran = buOkumadaOran(x.girdi.bolumUzunluklari, x.girdi.okunan, x.girdi.bitirmeler.constLast().an);
        const QList<int>& L = o::sozlerBolumUzunluklari();
        const qint64 toplam = std::accumulate(L.cbegin(), L.cend(), qint64(0));
        QCOMPARE(oran, double(toplam - L[35]) / double(toplam));
        QVERIFY(dogrula(x));
    }

    void test_yirmi_dort_saatte_tek_bitirme()
    {
        QVERIFY(dogrula(ornek(u"yirmi_dort_saatte_tek_bitirme"_s)));
        const o::OzellikOrnegi yeniden = ornek(u"yirmi_dort_saatte_tek_bitirme_yeniden"_s);
        QVERIFY(dogrula(yeniden));
        // Oran %100, ama aday (en büyük son) son bitirmeden 18,5 saat sonra: yeni bitirme yok.
        QCOMPARE(buOkumadaOran(yeniden.girdi.bolumUzunluklari, yeniden.girdi.okunan, yeniden.girdi.bitirmeler.constLast().an), 1.0);
        QCOMPARE(yeniBitirme(yeniden.girdi.bolumUzunluklari, yeniden.girdi.okunan, yeniden.girdi.bitirmeler), std::nullopt);
        // A3-7: birleşmeyle düşen tam okuma Durum'u "Okunuyor"a çekmez.
        QCOMPARE(kitapOzellikleri(yeniden.girdi).ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        constexpr qint64 SA = 3'600'000;
        const qint64 t = o::utcAni(2026, 12, 20, 10, 0);
        // Sıralanır; kalan bir öncekinden 24 saatten az sonraysa düşer (kalanla karşılaştırılır, düşenle değil).
        QCOMPARE(bitirmeleriBirlestir(eski({t + 40 * SA, t + 20 * SA, t})), eski({t, t + 40 * SA}));
        QCOMPARE(bitirmeleriBirlestir(eski({t, t, t + 24 * SA - 1, t + 24 * SA})), eski({t, t + 24 * SA}));
        QCOMPARE(bitirmeleriBirlestir({}), QList<Bitirme>{});
        // Kalan bitirme bölümüyle kalır; aynı anda büyük bölüm kalır (yeniBitirme'nin eşitlik kuralı), bilinen bölüm −1'i
        // yener.
        QCOMPARE(bitirmeleriBirlestir({{t + 5 * SA, 7}, {t, 24}, {t, 3}, {t + 30 * SA, -1}, {t + 30 * SA, 9}}),
            (QList<Bitirme>{{t, 24}, {t + 30 * SA, 9}}));
        QCOMPARE(bitirmeleriBirlestir({{t, -1}, {t, 2}}), (QList<Bitirme>{{t, 2}}));
        QCOMPARE(bitirmeleriBirlestir({{t, 2}, {t, -1}}), (QList<Bitirme>{{t, 2}}));
        // Ortak örnekler (ozellikler.json).
        const auto birlestirme = o::birlestirmeOrnekleri();
        QCOMPARE(birlestirme.size(), 3);
        QCOMPARE(bitirmeleriBirlestir(birlestirme[0].second), eski({t, t + 40 * SA}));
        QCOMPARE(bitirmeleriBirlestir(birlestirme[1].second), eski({t, t + 24 * SA}));
        QCOMPARE(bitirmeleriBirlestir(birlestirme[2].second), (QList<Bitirme>{{t, 24}, {t + 30 * SA, 9}}));
    }

    void test_durum_bitirme_kuyrugu()
    {
        // A3-6: bitirmeden sonra ilk kez okunan kuyruk (Konferans, Fihrist) Durum'a girmez; bitirme kuralı aynı.
        const o::OzellikOrnegi x = ornek(u"durum_bitirme_kuyrugu"_s);
        const qint64 b = x.girdi.bitirmeler.constLast().an;
        const double sonra = buOkumadaOran(x.girdi.bolumUzunluklari, x.girdi.okunan, b);
        QVERIFY2(sonra >= DURUM_ORANI && sonra < BITIRME_ORANI, qPrintable(QString::number(sonra)));
        QCOMPARE(yeniBitirme(x.girdi.bolumUzunluklari, x.girdi.okunan, x.girdi.bitirmeler), std::nullopt);
        QVERIFY(dogrula(x));
    }

    void test_tam_sinirlar()
    {
        // Tam 24 saat sonra yeni bitirme; tam %90 bitirme; tam %10 Okunuyor.
        const o::OzellikOrnegi gun = ornek(u"yeni_bitirme_tam_24sa"_s);
        QCOMPARE(yeniBitirme(gun.girdi.bolumUzunluklari, gun.girdi.okunan, gun.girdi.bitirmeler),
            std::optional<Bitirme>(Bitirme{gun.girdi.bitirmeler.constLast().an + BITIRME_BIRLESME_MS, 1}));
        QVERIFY(dogrula(gun));
        const o::OzellikOrnegi doksan = ornek(u"bitirme_tam_yuzde_doksan"_s);
        QCOMPARE(buOkumadaOran(doksan.girdi.bolumUzunluklari, doksan.girdi.okunan, std::nullopt), BITIRME_ORANI);
        QVERIFY(dogrula(doksan));
        const o::OzellikOrnegi on = ornek(u"durum_tam_yuzde_on"_s);
        QCOMPARE(buOkumadaOran(on.girdi.bolumUzunluklari, on.girdi.okunan, on.girdi.bitirmeler.constLast().an), DURUM_ORANI);
        QVERIFY(dogrula(on));
    }

    void test_durum_esigi_gecen_bolumun_devami()
    {
        // Görev 4: bitirmeye eşiği geçen bölüm (Yirmi Beşinci Söz, tek başına > %10) yazılır; Durum o bölümün bitirmeden
        // sonraki devamını yeniden okuma saymaz. Bölümü bilinmeyen (eski biçimli) bitirmede kural eskisi gibi.
        const o::OzellikOrnegi ilk = ornek(u"esigi_gecen_bolum_bitirmeye_yazilir"_s);
        const QList<int>& L = ilk.girdi.bolumUzunluklari;
        const qint64 toplam = std::accumulate(L.cbegin(), L.cend(), qint64(0));
        QVERIFY(double(L[24]) / double(toplam) > DURUM_ORANI);
        QCOMPARE(yeniBitirme(L, ilk.girdi.okunan, {}), std::optional<Bitirme>(ilk.beklenenBitirmeler.constFirst()));
        QCOMPARE(ilk.beklenenBitirmeler.constFirst().bolum, 24);
        QVERIFY(dogrula(ilk));
        const o::OzellikOrnegi devam = ornek(u"durum_esigi_gecen_bolumun_devami"_s);
        const double sonra = buOkumadaOran(L, devam.girdi.okunan, devam.girdi.bitirmeler.constLast().an);
        QVERIFY2(sonra >= DURUM_ORANI && sonra < BITIRME_ORANI, qPrintable(QString::number(sonra)));
        QVERIFY(dogrula(devam));
        const o::OzellikOrnegi bilinmiyor = ornek(u"durum_esigi_gecen_bolum_bilinmiyor"_s);
        QCOMPARE(bilinmiyor.girdi.okunan, devam.girdi.okunan);
        QCOMPARE(kitapOzellikleri(bilinmiyor.girdi).ozellikler.value(u"okur_durum"_s).toString(), u"Okunuyor"_s);
        QVERIFY(dogrula(bilinmiyor));
    }

    void test_durum_bitti_sonra_okunuyor()
    {
        QVERIFY(dogrula(ornek(u"durum_bitti_sonra_okunuyor_5"_s)));
        QVERIFY(dogrula(ornek(u"durum_bitti_sonra_okunuyor_15"_s)));
    }

    void test_baslama_geri_gitmez()
    {
        QVERIFY(dogrula(ornek(u"baslama_geri_gitmez"_s)));
        QVERIFY(dogrula(ornek(u"baslama_en_erken_kaynaktan"_s)));
        QVERIFY(dogrula(ornek(u"sure_sifir_katki_baslama_degil"_s)));
        // Kayıttaki değer motorun okuma biçiminde de (milisaniyeli ISO) okunur.
        QVERIFY(dogrula(ornek(u"onceki_tarih_milisaniyeli"_s)));
    }

    void test_son_okuma_ileri_gider() { QVERIFY(dogrula(ornek(u"son_okuma_ileri_gider"_s))); }

    void test_tarih_kaynagi_yoksa_yazilmaz()
    {
        const o::OzellikOrnegi x = ornek(u"tarih_kaynagi_yoksa_yazilmaz"_s);
        QVERIFY(dogrula(x));
        const QJsonObject s = kitapOzellikleri(x.girdi).ozellikler;
        QVERIFY(!s.contains(u"okur_baslama"_s));
        QVERIFY(!s.contains(u"okur_son_okuma"_s));
        QVERIFY(!s.contains(u"okur_bitirme"_s));
    }

    void test_ilerleme_yuvarlanir_ve_sinirlanir()
    {
        QVERIFY(dogrula(ornek(u"ilerleme_yuvarlanir_ve_sinirlanir_yarim"_s)));
        QVERIFY(dogrula(ornek(u"ilerleme_yuvarlanir_ve_sinirlanir_ust"_s)));
        QVERIFY(dogrula(ornek(u"ilerleme_yuvarlanir_ve_sinirlanir_alt"_s)));
        // Sayı olmayan ilerleme 0, sonsuz sınıra.
        OzellikGirdisi g;
        g.kitap.ilerleme = std::numeric_limits<double>::quiet_NaN();
        QCOMPARE(kitapOzellikleri(g).ozellikler.value(u"okur_ilerleme"_s), QJsonValue(0));
        g.kitap.ilerleme = std::numeric_limits<double>::infinity();
        QCOMPARE(kitapOzellikleri(g).ozellikler.value(u"okur_ilerleme"_s), QJsonValue(100));
    }

    // A3-14: oran önce 32 bit float'a iner; yarıma yakın değerlerde telefonla (Float) aynı tam sayı.
    void test_ilerleme_float_uzerinden()
    {
        for (const QString& ad : {u"ilerleme_float_yarim_0345"_s, u"ilerleme_float_034495"_s, u"ilerleme_float_yarim_0005"_s,
                 u"ilerleme_float_yarim_0015"_s})
            QVERIFY2(dogrula(ornek(ad)), qPrintable(ad));
        const auto yuzde = [](double ilerleme) {
            OzellikGirdisi g;
            g.kitap.ilerleme = ilerleme;
            return kitapOzellikleri(g).ozellikler.value(u"okur_ilerleme"_s).toInt(-1);
        };
        // Masaüstünün double'ı ile telefonun o double'dan indirdiği Float aynı yüzdeyi verir.
        for (int i = 0; i <= 100'000; ++i) {
            const double d = i / 100'000.0;
            if (yuzde(d) != yuzde(double(float(d)))) QFAIL(qPrintable(u"ayrışan ilerleme: %1"_s.arg(d, 0, 'g', 17)));
        }
        QCOMPARE(yuzde(0.345), 34);
        QCOMPARE(yuzde(0.125), 13);   // float'ta tam: yarım yukarı
        QCOMPARE(yuzde(0.995), 100);
        QCOMPARE(yuzde(1e300), 100);
        QCOMPARE(yuzde(-1e300), 0);
        QCOMPARE(yuzde(-std::numeric_limits<double>::infinity()), 0);
    }

    void test_sifir_ve_eksi_an_baslama_degil()
    {
        const o::OzellikOrnegi x = ornek(u"sifir_ve_eksi_an_baslama_degil"_s);
        QVERIFY(dogrula(x));
        const QJsonObject s = kitapOzellikleri(x.girdi).ozellikler;
        QVERIFY(!s.contains(u"okur_baslama"_s));
        QVERIFY(!s.contains(u"okur_son_okuma"_s));
        QVERIFY(dogrula(ornek(u"sifir_an_yaninda_gecerli_baslama"_s)));
    }

    void test_not_sayisi_iki_bolum_ayni_ofset()
    {
        const o::SayimOrnegi x = sayim(u"not_sayisi_iki_bolum_ayni_ofset"_s);
        const QList<Bolum>& b = o::sozlerIlkBolumleri();
        // Ön koşul: iki not ayrı bölümlerde, sayfaları aynı ofsette başlıyor.
        QVERIFY(x.isaretler[0].bolum != x.isaretler[1].bolum);
        QCOMPARE(notSayfasi(b[0], x.isaretler[0]).bas, notSayfasi(b[1], x.isaretler[1]).bas);
        QCOMPARE(say(x), 2);
    }

    void test_not_sayisi_sayfa_basina_bir()
    {
        const o::SayimOrnegi x = sayim(u"not_sayisi_sayfa_basina_bir"_s);
        const QList<Bolum>& b = o::sozlerIlkBolumleri();
        QCOMPARE(b.size(), 3);
        // Ön koşul: ilk iki vurgusuz not aynı sayfada, dördüncü sonraki sayfada.
        QCOMPARE(notSayfasi(b[1], x.isaretler[0]), notSayfasi(b[1], x.isaretler[1]));
        QVERIFY(notSayfasi(b[1], x.isaretler[3]) != notSayfasi(b[1], x.isaretler[0]));
        QCOMPARE(say(x), x.beklenen);
        QCOMPARE(say(sayim(u"not_sayisi_aralik_disi_bolum"_s)), 3);
    }

    void test_vurgu_sayisi_not_rengini_saymaz() { QCOMPARE(say(sayim(u"vurgu_sayisi_not_rengini_saymaz"_s)), 4); }

    void test_eski_renkli_vurgu_sayilir() { QCOMPARE(say(sayim(u"eski_renkli_vurgu"_s)), 2); }

    void test_kelime_sayisi_bilinmiyorsa_yazilmaz()
    {
        const o::OzellikOrnegi x = ornek(u"kelime_sayisi_bilinmiyorsa_yazilmaz"_s);
        QVERIFY(dogrula(x));
        QVERIFY(!kitapOzellikleri(x.girdi).ozellikler.contains(u"okur_kelime_sayisi"_s));
    }

    void test_rfc3339_utc()
    {
        for (const auto& [ms, metin] : o::rfc3339Ornekleri()) QCOMPARE(kisa_tarih::rfc3339(ms), metin);
    }

    void test_bu_okumada_oran_sinirlari()
    {
        // Aralık dışı bölüm sayılmaz; aynı bölümün iki kaydı bir kez; toplam 0 → 0.
        QCOMPARE(buOkumadaOran({10, 30}, {{-1, 1, 1}, {2, 1, 1}, {1, 1, 1}, {1, 2, 2}}, std::nullopt), 0.75);
        QCOMPARE(buOkumadaOran({0, 0}, {{0, 1, 1}}, std::nullopt), 0.0);
        QCOMPARE(buOkumadaOran({}, {}, std::nullopt), 0.0);
        // Son bitirme verilince yalnız son'u ondan büyük olanlar.
        QCOMPARE(buOkumadaOran({10, 30}, {{0, 1, 5}, {1, 1, 6}}, 5), 0.75);
        QCOMPARE(yeniBitirme({10, 30}, {{0, 1, 5}, {1, 1, 6}}, {}), std::optional<Bitirme>(Bitirme{6, 1}));
        // Eşit son'da büyük sıra eşiği geçen bölüm sayılır.
        QCOMPARE(yeniBitirme({10, 30}, {{1, 1, 6}, {0, 1, 6}}, {}), std::optional<Bitirme>(Bitirme{6, 1}));
    }

    // ozellik_degeri::ayniDeger: motorun okuma biçimine dayanıklı karşılaştırma (C2; Görev 5'in iki kuralı: sayıda yok ↔ 0,
    // seçimde ad ↔ tek öğeli ad dizisi — heart v0.51.15 "Okunuyor" yazılanı ["Okunuyor"] okutur).
    void test_ayni_deger_kurallari_data()
    {
        QTest::addColumn<QJsonValue>("a");
        QTest::addColumn<QJsonValue>("b");
        QTest::addColumn<bool>("ayni");
        const QJsonValue yok(QJsonValue::Undefined), null(QJsonValue::Null);
        QTest::newRow("yok ve 0") << yok << QJsonValue(0) << true;
        QTest::newRow("null ve 0") << null << QJsonValue(0) << true;
        QTest::newRow("yok ve 0.0") << yok << QJsonValue(0.0) << true;
        QTest::newRow("yok ve 1") << yok << QJsonValue(1) << false;
        QTest::newRow("false ve 0") << QJsonValue(false) << QJsonValue(0) << false;
        QTest::newRow("bos dize ve 0") << QJsonValue(QString()) << QJsonValue(0) << false;
        QTest::newRow("0 ve 0") << QJsonValue(0) << QJsonValue(0) << true;
        QTest::newRow("0 ve 1") << QJsonValue(0) << QJsonValue(1) << false;
        QTest::newRow("yok ve false") << yok << QJsonValue(false) << true;
        QTest::newRow("yok ve true") << yok << QJsonValue(true) << false;
        QTest::newRow("secim: ad ve tek ogeli dizi") << QJsonValue(u"Okunuyor"_s) << QJsonValue(QJsonArray{u"Okunuyor"_s}) << true;
        QTest::newRow("secim: baska ad") << QJsonValue(u"Okunuyor"_s) << QJsonValue(QJsonArray{u"Bitti"_s}) << false;
        QTest::newRow("secim: bos dizi") << QJsonValue(u"Okunuyor"_s) << QJsonValue(QJsonArray()) << false;
        QTest::newRow("secim: iki ogeli dizi") << QJsonValue(u"Okunuyor"_s) << QJsonValue(QJsonArray{u"Okunuyor"_s, u"Bitti"_s}) << false;
        QTest::newRow("secim: sayi ogeli dizi") << QJsonValue(u"1"_s) << QJsonValue(QJsonArray{1}) << false;
        QTest::newRow("secim: nesne ad degildir") << QJsonValue(u"Okunuyor"_s) << QJsonValue(QJsonObject{{u"name"_s, u"Okunuyor"_s}}) << false;
        QTest::newRow("iki dizi") << QJsonValue(QJsonArray{u"a"_s}) << QJsonValue(QJsonArray{u"a"_s}) << true;
        QTest::newRow("bos dizi ve yok") << QJsonValue(QJsonArray()) << yok << true;
        QTest::newRow("tarih ms'li") << QJsonValue(u"2026-12-14T09:30:00Z"_s) << QJsonValue(u"2026-12-14T09:30:00.000Z"_s) << true;
        QTest::newRow("tarih baska an") << QJsonValue(u"2026-12-14T09:30:00Z"_s) << QJsonValue(u"2026-12-14T09:30:01.000Z"_s) << false;
        QTest::newRow("metin") << QJsonValue(u"Yazar"_s) << QJsonValue(u"Yazar"_s) << true;
        QTest::newRow("metin baska") << QJsonValue(u"Yazar"_s) << QJsonValue(u"yazar"_s) << false;
    }
    void test_ayni_deger_kurallari()
    {
        QFETCH(QJsonValue, a);
        QFETCH(QJsonValue, b);
        QFETCH(bool, ayni);
        QCOMPARE(ozellik_degeri::ayniDeger(a, b), ayni);
        QCOMPARE(ozellik_degeri::ayniDeger(b, a), ayni);   // simetrik
        QVERIFY(!ozellik_degeri::bos(QJsonValue(0)));      // 0 boş değildir (yalnız karşılaştırmada yok ile aynı)
    }
};

QTEST_GUILESS_MAIN(OzellikSinamasi)
#include "tst_anytype_ozellikler.moc"
