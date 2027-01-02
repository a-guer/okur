#include "cekirdek/sozluk/KelimeTekrar.h"

#include "cekirdek/konum/JsonAlani.h"

#include <QDate>
#include <QDateTime>
#include <QHash>

#include <algorithm>
#include <limits>

namespace kelam {

namespace {

constexpr int UST_BASAMAK = int(kelime_tekrar::ARALIKLAR.size());

} // namespace

QJsonObject TekrarKaydi::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("basamak"), basamak);
    o.insert(QStringLiteral("vade"), vade);
    o.insert(QStringLiteral("ilk"), ilk);
    o.insert(QStringLiteral("son"), son);
    o.insert(QStringLiteral("sayi"), sayi);
    o.insert(QStringLiteral("kapali"), kapali);
    return o;
}

TekrarKaydi TekrarKaydi::belgeden(const QJsonObject& doc)
{
    TekrarKaydi k;
    k.basamak = std::clamp(json::optInt(doc, QStringLiteral("basamak"), 0), 0, UST_BASAMAK);
    k.vade = json::optLong(doc, QStringLiteral("vade"), 0);
    k.ilk = json::optLong(doc, QStringLiteral("ilk"), 0);
    k.son = json::optLong(doc, QStringLiteral("son"), 0);
    k.sayi = json::optInt(doc, QStringLiteral("sayi"), 0);
    k.kapali = json::optBoolean(doc, QStringLiteral("kapali"), false);
    return k;
}

namespace kelime_tekrar {

qint64 gunBasi(qint64 an, const QTimeZone& dilim, int gun)
{
    return QDateTime::fromMSecsSinceEpoch(an, dilim).date().addDays(gun).startOfDay(dilim).toMSecsSinceEpoch();
}

TekrarKaydi basildi(const std::optional<TekrarKaydi>& once, Dugme dugme, qint64 simdi, const QTimeZone& dilim)
{
    TekrarKaydi k = once.value_or(TekrarKaydi{});
    if (dugme == Dugme::Sorma || dugme == Dugme::YenidenSor) {
        k.kapali = dugme == Dugme::Sorma;
        return k;
    }
    k.basamak = dugme == Dugme::Biliyorum ? std::min(k.basamak + 1, UST_BASAMAK) : 0;
    k.vade = gunBasi(simdi, dilim, k.basamak > 0 ? ARALIKLAR[size_t(k.basamak - 1)] : 0);
    if (k.ilk == 0)
        k.ilk = simdi;
    k.son = simdi;
    k.sayi = k.sayi < std::numeric_limits<int>::max() ? k.sayi + 1 : k.sayi;   // bozuk belge taşırmasın
    return k;
}

bool kartOlur(const Aday& a)
{
    if (a.kayit && a.kayit->kapali)
        return false;
    return a.kubbealti || (a.tdvTur == QLatin1String("dogrudan") && !a.tdvGizli);
}

QStringList sira(const QList<Aday>& adaylar, qint64 simdi, const QTimeZone& dilim)
{
    const qint64 bugun = gunBasi(simdi, dilim);
    QList<const Aday*> gelen, yeni;
    int bugunBaslayan = 0;
    for (const Aday& a : adaylar) {
        const bool sorulmus = a.kayit && a.kayit->ilk != 0;
        if (sorulmus && a.kayit->ilk >= bugun)
            ++bugunBaslayan;
        if (!kartOlur(a))
            continue;
        if (!sorulmus)
            yeni << &a;
        else if (a.kayit->vade <= simdi)
            gelen << &a;
    }
    std::sort(gelen.begin(), gelen.end(), [](const Aday* a, const Aday* b) {
        return a->kayit->vade != b->kayit->vade ? a->kayit->vade < b->kayit->vade : a->anahtar < b->anahtar;
    });
    std::sort(yeni.begin(), yeni.end(), [](const Aday* a, const Aday* b) {
        return a->sonBakis != b->sonBakis ? a->sonBakis > b->sonBakis : a->anahtar < b->anahtar;
    });
    yeni.resize(std::min<qsizetype>(yeni.size(), std::max(0, GUNDE_YENI - bugunBaslayan)));
    QStringList l;
    for (const Aday* a : gelen + yeni)
        l << a->anahtar;
    return l;
}

QStringList gostermeSirasi(const QList<Aday>& adaylar, qint64 simdi, const QTimeZone& dilim)
{
    const qint64 bugun = gunBasi(simdi, dilim);
    QHash<QString, qint64> bekleyen;   // bugün "Tekrar sor" denenler → basıldığı an
    for (const Aday& a : adaylar)
        if (a.kayit && a.kayit->ilk != 0 && a.kayit->basamak == 0 && a.kayit->son >= bugun)
            bekleyen.insert(a.anahtar, a.kayit->son);
    QStringList l = sira(adaylar, simdi, dilim);
    const auto sona = std::stable_partition(l.begin(), l.end(), [&](const QString& s) { return !bekleyen.contains(s); });
    std::stable_sort(sona, l.end(), [&](const QString& a, const QString& b) { return bekleyen.value(a) < bekleyen.value(b); });
    return l;
}

int kalanGun(const TekrarKaydi& k, qint64 simdi, const QTimeZone& dilim)
{
    const auto gun = [&](qint64 an) { return QDateTime::fromMSecsSinceEpoch(an, dilim).date(); };
    return int(std::max<qint64>(0, gun(simdi).daysTo(gun(k.vade))));
}

} // namespace kelime_tekrar
} // namespace kelam
