// Okur Sunum, saf parçalar: kişi paleti ve modeli, bir bölümde kişinin izlerinin yeri, sayılar ve listeler.

#include "arayuz/Tema.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/Konum.h"
#include "sunum/BolumYerleri.h"
#include "sunum/KisiIstatistigi.h"
#include "sunum/KisiPaleti.h"
#include "sunum/KisilerModeli.h"
#include "yardimci/SahteSunum.h"

#include <QAbstractItemModelTester>
#include <QTemporaryDir>
#include <QtTest>

#include <array>
#include <cmath>

using namespace kelam;
using namespace kelam::sunum;
using namespace kelam::sinama;

namespace {

const QString KITAP = u"herkul:pirlanta:deneme"_s;
const QString SOZCUK = u"zeytin|"_s;

double dogrusal(double c) { return c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4); }
double isik(const QColor& c) { return .2126 * dogrusal(c.redF()) + .7152 * dogrusal(c.greenF()) + .0722 * dogrusal(c.blueF()); }
double karsitlik(const QColor& a, const QColor& b)
{
    const double x = isik(a), y = isik(b);
    return (std::max(x, y) + .05) / (std::min(x, y) + .05);
}
std::array<double, 3> oklab(const QColor& c)
{
    const double r = dogrusal(c.redF()), g = dogrusal(c.greenF()), b = dogrusal(c.blueF());
    const double l = std::cbrt(.4122214708 * r + .5363325363 * g + .0514459929 * b);
    const double m = std::cbrt(.2119034982 * r + .6806995451 * g + .1073969566 * b);
    const double s = std::cbrt(.0883024619 * r + .2817188376 * g + .6299787005 * b);
    return {.2104542553 * l + .7936177850 * m - .0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + .4505937099 * s,
            .0259040371 * l + .7827717662 * m - .8086757660 * s};
}
double uzaklik(const QColor& a, const QColor& b)
{
    const auto x = oklab(a), y = oklab(b);
    return std::hypot(x[0] - y[0], x[1] - y[1], x[2] - y[2]);
}

Okur okur(int n, const QString& ad)
{
    return {okurKimligi(n), ad, n, 1, 0};
}

} // namespace

class TstSunumYer : public QObject {
    Q_OBJECT

    QTemporaryDir kok_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    std::vector<Bolum> bolumler_;
    KisiKayitlari* kisi_ = nullptr;
    qint64 seq_ = 0;
    std::atomic_bool iptal_{false};

    void koy(const QString& ns, const QString& key, const QJsonObject& doc)
    {
        ++seq_;
        kisi_->uygula({UzakKayit{ns, key, doc, u"%1-0000-c%2"_s.arg(gunBasi(1) + seq_).arg(QString(16, u'a')), false, seq_}});
    }
    void sil(const QString& ns, const QString& key)
    {
        ++seq_;
        kisi_->uygula({UzakKayit{ns, key, {}, u"%1-0000-c%2"_s.arg(gunBasi(1) + seq_).arg(QString(16, u'a')), true, seq_}});
    }
    KisiBolumu bul(int bolum = 0) { return yerBul(BolumMetni(bolumler_[size_t(bolum)]), *kisi_->ozet(), KITAP, bolum, iptal_); }
    QString metin(const KisiIsareti& i, int bolum = 0) const { return bolumler_[size_t(bolum)].metin.mid(i.bas, i.son - i.bas); }

private slots:
    void initTestCase()
    {
        // İki sayfada da zeytin geçer: işaret yalnız bakılanda olmalı.
        QVERIFY(kulliyatYaz(kok_.path(), u"deneme"_s, 3, 2, [](int m, int s) {
            return u"Makale %1 sayfa %2 bahçedeki zeytin ağacını anlatır. Çocuklar zeytin gölgesinde Haz\u00ADreti Mevlânâ’nın "
                   "masalını dinledi! Yaşlı zeytin sustu."_s.arg(m).arg(s);
        }));
        kulliyat_ = std::make_shared<const Kulliyat>(kok_.path());
        const auto k = kulliyat_->kitap(KITAP);
        QVERIFY(k);
        for (int i = 0; i < 3; ++i)
            bolumler_.push_back(kulliyat_->bolum(*k, i));
    }
    void init()
    {
        kisi_ = new KisiKayitlari;
        seq_ = 0;
        koy(u"sozcuk"_s, SOZCUK, sozcukBelgesi(u"zeytin"_s));
    }
    void cleanup() { delete std::exchange(kisi_, nullptr); }

