#include "cekirdek/orman/AdaGiydirme.h"

#include "cekirdek/orman/DogaOrmani.h"
#include "cekirdek/orman/Fdlibm.h"
#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/SplitMix.h"

#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace kelam::orman {

namespace {

using AdaGiydirme::Parca;
using AdaGiydirme::Tur;

// ---- Her şeyden ne kadar.
// Kotlin: AREA_PER_CLUMP, MAX_CLUMPS. Çalı öbeği başına dikilebilir zemin (birim²) ve bir adadaki en çok öbek.
constexpr float OBEK_BASINA_ALAN = 11.0f;
constexpr int EN_COK_OBEK = AdaGiydirme::EN_COK_OBEK;
// Kotlin: AREA_PER_BOULDERS, MAX_BOULDER_GROUPS. Kaya grubu başına dikilebilir zemin; bir ile üç grup.
constexpr float KAYA_BASINA_ALAN = 32.0f;
constexpr int EN_COK_KAYA_GRUBU = 3;
// Kotlin: GRASS_CELL, GRASS_CHANCE. Dağınık ot: bu boyda hücre başına bir deneme, bu olasılıkla, 1..3 tutam.
constexpr float OT_HUCRESI = 1.5f;
constexpr float OT_OLASILIGI = 0.75f;
// Kotlin: SPIRE_LEDGES_PER_ROW, MAX_WALL_ROWS. Bu kadar duvar dibi çıkıntısına (0.8 aralıklı) bir sivri sırası...
constexpr int SIRA_BASINA_CIKINTI = 4;
constexpr int EN_COK_DUVAR_SIRASI = 10;
// Kotlin: MAX_DROP_ROWS. ...ve düşüş kenarlarında en çok bu kadar.
constexpr int EN_COK_DUSUS_SIRASI = 2;
// Kotlin: LAWN_REACH. Her ağaç yerinden, öbekten ve gruptan bundan uzak açık çimen bir tane daha alır...
constexpr float CIMEN_ERIMI = 2.8f;
// Kotlin: MAX_LAWN_FILLS. ...en çok bu kadar kez.
constexpr int EN_COK_CIMEN_DOLGUSU = 5;
// Kotlin: SPIRE_ROW_GAP. Sivri sıraları bu kadar ayrı durur.
constexpr float SIVRI_SIRA_ARALIGI = 2.1f;

// ---- Uzak durma.
// Kotlin: SPOT_CLEAR. Hiçbir çalı ya da kaya bir ağaç yerine bundan yakın durmaz (ortadan gövdeye)...
constexpr float YER_ACIKLIGI = 0.8f;
// Kotlin: TRUNK_CLEAR. ...izi de gövdeye bundan yakın.
constexpr float GOVDE_ACIKLIGI = 0.45f;
// Kotlin: GROUP_GAP. Çalı öbekleri ve kaya grupları bu kadar ayrı durur.
constexpr float GRUP_ARALIGI = 2.4f;
// Kotlin: EPS
constexpr float EPS = 1e-3f;

// Kotlin: GRASS_SCALE, GRASS_SCALE_SPREAD. Tutamlar bu ölçekte ve GRASS_SCALE_SPREAD fazlasına dek: ağaçların diz boyu.
constexpr float OT_OLCEGI = 0.5f;
constexpr float OT_OLCEK_YAYILIMI = 0.3f;

// Kotlin: TUFT_TRIES
constexpr int TUTAM_DENEMESI = 24;

// Kotlin: PI.toFloat()
constexpr float PI_F = static_cast<float>(3.141592653589793);

// Kotlin: GRASS
const std::array<QString, 8>& otlar()
{
    static const std::array<QString, 8> o{QStringLiteral("Grass_1_A"), QStringLiteral("Grass_1_B"),
                                          QStringLiteral("Grass_1_C"), QStringLiteral("Grass_1_D"),
                                          QStringLiteral("Grass_2_A"), QStringLiteral("Grass_2_B"),
                                          QStringLiteral("Grass_2_C"), QStringLiteral("Grass_2_D")};
    return o;
}

// Kotlin: RADIUS, radius. Kullanılan modellerin ölçek 1'deki iz yarıçapı, paketten ölçülmüş (sınırlarının biraz içi).
float yaricap(const QString& model)
{
    static const QHash<QString, float> r{
        {QStringLiteral("Bush_1_A"), 0.13f}, {QStringLiteral("Bush_1_B"), 0.36f}, {QStringLiteral("Bush_1_C"), 0.6f},
        {QStringLiteral("Bush_1_D"), 0.78f}, {QStringLiteral("Rock_4_A"), 0.19f}, {QStringLiteral("Rock_4_B"), 0.25f},
        {QStringLiteral("Rock_4_C"), 0.51f}, {QStringLiteral("Rock_4_D"), 0.68f}, {QStringLiteral("Rock_4_E"), 1.2f},
        {QStringLiteral("Rock_4_F"), 1.0f},  {QStringLiteral("Rock_4_G"), 1.05f}, {QStringLiteral("Rock_4_H"), 1.1f},
        {QStringLiteral("Rock_3_A"), 0.45f}, {QStringLiteral("Rock_3_B"), 0.42f}, {QStringLiteral("Rock_3_C"), 0.42f},
        {QStringLiteral("Rock_3_D"), 0.43f}, {QStringLiteral("Rock_3_G"), 0.9f},  {QStringLiteral("Rock_3_H"), 0.95f},
        {QStringLiteral("Rock_3_I"), 0.9f},  {QStringLiteral("Rock_3_J"), 0.95f}, {QStringLiteral("Rock_3_K"), 1.3f},
        {QStringLiteral("Rock_3_L"), 1.3f},  {QStringLiteral("Rock_5_C"), 0.46f}, {QStringLiteral("Rock_5_D"), 0.62f},
    };
    return r.value(model, 0.3f);
}

// Kotlin: dosyanın özel sin, cos: StrictMath üstünden (Float → Double → Float).
float sinF(float a)
{
    return static_cast<float>(fdlibm::sin(static_cast<double>(a)));
}

float cosF(float a)
{
    return static_cast<float>(fdlibm::cos(static_cast<double>(a)));
}

// Kotlin: kotlin.math.abs(Float)
float mutlak(float f)
{
    return std::fabs(f);
}

// Kotlin: d2
float d2(float ax, float az, float bx, float bz)
{
    return (ax - bx) * (ax - bx) + (az - bz) * (az - bz);
}

struct Nokta {
    float x;
    float z;
};

// Kotlin: taken öğesi (x, z, yarıçap)
struct Iz {
    float x;
    float z;
    float r;
};

// Kotlin: groups öğesi (x, z, y)
struct Grup {
    float x;
    float z;
    float y;
};

// Kotlin: IslandDressing.Layout
class Yerlesim {
public:
    explicit Yerlesim(const DogaAdasi& ada)
        : ada_(ada)
        , arazi_(ada.arazi())
        , yuzey_(ada.yuzey())
        , yerler_(ada.plan().yerler)
        , palet_(palet(ada.biyom()))
        , rastgele_(carp(ada.tohum(), -0x61c8864680b583ebLL) ^ carp(qint64(ada.no()), 0x5851F42D4C957F2DLL)
                    ^ 0x6472657373LL)
    {
        // Kotlin: open. Titreşimli ızgarada dikilebilir noktalar: öbek ve grup adayları.
        float x = arazi_.minX;
        while (x < arazi_.maxX) {
            float z = arazi_.minZ;
            while (z < arazi_.maxZ) {
                const float px = x + rastgele_.nextFloat() * 0.5f;
                const float pz = z + rastgele_.nextFloat() * 0.5f;
                if (yuzey_.dikilebilir(px, pz))
                    acik_.append(Nokta{px, pz});
                z += 0.5f;
            }
            x += 0.5f;
        }
        alan_ = static_cast<float>(acik_.size()) * 0.25f;
    }

