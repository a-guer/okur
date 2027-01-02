#pragma once

// QML görüntü sağlayıcıları. QML tekili `Goruntuler` ilk kullanıldığında motoruna ekler (main.cpp ya da sınama
// kurulumu gerekmez); adresleri de o kurar (kapakAdresi, golgeAdresi, kagitDokusuAdresi) ve gölge ölçülerini verir (golgeOlcusu):
//
//   image://kapak/<yaricap oranı>/<kapak dosya adresi, yüzde kodlu>
//     Kapak resmi istenen boyutta (Image.sourceSize; Qt bunu aygıt piksel oranıyla çarpar), 2:3 kutuya ortadan
//     kırpılmış (CSS object-fit: cover) ve köşeleri yuvarlatılmış (yarıçap = oran × genişlik; saydam köşe).
//     Kırpma ve küçültme okurken yapılır (QImageReader; JPEG'de DCT ölçekleme): ızgarada kopya başına tek doku,
//     köşe için etki/maske katmanı yok. Image { asynchronous: true } ile iş parçacığında çalışır.
//
//   image://golge/<yaricap>/<bulanik>/<oy>/<r>/<g>/<b>/<alfa>
//     CSS `box-shadow: 0 <oy>px <bulanik>px renk` gölgesinin 9 parçalı (BorderImage) kaynağı: küçük bir kutunun
//     gölgesi, kutunun içi saydam (CSS'teki gibi gölge yalnız kutunun dışında). Kenar dilimleri köşenin etkisinden
//     (yarıçap + 2.5σ) uzakta kesildiğinden germe kayıpsızdır (kalan hata < 1 düzey). Bütün kapaklar aynı adresi
//     kullanır: tek doku, MultiEffect yok. Ölçüler GolgeOlcusu'ndadır (QML KutuGolgesi Goruntuler.golgeOlcusu'ndan alır).

#include <QColor>
#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace kelam {

// Kapak dosyası → boyut'ta, köşe yarıçapı yaricapOrani × genişlik. Dosya okunamazsa boş görüntü.
QImage kapakGoruntusu(const QString& yol, const QSize& boyut, qreal yaricapOrani);

// 9 parçalı gölge ölçüleri (mantıksal piksel). Görüntü (kutu + 2·pay)²; kutu görüntünün ortasında, pay kadar
// içeride. ust/alt/sol/sag: kutunun kenarından içeri doğru dilim kesimleri (BorderImage border = pay + bunlar).
// Hedef kutu en az (ust + alt) × (sol + sag) olmalı; küçükse BorderImage köşeleri sıkıştırır.
struct GolgeOlcusu {
    qreal yaricap = 18, sigma = 16, oy = 12;
    qreal pay = 0, kutu = 0, ust = 0, alt = 0, sol = 0, sag = 0;
    static GolgeOlcusu hesapla(qreal yaricap, qreal bulanik, qreal oy);   // σ = bulanik / 2 (CSS)
};

QImage golgeGoruntusu(const GolgeOlcusu& olcu, const QColor& renk, qreal alfa);

class KapakSaglayici : public QQuickImageProvider {
public:
    KapakSaglayici();
    QImage requestImage(const QString& kimlik, QSize* boyut, const QSize& istenen) override;
};

class GolgeSaglayici : public QQuickImageProvider {
public:
    GolgeSaglayici();
    QImage requestImage(const QString& kimlik, QSize* boyut, const QSize& istenen) override;
};

// "kapak", "golge" ve "kagit-dokusu" (KagitDokusu.h) sağlayıcılarını ekler (motor sahiplenir). Varsa dokunmaz.
void goruntuSaglayicilariniKur(QQmlEngine& motor);

class Goruntuler : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    static Goruntuler* create(QQmlEngine* motor, QJSEngine*);   // sağlayıcıları motora ekler

    // kapak boşsa boş adres.
    Q_INVOKABLE QString kapakAdresi(const QUrl& kapak, qreal yaricapOrani) const;
    Q_INVOKABLE QString golgeAdresi(qreal yaricap, qreal bulanik, qreal oy, const QColor& renk) const;
    Q_INVOKABLE QString kagitDokusuAdresi(bool koyu) const;
    // {pay, kutu, ust, alt, sol, sag}
    Q_INVOKABLE QVariantMap golgeOlcusu(qreal yaricap, qreal bulanik, qreal oy) const;

private:
    // Özel: QML varsayılan kurucuyu create()'e yeğler (qqmlprivate.h singletonConstructionMode); sağlayıcılar
    // yalnız create() ile eklenir.
    Goruntuler() = default;
};

} // namespace kelam
