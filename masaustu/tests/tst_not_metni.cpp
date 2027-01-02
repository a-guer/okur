// Dipnot penceresinin metni (NotMetni): numara haptaki yazı, not bir kez ve bütün paragraflarıyla, biçim korunur.

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/NotMetni.h"
#include "cekirdek/kulliyat/HtmlBloklari.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/MetinKurucu.h"
#include "yardimci/Varlik.h"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QtTest>

#include <algorithm>
#include <climits>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QColor KIRMIZI(0xB91C1C);

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

// Kitabın basılı sayfasındaki, hedefi verilen işaretin notu.
std::optional<NotMetni> isaretinNotu(const QString& kitap, int sayfaNo, const QString& isaret)
{
    const KitapBilgisi k = *kulliyat().kitap(kitap);
    for (qsizetype i = 0; i < kulliyat().bolumler(k).size(); ++i) {
        const Bolum b = kulliyat().bolum(k, int(i));
        for (qsizetype si = 0; si < b.sayfalar.size(); ++si)
            if (b.sayfalar[si].no == sayfaNo)
                for (const Blok& x : b.sayfalar[si].bloklar)
                    for (const Parca& p : x.parcalar)
                        if (p.tur == ParcaTuru::DipnotIsareti && !p.numara && p.metin.trimmed() == isaret)
                            return notMetni(b, int(si), p.hedef, p.metin);
    }
    return std::nullopt;
}

QString bosluksuz(QString s)
{
    s.removeIf([](QChar c) { return c.isSpace(); });
    return s;
}

struct Kosu {
    QString metin;
    QTextCharFormat bicim;
};
QList<Kosu> kosular(const QTextDocument& d)
{
    QList<Kosu> l;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it)
            l << Kosu{it.fragment().text(), it.fragment().charFormat()};
    return l;
}

} // namespace

