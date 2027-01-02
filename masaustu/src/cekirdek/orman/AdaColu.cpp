#include "cekirdek/orman/AdaColu.h"

#include "cekirdek/orman/DogaOrmani.h"
#include "cekirdek/orman/DogaSahnesi.h"
#include "cekirdek/orman/Fdlibm.h"
#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/KurulukMaskesi.h"

#include <QHash>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace kelam::orman {

namespace {

constexpr float FLOAT_EN_BUYUK = std::numeric_limits<float>::max();
constexpr float NAN_F = std::numeric_limits<float>::quiet_NaN();

// ---- Kum parçalarını birleştirme (join).
// Kotlin: PASS. Yol yalnız yeşil gövdelerin (ve bugünün yerinin) kumun en az bu kadarını bıraktığı yerden geçer...
constexpr float GECIT = 0.75f;
// Kotlin: NARROW_PASS. ...ya da geçemezse bu kadarını: çizgisi boyunca yine kum, yanı daha ince.
constexpr float DAR_GECIT = 0.52f;
// Kotlin: SPECK. Hiçbir yolun erişemediği kum kırıntısı buna söner: yarının altı, çimen okunur...
constexpr float KIRINTI = 0.45f;
// Kotlin: SPECK_TEXELS. ...hiçbir kuru ağacın çevresinde olmayan en çok bu kadar texellik parça da.
constexpr int KIRINTI_TEXEL = 12;
// Kotlin: SAND_SAVING. Tam kumda yürümek bu kadar daha ucuz (yol var olan çölü izler)...
constexpr float KUM_INDIRIMI = 0.7f;
// Kotlin: SHORE_BAND, SHORE_FACTOR. ...seviyesinin kıyısına bu kadar yakınsa maliyetin bu kadarı...
constexpr float KIYI_KUSAGI = 1.2f;
constexpr float KIYI_CARPANI = 0.7f;
// Kotlin: TRUNK_COST. ...bir gövdenin yanında en çok bu kadar fazlası...
constexpr float GOVDE_MALIYETI = 2.0f;
// Kotlin: CLIMB_COST. ...ve tek seviyelik basamağı tırmanmak bu kadar yürümek kadar.
constexpr float TIRMANMA_MALIYETI = 6.0f;
// Kotlin: NO_RUN. Tırmanılacak basamak boyu yok.
constexpr int KOSU_YOK = std::numeric_limits<int>::min();
// Kotlin: MEANDER. Yolun birim maliyeti ripple ile iki yana bu kadar oynar.
constexpr float KIVRIM = 0.45f;
// Kotlin: BAND_SWELL. Kuşak yere göre ortasından bu kadar geniş (ya da dar).
constexpr float KUSAK_SISMESI = 0.18f;
// Kotlin: MAX_JOINS. Bir adada en çok bu kadar yol.
constexpr int EN_COK_YOL = 32;
// Kotlin: NEIGHBOURS. Dört yan komşu (i, j), sonra dört çapraz.
constexpr int KOMSULAR[16] = {-1, 0, 1, 0, 0, -1, 0, 1, -1, -1, 1, -1, -1, 1, 1, 1};

// Kotlin: IslandDesert.ripple. Dünya (x, z) üstünde birkaç birimlik yavaş dalga, -1..1; fdlibm ile her aygıtta aynı.
float dalgacik(float x, float z)
{
    const double a = fdlibm::sin(0.9 * static_cast<double>(x) + 1.2 * fdlibm::sin(0.6 * static_cast<double>(z)));
    const double b = fdlibm::sin(0.8 * static_cast<double>(z) - 0.7 * static_cast<double>(x) + 2.1);
    return static_cast<float>(0.6 * a + 0.4 * b);
}

bool nanMi(float f)
{
    return f != f;
}

// Kotlin: TexelHeap. Texellerin maliyete göre ikili en-küçük yığını; eşitlikte küçük texel önce: yollar şansa
// bağlı değil.
class TexelYigini {
public:
    explicit TexelYigini(int kapasite)
        : texel_(std::size_t(kapasite))
        , anahtar_(std::size_t(kapasite))
    {
    }

    int boyut() const { return boyut_; }

    void it(int t, float k)
    {
        if (std::size_t(boyut_) == texel_.size()) {
            texel_.resize(std::size_t(boyut_) * 2);
            anahtar_.resize(std::size_t(boyut_) * 2);
        }
        texel_[std::size_t(boyut_)] = t;
        anahtar_[std::size_t(boyut_)] = k;
        int c = boyut_++;
        while (c > 0) {
            const int p = (c - 1) / 2;
            if (!kucuk(c, p))
                break;
            degistir(c, p);
            c = p;
        }
    }

    int al()
    {
        const int ust = texel_[0];
        --boyut_;
        if (boyut_ > 0) {
            texel_[0] = texel_[std::size_t(boyut_)];
            anahtar_[0] = anahtar_[std::size_t(boyut_)];
            int c = 0;
            while (true) {
                const int l = 2 * c + 1;
                const int r = l + 1;
                int m = c;
                if (l < boyut_ && kucuk(l, m))
                    m = l;
                if (r < boyut_ && kucuk(r, m))
                    m = r;
                if (m == c)
                    break;
                degistir(c, m);
                c = m;
            }
        }
        return ust;
    }

private:
    bool kucuk(int a, int b) const
    {
        const float ka = anahtar_[std::size_t(a)];
        const float kb = anahtar_[std::size_t(b)];
        return ka < kb || (ka == kb && texel_[std::size_t(a)] < texel_[std::size_t(b)]);
    }

