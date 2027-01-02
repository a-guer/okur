#pragma once

// org.json'un opt* okuma kuralları (Android konumları JSONObject ile okur), konum ve kayıt belgeleri için.
//   optInt     sayı → kesilir (doymalı, NaN → 0); sayısal dize → ayrıştırılıp kesilir; değilse varsayılan
//   optLong    optInt gibi, 64 bit
//   optDouble  sayı ya da sayısal dize; değilse varsayılan
//   optBoolean bool ya da "true"/"false" (büyük/küçük harf duyarsız); değilse varsayılan
//   optString  dize; değilse varsayılan. (org.json sayıyı/null'u metne çevirirdi; konum alanlarında bu
//              yalnız bozuk girdide olur ve masaüstü onu boş sayar.)
// Yazma yanı: yaz, tek bir değerin Qt yazıcısıyla kompakt metni (konum metinleri anahtar sırası korunarak elle
// dizilir; dize kaçışı ve sayı biçimi QJsonDocument'inkiyle aynı).

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <cmath>
#include <limits>
#include <optional>

namespace kelam::json {

inline std::optional<double> sayi(const QJsonValue& v)
{
    if (v.isDouble())
        return v.toDouble();
    if (v.isString()) {
        bool tamam = false;
        const double d = v.toString().trimmed().toDouble(&tamam);
        if (tamam)
            return d;
    }
    return std::nullopt;
}

template <typename T>
T kes(double d)
{
    if (std::isnan(d))
        return 0;
    if (d >= double(std::numeric_limits<T>::max()))
        return std::numeric_limits<T>::max();
    if (d <= double(std::numeric_limits<T>::min()))
        return std::numeric_limits<T>::min();
    return T(d);
}

inline int optInt(const QJsonObject& o, const QString& ad, int varsayilan)
{
    const auto d = sayi(o.value(ad));
    return d ? kes<int>(*d) : varsayilan;
}

inline qint64 optLong(const QJsonObject& o, const QString& ad, qint64 varsayilan)
{
    const QJsonValue v = o.value(ad);
    // Qt 6 tam sayıyı qint64 saklar: 2^53'ten büyük değer çift duyarlığa düşmeden okunur.
    if (v.isDouble()) {
        const qint64 tam = v.toInteger(std::numeric_limits<qint64>::min());
        if (tam != std::numeric_limits<qint64>::min())
            return tam;
    }
    const auto d = sayi(v);
    return d ? kes<qint64>(*d) : varsayilan;
}

inline double optDouble(const QJsonObject& o, const QString& ad, double varsayilan)
{
    return sayi(o.value(ad)).value_or(varsayilan);
}

inline bool optBoolean(const QJsonObject& o, const QString& ad, bool varsayilan)
{
    const QJsonValue v = o.value(ad);
    if (v.isBool())
        return v.toBool();
    if (v.isString()) {
        if (v.toString().compare(QLatin1String("true"), Qt::CaseInsensitive) == 0)
            return true;
        if (v.toString().compare(QLatin1String("false"), Qt::CaseInsensitive) == 0)
            return false;
    }
    return varsayilan;
}

inline QString optString(const QJsonObject& o, const QString& ad, const QString& varsayilan = {})
{
    const QJsonValue v = o.value(ad);
    return v.isString() ? v.toString() : varsayilan;
}

inline QString yaz(const QJsonValue& v)
{
    const QByteArray dizi = QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(dizi.mid(1, dizi.size() - 2));
}

} // namespace kelam::json
