#include "cekirdek/anytype/OturumNesnesi.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {
QString kodla(const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }
}  // namespace

const QString OturumNesnesi::OZELLIK = u"okur_oturum"_s;
const QString OturumNesnesi::TUR = u"okur_oturum_turu"_s;

OturumNesnesi::OturumNesnesi(AnytypeIstemcisi& istemci, QString alan, QString onbellekKimlik)
    : istemci_(istemci), alan_(std::move(alan)), nesne_(std::move(onbellekKimlik))
{
}

QJsonArray OturumNesnesi::sayfalar(const QString& yol, QString* hata)
{
    QJsonArray hepsi;
    constexpr int SAYFA = 100;
    for (int ofset = 0, tur = 0; tur < 200; ++tur) {
        const auto y = istemci_.istek("GET", yol, std::nullopt, hata,
            {{u"limit"_s, QString::number(SAYFA)}, {u"offset"_s, QString::number(ofset)}});
        if (!y)
            return {};
        const QJsonArray veri = y->value(u"data"_s).toArray();
        for (const QJsonValue& v : veri)
            hepsi.append(v);
        if (!y->value(u"has_more"_s).toBool() || veri.isEmpty())
            break;
        ofset += int(veri.size());
    }
    return hepsi;
}

bool OturumNesnesi::hazirla(QString* hata)
{
    hata->clear();
    const QString yol = u"/v2/spaces/"_s + kodla(alan_);
    {
        const QJsonArray ozellikler = sayfalar(yol + u"/properties"_s, hata);
        if (!hata->isEmpty())
            return false;
        bool var = false;
        for (const QJsonValue& v : ozellikler)
            var = var || v.toObject().value(u"key"_s).toString() == OZELLIK;
        if (!var && istemci_.ozellikOlustur(alan_,
                QJsonObject{{u"key"_s, OZELLIK}, {u"name"_s, u"Okur oturumu"_s}, {u"format"_s, u"text"_s}}, hata)
                        .isEmpty())
            return false;
    }
    {
        const QJsonArray turler = sayfalar(yol + u"/types"_s, hata);
        if (!hata->isEmpty())
            return false;
        bool var = false;
        for (const QJsonValue& v : turler)
            var = var || v.toObject().value(u"key"_s).toString() == TUR;
        if (!var && istemci_.turOlustur(alan_,
                QJsonObject{{u"name"_s, u"Okur oturumu"_s}, {u"plural_name"_s, u"Okur oturumları"_s},
                    {u"api_key"_s, TUR}, {u"layout"_s, u"basic"_s},
                    {u"property_definitions"_s,
                        QJsonArray{QJsonObject{{u"property"_s, OZELLIK}, {u"section"_s, u"hidden"_s}}}}},
                hata)
                        .isEmpty())
            return false;
    }
    const QJsonArray bulunan = istemci_.ara(alan_, TUR, QString(), hata);
    if (!hata->isEmpty())
        return false;
    QString en;
    for (const QJsonValue& v : bulunan) {
        const QString id = v.toObject().value(u"id"_s).toString();
        if (!id.isEmpty() && (en.isEmpty() || id < en))
            en = id;
    }
    if (!en.isEmpty()) {
        nesne_ = en;
        return true;
    }
    if (!nesne_.isEmpty() && istemci_.nesneOku(alan_, nesne_, hata).has_value())
        return true;   // arama dizini henüz görmüyor ama nesne okunuyor
    hata->clear();
    const QString yeni = istemci_.nesneOlustur(alan_,
        QJsonObject{{u"type"_s, TUR},
            {u"properties"_s, QJsonObject{{u"name"_s, u"Okur oturumu"_s}, {OZELLIK, QString::fromUtf8(OturumKaydi{}.jsona())}}}},
        u"okur-oturum-nesnesi"_s, hata);
    if (yeni.isEmpty())
        return false;
    nesne_ = yeni;
    return true;
}

bool OturumNesnesi::yenidenTara(QString* hata)
{
    hata->clear();
    const QJsonArray bulunan = istemci_.ara(alan_, TUR, QString(), hata);
    if (!hata->isEmpty())
        return false;
    QString en;
    for (const QJsonValue& v : bulunan) {
        const QString id = v.toObject().value(u"id"_s).toString();
        if (!id.isEmpty() && (en.isEmpty() || id < en))
            en = id;
    }
    if (en.isEmpty() || en == nesne_)
        return false;
    nesne_ = en;
    return true;
}

std::optional<OturumKaydi> OturumNesnesi::oku(QString* hata)
{
    if (nesne_.isEmpty()) {
        *hata = u"oturum nesnesi hazır değil"_s;
        return std::nullopt;
    }
    const auto o = istemci_.nesneOku(alan_, nesne_, hata);
    if (!o)
        return std::nullopt;
    // Okuma biçimi: "properties" {anahtar: değer} nesnesi (alan henüz yazılmamışsa yok → boş kayıt).
    const QJsonObject nesne = o->value(u"object"_s).isObject() ? o->value(u"object"_s).toObject() : *o;
    const QJsonValue v = nesne.value(u"properties"_s).toObject().value(OZELLIK);
    if (v.isString())
        return OturumKaydi::jsondan(v.toString().toUtf8());
    return OturumKaydi{};
}

bool OturumNesnesi::yaz(const OturumKaydi& kayit, QString* hata)
{
    if (nesne_.isEmpty()) {
        *hata = u"oturum nesnesi hazır değil"_s;
        return false;
    }
    const QJsonArray islem{QJsonObject{{u"op"_s, u"set_properties"_s},
        {u"set"_s, QJsonObject{{OZELLIK, QString::fromUtf8(kayit.jsona())}}}}};
    return istemci_.yamala(alan_, nesne_, islem, hata).has_value();
}

}  // namespace kelam::anytype
