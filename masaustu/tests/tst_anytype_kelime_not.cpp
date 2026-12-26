// Kelime notlarının iki yönlü eşitlenmesi, motorsuz (Aşama 2 Görev 7): KelimeYazici::notlariEsitle ve sayfayiYaz'ın not adımı
// sahte sayfa ve bellekteki Okur kayıtlarıyla (ilk yazım, düz metnin gidiş-dönüşü, Anytype düzenlemesinin Okur'a dönüşü, Okur
// yazımının reddi, iki tarafın değişmesi, yankı, Anytype'ta silme ve gönderilmemiş yerel düzeltme, Okur'da silinen notun
// blokları, salt okunur not, kullanıcının yeni bloğu), genel kararın A1 kararıyla eşliği ve servisin `kelime_cek` işi (sahte
// JSON API: Okur kaydına yazım, sinyal, salt okunurluğun kalıcılığı).

#include <QtTest>

#include "arayuz/AnytypeServisi.h"
#include "arayuz/VeriServisi.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretYazici.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukYazici.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahteSayfa.h"
#include "yardimci/SozlukTohumu.h"

#include <QDir>
#include <QJsonDocument>
#include <QMutex>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
using kelam::sinama::SahteHttpSunucusu;
using namespace kelam::anytype::ortak::kelime_not;
// Yazım ve çekme kayitli:: üzerinden: ortak üreticide (tst_anytype_ortak) her çağrı kelime_not.json örneği olur.
namespace kayitli = kelam::anytype::ortak::kayitli;

namespace {


PlanBlogu pb(const QString& k, const QString& tur, const QString& metin)
{
    return PlanBlogu{k, QJsonObject{{u"type"_s, tur}, {u"text"_s, metin}}};
}

// "hakikat" sayfasının planı: Herkul, [Notlarım], Geçtiği yerler.
KelimeSayfasiPlani plan(const QStringList& notlar)
{
    KelimeSayfasiPlani p;
    p.ad = u"hakikat"_s;
    p.okurBloklari << pb(u"bas:herkul"_s, u"heading_3"_s, u"Herkul anlamı"_s) << pb(u"herkul:doğruluk"_s, u"paragraph"_s, u"doğruluk"_s);
    if (!notlar.isEmpty())
        p.okurBloklari << pb(u"bas:notlar"_s, u"heading_3"_s, u"Notlarım"_s);
    else
        p.korunacakOnekler.insert(u"bas:notlar"_s);
    p.okurBloklari << pb(u"bas:yerler"_s, u"heading_3"_s, u"Geçtiği yerler"_s) << pb(u"yer:b1"_s, u"paragraph"_s, u"Sözler"_s);
    p.notlar = notlar;
    p.ozellikler = QJsonObject{{u"name"_s, u"hakikat"_s}, {u"okur_kelime_anahtari"_s, u"hakikat"_s}};
    return p;
}

SahteSayfa yeniSayfa()
{
    SahteSayfa s;
    s.ozellikler = QJsonObject{{u"name"_s, u"hakikat"_s}, {u"okur_kelime_anahtari"_s, u"hakikat"_s}};
    s.degisme = T0;
    return s;
}

KelimeEslemesi kaydi(const SahteSayfa& s) { return KelimeEslemesi::coz(s.ozellikler.value(KelimeEslemesi::OZELLIK).toString()); }

// T0, CIHAZ ve SahteOkur (bellekteki Okur): yardimci/OrtakSenaryo.h (kelime_not ad alanı).

// kelime_sayfasi: Okur blokları + notlar.
bool sayfaYaz(SahteSayfa& s, const KelimeSayfasiPlani& p, SahteOkur& o, KelimeYazici::Sonuc* sonuc = nullptr)
{
    KelimeYazici::SayfaGirdisi g;
    g.yazilislar = {u"hakikat"_s};
    KelimeYazici::Sonuc yerel;
    QString hata;
    const bool tamam = kayitli::kelimeSayfayiYaz(s, p, g, sonuc ? sonuc : &yerel, &hata, &o);
    if (!tamam) qWarning().noquote() << "sayfayiYaz:" << hata;
    return tamam;
}

// kelime_cek: yalnız notlar.
bool cek(SahteSayfa& s, const QStringList& sira, SahteOkur& o, KelimeNotSonucu* sonuc = nullptr)
{
    KelimeNotSonucu yerel;
    QString hata;
    const bool tamam = kayitli::notlariEsitle(s, sira, o, sonuc ? sonuc : &yerel, &hata);
    if (!tamam) qWarning().noquote() << "notlariEsitle:" << hata;
    return tamam;
}

// kelime_cek, yazma kapısı işin ortasında kapanabilir (`izin` her soruda yeniden çağrılır); çekme izni hep sürer (A2-35).
bool cekKapiyla(SahteSayfa& s, const QStringList& sira, SahteOkur& o, std::function<bool()> izin, QString* hata)
{
    KelimeNotBaglami b = o.baglam();
    b.yazimIzni = std::move(izin);
    b.yerelSurebilir = [] { return true; };
    KelimeNotSonucu sonuc;
    hata->clear();
    return KelimeYazici::notlariEsitle(s, sira, b, &sonuc, hata);
}

// Notlarım ile Geçtiği yerler arasındaki üst düzey blokların düz metni (girintililer "  " önekiyle).
QStringList notBolgesi(SahteSayfa& s)
{
    QStringList l;
    bool icinde = false;
    for (const QJsonValue& v : s.bloklarListesi()) {
        const QJsonObject o = v.toObject();
        const QString t = o.value(u"text"_s).toString();
        if (t == u"Notlarım"_s) {
            icinde = true;
            continue;
        }
        if (t == u"Geçtiği yerler"_s) break;
        if (icinde) l << QString(o.value(u"indent"_s).toInt() * 2, u' ') + NotBloklari::duzMetin(QJsonArray{o});
    }
    return l;
}

int islemSayisi(const SahteSayfa& s, int ilk = 0)
{
    int n = 0;
    for (int i = ilk; i < s.yamalar.size(); ++i) n += int(s.yamalar[i].size());
    return n + s.eklemeSayisi;
}

QList<QJsonObject> islemleri(const SahteSayfa& s, const QString& tur, int ilkYama = 0)
{
    QList<QJsonObject> l;
    for (int i = ilkYama; i < s.yamalar.size(); ++i)
        for (const QJsonValue& v : s.yamalar[i])
            if (v.toObject().value(u"op"_s).toString() == tur) l << v.toObject();
    return l;
}

// Kayıttaki notun sayfadaki blokları.
QStringList notBloklari(const SahteSayfa& s, const QString& n) { return kaydi(s).notlar.value(n).bloklar; }

// Kullanıcının Anytype'taki düzenlemesi: bloğun metni (ve sayfanın değişme zamanı).
void duzenle(SahteSayfa& s, const QString& id, const QString& metin, qint64 zaman)
{
    s.d[id].alan[u"text"_s] = metin;
    s.degisme = zaman;
    ++s.surum;
}

void blokSil(SahteSayfa& s, const QString& id, qint64 zaman)
{
    s.liste(s.d[id].ebeveyn).removeAll(id);
    s.altAgaciSil(id);
    s.degisme = zaman;
    ++s.surum;
}

// İki notlu sayfa: n1 "birinci satır\nikinci satır", n2 "öteki".
struct IkiNot {
    SahteSayfa s = yeniSayfa();
    SahteOkur o;
    KelimeSayfasiPlani p = plan({u"n1"_s, u"n2"_s});
    IkiNot()
    {
        o.yaz(u"n1"_s, u"birinci satır\nikinci satır"_s);
        o.yaz(u"n2"_s, u"öteki"_s);
    }
};

}  // namespace

namespace {

// Servis iş parçacığında koşan AnytypeServisi.
struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;
    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
    }
    void baslat() { QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection); }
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

// Sahte JSON API: tek alan, nesneler, arama (okur_kelime_anahtari), okuma, PATCH (insert_blocks, update_block, delete_block,
// set_properties). Eklemelerin yeri önemsenmez (sona).
struct SahteMotor {
    QMutex kilit;
    QHash<QString, QJsonObject> nesneler;
    int sayac = 0;

