#pragma once

// Kotlin: forest3d/nature/IslandSpots.kt. Bir adanın ağaç yerleri: her biri tek aileden birkaç sık koru, adanın
// plakalarına ve teraslarına aralarında çimen kalarak yayılmış (KayKit örneklerindeki gibi). Yerler iki sırayla
// dolar: sağlıklı günler yeşil uçtan, kurumuş günler çöl yanının kıyısından içeri. Kayan nokta hesapları
// AdaYerleri.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/AdaYuzeyi.h"
#include "cekirdek/orman/Levha.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <optional>

namespace kelam::orman {

// Kotlin: Side. Adanın bir yanı, yerel koordinatta; Kuzey −z. (dx, dz) o yandan dışarı bakar.
enum class Yon {
    Kuzey, // NORTH (0, -1)
    Dogu,  // EAST (1, 0)
    Guney, // SOUTH (0, 1)
    Bati,  // WEST (-1, 0)
};

// Kotlin: TreeFamily. Paketin sağlıklı ağaçları taç biçimine göre; sıra Kotlin'deki gibi.
enum class AgacAilesi {
    Cam,      // PINE: Tree_5, Tree_4
    Yuvarlak, // ROUND: Tree_1, Tree_7
    Kubik,    // BLOCKY: Tree_2, Tree_6
    Semsiye,  // UMBRELLA: Tree_3
};

// Kotlin: TreeFamily.models
QStringList aileModelleri(AgacAilesi aile);

// Kotlin: Spot. Bir günün ağacının yeri: adanın yüzeyinde yerel konum, korusu ve o korunun ailesi.
struct Yer {
    int no; // Kotlin: id; AdaPlani::yerler içindeki sırası
    float x;
    float y;
    float z;
    int koru;
    AgacAilesi aile;
};

// Kotlin: IslandSpots. yesilSira çöl yanının karşı ucundan ona doğru, koru koru; kuruSira çöl yanının kıyısından
// içeri. İkisi de aynı yer numaralarının sıralamasıdır.
struct AdaPlani {
    Yon colYonu;           // Kotlin: desertSide
    QList<Yer> yerler;     // Kotlin: spots
    QList<int> yesilSira;  // Kotlin: greenOrder
    QList<int> kuruSira;   // Kotlin: dryOrder
};

// Kotlin: SpotPlanner
namespace YerPlanlayici {

// Kotlin: MIN_SPACING. İki gövde bundan yakın olmaz.
constexpr float EN_AZ_ARALIK = 1.6f;
// Kotlin: CLEARANCE. Bir yerin yüzeyde boş tuttuğu ayak yarıçapı (AdaYuzeyi::dikilebilir).
constexpr float ACIKLIK = 0.5f;
// Kotlin: DRY_LINK. Her ağacın en çok bu kadar uzakta bir başkası var; kuru sırada her yerin bir öncekisi.
constexpr float KURU_BAG = 3.4f;
// Kotlin: GROVE_LINK
constexpr float KORU_BAG = KURU_BAG;
// Kotlin: GROVE_GAP. Farklı koruların gövdeleri en az bu kadar uzak: korular arası çimen.
constexpr float KORU_ARALIGI = 3.0f;
// Kotlin: MIN_SPOTS, MAX_SPOTS
constexpr int EN_AZ_YER = 10;
constexpr int EN_COK_YER = 16;

// Kotlin: SpotPlanner.plates. Her levhanın plakası: aynı tepeli, (başkalarından geçerek) bitiştiği levhaların en
// küçük sırası.
QList<int> plakalar(const DogaArazisi& arazi);
// Kotlin: SpotPlanner.plateAt. (x, z)'deki plaka; zemin dışında -1.
int plakaNo(const DogaArazisi& arazi, float x, float z, const QList<int>& plakalar);

} // namespace YerPlanlayici

// Kotlin: SpotPlanner.plan. tohum ormanın tohumu, ada adanın sırası (parça no). Birkaç yerleşim büyütülür; zemini
// ve plakaları en iyi örten, her amacı tutan kazanır. Korular yeşil uçtan numaralanır.
AdaPlani yerleriPlanla(qint64 tohum, int ada, const DogaArazisi& arazi, const AdaYuzeyi& yuzey);

// Kotlin: SpotFill. Adanın hangi yerleri dolu: yeşil gün yeşil sıranın, kurumuş gün kuru sıranın ilk boş yerini
// alır; iki cephe ortada buluşur.
class YerDolumu {
public:
    explicit YerDolumu(AdaPlani plan);

    // Kotlin: isFull
    bool dolu() const;
    // Kotlin: peekGreen
    std::optional<Yer> yesilBak() const;
    // Kotlin: take
    std::optional<Yer> al(bool tamam);

private:
    AdaPlani plan_;
    QList<bool> alinan_;
    int sayi_ = 0;
};

} // namespace kelam::orman
