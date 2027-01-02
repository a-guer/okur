#include "cekirdek/kitaplarim/GrupKitaplari.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTextBoundaryFinder>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

// Tam eşleşme: "$" sondaki satır sonunu da kabul ederdi.
bool uyar(const QString& s, const QRegularExpression& desen)
{
    return desen.match(s).hasMatch();
}

QRegularExpression tam(const QString& kalip)
{
    return QRegularExpression(QRegularExpression::anchoredPattern(kalip));
}

bool kimlikGecerli(const QString& s)
{
    static const QRegularExpression desen = tam(u"u-[0-9a-f]{32}"_s);
    return uyar(s, desen);
}

bool shaGecerli(const QString& s)
{
    static const QRegularExpression desen = tam(u"[0-9a-f]{64}"_s);
    return uyar(s, desen);
}

} // namespace

bool grupSurumuGecerli(const QString& surum)
{
    static const QRegularExpression desen = tam(u"[0-9a-f]{16}"_s);
    return uyar(surum, desen);
}

namespace {

// paylasimAdi'nin kesilmemiş hâli (kod noktaları): NFC, boşluklar tek, denetim/biçim karakterleri atılmış, baştaki boşluk
// yok (sondaki kırpılmadan önce olabilir).
QList<uint> adKodlari(const QString& ham)
{
    QList<uint> kalan;
    for (const uint c : ham.normalized(QString::NormalizationForm_C).toUcs4()) {
        if (QChar::isSpace(c)) {
            if (!kalan.isEmpty() && kalan.last() != u' ')
                kalan.append(u' ');
            continue;
        }
        switch (QChar::category(c)) {
        case QChar::Other_Control:
        case QChar::Other_Format:
        case QChar::Other_Surrogate:
        case QChar::Other_PrivateUse:
        case QChar::Other_NotAssigned:
            continue;
        default:
            kalan.append(c);
        }
    }
    return kalan;
}

} // namespace

QString paylasimAdi(const QString& ham)
{
    QList<uint> kalan = adKodlari(ham);
    if (kalan.size() > PAYLASIM_ADI_AZAMI)
        kalan.resize(PAYLASIM_ADI_AZAMI);
    return QString::fromUcs4(reinterpret_cast<const char32_t*>(kalan.constData()), kalan.size()).trimmed();
}

int paylasimAdiUzunlugu(const QString& ham)
{
    QList<uint> kalan = adKodlari(ham);
    while (!kalan.isEmpty() && kalan.last() == u' ')   // sondaki boşluk paylasimAdi'nde kırpılır
        kalan.removeLast();
    return int(kalan.size());
}

SigdirilmisAd alanSigdir(const QString& onceki, const QString& yeni, int azami, int (*uzunluk)(const QString&))
{
    const QString metin = yeni.normalized(QString::NormalizationForm_C);
    // Düzenlenen bölüm: öncekiyle ortak baş ve son dışında kalan.
    const QString eski = onceki.normalized(QString::NormalizationForm_C);
    qsizetype bas = 0;
    while (bas < eski.size() && bas < metin.size() && eski.at(bas) == metin.at(bas))
        ++bas;
    qsizetype son = 0;
    while (son < eski.size() - bas && son < metin.size() - bas
           && eski.at(eski.size() - 1 - son) == metin.at(metin.size() - 1 - son))
        ++son;
    // Sığıyor: yalnız NFC değiştirdiyse imleç düzenlenen bölümün sonuna (T6 N2: sona atlamaz).
    if (uzunluk(metin) <= azami)
        return {metin, metin == yeni ? -1 : int(metin.size() - son)};
    const QString arka = metin.right(son);
    // Kesim adayları: düzenlenen bölümdeki grafem sınırları (baştan sona); en uzun sığanı alınır.
    qsizetype kesim = bas;
    QTextBoundaryFinder sinir(QTextBoundaryFinder::Grapheme, metin);
    sinir.setPosition(bas);
    for (qsizetype k = sinir.isAtBoundary() ? bas : sinir.toNextBoundary(); k >= 0 && k <= metin.size() - son;
         k = sinir.toNextBoundary()) {
        if (uzunluk(metin.left(k) + arka) > azami)
            break;
        kesim = k;
    }
    QString sonuc = metin.left(kesim) + arka;
    // Önceki de sığmıyorduysa (ör. dışarıdan atanmış uzun metin) baştan grafem grafem kesilir.
    if (uzunluk(sonuc) > azami) {
        QTextBoundaryFinder s2(QTextBoundaryFinder::Grapheme, metin);
        qsizetype k = 0;
        for (qsizetype n = s2.toNextBoundary(); n >= 0 && uzunluk(metin.left(n)) <= azami;
             n = s2.toNextBoundary())
            k = n;
        return {metin.left(k), int(k)};
    }
    return {sonuc, int(kesim)};
}

SigdirilmisAd paylasimAdiSigdir(const QString& onceki, const QString& yeni)
{
    return alanSigdir(onceki, yeni, PAYLASIM_ADI_AZAMI, paylasimAdiUzunlugu);
}

