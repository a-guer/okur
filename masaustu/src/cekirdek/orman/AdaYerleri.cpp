#include "cekirdek/orman/AdaYerleri.h"

#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/SplitMix.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <vector>

namespace kelam::orman {

namespace {

// Kotlin: Side.entries ve (dx, dz)
constexpr std::array<Yon, 4> YONLER{Yon::Kuzey, Yon::Dogu, Yon::Guney, Yon::Bati};

float yonDx(Yon y)
{
    return y == Yon::Dogu ? 1.0f : (y == Yon::Bati ? -1.0f : 0.0f);
}

float yonDz(Yon y)
{
    return y == Yon::Guney ? 1.0f : (y == Yon::Kuzey ? -1.0f : 0.0f);
}

// Kotlin: TreeFamily.entries
constexpr std::array<AgacAilesi, 4> AILELER{AgacAilesi::Cam, AgacAilesi::Yuvarlak, AgacAilesi::Kubik,
                                            AgacAilesi::Semsiye};

// Kotlin: TreeFamily.spacing. Bir korunun en yakın iki gövdesi (rastgele 0..0.3 ekten önce).
float aileAraligi(AgacAilesi a)
{
    switch (a) {
    case AgacAilesi::Cam: return 1.9f;
    case AgacAilesi::Kubik: return 2.0f;
    case AgacAilesi::Yuvarlak: return 2.1f;
    case AgacAilesi::Semsiye: return 2.2f;
    }
    return 0.0f;
}

// Kotlin: TreeFamily.weight. Bir koru için ne sıklıkla seçildiği, ötekilere göre.
int aileAgirligi(AgacAilesi a)
{
    switch (a) {
    case AgacAilesi::Cam: return 4;
    case AgacAilesi::Yuvarlak: return 3;
    case AgacAilesi::Kubik: return 3;
    case AgacAilesi::Semsiye: return 1;
    }
    return 0;
}

// Kotlin: variants(shape, letters)
QStringList cesitler(int bicim, QStringView harfler)
{
    QStringList l;
    for (QChar h : harfler)
        l.append(QStringLiteral("Tree_%1_%2").arg(bicim).arg(h));
    return l;
}

// Kotlin: SpotPlanner sabitleri (yalnız burada kullanılanlar).
using YerPlanlayici::EN_AZ_ARALIK;
using YerPlanlayici::KORU_ARALIGI;
using YerPlanlayici::KORU_BAG;
using YerPlanlayici::KURU_BAG;
constexpr float ALAN_BASINA_YER = 5.5f; // AREA_PER_SPOT
constexpr float HUCRE = 0.4f;           // CELL
constexpr float YAMA_BAGI = KURU_BAG;   // PATCH_LINK
constexpr float SARSINTI = 0.9f;        // JITTER
constexpr float ODA_YARICAPI = 2.5f;    // ROOM_RADIUS
constexpr float GENIS = 0.4f;           // ROOMY
constexpr float SERIT_BEDELI = 2.5f;    // STRIP_COST
constexpr float SIRA_BEDELI = 3.0f;     // ROW_COST
constexpr float SIRA_ENI = 0.6f;        // ROW_WIDTH
constexpr float UZAK = 0.8f;            // AWAY
constexpr float UZAK_SINIRI = 6.0f;     // AWAY_CAP
constexpr float ACIK_YARICAP = 4.5f;    // OPEN_RADIUS
constexpr float YENI_PLAKA_ODULU = 25.0f; // NEW_PLATE_BONUS
constexpr int PLAKA_PAYI = 2;           // PLATE_RESERVE
constexpr int BASLANGIC_DENEMESI = 6;   // START_TRIES
constexpr float KIYI_ERIMI = 1.1f;      // SHORE_REACH
constexpr float EN_AZ_ILERLEME = 0.3f;  // MIN_PROGRESS
constexpr int PLAKA_EN_AZ = 20;         // PLATE_MIN
constexpr float ORTU_YARICAPI = 3.5f;   // COVER_RADIUS
constexpr float ORTU_AGIRLIGI = 80.0f;  // COVER_WEIGHT
constexpr float PLAKA_AGIRLIGI = 30.0f; // PLATE_WEIGHT
// Kotlin: GREEN_BANDS, LEANS
constexpr std::array<float, 6> YESIL_KUSAKLAR{0.15f, 0.15f, 0.15f, 0.25f, 0.25f, 0.25f};
constexpr std::array<float, 6> EGILIMLER{0.0f, 1.0f, -1.0f, 0.0f, 1.0f, -1.0f};
constexpr int EN_AZ_TUR = 3; // MIN_ROUNDS
constexpr int EN_COK_TUR = 6; // MAX_ROUNDS
constexpr float BIRLESIM_ADIMI = 0.5f; // JOIN_STEP
constexpr float BIRLESIM_YANI = 0.3f;  // JOIN_SIDE

// Kotlin: Float.coerceAtLeast
float enAz(float f, float alt)
{
    return f < alt ? alt : f;
}

// Kotlin: Candidate. Dikilebilir bir nokta; u çöl yanına doğru, v çapraz, plaka üstünde durduğu levhanın plakası.
struct Aday {
    float x;
    float z;
    int plaka;
    float u = 0.0f;
    float v = 0.0f;
    int oda = 0;            // Kotlin: room. ODA_YARICAPI içindeki aday sayısı.
    float gurultu = 0.0f;   // Kotlin: noise. Bu yerleşimin rastgele sarsıntısı.
};
using Adaylar = std::vector<Aday>;

// Kotlin: Grove. uyeler aday sıraları (Kotlin'de nesne kimliği; burada sıra eşitliği).
struct Koru {
    AgacAilesi aile;
    float aralik;
    int kota;
    int baslangic;
    QList<int> uyeler;
};

// Kotlin: d2
float d2(const Aday& a, const Aday& b)
{
    return (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z);
}

// Kotlin: Iterable<T>.minOf / maxOf { Float }: Math.min/max ile katlanır.
template <class F>
float enKucugu(const QList<int>& l, F f)
{
    float m = f(l.first());
    for (qsizetype i = 1; i < l.size(); ++i)
        m = minF(m, f(l[i]));
    return m;
}

template <class F>
float enBuyugu(const QList<int>& l, F f)
{
    float m = f(l.first());
    for (qsizetype i = 1; i < l.size(); ++i)
        m = maxF(m, f(l[i]));
    return m;
}

// Kotlin: Island. Dikilecek adanın sabitleri.
struct AdaBilgisi {
    QList<int> plakalar; // Yer olan plakalar.
    float uMin;
    float uMax;
    int hedef;
    int enCokOda; // Kotlin: maxRoom
};

// Kotlin: linkedFrom. tumu'nden hangileri kaynak'tan en çok KURU_BAG adımlarla ulaşılır.
QList<bool> baglilar(const Adaylar& adaylar, const QList<int>& tumu, int kaynak)
{
    QList<bool> ulasilan(tumu.size(), false);
    QList<qsizetype> yigin;
    for (qsizetype i = 0; i < tumu.size(); ++i) {
        if (tumu[i] == kaynak) {
            ulasilan[i] = true;
            yigin.append(i);
        }
    }
    while (!yigin.isEmpty()) {
        const qsizetype i = yigin.takeLast();
        for (qsizetype j = 0; j < tumu.size(); ++j) {
            if (!ulasilan[j] && d2(adaylar[tumu[i]], adaylar[tumu[j]]) <= KURU_BAG * KURU_BAG) {
                ulasilan[j] = true;
                yigin.append(j);
            }
        }
    }
    return ulasilan;
}

bool hepsi(const QList<bool>& l)
{
    return std::all_of(l.cbegin(), l.cend(), [](bool b) { return b; });
}

// Kotlin: inRow. c, uyeler'in ikisiyle aynı çizgide mi (koru bir öbek, sıra değil).
bool sirada(const Adaylar& adaylar, const QList<int>& uyeler, const Aday& c)
{
    for (qsizetype i = 0; i < uyeler.size(); ++i) {
        for (qsizetype j = i + 1; j < uyeler.size(); ++j) {
            const Aday& a = adaylar[uyeler[i]];
            const Aday& b = adaylar[uyeler[j]];
            const float ex = b.x - a.x;
            const float ez = b.z - a.z;
            const float uzunluk = kok(ex * ex + ez * ez);
            if (uzunluk < 1e-3f)
                continue;
            const float sapma = std::abs((c.x - a.x) * ez - (c.z - a.z) * ex) / uzunluk;
            if (sapma < SIRA_ENI)
                return true;
        }
    }
    return false;
}

// Kotlin: layOut. Bir yerleşim: korular sırayla başlatılıp büyütülür, sonra çöl kıyısına uzatılır, boş plakalar
// ve kopuk korular bağlanır, hedefe doldurulur.
class Yerlesim {
public:
    Yerlesim(const Adaylar& adaylar, const AdaBilgisi& ada) : adaylar_(adaylar), ada_(ada) {}

