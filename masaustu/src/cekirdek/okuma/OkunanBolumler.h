#pragma once

// Okunan bölüm kaydı (Anytype Aşama 1, tasarım §6.2): bir bölümün bir sayfası okuma ekranında kesintisiz
// ≥ 10 sn göründüyse o bölüm okunmuş sayılır. Kayıt `okunan_bolum` / "<bookId>:<bolumSira>" belgesi
// {bookId, bolum, ilk, son} (ms; tam sayı). Cihazlar arası birleşme HLC-LWW'ye ek olarak ilk = en küçük,
// son = en büyük (okunanBolumBirlestir; EsitlemeMotoru::kayitUygula). bolum, kitabın bölüm dizisindeki sıradır
// (OkuyucuDenetleyici::bolum, Isaret::bolum ve KitapSayfasiPlani::planla'nın `okunan` kümesiyle aynı).

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"

#include <QJsonObject>
#include <QSet>
#include <QString>

#include <optional>

namespace kelam {

namespace okunan_bolum {
inline const QString NS = QStringLiteral("okunan_bolum");
constexpr qint64 ESIK_MS = 10'000;   // bir sayfanın kesintisiz görünme süresi
constexpr qint64 SON_ARALIGI_MS = 300'000;   // aynı bölümün `son` güncellemesi arası en az (kısma)

QString anahtar(const QString& kitap, int bolum);
}

// Bir bölümün okunduğunu yazar (yerel yazım; Depo işleminde). Kayıt yoksa ya da silinmişse {ilk = son = simdi};
// varsa ilk korunur (en küçük), son = en büyük; canlı kaydın son'undan SON_ARALIGI_MS geçmediyse hiçbir şey yazılmaz
// (kısma; giden'e de girmez). Yazıldıysa true. SQL hatasında DepoHatasi.
class OkunanBolumYazici {
public:
    OkunanBolumYazici(Depo& depo, Hlc& hlc) : depo_(depo), hlc_(hlc) {}
    bool yaz(const QString& kitap, int bolum, qint64 simdi);

private:
    Depo& depo_;
    Hlc& hlc_;
};

// İki belgenin birleşimi: ilk = en küçük, son = en büyük; bookId/bolum a'dan. Eksik/sayı olmayan ilk-son o tarafta yok sayılır.
QJsonObject okunanBolumBirlestir(const QJsonObject& a, const QJsonObject& b);

// Kitabın okunmuş bölüm sıraları (silinmiş ve başka kitabın kayıtları sayılmaz; bozuk belge atlanır).
QSet<int> okunanBolumler(const Depo& depo, const QString& kitap);

// Sayfa görünme süresi izleyicisi (saf, saat dışarıdan): aynı sayfa kesintisiz ESIK_MS görününce bir kez bildirir.
// gorundu: sayfa değiştiyse (kitap, bolum ya da sayfa) süre sıfırlanır; aynıysa süre sürer. birak: görünüm kesildi
// (pencere pasif, kitap kapandı, kaydetmeyen kip). Aynı görünüm için ikinci bildirim yoktur.
class BolumGorunumIzleyici {
public:
    struct Okundu { QString kitap; int bolum; };
    void gorundu(const QString& kitap, int bolum, int sayfa, qint64 simdi);
    void birak();
    std::optional<Okundu> kontrol(qint64 simdi);
    bool izliyor() const { return izliyor_; }

private:
    bool izliyor_ = false;
    bool bildirildi_ = false;
    QString kitap_;
    int bolum_ = -1;
    int sayfa_ = -1;
    qint64 bas_ = 0;
};

} // namespace kelam
