#pragma once

// Ormanı çizen Qt Quick öğesi (QML OrmanCizimi). Kotlin: forest3d/ForestTextureView'ın masaüstü karşılığı: sahne,
// görüş (OrmanGorusu), gece ışığı ve rüzgâr burada tutulur; çizim OrmanCizici'de (QRhi, Qt Quick'in çizim iş
// parçacığında). Öğe saydamdır: ormanın çevresinde arkasındaki zemin görünür. 4× MSAA (desteklenmiyorsa 1).
//
// sahne: paylaşılan bir OrmanSahnesi taşıyan OrmanSahnesiKutusu (QVariant); başka bir değer boş sahnedir.
// Sahne değişince çizici tamponlarını yeniden kurar; görüş değişince yalnız uniform'lar değişir.
// canli: rüzgâr salınımı (Kotlin setAnimating): açıkken ~30 kare/sn; kapanınca o anki salınımda durur.
// cizilebilir: Qt Quick RHI'siz (yazılım çizicisi) çalışıyorsa, çizici kaynaklarını kuramadıysa ya da çalışan Qt'nin
// ana.ara sürümü derlenenden farklıysa (qtSurumuUyumlu) false; arayüz "orman çizilemiyor" kartını gösterir.
// yuz: sahnenin gösterildiği yüz (derece; Kotlin ForestTextureView.onSide). Kotlin her karede o anki eğimle seçer;
// burada bir kez seçilir (sahne değişince ve ilkGorunus'ta, o anki eğimle; boyut belli olunca, cilalamada) ve kamera
// ona sabitlenir: eğim ve yaw sürüklenirken görüş ve güneş sıçramaz. Seçilmeden önce 45 (Kotlin DESIGNED_YAW).
// zeminNoktasi / ekranNoktasi: öğe koordinatı ↔ hedefin yüksekliğindeki yatay düzlem (imlece yakınlaştırma).
// cerceveAlani (masaüstü Orman Task 12, tuvalin çerçeve kuralı): boş değilse ilk görünüşteki (yaw 0, eğim 35,
// yakınlık 1, kaydırma yok; sabit yüzle) çerçeve modellerinin ekrandaki kutusu bu dikdörtgene (öğe koordinatı) tek
// ölçekle sığar, cerceveCarpani kadar büyür ve ortalanır (cizilenOrtada: çerçeve kutusu değil, çizilen modellerin
// kutusu ortalanır; fidan). Kamera değişmez (OrmanKamerasi::yerlesimMatrisi, izdüşümden sonra 2B); yerleşim
// sahne, boyut, yüz ya da bu özellikler değişince yeniden hesaplanır, sürükleme ve yakınlaştırmada sabit kalır.

#include "arayuz/orman/OrmanKamerasi.h"
#include "cekirdek/orman/SahneTurleri.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QMatrix4x4>
#include <QRectF>
#include <QStringView>
#include <QQuickRhiItem>
#include <QTimer>
#include <QVariant>
#include <QVector2D>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

