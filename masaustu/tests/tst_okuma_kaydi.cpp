// `kitap`, `okuma_kaydi`, `okuma_araligi` yazıcıları ve okuma oturumu kuralları (TZ=Europe/Istanbul, elle saat).
#include <QtTest>

#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <ctime>

#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/okuma/OkumaOturumu.h"
#include "cekirdek/okuma/Yazicilar.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString CIHAZ = u"0123456789abcdef0123456789abcdef"_s;
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString LEMALAR = u"herkul:risale:lemalar"_s;
const QString KONUM = u"{\"version\":2,\"textPosition\":10,\"href\":\"OEBPS/chapter-0003.xhtml\"}"_s;

// Yerel saatle (Europe/Istanbul) ms.
qint64 yerel(const char* iso)
{
    const QDateTime t = QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate);
    Q_ASSERT(t.isValid() && t.timeSpec() == Qt::LocalTime);
    return t.toMSecsSinceEpoch();
}

QString sutun(const QString& dosya, const QString& sql)
{
    const QString ad = u"tst_okuma_okuma"_s;
    QString deger;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, ad);
        db.setDatabaseName(dosya);
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(sql) && q.next())
                deger = q.value(0).toString();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(ad);
    return deger;
}

// Depo + elle saatli Hlc + yazıcılar.
struct Ortam {
    QTemporaryDir dizin;
    QString dosya = dizin.filePath(u"kelam.sqlite"_s);
    Depo depo{dosya};
    qint64 saat = yerel("2026-12-02T10:00:00");
    Hlc hlc{CIHAZ, [this] { return saat; }};
    KitapYazici kitap{depo, hlc};
    OkumaKaydiYazici okuma{depo, hlc, CIHAZ};

    Ortam()
    {
        if (!depo.ac())
            qFatal("depo açılamadı");
    }

    QJsonObject belge(const QString& ns, const QString& key)
    {
        const auto k = depo.kayit(ns, key);
        return k && k->doc ? *k->doc : QJsonObject();
    }
    bool gidende(const QString& ns, const QString& key)
    {
        for (const Depo::Giden& g : depo.giden(-1))
            if (g.ns == ns && g.key == key)
                return true;
        return false;
    }
    QStringList anahtarlar(const QString& ns)
    {
        QStringList s;
        for (const Kayit& k : depo.kayitlar(ns))
            s.append(k.key);
        return s;
    }
};

QString kayitAnahtari(const QString& kitap, const char* tarih)
{
    return kitap + u':' + QString::fromLatin1(tarih) + u':' + CIHAZ;
}

QString aralikAnahtari(qint64 bas)
{
    return CIHAZ + u':' + QString::number(bas);
}

} // namespace

