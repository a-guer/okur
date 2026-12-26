#include "cekirdek/anytype/KelimeDizini.h"

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <algorithm>
#include <map>
#include <utility>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

constexpr QChar AYRAC = u'\x1f';

bool sozcukOnce(const Sozcuk& a, const Sozcuk& b)
{
    return a.ilkBakis != b.ilkBakis ? a.ilkBakis < b.ilkBakis : a.anahtar() < b.anahtar();
}

QString sayi(qint64 x) { return QString::number(x); }

// Özet satırının metin alanı: ayraçlar alan içinde görünmesin.
QString alan(QString s)
{
    s.replace(u'\\', u"\\\\"_s);
    s.replace(u'\n', u"\\n"_s);
    s.replace(AYRAC, u"\\u001f"_s);
    return s;
}

QSet<QString> tdvMaddeleri(const SozlukOzeti& sozluk)
{
    QSet<QString> r;
    for (const TdvSatiri& t : sozluk.tdvListesi())
        r.insert(t.tdvId);
    return r;
}

// Bir katlı anahtarın sözcüklerinden girdi (sozcukler boş değil).
KelimeGirdisi girdiYap(const QString& anahtar, QList<Sozcuk> sozcukler, const SozlukOzeti& sozluk,
                       const QSet<QString>& maddeler, const std::function<QString(const QString&)>& notHlc)
{
    std::sort(sozcukler.begin(), sozcukler.end(), sozcukOnce);
    KelimeGirdisi g;
    g.anahtar = anahtar;
    g.gorunen = sozcukler.first().gorunen;
    g.ilkBakis = sozcukler.first().ilkBakis;
    g.sonBakis = sozcukler.first().sonBakis;
    g.yazilislar.insert(anahtar);
    for (const Sozcuk& s : sozcukler) {
        const QString sa = s.anahtar();
        g.favori = g.favori || s.favori;
        g.tdvListesinde = g.tdvListesinde || (!s.tdvId.isEmpty() && maddeler.contains(s.tdvId));
        g.ilkBakis = std::min(g.ilkBakis, s.ilkBakis);
        g.sonBakis = std::max(g.sonBakis, s.sonBakis);
        for (const Bakis& b : sozluk.bakislar.value(sa)) {
            g.bakislar << b;
            if (!b.katliYazilis.isEmpty())
                g.yazilislar.insert(b.katliYazilis);
        }
        for (const SozcukNotu& n : sozluk.notlar.value(sa))
            g.notlar << KelimeNotu{n, notHlc ? notHlc(n.anahtar) : QString()};
    }
    g.sozcukler = std::move(sozcukler);
    std::sort(g.bakislar.begin(), g.bakislar.end(), [](const Bakis& a, const Bakis& b) {
        return a.tarih != b.tarih ? a.tarih > b.tarih : a.anahtar > b.anahtar;
    });
    std::sort(g.notlar.begin(), g.notlar.end(), [](const KelimeNotu& a, const KelimeNotu& b) {
        return a.not_.olusturma != b.not_.olusturma ? a.not_.olusturma < b.not_.olusturma
                                                    : a.not_.anahtar < b.not_.anahtar;
    });
    g.bakisSayisi = int(g.bakislar.size());
    return g;
}

} // namespace

KelimeDizini KelimeDizini::kur(const SozlukOzeti& sozluk, const std::function<QString(const QString&)>& notHlc)
{
    const QSet<QString> maddeler = tdvMaddeleri(sozluk);

    // Katlı anahtar → sözcükler (anahtar artan).
    std::map<QString, QList<Sozcuk>> gruplar;
    for (const Sozcuk& s : sozluk.sozcukler)
        if (!s.katliAnahtar.isEmpty())
            gruplar[s.katliAnahtar] << s;

    KelimeDizini d;
    d.girdiler_.reserve(qsizetype(gruplar.size()));
    for (auto& [anahtar, sozcukler] : gruplar) {
        KelimeGirdisi g = girdiYap(anahtar, std::move(sozcukler), sozluk, maddeler, notHlc);
        for (const QString& y : std::as_const(g.yazilislar))
            d.yazilisGirdileri_[y] << anahtar;
        d.sira_ << anahtar;
        d.girdiler_.insert(anahtar, std::move(g));
    }
    // sira_ anahtar artan kuruldu (std::map); kararlı sıralama eşitlikte bunu korur.
    std::stable_sort(d.sira_.begin(), d.sira_.end(), [&d](const QString& a, const QString& b) {
        return d.girdiler_.constFind(a)->ilkBakis < d.girdiler_.constFind(b)->ilkBakis;
    });
    return d;
}

