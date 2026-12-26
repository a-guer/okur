#pragma once

// Vurgu renkleri (Android ui/reader/ReaderHighlightPalette.kt, yalnız varsayılan palet: kullanıcı paletleri
// eşitlenmiş ayardan okunmaz). Yeni vurgu yuva başvurusu saklar ("@highlight-slot:<n>:<alfa>"), eski kayıtlar
// düz "#RRGGBB"/"#AARRGGBB" ya da adlı renk ("sari") olabilir.

#include "cekirdek/isaret/IsaretBelgeleri.h"

#include <QColor>
#include <QString>
#include <QStringList>

#include <optional>

namespace kelam {

inline const QStringList VARSAYILAN_PALET = {QStringLiteral("#D6C58D"), QStringLiteral("#CFA09A"),
                                             QStringLiteral("#A7B59D"), QStringLiteral("#9DAFC1"),
                                             QStringLiteral("#B2A198"), QStringLiteral("#AFB0AC")};
inline const QString NOT_RENGI = QStringLiteral("#40D6C58D");          // DefaultReaderHighlightColorWithAlpha
inline const QString BOLUM_NOTU_RENGI = QStringLiteral("#00000000");   // newSectionNoteSession

// readerHighlightColorReference: yuva [0, 5]'e kırpılır; alt çizgi "FF", diğerleri "40" alfalı.
QString renkBasvurusu(int yuva, const QString& tur);
// readerHighlightSlotForColor: geçerli yuva başvurusunun yuvası; değilse rengin RGB'si (#RGB, #ARGB, #RRGGBB,
// #AARRGGBB, büyük/küçük harf duyarsız) paletteki bir yuvanınkiyle aynıysa o yuva; değilse boş.
std::optional<int> renkYuvasi(const QString& renk);
// Not metne "Not al"la düşülmüş mü (rengi NOT_RENGI), yoksa rengi palette olan bir vurgunun notu mu. NOT_RENGI'nin RGB'si
// ilk yuvanınkidir, bu yüzden ayrıca sayılır. Bölüm notu ve palette olmayan (eski, adlı) renk vurgusuzdur.
bool vurgusuz(const Isaret& i);
// Metne dolgu çizilmez (Görev 9, §7.1): bölüm notu ve "Not al"ın kaydı (rengi tam NOT_RENGI). İşareti yalnız 📓'tür.
// Palette olmayan eski renk boyar (goldSoft), vurgusuz sayılsa da.
bool metinBoyanmaz(const QString& tur, const QString& renk);
// Çizim rengi (resolveReaderHighlightColor + Color.parseColor): yuva başvurusu ya da RGB'si paletteki bir yuvanınki
// olan renk (metin kırpılır, '#' isteğe bağlı) → paletteki renk + saklanan alfa (yoksa opak); palette olmayan tam
// "#RRGGBB"/"#AARRGGBB" → kendisi; başka her şey ("sari", '#'sız ya da boşluklu paletsiz hex, bozuk başvuru, boş)
// → goldSoft (açık #FFDDC07E, koyu #FF8A6F3A).
QColor renkCoz(const QString& renk, bool koyu);

// Kendiliğinden vurgu rengi (tasarım §7.10, P29): `sayfaVurgulari`nda (vurgunun başladığı kitap sayfasının işaretleri)
// kullanılmayan ilk yuva (0–5); altısı da kullanılmışsa en son oluşturulan vurgunun (oluşturma, eşitse anahtar) yuvası + 1
// (mod 6). Yalnız rengi palette olan `highlight` sayılır: altı çizgi, vurgusuz kayıt (bölüm notu, "Not al"ın NOT_RENGI'si)
// ve palette olmayan (eski, adlı) renk sayılmaz. Boş sayfada 0.
int siradakiRenkYuvasi(const QList<Isaret>& sayfaVurgulari);

// Paletin yuvalarının adları (ekran okuyucu, menü, Defter; tek kaynak, m10).
inline const QStringList VURGU_RENK_ADLARI = {QStringLiteral("Sarı"), QStringLiteral("Gül"), QStringLiteral("Yeşil"),
                                              QStringLiteral("Mavi"), QStringLiteral("Kahve"), QStringLiteral("Gri")};

// Vurgu notunun rengi (§7.10, Görev 9b): yuvanın doygun tonu. Açık kâğıtta (Aydınlık, Sepya) koyu, karanlıkta açık; iki
// kâğıtta da yüzeye karşı ≥ 4,5:1 (kenar, karanlık temada vurgunun alt çizgisi, Defter'deki not kartının kenarı). Yuva
// [0, 5]'e kırpılır.
QColor vurguKenarRengi(int yuva, bool koyu);
// Not kartının zemini: kenar renginin `yuzey` üstünde %16 karışımı. Üstündeki mürekkep ve soluk yazı (yer tutucu)
// (okuyucu paletinin murekkep'i) okunaklı kalır (≥ 4,5:1, sınanır).
QColor vurguZeminRengi(int yuva, const QColor& yuzey, bool koyu);

} // namespace kelam
