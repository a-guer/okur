#include "cekirdek/okuma/SureSayaci.h"

#include "cekirdek/plan/PlanHesabi.h"

#include <QDateTime>
#include <QElapsedTimer>

#include <algorithm>
#include <utility>

#ifdef Q_OS_MACOS
#include <time.h>
#endif

namespace kelam {

struct SureSayaci::Gorunum {
    QList<SayfaYeri> yerler;   // boşsa madde
    TdvMaddesi madde;
    QList<std::pair<QDate, qint64>> gunler;   // zaman sırasıyla
    // Ekranda kaldığı süre; alt sınıra bununla bakılır (paylaşılan sürede gunler'in toplamı daha azdır).
    qint64 ekranda = 0;
    // Bu bakışın yazıldığı günler (panelden büyüğe geçmişse önceki parçası).
    QList<QDate> yazilanGunler;

    void ekle(const QDate& gun, qint64 ms)
    {
        for (auto& [g, toplam] : gunler) {
            if (g == gun) {
                toplam += ms;
                return;
            }
        }
        gunler.append({gun, ms});
    }
};

namespace {

// ms'nin adet eşit parçasından sira'ncısı; tek kalan ms ilkindir.
qint64 pay(qint64 ms, qsizetype adet, qsizetype sira)
{
    const qint64 parca = ms / adet;
    return sira == 0 ? ms - parca * (adet - 1) : parca;
}

template<typename Ekle>
void gunlereBol(qint64 ms, qint64 duvarBitis, const QTimeZone& bolge, const Ekle& ekle)
{
    qint64 bas = duvarBitis - ms;
    while (bas < duvarBitis) {
        const QDate gun = okumaGunu(QDateTime::fromMSecsSinceEpoch(bas, bolge));
        const qint64 donus = QDateTime(gun, QTime(DEVIR_SAATI, 0), bolge).toMSecsSinceEpoch();
        const qint64 son = donus > bas ? std::min(donus, duvarBitis) : duvarBitis;
        ekle(gun, son - bas);
        bas = son;
    }
}

} // namespace

qint64 uykusuzTekduzeMs()
{
#ifdef Q_OS_MACOS
    return qint64(clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1'000'000);   // QElapsedTimer'ınki orada uykuda da işler
#else
    static const QElapsedTimer t = [] {
        QElapsedTimer b;
        b.start();
        return b;
    }();
    return t.elapsed();
#endif
}

SureSayaci::SureSayaci(std::function<qint64()> tekduze, std::function<qint64()> duvar, std::function<QTimeZone()> bolge,
                       std::function<void(const SureParcasi&)> yaz)
    : tekduze_(std::move(tekduze))
    , duvar_(std::move(duvar))
    , bolge_(std::move(bolge))
    , yaz_(std::move(yaz))
{
}

void SureSayaci::sayfa(const QList<SayfaYeri>& yerler)
{
    QList<SayfaYeri> yeni;
    for (const SayfaYeri& y : yerler) {
        if (yeni.size() < 2 && !yeni.contains(y))
            yeni << y;
    }
    if ((sayfa_ ? sayfa_->yerler : QList<SayfaYeri>()) == yeni)
        return;
    sayfayiBirak();
    if (yeni.isEmpty())
        return;
    sayfa_ = std::make_shared<Gorunum>();
    sayfa_->yerler = yeni;
    sonEtkinlik_ = sonHesap_;
}

void SureSayaci::sayfayiBirak()
{
    hesapla();
    if (sayfa_)
        bitir(*sayfa_);
    sayfa_.reset();
}

void SureSayaci::madde(const QString& kimlik, const QString& baslik, bool ayniBakis)
{
    maddeler({{kimlik, baslik}}, ayniBakis);
}

void SureSayaci::maddeler(const QList<TdvMaddesi>& liste, bool ayniBakis)
{
    const auto bul = [](const GorunumListesi& g, const QString& kimlik) -> std::shared_ptr<Gorunum> {
        const auto it = std::find_if(g.cbegin(), g.cend(), [&](const auto& x) { return x->madde.kimlik == kimlik; });
        return it == g.cend() ? nullptr : *it;
    };
    QList<TdvMaddesi> yeni;
    for (const TdvMaddesi& m : liste) {
        if (std::none_of(yeni.cbegin(), yeni.cend(), [&](const TdvMaddesi& y) { return y.kimlik == m.kimlik; }))
            yeni << m;
    }
    if (std::equal(maddeler_.cbegin(), maddeler_.cend(), yeni.cbegin(), yeni.cend(),
                   [](const auto& g, const TdvMaddesi& m) { return g->madde.kimlik == m.kimlik; }))
        return;
    if (yeni.isEmpty())
        return maddeyiBirak();
    hesapla();
    const GorunumListesi onceki = std::exchange(maddeler_, {});
    for (const TdvMaddesi& m : std::as_const(yeni)) {
        std::shared_ptr<Gorunum> g = bul(onceki, m.kimlik);
        if (!g) {
            g = std::make_shared<Gorunum>();
            if (const auto kapanan = ayniBakis ? bul(sonMaddeler_, m.kimlik) : nullptr)
                *g = *kapanan;   // gunler: yazılamayacak kadar kısa kalan parça
            g->madde = m;
        }
        maddeler_ << g;
    }
    for (const auto& g : onceki) {
        if (!maddeler_.contains(g))
            bitir(*g);
    }
    sonMaddeler_.clear();
    sonEtkinlik_ = sonHesap_;
}

void SureSayaci::maddeyiBirak()
{
    if (maddeler_.isEmpty())
        return;
    hesapla();
    for (const auto& g : std::as_const(maddeler_))
        bitir(*g);
    sonMaddeler_ = std::exchange(maddeler_, {});
    sonEtkinlik_ = sonHesap_;
}

void SureSayaci::etkinlik()
{
    const qint64 simdi = tekduze_();
    if (simdi - sonEtkinlik_ > BOSTA_MS)
        hesapla();   // aradaki boşluk sayılmasın; yoksa süre kesintisiz işliyor
    sonEtkinlik_ = simdi;
}

void SureSayaci::sesliOkuma(bool acik)
{
    if (acik == sesli_)
        return;
    hesapla();
    sesli_ = acik;
    sonEtkinlik_ = sonHesap_;
}

void SureSayaci::beklet(bool beklesin)
{
    if (beklesin == bekliyor_)
        return;
    hesapla();
    bekliyor_ = beklesin;
    sonEtkinlik_ = sonHesap_;
}

// Son hesaptan bu yana geçen süreyi işleyen görünüme (madde açıksa maddelere, eşit paylarla) ekler.
void SureSayaci::hesapla()
{
    const qint64 simdi = tekduze_();
    const GorunumListesi gorunumler = !maddeler_.isEmpty() ? maddeler_ : sayfa_ ? GorunumListesi{sayfa_} : GorunumListesi{};
    if (!gorunumler.isEmpty() && !bekliyor_) {
        const qint64 bitis = sesli_ && maddeler_.isEmpty() ? simdi : std::min(simdi, sonEtkinlik_ + BOSTA_MS);
        if (bitis > sonHesap_) {
            gunlereBol(bitis - sonHesap_, duvar_() - (simdi - bitis), bolge_(), [&](const QDate& gun, qint64 ms) {
                for (qsizetype i = 0; i < gorunumler.size(); ++i)
                    gorunumler[i]->ekle(gun, pay(ms, gorunumler.size(), i));
            });
            for (const auto& g : gorunumler)
                g->ekranda += bitis - sonHesap_;
        }
    }
    sonHesap_ = simdi;
}

void SureSayaci::bitir(Gorunum& g)
{
    const bool madde = g.yerler.isEmpty();
    if (g.yazilanGunler.isEmpty() && g.ekranda < (madde ? MADDE_EN_AZ_MS : SAYFA_EN_AZ_MS))
        return;
    for (const auto& [tarih, ms] : std::as_const(g.gunler)) {
        const QString gun = tarih.toString(Qt::ISODate);
        if (madde) {
            const bool yeniBakis = !g.yazilanGunler.contains(tarih);
            if (yeniBakis)
                g.yazilanGunler << tarih;
            yaz_(MaddeSuresi{gun, g.madde.kimlik, g.madde.baslik, ms, yeniBakis});
            continue;
        }
        for (qsizetype i = 0; i < g.yerler.size(); ++i) {
            if (const qint64 sure = pay(ms, g.yerler.size(), i); sure > 0)
                yaz_(SayfaSuresi{gun, g.yerler.at(i), sure});
        }
    }
    g.gunler.clear();   // yazıldı: bakış sürerse bir daha yazılmasın
}

} // namespace kelam
