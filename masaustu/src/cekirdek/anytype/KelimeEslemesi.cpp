#include "cekirdek/anytype/KelimeEslemesi.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

// Kitap kaydında Okur bloklarının tutulduğu bölüm (kitapKaydi): yalnız çift birleştirme ve defter yardımcıları için.
const QString OKUR_BOLUMU = u"~kelime"_s;

QString sikiJson(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

QJsonObject haritaJson(const QMap<QString, QString>& m)
{
    QJsonObject o;
    for (auto it = m.cbegin(); it != m.cend(); ++it) o.insert(it.key(), it.value());
    return o;
}

bool haritaOku(const QJsonValue& v, QMap<QString, QString>* m)
{
    m->clear();
    if (!v.isObject()) return false;
    const QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (!it.value().isString()) return false;
        m->insert(it.key(), it.value().toString());
    }
    return true;
}

bool listeOku(const QJsonValue& v, QStringList* l, bool zorunlu)
{
    l->clear();
    if (v.isUndefined()) return !zorunlu;
    if (!v.isArray()) return false;
    for (const QJsonValue& x : v.toArray()) {
        if (!x.isString()) return false;
        l->append(x.toString());
    }
    return true;
}

// Notlar kitap kaydındaki biçimle yazılır ve okunur (EslemeKaydi'nin kendi yazıcısı/okuyucusu: alanlar birebir aynı kalsın).
QJsonObject notlarJson(const QMap<QString, EslemeKaydi::Not>& notlar)
{
    EslemeKaydi k;
    k.notlar = notlar;
    return QJsonDocument::fromJson(k.yaz().toUtf8()).object().value(u"n"_s).toObject();
}

bool notlarOku(const QJsonValue& v, QMap<QString, EslemeKaydi::Not>* notlar)
{
    notlar->clear();
    if (!v.isObject()) return false;
    if (v.toObject().isEmpty()) return true;
    QJsonObject o = QJsonDocument::fromJson(EslemeKaydi().yaz().toUtf8()).object();
    o.insert(u"n"_s, v);
    const EslemeKaydi k = EslemeKaydi::coz(sikiJson(o));
    if (k.bozuk || k.yeniSurum) return false;
    *notlar = k.notlar;
    return true;
}

bool tasinanOku(const QJsonValue& v, QHash<QString, QMap<QString, QString>>* t)
{
    t->clear();
    if (v.isUndefined()) return true;
    if (!v.isObject()) return false;
    const QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it) {
        QMap<QString, QString> m;
        if (!haritaOku(it.value(), &m)) return false;
        t->insert(it.key(), m);
    }
    return true;
}

bool coz(const QJsonObject& o, KelimeEslemesi* k)
{
    if (o.value(u"tur"_s).toString() != KelimeEslemesi::TUR) return false;
    if (!haritaOku(o.value(u"bloklar"_s), &k->bloklar) || !haritaOku(o.value(u"metinOzet"_s), &k->metinOzet)
        || !haritaOku(o.value(u"uretimOzet"_s), &k->uretimOzet) || !notlarOku(o.value(u"notlar"_s), &k->notlar))
        return false;
    if (!o.value(u"ozellikler"_s).isObject()) return false;
    k->ozellikler = o.value(u"ozellikler"_s).toObject();
    if (!listeOku(o.value(u"elle"_s), &k->elle, false) || !listeOku(o.value(u"yazilislar"_s), &k->yazilislar, true))
        return false;
    const QJsonValue l = o.value(u"lugat"_s);
    if (!l.isUndefined() && !l.isBool()) return false;
    k->lugat = l.toBool();
    QStringList sup;
    if (!listeOku(o.value(u"sup"_s), &sup, false)) return false;
    k->supheli = QSet<QString>(sup.cbegin(), sup.cend());
    return tasinanOku(o.value(u"ta"_s), &k->tasinan);
}

}  // namespace

KelimeEslemesi KelimeEslemesi::coz(const QString& json)
{
    KelimeEslemesi k;
    if (json.trimmed().isEmpty()) return k;
    QJsonParseError hata{};
    const QJsonDocument d = QJsonDocument::fromJson(json.toUtf8(), &hata);
    KelimeEslemesi bos;
    if (hata.error != QJsonParseError::NoError || !d.isObject()) {
        bos.bozuk = true;
        return bos;
    }
    const QJsonValue s = d.object().value(u"s"_s);
    const int surum = s.isDouble() && s.toDouble() == double(s.toInt()) ? s.toInt() : -1;
    if (surum > SURUM) {
        bos.yeniSurum = true;   // daha yeni bir Okur: biçimi bilinmez, dokunulmaz
        return bos;
    }
    if (surum < 1 || !anytype::coz(d.object(), &k)) {
        bos.bozuk = true;
        return bos;
    }
    return k;
}

QString KelimeEslemesi::yaz() const
{
    QJsonObject o{{u"s"_s, SURUM}, {u"tur"_s, TUR}, {u"bloklar"_s, haritaJson(bloklar)},
        {u"metinOzet"_s, haritaJson(metinOzet)}, {u"uretimOzet"_s, haritaJson(uretimOzet)}, {u"notlar"_s, notlarJson(notlar)},
        {u"ozellikler"_s, ozellikler}};
    QStringList y = yazilislar;
    std::sort(y.begin(), y.end());
    y.erase(std::unique(y.begin(), y.end()), y.end());
    o.insert(u"yazilislar"_s, QJsonArray::fromStringList(y));
    if (!elle.isEmpty()) o.insert(u"elle"_s, QJsonArray::fromStringList(elle));
    if (lugat) o.insert(u"lugat"_s, true);
    if (!supheli.isEmpty()) {
        QStringList l(supheli.cbegin(), supheli.cend());
        l.sort();
        o.insert(u"sup"_s, QJsonArray::fromStringList(l));
    }
    if (!tasinan.isEmpty()) {
        QJsonObject t;
        for (auto it = tasinan.cbegin(); it != tasinan.cend(); ++it) t.insert(it.key(), haritaJson(*it));
        o.insert(u"ta"_s, t);
    }
    return sikiJson(o);
}

QSet<QString> KelimeEslemesi::kimlikler() const
{
    QSet<QString> s;
    for (const QString& id : bloklar) s.insert(id);
    for (const auto& n : notlar)
        for (const QString& id : n.bloklar) s.insert(id);
    s.remove(QString());
    return s;
}

TasimaGirdisi KelimeEslemesi::tasimaGirdisi() const { return kitapKaydi().tasimaGirdisi(); }

EslemeKaydi KelimeEslemesi::kitapKaydi() const
{
    EslemeKaydi k;
    if (!bloklar.isEmpty()) {
        EslemeKaydi::Bolum b;
        b.k = OKUR_BOLUMU;
        // Şüpheli blok (A2-20) Okur'un sayılmaz: çift birleştirmede kullanıcı bloğu gibi kalana kopyalanır (N1).
        for (const QString& id : bloklar)
            if (!id.isEmpty() && !supheli.contains(id)) b.metin << id;
        k.eski << b;
    }
    k.notlar = notlar;
    k.tasinan = tasinan;
    k.bozuk = bozuk;
    k.yeniSurum = yeniSurum;
    return k;
}

void KelimeEslemesi::kitapKaydindanAl(const EslemeKaydi& kayit)
{
    notlar = kayit.notlar;
    tasinan = kayit.tasinan;
}

}  // namespace kelam::anytype
