#pragma once

// Sunumun kişi verisi (QML tekili SunumVerisi): izin vermiş okurlar, seçili olanların notları, kelimeleri ve sayıları.
// Yalnız gösterir: hiçbir şey yazmaz ve göndermez, kişi verisi yalnız bellektedir (grubun kitap paketleri silinebilir
// geçici klasörde, GrupPaketleri).
//
//   ağ, kayıtlar ve özetler   SunumIscisi, "kelam-sunum" iş parçacığı
//   bölümde yer bulma         YerBulucu, havuz
//   sayılar ve listeler       IstatistikBulucu, ListeBulucu, birer havuz
//   grubun kitapları          GrupPaketleri, "kelam-sunum-paket" iş parçacığı
// GUI iş parçacığı yalnız hazır, değişmez sonuçları paylaşımlı işaretçiyle alır.
//
// Verinin düşmesi: kişi listeden çıkınca, izni (verildi) ya da epoch'u değişince ya da kayıt ucu 403 verince o kişinin
// özeti, işaretleri, sayıları ve listeleri aynı anda atılır; anahtar geçersizse (401) herkesinki ve liste atılır, yoklama durur.
// Son başarılı listeden sonra SunumSureleri::gizlemeMs içinde yenisi gelmezse kişi verisi adlarıyla birlikte gizlenir
// (gizli; `kisiler` modeli durur, ekran onu göstermez); sunucu dönünce ilk listeyle, izni aynı kalanlarınki yeniden çekilmeden görünür.

#include "sunum/BolumYerleri.h"
#include "sunum/GrupPaketleri.h"
#include "sunum/KisiIstatistigi.h"
#include "sunum/KisilerModeli.h"
#include "sunum/KisiVerisi.h"
#include "sunum/KitapTarayici.h"
#include "sunum/SunumIscisi.h"

#include <QColor>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <memory>

class QJSEngine;
class QQmlEngine;

namespace kelam {

class SunumVerisi : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(Durum durum READ durum NOTIFY durumDegisti)
    Q_PROPERTY(QString durumMetni READ durumMetni NOTIFY durumDegisti)   // Bagli ve Kapali'da boş
    Q_PROPERTY(bool gizli READ gizli NOTIFY durumDegisti)
    Q_PROPERTY(bool listeGeldi READ listeGeldi NOTIFY durumDegisti)      // kişi listesi en az bir kez geldi
    Q_PROPERTY(kelam::KisilerModeli* kisiler READ kisiler CONSTANT)
    Q_PROPERTY(QStringList gorunenEtiketler READ gorunenEtiketler NOTIFY gorunenlerDegisti)   // görünen kişilerin @isimleri
    // Kitaplıktaki "Gruptan" rafı: {kimlik, baslik, yazar, sira (kapak rengi), hazir, hatali, durum (yazısı; hazırsa boş)}
    Q_PROPERTY(QVariantList grupRafi READ grupRafi NOTIFY grupRafiDegisti)

public:
    enum class Durum { Kapali, Baglaniyor, Bagli, AnahtarGecersiz, SunucuEski, CokIstek, Ulasilamiyor };
    Q_ENUM(Durum)

    struct Gorunen {
        QString id, etiket;
        int yuva = 0;
        sunum::KisiOzetiP ozet;
        bool operator==(const Gorunen&) const = default;
    };

    static SunumVerisi* ornek();
    static SunumVerisi* create(QQmlEngine*, QJSEngine*);
    // Varsayılan kurucu yok (bilerek): QML tekili create() ile kurulsun. paketKoku: GrupPaketleri'nin kökü; kulliyat onu
    // Kitaplarım kökü olarak okur.
    SunumVerisi(std::shared_ptr<const Kulliyat> kulliyat, const QString& paketKoku, sunum::SunumSureleri sureler = {},
                sunum::PaketSureleri paketSureleri = {}, QObject* ebeveyn = nullptr);
    ~SunumVerisi() override;

    // Aynı adres ve anahtarla süren bağlantıda bir şey yapmaz. Anahtar yalnız bellekte tutulur, QML'e verilmez.
    void baslat(const QUrl& sunucu, const QString& anahtar);
    void durdur();                      // bütün kişi verisi atılır
    Q_INVOKABLE void yenidenDene();     // hemen yoklar; anahtar geçersiz sayılmışsa baştan bağlanır

    Durum durum() const { return durum_; }
    QString durumMetni() const;
    bool gizli() const { return gizli_; }
    bool listeGeldi() const { return listeGeldi_; }
    KisilerModeli* kisiler() const { return kisiler_; }

    Q_INVOKABLE void sec(const QString& kimlik, bool secili);
    Q_INVOKABLE void hepsiniSec(bool secili);
    Q_INVOKABLE static QColor cizgiRengi(int yuva, int okumaTemasi);
    Q_INVOKABLE static QColor dolguRengi(int yuva, int okumaTemasi);

