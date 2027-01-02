#pragma once

// Sözlük sunucusunun eşzamansız HTTP istemcisi (Android sozluk/istemci/SozlukIstemci.kt aktarımı). Kurulduğu iş
// parçacığında çalışır (uygulamada "kelam-sozluk"); iç içe olay döngüsü yoktur, sonuç geri çağrıyla aynı iş
// parçacığında, her zaman çağrıdan sonra (hiçbir zaman çağrının içinde değil) gelir.
//
// Uçlar: GET /v1/saglik; POST /v1/bak (gövde {"kelime","sol","sag","genis_sol","genis_sag"},
// application/json; charset=utf-8); POST /v1/ifade (gövde {"ifade","genis_sol","genis_sag"}); GET /v1/tdv/<slug>;
// GET /v1/kubbealti/<id>; GET /v1/kok/<id>; GET /v1/oneri?q= (yol parçaları ve sorgu yüzde kodlu);
// POST /v1/tdv-sor (gövde {"soru","slug","kayitsiz"}; genel soruda "slug" yoktur).
// Eşleme: 2xx ve ayrıştırılabilir JSON nesnesi (oneri'de dizisi) → Tamam; 404 ya da 400 → Yok; öteki durumlar, ağ hatası, JSON olmayan
// gövde (vekil/captive portal HTML'i) → Ulasilamadi. Bağlanma süresi: istek gönderilemeden (QNetworkReply::requestSent)
// baglanmaMs geçerse kesilir; okuma: QNetworkRequest::setTransferTimeout(okumaMs) (veri alışverişi olmadan geçen
// süre). Ağ hatasında ilk deneme tekrarSiniriMs'den kısa sürdüyse bir kez yeniden denenir (tünel yeniden kurulurken
// düşen istek); HTTP durum kodu taşıyan cevap yeniden denenmez.

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace kelam {

struct SozlukSureleri {
    int baglanmaMs = 5000, okumaMs = 20000, tekrarSiniriMs = 10000;
};

// Bir isteğin olağandan ayrılan yanları.
struct SozlukIstekEki {
    QByteArray sorgu = {};   // kodlanmış sorgu dizesi ("q=…")
    bool dizi = false;   // cevabın kökü JSON dizisi (ötekilerde nesne)
    bool tekDeneme = false;   // ağ hatasında yeniden denenmez
};

class SozlukIstemci : public QObject {
    Q_OBJECT

public:
    // Sunucudaki EN_UZUN_KELIME ile aynı (kod noktası): boş ya da daha uzun kelime için istek gönderilmez (Yok).
    static constexpr int EN_UZUN_KELIME = 64;
    // KELAM_SOZLUK_SUNUCU ortam değişkeni (boş değilse), yoksa içe aktarılmış bağlantı dosyası (baglantiDosyasi), o da
    // yoksa boş QUrl (istek gönderilmez: Ulasilamadi).
    static QUrl varsayilanAdres();

    // adres her çağrıda okunur (geçersizse ya da http/https değilse istek gönderilmez: Ulasilamadi).
    explicit SozlukIstemci(std::function<QUrl()> adres, SozlukSureleri sureler = {}, QObject* ebeveyn = nullptr);
    ~SozlukIstemci() override;

    using Geri = std::function<void(CevapTuru, QByteArray)>;
    // Sunucu ayakta ve yol açık mı: GET /v1/saglik 2xx ve JSON nesnesi.
    void saglik(std::function<void(bool)> geri);
    void bak(const BakIstegi& istek, Geri geri);
    // Söz öbeğinin (istek.kelime) kendi maddesi ve cümledeki anlamı. 2–6 kelime dışı ya da 64 kod noktasından uzun öbek
    // gönderilmez (Yok); eski sunucunun 404'ü de Yok'tur.
    void ifade(const BakIstegi& istek, Geri geri);
    void tdvMadde(const QString& slug, Geri geri);
    void kubbealtiMadde(const QString& id, Geri geri);
    void oneri(const QString& q, Geri geri);   // bu harflerle başlayan maddeler (JSON dizisi)
    void kok(const QString& id, Geri geri);   // Kubbealtı maddesinin kökleri; eski sunucunun 404'ü Yok'tur

    // `slug` maddesini okurken sorulan soru; boşsa genel soru (bütün ansiklopedi). Yinelenmez: aynı soru günlük haktan iki kez düşmesin. kayitsiz: sunucu cevabın yerini de
    // saklamaz (kayıtsız kipte hep öyle).
    void tdvSor(const QString& soru, const QString& slug, Geri geri, bool kayitsiz = false);
    // Her sağlık cevabında (yalnız Tamam) sunucunun soruyu ve genel soruyu cevaplayıp cevaplamadığı bildirilir.
    void tdvSorIzle(std::function<void(bool var, bool genel)> bildir) { tdvSorBildir_ = std::move(bildir); }

    // Kayıtsız kip (Okur Sunum): bak ve ifade gövdesine "kayitsiz": true girer ve sağlık dışındaki her istek önce
    // sunucunun /v1/saglik cevabında "kayitsiz": true görülmesini bekler (bekleyenler tek sağlık isteğini paylaşır).
    // Görülmezse istek hiç gönderilmez (Ulasilamadi). Kabul o adres içindir ve sunucuya ulaşılamayınca düşer: sunucu eski
    // sürüme dönmüş olabilir. bildir durum her değişince çağrılır. Kip kapalıyken (öntanım) istekler değişmez.
    enum class KayitsizDestek { Bilinmiyor, Var, Yok };
    void kayitsizAc(std::function<void(KayitsizDestek)> bildir = {});
    KayitsizDestek kayitsizDestek() const { return destek_; }

    // Süren bütün istekleri keser; geri çağrıları çağrılmaz. Sonraki çağrılar Ulasilamadi döner (kapanış).
    void hepsiniKes();
    SozlukSureleri sureler() const { return sureler_; }

private:
    struct Cagri;
    void cagir(const QStringList& yol, const QByteArray& postGovdesi, Geri geri, const SozlukIstekEki& ek = {});
    void adreseCagir(const QUrl& adres, const QStringList& yol, const QByteArray& postGovdesi, Geri geri,
                     const SozlukIstekEki& ek = {});
    void destekSor(const QUrl& adres);
    void saglikCevabi(const QUrl& adres, CevapTuru tur, const QByteArray& govde);
    QJsonObject govdeyeIsaret(QJsonObject govde) const;
    void gonder(const std::shared_ptr<Cagri>& c);
    void sonradan(std::function<void()> f);
    void destekYap(KayitsizDestek destek, const QUrl& adres);

    std::function<QUrl()> adres_;
    SozlukSureleri sureler_;
    QNetworkAccessManager* erisim_ = nullptr;   // ilk istekte, bu iş parçacığında kurulur
    QSet<QNetworkReply*> suren_;
    bool kesildi_ = false;
    std::function<void(bool, bool)> tdvSorBildir_;
    // Kayıtsız kip
    bool kayitsiz_ = false;
    std::function<void(KayitsizDestek)> destekBildir_;
    KayitsizDestek destek_ = KayitsizDestek::Bilinmiyor;
    QUrl destekAdresi_;                              // destek_ bu sunucu için
    struct Bekleyen {
        QUrl adres;
        std::function<void(bool)> sonra;             // true: adres kayıtsız isteği kabul ediyor
    };
    QList<Bekleyen> destekBekleyen_;                 // sağlık cevabını bekleyen istekler (adres başına tek sağlık isteği)
};

} // namespace kelam
