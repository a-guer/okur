// Lügat koleksiyonu, motorsuz (Aşama 2 Görev 4): görünüm kurulumunun ve üyelik işlemlerinin PATCH gövdeleri birebir, Okur'un
// kurmadığı görünümün tanınması, birleştirme işinin gerekliliği; sahte HTTP ile saklanan kimlik okunamayınca yeni Lügat
// açılmadığı ve ekle'nin yalnız eksik üyeleri gönderdiği. Düzeltme 1: küçük bir sahte motorla (MiniMotor) arşivdeki Lügat (A2-15),
// yazım izni (A2-16), oluşturma yanıtı kaybı (I3), arşivli üyeli fazla (I6), erteleme (m6) ve servisin cift_birlestir:lugat dalı
// (I4).

#include <QtTest>

#include <functional>

#include "arayuz/AnytypeServisi.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SahteHttpSunucusu.h"

#include <QDir>
#include <QJsonDocument>
#include <QMap>
#include <QMutex>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <functional>
#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
using kelam::sinama::SahteHttpSunucusu;
// Saf işlem gövdeleri kayitli:: üzerinden: ortak üreticide (tst_anytype_ortak) her çağrı lugat.json örneği olur.
namespace kayitli = kelam::anytype::ortak::kayitli;

namespace {

QJsonValue json(const char* metin)
{
    QJsonParseError e;
    const QJsonDocument d = QJsonDocument::fromJson(QByteArray(metin), &e);
    if (e.error != QJsonParseError::NoError) qFatal("sınama JSON'u bozuk: %s", qPrintable(e.errorString()));
    return d.isArray() ? QJsonValue(d.array()) : QJsonValue(d.object());
}

QString metin(const QJsonValue& v)
{
    return QString::fromUtf8(v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)
                                         : QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
}

// `POST …/collections`'ın açtığı koleksiyonun okunuşu (motor v0.51.15, kısaltılmış).
QJsonObject koleksiyon(const QJsonArray& gorunumler, const QJsonObject& ozellikler = {}, const QStringList& uyeler = {})
{
    QJsonObject o{{u"id"_s, u"lugat1"_s}, {u"type"_s, u"collection"_s},
        {u"blocks"_s, QJsonArray{QJsonObject{{u"id"_s, u"dataview"_s}, {u"type"_s, u"dataview"_s}, {u"is_collection"_s, true},
                          {u"views"_s, gorunumler}}}},
        {u"properties"_s, ozellikler}};
    if (!uyeler.isEmpty()) o.insert(u"collection_items"_s, QJsonArray::fromStringList(uyeler));
    return o;
}

const char* VARSAYILAN = R"({"id":"default","name":"All","sorts":[{"id":"byName","property":"name"}],"columns":[
    {"property":"name","width":200},{"property":"type","width":200},{"hidden":true,"property":"created_date","width":200},
    {"hidden":true,"property":"tag","width":100}]})";

using Yanit = SahteHttpSunucusu::Yanit;

Yanit jsonYanit(const QJsonObject& o, int durum = 200) { return Yanit{durum, QJsonDocument(o).toJson(QJsonDocument::Compact)}; }

// Motorun Lügat'la ilgili uçlarının küçük bir taklidi (v0.51.15'te ölçülen davranış): nesne okuma (arşivdeki de okunur; yoksa 404),
// türsüz arama (`okur_lugat = true`, arşivliler hariç; süzgeçte `is_archived = true` varsa yalnız arşivliler), koleksiyon açma
// (Idempotency-Key aynıysa aynı kimlik), PATCH (add/remove_items, set_properties, update/insert/delete_view; arşivdekine 409),
// DELETE (arşive), restore.
struct MiniMotor {
    struct Nesne {
        QJsonObject ozellikler;
        QStringList uyeler;
        QJsonArray gorunumler;
        bool arsivde = false;
        int surum = 1;
        QString tur = u"collection"_s;
    };
    mutable QMutex kilit;
    QMap<QString, Nesne> nesneler;
    QHash<QByteArray, QString> anahtarlar;   // Idempotency-Key → açılan kimlik
    int acilan = 0, gorunumSayaci = 0;
    qint64 saat = QDateTime::currentSecsSinceEpoch();   // created_date (sn): her yeni nesnede bir artar
    // Koleksiyon açılışı uygulanır, yanıtı kopar. Sayı değil anahtar: Qt 6.8 kopan POST'u kendisi yeniden gönderir.
    bool olusturmaYanitiKopar = false;
    bool arsivliUyeReddi = false;      // add_items arşivli/olmayan kimlikte 400 (yoksa sessizce atar)
    QString okumadaDegisen;            // bu nesne her okunuşta değişir (etag) — m6
    bool arsivAramasiEksik = false;    // arşiv araması, alan yüklenirken verilmiş (boş, uyarılı)
    bool turAramasiBos = false;        // tür kapsamlı arama dizini henüz yeni koleksiyonu görmüyor
    SahteHttpSunucusu sunucu{[this](const SahteHttpSunucusu::Istek& r) { return isle(r); }};

