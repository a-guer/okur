#include "arayuz/KagitDokusu.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

namespace kelam {

namespace {

constexpr int N = DOKU_KENARI;
constexpr int LIF_SAYISI = 90;

using Alan = std::vector<float>;   // N × N, satır satır

// Motorun çıktısı doğrudan: uniform_*_distribution kitaplıktan kitaplığa değişir, doku her makinede aynı kalmalı.
float birim(std::mt19937& r) { return float(r() >> 8) / float(1 << 24); }   // [0, 1)

size_t yer(int x, int y) { return size_t(y & (N - 1)) * N + size_t(x & (N - 1)); }   // kenardan taşan öbür kenara sarılır

// Değer gürültüsü: `hucre` px'lik (256'yı böler) ızgarada rastgele değerler, arası yumuşak geçişli.
void gurultuEkle(Alan& alan, std::mt19937& r, int hucre, float agirlik)
{
    const int k = N / hucre;
    Alan izgara(size_t(k) * k);
    for (float& v : izgara)
        v = birim(r);
    const auto deger = [&](int i, int j) { return izgara[size_t(j % k) * k + size_t(i % k)]; };
    const auto gecis = [](float t) { return t * t * (3 - 2 * t); };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const int i = x / hucre, j = y / hucre;
            const float tx = gecis(float(x % hucre) / float(hucre)), ty = gecis(float(y % hucre) / float(hucre));
            const float ust = std::lerp(deger(i, j), deger(i + 1, j), tx), alt = std::lerp(deger(i, j + 1), deger(i + 1, j + 1), tx);
            alan[yer(x, y)] += agirlik * std::lerp(ust, alt, ty);
        }
}

// Kısa, hafif eğri lif: geçtiği piksellere (komşularına uzaklığıyla) dağıtılır.
void lifEkle(Alan& alan, std::mt19937& r)
{
    float x = birim(r) * N, y = birim(r) * N, aci = birim(r) * 2 * std::numbers::pi_v<float>;
    const float egrilik = (birim(r) - 0.5f) * 0.08f, guc = 0.18f + 0.22f * birim(r);
    const int boy = 10 + int(birim(r) * 22);
    for (int a = 0; a < boy; ++a) {
        const int i = int(std::floor(x)), j = int(std::floor(y));
        const float fx = x - float(i), fy = y - float(j);
        const float g = guc * std::sin(std::numbers::pi_v<float> * (float(a) + 0.5f) / float(boy));   // uçları incelir
        alan[yer(i, j)] += g * (1 - fx) * (1 - fy);
        alan[yer(i + 1, j)] += g * fx * (1 - fy);
        alan[yer(i, j + 1)] += g * (1 - fx) * fy;
        alan[yer(i + 1, j + 1)] += g * fx * fy;
        x += std::cos(aci);
        y += std::sin(aci);
        aci += egrilik;
    }
}

} // namespace

QImage kagitDokusuUret(bool koyu)
{
    std::mt19937 r(20270101);
    Alan alan(size_t(N) * N, 0.0f);
    gurultuEkle(alan, r, 1, 0.45f);    // gren
    gurultuEkle(alan, r, 4, 0.43f);    // hamur
    gurultuEkle(alan, r, 16, 0.12f);   // daha iri ya da güçlü leke geniş kâğıtta 256 px'te bir yinelendiğini belli eder
    for (int i = 0; i < LIF_SAYISI; ++i)
        lifEkle(alan, r);
    const int enCok = koyu ? DOKU_ALFASI_KOYU : DOKU_ALFASI_ACIK;
    QImage resim(N, N, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < N; ++y) {
        auto* satir = reinterpret_cast<QRgb*>(resim.scanLine(y));
        for (int x = 0; x < N; ++x) {
            // Orta değer 0,5: taban boş kâğıda yakın kalsın, doku iki yana açılsın.
            const int a = std::clamp(int(std::lround((alan[yer(x, y)] - 0.15f) / 0.75f * float(enCok))), 0, enCok);
            satir[x] = koyu ? qRgba(a, a, a, a) : qRgba(0, 0, 0, a);   // öncül çarpımlı
        }
    }
    return resim;
}

QImage kagitDokusu(bool koyu)
{
    static const QImage acik = kagitDokusuUret(false), karanlik = kagitDokusuUret(true);
    return koyu ? karanlik : acik;
}

KagitDokusuSaglayici::KagitDokusuSaglayici() : QQuickImageProvider(QQuickImageProvider::Image) {}

// kimlik: "acik" ya da "koyu"
QImage KagitDokusuSaglayici::requestImage(const QString& kimlik, QSize* boyut, const QSize&)
{
    const QImage resim = kagitDokusu(kimlik == QLatin1StringView("koyu"));
    if (boyut)
        *boyut = resim.size();
    return resim;
}

} // namespace kelam
