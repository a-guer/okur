#include <QGuiApplication>
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>

#include "arayuz/Ayarlar.h"
#include "arayuz/EkranAl.h"
#include "arayuz/EsitlemeZamanlayici.h"
#include "arayuz/AnytypeVekili.h"
#include "arayuz/BaglantiVekili.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/KayitPaylasimi.h"
#include "arayuz/KitapVekili.h"
#include "arayuz/OrmanRaporcu.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/SureIzleyici.h"
#include "arayuz/TekSurec.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/hesap/KayitGonderici.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/Surum.h"
#include "cekirdek/anytype/MotorBulucu.h"
#include "cekirdek/baglanti/GuvenliIndirici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/hesap/SirDeposu.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <cstdio>
#include <optional>
#include <utility>

namespace {

// Ekransız komut satırı seçenekleri (pencere açmaz, QGuiApplication kurmaz). Döndürülen değer çıkış kodudur;
// seçenek yoksa boş.
std::optional<int> komutSatiri(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arguman = QString::fromLocal8Bit(argv[i]);
        if (arguman == QLatin1String("--surum")) {
            std::printf("Okur %s\n", qPrintable(kelam::surum()));
            return 0;
        }
        if (arguman == QLatin1String("--kaynak-denetimi")) {
            // Kurulu düzenin denetimi: külliyat bulunursa yolu basar (0), yoksa stderr'e yazar (2; özel varlık paketi
            // olmayan derleme de böyledir). Son satır Anytype motorunun anytype::motorYolu() ile bulunan yeri
            // ("anytype motoru: <yol>"; yoksa "yok"): külliyat yokken de basılır, çıkış kodunu etkilemez.
            QCoreApplication uygulama(argc, argv);
            const QString kok = kelam::Kaynaklar::herkulKoku();
            const bool kulliyat = QFileInfo::exists(kok + QStringLiteral("/corpus/books.json"));
            if (kulliyat)
                std::printf("%s\n", qPrintable(QDir::toNativeSeparators(kok)));
            else
                std::fprintf(stderr, "Külliyat bulunamadı: %s\n", qPrintable(QDir::toNativeSeparators(kok)));
            const QString motor = kelam::anytype::motorYolu();
            std::printf("anytype motoru: %s\n",
                        motor.isEmpty() ? "yok" : qPrintable(QDir::toNativeSeparators(motor)));
            return kulliyat ? 0 : 2;
        }
    }
    return std::nullopt;
}

} // namespace

