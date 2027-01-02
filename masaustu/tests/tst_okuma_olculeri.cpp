// Okuma sütununun genişlik kuralı (OkumaOlculeri) ve kaydı (Ayarlar.metinGenisligi): docs/superpowers/specs/
// 2027-01-01-okuma-alani-design.md §2, §5.

#include "arayuz/Ayarlar.h"
#include "arayuz/OkumaOlculeri.h"

#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <optional>

using namespace kelam;
using namespace kelam::okuma_olculeri;
using namespace Qt::StringLiterals;

namespace {

const QString YENI = u"gorunum/metinGenisligi"_s, ESKI = u"gorunum/sayfaGenisligi"_s;

QByteArray icerik(const QString& dosya)
{
    QFile f(dosya);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

class TstOkumaOlculeri : public QObject {
    Q_OBJECT

private slots:
    void olculer_data()
    {
        QTest::addColumn<int>("g");
        QTest::addColumn<int>("w");
        QTest::addColumn<int>("punto");
        QTest::addColumn<bool>("cift");
        QTest::addColumn<int>("beklenen");
        struct S { int g, w, punto; bool cift; int beklenen; };
        for (const S& s : {S{OTOMATIK, 1366, 19, false, 660}, S{OTOMATIK, 1599, 27, false, 660}, S{OTOMATIK, 1600, 19, false, 800},
                           S{OTOMATIK, 1600, 27, false, 1016}, S{OTOMATIK, 1920, 15, false, 660}, S{OTOMATIK, 1920, 19, false, 800},
                           S{OTOMATIK, 1920, 27, false, 1137}, S{OTOMATIK, 2199, 19, false, 800}, S{OTOMATIK, 2200, 19, false, 900},
                           S{OTOMATIK, 3440, 19, false, 900}, S{OTOMATIK, 1366, 19, true, 660}, S{OTOMATIK, 1920, 19, true, 800},
                           S{OTOMATIK, 1600, 27, true, 1137}, S{TAM, 1000, 19, false, 780}, S{TAM, 1366, 19, false, 1054},
                           S{TAM, 1920, 19, false, 1600}, S{TAM, 3440, 19, false, 1600}, S{TAM, 1366, 19, true, 1600},
                           S{560, 800, 19, false, 560}, S{780, 900, 19, false, 780}, S{1200, 1366, 19, false, 1054},
                           S{1200, 1920, 19, false, 1200}, S{1200, 1366, 19, true, 1200}})
            QTest::addRow("%d @%d %dpx %s", s.g, s.w, s.punto, s.cift ? "cift" : "tek") << s.g << s.w << s.punto << s.cift << s.beklenen;
    }
    void olculer()
    {
        QFETCH(int, g);
        QFETCH(int, w);
        QFETCH(int, punto);
        QFETCH(bool, cift);
        QTEST(olcu(g, w, punto, cift), "beklenen");
    }

    void en_cok()
    {
        QCOMPARE(enCok(1000, false), 780);
        QCOMPARE(enCok(1366, false), 1054);
        QCOMPARE(enCok(3440, false), 1600);
        QCOMPARE(enCok(1366, true), 549);
        QCOMPARE(enCok(1468, true), 600);
        QCOMPARE(enCok(1920, true), 826);
        QCOMPARE(enCok(2560, true), 1146);
        QCOMPARE(enCok(3440, true), 1586);
        QCOMPARE(enCok(100, true), 0);
    }

    void gorunen_olcu()
    {
        QCOMPARE(gorunen(660, 1366, 19, true), 549);
        QCOMPARE(gorunen(660, 700, 19, false), 588);
        QCOMPARE(gorunen(TAM, 1920, 19, true), 826);
        QCOMPARE(gorunen(1200, 1366, 19, false), 1054);
        QCOMPARE(gorunen(OTOMATIK, 1920, 19, false), 800);
        // Tasarım §2.1, çift sayfa tablosu: Otomatik ve Tam.
        for (const auto& [w, otomatik, tam] : {std::tuple{1366, 549, 549}, {1920, 800, 826}, {2560, 900, 1146}, {3440, 900, 1586}}) {
            QCOMPARE(gorunen(OTOMATIK, w, 19, true), otomatik);
            QCOMPARE(gorunen(TAM, w, 19, true), tam);
        }
    }

    void yakalama_data()
    {
        QTest::addColumn<int>("px");
        QTest::addColumn<int>("w");
        QTest::addColumn<bool>("cift");
        QTest::addColumn<int>("beklenen");
        struct S { int px, w; bool cift; int beklenen; };
        for (const S& s : {S{1050, 1366, false, TAM}, S{1040, 1366, false, 1040}, S{780, 1000, false, 780}, S{668, 1366, false, 660},
                           S{790, 1920, false, 780}, S{795, 1920, false, OTOMATIK}, S{843, 1920, false, 840}, S{893, 2560, false, OTOMATIK},
                           S{400, 1920, false, 560}, S{572, 1920, false, 560}, S{573, 1920, false, 570}, S{826, 1920, true, 830},
                           S{4000, 1920, true, 830}, S{795, 1920, true, OTOMATIK}})
            QTest::addRow("%d @%d %s", s.px, s.w, s.cift ? "cift" : "tek") << s.px << s.w << s.cift << s.beklenen;
    }
    void yakalama()
    {
        QFETCH(int, px);
        QFETCH(int, w);
        QFETCH(bool, cift);
        QTEST(yakala(px, w, 19, cift), "beklenen");
    }

    // Her px, her pencere: kaydedilebilir değer; çift sayfada sona dayanmak Tam seçmez.
    void yakalama_hep_gecerli()
    {
        for (const bool cift : {false, true})
            for (int w = 1000; w <= 3440; w += 20)
                for (const int punto : {15, 19, 27})
                    for (int px = 300; px <= 4000; px += 7) {
                        const int g = yakala(px, w, punto, cift);
                        QVERIFY2(gecerli(g) && !(cift && g == TAM), qPrintable(u"%1 @%2 → %3"_s.arg(px).arg(w).arg(g)));
                    }
    }

    void klavye_adimi_data()
    {
        QTest::addColumn<int>("g");
        QTest::addColumn<int>("yon");
        QTest::addColumn<int>("w");
        QTest::addColumn<bool>("cift");
        QTest::addColumn<int>("beklenen");
        struct S { int g, yon, w; bool cift; int beklenen; };
        for (const S& s : {S{OTOMATIK, 1, 1920, false, 840}, S{OTOMATIK, -1, 1920, false, 760}, S{TAM, -1, 1366, false, 1010},
                           S{1040, 1, 1366, false, TAM}, S{TAM, 1, 1366, false, TAM}, S{780, 1, 1000, false, 780},
                           S{760, 1, 1000, false, 780}, S{560, -1, 1920, false, 560}, S{580, -1, 1920, false, 560},
                           S{660, 1, 1366, true, 660}, S{660, -1, 1366, true, 660}, S{1200, 1, 1920, true, 1200},
                           S{800, 1, 1920, true, 826}, S{TAM, -1, 1920, true, 790}, S{660, 0, 1920, false, 660},
                           // Pencere sütundan dar: genişletmek görünmez, kayıtlı seçim küçülmez.
                           S{780, 1, 800, false, 780}, S{TAM, 1, 800, false, TAM}, S{TAM, -1, 800, false, 650}})
            QTest::addRow("%d %+d @%d %s", s.g, s.yon, s.w, s.cift ? "cift" : "tek") << s.g << s.yon << s.w << s.cift << s.beklenen;
    }
    void klavye_adimi()
    {
        QFETCH(int, g);
        QFETCH(int, yon);
        QFETCH(int, w);
        QFETCH(bool, cift);
        QTEST(adim(g, yon, w, 19, cift), "beklenen");
    }

    void basamaklar()
    {
        for (const auto& [g, b] : {std::pair{560, 0}, {609, 0}, {610, 1}, {660, 1}, {719, 1}, {720, 2}, {1600, 2}, {OTOMATIK, 1}, {TAM, 2}})
            QCOMPARE(basamak(g), b);
        for (const int b : {0, 1, 2})
            QCOMPARE(basamak(basamakOlcusu(b)), b);
        QCOMPARE(basamakOlcusu(0), 560);
        QCOMPARE(basamakOlcusu(1), 660);
        QCOMPARE(basamakOlcusu(2), 780);
        for (const int g : {0, -1, 560, 1600})
            QVERIFY(gecerli(g));
        for (const int g : {-2, 1, 559, 1601})
            QVERIFY(!gecerli(g));
    }

    // Yan panel açılınca metin yeniden dizilmez: Otomatik tek sayfada panelin yerini bırakır.
    void otomatik_panele_yer_birakir()
    {
        for (int w = 1600; w <= 3440; ++w)
            for (int punto = 15; punto <= 27; ++punto)
                QVERIFY2(olcu(OTOMATIK, w, punto, false) <= w - 184 - yanPanel(w), qPrintable(u"%1 px, %2"_s.arg(w).arg(punto)));
        QCOMPARE(yanPanel(1366), 360);
        QCOMPARE(yanPanel(1600), 400);
        QCOMPARE(yanPanel(1920), 440);
    }

    // Tasarım §1'deki ölçülmüş tablo (yazı, punto; sütun = metin ölçüsü).
    void satirdaki_harf()
    {
        static constexpr int ENLER[] = {560, 660, 780, 800, 900, 1054, 1200, 1600};
        struct S { int yazi, punto; int harf[8]; };
        static constexpr S TABLO[] = {{2, 15, {77, 92, 109, 112, 127, 150, 171, 229}}, {2, 19, {60, 71, 85, 88, 99, 117, 134, 180}},
                                      {2, 23, {49, 58, 70, 72, 81, 96, 110, 148}},     {2, 27, {41, 49, 59, 60, 69, 81, 93, 125}},
                                      {0, 19, {58, 69, 83, 85, 96, 114, 130, 175}},    {1, 19, {67, 79, 94, 97, 110, 129, 148, 198}}};
        for (const S& s : TABLO)
            for (int i = 0; i < 8; ++i) {
                const int h = satirHarfi(ENLER[i], s.punto, s.yazi);
                QVERIFY2(std::abs(h - s.harf[i]) <= 3, qPrintable(u"yazı %1, %2 px, %3: %4"_s.arg(s.yazi).arg(s.punto).arg(ENLER[i]).arg(h)));
            }
        for (const auto& [en, harf] : {std::pair{660, 71}, {800, 87}, {900, 99}, {1600, 180}})
            QVERIFY(std::abs(satirHarfi(en, 19, 2) - harf) <= 1);
    }

    void kayit_okunur_data()
    {
        QTest::addColumn<QVariant>("yeni");
        QTest::addColumn<QVariant>("eski");
        QTest::addColumn<int>("beklenen");
        const QVariant yok;
        QTest::newRow("bos") << yok << yok << 0;
        QTest::newRow("yalniz eski dar") << yok << QVariant(0) << 560;
        QTest::newRow("yalniz eski normal") << yok << QVariant(1) << 660;
        QTest::newRow("yalniz eski genis") << yok << QVariant(2) << 780;
        QTest::newRow("uyumlu") << QVariant(1000) << QVariant(2) << 1000;
        QTest::newRow("eski surumde degisti") << QVariant(1000) << QVariant(0) << 560;
        QTest::newRow("eski gecersiz") << QVariant(1000) << QVariant(7) << 1000;
        QTest::newRow("tam") << QVariant(-1) << QVariant(2) << -1;
        QTest::newRow("otomatik") << QVariant(0) << QVariant(1) << 0;
        QTest::newRow("otomatik, eskide genis") << QVariant(0) << QVariant(2) << 780;
        QTest::newRow("yeni gecersiz") << QVariant(5000) << yok << 0;
        QTest::newRow("yeni gecersiz, eski var") << QVariant(5000) << QVariant(0) << 560;
        QTest::newRow("ikisi bozuk") << QVariant(u"geniş"_s) << QVariant(u"geniş"_s) << 0;
    }
    void kayit_okunur()
    {
        QFETCH(QVariant, yeni);
        QFETCH(QVariant, eski);
        QFETCH(int, beklenen);
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            QSettings s(dosya, QSettings::IniFormat);
            if (yeni.isValid())
                s.setValue(YENI, yeni);
            if (eski.isValid())
                s.setValue(ESKI, eski);
        }
        const QByteArray once = icerik(dosya);
        {
            Ayarlar a(dosya);
            QCOMPARE(a.metinGenisligi(), beklenen);
            QCOMPARE(a.sayfaGenisligi(), basamak(beklenen));
            QCOMPARE(a.metinOlcusu(), beklenen == OTOMATIK ? 660 : beklenen == TAM ? 1600 : beklenen);
        }
        QCOMPARE(icerik(dosya), once);   // okurken yazım yok
    }

    void kayit_yazilir()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        const auto kayitli = [&](const QString& anahtar) {
            QSettings s(dosya, QSettings::IniFormat);
            return s.contains(anahtar) ? std::optional(s.value(anahtar).toInt()) : std::nullopt;
        };
        {
            Ayarlar a(dosya);
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            int yayinda = -5;   // sinyal anında ikisi de yenidir
            connect(&a, &Ayarlar::degisti, this, [&] { yayinda = a.metinGenisligi(); });
            a.metinGenisligiAyarla(1000);
            QCOMPARE(degisti.size(), 1);
            QCOMPARE(yayinda, 1000);
            a.metinGenisligiAyarla(1000);
            for (const int g : {-2, 1, 559, 1601})
                a.metinGenisligiAyarla(g);
            QCOMPARE(degisti.size(), 1);
            QCOMPARE(a.metinGenisligi(), 1000);
        }
        QCOMPARE(kayitli(YENI), 1000);
        QCOMPARE(kayitli(ESKI), 2);
        {
            Ayarlar a(dosya);
            QCOMPARE(a.metinGenisligi(), 1000);
            a.metinGenisligiAyarla(TAM);
        }
        QCOMPARE(kayitli(YENI), -1);
        QCOMPARE(kayitli(ESKI), 2);
        QCOMPARE(Ayarlar(dosya).metinGenisligi(), TAM);
    }