    QString ekle(const QJsonObject& ozellikler, const QStringList& uyeler = {}, const QJsonArray& gorunumler = {},
        const QString& tur = u"collection"_s)
    {
        QMutexLocker l(&kilit);
        const QString id = u"n%1"_s.arg(nesneler.size() + 1);
        Nesne n;
        n.ozellikler = ozellikler;
        n.ozellikler.insert(u"created_date"_s, double(++saat));
        n.uyeler = uyeler;
        n.gorunumler = gorunumler;
        n.tur = tur;
        nesneler.insert(id, n);
        return id;
    }
    // Okur'un kurduğu (kurulumdaki hâliyle) ya da kurulmamış Lügat.
    QString lugat(bool kurulu, const QStringList& uyeler = {})
    {
        QJsonObject o{{u"name"_s, u"Lügat"_s}, {u"okur_lugat"_s, true}};
        QJsonArray g{json(VARSAYILAN)};
        if (kurulu) {
            o.insert(u"okur_lugat_kurulum"_s, 1);
            g = QJsonArray{json(R"({"id":"default","name":"Kelimelerim","filters":[],
                "sorts":[{"id":"s1","property":"okur_son_bakis","direction":"desc"}]})"),
                json(R"({"id":"tdv1","name":"TDV Listesi","filters":[{"id":"f1","property":"okur_tdv_listesi","condition":"equal",
                "value":true}],"sorts":[{"id":"s2","property":"okur_son_bakis","direction":"desc"}]})")};
        }
        return ekle(o, uyeler, g);
    }
    QString kelime() { return ekle(QJsonObject{{u"name"_s, u"k"_s}}, {}, {}, u"okur_kelime"_s); }
    template <typename F> auto al(F&& f)
    {
        QMutexLocker l(&kilit);
        return f(*this);
    }
    void arsivle(const QString& id, bool a = true) { al([&](MiniMotor& m) { m.nesneler[id].arsivde = a; }); }
    QStringList uyeler(const QString& id) { return al([&](MiniMotor& m) { return m.nesneler.value(id).uyeler; }); }
    bool arsivdeMi(const QString& id) { return al([&](MiniMotor& m) { return m.nesneler.value(id).arsivde; }); }
    int acilanSayisi() { return al([](MiniMotor& m) { return m.acilan; }); }
    // Motor yeniden başladı: Idempotency-Key deposu süreç içidir, unutulur (APIV2 §1.2).
    void yenidenBaslat() { al([](MiniMotor& m) { m.anahtarlar.clear(); }); }
    // Koleksiyon açma isteklerinin Idempotency-Key'leri, sırayla.
    QStringList acmaAnahtarlari() const
    {
        QStringList l;
        for (const auto& r : sunucu.istekler())
            if (r.yontem == "POST" && r.yol.endsWith("/collections")) l << QString::fromUtf8(r.basliklar.value("idempotency-key"));
        return l;
    }
    QJsonObject ozellikler(const QString& id) { return al([&](MiniMotor& m) { return m.nesneler.value(id).ozellikler; }); }
    int yazimSayisi() const
    {
        int n = 0;
        for (const auto& r : sunucu.istekler()) n += r.yontem != "GET" && !r.yol.contains("/search");
        return n;
    }

    QJsonObject govde(const QString& id, const Nesne& n) const
    {
        QJsonObject p = n.ozellikler;
        if (n.arsivde) p.insert(u"is_archived"_s, true);
        QJsonObject o{{u"id"_s, id}, {u"type"_s, n.tur}, {u"etag"_s, u"e%1"_s.arg(n.surum)}, {u"properties"_s, p},
            {u"blocks"_s, QJsonArray{QJsonObject{{u"id"_s, u"dataview"_s}, {u"type"_s, u"dataview"_s}, {u"views"_s, n.gorunumler}}}}};
        if (!n.uyeler.isEmpty()) o.insert(u"collection_items"_s, QJsonArray::fromStringList(n.uyeler));
        return o;
    }
    static Yanit yok() { return jsonYanit({{u"code"_s, u"object_not_found"_s}, {u"message"_s, u"yok"_s}}, 404); }

    Yanit isle(const SahteHttpSunucusu::Istek& r)
    {
        QMutexLocker l(&kilit);
        const QByteArray yol = r.yol.split('?').value(0);
        const QJsonObject g = QJsonDocument::fromJson(r.govde).object();
        const QList<QByteArray> p = yol.split('/');   // "", v2, spaces, alan, objects, id[, restore]
        const QString id = QString::fromUtf8(QByteArray::fromPercentEncoding(p.value(5)));
        if (yol.endsWith("/search") && g.value(u"type"_s).toString() == u"collection"_s) {
            // Tür kapsamlı arama (süzgeçsiz): arşivde olmayan bütün koleksiyonlar; istenen alanlar satırın properties'inde.
            QJsonArray d;
            if (turAramasiBos) return jsonYanit({{u"data"_s, d}, {u"has_more"_s, false}});
            for (auto it = nesneler.cbegin(); it != nesneler.cend(); ++it) {
                if (it->tur != u"collection"_s || it->arsivde) continue;
                QJsonObject p;
                for (const QJsonValue& f : g.value(u"fields"_s).toArray())
                    if (it->ozellikler.contains(f.toString())) p.insert(f.toString(), it->ozellikler.value(f.toString()));
                d << QJsonObject{{u"id"_s, it.key()}, {u"name"_s, it->ozellikler.value(u"name"_s)}, {u"type"_s, it->tur},
                    {u"properties"_s, p}};
            }
            return jsonYanit({{u"data"_s, d}, {u"has_more"_s, false}});
        }
        if (yol.endsWith("/search")) {
            const QString suzgec = g.value(u"filter"_s).toString();
            const bool arsivli = suzgec.contains(u"is_archived = true"_s);
            QJsonArray d;
            if (arsivli && arsivAramasiEksik)
                return jsonYanit({{u"data"_s, d}, {u"has_more"_s, false},
                    {u"warnings"_s, QJsonArray{QJsonObject{{u"path"_s, u"space_id"_s}, {u"message"_s, u"loading"_s}}}}});
            for (auto it = nesneler.cbegin(); it != nesneler.cend(); ++it)
                if (it->ozellikler.value(u"okur_lugat"_s).toBool() && it->arsivde == arsivli)
                    d << QJsonObject{{u"id"_s, it.key()}, {u"name"_s, it->ozellikler.value(u"name"_s)}, {u"type"_s, it->tur}};
            return jsonYanit({{u"data"_s, d}, {u"has_more"_s, false}});
        }
        if (yol.endsWith("/collections") && r.yontem == "POST") {
            const QByteArray anahtar = r.basliklar.value("idempotency-key");
            QString yeni = anahtar.isEmpty() ? QString() : anahtarlar.value(anahtar);
            if (yeni.isEmpty()) {
                ++acilan;
                yeni = u"n%1"_s.arg(nesneler.size() + 1);
                Nesne n;
                n.ozellikler = {{u"name"_s, g.value(u"name"_s)}, {u"created_date"_s, double(++saat)}};
                n.gorunumler = QJsonArray{json(VARSAYILAN)};
                nesneler.insert(yeni, n);
                if (!anahtar.isEmpty()) anahtarlar.insert(anahtar, yeni);
            }
            if (olusturmaYanitiKopar) {
                Yanit y;
                y.kopar = true;
                return y;
            }
            return jsonYanit({{u"id"_s, yeni}, {u"type"_s, u"collection"_s}});
        }
        if (!nesneler.contains(id)) return yok();
        Nesne& n = nesneler[id];
        if (p.value(6) == "restore") {
            n.arsivde = false;
            ++n.surum;
            return jsonYanit({});
        }
        if (r.yontem == "GET") {
            if (id == okumadaDegisen) ++n.surum;
            return jsonYanit(govde(id, n));
        }
        if (r.yontem == "DELETE") {
            n.arsivde = true;
            ++n.surum;
            return jsonYanit({});
        }
        if (r.yontem != "PATCH") return jsonYanit({{u"code"_s, u"method"_s}}, 405);
        if (n.arsivde) return jsonYanit({{u"code"_s, u"object_archived"_s}}, 409);
        QJsonObject olusan;
        const QJsonArray ops = g.value(u"ops"_s).toArray();
        // Önce doğrulama (PATCH atomiktir).
        for (const QJsonValue& v : ops) {
            const QJsonObject op = v.toObject();
            if (op.value(u"op"_s).toString() != u"add_items"_s || !arsivliUyeReddi) continue;
            for (const QJsonValue& x : op.value(u"items"_s).toArray())
                if (!nesneler.contains(x.toString()) || nesneler.value(x.toString()).arsivde)
                    return jsonYanit({{u"code"_s, u"validation_failed"_s}, {u"message"_s, u"arşivde"_s}}, 400);
        }
        for (qsizetype i = 0; i < ops.size(); ++i) {
            const QJsonObject op = ops[i].toObject();
            const QString tur = op.value(u"op"_s).toString();
            if (tur == u"add_items"_s) {
                for (const QJsonValue& x : op.value(u"items"_s).toArray())
                    if (nesneler.contains(x.toString()) && !nesneler.value(x.toString()).arsivde && !n.uyeler.contains(x.toString()))
                        n.uyeler << x.toString();
            } else if (tur == u"remove_items"_s) {
                for (const QJsonValue& x : op.value(u"items"_s).toArray()) n.uyeler.removeAll(x.toString());
            } else if (tur == u"set_properties"_s) {
                const QJsonObject set = op.value(u"set"_s).toObject();
                for (auto it = set.begin(); it != set.end(); ++it) n.ozellikler.insert(it.key(), it.value());
            } else if (tur == u"update_view"_s || tur == u"delete_view"_s) {
                for (qsizetype j = 0; j < n.gorunumler.size(); ++j) {
                    QJsonObject gv = n.gorunumler[j].toObject();
                    if (gv.value(u"id"_s).toString() != op.value(u"view"_s).toString()) continue;
                    if (tur == u"delete_view"_s) {
                        n.gorunumler.removeAt(j);
                        break;
                    }
                    const QJsonObject set = op.value(u"set"_s).toObject();
                    for (auto it = set.begin(); it != set.end(); ++it) gv.insert(it.key(), it.value());
                    n.gorunumler[j] = gv;
                }
            } else if (tur == u"insert_view"_s) {
                QJsonObject gv = op.value(u"set"_s).toObject();
                for (const QJsonValue& k : n.gorunumler)
                    if (k.toObject().value(u"id"_s) == op.value(u"copy_from"_s)) {
                        QJsonObject kopya = k.toObject();
                        for (auto it = gv.begin(); it != gv.end(); ++it) kopya.insert(it.key(), it.value());
                        gv = kopya;
                    }
                const QString vid = u"v%1"_s.arg(++gorunumSayaci);
                gv.insert(u"id"_s, vid);
                gv.insert(u"name"_s, op.value(u"name"_s));
                n.gorunumler << gv;
                olusan.insert(u"ops[%1]"_s.arg(i), vid);
            }
        }
        ++n.surum;
        return jsonYanit({{u"etag"_s, u"e%1"_s.arg(n.surum)}, {u"created_views"_s, olusan}});
    }
};

