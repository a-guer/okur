// Okuma sürelerinin ölçümü (kayıt planı Görev 10): hangi anda neyin süresi işler. Ekranların bildirdikleri: tst_okuyucu,
// tst_lugat, tst_kelimeler; gerçek okuma ekranıyla tıklama, tekerlek ve tuş: qml/tst_lugat.qml.

#include <QtTest>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTimeZone>

#include <ctime>
#include <memory>

#include "arayuz/SureIzleyici.h"
#include "yardimci/SureOrtami.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

const QString BEN = u"KK-0001"_s;
const QString BASKA = u"KK-0002"_s;
const QString KITAP = u"herkul:risale:sozler"_s;
const TdvMaddesi IHLAS{u"ihlas"_s, u"İHLÂS"_s};
const TdvMaddesi SABIR{u"sabir"_s, u"SABIR"_s};

SureIzleyici::Yuzey ekran(int sayfa, const QList<TdvMaddesi>& maddeler = {})
{
    return {{{KITAP, 0, sayfa}}, maddeler};
}
QString s(int sayfa) { return u"%1/0/%2"_s.arg(KITAP).arg(sayfa); }

} // namespace

class TstSureIzleyici : public QObject {
    Q_OBJECT

    std::unique_ptr<SureOrtami> o_;
    SureIzleyici* i_ = nullptr;
    QObject okuyucu_, buyuk_, aa_;

