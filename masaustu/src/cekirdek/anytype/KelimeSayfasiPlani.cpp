#include "cekirdek/anytype/KelimeSayfasiPlani.h"

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/KisaTarih.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

const QString BASLIK = u"heading_3"_s;
const QString PARAGRAF = u"paragraph"_s;
const QString NUMARALI = u"numbered_list_item"_s;

// Boşluk QChar::isSpace'tir (Kotlin Char.isWhitespace ile eş: NBSP, U+2000–200A, U+3000 dahil).
bool bos(const QString& s) { return s.trimmed().isEmpty(); }

QString gri(const QString& kacisli) { return u"<font color=\"grey\">"_s + kacisli + u"</font>"_s; }

PlanBlogu blok(const QString& k, const QString& tur, const QString& metin)
{
    return PlanBlogu{k, QJsonObject{{u"type"_s, tur}, {u"text"_s, metin}}};
}

// Bir bölüm: içi boşsa başlığıyla birlikte düşer.
void bolumEkle(QList<PlanBlogu>& hedef, const QString& ad, const QString& baslik, const QList<PlanBlogu>& ic)
{
    if (ic.isEmpty())
        return;
    hedef << blok(u"bas:"_s + ad, BASLIK, baslik);
    hedef << ic;
}

QList<PlanBlogu> herkulBloklari(const KelimeGirdisi& g, const AnlamKaynagi& anlamlar)
{
    QHash<QString, int> toplam;
    if (anlamlar)
        for (const QString& y : g.yazilislar)
            for (const AnlamSayisi& a : anlamlar(y))
                toplam[a.anlam] += a.sayi;
    QList<AnlamSayisi> l;
    l.reserve(toplam.size());
    for (auto it = toplam.cbegin(); it != toplam.cend(); ++it)
        l << AnlamSayisi{it.key(), it.value()};
    std::sort(l.begin(), l.end(), [](const AnlamSayisi& a, const AnlamSayisi& b) {
        return a.sayi != b.sayi ? a.sayi > b.sayi : a.anlam < b.anlam;
    });
    QList<PlanBlogu> r;
    for (const AnlamSayisi& a : l) {
        QString metin = kacis(a.anlam);
        if (l.size() > 1)
            metin += u' ' + gri(u"· %1 kez"_s.arg(a.sayi));
        r << blok(u"herkul:"_s + a.anlam, PARAGRAF, metin);
    }
    return r;
}

QList<PlanBlogu> tdvBloklari(const KelimeGirdisi& g)
{
    QStringList sira;
    QHash<QString, Sozcuk> temsilci;
    for (const Sozcuk& s : g.sozcukler) {
        if (s.tdvId.isEmpty())
            continue;
        const auto it = temsilci.constFind(s.tdvId);
        if (it == temsilci.cend()) {
            sira << s.tdvId;
            temsilci.insert(s.tdvId, s);
        } else if (s.sonBakis > it->sonBakis || (s.sonBakis == it->sonBakis && s.anahtar() > it->anahtar())) {
            temsilci.insert(s.tdvId, s);
        }
    }
    QList<PlanBlogu> r;
    for (const QString& id : sira) {
        const Sozcuk& s = temsilci[id];
        const QString baslik = bos(s.tdvBaslik) ? s.gorunen : s.tdvBaslik;
        r << blok(u"tdv:%1:baslik"_s.arg(id), PARAGRAF, u"**"_s + kacis(baslik) + u"**"_s);
        if (!bos(s.tdvTanim))
            r << blok(u"tdv:%1:tanim"_s.arg(id), PARAGRAF, kacis(s.tdvTanim));
    }
    return r;
}

QList<PlanBlogu> kubbealtiBloklari(const KelimeGirdisi& g, const QHash<QString, KubbealtiKaydi>& kayitlar,
                                   QSet<QString>& korunacak)
{
    QStringList sira;
    for (const Sozcuk& s : g.sozcukler)
        if (!s.kubbealtiId.isEmpty() && !sira.contains(s.kubbealtiId))
            sira << s.kubbealtiId;
    QList<PlanBlogu> r;
    for (const QString& id : sira) {
        const auto it = kayitlar.constFind(id);
        if (it == kayitlar.cend()) {
            korunacak.insert(u"kub:%1:"_s.arg(id));
            continue;
        }
        const QString baslik = bos(it->baslik) ? g.gorunen : it->baslik;
        QString metin = u"**"_s + kacis(baslik) + u"**"_s;
        if (it->arapca && !bos(*it->arapca))
            metin += u' ' + kacis(*it->arapca);
        r << blok(u"kub:%1:baslik"_s.arg(id), PARAGRAF, metin);
        QHash<int, int> gorulen;   // sıra → kaç kez
        for (const KubbealtiAnlam& a : it->anlamlar) {
            if (bos(a.metin))
                continue;
            const int n = ++gorulen[a.sira];
            QString k = u"kub:%1:%2"_s.arg(id).arg(a.sira);
            if (n > 1)
                k += u"~%1"_s.arg(n);
            r << blok(k, NUMARALI, kacis(a.metin));
        }
    }
    if (r.isEmpty() && !korunacak.isEmpty())
        korunacak.insert(u"bas:kubbealti"_s);
    return r;
}

QList<PlanBlogu> yerBloklari(const KelimeGirdisi& g, const std::function<QString(const Bakis&)>& yerEtiketi)
{
    QList<PlanBlogu> r;
    const qsizetype n = std::min<qsizetype>(g.bakislar.size(), YER_SINIRI);
    for (qsizetype i = 0; i < n; ++i) {
        const Bakis& b = g.bakislar.at(i);
        r << blok(u"yer:"_s + b.anahtar, PARAGRAF, yerEtiketi ? yerEtiketi(b) : QString());
    }
    if (g.bakislar.size() > YER_SINIRI)
        r << blok(u"yer:fazla"_s, PARAGRAF, gri(u"… ve %1 yer daha"_s.arg(g.bakislar.size() - YER_SINIRI)));
    return r;
}

} // namespace

