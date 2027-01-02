#pragma once

// Orman Takip'in bu bilgisayara atadığı okuma planlarının alınması: Android ForestSyncEngine.applyAssignedPlans
// (ForestSyncEngine.kt:165-215) + ForestServerClient.inbox/plan/openPlanList (ForestServerClient.kt:256-281) aktarımı.
// Sunucu uçları server/forest_server.py: GET /v1/inbox → {…, "planManifest": <kutu> | null, …};
// GET /v1/plans/<planId> → {"planId", "revision", "box"} (yoksa 404).
//
// Kural (Global Constraints › Plan alma): planManifest yoksa, açılmazsa ya da yöneticinin imzası değilse hiçbir şey
// değişmez (ListeYok). Liste {issuedAt, plans:[{planId, revision}]}; issuedAt saklı plan.liste_zamani'ndan küçükse
// yok sayılır (Eski). Her plan: plan.bilinen[planId].revision == revision ve o kitabın planı saklıysa atlanır; değilse
// GET v1/plans/<planId> → sürüm listedekinden farklıysa ya da kutu açılmaz/imza geçersizse ya da dosya ayrıştırılamaz/
// doğrulanamazsa o alma başarısızdır; başarılıysa plan.kitap.<kitap_id>'ye yazılır (kitap başına tek plan; aynı kitabın
// eski planının yerine). Listede olmayan planId'ler plan.bilinen'den düşer; YALNIZ hiçbir alma başarısız olmadıysa
// listedeki kitaplarda olmayan saklı planlar silinir. Kabul edilen listenin issuedAt'i her durumda plan.liste_zamani'na
// yazılır (Android planListesiYaz; yarım almadan sonra eski liste yeniden oynatılamaz, eşit issuedAt kabul edilir: yeniden
// deneme tamamlayabilir). Ağ çağrıları Depo işleminin dışında; bütün yazımlar tek işlemde.
//
// Durum anahtarları (plan_durum): plan.liste_zamani (ms, metin), plan.bilinen (JSON {planId: {revision, bookId}}),
// plan.kitap.<kitap_id> (JSON {planId, revision, json: <plan dosyası metni>}), plan.son_deneme (VeriServisi yazar),
// plan.liste_onayi (ms, metin: bütün planları eksiksiz uygulanan son listenin istendiği an; değişmeyen listede de ilerler,
// ListeYok/Eski/Eksik'te ilerlemez: geçmiş plan günü ancak onunla kurur, OrmanGunleri), plan.orman_baslangici (yyyy-MM-dd,
// OrmanGunleri). Hepsi hesap değişince gider (Depo::hesapVerisiniSil).
// Hiçbir günlüğe özel anahtar, token ya da plan içeriği yazılmaz.

#include "cekirdek/depo/Depo.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/plan/PlanDosyasi.h"

#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class Kulliyat;

// Takip sunucusunun okuyucu uçları. Her çağrı SunucuHatasi/AgHatasi fırlatabilir; yanıt gelen kutusudur (inbox).
class PlanSunucusu {
public:
    virtual ~PlanSunucusu() = default;
    virtual QJsonObject gelenKutusu() = 0;                    // GET v1/inbox
    virtual QJsonObject plan(const QString& planId) = 0;      // GET v1/plans/<planId>
    // POST v1/report {reportData, liveData?, notesBox?} (ForestServerClient.report; masaüstü Orman Task 13). liveData
    // yoksa sunucu bu cihazın son canlı durumunu korur; notesBox yoksa bu cihazın saklı not kutusunu SİLER.
    virtual QJsonObject rapor(const QJsonObject& reportData, const std::optional<QJsonObject>& liveData,
                              const std::optional<QString>& notesBox) = 0;
    // POST v1/status {liveData} (ForestServerClient.status).
    virtual QJsonObject durum(const QJsonObject& liveData) = 0;
    // POST v1/sunum-izni {acik, surum, ad} → {sunumIzni, ad?}; kapatırken yalnız {acik: false}. Yanıt gelen kutusu değildir.
    virtual QJsonObject sunumIzni(bool acik, const QString& ad) = 0;
};

// JsonIstemcisi üstünde (eşzamanlı; veri iş parçacığında). Bearer token.
class HttpPlanSunucusu : public PlanSunucusu {
public:
    HttpPlanSunucusu(QUrl sunucu, QString token, int zamanAsimiMs = 30000, AgIptali iptal = {});
    ~HttpPlanSunucusu() override;
    QJsonObject gelenKutusu() override;
    QJsonObject plan(const QString& planId) override;
    QJsonObject rapor(const QJsonObject& reportData, const std::optional<QJsonObject>& liveData,
                      const std::optional<QString>& notesBox) override;
    QJsonObject durum(const QJsonObject& liveData) override;
    QJsonObject sunumIzni(bool acik, const QString& ad) override;

private:
    JsonIstemcisi istemci_;
    const QString token_;
};

