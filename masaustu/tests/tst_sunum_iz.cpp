// Okur Sunum'un kâğıdı: dizilmiş sayfada kişilerin izleri (dolgu, çizgi, etiket) ve kitabın tamamında yerlerin taranması.

#include "arayuz/CizimDugumleri.h"
#include "arayuz/Tema.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "sunum/KisiPaleti.h"
#include "sunum/KitapTarayici.h"
#include "sunum/SayfaIzleri.h"
#include "yardimci/SahteSunum.h"

#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

using namespace kelam;
using namespace kelam::sunum;
using namespace kelam::sinama;
using Tur = KisiIsareti::Tur;

namespace {
const QString KITAP = u"herkul:pirlanta:deneme"_s;
const QString SOZCUK = u"zeytin|"_s;
} // namespace

class TstSunumIz : public QObject {
    Q_OBJECT

    QTemporaryDir kok_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    std::unique_ptr<Bolum> bolum_;
    QList<EkranSayfasi> sayfalar_;

    KisiIsareti isaret(const QString& soz, Tur tur = Tur::Vurgu, int ofset = 0) const
    {
        KisiIsareti i;
        i.tur = tur;
        i.bas = int(bolum_->metin.indexOf(soz, ofset));
        i.son = i.bas + int(soz.size());
        i.anahtar = u"%1-%2"_s.arg(int(tur)).arg(i.bas);
        if (tur == Tur::Not)
            i.bas = i.son;
        else if (tur == Tur::BolumNotu)
            i.bas = i.son = 0;
        return i;
    }
    static KisiYerleri kisi(int n, const QList<KisiIsareti>& l)
    {
        auto b = std::make_shared<KisiBolumu>();
        b->isaretler = l;
        return {okurKimligi(n), u"@Kişi %1"_s.arg(n), n - 1, b};
    }

private slots:
    void initTestCase()
    {
        QVERIFY(YaziTipleri::yukle());
        QVERIFY(kulliyatYaz(kok_.path(), u"deneme"_s, 3, 2, [](int m, int s) {
            return u"Makale %1 sayfa %2: bahçedeki zeytin ağacı rüzgârla sallanırken çocuklar gölgede oturup eski bir masal "
                   "dinliyordu. Masalın içinde bir kuyu, kuyunun başında suyu hiç eksilmeyen bir testi vardı. Testiden içen, "
                   "unuttuğu bir iyiliği hatırlarmış; hatırladıkça da içine ince bir ferahlık yayılırmış."_s.arg(m).arg(s);
        }));
        kulliyat_ = std::make_shared<const Kulliyat>(kok_.path());
        bolum_ = std::make_unique<Bolum>(kulliyat_->bolum(*kulliyat_->kitap(KITAP), 0));
        DizgiAyarlari a;
        a.yazi = GovdeYazisi::Lora;
        a.kaydirmali = true;
        a.kutu = QSizeF(660, 600);
        sayfalar_ = Dizgici(a).diz(*bolum_, Bicim::Pirlanta);
        QCOMPARE(sayfalar_.size(), 2);
    }

    void turler_ve_yerleri()
    {
        const EkranSayfasi& s = sayfalar_[0];
        const SayfaIzleri y = sayfaIzleri(s, {kisi(1, {isaret({}, Tur::BolumNotu), isaret(u"zeytin ağacı"_s), isaret(u"rüzgârla"_s, Tur::Kelime),
                                                       isaret(u"eski bir masal dinliyordu. Masalın içinde bir kuyu"_s, Tur::AltiCizili),
                                                       isaret(u"testi vardı."_s, Tur::Not)})});
        QCOMPARE(y.izler.size(), 5);
        QVERIFY(y.izler[0].kutular.isEmpty() && y.izler[0].cizgiler.isEmpty());
        const SayfaIzi& vurgu = y.izler[1];
        QCOMPARE(vurgu.kutular.size(), 1);
        QCOMPARE(vurgu.cizgiler.size(), 1);
        // Dolgu yazıyı sarar, çizgi dolgunun altındadır; ikisi de satırın kutusundan taşmaz.
        const QRectF ham = s.araliginDikdortgenleri(vurgu.isaret.bas, vurgu.isaret.son).constFirst();
        QVERIFY(vurgu.kutular[0].top() >= ham.top() && vurgu.kutular[0].bottom() <= vurgu.cizgiler[0].y1());
        QVERIFY(vurgu.kutular[0].height() >= 20);
        QVERIFY(vurgu.cizgiler[0].y1() + CIZGI_KALINLIGI <= ham.bottom() + 1);
        QVERIFY(!y.izler[3].dolgulu());
        QVERIFY(y.izler[3].cizgiler.size() >= 1);
        // "Not al": son harfin ardında ince imleç.
        const int son = y.izler[4].isaret.bas;
        QCOMPARE(y.izler[4].kutular.size(), 1);
        QCOMPARE(y.izler[4].kutular[0].width(), IMLEC_ENI);
        QVERIFY(y.izler[4].kutular[0].left() >= s.araliginDikdortgenleri(son - 1, son).constFirst().right());
        // Öbür basılı sayfada bu bölümün izleri yoktur.
        QVERIFY(sayfaIzleri(sayfalar_[1], {kisi(1, {isaret(u"zeytin ağacı"_s), isaret({}, Tur::BolumNotu)})}).izler.isEmpty());
    }

