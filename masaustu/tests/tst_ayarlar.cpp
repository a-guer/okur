// Ayarlar ekranının (Task 12) C++ tarafı: eşitleme durum satırı, Çıkış metni (bekleyen değişiklik sayısıyla),
// eşitlemeyi açma (onay + hemen bir döngü), iki türlü kapatma (yalnız bu bilgisayarda: onayiReddet, sunucuya
// dokunmaz; her cihazda: onayiGeriAl, sonucu bildirilir) ve ekran metinlerinin kaynağı.

#include <QtTest>

#include <QDateTime>
#include <QFontMetricsF>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimeZone>

#include "arayuz/Ayarlar.h"
#include "arayuz/VeriVekili.h"
#include "arayuz/Yardimci.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

qint64 yerel(int yil, int ay, int gun, int saat, int dakika)
{
    return QDateTime(QDate(yil, ay, gun), QTime(saat, dakika), QTimeZone::LocalTime).toMSecsSinceEpoch();
}

const QString SOZLER = u"herkul:risale:sozler"_s;

QString konum(int n)
{
    return u"{\"version\":2,\"textPosition\":%1,\"textLength\":10,\"exact\":\"x\",\"prefix\":\"\",\"suffix\":\"\","
           "\"progression\":0.1,\"href\":\"OEBPS/chapter-0000.xhtml\"}"_s.arg(n);
}

// Gerçek veri iş parçacığı + sahte eşitleme sunucusu; kimlik doğrudan verilir (Bağlan akışı tst_hesap'ta).
struct Ortam {
    QTemporaryDir dizin;
    SahteEsitlemeSunucusu sunucu{[] { return QDateTime::currentMSecsSinceEpoch(); }};
    VeriVekili* vekil = VeriVekili::ornek();
    const QString token = u"tok-ayar"_s;

    bool baslat()
    {
        vekil->sunucuFabrikasiAyarla([this](const QUrl&, const QString& t) { return sunucu.istemci(t); });
        vekil->baslat(dizin.path());
        if (!QTest::qWaitFor([this] { return vekil->hazir(); }, 10000))
            return false;
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), token, u"KK-0007"_s);
        return true;
    }
    bool acik() const { return vekil->esitlemeDurumu().value(u"acik"_s).toBool(); }
    int sayi(const QString& uc) const { return int(sunucu.cagrilar().count(token + u':' + uc)); }
    ~Ortam()
    {
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }
};

} // namespace

class TstAyarlar : public QObject {
    Q_OBJECT

private slots:
    // Ayarlar önizlemesinin yuvarlak köşeli boyası (Task 13 izi): sözcüğün satır başına aralıkları QTextLayout'la.
    void metin_araliklari()
    {
        kelam::Yardimci y;
        QFont f(QStringLiteral("Literata"));
        f.setPixelSize(20);
        const QString metin = QStringLiteral("aaa bbb ccc ddd eee fff ggg hhh");
        const QFontMetricsF fm(f);
        // Tek satır: sözcüğün x'i önündeki metnin genişliği, genişliği sözcüğün kendisi.
        QVariantList r = y.metinAraliklari(metin, f, 10000, false, 0, 4, 3);
        QCOMPARE(r.size(), 1);
        QVariantMap a = r.first().toMap();
        QCOMPARE(a.value(QStringLiteral("satir")).toInt(), 0);
        QVERIFY(qAbs(a.value(QStringLiteral("x")).toReal() - fm.horizontalAdvance(QStringLiteral("aaa "))) < 0.5);
        QVERIFY(qAbs(a.value(QStringLiteral("genislik")).toReal() - fm.horizontalAdvance(QStringLiteral("bbb"))) < 0.5);
        // Satır sonunu aşan aralık iki parça: "ddd eee" dar genişlikte iki satıra düşer.
        const qreal dar = fm.horizontalAdvance(QStringLiteral("aaa bbb ccc ddd ")) + 1;
        r = y.metinAraliklari(metin, f, dar, false, 36, 12, 7);
        QCOMPARE(r.size(), 2);
        QCOMPARE(r.at(0).toMap().value(QStringLiteral("satir")).toInt(), 0);
        QCOMPARE(r.at(1).toMap().value(QStringLiteral("satir")).toInt(), 1);
        QCOMPARE(r.at(1).toMap().value(QStringLiteral("x")).toReal(), 0.0);
        // Sabit satır yüksekliği: taban çizgileri tam bir satır aralıklı.
        QVERIFY(qAbs(r.at(1).toMap().value(QStringLiteral("taban")).toReal()
                     - r.at(0).toMap().value(QStringLiteral("taban")).toReal() - 36) < 0.01);
        // İki yana: ilk satırın son sözcüğü sağ kenara dayanır.
        r = y.metinAraliklari(metin, f, dar + 5, true, 0, 12, 3);   // "eee" sığmaz
        a = r.first().toMap();
        QVERIFY(qAbs(a.value(QStringLiteral("x")).toReal() + a.value(QStringLiteral("genislik")).toReal() - (dar + 5)) < 1);
        // Geçersiz aralık: boş.
        QVERIFY(y.metinAraliklari(metin, f, 500, false, 0, 40, 3).isEmpty());
    }

