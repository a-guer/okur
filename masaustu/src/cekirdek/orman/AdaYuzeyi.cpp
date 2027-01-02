#include "cekirdek/orman/AdaYuzeyi.h"

#include "cekirdek/orman/Java.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace kelam::orman {

namespace {

// Kotlin: FOOT_OFFSET, RIM_OFFSET, EPS
constexpr float AYAK_KAYMASI = 0.3f;
constexpr float DUDAK_KAYMASI = 0.5f;
constexpr float EPS = 1e-4f;
// Kotlin: RING. Bir noktanın çevresinde sekiz yön, birim uzunlukta x, z çiftleri.
constexpr std::array<float, 16> HALKA{1.0f,     0.0f,    -1.0f,    0.0f,    0.0f,    1.0f,    0.0f,     -1.0f,
                                      0.7071f,  0.7071f, -0.7071f, 0.7071f, 0.7071f, -0.7071f, -0.7071f, -0.7071f};

// Kotlin: lo, hi, edgeAt, outX, outZ. k: 0 −x, 1 +x, 2 −z, 3 +z kenarı.
float alt(const Levha& s, int k)
{
    return k < 2 ? s.minZ() : s.minX();
}

float ust(const Levha& s, int k)
{
    return k < 2 ? s.maxZ() : s.maxX();
}

float kenar(const Levha& s, int k, float iceri)
{
    switch (k) {
    case 0: return s.minX() + iceri;
    case 1: return s.maxX() - iceri;
    case 2: return s.minZ() + iceri;
    default: return s.maxZ() - iceri;
    }
}

float disX(int k)
{
    return k == 0 ? -1.0f : (k == 1 ? 1.0f : 0.0f);
}

float disZ(int k)
{
    return k == 2 ? -1.0f : (k == 3 ? 1.0f : 0.0f);
}

} // namespace

void AdaYuzeyi::Parcalar::ekle(float x1, float z1, float x2, float z2)
{
    veri.append(x1);
    veri.append(z1);
    veri.append(x2);
    veri.append(z2);
}

float AdaYuzeyi::Parcalar::uzaklik(float px, float pz) const
{
    float enIyi = std::numeric_limits<float>::max(); // Kotlin: Float.MAX_VALUE
    for (qsizetype i = 0; i + 3 < veri.size(); i += 4) {
        const float cx = coerceIn(px, minF(veri[i], veri[i + 2]), maxF(veri[i], veri[i + 2]));
        const float cz = coerceIn(pz, minF(veri[i + 1], veri[i + 3]), maxF(veri[i + 1], veri[i + 3]));
        const float dx = px - cx;
        const float dz = pz - cz;
        const float d = dx * dx + dz * dz;
        if (d < enIyi)
            enIyi = d;
    }
    return kok(enIyi);
}

// Kotlin: IslandSurface.init
AdaYuzeyi::AdaYuzeyi(const DogaArazisi& arazi) : levhalar_(arazi.levhalar)
{
    QList<Cikinti> cikti;
    for (qsizetype i = 0; i < levhalar_.size(); ++i) {
        const Levha& s = levhalar_[i];
        for (int k = 0; k <= 3; ++k) {
            // Yüzey bölgesinin (içeri çekilmiş dudak) kenarları, yükseklikleri ne olursa olsun.
            for (const Bos& f : acikta(i, k, YUZEY_ICERI, false))
                parcaEkle(boslukKenarlari_, s, k, YUZEY_ICERI, f);
            // Gerçek izin en az o kadar yüksek bir parçanın örtmediği kenarları.
            for (const Bos& f : acikta(i, k, 0.0f, true)) {
                parcaEkle(basamakKenarlari_, s, k, 0.0f, f);
                cikintiOrnekle(s, k, f, cikti);
            }
        }
    }
    cikintilar_ = cikti;
}

// Kotlin: addSegment
void AdaYuzeyi::parcaEkle(Parcalar& hedef, const Levha& s, int k, float iceri, const Bos& f) const
{
    const float e = kenar(s, k, iceri);
    if (k < 2)
        hedef.ekle(e, f.alt, e, f.ust);
    else
        hedef.ekle(f.alt, e, f.ust, e);
}

