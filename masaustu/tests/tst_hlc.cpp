#include <QtTest>

#include <algorithm>
#include <thread>
#include <tuple>
#include <vector>

#include "cekirdek/depo/Hlc.h"

using namespace kelam;
using namespace Qt::StringLiterals;

// Android HlcTest'in karşılıkları (aynı girdiler, aynı beklenenler) + masaüstüne özgü desen denetimleri.
class TstHlc : public QObject {
    Q_OBJECT
private slots:
    void bicim_13_4_cihaz()
    {
        const QString damga = Hlc::bicim(1733011200000, 7, u"abc"_s);
        QCOMPARE(damga, u"1733011200000-0007-abc"_s);
        QVERIFY(Hlc::desen().match(damga).hasMatch());
        QCOMPARE(Hlc::ms(damga), 1733011200000);
    }

    void saat_geri_gidince_sayac_artar()
    {
        qint64 simdi = 1000;
        Hlc hlc(u"a"_s, [&] { return simdi; });
        QCOMPARE(hlc.damga(), u"0000000001000-0000-a"_s);
        simdi = 900;
        QCOMPARE(hlc.damga(), u"0000000001000-0001-a"_s);
        QCOMPARE(hlc.son(), u"0000000001000-0001-a"_s);
    }

    void gozlem_saati_ileri_ceker()
    {
        Hlc hlc(u"a"_s, [] { return qint64(1000); });
        const QString uzak = u"0000000005000-0003-b"_s;
        hlc.gozlem(uzak);
        const QString damga = hlc.damga();
        QVERIFY2(damga > uzak, qPrintable(damga + u" > "_s + uzak));
        QCOMPARE(Hlc::ms(damga), 5000);
    }

    void gozlem_eski_uzak_saati_geri_cekmez()
    {
        Hlc hlc(u"a"_s, [] { return qint64(9000); });
        hlc.damga();
        hlc.gozlem(u"0000000005000-0003-b"_s);
        QCOMPARE(hlc.damga(), u"0000000009000-0001-a"_s);
    }

    void gozlem_ayni_ms_sayaci_asar()
    {
        Hlc hlc(u"a"_s, [] { return qint64(5000); });
        QCOMPARE(hlc.damga(), u"0000000005000-0000-a"_s);
        hlc.gozlem(u"0000000005000-0007-b"_s);   // aynı ms: sayaç max(0,7)+1
        QCOMPARE(hlc.son(), u"0000000005000-0008-a"_s);
        QCOMPARE(hlc.damga(), u"0000000005000-0009-a"_s);
    }

    void gozlem_bozuk_damgayi_yoksayar()
    {
        Hlc hlc(u"a"_s, [] { return qint64(1000); });
        hlc.gozlem(u"9999999999999-0000-b\n"_s);   // sonda satır sonu: desene uymaz
        hlc.gozlem(u"bozuk"_s);
        QCOMPARE(hlc.damga(), u"0000000001000-0000-a"_s);
    }

    void kaldigi_yerden_surer()
    {
        Hlc hlc(u"a"_s, [] { return qint64(1000); }, u"0000000002000-0004-a"_s);
        QCOMPARE(hlc.damga(), u"0000000002000-0005-a"_s);
    }

    void sayac_tasarsa_ms_artar()
    {
        const qint64 ms = 1733011200000;
        Hlc hlc(u"a"_s, [&] { return ms; });
        QString onceki, son;
        for (int i = 0; i < 10001; ++i) {
            son = hlc.damga();
            if (!(son > onceki))
                QFAIL(qPrintable(son + u" > "_s + onceki));
            onceki = son;
        }
        QCOMPARE(Hlc::ms(son), ms + 1);
        QCOMPARE(son, QString::number(ms + 1) + u"-0000-a"_s);
        QVERIFY(Hlc::desen().match(son).hasMatch());
    }

