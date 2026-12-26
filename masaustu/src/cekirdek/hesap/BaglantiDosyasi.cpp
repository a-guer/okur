#include "cekirdek/hesap/BaglantiDosyasi.h"

#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/plan/Muhur.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>

namespace kelam::baglantiDosyasi {

namespace {

const QString TUR = QStringLiteral("okur-baglanti");
constexpr int SURUM = 1;
constexpr int ANAHTAR_BOYU = 88;   // 65 baytlık sıkıştırılmamış noktanın base64'ü

const QString KAYIT = QStringLiteral("baglanti/kayitSunucusu");
const QString SOZLUK = QStringLiteral("baglanti/sozlukSunucusu");
const QString ANAHTAR = QStringLiteral("baglanti/yoneticiAnahtari");

// http ya da https, sunuculu, geçerli adres; değilse boş.
QUrl adres(const QString& metin)
{
    const QUrl url(metin, QUrl::StrictMode);
    const QString sema = url.scheme().toLower();
    if (!url.isValid() || url.host().isEmpty() || (sema != QLatin1String("http") && sema != QLatin1String("https")))
        return {};
    return url;
}

// Biçim kuralı (eski CMake denetimiyle aynı): 88 karakter, "B" ile başlar (0x04 öneki), tek "=" ile biter.
bool anahtarBicimi(const QString& anahtar)
{
    static const QRegularExpression KURAL(QStringLiteral("^B[A-P][A-Za-z0-9+/]+=$"));
    return anahtar.size() == ANAHTAR_BOYU && KURAL.match(anahtar).hasMatch();
}

OkumaSonucu hata(const QString& metin) { return {std::nullopt, metin}; }

// Adres alanını okur: geçerliyse adresi doldurur ve boş döner, değilse Türkçe hata metni.
QString adresAlani(const QJsonObject& o, QStringView alan, const QString& ad, QUrl& adresi)
{
    if (!o.contains(alan))
        return QStringLiteral("Bağlantı dosyası eksik: %1 adresi yok.").arg(ad);
    adresi = adres(o.value(alan).toString());
    if (adresi.isEmpty())
        return QStringLiteral("Bağlantı dosyasındaki %1 adresi geçersiz; http ya da https adresi olmalı.").arg(ad);
    return {};
}

} // namespace

OkumaSonucu coz(const QByteArray& json)
{
    QJsonParseError ayristirma{};
    const QJsonDocument belge = QJsonDocument::fromJson(json, &ayristirma);
    if (ayristirma.error != QJsonParseError::NoError || !belge.isObject())
        return hata(QStringLiteral("Bağlantı dosyası okunamadı: geçerli bir JSON dosyası değil."));
    const QJsonObject o = belge.object();
    if (o.value(u"tur") != QJsonValue(TUR))
        return hata(QStringLiteral("Bu dosya bir Okur bağlantı dosyası değil."));
    const QJsonValue surum = o.value(u"surum");
    if (!surum.isDouble() || surum.toDouble() != SURUM)
        return hata(QStringLiteral("Bağlantı dosyasının sürümü desteklenmiyor; sorumlundan yeni dosyayı iste."));

    QUrl kayit, sozluk;
    if (QString h = adresAlani(o, u"kayitSunucusu", QStringLiteral("kayıt sunucusu"), kayit); !h.isEmpty())
        return hata(h);
    if (QString h = adresAlani(o, u"sozlukSunucusu", QStringLiteral("sözlük sunucusu"), sozluk); !h.isEmpty())
        return hata(h);

    if (!o.contains(u"yoneticiAnahtari"))
        return hata(QStringLiteral("Bağlantı dosyası eksik: yönetici anahtarı yok."));
    const QString metin = o.value(u"yoneticiAnahtari").toString();
    if (!anahtarBicimi(metin) || !muhur::yoneticiNoktasiCoz(metin.toLatin1()))
        return hata(QStringLiteral("Bağlantı dosyasındaki yönetici anahtarı geçersiz."));

    return {Bilgi{kayit, sozluk, metin}, QString()};
}

OkumaSonucu oku(const QString& yol)
{
    QFile dosya(yol);
    if (yol.isEmpty() || QFileInfo(yol).isDir() || !dosya.open(QIODevice::ReadOnly))
        return hata(QStringLiteral("Bağlantı dosyası açılamadı."));
    // Boyu bilinmeyen (sıralı) dosyalar da sınırın bir baytı ötesine kadar okunur.
    const QByteArray icerik = dosya.read(AZAMI_BOYUT + 1);
    if (dosya.size() > AZAMI_BOYUT || icerik.size() > AZAMI_BOYUT)
        return hata(QStringLiteral("Bağlantı dosyası çok büyük; doğru dosyayı seçtiğinden emin ol."));
    return coz(icerik);
}

bool ayniSunucu(const QUrl& a, const QUrl& b)
{
    const auto kapi = [](const QUrl& u) {
        const QString sema = u.scheme().toLower();
        return u.port(sema == QLatin1String("https") ? 443 : sema == QLatin1String("http") ? 80 : -1);
    };
    const auto yol = [](const QUrl& u) {
        QString y = u.path();
        while (y.endsWith(u'/'))
            y.chop(1);
        return y;
    };
    return a.scheme().compare(b.scheme(), Qt::CaseInsensitive) == 0
           && a.host().compare(b.host(), Qt::CaseInsensitive) == 0 && kapi(a) == kapi(b) && yol(a) == yol(b);
}

void kaydet(QSettings& ayarlar, const Bilgi& bilgi)
{
    ayarlar.setValue(KAYIT, bilgi.kayitSunucusu.toString());
    ayarlar.setValue(SOZLUK, bilgi.sozlukSunucusu.toString());
    ayarlar.setValue(ANAHTAR, bilgi.yoneticiAnahtari);
}

std::optional<Bilgi> yukle(const QSettings& ayarlar)
{
    Bilgi b{adres(ayarlar.value(KAYIT).toString()), adres(ayarlar.value(SOZLUK).toString()),
            ayarlar.value(ANAHTAR).toString()};
    if (b.kayitSunucusu.isEmpty() || b.sozlukSunucusu.isEmpty() || !anahtarBicimi(b.yoneticiAnahtari))
        return std::nullopt;
    return b;
}

std::optional<Bilgi> etkin() { return yukle(*ayarDosyasi()); }

} // namespace kelam::baglantiDosyasi
