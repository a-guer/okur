// Kelime sayfası yazıcı, motorsuz (Aşama 2 Görev 5): eşleme kaydının biçimi, KelimeYazici::hesapla'nın kuralları (sahte sayfa
// üzerinde yürütücüyle: ilk yazım, değişmeyen sayfa, yeni bakış, `after` çapası, kullanıcı blokları ve girintili kullanıcı
// bloğu, elle değişen anlam, motor kanonikleştirmesi, elle değişen ad, Kubbealtı önbelleği olmayan cihaz, bozuk ve yeni sürüm
// kayıt, yarıda kalan ekleme) ve sahte HTTP ile yaz()'ın akışı (arama gecikmesi, arşivlenmiş sayfa, yazım kapısı, Lügat bayrağı,
// Idempotency-Key). Çift kelime sayfası birleştirmesinin kayıt kapısı da burada (motorlu eşi tst_anytype_kelime_motor).

#include <QtTest>

#include "arayuz/AnytypeServisi.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahteSayfa.h"
#include "yardimci/SozlukTohumu.h"

#include <QDir>
#include <QJsonDocument>
#include <QMutex>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
using kelam::sinama::SahteHttpSunucusu;
using kelam::anytype::ortak::kanonikKur;
// Saf hesap ve sahte sayfaya yazım kayitli:: üzerinden: ortak üreticide (tst_anytype_ortak) kelime_yazici.json örneği olur.
namespace kayitli = kelam::anytype::ortak::kayitli;

namespace {

QString gri(const QString& m) { return u"<font color=\"grey\">%1</font>"_s.arg(m); }

PlanBlogu pb(const QString& k, const QString& tur, const QString& metin)
{
    return PlanBlogu{k, QJsonObject{{u"type"_s, tur}, {u"text"_s, metin}}};
}

QString yerMetni(const QString& y) { return u"Sözler · Birinci Söz — “%1” "_s.arg(y) + gri(u"· 14 Ara 2026"_s); }

struct PlanAyari {
    QStringList anlamlar{u"doğruluk"_s, u"gerçeklik"_s};
    QStringList yerler{u"b2"_s, u"b1"_s};
    bool kubbealti = false;
    QString ad = u"hakikat"_s;
    int bakis = 2;
    QString sonBakis = u"2026-12-14T06:05:00Z"_s;
};

// "hakikat" sayfasının planı (KelimeSayfasiPlani düzeni: Herkul, TDV, [Kubbealtı], Geçtiği yerler).
KelimeSayfasiPlani plan(const PlanAyari& a = {})
{
    KelimeSayfasiPlani p;
    p.ad = a.ad;
    p.okurBloklari << pb(u"bas:herkul"_s, u"heading_3"_s, u"Herkul anlamı"_s);
    for (const QString& x : a.anlamlar) p.okurBloklari << pb(u"herkul:"_s + x, u"paragraph"_s, x + u" "_s + gri(u"· 3 kez"_s));
    p.okurBloklari << pb(u"bas:tdv"_s, u"heading_3"_s, u"TDV"_s) << pb(u"tdv:t1:baslik"_s, u"paragraph"_s, u"**Hakikat**"_s)
                   << pb(u"tdv:t1:tanim"_s, u"paragraph"_s, u"Gerçek olan, doğru."_s);
    if (a.kubbealti)
        p.okurBloklari << pb(u"bas:kubbealti"_s, u"heading_3"_s, u"Kubbealtı"_s)
                       << pb(u"kub:k1:baslik"_s, u"paragraph"_s, u"**hakikat**"_s)
                       << pb(u"kub:k1:1"_s, u"numbered_list_item"_s, u"Gerçek, doğru olan."_s);
    if (!a.yerler.isEmpty()) {
        p.okurBloklari << pb(u"bas:yerler"_s, u"heading_3"_s, u"Geçtiği yerler"_s);
        for (const QString& y : a.yerler) p.okurBloklari << pb(u"yer:"_s + y, u"paragraph"_s, yerMetni(y));
    }
    p.ozellikler = QJsonObject{{u"name"_s, a.ad}, {u"okur_kelime_anahtari"_s, u"hakikat"_s}, {u"okur_tdv_listesi"_s, true},
        {u"okur_favori"_s, false}, {u"okur_ilk_bakis"_s, u"2026-12-01T10:00:00Z"_s}, {u"okur_son_bakis"_s, a.sonBakis},
        {u"okur_bakis_sayisi"_s, a.bakis}};
    return p;
}

// Oluşturulmuş (nesneOlustur'un yazdığı ad ve anahtarla) boş Kelime sayfası.
SahteSayfa yeniSayfa()
{
    SahteSayfa s;
    s.ozellikler = QJsonObject{{u"name"_s, u"hakikat"_s}, {u"okur_kelime_anahtari"_s, u"hakikat"_s}};
    return s;
}

KelimeEslemesi kaydi(const SahteSayfa& s) { return KelimeEslemesi::coz(s.ozellikler.value(KelimeEslemesi::OZELLIK).toString()); }

bool yaz(SahteSayfa& s, const KelimeSayfasiPlani& p, KelimeYazici::Sonuc* sonuc = nullptr,
    const std::function<bool()>& lugat = {}, const QSet<QString>& yazilislar = {u"hakikat"_s})
{
    KelimeYazici::SayfaGirdisi g;
    g.yazilislar = yazilislar;
    g.lugataEkle = lugat;
    const SayfaYazici::YerelDefter d = defteri(s);
    g.defter = &d;
    KelimeYazici::Sonuc yerel;
    QString hata;
    const bool tamam = kayitli::kelimeSayfayiYaz(s, p, g, sonuc ? sonuc : &yerel, &hata);
    if (!tamam && !hata.isEmpty()) qWarning().noquote() << "sayfayiYaz:" << hata;
    return tamam;
}

QStringList metinler(SahteSayfa& s)
{
    QStringList l;
    for (const QJsonValue& v : s.bloklarListesi()) l << v.toObject().value(u"text"_s).toString();
    return l;
}

QStringList planMetinleri(const KelimeSayfasiPlani& p)
{
    QStringList l;
    for (const PlanBlogu& b : p.okurBloklari) l << b.blok.value(u"text"_s).toString();
    return l;
}

// Yamalardaki işlemler (sırayla), türe göre süzülmüş.
QList<QJsonObject> islemleri(const SahteSayfa& s, const QString& tur, int ilkYama = 0)
{
    QList<QJsonObject> l;
    for (int i = ilkYama; i < s.yamalar.size(); ++i)
        for (const QJsonValue& v : s.yamalar[i])
            if (v.toObject().value(u"op"_s).toString() == tur) l << v.toObject();
    return l;
}

QList<QJsonObject> hesapIslemleri(const KelimeYazimi& y, const QString& tur)
{
    QList<QJsonObject> l;
    for (const QJsonObject& o : y.islemler)
        if (o.value(u"op"_s).toString() == tur) l << o;
    return l;
}

// ---- sahte motor (JSON API): nesneler, arama, Lügat üyeliği ----
struct SahteMotor {
    QMutex kilit;
    QHash<QString, QJsonObject> nesneler;   // id → {"id","properties","blocks","archived"?, "collection_items"?}
    QJsonArray arama;                       // arama sonucu satırları
    int sayac = 0;
    bool lugatBozuk = false;                // Lügat araması (okur_lugat süzgeci) HTTP 500
    bool eklemeBozuk = false;               // koleksiyona add_items HTTP 500

    // Okur'un kurduğu (kurulu) Lügat koleksiyonu.
    void lugatAc(const QString& id)
    {
        const QJsonArray g{QJsonDocument::fromJson(R"({"id":"default","name":"Kelimelerim","filters":[],
                "sorts":[{"id":"s1","property":"okur_son_bakis","direction":"desc"}]})").object(),
            QJsonDocument::fromJson(R"({"id":"tdv1","name":"TDV Listesi","filters":[{"id":"f1","property":"okur_tdv_listesi",
                "condition":"equal","value":true}],"sorts":[{"id":"s2","property":"okur_son_bakis","direction":"desc"}]})").object()};
        nesneler.insert(id, QJsonObject{{u"id"_s, id}, {u"type"_s, u"collection"_s},
            {u"properties"_s, QJsonObject{{u"name"_s, u"Lügat"_s}, {u"okur_lugat"_s, true}, {u"okur_lugat_kurulum"_s, 1}}},
            {u"blocks"_s, QJsonArray{QJsonObject{{u"id"_s, u"dataview"_s}, {u"type"_s, u"dataview"_s}, {u"views"_s, g}}}},
            {u"collection_items"_s, QJsonArray{}}});
    }

    SahteHttpSunucusu::Yanit isle(const SahteHttpSunucusu::Istek& r)
    {
        QMutexLocker l(&kilit);
        const QString yol = QString::fromUtf8(r.yol).section(u'?', 0, 0);
        const QJsonObject govde = QJsonDocument::fromJson(r.govde).object();
        if (r.yontem == "POST" && yol.endsWith(u"/search"_s)) {
            if (govde.value(u"filter"_s).toString().contains(u"okur_lugat"_s)) {
                if (lugatBozuk) return {500, R"({"code":"internal","message":"sınama"})"};
                QJsonArray d;
                if (!govde.value(u"filter"_s).toString().contains(u"is_archived = true"_s))
                    for (auto it = nesneler.cbegin(); it != nesneler.cend(); ++it)
                        if (it->value(u"properties"_s).toObject().value(u"okur_lugat"_s).toBool() && !it->value(u"archived"_s).toBool())
                            d << QJsonObject{{u"id"_s, it.key()}, {u"type"_s, u"collection"_s}};
                return {200, QJsonDocument(QJsonObject{{u"data"_s, d}, {u"has_more"_s, false}}).toJson(QJsonDocument::Compact)};
            }
            return {200, QJsonDocument(QJsonObject{{u"data"_s, arama}, {u"has_more"_s, false}}).toJson(QJsonDocument::Compact)};
        }
        if (r.yontem == "POST" && yol.endsWith(u"/objects"_s)) {
            const QString id = u"yeni%1"_s.arg(++sayac);
            nesneler.insert(id, QJsonObject{{u"id"_s, id}, {u"properties"_s, govde.value(u"properties"_s)}, {u"blocks"_s, QJsonArray{}}});
            return {200, QJsonDocument(QJsonObject{{u"id"_s, id}}).toJson(QJsonDocument::Compact)};
        }
        static const QRegularExpression nesneYolu(u"/objects/([^/]+)$"_s);
        const auto m = nesneYolu.match(yol);
        if (!m.hasMatch()) return {404, R"({"code":"not_found"})"};
        const QString id = QUrl::fromPercentEncoding(m.captured(1).toUtf8());
        if (!nesneler.contains(id)) return {404, R"({"code":"object_not_found","message":"yok"})"};
        QJsonObject& n = nesneler[id];
        if (r.yontem == "GET" && n.value(u"bozuk"_s).toBool()) return {502, R"({"code":"bad_gateway","message":"upstream 404"})"};
        if (r.yontem == "GET") return {200, QJsonDocument(QJsonObject{{u"object"_s, n}, {u"etag"_s, u"e1"_s}}).toJson(QJsonDocument::Compact)};
        if (r.yontem == "PATCH") {
            if (n.value(u"archived"_s).toBool()) return {409, R"({"code":"object_archived"})"};
            if (eklemeBozuk && r.govde.contains("add_items")) return {500, R"({"code":"internal","message":"sınama"})"};
            QJsonObject olusan;
            QJsonArray bloklar = n.value(u"blocks"_s).toArray();
            const QJsonArray ops = govde.value(u"ops"_s).toArray();
            for (int i = 0; i < ops.size(); ++i) {
                const QJsonObject op = ops[i].toObject();
                const QString t = op.value(u"op"_s).toString();
                if (t == u"set_properties"_s) {
                    QJsonObject p = n.value(u"properties"_s).toObject();
                    const QJsonObject set = op.value(u"set"_s).toObject();
                    for (auto it = set.begin(); it != set.end(); ++it) p.insert(it.key(), it.value());
                    n.insert(u"properties"_s, p);
                } else if (t == u"add_items"_s || t == u"remove_items"_s) {
                    QStringList u;
                    for (const QJsonValue& v : n.value(u"collection_items"_s).toArray()) u << v.toString();
                    for (const QJsonValue& v : op.value(u"items"_s).toArray())
                        if (t == u"add_items"_s && !u.contains(v.toString()))
                            u << v.toString();
                        else if (t == u"remove_items"_s)
                            u.removeAll(v.toString());
                    n.insert(u"collection_items"_s, QJsonArray::fromStringList(u));
                } else if (t == u"insert_blocks"_s) {
                    const QJsonArray yeni = op.value(u"blocks"_s).toArray();
                    for (int j = 0; j < yeni.size(); ++j) {
                        QJsonObject b = yeni[j].toObject();
                        const QString bid = u"x%1"_s.arg(++sayac);
                        b.insert(u"id"_s, bid);
                        bloklar << b;
                        olusan.insert(u"ops[%1].blocks[%2]"_s.arg(i).arg(j), bid);
                    }
                }
            }
            n.insert(u"blocks"_s, bloklar);
            return {200, QJsonDocument(QJsonObject{{u"etag"_s, u"e2"_s}, {u"created_blocks"_s, olusan}}).toJson(QJsonDocument::Compact)};
        }
        if (r.yontem == "DELETE") {
            n.insert(u"archived"_s, true);
            return {200, "{}"};
        }
        return {400, R"({"code":"bad_request"})"};
    }
};

