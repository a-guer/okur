// İşaretlerin veri iş parçacığı uçları ve GUI'nin iyimser önbelleği (okuma araçları Task 4). Gerçek VeriVekili
// (geçici dizinde, "kelam-veri" iş parçacığı) + SahteEsitlemeSunucusu; IsaretVekili GUI iş parçacığında. Desen
// sözlükteki tst_sozluk_vekili ile aynı.

#include <QtTest>

#include <QDateTime>
#include <QJsonObject>
#include <QSemaphore>
#include <QTemporaryDir>

#include <atomic>

#include "arayuz/IsaretVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

const QString TELEFON = u"7e1e5c0ffee00000000000000000000a"_s;
const QString KITAP = u"herkul:risale:sozler"_s;
const QString BASKA_KITAP = u"herkul:risale:mektubat"_s;
const int BOLUM = 2;
const QString METIN = u"Bismillah her hayrın başıdır. Biz dahi başta ona başlarız. Bil ey nefsim, şu mübarek kelime."_s;

qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }

QJsonObject telefonNotu(const QString& kitap, int bas, int son, const QString& notMetni)
{
    const auto [basKonum, sonKonum] = vurguKonumlari(METIN, bas, son, METIN.mid(bas, son - bas), QString());
    return QJsonObject{{u"bookId"_s, kitap},
                       {u"chapterIndex"_s, BOLUM},
                       {u"startPosition"_s, bas},
                       {u"endPosition"_s, son},
                       {u"startLocatorJson"_s, basKonum},
                       {u"endLocatorJson"_s, sonKonum},
                       {u"selectedText"_s, METIN.mid(bas, son - bas)},
                       {u"note"_s, notMetni},
                       {u"color"_s, NOT_RENGI},
                       {u"type"_s, TUR_VURGU},
                       {u"createdAt"_s, simdi()}};
}

YerImi yerImi(int ofset)
{
    YerImi y;
    y.anahtar = yeniAnahtar();
    y.kitap = KITAP;
    y.bolum = BOLUM;
    y.konum = YerImi::karakterKonumu(ofset);
    y.baslik = u"s. 12"_s;
    y.olusturma = y.guncelleme = simdi();
    return y;
}

struct Ortam {
    QTemporaryDir dizin;
    SahteEsitlemeSunucusu sunucu{[] { return simdi(); }};
    VeriVekili* veri = VeriVekili::ornek();
    IsaretVekili* isaret = IsaretVekili::ornek();
    int anlikGoruntu = 0;   // VeriVekili'den gelen işaret anlık görüntüsü sayısı
    QMetaObject::Connection baglanti;

    Ortam()
    {
        baglanti = QObject::connect(veri, &VeriVekili::isaretOzeti, veri, [this] { ++anlikGoruntu; });
    }
    bool baslat()
    {
        veri->sunucuFabrikasiAyarla([this](const QUrl&, const QString& t) { return sunucu.istemci(t); });
        veri->baslat(dizin.path());
        return QTest::qWaitFor([this] { return veri->hazir() && anlikGoruntu > 0; }, 10000);
    }
    bool esitlemeAc(const QString& hesap = u"u1"_s)
    {
        veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, hesap);
        veri->onayVer();
        return QTest::qWaitFor([this] { return veri->esitlemeDurumu().value(u"acik"_s).toBool(); }, 5000);
    }
    bool yerlesti()
    {
        return QTest::qWaitFor([this] {
            return isaret->bekleyenYazimSayisi() == 0 && isaret->ozet().sonYazim == isaret->yazimSayaci();
        }, 10000);
    }
    // Görünen işaretlerin üstünde [bas, son) vurgusu (okuyucunun yapacağı gibi: planlayıcı + planiHazirla).
    IsaretPlani vurgu(int bas, int son)
    {
        IsaretPlani p = araligiDegistir(isaret->kitapIsaretleri(KITAP), METIN, KITAP, BOLUM, bas, son, TUR_VURGU,
                                        renkBasvurusu(0, TUR_VURGU), simdi());
        planiHazirla(p, METIN, BOLUM, simdi());
        return p;
    }
    ~Ortam()
    {
        QObject::disconnect(baglanti);
        veri->durdur();
        veri->sunucuFabrikasiAyarla({});
    }
};

} // namespace

class TstIsaretVekili : public QObject {
    Q_OBJECT

private slots:
    void tekil_ayni_ornek()
    {
        QCOMPARE(IsaretVekili::create(nullptr, nullptr), IsaretVekili::ornek());
    }