namespace kelam {

struct OrmanSahnesiKutusu {
    std::shared_ptr<const orman::OrmanSahnesi> sahne;
};

class OrmanOgesi : public QQuickRhiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(OrmanCizimi)
    Q_PROPERTY(QVariant sahne READ sahne WRITE setSahne NOTIFY sahneDegisti)
    Q_PROPERTY(int tur READ tur WRITE setTur NOTIFY gorusDegisti)   // OrmanGorusu::Tur
    Q_PROPERTY(qreal yaw READ yaw WRITE setYaw NOTIFY gorusDegisti)
    Q_PROPERTY(qreal egim READ egim WRITE setEgim NOTIFY gorusDegisti)
    Q_PROPERTY(qreal yakinlik READ yakinlik WRITE setYakinlik NOTIFY gorusDegisti)
    Q_PROPERTY(QVector2D kaydirma READ kaydirma WRITE setKaydirma NOTIFY gorusDegisti)
    Q_PROPERTY(bool gece READ gece WRITE setGece NOTIFY geceDegisti)
    Q_PROPERTY(bool canli READ canli WRITE setCanli NOTIFY canliDegisti)
    Q_PROPERTY(bool cizilebilir READ cizilebilir NOTIFY cizilebilirDegisti)
    Q_PROPERTY(qreal yuz READ yuz NOTIFY yuzDegisti)
    // Sahnenin zemindeki sınırları (x: minX..maxX, y: minZ..maxZ; sahne yoksa boş): haritada kaydırma sınırı.
    Q_PROPERTY(QRectF sahneSiniri READ sahneSiniri NOTIFY sahneDegisti)
    Q_PROPERTY(QRectF cerceveAlani READ cerceveAlani WRITE setCerceveAlani NOTIFY yerlesimDegisti)
    Q_PROPERTY(qreal cerceveCarpani READ cerceveCarpani WRITE setCerceveCarpani NOTIFY yerlesimDegisti)
    Q_PROPERTY(bool cizilenOrtada READ cizilenOrtada WRITE setCizilenOrtada NOTIFY yerlesimDegisti)

public:
    explicit OrmanOgesi(QQuickItem* ebeveyn = nullptr);
    ~OrmanOgesi() override;

    QVariant sahne() const;
    void setSahne(const QVariant& sahne);
    int tur() const { return gorus_.tur; }
    void setTur(int tur);
    qreal yaw() const { return gorus_.yaw; }
    void setYaw(qreal yaw);
    qreal egim() const { return gorus_.egim; }
    void setEgim(qreal egim);
    qreal yakinlik() const { return gorus_.yakinlik; }
    void setYakinlik(qreal yakinlik);
    QVector2D kaydirma() const { return gorus_.kaydirma; }
    void setKaydirma(const QVector2D& kaydirma);
    bool gece() const { return gece_; }
    void setGece(bool gece);
    bool canli() const { return canli_; }
    void setCanli(bool canli);
    bool cizilebilir() const { return cizilebilir_ && !cizicininHatasi_; }
    qreal yuz() const { return yuz_; }
    QRectF sahneSiniri() const;
    QRectF cerceveAlani() const { return cerceveAlani_; }
    void setCerceveAlani(const QRectF& alan);
    qreal cerceveCarpani() const { return cerceveCarpani_; }
    void setCerceveCarpani(qreal carpan);
    bool cizilenOrtada() const { return cizilenOrtada_; }
    void setCizilenOrtada(bool ortada);
    // Kırpma uzayındaki 2B yerleşim (cerceveAlani boşsa birim matris); çizici synchronize'da okur.
    const QMatrix4x4& yerlesim() const { return yerlesim_; }

    // QRhi özel API'dir: Qt yalnız derlendiği sürümle çalışmasını güvenceler (ikili uyumluluk yok). Çalışan Qt'nin
    // (qVersion) ana.ara sürümü derlenenle aynı mı; yama farkı önemsiz, okunamayan sürüm uyumsuz. Uyumsuzken çizici
    // hiç kurulmaz (Arch/CachyOS'ta qt6-base ara sürümü yükseldi, Okur yeniden derlenmedi: çökme yerine kart).
    static bool qtSurumuUyumlu(QStringView calisan, int ana = QT_VERSION_MAJOR, int ara = QT_VERSION_MINOR);

