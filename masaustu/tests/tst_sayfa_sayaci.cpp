// "Sayfa okundu" ölçüsü (renk solması; tasarım 2026-12-26 Okur Sunum §5). Süre örnekleri ve davranış telefondaki
// EkKitapSayaciTest'le birebir; üstüne görülen aralıklar ve gün değişimi.

#include <QtTest>

#include "cekirdek/okuma/SayfaSayaci.h"

#include <limits>

using namespace kelam;
using namespace Qt::StringLiterals;

using Aralik = SayfaSayaci::Aralik;

namespace {

constexpr int HARF = 1'500;          // 18 sn
constexpr qint64 GUN = 20'813;

struct Sayac {
    SayfaSayaci s;
    qint64 gun = GUN;

    static SayfaSayaci::Sayfa sayfa(int sira, int bolum = 0) { return {u"k"_s, bolum, sira, sira * 100}; }
    QList<int> gorundu(int sira, qint64 simdi, int harf = HARF)
    {
        return siralar(s.gorundu(sayfa(sira), [harf] { return harf; }, simdi, gun));
    }
    static QList<int> siralar(const QList<SayfaSayaci::Okunan>& l)
    {
        QList<int> r;
        for (const auto& o : l)
            r << o.sayfa.sira;
        return r;
    }
    QList<int> birak(qint64 simdi) { return siralar(s.birak(simdi)); }
};

} // namespace

