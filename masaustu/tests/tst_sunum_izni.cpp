// "Sunumda görünsün" izni (Okur Sunum tasarımı §3): GERÇEK sunucuya (python3 server/forest_server.py, 127.0.0.1, geçici
// dizin) karşı masaüstünün gerçek veri servisi; hesabı ve ikinci cihazı tests/yardimci/takip_vekili.py açar, sunucudaki
// izin satırlarını o okur. Bağlantı kesikliği ve sunucu hataları, gerçek istemcinin önüne konan ArizaliSunucu ile.
//
// Sınama işlevleri sırayla aynı sunucuyu, "masaustu" (1. cihaz) ve "ikinci" (aynı hesabın 2. cihazı) veri dizinlerini
// kullanır. python3'te cryptography ya da sunucu kaynağı yoksa QSKIP; KELAM_KABUL_ZORUNLU=1 iken QFAIL.

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <functional>
#include <utility>

#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/plan/PlanAlici.h"

using namespace kelam;
using namespace Qt::StringLiterals;
namespace M = kelam::SunumMetinleri;

namespace {

constexpr qint64 SANIYE = 1000;

QMutex iletiKilidi;
QStringList iletiListesi;
QtMessageHandler oncekiIsleyici = nullptr;
void iletiTopla(QtMsgType tur, const QMessageLogContext& baglam, const QString& ileti)
{
    {
        const QMutexLocker kilit(&iletiKilidi);
        iletiListesi.append(ileti);
    }
    if (oncekiIsleyici)
        oncekiIsleyici(tur, baglam, ileti);
}

// Bağlantının sınamada verilen hâli ve giden Sunum istekleri.
struct Ariza {
    bool agYok = false;         // hiçbir istek sunucuya ulaşmaz
    bool yanitKayip = false;    // istek ulaşır, yanıtı gelmez
    bool yanitBos = false;      // istek ulaşır, yanıtı sunumIzni taşımaz
    bool kutuYok = false;       // gelen kutusu ulaşmaz
    std::function<void()> kutudan;   // gelen kutusunun yanıtı alındı, çağırana daha dönmedi (bir kez)
    int durum = 0;              // Sunum ucunun yerine bu HTTP hatası (0: gerçek sunucu)
    QStringList sunum;          // "ac:<ad>" / "kapat"; ulaşmasa da
};

class ArizaliSunucu : public PlanSunucusu {
public:
    ArizaliSunucu(const QUrl& sunucu, const QString& token, Ariza* a) : ic_(sunucu, token), a_(a) {}
    QJsonObject gelenKutusu() override
    {
        agi();
        if (a_->kutuYok)
            throw AgHatasi("gelen kutusu gelmedi");
        const QJsonObject yanit = ic_.gelenKutusu();
        if (const auto is = std::exchange(a_->kutudan, {}))
            is();
        return yanit;
    }
    QJsonObject plan(const QString& id) override { return agi(), ic_.plan(id); }
    QJsonObject rapor(const QJsonObject& r, const std::optional<QJsonObject>& l, const std::optional<QString>& n) override
    {
        return agi(), ic_.rapor(r, l, n);
    }
    QJsonObject durum(const QJsonObject& l) override { return agi(), ic_.durum(l); }
    QJsonObject sunumIzni(bool acik, const QString& ad) override
    {
        a_->sunum << (acik ? u"ac:"_s + ad : u"kapat"_s);
        agi();
        if (a_->durum)
            throw SunucuHatasi(a_->durum, u"not_found"_s, u"yok"_s);
        const QJsonObject yanit = ic_.sunumIzni(acik, ad);
        if (a_->yanitKayip)
            throw AgHatasi("yanıt gelmedi");
        return a_->yanitBos ? QJsonObject{} : yanit;
    }

private:
    void agi() const
    {
        if (a_->agYok)
            throw AgHatasi("ağ yok");
    }
    HttpPlanSunucusu ic_;
    Ariza* a_;
};

struct Masaustu {
    Masaustu(const QString& dizin, qint64* saat, Ariza* ariza)
    {
        const QString sirYolu = QDir(dizin).filePath(u"sirlar.json"_s);
        s.saatAyarla([saat] { return *saat; });
        s.sirDeposuFabrikasiAyarla([sirYolu](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(sirYolu);
        });
        s.planSunucusuFabrikasiAyarla([ariza](const QUrl& u, const QString& t) -> std::unique_ptr<PlanSunucusu> {
            return std::make_unique<ArizaliSunucu>(u, t, ariza);
        });
        s.baslat(QDir(dizin).filePath(u"veri"_s));
        s.hesapYukle(1);
    }
    HesapBilgisi bilgi() { return HesapDeposu(*s.depo(), nullptr).bilgi(); }
    VeriServisi s;
};

} // namespace

