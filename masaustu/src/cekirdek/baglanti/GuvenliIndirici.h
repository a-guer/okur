#pragma once

// "Bağlantıdan ekle" (MD8) güvenli indirici: tasarım eki §5, Karar B10, Ruling B2/B7.
//
// Her sıçramada (sayfa ve resim istekleri, yönlendirmeleri dahil) sıra şudur: adresHatasi (yalnız https:443) → IP
// yazılı değilse çözücü (sıçrama başına bir kez) → dönen BÜTÜN adresler izin'den geçmeli (biri yasaksa YerelAdres) →
// ilk adres → baglan({ip, 443}) (yalnız denetimden sonra) → istek https://<hedef.ip>:<hedef.kapi>/yol?sorgu adresine,
// Host özgün ad, sertifika özgün ada göre (setPeerVerifyName). Böylece denetimle bağlantı arasında ikinci bir çözüm
// yoktur. HTTP/2, vekil, çerez, önbellek, kimlik bilgisi yoktur; sertifika hatası hiçbir koşulda yok sayılmaz.
// Gövde okunurken açılmış (gzip/deflate/br sonrası) bayt sayılır; sınır aşılınca indirme kesilir (CokBuyuk).
//
// Çağrılar eşzamanlıdır ve GUI dışındaki bir iş parçacığından yapılır (JsonIstemcisi düzeni): QNetworkAccessManager
// indiricinin kendi ağ iş parçacığında yaşar, çağıran yalnız bekler ve 25 ms'lik dilimlerle iptal'i yoklar. Çözücü
// ve kanca çağıranın iş parçacığında çalışır. Günlüğe adres, yol ya da ad yazılmaz.

#include "cekirdek/baglanti/AdresDenetimi.h"

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QSslCertificate>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

namespace kelam::baglanti {

// Ad çözüm havuzunun iş parçacığı sayısı (süreç genelinde tek havuz; dolarsa yeni çözümler kuyrukta bekler).
inline constexpr int COZUM_HAVUZU_AZAMI = 4;

struct Hedef {
    QHostAddress ip;
    quint16 kapi = 443;
    bool operator==(const Hedef&) const = default;
};
// Denetlenmiş {ip, 443} → bağlanılacak uç (Ruling B2). Üretimde kimlik işlevi; sınama sahte sunucuya yönlendirir.
using Baglan = std::function<Hedef(const Hedef& denetlenen)>;
Hedef varsayilanBaglan(const Hedef& denetlenen);

// Ad → adresler (boş: çözülemedi). Üretimde QHostInfo::fromName. İndiricinin en çok 4 iş parçacıklı çözüm havuzunda
// çalışır; çağıran iptal ve süreyle önce dönebilir, geç sonuç atılır. Bu yüzden yakaladıkları indiriciden uzun yaşamalı.
using Cozucu = std::function<QList<QHostAddress>(const QString& ad)>;
QList<QHostAddress> varsayilanCozucu(const QString& ad);

// true dönerse süren indirme hemen kesilir → IndirmeHatasi(Iptal).
using Iptal = std::function<bool()>;

struct IndirilenSayfa {
    QByteArray govde;
    QUrl sonAdres;   // yönlendirmelerden sonraki adres (özgün adla)
    QString kodlama; // Content-Type charset'i ([A-Za-z0-9._-]{1,40} ise), yoksa boş
};

struct ResimSonucu {
    QUrl adres;                // çağıranın verdiği adres
    QByteArray bayt;           // başarıda resim baytları
    QString tur;               // resimTuru (başarıda dolu)
    std::optional<Hata> hata;  // alınamadıysa neden
};

// Görev 6'nın sahtesi için soyut arayüz.
class SayfaIndirici {
public:
    virtual ~SayfaIndirici();
    // Başarı ya da IndirmeHatasi.
    virtual IndirilenSayfa sayfaIndir(const QUrl& adres, const Iptal& iptal) = 0;
    // En çok RESIM_SAYI_AZAMI adres istenir; dönen liste o kadar öğelidir (fazlası istenmez, listede yoktur). Her
    // resim kendi sonucunu taşır; yalnız iptal IndirmeHatasi(Iptal) fırlatır. ilerleme(bitti, toplam) her resim
    // bitince çağıranın iş parçacığında çağrılır.
    virtual QList<ResimSonucu> resimleriIndir(const QList<QUrl>& adresler, const QUrl& sayfa,
                                              const std::function<void(int, int)>& ilerleme,
                                              const Iptal& iptal) = 0;
};

class GuvenliIndirici : public SayfaIndirici {
public:
    struct Ayarlar {
        Cozucu cozucu = varsayilanCozucu;
        std::function<bool(const QHostAddress&)> izin = ipIzinli;
        Baglan baglan = varsayilanBaglan;
        QList<QSslCertificate> ekKokler;   // yalnız sınamada (sahte TLS kökü)
        int baglantiMs = BAGLANTI_SURESI_MS, sayfaMs = SAYFA_SURESI_MS, resimMs = RESIM_SURESI_MS,
            indirmeMs = INDIRME_SURESI_MS;
        // Ağdan okunan bütün resim gövdesi baytları (başarısız/geçersiz dahil, B24); dolunca kalanlar istek atılmadan
        // CokBuyuk. Sınama küçültebilir.
        qint64 resimToplamAzami = RESIM_TOPLAM_AZAMI;
        QString surum;   // User-Agent'taki Okur/<sürüm>; boşsa uygulama sürümü
    };

    explicit GuvenliIndirici(Ayarlar ayarlar);
    ~GuvenliIndirici() override;
    GuvenliIndirici(const GuvenliIndirici&) = delete;
    GuvenliIndirici& operator=(const GuvenliIndirici&) = delete;

    IndirilenSayfa sayfaIndir(const QUrl& adres, const Iptal& iptal) override;
    QList<ResimSonucu> resimleriIndir(const QList<QUrl>& adresler, const QUrl& sayfa,
                                      const std::function<void(int bitti, int toplam)>& ilerleme,
                                      const Iptal& iptal) override;

    // Yalnız tanı/sınama: son sayfa yanıtının okunan gövde baytı (sınır aşımında kesilene dek okunan).
    qint64 sonOkunan() const;

private:
    struct Ic;
    std::unique_ptr<Ic> ic_;
};

} // namespace kelam::baglanti
