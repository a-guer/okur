// Sınama ikilisi ctest dışında (ortam değişkenleri verilmeden) koşulsa da kullanıcının ayarına, verisine, önbelleğine ve
// Anytype uygulamasının klasörüne (custom.css) dokunmaz (yardimci/SinamaYalitimi.cpp). Bu sınama kullanıcının dosyalarını açmaz: yalnız yolları karşılaştırır. CTest
// girdisi bu değişkenleri bilerek vermez.

#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeUygulamasi.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QStringList DEGISKENLER{u"KELAM_AYAR_DOSYASI"_s, u"KELAM_VERI_DIZINI"_s, u"KELAM_ONBELLEK_DIZINI"_s,
                              u"KELAM_ANYTYPE_UYGULAMA_KOKU"_s};

QStringList yollar()
{
    // Birden çok kök dönerse (gerçek Anytype klasörleri) hepsi denetlenir.
    return QStringList{ayarDosyasi()->fileName(), Kaynaklar::veriDizini(), Kaynaklar::onbellekDizini()}
        + anytype::varsayilanKokler();
}

// Bu ikilinin ayrı bir süreci: `yollari_yaz`'ın bastığı yollar.
QStringList altSurec(const QProcessEnvironment& ortam)
{
    QProcess p;
    p.setProcessEnvironment(ortam);
    p.start(QCoreApplication::applicationFilePath(), {u"yollari_yaz"_s});
    if (!p.waitForFinished(30000) || p.exitCode() != 0)
        return {};
    QStringList l;
    for (const QString& satir : QString::fromLocal8Bit(p.readAllStandardOutput()).split(u'\n'))
        if (satir.startsWith("YOL "_L1))
            l << satir.mid(4).trimmed();
    return l;
}

} // namespace