    void palet_uc_temada_okunur_ve_ayrilir()
    {
        QVERIFY(kisi_paleti::YUVA_SAYISI >= 8);
        for (int tema = 0; tema < 3; ++tema) {
            const OkuyucuPaleti p = OkuyucuPaleti::al(tema);
            for (int a = 0; a < kisi_paleti::YUVA_SAYISI; ++a) {
                const QColor r = kisi_paleti::cizgi(a, tema);
                for (const QColor& zemin : {p.sayfa, p.yuzey})
                    QVERIFY2(karsitlik(r, zemin) >= 4.5, qPrintable(u"%1 tema %2: %3"_s.arg(a).arg(tema).arg(karsitlik(r, zemin))));
                QVERIFY(uzaklik(r, p.murekkep) >= .10);
                for (int b = 0; b < a; ++b)
                    QVERIFY2(uzaklik(r, kisi_paleti::cizgi(b, tema)) >= .10, qPrintable(u"%1-%2 tema %3"_s.arg(a).arg(b).arg(tema)));
                const QColor d = kisi_paleti::dolgu(a, tema);
                QVERIFY(d.alphaF() > .1 && d.alphaF() < .35);
                QCOMPARE(d.rgb(), r.rgb());
            }
        }
        QCOMPARE(kisi_paleti::cizgi(kisi_paleti::YUVA_SAYISI, 0), kisi_paleti::cizgi(0, 0));
    }

