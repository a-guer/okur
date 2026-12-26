#pragma once

// GUI tarafındaki eşitleme zamanlaması (Android EsitlemeZamanlayici'nın masaüstü karşılığı). Yalnız istek üretir
// (esitle(neden) sinyali); döngüyü VeriVekili::esitle veri iş parçacığına kuyruklar ve orada en çok bir bekleyen
// istek tutar (birleşir): zamanlayıcı ne kadar sık isterse istesin döngüler üst üste binmez ve birikmez.
//
// Kurallar: açılışta bir döngü; her 30 sn bir (giden boş olsa da: pull telefondaki konumu getirir); giden değişince
// 3 sn sessizlikten sonra; kitap kapanınca; ağ geri gelince. Herhangi bir istekten sonra 30 sn'lik sayaç yeniden
// başlar. Ağ yokken (QNetworkInformation: Disconnected) periyodik ve ertelenen istekler bekler, ağ gelince tek
// istek gider. Çıkıştaki son döngü VeriVekili::durdur'dadır (en çok 2 sn).
//
// Sanal saat kipi (sınamalar): saat verilirse QTimer ve QNetworkInformation kurulmaz; denetle() elle çağrılır.

#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <optional>

namespace kelam {

class EsitlemeZamanlayici : public QObject {
    Q_OBJECT
public:
    static constexpr int ARALIK_MS = 30000, ERTELEME_MS = 3000;

    explicit EsitlemeZamanlayici(QObject* ebeveyn = nullptr);
    explicit EsitlemeZamanlayici(std::function<qint64()> saat, bool zamanlayiciKur = false, QObject* ebeveyn = nullptr);

    void baslat();   // açılış isteği; gerçek kipte ağ durumuna bağlanır
    void durdur();   // bundan sonra istek üretilmez
    void gidenDegisti();
    void kitapKapandi();
    void agDurumu(bool cevrimici);
    // Vadesi gelen istekleri üretir (gerçek kipte QTimer çağırır).
    void denetle();
    int kalanMs() const { return zamanlayici_.isActive() ? zamanlayici_.remainingTime() : -1; }   // -1: kurulu değil

signals:
    void esitle(const QString& neden);

private:
    void iste(const QString& neden);
    void kur();
    qint64 simdi() const;

    std::function<qint64()> saat_;
    bool sanal_ = false;
    QTimer zamanlayici_;
    bool calisiyor_ = false;
    bool cevrimici_ = true;
    qint64 sonrakiPeriyodik_ = 0;
    std::optional<qint64> erteleme_;
};

} // namespace kelam
