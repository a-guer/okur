#include "cekirdek/orman/Levha.h"

#include "cekirdek/orman/Java.h"

#include <QtGlobal>

#include <algorithm>
#include <numbers>

namespace kelam::orman {

QString LevhaKatalogu::model(int en, int derinlik, int yukseklik)
{
    // Kotlin: "Hill_${maxOf(width, depth)}x${minOf(width, depth)}x$height"
    return QStringLiteral("Hill_%1x%2x%3").arg(std::max(en, derinlik)).arg(std::min(en, derinlik)).arg(yukseklik);
}

QString Levha::model() const
{
    return LevhaKatalogu::model(en, derinlik, yukseklik);
}

float Levha::yaw() const
{
    // Kotlin: (PI / 2).toFloat()
    return en >= derinlik ? 0.0f : static_cast<float>(std::numbers::pi / 2);
}

float Levha::tepe() const
{
    return tabanY + static_cast<float>(yukseklik);
}

float Levha::minX() const
{
    return merkezX - static_cast<float>(en) / 2.0f;
}

float Levha::maxX() const
{
    return merkezX + static_cast<float>(en) / 2.0f;
}

float Levha::minZ() const
{
    return merkezZ - static_cast<float>(derinlik) / 2.0f;
}

float Levha::maxZ() const
{
    return merkezZ + static_cast<float>(derinlik) / 2.0f;
}

bool Levha::ortuyor(float x, float z, float iceri) const
{
    return x >= minX() + iceri && x <= maxX() - iceri && z >= minZ() + iceri && z <= maxZ() - iceri;
}

bool Levha::cakisiyor(const Levha& diger) const
{
    return minX() < diger.maxX() && diger.minX() < maxX() && minZ() < diger.maxZ() && diger.minZ() < maxZ();
}

namespace {

// Kotlin: slabs.minOf { … } / maxOf { … } (Float: Math.min/max)
template <class F>
float enKucuk(const QList<Levha>& levhalar, F alan)
{
    float m = (levhalar.first().*alan)();
    for (qsizetype i = 1; i < levhalar.size(); ++i)
        m = minF(m, (levhalar[i].*alan)());
    return m;
}

template <class F>
float enBuyuk(const QList<Levha>& levhalar, F alan)
{
    float m = (levhalar.first().*alan)();
    for (qsizetype i = 1; i < levhalar.size(); ++i)
        m = maxF(m, (levhalar[i].*alan)());
    return m;
}

const QList<Levha>& bosDegil(const QList<Levha>& levhalar)
{
    if (levhalar.isEmpty())
        qFatal("DogaArazisi: bir ada en az bir levha ister");
    return levhalar;
}

} // namespace

DogaArazisi::DogaArazisi(QList<Levha> l)
    : levhalar(std::move(l))
    , minX(enKucuk(bosDegil(levhalar), &Levha::minX) - LEVHA_DUDAGI)
    , maxX(enBuyuk(levhalar, &Levha::maxX) + LEVHA_DUDAGI)
    , minZ(enKucuk(levhalar, &Levha::minZ) - LEVHA_DUDAGI)
    , maxZ(enBuyuk(levhalar, &Levha::maxZ) + LEVHA_DUDAGI)
{
    // Kotlin: slabs.map { it.top }.distinct().sorted(): distinct Float.equals (bitler), sorted Float.compareTo.
    for (const Levha& s : levhalar) {
        const float t = s.tepe();
        const bool var = std::any_of(tepeSeviyeleri.cbegin(), tepeSeviyeleri.cend(),
                                     [t](float u) { return compareF(u, t) == 0; });
        if (!var)
            tepeSeviyeleri.append(t);
    }
    kararliSirala(tepeSeviyeleri, [](float f) { return f; });
}

} // namespace kelam::orman