    void degistir(int a, int b)
    {
        std::swap(texel_[std::size_t(a)], texel_[std::size_t(b)]);
        std::swap(anahtar_[std::size_t(a)], anahtar_[std::size_t(b)]);
    }

    std::vector<int> texel_;
    std::vector<float> anahtar_;
    int boyut_ = 0;
};

} // namespace

// Kotlin: IslandDesert'in fill, join, pieces, cheapestPath, stepRun, paint, soften, overLip, edge, distances'ı.
struct AdaColuKurucu {
    // Kotlin: Pieces
    struct Parcalar {
        std::vector<int> ait; // of
        int sayi;             // count
    };

    AdaColu& c;
    const DogaAdasi& ada;
    const int en;
    const int boy;
    const int n;
    std::vector<float>& deger;

    AdaColuKurucu(AdaColu& colu, const DogaAdasi& a)
        : c(colu)
        , ada(a)
        , en(colu.en_)
        , boy(colu.boy_)
        , n(colu.en_ * colu.boy_)
        , deger(colu.degerler_)
    {
    }

    float cx(int t) const { return c.minX_ + (static_cast<float>(t % en) + 0.5f) * c.hucreX_; }
    float cz(int t) const { return c.minZ_ + (static_cast<float>(t / en) + 0.5f) * c.hucreZ_; }

    // Kotlin: isSand. Maskede kum görünür mü: en az yarısı, baytı yuvarlandığı gibi.
    static bool kumMu(float v) { return toIntF(coerceIn(v, 0.0f, 1.0f) * 255.0f + 0.5f) >= 128; }

    // Kotlin: fill
    void doldur(const QList<KuruYer>& kuru)
    {
        const DogaArazisi& arazi = ada.arazi();
        // Her texelde yukarıdan görülen seviye (ada dışında NaN).
        std::vector<float> seviye(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t)
            seviye[std::size_t(t)] = AdaColu::tepe(arazi, cx(t), cz(t));
        // Her seviyenin kurumuş ağaçları tek şekil; her texelde ona dalgalı işaretli uzaklık.
        QList<float> seviyeler; // Kotlin: dry.map { it.y }.distinct(): Float.equals (bitler)
        for (const KuruYer& k : kuru) {
            const bool var = std::any_of(seviyeler.cbegin(), seviyeler.cend(),
                                         [&](float y) { return compareF(y, k.y) == 0; });
            if (!var)
                seviyeler.append(k.y);
        }
        std::vector<KumSekli> sekiller;
        sekiller.reserve(std::size_t(seviyeler.size()));
        for (float y : std::as_const(seviyeler)) {
            QList<KuruYer> bu;
            for (const KuruYer& k : kuru) {
                if (k.y == y)
                    bu.append(k);
            }
            sekiller.emplace_back(bu);
        }
        std::vector<float> erisim(static_cast<std::size_t>(n), FLOAT_EN_BUYUK); // reachOut
        for (int t = 0; t < n; ++t) {
            const float h = seviye[std::size_t(t)];
            if (nanMi(h))
                continue;
            qsizetype k = -1;
            for (qsizetype i = 0; i < seviyeler.size(); ++i) {
                if (std::fabs(seviyeler[i] - h) < AdaColu::SEVIYE_PAYI) {
                    k = i;
                    break;
                }
            }
            if (k < 0)
                continue;
            const float x = cx(t);
            const float z = cz(t);
            const float d = sekiller[std::size_t(k)].uzaklik(x, z) + KurulukMaskesi::dalga(x + ada.offX(), z + ada.offZ());
            deger[std::size_t(t)] = 1.0f - KurulukMaskesi::yumusakBasamak(0.0f, KurulukMaskesi::SONUM, d);
            erisim[std::size_t(t)] = maxF(0.0f, d);
        }
        // Kıyıya uzanma: hem kuma hem seviyesinin kenarına yakın texeller.
        std::vector<bool> kenar(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t)
            kenar[std::size_t(t)] = kenarda(seviye, t);
        const std::vector<float> kiyi = uzakliklar(seviye, kenar);
        for (int t = 0; t < n; ++t) {
            const std::size_t u = std::size_t(t);
            if (nanMi(seviye[u]) || erisim[u] == FLOAT_EN_BUYUK || deger[u] >= 1.0f)
                continue;
            const float kosu = 1.0f
                - KurulukMaskesi::yumusakBasamak(AdaColu::KENAR_ERIMI, AdaColu::KENAR_ERIMI + AdaColu::UZANMA_SONUMU,
                                                 kiyi[u] + erisim[u]);
            if (kosu > deger[u])
                deger[u] = kosu;
        }
        yumusat(seviye);
        // Yeşil gövdelerin çevresinde çimen.
        QList<Yer> yesil;
        for (const Dikim& d : ada.dikimler()) {
            if (d.tamam)
                yesil.append(d.yer);
        }
        std::vector<float> yesilAciklik(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t) {
            if (nanMi(seviye[std::size_t(t)])) {
                yesilAciklik[std::size_t(t)] = 0.0f;
                continue;
            }
            const float x = cx(t);
            const float z = cz(t);
            float a = 1.0f;
            for (const Yer& g : std::as_const(yesil))
                a *= AdaColu::aciklik(g.x, g.z, x, z);
            yesilAciklik[std::size_t(t)] = a;
        }
        for (int t = 0; t < n; ++t)
            deger[std::size_t(t)] *= yesilAciklik[std::size_t(t)];
        // Tek çöl: kopuk parçalar ana çöle bağlanır, önce ekranların gösterdiği gibi bugünün yeri yeşil tutularak,
        // sonra tutulmadan.
        const Dikim* capa = nullptr;
        for (const Dikim& d : ada.dikimler()) {
            if (!d.tamam) {
                capa = &d;
                break;
            }
        }
        const std::optional<Yer> bugun = ada.sonrakiYesil();
        if (bugun)
            birlestir(seviye, kiyi, yesilAciklik, capa->yer, bugun);
        birlestir(seviye, kiyi, yesilAciklik, capa->yer, std::nullopt);
        dudakAsiri(seviye);
    }

