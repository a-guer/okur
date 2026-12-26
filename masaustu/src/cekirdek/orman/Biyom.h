#pragma once

// Kotlin: forest3d/nature/Biome.kt. Adaların renk aileleri (biyom) ve haritanın her parçasına düşen biyom: dünya
// üstünde yavaş değişen iki değer gürültüsü alanından, komşu parçalar çoğunlukla aynı biyomu paylaşsın diye.
// Kayan nokta hesapları Biyom.cpp'de (-ffp-contract=off ile derlenir).

#include <QList>
#include <QtGlobal>

namespace kelam::orman {

// Kotlin: DESERT_COLOUR. Çöl yanının kumu: renk 5'teki levha tepesi aşı boyalı yamaç üstünde altın kumdur.
constexpr int COL_RENGI = 5;
// Kotlin: BASE_GROUND. Her biyomun düz zemini (seviye 0) tek yeşil.
constexpr int TABAN_ZEMINI = 1;
// Kotlin: WITHERED_COLOUR. Kurumuş günün çıplak ağacı: renk 8 Tree_Bare_*'i ölü odunun koyu gri-kahvesine çevirir.
constexpr int KURU_RENGI = 8;

// Kotlin: BiomePalette. Bir biyomdaki adanın paketin sekiz hazır renginden (1..8) kullandıkları. katRenkleri[k]
// tabandan yukarı k. seviyenin levhalarını boyar (taban hep TABAN_ZEMINI); sondan öteki seviyeler son öğeyi yineler.
struct BiyomPaleti {
    QList<int> katRenkleri; // Kotlin: tierColours
    int kaya;               // Kotlin: rock
    int cali;               // Kotlin: bush
    QList<int> taclar;      // Kotlin: crowns
    int kuruOt;             // Kotlin: dryGrass
    int kuruKaya;           // Kotlin: dryRock

    // Kotlin: tier. k. seviyenin levha rengi (0 = taban); tabanın altı tabanın rengi.
    int kat(int k) const;
    // Kotlin: ground. tepe'de biten zeminin rengi: büyük haritadaki seviyesinin (seviye 2 birim) katı.
    int zemin(float tepe) const;
};

// Kotlin: Biome. Sıra Kotlin'deki gibi (GREEN, TEAL, AUTUMN, BLOSSOM).
enum class Biyom {
    Yesil,     // GREEN
    Turkuaz,   // TEAL
    Sonbahar,  // AUTUMN
    Cicekli,   // BLOSSOM
};

// Kotlin: Biome.palette
const BiyomPaleti& palet(Biyom biyom);

// Kotlin: Biomes.ofPiece. Ortası (x, z)'de olan no. parçanın biyomu; ilki (ormanın başlangıcı) hep yeşil.
Biyom parcaBiyomu(qint64 tohum, int no, float x, float z);
// Kotlin: Biomes.at. tohum'dan büyüyen ormanda ortası (x, z)'de olan parçanın biyomu.
Biyom biyomAt(qint64 tohum, float x, float z);

} // namespace kelam::orman
