#pragma once

// Plan ekranının denetleyicisi (QML PlanDenetleyici). VeriVekili'nin plan verisinden ve plan kitaplarının `kitap`
// durumlarından PlanGorunumu'nu (cekirdek/plan/PlanHesabi) kurar. Hesap (külliyattan sayfa bilgisi dahil) QtConcurrent
// havuzunda; GUI iş parçacığında külliyat okunmaz. Her tetikte nesil artar, yalnız son isteğin sonucu yazılır.
//
// Tetikler: planVerisiDegisti, kitapDurumlariYenilendi, hazirDegisti, plan kitaplarından birinin kitapDurumuDegisti'si
// (başka kitap hesap tetiklemez) ve tik(): okuma günü (19:00 devri) ya da takvim günü son hesaptakinden farklıysa.
// Yalnız görünürken hesaplanır: Plan ekranı StackView'da okuyucunun altında yaşar, gizliyken tetik yalnız kirli
// işaretler (plan kitabında her sayfa çevirişi havuz + külliyat hesabı yapmasın). Kurulum hesaplamaz (kirli başlar).
// etkin(true): planlariYenile(), kirliyse tek hesap (değilse tik: gizliyken geçen gün değişimi) ve 60 sn'lik tik
// (Android ReadingPlanViewModel'in dakikalık saati); etkin(false) tiki durdurur. Her hesap gün kaydını da ister
// (VeriVekili::ormanGunleriniKaydet; masaüstü Orman Task 11).

#include "cekirdek/plan/PlanHesabi.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>

namespace kelam {

class Kulliyat;
class VeriVekili;

class PlanDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool hazir READ hazir NOTIFY degisti)   // veri hazırken en az bir hesap yazıldı
    Q_PROPERTY(QString baslik READ baslik NOTIFY degisti)
    Q_PROPERTY(bool planVar READ planVar NOTIFY degisti)
    Q_PROPERTY(bool basla READ basla NOTIFY degisti)
    // {kitapSatiri, aralikSatiri, bitisSatiri, halkaYazisi, halka}
    Q_PROPERTY(QVariantMap hedef READ hedef NOTIFY degisti)
    // Pzt–Paz: [{ad, yukseklik, dolu, opaklik}]
    Q_PROPERTY(QVariantList hafta READ hafta NOTIFY degisti)
    Q_PROPERTY(int seri READ seri NOTIFY degisti)
    Q_PROPERTY(QString seriSatiri READ seriSatiri NOTIFY degisti)
    // [{ad, yuzde, tempo, geride}]
    Q_PROPERTY(QVariantList kitaplar READ kitaplar NOTIFY degisti)

public:
    static constexpr int TIK_MS = 60'000;

    explicit PlanDenetleyici(QObject* ebeveyn = nullptr);   // VeriVekili::ornek(), ortakKulliyat(), duvar saati
    PlanDenetleyici(VeriVekili* veri, std::shared_ptr<const Kulliyat> kulliyat, std::function<QDateTime()> saat,
                    QObject* ebeveyn = nullptr);
    ~PlanDenetleyici() override;

    bool hazir() const { return hazir_; }
    QString baslik() const { return g_.baslik; }
    bool planVar() const { return g_.planVar; }
    bool basla() const { return g_.basla; }
    QVariantMap hedef() const;
    QVariantList hafta() const;
    int seri() const { return g_.seri; }
    QString seriSatiri() const { return g_.seriSatiri; }
    QVariantList kitaplar() const;
    const PlanGorunumu& gorunum() const { return g_; }

    Q_INVOKABLE void etkin(bool gorunur);
    Q_INVOKABLE QString baslaKitabi() const { return g_.baslaKitap; }
    void tik();
    Q_INVOKABLE bool tikEtkin() const { return tikSaati_.isActive(); }   // sınamalar: dakika saati çalışıyor mu

signals:
    void degisti();

private:
    void tetikle();   // görünürse hesapla, değilse kirli işaretle
    void hesapla();

    QPointer<VeriVekili> veri_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    std::function<QDateTime()> saat_;
    QTimer tikSaati_;
    PlanGorunumu g_;
    bool hazir_ = false;
    bool gorunur_ = false;
    bool kirli_ = true;
    quint64 nesil_ = 0;
    QDate sonOkumaGunu_, sonTakvimGunu_;   // son hesap isteğinin günleri (tik bunlarla karşılaştırır)
};

} // namespace kelam
