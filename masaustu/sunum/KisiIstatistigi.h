#pragma once

// Kişi × kitap sayıları ve kişinin listeleri (Notlar, Kelimeler). Süre ve günler özette hazırdır; kaldığı yer ve okunan
// oran kitabın metnini okur, IstatistikBulucu'nun iş parçacığında bulunur.

#include "sunum/KisiVerisi.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QThreadPool>

#include <atomic>
#include <memory>

namespace kelam {
class Kulliyat;
}

namespace kelam::sunum {

struct KitapIstatistigi {
    qint64 sure = 0;          // bu kitapta, ms
    QStringList gunler;       // okunan günler, yyyy-MM-dd, artan
    qint64 genelSure = 0;     // bütün kitaplarda
    int genelGun = 0;
    // Metin okununca:
    bool yerBelli = false;
    QString yer;              // "Sayfa 12 / 340"; basılı sayfası olmayan kitapta "Bölüm 3 / 20"; hiç açmadıysa boş
    QString bolumBasligi;     // kaldığı bölüm
    double oran = 0;          // okunan bölümlerin metne oranı, 0–1
    bool operator==(const KitapIstatistigi&) const = default;
};

// Özette hazır olan bölüm; kitapta izi yoksa yalnız genel toplam.
KitapIstatistigi hazirIstatistik(const KisiOzeti& ozet, const QString& kitap);

// Kitabın listelerindeki satır. Yeri metinde bulunamayan da burada alıntısıyla durur (BolumYerleri yersizler).
struct NotSatiri {
    enum class Tur { Vurgu, AltiCizili, Not, BolumNotu };
    Tur tur = Tur::Vurgu;
    QString anahtar, kitap, kitapBasligi;   // başlık yalnız kendi eklediği kitapta (kayıttaki ad)
    int bolum = 0;
    QString alinti, metin;
    qint64 gun = 0;
};
struct KelimeYeriSatiri {
    QString anahtar, kitap, kitapBasligi;
    int bolum = 0;
    QString alinti;   // bakılan yerin cümlesinden (kartAlintisi)
    qint64 gun = 0;
};
struct KelimeListeSatiri {
    QString sozcuk, gorunen, tdvBaslik, tdvTanim;
    QList<KelimeYeriSatiri> yerler;   // yeniden eskiye
    QStringList notlar;               // yeniden eskiye
    qint64 gun = 0;
};
// kitap boşsa bütün kitaplar. Yeniden eskiye.
QList<NotSatiri> notSatirlari(const KisiOzeti& ozet, const QString& kitap = {});
// kitap boşsa yeri olmayan (yalnız defterde duran) kelimeler de.
QList<KelimeListeSatiri> kelimeSatirlari(const KisiOzeti& ozet, const QString& kitap = {});

// Kişinin iki listesi birden; büyük kişide kurulması onlarca ms sürer, onu ListeBulucu havuzda kurar.
struct KisiListesi {
    QList<NotSatiri> notlar;
    QList<KelimeListeSatiri> kelimeler;
};
using KisiListesiP = std::shared_ptr<const KisiListesi>;

class ListeBulucu : public QObject {
    Q_OBJECT

public:
    explicit ListeBulucu(QObject* ebeveyn = nullptr);
    ~ListeBulucu() override;

    // Hazırsa hemen; değilse null döner, kurulunca `hazir` yayılır. Özeti değişen kişide yenisi gelene dek eskisi döner.
    KisiListesiP liste(const QString& id, const KisiOzetiP& ozet, const QString& kitap);
    void at(const QString& id);   // kişi düştü

signals:
    void hazir(const QString& id, const QString& kitap);

private:
    struct Sonuc {
        KisiOzetiP ozet, aranan;   // listenin çıktığı ve şimdi kurulduğu özet
        KisiListesiP liste;
    };
    QHash<std::pair<QString, QString>, Sonuc> sonuclar_;   // kişi, kitap
    QThreadPool havuz_;
};

class IstatistikBulucu : public QObject {
    Q_OBJECT

public:
    explicit IstatistikBulucu(std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn = nullptr);
    ~IstatistikBulucu() override;

    // Hazır olan hemen döner (yerBelli false); eksiği aranır ve `hazir` yayılır. Aynı özet için bir kez aranır; özeti
    // değişen kişinin eski yeri, yenisi gelene dek gösterilir.
    KitapIstatistigi istatistik(const QString& id, const KisiOzetiP& ozet, const QString& kitap);
    void at(const QString& id);              // kişi düştü
    void kitapDegisti(const QString& kitap);

signals:
    void hazir(const QString& id, const QString& kitap);

private:
    using Anahtar = std::pair<QString, QString>;   // kişi, kitap
    struct Sonuc {
        KisiOzetiP ozet;                 // yer ve oranın çıktığı özet
        KisiOzetiP aranan;
        KitapIstatistigi deger;
    };
    struct Uzunluklar;

    const std::shared_ptr<const Kulliyat> kulliyat_;
    const std::shared_ptr<Uzunluklar> uzunluklar_;
    const std::shared_ptr<std::atomic_bool> kapaniyor_ = std::make_shared<std::atomic_bool>(false);
    QHash<Anahtar, Sonuc> sonuclar_;
    QThreadPool havuz_;
};

} // namespace kelam::sunum
