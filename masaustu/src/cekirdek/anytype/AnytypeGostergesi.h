#pragma once

// Anytype durum göstergesi (tasarım §7.11, P32): okuma ekranının üst çubuğu, Defter ve Ayarlar › Anytype aynı hesabı
// kullanır. Durum tek yerde, saf işlevle hesaplanır (gostergeHesapla); kısa eşitlemeyi gizleyen süzgeç (GostergeSuzgeci)
// saati dışarıdan alır.
//
// | Durum       | Simge                       | Başlık (erişilebilir ad)  |
// | Esitli      | yeşil tik                   | Anytype bağlı, eşitli     |
// | Esitleniyor | dönen eşitleme okları, soluk | Anytype eşitleniyor       |
// | Cevrimdisi  | üstü çizili bulut, soluk    | Anytype çevrimdışı        |
// | BagliDegil  | kırmızı ünlem               | Anytype bağlı değil       |
// |  (güncelle) | kırmızı ünlem               | Okur'u güncelle        |  sayfası daha yeni Okur'la yazılmış kitap (I3)
// |  (hata)     | kırmızı ünlem               | Anytype eşitlenemiyor     |  Anytype eşitlemesi hata veriyor (kapı 5, m2)
// |  (kaydetmez)| saat, soluk ("bekliyor")    | Anytype'a bu cihazdan kaydedilmiyor | kaydetmeyen kip (M-2, A2A-37)
// | Kurulmadi   | soluk artı                  | Anytype kurulmadı         |
//
// Çevrimdışı hata değildir: notlar cihazda durur, bağlanınca gider. Hata yalnız servis vazgeçtiyse (Hata) ya da "Kitaplar"
// alanı süresi içinde bulunamadıysa. Görünen alan bağlanamıyorsa (alan sorunu 2) çevrimdışıdır.

#include <QString>

#include <optional>

