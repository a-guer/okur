#pragma once

// Tek arka plan iş parçacığı (telefonun ArkaYazici.kt'si): işler verildiği sırayla koşar, dosyaya yalnız o dokunur (kilit
// gerekmez). İş yokken 5 saniyede kapanır; zamanlayıcı yoktur. Yok edilirken sıradaki işler bitirilir. İşler istisna fırlatmaz.

#include <QSemaphore>
#include <QThreadPool>

#include <functional>
#include <utility>

namespace kelam {

class ArkaYazici {
public:
    ArkaYazici()
    {
        havuz_.setMaxThreadCount(1);
        havuz_.setExpiryTimeout(5000);
        havuz_.setThreadPriority(QThread::LowestPriority);
    }

    // Beklemeden sıraya koyar.
    void gonder(std::function<void()> is) { havuz_.start(std::move(is)); }

    // Sıradaki işlerden sonra koşar ve bitmesini bekler: GUI iş parçacığından ve işlerin içinden çağrılmaz.
    void bekle(const std::function<void()>& is)
    {
        QSemaphore bitti;
        havuz_.start([&] {
            is();
            bitti.release();
        });
        bitti.acquire();
    }

private:
    QThreadPool havuz_;
};

} // namespace kelam
