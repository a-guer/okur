#include "cekirdek/anytype/SayfaAgaci.h"

#include <QDateTime>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

QString hizaNormal(const QString& h) { return h == u"left"_s ? QString() : h; }

Agac::Agac(const QJsonArray& bloklar)
{
    QList<int> yigin;   // yigin[d]: d derinliğindeki son blok
    for (const QJsonValue& v : bloklar) {
        const QJsonObject o = v.toObject();
        SayfaBlogu s{o.value(u"id"_s).toString(), o.value(u"type"_s).toString(), o.value(u"text"_s).toString(),
            hizaNormal(o.value(u"align"_s).toString()), -1};
        const int girinti = std::max(0, o.value(u"indent"_s).toInt());
        const int i = int(b.size());
        if (girinti > 0 && !yigin.isEmpty()) s.ebeveyn = yigin[std::min(girinti, int(yigin.size())) - 1];
        yigin.resize(std::min(girinti, int(yigin.size())));
        yigin.append(i);
        if (s.ebeveyn < 0) {
            ustSira.insert(i, int(ustler.size()));
            ustler << i;
        } else {
            cocuklar[s.ebeveyn] << i;
        }
        if (!s.id.isEmpty() && !sira.contains(s.id)) sira.insert(s.id, i);
        b << s;
        cocuklar.append(QList<int>());
    }
}

int Agac::kardes(int i, int yon) const
{
    const QList<int>& k = kardesler(i);
    const qsizetype yer = (b[i].ebeveyn < 0 ? qsizetype(ustSira.value(i)) : k.indexOf(i)) + (yon < 0 ? -1 : 1);
    return yer >= 0 && yer < k.size() ? k[yer] : -1;
}

QList<int> notSatirlari(const Agac& a, const QStringList& kimlikler)
{
    QList<int> l;
    for (const QString& id : kimlikler)
        if (const int i = a.bul(id); i >= 0) l << i;
    std::sort(l.begin(), l.end());
    l.removeIf([&, ilk = l.value(0)](int i) { return a.b[i].ebeveyn != a.b[ilk].ebeveyn; });
    return l;
}

std::optional<QList<int>> komsuyaKadar(const Agac& a, int satir, int yon, const QString& komsu)
{
    QList<int> l;
    for (int i = a.kardes(satir, yon); i >= 0; i = a.kardes(i, yon)) {
        if (!komsu.isEmpty() && a.b[i].id == komsu) return l;
        l << i;
    }
    return komsu.isEmpty() ? std::optional(l) : std::nullopt;
}

QSet<int> enUzunArtan(const QList<std::pair<int, int>>& ogeler)
{
    QList<int> uclar;     // uzunluk-1 → ogeler indisi
    QList<int> onceki(ogeler.size(), -1);
    for (int i = 0; i < ogeler.size(); ++i) {
        const int v = ogeler[i].second;
        int lo = 0, hi = int(uclar.size());
        while (lo < hi) {
            const int m = (lo + hi) / 2;
            if (ogeler[uclar[m]].second < v)
                lo = m + 1;
            else
                hi = m;
        }
        if (lo > 0) onceki[i] = uclar[lo - 1];
        if (lo == uclar.size())
            uclar << i;
        else
            uclar[lo] = i;
    }
    QSet<int> sonuc;
    for (int i = uclar.isEmpty() ? -1 : uclar.last(); i >= 0; i = onceki[i]) sonuc.insert(ogeler[i].first);
    return sonuc;
}

QJsonObject nesneGovdesi(const QJsonObject& o)
{
    return o.value(u"object"_s).isObject() ? o.value(u"object"_s).toObject() : o;
}

bool arsivde(const QJsonObject& nesne)
{
    if (nesne.value(u"archived"_s).toBool()) return true;
    const QJsonValue p = nesne.value(u"properties"_s);
    if (p.isObject()) return p.toObject().value(u"is_archived"_s).toBool() || p.toObject().value(u"isArchived"_s).toBool();
    return false;
}

std::optional<qint64> tarihOzelligi(const QJsonObject& nesne, const QString& ad)
{
    const QJsonValue p = nesne.value(u"properties"_s);
    QJsonValue v;
    if (p.isObject()) {
        v = p.toObject().value(ad);
    } else if (p.isArray()) {
        for (const QJsonValue& x : p.toArray()) {
            const QJsonObject o = x.toObject();
            if (o.value(u"key"_s).toString() == ad) {
                v = o.contains(u"date"_s) ? o.value(u"date"_s) : o.value(u"value"_s);
                break;
            }
        }
    }
    if (v.isDouble()) {
        const double d = v.toDouble();
        return qint64(d < 1e11 ? d * 1000 : d);   // saniye ya da ms
    }
    if (v.isString()) {
        const QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
        if (t.isValid()) return t.toMSecsSinceEpoch();
    }
    return std::nullopt;
}

}  // namespace kelam::anytype