    // Kotlin: run
    QList<Parca> calistir()
    {
        sivriler();
        calilar();
        kayalar();
        cimenler();
        ot();
        return parcalar_;
    }

private:
    // Kotlin: turn, grassScale, phase, pick, grassColour
    float don() { return rastgele_.nextFloat() * 2.0f * PI_F; }
    float otOlcegi() { return OT_OLCEGI + rastgele_.nextFloat() * OT_OLCEK_YAYILIMI; }
    float faz() { return rastgele_.nextFloat() * 6.0f; }
    QString sec(QStringView modeller, QStringView onek)
    {
        return onek.toString() + modeller[rastgele_.nextInt(int(modeller.size()))];
    }
    int otRengi(float x, float z) const { return ada_.zeminRengi(x, z); }

    // Kotlin: topAt. (x, z)'yi iceri kadar daraltılmış (eksiyse genişletilmiş) olarak örten en yüksek levhanın tepesi.
    std::optional<float> tepeAt(float x, float z, float iceri) const
    {
        std::optional<float> enIyi;
        for (const Levha& s : arazi_.levhalar) {
            if (s.ortuyor(x, z, iceri) && (!enIyi || s.tepe() > *enIyi))
                enIyi = s.tepe();
        }
        return enIyi;
    }

    // Kotlin: clearOfSpots. Ağaç yerlerinden uzak: ortası SPOT_CLEAR, izi TRUNK_CLEAR.
    bool yerlerdenUzak(float x, float z, float r) const
    {
        const float gerek = maxF(YER_ACIKLIGI, GOVDE_ACIKLIGI + r);
        return std::none_of(yerler_.cbegin(), yerler_.cend(),
                            [&](const Yer& y) { return d2(y.x, y.z, x, z) < gerek * gerek; });
    }

    // Kotlin: clearOfProps (slack = 1). Şimdiye dek konan çalı ve kayalarla çakışmıyor.
    bool parcalardanUzak(float x, float z, float r) const
    {
        return std::none_of(izler_.cbegin(), izler_.cend(), [&](const Iz& t) {
            const float gerek = (t.r + r) * 1.0f;
            return d2(t.x, t.z, x, z) < gerek * gerek;
        });
    }

