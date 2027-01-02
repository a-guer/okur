#pragma once

#include <QString>

namespace kelam {

struct Bolum;

// Seçimin gösterim metni (kopya; Android `HerkulSecimMetni.kt` `secimGosterimi` ile aynı kural). Eklenen kitabın bölüm
// metninde bloklar ve tablo hücreleri ayraçsız bitişiktir ("değergüneş"): bölüm metninin [bas, son) aralığı (kırpılır),
// içindeki blok ve hücre sınırlarına ayraç konarak döner — aynı satırın hücreleri arasında " | ", bloklar ve tablo
// satırları arasında satır sonu (önceki karakter zaten boşluksa konmaz). Ayraç yalnız aralığın içindeki sınıra konur;
// tek blok ya da hücre içindeki aralık bölüm metninin aynısıdır. Depolanan seçim metni ve ofsetler değişmez.
QString secimGosterimi(const Bolum& bolum, int bas, int son);

// Çözülen aralık kayıtlı seçimle örtüşüyor mu (k5 dalga 2 denetimi Minor 2): bölüm metninin [bas, son) aralığı (kırpılır)
// boşluklar (Kotlin isWhitespace, NBSP dahil: Android secimOrtusur ile aynı küme; CapaCozucu::bosluk) dışında [secili]
// ile aynıysa ve boş değilse true. Çapa çözücü olağanlaştırılmış (boşluksuz) metinde aradığı
// için çözülen aralık kayıtlı sözden yalnız boşlukla ayrılabilir; Notlar kartı ve Defter sözü bu tek kuralla
// [secimGosterimi]'ne geçer.
bool secimOrtusur(const Bolum& bolum, int bas, int son, const QString& secili);

// Gösterim metninin ekran okuyucu biçimi (k5 dalga denetimi Minor 4): hücre ayracı " | " ", " olur ("dikey çizgi" diye
// okunmasın). Erişim adlarında [secimGosterimi]'nin çıktısı yerine bu kullanılır.
QString erisimMetni(const QString& gosterim);

} // namespace kelam