    // Görüşü sahnenin kendi çerçevesine döndürür: yaw 0, eğim 35, yakınlık 1, kaydırma yok (tür kalır); yüz
    // yeniden seçilir.
    Q_INVOKABLE void ilkGorunus();
    // Öğe koordinatındaki noktanın altındaki zemin noktası (QVector3D); sahne/boyut yoksa ya da ışın düzleme
    // inmiyorsa null.
    Q_INVOKABLE QVariant zeminNoktasi(qreal x, qreal y);
    // Dünya noktasının öğe koordinatı (QPointF); sahne/boyut yoksa null.
    Q_INVOKABLE QVariant ekranNoktasi(const QVector3D& nokta);
    // Pencerenin son tekerlek olayının kendi zaman damgası (ms; platformun saati, QWheelEvent::timestamp). QML
    // WheelEvent zaman damgası taşımaz: ada eksen kilidi sessizliği bununla ölçer (olay döngüsü takılıp eski ve yeni
    // hareketin olayları arka arkaya işlense de aradaki gerçek süre görülür). 0: bilinmiyor.
    Q_INVOKABLE double tekerlekZamani() const { return double(tekerlekZamani_); }

    // Çizicinin okuduğu durum (synchronize, GUI iş parçacığı beklerken).
    const std::shared_ptr<const orman::OrmanSahnesi>& paylasilanSahne() const { return sahne_; }
    const orman::OrmanGorusu& gorus() const { return gorus_; }
    // Rüzgârın saniyesi: canlıyken akar, durunca kalır.
    float zaman() const;
    // Çizicinin bildirdiği: kaynaklar kuruldu mu (false: cizilebilir false olur). Çizim iş parçacığından çağrılır;
    // durum GUI iş parçacığında değişir, bildirim oradan yayılır.
    void ciziciDurumu(bool basarili);
    // Kameranın sabit yüzü (çizici synchronize'da okur); henüz seçilmediyse yok (Kotlin seçimi).
    std::optional<float> sabitYuz() const { return sabitYuz_; }

signals:
    void sahneDegisti();
    void gorusDegisti();
    void geceDegisti();
    void canliDegisti();
    void cizilebilirDegisti();
    void yuzDegisti();
    void yerlesimDegisti();

protected:
    QQuickRhiItemRenderer* createRenderer() override;
    void itemChange(ItemChange degisim, const ItemChangeData& veri) override;
    bool eventFilter(QObject* nesne, QEvent* olay) override;
    void geometryChange(const QRectF& yeni, const QRectF& eski) override;
    void updatePolish() override;

private:
    void gorusAyarla(const orman::OrmanGorusu& gorus);
    // Yüzün yeniden seçilmesini ister (cilalamada; boyut yoksa boyut gelince).
    void yuzuYenidenSec();
    // Bekleyen seçimi yapar (sahne ve boyut varsa).
    void yuzuSec();
    // Öğenin o anki kamerası (sabit yüzle); sahne ya da boyut yoksa yok.
    std::optional<orman::KameraSonucu> kamera();
    void cizilebilirAyarla(bool cizilebilir, bool hata);
    // Pencerenin gerçekten kullandığı sahne grafiği QRhi'li mi (istenen değil, düşülen arka uç).
    void pencereyiDenetle();
    // Yerleşimin yeniden hesaplanmasını ister (cilalamada) / bekleyeni hesaplar (sahne ve boyut varsa).
    void yerlesimiYenile();
    void yerlesimiHesapla();

    std::shared_ptr<const orman::OrmanSahnesi> sahne_;
    orman::OrmanGorusu gorus_;
    bool gece_ = false;
    bool canli_ = false;
    bool cizilebilir_ = true;
    bool qtUyumlu_ = true;   // qtSurumuUyumlu(qVersion())
    bool cizicininHatasi_ = false;
    qreal yuz_ = 45;
    std::optional<float> sabitYuz_;
    bool yuzSecilecek_ = false;
    QElapsedTimer saat_;
    float durmusZaman_ = 0;
    QTimer kare_;
    QMetaObject::Connection pencereBaglantisi_;
    QPointer<QQuickWindow> pencere_;   // tekerlek olaylarının zamanı için süzülen pencere
    quint64 tekerlekZamani_ = 0;
    QRectF cerceveAlani_;
    qreal cerceveCarpani_ = 1;
    bool cizilenOrtada_ = false;
    QMatrix4x4 yerlesim_;
    bool yerlesimKirli_ = false;
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::OrmanSahnesiKutusu)