    // Kotlin: fits. r yarıçaplı iz (x, z)'de bütünüyle y yüksekliğindeki zeminde mi: ortası orada yüzeyde, kenarı
    // tepesinin içinde ve daha yüksek bir duvara girmeden; yaslanan ise duvar yanı hariç.
    bool sigar(float x, float z, float y, float r, bool yaslanan) const
    {
        const std::optional<float> h = yuzey_.yukseklik(x, z);
        if (!h)
            return false;
        if (mutlak(*h - y) > EPS)
            return false;
        for (int k = 0; k < 8; ++k) {
            const float a = static_cast<float>(k) * PI_F / 4.0f;
            const float px = x + r * cosF(a);
            const float pz = z + r * sinF(a);
            const std::optional<float> tepe = tepeAt(px, pz, 0.3f);
            if (!tepe)
                return false;
            if (*tepe < y - EPS)
                return false;
            if (*tepe > y + EPS && !yaslanan)
                return false;
            // Duvar yanı dışında, dudağına da daha yüksek bir şey girmemeli.
            if (!yaslanan && tepeAt(px, pz, -0.3f).value_or(y) > y + EPS)
                return false;
        }
        return true;
    }

    // Kotlin: add
    void ekle(Tur tur, const QString& model, int renk, float x, float y, float z, float olcek, int obek = -1)
    {
        const float r = yaricap(model) * olcek;
        const float yaw = don();
        const float f = (tur == Tur::Ot || tur == Tur::Cali) ? faz() : 0.0f;
        parcalar_.append(Parca{tur, model, renk, x, y, z, yaw, olcek, r, f, obek});
        if (tur != Tur::Ot)
            izler_.append(Iz{x, z, r});
    }

    // Kotlin: spires. Duvar diplerinde (yaslanan) ve daha seyrek düşüş kenarlarında ikişer dörder sivri: paketin
    // Rock_4 sivrilerinden bir küme ve duvar boyunca yanında bir üç tek. Çıkıntılar rastgele sırada, önce duvar
    // dipleri.
    void sivriler()
    {
        const QList<Cikinti> cikintilar = yuzey_.cikintilar();
        const int duvarlar = int(std::count_if(cikintilar.cbegin(), cikintilar.cend(),
                                               [](const Cikinti& c) { return c.tur == CikintiTuru::DuvarDibi; }));
        const int duvarSiralari = std::clamp(duvarlar / SIRA_BASINA_CIKINTI, 1, EN_COK_DUVAR_SIRASI);
        QList<float> anahtarlar;
        anahtarlar.reserve(cikintilar.size());
        for (const Cikinti& c : cikintilar)
            anahtarlar.append(rastgele_.nextFloat() + (c.tur == CikintiTuru::DuvarDibi ? 0.0f : 1.0f));
        QList<int> sira;
        for (qsizetype i = 0; i < cikintilar.size(); ++i)
            sira.append(int(i));
        kararliSirala(sira, [&](int i) { return std::pair(anahtarlar[i], i); });
        QList<Nokta> siralar;
        int duvarSayisi = 0;
        int dususSayisi = 0;
        for (int i : std::as_const(sira)) {
            const Cikinti& c = cikintilar[i];
            const bool duvar = c.tur == CikintiTuru::DuvarDibi;
            if ((duvar && duvarSayisi >= duvarSiralari) || (!duvar && dususSayisi >= EN_COK_DUSUS_SIRASI))
                continue;
            if (std::any_of(siralar.cbegin(), siralar.cend(), [&](const Nokta& n) {
                    return d2(n.x, n.z, c.x, c.z) < SIVRI_SIRA_ARALIGI * SIVRI_SIRA_ARALIGI;
                }))
                continue;
            if (sivriSirasi(c, duvar) > 0) {
                siralar.append(Nokta{c.x, c.z});
                if (duvar)
                    ++duvarSayisi;
                else
                    ++dususSayisi;
            }
        }
    }

