#include "cekirdek/anytype/DefterKaydi.h"

#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/okuma/OkunanBolumler.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSysInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

YazimKarari yazimKarari(const std::optional<QString>& simdikiDuz, const std::optional<DefterNotu>& bicimli,
                        const QString& taban, const QString& metin, const QString& otekiAd, qint64 otekiZaman)
{
    YazimKarari k{metin, std::nullopt};
    if (!simdikiDuz || CapaCozucu::bos(*simdikiDuz) || NotBloklari::ayniMetin(*simdikiDuz, taban))
        return k;
    if (NotBloklari::ayniMetin(*simdikiDuz, NotBloklari::duzMetin(NotBloklari::bloklar(metin))))
        return k;
    const QString oteki = bicimli && !bicimli->saltOkunur
            && NotBloklari::ayniMetin(NotBloklari::duzMetin(NotBloklari::bloklar(bicimli->metin)), *simdikiDuz)
        ? bicimli->metin
        : NotBloklari::duzdenMetin(*simdikiDuz);
    if (const auto ikisi = NotBloklari::ekleriBirlestir(taban, oteki, metin))
        k.metin = *ikisi;
    else
        k.onceki = OncekiNot{QString(), otekiAd, otekiZaman, oteki};
    return k;
}

}  // namespace kelam::anytype

namespace kelam::anytype::defter_kaydi {

namespace {

QString sikistir(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
QJsonObject nesne(const QString& json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }

DefterNotu notCoz(const QString& json)
{
    const QJsonObject o = nesne(json);
    return {o.value(u"m"_s).toString(), o.value(u"s"_s).toBool(), o.value(u"b"_s).toBool()};
}

OncekiNot oncekiCoz(const QString& kayit, const QString& json)
{
    const QJsonObject o = nesne(json);
    return {kayit, o.value(u"a"_s).toString(), qint64(o.value(u"z"_s).toDouble()), o.value(u"m"_s).toString()};
}

QList<SurumNotu> surumlerCoz(const QString& json)
{
    QList<SurumNotu> l;
    for (const QJsonValue& v : QJsonDocument::fromJson(json.toUtf8()).array())
        l << SurumNotu{v.toObject().value(u"b"_s).toString(), v.toObject().value(u"m"_s).toString()};
    return l;
}

}  // namespace

std::optional<DefterNotu> notOku(const Depo& depo, const QString& not_)
{
    const auto d = depo.durum(NOT_ONEKI + not_);
    return d ? std::optional(notCoz(*d)) : std::nullopt;
}

void notYaz(Depo& depo, const QString& not_, const DefterNotu& d)
{
    QJsonObject o;
    if (d.saltOkunur)
        o[u"s"_s] = true;
    else
        o[u"m"_s] = d.metin;
    if (d.bekliyor)
        o[u"b"_s] = true;
    depo.durumYaz(NOT_ONEKI + not_, sikistir(o));
}

void notSil(Depo& depo, const QString& not_) { depo.durumSil(NOT_ONEKI + not_); }

QList<OncekiNot> oncekiler(const Depo& depo, const QString& not_)
{
    QList<OncekiNot> l;
    for (const auto& [anahtar, deger] : depo.durumlar(ONCEKI_ONEKI + not_ + u'.'))
        l << oncekiCoz(anahtar, deger);
    return l;
}

void oncekiYaz(Depo& depo, const QString& not_, OncekiNot o)
{
    const QString kok = ONCEKI_ONEKI + not_ + u'.';
    // Aynı içerik bir kez saklanır (yeniden denenen yazım).
    for (const OncekiNot& e : oncekiler(depo, not_))
        if (e.metin == o.metin)
            return;
    qint64 z = o.zaman;
    while (depo.durum(kok + QString::number(z)))
        ++z;
    depo.durumYaz(kok + QString::number(z),
        sikistir({{u"a"_s, o.ad}, {u"z"_s, double(o.zaman)}, {u"m"_s, o.metin}}));
}

QList<SurumNotu> surumler(const Depo& depo, const QString& not_)
{
    return surumlerCoz(depo.durum(SURUM_ONEKI + not_).value_or(QString()));
}

bool surumlerYaz(Depo& depo, const QString& not_, const QList<SurumNotu>& l)
{
    if (surumler(depo, not_) == l)
        return false;
    if (l.isEmpty()) {
        depo.durumSil(SURUM_ONEKI + not_);
        return true;
    }
    QJsonArray a;
    for (const SurumNotu& s : l)
        a << QJsonObject{{u"b"_s, s.baslik}, {u"m"_s, s.metin}};
    depo.durumYaz(SURUM_ONEKI + not_, QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)));
    return true;
}

void notunHepsiniSil(Depo& depo, const QString& not_)
{
    notSil(depo, not_);
    for (const OncekiNot& o : oncekiler(depo, not_))
        depo.durumSil(o.kayit);
    depo.durumSil(SURUM_ONEKI + not_);
    depo.durumSil(YAZAN_ONEKI + not_);
}

void yazanYaz(Depo& depo, const QString& not_, const QString& hlc, qint64 zaman)
{
    depo.durumYaz(YAZAN_ONEKI + not_, sikistir({{u"h"_s, hlc}, {u"z"_s, double(zaman)}}));
}