    void sayfaya_tasan_vurgu_iki_sayfada_da_gorunur()
    {
        KisiIsareti i = isaret(u"ferahlık"_s);
        i.son = int(bolum_->metin.indexOf(u"bahçedeki"_s, i.bas));
        const SayfaIzleri ilk = sayfaIzleri(sayfalar_[0], {kisi(1, {i})}), ikinci = sayfaIzleri(sayfalar_[1], {kisi(1, {i})});
        QCOMPARE(ilk.izler.size(), 1);
        QCOMPARE(ikinci.izler.size(), 1);
        QCOMPARE(ikinci.etiketler.size(), 1);   // devamında da etiketi var
    }

    void etiketler_satir_basina_once_notlar()
    {
        const SayfaIzleri y = sayfaIzleri(sayfalar_[0], {kisi(1, {isaret(u"bahçedeki"_s, Tur::Kelime), isaret(u"kuyunun"_s, Tur::Kelime)}),
                                                         kisi(2, {isaret(u"zeytin ağacı"_s)}), kisi(3, {isaret(u"zeytin"_s, Tur::Kelime)})});
        QCOMPARE(y.etiketler.size(), 2);
        const SatirEtiketi& ilk = y.etiketler[0];
        QCOMPARE(ilk.izler.size(), 3);
        QCOMPARE(y.izler[ilk.izler[0]].etiket, u"@Kişi 2"_s);   // notu olan önce
        QCOMPARE(y.izler[ilk.izler[1]].etiket, u"@Kişi 1"_s);
        QCOMPARE(ilk.kisiSayisi, 3);
        QVERIFY(ilk.notlu);
        QCOMPARE(y.etiketler[1].kisiSayisi, 1);
        QVERIFY(!y.etiketler[1].notlu);
        QVERIFY(ilk.alt <= y.etiketler[1].ust);
        // Etiketler satır kutularındadır, üst üste gelmez.
        for (const SatirEtiketi& e : y.etiketler)
            QVERIFY(e.alt - e.ust >= 20);
    }

    void cizgiler_seritlere_iner()
    {
        const SayfaIzleri y = sayfaIzleri(sayfalar_[0], {kisi(1, {isaret(u"zeytin ağacı"_s)}), kisi(2, {isaret(u"zeytin"_s, Tur::Kelime)}),
                                                         kisi(3, {isaret(u"ağacı rüzgârla"_s)}), kisi(1, {isaret(u"çocuklar"_s)})});
        const auto ust = [&](int i) { return y.izler[i].cizgiler.constFirst().y1(); };
        QSet<qreal> ayri{ust(0), ust(1)};
        QCOMPARE(ayri.size(), 2);
        QVERIFY(ust(2) != ust(0));
        QCOMPARE(ust(3), ust(0));   // binişmeyen ilk şeritte kalır
        QVERIFY(std::abs(ust(1) - ust(0)) >= CIZGI_KALINLIGI + 1);
    }

