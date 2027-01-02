#pragma once

#include <QByteArray>
#include <QString>

namespace kelam {

// Külliyatın parmak izi: <corpusKoku>/corpus/ altındaki her dosyanın göreli yolu + bayt boyu + değişme zamanı (ms),
// sıralı satırların SHA-1'i (onaltılı), dosya sayısı ve KELAM_SURUM: "<sha1>|<sayı>|<sürüm>". corpusKoku
// Kulliyat::kok()'tür (corpus/ ve covers/ içeren Herkul kökü). Külliyat depodan canlı okunur (git pull): herhangi bir
// parça dosyası değişince iz değişir. Biçim sürümünü çağıran ekler (önbelleğin kendi sürümü). Yalnız stat (~6 bin
// dosya): iş parçacığında çağrılır. Fırlatmaz.
QByteArray kulliyatParmakIzi(const QString& corpusKoku);

} // namespace kelam
