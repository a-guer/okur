#pragma once

// Mühür: Orman Takip'in okuyucuya mühürlediği (SealedBox) ve yönetici anahtarıyla imzaladığı (Signed) belgeler.
// e2e SealedBox/Signed ve server/forest_server.py seal_box ile birebir (OpenSSL 3 EVP):
//   kutu   = base64(0x01 | geçici P-256 noktası (65) | nonce (12) | AES-256-GCM şifreli metin + etiket (16))
//   anahtar = HKDF-SHA256(ECDH x, salt = geçici nokta ‖ alıcı noktası, info = "keceli-box/1"), AAD = bağlam
//   imzalı = {"content": "<metin>", "sig": "<base64 DER ECDSA P-256/SHA-256>"},
//            imzalanan baytlar "keceli-sig/1\n" + bağlam + "\n" + content (UTF-8)
// Bağlamlar: liste "planlist:<userId>", plan "plan:<userId>:<planId>:<revision>", paylaşılan notlar (yöneticiye
// mühürlenir) "notes:<userId>". Her işlev iş parçacığı güvenlidir ve (yoneticiNoktasi dışında) saftır; hiçbir hata
// fırlatmaz, hiçbir şey günlüğe yazılmaz (özel anahtar ve açık metin dahil).

#include <QByteArray>
#include <QString>

#include <optional>

namespace kelam::muhur {

inline constexpr int SURUM = 1, NONCE = 12, ETIKET = 16, EK = 1 + 65 + NONCE + ETIKET;
inline const QByteArray KUTU_BILGISI = "keceli-box/1", IMZA_ALANI = "keceli-sig/1";

// ozelDer: alıcının PKCS#8 DER P-256 özel anahtarı. Biçim (base64, boy, sürüm), eğri dışı geçici nokta, yanlış
// anahtar, başka bağlam ya da bozuk GCM etiketi → nullopt.
std::optional<QByteArray> kutuAc(const QByteArray& ozelDer, const QString& kutuBase64, const QString& baglam);
// yoneticiNoktasi (65 bayt) imzası bu bağlam için geçerliyse content; JSON değil, alan eksik/yanlış türde, imza
// base64 değil ya da geçersiz → nullopt.
std::optional<QString> imzaDogrula(const QByteArray& yoneticiNoktasi, const QByteArray& imzali, const QString& baglam);
// e2e SealedBox.seal: aliciNoktasi'na (65 bayt, eğri üstünde) mühür; her çağrıda yeni geçici P-256 anahtarı ve
// rastgele nonce. Geçersiz nokta ya da OpenSSL hatası → nullopt.
std::optional<QString> kutuMuhurle(const QByteArray& aliciNoktasi, const QByteArray& acik, const QString& baglam);
// kutuAc + imzaDogrula (aynı bağlamla).
std::optional<QString> yoneticidenAc(const QByteArray& ozelDer, const QByteArray& yoneticiNoktasi,
                                     const QString& kutuBase64, const QString& baglam);
// Orman Takip yöneticisinin açık noktası (65 bayt, eğri üstünde). Kaynak: KELAM_YONETICI_ANAHTARI ortam değişkeni
// (base64; sınamalar ve ekran görüntüsü aracı), yoksa içe aktarılmış bağlantı dosyası (baglantiDosyasi::etkin). Hiçbiri
// yoksa ya da değer geçersizse boş: planlar doğrulanmaz, not kutusu mühürlenmez. Ortam değişkeni geçersizse bağlantı
// dosyasına düşülmez. Her çağrıda yeniden okunur (yeni içe aktarma hemen görülür); bu işlev saf değildir.
QByteArray yoneticiNoktasi();
// Sıkı base64 (standart alfabe, dolgulu, boşluksuz) → 65 baytlık, eğri üstünde sıkıştırılmamış P-256 noktası; değilse
// nullopt.
std::optional<QByteArray> yoneticiNoktasiCoz(const QByteArray& base64);

} // namespace kelam::muhur