    // QML'in gördüğü haritalar. Boş harita: öyle biri ya da öyle bir iz (artık) yok; açık paneller buna bakıp kapanır.
    // {kimlik, etiket, yuva, secili, hazir (verisi görünüyor)}; gizliyken etiket ve yuva yok.
    Q_INVOKABLE QVariantMap kisi(const QString& kimlik) const;
    // Kitaptaki bir not ya da bakış: IzHaritasi.h'nin alanları + kitap, bolum.
    Q_INVOKABLE QVariantMap iz(const QString& kimlik, const QString& kitap, const QString& anahtar) const;
    // Kişinin defterindeki kelime: {gorunen, baslik, tanim, notlar (yeniden eskiye)}
    Q_INVOKABLE QVariantMap kelime(const QString& kimlik, const QString& sozcuk) const;
    // Kitaptaki {not, kelime} sayısı; kitap boşsa bütün kitaplarda.
    Q_INVOKABLE QVariantMap izSayisi(const QString& kimlik, const QString& kitap) const;
    // {sure, gun, yer, bolum, oran, yerBelli, genelSure, genelGun, gunler: son 30 gün {gun, sure, oran (0–1)}}; kitap
    // boşsa sayılar bütün kitaplarındır (yer ve oran yok). Eksiği istatistikHazir ile gelir.
    Q_INVOKABLE QVariantMap sayilar(const QString& kimlik, const QString& kitap);
    QVariantList grupRafi() const;

    // Seçili, verisi gelmiş ve gizlenmemiş kişiler, liste sırasıyla.
    QList<Gorunen> gorunenler() const;
    QStringList gorunenEtiketler() const;
    sunum::KisiOzetiP ozet(const QString& kimlik) const;   // görünmüyorsa null

    // Okunan kitap ve yeri bulunacak bölümler, ilki açık olan. Sonuçlar isaretlerDegisti ile gelir.
    Q_INVOKABLE void bolumleriIste(const QString& kitap, const QList<int>& bolumler);
    sunum::KisiBolumuP bolumIsaretleri(const QString& kimlik, const QString& kitap, int bolum) const;   // yoksa null

    sunum::KitapIstatistigi istatistik(const QString& kimlik, const QString& kitap);

    // Kişinin not ve kelime listesi, yeniden eskiye; kitap boşsa bütün kitaplar. Hazır değilse null, sonra listeHazir.
    sunum::KisiListesiP liste(const QString& kimlik, const QString& kitap = {});

    // Kişinin kitaptaki izlerinin yerleri. Hazır değilse null, sonra yerlerHazir.
    sunum::KitapYerleriP yerler(const QString& kimlik, const QString& kitap);

    // Grupla paylaşılan kitaplar (görünmeyen kişilerinkiler dahil; gizliyken boş).
    QList<sunum::PaylasilanKitap> grupKitaplari() const;

signals:
    void durumDegisti();
    void gorunenlerDegisti();   // biri seçildi, verisi geldi, yenilendi ya da düştü
    void isaretlerDegisti(const QString& kitap, int bolum);
    void istatistikHazir(const QString& kimlik, const QString& kitap);
    void listeHazir(const QString& kimlik, const QString& kitap);
    void yerlerHazir(const QString& kimlik, const QString& kitap);
    void grupRafiDegisti();
    void grupKitabiDegisti(const QString& kitap);
    void kitapPaketiDegisti(const QString& kitap);   // geldi, yenilendi ya da kalktı: açık kitap yeniden açılır ya da kapanır

private:
    struct Kisi {
        sunum::Okur izin;
        sunum::KisiOzetiP ozet;
    };
    void listeAl(const QList<sunum::Okur>& okurlar);
    void hataAl(sunum::SunumHatasi::Tur tur);
    void at(const QString& id);
    void hepsiniAt();
    void gorunumuYenile();
    void istenenPaketleriVer();
    void durumAyarla(Durum d);
    void gizle(bool gizli);
    qint64 sonBasaridanBeri() const;

    const sunum::SunumSureleri sureler_;
    const std::shared_ptr<const Kulliyat> kulliyat_;
    const std::shared_ptr<std::atomic<quint64>> nesil_ = std::make_shared<std::atomic<quint64>>(0);
    KisilerModeli* const kisiler_;
    sunum::YerBulucu* const yerler_;
    sunum::IstatistikBulucu* const sayilar_;
    sunum::ListeBulucu* const listeler_;
    sunum::KitapTarayici* const tarayici_;
    std::unique_ptr<sunum::GrupPaketleri> paketler_;
    QThread is_;
    sunum::SunumIscisi* isci_ = nullptr;

    QUrl sunucu_;
    QString anahtar_;
    Durum durum_ = Durum::Kapali;
    bool gizli_ = false, listeGeldi_ = false;
    QList<Gorunen> sonGorunenler_;   // son gorunenlerDegisti'deki
    QHash<QString, Kisi> veriler_;
    QTimer gizleme_{this};
    QElapsedTimer basari_;
    qint64 basariAni_ = 0;   // duvar saati: uykuda geçen süre de sayılır
};

} // namespace kelam
