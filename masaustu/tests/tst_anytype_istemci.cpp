#include <QtTest>

#include "cekirdek/anytype/AnytypeIstemcisi.h"

#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <signal.h>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {
// Yakalanan test çıktısı (ifade sızıntısı denetimi için).
QByteArray g_cikti;
void yakala(QtMsgType, const QMessageLogContext&, const QString& ileti) { g_cikti += ileti.toUtf8() + '\n'; }
}  // namespace

class TstAnytypeIstemci : public QObject {
    Q_OBJECT
private:
    QString motorYolu() const { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }
    MotorSureci::Ayar ayar(const QString& dizin) const { return {motorYolu(), dizin, std::chrono::seconds(30)}; }

    // Test içi yerel HTTP çağrısı (JSON API istemcisi Görev 5'in işi).
    int whoami(const QUrl& taban, const QByteArray& anahtar, QString* kapsam)
    {
        QNetworkAccessManager ag;
        QNetworkRequest r(QUrl(taban.toString() + u"/v2/auth/whoami"_s));
        r.setRawHeader("Authorization", "Bearer " + anahtar);
        r.setRawHeader("Anytype-Version", "2025-11-08");
        QNetworkReply* y = ag.get(r);
        QEventLoop d;
        QObject::connect(y, &QNetworkReply::finished, &d, &QEventLoop::quit);
        QTimer::singleShot(15000, &d, &QEventLoop::quit);
        d.exec();
        const int kod = y->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        *kapsam = QJsonDocument::fromJson(y->readAll()).object().value(u"scope"_s).toString();
        y->deleteLater();
        return kod;
    }

private slots:
    void initTestCase()
    {
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; gerçek motor sınaması atlandı");
    }

    void test_yerel_hesap_olusturur_ve_anahtar_alir()
    {
        QTemporaryDir d;
        AnytypeIstemcisi i;
        QString hata, ifade;
        QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
        QVERIFY(!i.motorSurumu(&hata).isEmpty());
        QElapsedTimer t;
        t.start();
        const auto o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
        qInfo() << "hesapOlustur ms:" << t.elapsed();
        QVERIFY2(o.has_value(), qPrintable(hata));
        QVERIFY(!o->hesapId.isEmpty());
        QVERIFY(!o->ilkAlanId.isEmpty());
        // LocalOnly kipte motor networkId döndürmez (boş olabilir); doluluğu zorunlu değil.
        QCOMPARE(ifade.split(u' ', Qt::SkipEmptyParts).size(), 12);
        QVERIFY(!i.apiAnahtari().isEmpty());
        QString kapsam;
        QCOMPARE(whoami(o->jsonApi, i.apiAnahtari(), &kapsam), 200);
        QCOMPARE(kapsam, u"jsonApi"_s);
        i.kapat();
        QVERIFY(!i.surec()->calisiyor());
    }

    void test_json_api_adresi_dogrulanir()
    {
        QTemporaryDir d;
        AnytypeIstemcisi i;
        QString hata, ifade;
        QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
        const auto o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
        QVERIFY2(o.has_value(), qPrintable(hata));
        QCOMPARE(o->jsonApi.host(), u"127.0.0.1"_s);
        QVERIFY(o->jsonApi.port() > 0);
        i.kapat();
    }

    void test_ayni_ifadeyle_yeniden_girer()
    {
        QTemporaryDir d;
        QString hata, ifade, birinciId;
        {
            AnytypeIstemcisi i;
            QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
            const auto o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
            QVERIFY2(o.has_value(), qPrintable(hata));
            birinciId = o->hesapId;
            i.kapat();
            QVERIFY(!i.surec()->calisiyor());
        }
        AnytypeIstemcisi j;
        QVERIFY2(j.baslat(ayar(d.path()), &hata), qPrintable(hata));
        QElapsedTimer t;
        t.start();
        const auto o2 = j.hesabaGir(ifade, AgKipi::YalnizYerel, &hata);
        qInfo() << "hesabaGir ms:" << t.elapsed();
        QVERIFY2(o2.has_value(), qPrintable(hata));
        QCOMPARE(o2->hesapId, birinciId);
        QVERIFY(o2->jsonApi.port() > 0);
        QVERIFY(!j.apiAnahtari().isEmpty());
        j.kapat();
    }

