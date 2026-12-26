#include "cekirdek/orman/ParcaArazi.h"

#include "cekirdek/orman/Java.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace kelam::orman::ParcaArazi {

namespace {

// Bir örtü parçası: (a, b) köşe hücresi, fw × fd hücre (Kotlin IntArray(a, b, fw, fd)).
struct Iz {
    int a;
    int b;
    int fw;
    int fd;
};

using Hucreler = QList<bool>;

// Kotlin: FOOTPRINTS. Hücre cinsinden (iki birim) levha izleri, büyükten küçüğe; aynı alanda geniş derinden önce.
QList<std::pair<int, int>> izleriKur()
{
    QList<std::pair<int, int>> izler;
    for (const auto& [l, s] : LevhaKatalogu::IZLER) {
        if (l == s) {
            izler.append({l / 2, s / 2});
        } else {
            izler.append({l / 2, s / 2});
            izler.append({s / 2, l / 2});
        }
    }
    // compareByDescending { first * second }.thenByDescending { first }: kararlı.
    kararliSirala(izler, [](const std::pair<int, int>& p) { return std::pair(-(p.first * p.second), -p.first); });
    return izler;
}

const QList<std::pair<int, int>>& IZLER()
{
    static const QList<std::pair<int, int>> izler = izleriKur();
    return izler;
}

constexpr int LEVHA_BEDELI = 4;  // Kotlin: SLAB_COST
constexpr int SERIT_BEDELI = 16; // Kotlin: STRIP_COST
constexpr int KENAR_BEDELI = 1;  // Kotlin: EDGE_COST

// Kotlin: slabCost. Levhanın örtüye kattığı: LEVHA_BEDELI, bir hücre genişse SERIT_BEDELI daha ve çevresi.
int levhaBedeli(int fw, int fd)
{
    return LEVHA_BEDELI + (std::min(fw, fd) == 1 ? SERIT_BEDELI : 0) + KENAR_BEDELI * 2 * (fw + fd);
}

// Kotlin: CELL_COST_MIN. Bir hücrenin katabileceği en az: en büyük izin hücre başına bedeli (Float).
float hucreBedeliEnAz()
{
    const auto& izler = IZLER();
    float m = static_cast<float>(levhaBedeli(izler[0].first, izler[0].second))
              / static_cast<float>(izler[0].first * izler[0].second);
    for (qsizetype i = 1; i < izler.size(); ++i)
        m = minF(m, static_cast<float>(levhaBedeli(izler[i].first, izler[i].second))
                        / static_cast<float>(izler[i].first * izler[i].second));
    return m;
}

// Kotlin: Layer. Birimlik raster üstünde 2 birimlik hücreler, (px, pz) birim kaydırılmış: (a, b) hücresi px + 2a,
// pz + 2b'den başlayan birimleri örter.
struct Katman {
    int px;
    int pz;
    int w;
    int h;
    Hucreler hucreler;
};

// Kotlin: layer. Dört birimi de raster'da (uw × uh) olan (px, pz) paritesindeki hücreler.
Katman katman(const Hucreler& raster, int uw, int uh, int px, int pz)
{
    const int w = (uw - px) / 2;
    const int h = (uh - pz) / 2;
    Hucreler hucreler(qsizetype(w) * h);
    for (int t = 0; t < w * h; ++t) {
        const int ux = px + 2 * (t % w);
        const int uz = pz + 2 * (t / w);
        hucreler[t] = raster[uz * uw + ux] && raster[uz * uw + ux + 1] && raster[(uz + 1) * uw + ux]
                      && raster[(uz + 1) * uw + ux + 1];
    }
    return {px, pz, w, h, hucreler};
}

// Kotlin: raster
Hucreler raster(const Katman& k, int uw, int uh)
{
    Hucreler out(qsizetype(uw) * uh, false);
    for (int t = 0; t < k.hucreler.size(); ++t) {
        if (!k.hucreler[t])
            continue;
        const int ux = k.px + 2 * (t % k.w);
        const int uz = k.pz + 2 * (t / k.w);
        out[uz * uw + ux] = true;
        out[uz * uw + ux + 1] = true;
        out[(uz + 1) * uw + ux] = true;
        out[(uz + 1) * uw + ux + 1] = true;
    }
    return out;
}

// Kotlin: inset. Katman dış hücre halkası olmadan: her yan bir hücre (KUSAK_ICERI birim) içeride.
Katman iceri(const Katman& k)
{
    const auto at = [&](int a, int b) { return a >= 0 && a < k.w && b >= 0 && b < k.h && k.hucreler[b * k.w + a]; };
    Hucreler out(k.hucreler.size());
    for (int t = 0; t < k.hucreler.size(); ++t) {
        const int a = t % k.w;
        const int b = t / k.w;
        bool hepsi = true;
        for (int db = -1; db <= 1 && hepsi; ++db)
            for (int da = -1; da <= 1 && hepsi; ++da)
                hepsi = at(a + da, b + db);
        out[t] = hepsi;
    }
    return {k.px, k.pz, k.w, k.h, out};
}

// Kotlin: cost
int bedel(const QList<Iz>& ortu)
{
    int toplam = 0;
    for (const Iz& r : ortu)
        toplam += levhaBedeli(r.fw, r.fd);
    return toplam;
}

// Kotlin: fillFromCorner. Örtü ilk boş hücreden satır satır: orada sığan en büyük iz; satır ya da sütun boyunca
// arkasında tek hücrelik boşluk bırakan (o boşluk şerit ister) başka biri sığıyorsa atlanır.
QList<Iz> kosedenDoldur(const Hucreler& hucreler, int w, int h)
{
    Hucreler kalan = hucreler;
    QList<Iz> out;
    const auto bos = [&](int i, int j) { return i >= 0 && i < w && j >= 0 && j < h && kalan[j * w + i]; };
    const auto sigar = [&](int a, int b, int fw, int fd) {
        if (a + fw > w || b + fd > h)
            return false;
        for (int j = b; j < b + fd; ++j)
            for (int i = a; i < a + fw; ++i)
                if (!kalan[j * w + i])
                    return false;
        return true;
    };
    // İzin ilk satırı ya da sütunu boyunca hemen arkasında tek boş hücre.
    const auto bosluk = [&](int a, int b, int fw, int fd) {
        return (bos(a + fw, b) && !bos(a + fw + 1, b)) || (bos(a, b + fd) && !bos(a, b + fd + 1));
    };
    for (int k = 0; k < kalan.size(); ++k) {
        if (!kalan[k])
            continue;
        const int a = k % w;
        const int b = k / w;
        QList<std::pair<int, int>> sigan;
        for (const auto& iz : IZLER())
            if (sigar(a, b, iz.first, iz.second))
                sigan.append(iz);
        // fitting.firstOrNull { !leavesGap } ?: fitting.first()
        std::pair<int, int> secilen = sigan.first();
        for (const auto& iz : sigan) {
            if (!bosluk(a, b, iz.first, iz.second)) {
                secilen = iz;
                break;
            }
        }
        const auto [fw, fd] = secilen;
        for (int j = b; j < b + fd; ++j)
            for (int i = a; i < a + fw; ++i)
                kalan[j * w + i] = false;
        out.append({a, b, fw, fd});
    }
    return out;
}

// Kotlin: search. baslangic'tan (baslangicBedeli) ucuz bir örtü arar: her örtü ilk boş hücreye köşesiyle bir iz
// koyar, satır satır; orada her iz büyükten küçüğe denenir. Dal en iyiyi geçemeyecekse (hiçbir hücre
// hucreBedeliEnAz'dan azını katmaz), bütün arama ARAMA_BUTCESI adımdan sonra durur.
class Arama {
public:
    Arama(const Hucreler& hucreler, int w, int h, const QList<Iz>& baslangic, int baslangicBedeli)
        : kalan_(hucreler)
        , w_(w)
        , h_(h)
        , enIyi_(baslangic)
        , enIyiBedel_(baslangicBedeli)
    {
        for (bool b : kalan_)
            kalanSayisi_ += b ? 1 : 0;
    }

