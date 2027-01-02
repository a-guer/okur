#include "cekirdek/orman/OrmanRaporu.h"

#include "cekirdek/depo/Hlc.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/orman/OrmanGunleri.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace kelam {

namespace {

// Android Float alanları (growth) JSON'a toDouble() ile girer.
double floatDuyarligi(double d) { return double(float(d)); }

QJsonArray diziAyristir(const QString& metin)
{
    QJsonParseError hata{};
    const QJsonDocument d = QJsonDocument::fromJson(metin.toUtf8(), &hata);
    return hata.error == QJsonParseError::NoError && d.isArray() ? d.array() : QJsonArray();
}

} // namespace

RaporGirdisi raporGirdisiKur(const Depo& depo, const QList<PlanGunHali>& bugun, const QDate& okumaGunu,
                             const QList<std::pair<QString, QString>>& kitaplar, bool canliPaylasim, qint64 simdi,
                             const QString& surum)
{
    RaporGirdisi g;
    g.surum = surum;
    g.okumaGunu = okumaGunu;
    g.canliPaylasim = canliPaylasim;
    g.bugun = bugun;
    g.kitaplar = kitaplar;
    // getForestDaysOnce / getSnapshotsOnce: ORDER BY date ASC (Depo anahtar sırası = tarih sırası).
    for (const Kayit& k : depo.kayitlar(orman_ns::ORMAN_GUNU))
        if (!k.silindi)
            g.orman << OrmanGunuSatiri{k.key, ormanGunuTamam(k.doc)};
    for (const Kayit& k : depo.kayitlar(orman_ns::PLAN_GUNU_OZETI)) {
        if (k.silindi || !k.doc)
            continue;
        // OkumaAdAlanlari planGunuOzeti.uygula: optDouble("growth", 0).toFloat(), optBoolean, optString("booksJson",
        // "[]"); updatedAt = Hlc.ms(hlc).
        double buyume = json::optDouble(*k.doc, QStringLiteral("growth"), 0);
        if (!std::isfinite(buyume))
            buyume = 0;
        g.ozetler << GunOzetiSatiri{k.key,
                                    floatDuyarligi(buyume),
                                    json::optBoolean(*k.doc, QStringLiteral("complete"), false),
                                    json::optBoolean(*k.doc, QStringLiteral("hasAssignment"), false),
                                    diziAyristir(json::optString(*k.doc, QStringLiteral("booksJson"), QStringLiteral("[]"))),
                                    Hlc::ms(k.hlc)};
    }
    // getDurationsByBookAndDate: SUM(duration) GROUP BY bookId, date. Anahtar bookId:yyyy-MM-dd:cihaz; kitap kimliği
    // ':' içerir: sağdan okunur.
    QMap<std::pair<QString, QString>, qint64> sureler;
    for (const Kayit& k : depo.kayitlar(QStringLiteral("okuma_kaydi"))) {
        if (k.silindi || !k.doc)
            continue;
        const int son = int(k.key.lastIndexOf(u':'));
        const int tarihBasi = son > 0 ? int(k.key.lastIndexOf(u':', son - 1)) : -1;
        if (tarihBasi <= 0)
            continue;
        const QString kitap = k.key.left(tarihBasi), tarih = k.key.mid(tarihBasi + 1, son - tarihBasi - 1);
        sureler[{kitap, tarih}] += json::optLong(*k.doc, QStringLiteral("duration"), 0);
    }
    for (auto it = sureler.cbegin(); it != sureler.cend(); ++it)
        g.sureler << OkumaSuresiSatiri{it.key().first, it.key().second, it.value()};
    // getIntervalsSince(now − 35 gün): endTime ≥ since ORDER BY startTime. Anahtar cihaz:startTime (ilk ':').
    for (const Kayit& k : depo.kayitlar(QStringLiteral("okuma_araligi"))) {
        if (k.silindi || !k.doc)
            continue;
        const qsizetype ayrac = k.key.indexOf(u':');
        bool tamam = false;
        const qint64 bas = ayrac > 0 ? k.key.mid(ayrac + 1).toLongLong(&tamam) : 0;
        if (!tamam)
            continue;
        const qint64 son = json::optLong(*k.doc, QStringLiteral("endTime"), bas);
        if (son < simdi - ARALIK_GECMISI_MS)
            continue;
        g.araliklar << OkumaAraligiSatiri{bas, son, json::optString(*k.doc, QStringLiteral("bookId"))};
    }
    std::stable_sort(g.araliklar.begin(), g.araliklar.end(),
                     [](const OkumaAraligiSatiri& a, const OkumaAraligiSatiri& b) { return a.bas < b.bas; });
    return g;
}

QJsonArray bugunKitaplari(const QList<PlanGunHali>& planlar)
{
    return diziAyristir(kitaplarJson(planlar));
}