class TstSayfaSayaci : public QObject {
    Q_OBJECT

private slots:
    void gereken_sure_data()
    {
        QTest::addColumn<int>("harf");
        QTest::addColumn<qint64>("ms");
        const QList<std::pair<int, qint64>> l{{1, 1'000}, {25, 1'000}, {26, 1'040}, {100, 4'000}, {125, 5'000}, {416, 5'000},
                                              {417, 5'004}, {1'000, 12'000}, {1'475, 17'700}, {10'000, 60'000},
                                              {std::numeric_limits<int>::max(), 60'000}};
        for (const auto& [harf, ms] : l)
            QTest::addRow("%d", harf) << harf << ms;
    }
    void gereken_sure()
    {
        QFETCH(int, harf);
        QFETCH(qint64, ms);
        QCOMPARE(gerekenSureMs(harf), ms);
    }

    void harf_sayisi()
    {
        QCOMPARE(harfSayisi(u"Âlâ, 23. söz!"), 6);
        QCOMPARE(harfSayisi(u"بِسْمِ"), 3);          // harekeler harf değil
        QCOMPARE(harfSayisi(u"\U00010400x"), 2);     // çift birimli harf bir harftir
        QCOMPARE(harfSayisi(u"12 — 13"), 0);
    }

    void sure_dolmadan_birakilan_sayfa_okunmaz()
    {
        Sayac a;
        a.gorundu(1, 0);
        QCOMPARE(a.birak(17'999), QList<int>());
        Sayac b;
        b.gorundu(1, 0);
        QCOMPARE(b.birak(18'000), QList<int>{1});
        QCOMPARE(b.birak(18'000), QList<int>());
    }

    // Bildirim sayfa bırakılınca: ekranda kaldıkça değil.
    void bildirim_yalniz_birakilinca()
    {
        Sayac a;
        for (qint64 t = 0; t <= 3'600'000; t += 1'000)
            QCOMPARE(a.gorundu(1, t), QList<int>());
        QCOMPARE(a.gorundu(2, 3'600'000), QList<int>{1});
    }

    void geri_donulen_sayfa_kaldigi_yerden_surer()
    {
        Sayac a;
        a.gorundu(1, 0);
        QCOMPARE(a.gorundu(2, 8'000), QList<int>());
        QCOMPARE(a.gorundu(1, 11'000), QList<int>());
        QCOMPARE(a.birak(20'999), QList<int>());
        a.gorundu(1, 30'000);
        QCOMPARE(a.birak(30'001), QList<int>{1});
    }

    void hizli_cevirme_kazandirmaz()
    {
        Sayac a;
        for (int s = 0; s < 20; ++s)
            QCOMPARE(a.gorundu(s, s * 900, 1), QList<int>());
    }

    void duran_sure_sayilmaz()
    {
        Sayac a;
        a.gorundu(1, 0);
        a.s.dur(8'000);
        a.s.dur(600'000);
        QVERIFY(!a.s.isliyor());
        a.gorundu(1, 600'000);
        QVERIFY(a.s.isliyor());
        QCOMPARE(a.birak(609'999), QList<int>());
        Sayac b;
        b.gorundu(1, 0);
        b.s.dur(18'000);
        QCOMPARE(b.birak(900'000), QList<int>{1});   // dolmuştu, sonra örtüldü
    }

    void harfsiz_sayfa_okunmaz()
    {
        Sayac a;
        a.gorundu(1, 0, 0);
        QCOMPARE(a.birak(3'600'000), QList<int>());
    }

    // Aynı sıra başka bölümde ya da yeniden dizilmiş metinde ayrı sayfadır.
    void baska_bolum_ve_baska_dizgi_ayri_sayfa()
    {
        Sayac a;
        const auto harf = [] { return HARF; };
        a.s.gorundu({u"k"_s, 0, 1, 100}, harf, 0, GUN);
        QCOMPARE(a.s.gorundu({u"k"_s, 1, 1, 100}, harf, 10'000, GUN).size(), 0);
        QCOMPARE(a.s.gorundu({u"k"_s, 1, 1, 150}, harf, 20'000, GUN).size(), 0);
        QCOMPARE(a.birak(30'000), QList<int>());
    }

    void gorulen_araliklar_birlesir()
    {
        Sayac a;
        a.s.goruldu(0, 50);   // sayfa yokken etkisiz
        a.gorundu(1, 0);
        a.s.goruldu(100, 200);
        a.s.goruldu(400, 500);
        a.s.goruldu(150, 250);
        a.s.goruldu(250, 260);
        a.s.goruldu(700, 700);
        a.s.dur(5'000);
        a.s.goruldu(260, 400);   // dururken görülen sayılmaz
        a.gorundu(1, 6'000);
        a.s.goruldu(20, 60);
        const auto l = a.s.birak(30'000);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().gun, GUN);
        QCOMPARE(l.first().gorulen, (QList<Aralik>{{20, 60}, {100, 260}, {400, 500}}));
        a.gorundu(1, 40'000);
        a.s.goruldu(0, 1'000);
        QCOMPARE(a.s.birak(40'001).value(0).gorulen, (QList<Aralik>{{0, 1'000}}));
    }

    void gun_degisince_sifirlanir()
    {
        Sayac a;
        a.gorundu(1, 0);
        a.gorundu(2, 10'000);
        a.s.goruldu(200, 300);
        ++a.gun;
        a.gorundu(2, 20'000);   // dolmamıştı: dünün süresi bugüne geçmez
        QCOMPARE(a.gorundu(1, 37'999), QList<int>());
        QCOMPARE(a.birak(50'000), QList<int>());
    }

    // Dün dolan sayfa gece yarısını ekranda geçirdi: dünkü günüyle bildirilir, bugün için yeniden süre ister.
    void gece_yarisini_gecen_dolmus_sayfa()
    {
        Sayac a;
        a.gorundu(1, 0);
        a.s.goruldu(100, 200);
        a.gorundu(1, 18'000);
        ++a.gun;
        QCOMPARE(a.gorundu(1, 19'000), QList<int>());
        a.s.goruldu(150, 250);
        auto l = a.s.birak(20'000);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().gun, GUN);
        QCOMPARE(l.first().gorulen, (QList<Aralik>{{100, 200}}));

        a.gorundu(1, 20'000);
        l = a.s.birak(37'000);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().gun, GUN + 1);
        QCOMPARE(l.first().gorulen, (QList<Aralik>{{150, 250}}));
    }

    void unut_bastan_baslatir()
    {
        Sayac a;
        a.gorundu(1, 0);
        a.s.unut();
        QVERIFY(!a.s.sayfa());
        QCOMPARE(a.birak(60'000), QList<int>());
        a.gorundu(1, 60'000);
        QCOMPARE(a.birak(77'000), QList<int>());
    }
};

QTEST_APPLESS_MAIN(TstSayfaSayaci)
#include "tst_sayfa_sayaci.moc"
