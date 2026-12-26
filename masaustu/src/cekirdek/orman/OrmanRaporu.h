#pragma once

// Takip'e tam rapor (masaüstü Orman Task 13; spec §6): Android ForestSyncEngine.buildPayload + run aktarımı.
//
// reportData alanları (Android'le aynı; QJsonObject anahtarları alfabetik sıralar ve sunucu raporu bu sırayla
// saklayıp Takip'e öyle verir, ama Takip ve izleyiciler alanları adla okur: sıraya dayanan bir şey yok):
// appVersion (masaüstü sürümü), readingDate (okuma günü, yyyy-MM-dd), liveSharing, intervals (yalnız
// liveSharing iken: son 35 günün okuma_araligi'leri, başa göre), today {growth, complete, hasAssignment, books}
// (ReadingPlanTracker DayStanding + booksJson), forest (bütün orman_gunu, tarih sırası), snapshots (bütün
// plan_gunu_ozeti, tarih sırası; updatedAt kaydın HLC ms'i), readingTime (okuma_kaydi bütün cihazların toplamı,
// kitap+tarih), books (okuma süresi olan kitapların adları, kütüphane sırası), notesSharing, noteCount, reason,
// sentAt. localPlans yok (masaüstünde yerel plan yok).
//
// Tam rapor koşulu (ForestSyncEngine.run): özet (reportData'nın notesSharing/noteCount/reason/sentAt'siz hâli + "|"
// + kutunun düz metni, SHA-256) son başarılı tam rapordan beri değiştiyse, son tam rapordan bir saat geçtiyse ya da
// neden baglandi / planlar_degisti ise tam rapor; değilse canlı durum varsa yalnız durum; yoksa hiçbir şey.
// Saf işlevler (raporGirdisiKur yalnız Depo'yu okur), iş parçacığı güvenli.

#include "cekirdek/depo/Depo.h"
#include "cekirdek/plan/PlanHesabi.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>
#include <utility>

