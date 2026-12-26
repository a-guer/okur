#include "cekirdek/anytype/LugatKoleksiyonu.h"

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSet>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <exception>
#include <optional>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {
Q_LOGGING_CATEGORY(lcLugat, "kelam.anytype.lugat")

const QString OP = u"op"_s;
const QString SET = u"set"_s;
const QString VIEW = u"view"_s;
const QString COLUMNS = u"columns"_s;
const QString HIDDEN = u"hidden"_s;

QString kodla(const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }
QString yol(const QString& alan, const QString& ek) { return u"/v2/spaces/"_s + kodla(alan) + ek; }

// Nesne yok (kalıcı silinmiş ya da hiç olmamış): bilinen bir yanıt; geçici hatadan ayrılır (o zaman hiçbir şey açılmaz).
bool yok(const QString& hata) { return hata.contains(u"HTTP 404"_s) || hata.contains(u"HTTP 410"_s); }

std::optional<QString> durumOku(const Depo& depo, const QString& a)
{
    try {
        return depo.durum(a);
    } catch (const std::exception& e) {
        qCWarning(lcLugat) << "Durum okunamadı:" << a << e.what();
        return std::nullopt;
    }
}

void durumYaz(Depo& depo, const QString& a, const QString& d)
{
    try {
        if (d.isEmpty()) {
            if (depo.durum(a)) depo.durumSil(a);
        } else if (depo.durum(a) != d) {
            depo.durumYaz(a, d);
        }
    } catch (const std::exception& e) {
        qCWarning(lcLugat) << "Durum yazılamadı:" << a << e.what();
    }
}