class TstOkumaKaydi : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // main() TZ'yi uygulama kurulmadan ayarlar; burada yalnız doğrulanır.
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(yerel("2026-12-02T10:00:00"), QTimeZone::UTC).time().hour(), 7);
    }

    // Başarısız bir vekil sınaması veri iş parçacığını açık bırakmasın.
    void cleanup() { VeriVekili::ornek()->durdur(); }

    // Vekil uygulama kapanırken kendini durdurur: main.cpp dışındaki giriş noktaları (araç, sınama ana dosyası)
    // durdur() çağırmayı unutsa da uygulama nesnesinin yıkıcısında veri iş parçacığı beklenip asılmaz.
    void vekil_uygulama_kapanirken_durur()
    {
        QTemporaryDir veri;
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        QVERIFY(vekil->servis());
        QVERIFY(QMetaObject::invokeMethod(qApp, "aboutToQuit", Qt::DirectConnection));
        QVERIFY(!vekil->servis());
        QVERIFY(!vekil->hazir());
    }

    // ---- kitap ----

    void konum_yazma_favori_ve_rafi_korur()
    {
        Ortam o;
        // Telefonun yazdığı belge (favori, raftan kaldırılmış, bilinmeyen bir alan da var).
        const QString telefonHlc = u"1764600000000-0000-telefon0001"_s;
        o.depo.uzaktanUygula(Kayit{u"kitap"_s, SOZLER,
                                   QJsonObject{{u"readingProgress"_s, 0.1}, {u"locatorJson"_s, u"{}"_s},
                                               {u"lastReadTime"_s, qint64(1764600000000)}, {u"isFavorite"_s, true},
                                               {u"rafta"_s, false}, {u"gelecekAlan"_s, u"x"_s}},
                                   telefonHlc, false, 7});
        const KitapDurumu d = o.kitap.konumYaz(SOZLER, KONUM, 0.42, o.saat);
        const QJsonObject b = o.belge(u"kitap"_s, SOZLER);
        QCOMPARE(b.value(u"isFavorite"_s).toBool(), true);
        QCOMPARE(b.value(u"rafta"_s).toBool(), false);
        QCOMPARE(b.value(u"gelecekAlan"_s).toString(), u"x"_s);
        QCOMPARE(b.value(u"readingProgress"_s).toDouble(), 0.42);
        QCOMPARE(b.value(u"locatorJson"_s).toString(), KONUM);
        QCOMPARE(b.value(u"lastReadTime"_s).toInteger(), o.saat);
        QVERIFY(o.gidende(u"kitap"_s, SOZLER));
        const auto k = o.depo.kayit(u"kitap"_s, SOZLER);
        QVERIFY(k->hlc > telefonHlc);
        QVERIFY(k->hlc.endsWith(CIHAZ));
        QCOMPARE(Hlc::ms(k->hlc), o.saat);
        QVERIFY(d.favori);
        QVERIFY(!d.rafta);
        QCOMPARE(d.konumJson, KONUM);

        // Telefonda silinmiş (raftan kaldırılmış) kitap okunursa rafta=false kalır.
        o.depo.uzaktanUygula(Kayit{u"kitap"_s, LEMALAR, std::nullopt, telefonHlc, true, 8});
        o.saat += 1000;
        QVERIFY(!o.kitap.konumYaz(LEMALAR, KONUM, 0.1, o.saat).rafta);
        QCOMPARE(o.belge(u"kitap"_s, LEMALAR).value(u"rafta"_s).toBool(true), false);
        QVERIFY(!o.depo.kayit(u"kitap"_s, LEMALAR)->silindi);
    }

    // Denetim I-2: eklenen kitapta rafta hep true yazılır; eski telefonun bıraktığı false (ya da silinmiş kayıt) düzelir.
    void eklenen_kitabin_rafi_duzelir()
    {
        Ortam o;
        const QString telefonHlc = u"1764600000000-0000-telefon0001"_s;
        const QString gizli = u"u-"_s + QString(32, u'a'), silinen = u"u-"_s + QString(32, u'b');
        o.depo.uzaktanUygula(Kayit{u"kitap"_s, gizli, QJsonObject{{u"isFavorite"_s, true}, {u"rafta"_s, false}},
                                   telefonHlc, false, 7});
        o.depo.uzaktanUygula(Kayit{u"kitap"_s, silinen, std::nullopt, telefonHlc, true, 8});
        for (const QString& k : {gizli, silinen}) {
            QVERIFY(o.kitap.konumYaz(k, KONUM, 0.2, o.saat).rafta);
            QCOMPARE(o.belge(u"kitap"_s, k).value(u"rafta"_s), QJsonValue(true));
        }
        QCOMPARE(o.belge(u"kitap"_s, gizli).value(u"isFavorite"_s), QJsonValue(true));
    }

    void ilk_konum_varsayilanlarla()
    {
        Ortam o;
        o.kitap.konumYaz(SOZLER, KONUM, 0.5, o.saat);
        const QJsonObject b = o.belge(u"kitap"_s, SOZLER);
        QStringList anahtarlar = b.keys();
        anahtarlar.sort();
        QCOMPARE(anahtarlar, (QStringList{u"isFavorite"_s, u"lastReadTime"_s, u"locatorJson"_s, u"rafta"_s, u"readingProgress"_s}));
        QCOMPARE(b.value(u"isFavorite"_s), QJsonValue(false));
        QCOMPARE(b.value(u"rafta"_s), QJsonValue(true));
        QCOMPARE(b.value(u"readingProgress"_s).toDouble(), 0.5);

        // Eksik sözleşme alanları (eski belge) varsayılanla tamamlanır; var olanlar korunur.
        o.depo.uzaktanUygula(Kayit{u"kitap"_s, LEMALAR, QJsonObject{{u"isFavorite"_s, true}}, u"1764600000000-0000-telefon0001"_s, false, 3});
        o.kitap.konumYaz(LEMALAR, KONUM, 0.2, o.saat);
        const QJsonObject l = o.belge(u"kitap"_s, LEMALAR);
        QCOMPARE(l.size(), 5);
        QCOMPARE(l.value(u"isFavorite"_s), QJsonValue(true));
        QCOMPARE(l.value(u"rafta"_s), QJsonValue(true));
    }

    void sayilar_tamsayi_yazilir()
    {
        Ortam o;
        o.saat = 1733011200000;
        o.kitap.konumYaz(SOZLER, KONUM, 0.5, o.saat);
        const QString kitap = sutun(o.dosya, u"SELECT doc FROM kayit WHERE ns = 'kitap'"_s);
        QVERIFY2(kitap.contains(u"\"lastReadTime\":1733011200000"_s), qPrintable(kitap));
        QVERIFY2(!kitap.contains(u"e+"_s), qPrintable(kitap));

        o.okuma.oturumYaz(SOZLER, 1733011200000, 1733011260000);
        o.okuma.oturumYaz(SOZLER, 1733011270000, 1733011300000);
        const QString kayit = sutun(o.dosya, u"SELECT doc FROM kayit WHERE ns = 'okuma_kaydi'"_s);
        QVERIFY2(kayit.contains(u"\"startTime\":1733011200000"_s) && kayit.contains(u"\"endTime\":1733011300000"_s)
                     && kayit.contains(u"\"duration\":90000"_s),
                 qPrintable(kayit));
        const QString aralik = sutun(o.dosya, u"SELECT doc FROM kayit WHERE ns = 'okuma_araligi'"_s);
        QVERIFY2(aralik.contains(u"\"endTime\":1733011300000"_s), qPrintable(aralik));
        QVERIFY(!(kayit + aralik).contains(u"e+"_s));
    }

    void kitap_birlestir()
    {
        const QJsonObject yerel{{u"readingProgress"_s, 0.5}, {u"locatorJson"_s, u"L"_s}, {u"lastReadTime"_s, qint64(200)},
                                {u"isFavorite"_s, false}, {u"rafta"_s, true}};
        const QJsonObject uzak{{u"readingProgress"_s, 0.1}, {u"locatorJson"_s, u"U"_s}, {u"lastReadTime"_s, qint64(100)},
                               {u"isFavorite"_s, true}, {u"rafta"_s, false}, {u"gelecekAlan"_s, 1}};
        const QJsonObject b = kitapBirlestir(yerel, uzak);
        QCOMPARE(b.value(u"readingProgress"_s).toDouble(), 0.5);
        QCOMPARE(b.value(u"locatorJson"_s).toString(), u"L"_s);
        QCOMPARE(b.value(u"lastReadTime"_s).toInteger(), 200);
        QCOMPARE(b.value(u"isFavorite"_s), QJsonValue(true));
        QCOMPARE(b.value(u"rafta"_s), QJsonValue(false));
        QCOMPARE(b.value(u"gelecekAlan"_s).toInt(), 1);
        QCOMPARE(b.size(), 6);

        // Uzakta eksik alanlar varsayılanla; yerelde konum yoksa null.
        const QJsonObject bos = kitapBirlestir(QJsonObject{{u"readingProgress"_s, 0.3}}, QJsonObject{});
        QCOMPARE(bos.value(u"isFavorite"_s), QJsonValue(false));
        QCOMPARE(bos.value(u"rafta"_s), QJsonValue(true));
        QCOMPARE(bos.value(u"locatorJson"_s), QJsonValue(QJsonValue::Null));
        QCOMPARE(bos.value(u"lastReadTime"_s).toInteger(-1), 0);
        QCOMPARE(bos.size(), 5);

        // Uzak silinmiş (raftan kaldırma): çağıran silinmiş durumun belgesini verir → rafta=false.
        const QJsonObject silinmis = kitapBirlestir(yerel, KitapDurumu::belgeden(SOZLER, std::nullopt, true).belge());
        QCOMPARE(silinmis.value(u"rafta"_s), QJsonValue(false));
        QCOMPARE(silinmis.value(u"locatorJson"_s).toString(), u"L"_s);
    }

    void silinen_kitap_rafta_degil()
    {
        const KitapDurumu s = KitapDurumu::belgeden(SOZLER, QJsonObject{}, true);
        QCOMPARE(s.rafta, false);
        QCOMPARE(s.silindi, true);
        QCOMPARE(KitapDurumu::belgeden(SOZLER, QJsonObject{{u"rafta"_s, true}}, true).rafta, false);
        const KitapDurumu v = KitapDurumu::belgeden(SOZLER, std::nullopt, false);
        QCOMPARE(v.kimlik, SOZLER);
        QCOMPARE(v.rafta, true);
        QCOMPARE(v.favori, false);
        QCOMPARE(v.ilerleme, 0.0);
        QCOMPARE(v.sonOkuma, 0);
        QVERIFY(v.konumJson.isEmpty());
        // Android'in yazdığı tam belge (locatorJson null olabilir, sayılar çift duyarlı gelebilir).
        const KitapDurumu a = KitapDurumu::belgeden(SOZLER, QJsonDocument::fromJson(
            R"({"readingProgress":0.30000001192092896,"locatorJson":null,"lastReadTime":1764600000000,"isFavorite":true,"rafta":false})").object(), false);
        QCOMPARE(a.ilerleme, 0.30000001192092896);
        QVERIFY(a.konumJson.isEmpty());
        QCOMPARE(a.sonOkuma, 1764600000000);
        QVERIFY(a.favori);
        QVERIFY(!a.rafta);
        QCOMPARE(a.belge().value(u"locatorJson"_s), QJsonValue(QJsonValue::Null));
        QCOMPARE(a.belge().size(), 5);
    }

    // ---- okuma_kaydi / okuma_araligi ----

    void okuma_kaydi_ayni_gun_toplanir()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        o.okuma.oturumYaz(SOZLER, t0, t0 + 60000);
        o.okuma.oturumYaz(SOZLER, t0 + 100000, t0 + 130000);
        const QString anahtar = u"herkul:risale:sozler:2026-12-02:"_s + CIHAZ;
        QCOMPARE(o.anahtarlar(u"okuma_kaydi"_s), QStringList{anahtar});
        const QJsonObject b = o.belge(u"okuma_kaydi"_s, anahtar);
        QCOMPARE(b.value(u"duration"_s).toInteger(), 90000);
        QCOMPARE(b.value(u"startTime"_s).toInteger(), t0);
        QCOMPARE(b.value(u"endTime"_s).toInteger(), t0 + 130000);
        QCOMPARE(b.size(), 3);
        QVERIFY(o.gidende(u"okuma_kaydi"_s, anahtar));
        // son ≤ bas: hiçbir şey yazılmaz.
        o.okuma.oturumYaz(SOZLER, t0 + 200000, t0 + 200000);
        QCOMPARE(o.belge(u"okuma_kaydi"_s, anahtar).value(u"duration"_s).toInteger(), 90000);
    }

    void gun_degisince_yeni_kayit()
    {
        Ortam o;
        o.okuma.oturumYaz(SOZLER, yerel("2026-12-02T23:00:00"), yerel("2026-12-02T23:30:00"));
        // Gece yarısını geçen oturum son'un gününe yazılır.
        o.okuma.oturumYaz(SOZLER, yerel("2026-12-02T23:59:00"), yerel("2026-12-03T00:01:00"));
        // 01:00 İstanbul = 22:00 UTC (2 Aralık): tarih yerel saatten.
        o.okuma.oturumYaz(SOZLER, yerel("2026-12-03T00:50:00"), yerel("2026-12-03T01:00:00"));
        QCOMPARE(o.anahtarlar(u"okuma_kaydi"_s), (QStringList{kayitAnahtari(SOZLER, "2026-12-02"), kayitAnahtari(SOZLER, "2026-12-03")}));
        QCOMPARE(o.belge(u"okuma_kaydi"_s, kayitAnahtari(SOZLER, "2026-12-02")).value(u"duration"_s).toInteger(), 30 * 60000);
        const QJsonObject b = o.belge(u"okuma_kaydi"_s, kayitAnahtari(SOZLER, "2026-12-03"));
        QCOMPARE(b.value(u"duration"_s).toInteger(), 12 * 60000);
        QCOMPARE(b.value(u"startTime"_s).toInteger(), yerel("2026-12-02T23:59:00"));
        QCOMPARE(OkumaKaydiYazici::kayitAnahtari(SOZLER, yerel("2026-12-03T01:00:00"), CIHAZ), kayitAnahtari(SOZLER, "2026-12-03"));
    }

    void aralik_iki_dakikada_birlesir()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        o.okuma.oturumYaz(SOZLER, t0, t0 + 60000);
        QCOMPARE(o.anahtarlar(u"okuma_araligi"_s), QStringList{aralikAnahtari(t0)});
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t0)),
                 (QJsonObject{{u"endTime"_s, qint64(t0 + 60000)}, {u"bookId"_s, SOZLER}}));
        QCOMPARE(o.depo.durum(OkumaKaydiYazici::SON_ARALIK), std::optional(aralikAnahtari(t0)));

        // 119 sn boşluk → aynı aralık uzar.
        const qint64 t1 = t0 + 60000 + 119000;
        o.okuma.oturumYaz(SOZLER, t1, t1 + 30000);
        QCOMPARE(o.anahtarlar(u"okuma_araligi"_s), QStringList{aralikAnahtari(t0)});
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t0)).value(u"endTime"_s).toInteger(), t1 + 30000);
        QVERIFY(o.gidende(u"okuma_araligi"_s, aralikAnahtari(t0)));

        // 121 sn boşluk → yeni aralık cihaz:bas.
        const qint64 t2 = t1 + 30000 + 121000;
        o.okuma.oturumYaz(SOZLER, t2, t2 + 10000);
        QCOMPARE(o.anahtarlar(u"okuma_araligi"_s), (QStringList{aralikAnahtari(t0), aralikAnahtari(t2)}));
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t2)).value(u"endTime"_s).toInteger(), t2 + 10000);
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t0)).value(u"endTime"_s).toInteger(), t1 + 30000);
        QCOMPARE(o.depo.durum(OkumaKaydiYazici::SON_ARALIK), std::optional(aralikAnahtari(t2)));

        // Son aralıktan önce başlayan oturum (saat geri gitti) yeni aralık olur; son aralık değişmez
        // (Android'de son aralık en büyük startTime'lıdır).
        o.okuma.oturumYaz(SOZLER, t2 - 5000, t2 - 1000);
        QCOMPARE(o.anahtarlar(u"okuma_araligi"_s).size(), 3);
        QCOMPARE(o.depo.durum(OkumaKaydiYazici::SON_ARALIK), std::optional(aralikAnahtari(t2)));

        // Son aralığın kaydı yoksa (ör. hesap verisi silindi) yeni aralık açılır.
        o.depo.hesapVerisiniSil();
        o.okuma.oturumYaz(SOZLER, t2 + 20000, t2 + 30000);
        QCOMPARE(o.anahtarlar(u"okuma_araligi"_s), QStringList{aralikAnahtari(t2 + 20000)});
    }

    void baska_kitap_yeni_aralik()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        o.okuma.oturumYaz(SOZLER, t0, t0 + 60000);
        o.okuma.oturumYaz(LEMALAR, t0 + 70000, t0 + 90000);
        QCOMPARE(o.anahtarlar(u"okuma_araligi"_s), (QStringList{aralikAnahtari(t0), aralikAnahtari(t0 + 70000)}));
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t0 + 70000)).value(u"bookId"_s).toString(), LEMALAR);
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t0)).value(u"endTime"_s).toInteger(), t0 + 60000);
        QCOMPARE(o.anahtarlar(u"okuma_kaydi"_s).size(), 2);
    }

    // ---- okuma_kaydi bölümleri (Aşama 3: günün başladığı ve bittiği bölüm) ----

    void okuma_kaydi_bolumleri_yazilir()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        o.okuma.oturumYaz(SOZLER, t0, t0 + 60000, 2, 4);
        const QString anahtar = kayitAnahtari(SOZLER, "2026-12-02");
        const QJsonObject b = o.belge(u"okuma_kaydi"_s, anahtar);
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(2));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(4));
        QCOMPARE(b.value(u"duration"_s).toInteger(), 60000);
        QCOMPARE(b.size(), 5);
        QVERIFY(o.gidende(u"okuma_kaydi"_s, anahtar));
        // Tam sayı yazılır; okuma_araligi değişmez (bölüm almaz).
        const QString kayit = sutun(o.dosya, u"SELECT doc FROM kayit WHERE ns = 'okuma_kaydi'"_s);
        QVERIFY2(kayit.contains(u"\"startChapter\":2"_s) && kayit.contains(u"\"endChapter\":4"_s), qPrintable(kayit));
        QCOMPARE(o.belge(u"okuma_araligi"_s, aralikAnahtari(t0)),
                 (QJsonObject{{u"endTime"_s, qint64(t0 + 60000)}, {u"bookId"_s, SOZLER}}));

        // 0 (ilk bölüm) geçerli bir bölümdür.
        o.okuma.oturumYaz(LEMALAR, t0, t0 + 60000, 0, 0);
        const QJsonObject l = o.belge(u"okuma_kaydi"_s, kayitAnahtari(LEMALAR, "2026-12-02"));
        QCOMPARE(l.value(u"startChapter"_s), QJsonValue(0));
        QCOMPARE(l.value(u"endChapter"_s), QJsonValue(0));
    }

    void ayni_gun_baslangic_bolumu_korunur()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        o.okuma.oturumYaz(SOZLER, t0, t0 + 60000, 1, 3);
        o.okuma.oturumYaz(SOZLER, t0 + 3600000, t0 + 3660000, 3, 5);
        const QJsonObject b = o.belge(u"okuma_kaydi"_s, kayitAnahtari(SOZLER, "2026-12-02"));
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(1));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(5));
        QCOMPARE(b.value(u"duration"_s).toInteger(), 120000);
        QCOMPARE(b.value(u"startTime"_s).toInteger(), t0);
        QCOMPARE(b.value(u"endTime"_s).toInteger(), t0 + 3660000);
        // Geri dönülen bölüm de günün bittiği bölümdür (en büyük değil, son).
        o.okuma.oturumYaz(SOZLER, t0 + 7200000, t0 + 7260000, 5, 2);
        QCOMPARE(o.belge(u"okuma_kaydi"_s, kayitAnahtari(SOZLER, "2026-12-02")).value(u"endChapter"_s), QJsonValue(2));
    }

    void bolum_bilinmiyorsa_alan_yazilmaz()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        const QString anahtar = kayitAnahtari(SOZLER, "2026-12-02");
        o.okuma.oturumYaz(SOZLER, t0, t0 + 60000, -1, -1);
        QJsonObject b = o.belge(u"okuma_kaydi"_s, anahtar);
        QVERIFY(!b.contains(u"startChapter"_s));
        QVERIFY(!b.contains(u"endChapter"_s));
        QCOMPARE(b.size(), 3);
        // Varsayılan (eski çağrı) da bölüm yazmaz.
        o.okuma.oturumYaz(LEMALAR, t0, t0 + 60000);
        QCOMPARE(o.belge(u"okuma_kaydi"_s, kayitAnahtari(LEMALAR, "2026-12-02")).size(), 3);

        // Yalnız biri biliniyorsa yalnız o yazılır.
        o.okuma.oturumYaz(SOZLER, t0 + 100000, t0 + 160000, -1, 4);
        b = o.belge(u"okuma_kaydi"_s, anahtar);
        QVERIFY(!b.contains(u"startChapter"_s));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(4));
        // Bilinmeyen bölüm var olan değerleri silmez ya da değiştirmez.
        o.okuma.oturumYaz(SOZLER, t0 + 200000, t0 + 260000, 3, -1);
        o.okuma.oturumYaz(SOZLER, t0 + 300000, t0 + 360000, -1, -1);
        b = o.belge(u"okuma_kaydi"_s, anahtar);
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(3));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(4));
        QCOMPARE(b.value(u"duration"_s).toInteger(), 240000);
    }

    void eski_kayitta_baslangic_doldurulur()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        const QString anahtar = kayitAnahtari(SOZLER, "2026-12-02");
        // Bölümsüz (A3 öncesi ya da telefondan) gelen kayıt.
        o.depo.uzaktanUygula(Kayit{u"okuma_kaydi"_s, anahtar,
                                   QJsonObject{{u"duration"_s, qint64(60000)}, {u"startTime"_s, t0}, {u"endTime"_s, t0 + 60000}},
                                   u"1764600000000-0000-telefon0001"_s, false, 7});
        o.okuma.oturumYaz(SOZLER, t0 + 100000, t0 + 160000, 2, 3);
        QJsonObject b = o.belge(u"okuma_kaydi"_s, anahtar);
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(2));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(3));
        QCOMPARE(b.value(u"startTime"_s).toInteger(), t0);
        QCOMPARE(b.value(u"duration"_s).toInteger(), 120000);

        // Var olan başlangıç bölümü (0 dahil) korunur.
        const QString lAnahtar = kayitAnahtari(LEMALAR, "2026-12-02");
        o.depo.uzaktanUygula(Kayit{u"okuma_kaydi"_s, lAnahtar,
                                   QJsonObject{{u"duration"_s, qint64(60000)}, {u"startTime"_s, t0}, {u"endTime"_s, t0 + 60000},
                                               {u"startChapter"_s, 0}, {u"endChapter"_s, 1}},
                                   u"1764600000000-0000-telefon0001"_s, false, 8});
        o.okuma.oturumYaz(LEMALAR, t0 + 100000, t0 + 160000, 4, 6);
        b = o.belge(u"okuma_kaydi"_s, lAnahtar);
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(0));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(6));
    }

    void bilinmeyen_alanlar_korunur()
    {
        Ortam o;
        const qint64 t0 = yerel("2026-12-02T10:00:00");
        const QString anahtar = kayitAnahtari(SOZLER, "2026-12-02");
        const QJsonObject eski{{u"duration"_s, qint64(60000)}, {u"startTime"_s, t0}, {u"endTime"_s, t0 + 60000},
                               {u"startChapter"_s, 1}, {u"gelecekAlan"_s, u"x"_s}, {u"ic"_s, QJsonObject{{u"a"_s, 1}}}};
        o.depo.uzaktanUygula(Kayit{u"okuma_kaydi"_s, anahtar, eski, u"1764600000000-0000-telefon0001"_s, false, 7});
        o.okuma.oturumYaz(SOZLER, t0 + 100000, t0 + 160000, 3, 4);
        const QJsonObject b = o.belge(u"okuma_kaydi"_s, anahtar);
        QCOMPARE(b.value(u"gelecekAlan"_s).toString(), u"x"_s);
        QCOMPARE(b.value(u"ic"_s).toObject(), (QJsonObject{{u"a"_s, 1}}));
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(1));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(4));
        QCOMPARE(b.value(u"endTime"_s).toInteger(), t0 + 160000);
        QCOMPARE(b.size(), 7);
    }

    void gece_yarisini_asan_oturum_son_gunune()
    {
        Ortam o;
        o.okuma.oturumYaz(SOZLER, yerel("2026-12-02T23:58:00"), yerel("2026-12-03T00:03:00"), 2, 3);
        QCOMPARE(o.anahtarlar(u"okuma_kaydi"_s), QStringList{kayitAnahtari(SOZLER, "2026-12-03")});
        const QJsonObject b = o.belge(u"okuma_kaydi"_s, kayitAnahtari(SOZLER, "2026-12-03"));
        QCOMPARE(b.value(u"startChapter"_s), QJsonValue(2));
        QCOMPARE(b.value(u"endChapter"_s), QJsonValue(3));
        QCOMPARE(b.value(u"startTime"_s).toInteger(), yerel("2026-12-02T23:58:00"));
        QCOMPARE(b.value(u"duration"_s).toInteger(), 5 * 60000);
    }

    // ---- OkumaOturumu ----

    void bes_saniyeden_kisa_yazilmaz()
    {
        qint64 t = 1000000;
        OkumaOturumu oturum([&] { return t; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t += 4999;
        QCOMPARE(oturum.kapat(), std::nullopt);
        QVERIFY(!oturum.acik());

        t = 1000000;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t += 3000;
        QCOMPARE(oturum.bosalt(), std::nullopt);   // kısa: yazılmaz, başlangıç da değişmez
        t += 3000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 1000000, 1006000}));

        t = 2000000;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t += 5000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 2000000, 2005000}));
        QCOMPARE(oturum.kapat(), std::nullopt);   // kapalı
    }

    void bosta_on_dakika_son_etkinlikte_biter()
    {
        qint64 t = 0;
        OkumaOturumu oturum([&] { return t; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 60000 + OkumaOturumu::BOSTA_MS;   // tam 10 dk: hâlâ okuyor
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        const qint64 son = t;
        t = son + OkumaOturumu::BOSTA_MS + 1;   // 10 dk'yı aştı: oturum son etkinlikte biter, yenisi şimdi başlar
        QCOMPARE(oturum.etkinlik(), std::optional(Oturum{SOZLER, 0, son}));
        const qint64 yeni = t;
        t += 30000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, yeni, yeni + 30000}));

        // Boştayken kapat da son etkinlikte keser.
        t = 0;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 60000 + 11 * 60000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 0, 60000}));

        // Boştayken boşaltma oturumu bitirir; sonraki boşaltma yazmaz; etkinlik yeni oturum başlatır.
        t = 0;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 60000 + 11 * 60000;
        QCOMPARE(oturum.bosalt(), std::optional(Oturum{SOZLER, 0, 60000}));
        t += OkumaOturumu::BOSALTMA_MS;
        QCOMPARE(oturum.bosalt(), std::nullopt);
        const qint64 donus = t;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t += 20000;
        QCOMPARE(oturum.duraklat(), std::optional(Oturum{SOZLER, donus, donus + 20000}));
    }

    // Canlı okuma (masaüstü Orman Task 14; ForestLiveReading): açılış anı, etkin süre (duraklatılan ve boşta geçen
    // süre sayılmaz; boşaltma süreyi bölmez) ve şu an okunuyor mu (açık, duraklatılmamış, 10 dakikadır boşta değil).
    void canli_okuma_etkin_sure()
    {
        qint64 t = 1000;
        OkumaOturumu oturum([&] { return t; });
        QVERIFY(!oturum.okuyor());
        QCOMPARE(oturum.etkinSure(), 0);
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        QCOMPARE(oturum.acilis(), 1000);
        QVERIFY(oturum.okuyor());
        t = 61000;
        QCOMPARE(oturum.etkinSure(), 60000);
        QVERIFY(oturum.bosalt());   // boşaltma etkin süreyi bölmez
        QCOMPARE(oturum.etkinSure(), 60000);
        t = 91000;
        QVERIFY(oturum.duraklat());
        QVERIFY(!oturum.okuyor());
        QCOMPARE(oturum.etkinSure(), 90000);
        t = 191000;   // duraklatılmışken geçen süre sayılmaz
        QCOMPARE(oturum.etkinSure(), 90000);
        oturum.devam();
        QVERIFY(oturum.okuyor());
        t = 201000;
        QCOMPARE(oturum.etkinSure(), 100000);
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        // Son etkinlikten 10 dakikadan fazla: boşta (henüz hiçbir çağrı fark etmese de); süre son etkinlikte durur.
        t = 201000 + OkumaOturumu::BOSTA_MS;
        QVERIFY(oturum.okuyor());
        t += 1;
        QVERIFY(!oturum.okuyor());
        QCOMPARE(oturum.etkinSure(), 100000);
        QVERIFY(oturum.etkinlik());   // boştan dönüş: biten oturum döner, okuma sürer
        QVERIFY(oturum.okuyor());
        t += 5000;
        QCOMPARE(oturum.etkinSure(), 105000);
        QCOMPARE(oturum.acilis(), 1000);   // açılış anı kitap açıkken değişmez
        // Boşaltma boştalığı fark edince de süre son etkinlikte kalır.
        const qint64 son = t;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = son + 11 * 60000;
        QVERIFY(oturum.bosalt());
        QVERIFY(!oturum.okuyor());
        QCOMPARE(oturum.etkinSure(), 105000);
        QCOMPARE(oturum.etkinlik(), std::nullopt);   // Bosta → okuma yeniden başlar
        QVERIFY(oturum.okuyor());
        t += 2000;
        QCOMPARE(oturum.etkinSure(), 107000);
        QCOMPARE(oturum.kapat(), std::nullopt);   // 2 sn: yazılmaz
        QVERIFY(!oturum.okuyor());
        QCOMPARE(oturum.etkinSure(), 0);
        // Yeni kitap: süre ve açılış sıfırdan.
        QCOMPARE(oturum.ac(LEMALAR), std::nullopt);
        QCOMPARE(oturum.acilis(), t);
        QCOMPARE(oturum.etkinSure(), 0);
    }

    void duraklat_devam_ayni_sureyi_iki_kez_saymaz()
    {
        qint64 t = 0;
        OkumaOturumu oturum([&] { return t; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.duraklat(), std::optional(Oturum{SOZLER, 0, 60000}));
        t = 65000;
        QCOMPARE(oturum.duraklat(), std::nullopt);
        QCOMPARE(oturum.bosalt(), std::nullopt);
        QCOMPARE(oturum.etkinlik(), std::nullopt);   // pencere pasifken yok sayılır
        t = 70000;
        oturum.devam();
        oturum.devam();   // ikinci devam başlangıcı kaydırmaz
        t = 100000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 70000, 100000}));
        // Duraklatılmışken kapat: yazılacak süre yok.
        t = 0;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 10000;
        QCOMPARE(oturum.duraklat(), std::optional(Oturum{SOZLER, 0, 10000}));
        t = 50000;
        QCOMPARE(oturum.kapat(), std::nullopt);
    }

    void bes_dakikada_bosaltilir()
    {
        qint64 t = 0;
        OkumaOturumu oturum([&] { return t; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        for (t = 60000; t < OkumaOturumu::BOSALTMA_MS; t += 60000)
            QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = OkumaOturumu::BOSALTMA_MS;
        QCOMPARE(oturum.bosalt(), std::optional(Oturum{SOZLER, 0, 300000}));
        t = 2 * OkumaOturumu::BOSALTMA_MS;
        QCOMPARE(oturum.bosalt(), std::optional(Oturum{SOZLER, 300000, 600000}));
        t = 620000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 600000, 620000}));
    }

    void bosaltmadan_sonra_bosta_negatif_aralik_yazilmaz()
    {
        // Boşaltma başlangıcı son etkinliğin ötesine çeker; ardından 10 dk boşta kalınca oturum son etkinlikte
        // biter: son - bas < 0. Hiçbir çağrı bu negatif aralığı oturum olarak döndürmemeli.
        qint64 t = 0;
        OkumaOturumu oturum([&] { return t; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = OkumaOturumu::BOSALTMA_MS;
        QCOMPARE(oturum.bosalt(), std::optional(Oturum{SOZLER, 0, OkumaOturumu::BOSALTMA_MS}));
        t = 60000 + OkumaOturumu::BOSTA_MS + 1;
        QCOMPARE(oturum.etkinlik(), std::nullopt);   // biten oturum negatif: yok; yenisi şimdi başlar
        t += 10000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 60000 + OkumaOturumu::BOSTA_MS + 1,
                                                      60000 + OkumaOturumu::BOSTA_MS + 10001}));

        for (int yol = 0; yol < 2; ++yol) {   // aynı durum kapat ve bosalt ile
            t = 0;
            QCOMPARE(oturum.ac(SOZLER), std::nullopt);
            t = 60000;
            QCOMPARE(oturum.etkinlik(), std::nullopt);
            t = OkumaOturumu::BOSALTMA_MS;
            QVERIFY(oturum.bosalt());
            t = 60000 + OkumaOturumu::BOSTA_MS + 1;
            QCOMPARE(yol == 0 ? oturum.kapat() : oturum.bosalt(), std::nullopt);
            QCOMPARE(oturum.kapat(), std::nullopt);
        }
    }

    void acik_oturumdayken_ac_onceki_oturumu_dondurur()
    {
        qint64 t = 0;
        OkumaOturumu oturum([&] { return t; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.ac(LEMALAR), std::optional(Oturum{SOZLER, 0, 60000}));
        QCOMPARE(oturum.kitap(), LEMALAR);
        t = 62000;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);   // kısa önceki oturum: yazılacak bir şey yok
        t = 70000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 62000, 70000}));
    }

    // ---- OkumaOturumu bölümleri (C4; okuyucu yeni bölümü etkinlik()'ten önce yazar) ----

    void bosta_biten_oturumun_son_bolumu_son_etkinlikteki()
    {
        qint64 t = 0;
        int b = 1;
        OkumaOturumu oturum([&] { return t; }, [&] { return b; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        b = 2;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        // 10 dk'dan uzun boşluktan sonra 5. bölüme çevirme: biten oturum 2. bölümde (son etkinlik) biter, yeni oturum
        // 5. bölümde başlar.
        t = 60000 + OkumaOturumu::BOSTA_MS + 1;
        b = 5;
        QCOMPARE(oturum.etkinlik(), std::optional(Oturum{SOZLER, 0, 60000, 1, 2}));
        const qint64 yeni = t;
        t += 30000;
        b = 6;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, yeni, yeni + 30000, 5, 6}));

        // Boşta kesilen kapat, duraklat ve bosalt da son etkinliğin bölümüyle biter.
        for (int yol = 0; yol < 3; ++yol) {
            t = 0;
            b = 1;
            QCOMPARE(oturum.ac(SOZLER), std::nullopt);
            t = 60000;
            b = 3;
            QCOMPARE(oturum.etkinlik(), std::nullopt);
            t = 60000 + 11 * 60000;
            b = 7;
            const auto biten = yol == 0 ? oturum.kapat() : yol == 1 ? oturum.duraklat() : oturum.bosalt();
            QCOMPARE(biten, std::optional(Oturum{SOZLER, 0, 60000, 1, 3}));
            QCOMPARE(oturum.kapat(), std::nullopt);
        }

        // Boştan devam ve etkinlik yeni aralığı o anki bölümde başlatır.
        t = 0;
        b = 1;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 11 * 60000;
        QCOMPARE(oturum.bosalt(), std::nullopt);   // hiç etkinlik yok: boşta, yazılacak süre yok
        b = 4;
        const qint64 donus = t;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t += 20000;
        b = 5;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, donus, donus + 20000, 4, 5}));
    }

    void bolum_bilindi_baslangici_doldurur()
    {
        qint64 t = 0;
        int b = -1;
        OkumaOturumu oturum([&] { return t; }, [&] { return b; });
        oturum.bolumBilindi();   // kapalı: hiçbir şey olmaz
        QVERIFY(!oturum.acik());
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);   // açılış eşzamansız: bölüm henüz bilinmiyor
        b = 2;
        oturum.bolumBilindi();
        b = 3;
        oturum.bolumBilindi();   // başlangıç artık biliniyor: değişmez
        QVERIFY(oturum.okuyor());
        t = 60000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 0, 60000, 2, 3}));

        // Son etkinlik bölümü de dolar: bölüm bilinmezken gelen etkinlikten sonra boşta kalan oturum bilinen bölümde
        // biter; bolumBilindi süreye ve son etkinliğe dokunmaz (oturum 90 000'de değil, 60 000'de biter).
        t = 0;
        b = -1;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 90000;
        b = 2;
        oturum.bolumBilindi();
        t = 90000 + 11 * 60000;
        b = 4;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 0, 60000, 2, 2}));

        // Okuyucu her inişte çağırır (Görev 1b, K1): ikisi de biliniyorken hiçbiri değişmez. Boşta kalan oturum son
        // etkinliğin bölümünde (3) biter, sonradan inilen bölümde (7) değil.
        t = 0;
        b = 1;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        b = 3;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        b = 7;
        oturum.bolumBilindi();
        t = 60000 + 11 * 60000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 0, 60000, 1, 3}));
    }

    void ilk_eylemi_bolum_gecisi_olan_acilis()
    {
        qint64 t = 0;
        int b = -1;
        OkumaOturumu oturum([&] { return t; }, [&] { return b; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);   // kapanış bölümü −1 yapmıştı; açılış eşzamansız
        b = 2;
        oturum.bolumBilindi();   // ilk gösterim (indir, kullanici=false)
        t = 30000;
        b = 3;   // kullanıcının ilk çevirmesi: indir() bölümü etkinlik()'ten önce yazar
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 60000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 0, 60000, 2, 3}));
    }

    void kaydetmeyenden_donus_baslangici_yeniler()
    {
        qint64 t = 0;
        int b = 1;
        OkumaOturumu oturum([&] { return t; }, [&] { return b; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 60000;
        b = 4;   // kaydetmeyen kipte okunan bölümler
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 90000;
        oturum.atla();   // kaydetmeye dönüş: aralık ve başlangıç bölümü şimdiden
        t = 120000;
        b = 6;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        t = 150000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 90000, 150000, 4, 6}));

        // Bilinmeyen başlangıç bölümü de atla()'da o anki bölüm olur (−1 olabilir: sonra bolumBilindi doldurur).
        t = 0;
        b = 1;
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = 10000;
        b = -1;
        oturum.atla();
        b = 3;
        oturum.bolumBilindi();
        t = 40000;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, 10000, 40000, 3, 3}));
    }

    void bosalt_duraklat_kapat_bilinmeyen_baslangici_doldurur()
    {
        for (int yol = 0; yol < 3; ++yol) {
            qint64 t = 0;
            int b = -1;
            OkumaOturumu oturum([&] { return t; }, [&] { return b; });
            QCOMPARE(oturum.ac(SOZLER), std::nullopt);   // bolumBilindi hiç gelmedi
            t = 60000;
            b = 2;
            const auto o = yol == 0 ? oturum.bosalt() : yol == 1 ? oturum.duraklat() : oturum.kapat();
            QCOMPARE(o, std::optional(Oturum{SOZLER, 0, 60000, 2, 2}));
        }

        // Boşaltmadan sonra başlangıç sona çekilir; bölüm de o anki bölüm olur.
        qint64 t = 0;
        int b = 1;
        OkumaOturumu oturum([&] { return t; }, [&] { return b; });
        QCOMPARE(oturum.ac(SOZLER), std::nullopt);
        t = OkumaOturumu::BOSALTMA_MS;
        b = 3;
        QCOMPARE(oturum.etkinlik(), std::nullopt);
        QCOMPARE(oturum.bosalt(), std::optional(Oturum{SOZLER, 0, OkumaOturumu::BOSALTMA_MS, 1, 3}));
        t += 60000;
        b = 4;
        QCOMPARE(oturum.duraklat(), std::optional(Oturum{SOZLER, OkumaOturumu::BOSALTMA_MS, OkumaOturumu::BOSALTMA_MS + 60000, 3, 4}));
        // Devam yeni aralığı o anki bölümde başlatır.
        t += 60000;
        b = 5;
        oturum.devam();
        const qint64 devam = t;
        t += 60000;
        b = 7;
        QCOMPARE(oturum.kapat(), std::optional(Oturum{SOZLER, devam, devam + 60000, 5, 7}));
    }

    void bolum_islevi_yoksa_hep_eksi_bir()
    {
        for (int yol = 0; yol < 2; ++yol) {
            qint64 t = 0;
            OkumaOturumu oturum = yol == 0 ? OkumaOturumu([&] { return t; })
                                           : OkumaOturumu([&] { return t; }, std::function<int()>());
            QCOMPARE(oturum.ac(SOZLER), std::nullopt);
            oturum.bolumBilindi();
            t = OkumaOturumu::BOSALTMA_MS;
            QCOMPARE(oturum.etkinlik(), std::nullopt);
            const auto bosaltilan = oturum.bosalt();
            QVERIFY(bosaltilan);
            QCOMPARE(bosaltilan->basBolum, -1);
            QCOMPARE(bosaltilan->sonBolum, -1);
            t += 60000;
            oturum.atla();
            t += 60000;
            const auto kapanan = oturum.kapat();
            QVERIFY(kapanan);
            QCOMPARE(kapanan->basBolum, -1);
            QCOMPARE(kapanan->sonBolum, -1);
        }
    }

    void oturum_esitligi_bolumleri_kapsar()
    {
        const Oturum o{SOZLER, 0, 60000, 2, 3};
        QCOMPARE(o, (Oturum{SOZLER, 0, 60000, 2, 3}));
        QVERIFY(o != (Oturum{SOZLER, 0, 60000, 1, 3}));
        QVERIFY(o != (Oturum{SOZLER, 0, 60000, 2, 4}));
        QVERIFY(o != (Oturum{SOZLER, 0, 60000}));
        const Oturum v{SOZLER, 0, 60000};
        QCOMPARE(v.basBolum, -1);
        QCOMPARE(v.sonBolum, -1);
    }

    // ---- vekil ----

    void vekil_uzerinden_yazilir()
    {
        QTemporaryDir veri;
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        QSignalSpy yenilendi(vekil, &VeriVekili::kitapDurumlariYenilendi);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        QTRY_COMPARE_WITH_TIMEOUT(yenilendi.count(), 1, 5000);
        QVERIFY(vekil->kitapDurumlari().isEmpty());

        QSignalSpy degisti(vekil, &VeriVekili::kitapDurumuDegisti);
        vekil->konumYaz(SOZLER, KONUM, 0.25);
        QVERIFY(degisti.wait(5000));
        QCOMPARE(degisti.first().first().toString(), SOZLER);
        const KitapDurumu d = vekil->kitapDurumlari().value(SOZLER);
        QCOMPARE(d.kimlik, SOZLER);
        QCOMPARE(d.konumJson, KONUM);
        QCOMPARE(d.ilerleme, 0.25);
        QVERIFY(d.rafta);
        QVERIFY(d.sonOkuma > 0);

        const qint64 t0 = yerel("2026-12-02T10:00:00");
        vekil->oturumYaz(SOZLER, t0, t0 + 60000, 2, 4);
        // Okuyucunun varsayılan bağlantısı da bölümleri aynı sırayla iletir.
        OkuyucuBaglantilari::varsayilan().oturumYaz(LEMALAR, t0, t0 + 60000, 5, 3);
        const QString kurulum = vekil->kurulumKimligi();
        vekil->durdur();   // kuyruktaki oturum yazımı kapanıştan önce işlenir
        QVERIFY(vekil->kitapDurumlari().isEmpty());
        {
            Depo depo(veri.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            const auto k = depo.kayit(u"okuma_kaydi"_s, SOZLER + u":2026-12-02:"_s + kurulum);
            QVERIFY(k && k->doc);
            QCOMPARE(k->doc->value(u"duration"_s).toInteger(), 60000);
            QCOMPARE(k->doc->value(u"startChapter"_s).toInt(-1), 2);
            QCOMPARE(k->doc->value(u"endChapter"_s).toInt(-1), 4);
            const auto l = depo.kayit(u"okuma_kaydi"_s, LEMALAR + u":2026-12-02:"_s + kurulum);
            QVERIFY(l && l->doc);
            QCOMPARE(l->doc->value(u"startChapter"_s).toInt(-1), 5);
            QCOMPARE(l->doc->value(u"endChapter"_s).toInt(-1), 3);
            QVERIFY(depo.durum(u"hlc.son"_s).has_value());
        }

        // Yeniden açılınca önbellek depodan dolar.
        QSignalSpy ikinci(vekil, &VeriVekili::kitapDurumlariYenilendi);
        vekil->baslat(veri.path());
        QTRY_COMPARE_WITH_TIMEOUT(ikinci.count(), 1, 5000);
        QCOMPARE(vekil->kitapDurumlari().value(SOZLER).konumJson, KONUM);
        vekil->durdur();
    }
};

int main(int argc, char** argv)
{
    qputenv("TZ", "Europe/Istanbul");
    tzset();
    QCoreApplication uygulama(argc, argv);
    TstOkumaKaydi t;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&t, argc, argv);
}

#include "tst_okuma_kaydi.moc"
