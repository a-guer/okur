#pragma once

// Bağlantı dosyası (okur-baglanti.json): kayıt/eşitleme sunucusu, sözlük sunucusu ve Orman Takip yöneticisinin açık
// anahtarı. Bu değerler koda gömülmez; kullanıcı dosyayı Ayarlar'dan içe aktarır, uygulama ayar deposunda
// (AyarDosyasi) baglanti/* anahtarlarıyla saklar. Biçim (JSON, UTF-8), tam olarak:
//   {"tur":"okur-baglanti","surum":1,"kayitSunucusu":"http://…/","sozlukSunucusu":"http://…","yoneticiAnahtari":"B…="}
// Bilinmeyen alanlar yok sayılır (ileride eklenecek alanlar eski sürümü bozmaz); Okur Sunum'un dosyasındaki
// (okur-sunum-baglanti.json) "sunum_anahtari" da öyle: onu yalnız Sunum okur (SunumKurulumu::baglantiIceAktar). Adresler http ya da https ve
// sunuculu; anahtar 88 karakter, ^B[A-P][A-Za-z0-9+/]+=$ ve eğri üstünde (muhur::yoneticiNoktasiCoz). Öncelik her
// yerde: ortam değişkeni > bu dosya > hiçbiri (varsayilanSunucu, SozlukIstemci::varsayilanAdres,
// muhur::yoneticiNoktasi).

#include <QString>
#include <QUrl>

#include <optional>

class QByteArray;
class QSettings;

namespace kelam::baglantiDosyasi {

struct Bilgi {
    QUrl kayitSunucusu;
    QUrl sozlukSunucusu;
    QString yoneticiAnahtari;   // 65 baytlık P-256 noktasının base64'ü (88 karakter)

    friend bool operator==(const Bilgi&, const Bilgi&) = default;
};

struct OkumaSonucu {
    std::optional<Bilgi> bilgi;
    QString hata;   // bilgi yoksa dolu: kullanıcıya gösterilecek Türkçe cümle
};

// İçe aktarılacak dosyanın en büyük boyu. Gerçek dosya birkaç yüz bayttır; daha büyüğü yanlış seçilmiş bir dosyadır
// (okunmadan reddedilir).
inline constexpr qint64 AZAMI_BOYUT = 64 * 1024;

// Dosya içeriğini çözer ve doğrular. Bir alan eksik ya da hatalıysa bilgi yoktur (hiçbiri kısmen kabul edilmez);
// bilinmeyen alanlar yok sayılır.
OkumaSonucu coz(const QByteArray& json);
// Yerel dosyayı okur ve çözer (coz). Açılamazsa ya da AZAMI_BOYUT'tan büyükse Türkçe hatayla bilgi yoktur.
OkumaSonucu oku(const QString& yol);
// İki adres aynı sunucu mu: şema, sunucu adı (büyük/küçük harf duyarsız), kapı (yazılmamışsa şemanınki) ve sondaki
// eğik çizgileri atılmış yol. İçe aktarılan kayıt sunucusu hesabın bağlandığından farklı mı diye bakılır.
bool ayniSunucu(const QUrl& a, const QUrl& b);
// Üç değeri birlikte yazar (baglanti/kayitSunucusu, baglanti/sozlukSunucusu, baglanti/yoneticiAnahtari); öncekinin
// üstüne yazar.
void kaydet(QSettings& ayarlar, const Bilgi& bilgi);
// Saklanan bağlantı; biri eksik ya da biçimi bozuksa (elle düzenlenmiş dosya) nullopt. Anahtarın eğri denetimi
// muhur::yoneticiNoktasi'ndadır.
std::optional<Bilgi> yukle(const QSettings& ayarlar);
// Uygulamanın ayar deposundaki (ayarDosyasi(): KELAM_AYAR_DOSYASI'na saygılı) bağlantı. Her çağrıda okunur: içe
// aktarma hemen görülür.
std::optional<Bilgi> etkin();

} // namespace kelam::baglantiDosyasi