    // Kotlin: spireRow. Çıkıntıda bir sıra: kaç sivri aldı (kümenin kendisine yer yoksa hiç).
    int sivriSirasi(const Cikinti& c, bool duvar)
    {
        // Duvar (ya da kenar) boyunca ve ondan biraz dışarı.
        const float tx = -c.disZ;
        const float tz = c.disX;
        const QString kume = sec(u"EFGH", u"Rock_4_");
        const float kumeOlcegi = duvar ? 0.5f + rastgele_.nextFloat() * 0.2f : 0.3f + rastgele_.nextFloat() * 0.12f;
        const float rKume = yaricap(kume) * kumeOlcegi * 0.8f;
        // Düşüş kenarında sivriler kendi boyları kadar kıyıdan geri durur.
        const float geri = duvar ? -0.05f : -maxF(0.0f, rKume - 0.25f);
        const float cx = c.x + c.disX * geri;
        const float cz = c.z + c.disZ * geri;
        if (!sigar(cx, cz, c.y, rKume, duvar) || !yerlerdenUzak(cx, cz, rKume) || !parcalardanUzak(cx, cz, rKume))
            return 0;
        const qsizetype kendi = izler_.size();
        ekle(Tur::Sivri, kume, palet_.kaya, cx, c.y, cz, kumeOlcegi);
        int konan = 1;
        const int tekler = 1 + rastgele_.nextInt(duvar ? 3 : 2);
        std::array<float, 2> erisim{rKume, rKume};
        int yan = rastgele_.nextInt(2);
        for (int k = 0; k < tekler + 2; ++k) {
            if (konan > tekler)
                break;
            const QString model =
                rastgele_.nextFloat() < 0.6f ? QStringLiteral("Rock_4_B") : QStringLiteral("Rock_4_C");
            float olcek;
            if (model == u"Rock_4_B")
                olcek = (duvar ? 0.7f : 0.45f) + rastgele_.nextFloat() * 0.3f;
            else
                olcek = (duvar ? 0.4f : 0.25f) + rastgele_.nextFloat() * 0.15f;
            const float r = yaricap(model) * olcek * 0.8f;
            const float boyunca = (erisim[std::size_t(yan)] + r * 0.9f) * (yan == 0 ? 1.0f : -1.0f);
            const float disari =
                duvar ? 0.05f + rastgele_.nextFloat() * 0.25f : geri + (rastgele_.nextFloat() - 0.5f) * 0.2f;
            const float x = c.x + tx * boyunca + c.disX * disari;
            const float z = c.z + tz * boyunca + c.disZ * disari;
            const int s = yan;
            yan = 1 - yan;
            if (!sigar(x, z, c.y, r, duvar) || !yerlerdenUzak(x, z, r) || !oncekilerdenUzak(x, z, r, kendi))
                continue;
            ekle(Tur::Sivri, model, palet_.kaya, x, c.y, z, olcek);
            erisim[std::size_t(s)] = mutlak(boyunca) + r;
            ++konan;
        }
        return konan;
    }

    // Kotlin: bushPlaces. Bir çalı öbeğinin olmak isteyeceği yerler (ve payı): koruların kenarları, teras iç köşeleri.
    QList<std::pair<Nokta, float>> caliYerleri()
    {
        QList<std::pair<Nokta, float>> cikti;
        // İç köşeler: birbirine dik iki duvar dibi.
        QList<Cikinti> ayaklar;
        for (const Cikinti& c : yuzey_.cikintilar()) {
            if (c.tur == CikintiTuru::DuvarDibi)
                ayaklar.append(c);
        }
        for (qsizetype i = 0; i < ayaklar.size(); ++i) {
            for (qsizetype j = i + 1; j < ayaklar.size(); ++j) {
                const Cikinti& a = ayaklar[i];
                const Cikinti& b = ayaklar[j];
                if (mutlak(a.disX * b.disX + a.disZ * b.disZ) > 0.1f || mutlak(a.y - b.y) > EPS)
                    continue;
                if (d2(a.x, a.z, b.x, b.z) > 1.3f * 1.3f)
                    continue;
                const float x = (a.x + b.x) / 2.0f + (a.disX + b.disX) * 0.9f;
                const float z = (a.z + b.z) / 2.0f + (a.disZ + b.disZ) * 0.9f;
                cikti.append({Nokta{x, z}, 1.5f});
            }
        }
        // Koru kenarları: her ağaçtan korusunun ortasından uzağa doğru.
        for (const Yer& s : yerler_) {
            // Kotlin: groupBy { grove } — üyeler yerler sırasıyla; ortası Double toplamdan.
            double toplamX = 0.0;
            double toplamZ = 0.0;
            int uyeler = 0;
            for (const Yer& m : yerler_) {
                if (m.koru != s.koru)
                    continue;
                toplamX += static_cast<double>(m.x);
                toplamZ += static_cast<double>(m.z);
                ++uyeler;
            }
            const float cx = static_cast<float>(toplamX) / static_cast<float>(uyeler);
            const float cz = static_cast<float>(toplamZ) / static_cast<float>(uyeler);
            float dx = s.x - cx;
            float dz = s.z - cz;
            const float uzunluk = kok(dx * dx + dz * dz);
            if (uzunluk < 0.3f) {
                const float a = don();
                dx = cosF(a);
                dz = sinF(a);
            } else {
                dx /= uzunluk;
                dz /= uzunluk;
            }
            for (float dondur : {-0.8f, 0.0f, 0.8f}) {
                const float c = cosF(dondur);
                const float sn = sinF(dondur);
                const float d = 1.1f + rastgele_.nextFloat() * 0.5f;
                cikti.append({Nokta{s.x + (dx * c - dz * sn) * d, s.z + (dx * sn + dz * c) * d}, 1.0f});
            }
        }
        // Çimenin herhangi bir yerinde de: çıplak plakalar da biraz alsın.
        for (const Nokta& p : std::as_const(acik_)) {
            if (rastgele_.nextFloat() < 0.15f)
                cikti.append({p, 0.0f});
        }
        return cikti;
    }

    // Kotlin: groupFree. (x, z) ortalı, r izli bir grup için boş zemin: dikilebilir, ağaçlardan ve gruplardan uzak.
    bool grupBos(float x, float z, float r) const
    {
        if (!yuzey_.dikilebilir(x, z, maxF(0.0f, r - 0.4f)))
            return false;
        if (!yerlerdenUzak(x, z, r) || !parcalardanUzak(x, z, r))
            return false;
        return std::none_of(gruplar_.cbegin(), gruplar_.cend(), [&](const Grup& g) {
            return d2(g.x, g.z, x, z) < GRUP_ARALIGI * GRUP_ARALIGI;
        });
    }