QString jsonMetni(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// Okuma yanıtının gövdesi ve etag'i (etag zarfta ya da gövdede).
struct Okunus {
    QJsonObject govde;
    QString etag;
};
std::optional<Okunus> oku(AnytypeIstemcisi& istemci, const QString& alan, const QString& nesne, QString* hata)
{
    const auto o = istemci.nesneOku(alan, nesne, hata);
    if (!o) return std::nullopt;
    Okunus s{nesneGovdesi(*o), {}};
    s.etag = o->value(u"etag"_s).toString(s.govde.value(u"etag"_s).toString());
    return s;
}

// A2-16: yazım izni (verilmişse) kapalıysa false ve hata IZINSIZ.
bool izinVar(const LugatKoleksiyonu::YazimIzni& izin, QString* hata)
{
    if (!izin || izin()) return true;
    if (hata) *hata = LugatKoleksiyonu::IZINSIZ;
    return false;
}

bool gonder(AnytypeIstemcisi& istemci, const QString& alan, const QString& nesne, const QJsonArray& islemler, QString* hata,
    const LugatKoleksiyonu::YazimIzni& izin)
{
    for (qsizetype i = 0; i < islemler.size(); i += LugatKoleksiyonu::PATCH_ISLEMI) {
        if (!izinVar(izin, hata)) return false;
        QJsonArray parca;
        for (qsizetype j = i; j < std::min(islemler.size(), i + LugatKoleksiyonu::PATCH_ISLEMI); ++j) parca << islemler[j];
        if (!istemci.yamala(alan, nesne, parca, hata)) return false;
    }
    return true;
}

// Görünüm kimliklerini durum anahtarlarına (kurulumdan sonra kullanıcı sildiyse anahtar da silinir).
void gorunumleriSakla(Depo& depo, const QJsonObject& koleksiyon, const QString& tdv = {})
{
    QString kelimelerim, tdvKimligi = tdv;
    for (const QJsonValue& v : LugatKoleksiyonu::gorunumler(koleksiyon)) {
        const QJsonObject g = v.toObject();
        const QString id = g.value(u"id"_s).toString();
        if (id == LugatKoleksiyonu::VARSAYILAN_GORUNUM) kelimelerim = id;
        else if (tdvKimligi.isEmpty() && g.value(u"name"_s).toString() == LugatKoleksiyonu::TDV_LISTESI) tdvKimligi = id;
    }
    durumYaz(depo, LugatKoleksiyonu::DURUM_KELIMELERIM, kelimelerim);
    durumYaz(depo, LugatKoleksiyonu::DURUM_TDV, tdvKimligi);
}

// Görünümün süzgeç ve sıralarının karşılaştırılabilir biçimi (sunucunun verdiği kimlikler ve ek alanlar dışında).
QString suzgecler(const QJsonObject& g)
{
    QStringList l;
    for (const QJsonValue& v : g.value(u"filters"_s).toArray()) {
        const QJsonObject f = v.toObject();
        const QString kosul = f.value(u"condition"_s).toString(u"equal"_s);
        l << f.value(u"property"_s).toString() + u'|' + kosul + u'|'
                + QString::fromUtf8(QJsonDocument(QJsonArray{f.value(u"value"_s)}).toJson(QJsonDocument::Compact));
    }
    return l.join(u';');
}
QString siralar(const QJsonObject& g)
{
    QStringList l;
    for (const QJsonValue& v : g.value(u"sorts"_s).toArray()) {
        const QJsonObject s = v.toObject();
        l << s.value(u"property"_s).toString() + u'|' + s.value(u"direction"_s).toString(u"asc"_s);
    }
    return l.join(u';');
}
// `POST …/collections`'ın açtığı hâlinde: "All", süzgeçsiz, ada göre artan ya da sırasız.
bool elDegmemis(const QJsonObject& g)
{
    const QString s = siralar(g);
    return g.value(u"name"_s).toString() == u"All"_s && suzgecler(g).isEmpty() && (s.isEmpty() || s == u"name|asc"_s);
}
const QString OKUR_SIRASI = LugatKoleksiyonu::SON_BAKIS + u"|desc"_s;
bool kurulumdakiKelimelerim(const QJsonObject& g)
{
    return g.value(u"name"_s).toString() == LugatKoleksiyonu::KELIMELERIM && suzgecler(g).isEmpty() && siralar(g) == OKUR_SIRASI;
}
bool kurulumdakiTdv(const QJsonObject& g)
{
    return g.value(u"name"_s).toString() == LugatKoleksiyonu::TDV_LISTESI
        && suzgecler(g) == LugatKoleksiyonu::TDV_OZELLIGI + u"|equal|[true]"_s && siralar(g) == OKUR_SIRASI;
}
// A2-18: "Lügat oluşturuluyor" işareti. z = 0: eski biçim (yalnız anahtar).
struct Isaret {
    QString anahtar;
    qint64 z = 0;
};
Isaret olusturmaIsareti(const Depo& depo)
{
    const QString d = durumOku(depo, LugatKoleksiyonu::DURUM_OLUSTURMA).value_or(QString());
    if (d.isEmpty()) return {};
    const QJsonObject o = QJsonDocument::fromJson(d.toUtf8()).object();
    if (o.isEmpty()) return {d, 0};
    return {o.value(u"k"_s).toString(), qint64(o.value(u"z"_s).toDouble())};
}

// A2-18: işaretten sonra açılmış, adı "Lügat", okur_lugat'sız, arşivde olmayan koleksiyonlar (oluşturma yanıtı kayboldu,
// motor yeniden başladı). nullopt: arama ya da okuma düştü.
std::optional<QStringList> oksuzLugatlar(AnytypeIstemcisi& istemci, const QString& alan, qint64 z, QString* hata)
{
    QString h;
    const QJsonArray satirlar = istemci.ara(alan, u"collection"_s, {}, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return std::nullopt;
    }
    QStringList l;
    for (const QJsonValue& v : satirlar) {
        const QJsonObject satir = v.toObject();
        const QString id = satir.value(u"id"_s).toString();
        if (id.isEmpty() || satir.value(u"name"_s).toString() != LugatKoleksiyonu::AD) continue;
        const auto disinda = [z](qint64 t) {
            return t < z - LugatKoleksiyonu::OKSUZ_PAYI_MS || t > z + LugatKoleksiyonu::OKSUZ_TAVANI_MS;
        };
        if (const auto t = tarihOzelligi(satir, u"created_date"_s); t && disinda(*t)) continue;
        h.clear();
        const auto o = oku(istemci, alan, id, &h);
        if (!o) {
            if (yok(h)) continue;
            if (hata) *hata = h;
            return std::nullopt;
        }
        const auto t = tarihOzelligi(o->govde, u"created_date"_s);
        if (!t || disinda(*t) || arsivde(o->govde)
            || o->govde.value(u"properties"_s).toObject().value(LugatKoleksiyonu::OZELLIK).toBool())
            continue;
        l << id;
    }
    return l;
}
}  // namespace

