// İşaretlerin eşitlenmesi (okuma araçları Task 3): gerçek Depo (geçici SQLite) + EsitlemeMotoru +
// SahteEsitlemeSunucusu + IsaretYazici, elle saat. "Telefon" sunucuya doğrudan yazan öbür cihazdır (kendi 32 haneli
// kurulum kimliğiyle). `not` ve `yer_imi` genel LWW yolundan geçer (Depo::uzaktanUygula). Spec Kabul 2 (not ve yer
// imi iki yönde), Review Focus "üst üste vurgu iki cihazda aynı" ve "silme ile düzenleme, son yazan kazanır",
// iyimser uygulamanın yazıcıyla aynılığı ve okuma modelinin kurulum süresi.

#include <QtTest>

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretOzeti.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/isaret/IsaretYazici.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "yardimci/Yavas.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace D = kelam::esitleme_durum;

namespace {

const QString KURULUM = u"0123456789abcdef0123456789abcdef"_s;   // masaüstü kurulum kimliği
const QString TELEFON = u"7e1e5c0ffee00000000000000000000a"_s;   // telefonun kurulum kimliği (32 hane)
const QString MASAUSTU_TOKEN = u"masaustu"_s;
const qint64 BASLANGIC = 1'764'600'000'000;

const QString KITAP = u"herkul:risale:sozler"_s;
const int BOLUM = 2;
// Bölüm metni (≥ 40 birim; ofsetler UTF-16).
const QString METIN = u"Bismillah her hayrın başıdır. Biz dahi başta ona başlarız. Bil ey nefsim, şu mübarek kelime."_s;

QString telefonHlc(qint64 ms) { return Hlc::bicim(ms, 0, TELEFON); }

QJsonObject sozlesme()
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/isaret-sozlesme.json"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object();
}

QSet<QString> anahtarlar(const QJsonObject& o)
{
    const QStringList l = o.keys();
    return {l.begin(), l.end()};
}

QJsonObject nesne(const QString& json)
{
    const QJsonDocument d = QJsonDocument::fromJson(json.toUtf8());
    if (!d.isObject())
        qFatal("JSON nesnesi değil: %s", qPrintable(json));
    return d.object();
}

bool uuidMi(const QString& s)
{
    static const QRegularExpression desen(
        u"^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$"_s);
    return desen.match(s).hasMatch();
}

// Telefonun yazdığı gibi tam bir not belgesi (vurgu aralığı METIN üstünde).
// renk: varsayılan NOT_RENGI ("Not al" kaydı). P44'ten beri "Not al" kaydı ve notlu vurgu planlayıcının dışında: kırpma
// sınamaları notsuz renkli vurguyla kurulur (VURGU).
const QString VURGU = renkBasvurusu(3, TUR_VURGU);
QJsonObject telefonNotu(int bas, int son, const QString& notMetni, qint64 olusturma, const QString& renk = NOT_RENGI)
{
    const auto [basKonum, sonKonum] = vurguKonumlari(METIN, bas, son, METIN.mid(bas, son - bas), QString());
    return QJsonObject{{u"bookId"_s, KITAP},
                       {u"chapterIndex"_s, BOLUM},
                       {u"startPosition"_s, bas},
                       {u"endPosition"_s, son},
                       {u"startLocatorJson"_s, basKonum},
                       {u"endLocatorJson"_s, sonKonum},
                       {u"selectedText"_s, METIN.mid(bas, son - bas)},
                       {u"note"_s, notMetni},
                       {u"color"_s, renk},
                       {u"type"_s, TUR_VURGU},
                       {u"createdAt"_s, olusturma}};
}

struct Ortam {
    QTemporaryDir dizin;
    qint64 saat = BASLANGIC;
    Depo depo{dizin.filePath(u"kelam.sqlite"_s)};
    Hlc hlc{KURULUM, [this] { return saat; }};
    BlobDeposu blob{dizin.filePath(u"blob"_s)};
    SahteEsitlemeSunucusu sunucu{[this] { return saat; }};
    std::unique_ptr<EsitlemeSunucusu> istemci = sunucu.istemci(MASAUSTU_TOKEN);
    EsitlemeMotoru motor{depo, hlc, blob, [this] { return saat; }};
    IsaretYazici yazici{depo, hlc};

    Ortam()
    {
        if (!depo.ac())
            qFatal("depo açılamadı");
    }
    bool onayla() { return motor.onayVer(*istemci) == DonguSonucu::Tamam; }
    DonguSonucu dongu() { return motor.dongu(*istemci); }
    IsaretOzeti ozet() const { return IsaretOzeti::kur(depo); }
    QString durum(const QString& a) const { return depo.durum(a).value_or(QString()); }
    int gonderSayisi() const { return int(sunucu.gonderilenler().size()); }
    QJsonObject sunucuBelgesi(const QString& ns, const QString& key) const
    {
        const auto k = sunucu.kayit(ns, key);
        return k && k->doc ? *k->doc : QJsonObject{};
    }
    // Yoksa boş değer (sınama düşer ama çökmez).
    Isaret isaretAl(const QString& key) const { return ozet().isaret(key).value_or(Isaret{}); }
    QString gidenHlc(const QString& ns, const QString& key) const { return depo.gidenHlc(ns, key).value_or(QString()); }
    SahteEsitlemeSunucusu::Kayit sunucuKaydi(const QString& ns, const QString& key) const
    {
        return sunucu.kayit(ns, key).value_or(SahteEsitlemeSunucusu::Kayit{});
    }
    // Sunucudaki canlı not kayıtları: anahtar → belge.
    QHash<QString, QJsonObject> sunucuNotlari() const
    {
        QHash<QString, QJsonObject> h;
        const auto kayitlar = sunucu.kayitlar();
        for (auto it = kayitlar.cbegin(); it != kayitlar.cend(); ++it)
            if (it.key().first == isaret_ns::NOT && !it->silindi && it->doc)
                h.insert(it.key().second, *it->doc);
        return h;
    }
    // Ek döngülerde hiçbir şey gönderilmez.
    void sakin(int kez = 2)
    {
        const int gonderim = gonderSayisi();
        for (int i = 0; i < kez; ++i) {
            saat += 30000;
            QCOMPARE(dongu(), DonguSonucu::Tamam);
        }
        QCOMPARE(gonderSayisi(), gonderim);
        QCOMPARE(depo.gidenSayisi(), 0);
    }
};

} // namespace