    SahteHttpSunucusu::Yanit isle(const SahteHttpSunucusu::Istek& r)
    {
        QMutexLocker l(&kilit);
        const QString yol = QString::fromUtf8(r.yol).section(u'?', 0, 0);
        const QJsonObject govde = QJsonDocument::fromJson(r.govde).object();
        const auto json = [](const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };
        if (r.yontem == "POST" && yol.endsWith(u"/search"_s)) {
            QJsonArray d;
            const QString suzgec = govde.value(u"filter"_s).toString();
            static const QRegularExpression anahtar(u"okur_kelime_anahtari = \"([^\"]*)\""_s);
            const auto m = anahtar.match(suzgec);
            for (auto it = nesneler.cbegin(); it != nesneler.cend(); ++it) {
                const QJsonObject oz = it->value(u"properties"_s).toObject();
                if (oz.value(u"okur_lugat"_s).toBool() != suzgec.contains(u"okur_lugat"_s)) continue;
                if (m.hasMatch() && oz.value(u"okur_kelime_anahtari"_s).toString() != m.captured(1)) continue;
                d << QJsonObject{{u"id"_s, it.key()}, {u"properties"_s, oz}};
            }
            return {200, json(QJsonObject{{u"data"_s, d}, {u"has_more"_s, false}})};
        }
        if (r.yontem == "POST" && yol.endsWith(u"/objects"_s)) {
            const QString id = u"yeni%1"_s.arg(++sayac);
            nesneler.insert(id, QJsonObject{{u"id"_s, id}, {u"properties"_s, govde.value(u"properties"_s)}, {u"blocks"_s, QJsonArray{}}});
            return {200, json(QJsonObject{{u"id"_s, id}})};
        }
        static const QRegularExpression nesneYolu(u"/objects/([^/]+)$"_s);
        const auto m = nesneYolu.match(yol);
        if (!m.hasMatch() || !nesneler.contains(QUrl::fromPercentEncoding(m.captured(1).toUtf8())))
            return {404, R"({"code":"object_not_found","message":"yok"})"};
        QJsonObject& n = nesneler[QUrl::fromPercentEncoding(m.captured(1).toUtf8())];
        if (r.yontem == "GET") return {200, json(QJsonObject{{u"object"_s, n}, {u"etag"_s, u"e%1"_s.arg(n.value(u"v"_s).toInt())}})};
        if (r.yontem != "PATCH") return {400, R"({"code":"bad_request"})"};
        QJsonObject olusan;
        QJsonArray bloklar = n.value(u"blocks"_s).toArray();
        const auto bul = [&bloklar](const QString& id) {
            for (int i = 0; i < bloklar.size(); ++i)
                if (bloklar[i].toObject().value(u"id"_s).toString() == id) return i;
            return -1;
        };
        const QJsonArray ops = govde.value(u"ops"_s).toArray();
        for (int i = 0; i < ops.size(); ++i) {
            const QJsonObject op = ops[i].toObject();
            const QString t = op.value(u"op"_s).toString();
            if (t == u"set_properties"_s) {
                QJsonObject p = n.value(u"properties"_s).toObject();
                const QJsonObject set = op.value(u"set"_s).toObject();
                for (auto it = set.begin(); it != set.end(); ++it) p.insert(it.key(), it.value());
                n.insert(u"properties"_s, p);
            } else if (t == u"insert_blocks"_s) {
                const QJsonArray yeni = op.value(u"blocks"_s).toArray();
                for (int j = 0; j < yeni.size(); ++j) {
                    QJsonObject b = yeni[j].toObject();
                    const QString bid = u"x%1"_s.arg(++sayac);
                    b.insert(u"id"_s, bid);
                    b.insert(u"indent"_s, b.take(u"relative_indent"_s).toInt());
                    bloklar << b;
                    olusan.insert(u"ops[%1].blocks[%2]"_s.arg(i).arg(j), bid);
                }
            } else if (t == u"update_block"_s) {
                const int k = bul(op.value(u"id"_s).toString());
                if (k < 0) return {400, R"({"code":"bad_request","message":"blok yok"})"};
                QJsonObject b = bloklar[k].toObject();
                const QJsonObject set = op.value(u"set"_s).toObject();
                for (auto it = set.begin(); it != set.end(); ++it) b.insert(it.key(), it.value());
                bloklar[k] = b;
            } else if (t == u"delete_block"_s) {
                const int k = bul(op.value(u"id"_s).toString());
                if (k >= 0) bloklar.removeAt(k);
            }
        }
        n.insert(u"blocks"_s, bloklar);
        n.insert(u"v"_s, n.value(u"v"_s).toInt() + 1);
        return {200, json(QJsonObject{{u"etag"_s, u"e%1"_s.arg(n.value(u"v"_s).toInt())}, {u"created_blocks"_s, olusan}})};
    }
};

}  // namespace

