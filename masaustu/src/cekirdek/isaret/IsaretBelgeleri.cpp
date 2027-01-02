#include "cekirdek/isaret/IsaretBelgeleri.h"

#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <QJsonValue>
#include <QUuid>

#include <algorithm>

namespace kelam {

namespace {

// org.json optString(ad, varsayilan): eksik/null → varsayılan, sayı ve mantıksal değer metne çevrilir.
QString metinAlani(const QJsonObject& o, const QString& ad, const QString& varsayilan = {})
{
    return sozluk_json::degerMetni(o.value(ad)).value_or(varsayilan);
}

// metinYaDaNull: isNull(ad) ? null : optString(ad).
std::optional<QString> metinYaDaNull(const QJsonObject& o, const QString& ad)
{
    return sozluk_json::degerMetni(o.value(ad));
}

QJsonValue yaDaNull(const std::optional<QString>& deger)
{
    return deger ? QJsonValue(*deger) : QJsonValue(QJsonValue::Null);
}

} // namespace

QString yeniAnahtar()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

// ---- not ----

bool Isaret::notlu() const
{
    return !CapaCozucu::bos(notMetni);
}

QJsonObject Isaret::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("bookId"), kitap);
    o.insert(QStringLiteral("chapterIndex"), bolum);
    o.insert(QStringLiteral("startPosition"), bas);
    o.insert(QStringLiteral("endPosition"), son);
    o.insert(QStringLiteral("startLocatorJson"), yaDaNull(basKonum));
    o.insert(QStringLiteral("endLocatorJson"), yaDaNull(sonKonum));
    o.insert(QStringLiteral("selectedText"), secili);
    o.insert(QStringLiteral("note"), notMetni);
    o.insert(QStringLiteral("color"), renk);
    o.insert(QStringLiteral("type"), tur);
    o.insert(QStringLiteral("createdAt"), olusturma);
    return o;
}

Isaret Isaret::belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs)
{
    Isaret i;
    i.anahtar = anahtar;
    i.kitap = metinAlani(doc, QStringLiteral("bookId"));
    i.bolum = json::optInt(doc, QStringLiteral("chapterIndex"), 0);
    i.bas = json::optInt(doc, QStringLiteral("startPosition"), 0);
    i.son = json::optInt(doc, QStringLiteral("endPosition"), 0);
    i.basKonum = metinYaDaNull(doc, QStringLiteral("startLocatorJson"));
    i.sonKonum = metinYaDaNull(doc, QStringLiteral("endLocatorJson"));
    i.secili = metinAlani(doc, QStringLiteral("selectedText"));
    i.notMetni = metinAlani(doc, QStringLiteral("note"));
    i.renk = metinAlani(doc, QStringLiteral("color"));
    i.olusturma = json::optLong(doc, QStringLiteral("createdAt"), damgaMs);
    i.tur = metinAlani(doc, QStringLiteral("type"), TUR_VURGU);
    i.guncelleme = damgaMs;
    return i;
}

// ---- yer_imi ----

std::optional<int> YerImi::karakter() const
{
    if (!(konum < 0))
        return std::nullopt;
    return json::kes<int>(-konum - 1);
}

double YerImi::karakterKonumu(int ofset)
{
    return -(double(std::max(0, ofset)) + 1);
}

QJsonObject YerImi::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("bookId"), kitap);
    o.insert(QStringLiteral("chapterIndex"), bolum);
    o.insert(QStringLiteral("position"), konum);
    o.insert(QStringLiteral("locatorJson"), yaDaNull(konumJson));
    o.insert(QStringLiteral("title"), baslik);
    o.insert(QStringLiteral("createdAt"), olusturma);
    return o;
}

YerImi YerImi::belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs)
{
    YerImi y;
    y.anahtar = anahtar;
    y.kitap = metinAlani(doc, QStringLiteral("bookId"));
    y.bolum = json::optInt(doc, QStringLiteral("chapterIndex"), 0);
    y.konum = json::optDouble(doc, QStringLiteral("position"), 0.0);
    y.konumJson = metinYaDaNull(doc, QStringLiteral("locatorJson"));
    y.baslik = metinAlani(doc, QStringLiteral("title"));
    y.olusturma = json::optLong(doc, QStringLiteral("createdAt"), damgaMs);
    y.guncelleme = damgaMs;
    return y;
}

} // namespace kelam
