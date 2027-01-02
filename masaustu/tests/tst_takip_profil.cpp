// Takip'in imzalı okuyucu profili (karar T3-m7): GERÇEK sunucuya (python3 server/forest_server.py, 127.0.0.1, boş
// kapı, geçici dizin) karşı masaüstünün gerçek veri servisi (VeriServisi; GUI yok). Takip tarafını
// tests/yardimci/takip_vekili.py yapar: Takip'in çağrıları ve biçimi (AdminApi: hesap + bekleyen cihaz, sendName).
//
// Telefon (ForestSyncEngine.applyProfile) gibi: gelen kutusundaki profil, okuyucu anahtarıyla açılıp yöneticinin
// "profile:<id>" imzasıyla doğrulanınca ad (ve kullanıcı adı) uygulanır; imzasız/yanlış imzalı, başka okuyucunun, adı
// boş ya da yöneticinin imza zamanı (issuedAt) uygulanandan eski profil sessizce yok sayılır. Takip'te ad değişince
// sonraki yenilemede masaüstüne de yansır, uygulama yeniden açılınca kalır; çıkış, başka hesaba geçiş ve aynı hesaba
// yeniden bağlanma eski bir adı geri getirmez. Ne sunucu ne masaüstü günlüğüne ad yazılır.
//
// Sınama işlevleri sırayla aynı sunucu ve veri dizinini kullanır. python3'te cryptography yoksa (sunucu onsuz açılmaz)
// QSKIP; KELAM_KABUL_ZORUNLU=1 (kapı koşusu, e2e ile aynı ad) iken QFAIL.

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "arayuz/VeriServisi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/SirDeposu.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 SANIYE = 1000;

// Sınama boyunca bütün Qt iletileri (masaüstü günlüğü): ad yazılmadığı denetlenir. Qt ileti işleyicisi her iş
// parçacığından çağrılabilir: liste kilitle korunur, okuyan kopya alır (profil denetimi M4).
QMutex iletiKilidi;
QStringList& iletiListesi()
{
    static QStringList l;
    return l;
}
QStringList iletiler()
{
    const QMutexLocker kilit(&iletiKilidi);
    return iletiListesi();
}
QtMessageHandler oncekiIsleyici = nullptr;
void iletiTopla(QtMsgType tur, const QMessageLogContext& baglam, const QString& ileti)
{
    {
        const QMutexLocker kilit(&iletiKilidi);
        iletiListesi().append(ileti);
    }
    if (oncekiIsleyici)
        oncekiIsleyici(tur, baglam, ileti);
}

// Günlüklerde geçmemesi gereken adlar ve kullanıcı adları (sınamada Takip'in verdikleri).
const QStringList ADLAR{u"Ayşe"_s, u"Yılmaz"_s, u"Kaya"_s, u"ayse"_s, u"Veli Demir"_s, u"veli42"_s, u"Sahte Ad"_s,
                        u"Başkasının"_s, u"Eski Ad"_s};

struct Masaustu {
    Masaustu(const QString& dizin, qint64* saat)
    {
        const QString sirYolu = QDir(dizin).filePath(u"sirlar.json"_s);
        s.saatAyarla([saat] { return *saat; });
        s.sirDeposuFabrikasiAyarla([sirYolu](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(sirYolu);
        });
        s.baslat(QDir(dizin).filePath(u"veri"_s));
    }
    QString durum(const QString& anahtar) { return s.depo()->durum(anahtar).value_or(QString()); }
    qint64 surum() { return durum(HesapDeposu::PROFIL_SURUMU).toLongLong(); }
    VeriServisi s;
};

} // namespace

class TstTakipProfil : public QObject {
    Q_OBJECT

    QTemporaryDir dizin_;
    QString python_, vekil_, adres_, veri_, kimlikA_;
    QProcess sunucu_;
    qint64 saat_ = 1'766'300'000'000;