    // Kotlin: spread. Bir yerin kendi payı dışında iyiliği: öteki gruplardan uzak, grupsuz bir plakada.
    float yayilim(float x, float z)
    {
        float yakin = 6.0f;
        if (!gruplar_.isEmpty()) {
            yakin = kok(d2(gruplar_[0].x, gruplar_[0].z, x, z));
            for (qsizetype i = 1; i < gruplar_.size(); ++i)
                yakin = minF(yakin, kok(d2(gruplar_[i].x, gruplar_[i].z, x, z)));
        }
        return minF(yakin, 6.0f) * 0.35f + rastgele_.nextFloat() * 1.2f;
    }

    // Kotlin: bushes
    void calilar()
    {
        const int obekler = std::clamp(toIntF(alan_ / OBEK_BASINA_ALAN), 2, EN_COK_OBEK - EN_COK_CIMEN_DOLGUSU);
        const QList<std::pair<Nokta, float>> yerler = caliYerleri();
        for (int c = 0; c < obekler; ++c) {
            std::optional<Nokta> enIyi;
            float enIyiPuan = -std::numeric_limits<float>::infinity();
            for (const auto& [p, pay] : yerler) {
                if (!grupBos(p.x, p.z, 0.55f))
                    continue;
                const float puan = pay + yayilim(p.x, p.z);
                if (puan > enIyiPuan) {
                    enIyiPuan = puan;
                    enIyi = p;
                }
            }
            if (!enIyi)
                break;
            obek(enIyi->x, enIyi->z, c + 1);
        }
    }

    // Kotlin: clump. Bir büyük çalı ve çevresinde bir üç küçük.
    void obek(float x, float z, int no)
    {
        const std::optional<float> yy = yuzey_.yukseklik(x, z);
        if (!yy)
            return;
        const float y = *yy;
        const QString buyuk = sec(u"CD", u"Bush_1_");
        const float buyukOlcek =
            buyuk == u"Bush_1_D" ? 0.6f + rastgele_.nextFloat() * 0.2f : 0.75f + rastgele_.nextFloat() * 0.25f;
        const qsizetype kendi = izler_.size();
        ekle(Tur::Cali, buyuk, palet_.cali, x, y, z, buyukOlcek, no);
        gruplar_.append(Grup{x, z, y});
        const float rBuyuk = yaricap(buyuk) * buyukOlcek;
        const int kucuk = 1 + rastgele_.nextInt(3);
        float aci = don();
        int konan = 0;
        for (int k = 0; k < 8; ++k) {
            if (konan == kucuk)
                break;
            const QString model =
                rastgele_.nextFloat() < 0.6f ? QStringLiteral("Bush_1_B") : QStringLiteral("Bush_1_C");
            const float olcek = model == u"Bush_1_B" ? 0.9f + rastgele_.nextFloat() * 0.4f
                                                     : 0.45f + rastgele_.nextFloat() * 0.15f;
            const float r = yaricap(model) * olcek;
            const float d = (rBuyuk + r) * 0.85f;
            const float px = x + d * cosF(aci);
            const float pz = z + d * sinF(aci);
            aci += 1.1f + rastgele_.nextFloat() * 0.9f;
            if (!yuzey_.dikilebilir(px, pz, maxF(0.0f, r - 0.4f))
                || mutlak(yuzey_.yukseklik(px, pz).value_or(-99.0f) - y) > EPS)
                continue;
            if (!yerlerdenUzak(px, pz, r) || !oncekilerdenUzak(px, pz, r, kendi))
                continue;
            ekle(Tur::Cali, model, palet_.cali, px, y, pz, olcek, no);
            ++konan;
        }
        // Diplerinde bir iki tutam.
        const int tutamlar = 1 + rastgele_.nextInt(2);
        for (int i = 0; i < tutamlar; ++i)
            tutam(x, z, y, rBuyuk + 0.15f, rBuyuk + 0.5f);
    }

    // Kotlin: clearBefore. kendi sırasından önce konan izlerden uzak: bir grubun kendi üyeleri değebilir.
    bool oncekilerdenUzak(float x, float z, float r, qsizetype kendi) const
    {
        for (qsizetype i = 0; i < kendi; ++i) {
            const Iz& t = izler_[i];
            const float gerek = t.r + r;
            if (d2(t.x, t.z, x, z) < gerek * gerek)
                return false;
        }
        return true;
    }

