// HttpKitapSunucusu: tel sözleşmesi (server/kitaplik.py, /v1/kitap...) sahte bir HTTP sunucusuna karşı.

#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>

#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/KitapSunucusu.h"
#include "yardimci/SahteHttpSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {
const QString TOKEN = u"tok-gizli-123"_s;

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
QJsonObject nesne(const QByteArray& b) { return QJsonDocument::fromJson(b).object(); }
} // namespace

class TstKitapHttp : public QObject {
    Q_OBJECT

private slots:
    // Yönlendirme izlenmez (Android istemcisi gibi): belirteç başka ana makineye gitmez, 3xx sunucu hatasıdır. JSON,
    // ham indirme ve gövdeli ham istek yollarının üçünde de.
    void yonlendirme_izlenmez()
    {
        SahteHttpSunucusu ikinci([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"version"_s, 1}, {u"accepted"_s, true}, {u"alinan"_s, 3}})};
        });
        const QByteArray hedef = ikinci.adres().resolved(QUrl(u"baska"_s)).toEncoded();
        for (const int kod : {301, 302, 307, 308}) {
            SahteHttpSunucusu sunucu([kod, hedef](const SahteHttpSunucusu::Istek&) {
                SahteHttpSunucusu::Yanit y{kod, "{}"};
                y.basliklar = {{"Location", hedef}};
                return y;
            });
            HttpKitapSunucusu s(sunucu.adres(), u"gizli"_s);
            const std::function<void()> cagrilar[] = {
                [&] { s.onayDurumu(); },
                [&] { s.asilParcasi(u"u-1"_s, 0); },
                [&] { s.parcaGonder(u"yAbc12345678"_s, 0, "abc"); },
                [&] { s.kanitGonder(u"yAbc12345678"_s, QString(64, u'a')); },
                [&] { s.paylas(u"u-1"_s, u"Ahmet"_s); },
                [&] { s.birak(u"u-1"_s); },
                [&] { s.ekle(u"u-1"_s); },
                [&] { s.grupKitaplari({}); },
                [&] { s.grupKapagi(u"u-1"_s, 0); },
            };
            for (const auto& cagri : cagrilar) {
                try {
                    cagri();
                    QFAIL(qPrintable(u"%1 kabul edildi"_s.arg(kod)));
                } catch (const KitapHatasi& h) {
                    QCOMPARE(h.durum, kod);
                    QCOMPARE(h.kullaniciMetni, KitapMetinleri::SUNUCU_HATASI);
                }
            }
            QCOMPARE(sunucu.istekler().size(), 9);
        }
        QVERIFY(ikinci.istekler().isEmpty());
    }

    void onay_durumu_ve_onay()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek& i) {
            if (i.yontem == "GET")
                return SahteHttpSunucusu::Yanit{200, json({{u"version"_s, 1}, {u"accepted"_s, true},
                                                           {u"kullanim"_s, 1000}, {u"kota"_s, qint64(5368709120)}})};
            return SahteHttpSunucusu::Yanit{200, json({{u"version"_s, 1}, {u"accepted"_s, true}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const OnayDurumu o = http.onayDurumu();
        QCOMPARE(o.surum, 1);
        QVERIFY(o.kabul);
        QCOMPARE(o.kullanim, qint64(1000));
        QCOMPARE(o.kota, qint64(5368709120));
        http.onay(true);
        const auto istekler = sunucu.istekler();
        QCOMPARE(istekler[0].yol, QByteArray("/v1/kitap/onay"));
        QCOMPARE(istekler[0].basliklar.value("authorization"), "Bearer " + TOKEN.toUtf8());
        QCOMPARE(istekler[1].yontem, QByteArray("POST"));
        QCOMPARE(nesne(istekler[1].govde), (QJsonObject{{u"version"_s, 1}, {u"accepted"_s, true}}));
    }

    void yukleme_baslat_govdesi()
    {
        const QString sha = QString(64, u'a');
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"yukle"_s}, {u"yuklemeId"_s, u"yAbc12345678"_s},
                                                       {u"alinan"_s, 4194304}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const YuklemeBaslangici y = http.yuklemeBaslat(sha, 9000000, u"Kitap.epub"_s, u"epub"_s);
        QVERIFY(!y.var);
        QCOMPARE(y.yuklemeId, u"yAbc12345678"_s);
        QCOMPARE(y.alinan, qint64(4194304));
        const auto i = sunucu.istekler().first();
        QCOMPARE(i.yontem, QByteArray("POST"));
        QCOMPARE(i.yol, QByteArray("/v1/kitap/yukleme"));
        QCOMPARE(nesne(i.govde), (QJsonObject{{u"sha256"_s, sha}, {u"boyut"_s, 9000000}, {u"ad"_s, u"Kitap.epub"_s},
                                              {u"bicim"_s, u"epub"_s}}));
    }

    void yukleme_var_yaniti()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"var"_s}, {u"bookId"_s, u"u-1"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const YuklemeBaslangici y = http.yuklemeBaslat(QString(64, u'b'), 10, u"a.txt"_s, u"txt"_s);
        QVERIFY(y.var);
        QCOMPARE(y.kitap, u"u-1"_s);
    }

    void parca_gonder_ham_govde()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"alinan"_s, 5}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const QByteArray parca("\x00\x01\xff\x10zz", 6);
        const ParcaSonucu r = http.parcaGonder(u"yAbc12345678"_s, 0, parca);
        QCOMPARE(r.alinan, qint64(5));
        QVERIFY(!r.uyusmazlik);
        const auto i = sunucu.istekler().first();
        QCOMPARE(i.yontem, QByteArray("PUT"));
        QCOMPARE(i.yol, QByteArray("/v1/kitap/yukleme/yAbc12345678?ofset=0"));
        QCOMPARE(i.basliklar.value("content-type"), QByteArray("application/octet-stream"));
        QCOMPARE(i.govde, parca);
    }

    void parca_son_yanit_kitabi_verir()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"tamam"_s}, {u"bookId"_s, u"u-7"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const ParcaSonucu r = http.parcaGonder(u"yAbc12345678"_s, 4194304, QByteArray(3, 'x'));
        QCOMPARE(r.kitap, u"u-7"_s);
        QCOMPARE(sunucu.istekler().first().yol, QByteArray("/v1/kitap/yukleme/yAbc12345678?ofset=4194304"));
    }

    void ofset_uyusmuyor_istisna_degil()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{409, json({{u"error"_s, u"ofset_uyusmuyor"_s}, {u"message"_s, u"x"_s},
                                                       {u"alinan"_s, 5}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const ParcaSonucu r = http.parcaGonder(u"yAbc12345678"_s, 0, QByteArray(3, 'x'));
        QCOMPARE(r.alinan, qint64(5));
        QVERIFY(r.uyusmazlik);
    }

    // A1 m6: 413 kotayı taşımaz; metindeki sayı sunucunun bildirdiği kotadır (`GET /v1/kitap/onay`), sabit değil.
    // Kota sorulamazsa sayısız metin.
    void kota_doldu_metni_data()
    {
        QTest::addColumn<int>("onayDurumu");
        QTest::addColumn<qint64>("kota");
        QTest::addColumn<QString>("metin");
        const QString b = KitapMetinleri::KOTA_DOLDU_SINIRLI;
        QTest::newRow("5 GiB") << 200 << (qint64(5) << 30) << b.arg(u"5 GB"_s);
        QTest::newRow("2,5 GiB") << 200 << qint64(2684354560) << b.arg(u"2,5 GB"_s);
        QTest::newRow("500 MiB") << 200 << qint64(524288000) << b.arg(u"500 MB"_s);
        QTest::newRow("onay 500") << 500 << qint64(0) << KitapMetinleri::KOTA_DOLDU;
    }
    void kota_doldu_metni()
    {
        QFETCH(int, onayDurumu);
        QFETCH(qint64, kota);
        QFETCH(QString, metin);
        SahteHttpSunucusu sunucu([&](const SahteHttpSunucusu::Istek& i) {
            if (i.yol == "/v1/kitap/onay")
                return SahteHttpSunucusu::Yanit{onayDurumu, json({{u"version"_s, 1}, {u"accepted"_s, true},
                                                                  {u"kullanim"_s, kota}, {u"kota"_s, kota}})};
            return SahteHttpSunucusu::Yanit{413, json({{u"error"_s, u"kota_doldu"_s}, {u"message"_s, u"x"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        try {
            http.parcaGonder(u"yAbc12345678"_s, 0, QByteArray(3, 'x'));
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, metin);
            QCOMPARE(h.kod, u"kota_doldu"_s);
            QCOMPARE(h.durum, 413);
        }
        const auto i = sunucu.istekler();
        QCOMPARE(i.size(), 2);
        QCOMPARE(i[0].yol, QByteArray("/v1/kitap/yukleme/yAbc12345678?ofset=0"));
        QCOMPARE(i[1].yol, QByteArray("/v1/kitap/onay"));
    }

    void kota_metni_bicimi()
    {
        const QString b = KitapMetinleri::KOTA_DOLDU_SINIRLI;
        QCOMPARE(kotaDolduMetni(qint64(5) << 30), b.arg(u"5 GB"_s));
        QCOMPARE(kotaDolduMetni(qint64(20) << 30), b.arg(u"20 GB"_s));
        QCOMPARE(kotaDolduMetni(qint64(3) << 29), b.arg(u"1,5 GB"_s));
        QCOMPARE(kotaDolduMetni(1000), b.arg(u"1 MB"_s));
        QCOMPARE(kotaDolduMetni(0), KitapMetinleri::KOTA_DOLDU);
        QCOMPARE(kotaDolduMetni(-1), KitapMetinleri::KOTA_DOLDU);
    }

    void hata_kodlari_metne_cevrilir()
    {
        QCOMPARE(kitapHataMetni(u"dosya_cok_buyuk"_s), KitapMetinleri::DOSYA_COK_BUYUK);
        QCOMPARE(kitapHataMetni(u"bicim_desteklenmiyor"_s), KitapMetinleri::BICIM_DESTEKLENMIYOR);
        QCOMPARE(kitapHataMetni(u"sha_uyusmuyor"_s), KitapMetinleri::YUKLEME_BOZULDU);
        QCOMPARE(kitapHataMetni(u"hazir_degil"_s), KitapMetinleri::HENUZ_HAZIR_DEGIL);
        QCOMPARE(kitapHataMetni(u"kitap_onayi_gerekli"_s), KitapMetinleri::ESITLEME_KAPALI);
        QCOMPARE(kitapHataMetni(u"sync_consent_required"_s), KitapMetinleri::ESITLEME_KAPALI);
        QCOMPARE(kitapHataMetni(u"cok_fazla_yukleme"_s), KitapMetinleri::COK_FAZLA_YUKLEME);
        QCOMPARE(kitapHataMetni(u"paylasim_yalniz_ekleyen"_s), KitapMetinleri::PAYLASIM_YALNIZ_EKLEYEN);
        QCOMPARE(kitapHataMetni(u"paylasim_yalniz_sahip"_s), KitapMetinleri::PDF_PAYLASIM_YALNIZ_SAHIP);   // A4 m3
        QCOMPARE(KitapMetinleri::PDF_PAYLASIM_YALNIZ_SAHIP, u"PDF kitapları grupla paylaşılamaz."_s);
        QCOMPARE(kitapHataMetni(u"kota_doldu"_s), KitapMetinleri::KOTA_DOLDU);   // sayısı yalnız HTTP katmanında
        QCOMPARE(kitapHataMetni(u"not_found"_s), KitapMetinleri::KITAP_SILINDI);   // yalnız `ekle`de GRUPTAN_KALKMIS
        QCOMPARE(KitapMetinleri::COK_FAZLA_YUKLEME, u"Aynı anda çok fazla yükleme var. Biraz bekleyip yeniden dene."_s);
        // Sunucu yanıt verdiyse "Sunucuya ulaşılamadı" denmez.
        QCOMPARE(kitapHataMetni(u"bilinmeyen_kod"_s), KitapMetinleri::SUNUCU_HATASI);
    }

    void beklenmeyen_yanit_ulasilamadi_demez()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"baska"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        try {
            http.yuklemeBaslat(QString(64, u'a'), 5, u"k.txt"_s, u"txt"_s);
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::SUNUCU_HATASI);
        }
    }

    void ag_hatasi_ulasilamadi()
    {
        HttpKitapSunucusu http(QUrl(u"http://127.0.0.1:9/"_s), TOKEN, 2000);
        try {
            http.onayDurumu();
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::SUNUCUYA_ULASILAMADI);
        }
    }

    void durum_ve_paket()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.endsWith("/durum"))
                return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"hata"_s}, {u"hata"_s, u"bozuk"_s},
                                                           {u"asil"_s, QJsonObject{{u"ad"_s, u"a.epub"_s}, {u"boyut"_s, 77}}}})};
            return SahteHttpSunucusu::Yanit{
                200, json({{u"paketOzeti"_s, u"ozet"_s}, {u"bicimSurumu"_s, 1},
                           {u"dosyalar"_s, QJsonArray{QJsonObject{{u"yol"_s, u"book.json"_s}, {u"sha256"_s, u"s1"_s}, {u"boyut"_s, 5}},
                                                      QJsonObject{{u"yol"_s, u"chunks/1-20.json"_s}, {u"sha256"_s, u"s2"_s}, {u"boyut"_s, 9}}}}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const KitapDurumuYaniti d = http.durum(u"u-1"_s);
        QCOMPARE(d.durum, u"hata"_s);
        QCOMPARE(d.hata, u"bozuk"_s);
        QCOMPARE(d.asilAdi, u"a.epub"_s);
        QCOMPARE(d.asilBoyutu, qint64(77));
        const PaketManifesti p = http.paket(u"u-1"_s);
        QCOMPARE(p.paketOzeti, u"ozet"_s);
        QCOMPARE(p.bicimSurumu, 1);
        QCOMPARE(p.dosyalar.size(), 2);
        QCOMPARE(p.dosyalar[1].yol, u"chunks/1-20.json"_s);
        QCOMPARE(p.dosyalar[1].boyut, qint64(9));
        QCOMPARE(sunucu.istekler()[0].yol, QByteArray("/v1/kitap/u-1/durum"));
        QCOMPARE(sunucu.istekler()[1].yol, QByteArray("/v1/kitap/u-1/paket"));
    }

    void dosya_asil_ve_silme_yollari()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek& i) {
            if (i.yontem == "DELETE")
                return SahteHttpSunucusu::Yanit{200, json({{u"ok"_s, true}})};
            return SahteHttpSunucusu::Yanit{200, QByteArray("\x01\x02\x03", 3)};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        QCOMPARE(http.dosyaParcasi(u"u-1"_s, u"chunks/1-20.json"_s, 0), QByteArray("\x01\x02\x03", 3));
        QCOMPARE(http.asilParcasi(u"u-1"_s, 4194304), QByteArray("\x01\x02\x03", 3));
        http.sil(u"u-1"_s);
        http.yuklemeIptal(u"yAbc12345678"_s);
        const auto i = sunucu.istekler();
        QCOMPARE(i[0].yol, QByteArray("/v1/kitap/u-1/dosya/chunks/1-20.json?ofset=0"));
        QCOMPARE(i[1].yol, QByteArray("/v1/kitap/u-1/asil?ofset=4194304"));
        QCOMPARE(i[2].yontem, QByteArray("DELETE"));
        QCOMPARE(i[2].yol, QByteArray("/v1/kitap/u-1"));
        QCOMPARE(i[3].yontem, QByteArray("DELETE"));
        QCOMPARE(i[3].yol, QByteArray("/v1/kitap/yukleme/yAbc12345678"));
    }

    void silinen_kitap_404_metni()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{404, json({{u"error"_s, u"not_found"_s}, {u"message"_s, u"x"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        try {
            http.dosyaParcasi(u"u-1"_s, u"book.json"_s, 0);
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kod, u"not_found"_s);
            QCOMPARE(h.durum, 404);
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::KITAP_SILINDI);
        }
    }

    // ---- PDF (Aşama 3) ----

    // S37: sunucu son parçada içeriğe bakar; başka biçim adıyla gelen PDF 403 pdf_yalniz_sahip alır.
    void sunucu_pdf_reddi()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{403, json({{u"error"_s, u"pdf_yalniz_sahip"_s}, {u"message"_s, u"x"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        try {
            http.parcaGonder(u"yAbc12345678"_s, 0, QByteArray("%PDF-1.7"));
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kod, u"pdf_yalniz_sahip"_s);
            QCOMPARE(h.durum, 403);
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::PDF_YALNIZ_SAHIP);
        }
        QCOMPARE(kitapHataMetni(u"pdf_yalniz_sahip"_s), KitapMetinleri::PDF_YALNIZ_SAHIP);
    }

    // S29: sunucunun diski dolu (507 disk_dolu): kullanıcının kotası değil, sunucu sahibinin işi.
    void disk_dolu_metni()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{507, json({{u"error"_s, u"disk_dolu"_s}, {u"message"_s, u"x"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        try {
            http.yuklemeBaslat(QString(64, u'a'), 10, u"a.epub"_s, u"epub"_s);
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kod, u"disk_dolu"_s);
            QCOMPARE(h.durum, 507);
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::SUNUCU_DOLU);
        }
        QCOMPARE(kitapHataMetni(u"disk_dolu"_s), KitapMetinleri::SUNUCU_DOLU);
        QCOMPARE(kitapHataMetni(u"sayfa_yok"_s), KitapMetinleri::SAYFA_GORUNTUSU_YOK);
    }

    // Sayfa görüntüsü (GET …/sayfa/<n>.webp, image/webp) ve başlık/yazar (POST …/bilgi, gövde aynen).
    void http_uclari()
    {
        const QByteArray webp("RIFF\x10\x00\x00\x00WEBPVP8 ", 16);
        SahteHttpSunucusu sunucu([webp](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.endsWith("/sayfa/7.webp")) {
                SahteHttpSunucusu::Yanit y{200, webp};
                y.basliklar = {{"Content-Type", "image/webp"}};
                return y;
            }
            if (i.yol.contains("/sayfa/"))
                return SahteHttpSunucusu::Yanit{404, json({{u"error"_s, u"sayfa_yok"_s}, {u"message"_s, u"x"_s}})};
            return SahteHttpSunucusu::Yanit{200, json({{u"baslik"_s, u"B"_s}, {u"yazar"_s, u"Y"_s},
                                                       {u"duzenlendi"_s, true}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        QCOMPARE(http.sayfaGoruntusu(u"u-1"_s, 7), webp);
        try {
            http.sayfaGoruntusu(u"u-1"_s, 8);
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.durum, 404);
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::SAYFA_GORUNTUSU_YOK);
        }
        const QString baslik = u"  Fener   Defteri\u200c "_s;   // istemci dokunmaz: temizliği sunucu yapar
        http.bilgiYaz(u"u-1"_s, baslik, QString());
        const auto i = sunucu.istekler();
        QCOMPARE(i.size(), 3);
        QCOMPARE(i[0].yontem, QByteArray("GET"));
        QCOMPARE(i[0].yol, QByteArray("/v1/kitap/u-1/sayfa/7.webp"));
        QCOMPARE(i[0].basliklar.value("authorization"), "Bearer " + TOKEN.toUtf8());
        QCOMPARE(i[1].yol, QByteArray("/v1/kitap/u-1/sayfa/8.webp"));
        QCOMPARE(i[2].yontem, QByteArray("POST"));
        QCOMPARE(i[2].yol, QByteArray("/v1/kitap/u-1/bilgi"));
        QCOMPARE(i[2].basliklar.value("content-type"), QByteArray("application/json"));
        QCOMPARE(nesne(i[2].govde), (QJsonObject{{u"baslik"_s, baslik}, {u"yazar"_s, u""_s}}));

        // Sunucunun deseni dışındaki numara hiç sorulmaz; boş görüntü anlaşılmayan yanıttır.
        for (const int sayfa : {0, -1, 10000}) {
            try {
                http.sayfaGoruntusu(u"u-1"_s, sayfa);
                QFAIL("KitapHatasi bekleniyordu");
            } catch (const KitapHatasi& h) {
                QCOMPARE(h.kullaniciMetni, KitapMetinleri::SAYFA_GORUNTUSU_YOK);
            }
        }
        QCOMPARE(sunucu.istekler().size(), 3);
        SahteHttpSunucusu bos([](const SahteHttpSunucusu::Istek&) { return SahteHttpSunucusu::Yanit{200, {}}; });
        HttpKitapSunucusu http2(bos.adres(), TOKEN);
        QVERIFY_EXCEPTION_THROWN(http2.sayfaGoruntusu(u"u-1"_s, 1), KitapHatasi);
    }

    // ---- dosya kanıtı ve grupla paylaşma (Aşama 4) ----

    void yukleme_baslat_kanit_sorar()
    {
        QJsonValue kanit;
        SahteHttpSunucusu sunucu([&kanit](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"yukle"_s}, {u"yuklemeId"_s, u"yAbc12345678"_s},
                                                       {u"alinan"_s, 0}, {u"kanit"_s, kanit}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const auto sor = [&] { return http.yuklemeBaslat(QString(64, u'a'), 100, u"k.epub"_s, u"epub"_s); };
        const QString tuz = u"00112233445566778899aabbccddeeff"_s;
        kanit = QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{QJsonArray{0, 10}, QJsonArray{90, 10}}}};
        const YuklemeBaslangici b = sor();
        QCOMPARE(b.yuklemeId, u"yAbc12345678"_s);
        QVERIFY(b.kanit);
        QCOMPARE(b.kanit->tuz, QByteArray::fromHex("00112233445566778899aabbccddeeff"));
        QCOMPARE(b.kanit->araliklar, (QList<std::pair<qint64, qint64>>{{0, 10}, {90, 10}}));
        // Biçimi bozuk kanıt yok sayılır; oturum geçerlidir.
        const QJsonArray iyi{QJsonArray{0, 10}};
        for (const QJsonValue& kotu : QList<QJsonValue>{
                 QJsonValue(), 5, QJsonObject{}, QJsonObject{{u"tuz"_s, u"zz"_s}, {u"araliklar"_s, iyi}},
                 QJsonObject{{u"tuz"_s, tuz + u"\n"_s}, {u"araliklar"_s, iyi}}, QJsonObject{{u"tuz"_s, tuz}},
                 QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{}}},
                 QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{QJsonArray{-1, 10}}}},
                 QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{QJsonArray{0, 0}}}},
                 QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{QJsonArray{0, 1.5}}}},
                 QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{QJsonArray{0, 1, 2}}}},
                 QJsonObject{{u"tuz"_s, tuz}, {u"araliklar"_s, QJsonArray{u"0"_s}}}}) {
            kanit = kotu;
            const YuklemeBaslangici y = sor();
            QVERIFY2(!y.kanit, QJsonDocument(QJsonObject{{u"k"_s, kotu}}).toJson());
            QCOMPARE(y.yuklemeId, u"yAbc12345678"_s);
        }
    }

    void grup_uclari_istek_ve_yanit()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.endsWith("/kanit") || i.yol.endsWith("/ekle"))
                return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"tamam"_s}, {u"bookId"_s, u"u-1"_s}})};
            if (i.yol.endsWith("/paylas"))
                return SahteHttpSunucusu::Yanit{200, json({{u"paylasildi"_s, true}})};
            if (i.yol.endsWith("/birak"))
                return SahteHttpSunucusu::Yanit{200, json({{u"paylasildi"_s, false}, {u"grupta"_s, true}})};
            return SahteHttpSunucusu::Yanit{200, QByteArray("\x01\x02", 2)};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const QString ozet(64, u'a');
        QCOMPARE(http.kanitGonder(u"yAbc12345678"_s, ozet), u"u-1"_s);
        http.paylas(u"u-1"_s, u"Ahmet Y."_s);
        QVERIFY(http.birak(u"u-1"_s));
        QCOMPARE(http.ekle(u"u-1"_s), u"u-1"_s);
        QCOMPARE(http.grupKapagi(u"u-1"_s, 4194304), QByteArray("\x01\x02", 2));
        const auto i = sunucu.istekler();
        QCOMPARE(i.size(), 5);
        for (int n = 0; n < 4; ++n)
            QCOMPARE(i[n].yontem, QByteArray("POST"));
        QCOMPARE(i[0].yol, QByteArray("/v1/kitap/yukleme/yAbc12345678/kanit"));
        QCOMPARE(nesne(i[0].govde), (QJsonObject{{u"ozet"_s, ozet}}));
        QCOMPARE(i[1].yol, QByteArray("/v1/kitap/u-1/paylas"));
        QCOMPARE(nesne(i[1].govde), (QJsonObject{{u"ad"_s, u"Ahmet Y."_s}}));
        QCOMPARE(i[2].yol, QByteArray("/v1/kitap/u-1/birak"));
        QCOMPARE(i[3].yol, QByteArray("/v1/kitap/u-1/ekle"));
        QCOMPARE(i[4].yontem, QByteArray("GET"));
        QCOMPARE(i[4].yol, QByteArray("/v1/grup/kitaplar/u-1/kapak?ofset=4194304"));
        for (const auto& istek : i)
            QCOMPARE(istek.basliklar.value("authorization"), "Bearer " + TOKEN.toUtf8());
    }

    void grup_listesi_cozulur()
    {
        const QString kimlik = u"u-0123456789abcdef0123456789abcdef"_s;
        SahteHttpSunucusu sunucu([&](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.contains("surum="))
                return SahteHttpSunucusu::Yanit{200, json({{u"surum"_s, u"00000000000000aa"_s}, {u"degismedi"_s, true}})};
            const QJsonObject iyi{{u"kimlik"_s, kimlik}, {u"baslik"_s, u"Mesnevî"_s}, {u"kapak"_s, QJsonValue()},
                                  {u"paylasan"_s, u"Ahmet"_s}, {u"bende"_s, false}, {u"benim"_s, false}};
            QJsonObject kotu = iyi;
            kotu.insert(u"kimlik"_s, u"../x"_s);
            QJsonObject yinelenen = iyi;
            yinelenen.insert(u"paylasan"_s, u"Mehmet"_s);
            return SahteHttpSunucusu::Yanit{
                200, json({{u"surum"_s, u"00000000000000aa"_s}, {u"kitaplar"_s, QJsonArray{kotu, iyi, yinelenen}}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const auto l = http.grupKitaplari({});
        QVERIFY(l);
        QCOMPARE(l->surum, u"00000000000000aa"_s);
        QCOMPARE(l->kitaplar.size(), 1);   // kötü kimlik ve aynı kitabın ikinci satırı elenir
        QCOMPARE(l->kitaplar.first().kimlik, kimlik);
        QCOMPARE(l->kitaplar.first().paylasan, u"Ahmet"_s);
        QVERIFY(!http.grupKitaplari(l->surum));        // değişmedi
        QVERIFY(http.grupKitaplari(u"a&b=../"_s));     // geçersiz damga sorulmaz
        const auto i = sunucu.istekler();
        QCOMPARE(i[0].yol, QByteArray("/v1/grup/kitaplar"));
        QCOMPARE(i[1].yol, QByteArray("/v1/grup/kitaplar?surum=00000000000000aa"));
        QCOMPARE(i[2].yol, QByteArray("/v1/grup/kitaplar"));
    }

    void grup_hata_metinleri_data()
    {
        QTest::addColumn<QString>("uc");
        QTest::addColumn<int>("durum");
        QTest::addColumn<QString>("kod");
        QTest::addColumn<QString>("metin");
        namespace M = KitapMetinleri;
        QTest::newRow("ekle 404") << u"ekle"_s << 404 << u"not_found"_s << M::GRUPTAN_KALKMIS;
        QTest::newRow("ekle 403") << u"ekle"_s << 403 << u"kitap_onayi_gerekli"_s << M::ESITLEME_KAPALI;
        const QString kota = M::KOTA_DOLDU_SINIRLI.arg(u"5 GB"_s);   // onay ucunun bildirdiği kota
        QTest::newRow("ekle 413") << u"ekle"_s << 413 << u"kota_doldu"_s << kota;
        QTest::newRow("paylas 404") << u"paylas"_s << 404 << u"not_found"_s << M::KITAP_SILINDI;
        QTest::newRow("paylas 403") << u"paylas"_s << 403 << u"paylasim_yalniz_ekleyen"_s << M::PAYLASIM_YALNIZ_EKLEYEN;
        QTest::newRow("paylas 403 PDF") << u"paylas"_s << 403 << u"paylasim_yalniz_sahip"_s << M::PDF_PAYLASIM_YALNIZ_SAHIP;
        QTest::newRow("paylas 409") << u"paylas"_s << 409 << u"hazir_degil"_s << M::HENUZ_HAZIR_DEGIL;
        QTest::newRow("birak 404") << u"birak"_s << 404 << u"not_found"_s << M::KITAP_SILINDI;
        QTest::newRow("kanit 400") << u"kanit"_s << 400 << u"kanit_uyusmuyor"_s << M::SUNUCU_HATASI;
        QTest::newRow("kanit 413") << u"kanit"_s << 413 << u"kota_doldu"_s << kota;
        QTest::newRow("liste 401") << u"liste"_s << 401 << u"unauthorized"_s << M::SUNUCU_HATASI;
    }
    void grup_hata_metinleri()
    {
        QFETCH(QString, uc);
        QFETCH(int, durum);
        QFETCH(QString, kod);
        QFETCH(QString, metin);
        SahteHttpSunucusu sunucu([&](const SahteHttpSunucusu::Istek& i) {
            if (i.yol == "/v1/kitap/onay")   // kota_doldu'nun sayısı için (A1 m6)
                return SahteHttpSunucusu::Yanit{200, json({{u"version"_s, 1}, {u"accepted"_s, true},
                                                           {u"kullanim"_s, qint64(5) << 30}, {u"kota"_s, qint64(5) << 30}})};
            return SahteHttpSunucusu::Yanit{durum, json({{u"error"_s, kod}, {u"message"_s, u"Gizli Başlık"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        try {
            if (uc == u"ekle")
                http.ekle(u"u-gizlikimlik"_s);
            else if (uc == u"paylas")
                http.paylas(u"u-gizlikimlik"_s, u"Gizli Ad"_s);
            else if (uc == u"birak")
                http.birak(u"u-gizlikimlik"_s);
            else if (uc == u"kanit")
                http.kanitGonder(u"yAbc12345678"_s, QString(64, u'a'));
            else
                http.grupKitaplari({});
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.durum, durum);
            QCOMPARE(h.kod, kod);
            QCOMPARE(h.kullaniciMetni, metin);
            const QString ileti = QString::fromUtf8(h.what());
            for (const QString& gizli : {TOKEN, u"gizli"_s, u"yAbc"_s})
                QVERIFY2(!ileti.contains(gizli, Qt::CaseInsensitive), h.what());
        }
    }

    // Anlaşılmayan 200 yanıtı başarı sayılmaz.
    void grup_beklenmeyen_yanit()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"durum"_s, u"tamam"_s}, {u"bookId"_s, u"u-baska"_s}})};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        QVERIFY_EXCEPTION_THROWN(http.paylas(u"u-1"_s, {}), KitapHatasi);
        QVERIFY_EXCEPTION_THROWN(http.birak(u"u-1"_s), KitapHatasi);
        QVERIFY_EXCEPTION_THROWN(http.ekle(u"u-1"_s), KitapHatasi);
        QVERIFY_EXCEPTION_THROWN(http.grupKitaplari({}), KitapHatasi);
    }

    // Hatalı sunucu belleği dolduramaz: sınırı aşan yanıt kesilir, "ulaşılamadı" denmez.
    void grup_yanit_boyutu_sinirli()
    {
        QByteArray govde;
        SahteHttpSunucusu sunucu([&govde](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, govde};
        });
        HttpKitapSunucusu http(sunucu.adres(), TOKEN);
        const auto buyukMu = [](const std::function<void()>& cagri) {
            try {
                cagri();
                return false;
            } catch (const KitapHatasi& h) {
                return h.kod == u"yanit_cok_buyuk" && h.kullaniciMetni == KitapMetinleri::SUNUCU_HATASI;
            }
        };
        govde = QByteArray(64 * 1024 + 1, ' ');
        QVERIFY(buyukMu([&] { http.paylas(u"u-1"_s, {}); }));
        QVERIFY(buyukMu([&] { http.birak(u"u-1"_s); }));
        QVERIFY(buyukMu([&] { http.ekle(u"u-1"_s); }));
        QVERIFY(buyukMu([&] { http.kanitGonder(u"yAbc12345678"_s, QString(64, u'a')); }));
        govde = QByteArray(4 * 1024 * 1024 + 1, ' ');
        QVERIFY(buyukMu([&] { http.grupKitaplari({}); }));
        QVERIFY(buyukMu([&] { http.grupKapagi(u"u-1"_s, 0); }));
        govde.chop(1);
        QCOMPARE(http.grupKapagi(u"u-1"_s, 0).size(), govde.size());   // tam dilim geçer
    }
};

QTEST_GUILESS_MAIN(TstKitapHttp)
#include "tst_kitap_http.moc"