    QJsonObject takip(const QStringList& argumanlar)
    {
        QProcess p;
        p.start(python_, QStringList{vekil_} + argumanlar);
        if (!p.waitForFinished(120'000) || p.exitCode() != 0) {
            qWarning().noquote() << "takip_vekili:" << argumanlar.value(0) << "başarısız";
            return {};
        }
        return QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    }

    // Takip ad gönderir (sendName); true: profil bu hesabın tek cihazına mühürlendi (vekil başarılı).
    [[nodiscard]] bool adGonder(const QString& kimlik, const QString& ad, const QString& kullaniciAdi, qint64 verilis,
                                const QStringList& ek = {})
    {
        return takip(QStringList{u"ad"_s, adres_, kimlik, ad, kullaniciAdi, QString::number(verilis)} + ek)
                   .value(u"cihazlar"_s)
                   .toInt()
               == 1;
    }

    // Plan ekranı açılır (planlariYenile(true)): son denemeden 10 sn'den çok sonra; gelen kutusu (profil) sorulur.
    void yenile(Masaustu& m)
    {
        saat_ += 11 * SANIYE;
        m.s.planlariYenile(true);
    }

    // Bağlan ekranı: kod Takip'ten; sonuç kayitBitti.
    [[nodiscard]] std::optional<KayitSonucu> baglan(Masaustu& m, const QString& kod)
    {
        QSignalSpy bitti(&m.s, &VeriServisi::kayitBitti);
        m.s.kayitOl(varsayilanSunucu(), kod, saat_, 1);
        if (bitti.size() != 1)
            return std::nullopt;
        const auto sonuc = bitti.first().first().value<KayitSonucu>();
        if (sonuc.tur != KayitSonucu::Tur::Tamam) {
            qWarning().noquote() << "kayıt:" << sonuc.kod << sonuc.ileti;
            return std::nullopt;
        }
        return sonuc;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dizin_.isValid());
        const QString kok = qEnvironmentVariable("KELAM_DEPO_KOKU");
        QVERIFY2(!kok.isEmpty(), "KELAM_DEPO_KOKU (kelam_test verir)");
        python_ = QStandardPaths::findExecutable(u"python3"_s);
        if (python_.isEmpty() || QProcess::execute(python_, {u"-c"_s, u"import cryptography"_s}) != 0) {
            const char* neden = "python3 ya da python3'te cryptography yok: gerçek sunucu açılamıyor, Takip profili "
                                "sınaması KOŞMADI. Kapı koşusunda (KELAM_KABUL_ZORUNLU=1) bu düşüştür.";
            if (qEnvironmentVariable("KELAM_KABUL_ZORUNLU") == u"1"_s)
                QFAIL(neden);
            QSKIP(neden);
        }
        if (!QFile::exists(QDir(kok).filePath(u"server/forest_server.py"_s))) {
            const char* neden = "Sunucu kaynağı yok (server/, açık depoda bulunmaz): Takip profili sınaması KOŞMADI. "
                                "Kapı koşusunda (KELAM_KABUL_ZORUNLU=1) bu düşüştür.";
            if (qEnvironmentVariable("KELAM_KABUL_ZORUNLU") == u"1"_s)
                QFAIL(neden);
            QSKIP(neden);
        }
        oncekiIsleyici = qInstallMessageHandler(iletiTopla);
        vekil_ = QDir(kok).filePath(u"masaustu/tests/yardimci/takip_vekili.py"_s);
        const QJsonObject kurulum = takip({u"kur"_s, dizin_.path()});
        adres_ = kurulum.value(u"adres"_s).toString();
        QVERIFY(QUrl(adres_).host() == u"127.0.0.1"_s);
        sunucu_.setProcessChannelMode(QProcess::MergedChannels);
        sunucu_.setStandardOutputFile(dizin_.filePath(u"sunucu.log"_s));
        sunucu_.start(python_, {QDir(kok).filePath(u"server/forest_server.py"_s), u"--config"_s,
                                dizin_.filePath(u"config.json"_s)});
        QVERIFY(sunucu_.waitForStarted());
        QVERIFY(takip({u"bekle"_s, adres_}).isEmpty() && sunucu_.state() == QProcess::Running);
        // Uygulamanın kendi yolları: sunucu KELAM_SUNUCU, yönetici anahtarı KELAM_YONETICI_ANAHTARI.
        qputenv("KELAM_SUNUCU", adres_.toUtf8());
        qputenv("KELAM_YONETICI_ANAHTARI", kurulum.value(u"yonetici"_s).toString().toUtf8());
        QVERIFY(VeriServisi::baglantiVar());
        veri_ = dizin_.filePath(u"masaustu"_s);
        QVERIFY(QDir().mkpath(veri_));
    }

