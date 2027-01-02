// Bağlantıdan ekle (MD8) adres kuralları, resim türü, sınırlar ve hata metinleri: tasarım eki §5.1, §5.2, §10.
// Ortak fikstürler (Android AdresKuraliTest ile aynı): app/src/test/resources/baglanti/{adresler,resim-turleri,
// sinirlar}.json.

#include "cekirdek/baglanti/AdresDenetimi.h"
#include "cekirdek/baglanti/ResimTuru.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QTest>

using namespace kelam::baglanti;
namespace M = kelam::KitapMetinleri;

Q_DECLARE_METATYPE(std::optional<Hata>)

namespace {

QString fiksturYolu(const QString& ad)
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU", QStringLiteral(KELAM_DEPO_KOKU)) +
           QStringLiteral("/app/src/test/resources/baglanti/") + ad;
}

QJsonDocument fikstur(const QString& ad)
{
    QFile f(fiksturYolu(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("fikstür açılamadı");
    return QJsonDocument::fromJson(f.readAll());
}

// Ortak fikstürler açık depo anlık görüntüsüne girmez (app/src/test/resources/baglanti kopyalanmaz): orada atlanır.
// Tam depoda (app/src/main/AndroidManifest.xml varken) fikstür yoksa bu bir hatadır.
#define FIKSTUR_GEREK(ad)                                                                                         \
    do {                                                                                                          \
        if (!QFile::exists(fiksturYolu(QStringLiteral(ad)))) {                                                    \
            if (QFile::exists(qEnvironmentVariable("KELAM_DEPO_KOKU", QStringLiteral(KELAM_DEPO_KOKU)) +          \
                              QStringLiteral("/app/src/main/AndroidManifest.xml")))                               \
                QFAIL("ortak fikstür yok: " ad);                                                                  \
            QSKIP("ortak fikstür açık depo anlık görüntüsünde yok");                                              \
        }                                                                                                         \
    } while (false)

std::optional<Hata> hataAdindan(const QString& ad)
{
    if (ad == u"ADRES_GECERSIZ")
        return Hata::AdresGecersiz;
    if (ad == u"ADRES_YEREL")
        return Hata::YerelAdres;
    if (ad == u"ADRES_HTTPS_DEGIL")
        return Hata::HttpsDegil;
    qFatal("bilinmeyen hata adı");
}

// Girdinin vardığı hata: normalleştirilemiyorsa AdresGecersiz, yoksa adresHatasi.
std::optional<Hata> girdiHatasi(const QString& girdi)
{
    const auto n = adresiNormallestir(girdi);
    return n ? adresHatasi(*n) : std::optional<Hata>(Hata::AdresGecersiz);
}

} // namespace

class BaglantiAdresSinamasi : public QObject {
    Q_OBJECT

private slots:
    void ip_kurallari_data()
    {
        FIKSTUR_GEREK("adresler.json");
        QTest::addColumn<QString>("adres");
        QTest::addColumn<bool>("izinli");
        const QJsonArray ipler = fikstur(QStringLiteral("adresler.json")).object().value(u"ipler").toArray();
        QVERIFY(ipler.size() > 50);
        for (const QJsonValue& v : ipler) {
            const QJsonObject o = v.toObject();
            QTest::newRow(qPrintable(o.value(u"adres").toString()))
                << o.value(u"adres").toString() << o.value(u"izinli").toBool();
        }
    }
    void ip_kurallari()
    {
        QFETCH(QString, adres);
        QFETCH(bool, izinli);
        const QHostAddress ip(adres);
        QVERIFY2(!ip.isNull(), qPrintable(adres));
        QCOMPARE(ipIzinli(ip), izinli);
    }

    void adres_kurallari_data()
    {
        FIKSTUR_GEREK("adresler.json");
        QTest::addColumn<QString>("girdi");
        QTest::addColumn<QString>("normal");
        QTest::addColumn<std::optional<Hata>>("hata");
        const QJsonArray adresler = fikstur(QStringLiteral("adresler.json")).object().value(u"adresler").toArray();
        QVERIFY(adresler.size() > 30);
        int i = 0;
        for (const QJsonValue& v : adresler) {
            const QJsonObject o = v.toObject();
            const QString girdi = o.value(u"girdi").toString();
            const std::optional<Hata> hata = o.value(u"hata").isString()
                                                 ? hataAdindan(o.value(u"hata").toString())
                                                 : std::nullopt;
            QTest::addRow("%d %s", i++, qPrintable(girdi.left(60)))
                << girdi << o.value(u"normal").toString() << hata;
        }
    }
    void adres_kurallari()
    {
        QFETCH(QString, girdi);
        QFETCH(QString, normal);
        QFETCH(std::optional<Hata>, hata);
        if (hata) {
            QCOMPARE(girdiHatasi(girdi), hata);
            return;
        }
        const auto n = adresiNormallestir(girdi);
        QVERIFY(n.has_value());
        QCOMPARE(n->toString(QUrl::FullyEncoded), normal);
        QCOMPARE(adresHatasi(*n), std::nullopt);
    }

    // Fikstür dışında kalan kural uçları (Ruling B7, B15; Görev 4 düzeltmesi B18'in kuralları).
    void adres_ek_kurallar_data()
    {
        QTest::addColumn<QString>("adres");
        QTest::addColumn<std::optional<Hata>>("hata");
        const std::optional<Hata> yok;
        QTest::newRow("http doğrudan") << "http://ornek.org/" << std::optional(Hata::HttpsDegil);
        QTest::newRow("ftp") << "ftp://ornek.org/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("kullanıcı adı") << "https://u@ornek.org/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("kapı 80") << "https://ornek.org:80/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("kapı 443") << "https://ornek.org:443/" << yok;
        QTest::newRow("beş parçalı sayı") << "https://1.2.3.4.5/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("255 üstü parça") << "https://999.1.1.1/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("sayıyla biten ad") << "https://ornek.123/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("onaltılık son etiket") << "https://ornek.0x10/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("sayılı ama ad") << "https://ornek123.org/" << yok;
        QTest::newRow("0x yalın") << "https://0x/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("kısaltılmış 10") << "https://10.1/" << std::optional(Hata::YerelAdres);
        QTest::newRow("onaltılık genel") << "https://0x08080808/" << yok;
        QTest::newRow("yüzde kodlu") << "https://%31%32%37.0.0.1/" << std::optional(Hata::YerelAdres);
        QTest::newRow("yüzde kodlu ad") << "https://%6c%6fcalhost/" << std::optional(Hata::YerelAdres);
        QTest::newRow("sondaki nokta IP") << "https://10.0.0.1./" << std::optional(Hata::YerelAdres);
        QTest::newRow("IPv4 uyumlu ::/96") << "https://[::8.8.8.8]/" << std::optional(Hata::YerelAdres);
        QTest::newRow("SIIT") << "https://[::ffff:0:808:808]/" << std::optional(Hata::YerelAdres);
        QTest::newRow("yerel NAT64") << "https://[64:ff9b:1::808:808]/" << std::optional(Hata::YerelAdres);
        QTest::newRow("belgeleme 2001:db8") << "https://[2001:db8::5]/" << std::optional(Hata::YerelAdres);
        QTest::newRow("home.arpa büyük") << "https://A.HOME.ARPA/" << std::optional(Hata::YerelAdres);
        QTest::newRow("İ ile yerel") << QStringLiteral("https://İNTRANET/") << std::optional(Hata::YerelAdres);
        QTest::newRow("genel ad") << "https://ornek.org/yazi?a=1#b" << yok;
        QTest::newRow("yolda @") << "https://ornek.org/@yazar/yazi" << yok;
        QTest::newRow("sonek etiket sınırı") << "https://ornekhome.arpa/" << yok;
        QTest::newRow("sonekin kendisi") << "https://local/" << std::optional(Hata::YerelAdres);
        QTest::newRow("bölge kimliği") << "https://[fe80::1%25eth0]/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("boş kullanıcı") << "https://@ornek.org/" << std::optional(Hata::AdresGecersiz);
        QTest::newRow("3fff::/20") << "https://[3fff:fff::1]/" << std::optional(Hata::YerelAdres);
        QTest::newRow("5f00::/16") << "https://[5f00:1::1]/" << std::optional(Hata::YerelAdres);
    }
    void adres_ek_kurallar()
    {
        QFETCH(QString, adres);
        QFETCH(std::optional<Hata>, hata);
        const QUrl u(adres);
        QCOMPARE(adresHatasi(u), hata);
    }

    // Türkçe yerel ayarda büyük I'nın küçüğü ı olmaz: karşılaştırma yerel ayardan bağımsızdır.
    void turkce_yerel_ayar()
    {
        const QLocale onceki;
        QLocale::setDefault(QLocale(QLocale::Turkish, QLocale::Turkey));
        const auto n = adresiNormallestir(QStringLiteral("HTTPS://LOCALHOST/"));
        const auto m = adresiNormallestir(QStringLiteral("HTTP://WIKI.ORNEK.ORG/IZ"));
        const auto h = adresHatasi(QUrl(QStringLiteral("https://YAZICI.LOCAL/")));
        const auto i = adresHatasi(QUrl(QStringLiteral("https://X.INTERNAL/")));
        QLocale::setDefault(onceki);
        QVERIFY(n.has_value());
        QCOMPARE(adresHatasi(*n), std::optional(Hata::YerelAdres));
        QVERIFY(m.has_value());
        QCOMPARE(m->toString(QUrl::FullyEncoded), QStringLiteral("https://wiki.ornek.org/IZ"));
        QCOMPARE(h, std::optional(Hata::YerelAdres));
        QCOMPARE(i, std::optional(Hata::YerelAdres));
    }

    void yazili_ip()
    {
        QCOMPARE(yaziliIp(QUrl(QStringLiteral("https://0x7f000001/"))), QHostAddress(QStringLiteral("127.0.0.1")));
        QCOMPARE(yaziliIp(QUrl(QStringLiteral("https://[::ffff:a00:1]/"))),
                 QHostAddress(QStringLiteral("::ffff:10.0.0.1")));
        QCOMPARE(yaziliIp(QUrl(QStringLiteral("https://ornek.org/"))), std::nullopt);
        QCOMPARE(anaMakineAdi(QUrl(QStringLiteral("https://Ornek.ORG./a"))), QStringLiteral("ornek.org"));
        QCOMPARE(anaMakineAdi(QUrl(QStringLiteral("https://çiçek.example/"))), QStringLiteral("xn--iek-1lab.example"));
    }

    void normallestirme_bosluk()
    {
        const auto n = adresiNormallestir(QStringLiteral("  \t https://ornek.org/a \n"));
        QVERIFY(n.has_value());
        QCOMPARE(n->toString(QUrl::FullyEncoded), QStringLiteral("https://ornek.org/a"));
        QCOMPARE(adresiNormallestir(QString()), std::nullopt);
        QCOMPARE(adresiNormallestir(QStringLiteral("   ")), std::nullopt);
        QCOMPARE(adresiNormallestir(QStringLiteral("javascript:alert(1)")), std::nullopt);
    }

    void resim_turu_data()
    {
        FIKSTUR_GEREK("resim-turleri.json");
        QTest::addColumn<QByteArray>("bas");
        QTest::addColumn<QString>("tur");
        const QJsonArray satirlar = fikstur(QStringLiteral("resim-turleri.json")).array();
        QVERIFY(satirlar.size() >= 10);
        for (const QJsonValue& v : satirlar) {
            const QJsonObject o = v.toObject();
            QTest::newRow(qPrintable(o.value(u"ad").toString()))
                << QByteArray::fromHex(o.value(u"bas_hex").toString().toLatin1()) << o.value(u"tur").toString();
        }
    }
    void resim_turu()
    {
        QFETCH(QByteArray, bas);
        QFETCH(QString, tur);
        QCOMPARE(resimTuru(bas), tur);
    }

    void sinirlar_fiksturle_ayni()
    {
        FIKSTUR_GEREK("sinirlar.json");
        const QJsonObject d = fikstur(QStringLiteral("sinirlar.json")).object().value(u"degerler").toObject();
        const QList<QPair<QString, qint64>> sabitler = {
            {QStringLiteral("YONLENDIRME_AZAMI"), YONLENDIRME_AZAMI},
            {QStringLiteral("SAYFA_AZAMI"), SAYFA_AZAMI},
            {QStringLiteral("RESIM_SAYI_AZAMI"), RESIM_SAYI_AZAMI},
            {QStringLiteral("RESIM_AZAMI"), RESIM_AZAMI},
            {QStringLiteral("RESIM_TOPLAM_AZAMI"), RESIM_TOPLAM_AZAMI},
            {QStringLiteral("ESZAMANLI_RESIM"), ESZAMANLI_RESIM},
            {QStringLiteral("BAGLANTI_SURESI_MS"), BAGLANTI_SURESI_MS},
            {QStringLiteral("SAYFA_SURESI_MS"), SAYFA_SURESI_MS},
            {QStringLiteral("RESIM_SURESI_MS"), RESIM_SURESI_MS},
            {QStringLiteral("INDIRME_SURESI_MS"), INDIRME_SURESI_MS},
        };
        for (const auto& [ad, deger] : sabitler) {
            QVERIFY2(d.contains(ad), qPrintable(ad));
            QCOMPARE(d.value(ad).toInteger(), deger);
        }
    }

    void hata_metinleri()
    {
        QCOMPARE(hataMetni(Hata::AdresGecersiz), M::ADRES_GECERSIZ);
        QCOMPARE(hataMetni(Hata::HttpsDegil), M::ADRES_HTTPS_DEGIL);
        QCOMPARE(hataMetni(Hata::YerelAdres), M::ADRES_YEREL);
        QCOMPARE(hataMetni(Hata::Ulasilamadi), M::SAYFA_ULASILAMADI);
        QCOMPARE(hataMetni(Hata::ZamanAsimi), M::SAYFA_ZAMAN_ASIMI);
        QCOMPARE(hataMetni(Hata::Bulunamadi), M::SAYFA_BULUNAMADI);
        QCOMPARE(hataMetni(Hata::GirisGerekli), M::SAYFA_GIRIS_GEREKLI);
        QCOMPARE(hataMetni(Hata::HttpHatasi, 500), QStringLiteral("Sayfa açılmadı; site bir hata döndürdü (500)."));
        QCOMPARE(hataMetni(Hata::CokYonlendirme), M::YONLENDIRME_COK);
        QCOMPARE(hataMetni(Hata::CokBuyuk), M::SAYFA_COK_BUYUK);
        QCOMPARE(hataMetni(Hata::HtmlDegil), M::SAYFA_HTML_DEGIL);
        QCOMPARE(hataMetni(Hata::Sertifika), M::SERTIFIKA_HATASI);
        QCOMPARE(hataMetni(Hata::ResimGecersiz), M::RESIM_ALINAMADI);
        QCOMPARE(hataMetni(Hata::Iptal), QString());
        const IndirmeHatasi h(Hata::HttpHatasi, 503);
        QCOMPARE(h.tur, Hata::HttpHatasi);
        QCOMPARE(h.httpKodu, 503);
    }
};

QTEST_GUILESS_MAIN(BaglantiAdresSinamasi)
#include "tst_baglanti_adres.moc"
