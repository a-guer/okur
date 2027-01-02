#pragma once

// Grupla paylaşılan eklenmiş kitapların geçici kopyaları. Kişilerin `kitaplarim` kayıtlarındaki kitaplar sırayla
// sunucuya sorulur (/v1/sunum/kitap/<u-id>/paket yalnız paylaşılan kitapta 200): paylaşılan, Okur'un doğrulamalı
// indirmesiyle (paketIndir) silinebilir köke iner ve denetlenir; paylaşılmayanın hiçbir dosyası istenmez, notları ve
// kelimeleri listelerde alıntısıyla kalır.
//
// Silinme: paylaşım kalkınca (yeniden sorulunca 404), kitabı bilen kişi kalmayınca, durdurulunca, uygulama açılırken ve
// kapanırken. Kök yalnız kendi koyduğu işaretle (ISARET) tanınan klasördür: işaretsiz dolu bir klasöre hiç dokunulmaz,
// orada servis çalışmaz (Okur'un kitap klasörü yanlışlıkla verilse de silinemez).
//
// Ağ ve disk kendi iş parçacığındadır ("kelam-sunum-paket"); sinyaller GUI'de.

#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/kitaplarim/KitapSunucusu.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QThread>
#include <QUrl>

#include <memory>

namespace kelam {
class Kulliyat;
}

namespace kelam::sunum {

struct PaylasilanKitap {
    enum class Durum {
        Soruluyor,       // paylaşılıyor mu, daha bilinmiyor
        Paylasilmamis,   // yalnız kaydı var: açılmaz
        Indiriliyor,
        Hazir,           // kökte, ortakKulliyat() ile açılır
        Hata,            // sonra yeniden denenir
    };
    KitaplarimKaydi kayit;
    Durum durum = Durum::Soruluyor;
    double oran = 0;     // Indiriliyor
};

struct PaketSureleri {
    int yoklamaMs = 30'000;          // inmiş kitap hâlâ paylaşılıyor mu
    int paylasilmamisMs = 60'000;    // paylaşılmayan ya da inemeyen yeniden sorulur
    int zamanAsimiMs = 30'000;
};

// Sunum anahtarıyla salt okunur paket uçları.
class SunumPaketKaynagi : public PaketKaynagi {
public:
    SunumPaketKaynagi(const QUrl& sunucu, QString anahtar, int zamanAsimiMs, AgIptali iptal);
    PaketManifesti paket(QString kitap) override;
    QByteArray dosyaParcasi(QString kitap, QString yol, qint64 ofset) override;

private:
    JsonIstemcisi istemci_;
    const QString anahtar_;
};

class GrupPaketleri : public QObject {
    Q_OBJECT

public:
    static inline const QString ISARET = QStringLiteral(".sunum-gecici");

    // kulliyat, kökü Kitaplarım kökü olarak okuyan külliyattır.
    GrupPaketleri(QString kok, std::shared_ptr<const Kulliyat> kulliyat, PaketSureleri sureler = {}, QObject* ebeveyn = nullptr);
    ~GrupPaketleri() override;   // iş parçacığını bitirir, kökü siler

    void baslat(const QUrl& sunucu, const QString& anahtar);
    void durdur();   // bütün kopyalar silinir
    // Kişilerin eklediği kitaplar (kimlik başına bir kayıt). Listeden çıkanın kopyası silinir.
    void istenenler(const QList<KitaplarimKaydi>& kayitlar);

    QList<PaylasilanKitap> kitaplar() const;   // başlığa göre
    std::optional<PaylasilanKitap> kitap(const QString& kimlik) const;

signals:
    void degisti(const QString& kimlik);         // listedeki durumu
    void paketDegisti(const QString& kimlik);    // kökteki kopya geldi, yenilendi ya da kalktı

private:
    struct Ortak;
    class Isci;
    void durumGeldi(quint64 nesil, const QString& kimlik, PaylasilanKitap::Durum durum, double oran, bool paket);

    std::shared_ptr<Ortak> ortak_;
    QHash<QString, PaylasilanKitap> kitaplar_;
    QThread is_;
    Isci* isci_ = nullptr;
};

} // namespace kelam::sunum