    // Şeritten çok çizgi binişince de kimsenin çizgisi örtülmez: aynı şeridi paylaşanların parçaları ayrı ayrıdır.
    void kalabalikta_her_cizgi_gorunur_data()
    {
        QTest::addColumn<QString>("soz");
        QTest::addColumn<int>("kisiler");
        QTest::addColumn<int>("duzSikligi");   // her kaçıncı kişinin çizgisi düz (0: hepsi kesik)
        QTest::newRow("dort bakan") << u"testi"_s << 4 << 0;
        QTest::newRow("dokuz bakan") << u"testi"_s << 9 << 0;
        QTest::newRow("kisa kelime") << u"bir"_s << 6 << 0;
        QTest::newRow("dort duz") << u"zeytin ağacı"_s << 4 << 1;
        QTest::newRow("dokuz duz") << u"zeytin"_s << 9 << 1;
        QTest::newRow("karisik") << u"testi"_s << 9 << 2;
    }
    void kalabalikta_her_cizgi_gorunur()
    {
        QFETCH(QString, soz);
        QFETCH(int, kisiler);
        QFETCH(int, duzSikligi);
        QList<KisiYerleri> l;
        for (int n = 1; n <= kisiler; ++n)
            l << kisi(n, {isaret(soz, duzSikligi && n % duzSikligi == 0 ? Tur::AltiCizili : Tur::Kelime)});
        if (duzSikligi)
            l << kisi(kisiler + 2, {isaret(u"başında suyu hiç"_s)}) << kisi(kisiler + 3, {isaret(u"hiç eksilmeyen"_s)})
              << kisi(kisiler + 4, {isaret(u"kuyunun başında suyu hiç eksilmeyen"_s)});   // uçları başka başka yerde
        l << kisi(kisiler + 1, {isaret(u"suyu hiç eksilmeyen bir testi vardı"_s, Tur::AltiCizili)});   // uzun çizgi, ucu ortak
        const SayfaIzleri y = sayfaIzleri(sayfalar_[0], l);
        QCOMPARE(y.izler.size(), l.size());
        for (qsizetype a = 0; a < y.izler.size(); ++a) {
            qreal en = 0;
            for (const QRectF& r : y.izler[a].parcalar) {
                en += r.width();
                QCOMPARE(r.height(), CIZGI_KALINLIGI);
                bool kendiCizgisinde = false;
                for (const QLineF& c : y.izler[a].cizgiler)
                    kendiCizgisinde = kendiCizgisinde || (r.top() == c.y1() && r.left() >= c.x1() - 1 && r.right() <= c.x2() + 1);
                QVERIFY(kendiCizgisinde);
            }
            QVERIFY2(en >= 2, qPrintable(y.izler[a].etiket));
            for (qsizetype b = 0; b < a; ++b)
                for (const QRectF& r : y.izler[a].parcalar)
                    for (const QRectF& o : y.izler[b].parcalar)
                        QVERIFY2(r.intersected(o).width() < 0.01, qPrintable(y.izler[a].etiket + u" ve "_s + y.izler[b].etiket));
            // Düz çizgi paylaşılınca da delinmez: her noktasında birinin rengi vardır.
            for (const QLineF& c : y.izler[a].notlu() ? y.izler[a].cizgiler : QList<QLineF>())
                for (qreal x = std::round(c.x1()) + 0.5; x < std::round(c.x2()); ++x)
                    QVERIFY2(std::ranges::any_of(y.izler, [&](const SayfaIzi& i) {
                        return std::ranges::any_of(i.parcalar, [&](const QRectF& r) { return r.top() == c.y1() && r.left() <= x && r.right() >= x; });
                    }), qPrintable(u"%1: %2"_s.arg(y.izler[a].etiket).arg(x - c.x1())));
        }
    }