struct SahteOrtam {
    SahteMotor motor;
    SahteHttpSunucusu sunucu{[this](const SahteHttpSunucusu::Istek& r) { return motor.isle(r); }};
    AnytypeIstemcisi istemci;
    QHash<QString, QString> durum;
    bool izin = true;
    SahteOrtam() { istemci.jsonApiBagla(sunucu.adres(), "k"); }
    KelimeYazici::Baglam baglam(const QString& lugat = {})
    {
        KelimeYazici::Baglam b;
        b.durumOku = [this](const QString& a) -> std::optional<QString> {
            if (!durum.contains(a)) return std::nullopt;
            return durum.value(a);
        };
        b.durumYaz = [this](const QString& a, const QString& d) {
            if (d.isEmpty())
                durum.remove(a);
            else
                durum.insert(a, d);
        };
        b.yazimIzni = [this] { return izin; };
        b.saat = [] { return qint64(1'765'000'000'000); };
        b.lugat = lugat;
        return b;
    }
    QList<SahteHttpSunucusu::Istek> istekler(const QByteArray& yontem, const QString& yolParcasi = {})
    {
        QList<SahteHttpSunucusu::Istek> l;
        for (const SahteHttpSunucusu::Istek& r : sunucu.istekler())
            if (r.yontem == yontem && (yolParcasi.isEmpty() || QString::fromUtf8(r.yol).contains(yolParcasi))) l << r;
        return l;
    }
};

KelimeGirdisi girdi(qint64 sonBakis = 200)
{
    KelimeGirdisi g;
    g.anahtar = u"k"_s;
    g.gorunen = u"k"_s;
    g.yazilislar = {u"k"_s};
    g.ilkBakis = 100;
    g.sonBakis = sonBakis;
    g.bakisSayisi = 1;
    return g;
}

KelimeSayfasiPlani bosPlan()
{
    KelimeSayfasiPlani p;
    p.ad = u"k"_s;
    return p;
}

}  // namespace

namespace {

// Servis iş parçacığında koşan AnytypeServisi (tst_anytype_lugat'taki düzenek).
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
};

}  // namespace

class TstAnytypeKelime : public QObject {
    Q_OBJECT

private slots:
    // ------------------------------------------------------------------------------------------------------- kayıt biçimi
    void test_esleme_bicimi()
    {
        KelimeEslemesi k;
        k.bloklar = {{u"bas:herkul"_s, u"b1"_s}, {u"herkul:a"_s, u"b2"_s}};
        k.metinOzet = {{u"b1"_s, u"0123abcd"_s}};
        k.uretimOzet = {{u"b1"_s, u"0123456789ab"_s}};
        EslemeKaydi::Not n;
        n.bloklar = {u"n1"_s};
        n.ozet = u"z"_s;
        n.zaman = 5;
        n.hlc = u"h"_s;
        k.notlar.insert(u"not1"_s, n);
        k.ozellikler = QJsonObject{{u"name"_s, u"hakikat"_s}};
        k.yazilislar = {u"hakikatin"_s, u"hakikat"_s};
        k.lugat = true;
        const QString metin = k.yaz();
        QCOMPARE(metin,
            uR"({"bloklar":{"bas:herkul":"b1","herkul:a":"b2"},"lugat":true,"metinOzet":{"b1":"0123abcd"},)"
            uR"("notlar":{"not1":{"b":["n1"],"h":"h","t":5,"z":"z"}},"ozellikler":{"name":"hakikat"},"s":1,"tur":"kelime",)"
            uR"("uretimOzet":{"b1":"0123456789ab"},"yazilislar":["hakikat","hakikatin"]})"_s);
        const KelimeEslemesi c = KelimeEslemesi::coz(metin);
        QVERIFY(!c.bozuk && !c.yeniSurum);
        QCOMPARE(c.yaz(), metin);
        QVERIFY(!metin.contains(u"elle"_s) && !metin.contains(u"\"ta\""_s));   // boş elle/ta yazılmaz
        k.elle = {u"name"_s};
        k.tasinan.insert(u"F"_s, QMap<QString, QString>{{u"x"_s, u"abc"_s}});
        QCOMPARE(KelimeEslemesi::coz(k.yaz()), k);
        // Boş metin: boş kayıt (sayfa henüz yazılmamış), bozuk değil.
        QVERIFY(!KelimeEslemesi::coz(QString()).bozuk);
        // Bozuk ya da eksik: boş kayıt + bozuk, istisna yok.
        for (const QString& b : {u"{bozuk"_s, u"[]"_s, u"{\"s\":1}"_s, u"{\"s\":1,\"tur\":\"kitap\"}"_s,
                 uR"({"s":1,"tur":"kelime","bloklar":{"a":1},"metinOzet":{},"uretimOzet":{},"notlar":{},"ozellikler":{},"yazilislar":[]})"_s,
                 uR"({"s":0,"tur":"kelime","bloklar":{},"metinOzet":{},"uretimOzet":{},"notlar":{},"ozellikler":{},"yazilislar":[]})"_s}) {
            const KelimeEslemesi x = KelimeEslemesi::coz(b);
            QVERIFY2(x.bozuk && !x.yeniSurum && x.bloklar.isEmpty(), qPrintable(b));
        }
        // K36: daha yeni sürüm.
        const KelimeEslemesi y = KelimeEslemesi::coz(uR"({"s":2,"tur":"kelime","yeni":1})"_s);
        QVERIFY(y.yeniSurum && !y.bozuk);
    }

    void test_tekrar_anahtari()
    {
        QCOMPARE(kayitli::tekrarAnahtari(u"hakikat"_s), u"okur-kelime:hakikat"_s);
        QCOMPARE(kayitli::tekrarAnahtari(u"şükür"_s), u"okur-kelime:%C5%9F%C3%BCk%C3%BCr"_s);
        QCOMPARE(kayitli::tekrarAnahtari(u"a b:c"_s), u"okur-kelime:a%20b%3Ac"_s);
        QCOMPARE(kayitli::tekrarAnahtari(u"k"_s, u"eski"_s), u"okur-kelime:k:eski"_s);
        const QString uzun(120, u'ş');   // 120 × 6 bayt kodlanınca 720
        const QString h = kayitli::tekrarAnahtari(uzun);
        QCOMPARE(h, u"okur-kelime:h:"_s + QString::fromLatin1(QCryptographicHash::hash(uzun.toUtf8(), QCryptographicHash::Sha256).toHex()));
        const QString orta(40, u'ş');   // 240 bayt: tek başına sığar, eskiyle sığmaz
        QVERIFY(kayitli::tekrarAnahtari(orta).size() <= KelimeYazici::TEKRAR_SINIRI);
        const QString eskili = kayitli::tekrarAnahtari(orta, u"bafyreieskikimlik"_s);
        QCOMPARE(eskili, u"okur-kelime:h:"_s
                + QString::fromLatin1(QCryptographicHash::hash((orta + u":bafyreieskikimlik"_s).toUtf8(), QCryptographicHash::Sha256).toHex()));
        for (const QString& a : {h, eskili, kayitli::tekrarAnahtari(u"şükür"_s)}) {
            QVERIFY(a.size() >= 1 && a.size() <= 255);
            for (const QChar c : a) QVERIFY(c.unicode() > 0x20 && c.unicode() < 0x7f);
        }
    }

