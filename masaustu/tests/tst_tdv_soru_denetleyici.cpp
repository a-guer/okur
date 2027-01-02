// TDV maddesinde soru (/v1/tdv-sor): cevabın okunması, tek deneme, sağlıktaki alan, denetleyicinin durumları. Yapay zekâ yok: cevaplar
// ortak örneklerdendir (app/src/test/resources/sozluk/tdv-sor-*.json).

#include <QtTest>

#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>

#include <atomic>

#include "arayuz/Ayarlar.h"
#include "arayuz/MaddeDenetleyici.h"
#include "arayuz/SoruDenetleyici.h"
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

QByteArray fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Örnek yok: %s", qPrintable(f.fileName()));
    return f.readAll();
}

struct Ortam {
    QMutex kilit;
    QByteArray cevap = fikstur(u"tdv-sor-madde"_s), saglik = R"({"durum":"tamam","kayitsiz":true,"tdv_sor":true})";
    std::atomic<int> durum{200}, gecikme{0};
    std::atomic<bool> kopar{false};
    SahteHttpSunucusu sunucu{[this](const Istek& i) {
        QMutexLocker k(&kilit);
        if (i.yol == "/v1/saglik")
            return Yanit{200, saglik};
        if (i.yol == "/v1/tdv-sor") {
            Yanit y{durum.load(), cevap};
            y.gecikmeMs = gecikme.load();
            y.kopar = kopar.load();
            return y;
        }
        if (i.yol.startsWith("/v1/tdv/"))
            return Yanit{200, fikstur(u"tdv-soru-maddesi"_s)};
        return Yanit{404, "{}"};
    }};
    QTemporaryDir dizin;
    SozlukVekili& vekil = *SozlukVekili::ornek();

    explicit Ortam(bool kayitsiz = false)
    {
        Ayarlar::ornek()->sozlukKapaliAyarla(false);
        vekil.adresAyarla([this] { return sunucu.adres(); });
        if (kayitsiz)
            vekil.kayitsizBaslat();
        else
            vekil.baslat(dizin.path());
    }
    ~Ortam()
    {
        vekil.durdur();
        vekil.adresAyarla({});
        Ayarlar::ornek()->sozlukKapaliAyarla(false);
    }
    void ayarla(QByteArray Ortam::* alan, const QByteArray& deger)
    {
        QMutexLocker k(&kilit);
        this->*alan = deger;
    }
    QList<QJsonObject> sorular() const
    {
        QList<QJsonObject> l;
        for (const Istek& i : sunucu.istekler())
            if (i.yol == "/v1/tdv-sor")
                l << QJsonDocument::fromJson(i.govde).object();
        return l;
    }
};

// Açık maddesi yüklü denetleyici.
struct Kutu {
    MaddeDenetleyici madde;
    SoruDenetleyici soru;
    QList<QVariantMap> baska;
    int gidis = 0;
    explicit Kutu(SozlukVekili& v) : madde(&v), soru(&v)
    {
        soru.setMadde(&madde);
        QObject::connect(&soru, &SoruDenetleyici::baskaMaddeAc, &soru, [this](const QVariantMap& y) { baska << y; });
        QObject::connect(&soru, &SoruDenetleyici::yereGidilecek, &soru, [this] { ++gidis; });
    }
    bool ac(const QString& slug = u"degirmenci"_s)
    {
        madde.ac(u"tdv"_s, slug, false);
        return QTest::qWaitFor([&] { return madde.durum() == u"hazir"_s && soru.sorVar(); }, 5000);
    }
    bool sor(const QString& metin)
    {
        soru.setMetin(metin);
        soru.sor();
        return QTest::qWaitFor([&] { return soru.soruDurumu() != u"soruluyor"_s; }, 5000);
    }
    QString vurgulu() const
    {
        const QVariantMap v = soru.vurgu();
        return v.isEmpty() ? QString()
                           : madde.tdvOgeleri().at(v[u"oge"_s].toInt()).duz.sliced(v[u"bas"_s].toInt(), v[u"son"_s].toInt() - v[u"bas"_s].toInt());
    }
};

