#pragma once

// Bir ekran sayfasında kişilerin izlerinin çizimi: dizilmiş sayfa + kişilerin bölümdeki yerleri → kutular, alt çizgiler
// ve satır etiketleri. Saftır; dizgiye dokunmaz (hiçbir şey yer tutmaz), KisiKatmani çizer.
//
//   vurgu          yazının arkasında dolgu, altında düz çizgi
//   altı çizili    yalnız düz çizgi
//   bakılan kelime dolgu, altında kesik çizgi
//   "Not al" notu  cümlenin sonunda ince dik imleç
//   bölüm notu     metinde iz yok; etiketi bölümün başındadır
//
// Üst üste binenler: dolgular parçalara bölünüp karışır ve yazıyı okunur bırakacak kadar soluklaşır (dolgular); çizgiler
// alt alta şeritlere iner, şerit yetmeyince aynı şeridi sırayla paylaşır (kimsenin rengi örtülmez). Etiket satır başınadır: o satırda başlayan bütün izler, önce notlar.

#include "cekirdek/dizgi/Dizgici.h"
#include "sunum/BolumYerleri.h"

#include <QColor>
#include <QLineF>
#include <QList>
#include <QRectF>
#include <QString>

#include <functional>
#include <optional>

namespace kelam::sunum {

struct KisiYerleri {
    QString id, etiket;
    int yuva = 0;
    KisiBolumuP yerler;
};

struct SayfaIzi {
    QString kimlik, etiket;
    int yuva = 0;
    KisiIsareti isaret;
    QList<QRectF> kutular;     // yazının boyunda, satır satır; "Not al"da imlecin kutusu
    QList<QLineF> cizgiler;    // üst kenarı; kalınlığı CIZGI_KALINLIGI
    QList<QRectF> parcalar;    // çizgilerin çizilenleri: kesik çizginin dolu yerleri; ortak şeritte yalnız bu ize düşenler
    bool notlu() const { return isaret.tur != KisiIsareti::Tur::Kelime; }
    bool dolgulu() const { return isaret.tur == KisiIsareti::Tur::Vurgu || isaret.tur == KisiIsareti::Tur::Kelime; }
};

struct SatirEtiketi {
    qreal ust = 0, alt = 0;    // satırın kutusu (sayfa y'si)
    QList<int> izler;          // SayfaIzleri::izler sıraları: önce notlar, kişilerin sırasıyla
    int kisiSayisi = 1;        // farklı kişi
    bool notlu = false;
};

struct SayfaIzleri {
    QList<SayfaIzi> izler;
    QList<SatirEtiketi> etiketler;   // yukarıdan aşağı
};

constexpr qreal CIZGI_KALINLIGI = 2;
constexpr qreal IMLEC_ENI = 2, IMLEC_BASI = 8;   // çift: tam piksele oturur

SayfaIzleri sayfaIzleri(const EkranSayfasi& sayfa, const QList<KisiYerleri>& kisiler);

struct DolguParcasi {
    QRectF kutu;
    QColor renk;
    bool yuvarlak = false;   // tek başına duran kelime
};
// Çizilecek dolgular. renk: izin tek başına dolgusu (seçili iz daha koyu verilebilir; görünmeyen iz geçersiz renk);
// yazilar: üstteki yazının renkleri, hepsi her parçada en az 4,5 karşıtlıkta kalır.
QList<DolguParcasi> dolgular(const SayfaIzleri& izler, const std::function<QColor(const SayfaIzi&)>& renk,
                             const QColor& zemin, const QList<QColor>& yazilar);

} // namespace kelam::sunum
