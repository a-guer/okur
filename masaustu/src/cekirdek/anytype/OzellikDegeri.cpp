#include "cekirdek/anytype/OzellikDegeri.h"

#include <QDateTime>
#include <QJsonArray>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace kelam::anytype::ozellik_degeri {

bool tarihMetni(const QJsonValue& v)
{
    static const QRegularExpression tarih(u"^\\d{4}-\\d{2}-\\d{2}([T ]|$)"_s);
    return v.isString() && tarih.match(v.toString()).hasMatch();
}

std::optional<qint64> tarihMs(const QJsonValue& v)
{
    if (v.isDouble()) {
        const double d = v.toDouble();
        return qint64(d < 1e11 ? d * 1000 : d);   // saniye ya da ms
    }
    if (tarihMetni(v)) {
        const QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
        if (t.isValid()) return t.toMSecsSinceEpoch();
    }
    return std::nullopt;
}

bool bos(const QJsonValue& v)
{
    return v.isUndefined() || v.isNull() || (v.isBool() && !v.toBool()) || (v.isString() && v.toString().isEmpty())
        || (v.isArray() && v.toArray().isEmpty());
}

namespace {

bool yok(const QJsonValue& v) { return v.isUndefined() || v.isNull(); }
bool sifir(const QJsonValue& v) { return v.isDouble() && v.toDouble() == 0; }
// Tek öğeli dize dizisinin öğesi (seçimin okunan biçimi); başka her değer kendisi.
QJsonValue tekil(const QJsonValue& v)
{
    if (!v.isArray()) return v;
    const QJsonArray d = v.toArray();
    return d.size() == 1 && d.at(0).isString() ? d.at(0) : v;
}

}  // namespace

bool ayniDeger(const QJsonValue& a, const QJsonValue& b)
{
    if ((yok(a) && sifir(b)) || (sifir(a) && yok(b))) return true;
    if (bos(a) || bos(b)) return bos(a) && bos(b);
    if (a.isString() != b.isString())
        if (const QJsonValue x = tekil(a), y = tekil(b); x.isString() && y.isString()) return x == y;
    if (tarihMetni(a) || tarihMetni(b)) {
        const auto x = tarihMs(a), y = tarihMs(b);
        if (x && y) return *x == *y;
    }
    if (a.isDouble() && b.isDouble()) return a.toDouble() == b.toDouble();
    return a == b;
}

void isteDegiseniBirak(QJsonObject* yazilacak, QJsonObject* kayitli, const QJsonObject& eskiKayitli, const QJsonObject& ilk,
    const QJsonObject& geri, const QJsonObject& geriKayitli)
{
    for (const QString& ad : yazilacak->keys()) {
        const QJsonValue simdiki = geri.value(ad);
        if (ayniDeger(ilk.value(ad), simdiki)) continue;
        if (ayniDeger(yazilacak->value(ad), simdiki)) continue;
        if (geriKayitli.contains(ad) && ayniDeger(geriKayitli.value(ad), simdiki)) continue;
        yazilacak->remove(ad);
        if (eskiKayitli.contains(ad))
            kayitli->insert(ad, eskiKayitli.value(ad));
        else
            kayitli->remove(ad);
    }
}

}  // namespace kelam::anytype::ozellik_degeri
