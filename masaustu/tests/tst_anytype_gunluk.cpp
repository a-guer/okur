// Okuma günlüğü hesaplayıcısı (Aşama 3 Görev 2; Ek §4.1, C9, K3, K10–K13): okuma_kaydi'den gün katkıları, birleştirme,
// ay blokları ve satır biçimi. Biçim örnekleri (gunluk.json) yardimci/OrtakSenaryo.h'de; tst_anytype_ortak aynı
// örnekleri fikstüre yazar.

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/Varlik.h"

#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

#include <limits>
#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
namespace o = kelam::anytype::ortak;

namespace {

constexpr qint64 SN = 1000, DK = 60 * SN;
const QString SOZLER = u"herkul:risale:sozler"_s;

QByteArray aylar(const QList<GunlukAyi>& l) { return QJsonDocument(o::gunlukAylariJson(l)).toJson(QJsonDocument::Compact); }

QList<Bolum> sozler() { return o::basliklardanBolumler(o::sozlerBasliklari()); }

GunKatkisi katki(qint64 sure, qint64 bas, int basBolum, qint64 son, int sonBolum)
{
    return GunKatkisi{sure, bas, basBolum, son, sonBolum};
}

}  // namespace

class GunlukSinamasi : public QObject {
    Q_OBJECT

    QTemporaryDir dizin_;
    std::unique_ptr<Depo> depo_;
    int hlc_ = 0;

    void yaz(const QString& anahtar, const QJsonObject& belge)
    {
        depo_->yerelYaz(u"okuma_kaydi"_s, anahtar, belge, hlc());
    }
    QString hlc() { return Hlc::bicim(1'700'000'000'000 + ++hlc_, 0, u"cihazA"_s); }

private slots:
    void init()
    {
        depo_.reset();
        QVERIFY(dizin_.isValid());
        depo_ = std::make_unique<Depo>(dizin_.filePath(u"kelam-%1.sqlite"_s.arg(QTest::currentTestFunction())));
        QVERIFY(depo_->ac());
    }
    void cleanup() { depo_.reset(); }

    void test_bicim_ornekleri_data()
    {
        QTest::addColumn<int>("sira");
        const QList<o::GunlukOrnegi> l = o::gunlukOrnekleri();
        for (int i = 0; i < l.size(); ++i) QTest::newRow(qPrintable(l[i].ad)) << i;
    }
    void test_bicim_ornekleri()
    {
        sinama::kulliyatGerek();
        QFETCH(int, sira);
        const o::GunlukOrnegi g = o::gunlukOrnekleri().at(sira);
        QVERIFY(g.dilim().isValid());
        QCOMPARE(aylar(gunlukAylari(g.katkilar, sozler(), g.bitirmeler, g.dilim())), aylar(g.beklenen));
    }

