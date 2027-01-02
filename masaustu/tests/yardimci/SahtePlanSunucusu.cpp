#include "yardimci/SahtePlanSunucusu.h"

#include <QJsonArray>

namespace kelam::sinama {

namespace {
class Vekil : public PlanSunucusu {
public:
    explicit Vekil(SahtePlanSunucusu& s) : s_(s) {}
    QJsonObject gelenKutusu() override { return s_.gelenKutusu(); }
    QJsonObject plan(const QString& planId) override { return s_.plan(planId); }
    QJsonObject rapor(const QJsonObject& r, const std::optional<QJsonObject>& l, const std::optional<QString>& n) override
    {
        return s_.rapor(r, l, n);
    }
    QJsonObject durum(const QJsonObject& l) override { return s_.durum(l); }
    QJsonObject sunumIzni(bool acik, const QString& ad) override { return s_.sunumIzni(acik, ad); }

private:
    SahtePlanSunucusu& s_;
};
} // namespace

SahtePlanSunucusu::SahtePlanSunucusu(QString kullanici) : kullanici_(std::move(kullanici))
{
}

void SahtePlanSunucusu::manifestAyarla(const std::optional<QString>& kutu)
{
    QMutexLocker k(&kilit_);
    manifest_ = kutu;
}

void SahtePlanSunucusu::planKoy(const QString& planId, qint64 revision, const QString& kutu)
{
    QMutexLocker k(&kilit_);
    planlar_.insert(planId, Kutu{revision, kutu});
}

void SahtePlanSunucusu::planKaldir(const QString& planId)
{
    QMutexLocker k(&kilit_);
    planlar_.remove(planId);
}

void SahtePlanSunucusu::hataAyarla(std::function<void(const QString&)> kanca)
{
    QMutexLocker k(&kilit_);
    hata_ = std::move(kanca);
}

QStringList SahtePlanSunucusu::cagrilar() const
{
    QMutexLocker k(&kilit_);
    return cagrilar_;
}

QList<SahtePlanSunucusu::Rapor> SahtePlanSunucusu::raporlar() const
{
    QMutexLocker k(&kilit_);
    return raporlar_;
}

QList<QJsonObject> SahtePlanSunucusu::durumlar() const
{
    QMutexLocker k(&kilit_);
    return durumlar_;
}

void SahtePlanSunucusu::cagri(const QString& uc, const QString& yontem)
{
    std::function<void(const QString&)> hata;
    {
        QMutexLocker k(&kilit_);
        cagrilar_.append(yontem + QStringLiteral(" v1/") + uc);
        hata = hata_;
    }
    if (hata)
        hata(uc);
}

QJsonObject SahtePlanSunucusu::gelenKutusu()
{
    cagri(QStringLiteral("inbox"));
    return kutu();
}

QJsonObject SahtePlanSunucusu::kutu() const
{
    QMutexLocker k(&kilit_);
    QJsonArray plans;
    for (auto it = planlar_.cbegin(); it != planlar_.cend(); ++it)
        plans.append(QJsonObject{{QStringLiteral("planId"), it.key()}, {QStringLiteral("revision"), it->revision}});
    QJsonObject o{
        {QStringLiteral("userId"), kullanici_},
        {QStringLiteral("deviceId"), QStringLiteral("c0123456789")},
        {QStringLiteral("readerKeyKnown"), true},
        {QStringLiteral("profile"), QJsonValue::Null},
        {QStringLiteral("messages"), QJsonArray{}},
        {QStringLiteral("plansInitialized"), true},
        {QStringLiteral("plans"), plans},
        {QStringLiteral("planManifest"), manifest_ ? QJsonValue(*manifest_) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("habitsRevision"), 0},
        {QStringLiteral("syncConsent"), 0},
        {QStringLiteral("syncEpoch"), 1},
    };
    if (!yetenek_.isEmpty())
        o.insert(QStringLiteral("yetenek"), QJsonArray::fromStringList(yetenek_));
    if (!ormanBaslangici_.isUndefined())
        o.insert(QStringLiteral("ormanBaslangici"), ormanBaslangici_);
    return o;
}

void SahtePlanSunucusu::ormanBaslangiciAyarla(const QJsonValue& gun)
{
    QMutexLocker k(&kilit_);
    ormanBaslangici_ = gun;
}

void SahtePlanSunucusu::yetenekAyarla(const QStringList& yetenek)
{
    QMutexLocker k(&kilit_);
    yetenek_ = yetenek;
}

QJsonObject SahtePlanSunucusu::plan(const QString& planId)
{
    cagri(QStringLiteral("plans/") + planId);
    QMutexLocker k(&kilit_);
    const auto it = planlar_.constFind(planId);
    if (it == planlar_.cend())
        throw SunucuHatasi(404, QStringLiteral("not_found"), QStringLiteral("Plan bulunamadı."));
    return QJsonObject{{QStringLiteral("planId"), planId}, {QStringLiteral("revision"), it->revision},
                       {QStringLiteral("box"), it->kutu}};
}

QJsonObject SahtePlanSunucusu::rapor(const QJsonObject& reportData, const std::optional<QJsonObject>& liveData,
                                     const std::optional<QString>& notesBox)
{
    cagri(QStringLiteral("report"), QStringLiteral("POST"));
    {
        QMutexLocker k(&kilit_);
        raporlar_.append(Rapor{reportData, liveData, notesBox});
    }
    return kutu();
}

QJsonObject SahtePlanSunucusu::durum(const QJsonObject& liveData)
{
    cagri(QStringLiteral("status"), QStringLiteral("POST"));
    {
        QMutexLocker k(&kilit_);
        durumlar_.append(liveData);
    }
    return kutu();
}

QJsonObject SahtePlanSunucusu::sunumIzni(bool acik, const QString& ad)
{
    cagri(QStringLiteral("sunum-izni"), QStringLiteral("POST"));
    QJsonObject o{{QStringLiteral("sunumIzni"), acik}};
    if (acik)
        o.insert(QStringLiteral("ad"), ad);
    return o;
}

std::unique_ptr<PlanSunucusu> SahtePlanSunucusu::istemci()
{
    return std::make_unique<Vekil>(*this);
}

} // namespace kelam::sinama
