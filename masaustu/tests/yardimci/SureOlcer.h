#pragma once

// Süre sınamaları için ölçü: duvar saati ve sürecin işlemci süresi (bütün iş parçacıkları). Makine başka işlerle
// yüklüyken duvar saati işin kendisinden bağımsız uzar (405 ms ölçülmüş, boşta ~200 ms); işlemci süresi uzamaz.
// Sınır `olcu()`ya uygulanır: ikisinin küçüğü. Boşta ikisi yakın; tek iş parçacıklı işte işlemci süresi diskte
// beklenen süreyi saymaz (külliyat dosyası sayfa önbelleğinde), çok iş parçacıklıda duvar saati küçüktür.

#include <QElapsedTimer>

#include <algorithm>
#include <ctime>

struct SureOlcer {
    QElapsedTimer duvar;
    std::clock_t islemciBasi = 0;

    void baslat()
    {
        islemciBasi = std::clock();
        duvar.start();
    }
    qint64 duvarMs() const { return duvar.elapsed(); }
    qint64 islemciMs() const { return qint64((std::clock() - islemciBasi) * 1000.0 / CLOCKS_PER_SEC); }
    qint64 olcu() const { return std::min(duvarMs(), islemciMs()); }
};
