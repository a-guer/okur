#pragma once

// Bellek içi Plan 1 eşitleme sunucusu (server/forest_server.py kuralları; Android SahteEsitlemeSunucusu.kt):
// HLC dize karşılaştırması; eşit HLC kabul + mevcut seq; küçük HLC ret + kazanan; her kabul yeni seq; epoch; cihaz
// (token) başına onay (onaysız 403 sync_consent_required); ret → bütün kayıtlar/bloblar silinir, epoch+1, bütün
// onaylar 0; değişiklik denetimi index'le (paket::yerelDenetim + reddet kancası); govdeSiniri → 413
// body_too_large; kotaDolu → 413 sync_quota; destekYok → her çağrı 404 not_found; sonrakiHata(uc, hata) bir kez;
// gonderIcinde kancası; çağrı günlüğü (uç adı ve çağıran iş parçacığı). İş parçacığı güvenli.

#include "cekirdek/esitleme/EsitlemeSunucusu.h"

#include <QHash>
#include <QMutex>
#include <QSet>
#include <QStringList>

#include <functional>
#include <memory>

class QThread;

namespace kelam::sinama {

class SahteEsitlemeSunucusu {
public:
    struct Kayit {
        std::optional<QJsonObject> doc;
        QString hlc;
        bool silindi = false;
        qint64 seq = 0;
        bool bozuk = false;   // belge nesne değil (pull'da doc boş, silinmemiş)
    };

    explicit SahteEsitlemeSunucusu(std::function<qint64()> saat);

    // Her cihazın kendi istemcisi (token = cihaz).
    std::unique_ptr<EsitlemeSunucusu> istemci(const QString& token);

    // "Telefon" kısayolu: denetimsiz doğrudan yazım (yeni seq).
    void telefonYazar(const QString& ns, const QString& key, const std::optional<QJsonObject>& doc, const QString& hlc);
    void bozukKayitEkle(const QString& ns, const QString& key, const QString& hlc);
    std::optional<Kayit> kayit(const QString& ns, const QString& key) const;
    QHash<QPair<QString, QString>, Kayit> kayitlar() const;
    void onayKaldir(const QString& token);       // epoch değişmeden (ör. cihaz satırı yenilendi)
    void bosalt();                               // kayıt/blob silinir, epoch+1; onaylar kalır
    void onayVer(const QString& token);
    void unut(const QString& ns, const QString& key);   // yedekten dönüş: kayıt yok olur, epoch aynı kalır

    // Ayarlar (çağrılardan önce verilir; kilitle korunur).
    void blobKoyDogrudan(const QString& sha, const QByteArray& veri);
    QHash<QString, QByteArray> bloblar() const;
    qint64 epoch() const;

    struct Ayar {
        bool destekYok = false;
        bool agYok = false;
        bool kotaDolu = false;
        qsizetype govdeSiniri = 6 * 1024 * 1024;
        int sayfaSiniri = 1000;
        QSet<QString> yetkisizUclar;                                      // 401
        QSet<QString> yetkisizTokenlar;                                   // bu cihazların her çağrısı 401
        std::function<std::optional<QString>(const GidenDegisiklik&)> reddet;   // bad_* kodu
        std::function<void(const QList<GidenDegisiklik>&)> gonderIcinde;
        std::function<void()> cekIcinde;                                  // pull işlenmeden önce (kilitsiz)
        bool inboxEpochYok = false;                                       // /v1/inbox syncEpoch'suz (eski sunucu)
    };
    void ayarla(const std::function<void(Ayar&)>& f);
    void sonrakiHata(const QString& uc, const SunucuHatasi& hata);

    QStringList cagrilar() const;                       // "token:uc" (blob uçlarında ":sha")
    QList<QThread*> cagiranIsParcaciklari() const;
    QList<QList<GidenDegisiklik>> gonderilenler() const;   // kabul edilen push paketleri

private:
    class Istemci;
    void uc(const QString& token, const QString& ad, const QString& ek = {});
    void onayli(const QString& token) const;

    std::function<qint64()> saat_;
    mutable QMutex kilit_;
    Ayar ayar_;
    QHash<QPair<QString, QString>, Kayit> kayitlar_;
    QHash<QString, QByteArray> bloblar_;
    QHash<QString, int> onaylar_;
    QHash<QString, SunucuHatasi> sonrakiHatalar_;
    qint64 seq_ = 0;
    qint64 epoch_ = 1;
    QStringList cagrilar_;
    QList<QThread*> isParcaciklari_;
    QList<QList<GidenDegisiklik>> gonderilenler_;
};

} // namespace kelam::sinama
