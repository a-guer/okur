#pragma once

// Kotlin: forest3d/nature/IslandDesert.kt. Bir adanın çöl yanı, kendi koordinatında kutusu üstünde ızgara olarak,
// kuruluk maskesinin texel boyunda: 0 çimen .. 1 kum. Çölün kararlaştırıldığı tek yer; sahnenin maskesi ve giydirme
// (colYargisi) ikisi de onu okur.
//
// Her texel yukarıdan görülen zeminin seviyesine aittir. O seviyenin kurumuş ağaçları kumunu yapar: diskleri
// belsiz tek yamaya birleşir (KumSekli), kenarı dalgalı ve yumuşak. Kum başka seviyeye geçmez; yama seviyesinin
// kenarına bir buçuk birim kadar yaklaşırsa aradaki şerit de kuma döner. Aynı seviyeli bir bulanıklaştırma ızgarayı
// yumuşatır, yeşil ağaçlar gövdeleri çevresinde çimen tutar, kopuk kum parçaları en ucuz yollarla ana çöle bağlanır.
// Kayan nokta hesapları AdaColu.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/AdaGiydirme.h"
#include "cekirdek/orman/AdaYerleri.h"
#include "cekirdek/orman/Levha.h"

#include <QList>

#include <optional>
#include <vector>

namespace kelam::orman {

class DogaAdasi;

// Kotlin: IslandDesert
class AdaColu {
public:
    // Kotlin: LEVEL_TOLERANCE. Kuru yer kendi yüksekliğinin bu kadar yakınındaki zemini boyar.
    static constexpr float SEVIYE_PAYI = 0.5f;
    // Kotlin: RIM_REACH, RUN_FALLOFF. Kum seviyesinin kenarına, kenarla kum bu kadar yakınsa uzanır, bu kadarda söner.
    static constexpr float KENAR_ERIMI = 1.2f;
    static constexpr float UZANMA_SONUMU = 1.2f;
    // Kotlin: CLEAR_INNER. Yeşil gövdenin bu kadar yakınında kum yok; DogaSahnesi::YESIL_ACIKLIK'tan öte tam kum.
    static constexpr float ACIKLIK_ICI = 0.6f;
    // Kotlin: BAND_INNER, BAND_OUTER. Yolun kuşağı çizgisinden bu kadarda tam kum, bu kadardan öte hiç.
    static constexpr float KUSAK_ICI = 0.2f;
    static constexpr float KUSAK_DISI = 1.3f;
    // Kotlin: STEP. Haritanın bir seviyesi: bir yolun tırmandığı tek basamak.
    static constexpr float BASAMAK = 2.0f;
    // Kotlin: STEP_LINK. Tek seviyelik basamağın iki yanında en az bu kadar boyunca kum tek çöl okunur.
    static constexpr float BASAMAK_BAGI = 2.0f;

    // Kotlin: IslandDesert(island). Adanın kurumuş günlerinden bir kez kurulur.
    explicit AdaColu(const DogaAdasi& ada);

    // Kotlin: isEmpty. Adada hiç kum yok mu.
    bool bos() const { return bos_; }

    // Kotlin: value. Adanın kendi koordinatında (x, z)'deki kum, 0..1, texeller arasında GPU gibi okunur; koru
    // (bugünün yeri) verilmişse çevresindeki çimen önce her texelden çıkarılır.
    float deger(float x, float z, const std::optional<Yer>& koru = std::nullopt) const;

    // Kotlin: topAt. arazi'nin (x, z)'de yukarıdan görülen tepesi (levhanın dudağı dahil); dışında NaN.
    static float tepe(const DogaArazisi& arazi, float x, float z);
    // Kotlin: clearing. (gx, gz)'deki yeşil gövdenin (x, z)'de bıraktığı kum: gövdede 0, YESIL_ACIKLIK'tan öte 1.
    static float aciklik(float gx, float gz, float x, float z);

private:
    // AdaColu.cpp: doldurma, birleştirme yolları ve yumuşatma (Kotlin fill, join, cheapestPath, paint, soften, …).
    friend struct AdaColuKurucu;

    float minX_;
    float minZ_;
    int en_;
    int boy_;
    float hucreX_;
    float hucreZ_;
    std::vector<float> degerler_;
    bool bos_;
};

// Kotlin: NatureScene.desertOf. Adanın zemininin, üstünde duranlar için çöl sayıldığı yer, kendi koordinatında:
// kendi kumu (AdaColu::deger, bugun'ün yeri yeşil tutularak) en az DogaSahnesi::COL_ESIGI olan yer. Yargı adanın
// çölüne başvurur: ada yaşadıkça geçerlidir.
AdaGiydirme::Yerde colYargisi(const DogaAdasi& ada, const std::optional<Yer>& bugun);

} // namespace kelam::orman
