#include "cekirdek/kitaplarim/KitaplarimKaydi.h"

#include <QRegularExpression>

#include <algorithm>
#include <limits>

namespace kelam {

namespace {

// JSON alanı tam sayıysa (ve negatif değilse) değeri, değilse 0 (Android `tamsayi(...).coerceAtLeast(0)`).
qint64 sayi(const QJsonObject& o, QStringView ad)
{
    return std::max<qint64>(0, o.value(ad).toInteger(0));
}

int kucukSayi(const QJsonObject& o, QStringView ad)
{
    return int(std::min<qint64>(sayi(o, ad), std::numeric_limits<int>::max()));
}

std::optional<PdfDurumu> pdfCoz(const QJsonValue& v)
{
    if (!v.isObject())
        return std::nullopt;
    const QJsonObject o = v.toObject();
    return PdfDurumu{kucukSayi(o, u"sayfa"), kucukSayi(o, u"biten"), kucukSayi(o, u"tahminiSn"),
                     o.value(u"neden").toString(), sayi(o, u"devamZamani")};
}

DenetimOzeti denetimCoz(const QJsonValue& v)
{
    const QJsonObject o = v.toObject();
    return {kucukSayi(o, u"kontrol"), kucukSayi(o, u"denetlenemedi"), o.value(u"taranmis").toBool(false)};
}

} // namespace

std::optional<KitaplarimKaydi> KitaplarimKaydi::coz(const QString& key, const QJsonObject& doc)
{
    // Tam eşleşme: "$" sondaki satır sonunu da kabul ederdi.
    static const QRegularExpression desen(QRegularExpression::anchoredPattern(QStringLiteral("u-[0-9a-f]{32}")));
    if (!desen.match(key).hasMatch())
        return std::nullopt;
    const QJsonValue durum = doc.value(u"durum");
    if (!durum.isString() || durum.toString().isEmpty())
        return std::nullopt;
    KitaplarimKaydi k;
    k.kimlik = key;
    k.durum = durum.toString();
    k.baslik = doc.value(u"title").toString();
    k.yazar = doc.value(u"author").toString();
    k.kaynakBicimi = doc.value(u"kaynakBicimi").toString();
    k.hata = doc.value(u"hata").toString();
    k.paketOzeti = doc.value(u"paketOzeti").toString();
    k.asilAdi = doc.value(u"asilAdi").toString();
    k.boyut = doc.value(u"boyut").toInteger(0);
    k.eklenme = doc.value(u"eklenme").toInteger(0);
    k.paylasildi = doc.value(u"paylasildi").toBool(false);
    k.gruptan = doc.value(u"ekleyen").toString() == u"grup";
    k.pdf = pdfCoz(doc.value(u"pdf"));
    k.denetim = denetimCoz(doc.value(u"denetimOzeti"));
    k.duzenlendi = doc.value(u"duzenlendi").toBool(false);
    return k;
}

QString bicimRozeti(const QString& kaynakBicimi)
{
    if (kaynakBicimi.compare(u"txt", Qt::CaseInsensitive) == 0)
        return QStringLiteral("TXT");
    if (kaynakBicimi.compare(u"md", Qt::CaseInsensitive) == 0
        || kaynakBicimi.compare(u"textpack", Qt::CaseInsensitive) == 0)   // Markdown paketi (MD6)
        return QStringLiteral("MD");
    return kaynakBicimi.compare(u"pdf", Qt::CaseInsensitive) == 0 ? QStringLiteral("PDF") : QStringLiteral("EPUB");
}

bool indirilebilir(const KitaplarimKaydi& k)
{
    if (k.paketOzeti.isEmpty())
        return false;
    if (k.durum == u"hazir")
        return true;
    return (k.durum == u"donusturuluyor" || k.durum == u"duraklatildi")
           && k.kaynakBicimi.compare(u"pdf", Qt::CaseInsensitive) == 0;
}

} // namespace kelam
