// Okuma süreleri ve hata özetleri uçtan uca (kayıt planı Görev 11): GERÇEK sunucuya (python3 server/forest_server.py, 127.0.0.1, boş
// kapı, geçici dizin) karşı uygulamadaki zincir: VeriVekili (veri iş parçacığıyla), OrmanRaporcu, SureIzleyici, KayitPaylasimi::bagla
// ve KayitGonderici (HTTP). Takip tarafını yardimci/takip_vekili.py yapar: kutuları yöneticinin anahtarıyla açar.
//
// yeni: bu ağacın sunucusu. eski: yayındaki commit (YAYINDAKI), git deposundan çıkarılır; kayıt uçlarını bilmez.
// Bağımlılık yoksa QSKIP; KELAM_KABUL_ZORUNLU=1 iken QFAIL.

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <atomic>
#include <memory>

#include "arayuz/KayitPaylasimi.h"
#include "arayuz/OrmanRaporcu.h"
#include "arayuz/SureIzleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitGonderici.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/plan/Muhur.h"
#include "yardimci/SureOrtami.h"
#include "yardimci/Yavas.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

const QString YAYINDAKI = u"de111ca7"_s;
const QString SAYFA = u"herkul:risale:sozler"_s;

struct GercekSunucu {
    ~GercekSunucu()
    {
        if (surec.state() == QProcess::NotRunning)
            return;
        surec.terminate();
        if (!surec.waitForFinished(5000))
            surec.kill();
        surec.waitForFinished(5000);
    }
    QTemporaryDir dizin;
    QProcess surec;
    QString python, vekil, adres;

    QJsonObject takip(const QStringList& argumanlar)
    {
        QProcess p;
        p.start(python, QStringList{vekil} + argumanlar);
        if (!p.waitForFinished(60'000) || p.exitCode() != 0) {
            qWarning().noquote() << "takip_vekili" << argumanlar.value(0) << QString::fromUtf8(p.readAllStandardError()).right(400);
            return {};
        }
        return QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    }
    bool ac(const QString& sunucuDizini)
    {
        const QJsonObject k = takip({u"kur"_s, dizin.path()});
        adres = k[u"adres"_s].toString();
        surec.setProcessChannelMode(QProcess::MergedChannels);
        surec.setStandardOutputFile(dizin.filePath(u"sunucu.log"_s));
        surec.setWorkingDirectory(sunucuDizini);
        // Sınama düşerse öksüz kalan sunucu, sınamayı koşturanın açık dosyalarını (flock kilidi) tutmasın.
        surec.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
        surec.start(python, {u"-B"_s, u"forest_server.py"_s, u"--config"_s, dizin.filePath(u"config.json"_s)});
        if (QUrl(adres).host() != u"127.0.0.1"_s || !surec.waitForStarted())
            return false;
        takip({u"bekle"_s, adres});
        qputenv("KELAM_SUNUCU", adres.toUtf8());
        qputenv("KELAM_YONETICI_ANAHTARI", k[u"yonetici"_s].toString().toUtf8());
        return surec.state() == QProcess::Running && VeriServisi::baglantiVar();
    }
    QString kod(const QString& kullanici) { return takip({u"hesap"_s, adres, kullanici, kullanici, u"Masaüstü"_s})[u"kod"_s].toString(); }
    QJsonObject kayitlar(const QString& hesap) { return takip({u"kayitlar"_s, adres, hesap}); }
};

// Gerçek istemci; hangi uçlara gidildiğini sayar.
struct SayanIstemci : HttpKayitSunucusu {
    SayanIstemci(const KayitIsi& is, AgIptali iptal, std::atomic<int>& sayi)
        : HttpKayitSunucusu(is.sunucu, is.token, std::move(iptal)), sayi_(sayi) {}
    void sureler(const QJsonArray& g) override { ++sayi_; HttpKayitSunucusu::sureler(g); }
    void hatalar(const QJsonArray& h) override { ++sayi_; HttpKayitSunucusu::hatalar(h); }
    void sil(KayitTuru t) override { ++sayi_; HttpKayitSunucusu::sil(t); }
    std::atomic<int>& sayi_;
};

// main.cpp'deki zincir.
struct Masaustu {
    QTemporaryDir veri;
    SureOrtami sure;   // günü bugündür: sunucu günü kendi saatiyle denetler
    std::shared_ptr<KayitIzinleri> izinler;
    HataGunlugu hatalar{sure.dizin, u"0.3.2"_s};
    std::atomic<int> istek = 0;
    KayitGonderici gonderici{baglantilar()};
    VeriVekili* vekil = VeriVekili::ornek();
    OrmanRaporcu raporcu;
    KayitPaylasimi paylasim{izinler};
    QObject okuyucu;

