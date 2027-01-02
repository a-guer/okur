#include "cekirdek/orman/Biyom.h"

#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/SplitMix.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace kelam::orman {

namespace {

// Kotlin: Biomes.SCALE. Alanların kafes aralığı (birim): bir bölge yaklaşık bu kadar geniş, iki parça.
constexpr float OLCEK = 36.0f;
// Kotlin: AUTUMN_BELOW, BLOSSOM_ABOVE, TEAL_BELOW. Yumuşak değer gürültüsünün nicelikleri.
constexpr float SONBAHAR_ALTI = 0.2835f;
constexpr float CICEKLI_USTU = 0.8252f;
constexpr float TURKUAZ_ALTI = 0.3494f;
// Kotlin: MAX_TRIES
constexpr int EN_COK_DENEME = 64;

// Kotlin: Biomes.noise. 0..1 değer gürültüsü: tam noktalarda rastgele değerler, arada smoothstep karışımı.
float gurultu(qint64 tohum, int tuz, float x, float z)
{
    const int ix = toIntF(std::floor(x));
    const int iz = toIntF(std::floor(z));
    const float tx = x - static_cast<float>(ix);
    const float tz = z - static_cast<float>(iz);
    const float sx = tx * tx * (3.0f - 2.0f * tx);
    const float sz = tz * tz * (3.0f - 2.0f * tz);
    const auto noktada = [&](int a, int b) {
        const qint64 k = SplitMix(tohum ^ solaKaydir(qint64(tuz), 48)).nextLong();
        return SplitMix(SplitMix(k ^ qint64(a)).nextLong() ^ solaKaydir(qint64(b), 24)).nextFloat();
    };
    const float ust = noktada(ix, iz) + (noktada(ix + 1, iz) - noktada(ix, iz)) * sx;
    const float alt = noktada(ix, iz + 1) + (noktada(ix + 1, iz + 1) - noktada(ix, iz + 1)) * sx;
    return ust + (alt - ust) * sz;
}

// Kotlin: Biomes.field
Biyom alan(qint64 tohum, float sx, float sz, float x, float z)
{
    const float u = gurultu(tohum, 1, (x + sx) / OLCEK, (z + sz) / OLCEK);
    if (u < SONBAHAR_ALTI)
        return Biyom::Sonbahar;
    if (u > CICEKLI_USTU)
        return Biyom::Cicekli;
    return gurultu(tohum, 2, (x + sz) / OLCEK, (z + sx) / OLCEK) < TURKUAZ_ALTI ? Biyom::Turkuaz : Biyom::Yesil;
}

} // namespace

int BiyomPaleti::kat(int k) const
{
    // Kotlin: tierColours[k.coerceIn(0, tierColours.lastIndex)]
    return katRenkleri[std::clamp(k, 0, int(katRenkleri.size()) - 1)];
}

int BiyomPaleti::zemin(float tepe) const
{
    // Kotlin: tier(kotlin.math.floor(top / 2f + 0.5f).toInt())
    return kat(toIntF(std::floor(tepe / 2.0f + 0.5f)));
}

const BiyomPaleti& palet(Biyom biyom)
{
    // Kotlin: Biome(palette). Sıra enum sırası.
    static const std::array<BiyomPaleti, 4> paletler{{
        // GREEN: yeşil/gri, limon/boz dönüşümlü; kaya gri, çalı zümrüt; taçlar yeşil, zümrüt, limon, arada turkuaz
        {{1, 3, 1}, 1, 2, {1, 1, 2, 2, 3, 4}, COL_RENGI, 5},
        // TEAL: yeşil/gri taban, turkuaz/arduvaz yaylalar, limon/boz tepeler; taçlar önce turkuaz
        {{1, 4, 3}, 1, 2, {4, 4, 2, 1, 3}, COL_RENGI, 5},
        // AUTUMN: yeşil/gri taban, üstü limon/boz; kaya açık bej, çalı turuncu; taçlar altın, turuncu, kırmızı
        {{1, 3}, 7, 6, {5, 5, 6, 6, 7}, COL_RENGI, 5},
        // BLOSSOM: yeşil/gri taban, üstü pembe/kiremit; kaya boz, çalı zümrüt; taçlar pembe, yeşil, limon
        {{1, 8}, 3, 2, {8, 8, 8, 1, 3}, COL_RENGI, 5},
    }};
    return paletler[static_cast<std::size_t>(biyom)];
}

Biyom parcaBiyomu(qint64 tohum, int no, float x, float z)
{
    return no == 0 ? Biyom::Yesil : biyomAt(tohum, x, z);
}

Biyom biyomAt(qint64 tohum, float x, float z)
{
    // Alanların kayması: tohumun, ormanın başladığı başlangıç noktasına yeşil koyan ilk kayması.
    SplitMix kayma(carp(tohum, -0x3d4d51c2d82b14b1LL) ^ 0x6269796F6DLL);
    float sx;
    float sz;
    int deneme = 0;
    do {
        sx = kayma.nextFloat() * OLCEK;
        sz = kayma.nextFloat() * OLCEK;
    } while (++deneme < EN_COK_DENEME && alan(tohum, sx, sz, 0.0f, 0.0f) != Biyom::Yesil);
    return alan(tohum, sx, sz, x, z);
}

} // namespace kelam::orman
