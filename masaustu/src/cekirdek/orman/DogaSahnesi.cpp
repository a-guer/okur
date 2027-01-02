#include "cekirdek/orman/DogaSahnesi.h"

#include "cekirdek/orman/AdaColu.h"
#include "cekirdek/orman/AdaGiydirme.h"
#include "cekirdek/orman/Biyom.h"
#include "cekirdek/orman/DunyaPlani.h"
#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/KurulukMaskesi.h"
#include "cekirdek/orman/ParcaArazi.h"
#include "cekirdek/orman/SplitMix.h"
#include "cekirdek/orman/ZeminKapaklari.h"

#include <QCryptographicHash>
#include <QHash>
#include <QtEndian>

#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace kelam::orman {

namespace {

// Kotlin: SAND_RADIUS, SAND_SPREAD. Kurumuş ağacın çevresindeki kum bu kadar, artı en çok KUM_YAYILIMI uzanır.
constexpr float KUM_YARICAPI = 1.8f;
constexpr float KUM_YAYILIMI = 0.2f;
// Kotlin: BARE_MIN, BARE_SPREAD. Çıplak ağaçlar çevrelerindeki yeşiller gibi bu aralıkta bir boya getirilir...
constexpr float CIPLAK_EN_AZ = 3.2f;
constexpr float CIPLAK_YAYILIMI = 2.0f;
// Kotlin: BARE_MIN_SCALE, BARE_MAX_SCALE. ...kendi modelinin boyuna göre bu sınırlarda.
constexpr float CIPLAK_EN_AZ_OLCEK = 0.7f;
constexpr float CIPLAK_EN_COK_OLCEK = 1.15f;
// Kotlin: SAPLING_GRASS. Fidan sütununun çimeni.
constexpr int FIDAN_CIMENI = 4;
// Kotlin: TREE_ROOM. Çerçeve için en yüksek zeminin üstünde ağaçlara pay.
constexpr float AGAC_PAYI = 6.0f;
// Kotlin: ForestScene3D.LEVEL
constexpr float SEVIYE = 2.0f;
// Kotlin: PI.toFloat()
constexpr float PI_F = static_cast<float>(3.141592653589793);

// Kotlin: FADE_PROBE. fadeStrength zemini bu aralıkla örnekler.
constexpr float SOLMA_ORNEGI = 0.25f;
// Kotlin: FADE_FROM, FADE_TO, FADE_RAGGED. Ortak sınıra bu kadar uzakta kum tam (± pürüz), bu kadar yakında hiç.
constexpr float SOLMA_BASI = 0.5f;
constexpr float SOLMA_SONU = 2.0f;
constexpr float SOLMA_PURUZU = 0.75f;
// Kotlin: FADE_SCALE. Pürüzlü çizginin kıvrımları bu kadar uzun.
constexpr float SOLMA_OLCEGI = 1.5f;

constexpr float FLOAT_EN_BUYUK = std::numeric_limits<float>::max();

// Kotlin: BARE_PICK. Çoğu ince çatallı, arada boynuzlu kütük ve geniş ölü meşe.
const std::array<QString, 10>& ciplakSecimi()
{
    static const std::array<QString, 10> s{
        QStringLiteral("Tree_Bare_1_A"), QStringLiteral("Tree_Bare_1_B"), QStringLiteral("Tree_Bare_1_B"),
        QStringLiteral("Tree_Bare_1_C"), QStringLiteral("Tree_Bare_2_A"), QStringLiteral("Tree_Bare_2_A"),
        QStringLiteral("Tree_Bare_2_B"), QStringLiteral("Tree_Bare_2_B"), QStringLiteral("Tree_Bare_2_C"),
        QStringLiteral("Tree_Bare_2_C")};
    return s;
}

// Kotlin: grown
float buyumus(float buyume)
{
    return 0.15f + 0.85f * coerceIn(buyume, 0.0f, 1.0f);
}

// Kotlin: phase. Rüzgârda kaç saniye ayrık, yalnız yerden.
float faz(const Yer& s)
{
    return std::fmod(static_cast<float>(s.no) * 2.39f + static_cast<float>(s.koru) * 0.7f, 6.0f);
}

// Kotlin: spotRandom
SplitMix yerRastgele(const DogaAdasi& ada, const Yer& s, qint64 etiket)
{
    return SplitMix(carp(ada.tohum(), 0x5851F42D4C957F2DLL) ^ carp(qint64(ada.no()), -0x3d4d51c2d82b14b1LL)
                    ^ solaKaydir(qint64(s.no), 32) ^ etiket);
}

ModelOrnegi ornek(const QString& model, int renk, float x, float y, float z, float yaw = 0.0f, float olcek = 1.0f,
                  Salinim salinim = Salinim::Yok, float f = 0.0f, bool zemin = false)
{
    return ModelOrnegi{model, renk, x, y, z, yaw, olcek, salinim, f, zemin};
}

// Kotlin: slabs. Levhalar zemin olarak, her biri kendi renginde.
void levhalar(const DogaAdasi& ada, QList<ModelOrnegi>& cikti)
{
    const QList<Levha>& l = ada.arazi().levhalar;
    for (qsizetype i = 0; i < l.size(); ++i) {
        const Levha& s = l[i];
        cikti.append(ornek(s.model(), ada.levhaRenkleri()[i], s.merkezX + ada.offX(), s.tabanY + ada.offY(),
                           s.merkezZ + ada.offZ(), s.yaw(), 1.0f, Salinim::Yok, 0.0f, true));
    }
}

// Kotlin: trees
void agaclar(const DogaAdasi& ada, QList<ModelOrnegi>& cikti)
{
    for (const Dikim& p : ada.dikimler()) {
        const Yer& s = p.yer;
        const float x = s.x + ada.offX();
        const float y = s.y + ada.offY();
        const float z = s.z + ada.offZ();
        if (p.tamam) {
            // Dikimlerin tarihleri geçerli: buyut geçersizleri atar.
            const AgacGorunusu g = *DogaOrmani::gorunusIcin(s, ada.biyom(), p.tarih);
            cikti.append(ornek(g.model, g.renk, x, y, z, g.yaw, g.olcek, Salinim::Agac, faz(s)));
        } else {
            SplitMix rastgele = yerRastgele(ada, s, 0x62617265LL);
            const QString& model = ciplakSecimi()[std::size_t(rastgele.nextInt(int(ciplakSecimi().size())))];
            const float boy = CIPLAK_EN_AZ + rastgele.nextFloat() * CIPLAK_YAYILIMI;
            const float olcek =
                coerceIn(boy / AgacBoylari::yukseklik(model), CIPLAK_EN_AZ_OLCEK, CIPLAK_EN_COK_OLCEK);
            const float yaw = rastgele.nextFloat() * 2.0f * PI_F;
            cikti.append(ornek(model, KURU_RENGI, x, y, z, yaw, olcek, Salinim::Agac, faz(s)));
        }
    }
}

// Kotlin: drySpots. ada'nın her kurumuş ağacının çevresindeki kum, dünya koordinatında, dikildikleri sırayla.
QList<KuruYer> kuruYerler(const DogaAdasi& ada)
{
    QList<KuruYer> cikti;
    for (const Dikim& p : ada.dikimler()) {
        if (p.tamam)
            continue;
        const Yer& s = p.yer;
        cikti.append(KuruYer{s.x + ada.offX(), s.z + ada.offZ(), DogaSahnesi::kumYaricapi(ada, s), s.y + ada.offY()});
    }
    return cikti;
}

// Kotlin: SceneGround. Birlikte gösterilen adaların kendi levhalarının altına ve üstüne serdikleri.
struct SahneZemini {
    QList<ZeminKapagi> kapaklar; // caps
    QList<Levha> altYuz;         // underside
};

// Kotlin: ground. adalar'ın levha birleşimleri üstündeki örtüler (sınırlarının ötesindekiler de), renk ve tepeye
// göre birleşmiş, ve birleşik dış hatları altında katmanlı alt yüz.
SahneZemini zemin(const QList<const DogaAdasi*>& adalar)
{
    QList<ZeminKapaklari::Zemin> zeminler;
    zeminler.reserve(adalar.size());
    for (const DogaAdasi* a : adalar)
        zeminler.append(
            ZeminKapaklari::Zemin::kur(a->arazi().levhalar, a->levhaRenkleri(), a->offX(), a->offY(), a->offZ()));
    QList<ZeminKapagi> kapaklar;
    for (const ZeminKapaklari::Zemin& g : std::as_const(zeminler))
        kapaklar += ZeminKapaklari::kapaklar(g, zeminler);
    QList<Levha> taban;
    for (const ZeminKapaklari::Zemin& g : std::as_const(zeminler)) {
        for (const Levha& s : g.levhalar) {
            if (s.tabanY == -static_cast<float>(ParcaArazi::TABAN_YUKSEKLIGI))
                taban.append(s);
        }
    }
    return SahneZemini{ZeminKapaklari::birlestir(kapaklar), ParcaArazi::altYuz(taban)};
}

// Kotlin: ragged. tohum'dan 1 adımlı kafeste değer gürültüsü, 0..1.
float puruz(qint64 tohum, float x, float z)
{
    const int ix = toIntF(std::floor(x));
    const int iz = toIntF(std::floor(z));
    const auto at = [&](int a, int b) {
        SplitMix ic(tohum ^ 0x66616465LL ^ qint64(a));
        return SplitMix(ic.nextLong() ^ solaKaydir(qint64(b), 24)).nextFloat();
    };
    const auto s = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float fx = s(x - static_cast<float>(ix));
    const float fz = s(z - static_cast<float>(iz));
    const float ust = at(ix, iz) + (at(ix + 1, iz) - at(ix, iz)) * fx;
    const float alt = at(ix, iz + 1) + (at(ix + 1, iz + 1) - at(ix, iz + 1)) * fx;
    return ust + (alt - ust) * fz;
}

// Kotlin: borderFade. Kum yanında gösterilen başka bir adayla paylaşılan sınıra doğru, pürüzlü bir çizgi boyunca
// söner: SOLMA_SONU (± SOLMA_PURUZU) uzakta 1, SOLMA_BASI içinde 0; üç uzaklık da guc kadar (0: solma yok).
float sinirSolmasi(const QList<float>* parcalar, qint64 tohum, float x, float z, float guc)
{
    if (parcalar == nullptr || parcalar->isEmpty() || guc <= 0.0f)
        return 1.0f;
    float d2 = FLOAT_EN_BUYUK;
    const QList<float>& p = *parcalar;
    for (qsizetype k = 0; k < p.size(); k += 4) {
        const float cx = coerceIn(x, p[k], p[k + 2]);
        const float cz = coerceIn(z, p[k + 1], p[k + 3]);
        d2 = minF(d2, (x - cx) * (x - cx) + (z - cz) * (z - cz));
    }
    const float d = kok(d2) / guc;
    if (d >= SOLMA_SONU + SOLMA_PURUZU)
        return 1.0f;
    const float t = coerceIn(
        (d + SOLMA_PURUZU * (2.0f * puruz(tohum, x / SOLMA_OLCEGI, z / SOLMA_OLCEGI) - 1.0f) - SOLMA_BASI)
            / (SOLMA_SONU - SOLMA_BASI),
        0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Kotlin: borders. adalar'ın her biri için onlardan başka biriyle paylaştığı sınırlar, parçalar olarak (x0, z0, x1,
// z1 dünya biriminde, x0 ≤ x1, z0 ≤ z1): 2 birimlik zemin hücrelerinin başka bir adanın hücresine bakan kenarları.
// Sırası adalar'ınki; sınırı olmayan boş.
QList<std::optional<QList<float>>> sinirlar(const QList<const DogaAdasi*>& adalar)
{
    QList<std::optional<QList<float>>> cikti(adalar.size());
    if (adalar.size() < 2)
        return cikti;
    constexpr int hucre = DunyaPlani::HUCRE;
    QHash<qint64, int> sahip;
    const auto anahtar = [](int x, int z) { return solaKaydir(qint64(x), 32) | (qint64(z) & 0xffffffffLL); };
    QList<QList<std::pair<int, int>>> hucreler;
    for (const DogaAdasi* ada : adalar) {
        QList<std::pair<int, int>> l;
        for (const Levha& s : ada->arazi().levhalar) {
            if (s.tabanY != -static_cast<float>(ParcaArazi::TABAN_YUKSEKLIGI))
                continue;
            const int x0 = floorDiv(toIntF(s.minX() + ada->offX()), hucre);
            const int z0 = floorDiv(toIntF(s.minZ() + ada->offZ()), hucre);
            for (int z = z0; z < z0 + s.derinlik / hucre; ++z) {
                for (int x = x0; x < x0 + s.en / hucre; ++x)
                    l.append({x, z});
            }
        }
        hucreler.append(l);
    }
    for (qsizetype k = 0; k < hucreler.size(); ++k) {
        for (const auto& [x, z] : std::as_const(hucreler[k]))
            sahip.insert(anahtar(x, z), int(k));
    }
    constexpr std::array<std::pair<int, int>, 4> yonler{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    for (qsizetype k = 0; k < hucreler.size(); ++k) {
        QList<float> parcalar;
        for (const auto& [x, z] : std::as_const(hucreler[k])) {
            for (const auto& [dx, dz] : yonler) {
                const auto it = sahip.constFind(anahtar(x + dx, z + dz));
                if (it == sahip.cend() || *it == k)
                    continue;
                const int ex = dx == 1 ? (x + 1) * hucre : x * hucre;
                const int ez = dz == 1 ? (z + 1) * hucre : z * hucre;
                if (dx != 0)
                    parcalar << static_cast<float>(ex) << static_cast<float>(z * hucre) << static_cast<float>(ex)
                             << static_cast<float>((z + 1) * hucre);
                else
                    parcalar << static_cast<float>(x * hucre) << static_cast<float>(ez)
                             << static_cast<float>((x + 1) * hucre) << static_cast<float>(ez);
            }
        }
        if (!parcalar.isEmpty())
            cikti[k] = parcalar;
    }
    return cikti;
}

// Kotlin: fadeStrength. ada'nın sınırlar'ındaki solmanın ne kadar uzanabileceği: çölünü solmasızdaki kadar parçada
// bırakan 1, ½, ¼ ve 0'ın (yok) en büyüğü; solma bir sınır boyunca uzanan dar bir kum boynunu asla kesmez.
float solmaGucu(const DogaAdasi& ada, const QList<float>& sinir, qint64 tohum, const std::optional<Yer>& bugun)
{
    const DogaArazisi& t = ada.arazi();
    const int w = toIntF((t.maxX - t.minX) / SOLMA_ORNEGI) + 1;
    const int h = toIntF((t.maxZ - t.minZ) / SOLMA_ORNEGI) + 1;
    const int n = w * h;
    std::vector<float> kum(static_cast<std::size_t>(n));
    for (int k = 0; k < n; ++k) {
        const float x = t.minX + (static_cast<float>(k % w) + 0.5f) * SOLMA_ORNEGI;
        const float z = t.minZ + (static_cast<float>(k / w) + 0.5f) * SOLMA_ORNEGI;
        const float tepe = AdaColu::tepe(t, x, z);
        kum[std::size_t(k)] = tepe != tepe ? -1.0f : ada.col().deger(x, z, bugun);
    }
    const auto parcaSayisi = [&](float guc) {
        std::vector<bool> acik(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const float x = t.minX + (static_cast<float>(i % w) + 0.5f) * SOLMA_ORNEGI + ada.offX();
            const float z = t.minZ + (static_cast<float>(i / w) + 0.5f) * SOLMA_ORNEGI + ada.offZ();
            const float v = kum[std::size_t(i)];
            acik[std::size_t(i)] = v >= 0.0f && v * sinirSolmasi(&sinir, tohum, x, z, guc) >= 0.5f;
        }
        int sayi = 0;
        std::vector<bool> gorulen(static_cast<std::size_t>(n));
        std::vector<int> yigin;
        for (int bas = 0; bas < n; ++bas) {
            if (!acik[std::size_t(bas)] || gorulen[std::size_t(bas)])
                continue;
            ++sayi;
            gorulen[std::size_t(bas)] = true;
            yigin.push_back(bas);
            while (!yigin.empty()) {
                const int i = yigin.back();
                yigin.pop_back();
                const int a = i % w;
                for (int o : {a > 0 ? i - 1 : -1, a < w - 1 ? i + 1 : -1, i - w, i + w}) {
                    if (o < 0 || o >= n || gorulen[std::size_t(o)] || !acik[std::size_t(o)])
                        continue;
                    gorulen[std::size_t(o)] = true;
                    yigin.push_back(o);
                }
            }
        }
        return sayi;
    };
    const int butun = parcaSayisi(0.0f);
    for (float g : {1.0f, 0.5f, 0.25f}) {
        if (parcaSayisi(g) == butun)
            return g;
    }
    return 0.0f;
}

// Kotlin: NatureScene.Sand. Birlikte gösterilen adaların kumu: her adanın çölü yerinde, bugünlu ise ormanın bugünkü
// yeri yeşil, başka biriyle paylaştığı sınırlara doğru sönmüş; tek gösterilen ada çölünü kıyısına dek korur. Çizicinin
// çizdiği maske ve adaların giydirmesi ikisi de onu okur. Kurulurken hepsi bir kez hesaplanır (Kotlin'in tembel
// alanları; sonuç aynı), sonra değişmez.
class Kum {
public:
    Kum(const QList<const DogaAdasi*>& adalar, const DogaOrmani& orman, bool bugunlu)
        : adalar_(adalar)
        , tohum_(orman.tohum())
        , sinirlar_(sinirlar(adalar))
    {
        const auto [bugunAda, bugunYer] = orman.bugununYeri();
        for (const DogaAdasi* ada : adalar) {
            if (bugunlu && ada == &orman.adalar()[bugunAda])
                bugunler_.append(bugunYer);
            else
                bugunler_.append(std::nullopt);
        }
        // Kotlin: strength. Her adanın solmasının ne kadar uzandığı.
        for (qsizetype k = 0; k < adalar.size(); ++k) {
            if (sinirlar_[k] && !adalar[k]->col().bos())
                guc_.append(solmaGucu(*adalar[k], *sinirlar_[k], tohum_, bugunler_[k]));
            else
                guc_.append(std::nullopt);
        }
        maske_ = maskeKur();
        for (qsizetype k = 0; k < adalar.size(); ++k)
            giyimler_.append(giydirmeKur(k));
        adalar_.clear(); // Yalnız kurulurken.
    }

    // Kotlin: mask. adalar'ın kutusu üstündeki kum; hiç çöl yoksa boş.
    const std::optional<KurulukMaskesiVerisi>& maske() const { return maske_; }
    // Kotlin: dressing(k). adalar'ın k.'sinin bu kumdaki giydirmesi, dünya koordinatında.
    const QList<ModelOrnegi>& giydirme(qsizetype k) const { return giyimler_[k]; }

private:
    // Kotlin: faded. k. adanın kendi koordinatında (x, z)'deki kumu, ortak sınırlarında sönmüş, 0..1.
    float solmus(qsizetype k, float x, float z, float dunyaX, float dunyaZ) const
    {
        const DogaAdasi& ada = *adalar_[k];
        if (ada.col().bos())
            return 0.0f;
        const float kum = ada.col().deger(x, z, bugunler_[k]);
        if (kum <= 0.0f)
            return 0.0f;
        const QList<float>* sinir = sinirlar_[k] ? &*sinirlar_[k] : nullptr;
        return kum * sinirSolmasi(sinir, tohum_, dunyaX, dunyaZ, guc_[k].value_or(1.0f));
    }

    // Kotlin: at
    float kendiKumu(qsizetype k, float x, float z) const
    {
        return solmus(k, x, z, x + adalar_[k]->offX(), z + adalar_[k]->offZ());
    }

    std::optional<KurulukMaskesiVerisi> maskeKur() const
    {
        if (std::none_of(adalar_.cbegin(), adalar_.cend(), [](const DogaAdasi* a) { return !a->col().bos(); }))
            return std::nullopt;
        // Her texelin seviyesi: altında (izine göre) hangi ada varsa onun orada yukarıdan görülen tepesi (parçaların
        // kutuları iç içe geçtikleri yerde çakışır). Bütün izlerin dışında (gökyüzü, öyle işaretli) kutusu texeli
        // tutan ilk ada değerini verir.
        const auto kutuda = [](const DogaAdasi* a, float x, float z) {
            return x >= a->minX() && x <= a->maxX() && z >= a->minZ() && z <= a->maxZ();
        };
        const auto sahibi = [&](float x, float z) -> qsizetype {
            for (qsizetype k = 0; k < adalar_.size(); ++k) {
                const DogaAdasi* a = adalar_[k];
                if (kutuda(a, x, z)) {
                    const float t = AdaColu::tepe(a->arazi(), x - a->offX(), z - a->offZ());
                    if (t == t)
                        return k;
                }
            }
            for (qsizetype k = 0; k < adalar_.size(); ++k) {
                if (kutuda(adalar_[k], x, z))
                    return k;
            }
            return -1;
        };
        const auto tepe = [&](float x, float z) {
            const qsizetype k = sahibi(x, z);
            if (k < 0)
                return std::numeric_limits<float>::quiet_NaN();
            const DogaAdasi* a = adalar_[k];
            return AdaColu::tepe(a->arazi(), x - a->offX(), z - a->offZ()) + a->offY();
        };
        const auto alan = [&](float x, float z) {
            const qsizetype k = sahibi(x, z);
            if (k < 0)
                return 0.0f;
            const DogaAdasi* a = adalar_[k];
            return solmus(k, x - a->offX(), z - a->offZ(), x, z);
        };
        float minX = adalar_.first()->minX();
        float minZ = adalar_.first()->minZ();
        float maxX = adalar_.first()->maxX();
        float maxZ = adalar_.first()->maxZ();
        for (qsizetype k = 1; k < adalar_.size(); ++k) {
            minX = minF(minX, adalar_[k]->minX());
            minZ = minF(minZ, adalar_[k]->minZ());
            maxX = maxF(maxX, adalar_[k]->maxX());
            maxZ = maxF(maxZ, adalar_[k]->maxZ());
        }
        return KurulukMaskesi::kur(minX, minZ, maxX, maxZ, tepe, alan);
    }

    // Kotlin: dressings. Ortak sınırı olmayan ya da çölü hiçbirine yakın olmayan ada ormanın kendi giydirmesini giyer
    // (AdaGiydirme::giydir(ada, bugunlu)); kumu sönmüş bir kurumuş ağaç orada kuru tutam tutmaz.
    QList<ModelOrnegi> giydirmeKur(qsizetype k) const
    {
        const DogaAdasi& ada = *adalar_[k];
        if (ada.col().bos() || !sinirlar_[k] || guc_[k] == 0.0f)
            return AdaGiydirme::giydir(ada, bugunler_[k].has_value());
        const AdaGiydirme::Yerde kendi = colYargisi(ada, bugunler_[k]);
        const AdaGiydirme::Yerde kum = [this, k](float x, float z) {
            return kendiKumu(k, x, z) >= DogaSahnesi::COL_ESIGI;
        };
        return AdaGiydirme::giydir(ada, kum, [&](float x, float z) { return !kendi(x, z) || kum(x, z); });
    }

    QList<const DogaAdasi*> adalar_;
    qint64 tohum_;
    QList<std::optional<QList<float>>> sinirlar_;
    QList<std::optional<Yer>> bugunler_;
    QList<std::optional<float>> guc_;
    std::optional<KurulukMaskesiVerisi> maske_;
    QList<QList<ModelOrnegi>> giyimler_;
};

QList<const DogaAdasi*> butunAdalar(const DogaOrmani& orman)
{
    QList<const DogaAdasi*> l;
    for (const DogaAdasi& a : orman.adalar())
        l.append(&a);
    return l;
}

} // namespace

// Kotlin: NatureForest'ın worldSands, loneSands, worldGround, loneGround tembel alanları.
struct SahneOnbellegi {
    std::shared_ptr<const Kum> dunyaKumu[2];
    std::shared_ptr<const Kum> tekKumu[2];
    std::shared_ptr<const SahneZemini> dunyaZemini;
    std::shared_ptr<const SahneZemini> tekZemini;
};

SahneOnbellegi& DogaOrmani::sahneOnbellegi() const
{
    if (!onbellek_.deger)
        onbellek_.deger = std::make_shared<SahneOnbellegi>();
    return *onbellek_.deger;
}

namespace {

// Kotlin: NatureForest.sandOf (yalnız bütün adalar ve son ada tek başına; DogaSahnesi başkasını istemez).
const Kum& kumu(const DogaOrmani& orman, bool dunya, bool bugunlu)
{
    SahneOnbellegi& o = orman.sahneOnbellegi();
    std::shared_ptr<const Kum>& k = (dunya ? o.dunyaKumu : o.tekKumu)[bugunlu ? 1 : 0];
    if (!k)
        k = std::make_shared<const Kum>(dunya ? butunAdalar(orman) : QList<const DogaAdasi*>{&orman.adalar().last()},
                                        orman, bugunlu);
    return *k;
}

// Kotlin: NatureForest.groundOf
const SahneZemini& zemini(const DogaOrmani& orman, bool dunya)
{
    SahneOnbellegi& o = orman.sahneOnbellegi();
    std::shared_ptr<const SahneZemini>& z = dunya ? o.dunyaZemini : o.tekZemini;
    if (!z)
        z = std::make_shared<const SahneZemini>(
            zemin(dunya ? butunAdalar(orman) : QList<const DogaAdasi*>{&orman.adalar().last()}));
    return *z;
}

// Kotlin: NatureScene.build. adalar (dunya: hepsi, değilse bugünün adası tek başına), bugünün ağacı adası aralarındaysa
// onun üstünde.
OrmanSahnesi kur(const DogaOrmani& orman, bool dunya, const std::optional<BugununAgaci>& bugun)
{
    const QList<const DogaAdasi*> adalar = dunya ? butunAdalar(orman) : QList{&orman.adalar().last()};
    const auto [bugunAdaNo, bugunYer] = orman.bugununYeri();
    const DogaAdasi* bugununAdasi = &orman.adalar()[bugunAdaNo];
    // Gösterilen kum ve üstündeki giydirme tek yerden gelir: hep uyuşurlar.
    const Kum& kum = kumu(orman, dunya, bugun.has_value());
    const SahneZemini& z = zemini(orman, dunya);
    QList<ModelOrnegi> cikti;
    QList<KuruYer> kuru;
    qsizetype bugunNo = -1;
    for (const Levha& s : z.altYuz)
        cikti.append(ornek(s.model(), TABAN_ZEMINI, s.merkezX, s.tabanY, s.merkezZ, s.yaw(), 1.0f, Salinim::Yok, 0.0f,
                           true));
    for (qsizetype k = 0; k < adalar.size(); ++k) {
        const DogaAdasi& ada = *adalar[k];
        levhalar(ada, cikti);
        agaclar(ada, cikti);
        if (&ada == bugununAdasi && bugun) {
            const AgacGorunusu& g = bugun->gorunus;
            bugunNo = cikti.size();
            cikti.append(ornek(g.model, g.renk, bugunYer.x + ada.offX(), bugunYer.y + ada.offY(),
                               bugunYer.z + ada.offZ(), g.yaw, g.olcek * buyumus(bugun->buyume), Salinim::Agac,
                               faz(bugunYer)));
        }
        cikti += kum.giydirme(k);
        kuru += kuruYerler(ada);
    }
    const auto adaTepesi = [](const DogaAdasi* a) {
        const QList<Levha>& l = a->arazi().levhalar;
        float t = l.first().tepe();
        for (qsizetype i = 1; i < l.size(); ++i)
            t = maxF(t, l[i].tepe());
        return t + a->offY();
    };
    float tepe = adaTepesi(adalar.first());
    float minX = adalar.first()->minX();
    float maxX = adalar.first()->maxX();
    float minZ = adalar.first()->minZ();
    float maxZ = adalar.first()->maxZ();
    for (qsizetype k = 1; k < adalar.size(); ++k) {
        tepe = maxF(tepe, adaTepesi(adalar[k]));
        minX = minF(minX, adalar[k]->minX());
        maxX = maxF(maxX, adalar[k]->maxX());
        minZ = minF(minZ, adalar[k]->minZ());
        maxZ = maxF(maxZ, adalar[k]->maxZ());
    }
    // Bugünün ağacı büyümüş olarak çerçevelenir: büyürken görüş yerinde durur.
    QList<ModelOrnegi> cerceve = cikti;
    if (bugunNo >= 0)
        cerceve[bugunNo].olcek = bugun->gorunus.olcek;
    return OrmanSahnesi{cikti, minX, maxX, minZ, maxZ, tepe + AGAC_PAYI, cerceve, kuru, kum.maske(), z.kapaklar};
}

} // namespace

// Kotlin: NatureScene.island
OrmanSahnesi DogaSahnesi::ada(const DogaOrmani& orman, std::optional<BugununAgaci> bugun)
{
    // Tek adalı ormanda Kotlin sandOf/groundOf "bütün adalar" önbelleğini alır; sonuç aynı.
    return kur(orman, orman.adalar().size() == 1, bugun);
}

// Kotlin: NatureScene.world
OrmanSahnesi DogaSahnesi::dunya(const DogaOrmani& orman, std::optional<BugununAgaci> bugun)
{
    return kur(orman, true, bugun);
}

// Kotlin: NatureScene.sapling
OrmanSahnesi DogaSahnesi::fidan(std::optional<AgacGorunusu> gorunus, float buyume)
{
    QList<ModelOrnegi> cikti{
        ornek(QStringLiteral("Hill_Cliff_E"), 1, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, Salinim::Yok, 0.0f, true),
        ornek(QStringLiteral("Hill_Top_E_Cap"), FIDAN_CIMENI, 0.0f, SEVIYE, 0.0f, 0.0f, 1.0f, Salinim::Yok, 0.0f, true),
    };
    if (gorunus)
        cikti.append(ornek(gorunus->model, gorunus->renk, 0.0f, SEVIYE, 0.0f, gorunus->yaw,
                           gorunus->olcek * buyumus(buyume), Salinim::Agac, 0.0f));
    cikti.append(ornek(QStringLiteral("Grass_1_B"), FIDAN_CIMENI, 0.7f, SEVIYE, 0.45f, 1.0f, 0.9f, Salinim::Bitki, 1.0f));
    cikti.append(ornek(QStringLiteral("Grass_2_A"), FIDAN_CIMENI, -0.6f, SEVIYE, 0.6f, 2.0f, 0.9f, Salinim::Bitki, 2.0f));
    cikti.append(ornek(QStringLiteral("Rock_5_B"), 1, 0.35f, SEVIYE, -0.75f, 0.4f));
    QList<ModelOrnegi> cerceve = cikti;
    if (gorunus) {
        for (ModelOrnegi& m : cerceve) {
            if (m.salinim == Salinim::Agac)
                m.olcek = gorunus->olcek;
        }
    }
    return OrmanSahnesi{cikti, -1.3f, 1.3f, -1.3f, 1.3f, SEVIYE + AGAC_PAYI, cerceve, {}, std::nullopt, {}};
}

// Kotlin: NatureScene.sandRadius
float DogaSahnesi::kumYaricapi(const DogaAdasi& ada, const Yer& yer)
{
    return KUM_YARICAPI + yerRastgele(ada, yer, 0x73616E64LL).nextFloat() * KUM_YAYILIMI;
}

// Kotlin: NatureForest.worldMask
std::optional<KurulukMaskesiVerisi> DogaSahnesi::dunyaMaskesi(const DogaOrmani& orman, bool bugunlu)
{
    return kumu(orman, true, bugunlu).maske();
}

// ---- Özet (BENIOKU "Sahne özeti"): tamsayılar ve float bitleri 4 bayt büyük-sonlu.

namespace {

class OzetYazici {
public:
    void tamsayi(qint32 d)
    {
        const quint32 b = qToBigEndian(static_cast<quint32>(d));
        ozet_.addData(QByteArrayView(reinterpret_cast<const char*>(&b), 4));
    }
    void kayan(float d) { tamsayi(static_cast<qint32>(std::bit_cast<quint32>(d))); }
    void bayt(quint8 d) { ozet_.addData(QByteArrayView(reinterpret_cast<const char*>(&d), 1)); }
    void baytlar(const QByteArray& d) { ozet_.addData(d); }

    void ornekler(const QList<ModelOrnegi>& liste)
    {
        tamsayi(static_cast<qint32>(liste.size()));
        for (const ModelOrnegi& o : liste) {
            const QByteArray ad = o.model.toUtf8();
            tamsayi(static_cast<qint32>(ad.size()));
            baytlar(ad);
            tamsayi(o.renk);
            for (float f : {o.x, o.y, o.z, o.yaw, o.olcek})
                kayan(f);
            tamsayi(static_cast<qint32>(o.salinim));
            kayan(o.faz);
            bayt(o.zemin ? 1 : 0);
        }
    }

    QByteArray sonuc() const { return ozet_.result(); }

private:
    QCryptographicHash ozet_{QCryptographicHash::Sha256};
};

} // namespace

QByteArray sahneOzeti(const OrmanSahnesi& s)
{
    OzetYazici y;
    y.ornekler(s.ornekler);
    for (float f : {s.minX, s.maxX, s.minZ, s.maxZ, s.maxY})
        y.kayan(f);
    y.ornekler(s.cerceve);
    y.tamsayi(static_cast<qint32>(s.kuruYerler.size()));
    for (const KuruYer& k : s.kuruYerler) {
        for (float f : {k.x, k.z, k.yaricap, k.y})
            y.kayan(f);
    }
    if (!s.maske) {
        y.bayt(0);
    } else {
        const KurulukMaskesiVerisi& m = *s.maske;
        y.bayt(1);
        for (float f : {m.minX, m.minZ, m.maxX, m.maxZ})
            y.kayan(f);
        y.tamsayi(m.en);
        y.tamsayi(m.boy);
        y.baytlar(m.kum);
        y.baytlar(m.seviyeler);
    }
    y.tamsayi(static_cast<qint32>(s.kapaklar.size()));
    for (const ZeminKapagi& k : s.kapaklar) {
        y.tamsayi(k.renk);
        y.kayan(k.tepe);
        y.tamsayi(static_cast<qint32>(k.konumlar.size()));
        for (float f : k.konumlar)
            y.kayan(f);
        y.tamsayi(static_cast<qint32>(k.iceride.size()));
        for (float f : k.iceride)
            y.kayan(f);
        y.tamsayi(static_cast<qint32>(k.indeksler.size()));
        for (quint32 i : k.indeksler)
            y.tamsayi(static_cast<qint32>(i));
    }
    return y.sonuc();
}

} // namespace kelam::orman