    // Kotlin: join
    void birlestir(const std::vector<float>& seviye, const std::vector<float>& kiyi,
                   const std::vector<float>& yesilAciklik, const Yer& capa, const std::optional<Yer>& koru)
    {
        std::vector<float> koruAciklik(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t)
            koruAciklik[std::size_t(t)] = koru ? AdaColu::aciklik(koru->x, koru->z, cx(t), cz(t)) : 1.0f;
        const auto texel = [&](float x, float z) {
            int j = toIntF((z - c.minZ_) / c.hucreZ_);
            int i = toIntF((x - c.minX_) / c.hucreX_);
            j = j < 0 ? 0 : (j > boy - 1 ? boy - 1 : j);
            i = i < 0 ? 0 : (i > en - 1 ? en - 1 : i);
            return j * en + i;
        };
        const int capaT = texel(capa.x, capa.z);
        std::vector<int> kuruT;
        for (const Dikim& d : ada.dikimler()) {
            if (!d.tamam)
                kuruT.push_back(texel(d.yer.x, d.yer.z));
        }
        const auto kumParcalari = [&] {
            std::vector<bool> iceride(static_cast<std::size_t>(n));
            for (int t = 0; t < n; ++t)
                iceride[std::size_t(t)] = kumMu(deger[std::size_t(t)] * koruAciklik[std::size_t(t)]);
            return parcalar(seviye, iceride);
        };
        const auto kuruTutanlar = [&](const Parcalar& p) {
            std::vector<bool> tutan(static_cast<std::size_t>(p.sayi));
            for (int t : kuruT) {
                if (p.ait[std::size_t(t)] >= 0)
                    tutan[std::size_t(p.ait[std::size_t(t)])] = true;
            }
            return tutan;
        };
        // Yol kalmadı: hiçbir kuru ağacın çevresinde olmayan gevşek kum söner.
        const auto gevsekSoner = [&](const Parcalar& p, int ana, const std::vector<bool>& tutan) {
            for (int t = 0; t < n; ++t) {
                const int a = p.ait[std::size_t(t)];
                if (a >= 0 && a != ana && !tutan[std::size_t(a)])
                    deger[std::size_t(t)] = minF(deger[std::size_t(t)], KIRINTI / koruAciklik[std::size_t(t)]);
            }
        };
        for (int tekrar = 0; tekrar < EN_COK_YOL; ++tekrar) {
            Parcalar parca = kumParcalari();
            if (parca.sayi <= 1)
                return;
            // Kendi başına ve hiçbir kuru ağacın çevresinde olmayan birkaç texellik kum kendi çölü değildir: yol
            // kazanmak yerine kumun altına söner.
            std::vector<int> boyut(static_cast<std::size_t>(parca.sayi));
            for (int t = 0; t < n; ++t) {
                if (parca.ait[std::size_t(t)] >= 0)
                    ++boyut[std::size_t(parca.ait[std::size_t(t)])];
            }
            std::vector<bool> kuruTutan = kuruTutanlar(parca);
            std::vector<bool> kirinti(static_cast<std::size_t>(parca.sayi));
            int kirintiSayisi = 0;
            for (int p = 0; p < parca.sayi; ++p) {
                if (boyut[std::size_t(p)] <= KIRINTI_TEXEL && !kuruTutan[std::size_t(p)]
                    && parca.ait[std::size_t(capaT)] != p) {
                    kirinti[std::size_t(p)] = true;
                    ++kirintiSayisi;
                }
            }
            if (kirintiSayisi > 0 && kirintiSayisi < parca.sayi) {
                for (int t = 0; t < n; ++t) {
                    const int a = parca.ait[std::size_t(t)];
                    if (a >= 0 && kirinti[std::size_t(a)])
                        deger[std::size_t(t)] = minF(deger[std::size_t(t)], KIRINTI / koruAciklik[std::size_t(t)]);
                }
                parca = kumParcalari();
                if (parca.sayi <= 1)
                    return;
                kuruTutan = kuruTutanlar(parca);
            }
            // Ana parça: çapadaki ya da ona en yakın.
            int ana = parca.ait[std::size_t(capaT)];
            if (ana < 0) {
                float enIyi = FLOAT_EN_BUYUK;
                for (int t = 0; t < n; ++t) {
                    if (parca.ait[std::size_t(t)] < 0)
                        continue;
                    const float d = (cx(t) - capa.x) * (cx(t) - capa.x) + (cz(t) - capa.z) * (cz(t) - capa.z);
                    if (d < enIyi) {
                        enIyi = d;
                        ana = parca.ait[std::size_t(t)];
                    }
                }
            }
            // Gövdeler tam kuşağa yer bırakmayacak kadar yakınsa yine kum görünen daha dar bir geçit.
            std::vector<int> kosular(static_cast<std::size_t>(n), KOSU_YOK);
            std::optional<std::vector<int>> yol =
                enUcuzYol(seviye, kiyi, yesilAciklik, koruAciklik, parca.ait, ana, GECIT, kosular);
            if (!yol)
                yol = enUcuzYol(seviye, kiyi, yesilAciklik, koruAciklik, parca.ait, ana, DAR_GECIT, kosular);
            if (!yol) {
                // Bir yolun erişebileceği bir şey kalmadı. Kuru ağaçsız gevşek kum söner; daha yüksek basamaklarla
                // çevrili bir kuru ağacın yaması kendi çölü olarak kalır.
                gevsekSoner(parca, ana, kuruTutan);
                return;
            }
            boya(seviye, yesilAciklik, *yol, kosular);
        }
        // Yollar bitti (hiç görülmedi): gevşek kum, hiçbirinin erişemediği gibi söner.
        const Parcalar parca = kumParcalari();
        if (parca.sayi <= 1)
            return;
        gevsekSoner(parca, parca.ait[std::size_t(capaT)], kuruTutanlar(parca));
    }

