#pragma once

// Defter'deki kitap metni (Anytype Aşama 1 Task 8, tasarım §5.2): bir bölümün [bas, son) aralığı, okuma sayfasının
// diliyle zengin metin (Qt rich text; TextEdit gösterir). Yazı tipleri, renkler ve kurallar Dizgici.cpp'nin başındaki
// tablodan: Arapça Herkul Mushaf ve `vurgulu`, satır içi eğik `vurgulu`, başlık kalın, imza sağda, dipnot soluk ve küçük.
// Dar sütunda iki yana yaslanmaz, hecelenmez: bütün bloklar (Arapça ve imza dışında) sola yaslıdır.
//
// Harfler: etiketler çıkarılınca Bolum::metin'in aralığıyla aynıdır (boşluklar dışında; dipnot işaretinin ayraçları da
// durur, görünmez). Tıklanan yerin bölüm ofseti bu yüzden harf sayısından bulunur (metinYeri).
//   <a href="kelime:<katliAnahtar>">  Herkul anlamı olan kelime → Lügat
//   <a href="dipnot:<ofset>">         dipnot işareti, üst simge; ofset: işaretin bölümdeki başı
// Hapın zemini ve anlamın kesik çizgisi MetinSusleri'nin işidir (rich text'te yuvarlak zemin yok).

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QColor>
#include <QList>
#include <QString>

#include <utility>

namespace kelam {

class BolumHtml {
public:
    struct Ayar {
        Bicim bicim = Bicim::Risale;
        int punto = 16;
        double satir = 1.6;      // satır yüksekliği / punto
        QString govdeAilesi, arayuzAilesi;
        QColor zemin, murekkep, govde, vurgu, vurgulu;
        bool koyu = false;       // vurgu renkleri bu kipe göre çözülür
        bool operator==(const Ayar&) const = default;
    };
    // Ayarlar'ın kitap yazısı ve Tema'nın okuma teması; Defter'in puntosu okumanınkinden küçüktür (GUI iş parçacığı).
    static Ayar gecerliAyar(Bicim bicim);

    // vurgular yeniden eskiye (KitapSayfasiPlani::vurgularYenidenEskiye): üst üste binenlerde en yeni üstte. Zemin sayfadaki
    // dolgunun rengi (cizim::vurguDolgusu), kâğıtla karışık.
    static QString uret(const Bolum& bolum, int bas, int son, const QList<anytype::VurguAraligi>& vurgular);
    static QString uret(const Bolum& bolum, int bas, int son, const QList<anytype::VurguAraligi>& vurgular, const Ayar& ayar);

    // [bas, son)'u blok sınırlarında en çok `enCokBlok` blokluk ardışık parçalara böler (liste tembel kurulsun).
    static QList<std::pair<int, int>> parcalar(const Bolum& bolum, int bas, int son, int enCokBlok = 14);
    // [bas, son) içinde, boşluk olmayan `harf`inci (0'dan) karakterin bölüm ofseti; yoksa son.
    static int metinYeri(const Bolum& bolum, int bas, int son, int harf);
};

} // namespace kelam
