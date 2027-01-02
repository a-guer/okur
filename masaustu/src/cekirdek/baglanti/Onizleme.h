#pragma once

// Önizleme sonucunun (sözleşme sürüm 1, tasarım eki §6.2) istemci modeli ve akışın saf kuralları: ayrıştırma, hata
// eşlemesi (§11), resim adresi çözümü (§5.1/§6.2), resim boyut kuralı (Karar B21), paket adı. Android
// `Onizleme.kt` / `BaglantiAkisi` companion'ı ile aynı kurallar (Ruling B25).

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUrl>

#include <optional>

namespace kelam {
class KitapHatasi;
}

namespace kelam::baglanti {

// sinirlar.json › degerler (AdresDenetimi.h'dekilere ek olarak akışın kullandıkları).
inline constexpr int ONIZLEME_SURESI_MS = 90000;
inline constexpr qint64 PAKET_AZAMI = 70LL * 1024 * 1024;
inline constexpr qint64 PIKSEL_AZAMI = 40'000'000;
inline constexpr int KENAR_AZAMI = 16384;
inline constexpr int SUS_KENAR = 8;
inline constexpr qint64 ONIZLEME_HTML_MAX = 5LL * 1024 * 1024;

struct Parca {
    enum Durum { Normal, Cikarildi, Guncelleniyor, GuncellenemediDuz };
    QString kimlik, tur, md;   // tur Markdown kipinin yanıtında yoktur (ilk önizlemedeki kalır)
    QJsonArray bloklar;
    bool listeBas = false, listeSon = false;   // Ruling B12 (yalnız sunucu hesaplar)
    Durum durum = Normal;
};

struct ResimKaydi {
    QString kimlik, kaynak, alt;   // kaynak: HTML'deki ham değer (istemci çözer)
};

struct OnizlemeSonucu {
    QString baslik, yazar, taban;   // taban: <base href>'in ham değeri ya da boş
    QList<Parca> parcalar;
    QList<ResimKaydi> resimler;
};

// Bilinmeyen alan yok sayılır; sürüm 1 değilse, zorunlu alan eksik ya da türü yanlışsa
// KitapHatasi("onizleme_hazirlanamadi", ONIZLEME_HAZIRLANAMADI).
OnizlemeSonucu onizlemeAyristir(const QJsonObject& json);
// Markdown kipinin yanıtındaki parçalar (her biri md, bayraklar, bloklar; tur boş).
QList<Parca> mdYanitiAyristir(const QJsonObject& json);

// Önizleme ucunun hatası → kullanıcı metni (§11). ilkIstek: POST /onizleme (eski sunucuda 404 →
// ONIZLEME_DESTEKLENMIYOR); yoklamada 404 işin düştüğünü söyler (ONIZLEME_HAZIRLANAMADI). Bilinmeyen kod →
// KitapHatasi'nın kendi metni (kitapHataMetni).
QString onizlemeHataMetni(const KitapHatasi& hata, bool ilkIstek);

// Ham adresin yetki bölümünde `@`, `\` ya da `%5C` var mı (göreli yolda false). Kullanıcı girdisine ve resim
// kaynağına uygulanır (QUrl `\`'yi ve boş kullanıcı adını sessizce düzeltebilir).
bool hamYetkiGecersiz(const QString& adres);

// Resmin indirileceği adres: taban sayfanın son adresine, kaynak ona göre çözülür; adres kuralından (§5.1) geçmeyen
// (https değil, yerel/IP, kapı, kullanıcı bilgisi, çözülemeyen) nullopt, yani "alınamadı".
std::optional<QUrl> resimAdresi(const QUrl& sayfa, const QString& taban, const QString& kaynak);

// Sunucunun resim kimliği deseni `r[0-9]{1,6}` (dosya adı olarak yalnız bu kullanılır).
bool resimKimligiGecerli(const QString& kimlik);

// Karar B21: genişlik × yükseklik ≤ PIKSEL_AZAMI, uzun kenar ≤ KENAR_AZAMI, kısa kenar ≥ SUS_KENAR (süs resmi değil).
bool resimBoyutuUygun(int genislik, int yukseklik);

// `<başlık>.textpack`: görünmez karakter yok, `/` ve `\` → `_`, boşluklar teke iner, baştaki noktalar atılır; boşsa
// `Adsız yazı`; 200 bayt / 120 karakterle sınırlı (Android `paketAdi` + `kitapDosyaAdi`).
QString paketAdi(const QString& baslik);

// Önizleme kimliği deseni `o[A-Za-z0-9_-]{22}` (sunucunun KIMLIK_DESENI).
bool onizlemeKimligiGecerli(const QString& kimlik);

// Bağlantı işlerinin kökü: <önbellek>/baglanti.
QString geciciKok();
// Geçici paketi bırakır: yol tam olarak <kok>/<iş>/<ad> ise (cleanPath ile karşılaştırılır) iş klasörü bütünüyle,
// değilse yalnız dosyanın kendisi silinir (KitapServisi ve KitapVekili aynı kuralla).
void geciciPaketiSil(const QString& yol, const QString& kok = geciciKok());

} // namespace kelam::baglanti
