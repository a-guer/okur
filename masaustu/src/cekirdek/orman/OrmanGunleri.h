#pragma once

// Orman günleri (masaüstü Orman Task 11; eşitleme sözleşmesi `orman_gunu`, `plan_gunu_ozeti`):
//   ormanGunleriOku   depodaki `orman_gunu` kayıtları (anahtar yyyy-MM-dd, belge {completed, recordedAt})
//   ormanAgaclari     ReadingForest.trees: okuma gününden önceki günler, tarih sırasıyla
//   gunuKaydet        ReadingPlanTracker.record: yazılacak kayıtlar (saf; yazım VeriServisi'nde tek işlemde)
//   OrmanSiniri       hangi günün yazılabileceği: başlangıç günü ve kuruma onayı
//   ormanBaslangiciUygula  sunucunun bildirdiği başlangıç günü: önceki günler silinir
//   ormanGunuTamam    `completed` okuması (org.json optBoolean); eşitlemenin VEYA kuralı da bunu kullanır
// Eşitleme kuralı (OkumaAdAlanlari.kt ormanGunu): uzak kayıt gelince completed = yerel || uzak; yerel true, uzak
// false (ya da silme) ise yerel kalır ve yeniden gönderilir (EsitlemeMotoru). Saf işlevler, iş parçacığı güvenli.
//
// Başlangıç günü B (docs/superpowers/specs/2026-12-29-agac-sifirlama-design.md, İ1/İ2): sunucunun yanıtlarındaki
// `ormanBaslangici`. Uygulanınca B'den önceki günler (yeşiller de) silinir, silmeleri eşitlenir; ondan sonra B'den önceki
// gün hiçbir yoldan yeniden yazılmaz: gün kaydı (gunuKaydet), uzak yazım ve hesap dönüşü (EsitlemeMotoru).

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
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
inline const QString ORMAN_ADASI = QStringLiteral("orman_adasi");   // telefonun adası; burada yalnız kopyası durur
} // namespace orman_ns

// Belgenin `completed`'i (bool ya da "true"/"false" dizesi; yoksa, başka türse ya da belge yoksa false).
bool ormanGunuTamam(const std::optional<QJsonObject>& doc);

// Silinmemiş `orman_gunu` kayıtları: tarih → completed (ormanGunuTamam). Anahtarı yyyy-MM-dd olmayan atlanır.
// SQL hatasında DepoHatasi.
QHash<QDate, bool> ormanGunleriOku(const Depo& depo);

// Okuma gününden (bugünün ağacı listede yok, büyümesi ayrı gelir) önceki kayıtlı günler, tarih sırasıyla.
QList<orman::OrmanAgaci> ormanAgaclari(const QHash<QDate, bool>& kayitli, const QDate& okumaGunu);

struct OrmanSiniri {
    QDate baslangic;   // bundan önceki gün yazılmaz; geçersiz: başlangıç yok
    // Bundan önceki geçmiş plan günleri kuruyabilir (İ3): plan listesi onlar bittikten sonra onaylanmıştır. Geçersiz: onay
    // yok, hiçbir gün kurumaz (bekler, sonra tarihiyle yazılır).
    QDate onayGunu;
    bool oncesi(const QDate& d) const { return baslangic.isValid() && d < baslangic; }
};

// Depodan (plan.orman_baslangici, plan.liste_onayi). simdi'den ilerideki onay (saat geri alınmış) sayılmaz. SQL hatasında
// DepoHatasi.
OrmanSiniri ormanSiniriOku(const Depo& depo, qint64 simdi);

// `orman_gunu` anahtarı depodaki başlangıç gününden önce mi (başlangıç yoksa ya da anahtar tarih değilse false).
bool ormanBaslangicindanOnce(const Depo& depo, const QString& anahtar);

// Yanıttaki (inbox, report, status) `ormanBaslangici` uygulanacaksa o gün; değilse (alan yok, null, bozuk, saklanandan ileri
// değil, ya da okumaGunu'nden ileri: günü gelince uygulanır) geçersiz tarih.
QDate yeniOrmanBaslangici(const Depo& depo, const QJsonObject& gelen, const QDate& okumaGunu);

// Bir Depo işleminin içinde: baslangic'tan önceki canlı orman günleri yerelSil'le (taze HLC; giden'e girer) silinir, adanın
// kopyası burada boşalır (gönderilmez: onu sunucu siler, bu arada telefonun kurduğu yeni ada silinmesin), gün saklanır.
// Başka hiçbir kayda dokunulmaz.
void ormanBaslangiciUygula(Depo& depo, Hlc& hlc, const QDate& baslangic);

struct GunKaydiSonucu {
    QList<Kayit> yazilacaklar;   // ns, key, doc; hlc boş (yazan damgalar)
};

// ReadingPlanTracker.record (bugun: okuma günü):
//  - bugunTamam(planlar) ve bugün kayıtlı true değilse bugünün orman_gunu'su {completed: true, recordedAt: simdiMs};
//  - planTarihleri'nden bugünden ve sinir.onayGunu'nden önce olup hiç kaydı olmayanlar {completed: false, recordedAt: simdiMs}
//    (var olan kayda, false olsa da, dokunulmaz);
//  - sinir.baslangic'tan önceki güne orman_gunu yazılmaz;
//  - bir planın ataması varsa bugünün plan_gunu_ozeti'si {growth, complete, hasAssignment: true, booksJson}
//    (complete = bugün tamam ya da bugün kayıtlı true); mevcutOzet (depodaki kayıt) aynı içerikteyse yazılmaz.
// booksJson Android'in dizisi: planlar başlığa göre (String sırası, kararlı), her biri {bookId, title, status,
// fraction, daysBehind, dayNumber (yoksa null), dayCount, startDate, endDate}, anahtarlar bu sırayla. growth ve
// fraction Android'deki gibi Float duyarlığında.
// ReadingPlanTracker.booksJson'un metni (plan_gunu_ozeti.booksJson; Takip raporunun today.books'u da bu dizi).
QString kitaplarJson(QList<PlanGunHali> planlar);

GunKaydiSonucu gunuKaydet(const QList<PlanGunHali>& planlar, const QList<QDate>& planTarihleri,
                          const QHash<QDate, bool>& kayitli, const std::optional<Kayit>& mevcutOzet,
                          const QDate& bugun, qint64 simdiMs, const OrmanSiniri& sinir);

} // namespace kelam
