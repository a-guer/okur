// Gruptan rafının listesi ve bu cihazdaki önbelleği (GrupKitaplari): çözümleme, gidiş-dönüş, kapak özeti, yol güvenliği.

#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "cekirdek/kitaplarim/GrupKitaplari.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString KIMLIK = u"u-0123456789abcdef0123456789abcdef"_s;

QString sha(const QByteArray& b)
{
    return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex());
}

QJsonObject oge()
{
    return {{u"kimlik"_s, KIMLIK}, {u"baslik"_s, u"Mesnevî"_s}, {u"yazar"_s, u"Mevlânâ"_s}, {u"bicim"_s, u"epub"_s},
            {u"boyut"_s, qint64(6291456)}, {u"kapak"_s, QString(64, u'a')}, {u"paylasan"_s, u"<b>Ahmet</b>"_s},
            {u"paylasma"_s, qint64(1781600000000)}, {u"bende"_s, true}, {u"benim"_s, true}};
}

bool yaz(const QString& yol, const QByteArray& veri)
{
    QFile f(yol);
    return f.open(QIODevice::WriteOnly) && f.write(veri) == veri.size();
}

} // namespace

class TstGrupKitaplari : public QObject {
    Q_OBJECT

private slots:
    void coz_tam()
    {
        const auto k = GrupKitabi::coz(oge());
        QVERIFY(k);
        QCOMPARE(k->kimlik, KIMLIK);
        QCOMPARE(k->baslik, u"Mesnevî"_s);
        QCOMPARE(k->yazar, u"Mevlânâ"_s);
        QCOMPARE(k->bicim, u"epub"_s);
        QCOMPARE(k->boyut, qint64(6291456));
        QCOMPARE(k->kapak, QString(64, u'a'));
        QCOMPARE(k->paylasan, u"<b>Ahmet</b>"_s);   // düz metin
        QCOMPARE(k->paylasma, qint64(1781600000000));
        QVERIFY(k->bende && k->benim);
        QCOMPARE(*GrupKitabi::coz(k->json()), *k);
    }

    void coz_eksik_alan()
    {
        for (const QString& zorunlu : {u"kimlik"_s, u"baslik"_s}) {
            QJsonObject o = oge();
            o.remove(zorunlu);
            QVERIFY2(!GrupKitabi::coz(o), qPrintable(zorunlu));
        }
        const auto k = GrupKitabi::coz({{u"kimlik"_s, KIMLIK}, {u"baslik"_s, u"Ad"_s}, {u"kapak"_s, QJsonValue()}});
        QVERIFY(k);
        QVERIFY(k->yazar.isEmpty() && k->paylasan.isEmpty() && k->kapak.isEmpty());
        QVERIFY(!k->bende && !k->benim);
        QCOMPARE(k->boyut, qint64(0));
        // Yanlış türler çökertmez.
        QVERIFY(GrupKitabi::coz({{u"kimlik"_s, KIMLIK}, {u"baslik"_s, u"Ad"_s}, {u"boyut"_s, u"x"_s}, {u"bende"_s, 1}}));
    }

    void kotu_kimlik_elenir()
    {
        for (const QString& kotu : {u"../x"_s, u"u-XYZ"_s, KIMLIK + u"\n"_s, u"/"_s + KIMLIK, KIMLIK + u"/../x"_s,
                                    KIMLIK.toUpper(), QString()}) {
            QJsonObject o = oge();
            o.insert(u"kimlik"_s, kotu);
            QVERIFY2(!GrupKitabi::coz(o), qPrintable(kotu));
        }
        // Kapak adı da desenle: geçersizse kapaksız sayılır, hiçbir yol kurulmaz.
        QTemporaryDir d;
        const GrupOnbellegi onbellek(d.filePath(u"veri"_s));
        for (const QString& kotu : {u"../../x"_s, QString(64, u'A'), QString(64, u'a') + u"\n"_s, QString(63, u'a')}) {
            QJsonObject o = oge();
            o.insert(u"kapak"_s, kotu);
            QCOMPARE(GrupKitabi::coz(o)->kapak, QString());
            QCOMPARE(onbellek.kapakYolu(kotu), QString());
            QVERIFY(!onbellek.kapakYaz(kotu, "x"));
        }
        QVERIFY(QDir(d.path()).isEmpty());
    }

    void onbellek_gidis_donus()
    {
        QTemporaryDir d;
        const QString kok = d.filePath(u"veri"_s);   // klasör henüz yok
        const GrupListesi liste{u"0123456789abcdef"_s, {*GrupKitabi::coz(oge())}};
        QVERIFY(GrupOnbellegi(kok).yaz(liste, u"h1"_s));
        QCOMPARE(GrupOnbellegi(kok).oku(u"h1"_s), liste);
        QCOMPARE(GrupOnbellegi(kok).oku(u"h2"_s), GrupListesi{});   // başka hesabın listesi gösterilmez
        GrupOnbellegi(kok).sil();
        QCOMPARE(GrupOnbellegi(kok).oku(u"h1"_s), GrupListesi{});
        QVERIFY(QDir(kok).isEmpty());
    }

