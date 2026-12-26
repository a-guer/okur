#include "cekirdek/plan/Muhur.h"

#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

#include <array>
#include <climits>
#include <cstring>
#include <memory>

namespace kelam::muhur {

namespace {

constexpr int NOKTA = OkuyucuAnahtari::NOKTA_BAYT;
constexpr int ANAHTAR = 32;

// Her OpenSSL nesnesi kendi serbest bırakıcısıyla: hiçbir yolda sızıntı yok.
template<auto Birak>
struct Silici {
    template<class T>
    void operator()(T* p) const { Birak(p); }
};
using Pkey = std::unique_ptr<EVP_PKEY, Silici<EVP_PKEY_free>>;
using PkeyCtx = std::unique_ptr<EVP_PKEY_CTX, Silici<EVP_PKEY_CTX_free>>;
using Pkcs8 = std::unique_ptr<PKCS8_PRIV_KEY_INFO, Silici<PKCS8_PRIV_KEY_INFO_free>>;
using Kdf = std::unique_ptr<EVP_KDF, Silici<EVP_KDF_free>>;
using KdfCtx = std::unique_ptr<EVP_KDF_CTX, Silici<EVP_KDF_CTX_free>>;
using CipherCtx = std::unique_ptr<EVP_CIPHER_CTX, Silici<EVP_CIPHER_CTX_free>>;
using MdCtx = std::unique_ptr<EVP_MD_CTX, Silici<EVP_MD_CTX_free>>;

// Gizli ara değerler (ECDH sırrı, kutu anahtarı) kapsamdan çıkarken silinir.
template<size_t N>
struct SirTampon {
    std::array<unsigned char, N> b{};
    ~SirTampon() { OPENSSL_cleanse(b.data(), b.size()); }
};

// OpenSSL hata kuyruğu çağıranındır: her açık işlev başta bir işaret koyar ve her yolda yalnız kendi eklediklerini
// kaldırır (ERR_set_mark / ERR_pop_to_mark). Böylece reddedilen bir kutu aynı iş parçacığındaki sonraki OpenSSL
// çağrılarına (ör. TLS) iz bırakmaz, çağıranın önceden bıraktığı hata da silinmez.
struct HataIsareti {
    HataIsareti() { ERR_set_mark(); }
    ~HataIsareti() { ERR_pop_to_mark(); }
    HataIsareti(const HataIsareti&) = delete;
    HataIsareti& operator=(const HataIsareti&) = delete;
};

const unsigned char* bayt(const QByteArray& a) { return reinterpret_cast<const unsigned char*>(a.constData()); }

// Sıkı base64 (standart alfabe, dolgulu, boşluksuz): e2e Base64.getDecoder ve sunucunun validate=True'su gibi.
std::optional<QByteArray> base64Coz(const QString& metin)
{
    if (metin.isEmpty() || metin.size() % 4 != 0)
        return std::nullopt;
    for (const QChar c : metin) {
        const char16_t u = c.unicode();
        if (!((u >= u'A' && u <= u'Z') || (u >= u'a' && u <= u'z') || (u >= u'0' && u <= u'9') || u == u'+'
              || u == u'/' || u == u'='))
            return std::nullopt;
    }
    auto sonuc = QByteArray::fromBase64Encoding(metin.toLatin1(),
                                                QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!sonuc)
        return std::nullopt;
    return std::move(sonuc.decoded);
}

bool p256Mi(EVP_PKEY* p)
{
    char grup[32] = {};
    size_t boy = 0;
    return EVP_PKEY_is_a(p, "EC")
        && EVP_PKEY_get_utf8_string_param(p, OSSL_PKEY_PARAM_GROUP_NAME, grup, sizeof grup, &boy) == 1
        && std::strcmp(grup, "prime256v1") == 0;
}

// 65 baytlık sıkıştırılmamış noktadan, eğri üstünde olduğu denetlenmiş açık anahtar.
Pkey acikAnahtar(const QByteArray& nokta)
{
    if (nokta.size() != NOKTA || quint8(nokta[0]) != 0x04)
        return {};
    char grup[] = "prime256v1";
    QByteArray kopya = nokta;
    OSSL_PARAM parametreler[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, grup, 0),
        OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, kopya.data(), size_t(kopya.size())),
        OSSL_PARAM_construct_end(),
    };
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    EVP_PKEY* ham = nullptr;
    if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) != 1
        || EVP_PKEY_fromdata(ctx.get(), &ham, EVP_PKEY_PUBLIC_KEY, parametreler) != 1)
        return {};
    Pkey anahtar(ham);
    PkeyCtx denetim(EVP_PKEY_CTX_new_from_pkey(nullptr, anahtar.get(), nullptr));
    if (!denetim || EVP_PKEY_public_check(denetim.get()) != 1)
        return {};
    return anahtar;
}

