// Sözlük okuma modeli (SozlukOzeti) ve yerel yazıcı (SozlukYazici), Task 3. Android SozlukDeposuTest'in veri
// yanının karşılıkları; Depo gerçek (geçici SQLite). Android'deki sözcük/bakış/not/açılış/gizli tabloları
// masaüstünde kayit satırlarıdır; okumalar SozlukOzeti::kur ile kurulan anlık görüntüden yapılır.

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"
#include "cekirdek/sozluk/SozlukAdAlanlari.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/sozluk/SozlukYazici.h"
#include "yardimci/Yavas.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 GUN = kelime_solma::GUN_MS;
const QString KURULUM = u"a1b2c3d4e5f60718293a4b5c6d7e8f90"_s;

BakSonucu fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return sozluk_json::bak(f.readAll());
}

// Android SozlukDeposuTest.bakJson: TDV "dogrudan", isteğe bağlı Kubbealtı nesnesi (JSON metni).
BakSonucu bakJson(const QString& kelime, const QString& tdvId, const QString& baslik,
                  const QString& kubbealti = u"null"_s, const QString& tanim = QString())
{
    const QString t = tanim.isNull() ? u"tanım "_s + tdvId : tanim;
    const QString json = uR"({"kelime":"%1","ifade":null,"yontem":"kural",)"
                         uR"("tdv":{"id":"%2","baslik":"%3","tanim":"%4","ozet":"","url":"u","emin":true,"tur":"dogrudan"},)"
                         uR"("kubbealti":%5})"_s.arg(kelime, tdvId, baslik, t, kubbealti);
    return sozluk_json::bak(json.toUtf8());
}

QString kubbealtiJson(const QString& id, const QString& baslik)
{
    return uR"({"id":"%1","baslik":"%2","arapca":null,"gramer":null,"giris":"g","anlamlar":[],"emin":true})"_s.arg(
        id, baslik);
}

QStringList basliklar(const QList<TdvSatiri>& l)
{
    QStringList s;
    for (const TdvSatiri& r : l)
        s << r.baslik;
    return s;
}

QStringList anahtarlar(const QList<KelimeSatiri>& l)
{
    QStringList s;
    for (const KelimeSatiri& r : l)
        s << r.sozcuk;
    return s;
}

QSet<QString> kume(const QJsonValue& dizi)
{
    QSet<QString> s;
    for (const QJsonValue& v : dizi.toArray())
        s.insert(v.toString());
    return s;
}

QJsonArray renkOrnekleri()
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/e2e/src/test/resources/renk-ornekleri.json"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Ortak örnekler yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object().value(u"ornekler"_s).toArray();
}

// Ortak renk örneklerinin cihazı: gerçek depo ve yazıcı; yanında aynı yazımların GUI'deki iyimser özeti.
struct RenkCihazi {
    QTemporaryDir dizin;
    Depo depo{dizin.filePath(u"depo.sqlite"_s)};
    QString ad;
    qint64& zaman;
    Hlc hlc{ad, [this] { return zaman; }};
    SozlukYazici yazici{depo, hlc, [this] { return zaman; }};
    SozlukOzeti iyimser;
    int bakis = 0;

    RenkCihazi(const QString& a, qint64& z) : ad(a), zaman(z)
    {
        if (!depo.ac())
            qFatal("depo açılmadı");
    }
    void uygula(IyimserYazim y)
    {
        y.zaman = zaman;
        iyimser.iyimserUygula(y);
    }
    // Öbür cihazın bütün kayıtları, eşitlemenin kurallarıyla (son yazan kazanır).
    void al(const QList<Kayit>& kayitlar)
    {
        SozlukAdAlanlari alanlar(depo, ad);
        QVERIFY(depo.islem([&] {
            for (const Kayit& k : kayitlar) {
                const auto yerel = depo.kayit(k.ns, k.key);
                if (k.ns == sozluk_ns::RENK && yerel && yerel->hlc >= k.hlc)
                    continue;
                (void)alanlar.uygula(UzakKayit{k.ns, k.key, k.doc, k.hlc, k.silindi, 1}, false);
            }
        }));
    }
    QList<Kayit> hepsi() const
    {
        QList<Kayit> l;
        for (const QString& ns : {sozluk_ns::RENK, sozluk_ns::BAKIS, sozluk_ns::ACILIS, sozluk_ns::SOZCUK})   // renk sözcükten önce
            l << depo.kayitlar(ns);
        return l;
    }
};

} // namespace

class SozlukDeposuSinamasi : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dizin;
    std::unique_ptr<Depo> depo;
    std::unique_ptr<Hlc> hlc;
    std::unique_ptr<SozlukYazici> yazici;
    qint64 zaman = 1000;
    int bakisSayaci = 0;

    const BakisYeri yer{u"kitap-1"_s, 3, 120, u"{\"k\":1}"_s, u"bağlam metni"_s};

    SozlukOzeti ozet() const { return SozlukOzeti::kur(*depo); }

    QString yeniBakisAnahtari() { return u"bakis-%1"_s.arg(++bakisSayaci); }

    // Yerel bakış (Android depo.bak(istek, yer) sonrası kaydet): sözcük anahtarını döndürür.
    QString bak(const BakSonucu& sonuc, const QString& basilan, bool yerli = true)
    {
        const std::optional<QString> s =
            yazici->bakisKaydet(sonuc, basilan, yerli ? std::optional<BakisYeri>(yer) : std::nullopt,
                                yeniBakisAnahtari());
        if (!s)
            qFatal("bakisKaydet sözcük yazmadı");
        return *s;
    }

    // Öbür cihazın payı (eşitlemeyle gelmiş gibi; Task 2 birlesikYaz).
    void uzakPay(const QString& site, const QString& maddeId, const QString& cihaz, int sayi)
    {
        QVERIFY(depo->islem([&] {
            depo->birlesikYaz(sozluk_ns::ACILIS, acilisAnahtariKur(site, maddeId, cihaz),
                              Acilis{sayi, 10}.belge(), Hlc::bicim(10, 0, cihaz), 1);
        }));
    }

    QStringList gidenler() const
    {
        QStringList l;
        for (const Depo::Giden& g : depo->giden(-1)) {
            const auto k = depo->kayit(g.ns, g.key);
            l << g.ns + u'/' + g.key + (k && k->silindi ? u" silindi"_s : QString());
        }
        l.sort();
        return l;
    }

    // KESİM: "kesimi" biçimiyle bakılmış, Kubbealtı maddesi bir kez açılmış.
    static BakSonucu cift(const QString& kelime, const QString& baslik, const QString& tdv, const QString& kub)
    {
        BakSonucu r = bakJson(kelime, tdv, baslik, kub.isEmpty() ? u"null"_s : kubbealtiJson(kub, baslik));
        if (tdv.isEmpty())
            r.tdv.reset();
        return r;
    }

    QString kesimAc()
    {
        const QString s = bak(bakJson(u"kesimi"_s, u"kesim"_s, u"KESİM"_s, kubbealtiJson(u"k-kesim"_s, u"KESİM"_s)),
                              u"kesimi"_s);
        yazici->maddeAcildi(u"kubbealti"_s, u"k-kesim"_s);
        return s;
    }