    // Brief: 5 durum birebir; öncelik başka cihazda kapandı > alan doldu > desteklenmiyor > hiç > son.
    void son_esitleme_metinleri()
    {
        const qint64 simdi = yerel(2026, 12, 2, 15, 0);
        EsitlemeDurumu d;
        d.acik = true;
        QCOMPARE(sonEsitlemeMetni(d, simdi), u"Henüz eşitlenmedi"_s);
        d.son = yerel(2026, 12, 2, 14, 5);
        QCOMPARE(sonEsitlemeMetni(d, simdi), u"Son eşitleme: 2 Ara 14:05"_s);
        d.desteklenmiyor = true;
        QCOMPARE(sonEsitlemeMetni(d, simdi),
                 u"Sunucu eşitlemeyi henüz desteklemiyor; sunucu güncellenince kendiliğinden başlar."_s);
        d.alanDoldu = true;
        QCOMPARE(sonEsitlemeMetni(d, simdi), u"Eşitleme alanı doldu"_s);
        d.baskaCihazdaKapandi = true;
        QCOMPARE(sonEsitlemeMetni(d, simdi), u"Eşitleme başka bir cihazda kapatıldı."_s);
        // Android EsitlemeMetinleri.tarih: başka yıldansa yıl da yazılır.
        EsitlemeDurumu e;
        e.son = yerel(2025, 3, 9, 8, 7);
        QCOMPARE(sonEsitlemeMetni(e, simdi), u"Son eşitleme: 9 Mar 2025 08:07"_s);
    }

    // Ekrandaki satır: kapalıyken (özel durum yoksa) Android'in "Kapalı…" metni; QML haritasından da okunur.
    void esitleme_satiri_kapaliyken()
    {
        VeriVekili* v = VeriVekili::ornek();
        QVariantMap d{{u"acik"_s, false}, {u"son"_s, QVariant()}};
        QCOMPARE(v->esitlemeSatiri(d), u"Kapalı. Açarsan okuma verilerin cihazlarının arasında eşitlenir."_s);
        d.insert(u"baskaCihazdaKapandi"_s, true);
        QCOMPARE(v->esitlemeSatiri(d), u"Eşitleme başka bir cihazda kapatıldı."_s);
        QVariantMap a{{u"acik"_s, true}, {u"son"_s, QVariant()}};
        QCOMPARE(v->esitlemeSatiri(a), u"Henüz eşitlenmedi"_s);
        a.insert(u"son"_s, QDateTime::currentMSecsSinceEpoch());
        QVERIFY(v->esitlemeSatiri(a).startsWith(u"Son eşitleme: "_s));
    }

    // Brief: bekleyen 3 → ek cümle. Bekleyen sayısı yerel yazımla (gidenDegisti) güncel tutulur.
    void cikis_metni_bekleyenle()
    {
        VeriVekili* v = VeriVekili::ornek();
        const QString taban = u"Bu cihazdaki kitapların ve okuma verilerin yerinde kalır; yeniden bağlanmak için "
                              "Orman Takip'ten yeni kod gerekir."_s;
        QCOMPARE(v->cikisMetni(0), taban);
        QCOMPARE(v->cikisMetni(3), taban + u" Gönderilmemiş 3 değişiklik var; aynı hesaba yeniden bağlanıp "
                                           "eşitlemeyi açınca gönderilir, ama bağlı değilken sildiklerin geri "
                                           "gelebilir."_s);
        Ortam o;
        QVERIFY(o.baslat());
        QCOMPARE(o.vekil->esitlemeDurumu().value(u"bekleyen"_s).toInt(), 0);
        o.vekil->konumYaz(SOZLER, konum(3), 0.1);
        QTRY_COMPARE_WITH_TIMEOUT(o.vekil->esitlemeDurumu().value(u"bekleyen"_s).toInt(), 1, 5000);
        QVERIFY(o.vekil->cikisMetni(o.vekil->esitlemeDurumu().value(u"bekleyen"_s).toInt())
                    .endsWith(u"Gönderilmemiş 1 değişiklik var; aynı hesaba yeniden bağlanıp eşitlemeyi açınca "
                              "gönderilir, ama bağlı değilken sildiklerin geri gelebilir."_s));
    }

