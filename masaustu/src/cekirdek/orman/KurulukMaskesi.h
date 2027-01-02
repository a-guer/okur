#pragma once

// Kotlin: forest3d/DryMask.kt (DryMask'in kurulan verisi ve yardımcıları) ve SandShape. Zeminin nerede çöl kumu
// olduğu, xz düzleminde bir kutu üstünde ızgara olarak (KurulukMaskesiVerisi): satır satır minZ'den, her satır
// minX'ten, texel başına bir bayt kum (0 çimen .. 255 kum) ve bir bayt seviye kodu. Texel (i, j) ortasındaki değeri
// tutar. Maske bir kez kurulur; çizici yalnız yükler. Kayan nokta hesapları KurulukMaskesi.cpp'de
// (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/SahneTurleri.h"

#include <QList>

#include <functional>

namespace kelam::orman {

// Kotlin: DryMask (companion)
namespace KurulukMaskesi {

// Kotlin: TEXELS_PER_UNIT, MAX_SIZE. Birim başına texel ve bir yanda en çok texel (büyük orman daha iri texel alır).
constexpr float BIRIM_TEXEL = 4.0f;
constexpr int EN_BUYUK = 512;
// Kotlin: FALLOFF. Kum şeklin kenarından öte bu kadarda söner...
constexpr float SONUM = 0.6f;
// Kotlin: WAVE. ...ve kenar yere göre en çok bu kadar içeri ve dışarı dalgalanır.
constexpr float DALGA = 0.15f;
// Kotlin: ANY_LEVEL. Her levhanın kum alabildiği texel (seviyesiz kurulmuş maske)...
constexpr int HER_SEVIYE = 0;
// Kotlin: NO_GROUND. ...altında zemin olmayan, hiçbirinin kum almadığı texel; tepeler 2..255.
constexpr int ZEMIN_YOK = 1;

// (x, z) için bir değer.
using Alan = std::function<float(float x, float z)>;

// Kotlin: levelCode. y yüksekliğindeki tepenin seviye kodu (NaN: zemin yok): 128 çevresinde çeyrek birim adımlı.
int seviyeKodu(float y);

// Kotlin: DryMask.build(minX, minZ, maxX, maxZ, top, field). alan'ın (0..1, texel ortalarında okunur) kutu
// üstündeki maskesi; her texel ortasında yukarıdan görülen zeminin tepe'siyle işaretli (NaN: zemin yok).
KurulukMaskesiVerisi kur(float minX, float minZ, float maxX, float maxZ, const Alan& tepe, const Alan& alan);

// Kotlin: wave. (x, z)'de kenarın dalgası, ±DALGA içinde; fdlibm ile her aygıtta aynı bayt.
float dalga(float x, float z);

// Kotlin: smoothstep
float yumusakBasamak(float e0, float e1, float x);

} // namespace KurulukMaskesi

// Kotlin: DrySpot'ların kumu tek şekil olarak (SandShape): diskleri ve değen (ya da neredeyse değen) her iki disk
// arasında küçüğünün çoğu kadar geniş bir kuşak, yuvarlak dolgularla birleşmiş. uzaklik şeklin kenarına işaretli
// uzaklıktır (içeride eksi).
class KumSekli {
public:
    // Kotlin: LINK_SLACK. Yarıçapları toplamından bu kadar fazla ayrı iki disk kuşak almaz.
    static constexpr float BAG_PAYI = 0.6f;
    // Kotlin: BAND. Kuşağın yarı genişliği, küçük diskin yarıçapının payı olarak.
    static constexpr float KUSAK = 0.8f;
    // Kotlin: FILLET. Şekillerin birbirine eridiği genişlik.
    static constexpr float DOLGU = 1.0f;

    explicit KumSekli(QList<KuruYer> yerler);

    // Kotlin: distance
    float uzaklik(float x, float z) const;

private:
    QList<KuruYer> yerler_;
    // Kotlin: bands. Kuşaklar ax, az, bx, bz, yarıçap beşlileri.
    QList<float> kusaklar_;
};

} // namespace kelam::orman
