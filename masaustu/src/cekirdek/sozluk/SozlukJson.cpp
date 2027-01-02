#include "cekirdek/sozluk/SozlukJson.h"

#include "cekirdek/konum/JsonAlani.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>

#include <cmath>

namespace kelam {

namespace sozluk_json {

std::optional<QString> degerMetni(const QJsonValue& d)
{
    switch (d.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return std::nullopt;
    case QJsonValue::String:
        return d.toString();
    case QJsonValue::Bool:
        return d.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QJsonValue::Double: {
        const double s = d.toDouble();
        if (std::isfinite(s) && s == std::trunc(s) && std::abs(s) < 1e15)
            return QString::number(qint64(s));
        return QString::number(s);
    }
    case QJsonValue::Array:
        return QString::fromUtf8(QJsonDocument(d.toArray()).toJson(QJsonDocument::Compact));
    case QJsonValue::Object:
        return QString::fromUtf8(QJsonDocument(d.toObject()).toJson(QJsonDocument::Compact));
    }
    return std::nullopt;
}


} // namespace sozluk_json

namespace {

QJsonObject kok(const QByteArray& json)
{
    QJsonParseError hata;
    const QJsonDocument belge = QJsonDocument::fromJson(json, &hata);
    if (hata.error != QJsonParseError::NoError)
        throw SozlukJsonHatasi("Sözlük yanıtı JSON değil: " + hata.errorString().toStdString());
    if (!belge.isObject())
        throw SozlukJsonHatasi("Sözlük yanıtı bir JSON nesnesi değil");
    return belge.object();
}

// org.json JSONObject.isNull(ad) ? null : optString(ad): eksik/null → nullopt; sayı ve mantıksal değer metne,
// iç içe değer JSON metnine çevrilir.
std::optional<QString> metinYaDaBos(const QJsonObject& o, QStringView ad)
{
    return sozluk_json::degerMetni(o.value(ad));
}

QString metin(const QJsonObject& o, QStringView ad)
{
    return metinYaDaBos(o, ad).value_or(QString());
}

// org.json optBoolean(ad, false): true/false ya da "true"/"false" (büyük-küçük harf duyarsız).
bool mantiksal(const QJsonObject& o, QStringView ad)
{
    const QJsonValue d = o.value(ad);
    if (d.isBool())
        return d.toBool();
    return d.isString() && d.toString().compare(u"true", Qt::CaseInsensitive) == 0;
}

// org.json optInt(ad): sayı (kesirli kısım atılır) ya da sayı metni; yoksa 0.
// int aralığının dışı kırpılır, NaN 0 olur (json::optInt; int(double) taşmada tanımsız davranıştır).
int tamsayi(const QJsonObject& o, QStringView ad)
{
    return json::optInt(o, ad.toString(), 0);
}

// org.json optJSONArray(ad) ?: boş; yalnız nesne öğeler (mapNotNull optJSONObject).
QList<QJsonObject> nesneler(const QJsonObject& o, QStringView ad)
{
    QList<QJsonObject> sonuc;
    for (const QJsonValue& d : o.value(ad).toArray())
        if (d.isObject())
            sonuc << d.toObject();
    return sonuc;
}

std::optional<QJsonObject> nesne(const QJsonObject& o, QStringView ad)
{
    const QJsonValue d = o.value(ad);
    if (!d.isObject())
        return std::nullopt;
    return d.toObject();
}

QList<KubbealtiAnlam> anlamlar(const QJsonObject& o)
{
    QList<KubbealtiAnlam> sonuc;
    for (const QJsonObject& a : nesneler(o, u"anlamlar"))
        sonuc << KubbealtiAnlam{tamsayi(a, u"sira"), metin(a, u"metin")};
    return sonuc;
}

TdvOzet tdvOzet(const QJsonObject& o)
{
    TdvOzet t;
    t.id = metin(o, u"id");
    t.baslik = metin(o, u"baslik");
    t.tanim = metin(o, u"tanim");
    t.ozet = metin(o, u"ozet");
    t.url = metin(o, u"url");
    t.emin = mantiksal(o, u"emin");
    t.ayirt = metin(o, u"ayirt").simplified();
    t.yonlendiren = metin(o, u"yonlendiren").simplified();
    if (const auto y = nesne(o, u"yonlendirdigi"))
        if (TdvBaslik hedef{metin(*y, u"id").trimmed(), metin(*y, u"baslik").trimmed()}; !hedef.id.isEmpty() && !hedef.baslik.isEmpty())
            t.yonlendirdigi = std::move(hedef);
    t.tur = metinYaDaBos(o, u"tur") == QStringLiteral("dogrudan") ? TdvTur::Dogrudan : TdvTur::Ilgili;
    return t;
}

KubbealtiOzet kubbealtiOzet(const QJsonObject& o)
{
    KubbealtiOzet k;
    k.id = metin(o, u"id");
    k.baslik = metin(o, u"baslik");
    k.arapca = metinYaDaBos(o, u"arapca");
    k.gramer = metinYaDaBos(o, u"gramer");
    k.giris = metinYaDaBos(o, u"giris");
    k.anlamlar = anlamlar(o);
    k.emin = mantiksal(o, u"emin");
    k.ayirt = metin(o, u"ayirt").simplified();
    k.yonlendiren = metin(o, u"yonlendiren").simplified();
    if (const auto b = nesne(o, u"bicim"))
        if (KubbealtiBicim bicim{metin(*b, u"baslik").trimmed(), metin(*b, u"metin").trimmed()};
            !bicim.baslik.isEmpty() && !bicim.metin.isEmpty())
            k.bicim = std::move(bicim);
    if (const int i = json::optInt(o, QStringLiteral("anlam_sira"), 0); i > 0)
        k.anlamSira = i;
    if (const QJsonValue v = o.value(u"anlam_yeri"); v.isDouble() && v.toInt(-1) >= 0)
        k.anlamYeri = v.toInt();
    return k;
}

// Bozuk öğe atlanır: üstteki mana ve öbür kelimeler durur.
QList<KelimeMaddesi> kelimeMaddeleri(const QJsonObject& j)
{
    QList<KelimeMaddesi> sonuc;
    for (const QJsonObject& o : nesneler(j, u"kelime_maddeleri")) {
        KelimeMaddesi m{metin(o, u"soz").trimmed(), std::nullopt, std::nullopt};
        if (const auto t = nesne(o, u"tdv"))
            if (TdvOzet ozet = tdvOzet(*t); !ozet.id.isEmpty())
                m.tdv = std::move(ozet);
        if (const auto k = nesne(o, u"kubbealti"))
            if (KubbealtiOzet ozet = kubbealtiOzet(*k); !ozet.id.isEmpty())
                m.kubbealti = std::move(ozet);
        if (!m.soz.isEmpty() && (m.tdv || m.kubbealti))
            sonuc << std::move(m);
    }
    return sonuc;
}

// "uyum": "baska" olan madde ayrı durur.
template <typename Ozet>
void uyumaGore(Ozet ozet, const QJsonObject& o, std::optional<Ozet>& gosterilecek, std::optional<Ozet>& baska)
{
    const QString uyum = metin(o, u"uyum");
    ozet.uyum = uyum == QLatin1String("uygun")   ? AnlamUyumu::Uygun
                : uyum == QLatin1String("baska") ? AnlamUyumu::Baska
                                                 : AnlamUyumu::Bilinmiyor;
    (ozet.uyum == AnlamUyumu::Baska ? baska : gosterilecek) = std::move(ozet);
}

} // namespace

namespace sozluk_json {

BakSonucu bak(const QByteArray& json)
{
    const QJsonObject j = kok(json);
    BakSonucu r;
    r.kelime = metin(j, u"kelime");
    r.ifade = metinYaDaBos(j, u"ifade");
    r.yontem = metin(j, u"yontem");
    if (const auto t = nesne(j, u"tdv"))
        r.tdv = tdvOzet(*t);
    if (const auto k = nesne(j, u"kubbealti"))
        r.kubbealti = kubbealtiOzet(*k);
    r.kelimeMaddeleri = kelimeMaddeleri(j);
    return r;
}

IfadeSonucu ifade(const QByteArray& json)
{
    const QJsonObject j = kok(json);
    IfadeSonucu r;
    r.madde.kelime = metin(j, u"ifade");
    if (const auto t = nesne(j, u"tdv"))
        uyumaGore(tdvOzet(*t), *t, r.madde.tdv, r.madde.baskaTdv);
    if (const auto k = nesne(j, u"kubbealti"))
        uyumaGore(kubbealtiOzet(*k), *k, r.madde.kubbealti, r.madde.baskaKubbealti);
    r.madde.kelimeMaddeleri = kelimeMaddeleri(j);
    if (const auto d = nesne(j, u"digerleri"))
        for (const QString& site : {QStringLiteral("tdv"), QStringLiteral("kubbealti")})
            for (const QJsonObject& o : nesneler(*d, site))
                if (const DigerMadde m{site, metin(o, u"id"), metin(o, u"baslik"), metin(o, u"ayirt").simplified()};
                    !m.id.isEmpty() && !m.baslik.isEmpty())
                    r.madde.digerleri << m;
    const QString durum = metin(j, u"durum");
    if (r.madde.tdv || r.madde.kubbealti || r.madde.baskaTdv || r.madde.baskaKubbealti)
        r.durum = IfadeSonucu::Durum::Madde;
    else if (durum == QLatin1String("yok"))
        r.durum = IfadeSonucu::Durum::Yok;
    return r;
}

TdvMadde tdvMadde(const QByteArray& json)
{
    const QJsonObject j = kok(json);
    TdvMadde m;
    m.slug = metin(j, u"slug");
    m.baslik = metin(j, u"baslik");
    m.arapca = metinYaDaBos(j, u"arapca");
    m.tanim = metin(j, u"tanim");
    m.url = metin(j, u"url");
    for (const QJsonObject& b : nesneler(j, u"bolumler")) {
        TdvBolum bolum;
        bolum.sira = b.value(u"sira").toInt(-1);
        bolum.baslik = metinYaDaBos(b, u"baslik");
        // optJSONArray("muellifler")?.optString(i): null öğe boş metin, mantıksal/sayı/iç içe değer metni olur.
        for (const QJsonValue& d : b.value(u"muellifler").toArray())
            bolum.muellifler << sozluk_json::degerMetni(d).value_or(QString());
        bolum.govdeHtml = metin(b, u"govde_html");
        bolum.bibliyografyaHtml = metinYaDaBos(b, u"bibliyografya_html");
        bolum.kunye = metinYaDaBos(b, u"kunye");
        m.bolumler << bolum;
    }
    return m;
}

KubbealtiMadde kubbealtiMadde(const QByteArray& json)
{
    const QJsonObject j = kok(json);
    KubbealtiMadde m;
    m.id = metin(j, u"id");
    m.baslik = metin(j, u"baslik");
    m.arapca = metinYaDaBos(j, u"arapca");
    m.telaffuz = metinYaDaBos(j, u"telaffuz");
    m.koken = metinYaDaBos(j, u"koken");
    m.gramer = metinYaDaBos(j, u"gramer");
    m.giris = metinYaDaBos(j, u"giris");
    m.anlamlar = anlamlar(j);
    return m;
}

QList<KokMaddesi> kokler(const QByteArray& json)
{
    QList<KokMaddesi> sonuc;
    for (const QJsonObject& o : nesneler(kok(json), u"kokler")) {
        KokMaddesi k;
        k.id = metin(o, u"id").trimmed();
        k.baslik = metin(o, u"baslik").trimmed();
        k.arapca = metinYaDaBos(o, u"arapca");
        k.gramer = metinYaDaBos(o, u"gramer");
        k.giris = metinYaDaBos(o, u"giris");
        k.anlamlar = anlamlar(o);
        k.acik = mantiksal(o, u"acik");
        if (!k.id.isEmpty() && !k.baslik.isEmpty())
            sonuc << std::move(k);
    }
    return sonuc;
}

SoruCevabi soruCevabi(const QByteArray& json)
{
    constexpr qsizetype EN_COK_YER = 3;
    const QJsonObject j = kok(json);
    const QString durum = metin(j, u"durum");
    SoruCevabi c;
    if (durum == u"madde")
        c.sonuc = SoruSonucu::Madde;
    else if (durum == u"baska")
        c.sonuc = SoruSonucu::Baska;
    else if (durum == u"yok")
        c.sonuc = SoruSonucu::Yok;
    else if (durum != u"aranamadi")
        throw SozlukJsonHatasi("bilinmeyen durum");
    for (const QJsonObject& y : nesneler(j, u"yerler")) {
        SoruYeri yer{metin(y, u"slug"), metin(y, u"baslik").trimmed(), y.value(u"sira").toInt(-1),
                     metinYaDaBos(y, u"bolum_basligi").value_or(QString()).trimmed(), metinYaDaBos(y, u"ara_baslik").value_or(QString()).trimmed(),
                     y.value(u"paragraf").toInt(-1), metin(y, u"alinti")};
        if (!yer.slug.trimmed().isEmpty() && !yer.baslik.isEmpty() && yer.sira >= 0 && yer.paragraf >= 0 && c.yerler.size() < EN_COK_YER)
            c.yerler << std::move(yer);
    }
    const bool bulundu = c.sonuc == SoruSonucu::Madde || c.sonuc == SoruSonucu::Baska;
    if (bulundu && c.yerler.isEmpty())
        throw SozlukJsonHatasi("yersiz cevap");
    if (c.sonuc == SoruSonucu::Yok)
        c.yerler.clear();
    c.emin = bulundu && j.value(u"emin").toBool();
    c.kelimeyle = metin(j, u"yontem") == u"kelime";
    c.sinirDoldu = metin(j, u"neden") == u"sinir";
    return c;
}

bool tdvSorVar(const QByteArray& saglik)
{
    return QJsonDocument::fromJson(saglik).object().value(u"tdv_sor") == QJsonValue(true);
}

bool tdvSorGenelVar(const QByteArray& saglik)
{
    return QJsonDocument::fromJson(saglik).object().value(u"tdv_sor_genel") == QJsonValue(true);
}

QList<Oneri> oneriler(const QByteArray& json)
{
    const QJsonDocument d = QJsonDocument::fromJson(json);
    if (!d.isArray())
        throw SozlukJsonHatasi("JSON dizisi bekleniyordu");
    QList<Oneri> sonuc;
    for (const QJsonValue& v : d.array()) {
        const QJsonObject o = v.toObject();
        Oneri n{metin(o, u"kaynak"), metin(o, u"id").trimmed(), metin(o, u"baslik").trimmed()};
        if ((n.kaynak == u"tdv" || n.kaynak == u"kubbealti") && !n.id.isEmpty() && !n.baslik.isEmpty())
            sonuc << std::move(n);
    }
    return sonuc;
}

bool diziMi(const QByteArray& json)
{
    return QJsonDocument::fromJson(json).isArray();
}

bool nesneMi(const QByteArray& json)
{
    QJsonParseError hata;
    const QJsonDocument belge = QJsonDocument::fromJson(json, &hata);
    return hata.error == QJsonParseError::NoError && belge.isObject();
}

} // namespace sozluk_json
} // namespace kelam