    using Sayac = SureOrtami::Sayac;

private slots:
    // Okunan gün bilgisayarın yerel saatinden; Qt dilimin adını bulamasa da (kelime_tekrar::yerelDilim'deki neden).
    void gun_dilimin_adi_bilinmeden()
    {
        const QByteArray dosya = "/usr/share/zoneinfo/Europe/Istanbul";
        if (!QFile::exists(QString::fromLatin1(dosya)))
            QSKIP("Saat dilimi verisi yok");
        const bool vardi = qEnvironmentVariableIsSet("TZ");
        const QByteArray eski = qgetenv("TZ");
        qputenv("TZ", dosya);
        tzset();
        const auto geri = qScopeGuard([&] {
            vardi ? qputenv("TZ", eski) : qunsetenv("TZ");
            tzset();
        });
        const QTimeZone dilim = SureIzleyici::Baglantilar::varsayilan(QString()).bolge();
        const qint64 an = QDateTime(QDate(2026, 12, 4), QTime(22, 30), QTimeZone::UTC).toMSecsSinceEpoch();
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(an, dilim).time(), QTime(1, 30));   // sayacın ve deponun hesabı böyle
    }

    void init()
    {
        o_ = std::make_unique<SureOrtami>();
        i_ = &o_->izleyici;
        i_->ondeAyarla(true);
        i_->izinDegisti(BEN, true);
    }
    void cleanup() { o_.reset(); }

    void izin_yokken_hicbir_sey_kurulmaz()
    {
        SureOrtami o;
        SureIzleyici& i = o.izleyici;
        i.ondeAyarla(true);
        for (const QString& hesap : {QString(), BEN}) {
            i.izinDegisti(hesap, false);
            i.yuzey(&okuyucu_, ekran(1));
            o.saniye(60);
            i.sozlugeBakildi();
            i.yuzey(&okuyucu_, ekran(1, {IHLAS}));
            o.saniye(60);
            i.pencere(&buyuk_, {IHLAS}, true);
            i.pencereKalkti(&buyuk_);
            i.kitapKapandi(&okuyucu_);
            i.bitir();
            QVERIFY(!i.olcuyor());
        }
        QTest::qWait(50);
        QVERIFY(!i.depoKuruldu());
        QVERIFY(!QDir(o.dizin).exists());
    }

    void sayfa_onde_olculur_arkada_durur()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(10);
        i_->ondeAyarla(false);   // pencere küçültüldü, gizlendi ya da odağı yitirdi: hemen yazılır
        QCOMPARE(o_->kayit().sayfalar.value(s(1)), Sayac(10'000, 1));
        o_->saniye(100);
        i_->yuzey(&okuyucu_, ekran(2));   // arkadayken çevrilen sayfa
        o_->saniye(100);
        i_->ondeAyarla(true);
        o_->saniye(4);
        i_->yuzeyKalkti(&okuyucu_);
        o_->saniye(50);
        QCOMPARE(o_->kayit().sayfalar, (QMap<QString, Sayac>{{s(1), {10'000, 1}}, {s(2), {4'000, 1}}}));
    }

    // B2b: panel açık kalsa da sayfaya dönünce maddenin bakışı biter; panele dönmek aynı bakıştır.
    void panel_acikken_sayfaya_donus()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(10);
        i_->sozlugeBakildi();
        o_->saniye(1);   // aranıyor: sayfa sürer
        i_->yuzey(&okuyucu_, ekran(1, {IHLAS}));
        o_->saniye(5);
        i_->sayfayaDonuldu();
        i_->yuzey(&okuyucu_, ekran(2, {IHLAS}));
        o_->saniye(7);
        i_->sozlugeBakildi();   // panele dokunuldu
        o_->saniye(3);
        i_->yuzey(&okuyucu_, ekran(2));   // panel kapandı
        o_->saniye(4);
        i_->sozlugeBakildi();
        i_->yuzey(&okuyucu_, ekran(2, {IHLAS}));   // aynı kelime yeniden: yeni bakış
        o_->saniye(2);
        i_->yuzeyKalkti(&okuyucu_);
        const auto k = o_->kayit();
        QCOMPARE(k.sayfalar, (QMap<QString, Sayac>{{s(1), {11'000, 1}}, {s(2), {11'000, 1}}}));
        QCOMPARE(k.maddeler.value(u"ihlas"_s), Sayac(10'000, 2));
        QCOMPARE(k.basliklar.value(u"ihlas"_s), u"İHLÂS"_s);
    }

    void tdv_metni_olmayan_panel_sayfayi_durdurmaz()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(5);
        i_->sozlugeBakildi();
        o_->saniye(20);
        i_->kitapKapandi(&okuyucu_);
        QCOMPARE(o_->kayit().sayfalar.value(s(1)), Sayac(25'000, 1));
    }

    void obek_parcalari_esit_paylasir()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        i_->sozlugeBakildi();
        i_->yuzey(&okuyucu_, ekran(1, {IHLAS}));
        o_->saniye(4);
        i_->yuzey(&okuyucu_, ekran(1, {IHLAS, SABIR}));   // ikinci parça geldi: birincinin bakışı sürer
        o_->saniye(6);
        i_->yuzeyKalkti(&okuyucu_);
        QCOMPARE(o_->kayit().maddeler, (QMap<QString, Sayac>{{u"ihlas"_s, {7'000, 1}}, {u"sabir"_s, {3'000, 1}}}));
    }

    void buyuk_pencere_ayni_bakisi_surdurur_ve_sayfayi_durdurur()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(10);
        i_->sozlugeBakildi();
        i_->yuzey(&okuyucu_, ekran(1, {IHLAS}));
        o_->gec(600);
        QVERIFY(i_->tdvGorunuyor(u"ihlas"_s));
        QVERIFY(!i_->tdvGorunuyor(u"sabir"_s));
        i_->pencere(&buyuk_, {}, true);   // yükleniyor: ne panel ne sayfa işler
        o_->saniye(9);
        i_->pencere(&buyuk_, {IHLAS}, true);
        o_->gec(600);
        i_->pencereKalkti(&buyuk_);   // panele dönüş
        o_->saniye(2);
        i_->sayfayaDonuldu();
        o_->saniye(4);
        // Kubbealtı maddesinin büyük penceresi: arkadaki panelin TDV metni sayılmaz.
        i_->sozlugeBakildi();
        i_->pencere(&buyuk_, {}, false);
        o_->saniye(30);
        i_->pencereKalkti(&buyuk_);
        i_->yuzeyKalkti(&okuyucu_);
        const auto k = o_->kayit();
        QCOMPARE(k.maddeler, (QMap<QString, Sayac>{{u"ihlas"_s, {3'200, 1}}}));   // parçaların ikisi de 1 sn'nin altındaydı
        QCOMPARE(k.sayfalar.value(s(1)), Sayac(14'000, 2));
    }

    // Kelimeler ekranı: altında sayfa yok.
    void baska_ekrandan_acilan_buyuk_pencere()
    {
        i_->pencere(&buyuk_, {}, false);
        i_->pencere(&buyuk_, {SABIR}, false);
        o_->saniye(8);
        i_->pencereKalkti(&buyuk_);
        o_->saniye(8);
        i_->pencere(&buyuk_, {SABIR}, false);
        o_->saniye(2);
        i_->pencereKalkti(&buyuk_);
        QCOMPARE(o_->kayit().maddeler.value(u"sabir"_s), Sayac(10'000, 2));
    }

    // Sorunun cevabı başka maddede: ikinci pencere ilkinin üstünde. Süre yalnız üsttekinindir, alttakinin bakışı sonra sürer.
    void ust_uste_iki_buyuk_pencere()
    {
        const int ikinci = 0;
        const auto* ust = reinterpret_cast<const QObject*>(&ikinci);
        i_->yuzey(&okuyucu_, ekran(1));
        i_->pencere(&buyuk_, {IHLAS}, false);
        o_->saniye(5);
        i_->pencere(ust, {}, false);
        o_->saniye(1);
        i_->pencere(ust, {SABIR}, false);
        o_->saniye(4);
        i_->pencereKalkti(ust);
        o_->saniye(3);
        i_->pencereKalkti(&buyuk_);
        i_->yuzeyKalkti(&okuyucu_);
        const auto k = o_->kayit();
        QCOMPARE(k.maddeler.value(u"ihlas"_s).first, 8'000);
        QCOMPARE(k.maddeler.value(u"sabir"_s), Sayac(4'000, 1));
    }

    // Not yazmak okumak değildir; sayfanın görünümü sürer (sayısı artmaz, 3 saniyeye toplamıyla bakılır).
    void not_yazarken_hicbiri_islemez()
    {
        QQuickWindow w;
        QQuickItem not_(w.contentItem());
        i_->bolgeAyarla(&not_, SureIzleyici::Not);
        const auto notta = [&] {
            not_.setSize({50, 50});
            not_.setPosition({0, 0});
            QTest::mouseClick(&w, Qt::LeftButton, {}, {10, 10});
        };
        w.resize(200, 200);
        w.show();
        w.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        i_->pencereyiIzle(&w);
        i_->yuzey(&okuyucu_, ekran(1));
        for (int n = 0; n < 5; ++n) {
            o_->saniye(2);
            notta();
            o_->saniye(30);
            QTest::mouseClick(&w, Qt::LeftButton, {}, {100, 100});
        }
        notta();
        o_->saniye(30);
        not_.setVisible(false);   // panel kapandı: okur sayfada
        o_->saniye(1);
        i_->yuzeyKalkti(&okuyucu_);
        QCOMPARE(o_->kayit().sayfalar.value(s(1)), Sayac(11'000, 1));
        i_->pencereyiIzle(nullptr);
    }

    void gorunum_paneli_sayfayi_orter()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(5);
        i_->ortu(&aa_, true);
        i_->ortu(&aa_, true);
        o_->saniye(50);
        i_->ortu(&aa_, false);
        o_->saniye(5);
        {
            QObject gecici;
            i_->ortu(&gecici, true);
            o_->saniye(50);
        }   // örten pencere yok edildi
        o_->saniye(5);
        i_->yuzeyKalkti(&okuyucu_);
        QCOMPARE(o_->kayit().sayfalar.value(s(1)), Sayac(15'000, 3));
    }

    void kapanan_ekran_yenisininkini_birakmaz()
    {
        QObject ikinci;
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(5);
        i_->yuzey(&ikinci, ekran(9));   // üstüne başka kitap açıldı
        i_->yuzeyKalkti(&okuyucu_);
        o_->saniye(6);
        i_->yuzey(&okuyucu_, ekran(1));
        i_->kitapKapandi(&ikinci);
        o_->saniye(5);
        i_->yuzeyKalkti(&okuyucu_);
        QCOMPARE(o_->kayit().sayfalar, (QMap<QString, Sayac>{{s(1), {10'000, 2}}, {s(9), {6'000, 1}}}));
    }

    void kaydetmeyen_kipte_olculmez()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(5);
        i_->kaydetmeDegisti(false);
        o_->saniye(60);
        i_->sozlugeBakildi();
        i_->yuzey(&okuyucu_, ekran(1, {IHLAS}));
        o_->saniye(60);
        i_->kaydetmeDegisti(true);
        o_->saniye(4);
        i_->yuzeyKalkti(&okuyucu_);
        QCOMPARE(o_->kayit().toplam(), 9'000);
    }

    // Süre çıkan hesabındır; yeni hesaba yalnız kendi zamanı yazılır.
    void hesap_degisince_sure_cikaninkidir()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(10);
        i_->izinDegisti(BASKA, true);
        o_->saniye(5);
        i_->izinDegisti({}, false);   // çıkış
        o_->saniye(100);
        QVERIFY(!i_->olcuyor());
        QCOMPARE(o_->kayit(BEN).sayfalar.value(s(1)), Sayac(10'000, 1));
        QCOMPARE(o_->kayit(BASKA).sayfalar.value(s(1)), Sayac(5'000, 1));
    }

    void kapatan_hesabin_sureleri_silinir()
    {
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(10);
        i_->izinDegisti(BASKA, true);
        o_->saniye(10);
        i_->sayfayaDonuldu();
        i_->yuzey(&okuyucu_, ekran(2));
        QVERIFY(!o_->kayit(BASKA).sayfalar.isEmpty());
        o_->saniye(10);
        i_->izinDegisti(BASKA, false);   // işleyen 10 sn de atılır
        QVERIFY(!i_->olcuyor());
        QTRY_VERIFY(o_->kayit(BASKA).sayfalar.isEmpty());
        QCOMPARE(o_->kayit(BEN).sayfalar.value(s(1)), Sayac(10'000, 1));

        // Kapatılırken süreç ölmüşse dosya sonraki açılışta silinir.
        SureIzleyici sonraki(o_->baglantilar());
        QVERIFY(SureDeposu::dosyaVar(o_->dizin));
        sonraki.izinDegisti({}, false);   // hesap daha okunmadı: dokunulmaz
        QTest::qWait(50);
        QVERIFY(!sonraki.depoKuruldu());
        sonraki.izinDegisti(BEN, false);
        QTRY_VERIFY(!SureDeposu::dosyaVar(o_->dizin));
    }

    // Anahtarı kapalı hesabın kalıntı temizliği arka planda beklerken okur açtı: yeni süreleri silinmez.
    void gec_kalan_temizlik_yeni_sureyi_silmez()
    {
        QSemaphore basladi, birak;
        SureIzleyici::Baglantilar b = o_->baglantilar();
        b.dosyaVar = [&] {
            basladi.release();
            birak.acquire();
            return true;
        };
        SureIzleyici i(b);
        i.ondeAyarla(true);
        i.izinDegisti(BASKA, false);
        basladi.acquire();
        i.izinDegisti(BASKA, true);
        i.yuzey(&okuyucu_, ekran(1));
        o_->saniye(10);
        i.kitapKapandi(&okuyucu_);
        birak.release();
        QTest::qWait(100);
        QCOMPARE(i.depo()->bekleyenler(BASKA).size(), 1);
    }

    // 5 dakika dokunulmayan sayfa durur; pencerenin gerçek olayları sayacı sürdürür.
    void bosta_kalma_ve_etkinlik()
    {
        QQuickWindow w;
        w.resize(200, 200);
        w.show();
        w.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        i_->ondeAyarla(false);
        i_->pencereyiIzle(&w);   // odaktaki pencere: önde
        i_->yuzey(&okuyucu_, ekran(1));
        for (int n = 0; n < 3; ++n) {
            o_->saniye(200);
            n == 0   ? QTest::mouseMove(&w, {n + 5, 50})
            : n == 1 ? QTest::keyClick(&w, Qt::Key_Down)
                     : QTest::mouseClick(&w, Qt::LeftButton, {}, {50, 50});
        }
        o_->saniye(3600);
        QTest::keyClick(&w, Qt::Key_Down);
        o_->saniye(10);
        i_->yuzeyKalkti(&okuyucu_);
        QCOMPARE(o_->kayit().sayfalar.value(s(1)), Sayac((600 + 300 + 10) * 1000, 1));

        i_->yuzey(&okuyucu_, ekran(2));
        o_->saniye(5);
        w.hide();
        o_->saniye(50);
        QCOMPARE(o_->kayit().sayfalar.value(s(2)), Sayac(5'000, 1));
        w.show();
        w.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        o_->saniye(5);
        w.showMinimized();
        o_->saniye(50);
        QCOMPARE(o_->kayit().sayfalar.value(s(2)), Sayac(10'000, 2));
        i_->pencereyiIzle(nullptr);
    }

    // Bölgeler: basılan yer, tekerleğin döndüğü yer ve odaktaki öğe. İç içeyse en içteki.
    void okurun_dokundugu_yer()
    {
        QQuickWindow w;
        w.resize(300, 100);
        auto* panel = new QQuickItem(w.contentItem());
        panel->setPosition({100, 0});
        panel->setSize({200, 100});
        panel->setFlag(QQuickItem::ItemIsFocusScope);
        auto* notAlani = new QQuickItem(panel);
        notAlani->setPosition({100, 0});
        notAlani->setSize({100, 100});
        i_->bolgeAyarla(notAlani, SureIzleyici::Not);
        i_->bolgeAyarla(panel, SureIzleyici::Sozluk);
        w.show();
        w.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        i_->pencereyiIzle(&w);
        const auto tekerlek = [&](QPoint p) {
            QWheelEvent e(p, w.mapToGlobal(p), {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&w, &e);
        };
        // Her adım 2 sn: sayfa mı, madde mi, hiçbiri mi.
        const auto olcu = [&](const std::function<void()>& adim) {
            const auto once = o_->kayit();
            adim();
            i_->yuzey(&okuyucu_, ekran(1, {IHLAS}));
            o_->saniye(4);
            i_->yuzeyKalkti(&okuyucu_);
            const auto k = o_->kayit();
            const bool sayfa = k.sayfalar.value(s(1)).first > once.sayfalar.value(s(1)).first;
            const bool madde = k.maddeler.value(u"ihlas"_s).first > once.maddeler.value(u"ihlas"_s).first;
            return sayfa && madde ? u"ikisi"_s : sayfa ? u"sayfa"_s : madde ? u"madde"_s : u"hiçbiri"_s;
        };
        const auto bas = [&](int x) { QTest::mouseClick(&w, Qt::LeftButton, {}, {x, 50}); };
        QCOMPARE(olcu([&] { bas(150); }), u"madde"_s);
        QCOMPARE(olcu([&] { bas(50); }), u"sayfa"_s);
        QCOMPARE(olcu([&] { tekerlek({150, 50}); }), u"madde"_s);
        QCOMPARE(olcu([&] { tekerlek({50, 50}); }), u"sayfa"_s);
        QCOMPARE(olcu([&] { bas(250); }), u"hiçbiri"_s);
        QCOMPARE(olcu([&] { bas(150); }), u"madde"_s);
        QCOMPARE(olcu([&] { QTest::keyClick(&w, Qt::Key_Down); }), u"sayfa"_s);   // odak sayfada
        panel->forceActiveFocus();
        QCOMPARE(olcu([&] { QTest::keyClick(&w, Qt::Key_Down); }), u"madde"_s);
        w.contentItem()->forceActiveFocus();
        QCOMPARE(olcu([&] { QTest::keyClick(&w, Qt::Key_Alt); }), u"madde"_s);   // Alt+Tab sayfaya dönüş değildir
        // Örten pencerede basılan yer alttakini seçmez.
        QCOMPARE(olcu([&] {
                     i_->ortu(&aa_, true);
                     bas(50);
                     i_->ortu(&aa_, false);
                 }),
                 u"madde"_s);
        i_->pencereyiIzle(nullptr);
    }

    // Okuma günü 19.00'da döner. Duvar saati sıçrasa da süre bozulmaz; uykuda tekdüze saat durur, gece sayılmaz.
    void gun_donusu_saat_sicramasi_ve_uyku()
    {
        const auto saat = [](int gun, int sa, int dk) {
            return QDateTime(QDate(2026, 12, gun), QTime(sa, dk), QTimeZone(QTimeZone::UTC)).toMSecsSinceEpoch();
        };
        o_->duvar = saat(24, 18, 59);
        i_->yuzey(&okuyucu_, ekran(1));
        o_->saniye(100);
        i_->yuzey(&okuyucu_, ekran(2));
        QCOMPARE(o_->kayit(BEN, u"2026-12-24"_s).sayfalar.value(s(1)).first, 60'000);
        QCOMPARE(o_->kayit(BEN, u"2026-12-25"_s).sayfalar.value(s(1)).first, 40'000);

        o_->saniye(10);
        o_->duvar -= 3 * 3'600'000;   // saat geri alındı
        o_->saniye(10);
        i_->yuzey(&okuyucu_, ekran(3));
        o_->saniye(10);
        o_->duvar += 8 * 3'600'000;   // kapak kapandı, sabah açıldı
        o_->saniye(10);
        i_->yuzeyKalkti(&okuyucu_);
        const auto k = o_->kayit();
        QCOMPARE(k.sayfalar.value(s(2)).first, 20'000);
        QCOMPARE(k.sayfalar.value(s(3)).first, 20'000);
    }

    // Diskle yalnız yazıcı iş parçacığı uğraşır: o takılıyken GUI beklemez. Sayfa çevirmenin bedeli.
    void gui_diski_beklemez()
    {
        QSemaphore birak;
        o_->yazici->gonder([&] { birak.acquire(); });
        QElapsedTimer t;
        t.start();
        constexpr int ADET = 5000;
        for (int n = 0; n < ADET; ++n) {
            i_->sayfayaDonuldu();
            i_->yuzey(&okuyucu_, ekran(n % 500 + 1));
            o_->saniye(4);
        }
        const double mikro = double(t.nsecsElapsed()) / 1000 / ADET;
        i_->kitapKapandi(&okuyucu_);
        i_->ondeAyarla(false);
        i_->izinDegisti(BASKA, true);
        QVERIFY(!QDir(o_->dizin).exists());
        birak.release();
        qInfo("sayfa çevirme başına ölçüm: %.2f µs", mikro);
        QVERIFY2(mikro < 100, qPrintable(QString::number(mikro)));
        QCOMPARE(o_->kayit().toplam(), qint64(ADET) * 4000);
    }
};

QTEST_MAIN(TstSureIzleyici)
#include "tst_sure_izleyici.moc"
