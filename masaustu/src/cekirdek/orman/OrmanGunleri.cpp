#include "cekirdek/orman/OrmanGunleri.h"

#include "cekirdek/konum/JsonAlani.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace kelam {

namespace {

const QString COMPLETED = QStringLiteral("completed");
const QString RECORDED_AT = QStringLiteral("recordedAt");
const QString GROWTH = QStringLiteral("growth");
const QString COMPLETE = QStringLiteral("complete");
const QString HAS_ASSIGNMENT = QStringLiteral("hasAssignment");
const QString BOOKS_JSON = QStringLiteral("booksJson");
const QString ORMAN_BASLANGICI = QStringLiteral("ormanBaslangici");   // sunucunun yanıt alanı

QString isoTarih(const QDate& d) { return d.toString(Qt::ISODate); }

QDate tarih(const QString& anahtar)
{
    return QDate::fromString(anahtar, QStringLiteral("yyyy-MM-dd"));
}

// Saklanan başlangıç günü (yoksa ya da bozuksa geçersiz).
QDate saklananBaslangic(const Depo& depo)
{
    return tarih(depo.durum(plan_durum::ORMAN_BASLANGICI).value_or(QString()));
}

// Android Float alanları (ReadingPlanStatus.todayFraction, ReadingForest.todayGrowth) JSON'a toDouble() ile girer.
double floatDuyarligi(double d) { return double(float(d)); }

// ReadingPlanDayStatus.name
QString durumAdi(PlanDurumTuru t)
{
    switch (t) {
    case PlanDurumTuru::Tamam: return QStringLiteral("COMPLETE");
    case PlanDurumTuru::Suruyor: return QStringLiteral("IN_PROGRESS");
    case PlanDurumTuru::Geride: return QStringLiteral("BEHIND");
    case PlanDurumTuru::Baslamadi: return QStringLiteral("NOT_STARTED");
    }
    return QStringLiteral("NOT_STARTED");
}

// booksJson metin olarak değil içerik olarak karşılaştırılır: telefonun yazdığı aynı dizi anahtar sırası ya da sayı
// yazımıyla farklı olabilir.
QJsonValue kitaplarIcerigi(const QJsonValue& v)
{
    if (!v.isString())
        return v;
    QJsonParseError hata;
    const QJsonDocument d = QJsonDocument::fromJson(v.toString().toUtf8(), &hata);
    if (hata.error != QJsonParseError::NoError || !d.isArray())
        return v;
    return d.array();
}

bool ayniOzet(const QJsonObject& a, const QJsonObject& b)
{
    if (a.keys() != b.keys())
        return false;
    for (auto it = a.constBegin(); it != a.constEnd(); ++it) {
        if (it.key() == BOOKS_JSON) {
            if (kitaplarIcerigi(it.value()) != kitaplarIcerigi(b.value(it.key())))
                return false;
        } else if (it.value() != b.value(it.key())) {
            return false;
        }
    }
    return true;
}

} // namespace

// org.json JSONObject'in ekleme sırası korunarak elle dizilir (QJsonObject anahtarları sıralardı); değerler Qt
// yazıcısıyla (json::yaz).
QString kitaplarJson(QList<PlanGunHali> planlar)
{
    std::stable_sort(planlar.begin(), planlar.end(),
                     [](const PlanGunHali& a, const PlanGunHali& b) { return a.baslik < b.baslik; });
    QString s = QStringLiteral("[");
    for (qsizetype i = 0; i < planlar.size(); ++i) {
        const PlanGunHali& p = planlar.at(i);
        const auto alan = [&s](const char* ad, const QJsonValue& v, bool ilk = false) {
            if (!ilk)
                s += u',';
            s += u'"';
            s += QLatin1String(ad);
            s += QStringLiteral("\":");
            s += json::yaz(v);
        };
        if (i > 0)
            s += u',';
        s += u'{';
        alan("bookId", p.kitap, true);
        alan("title", p.baslik);
        alan("status", durumAdi(p.gun.durum.tur));
        alan("fraction", floatDuyarligi(p.gun.durum.kesir));
        alan("daysBehind", p.gun.durum.gerideGun);
        alan("dayNumber", p.gunNo ? QJsonValue(*p.gunNo) : QJsonValue(QJsonValue::Null));
        alan("dayCount", p.gunSayisi);
        alan("startDate", isoTarih(p.baslangic));
        alan("endDate", isoTarih(p.bitis));
        s += u'}';
    }
    return s + u']';
}

bool ormanGunuTamam(const std::optional<QJsonObject>& doc)
{
    return doc && json::optBoolean(*doc, COMPLETED, false);
}

QHash<QDate, bool> ormanGunleriOku(const Depo& depo)
{
    QHash<QDate, bool> sonuc;
    for (const Kayit& k : depo.kayitlar(orman_ns::ORMAN_GUNU)) {
        const QDate d = tarih(k.key);
        if (k.silindi || !d.isValid())
            continue;
        sonuc.insert(d, ormanGunuTamam(k.doc));
    }
    return sonuc;
}

