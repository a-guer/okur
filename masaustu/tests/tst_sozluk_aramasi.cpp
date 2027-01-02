// Sözlükte elle arama (SozlukAramasi): bekleme, eski cevap, yok ile hata ayrımı, ağ izni; istemcinin sorgusu ve beklenen biçim.

#include <QtTest>

#include <QMutex>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTemporaryDir>

#include <atomic>
#include <memory>

#include "arayuz/Ayarlar.h"
#include "arayuz/SozlukAramasi.h"
#include "arayuz/SozlukVekili.h"
#include "cekirdek/sozluk/SozlukIstemci.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "yardimci/SahteHttpSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

using Yanit = SahteHttpSunucusu::Yanit;
using Istek = SahteHttpSunucusu::Istek;

const QByteArray SEFKAT = R"([{"kaynak":"tdv","id":"ornek","baslik":"ÖRNEK"},{"kaynak":"kubbealti","id":"102","baslik":"ÖRNEKLİ"}])";

struct Ortam {
    std::atomic<int> durum{200}, gecikme{0};
    QMutex kilit;
    QByteArray cevap = SEFKAT;
    SahteHttpSunucusu sunucu{[this](const Istek& i) {
        if (i.yol == "/v1/saglik")
            return Yanit{200, R"({"kayitsiz":true})"};
        QMutexLocker k(&kilit);
        Yanit y{durum.load(), cevap};
        y.gecikmeMs = i.yol.endsWith("=yava") ? 600 : gecikme.load();
        return y;
    }};
    QTemporaryDir dizin;
    SozlukVekili& vekil = *SozlukVekili::ornek();

    Ortam()
    {
        Ayarlar::ornek()->sozlukKapaliAyarla(false);
        vekil.adresAyarla([this] { return sunucu.adres(); });
        vekil.baslat(dizin.path());
    }
    ~Ortam()
    {
        vekil.durdur();
        vekil.adresAyarla({});
        Ayarlar::ornek()->sozlukKapaliAyarla(false);
    }
    void cevapAyarla(const QByteArray& c)
    {
        QMutexLocker k(&kilit);
        cevap = c;
    }
    QList<QByteArray> sorular() const
    {
        QList<QByteArray> l;
        for (const Istek& i : sunucu.istekler())
            if (i.yol.startsWith("/v1/oneri"))
                l << i.yol;
        return l;
    }
};

} // namespace

