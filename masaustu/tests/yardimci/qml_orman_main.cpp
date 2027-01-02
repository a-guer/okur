#include "arayuz/orman/OrmanOgesi.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "yardimci/OrmanFiksturu.h"

#include <QElapsedTimer>
#include <QFile>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QWheelEvent>
#include <QtQuickTest>

#include <memory>
#include <utility>

// Orman görünümü sınaması (masaüstü Orman Task 9): qml_test_main.cpp'nin kurulumu, ayrıca QML bağlamında
// `ormanSahnesi`: ada-doluyor fikstürünün ada sahnesi (OrmanSahnesiKutusu; OrmanGorunumu.sahne'ye verilir) ve
// `olayUretici`: TestCase'in üretemediği olaylar (dokunmatik yüzey tekerleği pixelDelta'lı, yerel jestler).
class OlayUretici : public QObject {
    Q_OBJECT
public:
    // Tekerlek olayı: [x], [y] öğe koordinatı; [pikselX/Y] pixelDelta (0: fare tekerleği), [aciX/Y] angleDelta.
    // [zaman]: olayın zaman damgası (ms); verilmezse gerçek geçen süre (platform olayları gibi).
    Q_INVOKABLE void tekerlek(QQuickItem* oge, qreal x, qreal y, int pikselX, int pikselY, int aciX, int aciY,
                              int degistirici = 0, double zaman = -1)
    {
        static QElapsedTimer saat;
        if (!saat.isValid())
            saat.start();
        const QPointF sahne = oge->mapToScene(QPointF(x, y));
        QWheelEvent olay(sahne, oge->window()->mapToGlobal(sahne), QPoint(pikselX, pikselY), QPoint(aciX, aciY),
                         Qt::NoButton, Qt::KeyboardModifiers(degistirici),
                         pikselX || pikselY ? Qt::ScrollUpdate : Qt::NoScrollPhase, false);
        olay.setTimestamp(zaman >= 0 ? quint64(zaman) : quint64(1000 + saat.elapsed()));
        QCoreApplication::sendEvent(oge->window(), &olay);
    }

    // Dokunmatik yüzeyin yerel jesti (macOS sıkıştırma/döndürme): başla, [tur] ([deger]: Zoom'da ölçek farkı,
    // Rotate'te derece), bitir. [x], [y] öğe koordinatı.
    Q_INVOKABLE void jest(QQuickItem* oge, int tur, qreal deger, qreal x, qreal y)
    {
        static const QPointingDevice* yuzey = QTest::createTouchDevice(QInputDevice::DeviceType::TouchPad);
        const QPointF sahne = oge->mapToScene(QPointF(x, y));
        const QPointF genel = oge->window()->mapToGlobal(sahne);
        for (const auto& [t, d] : {std::pair{Qt::BeginNativeGesture, 0.0}, {Qt::NativeGestureType(tur), deger},
                                  {Qt::EndNativeGesture, 0.0}}) {
            QNativeGestureEvent olay(t, yuzey, 2, sahne, sahne, genel, d, QPointF());
            QCoreApplication::sendEvent(oge->window(), &olay);
        }
    }
};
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

    void qmlEngineAvailable(QQmlEngine* motor)
    {
        using namespace kelam::orman;
        const QJsonObject ada =
            fiksturOku(QStringLiteral("sahne-ada-doluyor.json.qz")).object()[QStringLiteral("island")].toObject();
        const auto sahne = std::make_shared<const OrmanSahnesi>(sahneOku(ada));
        motor->rootContext()->setContextProperty(QStringLiteral("ormanSahnesi"),
                                                 QVariant::fromValue(kelam::OrmanSahnesiKutusu{sahne}));
        motor->rootContext()->setContextProperty(QStringLiteral("olayUretici"), &uretici_);
    }

private:
    OlayUretici uretici_;
};

QUICK_TEST_MAIN_WITH_SETUP(kelamqml, Kurulum)
#include "qml_orman_main.moc"