    // Kotlin: pieces. iceride'nin tuttuğu zemin texellerinin parçaları, bakanın gördüğü gibi: tek seviyenin texelleri
    // 4-bağlı yamalar; tek basamak (BASAMAK) ayrı seviyelerdeki iki yama o basamağın en az BASAMAK_BAGI kadarı
    // boyunca buluşuyorsa tek parça. Her texelin parçası ya da -1.
    Parcalar parcalar(const std::vector<float>& seviye, const std::vector<bool>& iceride) const
    {
        std::vector<int> yama(static_cast<std::size_t>(n), -1);
        std::vector<int> yigin(static_cast<std::size_t>(n));
        int yamalar = 0;
        for (int s = 0; s < n; ++s) {
            if (yama[std::size_t(s)] >= 0 || nanMi(seviye[std::size_t(s)]) || !iceride[std::size_t(s)])
                continue;
            yama[std::size_t(s)] = yamalar;
            int ust = 0;
            yigin[std::size_t(ust++)] = s;
            while (ust > 0) {
                const int t = yigin[std::size_t(--ust)];
                const int i = t % en;
                const int j = t / en;
                for (int k = 0; k < 4; ++k) {
                    const int a = i + KOMSULAR[2 * k];
                    const int b = j + KOMSULAR[2 * k + 1];
                    if (a < 0 || b < 0 || a >= en || b >= boy)
                        continue;
                    const int o = b * en + a;
                    if (yama[std::size_t(o)] >= 0 || seviye[std::size_t(o)] != seviye[std::size_t(t)]
                        || !iceride[std::size_t(o)])
                        continue;
                    yama[std::size_t(o)] = yamalar;
                    yigin[std::size_t(ust++)] = o;
                }
            }
            ++yamalar;
        }
        // Her iki yamanın paylaştığı tek seviyelik basamak boyu (sıralı çiftler: harita sırası önemsiz).
        QList<qint64> ciftler;
        QList<float> boylar;
        QHash<qint64, qsizetype> sira;
        for (int t = 0; t < n; ++t) {
            if (yama[std::size_t(t)] < 0)
                continue;
            for (int yan = 0; yan <= 1; ++yan) {
                const int o = yan == 0 ? (t % en < en - 1 ? t + 1 : -1) : (t + en < n ? t + en : -1);
                if (o < 0 || yama[std::size_t(o)] < 0
                    || std::fabs(seviye[std::size_t(o)] - seviye[std::size_t(t)]) != AdaColu::BASAMAK)
                    continue;
                const int y1 = yama[std::size_t(t)];
                const int y2 = yama[std::size_t(o)];
                const qint64 anahtar = qint64(std::min(y1, y2)) * n + std::max(y1, y2);
                auto it = sira.find(anahtar);
                if (it == sira.end()) {
                    ciftler.append(anahtar);
                    boylar.append(0.0f);
                    it = sira.insert(anahtar, ciftler.size() - 1);
                }
                boylar[*it] = boylar[*it] + (yan == 0 ? c.hucreZ_ : c.hucreX_);
            }
        }
        std::vector<int> kokler(static_cast<std::size_t>(yamalar));
        for (int i = 0; i < yamalar; ++i)
            kokler[std::size_t(i)] = i;
        const auto bul = [&](int a) {
            int x = a;
            while (kokler[std::size_t(x)] != x)
                x = kokler[std::size_t(x)];
            return x;
        };
        for (qsizetype k = 0; k < ciftler.size(); ++k) {
            if (boylar[k] < AdaColu::BASAMAK_BAGI - 1e-3f)
                continue;
            const int a = bul(int(ciftler[k] / n));
            const int b = bul(int(ciftler[k] % n));
            if (a != b)
                kokler[std::size_t(std::max(a, b))] = std::min(a, b);
        }
        std::vector<int> numara(static_cast<std::size_t>(yamalar), -1);
        int sayi = 0;
        std::vector<int> ait(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t) {
            if (yama[std::size_t(t)] < 0) {
                ait[std::size_t(t)] = -1;
                continue;
            }
            const int r = bul(yama[std::size_t(t)]);
            if (numara[std::size_t(r)] < 0)
                numara[std::size_t(r)] = sayi++;
            ait[std::size_t(t)] = numara[std::size_t(r)];
        }
        return Parcalar{std::move(ait), sayi};
    }