// Maddesiz soru soran kutunun denetleyicisi.
struct GenelKutu {
    SoruDenetleyici soru;
    QList<QVariantMap> baska;
    explicit GenelKutu(SozlukVekili& v) : soru(&v)
    {
        soru.setGenel(true);
        QObject::connect(&soru, &SoruDenetleyici::baskaMaddeAc, &soru, [this](const QVariantMap& y) { baska << y; });
        v.tdvSorVarMi(true);
    }
    bool sor(const QString& metin)
    {
        soru.setMetin(metin);
        soru.sor();
        return QTest::qWaitFor([&] { return soru.soruDurumu() != u"soruluyor"_s; }, 5000);
    }
};

const QByteArray GENEL = R"({"durum":"tamam","kayitsiz":true,"tdv_sor":true,"tdv_sor_genel":true})";

} // namespace

class TstTdvSoruDenetleyici : public QObject {
    Q_OBJECT
private slots:
    void cevap_okunur()
    {
        const SoruCevabi m = sozluk_json::soruCevabi(fikstur(u"tdv-sor-madde"_s));
        QCOMPARE(m.sonuc, SoruSonucu::Madde);
        QVERIFY(m.emin && !m.kelimeyle && !m.sinirDoldu);
        QCOMPARE(m.yerler.size(), 3);
        QCOMPARE(m.yerler[0].araBaslik, u"Seçimi"_s);
        QVERIFY(m.yerler[0].bolumBasligi.isEmpty());
        QCOMPARE(m.yerler[1].sira, 3);
        QCOMPARE(m.yerler[1].bolumBasligi, u"Değirmenin İşleyişi"_s);
        QCOMPARE(m.yerler[2].paragraf, 4);
        QCOMPARE(sozluk_json::soruCevabi(fikstur(u"tdv-sor-baska"_s)).sonuc, SoruSonucu::Baska);
        QCOMPARE(sozluk_json::soruCevabi(fikstur(u"tdv-sor-yok"_s)).sonuc, SoruSonucu::Yok);
        const SoruCevabi k = sozluk_json::soruCevabi(fikstur(u"tdv-sor-kelime"_s)), s = sozluk_json::soruCevabi(fikstur(u"tdv-sor-sinir"_s));
        QVERIFY(k.sonuc == SoruSonucu::Aranamadi && k.kelimeyle && !k.sinirDoldu && !k.emin);
        QVERIFY(s.sonuc == SoruSonucu::Aranamadi && s.sinirDoldu);
    }