    // Hazır olunca depodaki işaretler anlık görüntü olarak gelir (GUI SQLite'a dokunmaz).
    void ozet_hazir_olunca_gelir()
    {
        Ortam o;
        {
            Depo depo(o.dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            const QString hlc = Hlc::bicim(1'764'600'000'000, 0, TELEFON);
            QVERIFY(depo.islem([&] {
                depo.birlesikYaz(isaret_ns::NOT, u"n1"_s, telefonNotu(KITAP, 10, 20, u"not"_s), hlc, 1);
                depo.birlesikYaz(isaret_ns::YER_IMI, u"y1"_s, yerImi(30).belge(), hlc, 2);
            }));
        }
        QSignalSpy degisti(o.isaret, &IsaretVekili::ozetDegisti);
        QVERIFY(o.baslat());
        QVERIFY(degisti.size() >= 1);
        const QList<Isaret> l = o.isaret->kitapIsaretleri(KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().anahtar, u"n1"_s);
        QCOMPARE(l.first().notMetni, u"not"_s);
        QCOMPARE(o.isaret->kitapYerImleri(KITAP).size(), 1);
        QCOMPARE(o.isaret->kitapYerImleri(KITAP).first().anahtar, u"y1"_s);
        QVERIFY(o.isaret->kitapIsaretleri(BASKA_KITAP).isEmpty());
    }

    // Vurgu aynı olay döngüsü turunda görünür; anlık görüntü onu aynı anahtarla getirir.
    void iyimser_vurgu_hemen_gorunur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const quint64 surum = o.isaret->surum();
        const IsaretPlani p = o.vurgu(10, 20);
        QCOMPARE(p.eklenen.size(), 1);
        o.isaret->planUygula(p);
        QVERIFY(o.isaret->surum() > surum);
        QList<Isaret> l = o.isaret->kitapIsaretleri(KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().anahtar, p.eklenen.first().anahtar);
        QCOMPARE(o.isaret->bekleyenYazimSayisi(), 1);
        QVERIFY(o.yerlesti());
        l = o.isaret->kitapIsaretleri(KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().anahtar, p.eklenen.first().anahtar);
        QCOMPARE(l.first().bas, 10);
        QCOMPARE(l.first().son, 20);
        // Boş plan no-op: sıra verilmez, özet değişmez.
        const quint64 sira = o.isaret->yazimSayaci();
        const quint64 surum2 = o.isaret->surum();
        o.isaret->planUygula(IsaretPlani{});
        QCOMPARE(o.isaret->yazimSayaci(), sira);
        QCOMPARE(o.isaret->surum(), surum2);
    }

