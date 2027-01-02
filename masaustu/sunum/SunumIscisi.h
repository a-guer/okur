#pragma once

// Kişi verisinin iş parçacığı ("kelam-sunum"): listeyi yoklar, seçili kişilerin kayıtlarını artımlı ve sırayla çeker, her
// kişinin özetini kurar. Olay döngüsünün her adımında tek istek yapılır; liste zamanı gelince kayıt çekmenin önüne geçer:
// uzun bir ilk çekme sırasında da izni kalkan kişi en geç bir yoklama içinde düşer.
//
// Atma kuralı: kişi listeden düşünce, izni (verildi) ya da epoch'u değişince, sırası geri gidince ya da kayıt ucu 403
// verince verisi o anda atılır. 401'de bütün kişilerinki atılır ve yoklama durur (yanlış anahtarla yinelemek sunucunun
// kilidini doldururdu); yeniden baslat gerekir. Öbür hatalarda veri durur: ne zaman gizleneceği SunumVerisi'nin işidir.
//
// Bütün yöntemler kendi iş parçacığında çağrılır. nesil: baslat'ın numarası; sinyaller onu taşır, eskisinin sinyali
// sayılmaz. `gecerliNesil` değişince süren istek hemen kesilir.

#include "sunum/KisiVerisi.h"
#include "sunum/SunumIstemcisi.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <atomic>
#include <memory>

namespace kelam::sunum {

struct SunumSureleri {
    int yoklamaMs = 5'000;
    int cokIstekMs = 30'000;     // 429'dan sonra bekleme
    int zamanAsimiMs = 15'000;   // isteğin veri akmadan geçirebileceği süre
    int gizlemeMs = 60'000;      // son başarılı listeden sonra kişi verisi en çok bu kadar görünür
    int sayfa = 1'000;           // bir sayfadaki kayıt
};

class SunumIscisi : public QObject {
    Q_OBJECT

public:
    SunumIscisi(SunumSureleri sureler, std::shared_ptr<const std::atomic<quint64>> gecerliNesil);
    ~SunumIscisi() override;

    void baslat(quint64 nesil, const QUrl& sunucu, const QString& anahtar);
    void durdur();   // bütün veriler atılır
    void secilenler(const QStringList& kimlikler);
    void hemenYokla();

signals:
    void listeGeldi(quint64 nesil, const QList<kelam::sunum::Okur>& okurlar);
    void hataOldu(quint64 nesil, kelam::sunum::SunumHatasi::Tur tur);
    // izin: verinin çekildiği iznin satırı (verildi, epoch).
    void kisiGeldi(quint64 nesil, const kelam::sunum::Okur& izin, const kelam::sunum::KisiOzetiP& ozet);
    void kisiAtildi(quint64 nesil, const QString& id);

private:
    struct Kisi {
        Okur okur;
        std::unique_ptr<KisiKayitlari> kayitlar;
        qint64 imlec = 0;
        qint64 bekle = 0;       // bu ana dek (saat_) çekilmez
        bool tamam = false;     // en az bir kez sonuna dek çekildi
        bool degisti = false;   // son özetten beri kayıt geldi
    };

    bool eski() const { return gecerliNesil_->load(std::memory_order_relaxed) != nesil_; }
    void adim();
    void kur(int ms) { zaman_.start(std::max(0, ms)); }
    void listeCek();
    Kisi* siradaki(qint64 simdi);
    void sayfaCek(Kisi& k);
    void at(Kisi& k);

    const SunumSureleri sureler_;
    const std::shared_ptr<const std::atomic<quint64>> gecerliNesil_;
    quint64 nesil_ = 0;
    std::unique_ptr<SunumIstemcisi> istemci_;
    QHash<QString, Kisi*> kisiler_;   // listede olanlar
    QStringList secili_;
    QTimer zaman_{this};
    QElapsedTimer saat_;
    qint64 listeVakti_ = 0;
    bool listeTaze_ = false;   // son istek başarılı: kayıt çekilebilir
};

} // namespace kelam::sunum