    void test_alan_tur_nesne_ara()
    {
        QTemporaryDir d;
        AnytypeIstemcisi i;
        QString hata, ifade;
        QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
        const auto o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
        QVERIFY2(o.has_value(), qPrintable(hata));

        const QString alan = i.alanOlustur(u"Kitaplar"_s, &hata);
        QVERIFY2(!alan.isEmpty(), qPrintable(hata));
        qInfo() << "alan id:" << alan;
        QVERIFY2(alan.contains(u'.'), "alan kimliği ?ids=full biçiminde (<cid>.<anahtar>) olmalı");

        QVERIFY2(!i.ozellikOlustur(alan,
                     QJsonObject{{u"key"_s, u"okur_kitap_kimligi"_s}, {u"name"_s, u"Okur Kitap Kimliği"_s},
                         {u"format"_s, u"text"_s}},
                     &hata)
                     .isEmpty(),
            qPrintable(hata));
        const QJsonObject tanim{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s}, {u"api_key"_s, u"kitap"_s},
            {u"layout"_s, u"basic"_s},
            {u"property_definitions"_s,
                QJsonArray{QJsonObject{{u"property"_s, u"okur_kitap_kimligi"_s}, {u"section"_s, u"hidden"_s}}}}};
        const QString tur = i.turOlustur(alan, tanim, &hata);
        QVERIFY2(!tur.isEmpty(), qPrintable(hata));