bool operator==(const KubbealtiKaydi& a, const KubbealtiKaydi& b)
{
    return a.baslik == b.baslik && a.arapca == b.arapca && a.anlamlar.size() == b.anlamlar.size()
        && std::equal(a.anlamlar.cbegin(), a.anlamlar.cend(), b.anlamlar.cbegin(),
                      [](const KubbealtiAnlam& x, const KubbealtiAnlam& y) { return x.sira == y.sira && x.metin == y.metin; });
}

QJsonObject kubbealtiJson(const KubbealtiOzet& ozet)
{
    QJsonArray anlamlar;
    for (const KubbealtiAnlam& a : ozet.anlamlar)
        anlamlar.append(QJsonObject{{u"sira"_s, a.sira}, {u"metin"_s, a.metin}});
    QJsonObject o{{u"baslik"_s, ozet.baslik}, {u"anlamlar"_s, anlamlar}};
    if (ozet.arapca)
        o[u"arapca"_s] = *ozet.arapca;
    return o;
}

std::optional<KubbealtiKaydi> kubbealtiJsondan(const QJsonObject& json)
{
    const QJsonValue baslik = json.value(u"baslik"_s);
    const QJsonValue anlamlar = json.value(u"anlamlar"_s);
    if (!baslik.isString() || bos(baslik.toString()) || !anlamlar.isArray())
        return std::nullopt;
    KubbealtiKaydi k;
    k.baslik = baslik.toString();
    if (json.contains(u"arapca"_s)) {
        const QJsonValue arapca = json.value(u"arapca"_s);
        if (!arapca.isString())
            return std::nullopt;
        k.arapca = arapca.toString();
    }
    for (const QJsonValue& v : anlamlar.toArray()) {
        const QJsonObject a = v.toObject();
        const QJsonValue sira = a.value(u"sira"_s);
        const QJsonValue metin = a.value(u"metin"_s);
        if (!v.isObject() || !sira.isDouble() || sira.toDouble() != std::trunc(sira.toDouble()) || !metin.isString())
            return std::nullopt;
        k.anlamlar << KubbealtiAnlam{sira.toInt(), metin.toString()};
    }
    return k;
}

KelimeSayfasiPlani kelimePlani(const KelimeGirdisi& girdi, const HerkulAnlamlari& anlamlar,
                               const QHash<QString, KubbealtiKaydi>& kubbealti,
                               const std::function<QString(const Bakis&)>& yerEtiketi)
{
    return kelimePlani(girdi, [&anlamlar](const QString& katli) { return anlamlar.anlamlar(katli); }, kubbealti,
                       yerEtiketi);
}

KelimeSayfasiPlani kelimePlani(const KelimeGirdisi& girdi, const AnlamKaynagi& anlamlar,
                               const QHash<QString, KubbealtiKaydi>& kubbealti,
                               const std::function<QString(const Bakis&)>& yerEtiketi)
{
    KelimeSayfasiPlani p;
    p.ad = girdi.gorunen;
    for (const KelimeNotu& n : girdi.notlar)
        p.notlar << n.not_.anahtar;

    bolumEkle(p.okurBloklari, u"herkul"_s, u"Herkul anlamı"_s, herkulBloklari(girdi, anlamlar));
    bolumEkle(p.okurBloklari, u"tdv"_s, u"TDV"_s, tdvBloklari(girdi));
    bolumEkle(p.okurBloklari, u"kubbealti"_s, u"Kubbealtı"_s, kubbealtiBloklari(girdi, kubbealti, p.korunacakOnekler));
    if (!p.notlar.isEmpty())
        p.okurBloklari << blok(u"bas:notlar"_s, BASLIK, u"Notlarım"_s);
    else
        p.korunacakOnekler.insert(u"bas:notlar"_s);   // son not silinince başlık kalır: altında kullanıcı blokları olabilir
    bolumEkle(p.okurBloklari, u"yerler"_s, u"Geçtiği yerler"_s, yerBloklari(girdi, yerEtiketi));

    p.ozellikler = QJsonObject{{u"name"_s, girdi.gorunen},
                               {u"okur_kelime_anahtari"_s, girdi.anahtar},
                               {u"okur_tdv_listesi"_s, girdi.tdvListesinde},
                               {u"okur_favori"_s, girdi.favori},
                               {u"okur_ilk_bakis"_s, kisa_tarih::rfc3339(girdi.ilkBakis)},
                               {u"okur_son_bakis"_s, kisa_tarih::rfc3339(girdi.sonBakis)},
                               {u"okur_bakis_sayisi"_s, girdi.bakisSayisi}};
    return p;
}

QString yerEtiketi(const QString& kitapAdi, const QString& bolumBasligi, std::optional<int> basiliSayfa,
                   const QString& cevreMetin, qint64 tarih, const QTimeZone& dilim)
{
    QString s = kacis(kitapAdi);
    if (!bolumBasligi.isEmpty())
        s += u" · "_s + kacis(bolumBasligi);
    if (basiliSayfa && *basiliSayfa > 0)
        s += u", s."_s + QString::number(*basiliSayfa);
    s += u" — “"_s + kacis(cevreMetin.simplified()) + u"” "_s + gri(u"· "_s + kisa_tarih::gun(tarih, dilim));
    return s;
}

} // namespace kelam::anytype
