// Okur Sunum'un kişi verisi, sahte sunucuya karşı: yoklama ve artımlı çekme, hataların ayrılması, verinin ne zaman
// atıldığı ve gizlendiği, grubun kitap paketleri. Süreler kısaltılmıştır (SURELER).

#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "sunum/SunumVerisi.h"
#include "yardimci/SahteSunum.h"

#include <QDirIterator>
#include <QTemporaryDir>
#include <QtTest>

using namespace kelam;
using namespace kelam::sunum;
using namespace kelam::sinama;
using Durum = SunumVerisi::Durum;
using Ariza = SahteSunum::Ariza;

namespace {

const QString KITAP = u"herkul:pirlanta:deneme"_s;
const QString SOZCUK = u"zeytin|"_s;
const QString GRUP_KITABI = u"u-435a4425b1fe4c9fa0a42dd99a1a8b20"_s;   // app/src/test/resources/kitaplarim/v1
const QString A = okurKimligi(1), B = okurKimligi(2), C = okurKimligi(3);
constexpr SunumSureleri SURELER{.yoklamaMs = 60, .cokIstekMs = 200, .zamanAsimiMs = 400, .gizlemeMs = 1500, .sayfa = 10};
constexpr PaketSureleri PAKET{.yoklamaMs = 80, .paylasilmamisMs = 80, .zamanAsimiMs = 2000};

} // namespace

class TstSunumVeri : public QObject {
    Q_OBJECT

    QTemporaryDir kok_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    std::unique_ptr<Bolum> bolum_;
    std::unique_ptr<SahteSunum> s_;
    std::unique_ptr<SunumVerisi> v_;

    QString paketKoku() const { return kok_.filePath(u"onbellek/kitaplarim"_s); }
    void ac(const QString& anahtar = SahteSunum::ANAHTAR) { v_->baslat(s_->adres(), anahtar); }
    qsizetype notlar(const QString& id) const
    {
        const auto o = v_->ozet(id);
        return o ? o->kitaplar.value(KITAP).notlar.size() : -1;
    }
    void not_(const QString& id, const QString& key, const QString& metin = u"uydurma not"_s)
    {
        s_->kayit(id, u"not"_s, key, notBelgesi(KITAP, *bolum_, u"zeytin ağacı"_s, metin, u"@highlight-slot:1:40"_s));
    }

