#pragma once

// Eklenen kitabın resimlerinin çözülmüş hâlleri (plan R12): tek örnek, GUI iş parçacığında yaşar. al() önbellekte varsa
// resmi verir; yoksa boş döner ve resmi kendi QThreadPool'unda (en çok 2 iş parçacığı) çözmeye başlar: bitince
// hazir(yol, boyut), çözülemezse basarisiz(yol) (her yol + boyut için bir kez; aynısı yeniden denenmez). Çözme GUI'de
// hiç yapılmaz. Önbellek LRU, maliyet bayt (QImage::sizeInBytes), sınır 128 MiB: aşınca en eski kullanılan düşer.
//
// coz(yol, boyut) saf ve iş parçacığı güvenlidir: QImageReader içerikten türü anlar (uzantıya bakmaz), EXIF yönünü
// uygular (setAutoTransform) ve resmi istenen boyuta ölçekli okur (setScaledSize; JPEG çözücüde küçültür). boyut
// görünen (yönü uygulanmış) eksenlerdedir, resmin kendi boyunu aşmaz (büyütülmez), oran korunur; geçersizse doğal boy.
// R2'nin sınırlarını aşan başlık (kenar > 16384 ya da > 40 milyon piksel) okunmadan reddedilir; Qt'nin ayırma sınırı da
// (256 MB) geçerlidir. Okunamazsa boş resim.

#include <QCache>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QObject>
#include <QSet>
#include <QSize>
#include <QString>
#include <QThreadPool>

namespace kelam {

class ResimOnbellegi : public QObject {
    Q_OBJECT

public:
    static constexpr qint64 SINIR_BAYT = 128LL * 1024 * 1024;
    static constexpr int KENAR_AZAMI = 16384;
    static constexpr qint64 PIKSEL_AZAMI = 40'000'000;

    static ResimOnbellegi* ornek();
    explicit ResimOnbellegi(qint64 sinirBayt = SINIR_BAYT, QObject* ebeveyn = nullptr);
    ~ResimOnbellegi() override;

    QImage al(const QString& yol, QSize boyut);
    // Bu yol + boyut çözülemedi (yeniden denenmez).
    bool basarisizMi(const QString& yol, QSize boyut) const;
    qint64 maliyet() const { return onbellek_.totalCost(); }
    qint64 sinir() const { return onbellek_.maxCost(); }
    void sinirAyarla(qint64 bayt) { onbellek_.setMaxCost(bayt); }   // sınamalar (küçük sınırla tahliye)
    int cozmeSayisi() const { return cozmeSayisi_; }               // başlatılan çözme işi (sınama)
    // Bu önekle başlayan yolların çözülmüş ve başarısız kayıtları unutulur (paket değişti ya da silindi: aynı yoldaki
    // yeni dosya yeniden çözülür).
    void unut(const QString& yolOneki);
    // Süren ve bekleyen çözmeler biter (uygulama kapanırken; aboutToQuit'e bağlı).
    void durdur();
    bool iceriyor(const QString& yol, QSize boyut) const { return onbellek_.contains(anahtar(yol, boyut)); }

    static QImage coz(const QString& yol, QSize boyut);
    // A2 m2: çözücüye yalnız beyaz listedeki biçimler (PNG, JPEG, GIF, WebP) gider; biçim dosyanın baştaki imzasından
    // anlaşılır ve okuyucuya açıkça verilir (adı .png olan SVG ya da ICO SVG/ICO çözücüsüne hiç varmaz). Başkası boş.
    static QByteArray beyazListeBicimi(const QString& yol);
    // Başlığın boyu R2 sınırlarının (KENAR_AZAMI, PIKSEL_AZAMI) içinde mi.
    static bool boyutKabul(QSize saklanan);
    // A2 m3: Qt PNG/GIF/WebP'yi tam boyda çözüp sonra küçültür (setScaledSize çözücüde küçültmez; JPEG küçültür).
    // TAM_COZUM_BAYT'ı aşan böyle bir çözüm süreç genelinde tek tek yapılır: iki büyük resmin tepe belleği
    // toplanmaz. Kapak çözümü (kapakGoruntusu) de buradan geçer.
    // Ölçüm (istemci dalgası m4; 2026-12-21, Qt 6.8 linux-arm64, 6400×6400 = 40,96 MP, 300×300'e setScaledSize, tepe
    // RSS artışı): PNG +157 MB (çözücü ScaledSize desteklemiyor: tam çözüm), JPEG +3..11 MB (DCT ölçekleme). WebP bu
    // makinede ölçülemedi (qt6-imageformats eklentisi kurulu değil); ölçekli çözdüğü doğrulanmadan sırada kalır: en
    // kötü durumda büyük bir WebP bekler, bellek toplanmaz.
    static constexpr qint64 TAM_COZUM_BAYT = 32LL * 1024 * 1024;
    static QImage sirayliOku(QImageReader& okuyucu, QSize saklanan);
    // Aynı anda süren büyük tam çözümlerin en çoğu (sınama) ve sıfırlanması.
    static int enCokEszamanliTamCozum();
    static void eszamanliTamCozumSifirla();

signals:
    void hazir(const QString& yol, QSize boyut);
    void basarisiz(const QString& yol);

private:
    static QString anahtar(const QString& yol, QSize boyut);
    void bitti(const QString& yol, QSize boyut, const QImage& resim);

