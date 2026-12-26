// Defter'deki kitap metninin HTML'i (Anytype Aşama 1 Task 8): gerçek külliyat. Harfler sırayla ve eksiksiz, Arapça kendi
// yazısıyla, anlamlı kelimeler ve dipnotlar bağlantı, vurgular zemin rengiyle; parçalar aralığı eksiksiz böler.

#include "arayuz/BolumHtml.h"
#include "arayuz/Tema.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/Varlik.h"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QtTest>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

Bolum bolumAl(const QString& kitap, int bolum) { return kulliyat().bolum(*kulliyat().kitap(kitap), bolum); }

BolumHtml::Ayar ayar(Bicim b = Bicim::Risale)
{
    BolumHtml::Ayar a;
    a.bicim = b;
    a.punto = 16;
    a.govdeAilesi = u"Lora"_s;
    a.arayuzAilesi = YaziTipleri::arayuzAilesi();
    a.zemin = Qt::white;
    a.murekkep = QColor(0x12, 0x1c, 0x3a);
    a.govde = QColor(0x22, 0x2b, 0x45);
    a.vurgu = QColor(0x2f, 0x5b, 0xd0);
    a.vurgulu = QColor(0xa0, 0x20, 0x20);
    return a;
}

QString sikisik(QString s)
{
    s.removeIf([](QChar c) { return c.isSpace(); });
    return s;
}

// HTML'in gösterdiği yazı, boşluksuz.
QString yazisi(const QString& html)
{
    QTextDocument d;
    d.setHtml(html);
    return sikisik(d.toRawText());
}

// WCAG karşıtlık oranı (tst_sayfa_cizimi'deki gibi, bağımsız).
double kontrast(const QColor& a, const QColor& b)
{
    const auto parlaklik = [](const QColor& c) {
        const auto d = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * d(c.redF()) + 0.7152 * d(c.greenF()) + 0.0722 * d(c.blueF());
    };
    const double x = parlaklik(a), y = parlaklik(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

int renkFarki(const QColor& a, const QColor& b)
{
    return std::max({qAbs(a.red() - b.red()), qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue())});
}

// Bölüm ofsetindeki harfin zemin rengi (boşluk olmayan); zemin yoksa geçersiz.
QColor zeminRengi(const QString& html, const Bolum& b, int ofset)
{
    QTextDocument d;
    d.setHtml(html);
    int harf = 0;
    for (int i = 0; i < ofset; ++i)
        harf += !b.metin[i].isSpace();
    for (QTextBlock t = d.begin(); t.isValid(); t = t.next())
        for (auto i = t.begin(); !i.atEnd(); ++i) {
            const QString yazi = i.fragment().text();
            for (const QChar c : yazi) {
                if (c.isSpace())
                    continue;
                if (harf-- == 0) {
                    const QBrush f = i.fragment().charFormat().background();
                    return f.style() == Qt::NoBrush ? QColor() : f.color();
                }
            }
        }
    return {};
}

} // namespace

