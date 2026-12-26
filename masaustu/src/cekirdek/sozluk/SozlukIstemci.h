#pragma once

// Sözlük sunucusunun eşzamansız HTTP istemcisi (Android sozluk/istemci/SozlukIstemci.kt aktarımı). Kurulduğu iş
// parçacığında çalışır (uygulamada "kelam-sozluk"); iç içe olay döngüsü yoktur, sonuç geri çağrıyla aynı iş
// parçacığında, her zaman çağrıdan sonra (hiçbir zaman çağrının içinde değil) gelir.
//
// Uçlar: GET /v1/saglik; POST /v1/bak (gövde {"kelime","sol","sag","genis_sol","genis_sag"},
// application/json; charset=utf-8); POST /v1/ifade (gövde {"ifade","genis_sol","genis_sag"}); GET /v1/tdv/<slug>;
// GET /v1/kubbealti/<id> (yol parçaları yüzde kodlu).
// Eşleme: 2xx ve ayrıştırılabilir JSON nesnesi → Tamam; 404 ya da 400 → Yok; öteki durumlar, ağ hatası, JSON olmayan
// gövde (vekil/captive portal HTML'i) → Ulasilamadi. Bağlanma süresi: istek gönderilemeden (QNetworkReply::requestSent)
// baglanmaMs geçerse kesilir; okuma: QNetworkRequest::setTransferTimeout(okumaMs) (veri alışverişi olmadan geçen
// süre). Ağ hatasında ilk deneme tekrarSiniriMs'den kısa sürdüyse bir kez yeniden denenir (tünel yeniden kurulurken
// düşen istek); HTTP durum kodu taşıyan cevap yeniden denenmez.

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QByteArray>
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

    // Süren bütün istekleri keser; geri çağrıları çağrılmaz. Sonraki çağrılar Ulasilamadi döner (kapanış).
    void hepsiniKes();
    SozlukSureleri sureler() const { return sureler_; }

private:
    struct Cagri;
    void cagir(const QStringList& yol, const QByteArray& postGovdesi, Geri geri);
    void gonder(const std::shared_ptr<Cagri>& c);
    void sonradan(std::function<void()> f);

    std::function<QUrl()> adres_;
    SozlukSureleri sureler_;
    QNetworkAccessManager* erisim_ = nullptr;   // ilk istekte, bu iş parçacığında kurulur
    QSet<QNetworkReply*> suren_;
    bool kesildi_ = false;
};

} // namespace kelam
