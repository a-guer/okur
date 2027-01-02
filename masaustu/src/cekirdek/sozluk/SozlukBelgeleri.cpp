#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <QJsonValue>

#include <algorithm>

namespace kelam {

namespace {

// org.json metinYaDaNull(ad).orEmpty(): eksik/null → "", sayı ve mantıksal değer metne çevrilir.
QString metinAlani(const QJsonObject& o, const QString& ad)
{
    return sozluk_json::degerMetni(o.value(ad)).value_or(QString());
}

// org.json isNull(ad) ? null : ... (eksik ya da JSON null).
bool bos(const QJsonObject& o, const QString& ad)
{
    const QJsonValue d = o.value(ad);
    return d.isUndefined() || d.isNull();
}

QJsonValue yaDaNull(const std::optional<QString>& deger)
{
    return deger ? QJsonValue(*deger) : QJsonValue(QJsonValue::Null);
}

bool bosluk(const QString& s)
{
    return s.trimmed().isEmpty();
}

} // namespace

bool sozlukAdAlani(const QString& ns)
{
    return ns == sozluk_ns::SOZCUK || ns == sozluk_ns::BAKIS || ns == sozluk_ns::NOT || ns == sozluk_ns::ACILIS
           || ns == sozluk_ns::GIZLI || ns == sozluk_ns::RENK || ns == sozluk_ns::TEKRAR || ns == sozluk_ns::SOLMA;
}

int sozlukOnceligi(const QString& ns)
{
    if (ns == sozluk_ns::SOZCUK)
        return 1;
    if (ns == sozluk_ns::BAKIS || ns == sozluk_ns::NOT)
        return 2;
    return 0;
}

QString sozcukAnahtari(const QString& tdvId, const QString& kubbealtiId)
{
    return tdvId + u'|' + kubbealtiId;
}

std::optional<std::pair<QString, QString>> sozcukCifti(const QString& key)
{
    const qsizetype i = key.indexOf(u'|');
    if (i < 0)
        return std::nullopt;
    std::pair<QString, QString> cift{key.left(i), key.mid(i + 1)};
    if (cift.first.isEmpty() && cift.second.isEmpty())
        return std::nullopt;
    return cift;
}

std::optional<AcilisAnahtari> acilisAnahtari(const QString& key)
{
    const qsizetype i = key.indexOf(u':');
    const qsizetype j = key.lastIndexOf(u':');
    if (i <= 0 || j <= i + 1 || j == key.size() - 1)
        return std::nullopt;
    return AcilisAnahtari{key.left(i), key.mid(i + 1, j - i - 1), key.mid(j + 1)};
}

QString acilisAnahtariKur(const QString& site, const QString& maddeId, const QString& cihaz)
{
    return site + u':' + maddeId + u':' + cihaz;
}

// ---- sozcuk ----

QJsonObject Sozcuk::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("gorunen"), gorunen);
    o.insert(QStringLiteral("katliAnahtar"), katliAnahtar);
    o.insert(QStringLiteral("tdvBaslik"), tdvBaslik);
    o.insert(QStringLiteral("tdvTanim"), tdvTanim);
    o.insert(QStringLiteral("tdvTur"), tdvTur);
    o.insert(QStringLiteral("favori"), favori);
    o.insert(QStringLiteral("favoriTarih"), favoriTarih ? QJsonValue(*favoriTarih) : QJsonValue(QJsonValue::Null));
    o.insert(QStringLiteral("ilkBakis"), ilkBakis);
    o.insert(QStringLiteral("sonBakis"), sonBakis);
    return o;
}

Sozcuk Sozcuk::belgeden(const QString& tdvId, const QString& kubbealtiId, const QJsonObject& doc, qint64 damgaMs)
{
    Sozcuk s;
    s.sonBakis = json::optLong(doc, QStringLiteral("sonBakis"), damgaMs);
    s.gorunen = metinAlani(doc, QStringLiteral("gorunen"));
    s.katliAnahtar = metinAlani(doc, QStringLiteral("katliAnahtar"));
    s.tdvId = tdvId;
    s.kubbealtiId = kubbealtiId;
    s.tdvBaslik = metinAlani(doc, QStringLiteral("tdvBaslik"));
    s.tdvTanim = metinAlani(doc, QStringLiteral("tdvTanim"));
    s.tdvTur = metinAlani(doc, QStringLiteral("tdvTur"));
    s.favori = json::optBoolean(doc, QStringLiteral("favori"), false);
    if (!bos(doc, QStringLiteral("favoriTarih")))
        s.favoriTarih = json::optLong(doc, QStringLiteral("favoriTarih"), 0);
    s.ilkBakis = json::optLong(doc, QStringLiteral("ilkBakis"), s.sonBakis);
    return s;
}

QString Sozcuk::anahtar() const
{
    return sozcukAnahtari(tdvId, kubbealtiId);
}

// ---- sozcuk_bakis ----

QJsonObject Bakis::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("sozcuk"), sozcuk);
    o.insert(QStringLiteral("kitapId"), kitapId);
    o.insert(QStringLiteral("bolum"), bolum);
    o.insert(QStringLiteral("konum"), konum);
    o.insert(QStringLiteral("locatorJson"), yaDaNull(locatorJson));
    o.insert(QStringLiteral("cevreMetin"), cevreMetin);
    o.insert(QStringLiteral("tarih"), tarih);
    o.insert(QStringLiteral("katliYazilis"), katliYazilis);
    return o;
}

