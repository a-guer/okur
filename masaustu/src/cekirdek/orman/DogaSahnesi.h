#pragma once

// Kotlin: forest3d/nature/NatureScene.kt (ve NatureForest'ın sandOf, groundOf, worldMask'i). Ormanın ekranların
// çizdiği hâli: biyomlarının kat renklerinde levhalardan adalar, günlerin ağaçları (yeşiller DogaOrmani::gorunusIcin'in
// dediği gibi, kurumuşlar çöl kumunda çıplak), her adanın giydirmesi ve bugünün yerinde büyüyen ağacı. Kayan nokta
// hesapları DogaSahnesi.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/DogaOrmani.h"
#include "cekirdek/orman/SahneTurleri.h"

#include <QByteArray>

#include <optional>

namespace kelam::orman {

// Kotlin: TodayTree. Gün tamamlanırsa bugünün ağacı nasıl görünecek, yolun buyume'si (0..1) kadar büyümüş.
struct BugununAgaci {
    AgacGorunusu gorunus;
    float buyume;
};

// Kotlin: NatureScene
namespace DogaSahnesi {

// Kotlin: GREEN_CLEAR. Yeşil ağacın gövdesine bu kadar yakın kum yok (0.6'dan solarak): yeşil korular yeşil kalır.
constexpr float YESIL_ACIKLIK = 1.0f;
// Kotlin: DESERT_AT. Kumun en az bu olduğu yerde duranlar çöldedir (kuru ot, kahverengi taş, çalı yok).
constexpr float COL_ESIGI = 0.3f;

// Kotlin: island. Bugünün ağacının büyüdüğü ada, tek başına, ana ekranın gösterdiği gibi.
OrmanSahnesi ada(const DogaOrmani& orman, std::optional<BugununAgaci> bugun);
// Kotlin: world. Bütün adalar, orman haritası için; bugünün adası hep aralarında.
OrmanSahnesi dunya(const DogaOrmani& orman, std::optional<BugununAgaci> bugun);
// Kotlin: sapling. Bugünün ağacı yuvarlak bir çimen sütununda tek başına, buyume'nin dediği kadar büyümüş, büyümüş
// ağaç olarak çerçevelenir (çerçeve yerinde durur); gorunus yoksa yalnız sütun ve çimeni.
OrmanSahnesi fidan(std::optional<AgacGorunusu> gorunus, float buyume);

// Kotlin: sandRadius. ada'nın yer'indeki kurumuş ağacın çevresindeki kum diskinin yarıçapı.
float kumYaricapi(const DogaAdasi& ada, const Yer& yer);
// Kotlin: NatureForest.worldMask. Haritanın kum maskesi, bugünün ağacıyla ya da onsuz; çöl yoksa boş.
std::optional<KurulukMaskesiVerisi> dunyaMaskesi(const DogaOrmani& orman, bool bugunlu);

} // namespace DogaSahnesi

// Sahnenin SHA-256 özeti (32 ham bayt), bütün alanların bitleri; düzen tests/veri/orman/BENIOKU.md "Sahne özeti"
// (Android MasaustuAltinDokumTest ile aynı). Önbellek anahtarı ve testler için.
QByteArray sahneOzeti(const OrmanSahnesi& sahne);

} // namespace kelam::orman