    // A3-15: bitirme anı bir katkının aralığındaysa gün o katkının gün anahtarıdır; hesaplayan cihazın dilimi sonucu
    // değiştirmez (dilimleri farklı iki cihaz ay bloklarını birbirine yeniden yazmasın).
    void test_bitirme_gunu_katkinin_gununden()
    {
        sinama::kulliyatGerek();
        const QString B = cihazOzeti(u"B"_s);
        const qint64 bitirme = QDateTime(QDate(2026, 12, 31), QTime(22, 30), QTimeZone::UTC).toMSecsSinceEpoch();
        const GunlukKatkilari k{{u"2027-01-01"_s, {{B, katki(10 * DK, bitirme - 10 * DK, 32, bitirme, 32)}}}};
        const QByteArray tek = aylar({{u"2027-01"_s, {u"1 Oca 2027 · 10 dk · 33. Söz · Kitabı bitirdin"_s}}});
        for (const char* dilim : {"Europe/Istanbul", "Europe/Amsterdam", "America/Los_Angeles", "Pacific/Auckland", "UTC"})
            QCOMPARE(aylar(gunlukAylari(k, sozler(), {bitirme}, QTimeZone(dilim))), tek);
        // Aralığın bir ms dışı: dilim kuralına döner (Amsterdam'da 31 Ara 23:30).
        QCOMPARE(aylar(gunlukAylari(k, sozler(), {bitirme + 1}, QTimeZone("Europe/Amsterdam"))),
            aylar({{u"2026-12"_s, {u"31 Ara 2026 · Kitabı bitirdin"_s}}, {u"2027-01"_s, {u"1 Oca 2027 · 10 dk · 33. Söz"_s}}}));
        QCOMPARE(aylar(gunlukAylari(k, sozler(), {bitirme - 10 * DK - 1}, QTimeZone("Europe/Amsterdam"))),
            aylar({{u"2026-12"_s, {u"31 Ara 2026 · Kitabı bitirdin"_s}}, {u"2027-01"_s, {u"1 Oca 2027 · 10 dk · 33. Söz"_s}}}));
        // Başlangıcı bilinmeyen katkı (basZaman 0) aralık vermez.
        const GunlukKatkilari bassiz{{u"2027-01-01"_s, {{B, katki(10 * DK, 0, 32, bitirme, 32)}}}};
        QCOMPARE(aylar(gunlukAylari(bassiz, sozler(), {bitirme - DK}, QTimeZone("Europe/Amsterdam"))),
            aylar({{u"2026-12"_s, {u"31 Ara 2026 · Kitabı bitirdin"_s}}, {u"2027-01"_s, {u"1 Oca 2027 · 10 dk · 33. Söz"_s}}}));
        // Geçersiz gün anahtarlı katkı gün vermez; aralığı tutsa da dilim kuralı.
        const GunlukKatkilari bozuk{{u"bozuk"_s, {{B, katki(10 * DK, bitirme - 10 * DK, 32, bitirme, 32)}}}};
        QCOMPARE(aylar(gunlukAylari(bozuk, sozler(), {bitirme}, QTimeZone("Europe/Amsterdam"))),
            aylar({{u"2026-12"_s, {u"31 Ara 2026 · Kitabı bitirdin"_s}}}));
    }