int main(int argc, char* argv[])
{
    if (const std::optional<int> kod = komutSatiri(argc, argv))
        return *kod;

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);

    // Ekran görüntüsü kipi (Task 13): ortam (geçici ayar/veri dizini, kapalı sunucu) QGuiApplication'dan ve
    // Ayarlar/VeriVekili tekillerinden önce kurulur.
    std::optional<kelam::EkranAl::Secenekler> ekranAl;
    QString ekranVeriDizini;
    {
        QStringList argumanlar;
        for (int i = 1; i < argc; ++i)
            argumanlar << QString::fromLocal8Bit(argv[i]);
        QString hata;
        ekranAl = kelam::EkranAl::ayristir(argumanlar, &hata);
        if (!hata.isEmpty()) {
            std::fputs(qPrintable(hata + u'\n'), stderr);
            return 2;
        }
        if (ekranAl)
            ekranVeriDizini = kelam::EkranAl::ortamKur(ekranAl->ekranlar);
    }

    QGuiApplication uygulama(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("kelam-okur"));
    kelam::JsonIstemcisi::guiIsParcacigiDenetimi(true);   // hata ayıklama derlemesinde GUI iş parçacığından ağ çağrısını yakalar
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Okur"));
    QGuiApplication::setApplicationVersion(kelam::surum());
    // Wayland'de pencere kelam-okur.desktop ile eşleşir (görev çubuğu simgesi ve adı).
    QGuiApplication::setDesktopFileName(QStringLiteral("kelam-okur"));

    if (!kelam::YaziTipleri::yukle())
        qWarning("Uygulama yazı tipleri yüklenemedi; sistem yazı tipleri kullanılacak.");
    // Uygulama yazısı: yalnız aile ve boyut (değişken eksen yok; ağırlığı QML'de Yazi verir).
    QFont yazi(kelam::YaziTipleri::arayuzAilesi());
    yazi.setPixelSize(16);
    QGuiApplication::setFont(yazi);

    if (ekranAl) {
        QString hata;
        if (!kelam::EkranAl::fiksturKur(ekranVeriDizini, &hata)) {
            std::fputs(qPrintable(QStringLiteral("Fikstür kurulamadı: %1\n").arg(hata)), stderr);
            return 4;
        }
        // Yanıp sönen imleç görüntüyü zamana bağlardı: sürekli görünür.
        QGuiApplication::styleHints()->setCursorFlashTime(0);
        // Sırlar yalnız geçici dizindeki dosyada (anahtar zincirine dokunulmaz); eşitleme zamanlayıcısı yok.
        kelam::VeriVekili* vekil = kelam::VeriVekili::ornek();
        kelam::SozlukVekili::ornek();   // veri iş parçacığının sözlük özetini baştan dinlesin
        kelam::IsaretVekili::ornek();   // işaret özetini de
        vekil->sirDeposuFabrikasiAyarla([](const QString& veriDizini) -> std::unique_ptr<kelam::SirDeposu> {
            return std::make_unique<kelam::DosyaSirDeposu>(QDir(veriDizini).filePath(QStringLiteral("sirlar.json")));
        });
        vekil->baslat(ekranVeriDizini);
        // Sözlük iş parçacığı (önbellek geçici veri dizininde; sunucu kapalı yerel kapı, ortamKur).
        kelam::SozlukVekili::ornek()->baslat(ekranVeriDizini);
        // Bağlantıdan ekle paneli ağsız fikstürle (QML tekili motor kurulunca alınır).
        kelam::EkranAl::baglantiVekiliKur(&uygulama);
        QQmlApplicationEngine motor;
        motor.loadFromModule("KelamOkur", "Main");
        if (motor.rootObjects().isEmpty())
            return 4;
        kelam::EkranAl al(motor, *ekranAl);
        al.baslat();
        return uygulama.exec();
    }

    // Aynı bilgisayarda tek Okur (tasarım §5.5): ikinci süreç ilkine "öne gel" iletip çıkar (kilit <veriDizini>/okur.kilit).
    // Ekran görüntüsü kipi yukarıda döndü (kendi geçici dizini var); KELAM_OTURUM_KAPI=0 denetimi kapatır (yalnız sınama).
    kelam::TekSurec tekSurec;
    if (qEnvironmentVariable("KELAM_OTURUM_KAPI") != QLatin1String("0")
        && !tekSurec.ilkMi(QStringLiteral("kelam-okur")))
        return 0;
    // Hata dosyası ve çökme kaydı: her zaman açık, ağa çıkmaz (gönderme izni ayrıdır). Kilitten sonra: dosyaya tek süreç dokunur.
    kelam::HataKaydi::ac(kelam::Kaynaklar::veriDizini() + QStringLiteral("/kayit"), kelam::surum());
    QObject::connect(&uygulama, &QGuiApplication::applicationStateChanged, &uygulama, [](Qt::ApplicationState durum) {
        if (durum == Qt::ApplicationActive)
            kelam::HataKaydi::iz(kelam::Iz::OneGeldi);
        else if (durum == Qt::ApplicationInactive)
            kelam::HataKaydi::iz(kelam::Iz::ArkayaGecti);
    });
    // Sınama kancaları ortamda yanlışlıkla kalırsa (minor m4) görünsün: aynı hesapla iki yazıcı olabilir.
    if (qEnvironmentVariable("KELAM_OTURUM_KAPI") == QLatin1String("0"))
        qWarning("KELAM_OTURUM_KAPI=0: tek süreç kilidi ve Anytype oturum kapısı kapalı (yalnız sınamalar için).");
    if (qEnvironmentVariable("KELAM_ANYTYPE_KAPI") == QLatin1String("0"))
        qWarning("KELAM_ANYTYPE_KAPI=0: Anytype kurulum kapısı kapalı (yalnız sınamalar için).");

    // baslat() kendini aboutToQuit → durdur'a bağlar (kuyruk boşaltılarak durulur; çıkışta en çok 2 sn'lik son
    // eşitleme döngüsü).
    kelam::VeriVekili* vekil = kelam::VeriVekili::ornek();
    // Hatalar oturumdaki hesabındır. baslat'tan önce bağlanır: hesap bilinmeden olanlar ilk belirlenen hesaba yazılır.
    QObject::connect(vekil, &kelam::VeriVekili::hesapDegisti, &uygulama, [vekil] {
        // Depo hiç açılamadıysa hesap bilinmez: hatalar, açılabildiği ilk oturumda belirlenecek hesabı bekler.
        if (vekil->hesapBelirlendi() && vekil->hazir())
            kelam::HataKaydi::hesapAyarla(vekil->hesapBilgisi().kullanici);
    });
    QObject::connect(vekil, &kelam::VeriVekili::kitapAcilisi, &uygulama, [] { kelam::HataKaydi::iz(kelam::Iz::OkuyucuAcildi); });
    QObject::connect(vekil, &kelam::VeriVekili::esitlemeDurumuDegisti, &uygulama, [vekil, suruyordu = false]() mutable {
        if (std::exchange(suruyordu, vekil->esitlemeDurumuHam().calisiyor) && !suruyordu)
            kelam::HataKaydi::iz(kelam::Iz::EsitlemeBitti);
    });
    // Okuma süreleri: kaydetmeyen kipte ölçülmez; kapanış raporundan önce biten süre yazılır.
    kelam::SureIzleyici* sure = kelam::SureIzleyici::ornek();
    const auto kaydetme = [sure] { sure->kaydetmeDegisti(kelam::AnytypeVekili::ornek()->kaydediyor()); };
    QObject::connect(kelam::AnytypeVekili::ornek(), &kelam::AnytypeVekili::kaydediyorDegisti, sure, kaydetme);
    kaydetme();
    QObject::connect(vekil, &kelam::VeriVekili::kapanisBasladi, sure, &kelam::SureIzleyici::bitir);
    // Sözlük okuma modeli veri iş parçacığında kurulur; GUI tekili (iyimser önbellek) VeriVekili'nin sözlük özetine
    // (kuyruklu) bağlıdır. baslat'tan önce kurulur: hazır olunca gelen ilk özeti kaçırmasın. İşaretler (IsaretVekili)
    // aynı düzende: VeriVekili'nin işaret özetine bağlı iyimser önbellek.
    kelam::SozlukVekili::ornek();
    kelam::IsaretVekili::ornek();
    // Kitap ekleme ("kelam-kitap" iş parçacığı): veri iş parçacığı hazır olunca kurulur, kapanışta (aboutToQuit) durur;
    // eklenmiş kitap yokken hiçbir şey yapmaz (ağa çıkmaz).
    kelam::KitapVekili::ornek();
    // Bağlantıdan ekle (MD8): her "Al" kendi güvenli indiricisini ve iş başına kitap sunucusunu alır (eşitleme kapalıyken
    // sunucu yok: ne sayfaya ne sunucuya gidilir). Hazır paket olağan yükleme kuyruğuna girer; açılışta 24 saatten eski
    // artıklar silinir.
    auto* baglantiVekili = new kelam::BaglantiVekili(
        [] {
            return std::unique_ptr<kelam::baglanti::SayfaIndirici>(
                std::make_unique<kelam::baglanti::GuvenliIndirici>(kelam::baglanti::GuvenliIndirici::Ayarlar{}));
        },
        kelam::KitapVekili::ornek()->baglantiSunucusu(), &uygulama);
    baglantiVekili->ekleyiciAyarla(
        [](const QString& yol, const QString& sahip) { kelam::KitapVekili::ornek()->geciciPaketiEkle(yol, sahip); });
    kelam::BaglantiVekili::ornekAyarla(baglantiVekili);
    baglantiVekili->supur();
    // Sırlar (cihaz tokenı, okuyucu özel anahtarı): işletim sisteminin anahtar zinciri; yoksa (ör. CachyOS'ta Secret
    // Service çalışmıyor) <veriDizini>/sirlar.json, izin 0600. Seçim veri iş parçacığında, ilk gerektiğinde yapılır.
    const auto sirFabrikasi = [](const QString& veriDizini) {
        return kelam::sirDeposuSec(QDir(veriDizini).filePath(QStringLiteral("sirlar.json")),
                                   std::make_unique<kelam::AnahtarZinciriDeposu>());
    };
    // İzin penceresi ya da yanıtsız zincir çıkışı bekletmesin. vekil->baslat'ın aboutToQuit bağından önce bağlanır.
    QObject::connect(&uygulama, &QCoreApplication::aboutToQuit,
                     [] { kelam::AnahtarZinciriDeposu::kapanis(kelam::VeriVekili::CIKIS_DONGUSU_MS); });
    vekil->sirDeposuFabrikasiAyarla(sirFabrikasi);
    // Okuma sürelerinin ve hata özetlerinin gönderimi: raporun ardından, kendi iş parçacığında; izin hesap başına (Ayarlar).
    const auto kayitIzinleri = kelam::Ayarlar::ornek()->kayitIzinleri();
    kelam::KayitGonderici kayitGonderici({kayitIzinleri, [sure] { return sure->depo(); },
                                          [] { return kelam::HataKaydi::gunluk(); }, {}, {}});
    vekil->kayitGonderimiAyarla(kayitIzinleri, [&kayitGonderici](const kelam::KayitIsi& is) { kayitGonderici.gonder(is); });
    QObject::connect(vekil, &kelam::VeriVekili::kapanisBasladi, &uygulama,
                     [&kayitGonderici] { kayitGonderici.kapanisBasladi(kelam::VeriVekili::CIKIS_DONGUSU_MS); });
    vekil->baslat(kelam::Kaynaklar::veriDizini());
    // baslat'ın aboutToQuit → durdur bağından sonra: kapanış raporunun verdiği iş de sıradadır.
    QObject::connect(&uygulama, &QCoreApplication::aboutToQuit, [&kayitGonderici] { kayitGonderici.durdur(); });
    // Anytype hizmeti ("kelam-anytype" iş parçacığı): ifade/API anahtarı aynı sır deposunda (anytype-*). Kayıtlı
    // ifade varsa motor açılıp hesaba girilir; baslat kendini aboutToQuit → durdur'a bağlar (en çok 12 sn,
    // GUI motor çağrısında beklemez). Ekran-al kipi yukarıdaki dalda döner ve bu satıra hiç gelmez: orada Anytype
    // iş parçacığı kurulmaz, motor açılmaz.
    kelam::AnytypeVekili::ornek()->sirDeposuFabrikasiAyarla(sirFabrikasi);
    // Anytype'ta değişen not depoya yazılınca: ekranlardaki önbellek yenilenir, Okur eşitlemesi haber alır.
    QObject::connect(kelam::AnytypeVekili::ornek(), &kelam::AnytypeVekili::notlarDegisti, vekil,
                     [vekil](const QString&, const QStringList& anahtarlar) { vekil->isaretlerDisaridanYazildi(anahtarlar); });
    // Anytype'ta değişen kelime notu `sozcuk_notu`ya yazılınca: sözlük özeti yenilenir, Okur eşitlemesi haber alır (Görev 7).
    QObject::connect(kelam::AnytypeVekili::ornek(), &kelam::AnytypeVekili::sozlukDisaridanYazildi, vekil,
                     &kelam::VeriVekili::sozlukDisaridanYazildi);
    // Okur'da (ya da Okur sunucusundan) değişen not, yer imi ve okunan bölüm Anytype'a gider.
    QObject::connect(vekil, &kelam::VeriVekili::anytypeKayitlariDegisti, kelam::AnytypeVekili::ornek(),
                     &kelam::AnytypeVekili::kayitlarDegisti);
    // Yalnız okuma değişti (oturum, ilerleme yüzdesi): Anytype'taki okuma günlüğü ve özellikler, seyrek (Aşama 3 Ek §6).
    QObject::connect(vekil, &kelam::VeriVekili::okumaKayitlariDegisti, kelam::AnytypeVekili::ornek(),
                     &kelam::AnytypeVekili::okumaDegisti);
    // Defter'de yazılan not: biçimli metin, not kaydı depoya girdikten sonra gönderilir.
    QObject::connect(vekil, &kelam::VeriVekili::defterNotuYazildi, kelam::AnytypeVekili::ornek(),
                     &kelam::AnytypeVekili::defterNotuYazildi);
    // Kelime notu yazılınca kelimenin Anytype sayfası hemen işe girer (nokta "Anytype'ta" kalmaz).
    QObject::connect(vekil, &kelam::VeriVekili::kelimeNotuDegisti, kelam::AnytypeVekili::ornek(),
                     &kelam::AnytypeVekili::kelimeNotuDegisti);
    // Her Okur hesabının Anytype'ı kendisinin: hesap değişince önceki hesabınki bırakılır.
    kelam::AnytypeVekili::ornek()->okurHesabiniIzle(vekil);
    // Yazma kapısı (A2-28 R1): Okur sunucusunun bu açılıştaki ilk çekmesi bitmeden Anytype'a yazılmaz.
    QObject::connect(vekil, &kelam::VeriVekili::sunucuCekmesiDegisti, kelam::AnytypeVekili::ornek(),
                     &kelam::AnytypeVekili::okurCekmesiAyarla);
    kelam::AnytypeVekili::ornek()->okurCekmesiAyarla(vekil->sunucuCekmesi());
    kelam::AnytypeVekili::ornek()->baslat(kelam::Kaynaklar::veriDizini());
    // Sözlük sunucusu istemcisi ve yanıt önbelleği kendi iş parçacığında ("kelam-sozluk"); baslat kendini
    // aboutToQuit → durdur'a bağlar (süren istekler kesilir, en çok 5 sn beklenir).
    kelam::SozlukVekili::ornek()->baslat(kelam::Kaynaklar::veriDizini());

    // Eşitleme zamanlaması: yalnız istek üretir; döngü veri iş parçacığında, kuyrukta birleşerek çalışır. Kimlik
    // yoksa (Bağlan ekranı) döngü ağa çıkmadan biter; kimlik baslat'ın ardından kuyrukta okunur (hesapYukle).
    kelam::EsitlemeZamanlayici zamanlayici;
    QObject::connect(&zamanlayici, &kelam::EsitlemeZamanlayici::esitle, vekil, &kelam::VeriVekili::esitle);
    QObject::connect(vekil, &kelam::VeriVekili::gidenDegisti, &zamanlayici, &kelam::EsitlemeZamanlayici::gidenDegisti);
    QObject::connect(vekil, &kelam::VeriVekili::kitapKapatildi, &zamanlayici, &kelam::EsitlemeZamanlayici::kitapKapandi);
    QObject::connect(vekil, &kelam::VeriVekili::hazirDegisti, &zamanlayici, [vekil, &zamanlayici] {
        if (vekil->hazir())
            zamanlayici.baslat();
    });
    QObject::connect(&uygulama, &QCoreApplication::aboutToQuit, &zamanlayici, &kelam::EsitlemeZamanlayici::durdur);

    // Takip'e rapor (masaüstü Orman Task 13): raporcu yalnız istek üretir; rapor ve gün kaydı veri iş parçacığında.
    // Task 14: paylaşım ayarları ve hesap onayı (Ayarlar), canlı okuma (okuyucu, VeriVekili üzerinden).
    kelam::OrmanRaporcu raporcu;
    raporcu.bagla(vekil);
    // Paylaşım ayarları ve hesap onayı: sürüm 2 bildirimi yanıtlanana kadar Takip'e hiçbir şey gitmez.
    raporcu.ayarlariIzle(kelam::Ayarlar::ornek());
    kelam::KayitPaylasimi::ornek()->bagla(sure, &raporcu, vekil, &kayitGonderici);

    QQmlApplicationEngine motor;
    QObject::connect(&motor, &QQmlApplicationEngine::objectCreationFailed, &uygulama,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    motor.loadFromModule("KelamOkur", "Main");
    // İkinci bir Okur başlatılmak istendi: bu pencere öne gelir (küçültülmüşse geri açılır).
    QObject::connect(&tekSurec, &kelam::TekSurec::oneGelIstendi, &uygulama, [&motor](const QString& belirtec) {
        // Wayland: ikinci sürecin etkinleştirme belirteci, requestActivate'in kullanacağı ortama konur (Qt ortamdan okur);
        // macOS/X11'de belirteç boştur ve yol aynı kalır.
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
    const int kod = uygulama.exec();
    kelam::HataKaydi::kapat();
    return kod;
}
