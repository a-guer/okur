#include "cekirdek/orman/DogaOrmani.h"

#include "cekirdek/orman/DunyaPlani.h"
#include "cekirdek/orman/Java.h"
#include "cekirdek/orman/SplitMix.h"

#include <QHash>

#include <cmath>
#include <utility>

namespace kelam::orman {

namespace {

// Kotlin: CROWN_MIN, CROWN_SPREAD. Taçlar modelin kendi boyu ne olursa olsun bu aralıkta bir yarıçapa getirilir.
constexpr float TAC_EN_AZ = 1.1f;
constexpr float TAC_YAYILIMI = 0.4f;

// Kotlin: PI (Double)
constexpr double PI = 3.141592653589793;

// LocalDate.ofEpochDay(0) = 1970-01-01, Julian günü 2440588.
constexpr qint64 EPOCH_JULIAN = 2440588;

// Kotlin: NatureForest.Built. Dikimleri bilinmeden önceki ada.
struct Kurulan {
    int no;
    DogaArazisi arazi;
    AdaYuzeyi yuzey;
    float offX;
    float offZ;
    Biyom biyom;
    AdaPlani plan;
    qint64 tohum;
    QList<int> renkler;

    DogaAdasi ada(QList<Dikim> dikimler) const
    {
        return DogaAdasi(no, arazi, yuzey, offX, 0.0f, offZ, biyom, plan, std::move(dikimler), tohum, renkler);
    }
};

// Kotlin: NatureForest.build. no. ada: büyük haritanın no. parçası, biyomu haritanın alanından (ilki yeşil).
Kurulan kur(DunyaPlani& plan, int no)
{
    const PlanParcasi& parca = plan.parca(no);
    const DogaArazisi& arazi = parca.arazi;
    AdaYuzeyi yuzey(arazi);
    const qint64 tohum = plan.tohum();
    AdaPlani yerler = yerleriPlanla(tohum, no, arazi, yuzey);
    return Kurulan{no,
                   arazi,
                   yuzey,
                   parca.offX,
                   parca.offZ,
                   parcaBiyomu(tohum, no, parca.merkezX, parca.merkezZ),
                   std::move(yerler),
                   tohum,
                   DogaOrmani::levhaRenkleri(plan, parca)};
}

} // namespace

qint64 epochGunu(const QDate& tarih)
{
    if (!tarih.isValid())
        qFatal("epochGunu: geçersiz tarih");
    return tarih.toJulianDay() - EPOCH_JULIAN;
}

// ---- DogaAdasi

DogaAdasi::DogaAdasi(int no, DogaArazisi arazi, AdaYuzeyi yuzey, float offX, float offY, float offZ, Biyom biyom,
                     AdaPlani plan, QList<Dikim> dikimler, qint64 tohum, QList<int> levhaRenkleri)
    : no_(no)
    , arazi_(std::move(arazi))
    , yuzey_(std::move(yuzey))
    , offX_(offX)
    , offY_(offY)
    , offZ_(offZ)
    , biyom_(biyom)
    , plan_(std::move(plan))
    , dikimler_(std::move(dikimler))
    , tohum_(tohum)
    , levhaRenkleri_(std::move(levhaRenkleri))
{
}

// Kotlin: NatureIsland.groundColourAt
int DogaAdasi::zeminRengi(float x, float z) const
{
    const QList<Levha>& levhalar = arazi_.levhalar;
    qsizetype enIyi = -1;
    for (qsizetype i = 0; i < levhalar.size(); ++i) {
        const Levha& s = levhalar[i];
        if (s.ortuyor(x, z) && (enIyi < 0 || s.tepe() > levhalar[enIyi].tepe()))
            enIyi = i;
    }
    return enIyi < 0 ? TABAN_ZEMINI : levhaRenkleri_[enIyi];
}

bool DogaAdasi::dolu() const
{
    return dikimler_.size() >= plan_.yerler.size();
}

float DogaAdasi::minX() const
{
    return arazi_.minX + offX_;
}

float DogaAdasi::maxX() const
{
    return arazi_.maxX + offX_;
}

float DogaAdasi::minZ() const
{
    return arazi_.minZ + offZ_;
}

float DogaAdasi::maxZ() const
{
    return arazi_.maxZ + offZ_;
}

// Kotlin: NatureIsland.nextGreen
std::optional<Yer> DogaAdasi::sonrakiYesil() const
{
    QList<bool> alinan(plan_.yerler.size(), false);
    for (const Dikim& d : dikimler_)
        alinan[d.yer.no] = true;
    for (int no : plan_.yesilSira) {
        if (!alinan[no])
            return plan_.yerler[no];
    }
    return std::nullopt;
}

const QList<AdaGiydirme::Parca>& DogaAdasi::giydirmeParcalari() const
{
    if (!giydirme_.deger)
        giydirme_.deger = AdaGiydirme::yerlesim(*this);
    return *giydirme_.deger;
}

// Kotlin: NatureIsland.desert
const AdaColu& DogaAdasi::col() const
{
    if (!col_.deger)
        col_.deger = std::make_shared<const AdaColu>(*this);
    return *col_.deger;
}

// ---- DogaOrmani

DogaOrmani::DogaOrmani(QList<DogaAdasi> adalar, qint64 tohum)
    : adalar_(std::move(adalar))
    , tohum_(tohum)
{
}

namespace {

// Adaların kendi deposunda kopyası (her ada boş önbellekle): kopya kaynakla depo paylaşmaz.
QList<DogaAdasi> derinKopya(const QList<DogaAdasi>& adalar)
{
    QList<DogaAdasi> l;
    l.reserve(adalar.size());
    for (const DogaAdasi& a : adalar)
        l.append(a);
    return l;
}

} // namespace

DogaOrmani::DogaOrmani(const DogaOrmani& diger)
    : adalar_(derinKopya(diger.adalar_))
    , tohum_(diger.tohum_)
{
}

DogaOrmani& DogaOrmani::operator=(const DogaOrmani& diger)
{
    if (this != &diger) {
        adalar_ = derinKopya(diger.adalar_);
        tohum_ = diger.tohum_;
        onbellek_ = diger.onbellek_; // boşaltır
    }
    return *this;
}

// Kotlin: NatureForest.grow
DogaOrmani DogaOrmani::buyut(QList<OrmanAgaci> agaclar, std::optional<QDate> ilkGun)
{
    agaclar.removeIf([](const OrmanAgaci& a) { return !a.tarih.isValid(); });
    if (ilkGun && !ilkGun->isValid())
        ilkGun.reset();
    // Kotlin: ForestWorld.seedFor: en eski günün epoch günü, boşsa 0.
    qint64 tohum = 0;
    if (agaclar.isEmpty() && ilkGun) {
        tohum = epochGunu(*ilkGun);
    } else if (!agaclar.isEmpty()) {
        tohum = epochGunu(agaclar.first().tarih);
        for (const OrmanAgaci& a : agaclar)
            tohum = std::min(tohum, epochGunu(a.tarih));
    }
    DunyaPlani plan(tohum);
    kararliSirala(agaclar, [](const OrmanAgaci& a) { return std::pair(epochGunu(a.tarih), !a.tamam); });

    QList<DogaAdasi> adalar;
    std::optional<Kurulan> kurulan = kur(plan, 0);
    std::optional<YerDolumu> dolum(std::in_place, kurulan->plan);
    QList<Dikim> dikimler;
    const auto kapat = [&] {
        adalar.append(kurulan->ada(dikimler));
        dikimler.clear();
    };
    const auto ac = [&] {
        do {
            kurulan = kur(plan, int(adalar.size()));
            dolum.emplace(kurulan->plan);
            // Tek yeri olmayan bir parça (hiç görülmedi) geçilir.
            if (dolum->dolu())
                kapat();
        } while (dolum->dolu());
    };
    if (dolum->dolu()) {
        kapat();
        ac();
    }
    for (const OrmanAgaci& gun : std::as_const(agaclar)) {
        const std::optional<Yer> yer = dolum->al(gun.tamam);
        if (!yer)
            qFatal("DogaOrmani::buyut: açık adada yer yok");
        dikimler.append(Dikim{*yer, gun.tarih, gun.tamam});
        if (dolum->dolu()) {
            kapat();
            ac();
        }
    }
    kapat();
    return DogaOrmani(std::move(adalar), tohum);
}

// Kotlin: NatureForest.todaySpot
std::pair<int, Yer> DogaOrmani::bugununYeri() const
{
    const std::optional<Yer> yer = adalar_.last().sonrakiYesil();
    if (!yer)
        qFatal("DogaOrmani: son ada hep açıktır");
    return {int(adalar_.size()) - 1, *yer};
}

// Kotlin: NatureForest.todayLook
std::optional<AgacGorunusu> DogaOrmani::bugununGorunusu(QDate gun) const
{
    const auto [ada, yer] = bugununYeri();
    return gorunusIcin(yer, adalar_[ada].biyom(), gun);
}

// Kotlin: NatureForest.lookFor
std::optional<AgacGorunusu> DogaOrmani::gorunusIcin(const Yer& yer, Biyom biyom, QDate tarih)
{
    if (!tarih.isValid())
        return std::nullopt;
    SplitMix rastgele(carp(epochGunu(tarih), -0x61c8864680b583ebLL) ^ carp(qint64(yer.no), 0x5851F42D4C957F2DLL)
                      ^ 0x6C6F6F6BLL);
    const QStringList modeller = aileModelleri(yer.aile);
    const QList<int>& taclar = palet(biyom).taclar;
    const QString model = modeller[rastgele.nextInt(int(modeller.size()))];
    const int renk = taclar[rastgele.nextInt(int(taclar.size()))];
    const float yaricap = TAC_EN_AZ + rastgele.nextFloat() * TAC_YAYILIMI;
    const float yaw = rastgele.nextFloat() * static_cast<float>(2 * PI);
    return AgacGorunusu{model, renk, yaricap / AgacBoylari::tacYaricapi(model), yaw};
}

// Kotlin: NatureForest.colours
QList<int> DogaOrmani::levhaRenkleri(DunyaPlani& plan, const PlanParcasi& parca)
{
    QList<int> renkler;
    renkler.reserve(parca.arazi.levhalar.size());
    for (const Levha& s : parca.arazi.levhalar) {
        const int seviye = toIntF(std::floor(s.tepe() / static_cast<float>(DunyaPlani::HUCRE) + 0.5f));
        if (seviye <= 0) {
            renkler.append(TABAN_ZEMINI);
        } else {
            const int cx = floorDiv(toIntF(s.minX() + parca.offX), DunyaPlani::HUCRE);
            const int cz = floorDiv(toIntF(s.minZ() + parca.offZ), DunyaPlani::HUCRE);
            const auto [x, z] = plan.yukseltiMerkezi(seviye, cx, cz);
            renkler.append(palet(biyomAt(plan.tohum(), x, z)).kat(seviye));
        }
    }
    return renkler;
}

// ---- AgacBoylari

namespace {

struct Boy {
    float tac;
    float yukseklik;
};

// Kotlin: TreeSizes.SIZES (mapOf: ekleme sırası korunur)
const QList<std::pair<QString, Boy>>& boylar()
{
    static const QList<std::pair<QString, Boy>> b{
        {QStringLiteral("Tree_1_A"), {1.9346f, 4.1607f}},
        {QStringLiteral("Tree_1_B"), {2.2173f, 4.9296f}},
        {QStringLiteral("Tree_1_C"), {3.9455f, 7.8143f}},
        {QStringLiteral("Tree_2_A"), {1.6411f, 4.6748f}},
        {QStringLiteral("Tree_2_B"), {2.0853f, 6.0421f}},
        {QStringLiteral("Tree_2_C"), {2.5124f, 6.9204f}},
        {QStringLiteral("Tree_2_D"), {2.4509f, 8.0876f}},
        {QStringLiteral("Tree_2_E"), {3.1069f, 8.7918f}},
        {QStringLiteral("Tree_3_A"), {1.5521f, 3.5066f}},
        {QStringLiteral("Tree_3_B"), {2.0916f, 4.3529f}},
        {QStringLiteral("Tree_3_C"), {3.2389f, 5.7920f}},
        {QStringLiteral("Tree_4_A"), {1.0473f, 5.2744f}},
        {QStringLiteral("Tree_4_B"), {1.3464f, 6.9426f}},
        {QStringLiteral("Tree_4_C"), {2.0043f, 10.7740f}},
        {QStringLiteral("Tree_5_A"), {1.1873f, 4.0814f}},
        {QStringLiteral("Tree_5_B"), {1.7289f, 5.8673f}},
        {QStringLiteral("Tree_5_C"), {2.1705f, 7.3884f}},
        {QStringLiteral("Tree_5_D"), {1.1873f, 5.6498f}},
        {QStringLiteral("Tree_5_E"), {1.7289f, 8.0904f}},
        {QStringLiteral("Tree_5_F"), {2.1750f, 10.5820f}},
        {QStringLiteral("Tree_6_A"), {1.3089f, 4.6714f}},
        {QStringLiteral("Tree_6_B"), {1.5398f, 5.5835f}},
        {QStringLiteral("Tree_6_C"), {1.5241f, 8.4231f}},
        {QStringLiteral("Tree_7_A"), {1.7424f, 5.0928f}},
        {QStringLiteral("Tree_7_B"), {1.7732f, 7.0647f}},
        {QStringLiteral("Tree_7_C"), {2.0675f, 9.7583f}},
        {QStringLiteral("Tree_Bare_1_A"), {0.6164f, 2.8569f}},
        {QStringLiteral("Tree_Bare_1_B"), {1.5205f, 3.2508f}},
        {QStringLiteral("Tree_Bare_1_C"), {2.3703f, 5.2554f}},
        {QStringLiteral("Tree_Bare_2_A"), {0.6923f, 3.8428f}},
        {QStringLiteral("Tree_Bare_2_B"), {0.9556f, 5.5417f}},
        {QStringLiteral("Tree_Bare_2_C"), {0.8364f, 7.6136f}},
    };
    return b;
}

const Boy& boy(const QString& model)
{
    static const QHash<QString, qsizetype> sira = [] {
        QHash<QString, qsizetype> h;
        for (qsizetype i = 0; i < boylar().size(); ++i)
            h.insert(boylar()[i].first, i);
        return h;
    }();
    const auto it = sira.constFind(model);
    if (it == sira.cend())
        qFatal("AgacBoylari: bilinmeyen model %s", qPrintable(model));
    return boylar()[*it].second;
}

} // namespace

float AgacBoylari::tacYaricapi(const QString& model)
{
    return boy(model).tac;
}

float AgacBoylari::yukseklik(const QString& model)
{
    return boy(model).yukseklik;
}

const QStringList& AgacBoylari::ciplaklar()
{
    static const QStringList c{QStringLiteral("Tree_Bare_1_A"), QStringLiteral("Tree_Bare_1_B"),
                               QStringLiteral("Tree_Bare_1_C"), QStringLiteral("Tree_Bare_2_A"),
                               QStringLiteral("Tree_Bare_2_B"), QStringLiteral("Tree_Bare_2_C")};
    return c;
}

QStringList AgacBoylari::modeller()
{
    QStringList l;
    for (const auto& [ad, b] : boylar())
        l.append(ad);
    return l;
}

} // namespace kelam::orman