    // Kotlin: boulders. Düzlüklerde bir üç grup: bir iri kaya ve yanında birkaç küçük taş.
    void kayalar()
    {
        const int sayi = std::clamp(toIntF(alan_ / KAYA_BASINA_ALAN), 1, EN_COK_KAYA_GRUBU);
        for (int g = 0; g < sayi; ++g) {
            const QString buyuk = sec(u"GHIJKL", u"Rock_3_");
            const float buyukOlcek = buyuk >= u"Rock_3_K" ? 0.45f + rastgele_.nextFloat() * 0.15f
                                                          : 0.55f + rastgele_.nextFloat() * 0.25f;
            const float rBuyuk = yaricap(buyuk) * buyukOlcek;
            std::optional<Nokta> enIyi;
            float enIyiPuan = -std::numeric_limits<float>::infinity();
            for (const Nokta& p : std::as_const(acik_)) {
                // Ağaçların altından çok çimenin ortasında.
                float agaclardan = 3.0f;
                if (!yerler_.isEmpty()) {
                    agaclardan = kok(d2(yerler_[0].x, yerler_[0].z, p.x, p.z));
                    for (qsizetype i = 1; i < yerler_.size(); ++i)
                        agaclardan = minF(agaclardan, kok(d2(yerler_[i].x, yerler_[i].z, p.x, p.z)));
                }
                const float puan = minF(agaclardan, 3.0f) * 0.5f + yayilim(p.x, p.z);
                if (puan <= enIyiPuan)
                    continue;
                if (!grupBos(p.x, p.z, rBuyuk))
                    continue;
                if (!sigar(p.x, p.z, *yuzey_.yukseklik(p.x, p.z), rBuyuk, false))
                    continue;
                enIyiPuan = puan;
                enIyi = p;
            }
            if (!enIyi)
                continue;
            kayaGrubu(enIyi->x, enIyi->z, buyuk, buyukOlcek);
        }
    }

    // Kotlin: boulderGroup
    void kayaGrubu(float x, float z, const QString& buyuk, float buyukOlcek)
    {
        const float y = *yuzey_.yukseklik(x, z);
        const int renk = rastgele_.nextFloat() < 0.35f ? baskaKaya() : palet_.kaya;
        const float rBuyuk = yaricap(buyuk) * buyukOlcek;
        const qsizetype kendi = izler_.size();
        ekle(Tur::Kaya, buyuk, renk, x, y, z, buyukOlcek);
        gruplar_.append(Grup{x, z, y});
        const int kucuk = 1 + rastgele_.nextInt(3);
        float aci = don();
        int konan = 0;
        for (int k = 0; k < 8; ++k) {
            if (konan == kucuk)
                break;
            const QString model = rastgele_.nextFloat() < 0.75f ? sec(u"ABCD", u"Rock_3_") : sec(u"CD", u"Rock_5_");
            const float olcek = 0.55f + rastgele_.nextFloat() * 0.35f;
            const float r = yaricap(model) * olcek;
            const float d = rBuyuk + r * 0.9f;
            const float px = x + d * cosF(aci);
            const float pz = z + d * sinF(aci);
            aci += 1.0f + rastgele_.nextFloat() * 1.2f;
            if (!sigar(px, pz, y, r * 0.8f, false) || !yerlerdenUzak(px, pz, r))
                continue;
            if (!oncekilerdenUzak(px, pz, r * 0.8f, kendi))
                continue;
            ekle(Tur::Kaya, model, renk, px, y, pz, olcek);
            ++konan;
        }
        const int tutamlar = rastgele_.nextInt(2);
        for (int i = 0; i < tutamlar; ++i)
            tutam(x, z, y, rBuyuk + 0.1f, rBuyuk + 0.5f);
    }

    // Kotlin: lawns. Her ağaçtan, öbekten ve gruptan hâlâ uzak açık çimen kalan yerde (çoğu kez öndeki geniş bir
    // plaka) ortasına bir çalı öbeği ya da kaya grubu: çıplak değil çayır görünsün.
    void cimenler()
    {
        // Kotlin: props.maxOfOrNull { it.clump } ?: 0 (yalnız sivriler varsa -1).
        int obekNo = 0;
        if (!parcalar_.isEmpty()) {
            obekNo = parcalar_[0].obek;
            for (const Parca& p : std::as_const(parcalar_))
                obekNo = std::max(obekNo, p.obek);
        }
        for (int dolgu = 0; dolgu < EN_COK_CIMEN_DOLGUSU; ++dolgu) {
            std::optional<Nokta> enIyi;
            float enIyiUzak = CIMEN_ERIMI;
            for (const Nokta& p : std::as_const(acik_)) {
                // Yalnız aynı seviyede duran sayılır: üstteki terastaki koru alttaki plakayı giydirmez.
                const float y = *yuzey_.yukseklik(p.x, p.z);
                std::optional<float> yerden;
                for (const Yer& s : yerler_) {
                    if (mutlak(s.y - y) < EPS) {
                        const float d = kok(d2(s.x, s.z, p.x, p.z));
                        yerden = yerden ? minF(*yerden, d) : d;
                    }
                }
                std::optional<float> gruptan;
                for (const Grup& g : std::as_const(gruplar_)) {
                    if (mutlak(g.y - y) < EPS) {
                        const float d = kok(d2(g.x, g.z, p.x, p.z));
                        gruptan = gruptan ? minF(*gruptan, d) : d;
                    }
                }
                const float uzak = minF(yerden.value_or(std::numeric_limits<float>::max()),
                                        gruptan.value_or(std::numeric_limits<float>::max()));
                if (uzak > enIyiUzak && grupBos(p.x, p.z, 0.6f)) {
                    enIyiUzak = uzak;
                    enIyi = p;
                }
            }
            if (!enIyi)
                return;
            const Nokta at = *enIyi;
            if (rastgele_.nextFloat() < 0.6f && obekNo < EN_COK_OBEK) {
                obek(at.x, at.z, ++obekNo);
            } else {
                const QString buyuk = sec(u"GHIJ", u"Rock_3_");
                const float olcek = 0.55f + rastgele_.nextFloat() * 0.2f;
                if (sigar(at.x, at.z, *yuzey_.yukseklik(at.x, at.z), yaricap(buyuk) * olcek, false))
                    kayaGrubu(at.x, at.z, buyuk, olcek);
                else
                    gruplar_.append(Grup{at.x, at.z, *yuzey_.yukseklik(at.x, at.z)});
            }
        }
    }

