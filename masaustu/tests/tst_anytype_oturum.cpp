// Tek cihazda açık (tasarım §5.5): saf karar tablosu, oturum kaydının JSON'u, iki cihazlı durum makinesi (sahte kayıt +
// sahte saat) ve motorlu iki yazıcı sınaması (tek motor/hesap üzerinde, iki ayrı cihaz kimliğiyle aynı oturum
// nesnesine). Motorlu bölüm KELAM_ANYTYPE_MOTORU yoksa QSKIP (ağ kipi YalnizYerel).

#include "arayuz/AnytypeServisi.h"
#include "arayuz/AnytypeVekili.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/OturumDenetcisi.h"
#include "cekirdek/anytype/OturumKilidi.h"
#include "cekirdek/anytype/OturumNesnesi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "yardimci/OrtakSenaryo.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;
using D = OturumDenetcisi::Durum;
namespace K = kelam::anytype::OturumKilidi;

namespace {

OturumKaydi kayitOlustur(const QString& cihaz, qint64 acilis, qint64 nabiz, const QString& ad = u"Ev bilgisayarı"_s)
{
    OturumKaydi k;
    k.cihaz = cihaz;
    k.ad = ad;
    k.acilis = acilis;
    k.nabiz = nabiz;
    return k;
}

// Bellekte tek bir oturum kaydı (iki denetçi aynı nesneyi paylaşır).
struct SahteKayit : OturumKaynagi {
    OturumKaydi kayit;
    int yazimlar = 0;
    bool okunamaz = false;
    bool yazilamaz = false;
    int okumaHatasi = 0;   // sıradaki bu kadar okuma başarısız olur
    int yazmaHatasi = 0;   // sıradaki bu kadar yazım başarısız olur
    std::optional<OturumKaydi> oku(QString* hata) override
    {
        if (okumaHatasi > 0) {
            --okumaHatasi;
            *hata = u"gizli-ayrinti-okuma"_s;
            return std::nullopt;
        }
        if (okunamaz) {
            *hata = u"okunamadı"_s;
            return std::nullopt;
        }
        return kayit;
    }
    bool yaz(const OturumKaydi& k, QString* hata) override
    {
        if (yazmaHatasi > 0) {
            --yazmaHatasi;
            *hata = u"gizli-ayrinti-yazma"_s;
            return false;
        }
        if (yazilamaz) {
            *hata = u"yazılamadı"_s;
            return false;
        }
        kayit = k;
        ++yazimlar;
        return true;
    }
};

struct Saat {
    qint64 t = 1'000'000;
    QList<int> beklemeler;   // denetçinin beklediği süreler (sanal: saat ilerler)
    std::function<qint64()> islev() { return [this] { return t; }; }
    std::function<void(int)> bekle()
    {
        return [this](int ms) {
            beklemeler.append(ms);
            t += ms;
        };
    }
};

OturumDenetcisi::Ayar cihazAyari(Saat& s, const QString& cihaz, const QString& ad, qint64 acilis)
{
    return {cihaz, ad, acilis, s.islev(), s.bekle()};
}

}  // namespace

class TstAnytypeOturum : public QObject {
    Q_OBJECT

private slots:
    // ------------------------------------------------------------------------------------------- saf karar
    // Saf karar tablosu, yanıt yok, bozuk kayıt ve JSON gidiş-dönüşü: satırlar yardimci/OrtakSenaryo.h'de (Android ortak
    // fikstürü oturum.json da onlardan üretilir).
    void karar_tablosu_data()
    {
        QTest::addColumn<int>("satir");
        const auto t = ortak::oturumKararTablosu();
        for (int i = 0; i < t.size(); ++i) QTest::newRow(t[i].ad) << i;
    }
    void karar_tablosu()
    {
        QFETCH(int, satir);
        const ortak::OturumKararSatiri r = ortak::oturumKararTablosu().at(satir);
        QCOMPARE(ortak::kararAdi(K::karar(r.kayit, r.cihaz, r.acilis, r.simdi, r.agVar, r.sahibiydik, r.kaydediyordu,
                     r.canliGozlemi)),
            ortak::kararAdi(r.beklenen));
    }
    void yanit_yok_tablosu_data()
    {
        QTest::addColumn<int>("satir");
        const auto t = ortak::yanitYokTablosu();
        for (int i = 0; i < t.size(); ++i) QTest::newRow(t[i].ad) << i;
    }
    void yanit_yok_tablosu()
    {
        QFETCH(int, satir);
        const ortak::YanitYokSatiri r = ortak::yanitYokTablosu().at(satir);
        QCOMPARE(K::yanitYok(r.kayit, u"A"_s, r.simdi, r.canliGozlemi), r.beklenen);
    }
    void karar_bozuk_json_alir()
    {
        for (const QByteArray& j : ortak::bozukOturumMetinleri()) {
            const OturumKaydi k = OturumKaydi::jsondan(j);
            QVERIFY2(k.bos(), j.constData());
            QCOMPARE(K::karar(k, u"A"_s, 100, 5000, true), OturumKarari::Al);
        }
    }
    void kayit_json_gidis_donus()
    {
        const OturumKaydi k = ortak::tamOturumKaydi();
        const OturumKaydi d = OturumKaydi::jsondan(k.jsona());
        QCOMPARE(d, k);
        const QJsonObject o = QJsonDocument::fromJson(k.jsona()).object();
        QVERIFY(o.contains(u"kapatmaIstegi"_s));   // §5.5'teki alan adı
        QCOMPARE(OturumKaydi::jsondan(OturumKaydi{}.jsona()), OturumKaydi{});
    }

    // ---------------------------------------------------------------------- iki cihaz (sahte kayıt, sahte saat)
    void iki_cihaz_kapatma_akisi()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev bilgisayarı"_s, s.t), kayit);
        auto sonuc = a.tik(true);
        QVERIFY(a.sahip());
        QVERIFY(a.kaydediyor());
        QVERIFY(!sonuc.kaydetmeBasladi);   // ilk alış: konum yazımı gerekmez
        QCOMPARE(kayit.kayit.cihaz, u"A"_s);