QList<orman::OrmanAgaci> ormanAgaclari(const QHash<QDate, bool>& kayitli, const QDate& okumaGunu)
{
    QList<orman::OrmanAgaci> sonuc;
    for (auto it = kayitli.constBegin(); it != kayitli.constEnd(); ++it)
        if (it.key() < okumaGunu)
            sonuc.append(orman::OrmanAgaci{it.key(), it.value()});
    std::sort(sonuc.begin(), sonuc.end(),
              [](const orman::OrmanAgaci& a, const orman::OrmanAgaci& b) { return a.tarih < b.tarih; });
    return sonuc;
}

OrmanSiniri ormanSiniriOku(const Depo& depo, qint64 simdi)
{
    OrmanSiniri s;
    s.baslangic = saklananBaslangic(depo);
    if (const std::optional<QString> onay = depo.durum(plan_durum::LISTE_ONAYI)) {
        bool tamam = false;
        const qint64 ms = onay->toLongLong(&tamam);
        if (tamam && ms <= simdi)
            s.onayGunu = okumaGunu(QDateTime::fromMSecsSinceEpoch(ms));
    }
    return s;
}

bool ormanBaslangicindanOnce(const Depo& depo, const QString& anahtar)
{
    const QDate baslangic = saklananBaslangic(depo), gun = tarih(anahtar);
    return baslangic.isValid() && gun.isValid() && gun < baslangic;
}

QDate yeniOrmanBaslangici(const Depo& depo, const QJsonObject& gelen, const QDate& okumaGunu)
{
    const QString metin = gelen.value(ORMAN_BASLANGICI).toString();
    const QDate gun = tarih(metin);
    if (!gun.isValid() || isoTarih(gun) != metin || gun > okumaGunu)
        return {};
    const QDate saklanan = saklananBaslangic(depo);
    return saklanan.isValid() && gun <= saklanan ? QDate() : gun;
}

void ormanBaslangiciUygula(Depo& depo, Hlc& hlc, const QDate& baslangic)
{
    for (const Kayit& k : depo.kayitlar(orman_ns::ORMAN_GUNU)) {
        const QDate d = tarih(k.key);
        if (!k.silindi && d.isValid() && d < baslangic)
            depo.yerelSil(k.ns, k.key, hlc.damga());
    }
    for (const Kayit& k : depo.kayitlar(orman_ns::ORMAN_ADASI))
        if (!k.silindi)
            depo.kademeliSil(k.ns, k.key);
    depo.durumYaz(plan_durum::ORMAN_BASLANGICI, isoTarih(baslangic));
}

GunKaydiSonucu gunuKaydet(const QList<PlanGunHali>& planlar, const QList<QDate>& planTarihleri,
                          const QHash<QDate, bool>& kayitli, const std::optional<Kayit>& mevcutOzet,
                          const QDate& bugun, qint64 simdiMs, const OrmanSiniri& sinir)
{
    GunKaydiSonucu s;
    const auto ormanGunu = [&](const QDate& d, bool tamam) {
        s.yazilacaklar.append(Kayit{orman_ns::ORMAN_GUNU, isoTarih(d),
                                    QJsonObject{{COMPLETED, tamam}, {RECORDED_AT, simdiMs}}, QString(), false, 0});
    };

    QList<PlanGunDurumu> gunler;
    bool atamaVar = false;
    for (const PlanGunHali& p : planlar) {
        gunler << p.gun;
        atamaVar = atamaVar || p.gun.atamaVar;
    }
    const bool tamam = bugunTamam(gunler);
    const bool kayitliTamam = kayitli.value(bugun, false);
    if (tamam && !kayitliTamam && !sinir.oncesi(bugun))
        ormanGunu(bugun, true);

    // ReadingForest.pastPlanDates (tekil, sıralı) − kayıtlılar; yalnız bittikten sonra onaylanmış listedekiler.
    QList<QDate> gecmis;
    for (const QDate& d : planTarihleri)
        if (d.isValid() && d < bugun && sinir.onayGunu.isValid() && d < sinir.onayGunu && !sinir.oncesi(d) && !kayitli.contains(d))
            gecmis << d;
    std::sort(gecmis.begin(), gecmis.end());
    gecmis.erase(std::unique(gecmis.begin(), gecmis.end()), gecmis.end());
    for (const QDate& d : std::as_const(gecmis))
        ormanGunu(d, false);

    if (!atamaVar)
        return s;
    const QJsonObject ozet{{GROWTH, floatDuyarligi(bugunBuyume(gunler))},
                           {COMPLETE, tamam || kayitliTamam},
                           {HAS_ASSIGNMENT, true},
                           {BOOKS_JSON, kitaplarJson(planlar)}};
    if (mevcutOzet && !mevcutOzet->silindi && mevcutOzet->doc && ayniOzet(*mevcutOzet->doc, ozet))
        return s;
    s.yazilacaklar.append(Kayit{orman_ns::PLAN_GUNU_OZETI, isoTarih(bugun), ozet, QString(), false, 0});
    return s;
}

} // namespace kelam
