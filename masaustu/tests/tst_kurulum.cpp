// Task 14: kurulum düzeni. Yapı dizini geçici bir öneke kurulur (`cmake --install <yapi> --prefix <tmp>`); kurulu
// ikili depodan bağımsız olarak kendi `share/kelam-okur/herkul` dizinini bulmalı (`--kaynak-denetimi`).
// Anytype Aşama 1 Task 10: yapı KELAM_ANYTYPE_MOTOR_DIZINI ile yapılandırıldıysa (KELAM_MOTOR_PAKETLI=1) motor
// `lib/kelam-okur/anytype/grpc-server` (çalıştırılabilir) ve lisansı `share/licenses/kelam-okur/anytype-ASAL-1.0.md`
// olarak kurulur; kurulu ikili motoru motorYolu() ile bulur. Önek yapı dizinindedir (/tmp RAM'de; motor ~165 MB).
// Okur Sunum ayrı bileşendir (`--component sunum`): düz kurulum onu kurmaz (ana paketin içeriği değişmez), dosyaları
// Okur'unkilerle çakışmaz, külliyatı yanındaki Okur'un `share/kelam-okur/herkul`ünden okur.

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "yardimci/Varlik.h"


using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

struct Kosu {
    int kod = -1;
    QString cikti;   // stdout
    QString hata;    // stderr
};

Kosu kos(const QString& program, const QStringList& argumanlar, const QProcessEnvironment& ortam, int sure = 120000)
{
    QProcess p;
    p.setProcessEnvironment(ortam);
    p.start(program, argumanlar);
    if (!p.waitForFinished(sure)) {
        p.kill();
        p.waitForFinished();
        return {-1, QString::fromLocal8Bit(p.readAllStandardOutput()), QString::fromLocal8Bit(p.readAllStandardError())};
    }
    return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1,
            QString::fromLocal8Bit(p.readAllStandardOutput()), QString::fromLocal8Bit(p.readAllStandardError())};
}

// Uygulamanın kaynak ve motor yolunu ortamdan seçmemesi için: KELAM_HERKUL ve KELAM_ANYTYPE_MOTORU yok, ekran yok.
QProcessEnvironment temizOrtam()
{
    QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
    ortam.remove(u"KELAM_HERKUL"_s);
    ortam.remove(u"KELAM_ANYTYPE_MOTORU"_s);
    ortam.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
    return ortam;
}

} // namespace

class TstKurulum : public QObject {
    Q_OBJECT

    QTemporaryDir onek_{QStringLiteral(KELAM_YAPI_DIZINI "/kurulum-XXXXXX")};
    QTemporaryDir sunumOnek_{QStringLiteral(KELAM_YAPI_DIZINI "/kurulum-sunum-XXXXXX")};

