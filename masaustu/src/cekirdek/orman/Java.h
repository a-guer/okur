#pragma once

// Java/Kotlin anlambilimi: orman üreticisinin Kotlin kaynağındaki standart işlevlerin bit bit aynı karşılıkları.
// C++'ın yerleşikleri (std::round, std::min, std::sort, float→int dönüşümü) NaN, -0, eşitlik ve taşmada farklı
// davranır; çeviride bunlar kullanılır.

#include <QList>
#include <QString>
#include <QtGlobal>

#include <algorithm>
#include <bit>
#include <functional>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>

namespace kelam::orman {

// Java Math.floorMod(int, int): sonuç bölenin işaretini alır. y == 0 Java'da ArithmeticException.
constexpr int floorMod(int x, int y)
{
    Q_ASSERT(y != 0);
    if (y == -1)
        return 0; // INT_MIN % -1 C++'ta tanımsız; Java 0 verir.
    const int m = x % y;
    return (m != 0 && ((m ^ y) < 0)) ? m + y : m;
}

// Java Math.floorDiv(int, int): eksi sonsuza doğru yuvarlar. y == 0 Java'da ArithmeticException.
constexpr int floorDiv(int x, int y)
{
    Q_ASSERT(y != 0);
    if (y == -1)
        return static_cast<int>(0u - static_cast<unsigned>(x)); // INT_MIN / -1 Java'da INT_MIN (sarar).
    const int q = x / y;
    return ((x % y != 0) && ((x ^ y) < 0)) ? q - 1 : q;
}

// Java Math.floorMod(long, long).
constexpr qint64 floorMod(qint64 x, qint64 y)
{
    Q_ASSERT(y != 0);
    if (y == -1)
        return 0;
    const qint64 m = x % y;
    return (m != 0 && ((m ^ y) < 0)) ? m + y : m;
}

// Kotlin Float.toInt() / Java (int) float: sıfıra doğru keser, NaN 0, aralık dışı doyurur.
constexpr int toIntF(float f)
{
    if (f != f)
        return 0;
    if (f >= 2147483648.0f)
        return std::numeric_limits<int>::max();
    if (f <= -2147483648.0f)
        return std::numeric_limits<int>::min();
    return static_cast<int>(f);
}

// Java Math.round(float) (Kotlin Float.roundToInt'in hesabı; Kotlin NaN'da istisna atar, burada 0):
// floor(f + 1/2), ara toplama yuvarlamasız (JDK 7+ bit yöntemi).
constexpr int roundF(float f)
{
    const auto bitler = std::bit_cast<qint32>(f);
    const qint32 us = (bitler & 0x7f800000) >> 23;
    const qint32 kaydirma = (24 - 2 + 127) - us;
    if ((kaydirma & -32) == 0) { // 0 <= kaydirma < 32
        qint32 r = (bitler & 0x007fffff) | (0x007fffff + 1);
        if (bitler < 0)
            r = -r;
        return ((r >> kaydirma) + 1) >> 1;
    }
    return toIntF(f);
}

// Java Math.min(float, float) (Kotlin minOf): NaN yayar, -0 < +0.
constexpr float minF(float a, float b)
{
    if (a != a)
        return a;
    if (a == 0.0f && b == 0.0f && std::bit_cast<quint32>(b) == 0x80000000u)
        return b;
    return (a <= b) ? a : b;
}

// Java Math.max(float, float) (Kotlin maxOf): NaN yayar, -0 < +0.
constexpr float maxF(float a, float b)
{
    if (a != a)
        return a;
    if (a == 0.0f && b == 0.0f && std::bit_cast<quint32>(a) == 0x80000000u)
        return b;
    return (a >= b) ? a : b;
}

// Kotlin Float.coerceIn(min, max): alt > üst Kotlin'de IllegalArgumentException.
constexpr float coerceIn(float f, float alt, float ust)
{
    Q_ASSERT(!(alt > ust));
    if (f < alt)
        return alt;
    if (f > ust)
        return ust;
    return f;
}

// Java Float.compare (Kotlin Float.compareTo, compareValues): -0 < +0, NaN her şeyden büyük ve kendine eşit.
constexpr int compareF(float a, float b)
{
    if (a < b)
        return -1;
    if (a > b)
        return 1;
    // Float.floatToIntBits: bütün NaN'lar tek biçime iner.
    const qint32 ab = (a != a) ? 0x7fc00000 : std::bit_cast<qint32>(a);
    const qint32 bb = (b != b) ? 0x7fc00000 : std::bit_cast<qint32>(b);
    return ab == bb ? 0 : (ab < bb ? -1 : 1);
}

// Java Double.compare.
constexpr int compareD(double a, double b)
{
    if (a < b)
        return -1;
    if (a > b)
        return 1;
    const qint64 ab = (a != a) ? 0x7ff8000000000000LL : std::bit_cast<qint64>(a);
    const qint64 bb = (b != b) ? 0x7ff8000000000000LL : std::bit_cast<qint64>(b);
    return ab == bb ? 0 : (ab < bb ? -1 : 1);
}

// Kotlin kotlin.math.sqrt(Float) = Math.sqrt(toDouble()).toFloat(). Java.cpp'de: kayan nokta başlıkta değil.
float kok(float f);
// Kotlin Long çarpımı (a * b) ve sola kaydırma (a shl n): taşmada sarar (işaretsizde aynı bitler).
qint64 carp(qint64 a, qint64 b);
qint64 solaKaydir(qint64 a, int n);

namespace java_ic {

template <class T>
struct ciftMi : std::false_type {};
template <class A, class B>
struct ciftMi<std::pair<A, B>> : std::true_type {};
template <class... A>
struct ciftMi<std::tuple<A...>> : std::true_type {};

} // namespace java_ic

// Kotlin compareValues(a, b) / Comparable.compareTo: float ve double Float/Double.compare ile, QString UTF-16 kod
// birimi sırasıyla (String.compareTo), çift ve demetler sözlük sırasıyla (compareBy({…}, {…})); diğerleri < ile.
template <class A>
int compareJava(const A& a, const A& b)
{
    if constexpr (std::is_same_v<A, float>) {
        return compareF(a, b);
    } else if constexpr (std::is_same_v<A, double>) {
        return compareD(a, b);
    } else if constexpr (std::is_same_v<A, QString>) {
        const int k = QString::compare(a, b, Qt::CaseSensitive);
        return k < 0 ? -1 : (k > 0 ? 1 : 0);
    } else if constexpr (java_ic::ciftMi<A>::value) {
        int sonuc = 0;
        std::apply(
            [&](const auto&... x) {
                std::apply(
                    [&](const auto&... y) { ((sonuc == 0 ? (sonuc = compareJava(x, y)) : 0), ...); }, b);
            },
            a);
        return sonuc;
    } else {
        return a < b ? -1 : (b < a ? 1 : 0);
    }
}

// Kotlin sortedBy { anahtar } / sortWith(compareBy(...)): kararlı; eşit anahtarlar giriş sırasını korur.
// anahtar: T → K; K compareJava ile karşılaştırılır (çok anahtar için std::pair/std::tuple döndür).
template <class T, class K>
void kararliSirala(QList<T>& liste, K anahtar)
{
    std::stable_sort(liste.begin(), liste.end(), [&](const T& a, const T& b) {
        return compareJava(std::invoke(anahtar, a), std::invoke(anahtar, b)) < 0;
    });
}

// Kotlin sortedByDescending { anahtar }: kararlı; eşit anahtarlar giriş sırasında kalır (ters çevrilmez).
template <class T, class K>
void kararliTersSirala(QList<T>& liste, K anahtar)
{
    std::stable_sort(liste.begin(), liste.end(), [&](const T& a, const T& b) {
        return compareJava(std::invoke(anahtar, b), std::invoke(anahtar, a)) < 0;
    });
}

// Kotlin minByOrNull { anahtar }: en küçük anahtarlı ilk öğenin sırası (eşitlikte ilk); boşsa -1.
template <class T, class K>
qsizetype ilkMin(const QList<T>& liste, K anahtar)
{
    if (liste.isEmpty())
        return -1;
    qsizetype en = 0;
    auto enDeger = std::invoke(anahtar, liste[0]);
    for (qsizetype i = 1; i < liste.size(); ++i) {
        auto d = std::invoke(anahtar, liste[i]);
        if (compareJava(enDeger, d) > 0) {
            en = i;
            enDeger = std::move(d);
        }
    }
    return en;
}

// Kotlin maxByOrNull { anahtar }: en büyük anahtarlı ilk öğenin sırası (eşitlikte ilk); boşsa -1.
template <class T, class K>
qsizetype ilkMax(const QList<T>& liste, K anahtar)
{
    if (liste.isEmpty())
        return -1;
    qsizetype en = 0;
    auto enDeger = std::invoke(anahtar, liste[0]);
    for (qsizetype i = 1; i < liste.size(); ++i) {
        auto d = std::invoke(anahtar, liste[i]);
        if (compareJava(enDeger, d) < 0) {
            en = i;
            enDeger = std::move(d);
        }
    }
    return en;
}

} // namespace kelam::orman