private slots:
    void init()
    {
        dizin = std::make_unique<QTemporaryDir>();
        QVERIFY(dizin->isValid());
        depo = std::make_unique<Depo>(dizin->filePath(u"depo.sqlite"_s));
        QVERIFY(depo->ac());
        zaman = 1000;
        bakisSayaci = 0;
        hlc = std::make_unique<Hlc>(KURULUM, [this] { return zaman; });
        yazici = std::make_unique<SozlukYazici>(*depo, *hlc, [this] { return ++zaman; });
    }

    void cleanup()
    {
        yazici.reset();
        hlc.reset();
        depo.reset();
        dizin.reset();
    }

    // --- yazıcı: bakış ---

    void hlc_cihazi_kurulum_kimligi() { QCOMPARE(hlc->cihaz(), KURULUM); }

    // Geçersiz girdi yazılmadan reddedilir: bakış yeri verilmiş ama bakış anahtarı boş (sözcük de yazılmaz),
    // notun sözcük anahtarı ayrıştırılamıyor.
    void gecersiz_anahtarlar_yazilmaz()
    {
        QVERIFY(!yazici->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, yer, QString()));
        QVERIFY(depo->butunKayitlar().isEmpty());
        QCOMPARE(depo->gidenSayisi(), 0);
        // Yer yoksa bakış anahtarı gerekmez: yalnız sözcük yazılır.
        QCOMPARE(yazici->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, std::nullopt, QString()),
                 std::optional<QString>(u"ihlas|694355"_s));
        QCOMPARE(gidenler(), QStringList{u"sozcuk/ihlas|694355"_s});
        // Reddedilen not çağırana bildirilir (false); geçersiz not anahtarı da reddedilir.
        for (const QString& gecersiz : {u"gecersiz"_s, u"|"_s, QString()})
            QVERIFY(!yazici->notKaydet(u"n1"_s, gecersiz, u"not metni"_s));
        QVERIFY(!yazici->notKaydet(QString(), u"ihlas|694355"_s, u"not metni"_s));
        QVERIFY(!depo->kayit(sozluk_ns::NOT, u"n1"_s));
        QCOMPARE(gidenler(), QStringList{u"sozcuk/ihlas|694355"_s});
    }

    // İşlem geri alınınca DepoHatasi asıl SQL nedenini taşır.
    void islem_hatasi_nedeni_tasir()
    {
        const QString ad = u"tst_sozluk_deposu_engel"_s;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, ad);
            db.setDatabaseName(dizin->filePath(u"depo.sqlite"_s));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec(u"CREATE TRIGGER engel BEFORE INSERT ON giden BEGIN SELECT RAISE(ABORT, 'deneme-engeli'); END"_s));
            db.close();
        }
        QSqlDatabase::removeDatabase(ad);
        try {
            yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
            QFAIL("DepoHatasi bekleniyordu");
        } catch (const DepoHatasi& h) {
            const QString ileti = QString::fromUtf8(h.what());
            QVERIFY2(ileti.contains(u"maddeAcildi"_s), qPrintable(ileti));
            QVERIFY2(ileti.contains(u"deneme-engeli"_s), qPrintable(ileti));
        }
        QVERIFY(depo->butunKayitlar().isEmpty());
    }

    void bakis_tur_ve_basilan_yazilis_kaydedilir()
    {
        const QString s = bak(bakJson(u"İhlâsı"_s, u"ihlas"_s, u"İHLÂS"_s), u"İhlâsı"_s);
        QCOMPARE(s, u"ihlas|"_s);
        const SozlukOzeti o = ozet();
        QCOMPARE(o.sozcukler.value(s).tdvTur, TUR_DOGRUDAN);
        QCOMPARE(o.bakislar.value(s).size(), 1);
        QCOMPARE(o.bakislar.value(s).first().katliYazilis, katliAnahtar(u"İhlâsı"_s));
        QCOMPARE(o.bakislar.value(s).first().katliYazilis, u"ihlası"_s);

        // Fikstür: ilgili tür ("zaman") ve basılan yazılış katlanır.
        const QString z = bak(fikstur(u"bak-ilgili"_s), u"zamânı"_s);
        QCOMPARE(z, u"zaman|742896"_s);
        QCOMPARE(ozet().sozcukler.value(z).tdvTur, TUR_ILGILI);
        QCOMPARE(ozet().bakislar.value(z).first().katliYazilis, katliAnahtar(u"zamânı"_s));
    }

    void ekli_ve_yalin_ayni_sozcuk()
    {
        const QString a = bak(fikstur(u"bak-ihlas"_s), u"ihlâsla"_s);
        const QString b = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        QCOMPARE(a, b);
        QCOMPARE(a, u"ihlas|694355"_s);
        const SozlukOzeti o = ozet();
        QCOMPARE(o.sozcukler.size(), 1);
        QCOMPARE(o.bakislar.value(a).size(), 2);
        // Tarih azalan: son bakış önce.
        QCOMPARE(o.bakislar.value(a).at(0).katliYazilis, u"ihlas"_s);
        QCOMPARE(o.bakislar.value(a).at(1).katliYazilis, u"ihlasla"_s);
        QVERIFY(o.bakislar.value(a).at(0).tarih > o.bakislar.value(a).at(1).tarih);
        // İlk bakış kalır, son bakış ilerler.
        const Sozcuk s = o.sozcukler.value(a);
        QVERIFY(s.sonBakis > s.ilkBakis);
        QCOMPARE(s.gorunen, u"İHLÂS"_s);   // Kubbealtı başlığı önce
    }

    void bakis_yeri_kaydedilir()
    {
        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        const SozlukOzeti o = ozet();
        const Bakis b = o.bakislar.value(s).value(0);
        QCOMPARE(b.anahtar, u"bakis-1"_s);
        QCOMPARE(b.sozcuk, s);
        QCOMPARE(b.kitapId, u"kitap-1"_s);
        QCOMPARE(b.bolum, 3);
        QCOMPARE(b.konum, 120);
        QCOMPARE(b.locatorJson, std::optional<QString>(u"{\"k\":1}"_s));
        QCOMPARE(b.cevreMetin, u"bağlam metni"_s);
        QCOMPARE(o.sozcukler.value(s).kubbealtiId, u"694355"_s);
        QCOMPARE(o.sozcukler.value(s).tdvId, u"ihlas"_s);
        // Bakış tarihi sözcüğün son bakışıdır (aynı an).
        QCOMPARE(b.tarih, o.sozcukler.value(s).sonBakis);
        // İki yazım da gönderilecek.
        QCOMPARE(gidenler(), (QStringList{u"sozcuk/ihlas|694355"_s, u"sozcuk_bakis/bakis-1"_s}));

        // Yer yoksa yalnız sözcük güncellenir, bakış yazılmaz.
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, false);
        QCOMPARE(ozet().bakislar.value(s).size(), 1);
    }

    void iki_sozluk_bos_kaydetmez()
    {
        const std::optional<QString> s =
            yazici->bakisKaydet(fikstur(u"bak-bos"_s), u"qxzv"_s, yer, yeniBakisAnahtari());
        QVERIFY(!s);
        QVERIFY(depo->butunKayitlar().isEmpty());
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    void tdv_alanlari_bos_gitmez()
    {
        // Doldurma kuralı: boş gelen TDV başlığı/tanımı doluyu ezmez (yazılan ve gönderilen belgede dolu kalır).
        const QString s = bak(bakJson(u"zaman"_s, u"zaman"_s, u"ZAMAN"_s, u"null"_s, u"zaman tanımı"_s), u"zaman"_s);
        QJsonObject doc = *depo->kayit(sozluk_ns::SOZCUK, s)->doc;
        doc.insert(u"gelecek"_s, 7);   // telefonun yeni sürümünden bilinmeyen alan
        depo->yerelYaz(sozluk_ns::SOZCUK, s, doc, hlc->damga());
        depo->gidenTemizle();

        bak(bakJson(u"zaman"_s, u"zaman"_s, QString(), u"null"_s, u""_s), u"zaman"_s);
        const auto k = depo->kayit(sozluk_ns::SOZCUK, s);
        QCOMPARE(k->doc->value(u"tdvBaslik"_s).toString(), u"ZAMAN"_s);
        QCOMPARE(k->doc->value(u"tdvTanim"_s).toString(), u"zaman tanımı"_s);
        QCOMPARE(k->doc->value(u"gelecek"_s).toInt(), 7);
        QCOMPARE(depo->gidenHlc(sozluk_ns::SOZCUK, s), std::optional<QString>(k->hlc));
        QCOMPARE(ozet().sozcukler.value(s).tdvBaslik, u"ZAMAN"_s);
    }

    // --- Kelimelerim ---

    void kelimelerim_son_bakisa_gore()
    {
        const QString a = bak(bakJson(u"ihlâs"_s, u"ihlas"_s, u"İHLÂS"_s, kubbealtiJson(u"1"_s, u"İHLÂS"_s)), u"ihlâs"_s);
        const QString b = bak(bakJson(u"kitap"_s, u"kitap"_s, u"KİTAP"_s, kubbealtiJson(u"2"_s, u"KİTAP"_s)), u"kitap"_s);
        BakSonucu yalnizKubbealti;
        yalnizKubbealti.kelime = u"ihtisab"_s;
        yalnizKubbealti.kubbealti = KubbealtiOzet{u"3"_s, u"İHTİSAB"_s, {}, {}, {}, {}, true};
        const QString c = bak(yalnizKubbealti, u"ihtisab"_s);
        bak(bakJson(u"ihlâs"_s, u"ihlas"_s, u"İHLÂS"_s, kubbealtiJson(u"1"_s, u"İHLÂS"_s)), u"ihlâs"_s);   // a yeniden

        const QList<KelimeSatiri> hepsi = kelimeSuz(ozet().kelimelerim(), QString(), Siralama::Eklenme);
        QCOMPARE(anahtarlar(hepsi), (QStringList{a, c, b}));
        // TDV maddesi olmayan kelime (c) Kubbealtı sekmesiyle açılır.
        QCOMPARE(hepsi.at(0).tdvVar, true);
        QCOMPARE(hepsi.at(1).tdvVar, false);
        QCOMPARE(hepsi.at(2).tdvVar, true);
        QCOMPARE(hepsi.at(0).bakisSayisi, 2);
        QCOMPARE(hepsi.at(0).gorunen, u"İHLÂS"_s);
        QCOMPARE(hepsi.at(0).sonBakis, ozet().sozcukler.value(a).sonBakis);
        QCOMPARE(anahtarlar(kelimeSuz(ozet().kelimelerim(), u"İHL"_s, Siralama::Eklenme)), QStringList{a});
        QCOMPARE(anahtarlar(kelimeSuz(ozet().kelimelerim(), u"yok"_s, Siralama::Eklenme)), QStringList());
        // Alfabe (tr): İHLÂS, İHTİSAB, KİTAP.
        QCOMPARE(anahtarlar(kelimeSuz(ozet().kelimelerim(), QString(), Siralama::Alfabe)), (QStringList{a, c, b}));
    }

    // --- notlar ---

    // Ebeveyni canlı olmayan sözcüğe not yazılmaz ve gönderilmez (yetim not): sözcük hiç yoksa ya da başka cihazdan
    // silindiyse (eşitleme arada sözcüğü kaldırdı) notKaydet reddeder; telefonda yabancı anahtar da reddederdi.
    void yetim_not_reddedilir()
    {
        QVERIFY(!yazici->notKaydet(u"n1"_s, u"ihlas|694355"_s, u"not"_s));   // sözcük yok
        QVERIFY(!depo->kayit(sozluk_ns::NOT, u"n1"_s));
        QCOMPARE(depo->gidenSayisi(), 0);

        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        QVERIFY(yazici->notKaydet(u"n1"_s, s, u"ilk"_s));
        // Sözcük uzaktan silindi (not henüz gitmedi: yalnız ebeveyn).
        QVERIFY(depo->islem([&] { depo->kademeliSil(sozluk_ns::SOZCUK, s); }));
        depo->gidenTemizle();
        QVERIFY(!yazici->notKaydet(u"n1"_s, s, u"düzenleme"_s));
        QVERIFY(!yazici->notKaydet(u"n2"_s, s, u"yeni"_s));
        QCOMPARE(depo->gidenSayisi(), 0);
        QCOMPARE(depo->kayit(sozluk_ns::NOT, u"n1"_s)->doc->value(u"metin"_s).toString(), u"ilk"_s);
        QVERIFY(!depo->kayit(sozluk_ns::NOT, u"n2"_s));
    }

    void not_ekle_guncelle_sil()
    {
        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        depo->gidenTemizle();

        QVERIFY(!yazici->notKaydet(u"n1"_s, s, u"   "_s));   // boş metin yazılmaz (reddedilir)
        QVERIFY(!depo->kayit(sozluk_ns::NOT, u"n1"_s));
        QCOMPARE(depo->gidenSayisi(), 0);

        QVERIFY(yazici->notKaydet(u"n1"_s, s, u"  ilk  "_s));
        SozcukNotu n = ozet().notlar.value(s).value(0);
        QCOMPARE(n.anahtar, u"n1"_s);
        QCOMPARE(n.metin, u"ilk"_s);
        QCOMPARE(n.olusturma, n.guncelleme);
        QCOMPARE(gidenler(), QStringList{u"sozcuk_notu/n1"_s});

        QVERIFY(yazici->notKaydet(u"n1"_s, s, u"değişti"_s));
        const SozcukNotu g = ozet().notlar.value(s).value(0);
        QCOMPARE(ozet().notlar.value(s).size(), 1);
        QCOMPARE(g.metin, u"değişti"_s);
        QCOMPARE(g.olusturma, n.olusturma);
        QVERIFY(g.guncelleme > n.guncelleme);

        // Aynı metin yeniden yazılmaz (gönderim kabarmaz).
        depo->gidenTemizle();
        QVERIFY(yazici->notKaydet(u"n1"_s, s, u"değişti "_s));   // kayıtlı metinle aynı: kabul, yazım yok
        QCOMPARE(depo->gidenSayisi(), 0);

        // İkinci not; guncelleme azalan sıra.
        QVERIFY(yazici->notKaydet(u"n2"_s, s, u"ikinci"_s));
        QCOMPARE(ozet().notlar.value(s).size(), 2);
        QCOMPARE(ozet().notlar.value(s).at(0).anahtar, u"n2"_s);

        depo->gidenTemizle();
        yazici->notSil(u"n1"_s);
        yazici->notSil(u"n2"_s);
        QVERIFY(ozet().notlar.value(s).isEmpty());
        // Mezar taşı kalır ve gönderilir.
        QVERIFY(depo->kayit(sozluk_ns::NOT, u"n1"_s)->silindi);
        QCOMPARE(gidenler(), (QStringList{u"sozcuk_notu/n1 silindi"_s, u"sozcuk_notu/n2 silindi"_s}));
        // Olmayan notu silmek iz bırakmaz.
        yazici->notSil(u"yok"_s);
        QVERIFY(!depo->kayit(sozluk_ns::NOT, u"yok"_s));
    }

    // --- açılış sayıları ---

    void acilis_sayisi_madde_basina()
    {
        for (int i = 0; i < 3; ++i)
            yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        const qint64 sonAcilis = zaman;
        yazici->maddeAcildi(u"kubbealti"_s, u"694355"_s);
        const SozlukOzeti o = ozet();
        QCOMPARE(o.acilis(u"tdv"_s, u"ihlas"_s), 3);
        QCOMPARE(o.acilis(u"kubbealti"_s, u"694355"_s), 1);
        QCOMPARE(o.acilis(u"tdv"_s, u"yok"_s), 0);
        QCOMPARE(o.acilis(u"yok"_s, u"ihlas"_s), 0);
        // Yalnız bu cihazın payı yazılır; son = açılış anı.
        const auto k = depo->kayit(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, KURULUM));
        QVERIFY(k);
        const Acilis a = Acilis::belgeden(*k->doc, 0);
        QCOMPARE(a.sayi, 3);
        QCOMPARE(a.son, sonAcilis);
        QCOMPARE(gidenler(), (QStringList{u"madde_acilis/kubbealti:694355:"_s + KURULUM,
                                          u"madde_acilis/tdv:ihlas:"_s + KURULUM}));
    }

    void acilis_sayisi_cihazlarin_toplami()
    {
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        uzakPay(u"tdv"_s, u"ihlas"_s, u"cihazb"_s, 3);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        SozlukOzeti o = ozet();
        QCOMPARE(o.acilis(u"tdv"_s, u"ihlas"_s), 5);
        QCOMPARE(o.tdvListesi().value(0).acilis, 5);
        // Kendi payı 2 kalır; öbür cihazınkine dokunulmaz.
        QCOMPARE(Acilis::belgeden(*depo->kayit(sozluk_ns::ACILIS, u"tdv:ihlas:"_s + KURULUM)->doc, 0).sayi, 2);
        QCOMPARE(Acilis::belgeden(*depo->kayit(sozluk_ns::ACILIS, u"tdv:ihlas:cihazb"_s)->doc, 0).sayi, 3);

        QVERIFY(!o.tdvAcildi(u"kitap"_s));
        uzakPay(u"tdv"_s, u"kitap"_s, u"cihazb"_s, 3);
        o = ozet();
        QVERIFY(o.tdvAcildi(u"kitap"_s));
        QCOMPARE(o.acilis(u"tdv"_s, u"kitap"_s), 3);
        QVERIFY(!depo->kayit(sozluk_ns::ACILIS, u"tdv:kitap:"_s + KURULUM));
    }

    // --- TDV listesi ---

    void tdv_listesi_kurali()
    {
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);    // dogrudan
        bak(fikstur(u"bak-ilgili"_s), u"zaman"_s);   // ilgili
        BakSonucu kesim;                             // yalnız Kubbealtı
        kesim.kelime = u"kesim"_s;
        kesim.kubbealti = KubbealtiOzet{u"42"_s, u"KESİM"_s, {}, {}, {}, {}, true};
        bak(kesim, u"kesim"_s);
        QCOMPARE(basliklar(tdvSuz(ozet().tdvListesi(), QString(), Siralama::Alfabe)), QStringList{u"İHLÂS"_s});

        yazici->maddeAcildi(u"tdv"_s, u"zaman"_s);
        const QList<TdvSatiri> l = tdvSuz(ozet().tdvListesi(), QString(), Siralama::Alfabe);
        QCOMPARE(basliklar(l), (QStringList{u"İHLÂS"_s, u"ZAMAN"_s}));
        QCOMPARE(l.at(0).acilis, 0);
        QCOMPARE(l.at(1).acilis, 1);
        QCOMPARE(l.at(0).tdvId, u"ihlas"_s);
        QCOMPARE(l.at(0).kubbealtiId, u"694355"_s);
        QCOMPARE(l.at(0).sozcuk, u"ihlas|694355"_s);
        QCOMPARE(l.at(1).tanim, QString());   // bak-ilgili tanım null

        // Kubbealtı açılışı TDV listesine sokmaz.
        yazici->maddeAcildi(u"kubbealti"_s, u"42"_s);
        QCOMPARE(ozet().tdvListesi().size(), 2);
    }

    void tdv_listesi_ayni_madde_tek_satir()
    {
        const QString a = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        const QString b = bak(bakJson(u"ihlâsı"_s, u"ihlas"_s, u"İHLÂS"_s), u"ihlâsı"_s);
        QVERIFY(a != b);
        QVERIFY(yazici->notKaydet(u"n1"_s, a, u"n1"_s));
        QVERIFY(yazici->notKaydet(u"n2"_s, b, u"n2"_s));
        QVERIFY(yazici->notKaydet(u"n3"_s, b, u"n3"_s));
        const SozlukOzeti o = ozet();
        const QList<TdvSatiri> l = o.tdvListesi();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.at(0).sozcuk, b);   // temsilci: son bakılan
        QCOMPARE(l.at(0).eklenme, o.sozcukler.value(a).ilkBakis);
        QCOMPARE(l.at(0).notSayisi, 3);
        // Büyük pencere çevrimdışı yedeği de son bakılanı verir.
        QCOMPARE(o.tdvSozcugu(u"ihlas"_s)->anahtar(), b);
        QVERIFY(!o.tdvSozcugu(u"yok"_s));

        // a'ya yeniden bakılınca temsilci a olur; eklenme yine en eski ilk bakış.
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        const SozlukOzeti o2 = ozet();
        QCOMPARE(o2.tdvListesi().value(0).sozcuk, a);
        QCOMPARE(o2.tdvListesi().value(0).eklenme, o2.sozcukler.value(a).ilkBakis);
        QCOMPARE(o2.tdvSozcugu(u"ihlas"_s)->anahtar(), a);
    }

    void tdv_listesi_siralama_ve_arama()
    {
        for (const QString& slug : {u"ihtisab"_s, u"ihlas"_s, u"kitap"_s})
            bak(bakJson(slug.toUpper(), slug, QLocale(QLocale::Turkish).toUpper(slug)), slug);
        const QList<TdvSatiri> l = ozet().tdvListesi();
        QCOMPARE(basliklar(tdvSuz(l, QString(), Siralama::Alfabe)), (QStringList{u"İHLAS"_s, u"İHTİSAB"_s, u"KİTAP"_s}));
        QCOMPARE(basliklar(tdvSuz(l, QString(), Siralama::Eklenme)), (QStringList{u"KİTAP"_s, u"İHLAS"_s, u"İHTİSAB"_s}));
        QCOMPARE(basliklar(tdvSuz(l, u"ihl"_s, Siralama::Eklenme)), QStringList{u"İHLAS"_s});
        QCOMPARE(basliklar(tdvSuz(l, u"İHL"_s, Siralama::Alfabe)), QStringList{u"İHLAS"_s});
        QCOMPARE(basliklar(tdvSuz(l, u"zzz"_s, Siralama::Alfabe)), QStringList());
    }

    void en_cok_bakilan_siralama()
    {
        for (const QString& slug : {u"ihtisab"_s, u"ihlas"_s, u"kitap"_s})
            bak(bakJson(slug, slug, QLocale(QLocale::Turkish).toUpper(slug)), slug);
        yazici->maddeAcildi(u"tdv"_s, u"ihtisab"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihtisab"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        // TDV: açılış azalan, eşitte eklenme azalan.
        QCOMPARE(basliklar(tdvSuz(ozet().tdvListesi(), QString(), Siralama::EnCok)),
                 (QStringList{u"İHTİSAB"_s, u"İHLAS"_s, u"KİTAP"_s}));
        bak(bakJson(u"elif"_s, u"elif"_s, u"ELİF"_s), u"elif"_s);
        QCOMPARE(basliklar(tdvSuz(ozet().tdvListesi(), QString(), Siralama::EnCok)),
                 (QStringList{u"İHTİSAB"_s, u"İHLAS"_s, u"ELİF"_s, u"KİTAP"_s}));

        // Kelimelerim: bakış sayısı azalan, eşitte son bakış azalan.
        bak(bakJson(u"kitap"_s, u"kitap"_s, u"KİTAP"_s), u"kitabı"_s);
        bak(bakJson(u"kitap"_s, u"kitap"_s, u"KİTAP"_s), u"kitaba"_s);
        bak(bakJson(u"ihlas"_s, u"ihlas"_s, u"İHLAS"_s), u"ihlası"_s);
        QCOMPARE(anahtarlar(kelimeSuz(ozet().kelimelerim(), QString(), Siralama::EnCok)),
                 (QStringList{u"kitap|"_s, u"ihlas|"_s, u"elif|"_s, u"ihtisab|"_s}));
    }

    void tdv_listesi_basligi_yoksa_gorunen()
    {
        bak(bakJson(u"İHLAS"_s, u"ihlas"_s, QString(), u"null"_s, u""_s), u"İHLAS"_s);
        const QList<TdvSatiri> l = ozet().tdvListesi();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.at(0).baslik, u"İHLAS"_s);
        QCOMPARE(l.at(0).tanim, QString());
    }

    void eski_dogrudan_satir_listede()
    {
        // Eski sürümden kalan/eksik alanlı sözcük belgesi: varsayılanlarla okunur ve listeye girer.
        QVERIFY(depo->islem([&] {
            depo->birlesikYaz(sozluk_ns::SOZCUK, u"ihlas|"_s,
                              QJsonObject{{u"gorunen"_s, u"İHLAS"_s}, {u"tdvBaslik"_s, u"İHLAS"_s},
                                          {u"tdvTanim"_s, u"t"_s}, {u"tdvTur"_s, TUR_DOGRUDAN}},
                              Hlc::bicim(5, 0, u"telefon"_s), 1);
        }));
        const QList<TdvSatiri> l = ozet().tdvListesi();
        QCOMPARE(basliklar(l), QStringList{u"İHLAS"_s});
        QCOMPARE(l.at(0).eklenme, 5);
    }

    void listeden_cikar_ve_yeniden_acinca_doner()
    {
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QVERIFY(ozet().tdvAcildi(u"ihlas"_s));
        depo->gidenTemizle();

        yazici->listedenCikar(u"ihlas"_s);
        QVERIFY(ozet().tdvListesi().isEmpty());
        QVERIFY(ozet().gizliler.contains(u"ihlas"_s));
        QVERIFY(!ozet().tdvAcildi(u"ihlas"_s));
        QCOMPARE(ozet().acilis(u"tdv"_s, u"ihlas"_s), 1);
        QCOMPARE(gidenler(), QStringList{u"tdv_gizli/ihlas"_s});
        QCOMPARE(depo->kayit(sozluk_ns::GIZLI, u"ihlas"_s)->doc->value(u"tarih"_s).toInteger(), zaman);

        // Yeniden bakmak getirmez.
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        QVERIFY(ozet().tdvListesi().isEmpty());

        // Büyük pencerede açmak getirir: gizlilik mezar taşıyla kalkar ve gönderilir.
        depo->gidenTemizle();
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(ozet().tdvListesi().size(), 1);
        QVERIFY(ozet().gizliler.isEmpty());
        QVERIFY(ozet().tdvAcildi(u"ihlas"_s));
        QCOMPARE(gidenler(), (QStringList{u"madde_acilis/tdv:ihlas:"_s + KURULUM, u"tdv_gizli/ihlas silindi"_s}));

        // Kubbealtı açılışı TDV gizliliğine dokunmaz.
        yazici->listedenCikar(u"ihlas"_s);
        yazici->maddeAcildi(u"kubbealti"_s, u"ihlas"_s);
        QVERIFY(ozet().gizliler.contains(u"ihlas"_s));
    }

    // --- iyimser yazım (Task 5) ---

    // SozlukOzeti::iyimserUygula, aynı yazımı SozlukYazici'yla yazıp özeti yeniden kurmakla aynı sonucu verir. Her
    // adımda yazıcı saati bir kez ilerletir; iyimser yazım o zamanla uygulanır.
    void iyimser_yazim_yaziciyla_ayni()
    {
        SozlukOzeti o = ozet();
        const auto ayni = [&](const char* adim) {
            const SozlukOzeti g = ozet();
            QVERIFY2(o.sozcukler == g.sozcukler, adim);
            QVERIFY2(o.bakislar == g.bakislar, adim);
            QVERIFY2(o.notlar == g.notlar, adim);
            QVERIFY2(o.acilislar == g.acilislar, adim);
            QVERIFY2(o.gizliler == g.gizliler, adim);
            QVERIFY2(o.renkler == g.renkler, adim);
            QVERIFY2(o.tekrarlar == g.tekrarlar, adim);
            QVERIFY2(o.solmalar == g.solmalar, adim);
            QVERIFY2(o.solmaAdimlari(o.boyamaKumesi()) == g.solmaAdimlari(g.boyamaKumesi()), adim);
            QVERIFY2(o.boyamaKumesi() == g.boyamaKumesi(), adim);
            QCOMPARE(o.tdvListesi().size(), g.tdvListesi().size());
            QCOMPARE(o.kelimelerim().size(), g.kelimelerim().size());
        };
        const auto bakis = [&](const BakSonucu& sonuc, const QString& basilan, bool yerli, const QString& anahtar) {
            const std::optional<BakisYeri> y = yerli ? std::optional<BakisYeri>(yer) : std::nullopt;
            (void)yazici->bakisKaydet(sonuc, basilan, y, anahtar);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::Bakis;
            i.sonuc = sonuc;
            i.basilan = basilan;
            i.yer = y;
            i.anahtar = anahtar;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };
        const auto acilis = [&](const QString& site, const QString& madde) {
            yazici->maddeAcildi(site, madde);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::Acilis;
            i.site = site;
            i.maddeId = madde;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };
        const auto notYaz = [&](const QString& anahtar, const QString& sozcuk, const QString& metin) {
            (void)yazici->notKaydet(anahtar, sozcuk, metin);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::NotKaydet;
            i.anahtar = anahtar;
            i.sozcuk = sozcuk;
            i.metin = metin;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };
        const auto notSil = [&](const QString& anahtar) {
            yazici->notSil(anahtar);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::NotSil;
            i.anahtar = anahtar;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };
        const auto gizle = [&](const QString& tdvId) {
            yazici->listedenCikar(tdvId);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::Gizle;
            i.anahtar = tdvId;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };

        bakis(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, true, u"b1"_s);
        ayni("yeni sözcük ve bakış");
        bakis(fikstur(u"bak-ihlas"_s), u"ihlâsı"_s, true, u"b2"_s);
        ayni("var olan sözcüğe ikinci bakış");
        bakis(fikstur(u"bak-ilgili"_s), u"zamânı"_s, false, QString());
        ayni("yersiz bakış (yalnız sözcük)");
        bakis(bakJson(u"ihlâs"_s, u"ihlas"_s, QString(), u"null"_s, u""_s), u"ihlâs"_s, true, u"b3"_s);
        ayni("boş başlık/tanım doldurulmuş alanı ezmez");
        bakis(fikstur(u"bak-bos"_s), u"yok"_s, true, u"b4"_s);
        ayni("iki sözlük de boş: hiçbir şey");
        bakis(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, true, QString());
        ayni("anahtarsız bakış: hiçbir şey");
        acilis(u"tdv"_s, u"ihlas"_s);
        acilis(u"kubbealti"_s, u"694355"_s);
        acilis(u"tdv"_s, u"ihlas"_s);
        ayni("açılışlar");
        gizle(u"ihlas"_s);
        ayni("listeden çıkar");
        acilis(u"tdv"_s, u"ihlas"_s);
        ayni("TDV açılışı gizliliği kaldırır");
        const QString s = u"ihlas|694355"_s;
        notYaz(u"n1"_s, s, u"  ilk  "_s);
        ayni("yeni not");
        notYaz(u"n1"_s, s, u"değişti"_s);
        notYaz(u"n2"_s, s, u"ikinci"_s);
        ayni("not güncelle ve ikinci not");
        notYaz(u"n1"_s, s, u"değişti "_s);
        notYaz(u"n3"_s, s, u"   "_s);
        notYaz(u"n4"_s, u"gecersiz"_s, u"metin"_s);
        notYaz(u"n5"_s, u"yok|yok"_s, u"ebeveynsiz"_s);
        ayni("aynı metin, boş metin, geçersiz ve ebeveynsiz not");
        notSil(u"n1"_s);
        notSil(u"olmayan"_s);
        ayni("not sil");
        const auto renk = [&](IyimserYazim::Tur tur, const QString& kelime) {
            if (tur == IyimserYazim::Tur::RenkKaldir)
                yazici->rengiKaldir(kelime);
            else
                yazici->rengiGeriGetir(kelime);
            IyimserYazim i;
            i.tur = tur;
            i.basilan = kelime;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };
        QVERIFY(!o.boyamaKumesi().isEmpty());
        renk(IyimserYazim::Tur::RenkKaldir, u"ihlâs"_s);
        ayni("rengi kaldır");
        QVERIFY(o.boyamaKumesi().isEmpty());
        acilis(u"tdv"_s, u"ihlas"_s);
        bakis(cift(u"ihlâs"_s, u"İHLÂS"_s, u"ihlas"_s, u"k-baska"_s), u"ihlâsın"_s, true, u"b9"_s);
        ayni("rengi kaldırılmış kelimenin yeni çekimi ve yeni çifti");
        QVERIFY(!o.renkler.contains(u"ihlasın"_s));   // kapalı başlar, kaydı yazılmaz
        QVERIFY(o.boyamaKumesi().isEmpty());
        renk(IyimserYazim::Tur::RenkGeriGetir, u"ihlâsın"_s);
        ayni("renklendir");
        QVERIFY(o.boyamaKumesi().contains(u"ihlas"_s));
        const auto okundu = [&](const QStringList& yazilislar, qint64 gun) {
            yazici->sayfaOkundu(yazilislar, gun);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::SolmaGunu;
            i.yazilislar = yazilislar;
            i.gun = gun;
            i.zaman = ++zaman;
            o.iyimserUygula(i);
        };
        for (qint64 g : {3, 1, 2, 2, 4})
            okundu({u"ihlas"_s, u"ihlasın"_s, u"boyasiz"_s}, g);
        ayni("okunan günler");
        QCOMPARE(o.solmalar.value(u"ihlas"_s), (QList<qint64>{1, 2, 3, 4}));
        QCOMPARE(o.solmaAdimlari(o.boyamaKumesi()).value(u"ihlas"_s), 2);
        QVERIFY(!o.solmalar.contains(u"boyasiz"_s));
        const auto tekrar = [&](const QString& sozcuk, kelime_tekrar::Dugme d) {
            ++zaman;
            yazici->tekrarBas(sozcuk, d, zaman);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::TekrarBas;
            i.sozcuk = sozcuk;
            i.dugme = d;
            i.zaman = zaman;
            o.iyimserUygula(i);
        };
        const auto tekrarGeri = [&](const TekrarKaydi& beklenen, const TekrarKaydi& onceki) {
            yazici->tekrarGeriAl(s, beklenen, onceki);
            IyimserYazim i;
            i.tur = IyimserYazim::Tur::TekrarGeriAl;
            i.sozcuk = s;
            i.beklenen = beklenen;
            i.onceki = onceki;
            o.iyimserUygula(i);
        };
        tekrar(s, kelime_tekrar::Dugme::Biliyorum);
        ayni("ilk Biliyorum");
        QCOMPARE(o.tekrarlar.value(s).basamak, 1);
        const TekrarKaydi bir = o.tekrarlar.value(s);
        tekrar(s, kelime_tekrar::Dugme::Biliyorum);
        tekrar(u"yok|yok"_s, kelime_tekrar::Dugme::Biliyorum);
        ayni("ikinci Biliyorum; olmayan sözcük");
        QCOMPARE(o.tekrarlar.size(), 1);
        const TekrarKaydi iki = o.tekrarlar.value(s);
        QCOMPARE(iki.basamak, 2);
        tekrarGeri(bir, {});
        ayni("beklenmeyen kayıt geri alınmaz");
        QCOMPARE(o.tekrarlar.value(s), iki);
        tekrarGeri(iki, bir);
        ayni("geri al");
        QCOMPARE(o.tekrarlar.value(s), bir);
        tekrar(s, kelime_tekrar::Dugme::TekrarSor);
        tekrar(s, kelime_tekrar::Dugme::Sorma);
        ayni("tekrar sor, sorma");
        QVERIFY(o.tekrarlar.value(s).kapali);
        QCOMPARE(o.sozcukler.value(s).sonBakis, ozet().sozcukler.value(s).sonBakis);
    }

    // --- okudukça solan renk (tasarım 2026-12-26 Okur Sunum §5) ---

    // Gün yalnız boyalı, puanı 8'den küçük ve o gün yazılmamış yazılışa yazılır; başka hiçbir kayda dokunmaz.
    void sayfa_okundu_gun_yazar()
    {
        zaman = 100 * GUN + 5;
        bak(fikstur(u"bak-ihlas"_s), u"ihlâsı"_s);
        yazici->sayfaOkundu({u"ihlası"_s}, 101);   // maddesi açılmamış: boyalı değil
        QVERIFY(depo->kayitlar(sozluk_ns::SOLMA).isEmpty());
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        const SozlukOzeti once = ozet();
        depo->gidenTemizle();
        yazici->sayfaOkundu({u"ihlası"_s, u"ihlası"_s, u"baska"_s}, 101);
        QCOMPARE(gidenler(), QStringList{u"kelime_solma/ihlası"_s});
        QCOMPARE(*depo->kayit(sozluk_ns::SOLMA, u"ihlası"_s)->doc, (QJsonObject{{u"gunler"_s, QJsonArray{101}}}));
        const SozlukOzeti o = ozet();
        QVERIFY(o.sozcukler == once.sozcukler && o.bakislar == once.bakislar && o.renkler == once.renkler);
        QVERIFY(o.boyamaKumesi() == once.boyamaKumesi());
        const QString damga = depo->kayit(sozluk_ns::SOLMA, u"ihlası"_s)->hlc;
        yazici->sayfaOkundu({u"ihlası"_s}, 101);   // o gün yazılmış
        QCOMPARE(depo->kayit(sozluk_ns::SOLMA, u"ihlası"_s)->hlc, damga);
        for (qint64 g = 102; g < 115; ++g)
            yazici->sayfaOkundu({u"ihlası"_s}, g);
        QCOMPARE(ozet().solmalar.value(u"ihlası"_s), (QList<qint64>{101, 102, 103, 104, 105, 106, 107, 108}));   // puan 8: durur
        QCOMPARE(ozet().solmaAdimlari({u"ihlası"_s}), (QHash<QString, int>{{u"ihlası"_s, 4}}));
    }

    void bilinmeyen_alan_kalir_ve_silinen_kayit_yeniden_dogar()
    {
        zaman = 100 * GUN;
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QVERIFY(depo->islem([&] {
            depo->birlesikYaz(sozluk_ns::SOLMA, u"ihlas"_s, QJsonObject{{u"gunler"_s, QJsonArray{105, 103}}, {u"gelecek"_s, 1}},
                              Hlc::bicim(5, 0, u"telefon"_s), 1);
        }));
        yazici->sayfaOkundu({u"ihlas"_s}, 104);
        QCOMPARE(*depo->kayit(sozluk_ns::SOLMA, u"ihlas"_s)->doc,
                 (QJsonObject{{u"gunler"_s, QJsonArray{103, 104, 105}}, {u"gelecek"_s, 1}}));
        depo->yerelSil(sozluk_ns::SOLMA, u"ihlas"_s, hlc->damga());
        QVERIFY(ozet().solmalar.isEmpty());
        yazici->sayfaOkundu({u"ihlas"_s}, 106);
        QCOMPARE(ozet().solmalar.value(u"ihlas"_s), QList<qint64>{106});
    }

    // Yeniden bakmak koyulaştırır; "Rengi kaldır" ne renk ne işaret bırakır ve gün yazdırmaz; "Renklendir" tam renkten başlatır.
    void bakis_ve_renk_dugmeleri_solmayi_degistirir()
    {
        zaman = 100 * GUN;
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        const auto adim = [&] { return ozet().solmaAdimlari(ozet().boyamaKumesi()).value(u"ihlas"_s, 0); };
        for (qint64 g = 101; g <= 104; ++g)
            yazici->sayfaOkundu({u"ihlas"_s}, g);
        QCOMPARE(adim(), 2);
        zaman = 105 * GUN;
        bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        QCOMPARE(adim(), 1);
        zaman = 106 * GUN;
        yazici->rengiKaldir(u"ihlâs"_s);
        QVERIFY(ozet().solmaAdimlari(ozet().boyamaKumesi()).isEmpty());
        yazici->sayfaOkundu({u"ihlas"_s}, 107);
        QCOMPARE(ozet().solmalar.value(u"ihlas"_s).size(), 4);
        zaman = 108 * GUN;
        yazici->rengiGeriGetir(u"ihlâs"_s);
        QVERIFY(ozet().boyamaKumesi().contains(u"ihlas"_s));
        QCOMPARE(adim(), 0);
        yazici->sayfaOkundu({u"ihlas"_s}, 109);
        yazici->sayfaOkundu({u"ihlas"_s}, 110);
        QCOMPARE(adim(), 1);
    }

    // Bakılmamış başlık (yalnız sözcüğün başlığı olarak boyalı): başlangıç o sözcüğe ilk bakıştır.
    void yalniz_baslik_olan_yazilis_ilk_bakistan_baslar()
    {
        zaman = 100 * GUN;
        bak(fikstur(u"bak-ihlas"_s), u"ihlâsı"_s);
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QVERIFY(ozet().boyamaKumesi().contains(u"ihlas"_s));
        for (qint64 g = 99; g <= 102; ++g)
            yazici->sayfaOkundu({u"ihlas"_s}, g);
        QCOMPARE(ozet().solmaAdimlari({u"ihlas"_s}), (QHash<QString, int>{{u"ihlas"_s, 1}}));   // yalnız 101 ve 102 sayılır
    }

    // --- kelime kartları ---

    void tekrar_yalniz_kendi_kaydini_yazar()
    {
        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        const SozlukOzeti once = ozet();
        QCOMPARE(once.tekrarAdaylari(),
                 (QList<kelime_tekrar::Aday>{{s, once.sozcukler.value(s).sonBakis, true, u"dogrudan"_s, false, std::nullopt}}));
        yazici->tekrarBas(s, kelime_tekrar::Dugme::Biliyorum, 5000);
        const SozlukOzeti o = ozet();
        QVERIFY(o.sozcukler == once.sozcukler && o.bakislar == once.bakislar && o.acilislar == once.acilislar);
        QCOMPARE(o.tekrarAdayi(s)->kayit->ilk, 5000);
        QVERIFY(gidenler().contains(u"kelime_tekrar/"_s + s));
        yazici->tekrarBas(u"yok|"_s, kelime_tekrar::Dugme::Biliyorum, 5000);
        QCOMPARE(depo->kayitlar(sozluk_ns::TEKRAR).size(), 1);
        // Listeden çıkarılan madde adaya işlenir.
        yazici->listedenCikar(u"ihlas"_s);
        QVERIFY(ozet().tekrarAdayi(s)->tdvGizli);
        QVERIFY(!ozet().tekrarAdayi(u"yok|"_s));
    }

    // Hiç sorulmamış kartın basışı geri alınınca kart yine yenidir (ilk 0); kayıt silinmez, bilinmeyen alan kalır.
    void tekrar_geri_alinca_yeni_kart_olur()
    {
        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        QCOMPARE(depo->uzaktanUygula({sozluk_ns::TEKRAR, s, QJsonObject{{u"gelecek"_s, 1}}, Hlc::bicim(5, 0, u"telefon"_s), false, 3}),
                 Depo::Uygulama::Uygulandi);
        yazici->tekrarBas(s, kelime_tekrar::Dugme::Sorma, 5000);
        QVERIFY(!kelime_tekrar::kartOlur(*ozet().tekrarAdayi(s)));
        yazici->tekrarGeriAl(s, ozet().tekrarlar.value(s), {});
        QCOMPARE(*depo->kayit(sozluk_ns::TEKRAR, s)->doc, TekrarKaydi{}.belge({{u"gelecek"_s, 1}}));
        QCOMPARE(kelime_tekrar::sira(ozet().tekrarAdaylari(), 5000, QTimeZone::systemTimeZone()), QStringList{s});
    }

    // Sözcük silinince kart görünmez, kayıt durur; sözcük dönünce kart kaldığı yerden.
    void sozcuk_silinince_kart_gorunmez()
    {
        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s);
        yazici->tekrarBas(s, kelime_tekrar::Dugme::Biliyorum, 5000);
        const Kayit eski = *depo->kayit(sozluk_ns::SOZCUK, s);
        QVERIFY(depo->islem([&] { depo->yerelSil(sozluk_ns::SOZCUK, s, hlc->damga()); }));
        QVERIFY(ozet().tekrarAdaylari().isEmpty());
        QCOMPARE(ozet().tekrarlar.value(s).basamak, 1);
        QVERIFY(depo->islem([&] { depo->yerelYaz(sozluk_ns::SOZCUK, s, *eski.doc, hlc->damga()); }));
        QCOMPARE(ozet().tekrarAdayi(s)->kayit->basamak, 1);
    }

    // --- boyama ---

    void boyama_kumesi_acilmis_maddelerden()
    {
        bak(bakJson(u"kesimi"_s, u"kesim"_s, u"KESİM"_s, kubbealtiJson(u"k-kesim"_s, u"KESİM"_s)), u"kesimi"_s);
        QCOMPARE(ozet().boyamaKumesi(), QSet<QString>());
        yazici->maddeAcildi(u"kubbealti"_s, u"k-kesim"_s);
        const QSet<QString> k = ozet().boyamaKumesi();
        QCOMPARE(k, (QSet<QString>{u"kesim"_s, u"kesimi"_s}));
        QVERIFY(!k.contains(u"kesimden"_s));
    }

    void boyama_tdv_tarafi()
    {
        bak(bakJson(u"İhlâsı"_s, u"ihlas"_s, u"İHLÂS"_s), u"İhlâsı"_s);
        QCOMPARE(ozet().boyamaKumesi(), QSet<QString>());
        yazici->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        const QSet<QString> k = ozet().boyamaKumesi();
        QVERIFY(k.contains(u"ihlas"_s));
        QVERIFY(k.contains(katliAnahtar(u"İhlâsı"_s)));
        // Listeden çıkarmak boyamayı kaldırmaz (Android: boyama gizliliğe bakmaz).
        yazici->listedenCikar(u"ihlas"_s);
        QCOMPARE(ozet().boyamaKumesi(), k);
    }

    void boyama_cok_kelimeli_haric()
    {
        BakSonucu r;
        r.kelime = u"lisan-ı hâl"_s;
        r.kubbealti = KubbealtiOzet{u"k9"_s, u"lisan-ı hâl"_s, {}, {}, {}, {}, true};
        bak(r, u"lisan-ı hâl"_s, false);   // bakışsız: yalnız sözcük
        QCOMPARE(ozet().sozcukler.value(u"|k9"_s).katliAnahtar, u"lisan ı hal"_s);
        yazici->maddeAcildi(u"kubbealti"_s, u"k9"_s);
        QVERIFY(ozet().boyamaKumesi().isEmpty());
    }

    void boyama_basilan_tireli_yazilis()
    {
        bak(bakJson(u"efkâr-ı"_s, u"efkar"_s, u"EFKÂR"_s, kubbealtiJson(u"k-efkar"_s, u"EFKÂR"_s)), u"efkâr-ı"_s);
        yazici->maddeAcildi(u"kubbealti"_s, u"k-efkar"_s);
        const QString katli = katliAnahtar(u"efkâr-ı"_s);
        QVERIFY(katli.contains(u' '));
        QVERIFY(ozet().boyamaKumesi().contains(katli));
        QVERIFY(ozet().boyamaKumesi().contains(u"efkar"_s));
    }

    // --- kelimenin rengi (tasarım 2026-12-24 R1–R6, R10) ---

    // Telefonla ortak örnekler, gerçek yazıcı ve özetle; GUI'nin iyimser özeti her adımda aynı.
    void ortak_renk_ornekleri_data()
    {
        QTest::addColumn<QJsonObject>("ornek");
        for (const QJsonValue& o : renkOrnekleri())
            QTest::newRow(o[u"ad"].toString().toUtf8().constData()) << o.toObject();
        QCOMPARE(renkOrnekleri().size(), 20);
    }
    void ortak_renk_ornekleri()
    {
        QFETCH(QJsonObject, ornek);
        const QJsonObject sozcukler = ornek.value(u"sozcukler"_s).toObject();
        qint64 saat = 0;
        RenkCihazi a{u"A"_s, saat}, b{u"B"_s, saat};
        const QJsonArray adimlar = ornek.value(u"adimlar"_s).toArray();
        for (qsizetype i = 0; i < adimlar.size(); ++i) {
            const QJsonObject adim = adimlar.at(i).toObject();
            const QByteArray yer = QByteArray::number(i + 1) + ". adım " + QJsonDocument(adim).toJson(QJsonDocument::Compact);
            saat = 1000 * (i + 1);
            QList<RenkCihazi*> bakilan;
            const auto metin = [&](const char* ad) { return adim.value(QLatin1String(ad)).toString(); };
            if (adim.contains(u"esitle"_s)) {
                const QList<Kayit> ka = a.hepsi(), kb = b.hepsi();
                b.al(ka);
                a.al(kb);
                bakilan = {&a, &b};
                for (RenkCihazi* c : bakilan)
                    c->iyimser = SozlukOzeti::kur(c->depo);
            } else {
                RenkCihazi& c = metin("cihaz") == u"B"_s ? b : a;
                bakilan = {&c};
                IyimserYazim y;
                if (const QString kelime = metin("bak"); !kelime.isEmpty()) {
                    y.basilan = kelime;
                    y.yer = this->yer;
                    y.anahtar = c.ad + QString::number(++c.bakis);
                    y.sonuc = cift(kelime, sozcukler.value(metin("sozcuk")).toString(), QString(), metin("sozcuk"));
                    QVERIFY(c.yazici.bakisKaydet(y.sonuc, kelime, y.yer, y.anahtar));
                } else if (const QString s = metin("ac"); !s.isEmpty()) {
                    y.tur = IyimserYazim::Tur::Acilis;
                    y.site = u"kubbealti"_s;
                    y.maddeId = s;
                    c.yazici.maddeAcildi(y.site, s);
                } else {
                    const bool kaldir = adim.contains(u"kaldir"_s);
                    y.tur = kaldir ? IyimserYazim::Tur::RenkKaldir : IyimserYazim::Tur::RenkGeriGetir;
                    y.basilan = metin(kaldir ? "kaldir" : "renklendir");
                    QVERIFY2(!y.basilan.isEmpty(), yer);
                    kaldir ? c.yazici.rengiKaldir(y.basilan) : c.yazici.rengiGeriGetir(y.basilan);
                }
                c.uygula(y);
            }
            for (const RenkCihazi* c : std::as_const(bakilan)) {
                const SozlukOzeti o = SozlukOzeti::kur(c->depo);
                QVERIFY2(o.renkler == c->iyimser.renkler && o.boyamaKumesi() == c->iyimser.boyamaKumesi(), yer);
                if (adim.contains(u"boyali"_s))
                    QVERIFY2(o.boyamaKumesi() == kume(adim.value(u"boyali"_s)), yer + " -> " + QStringList(o.boyamaKumesi().values()).join(u", ").toUtf8());
                const QJsonObject renk = adim.value(u"renk"_s).toObject();
                for (auto r = renk.begin(); r != renk.end(); ++r) {
                    const KelimeRengi olan = o.yazilisRengi(r.key());
                    const QString ad = olan == KelimeRengi::Yok ? u"YOK"_s : olan == KelimeRengi::Boyali ? u"BOYALI"_s : u"KALDIRILMIS"_s;
                    QVERIFY2(ad == r.value().toString(), yer + ' ' + r.key().toUtf8() + " -> " + ad.toUtf8());
                }
                if (adim.contains(u"kayitlar"_s)) {
                    QJsonObject kayitlar;
                    for (const Kayit& k : c->depo.kayitlar(sozluk_ns::RENK))
                        if (!k.silindi)
                            kayitlar.insert(k.key, *k.doc);
                    QVERIFY2(kayitlar == adim.value(u"kayitlar"_s).toObject(), yer + " -> " + QJsonDocument(kayitlar).toJson(QJsonDocument::Compact));
                }
            }
        }
    }

    void rengi_kaldirinca_hicbir_sey_silinmez()
    {
        const QString s = kesimAc();
        QVERIFY(yazici->notKaydet(u"n1"_s, s, u"notum"_s));
        const SozlukOzeti once = ozet();
        QCOMPARE(once.renkDurumu(u"Kesimi"_s), KelimeRengi::Boyali);
        depo->gidenTemizle();
        yazici->rengiKaldir(u"Kesimi"_s);
        const SozlukOzeti sonra = ozet();
        QCOMPARE(sonra.boyamaKumesi(), QSet<QString>());
        QCOMPARE(sonra.renkDurumu(u"kesimi"_s), KelimeRengi::Kaldirilmis);
        QCOMPARE(gidenler(), (QStringList{u"kelime_rengi/kesim"_s, u"kelime_rengi/kesimi"_s}));
        QCOMPARE(*depo->kayit(sozluk_ns::RENK, u"kesim"_s)->doc,
                 (QJsonObject{{u"kapali"_s, true}, {u"tarih"_s, zaman}, {u"kok"_s, u"kesimi"_s}}));
        QVERIFY(sonra.sozcukler == once.sozcukler);
        QVERIFY(sonra.bakislar == once.bakislar);
        QVERIFY(sonra.notlar == once.notlar);
        QCOMPARE(sonra.acilis(u"kubbealti"_s, u"k-kesim"_s), 1);
        QCOMPARE(anahtarlar(sonra.kelimelerim()), QStringList{s});
        QCOMPARE(sonra.tdvListesi().size(), once.tdvListesi().size());
        // TDV maddesinin açılışı yalnız tdv_gizli'yi kaldırır.
        yazici->maddeAcildi(u"tdv"_s, u"kesim"_s);
        QCOMPARE(ozet().boyamaKumesi(), QSet<QString>());
    }

    void hic_acilmamis_kelimenin_rengi_yok()
    {
        bak(bakJson(u"kesimi"_s, u"kesim"_s, u"KESİM"_s), u"kesimi"_s);
        QCOMPARE(ozet().renkDurumu(u"kesimi"_s), KelimeRengi::Yok);
        QCOMPARE(ozet().renkDurumu(QString()), KelimeRengi::Yok);
        QCOMPARE(ozet().renkDurumu(u"başka"_s), KelimeRengi::Yok);
        // Birden çok kelimelik seçim sayfada boyanmaz: penceresinde satır da yoktur. Tireli tek yazılışın vardır.
        BakSonucu r;
        r.kelime = u"lisan-ı hâl"_s;
        r.kubbealti = KubbealtiOzet{u"k9"_s, u"lisan-ı hâl"_s, {}, {}, {}, {}, true};
        bak(r, u"lisan-ı hâl"_s);
        yazici->maddeAcildi(u"kubbealti"_s, u"k9"_s);
        QCOMPARE(ozet().renkDurumu(u"lisan-ı hâl"_s), KelimeRengi::Yok);
        bak(bakJson(u"efkâr-ı"_s, u"efkar"_s, u"EFKÂR"_s), u"efkâr-ı"_s);
        yazici->maddeAcildi(u"tdv"_s, u"efkar"_s);
        QCOMPARE(ozet().renkDurumu(u"efkâr-ı"_s), KelimeRengi::Boyali);
    }

    // Kapalı başlamanın kenarları: kaldırmadan önce bakılmış yazılış, yersiz bakış (yazılışı bilinmez) ve kapalı olmayan bir ilk
    // taşıyan kapalı başlatmaz; aynı kayıtlar başka sırada gelse de sonuç aynıdır.
    void kapali_baslama_kenarlari()
    {
        const auto bakis = [&](const QString& sozcuk, const QString& baslik, const QString& yazilis, bool yerli = true) {
            const QString a = yerli ? u"k%1"_s.arg(++bakisSayaci) : QString();
            QVERIFY(yazici->bakisKaydet(cift(yazilis, baslik, QString(), sozcuk), yazilis, yerli ? std::optional(yer) : std::nullopt, a));
            yazici->maddeAcildi(u"kubbealti"_s, sozcuk);
        };
        bakis(u"A"_s, u"KESİM"_s, u"kesim"_s);
        bakis(u"L"_s, u"LİSÂN-I HÂL"_s, u"lisan-ı"_s);
        bakis(u"L"_s, u"LİSÂN-I HÂL"_s, u"lisanı"_s);
        yazici->rengiKaldir(u"kesim"_s);
        yazici->rengiKaldir(u"lisan-ı"_s);
        QCOMPARE(ozet().boyamaKumesi(), QSet<QString>());
        // İki ilk taşıyan aynı anda gelmiş gibi: biri kapalı değil.
        zaman += 10;
        const auto kayit = [&](const QString& sozcuk, const QString& anahtar) {
            Bakis b;
            b.anahtar = anahtar;
            b.sozcuk = sozcuk;
            b.kitapId = u"k"_s;
            b.tarih = zaman;
            b.katliYazilis = u"kesimce"_s;
            depo->yerelYaz(sozluk_ns::BAKIS, anahtar, b.belge(), hlc->damga());
        };
        kayit(sozcukAnahtari({}, u"A"_s), u"z1"_s);
        QCOMPARE(ozet().yazilisRengi(u"kesimce"_s), KelimeRengi::Kaldirilmis);
        bakis(u"B"_s, u"KALEM"_s, u"kalem"_s);
        zaman = Bakis::belgeden(u"z1"_s, *depo->kayit(sozluk_ns::BAKIS, u"z1"_s)->doc, 0)->tarih;
        kayit(sozcukAnahtari({}, u"B"_s), u"z2"_s);
        QCOMPARE(ozet().yazilisRengi(u"kesimce"_s), KelimeRengi::Boyali);
        zaman += 1000;
        // Yersiz bakış: sözcük başlığıyla boyanır, yazılışı kapalı başlamaz.
        bakis(u"C"_s, u"KESİM"_s, u"kesimlik"_s, false);
        QCOMPARE(ozet().yazilisRengi(u"kesim"_s), KelimeRengi::Kaldirilmis);
        QCOMPARE(ozet().yazilisRengi(u"kesimlik"_s), KelimeRengi::Yok);
        // Boşluklu başlığın yeni yazılışı kapalı başlar; dayanağıyla birlikte döner.
        bakis(u"L"_s, u"LİSÂN-I HÂL"_s, u"lisanla"_s);
        QCOMPARE(ozet().yazilisRengi(u"lisanla"_s), KelimeRengi::Kaldirilmis);
        yazici->rengiGeriGetir(u"lisanla"_s);
        QVERIFY(ozet().boyamaKumesi().contains(QSet<QString>{u"lisan ı"_s, u"lisanı"_s, u"lisanla"_s}));
        QVERIFY(!ozet().boyamaKumesi().contains(u"kesim"_s));
    }

    // Eski masaüstü sürümü ad alanını tanımaz, kaydı genel depoda olduğu gibi saklar (R6): yeni sürüm açılınca işe yarar.
    // kapali'sı true/false olmayan kayıt yok sayılır, kok yoksa anahtarın kendisidir; bilinmeyen alan yeniden yazılınca da korunur.
    void eski_surumun_sakladigi_kayit_ise_yarar()
    {
        kesimAc();
        const auto uzak = [&](const QString& yazilis, const QJsonObject& belge, qint64 ms) {
            return depo->uzaktanUygula({u"kelime_rengi"_s, yazilis, belge, Hlc::bicim(ms, 0, u"telefon"_s), false, 3});
        };
        QCOMPARE(uzak(u"kesim"_s, {{u"tarih"_s, 7}}, 5), Depo::Uygulama::Uygulandi);
        QVERIFY(ozet().renkler.isEmpty());
        QCOMPARE(uzak(u"kesim"_s, {{u"kapali"_s, u"true"_s}}, 5), Depo::Uygulama::Uygulandi);
        QVERIFY(ozet().renkler.isEmpty());
        QCOMPARE(uzak(u"kesim"_s, {{u"kapali"_s, true}, {u"gelecek"_s, 1}}, 6), Depo::Uygulama::Uygulandi);
        QCOMPARE(ozet().renkler.value(u"kesim"_s), (RenkKaydi{true, 6, u"kesim"_s}));
        QCOMPARE(ozet().boyamaKumesi(), QSet<QString>());   // sözcük kapalı: kaydı olmayan "kesimi" de boyanmaz
        QCOMPARE(ozet().renkDurumu(u"kesimi"_s), KelimeRengi::Kaldirilmis);
        yazici->rengiGeriGetir(u"kesim"_s);
        QCOMPARE(*depo->kayit(sozluk_ns::RENK, u"kesim"_s)->doc,
                 (QJsonObject{{u"kapali"_s, false}, {u"tarih"_s, zaman}, {u"kok"_s, u"kesim"_s}, {u"gelecek"_s, 1}}));
        QCOMPARE(ozet().boyamaKumesi(), (QSet<QString>{u"kesim"_s, u"kesimi"_s}));
    }

    // --- BEKLET karşılığı ---

    void yetim_bakis_gorunmez()
    {
        // Ebeveyni gelmemiş bakış ve not (eşitlemede ham yazılmış) okuma modelinde görünmez.
        Bakis b;
        b.anahtar = u"b1"_s;
        b.sozcuk = u"ihlas|694355"_s;
        b.tarih = 50;
        b.katliYazilis = u"ihlas"_s;
        const SozcukNotu n{u"n1"_s, u"ihlas|694355"_s, u"not"_s, 60, 60};
        QVERIFY(depo->islem([&] {
            depo->birlesikYaz(sozluk_ns::BAKIS, u"b1"_s, b.belge(), Hlc::bicim(50, 0, u"telefon"_s), 1);
            depo->birlesikYaz(sozluk_ns::NOT, u"n1"_s, n.belge(), Hlc::bicim(60, 0, u"telefon"_s), 2);
        }));
        SozlukOzeti o = ozet();
        QVERIFY(!o.bakislar.contains(u"ihlas|694355"_s));
        QVERIFY(!o.notlar.contains(u"ihlas|694355"_s));
        QVERIFY(o.kelimelerim().isEmpty());

        // Ebeveyn gelince kendiliğinden görünür.
        const QString s = bak(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, false);
        o = ozet();
        QCOMPARE(o.bakislar.value(s).size(), 1);
        QCOMPARE(o.bakislar.value(s).first(), b);
        QCOMPARE(o.notlar.value(s).size(), 1);
        QCOMPARE(o.kelimelerim().value(0).bakisSayisi, 1);
        QCOMPARE(o.kelimelerim().value(0).notSayisi, 1);

        // Silinmiş bakış görünmez.
        QVERIFY(depo->islem([&] { depo->kademeliSil(sozluk_ns::BAKIS, u"b1"_s); }));
        QVERIFY(ozet().bakislar.value(s).isEmpty());
    }

    void ozet_kurulumu_hizli()
    {
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        constexpr int SOZCUK = 5000, BAKIS = 20000;
        QVERIFY(depo->islem([&] {
            for (int i = 0; i < SOZCUK; ++i) {
                Sozcuk s;
                s.tdvId = u"madde-%1"_s.arg(i / 2);
                s.kubbealtiId = QString::number(i);
                s.gorunen = u"Kelime %1"_s.arg(i);
                s.katliAnahtar = u"kelime%1"_s.arg(i);
                s.tdvBaslik = u"MADDE %1"_s.arg(i / 2);
                s.tdvTanim = u"Uzunca bir tanım metni, gerçek maddelerdeki gibi bir iki cümle."_s;
                s.tdvTur = i % 3 == 0 ? TUR_DOGRUDAN : TUR_ILGILI;
                s.ilkBakis = 1000 + i;
                s.sonBakis = 2000 + i;
                depo->yerelYaz(sozluk_ns::SOZCUK, s.anahtar(), s.belge(), hlc->damga());
            }
            for (int i = 0; i < BAKIS; ++i) {
                Bakis b;
                b.anahtar = u"00000000-0000-4000-8000-%1"_s.arg(i, 12, 10, QChar(u'0'));
                b.sozcuk = sozcukAnahtari(u"madde-%1"_s.arg((i % SOZCUK) / 2), QString::number(i % SOZCUK));
                b.kitapId = u"herkul:risale:sozler"_s;
                b.bolum = i % 33;
                b.konum = i;
                b.locatorJson = u"{\"bolum\":3,\"ofset\":1234}"_s;
                b.cevreMetin = u"kelimenin geçtiği cümlenin iki yanındaki altmışar karakterlik bağlam metni"_s;
                b.tarih = 3000 + i;
                b.katliYazilis = u"kelime%1"_s.arg(i % SOZCUK);
                depo->yerelYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), hlc->damga());
            }
            for (int i = 0; i < 500; ++i)
                depo->yerelYaz(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"madde-%1"_s.arg(i), KURULUM),
                               Acilis{1, 5}.belge(), hlc->damga());
        }));
        const qint64 sinir = qEnvironmentVariableIsSet("KELAM_ACILIS_SINIRI_MS")
                                 ? qEnvironmentVariableIntValue("KELAM_ACILIS_SINIRI_MS")
                                 : 200;
        QElapsedTimer sure;
        sure.start();
        const SozlukOzeti o = SozlukOzeti::kur(*depo);
        const qint64 ms = sure.elapsed();
        qInfo("SozlukOzeti::kur: %d sözcük, %d bakış: %lld ms (sınır %lld)", SOZCUK, BAKIS, ms, sinir);
        QCOMPARE(o.sozcukler.size(), SOZCUK);
        qsizetype bakisToplami = 0;
        for (const QList<Bakis>& l : o.bakislar)
            bakisToplami += l.size();
        QCOMPARE(bakisToplami, BAKIS);
        QVERIFY2(ms < sinir, qPrintable(u"%1 ms (sınır %2)"_s.arg(ms).arg(sinir)));
        // Türetilmiş görünümler de makul sürede (bilgi için).
        sure.restart();
        const int tdv = int(o.tdvListesi().size());
        const int kelime = int(o.kelimelerim().size());
        const int boya = int(o.boyamaKumesi().size());
        qInfo("tdvListesi %d, kelimelerim %d, boyamaKumesi %d: %lld ms", tdv, kelime, boya, sure.elapsed());
    }
};

QTEST_GUILESS_MAIN(SozlukDeposuSinamasi)
#include "tst_sozluk_deposu.moc"
