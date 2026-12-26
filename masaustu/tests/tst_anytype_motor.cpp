#include <QtTest>

#include "cekirdek/anytype/GrpcWeb.h"
#include "cekirdek/anytype/MotorMesajlari.h"
#include "cekirdek/anytype/MotorSureci.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

class TstAnytypeMotor : public QObject {
    Q_OBJECT
private:
    QString motorYolu() const { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }

private slots:
    void test_eksik_ikili_hata_verir()
    {
        QTemporaryDir d;
        MotorSureci m;
        QString hata;
        QVERIFY(!m.baslat({d.filePath(u"yok"_s), d.path(), std::chrono::seconds(2)}, &hata));
        QVERIFY(!hata.isEmpty());
        QVERIFY(!m.calisiyor());
    }

    void test_hazir_satiri_gelmezse_zaman_asimi()
    {
        QTemporaryDir d;
        const QString betik = d.filePath(u"sahte.sh"_s);
        QFile f(betik);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\nexec sleep 60\n");
        f.close();
        QVERIFY(QFile::setPermissions(betik, QFile::permissions(betik) | QFileDevice::ExeOwner));
        MotorSureci m;
        QString hata;
        QElapsedTimer t;
        t.start();
        QVERIFY(!m.baslat({betik, d.path(), std::chrono::seconds(1)}, &hata));
        QVERIFY(!hata.isEmpty());
        QVERIFY(t.elapsed() < 8000);
        QVERIFY(!m.calisiyor());
    }

    // Her başlatmada motor.log bir önceki koşunun günlüğünü motor.log.1'e devreder (yalnız bir yedek) ve 0600 ile açılır.
    void test_gunluk_baslangicta_doner_ve_0600()
    {
        QTemporaryDir d;
        const QString betik = d.filePath(u"sahte.sh"_s);
        QFile f(betik);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\necho 'gRPC Web proxy started at: 127.0.0.1:9'\nexec sleep 60\n");
        f.close();
        QVERIFY(QFile::setPermissions(betik, QFile::permissions(betik) | QFileDevice::ExeOwner));
        const QString log = d.filePath(u"motor.log"_s), yedek = d.filePath(u"motor.log.1"_s);
        auto yaz = [](const QString& yol, const QByteArray& v) {
            QFile g(yol);
            QVERIFY(g.open(QIODevice::WriteOnly));
            g.write(v);
        };
        yaz(log, "ESKI-GUNLUK\n");
        yaz(yedek, "COK-ESKI\n");
        auto oku = [](const QString& yol) {
            QFile g(yol);
            return g.open(QIODevice::ReadOnly) ? g.readAll() : QByteArray("<yok>");
        };
        {
            MotorSureci m;
            QString hata;
            QVERIFY2(m.baslat({betik, d.path(), std::chrono::seconds(5)}, &hata), qPrintable(hata));
            m.durdur(500);
        }
        QCOMPARE(oku(yedek), QByteArray("ESKI-GUNLUK\n"));   // önceki günlük yedeğe, eski yedek gitti
        const QByteArray yeni = oku(log);
        QVERIFY2(yeni.contains("gRPC Web proxy started"), yeni.constData());
        QVERIFY(!yeni.contains("ESKI-GUNLUK"));
        QCOMPARE(QFile::permissions(log) & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther
                         | QFileDevice::WriteOther | QFileDevice::ExeGroup | QFileDevice::ExeOther),
            QFileDevice::Permissions());
        QVERIFY(QFile::permissions(log) & QFileDevice::WriteOwner);
        QVERIFY(QFile::permissions(yedek) & QFileDevice::ReadOwner);
        QCOMPARE(QFile::permissions(yedek) & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
    }

    void test_baslar_ve_surum_dondurur()
    {
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; gerçek motor sınaması atlandı");
        QTemporaryDir d;
        MotorSureci m;
        QString hata;
        QVERIFY2(m.baslat({motorYolu(), d.path(), std::chrono::seconds(30)}, &hata), qPrintable(hata));
        QVERIFY(m.calisiyor());
        QVERIFY(m.grpcWebAdresi().port() > 0);
        QCOMPARE(m.gizli().size(), 64);
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, m.grpcWebAdresi());
        QString ghata;
        const QByteArray y = g.cagir(u"AppGetVersion"_s, appGetVersion(), {{"local-api-secret", m.gizli()}}, &ghata);
        QVERIFY2(ghata.isEmpty(), qPrintable(ghata));
        const SurumYaniti s = SurumYaniti::coz(y);
        QVERIFY(!s.hata.var());
        QVERIFY(!s.surum.isEmpty());
        // sır günlüğe sızmamalı
        QFile log(d.filePath(u"motor.log"_s));
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(!log.readAll().contains(m.gizli()));
        m.durdur();
        QVERIFY(!m.calisiyor());
    }

    void test_stdin_kapaninca_motor_kapanir()
    {
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; gerçek motor sınaması atlandı");
        QTemporaryDir d;
        MotorSureci m;
        QString hata;
        QVERIFY2(m.baslat({motorYolu(), d.path(), std::chrono::seconds(30)}, &hata), qPrintable(hata));
        QSignalSpy kapandi(&m, &MotorSureci::beklenmedikCikis);
        m.stdinKapat();
        QVERIFY(kapandi.wait(20000));
        QVERIFY(!m.calisiyor());
    }

    void test_durdur_temiz_kapatir()
    {
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; gerçek motor sınaması atlandı");
        QTemporaryDir d;
        MotorSureci m;
        QString hata;
        QVERIFY2(m.baslat({motorYolu(), d.path(), std::chrono::seconds(30)}, &hata), qPrintable(hata));
        QSignalSpy kapandi(&m, &MotorSureci::beklenmedikCikis);
        QElapsedTimer t;
        t.start();
        m.durdur();
        QVERIFY(!m.calisiyor());
        QVERIFY(t.elapsed() < 14000);  // kill'e kalmadan temiz çıkış
        QCOMPARE(kapandi.count(), 0);  // istenen kapanış "beklenmedik" sayılmaz
        m.durdur();                    // ikinci çağrı zararsız
    }
};

QTEST_GUILESS_MAIN(TstAnytypeMotor)
#include "tst_anytype_motor.moc"
