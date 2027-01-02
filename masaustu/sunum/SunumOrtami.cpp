#include "sunum/SunumOrtami.h"

#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/Surum.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "sunum/SunumKurulumu.h"
#include "sunum/SunumVerisi.h"

#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QQuickWindow>

namespace kelam::sunum {

void ortamiHazirla()
{
    Kaynaklar::uygulamaAdiAyarla(UYGULAMA);
    // Qt'nin iki ekran kartı önbelleği de diske yazılmaz: OpenGL gölgelendiricileri (~/.cache/qtshadercache-*) ve Qt
    // Quick'in boru hattı önbelleği (qtpipelinecache-*). Uygulama nesnesinden önce verilir.
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
}

namespace {

// Kurulum tamamken kişi verisi bağlıdır, değilken elde hiçbir şey durmaz. Adres ya da anahtar değişince yeniden bağlanır.
void kisiVerisiniBagla()
{
    SunumVerisi* veri = SunumVerisi::ornek();
    SunumKurulumu* kurulum = SunumKurulumu::ornek();
    const auto bagla = [veri, kurulum] {
        if (!kurulum->hazir())
            return veri->durdur();
        if (!kurulum->mesgul())
            kurulum->anahtariAl(veri, [veri, kurulum](const QString& anahtar) {
                if (kurulum->hazir())
                    veri->baslat(varsayilanSunucu(), anahtar);
            });
    };
    QObject::connect(kurulum, &SunumKurulumu::degisti, veri, bagla);
    QObject::connect(VeriVekili::ornek(), &VeriVekili::baglantiDegisti, veri, bagla);
}

} // namespace

void kur(QGuiApplication& uygulama)
{
    QGuiApplication::setApplicationName(UYGULAMA);
    QGuiApplication::setApplicationDisplayName(GORUNEN_AD);
    QGuiApplication::setApplicationVersion(surum());
    QGuiApplication::setDesktopFileName(UYGULAMA);
    if (!YaziTipleri::yukle())
        qWarning("Uygulama yazı tipleri yüklenemedi; sistem yazı tipleri kullanılacak.");
    QFont yazi(YaziTipleri::arayuzAilesi());
    yazi.setPixelSize(16);
    QGuiApplication::setFont(yazi);

    // Veri iş parçacığı hiç başlamaz; kapı ayrıca kapalıdır: Lügat bir gün başlatılmış bir vekille de bakış yazmasın.
    VeriVekili::ornek()->kaydetmeAyarla(false);
    SozlukVekili::ornek()->kayitsizBaslat();

    // Yanıtsız bir anahtar zinciri çıkışı bekletmesin.
    QObject::connect(&uygulama, &QCoreApplication::aboutToQuit, [] { AnahtarZinciriDeposu::kapanis(2000); });
    kisiVerisiniBagla();
    SunumKurulumu::ornek()->anahtariOku();
}

std::unique_ptr<SirDeposu> sirDeposu()
{
    return sirDeposuSec(QDir(Kaynaklar::veriDizini()).filePath(QStringLiteral("sirlar.json")),
                        std::make_unique<AnahtarZinciriDeposu>(GORUNEN_AD));
}

} // namespace kelam::sunum
