#include <QtTest>

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/JsonApi.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

struct Istek {
    QByteArray yontem, yol, govde;
    QMap<QByteArray, QByteArray> basliklar;  // küçük harf
};

// Tek iş parçacığında çalışan sahte HTTP sunucusu: her bağlantıda bir istek okur, sıradaki hazır yanıtı yazar.
class SahteSunucu : public QObject {
public:
    struct Yanit {
        int kod = 200;
        QByteArray govde;
        QList<QByteArray> ek;  // "Ad: değer"
        int gecikmeMs = 0;     // yanıtı bu kadar sonra yaz
    };
    // Verilirse hazır yanıtlar yerine her istek için bunu çağırır.
    std::function<Yanit(const Istek&)> uretici;
    SahteSunucu()
    {
        QVERIFY(sunucu.listen(QHostAddress::LocalHost, 0));
        connect(&sunucu, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = sunucu.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { oku(s); });
            }
        });
    }
    QUrl adres() const { return QUrl(u"http://127.0.0.1:%1"_s.arg(sunucu.serverPort())); }
    QList<Yanit> yanitlar;
    QList<Istek> istekler;

private:
    void oku(QTcpSocket* s)
    {
        arabellek[s] += s->readAll();
        const QByteArray& b = arabellek[s];
        const int son = b.indexOf("\r\n\r\n");
        if (son < 0) return;
        QList<QByteArray> satirlar = b.left(son).split('\n');
        Istek i;
        const QList<QByteArray> ilk = satirlar.takeFirst().trimmed().split(' ');
        i.yontem = ilk.value(0);
        i.yol = ilk.value(1);
        for (const QByteArray& l : satirlar) {
            const int c = l.indexOf(':');
            if (c > 0) i.basliklar[l.left(c).trimmed().toLower()] = l.mid(c + 1).trimmed();
        }
        const int n = i.basliklar.value("content-length", "0").toInt();
        if (b.size() - (son + 4) < n) return;
        i.govde = b.mid(son + 4, n);
        arabellek.remove(s);
        istekler << i;
        const Yanit y = uretici ? uretici(i) : yanitlar.isEmpty() ? Yanit{500, "{}", {}} : yanitlar.takeFirst();
        auto yaz = [s, y] {
        QByteArray c = "HTTP/1.1 " + QByteArray::number(y.kod) + " X\r\nContent-Type: application/json\r\n"
                       "Connection: close\r\nContent-Length: " + QByteArray::number(y.govde.size()) + "\r\n";
        for (const QByteArray& e : y.ek) c += e + "\r\n";
        s->write(c + "\r\n" + y.govde);
        s->disconnectFromHost();
        };
        if (y.gecikmeMs > 0)
            QTimer::singleShot(y.gecikmeMs, s, yaz);
        else
            yaz();
    }
    QTcpServer sunucu;
    QMap<QTcpSocket*, QByteArray> arabellek;
};

}  // namespace

