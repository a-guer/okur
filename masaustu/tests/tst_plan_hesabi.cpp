// Okuma araçları Task 10: plan hesabı (Android herkul/readingplan birebir) ve Plan ekranı türetmeleri.
// Android sınamalarının karşılıkları aynı değerlerle: ReadingPlanEvaluatorTest, ReadingDayClockTest, ReadingForestTest
// (isTodayComplete/todayGrowth), ReadingPositionParserTest. Türetmeler sahte SayfaBilgisi'yle: her bölüm 10 000
// karakter, her 100 karakter bir basılı sayfa (s = bölüm × 100 + ofset / 100 + 1). PlanDenetleyici gerçek VeriVekili
// (geçici dizin) ve gerçek külliyatla.

#include <QtTest>

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>
#include <QTimeZone>

#include <memory>

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/PlanDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanHesabi.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

using T = PlanDurumTuru;

bool bekle(const std::function<bool()>& kosul, int ms = 60000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (kosul())
            return true;
        QTest::qWait(5);
    }
    return false;
}

// ReadingPlanEvaluatorTest.day: href "chapter-<n>.xhtml", exact "x", progression 0.
PlanGunu gun(int gunNo, const QString& tarih, int bolum, int textPosition, int textLength = 10'000)
{
    PlanGunu g;
    g.gun = gunNo;
    g.tarih = QDate::fromString(tarih, Qt::ISODate);
    g.bolum = bolum;
    g.href = u"chapter-%1.xhtml"_s.arg(bolum);
    g.konum = QJsonObject{{u"version"_s, 2},          {u"href"_s, g.href},       {u"textPosition"_s, textPosition},
                          {u"textLength"_s, textLength}, {u"exact"_s, u"x"_s}, {u"progression"_s, 0.0}};
    g.kumulatifKelime = gunNo * 2000;
    return g;
}

// Sep 16: chapter 0 @ 1000, Sep 17: chapter 0 @ 2000, Sep 18: chapter 1 @ 500
const QList<PlanGunu> GUNLER = {gun(1, u"2026-09-16"_s, 0, 1000), gun(2, u"2026-09-17"_s, 0, 2000),
                                gun(3, u"2026-09-18"_s, 1, 500)};

// Sonsuz Nur 1, days 4-5.
const QList<PlanGunu> BOLUM_ASAN = {gun(4, u"2026-09-21"_s, 8, 14663, 19866), gun(5, u"2026-09-22"_s, 9, 12147, 28650)};

// ---- Sahte sayfa düzeni: her bölüm 10 000 karakter, 100 sayfa ----
constexpr int BOLUM = 10'000;

OkumaYeri sayfaYeri(int sayfa) { return {(sayfa - 1) / 100, ((sayfa - 1) % 100) * 100}; }

SayfaBilgisi sahteSayfalar()
{
    SayfaBilgisi s;
    s.basiliNo = [](int bolum, int ofset) -> std::optional<int> { return bolum * 100 + ofset / 100 + 1; };
    s.sonSayfaBasi = [](int) -> std::optional<int> { return BOLUM - 100; };
    s.bolumBasligi = [](int bolum) { return u"Söz %1"_s.arg(bolum + 1); };
    return s;
}

SayfaBilgisi sayfasiz()
{
    SayfaBilgisi s;
    s.basiliNo = [](int, int) -> std::optional<int> { return std::nullopt; };
    s.sonSayfaBasi = [](int) -> std::optional<int> { return std::nullopt; };
    s.bolumBasligi = [](int) { return u"Dua"_s; };
    return s;
}

PlanGunu yerGunu(int gunNo, const QDate& tarih, OkumaYeri y)
{
    PlanGunu g;
    g.gun = gunNo;
    g.tarih = tarih;
    g.bolum = y.bolum;
    g.href = konum::href(y.bolum);
    g.konum = QJsonObject{{u"version"_s, 2},     {u"href"_s, g.href},      {u"textPosition"_s, y.ofset},
                          {u"textLength"_s, BOLUM}, {u"exact"_s, u"x"_s}, {u"progression"_s, 0.0}};
    return g;
}

OkumaPlani plan(const QString& kitap, const QString& baslik, const QList<PlanGunu>& gunler)
{
    OkumaPlani p;
    p.planId = u"plan-"_s + kitap;
    p.surum = 1;
    p.kitap = kitap;
    p.baslik = baslik;
    p.baslangic = gunler.isEmpty() ? QDate() : gunler.first().tarih;
    p.gunler = gunler;
    return p;
}

// Her gün bir tarih (ilk günden adim gün arayla), hedefler sayfa numarasıyla.
OkumaPlani sayfaPlani(const QString& kitap, const QString& baslik, const QDate& ilk, const QList<int>& sayfalar,
                      int adim = 1)
{
    QList<PlanGunu> g;
    for (int i = 0; i < sayfalar.size(); ++i)
        g << yerGunu(i + 1, ilk.addDays(qint64(i) * adim), sayfaYeri(sayfalar.at(i)));
    return plan(kitap, baslik, g);
}

// Sözler: 2026-11-30 (Pzt) … 2026-12-24, günde 30 sayfa: n. gün s. 174 + 30n (3 Aralık 294, 4 Aralık 324).
const QString SOZLER = u"herkul:risale:sozler"_s;
OkumaPlani sozlerPlani()
{
    QList<int> s;
    for (int n = 1; n <= 25; ++n)
        s << 174 + 30 * n;
    return sayfaPlani(SOZLER, u"Sözler"_s, QDate(2026, 11, 30), s);
}

QString yerJson(OkumaYeri y)
{
    return QString::fromUtf8(QJsonDocument(QJsonObject{{u"version"_s, 2},
                                                       {u"textPosition"_s, y.ofset},
                                                       {u"textLength"_s, BOLUM},
                                                       {u"exact"_s, u"bir"_s},
                                                       {u"href"_s, konum::href(y.bolum)}})
                                 .toJson(QJsonDocument::Compact));
}

KitapDurumu durum(const QString& kitap, int sayfa)
{
    KitapDurumu d;
    d.kimlik = kitap;
    d.konumJson = yerJson(sayfaYeri(sayfa));
    return d;
}

QDateTime an(int ay, int gun, int saat, int dakika = 0) { return QDateTime(QDate(2026, ay, gun), QTime(saat, dakika)); }
const QDateTime CUMA = an(12, 4, 14);   // 4 Aralık 2026 Cuma

struct Girdi {
    PlanVerisi v;
    QHash<QString, KitapDurumu> kitaplar;
    QHash<QString, SayfaBilgisi> sayfalar;
    void ekle(const OkumaPlani& p, std::optional<int> sayfa, SayfaBilgisi s = sahteSayfalar())
    {
        v.planlar << p;
        if (sayfa)
            kitaplar.insert(p.kitap, durum(p.kitap, *sayfa));
        sayfalar.insert(p.kitap, std::move(s));
    }
    PlanGorunumu hesap(const QDateTime& simdi) const { return planGorunumu(v, kitaplar, sayfalar, simdi); }
};

QStringList gunAdlari(const PlanGorunumu& g)
{
    QStringList l;
    for (const auto& x : g.hafta)
        l << x.ad;
    return l;
}

} // namespace

class TstPlanHesabi : public QObject {
    Q_OBJECT

private slots:
    // ---- ReadingPlanEvaluatorTest ----
    void no_position_yet_is_NOT_STARTED()
    {
        QCOMPARE(degerlendir(GUNLER, QDate(2026, 9, 16), std::nullopt).tur, T::Baslamadi);
        // Boş gün listesi de (Android days.isEmpty()).
        QCOMPARE(degerlendir({}, QDate(2026, 9, 16), OkumaYeri{0, 1000}).tur, T::Baslamadi);
    }

