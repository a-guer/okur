#include "cekirdek/hesap/OkuyucuAnahtari.h"

#include <QCryptographicHash>

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/params.h>
#include <openssl/x509.h>

#include <memory>
#include <stdexcept>

namespace kelam {

namespace {

struct PkeySil { void operator()(EVP_PKEY* p) const { EVP_PKEY_free(p); } };
struct CtxSil { void operator()(EVP_PKEY_CTX* c) const { EVP_PKEY_CTX_free(c); } };
struct Pkcs8Sil { void operator()(PKCS8_PRIV_KEY_INFO* p) const { PKCS8_PRIV_KEY_INFO_free(p); } };
using Pkey = std::unique_ptr<EVP_PKEY, PkeySil>;

// Anahtarın sıkıştırılmamış açık noktası (65 bayt) ya da boş.
QByteArray acikNokta(EVP_PKEY* p)
{
    unsigned char tampon[OkuyucuAnahtari::NOKTA_BAYT + 1];
    size_t boy = 0;
    if (EVP_PKEY_get_octet_string_param(p, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, tampon, sizeof tampon, &boy) != 1
        || boy != size_t(OkuyucuAnahtari::NOKTA_BAYT) || tampon[0] != 0x04)
        return {};
    return QByteArray(reinterpret_cast<const char*>(tampon), qsizetype(boy));
}

} // namespace

OkuyucuAnahtari::Cift OkuyucuAnahtari::uret()
{
    Pkey anahtar(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"));
    if (!anahtar)
        throw std::runtime_error("P-256 anahtarı üretilemedi");
    // Açık nokta sıkıştırılmamış biçimde (varsayılan; yine de açıkça).
    EVP_PKEY_set_utf8_string_param(anahtar.get(), OSSL_PKEY_PARAM_EC_POINT_CONVERSION_FORMAT,
                                   OSSL_PKEY_EC_POINT_CONVERSION_FORMAT_UNCOMPRESSED);
    Cift c;
    c.acikNokta = acikNokta(anahtar.get());
    std::unique_ptr<PKCS8_PRIV_KEY_INFO, Pkcs8Sil> p8(EVP_PKEY2PKCS8(anahtar.get()));
    if (c.acikNokta.isEmpty() || !p8)
        throw std::runtime_error("P-256 anahtarı dışa aktarılamadı");
    const int boy = i2d_PKCS8_PRIV_KEY_INFO(p8.get(), nullptr);
    if (boy <= 0)
        throw std::runtime_error("P-256 anahtarı dışa aktarılamadı");
    c.ozelDer.resize(boy);
    auto* yaz = reinterpret_cast<unsigned char*>(c.ozelDer.data());
    if (i2d_PKCS8_PRIV_KEY_INFO(p8.get(), &yaz) != boy) {
        OPENSSL_cleanse(c.ozelDer.data(), size_t(c.ozelDer.size()));
        throw std::runtime_error("P-256 anahtarı dışa aktarılamadı");
    }
    return c;
}

QString OkuyucuAnahtari::acikBase64(const QByteArray& nokta)
{
    return QString::fromLatin1(nokta.toBase64());
}

QString OkuyucuAnahtari::parmakIzi(const QByteArray& nokta)
{
    if (nokta.size() != NOKTA_BAYT || quint8(nokta[0]) != 0x04)
        return {};
    const QByteArray onaltilik = QCryptographicHash::hash(nokta, QCryptographicHash::Sha256).left(8).toHex().toUpper();
    QString s;
    for (int i = 0; i < onaltilik.size(); i += 4) {
        if (i)
            s += u' ';
        s += QString::fromLatin1(onaltilik.mid(i, 4));
    }
    return s;
}

bool OkuyucuAnahtari::gecerliMi(const QByteArray& nokta)
{
    if (nokta.size() != NOKTA_BAYT || quint8(nokta[0]) != 0x04)
        return false;
    char grup[] = "prime256v1";
    QByteArray kopya = nokta;
    const OSSL_PARAM parametreler[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, grup, 0),
        OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, kopya.data(), size_t(kopya.size())),
        OSSL_PARAM_construct_end(),
    };
    std::unique_ptr<EVP_PKEY_CTX, CtxSil> ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    EVP_PKEY* ham = nullptr;
    if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) != 1
        || EVP_PKEY_fromdata(ctx.get(), &ham, EVP_PKEY_PUBLIC_KEY, const_cast<OSSL_PARAM*>(parametreler)) != 1)
        return false;
    Pkey anahtar(ham);
    std::unique_ptr<EVP_PKEY_CTX, CtxSil> denetim(EVP_PKEY_CTX_new_from_pkey(nullptr, anahtar.get(), nullptr));
    return denetim && EVP_PKEY_public_check(denetim.get()) == 1;
}

std::optional<QByteArray> OkuyucuAnahtari::ozeldenAcik(const QByteArray& ozelDer)
{
    const auto* oku = reinterpret_cast<const unsigned char*>(ozelDer.constData());
    std::unique_ptr<PKCS8_PRIV_KEY_INFO, Pkcs8Sil> p8(d2i_PKCS8_PRIV_KEY_INFO(nullptr, &oku, long(ozelDer.size())));
    if (!p8)
        return std::nullopt;
    Pkey anahtar(EVP_PKCS82PKEY(p8.get()));
    if (!anahtar || !EVP_PKEY_is_a(anahtar.get(), "EC"))
        return std::nullopt;
    const QByteArray n = acikNokta(anahtar.get());
    if (n.isEmpty())
        return std::nullopt;
    return n;
}

} // namespace kelam
