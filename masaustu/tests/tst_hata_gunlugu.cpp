// Hata dosyası ve çökme kaydı (kayıt planı Görev 12; telefondaki karşılığı HataGunluguTest.kt). Çökme sınamaları bu ikiliyi
// (`--cok <kip> <dizin>`) ve uygulama ikilisini ayrı süreçte çalıştırır: süreç aynı sinyalle ölmeli, sonraki açılışta dosyada tam
// bir COKME satırı olmalı.

#include "cekirdek/CokmeYakalayici.h"
#include "cekirdek/HataGunlugu.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QtTest>

#include <csignal>
#include <execinfo.h>
#include <memory>
#include <stdexcept>
#include <sys/resource.h>
#include <thread>
#include <unistd.h>

using namespace kelam;
using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(SINAMA, "okur.sinama")

namespace gizli {
struct OzelHata : std::runtime_error {
    using std::runtime_error::runtime_error;
};
} // namespace gizli

namespace {

const QString BEN = u"KK-0001"_s;
const QString OBUR = u"KK-0002"_s;

QByteArray icerik(const QString& yol)
{
    QFile f(yol);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QList<QByteArray> satirlari(const QString& yol)
{
    QList<QByteArray> s = icerik(yol).split('\n');
    s.removeAll(QByteArray());
    return s;
}

// server/kayitlar.py HATA_METINLERI kuralı: boşluk ve eğik çizgi dahil serbest metin karakteri yok.
bool sunucuAlir(const HataOzeti& o)
{
    static const QRegularExpression parca(u"^[A-Za-z0-9_.$:<>+-]{1,120}$"_s);
    for (const auto& [alan, enCok] : {std::pair{o.imza, 1}, {o.surum, 1}, {o.kod, 1}, {o.tur, 1}, {o.yer, 5}, {o.iz, 1}}) {
        const QStringList p = alan.split(u'|');
        if (p.size() > enCok || !std::ranges::all_of(p, [&](const QString& x) { return parca.match(x).hasMatch(); }))
            return false;
    }
    return o.sayi >= 1 && o.ilk <= o.son;
}

// --- Çöken süreç (`--cok <kip> <dizin>`) ---

[[gnu::noinline]] void gecersizYaz()
{
    volatile int* volatile yer = nullptr;   // değeri bilinirse GCC 16 -O2 doğrudan çağrıyı eler, süreç çökmez
    *yer = 1;   // NOLINT
}
int takilanYigin(void**, int)
{
    for (;;)
        ::pause();
}
int cokenYigin(void**, int)
{
    gecersizYaz();
    return 0;
}
void oncekiIsleyici(int)
{
    [[maybe_unused]] const ssize_t n = ::write(STDERR_FILENO, "onceki isleyici\n", 16);
    ::_exit(42);
}

[[gnu::noinline]] int cok(const QString& kip, const QString& dizin)
{
    // Sınama core dosyası bırakmasın; "cekirdek" kipinde ise tam da o aranır (geçici dizinde).
    rlimit cekirdekSiniri{0, 0};
    if (kip == u"cekirdek") {
        ::getrlimit(RLIMIT_CORE, &cekirdekSiniri);
        cekirdekSiniri.rlim_cur = cekirdekSiniri.rlim_max;
        QDir::setCurrent(QFileInfo(dizin).path());
    }
    ::setrlimit(RLIMIT_CORE, &cekirdekSiniri);
    if (kip == u"onceki")
        ::signal(SIGSEGV, oncekiIsleyici);
    if (kip == u"takilan" || kip == u"iceride") {
        QDir().mkpath(dizin);
        cokme::kur(dizin + u"/cokme.txt"_s, "1.2.3", nullptr, nullptr, kip == u"takilan" ? takilanYigin : cokenYigin);
    } else if (kip != u"iletisiz") {
        HataKaydi::ac(dizin, u"1.2.3"_s);
    }
    if (kip != u"hesapsiz")
        HataKaydi::hesapAyarla(BEN);
    HataKaydi::iz(Iz::OneGeldi);
    HataKaydi::iz(Iz::OkuyucuAcildi);
    if (kip == u"istisna")
        throw gizli::OzelHata("gizli kitap metni");
    if (kip == u"olumcul")
        qFatal("gizli ileti %d", 7);
    if (kip == u"abort")
        std::abort();
    if (kip == u"baska-parcacik")
        std::thread(gecersizYaz).join();
    if (kip == u"yaris") {
        QList<std::thread*> p;
        for (int i = 0; i < 8; ++i)
            p << new std::thread(gecersizYaz);
        for (std::thread* t : p)
            t->join();
    }
    if (kip == u"iletisiz" || kip == u"iletili") {
        qCWarning(SINAMA, "gizli uyarı %s", "/home/biri/kitap");
        qCritical("gizli hata");
        qInfo("bilgi");
        HataKaydi::kapat();
        return 0;
    }
    if (kip == u"ac") {
        HataKaydi::kapat();
        return 0;
    }
    gecersizYaz();
    return 0;
}

struct Sonuc {
    QProcess::ExitStatus durum = QProcess::NormalExit;
    int kod = -1;
    QByteArray hata;
    qint64 ms = 0;
};

} // namespace

class TstHataGunlugu : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> kok_;
    QString dizin_, dosya_, eskiDosya_;
    std::atomic<qint64> simdi_ = 0;   // yazıcı iş parçacığı da okur
    std::shared_ptr<ArkaYazici> yazici_;

