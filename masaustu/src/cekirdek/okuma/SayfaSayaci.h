#pragma once

// "Sayfa okundu" ölçüsü (renk solması; tasarım 2026-12-26 Okur Sunum §5): sayfa, harf sayısına göre gereken süre kadar ekranda kaldıysa
// okunmuştur. Telefondaki ek kitap sayacının (EkKitapSayaci.kt) süre kuralı ve davranışı; sınamaları da birebir.
//
// Süre sayfa başına bellekte birikir: geri dönülen sayfa kaldığı yerden sürer, bırakılan (ekranda olmayan) süre sayılmaz. Görülen
// metin aralıkları da sayfa başına birikir. UTC günü değişince her şey sıfırlanır: dünkü süre bugünü doldurmaz. Saat dışarıdan
// (tekdüze, ms). Tek iş parçacığında.

#include <QHash>
#include <QList>
#include <QString>
#include <QStringView>

#include <functional>
#include <optional>
#include <utility>

namespace kelam {

// Harf başına 12 ms, en çok 60 sn; taban 5 sn, birkaç satırlık sayfada harf başına 40 ms (en az 1 sn).
qint64 gerekenSureMs(int harf);
// Unicode harf sayısı (rakam, noktalama ve birleşen işaretler sayılmaz).
int harfSayisi(QStringView metin);

class SayfaSayaci {
public:
    // Bölümün ekran sayfası: sıra (yazı ayarıyla değişir) ve başladığı yer (yeniden dizilince başka sayfayla karışmasın).
    struct Sayfa {
        QString kitap;
        int bolum = -1, sira = -1, bas = 0;
        bool operator==(const Sayfa&) const = default;
    };
    using Aralik = std::pair<int, int>;   // [bas, son)
    // Süresi dolmuş sayfa.
    struct Okunan {
        Sayfa sayfa;
        qint64 gun = 0;           // sürenin dolduğu UTC günü
        QList<Aralik> gorulen;    // artan, ayrık
    };

    // Sayfa ekranda ve okunuyor (süre işler). Aynı sayfa yeniden bildirilirse süresi kesilmez; sayfa değiştiyse bırakılan sayfanın
    // birak() sonucu döner. harf: sayfanın harf sayısı, yalnız sayfa bugün ilk görüldüğünde sorulur; 0 ise sayfa hiç dolmaz.
    // gun: bugünün UTC günü.
    QList<Okunan> gorundu(const Sayfa& s, const std::function<int()>& harf, qint64 simdi, qint64 gun);
    // Süresi işleyen sayfanın görünen aralığı.
    void goruldu(int bas, int son);
    // Okuma durdu (pencere geride, sayfa örtülü, boşta): süre durur, sayfa bırakılmaz.
    void dur(qint64 simdi);
    // Sayfa bırakıldı (çevrildi, kitap kapandı). Dolduysa o sayfa; gece yarısı ekrandayken dolmuşsa dünkü günüyle ayrıca.
    QList<Okunan> birak(qint64 simdi);
    // Her şeyi unutur (ayar kapandı).
    void unut();
    const std::optional<Sayfa>& sayfa() const { return acik_; }
    bool isliyor() const { return isliyor_; }

private:
    struct Durum {
        qint64 biriken = 0, gereken = 0;
        QList<Aralik> gorulen;
    };
    friend size_t qHash(const Sayfa& s, size_t tohum) noexcept { return qHashMulti(tohum, s.kitap, s.bolum, s.sira, s.bas); }
    void dolduysaEkle();

    QHash<Sayfa, Durum> durumlar_;
    QList<Okunan> dolanlar_;   // ekrandaki sayfanın dolduğu eski gün; bırakılınca bildirilir
    std::optional<Sayfa> acik_;
    bool isliyor_ = false;
    qint64 baslangic_ = 0;
    qint64 gun_ = -1;
};

} // namespace kelam
