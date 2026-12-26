#pragma once

// Sunucuda artık bulunmayan (eşitleme her cihazda kapatıldı ya da sunucu yedekten döndü) ama bu cihaza inmiş eklenen
// kitabın metinleri. Android YalnizBuradaMetinleri ile aynı adlar ve aynı metinler; birini değiştirirsen ikisini değiştir.

#include <QString>

namespace kelam::YalnizBuradaMetinleri {

inline const QString KART = QStringLiteral("Yalnız bu cihazda");
inline const QString ACIKLAMA = QStringLiteral("Yalnız bu cihazda; sunucuda kopyası yok");
inline const QString SIL_METNI = QStringLiteral(
    "Bu kitabın sunucuda kopyası yok, yalnız bu cihazda duruyor. Silinsin mi? Notların ve vurguların silinmez, ama "
    "kitabı yeniden eklemek için dosyası sende olmalı.");
// Paketi bu cihazda olmayan (rafta gösterilmeyen) kitap bir nottan ya da işaretten açılmak istendi.
inline const QString DOSYASI_YOK = QStringLiteral("Bu kitabın dosyası ne bu cihazda ne de sunucuda var.");

} // namespace kelam::YalnizBuradaMetinleri
