// HttpEsitlemeSunucusu: tel sözleşmesi (server/forest_server.py) sahte bir HTTP sunucusuna karşı.

#include <QtTest>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>

#include <atomic>
#include <thread>

#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/plan/PlanAlici.h"
#include "yardimci/SahteHttpSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {
const QString TOKEN = u"tok-gizli-123"_s;
const QString H1 = u"1764600000000-0000-0123456789abcdef0123456789abcdef"_s;

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
QJsonObject nesne(const QByteArray& b) { return QJsonDocument::fromJson(b).object(); }
} // namespace

class TstEsitlemeHttp : public QObject {
    Q_OBJECT

private slots:
    // Okur sunucusuna giden hiçbir istek yönlendirme izlemez (Qt 6 varsayılanı başka kökene de izlerdi): belirteç başka
    // ana makineye gitmez, 3xx sunucu hatasıdır. Eşitleme, plan ve kayıt istemcilerinin üçünde de.
    void yonlendirme_izlenmez()
    {
        SahteHttpSunucusu ikinci([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"changes"_s, QJsonArray{}}, {u"next"_s, 0}, {u"more"_s, false},
                                                       {u"epoch"_s, 1}})};
        });
        const QByteArray hedef = ikinci.adres().resolved(QUrl(u"baska"_s)).toEncoded();
        for (const int kod : {301, 302, 303, 307, 308}) {
            SahteHttpSunucusu sunucu([kod, hedef](const SahteHttpSunucusu::Istek&) {
                SahteHttpSunucusu::Yanit y{kod, "{}"};
                y.basliklar = {{"Location", hedef}};
                return y;
            });
            HttpEsitlemeSunucusu esitleme(sunucu.adres(), TOKEN);
            HttpPlanSunucusu plan(sunucu.adres(), TOKEN);
            KayitIstemcisi kayit(sunucu.adres());
            const std::function<void()> cagrilar[] = {
                [&] { esitleme.cek(0); },
                [&] { esitleme.hesapDurumu(); },
                [&] { plan.gelenKutusu(); },
                [&] { kayit.kayitOl({u"12345678"_s, 1, u"anahtar"_s, u"kurulum"_s}); },
            };
            for (const auto& cagri : cagrilar) {
                try {
                    cagri();
                    QFAIL(qPrintable(u"%1 kabul edildi"_s.arg(kod)));
                } catch (const SunucuHatasi& h) {
                    QCOMPARE(h.durum, kod);
                }
            }
            QCOMPARE(sunucu.istekler().size(), 4);
        }
        QVERIFY(ikinci.istekler().isEmpty());
    }

    void push_govdesi()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"results"_s, QJsonArray{
                QJsonObject{{u"ns"_s, u"kitap"_s}, {u"key"_s, u"a"_s}, {u"accepted"_s, true}, {u"seq"_s, 7}},
                QJsonObject{{u"ns"_s, u"kitap"_s}, {u"key"_s, u"b"_s}, {u"accepted"_s, false}, {u"seq"_s, 3},
                            {u"doc"_s, QJsonObject{{u"rafta"_s, false}}}, {u"hlc"_s, H1}, {u"deleted"_s, false}}}},
                {u"epoch"_s, 2}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        const GonderYaniti y = http.gonder({
            GidenDegisiklik{u"kitap"_s, u"a"_s, QJsonObject{{u"isFavorite"_s, true}}, H1, false},
            GidenDegisiklik{u"kitap"_s, u"b"_s, std::nullopt, H1, true},
        });
        const auto istekler = sunucu.istekler();
        QCOMPARE(istekler.size(), 1);
        const auto& i = istekler[0];
        QCOMPARE(i.yontem, "POST");
        QCOMPARE(i.yol, "/v1/sync/push");
        QCOMPARE(i.basliklar.value("authorization"), ("Bearer " + TOKEN).toUtf8());
        QVERIFY(i.basliklar.value("content-type").startsWith("application/json"));
        const QJsonObject g = nesne(i.govde);
        QCOMPARE(g.keys(), QStringList{u"changes"_s});
        const QJsonArray d = g.value(u"changes"_s).toArray();
        QCOMPARE(d.size(), 2);
        for (const QJsonValue& v : d) {
            QStringList anahtarlar = v.toObject().keys();
            anahtarlar.sort();
            QCOMPARE(anahtarlar, (QStringList{u"deleted"_s, u"doc"_s, u"hlc"_s, u"key"_s, u"ns"_s}));
        }
        QCOMPARE(d[0].toObject().value(u"doc"_s).toObject().value(u"isFavorite"_s), QJsonValue(true));
        QCOMPARE(d[0].toObject().value(u"deleted"_s), QJsonValue(false));
        QVERIFY(d[1].toObject().value(u"doc"_s).isNull());
        QCOMPARE(d[1].toObject().value(u"deleted"_s), QJsonValue(true));
        QCOMPARE(d[1].toObject().value(u"hlc"_s).toString(), H1);

        QCOMPARE(y.epoch, 2);
        QCOMPARE(y.sonuclar.size(), 2);
        QVERIFY(y.sonuclar[0].kabul);
        QCOMPARE(y.sonuclar[0].seq, 7);
        QVERIFY(!y.sonuclar[0].kazanan);
        QVERIFY(!y.sonuclar[1].kabul);
        QVERIFY(y.sonuclar[1].kazanan);
        QCOMPARE(y.sonuclar[1].kazanan->hlc, H1);
        QCOMPARE(y.sonuclar[1].kazanan->seq, 3);
        QCOMPARE(y.sonuclar[1].kazanan->doc->value(u"rafta"_s), QJsonValue(false));
    }

    void pull_ayrisir()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"changes"_s, QJsonArray{
                QJsonObject{{u"ns"_s, u"kitap"_s}, {u"key"_s, u"a"_s}, {u"doc"_s, QJsonObject{{u"x"_s, 1}}},
                            {u"hlc"_s, H1}, {u"deleted"_s, false}, {u"seq"_s, 11}},
                QJsonObject{{u"ns"_s, u"not"_s}, {u"key"_s, u"b"_s}, {u"doc"_s, QJsonValue::Null},
                            {u"hlc"_s, H1}, {u"deleted"_s, true}, {u"seq"_s, 12}},
                QJsonObject{{u"ns"_s, u"koy"_s}, {u"key"_s, u"c"_s}, {u"doc"_s, QJsonArray{1, 2}},
                            {u"hlc"_s, H1}, {u"deleted"_s, false}, {u"seq"_s, 13}}}},
                {u"next"_s, 13}, {u"more"_s, true}, {u"epoch"_s, 4}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        const CekYaniti y = http.cek(10, 1000);
        QCOMPARE(sunucu.istekler().at(0).yontem, "GET");
        QCOMPARE(sunucu.istekler().at(0).yol, "/v1/sync/pull?since=10&limit=1000");
        QCOMPARE(y.next, 13);
        QVERIFY(y.more);
        QCOMPARE(y.epoch, 4);
        QCOMPARE(y.degisiklikler.size(), 3);
        QCOMPARE(y.degisiklikler[0].doc->value(u"x"_s).toInt(), 1);
        QCOMPARE(y.degisiklikler[0].seq, 11);
        QVERIFY(y.degisiklikler[1].silindi);
        QVERIFY(!y.degisiklikler[1].doc);
        QVERIFY(!y.degisiklikler[2].silindi);   // nesne olmayan belge: boş belge, silinmemiş (motor düşürür)
        QVERIFY(!y.degisiklikler[2].doc);
    }

    void blob_base64_gidip_gelir()
    {
        const QByteArray veri("\x00\x01\xffkapak", 8);
        const QString sha = u"ab"_s.repeated(32);
        QByteArray saklanan;
        SahteHttpSunucusu sunucu([&](const SahteHttpSunucusu::Istek& i) {
            if (i.yontem == "PUT") {
                saklanan = QByteArray::fromBase64(nesne(i.govde).value(u"data"_s).toString().toLatin1());
                return SahteHttpSunucusu::Yanit{200, json({{u"sha256"_s, sha}, {u"size"_s, 8}})};
            }
            return SahteHttpSunucusu::Yanit{200, json({{u"data"_s, QString::fromLatin1(saklanan.toBase64())}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        http.blobKoy(sha, veri);
        QCOMPARE(saklanan, veri);
        QCOMPARE(sunucu.istekler().at(0).yol, ("/v1/sync/blob/" + sha).toUtf8());
        QCOMPARE(http.blobAl(sha), std::optional<QByteArray>(veri));
        QCOMPARE(sunucu.istekler().at(1).yontem, "GET");
    }

    void blob_404_bos()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{404, json({{u"error"_s, u"not_found"_s}, {u"message"_s, u"Dosya bulunamadı."_s}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        QVERIFY(!http.blobAl(u"cd"_s.repeated(32)));
    }

    void hata_govdesi_ayrisir()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{400, json({{u"error"_s, u"bad_key"_s}, {u"message"_s, u"Geçersiz kayıt anahtarı."_s},
                                                       {u"index"_s, 3}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        try {
            http.gonder({GidenDegisiklik{u"kitap"_s, u"a"_s, QJsonObject{}, H1, false}});
            QFAIL("SunucuHatasi beklenirdi");
        } catch (const SunucuHatasi& h) {
            QCOMPARE(h.durum, 400);
            QCOMPARE(h.kod, u"bad_key"_s);
            QCOMPARE(h.ileti, u"Geçersiz kayıt anahtarı."_s);
            QCOMPARE(h.index, std::optional<int>(3));
            QVERIFY(!QString::fromUtf8(h.what()).contains(TOKEN));
        }
        // index'siz hata ve JSON olmayan gövde.
        SahteHttpSunucusu duz([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{502, "Bad Gateway"};
        });
        HttpEsitlemeSunucusu http2(duz.adres(), TOKEN);
        try {
            http2.cek(0);
            QFAIL("SunucuHatasi beklenirdi");
        } catch (const SunucuHatasi& h) {
            QCOMPARE(h.durum, 502);
            QVERIFY(h.kod.isEmpty());
            QVERIFY(!h.index);
        }
    }

    void onay_ve_inbox()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek& i) {
            if (i.yol == "/v1/inbox")
                return SahteHttpSunucusu::Yanit{200, json({{u"syncConsent"_s, 1}, {u"syncEpoch"_s, 5}, {u"messages"_s, QJsonArray{}}})};
            return SahteHttpSunucusu::Yanit{200, json({{u"version"_s, 1}, {u"epoch"_s, 6}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        QCOMPARE(http.onay(false), 6);
        const QJsonObject g = nesne(sunucu.istekler().at(0).govde);
        QCOMPARE(sunucu.istekler().at(0).yol, "/v1/sync/consent");
        QCOMPARE(g.value(u"version"_s), QJsonValue(1));
        QCOMPARE(g.value(u"accepted"_s), QJsonValue(false));
        const HesapDurumu h = http.hesapDurumu();
        QCOMPARE(h.onay, 1);
        QCOMPARE(h.epoch, 5);
    }

    void gecersiz_yanit_ag_hatasi()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) { return SahteHttpSunucusu::Yanit{200, "[1,2]"}; });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        QVERIFY_THROWS_EXCEPTION(AgHatasi, http.cek(0));
        SahteHttpSunucusu eksik([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"results"_s, QJsonArray{}}, {u"epoch"_s, 1}})};
        });
        HttpEsitlemeSunucusu http2(eksik.adres(), TOKEN);
        // Sonuç sayısı değişiklik sayısını tutmuyor.
        QVERIFY_THROWS_EXCEPTION(AgHatasi, http2.gonder({GidenDegisiklik{u"kitap"_s, u"a"_s, QJsonObject{}, H1, false}}));
    }

    void zaman_asimi_ag_hatasi()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            SahteHttpSunucusu::Yanit y;
            y.yanitsiz = true;
            return y;
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN, 200);
        QElapsedTimer t;
        t.start();
        QVERIFY_THROWS_EXCEPTION(AgHatasi, http.cek(0));
        QVERIFY2(t.elapsed() < 5000, qPrintable(QString::number(t.elapsed())));
        // Kapalı kapı: bağlantı reddi de ağ hatası.
        HttpEsitlemeSunucusu kapali(QUrl(u"http://127.0.0.1:1/"_s), TOKEN, 2000);
        QVERIFY_THROWS_EXCEPTION(AgHatasi, kapali.cek(0));
    }

    // Uygulama kapanırken bekleyen çağrı iptalle hemen kesilir (zaman aşımını beklemez).
    void iptal_bekleyen_cagriyi_keser()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            SahteHttpSunucusu::Yanit y;
            y.yanitsiz = true;
            return y;
        });
        std::atomic<bool> dur{false};
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN, 30000, [&dur] { return dur.load(); });
        QElapsedTimer t;
        t.start();
        // Çağrı bu iş parçacığını bloklar: iptal ayrı bir iş parçacığından gelir.
        std::thread durdurucu([&dur] {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            dur = true;
        });
        QVERIFY_THROWS_EXCEPTION(AgHatasi, http.cek(0));
        durdurucu.join();
        QVERIFY2(t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));
    }

    // Çağıran iş parçacığında olay döngüsü dönmez: kuyruktaki bir çağrı ağ beklerken çalışmaz.
    void cagiran_kuyrugu_islenmez()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            QThread::msleep(150);
            return SahteHttpSunucusu::Yanit{200, json({{u"changes"_s, QJsonArray{}}, {u"next"_s, 0}, {u"more"_s, false}, {u"epoch"_s, 1}})};
        });
        HttpEsitlemeSunucusu http(sunucu.adres(), TOKEN);
        bool calisti = false;
        QMetaObject::invokeMethod(this, [&calisti] { calisti = true; }, Qt::QueuedConnection);
        http.cek(0);
        QVERIFY(!calisti);
        QTRY_VERIFY(calisti);
    }
};

QTEST_GUILESS_MAIN(TstEsitlemeHttp)
#include "tst_esitleme_http.moc"
