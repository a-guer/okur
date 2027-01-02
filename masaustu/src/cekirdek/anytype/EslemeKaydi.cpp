#include "cekirdek/anytype/EslemeKaydi.h"

#include <QCryptographicHash>
#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <climits>
#include <cmath>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

QString ozet(const QString& metin, int uzunluk)
{
    return QString::fromLatin1(QCryptographicHash::hash(metin.toUtf8(), QCryptographicHash::Sha256).toHex().left(uzunluk));
}

QString EslemeKaydi::uretimOzeti(const QJsonObject& blok)
{
    return ozet(blok.value(u"type"_s).toString() + u'\x1f' + blok.value(u"align"_s).toString() + u'\x1f'
            + blok.value(u"text"_s).toString(),
        URETIM_OZETI);
}

namespace {

QJsonArray diziye(const QStringList& l) { return QJsonArray::fromStringList(l); }

// Kimliklerin özetleri sırayla tek dizede (bilinmeyen: '-' ile doldurulmuş).
QString ozetDizisi(const QStringList& kimlikler, const QMap<QString, QString>& m, int uzunluk)
{
    QString s;
    s.reserve(kimlikler.size() * uzunluk);
    const QString bos(uzunluk, u'-');
    for (const QString& id : kimlikler) {
        const QString o = m.value(id);
        s += o.size() == uzunluk ? o : bos;
    }
    return s;
}

bool ozetDizisiOku(const QJsonValue& v, const QStringList& kimlikler, int uzunluk, QMap<QString, QString>* m)
{
    m->clear();
    if (v.isUndefined()) return true;
    if (!v.isString()) return false;
    const QString s = v.toString();
    if (s.size() != kimlikler.size() * uzunluk) return false;
    for (int i = 0; i < kimlikler.size(); ++i) {
        const QString o = s.mid(i * uzunluk, uzunluk);
        if (!o.startsWith(u'-') && !kimlikler[i].isEmpty()) m->insert(kimlikler[i], o);
    }
    return true;
}

// Tür denetimli okuyucular: beklenmeyen tür → false (kayıt bozuk sayılır).
bool listeOku(const QJsonValue& v, QStringList* l)
{
    l->clear();
    if (v.isUndefined()) return true;
    if (!v.isArray()) return false;
    for (const QJsonValue& x : v.toArray()) {
        if (!x.isString()) return false;
        l->append(x.toString());
    }
    return true;
}

QJsonObject bolumYaz(const EslemeKaydi::Bolum& b)
{
    const QStringList sira = QStringList{b.toggle} + b.metin;
    QJsonObject o{{u"k"_s, b.k}, {u"t"_s, b.toggle}, {u"m"_s, diziye(b.metin)},
        {u"u"_s, ozetDizisi(sira, b.uretimOzet, EslemeKaydi::URETIM_OZETI)},
        {u"o"_s, ozetDizisi(sira, b.metinOzet, EslemeKaydi::METIN_OZETI)}};
    if (!b.notlar.isEmpty()) o.insert(u"n"_s, diziye(b.notlar));
    return o;
}

bool bolumOku(const QJsonValue& v, EslemeKaydi::Bolum* b)
{
    if (!v.isObject()) return false;
    const QJsonObject o = v.toObject();
    if (!o.value(u"k"_s).isString() || !o.value(u"t"_s).isString()) return false;
    b->k = o.value(u"k"_s).toString();
    b->toggle = o.value(u"t"_s).toString();
    if (!listeOku(o.value(u"m"_s), &b->metin) || !listeOku(o.value(u"n"_s), &b->notlar)) return false;
    const QStringList sira = QStringList{b->toggle} + b->metin;
    return ozetDizisiOku(o.value(u"u"_s), sira, EslemeKaydi::URETIM_OZETI, &b->uretimOzet)
        && ozetDizisiOku(o.value(u"o"_s), sira, EslemeKaydi::METIN_OZETI, &b->metinOzet);
}

bool bolumlerOku(const QJsonValue& v, QList<EslemeKaydi::Bolum>* l)
{
    l->clear();
    if (v.isUndefined()) return true;
    if (!v.isArray()) return false;
    for (const QJsonValue& x : v.toArray()) {
        EslemeKaydi::Bolum b;
        if (!bolumOku(x, &b)) return false;
        l->append(b);
    }
    return true;
}

// "kl" (Görev 6): b, l, u, o (+ tek JSON biçiminde n); özetler [b, l…] sırasıyla. Parçalı biçimde n parçalardadır ("kn").
QJsonObject kelimelerYaz(const EslemeKaydi::Kelimeler& k, bool nesneli)
{
    const QStringList sira = QStringList{k.baslik} + k.liste;
    QJsonObject o{{u"b"_s, k.baslik}, {u"l"_s, diziye(k.liste)},
        {u"u"_s, ozetDizisi(sira, k.uretimOzet, EslemeKaydi::URETIM_OZETI)},
        {u"o"_s, ozetDizisi(sira, k.metinOzet, EslemeKaydi::METIN_OZETI)}};
    if (nesneli) {
        QJsonObject n;
        for (auto it = k.nesneler.cbegin(); it != k.nesneler.cend(); ++it) n.insert(it.key(), it.value());
        o.insert(u"n"_s, n);
    }
    return o;
}

bool kelimelerOku(const QJsonValue& v, EslemeKaydi::Kelimeler* k)
{
    *k = {};
    if (v.isUndefined()) return true;
    if (!v.isObject()) return false;
    const QJsonObject o = v.toObject();
    const QJsonValue b = o.value(u"b"_s);
    if (!b.isUndefined() && !b.isString()) return false;
    k->baslik = b.toString();
    if (!listeOku(o.value(u"l"_s), &k->liste)) return false;
    const QStringList sira = QStringList{k->baslik} + k->liste;
    if (!ozetDizisiOku(o.value(u"u"_s), sira, EslemeKaydi::URETIM_OZETI, &k->uretimOzet)
        || !ozetDizisiOku(o.value(u"o"_s), sira, EslemeKaydi::METIN_OZETI, &k->metinOzet))
        return false;
    const QJsonValue n = o.value(u"n"_s);
    if (!n.isUndefined() && !n.isObject()) return false;
    const QJsonObject no = n.toObject();
    for (auto it = no.begin(); it != no.end(); ++it) {
        if (!it.value().isString()) return false;
        k->nesneler.insert(it.key(), it.value().toString());
    }
    return true;
}

// --- Aşama 3: 📖 günlüğü ve bitirmeler (Ek §6)

// Tek bloğun özeti: bilinmiyorsa '-' dolgusu (ozetDizisi'nin tek öğelisi).
QString tekOzet(const QString& o, int uzunluk) { return o.size() == uzunluk ? o : QString(uzunluk, u'-'); }
bool tekOzetOku(const QJsonValue& v, int uzunluk, QString* o)
{
    o->clear();
    if (v.isUndefined()) return true;
    if (!v.isString() || v.toString().size() != uzunluk) return false;
    if (!v.toString().startsWith(u'-')) *o = v.toString();
    return true;
}

// JSON sayısından tam sayı (kesirli, sınır dışı ya da sayı olmayan: false).
bool tamSayi(const QJsonValue& v, qint64* n)
{
    if (!v.isDouble()) return false;
    const double d = v.toDouble();
    if (!std::isfinite(d) || d != std::trunc(d) || std::abs(d) > 9'007'199'254'740'992.0) return false;
    *n = qint64(d);
    return true;
}
bool bolumSirasi(const QJsonValue& v, int* n)
{
    qint64 x = 0;
    if (!tamSayi(v, &x) || x < INT_MIN || x > INT_MAX) return false;
    *n = int(x);
    return true;
}

QJsonObject gunlukBasligiYaz(const EslemeKaydi::Gunluk& g)
{
    return {{u"b"_s, g.baslik}, {u"u"_s, tekOzet(g.baslikUretim, EslemeKaydi::URETIM_OZETI)},
        {u"o"_s, tekOzet(g.baslikMetin, EslemeKaydi::METIN_OZETI)}};
}
bool gunlukBasligiOku(const QJsonValue& v, EslemeKaydi::Gunluk* g)
{
    if (v.isUndefined()) return true;
    if (!v.isObject() || !v.toObject().value(u"b"_s).isString()) return false;
    const QJsonObject o = v.toObject();
    g->baslik = o.value(u"b"_s).toString();
    return tekOzetOku(o.value(u"u"_s), EslemeKaydi::URETIM_OZETI, &g->baslikUretim)
        && tekOzetOku(o.value(u"o"_s), EslemeKaydi::METIN_OZETI, &g->baslikMetin);
}

// "bt": [[an, bölüm], …]; eski tek değerli öğe (an) bölümü bilinmeyen bitirmedir. Başka biçim: false (baş parça bozuk).
QJsonArray bitirmelerYaz(const QList<Bitirme>& l)
{
    QJsonArray a;
    for (const Bitirme& b : l) a.append(QJsonArray{b.an, b.bolum});
    return a;
}
bool bitirmelerOku(const QJsonValue& v, QList<Bitirme>* l)
{
    l->clear();
    if (v.isUndefined()) return true;
    if (!v.isArray()) return false;
    for (const QJsonValue& x : v.toArray()) {
        Bitirme b;
        if (x.isArray()) {
            const QJsonArray a = x.toArray();
            if (a.size() != 2 || !tamSayi(a[0], &b.an) || !bolumSirasi(a[1], &b.bolum)) return false;
        } else if (!tamSayi(x, &b.an)) {
            return false;
        }
        l->append(b);
    }
    return true;
}

// Ay girdisi: {"i","u","o","c":{"<gg>":{"<cihaz özeti>":[süre, başZaman, başBölüm, sonZaman, sonBölüm]}}}.
QJsonObject ayYaz(const EslemeKaydi::GunlukAyiKaydi& a)
{
    QJsonObject c;
    for (auto gun = a.katkilar.cbegin(); gun != a.katkilar.cend(); ++gun) {
        QJsonObject cihazlar;
        for (auto it = gun->cbegin(); it != gun->cend(); ++it)
            cihazlar.insert(it.key(), QJsonArray{it->sure, it->basZaman, it->basBolum, it->sonZaman, it->sonBolum});
        c.insert(gun.key(), cihazlar);
    }
    return {{u"i"_s, a.blok}, {u"u"_s, tekOzet(a.uretimOzet, EslemeKaydi::URETIM_OZETI)},
        {u"o"_s, tekOzet(a.metinOzet, EslemeKaydi::METIN_OZETI)}, {u"c"_s, c}};
}
// Okunamayan ay girdisi (tür yanlış, dizi boyu 5 değil, tam sayı değil, geçersiz ay ya da gün): false; girdi aynen
// saklanır (A3-8).
bool ayOku(const QString& ay, const QJsonValue& v, EslemeKaydi::GunlukAyiKaydi* a)
{
    // Ay ve gün iki hanelidir: QDate'in "MM" ve "dd"si baştaki sıfırı ister.
    *a = {};
    if (!QDate::fromString(ay + u"-01"_s, u"yyyy-MM-dd"_s).isValid() || !v.isObject()) return false;
    const QJsonObject o = v.toObject();
    if (!o.value(u"i"_s).isString()) return false;
    a->blok = o.value(u"i"_s).toString();
    if (!tekOzetOku(o.value(u"u"_s), EslemeKaydi::URETIM_OZETI, &a->uretimOzet)
        || !tekOzetOku(o.value(u"o"_s), EslemeKaydi::METIN_OZETI, &a->metinOzet))
        return false;
    const QJsonValue c = o.value(u"c"_s);
    if (!c.isUndefined() && !c.isObject()) return false;
    const QJsonObject co = c.toObject();
    for (auto gun = co.begin(); gun != co.end(); ++gun) {
        if (!QDate::fromString(ay + u'-' + gun.key(), u"yyyy-MM-dd"_s).isValid() || !gun.value().isObject()) return false;
        const QJsonObject cihazlar = gun.value().toObject();
        QMap<QString, GunKatkisi>& m = a->katkilar[gun.key()];
        for (auto it = cihazlar.begin(); it != cihazlar.end(); ++it) {
            const QJsonArray d = it.value().toArray();
            GunKatkisi k;
            if (!it.value().isArray() || d.size() != 5 || !tamSayi(d[0], &k.sure) || !tamSayi(d[1], &k.basZaman)
                || !bolumSirasi(d[2], &k.basBolum) || !tamSayi(d[3], &k.sonZaman) || !bolumSirasi(d[4], &k.sonBolum))
                return false;
            m.insert(it.key(), k);
        }
    }
    return true;
}
// "a": okunabilen aylar `aylar`a; okunamayan ay girdisi değeriyle, aynen `okunamayan`a (A3-8: kayıt eksik parçalı
// sayılmaz). Nesne olmayan "a" (hangi ayları taşıdığı bilinmez): *eksik = true (C7).
void aylarOku(const QJsonValue& v, EslemeKaydi::Gunluk* g, bool* eksik)
{
    if (v.isUndefined()) return;
    if (!v.isObject()) {
        *eksik = true;
        return;
    }
    const QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it) {
        EslemeKaydi::GunlukAyiKaydi a;
        if (ayOku(it.key(), it.value(), &a)) g->aylar.insert(it.key(), a);
        else g->okunamayan.insert(it.key(), it.value());
    }
}

// Günlüğün Okur blokları: başlık, (yazılmışsa) ay paragrafları ve okunamayan ay girdilerinin "i"si (dize ise).
void gunlukBloklari(const EslemeKaydi::Gunluk& g, QSet<QString>* s)
{
    s->insert(g.baslik);
    for (const auto& a : g.aylar) s->insert(a.blok);
    for (const QJsonValue& v : g.okunamayan) s->insert(v.toObject().value(u"i"_s).toString());
}

bool coz(const QJsonObject& o, EslemeKaydi* k)
{
    // Yazılan her kayıtta bulunan alanlar zorunlu: yoksa kayıt yabancı ya da eski bir geliştirme biçimi (bozuk).
    for (const char* a : {"y", "b", "n", "p"})
        if (!o.contains(QLatin1String(a))) return false;
    const QJsonValue y = o.value(u"y"_s);
    if (!y.isUndefined()) {
        if (!y.isObject()) return false;
        const QJsonObject yo = y.toObject();
        k->yerImleri.baslik = yo.value(u"b"_s).toString();
        k->yerImleri.liste = yo.value(u"l"_s).toString();
        const QStringList sira{k->yerImleri.baslik, k->yerImleri.liste};
        if (!ozetDizisiOku(yo.value(u"u"_s), sira, EslemeKaydi::URETIM_OZETI, &k->yerImleri.uretimOzet)
            || !ozetDizisiOku(yo.value(u"o"_s), sira, EslemeKaydi::METIN_OZETI, &k->yerImleri.metinOzet))
            return false;
    }
    if (!bolumlerOku(o.value(u"b"_s), &k->bolumler) || !bolumlerOku(o.value(u"e"_s), &k->eski)) return false;
    const QJsonValue n = o.value(u"n"_s);
    if (!n.isUndefined()) {
        if (!n.isObject()) return false;
        const QJsonObject no = n.toObject();
        for (auto it = no.begin(); it != no.end(); ++it) {
            if (!it.value().isObject()) return false;
            const QJsonObject x = it.value().toObject();
            EslemeKaydi::Not nt;
            if (!listeOku(x.value(u"b"_s), &nt.bloklar)) return false;
            nt.ozet = x.value(u"z"_s).toString();
            nt.zaman = qint64(x.value(u"t"_s).toDouble());
            nt.hlc = x.value(u"h"_s).toString();
            nt.duzOzet = x.value(u"d"_s).toString();
            if (!listeOku(x.value(u"k"_s), &nt.komsu)) return false;
            if (nt.komsu.size() != 2) nt.komsu.clear();
            if (!listeOku(x.value(u"a"_s), &nt.serbest) || !listeOku(x.value(u"kk"_s), &nt.ote)) return false;
            const QString w = x.value(u"w"_s).toString();
            for (qsizetype i = 0; w.size() == nt.bloklar.size() && i < w.size(); ++i)
                if (w[i] == u'1') nt.kendi << nt.bloklar[i];
            const QJsonValue v = x.value(u"v"_s);
            if (!v.isUndefined() && !v.isObject()) return false;
            const QJsonObject vo = v.toObject();
            for (auto s = vo.begin(); s != vo.end(); ++s) nt.surum.insert(s.key(), s.value().toString());
            const QJsonValue zm = x.value(u"zm"_s);
            if (!zm.isUndefined() && !zm.isObject()) return false;
            const QJsonObject zo = zm.toObject();
            for (auto s = zo.begin(); s != zo.end(); ++s) nt.zemin.insert(s.key(), s.value().toString());
            k->notlar.insert(it.key(), nt);
        }
    }
    const QJsonValue oz = o.value(u"p"_s);
    if (!oz.isUndefined() && !oz.isObject()) return false;
    k->ozellikler = oz.toObject();
    const QJsonValue ta = o.value(u"ta"_s);
    if (!ta.isUndefined()) {
        if (!ta.isObject()) return false;
        const QJsonObject to = ta.toObject();
        for (auto it = to.begin(); it != to.end(); ++it) {
            QMap<QString, QString> m;
            if (it.value().isArray()) {   // m-c: 2ebd108'in dizi biçimi (imzasız); kayıt bozuk sayılmaz
                QStringList l;
                if (!listeOku(it.value(), &l)) return false;
                for (const QString& b : std::as_const(l)) m.insert(b, QString());
                k->tasinan.insert(it.key(), m);
                continue;
            }
            if (!it.value().isObject()) return false;
            const QJsonObject bo = it.value().toObject();
            for (auto b = bo.begin(); b != bo.end(); ++b) {
                if (!b.value().isString()) return false;
                m.insert(b.key(), b.value().toString());
            }
            k->tasinan.insert(it.key(), m);
        }
    }
    if (!kelimelerOku(o.value(u"kl"_s), &k->kelimeler)) return false;
    if (!gunlukBasligiOku(o.value(u"g"_s), &k->gunluk) || !bitirmelerOku(o.value(u"bt"_s), &k->bitirmeler)) return false;
    aylarOku(o.value(u"a"_s), &k->gunluk, &k->eksikParca);
    return listeOku(o.value(u"el"_s), &k->elle);
}

// Okunabilen sürüm aralığı: 1…SURUM.
bool surumOkunur(int surum) { return surum >= 1 && surum <= EslemeKaydi::SURUM; }

QJsonObject tasinanYaz(const QHash<QString, QMap<QString, QString>>& t)
{
    QJsonObject o;
    for (auto it = t.cbegin(); it != t.cend(); ++it) {
        QJsonObject b;
        for (auto x = it->cbegin(); x != it->cend(); ++x) b.insert(x.key(), x.value());
        o.insert(it.key(), b);
    }
    return o;
}

}  // namespace