    void reading_exactly_up_to_todays_checkpoint_is_COMPLETE()
    {
        const PlanDurumu d = degerlendir(GUNLER, QDate(2026, 9, 16), OkumaYeri{0, 1000});
        QCOMPARE(d.tur, T::Tamam);
        QCOMPARE(d.kesir, 1.0);
    }

    void halfway_through_todays_assignment_is_IN_PROGRESS()
    {
        const PlanDurumu d = degerlendir(GUNLER, QDate(2026, 9, 17), OkumaYeri{0, 1500});
        QCOMPARE(d.tur, T::Suruyor);
        QVERIFY(qAbs(d.kesir - 0.5) < 0.001);
        QCOMPARE(d.gerideGun, 0);
    }

    void falling_short_of_yesterdays_target_is_BEHIND()
    {
        const PlanDurumu d = degerlendir(GUNLER, QDate(2026, 9, 18), OkumaYeri{0, 1000});
        QCOMPARE(d.tur, T::Geride);
        QCOMPARE(d.gerideGun, 1);
        QCOMPARE(d.kesir, 0.0);
    }

    void catching_up_past_every_overdue_checkpoint_clears_BEHIND()
    {
        const PlanDurumu d = degerlendir(GUNLER, QDate(2026, 9, 18), OkumaYeri{1, 500});
        QCOMPARE(d.tur, T::Tamam);
        QCOMPARE(d.gerideGun, 0);
    }

    void no_assignment_for_today_reads_as_COMPLETE()
    {
        const PlanDurumu d = degerlendir(GUNLER, QDate(2026, 9, 30), OkumaYeri{1, 500});
        QCOMPARE(d.tur, T::Tamam);
        QCOMPARE(d.gerideGun, 0);
        QVERIFY(!bugununGunu(GUNLER, QDate(2026, 9, 30)));
    }

    void reading_before_start_counts_toward_day_1()
    {
        const PlanDurumu d = degerlendir(GUNLER, QDate(2026, 9, 14), OkumaYeri{0, 500});
        QCOMPARE(d.tur, T::Suruyor);
        QVERIFY(qAbs(d.kesir - 0.5) < 0.001);
        QCOMPARE(d.gerideGun, 0);
        QCOMPARE(bugununGunu(GUNLER, QDate(2026, 9, 14))->gun, 1);
    }

    void reaching_day_1_checkpoint_before_start_is_COMPLETE()
    {
        QCOMPARE(degerlendir(GUNLER, QDate(2026, 9, 14), OkumaYeri{0, 1000}).tur, T::Tamam);
    }

    void entering_target_chapter_short_of_checkpoint_is_not_full()
    {
        const PlanDurumu d = degerlendir(BOLUM_ASAN, QDate(2026, 9, 22), OkumaYeri{9, 0});
        QCOMPARE(d.tur, T::Suruyor);
        QVERIFY(qAbs(d.kesir - 5203.0 / 17350.0) < 0.001);
    }

    void just_short_of_cross_chapter_checkpoint_stays_below_one()
    {
        const PlanDurumu d = degerlendir(BOLUM_ASAN, QDate(2026, 9, 22), OkumaYeri{9, 12146});
        QCOMPARE(d.tur, T::Suruyor);
        QVERIFY(d.kesir < 1.0);
        QVERIFY(d.kesir <= 0.99);
    }