    std::unique_ptr<HataGunlugu> gunluk(const QString& surum = u"1.2.3"_s, const QString& hesap = BEN)
    {
        auto g = std::make_unique<HataGunlugu>(dizin_, surum, [this] { return simdi_.load(); }, yazici_);
        if (!hesap.isNull())
            g->hesapAyarla(hesap);
        return g;
    }
    void bitir() { yazici_->bekle([] {}); }
    static std::source_location yer(int satir)
    {
        // Yalnız satırı değişen yerler: #line gibi, ama döngüde.
        static std::source_location (*const uret[])() = {
            [] { return std::source_location::current(); },
            [] { return std::source_location::current(); },
            [] { return std::source_location::current(); },
        };
        return uret[satir]();
    }
    static void hata(HataGunlugu& g, int i = 0) { g.yaz(HataKodu::Hesap, std::runtime_error("gizli"), yer(i)); }
    // Kategorisi i'ye göre değişen uyarı: farklı hatalar.
    static void uyari(HataGunlugu& g, int i, QtMsgType tur = QtWarningMsg)
    {
        const QByteArray k = "k" + QByteArray::number(i);
        g.ileti(tur, QMessageLogContext("/yapi/src/Dosya.cpp", i, "islev", k.constData()));
    }
    // Yazıcıyı, verilen semafor bırakılana dek tutar.
    void yaziciyiTut(QSemaphore& ac)
    {
        QSemaphore basladi;
        yazici_->gonder([&] {
            basladi.release();
            ac.acquire();
        });
        basladi.acquire();
    }

    Sonuc kos(const QString& kip)
    {
        QProcess p;
        QElapsedTimer t;
        t.start();
        // journald'lı Qt (Arch) stderr uçbirim değilken iletiyi günlüğe yollar: sınama stderr'e bakar.
        QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
        ortam.insert(u"QT_FORCE_STDERR_LOGGING"_s, u"1"_s);
        p.setProcessEnvironment(ortam);
        p.start(QCoreApplication::applicationFilePath(), {u"--cok"_s, kip, dizin_});
        if (!p.waitForFinished(30'000)) {
            p.kill();
            p.waitForFinished();
            return {};
        }
        return {p.exitStatus(), p.exitCode(), p.readAllStandardError(), t.elapsed()};
    }
    QList<HataOzeti> cokmeler()
    {
        simdi_ = QDateTime::currentMSecsSinceEpoch();
        QList<HataOzeti> s = gunluk()->ozetler(BEN);
        s.removeIf([](const HataOzeti& o) { return !o.cokme; });
        return s;
    }

private slots:
    void init()
    {
        kok_ = std::make_unique<QTemporaryDir>();
        dizin_ = kok_->filePath(u"kayit"_s);
        dosya_ = dizin_ + u"/hata.jsonl"_s;
        eskiDosya_ = dizin_ + u"/hata.1.jsonl"_s;
        simdi_ = 1'766'563'200'000;
        yazici_ = std::make_shared<ArkaYazici>();
    }

    // --- Gizlilik ---

    void istisna_ve_ileti_metni_dosyaya_ve_ozete_girmez()
    {
        const QStringList gizliler{u"Birinci Söz Bismillah her hayrın başıdır"_s, u"Zeynep Örnek"_s, u"tevekkül notum"_s,
                                   u"jeton-9f3aGizli"_s, u"https://ornek.test/v1/gizli"_s, u"203.0.113.9"_s,
                                   u"/home/ornek/.local/share/gizli.json"_s};
        const auto g = gunluk();
        g->iz(Iz::EsitlemeBitti);
        for (const QString& m : gizliler) {
            g->yaz(HataKodu::Esitleme, gizli::OzelHata(m.toStdString()));
            // Dosya adı ya da kategori yerine serbest metin gelse de (QML'den) yazılmaz ya da ada çevrilir.
            g->ileti(QtWarningMsg, QMessageLogContext(m.toUtf8().constData(), 3, m.toUtf8().constData(), "qml"));
        }
        const QList<HataOzeti> o = g->ozetler(BEN, 50);
        bitir();
        QByteArray hepsi;
        for (const QString& ad : QDir(dizin_).entryList(QDir::Files))
            hepsi += ad.toUtf8() + icerik(dizin_ + u'/' + ad);
        QVERIFY(hepsi.contains("OzelHata") && hepsi.contains("tst_hata_gunlugu.cpp:"));
        QVERIFY(!hepsi.contains(BEN.toUtf8()));
        for (const QString& m : gizliler)
            for (const QString& parca : m.split(u' '))
                QVERIFY2(parca.size() <= 3 || !QString::fromUtf8(hepsi).contains(parca, Qt::CaseInsensitive), qPrintable(parca));
        for (const HataOzeti& x : o)
            QVERIFY(sunucuAlir(x));
        QCOMPARE(QFileInfo(dosya_).permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteOther), QFile::Permissions());
    }

