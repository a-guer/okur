#include "cekirdek/hesap/HesapDeposu.h"

#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/plan/Muhur.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcHesap, "kelam.hesap")

namespace kelam {

namespace {

// Token sırrı kendi hesabına bağlıdır: {"kullanici": userId, "token": token}. Yükleme yalnız hesap.kullanici ile
// eşleşen token'ı kabul eder.
QByteArray tokenSirri(const Kimlik& k)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("kullanici"), k.kullaniciKimligi},
                                     {QStringLiteral("token"), k.token}})
        .toJson(QJsonDocument::Compact);
}

QString tokenCoz(const QByteArray& sir, const QString& kullanici)
{
    const QJsonObject o = QJsonDocument::fromJson(sir).object();
    if (o.value(u"kullanici").toString() != kullanici || kullanici.isEmpty())
        return {};
    return o.value(u"token").toString();
}

struct ImzaliAd {
    QString ad, kullaniciAdi;
    qint64 verilis = 0;   // issuedAt (Takip'in saati)
};

// ForestServerClient.profilAyristir: JSON değilse ya da ad boşsa nullopt; issuedAt yoksa 0 (hiçbir zaman kabul edilmez).
std::optional<ImzaliAd> profilAyristir(const QString& icerik)
{
    const QJsonDocument belge = QJsonDocument::fromJson(icerik.toUtf8());
    if (!belge.isObject())
        return std::nullopt;
    const QJsonObject o = belge.object();
    const QString ad = json::optString(o, QStringLiteral("name")).trimmed();
    if (ad.isEmpty())
        return std::nullopt;
    return ImzaliAd{ad, json::optString(o, QStringLiteral("username")).trimmed(),
                    json::optLong(o, QStringLiteral("issuedAt"), 0)};
}

} // namespace

QString HesapBilgisi::hesapSatiri() const
{
    return BaglanMetinleri::hesapSatiri(ad, cihazAdi);
}

HesapDeposu::HesapDeposu(Depo& depo, SirDeposu* sirlar) : depo_(depo), sirlar_(sirlar)
{
}

HesapBilgisi HesapDeposu::bilgi() const
{
    HesapBilgisi b;
    const auto oku = [&](const QString& a) { return depo_.durum(a).value_or(QString()); };
    b.kullanici = oku(KULLANICI);
    if (b.kullanici.isEmpty())
        return b;
    b.ad = oku(AD);
    b.cihazAdi = oku(CIHAZ_ADI);
    b.sunucuCihaz = oku(SUNUCU_CIHAZ);
    b.sunucu = QUrl(oku(SUNUCU));
    b.onayZamani = oku(ONAY_ZAMANI).toLongLong();
    b.parmakIzi = OkuyucuAnahtari::parmakIzi(QByteArray::fromBase64(oku(OKUYUCU_ANAHTARI).toLatin1()));
    b.reddedildi = oku(REDDEDILDI) == u"1";
    b.yetenek = oku(YETENEK).split(u' ', Qt::SkipEmptyParts);
    b.sunumKapaniyor = depo_.durum(SUNUM_KAPATMA_ONEKI + b.kullanici).has_value();
    b.sunumAcik = !b.sunumKapaniyor && depo_.durum(SUNUM_IZNI).has_value();
    b.sunumBelirsiz = !b.sunumKapaniyor && !b.sunumAcik && depo_.durum(SUNUM_BELIRSIZ).has_value();
    if (b.sunumAcik)
        b.sunumAdi = oku(SUNUM_ADI);
    return b;
}

std::pair<HesapBilgisi, std::optional<Kimlik>> HesapDeposu::yukle()
{
    HesapBilgisi b = bilgi();
    if (b.kullanici.isEmpty())
        return {b, std::nullopt};
    QString token;
    if (!b.reddedildi && sirlar_) {
        if (const std::optional<QByteArray> sir = sirlar_->oku(TOKEN)) {
            token = tokenCoz(*sir, b.kullanici);
            if (token.isEmpty())
                qCWarning(lcHesap) << "Cihaz tokenı bu hesaba ait değil; kullanılmadı.";
        }
    }
    if (token.isEmpty() && !b.reddedildi && sirlar_ && sirlar_->sonHata() == SirHatasi::ZamanAsimi) {
        b.kimlikBekleniyor = true;   // "yok" değil: okur izin penceresini yanıtlamadı
        return {b, std::nullopt};
    }
    if (token.isEmpty()) {
        b.kimlikOkunamadi = !b.reddedildi;
        if (b.kimlikOkunamadi)
            qCWarning(lcHesap) << "Hesap kayıtlı ama cihaz tokenı okunamadı; Bağlan ekranı açılacak.";
        return {b, std::nullopt};
    }
    b.bagli = true;
    Kimlik k;
    k.sunucu = b.sunucu;
    k.kullaniciKimligi = b.kullanici;
    k.token = token;
    k.sunucuCihazKimligi = b.sunucuCihaz;
    k.hesapAdi = b.ad;
    k.cihazAdi = b.cihazAdi;
    return {b, k};
}

