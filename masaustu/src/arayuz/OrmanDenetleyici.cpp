#include "arayuz/OrmanDenetleyici.h"

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/PlanDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "arayuz/orman/OrmanOgesi.h"
#include "cekirdek/orman/DogaSahnesi.h"
#include "cekirdek/orman/OrmanGunleri.h"

#include <QtConcurrent>

#include <limits>
#include <mutex>

namespace kelam {

namespace {

std::atomic<quint64> hesaplar{0};

// İlk aşamanın sonucu (ada, fidan ve sayılar).
struct AdaSonucu {
    std::shared_ptr<const orman::OrmanSahnesi> ada, fidan;
    int agac = 0, kuru = 0;
};

constexpr quint64 KAPANDI = std::numeric_limits<quint64>::max();

// Tüm denetleyicilerin paylaştığı tek iş parçacıklı havuz. Denetleyici yıkılınca beklenmez; uygulama kapanırken
// (QCoreApplication yıkıcısı, statik yıkımlardan önce) boşaltılıp süren tek iş beklenir.
QThreadPool* havuz()
{
    static QThreadPool* h = [] {
        auto* p = new QThreadPool;
        p->setMaxThreadCount(1);
        p->setObjectName(QStringLiteral("kelam-orman"));
        qAddPostRoutine([] {
            havuz()->clear();
            havuz()->waitForDone();
        });
        return p;
    }();
    return h;
}

} // namespace

// Denetleyicinin ormanı: yalnız havuzdaki işler, `kilit`i tutarak okur ve yazar (havuz tek iş parçacıklı olsa da
// kilit, bir DogaOrmani'nın iki iş parçacığınca aynı anda kullanılmayacağını havuzdan bağımsız güvenceye alır).
struct OrmanDenetleyici::Onbellek {
    std::mutex kilit;
    QList<orman::OrmanAgaci> agaclar;
    std::optional<QDate> ilkGun;
    std::optional<orman::DogaOrmani> orman;