        const QString kimlik1 = u"sozler:ebe3a1c0"_s, kimlik2 = u"sozler:19d7f2b4"_s;
        auto belge = [&](const QString& ad, const QString& kimlik) {
            return QJsonObject{{u"type"_s, u"kitap"_s},
                {u"properties"_s, QJsonObject{{u"name"_s, ad}, {u"okur_kitap_kimligi"_s, kimlik}}},
                {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"Merhaba"_s}}}}};
        };
        const QString n1 = i.nesneOlustur(alan, belge(u"Sözler"_s, kimlik1), u"anahtar-1"_s, &hata);
        QVERIFY2(!n1.isEmpty(), qPrintable(hata));
        const QString n2 = i.nesneOlustur(alan, belge(u"Başka"_s, kimlik2), u"anahtar-2"_s, &hata);
        QVERIFY2(!n2.isEmpty(), qPrintable(hata));
        QVERIFY(n1 != n2);
        // Aynı tekrar anahtarı aynı nesneyi döndürür (çift oluşmaz).
        QCOMPARE(i.nesneOlustur(alan, belge(u"Sözler"_s, kimlik1), u"anahtar-1"_s, &hata), n1);

        const auto oku = i.nesneOku(alan, n1, &hata);
        QVERIFY2(oku.has_value(), qPrintable(hata));
        qInfo() << "nesneOku anahtarlar:" << oku->keys();

        // Arama dizinlemesi gecikebilir: sınama içinde sınırlı süre yokla.
        QJsonArray sonuc;
        QElapsedTimer t;
        t.start();
        const QString suzgec = u"okur_kitap_kimligi = \"%1\""_s.arg(kimlik1);
        do {
            sonuc = i.ara(alan, u"kitap"_s, suzgec, &hata);
            QVERIFY2(hata.isEmpty(), qPrintable(hata));
            if (!sonuc.isEmpty()) break;
            QTest::qWait(250);
        } while (t.elapsed() < 10000);
        qInfo() << "ara: sonuç" << sonuc.size() << "bekleme ms:" << t.elapsed();
        QCOMPARE(sonuc.size(), 1);
        QCOMPARE(sonuc.at(0).toObject().value(u"id"_s).toString(), n1);

        // Yamala: yeni blok ekle, created_blocks döner.
        const QJsonArray islem{QJsonObject{{u"op"_s, u"insert_blocks"_s},
            {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"Eklenen"_s}}}}}};
        const auto y = i.yamala(alan, n1, islem, &hata);
        QVERIFY2(y.has_value(), qPrintable(hata));
        QVERIFY(!y->value(u"created_blocks"_s).toObject().isEmpty());
        // 512'den fazla işlem istemci tarafında reddedilir.
        QJsonArray cok;
        for (int k = 0; k < 513; ++k) cok.append(islem.at(0));
        QVERIFY(!i.yamala(alan, n1, cok, &hata).has_value());
        QVERIFY2(hata.contains(u"512"_s), qPrintable(hata));
        // Var olmayan nesne okunamaz; hata metni dolar.
        QVERIFY(!i.nesneOku(alan, u"yok"_s, &hata).has_value());
        QVERIFY(!hata.isEmpty());
        qInfo() << "hata örneği:" << hata;
        i.kapat();
    }

    void test_ifade_gunluge_yazilmaz()
    {
        QTemporaryDir d;
        g_cikti.clear();
        const QtMessageHandler eski = qInstallMessageHandler(yakala);
        QString hata, ifade;
        QByteArray apiAnahtari, yerelSir;
        {
            AnytypeIstemcisi i;
            const bool ok = i.baslat(ayar(d.path()), &hata);
            std::optional<Oturum> o;
            if (ok) o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
            apiAnahtari = i.apiAnahtari();
            yerelSir = i.surec()->gizli();
            // hata metni de sızdırmamalı
            g_cikti += hata.toUtf8();
            i.kapat();
            qInstallMessageHandler(eski);
            QVERIFY2(ok && o.has_value(), qPrintable(hata));
        }
        const QStringList kelimeler = ifade.split(u' ', Qt::SkipEmptyParts);
        QCOMPARE(kelimeler.size(), 12);
        const QByteArray ikili = (kelimeler[0] + u' ' + kelimeler[1]).toUtf8();
        QFile log(d.filePath(u"motor.log"_s));
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QByteArray gunluk = log.readAll();
        QVERIFY2(!gunluk.contains(ikili), "ifade motor.log'a sızdı");
        QVERIFY2(!g_cikti.contains(ikili), "ifade test çıktısına sızdı");
        QVERIFY(!apiAnahtari.isEmpty());
        QCOMPARE(yerelSir.size(), 64);
        QVERIFY2(!gunluk.contains(apiAnahtari), "JSON API anahtarı motor.log'a sızdı");
        QVERIFY2(!gunluk.contains(yerelSir), "yerel API sırrı motor.log'a sızdı");
        QVERIFY2(!g_cikti.contains(apiAnahtari), "JSON API anahtarı test çıktısına sızdı");
    }


    // Kurulum yarıda kalırsa (Create'ten sonra JSON API adımı hatası) hesap geri alınır; aynı ifadeyle yeniden denenir.
    void test_yarim_kurulum_geri_alinir_ve_yeniden_denenir()
    {
        QTemporaryDir d;
        AnytypeIstemcisi i;
        QString hata, ifade;
        QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
        i.sonrakiJsonApiAdiminiBozdur();
        const auto o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
        QVERIFY(!o.has_value());
        QVERIFY(!hata.isEmpty());
        // Hesap ağda oluşmuş olabilir: ifade yine de çağırana verildi.
        QCOMPARE(ifade.split(u' ', Qt::SkipEmptyParts).size(), 12);
        QVERIFY(!i.hesapAcik());
        QVERIFY(i.apiAnahtari().isEmpty());
        // Yeniden deneme: aynı motor süreci, kaydedilmiş ifadeyle.
        const auto o2 = i.hesabaGir(ifade, AgKipi::YalnizYerel, &hata);
        QVERIFY2(o2.has_value(), qPrintable(hata));
        QVERIFY(i.hesapAcik());
        QString kapsam;
        QCOMPARE(whoami(o2->jsonApi, i.apiAnahtari(), &kapsam), 200);
        i.kapat();
    }

    void test_hesaba_gir_yarim_kurulum_geri_alinir()
    {
        QTemporaryDir d;
        QString hata, ifade;
        {
            AnytypeIstemcisi i;
            QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
            QVERIFY2(i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata).has_value(), qPrintable(hata));
            i.kapat();
        }
        AnytypeIstemcisi j;
        QVERIFY2(j.baslat(ayar(d.path()), &hata), qPrintable(hata));
        j.sonrakiJsonApiAdiminiBozdur();
        QVERIFY(!j.hesabaGir(ifade, AgKipi::YalnizYerel, &hata).has_value());
        QVERIFY(!j.hesapAcik());
        QVERIFY(j.apiAnahtari().isEmpty());
        QVERIFY2(j.hesabaGir(ifade, AgKipi::YalnizYerel, &hata).has_value(), qPrintable(hata));
        j.kapat();
    }

    // Motor beklenmedik biçimde ölürse durum sıfırlanır, motorDustu gelir; yeni baslat + hesabaGir çalışır.
    void test_motor_olunce_motor_dustu_ve_yeniden_kurulur()
    {
        QTemporaryDir d;
        AnytypeIstemcisi i;
        QString hata, ifade;
        QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
        QVERIFY2(i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata).has_value(), qPrintable(hata));
        QVERIFY(i.hesapAcik());
        QSignalSpy dustu(&i, &AnytypeIstemcisi::motorDustu);
        const qint64 pid = i.surec()->pid();
        QVERIFY(pid > 0);
        QCOMPARE(::kill(pid_t(pid), SIGKILL), 0);
        QVERIFY(dustu.wait(20000));
        QVERIFY(!i.hesapAcik());
        QVERIFY(i.apiAnahtari().isEmpty());
        QVERIFY(!i.surec()->calisiyor());

        QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
        const auto o = i.hesabaGir(ifade, AgKipi::YalnizYerel, &hata);
        QVERIFY2(o.has_value(), qPrintable(hata));
        QString kapsam;
        QCOMPARE(whoami(o->jsonApi, i.apiAnahtari(), &kapsam), 200);
        QCOMPARE(dustu.count(), 1);
        i.kapat();   // istenen kapanış motorDustu sayılmaz
        QCOMPARE(dustu.count(), 1);
    }

    // Saklı API anahtarı, motorun açtığı hesap anahtarın hesabıysa (anahtarHesabi) ve geçerliyse yeniden kullanılır (yeni
    // uygulama bağlantısı üretilmez); başka hesabınsa hiç denenmez, geçersizse yenisi alınır (Aşama 2 Görev 1, Step 0b).
    void test_sakli_api_anahtari_yeniden_kullanilir()
    {
        QTemporaryDir d;
        QString hata, ifade, hesap;
        QByteArray anahtar;
        {
            AnytypeIstemcisi i;
            QVERIFY2(i.baslat(ayar(d.path()), &hata), qPrintable(hata));
            const auto o = i.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
            QVERIFY2(o.has_value(), qPrintable(hata));
            hesap = o->hesapId;
            QCOMPARE(i.uygulamaBaglantisiSayisi(), 1);
            anahtar = i.apiAnahtari();
            i.kapat();
        }
        {
            AnytypeIstemcisi j;
            QVERIFY2(j.baslat(ayar(d.path()), &hata), qPrintable(hata));
            const auto o = j.hesabaGir(ifade, AgKipi::YalnizYerel, &hata, QString::fromLatin1(anahtar), hesap);
            QVERIFY2(o.has_value(), qPrintable(hata));
            QCOMPARE(j.uygulamaBaglantisiSayisi(), 0);   // LocalLinkCreateApp çağrılmadı
            QCOMPARE(j.apiAnahtari(), anahtar);
            QString kapsam;
            QCOMPARE(whoami(o->jsonApi, j.apiAnahtari(), &kapsam), 200);
            j.kapat();
        }
        {   // anahtar başka bir hesabın (ya da hesabı bilinmiyor): geçerli olsa da kullanılmaz
            AnytypeIstemcisi m;
            QVERIFY2(m.baslat(ayar(d.path()), &hata), qPrintable(hata));
            const auto o = m.hesabaGir(ifade, AgKipi::YalnizYerel, &hata, QString::fromLatin1(anahtar), u"baska-hesap"_s);
            QVERIFY2(o.has_value(), qPrintable(hata));
            QCOMPARE(m.uygulamaBaglantisiSayisi(), 1);
            QVERIFY(m.apiAnahtari() != anahtar);
            m.kapat();
        }
        {
            AnytypeIstemcisi k;
            QVERIFY2(k.baslat(ayar(d.path()), &hata), qPrintable(hata));
            const auto o = k.hesabaGir(ifade, AgKipi::YalnizYerel, &hata, u"gecersiz-anahtar"_s, hesap);
            QVERIFY2(o.has_value(), qPrintable(hata));
            QCOMPARE(k.uygulamaBaglantisiSayisi(), 1);   // geçersiz → yenisi üretildi
            QVERIFY(k.apiAnahtari() != "gecersiz-anahtar");
            QString kapsam;
            QCOMPARE(whoami(o->jsonApi, k.apiAnahtari(), &kapsam), 200);
            k.kapat();
        }
    }

};

QTEST_MAIN(TstAnytypeIstemci)
#include "tst_anytype_istemci.moc"