    void cleanupTestCase()
    {
        if (oncekiIsleyici) {
            qInstallMessageHandler(oncekiIsleyici);
            oncekiIsleyici = nullptr;
        }
        if (sunucu_.state() != QProcess::NotRunning) {
            sunucu_.terminate();
            if (!sunucu_.waitForFinished(5000))
                sunucu_.kill();
            sunucu_.waitForFinished(5000);
        }
    }

    void takipAdiMasaustuneYansir()
    {
        const QJsonObject hesap = takip({u"hesap"_s, adres_, u"ayse"_s, u"Ayşe Okur"_s, u"Masaüstü"_s});
        kimlikA_ = hesap.value(u"userId"_s).toString();
        QVERIFY(!kimlikA_.isEmpty());
        {
            Masaustu m(veri_, &saat_);
            QVERIFY(m.s.depo());
            const auto kayit = baglan(m, hesap.value(u"kod"_s).toString());
            QVERIFY(kayit);
            // Kayıt yanıtında ad yok: onaydan önce telefon gibi kimlik gösterilir.
            QCOMPARE(kayit->hesap.hesapSatiri(), kimlikA_ + u" · Masaüstü"_s);

            QSignalSpy hesapSpy(&m.s, &VeriServisi::hesapDegisti);
            yenile(m);   // Takip henüz ad göndermedi
            QCOMPARE(m.durum(HesapDeposu::AD), kimlikA_);
            QCOMPARE(m.surum(), qint64(0));
            // İlk yanıt sunucunun hangi kayıtları aldığını da söyler (kayıt planı Görev 11): hesap bir kez bildirilir.
            QCOMPARE(hesapSpy.size(), 1);
            QVERIFY(!hesapSpy.first().first().value<HesapBilgisi>().yetenek.isEmpty());
            hesapSpy.clear();

            // Sunucu (ya da araya giren) yöneticinin imzası olmayan bir profil verir: yok sayılır (sürüme yine bakıldı).
            QVERIFY(adGonder(kimlikA_, u"Sahte Ad"_s, u"ayse"_s, 1766300000000, {u"--yanlis-imza"_s}));
            yenile(m);
            QCOMPARE(m.durum(HesapDeposu::AD), kimlikA_);
            QCOMPARE(m.durum(HesapDeposu::KULLANICI_ADI), QString());
            QCOMPARE(m.surum(), qint64(1));
            QCOMPARE(hesapSpy.size(), 0);

            // Takip cihazı onaylar ve imzalı profili gönderir: ad ve kullanıcı adı uygulanır, ekrana bildirilir.
            QVERIFY(adGonder(kimlikA_, u"Ayşe Okur"_s, u"ayse"_s, 1766300001000));
            yenile(m);
            QCOMPARE(m.durum(HesapDeposu::AD), u"Ayşe Okur"_s);
            QCOMPARE(m.durum(HesapDeposu::KULLANICI_ADI), u"ayse"_s);
            QCOMPARE(m.surum(), qint64(2));
            QCOMPARE(hesapSpy.size(), 1);
            const auto bilgi = hesapSpy.last().first().value<HesapBilgisi>();
            QVERIFY(bilgi.bagli);
            QCOMPARE(bilgi.hesapSatiri(), u"Ayşe Okur · Masaüstü"_s);

            // Aynı profil yeniden sorulunca bir şey değişmez (bildirim yok).
            yenile(m);
            QCOMPARE(hesapSpy.size(), 1);

            // Yöneticinin gerçek imzası ama başka okuyucunun profili ("profile:<başka id>"), bu cihaza mühürlü: yok
            // sayılır. Bağlam yereldeki hesaptan kurulur, sunucunun sözünden değil.
            QVERIFY(adGonder(kimlikA_, u"Başkasının Adı"_s, u"baska"_s, 1766300001200,
                             {u"--imza-hesabi"_s, u"KK-0099"_s}));
            const qsizetype baglamOncesi = iletiler().size();
            yenile(m);
            // Kutu açıldı, imza bağlamda düştü: "imzası değil" uyarısı tam bir kez (profil denetimi M3; kutu
            // açılamadığı için geçmiş olmasın).
            const QStringList baglamIletileri = iletiler().mid(baglamOncesi);
            QCOMPARE(baglamIletileri.filter(u"imzası değil"_s).size(), 1);
            QCOMPARE(m.surum(), qint64(3));
            QCOMPARE(m.durum(HesapDeposu::AD), u"Ayşe Okur"_s);
            QCOMPARE(m.durum(HesapDeposu::KULLANICI_ADI), u"ayse"_s);
            QCOMPARE(hesapSpy.size(), 1);

            // Takip'te ad değişir: sonraki yenilemede masaüstüne yansır.
            QVERIFY(adGonder(kimlikA_, u"Ayşe Yılmaz"_s, u"ayse"_s, 1766300002000));
            yenile(m);
            QCOMPARE(m.durum(HesapDeposu::AD), u"Ayşe Yılmaz"_s);
            QCOMPARE(hesapSpy.size(), 2);
            QCOMPARE(hesapSpy.last().first().value<HesapBilgisi>().hesapSatiri(), u"Ayşe Yılmaz · Masaüstü"_s);

            // Yöneticinin imzaladığı ama daha eski (geri getirilen) ad: yok sayılır.
            QVERIFY(adGonder(kimlikA_, u"Eski Ad"_s, u"ayse"_s, 1766300001500));
            yenile(m);
            QCOMPARE(m.surum(), qint64(5));
            QCOMPARE(m.durum(HesapDeposu::AD), u"Ayşe Yılmaz"_s);
            // Adı boş profil: yok sayılır; günlükte imza sorunu değil, "ad yok" denir.
            const qsizetype once = iletiler().size();
            QVERIFY(adGonder(kimlikA_, u"   "_s, u"ayse"_s, 1766300003000));
            yenile(m);
            QCOMPARE(m.surum(), qint64(6));
            QCOMPARE(m.durum(HesapDeposu::AD), u"Ayşe Yılmaz"_s);
            QCOMPARE(hesapSpy.size(), 2);
            const QStringList bu = iletiler().mid(once);
            QVERIFY2(bu.filter(u"profilinde ad yok"_s).size() == 1, qPrintable(bu.join(u'\n')));
            QVERIFY2(bu.filter(u"imzası değil"_s).isEmpty(), qPrintable(bu.join(u'\n')));
        }
        // Uygulama yeniden açılır: uygulanan ad kalır.
        Masaustu m(veri_, &saat_);
        QSignalSpy hesapSpy(&m.s, &VeriServisi::hesapDegisti);
        m.s.hesapYukle(2);
        QCOMPARE(hesapSpy.size(), 1);
        const auto bilgi = hesapSpy.first().first().value<HesapBilgisi>();
        QVERIFY(bilgi.bagli);
        QCOMPARE(bilgi.hesapSatiri(), u"Ayşe Yılmaz · Masaüstü"_s);
    }

