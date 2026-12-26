#pragma once

// Orman günleri (masaüstü Orman Task 11; eşitleme sözleşmesi `orman_gunu`, `plan_gunu_ozeti`):
//   ormanGunleriOku   depodaki `orman_gunu` kayıtları (anahtar yyyy-MM-dd, belge {completed, recordedAt})
//   ormanAgaclari     ReadingForest.trees: okuma gününden önceki günler, tarih sırasıyla
//   gunuKaydet        ReadingPlanTracker.record: yazılacak kayıtlar (saf; yazım VeriServisi'nde tek işlemde)
//   ormanGunuTamam    `completed` okuması (org.json optBoolean); eşitlemenin VEYA kuralı da bunu kullanır
// Eşitleme kuralı (OkumaAdAlanlari.kt ormanGunu): uzak kayıt gelince completed = yerel || uzak; yerel true, uzak
// false (ya da silme) ise yerel kalır ve yeniden gönderilir (EsitlemeMotoru). Saf işlevler, iş parçacığı güvenli.

#include "cekirdek/depo/Depo.h"
#include "cekirdek/orman/DogaOrmani.h"
#include "cekirdek/plan/PlanHesabi.h"

#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace kelam {

namespace orman_ns {
inline const QString ORMAN_GUNU = QStringLiteral("orman_gunu");
inline const QString PLAN_GUNU_OZETI = QStringLiteral("plan_gunu_ozeti");
} // namespace orman_ns

// Belgenin `completed`'i (bool ya da "true"/"false" dizesi; yoksa, başka türse ya da belge yoksa false).
bool ormanGunuTamam(const std::optional<QJsonObject>& doc);

// Silinmemiş `orman_gunu` kayıtları: tarih → completed (ormanGunuTamam). Anahtarı yyyy-MM-dd olmayan atlanır.
// SQL hatasında DepoHatasi.
QHash<QDate, bool> ormanGunleriOku(const Depo& depo);

// Okuma gününden (bugünün ağacı listede yok, büyümesi ayrı gelir) önceki kayıtlı günler, tarih sırasıyla.
QList<orman::OrmanAgaci> ormanAgaclari(const QHash<QDate, bool>& kayitli, const QDate& okumaGunu);

struct GunKaydiSonucu {
    QList<Kayit> yazilacaklar;   // ns, key, doc; hlc boş (yazan damgalar)
};

// ReadingPlanTracker.record (bugun: okuma günü):
//  - bugunTamam(planlar) ve bugün kayıtlı true değilse bugünün orman_gunu'su {completed: true, recordedAt: simdiMs};
//  - planTarihleri'nden bugünden önce olup hiç kaydı olmayanlar {completed: false, recordedAt: simdiMs} (var olan
//    kayda, false olsa da, dokunulmaz);
//  - bir planın ataması varsa bugünün plan_gunu_ozeti'si {growth, complete, hasAssignment: true, booksJson}
//    (complete = bugün tamam ya da bugün kayıtlı true); mevcutOzet (depodaki kayıt) aynı içerikteyse yazılmaz.
// booksJson Android'in dizisi: planlar başlığa göre (String sırası, kararlı), her biri {bookId, title, status,
// fraction, daysBehind, dayNumber (yoksa null), dayCount, startDate, endDate}, anahtarlar bu sırayla. growth ve
// fraction Android'deki gibi Float duyarlığında.
// ReadingPlanTracker.booksJson'un metni (plan_gunu_ozeti.booksJson; Takip raporunun today.books'u da bu dizi).
QString kitaplarJson(QList<PlanGunHali> planlar);

GunKaydiSonucu gunuKaydet(const QList<PlanGunHali>& planlar, const QList<QDate>& planTarihleri,
                          const QHash<QDate, bool>& kayitli, const std::optional<Kayit>& mevcutOzet,
                          const QDate& bugun, qint64 simdiMs);

} // namespace kelam
