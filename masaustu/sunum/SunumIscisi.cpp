#include "sunum/SunumIscisi.h"

#include <QLoggingCategory>

#include <algorithm>
#include <utility>

namespace kelam::sunum {
namespace {
Q_LOGGING_CATEGORY(lcSunum, "kelam.sunum")   // ad, kimlik ve içerik yazılmaz
}

SunumIscisi::SunumIscisi(SunumSureleri sureler, std::shared_ptr<const std::atomic<quint64>> gecerliNesil)
    : sureler_(sureler), gecerliNesil_(std::move(gecerliNesil))
{
    zaman_.setSingleShot(true);
    zaman_.setTimerType(Qt::PreciseTimer);
    connect(&zaman_, &QTimer::timeout, this, &SunumIscisi::adim);
    saat_.start();
}

SunumIscisi::~SunumIscisi()
{
    qDeleteAll(kisiler_);
}

void SunumIscisi::baslat(quint64 nesil, const QUrl& sunucu, const QString& anahtar)
{
    durdur();
    nesil_ = nesil;
    if (eski())
        return;
    istemci_ = std::make_unique<SunumIstemcisi>(sunucu, anahtar, sureler_.zamanAsimiMs, [this] { return eski(); });
    listeVakti_ = 0;
    kur(0);
}

void SunumIscisi::durdur()
{
    zaman_.stop();
    istemci_.reset();
    qDeleteAll(kisiler_);
    kisiler_.clear();
    listeTaze_ = false;
}

void SunumIscisi::secilenler(const QStringList& kimlikler)
{
    secili_ = kimlikler;
    if (istemci_ && listeTaze_)
        kur(0);
}

void SunumIscisi::hemenYokla()
{
    if (!istemci_)
        return;
    listeVakti_ = 0;
    kur(0);
}

void SunumIscisi::adim()
{
    if (!istemci_ || eski())
        return;
    const qint64 simdi = saat_.elapsed();
    try {
        if (simdi >= listeVakti_)
            listeCek();
        else if (Kisi* k = siradaki(simdi))
            sayfaCek(*k);
        else
            return kur(int(listeVakti_ - simdi));
        if (!eski())
            kur(0);
    } catch (const SunumHatasi& h) {
        if (eski())
            return;
        listeTaze_ = false;
        const auto tur = h.tur;
        if (tur == SunumHatasi::Tur::AnahtarGecersiz) {
            durdur();
        } else {
            const int ms = tur == SunumHatasi::Tur::CokIstek ? sureler_.cokIstekMs : sureler_.yoklamaMs;
            listeVakti_ = saat_.elapsed() + ms;
            kur(ms);
        }
        emit hataOldu(nesil_, tur);
    }
}

void SunumIscisi::listeCek()
{
    const QList<Okur> liste = istemci_->okurlar();
    if (eski())
        return;
    listeVakti_ = saat_.elapsed() + sureler_.yoklamaMs;
    listeTaze_ = true;
    QHash<QString, Kisi*> yeni;
    for (const Okur& o : liste) {
        Kisi* k = kisiler_.take(o.id);
        if (!k)
            k = new Kisi;
        else if (!k->okur.ayniIzin(o) || o.seq < k->imlec)
            at(*k);
        k->okur = o;
        yeni.insert(o.id, k);
    }
    for (Kisi* k : std::as_const(kisiler_))   // listeden düşenler
        at(*k);
    qDeleteAll(kisiler_);
    kisiler_ = std::move(yeni);
    emit listeGeldi(nesil_, liste);
}

SunumIscisi::Kisi* SunumIscisi::siradaki(qint64 simdi)
{
    if (!listeTaze_)
        return nullptr;
    for (const QString& id : std::as_const(secili_)) {
        Kisi* k = kisiler_.value(id);
        if (k && k->bekle <= simdi && (!k->tamam || k->okur.seq > k->imlec))
            return k;
    }
    return nullptr;
}

void SunumIscisi::at(Kisi& k)
{
    const bool vardi = k.kayitlar != nullptr;
    k.kayitlar.reset();
    k.imlec = 0;
    k.bekle = 0;
    k.tamam = k.degisti = false;
    if (vardi)
        emit kisiAtildi(nesil_, k.okur.id);
}

void SunumIscisi::sayfaCek(Kisi& k)
{
    // Kişiye özgü aksaklık: yeniden denemeden önce liste sorulur, durumu o belirler.
    const auto ertele = [&] {
        k.bekle = saat_.elapsed() + sureler_.yoklamaMs;
        listeVakti_ = 0;
    };
    CekYaniti y;
    try {
        y = istemci_->kayitlar(k.okur.id, k.imlec, sureler_.sayfa);
        if (y.more && y.next <= k.imlec)   // ilerlemeyen imleç: sonsuz döngü kurulmaz
            throw SunumHatasi(SunumHatasi::Tur::Ulasilamadi);
    } catch (const SunumHatasi& h) {
        if (eski() || h.tur == SunumHatasi::Tur::AnahtarGecersiz || h.tur == SunumHatasi::Tur::CokIstek)
            throw;
        if (h.tur == SunumHatasi::Tur::IzinYok)
            at(k);
        return ertele();
    }
    if (eski())
        return;
    if (y.epoch != k.okur.epoch) {
        at(k);
        return ertele();
    }
    try {
        if (!k.kayitlar)
            k.kayitlar = std::make_unique<KisiKayitlari>();
        k.kayitlar->uygula(y.degisiklikler);
        k.degisti = k.degisti || !y.degisiklikler.isEmpty();
        k.imlec = std::max(k.imlec, y.next);
        if (y.more)
            return;
        k.okur.seq = std::min(k.okur.seq, k.imlec);   // sonuna dek okundu: liste büyüyünce yeniden sorulur
        if (k.tamam && !k.degisti)
            return;
        const KisiOzetiP ozet = k.kayitlar->ozet();
        k.tamam = true;
        k.degisti = false;
        emit kisiGeldi(nesil_, k.okur, ozet);
    } catch (const DepoHatasi& h) {
        qCWarning(lcSunum) << h.what();
        at(k);
        ertele();
    }
}

} // namespace kelam::sunum
