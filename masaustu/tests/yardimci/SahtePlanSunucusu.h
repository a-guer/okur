#pragma once

// Bellek içi plan sunucusu (server/forest_server.py inbox_payload ve plan_for_reader yanıt biçimleri):
//   gelenKutusu() → {userId, deviceId, readerKeyKnown, profile, messages, plansInitialized, plans, planManifest,
//                    habitsRevision, syncConsent, syncEpoch}; planManifest verilen kutu ya da null.
//   plan(id)      → {planId, revision, box}; bilinmeyen plan 404 not_found "Plan bulunamadı.".
//   rapor(...)    → gelen kutusu; gövde (reportData, liveData?, notesBox?) raporlar()'da saklanır ("POST v1/report").
//   durum(live)   → gelen kutusu; liveData durumlar()'da saklanır ("POST v1/status").
// Her çağrı önce günlüğe yazılır ("GET v1/inbox", "GET v1/plans/<id>", "POST v1/report", "POST v1/status"), sonra hata
// kancası çağrılır (uç adı "inbox", "plans/<id>", "report" ya da "status"; kanca SunucuHatasi/AgHatasi fırlatabilir).
// Hata kancası fırlatırsa gövde saklanmaz. İş parçacığı güvenli.

#include "cekirdek/plan/PlanAlici.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMutex>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

namespace kelam::sinama {

class SahtePlanSunucusu : public PlanSunucusu {
public:
    explicit SahtePlanSunucusu(QString kullanici);

    void manifestAyarla(const std::optional<QString>& kutu);
    void planKoy(const QString& planId, qint64 revision, const QString& kutu);
    void planKaldir(const QString& planId);
    void hataAyarla(std::function<void(const QString& uc)> kanca);
    void yetenekAyarla(const QStringList& yetenek);   // boş (varsayılan): eski sunucu, yanıtta alan yok
    void ormanBaslangiciAyarla(const QJsonValue& gun);   // undefined (varsayılan): eski sunucu, yanıtta alan yok
    QStringList cagrilar() const;

    struct Rapor {
        QJsonObject reportData;
        std::optional<QJsonObject> liveData;
        std::optional<QString> notesBox;
    };
    QList<Rapor> raporlar() const;
    QList<QJsonObject> durumlar() const;

    QJsonObject gelenKutusu() override;
    QJsonObject plan(const QString& planId) override;
    QJsonObject rapor(const QJsonObject& reportData, const std::optional<QJsonObject>& liveData,
                      const std::optional<QString>& notesBox) override;
    QJsonObject durum(const QJsonObject& liveData) override;
    QJsonObject sunumIzni(bool acik, const QString& ad) override;   // yalnız yanıt verir (gerçek kurallar: tst_sunum_izni)

    // VeriServisi'nin üreticisi için: bu sunucuya giden ince vekil (sahibi sınama).
    std::unique_ptr<PlanSunucusu> istemci();

private:
    void cagri(const QString& uc, const QString& yontem = QStringLiteral("GET"));
    QJsonObject kutu() const;   // gelen kutusu yanıtı (günlüğe yazmadan)

    const QString kullanici_;
    mutable QMutex kilit_;
    std::optional<QString> manifest_;
    QStringList yetenek_;
    QJsonValue ormanBaslangici_ = QJsonValue::Undefined;
    struct Kutu { qint64 revision = 0; QString kutu; };
    QHash<QString, Kutu> planlar_;
    std::function<void(const QString&)> hata_;
    QStringList cagrilar_;
    QList<Rapor> raporlar_;
    QList<QJsonObject> durumlar_;
};

} // namespace kelam::sinama
