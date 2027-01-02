#pragma once

// Sunum anahtarıyla okunan kişi uçları (server/sunum.py): izin vermiş okurların listesi ve birinin kayıtlarının bir
// sayfası. Çağrılar eşzamanlıdır, yalnız iş parçacığında yapılır (SunumIscisi). Hatanın türü yanıtın anlamıdır; iletide
// ad, kimlik ya da anahtar yoktur.

#include "cekirdek/esitleme/EsitlemeSunucusu.h"

#include <QList>
#include <QMetaType>
#include <QString>
#include <QUrl>

#include <stdexcept>

namespace kelam::sunum {

struct Okur {
    QString id;           // "o" + 24 onaltılık hane; sunucunun tuzlu özeti
    QString ad;           // tek satır, boş olmaz
    qint64 verildi = 0, epoch = 0;   // biri değişince elde tutulan veri atılır, baştan çekilir
    qint64 seq = 0;       // okurun son kaydının sırası
    bool ayniIzin(const Okur& o) const { return id == o.id && verildi == o.verildi && epoch == o.epoch; }
    bool operator==(const Okur&) const = default;
};

class SunumHatasi : public std::runtime_error {
public:
    enum class Tur {
        AnahtarGecersiz,   // 401
        IzinYok,           // 403 (kayıtlar): kişi sunumda görünmüyor
        UcYok,             // 404: sunucu bu uçları bilmiyor
        CokIstek,          // 429
        Ulasilamadi,       // ağ, zaman aşımı, 5xx, anlaşılmayan yanıt
    };
    explicit SunumHatasi(Tur t);
    Tur tur;
};

class SunumIstemcisi {
public:
    SunumIstemcisi(const QUrl& sunucu, QString anahtar, int zamanAsimiMs, AgIptali iptal);

    // İzni önce veren önce. Kimliği tanınmayan satır atlanır (adres parçası olacak).
    QList<Okur> okurlar();
    CekYaniti kayitlar(const QString& id, qint64 since, int limit);

private:
    QJsonObject al(const QString& yol, qint64 enCokBayt);
    JsonIstemcisi istemci_;
    const QString anahtar_;
};

} // namespace kelam::sunum

Q_DECLARE_METATYPE(kelam::sunum::Okur)
Q_DECLARE_METATYPE(kelam::sunum::SunumHatasi::Tur)