namespace kelam {

namespace rapor_neden {
inline const QString ACILIS = QStringLiteral("acilis");
inline const QString KAPANIS = QStringLiteral("kapanis");
inline const QString KITAP_ACILDI = QStringLiteral("kitap_acildi");
inline const QString KITAP_KAPANDI = QStringLiteral("kitap_kapandi");
inline const QString ZAMANLAYICI = QStringLiteral("zamanlayici");
inline const QString BAGLANDI = QStringLiteral("baglandi");
inline const QString PLANLAR_DEGISTI = QStringLiteral("planlar_degisti");
// Canlı durum (Task 14): okuma durumu değişti (duraklat / devam / boşta) ya da kitap açıkken 2 dakikalık tik. Yalnız
// durum (POST v1/status); tam rapor nedeni değildir.
inline const QString OKUMA_DURUMU = QStringLiteral("okuma_durumu");
} // namespace rapor_neden

// Son başarılı tam raporun zamanı (ms) ve özeti. "plan." önekinde: hesap değişince silinir (Depo::hesapVerisiniSil).
namespace rapor_durum {
inline const QString SON_TAM = QStringLiteral("plan.rapor.son_tam");
inline const QString SON_OZET = QStringLiteral("plan.rapor.son_ozet");
} // namespace rapor_durum

inline constexpr qint64 TAM_RAPOR_ARALIGI_MS = 60LL * 60 * 1000;            // FULL_SYNC_INTERVAL_MS
inline constexpr qint64 ARALIK_GECMISI_MS = 35LL * 24 * 60 * 60 * 1000;     // INTERVAL_HISTORY_MS

// GUI'nin veri iş parçacığına verdiği rapor isteği (OrmanRaporcu üretir; paylaşım ayarları Ayarlar'dan).
struct RaporIstegi {
    QString neden;
    bool notPaylasimi = true;            // "Notlarımı sorumlumla paylaş"
    bool canliPaylasim = false;          // "Şu an okuduğum kitabı paylaş" (liveSharing, intervals)
    std::optional<QJsonObject> canli;    // liveData; yoksa tam raporda gönderilmez ve yalnız durum da gönderilmez
    // Yalnız canlı durum (POST v1/status): gün kaydı, rapor ve özet hesaplanmaz. canli yoksa hiçbir şey.
    bool yalnizDurum = false;
    bool okunuyor = false;               // kitap açık ve bu onun kapanışı değil (okuma süreleri en çok 15 dakikada bir gider)
};

// Okuyucuda şu an okunan kitap (Android ForestLiveReading.snapshot): yalnız okunurken vardır (kitap açık, pencere
// etkin, 10 dakikadır boşta değil). etkinMs: açılıştan bu yana etkin okuma süresi (duraklatılan ve boşta geçen
// süre sayılmaz).
struct CanliOkuma {
    QString kitap, baslik;
    qint64 acilis = 0, etkinMs = 0;
    bool operator==(const CanliOkuma&) const = default;
};

// liveData (ForestSyncEngine.run): {reason, liveSharing, reading: {bookId, title, startedAt, activeMs} | null}.
// Canlı paylaşım kapalıysa reading her zaman null.
QJsonObject canliVeri(const QString& neden, bool canliPaylasim, const std::optional<CanliOkuma>& okuma);

struct OrmanGunuSatiri {
    QString tarih;
    bool tamam = false;
};
struct GunOzetiSatiri {
    QString tarih;
    double buyume = 0;
    bool tamam = false, atama = false;
    QJsonArray kitaplar;   // booksJson'un dizisi (bozuksa boş)
    qint64 guncelleme = 0;
};
struct OkumaSuresiSatiri {
    QString kitap, tarih;
    qint64 sure = 0;
};
struct OkumaAraligiSatiri {
    qint64 bas = 0, son = 0;
    QString kitap;
};

struct RaporGirdisi {
    QString surum;                                   // appVersion
    QDate okumaGunu;                                 // readingDate
    bool canliPaylasim = false;                      // liveSharing
    QList<PlanGunHali> bugun;                        // today (bütün planların okuma günündeki hâli)
    QList<OrmanGunuSatiri> orman;                    // forest
    QList<GunOzetiSatiri> ozetler;                   // snapshots
    QList<OkumaSuresiSatiri> sureler;                // readingTime
    QList<OkumaAraligiSatiri> araliklar;             // intervals (yalnız canliPaylasim iken yazılır)
    QList<std::pair<QString, QString>> kitaplar;     // kütüphane (kimlik, başlık); books okuma süresi olanlar
    bool notPaylasimi = false;                       // notesSharing
    int notSayisi = 0;                               // noteCount (kitap notları + kelime notları)
    std::optional<bool> surePaylasimi;               // durationSharing (yalnız süreleri alan sunucuya)
    QString neden;                                   // reason
    qint64 gonderim = 0;                             // sentAt
};

// Depodan: orman_gunu, plan_gunu_ozeti, okuma_kaydi, okuma_araligi (bitişi simdi − ARALIK_GECMISI_MS'den
// küçük olmayanlar). bugun, kitaplar ve gönderim alanları çağıranın. SQL hatasında DepoHatasi.
RaporGirdisi raporGirdisiKur(const Depo& depo, const QList<PlanGunHali>& bugun, const QDate& okumaGunu,
                             const QList<std::pair<QString, QString>>& kitaplar, bool canliPaylasim, qint64 simdi,
                             const QString& surum);

// reportData.
QJsonObject raporVerisi(const RaporGirdisi& girdi);

// ReadingPlanTracker.booksJson: planlar başlığa göre (kararlı), her biri {bookId, title, status, fraction,
// daysBehind, dayNumber (yoksa null), dayCount, startDate, endDate}.
QJsonArray bugunKitaplari(const QList<PlanGunHali>& planlar);

// Özet: reportData'dan notesSharing, noteCount, reason, sentAt çıkarılır; sıkı JSON + "|" + kutuMetni (paylaşım
// kapalıysa boş), SHA-256 küçük harf onaltılık.
QString raporOzeti(const QJsonObject& rapor, const QString& kutuMetni);

enum class RaporTuru { Tam, Durum, Yok };
bool herZamanTam(const QString& neden);   // ALWAYS_UPLOAD: baglandi, planlar_degisti
// sonTam yoksa (hiç tam rapor gitmediyse) bir saat geçmiş sayılır (Android getLong(…, 0)).
RaporTuru raporTuru(const QString& ozet, const std::optional<QString>& sonOzet, std::optional<qint64> sonTam,
                    qint64 simdi, const QString& neden, bool canliVar);

} // namespace kelam