std::optional<Bakis> Bakis::belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs)
{
    Bakis b;
    b.sozcuk = metinAlani(doc, QStringLiteral("sozcuk"));
    if (!sozcukCifti(b.sozcuk))
        return std::nullopt;
    b.anahtar = anahtar;
    b.kitapId = metinAlani(doc, QStringLiteral("kitapId"));
    b.bolum = json::optInt(doc, QStringLiteral("bolum"), 0);
    b.konum = json::optInt(doc, QStringLiteral("konum"), 0);
    b.locatorJson = sozluk_json::degerMetni(doc.value(QStringLiteral("locatorJson")));
    b.cevreMetin = metinAlani(doc, QStringLiteral("cevreMetin"));
    b.tarih = json::optLong(doc, QStringLiteral("tarih"), damgaMs);
    b.katliYazilis = metinAlani(doc, QStringLiteral("katliYazilis"));
    return b;
}

// ---- sozcuk_notu ----

QJsonObject SozcukNotu::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("sozcuk"), sozcuk);
    o.insert(QStringLiteral("metin"), metin);
    o.insert(QStringLiteral("olusturma"), olusturma);
    o.insert(QStringLiteral("guncelleme"), guncelleme);
    return o;
}

std::optional<SozcukNotu> SozcukNotu::belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs)
{
    SozcukNotu n;
    n.sozcuk = metinAlani(doc, QStringLiteral("sozcuk"));
    if (!sozcukCifti(n.sozcuk))
        return std::nullopt;
    n.anahtar = anahtar;
    n.metin = metinAlani(doc, QStringLiteral("metin"));
    n.olusturma = json::optLong(doc, QStringLiteral("olusturma"), damgaMs);
    n.guncelleme = json::optLong(doc, QStringLiteral("guncelleme"), damgaMs);
    return n;
}

// ---- madde_acilis, tdv_gizli ----

QJsonObject Acilis::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("sayi"), sayi);
    o.insert(QStringLiteral("son"), son);
    return o;
}

Acilis Acilis::belgeden(const QJsonObject& doc, qint64 damgaMs)
{
    return Acilis{json::optInt(doc, QStringLiteral("sayi"), 0), json::optLong(doc, QStringLiteral("son"), damgaMs)};
}

QJsonObject RenkKaydi::belge(const QJsonObject& taban) const
{
    QJsonObject o = taban;
    o.insert(QStringLiteral("kapali"), kapali);
    o.insert(QStringLiteral("tarih"), tarih);
    o.insert(QStringLiteral("kok"), kok);
    return o;
}

std::optional<RenkKaydi> RenkKaydi::belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs)
{
    const QJsonValue kapali = doc.value(QStringLiteral("kapali"));
    if (!kapali.isBool())
        return std::nullopt;
    const QString kok = doc.value(QStringLiteral("kok")).toString();
    return RenkKaydi{kapali.toBool(), json::optLong(doc, QStringLiteral("tarih"), damgaMs), kok.isEmpty() ? anahtar : kok};
}

QJsonObject gizliBelgesi(qint64 tarih)
{
    return QJsonObject{{QStringLiteral("tarih"), tarih}};
}

// ---- yerel bakış ----

std::optional<Sozcuk> sozcukGuncelle(const std::optional<Sozcuk>& eski, const BakSonucu& sonuc, qint64 simdi)
{
    if (!sonuc.tdv && !sonuc.kubbealti)
        return std::nullopt;
    const QString tdvBaslik = sonuc.tdv ? sonuc.tdv->baslik : QString();
    const QString tdvTanim = sonuc.tdv ? sonuc.tdv->tanim : QString();
    const QString tdvTur = !sonuc.tdv ? QString() : sonuc.tdv->tur == TdvTur::Dogrudan ? TUR_DOGRUDAN : TUR_ILGILI;
    if (eski) {
        Sozcuk s = *eski;
        s.sonBakis = simdi;
        if (!tdvBaslik.isEmpty())
            s.tdvBaslik = tdvBaslik;
        if (!tdvTanim.isEmpty())
            s.tdvTanim = tdvTanim;
        if (tdvTur == TUR_DOGRUDAN || s.tdvTur.isEmpty())
            s.tdvTur = tdvTur;
        return s;
    }
    Sozcuk s;
    if (sonuc.kubbealti && !bosluk(sonuc.kubbealti->baslik))
        s.gorunen = sonuc.kubbealti->baslik;
    else if (sonuc.tdv && !bosluk(sonuc.tdv->baslik))
        s.gorunen = sonuc.tdv->baslik;
    else
        s.gorunen = sonuc.kelime;
    s.katliAnahtar = katliAnahtar(s.gorunen);
    s.tdvId = sonuc.tdv ? sonuc.tdv->id : QString();
    s.kubbealtiId = sonuc.kubbealti ? sonuc.kubbealti->id : QString();
    s.tdvBaslik = tdvBaslik;
    s.tdvTanim = tdvTanim;
    s.tdvTur = tdvTur;
    s.ilkBakis = s.sonBakis = simdi;
    return s;
}

} // namespace kelam