    // Kaç kişi aynı yeri işaretlerse işaretlesin yazı okunur; dolgular ayrı parçalardır, birbirinin üstüne yığılmaz.
    void ust_uste_binen_dolguda_yazi_okunur()
    {
        QList<KisiYerleri> l;
        for (int n = 1; n <= 9; ++n)
            l << kisi(n, {isaret(n % 2 ? u"zeytin ağacı rüzgârla"_s : u"ağacı"_s, n % 3 ? Tur::Vurgu : Tur::Kelime)});
        const SayfaIzleri y = sayfaIzleri(sayfalar_[0], l);
        for (int tema = 0; tema < 3; ++tema) {
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema);
            const QList<QColor> yazilar{p.govde, p.vurgulu};
            for (const int kat : {1, 2}) {   // 2: seçili iz
                const auto d = dolgular(y, [&](const SayfaIzi& i) {
                    QColor r = kisi_paleti::dolgu(i.yuva, tema);
                    r.setAlphaF(std::min(1.f, r.alphaF() * float(kat)));
                    return r;
                }, p.yuzey, yazilar);
                QVERIFY(d.size() >= 3);
                for (qsizetype a = 0; a < d.size(); ++a) {
                    QVERIFY(d[a].renk.alphaF() > .04f);
                    for (const QColor& yazi : yazilar)
                        QVERIFY2(cizim::karsitlik(yazi, cizim::ustune(d[a].renk, p.yuzey)) >= 4.45,
                                 qPrintable(u"tema %1: %2"_s.arg(tema).arg(cizim::karsitlik(yazi, cizim::ustune(d[a].renk, p.yuzey)))));
                    for (qsizetype b = 0; b < a; ++b)
                        QVERIFY(d[a].kutu.intersected(d[b].kutu).width() < 0.01);
                }
            }
        }
        // Tek kişinin kelimesi kendi renginde ve yuvarlak köşelidir.
        const auto tek = dolgular(sayfaIzleri(sayfalar_[0], {kisi(4, {isaret(u"kuyu"_s, Tur::Kelime)})}),
                                  [](const SayfaIzi& i) { return kisi_paleti::dolgu(i.yuva, 0); }, Qt::white, {Qt::black});
        QCOMPARE(tek.size(), 1);
        QVERIFY(tek[0].yuvarlak);
        QCOMPARE(tek[0].renk.rgb(), kisi_paleti::cizgi(3, 0).rgb());
    }

    // Kitabın tamamı: her izin yeri ve sayfası; bulunamayan yok sayılmaz, listede "bulunamadı" der.
    void kitap_taranir()
    {
        KisiKayitlari k;
        qint64 seq = 0;
        const auto koy = [&](const QString& ns, const QString& key, const QJsonObject& doc) {
            ++seq;
            k.uygula({UzakKayit{ns, key, doc, u"%1-0000-c%2"_s.arg(gunBasi(1) + seq).arg(QString(16, u'a')), false, seq}});
        };
        const Bolum ucuncu = kulliyat_->bolum(*kulliyat_->kitap(KITAP), 2);
        koy(u"not"_s, u"n1"_s, notBelgesi(KITAP, *bolum_, u"zeytin ağacı"_s, u"ilk"_s, u"@highlight-slot:1:40"_s));
        koy(u"not"_s, u"n2"_s, notBelgesi(KITAP, ucuncu, u"ferahlık"_s, u"üç"_s, u"@highlight-slot:1:40"_s));
        koy(u"not"_s, u"kayip"_s, notBelgesi(KITAP, *bolum_, u"metinde olmayan söz"_s, u"eski"_s, u"@highlight-slot:1:40"_s));
        QJsonObject disarida = notBelgesi(KITAP, *bolum_, u"kuyu"_s, u"bölümü yok"_s, u"@highlight-slot:1:40"_s);
        disarida[u"chapterIndex"] = 77;
        koy(u"not"_s, u"disarida"_s, disarida);
        koy(u"sozcuk"_s, SOZCUK, sozcukBelgesi(u"zeytin"_s));
        koy(u"sozcuk_bakis"_s, u"b1"_s, bakisBelgesi(SOZCUK, KITAP, ucuncu, u"zeytin"_s));
        koy(u"not"_s, u"baska"_s, notBelgesi(u"u-0123456789abcdef0123456789abcdef"_s, *bolum_, u"kuyu"_s, u"inmemiş kitap"_s, u"@highlight-slot:1:40"_s));

        KitapTarayici t(kulliyat_);
        QSignalSpy hazir(&t, &KitapTarayici::hazir);
        const KisiOzetiP o = k.ozet();
        QVERIFY(!t.yerler(u"a"_s, o, KITAP));
        QVERIFY(!t.yerler(u"a"_s, o, KITAP));
        QTRY_COMPARE(hazir.size(), 1);
        const KitapYerleriP y = t.yerler(u"a"_s, o, KITAP);
        QVERIFY(y && y->kitapVar);
        QCOMPARE(QSet<QString>(y->yerler.keyBegin(), y->yerler.keyEnd()), (QSet<QString>{u"n1"_s, u"n2"_s, u"b1"_s}));
        QCOMPARE(y->yersizler, (QSet<QString>{u"kayip"_s, u"disarida"_s}));
        QCOMPARE(y->yerler[u"n2"_s].bolum, 2);
        QCOMPARE(y->yerler[u"n2"_s].bas, int(ucuncu.metin.indexOf(u"ferahlık"_s)));
        QCOMPARE(y->yerler[u"n2"_s].sayfa, 5);
        QCOMPARE(y->bolumBasliklari.value(2), u"Makale 3"_s);
        t.yerler(u"a"_s, o, u"u-0123456789abcdef0123456789abcdef"_s);
        QTRY_COMPARE(hazir.size(), 2);
        QVERIFY(!t.yerler(u"a"_s, o, u"u-0123456789abcdef0123456789abcdef"_s)->kitapVar);
        t.at(u"a"_s);
        QVERIFY(!t.yerler(u"a"_s, o, KITAP));
        QVERIFY(!t.yerler(u"a"_s, nullptr, KITAP));
    }
};

QTEST_MAIN(TstSunumIz)
#include "tst_sunum_iz.moc"
