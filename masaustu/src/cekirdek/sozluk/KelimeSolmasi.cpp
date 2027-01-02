#include "cekirdek/sozluk/KelimeSolmasi.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace kelam::kelime_solma {

qint64 gun(qint64 an)
{
    const qint64 g = an / GUN_MS;
    return an % GUN_MS < 0 ? g - 1 : g;
}

std::optional<int> puan(const QList<qint64>& bakislar, const QList<qint64>& gunler, const std::optional<RenkKaydi>& kayit,
                        std::optional<qint64> baslikBakisi)
{
    if (kayit && kayit->kapali)
        return std::nullopt;
    std::optional<qint64> baslangic = baslikBakisi;
    if (!bakislar.isEmpty())
        baslangic = *std::ranges::min_element(bakislar);
    if (kayit)
        baslangic = std::max(baslangic.value_or(kayit->tarih), kayit->tarih);
    if (!baslangic)
        return 0;
    const qint64 ilkGun = gun(*baslangic);
    QSet<qint64> bakilanGunler;
    for (qint64 an : bakislar)
        bakilanGunler.insert(gun(an));
    int p = 0;
    for (qint64 g : birlestir(QList<qint64>(bakilanGunler.cbegin(), bakilanGunler.cend()), gunler))
        if (g > ilkGun)
            p = std::clamp(p + (bakilanGunler.contains(g) ? -2 : 1), 0, EN_COK_PUAN);
    return p;
}

std::optional<QList<qint64>> gunleri(const QJsonObject& doc)
{
    const QJsonValue v = doc.value(QStringLiteral("gunler"));
    if (!v.isArray())
        return std::nullopt;
    QList<qint64> l;
    for (const QJsonValue& g : v.toArray())
        if (g.isDouble() && std::floor(g.toDouble()) == g.toDouble())
            l.append(g.toInteger());
    return birlestir(l, {});
}

QJsonObject belge(const QList<qint64>& gunler, const QJsonObject& taban)
{
    QJsonArray a;
    for (qint64 g : birlestir(gunler, {}))
        a.append(g);
    QJsonObject o = taban;
    o.insert(QStringLiteral("gunler"), a);
    return o;
}

QList<qint64> birlestir(const QList<qint64>& a, const QList<qint64>& b)
{
    QList<qint64> l = a + b;
    std::ranges::sort(l);
    l.erase(std::unique(l.begin(), l.end()), l.end());
    return l;
}

} // namespace kelam::kelime_solma
