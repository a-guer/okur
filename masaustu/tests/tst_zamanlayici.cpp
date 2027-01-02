// EsitlemeZamanlayici (sanal saat, elle denetle) ve çıkıştaki son döngünün süre sınırı.

#include <QtTest>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include "arayuz/EsitlemeZamanlayici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/depo/Depo.h"
#include "yardimci/SahteHttpSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

struct Sanal {
    qint64 saat = 0;
    EsitlemeZamanlayici z{[this] { return saat; }};
    QStringList istekler;
    Sanal()
    {
        QObject::connect(&z, &EsitlemeZamanlayici::esitle, &z, [this](const QString& n) { istekler.append(n); });
    }
    // Saati adim ms'lik adımlarla hedefe ilerletir, her adımda denetler.
    void ilerle(qint64 hedef, qint64 adim = 100)
    {
        while (saat < hedef) {
            saat = std::min(saat + adim, hedef);
            z.denetle();
        }
    }
};

} // namespace

class TstZamanlayici : public QObject {
    Q_OBJECT

private slots:
    void acilista_bir_dongu()
    {
        Sanal s;
        QVERIFY(s.istekler.isEmpty());
        s.z.baslat();
        QCOMPARE(s.istekler, QStringList{u"acilis"_s});
        s.z.baslat();   // ikinci çağrı yok sayılır
        s.ilerle(29'900);
        QCOMPARE(s.istekler.size(), 1);
    }

    void otuz_saniyede_bir()
    {
        Sanal s;
        s.z.baslat();
        s.ilerle(95'000);
        QCOMPARE(s.istekler, (QStringList{u"acilis"_s, u"periyodik"_s, u"periyodik"_s, u"periyodik"_s}));
    }

    void degisiklikler_uc_saniyede_birlesir()
    {
        Sanal s;
        s.z.baslat();
        s.istekler.clear();
        for (int sn : {0, 1, 2}) {
            s.ilerle(sn * 1000);
            s.z.gidenDegisti();
        }
        s.ilerle(4'900);
        QVERIFY(s.istekler.isEmpty());
        s.ilerle(5'000);
        QCOMPARE(s.istekler, QStringList{u"degisiklik"_s});
        s.ilerle(9'000);
        QCOMPARE(s.istekler.size(), 1);
        // İstekten sonra 30 sn'lik sayaç yeniden başlar: sonraki periyodik 35. sn'de.
        s.ilerle(34'900);
        QCOMPARE(s.istekler.size(), 1);
        s.ilerle(35'000);
        QCOMPARE(s.istekler.last(), u"periyodik"_s);
    }

    void kitap_kapaninca()
    {
        Sanal s;
        s.z.kitapKapandi();   // başlamadan istek yok
        QVERIFY(s.istekler.isEmpty());
        s.z.baslat();
        s.ilerle(10'000);
        s.z.kitapKapandi();
        QCOMPARE(s.istekler, (QStringList{u"acilis"_s, u"kitap"_s}));
        s.ilerle(39'900);
        QCOMPARE(s.istekler.size(), 2);
        s.ilerle(40'000);
        QCOMPARE(s.istekler.size(), 3);
    }

    void ag_gelince()
    {
        Sanal s;
        s.z.baslat();
        s.istekler.clear();
        s.z.agDurumu(false);
        s.z.gidenDegisti();
        s.ilerle(60'000);   // çevrimdışı: ne ertelenen ne periyodik
        QVERIFY(s.istekler.isEmpty());
        s.z.agDurumu(true);
        QCOMPARE(s.istekler, QStringList{u"ag"_s});
        s.z.agDurumu(true);   // zaten çevrimiçi: yeni istek yok
        s.ilerle(60'000 + 29'900);
        QCOMPARE(s.istekler.size(), 1);   // bekleyen değişiklik "ag" isteğiyle gitti
    }

    void durunca_istek_yok()
    {
        Sanal s;
        s.z.baslat();
        s.z.gidenDegisti();
        s.z.durdur();
        s.ilerle(100'000);
        s.z.kitapKapandi();
        QCOMPARE(s.istekler, QStringList{u"acilis"_s});
    }

    // İnceleme 2: çevrimdışıyken vadesi geçmiş istekler 0 ms'lik zamanlayıcıyı sonsuza dek yeniden kurmaz
    // (%100 işlemci); ağ gelince tek istek gider ve zamanlayıcı yeniden kurulur.
    void cevrimdisiyken_zamanlayici_donmez()
    {
        qint64 saat = 0;
        EsitlemeZamanlayici z([&saat] { return saat; }, true);
        QStringList istekler;
        connect(&z, &EsitlemeZamanlayici::esitle, &z, [&istekler](const QString& n) { istekler.append(n); });
        z.baslat();
        QVERIFY(z.kalanMs() > 0);
        z.agDurumu(false);
        z.gidenDegisti();
        saat = 60'000;   // ertelenen ve periyodik vadeler geçti
        z.denetle();
        QCOMPARE(z.kalanMs(), -1);   // kurulu değil (0 ms'lik döngü yok)
        QTest::qWait(50);
        QCOMPARE(istekler, QStringList{u"acilis"_s});
        z.agDurumu(true);
        QCOMPARE(istekler.last(), u"ag"_s);
        QVERIFY(z.kalanMs() > 0);
    }

    // Sınır: zamanlayıcı ne kadar sık isterse istesin veri iş parçacığı kuyruğunda en çok bir istek bekler.
    void istekler_kuyrukta_birlesir()
    {
        QTemporaryDir dizin;
        QAtomicInt cekme;
        SahteHttpSunucusu http([&cekme](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.startsWith("/v1/sync/pull")) {
                cekme.fetchAndAddRelaxed(1);
                QThread::msleep(300);   // döngü sürerken yeni istekler gelir
                return SahteHttpSunucusu::Yanit{200, R"({"changes":[],"next":0,"more":false,"epoch":1})"};
            }
            return SahteHttpSunucusu::Yanit{200, R"({"version":1,"epoch":1})"};
        });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        vekil->kimlikAyarla(http.adres(), u"tok"_s, u"u1"_s);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        vekil->esitle(u"ilk"_s);
        QTRY_COMPARE_WITH_TIMEOUT(cekme.loadRelaxed(), 1, 5000);   // ilk döngü sürüyor
        for (int i = 0; i < 50; ++i)
            vekil->esitle(u"yagmur"_s);
        QTest::qWait(1200);
        QCOMPARE(cekme.loadRelaxed(), 2);   // çalışan + birleşmiş tek istek
        vekil->durdur();
    }

    // Çıkışta son döngü kuyruktaki son konumdan sonra çalışır ve en çok ~2 sn bekler (yanıtsız sunucu).
    void cikista_son_dongu_en_cok_iki_saniye()
    {
        QTemporaryDir dizin;
        std::atomic<bool> asili{false};
        QAtomicInt cekme;
        SahteHttpSunucusu http([&](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.startsWith("/v1/sync/pull")) {
                cekme.fetchAndAddRelaxed(1);
                if (asili) {
                    SahteHttpSunucusu::Yanit y;
                    y.yanitsiz = true;
                    return y;
                }
                return SahteHttpSunucusu::Yanit{200, R"({"changes":[],"next":0,"more":false,"epoch":1})"};
            }
            if (i.yol.startsWith("/v1/sync/push"))
                return SahteHttpSunucusu::Yanit{200, R"({"results":[],"epoch":1})"};
            return SahteHttpSunucusu::Yanit{200, R"({"version":1,"epoch":1})"};
        });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        vekil->kimlikAyarla(http.adres(), u"tok"_s, u"u1"_s);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        asili = true;
        vekil->konumYaz(u"herkul:risale:sozler"_s, uR"({"version":2,"textPosition":5})"_s, 0.2);
        QElapsedTimer t;
        t.start();
        vekil->durdur();
        const qint64 gecen = t.elapsed();
        QVERIFY2(gecen < 4000, qPrintable(QString::number(gecen)));
        QVERIFY2(gecen >= 1500, qPrintable(QString::number(gecen)));   // son döngü gerçekten denendi
        QCOMPARE(cekme.loadRelaxed(), 1);
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        QVERIFY(depo.kayit(u"kitap"_s, u"herkul:risale:sozler"_s));   // son konum kaybolmadı
        QCOMPARE(depo.gidenSayisi(), 1);                               // gönderilemedi, sonraki açılışta gider
    }
};

QTEST_MAIN(TstZamanlayici)
#include "tst_zamanlayici.moc"
