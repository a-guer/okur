#pragma once

// Basılı sayfanın ve TDV maddesinin ekranda kaldığı süre (kayıt tasarımı B4–B11). Telefonun SureSayaci.kt'siyle aynı sonucu
// verir: ortak örnekler e2e/src/test/resources/sure-ornekleri.json (tests/tst_sureler.cpp).
//
// Zamanlayıcı yoktur: süre görünüm bırakılırken, örtülürken ya da uzun aradan sonraki ilk dokunuşta hesaplanır. Süre tekdüze
// saatle ölçülür, duvar saati yalnız günü seçer. Son etkinlikten sonra en çok BOSTA_MS sayılır; ses çalarken sayfada bu sınır
// yoktur. Açık madde sayfayı durdurur; birlikte görünen maddeler (öbek penceresi) süreyi eşit paylaşır.
//
// Yalnız GUI iş parçacığından çağrılır; `yaz` da orada koşar, diske dokunmamalıdır (SureDeposu::ekle dokunmaz). Süre paylaşımı
// kapalıyken bu nesne ve SureDeposu hiç kurulmaz: ölçüm ve kayıt yoktur.

#include <QDate>
#include <QHashFunctions>
#include <QList>
#include <QString>
#include <QTimeZone>

#include <functional>
#include <memory>
#include <variant>

namespace kelam {

// Ekrandaki basılı sayfa: kitabın kimliği, bölümün sırası (0'dan) ve basılı sayfa numarası.
struct SayfaYeri {
    QString kitap;
    int bolum = 0;
    int sayfa = 0;
    bool operator==(const SayfaYeri&) const = default;
};
inline size_t qHash(const SayfaYeri& y, size_t tohum = 0) { return qHashMulti(tohum, y.kitap, y.bolum, y.sayfa); }

// TDV metni ekranda olan madde: maddenin kimliği ve başlığı.
struct TdvMaddesi {
    QString kimlik;
    QString baslik;
    bool operator==(const TdvMaddesi&) const = default;
};

// Biten bir görünümün bir okuma gününe (19.00'da döner, yyyy-MM-dd) düşen süresi.
struct SayfaSuresi {
    QString gun;
    SayfaYeri yer;
    qint64 ms = 0;
    bool operator==(const SayfaSuresi&) const = default;
};
struct MaddeSuresi {
    QString gun;
    QString kimlik;
    QString baslik;
    qint64 ms = 0;
    bool yeniBakis = true;   // false: süre o gün zaten sayılmış bakışa eklenir
    bool operator==(const MaddeSuresi&) const = default;
};
using SureParcasi = std::variant<SayfaSuresi, MaddeSuresi>;

// Bilgisayar uyurken durmuş sayan tekdüze saat (ms): kapağı kapalı geçen gece okuma sayılmasın.
qint64 uykusuzTekduzeMs();

class SureSayaci {
public:
    // Daha kısa görünüm (hızlı çevirme, yanlış dokunuş) yazılmaz.
    static constexpr qint64 SAYFA_EN_AZ_MS = 3'000;
    static constexpr qint64 MADDE_EN_AZ_MS = 1'000;
    static constexpr qint64 BOSTA_MS = 300'000;

    SureSayaci(std::function<qint64()> tekduze, std::function<qint64()> duvar, std::function<QTimeZone()> bolge,
               std::function<void(const SureParcasi&)> yaz);

    // Ekrandaki basılı sayfa ya da yan yana iki sayfa (soldaki önce). Aynı sayfalar sürer; boş liste (numarasız sayfa) bırakmaktır.
    void sayfa(const QList<SayfaYeri>& yerler);
    // Sayfa ekrandan kalktı ya da örtüldü (TDV maddesi dışında bir pencere, arka plan).
    void sayfayiBirak();

    // Maddenin TDV metni ekranda: Lügat paneli, büyük pencere ya da Kelimeler ekranı; hepsi aynı maddede toplanır. Metin
    // geldikten sonra ve yalnız TDV maddesi olan kelimede çağrılır. Ekrandaki madde yeniden verilirse sürer.
    // Panelden büyük pencereye geçerken önce maddeyiBirak(), büyüğün metni gelince ayniBakis ile bu: son kapanan madde aynıysa
    // bakış sürer, sayısı bir daha artmaz ve alt sınıra toplamla bakılır.
    void madde(const QString& kimlik, const QString& baslik, bool ayniBakis = false);
    // madde()nin birkaç maddelisi: TDV metinleri birlikte ekranda. Ekranda kalanın bakışı sürer, listeden çıkanınki biter.
    void maddeler(const QList<TdvMaddesi>& liste, bool ayniBakis = false);
    // TDV metni ekrandan kalktı. Yeniden açılan madde yeni bir bakıştır ("kez").
    void maddeyiBirak();

    // Dokunuş, kaydırma ya da tuş.
    void etkinlik();
    void sesliOkuma(bool acik);
    // Okur sayfanın yanında başka işte (not yazıyor): süre işlemez, görünüm sürer (yalnız masaüstünde).
    void beklet(bool beklesin);

private:
    struct Gorunum;
    using GorunumListesi = QList<std::shared_ptr<Gorunum>>;

    void hesapla();
    void bitir(Gorunum& g);

    const std::function<qint64()> tekduze_;
    const std::function<qint64()> duvar_;
    const std::function<QTimeZone()> bolge_;
    const std::function<void(const SureParcasi&)> yaz_;

    std::shared_ptr<Gorunum> sayfa_;
    GorunumListesi maddeler_;
    GorunumListesi sonMaddeler_;   // son kapananlar: birinin büyüğü açılırsa bakış ondan sürer
    bool sesli_ = false;
    bool bekliyor_ = false;
    qint64 sonHesap_ = 0;
    qint64 sonEtkinlik_ = 0;
};

} // namespace kelam