    // Kotlin: cheapestPath. ana parçadan herhangi başka bir parçaya en ucuz texel yolu, o parçanın kenarından ana
    // parçanınkine (iki uç dahil); erişilemiyorsa boş.
    std::optional<std::vector<int>> enUcuzYol(const std::vector<float>& seviye, const std::vector<float>& kiyi,
                                              const std::vector<float>& yesilAciklik,
                                              const std::vector<float>& koruAciklik, const std::vector<int>& parca,
                                              int ana, float gecit, std::vector<int>& kosular) const
    {
        // Başka bir parçanın kumu hep açık: yol orada biter.
        const auto acik = [&](int t) {
            const std::size_t u = std::size_t(t);
            return !nanMi(seviye[u]) && (yesilAciklik[u] * koruAciklik[u] >= gecit || parca[u] >= 0);
        };
        // Bir texele girmenin yürünen birim başına maliyeti.
        std::vector<float> agirlik(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t) {
            const std::size_t u = std::size_t(t);
            if (!acik(t)) {
                agirlik[u] = FLOAT_EN_BUYUK;
                continue;
            }
            const float kum = deger[u] * koruAciklik[u];
            const float kiyida = kiyi[u] <= KIYI_KUSAGI ? KIYI_CARPANI : 1.0f;
            // Zemin üstünde yavaş bir dalga: yol düz gitmez, kum sürüklenir gibi kıvrılır.
            const float x = c.minX_ + (static_cast<float>(t % en) + 0.5f) * c.hucreX_ + ada.offX();
            const float z = c.minZ_ + (static_cast<float>(t / en) + 0.5f) * c.hucreZ_ + ada.offZ();
            const float surukleme = 1.0f + KIVRIM * dalgacik(x, z);
            agirlik[u] = (1.0f - KUM_INDIRIMI * coerceIn(kum, 0.0f, 1.0f)) * kiyida * surukleme
                + GOVDE_MALIYETI * (1.0f - yesilAciklik[u] * koruAciklik[u]);
        }
        std::vector<float> maliyet(static_cast<std::size_t>(n), FLOAT_EN_BUYUK);
        std::vector<int> nereden(static_cast<std::size_t>(n), -1);
        TexelYigini yigin(n);
        for (int t = 0; t < n; ++t) {
            if (parca[std::size_t(t)] == ana) {
                maliyet[std::size_t(t)] = 0.0f;
                yigin.it(t, 0.0f);
            }
        }
        const float capraz = kok(c.hucreX_ * c.hucreX_ + c.hucreZ_ * c.hucreZ_);
        while (yigin.boyut() > 0) {
            const int t = yigin.al();
            const float m = maliyet[std::size_t(t)];
            if (parca[std::size_t(t)] >= 0 && parca[std::size_t(t)] != ana) {
                std::vector<int> cikti;
                int at = t;
                while (at >= 0) {
                    cikti.push_back(at);
                    at = nereden[std::size_t(at)];
                }
                return cikti;
            }
            const int i = t % en;
            const int j = t / en;
            for (int k = 0; k < 8; ++k) {
                const int di = KOMSULAR[2 * k];
                const int dj = KOMSULAR[2 * k + 1];
                const int a = i + di;
                const int b = j + dj;
                if (a < 0 || b < 0 || a >= en || b >= boy)
                    continue;
                const int o = b * en + a;
                if (agirlik[std::size_t(o)] == FLOAT_EN_BUYUK || parca[std::size_t(o)] == ana)
                    continue;
                const bool tirmanma = seviye[std::size_t(o)] != seviye[std::size_t(t)];
                if (di != 0 && dj != 0) {
                    // Çapraz yalnız tek seviyede, onun iki açık texelinin yanından.
                    const int p = j * en + a;
                    const int q = b * en + i;
                    if (tirmanma || !acik(p) || !acik(q) || seviye[std::size_t(p)] != seviye[std::size_t(t)]
                        || seviye[std::size_t(q)] != seviye[std::size_t(t)])
                        continue;
                }
                // Yalnız tek seviyelik basamaktan, geçişin yanında BASAMAK_BAGI boyunca düz ve açık yerden.
                int kosu = KOSU_YOK;
                if (tirmanma) {
                    if (std::fabs(seviye[std::size_t(o)] - seviye[std::size_t(t)]) != AdaColu::BASAMAK)
                        continue;
                    kosu = basamakKosusu(seviye, t, o, di, dj, gecit, yesilAciklik, koruAciklik, parca);
                    if (kosu == KOSU_YOK)
                        continue;
                }
                const float adim = (di != 0 && dj != 0) ? capraz : (di != 0 ? c.hucreX_ : c.hucreZ_);
                const float v = m + adim * agirlik[std::size_t(o)] + (tirmanma ? TIRMANMA_MALIYETI : 0.0f);
                if (v < maliyet[std::size_t(o)]) {
                    maliyet[std::size_t(o)] = v;
                    nereden[std::size_t(o)] = t;
                    kosular[std::size_t(o)] = kosu;
                    yigin.it(o, v);
                }
            }
        }
        return std::nullopt;
    }

    // Kotlin: stepRun(di). Boyunca di yönünde geçilen bir basamağın BASAMAK_BAGI'nı kaç texel yapar.
    int basamakKosusu(int di) const
    {
        return toIntF(std::ceil(AdaColu::BASAMAK_BAGI / (di != 0 ? c.hucreZ_ : c.hucreX_) - 1e-3f));
    }