    static QStringList dosyalar(const QString& kok)
    {
        QStringList l;
        QDirIterator d(kok, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (d.hasNext())
            l << QDir(kok).relativeFilePath(d.next());
        l.sort();
        return l;
    }
    static Kosu bilesenKur(const QString& onek)
    {
        return kos(QStringLiteral(KELAM_CMAKE),
                   {u"--install"_s, QStringLiteral(KELAM_YAPI_DIZINI), u"--prefix"_s, onek, u"--component"_s, u"sunum"_s},
                   QProcessEnvironment::systemEnvironment(), 600000);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(onek_.isValid());
        const Kosu k = kos(QStringLiteral(KELAM_CMAKE),
                           {u"--install"_s, QStringLiteral(KELAM_YAPI_DIZINI), u"--prefix"_s, onek_.path()},
                           QProcessEnvironment::systemEnvironment(), 600000);
        QVERIFY2(k.kod == 0, qPrintable(k.cikti + k.hata));
    }

    void kurulum_duzeni()
    {
        const QDir d(onek_.path());
        const QStringList dosyalar{
            u"bin/kelam-okur"_s,
            u"share/applications/kelam-okur.desktop"_s,
            u"share/icons/hicolor/scalable/apps/kelam-okur.svg"_s,
            u"share/licenses/kelam-okur/Literata-OFL.txt"_s,
            u"share/licenses/kelam-okur/Lora-OFL.txt"_s,
            u"share/licenses/kelam-okur/PlusJakartaSans-OFL.txt"_s,
        };
        for (const QString& yol : dosyalar)
            QVERIFY2(QFileInfo::exists(d.filePath(yol)), qPrintable(yol));
        for (int n : {16, 32, 64, 128, 256, 512, 1024}) {
            const QString yol = u"share/icons/hicolor/%1x%1/apps/kelam-okur.png"_s.arg(n);
            QVERIFY2(QFileInfo::exists(d.filePath(yol)), qPrintable(yol));
        }
        QVERIFY(QFileInfo(d.filePath(u"bin/kelam-okur"_s)).isExecutable());
    }

    void kulliyat_kurulur()
    {
        const QDir d(onek_.path());
        // Özel varlık paketi olmayan yapı külliyat dizini kurmaz (yarım külliyat olmaz).
        QCOMPARE(QFileInfo::exists(d.filePath(u"share/kelam-okur/herkul"_s)), bool(KELAM_KULLIYAT_PAKETLI));
        sinama::varlikGerek(KELAM_KULLIYAT_PAKETLI, "kurulu külliyat");
        QVERIFY(QFileInfo::exists(d.filePath(u"share/kelam-okur/herkul/corpus/books.json"_s)));
        // Kapaklar dizini dolu (kitaplıkta kapaklar görünür).
        QVERIFY(!QDir(d.filePath(u"share/kelam-okur/herkul/covers"_s)).entryList(QDir::Files).isEmpty());
    }

    void masaustu_dosyasi()
    {
        QSettings s(QDir(onek_.path()).filePath(u"share/applications/kelam-okur.desktop"_s), QSettings::IniFormat);
        s.beginGroup(u"Desktop Entry"_s);
        QCOMPARE(s.value(u"Name"_s).toString(), u"Okur"_s);
        QCOMPARE(s.value(u"Exec"_s).toString(), u"kelam-okur"_s);
        QCOMPARE(s.value(u"Icon"_s).toString(), u"kelam-okur"_s);
        QCOMPARE(s.value(u"Type"_s).toString(), u"Application"_s);
    }

    void kurulu_ikili_kaynagi_bulur()
    {
        const Kosu k = kos(QDir(onek_.path()).filePath(u"bin/kelam-okur"_s), {u"--kaynak-denetimi"_s}, temizOrtam());
        const QStringList satirlar = k.cikti.trimmed().split(u'\n');
        QVERIFY2(satirlar.constLast().startsWith(u"anytype motoru: "_s), qPrintable(k.cikti + k.hata));
        if (KELAM_MOTOR_PAKETLI) {
            QCOMPARE(satirlar.constLast(),
                     u"anytype motoru: "_s
                         + QDir::cleanPath(QDir(onek_.path()).filePath(u"lib/kelam-okur/anytype/grpc-server"_s)));
        }
        sinama::varlikGerek(KELAM_KULLIYAT_PAKETLI, "kurulu külliyat");
        QVERIFY2(k.kod == 0, qPrintable(k.cikti + k.hata));
        QCOMPARE(satirlar.size(), 2);
        QCOMPARE(satirlar.at(0), QDir::cleanPath(QDir(onek_.path()).filePath(u"share/kelam-okur/herkul"_s)));
    }

    void anytype_motoru_ve_lisansi()
    {
        const QDir d(onek_.path());
        const QFileInfo motor(d.filePath(u"lib/kelam-okur/anytype/grpc-server"_s));
        QFile lisans(d.filePath(u"share/licenses/kelam-okur/anytype-ASAL-1.0.md"_s));
        if (!KELAM_MOTOR_PAKETLI) {
            // Motorsuz yapı motoru ve lisansını kurmaz (yarım paket olmaz).
            QVERIFY(!motor.exists());
            QVERIFY(!lisans.exists());
            return;
        }
        QVERIFY2(motor.isFile(), qPrintable(motor.filePath()));
        QVERIFY(motor.isExecutable());
        QCOMPARE(motor.size(), QFileInfo(QStringLiteral(KELAM_MOTOR_KAYNAGI)).size());
        QVERIFY2(lisans.open(QIODevice::ReadOnly), qPrintable(lisans.fileName()));
        QVERIFY(lisans.readLine().startsWith("Any Source Available License 1.0"));
    }

    void kaynak_yoksa_2()
    {
        QProcessEnvironment ortam = temizOrtam();
        ortam.insert(u"KELAM_HERKUL"_s, onek_.filePath(u"yok"_s));
        const Kosu k = kos(QDir(onek_.path()).filePath(u"bin/kelam-okur"_s), {u"--kaynak-denetimi"_s}, ortam);
        QCOMPARE(k.kod, 2);
        // Yalnız motor satırı: paket denetimleri (CI, mac-derle.sh) külliyatsız derlemede de motoru görebilmeli.
        QVERIFY2(k.cikti.startsWith(u"anytype motoru: "_s) && k.cikti.count(u'\n') == 1, qPrintable(k.cikti));
        QVERIFY(!k.hata.isEmpty());
    }

    void surum_satiri()
    {
        // Ekran gerekmez: QT_QPA_PLATFORM boşken de çalışmalı.
        QProcessEnvironment ortam = temizOrtam();
        ortam.remove(u"QT_QPA_PLATFORM"_s);
        ortam.remove(u"DISPLAY"_s);
        ortam.remove(u"WAYLAND_DISPLAY"_s);
        const Kosu k = kos(QDir(onek_.path()).filePath(u"bin/kelam-okur"_s), {u"--surum"_s}, ortam);
        QVERIFY2(k.kod == 0, qPrintable(k.hata));
        QCOMPARE(k.cikti, u"Okur 0.8.0\n"_s);
    }

    void sunum_ayri_bilesen()
    {
        // Düz kurulum (Okur paketi) Sunum'dan hiçbir şey taşımaz.
        const QStringList okur = dosyalar(onek_.path());
        QVERIFY2(okur.filter(u"sunum"_s).isEmpty(), qPrintable(okur.filter(u"sunum"_s).join(u' ')));

        QVERIFY(sunumOnek_.isValid());
        const Kosu k = bilesenKur(sunumOnek_.path());
        QVERIFY2(k.kod == 0, qPrintable(k.cikti + k.hata));
        QStringList beklenen{
            u"bin/okur-sunum"_s,
            u"share/applications/okur-sunum.desktop"_s,
            u"share/icons/hicolor/scalable/apps/okur-sunum.svg"_s,
            u"share/licenses/okur-sunum/Literata-OFL.txt"_s,
            u"share/licenses/okur-sunum/Lora-OFL.txt"_s,
            u"share/licenses/okur-sunum/PlusJakartaSans-OFL.txt"_s,
        };
        for (int n : {16, 32, 64, 128, 256, 512, 1024})
            beklenen << u"share/icons/hicolor/%1x%1/apps/okur-sunum.png"_s.arg(n);
        beklenen.sort();
        const QStringList sunum = dosyalar(sunumOnek_.path());
        QCOMPARE(sunum, beklenen);   // külliyat, motor ya da Okur'un başka dosyası yok
        for (const QString& yol : sunum)
            QVERIFY2(!okur.contains(yol), qPrintable(yol));
        QVERIFY(QFileInfo(sunumOnek_.filePath(u"bin/okur-sunum"_s)).isExecutable());

        QSettings s(sunumOnek_.filePath(u"share/applications/okur-sunum.desktop"_s), QSettings::IniFormat);
        s.beginGroup(u"Desktop Entry"_s);
        QCOMPARE(s.value(u"Name"_s).toString(), u"Okur Sunum"_s);
        QCOMPARE(s.value(u"Exec"_s).toString(), u"okur-sunum"_s);
        QCOMPARE(s.value(u"Icon"_s).toString(), u"okur-sunum"_s);
        QCOMPARE(s.value(u"StartupWMClass"_s).toString(), u"okur-sunum"_s);
        // Simge Okur'unkinin kopyası değil.
        QFile a(sunumOnek_.filePath(u"share/icons/hicolor/256x256/apps/okur-sunum.png"_s));
        QFile b(onek_.filePath(u"share/icons/hicolor/256x256/apps/kelam-okur.png"_s));
        QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
        QVERIFY(a.readAll() != b.readAll());
    }

    void sunum_kulliyati_okurdan_okur()
    {
        const Kosu kurulum = bilesenKur(onek_.path());   // Okur'un üstüne: iki paket aynı önekte
        QVERIFY2(kurulum.kod == 0, qPrintable(kurulum.cikti + kurulum.hata));
        const QString ikili = onek_.filePath(u"bin/okur-sunum"_s);
        const Kosu surum = kos(ikili, {u"--surum"_s}, temizOrtam());
        QCOMPARE(surum.cikti, u"Okur Sunum 0.8.0\n"_s);
        QProcessEnvironment ortam = temizOrtam();
        ortam.insert(u"KELAM_HERKUL"_s, onek_.filePath(u"yok"_s));
        QCOMPARE(kos(ikili, {u"--kaynak-denetimi"_s}, ortam).kod, 2);
        sinama::varlikGerek(KELAM_KULLIYAT_PAKETLI, "kurulu külliyat");
        const Kosu k = kos(ikili, {u"--kaynak-denetimi"_s}, temizOrtam());
        QVERIFY2(k.kod == 0, qPrintable(k.cikti + k.hata));
        QCOMPARE(k.cikti.trimmed(), QDir::cleanPath(onek_.filePath(u"share/kelam-okur/herkul"_s)));
    }
};

QTEST_GUILESS_MAIN(TstKurulum)
#include "tst_kurulum.moc"