    // ---------------------------------------------------------------------------------------------------------- hesapla
    void test_ilk_yazim_kelime()
    {
        SahteSayfa s = yeniSayfa();
        const KelimeSayfasiPlani p = plan();
        QVERIFY(yaz(s, p));
        QCOMPARE(metinler(s), planMetinleri(p));
        QCOMPARE(s.eklemeSayisi, 1);   // ardışık yeni bloklar tek insert_blocks
        QCOMPARE(s.eklemeler.first(), (QJsonObject{{u"position"_s, u"last"_s}}));
        const KelimeEslemesi k = kaydi(s);
        QVERIFY(!k.bozuk);
        QCOMPARE(k.bloklar.size(), p.okurBloklari.size());
        for (const PlanBlogu& b : p.okurBloklari) {
            const QString id = k.bloklar.value(b.k);
            QVERIFY2(s.d.contains(id), qPrintable(b.k));
            QCOMPARE(k.uretimOzet.value(id), EslemeKaydi::uretimOzeti(b.blok));
            QCOMPARE(k.metinOzet.value(id), EslemeKaydi::metinOzeti(s.metni(id)));
        }
        QCOMPARE(k.ozellikler, p.ozellikler);
        QCOMPARE(k.yazilislar, QStringList{u"hakikat"_s});
        for (auto it = p.ozellikler.begin(); it != p.ozellikler.end(); ++it) QCOMPARE(s.ozellikler.value(it.key()), it.value());
        // Ad ve anahtar oluşturmada yazılmıştı: set_properties'te yalnız öbürleri.
        const QJsonObject set = islemleri(s, u"set_properties"_s).first().value(u"set"_s).toObject();
        QVERIFY(!set.contains(u"name"_s) && !set.contains(u"okur_kelime_anahtari"_s));
        QVERIFY(set.contains(u"okur_bakis_sayisi"_s));
    }

    // Görev 6 denetimi M1 (b, c) ve M2 (Görev 8): yazılış kümesinin değişeni (büyüme ve küçülme) bildirilir; bağlantı değişimi
    // (yeni sayfa ya da büyüme) eskisi gibi. Yayılım kimlik aynıyken yalnız değişen yazılışlarla yapılır.
    void test_degisen_yazilislar()
    {
        SahteSayfa s = yeniSayfa();
        const KelimeSayfasiPlani p = plan();
        KelimeYazici::Sonuc so;
        QVERIFY(yaz(s, p, &so, {}, {u"hakikat"_s, u"hakikatin"_s}));
        QCOMPARE(so.degisenYazilislar, (QSet<QString>{u"hakikat"_s, u"hakikatin"_s}));
        KelimeYazici::Sonuc ku;   // bakış silindi: "hakikatin" düştü
        QVERIFY(yaz(s, p, &ku, {}, {u"hakikat"_s}));
        QVERIFY(!ku.baglantiDegisti);
        QCOMPARE(ku.degisenYazilislar, QSet<QString>{u"hakikatin"_s});
        KelimeYazici::Sonuc bu;   // yeni çekim
        QVERIFY(yaz(s, p, &bu, {}, {u"hakikat"_s, u"hakiki"_s}));
        QVERIFY(bu.baglantiDegisti);
        QCOMPARE(bu.degisenYazilislar, QSet<QString>{u"hakiki"_s});
        KelimeYazici::Sonuc ay;
        QVERIFY(yaz(s, p, &ay, {}, {u"hakikat"_s, u"hakiki"_s}));
        QVERIFY(ay.degisenYazilislar.isEmpty());
        QVERIFY(!ay.baglantiDegisti);

        // Yayılımın yazılışları: kimlik aynıyken yalnız değişenler; yeni kimlik, zorla (birleştirme) ya da yeni arşivde hepsi.
        const QSet<QString> hepsi{u"hakikat"_s, u"hakiki"_s};
        QCOMPARE(KelimeYazici::yayilimYazilislari(ku, hepsi, false), QSet<QString>{u"hakikatin"_s});
        QVERIFY(KelimeYazici::yayilimYazilislari(ay, hepsi, false).isEmpty());
        QCOMPARE(KelimeYazici::yayilimYazilislari(ay, hepsi, true), hepsi);
        KelimeYazici::Sonuc yeni = ku;
        yeni.yeniKimlik = true;
        QCOMPARE(KelimeYazici::yayilimYazilislari(yeni, hepsi, false), hepsi + QSet<QString>{u"hakikatin"_s});
        KelimeYazici::Sonuc arsiv;
        arsiv.arsivYeni = true;
        QCOMPARE(KelimeYazici::yayilimYazilislari(arsiv, hepsi, false), hepsi);
    }

