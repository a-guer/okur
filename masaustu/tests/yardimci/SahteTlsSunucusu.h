#pragma once

// Sınamalar için en yalın HTTPS (HTTP/1.1, TLS) sunucusu: 127.0.0.1'de rastgele bir kapıda, AYRI bir iş parçacığında
// dinler (sınanan istemci çağıran iş parçacığını bloklasa da yanıt verir). Sertifika tests/veri/baglanti altındaki
// yalnız-sınama yaprağıdır (varsayılan ornek-test.crt: ornek.test ve *.ornek.test; anahtar ornek-test-anahtar.der). Her istek kaydedilir ve
// isleyici'nin yanıtıyla, Connection: close ile karşılanır (her istek ayrı bağlantı). Gerçek internete gitmez.
//
// Yanit::yanitsiz → bağlantı açık kalır, hiçbir şey yazılmaz. gecikmeMs → yanıt o kadar sonra yazılır. parcali →
// Content-Length'siz, chunked gövde. akisBayt >= 0 → govde yerine akisBayt kadar 'a' chunked olarak, istemci okudukça
// 16 KiB'lık parçalarla yazılır (yazilanAkis sayar; akisBasi verilirse akış onunla başlar). Content-Type kendiliğinden eklenmez: basliklar'da verilir.

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QMutex>
#include <QPair>
#include <QString>

#include <atomic>
#include <functional>

class QThread;

namespace kelam::sinama {

class SahteTlsSunucusu {
public:
    struct Istek {
        QByteArray yontem, yol;                    // yol sorgu dizesiyle
        QByteArray surum;                          // "HTTP/1.1"
        QHash<QByteArray, QByteArray> basliklar;   // ad küçük harfli
    };
    struct Yanit {
        int durum = 200;
        QByteArray govde;
        QList<QPair<QByteArray, QByteArray>> basliklar = {};
        bool yanitsiz = false;
        int gecikmeMs = 0;
        bool parcali = false;
        qint64 akisBayt = -1;
        QByteArray akisBasi;   // akışın ilk baytları (ör. PNG imzası); akisBayt'a dahil
        qint64 kopmaBayt = -1;  // >= 0: Content-Length tam yazılır, gövdenin yalnız bu kadarı gider, bağlantı kapanır
        bool bozukParca = false;  // chunked gövdenin ilk parçasından sonra bozuk boy satırı ve kapanış
    };
    using Isleyici = std::function<Yanit(const Istek&)>;

    // sertifika: tests/veri/baglanti altındaki PEM sertifika adı (anahtar her zaman ornek-test-anahtar.der).
    // dinle: 127.0.0.1 (varsayılan) ya da ::1 (IPv6 yolu); dinlenemezse kapi() 0'dır.
    explicit SahteTlsSunucusu(Isleyici isleyici, const QString& sertifika = QStringLiteral("ornek-test.crt"),
                              const QHostAddress& dinle = QHostAddress(QHostAddress::LocalHost));
    ~SahteTlsSunucusu();
    SahteTlsSunucusu(const SahteTlsSunucusu&) = delete;
    SahteTlsSunucusu& operator=(const SahteTlsSunucusu&) = delete;

    quint16 kapi() const { return kapi_; }
    QList<Istek> istekler() const;   // kopya, iş parçacığı güvenli
    int baglantiSayisi() const { return baglanti_.load(); }   // kabul edilen TCP bağlantıları
    int enCokEszamanli() const { return enCok_.load(); }       // aynı anda yanıt bekleyen en çok istek
    qint64 yazilanAkis() const { return akis_.load(); }        // akış gövdelerinden sokete verilen bayt

    static QString veriYolu(const QString& ad);   // tests/veri/baglanti/<ad>

    // Sunucu iş parçacığında çağrılır.
    void kaydet(const Istek& istek);
    Yanit isle(const Istek& istek) { return isleyici_(istek); }
    void baglantiGeldi() { ++baglanti_; }
    void istekBasladi();
    void istekBitti() { --suren_; }
    void akisYazildi(qint64 n) { akis_ += n; }

    // true: TLS el sıkışması yapılmaz, bağlantıya düz metin yazılıp kapatılır (sertifika dışı TLS hatası).
    void tlsiKapat(bool kapali) { duzMetin_ = kapali; }
    bool duzMetin() const { return duzMetin_.load(); }

private:
    Isleyici isleyici_;
    QThread* is_ = nullptr;
    quint16 kapi_ = 0;
    mutable QMutex kilit_;
    QList<Istek> istekler_;
    std::atomic<int> baglanti_{0}, suren_{0}, enCok_{0};
    std::atomic<qint64> akis_{0};
    std::atomic<bool> duzMetin_{false};
};

} // namespace kelam::sinama
