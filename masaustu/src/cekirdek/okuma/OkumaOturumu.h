#pragma once

// Okuma oturumu (ReaderViewModel.saveReadingSession'ın kuralları + boşta kalma): saatle sınanabilir durum
// makinesi; yazımı çağıran yapar (dönen Oturum → VeriVekili::oturumYaz).
//
//   Kapali ──ac──▶ Okuyor ──duraklat──▶ Duraklatildi ──devam──▶ Okuyor
//                    │  ▲
//         boşta>10dk │  │ etkinlik / devam
//                    ▼  │
//                   Bosta
//
// Kurallar:
//  - Oturum süresi < EN_AZ_MS (5 sn) ise yazılmaz (Oturum dönmez). Yazılan oturumdan sonra başlangıç hemen
//    sona çekilir: aynı süre iki kez sayılmaz. bosalt kısa süreyi yazmaz ve başlangıcı da değiştirmez (süre
//    birikmeye devam eder; Android'deki 5 dk'lık yükleme gibi).
//  - Son etkinlikten BOSTA_MS (10 dk) geçmişse oturum son etkinlik anında biter: o andaki duraklat/kapat/bosalt
//    oturumu son etkinlikte keser, etkinlik() ise biten oturumu döndürüp yeni oturumu o anda başlatır. Ara
//    boşaltmalar boşta geçen süreyi en çok BOSTA_MS kadar sayabilir (10 dk dolmadan bilinemez).
//  - bosalt (5 dk'da bir) = duraklat + devam. Boşaltma başlangıcı son etkinliğin ötesine çekebilir; ardından
//    boşta biten oturumun aralığı negatif olur ve yazılmaz (EN_AZ_MS'den kısa sayılır).
//  - Duraklatildi durumunda etkinlik yok sayılır (pencere pasif); devam yeni oturum başlatır.
//
// Bölümler (Aşama 3, C4; bolum() o anki bölüm sırası, bilinmiyorsa −1; işlev verilmezse hep −1):
//  - Aralık her başladığında (ac, devam, boştan dönen etkinlik, yazılan boşaltmadan sonra başlangıcın sona
//    çekilmesi) ve atla()'da aralığın başlangıç bölümü o anki bolum() olur (−1 olabilir).
//  - "Son etkinlik bölümü" aralık başlarken ve her etkinlik()'te (biten oturum hesaplandıktan SONRA) o anki bolum()
//    olur: okuyucu yeni bölümü etkinlik()'ten önce yazar, boşta biten oturum bir önceki etkinliğin bölümünde biter.
//  - bolumBilindi(): açılış eşzamansızdır (ac'ta bölüm henüz −1); okuyucu her inişte çağırır, yalnız −1 olan
//    başlangıç ve son etkinlik bölümlerini doldurur; süreye ve duruma dokunmaz.
//  - Dönen Oturum: basBolum = aralığın başlangıç bölümü, −1 ise o anki bolum(); sonBolum = boşta biten oturumda
//    son etkinlik bölümü, öbürlerinde dönüş anındaki bolum().
//
// Arayüz notu: etkinlik() biten oturumu döndürür (brief'te void idi); aksi hâlde boşta biten oturum ancak bir
// sonraki çağrıya kadar saklanıp iki oturum birden dönmek gerekirdi.

#include <QString>

#include <functional>
#include <optional>

namespace kelam {

struct Oturum {
    QString kitap;
    qint64 bas = 0, son = 0;
    int basBolum = -1, sonBolum = -1;   // 0 tabanlı bölüm sırası; −1 bilinmiyor
    bool operator==(const Oturum&) const = default;
};

class OkumaOturumu {
public:
    static constexpr qint64 EN_AZ_MS = 5000, BOSTA_MS = 600000, BOSALTMA_MS = 300000;

    explicit OkumaOturumu(std::function<qint64()> saat, std::function<int()> bolum = {});

    // Bütün dönüşler [[nodiscard]]: dönen Oturum yazılmalıdır (Karar 5a: VeriVekili::oturumYaz). Açık bir oturum
    // varken ac() önce onu kapat() kurallarıyla bitirir ve döndürür; sessizce düşürülmez.
    [[nodiscard]] std::optional<Oturum> ac(const QString& kitap);
    [[nodiscard]] std::optional<Oturum> kapat();
    [[nodiscard]] std::optional<Oturum> duraklat();
    void devam();
    [[nodiscard]] std::optional<Oturum> etkinlik();
    [[nodiscard]] std::optional<Oturum> bosalt();
    // Okuyor: şimdiye dek biriken aralığı yazmadan atar; aralık şimdiden başlar (son etkinlik ve etkin süre değişmez).
    // Tek cihazda açık (§5.5): kaydetmeyen dönemde biriken okuma kaydı, kaydetmeye dönünce yazılmaz.
    void atla();
    // Açık oturumda başlangıç ve son etkinlik bölümlerinden −1 olanlara o anki bolum()'ü yazar (yalnız bunlar).
    void bolumBilindi();

    bool acik() const { return durum_ != Durum::Kapali; }
    QString kitap() const { return kitap_; }
    // Canlı okuma (masaüstü Orman Task 14; ForestLiveReading): kitabın açıldığı an, açılıştan bu yana etkin okuma
    // süresi ve şu an okunuyor mu.
    // Okunuyor: açık, duraklatılmamış ve son etkinlikten BOSTA_MS geçmemiş (henüz hiçbir çağrı fark etmese de). Etkin
    // süre yazılan oturumlardan bağımsızdır (boşaltma onu bölmez); okunurken an'a dek, boşta son etkinliğe dek sayar.
    qint64 acilis() const { return acilis_; }
    qint64 etkinSure() const;
    bool okuyor() const;

private:
    enum class Durum { Kapali, Okuyor, Duraklatildi, Bosta };
    // Okuyor durumundaki oturumun t anındaki bitişi (boştaysa son etkinlik).
    qint64 bitis(qint64 t) const;
    int bolum() const { return bolum_ ? bolum_() : -1; }
    // t anında biten oturum (Okuyor durumunda; boştaysa son etkinlikte, son etkinliğin bölümüyle biter).
    std::optional<Oturum> oturumBitti(qint64 t) const;
    std::optional<Oturum> oturum(qint64 son, int sonBolum) const;
    void basla(qint64 t);

    // Okuyor durumundan çıkarken (duraklat, boşta, kapat) o okumanın etkin süresi biriktirilir; bitis'e dek.
    void etkinBiriktir(qint64 bitis);

    std::function<qint64()> saat_;
    std::function<int()> bolum_;
    Durum durum_ = Durum::Kapali;
    QString kitap_;
    qint64 bas_ = 0;
    qint64 sonEtkinlik_ = 0;
    int basBolum_ = -1;          // sürmekte olan aralığın başlangıç bölümü
    int sonEtkinlikBolumu_ = -1;
    qint64 acilis_ = 0;
    qint64 etkinBas_ = 0;      // sürmekte olan okumanın başı (Okuyor iken)
    qint64 etkinToplam_ = 0;   // açılıştan bu yana biten okumaların süresi
};

} // namespace kelam