    void test_degisiklik_yoksa_islem_yok()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const int yama = s.yamaSayisi, ekleme = s.eklemeSayisi;
        const QString kayit = s.ozellikler.value(KelimeEslemesi::OZELLIK).toString();
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.yamaSayisi, yama);
        QCOMPARE(s.eklemeSayisi, ekleme);
        QCOMPARE(s.ozellikler.value(KelimeEslemesi::OZELLIK).toString(), kayit);
        // Saf hesap da boş: kayıt aynı kalır.
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(), kaydi(s), s.bloklarListesi(), s.ozellikler);
        QVERIFY(y.islemler.isEmpty());
        QCOMPARE(y.yeniKayit, kaydi(s));
    }

    void test_yeni_bakis_yalniz_yerler_ve_ozellikler()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi k = kaydi(s);
        PlanAyari a;
        a.yerler = QStringList{u"b3"_s} + a.yerler;
        a.bakis = 3;
        a.sonBakis = u"2026-12-15T06:05:00Z"_s;
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(a), k, s.bloklarListesi(), s.ozellikler);
        const QList<QJsonObject> ekle = hesapIslemleri(y, u"insert_blocks"_s);
        QCOMPARE(ekle.size(), 1);
        QCOMPARE(ekle.first().value(u"after"_s).toString(), k.bloklar.value(u"bas:yerler"_s));   // en yeni yer başlığın ardına
        QCOMPARE(ekle.first().value(u"blocks"_s).toArray().size(), 1);
        QVERIFY(hesapIslemleri(y, u"update_block"_s).isEmpty());
        QVERIFY(hesapIslemleri(y, u"delete_block"_s).isEmpty());
        const QList<QJsonObject> set = hesapIslemleri(y, u"set_properties"_s);
        QCOMPARE(set.size(), 1);
        QCOMPARE(set.first().value(u"set"_s).toObject(),
            (QJsonObject{{u"okur_bakis_sayisi"_s, 3}, {u"okur_son_bakis"_s, u"2026-12-15T06:05:00Z"_s}}));
        QCOMPARE(y.islemler.size(), 2);
        QVERIFY(yaz(s, plan(a)));
        QCOMPARE(metinler(s), planMetinleri(plan(a)));
    }

    void test_yeni_blok_onceki_okur_blogunun_ardina()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi k = kaydi(s);
        PlanAyari a;
        a.anlamlar = QStringList{u"doğruluk"_s, u"hakikilik"_s, u"gerçeklik"_s};
        a.kubbealti = true;   // yeni bölüm: sonraki bölümün başlığının önüne
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(a), k, s.bloklarListesi(), s.ozellikler);
        const QList<QJsonObject> ekle = hesapIslemleri(y, u"insert_blocks"_s);
        QCOMPARE(ekle.size(), 2);
        QCOMPARE(ekle[0].value(u"after"_s).toString(), k.bloklar.value(u"herkul:doğruluk"_s));
        QCOMPARE(ekle[0].value(u"blocks"_s).toArray().first().toObject().value(u"text"_s).toString(), u"hakikilik "_s + gri(u"· 3 kez"_s));
        QCOMPARE(ekle[1].value(u"before"_s).toString(), k.bloklar.value(u"bas:yerler"_s));
        QCOMPARE(ekle[1].value(u"blocks"_s).toArray().size(), 3);
        QVERIFY(yaz(s, plan(a)));
        QCOMPARE(metinler(s), planMetinleri(plan(a)));
        // Bölümün ilk bloğu yeni: başlığın ardına.
        a.anlamlar.prepend(u"asıl"_s);
        const KelimeYazimi y2 = kayitli::kelimeHesapla(plan(a), kaydi(s), s.bloklarListesi(), s.ozellikler);
        QCOMPARE(hesapIslemleri(y2, u"insert_blocks"_s).first().value(u"after"_s).toString(), kaydi(s).bloklar.value(u"bas:herkul"_s));
    }

    void test_kullanici_blogu_korunur()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi k = kaydi(s);
        const QString bas = s.kullaniciEkle(QJsonObject{{u"position"_s, u"first"_s}}, u"Sayfanın başı"_s);
        const QString ara = s.kullaniciEkle(QJsonObject{{u"after"_s, k.bloklar.value(u"tdv:t1:tanim"_s)}}, u"TDV'den sonra"_s);
        const QString son = s.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Sayfanın sonu"_s);
        PlanAyari a;
        a.anlamlar = QStringList{u"doğruluk"_s};   // bir anlam düşer
        a.yerler = QStringList{u"b3"_s, u"b2"_s};  // bir yer eklenir, biri düşer
        const int yama = int(s.yamalar.size());
        QVERIFY(yaz(s, plan(a)));
        for (const auto& [id, metin] : {std::pair{bas, u"Sayfanın başı"_s}, {ara, u"TDV'den sonra"_s}, {son, u"Sayfanın sonu"_s}}) {
            QCOMPARE(s.metni(id), metin);
            for (int i = yama; i < s.yamalar.size(); ++i)
                for (const QJsonValue& v : s.yamalar[i]) QVERIFY(v.toObject().value(u"id"_s).toString() != id);
        }
        QCOMPARE(s.kok.first(), bas);
        QCOMPARE(s.kok.last(), son);
        QVERIFY(!s.d.contains(k.bloklar.value(u"herkul:gerçeklik"_s)));
        QVERIFY(!s.d.contains(k.bloklar.value(u"yer:b1"_s)));
        QVERIFY(!kaydi(s).bloklar.contains(u"yer:b1"_s));
    }

    void test_kullanici_cocugu_silinmez()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi k = kaydi(s);
        const QString yer = k.bloklar.value(u"yer:b1"_s);
        const QString cocuk = s.kullaniciEkle(QJsonObject{{u"inside"_s, yer}, {u"position"_s, u"last"_s}}, u"Burada şunu düşündüm"_s);
        PlanAyari a;
        a.yerler = QStringList{u"b2"_s};   // b1 düşer: altında kullanıcı bloğu var
        a.anlamlar = QStringList{u"doğruluk"_s};   // bu düşen blok çocuksuz: silinir
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(a), k, s.bloklarListesi(), s.ozellikler);
        for (const QJsonObject& o : hesapIslemleri(y, u"delete_block"_s)) {
            QVERIFY(o.value(u"id"_s).toString() != yer);
            QVERIFY(!o.contains(u"recursive"_s));
        }
        QCOMPARE(hesapIslemleri(y, u"delete_block"_s).size(), 1);
        QCOMPARE(y.yeniKayit.bloklar.value(u"yer:b1"_s), yer);   // kayıtta bekler
        QVERIFY(yaz(s, plan(a)));
        QVERIFY(s.d.contains(yer));
        QCOMPARE(s.metni(cocuk), u"Burada şunu düşündüm"_s);
        QCOMPARE(s.d.value(cocuk).ebeveyn, yer);
        QCOMPARE(kaydi(s).bloklar.value(u"yer:b1"_s), yer);
        // Kullanıcı çocuğu kaldırınca sonraki yazım bloğu siler.
        s.d[yer].cocuk.clear();
        s.d.remove(cocuk);
        QVERIFY(yaz(s, plan(a)));
        QVERIFY(!s.d.contains(yer));
        QVERIFY(!kaydi(s).bloklar.contains(u"yer:b1"_s));
    }

    void test_elle_degisen_anlam_aslina_doner()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const QString id = kaydi(s).bloklar.value(u"herkul:doğruluk"_s);
        const QString asil = s.metni(id);
        s.d[id].alan[u"text"_s] = u"benim anlamım"_s;
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(), kaydi(s), s.bloklarListesi(), s.ozellikler);
        QCOMPARE(y.islemler.size(), 1);
        QCOMPARE(y.islemler.first().value(u"op"_s).toString(), u"update_block"_s);
        QCOMPARE(y.islemler.first().value(u"id"_s).toString(), id);
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.metni(id), asil);
        const int yama = s.yamaSayisi;
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.yamaSayisi, yama);
    }

    // R14: motor yazılanı kanonikleştirse de (geri okunan metin farklı) blok değişmiş sayılmaz.
    void test_kanonik_fark_degisiklik_sayilmaz()
    {
        SahteSayfa s = yeniSayfa();
        kanonikKur(s, {u"kalin"_s, u"gri888"_s});   // OrtakSenaryo.h: adlandırılmış kural, örnek kelime_yazici.json'a girer
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.metni(kaydi(s).bloklar.value(u"tdv:t1:baslik"_s)), u"<b>Hakikat</b>"_s);
        const int yama = s.yamaSayisi, ekleme = s.eklemeSayisi;
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.yamaSayisi, yama);
        QCOMPARE(s.eklemeSayisi, ekleme);
    }

    void test_ad_elle_degisirse_yazilmaz()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        s.ozellikler[u"name"_s] = u"Hakikat (benim)"_s;
        s.ozellikler[u"okur_favori"_s] = true;
        PlanAyari a;
        a.ad = u"Hakîkat"_s;   // plan da değişti: yine yazılmaz
        a.bakis = 5;
        QVERIFY(yaz(s, plan(a)));
        QCOMPARE(s.ozellikler.value(u"name"_s).toString(), u"Hakikat (benim)"_s);
        QCOMPARE(s.ozellikler.value(u"okur_favori"_s).toBool(), true);
        QCOMPARE(s.ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 5);
        const KelimeEslemesi k = kaydi(s);
        QVERIFY(k.elle.contains(u"name"_s));
        QVERIFY(k.elle.contains(u"okur_favori"_s));
        QVERIFY(!k.ozellikler.contains(u"name"_s));
        // Kullanıcı eski değere dönse de Okur bir daha yazmaz.
        s.ozellikler[u"name"_s] = u"hakikat"_s;
        a.ad = u"HAKİKAT"_s;
        QVERIFY(yaz(s, plan(a)));
        QCOMPARE(s.ozellikler.value(u"name"_s).toString(), u"hakikat"_s);
    }

    // Motorun okuduğu biçim (tarih, sayı, boş checkbox) elle değişiklik sayılmaz.
    void test_ozellik_bicim_farki_elle_sayilmaz()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        s.ozellikler[u"okur_ilk_bakis"_s] = u"2026-12-01T13:00:00+03:00"_s;
        s.ozellikler[u"okur_bakis_sayisi"_s] = 2.0;
        s.ozellikler.remove(u"okur_favori"_s);   // false okunmayabilir
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(), kaydi(s), s.bloklarListesi(), s.ozellikler);
        QVERIFY(y.yeniKayit.elle.isEmpty());
        QVERIFY(hesapIslemleri(y, u"set_properties"_s).isEmpty());
    }

    void test_kubbealti_kaydi_yoksa_bloklar_kalir()
    {
        SahteSayfa s = yeniSayfa();
        PlanAyari a;
        a.kubbealti = true;
        QVERIFY(yaz(s, plan(a)));
        const KelimeEslemesi k = kaydi(s);
        // Bu cihazda Kubbealtı önbelleği yok: plan o bölümü vermez, korunacaklara koyar.
        a.kubbealti = false;
        KelimeSayfasiPlani p = plan(a);
        p.korunacakOnekler = {u"kub:k1:"_s, u"bas:kubbealti"_s};
        const KelimeYazimi y = kayitli::kelimeHesapla(p, k, s.bloklarListesi(), s.ozellikler);
        QVERIFY(y.islemler.isEmpty());
        for (const QString& kk : {u"bas:kubbealti"_s, u"kub:k1:baslik"_s, u"kub:k1:1"_s})
            QCOMPARE(y.yeniKayit.bloklar.value(kk), k.bloklar.value(kk));
        // Elle değiştirilse de korunacak blok güncellenmez.
        s.d[k.bloklar.value(u"kub:k1:1"_s)].alan[u"text"_s] = u"değişti"_s;
        QVERIFY(yaz(s, p));
        QCOMPARE(s.metni(k.bloklar.value(u"kub:k1:1"_s)), u"değişti"_s);
        QCOMPARE(kaydi(s).bloklar.value(u"kub:k1:1"_s), k.bloklar.value(u"kub:k1:1"_s));
    }

    // K35: bozuk kayıt: Okur blokları imzayla geri sahiplenilir (çoğaltılmaz), kullanıcı blokları kalır.
    void test_bozuk_esleme_onarir()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi eski = kaydi(s);
        const QString kullanici = s.kullaniciEkle(QJsonObject{{u"after"_s, eski.bloklar.value(u"bas:tdv"_s)}}, u"Benim satırım"_s);
        const QString elle = eski.bloklar.value(u"herkul:gerçeklik"_s);
        s.d[elle].alan[u"text"_s] = u"gerçeklik — benim yorumum"_s;   // imzası tutmaz: kullanıcınındır
        s.ozellikler[KelimeEslemesi::OZELLIK] = u"{bozuk"_s;
        const int once = int(s.d.size());
        QVERIFY(yaz(s, plan()));
        QCOMPARE(int(s.d.size()), once + 1);   // yalnız imzası tutmayan anlam yeniden eklendi
        QCOMPARE(s.metni(kullanici), u"Benim satırım"_s);
        QCOMPARE(s.metni(elle), u"gerçeklik — benim yorumum"_s);
        const KelimeEslemesi k = kaydi(s);
        QVERIFY(!k.bozuk);
        for (const PlanBlogu& b : plan().okurBloklari)
            if (b.k != u"herkul:gerçeklik"_s) QCOMPARE(k.bloklar.value(b.k), eski.bloklar.value(b.k));
        QVERIFY(!k.kimlikler().contains(kullanici));
        QVERIFY(!k.kimlikler().contains(elle));
        for (const QJsonObject& o : islemleri(s, u"delete_block"_s)) QVERIFY(o.value(u"id"_s).toString() != kullanici);
        const int yama = s.yamaSayisi;
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.yamaSayisi, yama);
    }

    void test_yeni_surum_kelime_kaydi_yazilmaz()
    {
        SahteSayfa s = yeniSayfa();
        s.ozellikler[KelimeEslemesi::OZELLIK] = uR"({"s":2,"tur":"kelime","bloklar":{}})"_s;
        KelimeYazici::Sonuc sonuc;
        QVERIFY(!yaz(s, plan(), &sonuc, [] { return true; }));
        QVERIFY(sonuc.guncelle);
        QCOMPARE(s.yamaSayisi, 0);
        QCOMPARE(s.eklemeSayisi, 0);
    }

    // Eklemenin yanıtı kaybolur (motor uyguladı): sonraki yazım blokları niyetle bulur, ikilemez.
    void test_yarida_kalan_ekleme_ikilenmez()
    {
        SahteSayfa s = yeniSayfa();
        s.ekleHatasi = 1;
        s.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QVERIFY(!yaz(s, plan()));
        QCOMPARE(int(s.d.size()), int(plan().okurBloklari.size()));
        QVERIFY(yaz(s, plan()));
        QCOMPARE(int(s.d.size()), int(plan().okurBloklari.size()));
        QCOMPARE(metinler(s), planMetinleri(plan()));
        QCOMPARE(kaydi(s).bloklar.size(), plan().okurBloklari.size());
        QVERIFY(s.defter.value(u"yetim"_s).isEmpty());
        // Eksik kimlikli yanıt da.
        SahteSayfa t = yeniSayfa();
        t.ekleHatasi = 1;
        t.ekleKesintisi = SahteSayfa::Kesinti::EksikKimlik;
        QVERIFY(!yaz(t, plan()));
        QVERIFY(yaz(t, plan()));
        QCOMPARE(int(t.d.size()), int(plan().okurBloklari.size()));
    }

    // Kayıtta olup blokları sayfadan silinmiş not Görev 7'ye bildirilir; notun blokları işlem almaz.
    void test_silinen_not_bildirilir()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        KelimeEslemesi k = kaydi(s);
        const QString n1 = s.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"not bir"_s);
        EslemeKaydi::Not a, b;
        a.bloklar = {n1};
        b.bloklar = {u"yok1"_s};
        k.notlar.insert(u"not-a"_s, a);
        k.notlar.insert(u"not-b"_s, b);
        s.ozellikler[KelimeEslemesi::OZELLIK] = k.yaz();
        KelimeYazici::Sonuc sonuc;
        QVERIFY(yaz(s, plan(), &sonuc));
        QCOMPARE(sonuc.silinenNotlar, QStringList{u"not-b"_s});
        QCOMPARE(s.metni(n1), u"not bir"_s);
        QVERIFY(kaydi(s).notlar.contains(u"not-a"_s));
    }

    // ---------------------------------------------------------------------------------------------------- yaz (sahte HTTP)
    // C11, A2-3: arama boş, yerel kimlik canlı → o kullanılır, oluşturulmaz.
    void test_arama_gecikmesi_arsiv_sayilmaz()
    {
        SahteOrtam o;
        o.motor.nesneler.insert(u"p1"_s, QJsonObject{{u"id"_s, u"p1"_s}, {u"properties"_s, QJsonObject{}}, {u"blocks"_s, QJsonArray{}}});
        o.durum.insert(KelimeYazici::durumAnahtari(u"k"_s), u"p1"_s);
        KelimeYazici y(o.baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata), qPrintable(hata));
        QCOMPARE(s.nesne, u"p1"_s);
        QVERIFY(!s.arsivde);
        QVERIFY(o.istekler("POST", u"/objects?"_s).isEmpty());
        QVERIFY(!o.istekler("PATCH", u"/objects/p1"_s).isEmpty());
        QCOMPARE(o.durum.value(KelimeYazici::durumAnahtari(u"k"_s)), u"p1"_s);
        QVERIFY(!o.durum.contains(KelimeYazici::durumAnahtari(u"k"_s) + u".arsiv"_s));
    }

    void test_arsivliyse_yeni_anahtarla_olusur()
    {
        SahteOrtam o;
        o.motor.nesneler.insert(u"eski"_s, QJsonObject{{u"id"_s, u"eski"_s}, {u"archived"_s, true}, {u"properties"_s, QJsonObject{}}});
        const QString anahtar = KelimeYazici::durumAnahtari(u"k"_s);
        o.durum.insert(anahtar, u"eski"_s);
        KelimeYazici y(o.baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        // Kullanıcı arşivledi: işaretlenir, oluşturulmaz.
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(200), bosPlan(), &s, &hata), qPrintable(hata));
        QVERIFY(s.arsivde);
        QVERIFY(s.arsivYeni);   // M1 (d): bağlantılar kitap sayfalarından bir kez kalksın
        QCOMPARE(o.durum.value(anahtar + u".arsiv"_s), u"200"_s);
        QVERIFY(o.istekler("POST", u"/objects?"_s).isEmpty());
        // Yeni bakış yok: yine oluşturulmaz.
        QVERIFY(y.yaz(o.istemci, u"a"_s, girdi(200), bosPlan(), &s, &hata));
        QVERIFY(s.arsivde);
        QVERIFY(!s.arsivYeni);
        QVERIFY(o.istekler("POST", u"/objects?"_s).isEmpty());
        // Yeni bakış: eski kimlikli anahtarla yeniden oluşur.
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(300), bosPlan(), &s, &hata), qPrintable(hata));
        const auto olustur = o.istekler("POST", u"/objects?"_s);
        QCOMPARE(olustur.size(), 1);
        QCOMPARE(olustur.first().basliklar.value("idempotency-key"), QByteArray("okur-kelime:k:eski"));
        const QJsonObject belge = QJsonDocument::fromJson(olustur.first().govde).object();
        QCOMPARE(belge.value(u"type"_s).toString(), u"okur_kelime"_s);
        QCOMPARE(belge.value(u"properties"_s).toObject().value(u"okur_kelime_anahtari"_s).toString(), u"k"_s);
        QCOMPARE(s.nesne, u"yeni1"_s);
        QVERIFY(s.baglantiDegisti);
        QVERIFY(s.yeniKimlik);
        QVERIFY(!s.arsivYeni);
        QCOMPARE(o.durum.value(anahtar), u"yeni1"_s);
        QVERIFY(!o.durum.contains(anahtar + u".arsiv"_s));
        // Hiç olmayan (silinmiş) nesne de arşiv sayılır; ilk sayfada anahtar yalnız kelime.
        SahteOrtam o2;
        o2.durum.insert(anahtar, u"kayip"_s);
        KelimeYazici y2(o2.baglam());
        QVERIFY(y2.yaz(o2.istemci, u"a"_s, girdi(200), bosPlan(), &s, &hata));
        QVERIFY(s.arsivde);
        QVERIFY(o2.istekler("POST", u"/objects?"_s).isEmpty());
        SahteOrtam o3;
        KelimeYazici y3(o3.baglam());
        QVERIFY(y3.yaz(o3.istemci, u"a"_s, girdi(200), bosPlan(), &s, &hata));
        QCOMPARE(o3.istekler("POST", u"/objects?"_s).first().basliklar.value("idempotency-key"), QByteArray("okur-kelime:k"));
    }

    void test_yazim_izni_yokken_olusturma_yok()
    {
        SahteOrtam o;
        o.izin = false;
        KelimeYazici y(o.baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY(!y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata));
        QVERIFY(!hata.isEmpty());
        QVERIFY(o.istekler("POST", u"/objects?"_s).isEmpty());
        // Var olan sayfaya da yazılmaz.
        o.motor.arama = QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}};
        o.motor.nesneler.insert(u"p1"_s, QJsonObject{{u"id"_s, u"p1"_s}, {u"properties"_s, QJsonObject{}}, {u"blocks"_s, QJsonArray{}}});
        QVERIFY(!y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata));
        QVERIFY(o.istekler("PATCH").isEmpty());
    }

    // K34: kayıtta "lugat" yokken Lügat'a eklenir, başarıda bayrak; kullanıcı çıkarırsa geri eklenmez.
    void test_lugat_bayragi()
    {
        SahteOrtam o;
        o.motor.arama = QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}};
        o.motor.nesneler.insert(u"p1"_s, QJsonObject{{u"id"_s, u"p1"_s}, {u"properties"_s, QJsonObject{}}, {u"blocks"_s, QJsonArray{}}});
        o.motor.nesneler.insert(u"L"_s, QJsonObject{{u"id"_s, u"L"_s}, {u"properties"_s, QJsonObject{}}, {u"collection_items"_s, QJsonArray{}}});
        KelimeYazici y(o.baglam(u"L"_s));
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata), qPrintable(hata));
        QCOMPARE(o.motor.nesneler.value(u"L"_s).value(u"collection_items"_s).toArray(), QJsonArray{u"p1"_s});
        const QString kayit = o.motor.nesneler.value(u"p1"_s).value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString();
        QVERIFY(KelimeEslemesi::coz(kayit).lugat);
        QCOMPARE(o.durum.value(KelimeYazici::durumAnahtari(u"k"_s)), u"p1"_s);
        // Kullanıcı Lügat'tan çıkardı: Okur geri eklemez (Lügat'a hiç istek yok).
        o.motor.nesneler[u"L"_s].insert(u"collection_items"_s, QJsonArray{});
        const int once = int(o.istekler("PATCH", u"/objects/L"_s).size()) + int(o.istekler("GET", u"/objects/L"_s).size());
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata), qPrintable(hata));
        QCOMPARE(int(o.istekler("PATCH", u"/objects/L"_s).size()) + int(o.istekler("GET", u"/objects/L"_s).size()), once);
        QVERIFY(o.motor.nesneler.value(u"L"_s).value(u"collection_items"_s).toArray().isEmpty());
        // Lügat yazımında da yazım kapısı (A2-16): kapalıyken eklenmez, bayrak konmaz.
        SahteOrtam o2;
        o2.motor.arama = o.motor.arama;
        o2.motor.nesneler.insert(u"p1"_s, QJsonObject{{u"id"_s, u"p1"_s}, {u"properties"_s, QJsonObject{}}, {u"blocks"_s, QJsonArray{}}});
        o2.motor.nesneler.insert(u"L"_s, o.motor.nesneler.value(u"L"_s));
        int soru = 0;
        KelimeYazici::Baglam b = o2.baglam(u"L"_s);
        b.yazimIzni = [&soru] {
            ++soru;
            return false;
        };
        KelimeYazici y2(b);
        QVERIFY(!y2.yaz(o2.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata));
        QVERIFY(soru >= 1);
        QVERIFY(o2.istekler("PATCH").isEmpty());
        QVERIFY(o2.istekler("GET", u"/objects/L"_s).isEmpty());
    }

    // Arama iki sayfa verir: en eskisi yazılır, öbürü çift anahtarına (birleştirmeyi ciftleriTara ekler); tek sayfada boşalır.
    void test_cift_sayfa_kaydedilir()
    {
        SahteOrtam o;
        o.motor.arama = QJsonArray{QJsonObject{{u"id"_s, u"p2"_s}}, QJsonObject{{u"id"_s, u"p1"_s}}};
        o.motor.nesneler.insert(u"p1"_s, QJsonObject{{u"id"_s, u"p1"_s}, {u"properties"_s, QJsonObject{{u"created_date"_s, u"2026-12-01T00:00:00Z"_s}}},
            {u"blocks"_s, QJsonArray{}}});
        o.motor.nesneler.insert(u"p2"_s, QJsonObject{{u"id"_s, u"p2"_s}, {u"properties"_s, QJsonObject{{u"created_date"_s, u"2026-12-02T00:00:00Z"_s}}},
            {u"blocks"_s, QJsonArray{}}});
        KelimeYazici y(o.baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata), qPrintable(hata));
        QCOMPARE(s.nesne, u"p1"_s);
        QCOMPARE(o.durum.value(KelimeYazici::ciftAnahtari(u"k"_s)), u"[\"p2\"]"_s);
        o.motor.arama = QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}};
        QVERIFY(y.yaz(o.istemci, u"a"_s, girdi(), bosPlan(), &s, &hata));
        QVERIFY(!o.durum.contains(KelimeYazici::ciftAnahtari(u"k"_s)));
    }

    // ----------------------------------------------------------------------------------------- çift birleştirme (kapı)
    // Kelime sayfası kalan: fazlanın Okur blokları atılır, kullanıcı blokları etiketle sona, kayıt kelime biçiminde kalır.
    void test_cift_kelime_kapisi()
    {
        SahteSayfa kalan = yeniSayfa(), fazla = yeniSayfa();
        QVERIFY(yaz(kalan, plan()));
        QVERIFY(yaz(fazla, plan()));
        fazla.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Fazladaki satırım"_s);
        const int kalanBlok = int(kalan.d.size());
        const SayfaYazici::YerelDefter d = defteri(kalan);
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        bool arsivlendi = false;
        const qint64 simdi = QDateTime(QDate(2026, 12, 14), QTime(9, 5), QTimeZone::fromSecondsAheadOfUtc(3 * 3600)).toMSecsSinceEpoch();
        QVERIFY2(CiftBirlestirici::birlestir(kalan, {CiftBirlestirici::Fazla{u"F"_s, &fazla}},
                     [&](const QString&, QString*) {
                         arsivlendi = true;
                         fazla.arsiv = true;
                         return true;
                     },
                     d, {}, simdi, QTimeZone::fromSecondsAheadOfUtc(3 * 3600), &sonuc, &hata, CiftBirlestirici::kelimeKapisi()),
            qPrintable(hata));
        QVERIFY(arsivlendi);
        QCOMPARE(int(kalan.d.size()), kalanBlok + 2);   // etiket + kullanıcı bloğu
        const QStringList m = metinler(kalan);
        QCOMPARE(m.last(), u"Fazladaki satırım"_s);
        QCOMPARE(m.at(m.size() - 2), gri(u"Başka bir cihazın sayfasından taşındı · 14 Ara 2026"_s));
        const KelimeEslemesi k = kaydi(kalan);
        QVERIFY(!k.bozuk);
        QVERIFY(k.tasinan.isEmpty());
        QCOMPARE(k.bloklar.size(), plan().okurBloklari.size());
        // Sonraki kelime yazımı taşınan bloklara dokunmaz.
        const int yama = kalan.yamaSayisi;
        QVERIFY(yaz(kalan, plan()));
        QCOMPARE(kalan.yamaSayisi, yama);
    }

    // ------------------------------------------------------------------------------------------- düzeltme 1 (A2-20, I1–I4)
    // I1: bozuk kayıtta yalnız kendi bölümünün içinde, üretim özeti birebir tutan üst düzey blok sahiplenilir. Kullanıcının
    // bölüm dışına koyduğu birebir kopya kayda girmez; plan o satırı düşürünce kopya hiçbir işlem almaz.
    void test_bozuk_kayit_bolum_disindaki_kopya_sahiplenilmez()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi eski = kaydi(s);
        // Kopya TDV bölümünün sonunda, "Geçtiği yerler" başlığından önce (belgede asıl satırdan önce).
        const QString kopya = s.kullaniciEkle(QJsonObject{{u"after"_s, eski.bloklar.value(u"tdv:t1:tanim"_s)}}, yerMetni(u"b1"_s));
        s.ozellikler[KelimeEslemesi::OZELLIK] = u"{bozuk"_s;
        QVERIFY(yaz(s, plan()));
        KelimeEslemesi k = kaydi(s);
        QVERIFY(!k.kimlikler().contains(kopya));
        QCOMPARE(k.bloklar.value(u"yer:b1"_s), eski.bloklar.value(u"yer:b1"_s));
        // Plan b1'i düşürür: asıl satır silinir, kopya kalır.
        PlanAyari a;
        a.yerler = {u"b2"_s};
        const int yama = s.yamaSayisi;
        QVERIFY(yaz(s, plan(a)));
        QCOMPARE(s.metni(kopya), yerMetni(u"b1"_s));
        for (const QString& tur : {u"update_block"_s, u"delete_block"_s})
            for (const QJsonObject& o : islemleri(s, tur, yama)) QVERIFY(o.value(u"id"_s).toString() != kopya);
        QVERIFY(!s.d.contains(eski.bloklar.value(u"yer:b1"_s)));
    }

    // I1: yanıtı kaybolan eklemenin niyeti yalnız çapanın yanında aranır; sayfanın başka yerindeki birebir kopya kayda girmez.
    void test_yarida_kalan_eklemede_kopya_sahiplenilmez()
    {
        SahteSayfa s = yeniSayfa();
        s.ekleHatasi = 1;
        s.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QVERIFY(!yaz(s, plan()));
        // Kullanıcı (ya da öbür cihaz) sayfanın başına aynı yer satırını koydu.
        const QString kopya = s.kullaniciEkle(QJsonObject{{u"position"_s, u"first"_s}}, yerMetni(u"b1"_s));
        QVERIFY(yaz(s, plan()));
        const KelimeEslemesi k = kaydi(s);
        QVERIFY(!k.kimlikler().contains(kopya));
        QVERIFY(k.supheli.isEmpty());
        QCOMPARE(int(s.d.size()), int(plan().okurBloklari.size()) + 1);
        PlanAyari a;
        a.yerler = {u"b2"_s};
        const int yama = s.yamaSayisi;
        QVERIFY(yaz(s, plan(a)));
        QCOMPARE(s.metni(kopya), yerMetni(u"b1"_s));
        for (const QString& tur : {u"update_block"_s, u"delete_block"_s})
            for (const QJsonObject& o : islemleri(s, tur, yama)) QVERIFY(o.value(u"id"_s).toString() != kopya);
    }

    // A2-20: niyetle imzası tutan ama birebir tutmayan blok (motor kanonikleştirdi) şüphelidir: kayıtta yerini tutar, hiç
    // güncellenmez ve silinmez; plan değişince ya da düşünce bırakılır, gerekiyorsa yerine yenisi eklenir.
    void test_supheli_blok_guncellenmez_silinmez()
    {
        SahteSayfa s = yeniSayfa();
        kanonikKur(s, {u"gri888"_s});
        s.ekleHatasi = 1;
        s.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QVERIFY(!yaz(s, plan()));
        QVERIFY(yaz(s, plan()));
        QCOMPARE(int(s.d.size()), int(plan().okurBloklari.size()));   // ikilenme yok
        KelimeEslemesi k = kaydi(s);
        const QString yer1 = k.bloklar.value(u"yer:b1"_s), anlam = k.bloklar.value(u"herkul:doğruluk"_s);
        QVERIFY(k.supheli.contains(yer1));
        QVERIFY(k.supheli.contains(anlam));
        QVERIFY(!k.supheli.contains(k.bloklar.value(u"bas:tdv"_s)));   // birebir tutan: tam Okur'un
        int yama = s.yamaSayisi;
        QVERIFY(yaz(s, plan()));
        QCOMPARE(s.yamaSayisi, yama);   // şüpheliler güncellenmeye kalkılmaz
        // Plan anlamın metnini değiştirir ve b1'i düşürür: şüpheliler bırakılır (kalır), anlamın yerine yenisi eklenir.
        PlanAyari a;
        a.yerler = {u"b2"_s};
        a.anlamlar = {u"doğruluk!"_s, u"gerçeklik"_s};
        yama = s.yamaSayisi;
        QVERIFY(yaz(s, plan(a)));
        for (const QString& tur : {u"update_block"_s, u"delete_block"_s})
            for (const QJsonObject& o : islemleri(s, tur, yama)) {
                QVERIFY(o.value(u"id"_s).toString() != yer1);
                QVERIFY(o.value(u"id"_s).toString() != anlam);
            }
        QVERIFY(s.d.contains(yer1));
        QVERIFY(s.d.contains(anlam));
        k = kaydi(s);
        QVERIFY(!k.kimlikler().contains(yer1));
        QVERIFY(!k.kimlikler().contains(anlam));
        QVERIFY(k.bloklar.contains(u"herkul:doğruluk!"_s));
    }

    // N5: aynı k'nin plan metni değişince (yer etiketi) şüpheli işlem almaz, kayıttan bırakılır, yerine yenisi eklenir.
    void test_supheli_ayni_k_imza_degisince_birakilir()
    {
        SahteSayfa s = yeniSayfa();
        kanonikKur(s, {u"gri888"_s});
        s.ekleHatasi = 1;
        s.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QVERIFY(!yaz(s, plan()));
        QVERIFY(yaz(s, plan()));
        const QString yer1 = kaydi(s).bloklar.value(u"yer:b1"_s);
        QVERIFY(kaydi(s).supheli.contains(yer1));
        const QString eskiMetin = s.metni(yer1);
        KelimeSayfasiPlani p = plan();
        const QString yeniEtiket = QString(yerMetni(u"b1"_s)).replace(u"Birinci Söz"_s, u"İkinci Söz"_s);
        for (PlanBlogu& b : p.okurBloklari)
            if (b.k == u"yer:b1"_s) b.blok.insert(u"text"_s, yeniEtiket);
        const int yama = s.yamaSayisi;
        QVERIFY(yaz(s, p));
        for (const QString& tur : {u"update_block"_s, u"delete_block"_s})
            for (const QJsonObject& o : islemleri(s, tur, yama)) QVERIFY(o.value(u"id"_s).toString() != yer1);
        QCOMPARE(s.metni(yer1), eskiMetin);
        const KelimeEslemesi k = kaydi(s);
        QVERIFY(!k.kimlikler().contains(yer1));
        QVERIFY(!k.supheli.contains(yer1));
        const QString yeni = k.bloklar.value(u"yer:b1"_s);
        QVERIFY(!yeni.isEmpty() && yeni != yer1);
        QCOMPARE(s.metni(yeni), s.kanonik(yeniEtiket));
    }

    // N1 (A2-20): çift birleştirmede fazlanın şüpheli blokları Okur'un sayılmaz; kullanıcı bloğu gibi kalana kopyalanır
    // (en kötü durumda bir Okur satırı ikilenir; kullanıcı içeriği canlı sayfadan çıkmaz).
    void test_cift_supheli_blok_kalana_tasinir()
    {
        SahteSayfa kalan = yeniSayfa(), fazla = yeniSayfa();
        QVERIFY(yaz(kalan, plan()));
        kanonikKur(fazla, {u"gri888"_s});
        fazla.ekleHatasi = 1;
        fazla.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QVERIFY(!yaz(fazla, plan()));
        QVERIFY(yaz(fazla, plan()));
        const QSet<QString> sup = kaydi(fazla).supheli;
        QVERIFY(!sup.isEmpty());
        QStringList supMetin;
        for (const QString& id : sup) supMetin << fazla.metni(id);
        const int kalanBlok = int(kalan.d.size());
        const SayfaYazici::YerelDefter d = defteri(kalan);
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(CiftBirlestirici::birlestir(kalan, {CiftBirlestirici::Fazla{u"F"_s, &fazla}},
                     [&](const QString&, QString*) {
                         fazla.arsiv = true;
                         return true;
                     },
                     d, {}, qint64(1765700000000), QTimeZone::UTC, &sonuc, &hata, CiftBirlestirici::kelimeKapisi()),
            qPrintable(hata));
        QVERIFY(!sonuc.engel);
        QCOMPARE(int(kalan.d.size()), kalanBlok + 1 + int(sup.size()));   // etiket + şüpheliler
        const QStringList m = metinler(kalan);
        for (const QString& t : std::as_const(supMetin)) QVERIFY2(m.contains(t), qPrintable(t));
    }

    // I2: yazım herhangi bir PATCH'ten sonra kesilse de sonraki yazım Okur'un kendi değerini "elle" saymaz.
    void test_kesilen_yazim_elle_sayilmaz()
    {
        PlanAyari b;
        b.bakis = 3;
        b.sonBakis = u"2026-12-15T08:00:00Z"_s;
        b.yerler = {u"b3"_s, u"b2"_s, u"b1"_s};
        for (int izinli = 0; izinli < 6; ++izinli) {
            SahteSayfa s = yeniSayfa();
            QVERIFY(yaz(s, plan()));
            int sayac = 0;
            KelimeYazici::SayfaGirdisi g;
            g.yazilislar = {u"hakikat"_s};
            const SayfaYazici::YerelDefter d = defteri(s);
            g.defter = &d;
            KelimeYazici::Sonuc sonuc;
            QString hata;
            KelimeYazici::sayfayiYaz(s, plan(b), g, [&] { return sayac++ < izinli; }, &sonuc, &hata);
            QVERIFY(yaz(s, plan(b)));
            const KelimeEslemesi k = kaydi(s);
            QVERIFY2(k.elle.isEmpty(), qPrintable(u"izinli=%1 elle=%2"_s.arg(izinli).arg(k.elle.join(u","_s))));
            QCOMPARE(s.ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 3);
            QCOMPARE(s.ozellikler.value(u"okur_son_bakis"_s).toString(), b.sonBakis);
        }
    }

