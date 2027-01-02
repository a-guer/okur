#include "cekirdek/sozluk/Baglam.h"

#include "cekirdek/arama/Katlama.h"

#include <algorithm>

namespace kelam {
namespace {

constexpr int DAR = 8;
constexpr int GENIS = 40;
constexpr int EN_AZ_ORTAK_CEVRE = 16;

} // namespace

BakIstegi bakIstegi(const QString& baglam, int kelimeBasi, const QString& kelime)
{
    const int uzunluk = int(baglam.size());
    const int bas = std::clamp(kelimeBasi, 0, uzunluk);
    const int son = std::clamp(bas + int(kelime.size()), bas, uzunluk);
    const auto sol = [&](int n) {
        const int b = std::max(bas - n, 0);
        return baglam.mid(b, bas - b);
    };
    const auto sag = [&](int n) { return baglam.mid(son, std::min(son + n, uzunluk) - son); };
    return BakIstegi{kelime, sol(DAR), sag(DAR), sol(GENIS), sag(GENIS)};
}

QString darBakAnahtari(const BakIstegi& istek, QStringView surum)
{
    return QStringLiteral("bak") + surum.toString() + u'|' + gucluAnahtar(istek.sol) + u'|' + gucluAnahtar(istek.kelime) + u'|'
           + gucluAnahtar(istek.sag);
}

QString bakAnahtari(const BakIstegi& istek)
{
    return darBakAnahtari(istek, BAKIS_SURUMU) + u'|' + gucluAnahtar(istek.genisSol) + u'|' + gucluAnahtar(istek.genisSag);
}

bool ayniCumledeMi(const QString& anahtar, const BakIstegi& istek)
{
    const QStringList alanlar = anahtar.split(u'|');
    if (alanlar.size() != (anahtar.startsWith(QLatin1String("bak")) ? 6 : 4))
        return false;
    const QString &sol = alanlar.at(alanlar.size() - 2), &sag = alanlar.last();
    const QString solu = gucluAnahtar(istek.genisSol), sagi = gucluAnahtar(istek.genisSag);
    if (sol == solu && sag == sagi)
        return !sol.isEmpty() || !sag.isEmpty();
    return (sol.endsWith(solu) || solu.endsWith(sol)) && (sag.startsWith(sagi) || sagi.startsWith(sag))
           && std::min(sol.size(), solu.size()) + std::min(sag.size(), sagi.size()) >= EN_AZ_ORTAK_CEVRE;
}

} // namespace kelam
