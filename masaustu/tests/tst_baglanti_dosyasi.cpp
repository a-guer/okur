// Masaüstü 6 Task 1: bağlantı dosyası (okur-baglanti.json) çözümü, saklanması ve adres/anahtar öncelikleri.
// Öncelik: ortam değişkeni > içe aktarılmış bağlantı dosyası > hiçbiri (boş). Anahtarlar yalnız bu sınamada üretilen
// geçici P-256 anahtarlarıdır; adresler 127.0.0.1'dir.
// Task 2: bağlantı dosyası (ve ortam değişkeni) yokken eşitleme, plan, Takip raporu ve sözlük ağa çıkmaz ve her tikte
// günlüğe bir şey yazmaz; içe aktarınca aynı çağrılar ağa çıkar.

#include <QtTest>

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>

#include "arayuz/SozlukServisi.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/plan/Muhur.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/sozluk/SozlukIstemci.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahtePlanSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

// Sınama bitince ortam değişkenini eski hâline döndürür (yoksa siler).
class OrtamKoruyucu {
public:
    explicit OrtamKoruyucu(const char* ad) : ad_(ad), vardi_(qEnvironmentVariableIsSet(ad)), eski_(qgetenv(ad)) {}
    ~OrtamKoruyucu()
    {
        if (vardi_)
            qputenv(ad_, eski_);
        else
            qunsetenv(ad_);
    }
    OrtamKoruyucu(const OrtamKoruyucu&) = delete;
    OrtamKoruyucu& operator=(const OrtamKoruyucu&) = delete;

private:
    const char* ad_;
    bool vardi_;
    QByteArray eski_;
};

QString geciciAnahtar() { return OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::uret().acikNokta); }

// Biçim kuralına uyan (88 karakter, ^B[A-P][A-Za-z0-9+/]+=$) ama eğri üstünde olmayan bir nokta.
QString egriDisiAnahtar()
{
    for (;;) {
        QByteArray nokta = OkuyucuAnahtari::uret().acikNokta;
        nokta[64] = char(nokta[64] ^ 0x01);
        const QByteArray b64 = nokta.toBase64();
        if (!muhur::yoneticiNoktasiCoz(b64))
            return QString::fromLatin1(b64);
    }
}

QJsonObject gecerliNesne(const QString& anahtar)
{
    return QJsonObject{
        {u"tur"_s, u"okur-baglanti"_s},
        {u"surum"_s, 1},
        {u"kayitSunucusu"_s, u"http://127.0.0.1:8787/"_s},
        {u"sozlukSunucusu"_s, u"http://127.0.0.1:8790"_s},
        {u"yoneticiAnahtari"_s, anahtar},
    };
}

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

// Bütün iletileri (bütün iş parçacıklarından, debug dahil) toplar; QTest::ignoreMessage kullanılmaz.
struct IletiToplayici {
    static inline QMutex kilit;
    static inline QStringList iletiler;
    static inline QtMessageHandler onceki = nullptr;
    static void isle(QtMsgType tur, const QMessageLogContext& b, const QString& m)
    {
        {
            QMutexLocker k(&kilit);
            iletiler.append(qFormatLogMessage(tur, b, m));
        }
        if (onceki)
            onceki(tur, b, m);
    }
    IletiToplayici()
    {
        QMutexLocker k(&kilit);
        iletiler.clear();
        onceki = qInstallMessageHandler(&IletiToplayici::isle);
        QLoggingCategory::setFilterRules(u"*.debug=true\nqt.*.debug=false"_s);
    }
    ~IletiToplayici()
    {
        qInstallMessageHandler(onceki);
        QLoggingCategory::setFilterRules(QString());
    }
    IletiToplayici(const IletiToplayici&) = delete;
    IletiToplayici& operator=(const IletiToplayici&) = delete;
    QStringList al() const { QMutexLocker k(&kilit); return iletiler; }
};

const QString KULLANICI = u"u1"_s;
const QUrl ESKI_SUNUCU(u"http://127.0.0.1:9/"_s);   // hesabın bağlandığı (eski sürümde gömülü) adres
constexpr qint64 TIK_MS = 5 * 60 * 1000;            // OrmanRaporcu::ARALIK_MS

RaporIstegi raporIstegi(const QString& neden)
{
    RaporIstegi i;
    i.neden = neden;
    return i;
}