    KayitGonderici::Baglantilar baglantilar()
    {
        KayitGonderici::Baglantilar b;
        b.izinler = izinler;
        b.sureler = [this] { return sure.izleyici.depo(); };
        b.hatalar = [this] { return &hatalar; };
        b.sunucu = [this](const KayitIsi& is, AgIptali iptal) { return std::make_unique<SayanIstemci>(is, std::move(iptal), istek); };
        return b;
    }

    explicit Masaustu(std::shared_ptr<KayitIzinleri> izin = std::make_shared<KayitIzinleri>()) : izinler(std::move(izin))
    {
        sure.duvar = QDateTime(QDateTime::currentDateTimeUtc().date(), QTime(10, 0), QTimeZone(QTimeZone::UTC)).toMSecsSinceEpoch();
        const QString sir = veri.filePath(u"sirlar.json"_s);
        vekil->sirDeposuFabrikasiAyarla([sir](const QString&) { return std::make_unique<DosyaSirDeposu>(sir); });
        vekil->kayitGonderimiAyarla(izinler, [this](const KayitIsi& is) { gonderici.gonder(is); });
        // Sıra main.cpp'deki gibi: kapanış raporundan önce süre yazılır, göndericinin süresi başlar.
        QObject::connect(vekil, &VeriVekili::kapanisBasladi, &sure.izleyici, &SureIzleyici::bitir);
        QObject::connect(vekil, &VeriVekili::kapanisBasladi, &raporcu, [this] { gonderici.kapanisBasladi(VeriVekili::CIKIS_DONGUSU_MS); });
        raporcu.bagla(vekil);
        QObject::connect(vekil, &VeriVekili::hesapDegisti, &raporcu, [this] { hatalar.hesapAyarla(vekil->hesapBilgisi().kullanici); });
        paylasim.izle(vekil);
        paylasim.bagla(&sure.izleyici, &raporcu, vekil, &gonderici);
        sure.izleyici.ondeAyarla(true);
        vekil->baslat(veri.path());
        raporcu.onayAyarla(true);
        raporcu.baslat();
    }
    ~Masaustu()
    {
        raporcu.durdur();
        vekil->durdur();
        gonderici.durdur();
        QObject::disconnect(vekil, nullptr, &raporcu, nullptr);
        vekil->kayitGonderimiAyarla({}, {});
    }

