#pragma once

// Kişi izlerinin QML'e verilen haritaları. Alanlar: kimlik, etiket ("@Ali"), yuva, tur ("vurgu" | "cizgi" | "not" |
// "bolum" | "kelime"), anahtar, alinti, metin (notun tamamı; kelimede kişinin o kelimeye yazdığı notlar), gun ("2 Ocak 2026").

#include "sunum/BolumYerleri.h"
#include "sunum/KisiIstatistigi.h"

#include <QString>
#include <QVariantMap>

namespace kelam::sunum {

// Sunucu tarihleri UTC gün başına indirir: gün UTC'den okunur (yerel saatte bir önceki güne düşmesin). 0 → boş.
QString gunMetni(qint64 utcGunBasi);
QString turAdi(KisiIsareti::Tur tur);
QString turAdi(NotSatiri::Tur tur);
// "12 dk", "3 sa 20 dk"; bir dakikadan azı "1 dk'dan az", hiç yoksa "Süre yok".
QString okumaSuresi(qint64 ms);

} // namespace kelam::sunum
