#include "cekirdek/orman/ZeminKapaklari.h"

#include "cekirdek/orman/Java.h"

#include <QHash>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace kelam::orman::ZeminKapaklari {

namespace {

// Kotlin: Joint. İki levhanın bitiştiği yer (ya da kıyının bir birimlik kenarı), eksene paralel.
struct Birlesim {
    float x0;
    float z0;
    float x1;
    float z1;

    float uzaklik(float x, float z) const
    {
        const float cx = coerceIn(x, x0, x1);
        const float cz = coerceIn(z, z0, z1);
        return kok((x - cx) * (x - cx) + (z - cz) * (z - cz));
    }
};

template <class F>
float enKucuk(const QList<Levha>& l, F f)
{
    float m = f(l.first());
    for (qsizetype i = 1; i < l.size(); ++i)
        m = minF(m, f(l[i]));
    return m;
}

template <class F>
float enBuyuk(const QList<Levha>& l, F f)
{
    float m = f(l.first());
    for (qsizetype i = 1; i < l.size(); ++i)
        m = maxF(m, f(l[i]));
    return m;
}

qint64 anahtar(int i, int j)
{
    return qint64(quint64(quint32(i)) << 32 | quint64(quint32(j)));
}

// Kotlin: joints. İki levhanın bitiştiği yerler, biri benim'den: benim'in ikisi ya da benim'den biri ve
// onlarin'dan biri.
QList<Birlesim> birlesimler(const QList<Levha>& benim, const QList<Levha>& onlarin)
{
    QList<Birlesim> cikti;
    const QList<Levha> seviye = benim + onlarin;
    for (qsizetype a = 0; a < benim.size(); ++a) {
        for (qsizetype b = a + 1; b < seviye.size(); ++b) {
            const Levha& s = seviye[a];
            const Levha& t = seviye[b];
            for (float x : {s.maxX(), s.minX()}) {
                if (x == t.minX() || x == t.maxX()) {
                    const float z0 = maxF(s.minZ(), t.minZ());
                    const float z1 = minF(s.maxZ(), t.maxZ());
                    if (z1 > z0)
                        cikti.append(Birlesim{x, z0, x, z1});
                }
            }
            for (float z : {s.maxZ(), s.minZ()}) {
                if (z == t.minZ() || z == t.maxZ()) {
                    const float x0 = maxF(s.minX(), t.minX());
                    const float x1 = minF(s.maxX(), t.maxX());
                    if (x1 > x0)
                        cikti.append(Birlesim{x0, z, x1, z});
                }
            }
        }
    }
    return cikti;
}

// Kotlin: cap. benim (tek tepeli levhalar) üstündeki örtü, çevresinde onlarin (komşuların o tepe ve renkteki
// levhaları).
std::optional<ZeminKapagi> kapak(const QList<Levha>& benim, const QList<Levha>& onlarin, float tepe, int renk)
{
    const QList<Levha> seviye = benim + onlarin;
    const float minX = enKucuk(benim, [](const Levha& s) { return s.minX(); });
    const float minZ = enKucuk(benim, [](const Levha& s) { return s.minZ(); });
    const float maxX = enBuyuk(benim, [](const Levha& s) { return s.maxX(); });
    const float maxZ = enBuyuk(benim, [](const Levha& s) { return s.maxZ(); });
    QList<Birlesim> eklemler;
    for (const Birlesim& j : birlesimler(benim, onlarin)) {
        if (j.x1 >= minX - ERIM && j.x0 <= maxX + ERIM && j.z1 >= minZ - ERIM && j.z0 <= maxZ + ERIM)
            eklemler.append(j);
    }
    if (eklemler.isEmpty())
        return std::nullopt;
    const int w = toIntF((maxX - minX) / COZUNURLUK);
    const int h = toIntF((maxZ - minZ) / COZUNURLUK);
    const auto benimde = [&](float x, float z) {
        return std::any_of(benim.cbegin(), benim.cend(), [&](const Levha& s) { return s.ortuyor(x, z); });
    };
    const auto seviyede = [&](float x, float z) {
        return std::any_of(seviye.cbegin(), seviye.cend(), [&](const Levha& s) { return s.ortuyor(x, z); });
    };
    const auto eklemeYakin = [&](float x, float z, float d) {
        return std::any_of(eklemler.cbegin(), eklemler.cend(),
                           [&](const Birlesim& j) { return j.uzaklik(x, z) <= d + 1e-4f; });
    };
    // Köşeleri yuvarlanmış bir levhanın düz tepesinde.
    const auto tepede = [&](float x, float z) {
        return std::any_of(seviye.cbegin(), seviye.cend(), [&](const Levha& s) {
            if (!s.ortuyor(x, z))
                return false;
            const float dx = maxF(0.0f, std::fabs(x - s.merkezX) - (static_cast<float>(s.en) / 2.0f - KOSE));
            const float dz = maxF(0.0f, std::fabs(z - s.merkezZ) - (static_cast<float>(s.derinlik) / 2.0f - KOSE));
            return dx * dx + dz * dz <= KOSE * KOSE + 1e-4f;
        });
    };
    QHash<qint64, bool> uygun;
    const auto koseUygun = [&](int i, int j) {
        const qint64 k = anahtar(i, j);
        const auto it = uygun.constFind(k);
        if (it != uygun.cend())
            return *it;
        const float x = minX + static_cast<float>(i) * COZUNURLUK;
        const float z = minZ + static_cast<float>(j) * COZUNURLUK;
        const bool v = tepede(x, z) || (seviyede(x, z) && eklemeYakin(x, z, KOSE));
        uygun.insert(k, v);
        return v;
    };
    std::vector<bool> kapakta(static_cast<std::size_t>(w) * std::size_t(h));
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            const float x = minX + (static_cast<float>(i) + 0.5f) * COZUNURLUK;
            const float z = minZ + (static_cast<float>(j) + 0.5f) * COZUNURLUK;
            kapakta[std::size_t(j * w + i)] = benimde(x, z) && eklemeYakin(x, z, ERIM) && koseUygun(i, j)
                && koseUygun(i + 1, j) && koseUygun(i, j + 1) && koseUygun(i + 1, j + 1);
        }
    }

    // Örtünün yakınında zeminin dış kıyısı: birim karelerinin hiçbirine bakmayan kenarları.
    const int birimX = toIntF(std::floor(minX - KIYI - 1.0f));
    const int birimZ = toIntF(std::floor(minZ - KIYI - 1.0f));
    const int uw = toIntF(maxX + KIYI + 1.0f - static_cast<float>(birimX)) + 1;
    const int uh = toIntF(maxZ + KIYI + 1.0f - static_cast<float>(birimZ)) + 1;
    const auto birim = [&](int i, int k) {
        return i >= 0 && i < uw && k >= 0 && k < uh
            && seviyede(static_cast<float>(birimX + i) + 0.5f, static_cast<float>(birimZ + k) + 0.5f);
    };
    QList<Birlesim> kiyi;
    for (int k = 0; k <= uh; ++k) {
        for (int i = 0; i <= uw; ++i) {
            if (birim(i, k) != birim(i - 1, k))
                kiyi.append(Birlesim{static_cast<float>(birimX + i), static_cast<float>(birimZ + k),
                                     static_cast<float>(birimX + i), static_cast<float>(birimZ + k + 1)});
            if (birim(i, k) != birim(i, k - 1))
                kiyi.append(Birlesim{static_cast<float>(birimX + i), static_cast<float>(birimZ + k),
                                     static_cast<float>(birimX + i + 1), static_cast<float>(birimZ + k)});
        }
    }
    QHash<qint64, float> golge;
    const auto iceride = [&](int i, int j) {
        const qint64 k = anahtar(i, j);
        const auto it = golge.constFind(k);
        if (it != golge.cend())
            return *it;
        const float x = minX + static_cast<float>(i) * COZUNURLUK;
        const float z = minZ + static_cast<float>(j) * COZUNURLUK;
        float d = kiyi.first().uzaklik(x, z); // Kotlin minOf: boşta NoSuchElementException
        for (qsizetype r = 1; r < kiyi.size(); ++r)
            d = minF(d, kiyi[r].uzaklik(x, z));
        const float v = coerceIn(d / KIYI, 0.0f, 1.0f);
        golge.insert(k, v);
        return v;
    };
    const auto tam = [&](int i, int j) {
        return iceride(i, j) >= 1.0f && iceride(i + 1, j) >= 1.0f && iceride(i, j + 1) >= 1.0f
            && iceride(i + 1, j + 1) >= 1.0f;
    };

    ZeminKapagi cikti{renk, tepe, {}, {}, {}};
    QHash<qint64, quint32> koseNo;
    const auto kose = [&](int i, int j) {
        const qint64 k = anahtar(i, j);
        const auto it = koseNo.constFind(k);
        if (it != koseNo.cend())
            return *it;
        cikti.konumlar << minX + static_cast<float>(i) * COZUNURLUK << tepe + KALDIRMA
                       << minZ + static_cast<float>(j) * COZUNURLUK;
        cikti.iceride << iceride(i, j);
        const auto no = static_cast<quint32>(cikti.konumlar.size() / 3 - 1);
        koseNo.insert(k, no);
        return no;
    };
    // Yukarı bakar: (x0, z0), (x0, z1), (x1, z1) ve (x0, z0), (x1, z1), (x1, z0).
    const auto dortgen = [&](int i0, int j0, int i1, int j1) {
        const quint32 a = kose(i0, j0);
        const quint32 b = kose(i0, j1);
        const quint32 c = kose(i1, j1);
        const quint32 d = kose(i1, j0);
        cikti.indeksler << a << b << c << a << c << d;
    };
    std::vector<bool> kullanilan(static_cast<std::size_t>(w) * std::size_t(h));
    const auto hucre = [&](int i, int j) { return std::size_t(j * w + i); };
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            if (!kapakta[hucre(i, j)] || kullanilan[hucre(i, j)])
                continue;
            if (!tam(i, j)) {
                kullanilan[hucre(i, j)] = true;
                dortgen(i, j, i + 1, j + 1);
                continue;
            }
            // x boyunca tam hücrelerden bir koşu, sonra aynı koşuyu taşıyan satırlar kadar aşağı.
            int i1 = i + 1;
            while (i1 < w && kapakta[hucre(i1, j)] && !kullanilan[hucre(i1, j)] && tam(i1, j))
                ++i1;
            int j1 = j + 1;
            while (j1 < h) {
                bool hepsi = true;
                for (int ii = i; ii < i1; ++ii) {
                    if (!(kapakta[hucre(ii, j1)] && !kullanilan[hucre(ii, j1)] && tam(ii, j1))) {
                        hepsi = false;
                        break;
                    }
                }
                if (!hepsi)
                    break;
                ++j1;
            }
            for (int jj = j; jj < j1; ++jj) {
                for (int ii = i; ii < i1; ++ii)
                    kullanilan[hucre(ii, jj)] = true;
            }
            dortgen(i, j, i1, j1);
        }
    }
    if (cikti.indeksler.isEmpty())
        return std::nullopt;
    return cikti;
}

} // namespace