    QList<Koru> kur(const QList<int>& kotalar, const QList<AgacAilesi>& aileler, const QList<float>& araliklar,
                    float kusak, float egilim);

private:
    // Kotlin: total
    int toplam() const
    {
        int t = 0;
        for (const Koru& g : korular_)
            t += int(g.uyeler.size());
        return t;
    }

    // Kotlin: trees
    QList<int> agaclar() const
    {
        QList<int> l;
        for (const Koru& g : korular_)
            l.append(g.uyeler);
        return l;
    }

    const Aday& a(int i) const { return adaylar_[std::size_t(i)]; }

    // Kotlin: clearOf. kendi (koru sırası, yoksa -1) için serbest mi: öteki korulardan KORU_ARALIGI, kendi
    // ağaçlarından kendi aralığı kadar uzak.
    bool serbest(int c, qsizetype kendi) const
    {
        for (qsizetype g = 0; g < korular_.size(); ++g) {
            if (g == kendi)
                continue;
            for (int m : korular_[g].uyeler) {
                if (!(d2(a(m), a(c)) >= KORU_ARALIGI * KORU_ARALIGI))
                    return false;
            }
        }
        if (kendi >= 0) {
            const Koru& k = korular_[kendi];
            for (int m : k.uyeler) {
                if (!(d2(a(m), a(c)) >= k.aralik * k.aralik))
                    return false;
            }
        }
        return true;
    }

    bool yakininda(const QList<int>& uyeler, int c, float erim) const
    {
        return std::any_of(uyeler.cbegin(), uyeler.cend(), [&](int m) { return d2(a(m), a(c)) <= erim * erim; });
    }