const QStringList& LugatKoleksiyonu::sutunlar()
{
    static const QStringList l{u"name"_s, u"okur_tdv_listesi"_s, u"okur_favori"_s, u"okur_ilk_bakis"_s, u"okur_son_bakis"_s,
        u"okur_bakis_sayisi"_s};
    return l;
}

QJsonArray LugatKoleksiyonu::kurulumIslemleri(const QJsonObject& gorunum, bool lugatIsareti, int* tdvIslemi)
{
    const QString id = gorunum.value(u"id"_s).toString();
    QJsonObject gizle;
    for (const QJsonValue& v : gorunum.value(COLUMNS).toArray()) {
        const QJsonObject s = v.toObject();
        const QString p = s.value(u"property"_s).toString();
        if (!s.value(HIDDEN).toBool() && !p.isEmpty() && !sutunlar().contains(p)) gizle.insert(p, QJsonObject{{HIDDEN, true}});
    }
    QJsonObject ilk{{OP, u"update_view"_s}, {VIEW, id}};
    // m7: kullanıcı görünümü kurulumdan önce değiştirdiyse (yarıda kalan oluşturma) adı, süzgeci ve sırası ezilmez.
    if (elDegmemis(gorunum))
        ilk.insert(SET, QJsonObject{{u"name"_s, KELIMELERIM}, {u"filters"_s, QJsonArray()},
                            {u"sorts"_s, QJsonArray{QJsonObject{{u"property"_s, SON_BAKIS}, {u"direction"_s, u"desc"_s}}}}});
    if (!gizle.isEmpty()) ilk.insert(COLUMNS, gizle);
    QJsonArray l;
    if (ilk.contains(SET) || ilk.contains(COLUMNS)) l << ilk;
    // Sütun kanalı bir işlemin sütunlarını anahtar sırasıyla ekler: her sütun ayrı işlemde, istenen sırada sona eklenir (var olan
    // sütun yerinde görünür olur).
    for (const QString& s : sutunlar())
        l << QJsonObject{{OP, u"update_view"_s}, {VIEW, id}, {COLUMNS, QJsonObject{{s, QJsonObject{{HIDDEN, false}}}}}};
    if (tdvIslemi) *tdvIslemi = int(l.size());
    l << QJsonObject{{OP, u"insert_view"_s}, {u"name"_s, TDV_LISTESI}, {u"copy_from"_s, id},
        {SET, QJsonObject{{u"filters"_s,
                  QJsonArray{QJsonObject{{u"property"_s, TDV_OZELLIGI}, {u"condition"_s, u"equal"_s}, {u"value"_s, true}}}}}}};
    QJsonObject ozellikler{{KURULUM, 1}};
    if (lugatIsareti) ozellikler.insert(OZELLIK, true);
    l << QJsonObject{{OP, u"set_properties"_s}, {SET, ozellikler}};
    return l;
}

QJsonArray LugatKoleksiyonu::uyelikIslemleri(const QString& islem, const QStringList& nesneler)
{
    QJsonArray l;
    for (qsizetype i = 0; i < nesneler.size(); i += PARTI)
        l << QJsonObject{{OP, islem}, {u"items"_s, QJsonArray::fromStringList(nesneler.mid(i, PARTI))}};
    return l;
}

QStringList LugatKoleksiyonu::uyeler(const QJsonObject& koleksiyon)
{
    QStringList l;
    for (const QJsonValue& v : koleksiyon.value(u"collection_items"_s).toArray())
        if (!v.toString().isEmpty()) l << v.toString();
    return l;
}