    // Kotlin: altRock
    int baskaKaya() const { return palet_.kaya == 3 ? 1 : 3; }

    // Kotlin: tuft. (x, z)'den yakin ile uzak arasında, y yüksekliğindeki zeminde bir tutam, yer varsa.
    bool tutam(float x, float z, float y, float yakin, float uzak)
    {
        for (int k = 0; k < 4; ++k) {
            const float a = don();
            const float d = yakin + rastgele_.nextFloat() * (uzak - yakin);
            const float px = x + d * cosF(a);
            const float pz = z + d * sinF(a);
            if (!otSigar(px, pz, y))
                continue;
            const QString& model = otlar()[std::size_t(rastgele_.nextInt(int(otlar().size())))];
            const int renk = otRengi(px, pz);
            const float olcek = otOlcegi();
            ekle(Tur::Ot, model, renk, px, y, pz, olcek);
            return true;
        }
        return false;
    }

    // Kotlin: grassFits
    bool otSigar(float x, float z, float y) const
    {
        const std::optional<float> h = yuzey_.yukseklik(x, z);
        if (!h)
            return false;
        if (mutlak(*h - y) > EPS || !yuzey_.dikilebilir(x, z))
            return false;
        if (std::any_of(yerler_.cbegin(), yerler_.cend(),
                        [&](const Yer& s) { return d2(s.x, s.z, x, z) < 0.35f * 0.35f; }))
            return false;
        return std::none_of(izler_.cbegin(), izler_.cend(), [&](const Iz& t) {
            const float gerek = t.r + 0.12f;
            return d2(t.x, t.z, x, z) < gerek * gerek;
        });
    }

    // Kotlin: grass. Ağaçların diplerinde tutamlar ve çimenlerin üstünde küçük yamalar.
    void ot()
    {
        for (const Yer& s : yerler_) {
            const int n = 1 + rastgele_.nextInt(3);
            for (int i = 0; i < n; ++i)
                tutam(s.x, s.z, s.y, 0.45f, 1.0f);
        }
        float x = arazi_.minX;
        while (x < arazi_.maxX) {
            float z = arazi_.minZ;
            while (z < arazi_.maxZ) {
                const float px = x + rastgele_.nextFloat() * OT_HUCRESI;
                const float pz = z + rastgele_.nextFloat() * OT_HUCRESI;
                if (rastgele_.nextFloat() < OT_OLASILIGI) {
                    const std::optional<float> y = yuzey_.yukseklik(px, pz);
                    if (y && otSigar(px, pz, *y)) {
                        const QString& model = otlar()[std::size_t(rastgele_.nextInt(int(otlar().size())))];
                        const int renk = otRengi(px, pz);
                        const float olcek = otOlcegi();
                        ekle(Tur::Ot, model, renk, px, *y, pz, olcek);
                        const int n = rastgele_.nextInt(3);
                        for (int i = 0; i < n; ++i)
                            tutam(px, pz, *y, 0.25f, 0.5f);
                    }
                }
                z += OT_HUCRESI;
            }
            x += OT_HUCRESI;
        }
    }

    const DogaAdasi& ada_;
    const DogaArazisi& arazi_;
    const AdaYuzeyi& yuzey_;
    const QList<Yer>& yerler_;
    const BiyomPaleti& palet_;
    SplitMix rastgele_;
    QList<Parca> parcalar_;
    // Kotlin: taken. Şimdiye dek konan çalı ve kayaların izleri.
    QList<Iz> izler_;
    // Kotlin: groups. Şimdiye dek çalı öbeklerinin ve kaya gruplarının ortaları.
    QList<Grup> gruplar_;
    // Kotlin: open
    QList<Nokta> acik_;
    // Kotlin: area
    float alan_ = 0.0f;
};

// Kotlin: instance
ModelOrnegi ornek(const DogaAdasi& ada, const Parca& p, int renk)
{
    const bool bitki = p.tur == Tur::Ot || p.tur == Tur::Cali;
    return ModelOrnegi{p.model,  renk,    p.x + ada.offX(), p.y + ada.offY(), p.z + ada.offZ(), p.yaw,
                       p.olcek, bitki ? Salinim::Bitki : Salinim::Yok, p.faz, false};
}

} // namespace

