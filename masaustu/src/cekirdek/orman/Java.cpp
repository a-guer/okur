#include "cekirdek/orman/Java.h"

#include <cmath>

namespace kelam::orman {

float kok(float f)
{
    return static_cast<float>(std::sqrt(static_cast<double>(f)));
}

qint64 carp(qint64 a, qint64 b)
{
    return qint64(quint64(a) * quint64(b));
}

qint64 solaKaydir(qint64 a, int n)
{
    return qint64(quint64(a) << n);
}

} // namespace kelam::orman
