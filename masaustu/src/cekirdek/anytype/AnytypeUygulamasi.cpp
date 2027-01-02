#include "cekirdek/anytype/AnytypeUygulamasi.h"

#include "cekirdek/anytype/OzelCss.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

// Ayarlar'da tek satır gösterilir; yol içermez.
const QString kOkunamadi = u"Anytype'ın custom.css dosyası okunamadı."_s;
const QString kYazilamadi = u"Anytype'ın custom.css dosyasına yazılamadı."_s;

bool hataVer(QString* hata, const QString& metin)
{
    if (hata)
        *hata = metin;
    return false;
}

} // namespace

QStringList varsayilanKokler()
{
    const QString kok = qEnvironmentVariable("KELAM_ANYTYPE_UYGULAMA_KOKU");
    if (!kok.isEmpty())
        return {kok};
    // Electron'un `appData` kökü (anytype-ts `userData` = bu kök + uygulama adı).
    const QString ev = QDir::homePath();
#if defined(Q_OS_MACOS)
    return {ev + u"/Library/Application Support"_s};
#else
    QString yapilandirma = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (yapilandirma.isEmpty())
        yapilandirma = ev + u"/.config"_s;
    return {yapilandirma, ev + u"/.var/app/io.anytype.anytype/config"_s, ev + u"/snap/anytype/current/.config"_s};
#endif
}

std::optional<AnytypeUygulamaKlasoru> anytypeUygulamaKlasoru(const QStringList& kokler)
{
    for (const QString& kok : kokler) {
        for (const QString& ad : {u"anytype"_s, u"Anytype"_s}) {
            const QString aday = kok + u'/' + ad;
            QFile devconfig(aday + u"/devconfig.json"_s);
            if (!QFileInfo(devconfig.fileName()).isFile())
                continue;
            AnytypeUygulamaKlasoru sonuc{aday};
            // Okunamayan ya da bozuk JSON: boş nesne → klasör aday, CSS kapalı değil.
            const QJsonObject o = devconfig.open(QIODevice::ReadOnly)
                ? QJsonDocument::fromJson(devconfig.readAll()).object()
                : QJsonObject{};
            const QString tasinmis = o.value(u"userDataPath"_s).toString();
            if (QDir::isAbsolutePath(tasinmis)) // Electron göreli yolu reddeder
                sonuc.klasor = tasinmis;
            sonuc.ozelCssKapali = o.value(u"disableCss"_s).toBool();
            return sonuc;
        }
    }
    return std::nullopt;
}

QStringList kalanOzelCssKlasorleri(const QStringList& kokler)
{
    QStringList sonuc;
    for (const QString& kok : kokler)
        for (const QString& ad : {u"anytype"_s, u"Anytype"_s})
            if (const QString aday = kok + u'/' + ad; QFileInfo::exists(aday + u"/custom.css"_s))
                sonuc << aday;
    return sonuc;
}

bool ozelCssUygula(const QString& klasor, bool acik, const QByteArray& yaziTipiTtf, QString* hata)
{
    const QString yol = klasor + u"/custom.css"_s;
    QFile dosya(yol);
    const bool vardi = dosya.exists();
    QByteArray mevcut;
    if (vardi) {
        if (!dosya.open(QIODevice::ReadOnly))
            return hataVer(hata, kOkunamadi);
        mevcut = dosya.readAll();
        if (dosya.error() != QFileDevice::NoError)
            return hataVer(hata, kOkunamadi);
        dosya.close();
    }
    // Latin-1 bayt ile karakter arasında birebirdir; işaretler ve Okur bölümü ASCII olduğundan kullanıcının baytları
    // (UTF-8 olmasa da) gidiş-dönüşte aynen kalır.
    const QString metin = QString::fromLatin1(mevcut);
    const QByteArray yeni = (acik ? birlestir(metin, okurBolumu(yaziTipiTtf)) : cikar(metin)).toLatin1();
    if (yeni == mevcut)
        return true;
    // QSaveFile yazılamayan var olan dosyayı ve yazılamayan klasörü kendisi reddeder (sınama bunu sabitler).
    QSaveFile kayit(yol);
    if (!kayit.open(QIODevice::WriteOnly) || kayit.write(yeni) != yeni.size() || !kayit.commit())
        return hataVer(hata, kYazilamadi);
    return true;
}

} // namespace kelam::anytype
