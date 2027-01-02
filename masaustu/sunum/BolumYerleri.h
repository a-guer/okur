#pragma once

// Bir kişinin bir bölümdeki izlerinin metindeki yeri. Hesap (yerBul) saftır ve iş parçacığında yapılır; YerBulucu onu
// görünen kişiler ve istenen bölümler (açık olan ve komşuları) için havuzda koşturur, sonuçları saklar.
//
//   vurgu, altı çizili   [bas, son): Okur'un çapa çözücüsüyle (CapaCozucu)
//   "Not al" notu        metin boyanmaz: bas = son = bittiği cümlenin sonu (cumleSonu)
//   bölüm notu           yeri bölümün başlığıdır: bas = son = 0
//   bakılan kelime       YALNIZ bakılan yerde: kayıtlı konumdaki kelime bakılan yazılışsa; değilse bakışın çevre metni
//                        bölümde aranır. Kelimenin bölümdeki öbür geçişleri işaretlenmez. Aynı kelimeye aynı yerde
//                        yeniden bakış tek işarettir (en yenisi).
//
// Yeri bulunamayan not ve bakış işaret olmaz, anahtarı `yersizler`dedir: kişinin listesinde alıntısıyla durur.

#include "sunum/KisiVerisi.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QThreadPool>

#include <atomic>
#include <memory>

namespace kelam {
class Kulliyat;
struct Bolum;
}

namespace kelam::sunum {

struct KisiIsareti {
    enum class Tur { Vurgu, AltiCizili, Not, BolumNotu, Kelime };
    Tur tur = Tur::Vurgu;
    QString anahtar;       // kaydın anahtarı (not ya da bakış)
    int bas = 0, son = 0;  // bölüm ofseti
    QString alinti;        // seçili metin; kelimede bakılan yazılış (metinden)
    QString notMetni;      // yoksa boş
    QString sozcuk;        // Kelime: KisiOzeti::sozcukler ve kelimeNotlari anahtarı
    qint64 gun = 0, seq = 0;
    bool operator==(const KisiIsareti&) const = default;
};

struct KisiBolumu {
    QList<KisiIsareti> isaretler;   // metin sırasıyla (bas; eşitse yeni önce)
    QSet<QString> yersizler;
};
using KisiBolumuP = std::shared_ptr<const KisiBolumu>;

// Bölümün metni ve yer bulmanın tekrar tekrar baktığı türetilmişleri; değişmez, iş parçacıkları paylaşır.
class BolumMetni {
public:
    explicit BolumMetni(Bolum bolum);
    ~BolumMetni();
    const Bolum& bolum() const { return *bolum_; }
    const QList<std::pair<int, int>>& kelimeler() const { return kelimeler_; }   // bolumKelimeleri
    // Boşluksuz, yumuşak tiresiz metin ve her karakterinin ofseti (çevre metni araması).
    const QString& sikisik() const { return sikisik_; }
    int ofset(qsizetype i) const { return harita_.at(i); }

private:
    std::unique_ptr<const Bolum> bolum_;
    QList<std::pair<int, int>> kelimeler_;
    QString sikisik_;
    QList<int> harita_;
};

// iptal true olunca yarıda bırakır (sonuç kullanılmaz).
KisiBolumu yerBul(const BolumMetni& metin, const KisiOzeti& ozet, const QString& kitap, int bolum,
                  const std::atomic_bool& iptal);

class YerBulucu : public QObject {
    Q_OBJECT

public:
    struct Kisi {
        QString id;
        KisiOzetiP ozet;
    };

    explicit YerBulucu(std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn = nullptr);
    ~YerBulucu() override;

    // Görünen kişiler. Listede olmayanın bütün sonuçları hemen düşer; özeti değişenin eski yerleri yenisi gelene dek durur.
    void kisiler(const QList<Kisi>& liste);
    // Açık kitap ve istenen bölümler, ilki açık olan (önce o bulunur). Öbürlerinin sonuçları düşer, süren işleri kesilir.
    void iste(const QString& kitap, const QList<int>& bolumler);
    void kitapDegisti(const QString& kitap);   // paketi yenilendi ya da kalktı

    KisiBolumuP bolum(const QString& id, const QString& kitap, int bolum) const;   // yoksa null

signals:
    void degisti(const QString& kitap, int bolum);

private:
    struct Sonuc {
        KisiOzetiP ozet;   // sonucun çıktığı özet
        KisiBolumuP yerler;
    };
    struct BolumDurumu {
        QHash<QString, Sonuc> sonuclar;
        QHash<QString, KisiOzetiP> aranan;   // işi süren kişiler
        std::shared_ptr<std::atomic_bool> iptal = std::make_shared<std::atomic_bool>(false);
    };
    struct Onbellek;

    void baslat();
    void al(const QString& kitap, int bolum, const std::shared_ptr<std::atomic_bool>& is, const QString& id,
            const KisiOzetiP& ozet, const KisiBolumuP& yerler);
    void birak();

    const std::shared_ptr<const Kulliyat> kulliyat_;
    const std::shared_ptr<Onbellek> onbellek_;
    QList<Kisi> kisiler_;
    QString kitap_;
    QList<int> istenen_;
    QHash<int, BolumDurumu> bolumler_;   // kitap_'ın istenen bölümleri
    QThreadPool havuz_;
};

} // namespace kelam::sunum