    // Hiç seçmemişken Otomatik'e basmak da seçimdir: kalıcı olur, ama görünen değişmediğinden sinyal yoktur.
    void ayni_deger_ilk_seciste_yazilir()
    {
        for (const int ilk : {OTOMATIK, 660}) {
            QTemporaryDir dizin;
            const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
            if (ilk == 660)
                QSettings(dosya, QSettings::IniFormat).setValue(ESKI, 1);
            {
                Ayarlar a(dosya);
                QCOMPARE(a.metinGenisligi(), ilk);
                QSignalSpy degisti(&a, &Ayarlar::degisti);
                a.metinGenisligiAyarla(ilk);
                QCOMPARE(degisti.size(), 0);
            }
            QSettings s(dosya, QSettings::IniFormat);
            QVERIFY(s.contains(YENI));
            QCOMPARE(s.value(YENI).toInt(), ilk);
            QCOMPARE(s.value(ESKI).toInt(), 1);
        }
    }

    // Eski özellik (Okur Sunum kullanır): basamak yazar; Otomatik'ten Normal'e geçmek değişikliktir.
    void eski_ozellik()
    {
        QTemporaryDir dizin;
        Ayarlar a(dizin.filePath(u"ayarlar.ini"_s));
        QCOMPARE(a.sayfaGenisligi(), 1);
        QSignalSpy degisti(&a, &Ayarlar::degisti);
        a.sayfaGenisligiAyarla(1);
        QCOMPARE(a.metinGenisligi(), 660);
        QCOMPARE(degisti.size(), 1);
        a.sayfaGenisligiAyarla(2);
        QCOMPARE(a.metinGenisligi(), 780);
        a.sayfaGenisligiAyarla(3);
        a.sayfaGenisligiAyarla(-1);
        QCOMPARE(a.metinGenisligi(), 780);
        QCOMPARE(degisti.size(), 2);
    }

    void kagit_dokusu_ayari()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QVERIFY(!a.kagitDokusu());
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.kagitDokusuAyarla(true);
            a.kagitDokusuAyarla(true);
            QCOMPARE(degisti.size(), 1);
        }
        QVERIFY(Ayarlar(dosya).kagitDokusu());
    }
};

QTEST_MAIN(TstOkumaOlculeri)
#include "tst_okuma_olculeri.moc"
