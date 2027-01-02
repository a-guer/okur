// Sözlük istemcisi, önbelleği, sözlük iş parçacığı ve bağlantı nabzı (Task 6). Android SozlukIstemciTest,
// SozlukDeposuTest (ağ yanı) ve BaglantiNabziTest karşılıkları; sahte sunucu SahteHttpSunucusu.

#include <QtTest>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <memory>

#include "arayuz/SozlukNabzi.h"
#include "arayuz/SozlukServisi.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/PencereSunumu.h"
#include "cekirdek/sozluk/SozlukIstemci.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/SozlukOnbellegi.h"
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
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return f.readAll();
}

// Dinlemeyen bir yerel kapı (bağlantı reddedilir).
QUrl kapaliAdres()
{
    QTcpServer s;
    if (!s.listen(QHostAddress::LocalHost, 0))
        qFatal("kapı alınamadı");
    const quint16 kapi = s.serverPort();
    s.close();
    return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(kapi));
}

struct Sonuc {
    bool geldi = false;
    bool icindeGeldi = false;   // geri çağrı çağrının içinde geldi (sözleşme bozuldu)
    bool icinde = true;
    CevapTuru tur = CevapTuru::Ulasilamadi;
    QByteArray govde;
};

// İstemci çağrısının sonucunu bekler. Geri çağrı çağrının içinde gelmemeli (eşzamansızlık sözleşmesi).
template <typename F>
Sonuc bekle(F&& cagri, int sureMs = 10000)
{
    auto s = std::make_shared<Sonuc>();
    cagri([s](CevapTuru t, QByteArray g) {
        if (s->icinde)
            s->icindeGeldi = true;
        s->geldi = true;
        s->tur = t;
        s->govde = std::move(g);
    });
    s->icinde = false;
    (void)QTest::qWaitFor([s] { return s->geldi; }, sureMs);
    Sonuc r = *s;
    if (r.icindeGeldi) {
        qWarning("geri çağrı çağrının içinde geldi");
        r.geldi = false;   // sınama kalsın
    }
    return r;
}

bool saglikBekle(SozlukIstemci& i)
{
    std::optional<bool> sonuc;
    i.saglik([&](bool b) { sonuc = b; });
    if (sonuc)
        return false;   // çağrının içinde geldi
    if (!QTest::qWaitFor([&] { return sonuc.has_value(); }, 10000))
        qFatal("sağlık cevabı gelmedi");
    return *sonuc;
}

BakIstegi istekYap(const QString& kelime)
{
    return BakIstegi{kelime, {}, {}, {}, {}};
}

// 200 KB'lık sentetik TDV maddesi.
QByteArray buyukMadde()
{
    QString govde;
    for (int i = 0; govde.size() < 200 * 1024; ++i)
        govde += QStringLiteral("<p>Paragraf %1: <b>ihlâs</b> kelimesi <i>Allah’ın</i> rızâsı için yapılan amel "
                                "anlamında kullanılır; bu kısım uzun bir TDV maddesini taklit eder.</p>")
                     .arg(i);
    QJsonObject bolum{{u"sira"_s, 1}, {u"baslik"_s, QJsonValue()}, {u"muellifler"_s, QJsonArray{u"YAZAR"_s}},
                      {u"govde_html"_s, govde}, {u"bibliyografya_html"_s, u"<p>Kaynak.</p>"_s},
                      {u"kunye"_s, u"Künye"_s}};
    QJsonObject m{{u"slug"_s, u"buyuk"_s}, {u"baslik"_s, u"BÜYÜK"_s}, {u"tanim"_s, u"Tanım."_s},
                  {u"url"_s, u"https://islamansiklopedisi.org.tr/buyuk"_s}, {u"bolumler"_s, QJsonArray{bolum}}};
    return QJsonDocument(m).toJson(QJsonDocument::Compact);
}

// Sınama işlevi bitince sözlük iş parçacığını durdurur, adres üreticisini sıfırlar (sınamanın yerellerine sarkan
// başvuru kalmaz) ve verildiyse veri iş parçacığını durdurur. Sahte sunucu ve geçici dizinlerden SONRA bildirilir:
// önce o yıkılır.
struct VekilDurdurucu {
    VeriVekili* veri = nullptr;
    ~VekilDurdurucu()
    {
        SozlukVekili::ornek()->durdur();
        SozlukVekili::ornek()->adresAyarla({});
        if (veri)
            veri->durdur();
    }
};

} // namespace

