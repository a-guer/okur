#include "arayuz/PlanDenetleyici.h"

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QSet>
#include <QtConcurrent>

namespace kelam {

PlanDenetleyici::PlanDenetleyici(QObject* ebeveyn)
    : PlanDenetleyici(VeriVekili::ornek(), ortakKulliyat(), [] { return QDateTime::currentDateTime(); }, ebeveyn)
{
}

PlanDenetleyici::PlanDenetleyici(VeriVekili* veri, std::shared_ptr<const Kulliyat> kulliyat,
                                 std::function<QDateTime()> saat, QObject* ebeveyn)
    : QObject(ebeveyn), veri_(veri), kulliyat_(std::move(kulliyat)), saat_(std::move(saat))
{
    tikSaati_.setInterval(TIK_MS);
    connect(&tikSaati_, &QTimer::timeout, this, &PlanDenetleyici::tik);
    if (veri_) {
        connect(veri_, &VeriVekili::planVerisiDegisti, this, &PlanDenetleyici::tetikle);
        connect(veri_, &VeriVekili::kitapDurumlariYenilendi, this, &PlanDenetleyici::tetikle);
        connect(veri_, &VeriVekili::hazirDegisti, this, &PlanDenetleyici::tetikle);
        connect(veri_, &VeriVekili::kitapDurumuDegisti, this, [this](const QString& kitap) {
            for (const OkumaPlani& p : veri_->planVerisi().planlar)
                if (p.kitap == kitap) {
                    tetikle();
                    return;
                }
        });
    }
    // İlk hesap ilk etkin(true)'da (kirli_ başta true).
}

PlanDenetleyici::~PlanDenetleyici() = default;

QVariantMap PlanDenetleyici::hedef() const
{
    return {{QStringLiteral("kitapSatiri"), g_.hedef.kitapSatiri},
            {QStringLiteral("aralikSatiri"), g_.hedef.aralikSatiri},
            {QStringLiteral("bitisSatiri"), g_.hedef.bitisSatiri},
            {QStringLiteral("halkaYazisi"), g_.hedef.halkaYazisi},
            {QStringLiteral("halka"), g_.hedef.halka}};
}

QVariantList PlanDenetleyici::hafta() const
{
    QVariantList l;
    for (const PlanGorunumu::Gun& c : g_.hafta)
        l << QVariantMap{{QStringLiteral("ad"), c.ad},
                         {QStringLiteral("yukseklik"), c.yukseklik},
                         {QStringLiteral("dolu"), c.dolu},
                         {QStringLiteral("opaklik"), c.opaklik}};
    return l;
}

QVariantList PlanDenetleyici::kitaplar() const
{
    QVariantList l;
    for (const PlanGorunumu::Kitap& k : g_.kitaplar)
        l << QVariantMap{{QStringLiteral("ad"), k.ad},
                         {QStringLiteral("yuzde"), k.yuzde},
                         {QStringLiteral("tempo"), k.tempo},
                         {QStringLiteral("geride"), k.geride}};
    return l;
}

void PlanDenetleyici::etkin(bool gorunur)
{
    gorunur_ = gorunur;
    if (!gorunur) {
        tikSaati_.stop();
        return;
    }
    if (veri_)
        veri_->planlariYenile();
    if (kirli_)
        hesapla();   // gizliyken gelen değişiklikler (ve ilk görünüş): tek hesap
    else
        tik();       // gizliyken geçen gün değişimi
    tikSaati_.start();
}

void PlanDenetleyici::tik()
{
    const QDateTime simdi = saat_();
    if (okumaGunu(simdi) != sonOkumaGunu_ || simdi.date() != sonTakvimGunu_)
        tetikle();
}

void PlanDenetleyici::tetikle()
{
    if (gorunur_)
        hesapla();
    else
        kirli_ = true;
}

void PlanDenetleyici::hesapla()
{
    kirli_ = false;
    const QDateTime simdi = saat_();
    sonOkumaGunu_ = okumaGunu(simdi);
    sonTakvimGunu_ = simdi.date();
    const quint64 nesil = ++nesil_;
    const bool veriHazir = veri_ && veri_->hazir();
    // Android ReadingPlanTracker: ekranın her değerlendirmesi günü de kaydeder (veri iş parçacığında aynı hesapla;
    // eşitleme açık ve ilk tam çekme bitmediyse orada yazılmaz).
    if (veri_)
        veri_->ormanGunleriniKaydet();
    PlanVerisi v = veri_ ? veri_->planVerisi() : PlanVerisi{};
    QHash<QString, KitapDurumu> kitaplar;
    QSet<QString> kimlikler;
    if (veri_) {
        const QHash<QString, KitapDurumu> hepsi = veri_->kitapDurumlari();
        for (const OkumaPlani& p : std::as_const(v.planlar)) {
            kimlikler.insert(p.kitap);
            if (const auto it = hepsi.constFind(p.kitap); it != hepsi.cend())
                kitaplar.insert(p.kitap, *it);
        }
    }
    QtConcurrent::run([k = kulliyat_, v = std::move(v), kitaplar = std::move(kitaplar), kimlikler, simdi] {
        QHash<QString, SayfaBilgisi> sayfalar;
        for (const QString& kitap : kimlikler)
            if (auto s = kulliyatSayfaBilgisi(k, kitap))
                sayfalar.insert(kitap, std::move(*s));
        return planGorunumu(v, kitaplar, sayfalar, simdi);
    }).then(this, [this, nesil, veriHazir](const PlanGorunumu& g) {
        if (nesil != nesil_)
            return;   // daha yeni bir istek var
        const bool hazirOldu = veriHazir && !hazir_;
        if (!(g == g_) || hazirOldu) {
            g_ = g;
            hazir_ = hazir_ || veriHazir;
            emit degisti();
        }
    });
}

} // namespace kelam