    // Kotlin: stepRun(level, t, o, …). t ile yan komşusu o arasındaki basamak boyunca kumun üstünden geçebileceği yer:
    // geçişi içine alan, en ortadaki kosu'luk pencerenin t'den kayması; yoksa KOSU_YOK.
    int basamakKosusu(const std::vector<float>& seviye, int t, int o, int di, int dj, float gecit,
                      const std::vector<float>& yesilAciklik, const std::vector<float>& koruAciklik,
                      const std::vector<int>& parca) const
    {
        const int kosu = basamakKosusu(di);
        const int boyunca = di != 0 ? en : 1;
        const int ti = t % en;
        const int tj = t / en;
        const auto tamam = [&](int k) {
            const int ki = ti + (di != 0 ? 0 : k);
            const int kj = tj + (di != 0 ? k : 0);
            if (ki < 0 || kj < 0 || ki >= en || kj >= boy)
                return false;
            if (ki + di < 0 || kj + dj < 0 || ki + di >= en || kj + dj >= boy)
                return false;
            const std::size_t p = std::size_t(t + k * boyunca);
            const std::size_t q = std::size_t(o + k * boyunca);
            if (seviye[p] != seviye[std::size_t(t)] || seviye[q] != seviye[std::size_t(o)])
                return false;
            return (yesilAciklik[p] * koruAciklik[p] >= gecit || parca[p] >= 0)
                && (yesilAciklik[q] * koruAciklik[q] >= gecit || parca[q] >= 0);
        };
        std::vector<bool> iyi(static_cast<std::size_t>(2 * kosu - 1));
        for (int i = 0; i < 2 * kosu - 1; ++i)
            iyi[std::size_t(i)] = tamam(i - (kosu - 1));
        if (!iyi[std::size_t(kosu - 1)])
            return KOSU_YOK;
        // 0 kaymasını tutan kosu'luk pencereler, en ortadaki önce (eşitlikte küçük kayma: kararlı sıralama).
        QList<int> baslar;
        for (int k = -(kosu - 1); k <= 0; ++k)
            baslar.append(k);
        kararliSirala(baslar, [&](int k) { return std::abs(2 * k + kosu - 1); });
        for (int k0 : std::as_const(baslar)) {
            bool hepsi = true;
            for (int i = k0; i < k0 + kosu; ++i) {
                if (!iyi[std::size_t(i + kosu - 1)]) {
                    hepsi = false;
                    break;
                }
            }
            if (hepsi)
                return k0;
        }
        return KOSU_YOK;
    }

    // Kotlin: paint. yol boyunca bir kum kuşağı: çizgisinden KUSAK_ICI içinde tam, KUSAK_DISI'na dek sönen, kenarı
    // yamalarınki gibi dalgalı; her texel onu yalnız kendi seviyesindeki çizgi parçalarından alır. Yol bir basamak
    // tırmandığı yerde kuşak basamak boyunca iki yanda da kosular'ın tuttuğu kadar uzanır.
    void boya(const std::vector<float>& seviye, const std::vector<float>& yesilAciklik, const std::vector<int>& yol,
              const std::vector<int>& kosular)
    {
        std::vector<float> yakin(static_cast<std::size_t>(n), FLOAT_EN_BUYUK);
        const int erisimI = toIntF(std::ceil((AdaColu::KUSAK_DISI + KUSAK_SISMESI) / c.hucreX_)) + 1;
        const int erisimJ = toIntF(std::ceil((AdaColu::KUSAK_DISI + KUSAK_SISMESI) / c.hucreZ_)) + 1;
        const auto cizgi = [&](int a, int b) {
            const float ax = c.minX_ + (static_cast<float>(a % en) + 0.5f) * c.hucreX_;
            const float az = c.minZ_ + (static_cast<float>(a / en) + 0.5f) * c.hucreZ_;
            const float bx = c.minX_ + (static_cast<float>(b % en) + 0.5f) * c.hucreX_;
            const float bz = c.minZ_ + (static_cast<float>(b / en) + 0.5f) * c.hucreZ_;
            const int i0 = std::max(0, std::min(a % en, b % en) - erisimI);
            const int i1 = std::min(en - 1, std::max(a % en, b % en) + erisimI);
            const int j0 = std::max(0, std::min(a / en, b / en) - erisimJ);
            const int j1 = std::min(boy - 1, std::max(a / en, b / en) + erisimJ);
            for (int j = j0; j <= j1; ++j) {
                for (int i = i0; i <= i1; ++i) {
                    const std::size_t t = std::size_t(j * en + i);
                    const float h = seviye[t];
                    if (nanMi(h) || (h != seviye[std::size_t(a)] && h != seviye[std::size_t(b)]))
                        continue;
                    const float x = c.minX_ + (static_cast<float>(i) + 0.5f) * c.hucreX_;
                    const float z = c.minZ_ + (static_cast<float>(j) + 0.5f) * c.hucreZ_;
                    const float ex = bx - ax;
                    const float ez = bz - az;
                    const float uzunluk2 = ex * ex + ez * ez;
                    const float u =
                        uzunluk2 == 0.0f ? 0.0f : coerceIn(((x - ax) * ex + (z - az) * ez) / uzunluk2, 0.0f, 1.0f);
                    const float px = ax + ex * u - x;
                    const float pz = az + ez * u - z;
                    const float d = kok(px * px + pz * pz);
                    if (d < yakin[t])
                        yakin[t] = d;
                }
            }
        };
        for (std::size_t k = 0; k < yol.size(); ++k) {
            const int a = yol[k];
            const int b = yol[k + 1 < yol.size() ? k + 1 : k];
            cizgi(a, b);
            // Yol b'den a'ya tırmandı: basamak boyunca iki yanda kum.
            if (seviye[std::size_t(a)] != seviye[std::size_t(b)] && kosular[std::size_t(a)] != KOSU_YOK) {
                const int di = a % en - b % en;
                const int boyunca = di != 0 ? en : 1;
                const int kayma = kosular[std::size_t(a)];
                const int son = kayma + basamakKosusu(di) - 1;
                cizgi(b + kayma * boyunca, b + son * boyunca);
                cizgi(a + kayma * boyunca, a + son * boyunca);
            }
        }
        for (int t = 0; t < n; ++t) {
            const std::size_t u = std::size_t(t);
            if (yakin[u] == FLOAT_EN_BUYUK)
                continue;
            const float x = c.minX_ + (static_cast<float>(t % en) + 0.5f) * c.hucreX_ + ada.offX();
            const float z = c.minZ_ + (static_cast<float>(t / en) + 0.5f) * c.hucreZ_ + ada.offZ();
            // Yere göre geniş ve dar, kenarı dalgalı: yol değil, bir kum dili.
            const float d = yakin[u] + KurulukMaskesi::dalga(x, z) - KUSAK_SISMESI * dalgacik(x * 1.7f, z * 1.7f);
            const float v =
                (1.0f - KurulukMaskesi::yumusakBasamak(AdaColu::KUSAK_ICI, AdaColu::KUSAK_DISI, d)) * yesilAciklik[u];
            if (v > deger[u])
                deger[u] = v;
        }
    }

