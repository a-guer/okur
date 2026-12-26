#pragma once

// Kaldığın yer (locator v2) ve eski konum biçimleri. Android'deki kaynaklar:
//   olustur      HerkulBookReader.locatorJson        (anahtar sırası: version, textPosition, textLength, exact,
//                                                      prefix, suffix, progression, href)
//   geriYukle    ReaderViewModel.restorePosition      (href'ten bölüm; lumi_reader_position; ilerlemeden bölüm)
//   coz          HerkulBookReader.resolve              (alıntı önce, konum sonra, ilerleme en son)
//   sayfaSirasi  HerkulBookReader.pageOf
//   ilerleme     ReaderSavedProgress.calculateSavedReadingProgress
// Ofsetler Bolum::metin içinde UTF-16 birimidir (QString ile aynı). Hiçbir işlev fırlatmaz; bozuk girdi
// boş/varsayılan sonuca düşer.

#include "cekirdek/kulliyat/Modeller.h"

#include <QString>

#include <optional>

namespace kelam::konum {

QString href(int bolum);                                   // "OEBPS/chapter-%04d.xhtml"
// '#' öncesinde (?:^|/)chapter-([0-9]{4})\.xhtml$ (ReadingPositionResolver.CHAPTER_HREF; Java \d ASCII'dir).
std::optional<int> hreftenBolum(const QString& href);

// Sayfanın başındaki ham ofsetin konumu. basiliSira/basiliSayisi bölümdeki basılı sayfa sırası ve sayısı
// (basılı sayfası olmayan bölümde 0/1): sayısı > 1 ise progression = sira/(sayisi-1), değilse konum/uzunluk.
QString olustur(const Bolum& bolum, int ham, int basiliSira, int basiliSayisi);

struct Baslangic {
    int bolum = 0;
    QString konumJson;   // coz'a verilecek konum; boş olabilir (yalnız ilerlemeden bölüm başı)
};
// Kayıtlı konumdan açılış bölümü. konumJson nesne olarak ayrışmazsa → ilerlemeden bölüm, konum boş;
// "type":"lumi_reader_position" → chapterIndex ve {progression: chapterFraction, textPosition:
// characterOffset, href} biçimine çevrilmiş konum; href aralıkta bir bölümse o bölüm, değilse ilerlemeden
// bölüm (konum aynen kalır).
Baslangic geriYukle(const QString& konumJson, double ilerleme, int bolumSayisi);

// Konumun bölüm metnindeki ofseti [0, uzunluk]: "exact" varsa önce alıntıyla (CapaCozucu), sonra
// textPosition, sonra progression × uzunluk. Hiçbiri yoksa ya da JSON bozuksa boş.
std::optional<int> coz(const QString& bolumMetni, const QString& konumJson);

// Ham ofsetin bölümdeki basılı sayfa sırası: başı (blok + dipnot başlarının en küçüğü) ≤ ham olan son sayfa.
int sayfaSirasi(const Bolum& bolum, int ham);

// Kitap ilerlemesi [0, 1]: (bölüm + (sayfa + 1) / sayfaSayisi) / bolumSayisi.
double ilerleme(int bolum, int bolumSayisi, int sayfa, int sayfaSayisi);

} // namespace kelam::konum