    QCache<QString, QImage> onbellek_;
    QSet<QString> suren_;
    QSet<QString> basarisiz_;
    QThreadPool havuz_;
    int cozmeSayisi_ = 0;
};

// Tam ekran resmin çizimi (QML KitapResmi; ResimPenceresi): `yol`daki resmi ResimOnbellegi'nden en çok `istenen` boyda
// (piksel; R12: ekranın 2 katı, tamEkranIstegi ile kısılır) ister ve öğenin kutusuna QSGImageNode ile (doğrusal süzgeç) çizer. Çözme iş
// parçacığında; hazır olunca `durum` Hazir, `resimBoyutu` çözülen boy (oranı yerleşim için). Çözülemezse Hata.
class KitapResmi : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString yol READ yol WRITE setYol NOTIFY yolDegisti)
    Q_PROPERTY(QSize istenen READ istenen WRITE setIstenen NOTIFY istenenDegisti)
    Q_PROPERTY(QSize resimBoyutu READ resimBoyutu NOTIFY durumDegisti)
    Q_PROPERTY(Durum durum READ durum NOTIFY durumDegisti)
    // Kullanıcının yakınlaştırması (ResimPenceresi.olcek, 1–6) ve süzgeç kararı (keskinMi; sınama için okunur).
    Q_PROPERTY(qreal olcek READ olcek WRITE setOlcek NOTIFY olcekDegisti)
    Q_PROPERTY(bool keskin READ keskin NOTIFY keskinDegisti)

public:
    enum Durum { Yok, Yukleniyor, Hazir, Hata };
    Q_ENUM(Durum)

    explicit KitapResmi(QQuickItem* ebeveyn = nullptr);
    QString yol() const { return yol_; }
    void setYol(const QString& yol);
    QSize istenen() const { return istenen_; }
    void setIstenen(QSize boyut);
    QSize resimBoyutu() const { return resim_.size(); }
    Durum durum() const { return durum_; }
    qreal olcek() const { return olcek_; }
    void setOlcek(qreal o);
    bool keskin() const { return keskin_; }
    // Tam ekran isteği (R12, Görev 9 I2): oran korunarak en çok 8192 px kenar ve önbellek sınırının yarısı (bayt, 4
    // bayt/piksel); geçersizse aynen.
    static QSize tamEkranIstegi(QSize istek);
    // Süzgeç kararı (N-I1): keskin piksel yalnız kullanıcı yakınlaştırması 3×'i aşınca ve resim mantıksal pikselde
    // (gorunenGenislik / resimGenislik) 3 katından çok büyütülmüşken; aygıt piksel oranı karara girmez.
    static bool keskinMi(qreal gorunenGenislik, int resimGenislik, qreal olcek)
    {
        return resimGenislik > 0 && olcek > 3 && gorunenGenislik / resimGenislik >= 3;
    }

signals:
    void yolDegisti();
    void istenenDegisti();
    void durumDegisti();
    void olcekDegisti();
    void keskinDegisti();

protected:
    QSGNode* updatePaintNode(QSGNode* eski, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& yeni, const QRectF& eski) override;

private:
    void iste();
    void suzgeciGuncelle();

    QString yol_;
    QSize istenen_;
    QImage resim_;
    QString resimAnahtari_;   // resim_'in yolu + istek boyu: önbellekten düşse de elde tutulur, yeniden istenmez
    Durum durum_ = Yok;
    bool dokuKirli_ = false;
    qreal olcek_ = 1;
    bool keskin_ = false;
};

} // namespace kelam