class TstSunumIzni : public QObject {
    Q_OBJECT

    QTemporaryDir dizin_;
    QString python_, vekil_, adres_, bir_, iki_, hesap_;
    QProcess sunucu_;
    qint64 saat_ = 1'766'700'000'000;
    Ariza ariza_;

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
    // Sunucudaki izin satırları (hesap → ad); okunamazsa "?" anahtarlı (hiçbir beklentiyle eşleşmez).
    QVariantMap izinler()
    {
        const QJsonValue v = takip({u"sunum"_s, dizin_.path()}).value(u"izinler"_s);
        return v.isObject() ? v.toObject().toVariantMap() : QVariantMap{{u"?"_s, u"?"_s}};
    }
    void yenile(Masaustu& m)
    {
        saat_ += 11 * SANIYE;
        m.s.planlariYenile(true);
    }
    [[nodiscard]] bool baglan(Masaustu& m, const QString& kod)
    {
        QSignalSpy bitti(&m.s, &VeriServisi::kayitBitti);
        m.s.kayitOl(varsayilanSunucu(), kod, saat_, 2);
        return bitti.size() == 1 && bitti.first().first().value<KayitSonucu>().tur == KayitSonucu::Tur::Tamam;
    }
    // sunumAc'ın sonucu: başarıda boş, değilse gösterilecek metin.
    QString ac(Masaustu& m, const QString& ad, bool yalnizAd = false)
    {
        QSignalSpy sonuc(&m.s, &VeriServisi::sunumSonucu);
        m.s.sunumAc(m.bilgi().kullanici, ad, yalnizAd);
        if (sonuc.size() != 1)
            return u"sonuç %1 kez bildirildi"_s.arg(sonuc.size());
        return sonuc.first().at(0).toBool() ? QString() : u"!"_s + sonuc.first().at(1).toString();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dizin_.isValid());
        const QString kok = qEnvironmentVariable("KELAM_DEPO_KOKU");
        QVERIFY2(!kok.isEmpty(), "KELAM_DEPO_KOKU (kelam_test verir)");
        python_ = QStandardPaths::findExecutable(u"python3"_s);
        if (python_.isEmpty() || QProcess::execute(python_, {u"-c"_s, u"import cryptography"_s}) != 0
            || !QFile::exists(QDir(kok).filePath(u"server/forest_server.py"_s))) {
            const char* neden = "python3, cryptography ya da sunucu kaynağı yok: Sunum izni sınaması KOŞMADI. Kapı "
                                "koşusunda (KELAM_KABUL_ZORUNLU=1) bu düşüştür.";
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
        qputenv("KELAM_SUNUCU", adres_.toUtf8());
        qputenv("KELAM_YONETICI_ANAHTARI", kurulum.value(u"yonetici"_s).toString().toUtf8());
        bir_ = dizin_.filePath(u"masaustu"_s);
        iki_ = dizin_.filePath(u"ikinci"_s);
        QVERIFY(QDir().mkpath(bir_) && QDir().mkpath(iki_));

        const QJsonObject h = takip({u"hesap"_s, adres_, u"okur"_s, u"Okur"_s, u"Masaüstü"_s});
        hesap_ = h.value(u"userId"_s).toString();
        {
            Masaustu m(bir_, &saat_, &ariza_);
            QVERIFY(baglan(m, h.value(u"kod"_s).toString()));
        }
        Masaustu m(iki_, &saat_, &ariza_);
        QVERIFY(baglan(m, takip({u"cihaz"_s, adres_, hesap_, u"İkinci"_s}).value(u"kod"_s).toString()));
        m.s.onayVer();
        QVERIFY(m.s.ormanHazir() || m.s.depo());
    }

    void init() { ariza_ = {}; }

    void cleanupTestCase()
    {
        if (oncekiIsleyici)
            qInstallMessageHandler(oncekiIsleyici);
        if (sunucu_.state() != QProcess::NotRunning) {
            sunucu_.terminate();
            if (!sunucu_.waitForFinished(5000))
                sunucu_.kill();
            sunucu_.waitForFinished(5000);
        }
    }