// Kotlin: Ground.of + Ground.init
Zemin Zemin::kur(const QList<Levha>& levhalar, const QList<int>& renkler, float offX, float offY, float offZ)
{
    QList<Levha> tasinan;
    tasinan.reserve(levhalar.size());
    for (const Levha& s : levhalar) {
        Levha t = s;
        t.merkezX = s.merkezX + offX;
        t.merkezZ = s.merkezZ + offZ;
        t.tabanY = s.tabanY + offY;
        tasinan.append(t);
    }
    Zemin z{tasinan, renkler, 0.0f, 0.0f, 0.0f, 0.0f};
    z.minX = enKucuk(tasinan, [](const Levha& s) { return s.minX(); });
    z.maxX = enBuyuk(tasinan, [](const Levha& s) { return s.maxX(); });
    z.minZ = enKucuk(tasinan, [](const Levha& s) { return s.minZ(); });
    z.maxZ = enBuyuk(tasinan, [](const Levha& s) { return s.maxZ(); });
    return z;
}

// Kotlin: Ground.near
bool Zemin::yakin(const Zemin& diger, float d) const
{
    return minX <= diger.maxX + d && diger.minX <= maxX + d && minZ <= diger.maxZ + d && diger.minZ <= maxZ + d;
}

// Kotlin: Ground.at
QList<Levha> Zemin::tepede(float tepe, int renk) const
{
    QList<Levha> cikti;
    for (qsizetype i = 0; i < levhalar.size(); ++i) {
        if (levhalar[i].tepe() == tepe && renkler[i] == renk)
            cikti.append(levhalar[i]);
    }
    return cikti;
}