    const orman::DogaOrmani& buyut(const QList<orman::OrmanAgaci>& yeni, const QDate& gun)
    {
        // Android NatureForestMemo.grow: boş geçmiş okuma gününden tohumlanır; dolu geçmişte ilk gün etkisizdir.
        const std::optional<QDate> ilk = yeni.isEmpty() ? std::optional<QDate>(gun) : std::nullopt;
        const auto ayni = [&] {
            if (!orman || ilk != ilkGun || yeni.size() != agaclar.size())
                return false;
            for (qsizetype i = 0; i < yeni.size(); ++i)
                if (yeni[i].tarih != agaclar[i].tarih || yeni[i].tamam != agaclar[i].tamam)
                    return false;
            return true;
        };
        if (!ayni()) {
            orman.reset();
            orman.emplace(orman::DogaOrmani::buyut(yeni, gun));
            agaclar = yeni;
            ilkGun = ilk;
        }
        return *orman;
    }
};

bool OrmanDenetleyici::Girdi::operator==(const Girdi& d) const
{
    if (hazir != d.hazir || gun != d.gun || !(bugun == d.bugun) || planVar != d.planVar ||
        agaclar.size() != d.agaclar.size())
        return false;
    for (qsizetype i = 0; i < agaclar.size(); ++i)
        if (agaclar[i].tarih != d.agaclar[i].tarih || agaclar[i].tamam != d.agaclar[i].tamam)
            return false;
    return true;
}

OrmanDenetleyici::OrmanDenetleyici(QObject* ebeveyn)
    : OrmanDenetleyici(VeriVekili::ornek(), ortakKulliyat(), [] { return QDateTime::currentDateTime(); }, ebeveyn)
{
}

OrmanDenetleyici::OrmanDenetleyici(VeriVekili* veri, std::shared_ptr<const Kulliyat> kulliyat,
                                   std::function<QDateTime()> saat, QObject* ebeveyn)
    : QObject(ebeveyn),
      veri_(veri),
      plan_(new PlanDenetleyici(veri, std::move(kulliyat), std::move(saat), this)),
      onbellek_(std::make_shared<Onbellek>()),
      nesil_(std::make_shared<std::atomic<quint64>>(0))
{
    connect(plan_, &PlanDenetleyici::degisti, this, &OrmanDenetleyici::tetikle);
    if (veri_) {
        connect(veri_, &VeriVekili::planVerisiDegisti, this, &OrmanDenetleyici::tetikle);
        connect(veri_, &VeriVekili::ormanHazirDegisti, this, [this] {
            emit hazirDegisti();
            tetikle();
        });
    }
}

OrmanDenetleyici::~OrmanDenetleyici()
{
    // Beklenmez: sıradaki işler hesaplamadan döner, süren iş yalnız paylaşılan önbelleğe dokunur ve sonucu atılır.
    nesil_->store(KAPANDI);
}

QVariant OrmanDenetleyici::adaSahnesi() const
{
    return ada_ ? QVariant::fromValue(OrmanSahnesiKutusu{ada_}) : QVariant();
}

QVariant OrmanDenetleyici::dunyaSahnesi() const
{
    return dunya_ ? QVariant::fromValue(OrmanSahnesiKutusu{dunya_}) : QVariant();
}

QVariant OrmanDenetleyici::fidanSahnesi() const
{
    return fidan_ ? QVariant::fromValue(OrmanSahnesiKutusu{fidan_}) : QVariant();
}

bool OrmanDenetleyici::hazir() const
{
    return veri_ && veri_->ormanHazir();
}

void OrmanDenetleyici::setEtkin(bool gorunur)
{
    if (gorunur == gorunur_)
        return;
    gorunur_ = gorunur;
    plan_->etkin(gorunur);
    emit etkinDegisti();
    if (gorunur && kirli_)
        hesapla();
}

void OrmanDenetleyici::bugunSabitle(std::optional<OrmanBugunu> bugun)
{
    if (bugun == sabitBugun_)
        return;
    sabitBugun_ = bugun;
    tetikle();
}

void OrmanDenetleyici::kaynakSabitle(std::optional<QHash<QDate, bool>> gunler, std::optional<bool> planVar)
{
    if (gunler == sabitGunler_ && planVar == sabitPlanVar_)
        return;
    sabitGunler_ = std::move(gunler);
    sabitPlanVar_ = planVar;
    tetikle();
}

quint64 OrmanDenetleyici::hesapSayaci()
{
    return hesaplar.load();
}

void OrmanDenetleyici::tetikle()
{
    if (gorunur_)
        hesapla();
    else
        kirli_ = true;
}

std::optional<OrmanDenetleyici::Girdi> OrmanDenetleyici::girdi() const
{
    // Okuma günü ve bugünün hâli plan hesabından: ilk hesap gelmeden girdi yok.
    if (!veri_ || !plan_->hazir() || !plan_->gorunum().okumaGunu.isValid())
        return std::nullopt;
    const PlanGorunumu& g = plan_->gorunum();
    Girdi d;
    d.gun = g.okumaGunu;
    d.hazir = veri_->ormanHazir();
    if (!d.hazir)
        return d;   // eşitleme kapalı: ağaçsız ilk ada, bugünün ağacı yok
    const QHash<QDate, bool>& kayitli = sabitGunler_ ? *sabitGunler_ : veri_->planVerisi().ormanGunleri;
    d.agaclar = ormanAgaclari(kayitli, d.gun);
    // Sabitlenen bugünün ataması planın varlığıdır (ekran görüntüsü: plan fikstürü olmadan da bugün kartı).
    d.planVar = sabitPlanVar_.value_or(g.planVar || (sabitBugun_ && sabitBugun_->atama));
    d.bugun = sabitBugun_.value_or(OrmanBugunu{g.bugunAtama, g.bugunBuyume, g.bugunTamam});
    // Android todayComplete: planın tamamı ya da okuma günü kayıtlı true (telefon dikti).
    d.bugun.tamam = d.bugun.tamam || kayitli.value(d.gun, false);
    return d;
}

void OrmanDenetleyici::hesaplaniyorAyarla(bool deger)
{
    if (deger == hesaplaniyor_)
        return;
    hesaplaniyor_ = deger;
    emit hesaplaniyorDegisti();
}

void OrmanDenetleyici::hesapla()
{
    kirli_ = false;
    const std::optional<Girdi> d = girdi();
    if (!d || (sonGirdi_ && *sonGirdi_ == *d))
        return;
    sonGirdi_ = d;
    const quint64 n = ++*nesil_;
    hesaplaniyorAyarla(true);

    // Bugünün ağacı (Android ReadingForestSection / ForestMapScreen): dikildiyse tam boy; atama yoksa çizilmez.
    const float buyume = d->bugun.tamam ? 1.0f : float(d->bugun.buyume);
    const bool bugunlu = d->bugun.atama;
    const QDate gun = d->gun;

    QtConcurrent::run(havuz(), [o = onbellek_, nesil = nesil_, n, agaclar = d->agaclar, gun, buyume, bugunlu]
                                  () -> std::optional<AdaSonucu> {
        if (nesil->load() != n)
            return std::nullopt;   // daha yeni bir istek var (ya da kapandı): hiç hesaplanmaz
        ++hesaplar;
        const std::scoped_lock kilit(o->kilit);
        const orman::DogaOrmani& orman = o->buyut(agaclar, gun);
        if (nesil->load() != n)
            return std::nullopt;   // büyürken eskidi: sahneler kurulmaz
        const std::optional<orman::AgacGorunusu> gorunus =
            bugunlu ? orman.bugununGorunusu(gun) : std::nullopt;
        std::optional<orman::BugununAgaci> bugun;
        if (gorunus)
            bugun = orman::BugununAgaci{*gorunus, buyume};
        AdaSonucu s;
        s.ada = std::make_shared<const orman::OrmanSahnesi>(orman::DogaSahnesi::ada(orman, bugun));
        s.fidan = std::make_shared<const orman::OrmanSahnesi>(orman::DogaSahnesi::fidan(gorunus, buyume));
        for (const orman::OrmanAgaci& a : agaclar)
            ++(a.tamam ? s.agac : s.kuru);
        return s;
    }).then(this, [this, n, girdi = *d](const std::optional<AdaSonucu>& s) {
        if (!s || nesil_->load() != n)
            return;
        ada_ = s->ada;
        fidan_ = s->fidan;
        agac_ = s->agac + (girdi.bugun.tamam ? 1 : 0);
        kuru_ = s->kuru;
        bugunDikildi_ = girdi.bugun.tamam;
        bugunBuyume_ = girdi.bugun.tamam ? 1.0 : girdi.bugun.buyume;
        bugunAtama_ = girdi.bugun.atama;
        planVar_ = girdi.planVar;
        bos_ = girdi.hazir && girdi.agaclar.isEmpty() && !girdi.planVar && !girdi.bugun.tamam;
        sahneHazir_ = girdi.hazir;
        emit sahnelerDegisti();
    });

    // Harita ikinci aşamada (aynı tek iş parçacıklı havuzda, adadan sonra): ada beklemez.
    QtConcurrent::run(havuz(), [o = onbellek_, nesil = nesil_, n, agaclar = d->agaclar, gun, buyume, bugunlu]
                                  () -> std::shared_ptr<const orman::OrmanSahnesi> {
        if (nesil->load() != n)
            return nullptr;
        ++hesaplar;
        const std::scoped_lock kilit(o->kilit);
        const orman::DogaOrmani& orman = o->buyut(agaclar, gun);
        if (nesil->load() != n)
            return nullptr;
        const std::optional<orman::AgacGorunusu> gorunus =
            bugunlu ? orman.bugununGorunusu(gun) : std::nullopt;
        std::optional<orman::BugununAgaci> bugun;
        if (gorunus)
            bugun = orman::BugununAgaci{*gorunus, buyume};
        return std::make_shared<const orman::OrmanSahnesi>(orman::DogaSahnesi::dunya(orman, bugun));
    }).then(this, [this, n](const std::shared_ptr<const orman::OrmanSahnesi>& dunya) {
        if (!dunya || nesil_->load() != n)
            return;
        dunya_ = dunya;
        emit sahnelerDegisti();
        hesaplaniyorAyarla(false);
    });
}

} // namespace kelam