QJsonArray LugatKoleksiyonu::gorunumler(const QJsonObject& koleksiyon)
{
    for (const QJsonValue& v : koleksiyon.value(u"blocks"_s).toArray()) {
        const QJsonObject b = v.toObject();
        if (b.value(u"type"_s).toString() == u"dataview"_s) return b.value(u"views"_s).toArray();
    }
    return {};
}

bool LugatKoleksiyonu::kurulu(const QJsonObject& koleksiyon)
{
    return koleksiyon.value(u"properties"_s).toObject().value(KURULUM).toDouble() >= 1;
}

QStringList LugatKoleksiyonu::kullaniciGorunumleri(const QJsonObject& koleksiyon)
{
    const bool k = kurulu(koleksiyon);
    bool tdvGoruldu = false;
    QStringList l;
    for (const QJsonValue& v : gorunumler(koleksiyon)) {
        const QJsonObject g = v.toObject();
        const QString id = g.value(u"id"_s).toString();
        if (id == VARSAYILAN_GORUNUM && (k ? kurulumdakiKelimelerim(g) : elDegmemis(g))) continue;
        if (k && !tdvGoruldu && id != VARSAYILAN_GORUNUM && kurulumdakiTdv(g)) {
            tdvGoruldu = true;
            continue;
        }
        l << id;
    }
    return l;
}

bool LugatKoleksiyonu::birlesimGerekli(const QString& engel, const QStringList& fazlalar, qint64 simdi)
{
    if (fazlalar.isEmpty()) return false;
    const QJsonObject o = QJsonDocument::fromJson(engel.toUtf8()).object();
    if (o.isEmpty()) return true;
    QSet<QString> f;
    for (const QJsonValue& v : o.value(u"f"_s).toArray()) f.insert(v.toString());
    const qint64 z = qint64(o.value(u"z"_s).toDouble());
    return f != QSet<QString>(fazlalar.cbegin(), fazlalar.cend()) || z <= 0 || simdi - z >= ENGEL_YENIDEN_MS;
}