    // Külliyatın grup kitabına verdiği ad, kopya kökte dururken: kişinin kaydındaki mi, paketin kendisininki ("ornek") mi.
    QString kulliyattakiAd() const
    {
        const QString hedef = paketKoku() + u'/' + GRUP_KITABI;
        if (!QDir().mkpath(hedef)
            || !QFile::copy(u"" KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/v1/"_s + GRUP_KITABI + u"/book.json"_s, hedef + u"/book.json"_s))
            return u"kopyalanamadı"_s;
        const auto k = kulliyat_->kitap(GRUP_KITABI);
        QDir(paketKoku()).removeRecursively();
        return k ? k->baslik : u"kitap yok"_s;
    }
    void kendiAdiylaKitap()
    {
        s_->kayit(A, u"kitaplarim"_s, GRUP_KITABI, eklenenBelgesi(u"Dedemin Defteri"_s));
        s_->paylas(GRUP_KITABI, true);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(kulliyatYaz(kok_.path(), u"deneme"_s, 3, 2, [](int m, int s) {
            return u"Makale %1 sayfa %2: bahçedeki zeytin ağacı rüzgârla sallanır. Yaşlı zeytin sustu."_s.arg(m).arg(s);
        }));
        kulliyat_ = std::make_shared<const Kulliyat>(kok_.path(), paketKoku());
        bolum_ = std::make_unique<Bolum>(kulliyat_->bolum(*kulliyat_->kitap(KITAP), 0));
    }
    void init()
    {
        s_ = std::make_unique<SahteSunum>();
        s_->okur(A, u"Ali"_s);
        s_->okur(B, u"Veli"_s);
        not_(A, u"a1"_s);
        not_(B, u"b1"_s);
        v_ = std::make_unique<SunumVerisi>(kulliyat_, paketKoku(), SURELER, PAKET);
    }
    void cleanup()
    {
        v_.reset();
        s_.reset();
        QVERIFY(!QFileInfo::exists(paketKoku()));   // her sınamadan sonra geçici kopya kalmaz
    }

    void liste_gelir_kimse_secili_degilken_kayit_istenmez()
    {
        QCOMPARE(v_->durum(), Durum::Kapali);
        ac();
        QCOMPARE(v_->durum(), Durum::Baglaniyor);
        QVERIFY(!v_->listeGeldi());
        QTRY_COMPARE(v_->durum(), Durum::Bagli);
        QVERIFY(v_->listeGeldi());
        QCOMPARE(v_->kisiler()->sayi(), 2);
        QCOMPARE(v_->kisiler()->seciliSayisi(), 0);
        const int once = s_->istekSayisi("okurlar");
        QTRY_VERIFY(s_->istekSayisi("okurlar") >= once + 3);   // yoklama sürer
        QCOMPARE(s_->istekSayisi("kayitlar"), 0);
        QVERIFY(v_->gorunenler().isEmpty());
        // Aynı adres ve anahtarla yeniden baslat, süren bağlantıyı kesmez.
        ac();
        QCOMPARE(v_->durum(), Durum::Bagli);
        // Yeni gelen kişi kendiliğinden görünür.
        s_->okur(C, u"Can"_s);
        QTRY_COMPARE(v_->kisiler()->sayi(), 3);
    }

    void secilen_artimli_cekilir()
    {
        for (int i = 2; i <= 25; ++i)   // üç sayfa
            not_(A, u"a%1"_s.arg(i));
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        QSignalSpy gorunen(v_.get(), &SunumVerisi::gorunenlerDegisti);
        v_->sec(A, true);
        QVERIFY(v_->gorunenler().isEmpty());   // verisi daha gelmedi
        QTRY_COMPARE(notlar(A), 25);
        QCOMPARE(s_->istekSayisi("kayitlar"), 3);
        QCOMPARE(s_->istekSayisi(B.toLatin1()), 0);
        QVERIFY(!gorunen.isEmpty());
        const auto g = v_->gorunenler();
        QCOMPARE(g.size(), 1);
        QCOMPARE(g[0].etiket, u"@Ali"_s);
        QCOMPARE(v_->kisiler()->data(v_->kisiler()->index(0), KisilerModeli::HazirRol), true);

        // Değişiklik yokken kayıt sorulmaz; verilmeyen türdeki değişiklik özeti yenilemez.
        const KisiOzetiP once = v_->ozet(A);
        const int liste = s_->istekSayisi("okurlar");
        QTRY_VERIFY(s_->istekSayisi("okurlar") >= liste + 3);
        QCOMPARE(s_->istekSayisi("kayitlar"), 3);
        s_->gizliDegisiklik(A);
        QTRY_COMPARE(s_->istekSayisi("kayitlar"), 4);
        QTest::qWait(150);
        QCOMPARE(s_->istekSayisi("kayitlar"), 4);
        QCOMPARE(v_->ozet(A), once);

        // Yeni, değişen ve silinen kayıt yalnız son imleçten sonrası sorularak gelir.
        s_->kayit(A, u"not"_s, u"a1"_s, {}, true);
        not_(A, u"a2"_s, u"düzeltildi"_s);
        not_(A, u"a26"_s);
        QTRY_VERIFY(v_->ozet(A) != once);
        QTRY_COMPARE(v_->ozet(A)->kitaplar[KITAP].notlar.constFirst().isaret.anahtar, u"a26"_s);
        QCOMPARE(notlar(A), 25);
        QCOMPARE(v_->ozet(A)->kitaplar[KITAP].notlar.at(1).isaret.notMetni, u"düzeltildi"_s);
        QCOMPARE(once->kitaplar[KITAP].notlar.size(), 25);   // elde tutulan özet değişmez
        QVERIFY(s_->istekSayisi("since=26") >= 1);
        QCOMPARE(s_->istekSayisi("since=0&"), 1);

        // Liste özetle birlikte yenilenir.
        QTRY_VERIFY(v_->liste(A, KITAP));
        QCOMPARE(v_->liste(A, KITAP)->notlar.size(), 25);
        not_(A, u"a27"_s);
        QTRY_VERIFY(v_->liste(A, KITAP)->notlar.size() == 26);

        v_->sec(B, true);
        QTRY_COMPARE(notlar(B), 1);
        // Seçimi kalkan görünmez ve çekilmez; geri seçilince elindeki hemen görünür.
        v_->sec(A, false);
        QVERIFY(!v_->ozet(A));
        QCOMPARE(v_->gorunenler().size(), 1);
        v_->sec(A, true);
        QCOMPARE(notlar(A), 26);
    }

    void kaydi_olmayan_kisi_de_hazir_olur()
    {
        s_->okur(C, u"Can"_s);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 3);
        v_->sec(C, true);
        QTRY_VERIFY(v_->ozet(C));
        QCOMPARE(notlar(C), 0);
        const int once = s_->istekSayisi("kayitlar"), liste = s_->istekSayisi("okurlar");
        QTRY_VERIFY(s_->istekSayisi("okurlar") >= liste + 3);
        QCOMPARE(s_->istekSayisi("kayitlar"), once);
    }

    void izni_kalkan_hemen_duser()
    {
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->hepsiniSec(true);
        QTRY_VERIFY(notlar(A) == 1 && notlar(B) == 1);
        v_->bolumleriIste(KITAP, {0});
        QTRY_VERIFY(v_->bolumIsaretleri(A, KITAP, 0) && v_->bolumIsaretleri(B, KITAP, 0));
        QCOMPARE(v_->bolumIsaretleri(A, KITAP, 0)->isaretler.size(), 1);
        QVERIFY(!v_->liste(A));   // havuzda kuruluyor
        QTRY_VERIFY(v_->liste(A));
        QCOMPARE(v_->liste(A)->notlar.size(), 1);

        // Verinin, işaretlerin ve seçimin düşmesi aynı anda: gorunenlerDegisti sırasında hiçbiri kalmamıştır.
        std::weak_ptr<const KisiOzeti> eski = v_->ozet(A);
        bool birAradaDustu = true;
        connect(v_.get(), &SunumVerisi::gorunenlerDegisti, this, [&] {
            if (v_->kisiler()->sayi() == 1)
                birAradaDustu = birAradaDustu && !v_->ozet(A) && !v_->bolumIsaretleri(A, KITAP, 0) && !v_->liste(A)
                                && v_->gorunenler().size() == 1;
        });
        s_->cikar(A);
        QTRY_COMPARE(v_->kisiler()->sayi(), 1);
        QVERIFY(birAradaDustu);
        QVERIFY(!v_->ozet(A));
        QVERIFY(!v_->bolumIsaretleri(A, KITAP, 0));
        QCOMPARE(v_->kisiler()->secililer(), QStringList{B});
        QTRY_VERIFY(eski.expired());   // bellekte de kalmaz
        QCOMPARE(notlar(B), 1);
        QVERIFY(v_->bolumIsaretleri(B, KITAP, 0));

        // Dönünce seçili değildir; seçilince baştan çekilir.
        s_->okur(A, u"Ali"_s);
        not_(A, u"yeni"_s);
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        QTest::qWait(150);
        QVERIFY(!v_->ozet(A));
        v_->sec(A, true);
        QTRY_VERIFY(v_->ozet(A));
        QCOMPARE(v_->ozet(A)->kitaplar[KITAP].notlar.constFirst().isaret.anahtar, u"yeni"_s);
    }

    void izin_ya_da_epoch_degisince_bastan()
    {
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->hepsiniSec(true);
        QTRY_VERIFY(notlar(A) == 1 && notlar(B) == 1);
        const KisiOzetiP b = v_->ozet(B);

        bool dustu = false;
        connect(v_.get(), &SunumVerisi::gorunenlerDegisti, this, [&] { dustu = dustu || !v_->ozet(A); });
        s_->izinYenile(A);
        QTRY_VERIFY(dustu);
        QTRY_COMPARE(notlar(A), 1);
        QVERIFY(v_->kisiler()->seciliMi(A));   // listede kaldı: seçimi sürer
        QCOMPARE(s_->istekSayisi(A.toLatin1() + "/kayitlar?since=0&"), 2);
        QCOMPARE(v_->ozet(B), b);

        dustu = false;
        s_->epochArtir(A);
        not_(A, u"e1"_s);
        not_(A, u"e2"_s);
        QTRY_VERIFY(dustu);
        QTRY_COMPARE(notlar(A), 2);
        QCOMPARE(s_->istekSayisi(A.toLatin1() + "/kayitlar?since=0&"), 3);
    }

    // Liste onu daha gösterirken kayıt ucu 403 verdi: beklenmez.
    void kayit_ucu_403_verince_atilir()
    {
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->hepsiniSec(true);
        QTRY_VERIFY(notlar(A) == 1 && notlar(B) == 1);
        s_->ariza(Ariza::Yok403, A.toLatin1());
        s_->gizliDegisiklik(A);   // çekilecek bir şey var
        QTRY_VERIFY(!v_->ozet(A));
        QCOMPARE(v_->kisiler()->sayi(), 2);
        QCOMPARE(v_->durum(), Durum::Bagli);
        QCOMPARE(notlar(B), 1);
        const int istek = s_->istekSayisi(A.toLatin1()), liste = s_->istekSayisi("okurlar");
        QTRY_VERIFY(s_->istekSayisi("okurlar") >= liste + 6);
        QVERIFY(s_->istekSayisi(A.toLatin1()) - istek <= 6);   // art arda değil, yoklama hızında denenir
        s_->ariza(Ariza::Yok);
        QTRY_COMPARE(notlar(A), 1);
    }

    // Liste ile kayıt yanıtının arasında kayıtlar baştan başladı: o sayfa eldekilerin üstüne işlenmez.
    void epoch_uyusmayan_sayfa_islenmez()
    {
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->sec(A, true);
        QTRY_COMPARE(notlar(A), 1);
        s_->ariza(Ariza::BaskaEpoch);
        not_(A, u"a2"_s);
        QTRY_VERIFY(!v_->ozet(A));
        QTest::qWait(200);
        QVERIFY(!v_->ozet(A));
        s_->ariza(Ariza::Yok);
        QTRY_COMPARE(notlar(A), 2);
    }

    // Yalnız birinin kayıtları alınamıyor: öbürleri sürer, bağlantı kopuk sayılmaz, eldeki veri durur.
    void tek_kisinin_aksakligi_oburlerini_durdurmaz()
    {
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->hepsiniSec(true);
        QTRY_VERIFY(notlar(A) == 1 && notlar(B) == 1);
        s_->ariza(Ariza::Bozuk500, A.toLatin1());
        not_(A, u"a2"_s);
        not_(B, u"b2"_s);
        QTRY_COMPARE(notlar(B), 2);
        QCOMPARE(notlar(A), 1);
        QCOMPARE(v_->durum(), Durum::Bagli);
        s_->ariza(Ariza::Yok);
        QTRY_COMPARE(notlar(A), 2);
    }

    void gecersiz_anahtar()
    {
        kendiAdiylaKitap();
        ac(QString(43, u'y'));
        QTRY_COMPARE(v_->durum(), Durum::AnahtarGecersiz);
        QVERIFY(!v_->durumMetni().isEmpty());
        const int istek = s_->istekSayisi("okurlar");
        QTest::qWait(200);
        QCOMPARE(s_->istekSayisi("okurlar"), istek);   // yoklama durdu: sunucunun kilidi dolmaz
        ac();
        QTRY_COMPARE(v_->durum(), Durum::Bagli);
        v_->sec(A, true);
        QTRY_COMPARE(notlar(A), 1);
        QTRY_COMPARE(v_->grupKitaplari().value(0).durum, PaylasilanKitap::Durum::Hazir);
        QCOMPARE(kulliyat_->kitap(GRUP_KITABI)->baslik, u"Dedemin Defteri"_s);

        // Anahtar sunucuda iptal edildi: herkesin verisi ve liste hemen gider.
        s_->ariza(Ariza::Yanlis401);
        QTRY_COMPARE(v_->durum(), Durum::AnahtarGecersiz);
        QVERIFY(!v_->ozet(A));
        QCOMPARE(v_->kisiler()->sayi(), 0);
        QVERIFY(!v_->listeGeldi());
        QTRY_VERIFY(!QFileInfo::exists(paketKoku()));
        QCOMPARE(kulliyattakiAd(), u"ornek"_s);   // kişinin verdiği kitap adı da gider
        s_->ariza(Ariza::Yok);
        v_->yenidenDene();
        QTRY_COMPARE(v_->durum(), Durum::Bagli);
        QCOMPARE(v_->kisiler()->sayi(), 2);
    }

    void hatalar_ayri_durumlar_data()
    {
        QTest::addColumn<int>("ariza");
        QTest::addColumn<int>("durum");
        QTest::newRow("404") << int(Ariza::Yok404) << int(Durum::SunucuEski);
        QTest::newRow("429") << int(Ariza::Cok429) << int(Durum::CokIstek);
        QTest::newRow("500") << int(Ariza::Bozuk500) << int(Durum::Ulasilamiyor);
        QTest::newRow("kopuk") << int(Ariza::Kopuk) << int(Durum::Ulasilamiyor);
        QTest::newRow("yanitsiz") << int(Ariza::Yanitsiz) << int(Durum::Ulasilamiyor);
    }
    // Hata sürerken veri önce durur, süre dolunca gizlenir; sunucu dönünce yeniden çekilmeden gelir.
    void hatalar_ayri_durumlar()
    {
        QFETCH(int, ariza);
        QFETCH(int, durum);
        s_->kayit(A, u"kitaplarim"_s, GRUP_KITABI, eklenenBelgesi(u"Uydurma Kitap"_s));
        s_->paylas(GRUP_KITABI, true);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->sec(A, true);
        QTRY_COMPARE(notlar(A), 1);
        QTRY_COMPARE(v_->grupKitaplari().size(), 1);
        v_->bolumleriIste(KITAP, {0});
        QTRY_VERIFY(v_->bolumIsaretleri(A, KITAP, 0));
        const KisiOzetiP once = v_->ozet(A);
        const int cekme = s_->istekSayisi("kayitlar");

        s_->ariza(Ariza(ariza), "okurlar");
        QTRY_COMPARE(int(v_->durum()), durum);
        QVERIFY(!v_->durumMetni().isEmpty());
        QVERIFY(!v_->gizli());
        QCOMPARE(v_->ozet(A), once);
        QTRY_VERIFY(v_->gizli());
        QVERIFY(!v_->ozet(A));
        QVERIFY(v_->gorunenler().isEmpty());
        QVERIFY(!v_->bolumIsaretleri(A, KITAP, 0));
        QVERIFY(!v_->liste(A));
        QVERIFY(v_->grupKitaplari().isEmpty());
        QCOMPARE(v_->istatistik(A, KITAP), KitapIstatistigi{});
        QCOMPARE(v_->kisiler()->sayi(), 2);

        s_->ariza(Ariza::Yok);
        v_->yenidenDene();
        QTRY_VERIFY(!v_->gizli());
        QCOMPARE(v_->durum(), Durum::Bagli);
        QCOMPARE(v_->ozet(A), once);
        QCOMPARE(v_->grupKitaplari().size(), 1);
        QTRY_VERIFY(v_->bolumIsaretleri(A, KITAP, 0));
        QCOMPARE(s_->istekSayisi("kayitlar"), cekme);
    }

    // Sunucu hata bile vermiyor (istek asılı): veri yine süresinde gizlenir.
    void asili_istek_gizlemeyi_geciktirmez()
    {
        SunumSureleri uzun = SURELER;
        uzun.zamanAsimiMs = 60'000;
        v_ = std::make_unique<SunumVerisi>(kulliyat_, paketKoku(), uzun, PAKET);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->sec(A, true);
        QTRY_COMPARE(notlar(A), 1);
        s_->ariza(Ariza::Yanitsiz);
        QTRY_VERIFY(v_->gizli());
        QVERIFY(!v_->ozet(A));
        QCOMPARE(v_->durum(), Durum::Ulasilamiyor);
        QElapsedTimer kapanis;
        kapanis.start();
        v_.reset();   // asılı istek kapanışı bekletmez
        QVERIFY(kapanis.elapsed() < 2000);
    }

    // Ulaşılamazken izni kalkan, sunucu dönünce bir an bile görünmez.
    void gizliyken_izni_kalkan_donunce_gorunmez()
    {
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->hepsiniSec(true);
        QTRY_VERIFY(notlar(A) == 1 && notlar(B) == 1);
        s_->ariza(Ariza::Kopuk);
        QTRY_VERIFY(v_->gizli());
        s_->cikar(A);
        bool gorundu = false;
        connect(v_.get(), &SunumVerisi::gorunenlerDegisti, this, [&] {
            for (const auto& g : v_->gorunenler())
                gorundu = gorundu || g.id == A;
        });
        s_->ariza(Ariza::Yok);
        QTRY_COMPARE(notlar(B), 1);
        QVERIFY(!gorundu);
        QVERIFY(!v_->ozet(A));
    }

    // Uzun ilk çekme sürerken de liste yoklanır: izni kalkan, sayfaları bitmeden düşer.
    void uzun_cekmede_liste_one_gecer()
    {
        QList<std::tuple<QString, QString, QJsonObject>> l;
        for (int i = 0; i < 6000; ++i)
            l.append({u"not"_s, u"u%1"_s.arg(i), notBelgesi(KITAP, *bolum_, u"zeytin"_s, u"x"_s, u"@highlight-slot:1:40"_s)});
        s_->kayitlar(A, l);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->sec(A, true);
        QTRY_VERIFY(s_->istekSayisi("kayitlar") > 5);
        s_->cikar(A);
        QTRY_COMPARE(v_->kisiler()->sayi(), 1);
        QVERIFY(s_->istekSayisi("kayitlar") < 600);
        QVERIFY(!v_->ozet(A));
    }

    void durdurunca_hicbir_sey_kalmaz()
    {
        kendiAdiylaKitap();
        s_->okur(C, u"Ali"_s);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 3);
        QCOMPARE(v_->kisiler()->etiket(C), u"@Ali (2)"_s);
        v_->sec(A, true);
        QTRY_COMPARE(v_->grupKitaplari().value(0).durum, PaylasilanKitap::Durum::Hazir);
        std::weak_ptr<const KisiOzeti> o = v_->ozet(A);
        v_->durdur();
        QCOMPARE(v_->durum(), Durum::Kapali);
        QCOMPARE(v_->kisiler()->sayi(), 0);
        QVERIFY(v_->grupKitaplari().isEmpty());
        QTRY_VERIFY(o.expired());
        QTRY_VERIFY(!QFileInfo::exists(paketKoku()));
        const int istek = int(s_->http().istekler().size());
        QTest::qWait(200);
        QCOMPARE(int(s_->http().istekler().size()), istek);
        QCOMPARE(kulliyattakiAd(), u"ornek"_s);

        // Yeniden bağlanınca öncekilerin adından iz yok: artık tek Ali olan ek almaz.
        s_->cikar(A);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        QCOMPARE(v_->kisiler()->etiket(C), u"@Ali"_s);
        // Program kapanırken de (külliyat bu nesneden uzun yaşar).
        s_->kayit(C, u"kitaplarim"_s, GRUP_KITABI, eklenenBelgesi(u"Dedemin Defteri"_s));
        v_->sec(C, true);
        QTRY_COMPARE(v_->grupKitaplari().value(0).durum, PaylasilanKitap::Durum::Hazir);
        v_.reset();
        QCOMPARE(kulliyattakiAd(), u"ornek"_s);
    }