std::optional<KelimeGirdisi> KelimeDizini::tekGirdi(const SozlukOzeti& sozluk, const QString& anahtar,
                                                    const std::function<QString(const QString&)>& notHlc)
{
    if (anahtar.isEmpty())
        return std::nullopt;
    QList<Sozcuk> sozcukler;
    for (const Sozcuk& s : sozluk.sozcukler)
        if (s.katliAnahtar == anahtar)
            sozcukler << s;
    if (sozcukler.isEmpty())
        return std::nullopt;
    return girdiYap(anahtar, std::move(sozcukler), sozluk, tdvMaddeleri(sozluk), notHlc);
}

std::optional<KelimeGirdisi> KelimeDizini::girdi(const QString& anahtar) const
{
    const auto it = girdiler_.constFind(anahtar);
    if (it == girdiler_.cend())
        return std::nullopt;
    return *it;
}

QStringList KelimeDizini::anahtarlar() const { return sira_; }

QString KelimeDizini::sayfaAnahtari(const QString& yazilisKatli) const
{
    // Ruling A2-13: yazılış bir girdinin kendi anahtarıysa o girdi kazanır.
    if (girdiler_.contains(yazilisKatli))
        return yazilisKatli;
    QString secilen;
    qint64 enSon = 0;
    for (const QString& a : yazilisGirdileri_.value(yazilisKatli)) {
        const qint64 son = girdiler_.constFind(a)->sonBakis;
        if (secilen.isEmpty() || son > enSon || (son == enSon && a < secilen)) {
            secilen = a;
            enSon = son;
        }
    }
    return secilen;
}

QStringList KelimeDizini::kitaptakiler(const QString& bookId) const
{
    // Girdi → o kitaptaki ilk bakışın tarihi.
    QList<std::pair<qint64, QString>> l;
    for (auto it = girdiler_.cbegin(); it != girdiler_.cend(); ++it) {
        std::optional<qint64> ilk;
        for (const Bakis& b : it->bakislar)
            if (b.kitapId == bookId && (!ilk || b.tarih < *ilk))
                ilk = b.tarih;
        if (ilk)
            l.append({*ilk, it.key()});
    }
    std::sort(l.begin(), l.end());
    QStringList r;
    r.reserve(l.size());
    for (const auto& [tarih, anahtar] : l)
        r << anahtar;
    return r;
}

QString KelimeDizini::ozet(const QString& anahtar, const QByteArray& herkulParmakIzi) const
{
    const auto it = girdiler_.constFind(anahtar);
    return it == girdiler_.cend() ? QString() : girdiOzeti(*it, herkulParmakIzi);
}

QString KelimeDizini::girdiOzeti(const KelimeGirdisi& g, const QByteArray& herkulParmakIzi)
{
    QStringList satirlar;
    satirlar << QStringList{u"v"_s, sayi(KELIME_PLAN_SURUMU), alan(QString::fromUtf8(herkulParmakIzi))}.join(AYRAC);
    QList<Sozcuk> sozcukler = g.sozcukler;
    std::sort(sozcukler.begin(), sozcukler.end(),
              [](const Sozcuk& a, const Sozcuk& b) { return a.anahtar() < b.anahtar(); });
    for (const Sozcuk& s : sozcukler)
        satirlar << QStringList{u"s"_s, alan(s.anahtar()), alan(s.gorunen), alan(s.katliAnahtar), alan(s.tdvId),
                                alan(s.kubbealtiId), alan(s.tdvBaslik), alan(s.tdvTanim), alan(s.tdvTur),
                                sayi(s.favori ? 1 : 0), s.favoriTarih ? sayi(*s.favoriTarih) : QString(),
                                sayi(s.ilkBakis), sayi(s.sonBakis)}
                        .join(AYRAC);
    QList<Bakis> bakislar = g.bakislar;
    std::sort(bakislar.begin(), bakislar.end(), [](const Bakis& a, const Bakis& b) { return a.anahtar < b.anahtar; });
    for (const Bakis& b : bakislar)
        satirlar << QStringList{u"b"_s, alan(b.anahtar), sayi(b.tarih)}.join(AYRAC);
    QList<KelimeNotu> notlar = g.notlar;
    std::sort(notlar.begin(), notlar.end(),
              [](const KelimeNotu& a, const KelimeNotu& b) { return a.not_.anahtar < b.not_.anahtar; });
    for (const KelimeNotu& n : notlar)
        satirlar << QStringList{u"n"_s, alan(n.not_.anahtar), alan(n.hlc)}.join(AYRAC);
    satirlar << QStringList{u"t"_s, sayi(g.tdvListesinde ? 1 : 0)}.join(AYRAC);
    return ozet16(satirlar.join(u'\n') + u'\n');
}

} // namespace kelam::anytype