// Kotlin: GroundCaps.of(own, neighbours)
QList<ZeminKapagi> kapaklar(const Zemin& kendi, const QList<Zemin>& komsular)
{
    QList<const Zemin*> yakinlar;
    for (const Zemin& g : komsular) {
        if (&g != &kendi && g.yakin(kendi, 1.0f))
            yakinlar.append(&g);
    }
    // Kotlin: (top to colour) çiftleri, distinct (Float.equals: bitler), sonra tepe ve renge göre.
    QList<std::pair<float, int>> turler;
    for (qsizetype i = 0; i < kendi.levhalar.size(); ++i) {
        const float tepe = kendi.levhalar[i].tepe();
        if (!(tepe >= 0.0f))
            continue;
        const std::pair<float, int> tur{tepe, kendi.renkler[i]};
        const bool var = std::any_of(turler.cbegin(), turler.cend(), [&](const std::pair<float, int>& t) {
            return compareF(t.first, tur.first) == 0 && t.second == tur.second;
        });
        if (!var)
            turler.append(tur);
    }
    kararliSirala(turler, [](const std::pair<float, int>& t) { return t; });
    QList<ZeminKapagi> cikti;
    for (const auto& [tepe, renk] : std::as_const(turler)) {
        const QList<Levha> benim = kendi.tepede(tepe, renk);
        constexpr float ERISIM = ERIM + KIYI + 2.0f;
        const float x0 = enKucuk(benim, [](const Levha& s) { return s.minX(); }) - ERISIM;
        const float x1 = enBuyuk(benim, [](const Levha& s) { return s.maxX(); }) + ERISIM;
        const float z0 = enKucuk(benim, [](const Levha& s) { return s.minZ(); }) - ERISIM;
        const float z1 = enBuyuk(benim, [](const Levha& s) { return s.maxZ(); }) + ERISIM;
        QList<Levha> onlarin;
        for (const Zemin* g : std::as_const(yakinlar)) {
            for (const Levha& s : g->tepede(tepe, renk)) {
                if (s.maxX() >= x0 && s.minX() <= x1 && s.maxZ() >= z0 && s.minZ() <= z1)
                    onlarin.append(s);
            }
        }
        if (std::optional<ZeminKapagi> k = kapak(benim, onlarin, tepe, renk))
            cikti.append(std::move(*k));
    }
    return cikti;
}