    void paylasilan_kitap_iner_kalkinca_silinir()
    {
        const QString paylasilmayan = u"u-0123456789abcdef0123456789abcdef"_s;
        s_->kayit(A, u"kitaplarim"_s, GRUP_KITABI, eklenenBelgesi(u"Uydurma Kitap"_s));
        s_->kayit(A, u"kitaplarim"_s, paylasilmayan, eklenenBelgesi(u"Dedemin Defteri"_s));
        s_->paylas(GRUP_KITABI, true);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        QSignalSpy paket(v_.get(), &SunumVerisi::kitapPaketiDegisti);
        v_->sec(A, true);
        QTRY_COMPARE(v_->grupKitaplari().value(0).durum, PaylasilanKitap::Durum::Hazir);
        QCOMPARE(v_->grupKitaplari().size(), 1);   // paylaşılmayan rafa girmez
        QCOMPARE(paket.size(), 1);
        const auto k = kulliyat_->kitap(GRUP_KITABI);
        QVERIFY(k);
        QCOMPARE(k->baslik, u"Uydurma Kitap"_s);
        const Bolum b = kulliyat_->bolum(*k, 0);
        QVERIFY(!b.metin.isEmpty());
        // Paylaşılmayan kitabın hiçbir dosyası istenmez.
        QTRY_VERIFY(s_->istekSayisi(paylasilmayan.toLatin1() + "/paket") >= 2);
        QCOMPARE(s_->istekSayisi(paylasilmayan.toLatin1() + "/dosya"), 0);
        // Yeniden sorulunca aynı paket yeniden inmez.
        const int dosya = s_->istekSayisi("/dosya/");
        QTRY_VERIFY(s_->istekSayisi(GRUP_KITABI.toLatin1() + "/paket") >= 4);
        QCOMPARE(s_->istekSayisi("/dosya/"), dosya);

        // Kişinin o kitaptaki notu da yerini bulur.
        const QString soz = b.metin.trimmed().section(u' ', 0, 1);
        s_->kayit(A, u"not"_s, u"g1"_s, notBelgesi(GRUP_KITABI, b, soz, u"grupta"_s, u"@highlight-slot:2:40"_s));
        v_->bolumleriIste(GRUP_KITABI, {0});
        QTRY_VERIFY(v_->bolumIsaretleri(A, GRUP_KITABI, 0) && v_->bolumIsaretleri(A, GRUP_KITABI, 0)->isaretler.size() == 1);

        // Paylaşım kalkınca kopya silinir, kitap raftan düşer.
        s_->paylas(GRUP_KITABI, false);
        QTRY_VERIFY(!QFileInfo::exists(paketKoku() + u'/' + GRUP_KITABI));
        QTRY_VERIFY(v_->grupKitaplari().isEmpty());
        QTRY_COMPARE(paket.size(), 2);
        QVERIFY(!kulliyat_->kitap(GRUP_KITABI));
        QTRY_VERIFY(v_->bolumIsaretleri(A, GRUP_KITABI, 0) && v_->bolumIsaretleri(A, GRUP_KITABI, 0)->isaretler.isEmpty());
        QCOMPARE(notSatirlari(*v_->ozet(A), GRUP_KITABI).value(0).metin, u"grupta"_s);   // notu listede kalır

        // Yeniden paylaşılınca döner; kitabı bilen tek kişinin izni kalkınca yine silinir.
        s_->paylas(GRUP_KITABI, true);
        QTRY_VERIFY(QFileInfo::exists(paketKoku() + u'/' + GRUP_KITABI + u"/book.json"_s));
        s_->cikar(A);
        QTRY_VERIFY(!QFileInfo::exists(paketKoku()));
        QVERIFY(v_->grupKitaplari().isEmpty());
    }