    // Kotlin: grow. g'ye en iyi sonraki ağacı ekler: başlangıcına yakın, öteki korulardan uzak ya da colYonunde.
    bool buyut(qsizetype g, bool colYonunde = false)
    {
        QList<int> digerleri;
        for (qsizetype h = 0; h < korular_.size(); ++h) {
            if (h != g)
                digerleri.append(korular_[h].uyeler);
        }
        int enIyi = -1;
        float enIyiPuan = std::numeric_limits<float>::max();
        for (int c = 0; c < int(adaylar_.size()); ++c) {
            const Koru& k = korular_[g];
            if (!yakininda(k.uyeler, c, KORU_BAG))
                continue;
            if (!serbest(c, g))
                continue;
            const Aday& ca = a(c);
            const float serit = SERIT_BEDELI
                * enAz(1.0f - static_cast<float>(ca.oda) / (GENIS * static_cast<float>(ada_.enCokOda)), 0.0f);
            const float uzak = digerleri.isEmpty()
                ? 0.0f
                : minF(kok(enKucugu(digerleri, [&](int m) { return d2(a(m), ca); })), UZAK_SINIRI);
            const float sira = sirada(adaylar_, k.uyeler, ca) ? SIRA_BEDELI : 0.0f;
            const float puan = serit + sira + ca.gurultu
                + (colYonunde ? -ca.u : kok(d2(ca, a(k.baslangic))) - UZAK * uzak);
            if (puan < enIyiPuan) {
                enIyiPuan = puan;
                enIyi = c;
            }
        }
        if (enIyi < 0)
            return false;
        korular_[g].uyeler.append(enIyi);
        return true;
    }

    // Kotlin: groves.first { nearest in it.members }.members += c
    void enYakininKorusuna(int enYakin, int c)
    {
        for (Koru& g : korular_) {
            if (g.uyeler.contains(enYakin)) {
                g.uyeler.append(c);
                return;
            }
        }
        qFatal("YerPlanlayici: ağaç hiçbir koruda değil");
    }

    QList<int> secenekler(int k, float kusak, float egilim) const;
    void coleUzat();
    void bosPlakalar();
    void baglantilar();

