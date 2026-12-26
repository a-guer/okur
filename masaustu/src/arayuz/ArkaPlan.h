#pragma once

// Pencere arka planı: tuvaldeki `background-color: zemin; background-image: desen` (kök öğe). desen'deki her
// `radial-gradient(circle at x% y%, renk 0, transparent d%)` CSS kurallarıyla, piksel başına kayan noktada
// hesaplanır: yarıçap başvuru kutusunun en uzak köşesine uzaklık (farthest-corner), renk alfası 0'dan d'ye
// doğrusal düşer (CSS öncül çarpımlı ara değer = aynı rengin alfa 0'ı), katmanlar sondan başa kaynak-üstü (ilk
// leke en üstte). 8 bite inerken 8×8 Bayer titreşimi eklenir: Chrome degradeleri titreştirir; düz yuvarlama koyu
// temada renk kayan halkalar (kuşak) yapıyordu (ölçüldü). Satırlar iş parçacıklarına bölünür.
//
// `tasma`: öğe pencereden her yanda bu kadar taşar; desen yine pencere kutusuna (öğe − tasma) göre kurulur.
// Cam panelleri bu öğenin bölgesini bulanıklaştırdığı için pencere kenarında bulanıklık şeffafa düşmez.
//
// `okumaTemasi` (0 Aydınlık, 1 Sepya, 2 Karanlık; -1 çerçeve): okuma ekranı üstteyken zemin okuyucu paletinin sayfa
// rengi, lekeler onun vurgu tonlarıdır (zeminDegerleri); lekelerin yeri ve durağı çerçeveninki kalır. Çubukların ve
// panellerin camı bu öğeyi bulandırdığından okuma temasına kendiliğinden uyar (CamPanel okumaTemasiDegisti'yi dinler).

#include "arayuz/Tema.h"

#include <QImage>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class ArkaPlan : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal tasma READ tasma WRITE tasmaAyarla NOTIFY tasmaDegisti)
    Q_PROPERTY(int okumaTemasi READ okumaTemasi WRITE okumaTemasiAyarla NOTIFY okumaTemasiDegisti)

public:
    explicit ArkaPlan(QQuickItem* ebeveyn = nullptr);

    // boyut piksellik görüntü; desen başvuru kutusuna (görüntünün piksel koordinatlarında) göre kurulur.
    static QImage goruntu(const QSize& boyut, const QRectF& basvuru, const TemaDegerleri& tema);

    // goruntu'ye giden değerler: okumaTemasi < 0 ise çerçeveninki aynen; değilse zemin ve leke renkleri okuyucudan.
    static TemaDegerleri zeminDegerleri(const TemaDegerleri& cerceve, int okumaTemasi);

    void paint(QPainter* p) override;

    qreal tasma() const { return tasma_; }
    void tasmaAyarla(qreal tasma);
    int okumaTemasi() const { return okumaTemasi_; }
    void okumaTemasiAyarla(int tema);

signals:
    void tasmaDegisti();
    void okumaTemasiDegisti();

private:
    qreal tasma_ = 0;
    int okumaTemasi_ = -1;
};

} // namespace kelam
