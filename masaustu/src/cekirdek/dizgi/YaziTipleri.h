#pragma once

// Uygulama yazı tipleri (:/yazitipleri/). Lora, Literata ve Plus Jakarta Sans değişken yazı tipleridir
// (Lora yalnız `wght` 400–700; optik boy ekseni yok):
// ağırlık `wght` ekseniyle, Literata'nın optik boyu `opsz` ekseniyle (tarayıcının
// `font-optical-sizing: auto` davranışı: opsz = piksel boyu) verilir (Qt 6.7+ setVariableAxis).
// Herkul Souven'in ağırlıkları ayrı dosyalardır (Light, Regular, Demi, Italic, Light Italic).
// Boyutlar pikseldir (QFont::setPixelSize; en yakın tam sayıya yuvarlanır).
// yukle() GUI iş parçacığında bir kez çağrılır; sonra QFont'lar her iş parçacığında kurulabilir.

#include <QFont>
#include <QString>

namespace kelam {

enum class GovdeYazisi { Literata, HerkulSouven, Lora };

struct YaziTipleri {
    // :/yazitipleri/* kaydeder; bir dosya ya da beklenen aile eksikse false. Herkul aileleri yoksa (OFL geri düşüş,
    // özel varlık paketi olmayan derleme) Lora'ya eşlenir.
    static bool yukle();
    // Gövde yazısı; agirlik 100–900 (Herkul Souven'de <350 Light, <500 Regular, ≥500 Demi).
    static QFont govde(GovdeYazisi yazi, qreal px, int agirlik = 400, bool egik = false);
    static QFont arayuz(qreal px, int agirlik = 400);   // Plus Jakarta Sans, wght
    static QFont arapca(qreal px);                      // Herkul (Shaikh Hamdullah) Mushaf

    static QString literataAilesi();
    static QString loraAilesi();
    static QString govdeAilesi(GovdeYazisi yazi);   // QML için normal ağırlığın ailesi (Lora / Literata / Souvenir)
    static QString arayuzAilesi();
    static QString arapcaAilesi();
};

} // namespace kelam