// PKCS#8 DER P-256 özel anahtar (artık baytsız) ve onun sıkıştırılmamış açık noktası.
Pkey ozelAnahtar(const QByteArray& der, QByteArray& acikNokta)
{
    if (der.isEmpty())
        return {};
    const unsigned char* oku = bayt(der);
    Pkcs8 p8(d2i_PKCS8_PRIV_KEY_INFO(nullptr, &oku, long(der.size())));
    if (!p8 || oku != bayt(der) + der.size())
        return {};
    Pkey anahtar(EVP_PKCS82PKEY(p8.get()));
    if (!anahtar || !p256Mi(anahtar.get()))
        return {};
    unsigned char tampon[NOKTA + 1];
    size_t boy = 0;
    if (EVP_PKEY_get_octet_string_param(anahtar.get(), OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, tampon, sizeof tampon, &boy)
            != 1
        || boy != size_t(NOKTA) || tampon[0] != 0x04)
        return {};
    acikNokta = QByteArray(reinterpret_cast<const char*>(tampon), NOKTA);
    return anahtar;
}

// ECDH (x koordinatı, 32 bayt). EVP_PKEY_derive_set_peer karşı noktayı da denetler (OpenSSL 3).
bool ecdh(EVP_PKEY* ozel, EVP_PKEY* karsi, SirTampon<ANAHTAR>& sir)
{
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, ozel, nullptr));
    size_t boy = 0;
    if (!ctx || EVP_PKEY_derive_init(ctx.get()) != 1 || EVP_PKEY_derive_set_peer(ctx.get(), karsi) != 1
        || EVP_PKEY_derive(ctx.get(), nullptr, &boy) != 1 || boy != sir.b.size())
        return false;
    return EVP_PKEY_derive(ctx.get(), sir.b.data(), &boy) == 1 && boy == sir.b.size();
}

// HKDF-SHA256 (çıkar ve genişlet). OpenSSL 3.0'da da var olan "HKDF" + özet parametresi (HKDF-SHA256 adı 3.6'da).
bool hkdf(const SirTampon<ANAHTAR>& ikm, QByteArray tuz, SirTampon<ANAHTAR>& cikti)
{
    Kdf kdf(EVP_KDF_fetch(nullptr, "HKDF", nullptr));
    KdfCtx ctx(kdf ? EVP_KDF_CTX_new(kdf.get()) : nullptr);
    if (!ctx)
        return false;
    char ozet[] = "SHA256";
    QByteArray bilgi = KUTU_BILGISI;
    std::array<unsigned char, ANAHTAR> girdi = ikm.b;
    OSSL_PARAM parametreler[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, ozet, 0),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_KEY, girdi.data(), girdi.size()),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, tuz.data(), size_t(tuz.size())),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_INFO, bilgi.data(), size_t(bilgi.size())),
        OSSL_PARAM_construct_end(),
    };
    const bool tamam = EVP_KDF_derive(ctx.get(), cikti.b.data(), cikti.b.size(), parametreler) == 1;
    OPENSSL_cleanse(girdi.data(), girdi.size());
    return tamam;
}

