#pragma once

// Kotlin: forest3d/nature/WorldPlan.kt. Ormanın büyük haritası: yalnız tohumdan belirlenir, ne kadar uzağa okunursa
// okunsun aynıdır. Her 2×2 birimlik hücrenin bir seviyesi (0, 1, 2: zemin 0, 2, 4'te) vardır ve bir parçaya
// aittir; ormanın her adası bir parçadır, ortadan dışa sarmal numaralı. Her şey yereldir: hücrenin seviyesi ve
// parçası çevresindeki birkaç karmadan gelir, haritayı taramaktan değil; önce parça 30'u ya da 0'ı okumak aynı
// haritayı verir.
//
// Seviyeler: geniş, yuvarlak yaylalı çoğunlukla düz zemin: 2×2 hücrelik bloklarda okunan yumuşak değer gürültüsü
// eşiklenir, blok ızgarasında kapatılıp açılır. Tepe (seviye 2) alanın daha da yükseldiği yerdir, yalnız çevresinde
// bir blok yayla kalan yerde. Parçalar KENAR hücrelik kare kafesten kesilir; her kafes kenarının ortasında geniş
// bir dil (bir parçanın 4 × 2 hücrelik çıkıntısı öbürünün koyunda) vardır.
//
// İş parçacığı güvenli değil: sarmal sıra, kurulan parçalar ve yükselti ortaları önbellekte; orman başına bir plan.

#include "cekirdek/orman/Levha.h"

#include <QHash>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QtGlobal>

#include <unordered_map>
#include <utility>

namespace kelam::orman {

class SplitMix;

// Kotlin: PlanPiece. Büyük haritanın bir parçası: yerel koordinatta zemini, (offX, 0, offZ)'ye konmuş;
// (merkezX, merkezZ) dünyadaki anma ortası (sarmal sırasının sayıldığı yer).
struct PlanParcasi {
    int no;
    DogaArazisi arazi;
    float offX;
    float offZ;
    float merkezX;
    float merkezZ;
};

class DunyaPlani {
public:
    // Kotlin: CELL. Bir hücre bu kadar birim kare (Kotlin'de Int: floorDiv'de bölen olarak kullanılır).
    static constexpr int HUCRE = 2;
    // Kotlin: SIDE. Kafes aralığı: bir parça yaklaşık bu kadar hücre kare (16 birim); BLOK gibi çift.
    static constexpr int KENAR = 8;
    // Kotlin: CORNER. Her dil kenarının köşelerinden en az bu kadar uzak durur.
    static constexpr int KOSE = 2;
    // Kotlin: KNOB. Diller girdikleri parçaya bu kadar hücre uzanır.
    static constexpr int CIKINTI = 2;
    // Kotlin: BLOCK. Yaylalar BLOK × BLOK hücrelik bloklarda.
    static constexpr int BLOK = 2;
    // Kotlin: HILL_LEDGE. Tepe çevresinde bu kadar hücre (bir blok) yayla bırakır.
    static constexpr int TEPE_SEKISI = 2;

    explicit DunyaPlani(qint64 tohum);

    qint64 tohum() const { return tohum_; }

    // Kotlin: level. (x, z) hücresinin seviyesi.
    int seviye(int x, int z) const;
    // Kotlin: levels. x0..x0+en × z0..z0+boy hücrelerinin seviyeleri satır satır; hücre hücre okumakla aynı.
    QList<int> seviyeler(int x0, int z0, int en, int boy) const;

    // Kotlin: pieceOf. (x, z) hücresinin ait olduğu parçanın numarası.
    int parcaNo(int x, int z);
    // Kotlin: cells. Parçanın hücreleri satır satır (z, sonra x).
    QList<QPoint> hucreler(int parca);
    // Kotlin: piece. Parça no: zemini (ParcaArazi) ve dünyadaki yeri. Bir kez kurulur; başvuru plan yaşadıkça geçerli.
    const PlanParcasi& parca(int no);
    // Kotlin: centre. Parçanın dünya birimlerinde anma ortası (tam ve çift), kurmadan.
    QPointF merkez(int no);
    // Kotlin: node. Parçanın kafes karesi (i, j).
    QPoint dugum(int no);

    // Kotlin: raisedCentre. (x, z) hücresini tutan seviye (1: yayla, tepeleri dahil; 2: tepe) yükselti bileşeninin
    // dünya birimlerinde ortası: o seviyede ya da üstünde kenarlarıyla bitişen hücreler. Bileşen başına önbellekte.
    std::pair<float, float> yukseltiMerkezi(int seviye, int x, int z);

private:
    static qint64 anahtar(int a, int b);

    // Kotlin: rng
    SplitMix karma(int tuz, int a, int b) const;
    // Kotlin: pocketsAcrossX
    bool xBoyuncaCep(int i, int j) const;
    struct Dil;
    // Kotlin: tab
    Dil dil(int i, int j, bool xBoyunca) const;
    // Kotlin: nodeOf
    QPoint dugumu(int x, int z) const;
    // Kotlin: cover
    void kapsa(qint64 erim2);
    // Kotlin: indexOf
    int sirasi(QPoint n);
    // Kotlin: noise, field
    float gurultu(int tuz, int adim, int bx, int bz) const;
    float alan(int bx, int bz) const;

    qint64 tohum_;
    QList<QPoint> sira_;
    QHash<qint64, int> sirasi_;
    qint64 kapsanan_ = -1;
    int xCepleri_;
    std::unordered_map<int, PlanParcasi> parcalar_;
    QHash<qint64, std::pair<float, float>> merkezler_[2];
};

} // namespace kelam::orman