std::optional<GrupKitabi> GrupKitabi::coz(const QJsonObject& o)
{
    GrupKitabi k;
    k.kimlik = o.value(u"kimlik").toString();
    k.baslik = o.value(u"baslik").toString();
    if (!kimlikGecerli(k.kimlik) || k.baslik.isEmpty())
        return std::nullopt;
    k.yazar = o.value(u"yazar").toString();
    k.bicim = o.value(u"bicim").toString();
    k.kapak = o.value(u"kapak").toString();
    if (!shaGecerli(k.kapak))
        k.kapak.clear();
    k.paylasan = o.value(u"paylasan").toString();
    k.boyut = o.value(u"boyut").toInteger(0);
    k.paylasma = o.value(u"paylasma").toInteger(0);
    k.bende = o.value(u"bende").toBool(false);
    k.benim = o.value(u"benim").toBool(false);
    return k;
}

QJsonObject GrupKitabi::json() const
{
    return {{u"kimlik"_s, kimlik},
            {u"baslik"_s, baslik},
            {u"yazar"_s, yazar},
            {u"bicim"_s, bicim},
            {u"boyut"_s, boyut},
            {u"kapak"_s, kapak.isEmpty() ? QJsonValue() : QJsonValue(kapak)},
            {u"paylasan"_s, paylasan},
            {u"paylasma"_s, paylasma},
            {u"bende"_s, bende},
            {u"benim"_s, benim}};
}

GrupOnbellegi::GrupOnbellegi(QString veriKoku)
    : dosya_(veriKoku + u"/grup-kitaplari.json"_s), kapaklar_(veriKoku + u"/grup-kapaklari"_s)
{
}

QList<GrupKitabi> grupKitaplariCoz(const QJsonArray& dizi)
{
    QList<GrupKitabi> l;
    QSet<QString> gorulen;
    for (const QJsonValue& v : dizi)
        if (const auto k = GrupKitabi::coz(v.toObject()); k && !gorulen.contains(k->kimlik)) {
            gorulen.insert(k->kimlik);
            l.append(*k);
        }
    return l;
}

GrupListesi GrupOnbellegi::oku(const QString& hesap) const
{
    QFile f(dosya_);
    if (!f.open(QIODevice::ReadOnly) || f.size() > LISTE_AZAMI)
        return {};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.value(u"hesap").toString() != hesap || !o.value(u"kitaplar").isArray())
        return {};
    GrupListesi l;
    l.surum = o.value(u"surum").toString();
    if (!grupSurumuGecerli(l.surum))
        l.surum.clear();
    l.kitaplar = grupKitaplariCoz(o.value(u"kitaplar").toArray());
    return l;
}

bool GrupOnbellegi::yaz(const GrupListesi& liste, const QString& hesap) const
{
    QJsonArray kitaplar;
    for (const GrupKitabi& k : liste.kitaplar)
        kitaplar.append(k.json());
    const QByteArray ham =
        QJsonDocument(QJsonObject{{u"surum"_s, liste.surum}, {u"hesap"_s, hesap}, {u"kitaplar"_s, kitaplar}})
            .toJson(QJsonDocument::Compact);
    QDir().mkpath(QFileInfo(dosya_).absolutePath());
    QSaveFile f(dosya_);
    return f.open(QIODevice::WriteOnly) && f.write(ham) == ham.size() && f.commit();
}

QString GrupOnbellegi::kapakYolu(const QString& sha) const
{
    return shaGecerli(sha) ? kapaklar_ + u'/' + sha : QString();
}

bool GrupOnbellegi::kapakVar(const QString& sha) const
{
    const QString yol = kapakYolu(sha);
    return !yol.isEmpty() && QFileInfo(yol).isFile();
}

bool GrupOnbellegi::kapakYaz(const QString& sha, const QByteArray& bayt) const
{
    const QString yol = kapakYolu(sha);
    if (yol.isEmpty() || bayt.isEmpty() || bayt.size() > KAPAK_AZAMI
        || QString::fromLatin1(QCryptographicHash::hash(bayt, QCryptographicHash::Sha256).toHex()) != sha)
        return false;
    QDir().mkpath(kapaklar_);
    QSaveFile f(yol);
    return f.open(QIODevice::WriteOnly) && f.write(bayt) == bayt.size() && f.commit();
}

void GrupOnbellegi::kapaklariBuda(const GrupListesi& liste) const
{
    QSet<QString> kalan;
    for (const GrupKitabi& k : liste.kitaplar)
        if (!k.kapak.isEmpty())
            kalan.insert(k.kapak);
    const QDir klasor(kapaklar_);
    for (const QString& ad : klasor.entryList(QDir::Files | QDir::Hidden | QDir::System))
        if (!kalan.contains(ad))
            QFile::remove(klasor.filePath(ad));
}

void GrupOnbellegi::sil() const
{
    QFile::remove(dosya_);
    // Sembolik bağın gösterdiği klasör boşaltılmaz: yalnız bağ kalkar.
    if (QFileInfo(kapaklar_).isSymLink())
        QFile::remove(kapaklar_);
    else
        QDir(kapaklar_).removeRecursively();
}

} // namespace kelam
