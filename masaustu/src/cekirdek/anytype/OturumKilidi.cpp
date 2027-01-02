#include "cekirdek/anytype/OturumKilidi.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace kelam::anytype {

namespace {
const QString K_CIHAZ = QStringLiteral("cihaz");
const QString K_AD = QStringLiteral("ad");
const QString K_ACILIS = QStringLiteral("acilis");
const QString K_NABIZ = QStringLiteral("nabiz");
const QString K_ISTEK = QStringLiteral("kapatmaIstegi");
const QString K_ZAMAN = QStringLiteral("zaman");
const QString K_ADLAR = QStringLiteral("adlar");

qint64 sayi(const QJsonValue& v)
{
    return v.isDouble() ? qint64(v.toDouble()) : 0;
}
}  // namespace

OturumKaydi OturumKaydi::jsondan(const QByteArray& json)
{
    OturumKaydi k;
    QJsonParseError hata;
    const QJsonDocument d = QJsonDocument::fromJson(json, &hata);
    if (hata.error != QJsonParseError::NoError || !d.isObject())
        return k;
    const QJsonObject o = d.object();
    if (!o.value(K_CIHAZ).isString())
        return k;
    k.cihaz = o.value(K_CIHAZ).toString();
    k.ad = o.value(K_AD).toString();
    k.acilis = sayi(o.value(K_ACILIS));
    k.nabiz = sayi(o.value(K_NABIZ));
    if (o.value(K_ISTEK).isObject()) {
        const QJsonObject i = o.value(K_ISTEK).toObject();
        if (i.value(K_CIHAZ).isString() && !i.value(K_CIHAZ).toString().isEmpty())
            k.istek = KapatmaIstegi{i.value(K_CIHAZ).toString(), i.value(K_AD).toString(), sayi(i.value(K_ZAMAN))};
    }
    const QJsonObject adlar = o.value(K_ADLAR).toObject();
    for (auto it = adlar.begin(); it != adlar.end(); ++it)
        if (const QString ad = it->toString(); !ad.isEmpty())
            k.adlar.insert(it.key(), ad);
    return k;
}

QByteArray OturumKaydi::jsona() const
{
    QJsonObject o{{K_CIHAZ, cihaz}, {K_AD, ad}, {K_ACILIS, double(acilis)}, {K_NABIZ, double(nabiz)}};
    if (istek)
        o.insert(K_ISTEK, QJsonObject{{K_CIHAZ, istek->cihaz}, {K_AD, istek->ad}, {K_ZAMAN, double(istek->zaman)}});
    if (!adlar.isEmpty()) {
        QJsonObject l;
        for (auto it = adlar.cbegin(); it != adlar.cend(); ++it)
            l.insert(it.key(), it.value());
        o.insert(K_ADLAR, l);
    }
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

bool NabizIzleyici::gozle(const OturumKaydi& kayit, qint64 yerelSimdi)
{
    if (kayit.bos())
        return false;
    const auto it = gorusler_.find(kayit.cihaz);
    if (it == gorusler_.end()) {
        Gorus g;
        g.nabiz = kayit.nabiz;
        const qint64 yas = yerelSimdi - kayit.nabiz;
        g.ilkOlu = yas > OturumKilidi::OLU_MS;
        g.an = yerelSimdi - std::clamp<qint64>(yas, 0, OturumKilidi::OLU_MS);
        gorusler_.insert(kayit.cihaz, g);
    } else if (it->nabiz != kayit.nabiz) {
        it->nabiz = kayit.nabiz;
        it->an = yerelSimdi;
        it->ilkOlu = false;
    }
    return canli(kayit, yerelSimdi);
}

bool NabizIzleyici::canli(const OturumKaydi& kayit, qint64 yerelSimdi) const
{
    if (kayit.bos())
        return false;
    const auto it = gorusler_.constFind(kayit.cihaz);
    if (it == gorusler_.constEnd() || it->nabiz != kayit.nabiz)
        return kelam::anytype::OturumKilidi::canli(kayit, yerelSimdi);   // henüz gözlenmedi: saatle tahmin
    return !it->ilkOlu && yerelSimdi - it->an <= OturumKilidi::OLU_MS;
}

namespace OturumKilidi {

bool canli(const OturumKaydi& kayit, qint64 simdi)
{
    return !kayit.bos() && simdi - kayit.nabiz <= OLU_MS;
}

OturumKarari karar(const OturumKaydi& kayit, const QString& buCihaz, qint64 buAcilis, qint64 simdi, bool agVar,
                   bool sahibiydik, bool kaydediyordu, std::optional<bool> canliGozlemi)
{
    if (!agVar)
        return OturumKarari::Surdur;
    const bool kayitCanli = canliGozlemi ? (*canliGozlemi && !kayit.bos()) : canli(kayit, simdi);
    if (!kayitCanli)
        return OturumKarari::Al;
    if (kayit.cihaz == buCihaz) {
        if (kayit.istek && kayit.istek->cihaz != buCihaz)
            return OturumKarari::Kapan;
        return sahibiydik ? OturumKarari::Surdur : OturumKarari::Al;
    }
    if (kayit.istek && kayit.istek->cihaz == buCihaz)
        return OturumKarari::BekleBirak;
    if (!sahibiydik)
        return kaydediyordu && kayit.acilis > buAcilis ? OturumKarari::Al : OturumKarari::BaskasiAcik;
    if (kayit.istek && kayit.istek->cihaz == kayit.cihaz)
        return OturumKarari::Kapan;
    return kayit.acilis < buAcilis ? OturumKarari::BaskasiAcik : OturumKarari::Al;
}

bool yanitYok(const OturumKaydi& kayit, const QString& buCihaz, qint64 simdi, std::optional<bool> canliGozlemi)
{
    return (canliGozlemi ? (*canliGozlemi && !kayit.bos()) : canli(kayit, simdi)) && kayit.cihaz != buCihaz && kayit.istek && kayit.istek->cihaz == buCihaz
           && simdi - kayit.istek->zaman >= ISTEK_ZAMAN_ASIMI_MS;
}

}  // namespace OturumKilidi

}  // namespace kelam::anytype
