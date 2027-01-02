#pragma once

// Kotlin: forest3d/nature/PieceTerrain.kt. Bir parçanın zemini (DunyaPlani::parca) paketin yuvarlak levhalarından:
// parçanın bütün hücreleri üstünde taban (tepeler 0'da, haritanın 2 birimlik ızgarasında), üstünde birer seviye
// (2 birim) yayla ve tepe; sahne kurulurken de gösterilen parçaların (tek parça ya da birleşik harita) dış hattı
// altında katmanlı alt yüz. Her katman az sayıda büyük, birbirine binmeyen levhayla örtülür (doldur).

#include "cekirdek/orman/Levha.h"

#include <QList>

namespace kelam::orman::ParcaArazi {

// Kotlin: BASE_HEIGHT. Taban levhalarının yüksekliği: tepenin altındaki duvarları.
constexpr int TABAN_YUKSEKLIGI = 4;
// Kotlin: BAND_HEIGHT
constexpr int KUSAK_YUKSEKLIGI = 2;
// Kotlin: BANDS
constexpr int KUSAKLAR = 2;
// Kotlin: BAND_INSET. İlk kuşak tabandan bu kadar içeride durur (taban duvarlarının dibindeki pah).
constexpr int KUSAK_ICERI = 2;
// Kotlin: LEVEL. Bir seviye bu kadar yüksek.
constexpr int SEVIYE = 2;
// Kotlin: SEARCH_BUDGET. search'ün bakabileceği kısmi örtü sayısı (büyük parça çabuk ve her seferinde aynı kalır).
constexpr int ARAMA_BUTCESI = 20'000;

// Sınama için: kaç dolgu araması yapıldı, kaçı ARAMA_BUTCESI'ne takılıp kesildi.
struct AramaSayaci {
    int aramalar = 0;
    int butceyeTakilan = 0;
};

// Kotlin: PieceTerrain.build. x0, z0'dan başlayan w × h hücrelik kutuda ic hücrelerinden oluşan parça; seviye
// haritanın oradaki seviyeleri (satır satır), koordinatlar (offX, offZ) çevresinde.
DogaArazisi kur(int x0, int z0, int w, int h, const QList<bool>& ic, const QList<int>& seviye, float offX, float offZ,
                AramaSayaci* sayac = nullptr);

// Kotlin: PieceTerrain.underside. taban (bir parçanın ya da birleşik parçaların taban levhaları, dünya
// koordinatında) altındaki katmanlı alt yüz: KUSAKLAR kuşak, ilki dış hattan KUSAK_ICERI birim, sonraki bir birim
// içeride (öbür ızgara paritesinde). Boş tabanda boş.
QList<Levha> altYuz(const QList<Levha>& taban, AramaSayaci* sayac = nullptr);

} // namespace kelam::orman::ParcaArazi
