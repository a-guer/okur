// Okur Sunum uçtan uca: SunumVerisi, server/ kodunun kendisine karşı (127.0.0.1, uydurma okurlar; yardimci/sunum_vekili.py).
// SahteSunum'un sözleşmeye uyduğunu da bu sınama gösterir. Bağımlılık yoksa QSKIP; KELAM_KABUL_ZORUNLU=1 iken QFAIL.

#include "cekirdek/kulliyat/Kulliyat.h"
#include "sunum/SunumVerisi.h"
#include "yardimci/SahteSunum.h"

#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace kelam;
using namespace kelam::sunum;
using namespace kelam::sinama;
using Durum = SunumVerisi::Durum;

namespace {

const QString KITAP = u"herkul:pirlanta:deneme"_s;
const QString SOZCUK = u"zeytin|"_s, GIZLI = u"ruzgar|"_s;   // gizleme anahtarı yalnız TDV yarısıdır
constexpr int BEKLE = 15'000;

struct GercekSunucu {
    ~GercekSunucu()
    {
        surec.closeWriteChannel();
        if (surec.state() != QProcess::NotRunning && !surec.waitForFinished(10'000)) {
            surec.kill();
            surec.waitForFinished(5000);
        }
    }
    QProcess surec;
    QUrl adres;
    QString anahtar;

    bool ac(const QString& python, const QString& kok)
    {
        surec.setStandardErrorFile(QProcess::nullDevice());
        surec.setWorkingDirectory(QDir(kok).filePath(u"server"_s));
        // Sınama düşerse öksüz kalan sunucu, sınamayı koşturanın açık dosyalarını (flock kilidi) tutmasın.
        surec.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
        surec.start(python, {u"-B"_s, QDir(kok).filePath(u"masaustu/tests/yardimci/sunum_vekili.py"_s),
                             QDir(kok).filePath(u"server"_s)});
        const QJsonObject o = oku();
        adres = QUrl(o[u"adres"_s].toString());
        anahtar = o[u"anahtar"_s].toString();
        return adres.host() == u"127.0.0.1"_s && !anahtar.isEmpty();
    }
    QJsonObject oku()
    {
        while (!surec.canReadLine())
            if (!surec.waitForReadyRead(30'000))
                return {};
        return QJsonDocument::fromJson(surec.readLine()).object();
    }
    QJsonObject yap(const QString& is, const QString& okur, QJsonObject ek = {})
    {
        ek[u"is"_s] = is;
        ek[u"okur"_s] = okur;
        surec.write(QJsonDocument(ek).toJson(QJsonDocument::Compact) + '\n');
        const QJsonObject o = oku();
        if (!o[u"tamam"_s].toBool())
            qWarning().noquote() << "sunum_vekili:" << is;
        return o;
    }
    bool yaz(const QString& okur, const QString& ns, const QString& key, const QJsonValue& belge)
    {
        return yap(u"yaz"_s, okur, {{u"degisiklikler"_s, QJsonArray{QJsonObject{{u"ns"_s, ns}, {u"key"_s, key}, {u"doc"_s, belge}}}}})
            [u"tamam"_s].toBool();
    }
};

} // namespace

class TstSunumSunucu : public QObject {
    Q_OBJECT

    QTemporaryDir kok_;
    QString depo_, python_;

    void atla(const char* neden)
    {
        if (qEnvironmentVariable("KELAM_KABUL_ZORUNLU") == u"1"_s)
            QFAIL(neden);
        QSKIP(neden);
    }

private slots:
    void initTestCase()
    {
        depo_ = qEnvironmentVariable("KELAM_DEPO_KOKU");
        python_ = QStandardPaths::findExecutable(u"python3"_s);
        if (python_.isEmpty() || QProcess::execute(python_, {u"-c"_s, u"import cryptography, lxml"_s}) != 0)
            atla("python3 ya da python3'te cryptography/lxml yok: gerçek sunucu açılamıyor, sınama KOŞMADI.");
        else if (!QFile::exists(QDir(depo_).filePath(u"server/test_sunum.py"_s)))
            atla("Sunucu kaynağı yok (server/, açık depoda bulunmaz): sınama KOŞMADI.");
    }

    void bastan_sona()
    {
        QVERIFY(kulliyatYaz(kok_.path(), u"deneme"_s, 3, 2, [](int m, int s) {
            return u"Makale %1 sayfa %2: bahçedeki zeytin ağacı rüzgârla sallanır. Yaşlı zeytin sustu."_s.arg(m).arg(s);
        }));
        const QString paketKoku = kok_.filePath(u"onbellek/kitaplarim"_s);
        const auto kulliyat = std::make_shared<const Kulliyat>(kok_.path(), paketKoku);
        const Bolum bolum = kulliyat->bolum(*kulliyat->kitap(KITAP), 1);

        GercekSunucu s;
        QVERIFY(s.ac(python_, depo_));
        for (const QString& ad : {u"Ali"_s, u"Veli"_s, u"Izinsiz"_s})
            QVERIFY(s.yap(u"okur"_s, ad)[u"tamam"_s].toBool());
        for (const QString& ad : {u"Ali"_s, u"Veli"_s})
            QVERIFY(s.yap(u"izin"_s, ad, {{u"acik"_s, true}})[u"tamam"_s].toBool());

        const QString vurgu = u"@highlight-slot:1:40"_s;
        QVERIFY(s.yaz(u"Ali"_s, u"not"_s, u"n1"_s, notBelgesi(KITAP, bolum, u"zeytin ağacı"_s, u"uydurma not"_s, vurgu)));
        QVERIFY(s.yaz(u"Ali"_s, u"sozcuk"_s, SOZCUK, sozcukBelgesi(u"zeytin"_s)));
        QVERIFY(s.yaz(u"Ali"_s, u"sozcuk_bakis"_s, u"b1"_s, bakisBelgesi(SOZCUK, KITAP, bolum, u"zeytin"_s)));
        QVERIFY(s.yaz(u"Ali"_s, u"sozcuk_notu"_s, SOZCUK, kelimeNotuBelgesi(SOZCUK, u"kelime notu"_s)));
        QVERIFY(s.yaz(u"Ali"_s, u"sozcuk"_s, GIZLI, sozcukBelgesi(u"rüzgâr"_s)));
        QVERIFY(s.yaz(u"Ali"_s, u"sozcuk_bakis"_s, u"b2"_s, bakisBelgesi(GIZLI, KITAP, bolum, u"rüzgârla"_s)));
        QVERIFY(s.yaz(u"Ali"_s, u"tdv_gizli"_s, u"ruzgar"_s, QJsonObject{{u"tarih"_s, gunBasi(3)}}));
        // İki cihaz, iki gün.
        QVERIFY(s.yaz(u"Ali"_s, u"okuma_kaydi"_s, KITAP + u":2026-01-02:cihaz-a"_s, sureBelgesi(600'000)));
        QVERIFY(s.yaz(u"Ali"_s, u"okuma_kaydi"_s, KITAP + u":2026-01-02:cihaz-b"_s, sureBelgesi(60'000)));
        QVERIFY(s.yaz(u"Ali"_s, u"okuma_kaydi"_s, KITAP + u":2026-01-03:cihaz-a"_s, sureBelgesi(1'000)));
        QVERIFY(s.yaz(u"Izinsiz"_s, u"not"_s, u"g"_s, notBelgesi(KITAP, bolum, u"zeytin"_s, u"görünmemeli"_s, vurgu)));

        SunumVerisi v(kulliyat, paketKoku, {.yoklamaMs = 150, .cokIstekMs = 500, .zamanAsimiMs = 5000, .gizlemeMs = 30'000, .sayfa = 3},
                      {.yoklamaMs = 200, .paylasilmamisMs = 200, .zamanAsimiMs = 5000});
        v.baslat(s.adres, QString(43, u'y'));
        QTRY_COMPARE_WITH_TIMEOUT(v.durum(), Durum::AnahtarGecersiz, BEKLE);
        v.baslat(s.adres, s.anahtar);
        QTRY_COMPARE_WITH_TIMEOUT(v.durum(), Durum::Bagli, BEKLE);
        QCOMPARE(v.kisiler()->sayi(), 2);   // izin vermeyen hiç görünmez
        const auto kimlik = [&](int satir) { return v.kisiler()->data(v.kisiler()->index(satir), KisilerModeli::KimlikRol).toString(); };
        const QString ali = kimlik(0), veli = kimlik(1);
        QCOMPARE(v.kisiler()->etiket(ali), u"@Ali"_s);
        v.hepsiniSec(true);
        QTRY_VERIFY_WITH_TIMEOUT(v.ozet(ali) && v.ozet(veli), BEKLE);

        // İşaretler: vurgu ve tek bakış; listeden çıkarılan kelime yok.
        v.bolumleriIste(KITAP, {1, 2});
        QTRY_VERIFY_WITH_TIMEOUT(v.bolumIsaretleri(ali, KITAP, 1), BEKLE);
        QCOMPARE(v.bolumIsaretleri(ali, KITAP, 1)->isaretler.size(), 2);
        QVERIFY(v.bolumIsaretleri(ali, KITAP, 1)->yersizler.isEmpty());
        QCOMPARE(kelimeSatirlari(*v.ozet(ali), KITAP).size(), 1);
        v.istatistik(ali, KITAP);
        QTRY_VERIFY_WITH_TIMEOUT(v.istatistik(ali, KITAP).yerBelli, BEKLE);
        QCOMPARE(v.istatistik(ali, KITAP).sure, 661'000);
        QCOMPARE(v.istatistik(ali, KITAP).gunler.size(), 2);

        // Artımlı: yeni not gelir, silinen gider.
        QVERIFY(s.yaz(u"Ali"_s, u"not"_s, u"n2"_s, notBelgesi(KITAP, bolum, u"Yaşlı"_s, u"ikinci"_s, vurgu)));
        QVERIFY(s.yaz(u"Ali"_s, u"not"_s, u"n1"_s, QJsonValue()));
        QTRY_VERIFY_WITH_TIMEOUT(notSatirlari(*v.ozet(ali), KITAP).value(0).metin == u"ikinci"_s
                                     && notSatirlari(*v.ozet(ali), KITAP).size() == 1, BEKLE);

        // Kendi kitabı: paylaşılınca iner, bırakılınca silinir; kaydı kişide kalır.
        const QString kitap = s.yap(u"kitap"_s, u"Ali"_s)[u"kitap"_s].toString();
        QVERIFY(kitap.startsWith(u"u-"_s));
        QTRY_VERIFY_WITH_TIMEOUT(v.ozet(ali)->eklenenler.contains(kitap), BEKLE);
        QTest::qWait(600);
        QVERIFY(v.grupKitaplari().isEmpty());
        QVERIFY(!QFileInfo::exists(paketKoku + u'/' + kitap));
        QVERIFY(s.yap(u"paylas"_s, u"Ali"_s, {{u"kitap"_s, kitap}, {u"acik"_s, true}})[u"tamam"_s].toBool());
        QTRY_COMPARE_WITH_TIMEOUT(v.grupKitaplari().value(0).durum, PaylasilanKitap::Durum::Hazir, BEKLE);
        QVERIFY(kulliyat->bolum(*kulliyat->kitap(kitap), 0).metin.contains(u"Merhaba dünya."_s));
        QVERIFY(s.yap(u"paylas"_s, u"Ali"_s, {{u"kitap"_s, kitap}, {u"acik"_s, false}})[u"tamam"_s].toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(paketKoku + u'/' + kitap), BEKLE);
        QTRY_VERIFY_WITH_TIMEOUT(v.grupKitaplari().isEmpty(), BEKLE);

        // Sunum okurken sunucuda hiçbir satır değişmez.
        const QJsonValue once = s.yap(u"dokum"_s, {})[u"dokum"_s];
        QVERIFY(once.isString());
        v.sec(ali, false);
        v.sec(ali, true);
        QTest::qWait(600);
        QCOMPARE(s.yap(u"dokum"_s, {})[u"dokum"_s], once);

        // İzni kaldıran düşer; öbürü kalır.
        QVERIFY(s.yap(u"izin"_s, u"Ali"_s, {{u"acik"_s, false}})[u"tamam"_s].toBool());
        QTRY_COMPARE_WITH_TIMEOUT(v.kisiler()->sayi(), 1, BEKLE);
        QVERIFY(!v.ozet(ali) && !v.bolumIsaretleri(ali, KITAP, 1));
        QVERIFY(v.ozet(veli));
        // Yeniden izin verince aynı kimlikle, seçilmemiş döner.
        QVERIFY(s.yap(u"izin"_s, u"Ali"_s, {{u"acik"_s, true}})[u"tamam"_s].toBool());
        QTRY_COMPARE_WITH_TIMEOUT(v.kisiler()->sayi(), 2, BEKLE);
        QVERIFY(v.kisiler()->secililer() == QStringList{veli});
        v.sec(ali, true);
        QTRY_VERIFY_WITH_TIMEOUT(v.ozet(ali), BEKLE);
        QCOMPARE(notSatirlari(*v.ozet(ali), KITAP).size(), 1);
        // Eşitleme onayını geri çeken de düşer.
        QVERIFY(s.yap(u"onay"_s, u"Ali"_s, {{u"acik"_s, false}})[u"tamam"_s].toBool());
        QTRY_COMPARE_WITH_TIMEOUT(v.kisiler()->sayi(), 1, BEKLE);
        QVERIFY(!v.ozet(ali));
        QCOMPARE(v.durum(), Durum::Bagli);
    }
};

QTEST_MAIN(TstSunumSunucu)
#include "tst_sunum_sunucu.moc"