    // Kotlin: soften. Tek 3×3 kutu bulanıklaştırma; her texel yalnız kendi seviyesindekilerin ortalaması.
    void yumusat(const std::vector<float>& seviye)
    {
        const std::vector<float> kaynak = deger;
        for (int j = 0; j < boy; ++j) {
            for (int i = 0; i < en; ++i) {
                const int t = j * en + i;
                const float h = seviye[std::size_t(t)];
                if (nanMi(h))
                    continue;
                float toplam = 0.0f;
                int sayi = 0;
                for (int dj = -1; dj <= 1; ++dj) {
                    for (int di = -1; di <= 1; ++di) {
                        const int a = i + di;
                        const int b = j + dj;
                        if (a < 0 || b < 0 || a >= en || b >= boy)
                            continue;
                        const int o = b * en + a;
                        if (seviye[std::size_t(o)] != h)
                            continue;
                        toplam += kaynak[std::size_t(o)];
                        ++sayi;
                    }
                }
                deger[std::size_t(t)] = toplam / static_cast<float>(sayi);
            }
        }
    }

    // Kotlin: overLip. Dış kıyının yanındaki ada dışı texeller yanlarındaki kıyı texelinin kumunu alır.
    void dudakAsiri(const std::vector<float>& seviye)
    {
        const std::vector<float> kaynak = deger;
        const auto s = [&](int t) { return seviye[std::size_t(t)]; };
        for (int j = 0; j < boy; ++j) {
            for (int i = 0; i < en; ++i) {
                const int t = j * en + i;
                if (!nanMi(s(t)))
                    continue;
                float v = 0.0f;
                if (i > 0 && !nanMi(s(t - 1)))
                    v = maxF(v, kaynak[std::size_t(t - 1)]);
                if (i < en - 1 && !nanMi(s(t + 1)))
                    v = maxF(v, kaynak[std::size_t(t + 1)]);
                if (j > 0 && !nanMi(s(t - en)))
                    v = maxF(v, kaynak[std::size_t(t - en)]);
                if (j < boy - 1 && !nanMi(s(t + en)))
                    v = maxF(v, kaynak[std::size_t(t + en)]);
                deger[std::size_t(t)] = v;
            }
        }
    }

    // Kotlin: edge. t texeli başka bir seviyeye ya da boşluğa (ya da ızgaranın kenarına) değiyor mu.
    bool kenarda(const std::vector<float>& seviye, int t) const
    {
        const int i = t % en;
        const int j = t / en;
        if (i == 0 || j == 0 || i == en - 1 || j == boy - 1)
            return true;
        const float h = seviye[std::size_t(t)];
        return seviye[std::size_t(t - 1)] != h || seviye[std::size_t(t + 1)] != h || seviye[std::size_t(t - en)] != h
            || seviye[std::size_t(t + en)] != h;
    }