class TstNotMetni : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QVERIFY(YaziTipleri::yukle()); }

    void numara_haptaki_yazidir()
    {
        // Risale: işaret "[1]", not metni numarasız. Metnin kendi sayısı ("1- Kimim ben?") silinmez.
        auto n = isaretinNotu(u"herkul:risale:barla-lahikasi"_s, 325, u"[1]"_s);
        QVERIFY(n);
        QCOMPARE(n->numara, u"1"_s);
        QVERIFY2(n->duz.startsWith(u"1- Kimim ben?"_s), qPrintable(n->duz.left(60)));
        // Pırlanta: not numarasıyla başlar; numara bitişik de olabilir ("1İçtihadî").
        n = isaretinNotu(u"herkul:pirlanta:beyan-211"_s, 2, u"1"_s);
        QVERIFY(n);
        QCOMPARE(n->numara, u"1"_s);
        QVERIFY2(n->duz.startsWith(u"İçtihadî"_s), qPrintable(n->duz.left(60)));
        // Paragraf bloğundaki not (numarası bağlantılı parça değil).
        n = isaretinNotu(u"herkul:pirlanta:asrin-getirdigi-tereddutler4-212"_s, 2, u"1"_s);
        QVERIFY(n);
        QVERIFY2(n->duz.startsWith(u"Münâvî"_s), qPrintable(n->duz.left(60)));
    }

    // Görev 9 (O16): InDesign işareti kendi notunu açar. Kırık Testi 13, s. 1'in "2"si; bugünkü çapa kuralı (kimlik
    // önceki bloğa) bir önceki nota götürürdü.
    void indesign_isareti_kendi_notunu_acar()
    {
        const auto n = isaretinNotu(u"herkul:pirlanta:kirik_testi_13_mefkure_yolculugu-169"_s, 1, u"2"_s);
        QVERIFY(n);
        QCOMPARE(n->numara, u"2"_s);
        QCOMPARE(n->duz, u"Âl-i İmrân sûresi, 3/173."_s);
    }

    // Görev 9: Word'ün Notice bloğunda her not kendi çapasından sonrakine dek sürer; blok sonuna dek süren not sonraki
    // Notice'in ilk notundan önceki yazısıyla devam eder (sayfa sonunda bölünmüş not). Pencerede ayraçlı numara atılır.
    void word_notu_kendi_dilimi()
    {
        MetinKurucu m;
        const QList<Blok> s1 = HtmlBloklari(m).ayristir(
            u"<p>Söz<a href=\"#_ftn1\" name=\"_ftnref1\"><sup>[1]</sup></a> ve<a href=\"#_ftn2\" name=\"_ftnref2\"><sup>[2]</sup></a>"
            " son.</p><p class=\"notice\"><a href=\"#_ftnref1\" name=\"_ftn1\">[1]</a> Birinci not.<br></br>"
            "<a href=\"#_ftnref2\" name=\"_ftn2\">[2]</a> İkinci not, ilk</p>"_s);
        const QList<Blok> s2 = HtmlBloklari(m).ayristir(
            u"<p>Sonraki<a href=\"#_ftn3\" name=\"_ftnref3\"><sup>[3]</sup></a> sayfa.</p><p class=\"notice\">yarısı sürer.<br></br>"
            "<a href=\"#_ftnref3\" name=\"_ftn3\">[3]</a> Üçüncü.</p>"_s);
        const Bolum b{0, u"W"_s, {Sayfa{1, s1, {}}, Sayfa{2, s2, {}}}, m.metin()};
        auto n = notMetni(b, 0, u"_ftn1"_s, u"[1]"_s);
        QVERIFY(n);
        QCOMPARE(n->numara, u"1"_s);
        QCOMPARE(n->duz, u"Birinci not."_s);
        n = notMetni(b, 0, u"_ftn2"_s, u"[2]"_s);
        QVERIFY(n);
        QCOMPARE(n->duz, u"İkinci not, ilk yarısı sürer."_s);   // sayfada bölünen not tek paragraf
        n = notMetni(b, 1, u"_ftn3"_s, u"[3]"_s);
        QVERIFY(n);
        QCOMPARE(n->duz, u"Üçüncü."_s);
        QCOMPARE(notunNumarasi(notBul(b, 0, u"_ftn2"_s)), u"2"_s);
        // dipnotMetni (Android'in footnoteText'i): notun ilk dilimi, numarasıyla.
        QCOMPARE(dipnotMetni(b, 0, u"_ftn2"_s), u"[2] İkinci not, ilk"_s);
    }

    // O18 (minor 5 sınamasının bulduğu): sayfa sonunda bölünen Word notunun kalanı çapasız bir Notice paragrafında olabilir
    // (Prizma 9 b. 22 ve 25): o paragrafın tamamı devamdır. Kendi "[n]" numarasıyla başlayan çapasız Notice ayrı nottur.
    void word_capasiz_devam()
    {
        MetinKurucu m;
        const QList<Blok> s1 = HtmlBloklari(m).ayristir(
            u"<p>Söz<a href=\"#_ftn1\" name=\"_ftnref1\"><sup>[1]</sup></a> son.</p><p class=\"notice\">"
            "<a href=\"#_ftnref1\" name=\"_ftn1\">[1]</a> Buhârî,</p>"_s);
        const QList<Blok> s2 = HtmlBloklari(m).ayristir(u"<p>Gövde sürer.</p><p class=\"notice\"> daavât 2; Müslim, zikr 64</p>"_s);
        const QList<Blok> s3 = HtmlBloklari(m).ayristir(u"<p>Son sayfa.</p><p class=\"notice\">[7] Başka not.</p>"_s);
        const Bolum b{0, u"W"_s, {Sayfa{1, s1, {}}, Sayfa{2, s2, {}}, Sayfa{3, s3, {}}}, m.metin()};
        const auto n = notMetni(b, 0, u"_ftn1"_s, u"[1]"_s);
        QVERIFY(n);
        QCOMPARE(n->duz, u"Buhârî, daavât 2; Müslim, zikr 64"_s);
    }

    // Görev 9: notu kitabın başka bölümünde olan işaret (Kırık Testi 14: notlar son bölümde; Hitap Çiçekleri:
    // "Dipnotlar" makalesinde).
    void baska_bolumdeki_not()
    {
        const QString kt14 = u"herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170"_s;
        auto n = isaretinNotu(kt14, 1, u"1"_s);
        QVERIFY(n);
        QCOMPARE(n->numara, u"1"_s);
        QCOMPARE(n->duz, u"Enfâl sûresi, 8/60."_s);
        // footnote-158 kaynakta iki kez geçer: not sayfa sonunda bölünmüş, kalanı sonraki sayfada aynı kimlikli div'de.
        // İkisi tek not olur.
        const KitapBilgisi k = *kulliyat().kitap(kt14);
        const Bolum b = kulliyat().bolum(k, 1);
        QCOMPARE(b.disNotlar.size(), 8);
        const QList<NotDilimi> d = notBul(b, 2, u"footnote-158"_s);
        QCOMPARE(d.size(), 1);   // başka bölümün notu birleşmiş blok olarak gelir (notBloklari)
        QCOMPARE(notunNumarasi(d), u"8"_s);
        n = isaretinNotu(kt14, 3, u"8"_s);
        QVERIFY(n);
        QVERIFY2(n->duz.contains(u"Mektubat s.260 (Yirminci Mektup, Birinci Makam, On Birinci Kelime)."_s), qPrintable(n->duz));
        // Bölünen not tümcenin ortasında sürer: tek paragraf.
        QVERIFY2(n->duz.contains(u"(Otuz İkinci Söz, Üçüncü Mevkıf"_s), qPrintable(n->duz));
        QVERIFY(!n->duz.contains(u'\n'));
        // Hitap Çiçekleri: Calibre işareti "[8]", not "[8.] HACC [22]: 8".
        n = isaretinNotu(u"herkul:pirlanta:hitap-cicekleri-192"_s, 1, u"[8]"_s);
        QVERIFY(n);
        QCOMPARE(n->numara, u"8"_s);
        QVERIFY2(n->duz.startsWith(u"HACC [22]: 8"_s), qPrintable(n->duz));
    }

    // O18 (Görev 9 minor 5): Word'de sayfa sonunda bölünen notun kalanı sonraki Notice bloğunun çapadan önceki yazısıdır.
    // Kural yalnız bu veriye dayandığından devam alan notlar adıyla sabit: yeni bir devam (ya da kaybolan) görülür.
    void word_devamlari_sabit()
    {
        static const QRegularExpression word(u"^_(ftn|edn)\\d+$"_s);
        QStringList devamlar;
        for (const QString& kimlik : {u"herkul:pirlanta:bir-icaz-hecelemesi-197"_s, u"herkul:pirlanta:prizma9-kendi-ruhumuzu-ararken-155"_s}) {
            const KitapBilgisi k = *kulliyat().kitap(kimlik);
            for (int i = 0; i < kulliyat().bolumler(k).size(); ++i) {
                const Bolum b = kulliyat().bolum(k, i);
                QSet<QString> bakilan;
                for (qsizetype si = 0; si < b.sayfalar.size(); ++si)
                    for (const Blok& x : b.sayfalar[si].bloklar)
                        for (const Parca& p : x.parcalar) {
                            if (p.tur != ParcaTuru::DipnotIsareti || !word.match(p.hedef).hasMatch() || bakilan.contains(p.hedef))
                                continue;
                            bakilan << p.hedef;
                            const QList<NotDilimi> d = notBul(b, int(si), p.hedef);
                            if (std::any_of(d.cbegin(), d.cend(), [](const NotDilimi& x) { return x.akis && x.blok->wordNotu; }))
                                devamlar << u"%1 b%2 %3"_s.arg(k.slug).arg(i + 1).arg(p.hedef);
                        }
            }
        }
        // 18 devam: kaynakta çapadan önce yazıyla (ya da hiç çapasız) başlayan Notice paragraflarının hepsi (Prizma 9 b. 14'ün
        // "[1] İbn Hişâm…" paragrafı kendi numarasıyla başlar, devam değildir). Hepsine bakıldı: önceki notun yarım tümcesi.
        QCOMPARE(devamlar, (QStringList{u"bir-icaz-hecelemesi-197 b1 _ftn2"_s,
                                         u"bir-icaz-hecelemesi-197 b1 _ftn27"_s,
                                         u"bir-icaz-hecelemesi-197 b5 _ftn4"_s,
                                         u"bir-icaz-hecelemesi-197 b5 _ftn17"_s,
                                         u"bir-icaz-hecelemesi-197 b6 _ftn17"_s,
                                         u"bir-icaz-hecelemesi-197 b9 _ftn3"_s,
                                         u"bir-icaz-hecelemesi-197 b34 _ftn3"_s,
                                         u"bir-icaz-hecelemesi-197 b36 _ftn6"_s,
                                         u"bir-icaz-hecelemesi-197 b46 _ftn2"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b3 _ftn4"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b5 _ftn16"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b18 _ftn3"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b19 _ftn2"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b22 _ftn3"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b25 _ftn2"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b31 _ftn2"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b46 _edn1"_s,
                                         u"prizma9-kendi-ruhumuzu-ararken-155 b64 _ftn2"_s}));
    }

    // Bütün Pırlanta: her işaretin notu, kaynaktaki dilimlerinin (devam paragrafları dahil) metninden yalnız numara
    // eksiktir. Notu bulunmayan 48 "?" işareti üç kitapta.
    void butun_pirlanta_notlari_eksiksiz()
    {
        int isaret = 0, devamli = 0;
        QMap<QString, int> notsuz;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Pirlanta)
                continue;
            for (qsizetype i = 0; i < kulliyat().bolumler(k).size(); ++i) {
                const Bolum b = kulliyat().bolum(k, int(i));
                for (qsizetype si = 0; si < b.sayfalar.size(); ++si) {
                    for (const Blok& x : b.sayfalar[si].bloklar) {
                        for (const Parca& p : x.parcalar) {
                            // Bağlantının yalnız boşluk olan metin düğümü hap çizilmez (Dizgici), basılmaz.
                            if (p.tur != ParcaTuru::DipnotIsareti || p.numara || hapMetni(p.metin).isEmpty())
                                continue;
                            ++isaret;
                            const auto n = notMetni(b, int(si), p.hedef, p.metin);
                            if (!n) {
                                QCOMPARE(p.metin.trimmed(), u"?"_s);
                                ++notsuz[k.slug];
                                continue;
                            }
                            QString kaynak;
                            const QList<NotDilimi> dilimler = notBul(b, int(si), p.hedef);
                            devamli += dilimler.size() > 1;
                            for (const NotDilimi& d : dilimler)
                                for (const Parca& y : d.kesit().parcalar)
                                    kaynak += y.metin;
                            // Word ve Calibre notunun numarası ayraçlıdır ("[5]", "[1.]"): pencerede ayraçsız.
                            static const QRegularExpression ayracli(u"^\\[(\\d+)\\.?\\]"_s);
                            // Kaynakta numarası olmayan not (Prizma 9, s. 4: bağlantı notun bütün metnini sarar) pencerede numarasız.
                            const QString beklenen = bosluksuz(kaynak).replace(ayracli, u"\\1"_s),
                                          olan = (notunNumarasi(dilimler).isEmpty() ? QString() : n->numara) + bosluksuz(n->duz);
                            QVERIFY2(olan == beklenen, qPrintable(k.slug + u' ' + p.hedef + u": "_s + olan.left(80) + u" ≠ "_s + beklenen.left(80)));
                            QVERIFY(!n->duz.startsWith(u' '));
                        }
                    }
                }
            }
        }
        qInfo("%d işaret, %d çok dilimli not, notsuz: %s", isaret, devamli, qPrintable(QStringList(notsuz.keys()).join(u' ')));
        // Görev 9: 12 505 bugünkü işarete 3279 InDesign/Word/Calibre işareti eklendi (3044'ünün notu bölümde, 235'inin
        // kitabın başka bölümünde); çok dilimli notlar 360'tan 465'e çıktı (InDesign'ın çok paragraflı notları, Word'ün
        // sayfa sonunda bölünen notları, O18'de çapasız devamlarıyla; başka bölümün notu birleşmiş tek blok gelir).
        QCOMPARE(isaret, 15784);
        QCOMPARE(devamli, 465);
        QCOMPARE(notsuz.size(), 3);
        QCOMPARE(std::accumulate(notsuz.cbegin(), notsuz.cend(), 0), 48);
    }

    // Bütün Risale: notu bulunmayan işaretler adıyla sabit (Mesnevî-i Nuriye s. 348).
    void risalede_notsuz_isaretler_sabit()
    {
        int isaret = 0;
        QStringList notsuz;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Risale)
                continue;
            for (qsizetype i = 0; i < kulliyat().bolumler(k).size(); ++i) {
                const Bolum b = kulliyat().bolum(k, int(i));
                for (qsizetype si = 0; si < b.sayfalar.size(); ++si)
                    for (const Blok& x : b.sayfalar[si].bloklar)
                        for (const Parca& p : x.parcalar) {
                            if (p.tur != ParcaTuru::DipnotIsareti || p.numara)
                                continue;
                            ++isaret;
                            if (!notMetni(b, int(si), p.hedef, p.metin))
                                notsuz << u"%1 s. %2 %3"_s.arg(k.slug).arg(b.sayfalar[si].no.value_or(0)).arg(p.hedef);
                        }
            }
        }
        QCOMPARE(notsuz, (QStringList{u"mesnevi-i-nuriye s. 348 fn_0_1"_s, u"mesnevi-i-nuriye s. 348 fn_0_2"_s,
                                      u"mesnevi-i-nuriye s. 348 fn_0_3"_s}));
        QCOMPARE(isaret, 8216);
    }

    void bicim_korunur_data()
    {
        QTest::addColumn<GovdeYazisi>("yazi");
        QTest::newRow("Lora") << GovdeYazisi::Lora;
        QTest::newRow("Literata") << GovdeYazisi::Literata;
        QTest::newRow("Herkul Souven") << GovdeYazisi::HerkulSouven;
    }
    void bicim_korunur()
    {
        QFETCH(GovdeYazisi, yazi);
        MetinKurucu m;
        Blok b;
        b.tur = BlokTuru::Dipnot;
        b.capalar = {u"n1"_s};
        Parca no = m.parca(u"1"_s, ParcaTuru::DipnotIsareti);
        no.numara = true;
        b.parcalar = {no, m.parca(u" Bkz. "_s), m.parca(u"Mektûbât <s.5>"_s, ParcaTuru::Metin, {}, false, true),
                      m.parca(u", "_s), m.parca(u"kalın"_s, ParcaTuru::Metin, {}, true), m.parca(u" ve بِسْمِ اللّٰهِ der."_s)};
        Blok devam;
        devam.tur = BlokTuru::Dipnot;
        devam.parcalar = {m.parca(u"الْحَمْدُ لِلّٰهِ"_s)};
        const Bolum bolum{0, u"D"_s, {Sayfa{1, {b, devam}, {}}}, m.metin()};
        const auto n = notMetni(bolum, 0, u"n1"_s, u"1"_s);
        QVERIFY(n);
        QCOMPARE(n->duz, u"Bkz. Mektûbât <s.5>, kalın ve بِسْمِ اللّٰهِ der.\nالْحَمْدُ لِلّٰهِ"_s);

        QTextDocument d;
        const QFont govde = YaziTipleri::govde(yazi, 17);
        d.setDefaultFont(govde);
        d.setHtml(u"<style>"_s + notStili(yazi, 17, KIRMIZI) + u"</style>"_s + n->html);
        QCOMPARE(d.toPlainText(), n->duz);
        QCOMPARE(d.blockCount(), 2);
        QVERIFY(d.firstBlock().blockFormat().layoutDirection() != Qt::RightToLeft);
        QCOMPARE(d.lastBlock().blockFormat().layoutDirection(), Qt::RightToLeft);
        int egik = 0, kalin = 0, arapca = 0, duz = 0;
        for (const Kosu& k : kosular(d)) {
            const QFont f = k.bicim.font();
            const QColor renk = k.bicim.hasProperty(QTextFormat::ForegroundBrush) ? k.bicim.foreground().color() : QColor();
            const QString aile = f.families().value(0);
            if (arapcaKarakteri(k.metin.at(0))) {
                ++arapca;
                QCOMPARE(aile, YaziTipleri::arapcaAilesi());
                QCOMPARE(f.pixelSize(), qRound(17 * 1.3));
                QCOMPARE(renk, KIRMIZI);
            } else if (k.metin.contains(u"Mektûbât"_s)) {
                ++egik;
                QVERIFY(f.italic());
                QCOMPARE(aile, YaziTipleri::govde(yazi, 17, 400, true).family());
                QCOMPARE(renk, KIRMIZI);
            } else if (k.metin.contains(u"kalın"_s)) {
                ++kalin;
                QCOMPARE(aile, YaziTipleri::govde(yazi, 17, 700).family());
                QCOMPARE(f.weight(), YaziTipleri::govde(yazi, 17, 700).weight());
                QVERIFY(!renk.isValid());
            } else {
                ++duz;
                QVERIFY(!renk.isValid());   // gövde rengi pencerenin
                QVERIFY(!f.italic());
            }
        }
        QCOMPARE(egik, 1);
        QCOMPARE(kalin, 1);
        QCOMPARE(arapca, 2);
        QVERIFY(duz >= 3);
    }
};

QTEST_MAIN(TstNotMetni)
#include "tst_not_metni.moc"
