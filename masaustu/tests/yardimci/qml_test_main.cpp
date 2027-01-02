#include "cekirdek/dizgi/YaziTipleri.h"

#include <QFile>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQuickTest>

// QUICK_TEST_SOURCE_DIR kelam_qml_test() ile verilir. Uygulamadaki gibi: Basic stil, yerel metin çizimi,
// uygulama yazı tipleri; ayarlar dosyası (KELAM_AYAR_DOSYASI) her koşuda sıfırdan başlar.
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
    }
    void qmlEngineAvailable(QQmlEngine* motor) { motor->rootContext()->setContextProperty(QStringLiteral("AyarDosyasi"), this); }

public:
    // Disk dolu gibi: döner, dosya şimdi istenen durumda mı (root salt okunura da yazar).
    Q_INVOKABLE bool yazilabilir(bool evet)
    {
        QFile f(qEnvironmentVariable("KELAM_AYAR_DOSYASI"));
        f.setPermissions(evet ? QFile::ReadOwner | QFile::WriteOwner : QFile::Permissions(QFile::ReadOwner));
        return f.exists() && f.open(QIODevice::ReadWrite) == evet;
    }
};

QUICK_TEST_MAIN_WITH_SETUP(kelamqml, Kurulum)
#include "qml_test_main.moc"
