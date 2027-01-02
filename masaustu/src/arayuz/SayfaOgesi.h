#pragma once

// Bir ekran sayfasını çizen Qt Quick öğesi (QML SayfaOgesi). Öğenin kutusu dizgi kutusudur (sayfa koordinatları
// öğe koordinatlarıdır). Sayfa `denetleyici.sayfaVerisi(sira)`dan GUI iş parçacığında alınır ve bölüm verisiyle
// (paylaşılan işaretçi) tutulur: denetleyici yeniden dizerken ya da bölümü bırakırken düzenler çizim bitene dek yaşar.
//
// updatePaintNode (çizim iş parçacığı, GUI beklerken), metnin altında, alttan üste:
//   - vurgular (Task 5; SayfaVerisi::vurgular): dolgu (işaretin rengi, köşesiz; Android drawRect), alt çizgi (2 px);
//     metni boyamayan "Not al" ve bölüm notu çizilmez (notun işareti 📓, QML'de: notIsaretleri). Dolgu gövdeyi ve kırmızı yazıyı en az 4.5
//     karşıtlıkta bırakacak kadar saydamlaşır (eski opak #DDC07E, koyu temada yeni vurgular; saklanan renk aynı), üst üste
//     binen dolgular tek dolgu gibi ölçülür (dolguParcalari);
//   - okudukça solan kelimeler (SayfaVerisi::solma; yalnız Ayarlar.solma açıkken, kesik çizginin yerine): okuyucu vurgusunun
//     dolgusu tam, ¾, ½, ¼; son adımda yalnız altta küçük kırmızı işaret. Yazıyı en az 4.5 karşıtlıkta bırakır;
//   - arama işareti (Tema.isaret); metin seçimi (okuyucu vurgusu, alfa 0,28); seçili kelimenin dolgusu;
//   - lügat çizgileri (OkunanBolum::lugatCizgileri): 1 px kesik (3 dolu, 2 boş), anlamCizgisi; dolgunun üstünde
//     seçilmeyen kesik (karşıtlığı kâğıttakinin %80'inden az) yazı renginde; kullanıcının alt çizgisine değen söz onun
//     en az 2 px altında. Vurgularla birlikte değişir;
//   - Lügat panelinin seçili kelimesi (okuyucu vurgusunun açığı dolgu + 2 px vurgu çerçeve, 1 px dışarıda, köşe 3; tuvalde
//     `outline-offset: 1px`). Öğe (ve tek sayfa görünümü) kutuya kırpar ve satırlar kutunun kenarından başlar: kenardaki
//     kelimede çerçeve kesilmesin diye içeri kayar (seciliHalkaTabani);
//   - eklenen kitabın başlık hücresi dolguları (`boya`), tablo, kart ve alıntı çizgileri (`cizgi`); resimler ayrı bir kap
//     düğümde (resimKabi_): çözülmüş resim QSGImageNode (doğrusal süzgeç; dokusu resim değişmedikçe yeniden yüklenmez),
//     görünür pencerenin dışındaki ya da çözülmeyi bekleyen resim yer tutucusu (yumuşak
//     zemin, soluk çerçeve), varlıksız ya da çözülemeyen resim yer tutucusu ve ortasında "Resim gösterilemiyor" + alt
//     (R11). Resim hazır olunca (ResimOnbellegi::hazir) yalnız bu kap yeniden kurulur;
//   - dizginin süsleri (EkranSayfasi::susler): şiirin sol çizgisi, bölüm başlığının çizgisi, dipnot listesinin çizgisi;
//   - dipnot haplarının kutuları (yumusakVurgu, köşe 4);
//   - QQuickWindow::createTextNode() + QSGTextNode::addTextLayout(konum, düzen, -1, -1, ilkSatir, satirSayisi)
//     (renk okuyucu paletinin govde'si; yerel metin çizimi uygulamadaki gibi); dizginin ofsetsiz yazıları (ekMetinler:
//     bölüm etiketi ve başlığı, "Dipnotlar", not numaraları, Pırlanta notlarının kopyaları; her biri kendi satır
//     aralığıyla), hapların rakamları ve eklenen kitabın süs yazıları (liste ve sayfa işareti) aynı düğümde;
//   - en üstte, üstüne gelinen hap (vurguluHap): vurgu kutu, kâğıt rengi rakam. Yalnız bu düğüm değişir.
// "Okuyucu vurgusu" okuma temasının ve kitabın vurgusudur (OkuyucuPaleti.vurgu; Risale sıcak), çerçevenin değil.
// Süsler (yukarıdaki dikdörtgenler) ayrı bir kap düğümdedir: yalnız süsler değişince (vurgu, seçim, işaret) metin
// düğümü yeniden kurulmaz. Sayfa ya da renk değişmedikçe düğümler yeniden kurulmaz. Tek sayfada öğe bütün basılı sayfanın yüksekliğindedir
// (icerikYuksekligi) ve kırpan bir görünümde y'si değiştirilerek kaydırılır: kaydırma düğüm kurmaz (dugumKurulumu).
//
// hamAt(nokta) → noktanın satırındaki en yakın karakterin bölüm ofseti (satırın yazısının dışında da: sürükleme
// seçimi; ofset `bolum` bölümündedir); nokta hiçbir satırda değilse -1.
// isaretAt(nokta) → {anahtar, sinir}: noktanın altındaki çizilen işaret (en dar olan); dipnot işaretinde ya da işaret
// yoksa boş. Ekranın tıklama sırası: dipnot → işaret → kelime.
//
// noktadaki(nokta) → {tur: "resim"|"dipnot"|"baglanti"|"boya"|"anlam"|"", metin, anlam, kelime, hap, hapYeri, anlamBas}:
// çözülebilen (yolu olan) resmin kutusu → {yol, alt} (yer tutucuya basmak bir şey yapmaz); eklenen kitabın bağlantısı
// (yalnız icBaglanti ya da baglantiGuvenli olan; güvensiz bağlantı düz metindir) → hedef; dipnot işareti →
// notun düz metni (pencereye giden `html` ve haptaki `numara` da; NotMetni), notu bulunmayan işaret → boş; boyalı
// kelime → kelime; lügat anlamı olan söz → anlam. `anlam` alanı türden bağımsız (üstüne gelince araç ipucu); `kelime`
// nokta bir harfin (ya da harekenin) üstündeyse true (el imleci; ucuz: yalnız karakter bakılır); `hap` dipnot işaretinin bölüm
// ofseti (vurguluHap'a verilir), değilse -1; `hapYeri` hapın eni, satırının boyu (yalnız dipnotta: pencere satırı
// örtmeden açılır); `anlamBas` anlamlı sözün bölüm ofseti, yoksa -1. PDF sayfa denetim işareti (Görev 14) → {tur: "asil",
// sayfa (kaynakSayfa), yer (kutusu)}: metinden önce bakılır (basınca Lügat değil Aslını göster açılır).
//
// kelimeAt(nokta) → Lügat paneline giden dokunuş (kelimeDokunusu: bölüm metninde, satır sonunda hecelenmiş kelime
// bütün): {kelime, bolum, bas, son, baglam, baglamOfseti, anlam (yalnız risale koleksiyonunda; değilse boş),
// konumJson (locator v2, OkuyucuDenetleyici::konumJsonu), sinir (kelimenin bu sayfadaki dikdörtgenlerinin
// birleşimi)}. Kelime yoksa (boşluk, noktalama, sayfa dışı) ya da nokta bir dipnot işaretindeyse boş harita: ekran
// önce noktadaki() ile dipnotu açar.

