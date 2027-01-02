#include "arayuz/OnizlemeModeli.h"

#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <climits>
#include <optional>

using namespace Qt::StringLiterals;

namespace kelam {

namespace M = KitapMetinleri;

namespace {

constexpr int DUZEY_AZAMI = 6;
constexpr int GIRINTI_AZAMI = 4;             // okuyucunun liste derinliği sınırı (Kulliyat listeDerinlikAzami)
constexpr int NUMARA_AZAMI = 999'999'999;    // okuyucunun liste numarası sınırı (Kulliyat listeNumarasiAzami)
constexpr int AD_METNI_AZAMI = 80;   // erişilebilir adda metnin kod noktası sınırı (§9.3)
constexpr int DAKIKADA_KELIME = 200;

// `listItem` → okuyucunun madde modeli; Kulliyat'ın okumasıyla aynı sınırlar ve stil süzgeci: işaret de böylece
// okuyucunun kuralından (cizim::listeIsareti) birebir gelir (Ruling B27, Android OnizlemeMetni.listeMaddesi).
std::optional<ListeOgesi> listeMaddesi(const QJsonValue& deger)
{
    if (!deger.isObject())
        return std::nullopt;
    const QJsonObject o = deger.toObject();
    const auto tamsayi = [&o](QStringView anahtar) -> std::optional<int> {
        const QJsonValue v = o.value(anahtar);
        if (v.isDouble())
            return int(std::clamp(v.toDouble(), double(INT_MIN), double(INT_MAX)));
        bool tamam = false;
        const int n = v.toString().toInt(&tamam);
        return tamam ? std::optional(n) : std::nullopt;
    };
    ListeOgesi l;
    l.sirali = o.value(u"ordered").toBool();
    l.numara = std::clamp(tamsayi(u"number").value_or(0), -NUMARA_AZAMI, NUMARA_AZAMI);
    l.derinlik = std::clamp(tamsayi(u"depth").value_or(1), 1, GIRINTI_AZAMI);
    const QString stil = o.value(u"style").toString();
    if (stil.size() == 1 && QStringView(u"aAiI").contains(stil[0]))
        l.stil = stil;
    l.devam = o.value(u"devam").toBool();
    return l;
}

struct Icerik {
    QString metin;
    QVariantList araliklar;
};

// Öğeler → düz metin + biçim aralıkları. `lineBreak` satır sonu, `footnoteRef` `[n]`; metin olduğu gibi.
Icerik icerikMetni(const QJsonArray& icerik)
{
    Icerik s;
    for (const QJsonValue& v : icerik) {
        if (!v.isObject())
            continue;
        const QJsonObject o = v.toObject();
        const QString tur = o.value(u"type").toString();
        QString parca;
        if (tur == u"lineBreak")
            parca = u"\n"_s;
        else if (tur == u"footnoteRef")
            parca = u'[' + o.value(u"text").toString() + u']';
        else
            parca = o.value(u"text").toString();
        if (parca.isEmpty())
            continue;
        const qsizetype bas = s.metin.size();
        s.metin += parca;
        const bool kalin = o.value(u"bold").toBool();
        const bool egik = o.value(u"italic").toBool();
        const bool baglanti = !o.value(u"link").toString().isEmpty();
        const bool arapca = tur == u"arabic";
        if (kalin || egik || baglanti || arapca)
            s.araliklar.append(QVariantMap{{u"bas"_s, int(bas)}, {u"son"_s, int(s.metin.size())},
                                           {u"kalin"_s, kalin}, {u"egik"_s, egik}, {u"baglanti"_s, baglanti},
                                           {u"arapca"_s, arapca}});
    }
    return s;
}

QVariantMap satir(const QString& tur, const QString& metin = {}, const QVariantList& araliklar = {},
                  const QString& hiza = u"justify"_s)
{
    return {{u"tur"_s, tur},           {u"metin"_s, metin},     {u"araliklar"_s, araliklar},
            {u"duzey"_s, 0},           {u"girinti"_s, 0},       {u"hiza"_s, hiza},
            {u"isaret"_s, QString()},  {u"alinti"_s, false},    {u"resimAdresi"_s, QString()},
            {u"resimDurumu"_s, QString()}, {u"alt"_s, QString()}, {u"sutunlar"_s, 0},
            {u"tablo"_s, QVariantList()}};
}

QVariantMap metinSatiri(const QJsonObject& b, const QString& tur)
{
    const Icerik i = icerikMetni(b.value(u"content").toArray());
    const QString hiza = b.value(u"alignment").toString();
    return satir(tur, i.metin, i.araliklar, hiza.isEmpty() ? u"justify"_s : hiza);
}

QVariantMap tabloSatiri(const QJsonObject& b)
{
    QVariantList tablo;
    int sutunlar = std::max(0, b.value(u"cols").toInt());
    for (const QJsonValue& sv : b.value(u"rows").toArray()) {
        QVariantList hucreler;
        int c = 0;
        for (const QJsonValue& hv : sv.toObject().value(u"cells").toArray()) {
            const int sira = c++;
            if (!hv.isObject())
                continue;
            const QJsonObject h = hv.toObject();
            const Icerik i = icerikMetni(h.value(u"content").toArray());
            const int sutun = std::max(0, h.value(u"col").toInt(sira));
            const int kapsam = std::max(1, h.value(u"colspan").toInt(1));
            const QString hiza = h.value(u"alignment").toString();
            sutunlar = std::max(sutunlar, sutun + kapsam);
            hucreler.append(QVariantMap{{u"sutun"_s, sutun}, {u"kapsam"_s, kapsam},
                                        {u"baslik"_s, h.value(u"header").toBool()}, {u"metin"_s, i.metin},
                                        {u"araliklar"_s, i.araliklar}, {u"hiza"_s, hiza.isEmpty() ? u"left"_s : hiza}});
        }
        tablo.append(QVariant(hucreler));
    }
    QVariantMap s = satir(u"tablo"_s, {}, {}, u"left"_s);
    s[u"sutunlar"_s] = sutunlar;
    s[u"tablo"_s] = tablo;
    return s;
}

QString teklestir(const QString& s)
{
    return s.simplified();
}

QString kisalt(const QString& s)
{
    const QList<uint> k = s.toUcs4();
    if (k.size() <= AD_METNI_AZAMI)
        return s;
    return QString::fromUcs4(reinterpret_cast<const char32_t*>(k.constData()), AD_METNI_AZAMI) + u"…"_s;
}

QString adli(const QString& tur, const QString& metin)
{
    return metin.isEmpty() ? tur : tur + u": "_s + kisalt(metin);
}

// Parçanın görünen düz metni (satırlar boşlukla), boşluklar teke inmiş.
QString gorunenMetin(const QVariantList& satirlar)
{
    QStringList l;
    for (const QVariant& v : satirlar) {
        const QVariantMap s = v.toMap();
        if (s.value(u"tur"_s).toString() == u"tablo") {
            for (const QVariant& r : s.value(u"tablo"_s).toList())
                for (const QVariant& h : r.toList())
                    l << h.toMap().value(u"metin"_s).toString();
        } else {
            l << s.value(u"metin"_s).toString();
        }
    }
    return teklestir(l.join(u' '));
}

int kelimeSayisi(const baglanti::Parca& p)
{
    const QString metin =
        p.durum == baglanti::Parca::Normal ? gorunenMetin(OnizlemeModeli::satirlar(p.bloklar, {}, {})) : teklestir(p.md);
    return metin.isEmpty() ? 0 : int(metin.count(u' ')) + 1;
}

} // namespace

QString OnizlemeModeli::turAdi(const QVariantList& satirlar, const QString& yedekTur)
{
    const QVariantMap ilk = satirlar.isEmpty() ? QVariantMap() : satirlar.first().toMap();
    const QString tur = ilk.isEmpty() ? yedekTur : ilk.value(u"tur"_s).toString();
    if (tur == u"baslik")
        return M::TUR_BASLIK.arg(ilk.isEmpty() ? 1 : ilk.value(u"duzey"_s).toInt());
    if (tur == u"liste") {
        // Madde sayısı okuyucunun çizdiği işaret sayısıdır: devam paragrafı ve altyazı madde değildir.
        const auto n = std::count_if(satirlar.begin(), satirlar.end(), [](const QVariant& v) {
            return v.toMap().value(u"tur"_s) == u"liste"_s && !v.toMap().value(u"isaret"_s).toString().isEmpty();
        });
        return M::TUR_LISTE.arg(std::max<qsizetype>(1, n));
    }
    if (tur == u"tablo")
        return M::TUR_TABLO.arg(ilk.value(u"sutunlar"_s).toInt()).arg(ilk.value(u"tablo"_s).toList().size());
    if (tur == u"resim")
        return M::TUR_RESIM;
    if (tur == u"alinti")
        return M::TUR_ALINTI;
    return M::TUR_PARAGRAF;
}

OnizlemeModeli::OnizlemeModeli(QObject* ebeveyn) : QAbstractListModel(ebeveyn) {}

QString OnizlemeModeli::durumAdi(baglanti::Parca::Durum d)
{
    switch (d) {
    case baglanti::Parca::Normal: return u"normal"_s;
    case baglanti::Parca::Cikarildi: return u"cikarildi"_s;
    case baglanti::Parca::Guncelleniyor: return u"guncelleniyor"_s;
    case baglanti::Parca::GuncellenemediDuz: return u"guncellenemedi"_s;
    }
    return u"normal"_s;
}

QVariantList OnizlemeModeli::satirlar(const QJsonArray& bloklar, const QHash<QString, Resim>& resimler,
                                      const QString& kok)
{
    QVariantList l;
    const QString kokYolu = kok.isEmpty() ? QString() : QDir::cleanPath(kok) + u'/';
    for (const QJsonValue& v : bloklar) {
        if (!v.isObject())
            continue;
        const QJsonObject b = v.toObject();
        const QString tur = b.value(u"type").toString();
        if (tur == u"image") {
            QVariantMap s = satir(u"resim"_s, {}, {}, u"center"_s);
            const QString asset = b.value(u"asset").toString();
            s[u"alt"_s] = b.value(u"alt").toString();
            s[u"resim"_s] = asset;
            const Resim r = resimler.value(asset, Resim{u"alinamadi"_s, {}});
            s[u"resimDurumu"_s] = r.durum;
            // Yalnız akışın indirdiği yerel dosya (<kök>/<iş>/r<n>); başka her şey boş (dış resim yüklenmez).
            if (r.durum == u"hazir" && !kokYolu.isEmpty() && baglanti::resimKimligiGecerli(asset)) {
                const QString yol = QDir::cleanPath(r.yol);
                const QFileInfo fi(yol);
                if (yol.startsWith(kokYolu) && fi.fileName() == asset
                    && QDir::cleanPath(fi.dir().absolutePath() + u"/.."_s) + u'/' == kokYolu)
                    s[u"resimAdresi"_s] = QUrl::fromLocalFile(yol).toString();
            }
            l.append(s);
        } else if (tur == u"table") {
            l.append(tabloSatiri(b));
        } else if (tur == u"heading") {
            QVariantMap s = metinSatiri(b, u"baslik"_s);
            s[u"duzey"_s] = std::clamp(b.value(u"depth").toInt(1), 1, DUZEY_AZAMI);
            l.append(s);
        } else if (tur == u"paragraph") {
            const bool alinti = b.value(u"quote").toBool();
            // Okuyucudaki gibi altyazı (caption) liste maddesi değildir: girinti ve işaret almaz.
            const bool altyazi = b.value(u"caption").toBool();
            const std::optional<ListeOgesi> madde = altyazi ? std::nullopt : listeMaddesi(b.value(u"listItem"));
            if (altyazi) {
                QVariantMap s = metinSatiri(b, u"altyazi"_s);
                s[u"alinti"_s] = alinti;
                l.append(s);
            } else if (madde) {
                QVariantMap s = metinSatiri(b, u"liste"_s);
                s[u"girinti"_s] = madde->derinlik;
                s[u"isaret"_s] = cizim::listeIsareti(*madde);   // devam paragrafında boş, girinti sürer
                s[u"alinti"_s] = alinti;
                l.append(s);
            } else if (alinti) {
                QVariantMap s = metinSatiri(b, u"alinti"_s);
                s[u"alinti"_s] = true;
                l.append(s);
            } else {
                l.append(metinSatiri(b, u"paragraf"_s));
            }
        }
        // Bilinmeyen ya da bozuk blok atlanır.
    }
    return l;
}

QString OnizlemeModeli::erisilebilirAd(const baglanti::Parca& p, bool resimAlinamadi)
{
    const QVariantList s = satirlar(p.bloklar, {}, {});
    if (p.durum == baglanti::Parca::Guncelleniyor || p.durum == baglanti::Parca::GuncellenemediDuz)
        return adli(turAdi(s, p.tur), teklestir(p.md));   // bloklar eski: ad yazılan metinden
    const QString ilk = s.isEmpty() ? QString() : s.first().toMap().value(u"tur"_s).toString();
    if (ilk == u"resim")
        return adli(resimAlinamadi ? M::RESIM_ALINAMADI : M::TUR_RESIM,
                    teklestir(s.first().toMap().value(u"alt"_s).toString()));
    if (ilk == u"tablo")
        return turAdi(s, p.tur);
    return adli(turAdi(s, p.tur), gorunenMetin(s));
}

QString OnizlemeModeli::bilgiSatiri(const QString& alanAdi, const QList<baglanti::Parca>& parcalar)
{
    int kelime = 0, resim = 0;
    for (const baglanti::Parca& p : parcalar) {
        if (p.durum == baglanti::Parca::Cikarildi)
            continue;
        kelime += kelimeSayisi(p);
        for (const QJsonValue& b : p.bloklar)
            resim += b.toObject().value(u"type").toString() == u"image" ? 1 : 0;
    }
    QStringList l;
    if (!alanAdi.isEmpty())
        l << alanAdi;
    l << M::OKUMA_SURESI.arg(std::max(1, (kelime + DAKIKADA_KELIME - 1) / DAKIKADA_KELIME));
    if (resim > 0)
        l << M::RESIM_SAYISI.arg(resim);
    return l.join(u" · "_s);
}

OnizlemeModeli::Satir OnizlemeModeli::satirKur(const baglanti::Parca& p, const QHash<QString, Resim>& resimler) const
{
    Satir s{p, satirlar(p.bloklar, resimler, kok_), {}};
    bool alinamadi = false;
    for (const QVariant& v : std::as_const(s.satirlar))
        alinamadi = alinamadi || v.toMap().value(u"resimDurumu"_s).toString() == u"alinamadi";
    s.ad = erisilebilirAd(p, alinamadi);
    return s;
}

void OnizlemeModeli::ayarla(const QList<baglanti::Parca>& parcalar, const QHash<QString, Resim>& resimler,
                            const QSet<QString>& guncellenenler)
{
    bool ayni = parcalar.size() == satirlar_.size();
    for (qsizetype i = 0; ayni && i < parcalar.size(); ++i)
        ayni = parcalar.at(i).kimlik == satirlar_.at(i).parca.kimlik;
    if (!ayni) {
        beginResetModel();
        satirlar_.clear();
        for (const baglanti::Parca& p : parcalar) {
            satirlar_.append(satirKur(p, resimler));
            satirlar_.last().guncellendi = guncellenenler.contains(p.kimlik);
        }
        endResetModel();
        return;
    }
    for (qsizetype i = 0; i < parcalar.size(); ++i) {
        Satir yeni = satirKur(parcalar.at(i), resimler);
        yeni.guncellendi = guncellenenler.contains(yeni.parca.kimlik);
        Satir& eski = satirlar_[i];
        const baglanti::Parca& a = eski.parca;
        const baglanti::Parca& b = yeni.parca;
        if (a.tur == b.tur && a.md == b.md && a.durum == b.durum && a.bloklar == b.bloklar
            && eski.satirlar == yeni.satirlar && eski.ad == yeni.ad && eski.guncellendi == yeni.guncellendi)
            continue;
        eski = std::move(yeni);
        emit dataChanged(index(int(i)), index(int(i)));
    }
}

int OnizlemeModeli::ilkGuncellenen() const
{
    for (qsizetype i = 0; i < satirlar_.size(); ++i)
        if (satirlar_.at(i).guncellendi)
            return int(i);
    return -1;
}

int OnizlemeModeli::rowCount(const QModelIndex& ust) const
{
    return ust.isValid() ? 0 : int(satirlar_.size());
}

QVariant OnizlemeModeli::data(const QModelIndex& indeks, int rol) const
{
    if (!indeks.isValid() || indeks.row() < 0 || indeks.row() >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(indeks.row());
    switch (rol) {
    case KimlikRolu: return s.parca.kimlik;
    case TurRolu: return s.parca.tur;
    case MdRolu: return s.parca.md;
    case DurumRolu: return durumAdi(s.parca.durum);
    case ErisilebilirAdRolu: return s.ad;
    case SatirlarRolu: return s.satirlar;
    case GuncellendiRolu: return s.guncellendi;
    default: return {};
    }
}

QHash<int, QByteArray> OnizlemeModeli::roleNames() const
{
    return {{KimlikRolu, "kimlik"},   {TurRolu, "tur"},     {MdRolu, "md"},
            {DurumRolu, "durum"},     {ErisilebilirAdRolu, "erisilebilirAd"}, {SatirlarRolu, "satirlar"},
            {GuncellendiRolu, "guncellendi"}};
}

} // namespace kelam