#ifndef KELAM_ORTAK_URETICI   // iş sürerken geri çağrı: ortak fikstüre taşınamaz, örneği de değişmez
    // Aşama 3 genel denetimi I2 (kitap sayfasıyla aynı kural): iş sürerken kullanıcının değiştirdiği özellik ezilmez, kayıttaki
    // eski değeri kalır; sonraki iş onu elle verilmiş sayar.
    void test_is_surerken_elle_degisen_ozellik_ezilmez()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        PlanAyari b;
        b.ad = u"Hakîkat"_s;
        b.bakis = 3;
        b.yerler = {u"b1"_s};   // blok işlemi de var: sayfa geri okunur
        const int once = s.yamaSayisi;
        s.yamaOncesi = [&](SahteSayfa& x) {
            if (x.yamaSayisi == once + 1) x.ozellikler[u"name"_s] = u"Hakikat (benim)"_s;
        };
        QVERIFY(yaz(s, plan(b)));
        s.yamaOncesi = {};
        QVERIFY(s.yamaSayisi > once + 1);
        QCOMPARE(s.ozellikler.value(u"name"_s).toString(), u"Hakikat (benim)"_s);
        QCOMPARE(s.ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 3);
        QCOMPARE(kaydi(s).ozellikler.value(u"name"_s).toString(), u"hakikat"_s);
        QCOMPARE(kaydi(s).ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 3);
        QVERIFY(yaz(s, plan(b)));
        QCOMPARE(s.ozellikler.value(u"name"_s).toString(), u"Hakikat (benim)"_s);
        QCOMPARE(kaydi(s).elle, QStringList{u"name"_s});
    }

    // m-1 (kitap sayfasıyla aynı kural): iş sürerken değeri değiştiren öbür Okur'sa (geri okunan sayfanın kendi kaydındaki
    // değer) ya da değer zaten yazılacak olansa kullanıcı değişikliği sayılmaz; kullanıcınınki yine korunur.
    void test_is_surerken_okurun_yazdigi_deger_elle_sayilmaz()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        PlanAyari b;
        b.ad = u"Hakîkat"_s;
        b.bakis = 9;
        b.sonBakis = u"2026-12-20T10:00:00Z"_s;
        b.yerler = {u"b1"_s};
        const int once = s.yamaSayisi;
        s.yamaOncesi = [&](SahteSayfa& x) {
            if (x.yamaSayisi != once + 1) return;
            KelimeEslemesi oteki = kaydi(x);
            oteki.ozellikler[u"okur_bakis_sayisi"_s] = 7;
            x.ozellikler[KelimeEslemesi::OZELLIK] = oteki.yaz();
            x.ozellikler[u"okur_bakis_sayisi"_s] = 7;
            x.ozellikler[u"okur_son_bakis"_s] = b.sonBakis;
            x.ozellikler[u"name"_s] = u"Hakikat (benim)"_s;
        };
        QVERIFY(yaz(s, plan(b)));
        s.yamaOncesi = {};
        QVERIFY(s.yamaSayisi > once + 1);
        for (int is = 0; is < 2; ++is) {
            QCOMPARE(s.ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 9);
            QCOMPARE(s.ozellikler.value(u"okur_son_bakis"_s).toString(), b.sonBakis);
            QCOMPARE(s.ozellikler.value(u"name"_s).toString(), u"Hakikat (benim)"_s);
            QCOMPARE(kaydi(s).ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 9);
            QCOMPARE(kaydi(s).ozellikler.value(u"okur_son_bakis"_s).toString(), b.sonBakis);
            QCOMPARE(kaydi(s).elle, is == 0 ? QStringList() : QStringList{u"name"_s});
            QVERIFY(yaz(s, plan(b)));
        }
    }