#include "arayuz/OkuyucuDenetleyici.h"
#include "cekirdek/dizgi/NotMetni.h"

#include <QHash>
#include <QImage>
#include <QPointer>

#include <atomic>
#include <memory>
#include <optional>
#include <QQuickItem>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace kelam {

// Seçili çerçevesinin dış kenarı kelimeden bu kadar dışarıda (1 px boşluk + 2 px çizgi).
inline constexpr qreal SECILI_HALKA_DISI = 3;
// Çerçevenin çizildiği dikdörtgen: kelimeninki; üstten ya da alttan kutudan taşacaksa o kenarda içeri kayar (kutuya
// kırpılınca kesilmez). Yanlarda kaymaz: öğe ve tek sayfa görünümü yanlarda SECILI_HALKA_DISI kadar dışarıyı da çizer.
QRectF seciliHalkaTabani(const QRectF& kelime, const QRectF& kutu);

class SayfaOgesi : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kelam::OkuyucuDenetleyici* denetleyici READ denetleyici WRITE setDenetleyici NOTIFY denetleyiciDegisti)
    Q_PROPERTY(int sira READ sira WRITE setSira NOTIFY siraDegisti)
    Q_PROPERTY(bool dolu READ dolu NOTIFY icerikDegisti)                       // gösterilecek sayfa var
    Q_PROPERTY(QString bolumBasligi READ bolumBasligi NOTIFY icerikDegisti)
    Q_PROPERTY(int bolum READ bolum NOTIFY icerikDegisti)                       // sayfanın bölümü; yoksa −1
    Q_PROPERTY(QString kisimBasligi READ kisimBasligi NOTIFY icerikDegisti)     // yoksa boş
    Q_PROPERTY(QString basiliNo READ basiliNo NOTIFY icerikDegisti)            // yoksa boş
    // PDF sayfa denetim işaretlerinin isabet kutuları (T14 m8: klavye ve ekran okuyucu için odaklanabilir öğeler):
    // {x, y, width, height, sayfa (kaynakSayfa), denetim: "kontrol" | "denetlenemedi"}, öğe koordinatında.
    Q_PROPERTY(QVariantList asilIsaretleri READ asilIsaretleri NOTIFY icerikDegisti)
    // A2 m4: eklenen kitabın erişilebilirlik ağacına giren öğeleri (sayfa koordinatı): {tur: resim | baglanti | hucre,
    // ad (resimde alt metin ya da "Resim", bağlantıda ve hücrede metni), x, y, width, height}; resimde yol ve alt,
    // bağlantıda hedef, hücrede aciklama (başlık satırı varsa sütunun adı). Yalnız sayfada yazısı dizilen öğeler. OkumaSayfasi bunları ekran okuyucuya açar (resim ve bağlantı erişilebilirlik eylemiyle açılır).
    Q_PROPERTY(QVariantList erisilebilirOgeler READ erisilebilirOgeler NOTIFY icerikDegisti)
    // Sayfa bir bloğun başıyla başlıyorsa ve blok kısaysa (≤ 80 karakter, başlık olabilir) onun metni; yoksa boş.
    // Ekran, üstteki etiket bu başlığı tekrarlıyorsa etiketi gizler.
    Q_PROPERTY(QString ilkBlok READ ilkBlok NOTIFY icerikDegisti)
    // Sayfa bölüm başlığıyla (etiket, başlık, çizgi) başlıyor: ekranın üst etiketi aynı adı yinelemez.
    Q_PROPERTY(bool bolumBasi READ bolumBasi NOTIFY icerikDegisti)
    Q_PROPERTY(bool uyumlu READ uyumlu NOTIFY icerikDegisti)
    // Üstüne gelinen dipnot hapı (işaretinin bölüm ofseti; noktadaki().hap); yoksa -1.
    Q_PROPERTY(int vurguluHap READ vurguluHap WRITE setVurguluHap NOTIFY vurguluHapDegisti)
    // Sayfanın içerik yüksekliği (tek sayfada öğe bu yükseklikte, kaydırılan görünümde durur).
    Q_PROPERTY(qreal icerikYuksekligi READ icerikYuksekligi NOTIFY icerikDegisti)
    // Eklenen kitabın resimleri: çözülmüş (resim düğümüyle çizilen) ve yer tutucuyla çizilen (varlıksız, çözülemeyen ya da
    // çözülmeyi bekleyen) resim sayısı (sınama ve erişilebilirlik için).
    Q_PROPERTY(int resimSayisi READ resimSayisi NOTIFY resimDegisti)
    Q_PROPERTY(int yerTutucuSayisi READ yerTutucuSayisi NOTIFY resimDegisti)
    // Sayfadaki 📓 not işaretleri (Görev 9; OkuyucuDenetleyici::SayfaVerisi::notlar): [{anahtar, kutu, satirUst, satirAlt,
    // metin, sagdanSola}] (öğe koordinatı; kutu dizgide işaretin tuttuğu yer, dipnot hapı gibi). QML işareti kutuya koyar.
    Q_PROPERTY(QVariantList notIsaretleri READ notIsaretleri NOTIFY notIsaretleriDegisti)
    // Görünen dikey aralık Qt.point(üst, alt) (öğe koordinatı; tek sayfada kaydırılan görünüm), tek özellik: iki ucu
    // birlikte değişir (ayrı ayrı güncellenince büyük atlamada pencere bir an boşalıp elde tutulanları bırakıyordu).
    // Resimler yalnız [üst − H, alt + H] (H = alt − üst; Android resimYuklensinMi: bir ekran üstü/altı) ile kesişiyorsa
    // istenir ve tutulur, dışarıdakiler bırakılır. alt < 0: bütün sayfa görünür (çift sayfa).
    Q_PROPERTY(QPointF gorunurAralik READ gorunurAralik WRITE setGorunurAralik NOTIFY gorunurAralikDegisti)