namespace {
std::optional<qint64> yazanCoz(const Depo& depo, const QString& not_, const QString& json)
{
    const QJsonObject o = nesne(json);
    const auto k = depo.kayit(isaret_ns::NOT, not_);
    if (!k || k->silindi || k->hlc != o.value(u"h"_s).toString())
        return std::nullopt;
    return qint64(o.value(u"z"_s).toDouble());
}
}  // namespace

std::optional<qint64> anytypeYazdi(const Depo& depo, const QString& not_)
{
    const auto d = depo.durum(YAZAN_ONEKI + not_);
    return d ? yazanCoz(depo, not_, *d) : std::nullopt;
}

bool sayfadakileriYaz(Depo& depo, const QString& kitap, const QSet<int>& bolumler)
{
    QList<int> sirali(bolumler.begin(), bolumler.end());
    std::sort(sirali.begin(), sirali.end());
    QJsonArray l;
    for (const int b : std::as_const(sirali))
        l << b;
    const QString yeni = QString::fromUtf8(QJsonDocument(l).toJson(QJsonDocument::Compact));
    if (depo.durum(SAYFA_ONEKI + kitap) == yeni)
        return false;
    depo.durumYaz(SAYFA_ONEKI + kitap, yeni);
    return true;
}

QSet<int> sayfadakiler(const Depo& depo, const QString& kitap)
{
    QSet<int> s;
    for (const QJsonValue& v : QJsonDocument::fromJson(depo.durum(SAYFA_ONEKI + kitap).value_or(QString()).toUtf8()).array())
        if (const int b = v.toInt(-1); b != -1)
            s.insert(b);
    return s;
}

QString adiSadele(const QString& ad)
{
    QString s = ad.trimmed();
    for (const QString& son : {u".local"_s, u".lan"_s})
        if (s.size() > son.size() && s.endsWith(son, Qt::CaseInsensitive))
            s.chop(son.size());
    return s;
}

namespace {
// Makinenin adı, uygulama boyunca bir kez sorulur. macOS'ta kullanıcının verdiği bilgisayar adı ("Ornek'in MacBook Pro'su");
// makine adı ("ornek-MacBook-Pro.local") yalnız o okunamazsa.
QString makineAdi()
{
    static const QString ad = [] {
        QString a;
#ifdef Q_OS_MACOS
        QProcess p;
        p.start(u"/usr/sbin/scutil"_s, {u"--get"_s, u"ComputerName"_s});
        if (p.waitForFinished(1000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
            a = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
#endif
        if (a.isEmpty())
            a = QSysInfo::machineHostName();
        return adiSadele(a);
    }();
    return ad;
}
}  // namespace

QString cihazAdi(const Depo& depo)
{
    const QString hesap = adiSadele(depo.durum(HesapDeposu::CIHAZ_ADI).value_or(QString()));
    return hesap.isEmpty() ? makineAdi() : hesap;
}

QHash<QString, QString> cihazlar(const Depo& depo)
{
    QHash<QString, QString> l;
    const QJsonObject o = nesne(depo.durum(CIHAZLAR).value_or(QString()));
    for (auto it = o.begin(); it != o.end(); ++it)
        if (const QString ad = it->toString(); !ad.isEmpty())
            l.insert(it.key(), ad);
    return l;
}

bool cihazlariYaz(Depo& depo, const QMap<QString, QString>& adlar)
{
    QJsonObject o = nesne(depo.durum(CIHAZLAR).value_or(QString()));
    const QJsonObject once = o;
    for (auto it = adlar.cbegin(); it != adlar.cend(); ++it)
        o[it.key()] = it.value();
    if (o == once)
        return false;
    depo.durumYaz(CIHAZLAR, sikistir(o));
    return true;
}

DefterVerisi oku(const Depo& depo, const QString& kitap)
{
    DefterVerisi v;
    v.kitap = kitap;
    v.buCihaz = depo.durum(u"cihaz.kurulum"_s).value_or(QString());
    v.cihazlar = cihazlar(depo);
    if (!v.buCihaz.isEmpty() && !v.cihazlar.contains(v.buCihaz))
        v.cihazlar.insert(v.buCihaz, cihazAdi(depo));   // Anytype oturumu hiç açılmadı
    v.okunan = okunanBolumler(depo, kitap);
    v.okunan.unite(sayfadakiler(depo, kitap));
    for (const auto& [anahtar, deger] : depo.durumlar(NOT_ONEKI))
        v.notlar.insert(anahtar.mid(NOT_ONEKI.size()), notCoz(deger));
    for (const auto& [anahtar, deger] : depo.durumlar(ONCEKI_ONEKI)) {
        const QString ad = anahtar.mid(ONCEKI_ONEKI.size());
        v.oncekiler[ad.left(ad.lastIndexOf(u'.'))] << oncekiCoz(anahtar, deger);
    }
    for (const auto& [anahtar, deger] : depo.durumlar(SURUM_ONEKI))
        v.surumler.insert(anahtar.mid(SURUM_ONEKI.size()), surumlerCoz(deger));
    for (const auto& [anahtar, deger] : depo.durumlar(YAZAN_ONEKI)) {
        const QString n = anahtar.mid(YAZAN_ONEKI.size());
        if (const auto z = yazanCoz(depo, n, deger))
            v.anytypeYazdi.insert(n, *z);
    }
    return v;
}

}  // namespace kelam::anytype::defter_kaydi