RaporIstegi canliDurumIstegi()
{
    RaporIstegi i;
    i.neden = u"okuma_durumu"_s;
    i.yalnizDurum = true;
    i.canli = QJsonObject{{u"reason"_s, i.neden}, {u"liveSharing"_s, true}, {u"reading"_s, QJsonValue::Null}};
    return i;
}

} // namespace

class TstBaglantiDosyasi : public QObject {
    Q_OBJECT

    QTemporaryDir dizin_;
    QString anahtar_;
    std::unique_ptr<OrtamKoruyucu> ayarKoruyucu_;

    // Uygulamanın varsayılan ayar deposu (KELAM_AYAR_DOSYASI): baglantiDosyasi::etkin() buradan okur.
    QString ayarYolu() const { return dizin_.filePath(u"ayarlar.ini"_s); }
    void kurulumuKaydet(const baglantiDosyasi::Bilgi& b)
    {
        QSettings a(ayarYolu(), QSettings::IniFormat);
        baglantiDosyasi::kaydet(a, b);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dizin_.isValid());
        anahtar_ = geciciAnahtar();
        QCOMPARE(anahtar_.size(), 88);
        ayarKoruyucu_ = std::make_unique<OrtamKoruyucu>("KELAM_AYAR_DOSYASI");
        qputenv("KELAM_AYAR_DOSYASI", ayarYolu().toUtf8());
    }

    void init() { QFile::remove(ayarYolu()); }

    void cleanupTestCase() { ayarKoruyucu_.reset(); }

    // ---- Çözüm ve saklama ----

    void gecerli_dosya_gidip_gelir()
    {
        const auto sonuc = baglantiDosyasi::coz(json(gecerliNesne(anahtar_)));
        QVERIFY2(sonuc.bilgi.has_value(), qPrintable(sonuc.hata));
        QVERIFY(sonuc.hata.isEmpty());
        QCOMPARE(sonuc.bilgi->kayitSunucusu, QUrl(u"http://127.0.0.1:8787/"_s));
        QCOMPARE(sonuc.bilgi->sozlukSunucusu, QUrl(u"http://127.0.0.1:8790"_s));
        QCOMPARE(sonuc.bilgi->yoneticiAnahtari, anahtar_);

        const QString yol = dizin_.filePath(u"gidip-gelir.ini"_s);
        {
            QSettings a(yol, QSettings::IniFormat);
            baglantiDosyasi::kaydet(a, *sonuc.bilgi);
            QCOMPARE(a.value(u"baglanti/kayitSunucusu"_s).toString(), u"http://127.0.0.1:8787/"_s);
            QCOMPARE(a.value(u"baglanti/sozlukSunucusu"_s).toString(), u"http://127.0.0.1:8790"_s);
            QCOMPARE(a.value(u"baglanti/yoneticiAnahtari"_s).toString(), anahtar_);
        }
        const QSettings okunan(yol, QSettings::IniFormat);
        const auto geri = baglantiDosyasi::yukle(okunan);
        QVERIFY(geri.has_value());
        QVERIFY(*geri == *sonuc.bilgi);
    }

    void https_adres_kabul_edilir()
    {
        QJsonObject o = gecerliNesne(anahtar_);
        o[u"kayitSunucusu"_s] = u"https://127.0.0.1/"_s;
        const auto sonuc = baglantiDosyasi::coz(json(o));
        QVERIFY2(sonuc.bilgi.has_value(), qPrintable(sonuc.hata));
        QCOMPARE(sonuc.bilgi->kayitSunucusu, QUrl(u"https://127.0.0.1/"_s));
    }

    void bilinmeyen_alanlar_yok_sayilir()
    {
        QJsonObject o = gecerliNesne(anahtar_);
        o[u"aciklama"_s] = u"Deneme sunucusu"_s;
        o[u"ekSurum"_s] = 7;
        const auto sonuc = baglantiDosyasi::coz(json(o));
        QVERIFY2(sonuc.bilgi.has_value(), qPrintable(sonuc.hata));
        QVERIFY(*sonuc.bilgi == *baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
    }

    void bos_ayarda_yukle_bos() { QVERIFY(!baglantiDosyasi::yukle(QSettings(ayarYolu(), QSettings::IniFormat))); }

    void hatali_dosya_reddedilir_data()
    {
        // beklenen: hatanın nedenini gösteren parça (her satır kendi nedenine bağlı).
        QTest::addColumn<QByteArray>("girdi");
        QTest::addColumn<QString>("beklenen");
        const QString JSON_DEGIL = u"geçerli bir JSON dosyası değil"_s;
        const QString TUR_DEGIL = u"bir Okur bağlantı dosyası değil"_s;
        const QString SURUM = u"sürümü desteklenmiyor"_s;
        const QString ANAHTAR = u"yönetici anahtarı geçersiz"_s;
        const QJsonObject g = gecerliNesne(geciciAnahtar());
        const QList<std::pair<QString, QString>> eksikler{
            {u"tur"_s, TUR_DEGIL},
            {u"surum"_s, SURUM},
            {u"kayitSunucusu"_s, u"eksik: kayıt sunucusu adresi yok"_s},
            {u"sozlukSunucusu"_s, u"eksik: sözlük sunucusu adresi yok"_s},
            {u"yoneticiAnahtari"_s, u"eksik: yönetici anahtarı yok"_s},
        };
        for (const auto& [alan, beklenen] : eksikler) {
            QJsonObject o = g;
            o.remove(alan);
            QTest::newRow(qPrintable(QStringLiteral("eksik ") + alan)) << json(o) << beklenen;
        }
        auto degisik = [&](const char* ad, const QString& alan, const QJsonValue& deger, const QString& beklenen) {
            QJsonObject o = g;
            o[alan] = deger;
            QTest::newRow(ad) << json(o) << beklenen;
        };
        degisik("tur yanlış", u"tur"_s, u"okur-kurulum"_s, TUR_DEGIL);
        degisik("sürüm 2", u"surum"_s, 2, SURUM);
        degisik("sürüm metin", u"surum"_s, u"1"_s, SURUM);
        degisik("ftp adres", u"kayitSunucusu"_s, u"ftp://127.0.0.1/"_s, u"kayıt sunucusu adresi geçersiz"_s);
        degisik("sunucusuz adres", u"sozlukSunucusu"_s, u"http:///yol"_s, u"sözlük sunucusu adresi geçersiz"_s);
        degisik("adres metin değil", u"kayitSunucusu"_s, 8787, u"kayıt sunucusu adresi geçersiz"_s);
        const QString kisa = g.value(u"yoneticiAnahtari").toString().left(86) + u'=';
        QCOMPARE(kisa.size(), 87);
        degisik("87 karakter anahtar", u"yoneticiAnahtari"_s, kisa, ANAHTAR);
        degisik("eğri dışı anahtar", u"yoneticiAnahtari"_s, egriDisiAnahtar(), ANAHTAR);
        const QByteArray tam = json(g);
        QTest::newRow("kesik JSON") << tam.left(tam.size() / 2) << JSON_DEGIL;
        QTest::newRow("nesne değil") << QByteArray("[1,2]") << JSON_DEGIL;
        QTest::newRow("boş") << QByteArray() << JSON_DEGIL;
    }

    void hatali_dosya_reddedilir()
    {
        QFETCH(QByteArray, girdi);
        QFETCH(QString, beklenen);
        const auto sonuc = baglantiDosyasi::coz(girdi);
        QVERIFY(!sonuc.bilgi.has_value());
        QVERIFY2(sonuc.hata.contains(beklenen), qPrintable(sonuc.hata));
        // Türkçe, kullanıcıya gösterilecek bir cümle: büyük harfle başlar, noktayla biter.
        QVERIFY2(sonuc.hata.front().isUpper() && sonuc.hata.endsWith(u'.'), qPrintable(sonuc.hata));
    }

    void egri_disi_anahtar_bicim_kuralina_uyar()
    {
        // Sınama anahtarı gerçekten yalnız eğri denetimine takılır.
        const QString a = egriDisiAnahtar();
        QCOMPARE(a.size(), 88);
        QVERIFY(QRegularExpression(u"^B[A-P][A-Za-z0-9+/]+=$"_s).match(a).hasMatch());
    }

    // ---- Dosyadan okuma (Task 3: içe aktarma) ----

    // Geçerli dosya okunur; 64 KiB'a kadar (boşlukla doldurulmuş) dosya da. Daha büyüğü, olmayan ya da okunamayan
    // dosya Türkçe hatayla reddedilir.
    void dosyadan_okunur()
    {
        const auto yaz = [this](const QString& ad, const QByteArray& icerik) {
            QFile f(dizin_.filePath(ad));
            [&] { QVERIFY(f.open(QIODevice::WriteOnly)); }();
            f.write(icerik);
            return f.fileName();
        };
        const QByteArray gecerli = json(gecerliNesne(anahtar_));
        const auto okunan = baglantiDosyasi::oku(yaz(u"okur-baglanti.json"_s, gecerli));
        QVERIFY2(okunan.bilgi.has_value(), qPrintable(okunan.hata));
        QCOMPARE(okunan.bilgi->yoneticiAnahtari, anahtar_);

        QCOMPARE(baglantiDosyasi::AZAMI_BOYUT, qint64(64 * 1024));
        const QByteArray sinirda = gecerli + QByteArray(baglantiDosyasi::AZAMI_BOYUT - gecerli.size(), ' ');
        QVERIFY(baglantiDosyasi::oku(yaz(u"sinirda.json"_s, sinirda)).bilgi.has_value());

        const auto buyuk = baglantiDosyasi::oku(yaz(u"buyuk.json"_s, sinirda + ' '));
        QVERIFY(!buyuk.bilgi.has_value());
        QCOMPARE(buyuk.hata, u"Bağlantı dosyası çok büyük; doğru dosyayı seçtiğinden emin ol."_s);

        const auto yok = baglantiDosyasi::oku(dizin_.filePath(u"olmayan.json"_s));
        QVERIFY(!yok.bilgi.has_value());
        QCOMPARE(yok.hata, u"Bağlantı dosyası açılamadı."_s);
        QVERIFY(!baglantiDosyasi::oku(dizin_.path()).bilgi.has_value());   // dizin

        // Kesik JSON: coz'un hatası.
        const auto kesik = baglantiDosyasi::oku(yaz(u"kesik.json"_s, gecerli.left(gecerli.size() / 2)));
        QVERIFY(!kesik.bilgi.has_value());
        QVERIFY2(kesik.hata.contains(u"geçerli bir JSON"_s), qPrintable(kesik.hata));
    }

    void ayni_sunucu_data()
    {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::addColumn<bool>("ayni");
        QTest::newRow("aynı") << u"http://127.0.0.1:8787/"_s << u"http://127.0.0.1:8787/"_s << true;
        QTest::newRow("sondaki eğik çizgi") << u"http://127.0.0.1:8787/"_s << u"http://127.0.0.1:8787"_s << true;
        QTest::newRow("büyük harfli sunucu") << u"http://Okur.Example/"_s << u"http://okur.example/"_s << true;
        QTest::newRow("varsayılan kapı") << u"http://okur.example:80/"_s << u"http://okur.example/"_s << true;
        QTest::newRow("https varsayılan kapı") << u"https://okur.example:443"_s << u"https://okur.example/"_s << true;
        QTest::newRow("başka kapı") << u"http://127.0.0.1:8787/"_s << u"http://127.0.0.1:8788/"_s << false;
        QTest::newRow("başka sunucu") << u"http://127.0.0.1:8787/"_s << u"http://127.0.0.2:8787/"_s << false;
        QTest::newRow("başka şema") << u"http://okur.example/"_s << u"https://okur.example/"_s << false;
        QTest::newRow("başka yol") << u"http://okur.example/okur/"_s << u"http://okur.example/"_s << false;
    }
    void ayni_sunucu()
    {
        QFETCH(QString, a);
        QFETCH(QString, b);
        QFETCH(bool, ayni);
        QCOMPARE(baglantiDosyasi::ayniSunucu(QUrl(a), QUrl(b)), ayni);
        QCOMPARE(baglantiDosyasi::ayniSunucu(QUrl(b), QUrl(a)), ayni);
    }

    // ---- Öncelik: ortam > bağlantı dosyası > hiçbiri ----

    void kayit_sunucusu_onceligi()
    {
        const OrtamKoruyucu k("KELAM_SUNUCU");
        qunsetenv("KELAM_SUNUCU");
        QVERIFY(!baglantiDosyasi::etkin());
        QCOMPARE(varsayilanSunucu(), QUrl());
        QVERIFY(varsayilanSunucu().isEmpty());

        kurulumuKaydet(*baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
        QVERIFY(baglantiDosyasi::etkin());
        QCOMPARE(varsayilanSunucu(), QUrl(u"http://127.0.0.1:8787/"_s));

        qputenv("KELAM_SUNUCU", "http://127.0.0.1:9/");
        QCOMPARE(varsayilanSunucu(), QUrl(u"http://127.0.0.1:9/"_s));
    }

    void sozluk_sunucusu_onceligi()
    {
        const OrtamKoruyucu k("KELAM_SOZLUK_SUNUCU");
        qunsetenv("KELAM_SOZLUK_SUNUCU");
        QCOMPARE(SozlukIstemci::varsayilanAdres(), QUrl());
        QVERIFY(SozlukIstemci::varsayilanAdres().isEmpty());

        kurulumuKaydet(*baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
        QCOMPARE(SozlukIstemci::varsayilanAdres(), QUrl(u"http://127.0.0.1:8790"_s));

        qputenv("KELAM_SOZLUK_SUNUCU", "http://127.0.0.1:9/");
        QCOMPARE(SozlukIstemci::varsayilanAdres(), QUrl(u"http://127.0.0.1:9/"_s));
    }

    void yonetici_anahtari_onceligi()
    {
        const OrtamKoruyucu k("KELAM_YONETICI_ANAHTARI");
        qunsetenv("KELAM_YONETICI_ANAHTARI");
        QVERIFY(muhur::yoneticiNoktasi().isEmpty());

        kurulumuKaydet(*baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
        QCOMPARE(muhur::yoneticiNoktasi(), QByteArray::fromBase64(anahtar_.toLatin1()));
        QCOMPARE(muhur::yoneticiNoktasi().size(), 65);

        const QString ortamAnahtari = geciciAnahtar();
        qputenv("KELAM_YONETICI_ANAHTARI", ortamAnahtari.toLatin1());
        QCOMPARE(muhur::yoneticiNoktasi(), QByteArray::fromBase64(ortamAnahtari.toLatin1()));
    }

    void yonetici_anahtari_yeni_ice_aktarimi_izler()
    {
        // Önbellek yok: sonraki bir içe aktarma hemen görülür.
        const OrtamKoruyucu k("KELAM_YONETICI_ANAHTARI");
        qunsetenv("KELAM_YONETICI_ANAHTARI");
        kurulumuKaydet(*baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
        QCOMPARE(muhur::yoneticiNoktasi(), QByteArray::fromBase64(anahtar_.toLatin1()));
        const QString ikinci = geciciAnahtar();
        kurulumuKaydet(*baglantiDosyasi::coz(json(gecerliNesne(ikinci))).bilgi);
        QCOMPARE(muhur::yoneticiNoktasi(), QByteArray::fromBase64(ikinci.toLatin1()));
    }

    void bozuk_ortam_anahtari_bos_doner()
    {
        // Ortam değişkeni açık bir geçersiz kılmadır: geçersizse bağlantı dosyasına düşülmez, anahtar yok sayılır.
        const OrtamKoruyucu k("KELAM_YONETICI_ANAHTARI");
        kurulumuKaydet(*baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
        qputenv("KELAM_YONETICI_ANAHTARI", egriDisiAnahtar().toLatin1());
        QVERIFY(muhur::yoneticiNoktasi().isEmpty());
    }

    void ortak_ayar_dosyasi_ortami_izler()
    {
        // Ayarlar ile bağlantı dosyası aynı depoyu kullanır (KELAM_AYAR_DOSYASI).
        const auto a = ayarDosyasi();
        QCOMPARE(a->fileName(), ayarYolu());
        const auto b = ayarDosyasi(dizin_.filePath(u"baska.ini"_s));
        QCOMPARE(b->fileName(), dizin_.filePath(u"baska.ini"_s));
    }

    // ---- Task 3: içe aktarma giriş noktası (VeriVekili::baglantiIceAktar) ----

    // Review Focus 2: bozuk ya da eksik dosya Türkçe hatayla reddedilir; hiçbir şey kaydedilmez, önceki bağlantı yerinde
    // kalır, baglantiDegisti yayılmaz. Veri iş parçacığı yok (hesap yok): geçerli dosyada sunucu uyarısı da yok.
    void bozuk_dosya_onceki_baglantiyi_bozmaz()
    {
        VeriVekili* vekil = VeriVekili::ornek();
        const auto dosya = [this](const QString& ad, const QByteArray& icerik) {
            QFile f(dizin_.filePath(ad));
            [&] { QVERIFY(f.open(QIODevice::WriteOnly)); }();
            f.write(icerik);
            return QUrl::fromLocalFile(f.fileName());
        };
        QSignalSpy degisti(vekil, &VeriVekili::baglantiDegisti);
        QSignalSpy sunucuDegisti(vekil, &VeriVekili::baglantiSunucuDegisti);
        QCOMPARE(vekil->baglantiIceAktar(dosya(u"okur-baglanti.json"_s, json(gecerliNesne(anahtar_)))), QString());
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(sunucuDegisti.size(), 0);
        const std::optional<baglantiDosyasi::Bilgi> onceki = baglantiDosyasi::etkin();
        QVERIFY(onceki.has_value());
        QCOMPARE(onceki->yoneticiAnahtari, anahtar_);

        // Hepsi başka bir sunucuyu ve anahtarı taşır: kısmen kaydedilen bir alan fark edilir.
        QJsonObject yeni = gecerliNesne(geciciAnahtar());
        yeni[u"kayitSunucusu"_s] = u"http://127.0.0.2:8787/"_s;
        const QByteArray tam = json(yeni);
        QJsonObject eksik = yeni;
        eksik.remove(u"sozlukSunucusu"_s);
        QJsonObject egriDisi = yeni;
        egriDisi[u"yoneticiAnahtari"_s] = egriDisiAnahtar();
        const QList<std::pair<QUrl, QString>> bozuklar{
            {dosya(u"kesik.json"_s, tam.left(tam.size() - 12)), u"geçerli bir JSON"_s},
            {dosya(u"eksik.json"_s, json(eksik)), u"sözlük sunucusu adresi yok"_s},
            {dosya(u"egri.json"_s, json(egriDisi)), u"yönetici anahtarı geçersiz"_s},
            {dosya(u"buyuk.json"_s, tam + QByteArray(baglantiDosyasi::AZAMI_BOYUT, ' ')), u"çok büyük"_s},
            {QUrl::fromLocalFile(dizin_.filePath(u"olmayan.json"_s)), u"açılamadı"_s},
            {QUrl(u"http://127.0.0.1:9/okur-baglanti.json"_s), u"açılamadı"_s},
            {QUrl(), u"açılamadı"_s},
        };
        for (const auto& [adres, beklenen] : bozuklar) {
            const QString hata = vekil->baglantiIceAktar(adres);
            QVERIFY2(hata.contains(beklenen), qPrintable(adres.toString() + u" → "_s + hata));
            QVERIFY2(baglantiDosyasi::etkin() == onceki, qPrintable(adres.toString()));
        }
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(sunucuDegisti.size(), 0);
    }

    // Okur Sunum'un dosyası (okur-sunum-baglanti.json: aynı biçim + "sunum_anahtari") olağan Okur'a verilirse bağlantı
    // kurulur; sunum anahtarı hiçbir yere yazılmaz: ne ayar dosyasına ne günlüğe.
    void sunum_anahtari_okurda_atilir()
    {
        const QString sunumAnahtari(43, u'q');   // uydurma
        QJsonObject o = gecerliNesne(anahtar_);
        o[u"sunum_anahtari"_s] = sunumAnahtari;
        QFile f(dizin_.filePath(u"okur-sunum-baglanti.json"_s));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(json(o)) > 0);
        f.close();
        const IletiToplayici iletiler;
        QCOMPARE(VeriVekili::ornek()->baglantiIceAktar(QUrl::fromLocalFile(f.fileName())), QString());
        QVERIFY(baglantiDosyasi::etkin() == baglantiDosyasi::coz(json(gecerliNesne(anahtar_))).bilgi);
        QCOMPARE(ayarDosyasi()->allKeys().size(), 3);
        QFile ayar(ayarYolu());
        QVERIFY(ayar.open(QIODevice::ReadOnly));
        QVERIFY(!ayar.readAll().contains(sunumAnahtari.toUtf8()));
        QVERIFY(!iletiler.al().join(u'\n').contains(sunumAnahtari));
    }

    // ---- Task 2: bağlantı dosyası yokken ağ özellikleri sessizce bekler ----

    // Eski sürümle (gömülü adres) bağlanmış, eşitlemesi açık bir hesap; yeni sürümde bağlantı dosyası yok. Zamanlayıcının
    // ve raporcunun 5 dakikalık tikleri (eşitleme, plan sorgusu, Takip raporu, canlı durum) ne ağa çıkar ne günlüğe yazar
    // ne de anahtar zincirine dokunur (son deneme yazılmaz). Hesap ve orman yerinde kalır. İçe aktarınca aynı çağrılar
    // ağa çıkar.
    void eski_hesap_baglanti_dosyasi_yokken_sessiz_bekler()
    {
        const OrtamKoruyucu ks("KELAM_SUNUCU"), ka("KELAM_YONETICI_ANAHTARI");
        qunsetenv("KELAM_YONETICI_ANAHTARI");
        qputenv("KELAM_SUNUCU", ESKI_SUNUCU.toString().toUtf8());
        QTemporaryDir veri;
        QVERIFY(veri.isValid());
        qint64 saat = QDateTime::currentMSecsSinceEpoch();
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        SahtePlanSunucusu takip(KULLANICI);
        takip.manifestAyarla(std::nullopt);
        const QString sirYolu = veri.filePath(u"sirlar.json"_s);
        QVERIFY(DosyaSirDeposu(sirYolu).yaz(HesapDeposu::OZEL_ANAHTAR, OkuyucuAnahtari::uret().ozelDer));
        VeriServisi s;
        s.saatAyarla([&saat] { return saat; });
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        s.planSunucusuFabrikasiAyarla([&takip](const QUrl&, const QString&) { return takip.istemci(); });
        s.sirDeposuFabrikasiAyarla([sirYolu](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(sirYolu);
        });
        s.baslat(veri.path());
        QVERIFY(s.depo());
        s.kimlikAyarla(ESKI_SUNUCU, u"tok"_s, KULLANICI);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        s.onayVer();
        s.esitle(u"ilk"_s);
        QVERIFY(s.ormanHazir());

        // Yeni sürüm: gömülü adres yok, bağlantı dosyası içe aktarılmamış.
        qunsetenv("KELAM_SUNUCU");
        QVERIFY(!VeriServisi::baglantiVar());
        const QStringList esitlemeOnce = esitleme.cagrilar();
        const QStringList takipOnce = takip.cagrilar();
        {
            const IletiToplayici gunluk;
            for (int tik = 0; tik < 4; ++tik) {
                saat += TIK_MS;
                s.esitle(u"zamanlayici"_s);
                s.planlariYenile(false);
                s.ormanRaporla(raporIstegi(u"zamanlayici"_s));
                s.ormanRaporla(canliDurumIstegi());
            }
            s.planlariYenile(true);   // Plan ekranı açıldı
            s.ormanRaporla(raporIstegi(u"baglandi"_s));
            QCOMPARE(gunluk.al(), QStringList());
        }
        QCOMPARE(esitleme.cagrilar(), esitlemeOnce);
        QCOMPARE(takip.cagrilar(), takipOnce);
        QVERIFY(!s.depo()->durum(plan_durum::SON_DENEME));
        QVERIFY(s.ormanHazir());   // hesap ve orman yerinde

        // Bağlantı dosyası içe aktarıldı: aynı çağrılar ağa çıkar (adres ve anahtar her çağrıda okunur).
        kurulumuKaydet({ESKI_SUNUCU, QUrl(u"http://127.0.0.1:9/"_s), anahtar_});
        QVERIFY(VeriServisi::baglantiVar());
        s.esitle(u"baglanti"_s);
        QVERIFY(esitleme.cagrilar().size() > esitlemeOnce.size());
        // Eşitlemenin sonundaki plan sorgusu: son deneme hiç yazılmadığından hemen sorulur.
        QCOMPARE(takip.cagrilar().count(u"GET v1/inbox"_s), takipOnce.count(u"GET v1/inbox"_s) + 1);
        QVERIFY(s.depo()->durum(plan_durum::SON_DENEME));
        s.ormanRaporla(raporIstegi(u"zamanlayici"_s));
        QCOMPARE(takip.raporlar().size(), 1);
        QVERIFY(takip.raporlar().constFirst().notesBox.has_value());   // içe aktarılan yönetici anahtarına mühürlü
        s.ormanRaporla(canliDurumIstegi());
        QCOMPARE(takip.durumlar().size(), 1);
    }

    // Kayıt sunucusu var ama yönetici anahtarı yok (ör. yalnız KELAM_SUNUCU): plan sorgusu ve not kutulu rapor boş
    // noktayla mühür denemez, sessizce gitmez; kutusuz rapor sunucudaki kutuyu sileceğinden o da gitmez. Canlı durum
    // (anahtarsız) gider.
    void yonetici_anahtari_yokken_plan_ve_kutulu_rapor_gitmez()
    {
        const OrtamKoruyucu ks("KELAM_SUNUCU"), ka("KELAM_YONETICI_ANAHTARI");
        qunsetenv("KELAM_YONETICI_ANAHTARI");
        qputenv("KELAM_SUNUCU", ESKI_SUNUCU.toString().toUtf8());
        QVERIFY(muhur::yoneticiNoktasi().isEmpty());
        QTemporaryDir veri;
        qint64 saat = QDateTime::currentMSecsSinceEpoch();
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        SahtePlanSunucusu takip(KULLANICI);
        takip.manifestAyarla(std::nullopt);
        const QString sirYolu = veri.filePath(u"sirlar.json"_s);
        QVERIFY(DosyaSirDeposu(sirYolu).yaz(HesapDeposu::OZEL_ANAHTAR, OkuyucuAnahtari::uret().ozelDer));
        VeriServisi s;
        s.saatAyarla([&saat] { return saat; });
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        s.planSunucusuFabrikasiAyarla([&takip](const QUrl&, const QString&) { return takip.istemci(); });
        s.sirDeposuFabrikasiAyarla([sirYolu](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(sirYolu);
        });
        s.baslat(veri.path());
        s.kimlikAyarla(ESKI_SUNUCU, u"tok"_s, KULLANICI);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        s.onayVer();
        {
            const IletiToplayici gunluk;
            s.esitle(u"ilk"_s);
            QVERIFY(s.ormanHazir());
            saat += TIK_MS;
            s.planlariYenile(true);
            s.ormanRaporla(raporIstegi(u"zamanlayici"_s));
            for (const QString& ileti : gunluk.al())
                QVERIFY2(!ileti.contains(u"mühürlenemedi"_s) && !ileti.contains(u"Plan yenileme"_s),
                         qPrintable(ileti));
        }
        QCOMPARE(takip.cagrilar().count(u"GET v1/inbox"_s), 0);
        QVERIFY(!s.depo()->durum(plan_durum::SON_DENEME));
        QVERIFY(takip.raporlar().isEmpty());
        s.ormanRaporla(canliDurumIstegi());
        QCOMPARE(takip.durumlar().size(), 1);
    }

    // Bağlanma: kayıt sunucusu yoksa kayıt isteği ağa çıkmaz; Türkçe ileti döner.
    void baglanti_dosyasi_yokken_kayit_aga_cikmaz()
    {
        const OrtamKoruyucu ks("KELAM_SUNUCU");
        qunsetenv("KELAM_SUNUCU");
        QTemporaryDir veri;
        VeriServisi s;
        s.baslat(veri.path());
        QSignalSpy bitti(&s, &VeriServisi::kayitBitti);
        s.kayitOl(varsayilanSunucu(), u"12345678"_s, 1, 1);
        QCOMPARE(bitti.size(), 1);
        const auto sonuc = bitti.first().first().value<KayitSonucu>();
        QVERIFY(sonuc.tur != KayitSonucu::Tur::Tamam);
        QCOMPARE(sonuc.ileti, BaglanMetinleri::BAGLANTI_DOSYASI_YOK);
    }

    // Sözlük: adres her istekte okunur. Bağlantı dosyası yokken bakış ve sağlık yoklaması ağa çıkmadan Ulaşılamadı;
    // içe aktarınca aynı servis (yeniden kurulmadan) sözlük sunucusuna gider.
    void sozluk_baglanti_dosyasi_yokken_aga_cikmaz()
    {
        const OrtamKoruyucu k("KELAM_SOZLUK_SUNUCU");
        qunsetenv("KELAM_SOZLUK_SUNUCU");
        SahteHttpSunucusu http([](const SahteHttpSunucusu::Istek&) { return SahteHttpSunucusu::Yanit{404, "{}"}; });
        QTemporaryDir veri;
        SozlukServisi servis(&SozlukIstemci::varsayilanAdres, [] { return qint64(1); });
        servis.baslat(veri.path());
        QSignalSpy bakildi(&servis, &SozlukServisi::bakildi);
        QSignalSpy saglik(&servis, &SozlukServisi::saglikSonucu);
        BakIstegi b;
        b.kelime = u"kelam"_s;
        servis.bak(1, b, false);
        QVERIFY(bakildi.wait());
        QCOMPARE(bakildi.first().at(1).value<PencereDurumu>().tur, PencereDurumu::Tur::Ulasilamadi);
        {
            // Nabız (okuma ekranı açıkken 20 sn'de bir) sessiz.
            const IletiToplayici gunluk;
            servis.saglikYokla();
            QVERIFY(saglik.wait());
            QCOMPARE(saglik.first().first().toBool(), false);
            QCOMPARE(gunluk.al(), QStringList());
        }
        QVERIFY(http.istekler().isEmpty());

        kurulumuKaydet({ESKI_SUNUCU, http.adres(), anahtar_});
        servis.bak(2, b, false);
        QVERIFY(bakildi.wait());
        QCOMPARE(http.istekler().size(), 1);
        QCOMPARE(http.istekler().constFirst().yol, QByteArray("/v1/bak"));
    }

};

QTEST_GUILESS_MAIN(TstBaglantiDosyasi)
#include "tst_baglanti_dosyasi.moc"