bool HesapDeposu::kaydet(const Kimlik& kimlik, qint64 onayZamani, const OkuyucuAnahtari::Cift& anahtar,
                         const std::function<void()>& ayniIslemde)
{
    // Önce eski bağlantı düşer ve kalıcılaşır: sırların yazımı yarıda kalırsa (ör. token yazıldı, özel anahtar
    // yazılamadı, temizlik silmesi de olmadı) önceki hesabın hesap.* kaydı yeni token'la eşleşip başka hesabın
    // yerel verisini bu hesaba eşitletemez. (Token sırrı ayrıca kendi hesabına bağlıdır: tokenSirri.)
    if (!depo_.islem([&] { depo_.durumOnekiSil(ONEK); }))
        throw DepoHatasi("Önceki hesap bilgisi silinemedi");
    if (!sirlar_ || !sirlar_->yaz(TOKEN, tokenSirri(kimlik)) || !sirlar_->yaz(OZEL_ANAHTAR, anahtar.ozelDer)) {
        qCWarning(lcHesap) << "Bağlantının sırları yazılamadı; bağlantı kaydedilmedi.";
        if (sirlar_)
            sirlar_->sil(TOKEN);
        return false;
    }
    const bool tamam = depo_.islem([&] {
        if (ayniIslemde)
            ayniIslemde();
        depo_.durumYaz(SUNUCU_CIHAZ, kimlik.sunucuCihazKimligi);
        depo_.durumYaz(AD, kimlik.hesapAdi);
        depo_.durumYaz(CIHAZ_ADI, kimlik.cihazAdi);
        depo_.durumYaz(SUNUCU, kimlik.sunucu.toString());
        depo_.durumYaz(ONAY_ZAMANI, QString::number(onayZamani));
        depo_.durumYaz(OKUYUCU_ANAHTARI, OkuyucuAnahtari::acikBase64(anahtar.acikNokta));
        depo_.durumYaz(KULLANICI, kimlik.kullaniciKimligi);   // bağlı görünmenin koşulu: en son
    });
    if (!tamam)
        throw DepoHatasi("Hesap bilgisi yazılamadı");
    return true;
}

void HesapDeposu::reddedildi()
{
    if (sirlar_ && !sirlar_->sil(TOKEN))
        qCWarning(lcHesap) << "Reddedilen cihaz tokenı silinemedi.";
    depo_.durumYaz(REDDEDILDI, QStringLiteral("1"));
}

void HesapDeposu::cikis()
{
    if (sirlar_) {
        if (!sirlar_->sil(TOKEN))
            qCWarning(lcHesap) << "Cihaz tokenı silinemedi.";
        if (!sirlar_->sil(OZEL_ANAHTAR))
            qCWarning(lcHesap) << "Okuyucu özel anahtarı silinemedi.";
        sirlar_->bozukYedekleriSil();   // Ruling 11b: eski sır kopyası kalmasın
    }
    depo_.durumOnekiSil(ONEK);
}

