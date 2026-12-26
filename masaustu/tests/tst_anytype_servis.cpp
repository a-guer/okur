// AnytypeServisi (kelam-anytype iş parçacığı): kalıcı kuyruk, yeniden giriş yok, bekleme, çıkış temizliği; motor
// bulucu. Motorlu bölüm KELAM_ANYTYPE_MOTORU yoksa QSKIP (ağ kipi KELAM_ANYTYPE_AG=yerel → YalnizYerel).

#include "arayuz/AnytypeServisi.h"
#include "arayuz/AnytypeVekili.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/AnytypeGostergesi.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/MotorBulucu.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/anytype/OturumDenetcisi.h"
#include "cekirdek/anytype/OzelCss.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "yardimci/Varlik.h"

#include "yardimci/SahteAnytype.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QMutex>
#include <QScopeGuard>
#include <QElapsedTimer>
#include <QTimer>
#include <QtTest>

#include <csignal>

#include <atomic>
#include <memory>
#include <optional>

using namespace Qt::StringLiterals;
using namespace kelam;

namespace {

using kelam::sinama::KULLANICI_CSS, kelam::sinama::okurCss, kelam::sinama::SahteAnytype, kelam::sinama::YAZI_TIPI_ANAHTARI;

QString motorEnv() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }

void dosyaYaz(const QString& yol, const QByteArray& icerik = "x", bool calistirilabilir = false)
{
    QDir().mkpath(QFileInfo(yol).absolutePath());
    QFile f(yol);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(icerik);
    if (calistirilabilir)
        f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
}

// Servis + iş parçacığı. baslat() servis iş parçacığında çağrılır ve beklenir.
struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;

    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        is.setObjectName(u"kelam-anytype-test"_s);
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
    }
    ~Calisan() { durdur(); }
    // Servisi kendi iş parçacığında yok eder.
    void durdur()
    {
        if (!servis)
            return;
        AnytypeServisi* s = servis.release();
        QMetaObject::invokeMethod(s, [s] { s->deleteLater(); }, Qt::QueuedConnection);
        is.quit();
        is.wait();
    }
    template <typename F> void yurut(F&& f)
    {
        QMetaObject::invokeMethod(servis.get(), std::forward<F>(f), Qt::BlockingQueuedConnection);
    }
    void isEkle(const QString& tur, const QString& anahtar, const QJsonObject& veri)
    {
        AnytypeIsi i{tur, anahtar, veri};
        AnytypeServisi* s = servis.get();
        QMetaObject::invokeMethod(s, [s, i] { s->isEkle(i); }, Qt::QueuedConnection);
    }
};

// Servis iş parçacığı ile sınama iş parçacığı arasında paylaşılan sahte oturum kaydı.
struct PaylasilanKayit : anytype::OturumKaynagi {
    mutable QMutex kilit;
    anytype::OturumKaydi kayit;
    bool okunamaz = false;
    int yazimlar = 0;
    QList<anytype::OturumKaydi> yazilanlar;
    std::optional<anytype::OturumKaydi> oku(QString* hata) override
    {
        QMutexLocker l(&kilit);
        if (okunamaz) {
            *hata = u"okunamadı"_s;
            return std::nullopt;
        }
        return kayit;
    }
    bool yaz(const anytype::OturumKaydi& k, QString*) override
    {
        QMutexLocker l(&kilit);
        kayit = k;
        ++yazimlar;
        yazilanlar.append(k);
        return true;
    }
    QList<anytype::OturumKaydi> gecmis() const
    {
        QMutexLocker l(&kilit);
        return yazilanlar;
    }
    anytype::OturumKaydi anlik() const
    {
        QMutexLocker l(&kilit);
        return kayit;
    }
    template <typename F> void degistir(F&& f)
    {
        QMutexLocker l(&kilit);
        f(*this);
    }
};

AnytypeServisi::Ayar oturumluAyar(const QString& dizin)
{
    AnytypeServisi::Ayar a;
    a.veriDizini = dizin;
    a.ag = anytype::AgKipi::YalnizYerel;
    a.otomatikBaslat = false;
    a.kendiliginden = false;   // işleri sınama ekler (kendiliğinden eşitleme: tst_anytype_esitleyici)
    a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
        return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
    };
    a.oturumAcik = true;
    a.cihaz = u"A"_s;
    a.cihazAdi = u"Ev"_s;
    a.kapanisUyariMs = 500;
    a.oturumAraligiMs = 100;
    return a;
}

AnytypeServisi::Ayar ayarKur(const QString& dizin)
{
    AnytypeServisi::Ayar a;
    a.veriDizini = dizin;
    a.ag = anytype::AgKipi::YalnizYerel;
    a.otomatikBaslat = false;
    a.kendiliginden = false;   // işleri sınama ekler (kendiliğinden eşitleme: tst_anytype_esitleyici)
    a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
        return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
    };
    return a;
}

// Anahtar zinciri gibi davranan bellek deposu (tür AnahtarZinciri): ifade kalıcı sayılır.
struct SahteZincir : SirDeposu {
    QHash<QString, QByteArray> d;
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
    bool yaz(const QString& a, const QByteArray& v) override { d.insert(a, v); return true; }
    std::optional<QByteArray> oku(const QString& a) override
    {
        return d.contains(a) ? std::optional(d.value(a)) : std::nullopt;
    }
    bool sil(const QString& a) override { d.remove(a); return true; }
};

std::optional<QString> yaziTipiAnahtari(const QString& dizin)
{
    Depo d(QDir(dizin).filePath(u"kelam.sqlite"_s));
    return d.ac() ? d.durum(YAZI_TIPI_ANAHTARI) : std::nullopt;
}

// sirlar.json'daki adlar (değerler okunmaz).
QStringList sirDosyasiAdlari(const QString& dizin)
{
    QFile f(QDir(dizin).filePath(u"sirlar.json"_s));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().keys();
}

}  // namespace

class TstAnytypeServis : public QObject {
    Q_OBJECT

    static QStringList kuyrukKayitlari(const QString& dizin)
    {
        Depo d(QDir(dizin).filePath(u"kelam.sqlite"_s));
        if (!d.ac())
            return {};
        QStringList s;
        for (const auto& [a, v] : d.durumlar(u"anytype.kuyruk."_s))
            s << v;
        return s;
    }

private slots:
    // ---------------------------------------------------------------- oturum (§5.5), motorsuz
    // Uzun kuyruk: uyarı süresi dolunca yeni iş alınmaz; en çok süren iş biter; oturum bırakılır ve kapanisHazir gelir.
    void test_kapanis_uyarisi_bitince_yeni_is_alinmaz()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto sayac = std::make_shared<std::atomic<int>>(0);
        PaylasilanKayit kayit;
        Calisan c(oturumluAyar(dizin.path()));
        c.servis->isleyiciEkle(u"x"_s, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            QThread::msleep(40);
            ++*sayac;
            return true;
        });
        QSignalSpy hazir(c.servis.get(), &AnytypeServisi::kapanisHazir);
        QSignalSpy istendi(c.servis.get(), &AnytypeServisi::kapanmaIstendi);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, QDateTime::currentMSecsSinceEpoch());
        });
        for (int i = 0; i < 200; ++i)
            c.isEkle(u"x"_s, QString::number(i), {});
        QTRY_VERIFY_WITH_TIMEOUT(sayac->load() >= 3, 10000);
        QCOMPARE(kayit.anlik().cihaz, u"A"_s);   // oturum alındı
        QElapsedTimer t;
        t.start();
        kayit.degistir([](PaylasilanKayit& k) {   // B kapatma istedi
            k.kayit.istek = anytype::KapatmaIstegi{u"B"_s, u"Dizüstü"_s, QDateTime::currentMSecsSinceEpoch()};
        });
        QTRY_COMPARE_WITH_TIMEOUT(hazir.size(), 1, 10000);
        const qint64 gecen = t.elapsed();
        QCOMPARE(istendi.size(), 1);
        QVERIFY2(gecen < 1500, qPrintable(QString::number(gecen)));   // 500 ms uyarı + en çok süren iş + tik aralığı
        const int sayiHazirda = sayac->load();
        QVERIFY(sayiHazirda < 200);
        QTest::qWait(400);
        QCOMPARE(sayac->load(), sayiHazirda);          // kapanıştan sonra hiçbir yeni iş
        QVERIFY(kayit.anlik().bos());                  // oturum bırakıldı
        int boy = 0;
        c.yurut([&] { boy = c.servis->kuyrukBoyu(); });
        QVERIFY(boy > 0);   // kalan işler kalıcı kuyrukta (bir sonraki açılışta sürer)
    }
    // İleri birleşme, soğuk açılış: ilk oturum kararı yayınlanan varsayılanla (Serbest) aynı olsa da oturumKarariVerildi
    // yayılır (oturumDegisti yayılmaz): vekil Defter'in bekleyen metnini ancak bundan sonra yazdırır.
    void test_ilk_oturum_karari_serbest_olsa_da_yayilir()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        PaylasilanKayit kayit;
        Calisan c(oturumluAyar(dizin.path()));
        QSignalSpy karar(c.servis.get(), &AnytypeServisi::oturumKarariVerildi);
        QSignalSpy oturum(c.servis.get(), &AnytypeServisi::oturumDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, QDateTime::currentMSecsSinceEpoch());
        });
        QTRY_VERIFY(karar.size() >= 1);
        QCOMPARE(kayit.anlik().cihaz, u"A"_s);   // oturum alındı: Serbest
        QCOMPARE(oturum.size(), 0);               // yayınlanan durum değişmedi
    }

    // Hesaptaki cihazların adları Defter için saklanır ("kim yazdı"); öğrenilince açık Defter'e haber gider.
    void test_cihaz_adlari_saklanir()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        PaylasilanKayit kayit;
        kayit.kayit.adlar.insert(u"T"_s, u"Telefon"_s);
        Calisan c(oturumluAyar(dizin.path()));
        QSignalSpy degisti(c.servis.get(), &AnytypeServisi::defterDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, QDateTime::currentMSecsSinceEpoch());
        });
        QTRY_COMPARE(degisti.size(), 1);
        QVERIFY(degisti[0][0].toString().isEmpty());
        Depo d(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        const QHash<QString, QString> beklenen{{u"T"_s, u"Telefon"_s}, {u"A"_s, u"Ev"_s}};
        QCOMPARE(anytype::defter_kaydi::cihazlar(d), beklenen);
        QTest::qWait(300);
        QCOMPARE(degisti.size(), 1);   // değişmeyen adlar yazılmaz
        QCOMPARE(kayit.anlik().adlar.size(), 2);
    }
    // 8c düzeltme turu 1 (M3): notun işaretindeki bu cihazın adı tek yerden: hesabın cihaz adı, yoksa (macOS'ta bilgisayar adı,)
    // makine adı; sondaki ".local"/".lan" atılır. Defter verisi de servisin oturum adı da bunu kullanır.
    void cihaz_adi_okunur()
    {
        namespace dk = anytype::defter_kaydi;
        QCOMPARE(dk::adiSadele(u"ornek-MacBook-Pro.local"_s), u"ornek-MacBook-Pro"_s);
        QCOMPARE(dk::adiSadele(u"kutu.LAN"_s), u"kutu"_s);
        QCOMPARE(dk::adiSadele(u"  Ofis Mac "_s), u"Ofis Mac"_s);
        QCOMPARE(dk::adiSadele(u"local"_s), u"local"_s);
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        Depo d(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        const QString makine = dk::cihazAdi(d);
        QVERIFY(!makine.isEmpty());
        QVERIFY(!makine.endsWith(u".local"_s) && !makine.endsWith(u".lan"_s));
        d.durumYaz(u"cihaz.kurulum"_s, u"A"_s);
        QCOMPARE(dk::oku(d, u"k"_s).cihazlar.value(u"A"_s), makine);
        d.durumYaz(HesapDeposu::CIHAZ_ADI, u"Ofis Mac"_s);
        QCOMPARE(dk::cihazAdi(d), u"Ofis Mac"_s);
        QCOMPARE(dk::oku(d, u"k"_s).cihazlar.value(u"A"_s), u"Ofis Mac"_s);
    }
    // Kapanış uyarısı sürerken oturum yeniden kurulursa (motor düşüp yeniden kuruldu: oturumuBaslat) kapanış sürer:
    // yeni denetçi Kapatılıyor'da başlar, B'nin isteği silinmez, uyarının bitiş anı (10 sn sınırı) korunur.
    void test_uyari_sirasinda_oturum_yeniden_kurulursa_kapanis_surer()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto sayac = std::make_shared<std::atomic<int>>(0);
        PaylasilanKayit kayit;
        Calisan c(oturumluAyar(dizin.path()));
        c.servis->isleyiciEkle(u"x"_s, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            QThread::msleep(40);
            ++*sayac;
            return true;
        });
        QSignalSpy hazir(c.servis.get(), &AnytypeServisi::kapanisHazir);
        QSignalSpy istendi(c.servis.get(), &AnytypeServisi::kapanmaIstendi);
        QSignalSpy oturum(c.servis.get(), &AnytypeServisi::oturumDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, 1000);
        });
        QTRY_COMPARE_WITH_TIMEOUT(kayit.anlik().cihaz, u"A"_s, 5000);
        QElapsedTimer t;
        t.start();
        kayit.degistir([](PaylasilanKayit& k) {
            k.kayit.istek = anytype::KapatmaIstegi{u"B"_s, u"Dizüstü"_s, QDateTime::currentMSecsSinceEpoch()};
        });
        QTRY_COMPARE_WITH_TIMEOUT(istendi.size(), 1, 5000);
        const int yazimOnce = int(kayit.gecmis().size());
        // Motor yeniden kuruldu: denetçi yeniden oluşur.
        c.yurut([&] { c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, 1000); });
        QTest::qWait(150);   // yeni denetçinin ilk tik'leri (oturum aralığı 100 ms), uyarı (500 ms) bitmeden
        QVERIFY(kayit.anlik().istek && kayit.anlik().istek->cihaz == u"B"_s);   // istek silinmedi
        int durum = -1;
        c.yurut([&] { durum = int(c.servis->sinamaDenetci()->durum()); });
        QCOMPARE(durum, int(anytype::OturumDenetcisi::Durum::Kapatiliyor));
        // Uyarı bitmeden gelen uzun kuyruk: özgün bitiş anında durur (sıfırlanmış sınır 200 × 40 ms sürerdi).
        for (int i = 0; i < 200; ++i)
            c.isEkle(u"x"_s, QString::number(i), {});
        QTRY_COMPARE_WITH_TIMEOUT(hazir.size(), 1, 15000);
        QVERIFY2(t.elapsed() < 1500, qPrintable(QString::number(t.elapsed())));
        QVERIFY(sayac->load() < 200);
        QCOMPARE(istendi.size(), 1);   // uyarı yeniden başlamadı
        for (const QList<QVariant>& o : oturum)   // kaydetmeye (Serbest) dönülmedi
            QVERIFY(o.at(0).toInt() != int(anytype::OturumDenetcisi::Durum::Serbest) || o == oturum.first());
        const auto gecmis = kayit.gecmis();
        for (qsizetype i = yazimOnce; i < gecmis.size(); ++i)   // yeniden kurulumdan sonra isteği silen yazım yok
            QVERIFY(gecmis.at(i).bos() || (gecmis.at(i).istek && gecmis.at(i).istek->cihaz == u"B"_s));
        QVERIFY(kayit.anlik().bos());   // sonunda oturum bırakıldı
    }
    // "Yine de burada kaydet" ile oturum başkasına geçtiyse eski cihaz hiçbir şey yazmaz.
    void test_oturum_devralindiysa_hic_yazilmaz()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto sayac = std::make_shared<std::atomic<int>>(0);
        PaylasilanKayit kayit;
        Calisan c(oturumluAyar(dizin.path()));
        c.servis->isleyiciEkle(u"x"_s, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            QThread::msleep(40);
            ++*sayac;
            return true;
        });
        QSignalSpy hazir(c.servis.get(), &AnytypeServisi::kapanisHazir);
        QSignalSpy oturum(c.servis.get(), &AnytypeServisi::oturumDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, 1000);
        });
        for (int i = 0; i < 200; ++i)
            c.isEkle(u"x"_s, QString::number(i), {});
        QTRY_VERIFY_WITH_TIMEOUT(sayac->load() >= 3, 10000);
        kayit.degistir([](PaylasilanKayit& k) {   // B oturumu zorla aldı (kendi işaretiyle)
            const qint64 an = QDateTime::currentMSecsSinceEpoch();
            k.kayit = anytype::OturumKaydi{};
            k.kayit.cihaz = u"B"_s;
            k.kayit.ad = u"Dizüstü"_s;
            k.kayit.acilis = 2000;
            k.kayit.nabiz = an;
            k.kayit.istek = anytype::KapatmaIstegi{u"B"_s, u"Dizüstü"_s, an};
        });
        QTRY_COMPARE_WITH_TIMEOUT(hazir.size(), 1, 10000);
        // Kapatılıyor, devralındı olarak yayınlandı: vekil yerel kapıyı da kapatır.
        QVERIFY(!oturum.isEmpty());
        QCOMPARE(oturum.last().at(0).toInt(), int(anytype::OturumDenetcisi::Durum::Kapatiliyor));
        QCOMPARE(oturum.last().at(2).toBool(), true);
        const int sayiHazirda = sayac->load();
        QTest::qWait(300);
        QCOMPARE(sayac->load(), sayiHazirda);
        QCOMPARE(kayit.anlik().cihaz, u"B"_s);   // B'nin kaydına dokunulmadı
        // Uyarı başladığı andan beri (en çok bir iş payıyla) yazım durmuş olmalı: 200 işin tamamı değil.
        QVERIFY(sayiHazirda < 60);
    }
    // Belirsiz: kayıt okunamıyorsa Anytype'a hiçbir şey yazılmaz; okunur okunmaz kuyruk işlenir.
    void test_belirsiz_durumda_anytype_yazilmaz()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto sayac = std::make_shared<std::atomic<int>>(0);
        PaylasilanKayit kayit;
        kayit.okunamaz = true;
        Calisan c(oturumluAyar(dizin.path()));
        c.servis->isleyiciEkle(u"x"_s, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            ++*sayac;
            return true;
        });
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, 1000);
        });
        for (int i = 0; i < 5; ++i)
            c.isEkle(u"x"_s, QString::number(i), {});
        QTest::qWait(700);
        QCOMPARE(sayac->load(), 0);
        kayit.degistir([](PaylasilanKayit& k) { k.okunamaz = false; });
        QTRY_COMPARE_WITH_TIMEOUT(sayac->load(), 5, 10000);
    }
    // Kitap sayfası işi (§5.5, §6.1): kaydetmeyen kipte ve Belirsiz durumda Anytype'a hiç yazılmaz, iş kuyrukta kalır;
    // kapı açılınca sürer. Önce gerçek işleyiciyle (kapalıyken hiç çağrılmaz: depo/alan yok, çağrılsaydı hata
    // bildirirdi), sonra sayaçlı işleyiciyle (kapı açılınca iş çalışır).
    void test_kitap_sayfasi_kapali_kapida_yazilmaz()
    {
        for (const bool belirsiz : {true, false}) {
            QTemporaryDir dizin;
            QVERIFY(dizin.isValid());
            const QString kitap = u"herkul:risale:sozler"_s;
            PaylasilanKayit kayit;
            if (belirsiz) {
                kayit.okunamaz = true;   // Belirsiz: kayıt okunamıyor
            } else {
                kayit.kayit.cihaz = u"B"_s;   // Kaydetmeyen kip: başka cihazda canlı oturum
                kayit.kayit.ad = u"Dizüstü"_s;
                kayit.kayit.acilis = 500;
                kayit.kayit.nabiz = QDateTime::currentMSecsSinceEpoch() + 3600000;
            }
            Calisan c(oturumluAyar(dizin.path()));
            QSignalSpy hatalar(c.servis.get(), &AnytypeServisi::hata);
            c.yurut([&] {
                c.servis->sinamaHazirYap();
                c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, 1000);
            });
            c.isEkle(KITAP_SAYFASI_ISI, kitap, {});
            QTest::qWait(800);
            int boy = -1, sayfaIsi = -1;
            c.yurut([&] {
                boy = c.servis->kuyrukBoyu();
                sayfaIsi = c.servis->sinamaSayfaIsiSayisi();
            });
            QCOMPARE(boy, 1);          // iş kuyrukta, silinmedi
            QCOMPARE(sayfaIsi, 0);     // yazıcıya hiç girilmedi
            QVERIFY(hatalar.isEmpty());
            QCOMPARE(kayit.anlik().cihaz, belirsiz ? QString() : u"B"_s);   // kaydı yazıp oturumu da almadık

            // Kapı açılınca iş sürer (sayaçlı işleyici gerçeğin yerine geçer).
            auto sayac = std::make_shared<std::atomic<int>>(0);
            c.servis->isleyiciEkle(KITAP_SAYFASI_ISI, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
                ++*sayac;
                return true;
            });
            QTest::qWait(300);
            QCOMPARE(sayac->load(), 0);   // kapı hâlâ kapalı: işleyici değişimi kapıyı açmaz
            if (belirsiz) {
                kayit.degistir([](PaylasilanKayit& k) { k.okunamaz = false; });
            } else {
                kayit.degistir([](PaylasilanKayit& k) { k.kayit = anytype::OturumKaydi{}; });   // B oturumu bıraktı
            }
            QTRY_COMPARE_WITH_TIMEOUT(sayac->load(), 1, 10000);
            QTRY_VERIFY_WITH_TIMEOUT([&] {
                int b = -1;
                c.yurut([&] { b = c.servis->kuyrukBoyu(); });
                return b == 0;
            }(), 5000);
        }
    }
    // Denetçi hiç kurulamadıysa (nesne hazırlanamadı) da Anytype'a yazılmaz (oturum denetimi açıkken).
    void test_denetci_yokken_anytype_yazilmaz()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto sayac = std::make_shared<std::atomic<int>>(0);
        Calisan c(oturumluAyar(dizin.path()));
        c.servis->isleyiciEkle(u"x"_s, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            ++*sayac;
            return true;
        });
        c.yurut([&] { c.servis->sinamaHazirYap(); });   // denetçi yok
        c.isEkle(u"x"_s, u"1"_s, {});
        QTest::qWait(500);
        QCOMPARE(sayac->load(), 0);
    }

    // ---- Yazma kapısı (A2-22/A2-28/A2-31 R1): çevrimiçi + bu açılışta Anytype'ın ilk tam eşitlemesi + Okur sunucusunun ilk
    // çekmesi. Kapı kapalıyken hiçbir iş yürümez (kuyrukta bekler, kaybolmaz); üçü sağlanınca sırayla gider.

    // Kuyruğun bütün iş türleri (Anytype'a yazan ya da silen/arşivleyen her yol bu işlerin işleyicilerindedir).
    static QStringList butunIsTurleri()
    {
        return {KITAP_SAYFASI_ISI, KITAP_CEK_ISI, NOT_YAZ_ISI, CIFT_BIRLESTIR_ISI, KELIME_SAYFASI_ISI, KELIME_CEK_ISI};
    }
    // Her türe sayan işleyici; koşanlar sırasıyla `kosan`a yazılır.
    static std::shared_ptr<QStringList> sayanIsleyiciler(Calisan& c, std::shared_ptr<QMutex> kilit)
    {
        auto kosan = std::make_shared<QStringList>();
        for (const QString& tur : butunIsTurleri())
            c.servis->isleyiciEkle(tur, [kosan, kilit, tur](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
                QMutexLocker l(kilit.get());
                *kosan << tur + u':' + is.anahtar;
                return true;
            });
        return kosan;
    }
    static AnytypeDurumu durumu(Calisan& c)
    {
        AnytypeDurumu d{};
        c.yurut([&] { d = c.servis->durum(); });
        return d;
    }
    static int kosanSayisi(const std::shared_ptr<QStringList>& kosan, const std::shared_ptr<QMutex>& kilit)
    {
        QMutexLocker l(kilit.get());
        return int(kosan->size());
    }

    // (a) Çevrimdışıyken hiçbir iş türü yürümez; işler kuyrukta kalır; bağlanınca hepsi eklendikleri sırayla gider.
    void test_yazma_kapisi_cevrimdisi_butun_isleri_bekletir()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaCiftBekcisiniAtla();
            c.servis->sinamaCevrimdisi(true);
        });
        QTRY_VERIFY(!kapi.isEmpty() && kapi.last().at(0).toInt() == 1);   // 1: çevrimdışı
        QStringList beklenen;
        for (const QString& tur : butunIsTurleri()) {
            c.isEkle(tur, u"k"_s, {});
            beklenen << tur + u":k"_s;
        }
        QTest::qWait(600);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), butunIsTurleri().size());
        c.yurut([&] { c.servis->sinamaCevrimdisi(false); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), int(beklenen.size()), 5000);
        {
            QMutexLocker l(kilit.get());
            QCOMPARE(*kosan, beklenen);
        }
        QCOMPARE(kapi.last().at(0).toInt(), 0);
        QTRY_VERIFY(kuyrukKayitlari(dizin.path()).isEmpty());
    }

    // (b) Bu açılışta Anytype'ın ilk tam eşitlemesi (alan "synced" ve bekleyen nesne 0; art arda üç okuma) bitmeden iş yürümez.
    // Tek bir geçici "synced" kapıyı açmaz; okuma "offline" ise neden çevrimdışıdır.
    void test_yazma_kapisi_ilk_anytype_esitlemesini_bekler()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.ag = anytype::AgKipi::Varsayilan;
        a.kapiYoklamaMs = 40;
        Calisan c(std::move(a));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        auto yanitKilidi = std::make_shared<QMutex>();
        auto yanitlar = std::make_shared<QList<QJsonObject>>();   // sıradaki yanıtlar; son yanıt kalır
        auto esitliOkuma = std::make_shared<std::atomic<int>>(0);
        const auto yanitla = [yanitKilidi, yanitlar](QList<QJsonObject> l) {
            QMutexLocker k(yanitKilidi.get());
            *yanitlar = std::move(l);
        };
        const QJsonObject esitleniyor{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 4}};
        const QJsonObject esitlendi{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
        const QJsonObject cevrimdisi{{u"status"_s, u"offline"_s}, {u"pending_object_count"_s, 4}};
        yanitla({esitleniyor});
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([yanitKilidi, yanitlar, esitliOkuma] {
                QMutexLocker k(yanitKilidi.get());
                const QJsonObject y = yanitlar->size() > 1 ? yanitlar->takeFirst() : yanitlar->value(0);
                if (y.value(u"status"_s).toString() == u"synced"_s)
                    ++*esitliOkuma;
                return y;
            });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCiftBekcisiniAtla();
            c.servis->sinamaYazmaKapisi(false, true);
        });
        QTRY_VERIFY(!kapi.isEmpty() && kapi.last().at(0).toInt() == 2);   // 2: Anytype eşitleniyor
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        // Geçici "synced" (bir okuma), ardından yine eşitleniyor: kapı açılmaz.
        yanitla({esitlendi, esitleniyor});
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        // Ağ yok: neden çevrimdışı.
        yanitla({cevrimdisi});
        QTRY_COMPARE(kapi.last().at(0).toInt(), 1);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        *esitliOkuma = 0;
        yanitla({esitlendi});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QVERIFY2(esitliOkuma->load() >= 3, qPrintable(QString::number(esitliOkuma->load())));
        QCOMPARE(kapi.last().at(0).toInt(), 0);
        // Eşitleme bu açılış için bir kez beklenir: sonraki "syncing" kapıyı kapamaz.
        yanitla({esitleniyor});
        c.isEkle(NOT_YAZ_ISI, u"n2"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
    }

    // A2-42 (genel denetim I-1): Anytype eşitleme koşulu çevrimdışı → çevrimiçi geçişinde, motor yeniden başlayınca ve duvar
    // saati sıçrayınca (uyku) yeniden kurulur; kapı yine art arda üç "synced + bekleyen 0" okumasıyla açılır. "syncing"
    // sürerken hiçbir iş yürümez.