    void bozuk_cevap_yok_sayilmaz_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::newRow("bilinmeyen durum") << QByteArray(R"({"durum":"yeni","yerler":[]})");
        QTest::newRow("durumsuz") << QByteArray("{}");
        QTest::newRow("yersiz") << QByteArray(R"({"durum":"madde","emin":true,"yerler":[]})");
        QTest::newRow("yeri eksik") << QByteArray(R"({"durum":"baska","yerler":[{"slug":"a","baslik":"A","paragraf":1},{"baslik":"B","sira":1,"paragraf":0}]})");
    }
    void bozuk_cevap_yok_sayilmaz()
    {
        QFETCH(QByteArray, json);
        QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::soruCevabi(json));
        Ortam o;
        Kutu k(o.vekil);
        QVERIFY(k.ac());
        o.ayarla(&Ortam::cevap, json);
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), u"hata"_s);
    }

    void saglik_alani()
    {
        QVERIFY(sozluk_json::tdvSorVar(R"({"tdv_sor":true})"));
        for (const QByteArray& s : {"{}"_ba, R"({"tdv_sor":false})"_ba, R"({"tdv_sor":"true"})"_ba, R"({"tdv_sor":1})"_ba, "[]"_ba, ""_ba})
            QVERIFY2(!sozluk_json::tdvSorVar(s), s);
        QVERIFY(sozluk_json::tdvSorGenelVar(R"({"tdv_sor":true,"tdv_sor_genel":true})"));
        for (const QByteArray& s : {"{}"_ba, R"({"tdv_sor":true})"_ba, R"({"tdv_sor_genel":false})"_ba, R"({"tdv_sor_genel":"true"})"_ba, "[]"_ba, ""_ba})
            QVERIFY2(!sozluk_json::tdvSorGenelVar(s), s);
    }

    // Aynı soru iki kez hak yemesin: kopan ve zaman aşımına uğrayan soru yinelenmez.
    void istek_yinelenmez()
    {
        for (const bool asili : {false, true}) {
            SahteHttpSunucusu s([&](const Istek&) {
                Yanit y;
                y.kopar = !asili;
                y.yanitsiz = asili;
                return y;
            });
            SozlukIstemci i([&] { return s.adres(); }, SozlukSureleri{5000, 200, 10000});
            std::optional<CevapTuru> tur;
            i.tdvSor(u"kim \"seçer\"?"_s, u"degirmenci"_s, [&](CevapTuru t, const QByteArray&) { tur = t; });
            QTRY_VERIFY(tur);
            QCOMPARE(*tur, CevapTuru::Ulasilamadi);
            QTest::qWait(300);
            QCOMPARE(s.istekler().size(), 1);
            const Istek x = s.istekler().first();
            QCOMPARE(x.yontem, "POST"_ba);
            QCOMPARE(x.yol, "/v1/tdv-sor"_ba);
            QCOMPARE(QJsonDocument::fromJson(x.govde).object(),
                     (QJsonObject{{u"soru"_s, u"kim \"seçer\"?"_s}, {u"slug"_s, u"degirmenci"_s}, {u"kayitsiz"_s, false}}));
        }
    }

    void sor_yalniz_sunucu_bilirse_vardir()
    {
        Ortam o;
        o.ayarla(&Ortam::saglik, R"({"durum":"tamam"})");
        Kutu k(o.vekil);
        k.madde.ac(u"tdv"_s, u"degirmenci"_s, false);
        QTRY_COMPARE(k.madde.durum(), u"hazir"_s);
        QTRY_VERIFY(!o.sunucu.istekler().isEmpty());
        QTest::qWait(200);
        QVERIFY(!k.soru.sorVar());
        k.soru.setMetin(u"kim seçer?"_s);
        QVERIFY(k.soru.soruGibi() && !k.soru.enterSorar());
        k.soru.gir();
        k.soru.sor();
        QTest::qWait(200);
        QVERIFY(o.sorular().isEmpty());
        // Sunucu yenilendi: sonraki maddede görünür.
        o.ayarla(&Ortam::saglik, R"({"tdv_sor":true})");
        QVERIFY(k.ac(u"baska"_s));
    }

    void cevap_bu_maddede()
    {
        Ortam o;
        Kutu k(o.vekil);
        QVERIFY(k.ac());
        k.soru.setMetin(u"  değirmenci nasıl seçilir?  "_s);
        QVERIFY(k.soru.enterSorar());
        QVERIFY(o.sorular().isEmpty());   // yazmakla sorulmaz
        const int once = k.gidis;
        k.soru.gir();
        QCOMPARE(k.soru.soruDurumu(), u"soruluyor"_s);
        QCOMPARE(k.soru.ileti(), u"Aranıyor…"_s);
        QVERIFY(!k.soru.enterSorar());
        QTRY_COMPARE(k.soru.soruDurumu(), u"madde"_s);
        QCOMPARE(o.sorular().size(), 1);
        QCOMPARE(o.sorular().first()[u"soru"_s].toString(), u"değirmenci nasıl seçilir?"_s);
        QCOMPARE(o.sorular().first()[u"slug"_s].toString(), u"degirmenci"_s);
        QCOMPARE(k.soru.ileti(), u"Cevap bu bölümde"_s);
        QCOMPARE(k.soru.yerSayaci(), u"1 / 3"_s);
        QCOMPARE(k.gidis, once + 1);
        QVERIFY(k.vurgulu().startsWith(u"Değirmenci, köyün yaşlıları"_s) && k.vurgulu().endsWith(u"denenmez."_s));
        k.soru.gir();   // Enter aynı soruyu yeniden sormaz, sonraki yere gider
        QCOMPARE(k.soru.yerSayaci(), u"2 / 3"_s);
        QCOMPARE(k.vurgulu(), u"Seçim günü taş yeniden bilenir."_s);
        k.soru.onceki();
        k.soru.onceki();
        QCOMPARE(k.soru.yerSayaci(), u"3 / 3"_s);
        QCOMPARE(o.sorular().size(), 1);
        k.soru.setMetin(u"su"_s);   // yazınca cevap kalkar
        QCOMPARE(k.soru.soruDurumu(), u"bos"_s);
        QVERIFY(k.soru.yerler().isEmpty());
    }

    void iletiler_data()
    {
        QTest::addColumn<QByteArray>("cevap");
        QTest::addColumn<int>("kod");
        QTest::addColumn<QString>("durum");
        QTest::addColumn<QString>("ileti");
        const auto f = [](const char* ad) { return fikstur(QString::fromLatin1(ad)); };
        QTest::newRow("yok") << f("tdv-sor-yok") << 200 << u"yok"_s << u"TDV İslâm Ansiklopedisi'nde bu sorunun cevabı bulunamadı."_s;
        QTest::newRow("kelime") << f("tdv-sor-kelime") << 200 << u"kelime"_s << u"Yapay zekâya şu an ulaşılamadı. Kelimelere göre yakın yerler:"_s;
        QTest::newRow("sınır") << f("tdv-sor-sinir") << 200 << u"kelime"_s << u"Bugünkü soru hakkı doldu. Kelimelere göre yakın yerler:"_s;
        QTest::newRow("yersiz kelime") << QByteArray(R"({"durum":"aranamadi","yontem":"kelime","neden":"ulasilamadi","yerler":[]})") << 200 << u"kelime"_s
                                       << u"Yapay zekâya şu an ulaşılamadı."_s;
        QTest::newRow("503") << QByteArray("{}") << 503 << u"hata"_s << u"Sunucuya ulaşılamadı."_s;
        QTest::newRow("404") << QByteArray("{}") << 404 << u"hata"_s << u"Sunucuya ulaşılamadı."_s;
        QTest::newRow("400") << QByteArray("{}") << 400 << u"hata"_s << u"Sunucuya ulaşılamadı."_s;
        QTest::newRow("HTML") << QByteArray("<html>") << 200 << u"hata"_s << u"Sunucuya ulaşılamadı."_s;
    }
    void iletiler()
    {
        QFETCH(QByteArray, cevap);
        QFETCH(int, kod);
        QFETCH(QString, durum);
        QFETCH(QString, ileti);
        Ortam o;
        Kutu k(o.vekil);
        QVERIFY(k.ac());
        o.ayarla(&Ortam::cevap, cevap);
        o.durum = kod;
        k.soru.setMetin(u"öğüterek nasıl?"_s);
        const int once = k.gidis;
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), durum);
        QCOMPARE(k.soru.ileti(), ileti);
        QCOMPARE(k.gidis, once);   // kendiliğinden gidilmez
        QVERIFY(k.soru.vurgu().isEmpty());
        QCOMPARE(k.baska.size(), 0);
        QCOMPARE(k.soru.sorVar(), kod != 404 && kod != 400);   // ucu tanımayan sunucu: "Sor" kalkar
        if (durum != u"hata"_s)
            return;
        // "Yeniden dene" "Sor" kalksa da çalışır.
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-madde"_s));
        o.durum = 200;
        k.soru.sor();
        QTRY_COMPARE(k.soru.soruDurumu(), u"madde"_s);
    }

    void kelimeyle_bulunan_yere_basinca_gidilir()
    {
        Ortam o;
        Kutu k(o.vekil);
        QVERIFY(k.ac());
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-kelime"_s));
        QVERIFY(k.sor(u"ücret?"_s));
        QCOMPARE(k.soru.yerSirasi(), -1);
        const QVariantList y = k.soru.yerler();
        QCOMPARE(y.size(), 3);
        QCOMPARE(y[0].toMap()[u"yazi"_s].toString(), u"DEĞİRMENCİ · Ücreti"_s);
        QCOMPARE(y[2].toMap()[u"yazi"_s].toString(), u"DEĞİRMENCİ"_s);
        k.soru.yerSec(1);
        QCOMPARE(k.soru.yerSirasi(), 1);
        QCOMPARE(k.soru.soruDurumu(), u"kelime"_s);
        QCOMPARE(k.vurgulu(), u"Irmağın suyu sabah değirmene, öğleden sonra bahçelere verilir."_s);
        k.soru.yerSec(7);
        QCOMPARE(k.soru.yerSirasi(), 1);
    }

    void cevap_baska_maddede()
    {
        Ortam o;
        Kutu k(o.vekil), ust(o.vekil);
        QVERIFY(k.ac());
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-baska"_s));
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), u"baska"_s);
        QCOMPARE(k.soru.ileti(), u"Bu maddede yok. Gösterilen: DEĞİRMEN ›"_s);
        QVERIFY(k.soru.vurgu().isEmpty());
        QCOMPARE(k.soru.ayrica().size(), 2);
        QCOMPARE(k.soru.ayrica()[1].toMap()[u"baslik"_s].toString(), u"TAŞÇI"_s);
        QCOMPARE(k.baska.size(), 1);
        QCOMPARE(k.baska[0][u"slug"_s].toString(), u"degirmen"_s);
        // Üstteki pencere: madde yüklenince yer gösterilir.
        ust.madde.ac(u"tdv"_s, u"degirmen"_s, false);
        ust.soru.hedefAyarla(k.baska[0]);
        QCOMPARE(ust.gidis, 0);
        QTRY_COMPARE(ust.soru.soruDurumu(), u"madde"_s);
        QCOMPARE(ust.gidis, 1);
        QCOMPARE(ust.soru.ileti(), u"Cevap bu bölümde"_s);
        QVERIFY(ust.soru.yerSayaci().isEmpty());
        QCOMPARE(ust.soru.ayrica().size(), 2);
        QVERIFY(ust.vurgulu().startsWith(u"Değirmenci, köyün yaşlıları"_s));
        QVERIFY(!ust.soru.gosterilen().isEmpty());
        // Başka maddenin beklenen yeri bu maddede gösterilmez.
        ust.madde.ac(u"tdv"_s, u"degirmenci"_s, false);
        ust.soru.hedefAyarla(k.baska[0]);
        QTRY_COMPARE(ust.madde.durum(), u"hazir"_s);
        QCOMPARE(ust.soru.soruDurumu(), u"bos"_s);
        QCOMPARE(k.soru.soruDurumu(), u"baska"_s);
    }

    void gec_cevap_atilir()
    {
        Ortam o;
        Kutu k(o.vekil);
        QVERIFY(k.ac());
        o.gecikme = 250;
        const QList<std::function<void()>> birakanlar{[&] { k.soru.vazgec(); }, [&] { k.soru.setMetin(u"su"_s); },
                                                      [&] { k.madde.kapat(); }, [&] { k.madde.ac(u"tdv"_s, u"baska"_s, false); }};
        for (const auto& birak : birakanlar) {
            if (!k.madde.acik())
                QVERIFY(k.ac());
            QTRY_COMPARE(k.madde.durum(), u"hazir"_s);
            k.soru.setMetin(u"kim seçer?"_s);
            k.soru.sor();
            QCOMPARE(k.soru.soruDurumu(), u"soruluyor"_s);
            birak();
            QCOMPARE(k.soru.soruDurumu(), u"bos"_s);
            QTest::qWait(500);
            QCOMPARE(k.soru.soruDurumu(), u"bos"_s);
        }
        // İkinci soru ilkini bırakır; süren soru yeniden gönderilmez.
        QVERIFY(k.ac());
        const qsizetype n = o.sorular().size();
        k.soru.setMetin(u"birinci?"_s);
        k.soru.sor();
        k.soru.sor();
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-yok"_s));
        QTRY_COMPARE(o.sorular().size(), n + 1);
        o.gecikme = 0;
        k.soru.setMetin(u"ikinci?"_s);
        k.soru.sor();
        QTRY_COMPARE(k.soru.soruDurumu(), u"yok"_s);
        QTest::qWait(400);
        QCOMPARE(k.soru.soruDurumu(), u"yok"_s);
        QCOMPARE(o.sorular().size(), n + 2);
    }

    void izin_yokken_gitmez()
    {
        Ortam o;
        Kutu k(o.vekil);
        QVERIFY(k.ac());
        Ayarlar::ornek()->sozlukKapaliAyarla(true);
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), u"hata"_s);
        QVERIFY(o.sorular().isEmpty());
    }

    void uzun_soru_kesilir()
    {
        Ortam o;
        Kutu k(o.vekil);
        k.soru.setMetin(QString(500, u'a'));
        QCOMPARE(k.soru.metin().size(), 300);
    }

    // Okur Sunum: sunucunun kayıtsız soruyu kabul ettiği görülmedikçe "Sor" yoktur; giden soru işaretlidir.
    void kayitsiz_kip()
    {
        {
            Ortam o(true);
            o.ayarla(&Ortam::saglik, R"({"tdv_sor":true})");
            Kutu k(o.vekil);
            o.vekil.tdvSorVarMi();
            QTRY_COMPARE(o.vekil.kayitsizDestek(), 2);
            QVERIFY(!k.soru.sorVar());
        }
        Ortam o(true);
        Kutu k(o.vekil);
        QVERIFY(!k.soru.sorVar());
        QVERIFY(k.ac());
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), u"madde"_s);
        QCOMPARE(o.sorular().first()[u"kayitsiz"_s], QJsonValue(true));
    }

    // ---- Genel soru (tasarım 2027-01-02): açık madde yok ----

    void genel_soruda_slug_gitmez()
    {
        SahteHttpSunucusu s([](const Istek&) { return Yanit{200, "{}"}; });
        SozlukIstemci i([&] { return s.adres(); });
        bool geldi = false;
        i.tdvSor(u"kim?"_s, {}, [&](CevapTuru, const QByteArray&) { geldi = true; });
        QTRY_VERIFY(geldi);
        QCOMPARE(QJsonDocument::fromJson(s.istekler().first().govde).object(), (QJsonObject{{u"soru"_s, u"kim?"_s}, {u"kayitsiz"_s, false}}));
    }

    // İlk yer kendiliğinden gösterilir; yerler, alıntılarıyla, listede kalır ve yeniden açılır.
    void genel_soru()
    {
        Ortam o;
        o.ayarla(&Ortam::saglik, GENEL);
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-baska"_s));
        GenelKutu k(o.vekil);
        QTRY_VERIFY(k.soru.sorVar());
        k.soru.setMetin(u"  değirmenciyi kim seçer? "_s);
        QVERIFY(k.soru.enterSorar());
        k.soru.gir();
        QCOMPARE(k.soru.ileti(), u"Aranıyor…"_s);
        QTRY_COMPARE(k.soru.soruDurumu(), u"baska"_s);
        QCOMPARE(o.sorular().size(), 1);
        QCOMPARE(o.sorular().first()[u"soru"_s].toString(), u"değirmenciyi kim seçer?"_s);
        QVERIFY(!o.sorular().first().contains(u"slug"_s));
        QCOMPARE(k.soru.ileti(), u"Cevap burada:"_s);
        QCOMPARE(k.baska.size(), 1);
        QCOMPARE(k.baska[0][u"slug"_s].toString(), u"degirmen"_s);
        QCOMPARE(k.soru.yerSirasi(), 0);
        QVERIFY(!k.soru.enterSorar());   // cevabı gösterilen soru Enter'la yeniden sorulmaz
        const QVariantList y = k.soru.yerler();
        QCOMPARE(y.size(), 3);
        QCOMPARE(y[2].toMap()[u"yazi"_s].toString(), u"TAŞÇI · Bileme"_s);
        QCOMPARE(y[2].toMap()[u"alinti"_s].toString(), u"Taşçı, seçim gününde değirmencinin yanında durur."_s);   // aynen
        QVERIFY(y[0].toMap()[u"alinti"_s].toString().contains(u'\u00ad'));
        k.soru.yerSec(2);
        QCOMPARE(k.baska.size(), 2);
        QCOMPARE(k.baska[1][u"slug"_s].toString(), u"ornek-tasci"_s);
        QCOMPARE(k.soru.yerSirasi(), 2);
        QCOMPARE(k.soru.soruDurumu(), u"baska"_s);
        // Açılan pencere yeri kendi metninde gösterir.
        Kutu ust(o.vekil);
        ust.madde.ac(u"tdv"_s, u"degirmen"_s, false);
        ust.soru.hedefAyarla(k.baska[0]);
        QTRY_COMPARE(ust.soru.soruDurumu(), u"madde"_s);
        QVERIFY(ust.vurgulu().startsWith(u"Değirmenci, köyün yaşlıları"_s));
        k.soru.setMetin(u"su"_s);
        QCOMPARE(k.soru.soruDurumu(), u"bos"_s);
        QVERIFY(k.soru.yerler().isEmpty());
    }

    void genel_iletiler_data()
    {
        QTest::addColumn<QByteArray>("cevap");
        QTest::addColumn<int>("kod");
        QTest::addColumn<QString>("durum");
        QTest::addColumn<QString>("ileti");
        QTest::addColumn<int>("acilan");
        const QByteArray eminDegil = fikstur(u"tdv-sor-baska"_s).replace("\"emin\": true", "\"emin\": false");
        QTest::newRow("emin değil") << eminDegil << 200 << u"baska"_s << u"Yakın görünen yerler (emin değil):"_s << 1;
        QTest::newRow("yok") << fikstur(u"tdv-sor-yok"_s) << 200 << u"yok"_s << u"TDV İslâm Ansiklopedisi'nde bu sorunun cevabı bulunamadı."_s << 0;
        QTest::newRow("kelime") << fikstur(u"tdv-sor-kelime"_s) << 200 << u"kelime"_s << u"Yapay zekâya şu an ulaşılamadı. Kelimelere göre yakın yerler:"_s << 0;
        QTest::newRow("sınır") << fikstur(u"tdv-sor-sinir"_s) << 200 << u"kelime"_s << u"Bugünkü soru hakkı doldu. Kelimelere göre yakın yerler:"_s << 0;
        // Genel soruyu bilmeyen sunucunun 400'ü "bulunamadı" değildir.
        QTest::newRow("400") << QByteArray("{}") << 400 << u"hata"_s << u"Sunucuya ulaşılamadı."_s << 0;
        QTest::newRow("503") << QByteArray("{}") << 503 << u"hata"_s << u"Sunucuya ulaşılamadı."_s << 0;
    }
    void genel_iletiler()
    {
        QFETCH(QByteArray, cevap);
        QFETCH(int, kod);
        QFETCH(QString, durum);
        QFETCH(QString, ileti);
        QFETCH(int, acilan);
        Ortam o;
        o.ayarla(&Ortam::saglik, GENEL);
        o.ayarla(&Ortam::cevap, cevap);
        o.durum = kod;
        GenelKutu k(o.vekil);
        QTRY_VERIFY(k.soru.sorVar());
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), durum);
        QCOMPARE(k.soru.ileti(), ileti);
        QCOMPARE(k.baska.size(), acilan);
        QCOMPARE(k.soru.sorVar(), kod != 400);
        if (durum == u"kelime"_s) {   // basınca açılır
            k.soru.yerSec(1);
            QCOMPARE(k.baska.size(), 1);
            QCOMPARE(k.soru.soruDurumu(), u"kelime"_s);
        }
    }

    void genel_soru_gibi()
    {
        Ortam o;
        o.ayarla(&Ortam::saglik, GENEL);
        GenelKutu k(o.vekil);
        QTRY_VERIFY(k.soru.sorVar());
        k.soru.setMetin(u"şefkat"_s);
        QVERIFY(!k.soru.soruGibi() && !k.soru.enterSorar());
        k.soru.gir();
        QCOMPARE(k.soru.soruDurumu(), u"bos"_s);
        k.soru.setOneriYok(true);   // bu harflerle başlayan madde yok
        QVERIFY(k.soru.soruGibi() && k.soru.enterSorar() && !k.soru.soruSozlu());
        k.soru.setMetin(u"z"_s);
        QVERIFY(!k.soru.soruGibi());
        k.soru.setOneriYok(false);
        k.soru.setMetin(u"şefkat nedir"_s);
        QVERIFY(k.soru.soruGibi() && k.soru.soruSozlu());
        k.soru.setMetin(QString(64, u'a'));
        QVERIFY(!k.soru.soruGibi());
        k.soru.setMetin(QString(65, u'a'));   // başlık olamaz
        QVERIFY(k.soru.soruGibi() && k.soru.soruSozlu());
        QVERIFY(o.sorular().isEmpty());
    }

    void genel_sor_yalniz_sunucu_bilirse_vardir()
    {
        Ortam o;   // sağlıkta yalnız tdv_sor
        GenelKutu k(o.vekil);
        QTRY_VERIFY(o.vekil.tdvSorVar());
        QVERIFY(!o.vekil.tdvSorGenelVar() && !k.soru.sorVar());
        k.soru.setMetin(u"kim seçer?"_s);
        QVERIFY(!k.soru.enterSorar());
        k.soru.gir();
        k.soru.sor();
        QTest::qWait(200);
        QVERIFY(o.sorular().isEmpty());
        o.ayarla(&Ortam::saglik, GENEL);
        o.vekil.tdvSorVarMi();   // yalnız madde içindeki soru bilindiğinden yeniden sorulmaz
        QTest::qWait(200);
        QVERIFY(!k.soru.sorVar());
        o.vekil.tdvSorVarMi(true);
        QTRY_VERIFY(k.soru.sorVar());
        // Sözlük kapalıyken (ve bildirim beklerken) kutu yalnız öneri kutusudur: iletisini öneriler verir.
        Ayarlar::ornek()->sozlukKapaliAyarla(true);
        QVERIFY(!k.soru.sorVar());
        Ayarlar::ornek()->sozlukKapaliAyarla(false);
        QVERIFY(k.soru.sorVar());
    }

    void genel_gec_cevap_atilir()
    {
        Ortam o;
        o.ayarla(&Ortam::saglik, GENEL);
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-baska"_s));
        o.gecikme = 250;
        GenelKutu k(o.vekil);
        QTRY_VERIFY(k.soru.sorVar());
        for (const auto& birak : QList<std::function<void()>>{[&] { k.soru.vazgec(); }, [&] { k.soru.setMetin(u"kim?"_s); }, [&] { k.soru.temizle(); }}) {
            k.soru.setMetin(u"kim seçer?"_s);
            k.soru.sor();
            QCOMPARE(k.soru.soruDurumu(), u"soruluyor"_s);
            birak();
            QTest::qWait(500);
            QCOMPARE(k.soru.soruDurumu(), u"bos"_s);
            QVERIFY(k.baska.isEmpty());
        }
    }

    // Okur Sunum: kayıtsız soruyu bilmeyen sunucuya genel soru da sorulmaz; giden işaretlidir.
    void genel_kayitsiz()
    {
        {
            Ortam o(true);
            o.ayarla(&Ortam::saglik, R"({"tdv_sor":true,"tdv_sor_genel":true})");
            GenelKutu k(o.vekil);
            QTRY_COMPARE(o.vekil.kayitsizDestek(), 2);
            QVERIFY(!k.soru.sorVar());
        }
        Ortam o(true);
        o.ayarla(&Ortam::saglik, GENEL);
        o.ayarla(&Ortam::cevap, fikstur(u"tdv-sor-baska"_s));
        GenelKutu k(o.vekil);
        QTRY_VERIFY(k.soru.sorVar());
        QVERIFY(k.sor(u"kim seçer?"_s));
        QCOMPARE(k.soru.soruDurumu(), u"baska"_s);
        QCOMPARE(o.sorular().first()[u"kayitsiz"_s], QJsonValue(true));
        QVERIFY(!o.sorular().first().contains(u"slug"_s));
    }
};

QTEST_MAIN(TstTdvSoruDenetleyici)
#include "tst_tdv_soru_denetleyici.moc"
