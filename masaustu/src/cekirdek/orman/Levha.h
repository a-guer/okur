#pragma once

// Kotlin: forest3d/nature/Slab.kt. Paketin hazır yuvarlak levhaları (Hill_<G>x<D>x<Y>) ve onlardan kurulan ada zemini.
// Kayan nokta hesapları Levha.cpp'de (-ffp-contract=off ile derlenir).

#include <QList>
#include <QString>

#include <array>
#include <utility>

namespace kelam::orman {

// Kotlin: SLAB_LIP. Her Hill_<G>x<D>x<Y> parçası anma izinin her yanından bu kadar taşar.
constexpr float LEVHA_DUDAGI = 0.25f;

// Kotlin: SlabCatalog
namespace LevhaKatalogu {

// Kotlin: SlabCatalog.FOOTPRINTS: izler (uzun kenar önce), birim.
constexpr std::array<std::pair<int, int>, 7> IZLER{
    {{2, 2}, {4, 2}, {4, 4}, {8, 4}, {8, 8}, {12, 6}, {12, 12}}};
// Kotlin: SlabCatalog.HEIGHTS
constexpr std::array<int, 3> YUKSEKLIKLER{2, 4, 8};

// Kotlin: SlabCatalog.model: paket uzun kenarı önce yazar.
QString model(int en, int derinlik, int yukseklik);

} // namespace LevhaKatalogu

// Kotlin: Slab. Dünyaya konmuş levha: x boyunca en, z boyunca derinlik (dudak hariç), (merkezX, merkezZ) ortalı,
// tabanı tabanY'de. Alan sırası Kotlin'deki gibi: Levha{en, derinlik, yukseklik, merkezX, merkezZ, tabanY}.
struct Levha {
    int en;
    int derinlik;
    int yukseklik;
    float merkezX;
    float merkezZ;
    float tabanY;

    // Kotlin: Slab.model
    QString model() const;
    // Kotlin: Slab.yaw: modeller uzun kenar x boyunca çizilir; derinliği eninden büyük levha döndürülür.
    float yaw() const;
    // Kotlin: Slab.top
    float tepe() const;
    // Kotlin: Slab.minX / maxX / minZ / maxZ
    float minX() const;
    float maxX() const;
    float minZ() const;
    float maxZ() const;
    // Kotlin: Slab.covers: (x, z) izin her yandan iceri kadar daraltılmışının içinde mi (kenarlar dahil).
    bool ortuyor(float x, float z, float iceri = 0.0f) const;
    // Kotlin: Slab.overlaps: izler pozitif alan paylaşıyor mu; değen kenarlar sayılmaz.
    bool cakisiyor(const Levha& diger) const;
};

// Kotlin: NatureTerrain. Bir adanın zemini: yerel koordinatta levhalar, taban seviyesinin tepesi y = 0'da.
struct DogaArazisi {
    // Kotlin: require(slabs.isNotEmpty()): boş liste qFatal.
    explicit DogaArazisi(QList<Levha> levhalar);

    QList<Levha> levhalar;
    // Dudaklı sınırlar.
    float minX;
    float maxX;
    float minZ;
    float maxZ;
    // Kotlin: topLevels: ayrı tepe yükseklikleri, en alçaktan (alt yüz ve kıyı basamakları dahil).
    QList<float> tepeSeviyeleri;
};

} // namespace kelam::orman
