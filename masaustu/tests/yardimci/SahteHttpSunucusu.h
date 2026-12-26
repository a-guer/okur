#pragma once

// Sınamalar için en yalın HTTP/1.1 sunucusu: 127.0.0.1'de rastgele bir kapıda, AYRI bir iş parçacığında
// (QTcpServer) dinler; böylece sınanan istemci çağıran iş parçacığını bloklasa da sunucu yanıt verir. Her istek
// (yöntem, yol, küçük harfli başlıklar, gövde) kaydedilir ve isleyici'nin yanıtıyla (Connection: close)
// karşılanır. Yanit::yanitsiz → bağlantı açık kalır, hiçbir şey yazılmaz (zaman aşımı sınaması); Yanit::kopar →
// istek okunduktan sonra bağlantı yanıtsız kapanır (kopan bağlantı sınaması); Yanit::gecikmeMs > 0 → yanıt o kadar
// sonra yazılır (sunucu iş parçacığı beklemez: arada gelen başka istekler hemen yanıtlanır).

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QPair>
#include <QUrl>

#include <functional>

class QThread;

namespace kelam::sinama {

class SahteHttpSunucusu {
public:
    struct Istek {
        QByteArray yontem, yol;                       // yol sorgu dizesiyle: "/v1/sync/pull?since=0&limit=1000"
        QHash<QByteArray, QByteArray> basliklar;      // ad küçük harfli
        QByteArray govde;
    };
    struct Yanit {
        int durum = 200;
        QByteArray govde = "{}";
        bool yanitsiz = false;
        bool kopar = false;
        int gecikmeMs = 0;
        QList<QPair<QByteArray, QByteArray>> basliklar = {};   // ek yanıt başlıkları (ör. Location)
    };
    using Isleyici = std::function<Yanit(const Istek&)>;

    explicit SahteHttpSunucusu(Isleyici isleyici);
    ~SahteHttpSunucusu();
    SahteHttpSunucusu(const SahteHttpSunucusu&) = delete;
    SahteHttpSunucusu& operator=(const SahteHttpSunucusu&) = delete;

    QUrl adres() const;              // "http://127.0.0.1:<kapı>/"
    QList<Istek> istekler() const;   // kopya, iş parçacığı güvenli

    // Sunucu iş parçacığında çağrılır.
    void kaydet(const Istek& istek);
    Yanit isle(const Istek& istek) { return isleyici_(istek); }

private:
    Isleyici isleyici_;
    QThread* is_ = nullptr;
    quint16 kapi_ = 0;
    mutable QMutex kilit_;
    QList<Istek> istekler_;
};

} // namespace kelam::sinama
