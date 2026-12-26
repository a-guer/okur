#include "cekirdek/hesap/KayitIstemcisi.h"

#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/OnayMetinleri.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QtEndian>

namespace kelam {

KayitIstemcisi::KayitIstemcisi(QUrl sunucu, int zamanAsimiMs, AgIptali iptal)
    : sunucu_(sunucu), istemci_(std::move(sunucu), zamanAsimiMs, std::move(iptal))
{
}

QByteArray KayitIstemcisi::govde(const KayitIstegi& istek)
{
    const QJsonObject g{
        {QStringLiteral("code"), istek.kod},
        {QStringLiteral("consentAt"), double(istek.onayZamani)},
        {QStringLiteral("readerKey"), istek.okuyucuAnahtari},
        {QStringLiteral("deviceId"), istek.kurulumKimligi},
        {QStringLiteral("kind"), istek.tur},
    };
    return QJsonDocument(g).toJson(QJsonDocument::Compact);
}

Kimlik KayitIstemcisi::kayitOl(const KayitIstegi& istek)
{
    const QJsonObject y = istemci_.cagir("POST", QStringLiteral("v1/register"), QString(), govde(istek));
    Kimlik k;
    k.sunucu = sunucu_;
    k.kullaniciKimligi = y.value(u"userId").toString();
    k.token = y.value(u"token").toString();
    k.sunucuCihazKimligi = y.value(u"deviceId").toString();
    if (k.kullaniciKimligi.isEmpty() || k.token.isEmpty() || k.sunucuCihazKimligi.isEmpty())
        throw AgHatasi("Geçersiz kayıt yanıtı");
    const QString ad = y.value(u"username").toString().trimmed();
    k.hesapAdi = ad.isEmpty() ? k.kullaniciKimligi : ad;
    k.cihazAdi = y.value(u"deviceName").toString().trimmed();
    return k;
}

QUrl varsayilanSunucu()
{
    const QString ortam = qEnvironmentVariable("KELAM_SUNUCU").trimmed();
    if (!ortam.isEmpty())
        return QUrl(ortam);
    const auto baglanti = baglantiDosyasi::etkin();
    return baglanti ? baglanti->kayitSunucusu : QUrl();
}

QString kayitKodunuTemizle(const QString& girdi)
{
    QString kod;
    for (const QChar c : girdi) {
        if (c.isSpace() || c == u'-')
            continue;
        if (c < u'0' || c > u'9')
            return {};
        kod += c;
    }
    return kod.size() == 8 ? kod : QString();
}

QString kayitKoduUret(const QByteArray& sir, qint64 zamanMs)
{
    // floorDiv: 1970 öncesi zamanlarda da sunucu (Python //) gibi.
    const qint64 adim = zamanMs >= 0 ? zamanMs / 30000 : -((-zamanMs + 29999) / 30000);
    QByteArray sayac(8, '\0');
    qToBigEndian(quint64(adim), sayac.data());
    const QByteArray ozet = QMessageAuthenticationCode::hash(sayac, sir, QCryptographicHash::Sha1);
    const int kayma = ozet[ozet.size() - 1] & 0x0F;   // RFC 4226 dinamik kesme
    const quint32 sayi = (quint32(quint8(ozet[kayma]) & 0x7F) << 24) | (quint32(quint8(ozet[kayma + 1])) << 16)
        | (quint32(quint8(ozet[kayma + 2])) << 8) | quint32(quint8(ozet[kayma + 3]));
    return QStringLiteral("%1").arg(sayi % 100000000u, 8, 10, QLatin1Char('0'));
}

QString baglanHataMetni(const SunucuHatasi& hata)
{
    if (hata.kod == u"consent_required")
        return {};
    if (hata.kod == u"code_invalid")
        return BaglanMetinleri::KOD_GECERSIZ;
    if (hata.kod == u"device_limit")
        return BaglanMetinleri::CIHAZ_SINIRI;
    const QString ileti = hata.ileti.trimmed();
    return ileti.isEmpty() ? BaglanMetinleri::SUNUCU_HATASI : ileti;
}

QString agHataMetni()
{
    return QStringLiteral(
        "Sunucuya ulaşılamadı. Tailscale bağlı mı (Mullvad VPN açıksa Tailscale ile birlikte çalışacak şekilde ayarlı "
        "mı) ve adres doğru mu, kontrol edip tekrar dene.");
}

} // namespace kelam