namespace kelam::anytype {

enum class Gosterge { Esitli, Esitleniyor, Cevrimdisi, BagliDegil, Kurulmadi };

struct GostergeGirdisi {
    bool kurulu = false;        // sırda ifade var (hesap bu cihazda kurulu)
    bool baslatiliyor = false;  // motor başlıyor, hesaba giriliyor
    bool calisiyor = false;     // Anytype'a bir iş yazılıyor
    bool hazir = false;         // hesap açık (Hazır ya da Eşitleniyor)
    bool hata = false;          // servis vazgeçti
    bool cevrimdisi = false;    // alanın eşitleme durumu "offline"
    int alanSorunu = 0;         // P30: 1 bulunamadı, 2 bulunamadı ve bağlanılamıyor
    bool alanBekleniyor = false;   // ilk aktarım ya da "Kitaplar" alanı bekleniyor
    int aktarimBiten = 0, aktarimToplam = 0;   // ilk aktarım (toplam 0: sürmüyor)
    bool aktarimKelime = false;   // süren aktarım kelimelerin (Aşama 2 Görev 8; kitaplarınkinden sonra)
    int bekleyen = 0;           // gönderilmeyi bekleyen değişiklik
    int bekleyenKelime = 0;     // kelime şemasını (alanın eşitlenmesini) bekleyen kelime işleri; `bekleyen`de sayılmaz (C-I2)
    int guncellemeBekleyen = 0; // sayfası daha yeni bir Okur'la yazılmış, işi bekletilen kitap (I3: "Okur'u güncelle")
    qint64 sonEsitleme = 0;     // son başarılı eşitleme (epoch ms; 0 yok)
    QString baskaCihaz;         // kaydetmeyen kip: Okur'un açık olduğu öbür cihaz (boş: bu cihaz kaydediyor)
    // Yazma kapısının kapalı olma nedeni (AnytypeServisi::yazmaKapisiDegisti): 0 açık, 1 çevrimdışı, 2 Anytype'ın bu açılıştaki
    // ilk eşitlemesi bitmedi, 3 Okur sunucusunun ilk çekmesi sürüyor, 4 Okur sunucusuna ulaşılamıyor. Kapı kapalıyken durum hiçbir
    // zaman Esitli değildir; 4 çevrimdışı simgesiyle, kendi başlığıyla ("Okur sunucusuyla eşitlenemiyor"; Y-m5) gösterilir. 5 (m2) Anytype
    // eşitleme hatası veriyor ("error"; depolama sınırı, uyumsuz ağ sürümü): BagliDegil, başlık "Anytype eşitlenemiyor".
    // 6: hesap döndü, Okur eşitlemesi kapalı.
    int kapiNedeni = 0;
};

Gosterge gostergeHesapla(const GostergeGirdisi& g);
// QML'in kullandığı ad: "esitli" | "esitleniyor" | "cevrimdisi" | "bagliDegil" | "kurulmadi".
QString gostergeAdi(Gosterge d);
// Kaydetmeyen kip (Okur öbür cihazda açık): orası kapanana dek hiçbir şey gönderilmez; bekleyen değişiklik ya da aktarım olsa da
// "eşitli", "gönderiliyor", "aktarılıyor" denmez. Başka bir neden (kapı, hata, açılış, alan) varsa o söylenir. Telefonla aynı
// kural ve sözler (A2A-37).
bool kaydetmiyor(Gosterge d, const GostergeGirdisi& g);
// Simgenin adı: gostergeAdi; kaydetmeyen kipte "bekliyor" (nötr saat; M-2).
QString gostergeAdi(Gosterge d, const GostergeGirdisi& g);
// Erişilebilir ad ve ipucu başlığı (tablodaki).
QString gostergeBasligi(Gosterge d);
// Duruma göre başlık: güncelleme gerekiyorsa (servis vazgeçmediyse) "Okur'u güncelle".
QString gostergeBasligi(Gosterge d, const GostergeGirdisi& g);
// İpucunun tek cümlesi: sade Türkçe, teknik söz yok. saat: sonEsitleme'nin yerel saati ("14:32"; boşsa söylenmez).
QString gostergeAciklamasi(Gosterge d, const GostergeGirdisi& g, const QString& saat);
// Simgenin üstündeki sayı (gönderilmeyi bekleyen değişiklik): gösterilen durum eşitleniyor, çevrimdışı ya da bağlı değilken
// bekleyen sayısı; eşitli ve kurulmadı iken 0 (sayı yok).
int gostergeSayisi(Gosterge d, const GostergeGirdisi& g);

// Eşitleme simgesi yalnız eşitleme GECIKME_MS'den uzun sürerse çıkar (her notta yanıp sönmesin), çıkınca en az EN_AZ_MS kalır.
// Öbür geçişler hemen. İlk durum (henüz hiçbir şey gösterilmedi) beklemeden gösterilir.
class GostergeSuzgeci {
public:
    static constexpr qint64 GECIKME_MS = 1500;
    static constexpr qint64 EN_AZ_MS = 800;

    // ham: o anki hesap; simdi: tekdüze saat (ms). Gösterilecek durumu döner.
    Gosterge ver(Gosterge ham, qint64 simdi);
    // Gösterilen ham durumdan farklıysa, durumun yeniden sorulacağı an (yoksa boş).
    std::optional<qint64> sonraki() const { return sonraki_; }
    // Süzgeç kapalı: ham durum hemen gösterilir (QML sınamaları ve ekran görüntüleri).
    void hemenAyarla(bool hemen) { hemen_ = hemen; }

private:
    std::optional<Gosterge> gosterilen_;
    bool hamEsitleniyor_ = false;
    qint64 hamBasi_ = 0;       // ham "eşitleniyor"un başladığı an
    qint64 gosterimBasi_ = 0;  // "eşitleniyor"un gösterilmeye başladığı an
    std::optional<qint64> sonraki_;
    bool hemen_ = false;
};

}  // namespace kelam::anytype
