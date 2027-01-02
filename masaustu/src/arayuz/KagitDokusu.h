#pragma once

// Kâğıt dokusu (Ayarlar.kagitDokusu): kâğıdın üstüne, yazının altına döşenen 256 × 256 dikişsiz kare. Koddan üretilir
// (sabit tohum): hep aynıdır, dosyası yoktur. Açık temada siyah (alfa 0–6), koyuda beyaz (alfa 0–4):
// gövde karşıtlığı en kötü noktada da 7'nin üstünde kalır (tst_kagit_dokusu).
//
//   image://kagit-dokusu/acik ve /koyu — adresi Goruntuler.kagitDokusuAdresi verir.

#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

namespace kelam {

inline constexpr int DOKU_KENARI = 256, DOKU_ALFASI_ACIK = 6, DOKU_ALFASI_KOYU = 4;

QImage kagitDokusuUret(bool koyu);   // Format_ARGB32_Premultiplied
QImage kagitDokusu(bool koyu);       // aynısı, kip başına bir kez üretilip saklanır

class KagitDokusuSaglayici : public QQuickImageProvider {
public:
    KagitDokusuSaglayici();
    QImage requestImage(const QString& kimlik, QSize* boyut, const QSize& istenen) override;
};

} // namespace kelam
