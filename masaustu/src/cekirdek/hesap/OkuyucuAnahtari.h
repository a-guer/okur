#pragma once

// Okuyucu anahtarı: bu kurulumun P-256 anahtar çifti (OpenSSL 3 EVP). Açık nokta `register`'da `readerKey` olarak
// (65 baytlık sıkıştırılmamış noktanın base64'ü) sunucuya gider; yönetici Orman Takip'te aynı parmak izini görüp
// onaylar. Özel anahtar yalnız SirDeposu'nda (PKCS#8 DER) durur; hiçbir günlüğe, ekrana, depoya yazılmaz.
// Android e2e P256 / ParmakIzi ile aynı biçim.

#include <QByteArray>
#include <QString>

#include <optional>

namespace kelam {

struct OkuyucuAnahtari {
    static constexpr int NOKTA_BAYT = 65;

    struct Cift {
        QByteArray ozelDer;     // PKCS#8 DER (PrivateKeyInfo)
        QByteArray acikNokta;   // 65 bayt, ilk bayt 0x04
    };

    // Yeni çift (EVP_PKEY_Q_keygen "EC", "P-256"). OpenSSL hata verirse std::runtime_error.
    static Cift uret();
    static QString acikBase64(const QByteArray& nokta);
    // SHA-256(nokta)'nın ilk 8 baytı, büyük harf onaltılık, 4'lü gruplar: "698B EA63 DC44 A344". Geçersiz
    // (65 bayt / 0x04 olmayan) noktada boş.
    static QString parmakIzi(const QByteArray& nokta);
    // 65 bayt, 0x04 önekli ve eğrinin üstünde.
    static bool gecerliMi(const QByteArray& nokta);
    // PKCS#8 DER'den açık nokta (çözülemezse boş): saklanan özel anahtarın kendi açık noktasıyla eşleştiğini
    // denetlemek için.
    static std::optional<QByteArray> ozeldenAcik(const QByteArray& ozelDer);
};

} // namespace kelam