QString LugatKoleksiyonu::hazirla(AnytypeIstemcisi& istemci, const QString& alan, Depo& depo, QStringList* fazlalar,
    QString* hata, const YazimIzni& izin, Hazirlik* sonuc)
{
    QStringList yerel;
    if (!fazlalar) fazlalar = &yerel;
    fazlalar->clear();
    Hazirlik yerelSonuc;
    if (!sonuc) sonuc = &yerelSonuc;
    *sonuc = Hazirlik::Hata;
    const auto izinsiz = [&] {
        *sonuc = Hazirlik::Izinsiz;
        if (hata) *hata = IZINSIZ;
        return QString();
    };
    // A2-15: Lügat kullanıcının arşivinde; yenisi açılmaz (kimlik saklanır: geri alınınca sürer).
    const auto arsivdeKal = [&](const QString& id) {
        durumYaz(depo, DURUM, id);
        durumYaz(depo, DURUM_ARSIVDE, u"1"_s);
        *sonuc = Hazirlik::Arsivde;
        if (hata) *hata = ARSIVDE_UYARISI;
        return QString();
    };
    QString h;
    // 1. Saklanan kimlik: arşivde değilse aday (arama dizini yeni koleksiyonu geç görebilir). Okunamıyorsa (geçici hata) hiçbir
    // şey açılmaz.
    const QString saklanan = durumOku(depo, DURUM).value_or(QString());
    std::optional<Okunus> saklananOkunus;
    bool saklananArsivde = false;
    if (!saklanan.isEmpty()) {
        saklananOkunus = oku(istemci, alan, saklanan, &h);
        if (!saklananOkunus && !yok(h)) {
            if (hata) *hata = h.isEmpty() ? u"Lügat okunamadı"_s : h;
            return {};
        }
        if (saklananOkunus && arsivde(saklananOkunus->govde)) {
            saklananArsivde = true;
            saklananOkunus.reset();
        }
    }
    // Arama türsüzdür: okur_lugat koleksiyon türünde tanımlı değildir, tür kapsamlı süzgeç onu tanımaz.
    h.clear();
    const QJsonArray bulunan = istemci.ara(alan, {}, OZELLIK + u" = true"_s, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return {};
    }
    QJsonArray adaylar;
    QSet<QString> gorulen;
    for (const QJsonValue& v : bulunan) {
        const QJsonObject o = v.toObject();
        const QString id = o.value(u"id"_s).toString();
        const QString tur = o.value(u"type"_s).toString();
        if (id.isEmpty() || (!tur.isEmpty() && tur != u"collection"_s) || gorulen.contains(id)) continue;
        if (saklananArsivde && id == saklanan) continue;   // arama dizini az önceki arşivi henüz görmedi
        gorulen.insert(id);
        adaylar << o;
    }
    if (saklananOkunus && !gorulen.contains(saklanan)) adaylar << QJsonObject{{u"id"_s, saklanan}};
    // A2-18: oluşturma yarıda kaldı (işaret var): önce öksüz koleksiyon aranır; bulunursa işaretlenip aday olur (birden çok aday
    // olursa en eskisi kalır, öbürleri cift_birlestir:lugat ile birleşir).
    if (const Isaret isaret = olusturmaIsareti(depo); isaret.z > 0) {
        QString oh;
        const auto oksuzler = oksuzLugatlar(istemci, alan, isaret.z, &oh);
        if (!oksuzler) {
            qCWarning(lcLugat) << "Öksüz Lügat aranamadı (anahtarla yeniden denenecek):" << AnytypeIstemcisi::gunlukHatasi(oh);
        } else if (!oksuzler->isEmpty()) {
            for (const QString& id : *oksuzler) {
                if (!izinVar(izin, nullptr)) return izinsiz();
                h.clear();
                if (!istemci.yamala(alan, id,
                        QJsonArray{QJsonObject{{OP, u"set_properties"_s}, {SET, QJsonObject{{OZELLIK, true}}}}}, &h)) {
                    if (hata) *hata = h;
                    return {};
                }
                if (!gorulen.contains(id)) {
                    gorulen.insert(id);
                    adaylar << QJsonObject{{u"id"_s, id}};
                }
            }
            durumYaz(depo, DURUM_OLUSTURMA, {});
        } else if (QDateTime::currentMSecsSinceEpoch() - isaret.z > OKSUZ_TAVANI_MS) {
            durumYaz(depo, DURUM_OLUSTURMA, {});   // m-1: bayat işaret; bundan sonra açılan "Lügat" Okur'un olamaz
        }
    }
    QString lugat;
    std::optional<Okunus> okunus;
    if (adaylar.size() > 1) {
        const auto secim = CiftBirlestirici::secOkuyarak(istemci, alan, adaylar, hata);
        if (!secim) return {};
        lugat = secim->kalan;
        *fazlalar = secim->fazlalar;
    } else if (adaylar.size() == 1) {
        lugat = adaylar[0].toObject().value(u"id"_s).toString();
    } else if (saklananArsivde) {
        return arsivdeKal(saklanan);
    } else {
        // Saklanan yok ya da kalıcı silinmiş: arşivdeki Lügat ayrıca aranır (yeni cihaz; arama arşivlileri varsayılan dışlar,
        // süzgeç is_archived'ı anınca dışlamaz). Bu arama düşerse (motor anahtarı tanımadı) eski davranış: açılır.
        if (saklanan.isEmpty()) {
            QString ah;
            const QJsonArray arsivli = istemci.ara(alan, {}, OZELLIK + u" = true AND is_archived = true"_s, &ah);
            if (AnytypeIstemcisi::yuklenmeHatasi(ah)) {   // eksik liste "yok" demek değildir
                if (hata) *hata = ah;
                return {};
            }
            if (!ah.isEmpty()) qCWarning(lcLugat) << "Arşivdeki Lügat aranamadı:" << AnytypeIstemcisi::gunlukHatasi(ah);
            for (const QJsonValue& v : arsivli) {
                const QJsonObject o = v.toObject();
                const QString tur = o.value(u"type"_s).toString();
                if (!o.value(u"id"_s).toString().isEmpty() && (tur.isEmpty() || tur == u"collection"_s))
                    return arsivdeKal(o.value(u"id"_s).toString());
            }
        }
        // 2. Hiç yok: açılır, kimlik hemen saklanır (işaret konmadan kesilirse sonraki hazırlık saklanandan tanır). I3: yanıt
        // kaybolursa yeniden denemede aynı Idempotency-Key gider (motor aynı koleksiyonu döndürür).
        if (!izinVar(izin, nullptr)) return izinsiz();
        QString anahtar = olusturmaIsareti(depo).anahtar;
        if (anahtar.isEmpty()) {
            anahtar = u"okur-lugat:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
            const QString isaret = jsonMetni(
                QJsonObject{{u"k"_s, anahtar}, {u"z"_s, double(QDateTime::currentMSecsSinceEpoch())}});
            durumYaz(depo, DURUM_OLUSTURMA, isaret);
            if (durumOku(depo, DURUM_OLUSTURMA).value_or(QString()) != isaret) {
                if (hata) *hata = u"Lügat oluşturma anahtarı saklanamadı"_s;
                return {};
            }
        }
        h.clear();
        const auto y = istemci.istek("POST", yol(alan, u"/collections"_s), QJsonObject{{u"name"_s, AD}}, &h, {},
            {{"Idempotency-Key", anahtar.toLatin1()}});
        lugat = y ? y->value(u"id"_s).toString() : QString();
        if (lugat.isEmpty()) {
            if (hata) *hata = h.isEmpty() ? u"Lügat koleksiyonu açılamadı: yanıtta kimlik yok"_s : h;
            return {};
        }
        durumYaz(depo, DURUM, lugat);
        durumYaz(depo, DURUM_OLUSTURMA, {});
    }
    if (lugat == saklanan) okunus = saklananOkunus;
    if (!okunus) {
        h.clear();
        okunus = oku(istemci, alan, lugat, &h);
        if (!okunus) {
            if (hata) *hata = h.isEmpty() ? u"Lügat okunamadı"_s : h;
            return {};
        }
        if (arsivde(okunus->govde)) {   // arama dizini az önce arşivlenen koleksiyonu hâlâ gösteriyor: sonra yeniden
            if (hata) *hata = u"arama arşivdeki Lügat'ı gösterdi"_s;
            return {};
        }
    }
    if (lugat != saklanan) {
        durumYaz(depo, DURUM, lugat);
        durumYaz(depo, DURUM_KELIMELERIM, {});
        durumYaz(depo, DURUM_TDV, {});
    }
    durumYaz(depo, DURUM_ARSIVDE, {});
    // 3. İşaret ve (K40) görünümler: kurulum tek PATCH'tir; yarıda kalırsa bir sonraki hazırlık baştan kurar.
    const QJsonObject ozellikler = okunus->govde.value(u"properties"_s).toObject();
    const bool isaretli = ozellikler.value(OZELLIK).toBool();
    if (!kurulu(okunus->govde)) {
        const QJsonArray g = gorunumler(okunus->govde);
        QJsonObject varsayilan = g.isEmpty() ? QJsonObject() : g.first().toObject();
        for (const QJsonValue& v : g)
            if (v.toObject().value(u"id"_s).toString() == VARSAYILAN_GORUNUM) varsayilan = v.toObject();
        if (varsayilan.value(u"id"_s).toString().isEmpty()) {
            if (hata) *hata = u"Lügat koleksiyonunun görünümü yok"_s;
            return {};
        }
        int tdvIslemi = -1;
        const QJsonArray islemler = kurulumIslemleri(varsayilan, !isaretli, &tdvIslemi);
        if (!izinVar(izin, nullptr)) return izinsiz();
        h.clear();
        const auto y = istemci.yamala(alan, lugat, islemler, &h);
        if (!y) {
            if (hata) *hata = h;
            return {};
        }
        // created_views: işlemin yük konumu → sunucunun verdiği görünüm kimliği.
        const QString tdv = y->value(u"created_views"_s).toObject().value(u"ops[%1]"_s.arg(tdvIslemi)).toString();
        durumYaz(depo, DURUM_KELIMELERIM, varsayilan.value(u"id"_s).toString());
        if (!tdv.isEmpty()) durumYaz(depo, DURUM_TDV, tdv);
        if (tdv.isEmpty() || varsayilan.value(u"id"_s).toString() != VARSAYILAN_GORUNUM) {
            // Yanıt kimlik taşımadı: görünümler okunarak (kimlikler tam biçimde) saklanır.
            if (const auto yeni = oku(istemci, alan, lugat, &h)) gorunumleriSakla(depo, yeni->govde);
        }
        *sonuc = Hazirlik::Hazir;
        return lugat;
    }
    if (!isaretli) {
        if (!izinVar(izin, nullptr)) return izinsiz();
        h.clear();
        if (!istemci.yamala(alan, lugat, QJsonArray{QJsonObject{{OP, u"set_properties"_s}, {SET, QJsonObject{{OZELLIK, true}}}}}, &h)) {
            if (hata) *hata = h;
            return {};
        }
    }
    // 4. Kurulu: görünüm kimlikleri okunuştan (kullanıcı sildiyse anahtarı da silinir). Okur görünümlere dokunmaz.
    gorunumleriSakla(depo, okunus->govde);
    *sonuc = Hazirlik::Hazir;
    return lugat;
}