    // Bozuk, çok büyük an (Android A2 denetimi M3): Qt'nin sınırı. Ölçüldü: qint64 ms aralığının tamamı Qt'de geçerli tarihtir
    // (en büyük an 292278994 yılına düşer); Qt geçersiz diye atmaz, Kotlin (java.time) gibi milyonlu yıla satır yazar. İki
    // istemci aynı davranır; makul aralık süzgeci ayrı karardır. Hesaplayıcı çökmez, satır "Kitabı bitirdin" satırıdır.
    void test_cok_buyuk_anda_qt_siniri()
    {
        const QTimeZone utc = QTimeZone::UTC;
        const qint64 enBuyuk = std::numeric_limits<qint64>::max(), enKucuk = std::numeric_limits<qint64>::min();
        for (const qint64 an : {enBuyuk, enKucuk, qint64(253'402'300'799'999), qint64(253'402'300'800'000)}) {
            QVERIFY2(QDateTime::fromMSecsSinceEpoch(an, utc).date().isValid(), qPrintable(QString::number(an)));
            const QList<GunlukAyi> l = gunlukAylari({}, sozler(), {an}, utc);
            QCOMPARE(l.size(), 1);
            QCOMPARE(l[0].satirlar.size(), 1);
            QVERIFY2(l[0].satirlar[0].endsWith(u"Kitabı bitirdin"_s), qPrintable(l[0].satirlar[0]));
        }
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(enBuyuk, utc).date().year(), 292278994);
        QCOMPARE(gunlukAylari({}, sozler(), {enBuyuk}, utc)[0].ay, u"292278994-08"_s);
    }

    void test_ek_satir_bicimi()
    {
        // Ek §4.1'in örnekleri birebir.
        QCOMPARE(gunSatiri(QDate(2026, 12, 14), 35 * DK, u"2. Söz"_s, u"3. Söz"_s, 0), u"14 Ara 2026 · 35 dk · 2. Söz → 3. Söz"_s);
        QCOMPARE(gunSatiri(QDate(2026, 12, 15), 70 * DK, u"3. Söz"_s, u"3. Söz"_s, 0), u"15 Ara 2026 · 1 sa 10 dk · 3. Söz"_s);
        QCOMPARE(gunSatiri(QDate(2027, 1, 2), 120 * DK, u"32. Söz"_s, u"33. Söz"_s, 2),
            u"2 Oca 2027 · 2 sa · 32. Söz → 33. Söz · Kitabı bitirdin (2. okuma)"_s);
        QCOMPARE(gunSatiri(QDate(2027, 1, 2), 50 * DK, u"32. Söz"_s, u"33. Söz"_s, 1),
            u"2 Oca 2027 · 50 dk · 32. Söz → 33. Söz · Kitabı bitirdin"_s);
        // Ad boşsa o uç yok; ikisi de boşsa ok ve adlar yok; süre 0 dk ise süre parçası yok.
        QCOMPARE(gunSatiri(QDate(2026, 12, 18), 15 * DK, u"6. Söz"_s, QString(), 0), u"18 Ara 2026 · 15 dk · 6. Söz"_s);
        QCOMPARE(gunSatiri(QDate(2026, 12, 19), 12 * DK, QString(), u"7. Söz"_s, 0), u"19 Ara 2026 · 12 dk · 7. Söz"_s);
        QCOMPARE(gunSatiri(QDate(2026, 12, 20), 8 * DK, QString(), QString(), 0), u"20 Ara 2026 · 8 dk"_s);
        QCOMPARE(gunSatiri(QDate(2026, 12, 25), 0, QString(), QString(), 1), u"25 Ara 2026 · Kitabı bitirdin"_s);
        QCOMPARE(gunSatiri(QDate(2026, 12, 25), 29 * SN, u"33. Söz"_s, u"33. Söz"_s, 3),
            u"25 Ara 2026 · 33. Söz · Kitabı bitirdin (3. okuma)"_s);
    }

    void test_sure_yuvarlama_sinirlari()
    {
        QCOMPARE(sureMetni(0), QString());
        QCOMPARE(sureMetni(29 * SN), QString());
        QCOMPARE(sureMetni(29 * SN + 999), QString());
        QCOMPARE(sureMetni(30 * SN), u"1 dk"_s);
        QCOMPARE(sureMetni(31 * SN), u"1 dk"_s);
        QCOMPARE(sureMetni(35 * DK), u"35 dk"_s);
        QCOMPARE(sureMetni(59 * DK + 29 * SN), u"59 dk"_s);
        QCOMPARE(sureMetni(59 * DK + 31 * SN), u"1 sa"_s);
        QCOMPARE(sureMetni(70 * DK), u"1 sa 10 dk"_s);
        QCOMPARE(sureMetni(120 * DK), u"2 sa"_s);
        QCOMPARE(sureMetni(121 * DK + 30 * SN), u"2 sa 2 dk"_s);
        QCOMPARE(sureMetni(-5 * DK), QString());
    }

    void test_ay_adlari_kisa_tarihten()
    {
        // Tarih parçası kisa_tarih::gun(QDate); gun(ms, dilim) aynı yardımcıdan geçer.
        for (int ay = 1; ay <= 12; ++ay) {
            const QDate g(2026, ay, 9);
            QCOMPARE(gunSatiri(g, 0, QString(), QString(), 0), kisa_tarih::gun(g));
            const qint64 ms = QDateTime(g, QTime(23, 59), o::gunlukDilimi()).toMSecsSinceEpoch();
            QCOMPARE(kisa_tarih::gun(g), kisa_tarih::gun(ms, o::gunlukDilimi()));
        }
        QCOMPARE(kisa_tarih::gun(QDate(2026, 2, 3)), u"3 Şub 2026"_s);
        // OkumaGunlugu.cpp'de ay tablosu yok (K3: tek yardımcı KisaTarih.cpp).
        QFile f(qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/masaustu/src/cekirdek/anytype/OkumaGunlugu.cpp"_s);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
        const QString kaynak = QString::fromUtf8(f.readAll());
        for (const QString& ad : {u"Oca"_s, u"Şub"_s, u"Ağu"_s, u"Eyl"_s, u"Ara"_s})
            QVERIFY2(!kaynak.contains(u'"' + ad + u'"'), qPrintable(ad));
    }

    void test_gecersiz_tarih_ve_dilim()
    {
        // Geçersiz tarih ay tablosunun dışını okumaz: boş dize (M3).
        QCOMPARE(kisa_tarih::gun(QDate()), QString());
        QCOMPARE(kisa_tarih::gun(QDate(2026, 13, 1)), QString());
        QCOMPARE(gunSatiri(QDate(), 10 * DK, QString(), QString(), 1), QString());
        // Geçersiz dilimle hesaplanan bitirme günü geçersizse satır olmaz; geçerliyse satır tarihle başlar.
        const qint64 bitirme = o::gunlukAni(2026, 12, 14, 10, 0);
        for (const GunlukAyi& ay : gunlukAylari({}, sozler(), {bitirme}, QTimeZone()))
            for (const QString& satir : ay.satirlar)
                QVERIFY2(!satir.isEmpty() && satir.front().isDigit(), qPrintable(satir));
    }

    void test_cihaz_ozeti() { QCOMPARE(cihazOzeti(u"cihazA"_s), ozet(u"cihazA"_s, 8)); }

    void test_yerel_katkilar_anahtari_sagdan_cozer()
    {
        yaz(u"herkul:risale:sozler:2026-12-14:cihazA"_s,
            QJsonObject{{u"duration"_s, 35 * DK}, {u"startTime"_s, 1000}, {u"startChapter"_s, 1}, {u"endTime"_s, 2000},
                {u"endChapter"_s, 2}});
        yaz(u"herkul:risale:sozler:2026-12-15:cihazB"_s,
            QJsonObject{{u"duration"_s, 5 * DK}, {u"startTime"_s, 3000}, {u"endTime"_s, 4000}});   // bölümsüz eski kayıt
        // Başka kitabın kaydı (kimliği bu kitabınkiyle başlasa da) atlanır.
        yaz(u"herkul:risale:sozler2:2026-12-14:cihazA"_s,
            QJsonObject{{u"duration"_s, DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}});
        yaz(u"herkul:risale:mektubat:2026-12-14:cihazA"_s,
            QJsonObject{{u"duration"_s, DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}});
        const GunlukKatkilari k = yerelKatkilar(*depo_, SOZLER);
        QCOMPARE(k.keys(), (QStringList{u"2026-12-14"_s, u"2026-12-15"_s}));
        QCOMPARE(k[u"2026-12-14"_s].keys(), QStringList{cihazOzeti(u"cihazA"_s)});
        QCOMPARE(k[u"2026-12-14"_s][cihazOzeti(u"cihazA"_s)], katki(35 * DK, 1000, 1, 2000, 2));
        QCOMPARE(k[u"2026-12-15"_s][cihazOzeti(u"cihazB"_s)], katki(5 * DK, 3000, -1, 4000, -1));
    }

    // Bütün kitapların katkıları tek geçişte: kitap başına yerelKatkilar ile aynı; uymayan ve silinen kayıt kitap da üretmez.
    void test_butun_katkilar_kitap_kitap()
    {
        const QString mektubat = u"herkul:risale:mektubat"_s;
        const auto b = [](qint64 dk) { return QJsonObject{{u"duration"_s, dk * DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}}; };
        yaz(SOZLER + u":2026-12-14:cihazA"_s, b(35));
        yaz(SOZLER + u":2026-12-14:cihazB"_s, b(5));
        yaz(mektubat + u":2026-12-15:cihazA"_s, b(7));
        yaz(u"herkul:risale:lemalar:cihazA"_s, b(1));   // tarihsiz
        yaz(u"herkul:risale:sualar:2026-12-14:cihazA"_s, b(1));
        depo_->yerelSil(u"okuma_kaydi"_s, u"herkul:risale:sualar:2026-12-14:cihazA"_s, hlc());
        const QHash<QString, GunlukKatkilari> h = butunYerelKatkilar(*depo_);
        QCOMPARE(QSet<QString>(h.keyBegin(), h.keyEnd()), (QSet<QString>{SOZLER, mektubat}));
        QCOMPARE(h[SOZLER][u"2026-12-14"_s].size(), 2);
        QCOMPARE(h[mektubat][u"2026-12-15"_s][cihazOzeti(u"cihazA"_s)], katki(7 * DK, 1, -1, 2, -1));
        for (const QString& k : {SOZLER, mektubat}) QCOMPARE(h[k], yerelKatkilar(*depo_, k));
    }

    void test_uymayan_anahtar_atlanir()
    {
        const QJsonObject b{{u"duration"_s, 10 * DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}};
        yaz(u"herkul:risale:sozler:2026-12-14:cihaz:x"_s, b);   // cihaz kimliğinde ':' (K12)
        yaz(u"herkul:risale:sozler:cihazA"_s, b);                // tarihsiz
        yaz(u"herkul:risale:sozler:2026-13-45:cihazA"_s, b);     // geçersiz tarih
        yaz(u"herkul:risale:sozler:2026-12-14:"_s, b);           // cihazsız
        yaz(u"herkul:risale:sozler:2026-12-16:cihazA"_s, b);     // uyan
        const GunlukKatkilari k = yerelKatkilar(*depo_, SOZLER);
        QCOMPARE(k.keys(), QStringList{u"2026-12-16"_s});
    }

    void test_bozuk_ve_silinen_kayit_atlanir()
    {
        yaz(u"herkul:risale:sozler:2026-12-10:cihazA"_s, QJsonObject{{u"startTime"_s, 1}, {u"endTime"_s, 2}});   // süresiz
        yaz(u"herkul:risale:sozler:2026-12-11:cihazA"_s,
            QJsonObject{{u"duration"_s, u"çok"_s}, {u"startTime"_s, 1}, {u"endTime"_s, 2}});
        yaz(u"herkul:risale:sozler:2026-12-12:cihazA"_s, QJsonObject{{u"duration"_s, DK}, {u"endTime"_s, 2}});
        yaz(u"herkul:risale:sozler:2026-12-13:cihazA"_s, QJsonObject{{u"duration"_s, DK}, {u"startTime"_s, 1}});
        yaz(u"herkul:risale:sozler:2026-12-14:cihazA"_s, QJsonObject{{u"duration"_s, DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}});
        yaz(u"herkul:risale:sozler:2026-12-16:cihazA"_s,
            QJsonObject{{u"duration"_s, -DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}});   // eksi süre
        depo_->yerelSil(u"okuma_kaydi"_s, u"herkul:risale:sozler:2026-12-14:cihazA"_s, hlc());
        // Bölüm alanı sayı değilse ya da eksiyse bilinmiyor (−1); kayıt atlanmaz.
        yaz(u"herkul:risale:sozler:2026-12-15:cihazA"_s,
            QJsonObject{{u"duration"_s, DK}, {u"startTime"_s, 1}, {u"endTime"_s, 2}, {u"startChapter"_s, u"üç"_s},
                {u"endChapter"_s, -4}});
        const GunlukKatkilari k = yerelKatkilar(*depo_, SOZLER);
        QCOMPARE(k.keys(), QStringList{u"2026-12-15"_s});
        QCOMPARE(k[u"2026-12-15"_s][cihazOzeti(u"cihazA"_s)], katki(DK, 1, -1, 2, -1));
    }

    // A3-19: ortak örnekler (gunluk.json, islem 'katkilariBirlestir').
    void test_birlesim_ornekleri_data()
    {
        QTest::addColumn<int>("sira");
        const QList<o::BirlesimOrnegi> l = o::birlesimOrnekleri();
        for (int i = 0; i < l.size(); ++i) QTest::newRow(qPrintable(l[i].ad)) << i;
    }
    void test_birlesim_ornekleri()
    {
        QFETCH(int, sira);
        const o::BirlesimOrnegi b = o::birlesimOrnekleri().at(sira);
        QCOMPARE(katkilariBirlestir(b.yerel, b.kayitta), b.beklenen);
    }

    // A3-19: gün × cihaz katkısı iki yanda da varsa süresi büyük olan kazanır (yerelde bayat kalmış kopya kayıttaki süreyi
    // kısaltmaz), eşitse yereldeki.
    void test_birlestirmede_suresi_buyuk_olan_kazanir()
    {
        const QString A = cihazOzeti(u"A"_s), B = cihazOzeti(u"B"_s);
        const GunlukKatkilari bayat{{u"2026-12-14"_s, {{A, katki(10 * DK, 10, 1, 15, 1)}, {B, katki(9 * DK, 30, 2, 40, 2)}}}};
        const GunlukKatkilari guncel{{u"2026-12-14"_s, {{A, katki(50 * DK, 10, 1, 70, 3)}, {B, katki(7 * DK, 30, 2, 38, 2)}}}};
        const GunlukKatkilari karisik{{u"2026-12-14"_s, {{A, katki(50 * DK, 10, 1, 70, 3)}, {B, katki(9 * DK, 30, 2, 40, 2)}}}};
        QCOMPARE(katkilariBirlestir(bayat, guncel), karisik);
        QCOMPARE(katkilariBirlestir(guncel, bayat), karisik);
        // Bir milisaniye uzun olan; eşitse yereldeki (öbür alanları farklı).
        const GunlukKatkilari x{{u"2026-12-14"_s, {{A, katki(10 * DK, 11, 1, 16, 2)}}}};
        const GunlukKatkilari y{{u"2026-12-14"_s, {{A, katki(10 * DK, 10, 1, 15, 1)}}}};
        const GunlukKatkilari y1{{u"2026-12-14"_s, {{A, katki(10 * DK + 1, 10, 1, 15, 1)}}}};
        QCOMPARE(katkilariBirlestir(x, y), x);
        QCOMPARE(katkilariBirlestir(y, x), y);
        QCOMPARE(katkilariBirlestir(x, y1), y1);
        QCOMPARE(katkilariBirlestir(y1, x), y1);
    }

    void test_birlestirmede_yerel_kazanir_kayittaki_kalir()
    {
        const QString A = cihazOzeti(u"A"_s), B = cihazOzeti(u"B"_s);
        const GunlukKatkilari yerel{{u"2026-12-14"_s, {{A, katki(30 * DK, 10, 1, 20, 2)}}},
            {u"2026-12-16"_s, {{A, katki(5 * DK, 50, 3, 60, 3)}}}};
        const GunlukKatkilari kayitta{{u"2026-12-14"_s, {{A, katki(10 * DK, 10, 1, 15, 1)}, {B, katki(7 * DK, 30, 2, 40, 2)}}},
            {u"2026-12-12"_s, {{B, katki(3 * DK, 5, 0, 6, 0)}}}};
        const GunlukKatkilari beklenen{{u"2026-12-12"_s, {{B, katki(3 * DK, 5, 0, 6, 0)}}},
            {u"2026-12-14"_s, {{A, katki(30 * DK, 10, 1, 20, 2)}, {B, katki(7 * DK, 30, 2, 40, 2)}}},
            {u"2026-12-16"_s, {{A, katki(5 * DK, 50, 3, 60, 3)}}}};
        QCOMPARE(katkilariBirlestir(yerel, kayitta), beklenen);
        QCOMPARE(katkilariBirlestir({}, kayitta), kayitta);
        QCOMPARE(katkilariBirlestir(yerel, {}), yerel);
    }

    void test_gunler_ve_aylar_sirali()
    {
        const QString A = cihazOzeti(u"A"_s);
        GunlukKatkilari k;
        for (const QString& g : {u"2027-02-01"_s, u"2026-12-31"_s, u"2027-01-15"_s, u"2026-12-01"_s, u"2027-01-02"_s})
            k[g][A] = katki(10 * DK, 0, -1, 0, -1);
        const QList<GunlukAyi> l = gunlukAylari(k, sozler(), {}, o::gunlukDilimi());
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[0].ay, u"2026-12"_s);
        QCOMPARE(l[0].satirlar, (QStringList{u"1 Ara 2026 · 10 dk"_s, u"31 Ara 2026 · 10 dk"_s}));
        QCOMPARE(l[1].ay, u"2027-01"_s);
        QCOMPARE(l[1].satirlar, (QStringList{u"2 Oca 2027 · 10 dk"_s, u"15 Oca 2027 · 10 dk"_s}));
        QCOMPARE(l[2].ay, u"2027-02"_s);
        QCOMPARE(l[2].satirlar, QStringList{u"1 Şub 2027 · 10 dk"_s});
        // Satır yoksa ay da yok; geçersiz gün anahtarı atlanır.
        GunlukKatkilari az{{u"2026-12-05"_s, {{A, katki(20 * SN, 0, -1, 0, -1)}}}, {u"bozuk"_s, {{A, katki(10 * DK, 0, -1, 0, -1)}}}};
        QVERIFY(gunlukAylari(az, sozler(), {}, o::gunlukDilimi()).isEmpty());
    }

    void test_iki_cihazin_suresi_toplanir_uclar_en_erken_en_gec()
    {
        sinama::kulliyatGerek();
        // Cihaz sırası (özet) zaman sırasından farklı: uçlar zamana göre seçilir.
        const QString A = cihazOzeti(u"A"_s), B = cihazOzeti(u"B"_s), C = cihazOzeti(u"C"_s);
        const auto an = [](int s, int d) { return o::gunlukAni(2026, 12, 14, s, d); };
        GunlukKatkilari k;
        k[u"2026-12-14"_s][A] = katki(20 * DK, an(12, 0), 4, an(12, 30), 5);
        k[u"2026-12-14"_s][B] = katki(15 * DK, an(8, 0), 1, an(8, 20), 2);     // en erken başlayan
        k[u"2026-12-14"_s][C] = katki(25 * DK + 10 * SN, an(20, 0), 6, an(22, 0), 9);   // en geç biten
        const QList<GunlukAyi> l = gunlukAylari(k, sozler(), {}, o::gunlukDilimi());
        QCOMPARE(aylar(l), aylar({{u"2026-12"_s, {u"14 Ara 2026 · 1 sa · 2. Söz → 10. Söz"_s}}}));
    }

    void test_bitirme_gunu_verilen_dilimde()
    {
        // Aynı an UTC'de 14 Ara, İstanbul'da 15 Ara (C9): cihazın yerel dilimi açıkça verilir.
        const qint64 bitirme = QDateTime(QDate(2026, 12, 14), QTime(21, 30), QTimeZone::UTC).toMSecsSinceEpoch();
        const QList<Bolum> b = sozler();
        QCOMPARE(aylar(gunlukAylari({}, b, {bitirme}, QTimeZone::UTC)),
            aylar({{u"2026-12"_s, {u"14 Ara 2026 · Kitabı bitirdin"_s}}}));
        QCOMPARE(aylar(gunlukAylari({}, b, {bitirme}, o::gunlukDilimi())),
            aylar({{u"2026-12"_s, {u"15 Ara 2026 · Kitabı bitirdin"_s}}}));
    }

    void test_bitirme_sirasi_okuma_sayisi()
    {
        const QList<qint64> bitirmeler{o::gunlukAni(2025, 5, 1, 10, 0), o::gunlukAni(2026, 1, 1, 10, 0),
            o::gunlukAni(2026, 6, 1, 10, 0)};
        const QList<GunlukAyi> l = gunlukAylari({}, sozler(), bitirmeler, o::gunlukDilimi());
        QCOMPARE(aylar(l), aylar({{u"2025-05"_s, {u"1 May 2025 · Kitabı bitirdin"_s}},
                                {u"2026-01"_s, {u"1 Oca 2026 · Kitabı bitirdin (2. okuma)"_s}},
                                {u"2026-06"_s, {u"1 Haz 2026 · Kitabı bitirdin (3. okuma)"_s}}}));
    }

    void test_sozler_bolum_adlari()
    {
        sinama::kulliyatGerek();
        const QList<Bolum> b = sozler();
        QCOMPARE(b.size(), 36);
        QCOMPARE(bolumAraligi(b, 0, 0), u"1. Söz"_s);
        QCOMPARE(bolumAraligi(b, 2, 2), u"3. Söz"_s);
        QCOMPARE(bolumAraligi(b, 32, 32), u"33. Söz"_s);
        QCOMPARE(bolumAraligi(b, 35, 35), u"Fihrist"_s);
        QCOMPARE(bolumAraligi(b, 1, 3), u"2.–4. Söz"_s);   // aralık biçimi değişmedi (A1)
    }
};

QTEST_GUILESS_MAIN(GunlukSinamasi)
#include "tst_anytype_gunluk.moc"