#endif

    // I2 emniyeti: sayfadaki değer Okur'un şimdi yazacağı değerse çelişki yoktur.
    void test_okurun_yazacagi_deger_elle_sayilmaz()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        s.ozellikler[u"okur_bakis_sayisi"_s] = 3;   // kayıt 2 diyor
        PlanAyari b;
        b.bakis = 3;
        const KelimeYazimi y = kayitli::kelimeHesapla(plan(b), kaydi(s), s.bloklarListesi(), s.ozellikler);
        QVERIFY(y.yeniKayit.elle.isEmpty());
        QCOMPARE(y.yeniKayit.ozellikler.value(u"okur_bakis_sayisi"_s).toInt(), 3);
    }

    // I3: sayfa canlı bulununca bayat `.arsiv` silinir; kullanıcı sonra yeniden arşivlerse yeni bakış olmadan açılmaz.
    void test_bayat_arsiv_yeniden_acmaz()
    {
        SahteOrtam o;
        const QString anahtar = KelimeYazici::durumAnahtari(u"k"_s);
        o.motor.nesneler.insert(u"p1"_s, QJsonObject{{u"id"_s, u"p1"_s}, {u"archived"_s, true}, {u"properties"_s, QJsonObject{}},
                                              {u"blocks"_s, QJsonArray{}}});
        o.durum.insert(anahtar, u"p1"_s);
        KelimeYazici y(o.baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY(y.yaz(o.istemci, u"a"_s, girdi(200), bosPlan(), &s, &hata));
        QVERIFY(s.arsivde);
        QCOMPARE(o.durum.value(anahtar + u".arsiv"_s), u"200"_s);
        // Kullanıcı arşivden geri aldı, kelimeye yeniden baktı.
        o.motor.nesneler[u"p1"_s].remove(u"archived"_s);
        o.motor.arama = QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}};
        QVERIFY2(y.yaz(o.istemci, u"a"_s, girdi(300), bosPlan(), &s, &hata), qPrintable(hata));
        QCOMPARE(s.nesne, u"p1"_s);
        QVERIFY(!o.durum.contains(anahtar + u".arsiv"_s));
        // Yeniden arşivledi; yeni bakış yok (Kubbealtı ya da not tetiği): açılmaz.
        o.motor.nesneler[u"p1"_s].insert(u"archived"_s, true);
        o.motor.arama = QJsonArray{};
        QVERIFY(y.yaz(o.istemci, u"a"_s, girdi(300), bosPlan(), &s, &hata));
        QVERIFY(s.arsivde);
        QVERIFY(o.istekler("POST", u"/objects?"_s).isEmpty());
        // "404" geçen başka bir hata (ör. ağ geçidi) arşiv sayılmaz.
        SahteOrtam o2;
        o2.durum.insert(anahtar, u"p404"_s);
        o2.motor.nesneler.insert(u"p404"_s, QJsonObject{{u"id"_s, u"p404"_s}, {u"bozuk"_s, true}});
        KelimeYazici y2(o2.baglam());
        QVERIFY(!y2.yaz(o2.istemci, u"a"_s, girdi(200), bosPlan(), &s, &hata));
        QVERIFY(!s.arsivde);
        QVERIFY(!o2.durum.contains(anahtar + u".arsiv"_s));
    }

    // Ölü fazlanın birleştirme imleci (`ta`) kayıttan düşer.
    void test_olu_fazla_imleci_silinir()
    {
        SahteSayfa s = yeniSayfa();
        QVERIFY(yaz(s, plan()));
        KelimeEslemesi k = kaydi(s);
        k.tasinan.insert(u"F"_s, QMap<QString, QString>{{u"x"_s, u"abcdefabcdef"_s}});
        s.ozellikler[KelimeEslemesi::OZELLIK] = k.yaz();
        KelimeYazici::SayfaGirdisi g;
        g.yazilislar = {u"hakikat"_s};
        g.fazlaYasiyor = [](const QString&) { return false; };
        KelimeYazici::Sonuc sonuc;
        QString hata;
        QVERIFY(kayitli::kelimeSayfayiYaz(s, plan(), g, &sonuc, &hata));   // fazlaYasiyor yanıtı örneğe girer
        QVERIFY(kaydi(s).tasinan.isEmpty());
    }

    // M4: kaydı boş ama blokları olan fazla (ilk yazımı kayıttan önce kesilmiş) birleştirilmez: Okur blokları kullanıcı
    // içeriği gibi taşınmasın.
    void test_kayitsiz_fazla_birlestirilmez()
    {
        SahteSayfa kalan = yeniSayfa();
        QVERIFY(yaz(kalan, plan()));
        SahteSayfa fazla = yeniSayfa();
        fazla.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Herkul anlamı"_s);
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        const int yama = kalan.yamaSayisi, ekleme = kalan.eklemeSayisi;
        const SayfaYazici::YerelDefter d = defteri(kalan);
        bool arsivlendi = false;
        CiftBirlestirici::birlestir(kalan, {CiftBirlestirici::Fazla{u"F"_s, &fazla}},
            [&](const QString&, QString*) { return arsivlendi = true; }, d, {}, qint64(1765700000000), QTimeZone::UTC, &sonuc,
            &hata, CiftBirlestirici::kelimeKapisi());
        QVERIFY(sonuc.engel);
        QVERIFY(!arsivlendi);
        QCOMPARE(kalan.yamaSayisi, yama);
        QCOMPARE(kalan.eklemeSayisi, ekleme);
    }

    // ---------------------------------------------------------------------------------------------------------------- servis
    // kelime_sayfasi işi: Herkul dizini yokken ertelenir (deneme sayılmaz, Anytype'a gidilmez), uzun sürerse kullanıcıya
    // görünür uyarı (Görev 2 N1) bir kez; dizin gelince sayfa açılır (tohumdaki bakışlarla) ve kimlik saklanır. Sözlükte
    // olmayan anahtarın işi sayfaya dokunmadan biter.
    void test_servis_kelime_isi()
    {
        QTemporaryDir dizin;
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        sinama::TohumSozcuk t;
        t.tdvId = u"hakikat"_s;
        t.gorunen = u"hakikat"_s;
        t.tdvBaslik = u"Hakikat"_s;
        t.tdvTanim = u"Gerçek olan."_s;
        t.ilkBakis = sinama::gun(2026, 12, 1);
        t.bakislar = {sinama::TohumBakis{u"bu hakikat ki"_s, u"hakikat"_s, 0, 0, 0}};
        QVERIFY(sinama::tohumla(yol, {t}));
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
        }
        SahteMotor motor;
        SahteHttpSunucusu sunucu([&motor](const SahteHttpSunucusu::Istek& r) { return motor.isle(r); });
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Calisan c(std::move(ayar));
        auto dizinHazir = std::make_shared<std::atomic_bool>(false);
        auto cagri = std::make_shared<std::atomic_int>(0);
        const auto bos = std::make_shared<const HerkulAnlamlari>();
        QSignalSpy hatalar(c.servis.get(), &AnytypeServisi::hata);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(sunucu.adres());
            c.servis->sinamaHerkul(
                [dizinHazir, cagri, bos]() -> std::shared_ptr<const HerkulAnlamlari> {
                    ++*cagri;
                    return *dizinHazir ? bos : nullptr;
                },
                300);
            c.servis->isEkle({KELIME_SAYFASI_ISI, u"hakikat"_s, {}});
        });
        const auto kelimeSayfalari = [&motor] {
            QMutexLocker l(&motor.kilit);
            QStringList s;
            for (auto it = motor.nesneler.cbegin(); it != motor.nesneler.cend(); ++it)
                if (it->value(u"properties"_s).toObject().value(u"okur_kelime_anahtari"_s).toString() == u"hakikat"_s) s << it.key();
            return s;
        };
        // Ertelenir: 5 sn'de bir yeniden denenir, iş kuyrukta kalır, sayfa açılmaz; 300 ms sonra uyarı bir kez.
        QTRY_VERIFY_WITH_TIMEOUT(*cagri >= 1, 3000);
        QCOMPARE(c.kuyruk(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(*cagri >= 2, 8000);
        QVERIFY(kelimeSayfalari().isEmpty());
        const auto herkulUyarisi = [&hatalar] {
            int n = 0;
            for (const QList<QVariant>& h : std::as_const(hatalar)) n += h.at(0).toString().contains(u"Herkul anlam dizini"_s);
            return n;
        };
        QTRY_COMPARE_WITH_TIMEOUT(herkulUyarisi(), 1, 8000);
        // Dizin hazır: sayfa açılır, kimlik saklanır, iş biter.
        *dizinHazir = true;
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
        const QStringList sayfa = kelimeSayfalari();
        QCOMPARE(sayfa.size(), 1);
        {
            Depo d(yol);
            QVERIFY(d.ac());
            QCOMPARE(d.durum(KelimeYazici::durumAnahtari(u"hakikat"_s)).value_or(QString()), sayfa.first());
        }
        {
            QMutexLocker l(&motor.kilit);
            const QJsonObject n = motor.nesneler.value(sayfa.first());
            const KelimeEslemesi k = KelimeEslemesi::coz(n.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString());
            QVERIFY(!k.bozuk);
            QVERIFY(k.bloklar.contains(u"bas:yerler"_s));
            QCOMPARE(n.value(u"properties"_s).toObject().value(u"okur_bakis_sayisi"_s).toDouble(), 1.0);
        }
        // Sözlükte olmayan anahtar: iş biter, yeni sayfa yok.
        c.yurut([&] { c.servis->isEkle({KELIME_SAYFASI_ISI, u"yokluk"_s, {}}); });
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
        QCOMPARE(kelimeSayfalari(), sayfa);
        QCOMPARE(herkulUyarisi(), 1);
    }

    // I4: Lügat geçici olarak hazırlanamazsa sayfa Lügat'sız yazılır ve işaretlenir; Lügat hazır olunca (sonraki kelime işinde)
    // işaretli sayfalar Lügat'a eklenir, blokları yeniden yazılmaz.
    void test_servis_lugatsiz_sayfa_sonra_eklenir()
    {
        QTemporaryDir dizin;
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        QList<sinama::TohumSozcuk> tohum;
        for (const QString& a : {u"hakikat"_s, u"sebat"_s}) {
            sinama::TohumSozcuk t;
            t.tdvId = a;
            t.gorunen = a;
            t.tdvBaslik = a;
            t.tdvTanim = u"Tanım."_s;
            t.ilkBakis = sinama::gun(2026, 12, 1);
            t.bakislar = {sinama::TohumBakis{u"bu "_s + a + u" ki"_s, a, 0, 0, 0}};
            tohum << t;
        }
        QVERIFY(sinama::tohumla(yol, tohum));
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
            d.durumYaz(LugatKoleksiyonu::DURUM, u"L"_s);
        }
        const auto durum = [&yol](const QString& k) {
            Depo d(yol);
            return d.ac() ? d.durum(k) : std::nullopt;
        };
        SahteMotor motor;
        motor.lugatAc(u"L"_s);
        motor.lugatBozuk = true;
        SahteHttpSunucusu sunucu([&motor](const SahteHttpSunucusu::Istek& r) { return motor.isle(r); });
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Calisan c(std::move(ayar));
        const auto bos = std::make_shared<const HerkulAnlamlari>();
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(sunucu.adres());
            c.servis->sinamaHerkul([bos] { return bos; }, 60'000);
            c.servis->isEkle({KELIME_SAYFASI_ISI, u"hakikat"_s, {}});
        });
        const auto kilitli = [&motor](auto f) {
            QMutexLocker l(&motor.kilit);
            return f();
        };
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
        const QString hakikat = durum(KelimeYazici::durumAnahtari(u"hakikat"_s)).value_or(QString());
        QVERIFY(!hakikat.isEmpty());
        QVERIFY(kilitli([&] { return motor.nesneler.value(u"L"_s).value(u"collection_items"_s).toArray().isEmpty(); }));
        QVERIFY(durum(KelimeYazici::LUGATSIZ_ONEKI + u"hakikat"_s).has_value());
        const QJsonArray bloklar = kilitli([&] { return motor.nesneler.value(hakikat).value(u"blocks"_s).toArray(); });
        // Lügat düzeldi; başka bir kelimenin işi Lügat'ı hazırlar, işaretli sayfayı da ekletir.
        kilitli([&] { return motor.lugatBozuk = false; });
        c.yurut([&] { c.servis->isEkle({KELIME_SAYFASI_ISI, u"sebat"_s, {}}); });
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
        const QString sebat = durum(KelimeYazici::durumAnahtari(u"sebat"_s)).value_or(QString());
        QVERIFY(!sebat.isEmpty());
        QStringList uyeler;
        for (const QJsonValue& v : kilitli([&] { return motor.nesneler.value(u"L"_s).value(u"collection_items"_s).toArray(); }))
            uyeler << v.toString();
        uyeler.sort();
        QStringList beklenen{hakikat, sebat};
        beklenen.sort();
        QCOMPARE(uyeler, beklenen);
        QVERIFY(!durum(KelimeYazici::LUGATSIZ_ONEKI + u"hakikat"_s).has_value());
        QCOMPARE(kilitli([&] { return motor.nesneler.value(hakikat).value(u"blocks"_s).toArray(); }), bloklar);
    }
    // N2: Lügat hazır ama eklemesi hep düşüyorsa işaretli kelimeler birbirini sonsuza dek kuyruğa koymaz.
    void test_servis_lugatsiz_isaretleri_dongu_kurmaz()
    {
        QTemporaryDir dizin;
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        QList<sinama::TohumSozcuk> tohum;
        for (const QString& a : {u"hakikat"_s, u"sebat"_s}) {
            sinama::TohumSozcuk t;
            t.tdvId = a;
            t.gorunen = a;
            t.tdvBaslik = a;
            t.tdvTanim = u"Tanım."_s;
            t.ilkBakis = sinama::gun(2026, 12, 1);
            t.bakislar = {sinama::TohumBakis{u"bu "_s + a + u" ki"_s, a, 0, 0, 0}};
            tohum << t;
        }
        QVERIFY(sinama::tohumla(yol, tohum));
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
            d.durumYaz(LugatKoleksiyonu::DURUM, u"L"_s);
            d.durumYaz(KelimeYazici::LUGATSIZ_ONEKI + u"hakikat"_s, u"1"_s);
            d.durumYaz(KelimeYazici::LUGATSIZ_ONEKI + u"sebat"_s, u"1"_s);
        }
        SahteMotor motor;
        motor.lugatAc(u"L"_s);
        motor.eklemeBozuk = true;
        SahteHttpSunucusu sunucu([&motor](const SahteHttpSunucusu::Istek& r) { return motor.isle(r); });
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Calisan c(std::move(ayar));
        const auto bos = std::make_shared<const HerkulAnlamlari>();
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(sunucu.adres());
            c.servis->sinamaHerkul([bos] { return bos; }, 60'000);
            c.servis->isEkle({KELIME_SAYFASI_ISI, u"hakikat"_s, {}});
        });
        const auto eklemeler = [&sunucu] {
            int n = 0;
            for (const SahteHttpSunucusu::Istek& r : sunucu.istekler())
                n += r.yontem == "PATCH" && r.govde.contains("add_items");
            return n;
        };
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
        QTest::qWait(1500);
        QCOMPARE(c.kuyruk(), 0);
        QVERIFY2(eklemeler() <= 1, qPrintable(QString::number(eklemeler())));
        Depo d(yol);
        QVERIFY(d.ac());
        QVERIFY(d.durum(KelimeYazici::LUGATSIZ_ONEKI + u"hakikat"_s).has_value());
        QVERIFY(d.durum(KelimeYazici::LUGATSIZ_ONEKI + u"sebat"_s).has_value());
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiKelime() { return new TstAnytypeKelime; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(TstAnytypeKelime)
#endif
#include "tst_anytype_kelime.moc"
