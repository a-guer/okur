#pragma once

// İşaret düzenleme planı ve konumları. Android kaynakları:
//   araligiDegistir/araligiKaldir  domain/model/AnnotationNoteEditPlanner.kt (replaceRange/removeRange)
//   planiHazirla                   ReaderViewModel.withLocators + ReadingRepositoryImpl.applyAnnotationEdit
//   vurguKonumlari                 ui/reader/HighlightAnchorResolver.kt createHighlightLocatorPair
//   secimKonumlari                 herkul/reader/HerkulBookReader.kt selectionInfo
//   yeniNot                        ReaderViewModel.addNote (seçimden; renk NOT_RENGI, kesişme kırpılmaz)
//   yeniBolumNotu                  herkul/notes/SectionNoteAutosave.kt newSectionNoteSession
//   yeniYerImi                     ReaderViewModel.addBookmark
// Konum metinleri anahtar sırası Android'deki gibi elle yazılır (QJsonObject anahtarları sıralar).
// Ofsetler Bolum::metin içinde UTF-16 birimidir.

#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

#include <utility>

namespace kelam {

struct IsaretPlani {
    QList<Isaret> silinen, guncellenen, eklenen;
    bool bos() const { return silinen.isEmpty() && guncellenen.isEmpty() && eklenen.isEmpty(); }
};

// P44 ("not kaybolmaz", Görev 9b düzeltme turu 1): metni boyamayan kayıtlar ("Not al", bölüm notu) plana hiç girmez;
// notlu işaret korunur (kırpılmaz, silinmez) ve yeni işaret yalnız onunla çakışmayan parçalara düşer (korunmayanAraliklar;
// parça yoksa plan boş). Gerisi Android'deki gibi:
// Aynı kitap, bölüm ve türdeki (bas ≥ 0, son > bas) kesişen işaretler: solu taşan [eski.bas, bas)'a kısalır
// (anahtar ve not kalır), sağı da taşıyorsa [son, eski.son) notsuz kalıntı eklenir; yalnız sağı taşan
// [son, eski.son)'a kısalır; tamamen örtülen silinir. Sınırı değişenlerin konumları boşalır, seçili metni
// yeniden alınır. Sonra yeni işaret eklenir (not boş, olusturma = guncelleme = simdi). Eklenenlerin anahtarı
// boştur (planiHazirla verir). Geçersiz aralık (bas < 0, son ≤ bas, son > uzunluk) boş plan verir.
// Sıralar: silinen girdi sırasıyla, güncellenen başa göre, eklenen başa sonra sona göre.
IsaretPlani araligiDegistir(const QList<Isaret>& mevcut, const QString& bolumMetni, const QString& kitap, int bolum,
                            int bas, int son, const QString& tur, const QString& renk, qint64 simdi);
// araligiDegistir'in aynısı, yeni işaret eklemeden. `silinecek`: kaldırılması istenen (Sil, soru sorulmuş) işaretin
// anahtarı; notlu olsa da planlanır.
IsaretPlani araligiKaldir(const QList<Isaret>& mevcut, const QString& bolumMetni, const QString& kitap, int bolum,
                          int bas, int son, const QString& tur, const QString& silinecek = {});
// [bas, son)'un aynı kitap, bölüm ve türdeki notlu (korunan, P44) işaretlerle çakışmayan parçaları, sırayla: yeni işaret
// bunlara düşer. Boşsa seçim tümüyle notlu işaretlerin içindedir.
QList<std::pair<int, int>> korunmayanAraliklar(const QList<Isaret>& mevcut, const QString& kitap, int bolum, int bas,
                                               int son, const QString& tur);
// Güncellenen ve eklenenlere vurguKonumlari (href = konum::href(bolum)) ve guncelleme = simdi; eklenenlere
// yeniAnahtar(). Silinenler değişmez.
void planiHazirla(IsaretPlani& plan, const QString& bolumMetni, int bolum, qint64 simdi);

// createHighlightLocatorPair: uçlar metne kırpılır; exact = secili (boşsa aralık); prefix öncesindeki 32,
// suffix son'dan sonraki 32; progression = bas / max(1, uzunluk). Sıra: version, href (boş değilse),
// textPosition, textLength, exact, prefix, suffix, progression. (baş konumu, son konumu).
std::pair<QString, QString> vurguKonumlari(const QString& metin, int bas, int son, const QString& secili,
                                           const QString& href);
// selectionInfo: exact = aralığın metni; progression = basılı sayfa sayısı > 1 ise sira/(sayisi-1), değilse 0.
// Sıra: version, textPosition, textLength, exact, prefix, suffix, progression, href.
std::pair<QString, QString> secimKonumlari(const Bolum& b, int bas, int son, int basiliSira, int basiliSayisi);

Isaret yeniNot(const Bolum& b, const QString& kitap, int bas, int son, int basiliSira, int basiliSayisi,
               const QString& metin, qint64 simdi);
// "Not al"ın taslağı (Görev 9, §7.1): yeniNot gibi (seçimin aralığı ve alıntısı, NOT_RENGI, not boş), son konumun
// textPosition'ı not noktası `nokta` (seçimin bittiği cümlenin sonu; seçimin sonuyla metnin sonu arasına kırpılır).
// endPosition seçimin sonu kalır: çapalama alıntıyla yapılır.
Isaret notAlTaslagi(const Bolum& b, const QString& kitap, int bas, int son, int nokta, int basiliSira, int basiliSayisi,
                    qint64 simdi);
// bas = son = ofset; iki konum = sayfa konumu (konum::olustur); secili "", renk BOLUM_NOTU_RENGI, tur section.
Isaret yeniBolumNotu(const Bolum& b, const QString& kitap, int ofset, int basiliSira, int basiliSayisi,
                     const QString& metin, qint64 simdi);
// Sayfanın notlarının sırası (tasarım §7.10): Defter ve Anytype'ta önce vurgusuz notlar (IsaretRenkleri vurgusuz:
// bölüm notu, "Not al", palette olmayan renk) oluşturma sırasıyla, altında vurgu notları vurgunun metindeki yerine göre
// (bolum, bas, son). Eşitlikte anahtar: eşitlemeler arası belirleyici. notSirasindaOnce bu sıranın karşılaştırıcısıdır
// (KitapSayfasiPlani bütün kitabın notlarını onunla dizer, sonra sayfalara ayırır).
bool notSirasindaOnce(const Isaret& a, const Isaret& b);
// Not taşıyan (Isaret::notlu) ya da bölüm notu olan işaretlerin anahtarları, notSirasindaOnce sırasıyla. Notsuz vurgu
// Defter'de satır açmaz: listede yoktur.
QStringList sayfaNotSirasi(const QList<Isaret>& isaretler);

// position = karakterKonumu(ofset), locatorJson = sayfa konumu, title "s. <basılı no>" (basılı sayfa
// numarası yoksa "Bölüm <bölüm+1>, sayfa <basılı sıra+1>").
YerImi yeniYerImi(const Bolum& b, const QString& kitap, int ofset, int basiliSira, int basiliSayisi, qint64 simdi);

} // namespace kelam

Q_DECLARE_METATYPE(kelam::IsaretPlani)