    void iletinin_yalniz_kategorisi_ve_kaynak_satiri_yazilir_data()
    {
        QTest::addColumn<QByteArray>("dosya");
        QTest::addColumn<QString>("beklenen");
        QTest::newRow("c++") << QByteArray("/home/biri/okur/src/Depo.cpp") << u"Depo.cpp:12"_s;
        QTest::newRow("qml") << QByteArray("qrc:/qt/qml/KelamOkur/qml/Okuma.qml") << u"Okuma.qml:12"_s;
        QTest::newRow("windows") << QByteArray("C:\\yapi\\Depo.cpp") << u"Depo.cpp:12"_s;
        QTest::newRow("yok") << QByteArray() << u"-"_s;
        QTest::newRow("kitap") << QByteArray("/home/biri/Kitaplar/tevekkul.epub") << u"-"_s;
        QTest::newRow("boslukli") << QByteArray("/home/biri/gizli not.qml") << u"-"_s;
        QTest::newRow("adres") << QByteArray("https://203.0.113.9/a?b=c") << u"-"_s;
    }
    void iletinin_yalniz_kategorisi_ve_kaynak_satiri_yazilir()
    {
        QFETCH(QByteArray, dosya);
        const auto g = gunluk();
        g->ileti(QtWarningMsg, QMessageLogContext(dosya.isEmpty() ? nullptr : dosya.constData(), 12, "islev", "okur.depo"));
        g->ileti(QtCriticalMsg, QMessageLogContext(dosya.isEmpty() ? nullptr : dosya.constData(), 12, "islev", nullptr));
        for (const QtMsgType t : {QtDebugMsg, QtInfoMsg, QtFatalMsg})   // qFatal çökme olarak yazılır
            g->ileti(t, QMessageLogContext("a.cpp", 1, "islev", "okur.depo"));
        const QList<HataOzeti> o = g->ozetler(BEN);
        QCOMPARE(o.size(), 2);
        QCOMPARE(o.at(0).kod, u"UYARI"_s);
        QCOMPARE(o.at(0).tur, u"okur.depo"_s);
        QTEST(o.at(0).yer, "beklenen");
        QCOMPARE(o.at(1).kod, u"KRITIK"_s);
        QCOMPARE(o.at(1).tur, u"-"_s);
    }

    // --- Boyut, ömür, sıklık ---

    void on_bin_farkli_hata_sinirda_kalir()
    {
        const auto g = gunluk();
        for (int i = 0; i < 10'000; ++i) {
            ++simdi_;
            uyari(*g, i);
            if (i % 32 == 0)
                bitir();
        }
        bitir();
        QVERIFY(QFileInfo(dosya_).size() <= HataGunlugu::DOSYA_AZAMI);
        QVERIFY(QFileInfo(eskiDosya_).size() <= HataGunlugu::DOSYA_AZAMI);
        QVERIFY(QFileInfo(eskiDosya_).size() > HataGunlugu::DOSYA_AZAMI - HataGunlugu::SATIR_AZAMI);
        QCOMPARE(QDir(dizin_).entryList(QDir::Files).size(), 2);
        QCOMPARE(g->ozetler(BEN).constFirst().tur, u"k9999"_s);
    }

