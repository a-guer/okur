// Okur Sunum'un ilk açılışı tek dosyayla (okur-sunum-baglanti.json: okur-baglanti.json + "sunum_anahtari"): gerçek pencere
// (OkurSunum/SunumMain), sahte ev dizini ve bellek içi anahtar zinciri. Anahtar yalnız sır deposuna girer: ayar dosyasında,
// günlükte, hata iletisinde ve QML'e açık özelliklerde görünmez. Bütün anahtarlar uydurmadır.
// KELAM_SUNUM_EKRAN=<dizin> verilirse kurulum ekranının görüntüleri oraya yazılır.

#include "arayuz/VeriVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "sunum/SunumKurulumu.h"
#include "sunum/SunumOrtami.h"
#include "sunum/SunumVerisi.h"
#include "yardimci/SahteSunum.h"

#include <QDirIterator>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaProperty>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace kelam;
using namespace Qt::StringLiterals;
using sinama::SahteSunum;

namespace {

const QString ESKI(43, u'e'), YENI(43, u'y');

QString ev;   // sahte HOME

// Bellek içi anahtar zinciri (AnahtarZinciriDeposu::sinamaArkaUcu; arka uç kendi iş parçacığında çağrılır).
struct Zincir {
    QMutex kilit;
    QHash<QString, QByteArray> kasa;
    int yazim = 0;               // sunum anahtarının yazılma sayısı
    bool yazilmaz = false;       // sunum anahtarının yazımı hata verir
    bool bekletilir = false;     // yazımın yanıtı birak()'a kadar gelmez
    std::function<void()> bekleyen;

    // Depodan geçer: okunan değer süreçte de tutulur (AnahtarZinciriDeposu).
    void baslat(const QString& anahtar)
    {
        yazilmaz = bekletilir = false;
        const auto depo = sunum::sirDeposu();
        if (anahtar.isEmpty() ? !depo->sil(SunumKurulumu::ANAHTAR_ADI)
                              : !depo->yaz(SunumKurulumu::ANAHTAR_ADI, anahtar.toUtf8()))
            qFatal("Sahte anahtar zinciri hazırlanamadı");
        yazim = 0;
    }
    QString anahtar()
    {
        const QMutexLocker k(&kilit);
        return QString::fromUtf8(kasa.value(SunumKurulumu::ANAHTAR_ADI));
    }
    bool bekliyor()
    {
        const QMutexLocker k(&kilit);
        return bool(bekleyen);
    }
    void birak()
    {
        std::function<void()> is;
        {
            const QMutexLocker k(&kilit);
            is = std::exchange(bekleyen, nullptr);
        }
        is();
    }
    void isle(ZincirIslemi i, const QString& ad, const QByteArray& deger, std::function<void(ZincirYaniti)> bitti)
    {
        ZincirYaniti y{ZincirYaniti::Tur::Tamam, {}, {}};
        {
            const QMutexLocker k(&kilit);
            const bool sunum = ad == SunumKurulumu::ANAHTAR_ADI;
            if (i == ZincirIslemi::Yaz && sunum && yazilmaz) {
                y.tur = ZincirYaniti::Tur::Diger;
            } else if (i == ZincirIslemi::Yaz) {
                kasa[ad] = deger;
                yazim += sunum;
                if (sunum && bekletilir) {
                    bekleyen = [bitti, y] { bitti(y); };
                    return;
                }
            } else if (i == ZincirIslemi::Sil) {
                kasa.remove(ad);
            } else if (kasa.contains(ad)) {
                y.veri = kasa.value(ad);
            } else {
                y.tur = ZincirYaniti::Tur::KayitYok;
            }
        }
        bitti(y);
    }
};
Zincir zincir;

// Bütün iletiler (bütün iş parçacıkları, uygulamanın hata ayıklama satırları dahil).
struct Gunluk {
    static inline QMutex kilit;
    static inline QString metin;
    static inline QtMessageHandler onceki = nullptr;
    static void isle(QtMsgType tur, const QMessageLogContext& b, const QString& m)
    {
        {
            const QMutexLocker k(&kilit);
            metin += m + u'\n';
        }
        if (onceki)
            onceki(tur, b, m);
    }
    static QString al()
    {
        const QMutexLocker k(&kilit);
        return metin;
    }
};

QQuickItem* bul(QQuickItem* kok, const QString& ad)
{
    if (!kok || !kok->isVisible())
        return nullptr;
    if (kok->objectName() == ad)
        return kok;
    for (QQuickItem* c : kok->childItems())
        if (QQuickItem* b = bul(c, ad))
            return b;
    return nullptr;
}

} // namespace