// Kotlin: GroundCaps.merged. groupBy ekleme sırasını korur; anahtarlar (renk, tepe) Pair.equals ile (tepe bitleri).
QList<ZeminKapagi> birlestir(const QList<ZeminKapagi>& kapaklar)
{
    struct Obek {
        int renk;
        float tepe;
        QList<qsizetype> uyeler;
    };
    QList<Obek> obekler;
    for (qsizetype i = 0; i < kapaklar.size(); ++i) {
        const ZeminKapagi& k = kapaklar[i];
        auto it = std::find_if(obekler.begin(), obekler.end(), [&](const Obek& o) {
            return o.renk == k.renk && compareF(o.tepe, k.tepe) == 0;
        });
        if (it == obekler.end())
            obekler.append(Obek{k.renk, k.tepe, {i}});
        else
            it->uyeler.append(i);
    }
    kararliSirala(obekler, [](const Obek& o) { return std::pair(o.tepe, o.renk); });
    QList<ZeminKapagi> cikti;
    cikti.reserve(obekler.size());
    for (const Obek& o : std::as_const(obekler)) {
        if (o.uyeler.size() == 1) {
            cikti.append(kapaklar[o.uyeler.first()]);
            continue;
        }
        ZeminKapagi b{o.renk, o.tepe, {}, {}, {}};
        quint32 v = 0;
        for (qsizetype i : o.uyeler) {
            const ZeminKapagi& k = kapaklar[i];
            b.konumlar += k.konumlar;
            b.iceride += k.iceride;
            for (quint32 indeks : k.indeksler)
                b.indeksler.append(indeks + v);
            v += static_cast<quint32>(k.iceride.size());
        }
        cikti.append(std::move(b));
    }
    return cikti;
}

} // namespace kelam::orman::ZeminKapaklari