    // Metin tasarım §3'tekiyle harfi harfine; telefon aynısını gösterir.
    void metinler()
    {
        QCOMPARE(M::SURUM, 1);
        QCOMPARE(M::METIN,
                 u"Açarsan bütün kitaplardaki notların ve vurguların, baktığın kelimeler ve onlara yazdığın notlar, okuma "
                 "sürelerin, okuduğun günler ve kaldığın yer, adınla birlikte Okur Sunum programında, birlikte konuşulurken "
                 "ekranda gösterilebilir. Kendi eklediğin kitapların adları ve onlardan aldığın alıntılar da buna dahildir. "
                 "Öbür okurlar kendi Okur'larında bunları göremez. Kapatınca sunumdan kalkar."_s);
        QCOMPARE(M::BASLIK, u"Sunum"_s);
        QCOMPARE(M::ANAHTAR, u"Sunumda görünsün"_s);
        QCOMPARE(M::AC, u"Aç"_s);
        QCOMPARE(M::BEKLIYOR, u"Kapatılıyor, bağlantı bekleniyor"_s);
        QCOMPARE(M::CIKIS_ACIK, u"Sunumda görünme iznin açık; çıkış yapınca da açık kalır. Görünmek istemiyorsan önce Sunum "
                                "bölümünden kapat."_s);
        // Eşitleme onayı ayrı: sürümü ve metni bu izinle değişmedi.
        QVERIFY(!EsitlemeOnayiMetinleri::METIN.contains(u"unum"_s));
    }

