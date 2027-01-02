#include "cekirdek/orman/KurulukMaskesi.h"

#include "cekirdek/orman/Fdlibm.h"
#include "cekirdek/orman/Java.h"

#include <cmath>
#include <limits>

namespace kelam::orman {

namespace {

constexpr float FLOAT_EN_BUYUK = std::numeric_limits<float>::max();

} // namespace

// Kotlin: DryMask.levelCode
int KurulukMaskesi::seviyeKodu(float y)
{
    if (y != y)
        return ZEMIN_YOK;
    const int k = toIntF(std::floor(y * 4.0f + 0.5f)) + 128;
    return k < 2 ? 2 : (k > 255 ? 255 : k);
}

// Kotlin: DryMask.build(minX, minZ, maxX, maxZ, top, field)
KurulukMaskesiVerisi KurulukMaskesi::kur(float minX, float minZ, float maxX, float maxZ, const Alan& tepe,
                                         const Alan& alan)
{
    const auto kenar = [](float uzunluk) {
        const int n = toIntF(std::ceil(uzunluk * BIRIM_TEXEL));
        return n < 1 ? 1 : (n > EN_BUYUK ? EN_BUYUK : n);
    };
    const int w = kenar(maxX - minX);
    const int h = kenar(maxZ - minZ);
    const float hucreX = (maxX - minX) / static_cast<float>(w);
    const float hucreZ = (maxZ - minZ) / static_cast<float>(h);
    QByteArray kum(qsizetype(w) * h, '\0');
    QByteArray seviyeler(qsizetype(w) * h, '\0');
    for (int j = 0; j < h; ++j) {
        const float z = minZ + (static_cast<float>(j) + 0.5f) * hucreZ;
        for (int i = 0; i < w; ++i) {
            const float x = minX + (static_cast<float>(i) + 0.5f) * hucreX;
            const float v = alan(x, z);
            kum[j * w + i] = static_cast<char>(toIntF(coerceIn(v, 0.0f, 1.0f) * 255.0f + 0.5f));
            seviyeler[j * w + i] = static_cast<char>(seviyeKodu(tepe(x, z)));
        }
    }
    return KurulukMaskesiVerisi{minX, minZ, maxX, maxZ, w, h, kum, seviyeler};
}

// Kotlin: DryMask.wave. Float girdiler Double'a; WAVE (Float) Double'a yükseltilip çarpılır.
float KurulukMaskesi::dalga(float x, float z)
{
    const double a = fdlibm::sin(2.1 * static_cast<double>(x) + 0.8 * fdlibm::sin(1.3 * static_cast<double>(z)));
    const double b = fdlibm::sin(1.7 * static_cast<double>(z) - 2.3 * static_cast<double>(x) + 1.1);
    return static_cast<float>(static_cast<double>(DALGA) * (0.6 * a + 0.4 * b));
}

// Kotlin: DryMask.smoothstep
float KurulukMaskesi::yumusakBasamak(float e0, float e1, float x)
{
    const float t = coerceIn((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// ---- KumSekli

namespace {

// Kotlin: SandShape.smin
float yumusakMin(float a, float b)
{
    if (a == FLOAT_EN_BUYUK)
        return b;
    const float h = maxF(KumSekli::DOLGU - std::fabs(a - b), 0.0f) / KumSekli::DOLGU;
    return minF(a, b) - h * h * KumSekli::DOLGU / 4.0f;
}

} // namespace

KumSekli::KumSekli(QList<KuruYer> yerler)
    : yerler_(std::move(yerler))
{
    for (qsizetype i = 0; i < yerler_.size(); ++i) {
        for (qsizetype j = i + 1; j < yerler_.size(); ++j) {
            const KuruYer& a = yerler_[i];
            const KuruYer& b = yerler_[j];
            const float d = kok((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
            if (d > a.yaricap + b.yaricap + BAG_PAYI)
                continue;
            kusaklar_ << a.x << a.z << b.x << b.z << KUSAK * minF(a.yaricap, b.yaricap);
        }
    }
}

// Kotlin: SandShape.distance
float KumSekli::uzaklik(float x, float z) const
{
    float d = FLOAT_EN_BUYUK;
    for (const KuruYer& s : yerler_)
        d = yumusakMin(d, kok((s.x - x) * (s.x - x) + (s.z - z) * (s.z - z)) - s.yaricap);
    for (qsizetype k = 0; k < kusaklar_.size(); k += 5) {
        const float ax = kusaklar_[k];
        const float az = kusaklar_[k + 1];
        const float bx = kusaklar_[k + 2];
        const float bz = kusaklar_[k + 3];
        const float r = kusaklar_[k + 4];
        const float ex = bx - ax;
        const float ez = bz - az;
        const float t = coerceIn(((x - ax) * ex + (z - az) * ez) / (ex * ex + ez * ez), 0.0f, 1.0f);
        const float px = ax + ex * t - x;
        const float pz = az + ez * t - z;
        d = yumusakMin(d, kok(px * px + pz * pz) - r);
    }
    return d;
}

} // namespace kelam::orman