    // Açmak: onay (sunucuya da) ve ardından mutlaka bir döngü; kuyrukta önceden bekleyen bir istek (onaydan önce
    // çalışıp Atlandi dönecek) yeni döngüyü yutmamalı.
    void esitlemeyi_ac_onay_ve_dongu()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(!o.acik());
        o.vekil->esitle(u"bekleyen"_s);   // onaydan önce kuyrukta: Atlandi
        o.vekil->esitlemeyiAc();
        QTRY_VERIFY_WITH_TIMEOUT(o.acik(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(o.sayi(u"onay"_s) == 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(o.sayi(u"cek"_s) >= 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
    }

    // Yalnız bu bilgisayarda kapatmak: sunucuya hiçbir çağrı gitmez, sunucudaki kayıtlar kalır.
    void yalniz_bu_bilgisayarda_kapat()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.vekil->esitlemeyiAc();
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
        o.vekil->konumYaz(SOZLER, konum(5), 0.2);
        o.vekil->esitle(u"sinama"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.sunucu.kayit(u"kitap"_s, SOZLER).has_value(), 5000);
        const int onceki = int(o.sunucu.cagrilar().size());
        const qint64 epoch = o.sunucu.epoch();
        o.vekil->onayiReddet();
        QTRY_VERIFY_WITH_TIMEOUT(!o.acik(), 5000);
        o.vekil->esitle(u"sonra"_s);
        QTest::qWait(300);
        QCOMPARE(int(o.sunucu.cagrilar().size()), onceki);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER).has_value());
        QCOMPARE(o.sunucu.epoch(), epoch);
    }

