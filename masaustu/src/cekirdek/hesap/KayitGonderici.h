#pragma once

// Okuma sürelerini ve hata özetlerini Takip bildiriminin ardından gönderir (kayıt tasarımı §4, §6; telefonun KayitGonderici.kt'si).
// Kendi iş parçacığında: yavaş sunucu bildirimi, eşitlemeyi ve yerel yazımları bekletmez. Hiçbir hatası dışarı çıkmaz; gidemeyen
// kayıt cihazda bekler ve sonraki işte yeniden denenir.
//
// Her isteğin hemen öncesinde izne yeniden bakılır. Anahtar kapatılınca (ya da elle istenince) hesabın BÜTÜN cihazlarından gitmiş
// kayıtlar silinir; bu bilgisayar hiç göndermemiş olsa da. Bekleyen ve biten silme izinle aynı dosyadadır (KayitAnahtari): program
// arada kapansa da bekleyen unutulmaz, biten yinelenmez. Kapatma gönderim sürerken olduysa sunucuya giden son istek silmedir.
// Sunucunun "yetenek" listesinde olmayan kayıt için hiç istek yapılmaz (eski sunucu).

#include "cekirdek/ArkaYazici.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/okuma/SureDeposu.h"

#include <QByteArray>
#include <QJsonArray>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {

// Bir gönderim işi; bağlantı, iş verildiği andakidir.
struct KayitIsi {
    QUrl sunucu;
    QString token, hesap;
    QByteArray yonetici;      // süre kutularının mühürlendiği açık nokta
    QStringList yetenek;      // sunucunun son yanıtında aldığını söyledikleri
    bool okunuyor = false;    // kitap açık ve bu onun kapanışı değil: süreler en çok 15 dakikada bir gider
    bool yalnizSil = false;   // eşitleme kapalı: gönderilmez, yalnız bekleyen silme yapılır
};

// Sunucunun kayıt uçları. Her çağrı SunucuHatasi/AgHatasi fırlatabilir.
class KayitSunucusu {
public:
    virtual ~KayitSunucusu() = default;
    virtual void sureler(const QJsonArray& gunler) = 0;     // POST v1/sureler
    virtual void hatalar(const QJsonArray& hatalar) = 0;    // POST v1/hatalar
    virtual void sil(KayitTuru tur) = 0;                    // DELETE v1/sureler?hepsi=1 | v1/hatalar?hepsi=1
};

class HttpKayitSunucusu : public KayitSunucusu {
public:
    static constexpr int ZAMAN_ASIMI_MS = 30000;
    HttpKayitSunucusu(QUrl sunucu, QString token, AgIptali iptal = {});
    void sureler(const QJsonArray& gunler) override;
    void hatalar(const QJsonArray& hatalar) override;
    void sil(KayitTuru tur) override;

private:
    JsonIstemcisi istemci_;
    const QString token_;
};

class KayitGonderici {
public:
    static constexpr qint64 OKURKEN_ARALIK_MS = 15 * 60'000;
    static constexpr int ISTEKTE_GUN = 10;

    struct Baglantilar {
        std::shared_ptr<KayitIzinleri> izinler;
        std::function<std::shared_ptr<SureDeposu>()> sureler;   // yalnız anahtarı açık hesap için çağrılır
        std::function<HataGunlugu*()> hatalar;                  // günlük açık değilse null
        std::function<qint64()> tekduze;                        // boşsa sistemin
        std::function<std::unique_ptr<KayitSunucusu>(const KayitIsi&, AgIptali)> sunucu;   // boşsa HttpKayitSunucusu
    };

    explicit KayitGonderici(Baglantilar baglantilar);
    ~KayitGonderici();
    KayitGonderici(const KayitGonderici&) = delete;
    KayitGonderici& operator=(const KayitGonderici&) = delete;

    // Sıraya koyar; beklemez, her iş parçacığından çağrılır.
    void gonder(const KayitIsi& is);
    // Son işin ardından silinmeyi bekleyen kopya kaldı mı (sunucuya ulaşılamadı).
    bool silmeBekliyor() const { return silmeBekliyor_.load(); }

    // Program kapanıyor: süren ve sıradaki istekler en çok ms sonra kesilir.
    void kapanisBasladi(int ms);
    // Sıradakiler bitene (ya da kapanış süresi dolana) dek bekler; sonrakiler alınmaz.
    void durdur();

private:
    // Yalnız kendi iş parçacığında:
    void isle(const KayitIsi& is);
    void sureler(const KayitIsi& is, KayitSunucusu& s);
    void hatalar(const KayitIsi& is, KayitSunucusu& s);
    void bekleyeniSil(KayitTuru tur, const QString& hesap, KayitSunucusu& s);
    bool gonderilebilir(KayitTuru tur, const QString& hesap) const;
    void sessiz(const std::function<void()>& is);

    const Baglantilar b_;
    std::atomic<bool> silmeBekliyor_ = false;
    std::atomic<bool> durdu_ = false;
    std::atomic<qint64> kapanisSiniri_ = 0;   // tekdüze ms; 0: kapanmıyor

    std::optional<qint64> sonSureGonderimi_;

    ArkaYazici arka_;   // en son: önce işler biter
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::KayitIsi)
