#include "cekirdek/anytype/AnytypeGostergesi.h"

using namespace Qt::StringLiterals;

namespace kelam::anytype {

Gosterge gostergeHesapla(const GostergeGirdisi& g)
{
    if (!g.kurulu)
        return Gosterge::Kurulmadi;
    // Sayfası daha yeni bir Okur'la yazılmış kitabın işi bekletiliyor (I3): kullanıcı Okur'u güncellemeli; çevrimdışı örtmez.
    // m2: Anytype'ın eşitlemesi hata veriyor (kapı 5; depolama sınırı, uyumsuz ağ sürümü): "eşitleniyor" denmez.
    if (g.hata || g.alanSorunu == 1 || (g.hazir && g.guncellemeBekleyen > 0) || g.kapiNedeni == 5 || g.kapiNedeni == 6)
        return Gosterge::BagliDegil;
    if (g.cevrimdisi || g.alanSorunu == 2 || g.kapiNedeni == 1 || g.kapiNedeni == 4)
        return Gosterge::Cevrimdisi;   // hata değil: notlar cihazda, bağlanınca (sunucuya ulaşılınca) gider
    // Yazma kapısı kapalıyken (Anytype'ın ya da Okur'un ilk eşitlemesi) bekleyen olmasa da "eşitleniyor": eşitli denmez.
    if (!g.hazir || g.baslatiliyor || g.calisiyor || g.alanBekleniyor || g.aktarimToplam > 0 || g.bekleyen > 0
        || g.bekleyenKelime > 0 || g.kapiNedeni != 0)
        return Gosterge::Esitleniyor;
    return Gosterge::Esitli;
}

QString gostergeAdi(Gosterge d)
{
    switch (d) {
    case Gosterge::Esitli: return u"esitli"_s;
    case Gosterge::Esitleniyor: return u"esitleniyor"_s;
    case Gosterge::Cevrimdisi: return u"cevrimdisi"_s;
    case Gosterge::BagliDegil: return u"bagliDegil"_s;
    case Gosterge::Kurulmadi: break;
    }
    return u"kurulmadi"_s;
}

bool kaydetmiyor(Gosterge d, const GostergeGirdisi& g)
{
    return !g.baskaCihaz.isEmpty()
        && (d == Gosterge::Esitli
            || (d == Gosterge::Esitleniyor && g.kapiNedeni == 0 && g.hazir && !g.baslatiliyor && !g.alanBekleniyor));
}

QString gostergeAdi(Gosterge d, const GostergeGirdisi& g)
{
    // M-2: kaydetmeyen kipte (Okur öbür cihazda açık) yeşil tik "eşitli" demez: nötr saat (bekliyor).
    if (kaydetmiyor(d, g))
        return u"bekliyor"_s;
    return gostergeAdi(d);
}

// m2: Anytype'ın eşitlemesi hata veriyor (kapı 5); servis vazgeçmediyse, alan sorunu ve güncelleme yoksa.
static bool anytypeHatasi(Gosterge d, const GostergeGirdisi& g)
{
    return d == Gosterge::BagliDegil && !g.hata && g.alanSorunu != 1 && g.guncellemeBekleyen <= 0 && g.kapiNedeni == 5;
}

// Hesap bu bilgisayara döndü, Okur eşitlemesi kapalı (kapı 6): kayıtları inmeden Anytype'a yazılmaz; kullanıcı açmalı.
static bool okurKapali(Gosterge d, const GostergeGirdisi& g)
{
    return d == Gosterge::BagliDegil && !g.hata && g.alanSorunu != 1 && g.guncellemeBekleyen <= 0 && g.kapiNedeni == 6;
}

QString gostergeBasligi(Gosterge d)
{
    switch (d) {
    case Gosterge::Esitli: return u"Anytype bağlı, eşitli"_s;
    case Gosterge::Esitleniyor: return u"Anytype eşitleniyor"_s;
    case Gosterge::Cevrimdisi: return u"Anytype çevrimdışı"_s;
    case Gosterge::BagliDegil: return u"Anytype bağlı değil"_s;
    case Gosterge::Kurulmadi: break;
    }
    return u"Anytype kurulmadı"_s;
}

// Çevrimdışı simgesi Anytype'ın değil Okur sunucusunun ulaşılamazlığı için (kapı 4; Anytype'ın kendisi bağlı).
static bool sunucuYok(Gosterge d, const GostergeGirdisi& g)
{
    return d == Gosterge::Cevrimdisi && g.kapiNedeni == 4 && !g.cevrimdisi && g.alanSorunu != 2;
}

QString gostergeBasligi(Gosterge d, const GostergeGirdisi& g)
{
    if (d == Gosterge::BagliDegil && !g.hata && g.alanSorunu != 1 && g.guncellemeBekleyen > 0)
        return u"Okur'u güncelle"_s;
    if (sunucuYok(d, g))
        return u"Okur sunucusuyla eşitlenemiyor"_s;
    if (anytypeHatasi(d, g))
        return u"Anytype eşitlenemiyor"_s;
    if (okurKapali(d, g))
        return u"Okur eşitlemesi kapalı"_s;
    if (kaydetmiyor(d, g))
        return u"Anytype'a bu cihazdan kaydedilmiyor"_s;
    return gostergeBasligi(d);
}

QString gostergeAciklamasi(Gosterge d, const GostergeGirdisi& g, const QString& saat)
{
    const int bekleyen = g.bekleyen + g.bekleyenKelime;
    if (kaydetmiyor(d, g))
        return bekleyen > 0
            ? u"%1 değişiklik bekliyor; Okur %2 cihazında kapanınca gönderilecek."_s.arg(QString::number(bekleyen), g.baskaCihaz)
            : u"Okur şu an %1 cihazında açık; bu cihaz kaydetmiyor."_s.arg(g.baskaCihaz);
    switch (d) {
    case Gosterge::Esitli:
        if (!saat.isEmpty())
            return u"Son eşitleme %1; bekleyen değişiklik yok."_s.arg(saat);
        return u"Notların ve okudukların Anytype'ta."_s;
    case Gosterge::Esitleniyor:
        if (g.aktarimToplam > 0)
            return (g.aktarimKelime ? u"Kelimelerin Anytype'a aktarılıyor: %1/%2."_s : u"Kitapların Anytype'a aktarılıyor: %1/%2."_s)
                .arg(g.aktarimBiten)
                .arg(g.aktarimToplam);
        if (g.alanBekleniyor)
            return u"Hesabın bu cihaza iniyor; biraz sürebilir."_s;
        if (!g.hazir || g.baslatiliyor)
            return u"Anytype açılıyor."_s;
        // Yazma kapısı kapalı: neden ve bekleyen sayı (A2-31 R1). Açıklama başlığı yinelemez, sayıyla başlar (M-6).
        if (g.kapiNedeni == 2)
            return bekleyen > 0 ? u"%1 değişiklik bekliyor; Anytype eşitlenince gönderilecek."_s.arg(bekleyen)
                                  : u"Bu cihazdaki eşitleme bitince değişikliklerin gönderilir."_s;
        if (g.kapiNedeni == 3)
            return bekleyen > 0 ? u"%1 değişiklik bekliyor; Okur eşitlenince gönderilecek."_s.arg(bekleyen)
                                  : u"Okur eşitleniyor; bitince değişikliklerin Anytype'a gönderilir."_s;
        if (g.bekleyen > 0)
            return u"%1 değişiklik gönderiliyor."_s.arg(g.bekleyen);
        // Yalnız kelime şemasını bekleyen kelimeler: alan eşitlenince giderler (C-I2).
        if (g.bekleyenKelime > 0)
            return u"%1 değişiklik bekliyor; Anytype eşitlenince gönderilecek."_s.arg(g.bekleyenKelime);
        return u"Değişikliklerin gönderiliyor."_s;
    case Gosterge::Cevrimdisi:
        if (sunucuYok(d, g))
            return bekleyen > 0
                ? u"%1 değişiklik bekliyor; Okur sunucusuyla eşitlenince Anytype'a gönderilecek."_s.arg(bekleyen)
                : u"Değişikliklerin Okur sunucusuyla eşitlenince Anytype'a gönderilir."_s;
        if (bekleyen > 0)
            return u"%1 değişiklik bekliyor; bağlanınca gönderilecek."_s.arg(bekleyen);
        return u"Notların bu cihazda duruyor, bağlanınca gönderilecek."_s;
    case Gosterge::BagliDegil:
        if (!g.hata && g.alanSorunu != 1 && g.guncellemeBekleyen > 0)
            return u"Bir kitabın Anytype sayfası Okur'un daha yeni bir sürümüyle yazılmış; o kitap için Okur'u güncelle."_s;
        if (g.alanSorunu == 1)
            return u"Anytype'ta Kitaplar bulunamadı; Ayarlar'dan bakabilirsin."_s;
        if (okurKapali(d, g))
            return bekleyen > 0
                ? u"%1 değişiklik bekliyor; Ayarlar › Eşitleme'den açınca Anytype sürer."_s.arg(bekleyen)
                : u"Anytype'taki vurguların korunsun diye bekleniyor; Ayarlar › Eşitleme'den açınca sürer."_s;
        if (anytypeHatasi(d, g))
            return bekleyen > 0
                ? u"%1 değişiklik bu cihazda bekliyor; Anytype'ın eşitleme sorunu çözülünce gönderilecek."_s.arg(bekleyen)
                : u"Değişikliklerin bu cihazda duruyor; Anytype'ın eşitleme sorunu çözülünce gönderilir."_s;
        if (bekleyen > 0)
            return u"%1 değişiklik bu cihazda bekliyor; Ayarlar'dan yeniden deneyebilirsin."_s.arg(bekleyen);
        return u"Notların bu cihazda duruyor; Ayarlar'dan yeniden deneyebilirsin."_s;
    case Gosterge::Kurulmadi:
        break;
    }
    return u"Notlarını Anytype'ta da tutmak için Ayarlar'dan kurabilirsin."_s;
}

int gostergeSayisi(Gosterge d, const GostergeGirdisi& g)
{
    const int bekleyen = g.bekleyen + g.bekleyenKelime;
    if (!g.kurulu || bekleyen <= 0)
        return 0;
    return d == Gosterge::Esitleniyor || d == Gosterge::Cevrimdisi || d == Gosterge::BagliDegil ? bekleyen : 0;
}

Gosterge GostergeSuzgeci::ver(Gosterge ham, qint64 simdi)
{
    sonraki_.reset();
    const bool esitleniyor = ham == Gosterge::Esitleniyor;
    if (esitleniyor && !hamEsitleniyor_)
        hamBasi_ = simdi;
    hamEsitleniyor_ = esitleniyor;
    const auto goster = [&](Gosterge d) {
        if (d == Gosterge::Esitleniyor && gosterilen_ != Gosterge::Esitleniyor)
            gosterimBasi_ = simdi;
        gosterilen_ = d;
        return d;
    };
    if (hemen_ || !gosterilen_)
        return goster(ham);
    if (*gosterilen_ == Gosterge::Esitleniyor) {
        if (esitleniyor)
            return ham;
        if (simdi - gosterimBasi_ < EN_AZ_MS) {
            sonraki_ = gosterimBasi_ + EN_AZ_MS;
            return Gosterge::Esitleniyor;
        }
        return goster(ham);
    }
    if (esitleniyor && simdi - hamBasi_ < GECIKME_MS) {
        sonraki_ = hamBasi_ + GECIKME_MS;
        return *gosterilen_;
    }
    return goster(ham);
}

}  // namespace kelam::anytype
