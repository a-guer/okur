#include "cekirdek/Kaynaklar.h"
#include "yardimci/Varlik.h"

#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtTest>

namespace {
int uyariSayisi = 0;
QtMessageHandler oncekiYakalayici = nullptr;

void sayac(QtMsgType tur, const QMessageLogContext& baglam, const QString& ileti)
{
    if (tur == QtWarningMsg || tur == QtCriticalMsg || tur == QtFatalMsg)
        ++uyariSayisi;
    if (oncekiYakalayici)
        oncekiYakalayici(tur, baglam, ileti);
}
}

class TstIskelet : public QObject {
    Q_OBJECT
private slots:
    void surum_tanimli() { QCOMPARE(QString(KELAM_SURUM), QStringLiteral("0.5.0")); }

    // Depodan çalışmada külliyat derlemenin özel varlık dizinindedir (özel depoda app/src/main/assets/herkul,
    // açık depoda okur-varliklar/assets/herkul; src/CMakeLists.txt KELAM_HERKUL_DIZINI).
    void depo_koku_kulliyati_gorur()
    {
        QVERIFY(qEnvironmentVariableIsEmpty("KELAM_HERKUL"));
        kelam::sinama::kulliyatGerek();
        QVERIFY(QFile::exists(kelam::Kaynaklar::herkulKoku() + QStringLiteral("/corpus/books.json")));
    }

    void qml_modulu_yuklenir()
    {
        uyariSayisi = 0;
        oncekiYakalayici = qInstallMessageHandler(sayac);
        {
            QQmlApplicationEngine motor;
            motor.loadFromModule("KelamOkur", "Main");
            QCOMPARE(motor.rootObjects().size(), 1);
            // Görünen ad "Okur" (paket ve ikili adı kelam-okur kalır).
            QCOMPARE(motor.rootObjects().first()->property("title").toString(), QStringLiteral("Okur"));
        }
        qInstallMessageHandler(oncekiYakalayici);
        QCOMPARE(uyariSayisi, 0);
    }
};

int main(int argc, char** argv)
{
    QGuiApplication uygulama(argc, argv);
    TstIskelet sinama;
    return QTest::qExec(&sinama, argc, argv);
}

#include "tst_iskelet.moc"
