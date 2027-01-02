#pragma once

// Sözlük ad alanlarının uzak kayıt kuralları (Android esitleme/belge/SozlukAdAlanlari.kt dallarının birebir
// aktarımı). Masaüstünde sözlük verisi ayrı tablolarda değil Depo'nun kayit satırlarındadır: uygulama yalnız
// Depo::birlesikYaz ve Depo::kademeliSil ile yazar, giden'e hiçbir zaman yazmaz.
//
//   sozcuk        yerel yoksa eklenir; varsa taban = yerel bekliyorsa yerel, değilse uzak; ilkBakis min, sonBakis
//                 max, biri "dogrudan" ise tdvTur "dogrudan"; birleşik ≠ uzak → GeriGonder (birleşik belge
//                 birlesik.belge(uzak.doc) ile yazılır). Silme: yerel bekliyor ve yerel canlı → Yoksay; değilse
//                 sözcük ve (canlıysa) onu anan bakış/notlar kademeyle silinir.
//   sozcuk_bakis  yalnız ekleme: canlı kayıt varsa Yoksay; sozcuk ayrıştırılamazsa Yoksay; ebeveyn canlı değilse
//                 Beklet; silme uygulanır.
//   sozcuk_notu   LWW: yerel bekliyorsa Yoksay; sozcuk ayrıştırılamazsa Yoksay; ebeveyn canlı değilse Beklet;
//                 olusturma yoksa önceki kayıttakinden; silme uygulanır.
//   madde_acilis  G-sayaç: bozuk anahtar ve silme Yoksay; kendi payı max(yerel, uzak) her alan için, yerel büyük
//                 kalırsa GeriGonder; öbür cihazınki max saklanır (Uygulandi).
//   tdv_gizli     LWW: yerel bekliyorsa Yoksay; silme uygulanır.
//   kelime_rengi  tdv_gizli'nin aynısı; yazılışa bakılmış sözcük henüz yoksa da saklanır.
//   kelime_tekrar LWW: yerel bekliyorsa Yoksay; silme uygulanır. Sözcük henüz yoksa ya da silinmişse de saklanır. Damgadan dolan
//                 alanı yok: belge geldiği gibi yazılır.
//   kelime_solma  okunan günlerin kümesi: birleşir; birleşik ≠ uzak → GeriGonder. Bozuk belge Yoksay. Silme LWW: yerel bekliyorsa
//                 Yoksay. Yazılışa bakılmış sözcük henüz yoksa da saklanır.
//
// Saklanan belge her dalda normalleştirilmiştir (X::belgeden(uzak, uzak HLC ms).belge(uzak.doc)): eksik alanlar uzak
// kaydın damgasıyla yazılır, bilinmeyen alanlar kalır. birlesikYaz HLC'yi max(yerel, uzak) yaptığından eksik alan
// okunurken saklanan HLC'den varsayılanlansaydı yerel HLC'ye kayardı.
//
// Beklet (Android sync_bekleyen karşılığı): çocuk kayit'a ham yazılır ama ebeveyni canlı olmadıkça okuma modelinde
// görünmez ve dökülmez; ebeveyn gelince kendiliğinden görünür. GeriGonder: birleşik belge kayit'tadır, taze HLC'yle
// işaretlemek (Depo::yerelYaz) çağıranındır. Yalnız Depo'nun iş parçacığında, açık bir Depo işleminin içinde.

#include "cekirdek/depo/Depo.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QString>

#include <optional>

namespace kelam {

enum class SozlukSonucu { Uygulandi, GeriGonder, Beklet, Yoksay };

class SozlukAdAlanlari {
public:
    // kurulum: bu cihazın kurulum kimliği (durum.cihaz.kurulum); madde_acilis'te kendi payını tanır.
    SozlukAdAlanlari(Depo& depo, QString kurulum);

    // Açık Depo işleminin içinde. Sözlük dışı ad alanı → Yoksay. SQL hatasında DepoHatasi.
    [[nodiscard]] SozlukSonucu uygula(const UzakKayit& k, bool yerelBekliyor);
    // Bakış/not: belgesindeki sözcük anahtarının kaydı canlı mı (çocuğun kendisi silinmişse false). Başka ad
    // alanlarında ebeveyn gerekmez: true.
    bool ebeveyniCanli(const Kayit& cocuk) const;
    // K8 dökümü: silinmiş kayıt, öbür cihazın açılış payı ve ebeveyni canlı olmayan çocuk dökülmez.
    bool dokulur(const Kayit& k) const;
    // Silinmemiş bütün payların sayi toplamı (int sınırında doyar).
    int acilisToplami(const QString& site, const QString& maddeId) const;

private:
    SozlukSonucu sozcuk(const UzakKayit& k, bool yerelBekliyor);
    SozlukSonucu bakis(const UzakKayit& k);
    SozlukSonucu sozcukNotu(const UzakKayit& k, bool yerelBekliyor);
    SozlukSonucu acilis(const UzakKayit& k);
    SozlukSonucu gizli(const UzakKayit& k, bool yerelBekliyor);
    SozlukSonucu solma(const UzakKayit& k, bool yerelBekliyor);
    std::optional<Kayit> canli(const QString& ns, const QString& key) const;

    Depo& depo_;
    const QString kurulum_;
};

} // namespace kelam
