#pragma once

// Orman ekranının denetleyicisi (QML OrmanDenetleyici; masaüstü Orman Task 12). Android ReadingPlanViewModel.forestState
// + NatureForestMemo karşılığı: kayıtlı orman günlerinden (VeriVekili::planVerisi().ormanGunleri) ve bugünün plan
// hâlinden (kendi PlanDenetleyici'si: okuma günü, atama, büyüme, tamam) ormanı büyütür; bugünün adasını, haritayı ve
// bugünün fidanını kurar.
//
// Girdi (GUI iş parçacığında, ucuz): hazır (VeriVekili::ormanHazir: eşitleme açık ve ilk tam çekme bitti), ağaçlar
// (ormanAgaclari: okuma gününden önceki kayıtlı günler), okuma günü, bugün ataması, büyüme, tamam (planınki VEYA
// okuma günü kayıtlı true; Android todayComplete). Hazır değilken ağaç ve bugünün ağacı yoktur: sahne ilk gündür (okuma
// gününden tohumlanan, ağaçsız ilk ada; ekran onu "Eşitleme kapalı" kartının arkasında süs olarak gösterir).
//
// Hesap tüm denetleyicilerin paylaştığı tek iş parçacıklı bir havuzda (QtConcurrent): ilk aşama adayı ve fidanı (ve
// sayıları), ikinci aşama haritayı kurar; böylece büyük geçmişte de ada hemen gelir. Her istek nesli artırır; eski
// neslin sonucu yazılmaz, sıradaki eski iş başlarken (ve orman büyüdükten sonra) neslin eskidiğini görüp hesabı bırakır.
// Orman (DogaOrmani) denetleyicinin önbelleğinde kalır (iş parçacığı güvenli değil): önbelleği yalnız havuzdaki işler,
// önbelleğin kilidini tutarak kullanır; ağaçlar (ve boşken ilk gün) değişmedikçe yeniden büyütülmez, yalnız bugünün
// büyümesi değişince sahneler aynı ormandan kurulur. Girdi bir önceki istekle aynıysa hiç istek yapılmaz.
//
// Kapanış GUI iş parçacığını bekletmez (Review Important 1): yıkıcı yalnız nesli KAPANDI yapar. İşler `this` değil
// yalnız paylaşılan önbelleği ve nesli tutar; süren iş biter, sonucu atılır (devamın bağlamı ölmüştür), sıradakiler
// hesaplamadan döner. Havuz uygulama kapanırken (qAddPostRoutine, QCoreApplication yıkılırken) boşaltılıp beklenir:
// en çok bir hesap.
//
// Yalnız görünürken hesaplanır (PlanDenetleyici deseni): etkin(false) iken gelen değişiklikler kirli işaretler,
// etkin(true) kirliyse tek hesap ister. etkin(true) hemen döner (veri okuması yok, kurulum havuzda).
//
// bugunSabitle / kaynakSabitle (yalnız ekran görüntüsü ve sınamalar): bugünün hâlini (atama, büyüme, tamam), kayıtlı
// günleri ve planın varlığını sabitler; okuma günü yine plan hesabından gelir.

#include "cekirdek/orman/DogaOrmani.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class Kulliyat;
class PlanDenetleyici;
class VeriVekili;

// Bugünün ağacının hâli (Android ReadingPlanTracker.PlanStanding'in orman alanları).
struct OrmanBugunu {
    bool atama = false;    // hasAssignment: bugünün ağacı büyür
    double buyume = 0;     // growth (0..1)
    bool tamam = false;    // complete
    bool operator==(const OrmanBugunu&) const = default;
};

class OrmanDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // OrmanSahnesiKutusu (OrmanGorunumu.sahne); henüz kurulmadıysa geçersiz QVariant.
    Q_PROPERTY(QVariant adaSahnesi READ adaSahnesi NOTIFY sahnelerDegisti)
    Q_PROPERTY(QVariant dunyaSahnesi READ dunyaSahnesi NOTIFY sahnelerDegisti)
    Q_PROPERTY(QVariant fidanSahnesi READ fidanSahnesi NOTIFY sahnelerDegisti)
    // Android completedCount (bugün dikildiyse o da), witheredCount; gün = ikisinin toplamı.
    Q_PROPERTY(int agacSayisi READ agacSayisi NOTIFY sahnelerDegisti)
    Q_PROPERTY(int kuruSayisi READ kuruSayisi NOTIFY sahnelerDegisti)
    Q_PROPERTY(int gunSayisi READ gunSayisi NOTIFY sahnelerDegisti)
    // Bugünün büyümesi (dikildiyse 1) ve dikildi mi (kurulmuş sahnenin girdisi).
    Q_PROPERTY(double bugunBuyume READ bugunBuyume NOTIFY sahnelerDegisti)
    Q_PROPERTY(bool bugunDikildi READ bugunDikildi NOTIFY sahnelerDegisti)
    Q_PROPERTY(bool bugunAtama READ bugunAtama NOTIFY sahnelerDegisti)
    Q_PROPERTY(bool planVar READ planVar NOTIFY sahnelerDegisti)
    // Hazır, ağaç yok ve plan yok: ilk ada + boş durum kartı.
    Q_PROPERTY(bool bos READ bos NOTIFY sahnelerDegisti)
    // VeriVekili::ormanHazir (eşitleme açık ve ilk tam çekme bitti): değilse "Eşitleme kapalı".
    Q_PROPERTY(bool hazir READ hazir NOTIFY hazirDegisti)
    // Uygulanan (son kurulan) sahnenin hesaplandığı andaki hazır hâli; ekran dolu/boş kapısını buna göre açar.
    Q_PROPERTY(bool sahneHazir READ sahneHazir NOTIFY sahnelerDegisti)
    // Bir istek sürüyor (ada ya da harita henüz gelmedi).
    Q_PROPERTY(bool hesaplaniyor READ hesaplaniyor NOTIFY hesaplaniyorDegisti)
    Q_PROPERTY(bool etkin READ etkin WRITE setEtkin NOTIFY etkinDegisti)

public:
    explicit OrmanDenetleyici(QObject* ebeveyn = nullptr);   // VeriVekili::ornek(), ortakKulliyat(), duvar saati
    OrmanDenetleyici(VeriVekili* veri, std::shared_ptr<const Kulliyat> kulliyat, std::function<QDateTime()> saat,
                     QObject* ebeveyn = nullptr);
    ~OrmanDenetleyici() override;

    QVariant adaSahnesi() const;
    QVariant dunyaSahnesi() const;
    QVariant fidanSahnesi() const;
    int agacSayisi() const { return agac_; }
    int kuruSayisi() const { return kuru_; }
    int gunSayisi() const { return agac_ + kuru_; }
    double bugunBuyume() const { return bugunBuyume_; }
    bool bugunDikildi() const { return bugunDikildi_; }
    bool bugunAtama() const { return bugunAtama_; }
    bool planVar() const { return planVar_; }
    bool bos() const { return bos_; }
    bool hazir() const;
    bool sahneHazir() const { return sahneHazir_; }
    bool hesaplaniyor() const { return hesaplaniyor_; }
    // Görünürlük (PlanDenetleyici::etkin gibi; plan hesabını da açar/kapatır). Hemen döner.
    bool etkin() const { return gorunur_; }
    void setEtkin(bool gorunur);

    void bugunSabitle(std::optional<OrmanBugunu> bugun);
    // Yalnız ekran görüntüsü ve sınamalar: kayıtlı orman günlerini (VeriVekili yerine) ve planın varlığını (plan
    // hesabı yerine) sabitler; nullopt gerçeğe bırakır. Boş durum: ({}, false).
    void kaynakSabitle(std::optional<QHash<QDate, bool>> gunler, std::optional<bool> planVar);

    // Sınamalar: havuzda başlayan (eskimiş sayılıp atlanmayan) orman hesabı sayısı (bütün denetleyiciler).
    static quint64 hesapSayaci();

signals:
    void sahnelerDegisti();
    void hazirDegisti();
    void hesaplaniyorDegisti();
    void etkinDegisti();

private:
    struct Girdi {
        bool hazir = false;
        QList<orman::OrmanAgaci> agaclar;
        QDate gun;
        OrmanBugunu bugun;
        bool planVar = false;
        bool operator==(const Girdi& d) const;
    };
    struct Onbellek;

    void tetikle();   // görünürse hesapla, değilse kirli işaretle
    void hesapla();
    std::optional<Girdi> girdi() const;
    void hesaplaniyorAyarla(bool deger);

    QPointer<VeriVekili> veri_;
    PlanDenetleyici* plan_ = nullptr;   // çocuk
    std::shared_ptr<Onbellek> onbellek_;
    std::optional<Girdi> sonGirdi_;     // son istenen
    std::optional<OrmanBugunu> sabitBugun_;
    std::optional<QHash<QDate, bool>> sabitGunler_;
    std::optional<bool> sabitPlanVar_;
    bool gorunur_ = false;
    bool kirli_ = true;
    bool hesaplaniyor_ = false;
    std::shared_ptr<std::atomic<quint64>> nesil_;

    std::shared_ptr<const orman::OrmanSahnesi> ada_, dunya_, fidan_;
    int agac_ = 0, kuru_ = 0;
    double bugunBuyume_ = 0;
    bool bugunDikildi_ = false, bugunAtama_ = false, planVar_ = false, bos_ = false, sahneHazir_ = false;
};

} // namespace kelam
