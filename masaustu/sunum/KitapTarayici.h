#pragma once

// Kişinin bir kitaptaki bütün izlerinin yeri (kişinin sayfası: hangisi bulunamadı, basınca nereye gidilir, hangi sayfada).
// Kişinin izi olan bölümlerin metni okunur; havuzda, kişi × kitap başına bir kez.

#include "sunum/KisiVerisi.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QThreadPool>

#include <atomic>
#include <memory>

namespace kelam {
class Kulliyat;
}

namespace kelam::sunum {

struct KitapYerleri {
    struct Yer {
        int bolum = 0, bas = 0, son = 0;
        int sayfa = 0;   // basılı sayfa; kitapta yoksa 0
    };
    bool kitapVar = false;               // bu bilgisayarda açılabiliyor
    QString baslik;
    QHash<QString, Yer> yerler;          // iz anahtarı → yeri
    QSet<QString> yersizler;             // yeri bulunamayanlar. İkisinde de olmayan: aynı yere yinelenmiş eski bakış
    QHash<int, QString> bolumBasliklari;
    bool sayfali = false;                // basılı sayfası var
};
using KitapYerleriP = std::shared_ptr<const KitapYerleri>;

class KitapTarayici : public QObject {
    Q_OBJECT

public:
    explicit KitapTarayici(std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn = nullptr);
    ~KitapTarayici() override;

    // Hazır değilse null, sonra `hazir`. Özeti değişen kişide yenisi gelene dek eskisi döner.
    KitapYerleriP yerler(const QString& id, const KisiOzetiP& ozet, const QString& kitap);
    void at(const QString& id);   // kişi düştü
    void kitapDegisti(const QString& kitap);

signals:
    void hazir(const QString& id, const QString& kitap);

private:
    struct Sonuc {
        KisiOzetiP ozet, aranan;
        KitapYerleriP yerler;
    };
    const std::shared_ptr<const Kulliyat> kulliyat_;
    const std::shared_ptr<std::atomic_bool> kapaniyor_ = std::make_shared<std::atomic_bool>(false);
    QHash<std::pair<QString, QString>, Sonuc> sonuclar_;   // kişi, kitap
    QThreadPool havuz_;
};

} // namespace kelam::sunum