    QList<Iz> calistir(AramaSayaci* sayac)
    {
        git(0);
        if (sayac) {
            ++sayac->aramalar;
            if (adim_ > ARAMA_BUTCESI)
                ++sayac->butceyeTakilan;
        }
        return enIyi_;
    }

private:
    bool sigar(int a, int b, int fw, int fd) const
    {
        if (a + fw > w_ || b + fd > h_)
            return false;
        for (int j = b; j < b + fd; ++j)
            for (int i = a; i < a + fw; ++i)
                if (!kalan_[j * w_ + i])
                    return false;
        return true;
    }

    void koy(const Iz& r, bool deger)
    {
        for (int j = r.b; j < r.b + r.fd; ++j)
            for (int i = r.a; i < r.a + r.fw; ++i)
                kalan_[j * w_ + i] = deger;
    }

    void git(int baslangic)
    {
        if (++adim_ > ARAMA_BUTCESI)
            return;
        int k = baslangic;
        while (k < kalan_.size() && !kalan_[k])
            ++k;
        if (k == kalan_.size()) {
            if (bedel_ < enIyiBedel_) {
                enIyiBedel_ = bedel_;
                enIyi_ = yigin_;
            }
            return;
        }
        // Kotlin: cost + remaining * CELL_COST_MIN >= bestCost (Int + Int·Float → Float; Int karşılaştırmada Float).
        static const float hucreEnAz = hucreBedeliEnAz();
        if (static_cast<float>(bedel_) + static_cast<float>(kalanSayisi_) * hucreEnAz
            >= static_cast<float>(enIyiBedel_))
            return;
        const int a = k % w_;
        const int b = k / w_;
        for (const auto& [fw, fd] : IZLER()) {
            if (!sigar(a, b, fw, fd))
                continue;
            const Iz r{a, b, fw, fd};
            const int c = levhaBedeli(fw, fd);
            koy(r, false);
            yigin_.append(r);
            bedel_ += c;
            kalanSayisi_ -= fw * fd;
            git(k + 1);
            koy(r, true);
            yigin_.removeLast();
            bedel_ -= c;
            kalanSayisi_ += fw * fd;
            if (adim_ > ARAMA_BUTCESI)
                return;
        }
    }

