// Okur Sunum: bir sohbette herkesin göreceği bilgisayarda çalışan salt okunur okuyucu (SunumOrtami.h).

#include "arayuz/TekSurec.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/Surum.h"
#include "sunum/SunumOrtami.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include <cstdio>

int main(int argc, char* argv[])
{
    kelam::sunum::ortamiHazirla();   // her şeyden önce: Okur'un klasörüne hiçbir yol çıkmaz
    for (int i = 1; i < argc; ++i) {
        if (QByteArrayView(argv[i]) == "--surum") {
            std::printf("Okur Sunum %s\n", qPrintable(kelam::surum()));
            return 0;
        }
        if (QByteArrayView(argv[i]) == "--kaynak-denetimi") {   // paket denetimi (Okur'unkiyle aynı çıkış kodları)
            QCoreApplication uygulama(argc, argv);
            const QString kok = kelam::Kaynaklar::herkulKoku();
            const bool var = QFileInfo::exists(kok + QStringLiteral("/corpus/books.json"));
            std::fprintf(var ? stdout : stderr, "%s%s\n", var ? "" : "Külliyat bulunamadı: ",
                         qPrintable(QDir::toNativeSeparators(kok)));
            return var ? 0 : 2;
        }
    }

    QGuiApplication uygulama(argc, argv);
    kelam::TekSurec tekSurec;
    if (!tekSurec.ilkMi(kelam::sunum::UYGULAMA))
        return 0;
    kelam::sunum::kur(uygulama);

    QQmlApplicationEngine motor;
    QObject::connect(&motor, &QQmlApplicationEngine::objectCreationFailed, &uygulama,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    motor.loadFromModule("OkurSunum", "SunumMain");
    // İkinci kez başlatılmak istendi: bu pencere öne gelir (Okur'un main.cpp'siyle aynı).
    QObject::connect(&tekSurec, &kelam::TekSurec::oneGelIstendi, &uygulama, [&motor](const QString& belirtec) {
        if (!belirtec.isEmpty())
            qputenv("XDG_ACTIVATION_TOKEN", belirtec.toUtf8());
        for (QObject* o : motor.rootObjects()) {
            if (auto* pencere = qobject_cast<QQuickWindow*>(o)) {
                if (pencere->windowStates() & Qt::WindowMinimized)
                    pencere->showNormal();
                else
                    pencere->show();
                pencere->raise();
                pencere->requestActivate();
            }
        }
    });
    return uygulama.exec();
}
