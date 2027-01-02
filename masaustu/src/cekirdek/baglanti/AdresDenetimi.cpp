#include "cekirdek/baglanti/AdresDenetimi.h"

#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QRegularExpression>

#include <array>
#include <string>

namespace kelam::baglanti {

namespace {

// Yerel ayardan bağımsız küçük harf (Türkçe yerel ayarda I → ı tuzağı yok): yalnız ASCII A–Z.
QString asciiKucuk(QString s)
{
    for (QChar& c : s) {
        if (c >= u'A' && c <= u'Z')
            c = QChar(c.unicode() + 32);
    }
    return s;
}

struct Blok4 {
    quint32 ag;
    int onek;
};

// Tasarım eki §5.1 yasak IPv4 blokları.
constexpr std::array<Blok4, 15> YASAK4 = {{
    {0x00000000u, 8},    // 0.0.0.0/8
    {0x0A000000u, 8},    // 10.0.0.0/8
    {0x64400000u, 10},   // 100.64/10 (CGNAT, tailnet)
    {0x7F000000u, 8},    // 127.0.0.0/8
    {0xA9FE0000u, 16},   // 169.254.0.0/16
    {0xAC100000u, 12},   // 172.16.0.0/12
    {0xC0000000u, 24},   // 192.0.0.0/24
    {0xC0000200u, 24},   // 192.0.2.0/24
    {0xC0586300u, 24},   // 192.88.99.0/24
    {0xC0A80000u, 16},   // 192.168.0.0/16
    {0xC6120000u, 15},   // 198.18.0.0/15
    {0xC6336400u, 24},   // 198.51.100.0/24
    {0xCB007100u, 24},   // 203.0.113.0/24
    {0xE0000000u, 4},    // 224.0.0.0/4
    {0xF0000000u, 4},    // 240.0.0.0/4 (255.255.255.255 dahil)
}};

bool ip4Izinli(quint32 ip)
{
    for (const Blok4& b : YASAK4) {
        const quint32 maske = b.onek == 0 ? 0u : ~quint32(0) << (32 - b.onek);
        if ((ip & maske) == b.ag)
            return false;
    }
    return true;
}

struct Blok6 {
    std::array<quint8, 16> ag;
    int onek;
};

bool onekUyar(const Q_IPV6ADDR& ip, const std::array<quint8, 16>& ag, int onek)
{
    for (int bit = 0; bit < onek; bit += 8) {
        const int kalan = std::min(8, onek - bit);
        const quint8 maske = quint8(0xFF << (8 - kalan));
        if ((ip[bit / 8] & maske) != (ag[size_t(bit / 8)] & maske))
            return false;
    }
    return true;
}

// Yasak IPv6 blokları (§5.1, Ruling B15, B18, B19). Gömülü IPv4 taşıyan ::ffff:0:0/96 ve
// 64:ff9b::/96 ayrıca ele alınır.
const std::array<Blok6, 13> YASAK6 = {{
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 96},                             // ::/96 (::, ::1, IPv4 uyumlu)
    {{0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0}, 96},                       // ::ffff:0:0:0/96 (SIIT)
    {{0x00, 0x64, 0xFF, 0x9B, 0x00, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 48},           // 64:ff9b:1::/48
    {{0x01, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 64},                       // 100::/64
    {{0x20, 0x01, 0x00, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 23},                 // 2001::/23 (Teredo)
    {{0x20, 0x01, 0x0D, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 32},                 // 2001:db8::/32
    {{0x20, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 16},                       // 2002::/16
    {{0x3F, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 20},                       // 3fff::/20 (RFC 9637)
    {{0x5F, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 16},                       // 5f00::/16 (SRv6)
    {{0xFC, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 7},                           // fc00::/7 (tailnet dahil)
    {{0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 10},                       // fe80::/10
    {{0xFE, 0xC0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 10},                       // fec0::/10
    {{0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 8},                           // ff00::/8
}};

constexpr std::array<quint8, 16> ESLEMELI = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0};
constexpr std::array<quint8, 16> NAT64 = {0x00, 0x64, 0xFF, 0x9B, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

quint32 sonDortBayt(const Q_IPV6ADDR& ip)
{
    return (quint32(ip[12]) << 24) | (quint32(ip[13]) << 16) | (quint32(ip[14]) << 8) | quint32(ip[15]);
}

bool ip6Izinli(const Q_IPV6ADDR& ip)
{
    if (onekUyar(ip, ESLEMELI, 96) || onekUyar(ip, NAT64, 96))
        return ip4Izinli(sonDortBayt(ip));
    for (const Blok6& b : YASAK6) {
        if (onekUyar(ip, b.ag, b.onek))
            return false;
    }
    return true;
}

enum class SayiDurumu { Ad, Gecersiz, Ip };

// Tek etiketin sayı değeri (inet_aton): 0x onaltılık (yalın "0x" geçersiz, §5.1), 0 önekli sekizlik, yoksa ondalık.
// Sayı değilse nullopt.
std::optional<quint64> etiketSayisi(QStringView e)
{
    int taban = 10;
    if (e.size() >= 2 && e[0] == u'0' && (e[1] == u'x' || e[1] == u'X')) {
        taban = 16;
        e = e.mid(2);
    } else if (e.size() >= 2 && e[0] == u'0') {
        taban = 8;
        e = e.mid(1);
    }
    if (e.isEmpty())
        return std::nullopt;
    quint64 deger = 0;
    for (const QChar c : e) {
        int r;
        if (c >= u'0' && c <= u'9')
            r = c.unicode() - u'0';
        else if (c >= u'a' && c <= u'f')
            r = c.unicode() - u'a' + 10;
        else if (c >= u'A' && c <= u'F')
            r = c.unicode() - u'A' + 10;
        else
            return std::nullopt;
        if (r >= taban)
            return std::nullopt;
        deger = deger * quint64(taban) + quint64(r);
        if (deger > 0xFFFFFFFFull)
            deger = 0x100000000ull;   // taşma: sınır denetimi yakalar
    }
    return deger;
}

bool sayiBicimli(QStringView e)
{
    if (e.isEmpty())
        return false;
    if (e.size() >= 2 && e[0] == u'0' && (e[1] == u'x' || e[1] == u'X')) {
        for (const QChar c : e.mid(2)) {
            if (!((c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F')))
                return false;
        }
        return true;
    }
    for (const QChar c : e) {
        if (c < u'0' || c > u'9')
            return false;
    }
    return true;
}

// Ana makine sayıyla bitiyorsa (WHATWG "ends in a number") IPv4 olarak çözülür; çözülemezse geçersiz.
SayiDurumu ip4Coz(const QString& ad, quint32& sonuc)
{
    QList<QStringView> parcalar = QStringView(ad).split(u'.');
    if (parcalar.size() > 1 && parcalar.last().isEmpty())
        parcalar.removeLast();
    if (parcalar.isEmpty() || !sayiBicimli(parcalar.last()))
        return SayiDurumu::Ad;
    if (parcalar.size() > 4)
        return SayiDurumu::Gecersiz;
    QList<quint64> sayilar;
    for (const QStringView p : parcalar) {
        const auto s = etiketSayisi(p);
        if (!s)
            return SayiDurumu::Gecersiz;
        sayilar.append(*s);
    }
    for (qsizetype i = 0; i + 1 < sayilar.size(); ++i) {
        if (sayilar[i] > 255)
            return SayiDurumu::Gecersiz;
    }
    const int kalanBayt = 5 - int(sayilar.size());
    if (sayilar.last() >= (quint64(1) << (8 * kalanBayt)))
        return SayiDurumu::Gecersiz;
    quint64 deger = sayilar.last();
    for (qsizetype i = 0; i + 1 < sayilar.size(); ++i)
        deger += sayilar[i] << (8 * (3 - i));
    sonuc = quint32(deger);
    return SayiDurumu::Ip;
}

// Sonek etiket sınırında: ad sonekin kendisi ya da ".sonek" ile bitiyorsa yereldir.
bool yerelAd(const QString& ad)
{
    if (!ad.contains(u'.'))
        return true;   // localhost ve tek etiketli adlar
    // Tailscale MagicDNS soneki kaynakta bitişik yazılmaz: açık depo taraması onu tailnet adı sayar.
    // QChar şart: Qt 6.8'de arg(char16_t) sayı yazar ("ts46net").
    static const QStringList sonekler = {
        QStringLiteral("localhost"), QStringLiteral("local"), QStringLiteral("internal"),
        QStringLiteral("home.arpa"), QStringLiteral("lan"),   QStringLiteral("ts%1net").arg(QChar(u'.')),
    };
    for (const QString& s : sonekler) {
        if (ad == s || (ad.endsWith(s) && ad.at(ad.size() - s.size() - 1) == u'.'))
            return true;
    }
    return false;
}

// Girdideki ana makineyi yüzde kodu çözülmüş, IDNA geçişli (UTS#46 transitional: straße → strasse, tam genişlik
// harfler, 。) ACE biçimine çevirir. Ana makine çözülemezse false.
bool anaMakineyiAceYap(QString& s)
{
    const qsizetype bas = s.indexOf(QStringLiteral("://")) + 3;
    qsizetype son = bas;
    while (son < s.size() && s[son] != u'/' && s[son] != u'?' && s[son] != u'#')
        ++son;
    const qsizetype at = s.left(son).lastIndexOf(u'@');
    const qsizetype makineBas = at >= bas ? at + 1 : bas;
    if (makineBas < son && s[makineBas] == u'[')
        return true;   // IPv6
    qsizetype makineSon = son;
    const qsizetype iki = s.left(son).lastIndexOf(u':');
    if (iki >= makineBas)
        makineSon = iki;
    const QString makine = s.mid(makineBas, makineSon - makineBas);
    if (makine.isEmpty())
        return true;
    const QString cozuk = QUrl::fromPercentEncoding(makine.toUtf8());
    bool ascii = true;
    for (const QChar c : cozuk)
        ascii = ascii && c.unicode() < 0x80;
    if (ascii && cozuk == makine)
        return true;
    const QByteArray ace = QUrl::toAce(cozuk, QUrl::AceTransitionalProcessing);
    if (ace.isEmpty())
        return false;
    s.replace(makineBas, makineSon - makineBas, QString::fromLatin1(ace));
    return true;
}

} // namespace

QString hataMetni(Hata hata, int httpKodu)
{
    namespace M = kelam::KitapMetinleri;
    switch (hata) {
    case Hata::AdresGecersiz: return M::ADRES_GECERSIZ;
    case Hata::HttpsDegil: return M::ADRES_HTTPS_DEGIL;
    case Hata::YerelAdres: return M::ADRES_YEREL;
    case Hata::Ulasilamadi: return M::SAYFA_ULASILAMADI;
    case Hata::ZamanAsimi: return M::SAYFA_ZAMAN_ASIMI;
    case Hata::Bulunamadi: return M::SAYFA_BULUNAMADI;
    case Hata::GirisGerekli: return M::SAYFA_GIRIS_GEREKLI;
    case Hata::HttpHatasi: return M::SAYFA_HTTP_HATASI.arg(httpKodu);
    case Hata::CokYonlendirme: return M::YONLENDIRME_COK;
    case Hata::CokBuyuk: return M::SAYFA_COK_BUYUK;
    case Hata::HtmlDegil: return M::SAYFA_HTML_DEGIL;
    case Hata::Sertifika: return M::SERTIFIKA_HATASI;
    case Hata::ResimGecersiz: return M::RESIM_ALINAMADI;
    case Hata::Iptal: return {};   // kullanıcı iptali: ileti yok (B22)
    }
    return M::SAYFA_ULASILAMADI;
}

IndirmeHatasi::IndirmeHatasi(Hata tur_, int httpKodu_)
    : std::runtime_error("Bağlantı indirme hatası " + std::to_string(int(tur_))), tur(tur_), httpKodu(httpKodu_)
{
}

bool ipIzinli(const QHostAddress& ip)
{
    if (ip.protocol() == QAbstractSocket::IPv4Protocol)
        return ip4Izinli(ip.toIPv4Address());
    if (ip.protocol() == QAbstractSocket::IPv6Protocol)
        return ip6Izinli(ip.toIPv6Address());
    return false;
}

QString anaMakineAdi(const QUrl& adres)
{
    QString ad = asciiKucuk(adres.host(QUrl::FullyEncoded));
    if (ad.endsWith(u'.'))
        ad.chop(1);
    return ad;
}

std::optional<QHostAddress> yaziliIp(const QUrl& adres)
{
    const QString ad = anaMakineAdi(adres);
    if (ad.contains(u':')) {
        QHostAddress ip;
        if (!ad.contains(u'%') && ip.setAddress(ad))
            return ip;
        return std::nullopt;
    }
    quint32 deger = 0;
    if (ip4Coz(ad, deger) == SayiDurumu::Ip)
        return QHostAddress(deger);
    return std::nullopt;
}

std::optional<Hata> adresHatasi(const QUrl& adres)
{
    if (!adres.isValid())
        return Hata::AdresGecersiz;
    const QString sema = asciiKucuk(adres.scheme());
    if (sema == u"http")
        return Hata::HttpsDegil;
    if (sema != u"https")
        return Hata::AdresGecersiz;
    // Kullanıcı bilgisi (boş kullanıcı adıyla da) ya da yetki bölümünde ters eğik çizgi.
    const QString yetki = adres.authority(QUrl::FullyEncoded);
    if (!adres.userInfo().isEmpty() || yetki.contains(u'@') || yetki.contains(u'\\')
        || yetki.contains(QStringLiteral("%5c"), Qt::CaseInsensitive))
        return Hata::AdresGecersiz;
    if (adres.port() != -1 && adres.port() != 443)
        return Hata::AdresGecersiz;
    if (adres.toString(QUrl::FullyEncoded).size() > URL_AZAMI)
        return Hata::AdresGecersiz;
    const QString ad = anaMakineAdi(adres);
    if (ad.isEmpty())
        return Hata::AdresGecersiz;
    if (ad.contains(u':')) {
        QHostAddress ip;
        if (ad.contains(u'%') || !ip.setAddress(ad))   // bölge kimliği (fe80::1%eth0) geçersiz
            return Hata::AdresGecersiz;
        return ipIzinli(ip) ? std::nullopt : std::optional(Hata::YerelAdres);
    }
    quint32 deger = 0;
    switch (ip4Coz(ad, deger)) {
    case SayiDurumu::Gecersiz: return Hata::AdresGecersiz;
    case SayiDurumu::Ip: return ip4Izinli(deger) ? std::nullopt : std::optional(Hata::YerelAdres);
    case SayiDurumu::Ad: break;
    }
    if (ad.contains(QStringLiteral("..")) || ad.startsWith(u'.'))
        return Hata::AdresGecersiz;
    if (yerelAd(ad))
        return Hata::YerelAdres;
    return std::nullopt;
}

std::optional<QUrl> adresiNormallestir(const QString& girdi)
{
    QString s = girdi.trimmed();
    if (s.isEmpty())
        return std::nullopt;
    static const QRegularExpression semali(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*://"));
    if (!semali.match(s).hasMatch())
        s.prepend(QStringLiteral("https://"));
    if (!anaMakineyiAceYap(s))
        return std::nullopt;
    QUrl u(s, QUrl::TolerantMode);
    if (!u.isValid() || u.host().isEmpty())
        return std::nullopt;
    const QString sema = asciiKucuk(u.scheme());
    if (sema != u"http" && sema != u"https")
        return std::nullopt;
    u.setScheme(QStringLiteral("https"));
    if (u.port() == 443)
        u.setPort(-1);
    if (u.path().isEmpty())
        u.setPath(QStringLiteral("/"));
    // Sayısal IPv4 yazımı noktalı ondalığa (URL kitaplığına bırakılmadan, inet_aton kuralı).
    if (const auto ip = yaziliIp(u); ip && ip->protocol() == QAbstractSocket::IPv4Protocol)
        u.setHost(ip->toString());
    return u;
}

} // namespace kelam::baglanti
