#pragma once

// Eklenen kitabın tablo yerleşimi (plan R6, R11): sütun sınırları (ızgara sığar mı), satır sınırları ve sayfalara
// bölünebilen satır grupları, ızgaranın çizgileri. Yazıyı dizmez: hücre yazısının ölçülerini (en az / en çok genişlik,
// verilen genişlikteki yükseklik) Dizgici verir; kart düzenini de Dizgici kurar (hücreler sıradan paragraf gibidir).
// Saf işlevler; iş parçacığı güvenli.
//
// Izgara mı kart mı (sırasıyla):
//   - hücre sayısı > IZGARA_HUCRE_AZAMI (Android'deki sınır, 300) → kart;
//   - cizim::sutunGenislikleri yok (en az genişlikler sığmıyor) → kart;
//   - sayfalı kipte bir satır grubu kutudan yüksek → kart (Dizgici sorar: R6 "sayfadan uzun ızgara satırı").
// Sınırlar tam piksele yuvarlanır: 1 px çizgiler bulanık çizilmez. Hücrenin iç boşluğu (yatay 0,4 em, dikey 0,25 em)
// çizgiyi de içerir: çizgi hücrenin sol/üst kenarındaki pikseldedir, yazı ondan iç boşluk kadar içeridedir.

#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QList>
#include <QRectF>

#include <optional>

namespace kelam::tablo {

inline constexpr int IZGARA_HUCRE_AZAMI = 300;

struct Olculer {
    qreal yatayBosluk = 0;   // hücre iç boşluğu (0,4 em)
    qreal dikeyBosluk = 0;   // (0,25 em)
    qreal enAzSinir = 0;     // sütunun en az genişliği (3 em)
    qreal enAzTavan = 0;     // en az genişliğin tavanı (12 em)
};

// Hücre yazısının (iç boşluksuz) genişlikleri.
struct HucreOlcusu {
    qreal enAz = 0;    // en uzun bölünmez sözcük
    qreal enCok = 0;   // tek satır
};

// Tablonun hücreleri okuma sırasıyla (Blok::herAkis'in sırası): satır satır, satırda verildiği sırayla.
int hucreSayisi(const Tablo& t);

// Sütun sınırları (sutunSayisi + 1 değer, ilki 0, artan, tam piksel, sonuncusu ≤ genislik); ızgara sığmıyorsa yok.
// olculer hücre sırasıyla. Sütunun en az / en çok değeri yalnız sutunAyir = 1 hücrelerden (iç boşlukla); hiç yoksa enAzSinir.
std::optional<QList<qreal>> sutunSinirlari(const Tablo& t, const QList<HucreOlcusu>& olculer, qreal genislik, const Olculer& o);

struct IzgaraHucresi {
    int sira = 0;   // hücre sırası (okuma sırası)
    int satir = 0, sutun = 0, satirAyir = 1, sutunAyir = 1;
    bool baslik = false;
    QRectF kutu;    // tablo koordinatlarında (tablonun sol üstü 0, 0); çizgiler kenarlarında
    QRectF yazi;    // yazının yeri: iç boşluktan sonra, dikeyde ortalı; genişliği yaziGenisligi
};

struct Izgara {
    QList<qreal> sutunlar;   // sütun sınırları
    QList<qreal> satirlar;   // satır sınırları (satır sayısı + 1, ilki 0, tam piksel)
    QList<IzgaraHucresi> hucreler;
    QList<int> grupSonlari;   // bölünmez satır gruplarının sonları (son satır + 1), artan; sonuncusu satır sayısı
    qreal genislik() const { return sutunlar.isEmpty() ? 0 : sutunlar.last(); }
    qreal yukseklik() const { return satirlar.isEmpty() ? 0 : satirlar.last(); }
};

// Hücrenin yazı genişliği: kapsadığı sütunların toplamı − 2 × yatay boşluk (en az 1).
qreal yaziGenisligi(const QList<qreal>& sutunlar, const TabloHucresi& h, const Olculer& o);

// Izgara: satır yükseklikleri cizim::satirYukseklikleri ile (hücre yüksekliği = yazı + 2 × dikey boşluk), sonra
// yukarı yuvarlanır. yaziYukseklikleri hücre sırasıyla (boş hücrede 0). Grup: hiçbir hücrenin satır kapsamının
// kesmediği en kısa ardışık satırlar (rowspan'lı hücre tek sayfada kalır).
// Satır yükseklikleri kurulamazsa (satır sayısı cizim::satirYukseklikleri'nin sınırını aşan düşman paket: hücresiz
// satırlar) boş döner; çağıran kart düzenine düşer (A2 m1; Android KitapBloklari'nın boş dönüşü).
std::optional<Izgara> izgaraKur(const Tablo& t, const QList<qreal>& sutunlar, const QList<qreal>& yaziYukseklikleri,
                                const Olculer& o);

// [basSatir, sonSatir) satırlarındaki hücrelerin çizgileri (tablo koordinatlarında, 1 px, orta hat n + 0,5): her
// hücrenin dört kenarı; çakışan ve bitişik parçalar birleşir. Tablonun sağ kenarı ile parçanın alt kenarı içeride kalır.
QList<SusCizgisi> izgaraCizgileri(const Izgara& g, int basSatir, int sonSatir);

}   // namespace kelam::tablo