// Kotlin: exposed. i. parçanın (iz iceri kadar daraltılmış) k. kenarının dış yanı başka bir izle örtülmeyen
// kısımları; yalnizYuksek ise yalnız i kadar yüksek parçalar örter.
QList<AdaYuzeyi::Bos> AdaYuzeyi::acikta(qsizetype i, int k, float iceri, bool yalnizYuksek) const
{
    const Levha& s = levhalar_[i];
    const float e = kenar(s, k, iceri);
    const float a = alt(s, k) + iceri;
    const float b = ust(s, k) - iceri;
    if (b - a < EPS)
        return {};
    QList<Bos> kapali;
    for (qsizetype j = 0; j < levhalar_.size(); ++j) {
        if (j == i)
            continue;
        const Levha& o = levhalar_[j];
        if (yalnizYuksek && o.tepe() < s.tepe())
            continue;
        const float ox0 = o.minX() + iceri;
        const float ox1 = o.maxX() - iceri;
        const float oz0 = o.minZ() + iceri;
        const float oz1 = o.maxZ() - iceri;
        if (ox1 - ox0 < EPS || oz1 - oz0 < EPS)
            continue;
        bool ortuyor;
        switch (k) {
        case 0: ortuyor = ox0 < e - EPS && ox1 >= e - EPS; break;
        case 1: ortuyor = ox1 > e + EPS && ox0 <= e + EPS; break;
        case 2: ortuyor = oz0 < e - EPS && oz1 >= e - EPS; break;
        default: ortuyor = oz1 > e + EPS && oz0 <= e + EPS; break;
        }
        if (!ortuyor)
            continue;
        const float c0 = k < 2 ? oz0 : ox0;
        const float c1 = k < 2 ? oz1 : ox1;
        if (c0 < b - EPS && c1 > a + EPS)
            kapali.append(Bos{maxF(c0, a), minF(c1, b)});
    }
    kararliSirala(kapali, [](const Bos& r) { return r.alt; });
    QList<Bos> bos;
    float at = a;
    for (const Bos& r : kapali) {
        if (r.alt > at + EPS)
            bos.append(Bos{at, r.alt});
        if (r.ust > at)
            at = r.ust;
    }
    if (b > at + EPS)
        bos.append(Bos{at, b});
    return bos;
}

// Kotlin: sampleLedges
void AdaYuzeyi::cikintiOrnekle(const Levha& s, int k, const Bos& f, QList<Cikinti>& cikti) const
{
    const float ox = disX(k);
    const float oz = disZ(k);
    const float e = kenar(s, k, 0.0f);
    const float a = f.alt + YUZEY_ICERI;
    const float b = f.ust - YUZEY_ICERI;
    const int sayi = b <= a ? 1 : toIntF(std::ceil((b - a) / CIKINTI_ARALIGI)) + 1;
    for (int m = 0; m < sayi; ++m) {
        const float t = b <= a ? (f.alt + f.ust) / 2.0f
                               : a + (b - a) * static_cast<float>(m) / static_cast<float>(std::max(sayi - 1, 1));
        // Üst yüzey, dudaktan biraz içeride.
        const float ux = k < 2 ? e - ox * DUDAK_KAYMASI : t;
        const float uz = k < 2 ? t : e - oz * DUDAK_KAYMASI;
        const std::optional<float> uh = yukseklik(ux, uz);
        if (uh && std::abs(*uh - s.tepe()) < EPS)
            cikti.append(Cikinti{ux, uz, *uh, ox, oz, CikintiTuru::DususKenari});
        // Duvarın dibinde alt yüzey.
        const float fx = k < 2 ? e + ox * AYAK_KAYMASI : t;
        const float fz = k < 2 ? t : e + oz * AYAK_KAYMASI;
        const std::optional<float> fh = yukseklik(fx, fz);
        if (fh && *fh < s.tepe() - EPS)
            cikti.append(Cikinti{fx, fz, *fh, ox, oz, CikintiTuru::DuvarDibi});
    }
}

std::optional<float> AdaYuzeyi::yukseklik(float x, float z) const
{
    float enIyi = -std::numeric_limits<float>::infinity();
    for (const Levha& s : levhalar_) {
        if (s.tepe() > enIyi
            && (s.ortuyor(x, z, YUZEY_ICERI) || (s.ortuyor(x, z) && birlesikTepede(s.tepe(), x, z))))
            enIyi = s.tepe();
    }
    if (enIyi == -std::numeric_limits<float>::infinity())
        return std::nullopt;
    return enIyi;
}

// Kotlin: onJoinedTop. (x, z) çevresinde YUZEY_ICERI uzaklıktaki her nokta tepesi tepe olan bir parçada mı.
bool AdaYuzeyi::birlesikTepede(float tepe, float x, float z) const
{
    for (int k = 0; k < 8; ++k) {
        const float px = x + HALKA[2 * k] * YUZEY_ICERI;
        const float pz = z + HALKA[2 * k + 1] * YUZEY_ICERI;
        bool var = false;
        for (const Levha& s : levhalar_) {
            if (s.tepe() == tepe && s.ortuyor(px, pz)) {
                var = true;
                break;
            }
        }
        if (!var)
            return false;
    }
    return true;
}

bool AdaYuzeyi::dikilebilir(float x, float z, float aciklik) const
{
    if (!yukseklik(x, z))
        return false;
    if (boslukKenarlari_.uzaklik(x, z) < KENAR_PAYI + aciklik)
        return false;
    if (basamakKenarlari_.uzaklik(x, z) < BASAMAK_PAYI + aciklik)
        return false;
    return true;
}

} // namespace kelam::orman