bool LugatKoleksiyonu::ekle(AnytypeIstemcisi& istemci, const QString& alan, const QString& lugat, const QStringList& nesneler,
    QString* hata, const YazimIzni& izin)
{
    const auto o = oku(istemci, alan, lugat, hata);
    if (!o) return false;
    const QStringList u = uyeler(o->govde);
    QSet<QString> var(u.cbegin(), u.cend());
    QStringList eksik;
    for (const QString& n : nesneler)
        if (!n.isEmpty() && !var.contains(n)) {
            var.insert(n);
            eksik << n;
        }
    return eksik.isEmpty() || gonder(istemci, alan, lugat, uyelikIslemleri(u"add_items"_s, eksik), hata, izin);
}

bool LugatKoleksiyonu::cikar(AnytypeIstemcisi& istemci, const QString& alan, const QString& lugat, const QStringList& nesneler,
    QString* hata, const YazimIzni& izin)
{
    const auto o = oku(istemci, alan, lugat, hata);
    if (!o) return false;
    const QStringList u = uyeler(o->govde);
    QSet<QString> var(u.cbegin(), u.cend());
    QStringList cikacak;
    for (const QString& n : nesneler)
        if (var.remove(n)) cikacak << n;
    return cikacak.isEmpty() || gonder(istemci, alan, lugat, uyelikIslemleri(u"remove_items"_s, cikacak), hata, izin);
}

