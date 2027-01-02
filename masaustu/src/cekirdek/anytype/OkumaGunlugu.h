#pragma once

// 📖 Okuma günlüğünün SAF hesaplayıcısı (Aşama 3 Ek §4.1; ruling A3-1: C9, K3, K10–K13). G/Ç yapmaz (yerelKatkilar
// yalnız Depo'yu okur): Okur'un `okuma_kaydi` belgelerinden gün × cihaz katkılarını çıkarır, sayfanın eşleme kaydındaki
// katkılarla birleştirir ve ay başına bir paragraf bloğunun satırlarını üretir.
//
// Satır (birebir, iki istemci aynı baytı yazar): `<g Aaa yyyy> · <süre> · <başlangıç> → <bitiş>[ · Kitabı bitirdin
// [(N. okuma)]]`. Tarih kisa_tarih::gun(QDate) (tek ay tablosu KisaTarih.cpp'de). Süre dakikaya en yakın yuvarlanır;
// yuvarlanmış dakika 0 ise süre parçası yoktur (K11). Gün eşiği ise ham ms toplamına bakar (GUN_ESIGI_MS).
//
// Bu başlık EslemeKaydi.h'yi İÇERMEZ (K13): EslemeKaydi.h günlük türleri için bunu içerir; `ozet` yalnız .cpp'de.

#include "cekirdek/kulliyat/Modeller.h"

#include <QDate>
#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QTimeZone>

namespace kelam {
class Depo;
}

namespace kelam::anytype {

// Günün toplamı (bütün cihazlar, ham ms) bunun altındaysa satır yazılmaz; bitirme günü hariç.
inline constexpr qint64 GUN_ESIGI_MS = 60'000;

// Bir cihazın bir gündeki okuması (`okuma_kaydi` belgesinin karşılığı). Bölüm bilinmiyorsa −1.
struct GunKatkisi {
    qint64 sure = 0;       // duration, ms
    qint64 basZaman = 0;   // startTime, ms
    int basBolum = -1;     // startChapter
    qint64 sonZaman = 0;   // endTime, ms
    int sonBolum = -1;     // endChapter
    bool operator==(const GunKatkisi&) const = default;
};

// Gün (`yyyy-MM-dd`, yazan cihazın yerel günü) → cihaz özeti (cihazOzeti) → katkı.
using GunlukKatkilari = QMap<QString, QMap<QString, GunKatkisi>>;

// Bir bitirme (Ek §4.3; KitapOzellikleri): anı (ms) ve o anda eşiği geçiren bölümün sırası — bitirme anını veren
// `okunan_bolum` kaydının bölümü; bilinmiyorsa (eski kayıt) −1. Durum, bu bölümün bitirmeden sonraki devamını yeniden
// okuma saymaz. Eşleme kaydında "bt" öğesi `[an, bölüm]` (eski tek değerli `an` da okunur).
struct Bitirme {
    qint64 an = 0;
    int bolum = -1;
    bool operator==(const Bitirme&) const = default;
};

// Cihaz kimliğinin kayıtta tutulan özeti: ozet(cihaz, 8).
QString cihazOzeti(const QString& cihaz);

// `kitap`ın canlı `okuma_kaydi` kayıtları. Anahtar `bookId:yyyy-MM-dd:cihaz` sağdan çözülür (kitap kimliği ':' içerir,
// cihaz kimliği içermez; K12): `^(.*):(\d{4}-\d{2}-\d{2}):([^:]+)$`. Uymayan anahtar, geçersiz tarih, başka kitap ve
// bozuk kayıt (duration/startTime/endTime sayı değil ya da duration eksi) atlanır. Bölüm alanı yoksa, sayı değilse
// ya da eksiyse −1.
GunlukKatkilari yerelKatkilar(const kelam::Depo& depo, const QString& kitap);
// Bütün kitapların katkıları tek geçişte (kitap → katkılar; aynı süzgeç): kitap başına yerelKatkilar depoyu her kitapta tarardı.
QHash<QString, GunlukKatkilari> butunYerelKatkilar(const kelam::Depo& depo);

// (gün, cihaz) iki yanda da varsa süresi büyük olan (eşitse yereldeki), yalnız birindeyse o (A3-19): yereldeki satır öbür
// cihazın bayat kopyası olabilir, kayıttaki uzun süreyi kısaltmaz.
GunlukKatkilari katkilariBirlestir(const GunlukKatkilari& yerel, const GunlukKatkilari& kayitta);

// Bir ayın paragraf bloğu: `ay` = `yyyy-MM`, satırlar tarih sırasıyla.
struct GunlukAyi {
    QString ay;
    QStringList satirlar;
    bool operator==(const GunlukAyi&) const = default;
};

// Ay blokları, artan tarih sırasıyla (C9). `bitirmeler` sıralı birleşik bitirme anları (ms; KitapOzellikleri'nin
// bitirmeleriBirlestir çıktısı): i. bitirmenin okuma sırası i + 1; günü, an bir katkının [basZaman, sonZaman] aralığındaysa
// (uçlar dahil) o katkının gün anahtarı (birden çoksa en erken gün; geçersiz gün anahtarı ve başlangıcı bilinmeyen,
// basZaman <= 0 katkı sayılmaz), değilse `dilim`deki tarihi (A3-15: katkılar kayıtta ortak olduğundan dilimleri farklı iki
// cihaz aynı satırları yazar). Gün toplamı
// GUN_ESIGI_MS'nin altındaki gün yazılmaz (bitirme günü hariç; katkısız bitirme günü süresiz satırdır). Başlangıç adı:
// basZaman'ı en küçük ve basBolum ≥ 0 olan katkının bölümü; bitiş: sonZaman'ı en büyük ve sonBolum ≥ 0 olanınki (K10;
// eşitlikte cihaz özeti sırasında ilki). Ad bolumAraligi(bolumler, i, i); aralık dışı sıra adsız. Geçersiz gün
// anahtarı ve dilimde geçersiz çıkan bitirme atlanır; aynı güne iki bitirme düşerse sonuncunun sırası yazılır.
QList<GunlukAyi> gunlukAylari(const GunlukKatkilari& katkilar, const QList<kelam::Bolum>& bolumler,
    const QList<qint64>& bitirmeler, const QTimeZone& dilim);

// Tek satır. Ad boşsa o uç yok; iki ad eşitse tek ad; ikisi de boşsa ok ve adlar yok. okumaSirasi 0: bitirme günü
// değil; 1: " · Kitabı bitirdin"; N ≥ 2: " · Kitabı bitirdin (N. okuma)".
// Geçersiz tarih: boş dize.
QString gunSatiri(const QDate& tarih, qint64 sureMs, const QString& basAdi, const QString& sonAdi, int okumaSirasi);

// "35 dk", "1 sa 10 dk", "2 sa"; yuvarlanmış dakika (ms + 30 sn) / 1 dk ≤ 0 ise boş.
QString sureMetni(qint64 ms);

}  // namespace kelam::anytype