    // Tanınmayan dolu bir klasör kök diye verilse de silinmez, oraya yazılmaz.
    void isaretsiz_klasore_dokunulmaz()
    {
        v_.reset();
        QVERIFY(QDir().mkpath(paketKoku() + u"/u-deneme"_s));
        QFile f(paketKoku() + u"/u-deneme/book.json"_s);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("okurun") == 6);
        f.close();
        s_->kayit(A, u"kitaplarim"_s, GRUP_KITABI, eklenenBelgesi(u"Uydurma Kitap"_s));
        s_->paylas(GRUP_KITABI, true);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"klasörü tanınmıyor"_s));
        v_ = std::make_unique<SunumVerisi>(kulliyat_, paketKoku(), SURELER, PAKET);
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 2);
        v_->sec(A, true);
        QTRY_COMPARE(v_->grupKitaplari().value(0).durum, PaylasilanKitap::Durum::Hata);
        v_.reset();
        QCOMPARE(QDir(paketKoku()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{u"u-deneme"_s});
        QVERIFY(QFile::exists(paketKoku() + u"/u-deneme/book.json"_s));
        QVERIFY(QDir(paketKoku()).removeRecursively());
        // Çöken bir koşudan kalan (işaretli) klasör ise açılışta süpürülür.
        QVERIFY(QDir().mkpath(paketKoku() + u"/u-artik"_s));
        QFile i(paketKoku() + u'/' + GrupPaketleri::ISARET);
        QVERIFY(i.open(QIODevice::WriteOnly));
        i.close();
        v_ = std::make_unique<SunumVerisi>(kulliyat_, paketKoku(), SURELER, PAKET);
        QTRY_VERIFY(!QFileInfo::exists(paketKoku()));
    }

    void bozuk_satirlar_atlanir()
    {
        s_->okur(u"../../v1/admin"_s, u"Kötü"_s);
        s_->okur(C, u"  Çok\n satırlı   ad  "_s);
        s_->kayit(C, u"not"_s, u"n"_s, {{u"note"_s, u"kitapsız"_s}});
        s_->kayit(C, u"sozcuk_bakis"_s, u"b"_s, {{u"sozcuk"_s, u"ayraçsız"_s}});
        s_->kayit(C, u"bilinmeyen"_s, u"x"_s, {{u"a"_s, 1}});
        s_->kayit(C, u"okuma_kaydi"_s, u"bozuk"_s, {{u"duration"_s, u"çok"_s}});
        ac();
        QTRY_COMPARE(v_->kisiler()->sayi(), 3);
        QCOMPARE(v_->kisiler()->etiket(C), u"@Çok satırlı ad"_s);
        v_->sec(C, true);
        QTRY_VERIFY(v_->ozet(C));
        QVERIFY(v_->ozet(C)->kitaplar.isEmpty());
    }
};

QTEST_MAIN(TstSunumVeri)
#include "tst_sunum_veri.moc"