// Hazırlık düştüyse sınama sürmez (pencere olmayabilir).
#define AC(baglanti, anahtar) do { acilis(baglanti, anahtar); if (QTest::currentTestFailed()) return; } while (false)
#define DUZENLE() do { duzenlemeyiAc(); if (QTest::currentTestFailed()) return; } while (false)

class SunumKurulumSinamasi : public QObject {
    Q_OBJECT

    std::unique_ptr<SahteSunum> sunucu_;
    std::unique_ptr<QQmlApplicationEngine> motor_;   // tek: ekran değişirken silinirse süren animasyon boşa yazar (çökme)
    QQuickWindow* pencere_ = nullptr;
    QString yonetici_;

    QQuickItem* oge(const QString& ad) const { return bul(pencere_->contentItem(), ad); }
    QString yazi(const QString& ad) const { return oge(ad) ? oge(ad)->property("text").toString() : QString(); }
    QObject* ekran() const { return oge(u"yigin"_s)->property("currentItem").value<QObject*>(); }
    QString ekranAdi() const { return ekran() ? ekran()->objectName() : QString(); }
    int adim() const { return ekran()->property("adim").toInt(); }
    static SunumKurulumu* kurulum() { return SunumKurulumu::ornek(); }

    // Bugünkü okur-baglanti.json; `anahtar` verilirse Sunum'un alanı eklenir.
    QUrl dosya(const std::optional<QJsonValue>& anahtar = std::nullopt, const QString& bozukAlan = {}) const
    {
        QJsonObject o{{u"tur"_s, u"okur-baglanti"_s},
                      {u"surum"_s, 1},
                      {u"kayitSunucusu"_s, sunucu_->adres().toString()},
                      {u"sozlukSunucusu"_s, u"http://127.0.0.1:9"_s},
                      {u"yoneticiAnahtari"_s, yonetici_}};
        if (anahtar)
            o[u"sunum_anahtari"_s] = *anahtar;
        o.remove(bozukAlan);
        QFile f(ev + u"/indirilen/okur-sunum-baglanti.json"_s);
        if (!QDir().mkpath(ev + u"/indirilen"_s) || !f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(o).toJson()) <= 0)
            qFatal("Bağlantı dosyası yazılamadı");
        return QUrl::fromLocalFile(f.fileName());
    }
    // Dosya penceresinde seçilmiş gibi: karttaki yolun kendisi.
    void sec(const QUrl& adres)
    {
        QTRY_VERIFY(oge(u"baglantiKarti"_s));
        auto* p = oge(u"baglantiKarti"_s)->property("dosyaPenceresi").value<QObject*>();
        QVERIFY(p);
        QVERIFY(QMetaObject::invokeMethod(p, "iceAktar", Q_ARG(QVariant, adres)));
    }
    // Uygulama yeniden açılmış gibi: ayar ve zincir verilen hâlde, pencere yeni.
    void acilis(bool baglanti, const QString& anahtar)
    {
        delete std::exchange(pencere_, nullptr);
        {
            const auto a = ayarDosyasi();
            a->remove(u"baglanti"_s);
            if (baglanti)
                baglantiDosyasi::kaydet(*a, {sunucu_->adres(), QUrl(u"http://127.0.0.1:9"_s), yonetici_});
            a->sync();
        }
        zincir.baslat(anahtar);
        VeriVekili::ornek()->baglantiYenile();
        kurulum()->anahtariOku();
        QTRY_VERIFY(kurulum()->belli());
        QCOMPARE(kurulum()->baglantiVar(), baglanti);
        QCOMPARE(kurulum()->anahtarVar(), !anahtar.isEmpty());
        motor_->loadFromModule("OkurSunum", "SunumMain");
        QCOMPARE(motor_->rootObjects().size(), 1);
        pencere_ = qobject_cast<QQuickWindow*>(motor_->rootObjects().constFirst());
        QVERIFY(pencere_ && QTest::qWaitForWindowExposed(pencere_));
        QTRY_COMPARE(ekranAdi(), baglanti && !anahtar.isEmpty() ? u"sunumKitapligi"_s : u"sunumKurulumEkrani"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
    }
    void duzenlemeyiAc()
    {
        QVERIFY(QMetaObject::invokeMethod(ekran(), "baglantiAc"));
        QTRY_COMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QCOMPARE(adim(), 0);
    }
    // Metnin kullanıcının seçtiği dosya dışında bulunduğu ilk yer: diskteki dosyalar, günlük, QML'e açık özellikler.
    QString sizinti(const QString& metin) const
    {
        QDirIterator i(ev, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (i.hasNext()) {
            QFile f(i.next());
            if (!f.fileName().startsWith(ev + u"/indirilen/"_s) && f.open(QIODevice::ReadOnly) && f.readAll().contains(metin.toUtf8()))
                return f.fileName();
        }
        if (Gunluk::al().contains(metin))
            return u"günlük"_s;
        const QMetaObject* m = kurulum()->metaObject();
        for (int n = 0; n < m->propertyCount(); ++n)
            if (m->property(n).read(kurulum()).toString().contains(metin))
                return QString::fromLatin1(m->property(n).name());
        return {};
    }
    void goruntu(const QString& ad)
    {
        const QString dizin = qEnvironmentVariable("KELAM_SUNUM_EKRAN");
        if (dizin.isEmpty())
            return;
        QVERIFY(QDir().mkpath(dizin));
        QTest::qWait(500);
        QVERIFY(pencere_->grabWindow().save(dizin + u'/' + ad + u".png"_s));
    }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) != ev + u"/.config"_s)
            QSKIP("Bu işletim sisteminde sahte ev dizini geçerli değil");
        yonetici_ = OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::uret().acikNokta);
        sunucu_ = std::make_unique<SahteSunum>();
        sunum::kur(*qGuiApp);
        motor_ = std::make_unique<QQmlApplicationEngine>();
        QTRY_VERIFY(kurulum()->belli());
    }
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u"qrc:"_s));   // QML hatası ya da uyarısı
        const QMutexLocker k(&Gunluk::kilit);
        Gunluk::metin.clear();
    }
    void cleanupTestCase()
    {
        SunumVerisi::ornek()->durdur();
        motor_.reset();
    }

    // Dosyada anahtar varsa kurulum biter; ikinci adım bir an bile görünmez, kart yazım sürerken basılamaz.
    void anahtarli_dosya_kurulumu_bitirir()
    {
        AC(false, QString());
        const QString aciklama = oge(u"baglantiKartiAciklamasi"_s)->property("text").toString().remove(QChar(0x2060));
        QVERIFY(aciklama.contains(u"okur-sunum-baglanti.json"_s));
        QVERIFY(aciklama.contains(u" okur-baglanti.json"_s));
        goruntu(u"kurulum-ilk-acilis"_s);

        zincir.bekletilir = true;
        QSignalSpy adimlar(ekran(), SIGNAL(adimChanged()));
        sec(dosya(YENI.first(20) + u"\n"_s + YENI.sliced(20)));
        QTRY_VERIFY(zincir.bekliyor());
        QCOMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
        QVERIFY(kurulum()->baglantiVar());
        QCOMPARE(yazi(u"baglantiKartiDugmesi"_s), u"Kaydediliyor…"_s);
        QVERIFY(!oge(u"baglantiKartiDugmesi"_s)->isEnabled());
        QVERIFY(!oge(u"dosyaKalsinDugmesi"_s));
        QVERIFY(!kurulum()->baglantiIceAktar(dosya(ESKI)).isEmpty());   // yazım sürerken ikincisi alınmaz
        QCOMPARE(adimlar.size(), 0);
        zincir.birak();
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QCOMPARE(adimlar.size(), 0);
        QVERIFY(kurulum()->hazir());
        QCOMPARE(kurulum()->hata(), QString());
        QCOMPARE(zincir.anahtar(), YENI);
        QCOMPARE(zincir.yazim, 1);
        QCOMPARE(sizinti(YENI), QString());
        QCOMPARE(sizinti(YENI.first(20)), QString());
    }

    void alansiz_dosyada_anahtar_sorulur()
    {
        AC(false, QString());
        sec(dosya());
        QTRY_VERIFY(oge(u"anahtarGirdisi"_s));
        QVERIFY(kurulum()->baglantiVar());
        QVERIFY(!oge(u"anahtarHatasi"_s));
        QCOMPARE(zincir.yazim, 0);
    }

    void gecersiz_alanda_uyari_data()
    {
        QTest::addColumn<QJsonValue>("deger");
        QTest::newRow("bicimsiz") << QJsonValue(u"uydurma-bozuk-anahtar"_s);
        QTest::newRow("bos") << QJsonValue(u""_s);
        QTest::newRow("sayi") << QJsonValue(12345);
        QTest::newRow("null") << QJsonValue(QJsonValue::Null);
    }
    void gecersiz_alanda_uyari()
    {
        QFETCH(QJsonValue, deger);
        AC(false, QString());
        sec(dosya(deger));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QCOMPARE(yazi(u"anahtarHatasi"_s),
                 u"Dosyadaki sunum anahtarı geçersiz. Sorumlundan yeni dosya iste ya da anahtarı buraya yapıştır."_s);
        QVERIFY(oge(u"anahtarGirdisi"_s));
        QVERIFY(kurulum()->baglantiVar());
        QVERIFY(!kurulum()->hazir());
        QCOMPARE(zincir.yazim, 0);
        QCOMPARE(sizinti(u"uydurma-bozuk-anahtar"_s), QString());
        if (deger.toString() == u"uydurma-bozuk-anahtar")
            goruntu(u"kurulum-gecersiz-anahtar"_s);
        // Elle yazınca kurulum biter.
        kurulum()->anahtarKaydet(YENI);
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QCOMPARE(kurulum()->hata(), QString());
    }

    // Uyarı o dosyanındır: başka dosya seçilince ya da ekran yeniden açılınca kalmaz.
    void gecersiz_alan_uyarisi_bayatlamaz()
    {
        AC(false, QString());
        sec(dosya(u"bozuk"_s));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        ekran()->setProperty("adim", 0);
        sec(dosya());
        QTRY_VERIFY(oge(u"anahtarGirdisi"_s));
        QVERIFY(!oge(u"anahtarHatasi"_s));

        AC(true, ESKI);
        DUZENLE();
        sec(dosya(u"bozuk"_s));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        DUZENLE();
        QCOMPARE(kurulum()->hata(), QString());
    }

    void yazilamayan_anahtar_ikinci_adimda_soylenir()
    {
        AC(false, QString());
        zincir.yazilmaz = true;
        sec(dosya(YENI));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QCOMPARE(yazi(u"anahtarHatasi"_s), u"Anahtar bu bilgisayarda saklanamadı. Yeniden dene."_s);
        QVERIFY(oge(u"anahtarGirdisi"_s));
        QCOMPARE(oge(u"anahtarGirdisi"_s)->property("text").toString(), QString());
        QVERIFY(kurulum()->baglantiVar());
        QVERIFY(!kurulum()->hazir());
        QCOMPARE(sizinti(YENI), QString());
    }

    // Program yeniden kurulmuş: zincirde eski anahtar duruyor, bağlantı yok. Dosyanınki geçerli olandır; o alınamadıysa
    // eskisiyle sessizce açılmaz.
    void zincirde_eski_anahtar_varken()
    {
        AC(false, ESKI);
        sec(dosya());   // dosyada anahtar yok: eldeki yeter
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QCOMPARE(zincir.yazim, 0);

        AC(false, ESKI);
        sec(dosya(YENI));
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QCOMPARE(zincir.anahtar(), YENI);

        AC(false, ESKI);
        sec(dosya(u"bozuk"_s));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QTest::qWait(200);
        QCOMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
        QCOMPARE(zincir.anahtar(), ESKI);

        AC(false, ESKI);
        zincir.yazilmaz = true;
        sec(dosya(YENI));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QTest::qWait(200);
        QCOMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
    }

    // Bağlantısı bozuk dosyadan hiçbir şey alınmaz: anahtar da.
    void bozuk_dosyadan_anahtar_alinmaz()
    {
        AC(false, QString());
        sec(dosya(YENI, u"sozlukSunucusu"_s));
        QCOMPARE(yazi(u"baglantiKartiHatasi"_s), u"Bağlantı dosyası eksik: sözlük sunucusu adresi yok."_s);
        QTest::qWait(100);
        QCOMPARE(adim(), 0);
        QVERIFY(oge(u"baglantiKartiDugmesi"_s)->isEnabled());
        QVERIFY(!kurulum()->baglantiVar());
        QVERIFY(!kurulum()->mesgul());
        QCOMPARE(zincir.yazim, 0);
        QCOMPARE(sizinti(YENI), QString());

        AC(true, ESKI);
        DUZENLE();
        sec(dosya(YENI, u"sozlukSunucusu"_s));
        QVERIFY(kurulum()->hazir());
        QCOMPARE(zincir.anahtar(), ESKI);
    }

    // "Bağlantı" düğmesiyle açılan ekranda da dosya yeter; yeni sunucuya eski anahtar hiç gitmez.
    void duzenlemede_anahtar_degisir()
    {
        AC(true, ESKI);
        DUZENLE();
        QVERIFY(oge(u"dosyaKalsinDugmesi"_s));
        const auto eskiSunucu = std::exchange(sunucu_, std::make_unique<SahteSunum>());   // dosya yenisini gösterir
        QSignalSpy adimlar(ekran(), SIGNAL(adimChanged()));
        sec(dosya(YENI));
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QCOMPARE(adimlar.size(), 0);
        QCOMPARE(zincir.anahtar(), YENI);
        QTRY_VERIFY(!sunucu_->http().istekler().isEmpty());
        for (const auto& i : sunucu_->http().istekler())
            QCOMPARE(i.basliklar.value("authorization"), "Bearer " + YENI.toLatin1());
        QCOMPARE(sizinti(YENI), QString());
    }

    void duzenlemede_uyarilar()
    {
        AC(true, ESKI);
        DUZENLE();
        sec(dosya(u"bozuk"_s));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QVERIFY(yazi(u"anahtarHatasi"_s).contains(u"geçersiz"_s));
        QVERIFY(oge(u"anahtarKalsinDugmesi"_s));
        QCOMPARE(zincir.anahtar(), ESKI);

        AC(true, ESKI);
        DUZENLE();
        zincir.yazilmaz = true;
        sec(dosya(YENI));
        QTRY_VERIFY(oge(u"anahtarHatasi"_s));
        QVERIFY(yazi(u"anahtarHatasi"_s).contains(u"saklanamadı"_s));
        QVERIFY(oge(u"anahtarKalsinDugmesi"_s));

        AC(true, ESKI);
        DUZENLE();
        sec(dosya());
        QTRY_VERIFY(oge(u"anahtarKalsinDugmesi"_s));
        QVERIFY(!oge(u"anahtarHatasi"_s));
        QCOMPARE(zincir.anahtar(), ESKI);
    }
};