private:
    struct YenidenKurulum {
        std::shared_ptr<QMutex> yanitKilidi = std::make_shared<QMutex>();
        std::shared_ptr<QList<QJsonObject>> yanitlar = std::make_shared<QList<QJsonObject>>();
        std::shared_ptr<std::atomic<int>> esitliOkuma = std::make_shared<std::atomic<int>>(0);
        std::shared_ptr<std::atomic<qint64>> duvar = std::make_shared<std::atomic<qint64>>(1'800'000'000'000);
        void yanitla(QList<QJsonObject> l)
        {
            QMutexLocker k(yanitKilidi.get());
            *yanitlar = std::move(l);
        }
    };
    static const QJsonObject& esitleniyorYaniti()
    {
        static const QJsonObject y{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 2}};
        return y;
    }
    static const QJsonObject& esitlendiYaniti()
    {
        static const QJsonObject y{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
        return y;
    }
    // Kapısı açık (eşitlenmiş) bir servis kurar; n1 işi yürümüş olur.
    static void yenidenKurulumHazirla(Calisan& c, YenidenKurulum& y, const std::shared_ptr<QStringList>& kosan,
                                      const std::shared_ptr<QMutex>& kilit, QSignalSpy& kapi)
    {
        y.yanitla({esitlendiYaniti()});
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([yk = y.yanitKilidi, yl = y.yanitlar, e = y.esitliOkuma] {
                QMutexLocker k(yk.get());
                const QJsonObject j = yl->size() > 1 ? yl->takeFirst() : yl->value(0);
                if (j.value(u"status"_s).toString() == u"synced"_s)
                    ++*e;
                return j;
            });
            c.servis->sinamaDuvarSaati([d = y.duvar] { return d->load(); });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCiftBekcisiniAtla();
            c.servis->sinamaYazmaKapisi(false, true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QTRY_COMPARE(kapi.last().at(0).toInt(), 0);
    }
    // Koşul yeniden kurulduktan sonra: "syncing" sürerken n2 yürümez; art arda üç "synced" okumasından sonra yürür.
    static void yenidenKurulumuDogrula(Calisan& c, YenidenKurulum& y, const std::shared_ptr<QStringList>& kosan,
                                       const std::shared_ptr<QMutex>& kilit, QSignalSpy& kapi)
    {
        QTRY_COMPARE(kapi.last().at(0).toInt(), 2);   // 2: Anytype eşitleniyor
        c.isEkle(NOT_YAZ_ISI, u"n2"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 1);
        *y.esitliOkuma = 0;
        y.yanitla({esitlendiYaniti()});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        QVERIFY2(y.esitliOkuma->load() >= 3, qPrintable(QString::number(y.esitliOkuma->load())));
        QCOMPARE(kapi.last().at(0).toInt(), 0);
    }
    static AnytypeServisi::Ayar yenidenKurulumAyari(const QString& dizin)
    {
        AnytypeServisi::Ayar a = ayarKur(dizin);
        a.ag = anytype::AgKipi::Varsayilan;
        a.kapiYoklamaMs = 40;
        return a;
    }

private slots:
    void test_yazma_kapisi_cevrimdisindan_donuste_esitlemeyi_yeniden_bekler()
    {
        QTemporaryDir dizin;
        Calisan c(yenidenKurulumAyari(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        YenidenKurulum y;
        yenidenKurulumHazirla(c, y, kosan, kilit, kapi);
        y.yanitla({esitleniyorYaniti()});
        c.yurut([&] {
            c.servis->sinamaCevrimdisi(true);
            c.servis->sinamaCevrimdisi(false);
        });
        yenidenKurulumuDogrula(c, y, kosan, kilit, kapi);
    }

    void test_yazma_kapisi_motor_yeniden_baslayinca_esitlemeyi_yeniden_bekler()
    {
        QTemporaryDir dizin;
        Calisan c(yenidenKurulumAyari(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        YenidenKurulum y;
        yenidenKurulumHazirla(c, y, kosan, kilit, kapi);
        y.yanitla({esitleniyorYaniti()});
        // Motor çöküp yeniden başlatıldı (yenidenBaslat → oturumKur → motoruDurdur; motorsuz sınamada yeni motor yerine
        // aynı sahte istemci kalır).
        c.yurut([&] { c.servis->sinamaMotorYenidenBasladi(); });
        yenidenKurulumuDogrula(c, y, kosan, kilit, kapi);
    }

    void test_yazma_kapisi_uykudan_sonra_esitlemeyi_yeniden_bekler()
    {
        QTemporaryDir dizin;
        Calisan c(yenidenKurulumAyari(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        YenidenKurulum y;
        yenidenKurulumHazirla(c, y, kosan, kilit, kapi);
        // Küçük kayma (saat düzeltmesi) kapıyı kapamaz.
        *y.duvar += 5'000;
        c.isEkle(NOT_YAZ_ISI, u"n0"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        QCOMPARE(kapi.last().at(0).toInt(), 0);
        // Kapak kapandı, 8 saat sonra açıldı: tekdüze saat uykuda ilerlemez, duvar saati ilerler. Uyanınca ilk gelen iş (Okur
        // sunucusundan inen not) koşmadan önce sıçrama görülür.
        y.yanitla({esitleniyorYaniti()});
        *y.duvar += 8 * 3600 * 1000LL;
        c.isEkle(NOT_YAZ_ISI, u"n2"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTRY_COMPARE(kapi.last().at(0).toInt(), 2);
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 2);
        *y.esitliOkuma = 0;
        y.yanitla({esitlendiYaniti()});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 3, 5000);
        QVERIFY2(y.esitliOkuma->load() >= 3, qPrintable(QString::number(y.esitliOkuma->load())));
    }

    // m2 (8b): Anytype "error" durumu (depolama sınırı, uyumsuz ağ sürümü) yazma kapısının ayrı nedeni (5): "eşitleniyor" denmez.
    // Hata geçince kapı yine art arda üç "synced + bekleyen 0" okumasıyla açılır.
    void test_yazma_kapisi_anytype_hatasinda_ayri_neden()
    {
        QTemporaryDir dizin;
        Calisan c(yenidenKurulumAyari(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        YenidenKurulum y;
        yenidenKurulumHazirla(c, y, kosan, kilit, kapi);
        y.yanitla({QJsonObject{{u"status"_s, u"error"_s}, {u"pending_object_count"_s, 2}}});
        c.yurut([&] {
            c.servis->sinamaCevrimdisi(true);
            c.servis->sinamaCevrimdisi(false);
        });
        QTRY_COMPARE(kapi.last().at(0).toInt(), 5);
        c.isEkle(NOT_YAZ_ISI, u"n2"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 1);
        QCOMPARE(kapi.last().at(0).toInt(), 5);
        y.yanitla({esitleniyorYaniti()});   // hata geçti, eşitleniyor
        QTRY_COMPARE(kapi.last().at(0).toInt(), 2);
        *y.esitliOkuma = 0;
        y.yanitla({esitlendiYaniti()});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        QVERIFY2(y.esitliOkuma->load() >= 3, qPrintable(QString::number(y.esitliOkuma->load())));
        QCOMPARE(kapi.last().at(0).toInt(), 0);
    }

    // Dal sonu m-b: kapı açıldıktan sonra Anytype eşitleme hatası vermeye başlarsa (oturum tik'i ~5 sn'de bir alan durumunu
    // okur) kapı yeniden kapanır (neden 5, gösterge "eşitlenemiyor"); hata geçince yine art arda üç "synced" okuması ister.
    void test_yazma_kapisi_acikken_anytype_hatasi_kapiyi_kapar()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = yenidenKurulumAyari(dizin.path());
        a.oturumAcik = true;
        a.cihaz = u"A"_s;
        a.cihazAdi = u"Ev"_s;
        a.oturumAraligiMs = 50;
        PaylasilanKayit kayit;
        Calisan c(a);
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        YenidenKurulum y;
        c.yurut([&] { c.servis->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, QDateTime::currentMSecsSinceEpoch()); });
        yenidenKurulumHazirla(c, y, kosan, kilit, kapi);
        QTRY_COMPARE_WITH_TIMEOUT(kayit.anlik().cihaz, u"A"_s, 5000);   // oturum alındı, tik dönüyor
        // Motor eşitleme hatası vermeye başladı (depolama sınırı vb.): alan okuması da tik de "error" görür.
        y.yanitla({QJsonObject{{u"status"_s, u"error"_s}, {u"pending_object_count"_s, 2}}});
        c.yurut([&] { c.servis->sinamaEsitlemeDurumu(u"error"_s); });
        QTRY_COMPARE_WITH_TIMEOUT(kapi.last().at(0).toInt(), 5, 5000);
        c.isEkle(NOT_YAZ_ISI, u"n2"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 1);
        QCOMPARE(kapi.last().at(0).toInt(), 5);
        *y.esitliOkuma = 0;
        y.yanitla({esitlendiYaniti()});
        c.yurut([&] { c.servis->sinamaEsitlemeDurumu(u"synced"_s); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        QVERIFY2(y.esitliOkuma->load() >= 3, qPrintable(QString::number(y.esitliOkuma->load())));
        QCOMPARE(kapi.last().at(0).toInt(), 0);
    }

    // m5 (8b): çıkış beklemesinin "kalan"ı göstergenin bekleyeniyle aynı sayımdır: kelime şeması alanın eşitlenmesini beklerken
    // kelime işleri ikisinde de sayılmaz (biri "risk yok" derken öbürü bitmeyen bekleme göstermesin).
    void test_cikis_kalani_gostergenin_bekleyeniyle_ayni()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        QSignalSpy bekleyen(c.servis.get(), &AnytypeServisi::bekleyenDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
            c.servis->sinamaKelimeSemaBekliyor(true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.isEkle(KELIME_SAYFASI_ISI, u"hakikat"_s, QJsonObject{{u"anahtar"_s, u"hakikat"_s}});
        QTRY_VERIFY(!bekleyen.isEmpty());
        QTRY_COMPARE(bekleyen.last().at(0).toInt(), 1);
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_VERIFY(!bekleme.isEmpty());
        QCOMPARE(bekleme.last().at(0).toBool(), true);
        QCOMPARE(bekleme.last().at(1).toInt(), bekleyen.last().at(0).toInt());
    }

    // R1-m1 + R1-m5 (8a): kelime işi art arda KELIME_TUKENME_DENEMESI kez başarısız olunca kuyruk kaydı "tukendi" işaretlenir
    // (kelimeVerisiniDoldur onu bilinmeyen saymaz: tek bir kalıcı başarısız kelime s:2 eksik kayıtlı kitabı süresiz bekletmez).
    // Yeni veriyle yeniden eklenen iş işaretsizdir. Kayıt, SayfaYazici'nın okuduğu ortak sabitlerle (KelimeDurumlari.h) yazılır.
    void test_kelime_isi_denemesi_tukenince_isaretlenir()
    {
        namespace kd = anytype::kelime_durum;
        QCOMPARE(&KELIME_SAYFASI_ISI, &kd::KELIME_ISI);   // R1-m5: tek sabit
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto deneme = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(KELIME_SAYFASI_ISI, [deneme](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            ++*deneme;
            *hata = u"sınama: kalıcı hata"_s;
            return false;
        });
        c.yurut([&] {
            c.servis->sinamaKelimeTukenmeMs(4000);   // m-c: üç deneme (0, 1, 6 sn) ilk hatadan 4 sn sonrasını aşar
            c.servis->sinamaHazirYap();
        });
        c.isEkle(KELIME_SAYFASI_ISI, u"rahmet"_s, QJsonObject{{u"aktarim"_s, true}});
        const auto kayit = [&] {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            if (!d.ac())
                return QJsonObject();
            for (const auto& [a, v] : d.durumlar(kd::KUYRUK_ONEKI)) {
                const QJsonObject o = QJsonDocument::fromJson(v.toUtf8()).object();
                if (o.value(u"tur"_s).toString() == kd::KELIME_ISI && o.value(u"anahtar"_s).toString() == u"rahmet"_s)
                    return o;
            }
            return QJsonObject();
        };
        QTRY_VERIFY_WITH_TIMEOUT(deneme->load() >= 1, 3000);
        QVERIFY(!kayit().isEmpty());
        QVERIFY(!kayit().value(u"tukendi"_s).toBool());
        QTRY_VERIFY_WITH_TIMEOUT(kayit().value(u"tukendi"_s).toBool(), 15000);
        QCOMPARE(deneme->load(), AnytypeServisi::KELIME_TUKENME_DENEMESI);
        QVERIFY(kayit().value(u"veri"_s).toObject().value(u"aktarim"_s).toBool());
        // Yeni veri: yeniden denenir, işaret kalkar.
        c.isEkle(KELIME_SAYFASI_ISI, u"rahmet"_s, QJsonObject{});
        QTRY_VERIFY(!kayit().isEmpty() && !kayit().value(u"tukendi"_s).toBool());
    }

    // m-c: üç deneme birkaç saniyede biter; kısa bir geçici hata kelimeyi "tukendi" yapmaz (eşik ilk hatadan bu yana süreye
    // bağlı, varsayılan KELIME_TUKENME_MS).
    void test_kelime_isi_kisa_hatada_tukenmez()
    {
        namespace kd = anytype::kelime_durum;
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto deneme = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(KELIME_SAYFASI_ISI, [deneme](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            ++*deneme;
            *hata = u"sınama: geçici hata"_s;
            return false;
        });
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        c.isEkle(KELIME_SAYFASI_ISI, u"sabir"_s, QJsonObject{});
        QTRY_VERIFY_WITH_TIMEOUT(deneme->load() >= AnytypeServisi::KELIME_TUKENME_DENEMESI, 15000);
        QTest::qWait(300);   // son denemenin kaydı yazılsın
        Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        bool bulundu = false;
        for (const auto& [a, v] : d.durumlar(kd::KUYRUK_ONEKI)) {
            const QJsonObject o = QJsonDocument::fromJson(v.toUtf8()).object();
            if (o.value(u"tur"_s).toString() != kd::KELIME_ISI || o.value(u"anahtar"_s).toString() != u"sabir"_s)
                continue;
            bulundu = true;
            QVERIFY2(!o.value(u"tukendi"_s).toBool(), "birkaç saniyelik hata kelimeyi tüketti");
        }
        QVERIFY(bulundu);
    }

    // (c) Okur sunucusunun bu açılıştaki ilk çekmesi bitmeden iş yürümez (servis okurCekmesiBekle ile kurulduysa; ürün
    // AnytypeVekili'den hep böyle kurar).
    void test_yazma_kapisi_okur_cekmesini_bekler()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.okurCekmesiBekle = true;
        Calisan c(std::move(a));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        // Kapı ilk kez baslat'ta (casusdan önce) yayınlanır: bir kez çevrimdışı olup dönünce yeniden yayınlanan neden okunur.
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
            c.servis->sinamaCevrimdisi(false);
        });
        QTRY_VERIFY(!kapi.isEmpty() && kapi.last().at(0).toInt() == 3);   // 3: Okur eşitleniyor
        c.isEkle(KITAP_SAYFASI_ISI, u"k1"_s, {});
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        c.yurut([&] { c.servis->okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBekleniyor); });   // çekme sürüyor: yine bekler
        QTest::qWait(300);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        c.yurut([&] { c.servis->okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QCOMPARE(kapi.last().at(0).toInt(), 0);
    }

    // Kapı kapalıyken bekleyen iş uygulama kapanıp açılınca da kuyruktadır; yeni açılışta da kapı açılmadan yürümez.
    void test_yazma_kapisi_kuyrugu_yeniden_acilista_korur()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.okurCekmesiBekle = true;
        {
            Calisan c(a);
            auto kilit = std::make_shared<QMutex>();
            auto kosan = sayanIsleyiciler(c, kilit);
            c.yurut([&] { c.servis->sinamaHazirYap(); });
            c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}, {u"metin"_s, u"bir"_s}});
            QTest::qWait(400);
            QCOMPARE(kosanSayisi(kosan, kilit), 0);
        }
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), 1);
        Calisan c(a);
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        QTest::qWait(400);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        c.yurut([&] { c.servis->okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QTRY_VERIFY(kuyrukKayitlari(dizin.path()).isEmpty());
    }

    // Düzeltme 1 (A2-35, I1): Anytype'tan çekme (kitap_cek, kelime_cek) Okur sunucusunu beklemez: yalnız çevrimiçi ve Anytype'ın
    // ilk eşitlemesi. Sunucuya ulaşılamazsa (ilk çekme ağ hatası) kapı nedeni 4 olur; yazımlar bekler, çekmeler sürer.
    void test_yazma_kapisi_okur_sunucusu_yokken_cekme_surer()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.okurCekmesiBekle = true;
        Calisan c(std::move(a));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaCiftBekcisiniAtla();
            c.servis->okurCekmesiAyarla(AnytypeServisi::OkurSunucusuUlasilamiyor);
        });
        QTRY_VERIFY(!kapi.isEmpty() && kapi.last().at(0).toInt() == 4);   // 4: Okur sunucusuna ulaşılamıyor
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.isEkle(KITAP_CEK_ISI, u"k1"_s, {});
        c.isEkle(KELIME_SAYFASI_ISI, u"w"_s, {});
        c.isEkle(KELIME_CEK_ISI, u"w"_s, {});
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        QTest::qWait(500);
        {
            QMutexLocker l(kilit.get());
            QCOMPARE(*kosan, (QStringList{KITAP_CEK_ISI + u":k1"_s, KELIME_CEK_ISI + u":w"_s}));
        }
        // Çevrimdışıyken ve Anytype'ın ilk eşitlemesi bitmeden çekme de beklenir.
        c.yurut([&] { c.servis->sinamaCevrimdisi(true); });
        c.isEkle(KITAP_CEK_ISI, u"k2"_s, {});
        c.yurut([&] {
            c.servis->sinamaCevrimdisi(false);
            c.servis->sinamaYazmaKapisi(false, false);
        });
        c.isEkle(KITAP_CEK_ISI, u"k3"_s, {});
        QTest::qWait(600);
        QCOMPARE(kosanSayisi(kosan, kilit), 2);
        c.yurut([&] { c.servis->sinamaYazmaKapisi(true, true); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 6, 5000);   // kapı açıldı: yazımlar da gider
        QCOMPARE(kapi.last().at(0).toInt(), 0);
    }

    // Düzeltme 2 (A2-37): kapı kapalıyken çekme Anytype'a yazamadığı için başarısız olmaz (Okur'a inenleri yerelde uygular,
    // yazılacakları kitap_kaydi/kelime_kaydi işine bırakır). Çekmenin gerçek hatası (ağ, sunucu) kapıya yüklenmez: olağan geri
    // çekilmeyle (1 sn…) yinelenir, deneme sayılır (yeniden denetim Y-m1).
    void test_kapi_kapaliyken_cekme_hatasi_kapiya_yuklenmez()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.okurCekmesiBekle = true;
        Calisan c(std::move(a));
        auto cagri = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(KITAP_CEK_ISI, [cagri](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            if (++*cagri == 1) {
                *hata = u"HTTP 503"_s;
                return false;
            }
            return true;
        });
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->okurCekmesiAyarla(AnytypeServisi::OkurSunucusuUlasilamiyor);
        });
        c.isEkle(KITAP_CEK_ISI, u"k1"_s, {});
        QTRY_COMPARE_WITH_TIMEOUT(cagri->load(), 1, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(cagri->load(), 2, 3000);   // kapı hâlâ kapalı: olağan bekleme (1 sn)
        QTRY_VERIFY(kuyrukKayitlari(dizin.path()).isEmpty());
    }

    // A2-37: kapıyı bekleyen kayıt işleri (kitap_kaydi, kelime_kaydi) kapı kapalıyken koşmaz, kullanıcının değişikliği sayılmaz
    // (gösterge sayısı 0); kapı açılınca koşar. Kuyrukta kalıcıdır (yeniden açılışta da).
    void test_kayit_isleri_kapiyi_bekler()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.okurCekmesiBekle = true;
        Calisan c(std::move(a));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = std::make_shared<QStringList>();
        for (const QString& tur : {KITAP_KAYDI_ISI, KELIME_KAYDI_ISI})
            c.servis->isleyiciEkle(tur, [kosan, kilit, tur](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
                QMutexLocker l(kilit.get());
                *kosan << tur + u':' + is.anahtar;
                return true;
            });
        QSignalSpy bekleyen(c.servis.get(), &AnytypeServisi::bekleyenDegisti);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->okurCekmesiAyarla(AnytypeServisi::OkurSunucusuUlasilamiyor);
        });
        c.isEkle(KITAP_KAYDI_ISI, u"k1"_s, {});
        c.isEkle(KELIME_KAYDI_ISI, u"w"_s, {});
        QTest::qWait(800);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), 2);
        QVERIFY(std::all_of(bekleyen.cbegin(), bekleyen.cend(), [](const QList<QVariant>& a) { return a.at(0).toInt() == 0; }));
        c.yurut([&] { c.servis->okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        QTRY_VERIFY(kuyrukKayitlari(dizin.path()).isEmpty());
    }

    // Ürün servisi AnytypeVekili kurar: Okur'un ilk çekmesi beklenir; VeriVekili'nin haberi (okurCekmesiAyarla) servise geçer,
    // servis yeniden kurulsa da (çıkış/giriş, durdur/baslat) son değer verilir.
    void test_vekil_okur_cekmesini_bekletir()
    {
        QTemporaryDir dizin;
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
        std::optional<bool> bekle;
        v.ayarlariDegistir([&bekle](AnytypeServisi::Ayar& a) {
            bekle = a.okurCekmesiBekle;
            a.otomatikBaslat = false;
            a.kendiliginden = false;
            a.ag = anytype::AgKipi::YalnizYerel;
        });
        v.baslat(dizin.path());
        QVERIFY(bekle.has_value() && *bekle);
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
        QCOMPARE(v.yazmaKapisi(), 3);
        v.okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti);
        QTRY_COMPARE_WITH_TIMEOUT(v.yazmaKapisi(), 0, 3000);
        v.durdur();
        v.baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
        QTest::qWait(200);
        QCOMPARE(v.yazmaKapisi(), 0);
        v.durdur();
    }

    // Tek cihaz zorunlu (A2-31 R1): oturum denetimi yalnız KELAM_OTURUM_KAPI tam "0" iken kapalıdır (yalnız sınamalar); başka
    // her değerde ve değişken yokken açıktır. Ayarlar'da kapatma anahtarı yoktur (tst_anytype_kurulum.qml).
    void test_tek_cihaz_yalniz_sinama_ortaminda_kapanir()
    {
        const QByteArray eski = qgetenv("KELAM_OTURUM_KAPI");
        const bool vardi = qEnvironmentVariableIsSet("KELAM_OTURUM_KAPI");
        auto geri = qScopeGuard([&] {
            if (vardi)
                qputenv("KELAM_OTURUM_KAPI", eski);
            else
                qunsetenv("KELAM_OTURUM_KAPI");
        });
        qunsetenv("KELAM_OTURUM_KAPI");
        QVERIFY(AnytypeServisi::oturumOrtamdan());
        QVERIFY(AnytypeServisi::Ayar{}.oturumAcik);
        for (const QByteArray& d : {"1"_ba, "false"_ba, "kapali"_ba, " 0"_ba, "00"_ba, ""_ba}) {
            qputenv("KELAM_OTURUM_KAPI", d);
            QVERIFY2(AnytypeServisi::oturumOrtamdan(), d.constData());
        }
        qputenv("KELAM_OTURUM_KAPI", "0");
        QVERIFY(!AnytypeServisi::oturumOrtamdan());
    }

    // ---- Hesaptan çık, bekleyen yazım varken (P48): "Gönderilene dek bekle" ----

    // Beklerken kapı kapalıysa (çevrimdışı) çıkılmaz, bekleme sürer; kapı açılıp kuyruk boşalınca ve motorun yüklenmemiş nesnesi
    // kalmayınca çıkılır. İlerleme (kalan) yayılır.
    void test_cikis_beklemesi_gonderince_cikar()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        auto yuklenmemis = std::make_shared<std::atomic<int>>(2);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([yuklenmemis] {
                const int n = yuklenmemis->load();
                return QJsonObject{{u"status"_s, n > 0 ? u"syncing"_s : u"synced"_s}, {u"pending_object_count"_s, n}};
            });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.isEkle(KITAP_SAYFASI_ISI, u"k1"_s, {});
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_VERIFY(!bekleme.isEmpty());
        QCOMPARE(bekleme.last().at(0).toBool(), true);
        QCOMPARE(bekleme.last().at(1).toInt(), 2);
        QTest::qWait(800);
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        QCOMPARE(durumu(c), AnytypeDurumu::Hazir);   // çevrimdışı: çıkılmadı, bekleme sürüyor
        QCOMPARE(bekleme.last().at(0).toBool(), true);
        c.yurut([&] { c.servis->sinamaCevrimdisi(false); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 2, 5000);
        // Kuyruk boş ama motor iki nesneyi henüz yüklemedi: çıkılmaz, kalan onları sayar.
        QTRY_COMPARE_WITH_TIMEOUT(bekleme.last().at(1).toInt(), 2, 5000);
        QTest::qWait(500);
        QCOMPARE(durumu(c), AnytypeDurumu::Hazir);
        *yuklenmemis = 0;
        QTRY_VERIFY_WITH_TIMEOUT(!durum.isEmpty() && durum.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 8000);
        QCOMPARE(bekleme.last().at(0).toBool(), false);
        QCOMPARE(bekleme.last().at(1).toInt(), 0);
    }

    // Düzeltme 1 (I2): çıkış tek "eşitli + bekleyen 0" okumasıyla olmaz. Motorun sayacı gecikmeli olabilir (son yazım henüz
    // "bekleyen" sayılmamış): ilk kapı kuralıyla aynı, CIKIS_YOKLAMA_MS arayla art arda üç okuma gerekir; arada bekleyen görülürse
    // sayaç sıfırlanır. İlk okuma son işin bitişinden en az bir yoklama aralığı sonra.
    void test_cikis_uc_ardisik_esitli_okuma_ister()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        auto okumalar = std::make_shared<QList<qint64>>();
        auto okumaKilidi = std::make_shared<QMutex>();
        auto saat = std::make_shared<QElapsedTimer>();
        saat->start();
        auto isBitti = std::make_shared<std::atomic<qint64>>(-1);
        c.servis->isleyiciEkle(NOT_YAZ_ISI, [isBitti, saat](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            isBitti->store(saat->elapsed());
            return true;
        });
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.yurut([&] {
            // Kuyruk boşalınca: önce eşitli/0 (sayaç gecikmeli), sonra bekleyen 1, sonra hep eşitli/0.
            c.servis->sinamaAlanEsitlemesi([okumalar, okumaKilidi, saat] {
                QMutexLocker l(okumaKilidi.get());
                okumalar->append(saat->elapsed());
                return okumalar->size() == 2 ? QJsonObject{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 1}}
                                             : QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
            });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.yurut([&] {
            c.servis->cikisIcinBekle();
            c.servis->sinamaCevrimdisi(false);
        });
        QTRY_VERIFY_WITH_TIMEOUT(!durum.isEmpty() && durum.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 12000);
        QMutexLocker l(okumaKilidi.get());
        QVERIFY2(okumalar->size() >= 5, qPrintable(QString::number(okumalar->size())));   // 1 eşitli, 1 bekleyen, 3 eşitli
        QVERIFY(isBitti->load() >= 0);
        QVERIFY2(okumalar->first() - isBitti->load() >= 900, qPrintable(QString::number(okumalar->first() - isBitti->load())));
        for (qsizetype i = 1; i < okumalar->size(); ++i)
            QVERIFY2(okumalar->at(i) - okumalar->at(i - 1) >= 900, qPrintable(QString::number(okumalar->at(i) - okumalar->at(i - 1))));
        Q_UNUSED(kosan);
    }

    // Düzeltme 2 (Y-m2): beklerken okumadan sonra biten iş (sunucudan gelen not, çekmenin kayıt yazımı) sayacı sıfırlar: o
    // işten sonra yine art arda üç okuma gerekir (motorun sayacı yeni yazımı gecikmeli sayabilir).
    void test_cikis_okumadan_sonra_biten_is_sayaci_sifirlar()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto okumalar = std::make_shared<QList<qint64>>();
        auto okumaKilidi = std::make_shared<QMutex>();
        auto saat = std::make_shared<QElapsedTimer>();
        saat->start();
        auto isBitti = std::make_shared<std::atomic<qint64>>(-1);
        c.servis->isleyiciEkle(NOT_YAZ_ISI, [isBitti, saat](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            isBitti->store(saat->elapsed());
            return true;
        });
        AnytypeServisi* servis = c.servis.get();
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([okumalar, okumaKilidi, saat, servis] {
                QMutexLocker l(okumaKilidi.get());
                okumalar->append(saat->elapsed());
                if (okumalar->size() == 2)   // iki eşitli okumadan sonra yeni bir iş gelir (servis iş parçacığında)
                    servis->isEkle({NOT_YAZ_ISI, u"n2"_s, QJsonObject{{u"kitap"_s, u"k1"_s}}});
                return QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
            });
            c.servis->sinamaHazirYap();
            c.servis->cikisIcinBekle();
        });
        QTRY_VERIFY_WITH_TIMEOUT(!durum.isEmpty() && durum.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 12000);
        QMutexLocker l(okumaKilidi.get());
        QVERIFY(isBitti->load() >= 0);
        const auto sonra = std::count_if(okumalar->cbegin(), okumalar->cend(), [&](qint64 t) { return t > isBitti->load(); });
        QStringList zamanlar;
        for (const qint64 t : std::as_const(*okumalar))
            zamanlar << QString::number(t);
        QVERIFY2(sonra >= 3, qPrintable(u"%1 okuma; iş %2 ms'de bitti; okumalar: %3"_s.arg(sonra).arg(isBitti->load())
                                            .arg(zamanlar.join(u", "_s))));
    }

    // Düzeltme 2 (Y-m3): ağsız alan (local_only) yanıtı bekleyen nesne varken çıkarmaz; bekleyen 0 iken hemen çıkarır.
    void test_cikis_agsiz_yanitta_bekleyen_varken_cikmaz()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto okumalar = std::make_shared<std::atomic<int>>(0);
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([okumalar] {
                const int n = ++*okumalar;
                return QJsonObject{{u"status"_s, u"local_only"_s}, {u"pending_object_count"_s, n <= 3 ? 2 : 0}};
            });
            c.servis->sinamaHazirYap();
            c.servis->cikisIcinBekle();
        });
        QTRY_VERIFY_WITH_TIMEOUT(!durum.isEmpty() && durum.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 12000);
        QCOMPARE(okumalar->load(), 4);   // üç "2 bekliyor", sonra bekleyen 0: hemen
        QVERIFY(std::any_of(bekleme.cbegin(), bekleme.cend(), [](const QList<QVariant>& a) { return a.at(1).toInt() == 2; }));
    }

    // "Vazgeç": bekleme bırakılır; kapı açılıp her şey gitse de çıkılmaz.
    // 8b m10 (dal sonu): kapı kapalıyken (çevrimdışı) çıkış beklemesi bakımı 200 ms'de bir uyandırmaz; kapı açılınca gönderip
    // çıkar (bekleme kesilmez).
    void test_kapi_kapaliyken_cikis_beklemesi_bosuna_uyanmaz()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([] { return QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}}; });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_VERIFY(!bekleme.isEmpty() && bekleme.last().at(0).toBool());
        QTest::qWait(300);
        int once = 0;
        c.yurut([&] { once = c.servis->sinamaBakimSayisi(); });
        QTest::qWait(1500);
        int sonra = 0;
        c.yurut([&] { sonra = c.servis->sinamaBakimSayisi(); });
        QVERIFY2(sonra - once <= 1, qPrintable(u"1,5 sn'de %1 bakım"_s.arg(sonra - once)));
        QCOMPARE(kosanSayisi(kosan, kilit), 0);
        c.yurut([&] { c.servis->sinamaCevrimdisi(false); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!durum.isEmpty() && durum.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 8000);
    }

    void test_cikis_beklemesi_birakilir()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([] { return QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}}; });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_VERIFY(!bekleme.isEmpty() && bekleme.last().at(0).toBool());
        c.yurut([&] { c.servis->cikisBeklemesiniBirak(); });
        QTRY_VERIFY(!bekleme.last().at(0).toBool());
        c.yurut([&] { c.servis->sinamaCevrimdisi(false); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QTest::qWait(600);
        QCOMPARE(durumu(c), AnytypeDurumu::Hazir);
    }

    // Hesap ya da "Kitaplar" alanı açılamazken beklemek sonuç vermez (A2A-38): bekleme bırakılır (kalan -1: çıkış değil), hesap
    // sonradan açılıp her şey gitse de kendiliğinden çıkılmaz. Engel sürerken istenen bekleme de hemen bırakılır.
    void test_cikis_beklemesi_acilamayan_anytypede_birakilir_data()
    {
        QTest::addColumn<bool>("alan");
        QTest::newRow("hesap") << false;
        QTest::newRow("alan") << true;
    }
    void test_cikis_beklemesi_acilamayan_anytypede_birakilir()
    {
        QFETCH(bool, alan);
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QStringList sira;   // servis iş parçacığında dolar, yurut beklerken
        connect(c.servis.get(), &AnytypeServisi::durumDegisti, c.servis.get(), [&](AnytypeDurumu d) {
            if (d == AnytypeDurumu::Hata) sira << u"engel"_s;
        });
        connect(c.servis.get(), &AnytypeServisi::alanDurumu, c.servis.get(), [&](int sorun, bool) {
            if (sorun > 0) sira << u"engel"_s;
        });
        connect(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti, c.servis.get(), [&](bool b, int) {
            if (!b) sira << u"birakildi"_s;
        });
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        const auto engelle = [&](bool engel) {
            c.yurut([&] {
                if (alan)
                    c.servis->sinamaAlanDurumu(engel ? 1 : 0);
                else
                    c.servis->sinamaDurum(engel ? AnytypeDurumu::Hata : AnytypeDurumu::Hazir);
            });
        };
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([] { return QJsonObject{{u"status"_s, u"local_only"_s}, {u"pending_object_count"_s, 0}}; });
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
        });
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, u"k1"_s}});
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_VERIFY(!bekleme.isEmpty() && bekleme.last().at(0).toBool());
        engelle(true);
        QTRY_VERIFY(!bekleme.last().at(0).toBool());
        QCOMPARE(bekleme.last().at(1).toInt(), -1);
        QCOMPARE(sira, (QStringList{u"engel"_s, u"birakildi"_s}));   // pencere önce engeli öğrenir
        const qsizetype once = bekleme.size();
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_COMPARE(bekleme.size(), once + 1);
        QCOMPARE(bekleme.last().at(0).toBool(), false);
        QCOMPARE(bekleme.last().at(1).toInt(), -1);
        engelle(false);
        c.yurut([&] { c.servis->sinamaCevrimdisi(false); });
        QTRY_COMPARE_WITH_TIMEOUT(kosanSayisi(kosan, kilit), 1, 5000);
        QTest::qWait(2500);   // ağsız alanda ilk okuma (1 sn sonra) çıkarırdı
        QCOMPARE(durumu(c), AnytypeDurumu::Hazir);
        QCOMPARE(bekleme.size(), once + 1);
    }

    // ---- Üst çubukta Anytype durumu (§7.11, P32): tek yerde hesaplanan durum ----

    // Tasarımın beş satırı: durum, QML adı, başlık (erişilebilir ad).
    void test_durum_tablosu_data()
    {
        using namespace kelam::anytype;
        QTest::addColumn<int>("satir");
        QTest::addColumn<int>("beklenen");
        QTest::addColumn<QString>("ad");
        QTest::addColumn<QString>("baslik");
        QTest::newRow("bağlı, bekleyen yok") << 0 << int(Gosterge::Esitli) << u"esitli"_s << u"Anytype bağlı, eşitli"_s;
        QTest::newRow("kayıt gidiyor") << 1 << int(Gosterge::Esitleniyor) << u"esitleniyor"_s << u"Anytype eşitleniyor"_s;
        QTest::newRow("motor başlıyor") << 2 << int(Gosterge::Esitleniyor) << u"esitleniyor"_s << u"Anytype eşitleniyor"_s;
        QTest::newRow("ağ yok") << 3 << int(Gosterge::Cevrimdisi) << u"cevrimdisi"_s << u"Anytype çevrimdışı"_s;
        QTest::newRow("hata") << 4 << int(Gosterge::BagliDegil) << u"bagliDegil"_s << u"Anytype bağlı değil"_s;
        QTest::newRow("Kitaplar bulunamadı") << 5 << int(Gosterge::BagliDegil) << u"bagliDegil"_s << u"Anytype bağlı değil"_s;
        QTest::newRow("kurulmamış") << 6 << int(Gosterge::Kurulmadi) << u"kurulmadi"_s << u"Anytype kurulmadı"_s;
    }
    void test_durum_tablosu()
    {
        using namespace kelam::anytype;
        QFETCH(int, satir);
        QFETCH(int, beklenen);
        QFETCH(QString, ad);
        QFETCH(QString, baslik);
        GostergeGirdisi g;
        g.kurulu = true;
        g.hazir = true;
        switch (satir) {
        case 1: g.bekleyen = 3; break;
        case 2: g.hazir = false; g.baslatiliyor = true; break;
        case 3: g.cevrimdisi = true; break;
        case 4: g.hazir = false; g.hata = true; break;
        case 5: g.alanSorunu = 1; break;
        case 6: g.kurulu = false; g.hazir = false; break;
        default: break;
        }
        const Gosterge d = gostergeHesapla(g);
        QCOMPARE(int(d), beklenen);
        QCOMPARE(gostergeAdi(d), ad);
        QCOMPARE(gostergeBasligi(d), baslik);
        // İpucu tek cümle, teknik söz yok.
        const QString aciklama = gostergeAciklamasi(d, g, u"14:32"_s);
        QVERIFY(!aciklama.isEmpty());
        QCOMPARE(aciklama.count(u'.'), 1);
        QVERIFY(aciklama.endsWith(u'.'));
        for (const QString& soz : {u"motor"_s, u"kuyruk"_s, u"alan"_s, u"senkron"_s})
            QVERIFY2(!aciklama.contains(soz, Qt::CaseInsensitive), qPrintable(aciklama));
    }

    // Görev 8: kelime ilk aktarımı göstergede ve Anytype ayarlarında kendi metniyle ("kelimeler 40/310").
    void test_kelime_aktarimi_metni()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = true;
        g.hazir = true;
        g.aktarimBiten = 40;
        g.aktarimToplam = 310;
        g.aktarimKelime = true;
        QCOMPARE(gostergeHesapla(g), Gosterge::Esitleniyor);
        QCOMPARE(gostergeAciklamasi(Gosterge::Esitleniyor, g, {}), u"Kelimelerin Anytype'a aktarılıyor: 40/310."_s);
        g.aktarimKelime = false;
        QCOMPARE(gostergeAciklamasi(Gosterge::Esitleniyor, g, {}), u"Kitapların Anytype'a aktarılıyor: 40/310."_s);
        AnytypeVekili* v = AnytypeVekili::ornek();
        v->sinamaKelimeAktarim(40, 310);
        QCOMPARE(v->aktarimMetni(), u"Anytype'a aktarılıyor: kelimeler 40/310"_s);
        QCOMPARE(v->aktarimIlerlemesi(), 40.0 / 310);
        v->sinamaKelimeAktarim(0, 0);
        QCOMPARE(v->aktarimMetni(), QString());
        v->sinamaAktarim(3, 12);
        QCOMPARE(v->aktarimMetni(), u"Anytype'a aktarılıyor: 3/12 kitap"_s);
        v->sinamaAktarim(0, 0);
    }

    // Bulunan ama verisi inmeyen alan (telefondakiyle aynı cümle); öbür beklemelerin metni değişmez.
    void test_inmeyen_alanin_metni()
    {
        AnytypeVekili* v = AnytypeVekili::ornek();
        v->sinamaAktarimBeklemesi(3);
        QCOMPARE(v->aktarimMetni(),
            u"Anytype'taki \"Kitaplar\" bu cihaza daha inmedi. Öbür cihazında Anytype ya da Okur'u açık tut."_s);
        v->sinamaAktarimBeklemesi(1);
        QCOMPARE(v->aktarimMetni(), u"Anytype hesabın eşitleniyor; aktarım sonra başlayacak"_s);
        v->sinamaAktarimBeklemesi(0);
        QCOMPARE(v->aktarimMetni(), QString());
    }

    // Çevrimdışı hata değildir: bekleyen değişiklik olsa da "çevrimdışı", açıklaması "bağlanınca gönderilecek".
    // Görünen alan bağlanamıyorsa (P30 sorun 2) da çevrimdışı; servis vazgeçtiyse hata.
    void test_cevrimdisi_hata_degildir()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = true;
        g.hazir = true;
        g.cevrimdisi = true;
        g.bekleyen = 4;
        QCOMPARE(gostergeHesapla(g), Gosterge::Cevrimdisi);
        QCOMPARE(gostergeAciklamasi(Gosterge::Cevrimdisi, g, {}), u"4 değişiklik bekliyor; bağlanınca gönderilecek."_s);
        g.bekleyen = 0;
        QCOMPARE(gostergeAciklamasi(Gosterge::Cevrimdisi, g, {}), u"Notların bu cihazda duruyor, bağlanınca gönderilecek."_s);
        g.bekleyen = 4;
        g.cevrimdisi = false;
        g.alanSorunu = 2;
        QCOMPARE(gostergeHesapla(g), Gosterge::Cevrimdisi);
        g.alanSorunu = 0;
        g.hata = true;
        QCOMPARE(gostergeHesapla(g), Gosterge::BagliDegil);
        // Bekleyen değişiklik ve son eşitleme ipucunda.
        g = GostergeGirdisi{};
        g.kurulu = g.hazir = true;
        g.bekleyen = 2;
        QCOMPARE(gostergeAciklamasi(gostergeHesapla(g), g, {}), u"2 değişiklik gönderiliyor."_s);
        g.bekleyen = 0;
        QCOMPARE(gostergeAciklamasi(gostergeHesapla(g), g, u"09:05"_s), u"Son eşitleme 09:05; bekleyen değişiklik yok."_s);
    }

    // Yazma kapısı göstergede (A2-31 R1): kapı kapalıyken bekleyen sayı simgede (gostergeSayisi), ipucu nedeni sade söyler:
    // çevrimdışı, Anytype'ın ilk eşitlemesi, Okur'un ilk eşitlemesi. Anytype eşitlenirken bekleyen olmasa da "eşitleniyor".
    void test_yazma_kapisi_gostergede()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = g.hazir = true;
        g.bekleyen = 3;
        g.cevrimdisi = true;
        g.kapiNedeni = 1;
        Gosterge d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Cevrimdisi);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"3 değişiklik bekliyor; bağlanınca gönderilecek."_s);
        QCOMPARE(gostergeSayisi(d, g), 3);
        g.cevrimdisi = false;
        g.kapiNedeni = 2;
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Esitleniyor);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"3 değişiklik bekliyor; Anytype eşitlenince gönderilecek."_s);
        QCOMPARE(gostergeSayisi(d, g), 3);
        g.kapiNedeni = 3;
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Esitleniyor);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"3 değişiklik bekliyor; Okur eşitlenince gönderilecek."_s);
        g.bekleyen = 0;
        // Düzeltme 1 (I1): kapı kapalıyken simge hiçbir zaman "eşitli" değil (çekme ya da yazım beklenir).
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Esitleniyor);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"Okur eşitleniyor; bitince değişikliklerin Anytype'a gönderilir."_s);
        QCOMPARE(gostergeSayisi(d, g), 0);
        // 4: Okur sunucusuna ulaşılamıyor (ilk çekme ağ hatasıyla bitmedi): çevrimdışı simgesi, başlık ve ipucu nedeni açıkça söyler.
        g.kapiNedeni = 4;
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Cevrimdisi);
        QCOMPARE(gostergeBasligi(d, g), u"Okur sunucusuyla eşitlenemiyor"_s);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"Değişikliklerin Okur sunucusuyla eşitlenince Anytype'a gönderilir."_s);
        g.bekleyen = 3;
        QCOMPARE(gostergeAciklamasi(d, g, {}),
                 u"3 değişiklik bekliyor; Okur sunucusuyla eşitlenince Anytype'a gönderilecek."_s);
        QCOMPARE(gostergeSayisi(d, g), 3);
        g.cevrimdisi = true;   // Anytype de çevrimdışıysa o söylenir
        QCOMPARE(gostergeBasligi(gostergeHesapla(g), g), u"Anytype çevrimdışı"_s);
        g.cevrimdisi = false;
        g.bekleyen = 0;
        g.kapiNedeni = 1;      // servis çevrimdışı dedi, alan durumu henüz gelmedi: yine eşitli değil
        QCOMPARE(gostergeHesapla(g), Gosterge::Cevrimdisi);
        g.kapiNedeni = 2;
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Esitleniyor);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"Bu cihazdaki eşitleme bitince değişikliklerin gönderilir."_s);
        QCOMPARE(gostergeSayisi(d, g), 0);
        // Kapı açıkken bekleyen: sayı yine simgede; hata durumunda da (değişiklik cihazda bekliyor).
        g.kapiNedeni = 0;
        g.bekleyen = 2;
        QCOMPARE(gostergeSayisi(gostergeHesapla(g), g), 2);
        g.hata = true;
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::BagliDegil);
        QCOMPARE(gostergeSayisi(d, g), 2);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"2 değişiklik bu cihazda bekliyor; Ayarlar'dan yeniden deneyebilirsin."_s);
        g.kurulu = false;
        QCOMPARE(gostergeSayisi(gostergeHesapla(g), g), 0);   // kurulmamışken sayı yok
        // Tablodaki kurallar: tek cümle, teknik söz yok.
        GostergeGirdisi h;
        h.kurulu = h.hazir = true;
        h.bekleyen = 5;
        for (int bekleyen : {5, 0})
            for (int neden : {1, 2, 3, 4, 5}) {
                h.bekleyen = bekleyen;
                h.kapiNedeni = neden;
                h.cevrimdisi = neden == 1;
                const Gosterge e = gostergeHesapla(h);
                const QString a = gostergeAciklamasi(e, h, {});
                QCOMPARE(a.count(u'.'), 1);
                for (const QString& soz : {u"motor"_s, u"kuyruk"_s, u"alan"_s, u"senkron"_s})
                    QVERIFY2(!a.contains(soz, Qt::CaseInsensitive), qPrintable(a));
                // M-6 (Y-m7): ipucu başlığı yinelemez; bekleyen varsa sayıyla başlar.
                const QString b = gostergeBasligi(e, h);
                QVERIFY2(!a.startsWith(b.section(u' ', 0, 0), Qt::CaseInsensitive), qPrintable(b + u" / "_s + a));
                if (bekleyen > 0)
                    QVERIFY2(a.startsWith(QString::number(bekleyen) + u' '), qPrintable(a));
            }
    }

    // m2 (8b): Anytype eşitleme hatası veriyor (kapı 5): "eşitleniyor" denmez; kırmızı ünlem, başlık ve açıklama nedeni söyler.
    // Servis vazgeçtiyse ya da güncelleme gerekiyorsa önce onlar.
    void test_okur_esitlemesi_kapali_gostergede()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = g.hazir = true;
        g.kapiNedeni = 6;
        Gosterge d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::BagliDegil);
        QCOMPARE(gostergeBasligi(d, g), u"Okur eşitlemesi kapalı"_s);
        QVERIFY(gostergeAciklamasi(d, g, {}).contains(u"Ayarlar › Eşitleme"_s));
        g.bekleyen = 3;
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"3 değişiklik bekliyor; Ayarlar › Eşitleme'den açınca Anytype sürer."_s);
        g.hata = true;
        QCOMPARE(gostergeBasligi(gostergeHesapla(g), g), u"Anytype bağlı değil"_s);
    }

    void test_anytype_hatasi_gostergede()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = g.hazir = true;
        g.kapiNedeni = 5;
        g.bekleyen = 3;
        Gosterge d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::BagliDegil);
        QCOMPARE(gostergeBasligi(d, g), u"Anytype eşitlenemiyor"_s);
        QCOMPARE(gostergeAciklamasi(d, g, {}),
                 u"3 değişiklik bu cihazda bekliyor; Anytype'ın eşitleme sorunu çözülünce gönderilecek."_s);
        QCOMPARE(gostergeSayisi(d, g), 3);
        g.bekleyen = 0;
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"Değişikliklerin bu cihazda duruyor; Anytype'ın eşitleme sorunu çözülünce gönderilir."_s);
        g.guncellemeBekleyen = 1;
        QCOMPARE(gostergeBasligi(gostergeHesapla(g), g), u"Okur'u güncelle"_s);
        g.guncellemeBekleyen = 0;
        g.hata = true;
        QCOMPARE(gostergeBasligi(gostergeHesapla(g), g), u"Anytype bağlı değil"_s);
    }

    // M-2: kaydetmeyen kipte (Okur öbür cihazda açık) simge yeşil tik değil, nötr saat ("bekliyor"); başlık da "eşitli" demez.
    void test_kaydetmeyen_kipte_gosterge_notr()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = g.hazir = true;
        QCOMPARE(gostergeAdi(gostergeHesapla(g), g), u"esitli"_s);
        g.baskaCihaz = u"Ofis Mac"_s;
        const Gosterge d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Esitli);
        QCOMPARE(gostergeAdi(d, g), u"bekliyor"_s);
        QCOMPARE(gostergeBasligi(d, g), u"Anytype'a bu cihazdan kaydedilmiyor"_s);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"Okur şu an Ofis Mac cihazında açık; bu cihaz kaydetmiyor."_s);
        // A2A-37: bekleyen değişiklik ya da duran aktarım varken de "eşitleniyor / gönderiliyor / aktarılıyor" denmez (telefonla
        // aynı söz): orası kapanana dek hiçbir şey gönderilmez.
        g.bekleyen = 2;
        for (const int aktarim : {0, 12}) {
            g.aktarimToplam = aktarim;
            const Gosterge b = gostergeHesapla(g);
            QCOMPARE(b, Gosterge::Esitleniyor);
            QCOMPARE(gostergeAdi(b, g), u"bekliyor"_s);
            QCOMPARE(gostergeBasligi(b, g), u"Anytype'a bu cihazdan kaydedilmiyor"_s);
            QCOMPARE(gostergeAciklamasi(b, g, {}), u"2 değişiklik bekliyor; Okur Ofis Mac cihazında kapanınca gönderilecek."_s);
            QCOMPARE(gostergeSayisi(b, g), 2);
        }
        g.aktarimToplam = 0;
        // Başka bir neden (kapı, açılış, alan bekleniyor) varsa o söylenir.
        g.kapiNedeni = 2;
        QCOMPARE(gostergeAdi(gostergeHesapla(g), g), u"esitleniyor"_s);
        QCOMPARE(gostergeAciklamasi(gostergeHesapla(g), g, {}), u"2 değişiklik bekliyor; Anytype eşitlenince gönderilecek."_s);
        g.kapiNedeni = 0;
        g.alanBekleniyor = true;
        QCOMPARE(gostergeAdi(gostergeHesapla(g), g), u"esitleniyor"_s);
        g.alanBekleniyor = false;
        g.baslatiliyor = true;
        QCOMPARE(gostergeAdi(gostergeHesapla(g), g), u"esitleniyor"_s);
        g.baslatiliyor = false;
        g.cevrimdisi = true;   // öbür durumlar kendi simgesiyle
        QCOMPARE(gostergeAdi(gostergeHesapla(g), g), u"cevrimdisi"_s);
        AnytypeVekili v(nullptr);
        v.sinamaGostergeHemen(true);
        v.sinamaDurumu(AnytypeVekili::Hazir, true, true, {});
        QCOMPARE(v.gosterge(), u"esitli"_s);
        v.sinamaOturum(u"kaydetmiyor"_s, u"Ofis Mac"_s);
        QCOMPARE(v.gosterge(), u"bekliyor"_s);
        QCOMPARE(v.gostergeBasligi(), u"Anytype'a bu cihazdan kaydedilmiyor"_s);
        v.sinamaBekleyen(2, 0);
        QCOMPARE(v.gosterge(), u"bekliyor"_s);
        QCOMPARE(v.gostergeSayisi(), 2);
        // Öbür cihazın adı bilinmiyorsa da "eşitli" denmez (telefonun sözü).
        v.sinamaOturum(u"kaydetmiyor"_s, {});
        QCOMPARE(v.gosterge(), u"bekliyor"_s);
        QCOMPARE(v.gostergeAciklamasi(), u"2 değişiklik bekliyor; Okur başka bir cihazında kapanınca gönderilecek."_s);
        QCOMPARE(v.kaydetmiyorMetni(), u"Bu oturum kaydedilmiyor — Okur başka bir cihazında açık."_s);
        QCOMPARE(AnytypeVekili::kaydetmiyorMetni(u"bekleniyor"_s, {}), u"Öbür cihaz kapatılıyor…"_s);
        QCOMPARE(AnytypeVekili::kaydetmiyorMetni(u"yanitYok"_s, {}), u"Öbür cihaz yanıt vermiyor (uykuda ya da çevrimdışı olabilir)."_s);
        v.sinamaBekleyen(0, 0);
        v.sinamaOturum(u"serbest"_s, {});
        QCOMPARE(v.gosterge(), u"esitli"_s);
    }

    // C-I2: kelime işleri yalnız kelime şemasını (alanın eşitlenmesini) bekliyorken "eşitli" ve "bekleyen değişiklik yok" denmez;
    // sayıları öbür bekleyenlerle birlikte söylenir. Çıkış beklemesinin sayısı (bekleyenDegisiklik) değişmez.
    void test_bekleyen_kelime_esitli_denmez()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = g.hazir = true;
        g.bekleyenKelime = 1;
        Gosterge d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Esitleniyor);
        QCOMPARE(gostergeAciklamasi(d, g, u"14:32"_s), u"1 değişiklik bekliyor; Anytype eşitlenince gönderilecek."_s);
        QCOMPARE(gostergeSayisi(d, g), 1);
        g.bekleyen = 2;
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"2 değişiklik gönderiliyor."_s);   // giden: yalnız gidebilenler
        QCOMPARE(gostergeSayisi(d, g), 3);
        g.cevrimdisi = true;
        d = gostergeHesapla(g);
        QCOMPARE(d, Gosterge::Cevrimdisi);
        QCOMPARE(gostergeAciklamasi(d, g, {}), u"3 değişiklik bekliyor; bağlanınca gönderilecek."_s);
        AnytypeVekili v(nullptr);
        v.sinamaGostergeHemen(true);
        v.sinamaDurumu(AnytypeVekili::Hazir, true, true, {});
        QCOMPARE(v.gosterge(), u"esitli"_s);
        v.sinamaBekleyenKelime(1);
        QCOMPARE(v.gosterge(), u"esitleniyor"_s);
        QCOMPARE(v.bekleyenKelime(), 1);
        QCOMPARE(v.bekleyenDegisiklik(), 0);
        v.sinamaBekleyenKelime(0);
        QCOMPARE(v.gosterge(), u"esitli"_s);
    }

    // Vekil: kapı nedeni servisten gelir (yazmaKapisi), sayı simgeye (gostergeSayisi) ve ipucuna geçer; süzgeç gösterilen duruma
    // bakar (kısa yazımda sayı yanıp sönmez).
    void test_vekil_gosterge_sayisi()
    {
        AnytypeVekili v(nullptr);
        v.sinamaGostergeHemen(true);
        v.sinamaDurumu(AnytypeVekili::Hazir, true, true, {});
        QCOMPARE(v.gostergeSayisi(), 0);
        v.sinamaBekleyen(3, 0);
        v.sinamaAg(true);
        QCOMPARE(v.gosterge(), u"cevrimdisi"_s);
        QCOMPARE(v.gostergeSayisi(), 3);
        QCOMPARE(v.gostergeAciklamasi(), u"3 değişiklik bekliyor; bağlanınca gönderilecek."_s);
        v.sinamaAg(false);
        v.sinamaYazmaKapisi(2);
        QCOMPARE(v.yazmaKapisi(), 2);
        QCOMPARE(v.gosterge(), u"esitleniyor"_s);
        QCOMPARE(v.gostergeAciklamasi(), u"3 değişiklik bekliyor; Anytype eşitlenince gönderilecek."_s);
        v.sinamaYazmaKapisi(0);
        v.sinamaBekleyen(0, 0);
        QCOMPARE(v.gosterge(), u"esitli"_s);
        QCOMPARE(v.gostergeSayisi(), 0);
        v.sinamaGostergeHemen(false);
        v.sinamaBekleyen(1, 0);   // kısa yazım: süzgeç "eşitli"yi tutar, sayı da görünmez
        QCOMPARE(v.gosterge(), u"esitli"_s);
        QCOMPARE(v.gostergeSayisi(), 0);
    }

    // I3: sayfası daha yeni bir Okur'la yazılmış kitabın işi bekletiliyorsa gösterge "eşitli" demez: kırmızı ünlem, başlık ve
    // açıklama "Okur'u güncelle". Servis vazgeçtiyse (hata) önce o söylenir; çevrimdışı bunu örtmez.
    void test_guncelleme_gereken_sayfa_esitli_denmez()
    {
        using namespace kelam::anytype;
        GostergeGirdisi g;
        g.kurulu = g.hazir = true;
        QCOMPARE(gostergeHesapla(g), Gosterge::Esitli);
        g.guncellemeBekleyen = 1;
        QCOMPARE(gostergeHesapla(g), Gosterge::BagliDegil);
        QCOMPARE(gostergeBasligi(Gosterge::BagliDegil, g), u"Okur'u güncelle"_s);
        QCOMPARE(gostergeAciklamasi(Gosterge::BagliDegil, g, {}),
                 u"Bir kitabın Anytype sayfası Okur'un daha yeni bir sürümüyle yazılmış; o kitap için Okur'u güncelle."_s);
        g.cevrimdisi = true;
        QCOMPARE(gostergeHesapla(g), Gosterge::BagliDegil);
        g.cevrimdisi = false;
        g.hata = true;
        QCOMPARE(gostergeBasligi(Gosterge::BagliDegil, g), u"Anytype bağlı değil"_s);
    }

    // I3: çalışma sırasındaki hatalar kurulum ekranı dışında da görünsün: vekilin son hatası, Yeniden dene ya da çıkışla
    // temizlenir.
    // Dal denetimi m1: kurulum hatası kullanıcıya yalnız Türkçe cümle; motorun kodu ve İngilizce açıklaması günlüğe gider.
    // WalletRecover'ın BAD_INPUT'u (2) yanlış ifade sayılır.
    void test_kurulum_hatasi_turkce_soylenir()
    {
        using A = AnytypeServisi::Asama;
        QCOMPARE(AnytypeServisi::kullaniciHatasi(A::Giris, u"WalletRecover: motor hatası 2: invalid mnemonic"_s),
                 u"Bu 12 kelimeyle hesaba girilemedi. Kelimeleri denetleyip yeniden dene."_s);
        for (const A a : {A::Motor, A::Olusturma, A::Giris, A::Alan}) {
            const QString m = AnytypeServisi::kullaniciHatasi(a, u"AccountSelect: motor hatası 1: failed to run node"_s);
            QVERIFY2(!m.isEmpty() && !m.contains(u"motor hatası"_s) && !m.contains(u"failed"_s), qPrintable(m));
            QVERIFY2(m.endsWith(u'.'), qPrintable(m));
        }
        QCOMPARE(AnytypeServisi::kullaniciHatasi(A::Giris, u"AccountRecover: motor hatası 1: x"_s),
                 u"Anytype hesabına girilemedi. Biraz sonra yeniden dene."_s);
    }

    // A3-23 kaygı 5: motor hatası günlüğe yalnız koduyla geçer; adresteki alan ve nesne kimlikleri, motorun iletisi (alan adı,
    // sayfa metni taşıyabilir) yazılmaz. Başarısız iş ve kurulum hatası.
    void test_motor_hatasi_gunluge_kimliksiz_yazilir()
    {
        static QMutex kilit;
        static QStringList satirlar;
        satirlar.clear();
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        Calisan c(ayarKur(dizin.path()));
        c.servis->isleyiciEkle(u"x"_s, [](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            *hata = u"JSON API PATCH /v2/spaces/bafyalan.gizli/objects/bafynesne: HTTP 400 bad_input: alan \"Kitaplar\" gizli ileti"_s;
            return false;
        });
        const QtMessageHandler eski = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& m) {
            QMutexLocker l(&kilit);
            satirlar << m;
        });
        const auto geri = qScopeGuard([&] { qInstallMessageHandler(eski); });
        const auto gunluk = [&] {
            QMutexLocker l(&kilit);
            return satirlar.join(u'\n');
        };
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        c.isEkle(u"x"_s, u"n1"_s, {});
        QTRY_VERIFY_WITH_TIMEOUT(gunluk().contains(u"İş başarısız"_s), 5000);
        AnytypeServisi::kullaniciHatasi(AnytypeServisi::Asama::Alan,
                                        u"JSON API GET /v2/spaces/bafyalan.gizli/types: zaman aşımı (30000 ms)"_s);
        AnytypeServisi::kullaniciHatasi(AnytypeServisi::Asama::Giris, u"AccountSelect: motor hatası 1: gizli ileti bafyalan"_s);
        const QString g = gunluk();
        QVERIFY2(g.contains(u"HTTP 400"_s), qPrintable(g));
        QVERIFY2(g.contains(u"AccountSelect: motor hatası 1"_s), qPrintable(g));
        for (const QString& yasak : {u"bafy"_s, u"gizli"_s, u"Kitaplar"_s, u"/v2/"_s})
            QVERIFY2(!g.contains(yasak), qPrintable(g));
    }

    void test_gunluk_hatasi()
    {
        const auto g = &anytype::AnytypeIstemcisi::gunlukHatasi;
        QCOMPARE(g(u"JSON API POST /v2/spaces/bafy.x/objects: HTTP 404 not_found: space bafy.x [a: b]\nek"_s), u"HTTP 404"_s);
        QCOMPARE(g(u"JSON API GET /v2/spaces/bafy.x/search: zaman aşımı (30000 ms)"_s), u"yanıt alınamadı"_s);
        QCOMPARE(g(u"tür açılamadı: JSON API GET /v2/spaces/bafy.x/types: HTTP 503 space_loading"_s), u"tür açılamadı: HTTP 503"_s);
        QCOMPARE(g(u"ObjectOpen: motor hatası 100: object bafy.x not found"_s), u"ObjectOpen: motor hatası 100"_s);
        QCOMPARE(g(u"ObjectOpen: grpc 14: connection refused"_s), u"ObjectOpen: grpc 14"_s);
        QCOMPARE(g(u"JSON API dinlemeye başlamadı: listen tcp"_s), u"JSON API dinlemeye başlamadı"_s);
        for (const QString& kendi : {u"JSON API: açık hesap yok"_s, u"ObjectOpen: bozuk yanıt"_s, u"motor 30 sn içinde hazır olmadı"_s, QString()})
            QCOMPARE(g(kendi), kendi);
    }

    void test_vekil_son_hatayi_tutar()
    {
        QTemporaryDir dizin;
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; a.kendiliginden = false; });
        v.baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
        QCOMPARE(v.sonHata(), QString());
        QSignalSpy degisti(&v, &AnytypeVekili::sonHataDegisti);
        AnytypeServisi* s = v.servis();
        QMetaObject::invokeMethod(s, [s] { s->girisYap(QString()); }, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(v.sonHata(), u"Kurtarma ifadesi boş."_s, 5000);
        QVERIFY(!degisti.isEmpty());
        v.yenidenDene();
        QCOMPARE(v.sonHata(), QString());
        QMetaObject::invokeMethod(s, [s] { s->girisYap(QString()); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!v.sonHata().isEmpty(), 5000);
        v.durdur();
        QCOMPARE(v.sonHata(), QString());
    }

    // Eşitleme simgesi ancak 1,5 sn'den uzun süren eşitlemede çıkar, çıkınca en az 0,8 sn kalır (sahte saat).
    void test_kisa_esitleme_yazilmaz()
    {
        using namespace kelam::anytype;
        GostergeSuzgeci s;
        QCOMPARE(s.ver(Gosterge::Esitli, 0), Gosterge::Esitli);
        // Kısa eşitleme (1,4 sn): hiç görünmez.
        QCOMPARE(s.ver(Gosterge::Esitleniyor, 100), Gosterge::Esitli);
        QCOMPARE(s.sonraki(), std::optional<qint64>(1600));
        QCOMPARE(s.ver(Gosterge::Esitleniyor, 900), Gosterge::Esitli);
        QCOMPARE(s.ver(Gosterge::Esitli, 1500), Gosterge::Esitli);
        QVERIFY(!s.sonraki());
        // Uzun eşitleme: 1,5 sn'de çıkar.
        QCOMPARE(s.ver(Gosterge::Esitleniyor, 2000), Gosterge::Esitli);
        QCOMPARE(s.ver(Gosterge::Esitleniyor, 3499), Gosterge::Esitli);
        QCOMPARE(s.ver(Gosterge::Esitleniyor, 3500), Gosterge::Esitleniyor);
        // Hemen biterse 0,8 sn kalır.
        QCOMPARE(s.ver(Gosterge::Esitli, 3700), Gosterge::Esitleniyor);
        QCOMPARE(s.sonraki(), std::optional<qint64>(4300));
        QCOMPARE(s.ver(Gosterge::Esitli, 4300), Gosterge::Esitli);
        // Öbür geçişler hemen.
        QCOMPARE(s.ver(Gosterge::Cevrimdisi, 4400), Gosterge::Cevrimdisi);
        QCOMPARE(s.ver(Gosterge::BagliDegil, 4401), Gosterge::BagliDegil);
        // İlk durum beklemez (açılışta motor başlıyor).
        GostergeSuzgeci ilk;
        QCOMPARE(ilk.ver(Gosterge::Esitleniyor, 0), Gosterge::Esitleniyor);
        QCOMPARE(ilk.ver(Gosterge::Esitli, 300), Gosterge::Esitleniyor);
        QCOMPARE(ilk.ver(Gosterge::Esitli, 800), Gosterge::Esitli);
        // Kapalı süzgeç (sınama, görüntü): hemen.
        GostergeSuzgeci hemen;
        hemen.hemenAyarla(true);
        hemen.ver(Gosterge::Esitli, 0);
        QCOMPARE(hemen.ver(Gosterge::Esitleniyor, 10), Gosterge::Esitleniyor);
    }

    // Görev 9 (K11): kelime_sayfasi işinin durumu Lügat paneline isDurumu ile gider: kuyrukta/çalışıyor ancak 1,5 sn'yi
    // aşarsa "esitleniyor" (kısa yazım duyurulmaz, §7.11), yazıldı "esitli" (sayfa yoksa ""), başarısız "bagliDegil";
    // açılışta sayfası olan (arşivlenmemiş) kelimeler kelimeDurumlari'nda "esitli".
    void test_kelime_is_durumu()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        const QString yol = QDir(dizin.path()).filePath(u"kelam.sqlite"_s);
        {
            Depo d(yol);
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.kelime.var"_s, u"nesne-1"_s);
            d.durumYaz(u"anytype.kelime.arsivli"_s, u"nesne-2"_s);
            d.durumYaz(u"anytype.kelime.arsivli.arsiv"_s, u"1"_s);
            d.durumYaz(u"anytype.kelime.var.yetim"_s, u"[]"_s);
            d.durumYaz(u"anytype.kelime.saltokunur.not-1"_s, u"1"_s);
            d.durumYaz(u"anytype.kuyruk.000000000001"_s, uR"({"tur":"kelime_sayfasi","anahtar":"bekleyen","veri":{}})"_s);
        }
        QThread is;
        auto servis = std::make_unique<AnytypeServisi>(ayarKur(dizin.path()));
        auto hataSayisi = std::make_shared<std::atomic<int>>(0);
        servis->isleyiciEkle(KELIME_SAYFASI_ISI, [yol, hataSayisi](anytype::AnytypeIstemcisi&, const AnytypeIsi& i, QString* hata) {
            if (i.anahtar == u"yavas"_s) {   // gerçek istemci gibi iç içe olay döngüsünde
                QEventLoop d;
                QTimer::singleShot(2000, &d, &QEventLoop::quit);
                d.exec();
            }
            if (i.anahtar == u"hatali"_s && hataSayisi->fetch_add(1) == 0) {
                *hata = u"geçici"_s;
                return false;
            }
            if (i.anahtar != u"bekleyen"_s) {   // sayfa yazıldı (bekleyen: kullanıcı arşivlemiş, sayfa yok)
                Depo d(yol);
                if (d.ac())
                    d.durumYaz(u"anytype.kelime."_s + i.anahtar, u"nesne-"_s + i.anahtar);
            }
            return true;
        });
        servis->moveToThread(&is);
        // Sinyaller bu iş parçacığına kuyrukla gelir (QSignalSpy doğrudan bağlanır: servis iş parçacığından yazardı).
        QObject alici;
        QList<QStringList> durumlar;
        QList<QVariantMap> hepsi;
        connect(servis.get(), &AnytypeServisi::isDurumu, &alici,
                [&](const QString& t, const QString& k, const QString& d) { durumlar << QStringList{t, k, d}; });
        connect(servis.get(), &AnytypeServisi::kelimeDurumlari, &alici, [&](const QVariantMap& m) { hepsi << m; });
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
        AnytypeServisi* s = servis.get();
        const auto bitir = qScopeGuard([&] {
            AnytypeServisi* b = servis.release();
            QMetaObject::invokeMethod(b, [b] { b->deleteLater(); }, Qt::QueuedConnection);
            is.quit();
            is.wait();
        });
        QTRY_COMPARE_WITH_TIMEOUT(hepsi.size(), 1, 3000);
        QCOMPARE(hepsi.at(0), (QVariantMap{{u"var"_s, u"esitli"_s}}));
        // Açılıştan beri kuyrukta (servis hazır değil): 1,5 sn'den önce sessiz, sonra "esitleniyor".
        const auto kelimeler = [&](const QString& k) {
            QStringList l;
            for (const QStringList& a : std::as_const(durumlar))
                if (a.at(1) == k)
                    l << (a.at(0) == KELIME_SAYFASI_ISI ? a.at(2) : u"tür: "_s + a.at(0));
            return l;
        };
        QTest::qWait(1000);
        QCOMPARE(kelimeler(u"bekleyen"_s), QStringList());
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler(u"bekleyen"_s), QStringList{u"esitleniyor"_s}, 2000);
        QMetaObject::invokeMethod(s, &AnytypeServisi::sinamaHazirYap, Qt::BlockingQueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler(u"bekleyen"_s), (QStringList{u"esitleniyor"_s, QString()}), 3000);

        // Kısa yazım: yalnız "esitli".
        const auto ekle = [s](const QString& k) {
            QMetaObject::invokeMethod(s, [s, k] { s->isEkle({KELIME_SAYFASI_ISI, k, {}}); }, Qt::QueuedConnection);
        };
        // m3 (düzeltme 1): kuyruğa girişten bitişe 1,5 sn'yi aşmadıysa yalnız "esitli"; yük altında aştıysa önce "esitleniyor"
        // gelmesi doğrudur (eşik kuralı). Süre ölçülür: hızlıyken katı karşılaştırma kalır.
        QElapsedTimer hizliSure;
        hizliSure.start();
        ekle(u"hizli"_s);
        QTRY_VERIFY_WITH_TIMEOUT(kelimeler(u"hizli"_s).endsWith(u"esitli"_s), 3000);
        const QStringList hizli = kelimeler(u"hizli"_s);
        if (hizliSure.elapsed() < anytype::GostergeSuzgeci::GECIKME_MS)
            QCOMPARE(hizli, QStringList{u"esitli"_s});
        else
            QVERIFY2(hizli == QStringList{u"esitli"_s} || hizli == (QStringList{u"esitleniyor"_s, u"esitli"_s}),
                     qPrintable(hizli.join(u',')));
        // Uzun yazım: önce "esitleniyor", bitince "esitli".
        ekle(u"yavas"_s);
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler(u"yavas"_s), QStringList{u"esitleniyor"_s}, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler(u"yavas"_s), (QStringList{u"esitleniyor"_s, u"esitli"_s}), 4000);
        // Başarısız: "bagliDegil"; iş kuyrukta kalır, yeniden denemede yazılınca "esitli".
        ekle(u"hatali"_s);
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler(u"hatali"_s), QStringList{u"bagliDegil"_s}, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler(u"hatali"_s), (QStringList{u"bagliDegil"_s, u"esitli"_s}), 5000);
        QCOMPARE(kelimeler(u"hizli"_s), hizli);
        // Başka işler durum yaymaz.
        QMetaObject::invokeMethod(s, [s] { s->isEkle({u"x"_s, u"hizli"_s, {}}); }, Qt::QueuedConnection);
        QTest::qWait(300);
        QCOMPARE(kelimeler(u"hizli"_s), hizli);
    }

    // Düzeltme 1 (m2) + düzeltme 2 (Ruling A2-36): Anytype'a yazılamayan beklemede (çevrimdışı ya da başka cihaz kaydediyor:
    // yazabilir() değil) "Anytype'a yazılıyor" sürüp gitmez ve kelime yeşil "Anytype'ta" da görünmez (değişikliği Anytype'a
    // gitmedi): duyurulmuş "esitleniyor" "bekliyor"a döner (sayfası olan kelime de), yazılamazken kuyruğa giren iş hemen
    // "bekliyor"dur (1,5 sn beklenmez). Yazılabilir olunca "bekliyor" kalır; 1,5 sn sonra "esitleniyor", bitince "esitli".
    // Açılış/alan listesi (kelimeDurumlari) de bekleyeni "bekliyor" verir.
    void test_yazilamayan_beklemede_esitleniyor_geri_alinir()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.kelime.sayfali"_s, u"nesne-1"_s);
            d.durumYaz(u"anytype.kelime.yeni"_s, u"nesne-2"_s);
            d.durumYaz(u"anytype.kuyruk.000000000001"_s, uR"({"tur":"kelime_sayfasi","anahtar":"bekleyen","veri":{}})"_s);
            d.durumYaz(u"anytype.kuyruk.000000000002"_s, uR"({"tur":"kelime_sayfasi","anahtar":"sayfali","veri":{}})"_s);
        }
        QThread is;
        auto servis = std::make_unique<AnytypeServisi>(ayarKur(dizin.path()));
        servis->isleyiciEkle(KELIME_SAYFASI_ISI, [](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) { return true; });
        servis->moveToThread(&is);
        QObject alici;
        QList<QStringList> durumlar;
        QList<QVariantMap> hepsi;
        connect(servis.get(), &AnytypeServisi::isDurumu, &alici,
                [&](const QString&, const QString& k, const QString& d) { durumlar << QStringList{k, d}; });
        connect(servis.get(), &AnytypeServisi::kelimeDurumlari, &alici, [&](const QVariantMap& m) { hepsi << m; });
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
        AnytypeServisi* s = servis.get();
        const auto bitir = qScopeGuard([&] {
            AnytypeServisi* b = servis.release();
            QMetaObject::invokeMethod(b, [b] { b->deleteLater(); }, Qt::QueuedConnection);
            is.quit();
            is.wait();
        });
        const auto durumu = [&](const QString& k) {
            QStringList l;
            for (const QStringList& a : std::as_const(durumlar))
                if (a.at(0) == k)
                    l << a.at(1);
            return l;
        };
        const QString B = u"bekliyor"_s, E = u"esitleniyor"_s;
        // Servis hazır değil (iş kuyrukta, yazılabilir): 1,5 sn sonra "esitleniyor".
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"bekleyen"_s), QStringList{E}, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"sayfali"_s), QStringList{E}, 3000);
        // Çevrimdışı: "bekliyor" (sayfası olan kelime de yeşil "esitli" olmaz).
        QMetaObject::invokeMethod(s, [s] { s->sinamaCevrimdisi(true); }, Qt::BlockingQueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"bekleyen"_s), (QStringList{E, B}), 2500);
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"sayfali"_s), (QStringList{E, B}), 2500);
        // Yazılamazken kuyruğa giren iş hemen "bekliyor" (sayfası olsa da; 1,5 sn beklenmez).
        QElapsedTimer giris;
        giris.start();
        QMetaObject::invokeMethod(s, [s] { s->isEkle({KELIME_SAYFASI_ISI, u"yeni"_s, {}}); }, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"yeni"_s), QStringList{B}, 1000);
        QVERIFY2(giris.elapsed() < anytype::GostergeSuzgeci::GECIKME_MS, qPrintable(QString::number(giris.elapsed())));
        // Tam liste de bekleyenleri "bekliyor" verir (sayfası olanlar dahil).
        QMetaObject::invokeMethod(s, [s] { s->sinamaKelimeDurumlariniYay(); }, Qt::BlockingQueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(hepsi.size() >= 2, 2000);
        QCOMPARE(hepsi.last(), (QVariantMap{{u"bekleyen"_s, B}, {u"sayfali"_s, B}, {u"yeni"_s, B}}));
        // Çevrimdışı sürdükçe değişmez.
        QTest::qWait(2000);
        QCOMPARE(durumu(u"bekleyen"_s), (QStringList{E, B}));
        QCOMPARE(durumu(u"sayfali"_s), (QStringList{E, B}));
        QCOMPARE(durumu(u"yeni"_s), QStringList{B});
        // Bağlantı gelince: "bekliyor" kalır (yeşile dönmez), 1,5 sn sonra yeniden "esitleniyor".
        QElapsedTimer t;
        t.start();
        QMetaObject::invokeMethod(s, [s] { s->sinamaCevrimdisi(false); }, Qt::BlockingQueuedConnection);
        QTest::qWait(700);
        QCOMPARE(durumu(u"sayfali"_s), (QStringList{E, B}));
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"bekleyen"_s), (QStringList{E, B, E}), 4000);
        QVERIFY2(t.elapsed() >= anytype::GostergeSuzgeci::GECIKME_MS - 50, qPrintable(QString::number(t.elapsed())));
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"sayfali"_s), (QStringList{E, B, E}), 2000);
        // İş biterse (servis hazır): "esitli".
        QMetaObject::invokeMethod(s, &AnytypeServisi::sinamaHazirYap, Qt::BlockingQueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"sayfali"_s), (QStringList{E, B, E, u"esitli"_s}), 4000);
        QTRY_COMPARE_WITH_TIMEOUT(durumu(u"yeni"_s).last(), u"esitli"_s, 4000);
    }

    // Düzeltme 1 (I2): "Hesaptan çık" anytype.kelime.* ve salt okunur not anahtarlarını siler; vekilin kelime durumu ve salt
    // okunur kümesi de boşalır. Yeniden girişte (başka hesap) nokta eski hesabın "Anytype'ta"sını göstermez.
    void test_cikista_kelime_durumlari_bosalir()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        {
            DosyaSirDeposu sir(QDir(dizin.path()).filePath(u"sirlar.json"_s));
            QVERIFY(sir.yaz(u"anytype-ifadesi"_s, "bir iki uc"));
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"eski-alan"_s);
            d.durumYaz(u"anytype.kelime.var"_s, u"nesne-1"_s);
            d.durumYaz(u"anytype.kelime.saltokunur.not-1"_s, u"1"_s);
        }
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; });
        const auto bitir = qScopeGuard([&] { v.durdur(); });
        v.baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(v.kurulu(), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(v.kelimeDurumu(u"var"_s), u"esitli"_s, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(v.kelimeNotuSaltOkunur(u"not-1"_s), 5000);
        v.cikis();
        QTRY_VERIFY_WITH_TIMEOUT(!v.kurulu(), 5000);
        // Başka hesapla giriş (motorsuz: kurulu yeniden true).
        v.sinamaDurumu(AnytypeVekili::Hazir, true, true, {});
        QCOMPARE(v.kelimeDurumu(u"var"_s), QString());
        QVERIFY(!v.kelimeNotuSaltOkunur(u"not-1"_s));
    }

    // Düzeltme 1 (Görev 4 taşıma denetimi): servisin kelimeBeklemesiDegisti sinyali vekile bağlı (QML sınamaları değeri doğrudan
    // vekile koyar; bağ silinse yeşil kalırlardı).
    void test_vekil_kelime_beklemesi_bagi()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; });
        const auto bitir = qScopeGuard([&] { v.durdur(); });
        v.baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
        QVERIFY(!v.kelimeBeklemesi());
        QSignalSpy degisti(&v, &AnytypeVekili::kelimeBeklemesiDegisti);
        AnytypeServisi* s = v.servis();
        QVERIFY(s);
        QMetaObject::invokeMethod(s, [s] { emit s->kelimeBeklemesiDegisti(true); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(v.kelimeBeklemesi(), 3000);
        QCOMPARE(degisti.size(), 1);
        QMetaObject::invokeMethod(s, [s] { emit s->kelimeBeklemesiDegisti(false); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!v.kelimeBeklemesi(), 3000);
        QCOMPARE(degisti.size(), 2);
    }

    // A2A-40: kaydedilen (ya da silinen) kelime notu, kayıtların karşılaştırılması beklenmeden (burada kapalı: kendiliginden)
    // işe dönüşür: yazılamazken kelimenin noktası hemen "bekliyor" olur, "Anytype'ta" kalmaz. Sayfası olmayan ya da arşivdeki
    // kelimeye iş eklenmez (onları karşılaştırma bilir).
    void test_kaydedilen_kelime_notu_hemen_is_olur()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.kelime.sayfali"_s, u"nesne-1"_s);
            d.durumYaz(u"anytype.kelime.arsivli"_s, u"nesne-2"_s);
            d.durumYaz(u"anytype.kelime.arsivli.arsiv"_s, u"1"_s);
        }
        Calisan c(ayarKur(dizin.path()));
        auto kilit = std::make_shared<QMutex>();
        auto kosan = sayanIsleyiciler(c, kilit);
        QObject alici;   // sinyaller bu iş parçacığına kuyrukla
        QStringList durumlar;
        connect(c.servis.get(), &AnytypeServisi::isDurumu, &alici,
                [&](const QString&, const QString& k, const QString& d) { durumlar << k + u':' + d; });
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaCevrimdisi(true);
            for (const QString& k : {u"sayfali"_s, u"arsivli"_s, u"sayfasiz"_s, QString()})
                c.servis->kelimeNotuDegisti(k);
        });
        QTRY_COMPARE_WITH_TIMEOUT(durumlar, QStringList{u"sayfali:bekliyor"_s}, 1000);
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), 1);
        c.yurut([&] { c.servis->sinamaCevrimdisi(false); });
        QTRY_VERIFY_WITH_TIMEOUT(durumlar.last() == u"sayfali:esitli"_s, 5000);
        QCOMPARE(kosanSayisi(kosan, kilit), 1);
    }

    // Vekil (Görev 9): isDurumu ve kelimeDurumlari kelimeDurumu'na; Anytype kurulmamışsa boş (nokta yok).
    void test_vekil_kelime_durumu()
    {
        AnytypeVekili v(nullptr);
        QSignalSpy degisti(&v, &AnytypeVekili::kelimeDurumlariDegisti);
        v.sinamaDurumu(AnytypeVekili::Hazir, true, true, {});
        QCOMPARE(v.kelimeDurumu(u"a"_s), QString());
        v.sinamaKelimeDurumu(u"a"_s, u"esitleniyor"_s);
        QCOMPARE(v.kelimeDurumu(u"a"_s), u"esitleniyor"_s);
        QCOMPARE(degisti.size(), 1);
        v.sinamaKelimeDurumu(u"a"_s, u"esitleniyor"_s);   // aynı: yayılmaz
        QCOMPARE(degisti.size(), 1);
        v.sinamaKelimeDurumu(u"a"_s, QString());           // boş siler
        QCOMPARE(v.kelimeDurumu(u"a"_s), QString());
        v.sinamaKelimeDurumu(u"a"_s, u"esitli"_s);
        v.sinamaDurumu(AnytypeVekili::Kurulmamis, false, true, {});
        QCOMPARE(v.kelimeDurumu(u"a"_s), QString());
        // Lügat arşivde (A2-15): servisin çift uyarısından.
        QVERIFY(!v.lugatArsivde());
        v.sinamaCiftUyarilari({anytype::LugatKoleksiyonu::ARSIVDE_UYARISI});
        QVERIFY(v.lugatArsivde());
    }

    // Servis gönderilmeyi bekleyen değişiklik sayısını ve son eşitleme anını yayar (kitap_cek sayılmaz).
    void test_bekleyen_degisiklik_yayilir()
    {
        QTemporaryDir d;
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = d.path();
        ayar.otomatikBaslat = false;
        ayar.oturumAcik = false;
        ayar.kendiliginden = false;
        QThread is;
        auto* servis = new AnytypeServisi(ayar);
        servis->moveToThread(&is);
        is.start();
        QSignalSpy bekleyen(servis, &AnytypeServisi::bekleyenDegisti);
        std::atomic<bool> birak{false};
        servis->isleyiciEkle(u"deneme"_s, [&](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            return birak.load();
        });
        QMetaObject::invokeMethod(servis, &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(servis, [servis] {
            servis->isEkle({u"deneme"_s, u"a"_s, {}});
            servis->isEkle({u"deneme"_s, u"b"_s, {}});
            servis->isEkle({KITAP_CEK_ISI, u"k"_s, {}});
        }, Qt::BlockingQueuedConnection);
        QTRY_VERIFY(!bekleyen.isEmpty() && bekleyen.last().at(0).toInt() == 2);
        QCOMPARE(bekleyen.last().at(1).toLongLong(), 0);
        birak = true;
        const qint64 once = QDateTime::currentMSecsSinceEpoch();
        QMetaObject::invokeMethod(servis, &AnytypeServisi::sinamaHazirYap, Qt::BlockingQueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(bekleyen.last().at(0).toInt() == 0, 5000);
        QVERIFY(bekleyen.last().at(1).toLongLong() >= once);
        QObject::connect(&is, &QThread::finished, servis, &QObject::deleteLater);
        QObject::connect(servis, &AnytypeServisi::kapatildi, &is, &QThread::quit, Qt::DirectConnection);
        servis->kapanisIste();
        QMetaObject::invokeMethod(servis, &AnytypeServisi::kapat, Qt::QueuedConnection);
        is.wait();
    }

    // R15 (Aşama 2 Görev 1): birleştirilemeyen çift sayfanın engeli Ayarlar'da tek satır uyarıdır; aynı küme için iş eklenmez.
    // Fazla gidince (çift anahtarı boşalınca) anahtar ve engel silinir, uyarı kalkar. Küme değişince birleştirme işi eklenir.
    void test_cift_uyarisi_tek_satir()
    {
        QTemporaryDir dizin;
        const QString kok = dizin.path();
        // Bu sürümün, yeni (günü dolmamış) engeli: yeniden denenmez (m1).
        const QString engel = u"{\"f\":[\"f1\"],\"n\":\"kopyalanamayan içerik var\",\"s\":%1,\"z\":%2}"_s.arg(
            anytype::EslemeKaydi::SURUM).arg(QDateTime::currentMSecsSinceEpoch());
        {
            Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.cift.kitap-x"_s, u"[\"f1\"]"_s);
            d.durumYaz(u"anytype.cift.kitap-x.engel"_s, engel);
        }
        Calisan c(ayarKur(kok));   // açılışta taranır
        QStringList uyarilar;
        c.yurut([&] { uyarilar = c.servis->ciftUyarilari(); });
        QCOMPARE(uyarilar,
            QStringList{u"“kitap-x” için ikinci bir sayfa birleştirilemedi (kopyalanamayan içerik var); Anytype'ta elle birleştir."_s});
        QVERIFY(kuyrukKayitlari(kok).isEmpty());
        QSignalSpy degisti(c.servis.get(), &AnytypeServisi::ciftUyarilariDegisti);
        {   // ikinci bir fazla belirdi: birleştirme işi, uyarı sürer
            Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.cift.kitap-x"_s, u"[\"f1\",\"f2\"]"_s);
        }
        c.yurut([&] { c.servis->ciftleriTara(); });
        QStringList kuyruk = kuyrukKayitlari(kok);
        QCOMPARE(kuyruk.size(), 1);
        QVERIFY2(kuyruk[0].contains(u"\"cift_birlestir\""_s) && kuyruk[0].contains(u"kitap:kitap-x"_s), qPrintable(kuyruk[0]));
        c.yurut([&] { c.servis->ciftleriTara(); });
        QCOMPARE(kuyrukKayitlari(kok).size(), 1);   // kuyruktaki iş yeniden eklenmez
        QCOMPARE(degisti.size(), 0);
        {   // kullanıcı fazlaları elle birleştirdi (arama tek sayfa): anahtar boşaldı
            Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.cift.kitap-x"_s, u""_s);
        }
        c.yurut([&] { c.servis->ciftleriTara(); });
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(degisti.last().at(0).toStringList(), QStringList{});
        c.durdur();
        Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        QVERIFY(!d.durum(u"anytype.cift.kitap-x"_s).has_value());
        QVERIFY(!d.durum(u"anytype.cift.kitap-x.engel"_s).has_value());
    }

    // m-d (A2-7): cift_birlestir işi servisten bekçiye sorulur; yeni algılanan çift 2 dk bekler (deneme sayılmaz, istemciye
    // gidilmez), iş kuyrukta kalır.
    void test_cift_birlestirme_bekciye_sorulur()
    {
        QTemporaryDir dizin;
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.alan"_s, u"alan-x"_s);
        }
        Calisan c(ayarKur(dizin.path()));
        auto sorulan = std::make_shared<std::atomic<int>>(0);
        c.yurut([&c, sorulan] {
            c.servis->sinamaAlanEsitlemesi([sorulan] {
                ++*sorulan;
                return QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
            });
            c.servis->sinamaHazirYap();
        });
        c.isEkle(u"cift_birlestir"_s, u"kitap:K"_s, {});
        QTRY_COMPARE_WITH_TIMEOUT(sorulan->load(), 1, 3000);
        QTest::qWait(1500);   // başarısız sayılsaydı 1 sn sonra yeniden denenirdi
        QCOMPARE(sorulan->load(), 1);
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), 1);
    }

    // K41 (Aşama 2 Görev 1, Step 0d): yüklenmemiş nesne sayısı alanın eşitleme yanıtının pending_object_count'undan; bir iş
    // sürerken (istemci meşgul) istenirse iş bitince yoklanır, yanıt kaybolmaz.
    void test_yuklenmemis_nesne_yoklanir()
    {
        QTemporaryDir d;
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = d.path();
        ayar.otomatikBaslat = false;
        ayar.oturumAcik = false;
        ayar.kendiliginden = false;
        QThread is;
        auto* servis = new AnytypeServisi(ayar);
        // Alanın eşitleme yanıtları: 0 yüklenmekte (3), 1 eşitli, 2 okunamadı, 3 eşitlenmekte ama sayı 0, 4 sayı yok, 5 yerel.
        std::atomic<int> kip{0};
        servis->sinamaAlanEsitlemesi([&]() -> QJsonObject {
            switch (kip.load()) {
            case 0: return {{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 3}};
            case 1: return {{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
            case 2: return {};
            case 3: return {{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 0}};
            case 4: return {{u"status"_s, u"synced"_s}};
            default: return {{u"status"_s, u"local_only"_s}, {u"pending_object_count"_s, 0}};
            }
        });
        servis->moveToThread(&is);
        is.start();
        QSignalSpy yuklenmemis(servis, &AnytypeServisi::yuklenmemisDegisti);
        std::atomic<bool> isteSur{false}, birak{false};
        servis->isleyiciEkle(u"uzun"_s, [&](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            isteSur = true;
            while (!birak.load())
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // istemci çağrısının iç döngüsü gibi
            return true;
        });
        QMetaObject::invokeMethod(servis, &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(servis, &AnytypeServisi::yuklenmemisiYokla, Qt::QueuedConnection);
        QTRY_COMPARE(yuklenmemis.size(), 1);
        QCOMPARE(yuklenmemis.last().at(0).toInt(), 3);
        QMetaObject::invokeMethod(servis, &AnytypeServisi::sinamaHazirYap, Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(servis, [servis] { servis->isEkle({u"uzun"_s, u"a"_s, {}}); }, Qt::QueuedConnection);
        QTRY_VERIFY(isteSur.load());
        kip = 1;
        QMetaObject::invokeMethod(servis, &AnytypeServisi::yuklenmemisiYokla, Qt::QueuedConnection);
        QTest::qWait(150);
        QCOMPARE(yuklenmemis.size(), 1);   // iş sürüyor: ertelendi
        birak = true;
        QTRY_COMPARE(yuklenmemis.size(), 2);
        QCOMPARE(yuklenmemis.last().at(0).toInt(), 0);
        // I4: okunamayan ya da eşitlenmemiş durum "yok" sayılmaz: -1 (bilinmiyor), çıkış penceresi uyarır.
        for (const auto& [k, beklenen] : {std::pair{2, -1}, std::pair{3, -1}, std::pair{4, -1}, std::pair{5, 0}}) {
            kip = k;
            const qsizetype once = yuklenmemis.size();
            QMetaObject::invokeMethod(servis, &AnytypeServisi::yuklenmemisiYokla, Qt::QueuedConnection);
            QTRY_COMPARE(yuklenmemis.size(), once + 1);
            QCOMPARE(yuklenmemis.last().at(0).toInt(), beklenen);
        }
        QObject::connect(&is, &QThread::finished, servis, &QObject::deleteLater);
        QObject::connect(servis, &AnytypeServisi::kapatildi, &is, &QThread::quit, Qt::DirectConnection);
        servis->kapanisIste();
        QMetaObject::invokeMethod(servis, &AnytypeServisi::kapat, Qt::QueuedConnection);
        is.wait();
    }

    // Kaygı 3: uzun bekletilen iş (sayfa daha yeni bir Okur'un, 6 saat) bekleyen değişiklik sayılmaz.
    void test_bekletilen_is_bekleyen_sayilmaz()
    {
        QTemporaryDir d;
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = d.path();
        ayar.otomatikBaslat = false;
        ayar.oturumAcik = false;
        ayar.kendiliginden = false;
        QThread is;
        auto* servis = new AnytypeServisi(ayar);
        servis->moveToThread(&is);
        is.start();
        QSignalSpy bekleyen(servis, &AnytypeServisi::bekleyenDegisti);
        std::atomic<int> deneme{0};
        servis->isleyiciEkle(u"deneme"_s, [&, servis](anytype::AnytypeIstemcisi&, const AnytypeIsi& j, QString*) {
            ++deneme;
            if (j.anahtar == u"bekletilen"_s)
                servis->sinamaIsiBeklet();
            return false;
        });
        QMetaObject::invokeMethod(servis, &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(servis, [servis] { servis->isEkle({u"deneme"_s, u"bekletilen"_s, {}}); },
            Qt::BlockingQueuedConnection);
        QTRY_VERIFY(!bekleyen.isEmpty() && bekleyen.last().at(0).toInt() == 1);
        QMetaObject::invokeMethod(servis, &AnytypeServisi::sinamaHazirYap, Qt::BlockingQueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(deneme.load() >= 1, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(bekleyen.last().at(0).toInt(), 0, 3000);
        int boy = -1;
        QMetaObject::invokeMethod(servis, [&] { boy = servis->kuyrukBoyu(); }, Qt::BlockingQueuedConnection);
        QCOMPARE(boy, 1);   // iş kuyrukta, yalnız sayılmıyor
        const QList<QVariant> son = bekleyen.last();
        QObject::connect(&is, &QThread::finished, servis, &QObject::deleteLater);
        QObject::connect(servis, &AnytypeServisi::kapatildi, &is, &QThread::quit, Qt::DirectConnection);
        servis->kapanisIste();
        QMetaObject::invokeMethod(servis, &AnytypeServisi::kapat, Qt::QueuedConnection);
        is.wait();
        // I3: bekletilen iş ayrıca sayılır (gösterge "eşitli" demesin, "Okur'u güncelle" desin).
        QCOMPARE(son.size(), 3);
        QCOMPARE(son.at(2).toInt(), 1);
    }

    void test_motorYolu_sirasi()
    {
        QTemporaryDir kok;
        QVERIFY(kok.isValid());
        const QString uyg = kok.filePath(u"bin"_s);
        const QString depo = kok.filePath(u"depo"_s);
        QDir().mkpath(uyg);
        const QString mac = uyg + u"/../Resources/anytype/grpc-server"_s;
        const QString lin = uyg + u"/../lib/kelam-okur/anytype/grpc-server"_s;
        const QString kaynak = depo + u"/masaustu/anytype/.indirilen/linux-arm64/grpc-server"_s;
        const QString ortam = kok.filePath(u"ortam-motoru"_s);
        const QByteArray eski = qgetenv("KELAM_ANYTYPE_MOTORU");
        qunsetenv("KELAM_ANYTYPE_MOTORU");
        auto geri = qScopeGuard([&] {
            if (eski.isEmpty())
                qunsetenv("KELAM_ANYTYPE_MOTORU");
            else
                qputenv("KELAM_ANYTYPE_MOTORU", eski);
        });

        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), QString());
        dosyaYaz(kaynak);   // çalıştırma biti yok: aday sayılmaz
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), QString());
        dosyaYaz(kaynak, "x", true);
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), QDir::cleanPath(kaynak));
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-amd64"_s), QString());   // başka hedef yok
        dosyaYaz(lin, "x", true);
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), QDir::cleanPath(lin));
        dosyaYaz(mac, "x", true);
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), QDir::cleanPath(mac));
        dosyaYaz(ortam, "x", true);
        qputenv("KELAM_ANYTYPE_MOTORU", ortam.toUtf8());
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), ortam);
        // Ortam değişkeni var olmayan dosyaya işaret ederse sıradaki aday seçilir.
        qputenv("KELAM_ANYTYPE_MOTORU", kok.filePath(u"yok"_s).toUtf8());
        QCOMPARE(anytype::motorYolu(uyg, depo, u"linux-arm64"_s), QDir::cleanPath(mac));
    }

    void test_motor_hedefi()
    {
        QCOMPARE(anytype::motorHedefi(u"darwin"_s, u"arm64"_s), u"darwin-arm64"_s);
        QCOMPARE(anytype::motorHedefi(u"darwin"_s, u"x86_64"_s), u"darwin-amd64"_s);
        QCOMPARE(anytype::motorHedefi(u"linux"_s, u"arm64"_s), u"linux-arm64"_s);
        QCOMPARE(anytype::motorHedefi(u"linux"_s, u"aarch64"_s), u"linux-arm64"_s);
        QCOMPARE(anytype::motorHedefi(u"linux"_s, u"x86_64"_s), u"linux-amd64"_s);
        QCOMPARE(anytype::motorHedefi(u"darwin"_s, u"power"_s), QString());
        QCOMPARE(anytype::motorHedefi(u"winnt"_s, u"x86_64"_s), QString());
        QVERIFY(!anytype::motorHedefi().isEmpty());   // sınamanın koştuğu her makinenin motoru vardır
    }

    void test_kuyruk_birlesir_ve_kalici()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        {
            Calisan c(ayarKur(dizin.path()));
            c.yurut([&c] { c.servis->sinamaHazirYap(); });
            c.isEkle(u"x"_s, u"a"_s, QJsonObject{{u"n"_s, 1}});
            c.isEkle(u"x"_s, u"a"_s, QJsonObject{{u"n"_s, 2}});
            c.isEkle(u"x"_s, u"b"_s, QJsonObject{{u"n"_s, 3}});
            int boy = 0;
            c.yurut([&] { boy = c.servis->kuyrukBoyu(); });   // kuyruklu isEkle'lerden sonra
            QCOMPARE(boy, 2);
        }
        const QStringList kayitli = kuyrukKayitlari(dizin.path());
        QCOMPARE(kayitli.size(), 2);
        const QJsonObject ilk = QJsonDocument::fromJson(kayitli[0].toUtf8()).object();
        QCOMPARE(ilk.value(u"anahtar"_s).toString(), u"a"_s);
        QCOMPARE(ilk.value(u"veri"_s).toObject().value(u"n"_s).toInt(), 2);   // son veri geçer

        // Yeniden kurulunca kuyruk Depo'dan gelir; işleyici her işi bir kez, son veriyle görür.
        Calisan c2(ayarKur(dizin.path()));
        auto gorulen = std::make_shared<QList<QPair<QString, int>>>();
        auto kilit = std::make_shared<QMutex>();
        c2.servis->isleyiciEkle(u"x"_s, [gorulen, kilit](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
            QMutexLocker l(kilit.get());
            gorulen->append({is.anahtar, is.veri.value(u"n"_s).toInt()});
            return true;
        });
        c2.yurut([&c2] { c2.servis->sinamaHazirYap(); });
        QTRY_VERIFY_WITH_TIMEOUT(
            [&] { QMutexLocker l(kilit.get()); return gorulen->size() == 2; }(), 5000);
        {
            QMutexLocker l(kilit.get());
            QCOMPARE(gorulen->at(0), (QPair<QString, int>{u"a"_s, 2}));
            QCOMPARE(gorulen->at(1), (QPair<QString, int>{u"b"_s, 3}));
        }
        QTRY_COMPARE_WITH_TIMEOUT(kuyrukKayitlari(dizin.path()).size(), 0, 5000);   // bitenler silinir
    }

    void test_yeniden_giris_yok()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto calisan = std::make_shared<std::atomic<int>>(0);
        auto enFazla = std::make_shared<std::atomic<int>>(0);
        auto biten = std::make_shared<std::atomic<int>>(0);
        auto basladi = std::make_shared<std::atomic<bool>>(false);
        c.servis->isleyiciEkle(u"y"_s, [=](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            const int n = ++*calisan;
            int e = enFazla->load();
            while (n > e && !enFazla->compare_exchange_weak(e, n)) {}
            *basladi = true;
            // Gerçek istemci gibi: iç içe olay döngüsünde bekler (kuyruklu yuvalar yeniden girebilir).
            QEventLoop d;
            QTimer::singleShot(400, &d, &QEventLoop::quit);
            d.exec();
            --*calisan;
            ++*biten;
            return true;
        });
        c.yurut([&c] { c.servis->sinamaHazirYap(); });
        c.isEkle(u"y"_s, u"1"_s, {});
        QTRY_VERIFY_WITH_TIMEOUT(basladi->load(), 3000);
        c.isEkle(u"y"_s, u"2"_s, {});   // ilk iş iç döngüde beklerken gelir
        c.isEkle(u"y"_s, u"3"_s, {});
        QTRY_COMPARE_WITH_TIMEOUT(biten->load(), 3, 8000);
        QCOMPARE(enFazla->load(), 1);
    }

    void test_basarisiz_is_bekler()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto zamanlar = std::make_shared<QList<qint64>>();
        auto kilit = std::make_shared<QMutex>();
        auto saat = std::make_shared<QElapsedTimer>();
        saat->start();
        c.servis->isleyiciEkle(u"z"_s, [=](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            QMutexLocker l(kilit.get());
            zamanlar->append(saat->elapsed());
            if (zamanlar->size() == 1) {
                *hata = u"geçici"_s;
                return false;
            }
            return true;
        });
        c.yurut([&c] { c.servis->sinamaHazirYap(); });
        c.isEkle(u"z"_s, u"k"_s, {});
        QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(kilit.get()); return zamanlar->size() >= 1; }(), 3000);
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), 1);   // başarısız iş kuyrukta kalır
        QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(kilit.get()); return zamanlar->size() >= 2; }(), 6000);
        QMutexLocker l(kilit.get());
        QVERIFY2(zamanlar->at(1) - zamanlar->at(0) >= 1000, qPrintable(QString::number(zamanlar->at(1) - zamanlar->at(0))));
        l.unlock();
        QTRY_COMPARE_WITH_TIMEOUT(kuyrukKayitlari(dizin.path()).size(), 0, 3000);
    }

    void test_cikis_temizler()
    {
        QTemporaryDir dizin;
        const QString kok = dizin.path();
        {   // ön koşul: sırlar, durum anahtarları, motor dizini
            DosyaSirDeposu sir(QDir(kok).filePath(u"sirlar.json"_s));
            QVERIFY(sir.yaz(u"anytype-ifadesi"_s, "bir iki uc"));
            QVERIFY(sir.yaz(u"anytype-api-anahtari"_s, "anahtar"));
            QVERIFY(sir.yaz(u"cihaz-tokeni"_s, "tok"));
            Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.hesap"_s, u"h"_s);
            d.durumYaz(u"anytype.alan"_s, u"a"_s);
            d.durumYaz(u"anytype.tur.kitap"_s, u"t"_s);
            d.durumYaz(u"anytype.ozellik.okur_yazar"_s, u"o"_s);
            d.durumYaz(u"anytype.kuyruk.000000000001"_s, u"{\"tur\":\"x\",\"anahtar\":\"a\",\"veri\":{}}"_s);
            d.durumYaz(u"hesap.sunucu"_s, u"https://ornek"_s);
            d.durumYaz(u"esitleme.son"_s, u"5"_s);
            dosyaYaz(kok + u"/anytype/hesaplar/x/veri.db"_s);
            dosyaYaz(kok + u"/anytype/motor.log"_s);
        }
        // Arapça yazı tipi seçeneği açık (Aşama 3 Görev 7b): çıkışta anahtarı da custom.css'teki bölümü de kalmaz.
        const SahteAnytype uygulama(kok);
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS);
        Calisan c(ayarKur(kok));
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());
        QCOMPARE(yaziTipiAnahtari(kok), u"1"_s);
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::cikis, Qt::BlockingQueuedConnection);
        c.durdur();
        DosyaSirDeposu sir(QDir(kok).filePath(u"sirlar.json"_s));
        QVERIFY(!sir.oku(u"anytype-ifadesi"_s).has_value());
        QVERIFY(!sir.oku(u"anytype-api-anahtari"_s).has_value());
        QVERIFY(sir.oku(u"cihaz-tokeni"_s).has_value());   // Okur sırlarına dokunulmaz
        Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        // Hesaba bağlı her şey gider; Anytype'a henüz gitmemiş kuyruk kalır (I1, test_cikis_...korur).
        QStringList kalan;
        for (const auto& [a, v] : d.durumlar(u"anytype."_s))
            kalan << a;
        QCOMPARE(kalan, QStringList{u"anytype.kuyruk.000000000001"_s});
        QVERIFY(d.durum(u"hesap.sunucu"_s).has_value());
        QVERIFY(d.durum(u"esitleme.son"_s).has_value());
        QVERIFY(!QFileInfo::exists(kok + u"/anytype"_s));
        QCOMPARE(uygulama.css(), KULLANICI_CSS);
        QVERIFY(!d.durum(YAZI_TIPI_ANAHTARI).has_value());
    }

    // "Gönderilene dek bekle" ile çıkış da aynı izi siler (ikisi de cikisIc'ten geçer).
    void test_cikis_beklemesi_yazi_tipini_de_kaldirir()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS);
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        QSignalSpy yaziTipi(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi(
                [] { return QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}}; });
            c.servis->sinamaHazirYap();
            c.servis->arapcaYaziTipiAyarla(true);
        });
        QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        QTRY_VERIFY_WITH_TIMEOUT(!durum.isEmpty() && durum.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 12000);
        c.durdur();
        QCOMPARE(uygulama.css(), KULLANICI_CSS);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
        QCOMPARE(yaziTipi.last().at(0).toBool(), false);
    }

    // Çıkışta bölüm çıkarılamazsa kullanıcı bilir; çıkış yine tamamlanır.
    void test_cikista_custom_css_yazilamazsa_soylenir()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        uygulama.cssBoz();
        c.yurut([&] { c.servis->cikis(); });
        c.durdur();
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.last().at(0).toString(), u"Anytype'ın custom.css dosyası okunamadı."_s);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
    }

    // Seçenek hiç açılmadıysa çıkış kullanıcının dosyasındaki sorunu dert etmez.
    void test_cikis_secenek_kapaliyken_custom_css_hatasi_vermez()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        uygulama.cssBoz();
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.yurut([&] { c.servis->cikis(); });
        c.durdur();
        QCOMPARE(hata.size(), 0);
    }

    // ---- Arapçayı Anytype'ta da Herkul hattıyla göster (Aşama 3 Görev 7b) ----

    // Kendiliğinden açılmaz (lisans); açınca bölüm eklenir ve anahtar yazılır; her açılışta motorsuz tazelenir; kapatınca
    // kullanıcının dosyası baytı baytına döner.
    void test_arapca_yazi_tipi_secenegi()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS);
        const QList<QVariant> kapali{false, u"hazir"_s, QString()}, acik{true, u"hazir"_s, QString()};
        QVERIFY(!okurCss().isEmpty());
        {
            Calisan c(ayarKur(dizin.path()));
            QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
            c.yurut([&] { c.servis->arapcaYaziTipiniTazele(); });
            QCOMPARE(durum.last(), kapali);
            QCOMPARE(uygulama.css(), KULLANICI_CSS);
            c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
            QCOMPARE(durum.last(), acik);
            QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());
            QCOMPARE(yaziTipiAnahtari(dizin.path()), u"1"_s);
        }
        // Önceki sürümün yazı tipi: açılışta (motor yok, hesap yok) yenisiyle değişir.
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS + anytype::okurBolumu("ESKI").toLatin1());
        {
            Calisan c(ayarKur(dizin.path()));
            QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());
            QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
            c.yurut([&] { c.servis->arapcaYaziTipiAyarla(false); });
            QCOMPARE(durum.last(), kapali);
            QCOMPARE(uygulama.css(), KULLANICI_CSS);
            QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
        }
        {   // kapalıyken açılış dosyaya dokunmaz
            Calisan c(ayarKur(dizin.path()));
            QCOMPARE(uygulama.css(), KULLANICI_CSS);
        }
    }

    // Dosya yazılamazsa seçenek eski hâlinde kalır (açarken de kapatırken de) ve nedeni söylenir.
    void test_arapca_yazi_tipi_hatada_secenek_degismez()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        const QString metin = u"Anytype'ın custom.css dosyası okunamadı."_s;
        uygulama.cssBoz();
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QCOMPARE(durum.last(), (QList<QVariant>{false, u"hazir"_s, metin}));
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.last().at(0).toString(), metin);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());

        QVERIFY(QDir(uygulama.klasor).rmdir(u"custom.css"_s));
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"hazir"_s, QString()}));   // hata kalkar
        uygulama.cssBoz();
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(false); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"hazir"_s, metin}));
        QCOMPARE(hata.size(), 2);
        QCOMPARE(yaziTipiAnahtari(dizin.path()), u"1"_s);
    }

    // Anytype yok: açılamaz, hiçbir dosya oluşmaz. Sonradan kurulunca (Ayarlar açılınca yeniden bakılır) hazır; "Apply custom
    // CSS" kapalıysa söylenir ama bölüm yine yazılır.
    void test_arapca_yazi_tipi_anytype_durumlari()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        QVERIFY(QFile::remove(uygulama.klasor + u"/devconfig.json"_s));
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QCOMPARE(durum.last().at(0).toBool(), false);
        QCOMPARE(durum.last().at(1).toString(), u"yok"_s);
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.last().at(0).toString(), u"Bu bilgisayarda Anytype uygulaması bulunamadı."_s);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
        QVERIFY(QDir(uygulama.klasor).isEmpty());

        uygulama.yaz(u"devconfig.json"_s, "{\"disableCss\":true}");
        c.yurut([&] { c.servis->arapcaYaziTipiniTazele(); });
        QCOMPARE(durum.last(), (QList<QVariant>{false, u"cssKapali"_s, QString()}));
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"cssKapali"_s, QString()}));
        QCOMPARE(uygulama.css(), okurCss());
        uygulama.yaz(u"devconfig.json"_s, "{}");
        c.yurut([&] { c.servis->arapcaYaziTipiniTazele(); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"hazir"_s, QString()}));
    }

    // A3-22: seçenek açıkken Anytype kaldırıldı, custom.css klasörde kaldı. Kapatınca Okur bölümü çıkar, kullanıcının kuralları
    // baytı baytına kalır.
    void test_anytype_kaldirilmisken_kapatinca_kalan_bolum_cikar()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS);
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QVERIFY(QFile::remove(uygulama.klasor + u"/devconfig.json"_s));
        c.yurut([&] { c.servis->arapcaYaziTipiniTazele(); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"yok"_s, QString()}));
        QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());

        // Dosya duruyor ama okunamıyor: bölüm kalırken "kapandı" denmez.
        const QString yol = uygulama.klasor + u"/custom.css"_s;
        QVERIFY(QFile::rename(yol, yol + u".yedek"_s));
        uygulama.cssBoz();
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(false); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"yok"_s, u"Anytype'ın custom.css dosyası okunamadı."_s}));
        QCOMPARE(yaziTipiAnahtari(dizin.path()), u"1"_s);
        QCOMPARE(hata.size(), 1);
        QVERIFY(QDir().rmdir(yol));
        QVERIFY(QFile::rename(yol + u".yedek"_s, yol));

        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(false); });
        QCOMPARE(durum.last(), (QList<QVariant>{false, u"yok"_s, QString()}));
        QCOMPARE(uygulama.css(), KULLANICI_CSS);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
        QCOMPARE(hata.size(), 1);
        QCOMPARE(QDir(uygulama.klasor).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{u"custom.css"_s});
    }

    // A3-22: Anytype klasörüyle birlikte gitmişse kapatmak yalnız ayarı söndürür: dosya ya da klasör oluşmaz, hata yok.
    void test_anytype_klasoru_yokken_kapatmak_iz_birakmaz()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QVERIFY(QDir(uygulama.klasor).removeRecursively());
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(false); });
        QCOMPARE(durum.last(), (QList<QVariant>{false, u"yok"_s, QString()}));
        QCOMPARE(hata.size(), 0);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
        QVERIFY(QDir(QFileInfo(uygulama.klasor).path()).isEmpty());
    }

    // Çıkış da anahtarı siler: Anytype kaldırılmışken klasörde kalan bölüm sahipsiz bırakılmaz.
    void test_anytype_kaldirilmisken_cikis_kalan_bolumu_cikarir()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS);
        Calisan c(ayarKur(dizin.path()));
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        QVERIFY(QFile::remove(uygulama.klasor + u"/devconfig.json"_s));
        c.yurut([&] { c.servis->cikis(); });
        c.durdur();
        QCOMPARE(uygulama.css(), KULLANICI_CSS);
        QVERIFY(!yaziTipiAnahtari(dizin.path()).has_value());
    }

    // Vekil: seçenek ancak servis uygulayınca değişir; hatası kendi satırında durur, çalışma hatasını (sonHata) ezmez ve
    // sonraki başarılı denemede kalkar.
    void test_vekil_arapca_yazi_tipi()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) {
            a.otomatikBaslat = false;
            a.kendiliginden = false;
            a.ag = anytype::AgKipi::YalnizYerel;
        });
        QSignalSpy hata(&v, &AnytypeVekili::hataOlustu);
        QCOMPARE(v.arapcaYaziTipi(), false);
        QCOMPARE(v.anytypeUygulamasi(), u"yok"_s);
        v.baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(v.anytypeUygulamasi(), u"hazir"_s, 5000);
        QCOMPARE(v.arapcaYaziTipi(), false);
        v.sinamaHata(u"başka bir hata"_s);

        uygulama.cssBoz();
        v.arapcaYaziTipiAyarla(true);
        QTRY_COMPARE_WITH_TIMEOUT(v.arapcaYaziTipiHatasi(), u"Anytype'ın custom.css dosyası okunamadı."_s, 5000);
        QTRY_COMPARE(hata.size(), 2);
        QCOMPARE(v.arapcaYaziTipi(), false);
        QCOMPARE(v.sonHata(), u"başka bir hata"_s);

        QVERIFY(QDir(uygulama.klasor).rmdir(u"custom.css"_s));
        v.arapcaYaziTipiAyarla(true);
        QTRY_COMPARE_WITH_TIMEOUT(v.arapcaYaziTipi(), true, 5000);
        QCOMPARE(v.arapcaYaziTipiHatasi(), QString());
        uygulama.yaz(u"devconfig.json"_s, "{\"disableCss\":true}");
        v.anytypeUygulamasiniYokla();
        QTRY_COMPARE_WITH_TIMEOUT(v.anytypeUygulamasi(), u"cssKapali"_s, 5000);
        v.durdur();
        QCOMPARE(v.arapcaYaziTipi(), false);
        QCOMPARE(v.anytypeUygulamasi(), u"yok"_s);
    }

    // Seçenek bilgisayara aittir: Okur hesabı değişince (hesap verisi silinir, `anytype.` öneki önceki sahibin kasasına kalkar)
    // seçenek de custom.css de değişmez.
    void test_arapca_yazi_tipi_hesap_degisiminde_kalir()
    {
        QTemporaryDir dizin;
        const SahteAnytype uygulama(dizin.path());
        uygulama.yaz(u"custom.css"_s, KULLANICI_CSS);
        {
            Calisan c(ayarKur(dizin.path()));
            c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
        }
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            QVERIFY(d.islem([&] {
                d.hesapVerisiniSil();
                d.durumOnekiSil(u"anytype."_s);
            }));
        }
        QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        c.yurut([&] { c.servis->arapcaYaziTipiniTazele(); });
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"hazir"_s, QString()}));
        QCOMPARE(uygulama.css(), KULLANICI_CSS + okurCss());
    }

    // P46: anahtar zinciri yoksa ifade diske yazılmaz, yalnız bellekte; öbür sırlar dosyaya gider. Anahtar zincirinde geçer.
    void test_bellekte_tutan_sir_deposu()
    {
        QTemporaryDir dizin;
        const QString yol = QDir(dizin.path()).filePath(u"sirlar.json"_s);
        {
            BellekteTutanSirDeposu d(std::make_unique<DosyaSirDeposu>(yol), {u"anytype-ifadesi"_s});
            QCOMPARE(d.tur(), SirTuru::Dosya);
            QVERIFY(!d.kalici(u"anytype-ifadesi"_s));
            QVERIFY(d.kalici(u"anytype-api-anahtari"_s));
            QVERIFY(d.yaz(u"anytype-ifadesi"_s, "bir iki uc"));
            QVERIFY(d.yaz(u"anytype-api-anahtari"_s, "anahtar"));
            QCOMPARE(d.oku(u"anytype-ifadesi"_s).value_or(QByteArray()), QByteArray("bir iki uc"));
            QCOMPARE(sirDosyasiAdlari(dizin.path()), QStringList{u"anytype-api-anahtari"_s});
            QVERIFY(d.sil(u"anytype-ifadesi"_s));
            QVERIFY(!d.oku(u"anytype-ifadesi"_s).has_value());
        }
        {   // önceki sürümün diske yazdığı ifade: bu oturumda bellekten okunur, diskten silinir
            DosyaSirDeposu eski(yol);
            QVERIFY(eski.yaz(u"anytype-ifadesi"_s, "eski ifade"));
            BellekteTutanSirDeposu d(std::make_unique<DosyaSirDeposu>(yol), {u"anytype-ifadesi"_s});
            QCOMPARE(d.oku(u"anytype-ifadesi"_s).value_or(QByteArray()), QByteArray("eski ifade"));
            QVERIFY(!sirDosyasiAdlari(dizin.path()).contains(u"anytype-ifadesi"_s));
            QCOMPARE(d.oku(u"anytype-ifadesi"_s).value_or(QByteArray()), QByteArray("eski ifade"));
        }
        {   // oturum deposu (anahtar zinciri reddetti) da kalıcı değil
            BellekteTutanSirDeposu d(std::make_unique<OturumSirDeposu>(yol), {u"anytype-ifadesi"_s});
            QVERIFY(!d.kalici(u"anytype-ifadesi"_s));
        }
        {   // anahtar zinciri: olduğu gibi geçer
            auto zincir = std::make_unique<SahteZincir>();
            SahteZincir* z = zincir.get();
            BellekteTutanSirDeposu d(std::move(zincir), {u"anytype-ifadesi"_s});
            QVERIFY(d.kalici(u"anytype-ifadesi"_s));
            QVERIFY(d.yaz(u"anytype-ifadesi"_s, "x"));
            QCOMPARE(z->d.value(u"anytype-ifadesi"_s), QByteArray("x"));
        }
    }

    // P46: önceki sürüm ifadeyi sirlar.json'a yazmışsa servis onu bu oturumda kullanır ama diskten siler; sonraki açılışta
    // ifade yoktur ve kurulum "yeniden gir" der. Ayarlar "kaydedilmiyor" der.
    void test_diskteki_eski_ifade_silinir_sonraki_acilista_yeniden_girilir()
    {
        QTemporaryDir dizin;
        const QString kok = dizin.path();
        {
            DosyaSirDeposu sir(QDir(kok).filePath(u"sirlar.json"_s));
            QVERIFY(sir.yaz(u"anytype-ifadesi"_s, "bir iki uc"));
            QVERIFY(sir.yaz(u"cihaz-tokeni"_s, "tok"));
            Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.hesap"_s, u"h"_s);
        }
        {
            Calisan c(ayarKur(kok));
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            c.yurut([&c] { c.servis->ifadeyiYenidenYayinla(); });   // bu oturumda bellekten (P5'in yolu)
            QCOMPARE(yeni.size(), 1);
            QCOMPARE(yeni.first().at(0).toString(), u"bir iki uc"_s);
            QVERIFY(!sirDosyasiAdlari(kok).contains(u"anytype-ifadesi"_s));
            QVERIFY(sirDosyasiAdlari(kok).contains(u"cihaz-tokeni"_s));   // Okur sırlarına dokunulmaz
        }
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(kok).sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; a.kendiliginden = false; });
        v.baslat(kok);
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
        QVERIFY(!v.kurulu());
        QTRY_VERIFY_WITH_TIMEOUT(!v.ifadeKaydediliyor(), 5000);
        QVERIFY(v.ifadeYenidenGirilmeli());
        v.durdur();
        QVERIFY(v.ifadeKaydediliyor());   // servis yokken varsayılan
        QVERIFY(!v.ifadeYenidenGirilmeli());
    }

    // I1: "Hesaptan çık" Anytype'a henüz gitmemiş yerel metni silmez: Defter'in biçimli notları (bekleyen dahil), çakışmada
    // kaybeden "Önceki sürüm"ler ve iş kuyruğu kalır; yeniden girişte gönderilir. Hesaba/alana bağlı anahtarlar gider.
    void test_cikis_onceki_surumleri_ve_defteri_korur()
    {
        QTemporaryDir dizin;
        const QString kok = dizin.path();
        {
            Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.hesap"_s, u"h"_s);
            d.durumYaz(u"anytype.alan"_s, u"a"_s);
            d.durumYaz(u"anytype.esitlenen.k1"_s, u"x"_s);
            d.durumYaz(u"anytype.sayfa.k1"_s, u"s"_s);
            d.durumYaz(u"anytype.defter.n1"_s, u"{\"m\":\"**kalın** not\",\"b\":true}"_s);
            d.durumYaz(u"anytype.onceki.n1.123"_s, u"{\"a\":\"Ev\",\"z\":123,\"m\":\"kaybeden\"}"_s);
            d.durumYaz(u"anytype.kuyruk.000000000007"_s,
                u"{\"tur\":\"not_yaz\",\"anahtar\":\"n1\",\"veri\":{\"kitap\":\"k1\"}}"_s);
        }
        {
            Calisan c(ayarKur(kok));
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::cikis, Qt::BlockingQueuedConnection);
            int boy = -1;
            c.yurut([&] { boy = c.servis->kuyrukBoyu(); });
            QCOMPARE(boy, 1);   // bellekteki kuyruk da kalır
        }
        Depo d(QDir(kok).filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        QStringList kalan;
        for (const auto& [a, v] : d.durumlar(u"anytype."_s))
            kalan << a;
        kalan.sort();
        QCOMPARE(kalan, (QStringList{u"anytype.defter.n1"_s, u"anytype.kuyruk.000000000007"_s, u"anytype.onceki.n1.123"_s}));
    }

    void test_vekil_baslat_durdur()
    {
        QTemporaryDir dizin;
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; });
        QVERIFY(!v.kuruluBelli());
        v.baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
        QVERIFY(!v.kurulu());
        QCOMPARE(v.durum(), AnytypeVekili::Kurulmamis);
        QSignalSpy kuruluSinyali(&v, &AnytypeVekili::kuruluDegisti);
        QElapsedTimer t;
        t.start();
        v.durdur();
        QCOMPARE(kuruluSinyali.size(), 1);   // kuruluBelli true → false bildirilir
        QVERIFY(!v.kuruluBelli());
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        QVERIFY(!v.calisiyor());
    }

    // Çalışan işin yerine gelen yeni veri: başarısız eski iş bayat veriyle yeniden denenmez.
    void test_basarisiz_is_yenisi_varsa_dusurulur()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        auto gorulen = std::make_shared<QList<int>>();
        auto kilit = std::make_shared<QMutex>();
        auto basladi = std::make_shared<std::atomic<bool>>(false);
        c.servis->isleyiciEkle(u"d"_s, [=](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
            const int n = is.veri.value(u"n"_s).toInt();
            {
                QMutexLocker l(kilit.get());
                gorulen->append(n);
            }
            if (n == 1) {
                *basladi = true;
                QEventLoop d;
                QTimer::singleShot(400, &d, &QEventLoop::quit);
                d.exec();
                return false;
            }
            return true;
        });
        c.yurut([&c] { c.servis->sinamaHazirYap(); });
        c.isEkle(u"d"_s, u"k"_s, QJsonObject{{u"n"_s, 1}});
        QTRY_VERIFY_WITH_TIMEOUT(basladi->load(), 3000);
        c.isEkle(u"d"_s, u"k"_s, QJsonObject{{u"n"_s, 2}});   // çalışan işe birleşmez
        QTest::qWait(3500);                                      // bayat işin yeniden deneme süresi (1 sn) geçer
        QMutexLocker l(kilit.get());
        QCOMPARE(*gorulen, (QList<int>{1, 2}));
        l.unlock();
        QCOMPARE(kuyrukKayitlari(dizin.path()).size(), 0);
    }

    // Eşzamanlı iki DosyaSirDeposu örneği (iki iş parçacığı) aynı dosyada birbirinin sırrını silmemeli.
    void test_sir_dosyasi_esanli_yazim()
    {
        QTemporaryDir dizin;
        const QString yol = QDir(dizin.path()).filePath(u"sirlar.json"_s);
        auto yazici = [yol](const QString& ad) {
            DosyaSirDeposu d(yol);
            for (int i = 0; i < 150; ++i)
                d.yaz(ad, QByteArray::number(i));
        };
        QThread a, b;
        std::atomic<int> bitti{0};
        QObject kok;
        QObject* ca = new QObject;
        QObject* cb = new QObject;
        ca->moveToThread(&a);
        cb->moveToThread(&b);
        a.start();
        b.start();
        QMetaObject::invokeMethod(ca, [&] { yazici(u"ad-a"_s); ++bitti; }, Qt::QueuedConnection);
        QMetaObject::invokeMethod(cb, [&] { yazici(u"ad-b"_s); ++bitti; }, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.load(), 2, 30000);
        a.quit(); b.quit(); a.wait(); b.wait();
        delete ca;
        delete cb;
        DosyaSirDeposu d(yol);
        QVERIFY(d.oku(u"ad-a"_s).has_value());
        QVERIFY(d.oku(u"ad-b"_s).has_value());
        QCOMPARE(d.oku(u"ad-a"_s).value(), QByteArray("149"));
        QCOMPARE(d.oku(u"ad-b"_s).value(), QByteArray("149"));
    }

    // İş sürerken gelen cikis ertelenir (iş biter, dizin işten sonra silinir); girisYap reddedilir (hata).
    void test_is_surerken_cikis_ertelenir_girisYap_reddedilir()
    {
        QTemporaryDir dizin;
        const QString kok = dizin.path();
        dosyaYaz(kok + u"/anytype/hesaplar/x/veri.db"_s);
        Calisan c(ayarKur(kok));
        QSignalSpy hatalar(c.servis.get(), &AnytypeServisi::hata);
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        auto basladi = std::make_shared<std::atomic<bool>>(false);
        auto bitti = std::make_shared<std::atomic<bool>>(false);
        auto dizinVardi = std::make_shared<std::atomic<bool>>(false);
        c.servis->isleyiciEkle(u"r"_s, [=](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            *basladi = true;
            QEventLoop d;
            QTimer::singleShot(400, &d, &QEventLoop::quit);
            d.exec();
            *dizinVardi = QFileInfo::exists(kok + u"/anytype"_s);   // cikis yarıda dizini silmemiş olmalı
            *bitti = true;
            return true;
        });
        c.yurut([&c] { c.servis->sinamaHazirYap(); });
        c.isEkle(u"r"_s, u"k"_s, {});
        QTRY_VERIFY_WITH_TIMEOUT(basladi->load(), 3000);
        AnytypeServisi* s = c.servis.get();
        QMetaObject::invokeMethod(s, &AnytypeServisi::cikis, Qt::QueuedConnection);
        QMetaObject::invokeMethod(s, [s] { s->girisYap(u"bir iki uc"_s); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(bitti->load(), 3000);
        QVERIFY(dizinVardi->load());
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(kok + u"/anytype"_s), 3000);   // iş bitince çıkış çalışır
        QTRY_VERIFY_WITH_TIMEOUT(
            !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Kurulmamis, 3000);
        QCOMPARE(hatalar.size(), 1);   // girisYap "meşgul" hatasıyla reddedildi
    }

    void test_kapaniyorken_giris_yok_sayilir()
    {
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        QSignalSpy hatalar(c.servis.get(), &AnytypeServisi::hata);
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.servis->kapanisIste();
        AnytypeServisi* s = c.servis.get();
        c.yurut([s] { s->girisYap(u"bir iki uc"_s); s->hesapOlustur(); s->yenidenDene(); });
        QTest::qWait(200);
        QCOMPARE(hatalar.size(), 0);
        QCOMPARE(durumlar.size(), 0);
    }

    // ---------------------------------------------------------------- motorlu (anytype etiketi)

    // Hesap oluştuktan sonra kurulum başarısız olursa ifade yine gösterilir; sonra yenidenDene ile Hazir olunca
    // kalıcı kuyruk (yeni isEkle olmadan) çalışır.
    void test_kurulum_yarida_kalirsa_ifade_gosterilir_ve_kuyruk_surer()
    {
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        {   // kalıcı iş: servis açılmadan önce
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(u"anytype.kuyruk.000000000001"_s, u"{\"tur\":\"kalici\",\"anahtar\":\"a\",\"veri\":{}}"_s);
        }
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.motorYolu = motorEnv();
        a.motorHazirSn = 60;
        Calisan c(std::move(a));
        auto islendi = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(u"kalici"_s, [islendi](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            ++*islendi;
            return true;
        });
        QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.yurut([&c] { c.servis->sinamaAlaniBozdur(true); });
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(
            !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hata, 240000);
        QCOMPARE(yeni.size(), 1);   // hesap oluştu, sonraki adım düştü: ifade yine de verildi
        const QString ifade = yeni.first().at(0).toString();
        QCOMPARE(ifade.split(u' ', Qt::SkipEmptyParts).size(), 12);
        // Anahtar zinciri yok (dosya deposu): ifade diske yazılmaz (P46); yenidenDene bellektekini kullanır.
        QVERIFY(!sirDosyasiAdlari(dizin.path()).contains(u"anytype-ifadesi"_s));
        QCOMPARE(islendi->load(), 0);
        c.yurut([&c] { c.servis->sinamaAlaniBozdur(false); });
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yenidenDene, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir
                || islendi->load() > 0, 240000);
        QTRY_COMPARE_WITH_TIMEOUT(islendi->load(), 1, 30000);   // isEkle olmadan, durum geçişinden sonra
        QCOMPARE(yeni.size(), 1);                                // yenidenDene ifadeyi yeniden göstermez
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    // C1 / P46: anahtar zinciri yokken (dosya deposu) yeni hesabın ifadesi sirlar.json'a yazılmaz; bu oturumda bellekten
    // yeniden gösterilir (P5); sonraki açılışta kurulu değildir ve "yeniden gir" denir. Anahtar zincirinde kalıcıdır.
    void test_anahtar_zinciri_yokken_ifade_diske_yazilmaz()
    {
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        {
            AnytypeServisi::Ayar a = ayarKur(dizin.path());
            a.motorYolu = motorEnv();
            a.motorHazirSn = 60;
            Calisan c(std::move(a));
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy saklama(c.servis.get(), &AnytypeServisi::ifadeSaklamasi);
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(
                !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
            QCOMPARE(yeni.size(), 1);
            const QString ifade = yeni.first().at(0).toString();
            QCOMPARE(ifade.split(u' ', Qt::SkipEmptyParts).size(), 12);
            QVERIFY(!sirDosyasiAdlari(dizin.path()).contains(u"anytype-ifadesi"_s));
            QTRY_VERIFY(!saklama.isEmpty());
            QCOMPARE(saklama.last().at(0).toBool(), false);   // kalıcı değil
            QCOMPARE(saklama.last().at(1).toBool(), false);   // bu oturumda kurulu: yeniden girmek gerekmez
            c.yurut([&c] { c.servis->ifadeyiYenidenYayinla(); });
            QCOMPARE(yeni.size(), 2);
            QCOMPARE(yeni.last().at(0).toString(), ifade);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
            QVERIFY(!sirDosyasiAdlari(dizin.path()).contains(u"anytype-ifadesi"_s));
        }
        {   // sonraki açılış: ifade yok, hesap vardı → yeniden gir
            AnytypeVekili v(nullptr);
            v.sirDeposuFabrikasiAyarla(ayarKur(dizin.path()).sirFabrikasi);
            v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; a.kendiliginden = false; });
            v.baslat(dizin.path());
            QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 5000);
            QVERIFY(!v.kurulu());
            QTRY_VERIFY_WITH_TIMEOUT(v.ifadeYenidenGirilmeli(), 5000);
            QVERIFY(!v.ifadeKaydediliyor());
            v.durdur();
        }
        {   // anahtar zinciri varken ifade kalıcıdır
            QTemporaryDir d2;
            auto ortak = std::make_shared<SahteZincir>();
            struct Paylasilan : SirDeposu {
                std::shared_ptr<SahteZincir> z;
                SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
                bool yaz(const QString& k, const QByteArray& v) override { return z->yaz(k, v); }
                std::optional<QByteArray> oku(const QString& k) override { return z->oku(k); }
                bool sil(const QString& k) override { return z->sil(k); }
            };
            AnytypeServisi::Ayar a = ayarKur(d2.path());
            a.motorYolu = motorEnv();
            a.motorHazirSn = 60;
            a.sirFabrikasi = [ortak](const QString&) -> std::unique_ptr<SirDeposu> {
                auto p = std::make_unique<Paylasilan>();
                p->z = ortak;
                return p;
            };
            Calisan c(std::move(a));
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(
                !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
            QCOMPARE(yeni.size(), 1);
            QCOMPARE(QString::fromUtf8(ortak->d.value(u"anytype-ifadesi"_s)), yeni.first().at(0).toString());
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }
    }

    // Dal düzeltmesi m2 (Aşama 2 Görev 1, Step 0b): anahtar zinciri olmayan makinede ifade sırda tutulmaz (P46), ikinci
    // açılışta kullanıcı 12 kelimeyi yeniden girer. Diskteki API anahtarı bu hesabındır (`anytype.hesap`): yeniden
    // kullanılır, motorda yeni bir uygulama bağlantısı (AccountLocalLinkCreateApp) üretilmez, saklı anahtar değişmez.
    void test_ikinci_acilista_yeni_anahtar_uretilmez()
    {
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto ayar = [&] {
            AnytypeServisi::Ayar a = ayarKur(dizin.path());
            a.motorYolu = motorEnv();
            a.motorHazirSn = 60;
            return a;
        };
        auto sakliAnahtar = [&] {
            DosyaSirDeposu sir(QDir(dizin.path()).filePath(u"sirlar.json"_s));
            return sir.oku(u"anytype-api-anahtari"_s).value_or(QByteArray());
        };
        QString ifade;
        QByteArray anahtar;
        {
            Calisan c(ayar());
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(
                !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
            QCOMPARE(yeni.size(), 1);
            ifade = yeni.first().at(0).toString();
            int baglanti = -1;
            c.yurut([&] { baglanti = c.servis->sinamaUygulamaBaglantisi(); });
            QCOMPARE(baglanti, 1);
            anahtar = sakliAnahtar();
            QVERIFY(!anahtar.isEmpty());
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }
        for (int acilis = 2; acilis <= 3; ++acilis) {
            Calisan c(ayar());
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), [s = c.servis.get(), ifade] { s->girisYap(ifade); },
                Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(
                !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
            int baglanti = -1;
            c.yurut([&] { baglanti = c.servis->sinamaUygulamaBaglantisi(); });
            QVERIFY2(baglanti == 0, qPrintable(u"%1. açılışta %2 uygulama bağlantısı"_s.arg(acilis).arg(baglanti)));
            QVERIFY(sakliAnahtar() == anahtar);   // değeri yazdırılmaz
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }
    }

    void test_gercek_motor_giris()
    {
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        auto ayar = [&] {
            AnytypeServisi::Ayar a = ayarKur(dizin.path());
            a.motorYolu = motorEnv();
            a.motorHazirSn = 60;
            return a;
        };
        // Alan/tür/özellikleri motordan okuyan iş: sonuç paylaşılan değişkene.
        struct Bulgu {
            QMutex kilit;
            QString alanId;
            int kitaplarAlani = 0, kitapTuru = 0;
            QStringList ozellikler;
            QStringList gizliOzellikler;
            QStringList durumSecenekleri;   // okur_durum'un seçenek adları (okuma şeması, Aşama 3)
            bool bitti = false;
        };
        auto denetle = [](std::shared_ptr<Bulgu> b) {
            return [b](anytype::AnytypeIstemcisi& i, const AnytypeIsi& is, QString* hata) {
                const QString alan = is.veri.value(u"alan"_s).toString();
                QMutexLocker l(&b->kilit);
                const auto alanlar = i.istek("GET", u"/v2/spaces"_s, std::nullopt, hata);
                if (!alanlar)
                    return false;
                for (const QJsonValue& v : alanlar->value(u"data"_s).toArray())
                    if (v.toObject().value(u"name"_s).toString() == u"Kitaplar"_s)
                        ++b->kitaplarAlani;
                const QString enc = QString::fromLatin1(QUrl::toPercentEncoding(alan));
                const auto turler = i.istek("GET", u"/v2/spaces/"_s + enc + u"/types"_s, std::nullopt, hata,
                    {{u"limit"_s, u"200"_s}});
                if (!turler)
                    return false;
                for (const QJsonValue& v : turler->value(u"data"_s).toArray())
                    if (v.toObject().value(u"key"_s).toString() == u"okur_kitap"_s)
                        ++b->kitapTuru;
                const auto oz = i.istek("GET", u"/v2/spaces/"_s + enc + u"/properties"_s, std::nullopt, hata,
                    {{u"limit"_s, u"200"_s}});
                if (!oz)
                    return false;
                for (const QJsonValue& p : oz->value(u"data"_s).toArray())
                    b->ozellikler << p.toObject().value(u"key"_s).toString();
                const auto secenekler = i.istek("GET", u"/v2/spaces/"_s + enc + u"/properties/okur_durum/options"_s, std::nullopt, hata);
                if (!secenekler)
                    return false;
                for (const QJsonValue& p : secenekler->value(u"data"_s).toArray())
                    b->durumSecenekleri << p.toObject().value(u"name"_s).toString();
                b->durumSecenekleri.sort();
                b->alanId = alan;
                b->bitti = true;
                return true;
            };
        };

        QString ifade, alanId, turId;
        {
            Calisan c(ayar());
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(
                !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
            QCOMPARE(yeni.size(), 1);
            ifade = yeni.first().at(0).toString();
            QCOMPARE(ifade.split(u' ', Qt::SkipEmptyParts).size(), 12);
            {
                DosyaSirDeposu sir(QDir(dizin.path()).filePath(u"sirlar.json"_s));
                QVERIFY(!sir.oku(u"anytype-ifadesi"_s).has_value());   // P46: anahtar zinciri yok, yalnız bellekte
                QVERIFY(sir.oku(u"anytype-api-anahtari"_s).has_value());
            }
            {
                Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
                QVERIFY(d.ac());
                alanId = d.durum(u"anytype.alan"_s).value_or(QString());
                turId = d.durum(u"anytype.tur.kitap"_s).value_or(QString());
                QVERIFY(!alanId.isEmpty());
                QVERIFY(!turId.isEmpty());
                QVERIFY(d.durum(u"anytype.hesap"_s).has_value());
                QVERIFY(d.durum(u"anytype.ozellik.okur_kitap_kimligi"_s).has_value());
                QVERIFY(d.durum(u"anytype.ozellik.okur_esleme"_s).has_value());
                // Okuma şeması (C8): alan bu cihazda açıldı, kapı açık → Durum özelliği giriş anında oluşturuldu.
                QCOMPARE(d.durum(u"anytype.ozellik.okur_durum"_s).value_or(QString()), u"okur_durum"_s);
                QCOMPARE(d.durum(u"anytype.sema.surum"_s).value_or(QString()), u"3"_s);
            }
            bool okumaHazir = false;
            c.yurut([&] { okumaHazir = c.servis->okumaSemasiHazir(); });
            QVERIFY(okumaHazir);
            auto b = std::make_shared<Bulgu>();
            c.servis->isleyiciEkle(u"denetle"_s, denetle(b));
            c.isEkle(u"denetle"_s, u"1"_s, QJsonObject{{u"alan"_s, alanId}});
            QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(&b->kilit); return b->bitti; }(), 30000);
            QCOMPARE(b->kitaplarAlani, 1);
            QCOMPARE(b->kitapTuru, 1);
            for (const char* k : {"okur_kitap_kimligi", "okur_yazar", "okur_ilerleme", "okur_baslama", "okur_son_okuma",
                     "okur_bitirme", "okur_okuma_sayisi", "okur_favori", "okur_not_sayisi", "okur_vurgu_sayisi",
                     "okur_yer_imi_sayisi", "okur_kelime_sayisi", "okur_esleme"})
                QVERIFY2(b->ozellikler.contains(QString::fromLatin1(k)), k);
            for (int i = 1; i < anytype::EslemeKaydi::PARCA_SAYISI; ++i)
                QVERIFY(b->ozellikler.contains(anytype::EslemeKaydi::parcaAnahtari(i)));
            QCOMPARE(b->ozellikler.count(u"okur_durum"_s), 1);
            QCOMPARE(b->durumSecenekleri, (QStringList{u"Bitti"_s, u"Okunuyor"_s}));
            // motor.log 0600
            const QFileInfo log(dizin.path() + u"/anytype/motor.log"_s);
            QVERIFY(log.exists());
            const auto diger = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther | QFileDevice::ExeOwner;
            QVERIFY(log.permissions().testFlags(QFileDevice::ReadOwner | QFileDevice::WriteOwner));
            QVERIFY(!(log.permissions() & diger));   // 0600
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }

        // Aynı veriyle yeniden giriş: aynı alan/tür bulunur, yenisi oluşturulmaz.
        {
            AnytypeServisi::Ayar a = ayar();
            Calisan c(std::move(a));
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            QMetaObject::invokeMethod(c.servis.get(), [s = c.servis.get(), ifade] { s->girisYap(ifade); },
                Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(
                !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
            QCOMPARE(yeni.size(), 0);
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            QCOMPARE(d.durum(u"anytype.alan"_s).value_or(QString()), alanId);
            QCOMPARE(d.durum(u"anytype.tur.kitap"_s).value_or(QString()), turId);
            auto b = std::make_shared<Bulgu>();
            c.servis->isleyiciEkle(u"denetle"_s, denetle(b));
            c.isEkle(u"denetle"_s, u"2"_s, QJsonObject{{u"alan"_s, alanId}});
            QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(&b->kilit); return b->bitti; }(), 30000);
            QCOMPARE(b->kitaplarAlani, 1);
            QCOMPARE(b->kitapTuru, 1);
            // Durum yeniden oluşturulmadı; seçenekleri duruyor, okuma şeması hazır.
            QCOMPARE(b->ozellikler.count(u"okur_durum"_s), 1);
            QCOMPARE(b->durumSecenekleri, (QStringList{u"Bitti"_s, u"Okunuyor"_s}));
            bool okumaHazir = false;
            c.yurut([&] { okumaHazir = c.servis->okumaSemasiHazir(); });
            QVERIFY(okumaHazir);
            QCOMPARE(d.durum(u"anytype.sema.surum"_s).value_or(QString()), u"3"_s);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }
    }

    void test_kitap_sayfasi_isi_parcalara_bolunur()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        const QString kitap = u"herkul:risale:sozler"_s;
        const QString hlc = u"1765000000000-0000-sinama"_s;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.motorYolu = motorEnv();
        a.motorHazirSn = 60;
        a.sayfaBlokButcesi = 60;   // Sözler 1.–2. Söz: 140 kitap metni bloğu → 3 iş
        Calisan c(std::move(a));
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(
            !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            Isaret i;
            i.anahtar = u"11111111-1111-4111-8111-111111111111"_s;
            i.kitap = kitap;
            i.bolum = 0;
            i.bas = 10;
            i.son = 40;
            i.notMetni = u"Bir not"_s;
            i.olusturma = 1765000000000;
            d.yerelYaz(u"not"_s, i.anahtar, i.belge(), hlc);
            for (int b : {0, 1})
                d.yerelYaz(u"okunan_bolum"_s, kitap + u":"_s + QString::number(b),
                    QJsonObject{{u"bookId"_s, kitap}, {u"bolum"_s, b}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc);
        }
        c.isEkle(KITAP_SAYFASI_ISI, kitap, {});
        auto bitti = [&] {
            int boy = -1, sayi = 0;
            c.yurut([&] {
                boy = c.servis->kuyrukBoyu();
                sayi = c.servis->sinamaSayfaIsiSayisi();
            });
            return boy == 0 && sayi > 0;
        };
        QTRY_VERIFY_WITH_TIMEOUT(bitti(), 60000);
        int sayi = 0;
        c.yurut([&] { sayi = c.servis->sinamaSayfaIsiSayisi(); });
        QCOMPARE(sayi, 3);   // bütçe dolunca iş yeniden kuyruğa girdi, sonunda tamam
        // Sayfa tam: yeni bir hesap işlem üretmez.
        struct Sonuc {
            QMutex kilit;
            bool bitti = false;
            int islem = -1, bolum = 0;
        };
        auto sonuc = std::make_shared<Sonuc>();
        const QString vd = dizin.path();
        c.servis->isleyiciEkle(u"denetle"_s, [sonuc, vd, kitap](anytype::AnytypeIstemcisi& ist, const AnytypeIsi& is, QString* hata) {
            Depo d(QDir(vd).filePath(u"kelam.sqlite"_s));
            if (!d.ac()) return false;
            const QString alan = d.durum(u"anytype.alan"_s).value_or(QString());
            const QString sayfa = d.durum(u"anytype.sayfa."_s + kitap).value_or(QString());
            Kulliyat k(Kaynaklar::herkulKoku());
            const auto v = anytype::SayfaYazici::kitapVerisi(d, k, kitap, hata);
            const auto o = ist.nesneOku(alan, sayfa, hata);
            if (!v || !o) return false;
            const QJsonObject oz = o->value(u"properties"_s).toObject();
            const auto plan = anytype::planla(v->kitap, v->bolumler, v->okunan, v->isaretler, v->yerImleri);
            anytype::IcerikKaynagi ic;
            ic.bolum = [&v](int i) -> const Bolum* { return i >= 0 && i < v->bolumler.size() ? &v->bolumler[i] : nullptr; };
            ic.notIcerigi = [](const QString&) { return std::optional<anytype::NotIcerigi>(); };
            const auto y = anytype::SayfaYazici::hesapla(plan,
                anytype::EslemeKaydi::parcalardan(oz), o->value(u"blocks"_s).toArray(), ic, oz);
            QMutexLocker l(&sonuc->kilit);
            sonuc->islem = int(y.islemler.size());
            sonuc->bolum = int(plan.bolumler.size());
            sonuc->bitti = true;
            Q_UNUSED(is);
            return true;
        });
        c.isEkle(u"denetle"_s, u"1"_s, {});
        QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(&sonuc->kilit); return sonuc->bitti; }(), 30000);
        QVERIFY(sonuc->bolum >= 2);
        QCOMPARE(sonuc->islem, 0);

        // Okuma özellikleri ve Durum (Aşama 3): okuma şeması hazırken (alan bu cihazda açıldı) sayfa Durum'la yazılır; hazır
        // değilken yazılan sayfada Durum olmaz, öbür özellikler olur; şema hazır olunca sonraki yazım Durum'u ekler.
        struct Ozellikler {
            QMutex kilit;
            QHash<QString, QJsonObject> sayfa;   // kitap → sayfanın özellikleri
        };
        auto okunan = std::make_shared<Ozellikler>();
        c.servis->isleyiciEkle(u"ozellik-oku"_s, [okunan, vd](anytype::AnytypeIstemcisi& ist, const AnytypeIsi& is, QString* hata) {
            Depo d(QDir(vd).filePath(u"kelam.sqlite"_s));
            if (!d.ac()) return false;
            const auto o = ist.nesneOku(d.durum(u"anytype.alan"_s).value_or(QString()),
                d.durum(u"anytype.sayfa."_s + is.veri.value(u"kitap"_s).toString()).value_or(QString()), hata);
            if (!o) return false;
            QMutexLocker l(&okunan->kilit);
            okunan->sayfa.insert(is.anahtar, o->value(u"properties"_s).toObject());
            return true;
        });
        const auto ozellikleriOku = [&](const QString& k, const QString& ad) {
            c.isEkle(u"ozellik-oku"_s, ad, QJsonObject{{u"kitap"_s, k}});
            const bool geldi = QTest::qWaitFor([&] { QMutexLocker l(&okunan->kilit); return okunan->sayfa.contains(ad); }, 30000);
            QMutexLocker l(&okunan->kilit);
            return geldi ? okunan->sayfa.value(ad) : QJsonObject{{u"hata"_s, true}};
        };
        QJsonObject oz = ozellikleriOku(kitap, u"1"_s);
        QCOMPARE(oz.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Okunuyor"_s}));
        QCOMPARE(oz.value(u"okur_not_sayisi"_s).toInt(), 1);
        QVERIFY(oz.contains(u"okur_ilerleme"_s));
        const QString ikinci = u"herkul:risale:muhakemat"_s;
        {
            Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.yerelYaz(u"okunan_bolum"_s, ikinci + u":0"_s,
                QJsonObject{{u"bookId"_s, ikinci}, {u"bolum"_s, 0}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc);
        }
        const auto sayfaYaz = [&](const QString& k) {
            int once = 0;
            c.yurut([&] { once = c.servis->sinamaSayfaIsiSayisi(); });
            c.isEkle(KITAP_SAYFASI_ISI, k, {});
            return QTest::qWaitFor([&] {
                int boy = -1, sayi = 0;
                c.yurut([&] {
                    boy = c.servis->kuyrukBoyu();
                    sayi = c.servis->sinamaSayfaIsiSayisi();
                });
                return boy == 0 && sayi > once;
            }, 120000);
        };
        c.yurut([&] { c.servis->sinamaOkumaSemasi(false); });
        QVERIFY(sayfaYaz(ikinci));
        oz = ozellikleriOku(ikinci, u"2"_s);
        QVERIFY(!oz.contains(u"hata"_s));
        QVERIFY2(!oz.contains(u"okur_durum"_s) || oz.value(u"okur_durum"_s).toArray().isEmpty(),
            qPrintable(QString::fromUtf8(QJsonDocument(QJsonArray{oz.value(u"okur_durum"_s)}).toJson())));
        QVERIFY(oz.contains(u"okur_ilerleme"_s));
        QCOMPARE(oz.value(u"okur_kitap_kimligi"_s).toString(), ikinci);
        c.yurut([&] { c.servis->sinamaOkumaSemasi(true); });
        QVERIFY(sayfaYaz(ikinci));
        oz = ozellikleriOku(ikinci, u"3"_s);
        QCOMPARE(oz.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Okunuyor"_s}));

        // Sayfanın kaydı daha yeni bir Okur'dan (s:2): iş yazmaz, kuyrukta kalır; kullanıcıya bir kez "Okur'u
        // güncelle" denir. İş her 120 sn'de yeniden denenmez (bütün sayfayı okurdu): yeni veri gelene dek bekler.
        auto bozuldu = std::make_shared<std::atomic<bool>>(false);
        c.servis->isleyiciEkle(u"surum"_s, [bozuldu, vd, kitap](anytype::AnytypeIstemcisi& ist, const AnytypeIsi&, QString* hata) {
            Depo d(QDir(vd).filePath(u"kelam.sqlite"_s));
            if (!d.ac()) return false;
            const QString alan = d.durum(u"anytype.alan"_s).value_or(QString());
            const QString sayfa = d.durum(u"anytype.sayfa."_s + kitap).value_or(QString());
            const bool tamam = ist.yamala(alan, sayfa,
                                      QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s},
                                          {u"set"_s, QJsonObject{{u"okur_esleme"_s, u"{\"s\":4}"_s}}}}},
                                      hata)
                                   .has_value();
            *bozuldu = tamam;
            return tamam;
        });
        c.isEkle(u"surum"_s, u"1"_s, {});
        QTRY_VERIFY_WITH_TIMEOUT(bozuldu->load(), 30000);
        QSignalSpy hatalar(c.servis.get(), &AnytypeServisi::hata);
        int once = 0;
        c.yurut([&] { once = c.servis->sinamaSayfaIsiSayisi(); });
        c.isEkle(KITAP_SAYFASI_ISI, kitap, {});
        auto denemeSayisi = [&] {
            int n = 0;
            c.yurut([&] { n = c.servis->sinamaSayfaIsiSayisi(); });
            return n - once;
        };
        QTRY_VERIFY_WITH_TIMEOUT(denemeSayisi() >= 1, 30000);
        QTest::qWait(2500);   // olağan geri çekilmede 1 sn sonra yeniden denenirdi
        QCOMPARE(denemeSayisi(), 1);
        c.isEkle(KITAP_SAYFASI_ISI, kitap, {});   // yeni veri: hemen yeniden denenir
        QTRY_VERIFY_WITH_TIMEOUT(denemeSayisi() >= 2, 30000);
        QTest::qWait(500);
        QCOMPARE(hatalar.size(), 1);
        QVERIFY(hatalar.first().at(0).toString().endsWith(u"için Okur'u güncelle."_s));
        int boy = -1;
        c.yurut([&] { boy = c.servis->kuyrukBoyu(); });
        QCOMPARE(boy, 1);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    void test_surerken_gelen_isin_verisi_ezilmez()
    {
        // İş sürerken aynı anahtarla yeni veri geldi; işin kalanı (devamEkle) onu eski metinle ezmez.
        QTemporaryDir dizin;
        auto gorulen = std::make_shared<QStringList>();
        auto kilit = std::make_shared<QMutex>();
        Calisan c(ayarKur(dizin.path()));
        AnytypeServisi* s = c.servis.get();
        c.servis->isleyiciEkle(u"d"_s, [=](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
            const QString m = is.veri.value(u"metin"_s).toString();
            {
                QMutexLocker l(kilit.get());
                *gorulen << m;
            }
            if (m == u"eski"_s) {
                s->isEkle({u"d"_s, is.anahtar, QJsonObject{{u"metin"_s, u"yeni"_s}}});
                s->devamEkle(is);
            } else if (m == u"tek"_s) {
                s->devamEkle({u"d"_s, is.anahtar, QJsonObject{{u"metin"_s, u"kalan"_s}}});   // bekleyen yok: eklenir
            }
            return true;
        });
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        c.isEkle(u"d"_s, u"1"_s, QJsonObject{{u"metin"_s, u"eski"_s}});
        c.isEkle(u"d"_s, u"2"_s, QJsonObject{{u"metin"_s, u"tek"_s}});
        auto liste = [&] {
            QMutexLocker l(kilit.get());
            return *gorulen;
        };
        QTRY_COMPARE_WITH_TIMEOUT(liste().size(), 4, 10000);
        QTest::qWait(100);
        QVERIFY(liste().contains(u"yeni"_s));
        QVERIFY(liste().contains(u"kalan"_s));
        QCOMPARE(liste().count(u"eski"_s), 1);
    }

    void test_not_yaz_sozlesmesi_denetlenir()
    {
        // Kaydı hiç yazılmamış not ve kitabı bilinmeyen silme: sayfaya dokunulmaz, iş uyarıyla düşer.
        QTemporaryDir dizin;
        Calisan c(ayarKur(dizin.path()));
        Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        d.durumYaz(u"cihaz.kurulum"_s, u"sinama"_s);
        d.durumYaz(u"anytype.alan"_s, u"alan"_s);
        Hlc hlc(u"sinama"_s, [] { return QDateTime::currentMSecsSinceEpoch(); });
        Isaret i;
        i.anahtar = u"silinen"_s;
        i.kitap = u"k"_s;
        i.notMetni = u"x"_s;
        d.yerelYaz(u"not"_s, i.anahtar, i.belge(), hlc.damga());
        d.yerelSil(u"not"_s, i.anahtar, hlc.damga());
        QString kitap, hata;
        using D = AnytypeServisi;
        QVERIFY(!D::notIsiGecerli(d, {NOT_YAZ_ISI, u"yok"_s, QJsonObject{{u"metin"_s, u"a"_s}, {u"kitap"_s, u"k"_s}}}, &kitap, &hata));
        QVERIFY2(hata.contains(u"kayıt"_s), qPrintable(hata));
        QVERIFY(!D::notIsiGecerli(d, {NOT_YAZ_ISI, u"silinen"_s, QJsonObject{{u"metin"_s, QString()}}}, &kitap, &hata));
        QVERIFY2(hata.contains(u"kitap"_s), qPrintable(hata));
        QVERIFY(D::notIsiGecerli(d, {NOT_YAZ_ISI, u"silinen"_s, QJsonObject{{u"metin"_s, QString()}, {u"kitap"_s, u"k"_s}}}, &kitap, &hata));
        QCOMPARE(kitap, u"k"_s);
        // Kayıt canlıysa kitap kayıttandır.
        i.anahtar = u"canli"_s;
        d.yerelYaz(u"not"_s, i.anahtar, i.belge(), hlc.damga());
        QVERIFY(D::notIsiGecerli(d, {NOT_YAZ_ISI, u"canli"_s, QJsonObject{{u"metin"_s, u"x"_s}, {u"kitap"_s, u"başka"_s}}}, &kitap, &hata));
        QCOMPARE(kitap, u"k"_s);
    }

    void test_not_isleri_iki_yonlu()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        const QString kitap = u"herkul:risale:sozler"_s;
        const QString n1 = u"11111111-1111-4111-8111-111111111111"_s;
        const QString n2 = u"22222222-2222-4222-8222-222222222222"_s;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.motorYolu = motorEnv();
        a.motorHazirSn = 60;
        Calisan c(std::move(a));
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        QSignalSpy degisenler(c.servis.get(), &AnytypeServisi::notlarDegisti);
        QSignalSpy defterler(c.servis.get(), &AnytypeServisi::defterDegisti);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(
            !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir, 240000);
        Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        d.durumYaz(u"cihaz.kurulum"_s, u"sinama"_s);
        Hlc hlc(u"sinama"_s, [] { return QDateTime::currentMSecsSinceEpoch(); });
        auto notYaz = [&](const QString& n, int bas, const QString& metin) {
            Isaret i;
            i.anahtar = n;
            i.kitap = kitap;
            i.bolum = 0;
            i.bas = bas;
            i.son = bas + 30;
            i.notMetni = metin;
            i.olusturma = 1765000000000;
            if (const auto k = d.kayit(u"not"_s, n)) hlc.gozlem(k->hlc);
            d.yerelYaz(u"not"_s, n, i.belge(), hlc.damga());
        };
        auto notu = [&](const QString& n) {
            const auto k = d.kayit(u"not"_s, n);
            return k && k->doc ? k->doc->value(u"note"_s).toString() : u"<silinmiş>"_s;
        };
        auto bekle = [&] {
            c.yurut([] {});   // kuyruklu isEkle'ler geçsin
            auto bos = [&] {
                int boy = -1;
                c.yurut([&] { boy = c.servis->kuyrukBoyu(); });
                return boy == 0;
            };
            return QTest::qWaitFor(bos, 120000);
        };
        notYaz(n1, 10, u"Bir not"_s);
        d.yerelYaz(u"okunan_bolum"_s, kitap + u":0"_s,
            QJsonObject{{u"bookId"_s, kitap}, {u"bolum"_s, 0}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc.damga());
        c.isEkle(KITAP_SAYFASI_ISI, kitap, {});
        QVERIFY(bekle());
        QCOMPARE(d.durum(u"anytype.sayfa.yetim."_s + kitap), std::optional<QString>(u""_s));   // iz kapandı

        // Anytype'ta `update_block` → kitap_cek → not.note; Okur'dan yeniden yazım gitmez.
        struct Goz {
            QMutex kilit;
            QString etag;
            QStringList notlar;
            bool kayitGuncel = false;   // kayıttaki özet sayfadaki bloklarınki (kayıt yazılmış)
        };
        auto goz = std::make_shared<Goz>();
        const QString vd = dizin.path();
        auto kaydiOku = [vd, kitap](anytype::AnytypeIstemcisi& ist, QString* hata) {
            Depo dd(QDir(vd).filePath(u"kelam.sqlite"_s));
            dd.ac();
            const QString alan = dd.durum(u"anytype.alan"_s).value_or(QString());
            const QString sayfa = dd.durum(u"anytype.sayfa."_s + kitap).value_or(QString());
            return std::tuple{alan, sayfa, ist.nesneOku(alan, sayfa, hata)};
        };
        c.servis->isleyiciEkle(u"anytypeta"_s, [kaydiOku](anytype::AnytypeIstemcisi& ist, const AnytypeIsi& is, QString* hata) {
            const auto [alan, sayfa, o] = kaydiOku(ist, hata);
            if (!o) return false;
            const auto k = anytype::EslemeKaydi::parcalardan(o->value(u"properties"_s).toObject());
            QJsonObject op = is.veri;
            op[u"id"_s] = k.notlar.value(is.anahtar).bloklar.value(0);
            return ist.yamala(alan, sayfa, QJsonArray{op}, hata).has_value();
        });
        c.servis->isleyiciEkle(u"bak"_s, [goz, kaydiOku](anytype::AnytypeIstemcisi& ist, const AnytypeIsi& is, QString* hata) {
            const auto [alan, sayfa, o] = kaydiOku(ist, hata);
            if (!o) return false;
            const auto k = anytype::EslemeKaydi::parcalardan(o->value(u"properties"_s).toObject());
            QMutexLocker l(&goz->kilit);
            goz->etag = o->value(u"etag"_s).toString();
            goz->notlar.clear();
            QJsonArray bloklar;
            for (const QJsonValue& v : o->value(u"blocks"_s).toArray())
                if (k.notlar.value(is.anahtar).bloklar.contains(v.toObject().value(u"id"_s).toString())) {
                    goz->notlar << v.toObject().value(u"type"_s).toString() + u'|' + v.toObject().value(u"text"_s).toString();
                    bloklar << v;
                }
            goz->kayitGuncel = k.notlar.value(is.anahtar).ozet == anytype::NotBloklari::ozet(bloklar);
            return true;
        });
        c.isEkle(u"anytypeta"_s, n1,
            QJsonObject{{u"op"_s, u"update_block"_s}, {u"set"_s, QJsonObject{{u"text"_s, u"Bir **yeni** not"_s}}}});
        QVERIFY(bekle());
        c.isEkle(KITAP_CEK_ISI, kitap, {});
        QVERIFY(bekle());
        QCOMPARE(notu(n1), u"Bir yeni not"_s);
        // A2-32 N1: Anytype'tan Okur'a yazan yolun (b.yaz) damgası hlc.son'da: yeniden açılışta Hlc bu damganın altına inmez.
        QVERIFY2(d.durum(u"hlc.son"_s).value_or(QString()) >= d.kayit(u"not"_s, n1)->hlc,
                 qPrintable(d.durum(u"hlc.son"_s).value_or(u"(yok)"_s)));
        // Defter'in yerel kaydı: biçimli metin ve sayfada metni olan bölümler.
        namespace dk = anytype::defter_kaydi;
        QCOMPARE(dk::notOku(d, n1), (std::optional(anytype::DefterNotu{u"Bir **yeni** not"_s, false, false})));
        QCOMPARE(dk::oku(d, kitap).okunan, QSet<int>{0});
        QTRY_VERIFY(!defterler.isEmpty());
        QCOMPARE(defterler.last().at(0).toString(), kitap);
        QTRY_COMPARE(degisenler.size(), 1);
        QCOMPARE(degisenler[0].at(0).toString(), kitap);
        QCOMPARE(degisenler[0].at(1).toStringList(), QStringList{n1});
        QVERIFY(d.gidenSayisi() > 0);
        c.isEkle(u"bak"_s, n1, {});
        QVERIFY(bekle());
        const QString etag = goz->etag;
        QCOMPARE(goz->notlar, QStringList{u"paragraph|Bir **yeni** not"_s});
        c.isEkle(KITAP_CEK_ISI, kitap, {});
        c.isEkle(u"bak"_s, n1, {});
        QVERIFY(bekle());
        QVERIFY(!etag.isEmpty());
        QCOMPARE(goz->etag, etag);   // sayfaya hiçbir şey yazılmadı
        QCOMPARE(degisenler.size(), 1);

        // not_yaz: sayfadaki not düzenlenir; sayfada olmayan not biçimiyle eklenir.
        notYaz(n1, 10, u"Madde\nson"_s);
        c.isEkle(NOT_YAZ_ISI, n1, QJsonObject{{u"metin"_s, u"- Madde\n**son**"_s}});
        notYaz(n2, 200, u"İkinci"_s);
        c.isEkle(NOT_YAZ_ISI, n2, QJsonObject{{u"metin"_s, u"> İkinci"_s}, {u"kitap"_s, kitap}});
        c.isEkle(u"bak"_s, n1, {});
        QVERIFY(bekle());
        QCOMPARE(goz->notlar, (QStringList{u"bulleted_list_item|Madde"_s, u"paragraph|**son**"_s}));
        c.isEkle(u"bak"_s, n2, {});
        QVERIFY(bekle());
        QCOMPARE(goz->notlar, QStringList{u"quote|İkinci"_s});

        // Yazma kapısı uçtan uca (A2-22/A2-28): çevrimdışıyken düzenlenen not sayfaya gitmez, kuyrukta bekler; bağlanınca da
        // Anytype'ın bu açılıştaki ilk eşitlemesi (gerçek motordan yoklanır) ve Okur'un ilk çekmesi bitmeden gitmez; sonra sayfada.
        {
            const auto kuyrukBoyu = [&] {
                int boy = -1;
                c.yurut([&] { boy = c.servis->kuyrukBoyu(); });
                return boy;
            };
            c.yurut([&] { c.servis->sinamaCevrimdisi(true); });
            notYaz(n2, 200, u"Yolda yazıldı"_s);
            c.isEkle(NOT_YAZ_ISI, n2, QJsonObject{{u"metin"_s, u"Yolda yazıldı"_s}, {u"kitap"_s, kitap}});
            QTest::qWait(1500);
            QCOMPARE(kuyrukBoyu(), 1);
            QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
            c.yurut([&] {
                c.servis->sinamaYazmaKapisi(false, false);
                c.servis->sinamaCevrimdisi(false);
            });
            // Kapı önce 2'ye iner; gerçek motorun yoklaması bunu hemen 3'e çevirebilir: geçmişte görülmesi yeter (son değer yarışır).
            const auto goruldu = [&kapi](int n) {
                return std::any_of(kapi.cbegin(), kapi.cend(), [n](const QList<QVariant>& a) { return a.at(0).toInt() == n; });
            };
            QTRY_VERIFY(goruldu(2));
            // Anytype'ın eşitlemesi gerçek motordan yoklanıp biter; Okur'un çekmesi bitmediği için iş yine bekler.
            QTRY_COMPARE_WITH_TIMEOUT(kapi.last().at(0).toInt(), 3, 20000);
            QCOMPARE(kuyrukBoyu(), 1);
            c.yurut([&] { c.servis->okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti); });
            c.isEkle(u"bak"_s, n2, {});
            QVERIFY(bekle());
            QCOMPARE(goz->notlar, QStringList{u"paragraph|Yolda yazıldı"_s});
        }

        // Defter yazdı, iş eklenemeden kapandı: metinsiz iş saklı biçimli metni gönderir; saklanan eski hâl notun altına eklenir.
        notYaz(n1, 10, u"Madde\nson söz"_s);
        dk::notYaz(d, n1, {u"- Madde\n**son** söz"_s, false, true});
        dk::oncekiYaz(d, n1, {QString(), u"başka cihaz"_s, 1765000000000, u"telefondaki"_s});
        c.isEkle(NOT_YAZ_ISI, n1, QJsonObject{{u"kitap"_s, kitap}});
        c.isEkle(u"bak"_s, n1, {});
        QVERIFY(bekle());
        QCOMPARE(goz->notlar, (QStringList{u"bulleted_list_item|Madde"_s, u"paragraph|**son** söz"_s}));
        QCOMPARE(dk::notOku(d, n1), (std::optional(anytype::DefterNotu{u"- Madde\n**son** söz"_s, false, false})));
        QVERIFY(dk::oncekiler(d, n1).isEmpty());
        // Yerel kayıt gitti, Defter sürümü sayfadan okunan hâliyle gösterir (P25).
        const QList<anytype::SurumNotu> surumler = dk::surumler(d, n1);
        QCOMPARE(surumler.size(), 1);
        QVERIFY2(surumler[0].baslik.startsWith(u"Önceki sürüm · başka cihaz · "_s), qPrintable(surumler[0].baslik));
        QCOMPARE(surumler[0].metin, u"telefondaki"_s);

        // Sayfada henüz olmayan notun bayat işi: eski metin değil, kaydın bugünkü metni eklenir.
        const QString n3 = u"33333333-3333-4333-8333-333333333333"_s;
        notYaz(n3, 300, u"Telefonda yeni"_s);
        c.isEkle(NOT_YAZ_ISI, n3, QJsonObject{{u"metin"_s, u"> Masada eski"_s}, {u"kitap"_s, kitap}});
        c.isEkle(u"bak"_s, n3, {});
        QVERIFY(bekle());
        QCOMPARE(goz->notlar, QStringList{u"paragraph|Telefonda yeni"_s});
        d.yerelSil(u"not"_s, n3, hlc.damga());
        c.isEkle(NOT_YAZ_ISI, n3, QJsonObject{{u"metin"_s, QString()}, {u"kitap"_s, kitap}});

        // 8d yeniden denetim Minor 1: sayfası henüz olmayan kitapta (yeni alan) metinsiz `not_yaz`, taşınan önceki hâlleri de
        // götürür: kitap sayfası işinden sonra ikinci bir deneme kurulur (metinli yoldaki gibi).
        {
            const QString kitap2 = u"herkul:risale:mektubat"_s;
            const QString n4 = u"44444444-4444-4444-8444-444444444444"_s;
            Isaret i;
            i.anahtar = n4;
            i.kitap = kitap2;
            i.bolum = 0;
            i.bas = 10;
            i.son = 40;
            i.notMetni = u"Mektubattaki not"_s;
            i.olusturma = 1765000000000;
            d.yerelYaz(u"not"_s, n4, i.belge(), hlc.damga());
            d.yerelYaz(u"okunan_bolum"_s, kitap2 + u":0"_s,
                QJsonObject{{u"bookId"_s, kitap2}, {u"bolum"_s, 0}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc.damga());
            dk::oncekiYaz(d, n4, {QString(), u"Telefon"_s, 1765000000000, u"telefondaki eski"_s});
            c.isEkle(NOT_YAZ_ISI, n4, QJsonObject{{u"kitap"_s, kitap2}});
            QVERIFY(bekle());
            QVERIFY(dk::oncekiler(d, n4).isEmpty());
            const QList<anytype::SurumNotu> s4 = dk::surumler(d, n4);
            QCOMPARE(s4.size(), 1);
            QVERIFY2(s4[0].baslik.startsWith(u"Önceki sürüm · Telefon · "_s), qPrintable(s4[0].baslik));
            QCOMPARE(s4[0].metin, u"telefondaki eski"_s);
        }

        // Düzeltme 2 (A2-37): Okur sunucusuna ulaşılamazken (kapı 4) çekme gerçek yolda Okur'a iner: Anytype'ta düzenlenen not
        // Okur'da ve Defter'de, Anytype'ta silinen not Okur'da. Sayfaya hiçbir şey yazılmaz; kayıt yazımı kapıyı bekleyen işte
        // (kitap_kaydi) kuyrukta kalır, sunucuya ulaşılınca gider ve sayfanın en yeni hâlini yazar.
        const auto kuyruk = [&] {
            QStringList l;
            c.yurut([&] { l = c.servis->sinamaKuyruk(); });
            return l;
        };
        const auto sunucu = [&](bool var) {
            c.yurut([&] {
                c.servis->sinamaOkurCekmesi(var ? AnytypeServisi::OkurCekmesiBitti : AnytypeServisi::OkurSunucusuUlasilamiyor);
            });
        };
        c.isEkle(u"anytypeta"_s, n2,
            QJsonObject{{u"op"_s, u"update_block"_s}, {u"set"_s, QJsonObject{{u"text"_s, u"Kapıda **düzenlendi**"_s}}}});
        QVERIFY(bekle());
        sunucu(false);
        c.isEkle(KITAP_CEK_ISI, kitap, {});
        QTRY_COMPARE_WITH_TIMEOUT(kuyruk(), QStringList{KITAP_KAYDI_ISI + u':' + kitap}, 20000);
        QCOMPARE(notu(n2), u"Kapıda düzenlendi"_s);
        QCOMPARE(dk::notOku(d, n2), (std::optional(anytype::DefterNotu{u"Kapıda **düzenlendi**"_s, false, false})));
        QTest::qWait(1500);
        QCOMPARE(kuyruk(), QStringList{KITAP_KAYDI_ISI + u':' + kitap});   // kayıt yazımı kapıyı bekliyor
        sunucu(true);
        QVERIFY(bekle());
        c.isEkle(u"bak"_s, n2, {});
        QVERIFY(bekle());
        QCOMPARE(goz->notlar, QStringList{u"paragraph|Kapıda **düzenlendi**"_s});
        QVERIFY(goz->kayitGuncel);
        QCOMPARE(notu(n2), u"Kapıda düzenlendi"_s);

        // Okur'da silinen not Anytype'tan, Anytype'ta silinen not Okur'dan gider (vurgusu kalır). Kapı 4'te: Anytype'ta silinen
        // Okur'da SILME_GOZLEMI_MS sonraki ikinci okumada silinir (R2-m1: çöp bayrağı gecikebilir); Okur'da silinenin işi ve
        // kayıt yazımı sunucuya ulaşılınca.
        c.isEkle(u"anytypeta"_s, n2, QJsonObject{{u"op"_s, u"delete_block"_s}});
        QVERIFY(bekle());
        sunucu(false);
        d.yerelSil(u"not"_s, n1, hlc.damga());
        c.isEkle(NOT_YAZ_ISI, n1, QJsonObject{{u"metin"_s, QString()}, {u"kitap"_s, kitap}});
        c.isEkle(KITAP_CEK_ISI, kitap, {});
        QTRY_COMPARE_WITH_TIMEOUT(kuyruk(), (QStringList{NOT_YAZ_ISI + u':' + n1, KITAP_KAYDI_ISI + u':' + kitap}), 20000);
        QCOMPARE(notu(n2), u"Kapıda düzenlendi"_s);   // ilk okuma: silinmez
        QTest::qWait(int(anytype::NotEsitleyici::SILME_GOZLEMI_MS) + 1000);
        c.isEkle(KITAP_CEK_ISI, kitap, {});
        QTRY_COMPARE_WITH_TIMEOUT(notu(n2), QString(), 20000);   // ikinci okumada hâlâ yok: Okur'da silinir
        // Okur'da silinen notun vurgusu kitap sayfasından da kalkar: o iş de kapıyı bekler.
        QTRY_COMPARE_WITH_TIMEOUT(kuyruk(), (QStringList{NOT_YAZ_ISI + u':' + n1, KITAP_KAYDI_ISI + u':' + kitap, KITAP_SAYFASI_ISI + u':' + kitap}), 20000);
        QTest::qWait(1500);
        QCOMPARE(kuyruk(), (QStringList{NOT_YAZ_ISI + u':' + n1, KITAP_KAYDI_ISI + u':' + kitap, KITAP_SAYFASI_ISI + u':' + kitap}));
        sunucu(true);
        QVERIFY(bekle());
        QCOMPARE(notu(n2), QString());
        // A2-32 N1: Okur'da silen yol (A1 b.sil sarmalayıcısı) da damgasını hlc.son'a yazar.
        QVERIFY2(d.durum(u"hlc.son"_s).value_or(QString()) >= d.kayit(u"not"_s, n2)->hlc,
                 qPrintable(d.durum(u"hlc.son"_s).value_or(u"(yok)"_s)));
        auto blokSayisi = std::make_shared<std::atomic<int>>(-1);
        c.servis->isleyiciEkle(u"say"_s, [blokSayisi, kaydiOku](anytype::AnytypeIstemcisi& ist, const AnytypeIsi&, QString* hata) {
            const auto [alan, sayfa, o] = kaydiOku(ist, hata);
            if (!o) return false;
            const auto k = anytype::EslemeKaydi::parcalardan(o->value(u"properties"_s).toObject());
            int n = int(k.notlar.size()) * 1000;
            for (const QJsonValue& v : o->value(u"blocks"_s).toArray())
                n += v.toObject().value(u"indent"_s).toInt() == 0;
            *blokSayisi = n;
            return true;
        });
        c.isEkle(u"say"_s, u"1"_s, {});
        QVERIFY(bekle());
        QCOMPARE(blokSayisi->load(), 1);   // yalnız bölüm başlığı; Okur'un yazdığı "Önceki sürüm" notla gitti (P24), kayıtta not yok
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    void test_motor_cokerse_yeniden_baslar()
    {
        if (motorEnv().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        AnytypeServisi::Ayar a = ayarKur(dizin.path());
        a.motorYolu = motorEnv();
        a.motorHazirSn = 60;
        Calisan c(std::move(a));
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        auto sonDurum = [&] {
            return durumlar.isEmpty() ? AnytypeDurumu::Kurulmamis : durumlar.last().at(0).value<AnytypeDurumu>();
        };
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(sonDurum() == AnytypeDurumu::Hazir, 240000);

        auto islendi = std::make_shared<std::atomic<int>>(0);
        auto izin = std::make_shared<std::atomic<bool>>(false);   // yeniden başlayana dek iş başarısız döner
        c.servis->isleyiciEkle(u"sonra"_s, [islendi, izin](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            if (!*izin)
                return false;
            ++*islendi;
            return true;
        });
        qint64 pid = 0;
        c.yurut([&] { pid = c.servis->sinamaMotorPid(); });
        QVERIFY(pid > 0);
        const qsizetype onceki = durumlar.size();
        c.isEkle(u"sonra"_s, u"k"_s, {});
        ::kill(pid_t(pid), SIGKILL);
        auto goruldu = [&](AnytypeDurumu d) {
            for (qsizetype i = onceki; i < durumlar.size(); ++i)
                if (durumlar.at(i).at(0).value<AnytypeDurumu>() == d)
                    return true;
            return false;
        };
        QTRY_VERIFY_WITH_TIMEOUT(goruldu(AnytypeDurumu::Baslatiliyor), 30000);
        *izin = true;
        // Baslatiliyor'dan sonra tekrar Hazir.
        QTRY_VERIFY_WITH_TIMEOUT(
            [&] {
                bool bas = false;
                for (qsizetype i = onceki; i < durumlar.size(); ++i) {
                    const auto d = durumlar.at(i).at(0).value<AnytypeDurumu>();
                    bas |= d == AnytypeDurumu::Baslatiliyor;
                    if (bas && d == AnytypeDurumu::Hazir)
                        return true;
                }
                return false;
            }(),
            240000);
        QTRY_COMPARE_WITH_TIMEOUT(islendi->load(), 1, 60000);   // kuyruktaki iş yeniden başlamadan sonra işlenir
        int sayi = 0;
        c.yurut([&] { sayi = c.servis->sinamaYenidenBaslatmaSayisi(); });
        QCOMPARE(sayi, 1);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }
};

QTEST_MAIN(TstAnytypeServis)
#include "tst_anytype_servis.moc"
