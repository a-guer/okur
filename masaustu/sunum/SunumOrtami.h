#pragma once

// Okur Sunum'un kendi ortamı. Okur'dan ayrılığı ve kayıt yasağı burada kurulur:
//  - klasör, ayar dosyası, kilit ve soket adı "okur-sunum"; anahtar zinciri servisi "Okur Sunum";
//  - VeriVekili, AnytypeVekili, KitapVekili, IsaretVekili, SureIzleyici, HataKaydi, OrmanRaporcu, KayitGonderici ve
//    EsitlemeZamanlayici BAŞLATILMAZ: okuma konumu, oturum, bakış, süre ve hata yazacak kimse yoktur;
//  - kişi verisi (SunumVerisi) yalnız okunur ve yalnız bellektedir; grupla paylaşılan kitapların geçici kopyası önbellekte
//    durur, açılışta ve kapanışta silinir;
//  - Qt'nin gölgelendirici ve boru hattı önbellekleri diske yazılmaz;
//  - sözlük kayıtsız kipte açılır (SozlukVekili::kayitsizBaslat): yanıtlar yalnız bellekte, sunucuya giden her istek
//    "kayitsiz": true.

#include <QString>

#include <memory>

class QGuiApplication;

namespace kelam {
class SirDeposu;
}

namespace kelam::sunum {

inline const QString UYGULAMA = QStringLiteral("okur-sunum");
inline const QString GORUNEN_AD = QStringLiteral("Okur Sunum");

// main'in ilk satırı: QGuiApplication'dan ve bütün tekillerden (Ayarlar, VeriVekili…) önce.
void ortamiHazirla();
// Uygulama nesnesinden sonra: ad, yazı tipleri, sözlük iş parçacığı ve kayıtlı sunum anahtarının okunması.
void kur(QGuiApplication& uygulama);
// Sunum anahtarının yeri: anahtar zinciri ("Okur Sunum"), yoksa <veriDizini>/sirlar.json (0600).
std::unique_ptr<SirDeposu> sirDeposu();

} // namespace kelam::sunum