public:
    // Vurguların altındaki doygun çizgiler (Görev 9b; karanlıkta 1,5 px, açık temalarda 1 px): palette olan her dolgunun alt
    // kenarında, vurgu notunun kenar rengi (vurguKenarRengi). Altı çizgi türü ve palette olmayan renk yok. `vurgular` yeniden
    // eskiye (SayfaVerisi::vurgular); dönen eskiden yeniye (en yeni en üstte çizilir).
    static QList<std::pair<QRectF, QColor>> doygunCizgiler(const QList<VurguCizimi>& vurgular, bool koyu);
    explicit SayfaOgesi(QQuickItem* ebeveyn = nullptr);
    ~SayfaOgesi() override;

    OkuyucuDenetleyici* denetleyici() const { return denetleyici_; }
    void setDenetleyici(OkuyucuDenetleyici* d);
    int sira() const { return sira_; }
    void setSira(int sira);
    int vurguluHap() const { return vurguluHap_; }
    void setVurguluHap(int bas);
    bool dolu() const { return bool(veri_); }
    int bolum() const { return veri_ ? veri_.bolum->sira : -1; }
    QString bolumBasligi() const { return bolumBasligi_; }
    QString kisimBasligi() const { return kisimBasligi_; }
    QString basiliNo() const;
    QString ilkBlok() const { return ilkBlok_; }
    bool bolumBasi() const { return veri_ && veri_.sayfa().bolumBasi; }
    // Sayfa bu öğenin genişliğinde dizildi mi. Yeniden dizgi sürerken (boyut ya da tek/çift değişimi, 150–300 ms)
    // eski dizgi kutuya uymaz: çizilmez (yalnız yükseklik farkı kırpılır).
    bool uyumlu() const;
    qreal icerikYuksekligi() const { return veri_ ? veri_.sayfa().yukseklik : 0; }
    QPointF gorunurAralik() const { return gorunurAralik_; }
    void setGorunurAralik(QPointF aralik);
    // Kutu görünür pencerede mi (resimYuklensinMi eşi; saf).
    static bool resimPenceresinde(const QRectF& kutu, qreal ust, qreal alt);
    // Sayfadaki resimlerin kutuları (sınama).
    QList<QRectF> resimKutulari() const
    {
        QList<QRectF> l;
        if (veri_)
            for (const ResimYeri& r : veri_.sayfa().resimler)
                l << r.kutu;
        return l;
    }
    int resimSayisi() const { return resimSayisi_; }
    int yerTutucuSayisi() const { return yerTutucuSayisi_; }
    QVariantList notIsaretleri() const;
    // Düğüm kurulum sayısı (sınama: kaydırma yeniden kurmaz; öğe yalnız konum değiştirir).
    quint64 dugumKurulumu() const { return dugumKurulumu_.load(std::memory_order_relaxed); }

    QVariantList asilIsaretleri() const;
    QVariantList erisilebilirOgeler() const;
    Q_INVOKABLE QVariantMap noktadaki(QPointF nokta) const;
    Q_INVOKABLE QVariantMap kelimeAt(QPointF nokta) const;
    Q_INVOKABLE int hamAt(QPointF nokta) const;
    Q_INVOKABLE QVariantMap isaretAt(QPointF nokta) const;
    // Süs (vurgu, seçim, işaret) kurulum sayısı (sınama: vurgu değişimi metin düğümünü kurmaz).
    quint64 susKurulumu() const { return susKurulumu_.load(std::memory_order_relaxed); }
    // Son updatePaintNode süresi (ns; ölçüm ve sınama için).
    qint64 sonCizimSuresiNs() const { return sonCizimSuresi_.load(std::memory_order_relaxed); }