    // Çıkış, başka hesaba geçiş ve aynı hesaba yeniden bağlanma: her hesap kendi adını alır, önceki hesabın adı
    // görünmez; çıkıştan sonra da eski imzalı ad geri gelmez (imza zamanı hesaba bağlı ve çıkışta kalır).
    void cikisVeHesapDegisimi()
    {
        QVERIFY2(!kimlikA_.isEmpty(), "takipAdiMasaustuneYansir önce koşmalı (sıra bağımlı, M4)");
        Masaustu m(veri_, &saat_);
        m.s.hesapYukle(3);
        QCOMPARE(m.surum(), qint64(6));
        m.s.cikis();
        QCOMPARE(m.durum(HesapDeposu::AD), QString());
        QCOMPARE(m.durum(HesapDeposu::PROFIL_SURUMU), QString());
        QCOMPARE(m.durum(HesapDeposu::AD_ZAMANI_ONEKI + kimlikA_), u"1766300002000"_s);

        // Başka hesap (B): adı yok, sonra Takip ad verir. B'nin cihaz satırının sunucu sürümü 1'den başlar (A'nınki
        // 6'ydı) ve B'nin imza zamanı A'nın uygulanmış zamanından eskidir: ikisi de hesaba bağlı, B'nin adı uygulanır.
        const QJsonObject b = takip({u"hesap"_s, adres_, u"veli42"_s, u"Veli Demir"_s, u"Masaüstü"_s});
        const QString kimlikB = b.value(u"userId"_s).toString();
        QVERIFY(!kimlikB.isEmpty() && kimlikB != kimlikA_);
        auto kayit = baglan(m, b.value(u"kod"_s).toString());
        QVERIFY(kayit);
        QCOMPARE(kayit->hesap.hesapSatiri(), kimlikB + u" · Masaüstü"_s);
        yenile(m);
        QCOMPARE(m.durum(HesapDeposu::AD), kimlikB);
        QVERIFY(adGonder(kimlikB, u"Veli Demir"_s, u"veli42"_s, 1766300000500));
        QSignalSpy hesapSpy(&m.s, &VeriServisi::hesapDegisti);
        yenile(m);
        QCOMPARE(m.surum(), qint64(1));
        QCOMPARE(m.durum(HesapDeposu::AD), u"Veli Demir"_s);
        QCOMPARE(m.durum(HesapDeposu::KULLANICI_ADI), u"veli42"_s);
        QCOMPARE(hesapSpy.size(), 1);
        QCOMPARE(hesapSpy.last().first().value<HesapBilgisi>().hesapSatiri(), u"Veli Demir · Masaüstü"_s);

        // A'ya (aynı kurulum) yeniden bağlanılır: B'nin adı ve kullanıcı adı kalmaz, A'nın adı onaydan önce kimliktir.
        const QJsonObject a = takip({u"cihaz"_s, adres_, kimlikA_, u"Masaüstü"_s});
        kayit = baglan(m, a.value(u"kod"_s).toString());
        QVERIFY(kayit);
        QCOMPARE(kayit->hesap.hesapSatiri(), kimlikA_ + u" · Masaüstü"_s);
        QCOMPARE(m.durum(HesapDeposu::KULLANICI_ADI), QString());
        // Daha önce uygulanmış imzalı ad yeniden gelir (yeni anahtara yeniden mühürlü): geri getirilmez.
        QVERIFY(adGonder(kimlikA_, u"Ayşe Yılmaz"_s, u"ayse"_s, 1766300002000));
        yenile(m);
        QCOMPARE(m.durum(HesapDeposu::AD), kimlikA_);
        // Takip'in yeni imzası (onayda sendName, yeni issuedAt): uygulanır.
        QVERIFY(adGonder(kimlikA_, u"Ayşe Kaya"_s, u"ayse"_s, 1766300004000));
        yenile(m);
        QCOMPARE(m.durum(HesapDeposu::AD), u"Ayşe Kaya"_s);
        QCOMPARE(m.durum(HesapDeposu::KULLANICI_ADI), u"ayse"_s);
    }