    // Her cihazda kapatmak: sunucu onayı geri alınır; sonuç (başarı/başarısızlık) ekrana bildirilir.
    void her_cihazda_kapat_sonucu_bildirilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.vekil->esitlemeyiAc();
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
        QSignalSpy sonuc(o.vekil, &VeriVekili::onayGeriAlindi);

        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = true; });
        o.vekil->onayiGeriAl();
        QTRY_COMPARE_WITH_TIMEOUT(sonuc.size(), 1, 5000);
        QCOMPARE(sonuc.at(0).at(0).toBool(), false);
        QVERIFY(o.acik());

        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = false; });
        const qint64 epoch = o.sunucu.epoch();
        o.vekil->onayiGeriAl();
        QTRY_COMPARE_WITH_TIMEOUT(sonuc.size(), 2, 5000);
        QCOMPARE(sonuc.at(1).at(0).toBool(), true);
        QTRY_VERIFY_WITH_TIMEOUT(!o.acik(), 5000);
        QCOMPARE(o.sunucu.epoch(), epoch + 1);   // sunucudaki eşitleme verisi silindi
    }

    // Ruling 12b, uçtan uca: gerçek Ayarlar ekranı, gerçek VeriVekili, sahte sunucu. Kapatma penceresinde hiçbir şey
    // seçmeden onaya basmak yalnız bu bilgisayarda kapatır: sunucunun epoch'u ve kayıtları değişmez, onay geri
    // alınmaz.
    void kapatma_varsayilani_sunucuya_dokunmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.vekil->esitlemeyiAc();
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
        o.vekil->konumYaz(SOZLER, konum(7), 0.3);
        o.vekil->esitle(u"sinama"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.sunucu.kayit(u"kitap"_s, SOZLER).has_value(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->esitlemeDurumu().value(u"calisiyor"_s).toBool(), 5000);
        const qint64 epoch = o.sunucu.epoch();
        const int onayCagrisi = o.sayi(u"onay"_s);

        QQmlApplicationEngine motor;
        motor.loadData(R"(import QtQuick
import QtQuick.Controls.Basic
import KelamOkur
ApplicationWindow { width: 1440; height: 900; visible: true
    AyarlarEkrani { anchors.fill: parent; sekme: "esitleme" } })");
        QCOMPARE(motor.rootObjects().size(), 1);
        auto* pencere = qobject_cast<QQuickWindow*>(motor.rootObjects().first());
        QVERIFY(QTest::qWaitForWindowExposed(pencere));
        const auto bas = [pencere](const QString& ad) {
            QQuickItem* oge = nullptr;
            if (!QTest::qWaitFor([&] {
                    oge = pencere->findChild<QQuickItem*>(ad);
                    return oge && oge->isVisible() && oge->width() > 0;
                }, 5000))
                return false;
            QTest::qWait(200);   // pencere açılış geçişi
            const QPointF orta = oge->mapToScene(QPointF(oge->width() / 2, oge->height() / 2));
            QTest::mouseClick(pencere, Qt::LeftButton, {}, orta.toPoint());
            return true;
        };
        QTRY_VERIFY_WITH_TIMEOUT(pencere->findChild<QQuickItem*>(u"esitlemeAnahtari"_s)->property("acik").toBool(), 5000);
        QVERIFY(bas(u"esitlemeAnahtari"_s));
        QVERIFY(bas(u"kapatDugmesi"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!o.acik(), 5000);
        QTest::qWait(300);
        QCOMPARE(o.sunucu.epoch(), epoch);
        QCOMPARE(o.sayi(u"onay"_s), onayCagrisi);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER).has_value());
    }

    // Bakılan kelimelerin altını çiz: QSettings gorunum/boyama, varsayılan açık, yalnız bu bilgisayarda (dosyada kalır).
    void boyama_varsayilan_acik_ve_kalici()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QVERIFY(a.boyama());
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.boyamaAyarla(true);   // aynı değer: sinyal yok
            QCOMPARE(degisti.size(), 0);
            a.boyamaAyarla(false);
            QVERIFY(!a.boyama());
            QCOMPARE(degisti.size(), 1);
        }
        {
            QSettings s(dosya, QSettings::IniFormat);
            QCOMPARE(s.value(u"gorunum/boyama"_s).toBool(), false);
        }
        Ayarlar b(dosya);
        QVERIFY(!b.boyama());
        b.boyamaAyarla(true);
        QVERIFY(Ayarlar(dosya).boyama());
    }

    // Okudukça renk solsun: gorunum/solma, varsayılan kapalı, yalnız bu bilgisayarda.
    void solma_varsayilan_kapali_ve_kalici()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        Ayarlar a(dosya);
        QVERIFY(!a.solma());
        QSignalSpy degisti(&a, &Ayarlar::degisti);
        a.solmaAyarla(false);
        QCOMPARE(degisti.size(), 0);
        a.solmaAyarla(true);
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(QSettings(dosya, QSettings::IniFormat).value(u"gorunum/solma"_s).toBool(), true);
        QVERIFY(Ayarlar(dosya).solma());
        QVERIFY(Ayarlar(dosya).boyama());
    }

    // Hesap onayının görülen sürümü (plan bildirimi): QSettings hesap/onaySurumu, varsayılan 0, eksiye inmez.
    void hesap_onay_surumu_kalici()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QCOMPARE(a.hesapOnaySurumu(), 0);
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.hesapOnaySurumuAyarla(-3);
            QCOMPARE(a.hesapOnaySurumu(), 0);
            QCOMPARE(degisti.size(), 0);
            a.hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
            QCOMPARE(degisti.size(), 1);
        }
        QCOMPARE(QSettings(dosya, QSettings::IniFormat).value(u"hesap/onaySurumu"_s).toInt(), HesapOnayiMetinleri::SURUM);
        QCOMPARE(Ayarlar(dosya).hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
    }

    // Kitabı grupla paylaşırken son yazılan ad: yalnız bu cihazda, sunucunun kuralıyla (tek satır, en çok 40) saklanır.
    void son_paylasim_adi()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QVERIFY(a.sonPaylasimAdi().isEmpty());
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.sonPaylasimAdiAyarla(u"  Ayşe \n K. "_s);
            a.sonPaylasimAdiAyarla(u"Ayşe K."_s);
            QCOMPARE(a.sonPaylasimAdi(), u"Ayşe K."_s);
            QCOMPARE(degisti.size(), 1);
        }
        QCOMPARE(QSettings(dosya, QSettings::IniFormat).value(u"kitap/sonPaylasimAdi"_s).toString(), u"Ayşe K."_s);
        Ayarlar b(dosya);
        QCOMPARE(b.sonPaylasimAdi(), u"Ayşe K."_s);
        b.sonPaylasimAdiAyarla(QString(60, u'x'));
        QCOMPARE(b.sonPaylasimAdi().size(), 40);
        b.sonPaylasimAdiAyarla({});
        QVERIFY(Ayarlar(dosya).sonPaylasimAdi().isEmpty());
    }

    // R22: boş raf ipucu kalıcı olarak kapanır ("kitap/ipucuKapandi", yalnız bu cihazda). Bir kez yazılır, uygulamada
    // geri açılmaz.
    void kitaplarim_ipucu_kalici()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QVERIFY(!a.kitaplarimIpucuKapandi());
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.kitaplarimIpucunuKapat();
            a.kitaplarimIpucunuKapat();
            QVERIFY(a.kitaplarimIpucuKapandi());
            QCOMPARE(degisti.size(), 1);
        }
        QCOMPARE(QSettings(dosya, QSettings::IniFormat).value(u"kitap/ipucuKapandi"_s).toBool(), true);
        QVERIFY(Ayarlar(dosya).kitaplarimIpucuKapandi());
    }

    // Takip'e paylaşım ayarları (masaüstü Orman Task 14): not paylaşımı varsayılan açık (Android gibi), canlı paylaşım
    // varsayılan kapalı; canlı paylaşımı açmak güncel metnin sürümünü yazar, kapatmak 0. Eski sürümle açılmış canlı
    // paylaşım kapalı sayılır. Her ikisi de kalıcı ve her an kapatılabilir.
    void paylasim_ayarlari()
    {
        QTemporaryDir dizin;
        const QString dosya = dizin.filePath(u"ayarlar.ini"_s);
        {
            Ayarlar a(dosya);
            QVERIFY(a.notPaylasimi());
            QVERIFY(!a.canliPaylasim());
            QCOMPARE(a.canliPaylasimOnaySurumu(), 0);
            QSignalSpy degisti(&a, &Ayarlar::degisti);
            a.notPaylasimiAyarla(false);
            a.notPaylasimiAyarla(false);
            QCOMPARE(degisti.size(), 1);
            a.canliPaylasimAyarla(true);
            QVERIFY(a.canliPaylasim());
            QCOMPARE(a.canliPaylasimOnaySurumu(), CanliPaylasimMetinleri::SURUM);
            a.canliPaylasimAyarla(true);
            QCOMPARE(degisti.size(), 2);
        }
        {
            QSettings s(dosya, QSettings::IniFormat);
            QCOMPARE(s.value(u"hesap/notPaylasimi"_s).toBool(), false);
            QCOMPARE(s.value(u"hesap/canliPaylasimOnaySurumu"_s).toInt(), CanliPaylasimMetinleri::SURUM);
        }
        Ayarlar b(dosya);
        QVERIFY(!b.notPaylasimi());
        QVERIFY(b.canliPaylasim());
        b.canliPaylasimAyarla(false);
        QCOMPARE(b.canliPaylasimOnaySurumu(), 0);
        b.notPaylasimiAyarla(true);
        QVERIFY(Ayarlar(dosya).notPaylasimi());
        QVERIFY(!Ayarlar(dosya).canliPaylasim());
        b.canliPaylasimOnaySurumuAyarla(-2);
        QCOMPARE(b.canliPaylasimOnaySurumu(), 0);
        // Eski (daha düşük) sürümle kabul edilmiş metin geçerli değil; daha yenisi geçerli.
        QSettings(dosya, QSettings::IniFormat).setValue(u"hesap/canliPaylasimOnaySurumu"_s, CanliPaylasimMetinleri::SURUM - 1);
        QVERIFY(!Ayarlar(dosya).canliPaylasim());
        QSettings(dosya, QSettings::IniFormat).setValue(u"hesap/canliPaylasimOnaySurumu"_s, CanliPaylasimMetinleri::SURUM + 1);
        QVERIFY(Ayarlar(dosya).canliPaylasim());
    }

    // Ekran metinleri C++ sabitlerinden (QML yinelemez).
    void metinler()
    {
        const QVariantMap m = VeriVekili::ornek()->metinler();
        QCOMPARE(m.value(u"anahtar"_s).toString(), u"Cihazlar arasında eşitle"_s);
        QCOMPARE(m.value(u"kapatBaslik"_s).toString(), u"Eşitleme kapatılsın mı?"_s);
        QCOMPARE(m.value(u"kapatMetni"_s).toString(),
                 u"Sunucudaki eşitleme kayıtların ve eklediğin kitapların sunucudaki kopyası silinir; bütün cihazlarında "
                 "eşitleme kapanır. Bu cihazdaki verilerin ve bu cihaza inmiş kitapların yerinde kalır."_s);
        QCOMPARE(m.value(u"kapat"_s).toString(), u"Kapat"_s);
        QCOMPARE(m.value(u"vazgec"_s).toString(), u"Vazgeç"_s);
        QCOMPARE(m.value(u"simdiEsitle"_s).toString(), u"Şimdi eşitle"_s);
        QCOMPARE(m.value(u"esitleniyor"_s).toString(), u"Eşitleniyor…"_s);
        QCOMPARE(m.value(u"cikisBaslik"_s).toString(), u"Çıkış yapılsın mı?"_s);
        QCOMPARE(m.value(u"cikisYap"_s).toString(), u"Çıkış yap"_s);
        QCOMPARE(m.value(u"onayBaslik"_s).toString(), EsitlemeOnayiMetinleri::BASLIK);
        QCOMPARE(m.value(u"onayMetni"_s).toString(), EsitlemeOnayiMetinleri::METIN);
        QCOMPARE(m.value(u"onayKabul"_s).toString(), u"Kabul et"_s);
        QCOMPARE(m.value(u"onayRed"_s).toString(), u"Şimdi değil"_s);
        QCOMPARE(m.value(u"sirDosya"_s).toString(), BaglanMetinleri::SIR_DOSYADA);
        QCOMPARE(m.value(u"sirOturum"_s).toString(), BaglanMetinleri::SIR_OTURUMDA);
        QVERIFY(!m.value(u"sirAnahtarZinciri"_s).toString().isEmpty());
        QCOMPARE(m.value(u"herCihazdaDugme"_s).toString(), u"Her cihazda kapat"_s);
        QCOMPARE(m.value(u"yalnizBuradaDugme"_s).toString(), u"Yalnız burada kapat"_s);
        QCOMPARE(m.value(u"onceEsitle"_s).toString(), u"Önce eşitle"_s);
        QCOMPARE(m.value(u"herCihazdaMetni"_s).toString(),
                 u"Sunucudaki eşitleme kayıtların ve eklediğin kitapların sunucudaki kopyası silinir; bütün cihazlarında "
                 "eşitleme kapanır. Bu cihazdaki verilerin ve bu cihaza inmiş kitapların yerinde kalır. Öbür cihazların da kendi verilerini korur."_s);
        const QString taban = u"Sunucudaki kayıtların ve öbür cihazlarının eşitlemesi olduğu gibi kalır; yalnız bu "
                              "bilgisayar eşitlemeyi bırakır. Bu cihazdaki verilerin yerinde kalır."_s;
        QCOMPARE(VeriVekili::ornek()->yalnizBuradaMetni(0), taban);
        QCOMPARE(VeriVekili::ornek()->yalnizBuradaMetni(4),
                 taban + u" Bu bilgisayarda henüz gönderilmemiş 4 değişiklik var; kapatırsan burada bekler, eşitlemeyi yeniden açınca gönderilir."_s);
        QCOMPARE(VeriVekili::ornek()->parmakIziSatiri(u"698B EA63 DC44 A344"_s),
                 u"Anahtar parmak izi: 698B EA63 DC44 A344"_s);
        // Sorumlunla paylaşım (Task 14).
        QCOMPARE(m.value(u"paylasimBaslik"_s).toString(), u"Sorumlunla paylaşım"_s);
        QCOMPARE(m.value(u"paylasimAciklama"_s).toString(), PaylasimAyarMetinleri::ACIKLAMA);
        QCOMPARE(m.value(u"notAnahtari"_s).toString(), u"Notlarımı sorumlumla paylaş"_s);
        QCOMPARE(m.value(u"notAcik"_s).toString(), PaylasimAyarMetinleri::NOT_ACIK);
        // Kutuyu silen rapor yalnız eşitleme açıkken gider (OrmanRaporcu bekletir): metin hemen silinir demez.
        QVERIFY(PaylasimAyarMetinleri::NOT_ACIK.endsWith(
            u"Kapatırsan sunucudaki kopya, eşitleme açıkken giden ilk raporla silinir."_s));
        QCOMPARE(m.value(u"notKapali"_s).toString(), PaylasimAyarMetinleri::NOT_KAPALI);
        QCOMPARE(m.value(u"canliAnahtari"_s).toString(), u"Şu an okuduğum kitabı paylaş"_s);
        QCOMPARE(m.value(u"canliMetni"_s).toString(), CanliPaylasimMetinleri::METIN);
    }
};

QTEST_MAIN(TstAyarlar)
#include "tst_ayarlar.moc"