class TstBolumHtml : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(YaziTipleri::yukle()); }

    void test_harfler_sirayla_data()
    {
        QTest::addColumn<QString>("kitap");
        QTest::addColumn<int>("bolum");
        QTest::newRow("Sözler 1") << u"herkul:risale:sozler"_s << 1;
        QTest::newRow("Sözler 22") << u"herkul:risale:sozler"_s << 22;
        QTest::newRow("Mektubat 5") << u"herkul:risale:mektubat"_s << 5;
        // Pırlanta'nın ilk kitabının ikinci bölümü (dipnotlu, blok Arapçalı).
        for (const KitapBilgisi& k : kulliyat().kitaplar())
            if (k.bicim == Bicim::Pirlanta) {
                QTest::newRow("Pırlanta") << k.kimlik << 1;
                break;
            }
    }
    void test_harfler_sirayla()
    {
        QFETCH(QString, kitap);
        QFETCH(int, bolum);
        const Bolum b = bolumAl(kitap, bolum);
        const int n = int(b.metin.size());
        QVERIFY(n > 500);
        const BolumHtml::Ayar a = ayar(kulliyat().kitap(kitap)->bicim);
        QCOMPARE(yazisi(BolumHtml::uret(b, 0, n, {}, a)), sikisik(b.metin));
        // Blok ortasından kesilen aralık (not bölümü cümlede böler).
        QCOMPARE(yazisi(BolumHtml::uret(b, n / 3, 2 * n / 3, {}, a)), sikisik(b.metin.mid(n / 3, 2 * n / 3 - n / 3)));
        // Parçalar: bitişik, aralığı eksiksiz kapsar, yazıları art arda aynı.
        const auto l = BolumHtml::parcalar(b, n / 3, n, 6);
        QVERIFY(l.size() > 1);
        QCOMPARE(l.first().first, n / 3);
        QCOMPARE(l.last().second, n);
        QString hepsi;
        for (int i = 0; i < l.size(); ++i) {
            if (i > 0)
                QCOMPARE(l[i].first, l[i - 1].second);
            hepsi += yazisi(BolumHtml::uret(b, l[i].first, l[i].second, {}, a));
        }
        QCOMPARE(hepsi, sikisik(b.metin.mid(n / 3)));
    }

    void test_arapca_kendi_yazisiyla()
    {
        const Bolum b = bolumAl(u"herkul:risale:sozler"_s, 1);
        QTextDocument d;
        d.setHtml(BolumHtml::uret(b, 0, int(b.metin.size()), {}, ayar()));
        int arapca = 0;
        for (QTextBlock t = d.begin(); t.isValid(); t = t.next())
            for (auto i = t.begin(); !i.atEnd(); ++i) {
                const QTextCharFormat f = i.fragment().charFormat();
                const QString y = i.fragment().text();
                const bool ar = std::any_of(y.cbegin(), y.cend(), [](QChar c) { return c.script() == QChar::Script_Arabic; });
                QCOMPARE(f.fontFamilies().toStringList().value(0) == YaziTipleri::arapcaAilesi(), ar);
                if (!ar)
                    continue;
                ++arapca;
                QVERIFY(f.font().pixelSize() >= 20);   // 1.3 × punto
                QCOMPARE(f.foreground().color(), ayar().vurgulu);
            }
        QVERIFY(arapca > 0);
    }

    void test_kelime_ve_dipnot_baglantilari()
    {
        const Bolum b = bolumAl(u"herkul:risale:sozler"_s, 1);
        QStringList beklenen;
        for (const Sayfa& s : b.sayfalar)
            for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
                for (const Blok& k : *l)
                    for (const Parca& p : k.parcalar) {
                        if (p.tur == ParcaTuru::DipnotIsareti && !p.numara)
                            beklenen << u"dipnot:%1"_s.arg(p.bas);
                        else if (!p.anlam.isEmpty())
                            beklenen << u"kelime:"_s + katliAnahtar(p.metin);
                    }
        QVERIFY(beklenen.size() > 5);
        QVERIFY(beklenen.filter(u"dipnot:"_s).size() > 0);
        QTextDocument d;
        d.setHtml(BolumHtml::uret(b, 0, int(b.metin.size()), {}, ayar()));
        QStringList bulunan;
        for (QTextBlock t = d.begin(); t.isValid(); t = t.next())
            for (auto i = t.begin(); !i.atEnd(); ++i) {
                const QTextCharFormat f = i.fragment().charFormat();
                if (!f.isAnchor())
                    continue;
                if (bulunan.isEmpty() || bulunan.last() != f.anchorHref())
                    bulunan << f.anchorHref();
                if (f.anchorHref().startsWith(u"dipnot:"_s)) {
                    QCOMPARE(f.verticalAlignment(), QTextCharFormat::AlignSuperScript);
                    // Ayraçlar görünmez, rakam vurgu renginde.
                    const bool ayrac = i.fragment().text().contains(u'[') || i.fragment().text().contains(u']');
                    QCOMPARE(f.foreground().color().alpha() == 0, ayrac);
                }
            }
        // Art arda aynı kelime tek sayılır (iki listede de).
        beklenen.erase(std::unique(beklenen.begin(), beklenen.end()), beklenen.end());
        QCOMPARE(bulunan, beklenen);
    }

    // Birleşme (okuma-duzeni → anytype): Defter'deki hapın rakamı sayfadakiyle aynı kuralla (hapMetni): Risale ve Word
    // "[1]", Calibre "[8]", InDesign "1", KT19 → yalnız rakam görünür; geri kalanı görünmez yer tutar (harfler sayılır).
    // Yazısı boş kalan işaret hap olmaz (sayfada da çizilmez; boş hap kutusu kalırdı).
    void test_hap_yazisi_sayfadakiyle_ayni_data()
    {
        QTest::addColumn<QString>("kitap");
        QTest::addColumn<int>("bolum");
        QTest::newRow("Sözler 1") << u"herkul:risale:sozler"_s << 1;
        QTest::newRow("Word") << u"herkul:pirlanta:bir-icaz-hecelemesi-197"_s << 0;
        QTest::newRow("Calibre") << u"herkul:pirlanta:hitap-cicekleri-192"_s << 1;
        QTest::newRow("InDesign") << u"herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170"_s << 1;
        // Külliyatta yazısı boş tek işaret: Prizma 9, b. 24, ofset 527 (" ", _ftn1).
        QTest::newRow("Prizma 9 boş işaret") << u"herkul:pirlanta:prizma9-kendi-ruhumuzu-ararken-155"_s << 23;
    }
    void test_hap_yazisi_sayfadakiyle_ayni()
    {
        QFETCH(QString, kitap);
        QFETCH(int, bolum);
        const Bolum b = bolumAl(kitap, bolum);
        QHash<int, QString> beklenen;   // işaretin başı → haptaki yazı
        for (const Sayfa& s : b.sayfalar)
            for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
                for (const Blok& k : *l)
                    for (const Parca& p : k.parcalar)
                        if (p.tur == ParcaTuru::DipnotIsareti && !p.numara && !hapMetni(p.metin).isEmpty())
                            beklenen.insert(p.bas, hapMetni(p.metin));
        QVERIFY2(!beklenen.isEmpty(), "bölümde hap yok");
        QTextDocument d;
        d.setHtml(BolumHtml::uret(b, 0, int(b.metin.size()), {}, ayar(kulliyat().kitap(kitap)->bicim)));
        QHash<int, QString> gorunen;
        for (QTextBlock t = d.begin(); t.isValid(); t = t.next())
            for (auto i = t.begin(); !i.atEnd(); ++i) {
                const QTextCharFormat f = i.fragment().charFormat();
                if (!f.isAnchor() || !f.anchorHref().startsWith(u"dipnot:"_s))
                    continue;
                QString& g = gorunen[f.anchorHref().mid(7).toInt()];
                if (f.foreground().color().alpha() > 0)
                    g += i.fragment().text();
            }
        QCOMPARE(gorunen.size(), beklenen.size());
        for (auto i = beklenen.cbegin(); i != beklenen.cend(); ++i)
            QVERIFY2(gorunen.value(i.key()) == i.value(),
                     qPrintable(u"%1: '%2' ≠ '%3' (%4)"_s.arg(i.key()).arg(gorunen.value(i.key()), i.value(),
                                                             b.metin.mid(i.key(), 8))));
    }

    void test_vurgu_zemini()
    {
        const Bolum b = bolumAl(u"herkul:risale:sozler"_s, 1);
        const int bas = 300, son = 360;
        anytype::VurguAraligi v;
        v.bas = bas;
        v.son = son;
        v.renk = u"#FFE066"_s;
        QTextDocument d;
        d.setHtml(BolumHtml::uret(b, 0, int(b.metin.size()), {v}, ayar()));
        QString boyali;
        for (QTextBlock t = d.begin(); t.isValid(); t = t.next())
            for (auto i = t.begin(); !i.atEnd(); ++i)
                if (i.fragment().charFormat().background().style() != Qt::NoBrush)
                    boyali += i.fragment().text();
        QCOMPARE(sikisik(boyali), sikisik(b.metin.mid(bas, son - bas)));
    }

    // Birleşme (okuma-duzeni O17/e1f7c6c → Defter): vurgunun zemini her okuma temasında gövdeyi ve kırmızı yazıyı en az
    // 4.5 karşıtlıkta bırakır (eski opak #DDC07E koyuda da), kâğıttan seçilir.
    void test_vurgu_zemini_okunur_data()
    {
        QTest::addColumn<int>("tema");
        QTest::newRow("aydınlık") << 0;
        QTest::newRow("sepya") << 1;
        QTest::newRow("karanlık") << 2;
    }
    void test_vurgu_zemini_okunur()
    {
        QFETCH(int, tema);
        const Bolum b = bolumAl(u"herkul:risale:sozler"_s, 1);
        const OkuyucuPaleti p = OkuyucuPaleti::al(tema, true);
        BolumHtml::Ayar a = ayar();
        a.zemin = p.yuzey;
        a.govde = p.govde;
        a.vurgulu = p.vurgulu;
        a.murekkep = p.murekkep;
        a.vurgu = p.vurgu;
        a.koyu = tema == 2;
        QStringList renkler{u"#DDC07E"_s};
        for (int yuva = 0; yuva < 6; ++yuva)
            renkler << renkBasvurusu(yuva, TUR_VURGU);
        for (const QString& renk : renkler) {
            anytype::VurguAraligi v;
            v.bas = 300;
            v.son = 360;
            v.renk = renk;
            const QColor z = zeminRengi(BolumHtml::uret(b, 0, int(b.metin.size()), {v}, a), b, 320);
            QVERIFY2(z.isValid(), qPrintable(renk));
            for (const QColor& yazi : {p.govde, p.vurgulu})
                QVERIFY2(kontrast(z, yazi) >= 4.5, qPrintable(u"%1: yazı %2 / zemin %3: %4"_s.arg(renk, yazi.name(), z.name())
                                                                  .arg(kontrast(z, yazi))));
            QVERIFY2(kontrast(z, p.yuzey) >= 1.1, qPrintable(u"%1: zemin %2 kâğıttan seçilmiyor"_s.arg(renk, z.name())));
        }
    }

    // Üst üste binen vurgularda en yeni en üstte (sayfadaki gibi; liste yeniden eskiye, IsaretOzeti): eski opak vurgu
    // üstüne sonradan konan %25 vurguyu örtmez; sonradan konan opak vurgu altındakini örter.
    void test_vurgu_zemini_en_yeni_ustte()
    {
        const Bolum b = bolumAl(u"herkul:risale:sozler"_s, 1);
        const auto vurgu = [](int bas, int son, const QString& renk) {
            anytype::VurguAraligi v;
            v.bas = bas;
            v.son = son;
            v.renk = renk;
            return v;
        };
        const QString opak = u"#DDC07E"_s, mavi = renkBasvurusu(3, TUR_VURGU);
        const auto renkler = [&](const QList<anytype::VurguAraligi>& yenidenEskiye) {   // yalnız opak, ikisi
            const QString h = BolumHtml::uret(b, 0, int(b.metin.size()), yenidenEskiye, ayar());
            return std::pair{zeminRengi(h, b, 290), zeminRengi(h, b, 330)};
        };
        auto [yalniz, ikisi] = renkler({vurgu(320, 360, mavi), vurgu(280, 360, opak)});
        QVERIFY2(renkFarki(yalniz, ikisi) > 8, qPrintable(u"yeni mavi görünmüyor: "_s + yalniz.name() + u' ' + ikisi.name()));
        std::tie(yalniz, ikisi) = renkler({vurgu(280, 360, opak), vurgu(320, 360, mavi)});
        QVERIFY2(renkFarki(yalniz, ikisi) <= 2, qPrintable(u"eski mavi üstte: "_s + yalniz.name() + u' ' + ikisi.name()));
    }

    void test_metin_yeri()
    {
        const Bolum b = bolumAl(u"herkul:risale:sozler"_s, 1);
        const int bas = 120, son = 900;
        int harf = 0;
        for (int i = bas; i < son; ++i) {
            if (b.metin[i].isSpace())
                continue;
            QCOMPARE(BolumHtml::metinYeri(b, bas, son, harf), i);
            ++harf;
        }
        QCOMPARE(BolumHtml::metinYeri(b, bas, son, harf), son);
    }

    // Birleşme (kitap-k5 → anytype): eklenen kitabın (paket v2) tablosunun metni hücrelerdedir, `parcalar`da değil. Defter
    // tablolu bölümde de bütün harfleri sırayla gösterir (hücreler satır satır), hücredeki not işareti hap olur.
    void test_eklenen_kitabin_tablosu()
    {
        const Kulliyat k(Kaynaklar::herkulKoku(), qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        const std::optional<KitapBilgisi> kitap = k.kitap(u"u-e3a00a1b3009423802bf8cd3c5057077"_s);
        QVERIFY(kitap);
        int tablolu = 0;
        for (int i = 0; i < k.bolumler(*kitap).size(); ++i) {
            const Bolum b = k.bolum(*kitap, i);
            bool tablo = false;
            for (const Sayfa& s : b.sayfalar)
                for (const Blok& bl : s.bloklar)
                    tablo = tablo || bl.tablo;
            if (!tablo)
                continue;
            ++tablolu;
            const int n = int(b.metin.size());
            QCOMPARE(yazisi(BolumHtml::uret(b, 0, n, {}, ayar(kitap->bicim))), sikisik(b.metin));
        }
        QVERIFY(tablolu > 0);
    }
};

QTEST_MAIN(TstBolumHtml)
#include "tst_bolum_html.moc"
