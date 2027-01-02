#pragma once

// Kotlin: forest3d/IslandTerrain.kt SplitMix (satır 213-230). Küçük, sabit bir sözde rastgele üreteç (SplitMix64):
// ada her telefonda ve her sürümde aynı büyür; masaüstü aynı tohumdan aynı diziyi çeker. Kotlin Long aritmetiği
// taşmada sarar; burada durum işaretsiz 64 bittir (aynı bitler, taşma tanımlı).

#include <QtGlobal>

#include <cstdint>

namespace kelam::orman {

class SplitMix {
public:
    explicit SplitMix(qint64 tohum);

    // Kotlin: SplitMix.nextLong
    qint64 nextLong();
    // Kotlin: SplitMix.nextInt(from, until): from + Math.floorMod(nextLong(), (until - from).toLong()).toInt().
    // until - from Int'te sarar (Kotlin gibi); 0 olamaz (Kotlin ArithmeticException).
    int nextInt(int from, int until);
    // Kotlin: SplitMix.nextInt(until) = nextInt(0, until)
    int nextInt(int until);
    // Kotlin: SplitMix.nextFloat: (nextLong() ushr 40).toFloat() / (1L shl 24).toFloat(), [0, 1)
    float nextFloat();

private:
    std::uint64_t durum_;
};

} // namespace kelam::orman