int main(int argc, char* argv[])
{
    QTemporaryDir gecici;
    if (!gecici.isValid())
        qFatal("Geçici dizin yok");
    ev = QFileInfo(gecici.path()).canonicalFilePath();
    const auto koy = [](const char* ad, const QString& deger) { qputenv(ad, deger.toLocal8Bit()); };
    koy("HOME", ev);
    koy("XDG_CONFIG_HOME", ev + u"/.config"_s);
    koy("XDG_DATA_HOME", ev + u"/.local/share"_s);
    koy("XDG_CACHE_HOME", ev + u"/.cache"_s);
    koy("XDG_STATE_HOME", ev + u"/.local/state"_s);
    koy("KELAM_HERKUL", ev + u"/kulliyat"_s);   // yok: kitaplık boş açılır
    qunsetenv("KELAM_SUNUCU");   // adresler bağlantı dosyasından
    qunsetenv("KELAM_SOZLUK_SUNUCU");
    Gunluk::onceki = qInstallMessageHandler(&Gunluk::isle);
    QLoggingCategory::setFilterRules(u"*.debug=true\nqt.*.debug=false"_s);
    sunum::ortamiHazirla();
    QGuiApplication uygulama(argc, argv);
    AnahtarZinciriDeposu::sinamaArkaUcu([](ZincirIslemi i, const QString& servis, const QString& ad, const QByteArray& deger,
                                           std::function<void(ZincirYaniti)> bitti) {
        if (servis != u"Okur Sunum"_s)
            qFatal("Başka uygulamanın anahtar zinciri: %s", qPrintable(servis));
        zincir.isle(i, ad, deger, std::move(bitti));
    });
    SunumKurulumSinamasi s;
    return QTest::qExec(&s, argc, argv);
}

#include "tst_sunum_kurulum.moc"
