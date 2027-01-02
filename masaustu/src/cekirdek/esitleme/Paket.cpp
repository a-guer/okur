#include "cekirdek/esitleme/Paket.h"

#include "cekirdek/depo/Hlc.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace kelam::paket {

QByteArray degisiklikJson(const GidenDegisiklik& d)
{
    const QJsonObject o{
        {QStringLiteral("ns"), d.ns},
        {QStringLiteral("key"), d.key},
        {QStringLiteral("doc"), d.doc ? QJsonValue(*d.doc) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("hlc"), d.hlc},
        {QStringLiteral("deleted"), d.silindi},
    };
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

namespace {
constexpr qsizetype ZARF = 14;   // {"changes":[]}

QByteArray govdeParcalardan(const QList<QByteArray>& parcalar)
{
    QByteArray g("{\"changes\":[");
    for (qsizetype i = 0; i < parcalar.size(); ++i) {
        if (i > 0)
            g += ',';
        g += parcalar[i];
    }
    g += "]}";
    return g;
}
} // namespace

QByteArray govde(const QList<GidenDegisiklik>& degisiklikler)
{
    QList<QByteArray> parcalar;
    parcalar.reserve(degisiklikler.size());
    for (const GidenDegisiklik& d : degisiklikler)
        parcalar.append(degisiklikJson(d));
    return govdeParcalardan(parcalar);
}

QList<QList<GidenDegisiklik>> paketle(const QList<GidenDegisiklik>& degisiklikler, int enCokDegisiklik,
                                      qsizetype enCokBayt)
{
    QList<QList<GidenDegisiklik>> paketler;
    QList<GidenDegisiklik> paket;
    qsizetype boy = ZARF;
    for (const GidenDegisiklik& d : degisiklikler) {
        const qsizetype b = degisiklikJson(d).size();
        if (!paket.isEmpty() && (paket.size() >= enCokDegisiklik || boy + 1 + b > enCokBayt)) {
            paketler.append(paket);
            paket.clear();
            boy = ZARF;
        }
        boy += b + (paket.isEmpty() ? 0 : 1);
        paket.append(d);
    }
    if (!paket.isEmpty())
        paketler.append(paket);
    return paketler;
}

namespace {

// Python'un kaçırdığı biçimiyle tırnaklı dizenin UTF-8 boyu.
qsizetype metinBoyu(QStringView s)
{
    qsizetype n = 2;
    for (qsizetype i = 0; i < s.size(); ++i) {
        const char16_t c = s[i].unicode();
        if (c == u'"' || c == u'\\' || c == u'\b' || c == u'\t' || c == u'\n' || c == u'\f' || c == u'\r')
            n += 2;
        else if (c < 0x20)
            n += 6;
        else if (c < 0x80)
            n += 1;
        else if (c < 0x800)
            n += 2;
        else if (QChar::isHighSurrogate(c) && i + 1 < s.size() && QChar::isLowSurrogate(s[i + 1].unicode())) {
            n += 4;
            ++i;
        } else
            n += 3;
    }
    return n;
}

} // namespace

qsizetype sunucuJsonBoyu(const QJsonValue& deger)
{
    switch (deger.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return 4;
    case QJsonValue::Bool:
        return deger.toBool() ? 4 : 5;
    case QJsonValue::Double:
        // Qt'nin yazdığı sayı (gönderilen budur; sunucu json.loads/dumps ile çoğunlukla aynı uzunlukta yazar).
        return QJsonDocument(QJsonArray{deger}).toJson(QJsonDocument::Compact).size() - 2;
    case QJsonValue::String:
        return metinBoyu(deger.toString());
    case QJsonValue::Array: {
        const QJsonArray a = deger.toArray();
        qsizetype n = 2 + (a.isEmpty() ? 0 : a.size() - 1);
        for (const QJsonValue& v : a)
            n += sunucuJsonBoyu(v);
        return n;
    }
    case QJsonValue::Object: {
        const QJsonObject o = deger.toObject();
        qsizetype n = 2 + (o.isEmpty() ? 0 : o.size() - 1);
        for (auto it = o.begin(); it != o.end(); ++it)
            n += metinBoyu(it.key()) + 1 + sunucuJsonBoyu(it.value());
        return n;
    }
    }
    return 4;
}

std::optional<QString> yerelDenetim(const GidenDegisiklik& d, qint64 simdi)
{
    static const QRegularExpression NS(QStringLiteral("^[a-z_]{1,32}\\z"));
    if (!NS.match(d.ns).hasMatch())
        return QStringLiteral("bad_ns");
    // Anahtar: 1–256 kod noktası; Cc (denetim) ve Cs (eşsiz vekil) yok (Python unicodedata.category).
    int kodNoktasi = 0;
    for (qsizetype i = 0; i < d.key.size(); ++i) {
        const QChar c = d.key[i];
        char32_t kn = c.unicode();
        if (c.isHighSurrogate() && i + 1 < d.key.size() && d.key[i + 1].isLowSurrogate()) {
            kn = QChar::surrogateToUcs4(c, d.key[i + 1]);
            ++i;
        } else if (c.isSurrogate()) {
            return QStringLiteral("bad_key");
        }
        if (QChar::category(kn) == QChar::Other_Control)
            return QStringLiteral("bad_key");
        ++kodNoktasi;
    }
    if (kodNoktasi < 1 || kodNoktasi > ANAHTAR_SINIRI)
        return QStringLiteral("bad_key");
    if (!Hlc::desen().match(d.hlc).hasMatch())
        return QStringLiteral("bad_hlc");
    if (Hlc::ms(d.hlc) > simdi + GELECEK_SINIRI_MS)
        return QStringLiteral("hlc_future");
    if (d.doc && sunucuJsonBoyu(*d.doc) > BELGE_SINIRI)
        return QStringLiteral("too_large");
    return std::nullopt;
}

} // namespace kelam::paket