bool HesapDeposu::profilUygula(const QJsonObject& gelen, const QByteArray& yoneticiNoktasi, const QByteArray& ozelDer)
{
    const QJsonObject profil = gelen.value(QStringLiteral("profile")).toObject();
    const QJsonValue kutu = profil.value(QStringLiteral("box"));
    if (!json::sayi(profil.value(QStringLiteral("revision"))) || !kutu.isString())
        return false;
    const qint64 surum = json::optLong(profil, QStringLiteral("revision"), 0);
    const QString kullanici = depo_.durum(KULLANICI).value_or(QString());
    if (kullanici.isEmpty())
        return false;
    bool tamam = false;
    const qint64 sonSurum = depo_.durum(PROFIL_SURUMU).value_or(QString()).toLongLong(&tamam);
    if (tamam && surum <= sonSurum)
        return false;
    const QString baglam = QStringLiteral("profile:") + kullanici;
    const std::optional<QString> icerik = muhur::yoneticidenAc(ozelDer, yoneticiNoktasi, kutu.toString(), baglam);
    const std::optional<ImzaliAd> ad = icerik ? profilAyristir(*icerik) : std::nullopt;
    if (!icerik)
        qCWarning(lcHesap) << "Takip'in profili açılamadı ya da yöneticinin imzası değil; ad değişmedi.";
    else if (!ad)
        qCInfo(lcHesap) << "Takip'in profilinde ad yok; ad değişmedi.";
    const QString zamanAnahtari = AD_ZAMANI_ONEKI + kullanici;
    bool uygulandi = false;
    const bool yazildi = depo_.islem([&] {
        if (ad && ad->verilis > depo_.durum(zamanAnahtari).value_or(QString()).toLongLong()) {
            depo_.durumYaz(AD, ad->ad);
            if (!ad->kullaniciAdi.isEmpty())
                depo_.durumYaz(KULLANICI_ADI, ad->kullaniciAdi);
            depo_.durumYaz(zamanAnahtari, QString::number(ad->verilis));
            uygulandi = true;
        }
        depo_.durumYaz(PROFIL_SURUMU, QString::number(surum));
    });
    if (!yazildi)
        throw DepoHatasi("Takip'in profili yazılamadı");
    return uygulandi;
}

bool HesapDeposu::yetenekUygula(const QJsonObject& gelen)
{
    if (depo_.durum(KULLANICI).value_or(QString()).isEmpty())
        return false;
    QStringList adlar;
    for (const QJsonValue& v : gelen.value(QStringLiteral("yetenek")).toArray())
        if (const QString ad = v.toString(); !ad.isEmpty() && !ad.contains(u' '))
            adlar << ad;
    // Boş listenin join'i null dizedir; durum tablosu null almaz.
    const QString yeni = adlar.isEmpty() ? QStringLiteral("") : adlar.join(u' ');
    const QJsonValue bildirilen = gelen.value(QStringLiteral("sunumIzni"));
    const bool izin = bildirilen.toBool();
    const bool yetenekDegisti = yeni != depo_.durum(YETENEK).value_or(QString());
    const bool izinDegisti = izin != depo_.durum(SUNUM_IZNI).has_value()
                             || (bildirilen.isBool() && depo_.durum(SUNUM_BELIRSIZ).has_value());
    if (!yetenekDegisti && !izinDegisti)
        return false;
    const bool yazildi = depo_.islem([&] {
        if (yetenekDegisti)
            depo_.durumYaz(YETENEK, yeni);
        if (izinDegisti)
            sunumYaz(izin, {});   // başka cihazda açıldı ya da açmanın yanıtı kayboldu: adı bilinmez
    });
    if (!yazildi)
        throw DepoHatasi("Sunucunun aldığı kayıtlar yazılamadı");
    return true;
}

void HesapDeposu::sunumYaz(bool acik, const QString& ad)
{
    depo_.durumSil(SUNUM_BELIRSIZ);
    if (acik)
        depo_.durumYaz(SUNUM_IZNI, QStringLiteral("1"));
    else
        depo_.durumSil(SUNUM_IZNI);
    if (acik && !ad.isEmpty())
        depo_.durumYaz(SUNUM_ADI, ad);
    else
        depo_.durumSil(SUNUM_ADI);
}

void HesapDeposu::sunumBelirsizYaz(bool belirsiz)
{
    if (belirsiz)
        depo_.durumYaz(SUNUM_BELIRSIZ, QStringLiteral("1"));
    else
        depo_.durumSil(SUNUM_BELIRSIZ);
}

void HesapDeposu::sunumAcildi(const QString& ad)
{
    if (!depo_.islem([&] { sunumYaz(true, ad); }))
        throw DepoHatasi("Sunum izni yazılamadı");
}

void HesapDeposu::sunumKapandi(const QString& kullanici)
{
    if (!depo_.islem([&] {
            depo_.durumSil(SUNUM_KAPATMA_ONEKI + kullanici);
            sunumYaz(false, {});
        }))
        throw DepoHatasi("Sunum izninin kapandığı yazılamadı");
}

void HesapDeposu::sunumKapatmaIste(const QString& kullanici)
{
    depo_.durumYaz(SUNUM_KAPATMA_ONEKI + kullanici, QStringLiteral("1"));
}

bool HesapDeposu::sunumIzniBitti()
{
    if (!depo_.durum(SUNUM_IZNI) && !depo_.durum(SUNUM_BELIRSIZ))
        return false;
    if (!depo_.islem([&] { sunumYaz(false, {}); }))
        throw DepoHatasi("Sunum izninin bittiği yazılamadı");
    return true;
}

} // namespace kelam