    void skipped_chapter_weighted_by_average_length()
    {
        const QList<PlanGunu> atlayan = {gun(1, u"2026-10-03"_s, 13, 8000, 10'000), gun(2, u"2026-10-04"_s, 15, 2000, 4000)};
        const PlanDurumu d = degerlendir(atlayan, QDate(2026, 10, 4), OkumaYeri{14, 0});
        QCOMPARE(d.tur, T::Suruyor);
        QVERIFY(qAbs(d.kesir - 2000.0 / 11000.0) < 0.001);
    }

    // Kitabın gerçek bölüm uzunlukları bilindiğinde (külliyat) atlanan kısa bölüm ortalamayla değil kendi uzunluğuyla
    // sayılır: halka gerçek karakter oranını gösterir. Bilinmeyen bölüm planın uzunluklarına / ortalamaya düşer.
    void skipped_chapter_uses_real_length_when_book_known()
    {
        const QList<PlanGunu> atlayan = {gun(1, u"2026-10-03"_s, 13, 8000, 10'000), gun(2, u"2026-10-04"_s, 15, 2000, 4000)};
        const auto gercek = [](int bolum) -> std::optional<int> {
            if (bolum == 14)
                return 1000;
            return std::nullopt;   // 13 ve 15: planın uzunlukları
        };
        const PlanDurumu d = degerlendir(atlayan, QDate(2026, 10, 4), OkumaYeri{14, 0}, gercek);
        QCOMPARE(d.tur, T::Suruyor);
        QVERIFY2(qAbs(d.kesir - 2000.0 / 5000.0) < 0.001, qPrintable(QString::number(d.kesir)));   // 2000 / (2000+1000+2000)
        QVERIFY(qAbs(degerlendir(atlayan, QDate(2026, 10, 4), OkumaYeri{14, 500}, gercek).kesir - 0.5) < 0.001);
        // Gerçek uzunluk plandakini de geçersiz kılar (bölüm 13 gerçekte 9000: 1000 + 1000 + 2000).
        const auto hepsi = [](int bolum) -> std::optional<int> {
            return bolum == 13 ? 9000 : bolum == 14 ? 1000 : bolum == 15 ? 4000 : 0;
        };
        QVERIFY(qAbs(degerlendir(atlayan, QDate(2026, 10, 4), OkumaYeri{14, 0}, hepsi).kesir - 1000.0 / 4000.0) < 0.001);
        // Kitap yoksa eski kural (ortalama).
        QVERIFY(qAbs(degerlendir(atlayan, QDate(2026, 10, 4), OkumaYeri{14, 0}, {}).kesir - 2000.0 / 11000.0) < 0.001);
    }

    // Sınır günleri: gün sırası tarihten değil gun numarasından; ilk günden önce 1. gün; son günün ertesi atama yok;
    // aradaki boş takvim günü (plan günü değil) atama yok ama geçmiş hedefler sayılır.
    void sinir_gunleri()
    {
        const QList<PlanGunu> karisik = {GUNLER.at(2), GUNLER.at(0), GUNLER.at(1)};
        QCOMPARE(bugununGunu(karisik, QDate(2026, 9, 1))->gun, 1);
        QCOMPARE(bugununGunu(karisik, QDate(2026, 9, 17))->gun, 2);
        QCOMPARE(bugununGunu(karisik, QDate(2026, 9, 18))->gun, 3);
        QVERIFY(!bugununGunu(karisik, QDate(2026, 9, 19)));
        QVERIFY(!bugununGunu({}, QDate(2026, 9, 16)));
        QCOMPARE(degerlendir(karisik, QDate(2026, 9, 18), OkumaYeri{0, 1000}).gerideGun, 1);

        const QList<PlanGunu> bosluklu = {gun(1, u"2026-09-16"_s, 0, 1000), gun(2, u"2026-09-18"_s, 0, 2000)};
        QVERIFY(!bugununGunu(bosluklu, QDate(2026, 9, 17)));
        QCOMPARE(degerlendir(bosluklu, QDate(2026, 9, 17), OkumaYeri{0, 1000}).tur, T::Tamam);
        QCOMPARE(degerlendir(bosluklu, QDate(2026, 9, 17), OkumaYeri{0, 999}).gerideGun, 1);
    }

    // ---- ReadingDayClockTest (+ saat dilimi ve yaz saati) ----
    void okuma_gunu_devri()
    {
        const QTimeZone utc = QTimeZone::UTC;
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 9, 16), QTime(18, 59, 59), utc)), QDate(2026, 9, 16));
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 9, 16), QTime(19, 0), utc)), QDate(2026, 9, 17));
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 9, 16), QTime(23, 30), utc)), QDate(2026, 9, 17));
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 9, 17), QTime(2, 0), utc)), QDate(2026, 9, 17));
        // Gece yarısı: takvim günü.
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 9, 17), QTime(0, 0), utc)), QDate(2026, 9, 17));
        // Saatin kendi diliminin duvar saati (Android LocalDateTime.now(clock)): aynı an İstanbul'da 19:30, UTC'de 16:30.
        const QTimeZone ist("Europe/Istanbul");
        QVERIFY(ist.isValid());
        const QDateTime istanbul(QDate(2026, 9, 16), QTime(19, 30), ist);
        QCOMPARE(okumaGunu(istanbul), QDate(2026, 9, 17));
        QCOMPARE(okumaGunu(istanbul.toTimeZone(utc)), QDate(2026, 9, 16));
        // Yaz saati geçişi günleri (Berlin: 29 Mart ileri, 25 Ekim geri).
        const QTimeZone berlin("Europe/Berlin");
        QVERIFY(berlin.isValid());
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 3, 29), QTime(18, 59), berlin)), QDate(2026, 3, 29));
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 3, 29), QTime(19, 0), berlin)), QDate(2026, 3, 30));
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 10, 25), QTime(19, 0), berlin)), QDate(2026, 10, 26));
        QCOMPARE(okumaGunu(QDateTime(QDate(2026, 10, 25), QTime(2, 30), berlin)), QDate(2026, 10, 25));
    }

    // ---- ReadingForestTest (isTodayComplete, todayGrowth) ----
    void gun_buyumesi_ve_tamam()
    {
        const auto p = [](T tur, double kesir = 0, bool atama = true, bool bugun = true) {
            return PlanGunDurumu{atama, bugun, PlanDurumu{tur, kesir, 0}};
        };
        QVERIFY(bugunTamam({p(T::Tamam)}));
        QVERIFY(!bugunTamam({p(T::Tamam), p(T::Suruyor, 0.5)}));
        QVERIFY(!bugunTamam({p(T::Geride)}));
        const PlanGunDurumu biten = p(T::Tamam, 0, false, false);
        QVERIFY(!bugunTamam({biten}));
        QVERIFY(bugunTamam({biten, p(T::Tamam)}));
        QVERIFY(!bugunTamam({p(T::Tamam, 0, true, false)}));   // önden okunan 1. gün ağaç dikmez
        QVERIFY(qAbs(bugunBuyume({p(T::Tamam), p(T::Suruyor, 0.5), p(T::Geride), p(T::Tamam, 0, false)}) - 0.5) < 0.001);
        QCOMPARE(bugunBuyume({}), 0.0);
        QCOMPARE(bugunBuyume({p(T::Baslamadi)}), 0.0);
    }

    // ---- ReadingPositionParserTest ----
    void gercek_yer_ayristirma()
    {
        const auto j = [](const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson()); };
        QCOMPARE(gercekYer(j({{u"type"_s, u"lumi_reader_position"_s}, {u"version"_s, 1}, {u"chapterIndex"_s, 5},
                              {u"chapterFraction"_s, 0.4}, {u"flow"_s, u"paged"_s}, {u"characterOffset"_s, 1234}})),
                 OkumaYeri(5, 1234));
        QCOMPARE(gercekYer(j({{u"type"_s, u"lumi_reader_position"_s}, {u"version"_s, 1}, {u"chapterIndex"_s, 5},
                              {u"chapterFraction"_s, 0.4}, {u"flow"_s, u"continuous"_s}})),
                 OkumaYeri(5, 0));
        QVERIFY(!gercekYer(j({{u"type"_s, u"lumi_reader_position"_s}, {u"characterOffset"_s, 3}})));
        QCOMPARE(gercekYer(j({{u"version"_s, 2},
                              {u"href"_s, u"chapter-0012.xhtml"_s},
                              {u"textPosition"_s, 4210},
                              {u"textLength"_s, 9800},
                              {u"exact"_s, u"some paragraph"_s},
                              {u"prefix"_s, u""_s},
                              {u"suffix"_s, u""_s},
                              {u"progression"_s, 0.43}})),
                 OkumaYeri(12, 4210));
        QCOMPARE(gercekYer(j({{u"href"_s, u"OEBPS/chapter-0003.xhtml#p"_s}, {u"textPosition"_s, 7}, {u"exact"_s, u""_s}})),
                 OkumaYeri(3, 7));
        // Çözülemeyen href yanlış bölüm değil, yok.
        QVERIFY(!gercekYer(j({{u"href"_s, u"chapter-12.xhtml"_s}, {u"textPosition"_s, 10}, {u"exact"_s, u"x"_s}})));
        QVERIFY(!gercekYer(j({{u"href"_s, u" "_s}, {u"textPosition"_s, 10}, {u"exact"_s, u"x"_s}})));
        // exact'sız (yalnız progression) ve textPosition'sız / negatif → yok.
        QVERIFY(!gercekYer(j({{u"href"_s, u"chapter-0001.xhtml"_s}, {u"textPosition"_s, 10}, {u"progression"_s, 0.3}})));
        QVERIFY(!gercekYer(j({{u"href"_s, u"chapter-0001.xhtml"_s}, {u"exact"_s, u"x"_s}})));
        QVERIFY(!gercekYer(j({{u"href"_s, u"chapter-0001.xhtml"_s}, {u"exact"_s, u"x"_s}, {u"textPosition"_s, -1}})));
        // Boş ya da bozuk konum çökmez.
        QVERIFY(!gercekYer(QString()));
        QVERIFY(!gercekYer(u"  "_s));
        QVERIFY(!gercekYer(u"not json"_s));
        QVERIFY(!gercekYer(u"[1]"_s));
    }

    // ReadingPositionResolver.reachable: textPosition == textLength → son dolu basılı sayfanın başı.
    void ulasilabilir_bolum_sonu()
    {
        sinama::kulliyatGerek();
        const QList<PlanGunu> g = {gun(1, u"2026-09-16"_s, 0, 1000), gun(2, u"2026-09-17"_s, 0, 10'000),
                                   gun(3, u"2026-09-18"_s, 1, 12'000), gun(4, u"2026-09-19"_s, 2, 500, 0)};
        const auto sonuc = ulasilabilir(g, [](int bolum) -> std::optional<int> { return bolum * 1000 + 9900; });
        QCOMPARE(sonuc.at(0), g.at(0));
        QCOMPARE(sonuc.at(1).hedefOfset(), 9900);
        QCOMPARE(sonuc.at(1).bolumUzunlugu(), 10'000);
        QCOMPARE(sonuc.at(1).konum.value(u"exact"_s).toString(), u"x"_s);
        QCOMPARE(sonuc.at(2).hedefOfset(), 10'900);
        QCOMPARE(sonuc.at(3), g.at(3));   // textLength yok
        QCOMPARE(ulasilabilir(g, [](int) -> std::optional<int> { return std::nullopt; }), g);

        // Külliyattan: Sözler 1. bölümün sonu → içi dolu son basılı sayfanın başı (blok + dipnot başlarının en küçüğü).
        const auto k = ortakKulliyat();
        const Bolum b = k->bolum(*k->kitap(SOZLER), 1);
        const auto bilgi = kulliyatSayfaBilgisi(k, SOZLER);
        QVERIFY(bilgi);
        std::optional<int> beklenen;
        for (auto s = b.sayfalar.crbegin(); s != b.sayfalar.crend() && !beklenen; ++s)
            for (const QList<Blok>* l : {&s->bloklar, &s->dipnotlar})
                for (const Blok& x : *l)
                    beklenen = std::min(beklenen.value_or(x.bas()), x.bas());
        QVERIFY(beklenen && *beklenen > 0);
        PlanGunu son = gun(1, u"2026-09-16"_s, 1, int(b.metin.size()), int(b.metin.size()));
        QCOMPARE(ulasilabilir({son}, bilgi->sonSayfaBasi).first().hedefOfset(), *beklenen);
        QCOMPARE(bilgi->basiliNo(1, *beklenen), b.sayfalar.last().no);
        QCOMPARE(bilgi->bolumBasligi(1), k->bolumler(*k->kitap(SOZLER)).at(1).baslik);
        QVERIFY(!kulliyatSayfaBilgisi(k, u"yok:kitap"_s));
        // Dua (basılı sayfasız) → nullopt.
        const auto p = kulliyatSayfaBilgisi(k, u"herkul:dua:cevsen"_s);
        QVERIFY(p);
        QVERIFY(!p->basiliNo(0, 0));
        QVERIFY(!p->bolumBasligi(0).isEmpty());
    }

    // Basılı sayfasız kitapta bölüm tek sayfadır: bölüm sonundaki hedef sayfanın (= bölümün) başına çekilirse
    // bölümün %40'ındaki okur "tamam" görünür; son bloğun başına çekilirse son blok bir ekrandan kısayken okur dibe
    // indiği hâlde (kaydedilen konum ilk görünen satır) hedefe varamaz. Hedef: başı ≤ uzunluk − EKRAN_PAYI olan en son
    // blok; yoksa bölüm başı (bir ekrana sığan bölüm açılınca tamam).
    void sayfasiz_bolum_sonu_hedefi()
    {
        // 50 000 karakter, 10 000'de bir blok: uzunluk − EKRAN_PAYI = 35 000 → 30 000.
        const QList<int> baslar{0, 10'000, 20'000, 30'000, 40'000};
        QCOMPARE(EKRAN_PAYI, 15'000);
        QCOMPARE(sayfasizBolumSonu(baslar, 50'000), 30'000);
        QCOMPARE(sayfasizBolumSonu({40'000, 0, 35'000}, 50'000), 35'000);   // sırasız; tam sınır dahil
        QCOMPARE(sayfasizBolumSonu(baslar, 14'000), 0);                     // bir ekrana sığar
        QCOMPARE(sayfasizBolumSonu({}, 50'000), 0);

        const std::function<std::optional<int>(int)> sonu = [&](int) -> std::optional<int> { return sayfasizBolumSonu(baslar, 50'000); };
        const QList<PlanGunu> gunler = ulasilabilir({gun(1, u"2026-09-16"_s, 0, 50'000, 50'000)}, sonu);
        QCOMPARE(gunler.first().hedefOfset(), 30'000);
        const QDate gunu(2026, 9, 16);
        QCOMPARE(degerlendir(gunler, gunu, OkumaYeri{0, 20'000}).tur, T::Suruyor);         // %40
        QCOMPARE(degerlendir(gunler, gunu, OkumaYeri{0, 50'000 - EKRAN_PAYI}).tur, T::Tamam);   // dipte
    }

    // Gerçek külliyat: Cevşen bölüm 2 (tek sayfa, basılı numarasız, 1 009 karakter < EKRAN_PAYI): hedef bölüm başı.
    void ulasilabilir_sayfasiz_bolum_sonu()
    {
        sinama::kulliyatGerek();
        const auto k = ortakKulliyat();
        const QString cevsen = u"herkul:dua:cevsen"_s;
        const Bolum b = k->bolum(*k->kitap(cevsen), 2);
        QCOMPARE(b.sayfalar.size(), 1);
        QVERIFY(!b.sayfalar.first().no);
        const int uzunluk = int(b.metin.size());
        QVERIFY(uzunluk < EKRAN_PAYI);
        const auto bilgi = kulliyatSayfaBilgisi(k, cevsen);
        QVERIFY(bilgi);
        QCOMPARE(bilgi->sonSayfaBasi(2), std::optional<int>(0));

        const QList<PlanGunu> gunler =
            ulasilabilir({gun(1, u"2026-09-16"_s, 2, uzunluk, uzunluk)}, bilgi->sonSayfaBasi);
        QCOMPARE(gunler.first().hedefOfset(), 0);
        const QDate gunu(2026, 9, 16);
        QCOMPARE(degerlendir(gunler, gunu, OkumaYeri{1, 500}).tur, T::Suruyor);   // önceki bölümde
        QCOMPARE(degerlendir(gunler, gunu, OkumaYeri{2, 0}).tur, T::Tamam);       // bölüm açıldı
    }

    void mesafe_karakter_agirlikli()
    {
        const QList<PlanGunu> atlayan = {gun(1, u"2026-10-03"_s, 13, 8000, 10'000), gun(2, u"2026-10-04"_s, 15, 2000, 4000)};
        // Bölüm 0–12 ve 14: ortalama 7000.
        QCOMPARE(mesafe(atlayan, {14, 0}), 13 * 7000.0 + 10'000);
        QCOMPARE(mesafe(atlayan, {13, 50'000}), 13 * 7000.0 + 10'000);   // ofset bölüm uzunluğuyla sınırlı
        QCOMPARE(mesafe({}, {3, 0}), 3.0);
    }

    // ---- Türetmeler ----
    void baslik_kurallari()
    {
        QCOMPARE(Girdi().hesap(CUMA).baslik, u"Okuma planı yok"_s);
        QVERIFY(!Girdi().hesap(CUMA).planVar);

        Girdi bitti;
        bitti.ekle(sozlerPlani(), 924);
        QCOMPARE(bitti.hesap(an(12, 28, 10)).baslik, u"Bugün hedef yok"_s);
        QVERIFY(bitti.hesap(an(12, 28, 10)).planVar);

        Girdi geride;
        geride.ekle(sozlerPlani(), 204);   // 1. gün hedefi; 1–3 Aralık hedefleri ileride → 3 gün
        geride.ekle(sayfaPlani(u"k-lemalar"_s, u"Lemalar"_s, QDate(2026, 12, 3), {30, 60}), 30);
        QCOMPARE(geride.hesap(CUMA).baslik, u"3 gün geride"_s);

        Girdi tamam;
        tamam.ekle(sozlerPlani(), 324);
        tamam.ekle(sayfaPlani(u"k-lemalar"_s, u"Lemalar"_s, QDate(2026, 12, 3), {30, 60}), 60);
        QCOMPARE(tamam.hesap(CUMA).baslik, u"Bugünkü okuma tamam"_s);

        Girdi suruyor;
        suruyor.ekle(sozlerPlani(), 312);
        QCOMPARE(suruyor.hesap(CUMA).baslik, u"Bugün 12 sayfa daha"_s);
        // Toplam: Lemalar 30 → 60, gerçek 36 → 24 kalan; başlanmamış (konumsuz) plan bütün hedefini ekler.
        suruyor.ekle(sayfaPlani(u"k-lemalar"_s, u"Lemalar"_s, QDate(2026, 12, 3), {30, 60}), 36);
        suruyor.ekle(sayfaPlani(u"k-mektubat"_s, u"Mektubat"_s, QDate(2026, 12, 4), {10}), std::nullopt);
        QCOMPARE(suruyor.hesap(CUMA).baslik, u"Bugün 45 sayfa daha"_s);

        // Hedef sayfanın ortasında, gerçek aynı sayfada ama gerisinde: sayfa kalanı 0 → etkin planın kesri
        // (2320 / 2350 → %1).
        Girdi az;
        OkumaPlani p = plan(u"k-az"_s, u"Az"_s, {yerGunu(1, QDate(2026, 12, 4), {0, 2350})});
        az.ekle(p, std::nullopt);
        az.kitaplar.insert(u"k-az"_s, KitapDurumu{u"k-az"_s, 0, yerJson({0, 2320})});
        QCOMPARE(az.hesap(CUMA).baslik, u"Bugün %1 daha"_s);

        // Yalnız basılı sayfasız plan sürüyor: kesir 0,6 → %40.
        Girdi sayfasizSuruyor;
        sayfasizSuruyor.ekle(sozlerPlani(), 312, sayfasiz());
        QCOMPARE(sayfasizSuruyor.hesap(CUMA).baslik, u"Bugün %40 daha"_s);

        // Sayfalı plan tamam, sayfasız plan sürüyor (Dua 30 → 60, gerçek 36: kesir 0,2): etkin Dua → %80.
        Girdi karisik;
        karisik.ekle(sozlerPlani(), 324);
        karisik.ekle(sayfaPlani(u"k-dua"_s, u"Dua"_s, QDate(2026, 12, 3), {30, 60}), 36, sayfasiz());
        const PlanGorunumu k = karisik.hesap(CUMA);
        QCOMPARE(k.baslik, u"Bugün %80 daha"_s);
        QCOMPARE(k.baslaKitap, u"k-dua"_s);
        // Sayfalı bir planın kalanı varsa sayfa toplamı kazanır (sayfasız plan eklemez).
        karisik.kitaplar[SOZLER] = durum(SOZLER, 312);
        QCOMPARE(karisik.hesap(CUMA).baslik, u"Bugün 12 sayfa daha"_s);

        // Bitmiş ve hiç açılmamış plan (atama yok, başlanmadı) "hepsi tamam"ı bozmaz.
        Girdi acilmamis;
        acilmamis.ekle(sozlerPlani(), 324);
        acilmamis.ekle(sayfaPlani(u"k-asa"_s, u"Asa"_s, QDate(2026, 11, 1), {30, 60}), std::nullopt);
        QCOMPARE(acilmamis.hesap(CUMA).baslik, u"Bugünkü okuma tamam"_s);
    }

    void halka_ve_aralik()
    {
        Girdi g;
        g.ekle(sozlerPlani(), 312);
        const PlanGorunumu v = g.hesap(CUMA);
        QVERIFY(v.planVar);
        QVERIFY(v.basla);
        QCOMPARE(v.baslaKitap, SOZLER);
        QCOMPARE(v.hedef.halkaYazisi, u"18/30"_s);
        QCOMPARE(v.hedef.aralikSatiri, u"s. 294'ten s. 324'e"_s);
        QCOMPARE(v.hedef.kitapSatiri, u"Sözler · Söz 4"_s);
        QCOMPARE(v.hedef.bitisSatiri, u"Plan bitişi: 24 Aralık"_s);
        QVERIFY(qAbs(v.hedef.halka - 0.6) < 0.001);   // Android kesri: (31100 − 29300) / (32300 − 29300)

        g.kitaplar[SOZLER] = durum(SOZLER, 324);
        QCOMPARE(g.hesap(CUMA).hedef.halkaYazisi, u"30/30"_s);
        QCOMPARE(g.hesap(CUMA).hedef.halka, 1.0);
        g.kitaplar[SOZLER] = durum(SOZLER, 250);   // geride: dolgu 0, sayaç sınırda 0
        QCOMPARE(g.hesap(CUMA).hedef.halkaYazisi, u"0/30"_s);
        QCOMPARE(g.hesap(CUMA).hedef.halka, 0.0);
        g.kitaplar.remove(SOZLER);   // başlanmamış
        QCOMPARE(g.hesap(CUMA).hedef.halkaYazisi, u"0/30"_s);
        // 1. günün aralığı kitap başından.
        QCOMPARE(g.hesap(an(11, 30, 9)).hedef.aralikSatiri, u"s. 1'den s. 204'e"_s);
        // Plan bitti: son günün aralığı, tamam.
        g.kitaplar[SOZLER] = durum(SOZLER, 924);
        const PlanGorunumu bitti = g.hesap(an(12, 28, 9));
        QCOMPARE(bitti.hedef.aralikSatiri, u"s. 894'ten s. 924'e"_s);
        QCOMPARE(bitti.hedef.halkaYazisi, u"30/30"_s);
        // Plan bitti ve okur geride (son hedef 924, gerçek 912): boş halkanın yanında "18/30" değil "0/30".
        g.kitaplar[SOZLER] = durum(SOZLER, 912);
        const PlanGorunumu bittiGeride = g.hesap(an(12, 28, 9));
        QCOMPARE(bittiGeride.baslik, u"Bugün hedef yok"_s);
        QCOMPARE(bittiGeride.hedef.halka, 0.0);
        QCOMPARE(bittiGeride.hedef.halkaYazisi, u"0/30"_s);
    }

    // Plan bitişi gün numarasına göre son günün tarihi (Android maxBy dayNumber), dosya sırası değil.
    void plan_bitisi_gun_sirasiyla()
    {
        OkumaPlani p = sozlerPlani();
        std::reverse(p.gunler.begin(), p.gunler.end());
        std::swap(p.gunler[3], p.gunler[17]);
        Girdi g;
        g.ekle(p, 312);
        const PlanGorunumu v = g.hesap(CUMA);
        QCOMPARE(v.hedef.bitisSatiri, u"Plan bitişi: 24 Aralık"_s);
        QCOMPARE(v.hedef.aralikSatiri, u"s. 294'ten s. 324'e"_s);
    }

    void sayi_ekleri()
    {
        const QList<std::tuple<qint64, QString, QString>> beklenen = {
            {312, u"'den"_s, u"'ye"_s}, {324, u"'ten"_s, u"'e"_s},  {294, u"'ten"_s, u"'e"_s},
            {40, u"'tan"_s, u"'a"_s},   {100, u"'den"_s, u"'e"_s},  {6, u"'dan"_s, u"'ya"_s},
            {2000, u"'den"_s, u"'e"_s}, {0, u"'dan"_s, u"'a"_s},    {1, u"'den"_s, u"'e"_s},
            {3, u"'ten"_s, u"'e"_s},    {5, u"'ten"_s, u"'e"_s},    {7, u"'den"_s, u"'ye"_s},
            {8, u"'den"_s, u"'e"_s},    {9, u"'dan"_s, u"'a"_s},    {10, u"'dan"_s, u"'a"_s},
            {20, u"'den"_s, u"'ye"_s},  {30, u"'dan"_s, u"'a"_s},   {50, u"'den"_s, u"'ye"_s},
            {60, u"'tan"_s, u"'a"_s},   {70, u"'ten"_s, u"'e"_s},   {80, u"'den"_s, u"'e"_s},
            {90, u"'dan"_s, u"'a"_s},   {1500, u"'den"_s, u"'e"_s}, {1'000'000, u"'dan"_s, u"'a"_s},
            {3'000'000, u"'dan"_s, u"'a"_s}, {-4, u"'ten"_s, u"'e"_s}, {204, u"'ten"_s, u"'e"_s}};
        for (const auto& [sayi, ayrilma, yonelme] : beklenen) {
            QCOMPARE(sayiEki(sayi, true), ayrilma);
            QCOMPARE(sayiEki(sayi, false), yonelme);
        }
    }

    void hafta_cubuklari()
    {
        Girdi g;
        g.ekle(sozlerPlani(), 312);   // bugün %60
        g.v.gunOzetleri.insert(QDate(2026, 11, 30), GunOzeti{0.5, false});
        g.v.gunOzetleri.insert(QDate(2026, 12, 1), GunOzeti{0.3, true});    // complete → 1
        g.v.gunOzetleri.insert(QDate(2026, 12, 3), GunOzeti{0.2, false});
        g.v.gunOzetleri.insert(QDate(2026, 12, 4), GunOzeti{0.9, false});   // bugün: canlı büyüme
        g.v.gunOzetleri.insert(QDate(2026, 12, 5), GunOzeti{1, true});      // gelecek: sayılmaz
        g.v.gunOzetleri.insert(QDate(2026, 11, 29), GunOzeti{1, true});     // geçen hafta
        const PlanGorunumu v = g.hesap(CUMA);
        QCOMPARE(gunAdlari(v), (QStringList{u"Pzt"_s, u"Sal"_s, u"Çar"_s, u"Per"_s, u"Cum"_s, u"Cmt"_s, u"Paz"_s}));
        const QList<int> yukseklik = {51, 96, 6, 24, 60, 6, 6};
        const QList<bool> dolu = {true, true, false, true, true, false, false};
        for (int i = 0; i < 7; ++i) {
            QCOMPARE(v.hafta.at(i).yukseklik, yukseklik.at(i));
            QCOMPARE(v.hafta.at(i).dolu, dolu.at(i));
            QCOMPARE(v.hafta.at(i).opaklik, i == 4 ? 0.55 : 1.0);
        }
        // Bugün tamam: 96 px, tam opak.
        g.kitaplar[SOZLER] = durum(SOZLER, 324);
        QCOMPARE(g.hesap(CUMA).hafta.at(4), (PlanGorunumu::Gun{u"Cum"_s, 96, true, 1.0}));
        // Bugünün kaydı (başka cihaz) tamamsa bugün tamam sayılır.
        g.kitaplar[SOZLER] = durum(SOZLER, 312);
        g.v.gunOzetleri.insert(QDate(2026, 12, 4), GunOzeti{1, true});
        QCOMPARE(g.hesap(CUMA).hafta.at(4), (PlanGorunumu::Gun{u"Cum"_s, 96, true, 1.0}));
        // Plan yok: bugün de 6 px, tamam değil.
        Girdi bos;
        QCOMPARE(bos.hesap(CUMA).hafta.at(4), (PlanGorunumu::Gun{u"Cum"_s, 6, false, 0.55}));
    }

    void seri_kurali()
    {
        Girdi g;
        g.ekle(sozlerPlani(), 312);
        for (int i = 0; i < 9; ++i)
            g.v.okumaSureleri.insert(QDate(2026, 12, 4).addDays(-i), 60'000);
        g.v.okumaSureleri.insert(QDate(2026, 11, 24), 60'000);   // boşluktan önce: sayılmaz
        PlanGorunumu v = g.hesap(CUMA);
        QCOMPARE(v.seri, 9);
        QCOMPARE(v.seriSatiri, u"Yarın da okursan 10 gün olur."_s);

        g.v.okumaSureleri.remove(QDate(2026, 12, 4));
        v = g.hesap(CUMA);
        QCOMPARE(v.seri, 8);
        QCOMPARE(v.seriSatiri, u"Bugün de okursan 9 gün olur."_s);

        g.v.okumaSureleri.insert(QDate(2026, 12, 4), 0);   // süresiz gün okunmuş sayılmaz
        QCOMPARE(g.hesap(CUMA).seri, 8);

        g.v.okumaSureleri.clear();
        v = g.hesap(CUMA);
        QCOMPARE(v.seri, 0);
        QCOMPARE(v.seriSatiri, u"Bugün okursan seri başlar."_s);
        g.v.okumaSureleri.insert(QDate(2026, 12, 2), 60'000);   // dün okunmadı: seri kopuk
        QCOMPARE(g.hesap(CUMA).seri, 0);

        // Başka cihazın kaydı sayılır (okuma_kaydi bookId:tarih:cihaz, planVerisiKur bütün cihazları toplar).
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const qint64 saat = QDateTime::currentMSecsSinceEpoch();
        const auto kayit = [&](const QString& anahtar, int sira) {
            return depo.uzaktanUygula({u"okuma_kaydi"_s, anahtar, QJsonObject{{u"duration"_s, 90'000}},
                                       Hlc::bicim(saat - 5000 + sira, 0, u"telefon01"_s), false, sira});
        };
        QCOMPARE(kayit(SOZLER + u":2026-12-03:telefon01"_s, 1), Depo::Uygulama::Uygulandi);
        QCOMPARE(kayit(SOZLER + u":2026-12-02:tablet02"_s, 2), Depo::Uygulama::Uygulandi);
        Girdi cihazlar;
        cihazlar.v = planVerisiKur(depo);
        cihazlar.v.planlar << sozlerPlani();
        cihazlar.sayfalar.insert(SOZLER, sahteSayfalar());
        v = cihazlar.hesap(CUMA);
        QCOMPARE(v.seri, 2);
        QCOMPARE(v.seriSatiri, u"Bugün de okursan 3 gün olur."_s);
    }

    void tempo_kurali()
    {
        Girdi g;
        QList<int> otuz;
        for (int n = 1; n <= 30; ++n)
            otuz << 1 + 30 * n;   // ardışık 30 gün, son hedef s. 901: kitap başından 900 sayfa
        g.ekle(sayfaPlani(u"k-sozler"_s, u"Sözler"_s, QDate(2026, 12, 1), otuz), 451);
        QList<PlanGunu> pcc;   // 4 hafta Pzt/Çar/Cum: 12 gün, takvim aralığı 30 Kasım–25 Aralık (26 gün)
        for (int h = 0; h < 4; ++h)
            for (int d : {0, 2, 4}) {
                const int n = int(pcc.size()) + 1;
                pcc << yerGunu(n, QDate(2026, 11, 30).addDays(h * 7 + d), sayfaYeri(10 * n));
            }
        g.ekle(plan(u"k-mektubat"_s, u"Mektubat"_s, pcc), 25);
        OkumaPlani asa = sozlerPlani();   // okur 1 Aralık hedefinde: 2 ve 3 Aralık geride
        asa.kitap = u"k-asa"_s;
        asa.baslik = u"Asâ-yı Musa"_s;
        g.ekle(asa, 234);
        const PlanGorunumu v = g.hesap(CUMA);
        QCOMPARE(v.kitaplar.size(), 3);
        QCOMPARE(v.kitaplar.at(0), (PlanGorunumu::Kitap{u"Asâ-yı Musa"_s, 25, u"2 gün geride"_s, true}));   // 23 300 / 92 300
        QCOMPARE(v.kitaplar.at(1), (PlanGorunumu::Kitap{u"Mektubat"_s, 20, u"haftada 3 gün"_s, false}));     // 2 400 / 11 900; 7 × 12 / 26
        QCOMPARE(v.kitaplar.at(2), (PlanGorunumu::Kitap{u"Sözler"_s, 50, u"günde 30 s."_s, false}));         // 45 000 / 90 000
    }

    void basili_sayfasiz_kitap()
    {
        Girdi g;
        g.ekle(sozlerPlani(), 312, sayfasiz());
        const PlanGorunumu v = g.hesap(CUMA);
        QCOMPARE(v.hedef.halkaYazisi, u"%60"_s);
        QCOMPARE(v.hedef.aralikSatiri, u"%32'den %35'e"_s);   // 29 300 / 92 300, 32 300 / 92 300
        QCOMPARE(v.hedef.kitapSatiri, u"Sözler · Dua"_s);
        QCOMPARE(v.kitaplar.size(), 1);
        QCOMPARE(v.kitaplar.at(0), (PlanGorunumu::Kitap{u"Sözler"_s, 34, u"25 günlük plan"_s, false}));
        // Külliyatta olmayan kitap: basılı sayfasız, Okumaya başla kapalı, başlık yalnız kitap adı.
        Girdi yok;
        yok.ekle(sozlerPlani(), 312);
        yok.sayfalar.clear();
        const PlanGorunumu w = yok.hesap(CUMA);
        QVERIFY(w.planVar);
        QVERIFY(!w.basla);
        QCOMPARE(w.hedef.kitapSatiri, u"Sözler"_s);
        QCOMPARE(w.hedef.halkaYazisi, u"%60"_s);
    }

    void etkin_plan_secimi()
    {
        // tr sırası: Asa, Çay, Dua (C sırası Ç'yi D'den sonraya koyardı).
        const QDate ilk(2026, 12, 3);
        Girdi g;
        g.ekle(sayfaPlani(u"k-dua"_s, u"Dua"_s, ilk, {30, 60}), 40);
        g.ekle(sayfaPlani(u"k-asa"_s, u"Asa"_s, ilk, {30, 60}), 60);
        g.ekle(sayfaPlani(u"k-cay"_s, u"Çay"_s, ilk, {30, 60}), 40);
        PlanGorunumu v = g.hesap(CUMA);
        QCOMPARE(v.baslaKitap, u"k-cay"_s);
        QCOMPARE(v.hedef.kitapSatiri, u"Çay · Söz 1"_s);
        QCOMPARE((QStringList{v.kitaplar.at(0).ad, v.kitaplar.at(1).ad, v.kitaplar.at(2).ad}),
                 (QStringList{u"Asa"_s, u"Çay"_s, u"Dua"_s}));

        // Hepsi tamam (Asa bitmiş: atama yok) → ataması olan ilk.
        g.v.planlar[1] = sayfaPlani(u"k-asa"_s, u"Asa"_s, QDate(2026, 11, 1), {30, 60});
        g.kitaplar[u"k-cay"_s] = durum(u"k-cay"_s, 60);
        g.kitaplar[u"k-dua"_s] = durum(u"k-dua"_s, 60);
        v = g.hesap(CUMA);
        QCOMPARE(v.baslik, u"Bugünkü okuma tamam"_s);
        QCOMPARE(v.baslaKitap, u"k-cay"_s);

        // Hiçbirinde atama yok → ilk.
        v = g.hesap(an(12, 20, 9));
        QCOMPARE(v.baslik, u"Bugün hedef yok"_s);
        QCOMPARE(v.baslaKitap, u"k-asa"_s);
    }

    // Review Focus: 19:30'da okuma günü yarındır: hedef, başlık ve hafta çubuğu yarının günü.
    void saat_19_dan_sonra_yarinin_hedefi()
    {
        Girdi g;
        g.ekle(sozlerPlani(), 324);
        g.v.okumaSureleri.insert(QDate(2026, 12, 4), 60'000);
        const PlanGorunumu once = g.hesap(an(12, 4, 18, 30));
        QCOMPARE(once.baslik, u"Bugünkü okuma tamam"_s);
        QCOMPARE(once.hedef.aralikSatiri, u"s. 294'ten s. 324'e"_s);
        QCOMPARE(once.hafta.at(4).opaklik, 1.0);
        QCOMPARE(once.hafta.at(4).yukseklik, 96);

        const PlanGorunumu sonra = g.hesap(an(12, 4, 19, 30));
        QCOMPARE(sonra.baslik, u"Bugün 30 sayfa daha"_s);
        QCOMPARE(sonra.hedef.aralikSatiri, u"s. 324'ten s. 354'e"_s);
        QCOMPARE(sonra.hedef.halkaYazisi, u"0/30"_s);
        QCOMPARE(sonra.hafta.at(5), (PlanGorunumu::Gun{u"Cmt"_s, 6, false, 0.55}));   // bugün = Cumartesi
        QCOMPARE(sonra.hafta.at(4).opaklik, 1.0);
        QCOMPARE(sonra.hafta.at(4).yukseklik, 6);   // Cuma artık geçmiş: özet yok
        // Seri takvim günüyle: Cuma okundu.
        QCOMPARE(sonra.seri, 1);
        QCOMPARE(sonra.seriSatiri, u"Yarın da okursan 2 gün olur."_s);

        // Pazar 19:30 → Pazartesi: yeni hafta.
        const PlanGorunumu pazar = g.hesap(an(12, 6, 19, 30));
        QCOMPARE(pazar.hafta.at(0).opaklik, 0.55);
        for (int i = 1; i < 7; ++i)
            QCOMPARE(pazar.hafta.at(i), (PlanGorunumu::Gun{gunAdlari(pazar).at(i), 6, false, 1.0}));
        QCOMPARE(pazar.baslik, u"2 gün geride"_s);   // 5 ve 6 Aralık hedefleri
    }

    // Review Focus: Plan ekranı açıkken saat 19:00'u geçer → dakika tiki hedefi yarına geçirir.
    void dakika_tiki_gun_degisimini_yakalar()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        o.simdi = QDateTime(QDate(2026, 12, 4), QTime(18, 59));
        PlanDenetleyici d(o.veri, o.kulliyat, [&o] { return o.simdi; });
        QSignalSpy istendi(o.veri, &VeriVekili::planlarIstendi);
        QVERIFY(!d.tikEtkin());
        d.etkin(true);   // görünür: planlariYenile, 60 sn'lik saat, ilk hesap
        QCOMPARE(istendi.size(), 1);
        QVERIFY(d.tikEtkin());
        QVERIFY(bekle([&] { return d.hazir() && d.baslik() == u"Bugünkü okuma tamam"_s; }));
        QVERIFY(d.planVar());
        QVERIFY(d.basla());
        QCOMPARE(d.baslaKitabi(), SOZLER);
        QCOMPARE(d.hafta().at(4).toMap().value(u"opaklik"_s).toDouble(), 1.0);

        // 19:00 → 5 Aralık hedefi (bölüm 3 başı); okur bölüm 2 başında: kalan s(3, 0) − s(2, 0) sayfa.
        const auto sayfalar = kulliyatSayfaBilgisi(o.kulliyat, SOZLER);
        QVERIFY(sayfalar);
        const int kalan = *sayfalar->basiliNo(3, 0) - *sayfalar->basiliNo(2, 0);
        QVERIFY(kalan > 1);   // yedek metinle ("en az 1", yüzde) karışmasın
        o.simdi = QDateTime(QDate(2026, 12, 4), QTime(19, 0));
        QTest::qWait(50);
        QCOMPARE(d.baslik(), u"Bugünkü okuma tamam"_s);   // tik gelmeden değişmez
        QSignalSpy degisti(&d, &PlanDenetleyici::degisti);
        d.tik();
        const QString beklenen = u"Bugün %1 sayfa daha"_s.arg(kalan);
        QVERIFY2(bekle([&] { return d.baslik() == beklenen; }), qPrintable(d.baslik()));
        QVERIFY(degisti.size() >= 1);
        QCOMPARE(d.hafta().at(5).toMap().value(u"opaklik"_s).toDouble(), 0.55);

        // Aynı okuma gününde tik yeniden hesaplamaz.
        const quint64 once = toplamPlanHesabiSayaci();
        o.simdi = QDateTime(QDate(2026, 12, 4), QTime(19, 1));
        d.tik();
        QTest::qWait(100);
        QCOMPARE(toplamPlanHesabiSayaci(), once);

        d.etkin(false);   // gizli: saat durur, yeniden istenmez
        QVERIFY(!d.tikEtkin());
        QCOMPARE(istendi.size(), 1);
    }

    // Gizliyken (Plan ekranı yığında okuyucunun altında) değişiklik hesap yapmaz, yalnız kirli işaretler;
    // etkin(true) tam bir kez hesaplar. İlk etkin(true) her zaman hesaplar.
    void gizliyken_hesap_yok_etkinde_bir_kez()
    {
        sinama::kulliyatGerek();
        Ortam o;
        o.baslangicBolumu = 1;
        QVERIFY(o.baslat());
        o.simdi = QDateTime(QDate(2026, 12, 4), QTime(10, 0));
        const quint64 bas = toplamPlanHesabiSayaci();
        PlanDenetleyici d(o.veri, o.kulliyat, [&o] { return o.simdi; });
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), bas);   // kurulum hesap yapmaz
        QVERIFY(!d.hazir());

        d.etkin(true);   // ilk görünüş: hesap
        QVERIFY(bekle([&] { return d.hazir() && d.baslik().endsWith(u" sayfa daha"_s); }));
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), bas + 1);

        d.etkin(false);
        d.etkin(true);   // değişiklik yok: yeniden hesap yok
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), bas + 1);

        d.etkin(false);
        o.veri->konumYaz(SOZLER, o.konum(2, 0), 0.2);   // gizliyken plan kitabında sayfa çevrildi
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), bas + 1);
        QVERIFY(d.baslik().endsWith(u" sayfa daha"_s));
        o.simdi = QDateTime(QDate(2026, 12, 4), QTime(19, 30));   // gizliyken gün de değişti: yine tek hesap
        d.tik();
        QTest::qWait(100);
        QCOMPARE(toplamPlanHesabiSayaci(), bas + 1);

        d.etkin(true);
        QVERIFY(bekle([&] { return toplamPlanHesabiSayaci() > bas + 1; }));
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), bas + 2);
        QVERIFY(bekle([&] { return d.baslik().endsWith(u" sayfa daha"_s) && d.hafta().at(5).toMap().value(u"opaklik"_s).toDouble() == 0.55; }));
        d.etkin(false);
    }

    // Hesap ve külliyat okuması GUI iş parçacığında değil; ilgisiz kitap hesap tetiklemez, plan kitabı tetikler.
    void hesap_gui_disinda()
    {
        sinama::kulliyatGerek();
        Ortam o;
        o.baslangicBolumu = 1;   // 4 Aralık hedefinin gerisinde
        QVERIFY(o.baslat());
        o.simdi = QDateTime(QDate(2026, 12, 4), QTime(10, 0));
        const QString ikinciBolum = o.konum(2, 0);   // sınamanın kendi külliyat okuması ölçümden önce
        const quint64 guiHesap = planHesabiSayaci();
        const quint64 guiKulliyat = Kulliyat::buIsParcacigindakiErisim();
        const quint64 toplam = toplamPlanHesabiSayaci();
        PlanDenetleyici d(o.veri, o.kulliyat, [&o] { return o.simdi; });
        d.etkin(true);
        QVERIFY(bekle([&] { return d.hazir() && d.baslik().endsWith(u" sayfa daha"_s); }));
        QVERIFY(toplamPlanHesabiSayaci() > toplam);
        QCOMPARE(planHesabiSayaci(), guiHesap);
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), guiKulliyat);
        QVERIFY(QThread::currentThread() == qApp->thread());

        QTest::qWait(100);
        const quint64 sonra = toplamPlanHesabiSayaci();
        o.veri->konumYaz(u"herkul:risale:mektubat"_s, QString(), 0.1);
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), sonra);
        o.veri->konumYaz(SOZLER, ikinciBolum, 0.2);
        QVERIFY(bekle([&] { return d.baslik() == u"Bugünkü okuma tamam"_s; }));
        QVERIFY(toplamPlanHesabiSayaci() > sonra);
        QCOMPARE(planHesabiSayaci(), guiHesap);
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), guiKulliyat);
        d.etkin(false);
    }

private:
    // Gerçek VeriVekili (geçici dizin; plan durumu ve okurun yeri başlatmadan önce depoya yazılır) + gerçek külliyat.
    // Plan: Sözler 3/4/5 Aralık → bölüm 1/2/3 başı; okur baslangicBolumu başında (varsayılan 4 Aralık hedefi).
    struct Ortam {
        QTemporaryDir dizin;
        VeriVekili* veri = VeriVekili::ornek();
        std::shared_ptr<const Kulliyat> kulliyat = ortakKulliyat();
        QDateTime simdi;
        int baslangicBolumu = 2;   // okurun kayıtlı yeri (bölüm başı)

        QString konum(int bolum, int ofset) const
        {
            const Bolum b = kulliyat->bolum(*kulliyat->kitap(SOZLER), bolum);
            const int sira = konum::sayfaSirasi(b, ofset);
            return konum::olustur(b, ofset, sira, int(b.sayfalar.size()));
        }
        bool baslat()
        {
            QJsonArray gunler;
            for (int i = 0; i < 3; ++i) {
                const Bolum b = kulliyat->bolum(*kulliyat->kitap(SOZLER), i + 1);
                gunler.append(QJsonObject{
                    {u"gun"_s, i + 1},
                    {u"tarih"_s, QDate(2026, 12, 3).addDays(i).toString(Qt::ISODate)},
                    {u"hedef"_s, QJsonObject{{u"chapterIndex"_s, i + 1},
                                             {u"href"_s, konum::href(i + 1)},
                                             {u"locator"_s, QJsonObject{{u"version"_s, 2},
                                                                        {u"href"_s, konum::href(i + 1)},
                                                                        {u"textPosition"_s, 0},
                                                                        {u"textLength"_s, int(b.metin.size())},
                                                                        {u"exact"_s, u"x"_s}}}}}});
            }
            const QJsonObject dosya{{u"kitap_id"_s, SOZLER},
                                    {u"kitap"_s, u"Sözler"_s},
                                    {u"baslangic_tarihi"_s, u"2026-12-03"_s},
                                    {u"gunler"_s, gunler}};
            {
                Depo depo(dizin.filePath(u"kelam.sqlite"_s));
                if (!depo.ac())
                    return false;
                const qint64 ms = QDateTime::currentMSecsSinceEpoch();
                Hlc hlc(u"0123456789abcdef0123456789abcdef"_s, [ms] { return ms; });
                KitapYazici(depo, hlc).konumYaz(SOZLER, konum(baslangicBolumu, 0), 0.1, ms);
                depo.durumYaz(plan_durum::KITAP_ONEKI + SOZLER,
                              QString::fromUtf8(QJsonDocument(QJsonObject{
                                  {u"planId"_s, u"p-sozler"_s},
                                  {u"revision"_s, 1},
                                  {u"json"_s, QString::fromUtf8(QJsonDocument(dosya).toJson(QJsonDocument::Compact))}})
                                                    .toJson(QJsonDocument::Compact)));
            }
            veri->baslat(dizin.path());
            return bekle([this] {
                return veri->hazir() && !veri->planVerisi().planlar.isEmpty()
                       && !veri->kitapDurumlari().value(SOZLER).konumJson.isEmpty();
            }, 10000);
        }
        ~Ortam() { veri->durdur(); }
    };
};

QTEST_MAIN(TstPlanHesabi)
#include "tst_plan_hesabi.moc"