    Hucreler kalan_;
    int w_;
    int h_;
    int kalanSayisi_ = 0;
    QList<Iz> enIyi_;
    int enIyiBedel_;
    QList<Iz> yigin_;
    int bedel_ = 0;
    int adim_ = 0;
};

// Kotlin: fill. hucreler (w × h) IZLER'den izlerle, birbirine binmeden örtülür, her biri (a, b, en, derinlik).
// 12 × 6 dışındaki her iz kenarı çift hücre olduğundan tek uzunlukta bir uzantı (alt yüzün ikinci kuşağında olur)
// bir hücre genişliğinde şerit bırakır; o yüzden dolgu her köşeden, satır satır ve sütun sütun yürür, en ucuz
// örtüyü (levhaBedeli) tutar ve oradan daha ucuzunu arar.
QList<Iz> doldur(const Hucreler& hucreler, int w, int h, AramaSayaci* sayac)
{
    QList<Iz> enIyi;
    bool enIyiVar = false;
    int enIyiBedel = std::numeric_limits<int>::max();
    for (int v = 0; v < 8; ++v) {
        const bool cevirX = (v & 1) != 0;
        const bool cevirZ = (v & 2) != 0;
        const bool dondur = (v & 4) != 0;
        const int tw = dondur ? h : w;
        const int th = dondur ? w : h;
        Hucreler t(qsizetype(tw) * th);
        for (int k = 0; k < tw * th; ++k) {
            int x = k % tw;
            int z = k / tw;
            if (dondur)
                std::swap(x, z);
            if (cevirX)
                x = w - 1 - x;
            if (cevirZ)
                z = h - 1 - z;
            t[k] = hucreler[z * w + x];
        }
        QList<Iz> ortu;
        for (Iz r : kosedenDoldur(t, tw, th)) {
            if (dondur) {
                std::swap(r.a, r.b);
                std::swap(r.fw, r.fd);
            }
            if (cevirX)
                r.a = w - r.a - r.fw;
            if (cevirZ)
                r.b = h - r.b - r.fd;
            ortu.append(r);
        }
        const int c = bedel(ortu);
        if (c < enIyiBedel) {
            enIyi = ortu;
            enIyiBedel = c;
            enIyiVar = true;
        }
    }
    Q_ASSERT(enIyiVar); // Kotlin best!!: ilk örtünün bedeli Int.MAX_VALUE'dan küçüktür.
    return Arama(hucreler, w, h, enIyi, enIyiBedel).calistir(sayac);
}

} // namespace