    void dize_sirasi_zaman_sirasidir()
    {
        using Uclu = std::tuple<qint64, int, QString>;
        QList<Uclu> ucluler = {{5, 0, u"b"_s}, {5, 0, u"a"_s}, {1000, 3, u"a"_s}, {999, 9999, u"z"_s},
                               {1733011200000, 1, u"a"_s}, {1733011200000, 10, u"a"_s}, {0, 0, u"a"_s},
                               {1733011200000, 2, u"a"_s}, {42, 1, u"c"_s}};
        auto dize = [](const Uclu& u) { return Hlc::bicim(std::get<0>(u), std::get<1>(u), std::get<2>(u)); };
        QList<Uclu> dizeyle = ucluler;
        std::stable_sort(dizeyle.begin(), dizeyle.end(), [&](const Uclu& x, const Uclu& y) { return dize(x) < dize(y); });
        QList<Uclu> zamanla = ucluler;
        std::stable_sort(zamanla.begin(), zamanla.end());
        QCOMPARE(dizeyle, zamanla);
    }

    // Aynı saatle (sayaç ve taşma yolu) dört iş parçacığı: her birinin damgaları kesin artan, hepsi tekil.
    void eszamanli_damgalar_artan_ve_tekil()
    {
        Hlc hlc(u"a"_s, [] { return qint64(1733011200000); });
        constexpr int ISCI = 4, ADET = 5000;
        std::vector<QStringList> damgalar(ISCI);
        std::vector<std::thread> isciler;
        for (int i = 0; i < ISCI; ++i)
            isciler.emplace_back([&, i] {
                for (int j = 0; j < ADET; ++j)
                    damgalar[i].append(hlc.damga());
            });
        for (auto& t : isciler)
            t.join();
        QSet<QString> hepsi;
        for (const QStringList& liste : damgalar) {
            for (qsizetype j = 1; j < liste.size(); ++j)
                QVERIFY2(liste[j] > liste[j - 1], qPrintable(liste[j] + u" > "_s + liste[j - 1]));
            for (const QString& d : liste)
                hepsi.insert(d);
        }
        QCOMPARE(hepsi.size(), ISCI * ADET);
        QCOMPARE(Hlc::ms(hlc.son()), 1733011200001);   // 20000 damga: bir kez taştı
    }

    void eski_damga_sayac_sifir()
    {
        QCOMPARE(Hlc::eski(1234, u"cihaz"_s), u"0000000001234-0000-cihaz"_s);
        QCOMPARE(Hlc::eski(-5, u"a"_s), u"0000000000000-0000-a"_s);
    }

    // Sunucu deseni re.ASCII + fullmatch: ASCII dışı rakam ve sondaki satır sonu kabul edilmez.
    void desen_sunucuyla_ayni_data()
    {
        QTest::addColumn<QString>("dize");
        QTest::addColumn<bool>("uyar");
        QTest::newRow("geçerli") << u"1733011200000-0007-abc"_s << true;
        QTest::newRow("32 hex cihaz") << u"1733011200000-0000-0123456789abcdef0123456789abcdef"_s << true;
        QTest::newRow("tire ve alt çizgi") << u"0000000000000-0000-a_b-C"_s << true;
        QTest::newRow("satır sonu") << u"1733011200000-0007-abc\n"_s << false;
        QTest::newRow("Arapça rakam") << (QString(QChar(0x0661)) + u"733011200000-0007-abc"_s) << false;
        QTest::newRow("12 hane") << u"173301120000-0007-abc"_s << false;
        QTest::newRow("cihaz yok") << u"1733011200000-0007-"_s << false;
        QTest::newRow("65 karakter cihaz") << (u"1733011200000-0007-"_s + QString(65, u'a')) << false;
        QTest::newRow("nokta") << u"1733011200000-0007-a.b"_s << false;
    }
    void desen_sunucuyla_ayni()
    {
        QFETCH(QString, dize);
        QFETCH(bool, uyar);
        QCOMPARE(Hlc::desen().match(dize).hasMatch(), uyar);
    }
};

QTEST_GUILESS_MAIN(TstHlc)
#include "tst_hlc.moc"