// AES-256-GCM çözme; etiket tutmazsa (EVP_DecryptFinal_ex ≤ 0) nullopt.
std::optional<QByteArray> gcmCoz(const SirTampon<ANAHTAR>& anahtar, const unsigned char* nonce,
                                 const unsigned char* sifreli, int sifreliBoy, const unsigned char* etiket,
                                 const QByteArray& aad)
{
    CipherCtx ctx(EVP_CIPHER_CTX_new());
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, NONCE, nullptr) != 1
        || EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, anahtar.b.data(), nonce) != 1)
        return std::nullopt;
    int boy = 0;
    if (!aad.isEmpty() && EVP_DecryptUpdate(ctx.get(), nullptr, &boy, bayt(aad), int(aad.size())) != 1)
        return std::nullopt;
    QByteArray acik(sifreliBoy, Qt::Uninitialized);
    auto* yaz = reinterpret_cast<unsigned char*>(acik.data());
    int toplam = 0;
    std::array<unsigned char, ETIKET> e{};
    std::memcpy(e.data(), etiket, e.size());
    bool tamam = (sifreliBoy == 0 || EVP_DecryptUpdate(ctx.get(), yaz, &boy, sifreli, sifreliBoy) == 1);
    if (tamam) {
        toplam = sifreliBoy == 0 ? 0 : boy;
        tamam = EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, ETIKET, e.data()) == 1
            && EVP_DecryptFinal_ex(ctx.get(), yaz + toplam, &boy) > 0;
    }
    if (!tamam) {
        // Doğrulanmamış açık metin dışarı çıkmaz.
        OPENSSL_cleanse(acik.data(), size_t(acik.size()));
        return std::nullopt;
    }
    acik.truncate(toplam + boy);
    return acik;
}

// AES-256-GCM şifreleme: şifreli metin + etiket (16).
std::optional<QByteArray> gcmSifrele(const SirTampon<ANAHTAR>& anahtar, const unsigned char* nonce, const QByteArray& acik,
                                     const QByteArray& aad)
{
    if (acik.size() > INT_MAX - ETIKET)
        return std::nullopt;
    CipherCtx ctx(EVP_CIPHER_CTX_new());
    if (!ctx || EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, NONCE, nullptr) != 1
        || EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, anahtar.b.data(), nonce) != 1)
        return std::nullopt;
    int boy = 0;
    if (!aad.isEmpty() && EVP_EncryptUpdate(ctx.get(), nullptr, &boy, bayt(aad), int(aad.size())) != 1)
        return std::nullopt;
    QByteArray sifreli(acik.size() + ETIKET, Qt::Uninitialized);
    auto* yaz = reinterpret_cast<unsigned char*>(sifreli.data());
    int toplam = 0;
    if (!acik.isEmpty()) {
        if (EVP_EncryptUpdate(ctx.get(), yaz, &boy, bayt(acik), int(acik.size())) != 1)
            return std::nullopt;
        toplam = boy;
    }
    if (EVP_EncryptFinal_ex(ctx.get(), yaz + toplam, &boy) != 1)
        return std::nullopt;
    toplam += boy;
    if (toplam != acik.size()
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, ETIKET, yaz + toplam) != 1)
        return std::nullopt;
    return sifreli;
}

} // namespace