// Kotlin: PieceTerrain.underside
QList<Levha> altYuz(const QList<Levha>& taban, AramaSayaci* sayac)
{
    if (taban.isEmpty())
        return {};
    float minX = taban.first().minX(), minZ = taban.first().minZ();
    float maxX = taban.first().maxX(), maxZ = taban.first().maxZ();
    for (qsizetype i = 1; i < taban.size(); ++i) {
        minX = minF(minX, taban[i].minX());
        minZ = minF(minZ, taban[i].minZ());
        maxX = maxF(maxX, taban[i].maxX());
        maxZ = maxF(maxZ, taban[i].maxZ());
    }
    const int ux0 = toIntF(minX);
    const int uz0 = toIntF(minZ);
    const int uw = toIntF(maxX) - ux0;
    const int uh = toIntF(maxZ) - uz0;
    Hucreler birimler(qsizetype(uw) * uh, false);
    for (const Levha& s : taban)
        for (int z = toIntF(s.minZ()); z < toIntF(s.maxZ()); ++z)
            for (int x = toIntF(s.minX()); x < toIntF(s.maxX()); ++x)
                birimler[(z - uz0) * uw + x - ux0] = true;
    // Taban haritanın 2 birimlik ızgarasında durur: paritesi köşesininki.
    const int px = floorMod(ux0, 2);
    const int pz = floorMod(uz0, 2);
    Katman ust = katman(birimler, uw, uh, px, pz);
    QList<Levha> out;
    int tepe = -TABAN_YUKSEKLIGI;
    for (int k = 0; k < KUSAKLAR; ++k) {
        const Katman sonraki = k == 0 ? iceri(ust) : katman(raster(ust, uw, uh), uw, uh, 1 - ust.px, 1 - ust.pz);
        for (const Iz& r : doldur(sonraki.hucreler, sonraki.w, sonraki.h, sayac)) {
            const int mx = ux0 + sonraki.px + 2 * r.a;
            const int mz = uz0 + sonraki.pz + 2 * r.b;
            out.append(Levha{2 * r.fw, 2 * r.fd, KUSAK_YUKSEKLIGI, static_cast<float>(mx + r.fw),
                             static_cast<float>(mz + r.fd), static_cast<float>(tepe - KUSAK_YUKSEKLIGI)});
        }
        tepe -= KUSAK_YUKSEKLIGI;
        ust = sonraki;
    }
    return out;
}

// Kotlin: PieceTerrain.build
DogaArazisi kur(int x0, int z0, int w, int h, const QList<bool>& ic, const QList<int>& seviye, float offX, float offZ,
                AramaSayaci* sayac)
{
    const int uw = 2 * w;
    const int uh = 2 * h;
    Hucreler birimler(qsizetype(uw) * uh);
    for (int t = 0; t < uw * uh; ++t)
        birimler[t] = ic[(t / uw / 2) * w + (t % uw) / 2];
    const Katman taban = katman(birimler, uw, uh, 0, 0);
    const auto seviyesi = [&](int t) { return seviye[(t / taban.w) * w + t % taban.w]; };
    // Haritanın kendi seviyeleri: bütün bloklara uyarlar, parça sınırları da; yükselti bir bloğun altında kalmaz,
    // sınırın öbür yanında sonraki parçada sürer.
    Hucreler bir(taban.hucreler.size());
    Hucreler iki(taban.hucreler.size());
    for (int t = 0; t < taban.hucreler.size(); ++t) {
        bir[t] = taban.hucreler[t] && seviyesi(t) >= 1;
        iki[t] = bir[t] && seviyesi(t) >= 2;
    }
    QList<Levha> levhalar;
    const auto koy = [&](const Katman& k, const Hucreler& hucreler, int yukseklik, int tabanY) {
        for (const Iz& r : doldur(hucreler, k.w, k.h, sayac)) {
            const int mx = 2 * x0 + k.px + 2 * r.a;
            const int mz = 2 * z0 + k.pz + 2 * r.b;
            levhalar.append(Levha{2 * r.fw, 2 * r.fd, yukseklik, static_cast<float>(mx + r.fw) - offX,
                                  static_cast<float>(mz + r.fd) - offZ, static_cast<float>(tabanY)});
        }
    };
    koy(taban, taban.hucreler, TABAN_YUKSEKLIGI, -TABAN_YUKSEKLIGI);
    koy(taban, bir, SEVIYE, 0);
    koy(taban, iki, SEVIYE, SEVIYE);
    return DogaArazisi(levhalar);
}

} // namespace kelam::orman::ParcaArazi