signals:
    void denetleyiciDegisti();
    void siraDegisti();
    void vurguluHapDegisti();
    void icerikDegisti();
    void resimDegisti();
    void notIsaretleriDegisti();
    void gorunurAralikDegisti();

protected:
    QSGNode* updatePaintNode(QSGNode* eski, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& yeni, const QRectF& eski) override;
    void itemChange(ItemChange degisim, const ItemChangeData& veri) override;

private:
    void yenile();
    // Sayfanın resimlerini ResimOnbellegi'nden ister (kutu × aygıt piksel oranı boyunda); çözülmemişler çözülmeye başlar,
    // hazır olunca bu yeniden çağrılır ve yalnız resim düğümleri yenilenir.
    void resimleriAl();

    QPointer<OkuyucuDenetleyici> denetleyici_;
    int sira_ = 0;
    OkuyucuDenetleyici::SayfaVerisi veri_;
    QString bolumBasligi_, kisimBasligi_, ilkBlok_;
    // Farenin altındaki son dipnot: hapın üstünde her kımıldayışta not yeniden aranıp biçimlenmez.
    struct SonNot {
        std::weak_ptr<const OkunanBolum> bolum;
        int basiliSira = -1, bas = -1;
        std::optional<NotMetni> metin;
    };
    mutable SonNot sonNot_;
    bool risale_ = false;   // kitabın vurgusu (okuyucu paleti)
    bool kirli_ = true;     // düğümler yeniden kurulmalı
    bool susKirli_ = true;  // yalnız süs düğümleri yeniden kurulmalı
    bool hapKirli_ = true;  // yalnız üstüne gelinen hap yeniden kurulmalı
    bool resimKirli_ = true;   // yalnız resim düğümleri (resim, yer tutucu) yeniden kurulmalı
    // Sayfanın resimleri (EkranSayfasi::resimler sırasıyla): çözülmüş resim ya da boş (yer tutucu); basarisiz: çözülemedi
    // ya da varlıksız (yer tutucu yazısı çizilir; bekleyen resmin yalnız zemini).
    struct CizilenResim {
        QImage resim;
        bool basarisiz = false;
        QString anahtar;   // yol + istek boyu: önbellekten düşse de elde olan yeniden istenmez (I1)
    };
    QList<CizilenResim> resimler_;
    QPointF gorunurAralik_{0, -1};
    QHash<qint64, QSGNode*> resimDugumleri_;   // çizim iş parçacığının: resmin cacheKey'i → düğümü (doku yeniden yüklenmez)
    int resimSayisi_ = 0, yerTutucuSayisi_ = 0;
    QSGNode* resimKabi_ = nullptr;   // çizim iş parçacığının (kökün çocuğu; kök yeniden kurulunca yenilenir)
    int vurguluHap_ = -1;
    std::atomic<qint64> sonCizimSuresi_{0};   // çizim iş parçacığı yazar, GUI okur
    std::atomic<quint64> dugumKurulumu_{0};
    std::atomic<quint64> susKurulumu_{0};
};

} // namespace kelam
