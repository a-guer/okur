#include "cekirdek/anytype/OturumDenetcisi.h"

#include "cekirdek/anytype/AnytypeIstemcisi.h"

#include <QLoggingCategory>
#include <QThread>

namespace kelam::anytype {

namespace {
Q_LOGGING_CATEGORY(lcOturum, "kelam.anytype.oturum")
}

OturumDenetcisi::OturumDenetcisi(Ayar ayar, OturumKaynagi& kaynak) : ayar_(std::move(ayar)), kaynak_(kaynak)
{
    if (!ayar_.cihaz.isEmpty() && !ayar_.ad.isEmpty())
        adlar_.insert(ayar_.cihaz, ayar_.ad);
}

std::optional<OturumKaydi> OturumDenetcisi::oku(QString* hata)
{
    const auto k = kaynak_.oku(hata);
    if (!k)
        return k;
    const auto ogren = [&](const QString& cihaz, const QString& ad) {
        if (!cihaz.isEmpty() && !ad.isEmpty() && cihaz != ayar_.cihaz)   // kendi adını bu cihaz bilir
            adlar_.insert(cihaz, ad);
    };
    for (auto it = k->adlar.cbegin(); it != k->adlar.cend(); ++it)
        ogren(it.key(), it.value());
    ogren(k->cihaz, k->ad);
    if (k->istek)
        ogren(k->istek->cihaz, k->istek->ad);
    return k;
}

bool OturumDenetcisi::yaz(OturumKaydi k, QString* hata)
{
    k.adlar = adlar_;
    return kaynak_.yaz(k, hata);
}

int OturumDenetcisi::aralik() const
{
    return durum_ == Durum::Bekleniyor || durum_ == Durum::YanitYok ? 2000 : 5000;
}

void OturumDenetcisi::durumAyarla(Durum d, Sonuc* s)
{
    if (durum_ == d)
        return;
    durum_ = d;
    s->durumDegisti = true;
}

// Oturum kaydını bu cihaz adına yazar. devirIsareti: kayda kendi kapatma isteğimizi koyar ("yine de burada kaydet").
bool OturumDenetcisi::al(bool devirIsareti, Sonuc* s)
{
    OturumKaydi k;
    k.cihaz = ayar_.cihaz;
    k.ad = ayar_.ad;
    k.acilis = ayar_.acilis;
    k.nabiz = simdi();
    if (devirIsareti)
        k.istek = KapatmaIstegi{ayar_.cihaz, ayar_.ad, simdi()};
    QString hata;
    if (!yaz(k, &hata)) {
        qCWarning(lcOturum) << "Oturum alınamadı:" << AnytypeIstemcisi::gunlukHatasi(hata);
        return false;
    }
    const bool oncekiKaydetmiyordu = !kaydediyor();
    sahip_ = true;
    sonNabiz_ = k.nabiz;
    sonKayit_ = k;
    baskaAd_.clear();
    durumAyarla(Durum::Serbest, s);
    if (oncekiKaydetmiyordu)
        s->kaydetmeBasladi = true;
    return true;
}

OturumDenetcisi::Sonuc OturumDenetcisi::tik(bool agVar)
{
    Sonuc s;
    QString hata;
    const std::optional<OturumKaydi> okunan = oku(&hata);
    if (!okunan) {
        qCDebug(lcOturum) << "Oturum kaydı okunamadı:" << AnytypeIstemcisi::gunlukHatasi(hata);
        // Çevrimdışı açılış kaydeden kiptir: kayıt okunamasa da Belirsiz'de kalınmaz. Çevrimiçiyken okunamayan kayıt
        // durumu belirsiz bırakır (Anytype'a yazılmaz).
        if (!agVar && durum_ == Durum::Belirsiz)
            durumAyarla(Durum::Serbest, &s);
        return s;
    }
    const OturumKaydi& kayit = *okunan;
    sonKayit_ = kayit;
    const qint64 an = simdi();
    const bool baskasi = !kayit.bos() && kayit.cihaz != ayar_.cihaz;
    // Başka cihazın canlılığı nabzının değişip değişmediğine bakılarak ölçülür (saatleri farklı olabilir).
    const bool baskasiCanli = baskasi && izleyici_.gozle(kayit, an);
    if (durum_ == Durum::Kapatiliyor) {
        // Kapanış uyarısı sürüyor; karar değişmez. Kayıt başkasına geçtiyse ("yine de burada kaydet") yazım biter;
        // hâlâ bizimse nabız sürer (uyarı en çok 10 sn: yine de ölü sayılmayız).
        devralindi_ = baskasiCanli;
        if (birakIstendi_) {
            if (sahip_)
                birak();   // önceki bırakma okuma/yazma hatasıyla kalmıştı
            return s;
        }
        if (sahip_ && !devralindi_ && !kayit.bos() && an - sonNabiz_ >= OturumKilidi::NABIZ_MS) {
            OturumKaydi k = kayit;
            k.nabiz = an;
            QString yh;
            if (yaz(k, &yh))
                sonNabiz_ = an;
        }
        return s;
    }

    const std::optional<bool> gozlem = baskasi ? std::optional<bool>(baskasiCanli) : std::nullopt;
    OturumKarari karar;
    if (!sahip_ && kayit.cihaz == ayar_.cihaz && OturumKilidi::canli(kayit, an)) {
        // Bu cihazın eski (yeniden açılıştan önceki) kaydı: başkasının eski isteği bizi kapatmasın.
        karar = agVar ? OturumKarari::Al : OturumKarari::Surdur;
    } else {
        karar = OturumKilidi::karar(kayit, ayar_.cihaz, ayar_.acilis, an, agVar, sahip_, durum_ == Durum::Serbest, gozlem);
    }

    switch (karar) {
    case OturumKarari::Al:
        al(false, &s);
        break;
    case OturumKarari::Surdur:
        if (durum_ == Durum::Belirsiz)
            durumAyarla(Durum::Serbest, &s);   // çevrimdışı açılış: kaydeden kip
        if (sahip_ && an - sonNabiz_ >= OturumKilidi::NABIZ_MS) {
            OturumKaydi k = kayit.cihaz == ayar_.cihaz ? kayit : OturumKaydi{};
            k.cihaz = ayar_.cihaz;
            k.ad = ayar_.ad;
            k.acilis = ayar_.acilis;
            k.nabiz = an;
            QString yh;
            if (yaz(k, &yh))
                sonNabiz_ = an;
            else
                qCWarning(lcOturum) << "Nabız yazılamadı:" << AnytypeIstemcisi::gunlukHatasi(yh);
        }
        break;
    case OturumKarari::BaskasiAcik:
        sahip_ = false;
        baskaAd_ = kayit.ad;
        durumAyarla(Durum::Kaydetmiyor, &s);
        break;
    case OturumKarari::BekleBirak:
        sahip_ = false;
        baskaAd_ = kayit.ad;
        durumAyarla(OturumKilidi::yanitYok(kayit, ayar_.cihaz, an, baskasiCanli) ? Durum::YanitYok : Durum::Bekleniyor, &s);
        break;
    case OturumKarari::Kapan:
        // İstek kimden geldiyse onun adı (oturum başkasına geçtiyse kayıt sahibinin adı).
        baskaAd_ = kayit.istek ? kayit.istek->ad : kayit.ad;
        if (baskaAd_.isEmpty())
            baskaAd_ = kayit.ad;
        devralindi_ = baskasiCanli;
        durumAyarla(Durum::Kapatiliyor, &s);
        s.kapanmaBasladi = true;
        break;
    }
    return s;
}

OturumDenetcisi::Sonuc OturumDenetcisi::kapatmaIste()
{
    Sonuc s;
    if (durum_ != Durum::Kaydetmiyor && durum_ != Durum::YanitYok)
        return s;
    QString hata;
    const std::optional<OturumKaydi> okunan = oku(&hata);
    if (!okunan || okunan->cihaz == ayar_.cihaz || !izleyici_.gozle(*okunan, simdi())) {
        // Oturum bu arada bırakıldı ya da okunamadı: bir sonraki tik karar verir.
        return tik(true);
    }
    OturumKaydi k = *okunan;
    k.istek = KapatmaIstegi{ayar_.cihaz, ayar_.ad, simdi()};
    if (!yaz(k, &hata)) {
        qCWarning(lcOturum) << "Kapatma isteği yazılamadı:" << AnytypeIstemcisi::gunlukHatasi(hata);
        return s;
    }
    baskaAd_ = k.ad;
    durumAyarla(Durum::Bekleniyor, &s);
    return s;
}

void OturumDenetcisi::kapanistaSurdur(bool sahip, const QString& isteyenAd)
{
    durum_ = Durum::Kapatiliyor;
    sahip_ = sahip;
    baskaAd_ = isteyenAd;
}

OturumDenetcisi::Sonuc OturumDenetcisi::yineDeKaydet()
{
    Sonuc s;
    if (durum_ == Durum::Serbest || durum_ == Durum::Kapatiliyor || durum_ == Durum::Belirsiz)
        return s;
    al(true, &s);
    return s;
}

bool OturumDenetcisi::birak()
{
    if (!sahip_)
        return true;
    birakIstendi_ = true;
    for (int deneme = 1; deneme <= BIRAK_DENEME; ++deneme) {
        if (deneme > 1) {
            if (ayar_.bekle)
                ayar_.bekle(BIRAK_ARA_MS);
            else
                QThread::msleep(BIRAK_ARA_MS);
        }
        // Hata metni motorun yanıtını taşıyabilir: günlüğe yalnız tür yazılır.
        QString hata;
        const std::optional<OturumKaydi> okunan = oku(&hata);
        if (!okunan) {
            qCWarning(lcOturum).noquote()
                << QStringLiteral("Oturum bırakılırken kayıt okunamadı; deneme %1 / %2").arg(deneme).arg(BIRAK_DENEME);
            continue;
        }
        if (okunan->cihaz != ayar_.cihaz) {
            sahip_ = false;   // oturum başkasında: onun kaydına dokunulmaz
            return true;
        }
        if (yaz(OturumKaydi{}, &hata)) {
            sahip_ = false;
            return true;
        }
        qCWarning(lcOturum).noquote()
            << QStringLiteral("Oturum bırakılırken kayıt yazılamadı; deneme %1 / %2").arg(deneme).arg(BIRAK_DENEME);
    }
    qCWarning(lcOturum).noquote()
        << QStringLiteral("Oturum bırakılamadı (%1 deneme); sonraki denetimde yeniden denenecek").arg(BIRAK_DENEME);
    return false;
}

}  // namespace kelam::anytype
