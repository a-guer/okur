#pragma once

// Bakış bağlamı (Android sozluk/istemci/Baglam.kt) ve önbellek anahtarı (SozlukDeposu.bakAnahtari).

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QStringView>

namespace kelam {

// kelime, baglam içinde kelimeBasi'nda başlar; sol/sag 8, genisSol/genisSag 40 karakter (UTF-16), kelimenin
// kendisi dışarıda kalır. Konum ve kelime sonu baglam sınırlarına kırpılır.
BakIstegi bakIstegi(const QString& baglam, int kelimeBasi, const QString& kelime);

// Bakış önbelleğinin (bak, ifade) sürümü; anahtarın türüne eklenir. Sunucunun kelime bulması değişince artar: önceki sürümün
// kaydı (ESKI_BAKIS_SURUMU) emin de olsa yeniden sorulur, yalnız sunucuya ulaşılamayınca ya da yapay zekâ cevap
// vermeyince gösterilir ve emin ya da yapay zekânın verdiği cevap gelince silinir. Telefonda SozlukDeposu.kt BAKIS_SURUMU.
inline constexpr QStringView BAKIS_SURUMU = u"2";
inline constexpr QStringView ESKI_BAKIS_SURUMU = u"";   // ilk sürümün anahtarında sürüm yoktu

// "bak<sürüm>|" + gucluAnahtar(sol) + "|" + gucluAnahtar(kelime) + "|" + gucluAnahtar(sag): aynı kelime farklı dar
// bağlamda ("Birinci Söz" / "Söz Birinci") ayrı kayıttır. İlk sürümün anahtarı buydu, şimdikinin önekidir: hangi cümlede
// bakıldığını söylemez.
QString darBakAnahtari(const BakIstegi& istek, QStringView surum);
// Bakışın anahtarı: darBakAnahtari + "|" + gucluAnahtar(genisSol) + "|" + gucluAnahtar(genisSag). Sunucu geniş çevreye göre seçer
// ("Abdullah b. Ebû Bekir" / "Abdullah b. Ebû Evfâ").
QString bakAnahtari(const BakIstegi& istek);
// Anahtarı (bakAnahtari ya da ifadeAnahtari) verilen kaydın cümlesi istek'inki mi. Seçilen öbekte kitaptaki yerin çevresi anahtarınkinden
// ayrı kesilmiştir ve paragrafı aşabilir: ortak kısımları tutmalı, toplamları en az 16 harf olmalıdır. İlk sürümün bakış anahtarı ve
// iki yanı boş çevre cümlesini söylemez.
bool ayniCumledeMi(const QString& anahtar, const BakIstegi& istek);

} // namespace kelam