struct Ortam {
    MiniMotor m;
    AnytypeIstemcisi i;
    QTemporaryDir dizin;
    std::unique_ptr<Depo> depo;
    Ortam()
    {
        i.jsonApiBagla(m.sunucu.adres(), "k");
        depo = std::make_unique<Depo>(dizin.filePath(u"kelam.sqlite"_s));
        if (!depo->ac()) qFatal("depo açılamadı");
    }
    QString durum(const QString& a) const { return depo->durum(a).value_or(u"<yok>"_s); }
    QString hazirla(QStringList* fazlalar, QString* hata, const LugatKoleksiyonu::YazimIzni& izin = {},
        LugatKoleksiyonu::Hazirlik* sonuc = nullptr)
    {
        return LugatKoleksiyonu::hazirla(i, u"alan"_s, *depo, fazlalar, hata, izin, sonuc);
    }
};

// Servis + iş parçacığı (motorsuz; kuyruk işlenir, JSON API MiniMotor'da).
struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;
    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
    }
    ~Calisan()
    {
        AnytypeServisi* s = servis.release();
        QMetaObject::invokeMethod(s, [s] { s->deleteLater(); }, Qt::QueuedConnection);
        is.quit();
        is.wait();
    }
    template <typename F> void yurut(F&& f) { QMetaObject::invokeMethod(servis.get(), std::forward<F>(f), Qt::BlockingQueuedConnection); }
    int kuyruk()
    {
        int n = -1;
        yurut([&] { n = servis->kuyrukBoyu(); });
        return n;
    }
    QString lugatHazirla(LugatKoleksiyonu::Hazirlik* sonuc = nullptr)
    {
        QString l, h;
        yurut([&] { l = servis->sinamaLugatHazirla(&h, sonuc); });
        return l;
    }
    QStringList uyarilar()
    {
        QStringList u;
        yurut([&] { u = servis->ciftUyarilari(); });
        return u;
    }
};

}  // namespace