    void bozuk_onbellek_bos()
    {
        QTemporaryDir d;
        const GrupOnbellegi onbellek(d.path());
        QCOMPARE(onbellek.oku(), GrupListesi{});   // dosya yok
        const QString yol = d.filePath(u"grup-kitaplari.json"_s);
        for (const QByteArray& ham :
             {QByteArray(), QByteArray("{\"surum\""), QByteArray("[1]"), QByteArray("{\"kitaplar\": 5}"),
              QByteArray("\x00\xff", 2), QByteArray(GrupOnbellegi::LISTE_AZAMI + 1, ' ')}) {
            QVERIFY(yaz(yol, ham));
            QCOMPARE(onbellek.oku(), GrupListesi{});
        }
        // Dosyadaki kötü öğe de elenir, sağlamı kalır; geçersiz sürüm damgası sorulmaz.
        QJsonObject kotu = oge();
        kotu.insert(u"kimlik"_s, u"../x"_s);
        QVERIFY(yaz(yol, QJsonDocument(QJsonObject{{u"surum"_s, u"../"_s}, {u"hesap"_s, QString()},
                                                   {u"kitaplar"_s, QJsonArray{kotu, oge(), 7}}}).toJson()));
        const GrupListesi l = onbellek.oku();
        QCOMPARE(l.surum, QString());
        QCOMPARE(l.kitaplar.size(), 1);
        QCOMPARE(l.kitaplar.first().kimlik, KIMLIK);
    }

    void kapak_ozeti_tutmazsa_yazilmaz()
    {
        QTemporaryDir d;
        const GrupOnbellegi onbellek(d.path());
        const QByteArray kapak = "kapak baytları";
        QVERIFY(!onbellek.kapakYaz(sha(kapak), kapak + "x"));
        QVERIFY(!onbellek.kapakVar(sha(kapak)));
        QVERIFY(QDir(d.path()).isEmpty());
        QVERIFY(onbellek.kapakYaz(sha(kapak), kapak));
        QVERIFY(onbellek.kapakVar(sha(kapak)));
        QFile f(onbellek.kapakYolu(sha(kapak)));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), kapak);

        const QByteArray buyuk(GrupOnbellegi::KAPAK_AZAMI + 1, 'b');
        QVERIFY(!onbellek.kapakYaz(sha(buyuk), buyuk));
        QVERIFY(!onbellek.kapakVar(sha(buyuk)));
    }

    void listeden_dusen_kapak_silinir()
    {
        QTemporaryDir d;
        const GrupOnbellegi onbellek(d.path());
        const QByteArray bir = "bir", iki = "iki";
        QVERIFY(onbellek.kapakYaz(sha(bir), bir));
        QVERIFY(onbellek.kapakYaz(sha(iki), iki));
        GrupKitabi k = *GrupKitabi::coz(oge());
        k.kapak = sha(iki);
        onbellek.kapaklariBuda({{}, {k}});
        QVERIFY(!onbellek.kapakVar(sha(bir)));
        QVERIFY(onbellek.kapakVar(sha(iki)));
    }

    // Kapak klasörü başka yeri gösteren bir bağsa silme yalnız bağı kaldırır.
    void silme_bagi_izlemez()
    {
        QTemporaryDir d, baska;
        QVERIFY(yaz(baska.filePath(u"dosya"_s), "x"));
        QVERIFY(QFile::link(baska.path(), d.filePath(u"grup-kapaklari"_s)));
        GrupOnbellegi(d.path()).sil();
        QVERIFY(QFile::exists(baska.filePath(u"dosya"_s)));
        QVERIFY(QDir(d.path()).isEmpty());
    }

    // server/test_kitaplik.py test_paylasan_adi ile aynı örnekler.
    void paylasim_adi_kurali()
    {
        QCOMPARE(paylasimAdi(u"  Ah\u202Emet \n Y. "_s), u"Ahmet Y."_s);
        QCOMPARE(paylasimAdi(QString(60, u'a')), QString(40, u'a'));
        QCOMPARE(paylasimAdi(u" \t\n "_s), QString());
        QCOMPARE(paylasimAdi(u"<b>A</b>"_s), u"<b>A</b>"_s);
        QCOMPARE(paylasimAdi(u"C\u0327etin"_s), u"Çetin"_s);
        QCOMPARE(paylasimAdi(QString(39, u'a') + u"😀b"_s), QString(39, u'a') + u"😀"_s);   // vekil çift bölünmez
        QCOMPARE(paylasimAdi(QString(39, u'a') + u" b"_s), QString(39, u'a'));
    }
};

QTEST_GUILESS_MAIN(TstGrupKitaplari)
#include "tst_grup_kitaplari.moc"
