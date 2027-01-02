#include "cekirdek/plan/PlanAlici.h"

#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/plan/Muhur.h"

#include <QCollator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QLoggingCategory>
#include <QMutex>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <utility>

Q_LOGGING_CATEGORY(lcPlan, "kelam.plan")

namespace kelam {

namespace {

namespace PD = plan_durum;

struct Atanan {
    QString planId;
    qint64 surum = 0;
};

struct ImzaliListe {
    qint64 verilis = 0;   // issuedAt
    QList<Atanan> planlar;
};

// org.json getLong: sayı ya da sayısal dize, kesirsiz değilse de kesilir (Android JSONObject.getLong).
std::optional<qint64> tamSayi(const QJsonObject& o, const QString& ad)
{
    if (!json::sayi(o.value(ad)))
        return std::nullopt;
    return json::optLong(o, ad, 0);
}

QJsonObject nesne(const QString& metin)
{
    return QJsonDocument::fromJson(metin.toUtf8()).object();
}

QString yaz(const QJsonObject& o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

// ForestServerClient.openPlanList: {issuedAt, plans:[{planId, revision}]}; biçim bozuksa nullopt.
std::optional<ImzaliListe> listeAyristir(const QString& icerik)
{
    QJsonParseError hata{};
    const QJsonDocument belge = QJsonDocument::fromJson(icerik.toUtf8(), &hata);
    if (hata.error != QJsonParseError::NoError || !belge.isObject())
        return std::nullopt;
    const QJsonObject kok = belge.object();
    const auto verilis = tamSayi(kok, QStringLiteral("issuedAt"));
    const QJsonValue planlar = kok.value(QStringLiteral("plans"));
    if (!verilis || !planlar.isArray())
        return std::nullopt;
    ImzaliListe liste{*verilis, {}};
    for (const QJsonValue& v : planlar.toArray()) {
        const QJsonObject p = v.toObject();
        const QJsonValue kimlik = p.value(QStringLiteral("planId"));
        const auto surum = tamSayi(p, QStringLiteral("revision"));
        if (!v.isObject() || !kimlik.isString() || !surum)
            return std::nullopt;
        liste.planlar.append(Atanan{kimlik.toString(), *surum});
    }
    return liste;
}

QCollator turkceSiralayici()
{
    QCollator c(QLocale(QLocale::Turkish, QLocale::Turkey));
    c.setCaseSensitivity(Qt::CaseInsensitive);
    c.setNumericMode(true);
    return c;
}

} // namespace

// ---- HttpPlanSunucusu ----

HttpPlanSunucusu::HttpPlanSunucusu(QUrl sunucu, QString token, int zamanAsimiMs, AgIptali iptal)
    : istemci_(std::move(sunucu), zamanAsimiMs, std::move(iptal)), token_(std::move(token))
{
}

HttpPlanSunucusu::~HttpPlanSunucusu() = default;

QJsonObject HttpPlanSunucusu::gelenKutusu()
{
    return istemci_.cagir("GET", QStringLiteral("v1/inbox"), token_);
}

QJsonObject HttpPlanSunucusu::plan(const QString& planId)
{
    // Takip'in plan kimlikleri [A-Za-z0-9_-]{8,64} (sunucu PLAN_ID_PATTERN); yine de yol parçası olarak kaçışlanır.
    return istemci_.cagir("GET", QStringLiteral("v1/plans/") + QString::fromLatin1(QUrl::toPercentEncoding(planId)),
                          token_);
}

QJsonObject HttpPlanSunucusu::rapor(const QJsonObject& reportData, const std::optional<QJsonObject>& liveData,
                                   const std::optional<QString>& notesBox)
{
    QJsonObject govde{{QStringLiteral("reportData"), reportData}};
    if (liveData)
        govde.insert(QStringLiteral("liveData"), *liveData);
    if (notesBox)
        govde.insert(QStringLiteral("notesBox"), *notesBox);
    return istemci_.cagir("POST", QStringLiteral("v1/report"), token_,
                          QJsonDocument(govde).toJson(QJsonDocument::Compact));
}

QJsonObject HttpPlanSunucusu::durum(const QJsonObject& liveData)
{
    return istemci_.cagir("POST", QStringLiteral("v1/status"), token_,
                          QJsonDocument(QJsonObject{{QStringLiteral("liveData"), liveData}}).toJson(QJsonDocument::Compact));
}

QJsonObject HttpPlanSunucusu::sunumIzni(bool acik, const QString& ad)
{
    QJsonObject govde{{QStringLiteral("acik"), acik}};
    if (acik) {
        govde.insert(QStringLiteral("surum"), SunumMetinleri::SURUM);
        govde.insert(QStringLiteral("ad"), ad);
    }
    return istemci_.cagir("POST", QStringLiteral("v1/sunum-izni"), token_, QJsonDocument(govde).toJson(QJsonDocument::Compact));
}

// ---- PlanAlici ----

PlanAlici::PlanAlici(Depo& depo, QByteArray yoneticiNoktasi, BolumUzunlugu bolumUzunlugu)
    : depo_(depo), yonetici_(std::move(yoneticiNoktasi)), bolumUzunlugu_(std::move(bolumUzunlugu))
{
}

PlanSonucu PlanAlici::yenile(PlanSunucusu& sunucu, const QString& kullanici, const QByteArray& ozelDer,
                             qint64 simdi)
{
    // 1. İmzalı liste (ağ; Depo işlemi dışında).
    gelen_ = {};
    QJsonObject gelen;
    try {
        gelen = sunucu.gelenKutusu();
        gelen_ = gelen;
    } catch (const SunucuHatasi& h) {
        if (h.durum == 401)
            return PlanSonucu::KimlikReddedildi;
        qCInfo(lcPlan).noquote() << "Plan listesi alınamadı: sunucu" << h.durum << h.kod;
        return PlanSonucu::Tekrar;
    } catch (const AgHatasi& h) {
        qCInfo(lcPlan) << "Plan listesi alınamadı:" << h.what();
        return PlanSonucu::Tekrar;
    }
    const QJsonValue kutu = gelen.value(QStringLiteral("planManifest"));
    if (!kutu.isString() || kutu.toString().isEmpty())
        return PlanSonucu::ListeYok;
    const auto icerik = muhur::yoneticidenAc(ozelDer, yonetici_, kutu.toString(), QStringLiteral("planlist:") + kullanici);
    const auto liste = icerik ? listeAyristir(*icerik) : std::nullopt;
    if (!liste) {
        qCWarning(lcPlan) << "Plan listesi açılamadı ya da yöneticinin imzası değil; planlar değişmedi.";
        return PlanSonucu::ListeYok;
    }

    // 2. Saklı durum (okuma).
    QJsonObject bilinen;
    QHash<QString, QString> sakli;   // kitap → saklı değer (JSON metni)
    try {
        if (const auto z = depo_.durum(PD::LISTE_ZAMANI)) {
            bool tamam = false;
            const qint64 son = z->toLongLong(&tamam);
            if (tamam && liste->verilis < son)
                return PlanSonucu::Eski;
        }
        bilinen = nesne(depo_.durum(PD::BILINEN).value_or(QString()));
        for (const auto& [anahtar, deger] : depo_.durumlar(PD::KITAP_ONEKI))
            sakli.insert(anahtar.mid(PD::KITAP_ONEKI.size()), deger);
    } catch (const DepoHatasi& h) {
        qCWarning(lcPlan) << "Saklı planlar okunamadı:" << h.what();
        return PlanSonucu::Tekrar;
    }

    // 3. Yeni ya da değişen planlar (ağ). Alınamayan planın kitabı bilinmez: o zaman hiçbir şey silinmez.
    QHash<QString, QString> yazilacak;   // kitap → yeni saklı değer
    bool tam = true;
    for (const Atanan& a : liste->planlar) {
        const QJsonObject kayit = bilinen.value(a.planId).toObject();
        const QString kitap = json::optString(kayit, QStringLiteral("bookId"));
        if (json::optLong(kayit, QStringLiteral("revision"), -1) == a.surum && !kitap.isEmpty() && sakli.contains(kitap))
            continue;
        QJsonObject yanit;
        try {
            yanit = sunucu.plan(a.planId);
        } catch (const SunucuHatasi& h) {
            if (h.durum == 401)
                return PlanSonucu::KimlikReddedildi;
            qCWarning(lcPlan).noquote() << "Atanan plan alınamadı:" << a.planId << "sunucu" << h.durum << h.kod;
            tam = false;
            continue;
        } catch (const AgHatasi& h) {
            qCWarning(lcPlan).noquote() << "Atanan plan alınamadı:" << a.planId << h.what();
            tam = false;
            continue;
        }
        if (tamSayi(yanit, QStringLiteral("revision")) != a.surum) {
            qCWarning(lcPlan).noquote() << "Atanan plan alınamadı:" << a.planId << "— Plan sürümü listedekiyle aynı değil.";
            tam = false;
            continue;
        }
        const QString baglam = QStringLiteral("plan:%1:%2:%3").arg(kullanici, a.planId).arg(a.surum);
        const auto metin = muhur::yoneticidenAc(ozelDer, yonetici_, json::optString(yanit, QStringLiteral("box")), baglam);
        if (!metin) {
            qCWarning(lcPlan).noquote() << "Atanan plan alınamadı:" << a.planId
                                        << "— Plan açılamadı ya da imzası geçersiz.";
            tam = false;
            continue;
        }
        const auto plan = planAyristir(*metin);
        QString neden = QStringLiteral("plan dosyası ayrıştırılamadı");
        if (!plan
            || !planDogrula(*plan, [this, &plan](int bolum) { return bolumUzunlugu_ ? bolumUzunlugu_(plan->kitap, bolum)
                                                                                  : std::nullopt; },
                            &neden)) {
            qCWarning(lcPlan).noquote() << "Atanan plan saklanmadı:" << a.planId << "—" << neden;
            tam = false;
            continue;
        }
        bilinen.insert(a.planId, QJsonObject{{QStringLiteral("revision"), a.surum},
                                             {QStringLiteral("bookId"), plan->kitap}});
        yazilacak.insert(plan->kitap, yaz(QJsonObject{{QStringLiteral("planId"), a.planId},
                                                      {QStringLiteral("revision"), a.surum},
                                                      {QStringLiteral("json"), *metin}}));
    }
    QSet<QString> listedekiler;
    for (const Atanan& a : liste->planlar)
        listedekiler.insert(a.planId);
    for (const QString& planId : bilinen.keys())
        if (!listedekiler.contains(planId))
            bilinen.remove(planId);
    QStringList silinecek;
    if (tam) {
        QSet<QString> atananKitaplar;
        for (const Atanan& a : liste->planlar)
            atananKitaplar.insert(json::optString(bilinen.value(a.planId).toObject(), QStringLiteral("bookId")));
        for (auto it = sakli.cbegin(); it != sakli.cend(); ++it)
            if (!atananKitaplar.contains(it.key()) && !yazilacak.contains(it.key()))
                silinecek.append(it.key());
    }

    // 4. Bütün yazımlar tek işlemde.
    bool degisti = !silinecek.isEmpty();
    for (auto it = yazilacak.cbegin(); it != yazilacak.cend(); ++it)
        degisti = degisti || sakli.value(it.key()) != it.value();
    const bool yazildi = depo_.islem([&] {
        for (auto it = yazilacak.cbegin(); it != yazilacak.cend(); ++it)
            depo_.durumYaz(PD::KITAP_ONEKI + it.key(), it.value());
        for (const QString& kitap : std::as_const(silinecek))
            depo_.durumSil(PD::KITAP_ONEKI + kitap);
        depo_.durumYaz(PD::BILINEN, yaz(bilinen));
        // Kabul edilen listenin zamanı her durumda (Android planListesiYaz): yarım kalan bir almadan sonra sunucu
        // daha eski listeyi yeniden oynatıp alınmış yeni sürümü geri aldıramaz. Eşit issuedAt yine kabul edilir.
        depo_.durumYaz(PD::LISTE_ZAMANI, QString::number(liste->verilis));
        if (tam)   // değişmeyen listede de: geçmiş plan günü bu ana göre kurur
            depo_.durumYaz(PD::LISTE_ONAYI, QString::number(simdi));
    });
    if (!yazildi) {
        qCWarning(lcPlan) << "Alınan planlar yazılamadı.";
        return PlanSonucu::Tekrar;
    }
    if (!tam)
        return PlanSonucu::Eksik;
    return degisti ? PlanSonucu::Tamam : PlanSonucu::Degismedi;
}

QList<OkumaPlani> PlanAlici::planlar(const Depo& depo)
{
    QList<OkumaPlani> sonuc;
    for (const auto& [anahtar, deger] : depo.durumlar(PD::KITAP_ONEKI)) {
        const QJsonObject o = nesne(deger);
        auto p = planAyristir(json::optString(o, QStringLiteral("json")));
        if (!p) {
            qCWarning(lcPlan) << "Saklı plan okunamadı; atlandı.";
            continue;
        }
        p->planId = json::optString(o, QStringLiteral("planId"));
        p->surum = json::optLong(o, QStringLiteral("revision"), 0);
        sonuc.append(std::move(*p));
    }
    const QCollator c = turkceSiralayici();
    std::stable_sort(sonuc.begin(), sonuc.end(), [&c](const OkumaPlani& a, const OkumaPlani& b) {
        const int k = c.compare(a.baslik, b.baslik);
        return k != 0 ? k < 0 : a.kitap < b.kitap;
    });
    return sonuc;
}

PlanAlici::BolumUzunlugu kulliyatBolumUzunlugu(std::shared_ptr<const Kulliyat> kulliyat)
{
    struct Onbellek {
        QMutex kilit;
        QHash<QPair<QString, int>, std::optional<int>> uzunluklar;
    };
    auto onbellek = std::make_shared<Onbellek>();
    return [kulliyat = std::move(kulliyat), onbellek](const QString& kitap, int bolum) -> std::optional<int> {
        if (!kulliyat || bolum < 0)
            return std::nullopt;
        const QPair<QString, int> anahtar{kitap, bolum};
        {
            QMutexLocker k(&onbellek->kilit);
            if (const auto it = onbellek->uzunluklar.constFind(anahtar); it != onbellek->uzunluklar.cend())
                return *it;
        }
        std::optional<int> uzunluk;
        try {
            if (const auto bilgi = kulliyat->kitap(kitap); bilgi && bolum < kulliyat->bolumler(*bilgi).size())
                uzunluk = int(kulliyat->bolum(*bilgi, bolum).metin.size());
        } catch (const std::exception& h) {
            qCWarning(lcPlan) << "Plan doğrulaması için bölüm okunamadı:" << h.what();
            return std::nullopt;   // okunamayan bölüm önbelleğe girmez: dosya düzelince yeniden denenir
        }
        QMutexLocker k(&onbellek->kilit);
        onbellek->uzunluklar.insert(anahtar, uzunluk);
        return uzunluk;
    };
}

PlanVerisi planVerisiKur(const Depo& depo)
{
    PlanVerisi v;
    v.planlar = PlanAlici::planlar(depo);
    for (const Kayit& k : depo.kayitlar(QStringLiteral("plan_gunu_ozeti"))) {
        const QDate tarih = QDate::fromString(k.key, QStringLiteral("yyyy-MM-dd"));
        if (k.silindi || !k.doc || !tarih.isValid())
            continue;
        double buyume = json::optDouble(*k.doc, QStringLiteral("growth"), 0);
        if (!std::isfinite(buyume))
            buyume = 0;
        v.gunOzetleri.insert(tarih, GunOzeti{buyume, json::optBoolean(*k.doc, QStringLiteral("complete"), false)});
    }
    // okuma_kaydi anahtarı bookId:yyyy-MM-dd:cihaz; kitap kimliği ':' içerir (herkul:risale:sozler): sağdan okunur.
    for (const Kayit& k : depo.kayitlar(QStringLiteral("okuma_kaydi"))) {
        if (k.silindi || !k.doc)
            continue;
        const QStringList p = k.key.split(u':');
        const QDate tarih = p.size() >= 3 ? QDate::fromString(p.at(p.size() - 2), QStringLiteral("yyyy-MM-dd")) : QDate();
        const qint64 sure = json::optLong(*k.doc, QStringLiteral("duration"), 0);
        if (!tarih.isValid() || sure <= 0)
            continue;
        v.okumaSureleri[tarih] += sure;
    }
    v.ormanGunleri = ormanGunleriOku(depo);
    return v;
}

} // namespace kelam