QJsonObject raporVerisi(const RaporGirdisi& g)
{
    QJsonObject r{{QStringLiteral("liveSharing"), g.canliPaylasim}};
    if (g.canliPaylasim) {
        QJsonArray araliklar;
        for (const OkumaAraligiSatiri& a : g.araliklar)
            araliklar.append(QJsonObject{{QStringLiteral("start"), a.bas},
                                         {QStringLiteral("end"), a.son},
                                         {QStringLiteral("bookId"), a.kitap}});
        r.insert(QStringLiteral("intervals"), araliklar);
    }
    // DayStanding: hasAssignment = herhangi bir planın ataması; growth = todayGrowth (Float); complete =
    // isTodayComplete (kayıtlı orman günüyle VEYA'lanmaz).
    QList<PlanGunDurumu> gunler;
    bool atama = false;
    for (const PlanGunHali& p : g.bugun) {
        gunler << p.gun;
        atama = atama || p.gun.atamaVar;
    }
    r.insert(QStringLiteral("appVersion"), g.surum);
    r.insert(QStringLiteral("readingDate"), g.okumaGunu.toString(Qt::ISODate));
    r.insert(QStringLiteral("today"), QJsonObject{{QStringLiteral("growth"), floatDuyarligi(bugunBuyume(gunler))},
                                                  {QStringLiteral("complete"), bugunTamam(gunler)},
                                                  {QStringLiteral("hasAssignment"), atama},
                                                  {QStringLiteral("books"), bugunKitaplari(g.bugun)}});
    QJsonArray orman;
    for (const OrmanGunuSatiri& o : g.orman)
        orman.append(QJsonObject{{QStringLiteral("date"), o.tarih}, {QStringLiteral("completed"), o.tamam}});
    r.insert(QStringLiteral("forest"), orman);
    QJsonArray ozetler;
    for (const GunOzetiSatiri& o : g.ozetler)
        ozetler.append(QJsonObject{{QStringLiteral("date"), o.tarih},
                                   {QStringLiteral("growth"), o.buyume},
                                   {QStringLiteral("complete"), o.tamam},
                                   {QStringLiteral("hasAssignment"), o.atama},
                                   {QStringLiteral("books"), o.kitaplar},
                                   {QStringLiteral("updatedAt"), o.guncelleme}});
    r.insert(QStringLiteral("snapshots"), ozetler);
    QJsonArray sureler;
    QSet<QString> okunanlar;
    for (const OkumaSuresiSatiri& s : g.sureler) {
        sureler.append(QJsonObject{{QStringLiteral("bookId"), s.kitap},
                                   {QStringLiteral("date"), s.tarih},
                                   {QStringLiteral("durationMs"), s.sure}});
        okunanlar.insert(s.kitap);
    }
    r.insert(QStringLiteral("readingTime"), sureler);
    // Yalnız okuma süresi olan kitapların adları, bütün kütüphane değil.
    QJsonArray adlar;
    for (const auto& [kimlik, baslik] : g.kitaplar)
        if (okunanlar.contains(kimlik))
            adlar.append(QJsonObject{{QStringLiteral("bookId"), kimlik}, {QStringLiteral("title"), baslik}});
    r.insert(QStringLiteral("books"), adlar);
    r.insert(QStringLiteral("notesSharing"), g.notPaylasimi);
    r.insert(QStringLiteral("noteCount"), g.notSayisi);
    if (g.surePaylasimi)
        r.insert(QStringLiteral("durationSharing"), *g.surePaylasimi);
    r.insert(QStringLiteral("reason"), g.neden);
    r.insert(QStringLiteral("sentAt"), g.gonderim);
    return r;
}

QString raporOzeti(const QJsonObject& rapor, const QString& kutuMetni)
{
    QJsonObject o = rapor;
    for (const char* ad : {"notesSharing", "noteCount", "reason", "sentAt"})
        o.remove(QLatin1String(ad));
    const QByteArray metin = QJsonDocument(o).toJson(QJsonDocument::Compact) + '|' + kutuMetni.toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(metin, QCryptographicHash::Sha256).toHex());
}

QJsonObject canliVeri(const QString& neden, bool canliPaylasim, const std::optional<CanliOkuma>& okuma)
{
    QJsonValue okunan = QJsonValue::Null;
    if (canliPaylasim && okuma)
        okunan = QJsonObject{{QStringLiteral("bookId"), okuma->kitap},
                             {QStringLiteral("title"), okuma->baslik},
                             {QStringLiteral("startedAt"), okuma->acilis},
                             {QStringLiteral("activeMs"), okuma->etkinMs}};
    return QJsonObject{{QStringLiteral("reason"), neden},
                       {QStringLiteral("liveSharing"), canliPaylasim},
                       {QStringLiteral("reading"), okunan}};
}

bool herZamanTam(const QString& neden)
{
    return neden == rapor_neden::BAGLANDI || neden == rapor_neden::PLANLAR_DEGISTI;
}

RaporTuru raporTuru(const QString& ozet, const std::optional<QString>& sonOzet, std::optional<qint64> sonTam,
                    qint64 simdi, const QString& neden, bool canliVar)
{
    const bool saatiGeldi = simdi - sonTam.value_or(0) >= TAM_RAPOR_ARALIGI_MS;
    const bool degismedi = !saatiGeldi && !herZamanTam(neden) && sonOzet == ozet;
    if (!degismedi)
        return RaporTuru::Tam;
    return canliVar ? RaporTuru::Durum : RaporTuru::Yok;
}

} // namespace kelam
