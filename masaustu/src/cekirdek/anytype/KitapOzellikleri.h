#pragma once

// Kitap sayfasının özelliklerini (İlerleme, tarihler, sayılar, Durum) ve bitirmeleri hesaplayan SAF hesaplayıcı (Aşama 3
// Ek §4.2, §4.3; ruling A3-1: K3, K4, K15, K16). G/Ç yapmaz: girdiyi SayfaYazici (Görev 5) Okur'un verisinden ve sayfanın
// eşleme kaydından kurar.
//
// Bitirme (§4.3): "bu okuma" = `son`'u son bitirmeden büyük `okunan_bolum` kayıtları (bitirme yoksa hepsi). Bu okumadaki
// bölümlerin metin uzunluğu (UTF-16, Bolum::metin.size()) kitabın bütün uzunluğunun en az BITIRME_ORANI'sı ise kitap
// bitmiştir; anı sayılan kayıtların en büyük `son`'u, bölümü o kaydın bölümü (eşiği geçen bölüm). Bitirmeler yalnız eşleme kaydında tutulur: kayıt bozulup boş
// başlarsa bitirme yeniden hesaplanır, tarih en son `son`'a kayabilir, okuma sayısı 1'e inebilir (K16).
//
// Tarihler kisa_tarih::rfc3339 (RFC 3339 UTC, saniyeye kesilmiş). `okur_durum` buradan hep döner; okuma şeması hazır
// değilken yazmamak çağıranın işidir (C8, Görev 5).

#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Modeller.h"
#include "cekirdek/okuma/KitapDurumu.h"

#include <QJsonObject>
#include <QList>

#include <optional>

namespace kelam::anytype {

inline constexpr double BITIRME_ORANI = 0.9;
inline constexpr qint64 BITIRME_BIRLESME_MS = 86'400'000;   // bundan yakın iki bitirme tek bitirmedir
inline constexpr double DURUM_ORANI = 0.1;                  // son bitirmeden sonra bu oranın altında yeniden okunduysa "Bitti"

// Bir `okunan_bolum` kaydı (OkunanBolumler.h): bölüm sırası, ilk ve son okunma anı (ms).
struct OkunanBolumKaydi {
    int bolum = 0;
    qint64 ilk = 0, son = 0;
    bool operator==(const OkunanBolumKaydi&) const = default;
};

// Bu okumanın oranı: `son > sonBitirme` olan (sonBitirme yoksa bütün) kayıtların bölüm uzunlukları toplamı / bütün
// uzunluklar. Aralık dışı bölüm sayılmaz, aynı bölümün birden çok kaydı bir kez sayılır; toplam 0 → 0.
double buOkumadaOran(const QList<int>& bolumUzunluklari, const QList<OkunanBolumKaydi>& okunan,
    std::optional<qint64> sonBitirme);

// Oran ≥ BITIRME_ORANI ise anı sayılan kayıtların en büyük `son`'u, bölümü o kaydın bölümü (eşiği geçiren bölüm; eşit
// `son`'da büyük sıra); an son (en büyük) bitirmeden BITIRME_BIRLESME_MS'den az sonraysa yok.
std::optional<Bitirme> yeniBitirme(const QList<int>& bolumUzunluklari, const QList<OkunanBolumKaydi>& okunan,
    const QList<Bitirme>& bitirmeler);

// An artan, eşit anda bölüm azalan sıraya dizer (yeniBitirme'nin eşitlik kuralı: büyük sıra; bilinen bölüm −1'den önce);
// son kalandan BITIRME_BIRLESME_MS'den az sonra olan düşer (iki bitirmenin erkeni, bölümüyle kalır).
QList<Bitirme> bitirmeleriBirlestir(QList<Bitirme> bitirmeler);

// Defter'de görünen not sayısı: notlu işaretlerden vurgusuzlar (IsaretRenkleri.h: bölüm notu, NOT_RENGI, paletsiz renk)
// (bölüm, notSayfasi) başına bir — Defter'in gruplaması (DefterModeli::grupAdi); bölümü `bolumler` dışında olan vurgusuz
// not tek başına bir; notlu palet vurgusu ve altı çizgi birer.
int notSayisi(const QList<kelam::Isaret>& isaretler, const QList<kelam::Bolum>& bolumler);

// Vurgu sayısı (K15): altı çizili ya da metni boyayan (!metinBoyanmaz: bölüm notu ve tam NOT_RENGI değil) işaret; paletsiz
// eski renk metni boyadığı için sayılır; notlu vurgu dahil.
int vurguSayisi(const QList<kelam::Isaret>& isaretler);

struct OzellikGirdisi {
    QList<int> bolumUzunluklari;
    QList<OkunanBolumKaydi> okunan;
    QList<Bitirme> bitirmeler;   // eşleme kaydındaki
    GunlukKatkilari katkilar;   // birleşik (yerel + kayıttaki)
    kelam::KitapDurumu kitap;
    int notSayisi = 0, vurguSayisi = 0, yerImiSayisi = 0, kelimeSayisi = 0;
    bool kelimeSayisiBilinmiyor = false;   // sözlük okunamadı (K4, A2-25): okur_kelime_sayisi yazılmaz
    QJsonObject oncekiDegerler;            // kayıttaki "p" (Okur'un son yazdığı değerler)
};

struct KitapOzellikSonucu {
    QJsonObject ozellikler;
    QList<Bitirme> bitirmeler;   // birleşik, sıralı; kayda yazılır
};

// Ek §4.2 değerleri: okur_ilerleme = round(float(ilerleme) × 100) 0–100'e kırpılır (sayı değilse 0; oran önce 32 bit
// float'a indirilir, A3-14: telefon Float saklar); okur_baslama = en erken
// (sure > 0 katkının basZaman'ı, okunan.ilk, önceki okur_baslama); okur_son_okuma = en geç (kitap.sonOkuma, katkıların
// sonZaman'ı, önceki okur_son_okuma) — 0 ve altı an kaynak değildir, kaynak yoksa anahtar yok; okur_bitirme = son bitirme
// (yoksa yok); okur_okuma_sayisi = bitirme sayısı; okur_favori; okur_not_sayisi, okur_vurgu_sayisi, okur_yer_imi_sayisi,
// okur_kelime_sayisi (bilinmiyorsa yok); okur_durum = son bitirme B var ve (B'den sonraki oran ≥ BITIRME_ORANI — 24 saat
// birleşmesiyle düşmüş tam okuma, A3-7 — ya da B'den sonra son'u ilerleyen ve ilk'i B'den büyük olmayan, bölümü B'nin
// bölümü olmayan kayıtların oranı < DURUM_ORANI — ilk kez B'den sonra okunan bitirme kuyruğu da eşiği geçen bölümün
// devamı da yeniden okuma sayılmaz, A3-6 ve Görev 4) → "Bitti", değilse "Okunuyor".
// Bitirmeler = bitirmeleriBirlestir(kayıttakiler + yeniBitirme).
KitapOzellikSonucu kitapOzellikleri(const OzellikGirdisi& girdi);

}  // namespace kelam::anytype