QList<AdaGiydirme::Parca> AdaGiydirme::yerlesim(const DogaAdasi& ada)
{
    return Yerlesim(ada).calistir();
}

// Kotlin: IslandDressing.dress
QList<ModelOrnegi> AdaGiydirme::giydir(const DogaAdasi& ada, const Yerde& colVerilen, const Yerde& tutam)
{
    const Yerde col = colVerilen ? colVerilen : Yerde([](float, float) { return false; });
    const BiyomPaleti& p = palet(ada.biyom());
    const QList<Parca>& parcalar = ada.giydirmeParcalari();
    std::array<bool, EN_COK_OBEK + 1> giden{};
    for (const Parca& parca : parcalar) {
        if (parca.tur == Tur::Cali && col(parca.x, parca.z))
            giden[std::size_t(parca.obek)] = true;
    }
    QList<ModelOrnegi> cikti;
    cikti.reserve(parcalar.size() + 3 * ada.dikimler().size());
    for (const Parca& parca : parcalar) {
        if (parca.tur == Tur::Cali && giden[std::size_t(parca.obek)])
            continue;
        // Sivriler grisini korur: örneklerin çölünde kumun üstünde soluk durur.
        int renk;
        if (parca.tur == Tur::Cali || parca.tur == Tur::Sivri)
            renk = parca.renk;
        else if (!col(parca.x, parca.z))
            renk = parca.renk;
        else if (parca.tur == Tur::Ot)
            renk = p.kuruOt;
        else
            renk = p.kuruKaya;
        cikti.append(ornek(ada, parca, renk));
    }
    for (const ModelOrnegi& t : kuruTutamlar(ada)) {
        if (!tutam || tutam(t.x - ada.offX(), t.z - ada.offZ()))
            cikti.append(t);
    }
    return cikti;
}

// Kotlin: NatureForest.dressingOf (island.dressed ve todayDressing)
QList<ModelOrnegi> AdaGiydirme::giydir(const DogaAdasi& ada, bool bugunlu)
{
    std::optional<QList<ModelOrnegi>>& giyik = ada.giyik_[bugunlu ? 1 : 0].deger;
    if (!giyik)
        giyik = giydir(ada, colYargisi(ada, bugunlu ? ada.sonrakiYesil() : std::nullopt));
    return *giyik;
}

// Kotlin: IslandDressing.dryTufts
QList<ModelOrnegi> AdaGiydirme::kuruTutamlar(const DogaAdasi& ada)
{
    QList<ModelOrnegi> cikti;
    const AdaYuzeyi& yuzey = ada.yuzey();
    const int kuruOt = palet(ada.biyom()).kuruOt;
    for (const Dikim& dikim : ada.dikimler()) {
        if (dikim.tamam)
            continue;
        const Yer& s = dikim.yer;
        SplitMix rastgele(carp(ada.tohum(), 0x2545F4914F6CDD1DLL) ^ solaKaydir(qint64(ada.no()), 20)
                          ^ carp(qint64(s.no), -0x61c8864680b583ebLL) ^ 0x6472797475667473LL);
        const int sayi = 2 + rastgele.nextInt(2);
        int konan = 0;
        int deneme = 0;
        const float baslangic = rastgele.nextFloat() * 2.0f * PI_F;
        while (konan < sayi && deneme < TUTAM_DENEMESI) {
            // Gövdenin çevresine yayılır; sonraki denemeler zeminin daha sağlam tuttuğu içeriye gelir.
            const float aci =
                baslangic + (static_cast<float>(konan) * 2.2f + static_cast<float>(deneme) * 0.7f);
            const float d = deneme < 8 ? 0.55f + rastgele.nextFloat() * 0.6f : 0.35f + rastgele.nextFloat() * 0.3f;
            ++deneme;
            const float x = s.x + d * cosF(aci);
            const float z = s.z + d * sinF(aci);
            const std::optional<float> h = yuzey.yukseklik(x, z);
            if (!h)
                continue;
            if (mutlak(*h - s.y) > EPS || !yuzey.dikilebilir(x, z))
                continue;
            // Giydirmenin bir kayasının ya da çalısının içinde asla: tutam daha kolay bırakılır.
            const QList<Parca>& parcalar = ada.giydirmeParcalari();
            if (std::any_of(parcalar.cbegin(), parcalar.cend(), [&](const Parca& p) {
                    return p.tur != Tur::Ot
                        && (p.x - x) * (p.x - x) + (p.z - z) * (p.z - z) < (p.yaricap + 0.1f) * (p.yaricap + 0.1f);
                }))
                continue;
            const QString& model = otlar()[std::size_t(rastgele.nextInt(int(otlar().size())))];
            const float yaw = rastgele.nextFloat() * 6.283f;
            const float olcek = OT_OLCEGI + rastgele.nextFloat() * OT_OLCEK_YAYILIMI;
            const float faz = rastgele.nextFloat() * 6.0f;
            cikti.append(ModelOrnegi{model, kuruOt, x + ada.offX(), *h + ada.offY(), z + ada.offZ(), yaw, olcek,
                                     Salinim::Bitki, faz, false});
            ++konan;
        }
    }
    return cikti;
}

} // namespace kelam::orman
