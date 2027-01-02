#include "arayuz/OrmanRaporcu.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/orman/OrmanRaporu.h"
#include "cekirdek/plan/PlanHesabi.h"

#include <QDateTime>

#include <algorithm>

namespace kelam {

namespace {
// Devir zamanlayıcısı en çok bu kadar uyur ve yeniden kurulur: saat ya da saat dilimi değişirse devir kaçmasın.
constexpr qint64 DEVIR_UYKU_SINIRI_MS = 60LL * 60 * 1000;
} // namespace

OrmanRaporcu::OrmanRaporcu(QObject* ebeveyn) : QObject(ebeveyn)
{
    kur();
}

OrmanRaporcu::OrmanRaporcu(std::function<qint64()> saat, QObject* ebeveyn)
    : QObject(ebeveyn), saat_(std::move(saat)), sanal_(true)
{
}

void OrmanRaporcu::kur()
{
    tik_.setInterval(ARALIK_MS);
    // Kaba zamanlayıcı biraz erken tetiklenebilir: tik vadesi geldi sayılır.
    connect(&tik_, &QTimer::timeout, this, [this] {
        sonrakiTik_ = simdi();
        denetle();
    });
    // Kaba zamanlayıcı uzun aralıkta %5 erken/geç kalabilir: devir 19:00'dan önce olmalı.
    devir_.setSingleShot(true);
    devir_.setTimerType(Qt::PreciseTimer);
    connect(&devir_, &QTimer::timeout, this, &OrmanRaporcu::denetle);
    // Canlı durum tiki: vadesini denetle karar verir (son liveData'dan 2 dakika); sık uyanmak gecikmeyi sınırlar.
    canliTik_.setInterval(CANLI_ARALIK_MS / 4);
    connect(&canliTik_, &QTimer::timeout, this, &OrmanRaporcu::denetle);
    // Okuma durumu değişiminin birleştirme süresi dolunca (vadesi denetle'de).
    durumTik_.setSingleShot(true);
    durumTik_.setTimerType(Qt::PreciseTimer);   // kaba zamanlayıcı erken tetiklenip vadeyi kaçırmasın
    durumTik_.setInterval(DURUM_GECIKMESI_MS);
    connect(&durumTik_, &QTimer::timeout, this, &OrmanRaporcu::denetle);
}

qint64 OrmanRaporcu::simdi() const
{
    return saat_ ? saat_() : QDateTime::currentMSecsSinceEpoch();
}

qint64 OrmanRaporcu::sonrakiDevir(qint64 sonra) const
{
    QDate gun = QDateTime::fromMSecsSinceEpoch(sonra).date();
    for (int i = 0; i < 3; ++i, gun = gun.addDays(1)) {
        const qint64 an = QDateTime(gun, QTime(DEVIR_SAATI, 0)).toMSecsSinceEpoch() - DEVIR_PAYI_MS;
        if (an > sonra)
            return an;
    }
    return sonra + 24LL * 60 * 60 * 1000;   // olmamalı (saat dilimi geçişi)
}

void OrmanRaporcu::bagla(VeriVekili* vekil)
{
    connect(this, &OrmanRaporcu::raporla, vekil, &VeriVekili::ormanRaporla);
    canliKaynakAyarla([vekil] { return vekil->canliOkuma(); });
    connect(vekil, &VeriVekili::okumaDurumuDegisti, this, &OrmanRaporcu::okumaDegisti);
    connect(this, &OrmanRaporcu::gunKaydi, vekil, &VeriVekili::devirKaydi);
    connect(vekil, &VeriVekili::hazirDegisti, this, [this, vekil] {
        if (vekil->hazir())
            baslat();
    });
    connect(vekil, &VeriVekili::ormanHazirDegisti, this, [this, vekil] { hazirAyarla(vekil->ormanHazir()); });
    connect(vekil, &VeriVekili::kitapAcilisi, this, &OrmanRaporcu::kitapAcildi);
    connect(vekil, &VeriVekili::kitapKapatildi, this, &OrmanRaporcu::kitapKapandi);
    connect(vekil, &VeriVekili::planlarDegisti, this, &OrmanRaporcu::planlarDegisti);
    connect(vekil, &VeriVekili::kayitBitti, this, [this](const KayitSonucu& s) {
        if (s.tur == KayitSonucu::Tur::Tamam)
            baglandi();
    });
    // Bağlantı dosyası içe aktarıldı (masaüstü 6): ilk rapor 5 dakikalık tiki beklemesin.
    connect(vekil, &VeriVekili::baglantiDegisti, this, [this, vekil] {
        if (vekil->baglantiVar())
            baglandi();
    });
    // Kapanış (aboutToQuit → VeriVekili::durdur): son eşitleme döngüsünden sonra kapanış raporu, aynı süre içinde.
    // Doğrudan bağlantı olmalı (kapanisBasladi → kapanis → raporla → ormanRaporla zincirinin hepsi): kapanış raporu
    // veri iş parçacığının kuyruğuna quit'ten önce girer; kuyruklu bir halka onu quit'in arkasına düşürür.
    connect(vekil, &VeriVekili::kapanisBasladi, this, &OrmanRaporcu::kapanis);
}

void OrmanRaporcu::baslat()
{
    if (calisiyor_)
        return;
    calisiyor_ = true;
    const qint64 t = simdi();
    sonrakiTik_ = t + ARALIK_MS;
    sonrakiDevir_ = sonrakiDevir(t);
    sonrakiCanli_ = t + CANLI_ARALIK_MS;
    if (!sanal_) {
        tik_.start();
        if (canliPaylasim_)
            canliTik_.start();
        devir_.start(int(std::clamp<qint64>(sonrakiDevir_ - t, 0, DEVIR_UYKU_SINIRI_MS)));
    }
    iste(rapor_neden::ACILIS);
}

void OrmanRaporcu::durdur()
{
    calisiyor_ = false;
    bekleyen_.reset();
    durumVadesi_.reset();
    tik_.stop();
    canliTik_.stop();
    durumTik_.stop();
    devir_.stop();
}

void OrmanRaporcu::hazirAyarla(bool hazir)
{
    if (hazir == hazir_)
        return;
    hazir_ = hazir;
    bekleyeniGonder();
}

void OrmanRaporcu::bekleyeniGonder()
{
    if (hazir_ && onay_ && calisiyor_ && bekleyen_) {
        devirDenetle(simdi());   // iste'deki gibi: kaçan devir bekleyen rapordan önce
        const QString neden = *bekleyen_;
        bekleyen_.reset();
        gonder(neden, canliHazirla(neden, false), false);
    }
}

void OrmanRaporcu::kitapAcildi()
{
    kitapAcik_ = true;
    iste(rapor_neden::KITAP_ACILDI);
}

void OrmanRaporcu::kitapKapandi()
{
    kitapAcik_ = false;
    iste(rapor_neden::KITAP_KAPANDI);
}

void OrmanRaporcu::baglandi() { iste(rapor_neden::BAGLANDI); }
void OrmanRaporcu::planlarDegisti() { iste(rapor_neden::PLANLAR_DEGISTI); }

void OrmanRaporcu::kapanis()
{
    devirDenetle(simdi());   // uykudan uyanıp hemen kapatıldıysa: biten gün kapanışın gün kaydından önce
    if (calisiyor_ && onay_) {
        // Uygulama kapanıyor: okuma (okuyucu kitabı kapatmadıysa da) biter.
        std::optional<QJsonObject> canli = canliHazirla(rapor_neden::KAPANIS, false, true);
        if (hazir_)
            gonder(rapor_neden::KAPANIS, std::move(canli), false);
        else if (canli)
            gonder(rapor_neden::KAPANIS, std::move(canli), true);
    }
    durdur();
}

void OrmanRaporcu::okumaDegisti()
{
    // Hemen gönderilmez: DURUM_GECIKMESI_MS içindeki değişimler birleşir (vade ilk değişimden sayılır; sürekli
    // değişim gönderimi ertelemez). Vadesi gelince denetle son hâli bildirir (değişmediyse hiçbir şey).
    if (!calisiyor_ || !onay_ || !canliPaylasim_ || durumVadesi_)
        return;
    durumVadesi_ = simdi() + DURUM_GECIKMESI_MS;
    if (!sanal_)
        durumTik_.start();
}

void OrmanRaporcu::paylasimAyarla(bool notPaylasimi, bool canliPaylasim)
{
    if (notPaylasimi == notPaylasimi_ && canliPaylasim == canliPaylasim_)
        return;
    const bool canliKapandi = canliPaylasim_ && !canliPaylasim;
    notPaylasimi_ = notPaylasimi;
    canliPaylasim_ = canliPaylasim;
    if (calisiyor_ && !sanal_) {
        if (canliPaylasim_)
            canliTik_.start();
        else
            canliTik_.stop();
    }
    // Android: ayar değişince REASON_CONNECTED (her zaman tam). Canlı paylaşım kapatıldıysa Takip'teki son okuma
    // silinsin: liveData okuma durumu değişmese de eklenir. Açıldıysa yalnız okunan bir kitap varsa eklenir
    // (reading:null telefonun canlı okumasını silerdi).
    iste(rapor_neden::BAGLANDI, canliKapandi);
}

void OrmanRaporcu::onayAyarla(bool guncel)
{
    if (guncel == onay_)
        return;
    onay_ = guncel;
    if (!onay_ || !calisiyor_)
        return;
    if (hazir_) {
        bekleyeniGonder();
    } else if (std::optional<QJsonObject> canli = canliHazirla(rapor_neden::OKUMA_DURUMU, false)) {
        // Orman hazır değil: rapor bekler, canlı durum (okunuyorsa) hemen gider (iste'deki gibi).
        gonder(rapor_neden::OKUMA_DURUMU, std::move(canli), true);
    }
}

void OrmanRaporcu::ayarlariIzle(Ayarlar* ayarlar)
{
    const auto uygula = [this, ayarlar] {
        // Önce paylaşım: bildirimin "Aç"ı canlı paylaşımı sürümden önce yazar; ikisi de bekleyen tek isteğe girer,
        // onay gelince okunan kitapla birlikte gider.
        paylasimAyarla(ayarlar->notPaylasimi(), ayarlar->canliPaylasim());
        onayAyarla(ayarlar->hesapOnaySurumu() >= HesapOnayiMetinleri::SURUM);
    };
    uygula();
    connect(ayarlar, &Ayarlar::degisti, this, uygula);
}

std::optional<QJsonObject> OrmanRaporcu::canliHazirla(const QString& neden, bool zorla, bool kapaniyor)
{
    if (!canliPaylasim_ && !zorla)
        return std::nullopt;
    std::optional<CanliOkuma> okuma;
    if (canliPaylasim_ && !kapaniyor && kaynak_)
        okuma = kaynak_();
    const std::optional<QString> kitap = okuma ? std::optional<QString>(okuma->kitap) : std::nullopt;
    if (!zorla && !okuma && kitap == bildirilenOkuma_)
        return std::nullopt;   // okunmuyor ve değişen bir şey yok
    bildirilenOkuma_ = kitap;
    sonrakiCanli_ = simdi() + CANLI_ARALIK_MS;
    durumVadesi_.reset();   // şu anki hâl bildirildi: bekleyen durum değişimi de karşılandı
    return canliVeri(neden, canliPaylasim_, okuma);
}

void OrmanRaporcu::gonder(const QString& neden, std::optional<QJsonObject> canli, bool yalnizDurum)
{
    RaporIstegi istek;
    istek.neden = neden;
    istek.notPaylasimi = notPaylasimi_;
    istek.canliPaylasim = canliPaylasim_;
    istek.canli = std::move(canli);
    istek.yalnizDurum = yalnizDurum;
    istek.okunuyor = kitapAcik_ && neden != rapor_neden::KAPANIS;
    emit raporla(istek);
}

void OrmanRaporcu::iste(const QString& neden, bool canliZorla)
{
    if (!calisiyor_)
        return;
    // Uykudan uyanınca ilk olay bir rapor isteği olabilir (kitap açma, Bağlan): kaçan devir rapordan (ve onun yeni
    // okuma gününe yaptığı gün kaydından) önce kuyruğa girer, yoksa biten gün kuru yazılıp Takip'e öyle giderdi.
    devirDenetle(simdi());
    if (!onay_) {
        // Hesap onayı güncel değil (sürüm 2 bildirimi yanıtlanmadı): hiçbir şey gitmez, canlı durum da; istek bekler.
        bekle(neden);
        return;
    }
    std::optional<QJsonObject> canli = canliHazirla(neden, canliZorla);
    if (hazir_) {
        gonder(neden, std::move(canli), false);
        return;
    }
    // Orman hazır değil: canlı durum beklemez, yalnız durum olarak hemen gider.
    if (canli)
        gonder(neden, std::move(canli), true);
    bekle(neden);
}

void OrmanRaporcu::bekle(const QString& neden)
{
    // Tik ve kapanış bekletilmez; tek bekleyen, her zaman tam olan neden diğerinin yerine geçer.
    if (neden == rapor_neden::ZAMANLAYICI || neden == rapor_neden::KAPANIS)
        return;
    if (!bekleyen_ || (herZamanTam(neden) && !herZamanTam(*bekleyen_)))
        bekleyen_ = neden;
}

void OrmanRaporcu::devirDenetle(qint64 t)
{
    if (!calisiyor_ || t < sonrakiDevir_)
        return;
    // Geç tetiklense de (uyku) an devirden öncedir: o günün değerlendirmesi.
    const qint64 an = sonrakiDevir_;
    sonrakiDevir_ = sonrakiDevir(t);
    emit gunKaydi(an);
}

void OrmanRaporcu::denetle()
{
    if (!calisiyor_)
        return;
    const qint64 t = simdi();
    devirDenetle(t);   // önce: aşağıdaki rapor yeni okuma gününde olabilir
    if (t >= sonrakiTik_) {
        sonrakiTik_ = t + ARALIK_MS;
        iste(rapor_neden::ZAMANLAYICI);
    }
    if (onay_ && durumVadesi_ && t >= *durumVadesi_) {
        // Birleşen okuma durumu değişimleri: son hâl (değişmediyse hiçbir şey).
        durumVadesi_.reset();
        if (std::optional<QJsonObject> canli = canliHazirla(rapor_neden::OKUMA_DURUMU, false))
            gonder(rapor_neden::OKUMA_DURUMU, std::move(canli), true);
    } else if (onay_ && durumVadesi_ && !sanal_ && !durumTik_.isActive()) {
        durumTik_.start(int(std::max<qint64>(1, *durumVadesi_ - t)));
    }
    if (onay_ && t >= sonrakiCanli_) {
        // Okunuyorsa (ya da okuma bu arada fark edilmeden bittiyse, ör. boşta) yalnız durum; değilse hiçbir şey.
        sonrakiCanli_ = t + CANLI_ARALIK_MS;
        if (std::optional<QJsonObject> canli = canliHazirla(rapor_neden::OKUMA_DURUMU, false))
            gonder(rapor_neden::OKUMA_DURUMU, std::move(canli), true);
    }
    if (!sanal_ && calisiyor_)
        devir_.start(int(std::clamp<qint64>(sonrakiDevir_ - t, 0, DEVIR_UYKU_SINIRI_MS)));
}

} // namespace kelam