namespace {
// I6: `adaylar`dan arşivde ya da kalıcı silinmiş olanlar (okunarak). nullopt: biri okunamadı (geçici hata).
std::optional<QSet<QString>> gidenler(AnytypeIstemcisi& istemci, const QString& alan, const QStringList& adaylar, QString* hata)
{
    QSet<QString> l;
    for (const QString& n : adaylar) {
        QString h;
        const auto o = oku(istemci, alan, n, &h);
        if (!o && !yok(h)) {
            if (hata) *hata = h.isEmpty() ? u"Lügat üyesi okunamadı"_s : h;
            return std::nullopt;
        }
        if (!o || arsivde(o->govde)) l.insert(n);
    }
    return l;
}
}  // namespace

bool LugatKoleksiyonu::birlestir(AnytypeIstemcisi& istemci, const QString& alan, const QString& kalan, const QStringList& fazlalar,
    Depo& depo, Sonuc* sonuc, QString* hata, const YazimIzni& izin)
{
    Sonuc yerel;
    if (!sonuc) sonuc = &yerel;
    *sonuc = {};
    for (const QString& f : fazlalar) {
        if (f.isEmpty() || f == kalan) continue;
        QString h;
        const auto once = oku(istemci, alan, f, &h);
        if (!once) {
            if (yok(h)) continue;   // kalıcı silinmiş: birleştirilecek bir şey yok
            if (hata) *hata = h;
            return false;
        }
        if (arsivde(once->govde)) {
            sonuc->arsivlenen << f;
            continue;
        }
        // Üyeler kalana; kalan geri okunup doğrulanır (kullanıcı görünümlü fazlanın üyeleri de geçer: kalan eksiksiz olsun).
        const QStringList u = uyeler(once->govde);
        h.clear();
        if (!ekle(istemci, alan, kalan, u, &h, izin)) {
            // I6: motor arşivdeki/silinmiş kimliği reddetti (400; PATCH atomik: o parça eklenmedi): onlar ayıklanıp yeniden.
            if (!h.contains(u": HTTP 400"_s)) {
                if (hata) *hata = h;
                return false;
            }
            const auto k0 = oku(istemci, alan, kalan, &h);
            if (!k0) {
                if (hata) *hata = h;
                return false;
            }
            const QStringList ku0 = uyeler(k0->govde);
            const QSet<QString> var(ku0.cbegin(), ku0.cend());
            QStringList eksik;
            for (const QString& n : u)
                if (!var.contains(n)) eksik << n;
            const auto giden = gidenler(istemci, alan, eksik, hata);
            if (!giden) return false;
            QStringList kalanlar;
            for (const QString& n : u)
                if (!giden->contains(n)) kalanlar << n;
            if (!ekle(istemci, alan, kalan, kalanlar, hata, izin)) return false;
        }
        const auto k = oku(istemci, alan, kalan, &h);
        if (!k) {
            if (hata) *hata = h;
            return false;
        }
        const QStringList ku = uyeler(k->govde);
        const QSet<QString> kalanUyeler(ku.cbegin(), ku.cend());
        QStringList gecmeyen;
        for (const QString& n : u)
            if (!kalanUyeler.contains(n)) gecmeyen << n;
        if (!gecmeyen.isEmpty()) {
            // I6: arşivdeki ya da kalıcı silinmiş üye geçmeyebilir (motor sessizce atar); onlar sayılmaz.
            const auto giden = gidenler(istemci, alan, gecmeyen, hata);
            if (!giden) return false;
            if (giden->size() != gecmeyen.size()) {
                if (hata) *hata = u"Lügat üyeleri kalan koleksiyona geçmedi"_s;
                return false;
            }
        }
        if (!kullaniciGorunumleri(once->govde).isEmpty()) {
            sonuc->engelli << f;
            continue;
        }
        // Arşivden hemen önce yeniden okunur (CiftBirlestirici 6. adım): arada değiştiyse (üye eklendi) arşivlenmez.
        const auto sonra = oku(istemci, alan, f, &h);
        if (!sonra) {
            if (hata) *hata = h;
            return false;
        }
        if (sonra->etag != once->etag || uyeler(sonra->govde) != u || !kullaniciGorunumleri(sonra->govde).isEmpty()) {
            sonuc->ertele = true;
            continue;
        }
        if (!izinVar(izin, hata)) return false;
        h.clear();
        if (!istemci.istek("DELETE", yol(alan, u"/objects/"_s + kodla(f)), std::nullopt, &h)) {
            // Yanıt kayboldu ya da zaten çöpteydi: çöpteyse arşivlenmiş sayılır.
            QString h2;
            const auto o = oku(istemci, alan, f, &h2);
            if (!o || !arsivde(o->govde)) {
                if (hata) *hata = h;
                return false;
            }
        }
        sonuc->arsivlenen << f;
    }
    QStringList engelli = sonuc->engelli;
    engelli.sort();
    if (!engelli.isEmpty())
        durumYaz(depo, ENGEL, jsonMetni(QJsonObject{{u"f"_s, QJsonArray::fromStringList(engelli)}, {u"n"_s, NEDEN_GORUNUM},
                                  {u"z"_s, double(QDateTime::currentMSecsSinceEpoch())}}));
    else if (!sonuc->ertele)
        durumYaz(depo, ENGEL, {});
    return !sonuc->ertele;
}

}  // namespace kelam::anytype
