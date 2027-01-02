#pragma once

// Kotlin: forest3d/nature/GroundCaps.kt. Tek tepeli ve tek renkli levhaların birleşimleri üstüne serilen çimen
// örtüleri (ZeminKapagi), bir parçanın içinde ve yanındaki parçalarla sınırları boyunca: paketin levha tepeleri son
// KIYI birimde kenara doğru açılır, yan yana iki levha iki okunur. Tepeden KALDIRMA yukarıda, her birleşimin ERIM
// yakınında bir örtü yalnız zeminin dış kenarına doğru gölgelenir, tek büyük levha gibi. Her parça örtüyü yalnız
// kendi levhalarına serer, komşuları kendilerininkine; tek başına gösterilen parça kenarlarını her yanda korur.
// Kayan nokta hesapları ZeminKapaklari.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/Levha.h"
#include "cekirdek/orman/SahneTurleri.h"

#include <QList>

namespace kelam::orman::ZeminKapaklari {

// Kotlin: RES, LIFT
constexpr float COZUNURLUK = 0.5f;
constexpr float KALDIRMA = 0.02f;
// Kotlin: RIM. Paketin levha tepeleri kenardan içeri bu kadar gölgelenir (Hill_4x4x2: kenar 2'de, içerisi 0.5'ten).
constexpr float KIYI = 1.5f;
// Kotlin: REACH
constexpr float ERIM = 1.75f;
// Kotlin: CORNER. Paketin levha tepeleri köşelerini yaklaşık bu yarıçapla yuvarlar.
constexpr float KOSE = 1.0f;

// Kotlin: Ground. Bir parçanın dünya koordinatındaki levhaları ve her levhanın rengi.
struct Zemin {
    QList<Levha> levhalar;
    QList<int> renkler;
    float minX;
    float maxX;
    float minZ;
    float maxZ;

    // Kotlin: Ground.of. levhalar kaymalarla taşınmış, renkler'de.
    static Zemin kur(const QList<Levha>& levhalar, const QList<int>& renkler, float offX, float offY, float offZ);
    // Kotlin: near. Kutusu digerinkinin d yakınına geliyor mu.
    bool yakin(const Zemin& diger, float d) const;
    // Kotlin: at. tepe'de biten, renk'li levhaları.
    QList<Levha> tepede(float tepe, int renk) const;
};

// Kotlin: GroundCaps.of(own, neighbours). kendi'nin levhaları üstündeki örtüler (0 ve üstündeki her tepe ve renk için,
// birleşimi varsa), yanında komsular. komsular kendi'yi içerebilir: o öğe (adresiyle) atlanır.
QList<ZeminKapagi> kapaklar(const Zemin& kendi, const QList<Zemin>& komsular);

// Kotlin: GroundCaps.merged. kapaklar renk ve tepe başına tek kapakta birleşmiş, tek çizim için: tepe, sonra renk
// sırasıyla; bir öbekte kapaklar geliş sırasıyla.
QList<ZeminKapagi> birlestir(const QList<ZeminKapagi>& kapaklar);

} // namespace kelam::orman::ZeminKapaklari
