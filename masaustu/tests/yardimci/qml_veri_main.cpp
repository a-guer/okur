#include "VeriSinamasi.h"

#include "cekirdek/dizgi/YaziTipleri.h"

#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQuickTest>

class Kurulum : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
        const QString ayar = qEnvironmentVariable("KELAM_AYAR_DOSYASI");
        if (!ayar.isEmpty())
            QFile::remove(ayar);
        if (!kelam::YaziTipleri::yukle())
            qFatal("Yazı tipleri yüklenemedi");
        // ortakKulliyat() Kitaplarım kökünü ilk çağrıda okur: her şeyden önce ayarlanır (kullanıcının dizinine dokunulmaz).
        qputenv("KELAM_VERI_DIZINI", veriKoku_.path().toUtf8());
        kelam::KitapVekili::ornek();
        sinama_ = new VeriSinamasi;
        if (!sinama_->sifirla())
            qFatal("Veri iş parçacığı hazır olmadı");
        qmlRegisterSingletonInstance("KelamSinama", 1, 0, "Sinama", sinama_);
    }
    void cleanupTestCase()
    {
        if (sinama_)
            sinama_->durdur();
    }

private:
    QTemporaryDir veriKoku_;
    VeriSinamasi* sinama_ = nullptr;   // QML tekili; süreç sonuna dek yaşar
};

QUICK_TEST_MAIN_WITH_SETUP(kelamveri, Kurulum)
#include "qml_veri_main.moc"
#include "moc_VeriSinamasi.cpp"