EslemeKaydi EslemeKaydi::coz(const QString& json)
{
    EslemeKaydi k;
    if (json.trimmed().isEmpty()) return k;
    QJsonParseError hata{};
    const QJsonDocument d = QJsonDocument::fromJson(json.toUtf8(), &hata);
    EslemeKaydi bos;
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
    if (!surumOkunur(surum) || !anytype::coz(d.object(), &k)) {
        bos.bozuk = true;
        return bos;
    }
    return k;
}

namespace {

QJsonObject notYaz(const EslemeKaydi::Not& n)
{
    QJsonObject o{{u"b"_s, diziye(n.bloklar)}, {u"z"_s, n.ozet}, {u"t"_s, double(n.zaman)}, {u"h"_s, n.hlc}};
    if (!n.duzOzet.isEmpty()) o.insert(u"d"_s, n.duzOzet);
    if (!n.komsu.isEmpty()) o.insert(u"k"_s, diziye(n.komsu));
    if (!n.serbest.isEmpty()) o.insert(u"a"_s, diziye(n.serbest));
    if (!n.ote.isEmpty()) o.insert(u"kk"_s, diziye(n.ote));
    if (!n.kendi.isEmpty()) {
        const QSet<QString> kendi(n.kendi.begin(), n.kendi.end());
        QString w;
        for (const QString& id : n.bloklar) w += kendi.contains(id) ? u'1' : u'0';
        o.insert(u"w"_s, w);
    }
    if (!n.surum.isEmpty()) {
        QJsonObject v;
        for (auto it = n.surum.cbegin(); it != n.surum.cend(); ++it) v.insert(it.key(), it.value());
        o.insert(u"v"_s, v);
    }
    if (!n.zemin.isEmpty()) {
        QJsonObject zm;
        for (auto it = n.zemin.cbegin(); it != n.zemin.cend(); ++it) zm.insert(it.key(), it.value());
        o.insert(u"zm"_s, zm);
    }
    return o;
}

QJsonObject yerImleriYaz(const EslemeKaydi::YerImleri& y)
{
    const QStringList sira{y.baslik, y.liste};
    return QJsonObject{{u"b"_s, y.baslik}, {u"l"_s, y.liste},
        {u"u"_s, ozetDizisi(sira, y.uretimOzet, EslemeKaydi::URETIM_OZETI)},
        {u"o"_s, ozetDizisi(sira, y.metinOzet, EslemeKaydi::METIN_OZETI)}};
}

QString sikiJson(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// Parça numarası (1…PARCA_SAYISI-1): anahtarın özetinden (belirleyici; qHash süreç başına tohumlanır).
int parcaNo(const QString& anahtar)
{
    const quint32 h = ozet(anahtar, 8).toUInt(nullptr, 16);
    return int(h % quint32(EslemeKaydi::PARCA_SAYISI - 1)) + 1;
}

// Bölüm anahtarının başlangıç ucu ("3.120-5.0" → "3.120", "u2-4" → "u2").
QString baslangicUcu(const QString& k)
{
    const qsizetype t = k.indexOf(u'-');
    return t > 0 ? k.left(t) : k;
}

// Başlangıca göre sıra: (bölüm, ofset); okunmadı satırı bölümün başı. Çözülemeyen sona.
std::pair<qint64, qint64> baslangicSirasi(const QString& k)
{
    const QString b = baslangicUcu(k);
    if (b.startsWith(u'u')) {
        bool ok = false;
        const qint64 n = b.mid(1).toLongLong(&ok);
        return ok ? std::pair<qint64, qint64>{n, -1} : std::pair<qint64, qint64>{LLONG_MAX, 0};
    }
    const qsizetype n = b.indexOf(u'.');
    bool a = false, z = false;
    const qint64 x = b.left(n).toLongLong(&a), y = b.mid(n + 1).toLongLong(&z);
    return a && z && n > 0 ? std::pair<qint64, qint64>{x, y} : std::pair<qint64, qint64>{LLONG_MAX, 0};
}

}  // namespace

QString EslemeKaydi::parcaAnahtari(int i)
{
    return i == 0 ? u"okur_esleme"_s : u"okur_esleme_%1"_s.arg(i);
}

QMap<QString, QString> EslemeKaydi::parcalar() const
{
    QList<QJsonArray> b(PARCA_SAYISI);
    QList<QJsonObject> n(PARCA_SAYISI), kn(PARCA_SAYISI), a(PARCA_SAYISI);
    for (const Bolum& x : bolumler) b[parcaNo(baslangicUcu(x.k))].append(bolumYaz(x));
    for (auto it = notlar.cbegin(); it != notlar.cend(); ++it) n[parcaNo(it.key())].insert(it.key(), notYaz(*it));
    // Kelime bağlantıları anahtar özetiyle (Ruling A2-26): yeni bağlantı yalnız kendi parçasını yazdırır.
    for (auto it = kelimeler.nesneler.cbegin(); it != kelimeler.nesneler.cend(); ++it)
        kn[parcaNo(it.key())].insert(it.key(), it.value());
    // Günlük ayı "g:<yyyy-MM>"nin özetiyle (Ek §6): bugün okununca yalnız o ayın parçası yeniden yazılır.
    for (auto it = gunluk.aylar.cbegin(); it != gunluk.aylar.cend(); ++it)
        a[parcaNo(u"g:"_s + it.key())].insert(it.key(), ayYaz(*it));
    // Okunamayan ay girdisi aynen, anahtarının parçasına (A3-8).
    for (auto it = gunluk.okunamayan.cbegin(); it != gunluk.okunamayan.cend(); ++it)
        a[parcaNo(u"g:"_s + it.key())].insert(it.key(), it.value());
    QJsonObject bas{{u"s"_s, gerekliSurum()}, {u"q"_s, PARCA_SAYISI}, {u"y"_s, yerImleriYaz(yerImleri)}, {u"p"_s, ozellikler}};
    if (!tasinan.isEmpty()) bas.insert(u"ta"_s, tasinanYaz(tasinan));
    if (!kelimeler.baslik.isEmpty() || !kelimeler.liste.isEmpty()) bas.insert(u"kl"_s, kelimelerYaz(kelimeler, false));
    if (!gunluk.baslik.isEmpty()) bas.insert(u"g"_s, gunlukBasligiYaz(gunluk));
    if (!bitirmeler.isEmpty()) bas.insert(u"bt"_s, bitirmelerYaz(bitirmeler));
    if (!eski.isEmpty()) {
        QJsonArray e;
        for (const Bolum& x : eski) e.append(bolumYaz(x));
        bas.insert(u"e"_s, e);
    }
    if (!elle.isEmpty()) bas.insert(u"el"_s, diziye(elle));
    QMap<QString, QString> m;
    QJsonArray dolu;
    for (int i = 1; i < PARCA_SAYISI; ++i) {
        const bool bos = b[i].isEmpty() && n[i].isEmpty() && kn[i].isEmpty() && a[i].isEmpty();
        if (!bos) dolu.append(i);
        QJsonObject p{{u"b"_s, b[i]}, {u"n"_s, n[i]}};
        if (!kn[i].isEmpty()) p.insert(u"kn"_s, kn[i]);
        if (!a[i].isEmpty()) p.insert(u"a"_s, a[i]);
        m.insert(parcaAnahtari(i), bos ? QString() : sikiJson(p));
    }
    bas.insert(u"d"_s, dolu);
    m.insert(parcaAnahtari(0), sikiJson(bas));
    return m;
}

EslemeKaydi EslemeKaydi::parcalardan(const QJsonObject& ozellikler)
{
    EslemeKaydi bos;
    const QString basMetni = ozellikler.value(parcaAnahtari(0)).toString();
    bool parcaVar = false;
    for (int i = 1; i < PARCA_SAYISI; ++i) parcaVar = parcaVar || !ozellikler.value(parcaAnahtari(i)).toString().isEmpty();
    if (basMetni.trimmed().isEmpty()) {
        bos.bozuk = parcaVar;   // başsız parça: yarım ya da yabancı
        return bos;
    }
    const QJsonDocument d = QJsonDocument::fromJson(basMetni.toUtf8());
    if (!d.isObject()) {
        bos.bozuk = true;
        return bos;
    }
    QJsonObject tum = d.object();
    const QJsonValue s = tum.value(u"s"_s);
    const int surum = s.isDouble() && s.toDouble() == double(s.toInt()) ? s.toInt() : -1;
    if (surum > SURUM) {
        bos.yeniSurum = true;
        return bos;
    }
    if (!surumOkunur(surum) || tum.value(u"q"_s).toInt() != PARCA_SAYISI) {
        bos.bozuk = true;
        return bos;
    }
    QJsonArray dolu;
    for (int i = 1; i < PARCA_SAYISI; ++i)
        if (!ozellikler.value(parcaAnahtari(i)).toString().isEmpty()) dolu.append(i);
    const bool eksikParca = tum.value(u"d"_s) != QJsonValue(dolu);
    // Parçaları tek nesnede birleştir; bölümler başlangıç sırasına.
    QList<QJsonValue> b;
    QJsonObject n, kn, aylar;
    bool ayEksik = false;   // nesne olmayan "a": o parçanın ayları bilinmez, kayıt eksik parçalı (bozulmaz; C7)
    for (int i = 1; i < PARCA_SAYISI; ++i) {
        const QString m = ozellikler.value(parcaAnahtari(i)).toString();
        if (m.isEmpty()) continue;
        const QJsonDocument pd = QJsonDocument::fromJson(m.toUtf8());
        const QJsonObject po = pd.object();
        const QJsonValue pkn = po.value(u"kn"_s);
        if (!pd.isObject() || !po.value(u"b"_s).isArray() || !po.value(u"n"_s).isObject()
            || !(pkn.isUndefined() || pkn.isObject())) {
            bos.bozuk = true;
            return bos;
        }
        for (const QJsonValue& v : po.value(u"b"_s).toArray()) b << v;
        const QJsonObject pn = po.value(u"n"_s).toObject();
        for (auto it = pn.begin(); it != pn.end(); ++it) n.insert(it.key(), it.value());
        const QJsonObject pk = pkn.toObject();
        for (auto it = pk.begin(); it != pk.end(); ++it) kn.insert(it.key(), it.value());
        const QJsonValue pa = po.value(u"a"_s);
        if (pa.isObject()) {
            const QJsonObject ao = pa.toObject();
            for (auto it = ao.begin(); it != ao.end(); ++it) aylar.insert(it.key(), it.value());
        } else if (!pa.isUndefined()) {
            ayEksik = true;
        }
    }
    // Kelime bağlantıları tek JSON biçimindeki yerine (kl.n). A2-26 öncesi biçimde baş parçada duranlar da okunur (ilk
    // yazım parçalara taşır); ikisinde birden olan anahtarda parçadaki geçerli.
    if (!kn.isEmpty() && (tum.value(u"kl"_s).isUndefined() || tum.value(u"kl"_s).isObject())) {
        QJsonObject kl = tum.value(u"kl"_s).toObject();
        if (kl.value(u"n"_s).isUndefined() || kl.value(u"n"_s).isObject()) {
            QJsonObject hepsi = kl.value(u"n"_s).toObject();
            for (auto it = kn.begin(); it != kn.end(); ++it) hepsi.insert(it.key(), it.value());
            kl.insert(u"n"_s, hepsi);
            tum.insert(u"kl"_s, kl);
        }
    }
    std::stable_sort(b.begin(), b.end(), [](const QJsonValue& x, const QJsonValue& y) {
        const QString a = x.toObject().value(u"k"_s).toString(), c = y.toObject().value(u"k"_s).toString();
        return std::pair(baslangicSirasi(a), a) < std::pair(baslangicSirasi(c), c);
    });
    QJsonArray ba;
    for (const QJsonValue& v : b) ba.append(v);
    tum.insert(u"b"_s, ba);
    tum.insert(u"n"_s, n);
    if (aylar.isEmpty()) tum.remove(u"a"_s);
    else tum.insert(u"a"_s, aylar);
    EslemeKaydi k;
    if (!anytype::coz(tum, &k)) {
        bos.bozuk = true;
        return bos;
    }
    k.eksikParca = k.eksikParca || ayEksik || eksikParca;
    k.okunanSurum = surum;
    return k;
}

QString EslemeKaydi::parcalarMetni(const QJsonObject& ozellikler)
{
    QJsonObject o;
    for (int i = 0; i < PARCA_SAYISI; ++i)
        if (ozellikler.contains(parcaAnahtari(i))) o.insert(parcaAnahtari(i), ozellikler.value(parcaAnahtari(i)));
    return sikiJson(o);
}

QSet<QString> EslemeKaydi::kimlikler() const
{
    QSet<QString> s{yerImleri.baslik, yerImleri.liste};
    for (const auto* l : {&bolumler, &eski})
        for (const auto& b : *l) {
            s.insert(b.toggle);
            for (const QString& m : b.metin) s.insert(m);
        }
    for (const auto& n : notlar)
        for (const QString& id : n.bloklar) s.insert(id);
    s.insert(kelimeler.baslik);
    for (const QString& id : kelimeler.liste) s.insert(id);
    gunlukBloklari(gunluk, &s);
    s.remove(QString());
    return s;
}

QJsonObject EslemeKaydi::degisenParcalar(const QJsonObject& mevcut) const
{
    QJsonObject set;
    const QMap<QString, QString> p = parcalar();
    for (auto it = p.cbegin(); it != p.cend(); ++it)
        if (mevcut.value(it.key()).toString() != it.value()) set.insert(it.key(), it.value());
    return set;
}

QString EslemeKaydi::yaz() const
{
    QJsonObject o;
    o.insert(u"s"_s, gerekliSurum());
    const QStringList yerSira{yerImleri.baslik, yerImleri.liste};
    o.insert(u"y"_s,
        QJsonObject{{u"b"_s, yerImleri.baslik}, {u"l"_s, yerImleri.liste},
            {u"u"_s, ozetDizisi(yerSira, yerImleri.uretimOzet, URETIM_OZETI)},
            {u"o"_s, ozetDizisi(yerSira, yerImleri.metinOzet, METIN_OZETI)}});
    QJsonArray b;
    for (const Bolum& x : bolumler) b.append(bolumYaz(x));
    o.insert(u"b"_s, b);
    if (!eski.isEmpty()) {
        QJsonArray e;
        for (const Bolum& x : eski) e.append(bolumYaz(x));
        o.insert(u"e"_s, e);
    }
    QJsonObject n;
    for (auto it = notlar.cbegin(); it != notlar.cend(); ++it)
        n.insert(it.key(), notYaz(*it));
    o.insert(u"n"_s, n);
    o.insert(u"p"_s, ozellikler);
    if (!elle.isEmpty()) o.insert(u"el"_s, diziye(elle));
    if (!tasinan.isEmpty()) o.insert(u"ta"_s, tasinanYaz(tasinan));
    if (!kelimeler.bos()) o.insert(u"kl"_s, kelimelerYaz(kelimeler, true));
    if (!gunluk.baslik.isEmpty()) o.insert(u"g"_s, gunlukBasligiYaz(gunluk));
    if (!bitirmeler.isEmpty()) o.insert(u"bt"_s, bitirmelerYaz(bitirmeler));
    if (!gunluk.aylar.isEmpty() || !gunluk.okunamayan.isEmpty()) {
        QJsonObject a;
        for (auto it = gunluk.aylar.cbegin(); it != gunluk.aylar.cend(); ++it) a.insert(it.key(), ayYaz(*it));
        for (auto it = gunluk.okunamayan.cbegin(); it != gunluk.okunamayan.cend(); ++it) a.insert(it.key(), it.value());
        o.insert(u"a"_s, a);
    }
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

int EslemeKaydi::gerekliSurum() const
{
    if (!gunluk.baslik.isEmpty() || !gunluk.aylar.isEmpty() || !gunluk.okunamayan.isEmpty() || !bitirmeler.isEmpty()) return 3;
    return tasinan.isEmpty() && kelimeler.bos() ? 1 : 2;
}

GunlukKatkilari EslemeKaydi::katkilar() const
{
    GunlukKatkilari g;
    for (auto ay = gunluk.aylar.cbegin(); ay != gunluk.aylar.cend(); ++ay)
        for (auto gun = ay->katkilar.cbegin(); gun != ay->katkilar.cend(); ++gun)
            if (!gun->isEmpty()) g.insert(ay.key() + u'-' + gun.key(), *gun);
    return g;
}

TasimaGirdisi EslemeKaydi::tasimaGirdisi() const
{
    TasimaGirdisi g;
    g.okurBloklari = {yerImleri.baslik, yerImleri.liste};
    for (const auto* l : {&bolumler, &eski})
        for (const auto& b : *l) {
            g.okurBloklari.insert(b.toggle);
            for (const QString& m : b.metin) g.okurBloklari.insert(m);
        }
    g.okurBloklari.insert(kelimeler.baslik);
    for (const QString& id : kelimeler.liste) g.okurBloklari.insert(id);
    gunlukBloklari(gunluk, &g.okurBloklari);   // C6: fazlanın 📖'sı kalana kullanıcı bloğu diye kopyalanmasın
    g.okurBloklari.remove(QString());
    for (auto it = notlar.cbegin(); it != notlar.cend(); ++it) g.notlar.insert(it.key(), it.value());
    g.tasinan = tasinan;
    g.bozuk = bozuk;
    g.eksikParca = eksikParca;
    g.yeniSurum = yeniSurum;
    return g;
}

}  // namespace kelam::anytype
