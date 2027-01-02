#include "arayuz/EsitlemeZamanlayici.h"

#include <QLoggingCategory>
#include <QNetworkInformation>

#include <algorithm>
#include <chrono>

Q_LOGGING_CATEGORY(lcZamanlayici, "kelam.zamanlayici")

namespace kelam {

EsitlemeZamanlayici::EsitlemeZamanlayici(QObject* ebeveyn) : QObject(ebeveyn)
{
    zamanlayici_.setSingleShot(true);
    connect(&zamanlayici_, &QTimer::timeout, this, &EsitlemeZamanlayici::denetle);
}

EsitlemeZamanlayici::EsitlemeZamanlayici(std::function<qint64()> saat, bool zamanlayiciKur, QObject* ebeveyn)
    : QObject(ebeveyn), saat_(std::move(saat)), sanal_(!zamanlayiciKur)
{
    zamanlayici_.setSingleShot(true);
    connect(&zamanlayici_, &QTimer::timeout, this, &EsitlemeZamanlayici::denetle);
}

qint64 EsitlemeZamanlayici::simdi() const
{
    if (saat_)
        return saat_();
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void EsitlemeZamanlayici::baslat()
{
    if (calisiyor_)
        return;
    calisiyor_ = true;
    if (!saat_ && QNetworkInformation::loadDefaultBackend()) {
        QNetworkInformation* bilgi = QNetworkInformation::instance();
        // Tailnet sunucusuna yerel ağda da ulaşılabilir: yalnız "bağlantı yok" çevrimdışı sayılır.
        auto cevrimici = [](QNetworkInformation::Reachability r) { return r != QNetworkInformation::Reachability::Disconnected; };
        cevrimici_ = cevrimici(bilgi->reachability());
        connect(bilgi, &QNetworkInformation::reachabilityChanged, this,
                [this, cevrimici](QNetworkInformation::Reachability r) { agDurumu(cevrimici(r)); });
    } else if (!saat_) {
        qCInfo(lcZamanlayici) << "Ağ durumu arka ucu yok; ağ her zaman var sayılır.";
    }
    iste(QStringLiteral("acilis"));
}

void EsitlemeZamanlayici::durdur()
{
    calisiyor_ = false;
    erteleme_.reset();
    zamanlayici_.stop();
}

void EsitlemeZamanlayici::gidenDegisti()
{
    if (!calisiyor_)
        return;
    erteleme_ = simdi() + ERTELEME_MS;   // her değişiklik sessizlik süresini yeniden başlatır
    kur();
}

void EsitlemeZamanlayici::kitapKapandi()
{
    if (calisiyor_)
        iste(QStringLiteral("kitap"));
}

void EsitlemeZamanlayici::agDurumu(bool cevrimici)
{
    const bool geldi = cevrimici && !cevrimici_;
    cevrimici_ = cevrimici;
    if (calisiyor_ && geldi) {
        erteleme_.reset();   // bekleyen değişiklik de bu istekle gider
        iste(QStringLiteral("ag"));
    } else {
        kur();
    }
}

void EsitlemeZamanlayici::denetle()
{
    if (!calisiyor_)
        return;
    if (cevrimici_) {
        const qint64 t = simdi();
        if (erteleme_ && t >= *erteleme_) {
            erteleme_.reset();
            iste(QStringLiteral("degisiklik"));
        } else if (t >= sonrakiPeriyodik_) {
            iste(QStringLiteral("periyodik"));
        }
    }
    kur();
}

void EsitlemeZamanlayici::iste(const QString& neden)
{
    sonrakiPeriyodik_ = simdi() + ARALIK_MS;
    emit esitle(neden);
    kur();
}

void EsitlemeZamanlayici::kur()
{
    if (sanal_ || !calisiyor_)
        return;
    if (!cevrimici_) {
        // Çevrimdışı: vadesi geçmiş istekler beklemeye devam eder; zamanlayıcı kurulmaz (0 ms'lik yeniden kurma
        // döngüsü işlemciyi yakardı). Ağ gelince agDurumu tek istek üretir ve zamanlayıcıyı yeniden kurar.
        zamanlayici_.stop();
        return;
    }
    qint64 hedef = sonrakiPeriyodik_;
    if (erteleme_)
        hedef = std::min(hedef, *erteleme_);
    zamanlayici_.start(int(std::clamp<qint64>(hedef - simdi(), 0, ARALIK_MS)));
}

} // namespace kelam