        s.t += 5000;
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, s.t), kayit);
        sonuc = b.tik(true);
        QCOMPARE(b.durum(), D::Kaydetmiyor);
        QVERIFY(!b.kaydediyor());
        QVERIFY(sonuc.durumDegisti);
        QCOMPARE(b.baskaCihazAdi(), u"Ev bilgisayarı"_s);
        QCOMPARE(kayit.kayit.cihaz, u"A"_s);   // B yazmadı

        b.kapatmaIste();
        QCOMPARE(b.durum(), D::Bekleniyor);
        QCOMPARE(kayit.kayit.cihaz, u"A"_s);
        QVERIFY(kayit.kayit.istek && kayit.kayit.istek->cihaz == u"B"_s);

        s.t += 2000;
        sonuc = a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        QVERIFY(sonuc.kapanmaBasladi);
        QCOMPARE(a.baskaCihazAdi(), u"Dizüstü"_s);   // uyarıdaki cihaz adı: isteyen
        QVERIFY(a.kaydediyor());                      // bekleyen yazımlar bitsin
        // Kapanış uyarısı sürerken tekrar tik yeni olay üretmez.
        QVERIFY(!a.tik(true).kapanmaBasladi);

        a.birak();
        QVERIFY(kayit.kayit.bos());

        s.t += 2000;
        sonuc = b.tik(true);
        QCOMPARE(b.durum(), D::Serbest);
        QVERIFY(b.sahip());
        QVERIFY(sonuc.kaydetmeBasladi);   // kaydetme başladı: o andaki konum hemen yazılır
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
        QVERIFY(!kayit.kayit.istek);
    }
    // Cihaz adları kayıtta birikir (Defter notun işaretinde "kim yazdı"yı bununla söyler): sahip değişince, istekte ve
    // bırakılınca da durur.
    void cihaz_adlari_birikir()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev bilgisayarı"_s, s.t), kayit);
        a.tik(true);
        using Adlar = QMap<QString, QString>;
        QCOMPARE(kayit.kayit.adlar, (Adlar{{u"A"_s, u"Ev bilgisayarı"_s}}));
        s.t += 5000;
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, s.t), kayit);
        b.tik(true);
        QCOMPARE(b.adlar(), (Adlar{{u"A"_s, u"Ev bilgisayarı"_s}, {u"B"_s, u"Dizüstü"_s}}));   // yazmadan da bilir
        b.kapatmaIste();
        const Adlar ikisi{{u"A"_s, u"Ev bilgisayarı"_s}, {u"B"_s, u"Dizüstü"_s}};
        QCOMPARE(kayit.kayit.adlar, ikisi);
        s.t += 2000;
        a.tik(true);
        a.birak();
        QVERIFY(kayit.kayit.bos());
        QCOMPARE(kayit.kayit.adlar, ikisi);
        s.t += 2000;
        b.tik(true);
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
        QCOMPARE(kayit.kayit.adlar, ikisi);
        // Gidiş dönüş; eski sürümün `adlar`sız kaydındaki sahibin adı da öğrenilir.
        QCOMPARE(OturumKaydi::jsondan(kayit.kayit.jsona()), kayit.kayit);
        kayit.kayit = kayitOlustur(u"C"_s, 10, s.t);
        kayit.kayit.ad = u"Telefon"_s;
        b.tik(true);
        QCOMPARE(b.adlar().value(u"C"_s), u"Telefon"_s);
        QCOMPARE(b.adlar().value(u"A"_s), u"Ev bilgisayarı"_s);
    }
    void yanit_yoksa_yine_de_kaydet_ve_eski_cihaz_kapanir()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev bilgisayarı"_s, s.t), kayit);
        a.tik(true);
        s.t += 1000;
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, s.t), kayit);
        b.tik(true);
        b.kapatmaIste();
        // A uyuyor: nabız yok, ama kayıt 2 dk dolmadan canlı. 59 sn: hâlâ bekleniyor; 60 sn: yanıt yok.
        s.t += 59'000;
        kayit.kayit.nabiz = s.t;   // (A nabzı: canlı kalsın)
        b.tik(true);
        QCOMPARE(b.durum(), D::Bekleniyor);
        s.t += 1000;
        kayit.kayit.nabiz = s.t;
        b.tik(true);
        QCOMPARE(b.durum(), D::YanitYok);
        QCOMPARE(b.baskaCihazAdi(), u"Ev bilgisayarı"_s);

        const auto sonuc = b.yineDeKaydet();
        QCOMPARE(b.durum(), D::Serbest);
        QVERIFY(sonuc.kaydetmeBasladi);
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);

        // A uyanır: oturumunun alındığını görüp aynı uyarıyla kapanır.
        s.t += 1000;
        const auto a2 = a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        QVERIFY(a2.kapanmaBasladi);
        QCOMPARE(a.baskaCihazAdi(), u"Dizüstü"_s);
        // Oturum zorla alındı: eski cihaz uyarı süresince de yerel Okur verisine yazmaz (yeni cihazın konumunu ezmesin).
        QVERIFY(a.devralindi());
        QVERIFY(!a.kaydediyor());
        QVERIFY(!a.anytypeYazabilir());
        a.birak();   // kayıt B'nin: dokunulmaz
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);

        // B nabız yazmaya devam eder, kendi işaretini taşısa da kapanmaz.
        s.t += OturumKilidi::NABIZ_MS;
        b.tik(true);
        QCOMPARE(b.durum(), D::Serbest);
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
    }
    void olu_kayit_sormadan_alinir()
    {
        Saat s;
        SahteKayit kayit;
        kayit.kayit = kayitOlustur(u"A"_s, 10, s.t - OturumKilidi::OLU_MS - 1);
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, s.t), kayit);
        b.tik(true);
        QCOMPARE(b.durum(), D::Serbest);
        QVERIFY(b.sahip());
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
    }
    void nabiz_30_snde_bir_yazilir()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, s.t), kayit);
        a.tik(true);
        QCOMPARE(kayit.yazimlar, 1);
        for (int i = 0; i < 5; ++i) {   // 5 sn aralıkla 25 sn: yazım yok
            s.t += 5000;
            a.tik(true);
        }
        QCOMPARE(kayit.yazimlar, 1);
        s.t += 5000;   // 30 sn
        a.tik(true);
        QCOMPARE(kayit.yazimlar, 2);
        QCOMPARE(kayit.kayit.nabiz, s.t);
    }
    void cevrimdisi_acilis_kaydeder_ag_gelince_sonradan_acilan_kaydetmez()
    {
        Saat s;
        SahteKayit kayit;
        kayit.kayit = kayitOlustur(u"A"_s, 10, s.t);   // A canlı
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, s.t + 500), kayit);
        b.tik(false);
        QCOMPARE(b.durum(), D::Serbest);   // çevrimdışı açılış kaydeden kip
        QVERIFY(b.kaydediyor());
        QVERIFY(!b.sahip());
        QCOMPARE(kayit.yazimlar, 0);
        s.t += 5000;
        kayit.kayit.nabiz = s.t;
        const auto sonuc = b.tik(true);
        QCOMPARE(b.durum(), D::Kaydetmiyor);
        QVERIFY(sonuc.durumDegisti);
        QVERIFY(!b.kaydediyor());
    }
    void okunamayan_ya_da_yazilamayan_kayit_durumu_bozmaz()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, s.t), kayit);
        kayit.okunamaz = true;
        a.tik(true);
        QVERIFY(!a.sahip());
        QCOMPARE(a.durum(), D::Belirsiz);   // çevrimiçi ve kayıt okunamıyor: Anytype'a yazılmaz
        QVERIFY(!a.anytypeYazabilir());
        QVERIFY(a.kaydediyor());           // yerel kapı açık (Karar P10)
        kayit.okunamaz = false;
        kayit.yazilamaz = true;
        a.tik(true);
        QVERIFY(!a.sahip());   // alınamadı: sonraki tik yeniden dener
        kayit.yazilamaz = false;
        a.tik(true);
        QVERIFY(a.sahip());
    }
    void yeniden_acilista_eski_istek_kapatmaz()
    {
        // A çöktü, kaydında B'nin eski isteği duruyor; A yeniden açılınca kapanmaz, oturumu temiz alır.
        Saat s;
        SahteKayit kayit;
        kayit.kayit = kayitOlustur(u"A"_s, 10, s.t - 1000);
        kayit.kayit.istek = KapatmaIstegi{u"B"_s, u"Dizüstü"_s, s.t - 2000};
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, s.t), kayit);
        a.tik(true);
        QCOMPARE(a.durum(), D::Serbest);
        QVERIFY(a.sahip());
        QVERIFY(!kayit.kayit.istek);
    }
    void yarisi_kaybeden_gec_acilan_kaydetmeyen_kipe_duser()
    {
        // İkisi de boş kaydı görüp yazdı; son yazan B (daha geç açıldı) kalmış: A kendi hakkını geri alır, B düşer.
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 1000), kayit);
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, 2000), kayit);
        a.tik(true);
        b.tik(true);   // A'nın kaydını canlı görür → kaydetmeyen
        QCOMPARE(b.durum(), D::Kaydetmiyor);
        // Eşzamanlı yazımı taklit: B'nin kaydı yazılmış gibi.
        kayit.kayit = kayitOlustur(u"B"_s, 2000, s.t);
        s.t += 1000;
        a.tik(true);   // A sahibiydi; kayıt B'nin, işaretsiz, B daha geç → Al
        QCOMPARE(kayit.kayit.cihaz, u"A"_s);
        s.t += 1000;
        b.tik(true);
        QCOMPARE(b.durum(), D::Kaydetmiyor);
    }

    // ---------------------------------------------------------------------------- inceleme düzeltmeleri (Task 11)
    // §5.5: çevrimdışı açılıp (kaydeden kipte) ağ gelince, başkası BİZDEN SONRA açılmışsa oturumu biz alırız; yalnız
    // sonradan açılan cihaz kaydetmeyen kipe düşer.
    void cevrimdisi_acilan_onceki_cihaz_ag_gelince_kaydetmeye_devam_eder()
    {
        Saat s;
        SahteKayit kayit;
        kayit.kayit = kayitOlustur(u"A"_s, 5000, s.t);   // A bizden SONRA açıldı, canlı
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, 1000), kayit);   // B daha önce açıldı, çevrimdışıydı
        b.tik(false);
        QCOMPARE(b.durum(), D::Serbest);
        QVERIFY(b.anytypeYazabilir());
        s.t += 5000;
        kayit.kayit.nabiz = s.t;
        b.tik(true);   // ağ geldi
        QCOMPARE(b.durum(), D::Serbest);
        QVERIFY(b.sahip());
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
        // Sonradan açılan A bir sonraki okumada kaydetmeyen kipe düşer; iki yazıcı kalmaz.
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 5000), kayit);
        s.t += 1000;
        a.tik(true);
        QCOMPARE(a.durum(), D::Kaydetmiyor);
    }
    void cevrimdisi_acilan_sonraki_cihaz_ag_gelince_yine_kaydetmez()
    {
        Saat s;
        SahteKayit kayit;
        kayit.kayit = kayitOlustur(u"A"_s, 500, s.t);   // A daha önce açılmış
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, 1000), kayit);
        b.tik(false);
        s.t += 5000;
        kayit.kayit.nabiz = s.t;
        b.tik(true);
        QCOMPARE(b.durum(), D::Kaydetmiyor);
    }

    // Durum Belirsiz: ilk başarılı tik'e dek Anytype'a yazılmaz; çevrimdışı açılış etkilenmez.
    void belirsiz_durum_ilk_basarili_tike_dek_anytype_yazmaz()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, s.t), kayit);
        QCOMPARE(a.durum(), D::Belirsiz);
        QVERIFY(!a.anytypeYazabilir());
        kayit.okunamaz = true;
        a.tik(true);
        QCOMPARE(a.durum(), D::Belirsiz);
        QVERIFY(!a.anytypeYazabilir());
        kayit.okunamaz = false;
        a.tik(true);
        QCOMPARE(a.durum(), D::Serbest);
        QVERIFY(a.anytypeYazabilir());
    }
    void belirsiz_durum_cevrimdisi_acilista_kayit_okunamasa_da_kaydeder()
    {
        Saat s;
        SahteKayit kayit;
        kayit.okunamaz = true;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, s.t), kayit);
        a.tik(false);
        QCOMPARE(a.durum(), D::Serbest);
        QVERIFY(a.anytypeYazabilir());
    }

    // Kapatiliyor: kayıt hâlâ bizimse yazılır; "yine de burada kaydet" ile başkasına geçtiyse hiçbir şey yazılmaz.
    void kapatiliyorda_yazim_yalniz_oturum_bizdeyse()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 1000), kayit);
        OturumDenetcisi b(cihazAyari(s, u"B"_s, u"Dizüstü"_s, 2000), kayit);
        a.tik(true);
        s.t += 1000;
        b.tik(true);
        b.kapatmaIste();
        s.t += 1000;
        a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        QVERIFY(a.anytypeYazabilir());   // normal kapanış: kuyruk 10 sn içinde boşaltılır
        // B bekleme süresinde yanıt alamadı ve oturumu zorla aldı.
        s.t += OturumKilidi::ISTEK_ZAMAN_ASIMI_MS + 1000;
        b.tik(true);
        QCOMPARE(b.durum(), D::YanitYok);
        b.yineDeKaydet();
        s.t += 1000;
        a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        QVERIFY(!a.anytypeYazabilir());   // oturum başkasına geçti
        const int yazimlar = kayit.yazimlar;
        s.t += 60000;
        a.tik(true);
        a.birak();   // bizim değil: dokunmaz
        QCOMPARE(kayit.yazimlar, yazimlar);
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
    }
    // birak(): okuma/yazma hatasında kısa aralıkla (2 deneme, 500 ms) yeniden dener; günlüğe yalnız hatanın türü
    // yazılır (motorun döndürdüğü ayrıntı değil).
    void birak_okuma_hatasinda_yeniden_dener()
    {
        QTest::failOnWarning(QRegularExpression(u"gizli-ayrinti"_s));   // motorun hata ayrıntısı günlüğe düşmez
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 1000), kayit);
        a.tik(true);
        QVERIFY(a.sahip());
        kayit.okumaHatasi = 1;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^Oturum bırakılırken kayıt okunamadı; deneme 1 / 2$"_s));
        QVERIFY(a.birak());
        QVERIFY(kayit.kayit.bos());
        QVERIFY(!a.sahip());
        QCOMPARE(s.beklemeler, QList<int>{OturumDenetcisi::BIRAK_ARA_MS});
        QCOMPARE(OturumDenetcisi::BIRAK_ARA_MS, 500);

        // Yazım hatası da yeniden denenir.
        SahteKayit k2;
        Saat s2;
        OturumDenetcisi b(cihazAyari(s2, u"A"_s, u"Ev"_s, 1000), k2);
        b.tik(true);
        k2.yazmaHatasi = 1;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^Oturum bırakılırken kayıt yazılamadı; deneme 1 / 2$"_s));
        QVERIFY(b.birak());
        QVERIFY(k2.kayit.bos());
    }
    void birak_basarisizsa_nabiz_durur_ve_sonraki_tik_yeniden_dener()
    {
        QTest::failOnWarning(QRegularExpression(u"gizli-ayrinti"_s));   // motorun hata ayrıntısı günlüğe düşmez
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 1000), kayit);
        a.tik(true);
        s.t += 29000;
        kayit.kayit.istek = KapatmaIstegi{u"B"_s, u"Dizüstü"_s, s.t};
        a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        const OturumKaydi once = kayit.kayit;
        kayit.okumaHatasi = 2;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^Oturum bırakılırken kayıt okunamadı; deneme 1 / 2$"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^Oturum bırakılırken kayıt okunamadı; deneme 2 / 2$"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^Oturum bırakılamadı \\(2 deneme\\); sonraki denetimde yeniden denenecek$"_s));
        QVERIFY(!a.birak());
        QVERIFY(a.sahip());   // bırakılamadı: kapanışta ya da sonraki tik'te yeniden denenir
        QCOMPARE(kayit.kayit, once);
        // Bırakma istendikten sonra Kapatılıyor'da nabız yazılmaz (eski cihaz kapanmasa da kayıt ölmeye gider); tik
        // bırakmayı yeniden dener.
        s.t += 31000;
        a.tik(true);
        QVERIFY(kayit.kayit.bos());
        QVERIFY(!a.sahip());
        s.t += 31000;
        a.tik(true);
        QVERIFY(kayit.kayit.bos());   // nabız yazılıp kayıt yeniden alınmadı
    }
    void birak_kayit_baskasindaysa_dokunmaz()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 1000), kayit);
        a.tik(true);
        kayit.kayit = kayitOlustur(u"B"_s, 2000, s.t);
        QVERIFY(a.birak());
        QVERIFY(!a.sahip());
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
        QCOMPARE(kayit.yazimlar, 1);   // yalnız ilk alış
    }
    // Yerel kapı (VeriVekili) vekilin kaydediyor'una bağlıdır: Kapatılıyor'da açık, devralındıysa kapalı.
    void vekil_kapatiliyorda_devralindiysa_yerel_kapi_kapanir()
    {
        using namespace kelam;
        AnytypeVekili* v = AnytypeVekili::ornek();
        auto geri = qScopeGuard([&] { v->sinamaOturum(u"serbest"_s, QString()); });
        QSignalSpy degisti(v, &AnytypeVekili::kaydediyorDegisti);
        v->sinamaOturum(u"kapatiliyor"_s, u"Dizüstü"_s);
        QVERIFY(v->kaydediyor());
        QVERIFY(VeriVekili::ornek()->kaydediyor());
        v->sinamaOturum(u"kapatiliyor"_s, u"Dizüstü"_s, true);
        QVERIFY(!v->kaydediyor());
        QVERIFY(!VeriVekili::ornek()->kaydediyor());
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(v->oturumDurumu(), u"kapatiliyor"_s);   // şerit ve kapanış uyarısı aynı kalır
    }
    void kapatiliyorda_nabiz_surer()
    {
        Saat s;
        SahteKayit kayit;
        OturumDenetcisi a(cihazAyari(s, u"A"_s, u"Ev"_s, 1000), kayit);
        a.tik(true);
        s.t += 29000;
        kayit.kayit.istek = KapatmaIstegi{u"B"_s, u"Dizüstü"_s, s.t};
        a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        const qint64 once = kayit.kayit.nabiz;
        s.t += 2000;
        a.tik(true);
        QVERIFY(kayit.kayit.nabiz > once);
        QVERIFY(kayit.kayit.istek.has_value());   // istek korunur
    }

    // Saat farkı: başkasının canlılığı nabzının DEĞİŞİMİYLE ölçülür; saati ileri/geri olsa da iki yazıcı kalmaz,
    // ölü cihaz da 2 dk içinde fark edilir.
    void saat_farki_ileri_giden_cihaz_olunce_iki_dakikada_olu_sayilir()
    {
        Saat sa, sb;   // B'nin saati 10 dk ileri
        sb.t = sa.t + 600000;
        SahteKayit kayit;
        OturumDenetcisi b(cihazAyari(sb, u"B"_s, u"Dizüstü"_s, 1000), kayit);
        OturumDenetcisi a(cihazAyari(sa, u"A"_s, u"Ev"_s, 2000), kayit);
        b.tik(true);
        sa.t += 1000;
        a.tik(true);
        QCOMPARE(a.durum(), D::Kaydetmiyor);   // B canlı (nabzı gelecekte)
        // B 25 sn'de bir nabız yazar (kendi saatiyle); A her seferinde canlı görür.
        for (int i = 0; i < 8; ++i) {
            sa.t += 30000;
            sb.t += 30000;
            b.tik(true);
            a.tik(true);
            QCOMPARE(a.durum(), D::Kaydetmiyor);
        }
        // B uyudu: nabız yok. 2 dk (A'nın yerel saatiyle) sonra A oturumu alır (eski kural: 12 dk beklerdi).
        for (int i = 0; i < 20 && a.durum() == D::Kaydetmiyor; ++i) {
            sa.t += 10000;
            a.tik(true);
        }
        QCOMPARE(a.durum(), D::Serbest);
        QVERIFY(a.sahip());
        QVERIFY(sa.t - 0 > 0);
    }
    void saat_farki_geri_kalan_canli_cihaz_iki_yazici_birakmaz()
    {
        Saat sa, sb;   // B'nin saati 10 dk geride, ama canlı ve daha önce açılmış
        sb.t = sa.t - 600000;
        SahteKayit kayit;
        OturumDenetcisi b(cihazAyari(sb, u"B"_s, u"Dizüstü"_s, 1000), kayit);
        OturumDenetcisi a(cihazAyari(sa, u"A"_s, u"Ev"_s, 2000), kayit);
        b.tik(true);
        sa.t += 1000;
        a.tik(true);   // B'nin nabzı yerel saatle 10 dk eski: ilk görüşte ölü sayılır, A oturumu alır
        QVERIFY(a.sahip());
        // B bir sonraki okumada oturumun A'ya geçtiğini görür; B daha önce açıldı → hakkını geri alır.
        sb.t += 5000;
        b.tik(true);
        QVERIFY(b.sahip());
        // A artık B'nin nabzının DEĞİŞTİĞİNİ görür (saat farkına rağmen canlı) → kaydetmeyen kip, kalıcı iki yazıcı yok.
        sa.t += 5000;
        a.tik(true);
        QCOMPARE(a.durum(), D::Kaydetmiyor);
        sb.t += 30000;
        sa.t += 30000;
        b.tik(true);
        a.tik(true);
        QCOMPARE(a.durum(), D::Kaydetmiyor);
        QCOMPARE(kayit.kayit.cihaz, u"B"_s);
    }
    void nabiz_izleyici_saf()   // OrtakSenaryo.h nabizSenaryolari (saati geri / ileri cihaz)
    {
        for (const auto& [ad, adimlar] : ortak::nabizSenaryolari()) {
            kelam::anytype::NabizIzleyici iz;
            for (int i = 0; i < adimlar.size(); ++i)
                QVERIFY2(iz.gozle(adimlar[i].kayit, adimlar[i].an) == adimlar[i].canli, qPrintable(u"%1: %2. adım"_s.arg(QString::fromUtf8(ad)).arg(i)));
        }
    }

    // -------------------------------------------------------- yazım kapısı (VeriServisi, tek kapı)
    // kaydediyor == false iken not/vurgu/yer imi/konum/okuma günlüğü/sözlük yazımları Depo'ya hiçbir şey yazmaz,
    // giden boş kalır; kapı açılınca aynı çağrılar yazar (kapıdan başka bir fark yok).
    void kaydetmeyen_kipte_hicbir_kullanici_verisi_yazilmaz()
    {
        using namespace kelam;
        const QString kitap = u"herkul:risale:sozler"_s;
        const QString metin = u"Bismillah her hayrın başıdır. Biz dahi başta ona başlarız."_s;
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        VeriVekili* veri = VeriVekili::ornek();
        IsaretVekili* isaret = IsaretVekili::ornek();
        auto temizle = qScopeGuard([&] { veri->durdur(); veri->kaydetmeAyarla(true); });
        veri->baslat(dizin.path());
        QVERIFY(QTest::qWaitFor([&] { return veri->hazir(); }, 10000));
        auto bariyer = [&] {   // veri iş parçacığının kuyruğu boşalsın
            QMetaObject::invokeMethod(veri->servis(), [] {}, Qt::BlockingQueuedConnection);
            QTest::qWait(150);
        };
        // Sözlük notu gerçekten yazılabilsin: not, var olan bir sözcüğe bağlanır (olmayan sözcüğe not reddedilir ve
        // kapı sınanmış olmaz). Sözcük kapı açıkken bir bakış kaydıyla yazılır.
        QFile ihlas(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/bak-ihlas.json"));
        QVERIFY(ihlas.open(QIODevice::ReadOnly));
        const BakSonucu sonuc = sozluk_json::bak(ihlas.readAll());
        QMetaObject::invokeMethod(veri->servis(), [s = veri->servis(), sonuc] {
            s->sozlukBakisKaydet(1, sonuc, u"ihlâs"_s, std::nullopt, QString());
        }, Qt::BlockingQueuedConnection);
        bariyer();
        QString sozcuk;
        {
            Depo d(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            const auto sozcukler = d.kayitlar(sozluk_ns::SOZCUK);
            QCOMPARE(sozcukler.size(), 1);
            sozcuk = sozcukler.first().key;
        }
        auto yazimlar = [&](int kac) {
            const qint64 an = QDateTime::currentMSecsSinceEpoch();
            IsaretPlani p = araligiDegistir(isaret->kitapIsaretleri(kitap), metin, kitap, 2, 10 + kac, 20 + kac,
                                            TUR_VURGU, renkBasvurusu(0, TUR_VURGU), an);
            planiHazirla(p, metin, 2, an);
            isaret->planUygula(p);
            YerImi y;
            y.anahtar = yeniAnahtar();
            y.kitap = kitap;
            y.bolum = 2;
            y.konum = YerImi::karakterKonumu(5 + kac);
            y.baslik = u"s. 12"_s;
            y.olusturma = y.guncelleme = an;
            isaret->yerImiYaz(y);
            veri->konumYaz(kitap, u"{\"version\":2}"_s, 0.25);
            veri->oturumYaz(kitap, an - 60000, an, -1, -1);
            QMetaObject::invokeMethod(veri->servis(), [s = veri->servis(), sozcuk] {
                s->sozlukNotKaydet(1, u"not-1"_s, sozcuk, u"anlam notu"_s);
            }, Qt::BlockingQueuedConnection);
            bariyer();
        };
        auto say = [&] {
            Depo d(dizin.filePath(u"kelam.sqlite"_s));
            // Q_ASSERT değil: Release'te (QT_NO_DEBUG) Q_ASSERT'in içi derlenmez, ac() hiç çağrılmaz; bağlantı kurulmadan
            // kayitlar() "Driver not loaded" atardı.
            if (!d.ac())
                qFatal("Depo açılamadı");
            int toplam = 0;
            for (const char* ns : {"not", "yer_imi", "kitap", "okuma_kaydi", "okuma_araligi", "sozcuk_notu"})
                toplam += int(d.kayitlar(QString::fromLatin1(ns)).size());
            return QPair<int, int>{toplam, d.gidenSayisi()};
        };

        const auto temel = say();   // tohum sözcüğün kendisi (kapı açıkken yazıldı); notlar sayıma girmez
        veri->kaydetmeAyarla(false);
        QVERIFY(!veri->servis()->kaydediyor());
        yazimlar(0);
        QCOMPARE(say(), temel);

        veri->kaydetmeAyarla(true);
        yazimlar(1);
        const auto acik = say();
        QVERIFY2(acik.first >= temel.first + 5, "kapı açıkken not, yer imi, konum, okuma kaydı ve sözlük notu yazılmalı");
        QVERIFY(acik.second >= temel.second + 5);
        Depo d(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        QCOMPARE(d.kayitlar(sozluk_ns::NOT).size(), 1);   // sözlük notu gerçekten yazıldı (reddedilmedi)
    }

    // ----------------------------------------------------------------------------------- motorlu (anytype)
    // AnytypeServisi (A, gerçek zamanlayıcılar, kısa aralıklar) + "ikinci cihaz" B: servisin kendi iş parçacığında,
    // işleyici içinde aynı istemciyle ikinci bir denetçi sürer. A açılışta oturumu alır; B kaydetmeyen kipe düşer, kapatma
    // ister; A uyarı gösterir, kuyruğu işler, oturumu bırakır ve kapanisHazir verir; B oturumu alır.
    void motorlu_servis_oturumu_ve_kapanis()
    {
        const QString motor = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
        if (motor.isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        kelam::AnytypeServisi::Ayar a;
        a.veriDizini = dizin.path();
        a.ag = AgKipi::YalnizYerel;
        a.otomatikBaslat = false;
        a.motorYolu = motor;
        a.motorHazirSn = 60;
        a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<kelam::SirDeposu> {
            return std::make_unique<kelam::DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        a.oturumAcik = true;
        a.cihaz = u"cihaz-a"_s;
        a.cihazAdi = u"Ev bilgisayarı"_s;
        a.kapanisUyariMs = 1500;
        a.oturumAraligiMs = 300;
        QThread is;
        auto servis = std::make_unique<kelam::AnytypeServisi>(std::move(a));
        servis->moveToThread(&is);
        is.start();
        // Her çıkışta (QTRY/QCOMPARE başarısızlığı dahil) servis kendi iş parçacığında kapatılıp silinir, iş parçacığı
        // beklenir. Yoksa erken dönüşte servis ana iş parçacığında silinir ve QThread çalışırken yıkılır (qFatal).
        auto temizle = qScopeGuard([&] {
            if (!servis)
                return;
            QMetaObject::invokeMethod(servis.get(), &kelam::AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
            kelam::AnytypeServisi* sv = servis.release();
            QMetaObject::invokeMethod(sv, [sv] { sv->deleteLater(); }, Qt::QueuedConnection);
            is.quit();
            is.wait();
        });
        QMetaObject::invokeMethod(servis.get(), &kelam::AnytypeServisi::baslat, Qt::BlockingQueuedConnection);

        // Bekleyen iş, kaydetmeyen kipte işlenmemeli (A kaydeden olduğu için burada işlenir; B kipinde sınanmaz).
        struct Ikinci {
            QMutex kilit;
            std::unique_ptr<OturumNesnesi> nesne;
            std::unique_ptr<OturumDenetcisi> denetci;
            D sonDurum = D::Serbest;
            QString baskaAd;
            bool kaydetmeBasladi = false;
            int adim = 0;
        };
        auto b = std::make_shared<Ikinci>();
        servis->isleyiciEkle(u"b"_s, [b](AnytypeIstemcisi& i, const kelam::AnytypeIsi& is, QString* hata) {
            QMutexLocker l(&b->kilit);
            const QString alan = is.veri.value(u"alan"_s).toString();
            const QString ne = is.veri.value(u"ne"_s).toString();
            if (ne == u"basla"_s) {
                b->nesne = std::make_unique<OturumNesnesi>(i, alan);
                if (!b->nesne->hazirla(hata))
                    return false;
                b->denetci = std::make_unique<OturumDenetcisi>(
                    OturumDenetcisi::Ayar{u"cihaz-b"_s, u"Dizüstü"_s, QDateTime::currentMSecsSinceEpoch() + 1000,
                                          [] { return QDateTime::currentMSecsSinceEpoch(); }, {}},
                    *b->nesne);
                b->denetci->tik(true);
            } else if (ne == u"kapat"_s) {
                b->denetci->kapatmaIste();
            } else if (ne == u"tik"_s) {
                const auto sonuc = b->denetci->tik(true);
                b->kaydetmeBasladi = b->kaydetmeBasladi || sonuc.kaydetmeBasladi;
            }
            b->sonDurum = b->denetci->durum();
            b->baskaAd = b->denetci->baskaCihazAdi();
            b->adim++;
            return true;
        });
        QSignalSpy durumlar(servis.get(), &kelam::AnytypeServisi::durumDegisti);
        QSignalSpy oturum(servis.get(), &kelam::AnytypeServisi::oturumDegisti);
        QSignalSpy istendi(servis.get(), &kelam::AnytypeServisi::kapanmaIstendi);
        QSignalSpy hazir(servis.get(), &kelam::AnytypeServisi::kapanisHazir);
        QMetaObject::invokeMethod(servis.get(), &kelam::AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!durumlar.isEmpty()
                && durumlar.last().at(0).value<kelam::AnytypeDurumu>() == kelam::AnytypeDurumu::Hazir, 240000);
        QString alan;
        {
            kelam::Depo d(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            alan = d.durum(u"anytype.alan"_s).value_or(QString());
            QVERIFY(!alan.isEmpty());
        }
        auto isEkle = [&](const QString& ne) {
            kelam::AnytypeServisi* sv = servis.get();
            const kelam::AnytypeIsi i{u"b"_s, ne, QJsonObject{{u"alan"_s, alan}, {u"ne"_s, ne}}};
            QMetaObject::invokeMethod(sv, [sv, i] { sv->isEkle(i); }, Qt::QueuedConnection);
        };
        auto adim = [&] { QMutexLocker l(&b->kilit); return b->adim; };

        // A oturumu alır (ilk tik); B açılır: A canlı → kaydetmeyen kip.
        isEkle(u"basla"_s);
        QTRY_COMPARE_WITH_TIMEOUT(adim(), 1, 30000);
        { QMutexLocker l(&b->kilit); QCOMPARE(b->sonDurum, D::Kaydetmiyor); QCOMPARE(b->baskaAd, u"Ev bilgisayarı"_s); }
        isEkle(u"kapat"_s);
        QTRY_COMPARE_WITH_TIMEOUT(adim(), 2, 30000);
        { QMutexLocker l(&b->kilit); QCOMPARE(b->sonDurum, D::Bekleniyor); }

        // A isteği görür: uyarı, sonra bırakıp kapanışa hazır.
        QTRY_COMPARE_WITH_TIMEOUT(istendi.size(), 1, 30000);
        QCOMPARE(istendi.first().at(0).toString(), u"Dizüstü"_s);
        QTRY_COMPARE_WITH_TIMEOUT(hazir.size(), 1, 30000);
        QVERIFY(!oturum.isEmpty());
        QCOMPARE(oturum.last().at(0).toInt(), int(D::Kapatiliyor));

        // Uyarı süresi doldu: A yeni iş almaz (§5.5: bekleyen yazımlar en çok 10 sn; sonra uygulama kapanır). Kuyruğa
        // giren iş birkaç oturum aralığı boyunca işlenmemeli.
        isEkle(u"tik"_s);
        QTest::qWait(1500);   // 5 oturum aralığı (300 ms)
        QCOMPARE(adim(), 2);

        // B artık oturumu alır. B ayrı bir cihazdır: tik'i A'nın kuyruğundan değil, doğrudan (motorun iş parçacığında)
        // yürür; uygulamadaki gibi Bekleniyor'da aralıkla yinelenir (tek okuma geçici olarak başarısız olabilir).
        // Her başarısız denemede okunan kayıt günlüğe düşer: A bırakmadıysa (kayıt hâlâ A'nın) test burada açıkça düşer.
        for (int deneme = 0; deneme < 15; ++deneme) {
            QMetaObject::invokeMethod(servis.get(), [b] {
                QMutexLocker l(&b->kilit);
                const auto sonuc = b->denetci->tik(true);
                b->kaydetmeBasladi = b->kaydetmeBasladi || sonuc.kaydetmeBasladi;
                b->sonDurum = b->denetci->durum();
                b->adim++;
                if (b->sonDurum != D::Serbest) {
                    QString th;
                    const auto k = b->nesne->oku(&th);
                    qInfo() << "B henüz oturumu almadı; durum" << int(b->sonDurum) << "kayıt"
                            << (k ? QString::fromUtf8(k->jsona()) : u"okunamadı: "_s + th);
                }
            }, Qt::BlockingQueuedConnection);
            {
                QMutexLocker l(&b->kilit);
                if (b->sonDurum == D::Serbest)
                    break;
            }
            QTest::qWait(2000);   // Bekleniyor aralığı (OturumDenetcisi::aralik)
        }
        { QMutexLocker l(&b->kilit); QCOMPARE(b->sonDurum, D::Serbest); QVERIFY(b->kaydetmeBasladi); }
    }
    void motorlu_iki_yazici_tek_nesne()
    {
        const QString motor = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
        if (motor.isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        AnytypeIstemcisi istemci;
        QString hata, ifade;
        QVERIFY2(istemci.baslat({motor, dizin.path(), std::chrono::seconds(60)}, &hata), qPrintable(hata));
        auto kapat = qScopeGuard([&] { istemci.kapat(); });
        const auto oturum = istemci.hesapOlustur(u"Okur Sınama"_s, AgKipi::YalnizYerel, &ifade, &hata);
        QVERIFY2(oturum.has_value(), qPrintable(hata));
        const QString alan = istemci.alanOlustur(u"Kitaplar"_s, &hata);
        QVERIFY2(!alan.isEmpty(), qPrintable(hata));

        // Yinelenen oturum nesneleri (iki cihaz eşitlenmeden oluşturmuş): yenidenTara en küçük kimlikte birleştirir.
        {
            OturumNesnesi ilk(istemci, alan);
            QVERIFY2(ilk.hazirla(&hata), qPrintable(hata));
            const QString yinelenen = istemci.nesneOlustur(alan,
                QJsonObject{{u"type"_s, OturumNesnesi::TUR},
                    {u"properties"_s, QJsonObject{{u"name"_s, u"Okur oturumu"_s}, {OturumNesnesi::OZELLIK, QString::fromUtf8(OturumKaydi{}.jsona())}}}},
                u"okur-oturum-nesnesi-yinelenen"_s, &hata);
            QVERIFY2(!yinelenen.isEmpty(), qPrintable(hata));
            const QString kucuk = std::min(ilk.nesneKimligi(), yinelenen);
            const QString buyuk = std::max(ilk.nesneKimligi(), yinelenen);
            OturumNesnesi yanlis(istemci, alan, buyuk);   // büyük kimlikli nesneyi kullanan cihaz
            bool birlesti = false;
            for (int i = 0; i < 40 && !birlesti; ++i) {   // arama dizini gecikebilir
                QString th;
                birlesti = yanlis.yenidenTara(&th);
                if (!birlesti)
                    QThread::msleep(250);
            }
            QVERIFY2(birlesti, "yinelenen nesneler birleşmedi");
            QCOMPARE(yanlis.nesneKimligi(), kucuk);
            QString th;
            QVERIFY(!yanlis.yenidenTara(&th));   // zaten en küçükte: değişiklik yok
        }

        // İki "cihaz": aynı motor ve hesap, iki ayrı oturum kaydı yazıcısı (iki OturumNesnesi).
        OturumNesnesi nesneA(istemci, alan), nesneB(istemci, alan);
        QVERIFY2(nesneA.hazirla(&hata), qPrintable(hata));
        QVERIFY2(nesneB.hazirla(&hata), qPrintable(hata));
        QCOMPARE(nesneB.nesneKimligi(), nesneA.nesneKimligi());   // aynı nesneye yakınsar
        // Başlangıçta kayıt boş.
        const auto bos = nesneA.oku(&hata);
        QVERIFY2(bos.has_value(), qPrintable(hata));
        QVERIFY(bos->bos());

        Saat s;
        OturumDenetcisi a(cihazAyari(s, u"cihaz-a"_s, u"Ev bilgisayarı"_s, s.t), nesneA);
        OturumDenetcisi b(cihazAyari(s, u"cihaz-b"_s, u"Dizüstü"_s, s.t + 1000), nesneB);

        a.tik(true);
        QVERIFY(a.sahip());
        s.t += 3000;
        b.tik(true);
        QCOMPARE(b.durum(), D::Kaydetmiyor);
        QCOMPARE(b.baskaCihazAdi(), u"Ev bilgisayarı"_s);

        b.kapatmaIste();
        QCOMPARE(b.durum(), D::Bekleniyor);
        s.t += 2000;
        const auto sa = a.tik(true);
        QCOMPARE(a.durum(), D::Kapatiliyor);
        QVERIFY(sa.kapanmaBasladi);
        QCOMPARE(a.baskaCihazAdi(), u"Dizüstü"_s);
        a.birak();
        const auto birakilmis = nesneB.oku(&hata);
        QVERIFY2(birakilmis.has_value(), qPrintable(hata));
        QVERIFY(birakilmis->bos());

        s.t += 2000;
        const auto sb = b.tik(true);
        QCOMPARE(b.durum(), D::Serbest);
        QVERIFY(sb.kaydetmeBasladi);
        const auto son = nesneA.oku(&hata);
        QVERIFY2(son.has_value(), qPrintable(hata));
        QCOMPARE(son->cihaz, u"cihaz-b"_s);
        QCOMPARE(son->ad, u"Dizüstü"_s);

        // Üçüncü cihaz C: B'den kapanmasını ister; B uyuyor (tik yok), 60 sn sonra "yine de burada kaydet".
        OturumNesnesi nesneC(istemci, alan);
        QVERIFY2(nesneC.hazirla(&hata), qPrintable(hata));
        s.t += 1000;
        OturumDenetcisi c(cihazAyari(s, u"cihaz-c"_s, u"Telefon"_s, s.t), nesneC);
        c.tik(true);
        QCOMPARE(c.durum(), D::Kaydetmiyor);
        c.kapatmaIste();
        QCOMPARE(c.durum(), D::Bekleniyor);
        s.t += OturumKilidi::ISTEK_ZAMAN_ASIMI_MS + 1000;   // B'nin son nabzı 2 dk içinde: canlı
        c.tik(true);
        QCOMPARE(c.durum(), D::YanitYok);
        const auto sc = c.yineDeKaydet();
        QCOMPARE(c.durum(), D::Serbest);
        QVERIFY(sc.kaydetmeBasladi);
        const auto devir = nesneA.oku(&hata);
        QVERIFY2(devir.has_value(), qPrintable(hata));
        QCOMPARE(devir->cihaz, u"cihaz-c"_s);
        // B uyanır: oturumunun alındığını görüp kapanır; C'nin kaydına dokunmaz.
        s.t += 1000;
        const auto sb2 = b.tik(true);
        QCOMPARE(b.durum(), D::Kapatiliyor);
        QVERIFY(sb2.kapanmaBasladi);
        QCOMPARE(b.baskaCihazAdi(), u"Telefon"_s);
        b.birak();
        const auto sonKayit = nesneA.oku(&hata);
        QVERIFY2(sonKayit.has_value(), qPrintable(hata));
        QCOMPARE(sonKayit->cihaz, u"cihaz-c"_s);
    }
};

QTEST_MAIN(TstAnytypeOturum)
#include "tst_anytype_oturum.moc"