class TstAnytypeLugat : public QObject {
    Q_OBJECT

private slots:
    void test_gorunum_islemleri()
    {
        int tdv = -1;
        const QJsonArray kurulum = kayitli::kurulumIslemleri(json(VARSAYILAN).toObject(), false, &tdv);
        QCOMPARE(metin(kurulum), metin(json(R"([
            {"op":"update_view","view":"default","set":{"name":"Kelimelerim","filters":[],
                "sorts":[{"property":"okur_son_bakis","direction":"desc"}]},"columns":{"type":{"hidden":true}}},
            {"op":"update_view","view":"default","columns":{"name":{"hidden":false}}},
            {"op":"update_view","view":"default","columns":{"okur_tdv_listesi":{"hidden":false}}},
            {"op":"update_view","view":"default","columns":{"okur_favori":{"hidden":false}}},
            {"op":"update_view","view":"default","columns":{"okur_ilk_bakis":{"hidden":false}}},
            {"op":"update_view","view":"default","columns":{"okur_son_bakis":{"hidden":false}}},
            {"op":"update_view","view":"default","columns":{"okur_bakis_sayisi":{"hidden":false}}},
            {"op":"insert_view","name":"TDV Listesi","copy_from":"default",
                "set":{"filters":[{"property":"okur_tdv_listesi","condition":"equal","value":true}]}},
            {"op":"set_properties","set":{"okur_lugat_kurulum":1}}])")));
        QCOMPARE(tdv, 7);
        // okur_lugat işareti eksikse aynı PATCH'e girer; görünen sütun yoksa ilk işlem yalnız adı ve sırayı değiştirir.
        const QJsonArray isaretli = kayitli::kurulumIslemleri(
            json(R"({"id":"g7","name":"All","columns":[{"property":"name"},{"property":"okur_son_bakis","hidden":true}]})").toObject(),
            true);
        QCOMPARE(metin(isaretli.first()), metin(json(R"({"op":"update_view","view":"g7","set":{"name":"Kelimelerim","filters":[],
            "sorts":[{"property":"okur_son_bakis","direction":"desc"}]}})")));
        QCOMPARE(metin(isaretli.last()), metin(json(R"({"op":"set_properties","set":{"okur_lugat":true,"okur_lugat_kurulum":1}})")));
        // m7: kullanıcı kurulumdan önce varsayılan görünümü değiştirdiyse (ad ya da sıra) ad/süzgeç/sıra yazılmaz, yalnız sütunlar.
        for (const char* g : {R"({"id":"default","name":"Benim","columns":[{"property":"type"}]})",
                 R"({"id":"default","name":"All","sorts":[{"property":"created_date","direction":"desc"}],"columns":[{"property":"type"}]})"}) {
            const QJsonArray l = kayitli::kurulumIslemleri(json(g).toObject(), false);
            QCOMPARE(metin(l.first()), metin(json(R"({"op":"update_view","view":"default","columns":{"type":{"hidden":true}}})")));
            QCOMPARE(l.size(), 9);
        }
        const QJsonArray elDegmis = kayitli::kurulumIslemleri(json(R"({"id":"default","name":"Benim"})").toObject(), false);
        QCOMPARE(elDegmis.size(), 8);   // gizlenecek sütun da yok: ilk işlem hiç yok
        QCOMPARE(metin(elDegmis.first()), metin(json(R"({"op":"update_view","view":"default","columns":{"name":{"hidden":false}}})")));

        QStringList uyeler;
        for (int i = 0; i < 1001; ++i) uyeler << u"k%1"_s.arg(i);
        const QJsonArray ekle = kayitli::uyelikIslemleri(u"add_items"_s, uyeler);
        QCOMPARE(ekle.size(), 3);
        QCOMPARE(ekle[0].toObject().value(u"op"_s).toString(), u"add_items"_s);
        QCOMPARE(ekle[0].toObject().value(u"items"_s).toArray().size(), 500);
        QCOMPARE(ekle[1].toObject().value(u"items"_s).toArray().first().toString(), u"k500"_s);
        QCOMPARE(metin(ekle[2]), metin(json(R"({"op":"add_items","items":["k1000"]})")));
        // 501 üye: iki add_items (500 + 1).
        const QJsonArray ekle501 = kayitli::uyelikIslemleri(u"add_items"_s, uyeler.mid(0, 501));
        QCOMPARE(ekle501.size(), 2);
        QCOMPARE(metin(ekle501[1]), metin(json(R"({"op":"add_items","items":["k500"]})")));
        QCOMPARE(metin(kayitli::uyelikIslemleri(u"remove_items"_s, {u"a"_s, u"b"_s})),
            metin(json(R"([{"op":"remove_items","items":["a","b"]}])")));
        QVERIFY(kayitli::uyelikIslemleri(u"add_items"_s, {}).isEmpty());
    }

    void test_koleksiyon_okunusu()
    {
        const QJsonObject k = koleksiyon(QJsonArray{json(VARSAYILAN)}, QJsonObject{{u"okur_lugat"_s, true}}, {u"a"_s, u"b"_s});
        QCOMPARE(kayitli::uyeler(k), (QStringList{u"a"_s, u"b"_s}));
        QCOMPARE(kayitli::gorunumler(k).size(), 1);
        QVERIFY(!kayitli::kurulu(k));
        QVERIFY(kayitli::kurulu(koleksiyon({}, QJsonObject{{u"okur_lugat_kurulum"_s, 1}})));
        QVERIFY(kayitli::uyeler(koleksiyon({})).isEmpty());
    }

    // Okur'un kurduğu görünümler: varsayılan ("Kelimelerim" ya da kurulmadıysa "All") ve kuruluysa "TDV Listesi".
    void test_kullanici_gorunumleri()
    {
        const QJsonValue kelimelerim = json(R"({"id":"default","name":"Kelimelerim"})");
        const QJsonValue tdv = json(R"({"id":"e7981","name":"TDV Listesi"})");
        const QJsonValue tablo = json(R"({"id":"f00d","name":"Benim tablom"})");
        const QJsonObject kurulu{{u"okur_lugat_kurulum"_s, 1}};
        QVERIFY(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{json(VARSAYILAN)})).isEmpty());
        // Süzgeci/sırası eksik okunan "Kelimelerim" ve "TDV Listesi" kurulumdaki hâlleri değildir.
        QCOMPARE(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{kelimelerim, tdv, tablo}, kurulu)),
            (QStringList{u"default"_s, u"e7981"_s, u"f00d"_s}));
        // Kurulum yapılmamış koleksiyonda "TDV Listesi" adlı görünüm Okur'un değildir.
        QCOMPARE(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{json(VARSAYILAN), tdv})), QStringList{u"e7981"_s});
        // m4 (tutucu): Okur'un görünümü kurulumdaki hâlinden farklıysa kullanıcınındır (fazla arşivlenmez).
        QCOMPARE(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{json(R"({"id":"default","name":"Sözlüğüm"})")})),
            QStringList{u"default"_s});
        const QJsonValue kelimelerimTam = json(R"({"id":"default","name":"Kelimelerim","filters":[],
            "sorts":[{"id":"s","property":"okur_son_bakis","direction":"desc"}]})");
        const QJsonValue tdvTam = json(R"({"id":"t1","name":"TDV Listesi","filters":[{"id":"f","property":"okur_tdv_listesi",
            "condition":"equal","value":true}],"sorts":[{"property":"okur_son_bakis","direction":"desc"}]})");
        QVERIFY(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{kelimelerimTam, tdvTam}, kurulu)).isEmpty());
        const QJsonValue tdvSuzgecli = json(R"({"id":"t2","name":"TDV Listesi","filters":[{"property":"okur_favori",
            "condition":"equal","value":true}],"sorts":[{"property":"okur_son_bakis","direction":"desc"}]})");
        QCOMPARE(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{kelimelerimTam, tdvSuzgecli}, kurulu)),
            QStringList{u"t2"_s});
        const QJsonValue kelimelerimSirali = json(R"({"id":"default","name":"Kelimelerim","filters":[],
            "sorts":[{"property":"name"}]})");
        QCOMPARE(kayitli::kullaniciGorunumleri(koleksiyon(QJsonArray{kelimelerimSirali, tdvTam}, kurulu)),
            QStringList{u"default"_s});
        // Kurulu koleksiyonda "TDV Listesi" adlı ikinci görünüm kullanıcınındır.
        QCOMPARE(kayitli::kullaniciGorunumleri(
                     koleksiyon(QJsonArray{kelimelerimTam, tdvTam, json(R"({"id":"t3","name":"TDV Listesi"})")}, kurulu)),
            QStringList{u"t3"_s});
    }

    void test_birlesim_gerekli()
    {
        const qint64 simdi = 1765000000000;
        const QStringList f{u"b"_s, u"a"_s};
        QVERIFY(kayitli::birlesimGerekli(QString(), f, simdi));
        const QString engel = u"{\"f\":[\"a\",\"b\"],\"n\":\"kullanıcının görünümleri var\",\"z\":%1}"_s.arg(simdi - 1000);
        QVERIFY(!kayitli::birlesimGerekli(engel, f, simdi));   // aynı küme, sıra önemsiz
        QVERIFY(kayitli::birlesimGerekli(engel, {u"a"_s, u"c"_s}, simdi));
        QVERIFY(kayitli::birlesimGerekli(engel, f, simdi + LugatKoleksiyonu::ENGEL_YENIDEN_MS));
        QVERIFY(!kayitli::birlesimGerekli(QString(), {}, simdi));
    }

    // Saklanan Lügat okunamıyor (geçici hata): yenisi açılmaz, aranmaz da (ikinci Lügat doğmasın).
    void test_saklanan_okunamazsa_acilmaz()
    {
        SahteHttpSunucusu s([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{503, R"({"code":"space_loading","message":"yükleniyor"})"};
        });
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        depo.durumYaz(LugatKoleksiyonu::DURUM, u"lugat1"_s);
        QStringList fazlalar;
        QString hata;
        QCOMPARE(LugatKoleksiyonu::hazirla(i, u"alan"_s, depo, &fazlalar, &hata), QString());
        QVERIFY(!hata.isEmpty());
        for (const SahteHttpSunucusu::Istek& r : s.istekler()) QCOMPARE(r.yontem, QByteArray("GET"));
        QCOMPARE(depo.durum(LugatKoleksiyonu::DURUM).value_or(QString()), u"lugat1"_s);
    }

    // ekle yalnız üye olmayanları gönderir; hepsi üyeyse PATCH yok.
    void test_ekle_yalniz_eksikleri_gonderir()
    {
        SahteHttpSunucusu s([](const SahteHttpSunucusu::Istek& r) {
            if (r.yontem == "GET")
                return SahteHttpSunucusu::Yanit{200, QJsonDocument(koleksiyon(QJsonArray{json(VARSAYILAN)}, {}, {u"a"_s, u"b"_s}))
                                                         .toJson(QJsonDocument::Compact)};
            return SahteHttpSunucusu::Yanit{200, R"({"etag":"e2"})"};
        });
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        QVERIFY2(LugatKoleksiyonu::ekle(i, u"alan"_s, u"lugat1"_s, {u"b"_s, u"c"_s, u"c"_s, u"d"_s}, &hata), qPrintable(hata));
        QList<SahteHttpSunucusu::Istek> l = s.istekler();
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[1].yontem, QByteArray("PATCH"));
        QCOMPARE(QJsonDocument::fromJson(l[1].govde).object().value(u"ops"_s).toArray(),
            json(R"([{"op":"add_items","items":["c","d"]}])").toArray());
        QVERIFY2(LugatKoleksiyonu::ekle(i, u"alan"_s, u"lugat1"_s, {u"a"_s}, &hata), qPrintable(hata));
        QCOMPARE(s.istekler().size(), 3);   // yalnız okuma
        // cikar yalnız üye olanı çıkarır.
        QVERIFY2(LugatKoleksiyonu::cikar(i, u"alan"_s, u"lugat1"_s, {u"x"_s, u"a"_s}, &hata), qPrintable(hata));
        l = s.istekler();
        QCOMPARE(l.size(), 5);
        QCOMPARE(QJsonDocument::fromJson(l[4].govde).object().value(u"ops"_s).toArray(),
            json(R"([{"op":"remove_items","items":["a"]}])").toArray());
    }

    // ---- Düzeltme 1 ----

    // A2-15: saklanan Lügat kullanıcı tarafından arşivlenmiş, başka aday yok: yenisi açılmaz, hiçbir şey yazılmaz, durum yazılır.
    // Arşivden geri alınınca kendiliğinden sürer.
    void test_arsivdeki_lugat_yerine_yenisi_acilmaz()
    {
        Ortam o;
        const QString l = o.m.lugat(true);
        o.depo->durumYaz(LugatKoleksiyonu::DURUM, l);
        o.m.arsivle(l);
        QStringList f;
        QString h;
        auto d = LugatKoleksiyonu::Hazirlik::Hazir;
        QCOMPARE(o.hazirla(&f, &h, {}, &d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Arsivde);
        QCOMPARE(h, LugatKoleksiyonu::ARSIVDE_UYARISI);
        QCOMPARE(o.m.acilanSayisi(), 0);
        QCOMPARE(o.m.yazimSayisi(), 0);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_ARSIVDE), u"1"_s);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM), l);
        o.m.arsivle(l, false);
        h.clear();
        QCOMPARE(o.hazirla(&f, &h, {}, &d), l);
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Hazir);
        QVERIFY2(h.isEmpty(), qPrintable(h));
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_ARSIVDE), u"<yok>"_s);
        QCOMPARE(o.m.yazimSayisi(), 0);
    }

    // Saklanan kimlik yok (yeni cihaz), Lügat arşivde: arşivliler ayrıca aranır, yenisi açılmaz.
    void test_yeni_cihazda_arsivdeki_lugat_bulunur()
    {
        Ortam o;
        const QString l = o.m.lugat(true);
        o.m.arsivle(l);
        QStringList f;
        QString h;
        auto d = LugatKoleksiyonu::Hazirlik::Hazir;
        QCOMPARE(o.hazirla(&f, &h, {}, &d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Arsivde);
        QCOMPARE(o.m.acilanSayisi(), 0);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM), l);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_ARSIVDE), u"1"_s);
    }

    // Arşiv araması alan daha yüklenirken yanıtlandı: eksik listeye bakıp ikinci Lügat açılmaz.
    void test_eksik_arsiv_aramasinda_lugat_acilmaz()
    {
        Ortam o;
        o.m.arsivle(o.m.lugat(true));
        o.m.al([](MiniMotor& m) { m.arsivAramasiEksik = true; });
        QStringList f;
        QString h;
        QCOMPARE(o.hazirla(&f, &h), QString());
        QVERIFY(!h.isEmpty());
        QCOMPARE(o.m.acilanSayisi(), 0);
    }

    // Saklanan, öbür cihazdaki birleştirmenin arşivlediği fazla: arşivde olmayan aday kullanılır ("kullanıcı arşivledi" sayılmaz).
    void test_arsivdeki_saklanan_yerine_canli_aday()
    {
        Ortam o;
        const QString kalan = o.m.lugat(true);
        const QString fazla = o.m.lugat(true);
        o.m.arsivle(fazla);
        o.depo->durumYaz(LugatKoleksiyonu::DURUM, fazla);
        o.depo->durumYaz(LugatKoleksiyonu::DURUM_ARSIVDE, u"1"_s);
        QStringList f;
        QString h;
        auto d = LugatKoleksiyonu::Hazirlik::Hata;
        QCOMPARE(o.hazirla(&f, &h, {}, &d), kalan);
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Hazir);
        QVERIFY(f.isEmpty());
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM), kalan);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_ARSIVDE), u"<yok>"_s);
        QCOMPARE(o.m.acilanSayisi(), 0);
    }

    // Saklanan kalıcı silinmiş (çöpten de; 404): geri dönüş yolu yok, yenisi açılır.
    void test_kalici_silinmis_saklanan_yerine_yenisi()
    {
        Ortam o;
        o.depo->durumYaz(LugatKoleksiyonu::DURUM, u"silinmis"_s);
        QStringList f;
        QString h;
        const QString l = o.hazirla(&f, &h);
        QVERIFY2(!l.isEmpty(), qPrintable(h));
        QCOMPARE(o.m.acilanSayisi(), 1);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM), l);
    }

    // I3: oluşturma uygulandı ama yanıt koptu, arama dizini koleksiyonu henüz görmüyor (öksüz araması boş). Yeniden denemede aynı
    // Idempotency-Key gider: motor aynı koleksiyonu döndürür, işaretsiz ikinci "Lügat" doğmaz. İşaret POST'tan önce saklanır,
    // başarıyla silinir.
    void test_olusturma_yaniti_kaybolunca_ikinci_lugat_acilmaz()
    {
        Ortam o;
        o.m.al([](MiniMotor& m) { m.olusturmaYanitiKopar = true; });
        o.m.turAramasiBos = true;
        QStringList f;
        QString h;
        QCOMPARE(o.hazirla(&f, &h), QString());
        o.m.al([](MiniMotor& m) { m.olusturmaYanitiKopar = false; });
        const qsizetype kopan = o.m.acmaAnahtarlari().size();
        QVERIFY(!h.isEmpty());
        // A2-18: işaret {"k": Idempotency-Key, "z": oluşturma başlangıcı (ms)}.
        const QJsonObject isaret = QJsonDocument::fromJson(o.durum(LugatKoleksiyonu::DURUM_OLUSTURMA).toUtf8()).object();
        const QString anahtar = isaret.value(u"k"_s).toString();
        QVERIFY(!anahtar.isEmpty());
        QVERIFY(qAbs(qint64(isaret.value(u"z"_s).toDouble()) - QDateTime::currentMSecsSinceEpoch()) < 60000);
        QVERIFY(anahtar.size() <= 255);
        for (const QChar c : anahtar) QVERIFY(c.unicode() > 0x20 && c.unicode() < 0x7f);
        h.clear();
        const QString l = o.hazirla(&f, &h);
        QVERIFY2(!l.isEmpty(), qPrintable(h));
        QCOMPARE(o.m.acilanSayisi(), 1);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM), l);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_OLUSTURMA), u"<yok>"_s);
        QCOMPARE(o.m.acmaAnahtarlari(), QStringList(kopan + 1, anahtar));
        const QJsonObject p = o.m.al([&](MiniMotor& m) { return m.nesneler.value(l).ozellikler; });
        QCOMPARE(p.value(u"okur_lugat"_s).toBool(), true);
        QCOMPARE(p.value(u"okur_lugat_kurulum"_s).toInt(), 1);
    }

    // A2-16: her Lügat yazımından önce yazım izni sorulur; kapalıysa istek gitmez, hata IZINSIZ.
    void test_yazim_izni_her_yazimdan_once()
    {
        Ortam o;
        QStringList f;
        QString h;
        auto d = LugatKoleksiyonu::Hazirlik::Hazir;
        QCOMPARE(o.hazirla(&f, &h, [] { return false; }, &d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Izinsiz);
        QCOMPARE(h, LugatKoleksiyonu::IZINSIZ);
        QCOMPARE(o.m.yazimSayisi(), 0);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_OLUSTURMA), u"<yok>"_s);
        // Kurulmamış saklanan Lügat: kurulum PATCH'i de izne bağlı.
        const QString yarim = o.m.lugat(false);
        o.depo->durumYaz(LugatKoleksiyonu::DURUM, yarim);
        QCOMPARE(o.hazirla(&f, &h, [] { return false; }, &d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Izinsiz);
        QCOMPARE(o.m.yazimSayisi(), 0);
        // ekle: iki PATCH'lik üyelik; izin ilk PATCH'ten sonra kapanır.
        const QString l = o.m.lugat(true);
        QStringList k;
        for (int i = 0; i < 2500; ++i) k << o.m.kelime();
        int sorulan = 0;
        const auto birKez = [&sorulan] { return ++sorulan <= 1; };
        QVERIFY(!LugatKoleksiyonu::ekle(o.i, u"alan"_s, l, k, &h, birKez));
        QCOMPARE(h, LugatKoleksiyonu::IZINSIZ);
        QCOMPARE(o.m.yazimSayisi(), 1);
        QCOMPARE(o.m.uyeler(l).size(), LugatKoleksiyonu::PARTI * LugatKoleksiyonu::PATCH_ISLEMI);
        QVERIFY(!LugatKoleksiyonu::cikar(o.i, u"alan"_s, l, {k[0]}, &h, [] { return false; }));
        QCOMPARE(h, LugatKoleksiyonu::IZINSIZ);
        QCOMPARE(o.m.yazimSayisi(), 1);
        // birlestir: üyeler geçer (izin açık), arşivden (DELETE) önce izin kapanır.
        const QString kalan = o.m.lugat(true), fazla = o.m.lugat(true, {k[0]});
        sorulan = 0;
        LugatKoleksiyonu::Sonuc sonuc;
        QVERIFY(!LugatKoleksiyonu::birlestir(o.i, u"alan"_s, kalan, {fazla}, *o.depo, &sonuc, &h, birKez));
        QCOMPARE(h, LugatKoleksiyonu::IZINSIZ);
        QCOMPARE(o.m.uyeler(kalan), QStringList{k[0]});
        QVERIFY(!o.m.arsivdeMi(fazla));
        for (const auto& r : o.m.sunucu.istekler()) QVERIFY(r.yontem != "DELETE");
    }

    // I6: fazlanın arşivdeki ve kalıcı silinmiş üyeleri kalana geçmez; birleştirme yine biter (motor sessizce atsa da reddetse de).
    void test_arsivli_uyeli_fazla_birlesir_data()
    {
        QTest::addColumn<bool>("ret");
        QTest::newRow("motor atar") << false;
        QTest::newRow("motor reddeder") << true;
    }
    void test_arsivli_uyeli_fazla_birlesir()
    {
        QFETCH(bool, ret);
        Ortam o;
        o.m.arsivliUyeReddi = ret;
        const QString a = o.m.kelime(), b = o.m.kelime();
        o.m.arsivle(b);
        const QString kalan = o.m.lugat(true), fazla = o.m.lugat(true, {a, b, u"silinmis"_s});
        LugatKoleksiyonu::Sonuc sonuc;
        QString h;
        QVERIFY2(LugatKoleksiyonu::birlestir(o.i, u"alan"_s, kalan, {fazla}, *o.depo, &sonuc, &h), qPrintable(h));
        QCOMPARE(sonuc.arsivlenen, QStringList{fazla});
        QCOMPARE(o.m.uyeler(kalan), QStringList{a});
        QVERIFY(o.m.arsivdeMi(fazla));
    }

    // m6: fazla kopyadan sonra değişti (ikinci okumada başka etag): arşivlenmez, ertelenir, eski engel silinmez.
    void test_degisen_fazla_arsivlenmez()
    {
        Ortam o;
        const QString a = o.m.kelime();
        const QString kalan = o.m.lugat(true), fazla = o.m.lugat(true, {a});
        o.m.okumadaDegisen = fazla;
        const QString engel = u"{\"f\":[\"x\"],\"n\":\"kullanıcının görünümleri var\",\"z\":1}"_s;
        o.depo->durumYaz(LugatKoleksiyonu::ENGEL, engel);
        LugatKoleksiyonu::Sonuc sonuc;
        QString h;
        QVERIFY(!LugatKoleksiyonu::birlestir(o.i, u"alan"_s, kalan, {fazla}, *o.depo, &sonuc, &h));
        QVERIFY(sonuc.ertele);
        QVERIFY(sonuc.arsivlenen.isEmpty());
        QVERIFY(!o.m.arsivdeMi(fazla));
        QCOMPARE(o.m.uyeler(kalan), QStringList{a});
        QCOMPARE(o.durum(LugatKoleksiyonu::ENGEL), engel);
    }

    // Yazma kapısı (A2-22/A2-28): servisin Lügat yolu da kapıdan geçer. Çevrimdışıyken, Anytype'ın ilk eşitlemesi ya da Okur'un
    // ilk çekmesi bitmemişken Lügat açılmaz (Izinsiz, istek gitmez); kapı açılınca açılır.
    void test_servis_lugat_yazma_kapisindan_gecer()
    {
        QTemporaryDir dizin;
        MiniMotor m;
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
        }
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Calisan c(std::move(ayar));
        c.yurut([&] {
            // Anytype eşitlenmeyi sürdürüyor (kapının (b) koşulu yeniden beklenince yoklama bunu okur).
            c.servis->sinamaAlanEsitlemesi([] { return QJsonObject{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 1}}; });
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(m.sunucu.adres());
        });
        const auto kapali = [&](const std::function<void()>& kur) {
            c.yurut(kur);
            auto d = LugatKoleksiyonu::Hazirlik::Hazir;
            const QString l = c.lugatHazirla(&d);
            return l.isEmpty() && d == LugatKoleksiyonu::Hazirlik::Izinsiz && m.yazimSayisi() == 0;
        };
        QVERIFY(kapali([&] { c.servis->sinamaCevrimdisi(true); }));
        QVERIFY(kapali([&] {
            c.servis->sinamaCevrimdisi(false);
            c.servis->sinamaYazmaKapisi(false, true);   // Anytype'ın ilk eşitlemesi bitmedi
        }));
        QVERIFY(kapali([&] { c.servis->sinamaYazmaKapisi(true, false); }));   // Okur'un ilk çekmesi bitmedi
        c.yurut([&] { c.servis->sinamaYazmaKapisi(true, true); });
        auto d = LugatKoleksiyonu::Hazirlik::Izinsiz;
        QVERIFY(!c.lugatHazirla(&d).isEmpty());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Hazir);
        QVERIFY(m.yazimSayisi() > 0);
    }

    // I4: servisin Lügat yolu (bekçi atlanır). Çift Lügat → cift_birlestir:lugat bir kez eklenir, koşar, fazla arşivlenir;
    // kullanıcı görünümlü fazla → engel, 24 saat yeniden eklenmez; fazla gidince engel kalkar; arşivdeki Lügat → uyarı, geri
    // alınınca kalkar; değişen fazla → ertelenir (deneme sayılmaz: 1 sn sonra yeniden denenmez).
    void test_servis_lugat_yolu()
    {
        QTemporaryDir dizin;
        MiniMotor m;
        const QString a = m.kelime(), b = m.kelime();
        const QString eski = m.lugat(true, {a}), yeni = m.lugat(true, {b});
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        const auto durum = [&yol](const QString& k) {
            Depo d(yol);
            if (!d.ac()) return u"<açılamadı>"_s;
            return d.durum(k).value_or(u"<yok>"_s);
        };
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
            d.durumYaz(LugatKoleksiyonu::DURUM, yeni);
        }
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Calisan c(std::move(ayar));
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(m.sunucu.adres());
            c.servis->sinamaCiftBekcisiniAtla();
        });
        // Aynı iş parçacığında iki kez: iş bir kez eklenir.
        QString l1, l2;
        int kuyruk = -1;
        c.yurut([&] {
            QString h;
            l1 = c.servis->sinamaLugatHazirla(&h);
            l2 = c.servis->sinamaLugatHazirla(&h);
            kuyruk = c.servis->kuyrukBoyu();
        });
        QCOMPARE(l1, eski);
        QCOMPARE(l2, eski);
        QCOMPARE(kuyruk, 1);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 5000);
        QVERIFY(m.arsivdeMi(yeni));
        QCOMPARE(m.uyeler(eski), (QStringList{a, b}));
        QCOMPARE(durum(LugatKoleksiyonu::ENGEL), u"<yok>"_s);

        // Kullanıcı görünümlü fazla: engel yazılır, iş 24 saat yeniden eklenmez, uyarı görünür.
        const QString benim = m.lugat(true);
        m.al([&](MiniMotor& x) { x.nesneler[benim].gorunumler << json(R"({"id":"u1","name":"Benim tablom"})"); });
        QCOMPARE(c.lugatHazirla(), eski);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(durum(LugatKoleksiyonu::ENGEL).contains(benim), 3000);
        QVERIFY(!m.arsivdeMi(benim));
        QTRY_COMPARE_WITH_TIMEOUT(c.uyarilar().size(), 1, 3000);
        c.yurut([&] {
            QString h;
            c.servis->sinamaLugatHazirla(&h);
            kuyruk = c.servis->kuyrukBoyu();
        });
        QCOMPARE(kuyruk, 0);
        // Kullanıcı fazlayı kendisi arşivledi: engel kalkar.
        m.arsivle(benim);
        QCOMPARE(c.lugatHazirla(), eski);
        QCOMPARE(durum(LugatKoleksiyonu::ENGEL), u"<yok>"_s);

        // A2-15: kalan arşivde → Lügat yok, uyarı; geri alınınca kalkar.
        m.arsivle(eski);
        auto d = LugatKoleksiyonu::Hazirlik::Hazir;
        QCOMPARE(c.lugatHazirla(&d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Arsivde);
        QVERIFY(c.uyarilar().contains(LugatKoleksiyonu::ARSIVDE_UYARISI));
        QCOMPARE(m.acilanSayisi(), 0);
        m.arsivle(eski, false);
        QCOMPARE(c.lugatHazirla(&d), eski);
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Hazir);
        QVERIFY(!c.uyarilar().contains(LugatKoleksiyonu::ARSIVDE_UYARISI));

        // Değişen fazla: ertelenir; deneme sayılsaydı 1 sn sonra yeniden koşardı.
        const QString degisen = m.lugat(true, {a});
        m.al([&](MiniMotor& x) { x.okumadaDegisen = degisen; });
        QCOMPARE(c.lugatHazirla(), eski);
        const auto okunma = [&] {
            int n = 0;
            for (const auto& r : m.sunucu.istekler()) n += r.yontem == "GET" && r.yol.contains(degisen.toUtf8());
            return n;
        };
        QTRY_VERIFY_WITH_TIMEOUT(okunma() >= 2, 3000);
        QTest::qWait(300);
        const int once = okunma();
        QTest::qWait(1500);
        QCOMPARE(okunma(), once);
        QCOMPARE(c.kuyruk(), 1);
        QVERIFY(!m.arsivdeMi(degisen));
    }

    // ---- Düzeltme 2 (A2-18) ----

    // Oluşturma yanıtı koptu, sonra motor yeniden başladı (Idempotency-Key unutuldu). İşaret varken önce arama: işaretten sonra
    // açılmış, adı "Lügat", okur_lugat'sız koleksiyon benimsenir (işaretlenir, kurulur); ikinci POST yok. İşaretten önce açılmış
    // aynı adlı kullanıcı koleksiyonu benimsenmez.
    void test_yeniden_baslatmada_oksuz_lugat_benimsenir()
    {
        Ortam o;
        const QString kullanici = o.m.ekle(QJsonObject{{u"name"_s, u"Lügat"_s}});
        o.m.al([&](MiniMotor& m) { m.nesneler[kullanici].ozellikler.insert(u"created_date"_s, double(m.saat - 3600)); });
        o.m.al([](MiniMotor& m) { m.olusturmaYanitiKopar = true; });
        QStringList f;
        QString h;
        QCOMPARE(o.hazirla(&f, &h), QString());
        o.m.al([](MiniMotor& m) { m.olusturmaYanitiKopar = false; });
        const qsizetype kopan = o.m.acmaAnahtarlari().size();
        QCOMPARE(o.m.acilanSayisi(), 1);
        QVERIFY(o.durum(LugatKoleksiyonu::DURUM_OLUSTURMA) != u"<yok>"_s);
        o.m.yenidenBaslat();
        h.clear();
        const QString l = o.hazirla(&f, &h);
        QVERIFY2(!l.isEmpty(), qPrintable(h));
        QVERIFY(l != kullanici);
        QCOMPARE(o.m.acilanSayisi(), 1);   // ikinci koleksiyon açılmadı
        QVERIFY(f.isEmpty());
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM), l);
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_OLUSTURMA), u"<yok>"_s);
        QCOMPARE(o.m.ozellikler(l).value(u"okur_lugat"_s).toBool(), true);
        QCOMPARE(o.m.ozellikler(l).value(u"okur_lugat_kurulum"_s).toInt(), 1);
        QVERIFY(!o.m.ozellikler(kullanici).contains(u"okur_lugat"_s));   // kullanıcınınkine dokunulmadı
        QCOMPARE(o.m.acmaAnahtarlari().size(), kopan);   // ikinci POST yok
    }

    // Eski biçimli işaret (yalnız anahtar, zaman yok): öksüz araması yapılmaz (zaman sınırı olmadan kullanıcının koleksiyonu
    // benimsenebilirdi), anahtarla yeniden denenir.
    void test_eski_bicimli_isaret_anahtarla_denenir()
    {
        Ortam o;
        o.depo->durumYaz(LugatKoleksiyonu::DURUM_OLUSTURMA, u"okur-lugat:eski"_s);
        const QString kullanici = o.m.ekle(QJsonObject{{u"name"_s, u"Lügat"_s}});
        QStringList f;
        QString h;
        const QString l = o.hazirla(&f, &h);
        QVERIFY2(!l.isEmpty(), qPrintable(h));
        QVERIFY(l != kullanici);
        QCOMPARE(o.m.acmaAnahtarlari(), QStringList{u"okur-lugat:eski"_s});
    }

    // Görev 4 m-1 (dal sonu): işaret kalmış (POST hiç uygulanmadı ya da işaret silinmeden kesildi) ve Lügat zaten var. Kullanıcı
    // bir gün sonra kendi "Lügat" koleksiyonunu açar: işaretten OKSUZ_TAVANI_MS'ten sonra açılan koleksiyon Okur'un öksüzü
    // sayılmaz, benimsenmez; tavanı geçmiş işaret, öksüz bulunmayınca silinir (her hazırlıkta tam tarama sürmez).
    void test_bayat_isaret_sonradan_acilan_kullanici_lugatini_benimsemez()
    {
        Ortam o;
        QStringList f;
        QString h;
        const QString l = o.hazirla(&f, &h);
        QVERIFY2(!l.isEmpty(), qPrintable(h));
        qint64 saat = 0;
        o.m.al([&](MiniMotor& m) { saat = m.saat; });
        const qint64 z = (saat - 2 * 24 * 3600) * 1000;   // iki gün önce
        o.depo->durumYaz(LugatKoleksiyonu::DURUM_OLUSTURMA,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"k"_s, u"okur-lugat:bayat"_s}, {u"z"_s, double(z)}})
                                  .toJson(QJsonDocument::Compact)));
        const QString kullanici = o.m.ekle(QJsonObject{{u"name"_s, u"Lügat"_s}});
        h.clear();
        QCOMPARE(o.hazirla(&f, &h), l);
        QVERIFY2(h.isEmpty(), qPrintable(h));
        QVERIFY(f.isEmpty());
        QVERIFY(!o.m.ozellikler(kullanici).contains(u"okur_lugat"_s));   // kullanıcınınkine dokunulmadı
        QCOMPARE(o.durum(LugatKoleksiyonu::DURUM_OLUSTURMA), u"<yok>"_s);
    }

    // A2-18: öksüz benimsenirken öbür cihazın Lügat'ı da inmişse iki Lügat olur: var olan cift_birlestir:lugat yolu birleştirir
    // (servis; bekçi atlanır). Öksüz daha eski: kalan odur, öbürünün üyeleri ona geçer, öbürü arşivlenir.
    void test_oksuz_ve_baska_lugat_birlesir()
    {
        QTemporaryDir dizin;
        MiniMotor m;
        const QString a = m.kelime();
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
        }
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Calisan c(std::move(ayar));
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(m.sunucu.adres());
            c.servis->sinamaCiftBekcisiniAtla();
        });
        m.al([](MiniMotor& x) { x.olusturmaYanitiKopar = true; });
        QCOMPARE(c.lugatHazirla(), QString());   // oluşturma yanıtı koptu: öksüz koleksiyon kaldı
        m.al([](MiniMotor& x) { x.olusturmaYanitiKopar = false; });
        QCOMPARE(m.acilanSayisi(), 1);
        const QString oksuz = m.al([](MiniMotor& x) {
            for (auto it = x.nesneler.cbegin(); it != x.nesneler.cend(); ++it)
                if (it->tur == u"collection"_s) return it.key();
            return QString();
        });
        const QString oburu = m.lugat(true, {a});   // öbür cihazın Lügat'ı indi
        m.yenidenBaslat();
        QCOMPARE(c.lugatHazirla(), oksuz);   // en eski kalır; iş eklenir
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 5000);
        QVERIFY(m.arsivdeMi(oburu));
        QVERIFY(!m.arsivdeMi(oksuz));
        QCOMPARE(m.uyeler(oksuz), QStringList{a});
        QCOMPARE(m.ozellikler(oksuz).value(u"okur_lugat"_s).toBool(), true);
        QCOMPARE(m.acilanSayisi(), 1);
        QCOMPARE(c.lugatHazirla(), oksuz);
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiLugat() { return new TstAnytypeLugat; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(TstAnytypeLugat)
#endif
#include "tst_anytype_lugat.moc"