std::optional<QString> kutuMuhurle(const QByteArray& aliciNoktasi, const QByteArray& acik, const QString& baglam)
{
    const HataIsareti isaret;
    return [&]() -> std::optional<QString> {
        const Pkey alici = acikAnahtar(aliciNoktasi);
        if (!alici)
            return std::nullopt;
        const Pkey gecici(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"));
        unsigned char nokta[NOKTA + 1];
        size_t boy = 0;
        if (!gecici
            || EVP_PKEY_get_octet_string_param(gecici.get(), OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, nokta, sizeof nokta,
                                               &boy)
                != 1
            || boy != size_t(NOKTA) || nokta[0] != 0x04)
            return std::nullopt;
        const QByteArray geciciNokta(reinterpret_cast<const char*>(nokta), NOKTA);
        SirTampon<ANAHTAR> sir, anahtar;
        if (!ecdh(gecici.get(), alici.get(), sir) || !hkdf(sir, geciciNokta + aliciNoktasi, anahtar))
            return std::nullopt;
        std::array<unsigned char, NONCE> nonce{};
        if (RAND_bytes(nonce.data(), NONCE) != 1)
            return std::nullopt;
        const auto sifreli = gcmSifrele(anahtar, nonce.data(), acik, baglam.toUtf8());
        if (!sifreli)
            return std::nullopt;
        QByteArray kutu;
        kutu.reserve(EK + acik.size());
        kutu.append(char(SURUM));
        kutu.append(geciciNokta);
        kutu.append(reinterpret_cast<const char*>(nonce.data()), NONCE);
        kutu.append(*sifreli);
        return QString::fromLatin1(kutu.toBase64());
    }();
}

std::optional<QByteArray> kutuAc(const QByteArray& ozelDer, const QString& kutuBase64, const QString& baglam)
{
    const HataIsareti isaret;
    return [&]() -> std::optional<QByteArray> {
        const auto ham = base64Coz(kutuBase64);
        if (!ham || ham->size() < EK || quint8(ham->at(0)) != SURUM || ham->size() - (1 + NOKTA + NONCE) > INT_MAX)
            return std::nullopt;
        QByteArray aliciNoktasi;
        const Pkey ozel = ozelAnahtar(ozelDer, aliciNoktasi);
        if (!ozel)
            return std::nullopt;
        const QByteArray geciciNokta = ham->mid(1, NOKTA);
        const Pkey gecici = acikAnahtar(geciciNokta);
        if (!gecici)
            return std::nullopt;
        SirTampon<ANAHTAR> sir, anahtar;
        if (!ecdh(ozel.get(), gecici.get(), sir) || !hkdf(sir, geciciNokta + aliciNoktasi, anahtar))
            return std::nullopt;
        const unsigned char* p = bayt(*ham);
        const int sifreliBoy = int(ham->size() - EK);
        return gcmCoz(anahtar, p + 1 + NOKTA, p + 1 + NOKTA + NONCE, sifreliBoy,
                      p + 1 + NOKTA + NONCE + sifreliBoy, baglam.toUtf8());
    }();
}

std::optional<QString> imzaDogrula(const QByteArray& yoneticiNoktasi, const QByteArray& imzali, const QString& baglam)
{
    const HataIsareti isaret;
    return [&]() -> std::optional<QString> {
        QJsonParseError hata{};
        const QJsonDocument belge = QJsonDocument::fromJson(imzali, &hata);
        if (hata.error != QJsonParseError::NoError || !belge.isObject())
            return std::nullopt;
        const QJsonObject nesne = belge.object();
        const QJsonValue icerik = nesne.value(u"content"), sig = nesne.value(u"sig");
        if (!icerik.isString() || !sig.isString())
            return std::nullopt;
        const auto imza = base64Coz(sig.toString());
        const Pkey acik = acikAnahtar(yoneticiNoktasi);
        if (!imza || !acik)
            return std::nullopt;
        const QString metin = icerik.toString();
        const QByteArray imzalanan = IMZA_ALANI + '\n' + baglam.toUtf8() + '\n' + metin.toUtf8();
        MdCtx ctx(EVP_MD_CTX_new());
        if (!ctx || EVP_DigestVerifyInit(ctx.get(), nullptr, EVP_sha256(), nullptr, acik.get()) != 1
            || EVP_DigestVerify(ctx.get(), bayt(*imza), size_t(imza->size()), bayt(imzalanan),
                                size_t(imzalanan.size()))
                != 1)
            return std::nullopt;
        return metin;
    }();
}

std::optional<QString> yoneticidenAc(const QByteArray& ozelDer, const QByteArray& yoneticiNoktasi,
                                     const QString& kutuBase64, const QString& baglam)
{
    const auto imzali = kutuAc(ozelDer, kutuBase64, baglam);
    if (!imzali)
        return std::nullopt;
    return imzaDogrula(yoneticiNoktasi, *imzali, baglam);
}

std::optional<QByteArray> yoneticiNoktasiCoz(const QByteArray& base64)
{
    const HataIsareti isaret;
    const auto nokta = base64Coz(QString::fromLatin1(base64));
    if (!nokta || nokta->size() != NOKTA || !acikAnahtar(*nokta))
        return std::nullopt;
    return nokta;
}

QByteArray yoneticiNoktasi()
{
    QByteArray base64 = qgetenv("KELAM_YONETICI_ANAHTARI").trimmed();
    if (base64.isEmpty()) {
        if (const auto baglanti = baglantiDosyasi::etkin())
            base64 = baglanti->yoneticiAnahtari.toLatin1();
    }
    if (base64.isEmpty())
        return {};
    // Eğri denetimi yalnız saklanan değer değişince: çağrılar ucuz, yeni içe aktarma hemen görülür.
    static QMutex kilit;
    static QByteArray sonBase64, sonNokta;
    const QMutexLocker kilitli(&kilit);
    if (base64 != sonBase64) {
        sonNokta = yoneticiNoktasiCoz(base64).value_or(QByteArray());
        sonBase64 = base64;
    }
    return sonNokta;
}

} // namespace kelam::muhur