    // Yetenek ve izin yalnız sunucudan öğrenilir; öntanım kapalı.
    void sunucu_soyleyince_bilinir()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        QVERIFY(!m.bilgi().yetenek.contains(M::YETENEK));
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumKapaniyor);
        yenile(m);
        QVERIFY(m.bilgi().yetenek.contains(M::YETENEK));
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumKapaniyor);
        QCOMPARE(izinler(), QVariantMap{});
    }

    // Eşitleme kapalıyken istek hiç gitmez; adsız da gitmez; sunucu onaylamadan açık görünmez.
    void acmak_sunucunun_onayini_bekler()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::ESITLEME_GEREKLI);
        QCOMPARE(ariza_.sunum, QStringList{});
        m.s.onayVer();
        QCOMPARE(ac(m, u" \n\u200b "_s), u"!"_s + M::AD_GEREKLI);
        QCOMPARE(ariza_.sunum, QStringList{});

        // Kesin ret belirsizlik bırakmaz.
        ariza_.durum = 404;
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::ACILAMADI);
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumBelirsiz);
        // Yanıtsız kalan bırakır; ondan sonraki kesin ret de onu silmez, gelen kutusu siler.
        ariza_ = {};
        ariza_.agYok = true;
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::YANIT_YOK);
        QVERIFY(!m.bilgi().sunumAcik && m.bilgi().sunumBelirsiz);
        ariza_ = {};
        ariza_.durum = 404;
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::ACILAMADI);
        QVERIFY(m.bilgi().sunumBelirsiz);
        m.s.esitle(u"elle"_s);
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumBelirsiz);
        // Sunucunun kendi hatası da yanıtsızlıktır. Hemen sorulan gelen kutusunun "kapalı"sı, istek hâlâ yolda olabileceği
        // için kesin sayılmaz; sıradaki eşitlemede (planların 5 dakikalık arası beklenmeden) yeniden sorulur.
        ariza_.durum = 502;
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::YANIT_YOK);
        QVERIFY(!m.bilgi().sunumAcik && m.bilgi().sunumBelirsiz);
        QVERIFY(!m.s.depo()->durum(plan_durum::SON_DENEME));
        QCOMPARE(izinler(), QVariantMap{});
        m.s.esitle(u"elle"_s);
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumBelirsiz);

        // Yanıtı kaybolan istek sunucuda açıldıysa gelen kutusu hemen söyler: sonuç başarıdır. Ad onaylanmadı, söylenmez.
        ariza_ = {};
        ariza_.yanitKayip = true;
        QCOMPARE(ac(m, u"Ali"_s), QString());
        QVERIFY(m.bilgi().sunumAcik && !m.bilgi().sunumBelirsiz);
        QCOMPARE(m.bilgi().sunumAdi, QString());
        QCOMPARE(izinler(), (QVariantMap{{hesap_, u"Ali"_s}}));
        ariza_ = {};

        QCOMPARE(ac(m, u"  Ali \n Veli "_s), QString());
        QVERIFY(m.bilgi().sunumAcik);
        QCOMPARE(m.bilgi().sunumAdi, u"Ali Veli"_s);
        QCOMPARE(izinler(), (QVariantMap{{hesap_, u"Ali Veli"_s}}));
    }

    void ad_sonradan_degisir()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        QVERIFY(m.bilgi().sunumAcik);
        QCOMPARE(ac(m, u"Ayşe"_s, true), QString());
        QCOMPARE(m.bilgi().sunumAdi, u"Ayşe"_s);
        QCOMPARE(izinler(), (QVariantMap{{hesap_, u"Ayşe"_s}}));
        ariza_.agYok = true;
        QCOMPARE(ac(m, u"Fatma"_s, true), u"!"_s + M::YANIT_YOK);
        QVERIFY(m.bilgi().sunumAcik && !m.bilgi().sunumBelirsiz);
        QCOMPARE(m.bilgi().sunumAdi, u"Ayşe"_s);
        QVERIFY(!m.s.depo()->durum(plan_durum::SON_DENEME));
    }

    // İzin hesabındır: öbür cihazdaki açma ve kapatma gelen kutusundan görülür. Öbür cihazda kapatılmış izni, bundan
    // habersiz bir ad değişikliği yeniden açmaz.
    void baska_cihazdaki_degisiklik_yansir()
    {
        Masaustu a(bir_, &saat_, &ariza_), b(iki_, &saat_, &ariza_);
        QVERIFY(!b.bilgi().sunumAcik);
        yenile(b);
        QVERIFY(b.bilgi().sunumAcik);
        QCOMPARE(b.bilgi().sunumAdi, QString());   // sunucu adı söylemez; öbür cihazınki uydurulmaz
        QSignalSpy bildirim(&b.s, &VeriServisi::hesapDegisti);
        yenile(b);
        QCOMPARE(bildirim.size(), 0);   // değişmeyen izin yeniden bildirilmez

        b.s.sunumKapat(hesap_);
        QCOMPARE(izinler(), QVariantMap{});
        QVERIFY(a.bilgi().sunumAcik);   // a daha duymadı
        QCOMPARE(ac(a, u"Zeynep"_s, true), u"!"_s + M::BASKA_CIHAZDA_KAPANDI);
        QCOMPARE(izinler(), QVariantMap{});
        QVERIFY(!a.bilgi().sunumAcik);

        QCOMPARE(ac(b, u"Zeynep"_s), QString());
        yenile(a);
        QVERIFY(a.bilgi().sunumAcik);
        QCOMPARE(a.bilgi().sunumAdi, QString());   // eski ad ("Ayşe") bu izninki değil
    }

    // Kapatma ulaşana dek kapandı denmez: sunucunun hâlâ "açık" demesi, uygulamanın kapanıp açılması ve 404 onu düşürmez.
    void ulasmayan_kapatma_bekler()
    {
        {
            Masaustu m(bir_, &saat_, &ariza_);
            ariza_.agYok = true;
            m.s.sunumKapat(hesap_);
            QCOMPARE(ariza_.sunum, QStringList{u"kapat"_s});
            QVERIFY(m.bilgi().sunumKapaniyor && !m.bilgi().sunumAcik);
            ariza_ = {};
            QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::BEKLIYOR);   // önce kapanır
            yenile(m);   // sunucu: sunumIzni true
            QVERIFY(m.bilgi().sunumKapaniyor && !m.bilgi().sunumAcik);
            QCOMPARE(ariza_.sunum, QStringList{});
            QCOMPARE(izinler().size(), 1);
        }
        Masaustu m(bir_, &saat_, &ariza_);
        QVERIFY(m.bilgi().sunumKapaniyor);
        ariza_.durum = 404;
        m.s.esitle(u"elle"_s);
        m.s.esitle(u"elle"_s);
        QCOMPARE(ariza_.sunum, (QStringList{u"kapat"_s, u"kapat"_s}));
        QVERIFY(m.bilgi().sunumKapaniyor);
        ariza_ = {};
        QSignalSpy bildirim(&m.s, &VeriServisi::hesapDegisti);
        m.s.esitle(u"elle"_s);
        QVERIFY(!m.bilgi().sunumKapaniyor && !m.bilgi().sunumAcik);
        QCOMPARE(bildirim.last().first().value<HesapBilgisi>().sunumKapaniyor, false);
        QCOMPARE(izinler(), QVariantMap{});
        m.s.esitle(u"elle"_s);
        QCOMPARE(ariza_.sunum, QStringList{u"kapat"_s});   // biten istek yinelenmez
    }

    // Bekleyen kapatma hesabınındır: çıkışta son kez denenir, başka hesaba bağlanınca gitmez, o hesaba dönünce gider.
    void bekleyen_kapatma_baska_hesaba_gitmez()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        QCOMPARE(ac(m, u"Ali"_s), QString());
        ariza_.agYok = true;
        m.s.sunumKapat(hesap_);
        m.s.cikis();
        QCOMPARE(ariza_.sunum, (QStringList{u"ac:Ali"_s, u"kapat"_s, u"kapat"_s}));
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumKapaniyor);
        ariza_ = {};

        const QJsonObject b = takip({u"hesap"_s, adres_, u"baska"_s, u"Başka"_s, u"Masaüstü"_s});
        const QString baska = b.value(u"userId"_s).toString();
        QVERIFY(baglan(m, b.value(u"kod"_s).toString()));
        QCOMPARE(m.bilgi().kullanici, baska);
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumKapaniyor);
        m.s.onayVer();
        m.s.esitle(u"elle"_s);
        m.s.sunumKapat(hesap_);   // ekranda kalmış eski hesabın basışı: yeni hesaba uygulanmaz
        QCOMPARE(ariza_.sunum, QStringList{});
        QCOMPARE(ac(m, u"Başka"_s), QString());
        QCOMPARE(izinler(), (QVariantMap{{hesap_, u"Ali"_s}, {baska, u"Başka"_s}}));

        // Eski hesaba dönüş: öbürünün açık izni burada görünmez, kendi kapatması gider.
        QVERIFY(baglan(m, takip({u"cihaz"_s, adres_, hesap_, u"Masaüstü"_s}).value(u"kod"_s).toString()));
        QVERIFY(!m.bilgi().sunumAcik && m.bilgi().sunumKapaniyor);
        QCOMPARE(m.bilgi().sunumAdi, QString());
        m.s.esitle(u"elle"_s);   // eşitleme onayı daha verilmedi: kapatmak onu istemez
        QVERIFY(!m.bilgi().sunumKapaniyor);
        QCOMPARE(izinler(), (QVariantMap{{baska, u"Başka"_s}}));
        m.s.onayVer();
    }

    // Çevrimiçi çıkış bekleyen kapatmayı geride bırakmaz.
    void cikista_bekleyen_kapatma_gider()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        QCOMPARE(ac(m, u"Ali"_s), QString());
        ariza_.agYok = true;
        m.s.sunumKapat(hesap_);
        ariza_ = {};
        QVERIFY(izinler().contains(hesap_));
        m.s.cikis();
        QVERIFY(!izinler().contains(hesap_));
        QVERIFY(baglan(m, takip({u"cihaz"_s, adres_, hesap_, u"Masaüstü"_s}).value(u"kod"_s).toString()));
        QVERIFY(!m.bilgi().sunumKapaniyor);
        m.s.onayVer();
    }

    // Eşitlemeyi her cihazda kapatmak izni de bitirir; yalnız bu bilgisayarda kapatmak bitirmez (izin hesabındır) ve
    // izin o hâlde de kapatılabilir.
    void esitleme_kapaninca()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        QCOMPARE(ac(m, u"Ali"_s), QString());
        m.s.onayiReddet();
        QVERIFY(m.bilgi().sunumAcik);
        QVERIFY(izinler().contains(hesap_));
        m.s.sunumKapat(hesap_);
        QVERIFY(!m.bilgi().sunumAcik && !m.bilgi().sunumKapaniyor);
        QVERIFY(!izinler().contains(hesap_));

        m.s.onayVer();
        QCOMPARE(ac(m, u"Ali"_s), QString());
        m.s.onayiGeriAl();
        QVERIFY(!m.bilgi().sunumAcik);
        QVERIFY(!izinler().contains(hesap_));
        m.s.onayVer();
        yenile(m);
        QVERIFY(!m.bilgi().sunumAcik);   // eşitlemeyi yeniden açmak izni açmaz
    }

    // Açmanın sonucu öğrenilemedi, sunucuda açıldı: uygulama yeniden açılsa da unutulmaz. Vazgeçmek kalıcı kapatmadır.
    void belirsiz_acma_unutulmaz()
    {
        for (const bool bos : {false, true}) {
            ariza_ = {};
            {
                Masaustu m(bir_, &saat_, &ariza_);
                ariza_.yanitKayip = !bos;
                ariza_.yanitBos = bos;
                ariza_.kutuYok = true;
                QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::YANIT_YOK);
                QVERIFY(m.bilgi().sunumBelirsiz && !m.bilgi().sunumAcik);
                QVERIFY(!m.s.depo()->durum(plan_durum::SON_DENEME));
                QVERIFY(izinler().contains(hesap_));
            }
            Masaustu m(bir_, &saat_, &ariza_);
            QVERIFY(m.bilgi().sunumBelirsiz);
            ariza_ = {};
            ariza_.agYok = true;
            m.s.sunumKapat(hesap_);
            QVERIFY(m.bilgi().sunumKapaniyor && !m.bilgi().sunumBelirsiz);
            ariza_ = {};
            m.s.esitle(u"elle"_s);
            QCOMPARE(ariza_.sunum, QStringList{u"kapat"_s});
            QVERIFY(!m.bilgi().sunumKapaniyor && !m.bilgi().sunumBelirsiz && !m.bilgi().sunumAcik);
            QVERIFY(!izinler().contains(hesap_));
        }
    }

    // Eşitleme her cihazda kapandı: sunucuda izin de belirsizlik de kalmadı.
    void onay_geri_alininca_belirsizlik_biter()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        ariza_.yanitKayip = ariza_.kutuYok = true;
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::YANIT_YOK);
        QVERIFY(m.bilgi().sunumBelirsiz);
        m.s.onayiGeriAl();
        QVERIFY(!m.bilgi().sunumBelirsiz);
        QVERIFY(!izinler().contains(hesap_));
        ariza_ = {};
        m.s.onayVer();
    }

    // İşaret istekten önce kalıcı olur; yazılamazsa istek hiç gitmez.
    void isaret_yazilamazsa_istek_gitmez()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        const auto calistir = [this](const QString& sql) {
            bool tamam = false;
            {
                QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"yan"_s);
                db.setDatabaseName(QDir(bir_).filePath(u"veri/kelam.sqlite"_s));
                tamam = db.open() && QSqlQuery(db).exec(sql);
            }
            QSqlDatabase::removeDatabase(u"yan"_s);
            return tamam;
        };
        QVERIFY(calistir(u"CREATE TRIGGER belirsiz_yazilamaz BEFORE INSERT ON durum WHEN NEW.anahtar = 'hesap.sunum_belirsiz' "
                         "BEGIN SELECT RAISE(ABORT, 'sinama'); END"_s));
        QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::KAYDEDILEMEDI);
        QCOMPARE(ariza_.sunum, QStringList{});
        QVERIFY(calistir(u"DROP TRIGGER belirsiz_yazilamaz"_s));
        QVERIFY(!m.bilgi().sunumBelirsiz);
    }

    // Açmadan önce sorulmuş, yanıtı ("kapalı") açma istendikten sonra dönen gelen kutusu açılmış izni kapatmaz.
    void gec_gelen_kapali_acik_izni_ezmez()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        ariza_.yanitKayip = true;
        QSignalSpy sonuc(&m.s, &VeriServisi::sunumSonucu);
        ariza_.kutudan = [&] {
            QMetaObject::invokeMethod(&m.s, [&] { m.s.sunumAc(hesap_, u"Ali"_s, false); }, Qt::QueuedConnection);
        };
        yenile(m);
        QTRY_COMPARE(sonuc.size(), 1);
        QVERIFY(sonuc.first().at(0).toBool());
        QVERIFY(m.bilgi().sunumAcik && !m.bilgi().sunumBelirsiz);
        ariza_ = {};
        m.s.sunumKapat(hesap_);
        QVERIFY(!izinler().contains(hesap_));
    }

    // Arayüz (VeriVekili): basılınca, veri iş parçacığı daha yazmadan "Kapatılıyor"; yeteneksiz sunucuda görünmez.
    void vekil_hemen_bekliyor_der()
    {
        {
            Masaustu m(bir_, &saat_, &ariza_);
            QCOMPARE(ac(m, u"Ali"_s), QString());
        }
        VeriVekili* v = VeriVekili::ornek();
        const QString sirYolu = QDir(bir_).filePath(u"sirlar.json"_s);
        v->sirDeposuFabrikasiAyarla([sirYolu](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(sirYolu);
        });
        QVERIFY(!v->sunum().value(u"gorunur"_s).toBool());
        v->baslat(QDir(bir_).filePath(u"veri"_s));
        QTRY_VERIFY(v->sunum().value(u"gorunur"_s).toBool());
        QVERIFY(v->sunum().value(u"acik"_s).toBool());
        QCOMPARE(v->sunum().value(u"ad"_s).toString(), u"Ali"_s);

        QSignalSpy sonuc(v, &VeriVekili::sunumSonucu);
        v->sunumAdiniDegistir(u"Veli"_s);
        QTRY_COMPARE(sonuc.size(), 1);
        QVERIFY(sonuc.first().at(0).toBool());
        QCOMPARE(v->sunum().value(u"ad"_s).toString(), u"Veli"_s);

        v->sunumKapat();
        QVERIFY(v->sunum().value(u"kapaniyor"_s).toBool());
        QVERIFY(!v->sunum().value(u"acik"_s).toBool());
        QTRY_VERIFY(!v->sunum().value(u"kapaniyor"_s).toBool());
        QVERIFY(!v->sunum().value(u"acik"_s).toBool());
        QVERIFY(!izinler().contains(hesap_));
        v->sunumAc(u"Ali"_s);
        QVERIFY(!v->sunum().value(u"acik"_s).toBool());   // sunucu onaylamadan açık görünmez
        QTRY_VERIFY(v->sunum().value(u"acik"_s).toBool());
        v->durdur();
        // Durmuş veri servisi: istek kaybolmaz, "açılmadı" denir.
        sonuc.clear();
        v->sunumAc(u"Ali"_s);
        QCOMPARE(sonuc.size(), 1);
        QVERIFY(!sonuc.first().at(0).toBool());
    }

    // Arayüz (VeriVekili): sonucu bilinmeyen açma söylenir; gelen kutusu gerçeği getirince biter.
    void vekil_belirsizi_soyler()
    {
        {
            Masaustu m(bir_, &saat_, &ariza_);
            m.s.sunumKapat(hesap_);
            ariza_.yanitKayip = ariza_.kutuYok = true;
            QCOMPARE(ac(m, u"Ali"_s), u"!"_s + M::YANIT_YOK);
        }
        VeriVekili* v = VeriVekili::ornek();
        v->baslat(QDir(bir_).filePath(u"veri"_s));
        QTRY_VERIFY(v->sunum().value(u"belirsiz"_s).toBool());
        QVERIFY(v->sunum().value(u"gorunur"_s).toBool() && !v->sunum().value(u"acik"_s).toBool());
        v->esitle(u"elle"_s);
        QTRY_VERIFY(v->sunum().value(u"acik"_s).toBool());
        QVERIFY(!v->sunum().value(u"belirsiz"_s).toBool());
        v->sunumKapat();
        QTRY_VERIFY(!v->sunum().value(u"kapaniyor"_s).toBool());
        QVERIFY(!izinler().contains(hesap_));
        v->durdur();
    }

    // Cihazın bağlantısı kaldırılmış (401): kapatma bekler, bağlantı düşer; kapandı denmez.
    void reddedilen_cihazda_kapatma_bekler()
    {
        Masaustu m(bir_, &saat_, &ariza_);
        ariza_.durum = 401;
        QSignalSpy red(&m.s, &VeriServisi::kimlikReddedildi);
        m.s.sunumKapat(hesap_);
        QCOMPARE(red.size(), 1);
        QVERIFY(m.bilgi().sunumKapaniyor && !m.bilgi().sunumAcik);
    }

    void gunluge_ad_yazilmaz()
    {
        QFile f(dizin_.filePath(u"sunucu.log"_s));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QMutexLocker kilit(&iletiKilidi);
        const QString hepsi = QString::fromUtf8(f.readAll()) + iletiListesi.join(u'\n');
        QVERIFY(hepsi.contains(u"listening on 127.0.0.1:"_s));
        for (const QString& ad : {u"Ali"_s, u"Veli"_s, u"Ayşe"_s, u"Zeynep"_s, u"Fatma"_s})
            QVERIFY2(!hepsi.contains(ad), qPrintable(ad));
    }
};

QTEST_GUILESS_MAIN(TstSunumIzni)
#include "tst_sunum_izni.moc"
