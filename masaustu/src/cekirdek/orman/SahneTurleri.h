#pragma once

// Kotlin: forest3d/ForestScene3D.kt veri türleri (Sway, ModelInstance, DrySpot, GroundCap, ForestScene3D) ve
// forest3d/DryMask.kt'nin verisi. Alan sırası ve anlamı Kotlin'deki gibidir; birimler model birimi (bir hücre 3).

#include <QByteArray>
#include <QList>
#include <QString>

#include <limits>
#include <optional>

namespace kelam::orman {

// Kotlin: Sway. Rüzgârda nasıl kıpırdar: ağaçlar gövdeden eğilir, ot ve çalı yalnız titrer.
enum class Salinim { Yok, Agac, Bitki };

// Kotlin: ModelInstance. [model] KayKit modeli, [renk] 1..8, (x, y, z) konum, [yaw] dikey eksen çevresinde
// radyan, [olcek] ölçek; [faz] rüzgârda komşularından kaç saniye ayrık; [zemin] yerin kendisi (levha): kuruluk
// maskesinin dediği yerde çöl kumunu alır. Varsayılanlar Kotlin'deki gibi.
struct ModelOrnegi {
    QString model;
    int renk = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float olcek = 1.0f;
    Salinim salinim = Salinim::Yok;
    float faz = 0.0f;
    bool zemin = false;
};

// Kotlin: DrySpot. Kuruyan ağacın çevresindeki kum: (x, z) çevresinde [yaricap] yarıçaplı daire, [y] yüksekliğindeki
// zeminde (NaN: her yükseklik).
struct KuruYer {
    float x = 0.0f;
    float z = 0.0f;
    float yaricap = 0.0f;
    float y = std::numeric_limits<float>::quiet_NaN();
};

// Kotlin: GroundCap. Bir seviyenin levha birleşimlerinin üstüne serilen ince çimen örtüsü. [konumlar] köşe başına
// x, y, z; [iceride] köşe başına seviyenin dış kenarından içeriye uzaklık (0 kenarda, 1 kenar gölgesinden içeride);
// [indeksler] yukarı bakan üçgenler. [renk] 1..8, [tepe] yüksekliği.
struct ZeminKapagi {
    int renk = 0;
    float tepe = 0.0f;
    QList<float> konumlar;
    QList<float> iceride;
    QList<quint32> indeksler;
};

// Kotlin: DryMask (minX, minZ, maxX, maxZ, width, height, pixels, levels). [kum] (pixels) ve [seviyeler] (levels)
// satır satır en·boy bayt.
struct KurulukMaskesiVerisi {
    float minX = 0.0f;
    float minZ = 0.0f;
    float maxX = 0.0f;
    float maxZ = 0.0f;
    int en = 0;
    int boy = 0;
    QByteArray kum;
    QByteArray seviyeler;
};

// Kotlin: ForestScene3D. Ormanın bir görünüşünün çizdiği her şey ve kameranın çerçevelediği alan. [cerceve]
// (framed) kameranın çerçevelediği modeller (bugünün fidanı büyümüş hâliyle); Kotlin'de varsayılanı ornekler'dir,
// burada üretici açıkça doldurur.
struct OrmanSahnesi {
    QList<ModelOrnegi> ornekler;
    float minX = 0.0f;
    float maxX = 0.0f;
    float minZ = 0.0f;
    float maxZ = 0.0f;
    float maxY = 0.0f;
    QList<ModelOrnegi> cerceve;
    QList<KuruYer> kuruYerler;
    std::optional<KurulukMaskesiVerisi> maske;
    QList<ZeminKapagi> kapaklar;
};

} // namespace kelam::orman