class TstAnytypeJsonApi : public QObject {
    Q_OBJECT
private slots:
    void test_space_loading_yeniden_dener()
    {
        SahteSunucu s;
        const QByteArray yuk = R"({"status":503,"code":"space_loading","message":"yükleniyor"})";
        s.yanitlar = {{503, yuk, {"Retry-After: 0"}}, {503, yuk, {"Retry-After: 0"}}, {200, R"({"ok":true})", {}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "k");
        QString hata;
        const auto y = api.cagir("GET", u"/v2/spaces"_s, {}, std::nullopt, {}, &hata);
        QVERIFY2(y.has_value(), qPrintable(hata));
        QVERIFY(y->value(u"ok"_s).toBool());
        QCOMPARE(s.istekler.size(), 3);
    }

    void test_space_loading_en_cok_alti_deneme()
    {
        SahteSunucu s;
        const QByteArray yuk = R"({"status":503,"code":"space_loading","message":"yükleniyor"})";
        for (int i = 0; i < 10; ++i) s.yanitlar << SahteSunucu::Yanit{503, yuk, {"Retry-After: 0"}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "k");
        QString hata;
        QVERIFY(!api.cagir("GET", u"/v2/spaces"_s, {}, std::nullopt, {}, &hata).has_value());
        QCOMPARE(s.istekler.size(), 6);
        QVERIFY2(hata.contains(u"space_loading"_s), qPrintable(hata));
    }

    void test_retry_after_tavanlanir()
    {
        SahteSunucu s;
        const QByteArray yuk = R"({"status":503,"code":"space_loading","message":"m"})";
        s.yanitlar = {{503, yuk, {"Retry-After: 3600"}}, {200, "{}", {}}};
        QNetworkAccessManager ag;
        JsonApi::Ayar ayar;
        ayar.beklemeTavaniMs = 50;
        JsonApi api(&ag, s.adres(), "k", ayar);
        QString hata;
        QElapsedTimer t;
        t.start();
        QVERIFY2(api.cagir("GET", u"/v2/spaces"_s, {}, std::nullopt, {}, &hata).has_value(), qPrintable(hata));
        QVERIFY(t.elapsed() < 5000);
    }

    void test_diger_503_yeniden_denenmez()
    {
        SahteSunucu s;
        s.yanitlar = {{503, R"({"code":"baska","message":"m"})", {"Retry-After: 0"}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "k");
        QString hata;
        QVERIFY(!api.cagir("GET", u"/v2/x"_s, {}, std::nullopt, {}, &hata).has_value());
        QCOMPARE(s.istekler.size(), 1);
    }

    void test_hata_zarfi_metne_doner()
    {
        SahteSunucu s;
        s.yanitlar = {{400,
            R"({"status":400,"code":"validation_failed","message":"gövde geçersiz",
                "issues":[{"path":"properties.name","message":"zorunlu","hint":"ad ver"},{"path":"type","message":"bilinmiyor"}]})",
            {}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "k");
        QString hata;
        QVERIFY(!api.cagir("POST", u"/v2/spaces/a/objects"_s, {}, QJsonObject{{"x", 1}}, {}, &hata).has_value());
        QVERIFY2(hata.startsWith(u"JSON API POST /v2/spaces/a/objects: "_s), qPrintable(hata));
        QVERIFY2(hata.contains(u"HTTP 400"_s), qPrintable(hata));
        QVERIFY2(hata.contains(u"validation_failed"_s), qPrintable(hata));
        QVERIFY2(hata.contains(u"gövde geçersiz"_s), qPrintable(hata));
        QVERIFY2(hata.contains(u"properties.name: zorunlu"_s), qPrintable(hata));
        QVERIFY2(hata.contains(u"type: bilinmiyor"_s), qPrintable(hata));
    }

    void test_zarf_olmayan_hata_ve_baglanti_hatasi()
    {
        SahteSunucu s;
        s.yanitlar = {{404, "yok", {}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "k");
        QString hata;
        QVERIFY(!api.cagir("GET", u"/v2/x"_s, {}, std::nullopt, {}, &hata).has_value());
        QVERIFY2(hata.contains(u"HTTP 404"_s), qPrintable(hata));
        JsonApi olu(&ag, QUrl(u"http://127.0.0.1:1"_s), "k");
        QVERIFY(!olu.cagir("GET", u"/v2/x"_s, {}, std::nullopt, {}, &hata).has_value());
        QVERIFY(!hata.isEmpty());
    }

    void test_bearer_ve_tekrar_anahtari_basliklari()
    {
        SahteSunucu s;
        s.yanitlar = {{201, R"({"id":"x"})", {}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "gizli-anahtar");
        QString hata;
        const auto y = api.cagir("POST", u"/v2/spaces"_s, {{u"ids"_s, u"full"_s}}, QJsonObject{{"name", "Kitaplar"}},
            {{"Idempotency-Key", "abc-123"}}, &hata);
        QVERIFY2(y.has_value(), qPrintable(hata));
        QCOMPARE(y->value(u"id"_s).toString(), u"x"_s);
        QCOMPARE(s.istekler.size(), 1);
        const Istek& i = s.istekler[0];
        QCOMPARE(i.yontem, QByteArray("POST"));
        QCOMPARE(i.yol, QByteArray("/v2/spaces?ids=full"));
        QCOMPARE(i.basliklar.value("authorization"), QByteArray("Bearer gizli-anahtar"));
        QCOMPARE(i.basliklar.value("idempotency-key"), QByteArray("abc-123"));
        QVERIFY(i.basliklar.value("content-type").startsWith("application/json"));
        QCOMPARE(QJsonDocument::fromJson(i.govde).object().value(u"name"_s).toString(), u"Kitaplar"_s);
    }

    void test_patch_yontemi_ve_hata_metninde_anahtar_yok()
    {
        SahteSunucu s;
        s.yanitlar = {{200, R"({"etag":"e"})", {}}, {401, R"({"code":"unauthorized","message":"m"})", {}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "SIR-ANAHTAR");
        QString hata;
        QVERIFY(api.cagir("PATCH", u"/v2/spaces/a/objects/b"_s, {}, QJsonObject{{"ops", QJsonArray()}}, {}, &hata));
        QCOMPARE(s.istekler[0].yontem, QByteArray("PATCH"));
        QVERIFY(!api.cagir("GET", u"/v2/x"_s, {}, std::nullopt, {}, &hata).has_value());
        QVERIFY(!hata.contains(u"SIR-ANAHTAR"_s));
    }
    void test_yol_bir_kez_kodlanir()
    {
        SahteSunucu s;
        s.yanitlar = {{200, "{}", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        i.nesneOku(u"alan.x"_s, u"a/b c"_s, &hata);
        QCOMPARE(s.istekler.size(), 1);
        QCOMPARE(s.istekler[0].yol, QByteArray("/v2/spaces/alan.x/objects/a%2Fb%20c?ids=full"));
    }

    void test_ara_iki_sayfa_birlestirir()
    {
        SahteSunucu s;
        QJsonArray a, b;
        for (int k = 0; k < 100; ++k) a.append(QJsonObject{{"id", QString::number(k)}});
        b.append(QJsonObject{{"id", "son"}});
        s.yanitlar = {{200, QJsonDocument(QJsonObject{{"data", a}, {"has_more", true}}).toJson(), {}},
            {200, QJsonDocument(QJsonObject{{"data", b}, {"has_more", false}}).toJson(), {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        const QJsonArray r = i.ara(u"alan"_s, u"kitap"_s, u"x = \"y\""_s, &hata);
        QVERIFY2(hata.isEmpty(), qPrintable(hata));
        QCOMPARE(r.size(), 101);
        QCOMPARE(r.last().toObject().value("id").toString(), u"son"_s);
        QCOMPARE(s.istekler.size(), 2);
        QVERIFY2(s.istekler[0].yol.contains("offset=0"), s.istekler[0].yol.constData());
        QVERIFY2(s.istekler[1].yol.contains("offset=100"), s.istekler[1].yol.constData());
        const QJsonObject g = QJsonDocument::fromJson(s.istekler[0].govde).object();
        QCOMPARE(g.value("type").toString(), u"kitap"_s);
        QCOMPARE(g.value("filter").toString(), u"x = \"y\""_s);
    }

    // Alan bu cihazda daha yüklenirken verilen liste ve arama eksiktir (heart LoadingSpaceWarnings, path `space_id`): hata
    // sayılır, "yok" denip ikincisi açılmaz. Başka uyarılar ve listesiz yanıt (`/sync`) geçer.
    void test_yuklenen_alanin_listesi_hata_sayilir()
    {
        const QByteArray yukleniyor = "[{\"path\":\"space_id\",\"message\":\"space a is still loading on this device\"}]";
        const auto liste = [](const QByteArray& uyari) {
            return "{\"data\":[{\"id\":\"1\"}],\"has_more\":false,\"warnings\":" + uyari + "}";
        };
        SahteSunucu s;
        s.yanitlar = {{200, liste(yukleniyor), {}}, {200, liste(yukleniyor), {}}, {200, liste("\"loading\""), {}},
            {200, liste(R"([{"path":"filter","message":"x"}])"), {}}, {200, liste("null"), {}},
            {200, "{\"status\":\"synced\",\"warnings\":" + yukleniyor + "}", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        QCOMPARE(i.ara(u"a"_s, u"okur_kitap"_s, {}, &hata).size(), 0);
        QVERIFY2(hata.contains(u"space_loading"_s), qPrintable(hata));
        QVERIFY(!i.istek("GET", u"/v2/spaces/a/types"_s, std::nullopt, &hata));
        QVERIFY2(hata.contains(u"space_loading"_s), qPrintable(hata));
        QVERIFY(!AnytypeIstemcisi::uygulanmadigiKesin(hata));
        QVERIFY(!i.istek("GET", u"/v2/spaces/a/types"_s, std::nullopt, &hata));   // okunamayan uyarı
        QCOMPARE(i.ara(u"a"_s, u"okur_kitap"_s, {}, &hata).size(), 1);
        QVERIFY2(hata.isEmpty(), qPrintable(hata));
        QVERIFY(i.istek("GET", u"/v2/spaces/a/types"_s, std::nullopt, &hata));
        const auto y = i.istek("GET", u"/v2/spaces/a/sync"_s, std::nullopt, &hata);
        QVERIFY(y && y->contains(u"warnings"_s));
    }

    void test_etag_okunur_ve_if_match_gider()
    {
        // GET'te etag yalnız başlıktadır, PATCH yanıtında gövdede de var.
        SahteSunucu s;
        s.yanitlar = {{200, R"({"blocks":[]})", {"ETag: \"abc\""}}, {200, R"({"etag":"def"})", {"ETag: \"def\""}}, {200, "{}", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        const auto o = i.nesneOku(u"a"_s, u"n"_s, &hata);
        QVERIFY2(o, qPrintable(hata));
        QCOMPARE(o->value(u"etag"_s).toString(), u"abc"_s);
        const auto y = i.yamala(u"a"_s, u"n"_s, QJsonArray(), &hata, u"abc"_s);
        QVERIFY2(y, qPrintable(hata));
        QCOMPARE(y->value(u"etag"_s).toString(), u"def"_s);
        QVERIFY(i.yamala(u"a"_s, u"n"_s, QJsonArray(), &hata));
        QCOMPARE(s.istekler[1].basliklar.value("if-match"), QByteArray("abc"));
        QVERIFY(!s.istekler[2].basliklar.contains("if-match"));
    }

    void test_yamala_513_islem_istek_gondermez()
    {
        SahteSunucu s;
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QJsonArray cok;
        for (int k = 0; k < 513; ++k) cok.append(QJsonObject{{"op", "delete_block"}});
        QString hata;
        QVERIFY(!i.yamala(u"alan"_s, u"n"_s, cok, &hata).has_value());
        QVERIFY2(hata.contains(u"512"_s), qPrintable(hata));
        QCOMPARE(s.istekler.size(), 0);
        s.yanitlar = {{200, R"({"etag":"e"})", {}}};
        QJsonArray tam;
        for (int k = 0; k < 512; ++k) tam.append(QJsonObject{{"op", "delete_block"}});
        QVERIFY(i.yamala(u"alan"_s, u"n"_s, tam, &hata).has_value());
        QCOMPARE(s.istekler.size(), 1);
        QCOMPARE(s.istekler[0].yontem, QByteArray("PATCH"));
    }

    void test_alan_olustur_tekrar_anahtari_gonderir()
    {
        SahteSunucu s;
        s.yanitlar = {{201, R"({"id":"c.k"})", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        QCOMPARE(i.alanOlustur(u"Kitaplar"_s, &hata), u"c.k"_s);
        QCOMPARE(s.istekler.size(), 1);
        QVERIFY(!s.istekler[0].basliklar.value("idempotency-key").isEmpty());
        QVERIFY(s.istekler[0].yol.contains("ids=full"));
    }

    void test_nesne_olustur_template_none()
    {
        SahteSunucu s;
        s.yanitlar = {{201, R"({"id":"o1"})", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        QCOMPARE(i.nesneOlustur(u"alan"_s, QJsonObject{{"type", "kitap"}}, u"tk-1"_s, &hata), u"o1"_s);
        QCOMPARE(QJsonDocument::fromJson(s.istekler[0].govde).object().value("template").toString(), u"none"_s);
        QCOMPARE(s.istekler[0].basliklar.value("idempotency-key"), QByteArray("tk-1"));
    }

    void test_eski_zarfta_bos_kod_yazilmaz()
    {
        SahteSunucu s;
        s.yanitlar = {{429, R"({"message":"çok hızlı"})", {}}};
        QNetworkAccessManager ag;
        JsonApi api(&ag, s.adres(), "k");
        QString hata;
        QVERIFY(!api.cagir("POST", u"/v2/x"_s, {}, QJsonObject{}, {}, &hata).has_value());
        QVERIFY2(hata.contains(u"HTTP 429: çok hızlı"_s), qPrintable(hata));
    }

    // --- Geçit sertleştirmesi ---
    void test_yeniden_giris_hata_verir_ag_istegi_yok()
    {
        SahteSunucu s;
        s.yanitlar = {{201, R"({"id":"c.k"})", {}, 400}};   // yanıt 400 ms gecikir
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString icHata;
        QString icSonuc = u"degismedi"_s;
        // 100 ms sonra, dış çağrının iç olay döngüsünde ikinci bir çağrı denenir.
        QTimer::singleShot(100, &i, [&] {
            icSonuc = i.alanOlustur(u"Ikinci"_s, &icHata);
            QVERIFY(!i.yamala(u"a"_s, u"n"_s, QJsonArray(), &icHata).has_value());
            QVERIFY(!i.nesneOku(u"a"_s, u"n"_s, &icHata).has_value());
            QVERIFY(!i.bloklariEkle(u"a"_s, u"n"_s, {}, QJsonArray{QJsonObject{{"type", "paragraph"}}}, nullptr, &icHata));
        });
        QString hata;
        QCOMPARE(i.alanOlustur(u"Birinci"_s, &hata), u"c.k"_s);
        QVERIFY2(icSonuc.isEmpty(), "iç çağrı çalışmamış ya da başarılı sayılmış");
        QVERIFY2(icHata.contains(u"yeniden giriş"_s), qPrintable(icHata));
        QCOMPARE(s.istekler.size(), 1);   // ikinci istek ağa hiç çıkmadı
        // Dış çağrı bitince kilit kalkar.
        s.yanitlar = {{201, R"({"id":"c.z"})", {}}};
        QCOMPARE(i.alanOlustur(u"Ucuncu"_s, &hata), u"c.z"_s);
    }

    void test_yamala_sync_tree_closed_yeniden_dener()
    {
        const QByteArray gecici = R"({"status":500,"code":"internal","message":"sync tree is closed"})";
        SahteSunucu s;
        s.yanitlar = {{500, gecici, {}}, {500, gecici, {}}, {200, R"({"etag":"e"})", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        i.yenidenDenemeTabaniAyarla(5);
        QString hata;
        QVERIFY2(i.yamala(u"a"_s, u"n"_s, QJsonArray(), &hata).has_value(), qPrintable(hata));
        QCOMPARE(s.istekler.size(), 3);
        // En çok 5 deneme.
        SahteSunucu t;
        t.uretici = [&](const Istek&) { return SahteSunucu::Yanit{500, gecici, {}}; };
        i.jsonApiBagla(t.adres(), "k");
        QVERIFY(!i.yamala(u"a"_s, u"n"_s, QJsonArray(), &hata).has_value());
        QCOMPARE(t.istekler.size(), 5);
        QVERIFY2(hata.contains(u"sync tree is closed"_s), qPrintable(hata));
        // Başka hata yeniden denenmez.
        SahteSunucu u;
        u.uretici = [&](const Istek&) { return SahteSunucu::Yanit{400, R"({"code":"validation_failed","message":"kötü"})", {}}; };
        i.jsonApiBagla(u.adres(), "k");
        QVERIFY(!i.yamala(u"a"_s, u"n"_s, QJsonArray(), &hata).has_value());
        QCOMPARE(u.istekler.size(), 1);
    }

    void test_yamala_bekleme_ussel_artar()
    {
        const QByteArray gecici = R"({"status":500,"code":"internal","message":"sync tree is closed"})";
        SahteSunucu s;
        s.uretici = [&](const Istek&) { return SahteSunucu::Yanit{500, gecici, {}}; };
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        i.yenidenDenemeTabaniAyarla(20);   // 20+40+80+160 = 300 ms
        QString hata;
        QElapsedTimer t;
        t.start();
        QVERIFY(!i.yamala(u"a"_s, u"n"_s, QJsonArray(), &hata).has_value());
        QVERIFY2(t.elapsed() >= 290, qPrintable(QString::number(t.elapsed())));
        QVERIFY2(t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));
    }

    void test_bloklari_ekle_parcalar_ve_kimlikleri_sirayla_dondurur()
    {
        SahteSunucu s;
        int sayac = 0;
        s.uretici = [&](const Istek& r) {
            const QJsonArray ops = QJsonDocument::fromJson(r.govde).object().value("ops").toArray();
            QJsonObject olusan;
            for (int i = 0; i < ops.size(); ++i) {
                const int n = ops[i].toObject().value("blocks").toArray().size();
                for (int j = 0; j < n; ++j) olusan[u"ops[%1].blocks[%2]"_s.arg(i).arg(j)] = u"b%1"_s.arg(sayac++);
            }
            return SahteSunucu::Yanit{200, QJsonDocument(QJsonObject{{"created_blocks", olusan}}).toJson(), {}};
        };
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QJsonArray bloklar;
        for (int k = 0; k < 2000; ++k)
            bloklar.append(QJsonObject{{"type", "paragraph"}, {"text", QString::number(k)}, {"indent", 1}});
        QStringList kimlikler;
        QString hata;
        QVERIFY2(i.bloklariEkle(u"a"_s, u"n"_s, u"tg"_s, bloklar, &kimlikler, &hata), qPrintable(hata));
        QCOMPARE(kimlikler.size(), 2000);
        for (int k = 0; k < 2000; ++k) QCOMPARE(kimlikler[k], u"b%1"_s.arg(k));
        QVERIFY(s.istekler.size() >= 2);   // tek PATCH'e sığmaz
        int toplam = 0;
        for (const Istek& r : std::as_const(s.istekler)) {
            const QJsonArray ops = QJsonDocument::fromJson(r.govde).object().value("ops").toArray();
            QVERIFY(ops.size() <= 512);
            for (const QJsonValue& op : ops) {
                const QJsonObject o = op.toObject();
                QCOMPARE(o.value("op").toString(), u"insert_blocks"_s);
                QCOMPARE(o.value("inside").toString(), u"tg"_s);
                const QJsonArray b = o.value("blocks").toArray();
                QVERIFY(b.size() <= 256);
                QVERIFY(!b.at(0).toObject().contains("indent"));
                toplam += int(b.size());
            }
        }
        QCOMPARE(toplam, 2000);
    }

    void test_bloklari_ekle_en_ust_ve_hata()
    {
        SahteSunucu s;
        s.yanitlar = {{200, R"({"created_blocks":{"ops[0].blocks[0]":"x"}})", {}}, {200, R"({"created_blocks":{}})", {}}};
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QStringList kimlikler;
        QString hata;
        QVERIFY2(i.bloklariEkle(u"a"_s, u"n"_s, {}, QJsonArray{QJsonObject{{"type", "paragraph"}}}, &kimlikler, &hata),
            qPrintable(hata));
        QCOMPARE(kimlikler, QStringList{u"x"_s});
        const QJsonObject op = QJsonDocument::fromJson(s.istekler[0].govde).object().value("ops").toArray()[0].toObject();
        QVERIFY(!op.contains("inside"));   // boş içeriBlok = belgenin en üstü
        QCOMPARE(op.value("position").toString(), u"last"_s);
        // Yanıtta kimlik yoksa hata.
        QVERIFY(!i.bloklariEkle(u"a"_s, u"n"_s, {}, QJsonArray{QJsonObject{{"type", "paragraph"}}}, &kimlikler, &hata));
        QVERIFY2(hata.contains(u"kimliği yok"_s), qPrintable(hata));
        // Boş liste: istek yok, başarı.
        const int once = int(s.istekler.size());
        QVERIFY(i.bloklariEkle(u"a"_s, u"n"_s, {}, QJsonArray(), &kimlikler, &hata));
        QCOMPARE(int(s.istekler.size()), once);
    }

    void test_kapat_yanitsiz_motorda_sinirli()
    {
        // Yanıt vermeyen gRPC-Web ucu + kapanış komutunu yok sayan motor: kapat() ≤ ~10 sn.
        QTcpServer sessiz;
        QVERIFY(sessiz.listen(QHostAddress::LocalHost, 0));
        QList<QTcpSocket*> tutulan;
        QObject::connect(&sessiz, &QTcpServer::newConnection, &sessiz, [&] {
            while (QTcpSocket* c = sessiz.nextPendingConnection()) tutulan << c;   // okur ama yanıtlamaz
        });
        QTemporaryDir d;
        const QString betik = d.filePath(u"sahte-motor.sh"_s);
        QFile f(betik);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\necho 'gRPC Web proxy started at: 127.0.0.1:" + QByteArray::number(sessiz.serverPort())
            + "'\nexec sleep 60\n");
        f.close();
        QVERIFY(QFile::setPermissions(betik, QFile::permissions(betik) | QFileDevice::ExeOwner));
        AnytypeIstemcisi i;
        QString hata;
        QVERIFY2(i.surec()->baslat({betik, d.path(), std::chrono::seconds(5)}, &hata), qPrintable(hata));
        i.hesapAcikIsaretle(true);
        QElapsedTimer t;
        t.start();
        i.kapat();
        const qint64 ms = t.elapsed();
        qInfo() << "kapat ms:" << ms;
        QVERIFY2(ms >= 4500, qPrintable(QString::number(ms)));   // AccountStop gerçekten 5 sn'de kesildi
        QVERIFY2(ms <= 11000, qPrintable(QString::number(ms)));
        QVERIFY(!i.surec()->calisiyor());
        QVERIFY(!i.hesapAcik());
    }
};

QTEST_MAIN(TstAnytypeJsonApi)
#include "tst_anytype_jsonapi.moc"
