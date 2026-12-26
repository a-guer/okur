#pragma once

// "Bağlantıdan ekle" (MD8) adres kuralları: tasarım eki §5.1. Android AdresKurali.kt ile aynı saf kurallar; ortak
// fikstür app/src/test/resources/baglanti/adresler.json (tst_baglanti_adres). Sabitler sinirlar.json'daki adlarla
// aynıdır (boyut bayt, süre ms).

#include <QHostAddress>
#include <QString>
#include <QUrl>

#include <optional>
#include <stdexcept>

namespace kelam::baglanti {

enum class Hata {
    AdresGecersiz,
    HttpsDegil,
    YerelAdres,
    Ulasilamadi,
    ZamanAsimi,
    Bulunamadi,
    GirisGerekli,
    HttpHatasi,
    CokYonlendirme,
    CokBuyuk,
    HtmlDegil,
    Sertifika,
    ResimGecersiz,
    Iptal,
};

// Kullanıcıya gösterilecek metin (tasarım eki §10 sabiti). HttpHatasi'nda httpKodu iletiye girer; Iptal'de (kullanıcı
// iptali) boş, ResimGecersiz'de RESIM_ALINAMADI (B22).
QString hataMetni(Hata hata, int httpKodu = 0);

class IndirmeHatasi : public std::runtime_error {
public:
    explicit IndirmeHatasi(Hata tur, int httpKodu = 0);
    Hata tur;
    int httpKodu;
};

inline constexpr int YONLENDIRME_AZAMI = 5;
inline constexpr qint64 SAYFA_AZAMI = 5 * 1024 * 1024;
inline constexpr int RESIM_SAYI_AZAMI = 100;
inline constexpr qint64 RESIM_AZAMI = 10 * 1024 * 1024;
inline constexpr qint64 RESIM_TOPLAM_AZAMI = 60 * 1024 * 1024;
inline constexpr int ESZAMANLI_RESIM = 4;
inline constexpr int BAGLANTI_SURESI_MS = 10000;
inline constexpr int SAYFA_SURESI_MS = 30000;
inline constexpr int RESIM_SURESI_MS = 20000;
inline constexpr int INDIRME_SURESI_MS = 120000;
inline constexpr int URL_AZAMI = 2048;

// Kullanıcı girdisi → adres (Karar B23): boşluk kırpılır; şemasızsa https:// eklenir, http:// https:// olur; ana
// makine küçük harf ve ACE, :443 atılır, boş yol "/". http/https dışı şema ya da çözümlenemeyen girdi → nullopt.
// Kurallara uygunluk ayrıca adresHatasi ile denetlenir.
std::optional<QUrl> adresiNormallestir(const QString& girdi);

// §5.1 ad ve sözdizimi kuralları (DNS'siz). http → HttpsDegil; başka şema, kullanıcı bilgisi, 443 dışı kapı, 2048
// karakterden uzun adres, bozuk ana makine → AdresGecersiz; yerel ad ya da izinsiz IP yazımı → YerelAdres.
std::optional<Hata> adresHatasi(const QUrl& adres);

// Ana makine IP olarak yazılmışsa (IPv6 köşeli ayraçla ya da inet_aton kuralıyla sayısal IPv4: ondalık, 0x
// onaltılık, 0 önekli sekizlik, 1–4 parçalı) o adres; yoksa nullopt. Ad ise ACE, küçük harfli, sondaki nokta atılmış
// biçimini anaMakineAdi verir.
std::optional<QHostAddress> yaziliIp(const QUrl& adres);
QString anaMakineAdi(const QUrl& adres);

// §5.1 IP blokları (IPv4 eşlemeli ve NAT64 içindeki IPv4 de denetlenir).
bool ipIzinli(const QHostAddress& ip);

} // namespace kelam::baglanti