    void on_dort_gunden_eski_satir_ilk_yazimda_silinir()
    {
        hata(*gunluk(), 0);
        bitir();
        simdi_ += HataGunlugu::OMUR_MS;
        hata(*gunluk(), 1);
        bitir();
        QCOMPARE(satirlari(dosya_).size(), 2);   // tam 14 gün: durur
        simdi_ += 1;
        const auto g = gunluk();
        hata(*g, 2);
        bitir();
        QCOMPARE(satirlari(dosya_).size(), 2);
        // Uzun yaşayan süreçte de: günde bir.
        simdi_ += HataGunlugu::OMUR_MS + 1;
        QCOMPARE(g->ozetler(BEN), QList<HataOzeti>());
        QVERIFY(!QFileInfo::exists(dosya_));
    }

    void ayni_hata_on_dakikada_bir_satir_arasi_sayilir()
    {
        const auto g = gunluk();
        for (int i = 0; i < 50; ++i)
            hata(*g);
        bitir();
        QCOMPARE(satirlari(dosya_).size(), 1);
        simdi_ += HataGunlugu::SIKLIK_MS;
        hata(*g);
        bitir();
        QCOMPARE(satirlari(dosya_).size(), 2);
        QCOMPARE(g->ozetler(BEN).constFirst().sayi, 51);
        hata(*g);
        hata(*g);
        g->bosalt();   // kapanışta aradakiler de yazılır
        QCOMPARE(gunluk()->ozetler(BEN).constFirst().sayi, 53);
    }

