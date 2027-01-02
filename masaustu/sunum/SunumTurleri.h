#pragma once

// Okur'un denetleyicilerinin kayıt yazmayan kuruluşları. Okur'dakilerin öntanımlı kurucuları bütün vekillere bağlanır
// (konum, oturum, süre, işaret, Anytype); Sunum'un QML'i yalnız buradaki türleri kullanır (tst_sunum bunu denetler).

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/LugatDenetleyici.h"
#include "arayuz/OkuyucuDenetleyici.h"

#include <QtQml/qqmlregistration.h>

namespace kelam {

// Yalnız saat verilir: konum, oturum, okunan bölüm ve süre bağları boştur, yazılacak yer yoktur.
class SunumOkuyucusu : public OkuyucuDenetleyici {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit SunumOkuyucusu(QObject* ebeveyn = nullptr);
};

// Uygulamayla gelen kitaplar. Durum (kaldığın yer), eklenen kitaplar ve grup rafı yoktur.
class SunumKutuphanesi : public KutuphaneModeli {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit SunumKutuphanesi(QObject* ebeveyn = nullptr);
};

class SunumLugati : public LugatDenetleyici {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit SunumLugati(QObject* ebeveyn = nullptr);
};

} // namespace kelam