class TstSozlukAramasi : public QObject {
    Q_OBJECT

private slots:
    void json()
    {
        const QList<Oneri> l = sozluk_json::oneriler(SEFKAT);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l.first().kaynak, u"tdv"_s);
        QCOMPARE(l.first().id, u"ornek"_s);
        QCOMPARE(l.last().baslik, u"ÖRNEKLİ"_s);
        QVERIFY(sozluk_json::oneriler("[]").isEmpty());
        // Bilinmeyen sözlük ve eksik öğe atlanır.
        QCOMPARE(sozluk_json::oneriler(R"([{"kaynak":"baska","id":"1","baslik":"A"},{"kaynak":"tdv","baslik":"A"},3,{"kaynak":"tdv","id":"b","baslik":"B"}])").size(), 1);
        QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::oneriler("{}"));
    }

    // Sorgu doğru kaçırılır; dizi beklenen uçta nesne, nesne beklenen uçta dizi hatadır.
    void istemci_sorgusu()
    {
        QMutex kilit;
        QByteArray cevap = "[]";
        SahteHttpSunucusu s([&](const Istek&) { QMutexLocker k(&kilit); return Yanit{200, cevap}; });
        SozlukIstemci i([&] { return s.adres(); });
        std::optional<CevapTuru> tur;
        const auto sor = [&](auto cagri) {
            tur.reset();
            cagri([&](CevapTuru t, const QByteArray&) { tur = t; });
            return QTest::qWaitFor([&] { return tur.has_value(); }, 5000) ? *tur : CevapTuru::Yok;
        };
        const auto oneri = [&](auto geri) { i.oneri(u"a+b&c=d ş"_s, geri); };
        const auto madde = [&](auto geri) { i.kubbealtiMadde(u"1"_s, geri); };
        QCOMPARE(sor(oneri), CevapTuru::Tamam);
        QCOMPARE(s.istekler().last().yol, QByteArray("/v1/oneri?q=a%2Bb%26c%3Dd%20%C5%9F"));
        QCOMPARE(s.istekler().last().yontem, QByteArray("GET"));
        QCOMPARE(sor(madde), CevapTuru::Ulasilamadi);
        {
            QMutexLocker k(&kilit);
            cevap = "{}";
        }
        QCOMPARE(sor(oneri), CevapTuru::Ulasilamadi);
        QCOMPARE(sor(madde), CevapTuru::Tamam);
        {
            QMutexLocker k(&kilit);
            cevap = "<html></html>";
        }
        QCOMPARE(sor(oneri), CevapTuru::Ulasilamadi);
    }

    void bekler_ve_bir_kez_sorar()
    {
        Ortam o;
        SozlukAramasi a(&o.vekil);
        QCOMPARE(a.durum(), u"bos"_s);
        a.setMetin(u"ö"_s);
        QCOMPARE(a.durum(), u"bos"_s);   // en az iki harf
        a.setMetin(u"ör"_s);
        QCOMPARE(a.durum(), u"araniyor"_s);
        QCOMPARE(a.ileti(), u"Aranıyor…"_s);
        QTest::qWait(100);
        a.setMetin(u"örn"_s);
        QTest::qWait(100);
        a.setMetin(u"örnek "_s);
        QTest::qWait(100);
        QVERIFY(o.sorular().isEmpty());
        QTRY_COMPARE(a.durum(), u"hazir"_s);
        QCOMPARE(o.sorular(), (QList<QByteArray>{"/v1/oneri?q=%C3%B6rnek"}));
        QCOMPARE(a.ileti(), QString());
        QCOMPARE(a.sonuclar().size(), 2);
        QCOMPARE(a.sonuclar().first().toMap(), (QVariantMap{{u"site"_s, u"tdv"_s}, {u"id"_s, u"ornek"_s}, {u"baslik"_s, u"ÖRNEK"_s}}));
        a.setMetin(u"örnek"_s);   // yalnız sondaki boşluk gitti: aynı arama
        QCOMPARE(a.durum(), u"hazir"_s);
        // Yeni harf: öncekiler durur; kutu boşalınca silinir.
        a.setMetin(u"örnekl"_s);
        QCOMPARE(a.durum(), u"araniyor"_s);
        QCOMPARE(a.sonuclar().size(), 2);
        a.setMetin({});
        QCOMPARE(a.durum(), u"bos"_s);
        QVERIFY(a.sonuclar().isEmpty());
        QTest::qWait(400);
        QCOMPARE(o.sorular().size(), 1);
        // Sunucunun almadığı uzunluk gönderilmez: sınıra kadarı sorulur, öyle başlayan bulunsa da bu uzunlukta başlık yoktur.
        a.setMetin(QString(65, u'a'));
        QTRY_COMPARE(a.durum(), u"yok"_s);
        QVERIFY(a.sonuclar().isEmpty());
        QCOMPARE(o.sorular().size(), 2);
        QCOMPARE(o.sorular().last(), "/v1/oneri?q=" + QByteArray(64, 'a'));
    }

    // Uzun yazıda da "madde yok" yalnız sunucu cevap verince denir.
    void uzun_yazida_iletiler()
    {
        Ortam o;
        SozlukAramasi a(&o.vekil);
        o.durum = 503;
        a.setMetin(QString(80, u'a'));
        QTRY_COMPARE(a.durum(), u"hata"_s);
        QCOMPARE(a.ileti(), u"Sözlüğe ulaşılamadı."_s);
        o.durum = 200;
        a.yenidenDene();
        QTRY_COMPARE(a.durum(), u"yok"_s);
        const qsizetype n = o.sorular().size();
        Ayarlar::ornek()->sozlukKapaliAyarla(true);
        a.setMetin(QString(90, u'a'));
        QTRY_COMPARE(a.durum(), u"hata"_s);
        QCOMPARE(a.ileti(), u"Sözlük kapalı: yazdığın harfler sözlük sunucusuna gönderilmiyor."_s);
        QCOMPARE(o.sorular().size(), n);
    }

    void eski_cevap_atilir()
    {
        Ortam o;
        SozlukAramasi a(&o.vekil);
        a.setMetin(u"yava"_s);   // 600 ms sonra cevaplanır
        QTRY_COMPARE(o.sorular().size(), 1);
        o.cevapAyarla(R"([{"kaynak":"tdv","id":"yeni","baslik":"YENİ"}])");
        a.setMetin(u"yeni"_s);
        QTRY_COMPARE(a.durum(), u"hazir"_s);
        QCOMPARE(a.sonuclar().size(), 1);
        QTest::qWait(700);
        QCOMPARE(a.sonuclar().first().toMap().value(u"id"_s).toString(), u"yeni"_s);
        // Boşaltılan kutuya da düşmez.
        a.setMetin(u"yava"_s);
        QTRY_COMPARE(o.sorular().size(), 3);
        a.setMetin({});
        QTest::qWait(800);
        QCOMPARE(a.durum(), u"bos"_s);
        QVERIFY(a.sonuclar().isEmpty());
    }

    void yok_hata_degildir()
    {
        Ortam o;
        SozlukAramasi a(&o.vekil);
        o.cevapAyarla("[]");
        a.setMetin(u"zzz"_s);
        QTRY_COMPARE(a.durum(), u"yok"_s);
        QCOMPARE(a.ileti(), u"Sözlükte bu harflerle başlayan madde yok."_s);
        for (const int durum : {503, 404}) {   // sunucuda uç yoksa da "madde yok" denmez
            o.durum = durum;
            a.setMetin(u"zz%1"_s.arg(durum));
            QTRY_COMPARE(a.durum(), u"hata"_s);
            QCOMPARE(a.ileti(), u"Sözlüğe ulaşılamadı."_s);
            QVERIFY(!a.kapali());
        }
        o.durum = 200;
        o.cevapAyarla(SEFKAT);
        a.yenidenDene();
        QCOMPARE(a.durum(), u"araniyor"_s);
        QTRY_COMPARE(a.durum(), u"hazir"_s);
    }

    void sozluk_kapaliyken_gitmez()
    {
        Ortam o;
        SozlukAramasi a(&o.vekil);
        Ayarlar::ornek()->sozlukKapaliAyarla(true);
        a.setMetin(u"örnek"_s);
        QTRY_COMPARE(a.durum(), u"hata"_s);
        QVERIFY(a.kapali());
        QCOMPARE(a.ileti(), u"Sözlük kapalı: yazdığın harfler sözlük sunucusuna gönderilmiyor."_s);
        QVERIFY(o.sunucu.istekler().isEmpty());
        o.vekil.sozluguAc();   // kendiliğinden aranır
        QTRY_COMPARE(a.durum(), u"hazir"_s);
        QCOMPARE(o.sorular().size(), 1);
    }

    // Okur Sunum: kayıtsız kipte de (sunucu onu biliyorsa) aranır.
    void kayitsiz_kipte()
    {
        Ortam o;
        o.vekil.kayitsizBaslat();
        SozlukAramasi a(&o.vekil);
        a.setMetin(u"örnek"_s);
        QTRY_COMPARE(a.durum(), u"hazir"_s);
        QCOMPARE(o.sorular().size(), 1);
    }

    // Kayıtsız kipte başarısız istek desteği düşürür, sağlık geri getirir: uzun soru yazılıyken bu, aramayı baştan başlatmaz.
    void kayitsiz_kipte_kismi_ariza()
    {
        SahteHttpSunucusu s([](const Istek& i) {
            if (i.yol == "/v1/saglik")
                return Yanit{200, R"({"durum":"tamam","kayitsiz":true,"tdv_sor":true,"tdv_sor_genel":true})"};
            return Yanit{503, "{}"};
        });
        Ortam o;
        o.vekil.adresAyarla([&] { return s.adres(); });
        o.vekil.kayitsizBaslat();
        QQmlEngine motor;
        QQmlComponent bilesen(&motor);
        bilesen.loadFromModule("KelamOkur", "SozlukAramaKutusu");
        const std::unique_ptr<QObject> kutu(bilesen.create());
        QVERIFY2(kutu, qPrintable(bilesen.errorString()));
        QObject* alan = kutu->property("contentItem").value<QQuickItem*>()->findChild<QObject*>(u"sozlukAramaAlani"_s);
        QVERIFY(alan);
        o.vekil.tdvSorVarMi(true);
        QTRY_VERIFY(o.vekil.tdvSorGenelVar());
        alan->setProperty("metin", QString(80, u'a'));
        QVERIFY(QMetaObject::invokeMethod(kutu.get(), "sor"));
        QTRY_COMPARE(kutu->property("soruDurumu").toString(), u"hata"_s);
        QTest::qWait(1000);   // en çok bir arama ve yoklaması
        const qsizetype n = s.istekler().size();
        QTest::qWait(1500);
        QCOMPARE(s.istekler().size(), n);
        QCOMPARE(kutu->property("soruDurumu").toString(), u"hata"_s);
    }
};

QTEST_MAIN(TstSozlukAramasi)
#include "tst_sozluk_aramasi.moc"