    // Kotlin: distances. Her texelden kendi seviyesinin en yakın kaynak texeline, yalnız o seviyenin texellerinden
    // geçerek uzaklık (iki geçişli pah); erişilmeyende FLOAT_EN_BUYUK.
    std::vector<float> uzakliklar(const std::vector<float>& seviye, const std::vector<bool>& kaynak) const
    {
        std::vector<float> d(static_cast<std::size_t>(n));
        for (int t = 0; t < n; ++t)
            d[std::size_t(t)] = (!nanMi(seviye[std::size_t(t)]) && kaynak[std::size_t(t)]) ? 0.0f : FLOAT_EN_BUYUK;
        const float capraz = kok(c.hucreX_ * c.hucreX_ + c.hucreZ_ * c.hucreZ_);
        const auto gevset = [&](int t, int o, float adim) {
            if (d[std::size_t(o)] == FLOAT_EN_BUYUK || seviye[std::size_t(o)] != seviye[std::size_t(t)])
                return;
            const float v = d[std::size_t(o)] + adim;
            if (v < d[std::size_t(t)])
                d[std::size_t(t)] = v;
        };
        for (int j = 0; j < boy; ++j) {
            for (int i = 0; i < en; ++i) {
                const int t = j * en + i;
                if (nanMi(seviye[std::size_t(t)]))
                    continue;
                if (i > 0)
                    gevset(t, t - 1, c.hucreX_);
                if (j > 0) {
                    gevset(t, t - en, c.hucreZ_);
                    if (i > 0)
                        gevset(t, t - en - 1, capraz);
                    if (i < en - 1)
                        gevset(t, t - en + 1, capraz);
                }
            }
        }
        for (int j = boy - 1; j >= 0; --j) {
            for (int i = en - 1; i >= 0; --i) {
                const int t = j * en + i;
                if (nanMi(seviye[std::size_t(t)]))
                    continue;
                if (i < en - 1)
                    gevset(t, t + 1, c.hucreX_);
                if (j < boy - 1) {
                    gevset(t, t + en, c.hucreZ_);
                    if (i < en - 1)
                        gevset(t, t + en + 1, capraz);
                    if (i > 0)
                        gevset(t, t + en - 1, capraz);
                }
            }
        }
        return d;
    }
};

// Kotlin: IslandDesert.init
AdaColu::AdaColu(const DogaAdasi& ada)
    : minX_(ada.arazi().minX)
    , minZ_(ada.arazi().minZ)
{
    const DogaArazisi& arazi = ada.arazi();
    QList<KuruYer> kuru;
    for (const Dikim& d : ada.dikimler()) {
        if (!d.tamam)
            kuru.append(KuruYer{d.yer.x, d.yer.z, DogaSahnesi::kumYaricapi(ada, d.yer), d.yer.y});
    }
    const auto kenar = [&](float uzunluk) {
        if (kuru.isEmpty())
            return 1;
        const int k = toIntF(std::ceil(uzunluk * KurulukMaskesi::BIRIM_TEXEL));
        return k < 1 ? 1 : (k > KurulukMaskesi::EN_BUYUK ? KurulukMaskesi::EN_BUYUK : k);
    };
    en_ = kenar(arazi.maxX - minX_);
    boy_ = kenar(arazi.maxZ - minZ_);
    hucreX_ = (arazi.maxX - minX_) / static_cast<float>(en_);
    hucreZ_ = (arazi.maxZ - minZ_) / static_cast<float>(boy_);
    degerler_.assign(std::size_t(en_) * std::size_t(boy_), 0.0f);
    bos_ = kuru.isEmpty();
    if (!bos_)
        AdaColuKurucu(*this, ada).doldur(kuru);
}

// Kotlin: IslandDesert.value
float AdaColu::deger(float x, float z, const std::optional<Yer>& koru) const
{
    if (bos_)
        return 0.0f;
    const float u = coerceIn((x - minX_) / hucreX_ - 0.5f, 0.0f, static_cast<float>(en_ - 1));
    const float v = coerceIn((z - minZ_) / hucreZ_ - 0.5f, 0.0f, static_cast<float>(boy_ - 1));
    const int i = std::min(toIntF(u), en_ - 1);
    const int j = std::min(toIntF(v), boy_ - 1);
    const int i1 = std::min(i + 1, en_ - 1);
    const int j1 = std::min(j + 1, boy_ - 1);
    const float fu = u - static_cast<float>(i);
    const float fv = v - static_cast<float>(j);
    const auto at = [&](int a, int b) {
        const float t = degerler_[std::size_t(b) * std::size_t(en_) + std::size_t(a)];
        if (!koru || t == 0.0f)
            return t;
        return t
            * aciklik(koru->x, koru->z, minX_ + (static_cast<float>(a) + 0.5f) * hucreX_,
                      minZ_ + (static_cast<float>(b) + 0.5f) * hucreZ_);
    };
    const float a = at(i, j) + (at(i1, j) - at(i, j)) * fu;
    const float b = at(i, j1) + (at(i1, j1) - at(i, j1)) * fu;
    return a + (b - a) * fv;
}

// Kotlin: IslandDesert.topAt
float AdaColu::tepe(const DogaArazisi& arazi, float x, float z)
{
    float t = NAN_F;
    for (const Levha& s : arazi.levhalar) {
        if (s.ortuyor(x, z, -LEVHA_DUDAGI) && !(s.tepe() <= t))
            t = s.tepe();
    }
    return t;
}

// Kotlin: IslandDesert.clearing
float AdaColu::aciklik(float gx, float gz, float x, float z)
{
    const float d2 = (gx - x) * (gx - x) + (gz - z) * (gz - z);
    if (d2 >= DogaSahnesi::YESIL_ACIKLIK * DogaSahnesi::YESIL_ACIKLIK)
        return 1.0f;
    return KurulukMaskesi::yumusakBasamak(ACIKLIK_ICI, DogaSahnesi::YESIL_ACIKLIK, kok(d2));
}

// Kotlin: NatureScene.desertOf
AdaGiydirme::Yerde colYargisi(const DogaAdasi& ada, const std::optional<Yer>& bugun)
{
    if (ada.col().bos())
        return [](float, float) { return false; };
    const AdaColu* col = &ada.col();
    return [col, bugun](float x, float z) { return col->deger(x, z, bugun) >= DogaSahnesi::COL_ESIGI; };
}

} // namespace kelam::orman
