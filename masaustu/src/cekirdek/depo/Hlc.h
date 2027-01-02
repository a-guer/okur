#pragma once

// Melez mantıksal saat (Android esitleme/Hlc.kt'nin birebir aktarımı): "<ms 13 hane>-<sayaç 4 hane>-<cihaz>".
// Dize olarak karşılaştırılır; dize sırası (ms, sayaç, cihaz) sırasıdır. Cihaz kurulum kimliğidir
// (durum.cihaz.kurulum, 32 küçük onaltılık).
//
// Yerel olay: l' = max(l, fiziksel); l değişmediyse sayaç bir artar, değiştiyse sıfırlanır. Sayaç 9999'u
// aşarsa saat bir ms ileri alınır. gozlem() uzak bir damgayı görünce saati onun ms'sine çeker; böylece
// sonraki yerel damga gözlenen bütün damgalardan büyük olur. Desene uymayan uzak damga yok sayılır.
//
// İş parçacığı güvenli (Android @Synchronized karşılığı); yine de olağan kullanım veri iş parçacığındadır.

#include <QMutex>
#include <QRegularExpression>
#include <QString>

#include <functional>

namespace kelam {

class Hlc {
public:
    // son: kalıcı saklanan Hlc::son() (durum.hlc.son); desene uymazsa saat sıfırdan başlar.
    Hlc(QString cihaz, std::function<qint64()> saat, const QString& son = {});

    QString damga();                      // damga(saat())
    QString damga(qint64 fizikselMs);
    void gozlem(const QString& uzak);
    // Son verilen ya da gözlenen konumun damgası (bu cihazın kimliğiyle).
    QString son() const;
    // Bu cihazın kimliği (kurulum kimliği); değişmez.
    const QString& cihaz() const { return cihaz_; }

    // Sunucunun HLC_PATTERN'i (re.ASCII + fullmatch): ^([0-9]{13})-([0-9]{4})-([A-Za-z0-9_-]{1,64})\z.
    // \d yerine [0-9] ve $ yerine \z: Qt'nin PCRE2'si UCP ile çalışır ve $ sondaki satır sonunu kabul eder.
    static const QRegularExpression& desen();
    static QString bicim(qint64 ms, int sayac, const QString& cihaz);
    // Var olan bir kaydın kendi zaman damgasından HLC (döküm): sayaç 0, negatif ms 0 sayılır.
    static QString eski(qint64 ms, const QString& cihaz);
    // HLC'nin ms kısmı. Girdi desene uymalı (denetlenmez; uymayan dize 0 ya da yanlış sayı verir).
    static qint64 ms(const QString& hlc);
    // HLC'nin cihaz kısmı (kimlikte "-" olabilir).
    static QString cihazi(const QString& hlc) { return hlc.section(QLatin1Char('-'), 2); }

private:
    void ilerlet();

    static constexpr int SAYAC_SINIRI = 9999;

    const QString cihaz_;
    const std::function<qint64()> saat_;
    mutable QMutex kilit_;
    qint64 l_ = 0;
    int sayac_ = 0;
};

} // namespace kelam