class TstYalitim : public QObject {
    Q_OBJECT

private slots:
    void gercek_dizinlere_dusmez()
    {
        const QString gecici = QDir::tempPath() + u'/';
        const QStringList gercek{QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation),
                                 QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation),
                                 QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)};
        for (const QString& yol : yollar()) {
            QVERIFY2(yol.startsWith(gecici), qPrintable(yol));
            for (const QString& g : gercek)
                QVERIFY2(!yol.startsWith(g + u'/'), qPrintable(yol));
        }
    }

    // Okur Sunum (tasarım 2026-12-26 §4): ad değişince bütün yazma yolları o adın klasörüne geçer. Okur için konmuş
    // değişkenler (burada SinamaYalitimi'nin verdikleri) okunmaz; külliyat yerinde kalır. Yalnız yollar: dosya açılmaz.
    void baska_uygulama_adi_kendi_klasorunde()
    {
        const QString kulliyat = Kaynaklar::herkulKoku();
        const QStringList okur{ayarDosyasi()->fileName(), Kaynaklar::veriDizini(), Kaynaklar::onbellekDizini(),
                               Kaynaklar::kitaplarimKoku(), Kaynaklar::sayfaGoruntusuKoku()};
        QCOMPARE(Kaynaklar::uygulamaAdi(), u"kelam-okur"_s);
        {
            const auto geri = qScopeGuard([] { Kaynaklar::uygulamaAdiAyarla(u"kelam-okur"_s); });
            Kaynaklar::uygulamaAdiAyarla(u"okur-sunum"_s);
            QCOMPARE(Kaynaklar::uygulamaAdi(), u"okur-sunum"_s);
            QVERIFY2(ayarDosyasi()->fileName().endsWith(u"/okur-sunum/okur-sunum.ini"_s), qPrintable(ayarDosyasi()->fileName()));
            const QString veri = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/okur-sunum"_s;
            const QString onbellek = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/okur-sunum"_s;
            QCOMPARE(Kaynaklar::veriDizini(), veri);
            QCOMPARE(Kaynaklar::onbellekDizini(), onbellek);
            // Grupla paylaşılan kitapların paketleri Sunum'da kalıcı değildir: silinebilir önbellekte.
            QCOMPARE(Kaynaklar::kitaplarimKoku(), onbellek + u"/kitaplarim"_s);
            QCOMPARE(Kaynaklar::sayfaGoruntusuKoku(), onbellek + u"/kitap-sayfa"_s);
            QCOMPARE(Kaynaklar::herkulKoku(), kulliyat);
        }
        const QStringList sonra{ayarDosyasi()->fileName(), Kaynaklar::veriDizini(), Kaynaklar::onbellekDizini(),
                                Kaynaklar::kitaplarimKoku(), Kaynaklar::sayfaGoruntusuKoku()};
        QCOMPARE(sonra, okur);
    }

    // İstemci dalgası m5 ve `okuma` sınamasının koşut koşudaki kararsızlığı: "Aslını göster" görüntülerinin kökü veri
    // dizinine bağlı. Aynı önbellek dizinini paylaşan iki veri dizini (KELAM_VERI_DIZINI ile ikinci profil; ctest'in
    // ortak önbelleğindeki koşut sınama süreçleri) birbirinin görüntülerini süpürmez ya da başka hesap damgasıyla
    // boşaltmaz. Öntanımlı veri dizininde yer değişmez (<önbellek>/kitap-sayfa). k5 dalga denetimi Minor 2: öbürlerinin
    // kökü kendi veri dizininin içinde (<veri>/onbellek/kitap-sayfa): ortak önbellekte kardeş açılıp koşudan koşuya
    // birikmez; veri dizini (sınamanın geçici dizini, silinen profil) silinince görüntüleri de gider.
    void sayfa_goruntusu_koku_veri_dizinine_bagli()
    {
        const QByteArray eski = qgetenv("KELAM_VERI_DIZINI");
        const auto geri = qScopeGuard([&] { qputenv("KELAM_VERI_DIZINI", eski); });
        const QString kok = Kaynaklar::onbellekDizini() + u"/kitap-sayfa"_s;
        const QString veriA = QDir::tempPath() + u"/a/veri"_s, veriB = QDir::tempPath() + u"/b/veri"_s;
        qputenv("KELAM_VERI_DIZINI", veriA.toUtf8());
        const QString a = Kaynaklar::sayfaGoruntusuKoku();
        qputenv("KELAM_VERI_DIZINI", veriB.toUtf8());
        const QString b = Kaynaklar::sayfaGoruntusuKoku();
        QCOMPARE(a, veriA + u"/onbellek/kitap-sayfa"_s);
        QCOMPARE(b, veriB + u"/onbellek/kitap-sayfa"_s);
        QVERIFY2(!a.startsWith(Kaynaklar::onbellekDizini() + u'/'), qPrintable(a));   // ortak önbellekte değil
        qputenv("KELAM_VERI_DIZINI", veriA.toUtf8() + "/");   // aynı dizin
        QCOMPARE(Kaynaklar::sayfaGoruntusuKoku(), a);
        qunsetenv("KELAM_VERI_DIZINI");   // öntanımlı veri dizini (yalnız yol; dosyaya dokunulmaz)
        QCOMPARE(Kaynaklar::sayfaGoruntusuKoku(), kok);
    }

    // Yalnız alt süreç için: yolları basar.
    void yollari_yaz()
    {
        for (const QString& yol : yollar())
            fprintf(stdout, "YOL %s\n", qPrintable(yol));
        fflush(stdout);
    }

    // Her süreç kendi dizinini alır ve bitince siler; ortamdan verilen değer değişmez.
    void surec_basina_ve_ortama_saygili()
    {
        QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
        for (const QString& d : DEGISKENLER)
            ortam.remove(d);
        const QStringList bir = altSurec(ortam), iki = altSurec(ortam);
        QCOMPARE(bir.size(), DEGISKENLER.size());
        QCOMPARE(iki.size(), DEGISKENLER.size());
        for (int i = 0; i < DEGISKENLER.size(); ++i) {
            QVERIFY2(bir.at(i) != iki.at(i) && bir.at(i) != yollar().at(i), qPrintable(bir.at(i)));
            QVERIFY2(bir.at(i).startsWith(QDir::tempPath() + u'/'), qPrintable(bir.at(i)));
            QVERIFY2(!QFileInfo::exists(QFileInfo(bir.at(i)).path()), qPrintable(bir.at(i)));
        }

        const QTemporaryDir dizin;
        const QStringList verilen{dizin.filePath(u"a.ini"_s), dizin.filePath(u"v"_s), dizin.filePath(u"o"_s),
                                  dizin.filePath(u"k"_s)};
        for (int i = 0; i < DEGISKENLER.size(); ++i)
            ortam.insert(DEGISKENLER.at(i), verilen.at(i));
        QCOMPARE(altSurec(ortam), verilen);
    }
};

QTEST_GUILESS_MAIN(TstYalitim)
#include "tst_yalitim.moc"