enum class PlanSonucu {
    Tamam,              // liste tam uygulandı, saklı planlar değişti
    Degismedi,          // liste tam uygulandı, plan değişmedi
    ListeYok,           // planManifest yok / açılmadı / imzasız / ayrıştırılamadı: hiçbir şey değişmedi
    Eski,               // liste saklı plan.liste_zamani'ndan eski: hiçbir şey değişmedi
    Eksik,              // en az bir plan alınamadı: alınanlar ve liste zamanı yazıldı, hiçbir şey silinmedi
    KimlikReddedildi,   // 401: hiçbir şey yazılmadı
    Tekrar,             // gelen kutusuna ulaşılamadı ya da yazılamadı: hiçbir şey değişmedi
};

namespace plan_durum {
inline const QString ONEK = QStringLiteral("plan."), LISTE_ZAMANI = QStringLiteral("plan.liste_zamani"),
                     BILINEN = QStringLiteral("plan.bilinen"), KITAP_ONEKI = QStringLiteral("plan.kitap."),
                     SON_DENEME = QStringLiteral("plan.son_deneme"), LISTE_ONAYI = QStringLiteral("plan.liste_onayi"),
                     ORMAN_BASLANGICI = QStringLiteral("plan.orman_baslangici");
}

class PlanAlici {   // veri iş parçacığı
public:
    using BolumUzunlugu = std::function<std::optional<int>(const QString& kitap, int bolum)>;
    PlanAlici(Depo& depo, QByteArray yoneticiNoktasi, BolumUzunlugu bolumUzunlugu);
    // Global Constraints › Plan alma; ağ çağrıları Depo işlemi dışında; yazımlar tek işlemde. ozelDer: okuyucunun
    // PKCS#8 DER özel anahtarı (yalnız bu çağrı boyunca kullanılır, saklanmaz). simdi: çağrının başladığı an (liste onayı).
    [[nodiscard]] PlanSonucu yenile(PlanSunucusu& sunucu, const QString& kullanici, const QByteArray& ozelDer, qint64 simdi);
    // Son yenile'nin aldığı gelen kutusu (GET v1/inbox; Takip'in profili de burada: HesapDeposu::profilUygula).
    // Alınamadıysa boş.
    const QJsonObject& gelenKutusu() const { return gelen_; }
    // Saklı planlar başlığa göre (QCollator tr; eşitse kitap kimliği). Bozuk saklı plan atlanır. SQL hatasında
    // DepoHatasi.
    static QList<OkumaPlani> planlar(const Depo& depo);

private:
    Depo& depo_;
    const QByteArray yonetici_;
    const BolumUzunlugu bolumUzunlugu_;
    QJsonObject gelen_;
};

// Kulliyat'tan bölüm metni uzunluğu (Android corpus.chapter(book, i).text.length: UTF-16 birimi). Kitap ya da bölüm
// yoksa, külliyat okunamazsa nullopt. Sonuçlar bu işlevin kopyaları arasında paylaşılan önbellekte tutulur
// (iş parçacığı güvenli).
PlanAlici::BolumUzunlugu kulliyatBolumUzunlugu(std::shared_ptr<const Kulliyat> kulliyat);

struct GunOzeti {
    double buyume = 0;   // plan_gunu_ozeti.growth
    bool tamam = false;  // plan_gunu_ozeti.complete
    bool operator==(const GunOzeti&) const = default;
};

struct PlanVerisi {
    QList<OkumaPlani> planlar;                 // PlanAlici::planlar
    QHash<QDate, GunOzeti> gunOzetleri;        // plan_gunu_ozeti (anahtar yyyy-MM-dd; silinenler yok)
    QHash<QDate, qint64> okumaSureleri;        // okuma_kaydi (bookId:yyyy-MM-dd:cihaz), bütün kitaplar ve cihazlar
    QHash<QDate, bool> ormanGunleri;           // orman_gunu (ormanGunleriOku; masaüstü Orman Task 12: Orman ekranı)
    bool operator==(const PlanVerisi&) const = default;
};

// Depodan plan verisi (veri iş parçacığında). SQL hatasında DepoHatasi.
PlanVerisi planVerisiKur(const Depo& depo);

} // namespace kelam

Q_DECLARE_METATYPE(kelam::PlanVerisi)
