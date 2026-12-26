#include "cekirdek/orman/DunyaPlani.h"

#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/ParcaArazi.h"
#include "cekirdek/orman/SplitMix.h"

#include <algorithm>
#include <array>

namespace kelam::orman {

namespace {

// ---- Parçalar (hücre).
// Kotlin: TAB_WIDTH. Diller bu kadar hücre geniş (iki blok: 8 birimlik koy, hiç yarık değil).
constexpr int DIL_ENI = 4;

// ---- Yaylalar (BLOK × BLOK hücrelik bloklar).
// Kotlin: NOISE. Alanın kafesi, blok: yaylalar birkaç kafes adımı genişliğinde.
constexpr int GURULTU = 5;
// Kotlin: PLATEAU_AT, HILL_AT. Alan bunun üstünde yayla, TEPE_ESIGI üstünde tepe.
constexpr float YAYLA_ESIGI = 0.64f;
constexpr float TEPE_ESIGI = 0.80f;
// Kotlin: DETAIL. Organik hatlar için üstte ince bir oktav.
constexpr float AYRINTI = 0.3f;
// Kotlin: MARGIN. Pencerenin seviyelerinin bağlı olduğu çevre blokları: kapatma, açma, tepenin halkası ve açması.
constexpr int PAY = 8;

// Kotlin: MAX_REACH. Bir yükselti bileşeni en çok bu kadar (hücre) uzakta aranır; haritanınkiler yaklaşmaz bile.
constexpr int EN_UZAK = 512;
// Kotlin: SIDES
constexpr int YANLAR[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

// Kotlin: karma tuzları S_CHECKER, S_TAB_X, S_TAB_Z, S_FIELD, S_DETAIL
constexpr int T_DAMA = 1;
constexpr int T_DIL_X = 2;
constexpr int T_DIL_Z = 3;
constexpr int T_ALAN = 10;
constexpr int T_AYRINTI = 11;

// Kotlin: dx2, dz2, d2. Düğümün anma ortası birim cinsinden (tam ve çift).
int dx2(QPoint n)
{
    return DunyaPlani::HUCRE * DunyaPlani::KENAR * n.x();
}

int dz2(QPoint n)
{
    return DunyaPlani::HUCRE * DunyaPlani::KENAR * n.y();
}

qint64 d2(QPoint n)
{
    return qint64(dx2(n)) * dx2(n) + qint64(dz2(n)) * dz2(n);
}

int isaret(qint64 v)
{
    return v > 0 ? 1 : (v < 0 ? -1 : 0);
}

// Kotlin: spiral. Düğümler sarmal sırada: (0, 0) düğümünden uzaklık, sonra +x'ten +z'ye açı.
int sarmal(QPoint a, QPoint b)
{
    const int c = d2(a) < d2(b) ? -1 : (d2(a) > d2(b) ? 1 : 0);
    if (c != 0)
        return c;
    const auto yari = [](QPoint n) { return (dz2(n) > 0 || (dz2(n) == 0 && dx2(n) > 0)) ? 0 : 1; };
    const int h = yari(a) < yari(b) ? -1 : (yari(a) > yari(b) ? 1 : 0);
    if (h != 0)
        return h;
    // Aynı yarı düzlem: b a'nın saat yönü tersindeyse (+x'ten +z'ye) önce a.
    const qint64 capraz = qint64(dx2(a)) * dz2(b) - qint64(dz2(a)) * dx2(b);
    return -isaret(capraz);
}

// Kotlin: checker. (i, j) karesinin dama rengi.
int dama(int i, int j)
{
    return (i + j) & 1;
}

// Kotlin: lo. i karesinin alt köşesi (hücre), iki eksende de; (0, 0) karesi başlangıç noktasında ortalı.
int alt(int i)
{
    return i * DunyaPlani::KENAR - DunyaPlani::KENAR / 2;
}

// Kotlin: box. Düğümün parçasını çevreleyen hücreler: karesi ve uzattığı diller (x0, x1, z0, z1).
std::array<int, 4> kutu(QPoint n)
{
    const int x0 = alt(n.x());
    const int z0 = alt(n.y());
    const int uzanti = DunyaPlani::CIKINTI;
    return {x0 - uzanti, x0 + DunyaPlani::KENAR + uzanti, z0 - uzanti, z0 + DunyaPlani::KENAR + uzanti};
}

// Kotlin: dilate. Küme sekiz yöne birer büyütülmüş.
QList<bool> genislet(const QList<bool>& kume, int w, int h)
{
    QList<bool> out(qsizetype(w) * h);
    for (int t = 0; t < w * h; ++t) {
        const int i = t % w;
        const int j = t / w;
        bool biri = false;
        for (int b = -1; b <= 1 && !biri; ++b)
            for (int a = -1; a <= 1 && !biri; ++a) {
                const int x = i + a;
                const int y = j + b;
                biri = x >= 0 && x < w && y >= 0 && y < h && kume[y * w + x];
            }
        out[t] = biri;
    }
    return out;
}

// Kotlin: erode. Küme sekiz yöne birer küçültülmüş (ızgara dışı içinde sayılır).
QList<bool> asindir(const QList<bool>& kume, int w, int h)
{
    QList<bool> out(qsizetype(w) * h);
    for (int t = 0; t < w * h; ++t) {
        const int i = t % w;
        const int j = t / w;
        bool hepsi = true;
        for (int b = -1; b <= 1 && hepsi; ++b)
            for (int a = -1; a <= 1 && hepsi; ++a) {
                const int x = i + a;
                const int y = j + b;
                hepsi = x < 0 || x >= w || y < 0 || y >= h || kume[y * w + x];
            }
        out[t] = hepsi;
    }
    return out;
}

// Kotlin: opening. Kümenin, kümenin bir n × n bloğunda kalan hücreleri (ızgara dışı içinde sayılmaz).
QList<bool> ac(const QList<bool>& kume, int w, int h, int n = 2)
{
    const auto at = [&](int i, int j) { return i >= 0 && i < w && j >= 0 && j < h && kume[j * w + i]; };
    const auto blok = [&](int i, int j) {
        for (int b = j; b < j + n; ++b)
            for (int a = i; a < i + n; ++a)
                if (!at(a, b))
                    return false;
        return true;
    };
    QList<bool> out(qsizetype(w) * h, false);
    for (int j = 1 - n; j < h; ++j)
        for (int i = 1 - n; i < w; ++i) {
            if (!blok(i, j))
                continue;
            for (int b = std::max(j, 0); b < std::min(j + n, h); ++b)
                for (int a = std::max(i, 0); a < std::min(i + n, w); ++a)
                    out[b * w + a] = true;
        }
    return out;
}

} // namespace

// Kotlin: Tab. Kenardaki dil: uzak (far) yandaki kareye girer (yoksa yakındakine), kenar boyunca bas hücreden
// başlar, en hücre geniş, derinlik derin.
struct DunyaPlani::Dil {
    bool uzak;
    int bas;
    int en;
    int derinlik;
};

DunyaPlani::DunyaPlani(qint64 tohum)
    : tohum_(tohum)
    , xCepleri_(karma(T_DAMA, 0, 0).nextInt(2)) // Kotlin: xPockets. Hangi renk x'e bakan kenarlarında koy alır.
{
}

qint64 DunyaPlani::anahtar(int a, int b)
{
    return qint64((quint64(quint32(a)) << 32) | quint32(b));
}

// Kotlin: rng. Her (tuz, a, b) için bir SplitMix akışı.
SplitMix DunyaPlani::karma(int tuz, int a, int b) const
{
    const qint64 k = SplitMix(tohum_ ^ qint64(quint64(qint64(tuz)) << 40)).nextLong();
    const qint64 l = SplitMix(k ^ qint64(a)).nextLong();
    return SplitMix(l ^ qint64(quint64(qint64(b)) << 20));
}

bool DunyaPlani::xBoyuncaCep(int i, int j) const
{
    return dama(i, j) == xCepleri_;
}

// Kotlin: tab. (i, j) karesiyle x boyunca (xBoyunca) ya da z boyunca sonrakinin arasındaki kenarın dili. Koyu alan
// kare, koy kenarları o yöne bakandır. Köşelerden en az KOSE hücre uzakta çift hücrede başlar (KENAR 8, DIL_ENI 4
// ile: ortada), CIKINTI derin.
DunyaPlani::Dil DunyaPlani::dil(int i, int j, bool xBoyunca) const
{
    const int ni = xBoyunca ? i + 1 : i;
    const int nj = xBoyunca ? j : j + 1;
    const bool uzak = xBoyuncaCep(ni, nj) == xBoyunca;
    SplitMix r = karma(xBoyunca ? T_DIL_X : T_DIL_Z, i, j);
    const int bas = KOSE + 2 * r.nextInt((KENAR - 2 * KOSE - DIL_ENI) / 2 + 1);
    return {uzak, bas, DIL_ENI, CIKINTI};
}

// Kotlin: nodeOf. (x, z) hücresini tutan parçanın düğümü: karesininki, komşunun dili oraya uzanmıyorsa.
QPoint DunyaPlani::dugumu(int x, int z) const
{
    const int i = floorDiv(x + KENAR / 2, KENAR);
    const int j = floorDiv(z + KENAR / 2, KENAR);
    const int u = x - alt(i);
    const int v = z - alt(j);
    if (xBoyuncaCep(i, j)) {
        {
            const Dil t = dil(i - 1, j, true);
            if (t.uzak && u < t.derinlik && v - t.bas >= 0 && v - t.bas < t.en)
                return {i - 1, j};
        }
        {
            const Dil t = dil(i, j, true);
            if (!t.uzak && u >= KENAR - t.derinlik && v - t.bas >= 0 && v - t.bas < t.en)
                return {i + 1, j};
        }
    } else {
        {
            const Dil t = dil(i, j - 1, false);
            if (t.uzak && v < t.derinlik && u - t.bas >= 0 && u - t.bas < t.en)
                return {i, j - 1};
        }
        {
            const Dil t = dil(i, j, false);
            if (!t.uzak && v >= KENAR - t.derinlik && u - t.bas >= 0 && u - t.bas < t.en)
                return {i, j + 1};
        }
    }
    return {i, j};
}

// Kotlin: cover. Sırayı d2'si erim2'ye (karesi, d2 ölçeğinde) kadar olan her düğüme genişletir.
void DunyaPlani::kapsa(qint64 erim2)
{
    if (erim2 <= kapsanan_)
        return;
    const qint64 hedef = std::max({erim2, kapsanan_ * 4, qint64(8) * KENAR * KENAR * HUCRE * HUCRE});
    qint64 r = 0;
    while (r * r < hedef)
        ++r;
    QList<QPoint> dugumler;
    const int erim = int(r / (HUCRE * KENAR)) + 1;
    for (int j = -erim; j <= erim; ++j)
        for (int i = -erim; i <= erim; ++i) {
            const QPoint n(i, j);
            if (d2(n) <= hedef)
                dugumler.append(n);
        }
    std::stable_sort(dugumler.begin(), dugumler.end(), [](QPoint a, QPoint b) { return sarmal(a, b) < 0; });
    sira_.clear();
    sirasi_.clear();
    for (qsizetype k = 0; k < dugumler.size(); ++k) {
        sira_.append(dugumler[k]);
        sirasi_.insert(anahtar(dugumler[k].x(), dugumler[k].y()), int(k));
    }
    kapsanan_ = hedef;
}

QPoint DunyaPlani::dugum(int no)
{
    Q_ASSERT(no >= 0);
    while (sira_.size() <= no)
        kapsa(std::max(kapsanan_ * 4, qint64(1)));
    return sira_[no];
}

int DunyaPlani::sirasi(QPoint n)
{
    kapsa(d2(n));
    const auto it = sirasi_.constFind(anahtar(n.x(), n.y()));
    Q_ASSERT(it != sirasi_.cend());
    return *it;
}

int DunyaPlani::parcaNo(int x, int z)
{
    return sirasi(dugumu(x, z));
}

QList<QPoint> DunyaPlani::hucreler(int parca)
{
    const QPoint n = dugum(parca);
    const auto [x0, x1, z0, z1] = kutu(n);
    QList<QPoint> out;
    for (int z = z0; z < z1; ++z)
        for (int x = x0; x < x1; ++x)
            if (dugumu(x, z) == n)
                out.append({x, z});
    return out;
}

const PlanParcasi& DunyaPlani::parca(int no)
{
    const auto bulunan = parcalar_.find(no);
    if (bulunan != parcalar_.end())
        return bulunan->second;
    const QPoint n = dugum(no);
    const auto [x0, x1, z0, z1] = kutu(n);
    const int w = x1 - x0;
    const int h = z1 - z0;
    QList<bool> ic(qsizetype(w) * h);
    for (int t = 0; t < w * h; ++t)
        ic[t] = dugumu(x0 + t % w, z0 + t / w) == n;
    const QList<int> lv = seviyeler(x0, z0, w, h);
    // Ortası çevresinde: karenin ortası, tam birim.
    const auto offX = static_cast<float>(dx2(n));
    const auto offZ = static_cast<float>(dz2(n));
    DogaArazisi arazi = ParcaArazi::kur(x0, z0, w, h, ic, lv, offX, offZ);
    return parcalar_.emplace(no, PlanParcasi{no, std::move(arazi), offX, offZ, offX, offZ}).first->second;
}

QPointF DunyaPlani::merkez(int no)
{
    const QPoint n = dugum(no);
    return {static_cast<float>(dx2(n)), static_cast<float>(dz2(n))};
}

// ---------------------------------------------------------------------------------------------------------------
// Seviyeler.

// Kotlin: noise (corner: karma(tuz, a, b).nextFloat()). Bloklar üstünde yumuşak değer gürültüsü, kafes adim blok,
// (bx, bz) bloğunda.
float DunyaPlani::gurultu(int tuz, int adim, int bx, int bz) const
{
    const auto kose = [&](int a, int b) { return karma(tuz, a, b).nextFloat(); };
    const int a = floorDiv(bx, adim);
    const int b = floorDiv(bz, adim);
    const auto s = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float fx = s((static_cast<float>(bx - a * adim) + 0.5f) / static_cast<float>(adim));
    const float fz = s((static_cast<float>(bz - b * adim) + 0.5f) / static_cast<float>(adim));
    const float ust = kose(a, b) + (kose(a + 1, b) - kose(a, b)) * fx;
    const float altSira = kose(a, b + 1) + (kose(a + 1, b + 1) - kose(a, b + 1)) * fx;
    return ust + (altSira - ust) * fz;
}

// Kotlin: field. (bx, bz) bloğunda yayla alanı.
float DunyaPlani::alan(int bx, int bz) const
{
    return (gurultu(T_ALAN, GURULTU, bx, bz) + AYRINTI * gurultu(T_AYRINTI, GURULTU / 2, bx, bz)) / (1.0f + AYRINTI);
}

int DunyaPlani::seviye(int x, int z) const
{
    return seviyeler(x, z, 1, 1)[0];
}

QList<int> DunyaPlani::seviyeler(int x0, int z0, int en, int boy) const
{
    const int m = PAY;
    const int bx0 = floorDiv(x0, BLOK) - m;
    const int bz0 = floorDiv(z0, BLOK) - m;
    const int bw = floorDiv(x0 + en - 1, BLOK) + m + 1 - bx0;
    const int bh = floorDiv(z0 + boy - 1, BLOK) + m + 1 - bz0;
    QList<float> f(qsizetype(bw) * bh);
    for (int t = 0; t < bw * bh; ++t)
        f[t] = alan(bx0 + t % bw, bz0 + t / bw);
    // Yayla: eşiğin üstündeki alan, kapatılmış (bir blokluk çentik ya da boşluk yok) ve açılmış (iki bloktan dar
    // kısım yok).
    QList<bool> ham(f.size());
    for (qsizetype t = 0; t < f.size(); ++t)
        ham[t] = f[t] > YAYLA_ESIGI;
    const QList<bool> bir = ac(asindir(genislet(ham, bw, bh), bw, bh), bw, bh);
    // Tepe: daha da yüksek, yaylanın bir blok içinde, iki bloktan dar kısım yok.
    const QList<bool> ic = asindir(bir, bw, bh);
    QList<bool> tepe(f.size());
    for (qsizetype t = 0; t < f.size(); ++t)
        tepe[t] = f[t] > TEPE_ESIGI && ic[t];
    const QList<bool> iki = ac(tepe, bw, bh);
    QList<int> out(qsizetype(en) * boy);
    for (int t = 0; t < en * boy; ++t) {
        const int b = (floorDiv(z0 + t / en, BLOK) - bz0) * bw + (floorDiv(x0 + t % en, BLOK) - bx0);
        out[t] = iki[b] ? 2 : (bir[b] ? 1 : 0);
    }
    return out;
}

std::pair<float, float> DunyaPlani::yukseltiMerkezi(int seviye, int x, int z)
{
    QHash<qint64, std::pair<float, float>>& onbellek = merkezler_[seviye - 1];
    const auto var = onbellek.constFind(anahtar(x, z));
    if (var != onbellek.cend())
        return *var;
    int erim = 32;
    while (true) {
        const int x0 = x - erim;
        const int z0 = z - erim;
        const int w = 2 * erim + 1;
        const QList<int> lv = seviyeler(x0, z0, w, w);
        if (lv[erim * w + erim] < seviye)
            qFatal("DunyaPlani::yukseltiMerkezi: hücre %d,%d %d. seviyede değil", x, z, seviye);
        QList<int> parca;
        QList<bool> gorulen(qsizetype(w) * w, false);
        parca.append(erim * w + erim);
        gorulen[erim * w + erim] = true;
        bool kenar = false;
        qsizetype n = 0;
        while (n < parca.size()) {
            const int t = parca[n++];
            const int a = t % w;
            const int b = t / w;
            if (a == 0 || b == 0 || a == w - 1 || b == w - 1)
                kenar = true;
            for (const auto& yan : YANLAR) {
                const int u = a + yan[0];
                const int v = b + yan[1];
                if (u < 0 || u >= w || v < 0 || v >= w)
                    continue;
                const int k = v * w + u;
                if (!gorulen[k] && lv[k] >= seviye) {
                    gorulen[k] = true;
                    parca.append(k);
                }
            }
        }
        if (kenar) {
            // Pencereden geniş bir bileşenin ortası hücrelerinden hangisinin önce sorulduğuna bağlı olurdu (her
            // sorgunun penceresi onda ortalı): bu haritada olmaz, yaylalar en çok birkaç parça genişliğinde; daha
            // genişi bozuk alan demektir.
            if (erim >= EN_UZAK)
                qFatal("DunyaPlani::yukseltiMerkezi: %d. seviye bileşeni %d,%d çevresinde %d hücreyi aşıyor", seviye,
                       x, z, EN_UZAK);
            erim *= 2;
            continue;
        }
        double sx = 0.0;
        double sz = 0.0;
        for (int t : parca) {
            sx += x0 + t % w;
            sz += z0 + t / w;
        }
        const std::pair<float, float> orta{static_cast<float>((sx / double(parca.size())) * HUCRE + 1),
                                           static_cast<float>((sz / double(parca.size())) * HUCRE + 1)};
        for (int t : parca)
            onbellek.insert(anahtar(x0 + t % w, z0 + t / w), orta);
        return orta;
    }
}

} // namespace kelam::orman
