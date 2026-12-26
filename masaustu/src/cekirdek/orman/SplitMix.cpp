#include "cekirdek/orman/SplitMix.h"

#include "cekirdek/orman/Java.h"

namespace kelam::orman {

SplitMix::SplitMix(qint64 tohum)
    : durum_(static_cast<std::uint64_t>(tohum))
{
}

qint64 SplitMix::nextLong()
{
    durum_ += 0x9e3779b97f4a7c15ULL;                  // -0x61c8864680b583ebL
    std::uint64_t z = durum_;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;      // -0x40a7b892e31b1a47L
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;      // -0x6b2fb644ecceee15L
    return static_cast<qint64>(z ^ (z >> 31));
}

int SplitMix::nextInt(int from, int until)
{
    // Int çıkarma ve toplama Kotlin'de sarar: işaretsiz 32 bitte yapılır.
    const auto aralik = static_cast<qint32>(static_cast<quint32>(until) - static_cast<quint32>(from));
    Q_ASSERT_X(aralik != 0, "SplitMix::nextInt", "boş aralık (Kotlin ArithmeticException)");
    const auto kalan = static_cast<quint32>(floorMod(nextLong(), static_cast<qint64>(aralik))); // .toInt(): alt 32 bit
    return static_cast<qint32>(static_cast<quint32>(from) + kalan);
}

int SplitMix::nextInt(int until)
{
    return nextInt(0, until);
}

float SplitMix::nextFloat()
{
    // 24 bitlik tamsayı float'a tam dönüşür; bölme tek yuvarlamadır.
    const auto ust = static_cast<qint64>(static_cast<std::uint64_t>(nextLong()) >> 40);
    return static_cast<float>(ust) / static_cast<float>(qint64(1) << 24);
}

} // namespace kelam::orman
