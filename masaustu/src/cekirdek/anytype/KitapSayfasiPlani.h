#pragma once

// Kitap sayfasının yapısını Okur'un verisinden hesaplayan SAF planlayıcı (tasarım §6.1, §6.2, §7.2, §7.3).
// Motorsuzdur, G/Ç yapmaz: okunan bölümleri not alınan sayfaların sonunda böler, okunmayan aralığı tek gri satır yapar.
// Plan her seferinde baştan hesaplanır; bu yüzden yeni not bölümü böler (§7.2), silinen not iki bölümü birleştirir (§7.3).
// Konum = (bölüm sırası, Bolum::metin içinde UTF-16 ofseti).
//
// Uzun okunmuş aralık (ruling P12) kitap boyunca SABİT kesim noktalarında (yaklaşık her TOGGLE_BLOK_SINIRI blokta bir
// paragraf başı; okumaya ve notlara bağlı değil) birden çok bölüme ayrılır; sonrakilerin başlığı " (devam)". Böylece
// bir toggle en çok ~400 blok taşır: bir notun bölmesi en çok ~200 blok taşıtır, okuma ilerleyince önceki parçalar
// değişmez.

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace kelam::anytype {

// Bir toggle'ın en çok taşıdığı kitap metni bloğu (yukarıdaki bölünme kuralı).
inline constexpr int TOGGLE_BLOK_SINIRI = 400;

// Planın (bölme kuralının) sürümü: kural değişince artırılır; Anytype'ta sayfası olan her kitap bir kez yeniden yazılır
// (AnytypeEsitleyici::PLAN_SURUMU). 1: cümle sonundan bölme; 2: notun sayfasının sonundan bölme (P29); 3: okuma günlüğü ve
// okuma özellikleri (Aşama 3: her kitabın sayfasına 📖 günlüğü ve özellikler bir kez yazılsın).
inline constexpr int PLAN_SURUMU = 3;

// Numarasız metinde (basılı sayfası olmayan kitap) not sayfasının en az boyu, UTF-16 birimi.
inline constexpr int NUMARASIZ_SAYFA_BOYU = 1500;

// Not sayfası (ruling P29): kitap bölmesinin ve "tek not gibi akan" notların birimi, her cihazda aynı. Bölüm metninde
// [bas, son) aralığı: basılı sayfa (ardışık aynı numara tek sayfa); numarasız metinde NUMARASIZ_SAYFA_BOYU'nu dolduran
// paragrafın sonuna kadar olan sabit parça (baştan ölçülür). `son`, sonraki sayfanın ilk bloğunun başıdır: aradaki boşluk
// ve sayfanın dipnotları sayfaya aittir. Bölüm sınırını aşmaz; `ofset` metne kırpılır.
struct NotSayfasi {
    int bas = 0, son = 0;
    bool operator==(const NotSayfasi&) const = default;
};
NotSayfasi notSayfasi(const kelam::Bolum& bolum, int ofset);
// Notun sayfası: vurgusuz notta (IsaretRenkleri.h) not noktasının, vurgu notunda vurgunun başının düştüğü sayfa.
NotSayfasi notSayfasi(const kelam::Bolum& bolum, const kelam::Isaret& isaret);

// Yeni vurgunun kendiliğinden rengi (§7.10): `bas`ın sayfasında (notSayfasi) başlayan işaretlerle siradakiRenkYuvasi.
// `bolumIsaretleri` yalnız bu bölümün işaretleri olmalı (ofsetleri bu metinde; süzülmez). Araya sayfa girince
// renkler yuva 0'dan yeniden başlar.
int vurguRenkYuvasi(const kelam::Bolum& bolum, const QList<kelam::Isaret>& bolumIsaretleri, int bas);

// Bir notun düştüğü nokta: seçimin sonu, bittiği cümlenin sonuna genişletilmiş.
struct NotNoktasi {
    QString anahtar;   // not kaydının syncId'si
    int bolum = 0;
    int ofset = 0;     // Bolum::metin içinde UTF-16 konumu
    bool operator==(const NotNoktasi&) const = default;
};

// `ofset`'ten itibaren ilk cümle sonunun (`.` `!` `?` `…` `؟` `۔`, ardından gelen kapanış tırnak/parantezleri ve dipnot
// işaretleri dahil) sonrasındaki konum. `ofset` bir cümlenin tam sonundaysa (öncesinde bitiren noktalama varsa) yerinde
// kalır. Blok (paragraf) sonunda durur. Dipnot metnine düşen konum, dipnotun bağlı olduğu bloğun sonuna taşınır.
int cumleSonu(const kelam::Bolum& bolum, int ofset);

// Seçimsiz sayfa notunun ("Sayfaya not", tasarım 2026-12-24 N4) aralığı: ekranda görünen [ekranBas, ekranSon) içinde biten son
// cümle, görünen kısmıyla (sondaki tırnak ve dipnot işaretleri dahil, baştaki boşluk hariç). Biten cümle yoksa son bloğun
// görünen yazısı; yazı yoksa (yalnız resim, süs) boş. Dipnot blokları sayılmaz. Android sayfaNotuAraligi ile aynı.
std::optional<std::pair<int, int>> sayfaNotuAraligi(const kelam::Bolum& bolum, int ekranBas, int ekranSon);

// İşaretin not noktası; bölüm geçersizse bölüm sınırına kırpılır.
NotNoktasi notNoktasi(const kelam::Isaret& isaret, const kelam::Bolum& bolum);

// Toggle başlığındaki bölüm adı: `ilk`–`son` (dahil) aralığının kısa adı ("Üçüncü Söz" → "3. Söz", 1–3 → "2.–4. Söz").
// Sıralar geçerli olmalı (0 ≤ ilk ≤ son < bolumler.size()). Okuma günlüğü de günün uçlarını bununla adlandırır (i, i).
QString bolumAraligi(const QList<kelam::Bolum>& bolumler, int ilk, int son);

// Kitaptan kesilmiş sözün gösterimi: `“söz…”`. Sondaki nokta, virgül gibi işaretler düşer (kısaltma yanlarına binmesin);
// soru ve ünlem kalır.
QString kesilmisAlinti(const QString& soz);

struct PlanBolumu {
    enum Tur { Metin, Okunmadi };
    Tur tur = Metin;
    int basBolum = 0, basOfset = 0;   // [bas, son): Okunmadi için bölüm aralığı (ofsetler 0 ve son bölümün uzunluğu)
    int sonBolum = 0, sonOfset = 0;
    QStringList notlar;               // bittiği sayfanın `not` anahtarları, sayfaNotSirasi sırasıyla (IsaretPlani.h, §7.10):
                                      // vurgusuzlar oluşturma sırasıyla, sonra vurgu notları metindeki yerine göre
    QString baslik;
};

struct KitapSayfasiPlani {
    QList<PlanBolumu> bolumler;
    QList<kelam::YerImi> yerImleri;        // kitabın yer imleri, kitapta sıralı
    QList<kelam::Isaret> vurguIsaretleri;  // vurgu/altı çizgi işaretleri (notlular dahil)

    // Bölüm metni içindeki vurgular (bas'a göre sıralı): vurgu → arka plan rengi, altı çizgi → altiCizili.
    QList<VurguAraligi> vurgular(int bolum) const;
    // Aynısı, vurguIsaretleri'nin sırasıyla (IsaretOzeti: yeniden eskiye): Defter'in metni üst üste binenlerde en yeniyi
    // üstte çizer (BolumHtml).
    QList<VurguAraligi> vurgularYenidenEskiye(int bolum) const;
};

KitapSayfasiPlani planla(const kelam::KitapBilgisi& kitap, const QList<kelam::Bolum>& tumBolumler,
                         const QSet<int>& okunan, const QList<kelam::Isaret>& isaretler,
                         const QList<kelam::YerImi>& yerImleri);

// Bir `Metin` bölümünün kitap metni: kapsadığı bölüm metinlerinin [bas, son) dilimleri art arda. Okunmadı için boş.
QString planMetni(const PlanBolumu& bolum, const QList<kelam::Bolum>& tumBolumler);

} // namespace kelam::anytype