    // Telefonun notu eşitlemeyle gelir → anlık görüntü yenilenir.
    void uzaktan_not_ozeti_yeniler()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        QSignalSpy degisti(o.isaret, &IsaretVekili::ozetDegisti);
        o.sunucu.telefonYazar(isaret_ns::NOT, u"n1"_s, telefonNotu(KITAP, 10, 20, u"telefondan"_s),
                              Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(o.isaret->kitapIsaretleri(KITAP).size(), 1, 5000);
        QVERIFY(degisti.size() >= 1);
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).first().notMetni, u"telefondan"_s);
        // Telefonun yer imi de.
        YerImi y = yerImi(40);
        o.sunucu.telefonYazar(isaret_ns::YER_IMI, y.anahtar, y.belge(), Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(o.isaret->kitapYerImleri(KITAP).size(), 1, 5000);
    }

    // Review Focus (iyimser önbellek): eşitleme döngüsü veri iş parçacığını tutarken okur iki vurgu ve bir yer imi
    // yapar → GUI'de hemen 2/1; döngü bitip gelen her anlık görüntüden sonra da 2/1 (iki kez uygulanmaz).
    void iyimser_yazim_iki_kez_uygulanmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        o.isaret->yerImiYaz([] {
            YerImi y = yerImi(0);
            y.kitap = BASKA_KITAP;
            return y;
        }());   // gönderilecek bir yerel yazım
        QVERIFY(o.yerlesti());
        QSemaphore girdi, birak;
        std::atomic<bool> engelle{true};
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (engelle.exchange(false)) {
                    girdi.release();
                    birak.acquire();
                }
            };
        });
        // Telefonun başka kitaptaki notu bu döngüde çekilir: döngü sonunda (bekleyen yazımlardan önce) anlık görüntü
        // yayılır; bekleyenler onun üstüne yeniden uygulanmalı.
        o.sunucu.telefonYazar(isaret_ns::NOT, u"telefonun"_s, telefonNotu(BASKA_KITAP, 0, 5, QString()),
                              Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"engel"_s);
        QVERIFY(girdi.tryAcquire(1, 5000));   // veri iş parçacığı gönderimde bekliyor
        const int anlik = o.anlikGoruntu;
        o.isaret->planUygula(o.vurgu(0, 9));
        o.isaret->planUygula(o.vurgu(30, 40));
        o.isaret->yerImiYaz(yerImi(50));
        QList<QPair<qsizetype, qsizetype>> gorulen;
        QObject baglam;   // bağlantı bu sınamayla biter (tekil vekil yaşamaya devam eder)
        QObject::connect(o.isaret, &IsaretVekili::ozetDegisti, &baglam, [&] {
            gorulen.append({o.isaret->kitapIsaretleri(KITAP).size(), o.isaret->kitapYerImleri(KITAP).size()});
        });
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 2);
        QCOMPARE(o.isaret->kitapYerImleri(KITAP).size(), 1);
        QTest::qWait(300);
        QCOMPARE(o.anlikGoruntu, anlik);   // veri iş parçacığı hâlâ tutuluyor
        const quint64 son = o.isaret->yazimSayaci();
        birak.release();
        QTRY_COMPARE_WITH_TIMEOUT(o.isaret->ozet().sonYazim, son, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(o.isaret->kitapIsaretleri(BASKA_KITAP).size(), 1, 5000);
        QVERIFY(o.anlikGoruntu >= anlik + 2);   // döngünün anlık görüntüsü + yazımların anlık görüntüsü
        QCOMPARE(o.isaret->bekleyenYazimSayisi(), 0);
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 2);
        QCOMPARE(o.isaret->kitapYerImleri(KITAP).size(), 1);
        QVERIFY(gorulen.size() >= 2);
        for (const auto& [isaretler, yerImleri] : std::as_const(gorulen)) {
            QCOMPARE(isaretler, 2);
            QCOMPARE(yerImleri, 1);
        }
    }

    // Silme (işaret ve yer imi) hemen görünür; anlık görüntüden sonra da yok.
    void silme_iyimser()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.isaret->planUygula(o.vurgu(10, 20));
        const YerImi y = yerImi(5);
        o.isaret->yerImiYaz(y);
        QVERIFY(o.yerlesti());
        const QList<Isaret> l = o.isaret->kitapIsaretleri(KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(o.isaret->kitapYerImleri(KITAP).size(), 1);
        IsaretPlani sil;
        sil.silinen = l;
        o.isaret->planUygula(sil);
        o.isaret->yerImiSil(y.anahtar);
        QVERIFY(o.isaret->kitapIsaretleri(KITAP).isEmpty());
        QVERIFY(o.isaret->kitapYerImleri(KITAP).isEmpty());
        QVERIFY(o.yerlesti());
        QVERIFY(o.isaret->kitapIsaretleri(KITAP).isEmpty());
        QVERIFY(o.isaret->kitapYerImleri(KITAP).isEmpty());
        // Boş anahtar: sıra verilmez.
        const quint64 sira = o.isaret->yazimSayaci();
        o.isaret->yerImiSil(QString());
        YerImi anahtarsiz = yerImi(1);
        anahtarsiz.anahtar.clear();
        o.isaret->yerImiYaz(anahtarsiz);
        QCOMPARE(o.isaret->yazimSayaci(), sira);
    }

    // Veri iş parçacığı yokken yazım düşer: çökmez, özet değişmez, sıra verilmez.
    void veri_is_parcacigi_yokken_yazim_duser()
    {
        VeriVekili::ornek()->durdur();
        IsaretVekili* v = IsaretVekili::ornek();
        const quint64 surum = v->surum();
        const quint64 sira = v->yazimSayaci();
        IsaretPlani p =
            araligiDegistir({}, METIN, KITAP, BOLUM, 10, 20, TUR_VURGU, renkBasvurusu(0, TUR_VURGU), simdi());
        planiHazirla(p, METIN, BOLUM, simdi());
        v->planUygula(p);
        v->yerImiYaz(yerImi(3));
        v->yerImiSil(u"y1"_s);
        QCOMPARE(v->surum(), surum);
        QCOMPARE(v->yazimSayaci(), sira);
        QCOMPARE(v->bekleyenYazimSayisi(), 0);
        QVERIFY(v->kitapIsaretleri(KITAP).isEmpty());
        QVERIFY(v->kitapYerImleri(KITAP).isEmpty());
    }

    // Başka hesaba bağlanınca yerel hesap verisi silinir → özet boşalır. Veri iş parçacığı durunca da.
    void hesap_degisince_ozet_bosalir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc(u"u1"_s));
        o.isaret->planUygula(o.vurgu(10, 20));
        o.isaret->yerImiYaz(yerImi(5));
        QVERIFY(o.yerlesti());
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 1);
        o.veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok2"_s, u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.isaret->kitapIsaretleri(KITAP).isEmpty(), 5000);
        QVERIFY(o.isaret->kitapYerImleri(KITAP).isEmpty());
        // Yeni hesapta yazım ve durunca boşalma.
        o.isaret->planUygula(o.vurgu(30, 40));
        QVERIFY(o.yerlesti());
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 1);
        o.veri->durdur();
        QVERIFY(o.isaret->kitapIsaretleri(KITAP).isEmpty());
        QCOMPARE(o.isaret->bekleyenYazimSayisi(), 0);
    }
};

QTEST_MAIN(TstIsaretVekili)
#include "tst_isaret_vekili.moc"
