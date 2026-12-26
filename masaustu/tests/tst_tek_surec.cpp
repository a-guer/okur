// Aynı bilgisayarda tek Okur (tasarım §5.5): ikinci süreç başlamaz, ilkine "öne gel" iletir; kilit sahibi ölürse bayat
// kilit devralınır. İki TekSurec nesnesi iki süreci temsil eder (QLockFile aynı süreçteki ikinci kilidi de reddeder).

#include "arayuz/TekSurec.h"

#include <QElapsedTimer>
#include <QFile>
#include <QLockFile>
#include <QProcess>
#include <QSignalSpy>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QtTest>

using kelam::TekSurec;
using namespace Qt::StringLiterals;

class TstTekSurec : public QObject {
    Q_OBJECT

private slots:
    void ilk_surec_ilk_olur_ikinci_olmaz_ve_oneGel_iletir()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        TekSurec birinci;
        QVERIFY(birinci.ilkMi(u"okur-sinama"_s, dizin.path()));
        QSignalSpy oneGel(&birinci, &TekSurec::oneGelIstendi);

        TekSurec ikinci;
        QVERIFY(!ikinci.ilkMi(u"okur-sinama"_s, dizin.path()));
        QTRY_COMPARE_WITH_TIMEOUT(oneGel.size(), 1, 5000);   // ilk sürecin olay döngüsü iletiyi alır

        // Üçüncü de aynı: her denemede bir "öne gel".
        TekSurec ucuncu;
        QVERIFY(!ucuncu.ilkMi(u"okur-sinama"_s, dizin.path()));
        QTRY_COMPARE_WITH_TIMEOUT(oneGel.size(), 2, 5000);
    }

    // Wayland: ikinci süreç XDG_ACTIVATION_TOKEN'ını iletir; ilk süreç pencereyi bununla etkinleştirir.
    void oneGel_etkinlestirme_belirtecini_tasir()
    {
        QTemporaryDir dizin;
        TekSurec birinci;
        QVERIFY(birinci.ilkMi(u"okur-sinama"_s, dizin.path()));
        QSignalSpy oneGel(&birinci, &TekSurec::oneGelIstendi);
        const QByteArray eski = qgetenv("XDG_ACTIVATION_TOKEN");
        auto geri = qScopeGuard([&] {
            if (eski.isNull())
                qunsetenv("XDG_ACTIVATION_TOKEN");
            else
                qputenv("XDG_ACTIVATION_TOKEN", eski);
        });
        qputenv("XDG_ACTIVATION_TOKEN", "belirtec-123");
        TekSurec ikinci;
        QVERIFY(!ikinci.ilkMi(u"okur-sinama"_s, dizin.path()));
        QTRY_COMPARE_WITH_TIMEOUT(oneGel.size(), 1, 5000);
        QCOMPARE(oneGel.first().at(0).toString(), u"belirtec-123"_s);
        // Belirteç yoksa boş.
        qunsetenv("XDG_ACTIVATION_TOKEN");
        TekSurec ucuncu;
        QVERIFY(!ucuncu.ilkMi(u"okur-sinama"_s, dizin.path()));
        QTRY_COMPARE_WITH_TIMEOUT(oneGel.size(), 2, 5000);
        QCOMPARE(oneGel.last().at(0).toString(), QString());
    }

    // İleti ulaşmazsa (kilit sahibi dinlemiyor): bayat kilit temizlenip yeniden denenir; sahip ölüyse ikinci süreç
    // sessizce çıkmaz, ilk olur. (Canlı ama dinlemeyen sahip varsa çıkar: o süreç çalışıyordur.)
    void ileti_ulasmazsa_bayat_kilit_temizlenir_ve_yeniden_denenir()
    {
        QTemporaryDir dizin;
        // Kilit canlı bir sürecin (bu süreç; dinlemiyor): ikinci süreç çıkar, ama sonsuza dek beklemez.
        QLockFile tutan(dizin.filePath(u"okur.kilit"_s));
        tutan.setStaleLockTime(0);
        QVERIFY(tutan.tryLock(0));
        QElapsedTimer t;
        t.start();
        {
            TekSurec ikinci;
            QVERIFY(!ikinci.ilkMi(u"okur-sinama"_s, dizin.path()));
        }
        QVERIFY2(t.elapsed() < 15000, qPrintable(QString::number(t.elapsed())));
        // Sahip bu arada ölür (iletiye yanıt veremez): yeni süreç ilk olur.
        tutan.unlock();
        TekSurec ucuncu;
        QVERIFY(ucuncu.ilkMi(u"okur-sinama"_s, dizin.path()));
    }

    void farkli_dizin_ya_da_anahtar_birbirini_engellemez()
    {
        QTemporaryDir d1, d2;
        TekSurec a, b, c;
        QVERIFY(a.ilkMi(u"okur-sinama"_s, d1.path()));
        QVERIFY(b.ilkMi(u"okur-sinama"_s, d2.path()));   // başka veri dizini (başka kullanıcı/kurulum)
        QVERIFY(!c.ilkMi(u"okur-sinama"_s, d1.path()));
    }

    void ilk_surec_gidince_yenisi_ilk_olur()
    {
        QTemporaryDir dizin;
        {
            TekSurec birinci;
            QVERIFY(birinci.ilkMi(u"okur-sinama"_s, dizin.path()));
        }   // süreç bitti: kilit ve soket bırakıldı
        TekSurec ikinci;
        QVERIFY(ikinci.ilkMi(u"okur-sinama"_s, dizin.path()));
    }

    // Kilit sahibi çökerse (kilit dosyası kalır, soket yok): ölü sürecin kilidi bayat sayılır ve devralınır.
    void olu_surecin_kilidi_devralinir()
    {
        QTemporaryDir dizin;
        // Kesin ölü bir pid: kısa ömürlü bir süreç başlatılıp beklenir.
        QProcess p;
        p.start(u"true"_s, {});
        QVERIFY(p.waitForStarted(10000));
        const qint64 olu = p.processId();
        QVERIFY(p.waitForFinished(10000));
        QVERIFY(olu > 0);
        QFile kilit(dizin.filePath(u"okur.kilit"_s));
        QVERIFY(kilit.open(QIODevice::WriteOnly));
        kilit.write(QByteArray::number(olu) + "\n" + "kelam-okur\n" + QSysInfo::machineHostName().toUtf8() + "\n");
        kilit.close();
        TekSurec t;
        QVERIFY(t.ilkMi(u"okur-sinama"_s, dizin.path()));
    }
};

QTEST_GUILESS_MAIN(TstTekSurec)
#include "tst_tek_surec.moc"