    void cagiran_beklemez_ve_dolu_sirada_yenisi_duser()
    {
        const auto g = gunluk();
        QSemaphore ac;
        yaziciyiTut(ac);
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 1'000; ++i)
            uyari(*g, i);
        const qint64 gecen = t.elapsed();
        QVERIFY(!QFileInfo::exists(dosya_));
        ac.release();
        QCOMPARE(g->ozetler(BEN, 1'000).size(), HataGunlugu::SIRA_AZAMI);
        QVERIFY2(gecen < 1'000, qPrintable(QString::number(gecen)));
    }

    void yarim_ve_bozuk_satir_okumayi_ve_sonraki_yazimi_bozmaz()
    {
        hata(*gunluk());
        bitir();
        QFile f(dosya_);
        QVERIFY(f.open(QIODevice::Append));
        f.write("bozuk\n[1]\n{\"z\":1,\"n\":2}\n{\"z\":17665");
        f.close();
        const auto g = gunluk();
        hata(*g, 1);
        QCOMPARE(g->ozetler(BEN).size(), 2);
    }

    void dizin_yazilamazsa_sessizdir()
    {
        QFile engel(dizin_);
        QVERIFY(engel.open(QIODevice::WriteOnly));
        const auto g = gunluk();
        hata(*g);
        QCOMPARE(g->ozetler(BEN), QList<HataOzeti>());
        g->gonderildi(BEN, {u"abc"_s});
        g->bosalt();
        QVERIFY(!cokme::kur(dizin_ + u"/cokme.txt"_s, "1", nullptr, nullptr));
    }

    // --- İzler, imza, gönderim ---

    void iz_son_on_koddur_ust_uste_ayni_kod_bir_kez()
    {
        const auto g = gunluk();
        hata(*g, 0);
        for (int i = 0; i < 5; ++i)
            g->iz(Iz::EsitlemeBitti);
        g->iz(Iz::BildirimBitti);
        hata(*g, 1);
        for (int i = 0; i < 20; ++i)
            g->iz(i % 2 ? Iz::ArkayaGecti : Iz::OneGeldi);
        g->iz(Iz::OkuyucuAcildi);
        hata(*g, 2);
        const QList<HataOzeti> o = g->ozetler(BEN);
        QCOMPARE(o.at(0).iz, u"-"_s);
        QCOMPARE(o.at(1).iz, u"ESITLEME_BITTI>BILDIRIM_BITTI"_s);
        // 120 karaktere sığan en yeniler.
        QVERIFY(o.at(2).iz.endsWith(u"ONE_GELDI>ARKAYA_GECTI>OKUYUCU_ACILDI"_s));
        QVERIFY(o.at(2).iz.size() <= 120 && o.at(2).iz.count(u'>') <= 9);
    }

    void imza_surumler_arasinda_ayridir()
    {
        hata(*gunluk(u"1.2.3"_s));
        bitir();
        const auto g = gunluk(u"1.2.4"_s);
        hata(*g);
        const QList<HataOzeti> o = g->ozetler(BEN);
        QCOMPARE(o.size(), 2);
        QVERIFY(o.at(0).imza != o.at(1).imza && o.at(0).yer == o.at(1).yer);
        QCOMPARE(o.at(0).imza.size(), 16);
    }

    void gonderilen_ozet_yeniden_gitmez_yenisi_toplam_sayiyla_gider()
    {
        const auto g = gunluk();
        hata(*g);
        hata(*g);
        const HataOzeti ilk = g->ozetler(BEN).constFirst();
        QCOMPARE(ilk.sayi, 2);
        hata(*g);   // gönderim sürerken
        g->gonderildi(BEN, {ilk.imza});
        QCOMPARE(g->ozetler(BEN).constFirst().sayi, 3);
        g->gonderildi(BEN, {ilk.imza});
        QCOMPARE(g->ozetler(BEN), QList<HataOzeti>());
        QCOMPARE(gunluk()->ozetler(BEN), QList<HataOzeti>());
        simdi_ += HataGunlugu::SIKLIK_MS;
        hata(*g);
        const HataOzeti son = g->ozetler(BEN).constFirst();
        QCOMPARE(son.sayi, 4);
        QCOMPARE(son.imza, ilk.imza);
        QCOMPARE(son.ilk, ilk.ilk);
        QCOMPARE(son.son, simdi_.load());
    }

    void bir_seferde_en_cok_yirmi_ozet_yeniden_eskiye()
    {
        const auto g = gunluk();
        for (int i = 0; i < 30; ++i) {
            simdi_ += 1;
            uyari(*g, i);
        }
        const QList<HataOzeti> o = g->ozetler(BEN);
        QCOMPARE(o.size(), 20);
        QCOMPARE(o.constFirst().tur, u"k29"_s);
        QStringList imzalar;
        for (const HataOzeti& x : o)
            imzalar << x.imza;
        g->gonderildi(BEN, imzalar);
        QCOMPARE(g->ozetler(BEN).size(), 10);
    }

    // --- Hesap ---

    void hata_oldugu_hesabindir()
    {
        const auto g = gunluk();
        for (int i = 0; i < 3; ++i)
            hata(*g);   // ikisi daha dosyaya geçmedi
        g->hesapAyarla({});
        hata(*g, 1);
        g->hesapAyarla(OBUR);
        hata(*g);
        const QList<HataOzeti> o = g->ozetler(OBUR);
        QCOMPARE(o.size(), 1);
        QCOMPARE(o.constFirst().sayi, 1);
        g->gonderildi(OBUR, {o.constFirst().imza});
        QCOMPARE(g->ozetler(OBUR), QList<HataOzeti>());
        const QList<HataOzeti> benim = g->ozetler(BEN);
        QCOMPARE(benim.size(), 1);
        QCOMPARE(benim.constFirst().sayi, 3);
        QCOMPARE(benim.constFirst().imza, o.constFirst().imza);   // imzada hesap yok
        QCOMPARE(g->ozetler({}), QList<HataOzeti>());   // oturum yokken olan hiç gitmez
        QCOMPARE(satirlari(dosya_).size(), 5);           // hesap değişince dosya silinmez: 3 hata, aradakiler, işaret
    }

    // Açılışta hesap geç okunur: o ana dek olanlar ilk belirlenen hesabındır; sonraki hesaba geçmez.
    void hesap_belirlenmeden_olan_hata_ilk_hesabindir()
    {
        hata(*gunluk(u"1.2.3"_s, QString()), 0);   // hesap okunamadan kapandı
        bitir();
        const auto g = gunluk(u"1.2.3"_s, QString());
        hata(*g, 1);
        hata(*g, 1);
        QCOMPARE(g->ozetler(BEN), QList<HataOzeti>());
        g->hesapAyarla(BEN);
        g->hesapAyarla(OBUR);
        QCOMPARE(g->ozetler(OBUR), QList<HataOzeti>());
        const QList<HataOzeti> o = g->ozetler(BEN);
        QCOMPARE(o.size(), 2);
        QCOMPARE(o.at(0).sayi + o.at(1).sayi, 3);
    }

    void izler_hesapla_degisir()
    {
        const auto g = gunluk(u"1.2.3"_s, QString());
        g->iz(Iz::OkuyucuAcildi);
        g->hesapAyarla(BEN);
        g->hesapAyarla(BEN);
        hata(*g);
        QCOMPARE(g->ozetler(BEN).constFirst().iz, u"OKUYUCU_ACILDI"_s);
        g->hesapAyarla(OBUR);
        hata(*g);
        QCOMPARE(g->ozetler(OBUR).constFirst().iz, u"-"_s);
    }

    // --- Çökme ---

    void cokme_kaydi_cozulur()
    {
        const QList<cokme::Kayit> k = cokme::oku(
            "C 1.2.3 1766563200000 SIGSEGV - 13 a5 libQt6Core.so.6+0x10\n"
            "Y libQt6Core.so.6+0x10 *okur.0011aabb+0x20 - *okur.0011aabb+0x30\n"
            "C 1.2.3 1766563200001 SIGABRT N5gizli8OzelHataE 0 0 libc.so.6+0x1\n"
            "Y libc.so.6+0x1 *okur.0011aabb+0x40\n"
            "bozuk\nC 1.2.3 x SIGSEGV - 0 0 -\nY *okur.0011aabb+0x99\n"
            "C 1.2.3 1766563200002 SIGBUS - 0 0 *okur.0011aabb+0x50\n"
            "C 1.2.3 1766563200003 SIGILL - 0 0");
        QCOMPARE(k.size(), 3);
        QCOMPARE(k.at(0).tur, u"SIGSEGV"_s);
        QCOMPARE(k.at(0).izler, 0x13ULL);
        QCOMPARE(k.at(0).hesap, 0xa5ULL);
        QCOMPARE(k.at(0).yer, u"okur.0011aabb+0x20|okur.0011aabb+0x30"_s);   // yalnız kendi kodumuz
        QCOMPARE(k.at(1).tur, u"gizli::OzelHata"_s);
        QCOMPARE(k.at(1).yer, u"libc.so.6+0x1|okur.0011aabb+0x40"_s);   // kendimizden tek çağrı: hepsi
        QCOMPARE(k.at(2).yer, u"okur.0011aabb+0x50"_s);   // çağrılar yazılamadan ölmüş
        QCOMPARE(k.at(2).an, 1766563200002);
    }

    void cokme_kaydedilir_ve_surec_ayni_sinyalle_olur_data()
    {
        QTest::addColumn<int>("sinyal");
        QTest::addColumn<QString>("tur");
        QTest::newRow("gecersiz-yazma") << SIGSEGV << u"SIGSEGV"_s;
        QTest::newRow("baska-parcacik") << SIGSEGV << u"SIGSEGV"_s;
        QTest::newRow("yaris") << SIGSEGV << u"SIGSEGV"_s;   // sekiz iş parçacığı birden: yine tek kayıt
        QTest::newRow("hesapsiz") << SIGSEGV << u"SIGSEGV"_s;
        QTest::newRow("abort") << SIGABRT << u"SIGABRT"_s;
        QTest::newRow("istisna") << SIGABRT << u"gizli::OzelHata"_s;
        QTest::newRow("olumcul") << SIGABRT << u"qFatal"_s;
    }
    void cokme_kaydedilir_ve_surec_ayni_sinyalle_olur()
    {
        QFETCH(int, sinyal);
        const qint64 once = QDateTime::currentMSecsSinceEpoch();
        const Sonuc s = kos(QString::fromLatin1(QTest::currentDataTag()));
        QCOMPARE(s.durum, QProcess::CrashExit);
        QCOMPARE(s.kod, sinyal);
        if (QByteArray(QTest::currentDataTag()) == "istisna")
            QVERIFY2(s.hata.contains("gizli kitap metni"), s.hata);   // libstdc++'ın kendi iletisi stderr'de durur
        const QByteArray ham = icerik(dizin_ + u"/cokme.txt"_s);
        QVERIFY2(!ham.contains("gizli kitap") && !ham.contains('/') && !ham.contains(BEN.toUtf8()), ham);

        QCOMPARE(kos(u"ac"_s).kod, 0);   // sonraki açılış
        QCOMPARE(icerik(dizin_ + u"/cokme.txt"_s), QByteArray());
        QVERIFY(!QFileInfo::exists(dizin_ + u"/cokme.1.txt"_s));
        QCOMPARE(kos(u"ac"_s).kod, 0);
        const QList<HataOzeti> o = cokmeler();
        QCOMPARE(o.size(), 1);
        QCOMPARE(o.constFirst().sayi, 1);
        QCOMPARE(o.constFirst().kod, u"COKME"_s);
        QTEST(o.constFirst().tur, "tur");
        QCOMPARE(o.constFirst().surum, u"1.2.3"_s);
        QCOMPARE(o.constFirst().iz, u"ONE_GELDI>OKUYUCU_ACILDI"_s);
        QVERIFY(o.constFirst().ilk >= once && o.constFirst().ilk <= QDateTime::currentMSecsSinceEpoch());
        QVERIFY2(QRegularExpression(u"^okur\\.[0-9a-f]{8}\\+0x[0-9a-f]+"_s).match(o.constFirst().yer).hasMatch(),
                 qPrintable(o.constFirst().yer + u'\n' + QString::fromLatin1(ham)));
        QVERIFY(sunucuAlir(o.constFirst()));
    }

    // Kaydedilen adresler okunur yere çevrilir: saklanan simge dosyası + araclar/cokme_yeri.py.
    void cokme_yeri_kaynak_satirina_cevrilir()
    {
#ifdef Q_OS_LINUX
        if (QStandardPaths::findExecutable(u"addr2line"_s).isEmpty())
            QSKIP("addr2line yok");
        kos(u"gecersiz-yazma"_s);
        kos(u"ac"_s);
        const QString yer = cokmeler().constFirst().yer;
        const auto cevir = [](const QString& dosya, const QString& y) {
            QProcess p;
            p.start(u"python3"_s, {u"-I"_s, QStringLiteral(KELAM_DEPO_KOKU "/masaustu/araclar/cokme_yeri.py"), dosya, y});
            p.waitForFinished();
            return std::pair(p.exitCode(), QString::fromUtf8(p.readAll()));
        };
        const auto [kod, cikti] = cevir(QCoreApplication::applicationFilePath(), yer);
        QCOMPARE(kod, 0);
        const QStringList satirlar = cikti.split(u'\n');
        QVERIFY2(satirlar.at(0).contains(u"gecersizYaz") && satirlar.at(0).contains(u"tst_hata_gunlugu.cpp:"), qPrintable(cikti));
        QVERIFY2(satirlar.at(1).contains(u"cok("), qPrintable(cikti));
        // Başka derlemenin simgeleri yanlış satır verirdi: reddedilir.
        QCOMPARE(cevir(QStringLiteral(KELAM_OKUR_YOLU), yer).first, 1);
#else
        QSKIP("atos'la macOS'ta elle denenir");
#endif
    }

    void onceki_isleyici_calisir()
    {
        const Sonuc s = kos(u"onceki"_s);
        QCOMPARE(s.durum, QProcess::NormalExit);
        QCOMPARE(s.kod, 42);
        QVERIFY(s.hata.contains("onceki isleyici"));
        QVERIFY(icerik(dizin_ + u"/cokme.txt"_s).startsWith("C 1.2.3 "));
    }

    // Sistemin kendi işi (core dökümü) işleyiciden sonra yapılır.
    void sistemin_core_dokumu_bozulmaz()
    {
        rlimit sinir{};
        ::getrlimit(RLIMIT_CORE, &sinir);
        if (icerik(u"/proc/sys/kernel/core_pattern"_s).trimmed() != "core" || sinir.rlim_max == 0)
            QSKIP("bu makinede core dosyası çalışma dizinine yazılmıyor");
        QCOMPARE(kos(u"cekirdek"_s).kod, SIGSEGV);
        QCOMPARE(QDir(kok_->path()).entryList({u"core*"_s}, QDir::Files).size(), 1);
        QCOMPARE(cokme::oku(icerik(dizin_ + u"/cokme.txt"_s)).size(), 1);
    }

    // Yığın yürüyücü takılsa da çökse de süreç aynı sinyalle biter ve ilk satır durur.
    void islenirken_takilma_ve_cokme_sureci_tutmaz_data()
    {
        QTest::addColumn<int>("enAz");
        QTest::newRow("takilan") << 500;
        QTest::newRow("iceride") << 0;
    }
    void islenirken_takilma_ve_cokme_sureci_tutmaz()
    {
        QFETCH(int, enAz);
        const Sonuc s = kos(QString::fromLatin1(QTest::currentDataTag()));
        QCOMPARE(s.durum, QProcess::CrashExit);
        QCOMPARE(s.kod, SIGSEGV);
        QVERIFY2(s.ms >= enAz && s.ms < 10'000, qPrintable(QString::number(s.ms)));
        const QList<cokme::Kayit> k = cokme::oku(icerik(dizin_ + u"/cokme.txt"_s));
        QCOMPARE(k.size(), 1);
        QVERIFY(k.constFirst().yer.startsWith(u"okur."));
    }

    // Hesap okunmadan arka arkaya çöken açılışların hepsi, sonradan belirlenen hesabındır; her biri bir kez sayılır.
    void art_arda_cokmeler_kaybolmaz()
    {
        for (int i = 0; i < 3; ++i)
            QCOMPARE(kos(u"hesapsiz"_s).kod, SIGSEGV);
        kos(u"ac"_s);
        qint64 toplam = 0;
        for (const HataOzeti& o : cokmeler())
            toplam += o.sayi;
        QCOMPARE(toplam, 3);
    }

    // İşleyici çıktıyı değiştirmez, yalnız kaydeder.
    void stderr_ciktisi_ayni_kalir()
    {
        const Sonuc once = kos(u"iletisiz"_s);
        QVERIFY(!QFileInfo::exists(dizin_));
        const Sonuc sonra = kos(u"iletili"_s);
        QCOMPARE(sonra.hata, once.hata);
        QVERIFY(once.hata.contains("gizli uyar"));
        simdi_ = QDateTime::currentMSecsSinceEpoch();
        const QList<HataOzeti> o = gunluk()->ozetler(BEN);
        QCOMPARE(o.size(), 2);
        QVERIFY(!icerik(dosya_).contains("gizli"));
        for (const HataOzeti& x : o)
            QVERIFY(x.yer.startsWith(u"tst_hata_gunlugu.cpp:"));
    }

    // --- Uygulama ikilisi ---

    // Gerçek Okur: dosya <veriDizini>/kayit'ta; ikinci süreç ona dokunmaz; SIGSEGV'de aynı sinyalle ölür, sonraki açılış kaydeder.
    void uygulama_cokmeyi_kaydeder_ikinci_surec_dokunmaz()
    {
#ifndef Q_OS_LINUX
        QSKIP("macOS'ta gerçek ikili kullanıcının anahtar zincirine ulaşırdı");
#endif
        QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
        ortam.insert(u"HOME"_s, kok_->path());
        ortam.insert(u"XDG_DATA_HOME"_s, kok_->path());
        ortam.insert(u"XDG_CONFIG_HOME"_s, kok_->path());
        ortam.insert(u"KELAM_VERI_DIZINI"_s, kok_->path());
        ortam.insert(u"KELAM_AYAR_DOSYASI"_s, kok_->filePath(u"ayarlar.ini"_s));
        ortam.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, u"unix:path=/yok"_s);   // kullanıcının anahtar zinciri değil
        ortam.remove(u"KELAM_OTURUM_KAPI"_s);   // tek süreç kilidi açık
        const auto baslat = [&](QProcess& p) {
            p.setProcessEnvironment(ortam);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(QStringLiteral(KELAM_OKUR_YOLU), QStringList());
        };
        const QString cokme = dizin_ + u"/cokme.txt"_s;
        QProcess ilk;
        baslat(ilk);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(cokme), 60'000);

        const QDateTime an = QFileInfo(cokme).lastModified();
        QProcess ikinci;
        baslat(ikinci);
        QVERIFY(ikinci.waitForFinished(60'000));
        QCOMPARE(ikinci.exitCode(), 0);
        QCOMPARE(QFileInfo(cokme).size(), 0);
        QCOMPARE(QFileInfo(cokme).lastModified(), an);

        QCOMPARE(ilk.state(), QProcess::Running);
        ::kill(pid_t(ilk.processId()), SIGSEGV);
        QVERIFY(ilk.waitForFinished(30'000));
        QCOMPARE(ilk.exitStatus(), QProcess::CrashExit);
        QCOMPARE(ilk.exitCode(), SIGSEGV);
        QVERIFY(icerik(cokme).startsWith("C "));

        QProcess sonraki;
        baslat(sonraki);
        QTRY_VERIFY_WITH_TIMEOUT(icerik(dosya_).contains("COKME"), 60'000);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(dizin_ + u"/cokme.1.txt"_s), 5'000);
        // Oturum açılmamış: hesap okununca satırlar belirsiz (0) kalmaz, sonradan bağlanan hesaba geçmez.
        QTRY_VERIFY_WITH_TIMEOUT(icerik(dosya_).contains("\"h\":\"ffffffffffffffff\"")
                                     && !icerik(dosya_).contains("\"h\":\"0000000000000000\""),
                                 60'000);
        sonraki.terminate();
        QVERIFY(sonraki.waitForFinished(30'000));
        QCOMPARE(icerik(dosya_).count("COKME"), 1);
    }

    // Ekran görüntüsü kipi günlüğü açmaz: main.cpp'de ac() tek süreç kilidinden sonradır.
    void ekran_goruntusu_kipi_gunlugu_acmaz()
    {
        const QByteArray ana = icerik(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/src/main.cpp"));
        const qsizetype ac = ana.indexOf("HataKaydi::ac(");
        QVERIFY(ac > ana.indexOf("tekSurec.ilkMi(") && ana.indexOf("tekSurec.ilkMi(") > ana.indexOf("al.baslat();"));
        QCOMPARE(ana.count("HataKaydi::ac("), 1);
    }
};

int main(int argc, char* argv[])
{
    QCoreApplication uygulama(argc, argv);
    if (argc == 4 && QByteArray(argv[1]) == "--cok")
        return cok(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]));
    TstHataGunlugu t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_hata_gunlugu.moc"
