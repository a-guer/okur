#pragma once

// `POST /v1/register` (hesap-giriş sözleşmesi, sunucu şema 4): gövde tam olarak {code, consentAt, readerKey,
// deviceId, kind} (kullanıcı adı/parola/ad yok); yanıt {userId, token, deviceId[, username][, deviceName]}.
// Hatalar SunucuHatasi (`code_invalid` 403, `device_limit` 409, `consent_required` 400, `throttled` 429, …) ya da
// AgHatasi. Çağrı eşzamanlıdır (JsonIstemcisi: ağ "kelam-ag" iş parçacığında, çağıran bekler) ve veri iş
// parçacığında yapılır. Kod, token ve anahtar hiçbir iletide yer almaz.

#include "cekirdek/esitleme/EsitlemeSunucusu.h"

#include <QString>
#include <QUrl>

namespace kelam {

struct KayitIstegi {
    QString kod;               // temizlenmiş 8 hane
    qint64 onayZamani = 0;     // veri paylaşım onayının zamanı (ms)
    QString okuyucuAnahtari;   // 65 baytlık noktanın base64'ü
    QString kurulumKimligi;    // durum.cihaz.kurulum
    QString tur = QStringLiteral("bilgisayar");
};

struct Kimlik {
    QUrl sunucu;
    QString kullaniciKimligi, token, sunucuCihazKimligi, hesapAdi, cihazAdi;
};

class KayitIstemcisi {
public:
    static constexpr int ZAMAN_ASIMI_MS = 15000;
    explicit KayitIstemcisi(QUrl sunucu, int zamanAsimiMs = ZAMAN_ASIMI_MS, AgIptali iptal = {});

    // hesapAdi: yanıttaki username, yoksa userId (Android de hesabı userId ile gösterir: "KK-0007 · MacBook");
    // cihazAdi: deviceName (yoksa boş; gösterimde "Bu bilgisayar"). userId/token/deviceId eksikse AgHatasi.
    Kimlik kayitOl(const KayitIstegi& istek);

    // Gönderilen gövde (sınamalar ve belgeleme için; kompakt JSON).
    static QByteArray govde(const KayitIstegi& istek);

private:
    QUrl sunucu_;
    JsonIstemcisi istemci_;
};

// Eşitleme/kayıt sunucusu: KELAM_SUNUCU ortam değişkeni, yoksa içe aktarılmış bağlantı dosyası (baglantiDosyasi),
// o da yoksa boş QUrl (ağa gidilmez).
QUrl varsayilanSunucu();

// Yazılan kod boşluk ve tireler atılarak; tam 8 ASCII rakam değilse boş (Android KayitKodu.temizle, sunucu
// kayit_kodu_temizle).
QString kayitKodunuTemizle(const QString& girdi);
// RFC 6238 TOTP, HMAC-SHA1, 8 hane, 30 sn (Android KayitKodu.uret, sunucu kayit_kodu). Okuyucu kodu üretmez; yerel
// kayıt saplaması (sınamalar) ve sözleşmenin belgesi için.
QString kayitKoduUret(const QByteArray& sir, qint64 zamanMs);

// Bağlan hatası → ekrandaki metin. consent_required → boş (paylaşım onayı adımına dönülür); code_invalid,
// device_limit → birebir metin; diğerleri (throttled dahil) sunucunun Türkçe `message`'ı, o da yoksa
// BaglanMetinleri::SUNUCU_HATASI.
QString baglanHataMetni(const SunucuHatasi& hata);
// Android `forest_network_error`, birebir.
QString agHataMetni();

} // namespace kelam