class TstAnytypeKelimeNot : public QObject {
    Q_OBJECT

private slots:
    // İki not: "Notlarım" altında iki grup, olusturma sırasıyla, düz paragraflar; kayıt Okur'un HLC'si ve düz özetiyle. İkinci
    // yazım hiçbir şey göndermez.
    void test_kelime_notu_ilk_yazim()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"öteki"_s}));
        for (const QJsonValue& v : x.s.bloklarListesi())
            if (notBloklari(x.s, u"n1"_s).contains(v.toObject().value(u"id"_s).toString()))
                QCOMPARE(v.toObject().value(u"type"_s).toString(), u"paragraph"_s);
        const KelimeEslemesi k = kaydi(x.s);
        QCOMPARE(k.notlar.value(u"n1"_s).bloklar.size(), 2);
        QCOMPARE(k.notlar.value(u"n2"_s).bloklar.size(), 1);
        QCOMPARE(k.notlar.value(u"n1"_s).hlc, x.o.notlar.value(u"n1"_s).hlc);
        QCOMPARE(k.notlar.value(u"n1"_s).duzOzet, NotBloklari::duzOzet(x.o.metin(u"n1"_s)));
        QCOMPARE(k.notlar.value(u"n1"_s).kendi, k.notlar.value(u"n1"_s).bloklar);
        QVERIFY(x.o.yazimlar.isEmpty());
        const int once = int(x.s.yamalar.size()), ekleme = x.s.eklemeSayisi;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(int(x.s.yamalar.size()), once);
        QCOMPARE(x.s.eklemeSayisi, ekleme);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(int(x.s.yamalar.size()), once);
    }

    // İşaretli görünen düz metin (`*`, satır başı "- ", "# ") Okur → Anytype → Okur aynı metin: bloklar düz yazılabilir, geri
    // okunan düz metin aynı, Okur'a hiçbir şey yazılmaz.
    void test_isaretli_duz_metin_gidis_donus()
    {
        const QStringList ornekler{u"a *b* c"_s, u"- x"_s, u"# y"_s, u"a *b* c\n- x\n# y"_s, u"1. bir\n> alıntı\n[ ] kutu"_s};
        for (const QString& m : ornekler) {
            const QJsonArray b = NotBloklari::duzMetinden(m);
            QVERIFY2(NotBloklari::duzYazilabilir(b), qPrintable(m));
            QVERIFY2(NotBloklari::ayniMetin(NotBloklari::duzMetin(b), m), qPrintable(m));
        }
        SahteSayfa s = yeniSayfa();
        SahteOkur o;
        o.yaz(u"n1"_s, u"a *b* c\n- x\n# y"_s);
        QVERIFY(sayfaYaz(s, plan({u"n1"_s}), o));
        QCOMPARE(notBolgesi(s), (QStringList{u"a *b* c"_s, u"- x"_s, u"# y"_s}));
        QVERIFY(cek(s, {u"n1"_s}, o));
        QVERIFY(o.yazimlar.isEmpty());
        QCOMPARE(o.metin(u"n1"_s), u"a *b* c\n- x\n# y"_s);
    }

    // Anytype'ta değişen blok metni Okur'a koşullu yazılır (beklenen HLC: kaydın bugünkü), kayıt yeni HLC'yle ilerler; bloklara
    // işlem gitmez.
    void test_anytype_duzenlemesi_okura_doner()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const QString hlc1 = x.o.notlar.value(u"n1"_s).hlc;
        duzenle(x.s, notBloklari(x.s, u"n1"_s).at(0), u"birinci DÜZELTİLDİ"_s, T0 + 60'000);
        const int once = int(x.s.yamalar.size());
        KelimeNotSonucu sonuc;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QCOMPARE(x.o.yazimlar.size(), 1);
        QCOMPARE(x.o.yazimlar[0], (QStringList{u"n1"_s, hlc1, u"birinci DÜZELTİLDİ\nikinci satır"_s}));
        QCOMPARE(x.o.metin(u"n1"_s), u"birinci DÜZELTİLDİ\nikinci satır"_s);
        QCOMPARE(sonuc.degisen, QStringList{u"n1"_s});
        QVERIFY(islemleri(x.s, u"update_block"_s, once).isEmpty());
        QVERIFY(islemleri(x.s, u"insert_blocks"_s, once).isEmpty());
        QCOMPARE(kaydi(x.s).notlar.value(u"n1"_s).hlc, x.o.notlar.value(u"n1"_s).hlc);
        QCOMPARE(x.o.metin(u"n2"_s), u"öteki"_s);
    }

    // Okur'a yazım reddedilirse (arada Okur'da değişti) kayıt aynı kalır; sonraki çekme yeniden karar verir ve yazar.
    void test_okura_yazim_reddedilince_ozet_ilerlemez()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const KelimeEslemesi once = kaydi(x.s);
        duzenle(x.s, notBloklari(x.s, u"n2"_s).at(0), u"öteki düzeltme"_s, T0 + 60'000);
        x.o.reddet = true;
        KelimeNotSonucu sonuc;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QCOMPARE(x.o.yazimlar.size(), 1);
        QVERIFY(sonuc.degisen.isEmpty());
        QCOMPARE(kaydi(x.s).notlar, once.notlar);
        x.o.reddet = false;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QCOMPARE(x.o.yazimlar.size(), 2);
        QCOMPARE(x.o.metin(u"n2"_s), u"öteki düzeltme"_s);
        QCOMPARE(sonuc.degisen, QStringList{u"n2"_s});
    }

    // İki taraf değişti: yenisi kalır, eskisi notun altına "Önceki sürüm" (girintili satırlarıyla), sürüm bloğu kayıtta.
    void test_iki_taraf_degisti_onceki_surum_data()
    {
        QTest::addColumn<bool>("okurYeni");
        QTest::newRow("Okur yeni") << true;
        QTest::newRow("Anytype yeni") << false;
    }
    void test_iki_taraf_degisti_onceki_surum()
    {
        QFETCH(bool, okurYeni);
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        duzenle(x.s, notBloklari(x.s, u"n2"_s).at(0), u"anytype hali"_s, T0 + (okurYeni ? 60'000 : 120'000));
        x.o.yaz(u"n2"_s, u"okur hali"_s, T0 + (okurYeni ? 120'000 : 60'000));
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        const QString yeni = okurYeni ? u"okur hali"_s : u"anytype hali"_s, eski = okurYeni ? u"anytype hali"_s : u"okur hali"_s;
        const QStringList bolge = notBolgesi(x.s);
        QCOMPARE(bolge.size(), 5);
        QCOMPARE(bolge.mid(0, 3), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, yeni}));
        QVERIFY2(bolge[3].startsWith(okurYeni ? u"Önceki sürüm · Anytype · "_s : u"Önceki sürüm · Masaüstü · "_s), qPrintable(bolge[3]));
        QCOMPARE(bolge[4], u"  "_s + eski);
        QCOMPARE(x.o.metin(u"n2"_s), yeni);
        const EslemeKaydi::Not k = kaydi(x.s).notlar.value(u"n2"_s);
        QCOMPARE(k.surum.size(), 2);
        QCOMPARE(k.hlc, x.o.notlar.value(u"n2"_s).hlc);
        // Sonraki iş hiçbir şey eklemez (sürüm bir kez).
        const int once = islemSayisi(x.s);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(islemSayisi(x.s), once);
    }

    // Yankı yok: Anytype'tan dönen metin Okur'a yazıldıktan sonraki kelime_sayfasi da çekme de hiçbir işlem üretmez.
    void test_yanki_yok()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        duzenle(x.s, notBloklari(x.s, u"n1"_s).at(1), u"ikinci yeni"_s, T0 + 60'000);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(x.o.yazimlar.size(), 1);
        const int once = islemSayisi(x.s);
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(islemSayisi(x.s), once);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(islemSayisi(x.s), once);
        QCOMPARE(x.o.yazimlar.size(), 1);
    }

    // Anytype'ta notun bütün blokları silindi, Okur değişmemiş: koşullu mezar, not kayıttan çıkar.
    void test_anytype_silme_mezar()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const QString hlc = x.o.notlar.value(u"n1"_s).hlc;
        for (const QString& id : notBloklari(x.s, u"n1"_s)) blokSil(x.s, id, T0 + 60'000);
        KelimeNotSonucu sonuc;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QCOMPARE(x.o.silmeler, (QList<QStringList>{{u"n1"_s, hlc}}));
        QVERIFY(x.o.notlar.value(u"n1"_s).silindi);
        QCOMPARE(sonuc.degisen, QStringList{u"n1"_s});
        QVERIFY(!kaydi(x.s).notlar.contains(u"n1"_s));
        QCOMPARE(notBolgesi(x.s), QStringList{u"öteki"_s});
        // Mezar sayfaya geri yazılmaz.
        x.p.notlar = {u"n2"_s};
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(notBolgesi(x.s), QStringList{u"öteki"_s});
    }

    // R3-m3 (8b; kitap notlarındaki desen): kelime sayfası çöpe atıldı ama "is_archived" okunuşta henüz görünmüyor. Bütün blokları
    // silinmiş not Okur'da ancak If-Match'li kayıt yazımı kabul edilirse silinir (motor çöpteki sayfaya yazımı reddeder).
    void test_silme_cop_gecikmesinde_okurda_silinmez()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        for (const QString& id : notBloklari(x.s, u"n1"_s)) blokSil(x.s, id, T0 + 60'000);
        x.s.arsivGecikir = true;
        KelimeNotSonucu sonuc;
        QString hata;
        QVERIFY(!kayitli::notlariEsitle(x.s, x.p.notlar, x.o, &sonuc, &hata));
        QVERIFY(x.o.silmeler.isEmpty());
        QVERIFY(!x.o.notlar.value(u"n1"_s).silindi);
        QVERIFY(!sonuc.degisen.contains(u"n1"_s));
        // Bayrak göründü: çöpteki sayfada hiçbir not silinmez.
        x.s.arsivGecikir = false;
        x.s.arsiv = true;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(!x.o.notlar.value(u"n1"_s).silindi);
        // Çöpten geri alındı: Anytype'taki silme Okur'a geçer.
        x.s.arsiv = false;
        KelimeNotSonucu sonra;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonra));
        QVERIFY(x.o.notlar.value(u"n1"_s).silindi);
        QCOMPARE(sonra.degisen, QStringList{u"n1"_s});
        QVERIFY(!kaydi(x.s).notlar.contains(u"n1"_s));
    }

    // R3-m3: kapı kapalıyken If-Match'li kayıt yazımı yok; bütün blokları silinmiş not ancak SILME_GOZLEMI_MS sonraki bir okumada
    // (sayfa çöpte değilken) hâlâ yoksa Okur'da silinir (kitap notlarındaki R2-m1 kuralı).
    void test_kapi_kapaliyken_cop_gecikmesinde_kelime_notu_silinmez()
    {
        constexpr qint64 G = NotEsitleyici::SILME_GOZLEMI_MS;
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        for (const QString& id : notBloklari(x.s, u"n1"_s)) blokSil(x.s, id, T0 + 60'000);
        x.s.arsivGecikir = true;
        x.o.izin = false;
        x.o.yerelSurer = true;
        const int once = islemSayisi(x.s);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(!x.o.notlar.value(u"n1"_s).silindi);
        x.o.ms += G / 3;   // hemen ardından gelen çekme de silmez
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(!x.o.notlar.value(u"n1"_s).silindi);
        x.s.arsivGecikir = false;
        x.s.arsiv = true;
        x.o.ms += 2 * G;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(!x.o.notlar.value(u"n1"_s).silindi);
        QVERIFY(x.o.silmeler.isEmpty());
        // Çöpten geri alındı, not hâlâ yok: silme Okur'a geçer (kayıt kapıyı bekler).
        x.s.arsiv = false;
        x.o.ms += G;
        KelimeNotSonucu sonuc;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QVERIFY(x.o.notlar.value(u"n1"_s).silindi);
        QCOMPARE(sonuc.degisen, QStringList{u"n1"_s});
        QVERIFY(sonuc.kayitBekliyor);
        QCOMPARE(islemSayisi(x.s), once);
        x.o.izin = true;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(!kaydi(x.s).notlar.contains(u"n1"_s));
        QCOMPARE(notBolgesi(x.s), QStringList{u"öteki"_s});
    }

    // M-SY (kitap notlarındaki eşi: tst_anytype_not): kullanıcı n1'i Anytype'ta siler, n2'yi telefonda düzenler. Kapı n2'nin
    // yazımı sürerken kapanır: silmeyi koruyan If-Match'li kayıt yazımı yapılamaz; karar ilk gözleme döner, iş sürer
    // (A2-53). n2'ye eklenen satır yinelemede çoğalmaz.
    void test_kapi_silme_kararindan_sonra_kapanirsa_kelime_notu_silinmez_data()
    {
        QTest::addColumn<bool>("geriAlindi");
        QTest::newRow("silme geri alındı") << true;
        QTest::newRow("silme duruyor") << false;
    }
    void test_kapi_silme_kararindan_sonra_kapanirsa_kelime_notu_silinmez()
    {
        QFETCH(bool, geriAlindi);
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);   // iş ortasında değişen izin fikstürle anlatılamaz
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const SahteSayfa silinmeden = x.s;
        const QStringList bloklar = notBloklari(x.s, u"n1"_s);
        QCOMPARE(bloklar.size(), 2);
        for (const QString& id : bloklar) blokSil(x.s, id, T0 + 60'000);
        x.o.yaz(u"n2"_s, u"öteki\nyeni satır"_s, T0 + 90'000);
        const int once = x.s.yamaSayisi;
        bool kapandi = false;
        QString hata;
        const bool tamam = cekKapiyla(x.s, x.p.notlar, x.o, [&] {
            if (x.s.yamaSayisi == once) return true;
            if (!std::exchange(kapandi, true) && geriAlindi) {   // Anytype'ta geri al: bloklar aynı kimlikle yerine döner
                for (const QString& id : bloklar) {
                    x.s.d.insert(id, silinmeden.d.value(id));
                    x.s.kok.insert(silinmeden.kok.indexOf(id), id);
                }
                ++x.s.surum;
            }
            return false;
        }, &hata);
        QVERIFY(kapandi);
        QCOMPARE(x.o.metin(u"n1"_s), u"birinci satır\nikinci satır"_s);
        QVERIFY2(tamam, qPrintable(hata));
        QCOMPARE(x.s.yamaSayisi, once + 1);   // yalnız n2'nin metni
        QVERIFY(x.o.silmeler.isEmpty());
        // Kapı hâlâ kapalı: hemen ardından gelen çekme silmez, ilk gözlemden SILME_GOZLEMI_MS sonraki siler.
        x.o.ms += NotEsitleyici::SILME_GOZLEMI_MS - 1;
        const auto kapali = [] { return false; };
        QVERIFY2(cekKapiyla(x.s, x.p.notlar, x.o, kapali, &hata), qPrintable(hata));
        QVERIFY(x.o.silmeler.isEmpty());
        x.o.ms += 1;
        QVERIFY2(cekKapiyla(x.s, x.p.notlar, x.o, kapali, &hata), qPrintable(hata));
        QCOMPARE(x.o.notlar.value(u"n1"_s).silindi, !geriAlindi);
        // Kapı açıldı.
        QVERIFY2(cekKapiyla(x.s, x.p.notlar, x.o, [] { return true; }, &hata), qPrintable(hata));
        QCOMPARE(x.o.notlar.value(u"n1"_s).silindi, !geriAlindi);
        QCOMPARE(kaydi(x.s).notlar.contains(u"n1"_s), geriAlindi);
        QStringList beklenen{u"öteki"_s, u"yeni satır"_s};
        if (geriAlindi) beklenen = QStringList{u"birinci satır"_s, u"ikinci satır"_s} + beklenen;
        QCOMPARE(notBolgesi(x.s), beklenen);
    }

    // Kapı işin herhangi bir yerinde kapanır (kalıcı ya da bir anlık): not Okur'da silindiyse sayfanın kaydı da onu bırakmıştır;
    // öbür notlara eklenen satırlar çoğalmaz.
    void test_kapi_her_yerde_kapanabilir_kelime_notu_kayitsiz_silinmez()
    {
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);
        int silinmeyen = 0;
        for (const bool anlik : {false, true})
            for (int k = 0; k < 12; ++k) {
                SahteSayfa s = yeniSayfa();
                SahteOkur o;
                const KelimeSayfasiPlani p = plan({u"n1"_s, u"n2"_s, u"n3"_s});
                for (const QString& n : p.notlar) o.yaz(n, n);
                QVERIFY(sayfaYaz(s, p, o));
                for (const QString& id : notBloklari(s, u"n1"_s)) blokSil(s, id, T0 + 60'000);
                for (const QString& n : {u"n2"_s, u"n3"_s}) o.yaz(n, n + u"\n"_s + n + u" ek"_s, T0 + 90'000);
                int soru = 0;
                QString hata;
                cekKapiyla(s, p.notlar, o, [&] { return anlik ? soru++ != k : soru++ < k; }, &hata);
                const bool silindi = o.notlar.value(u"n1"_s).silindi;
                silinmeyen += !silindi;
                QVERIFY2(!silindi || !kaydi(s).notlar.contains(u"n1"_s), qPrintable(u"anlık %1, k %2"_s.arg(anlik).arg(k)));
                for (int i = 0; i < 2; ++i)
                    QVERIFY2(cekKapiyla(s, p.notlar, o, [] { return true; }, &hata), qPrintable(hata));
                QVERIFY(o.notlar.value(u"n1"_s).silindi);
                QCOMPARE(notBolgesi(s), (QStringList{u"n2"_s, u"n2 ek"_s, u"n3"_s, u"n3 ek"_s}));
            }
        QVERIFY(silinmeyen > 2);
    }

    // M-SY I1: yeni kelime notu sayfaya eklenirken kapı kapandı; not yalnız yerel tabanda ("kayitbekler.k") kayıtlı. Sonra
    // Anytype'ta silindi. Kapı açılınca not kayıttan çıkarılır ve kayıt sayfadakine eşitlenir; yine de If-Match ile yazılır: sayfa
    // çöpteyse (bayrak okunuşta gecikti) motor reddeder ve not silinmez.
    void test_yalniz_yerel_tabandaki_kelime_notu_sayfaya_sorulmadan_silinmez_data()
    {
        QTest::addColumn<bool>("copte");
        QTest::newRow("sayfa çöpte, bayrak gecikti") << true;
        QTest::newRow("yalnız not silindi") << false;
    }
    void test_yalniz_yerel_tabandaki_kelime_notu_sayfaya_sorulmadan_silinmez()
    {
        QFETCH(bool, copte);
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        x.o.yaz(u"n3"_s, u"yeni not"_s, T0 + 60'000);
        const QStringList sira = x.p.notlar + QStringList{u"n3"_s};
        QString hata;
        int once = x.s.yamaSayisi;
        QVERIFY2(cekKapiyla(x.s, sira, x.o, [&] { return x.s.yamaSayisi == once; }, &hata), qPrintable(hata));
        QCOMPARE(notBolgesi(x.s).last(), u"yeni not"_s);
        QVERIFY(!kaydi(x.s).notlar.contains(u"n3"_s));
        const QJsonObject bekleyen = QJsonDocument::fromJson(x.o.defter.value(SayfaYazici::KAYIT_BEKLER_DEFTERI).toUtf8()).object();
        const QStringList bloklar = KelimeEslemesi::coz(bekleyen.value(u"k"_s).toString()).notlar.value(u"n3"_s).bloklar;
        QCOMPARE(bloklar.size(), 1);
        blokSil(x.s, bloklar[0], T0 + 120'000);
        x.s.arsivGecikir = copte;
        once = x.s.yamaSayisi;
        const bool tamam = cekKapiyla(x.s, sira, x.o, [] { return true; }, &hata);
        QCOMPARE(x.o.notlar.value(u"n3"_s).silindi, !copte);
        QCOMPARE(tamam, !copte);
        QCOMPARE(x.s.yamaSayisi, once + !copte);
        if (!copte) return;
        // Çöpten geri alındı, not hâlâ silinmiş: silme Okur'a geçer.
        x.s.arsivGecikir = false;
        QVERIFY2(cekKapiyla(x.s, sira, x.o, [] { return true; }, &hata), qPrintable(hata));
        QVERIFY(x.o.notlar.value(u"n3"_s).silindi);
    }

    // M-SY: kullanıcı Okur'un daha yeni bir sürümüyle kapı kapalıyken çekti, sonra eski sürüme döndü. Bu sürümün anlamadığı
    // "kayitbekler.k" taban olmaz: sayfanın kaydı geçer. Taban sayılsaydı boş kayıt diye okunur, sayfanın kaydı boşaltılırdı.
    void test_yeni_surumun_bekleyen_kelime_kaydi_taban_olmaz()
    {
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const QString t = x.s.ozellikler.value(KelimeEslemesi::OZELLIK).toString();
        QJsonObject yeni = QJsonDocument::fromJson(t.toUtf8()).object();
        yeni[u"s"_s] = KelimeEslemesi::SURUM + 1;
        x.o.defter.insert(SayfaYazici::KAYIT_BEKLER_DEFTERI,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"t"_s, t},
                {u"k"_s, QString::fromUtf8(QJsonDocument(yeni).toJson(QJsonDocument::Compact))}}).toJson(QJsonDocument::Compact)));
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"öteki"_s}));
        QCOMPARE(x.s.ozellikler.value(KelimeEslemesi::OZELLIK).toString(), t);
        QVERIFY(x.o.defter.value(SayfaYazici::KAYIT_BEKLER_DEFTERI).isEmpty());
    }

    // Anytype'ta silindi ama Okur'da gönderilmemiş düzeltme var (P34): mezar yok, not yerine (n2'nin önüne) yeniden yazılır.
    void test_uzak_silme_yerel_duzeltmeyle()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        for (const QString& id : notBloklari(x.s, u"n1"_s)) blokSil(x.s, id, T0 + 60'000);
        x.o.yaz(u"n1"_s, u"birinci satır\nikinci satır\nüçüncü"_s, T0 + 30'000);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(x.o.silmeler.isEmpty());
        QVERIFY(!x.o.notlar.value(u"n1"_s).silindi);
        QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"üçüncü"_s, u"öteki"_s}));
        QCOMPARE(kaydi(x.s).notlar.value(u"n1"_s).bloklar.size(), 3);
        QCOMPARE(kaydi(x.s).notlar.value(u"n1"_s).hlc, x.o.notlar.value(u"n1"_s).hlc);
    }

    // K26: Okur'da silinen notun değişmemiş blokları ve değişmemiş sürüm grubu gider; kullanıcının değiştirdiği satır kalır.
    void test_okurda_silinen_not_bloklari()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        // Önce bir çakışma: n1'in altında "Önceki sürüm · Anytype" grubu.
        duzenle(x.s, notBloklari(x.s, u"n1"_s).at(0), u"birinci anytype"_s, T0 + 60'000);
        x.o.yaz(u"n1"_s, u"birinci okur\nikinci satır"_s, T0 + 120'000);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(notBolgesi(x.s).size(), 6);
        QCOMPARE(kaydi(x.s).notlar.value(u"n1"_s).surum.size(), 3);
        // Kullanıcı ikinci satırı değiştirir; Okur notu siler.
        duzenle(x.s, notBloklari(x.s, u"n1"_s).at(1), u"ikinci (kullanıcı)"_s, T0 + 180'000);
        x.o.sil(u"n1"_s, T0 + 240'000);
        x.p.notlar = {u"n2"_s};
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(notBolgesi(x.s), (QStringList{u"ikinci (kullanıcı)"_s, u"öteki"_s}));
        QVERIFY(!kaydi(x.s).notlar.contains(u"n1"_s));
        QVERIFY(x.o.yazimlar.isEmpty());
        for (const QJsonObject& op : islemleri(x.s, u"delete_block"_s)) QVERIFY(!op.contains(u"recursive"_s));
        // Kalan satır kullanıcınındır: sonraki işler dokunmaz.
        const int once = islemSayisi(x.s);
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(islemSayisi(x.s), once);
    }

    // Düz metinle gösterilemeyen not (renkli ya da kalın blok) salt okunurdur: anytype.kelime.saltokunur.<not> yazılır; Okur'daki
    // düzenleme not bloklarına işlem üretmez, altına "Okur'daki sürüm" eklenir. Düzelince işaret silinir.
    void test_temsil_edilemez_salt_okunur_data()
    {
        QTest::addColumn<QString>("alan");
        QTest::addColumn<QJsonValue>("deger");
        QTest::addColumn<QString>("metin");
        QTest::newRow("renkli") << u"color"_s << QJsonValue(u"red"_s) << u"öteki"_s;
        QTest::newRow("kalın") << QString() << QJsonValue() << u"**öteki**"_s;
    }
    void test_temsil_edilemez_salt_okunur()
    {
        QFETCH(QString, alan);
        QFETCH(QJsonValue, deger);
        QFETCH(QString, metin);
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const QString id = notBloklari(x.s, u"n2"_s).at(0);
        if (!alan.isEmpty()) x.s.d[id].alan[alan] = deger;
        duzenle(x.s, id, metin, T0 + 60'000);
        KelimeNotSonucu sonuc;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QVERIFY(sonuc.saltOkunurDegisti);
        QCOMPARE(x.o.durum.value(KelimeYazici::saltOkunurAnahtari(u"n2"_s)), u"1"_s);
        QCOMPARE(x.o.metin(u"n2"_s), u"öteki"_s);
        // Okur'da düzenleme: not bloklarına dokunulmaz, altına "Okur'daki sürüm".
        x.o.yaz(u"n2"_s, u"öteki okurda"_s, T0 + 120'000);
        const int once = int(x.s.yamalar.size());
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        for (const QJsonObject& op : islemleri(x.s, u"update_block"_s, once)) QVERIFY(op.value(u"id"_s).toString() != id);
        for (const QJsonObject& op : islemleri(x.s, u"delete_block"_s, once)) QVERIFY(op.value(u"id"_s).toString() != id);
        QCOMPARE(x.s.metni(id), metin);
        const QStringList bolge = notBolgesi(x.s);
        QVERIFY2(bolge.size() == 5 && bolge[3].startsWith(u"Okur'daki sürüm · Masaüstü · "_s), qPrintable(bolge.join(u'|')));
        QCOMPARE(bolge[4], u"  öteki okurda"_s);
        QCOMPARE(x.o.metin(u"n2"_s), u"öteki okurda"_s);
        // İkinci kez eklenmez.
        const int ikinci = islemSayisi(x.s);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(islemSayisi(x.s), ikinci);
        // Kullanıcı biçimi kaldırınca salt okunurluk biter.
        x.s.d[id].alan.remove(u"color"_s);
        duzenle(x.s, id, u"öteki okurda"_s, T0 + 180'000);
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QVERIFY(sonuc.saltOkunurDegisti);
        QVERIFY(!x.o.durum.contains(KelimeYazici::saltOkunurAnahtari(u"n2"_s)));
    }

    // "Notlarım" altına kullanıcının eklediği kayıtsız blok onundur: sozcuk_notu olmaz, Okur'a gitmez, sonraki yazımlarda kalır.
    void test_yeni_anytype_blogu_kullanicinin()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const QString son = notBloklari(x.s, u"n1"_s).last();
        const QString kullanici = x.s.kullaniciEkle(QJsonObject{{u"after"_s, son}}, u"kullanıcının satırı"_s);
        x.s.degisme = T0 + 60'000;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(x.o.yazimlar.isEmpty());
        QCOMPARE(x.o.metin(u"n1"_s), u"birinci satır\nikinci satır"_s);
        QVERIFY(!kaydi(x.s).notlar.value(u"n1"_s).bloklar.contains(kullanici));
        // Okur'da düzenleme de kullanıcının bloğuna dokunmaz.
        x.o.yaz(u"n1"_s, u"birinci satır\nikinci satır\nüçüncü"_s, T0 + 120'000);
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(x.s.metni(kullanici), u"kullanıcının satırı"_s);
        QCOMPARE(notBolgesi(x.s),
            (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"üçüncü"_s, u"kullanıcının satırı"_s, u"öteki"_s}));
        QCOMPARE(kaydi(x.s).notlar.size(), 2);
    }

    // A2-29: satır kenarı boşluğu ve notun içinde yazısı silinmiş satır (boş paragraf) notu salt okunur yapmaz; Okur'daki
    // düzenleme bloklara gider ("Okur'daki sürüm" yok). Renk ve vurgu yine salt okunur yapar.
    void test_bosluk_ve_bos_paragraf_yazilabilir_data()
    {
        QTest::addColumn<int>("satir");
        QTest::addColumn<QString>("metin");
        QTest::newRow("sonda boşluk") << 1 << u"ikinci satır "_s;
        QTest::newRow("başta boşluk") << 0 << u"  birinci satır"_s;
        QTest::newRow("boş paragraf") << 0 << QString();
    }
    void test_bosluk_ve_bos_paragraf_yazilabilir()
    {
        QFETCH(int, satir);
        QFETCH(QString, metin);
        const auto p = [](const QString& t) { return QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, t}}; };
        QVERIFY(NotBloklari::duzYazilabilir(QJsonArray{p(u"a "_s), p(QString()), p(u" b"_s)}));
        QVERIFY(!NotBloklari::duzYazilabilir(QJsonArray{p(u"**a** "_s), p(QString())}));
        QJsonObject renkli = p(u"a "_s);
        renkli[u"color"_s] = u"red"_s;
        QVERIFY(!NotBloklari::duzYazilabilir(QJsonArray{renkli, p(QString())}));
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        duzenle(x.s, notBloklari(x.s, u"n1"_s).at(satir), metin, T0 + 60'000);
        KelimeNotSonucu sonuc;
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QVERIFY(!sonuc.saltOkunurDegisti);
        QVERIFY(!x.o.durum.contains(KelimeYazici::saltOkunurAnahtari(u"n1"_s)));
        // Okur'da düzenleme: bloklara gider.
        x.o.yaz(u"n1"_s, u"birinci yeni\nikinci satır"_s, T0 + 120'000);
        QVERIFY(cek(x.s, x.p.notlar, x.o, &sonuc));
        QVERIFY(!x.o.durum.contains(KelimeYazici::saltOkunurAnahtari(u"n1"_s)));
        QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci yeni"_s, u"ikinci satır"_s, u"öteki"_s}));
        QCOMPARE(x.o.metin(u"n1"_s), u"birinci yeni\nikinci satır"_s);
    }

    // Yazım kapısı (A2-16): yazabilir() false iken sayfaya hiçbir işlem gitmez; iki taraf değiştiyse Okur'a da yazılmaz (önce
    // Okur'un metni sayfada "Önceki sürüm" olmalı). Kapı açılınca iş kaldığı yerden yürür.
    void test_yazim_kapisi_kapaliyken_islem_yok_data()
    {
        QTest::addColumn<bool>("ikisi");
        QTest::newRow("iki taraf, Anytype yeni") << true;
        QTest::newRow("yalnız Okur") << false;
    }
    void test_yazim_kapisi_kapaliyken_islem_yok()
    {
        QFETCH(bool, ikisi);
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        if (ikisi) duzenle(x.s, notBloklari(x.s, u"n2"_s).at(0), u"anytype hali"_s, T0 + 120'000);
        x.o.yaz(u"n2"_s, u"okur hali"_s, T0 + 60'000);
        x.o.izin = false;
        const int once = islemSayisi(x.s), yama = int(x.s.yamalar.size());
        QVERIFY(!cek(x.s, x.p.notlar, x.o));
        QCOMPARE(islemSayisi(x.s), once);
        QCOMPARE(int(x.s.yamalar.size()), yama);
        QVERIFY(x.o.yazimlar.isEmpty());
        QCOMPARE(x.o.metin(u"n2"_s), u"okur hali"_s);
        x.o.izin = true;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(x.o.metin(u"n2"_s), ikisi ? u"anytype hali"_s : u"okur hali"_s);
        QCOMPARE(notBolgesi(x.s).at(2), ikisi ? u"anytype hali"_s : u"okur hali"_s);
    }

    // A2-37 (düzeltme 2): kapı kapalıyken (Okur sunucusuna ulaşılamıyor) çekme Okur'a inecekleri yerelde uygular: Anytype'taki
    // düzenleme (arada yenisi gelse de) Okur'a, Anytype'ta silinen not Okur'da silinir. Sayfaya hiçbir şey yazılmaz; Okur'daki
    // değişikliğin yazımı ve kayıt kapıyı bekler, çekmeyi kesmez. Kapı açılınca kayıt en yeni hâli yazar, çakışma sanılmaz.
    void test_kapi_kapaliyken_cekme_okura_iner()
    {
        SahteSayfa s = yeniSayfa();
        SahteOkur o;
        const KelimeSayfasiPlani p = plan({u"n1"_s, u"n2"_s, u"n3"_s});
        o.yaz(u"n1"_s, u"bir"_s);
        o.yaz(u"n2"_s, u"iki"_s);
        o.yaz(u"n3"_s, u"üç"_s);
        QVERIFY(sayfaYaz(s, p, o));
        o.yaz(u"n1"_s, u"bir okur"_s, T0 + 60'000);   // ilk sırada: Anytype'a yazımı kapıyı bekler
        duzenle(s, notBloklari(s, u"n2"_s).at(0), u"iki anytype"_s, T0 + 120'000);
        blokSil(s, notBloklari(s, u"n3"_s).at(0), T0 + 120'000);
        o.izin = false;
        o.yerelSurer = true;
        const int once = islemSayisi(s), yama = int(s.yamalar.size());
        const QJsonValue kayitOnce = s.ozellikler.value(KelimeEslemesi::OZELLIK);
        KelimeNotSonucu sonuc;
        QVERIFY(cek(s, p.notlar, o, &sonuc));
        QCOMPARE(islemSayisi(s), once);
        QCOMPARE(int(s.yamalar.size()), yama);
        QCOMPARE(s.ozellikler.value(KelimeEslemesi::OZELLIK), kayitOnce);
        QVERIFY(sonuc.kayitBekliyor);
        QCOMPARE(o.metin(u"n1"_s), u"bir okur"_s);
        QCOMPARE(o.metin(u"n2"_s), u"iki anytype"_s);
        // R3-m3: Anytype'ta silinen not ilk okumada silinmez (çöp bayrağı gecikebilir); SILME_GOZLEMI_MS sonraki okumada silinir.
        QVERIFY(!o.notlar.value(u"n3"_s).silindi);
        // Kapı hâlâ kapalı, Anytype'ta yeniden düzenlendi: o da iner (kendi indirdiği çakışma sanılmaz).
        duzenle(s, notBloklari(s, u"n2"_s).at(0), u"iki daha"_s, T0 + 240'000);
        o.ms += NotEsitleyici::SILME_GOZLEMI_MS;
        KelimeNotSonucu sonuc2;
        QVERIFY(cek(s, p.notlar, o, &sonuc2));
        QCOMPARE(islemSayisi(s), once);
        QVERIFY(o.notlar.value(u"n3"_s).silindi);
        QCOMPARE(o.metin(u"n2"_s), u"iki daha"_s);
        QVERIFY(sonuc2.kayitBekliyor);
        // Kapı açıldı: Okur'daki değişiklik sayfaya, kayıt yazılır; inmiş olanlar yeniden yazılmaz, sürüm grubu yok.
        o.izin = true;
        KelimeNotSonucu sonuc3;
        QVERIFY(cek(s, p.notlar, o, &sonuc3));
        QVERIFY(!sonuc3.kayitBekliyor);
        QCOMPARE(notBolgesi(s), (QStringList{u"bir okur"_s, u"iki daha"_s}));
        QVERIFY(!kaydi(s).notlar.contains(u"n3"_s));
        QCOMPARE(o.metin(u"n2"_s), u"iki daha"_s);
        const int sonra = islemSayisi(s);
        QVERIFY(cek(s, p.notlar, o));
        QCOMPARE(islemSayisi(s), sonra);
    }

    // Genel denetim I-2 (R2-m3'ün kelime eşi): kapı kapalıyken Anytype'taki düzenleme Okur'a indi, taban yalnız yerelde
    // (kayitbekler.k) ilerledi. Kapı açılınca önce kelime_sayfasi koşup sayfanın kaydını yazarsa yerel taban düşmemeli: sonra
    // Anytype'ta yeniden düzenlenen not bayat tabanla "iki taraf değişti" sanılıp Anytype'ın kendi eski metni bu cihazın adıyla
    // "Önceki sürüm" olarak eklenmesin; yeni metin Okur'a insin.
    void test_bekleyen_yerel_kayit_kelime_sayfasi_yaziminda_taban_olur()
    {
        SahteSayfa s = yeniSayfa();
        SahteOkur o;
        KelimeSayfasiPlani p = plan({u"n1"_s, u"n2"_s});
        o.yaz(u"n1"_s, u"bir"_s);
        o.yaz(u"n2"_s, u"iki"_s);
        QVERIFY(sayfaYaz(s, p, o));
        duzenle(s, notBloklari(s, u"n2"_s).at(0), u"iki anytype"_s, T0 + 120'000);
        o.izin = false;
        o.yerelSurer = true;
        KelimeNotSonucu sonuc;
        QVERIFY(cek(s, p.notlar, o, &sonuc));
        QVERIFY(sonuc.kayitBekliyor);
        QCOMPARE(o.metin(u"n2"_s), u"iki anytype"_s);
        // Kapı açıldı. Kuyrukta önce kelime_sayfasi (kelime yeni bir yerde geçti: kayıt değişir); bu arada Anytype'ta yeniden.
        o.izin = true;
        o.yerelSurer = false;
        duzenle(s, notBloklari(s, u"n2"_s).at(0), u"iki daha"_s, T0 + 240'000);
        p.okurBloklari << pb(u"yer:b2"_s, u"paragraph"_s, u"Mektubat"_s);
        // Üründe kelime sayfası yazımı ve not eşitlemesi aynı yerel defteri kullanır (KelimeYazici::yerelDefter ile
        // AnytypeKelimeIsleri'nin not bağlamı: aynı önek); sınamada ikisi ayrı (sahte sayfanın ve SahteOkur'un).
        QVERIFY(o.defter.contains(SayfaYazici::KAYIT_BEKLER_DEFTERI));
        s.defter.insert(SayfaYazici::KAYIT_BEKLER_DEFTERI, o.defter.value(SayfaYazici::KAYIT_BEKLER_DEFTERI));
        QVERIFY(sayfaYaz(s, p, o));
        QVERIFY(cek(s, p.notlar, o));
        for (const QString& t : notBolgesi(s)) QVERIFY2(!t.contains(u"Önceki sürüm"_s), qPrintable(notBolgesi(s).join(u" | "_s)));
        QCOMPARE(notBolgesi(s), (QStringList{u"bir"_s, u"iki daha"_s}));
        QCOMPARE(o.metin(u"n2"_s), u"iki daha"_s);
    }

    // Sürüm grubu bir kez: iki taraf değişti, Okur'a yazım her turda reddediliyor (arada Okur'da değişiyor) → "Önceki sürüm"
    // grubu tek; kayıt HLC'si ilerlemediği için tekilleştirmeyi notun altındaki aynı grup sağlar.
    void test_surum_grubu_yazim_reddinde_tek()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        duzenle(x.s, notBloklari(x.s, u"n2"_s).at(0), u"anytype hali"_s, T0 + 120'000);
        x.o.yaz(u"n2"_s, u"okur hali"_s, T0 + 60'000);
        x.o.reddet = true;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        const auto surumSayisi = [&] {
            int n = 0;
            for (const QString& t : notBolgesi(x.s)) n += t.startsWith(u"Önceki sürüm"_s);
            return n;
        };
        QCOMPARE(surumSayisi(), 1);
        QCOMPARE(x.o.yazimlar.size(), 2);
        x.o.reddet = false;
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(surumSayisi(), 1);
        QCOMPARE(x.o.metin(u"n2"_s), u"anytype hali"_s);
    }

    // Okur notu kısaltınca fazla satır silinir; altında kullanıcının bloğu olan satır silinmez (kullanıcıya kalır, kayıttan
    // çıkar). Sonraki işler dokunmaz.
    void test_okur_notu_kisaltinca_data()
    {
        QTest::addColumn<bool>("cocuklu");
        QTest::newRow("çocuksuz") << false;
        QTest::newRow("çocuklu") << true;
    }
    void test_okur_notu_kisaltinca()
    {
        QFETCH(bool, cocuklu);
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        const QString ikinci = notBloklari(x.s, u"n1"_s).at(1);
        if (cocuklu) QVERIFY(!x.s.kullaniciEkle(QJsonObject{{u"inside"_s, ikinci}}, u"alt satır"_s).isEmpty());
        x.o.yaz(u"n1"_s, u"birinci satır"_s, T0 + 120'000);
        const int yama = int(x.s.yamalar.size());
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        const QList<QJsonObject> silinen = islemleri(x.s, u"delete_block"_s, yama);
        if (cocuklu) {
            QVERIFY(silinen.isEmpty());
            QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"  alt satır"_s, u"öteki"_s}));
        } else {
            QCOMPARE(silinen.size(), 1);
            QCOMPARE(silinen[0].value(u"id"_s).toString(), ikinci);
            QVERIFY(!silinen[0].contains(u"recursive"_s));
            QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"öteki"_s}));
        }
        QCOMPARE(notBloklari(x.s, u"n1"_s).size(), 1);
        QVERIFY(x.o.yazimlar.isEmpty());
        const int once = islemSayisi(x.s);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(islemSayisi(x.s), once);
    }

    // Yarım kalan not eklemesi: blok sayfaya girdi ama yanıt gelmedi (kimlik bilinmiyor). Sonraki iş yerel defterdeki niyetle
    // bloğu sahiplenir: not bir kez durur, kayda girer, Okur'a yazılmaz.
    void test_yarim_kalan_not_eklemesi_ikilenmez()
    {
        IkiNot x;
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        x.o.yaz(u"n3"_s, u"üçüncü not"_s);
        x.p.notlar << u"n3"_s;
        x.s.yanitKaybi = true;
        QVERIFY(!cek(x.s, x.p.notlar, x.o));
        QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"öteki"_s, u"üçüncü not"_s}));
        QVERIFY(!kaydi(x.s).notlar.contains(u"n3"_s));
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QCOMPARE(notBolgesi(x.s), (QStringList{u"birinci satır"_s, u"ikinci satır"_s, u"öteki"_s, u"üçüncü not"_s}));
        QCOMPARE(notBloklari(x.s, u"n3"_s).size(), 1);
        QCOMPARE(kaydi(x.s).notlar.value(u"n3"_s).hlc, x.o.notlar.value(u"n3"_s).hlc);
        QVERIFY(x.o.yazimlar.isEmpty());
        QVERIFY(!x.o.defter.value(u"notyazim"_s).contains(u"n3"_s));
        const int once = islemSayisi(x.s);
        QVERIFY(cek(x.s, x.p.notlar, x.o));
        QVERIFY(sayfaYaz(x.s, x.p, x.o));
        QCOMPARE(islemSayisi(x.s), once);
    }

    // A2-30: Anytype iş parçacığının Okur kaydına yazdığı damga (hlc.son'dan kurulan Hlc) veri iş parçacığına bildirilince
    // VeriServisi onu gözler: hemen sonraki Okur yazımının damgası ondan büyüktür (saat ileri çekilmiş hâlde de; aynı cihaz
    // kimliğiyle aynı damga verilip Okur düzenlemesi "değişmedi" sayılmaz). A2 (sozcuk_notu) ve A1 (not) ayrı.
    void test_disaridan_yazim_hlc_gozlenir_data()
    {
        QTest::addColumn<bool>("sozluk");
        QTest::newRow("A2 sozcuk_notu") << true;
        QTest::newRow("A1 not") << false;
    }
    void test_disaridan_yazim_hlc_gozlenir()
    {
        QFETCH(bool, sozluk);
        QTemporaryDir dizin;
        sinama::TohumSozcuk t;
        t.tdvId = u"hakikat"_s;
        t.gorunen = u"hakikat"_s;
        t.ilkBakis = sinama::gun(2026, 12, 1);
        QVERIFY(sinama::tohumla(QDir(dizin.path()).filePath(u"kelam.sqlite"_s), {t}));
        VeriServisi v;
        v.baslat(dizin.path());
        QVERIFY(v.depo() && v.hlc());
        Depo& d = *v.depo();
        const auto simdi = [] { return QDateTime::currentMSecsSinceEpoch(); };
        // Başka cihazın saati 10 dk ileride: veri iş parçacığının HLC'si onun ms'sinde (yalnız sayaç ilerler).
        v.hlc()->gozlem(Hlc::bicim(simdi() + 600'000, 3, u"baskacihaz"_s));
        const QString n = u"not-1"_s;
        QString d1;
        if (sozluk) {
            v.sozlukNotKaydet(1, n, u"hakikat|"_s, u"ilk"_s);
            const auto k = d.kayit(sozluk_ns::NOT, n);
            QVERIFY(k && !k->silindi);
            Hlc a(v.hlc()->cihaz(), simdi, d.durum(u"hlc.son"_s).value_or(QString()));   // AnytypeKelimeIsleri kalıbı
            const auto y = SozlukYazici(d, a, simdi).notMetniYaz(n, k->hlc, u"anytype"_s);
            QVERIFY(y);
            d1 = *y;
            v.sozlukDisaridanYazildi({n});
            v.sozlukNotKaydet(2, n, u"hakikat|"_s, u"okur"_s);
            const auto s = d.kayit(sozluk_ns::NOT, n);
            QCOMPARE(s->doc->value(u"metin"_s).toString(), u"okur"_s);
            QVERIFY2(s->hlc > d1, qPrintable(s->hlc + u" <= "_s + d1));
        } else {
            Isaret i;
            i.anahtar = n;
            i.kitap = sinama::TOHUM_KITABI;
            i.bolum = 1;
            i.bas = 0;
            i.son = 5;
            i.notMetni = u"ilk"_s;
            i.renk = u"sari"_s;
            d.yerelYaz(isaret_ns::NOT, n, i.belge(), v.hlc()->damga());
            d.durumYaz(u"hlc.son"_s, v.hlc()->son());
            const auto k = d.kayit(isaret_ns::NOT, n);
            Hlc a(v.hlc()->cihaz(), simdi, d.durum(u"hlc.son"_s).value_or(QString()));   // AnytypeServisi notlariEsitle kalıbı
            const auto y = IsaretYazici(d, a).notMetniYaz(n, k->hlc, u"anytype"_s);
            QVERIFY(y);
            d1 = *y;
            v.isaretlerDisaridanYazildi({n});
            YerImi yi;
            yi.anahtar = u"y1"_s;
            yi.kitap = sinama::TOHUM_KITABI;
            yi.bolum = 1;
            v.yerImiYaz(1, yi);
            const auto s = d.kayit(isaret_ns::YER_IMI, u"y1"_s);
            QVERIFY(s && !s->silindi);
            QVERIFY2(s->hlc > d1, qPrintable(s->hlc + u" <= "_s + d1));
        }
    }

    // A2-32 N2 (i): VeriServisi hlc.son'u yalnız büyütür. Anytype iş parçacığı (hlcSakla) daha büyük bir damgayı saklamış, haberi
    // veri iş parçacığına henüz ulaşmamışken bir Okur yazımı saklananı küçültmez (uygulama o arada kapanırsa sonraki açılışın Hlc'si
    // Anytype'ın yazdığı damganın altına inmesin).
    void test_veri_servisi_hlc_son_kucultmez()
    {
        QTemporaryDir dizin;
        sinama::TohumSozcuk t;
        t.tdvId = u"hakikat"_s;
        t.gorunen = u"hakikat"_s;
        t.ilkBakis = sinama::gun(2026, 12, 1);
        QVERIFY(sinama::tohumla(QDir(dizin.path()).filePath(u"kelam.sqlite"_s), {t}));
        VeriServisi v;
        v.baslat(dizin.path());
        QVERIFY(v.depo() && v.hlc());
        Depo& d = *v.depo();
        const QString buyuk = Hlc::bicim(QDateTime::currentMSecsSinceEpoch() + 600'000, 5, v.hlc()->cihaz());
        d.durumYaz(u"hlc.son"_s, buyuk);
        v.sozlukNotKaydet(1, u"not-1"_s, u"hakikat|"_s, u"okur"_s);
        QVERIFY(d.kayit(sozluk_ns::NOT, u"not-1"_s));
        QCOMPARE(d.durum(u"hlc.son"_s).value_or(QString()), buyuk);
        v.konumYaz(sinama::TOHUM_KITABI, u"{}"_s, 0.1);
        QCOMPARE(d.durum(u"hlc.son"_s).value_or(QString()), buyuk);
    }

    // K8: genel karar A1 kararının düz metin eşi; A1 yolu (karar(OkurNotu…), esitle) değişmez (not_esitle.json ortak fikstürünü
    // anytype_ortak bayt bayt denetler). Okur metni aynıysa yalnız HLC'si ilerleyen kayıt değişmiş sayılmaz.
    void test_genel_karar_a1_fiksturu_ayni()
    {
        using K = NotEsitleyici::Karar;
        EslemeKaydi::Not kayit;
        kayit.bloklar = {u"b1"_s};
        const QJsonArray eskiBloklar = NotBloklari::duzMetinden(u"eski"_s);
        kayit.ozet = NotBloklari::ozet(eskiBloklar);
        kayit.duzOzet = NotBloklari::duzOzet(u"eski"_s);
        kayit.hlc = Hlc::bicim(T0, 1, CIHAZ);
        const QString eskiHlc = Hlc::bicim(T0 - 1, 1, CIHAZ), yeniHlc = Hlc::bicim(T0 + 10'000, 1, CIHAZ);
        const QJsonArray yeniBloklar = NotBloklari::duzMetinden(u"anytype"_s);
        int sayi = 0;
        for (const QString& okurHlc : {eskiHlc, kayit.hlc, yeniHlc})
            for (const QJsonArray& bloklar : {eskiBloklar, yeniBloklar})
                for (const qint64 degisme : {T0 + 5'000, T0 + 20'000}) {
                    OkurNotu o;
                    o.hlc = okurHlc;
                    o.isaret.notMetni = u"okur"_s;
                    const K a1 = NotEsitleyici::karar(o, kayit, bloklar, degisme);
                    QCOMPARE(NotEsitleyici::karar(okurHlc, u"okur"_s, kayit, bloklar, degisme), a1);
                    // Metni aynı, HLC'si ilerlemiş kayıt: Okur değişmemiştir.
                    const K ayni = NotEsitleyici::karar(okurHlc, u"eski"_s, kayit, bloklar, degisme);
                    QCOMPARE(ayni, bloklar == yeniBloklar ? K::YalnizAnytype : K::Degismedi);
                    ++sayi;
                }
        QCOMPARE(sayi, 12);
        QCOMPARE(NotEsitleyici::karar(yeniHlc, u"okur"_s, kayit, yeniBloklar, T0 + 5'000), K::Ikisi_OkurYeni);
        QCOMPARE(NotEsitleyici::karar(yeniHlc, u"okur"_s, kayit, yeniBloklar, T0 + 20'000), K::Ikisi_AnytypeYeni);
        QFile f(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/anytype-ortak/not_esitle.json"));
        QVERIFY2(f.exists(), qPrintable(f.fileName()));
    }

    // Servisin kelime_cek işi: sayfa okunur, Anytype'taki düzenleme Okur'un `sozcuk_notu`suna yazılır (sinyal), yankı yok; salt
    // okunur not işaretlenir ve servis yeniden kurulunca da bilinir.
    void test_servis_kelime_cek()
    {
        QTemporaryDir dizin;
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        sinama::TohumSozcuk t;
        t.tdvId = u"hakikat"_s;
        t.gorunen = u"hakikat"_s;
        t.tdvBaslik = u"Hakikat"_s;
        t.ilkBakis = sinama::gun(2026, 12, 1);
        t.bakislar = {sinama::TohumBakis{u"bu hakikat ki"_s, u"hakikat"_s, 0, 0, 0}};
        QVERIFY(sinama::tohumla(yol, {t}));
        const QString notAnahtari = u"not-1"_s;
        const QString silinecek = u"not-2"_s;   // A2-32 N1: Anytype'ta silinir (b.sil sarmalayıcısı)
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan"_s);
            d.durumYaz(u"cihaz.kurulum"_s, CIHAZ);
            const SozcukNotu n{notAnahtari, u"hakikat|"_s, u"ilk not"_s, 1000, 1000};
            d.yerelYaz(sozluk_ns::NOT, notAnahtari, n.belge(), Hlc::bicim(T0, 1, CIHAZ));
            const SozcukNotu n2{silinecek, u"hakikat|"_s, u"silinecek not"_s, 1100, 1100};
            d.yerelYaz(sozluk_ns::NOT, silinecek, n2.belge(), Hlc::bicim(T0, 2, CIHAZ));
            d.gidenTemizle();
        }
        SahteMotor motor;
        SahteHttpSunucusu sunucu([&motor](const SahteHttpSunucusu::Istek& r) { return motor.isle(r); });
        const auto ayar = [&] {
            AnytypeServisi::Ayar a;
            a.veriDizini = dizin.path();
            a.ag = AgKipi::YalnizYerel;
            a.otomatikBaslat = false;
            a.kendiliginden = false;
            a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
                return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
            };
            return a;
        };
        const auto bos = std::make_shared<const HerkulAnlamlari>();
        QString sayfa;
        {
            Calisan c(ayar());
            QSignalSpy yazilan(c.servis.get(), &AnytypeServisi::sozlukDisaridanYazildi);
            QSignalSpy saltOkunur(c.servis.get(), &AnytypeServisi::kelimeSaltOkunurlarDegisti);
            c.baslat();
            c.yurut([&] {
                c.servis->sinamaHazirYap();
                c.servis->sinamaJsonApi(sunucu.adres());
                c.servis->sinamaHerkul([bos] { return bos; }, 300'000);
                c.servis->isEkle({KELIME_SAYFASI_ISI, u"hakikat"_s, {}});
            });
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
            QString notBlogu;
            QStringList silinenBloklar;
            {
                QMutexLocker l(&motor.kilit);
                for (auto it = motor.nesneler.cbegin(); it != motor.nesneler.cend(); ++it)
                    if (it->value(u"properties"_s).toObject().value(u"okur_kelime_anahtari"_s).toString() == u"hakikat"_s)
                        sayfa = it.key();
                QVERIFY(!sayfa.isEmpty());
                const KelimeEslemesi k = KelimeEslemesi::coz(
                    motor.nesneler[sayfa].value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString());
                QVERIFY(k.notlar.contains(notAnahtari));
                QVERIFY(k.notlar.contains(silinecek));
                notBlogu = k.notlar.value(notAnahtari).bloklar.value(0);
                silinenBloklar = k.notlar.value(silinecek).bloklar;
                QVERIFY(!silinenBloklar.isEmpty());
                QJsonArray b = motor.nesneler[sayfa].value(u"blocks"_s).toArray();
                for (int i = 0; i < b.size(); ++i)
                    if (b[i].toObject().value(u"id"_s).toString() == notBlogu) {
                        QJsonObject o = b[i].toObject();
                        QCOMPARE(o.value(u"text"_s).toString(), u"ilk not"_s);
                        o[u"text"_s] = u"Anytype'ta düzeltildi"_s;
                        b[i] = o;
                    }
                motor.nesneler[sayfa].insert(u"blocks"_s, b);
            }
            QVERIFY(yazilan.isEmpty());
            c.yurut([&] { c.servis->isEkle({KELIME_CEK_ISI, u"hakikat"_s, {}}); });
            QTRY_COMPARE_WITH_TIMEOUT(yazilan.size(), 1, 8000);
            QCOMPARE(yazilan.at(0).at(0).toStringList(), QStringList{notAnahtari});
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
            const auto hlcSonu = [&](Depo& d, const QString& n) {
                const QString son = d.durum(u"hlc.son"_s).value_or(QString());
                const QString kayit = d.kayit(sozluk_ns::NOT, n)->hlc;
                return std::pair{son >= kayit, n + u": "_s + son + u" < "_s + kayit};
            };
            {
                Depo d(yol);
                QVERIFY(d.ac());
                QCOMPARE(d.kayit(sozluk_ns::NOT, notAnahtari)->doc->value(u"metin"_s).toString(), u"Anytype'ta düzeltildi"_s);
                QVERIFY(d.gidenSayisi() > 0);
                // A2-32 N1: Okur'a yazan yolun (b.yaz) damgası hlc.son'da (yeniden açılışta Hlc altına inmez).
                const auto [tamam, neden] = hlcSonu(d, notAnahtari);
                QVERIFY2(tamam, qPrintable(neden));
            }
            // Kullanıcı Anytype'ta ikinci notu siler: Okur'da da silinir; silen yolun (b.sil) damgası da hlc.son'da.
            {
                QMutexLocker l(&motor.kilit);
                QJsonArray kalan;
                for (const QJsonValue& v : motor.nesneler[sayfa].value(u"blocks"_s).toArray())
                    if (!silinenBloklar.contains(v.toObject().value(u"id"_s).toString()))
                        kalan.append(v);
                motor.nesneler[sayfa].insert(u"blocks"_s, kalan);
            }
            c.yurut([&] { c.servis->isEkle({KELIME_CEK_ISI, u"hakikat"_s, {}}); });
            QTRY_COMPARE_WITH_TIMEOUT(yazilan.size(), 2, 8000);
            QCOMPARE(yazilan.at(1).at(0).toStringList(), QStringList{silinecek});
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
            {
                Depo d(yol);
                QVERIFY(d.ac());
                QVERIFY(d.kayit(sozluk_ns::NOT, silinecek)->silindi);
                const auto [tamam, neden] = hlcSonu(d, silinecek);
                QVERIFY2(tamam, qPrintable(neden));
            }
            // Yankı yok: yeniden çekme ve sayfa yazımı Okur'a da sayfaya da bir şey yazmaz.
            int v = 0;
            {
                QMutexLocker l(&motor.kilit);
                v = motor.nesneler[sayfa].value(u"v"_s).toInt();
            }
            c.yurut([&] {
                c.servis->isEkle({KELIME_CEK_ISI, u"hakikat"_s, {}});
                c.servis->isEkle({KELIME_SAYFASI_ISI, u"hakikat"_s, {}});
            });
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
            QCOMPARE(yazilan.size(), 2);
            {
                QMutexLocker l(&motor.kilit);
                QCOMPARE(motor.nesneler[sayfa].value(u"v"_s).toInt(), v);
                // Kullanıcı notu renklendirir: salt okunur.
                QJsonArray b = motor.nesneler[sayfa].value(u"blocks"_s).toArray();
                for (int i = 0; i < b.size(); ++i)
                    if (b[i].toObject().value(u"id"_s).toString() == notBlogu) {
                        QJsonObject o = b[i].toObject();
                        o[u"color"_s] = u"red"_s;
                        b[i] = o;
                    }
                motor.nesneler[sayfa].insert(u"blocks"_s, b);
            }
            c.yurut([&] { c.servis->kelimeCek(u"hakikat"_s); });
            QTRY_VERIFY_WITH_TIMEOUT(!saltOkunur.isEmpty() && saltOkunur.last().at(0).toStringList() == QStringList{notAnahtari}, 8000);
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 8000);
        }
        {
            Depo d(yol);
            QVERIFY(d.ac());
            QCOMPARE(d.durum(KelimeYazici::saltOkunurAnahtari(notAnahtari)).value_or(QString()), u"1"_s);
        }
        // Yeniden kurulan servis açılışta salt okunurları yayar.
        Calisan c(ayar());
        QSignalSpy saltOkunur(c.servis.get(), &AnytypeServisi::kelimeSaltOkunurlarDegisti);
        c.baslat();
        QTRY_VERIFY_WITH_TIMEOUT(!saltOkunur.isEmpty(), 3000);
        QCOMPARE(saltOkunur.last().at(0).toStringList(), QStringList{notAnahtari});
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiKelimeNot() { return new TstAnytypeKelimeNot; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_MAIN(TstAnytypeKelimeNot)
#endif
#include "tst_anytype_kelime_not.moc"
