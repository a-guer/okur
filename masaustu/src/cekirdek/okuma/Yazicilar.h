#pragma once

// Masaüstünün yazdığı okuma ad alanları (Plan 2 belge sözleşmesi). Yalnız Depo'nun iş parçacığında (veri iş
// parçacığı) kullanılır; SQL hatasında DepoHatasi fırlatır. Belgelerdeki zaman ve süreler tam sayı yazılır
// (QJsonValue(qint64); çift duyarlı sayı Qt'de "1.7330112e+12" biçimine düşerdi).

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/okuma/KitapDurumu.h"

#include <QString>

#include <optional>

namespace kelam {

// `kitap` / bookId. konumYaz var olan belgeyi okur (yoksa varsayılanlar: isFavorite=false, rafta=true; silinmişse
// rafta=false) ve yalnız readingProgress, locatorJson, lastReadTime=simdi alanlarını değiştirir; isFavorite,
// rafta ve bilinmeyen alanlar olduğu gibi kalır (eklenen `u-` kitapta rafta hep true, denetim I-2). yerelYaz(…, hlc.damga(simdi)).
class KitapYazici {
public:
    // durum anahtarı öneki (+ kitap): bekleyen yazım yalnız sonOkumaYaz ise, üstüne yazıldığı kaydın HLC'si.
    static inline const QString SON_OKUMA_TABANI = QStringLiteral("esitleme.son_okuma.");

    KitapYazici(Depo& depo, Hlc& hlc) : depo_(depo), hlc_(hlc) {}
    KitapDurumu konumYaz(const QString& kitap, const QString& konumJson, double ilerleme, qint64 simdi);
    // Sayfa değişmeden kapanış/pasifleşme (Ruling 8a): depodaki GÜNCEL belgenin yalnız lastReadTime'ı ilerler —
    // okuyucunun açılışta aldığı (bu arada eşitlemeyle eskimiş olabilecek) konum yeniden yazılmaz. Kayıt yoksa,
    // silinmişse ya da konumu yoksa hiçbir şey yazılmaz (nullopt; okuyucu açılış sayfasını konumYaz ile yazar).
    std::optional<KitapDurumu> sonOkumaYaz(const QString& kitap, qint64 simdi);

private:
    Depo& depo_;
    Hlc& hlc_;
};

// `okuma_kaydi` / bookId:yyyy-MM-dd:cihaz (tarih = son'un yerel tarihi) {duration, startTime, endTime}: varsa
// duration += son - bas, endTime = son (startTime kalır), yoksa {son - bas, bas, son}. Bölümler (Aşama 3; 0 tabanlı
// bölüm sırası, −1 bilinmiyor ve yazılmaz): startChapter günün ilk bilinen başlangıç bölümüdür (yoksa basBolum ile
// dolar, varsa korunur), endChapter son bilinen bitiş bölümüdür (sonBolum ≥ 0 ise yazılır). Bilinmeyen alanlar kalır.
// `okuma_araligi` / cihaz:startTime {endTime, bookId} (ReadingRepositoryImpl.recordReadingInterval): bu cihazın
// son aralığı (durum.okuma.son_aralik = anahtar) aynı kitapsa, bas ≥ onun startTime'ı ve bas - onun endTime'ı
// ≤ 120 000 ms ise o aralık uzar (endTime = max); değilse yeni aralık. son ≤ bas → hiçbir şey yazılmaz.
// İkisi tek işlemde yazılır.
class OkumaKaydiYazici {
public:
    static constexpr qint64 ARALIK_BIRLESME_MS = 120000;
    static inline const QString SON_ARALIK = QStringLiteral("okuma.son_aralik");

    OkumaKaydiYazici(Depo& depo, Hlc& hlc, QString cihaz) : depo_(depo), hlc_(hlc), cihaz_(std::move(cihaz)) {}
    void oturumYaz(const QString& kitap, qint64 bas, qint64 son, int basBolum = -1, int sonBolum = -1);

    static QString kayitAnahtari(const QString& kitap, qint64 son, const QString& cihaz);

private:
    Depo& depo_;
    Hlc& hlc_;
    const QString cihaz_;
};

} // namespace kelam