    bool baglan(const QString& kod)
    {
        if (!QTest::qWaitFor([&] { return vekil->hazir() && vekil->hesapBelirlendi(); }, 10'000))
            return false;
        QSignalSpy bitti(vekil, &VeriVekili::kayitBitti);
        vekil->baglan(varsayilanSunucu(), kayitKodunuTemizle(kod), QDateTime::currentMSecsSinceEpoch());
        if (!QTest::qWaitFor([&] { return !bitti.isEmpty(); }, 20'000))
            return false;
        const auto sonuc = bitti.first().first().value<KayitSonucu>();
        if (sonuc.tur != KayitSonucu::Tur::Tamam)
            qWarning().noquote() << "kayıt:" << sonuc.kod << sonuc.ileti;
        vekil->esitlemeyiAc();
        return sonuc.tur == KayitSonucu::Tur::Tamam && QTest::qWaitFor([&] { return vekil->ormanHazir(); }, 20'000);
    }
    // Bir sayfayı n saniye okur ve kitabı kapatır.
    void oku(int sayfa, int n)
    {
        raporcu.kitapAcildi();
        sure.izleyici.yuzey(&okuyucu, {{{SAYFA, 0, sayfa}}, {}});
        sure.saniye(n);
        sure.izleyici.sozlugeBakildi();
        sure.izleyici.yuzey(&okuyucu, {{{SAYFA, 0, sayfa}}, {{u"ihlas"_s, u"İHLÂS"_s}}});
        sure.saniye(2);
        sure.izleyici.kitapKapandi(&okuyucu);
        raporcu.kitapKapandi();
    }
    bool bagliVeAliyor() { return !paylasim.hesap().isEmpty() && paylasim.sureGorunur(); }
};

qint64 sayfaMs(const QJsonObject& kayitlar, int sayfa)
{
    qint64 ms = 0;
    for (const QJsonValue& g : kayitlar[u"gunler"_s].toArray())
        for (const QJsonValue& k : g[u"icerik"_s][u"sayfalar"_s].toArray())
            for (const QJsonValue& p : k[u"p"_s].toArray())
                if (p.toArray().at(1).toInt() == sayfa)
                    ms += p.toArray().at(2).toInteger();
    return ms;
}

} // namespace

class TstKayitSunucu : public QObject {
    Q_OBJECT

    QString kok_, python_;

    void atla(const char* neden)
    {
        if (qEnvironmentVariable("KELAM_KABUL_ZORUNLU") == u"1"_s)
            QFAIL(neden);
        QSKIP(neden);
    }
    std::unique_ptr<GercekSunucu> sunucu() const
    {
        auto s = std::make_unique<GercekSunucu>();
        s->python = python_;
        s->vekil = QDir(kok_).filePath(u"masaustu/tests/yardimci/takip_vekili.py"_s);
        return s;
    }

private slots:
    void initTestCase()
    {
        kok_ = qEnvironmentVariable("KELAM_DEPO_KOKU");
        python_ = QStandardPaths::findExecutable(u"python3"_s);
        if (python_.isEmpty() || QProcess::execute(python_, {u"-c"_s, u"import cryptography"_s}) != 0)
            atla("python3 ya da python3'te cryptography yok: gerçek sunucu açılamıyor, sınama KOŞMADI.");
        else if (!QFile::exists(QDir(kok_).filePath(u"server/forest_server.py"_s)))
            atla("Sunucu kaynağı yok (server/, açık depoda bulunmaz): sınama KOŞMADI.");
    }

    void yeni_sunucu()
    {
        const auto s = sunucu();
        QVERIFY(s->ac(QDir(kok_).filePath(u"server"_s)));
        const QString zeynep = u"KK-0001"_s, veli = u"KK-0002"_s;
        Masaustu m;
        QVERIFY(m.baglan(s->kod(u"zeynep"_s)));
        // İlk raporun yanıtı sunucunun ne aldığını söyler; o zaman sorulur. Yanıtlanmadan kayıt gitmez, rapor gider.
        QTRY_COMPARE_WITH_TIMEOUT(m.paylasim.soran(), zeynep, 20'000);
        m.oku(3, 30);
        m.hatalar.yaz(HataKodu::Sozluk, std::runtime_error("gizli"));
        QVERIFY(!m.sure.izleyici.depoKuruldu());
        m.vekil->ormanRaporla({.neden = rapor_neden::BAGLANDI, .canli = {}});
        QTRY_COMPARE_WITH_TIMEOUT(s->kayitlar(zeynep)[u"surePaylasimi"_s], QJsonValue(false), 20'000);
        QVERIFY(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty());
        QCOMPARE(m.istek.load(), 0);

        // Tamam: ikisi de açık. Kitap kapanınca hemen gider; Takip kutuyu açar.
        m.paylasim.yanitla(zeynep, true, true);
        m.oku(3, 30);
        QTRY_COMPARE_WITH_TIMEOUT(sayfaMs(s->kayitlar(zeynep), 3), 30'000, 20'000);
        QJsonObject k = s->kayitlar(zeynep);
        QCOMPARE(k[u"surePaylasimi"_s], QJsonValue(true));
        const QJsonObject icerik = k[u"gunler"_s][0][u"icerik"_s].toObject();
        QCOMPARE(icerik[u"tdv"_s][0][u"m"_s].toString(), u"ihlas"_s);
        QCOMPARE(icerik[u"tdv"_s][0][u"ms"_s].toInt(), 2000);
        QTRY_COMPARE_WITH_TIMEOUT(s->kayitlar(zeynep)[u"hatalar"_s].toArray().size(), 1, 20'000);
        const QJsonValue hata = s->kayitlar(zeynep)[u"hatalar"_s][0];
        QCOMPARE(hata[u"kod"_s].toString(), u"SOZLUK"_s);
        QVERIFY(QStringList({u"linux"_s, u"macos"_s}).contains(hata[u"platform"_s].toString()));
        // Günün devamı aynı günün üstüne yazılır.
        m.oku(4, 40);
        QTRY_COMPARE_WITH_TIMEOUT(sayfaMs(s->kayitlar(zeynep), 4), 40'000, 20'000);
        QCOMPARE(sayfaMs(s->kayitlar(zeynep), 3), 30'000);
        QCOMPARE(s->kayitlar(zeynep)[u"gunler"_s].toArray().size(), 1);

        // Süreleri kapatmak iki kopyayı da siler; hata özetleri durur.
        m.paylasim.surePaylas(false);
        QTRY_VERIFY_WITH_TIMEOUT(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty(), 20'000);
        QTRY_VERIFY(!SureDeposu::dosyaVar(m.sure.dizin));
        QTRY_COMPARE_WITH_TIMEOUT(s->kayitlar(zeynep)[u"surePaylasimi"_s], QJsonValue(false), 20'000);
        QCOMPARE(s->kayitlar(zeynep)[u"hatalar"_s].toArray().size(), 1);
        m.oku(5, 50);
        m.paylasim.hataPaylas(false);
        QTRY_VERIFY_WITH_TIMEOUT(s->kayitlar(zeynep)[u"hatalar"_s].toArray().isEmpty(), 20'000);
        QVERIFY(QFile::exists(m.sure.dizin + u"/hata.jsonl"_s));
        QVERIFY(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty());

        // Eşitleme kapalıyken gönderilmez, silme yine gider.
        m.paylasim.surePaylas(true);
        m.oku(6, 60);
        QTRY_COMPARE_WITH_TIMEOUT(sayfaMs(s->kayitlar(zeynep), 6), 60'000, 20'000);
        m.vekil->onayiReddet();
        QTRY_VERIFY(!m.vekil->ormanHazir());
        m.oku(7, 70);
        m.paylasim.surePaylas(false);
        QTRY_VERIFY_WITH_TIMEOUT(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty(), 20'000);
        m.vekil->esitlemeyiAc();
        QTRY_VERIFY_WITH_TIMEOUT(m.vekil->ormanHazir(), 20'000);

        // Çıkarken okunan sayfa çıkan hesabındır ve cihazda bekler; yeni hesaba iki anahtar kapalı, ona sorulur.
        m.paylasim.surePaylas(true);
        m.sure.izleyici.yuzey(&m.okuyucu, {{{SAYFA, 0, 8}}, {}});
        m.sure.saniye(80);
        m.vekil->cikisYap();
        QTRY_COMPARE(m.paylasim.hesap(), QString());
        m.sure.saniye(80);
        QVERIFY(!m.sure.izleyici.olcuyor());
        const int once = m.istek;
        QVERIFY(m.baglan(s->kod(u"veli"_s)));
        QTRY_COMPARE_WITH_TIMEOUT(m.paylasim.soran(), veli, 20'000);
        QVERIFY(!m.paylasim.sureAcik() && !m.paylasim.hataAcik());
        m.paylasim.yanitla(veli, true, true);
        m.oku(9, 90);
        QTRY_COMPARE_WITH_TIMEOUT(sayfaMs(s->kayitlar(veli), 9), 90'000, 20'000);
        QCOMPARE(sayfaMs(s->kayitlar(veli), 8), 0);
        QCOMPARE(s->kayitlar(veli)[u"hatalar"_s].toArray().size(), 0);   // hata Zeynep'indi
        QVERIFY(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty());
        QVERIFY(m.istek > once);
        QCOMPARE(m.sure.kayit(zeynep).sayfalar.value(SAYFA + u"/0/8"_s).first, 80'000);

        // Kapanış: son süre, kapanış raporunun ardından süresi içinde gider.
        m.raporcu.kitapAcildi();
        m.sure.izleyici.yuzey(&m.okuyucu, {{{SAYFA, 0, 10}}, {}});
        m.sure.saniye(100);
        m.vekil->durdur();
        m.gonderici.durdur();
        QCOMPARE(sayfaMs(s->kayitlar(veli), 10), 100'000);
    }

    // Diske yazılamayan seçim 5 dakikalık zamanlayıcıda ve çıkarken yeniden denenir (bagla).
    void kaydedilemeyen_secim_yeniden_denenir()
    {
        for (const bool cikista : {false, true}) {
            bool yazilir = false;
            KayitIzni diskte;
            Masaustu m(std::make_shared<KayitIzinleri>(QHash<QString, KayitIzni>{{u"KK-0001"_s, {1, 0, {true}, {}}}},
                                                       [&](const QString&, const KayitIzni& i) {
                                                           if (yazilir)
                                                               diskte = i;
                                                           return yazilir;
                                                       }));
            m.izinler->paylas(u"KK-0001"_s, KayitTuru::Sure, false);
            QVERIFY(m.izinler->kaydedilemedi(u"KK-0001"_s, KayitTuru::Sure));
            yazilir = true;
            QObject* kaynak = cikista ? static_cast<QObject*>(qApp) : m.paylasim.findChild<QTimer*>();
            QVERIFY(kaynak && QMetaObject::invokeMethod(kaynak, cikista ? "aboutToQuit" : "timeout"));
            QVERIFY(!m.izinler->kaydedilemedi(u"KK-0001"_s, KayitTuru::Sure));
            QCOMPARE(diskte.sure, (KayitAnahtari{false, 1}));
        }
    }

    // Kapatmak ve elle silmek hesabın bütün cihazlarının kayıtlarını siler; bu bilgisayar hiç göndermemiş olsa da.
    void baska_cihazin_kayitlari()
    {
        const QString dizin = qEnvironmentVariable("KELAM_SUNUCU_DIZINI", QDir(kok_).filePath(u"server"_s));
        QFile kaynak(QDir(dizin).filePath(u"forest_server.py"_s));
        if (!kaynak.open(QIODevice::ReadOnly) || !kaynak.readAll().contains("hepsi"))
            QSKIP("Bu ağacın sunucusu hepsi=1'i bilmiyor (KELAM_SUNUCU_DIZINI ile başkası verilir): sınama KOŞMADI.");
        const auto s = sunucu();
        QVERIFY(s->ac(dizin));
        const QString zeynep = u"KK-0001"_s;
        Masaustu m;
        QVERIFY(m.baglan(s->kod(u"zeynep"_s)));
        QTRY_COMPARE_WITH_TIMEOUT(m.paylasim.soran(), zeynep, 20'000);

        KayitIstegi istek;
        istek.kod = kayitKodunuTemizle(s->takip({u"cihaz"_s, s->adres, zeynep, u"Telefon"_s})[u"kod"_s].toString());
        istek.onayZamani = QDateTime::currentMSecsSinceEpoch();
        istek.okuyucuAnahtari = OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::uret().acikNokta);
        istek.kurulumKimligi = u"telefon-kurulumu"_s;
        istek.tur = u"telefon"_s;
        const Kimlik telefon = KayitIstemcisi(QUrl(s->adres)).kayitOl(istek);
        HttpKayitSunucusu uc(telefon.sunucu, telefon.token);
        const QString gun = QDateTime::currentDateTimeUtc().date().toString(Qt::ISODate);
        int sira = 0;
        const auto gonder = [&] {
            const auto kutu = muhur::kutuMuhurle(QByteArray::fromBase64(qgetenv("KELAM_YONETICI_ANAHTARI")),
                                                 R"({"v":1,"sayfalar":[],"tdv":[]})", u"sureler:"_s + zeynep);
            uc.sureler(QJsonArray{QJsonObject{{u"gun"_s, gun}, {u"parca"_s, u"telefon0"_s}, {u"sira"_s, ++sira}, {u"kutu"_s, *kutu}}});
            return s->kayitlar(zeynep)[u"gunler"_s].toArray().size();
        };
        QCOMPARE(gonder(), 1);
        m.paylasim.sureleriSil();
        QTRY_VERIFY_WITH_TIMEOUT(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty(), 20'000);
        QCOMPARE(gonder(), 1);
        m.paylasim.yanitla(zeynep, false, false);
        QTest::qWait(500);
        QCOMPARE(s->kayitlar(zeynep)[u"gunler"_s].toArray().size(), 1);
        m.paylasim.surePaylas(true);
        m.paylasim.surePaylas(false);
        QTRY_VERIFY_WITH_TIMEOUT(s->kayitlar(zeynep)[u"gunler"_s].toArray().isEmpty(), 20'000);
    }

    void eski_sunucu()
    {
        KELAM_YAVAS();
        QTemporaryDir eski;
        QProcess git;
        git.setWorkingDirectory(kok_);
        git.setStandardOutputFile(eski.filePath(u"s.tar"_s));
        git.start(u"git"_s, {u"archive"_s, YAYINDAKI, u"server"_s});
        if (!git.waitForFinished(60'000) || git.exitCode() != 0
            || QProcess::execute(u"tar"_s, {u"-x"_s, u"-C"_s, eski.path(), u"-f"_s, eski.filePath(u"s.tar"_s)}) != 0)
            QSKIP("Yayındaki sunucu kodu git deposundan çıkarılamadı (sığ kopya?): sınama KOŞMADI.");
        const auto s = sunucu();
        QVERIFY(s->ac(eski.filePath(u"server"_s)));
        Masaustu m;
        QVERIFY(m.baglan(s->kod(u"zeynep"_s)));
        m.izinler->yanitla(u"KK-0001"_s, true, true);   // yeni sunucudayken açmıştı
        m.hatalar.yaz(HataKodu::Sozluk, std::runtime_error("gizli"));
        m.oku(3, 30);
        m.raporcu.baglandi();
        // Rapor gider ve alanı yoktur; kayıt uçlarına hiç gidilmez, süre cihazda bekler.
        Depo depo(QDir(m.veri.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        QTRY_VERIFY_WITH_TIMEOUT(depo.durum(rapor_durum::SON_TAM).has_value(), 20'000);
        QTest::qWait(500);
        QCOMPARE(m.istek.load(), 0);
        QCOMPARE(m.paylasim.soran(), QString());
        QVERIFY(!m.paylasim.metinler().isEmpty());
        QVERIFY(m.vekil->hesapBilgisi().bagli && m.vekil->ormanHazir());
    }
};

QTEST_MAIN(TstKayitSunucu)
#include "tst_kayit_sunucu.moc"
