#include "cekirdek/plan/PlanDosyasi.h"

#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/konum/Konum.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <utility>

namespace kelam {

namespace {

// Java LocalDate.parse (ISO_LOCAL_DATE) gibi: tam olarak yyyy-MM-dd ve geçerli takvim günü.
std::optional<QDate> isoTarih(const QString& metin)
{
    static const QRegularExpression desen(QStringLiteral("^[0-9]{4}-[0-9]{2}-[0-9]{2}\\z"));
    if (!desen.match(metin).hasMatch())
        return std::nullopt;
    const QDate t = QDate::fromString(metin, QStringLiteral("yyyy-MM-dd"));
    if (!t.isValid())
        return std::nullopt;
    return t;
}

// org.json optString(...).takeIf { it.isNotBlank() }
std::optional<QString> doluMetin(const QJsonObject& o, const QString& ad)
{
    const QString m = json::optString(o, ad);
    if (m.trimmed().isEmpty())
        return std::nullopt;
    return m;
}

} // namespace

int PlanGunu::hedefOfset() const
{
    return json::optInt(konum, QStringLiteral("textPosition"), 0);
}

int PlanGunu::bolumUzunlugu() const
{
    return json::optInt(konum, QStringLiteral("textLength"), 0);
}

QDate OkumaPlani::bitis() const
{
    return gunler.isEmpty() ? baslangic : gunler.last().tarih;
}

std::optional<OkumaPlani> planAyristir(const QString& metin)
{
    QJsonParseError hata{};
    const QJsonDocument belge = QJsonDocument::fromJson(metin.toUtf8(), &hata);
    if (hata.error != QJsonParseError::NoError || !belge.isObject())
        return std::nullopt;
    const QJsonObject kok = belge.object();

    OkumaPlani p;
    const auto kitap = doluMetin(kok, QStringLiteral("kitap_id"));
    if (!kitap)
        return std::nullopt;
    p.kitap = *kitap;
    p.baslik = doluMetin(kok, QStringLiteral("kitap")).value_or(p.kitap);
    p.gunlukKelime = json::optInt(kok, QStringLiteral("gunluk_kelime_hedefi"), 0);
    const auto baslangic = doluMetin(kok, QStringLiteral("baslangic_tarihi"));
    const auto baslangicTarihi = baslangic ? isoTarih(*baslangic) : std::nullopt;
    if (!baslangicTarihi)
        return std::nullopt;
    p.baslangic = *baslangicTarihi;

    const QJsonValue gunlerDegeri = kok.value(QStringLiteral("gunler"));
    if (!gunlerDegeri.isArray())
        return std::nullopt;
    const QJsonArray gunler = gunlerDegeri.toArray();
    if (gunler.isEmpty())
        return std::nullopt;
    for (qsizetype i = 0; i < gunler.size(); ++i) {
        if (!gunler.at(i).isObject())
            return std::nullopt;
        const QJsonObject g = gunler.at(i).toObject();
        const QJsonValue hedefDegeri = g.value(QStringLiteral("hedef"));
        if (!hedefDegeri.isObject())
            return std::nullopt;
        const QJsonObject hedef = hedefDegeri.toObject();
        const QJsonValue konumDegeri = hedef.value(QStringLiteral("locator"));
        if (!konumDegeri.isObject())
            return std::nullopt;
        PlanGunu gun;
        gun.gun = json::optInt(g, QStringLiteral("gun"), int(i) + 1);
        const auto tarih = doluMetin(g, QStringLiteral("tarih"));
        const auto tarihDegeri = tarih ? isoTarih(*tarih) : std::nullopt;
        if (!tarihDegeri)
            return std::nullopt;
        gun.tarih = *tarihDegeri;
        gun.bolum = json::optInt(hedef, QStringLiteral("chapterIndex"), -1);
        if (gun.bolum < 0)
            return std::nullopt;
        const auto href = doluMetin(hedef, QStringLiteral("href"));
        if (!href)
            return std::nullopt;
        gun.href = *href;
        gun.konum = konumDegeri.toObject();
        gun.kumulatifKelime = json::optInt(g, QStringLiteral("kelime_hedefi_kumulatif"), 0);
        p.gunler.append(std::move(gun));
    }
    std::stable_sort(p.gunler.begin(), p.gunler.end(),
                     [](const PlanGunu& a, const PlanGunu& b) { return a.gun < b.gun; });
    return p;
}

bool planDogrula(const OkumaPlani& p, const std::function<std::optional<int>(int)>& bolumUzunlugu, QString* neden)
{
    auto red = [neden](QString ileti) {
        if (neden)
            *neden = std::move(ileti);
        return false;
    };
    std::pair<int, int> onceki{-1, -1};
    for (const PlanGunu& gun : p.gunler) {   // gun sırasıyla (planAyristir)
        const QString baglam = QStringLiteral("Gün %1").arg(gun.gun);
        const std::optional<int> uzunluk = bolumUzunlugu ? bolumUzunlugu(gun.bolum) : std::nullopt;
        if (!uzunluk)
            return red(QStringLiteral("%1: kitapta %2. bölüm yok").arg(baglam).arg(gun.bolum + 1));
        if (konum::hreftenBolum(gun.href) != gun.bolum)
            return red(QStringLiteral("%1: href bölüm %2 ile uyuşmuyor").arg(baglam).arg(gun.bolum));
        if (gun.konum.contains(QStringLiteral("textLength")) && gun.bolumUzunlugu() != *uzunluk)
            return red(QStringLiteral("%1: plan bu kitabın metnine göre hazırlanmamış").arg(baglam));
        const std::pair<int, int> hedef{gun.bolum, gun.hedefOfset()};
        if (hedef.second < 0 || hedef.second > *uzunluk)
            return red(QStringLiteral("%1: hedef bölümün dışında").arg(baglam));
        if (hedef <= onceki)
            return red(QStringLiteral("%1: hedef bir önceki günden ileride değil").arg(baglam));
        onceki = hedef;
    }
    return true;
}

} // namespace kelam