class TestSozlukIstemci : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<PencereDurumu>();
        qRegisterMetaType<CevapTuru>();
        qRegisterMetaType<TdvGorunumu>();
        qRegisterMetaType<KubbealtiMadde>();
    }

    // ---------------------------------------------------------------- istemci

    void bak_govdesi()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "{\"kelime\":\"ihlâs\"}"_ba}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        const Sonuc c = bekle([&](auto g) {
            istemci.bak(BakIstegi{u"ihlâs"_s, u"bu "_s, u" ile"_s, u"geniş sol"_s, u"geniş sağ"_s}, g);
        });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Tamam);
        QCOMPARE(c.govde, "{\"kelime\":\"ihlâs\"}"_ba);
        const QList<Istek> istekler = sunucu.istekler();
        QCOMPARE(istekler.size(), 1);
        QCOMPARE(istekler[0].yontem, "POST"_ba);
        QCOMPARE(istekler[0].yol, "/v1/bak"_ba);
        QCOMPARE(istekler[0].basliklar.value("content-type"), "application/json; charset=utf-8"_ba);
        const QJsonObject j = QJsonDocument::fromJson(istekler[0].govde).object();
        QCOMPARE(j.size(), 6);
        QCOMPARE(j.value(u"surum"_s), QJsonValue(2));   // sunucu üstte yalnız madde içi deyim varken eski uygulamaya başka cevap verir
        QCOMPARE(j.value(u"kelime"_s).toString(), u"ihlâs"_s);
        QCOMPARE(j.value(u"sol"_s).toString(), u"bu "_s);
        QCOMPARE(j.value(u"sag"_s).toString(), u" ile"_s);
        QCOMPARE(j.value(u"genis_sol"_s).toString(), u"geniş sol"_s);
        QCOMPARE(j.value(u"genis_sag"_s).toString(), u"geniş sağ"_s);
    }

    void ifade_govdesi()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "{\"durum\":\"yok\"}"_ba}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        QCOMPARE(bekle([&](auto g) { istemci.ifade({u" “mevhibe‑i sübhaniye,” "_s, u"dar"_s, u"dar"_s, u"geniş sol "_s, u" geniş sağ"_s}, g); }).tur, CevapTuru::Tamam);
        QCOMPARE(sunucu.istekler().size(), 1);
        const Istek i = sunucu.istekler().first();
        QCOMPARE(i.yontem, "POST"_ba);
        QCOMPARE(i.yol, "/v1/ifade"_ba);
        const QJsonObject j = QJsonDocument::fromJson(i.govde).object();
        QCOMPARE(j, (QJsonObject{{u"ifade"_s, u"mevhibe-i sübhaniye"_s}, {u"genis_sol"_s, u"geniş sol "_s}, {u"genis_sag"_s, u" geniş sağ"_s}}));
        // Sunucunun 400 vereceği öbek gönderilmez.
        for (const QString& s : {u"ihlâs"_s, u"bir iki üç dört beş altı yedi"_s, u"uzun "_s + QString(64, u'a'), QString()})
            QCOMPARE(bekle([&](auto g) { istemci.ifade({s, {}, {}, {}, {}}, g); }).tur, CevapTuru::Yok);
        QCOMPARE(sunucu.istekler().size(), 1);
    }

    void madde_yok_404()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{404, R"({"hata":"madde yok"})"}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        const Sonuc c = bekle([&](auto g) { istemci.tdvMadde(u"yok"_s, g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Yok);
    }

    void tdv_ve_kubbealti_yollari()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "{}"}; });
        // Sonda eğik çizgili adres de çift eğik çizgi üretmez.
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        QVERIFY(bekle([&](auto g) { istemci.tdvMadde(u"ihlas"_s, g); }).geldi);
        QVERIFY(bekle([&](auto g) { istemci.kubbealtiMadde(u"694355"_s, g); }).geldi);
        QVERIFY(bekle([&](auto g) { istemci.tdvMadde(u"a b"_s, g); }).geldi);
        QVERIFY(bekle([&](auto g) { istemci.tdvMadde(u"a/b?c"_s, g); }).geldi);
        const QList<Istek> istekler = sunucu.istekler();
        QCOMPARE(istekler.size(), 4);
        QCOMPARE(istekler[0].yontem, "GET"_ba);
        QCOMPARE(istekler[0].yol, "/v1/tdv/ihlas"_ba);
        QCOMPARE(istekler[1].yol, "/v1/kubbealti/694355"_ba);
        QCOMPARE(istekler[2].yol, "/v1/tdv/a%20b"_ba);
        QCOMPARE(istekler[3].yol, "/v1/tdv/a%2Fb%3Fc"_ba);
    }

    void ulasilamayan_sunucu()
    {
        const QUrl kapali = kapaliAdres();
        SozlukIstemci istemci([&] { return kapali; });
        const Sonuc c = bekle([&](auto g) { istemci.tdvMadde(u"ihlas"_s, g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Ulasilamadi);
    }

    void sunucu_503()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{503, "{}"}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        const Sonuc c = bekle([&](auto g) { istemci.bak(istekYap(u"a"_s), g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Ulasilamadi);
        QCOMPARE(sunucu.istekler().size(), 1);   // durum kodlu cevap yeniden denenmez
    }

    void html_govde_ulasilamadi()
    {
        QMutex kilit;
        QByteArray govde;
        SahteHttpSunucusu sunucu([&](const Istek&) {
            QMutexLocker k(&kilit);
            return Yanit{200, govde};
        });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        const auto ver = [&](const QByteArray& g) {
            QMutexLocker k(&kilit);
            govde = g;
        };
        const QByteArray html = "<html><body>Giriş yapın</body></html>"_ba;
        ver(html);
        QCOMPARE(bekle([&](auto g) { istemci.bak(istekYap(u"a"_s), g); }).tur, CevapTuru::Ulasilamadi);
        ver("[]");
        QCOMPARE(bekle([&](auto g) { istemci.tdvMadde(u"x"_s, g); }).tur, CevapTuru::Ulasilamadi);
        ver(html);
        QCOMPARE(bekle([&](auto g) { istemci.kubbealtiMadde(u"1"_s, g); }).tur, CevapTuru::Ulasilamadi);
        ver("");
        QCOMPARE(bekle([&](auto g) { istemci.kubbealtiMadde(u"1"_s, g); }).tur, CevapTuru::Ulasilamadi);
        ver(R"({"a":1})");
        QCOMPARE(bekle([&](auto g) { istemci.kubbealtiMadde(u"1"_s, g); }).tur, CevapTuru::Tamam);
    }

    void gecersiz_adres_ulasilamadi()
    {
        for (const QUrl& adres : {QUrl(u"yanlis adres"_s), QUrl(), QUrl(u"ftp://127.0.0.1/"_s), QUrl(u"http://"_s)}) {
            SozlukIstemci istemci([adres] { return adres; });
            const Sonuc c = bekle([&](auto g) { istemci.tdvMadde(u"a"_s, g); });
            QVERIFY2(c.geldi, qPrintable(adres.toString()));
            QCOMPARE(c.tur, CevapTuru::Ulasilamadi);
        }
    }

    void adres_her_cagrida_okunur()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "{}"}; });
        QUrl adres = kapaliAdres();
        SozlukIstemci istemci([&] { return adres; });
        QCOMPARE(bekle([&](auto g) { istemci.tdvMadde(u"a"_s, g); }).tur, CevapTuru::Ulasilamadi);
        adres = sunucu.adres();
        QCOMPARE(bekle([&](auto g) { istemci.tdvMadde(u"a"_s, g); }).tur, CevapTuru::Tamam);
    }

    void zaman_asimi()
    {
        const SozlukSureleri varsayilan;
        QCOMPARE(varsayilan.baglanmaMs, 5000);
        QCOMPARE(varsayilan.okumaMs, 20000);
        QCOMPARE(varsayilan.tekrarSiniriMs, 10000);
        QCOMPARE(SozlukIstemci([] { return QUrl(); }).sureler().okumaMs, 20000);

        SahteHttpSunucusu sunucu([](const Istek&) {
            Yanit y;
            y.yanitsiz = true;
            return y;
        });
        SozlukIstemci istemci([&] { return sunucu.adres(); }, SozlukSureleri{200, 300, 10000});
        QElapsedTimer t;
        t.start();
        const Sonuc c = bekle([&](auto g) { istemci.bak(istekYap(u"ihlâs"_s), g); }, 5000);
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Ulasilamadi);
        QVERIFY2(t.elapsed() < 1500, qPrintable(QString::number(t.elapsed())));
    }

    // Bağlanma süresi yalnız isteğin gönderilmesine dek sayar: yavaş cevap baglanmaMs'yi aşsa da gelir.
    void baglanma_suresi_cevabi_beklemez()
    {
        SahteHttpSunucusu sunucu([](const Istek&) {
            QThread::msleep(600);
            return Yanit{200, R"({"tdv":true})"};
        });
        SozlukIstemci istemci([&] { return sunucu.adres(); }, SozlukSureleri{200, 3000, 0});
        QVERIFY(saglikBekle(istemci));
        QCOMPARE(sunucu.istekler().size(), 1);
    }

    void bak_400_yok()
    {
        SahteHttpSunucusu sunucu(
            [](const Istek&) { return Yanit{400, "{\"hata\":\"kelime 1-64 karakter metin olmalı\"}"_ba}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        QCOMPARE(bekle([&](auto g) { istemci.bak(istekYap(u"a"_s), g); }).tur, CevapTuru::Yok);
    }

    void bos_kelime_istek_gondermez()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "{}"}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        const Sonuc a = bekle([&](auto g) { istemci.bak(istekYap(u"   "_s), g); });
        QVERIFY(a.geldi);
        QCOMPARE(a.tur, CevapTuru::Yok);
        const Sonuc b = bekle([&](auto g) { istemci.bak(BakIstegi{QString(), u"a"_s, u"b"_s, {}, {}}, g); });
        QVERIFY(b.geldi);
        QCOMPARE(b.tur, CevapTuru::Yok);
        QCOMPARE(sunucu.istekler().size(), 0);
    }

    void uzun_kelime_istek_gondermez()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "{}"}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        QCOMPARE(bekle([&](auto g) { istemci.bak(istekYap(QString(65, u'a')), g); }).tur, CevapTuru::Yok);
        QCOMPARE(sunucu.istekler().size(), 0);
        QCOMPARE(bekle([&](auto g) { istemci.bak(istekYap(QString(64, u'a')), g); }).tur, CevapTuru::Tamam);
        QCOMPARE(sunucu.istekler().size(), 1);
        // Vekil çiftli harf (U+1D400) bir kod noktasıdır: 64'ü gider (128 UTF-16 birimi), 65'i gitmez.
        const QString genis = QString::fromUcs4(U"\U0001D400");
        QCOMPARE(genis.size(), 2);
        QCOMPARE(bekle([&](auto g) { istemci.bak(istekYap(genis.repeated(64)), g); }).tur, CevapTuru::Tamam);
        QCOMPARE(sunucu.istekler().size(), 2);
        QCOMPARE(bekle([&](auto g) { istemci.bak(istekYap(genis.repeated(65)), g); }).tur, CevapTuru::Yok);
        QCOMPARE(sunucu.istekler().size(), 2);
    }

    void saglik_200_true()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, R"({"tdv":true})"}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        QVERIFY(saglikBekle(istemci));
        QCOMPARE(sunucu.istekler().value(0).yontem, "GET"_ba);
        QCOMPARE(sunucu.istekler().value(0).yol, "/v1/saglik"_ba);
        QVERIFY(sunucu.istekler().value(0).govde.isEmpty());
    }

    void saglik_html_false()
    {
        SahteHttpSunucusu sunucu([](const Istek&) { return Yanit{200, "<html>giriş</html>"_ba}; });
        SozlukIstemci istemci([&] { return sunucu.adres(); });
        QVERIFY(!saglikBekle(istemci));
    }

    void saglik_gecersiz_adres_false()
    {
        SozlukIstemci istemci([] { return QUrl(u"adres değil"_s); });
        QVERIFY(!saglikBekle(istemci));
    }

    // Ağ hatası (bağlantı koptu, zaman aşımı) ilk denemede kısa sürdüyse bir kez daha denenir: kopan bağlantının
    // ardından cevap gelir; hata sürerse tam iki deneme yapılır.
    void kopan_baglanti_bir_kez_tekrar_denenir()
    {
        std::atomic<int> sayac{0};
        SahteHttpSunucusu kopan([&](const Istek&) {
            Yanit y{200, "{\"kelime\":\"ihlâs\"}"_ba};
            y.kopar = sayac.fetch_add(1) == 0;
            return y;
        });
        SozlukIstemci istemci([&] { return kopan.adres(); });
        const Sonuc c = bekle([&](auto g) { istemci.bak(istekYap(u"ihlâs"_s), g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Tamam);
        QCOMPARE(c.govde, "{\"kelime\":\"ihlâs\"}"_ba);
        QVERIFY(kopan.istekler().size() >= 2);

        // Hep yanıtsız: Qt'nin kendi yeniden gönderimi zaman aşımında yoktur; sayı yalnız bizim denememizdir.
        SahteHttpSunucusu asili([](const Istek&) {
            Yanit y;
            y.yanitsiz = true;
            return y;
        });
        SozlukIstemci ikinci([&] { return asili.adres(); }, SozlukSureleri{5000, 200, 10000});
        const Sonuc d = bekle([&](auto g) { ikinci.bak(istekYap(u"ihlâs"_s), g); });
        QVERIFY(d.geldi);
        QCOMPARE(d.tur, CevapTuru::Ulasilamadi);
        QCOMPARE(asili.istekler().size(), 2);
    }

    void yavas_hata_tekrar_denenmez()
    {
        SahteHttpSunucusu asili([](const Istek&) {
            Yanit y;
            y.yanitsiz = true;
            return y;
        });
        // İlk deneme (300 ms'lik zaman aşımı) tekrar sınırından (100 ms) uzun sürdü: yeniden denenmez.
        SozlukIstemci istemci([&] { return asili.adres(); }, SozlukSureleri{5000, 300, 100});
        const Sonuc c = bekle([&](auto g) { istemci.bak(istekYap(u"ihlâs"_s), g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Ulasilamadi);
        QTest::qWait(200);
        QCOMPARE(asili.istekler().size(), 1);
    }

    void hepsini_kes_geri_cagirmaz()
    {
        SahteHttpSunucusu asili([](const Istek&) {
            Yanit y;
            y.yanitsiz = true;
            return y;
        });
        SozlukIstemci istemci([&] { return asili.adres(); });
        bool geldi = false;
        istemci.bak(istekYap(u"ihlâs"_s), [&](CevapTuru, QByteArray) { geldi = true; });
        QVERIFY(QTest::qWaitFor([&] { return asili.istekler().size() == 1; }, 5000));
        istemci.hepsiniKes();
        QTest::qWait(100);
        QVERIFY(!geldi);
        QCOMPARE(asili.istekler().size(), 1);   // kesilen istek yeniden denenmez
        // Kesildikten sonra istek gönderilmez.
        const Sonuc c = bekle([&](auto g) { istemci.tdvMadde(u"a"_s, g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Ulasilamadi);
        QCOMPARE(asili.istekler().size(), 1);
    }

    void varsayilan_adres()
    {
        // Ortam değişkeni sınama başarısız olsa da eski hâline döner (yoksa silinir).
        const bool vardi = qEnvironmentVariableIsSet("KELAM_SOZLUK_SUNUCU");
        const QByteArray eski = qgetenv("KELAM_SOZLUK_SUNUCU");
        const auto geriKoy = qScopeGuard([&] {
            if (vardi)
                qputenv("KELAM_SOZLUK_SUNUCU", eski);
            else
                qunsetenv("KELAM_SOZLUK_SUNUCU");
        });
        qunsetenv("KELAM_SOZLUK_SUNUCU");
        // Gömülü adres yok: bağlantı dosyası da yoksa boş (öncelikler tst_baglanti_dosyasi'nda).
        QCOMPARE(SozlukIstemci::varsayilanAdres(), QUrl());
        qputenv("KELAM_SOZLUK_SUNUCU", "http://127.0.0.1:4321/");
        QCOMPARE(SozlukIstemci::varsayilanAdres(), QUrl(u"http://127.0.0.1:4321/"_s));
    }

    // ---------------------------------------------------------------- önbellek

    void lru_sabite_dokunmaz()
    {
        QTemporaryDir d;
        SozlukOnbellegi o(d.filePath(u"o.sqlite"_s));
        QVERIFY(o.ac());
        o.yaz(u"tdv|sabit"_s, "{}", 0, true);
        for (int i = 1; i <= SozlukOnbellegi::SINIR + 1; ++i)
            o.yaz(u"bak|k%1"_s.arg(i), "{}", i, false);
        QVERIFY(o.var(u"tdv|sabit"_s));
        QVERIFY(o.sabitMi(u"tdv|sabit"_s));
        QVERIFY(!o.var(u"bak|k1"_s));
        QVERIFY(o.var(u"bak|k2"_s));
        QVERIFY(o.var(u"bak|k%1"_s.arg(SozlukOnbellegi::SINIR + 1)));
        QCOMPARE(o.sayi(false), SozlukOnbellegi::SINIR);
        QCOMPARE(o.sayi(true), 1);
        QCOMPARE(SozlukOnbellegi::SINIR, 2000);
    }

    void onbellek_okumasi_erisimi_gunceller()
    {
        QTemporaryDir d;
        SozlukOnbellegi o(d.filePath(u"o.sqlite"_s));
        QVERIFY(o.ac());
        for (int i = 1; i <= SozlukOnbellegi::SINIR; ++i)
            o.yaz(u"bak|k%1"_s.arg(i), "{}", i, false);
        QCOMPARE(o.oku(u"bak|k1"_s, 99999), std::optional<QByteArray>("{}"));
        QVERIFY(!o.oku(u"bak|yok"_s, 99999));
        o.yaz(u"bak|yeni"_s, "{}", 100000, false);
        QVERIFY(o.var(u"bak|k1"_s));
        QVERIFY(!o.var(u"bak|k2"_s));
    }

    void onbellek_sabitle_sil_ve_kalici()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"alt/o.sqlite"_s);   // dizin yoksa kurulur
        {
            SozlukOnbellegi o(dosya);
            QVERIFY(o.ac());
            o.sabitle(u"tdv|yok"_s, true);   // satır yoksa etkisiz
            QVERIFY(!o.var(u"tdv|yok"_s));
            o.yaz(u"tdv|ihlas"_s, "{\"baslik\":\"İHLÂS\"}"_ba, 5, false);
            o.sabitle(u"tdv|ihlas"_s, true);
            QVERIFY(o.sabitMi(u"tdv|ihlas"_s));
            o.yaz(u"kub|1"_s, "{}", 6, false);
            o.sil(u"kub|1"_s);
            QVERIFY(!o.var(u"kub|1"_s));
        }
        SozlukOnbellegi o(dosya);
        QVERIFY(o.ac());
        QCOMPARE(o.oku(u"tdv|ihlas"_s, 7), std::optional<QByteArray>("{\"baslik\":\"İHLÂS\"}"_ba));
        QVERIFY(o.sabitMi(u"tdv|ihlas"_s));
    }

    void acilamayan_onbellek_sessiz()
    {
        QTemporaryDir d;
        QFile engel(d.filePath(u"dosya"_s));
        QVERIFY(engel.open(QIODevice::WriteOnly));
        engel.close();
        SozlukOnbellegi o(d.filePath(u"dosya/o.sqlite"_s));   // üst "dizin" bir dosya
        QVERIFY(!o.ac());
        o.yaz(u"bak|a"_s, "{}", 1, false);
        QVERIFY(!o.oku(u"bak|a"_s, 2));
        QVERIFY(!o.var(u"bak|a"_s));
        QCOMPARE(o.sayi(false), 0);
    }

    // ---------------------------------------------------------------- servis (SozlukDeposu ağ yanı)

    void ilk_bakis_agdan_sonra_onbellekten()
    {
        ServisOrtami o;
        const PencereDurumu a = o.bak(o.istek);
        QCOMPARE(a.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(!a.onbellekten);
        QCOMPARE(a.sonuc.tdv->id, u"ihlas"_s);
        const PencereDurumu b = o.bak(o.istek);
        QCOMPARE(b.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(b.onbellekten);
        QCOMPARE(b.sonuc.kubbealti->id, u"694355"_s);
        QCOMPARE(o.bakSayisi.load(), 1);
        QVERIFY(o.servis.onbellek()->var(bakAnahtari(o.istek)));
    }

    void sunucu_yokken_onbellekten()
    {
        ServisOrtami o;
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Sonuc);
        o.kapat();
        const PencereDurumu b = o.bak(o.istek);
        QCOMPARE(b.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(b.onbellekten);
    }

    void sunucu_yok_onbellek_yok()
    {
        ServisOrtami o;
        o.kapat();
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Ulasilamadi);
    }

    void iki_sozluk_bos()
    {
        ServisOrtami o;
        o.bakHamAyarla(fikstur(u"bak-bos"_s));
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Bulunamadi);
        QVERIFY(!o.servis.onbellek()->var(bakAnahtari(o.istek)));
        // Zayıf önbellek satırı varken sunucu artık bulamıyorsa satır silinir.
        o.bakHamAyarla(zayif());
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(o.servis.onbellek()->var(bakAnahtari(o.istek)));
        o.bakHamAyarla(fikstur(u"bak-bos"_s));
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Bulunamadi);
        QVERIFY(!o.servis.onbellek()->var(bakAnahtari(o.istek)));
        // Sunucunun 404'ü de Bulunamadı.
        o.bakDurumAyarla(404);
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Bulunamadi);
    }

    void zayif_onbellek_sunucu_varken_agdan_tazelenir()
    {
        ServisOrtami o;
        o.bakHamAyarla(zayif());
        const PencereDurumu ilk = o.bak(o.istek);
        QCOMPARE(ilk.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(!ilk.sonuc.tdv->emin);
        o.bakHamAyarla({});   // sunucu artık emin cevap veriyor
        const PencereDurumu ikinci = o.bak(o.istek);
        QCOMPARE(o.bakSayisi.load(), 2);
        QVERIFY(!ikinci.onbellekten);
        QVERIFY(ikinci.sonuc.tdv->emin);
        const PencereDurumu ucuncu = o.bak(o.istek);
        QVERIFY(ucuncu.onbellekten);
        QCOMPARE(o.bakSayisi.load(), 2);
    }

    void zayif_onbellek_sunucu_yokken_onbellekten()
    {
        ServisOrtami o;
        o.bakHamAyarla(zayif());
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Sonuc);
        o.kapat();
        const PencereDurumu b = o.bak(o.istek);
        QCOMPARE(b.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(b.onbellekten);
        QVERIFY(!b.sonuc.tdv->emin);
        // Sunucu bozuk gövde verirse de zayıf önbellek döner.
        o.ac();
        o.bakHamAyarla("<html>vekil</html>");
        const PencereDurumu c = o.bak(o.istek);
        QCOMPARE(c.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(c.onbellekten);
    }

    // Ağ izni yok (sözlük bildirimi bekleniyor ya da "Sözlüğü kapalı tut"): sunucuya hiçbir istek gitmez; önbellekte
    // olan (zayıf da olsa) gösterilir, olmayan "ulaşılamadı".
    void ag_izni_yokken_yalniz_onbellek()
    {
        ServisOrtami o;
        o.bakHamAyarla(zayif());
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Sonuc);
        QCOMPARE(o.tdv(u"ihlas"_s).first, CevapTuru::Tamam);
        const qsizetype istek0 = o.sunucu.istekler().size();
        const auto agsiz = [&](auto cagri, auto sinyal) {
            QSignalSpy spy(&o.servis, sinyal);
            cagri(++o.sayac);
            [&] { QVERIFY(!spy.isEmpty() || spy.wait(5000)); }();
            return spy.first();
        };
        const QList<QVariant> b = agsiz([&](quint64 id) { o.servis.bak(id, o.istek, false, false); },
                                        &SozlukServisi::bakildi);
        const PencereDurumu d = b.at(1).value<PencereDurumu>();
        QCOMPARE(d.tur, PencereDurumu::Tur::Sonuc);   // zayıf önbellek: ağ izni varken önce ağa giderdi
        QVERIFY(d.onbellekten);
        const BakIstegi baska = bakIstegi(u"bu hikmet ile"_s, 3, u"hikmet"_s);
        QCOMPARE(agsiz([&](quint64 id) { o.servis.bak(id, baska, false, false); }, &SozlukServisi::bakildi)
                     .at(1).value<PencereDurumu>().tur,
                 PencereDurumu::Tur::Ulasilamadi);
        QCOMPARE(agsiz([&](quint64 id) { o.servis.tdvMadde(id, u"ihlas"_s, false, false); }, &SozlukServisi::tdvGeldi)
                     .at(1).value<CevapTuru>(),
                 CevapTuru::Tamam);
        QCOMPARE(agsiz([&](quint64 id) { o.servis.tdvMadde(id, u"baska"_s, false, false); }, &SozlukServisi::tdvGeldi)
                     .at(1).value<CevapTuru>(),
                 CevapTuru::Ulasilamadi);
        QCOMPARE(agsiz([&](quint64 id) { o.servis.kubbealtiMadde(id, u"694355"_s, false); },
                       &SozlukServisi::kubbealtiGeldi)
                     .at(1).value<CevapTuru>(),
                 CevapTuru::Ulasilamadi);
        QTest::qWait(100);
        QCOMPARE(o.sunucu.istekler().size(), istek0);
    }

    void guclu_onbellek_aga_gitmez()
    {
        ServisOrtami o;
        o.bak(o.istek);
        const PencereDurumu b = o.bak(o.istek);
        QVERIFY(b.onbellekten);
        QCOMPARE(o.bakSayisi.load(), 1);
    }

    void sunucu_kaymis_json_firlatmaz()
    {
        ServisOrtami o;
        o.bakHamAyarla(R"({"foo":1})");
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Bulunamadi);
        QVERIFY(!o.servis.onbellek()->var(bakAnahtari(o.istek)));
        o.tdvHamAyarla(R"({"foo":1})");
        QCOMPARE(o.tdv(u"ihlas"_s).first, CevapTuru::Ulasilamadi);
        QVERIFY(!o.servis.onbellek()->var(u"tdv|ihlas"_s));
        o.tdvHamAyarla(R"({"slug":"a","baslik":"A","bolumler":"dizi-degil"})");
        const auto [tur, g] = o.tdv(u"a"_s);
        QCOMPARE(tur, CevapTuru::Tamam);
        QCOMPARE(g.baslik, u"A"_s);
        o.kubHamAyarla(R"({"id":"1","anlamlar":7})");   // başlıksız
        QCOMPARE(o.kub(u"1"_s).first, CevapTuru::Ulasilamadi);
        QVERIFY(!o.servis.onbellek()->var(u"kub|1"_s));
    }

    // Öbek cevabı çevresiyle birlikte, yalnız kesinse saklanır: "yok" ve anlamı karşılaştırılmış madde. Eski denemelerin
    // yapay zekâ metni taşıyabilen kaydı (anahtarı yalnız öbek) okunmaz.
    void ifade_onbellegi()
    {
        using Durum = IfadeSonucu::Durum;
        const BakIstegi obek{u"mevhibe-i sübhaniye"_s, {}, {}, u"bir gün "_s, u" dedi"_s}, baska{obek.kelime, {}, {}, u"ertesi gün "_s, {}};
        QByteArray govde;
        int kod = 200;
        QMutex kilit;
        const auto ayarla = [&](int k, const QByteArray& g) {
            QMutexLocker l(&kilit);
            kod = k;
            govde = g;
        };
        SahteHttpSunucusu sunucu([&](const Istek&) {
            QMutexLocker l(&kilit);
            return Yanit{kod, govde};
        });
        QTemporaryDir dizin;
        SozlukServisi servis([&] { return sunucu.adres(); }, [] { return qint64(1); });
        servis.baslat(dizin.path());
        quint64 sayac = 0;
        const auto sor = [&](const BakIstegi& b, bool ag = true) {
            QSignalSpy spy(&servis, &SozlukServisi::ifadeGeldi);
            servis.ifade(++sayac, b, ag);
            if (spy.isEmpty())
                spy.wait(10000);
            return std::pair{spy.value(0).value(1).value<CevapTuru>(), spy.value(0).value(2).value<IfadeSonucu>()};
        };
        const auto sakli = [&] { return servis.onbellek()->var(ifadeAnahtari(obek)); };

        ayarla(404, "{}");
        QCOMPARE(sor(obek).first, CevapTuru::Yok);   // eski sunucu
        QVERIFY(!sakli());
        ayarla(200, "<html>");
        QCOMPARE(sor(obek).first, CevapTuru::Ulasilamadi);
        const auto maddeli = [](const QByteArray& tdvUyumu, const QByteArray& kubUyumu) {
            return QByteArray(R"({"durum":"madde","tdv":{"id":"a","baslik":"A","tur":"dogrudan")" + tdvUyumu
                              + R"(},"kubbealti":{"id":"7","baslik":"A","yonlendiren":"Gönderen","anlam_sira":1)" + kubUyumu
                              + R"(},"kelime_maddeleri":[{"soz":"a","kubbealti":{"id":"8","baslik":"B","anlam_sira":1,"anlam_yeri":0}}]})");
        };
        const QByteArray uygun = R"(,"uyum":"uygun")", farkli = R"(,"uyum":"baska")", bilinmiyor = R"(,"uyum":"bilinmiyor")";
        for (const QByteArray& g : {QByteArray(R"({"durum":"aranamadi"})"), maddeli({}, {}), maddeli(uygun, bilinmiyor), maddeli({}, farkli)}) {
            ayarla(200, g);
            QCOMPARE(sor(obek).first, CevapTuru::Tamam);
            QVERIFY2(!sakli(), g.constData());
        }
        const auto istek = [&] { return sunucu.istekler().size(); };
        qsizetype n = istek();
        QCOMPARE(sor(obek, false).first, CevapTuru::Ulasilamadi);   // ağ izni yok, önbellek yok
        servis.onbellek()->yaz(u"ifade|mevhibe i sübhaniye"_s, R"({"durum":"aciklandi","aciklama":{"metin":"İhsan."}})", 1, false);
        QCOMPARE(sor(obek, false).first, CevapTuru::Ulasilamadi);
        QCOMPARE(istek(), n);
        ayarla(200, R"({"durum":"yok"})");
        QCOMPARE(sor(obek).second.durum, Durum::Yok);
        QVERIFY(sakli());
        n = istek();
        QCOMPARE(sor(obek).second.durum, Durum::Yok);   // önbellekten
        QCOMPARE(sor(obek, false).second.durum, Durum::Yok);
        QCOMPARE(sor(baska, false).second.durum, Durum::Yok);   // bağlantı yokken başka cümlenin "yok"u da geçer
        QCOMPARE(istek(), n);
        ayarla(200, maddeli(uygun, farkli));
        IfadeSonucu s = sor(baska).second;   // çevresi başka: yeniden sorulur
        QCOMPARE(istek(), n + 1);
        QVERIFY(s.madde.tdv && s.madde.baskaKubbealti && !s.madde.kubbealti);
        s = sor(baska).second;
        QCOMPARE(istek(), n + 1);
        QVERIFY(s.madde.tdv && s.madde.baskaKubbealti);
        QCOMPARE(s.madde.baskaKubbealti->yonlendiren, u"Gönderen"_s);   // saklanan kayıtta da durur
        QCOMPARE(s.madde.kelimeMaddeleri.size(), 1);
        QVERIFY(s.madde.kelimeMaddeleri.first().kubbealti->anlamSira);
        // Bağlantı yokken üçüncü bir cümlede: madde gösterilir ama anlamı bu cümleyle karşılaştırılmamıştır.
        const BakIstegi ucuncu{obek.kelime, {}, {}, u"akşam "_s, {}};
        ayarla(503, "{}");
        for (const bool ag : {false, true}) {
            const auto [tur, b] = sor(ucuncu, ag);
            QCOMPARE(tur, CevapTuru::Tamam);
            QVERIFY(b.madde.tdv && b.madde.kubbealti && !b.madde.baskaKubbealti);
            QCOMPARE(b.madde.tdv->uyum, AnlamUyumu::Bilinmiyor);
            QCOMPARE(b.madde.kubbealti->uyum, AnlamUyumu::Bilinmiyor);
            QVERIFY(!b.madde.kubbealti->anlamSira);
            QCOMPARE(b.madde.kelimeMaddeleri.size(), 1);
            QVERIFY(!b.madde.kelimeMaddeleri.first().kubbealti->anlamSira);
        }
        QVERIFY(!servis.onbellek()->var(ifadeAnahtari(ucuncu)));
        // Başka öbeğin kaydı karışmaz (anahtarın başı aynı olsa da).
        QCOMPARE(sor({u"mevhibe-i sübhaniye eseri"_s, {}, {}, {}, {}}, false).first, CevapTuru::Ulasilamadi);
        QCOMPARE(sor({u"mevhibe-i sübhan"_s, {}, {}, {}, {}}, false).first, CevapTuru::Ulasilamadi);
    }

    // Üstteki mananın altındaki kelimeler önbellekten de aynı gelir; birinin maddesi emin değilse yeniden sorulur.
    void kelime_maddeleri_onbellekten()
    {
        for (const auto& [sayi, emin] : {std::pair{0, true}, {1, true}, {4, true}, {4, false}}) {
            ServisOrtami o;
            QStringList sozler;
            QByteArrayList ogeler;
            for (int i = 0; i < sayi; ++i) {
                sozler << u"s%1"_s.arg(i);
                ogeler << QByteArray(R"({"soz":"sNO","tdv":null,"kubbealti":{"id":"kNO","baslik":"K","giris":"g","emin":EMIN}})")
                              .replace("NO", QByteArray::number(i)).replace("EMIN", emin || i < sayi - 1 ? "true" : "false");
            }
            o.bakHamAyarla(QByteArray(R"({"kelime":"Hz","ifade":"Hz. Ali","tdv":{"id":"ali","baslik":"ALİ","emin":true,"tur":"dogrudan"},"kubbealti":null,"kelime_maddeleri":[OGE]})")
                               .replace("OGE", ogeler.join(',')));
            for (const bool ikinci : {false, true}) {
                const PencereDurumu s = o.bak(o.istek);
                QStringList gelen;
                for (const KelimeMaddesi& m : s.sonuc.kelimeMaddeleri)
                    gelen << m.soz;
                QCOMPARE(gelen, sozler);
                QCOMPARE(s.sonuc.tdv->id, u"ali"_s);
                QCOMPARE(s.onbellekten, ikinci && emin);
            }
            QCOMPARE(o.bakSayisi.load(), emin ? 1 : 2);
        }
    }

    // Basılan kelimenin maddesi yok, tamlamanın öbür kelimesininki var: gösterilir ve saklanır.
    void yalniz_oteki_kelimenin_maddesi()
    {
        ServisOrtami o;
        o.bakHamAyarla(R"({"kelime":"Hz","ifade":null,"tdv":null,"kubbealti":null,"kelime_maddeleri":[{"soz":"Ali","tdv":null,"kubbealti":{"id":"5","baslik":"K","giris":"g","emin":true}}]})");
        for (const bool onbellekten : {false, true}) {
            const PencereDurumu s = o.bak(o.istek);
            QCOMPARE(s.tur, PencereDurumu::Tur::Sonuc);
            QCOMPARE(s.sonuc.kelimeMaddeleri.size(), 1);
            QCOMPARE(s.onbellekten, onbellekten);
        }
        QCOMPARE(o.bakSayisi.load(), 1);
    }

    // ---------------------------------------------------------------- anahtar sunucunun baktığı geniş çevreyi taşır

    static BakIstegi abdullah(const QString& devami)
    {
        const QString metin = u"Dün Hazreti Abdullah b. Ebû %1 geldi"_s.arg(devami);
        return bakIstegi(metin, int(metin.indexOf(u"Abdullah")), u"Abdullah"_s);
    }
    static QByteArray kisi(const QByteArray& id)
    {
        return QByteArray(R"({"kelime":"Abdullah","ifade":"Abdullah b. Ebû","yontem":"yz","tdv":{"id":"ID","baslik":"ID","ozet":"o","emin":true,"tur":"dogrudan"},"kubbealti":null,"kelime_maddeleri":[{"soz":"Abdullah","tdv":null,"kubbealti":{"id":"k1","baslik":"ABDULLAH","emin":true,"anlam_sira":2,"anlam_yeri":1,"anlamlar":[{"sira":1,"metin":"a"},{"sira":2,"metin":"b"}]}}]})").replace("ID", id);
    }

    void devami_baska_olan_ad_yeniden_sorulur()
    {
        ServisOrtami o;
        for (const bool onbellekten : {false, true})
            for (const auto& [id, ad] : {std::pair{"bekir", u"Bekir"_s}, {"evfa", u"Evfâ"_s}}) {
                o.bakHamAyarla(kisi(id));
                const PencereDurumu s = o.bak(abdullah(ad));
                QCOMPARE(s.sonuc.tdv->id, QString::fromLatin1(id));
                QCOMPARE(s.onbellekten, onbellekten);
            }
        QCOMPARE(o.bakSayisi.load(), 2);
    }

    // Bağlantı yokken yakın çevresi aynı olan kayıt gösterilir ama bu cümleyle karşılaştırılmamıştır; öyle saklanmaz.
    void cevrimdisi_dar_kayit_karsilastirilmamis()
    {
        ServisOrtami o;
        o.bakHamAyarla(kisi("bekir"));
        o.bak(abdullah(u"Bekir"_s));
        o.kapat();
        for (int i = 0; i < 2; ++i) {
            const PencereDurumu s = o.bak(abdullah(u"Evfâ"_s));
            QCOMPARE(s.tur, PencereDurumu::Tur::Sonuc);
            QVERIFY(s.onbellekten);
            const QList<PencereSatiri> l = pencereSatirlari(s, {}, false, 0, 0);
            QCOMPARE(l.first().baslik, u"bekir"_s);
            QCOMPARE(l.first().dipnot, KARSILASTIRILAMADI);
            QCOMPARE(l.last().dipnot, KARSILASTIRILAMADI);
            QCOMPARE(l.last().anlamlar, (QStringList{u"1. a"_s, u"2. b"_s}));   // hangi anlamın uyduğu bu cümle için bilinmez
            QVERIFY(!obekSatirlari({{u"Abdullah"_s, s}}, {}, ObekAramasi::Sorulamadi, {}).first().emin);
        }
        const QList<PencereSatiri> ayni = pencereSatirlari(o.bak(abdullah(u"Bekir"_s)), {}, false, 0, 0);
        QVERIFY(ayni.first().dipnot.isEmpty() && ayni.last().dipnot.isEmpty());
        QCOMPARE(ayni.last().anlamlar, (QStringList{u"2. b"_s, u"1. a"_s}));
        // Yakın çevresi de başkaysa ya da başka kelimeyse kayıt onun değildir.
        QCOMPARE(o.bak(bakIstegi(u"Yarın Abdullah gelir"_s, 6, u"Abdullah"_s)).tur, PencereDurumu::Tur::Ulasilamadi);
        BakIstegi baska = abdullah(u"Bekir"_s);
        baska.kelime = u"Abdu"_s;
        QCOMPARE(o.bak(baska).tur, PencereDurumu::Tur::Ulasilamadi);
    }

    // ---------------------------------------------------------------- emin olmayan cevap saklı emin kaydı ezmez

    void emin_olmayan_cevap_eski_emin_kaydi_ezmez()
    {
        ServisOrtami o;
        const QByteArray bosKural = fikstur(u"bak-bos"_s);
        for (const QByteArray& cevap : {zayif(), bosKural, QByteArray(bosKural).replace("\"kural\"", "\"aranamadi\"")}) {
            const QString eski = eskiKayit(o);
            o.bakHamAyarla(cevap);
            const PencereDurumu s = o.bak(o.istek);
            QVERIFY2(s.tur == PencereDurumu::Tur::Sonuc && s.sonuc.tdv->id == u"hertz"_s && s.onbellekten, cevap.constData());
            QCOMPARE(pencereSatirlari(s, {}, false, 0, 0).first().dipnot, KARSILASTIRILAMADI);
            QVERIFY(o.servis.onbellek()->var(eski));
            QVERIFY(!o.servis.onbellek()->var(bakAnahtari(o.istek)));
        }
        o.bakHamAyarla({});   // emin cevap gelince yerine geçer
        QCOMPARE(o.bak(o.istek).sonuc.tdv->id, u"ihlas"_s);
        QVERIFY(!o.servis.onbellek()->var(eskiKayitAnahtari(o)));
    }

    // Yapay zekâ cevap verdiyse (yontem yz; sunucu aynı cevabı ikinci soruşta "onbellek" diye verir) eski sürümün kaydı ("Hz." → HERTZ) emin olmayan cevabın da önüne geçmez; bu sürümün
    // emin kaydı yine geçer.
    void yapay_zekanin_emin_olmayan_cevabi_eski_surumun_yerine_gecer()
    {
        for (const QByteArray yontem : {"\"yz\"", "\"onbellek\""}) {
            const QByteArray yz = zayif().replace("\"kural\"", yontem);
            QVERIFY(yz.contains(yontem));
            ServisOrtami o;
            const QString eski = eskiKayit(o);
            o.bakHamAyarla(yz);
            const PencereDurumu s = o.bak(o.istek);
            QCOMPARE(s.tur, PencereDurumu::Tur::Sonuc);
            QCOMPARE(s.sonuc.tdv->id, u"ihlas"_s);
            QVERIFY(!s.onbellekten && !s.karsilastirilmadi);
            QVERIFY(!o.servis.onbellek()->var(eski));
            o.kapat();
            QCOMPARE(o.bak(o.istek).sonuc.tdv->id, u"ihlas"_s);

            ServisOrtami y;
            eskiKayit(y);
            y.bakHamAyarla(yz);
            QSignalSpy spy(&y.servis, &SozlukServisi::bakildi);
            y.servis.bak(++y.sayac, y.istek, false);
            y.servis.onbellek()->yaz(bakAnahtari(y.istek), R"({"kelime":"ihlâs","tdv":{"id":"emin-olan","baslik":"E","tur":"dogrudan","emin":true},"kubbealti":null})", 1, false);
            QVERIFY(spy.wait(10000));
            QCOMPARE(spy.first().at(1).value<PencereDurumu>().sonuc.tdv->id, u"emin-olan"_s);
        }
    }

    // Saklı kayıt da emin değilse korunacak bir şey yok: yenisi gösterilir.
    void emin_olmayan_eski_kaydin_yerine_yenisi_gecer()
    {
        ServisOrtami o;
        o.servis.onbellek()->yaz(eskiKayitAnahtari(o), R"({"kelime":"ihlâs","tdv":{"id":"hertz","baslik":"HERTZ","tur":"dogrudan","emin":false},"kubbealti":null})", 1, false);
        o.bakHamAyarla(zayif());
        QCOMPARE(o.bak(o.istek).sonuc.tdv->id, u"ihlas"_s);
        QVERIFY(!o.servis.onbellek()->var(eskiKayitAnahtari(o)));
    }

    // Arama kutusu (çevresi boş): başlığı kesin kelimeyi sunucu yapay zekâya sormaz, `kural` cevabı emindir ve yerine geçer.
    void cumlesiz_aramada_emin_kural_cevabi_eskisinin_yerine_gecer()
    {
        ServisOrtami o;
        o.istek = istekYap(u"ihlâs"_s);
        const QString eski = eskiKayit(o);
        QCOMPARE(eski, u"bak||ihlâs|"_s);
        QCOMPARE(o.bak(o.istek).sonuc.tdv->id, u"ihlas"_s);
        QVERIFY(!o.servis.onbellek()->var(eski));
    }

    // İstek yoldayken aynı bakışın emin cevabı saklandıysa sonradan gelen emin olmayan onu ezmez.
    void yoldayken_saklanan_emin_kayit_ezilmez()
    {
        for (const QByteArray& cevap : {zayif(), fikstur(u"bak-bos"_s)}) {
            ServisOrtami o;
            o.bakHamAyarla(cevap);
            QSignalSpy spy(&o.servis, &SozlukServisi::bakildi);
            o.servis.bak(++o.sayac, o.istek, false);
            QVERIFY(spy.isEmpty());
            o.servis.onbellek()->yaz(bakAnahtari(o.istek), R"({"kelime":"ihlâs","tdv":{"id":"emin-olan","baslik":"E","tur":"dogrudan","emin":true},"kubbealti":null})", 1, false);
            QVERIFY(spy.wait(10000));
            const PencereDurumu s = spy.first().at(1).value<PencereDurumu>();
            QCOMPARE(s.tur, PencereDurumu::Tur::Sonuc);
            QCOMPARE(s.sonuc.tdv->id, u"emin-olan"_s);
            QVERIFY(pencereSatirlari(s, {}, false, 0, 0).first().dipnot.isEmpty());
            QCOMPARE(o.bak(o.istek).sonuc.tdv->id, u"emin-olan"_s);
        }
    }

    // ---------------------------------------------------------------- önceki sürümün kayıtları (anahtarı sürümsüz)

    void eski_surum_kaydi_emin_de_olsa_sunucuya_sorulur()
    {
        ServisOrtami o;
        const QString eski = eskiKayit(o);
        o.servis.onbellek()->yaz(u"tdv|hertz"_s, "{}", 1, false);
        const PencereDurumu s = o.bak(o.istek);
        QCOMPARE(s.sonuc.tdv->id, u"ihlas"_s);
        QVERIFY(!s.onbellekten);
        QVERIFY(!o.servis.onbellek()->var(eski));
        QVERIFY(o.servis.onbellek()->var(u"tdv|hertz"_s));   // madde önbelleği durur
        QVERIFY(o.bak(o.istek).onbellekten);
        QCOMPARE(o.bakSayisi.load(), 1);
    }

    void eski_surum_kaydi_sunucuya_ulasilamayinca_gosterilir_ve_kalir()
    {
        ServisOrtami o;
        const QString eski = eskiKayit(o);
        const auto eskisi = [&](const PencereDurumu& s) {
            return s.tur == PencereDurumu::Tur::Sonuc && s.onbellekten && s.sonuc.tdv && s.sonuc.tdv->id == u"hertz"_s
                   && pencereSatirlari(s, {}, false, 0, 0).first().dipnot == KARSILASTIRILAMADI   // hangi cümlede sorulduğu bilinmez
                   && o.servis.onbellek()->var(eski);
        };
        o.bakDurumAyarla(503);
        QVERIFY(eskisi(o.bak(o.istek)));
        o.bakHamAyarla("<html>vekil</html>");
        QVERIFY(eskisi(o.bak(o.istek)));
        QVERIFY(o.bakSayisi.load() >= 2);   // önce sunucuya soruldu
        o.kapat();
        QVERIFY(eskisi(o.bak(o.istek)));
        // Ağ izni yok: sorulmadan eskisi.
        QSignalSpy spy(&o.servis, &SozlukServisi::bakildi);
        o.servis.bak(++o.sayac, o.istek, false, false);
        QCOMPARE(spy.size(), 1);
        QVERIFY(eskisi(spy.first().at(1).value<PencereDurumu>()));
    }

    void eski_surum_kaydi_sunucu_bulamayinca_silinir()
    {
        for (const int kod : {200, 404}) {
            ServisOrtami o;
            const QString eski = eskiKayit(o);
            o.bakHamAyarla(fikstur(u"bak-bos"_s).replace("\"kural\"", "\"yz\""));
            o.bakDurumAyarla(kod);
            QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Bulunamadi);
            QVERIFY(!o.servis.onbellek()->var(eski));
        }
    }

    // Eski kaydın yerine yenisi geçer: sınırdaki önbellekten başka kayıt düşmez.
    void eski_surum_kaydi_yenilenince_baska_kayit_budanmaz()
    {
        ServisOrtami o;
        SozlukOnbellegi& onbellek = *o.servis.onbellek();
        for (int i = 1; i < SozlukOnbellegi::SINIR; ++i)
            onbellek.yaz(u"kub|%1"_s.arg(i), "{}", i, false);
        o.saat = 100000;
        const QString eski = eskiKayit(o, 5000);
        QCOMPARE(o.bak(o.istek).sonuc.tdv->id, u"ihlas"_s);
        QVERIFY(!onbellek.var(eski));
        QVERIFY(onbellek.var(u"kub|1"_s));
        QCOMPARE(onbellek.sayi(false), SozlukOnbellegi::SINIR);
    }

    void eski_surum_ifade_kaydi()
    {
        using Durum = IfadeSonucu::Durum;
        const BakIstegi obek{u"mevhibe-i sübhaniye"_s, {}, {}, u"bir gün "_s, u" dedi"_s};
        const auto baskaCumle = [&](const QString& sol) { return BakIstegi{obek.kelime, {}, {}, sol, {}}; };
        const auto eskiAnahtar = [](const BakIstegi& b) {
            return u"ifade|"_s + gucluAnahtar(b.kelime) + u'|' + gucluAnahtar(b.genisSol) + u'|' + gucluAnahtar(b.genisSag);
        };
        const auto madde = [](const QByteArray& id, const QByteArray& uyum) {
            return QByteArray(R"({"durum":"madde","tdv":null,"kubbealti":{"id":"<id>","baslik":"A","uyum":"<uyum>"}})")
                .replace("<id>", id).replace("<uyum>", uyum);
        };
        QByteArray govde;
        int kod = 503;
        QMutex kilit;
        const auto ayarla = [&](int k, const QByteArray& g) {
            QMutexLocker l(&kilit);
            kod = k;
            govde = g;
        };
        SahteHttpSunucusu sunucu([&](const Istek&) {
            QMutexLocker l(&kilit);
            return Yanit{kod, govde};
        });
        struct Cevap {
            CevapTuru tur;
            IfadeSonucu s;
            QString kub() const { return s.madde.kubbealti ? s.madde.kubbealti->id : QString(); }
        };
        quint64 sayac = 0;
        const auto sor = [&](SozlukServisi& servis, const BakIstegi& b, bool ag = true) {
            QSignalSpy spy(&servis, &SozlukServisi::ifadeGeldi);
            servis.ifade(++sayac, b, ag);
            if (spy.isEmpty())
                spy.wait(10000);
            return Cevap{spy.value(0).value(1).value<CevapTuru>(), spy.value(0).value(2).value<IfadeSonucu>()};
        };
        const auto kur = [&](SozlukServisi& servis, const QTemporaryDir& dizin, const BakIstegi& b) {
            servis.baslat(dizin.path());
            servis.onbellek()->yaz(eskiAnahtar(b), madde("0", "uygun"), 1, false);
        };
        const auto adres = [&] { return sunucu.adres(); };
        const auto saat = [] { return qint64(1); };

        // Ulaşılamayınca: aynı cümlede olduğu gibi, başka cümlede karşılaştırılmamış; kayıt kalır.
        {
            QTemporaryDir dizin;
            SozlukServisi servis(adres, saat);
            kur(servis, dizin, obek);
            for (const bool ag : {true, false}) {
                const Cevap ayni = sor(servis, obek, ag), baska = sor(servis, baskaCumle(u"ertesi gün "_s), ag);
                QCOMPARE(ayni.kub(), u"0"_s);
                QCOMPARE(ayni.s.madde.kubbealti->uyum, AnlamUyumu::Uygun);
                QCOMPARE(baska.kub(), u"0"_s);
                QCOMPARE(baska.s.madde.kubbealti->uyum, AnlamUyumu::Bilinmiyor);
            }
            QVERIFY(servis.onbellek()->var(eskiAnahtar(obek)));
        }
        // Sunucunun cevabı eskisinin yerine geçer; aranamadıysa ya da uç yoksa eski kayıt durur.
        struct Vaka { int kod; QByteArray govde; bool kalir; };
        for (const Vaka& v : {Vaka{200, madde("9", "uygun"), false}, Vaka{200, madde("9", "bilinmiyor"), false},
                              Vaka{200, R"({"durum":"yok"})", false}, Vaka{200, R"({"durum":"aranamadi"})", true}, Vaka{404, "{}", true}}) {
            QTemporaryDir dizin;
            SozlukServisi servis(adres, saat);
            kur(servis, dizin, obek);
            ayarla(v.kod, v.govde);
            const qsizetype n = sunucu.istekler().size();
            QVERIFY2(sor(servis, obek).kub() != u"0"_s, v.govde.constData());
            QCOMPARE(sunucu.istekler().size(), n + 1);
            QVERIFY2(servis.onbellek()->var(eskiAnahtar(obek)) == v.kalir, v.govde.constData());
        }
        // Ağ yokken başka cümlede: yeni sürümün cevabı ("yok" da olsa) eski sürümün maddesinden önce gelir.
        QTemporaryDir dizin;
        SozlukServisi servis(adres, saat);
        kur(servis, dizin, baskaCumle(u"eski gün "_s));
        ayarla(200, R"({"durum":"yok"})");
        QCOMPARE(sor(servis, obek).s.durum, Durum::Yok);
        const Cevap c = sor(servis, baskaCumle(u"üçüncü gün "_s), false);
        QCOMPARE(c.tur, CevapTuru::Tamam);
        QCOMPARE(c.s.durum, Durum::Yok);
    }

    void bozuk_onbellek_satiri_firlatmaz()
    {
        ServisOrtami o;
        o.servis.onbellek()->yaz(bakAnahtari(o.istek), "<html>bozuk", 1, false);
        const PencereDurumu b = o.bak(o.istek);   // bozuk satır = ıska; ağdan düzgün sonuç
        QCOMPARE(b.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(!b.onbellekten);
        o.servis.onbellek()->yaz(u"tdv|ihlas"_s, "bozuk", 1, false);
        QCOMPARE(o.tdv(u"ihlas"_s).first, CevapTuru::Tamam);   // ağdan
        o.servis.onbellek()->yaz(u"tdv|x"_s, "bozuk", 1, false);
        o.servis.onbellek()->yaz(u"kub|x"_s, "[]", 1, false);
        o.kapat();
        QCOMPARE(o.tdv(u"x"_s).first, CevapTuru::Ulasilamadi);
        QCOMPARE(o.kub(u"x"_s).first, CevapTuru::Ulasilamadi);
    }

    void madde_onbellekli()
    {
        ServisOrtami o;
        const auto [tur, g] = o.tdv(u"ihlas"_s);
        QCOMPARE(tur, CevapTuru::Tamam);
        QCOMPARE(g.baslik, u"İHLÂS"_s);
        QVERIFY(g.ogeler.size() > 3);
        QCOMPARE(g.ogeler.first().tur, TdvOgesi::Tur::Tanim);
        const auto [ktur, k] = o.kub(u"694355"_s);
        QCOMPARE(ktur, CevapTuru::Tamam);
        QVERIFY(k.anlamlar.size() >= 3);
        QVERIFY(!o.servis.onbellek()->sabitMi(u"kub|694355"_s));
        o.kapat();
        QCOMPARE(o.tdv(u"ihlas"_s).second.baslik, u"İHLÂS"_s);
        QCOMPARE(o.kub(u"694355"_s).second.baslik, u"İHLÂS"_s);
        QCOMPARE(o.tdv(u"baska"_s).first, CevapTuru::Ulasilamadi);
        o.ac();
        o.tdvDurumAyarla(404);
        QCOMPARE(o.tdv(u"yok"_s).first, CevapTuru::Yok);
    }

    // Kök: dolu cevap saklanır ve çevrimdışı da gelir; boş cevap saklanmaz (sonraki veri dosyasında kök gelebilir). Eski sunucu, bozuk
    // cevap, ağ izni yokken ve ulaşılamazken boş liste.
    void kokler_onbellegi()
    {
        ServisOrtami o;
        QVERIFY(o.kok(u"401"_s).isEmpty());   // eski sunucu: 404
        o.kokHamAyarla(fikstur(u"kok-bos"_s));
        QVERIFY(o.kok(u"401"_s).isEmpty());
        QVERIFY(!o.servis.onbellek()->var(u"kok1|401"_s));
        o.kokHamAyarla("<html>giris</html>");
        QVERIFY(o.kok(u"401"_s).isEmpty());
        o.kokHamAyarla(fikstur(u"kok-zincir"_s));
        QVERIFY(o.kok(u"401"_s, false).isEmpty());   // ağ izni yok
        const int once = o.kokSayisi.load();
        QCOMPARE(o.kok(u"401"_s).size(), 2);
        QCOMPARE(o.kokSayisi.load(), once + 1);
        QVERIFY(o.servis.onbellek()->var(u"kok1|401"_s));
        QVERIFY(!o.servis.onbellek()->sabitMi(u"kok1|401"_s));
        o.kapat();
        const QList<KokMaddesi> l = o.kok(u"401"_s);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l.first().baslik, u"GÖZLÜK"_s);
        QCOMPARE(o.kokSayisi.load(), once + 1);
        QVERIFY(o.kok(u"402"_s).isEmpty());
        o.ac();
        o.servis.onbellek()->yaz(u"kok1|403"_s, "bozuk", 1, false);
        QCOMPARE(o.kok(u"403"_s).size(), 2);
    }

    // Kelime kartının manası: önbellekteki madde; yoksa önbellekteki bakış sonucunun aynı anlamları; yoksa (izinliyse) sunucu.
    void kart_manasi_once_onbellekten()
    {
        ServisOrtami o;
        const auto mana = [&o](const QString& id, bool ag) {
            QSignalSpy spy(&o.servis, &SozlukServisi::kubbealtiGeldi);
            o.servis.kubbealtiMana(77, id, {}, ag);
            if (spy.isEmpty() && !spy.wait(10000))
                qFatal("mana gelmedi");
            return std::pair(spy.first().at(1).value<CevapTuru>(), spy.first().at(2).value<KubbealtiMadde>());
        };
        QCOMPARE(mana(u"694355"_s, false).first, CevapTuru::Ulasilamadi);   // hiçbir yerde yok, ağ istenmedi

        // Kelimeye bakılmış: sonuç önbellekte. Çevrimdışıyken bütün anlamlar sözlükteki gibi.
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Sonuc);
        o.kapat();
        const KubbealtiOzet beklenen = *sozluk_json::bak(fikstur(u"bak-ihlas"_s)).kubbealti;
        for (const bool ag : {false, true}) {
            const auto [tur, m] = mana(u"694355"_s, ag);
            QCOMPARE(tur, CevapTuru::Tamam);
            QCOMPARE(m.id, u"694355"_s);
            QCOMPARE(m.baslik, beklenen.baslik);
            QCOMPARE(m.giris, beklenen.giris);
            QVERIFY(!m.anlamlar.isEmpty());
            QCOMPARE(m.anlamlar.size(), beklenen.anlamlar.size());
            for (qsizetype i = 0; i < m.anlamlar.size(); ++i)
                QCOMPARE(m.anlamlar.at(i).metin, beklenen.anlamlar.at(i).metin);
        }
        QCOMPARE(mana(u"69435"_s, true).first, CevapTuru::Ulasilamadi);   // kimliğin parçası eşleşmez
        // Sunucudan gelen madde önbelleğe girer, sonra çevrimdışı da odur.
        o.ac();
        o.kubHamAyarla(R"({"id":"5","baslik":"BEŞ","arapca":null,"gramer":null,"giris":"beş giriş","anlamlar":[],"url":"u"})");
        QCOMPARE(mana(u"5"_s, true).second.giris, std::optional(u"beş giriş"_s));
        o.kapat();
        QCOMPARE(mana(u"5"_s, false).second.baslik, u"BEŞ"_s);
    }

    // Telefonla aynı (TekrarDeposuTest): öbeğin ve tümcedeki öbür kelimelerin maddeleri de saklı cevaplardadır; anahtarın
    // önekine sürüm eklenebilir. Bozuk, boş ve başka maddeli kayıt örtmez; madde kayıtları bakış kaydı değildir.
    void kart_manasi_obekten_ve_kelime_maddelerinden()
    {
        ServisOrtami o;
        o.kapat();
        const auto kayit = [&o](const QString& anahtar, const QString& json, qint64 erisim = 1) {
            o.servis.onbellek()->yaz(anahtar, json.toUtf8(), erisim, false);
        };
        const auto k = [](const QString& id) {
            return uR"({"id":"%1","baslik":"M%1","giris":"mana %1","anlamlar":[]})"_s.arg(id);
        };
        const auto giris = [&o](const QString& id) {
            QSignalSpy spy(&o.servis, &SozlukServisi::kubbealtiGeldi);
            o.servis.kubbealtiMana(78, id, {}, false);
            if (spy.isEmpty() && !spy.wait(10000))
                qFatal("mana gelmedi");
            return spy.first().at(2).value<KubbealtiMadde>().giris.value_or(u"yok"_s);
        };
        kayit(u"ifade|a b||"_s, uR"({"ifade":"a b","durum":"madde","tdv":null,"kubbealti":%1})"_s.arg(k(u"20"_s)));
        kayit(u"ifade2|e f||"_s, uR"({"ifade":"e f","durum":"madde","tdv":null,"kubbealti":%1})"_s.arg(k(u"21"_s)));
        kayit(u"bak2||c|"_s, uR"({"kelime":"c","tdv":null,"kubbealti":null,"digerleri":{"kubbealti":[{"id":"40","baslik":"M40"}]},)"
                             uR"("kelime_maddeleri":[{"soz":"c","tdv":null,"kubbealti":%1},7,{"soz":"d","tdv":null,"kubbealti":%2}]})"_s
                                 .arg(k(u"30"_s), k(u"31"_s)));
        kayit(u"bak||bozuk|"_s, uR"({"kubbealti":{"id":"5",)"_s, 9);
        kayit(u"bak||bos|"_s, uR"({"tdv":null,"kubbealti":{"id":"5","baslik":"X","giris":" ","anlamlar":[]}})"_s, 8);
        kayit(u"bak||baska|"_s, uR"({"tdv":null,"kubbealti":{"id":"55","baslik":"X","giris":"yanlış 5","anlamlar":[]}})"_s, 7);
        QCOMPARE(giris(u"5"_s), u"yok"_s);
        kayit(u"bak||dolu|"_s, uR"({"tdv":null,"kubbealti":%1})"_s.arg(k(u"5"_s)));
        for (const QString& id : {u"5"_s, u"20"_s, u"21"_s, u"30"_s, u"31"_s})
            QCOMPARE(giris(id), u"mana "_s + id);
        QCOMPARE(giris(u"40"_s), u"yok"_s);
        kayit(u"tdv|60"_s, uR"({"kubbealti":%1})"_s.arg(k(u"60"_s)));
        QCOMPARE(giris(u"60"_s), u"yok"_s);
    }

    void tdv_acilinca_sabitlenir()
    {
        ServisOrtami o;
        o.tdv(u"ihlas"_s, false);
        QVERIFY(!o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));
        o.servis.sabitle(u"tdv|ihlas"_s, true);
        QVERIFY(o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));
        o.servis.sabitle(u"tdv|kitap"_s, true);   // henüz indirilmemiş: etkisiz
        o.tdv(u"kitap"_s, true);                   // açılmış madde indirilince sabit yazılır
        QVERIFY(o.servis.onbellek()->sabitMi(u"tdv|kitap"_s));
    }

    void gizli_madde_yeniden_indirilince_sabitlenmez()
    {
        ServisOrtami o;
        o.tdv(u"ihlas"_s, true);
        QVERIFY(o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));
        o.servis.sabitle(u"tdv|ihlas"_s, false);   // listeden çıkar
        o.servis.onbellek()->sil(u"tdv|ihlas"_s);
        o.tdv(u"ihlas"_s, false);                  // gizli: tdvAcildi false
        QVERIFY(o.servis.onbellek()->var(u"tdv|ihlas"_s));
        QVERIFY(!o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));
        o.servis.sabitle(u"tdv|ihlas"_s, true);    // yeniden açıldı
        QVERIFY(o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));
    }

    // Uçuştaki madde için istenen sabitleme hatırlanır ve yanıt yazılırken uygulanır (büyük pencere açılışı ya da
    // listeden çıkarma madde inerken gelirse kaybolmaz); uçuş bitince unutulur.
    void ucustaki_maddeye_sabitleme_yanitla_yazilir()
    {
        ServisOrtami o;
        QSignalSpy tdv(&o.servis, &SozlukServisi::tdvGeldi);
        o.servis.tdvMadde(++o.sayac, u"ihlas"_s, false);   // uçuşta (yanıt olay döngüsünde gelir)
        o.servis.sabitle(u"tdv|ihlas"_s, true);
        QVERIFY(tdv.wait(5000));
        QCOMPARE(tdv.last().at(1).value<CevapTuru>(), CevapTuru::Tamam);
        QVERIFY(o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));

        // Tersi: sabit istenmiş madde inerken listeden çıkarıldı → sabit yazılmaz.
        o.servis.tdvMadde(++o.sayac, u"kitap"_s, true);
        o.servis.sabitle(u"tdv|kitap"_s, false);
        QVERIFY(tdv.wait(5000));
        QVERIFY(o.servis.onbellek()->var(u"tdv|kitap"_s));
        QVERIFY(!o.servis.onbellek()->sabitMi(u"tdv|kitap"_s));

        // Uçuş bitti: bekleyen sabitleme kalmaz (sonraki indirme kendi sabitini yazar).
        o.servis.onbellek()->sil(u"tdv|ihlas"_s);
        QCOMPARE(o.tdv(u"ihlas"_s, false).first, CevapTuru::Tamam);
        QVERIFY(!o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));

        // Uçuşta başarısız olan isteğin bekleyen sabitlemesi de düşer.
        o.tdvDurumAyarla(500);
        o.servis.onbellek()->sil(u"tdv|ihlas"_s);
        o.servis.tdvMadde(++o.sayac, u"ihlas"_s, false);
        o.servis.sabitle(u"tdv|ihlas"_s, true);
        QVERIFY(tdv.wait(5000));
        QVERIFY(tdv.last().at(1).value<CevapTuru>() != CevapTuru::Tamam);
        o.tdvDurumAyarla(200);
        QCOMPARE(o.tdv(u"ihlas"_s, false).first, CevapTuru::Tamam);
        QVERIFY(!o.servis.onbellek()->sabitMi(u"tdv|ihlas"_s));
    }

    void kayitsiz_bakis_onbellegi_kullanir()
    {
        ServisOrtami o;
        const PencereDurumu a = o.bak(o.istek, true);
        QCOMPARE(a.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(!a.onbellekten);
        const PencereDurumu b = o.bak(o.istek, true);
        QCOMPARE(b.tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(b.onbellekten);
        QCOMPARE(o.bakSayisi.load(), 1);
        // Kayıtlı bakış da aynı önbelleği kullanır.
        QVERIFY(o.bak(o.istek, false).onbellekten);
        QCOMPARE(o.bakSayisi.load(), 1);
    }

    void bos_kelime_bulunamadi()
    {
        ServisOrtami o;
        QCOMPARE(o.bak(istekYap(u"  "_s)).tur, PencereDurumu::Tur::Bulunamadi);
        QCOMPARE(o.bakSayisi.load(), 0);
    }

    void onbelleksiz_servis_ag_ile_calisir()
    {
        ServisOrtami o(true);   // önbellek açılamaz
        QVERIFY(!o.servis.onbellek()->acik());
        QCOMPARE(o.bak(o.istek).tur, PencereDurumu::Tur::Sonuc);
        QVERIFY(!o.bak(o.istek).onbellekten);
        QCOMPARE(o.bakSayisi.load(), 2);
    }

    // ---------------------------------------------------------------- iş parçacığı (Review Focus)

    void asili_sunucu_gui_yi_bekletmez()
    {
        SahteHttpSunucusu asili([](const Istek&) {
            Yanit y;
            y.yanitsiz = true;
            return y;
        });
        QTemporaryDir d;
        VekilDurdurucu durdurucu;
        SozlukVekili* v = SozlukVekili::ornek();
        v->adresAyarla([&] { return asili.adres(); });
        v->baslat(d.path());
        QVERIFY(v->servis());
        QCOMPARE(v->servis()->thread()->objectName(), u"kelam-sozluk"_s);
        QVERIFY(v->servis()->thread() != QThread::currentThread());

        QSignalSpy bakildi(v, &SozlukVekili::bakildi);
        int tik = 0;
        QTimer gui;
        gui.setTimerType(Qt::PreciseTimer);
        gui.setInterval(16);
        connect(&gui, &QTimer::timeout, this, [&] { ++tik; });
        gui.start();
        const quint64 ilk = v->bak(bakIstegi(u"bu ihlâs ile"_s, 3, u"ihlâs"_s), false);
        const quint64 ikinci = v->bak(bakIstegi(u"bu ihlâs ile"_s, 9, u"ile"_s), false);
        QVERIFY(ilk != 0 && ikinci > ilk);
        QTest::qWait(2000);
        gui.stop();
        QVERIFY2(tik >= 60, qPrintable(QString::number(tik)));   // ~125 beklenir; CI yükü payı
        QCOMPARE(bakildi.count(), 0);   // asılı: cevap yok
        QCOMPARE(asili.istekler().size(), 2);

        // Durdurma süren istekleri keser: 20 sn'lik okuma süresini beklemez; cevap gelmez.
        QElapsedTimer t;
        t.start();
        v->durdur();
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        QVERIFY(!v->calisiyor());
        QTest::qWait(50);
        QCOMPARE(bakildi.count(), 0);
        // Durmuşken istek Ulaşılamadı döner (çağrıdan sonra).
        const quint64 ucuncu = v->bak(bakIstegi(u"ihlâs"_s, 0, u"ihlâs"_s), false);
        QCOMPARE(bakildi.count(), 0);
        QVERIFY(bakildi.wait(2000));
        QCOMPARE(bakildi.first().at(0).toULongLong(), ucuncu);
        QCOMPARE(bakildi.first().at(1).value<PencereDurumu>().tur, PencereDurumu::Tur::Ulasilamadi);
    }

    void buyuk_tdv_maddesi_is_parcaciginda_hazirlanir()
    {
        const QByteArray madde = buyukMadde();
        QVERIFY(madde.size() >= 200 * 1024);
        SahteHttpSunucusu sunucu([&](const Istek& i) {
            return i.yol == "/v1/tdv/buyuk" ? Yanit{200, madde} : Yanit{404, "{}"};
        });
        QTemporaryDir d;
        VekilDurdurucu durdurucu;
        SozlukVekili* v = SozlukVekili::ornek();
        v->adresAyarla([&] { return sunucu.adres(); });
        v->baslat(d.path());
        QVERIFY(v->servis());
        // tdvGorunumu tdvGeldi'yi yayan işlevde çağrılır: yayan iş parçacığı onu hazırlayan iş parçacığıdır.
        QString hazirlayan;
        connect(v->servis(), &SozlukServisi::tdvGeldi, v->servis(),
                [&hazirlayan] { hazirlayan = QThread::currentThread()->objectName(); }, Qt::DirectConnection);
        QSignalSpy geldi(v, &SozlukVekili::tdvGeldi);
        int tik = 0;
        QTimer gui;
        gui.setTimerType(Qt::PreciseTimer);
        gui.setInterval(16);
        connect(&gui, &QTimer::timeout, this, [&] { ++tik; });
        gui.start();
        const quint64 istek = v->tdvMadde(u"buyuk"_s);
        QTest::qWait(2000);
        gui.stop();
        QVERIFY(geldi.count() == 1 || geldi.wait(10000));
        QVERIFY2(tik >= 60, qPrintable(QString::number(tik)));   // ~125 beklenir; CI yükü payı
        QCOMPARE(hazirlayan, u"kelam-sozluk"_s);
        QCOMPARE(geldi.first().at(0).toULongLong(), istek);
        QCOMPARE(geldi.first().at(1).value<CevapTuru>(), CevapTuru::Tamam);
        const TdvGorunumu g = geldi.first().at(2).value<TdvGorunumu>();
        QCOMPARE(g.baslik, u"BÜYÜK"_s);
        QVERIFY2(g.ogeler.size() > 1000, qPrintable(QString::number(g.ogeler.size())));
        QCOMPARE(g.ogeler.at(1).tur, TdvOgesi::Tur::Muellif);
        QVERIFY(g.ogeler.at(2).duz.startsWith(u"Paragraf 0: ihlâs kelimesi"_s));
    }

    // Vekil: TDV maddesinin sabitliği görünen özetten (açılmış ve gizli değil); madde açılınca / listeden çıkınca
    // önbellekteki sabitlik değişir.
    void vekil_tdv_sabitligi_ozetten()
    {
        QTemporaryDir veriDizini;
        SahteHttpSunucusu sunucu([](const Istek& i) {
            return i.yol.startsWith("/v1/tdv/") ? Yanit{200, fikstur(u"tdv-ihlas"_s)} : Yanit{404, "{}"};
        });
        QTemporaryDir d;
        VeriVekili* veri = VeriVekili::ornek();
        VekilDurdurucu durdurucu{veri};
        veri->baslat(veriDizini.path());
        QVERIFY(QTest::qWaitFor([veri] { return veri->hazir(); }, 10000));
        SozlukVekili* v = SozlukVekili::ornek();
        v->adresAyarla([&] { return sunucu.adres(); });
        v->baslat(d.path());
        const auto sabitMi = [v](const QString& anahtar) {
            bool sonuc = false;
            QMetaObject::invokeMethod(v->servis(), [&] { sonuc = v->servis()->onbellek()->sabitMi(anahtar); },
                                      Qt::BlockingQueuedConnection);
            return sonuc;
        };
        QSignalSpy geldi(v, &SozlukVekili::tdvGeldi);
        v->tdvMadde(u"ihlas"_s);
        QVERIFY(geldi.wait(5000));
        QVERIFY(!sabitMi(u"tdv|ihlas"_s));
        v->maddeAcildi(u"tdv"_s, u"ihlas"_s);   // büyük pencere: sayı +1, önbellek sabit
        QVERIFY(sabitMi(u"tdv|ihlas"_s));
        v->listedenCikar(u"ihlas"_s);
        QVERIFY(!sabitMi(u"tdv|ihlas"_s));
        v->maddeAcildi(u"tdv"_s, u"kitap"_s);   // açılmış, henüz indirilmemiş
        QVERIFY(v->ozet().tdvAcildi(u"kitap"_s));
        v->tdvMadde(u"kitap"_s);
        QVERIFY(geldi.wait(5000));
        QVERIFY(sabitMi(u"tdv|kitap"_s));
    }

    // Büyük pencere (Android BuyukPencere.kt "say, sonra yükle"): maddeYukle(say) önce açılışı sayar (iyimser yazım,
    // TDV'de sabitleme), SONRA maddeyi ister; böylece istek zaten sabit = true taşır. Saymadan yeniden yükleme
    // (yenidenDene) sayıyı değiştirmez.
    void buyuk_pencere_once_sayar_sonra_yukler()
    {
        QTemporaryDir veriDizini;
        SahteHttpSunucusu sunucu([](const Istek& i) {
            if (i.yol.startsWith("/v1/tdv/"))
                return Yanit{200, fikstur(u"tdv-ihlas"_s)};
            if (i.yol.startsWith("/v1/kubbealti/"))
                return Yanit{200, fikstur(u"kubbealti-694355"_s)};
            return Yanit{404, "{}"};
        });
        QTemporaryDir d;
        VeriVekili* veri = VeriVekili::ornek();
        VekilDurdurucu durdurucu{veri};
        veri->baslat(veriDizini.path());
        QVERIFY(QTest::qWaitFor([veri] { return veri->hazir(); }, 10000));
        SozlukVekili* v = SozlukVekili::ornek();
        v->adresAyarla([&] { return sunucu.adres(); });
        v->baslat(d.path());
        QVERIFY(v->servis());
        // Servisin aldığı madde istekleri (anahtar, sabit), geliş sırasıyla (GUI'ye kuyruklanır).
        QList<std::pair<QString, bool>> istenen;
        connect(v->servis(), &SozlukServisi::maddeIstendi, this,
                [&istenen](const QString& anahtar, bool sabit) { istenen.append({anahtar, sabit}); });
        const auto sabitMi = [v](const QString& anahtar) {
            bool sonuc = false;
            QMetaObject::invokeMethod(v->servis(), [&] { sonuc = v->servis()->onbellek()->sabitMi(anahtar); },
                                      Qt::BlockingQueuedConnection);
            return sonuc;
        };
        QSignalSpy tdv(v, &SozlukVekili::tdvGeldi);
        QSignalSpy kub(v, &SozlukVekili::kubbealtiGeldi);
        using Istem = std::pair<QString, bool>;

        const quint64 a = v->maddeYukle(u"tdv"_s, u"ihlas"_s, true);
        QCOMPARE(v->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);   // sayım istekten önce, hemen
        QVERIFY(tdv.wait(5000));
        QCOMPARE(tdv.first().at(0).toULongLong(), a);
        QCOMPARE(tdv.first().at(1).value<CevapTuru>(), CevapTuru::Tamam);
        QTRY_COMPARE(istenen.size(), 1);
        QCOMPARE(istenen.first(), Istem(u"tdv|ihlas"_s, true));   // istek sabit: sayım önceydi
        QVERIFY(sabitMi(u"tdv|ihlas"_s));

        // Saymadan yeniden yükleme: sayı aynı.
        const quint64 b = v->maddeYukle(u"tdv"_s, u"ihlas"_s, false);
        QVERIFY(tdv.wait(5000));
        QCOMPARE(tdv.at(1).at(0).toULongLong(), b);
        QCOMPARE(v->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);

        // Hiç açılmamış madde saymadan: sabit değil.
        istenen.clear();
        v->maddeYukle(u"tdv"_s, u"kitap"_s, false);
        QVERIFY(tdv.wait(5000));
        QTRY_COMPARE(istenen.size(), 1);
        QCOMPARE(istenen.first(), Istem(u"tdv|kitap"_s, false));
        QCOMPARE(v->acilisSayisi(u"tdv"_s, u"kitap"_s), 0);
        QVERIFY(!sabitMi(u"tdv|kitap"_s));

        // Kubbealtı: sayılır, hiç sabit değil.
        istenen.clear();
        const quint64 c = v->maddeYukle(u"kubbealti"_s, u"694355"_s, true);
        QCOMPARE(v->acilisSayisi(u"kubbealti"_s, u"694355"_s), 1);
        QVERIFY(kub.wait(5000));
        QCOMPARE(kub.first().at(0).toULongLong(), c);
        QCOMPARE(kub.first().at(1).value<CevapTuru>(), CevapTuru::Tamam);
        QTRY_COMPARE(istenen.size(), 1);
        QCOMPARE(istenen.first(), Istem(u"kub|694355"_s, false));

        // Bilinmeyen site ya da boş kimlik: istek yok, kimlik 0.
        QCOMPARE(v->maddeYukle(u"lugatim"_s, u"x"_s, true), quint64(0));
        QCOMPARE(v->maddeYukle(u"tdv"_s, QString(), true), quint64(0));
    }

    void vekil_nabzi_sagliktan()
    {
        std::atomic<int> durum{200};
        SahteHttpSunucusu sunucu([&](const Istek& i) {
            return i.yol == "/v1/saglik" ? Yanit{durum.load(), R"({"tdv":true})"} : Yanit{404, "{}"};
        });
        QTemporaryDir d;
        VekilDurdurucu durdurucu;
        SozlukVekili* v = SozlukVekili::ornek();
        v->adresAyarla([&] { return sunucu.adres(); });
        v->baslat(d.path());
        QSignalSpy degisti(v, &SozlukVekili::baglantiDegisti);
        v->nabizBaslat();
        QVERIFY(QTest::qWaitFor([v] { return v->baglanti() == SozlukNabzi::Var; }, 5000));
        QVERIFY(degisti.count() >= 1);
        v->nabizDurdur();
        // Sabitlenmiş bağlantı (--ekran-al) nabızla değişmez.
        v->baglantiSabitle(SozlukNabzi::Yok);
        QCOMPARE(v->baglanti(), int(SozlukNabzi::Yok));
        v->nabizBaslat();
        QTest::qWait(200);
        QCOMPARE(v->baglanti(), int(SozlukNabzi::Yok));
        v->nabizDurdur();
        // Durmuş sözlük iş parçacığında yoklama başarısızdır (çağrıdan sonra).
        v->durdur();
    }

    // ---------------------------------------------------------------- nabız

    void ilk_basari_bagli()
    {
        SahteYokla y;
        SozlukNabzi n(y.islev(), 20000);
        QSignalSpy degisti(&n, &SozlukNabzi::durumDegisti);
        QCOMPARE(n.durum(), int(SozlukNabzi::Bilinmiyor));
        n.baslat();
        QCOMPARE(y.cagrilar.size(), 1);   // hemen yoklar
        QCOMPARE(n.durum(), int(SozlukNabzi::Bilinmiyor));
        y.cevapla(true);
        QCOMPARE(n.durum(), int(SozlukNabzi::Var));
        QCOMPARE(degisti.count(), 1);
    }

    void tek_hata_durumu_degistirmez()
    {
        SahteYokla y;
        SozlukNabzi n(y.islev(), 10);
        n.baslat();
        y.cevapla(false);
        QCOMPARE(n.durum(), int(SozlukNabzi::Bilinmiyor));
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(true);
        QCOMPARE(n.durum(), int(SozlukNabzi::Var));
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(false);
        QCOMPARE(n.durum(), int(SozlukNabzi::Var));
    }

    void iki_hata_yok()
    {
        SahteYokla y;
        SozlukNabzi n(y.islev(), 10);
        QSignalSpy degisti(&n, &SozlukNabzi::durumDegisti);
        n.baslat();
        y.cevapla(false);
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(false);
        QCOMPARE(n.durum(), int(SozlukNabzi::Yok));
        QCOMPARE(SozlukNabzi::KIRMIZI_ESIGI, 2);
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(false);
        QCOMPARE(n.durum(), int(SozlukNabzi::Yok));
        QCOMPARE(degisti.count(), 1);   // aynı duruma yeniden geçiş sinyal vermez
    }

    void geri_gelince_bagli()
    {
        SahteYokla y;
        SozlukNabzi n(y.islev(), 10);
        n.baslat();
        y.cevapla(false);
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(false);
        QCOMPARE(n.durum(), int(SozlukNabzi::Yok));
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(true);
        QCOMPARE(n.durum(), int(SozlukNabzi::Var));
        // Başarı hata sayacını sıfırlar: tek hata yine değiştirmez.
        QVERIFY(y.sonrakiniBekle());
        y.cevapla(false);
        QCOMPARE(n.durum(), int(SozlukNabzi::Var));
    }

    void aralik_20sn()
    {
        SahteYokla y;
        SozlukNabzi n(y.islev());
        QCOMPARE(n.aralikMs(), 20000);
        n.baslat();
        QCOMPARE(n.kalanMs(), -1);   // cevap beklenirken sonraki yoklama kurulmaz (üst üste binmez)
        y.cevapla(true);
        QCOMPARE(y.cagrilar.size(), 1);
        // QTimer (CoarseTimer) %5 kayabilir.
        QVERIFY2(n.kalanMs() > 19000 && n.kalanMs() <= 21000, qPrintable(QString::number(n.kalanMs())));

        // Kısa aralıkla: sonraki yoklama cevaptan aralık kadar sonra; cevap gelmedikçe yenisi yok.
        SahteYokla k;
        SozlukNabzi kisa(k.islev(), 50);
        kisa.baslat();
        QTest::qWait(150);
        QCOMPARE(k.cagrilar.size(), 1);
        QElapsedTimer t;
        t.start();
        k.cevapla(true);
        QVERIFY(k.sonrakiniBekle());
        QVERIFY2(t.elapsed() >= 45, qPrintable(QString::number(t.elapsed())));
    }

    void durunca_gec_cevap_yok_sayilir()
    {
        SahteYokla y;
        SozlukNabzi n(y.islev(), 10);
        n.baslat();
        n.durdur();
        QVERIFY(!n.calisiyor());
        y.cevapla(true);
        QCOMPARE(n.durum(), int(SozlukNabzi::Bilinmiyor));
        QTest::qWait(50);
        QCOMPARE(y.cagrilar.size(), 1);   // durmuşken yoklamaz
        // Yeniden başlarken durum Bilinmiyor'dan başlar ve hemen yoklar.
        n.baslat();
        QCOMPARE(y.cagrilar.size(), 2);
        y.cevapla(true);
        QCOMPARE(n.durum(), int(SozlukNabzi::Var));
        n.durdur();
        n.baslat();
        QCOMPARE(n.durum(), int(SozlukNabzi::Bilinmiyor));
        n.baslat();   // çalışırken etkisiz
        QCOMPARE(y.cagrilar.size(), 3);
    }

private:
    // Sahte sözlük sunucusu + servis (sınamanın iş parçacığında; uygulamada servis "kelam-sozluk"tadır).
    struct ServisOrtami {
        QTemporaryDir dizin;
        QMutex kilit;
        QByteArray bakHam, tdvHam, kubHam, kokHam;   // boşsa fikstür (kök: 404)
        std::atomic<int> kokSayisi{0};
        int bakDurum = 200, tdvDurum = 200;
        std::atomic<int> bakSayisi{0};
        std::atomic<qint64> saat{1000};
        SahteHttpSunucusu sunucu{[this](const Istek& i) { return isle(i); }};
        QUrl adres = sunucu.adres();
        QUrl kapali = kapaliAdres();
        bool kapaliMi = false;
        SozlukServisi servis{[this] { return kapaliMi ? kapali : adres; }, [this] { return saat.fetch_add(1); },
                             SozlukSureleri{2000, 5000, 10000}};
        BakIstegi istek = bakIstegi(u"bu ihlâs ile"_s, 3, u"ihlâs"_s);
        quint64 sayac = 0;

        explicit ServisOrtami(bool onbelleksiz = false)
        {
            if (onbelleksiz) {
                QFile engel(dizin.filePath(u"engel"_s));
                if (!engel.open(QIODevice::WriteOnly))
                    qFatal("engel dosyası yazılamadı");
                servis.baslat(dizin.filePath(u"engel"_s));
            } else {
                servis.baslat(dizin.path());
            }
        }
        Yanit isle(const Istek& i)
        {
            QMutexLocker k(&kilit);
            if (i.yol == "/v1/bak") {
                ++bakSayisi;
                return Yanit{bakDurum, bakHam.isNull() ? fikstur(u"bak-ihlas"_s) : bakHam};
            }
            if (i.yol.startsWith("/v1/tdv/"))
                return Yanit{tdvDurum, tdvHam.isNull() ? fikstur(u"tdv-ihlas"_s) : tdvHam};
            if (i.yol.startsWith("/v1/kubbealti/"))
                return Yanit{200, kubHam.isNull() ? fikstur(u"kubbealti-694355"_s) : kubHam};
            if (i.yol.startsWith("/v1/kok/") && !kokHam.isNull()) {
                ++kokSayisi;
                return Yanit{200, kokHam};
            }
            return Yanit{404, "{}"};
        }
        void kokHamAyarla(const QByteArray& h)
        {
            QMutexLocker k(&kilit);
            kokHam = h;
        }
        QList<KokMaddesi> kok(const QString& id_, bool ag = true)
        {
            QSignalSpy spy(&servis, &SozlukServisi::koklerGeldi);
            const quint64 id = ++sayac;
            servis.kokler(id, id_, ag);
            if (spy.isEmpty() && !spy.wait(10000))
                qFatal("koklerGeldi gelmedi");
            if (spy.first().at(0).toULongLong() != id)
                qFatal("istek kimliği yanlış");
            return spy.first().at(1).value<QList<KokMaddesi>>();
        }
        void bakHamAyarla(const QByteArray& h)
        {
            QMutexLocker k(&kilit);
            bakHam = h;
            bakDurum = 200;
        }
        void bakDurumAyarla(int d)
        {
            QMutexLocker k(&kilit);
            bakDurum = d;
        }
        void tdvHamAyarla(const QByteArray& h)
        {
            QMutexLocker k(&kilit);
            tdvHam = h;
        }
        void tdvDurumAyarla(int d)
        {
            QMutexLocker k(&kilit);
            tdvDurum = d;
        }
        void kubHamAyarla(const QByteArray& h)
        {
            QMutexLocker k(&kilit);
            kubHam = h;
        }
        void kapat() { kapaliMi = true; }
        void ac() { kapaliMi = false; }

        PencereDurumu bak(const BakIstegi& b, bool kayitsiz = false)
        {
            QSignalSpy spy(&servis, &SozlukServisi::bakildi);
            const quint64 id = ++sayac;
            servis.bak(id, b, kayitsiz);
            if (spy.isEmpty() && !spy.wait(10000))
                qFatal("bakildi gelmedi");
            if (spy.first().at(0).toULongLong() != id)
                qFatal("istek kimliği yanlış");
            return spy.first().at(1).value<PencereDurumu>();
        }
        std::pair<CevapTuru, TdvGorunumu> tdv(const QString& slug, bool sabit = false)
        {
            QSignalSpy spy(&servis, &SozlukServisi::tdvGeldi);
            const quint64 id = ++sayac;
            servis.tdvMadde(id, slug, sabit);
            if (spy.isEmpty() && !spy.wait(10000))
                qFatal("tdvGeldi gelmedi");
            if (spy.first().at(0).toULongLong() != id)
                qFatal("istek kimliği yanlış");
            return {spy.first().at(1).value<CevapTuru>(), spy.first().at(2).value<TdvGorunumu>()};
        }
        std::pair<CevapTuru, KubbealtiMadde> kub(const QString& id_)
        {
            QSignalSpy spy(&servis, &SozlukServisi::kubbealtiGeldi);
            const quint64 id = ++sayac;
            servis.kubbealtiMadde(id, id_);
            if (spy.isEmpty() && !spy.wait(10000))
                qFatal("kubbealtiGeldi gelmedi");
            if (spy.first().at(0).toULongLong() != id)
                qFatal("istek kimliği yanlış");
            return {spy.first().at(1).value<CevapTuru>(), spy.first().at(2).value<KubbealtiMadde>()};
        }
    };

    // Önceki sürümün sakladığı, iki sözlükte de "emin" ama yanlış bakış; anahtarını döndürür.
    static QString eskiKayitAnahtari(const ServisOrtami& o)
    {
        return u"bak|"_s + gucluAnahtar(o.istek.sol) + u'|' + gucluAnahtar(o.istek.kelime) + u'|' + gucluAnahtar(o.istek.sag);
    }
    static QString eskiKayit(ServisOrtami& o, qint64 erisim = 1)
    {
        const QString anahtar = eskiKayitAnahtari(o);
        o.servis.onbellek()->yaz(anahtar, R"({"kelime":"ihlâs","tdv":{"id":"hertz","baslik":"HERTZ","tur":"dogrudan","emin":true},"kubbealti":null})",
                                 erisim, false);
        return anahtar;
    }

private slots:
    // ---- Kayıtsız kip (Okur Sunum) ----

    // Kip açılmadan gövdeler bugünküyle aynıdır ve sağlık sorulmaz.
    void kayitsiz_kip_ontanimda_kapali()
    {
        SahteHttpSunucusu s([](const Istek&) { return Yanit{200, fikstur(u"bak-ihlas"_s)}; });
        SozlukIstemci i([&] { return s.adres(); });
        QCOMPARE(bekle([&](auto g) { i.bak(istekYap(u"ihlas"_s), g); }).tur, CevapTuru::Tamam);
        QCOMPARE(s.istekler().size(), 1);
        QCOMPARE(s.istekler().first().govde,
                 QByteArray(R"({"genis_sag":"","genis_sol":"","kelime":"ihlas","sag":"","sol":"","surum":2})"));
    }

    // Sunucu "kayitsiz": true demeden hiçbir mana isteği gitmez; deyince hepsi gider ve gövdeler işaretlidir. Aynı anda
    // istenenler tek sağlık isteğini paylaşır, sonrakiler sormaz.
    void kayitsiz_kip_once_saglik()
    {
        SahteHttpSunucusu s([](const Istek& i) {
            return i.yol == "/v1/saglik" ? Yanit{200, R"({"durum":"ok","kayitsiz":true})", false, false, 60}
                                         : Yanit{200, fikstur(u"bak-ihlas"_s)};
        });
        SozlukIstemci i([&] { return s.adres(); });
        QList<SozlukIstemci::KayitsizDestek> bildirilen;
        i.kayitsizAc([&](SozlukIstemci::KayitsizDestek d) { bildirilen << d; });
        int gelen = 0;
        const auto say = [&](CevapTuru t, const QByteArray&) { gelen += t == CevapTuru::Tamam; };
        i.bak(istekYap(u"ihlas"_s), say);
        i.ifade(istekYap(u"ihlas ve takva"_s), say);
        i.tdvMadde(u"ihlas"_s, say);
        i.kubbealtiMadde(u"7"_s, say);
        QCOMPARE(gelen, 0);
        QTRY_COMPARE(gelen, 4);
        QCOMPARE(bekle([&](auto g) { i.bak(istekYap(u"takva"_s), g); }).tur, CevapTuru::Tamam);
        const QList<Istek> l = s.istekler();
        QCOMPARE(l.size(), 6);
        QCOMPARE(l.first().yol, QByteArray("/v1/saglik"));
        int saglik = 0;
        for (const Istek& x : l) {
            saglik += x.yol == "/v1/saglik";
            if (x.yontem == "POST")
                QCOMPARE(QJsonDocument::fromJson(x.govde).object().value(u"kayitsiz"_s), QJsonValue(true));
        }
        QCOMPARE(saglik, 1);
        QCOMPARE(bildirilen, QList{SozlukIstemci::KayitsizDestek::Var});
    }

    void kayitsiz_kip_destek_yoksa_istek_gitmez_data()
    {
        QTest::addColumn<int>("durum");
        QTest::addColumn<QByteArray>("saglik");
        QTest::addColumn<bool>("bilinir");   // sunucu cevap verdi: desteklemediği bilinir
        QTest::newRow("alan yok") << 200 << QByteArray(R"({"durum":"ok"})") << true;
        QTest::newRow("false") << 200 << QByteArray(R"({"kayitsiz":false})") << true;
        QTest::newRow("dizge") << 200 << QByteArray(R"({"kayitsiz":"true"})") << true;
        QTest::newRow("HTML") << 200 << QByteArray("<html>giris</html>") << false;
        QTest::newRow("503") << 503 << QByteArray("{}") << false;
    }
    void kayitsiz_kip_destek_yoksa_istek_gitmez()
    {
        QFETCH(int, durum);
        QFETCH(QByteArray, saglik);
        QFETCH(bool, bilinir);
        SahteHttpSunucusu s([&](const Istek& i) {
            return i.yol == "/v1/saglik" ? Yanit{durum, saglik} : Yanit{200, fikstur(u"bak-ihlas"_s)};
        });
        SozlukIstemci i([&] { return s.adres(); });
        i.kayitsizAc();
        QCOMPARE(bekle([&](auto g) { i.bak(istekYap(u"ihlas"_s), g); }).tur, CevapTuru::Ulasilamadi);
        QCOMPARE(bekle([&](auto g) { i.tdvMadde(u"ihlas"_s, g); }).tur, CevapTuru::Ulasilamadi);
        QCOMPARE(i.kayitsizDestek(), bilinir ? SozlukIstemci::KayitsizDestek::Yok : SozlukIstemci::KayitsizDestek::Bilinmiyor);
        for (const Istek& x : s.istekler())
            QCOMPARE(x.yol, QByteArray("/v1/saglik"));
    }

    // Kabul kalıcı değildir: sağlık (nabız) artık bildirmiyorsa, sunucuya ulaşılamazsa ya da adres değişirse yeniden sorulur.
    void kayitsiz_kip_kabul_duser()
    {
        std::atomic_bool destekli = true, kopar = false;
        const auto isle = [&](const Istek& i) {
            if (kopar)
                return Yanit{200, "{}", false, true};
            if (i.yol == "/v1/saglik")
                return Yanit{200, destekli ? R"({"kayitsiz":true})" : R"({"durum":"ok"})"};
            return Yanit{200, fikstur(u"bak-ihlas"_s)};
        };
        SahteHttpSunucusu s(isle), s2(isle);
        QUrl adres = s.adres();
        SozlukIstemci i([&] { return adres; });
        i.kayitsizAc();
        const auto bak = [&] { return bekle([&](auto g) { i.bak(istekYap(u"ihlas"_s), g); }).tur; };
        QCOMPARE(bak(), CevapTuru::Tamam);
        destekli = false;
        QVERIFY(saglikBekle(i));   // nabız: sunucu ayakta ama eski sürüm
        QCOMPARE(i.kayitsizDestek(), SozlukIstemci::KayitsizDestek::Yok);
        QCOMPARE(bak(), CevapTuru::Ulasilamadi);
        destekli = true;
        QCOMPARE(bak(), CevapTuru::Tamam);   // "yok" da kalıcı değil: her istekte yeniden sorulur
        kopar = true;
        QCOMPARE(bak(), CevapTuru::Ulasilamadi);
        QCOMPARE(i.kayitsizDestek(), SozlukIstemci::KayitsizDestek::Bilinmiyor);
        kopar = false;
        adres = s2.adres();
        QCOMPARE(bak(), CevapTuru::Tamam);
        QCOMPARE(s2.istekler().first().yol, QByteArray("/v1/saglik"));
    }

    void kayitsiz_kip_kesilince_bekleyen_cevaplanmaz()
    {
        SahteHttpSunucusu s([](const Istek&) { return Yanit{200, R"({"kayitsiz":true})", false, false, 100}; });
        SozlukIstemci i([&] { return s.adres(); });
        i.kayitsizAc();
        bool geldi = false;
        i.bak(istekYap(u"ihlas"_s), [&](CevapTuru, const QByteArray&) { geldi = true; });
        QTRY_COMPARE(s.istekler().size(), 1);
        i.hepsiniKes();
        QTest::qWait(200);
        QVERIFY(!geldi);
        QCOMPARE(s.istekler().size(), 1);
    }

    // Vekilin kayıtsız başlangıcı: önbellek yalnız bellekte (diske dosya yazılmaz, aynı kelime yine ağsız gelir), istekler
    // işaretli, destek durumu özellik olarak görünür. Öntanımlı baslat'ta durum hep 0'dır.
    void kayitsiz_vekil_diske_yazmaz()
    {
        std::atomic_bool destekli = true;
        SahteHttpSunucusu s([&](const Istek& i) {
            if (i.yol == "/v1/saglik")
                return Yanit{200, destekli ? R"({"kayitsiz":true})" : R"({"durum":"ok"})"};
            return Yanit{200, fikstur(i.yol.startsWith("/v1/kok/") ? u"kok-acik"_s : u"bak-ihlas"_s)};
        });
        QTemporaryDir dizin;
        const QString eski = QDir::currentPath();
        QVERIFY(QDir::setCurrent(dizin.path()));
        const auto geri = qScopeGuard([&] { QDir::setCurrent(eski); });
        SozlukVekili& v = *SozlukVekili::ornek();
        v.durdur();
        v.adresAyarla([&] { return s.adres(); });
        QCOMPARE(v.kayitsizDestek(), 0);
        QSignalSpy destek(&v, &SozlukVekili::kayitsizDestekDegisti), bakildi(&v, &SozlukVekili::bakildi);
        v.kayitsizBaslat();
        v.bak(istekYap(u"ihlas"_s), false);
        QTRY_COMPARE(bakildi.size(), 1);
        QCOMPARE(bakildi[0][1].value<PencereDurumu>().tur, PencereDurumu::Tur::Sonuc);
        QTRY_COMPARE(v.kayitsizDestek(), 1);
        QCOMPARE(destek.size(), 1);
        v.bak(istekYap(u"ihlas"_s), false);
        QTRY_COMPARE(bakildi.size(), 2);
        QVERIFY(bakildi[1][1].value<PencereDurumu>().onbellekten);
        QCOMPARE(s.istekler().size(), 2);   // sağlık + tek bakış
        // Kök de yalnız bellekte saklanır.
        QSignalSpy kokler(&v, &SozlukVekili::koklerGeldi);
        v.kokler(u"101"_s);
        QTRY_COMPARE(kokler.size(), 1);
        QCOMPARE(kokler[0][1].value<QList<KokMaddesi>>().size(), 1);
        v.kokler(u"101"_s);
        QTRY_COMPARE(kokler.size(), 2);
        QCOMPARE(kokler[1][1].value<QList<KokMaddesi>>().size(), 1);
        QCOMPARE(s.istekler().size(), 3);
        v.durdur();
        QCOMPARE(v.kayitsizDestek(), 0);
        const QStringList kalan = QDir(dizin.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        QVERIFY2(kalan.isEmpty(), qPrintable("bellek içi önbellek diske dosya bıraktı: "_L1 + kalan.join(u' ')));
        destekli = false;
        v.kayitsizBaslat();
        v.bak(istekYap(u"ihlas"_s), false);
        QTRY_COMPARE(bakildi.size(), 3);
        QCOMPARE(bakildi[2][1].value<PencereDurumu>().tur, PencereDurumu::Tur::Ulasilamadi);
        QTRY_COMPARE(v.kayitsizDestek(), 2);
        v.durdur();
    }

private:
    static QByteArray zayif()
    {
        QByteArray j = fikstur(u"bak-ihlas"_s);
        const qsizetype i = j.indexOf("\"emin\":true");
        return j.replace(i, 11, "\"emin\":false");
    }

    // Elle sürülen yoklama: her çağrının geri çağrısı saklanır, sınama cevaplar.
    struct SahteYokla {
        QList<std::function<void(bool)>> cagrilar;
        int cevaplanan = 0;
        std::function<void(std::function<void(bool)>)> islev()
        {
            return [this](std::function<void(bool)> geri) { cagrilar << std::move(geri); };
        }
        void cevapla(bool b)
        {
            QVERIFY(cevaplanan < cagrilar.size());
            cagrilar[cevaplanan++](b);
        }
        bool sonrakiniBekle()
        {
            return QTest::qWaitFor([this] { return cagrilar.size() > cevaplanan; }, 2000);
        }
    };
};

QTEST_MAIN(TestSozlukIstemci)
#include "tst_sozluk_istemci.moc"
