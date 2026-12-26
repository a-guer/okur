#pragma once

// Türkçe heceleme (tuvaldeki `hyphens: auto`, lang=tr karşılığı). Görünen metne yumuşak tire
// (U+00AD) konacak yerleri verir; bölüm metni değişmez (Dizgici ofset eşlemesiyle ekler).
//
// Kural (TDK hece yapısı V, VC, CV, CVC, VCC, CVCC): iki ünlü arasındaki ünsüzlerden yalnız
// sonuncusu sonraki heceye geçer (0 ünsüz: ünlüler arası, 1: ünsüzden önce, 2: arasından, 3:
// son ünsüzden önce). Sözcük başındaki ünsüz öbeği ilk hecede kalır (tren, spor). Tirenin iki
// yanında en az 2 harf kalır; 6 harften kısa, rakamlı ya da Latin dışı harfli sözcük hecelenmez.

#include <QList>
#include <QString>
#include <QStringView>

namespace kelam {

// Tek sözcükte heceler arası konumlar (konumdaki harften önce tire konabilir), artan sırada.
QList<int> heceSinirlari(QStringView kelime);

// Metindeki bütün sözcükler için tire konumları (metin dizinleri, artan). Sözcük = harf ya da
// rakam dizisi; aradaki her şey (boşluk, noktalama, kesme, biçim karakteri) sözcüğü böler.
QList<int> tireKonumlari(QStringView metin);

} // namespace kelam