    // Ne sunucu ne masaüstü günlüğüne ad ya da kullanıcı adı yazılır.
    void gunluktekiAdlar()
    {
        QFile gunluk(dizin_.filePath(u"sunucu.log"_s));
        QVERIFY(gunluk.open(QIODevice::ReadOnly));
        const QString sunucu = QString::fromUtf8(gunluk.readAll());
        const QString masaustu = iletiler().join(u'\n');
        QVERIFY(!iletiler().isEmpty());   // toplayıcı çalışıyor (en azından "Sunucuya bağlanıldı")
        // Doğru dosya, gerçekten yakalanmış: sunucunun açılış satırı orada (profil denetimi M2; boş ya da yanlış yol
        // sessizce "ad yok" geçmesin).
        QVERIFY2(sunucu.contains(u"listening on 127.0.0.1:"_s), qPrintable(sunucu.left(500)));
        for (const QString& ad : ADLAR) {
            QVERIFY2(!sunucu.contains(ad), qPrintable(u"sunucu günlüğünde: "_s + ad));
            QVERIFY2(!masaustu.contains(ad), qPrintable(u"masaüstü günlüğünde: "_s + ad));
        }
    }
};

QTEST_GUILESS_MAIN(TstTakipProfil)
#include "tst_takip_profil.moc"
