#include "cekirdek/hesap/KayitGonderici.h"

#include "cekirdek/plan/Muhur.h"

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace kelam {

namespace {

qint64 tekduzeMs()
{
    QElapsedTimer t;
    t.start();
    return t.msecsSinceReference();
}

QString platform()
{
#ifdef Q_OS_MACOS
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QString yol(KayitTuru tur) { return tur == KayitTuru::Sure ? QStringLiteral("v1/sureler") : QStringLiteral("v1/hatalar"); }

} // namespace

// ---- HttpKayitSunucusu ----

HttpKayitSunucusu::HttpKayitSunucusu(QUrl sunucu, QString token, AgIptali iptal)
    : istemci_(std::move(sunucu), ZAMAN_ASIMI_MS, std::move(iptal)), token_(std::move(token))
{
}

void HttpKayitSunucusu::sureler(const QJsonArray& gunler)
{
    const QJsonObject govde{{QStringLiteral("onay"), 1}, {QStringLiteral("gunler"), gunler}};
    istemci_.cagir("POST", yol(KayitTuru::Sure), token_, QJsonDocument(govde).toJson(QJsonDocument::Compact));
}

void HttpKayitSunucusu::hatalar(const QJsonArray& hatalar)
{
    const QJsonObject govde{{QStringLiteral("onay"), 1}, {QStringLiteral("platform"), platform()}, {QStringLiteral("hatalar"), hatalar}};
    istemci_.cagir("POST", yol(KayitTuru::Hata), token_, QJsonDocument(govde).toJson(QJsonDocument::Compact));
}

void HttpKayitSunucusu::sil(KayitTuru tur)
{
    // hepsi=1: hesabın bütün cihazlarından gelenler. Bilmeyen sunucu yok sayar, bu cihazınkileri siler.
    istemci_.cagir("DELETE", yol(tur) + QStringLiteral("?hepsi=1"), token_);
}

// ---- KayitGonderici ----

KayitGonderici::KayitGonderici(Baglantilar baglantilar) : b_(std::move(baglantilar)) {}

KayitGonderici::~KayitGonderici() { durdur(); }

void KayitGonderici::gonder(const KayitIsi& is)
{
    if (!durdu_ && !is.hesap.isEmpty() && !is.token.isEmpty())
        arka_.gonder([this, is] { isle(is); });
}

void KayitGonderici::kapanisBasladi(int ms) { kapanisSiniri_ = tekduzeMs() + ms; }

void KayitGonderici::durdur()
{
    if (!durdu_.exchange(true))
        arka_.bekle([] {});
}

void KayitGonderici::isle(const KayitIsi& is)
{
    const AgIptali iptal = [this] {
        const qint64 sinir = kapanisSiniri_;
        return sinir != 0 && tekduzeMs() >= sinir;
    };
    if (iptal())
        return;
    bool bekliyor = false;
    std::unique_ptr<KayitSunucusu> s;
    for (const KayitTuru tur : KAYIT_TURLERI) {
        if (!is.yetenek.contains(kayitYetenegi(tur)))
            continue;
        if (!s)
            s = b_.sunucu ? b_.sunucu(is, iptal) : std::make_unique<HttpKayitSunucusu>(is.sunucu, is.token, iptal);
        sessiz([&] {
            bekleyeniSil(tur, is.hesap, *s);
            if (!is.yalnizSil && gonderilebilir(tur, is.hesap))
                tur == KayitTuru::Sure ? sureler(is, *s) : hatalar(is, *s);
        });
        // Gönderim sürerken kapatıldıysa sunucudaki son istek silme olur (gönderimin yanıtı kaybolmuş olsa da).
        sessiz([&] { bekleyeniSil(tur, is.hesap, *s); });
        bekliyor = bekliyor || b_.izinler->silinecek(is.hesap, tur);
    }
    silmeBekliyor_ = bekliyor;
}

void KayitGonderici::bekleyeniSil(KayitTuru tur, const QString& hesap, KayitSunucusu& s)
{
    if (!b_.izinler->silinecek(hesap, tur))
        return;
    const int kapatma = b_.izinler->izin(hesap).anahtar(tur).kapatma;
    s.sil(tur);
    b_.izinler->silindi(hesap, tur, kapatma);
}

bool KayitGonderici::gonderilebilir(KayitTuru tur, const QString& hesap) const
{
    return b_.izinler->acik(hesap, tur) && !b_.izinler->silinecek(hesap, tur);
}

void KayitGonderici::sureler(const KayitIsi& is, KayitSunucusu& s)
{
    const qint64 simdi = b_.tekduze ? b_.tekduze() : tekduzeMs();
    if (is.yonetici.isEmpty() || (is.okunuyor && sonSureGonderimi_ && simdi - *sonSureGonderimi_ < OKURKEN_ARALIK_MS))
        return;
    const std::shared_ptr<SureDeposu> depo = b_.sureler ? b_.sureler() : nullptr;
    if (!depo)
        return;
    depo->kaydet(true);
    const QList<BekleyenGun> gunler = depo->bekleyenler(is.hesap);
    if (gunler.isEmpty())
        return;
    sonSureGonderimi_ = simdi;

    // Döner: gönderim sürsün mü.
    const std::function<bool(const QList<BekleyenGun>&)> yolla = [&](const QList<BekleyenGun>& grup) {
        QJsonArray satirlar;
        for (const BekleyenGun& g : grup) {
            const std::optional<QString> kutu = muhur::kutuMuhurle(is.yonetici, g.metin, QStringLiteral("sureler:") + is.hesap);
            if (!kutu)
                throw std::runtime_error("sure kutusu muhurlenemedi");
            satirlar.append(QJsonObject{{QStringLiteral("gun"), g.gun}, {QStringLiteral("parca"), g.parca},
                                        {QStringLiteral("sira"), g.sira}, {QStringLiteral("kutu"), *kutu}});
        }
        if (!gonderilebilir(KayitTuru::Sure, is.hesap))
            return false;
        try {
            s.sureler(satirlar);
        } catch (const SunucuHatasi& h) {
            if (h.durum != 400)
                throw;
            // Tek bozuk satır isteğin tamamını geri aldırır: öbür günler onu beklemesin.
            return grup.size() == 1 || std::all_of(grup.cbegin(), grup.cend(), [&](const BekleyenGun& g) { return yolla({g}); });
        }
        for (const BekleyenGun& g : grup)
            depo->gonderildi(g.gun, g.parca, g.sira);
        return true;
    };
    for (qsizetype i = 0; i < gunler.size(); i += ISTEKTE_GUN)
        if (!yolla(gunler.mid(i, ISTEKTE_GUN)))
            return;
}

void KayitGonderici::hatalar(const KayitIsi& is, KayitSunucusu& s)
{
    HataGunlugu* gunluk = b_.hatalar ? b_.hatalar() : nullptr;
    if (!gunluk)
        return;
    const QList<HataOzeti> ozetler = gunluk->ozetler(is.hesap);
    if (ozetler.isEmpty())
        return;
    QJsonArray satirlar;
    QStringList imzalar;
    for (const HataOzeti& o : ozetler) {
        satirlar.append(QJsonObject{{QStringLiteral("imza"), o.imza}, {QStringLiteral("surum"), o.surum},
                                    {QStringLiteral("kod"), o.kod}, {QStringLiteral("tur"), o.tur},
                                    {QStringLiteral("yer"), o.yer}, {QStringLiteral("iz"), o.iz},
                                    {QStringLiteral("cokme"), o.cokme}, {QStringLiteral("ilk"), o.ilk},
                                    {QStringLiteral("son"), o.son}, {QStringLiteral("sayi"), o.sayi}});
        imzalar << o.imza;
    }
    if (!gonderilebilir(KayitTuru::Hata, is.hesap))
        return;
    try {
        s.hatalar(satirlar);
    } catch (const SunucuHatasi& h) {
        if (h.durum != 400)
            throw;
        // Sunucunun almadığı tek özet öbürlerini tutmasın; kendisi de bir daha gönderilmez.
        for (const QJsonValue& satir : std::as_const(satirlar)) {
            if (!gonderilebilir(KayitTuru::Hata, is.hesap))
                return;
            try {
                s.hatalar(QJsonArray{satir});
            } catch (const SunucuHatasi& tek) {
                if (tek.durum != 400)
                    throw;
            }
        }
    }
    gunluk->gonderildi(is.hesap, imzalar);
}

void KayitGonderici::sessiz(const std::function<void()>& is)
{
    try {
        is();
    } catch (const SunucuHatasi&) {
        // İstek geri çevrildi: kayıt bekler. 401'i bildirimin kendisi işler.
    } catch (const AgHatasi&) {
        // Sunucuya ulaşılamadı: kayıt bekler.
    } catch (const std::exception& h) {
        HataKaydi::yaz(HataKodu::Bildirim, h);
    }
}

} // namespace kelam
