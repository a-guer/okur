#pragma once

// Kotlin: forest3d/nature/IslandSurface.kt. Bir adanın yürünür zemini: tam yükseklik sorgusu, dikilebilirlik ve
// basamaklar boyunca şeritler (çıkıntılar). Her şey levhaların dikdörtgenlerinden önceden hesaplanır; sorgular ucuz.
// Kayan nokta hesapları AdaYuzeyi.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/Levha.h"

#include <QList>

#include <optional>

namespace kelam::orman {

// Kotlin: LedgeKind
enum class CikintiTuru {
    DuvarDibi,   // Kotlin: WALL_FOOT. Daha yüksek bir parçanın duvarının dibinde, alttaki yüzeyde.
    DususKenari, // Kotlin: DROP_EDGE. Aşağı düşen bir kenarın yakınında, üstteki yüzeyde.
};

// Kotlin: Ledge. Bir basamak boyunca bir örnek; (disX, disZ) duvardan (ya da düşüşten) açık zemine bakan birim vektör.
struct Cikinti {
    float x;
    float z;
    float y;
    float disX;
    float disZ;
    CikintiTuru tur;
};

// Kotlin: IslandSurface
class AdaYuzeyi {
public:
    // Kotlin: SURFACE_INSET. Bir parçanın tepesi kenarından bu kadar içeriden yüzey sayılır (yuvarlak dudak).
    static constexpr float YUZEY_ICERI = 0.4f;
    // Kotlin: EDGE_MARGIN. Dikilebilir noktalar yüzeyin bittiği yerden bu kadar (artı açıklık) uzak durur...
    static constexpr float KENAR_PAYI = 0.4f;
    // Kotlin: STEP_MARGIN. ...ve bir yükseklik basamağından bu kadar (artı açıklık).
    static constexpr float BASAMAK_PAYI = 0.6f;
    // Kotlin: LEDGE_SPACING
    static constexpr float CIKINTI_ARALIGI = 0.8f;

    explicit AdaYuzeyi(const DogaArazisi& arazi);

    // Kotlin: heightAt. (x, z)'yi dudak içeriden örten en yüksek parçanın tepesi; ada dışında boş. Yan yana aynı
    // tepeli parçalar tek sayılır: birleşim çizgisinde nokta o tepededir, alttaki zeminde değil.
    std::optional<float> yukseklik(float x, float z) const;
    // Kotlin: isPlantable. Ayak yarıçapı aciklik olan bir şey (x, z)'de durabilir mi: yüzeyde, bittiği yerden en az
    // 0.4 + aciklik, her yükseklik basamağından en az 0.6 + aciklik uzakta.
    bool dikilebilir(float x, float z, float aciklik = 0.0f) const;
    // Kotlin: ledges
    QList<Cikinti> cikintilar() const { return cikintilar_; }

private:
    // Kotlin: Segments. Eksene paralel parçalar x1, z1, x2, z2 dörtlüleri olarak.
    struct Parcalar {
        QList<float> veri;
        void ekle(float x1, float z1, float x2, float z2);
        // Kotlin: Segments.distance. (px, pz)'den herhangi bir parçaya en küçük uzaklık.
        float uzaklik(float px, float pz) const;
    };
    // Kotlin: Free
    struct Bos {
        float alt;
        float ust;
    };

    QList<Bos> acikta(qsizetype i, int k, float iceri, bool yalnizYuksek) const;
    void parcaEkle(Parcalar& hedef, const Levha& s, int k, float iceri, const Bos& f) const;
    void cikintiOrnekle(const Levha& s, int k, const Bos& f, QList<Cikinti>& cikti) const;
    bool birlesikTepede(float tepe, float x, float z) const;

    QList<Levha> levhalar_;
    // Kotlin: voidEdges. Yüzeyin boşlukta bittiği yer (içeri çekilmiş izlerin birleşiminin sınırı).
    Parcalar boslukKenarlari_;
    // Kotlin: stepEdges. Yüzeyin aşağı basamaklandığı gerçek parça kenarları.
    Parcalar basamakKenarlari_;
    QList<Cikinti> cikintilar_;
};

} // namespace kelam::orman