class TstIsaretEsitleme : public QObject {
    Q_OBJECT

private slots:
    // Spec Kabul 2: telefonda yazılmış not (Android sözleşme belgesi) masaüstü okuma modelinde alanlarıyla görünür.
    void telefon_notu_masaustunde_gorunur()
    {
        Ortam o;
        const QJsonObject belge = sozlesme().value(u"not"_s).toObject().value(u"belge"_s).toObject();
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, belge, telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const IsaretOzeti oz = o.ozet();
        QCOMPARE(oz.isaretler.size(), 1);
        const QList<Isaret> l = oz.isaretler.value(u"herkul:x"_s);
        QCOMPARE(l.size(), 1);
        const Isaret& i = l.first();
        QCOMPARE(i.anahtar, u"n1"_s);
        QCOMPARE(i.kitap, u"herkul:x"_s);
        QCOMPARE(i.bolum, 1);
        QCOMPARE(i.bas, 0);
        QCOMPARE(i.son, 5);
        QCOMPARE(i.basKonum, std::optional<QString>(u"{\"a\":1}"_s));
        QCOMPARE(i.sonKonum, std::nullopt);
        QCOMPARE(i.secili, u"seçim"_s);
        QCOMPARE(i.notMetni, u"not"_s);
        QCOMPARE(i.renk, u"sari"_s);
        QCOMPARE(i.tur, TUR_VURGU);
        QCOMPARE(i.olusturma, 100);
        QCOMPARE(i.guncelleme, BASLANGIC - 5000);
        QVERIFY(i.notlu());
        QCOMPARE(oz.isaret(u"n1"_s), std::optional<Isaret>(i));
        QCOMPARE(oz.isaret(u"yok"_s), std::nullopt);
        QCOMPARE(oz.isaretliKitaplar(), QStringList{u"herkul:x"_s});
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.gonderSayisi(), 0);
    }

    // Spec Kabul 2: telefonda silinen not masaüstünden düşer; geri gönderilmez.
    void telefon_silmesi_masaustunden_duser()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"not"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.ozet().isaretler.value(KITAP).size(), 1);
        o.saat += 5000;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, std::nullopt, telefonHlc(o.saat));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const IsaretOzeti oz = o.ozet();
        QVERIFY(oz.isaretler.isEmpty());
        QVERIFY(oz.isaretliKitaplar().isEmpty());
        QCOMPARE(oz.isaret(u"n1"_s), std::nullopt);
        QVERIFY(o.depo.kayit(isaret_ns::NOT, u"n1"_s).value_or(Kayit{}).silindi);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.gonderSayisi(), 0);
    }

    // Spec Kabul 2: masaüstünde yapılan vurgu sunucuya telefonun okuduğu 11 alanlı belgeyle gider.
    void masaustu_vurgusu_telefona_gider()
    {
        Ortam o;
        QVERIFY(o.onayla());
        IsaretPlani plan = araligiDegistir({}, METIN, KITAP, BOLUM, 5, 15, TUR_VURGU, renkBasvurusu(0, TUR_VURGU), o.saat);
        planiHazirla(plan, METIN, BOLUM, o.saat);
        QCOMPARE(plan.eklenen.size(), 1);
        o.yazici.planYaz(plan);
        const QString anahtar = plan.eklenen.first().anahtar;
        QVERIFY2(uuidMi(anahtar), qPrintable(anahtar));
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);

        const QJsonObject d = o.sunucuBelgesi(isaret_ns::NOT, anahtar);
        QCOMPARE(anahtarlar(d), anahtarlar(QJsonObject(Isaret().belge())));
        QCOMPARE(anahtarlar(d).size(), 11);
        QCOMPARE(d.value(u"bookId"_s).toString(), KITAP);
        QCOMPARE(d.value(u"chapterIndex"_s).toInt(), BOLUM);
        QCOMPARE(d.value(u"startPosition"_s).toInt(), 5);
        QCOMPARE(d.value(u"endPosition"_s).toInt(), 15);
        QCOMPARE(d.value(u"selectedText"_s).toString(), METIN.mid(5, 10));
        QCOMPARE(d.value(u"note"_s).toString(), QString());
        QCOMPARE(d.value(u"type"_s).toString(), u"highlight"_s);
        QCOMPARE(d.value(u"color"_s).toString(), u"@highlight-slot:0:40"_s);
        QCOMPARE(d.value(u"createdAt"_s).toInteger(), o.saat);
        QVERIFY(d.value(u"startLocatorJson"_s).isString());
        QVERIFY(d.value(u"endLocatorJson"_s).isString());
        const QJsonObject bas = nesne(d.value(u"startLocatorJson"_s).toString());
        const QJsonObject son = nesne(d.value(u"endLocatorJson"_s).toString());
        QCOMPARE(bas.value(u"textPosition"_s).toInt(), 5);
        QCOMPARE(son.value(u"textPosition"_s).toInt(), 15);
        QCOMPARE(bas.value(u"exact"_s).toString(), METIN.mid(5, 10));
        QCOMPARE(o.sunucuKaydi(isaret_ns::NOT, anahtar).hlc.section(u'-', 2), KURULUM);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.isaretAl(anahtar).renk, u"@highlight-slot:0:40"_s);
        o.sakin();
    }

    // Spec Kabul 2: masaüstünde silinen not telefona mezar taşı olarak gider.
    void masaustu_silmesi_telefona_gider()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"not"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        IsaretPlani plan;
        plan.silinen << o.isaretAl(u"n1"_s);
        o.yazici.planYaz(plan);
        QVERIFY(o.ozet().isaretler.isEmpty());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(isaret_ns::NOT, u"n1"_s));
        const SahteEsitlemeSunucusu::Kayit k = o.sunucuKaydi(isaret_ns::NOT, u"n1"_s);
        QVERIFY(k.silindi);
        QVERIFY(!k.doc);
        QCOMPARE(k.hlc.section(u'-', 2), KURULUM);
        QVERIFY(o.ozet().isaretler.isEmpty());
        o.sakin();
    }

    // Spec Kabul 2: yer imi iki yönde (masaüstü ekler → 6 alan; telefon başlığı değiştirir → masaüstünde yeni
    // başlık; masaüstü siler → sunucuda silindi).
    void yer_imi_iki_yonde()
    {
        Ortam o;
        QVERIFY(o.onayla());
        YerImi y;
        y.anahtar = yeniAnahtar();
        y.kitap = KITAP;
        y.bolum = 3;
        y.konum = YerImi::karakterKonumu(120);
        y.konumJson = u"{\"version\":2,\"textPosition\":120}"_s;
        y.baslik = u"s. 312"_s;
        y.olusturma = o.saat;
        y.guncelleme = o.saat;
        o.yazici.yerImiYaz(y);
        QCOMPARE(o.ozet().yerImleri.value(KITAP), QList<YerImi>{y});
        QCOMPARE(o.ozet().isaretliKitaplar(), QStringList{KITAP});   // yalnız yer imi olan kitap da işaretli
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);

        QJsonObject d = o.sunucuBelgesi(isaret_ns::YER_IMI, y.anahtar);
        QCOMPARE(anahtarlar(d), (QSet<QString>{u"bookId"_s, u"chapterIndex"_s, u"position"_s, u"locatorJson"_s,
                                               u"title"_s, u"createdAt"_s}));
        QCOMPARE(d.value(u"position"_s).toDouble(), -121.0);
        QCOMPARE(d.value(u"chapterIndex"_s).toInt(), 3);
        QCOMPARE(d.value(u"title"_s).toString(), u"s. 312"_s);
        QCOMPARE(d.value(u"locatorJson"_s).toString(), *y.konumJson);
        QCOMPARE(d.value(u"createdAt"_s).toInteger(), o.saat);

        o.saat += 5000;
        d.insert(u"title"_s, u"Telefondan başlık"_s);
        d.insert(u"gelecekAlan"_s, 7);   // telefonun yeni sürümünün alanı
        o.sunucu.telefonYazar(isaret_ns::YER_IMI, y.anahtar, d, telefonHlc(o.saat));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QList<YerImi> l = o.ozet().yerImleri.value(KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().baslik, u"Telefondan başlık"_s);
        QCOMPARE(l.first().karakter(), std::optional<int>(120));
        QCOMPARE(o.depo.gidenSayisi(), 0);

        o.saat += 1000;
        o.yazici.yerImiSil(y.anahtar);
        QVERIFY(o.ozet().yerImleri.isEmpty());
        QVERIFY(o.ozet().isaretliKitaplar().isEmpty());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucuKaydi(isaret_ns::YER_IMI, y.anahtar).silindi);
        QCOMPARE(o.sunucuKaydi(isaret_ns::YER_IMI, y.anahtar).hlc.section(u'-', 2), KURULUM);
        o.sakin();
    }

    // Masaüstünde yeniden yazılan yer imi telefonun bilinmeyen alanlarını korur.
    void yer_imi_bilinmeyen_alan_korunur()
    {
        Ortam o;
        QJsonObject d = sozlesme().value(u"yer_imi"_s).toObject().value(u"belge"_s).toObject();
        d.insert(u"gelecekAlan"_s, u"korunur"_s);
        o.sunucu.telefonYazar(isaret_ns::YER_IMI, u"y1"_s, d, telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        YerImi y = o.ozet().yerImleri.value(u"herkul:x"_s).value(0);
        QCOMPARE(y.anahtar, u"y1"_s);
        y.baslik = u"Yeni"_s;
        o.saat += 1000;
        o.yazici.yerImiYaz(y);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject s = o.sunucuBelgesi(isaret_ns::YER_IMI, u"y1"_s);
        QCOMPARE(s.value(u"title"_s).toString(), u"Yeni"_s);
        QCOMPARE(s.value(u"gelecekAlan"_s).toString(), u"korunur"_s);
    }

    // Review Focus: telefondaki notlu vurgunun [10,40) ortasına masaüstünde [20,30) yeni vurgu → sunucuda üç canlı
    // kayıt: telefonun anahtarı [10,20) notuyla, yeni [20,30), yeni [30,40) notsuz; telefon kaydının bölümü aynı.
    void ust_uste_vurgu_iki_cihazda_ayni()
    {
        Ortam o;
        QJsonObject telefon = telefonNotu(10, 40, QString(), 100, VURGU);
        telefon.insert(u"gelecekAlan"_s, true);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"t-vurgu"_s, telefon, telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        IsaretPlani plan = araligiDegistir(o.ozet().isaretler.value(KITAP), METIN, KITAP, BOLUM, 20, 30, TUR_VURGU,
                                           renkBasvurusu(1, TUR_VURGU), o.saat);
        planiHazirla(plan, METIN, BOLUM, o.saat);
        o.yazici.planYaz(plan);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);

        const QHash<QString, QJsonObject> notlar = o.sunucuNotlari();
        QCOMPARE(notlar.size(), 3);
        const QJsonObject sol = notlar.value(u"t-vurgu"_s);
        QCOMPARE(sol.value(u"startPosition"_s).toInt(), 10);
        QCOMPARE(sol.value(u"endPosition"_s).toInt(), 20);
        QCOMPARE(sol.value(u"note"_s).toString(), QString());
        QCOMPARE(sol.value(u"chapterIndex"_s).toInt(), BOLUM);
        QCOMPARE(sol.value(u"selectedText"_s).toString(), METIN.mid(10, 10));
        QCOMPARE(sol.value(u"color"_s).toString(), VURGU);
        QCOMPARE(sol.value(u"createdAt"_s).toInteger(), 100);
        QCOMPARE(sol.value(u"gelecekAlan"_s).toBool(), true);   // taban üstüne yazıldı
        QCOMPARE(nesne(sol.value(u"endLocatorJson"_s).toString()).value(u"textPosition"_s).toInt(), 20);
        bool orta = false, sag = false;
        for (auto it = notlar.cbegin(); it != notlar.cend(); ++it) {
            if (it.key() == u"t-vurgu"_s)
                continue;
            QVERIFY2(uuidMi(it.key()), qPrintable(it.key()));
            const int bas = it->value(u"startPosition"_s).toInt();
            const int son = it->value(u"endPosition"_s).toInt();
            QCOMPARE(it->value(u"note"_s).toString(), QString());
            QCOMPARE(it->value(u"chapterIndex"_s).toInt(), BOLUM);
            if (bas == 20 && son == 30) {
                orta = true;
                QCOMPARE(it->value(u"color"_s).toString(), u"@highlight-slot:1:40"_s);
            } else if (bas == 30 && son == 40) {
                sag = true;
                QCOMPARE(it->value(u"color"_s).toString(), VURGU);
            }
        }
        QVERIFY(orta);
        QVERIFY(sag);

        // Masaüstünün okuma modeli de aynı üç kayıt.
        QSet<QString> yerel;
        for (const Isaret& i : o.ozet().isaretler.value(KITAP))
            yerel.insert(i.anahtar);
        const QList<QString> sunucuAnahtarlari = notlar.keys();
        QCOMPARE(yerel, QSet<QString>(sunucuAnahtarlari.begin(), sunucuAnahtarlari.end()));
        o.sakin();
    }

    // E-I1. Notun gönderilmiş metni "son", burada sonra yalnız rengi değişti; sunucu geride kaldı ("eski" hâli döndü). Bizim
    // sunucuda bildiğimiz sürümden eski olan, metni öbür taraf değiştirmiş sayılmaz: "son" kalır, eskisi "Önceki sürüm" olur.
    // Sunucudaki sürüm bildiğimizle renk değişikliğinin arasındaysa metni gerçekten öbür taraf değiştirmiştir.
    void rengi_degisen_not_geride_kalan_sunucuya_donmez_data()
    {
        QTest::addColumn<QString>("yol");
        QTest::addColumn<bool>("geride");
        for (const char* y : {"yedek", "donuste", "degisimde", "kapatma"}) {
            QTest::addRow("%s-geride", y) << QString::fromLatin1(y) << true;
            QTest::addRow("%s-arada", y) << QString::fromLatin1(y) << false;
        }
    }
    void rengi_degisen_not_geride_kalan_sunucuya_donmez()
    {
        QFETCH(QString, yol);
        QFETCH(bool, geride);
        const QString RENK = u"#1e88e5"_s;
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        const auto degistir = [&o](const std::function<void(Isaret&)>& f) {
            o.saat += 1000;
            Isaret i = o.isaretAl(u"n1"_s);
            f(i);
            i.guncelleme = o.saat;
            IsaretPlani plan;
            plan.guncellenen << i;
            o.yazici.planYaz(plan);
        };
        const auto gitGel = [&o] { return o.motor.hesabaBaglanildi(u"u2"_s) && o.motor.hesabaBaglanildi(u"u1"_s); };
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"eski"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        degistir([](Isaret& i) { i.notMetni = u"son"_s; });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const qint64 arada = o.saat + 500;

        if (yol == u"donuste") QVERIFY(gitGel());
        degistir([&](Isaret& i) { i.renk = RENK; });
        if (yol == u"degisimde") QVERIFY(gitGel());
        if (yol == u"kapatma") QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        if (geride)
            o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"eski"_s, 100), telefonHlc(BASLANGIC - 5000));
        else
            o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"telefon"_s, 100), telefonHlc(arada));
        QVERIFY(o.onayla());
        for (int i = 0; i < 3; ++i) {
            o.saat += 1000;
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        }
        const QString metin = geride ? u"son"_s : u"telefon"_s;
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, metin);
        QCOMPARE(o.isaretAl(u"n1"_s).renk, RENK);
        QCOMPARE(o.sunucuBelgesi(isaret_ns::NOT, u"n1"_s).value(u"note"_s).toString(), metin);
        QCOMPARE(o.sunucuBelgesi(isaret_ns::NOT, u"n1"_s).value(u"color"_s).toString(), RENK);
        QStringList oncekiler;
        for (const anytype::OncekiNot& n : anytype::defter_kaydi::oncekiler(o.depo, u"n1"_s)) oncekiler << n.metin.trimmed();
        QCOMPARE(oncekiler, geride ? QStringList{u"eski"_s} : QStringList{});
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.depo.durumlar(u"esitleme.not_tabani"_s).isEmpty());   // gönderilince taban ve damgası kalkar
    }

    // Birleşme uzak kaydı yeni taban yapar; damgası da onunkidir. Birleşik not daha gönderilmeden sunucu geriye dönerse telefonun
    // alınmış metni geri gitmez.
    void birlesince_taban_damgasi_yenilenir()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"eski"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QString arada = telefonHlc(o.saat + 500);
        o.saat += 1000;
        Isaret i = o.isaretAl(u"n1"_s);
        i.renk = u"#1e88e5"_s;
        i.guncelleme = o.saat;
        IsaretPlani plan;
        plan.guncellenen << i;
        o.yazici.planYaz(plan);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"telefon"_s, 100), arada);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = true; });
        QCOMPARE(o.dongu(), DonguSonucu::AlanDoldu);
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, u"telefon"_s);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"eski"_s, 100), telefonHlc(BASLANGIC - 5000));
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = false; });
        o.saat += EsitlemeMotoru::GUN_MS;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, u"telefon"_s);
        QCOMPARE(o.sunucuBelgesi(isaret_ns::NOT, u"n1"_s).value(u"note"_s).toString(), u"telefon"_s);
    }

    // Review Focus: silme ile düzenleme yarışında son yazan kazanır, iki yönde.
    void silme_ve_duzenleme_son_yazan_kazanir_data()
    {
        QTest::addColumn<bool>("telefonSonra");
        QTest::newRow("telefon düzenler (t1), masaüstü sonra siler (t2)") << false;
        QTest::newRow("masaüstü siler (t1), telefon sonra düzenler (t2)") << true;
    }

    void silme_ve_duzenleme_son_yazan_kazanir()
    {
        QFETCH(bool, telefonSonra);
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"ilk"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().isaret(u"n1"_s));
        o.saat += 1000;
        IsaretPlani sil;
        sil.silinen << o.isaretAl(u"n1"_s);
        const auto telefonDuzenler = [&] {
            o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"düzenlendi"_s, 100), telefonHlc(o.saat));
        };
        if (!telefonSonra) {
            // (a) Telefon t1'de düzenler (çevrimdışı), masaüstü t2 > t1'de siler; sonra telefon gönderir.
            const QString t1 = telefonHlc(o.saat);
            o.saat += 1000;
            o.yazici.planYaz(sil);
            const QString t2 = o.gidenHlc(isaret_ns::NOT, u"n1"_s);
            QVERIFY(t2 > t1);
            o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"düzenlendi"_s, 100), t1);
            for (int i = 0; i < 2; ++i) {
                o.saat += 1000;
                QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            }
            const SahteEsitlemeSunucusu::Kayit k = o.sunucuKaydi(isaret_ns::NOT, u"n1"_s);
            QVERIFY(k.silindi);
            QCOMPARE(k.hlc, t2);
            QCOMPARE(o.ozet().isaret(u"n1"_s), std::nullopt);
            QVERIFY(o.ozet().isaretler.isEmpty());
        } else {
            // (b) Masaüstü t1'de siler (çevrimdışı), telefon t2 > t1'de düzenler.
            o.yazici.planYaz(sil);
            const QString t1 = o.gidenHlc(isaret_ns::NOT, u"n1"_s);
            QVERIFY(!o.ozet().isaret(u"n1"_s));
            o.saat += 1000;
            QVERIFY(telefonHlc(o.saat) > t1);
            telefonDuzenler();
            for (int i = 0; i < 2; ++i) {
                o.saat += 1000;
                QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            }
            QVERIFY(!o.sunucuKaydi(isaret_ns::NOT, u"n1"_s).silindi);
            QCOMPARE(o.sunucuBelgesi(isaret_ns::NOT, u"n1"_s).value(u"note"_s).toString(), u"düzenlendi"_s);
            const std::optional<Isaret> i = o.ozet().isaret(u"n1"_s);
            QVERIFY(i);
            QCOMPARE(i->notMetni, u"düzenlendi"_s);
        }
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
        o.sakin();
        QCOMPARE(o.ozet().isaret(u"n1"_s).has_value(), telefonSonra);
    }

    // Masaüstünde düzenlenmiş ama gönderilmemiş not, telefonun daha eski HLC'li belgesiyle ezilmez; yerel gider.
    void bekleyen_yerel_yazim_ezilmez()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"ilk"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        Isaret duzenli = o.isaretAl(u"n1"_s);
        duzenli.notMetni = u"masaüstü"_s;
        duzenli.guncelleme = o.saat;
        IsaretPlani plan;
        plan.guncellenen << duzenli;
        o.yazici.planYaz(plan);
        const QString yerelHlc = o.gidenHlc(isaret_ns::NOT, u"n1"_s);
        // Telefonun daha eski (ama sunucudakinden yeni) belgesi gelir.
        const QString eski = telefonHlc(o.saat - 500);
        QVERIFY(eski < yerelHlc);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"telefon"_s, 100), eski);
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, u"masaüstü"_s);
        QCOMPARE(o.sunucuBelgesi(isaret_ns::NOT, u"n1"_s).value(u"note"_s).toString(), u"masaüstü"_s);
        QCOMPARE(o.sunucuKaydi(isaret_ns::NOT, u"n1"_s).hlc, yerelHlc);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        o.sakin();
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, u"masaüstü"_s);
    }

    // 8c düzeltme turu 1 (I1, tasarım §7.9): gönderilmeyi bekleyen yerel not düzeltmesi, sonra yazılmış (HLC'si büyük) uzak
    // kayıtla sessizce ezilmez. Uzak, yazımın tabanına yalnız satır eklemişse ikisi birleşir (yerelin metni + uzağın eki);
    // uzak hâl yereli zaten taşıyorsa ya da yerel yalnız rengi değiştirmişse bir şey saklanmaz; değilse uzak geçer, yerelin
    // metni "Önceki sürüm" olarak saklanır. Çekmede de, push reddinde de (kazananiUygula → kayitUygula) aynı.
    // Örnekler iki istemcinin ortak fikstüründe (Android planı Task 11 aynı dosyayı koşar):
    // app/src/test/resources/anytype/bekleyen_not.json. Örneğin "taban"ı Ortam'ın ilk notudur.
    static QJsonObject bekleyenNotFiksturu()
    {
        QFile f(qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/anytype/bekleyen_not.json"_s);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return QJsonDocument::fromJson(f.readAll()).object();
    }

    void bekleyen_not_fiksturu_okunur()
    {
        const QJsonObject b = bekleyenNotFiksturu();
        QCOMPARE(b.value(u"bicim"_s).toInt(), 1);
        const QJsonArray l = b.value(u"ornekler"_s).toArray();
        QVERIFY(l.size() >= 10);
        QSet<QString> adlar;
        bool onceCekilir = false;
        for (const QJsonValue& v : l) {
            const QString ad = v.toObject().value(u"ad"_s).toString();
            QVERIFY2(!adlar.contains(ad), qPrintable(ad));
            adlar.insert(ad);
            onceCekilir = onceCekilir || ad.contains(u"önce çekilir"_s);
            QVERIFY2(!v.toObject().value(u"girdi"_s).toObject().value(u"taban"_s).toString().isEmpty(), qPrintable(ad));
        }
        QVERIFY(onceCekilir);
    }

    void bekleyen_not_duzenlemesi_ezilince_saklanir_data()
    {
        QTest::addColumn<QString>("taban");        // iki cihazın da çektiği metin
        QTest::addColumn<bool>("pushta");          // uzak yazım push sırasında gelir (ret)
        QTest::addColumn<bool>("telefonOnce");     // uzak, yerel yazımdan önce yazmış (HLC'si küçük), sonra gelir
        QTest::addColumn<QString>("yerel");        // masaüstünün beklettiği metin (boş: yalnız renk değişti)
        QTest::addColumn<QString>("uzak");         // telefonun yazdığı metin
        QTest::addColumn<bool>("tabanYok");        // yazım bu düzeltmeden önceki sürümle beklemeye girmiş
        QTest::addColumn<QString>("sonuc");        // iki tarafta da notun son hâli
        QTest::addColumn<QString>("saklanan");     // "Önceki sürüm" (boş: yok)
        QTest::addColumn<bool>("oncekiUzaginki");  // saklananın zamanı uzak kaydın HLC'si
        QTest::addColumn<bool>("uzakSildi");       // uzak kayıt notu (işaretiyle) siler
        QTest::addColumn<bool>("silinir");         // sonunda kayıt silinmiş
        for (const QJsonValue& v : bekleyenNotFiksturu().value(u"ornekler"_s).toArray()) {
            const QJsonObject g = v.toObject().value(u"girdi"_s).toObject();
            const QJsonObject c = v.toObject().value(u"cikti"_s).toObject();
            QTest::newRow(qPrintable(v.toObject().value(u"ad"_s).toString()))
                << g.value(u"taban"_s).toString() << g.value(u"retteGelir"_s).toBool() << g.value(u"uzakOnce"_s).toBool()
                << g.value(u"bekleyen"_s).toString() << g.value(u"uzak"_s).toString() << g.value(u"tabanYok"_s).toBool()
                << c.value(u"not"_s).toString() << c.value(u"onceki"_s).toString()
                << (c.value(u"oncekiZamani"_s).toString() == u"uzak"_s) << g.value(u"uzakSildi"_s).toBool()
                << c.value(u"not"_s).isNull();
        }
    }

    void bekleyen_not_duzenlemesi_ezilince_saklanir()
    {
        QFETCH(QString, taban);
        QFETCH(bool, pushta);
        QFETCH(bool, telefonOnce);
        QFETCH(QString, yerel);
        QFETCH(QString, uzak);
        QFETCH(bool, tabanYok);
        QFETCH(QString, sonuc);
        QFETCH(QString, saklanan);
        QFETCH(bool, oncekiUzaginki);
        QFETCH(bool, uzakSildi);
        QFETCH(bool, silinir);
        namespace dk = anytype::defter_kaydi;
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, taban, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, taban);
        // Masaüstü çevrimdışıyken düzeltir (ya da yalnız rengini değiştirir).
        o.saat += 1000;
        Isaret duzenli = o.isaretAl(u"n1"_s);
        if (yerel.isEmpty())
            duzenli.renk = u"#1e88e5"_s;
        else
            duzenli.notMetni = yerel;
        duzenli.guncelleme = o.saat;
        IsaretPlani plan;
        plan.guncellenen << duzenli;
        o.yazici.planYaz(plan);
        const QString yerelHlc = o.gidenHlc(isaret_ns::NOT, u"n1"_s);
        QVERIFY(!yerelHlc.isEmpty());
        if (tabanYok)
            o.depo.durumSil(IsaretYazici::NOT_TABANI + u"n1"_s);
        // Telefon aynı notu yazar (çoğunda HLC'si yerelinkinden büyük).
        const QString telefon = telefonHlc(o.saat + (telefonOnce ? -500 : 500));
        QVERIFY((telefon > yerelHlc) != telefonOnce);
        const std::optional<QJsonObject> telefonBelgesi =
            uzakSildi ? std::nullopt : std::optional(telefonNotu(10, 20, uzak, 100));
        if (pushta) {
            o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
                a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                    if (o.sunucuKaydi(isaret_ns::NOT, u"n1"_s).hlc < telefon)
                        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonBelgesi, telefon);
                };
            });
        } else {
            o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonBelgesi, telefon);
        }
        for (int i = 0; i < 3; ++i) {
            o.saat += 1000;
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        }
        if (silinir) {
            QVERIFY(!o.ozet().isaret(u"n1"_s));
            QVERIFY(o.sunucuKaydi(isaret_ns::NOT, u"n1"_s).silindi);
        } else {
            QCOMPARE(o.isaretAl(u"n1"_s).notMetni, sonuc);
            QCOMPARE(o.sunucuBelgesi(isaret_ns::NOT, u"n1"_s).value(u"note"_s).toString(), sonuc);
        }
        const QList<anytype::OncekiNot> oncekiler = dk::oncekiler(o.depo, u"n1"_s);
        if (saklanan.isEmpty()) {
            QVERIFY2(oncekiler.isEmpty(), qPrintable(oncekiler.value(0).metin));
        } else {
            QCOMPARE(oncekiler.size(), 1);
            QCOMPARE(oncekiler.first().metin, saklanan);
            QCOMPARE(oncekiler.first().zaman, Hlc::ms(oncekiUzaginki ? telefon : yerelHlc));
            QVERIFY(!oncekiler.first().ad.isEmpty());
        }
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
        o.sakin();
        QVERIFY(!o.depo.durum(IsaretYazici::NOT_TABANI + u"n1"_s));   // gönderilince taban da gider
        QCOMPARE(dk::oncekiler(o.depo, u"n1"_s).size(), saklanan.isEmpty() ? 0 : 1);
    }

    // Bayat görünümden yapılan düzenleme uzaktan silinmiş işareti diriltmez (Android Room @Update satır yoksa bir şey
    // yapmaz): güncellenen atlanır, eklenen yazılır; iyimser uygulama da aynı sonucu verir.
    void bayat_duzenleme_silineni_diriltmez()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 40, QString(), 100, VURGU), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const Isaret bayat = o.isaretAl(u"n1"_s);   // GUI'nin eski görünümü
        QCOMPARE(bayat.anahtar, u"n1"_s);
        o.saat += 1000;
        const QString silme = telefonHlc(o.saat);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, std::nullopt, silme);
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.ozet().isaret(u"n1"_s));

        // Eski görünümden araligiDegistir: n1 kırpılır (güncellenen) + yeni vurgu ve kalıntı (eklenen).
        o.saat += 1000;
        IsaretPlani plan = araligiDegistir({bayat}, METIN, KITAP, BOLUM, 20, 30, TUR_VURGU, renkBasvurusu(0, TUR_VURGU),
                                           o.saat);
        planiHazirla(plan, METIN, BOLUM, o.saat);
        QCOMPARE(plan.guncellenen.size(), 1);
        QCOMPARE(plan.eklenen.size(), 2);
        IsaretOzeti iyimser = o.ozet();
        iyimser.iyimserUygula(IsaretYazimi{1, plan, std::nullopt, {}});
        o.yazici.planYaz(plan);
        QCOMPARE(o.depo.gidenHlc(isaret_ns::NOT, u"n1"_s), std::nullopt);
        QCOMPARE(o.depo.gidenSayisi(), 2);
        QVERIFY(o.depo.kayit(isaret_ns::NOT, u"n1"_s).value_or(Kayit{}).silindi);
        const IsaretOzeti kurulan = o.ozet();
        QCOMPARE(iyimser.isaretler, kurulan.isaretler);
        QVERIFY(!kurulan.isaret(u"n1"_s));
        QCOMPARE(kurulan.isaretler.value(KITAP).size(), 2);

        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const SahteEsitlemeSunucusu::Kayit k = o.sunucuKaydi(isaret_ns::NOT, u"n1"_s);
        QVERIFY(k.silindi);
        QCOMPARE(k.hlc, silme);
        for (const Isaret& e : plan.eklenen)
            QVERIFY2(o.sunucu.kayit(isaret_ns::NOT, e.anahtar), qPrintable(e.anahtar));
        QCOMPARE(o.sunucuNotlari().size(), 2);
        o.sakin();
    }

    // Görev 9 düzeltme turu 1, I3 (P38): Anytype'ta silinen not Okur'da da aynı kuralla gider: "Not al"ın kaydı (metni
    // boyamayan, NOT_RENGI) bütünüyle silinir; renkli vurgunun yalnız notu boşalır, vurgu kalır.
    void anytype_silinen_not_al_kaydi_gider()
    {
        Ortam o;
        IsaretPlani p;
        for (const auto& [anahtar, renk] : {std::pair{u"notal"_s, NOT_RENGI}, std::pair{u"vurgu"_s, renkBasvurusu(2, TUR_VURGU)}}) {
            Isaret i;
            i.anahtar = anahtar;
            i.kitap = KITAP;
            i.bolum = BOLUM;
            i.bas = 10;
            i.son = 28;
            i.secili = METIN.mid(10, 18);
            i.notMetni = u"not"_s;
            i.renk = renk;
            i.tur = TUR_VURGU;
            i.olusturma = i.guncelleme = o.saat;
            p.eklenen << i;
        }
        o.yazici.planYaz(p);
        QVERIFY(o.yazici.notSil(u"notal"_s, o.depo.kayit(isaret_ns::NOT, u"notal"_s)->hlc));
        QVERIFY(o.yazici.notSil(u"vurgu"_s, o.depo.kayit(isaret_ns::NOT, u"vurgu"_s)->hlc));
        QVERIFY(o.depo.kayit(isaret_ns::NOT, u"notal"_s)->silindi);
        const Kayit v = *o.depo.kayit(isaret_ns::NOT, u"vurgu"_s);
        QVERIFY(!v.silindi);
        QCOMPARE(v.doc->value(u"note"_s).toString(), QString());
        QCOMPARE(v.doc->value(u"color"_s).toString(), renkBasvurusu(2, TUR_VURGU));
    }

    // Notun kaydını son yazan cihaz HLC'den bilinir; bu oturumda yazılmış, depodan henüz dönmemiş not listede yoktur.
    void notu_yazan_cihaz()
    {
        Ortam o;
        const QString damga = telefonHlc(BASLANGIC - 5000);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"telefonda yazıldı"_s, 100), damga);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        IsaretOzeti oz = o.ozet();
        QCOMPARE(oz.cihazlar.value(u"n1"_s), Hlc::cihazi(damga));
        Isaret i = *oz.isaret(u"n1"_s);
        i.notMetni += u" ve burada"_s;
        IsaretPlani p;
        p.guncellenen << i;
        oz.iyimserUygula(IsaretYazimi{1, p, std::nullopt, {}});
        QVERIFY(!oz.cihazlar.contains(u"n1"_s));
        o.yazici.planYaz(p);
        QVERIFY(o.ozet().cihazlar.contains(u"n1"_s));
        QVERIFY(o.ozet().cihazlar.value(u"n1"_s) != Hlc::cihazi(damga));
        // Yazısı olmayan vurgunun cihazı tutulmaz.
        i.notMetni.clear();
        p.guncellenen = {i};
        o.yazici.planYaz(p);
        QVERIFY(o.ozet().cihazlar.isEmpty());
    }

    // Aynısı yer imi için: uzaktan silinmiş yer iminin düzenlemesi yazılmaz; yeni anahtarlı ekleme yazılır.
    void bayat_yer_imi_duzenlemesi_silineni_diriltmez()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::YER_IMI, u"y1"_s,
                              sozlesme().value(u"yer_imi"_s).toObject().value(u"belge"_s).toObject(),
                              telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        YerImi bayat = o.ozet().yerImleri.value(u"herkul:x"_s).value(0);
        QCOMPARE(bayat.anahtar, u"y1"_s);
        o.saat += 1000;
        const QString silme = telefonHlc(o.saat);
        o.sunucu.telefonYazar(isaret_ns::YER_IMI, u"y1"_s, std::nullopt, silme);
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().yerImleri.isEmpty());

        o.saat += 1000;
        bayat.baslik = u"Yeniden adlandırıldı"_s;
        bayat.guncelleme = o.saat;
        o.yazici.yerImiYaz(bayat);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.ozet().yerImleri.isEmpty());
        YerImi yeni = bayat;
        yeni.anahtar = yeniAnahtar();
        o.yazici.yerImiYaz(yeni);
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucuKaydi(isaret_ns::YER_IMI, u"y1"_s).silindi);
        QCOMPARE(o.sunucuKaydi(isaret_ns::YER_IMI, u"y1"_s).hlc, silme);
        QVERIFY(!o.sunucuKaydi(isaret_ns::YER_IMI, yeni.anahtar).silindi);
        QCOMPARE(o.ozet().yerImleri.value(u"herkul:x"_s).size(), 1);
        o.sakin();
    }

    // Plan tek işlemdir: bir yazım SQL'de düşerse bütün plan geri alınır ve DepoHatasi asıl nedeni taşır.
    // Birleşme k5 M2 (b): push'ta gelen `not` kazananı uygulanamaz ("Önceki sürüm" yazılamadı): işaret konur, giden satırı
    // silinir, P34 yazımı geri alınır (yerel metin ve bayat taban kalır); sonraki düzenleme tabanı yeniden yazar.
    void not_kazanani_uygulanamazsa_isaret_ve_taban_yenilenir()
    {
        namespace dk = anytype::defter_kaydi;
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"asıl"_s, 100), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        Isaret duzenli = o.isaretAl(u"n1"_s);
        duzenli.notMetni = u"yerel metin"_s;
        duzenli.guncelleme = o.saat;
        IsaretPlani plan;
        plan.guncellenen << duzenli;
        o.yazici.planYaz(plan);
        QCOMPARE(o.durum(IsaretYazici::NOT_TABANI + u"n1"_s), u"asıl"_s);
        // Telefon push sırasında daha yeni, birleşmeyen bir metin yazar: kazanan yerelin metnini "Önceki sürüm" saklamak ister.
        const QString telefon = telefonHlc(o.saat + 500);
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (o.sunucuKaydi(isaret_ns::NOT, u"n1"_s).hlc < telefon)
                    o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"uzak metin"_s, 100), telefon);
            };
        });
        // "Önceki sürüm" yazımı düşer (DepoHatasi): kazanan uygulanamaz.
        const QString ad = u"tst_isaret_esitleme_onceki_engel"_s;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, ad);
            db.setDatabaseName(o.depo.dosya());
            QVERIFY(db.open());
            QVERIFY(QSqlQuery(db).exec(u"CREATE TRIGGER engel BEFORE INSERT ON durum WHEN NEW.anahtar LIKE 'anytype.onceki.%' "
                                       "BEGIN SELECT RAISE(ABORT, 'deneme-engeli'); END"_s));
            db.close();
        }
        QSqlDatabase::removeDatabase(ad);
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.durum(D::NOT_KANITSIZ), u"1"_s);
        QVERIFY(o.gidenHlc(isaret_ns::NOT, u"n1"_s).isEmpty());
        QCOMPARE(o.isaretAl(u"n1"_s).notMetni, u"yerel metin"_s);             // P34 yazımı geri alındı
        QCOMPARE(o.durum(IsaretYazici::NOT_TABANI + u"n1"_s), u"asıl"_s);      // bayat taban
        QVERIFY(dk::oncekiler(o.depo, u"n1"_s).isEmpty());
        // Sonraki düzenlemede bekleyen yazım yok: taban kaydın şimdiki metniyle yeniden yazılır.
        const std::optional<Kayit> k = o.depo.kayit(isaret_ns::NOT, u"n1"_s);
        QVERIFY(k);
        QVERIFY(o.yazici.notMetniYaz(u"n1"_s, k->hlc, u"yeni metin"_s));
        QCOMPARE(o.durum(IsaretYazici::NOT_TABANI + u"n1"_s), u"yerel metin"_s);
    }

    void plan_hatasinda_hepsi_geri_alinir()
    {
        Ortam o;
        QCOMPARE(o.depo.uzaktanUygula(Kayit{isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"a"_s, 100),
                                            telefonHlc(BASLANGIC - 5000), false, 7}),
                 Depo::Uygulama::Uygulandi);
        const QString ad = u"tst_isaret_esitleme_engel"_s;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, ad);
            db.setDatabaseName(o.depo.dosya());
            QVERIFY(db.open());
            QVERIFY(QSqlQuery(db).exec(u"CREATE TRIGGER engel BEFORE INSERT ON giden WHEN NEW.key = 'patla' "
                                       "BEGIN SELECT RAISE(ABORT, 'deneme-engeli'); END"_s));
            db.close();
        }
        QSqlDatabase::removeDatabase(ad);
        IsaretPlani plan;
        plan.silinen << o.isaretAl(u"n1"_s);
        Isaret iyi = o.isaretAl(u"n1"_s);
        iyi.anahtar = yeniAnahtar();
        plan.eklenen << iyi;
        Isaret patlayan = iyi;
        patlayan.anahtar = u"patla"_s;
        plan.eklenen << patlayan;
        try {
            o.yazici.planYaz(plan);
            QFAIL("DepoHatasi bekleniyordu");
        } catch (const DepoHatasi& h) {
            const QString ileti = QString::fromUtf8(h.what());
            QVERIFY2(ileti.contains(u"planYaz"_s), qPrintable(ileti));
            QVERIFY2(ileti.contains(u"deneme-engeli"_s), qPrintable(ileti));
        }
        QVERIFY(o.ozet().isaret(u"n1"_s));
        QVERIFY(!o.depo.kayit(isaret_ns::NOT, iyi.anahtar));
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Yalnız uzak kayıt uygulayan yollar (çekme, silme, uzaktanUygula, okuma modeli kurulumu) giden yazmaz.
    void uygulama_giden_yazmaz()
    {
        Ortam o;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 20, u"a"_s, 100), telefonHlc(BASLANGIC - 9000));
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n2"_s, telefonNotu(30, 40, QString(), 200), telefonHlc(BASLANGIC - 8000));
        o.sunucu.telefonYazar(isaret_ns::YER_IMI, u"y1"_s,
                              sozlesme().value(u"yer_imi"_s).toObject().value(u"belge"_s).toObject(),
                              telefonHlc(BASLANGIC - 7000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n2"_s, std::nullopt, telefonHlc(o.saat));
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(10, 25, u"b"_s, 100), telefonHlc(o.saat));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.uzaktanUygula(Kayit{isaret_ns::YER_IMI, u"y2"_s,
                                            sozlesme().value(u"yer_imi"_s).toObject().value(u"belge"_s).toObject(),
                                            telefonHlc(o.saat), false, 99}),
                 Depo::Uygulama::Uygulandi);
        const IsaretOzeti oz = o.ozet();
        QCOMPARE(oz.isaretler.value(KITAP).size(), 1);
        QCOMPARE(oz.isaret(u"n1"_s).value_or(Isaret{}).son, 25);
        QCOMPARE(oz.yerImleri.value(u"herkul:x"_s).size(), 2);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.gonderSayisi(), 0);
    }

    // Okuma modeli büyük bir depoda hızlı kurulur (veri iş parçacığı her yazımdan sonra yeniden kurar).
    void ozet_kurulumu_hizli()
    {
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        constexpr int NOT = 20000, YER_IMI = 2000, KITAP_SAYISI = 40;
        Ortam o;
        QVERIFY(o.depo.islem([&] {
            for (int i = 0; i < NOT; ++i) {
                const int bas = (i * 7) % 60;
                QJsonObject d = telefonNotu(bas, bas + 20, i % 4 == 0 ? u"Uzunca bir not metni, bir iki cümle."_s : QString(),
                                            1000 + i);
                d.insert(u"bookId"_s, u"herkul:kitap-%1"_s.arg(i % KITAP_SAYISI));
                o.depo.yerelYaz(isaret_ns::NOT, u"00000000-0000-4000-8000-%1"_s.arg(i, 12, 10, QChar(u'0')), d,
                                o.hlc.damga());
            }
            for (int i = 0; i < YER_IMI; ++i) {
                YerImi y;
                y.anahtar = u"00000000-0000-4000-9000-%1"_s.arg(i, 12, 10, QChar(u'0'));
                y.kitap = u"herkul:kitap-%1"_s.arg(i % KITAP_SAYISI);
                y.bolum = i % 30;
                y.konum = YerImi::karakterKonumu(i * 13);
                y.konumJson = u"{\"version\":2,\"textPosition\":1234,\"exact\":\"bir kaç sözcük\"}"_s;
                y.baslik = u"s. %1"_s.arg(i);
                y.olusturma = 5000 + i;
                o.depo.yerelYaz(isaret_ns::YER_IMI, y.anahtar, y.belge(), o.hlc.damga());
            }
        }));
        const qint64 sinir = qEnvironmentVariableIsSet("KELAM_ACILIS_SINIRI_MS")
                                 ? qEnvironmentVariableIntValue("KELAM_ACILIS_SINIRI_MS")
                                 : 200;
        QElapsedTimer sure;
        sure.start();
        const IsaretOzeti oz = IsaretOzeti::kur(o.depo);
        const qint64 ms = sure.elapsed();
        qInfo("IsaretOzeti::kur: %d işaret, %d yer imi: %lld ms (sınır %lld)", NOT, YER_IMI, ms, sinir);
        qsizetype isaretToplami = 0, yerImiToplami = 0;
        for (const QList<Isaret>& l : oz.isaretler)
            isaretToplami += l.size();
        for (const QList<YerImi>& l : oz.yerImleri)
            yerImiToplami += l.size();
        QCOMPARE(isaretToplami, NOT);
        QCOMPARE(yerImiToplami, YER_IMI);
        QCOMPARE(oz.isaretliKitaplar().size(), KITAP_SAYISI);
        QVERIFY2(ms < sinir, qPrintable(u"%1 ms (sınır %2)"_s.arg(ms).arg(sinir)));
    }

    // Aynı yazımı iyimserUygula ile uygulamak, IsaretYazici'yla yazıp kur'la yeniden kurmakla aynıdır; sıra
    // (olusturma azalan, eşitte anahtar azalan) dahil.
    void iyimser_uygulama_planla_ayni()
    {
        Ortam o;
        const auto koy = [&](const QString& ns, const QString& key, const QJsonObject& doc, qint64 ms) {
            QCOMPARE(o.depo.uzaktanUygula(Kayit{ns, key, doc, telefonHlc(ms), false, 7}), Depo::Uygulama::Uygulandi);
        };
        koy(isaret_ns::NOT, u"t-vurgu"_s, telefonNotu(10, 40, QString(), 100, VURGU), BASLANGIC - 5000);
        koy(isaret_ns::NOT, u"t-esit-a"_s, telefonNotu(50, 55, QString(), 300, VURGU), BASLANGIC - 4000);
        koy(isaret_ns::NOT, u"t-esit-b"_s, telefonNotu(60, 65, QString(), 300, VURGU), BASLANGIC - 4000);
        QJsonObject baskaKitap = telefonNotu(0, 5, u"başka"_s, 50);
        baskaKitap.insert(u"bookId"_s, u"herkul:baska"_s);
        koy(isaret_ns::NOT, u"t-baska"_s, baskaKitap, BASLANGIC - 3000);
        QJsonObject yer = sozlesme().value(u"yer_imi"_s).toObject().value(u"belge"_s).toObject();
        yer.insert(u"bookId"_s, KITAP);
        koy(isaret_ns::YER_IMI, u"y-eski"_s, yer, BASLANGIC - 2000);

        IsaretOzeti iyimser = o.ozet();
        QCOMPARE(iyimser.isaretler.value(KITAP).size(), 3);
        quint64 sira = 0;
        const auto ayni = [&](const IsaretYazimi& y) {
            iyimser.iyimserUygula(y);
            if (!y.plan.bos())
                o.yazici.planYaz(y.plan);
            if (y.yerImi)
                o.yazici.yerImiYaz(*y.yerImi);
            if (!y.silinenYerImi.isEmpty())
                o.yazici.yerImiSil(y.silinenYerImi);
            const IsaretOzeti kurulan = o.ozet();
            QCOMPARE(iyimser.isaretler, kurulan.isaretler);
            QCOMPARE(iyimser.yerImleri, kurulan.yerImleri);
            QCOMPARE(iyimser.isaretliKitaplar(), kurulan.isaretliKitaplar());
        };

        // 1. Vurgunun ortasına yeni vurgu (güncellenen + iki eklenen).
        o.saat += 1000;
        IsaretYazimi y1{++sira, araligiDegistir(iyimser.isaretler.value(KITAP), METIN, KITAP, BOLUM, 20, 30, TUR_VURGU,
                                                renkBasvurusu(2, TUR_VURGU), o.saat), std::nullopt, {}};
        planiHazirla(y1.plan, METIN, BOLUM, o.saat);
        QCOMPARE(y1.plan.guncellenen.size(), 1);
        QCOMPARE(y1.plan.eklenen.size(), 2);
        ayni(y1);
        if (QTest::currentTestFailed())
            return;

        // 2. Aynı olusturma'lı iki işareti ve bir kalıntıyı örten kaldırma (silinen + güncellenen).
        o.saat += 1000;
        IsaretYazimi y2{++sira, araligiKaldir(iyimser.isaretler.value(KITAP), METIN, KITAP, BOLUM, 35, 62, TUR_VURGU),
                        std::nullopt, {}};
        planiHazirla(y2.plan, METIN, BOLUM, o.saat);
        QVERIFY(!y2.plan.silinen.isEmpty());
        ayni(y2);
        if (QTest::currentTestFailed())
            return;

        // 3. Yer imi ekle (aynı olusturma'lı ikinci yer imiyle sıra anahtardan).
        o.saat += 1000;
        YerImi yeni;
        yeni.anahtar = yeniAnahtar();
        yeni.kitap = KITAP;
        yeni.bolum = 1;
        yeni.konum = YerImi::karakterKonumu(5);
        yeni.baslik = u"s. 3"_s;
        yeni.olusturma = 10;   // y-eski'yle aynı olusturma
        yeni.guncelleme = o.saat;
        ayni(IsaretYazimi{++sira, {}, yeni, {}});
        if (QTest::currentTestFailed())
            return;

        // 4. Başka kitaba taşınan işaret (güncellenen) + yer imi silme aynı yazımda.
        o.saat += 1000;
        QVERIFY(iyimser.isaret(u"t-baska"_s));
        Isaret tasinan = iyimser.isaret(u"t-baska"_s).value_or(Isaret{});
        tasinan.kitap = KITAP;
        tasinan.guncelleme = o.saat;
        IsaretYazimi y4{++sira, {}, std::nullopt, u"y-eski"_s};
        y4.plan.guncellenen << tasinan;
        ayni(y4);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(!iyimser.isaretler.contains(u"herkul:baska"_s));

        // 5. Var olmayanı silmek ve anahtarsız eklemek hiçbir şey değiştirmez.
        o.saat += 1000;
        IsaretYazimi y5{++sira, {}, std::nullopt, u"yok"_s};
        Isaret hayalet = tasinan;
        hayalet.anahtar = u"yok"_s;
        y5.plan.silinen << hayalet;
        Isaret anahtarsiz = tasinan;
        anahtarsiz.anahtar.clear();
        y5.plan.eklenen << anahtarsiz;
        const IsaretOzeti once = iyimser;
        ayni(y5);
        QCOMPARE(iyimser.isaretler, once.isaretler);
        QCOMPARE(iyimser.yerImleri, once.yerImleri);
        QCOMPARE(iyimser.sonYazim, quint64(0));   // sonYazim'ı veri iş parçacığı koyar
    }
};

QTEST_GUILESS_MAIN(TstIsaretEsitleme)
#include "tst_isaret_esitleme.moc"