    const Adaylar& adaylar_;
    const AdaBilgisi& ada_;
    QList<Koru> korular_;
};

// Kotlin: layOut içindeki options. Bu korunun deneneceği başlangıçlar, iyiden kötüye.
QList<int> Yerlesim::secenekler(int k, float kusak, float egilim) const
{
    const int n = int(adaylar_.size());
    const float genisSinir = GENIS * static_cast<float>(ada_.enCokOda);
    QList<int> sonuc;
    if (k == 0) {
        // Yeşil uçta, bir koruya yer olan yerde (dar bir şeritte değil).
        QList<int> genis;
        for (int c = 0; c < n; ++c) {
            if (static_cast<float>(a(c).oda) >= genisSinir)
                genis.append(c);
        }
        const float bas = enKucugu(genis, [&](int c) { return a(c).u; });
        for (int c : genis) {
            if (a(c).u <= bas + (ada_.uMax - ada_.uMin) * kusak)
                sonuc.append(c);
        }
        kararliTersSirala(sonuc, [&](int c) {
            const Aday& ca = a(c);
            return static_cast<float>(ca.oda) * (1.0f - ca.gurultu / SARSINTI * 0.4f) + egilim * ca.v * 5.0f;
        });
        return sonuc;
    }
    // Şimdiye dek dikilenlerin yanında, açık yanlarında: çevresinde en çok boş zemin olan yer, en iyisi ağaçsız bir
    // plakada. Olmazsa bir ağaca en yakın serbest nokta.
    const QList<int> tumu = agaclar();
    QList<int> serbestler;
    for (int c = 0; c < n; ++c) {
        if (serbest(c, -1))
            serbestler.append(c);
    }
    QList<int> kullanilan;
    for (int m : tumu) {
        if (!kullanilan.contains(a(m).plaka))
            kullanilan.append(a(m).plaka);
    }
    const auto acik = [&](int c) {
        int sayi = 0;
        for (int f : serbestler) {
            if (d2(a(f), a(c)) <= ACIK_YARICAP * ACIK_YARICAP)
                ++sayi;
        }
        return sayi;
    };
    QList<int> yakin;
    for (int c : serbestler) {
        if (static_cast<float>(a(c).oda) >= genisSinir && yakininda(tumu, c, KURU_BAG))
            yakin.append(c);
    }
    if (yakin.isEmpty()) {
        for (int c : serbestler) {
            if (yakininda(tumu, c, KURU_BAG))
                yakin.append(c);
        }
    }
    QList<std::pair<int, float>> puanli;
    for (int c : yakin) {
        const Aday& ca = a(c);
        const float odul = kullanilan.contains(ca.plaka) ? 0.0f : YENI_PLAKA_ODULU;
        puanli.append({c, static_cast<float>(acik(c)) + odul + egilim * ca.v - ca.gurultu * 4.0f});
    }
    std::stable_sort(puanli.begin(), puanli.end(),
                     [](const auto& x, const auto& y) { return compareF(y.second, x.second) < 0; });
    for (const auto& [c, puan] : puanli)
        sonuc.append(c);
    if (sonuc.isEmpty()) {
        sonuc = serbestler;
        // Kotlin: free.sortedBy { c -> all.minOf { d2(it, c) } }
        QList<std::pair<int, float>> anahtarli;
        for (int c : sonuc)
            anahtarli.append({c, enKucugu(tumu, [&](int m) { return d2(a(m), a(c)); })});
        std::stable_sort(anahtarli.begin(), anahtarli.end(),
                         [](const auto& x, const auto& y) { return compareF(x.second, y.second) < 0; });
        sonuc.clear();
        for (const auto& [c, anahtar] : anahtarli)
            sonuc.append(c);
    }
    return sonuc;
}

// Kotlin: layOut, çöl yanına en yakın koru çölün kıyısına uzanır.
void Yerlesim::coleUzat()
{
    const auto uOf = [&](int m) { return a(m).u; };
    while (toplam() < YerPlanlayici::EN_COK_YER && enBuyugu(agaclar(), uOf) < ada_.uMax - KIYI_ERIMI) {
        const float on = enBuyugu(agaclar(), uOf);
        QList<int> sira;
        for (int g = 0; g < int(korular_.size()); ++g)
            sira.append(g);
        QList<float> koruOnu;
        for (const Koru& g : korular_)
            koruOnu.append(enBuyugu(g.uyeler, uOf));
        kararliTersSirala(sira, [&](int g) { return koruOnu[g]; });
        bool buyudu = false;
        for (int g : sira) {
            if (!buyut(g, true))
                continue;
            if (a(korular_[g].uyeler.last()).u > on) {
                buyudu = true;
                break;
            }
            korular_[g].uyeler.removeLast();
        }
        if (buyudu)
            continue;
        // Hiçbir koru kuralları içinde oraya büyüyemiyor: yerine en yakınının yanında tek bir ağaç.
        const QList<int> tumu = agaclar();
        QList<int> adimlar;
        for (int c = 0; c < int(adaylar_.size()); ++c) {
            if (a(c).u > on
                && std::none_of(tumu.cbegin(), tumu.cend(),
                                [&](int m) { return d2(a(m), a(c)) < EN_AZ_ARALIK * EN_AZ_ARALIK; })
                && yakininda(tumu, c, KURU_BAG))
                adimlar.append(c);
        }
        const qsizetype s = ilkMax(adimlar, [&](int c) { return a(c).u - a(c).gurultu; });
        if (s < 0)
            break;
        const int adim = adimlar[s];
        const int enYakin = tumu[ilkMin(tumu, [&](int m) { return d2(a(m), a(adim)); })];
        enYakininKorusuna(enYakin, adim);
    }
}

// Kotlin: layOut, yer olan ama hâlâ çıplak bir plaka (çoğu kez öndeki dar biri): yanındaki korudan tek bir ağaç;
// korunun erimi dışındaysa bir çift.
void Yerlesim::bosPlakalar()
{
    const float enCokOda = static_cast<float>(ada_.enCokOda);
    for (int plaka : ada_.plakalar) {
        if (toplam() >= YerPlanlayici::EN_COK_YER)
            break;
        const QList<int> tumu = agaclar();
        if (std::any_of(tumu.cbegin(), tumu.cend(), [&](int m) { return a(m).plaka == plaka; }))
            continue;
        int enIyi = -1;
        qsizetype enIyiKoru = -1;
        float enIyiPuan = std::numeric_limits<float>::max();
        for (int c = 0; c < int(adaylar_.size()); ++c) {
            if (a(c).plaka != plaka)
                continue;
            for (qsizetype g = 0; g < korular_.size(); ++g) {
                if (!yakininda(korular_[g].uyeler, c, KORU_BAG) || !serbest(c, g))
                    continue;
                const float puan = a(c).gurultu - static_cast<float>(a(c).oda) / enCokOda;
                if (puan < enIyiPuan) {
                    enIyiPuan = puan;
                    enIyi = c;
                    enIyiKoru = g;
                }
            }
        }
        if (enIyiKoru >= 0) {
            korular_[enIyiKoru].uyeler.append(enIyi);
            continue;
        }
        // Bir korunun eriminin dışında: biri plakada, biri onunla koru arasında iki ağaç.
        if (toplam() + 2 > YerPlanlayici::EN_COK_YER)
            continue;
        std::optional<std::pair<int, int>> cift;
        for (int c = 0; c < int(adaylar_.size()); ++c) {
            if (a(c).plaka != plaka)
                continue;
            for (int b = 0; b < int(adaylar_.size()); ++b) {
                if (d2(a(b), a(c)) > KURU_BAG * KURU_BAG)
                    continue;
                for (qsizetype g = 0; g < korular_.size(); ++g) {
                    if (!yakininda(korular_[g].uyeler, b, KORU_BAG) || !serbest(b, g) || !serbest(c, g))
                        continue;
                    if (d2(a(b), a(c)) < korular_[g].aralik * korular_[g].aralik)
                        continue;
                    const float puan = a(c).gurultu + a(b).gurultu - static_cast<float>(a(c).oda) / enCokOda;
                    if (puan < enIyiPuan) {
                        enIyiPuan = puan;
                        cift = std::pair{c, b};
                        enIyiKoru = g;
                    }
                }
            }
        }
        if (cift) {
            korular_[enIyiKoru].uyeler.append(cift->second);
            korular_[enIyiKoru].uyeler.append(cift->first);
        }
    }
}

// Kotlin: layOut, bir koru ötekilerin erimi dışında başlayabildiyse aralarına onları bağlayan ağaçlar: her biri bir
// yanın ağaçlarının yanında ve öbürününkine daha yakın, en yakın durduğu ağacın korusuna katılır.
void Yerlesim::baglantilar()
{
    while (toplam() < YerPlanlayici::EN_COK_YER) {
        const QList<int> tumu = agaclar();
        const QList<bool> bagli = baglilar(adaylar_, tumu, tumu.first());
        if (hepsi(bagli))
            break;
        const auto erim = [&](const Aday& c, bool bagliYan) {
            float m = 0.0f;
            bool ilk = true;
            for (qsizetype i = 0; i < tumu.size(); ++i) {
                if (bagli[i] != bagliYan)
                    continue;
                const float d = kok(d2(a(tumu[i]), c));
                m = ilk ? d : minF(m, d);
                ilk = false;
            }
            return m;
        };
        float bosluk = 0.0f;
        bool ilk = true;
        for (qsizetype i = 0; i < tumu.size(); ++i) {
            if (!bagli[i])
                continue;
            const float d = erim(a(tumu[i]), false);
            bosluk = ilk ? d : minF(bosluk, d);
            ilk = false;
        }
        int enIyi = -1;
        float enIyiPuan = bosluk - EN_AZ_ILERLEME;
        for (int c = 0; c < int(adaylar_.size()); ++c) {
            if (std::any_of(tumu.cbegin(), tumu.cend(),
                            [&](int m) { return d2(a(m), a(c)) < EN_AZ_ARALIK * EN_AZ_ARALIK; }))
                continue;
            const float bagliya = erim(a(c), true);
            const float kalana = erim(a(c), false);
            float puan;
            if (bagliya <= KURU_BAG)
                puan = kalana;
            else if (kalana <= KURU_BAG)
                puan = bagliya;
            else
                continue;
            if (puan < enIyiPuan) {
                enIyiPuan = puan;
                enIyi = c;
            }
        }
        if (enIyi < 0)
            break;
        const int enYakin = tumu[ilkMin(tumu, [&](int m) { return d2(a(m), a(enIyi)); })];
        enYakininKorusuna(enYakin, enIyi);
    }
}

QList<Koru> Yerlesim::kur(const QList<int>& kotalar, const QList<AgacAilesi>& aileler, const QList<float>& araliklar,
                          float kusak, float egilim)
{
    korular_.clear();
    for (int k = 0; k < int(kotalar.size()); ++k) {
        const QList<int> secilenler = secenekler(k, kusak, egilim);
        // Birbirinden uzak birkaç başlangıç dene; boyuna ulaşan ilk koruyu, yoksa en büyüğünü tut.
        std::optional<Koru> enIyi;
        QList<int> denenen;
        for (int bas : secilenler) {
            if (denenen.size() == BASLANGIC_DENEMESI)
                break;
            if (std::any_of(denenen.cbegin(), denenen.cend(),
                            [&](int t) { return d2(a(t), a(bas)) < EN_AZ_ARALIK * EN_AZ_ARALIK; }))
                continue;
            denenen.append(bas);
            korular_.append(Koru{aileler[k], araliklar[k], kotalar[k], bas, {bas}});
            const qsizetype g = korular_.size() - 1;
            while (korular_[g].uyeler.size() < korular_[g].kota && buyut(g)) {
            }
            Koru deneme = korular_.takeLast();
            const bool tamam = deneme.uyeler.size() >= deneme.kota;
            if (!enIyi || deneme.uyeler.size() > enIyi->uyeler.size())
                enIyi = std::move(deneme);
            if (tamam)
                break;
        }
        if (!enIyi)
            break;
        korular_.append(*enIyi);
    }
    if (korular_.isEmpty())
        return korular_;
    coleUzat();
    bosPlakalar();
    baglantilar();
    // Hedefin altında (sıkışık yüzey): korular dolsun.
    bool buyudu = true;
    while (toplam() < ada_.hedef && buyudu) {
        buyudu = false;
        for (qsizetype g = 0; g < korular_.size(); ++g) {
            if (toplam() >= ada_.hedef)
                break;
            if (buyut(g))
                buyudu = true;
        }
    }
    return korular_;
}

QList<int> tumUyeler(const QList<Koru>& korular)
{
    QList<int> l;
    for (const Koru& g : korular)
        l.append(g.uyeler);
    return l;
}

// Kotlin: score. Büyük iyi: her amaç tutmuş (hedef, korular, iki uç, hepsi bağlı), zemin ve plakalar örtülü.
float puanla(const Adaylar& adaylar, const QList<Koru>& korular, const AdaBilgisi& ada)
{
    if (korular.isEmpty())
        return -1e6f;
    const QList<int> tumu = tumUyeler(korular);
    const auto uOf = [&](int m) { return adaylar[std::size_t(m)].u; };
    float puan = 0.0f;
    if (korular.size() < 2)
        puan -= 100.0f;
    puan -= 10.0f * static_cast<float>(std::max(0, ada.hedef - int(tumu.size())));
    puan -= 5.0f * static_cast<float>(std::count_if(korular.cbegin(), korular.cend(),
                                                     [](const Koru& g) { return g.uyeler.size() < 2; }));
    puan -= 10.0f * enAz(ada.uMax - KIYI_ERIMI - enBuyugu(tumu, uOf), 0.0f);
    puan -= 3.0f * (enKucugu(tumu, uOf) - ada.uMin);
    const QList<bool> bagli = baglilar(adaylar, tumu, tumu.first());
    puan -= 50.0f * static_cast<float>(std::count(bagli.cbegin(), bagli.cend(), false));
    int ortulu = 0;
    for (const Aday& c : adaylar) {
        if (std::any_of(tumu.cbegin(), tumu.cend(), [&](int m) {
                return d2(adaylar[std::size_t(m)], c) <= ORTU_YARICAPI * ORTU_YARICAPI;
            }))
            ++ortulu;
    }
    puan += ORTU_AGIRLIGI * static_cast<float>(ortulu) / static_cast<float>(adaylar.size());
    if (!ada.plakalar.isEmpty()) {
        int dolu = 0;
        for (int p : ada.plakalar) {
            if (std::any_of(tumu.cbegin(), tumu.cend(), [&](int m) { return adaylar[std::size_t(m)].plaka == p; }))
                ++dolu;
        }
        puan += PLAKA_AGIRLIGI * static_cast<float>(dolu) / static_cast<float>(ada.plakalar.size());
    }
    return puan;
}

// Kotlin: largestPatch. Aralarında en çok YAMA_BAGI adımlarla bağlı en büyük aday kümesi, aday sırasıyla.
Adaylar enBuyukYama(const Adaylar& adaylar)
{
    const qsizetype n = qsizetype(adaylar.size());
    std::vector<qsizetype> yama(std::size_t(n), -1);
    qsizetype enIyiYama = -1;
    int enIyiBoy = 0;
    for (qsizetype s = 0; s < n; ++s) {
        if (yama[std::size_t(s)] >= 0)
            continue;
        yama[std::size_t(s)] = s;
        int boy = 1;
        QList<qsizetype> yigin{s};
        while (!yigin.isEmpty()) {
            const qsizetype i = yigin.takeLast();
            for (qsizetype j = 0; j < n; ++j) {
                if (yama[std::size_t(j)] < 0
                    && d2(adaylar[std::size_t(i)], adaylar[std::size_t(j)]) <= YAMA_BAGI * YAMA_BAGI) {
                    yama[std::size_t(j)] = s;
                    ++boy;
                    yigin.append(j);
                }
            }
        }
        if (boy > enIyiBoy) {
            enIyiBoy = boy;
            enIyiYama = s;
        }
    }
    Adaylar sonuc;
    for (qsizetype i = 0; i < n; ++i) {
        if (yama[std::size_t(i)] == enIyiYama)
            sonuc.push_back(adaylar[std::size_t(i)]);
    }
    return sonuc;
}

// Kotlin: dryOrder. Çöl yanının kıyısına en yakın yerden içeri: kıyıdan uzaklığa göre, ama sıradaki yer, varken,
// hep mevcut çölün yanından (KURU_BAG içinde) alınır; kurumuş ağaçların çevresindeki kum tek parça büyür.
QList<int> kuruSirasi(const QList<Yer>& yerler, const QList<float>& u)
{
    QList<int> sira;
    QList<bool> alinan(yerler.size(), false);
    const auto yakin = [](const Yer& a, const Yer& b) {
        return (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z) <= KURU_BAG * KURU_BAG;
    };
    for (qsizetype t = 0; t < yerler.size(); ++t) {
        int enIyi = -1;
        for (int gecis = 0; gecis <= 1; ++gecis) {
            for (int i = 0; i < int(yerler.size()); ++i) {
                if (alinan[i])
                    continue;
                if (gecis == 0 && !sira.isEmpty()
                    && std::none_of(sira.cbegin(), sira.cend(), [&](int s) { return yakin(yerler[s], yerler[i]); }))
                    continue;
                if (enIyi < 0 || u[i] > u[enIyi])
                    enIyi = i;
            }
            if (enIyi >= 0)
                break;
        }
        alinan[enIyi] = true;
        sira.append(enIyi);
    }
    return sira;
}

// Kotlin: pickFamilies. Ağırlıkla çekilmiş sayi farklı aile.
QList<AgacAilesi> aileSec(SplitMix& rastgele, int sayi)
{
    QList<AgacAilesi> kalan(AILELER.cbegin(), AILELER.cend());
    QList<AgacAilesi> sonuc;
    for (int i = 0; i < sayi; ++i) {
        int toplam = 0;
        for (AgacAilesi f : kalan)
            toplam += aileAgirligi(f);
        int zar = rastgele.nextInt(toplam);
        qsizetype secilen = -1;
        for (qsizetype j = 0; j < kalan.size(); ++j) {
            zar -= aileAgirligi(kalan[j]);
            if (zar < 0) {
                secilen = j;
                break;
            }
        }
        sonuc.append(kalan.takeAt(secilen));
    }
    return sonuc;
}

// Kotlin: joined. a ile b'nin paylaştığı, bir noktasında iki yanı da acik olan bir kenar var mı.
template <class F>
bool birlesik(const Levha& a, const Levha& b, F acik)
{
    const float x0 = maxF(a.minX(), b.minX());
    const float x1 = minF(a.maxX(), b.maxX());
    const float z0 = maxF(a.minZ(), b.minZ());
    const float z1 = minF(a.maxZ(), b.maxZ());
    const bool zBoyunca = x0 == x1 && z1 > z0;
    const bool xBoyunca = z0 == z1 && x1 > x0;
    if (!zBoyunca && !xBoyunca)
        return false;
    float t = (zBoyunca ? z0 : x0) + BIRLESIM_ADIMI / 2.0f;
    const float son = zBoyunca ? z1 : x1;
    while (t < son) {
        const bool ikisi = zBoyunca ? acik(x0 - BIRLESIM_YANI, t) && acik(x0 + BIRLESIM_YANI, t)
                                    : acik(t, z0 - BIRLESIM_YANI) && acik(t, z0 + BIRLESIM_YANI);
        if (ikisi)
            return true;
        t += BIRLESIM_ADIMI;
    }
    return false;
}

} // namespace

QStringList aileModelleri(AgacAilesi aile)
{
    switch (aile) {
    case AgacAilesi::Cam: return cesitler(5, u"ABCDEF") + cesitler(4, u"ABC");
    case AgacAilesi::Yuvarlak: return cesitler(1, u"ABC") + cesitler(7, u"ABC");
    case AgacAilesi::Kubik: return cesitler(2, u"ABCDE") + cesitler(6, u"ABC");
    case AgacAilesi::Semsiye: return cesitler(3, u"ABC");
    }
    return {};
}

int YerPlanlayici::plakaNo(const DogaArazisi& arazi, float x, float z, const QList<int>& plakalar)
{
    qsizetype enIyi = -1;
    for (qsizetype i = 0; i < arazi.levhalar.size(); ++i) {
        const Levha& s = arazi.levhalar[i];
        if (s.ortuyor(x, z) && (enIyi < 0 || s.tepe() > arazi.levhalar[enIyi].tepe()))
            enIyi = i;
    }
    return enIyi < 0 ? -1 : plakalar[enIyi];
}

QList<int> YerPlanlayici::plakalar(const DogaArazisi& arazi)
{
    const QList<Levha>& levhalar = arazi.levhalar;
    QList<int> ust(levhalar.size());
    for (qsizetype i = 0; i < ust.size(); ++i)
        ust[i] = int(i);
    const auto bul = [&](int i) {
        int r = i;
        while (ust[r] != r)
            r = ust[r];
        return r;
    };
    for (qsizetype i = 0; i < levhalar.size(); ++i) {
        for (qsizetype j = i + 1; j < levhalar.size(); ++j) {
            const Levha& a = levhalar[i];
            const Levha& b = levhalar[j];
            const float tepe = a.tepe();
            const auto acik = [&](float x, float z) {
                return std::none_of(levhalar.cbegin(), levhalar.cend(),
                                    [&](const Levha& s) { return s.tepe() > tepe && s.ortuyor(x, z); });
            };
            if (a.tepe() != b.tepe() || !birlesik(a, b, acik))
                continue;
            const int ra = bul(int(i));
            const int rb = bul(int(j));
            if (ra != rb)
                ust[std::max(ra, rb)] = std::min(ra, rb);
        }
    }
    QList<int> sonuc(levhalar.size());
    for (qsizetype i = 0; i < sonuc.size(); ++i)
        sonuc[i] = bul(int(i));
    return sonuc;
}

AdaPlani yerleriPlanla(qint64 tohum, int ada, const DogaArazisi& arazi, const AdaYuzeyi& yuzey)
{
    SplitMix rastgele(carp(tohum, 0x5851F42D4C957F2DLL) ^ carp(qint64(ada), -0x3d4d51c2d82b14b1LL)
                      ^ 0x73706F7473LL);
    const int cekilen = rastgele.nextInt(4);

    Adaylar adaylar;
    const QList<int> plakaOf = YerPlanlayici::plakalar(arazi);
    float gx = arazi.minX;
    while (gx < arazi.maxX) {
        float gz = arazi.minZ;
        while (gz < arazi.maxZ) {
            const float x = gx + rastgele.nextFloat() * HUCRE;
            const float z = gz + rastgele.nextFloat() * HUCRE;
            if (yuzey.dikilebilir(x, z, YerPlanlayici::ACIKLIK))
                adaylar.push_back(Aday{x, z, YerPlanlayici::plakaNo(arazi, x, z, plakaOf)});
            gz += HUCRE;
        }
        gx += HUCRE;
    }
    if (adaylar.empty())
        return AdaPlani{YONLER[std::size_t(cekilen)], {}, {}, {}};
    const Adaylar tumu = adaylar;
    // Yalnız parçaları birbirine YAMA_BAGI içinde duran en büyük zemin: daha uzaktaki bir cep (yalnız bir yayla, dar
    // bir dil) çimen kalır; yerlerin hepsi bağlanabilir.
    adaylar = enBuyukYama(adaylar);
    // Çekilen yan; kıyısı dışarıda kalan zemindeyse (bir cep) dikilen kesimin kıyısına ulaştığı sıradaki yan:
    // çöl kıyıdan başlayabilsin.
    const auto eksik = [&](Yon s) {
        const float dx = yonDx(s);
        const float dz = yonDz(s);
        float m1 = tumu.front().x * dx + tumu.front().z * dz;
        for (std::size_t i = 1; i < tumu.size(); ++i)
            m1 = maxF(m1, tumu[i].x * dx + tumu[i].z * dz);
        float m2 = adaylar.front().x * dx + adaylar.front().z * dz;
        for (std::size_t i = 1; i < adaylar.size(); ++i)
            m2 = maxF(m2, adaylar[i].x * dx + adaylar[i].z * dz);
        return m1 - m2;
    };
    Yon yan = YONLER[std::size_t(cekilen)];
    for (int i = 0; i < 4; ++i) {
        const Yon s = YONLER[std::size_t((cekilen + i) % 4)];
        if (eksik(s) <= KIYI_ERIMI) {
            yan = s;
            break;
        }
    }
    const float yanDx = yonDx(yan);
    const float yanDz = yonDz(yan);
    const auto coleDogru = [&](float x, float z) { return x * yanDx + z * yanDz; };
    for (Aday& c : adaylar) {
        c.u = coleDogru(c.x, c.z);
        c.v = c.x * -yanDz + c.z * yanDx;
    }
    for (Aday& c : adaylar) {
        int sayi = 0;
        for (const Aday& o : adaylar) {
            if (d2(o, c) <= ODA_YARICAPI * ODA_YARICAPI)
                ++sayi;
        }
        c.oda = sayi;
    }

    const float alan = static_cast<float>(adaylar.size()) * HUCRE * HUCRE;
    const int hedef = std::clamp(roundF(alan / ALAN_BASINA_YER) + rastgele.nextInt(-1, 2), YerPlanlayici::EN_AZ_YER,
                                 YerPlanlayici::EN_COK_YER);
    int koruSayisi;
    if (hedef <= 11)
        koruSayisi = rastgele.nextInt(3) == 0 ? 3 : 2;
    else if (hedef <= 14)
        koruSayisi = rastgele.nextInt(4) == 0 ? 4 : 3;
    else
        koruSayisi = rastgele.nextInt(2) == 0 ? 4 : 3;
    // Korular birkaç ağaç dışında hepsini alır; kalanlar önce hâlâ çıplak plakalara, sonra herhangi bir yere.
    const int planlanan = hedef - PLAKA_PAYI;
    QList<int> kotalar(koruSayisi, planlanan / koruSayisi);
    for (int i = 0; i < planlanan % koruSayisi; ++i)
        kotalar[rastgele.nextInt(koruSayisi)]++;
    // Eşit olmayan korular: bir iki ağacı bir korudan ötekine taşı, her biri en az 3 kalsın.
    for (int i = 0; i < 2; ++i) {
        const int kimden = rastgele.nextInt(koruSayisi);
        const int kime = rastgele.nextInt(koruSayisi);
        if (kimden != kime && kotalar[kimden] > 3) {
            kotalar[kimden]--;
            kotalar[kime]++;
        }
    }
    const QList<AgacAilesi> aileler = aileSec(rastgele, koruSayisi);
    QList<float> araliklar;
    for (int i = 0; i < koruSayisi; ++i)
        araliklar.append(aileAraligi(aileler[i]) + rastgele.nextFloat() * 0.3f);
    // Kotlin: candidates.groupingBy { it.plate }.eachCount().filter { it.value >= PLATE_MIN }.keys.sorted()
    std::map<int, int> plakaSayilari;
    for (const Aday& c : adaylar)
        plakaSayilari[c.plaka]++;
    AdaBilgisi bilgi;
    for (const auto& [plaka, sayi] : plakaSayilari) {
        if (sayi >= PLAKA_EN_AZ)
            bilgi.plakalar.append(plaka);
    }
    bilgi.uMin = adaylar.front().u;
    bilgi.uMax = adaylar.front().u;
    bilgi.enCokOda = adaylar.front().oda;
    for (std::size_t i = 1; i < adaylar.size(); ++i) {
        bilgi.uMin = minF(bilgi.uMin, adaylar[i].u);
        bilgi.uMax = maxF(bilgi.uMax, adaylar[i].u);
        bilgi.enCokOda = std::max(bilgi.enCokOda, adaylar[i].oda);
    }
    bilgi.hedef = hedef;

    QList<Koru> enIyi;
    float enIyiPuan = -std::numeric_limits<float>::infinity();
    for (int tur = 0; tur < EN_COK_TUR; ++tur) {
        for (std::size_t k = 0; k < YESIL_KUSAKLAR.size(); ++k) {
            for (Aday& c : adaylar)
                c.gurultu = rastgele.nextFloat() * SARSINTI;
            Yerlesim yerlesim(adaylar, bilgi);
            QList<Koru> korular = yerlesim.kur(kotalar, aileler, araliklar, YESIL_KUSAKLAR[k], EGILIMLER[k]);
            const float puan = puanla(adaylar, korular, bilgi);
            if (puan > enIyiPuan) {
                enIyiPuan = puan;
                enIyi = std::move(korular);
            }
        }
        // Yeni gürültüyle başka turlar yalnız hiçbir yerleşim bütün ağaçlarını bağlamadıkça.
        const QList<int> tumAgaclar = tumUyeler(enIyi);
        if (tur + 1 >= EN_AZ_TUR && !tumAgaclar.isEmpty() && hepsi(baglilar(adaylar, tumAgaclar, tumAgaclar.first())))
            break;
    }

    // Korular yeşil uçtan numaralanır: ona en yakın ağaçlarına göre.
    QList<std::pair<float, qsizetype>> sirali;
    for (qsizetype g = 0; g < enIyi.size(); ++g)
        sirali.append({enKucugu(enIyi[g].uyeler, [&](int m) { return adaylar[std::size_t(m)].u; }), g});
    std::stable_sort(sirali.begin(), sirali.end(),
                     [](const auto& x, const auto& y) { return compareF(x.first, y.first) < 0; });
    AdaPlani plan;
    plan.colYonu = yan;
    for (qsizetype k = 0; k < sirali.size(); ++k) {
        const Koru& g = enIyi[sirali[k].second];
        for (int m : g.uyeler) {
            const Aday& c = adaylar[std::size_t(m)];
            const std::optional<float> y = yuzey.yukseklik(c.x, c.z);
            if (!y)
                qFatal("YerPlanlayici: dikilebilir aday yüzeyde değil");
            plan.yerler.append(Yer{int(plan.yerler.size()), c.x, *y, c.z, int(k), g.aile});
        }
    }
    QList<float> u;
    for (const Yer& y : plan.yerler)
        u.append(coleDogru(y.x, y.z));
    for (int i = 0; i < int(plan.yerler.size()); ++i)
        plan.yesilSira.append(i);
    kararliSirala(plan.yesilSira, [&](int i) { return std::tuple{plan.yerler[i].koru, u[i], i}; });
    plan.kuruSira = kuruSirasi(plan.yerler, u);
    return plan;
}

YerDolumu::YerDolumu(AdaPlani plan) : plan_(std::move(plan)), alinan_(plan_.yerler.size(), false) {}

bool YerDolumu::dolu() const
{
    return sayi_ == alinan_.size();
}

std::optional<Yer> YerDolumu::yesilBak() const
{
    for (int id : plan_.yesilSira) {
        if (!alinan_[id])
            return plan_.yerler[id];
    }
    return std::nullopt;
}

std::optional<Yer> YerDolumu::al(bool tamam)
{
    for (int id : tamam ? plan_.yesilSira : plan_.kuruSira) {
        if (!alinan_[id]) {
            alinan_[id] = true;
            ++sayi_;
            return plan_.yerler[id];
        }
    }
    return std::nullopt;
}

} // namespace kelam::orman