    void model_renk_ve_etiket_oturumda_sabit()
    {
        KisilerModeli m;
        QAbstractItemModelTester denet(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QList<Okur> dokuz;
        for (int i = 1; i <= 9; ++i)
            dokuz << okur(i, u"Kişi %1"_s.arg(i));
        dokuz[4].ad = u"ALİ"_s;
        dokuz[7].ad = u"Ali"_s;
        m.ayarla(dokuz);
        QSet<int> yuvalar;
        for (const Okur& o : dokuz)
            yuvalar.insert(m.yuva(o.id));
        QCOMPARE(yuvalar.size(), 9);
        QCOMPARE(m.etiket(dokuz[0].id), u"@Kişi 1"_s);
        QCOMPARE(m.etiket(dokuz[4].id), u"@ALİ"_s);
        QCOMPARE(m.etiket(dokuz[7].id), u"@Ali (2)"_s);
        QCOMPARE(m.seciliSayisi(), 0);

        QVERIFY(m.sec(dokuz[7].id, true));
        QVERIFY(!m.sec(dokuz[7].id, true));
        QVERIFY(m.sec(dokuz[2].id, true));
        QVERIFY(!m.sec(okurKimligi(99), true));
        QCOMPARE(m.secililer(), (QStringList{dokuz[2].id, dokuz[7].id}));
        const int yuva = m.yuva(dokuz[7].id);

        // İlk Ali çıkar, sıra değişir: kalanın rengi, eki ve seçimi aynı kalır; çıkanın seçimi kalkar, dönünce rengi aynıdır.
        const int ilkYuva = m.yuva(dokuz[4].id);
        QSignalSpy secim(&m, &KisilerModeli::secimDegisti);
        m.ayarla({dokuz[7], dokuz[0], okur(20, u"Yeni"_s)});
        QCOMPARE(m.rowCount(), 3);
        QCOMPARE(m.okurlar().constFirst().id, dokuz[7].id);
        QCOMPARE(m.secililer(), QStringList{dokuz[7].id});
        QCOMPARE(secim.size(), 1);
        QCOMPARE(m.yuva(dokuz[7].id), yuva);
        QCOMPARE(m.etiket(dokuz[7].id), u"@Ali (2)"_s);
        QVERIFY(m.yuva(okurKimligi(20)) != yuva && m.yuva(okurKimligi(20)) != m.yuva(dokuz[0].id));
        m.ayarla(dokuz);
        QCOMPARE(m.yuva(dokuz[4].id), ilkYuva);
        QCOMPARE(m.etiket(dokuz[4].id), u"@ALİ"_s);
        QVERIFY(!m.seciliMi(dokuz[2].id));
    }

    // Listeden düşenin ya da adını değiştirenin eski adı hiçbir yerde kalmaz: sonra gelen aynı adlı ilgisiz kişi ek almaz.
    void dusen_kisinin_adi_kalmaz()
    {
        KisilerModeli m;
        QAbstractItemModelTester denet(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        m.ayarla({okur(1, u"Ali"_s), okur(2, u"Veli"_s)});
        m.ayarla({okur(2, u"Veli"_s)});
        m.ayarla({okur(3, u"Ali"_s), okur(2, u"Veli"_s)});
        QCOMPARE(m.etiket(okurKimligi(3)), u"@Ali"_s);
        // Dönen kişinin numarasını listedeki tutuyor: kalanınki değişmez, dönene yenisi verilir.
        m.ayarla({okur(1, u"Ali"_s), okur(3, u"Ali"_s), okur(2, u"Veli"_s)});
        QCOMPARE(m.etiket(okurKimligi(3)), u"@Ali"_s);
        QCOMPARE(m.etiket(okurKimligi(1)), u"@Ali (2)"_s);
        // Aynı listede hem ad değişir hem o adla yenisi gelir (yenisi önde).
        m.ayarla({okur(4, u"Veli"_s), okur(1, u"Ali"_s), okur(3, u"Ali"_s), okur(2, u"Can"_s)});
        QCOMPARE(m.etiket(okurKimligi(4)), u"@Veli"_s);
        QCOMPARE(m.etiket(okurKimligi(2)), u"@Can"_s);
        // Ekli kişi adını değiştirince eki de gider; başkasının adını alırsa ek alır, ötekininki durur.
        m.ayarla({okur(4, u"Veli"_s), okur(1, u"Zeki"_s), okur(3, u"Veli"_s), okur(2, u"Can"_s)});
        QCOMPARE(m.etiket(okurKimligi(1)), u"@Zeki"_s);
        QCOMPARE(m.etiket(okurKimligi(4)), u"@Veli"_s);
        QCOMPARE(m.etiket(okurKimligi(3)), u"@Veli (2)"_s);
        m.ayarla({okur(3, u"Veli"_s)});
        m.bosalt();
        QCOMPARE(m.rowCount(), 0);
        m.ayarla({okur(3, u"Veli"_s)});
        QCOMPARE(m.etiket(okurKimligi(3)), u"@Veli"_s);
    }

    void notlarin_yeri()
    {
        const Bolum& b = bolumler_[0];
        koy(u"not"_s, u"vurgu"_s, notBelgesi(KITAP, b, u"zeytin ağacını"_s, u"ne güzel"_s, u"@highlight-slot:1:40"_s));
        koy(u"not"_s, u"cizgi"_s, notBelgesi(KITAP, b, u"Çocuklar"_s, {}, u"@highlight-slot:0:FF"_s, u"underline"_s));
        koy(u"not"_s, u"nokta"_s, notBelgesi(KITAP, b, u"gölgesinde"_s, u"düşündüm"_s, NOT_RENGI));
        koy(u"not"_s, u"bolum"_s, notBelgesi(KITAP, b, {}, u"bölüm hakkında"_s, BOLUM_NOTU_RENGI, u"section"_s));
        koy(u"not"_s, u"kayip"_s, notBelgesi(KITAP, b, u"metinde olmayan söz"_s, u"eski baskıdan"_s, u"@highlight-slot:1:40"_s));
        koy(u"not"_s, u"kaymis"_s, [&] {
            QJsonObject o = notBelgesi(KITAP, b, u"masalını"_s, {}, u"@highlight-slot:1:40"_s);
            o[u"startPosition"] = 3;   // metin büyümüş: alıntıdan bulunur
            o[u"endPosition"] = 11;
            return o;
        }());
        koy(u"not"_s, u"obur"_s, notBelgesi(KITAP, bolumler_[1], u"Makale 1"_s, u"başka bölüm"_s, u"@highlight-slot:1:40"_s));

        const KisiBolumu y = bul();
        QHash<QString, KisiIsareti> i;
        for (const KisiIsareti& x : y.isaretler)
            i.insert(x.anahtar, x);
        QCOMPARE(i.size(), 5);
        QCOMPARE(y.yersizler, QSet<QString>{u"kayip"_s});
        QCOMPARE(metin(i[u"vurgu"_s]), u"zeytin ağacını"_s);
        QCOMPARE(i[u"vurgu"_s].notMetni, u"ne güzel"_s);
        QCOMPARE(i[u"vurgu"_s].tur, KisiIsareti::Tur::Vurgu);
        QCOMPARE(i[u"cizgi"_s].tur, KisiIsareti::Tur::AltiCizili);
        QCOMPARE(metin(i[u"kaymis"_s]), u"masalını"_s);
        QCOMPARE(i[u"bolum"_s].tur, KisiIsareti::Tur::BolumNotu);
        QCOMPARE(i[u"bolum"_s].bas, 0);
        QCOMPARE(i[u"nokta"_s].tur, KisiIsareti::Tur::Not);
        QCOMPARE(i[u"nokta"_s].bas, i[u"nokta"_s].son);
        QCOMPARE(b.metin.at(i[u"nokta"_s].bas - 1), u'!');   // cümlesinin sonu
        QVERIFY(std::is_sorted(y.isaretler.cbegin(), y.isaretler.cend(),
                               [](const KisiIsareti& a, const KisiIsareti& c) { return a.bas < c.bas; }));
        QCOMPARE(bul(1).isaretler.size(), 1);

        // Yeri bulunamayan listede alıntısıyla durur.
        const auto l = notSatirlari(*kisi_->ozet(), KITAP);
        QCOMPARE(l.size(), 7);
        const auto kayip = std::find_if(l.cbegin(), l.cend(), [](const NotSatiri& s) { return s.anahtar == u"kayip"; });
        QVERIFY(kayip != l.cend());
        QCOMPARE(kayip->alinti, u"metinde olmayan söz"_s);
        QCOMPARE(kayip->metin, u"eski baskıdan"_s);
        QCOMPARE(l.constFirst().anahtar, u"obur"_s);   // aynı gün: sıra seq'ten
    }

    void bakis_yalniz_bakilan_yerde()
    {
        const Bolum& b = bolumler_[0];
        const int ikinci = int(b.metin.indexOf(u"zeytin"_s, b.metin.indexOf(u"zeytin"_s) + 1));
        koy(u"sozcuk_bakis"_s, u"b1"_s, bakisBelgesi(SOZCUK, KITAP, b, u"zeytin"_s, ikinci));
        KisiBolumu y = bul();
        QCOMPARE(y.isaretler.size(), 1);
        QCOMPARE(y.isaretler[0].tur, KisiIsareti::Tur::Kelime);
        QCOMPARE(y.isaretler[0].bas, ikinci);
        QCOMPARE(y.isaretler[0].son, ikinci + 6);
        QCOMPARE(y.isaretler[0].sozcuk, SOZCUK);

        // Aynı yere yeniden bakış tek işaret, en yenisi.
        koy(u"sozcuk_bakis"_s, u"b2"_s, bakisBelgesi(SOZCUK, KITAP, b, u"zeytin"_s, ikinci));
        y = bul();
        QCOMPARE(y.isaretler.size(), 1);
        QCOMPARE(y.isaretler[0].anahtar, u"b2"_s);

        // Konumu kaymış bakış çevre metninden bulunur; konumdaki başka kelime işaretlenmez.
        QJsonObject kaymis = bakisBelgesi(SOZCUK, KITAP, b, u"zeytin"_s, ikinci + 1);
        const int ucuncu = kaymis[u"konum"].toInt();
        QVERIFY(ucuncu > ikinci);
        kaymis[u"konum"] = 5;
        koy(u"sozcuk_bakis"_s, u"b3"_s, kaymis);
        y = bul();
        QCOMPARE(y.isaretler.size(), 2);
        QCOMPARE(y.isaretler[1].bas, ucuncu);

        // Locator konumdan önce gelir.
        QJsonObject yerli = bakisBelgesi(SOZCUK, KITAP, bolumler_[1], u"zeytin"_s);
        const int ilk = yerli[u"konum"].toInt();
        yerli[u"locatorJson"] = konum::olustur(bolumler_[1], ilk, 0, 2);
        yerli[u"konum"] = int(bolumler_[1].metin.indexOf(u"zeytin"_s, ilk + 1));
        koy(u"sozcuk_bakis"_s, u"b4"_s, yerli);
        QCOMPARE(bul(1).isaretler.value(0).bas, ilk);

        // Hiçbir yerde tutmayan bakış işaret olmaz, kelimenin listesinde yeriyle durur.
        QJsonObject kayip = bakisBelgesi(SOZCUK, KITAP, bolumler_[2], u"zeytin"_s);
        kayip[u"konum"] = 0;
        kayip[u"cevreMetin"] = u"eski baskıdaki zeytin cümlesi başkaydı"_s;
        koy(u"sozcuk_bakis"_s, u"b5"_s, kayip);
        y = bul(2);
        QVERIFY(y.isaretler.isEmpty());
        QCOMPARE(y.yersizler, QSet<QString>{u"b5"_s});
        const auto l = kelimeSatirlari(*kisi_->ozet(), KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].yerler.size(), 5);
        QCOMPARE(l[0].yerler[0].anahtar, u"b5"_s);
        QVERIFY(l[0].yerler[0].alinti.contains(u"zeytin"_s));

        // Kısa çevre metni birden çok yerde: hangisi olduğu bilinemez.
        kayip[u"cevreMetin"] = u"zeytin"_s;
        koy(u"sozcuk_bakis"_s, u"b5"_s, kayip);
        QVERIFY(bul(2).isaretler.isEmpty());
    }

    void birkac_kelimelik_ve_tireli_bakis()
    {
        const Bolum& b = bolumler_[0];
        const QString ham = u"Haz\u00ADreti Mevlânâ’nın"_s;
        QVERIFY(b.metin.contains(ham));
        QJsonObject d = bakisBelgesi(SOZCUK, KITAP, b, ham);
        d[u"katliYazilis"] = katliAnahtar(u"Hazreti Mevlânâ’nın"_s);
        d[u"cevreMetin"] = d[u"cevreMetin"].toString().remove(QChar(0x00AD));
        koy(u"sozcuk_bakis"_s, u"b1"_s, d);
        KisiBolumu y = bul();
        QCOMPARE(y.isaretler.size(), 1);
        QCOMPARE(metin(y.isaretler[0]), ham);
        QCOMPARE(y.isaretler[0].alinti, u"Hazreti Mevlânâ’nın"_s);
        d[u"konum"] = 0;
        koy(u"sozcuk_bakis"_s, u"b1"_s, d);
        y = bul();
        QCOMPARE(y.isaretler.size(), 1);
        QCOMPARE(metin(y.isaretler[0]), ham);
    }

    void listeden_cikarilan_kelime_hicbir_yerde_yok()
    {
        koy(u"sozcuk"_s, u"zeytin|12"_s, sozcukBelgesi(u"zeytin"_s));
        koy(u"sozcuk"_s, u"masal|"_s, sozcukBelgesi(u"masal"_s));
        koy(u"sozcuk_bakis"_s, u"b1"_s, bakisBelgesi(SOZCUK, KITAP, bolumler_[0], u"zeytin"_s));
        koy(u"sozcuk_bakis"_s, u"b2"_s, bakisBelgesi(u"zeytin|12"_s, KITAP, bolumler_[0], u"zeytin"_s, 80));
        koy(u"sozcuk_bakis"_s, u"b3"_s, bakisBelgesi(u"masal|"_s, KITAP, bolumler_[0], u"masalını"_s));
        koy(u"sozcuk_notu"_s, u"k1"_s, kelimeNotuBelgesi(SOZCUK, u"gizli kalmalı"_s));
        QCOMPARE(bul().isaretler.size(), 3);
        koy(u"tdv_gizli"_s, u"zeytin"_s, {});
        const KisiOzetiP o = kisi_->ozet();
        QCOMPARE(o->sozcukler.keys(), QStringList{u"masal|"_s});
        QVERIFY(o->kelimeNotlari.isEmpty());
        QCOMPARE(kelimeSatirlari(*o).size(), 1);
        const KisiBolumu y = bul();
        QCOMPARE(y.isaretler.size(), 1);
        QCOMPARE(y.isaretler[0].anahtar, u"b3"_s);
        QVERIFY(y.yersizler.isEmpty());
        sil(u"tdv_gizli"_s, u"zeytin"_s);   // geri kondu
        QCOMPARE(bul().isaretler.size(), 3);
        sil(u"sozcuk"_s, u"masal|"_s);      // sözcüğü silinen bakış görünmez
        QCOMPARE(bul().isaretler.size(), 2);
    }

    void kelime_notlari_ve_eklenen_kitap()
    {
        const QString kendi = u"u-0123456789abcdef0123456789abcdef"_s;
        koy(u"kitaplarim"_s, kendi, eklenenBelgesi(u"Dedemin Defteri"_s));
        Bolum b;
        b.metin = u"Defterdeki zeytin yazısı"_s;
        koy(u"not"_s, u"n1"_s, notBelgesi(kendi, b, u"zeytin yazısı"_s, u"benim notum"_s, u"@highlight-slot:1:40"_s));
        koy(u"sozcuk_bakis"_s, u"b1"_s, bakisBelgesi(SOZCUK, kendi, b, u"zeytin"_s));
        koy(u"sozcuk_notu"_s, u"k1"_s, kelimeNotuBelgesi(SOZCUK, u"ilk"_s));
        koy(u"sozcuk_notu"_s, u"k2"_s, kelimeNotuBelgesi(SOZCUK, u"son"_s));
        const KisiOzetiP o = kisi_->ozet();
        const auto n = notSatirlari(*o);
        QCOMPARE(n.size(), 1);
        QCOMPARE(n[0].kitapBasligi, u"Dedemin Defteri"_s);
        QCOMPARE(n[0].alinti, u"zeytin yazısı"_s);
        const auto k = kelimeSatirlari(*o);
        QCOMPARE(k.size(), 1);
        QCOMPARE(k[0].notlar, (QStringList{u"son"_s, u"ilk"_s}));
        QCOMPARE(k[0].yerler.value(0).kitapBasligi, u"Dedemin Defteri"_s);
        QVERIFY(k[0].yerler.value(0).alinti.contains(u"zeytin"_s));
        QVERIFY(kelimeSatirlari(*o, KITAP).isEmpty());
    }

    void sayilar()
    {
        const QString baska = u"herkul:pirlanta:baska"_s;
        koy(u"okuma_kaydi"_s, KITAP + u":2026-01-02:cbir"_s, sureBelgesi(60'000));
        koy(u"okuma_kaydi"_s, KITAP + u":2026-01-02:ciki"_s, sureBelgesi(30'000));   // ikinci cihaz
        koy(u"okuma_kaydi"_s, KITAP + u":2026-01-05:cbir"_s, sureBelgesi(120'000));
        koy(u"okuma_kaydi"_s, KITAP + u":2026-01-06:cbir"_s, sureBelgesi(0));
        koy(u"okuma_kaydi"_s, baska + u":2026-01-05:cbir"_s, sureBelgesi(10'000));
        koy(u"okuma_kaydi"_s, baska + u":2026-01-09:cbir"_s, sureBelgesi(10'000));
        const int ikinciSayfa = int(bolumler_[1].metin.indexOf(u"sayfa 1"_s));
        koy(u"kitap"_s, KITAP, {{u"readingProgress"_s, .5}, {u"locatorJson"_s, konum::olustur(bolumler_[1], ikinciSayfa, 1, 2)},
                                {u"lastReadTime"_s, gunBasi(5)}});
        koy(u"okunan_bolum"_s, KITAP + u":0"_s,
            {{u"bookId"_s, KITAP}, {u"bolum"_s, 0}, {u"ilk"_s, gunBasi(2)}, {u"son"_s, gunBasi(2)}});
        const KisiOzetiP o = kisi_->ozet();
        const KitapIstatistigi h = hazirIstatistik(*o, KITAP);
        QCOMPARE(h.sure, 210'000);
        QCOMPARE(h.gunler, (QStringList{u"2026-01-02"_s, u"2026-01-05"_s}));
        QCOMPARE(h.genelSure, 230'000);
        QCOMPARE(h.genelGun, 3);
        QVERIFY(!h.yerBelli);

        IstatistikBulucu bulucu(kulliyat_);
        QSignalSpy hazir(&bulucu, &IstatistikBulucu::hazir);
        QVERIFY(!bulucu.istatistik(u"a"_s, o, KITAP).yerBelli);
        QVERIFY(!bulucu.istatistik(u"a"_s, o, KITAP).yerBelli);
        QTRY_COMPARE(hazir.size(), 1);   // iki soru, tek iş
        const KitapIstatistigi i = bulucu.istatistik(u"a"_s, o, KITAP);
        QVERIFY(i.yerBelli);
        QCOMPARE(i.sure, h.sure);
        QCOMPARE(i.yer, u"Sayfa 4 / 6"_s);
        const double toplam = double(bolumler_[0].metin.size() + bolumler_[1].metin.size() + bolumler_[2].metin.size());
        QCOMPARE(i.oran, double(bolumler_[0].metin.size()) / toplam);
        // Hiç açmamış kişide yer yok, oran 0; kişi düşünce sonucu da düşer.
        const KisiOzetiP bos = std::make_shared<const KisiOzeti>();
        bulucu.istatistik(u"b"_s, bos, KITAP);
        QTRY_COMPARE(hazir.size(), 2);
        QCOMPARE(bulucu.istatistik(u"b"_s, bos, KITAP).yer, QString());
        bulucu.at(u"a"_s);
        QVERIFY(!bulucu.istatistik(u"a"_s, o, KITAP).yerBelli);
        QCOMPARE(bulucu.istatistik(u"a"_s, nullptr, KITAP), KitapIstatistigi{});
    }

    void yer_bulucu_dusen_kisiyi_hemen_birakir()
    {
        koy(u"sozcuk_bakis"_s, u"b1"_s, bakisBelgesi(SOZCUK, KITAP, bolumler_[1], u"zeytin"_s));
        const KisiOzetiP o = kisi_->ozet();
        YerBulucu y(kulliyat_);
        QSignalSpy degisti(&y, &YerBulucu::degisti);
        y.iste(KITAP, {1, 0, 2});
        y.kisiler({{u"a"_s, o}, {u"b"_s, o}});
        QTRY_VERIFY(y.bolum(u"a"_s, KITAP, 1) && y.bolum(u"b"_s, KITAP, 1) && y.bolum(u"b"_s, KITAP, 2));
        QCOMPARE(y.bolum(u"a"_s, KITAP, 1)->isaretler.size(), 1);
        QVERIFY(y.bolum(u"b"_s, KITAP, 2)->isaretler.isEmpty());
        degisti.clear();
        y.kisiler({{u"b"_s, o}});
        QVERIFY(!y.bolum(u"a"_s, KITAP, 1));   // olay döngüsü dönmeden
        QVERIFY(y.bolum(u"b"_s, KITAP, 1));
        QCOMPARE(degisti.size(), 3);
        // Özeti yenilenen: yenisi gelene dek eskisi durur.
        koy(u"sozcuk_bakis"_s, u"b2"_s, bakisBelgesi(SOZCUK, KITAP, bolumler_[1], u"zeytin"_s, 80));
        y.kisiler({{u"b"_s, kisi_->ozet()}});
        QCOMPARE(y.bolum(u"b"_s, KITAP, 1)->isaretler.size(), 1);
        QTRY_COMPARE(y.bolum(u"b"_s, KITAP, 1)->isaretler.size(), 2);
        // Süren iş sırasında düşen kişinin sonucu alınmaz.
        y.kisiler({{u"b"_s, kisi_->ozet()}, {u"c"_s, o}});
        y.kisiler({{u"b"_s, kisi_->ozet()}});
        QTest::qWait(100);
        QVERIFY(!y.bolum(u"c"_s, KITAP, 1));
        y.iste(KITAP, {0});
        QVERIFY(!y.bolum(u"b"_s, KITAP, 1));
        y.iste(u"herkul:pirlanta:yok"_s, {0});
        QTRY_VERIFY(y.bolum(u"b"_s, u"herkul:pirlanta:yok"_s, 0));   // bilinmeyen kitap: boş
    }
};

QTEST_MAIN(TstSunumYer)
#include "tst_sunum_yer.moc"
