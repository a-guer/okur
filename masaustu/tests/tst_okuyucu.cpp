#include <QtTest>

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QScopeGuard>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QThread>
#include <QThreadPool>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>

#include "arayuz/AnytypeVekili.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/SayfaOgesi.h"
#include "arayuz/Tema.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/SureOlcer.h"
#include "yardimci/SureOrtami.h"
#include "yardimci/Varlik.h"
#include "yardimci/Yavas.h"

using namespace kelam;
using namespace Qt::StringLiterals;
using kelam::sinama::SahteEsitlemeSunucusu;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
const QString LEMALAR = u"herkul:risale:lemalar"_s;
const QString ASA = u"herkul:risale:asa-yi-musa"_s;
const QSizeF TEK(632, 560);
const QSizeF CIFT(486, 560);

// Sınamanın elle sürdüğü saat ve okuma verisi uçları (VeriVekili yerine).
struct Uclar {
    qint64 saat = 1'764'600'000'000;
    QHash<QString, KitapDurumu> durumlar;
    struct Konum { QString kitap, json; double ilerleme; };
    QList<Konum> konumlar;
    struct Ot { QString kitap; qint64 bas, son; int basBolum, sonBolum; };
    QList<Ot> oturumlar;
    struct Okunan { QString kitap; int bolum; qint64 simdi; };
    QList<Okunan> okunanlar;
    struct OkunanSayfa { QStringList yazilislar; qint64 gun; };
    QList<OkunanSayfa> okunanSayfalar;   // renk solması
    bool sonOkumaUcu = false;   // Ruling 8a ucu verilsin mi (varsayılan bağlantılar verir)
    QList<Konum> sonOkumalar;
    SureIzleyici* sure = nullptr;   // okuma süreleri (Görev 10)

    OkuyucuBaglantilari baglantilar()
    {
        OkuyucuBaglantilari b;
        b.saat = [this] { return saat; };
        b.durum = [this](const QString& k) {
            KitapDurumu d = durumlar.value(k);
            d.kimlik = k;
            return d;
        };
        b.konumYaz = [this](const QString& k, const QString& j, double i) { konumlar.append({k, j, i}); };
        b.oturumYaz = [this](const QString& k, qint64 bas, qint64 son, int basBolum, int sonBolum) {
            oturumlar.append({k, bas, son, basBolum, sonBolum});
        };
        b.bolumOkundu = [this](const QString& k, int bolum, qint64 simdi) { okunanlar.append({k, bolum, simdi}); };
        b.sayfaOkundu = [this](const QStringList& y, qint64 gun) { okunanSayfalar.append({y, gun}); };
        if (sonOkumaUcu)
            b.sonOkumaYaz = [this](const QString& k, const QString& j, double i) { sonOkumalar.append({k, j, i}); };
        b.sure = sure;
        return b;
    }
};

std::unique_ptr<OkuyucuDenetleyici> denetleyici(Uclar& u)
{
    return std::make_unique<OkuyucuDenetleyici>(ortakKulliyat(), u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
}

// Açılış, komşu bölümler ve yeniden dizgi bitene dek bekler; sayim: bütün bölümlerin sayımı da (kitap boyunca
// sira/sayfaSayisi kesin olmalıysa; Debug derlemede yavaş bir makinede Sözler'in sayımı 30 sn'yi aşabiliyor).
bool bekle(const OkuyucuDenetleyici& d, bool sayim = false, int ms = 120000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (d.bosta(sayim))
            return true;
        QTest::qWait(5);
    }
    return false;
}

bool icerir(const EkranSayfasi* s, int ham) { return s && s->hamBas <= ham && ham < s->hamSon; }

// Klasörü (alt klasörleriyle) kopyalar; hedefteki eski dosyalar önce silinir.
bool klasorKopyala(const QString& kaynak, const QString& hedef)
{
    QDir(hedef).removeRecursively();
    QDirIterator it(kaynak, QDir::Files, QDirIterator::Subdirectories);
    bool bulundu = false;
    while (it.hasNext()) {
        const QString yol = it.next();
        const QString h = hedef + yol.mid(kaynak.size());
        if (!QDir().mkpath(QFileInfo(h).path()) || !QFile::copy(yol, h))
            return false;
        bulundu = true;
    }
    return bulundu;
}

// Ortak PDF fikstürü (paket v3; pdf/<agac>/<kimlik>).
const QString PDF_KITABI = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
QString pdfFiksturu(const QString& agac)
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/pdf/"_s + agac + u'/' + PDF_KITABI;
}

// Kurulu paketin book.json'ını yerinde değiştirir (büyüme senaryoları: taranmış çıkan kitap, toc'u değişen paket).
bool paketiDegistir(const QString& klasor, const std::function<void(QJsonObject&)>& degistir)
{
    QFile f(klasor + u"/book.json"_s);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonObject kok = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    degistir(kok);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(QJsonDocument(kok).toJson(QJsonDocument::Compact)) > 0;
}

// Bölümün sayfalarındaki denetim işaretlerinden `denetim` türünde olanların sayısı (bölüm bellekte değilse -1).
int denetimIsaretleri(const OkuyucuDenetleyici& d, int bolum, SayfaDenetimi denetim)
{
    const OkunanBolumP v = d.okunanBolum(bolum);
    if (!v)
        return -1;
    int n = 0;
    for (const EkranSayfasi& s : v->sayfalar)
        for (const AsilIsareti& a : s.asilIsaretleri)
            n += a.denetim == denetim ? 1 : 0;
    return n;
}

KitapBilgisi kitap(const QString& kimlik)
{
    sinama::kulliyatGerek();
    return *ortakKulliyat()->kitap(kimlik);
}

// Bölüm metninde [bas, son) tek bir bloğun (gövde ya da dipnot) içinde mi.
bool blokIcinde(const Bolum& b, int bas, int son)
{
    for (const Sayfa& s : b.sayfalar)
        for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
            for (const Blok& k : *l)
                if (k.bas() <= bas && son <= k.son())
                    return true;
    return false;
}

// Sayfanın üçte birinden sonra başlayan, tek blokta, yumuşak tiresiz, dipnot işaretsiz, her biri en az 3 harfli n
// ardışık kelimenin aralıkları (kelimeDeseni). Bulunamazsa boş.
QList<std::pair<int, int>> kelimeler(const OkuyucuDenetleyici::SayfaVerisi& v, int n)
{
    const Bolum& b = *v.bolum->bolum;
    const EkranSayfasi& s = v.sayfa();
    QList<std::pair<int, int>> hepsi;
    for (auto it = kelimeDeseni().globalMatch(b.metin, s.hamBas); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedStart() >= s.hamSon)
            break;
        hepsi.append({int(m.capturedStart()), int(m.capturedEnd())});
    }
    for (qsizetype i = hepsi.size() / 3; i + n <= hepsi.size(); ++i) {
        const auto l = hepsi.mid(i, n);
        const int bas = l.first().first, son = l.last().second;
        const QString metin = b.metin.mid(bas, son - bas);
        bool uygun = !metin.contains(QChar(0x00AD)) && !metin.contains(QChar(0x2028)) && blokIcinde(b, bas, son)
                     && !s.araliginDikdortgenleri(bas, son).isEmpty();
        for (const auto& [a, c] : l)
            uygun = uygun && c - a >= 3;
        for (const EtkinAralik& e : s.etkinler)
            uygun = uygun && !(e.tur == EtkinAralik::Dipnot && e.bas < son && bas < e.son);
        if (uygun)
            return l;
    }
    return {};
}

constexpr qint64 ZAMAN = 1'764'600'000'000;

// Masaüstünün yapacağı gibi (planlayıcı + planiHazirla) yeni bir vurgu.
Isaret yeniVurgu(const Bolum& b, int bas, int son, const QString& renk, const QString& tur = TUR_VURGU,
                 const QString& notMetni = {})
{
    IsaretPlani p = araligiDegistir({}, b.metin, SOZLER, b.sira, bas, son, tur, renk, ZAMAN);
    planiHazirla(p, b.metin, b.sira, ZAMAN);
    Isaret i = p.eklenen.first();
    i.notMetni = notMetni;
    return i;
}

} // namespace

class TstOkuyucu : public QObject {
    Q_OBJECT

    // pdf_buyume_bos_aralik_yok'un bir denemesi: gösterilen bekleyen bölümün metni gelir. aralik: görülen ara hâl sayısı.
    void buyumeAraligi(int& aralik)
    {
        QTemporaryDir kok;
        const QString yer = kok.path() + u'/' + PDF_KITABI;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), yer));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        d->konumaGit(1, 0);
        QVERIFY(bekle(*d));
        QVERIFY(d->bekliyor());
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), yer));
        k->kitaplarimUnut(PDF_KITABI);
        struct Kayit { bool yapiHazir, eskiGorunum, bekliyor, bolumBekliyor; };
        QList<Kayit> kayitlar;
        QObject baglam;   // kayitlar'dan önce yok olur: erken dönüşte de bağlantı kopar
        connect(d.get(), &OkuyucuDenetleyici::sayfaDegisti, &baglam, [&] {
            const QVariantList l = d->icindekiler();
            const OkunanBolumP v = d->okunanBolum(1);
            kayitlar << Kayit{l.size() > 1 && !l.at(1).toMap().value(u"bekliyor"_s).toBool(),
                              v && v->bolum->metin.isEmpty(), d->bekliyor(), d->bolumBekliyor(1)};
        });
        u.konumlar.clear();
        d->paketBuyudu(PDF_KITABI);
        QTRY_VERIFY_WITH_TIMEOUT(d->okunanBolum(1) && !d->okunanBolum(1)->bolum->metin.isEmpty(), 10000);
        QVERIFY(bekle(*d));
        QVERIFY(!d->bekliyor());
        for (const Kayit& r : std::as_const(kayitlar))
            if (r.yapiHazir && r.eskiGorunum) {
                ++aralik;
                QVERIFY(r.bekliyor);
                QVERIFY(r.bolumBekliyor);
            }
        QTest::qWait(600);
        QVERIFY(u.konumlar.isEmpty());
        d->kapat();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(YaziTipleri::yukle());
    }

    void init()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->puntoAyarla(20);
        a->satirAyarla(1.8);
        a->kitapYazisiAyarla(0);
        a->ikiYanaAyarla(true);
        a->ciftSayfaAyarla(false);
        a->temaKipiAyarla(0);
        a->boyamaAyarla(true);
        a->solmaAyarla(false);
        a->okumaTemasiAyarla(-1);
    }

    // Alt satır: "Bölüm N · Sayfa x / y" bölüm içidir; risale yalnız Bicim::Risale'de.
    void bolum_etiketi_ve_risale()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        QCOMPARE(d->bolumIciSira(), 0);
        QCOMPARE(d->bolumEtiketi(), QString());
        QVERIFY(!d->risale());
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(d->risale());
        const int n = int(d->sayfaVerisi(d->sira()).bolum->sayfalar.size());
        QCOMPARE(d->bolumIciSira(), 1);
        QCOMPARE(d->bolumEtiketi(), u"Bölüm 1 · Sayfa 1 / %1"_s.arg(n));
        d->sonraki();
        QCOMPARE(d->bolumIciSira(), 2);
        QCOMPARE(d->bolumEtiketi(), u"Bölüm 1 · Sayfa 2 / %1"_s.arg(n));
        d->konumaGit(2, 0);
        QVERIFY(bekle(*d));
        QVERIFY(d->bolumEtiketi().startsWith(u"Bölüm 3 · Sayfa 1 / "_s));
        d->ac(u"herkul:pirlanta:sonsuz-nur1-148"_s);
        QVERIFY(bekle(*d));
        QVERIFY(!d->risale());
        QCOMPARE(d->bolumIciSira(), 1);
    }

    // Dizgideki renk (dipnot işareti) okuyucu paletindendir: açılış doğru renkle dizer (ikinci dizgi yok); okuma teması
    // değişince yeniden dizilir, konum korunur.
    void okuma_temasi_degisince_yeniden_dizilir()
    {
        sinama::kulliyatGerek();
        const auto isaretRengi = [](const OkuyucuDenetleyici& d, const QColor& renk) {
            for (const auto& s : d.sayfaVerisi(d.sira()).bolum->sayfalar)
                for (const Hap& h : s.haplar)
                    for (const QTextLayout::FormatRange& f : h.yazi->formats())
                        if (f.format.hasProperty(QTextFormat::ForegroundBrush) && f.format.foreground().color() == renk)
                            return true;
            return false;
        };
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QTRY_VERIFY_WITH_TIMEOUT(d->hazir(), 60000);
        const auto acilis = d->sayfaVerisi(d->sira()).bolum;
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->sayfaVerisi(d->sira()).bolum, acilis);   // açılıştan sonra yeniden dizilmedi
        const int R = int(ortakKulliyat()->bolum(kitap(SOZLER), 22).metin.size() / 2);
        d->konumaGit(22, R);
        QVERIFY(bekle(*d));
        QVERIFY(isaretRengi(*d, OkuyucuPaleti::al(0, true).vurgu));
        const qreal kaydirma = d->kaydirma();
        for (const int tema : {1, 2}) {
            Ayarlar::ornek()->okumaTemasiAyarla(tema);
            QVERIFY(!d->bosta());
            QVERIFY(bekle(*d));
            QVERIFY(isaretRengi(*d, OkuyucuPaleti::al(tema, true).vurgu));
            QVERIFY(icerir(d->sayfa(d->sira()), R));
            QCOMPARE(d->kaydirma(), kaydirma);
        }
    }

    void klavye_ve_sinirlar()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        QSignalSpy kitapDegisti(d.get(), &OkuyucuDenetleyici::kitapDegisti);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->kitapBasligi(), u"Sözler"_s);
        QCOMPARE(d->sira(), 0);
        QCOMPARE(d->bolum(), 0);
        QVERIFY(d->sayimBitti());
        QVERIFY(d->sayfaSayisi() > 500);
        for (int i = 0; i < 3; ++i)
            d->sonraki();
        QCOMPARE(d->sira(), 3);
        for (int i = 0; i < 5; ++i)
            d->onceki();
        QCOMPARE(d->sira(), 0);   // başta önceki yok
        d->son();
        QTRY_COMPARE_WITH_TIMEOUT(d->sira(), d->sayfaSayisi() - 1, 10000);
        QCOMPARE(d->bolum(), d->bolumSayisi() - 1);
        d->sonraki();
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->sira(), d->sayfaSayisi() - 1);   // sonda sonraki yok
        QCOMPARE(d->bolumSonu(), u"Bölümün son sayfası"_s);
        d->ilk();
        QTRY_COMPARE_WITH_TIMEOUT(d->sira(), 0, 10000);
        QCOMPARE(d->bolumSonu(), u"Bölümün sonuna %1 sayfa"_s.arg(d->sayfaVerisi(0).bolum->sayfalar.size() - 1));
        QCOMPARE(d->sayfaEtiketi(), u"s. 27 / %1"_s.arg(d->sonBasiliNo()));
        QVERIFY(d->sonBasiliNo() > 700);
        QVERIFY(d->ilerleme() > 0 && d->ilerleme() < 0.05);
    }

    void bolum_sinirinda_cevirme()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const int sayi = int(d->sayfaVerisi(0).bolum->sayfalar.size());
        QVERIFY(sayi > 10);
        int adim = 0;
        while (d->bolum() == 0 && adim < 200) {
            d->sonraki();
            ++adim;
            QVERIFY(bekle(*d));
        }
        QCOMPARE(adim, sayi);   // bölüm 0'ın son sayfasından sonraki → bölüm 1, alt 0
        QCOMPARE(d->bolum(), 1);
        QCOMPARE(d->sayfa(d->sira())->alt, 0);
        QCOMPARE(d->sayfa(d->sira())->bolum, 1);
        QCOMPARE(d->sira(), sayi);
        d->onceki();
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 0);
        QCOMPARE(d->sira(), sayi - 1);
        QCOMPARE(d->sayfaVerisi(d->sira()).alt, sayi - 1);
    }

    // Açılış ve önyüklemeden sonra çevirmeler GUI iş parçacığında külliyata ve dizgiciye dokunmaz; her çevirme
    // hemen (aynı çağrıda) olur.
    void sayfa_cevirme_disk_ve_dizgi_beklemez()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        const quint64 erisim0 = Kulliyat::buIsParcacigindakiErisim();
        const quint64 dizme0 = Dizgici::dizmeSayaci();
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), erisim0);   // açılış da işte
        QCOMPARE(Dizgici::dizmeSayaci(), dizme0);
        // Bölüm 0'ın bütün basılı sayfaları ve bölüm 1'in başı (komşu bölüm önceden dizildi).
        const int n = int(d->sayfaVerisi(0).bolum->sayfalar.size());
        QVERIFY(n >= 10);
        for (int i = 1; i <= n; ++i) {
            d->sonraki();
            QCOMPARE(d->sira(), i);
            QCoreApplication::processEvents();
        }
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), erisim0);
        QCOMPARE(Dizgici::dizmeSayaci(), dizme0);
    }

    void boyut_degisince_konum_korunur()
    {
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const int R = int(ortakKulliyat()->bolum(kitap(SOZLER), 3).metin.size() * 2 / 3);
        d->konumaGit(3, R);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 3);
        QVERIFY(icerir(d->sayfa(d->sira()), R));
        QVERIFY(bekle(*d, true));
        const int eskiSayi = d->sayfaSayisi();
        d->kutuAyarla(QSizeF(486, 520), {});
        QVERIFY(!d->bosta());   // 150 ms erteleme
        QVERIFY(icerir(d->sayfa(d->sira()), R));   // yeniden dizilene dek eski sayfa görünür
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 3);
        QVERIFY2(icerir(d->sayfa(d->sira()), R), qPrintable(u"%1..%2 / %3"_s.arg(d->sayfa(d->sira())->hamBas)
                                                               .arg(d->sayfa(d->sira())->hamSon).arg(R)));
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->sayfaSayisi(), eskiSayi);   // tek sayfada basılı sayfa başına bir görünüm: boyuttan bağımsız
        // Art arda boyut değişimleri (pencere sürüklenirken) çapayı kaydırmaz.
        for (int w : {600, 560, 520, 632}) {
            d->kutuAyarla(QSizeF(w, 500 + w / 10), {});
            QTest::qWait(40);
        }
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), R));
    }

    void yazi_boyutu_degisince_konum_korunur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        for (int i = 0; i < 9; ++i)
            d->sonraki();
        const int R = d->sayfa(d->sira())->hamBas;
        QVERIFY(bekle(*d, true));
        const int eskiSayi = d->sayfaSayisi();
        Ayarlar::ornek()->puntoAyarla(26);
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), R));
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->sayfaSayisi(), eskiSayi);
        bool punto26 = false;   // gövde paragrafı (başlık 1.4 P)
        for (const SatirParcasi& p : d->sayfa(d->sira())->parcalar)
            punto26 = punto26 || p.duzen->font().pixelSize() == 26;
        QVERIFY(punto26);

        Ayarlar::ornek()->kitapYazisiAyarla(1);   // Herkul Souven
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), R));
        bool souven = false;
        for (const SatirParcasi& p : d->sayfa(d->sira())->parcalar)
            souven = souven || p.duzen->font().family().contains(u"Souvenir"_s);
        QVERIFY(souven);
        Ayarlar::ornek()->temaKipiAyarla(1);   // dipnot işareti rengi dizgide: yeniden dizilir
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), R));

        Ayarlar::ornek()->kitapYazisiAyarla(2);   // Lora
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), R));
        bool lora = false;
        for (const SatirParcasi& p : d->sayfa(d->sira())->parcalar)
            lora = lora || p.duzen->font().family() == u"Lora"_s;
        QVERIFY(lora);
    }

    void konum_yazilir_ve_geri_yuklenir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QTest::qWait(450);
        QVERIFY(u.konumlar.isEmpty());   // açılış inişi konum yazmaz
        for (int i = 0; i < 5; ++i)
            d->sonraki();
        QTest::qWait(100);
        QVERIFY(u.konumlar.isEmpty());   // 400 ms sabit kalmadı
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);
        const EkranSayfasi s = *d->sayfa(d->sira());
        QCOMPARE(u.konumlar[0].kitap, SOZLER);
        const QJsonObject j = QJsonDocument::fromJson(u.konumlar[0].json.toUtf8()).object();
        QCOMPARE(j.value(u"textPosition"_s).toInt(), s.hamBas);
        QCOMPARE(j.value(u"href"_s).toString(), konum::href(0));
        QCOMPARE(u.konumlar[0].ilerleme, konum::ilerleme(0, d->bolumSayisi(), s.basiliSira, s.basiliSayisi));

        Uclar u2;
        KitapDurumu kayitli;
        kayitli.konumJson = u.konumlar[0].json;
        kayitli.ilerleme = u.konumlar[0].ilerleme;
        u2.durumlar.insert(SOZLER, kayitli);
        auto d2 = denetleyici(u2);
        d2->kutuAyarla(TEK, {});
        d2->ac(SOZLER);
        QVERIFY(bekle(*d2));
        QCOMPARE(d2->sayfa(d2->sira())->hamBas, s.hamBas);
        QCOMPARE(d2->sira(), 5);

        // Başka bölümde kayıtlı konum (Dokuzuncu Söz ortası) o bölümde açılır.
        const Bolum b8 = ortakKulliyat()->bolum(kitap(SOZLER), 8);
        const int ham = int(b8.metin.size() / 2);
        const int bs = konum::sayfaSirasi(b8, ham);
        kayitli.konumJson = konum::olustur(b8, ham, bs, int(b8.sayfalar.size()));
        u2.durumlar.insert(SOZLER, kayitli);
        d2->ac(SOZLER);
        QVERIFY(bekle(*d2));
        QCOMPARE(d2->bolum(), 8);
        QVERIFY(icerir(d2->sayfa(d2->sira()), ham));
        // kapat() değişen konumu hemen yazar.
        u2.konumlar.clear();
        d2->sonraki();
        d2->kapat();
        QCOMPARE(u2.konumlar.size(), 1);
        QCOMPARE(konum::hreftenBolum(QJsonDocument::fromJson(u2.konumlar[0].json.toUtf8())
                                         .object().value(u"href"_s).toString()), 8);
    }

    // Çift sayfada yalnız not listesi taşan metinsiz yaprak (Karar O13): iki yaprağı da metinsiz yayılımda yazılan konum
    // önceki metinli yaprağınki; metin konumu ile ilerleme aynı basılı sayfadan (metinsiz yaprağın hamBas'ı sonraki
    // basılı sayfanın başıdır, ilerlemesi ise notların basılı sayfasından).
    void metinsiz_yaprakta_konum_tutarli()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        const QString kzt4 = u"herkul:pirlanta:kalbin-zumrut-tepeleri4-184"_s;
        int sinanan = 0;
        for (const int yuk : {300, 240, 200}) {
            d->kutuAyarla(TEK, QSizeF(486, yuk));
            QVERIFY(d->ciftSayfa());
            d->ac(kzt4);
            QVERIFY(bekle(*d));
            d->konumaGit(10, 0);
            QVERIFY(bekle(*d));
            QCOMPARE(d->bolum(), 10);
            // Yaprakların bölüm içi sırası (genel sıra, komşu bölüm dizilince kayar).
            for (int adim = 0; adim < 300; ++adim) {
                const auto v = d->sayfaVerisi(d->sira());
                if (!v.bolum || v.bolum->sira != 10)
                    break;
                const QList<EkranSayfasi>& y = v.bolum->sayfalar;
                const auto metinsiz = [&](int i) { return i >= y.size() || y[i].satirYerleri.isEmpty(); };
                if (metinsiz(v.alt) && metinsiz(v.alt + 1)) {
                    u.konumlar.clear();
                    QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);
                    QCOMPARE(d->sayfaVerisi(d->sira()).alt, v.alt);
                    const QJsonObject j = QJsonDocument::fromJson(u.konumlar[0].json.toUtf8()).object();
                    const int ham = j.value(u"textPosition"_s).toInt();
                    int t = v.alt;
                    while (t > 0 && metinsiz(t))
                        --t;
                    const EkranSayfasi& ts = y[t];
                    const QString yer = u"%1 px, yaprak %2"_s.arg(yuk).arg(v.alt);
                    QVERIFY2(ham == ts.hamBas, qPrintable(yer + u": konum %1, önceki metinli yaprak %2"_s.arg(ham).arg(ts.hamBas)));
                    QCOMPARE(u.konumlar[0].ilerleme, konum::ilerleme(10, d->bolumSayisi(), ts.basiliSira, ts.basiliSayisi));
                    QCOMPARE(j.value(u"progression"_s).toDouble(),
                             ts.basiliSayisi > 1 ? double(ts.basiliSira) / (ts.basiliSayisi - 1) : 0.0);
                    ++sinanan;
                }
                const int once = d->sira();
                d->sonraki();
                QVERIFY(bekle(*d));
                if (d->sira() == once)
                    break;
            }
        }
        QVERIFY2(sinanan > 0, "iki yaprağı da metinsiz yayılım bulunamadı");
    }

    void cift_sayfa_ikiser_cevirir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, {});
        QVERIFY(!d->ciftSayfa());   // dar pencere: çift kutu yok
        d->kutuAyarla(TEK, CIFT);
        QVERIFY(d->ciftSayfa());
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QCOMPARE(d->sira(), 0);
        QVERIFY(d->sayfa(1));
        QCOMPARE(d->sayfa(0)->parcalar.first().duzen->lineAt(0).width(), CIFT.width());
        d->sonraki();
        QCOMPARE(d->sira(), 2);
        d->sonraki();
        QCOMPARE(d->sira(), 4);
        d->onceki();
        QCOMPARE(d->sira(), 2);
        // Sol ve sağ aynı basılı sayfanın alt sayfalarıysa tek numara.
        const int sol = *d->sayfa(2)->basiliNo, sag = *d->sayfa(3)->basiliNo;
        QCOMPARE(d->ciftEtiketi(), sol == sag ? u"%1 / %2"_s.arg(sol).arg(d->sonBasiliNo())
                                              : u"%1–%2 / %3"_s.arg(sol).arg(sag).arg(d->sonBasiliNo()));
        for (int i = 0; i < 40 && *d->sayfa(d->sira())->basiliNo == *d->sayfa(d->sira() + 1)->basiliNo; ++i)
            d->sonraki();
        QCOMPARE(d->ciftEtiketi(), u"%1–%2 / %3"_s.arg(*d->sayfa(d->sira())->basiliNo)
                                      .arg(*d->sayfa(d->sira() + 1)->basiliNo).arg(d->sonBasiliNo()));
        // Tek sayfaya dönünce konum korunur.
        const int R = d->sayfa(d->sira())->hamBas;
        Ayarlar::ornek()->ciftSayfaAyarla(false);
        QVERIFY(!d->ciftSayfa());
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), R));
        d->sonraki();
        QCOMPARE(d->sayfaVerisi(d->sira()).alt, d->sayfaVerisi(d->sira() - 1).alt + 1);
    }

    // Okuma süreleri (kayıt planı Görev 10): çevrilen basılı sayfa, örtülen ekran ve kapanış.
    void sureler_tek_sayfa()
    {
        sinama::kulliyatGerek();
        sinama::SureOrtami s;
        s.izleyici.ondeAyarla(true);
        s.izleyici.izinDegisti(u"KK-0001"_s, true);
        Uclar u;
        u.sure = &s.izleyici;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER, 3, 1500, 0);
        QVERIFY(bekle(*d));
        const auto yer = [&] { return u"%1/%2/%3"_s.arg(SOZLER).arg(d->bolum()).arg(d->basiliNo()); };
        QVERIFY(d->basiliNo() > 0);
        const QString ilk = yer();
        s.saniye(10);
        d->kaydirmaAyarla(40);   // aynı sayfa
        d->kutuAyarla(QSizeF(560, 560), {});   // yeniden dizgi: aynı basılı sayfa
        QVERIFY(bekle(*d));
        QCOMPARE(yer(), ilk);
        s.saniye(10);
        d->sonraki();
        QVERIFY(bekle(*d));
        const QString ikinci = yer();
        QVERIFY(ikinci != ilk);
        s.saniye(5);
        d->ustteAyarla(false);   // üstünde başka ekran (içindekiler, arama)
        s.saniye(100);
        d->ustteAyarla(true);
        s.saniye(5);
        d->kapat();
        s.saniye(100);
        using Sayac = sinama::SureOrtami::Sayac;
        QCOMPARE(s.kayit().sayfalar, (QMap<QString, Sayac>{{ilk, {20'000, 1}}, {ikinci, {10'000, 2}}}));
        // Kapalı izin: aynı gezinti hiçbir şey yazmaz.
        s.izleyici.izinDegisti(u"KK-0001"_s, false);
        d->ac(SOZLER, 3, 1500, 0);
        QVERIFY(bekle(*d));
        s.saniye(10);
        d->sonraki();
        d->kapat();
        QTRY_VERIFY(s.kayit().sayfalar.isEmpty());
    }

    // B8: iki sayfaya yarı yarıya; aynı basılı sayfanın iki yaprağı tek sayfadır, sağı boş kalan son sayfanın hepsi solundur.
    void sureler_cift_sayfa()
    {
        sinama::kulliyatGerek();
        sinama::SureOrtami s;
        s.izleyici.ondeAyarla(true);
        s.izleyici.izinDegisti(u"KK-0001"_s, true);
        Uclar u;
        u.sure = &s.izleyici;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, CIFT);
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const auto no = [&](int i) { return *d->sayfa(d->sira() + i)->basiliNo; };
        const auto yer = [&](int n) { return u"%1/%2/%3"_s.arg(SOZLER).arg(d->bolum()).arg(n); };
        const auto sagVar = [&] {
            const auto v = d->sayfaVerisi(d->sira());
            return v.alt + 1 < v.bolum->sayfalar.size();
        };
        qint64 beklenenToplam = 0;
        bool bolunmus = false, ikili = false, tek = false;
        for (int i = 0; i < 200 && !(bolunmus && ikili && tek); ++i) {
            const auto once = s.kayit().sayfalar;
            const bool sag = sagVar();
            const int sol = no(0), sagNo = sag ? no(1) : 0;
            const QString solYer = yer(sol), sagYer = yer(sagNo);
            s.saniye(20);
            d->ustteAyarla(false);   // görünüm biter
            const auto sonra = s.kayit().sayfalar;
            d->ustteAyarla(true);
            const qint64 solMs = sonra.value(solYer).first - once.value(solYer).first;
            if (!sag || sagNo == sol) {
                QCOMPARE(solMs, 20'000);
                (sag ? bolunmus : tek) = true;
            } else {
                QCOMPARE(solMs, 10'000);
                QCOMPARE(sonra.value(sagYer).first - once.value(sagYer).first, 10'000);
                ikili = true;
            }
            beklenenToplam += 20'000;
            d->sonraki();
            QVERIFY(bekle(*d));
        }
        QVERIFY(bolunmus && ikili && tek);
        d->kapat();
        QCOMPARE(s.kayit().toplam(), beklenenToplam);
    }

    // B1: okurun eklediği kitabın sayfası kaydedilmez; orada bakılan TDV maddesi kaydedilir.
    void sureler_eklenen_kitap()
    {
        QTemporaryDir kok;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), kok.path() + u'/' + PDF_KITABI));
        sinama::SureOrtami s;
        s.izleyici.ondeAyarla(true);
        s.izleyici.izinDegisti(u"KK-0001"_s, true);
        Uclar u;
        u.sure = &s.izleyici;
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        OkuyucuDenetleyici d(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d.kutuAyarla(TEK, {});
        d.ac(PDF_KITABI);
        QVERIFY(bekle(d));
        s.saniye(60);
        d.sozlugeBakildi();
        d.sozlukMaddeleriAyarla({{u"ihlas"_s, u"İHLÂS"_s}});
        s.saniye(5);
        d.sonraki();
        QVERIFY(bekle(d));
        s.saniye(60);
        d.kapat();
        const auto kayit = s.kayit();
        QVERIFY(kayit.sayfalar.isEmpty());
        QCOMPARE(kayit.maddeler.value(u"ihlas"_s).first, 5'000);
    }

    void icindekiler_durumlari()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(LEMALAR);
        QVERIFY(bekle(*d));
        const QVariantList l0 = d->icindekiler();
        QVERIFY(l0.size() > 20);
        QCOMPARE(l0[2].toMap().value(u"baslik"_s).toString(), u"Birinci Nükte"_s);
        QCOMPARE(l0[2].toMap().value(u"derinlik"_s).toInt(), 1);
        QCOMPARE(l0[2].toMap().value(u"sayfa"_s).toString(), u"32"_s);
        QCOMPARE(l0[2].toMap().value(u"katli"_s).toString(), u"birinci nükte"_s);   // yalnız şapka katlanır
        QCOMPARE(l0[0].toMap().value(u"durum"_s).toString(), u"okunuyor"_s);

        d->icindekilerdenGit(2);
        QVERIFY(bekle(*d));
        QCOMPARE(d->basiliNo(), 32);
        QCOMPARE(d->bolum(), 1);
        const QVariantList l = d->icindekiler();
        QCOMPARE(d->simdikiIcindekiler(), 2);
        for (int i = 0; i < l.size(); ++i) {
            const QString durum = l[i].toMap().value(u"durum"_s).toString();
            QCOMPARE(durum, i < 2 ? u"okundu"_s : i == 2 ? u"okunuyor"_s : QString());
        }
        QCOMPARE(d->ustBaslik(), u"İkinci Lem'a · Birinci Nükte"_s);
        QVERIFY(d->alinti().size() > 50 && d->alinti().size() <= 201);
        d->bolumBasinaGit();
        QVERIFY(bekle(*d));
        QCOMPARE(d->basiliNo(), 31);
        QCOMPARE(d->ustBaslik(), u"İkinci Lem'a"_s);
        QCOMPARE(d->simdikiIcindekiler(), 1);
    }

    // Boş basılı sayfa ekran sayfası vermez (asa-yi-musa s. 344–363); numara en yakın dolu sayfaya düşer.
    void basili_sayfaya_git_en_yakin()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(ASA);
        QVERIFY(bekle(*d, true));
        // Ek Bölümler'de (bölüm 2) 344–363 basılı sayfaları boştur: son ekran sayfası 343'tür.
        d->basiliSayfayaGit(342);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->basiliNo(), 342);
        QCOMPARE(d->bolum(), 2);
        d->basiliSayfayaGit(350);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->basiliNo(), 343);
        QCOMPARE(d->sira(), d->sayfaSayisi() - 1);
        d->basiliSayfayaGit(100000);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->sira(), d->sayfaSayisi() - 1);
        d->basiliSayfayaGit(125);   // bölüm sınırı: 124 İkinci Kısım'ın ilk sayfası
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->basiliNo(), 125);
        QCOMPARE(d->bolum(), 1);
        d->basiliSayfayaGit(-5);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->sira(), 0);
    }

    // Çift sayfada tekerlek ve izleme dörtgeni eskisi gibi çevirir (dikey de; Task 8b yalnız tek sayfayı değiştirdi).
    void tekerlek_ve_izleme_dortgeni()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, CIFT);
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(!d->kaydirmali());
        d->tekerlek({0, -120}, {});
        QCOMPARE(d->sira(), 2);
        d->tekerlek({0, -60}, {});   // yüksek çözünürlüklü tekerlek: yarım çentik
        QCOMPARE(d->sira(), 2);
        d->tekerlek({0, -60}, {});
        QCOMPARE(d->sira(), 4);
        d->tekerlek({0, 120}, {});
        QCOMPARE(d->sira(), 2);
        u.saat += 1000;
        d->tekerlek({0, -30}, {0, -50});   // izleme dörtgeni: piksel esas
        QCOMPARE(d->sira(), 2);
        d->tekerlek({0, -24}, {0, -40});
        QCOMPARE(d->sira(), 4);
        u.saat += 100;
        d->tekerlek({0, -100}, {0, -120});   // eylemsizlik (250 ms içinde)
        QCOMPARE(d->sira(), 4);
        u.saat += 300;
        d->tekerlek({}, {-90, -10});   // yatay kaydırma: sola sürükleme → sonraki
        QCOMPARE(d->sira(), 6);
        u.saat += 300;
        d->tekerlek({}, {0, 85});
        QCOMPARE(d->sira(), 4);
        QCOMPARE(d->kaydirma(), 0.0);
    }

    // Canlı okuma (masaüstü Orman Task 14): kitap okunurken canliOkuma (kitap, ad, açılış, etkin süre); pencere pasif,
    // 10 dakika etkinliksiz ya da kitap kapalıyken yok. Okunuyor ↔ okunmuyor değişimi okumaDurumuDegisti'yle bildirilir
    // (boşta kalma bildirilmez: raporcu tikinde fark edilir; boştan etkinlikle dönüş bildirilir).
    void canli_okuma()
    {
        Uclar u;
        auto d = denetleyici(u);
        QSignalSpy degisti(d.get(), &OkuyucuDenetleyici::okumaDurumuDegisti);
        d->kutuAyarla(TEK, {});
        QVERIFY(!d->canliOkuma());
        const qint64 t0 = u.saat;
        d->ac(SOZLER);
        QCOMPARE(d->canliOkuma(), std::optional(CanliOkuma{SOZLER, kitap(SOZLER).baslik, t0, 0}));   // ad külliyattan
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->etkinlik();
        QCOMPARE(d->canliOkuma()->etkinMs, 30000);
        QCOMPARE(d->canliOkuma()->baslik, d->kitapBasligi());
        QCOMPARE(degisti.size(), 0);
        d->uygulamaEtkin(false);
        QCOMPARE(degisti.size(), 1);
        QVERIFY(!d->canliOkuma());
        u.saat += 600000;
        d->uygulamaEtkin(true);
        QCOMPARE(degisti.size(), 2);
        u.saat += 5000;
        QCOMPARE(d->canliOkuma()->etkinMs, 35000);
        QCOMPARE(d->canliOkuma()->acilis, t0);
        u.saat += OkumaOturumu::BOSTA_MS + 1;   // boşta
        QVERIFY(!d->canliOkuma());
        QCOMPARE(degisti.size(), 2);
        d->etkinlik();   // boştan dönüş
        QCOMPARE(degisti.size(), 3);
        QVERIFY(d->canliOkuma());
        d->etkinlik();
        QCOMPARE(degisti.size(), 3);
        d->kapat();
        QVERIFY(!d->canliOkuma());
    }

    // Tek cihazda açık (§5.5): kaydetmeyen kipte okuma kaydı yazılmaz, kaydetmeye dönünce de o dönemde başlayan aralık
    // yazılmaz: 3 dk kaydetmeyen okuma → kaydetmeye geçiş → 2 dk okuma → kapat: yazılan kayıt yalnız son 2 dakikadır.
    void oturum_kaydetmeyen_donem_kayda_girmez()
    {
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->kaydetmeDegisti(false);
        for (int i = 0; i < 6; ++i) {   // 3 dk, 30 sn'lik etkinliklerle
            u.saat += 30000;
            d->etkinlik();
        }
        QVERIFY(u.oturumlar.isEmpty());
        d->kaydetmeDegisti(true);
        const qint64 gecis = u.saat;
        for (int i = 0; i < 4; ++i) {   // 2 dk
            u.saat += 30000;
            d->etkinlik();
        }
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar.first().bas, gecis);
        QCOMPARE(u.oturumlar.first().son, gecis + 120000);
        // Kaydetmeyen kipte biten aralık hiç yazılmaz (kapı açık olsa bile): kapat kaydetmiyorken.
        u.oturumlar.clear();
        d->ac(SOZLER);
        d->kaydetmeDegisti(false);
        u.saat += 60000;
        d->kapat();
        QVERIFY(u.oturumlar.isEmpty());
    }

    // Aşama 3 (C4): günün başladığı ve bittiği bölüm. Kitap kayıtlı konumundan (2. bölümün sonu) açılır, okurun ilk eylemi
    // 3. bölüme çevirmektir: başlangıç açılışın bölümüdür, çevrilen bölüm değil.
    void oturum_bolumleri_okuyucudan()
    {
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->konumaGit(2, int(ortakKulliyat()->bolum(kitap(SOZLER), 2).metin.size()) - 1);
        QVERIFY(bekle(*d));
        d->kapat();
        QVERIFY(!u.konumlar.isEmpty());
        u.durumlar[SOZLER].konumJson = u.konumlar.last().json;
        u.durumlar[SOZLER].ilerleme = u.konumlar.last().ilerleme;
        u.oturumlar.clear();

        const qint64 t0 = u.saat;
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 2);
        u.saat += 30000;
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 3);
        u.saat += 30000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].bas, t0);
        QCOMPARE(u.oturumlar[0].son, t0 + 60000);
        QCOMPARE(u.oturumlar[0].basBolum, 2);
        QCOMPARE(u.oturumlar[0].sonBolum, 3);
    }

    // K1: hedefli açılışın (arama sonucu, yer imi) inişi okurun gitmesi sayılır; başlangıç yine inilen bölümdür. Kayıtlı
    // konumun bölümü (0) hiç gösterilmez, kayda girmez.
    void hedefli_acilista_baslangic_bolumu()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER, 2, 0, 0);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 2);
        u.saat += 30000;
        d->konumaGit(3, 0);
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].basBolum, 2);
        QCOMPARE(u.oturumlar[0].sonBolum, 3);
    }

    // Açılış sürerken başka bölüme gidilir ve o bölüm yüklenirken yeniden dizgi başlarsa kitabın ilk inişi yeniden
    // dizgininkidir: başlangıç bölümünü o doldurur.
    void yeniden_dizgi_inisinde_baslangic_bolumu()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        d->konumaGit(22, 0);   // açılış sürüyor: ertelenir; açılışın dizdiği bölüm 0
        // Renk değişimi açılış bitince beklemesiz yeniden dizdirir: 22. bölüm yüklenirken, inişten önce.
        Ayarlar::ornek()->okumaTemasiAyarla(1);
        QCOMPARE(d->bolum(), -1);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 22);
        u.saat += 30000;
        d->konumaGit(23, 0);
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].basBolum, 22);
        QCOMPARE(u.oturumlar[0].sonBolum, 23);
    }

    // Kaydetmeyen kipte geçilen bölümler kayda girmez: kaydetmeye dönüşte aralık o anki bölümde (4) başlar.
    void kaydetmeyenden_donuste_baslangic_bolumu()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->kaydetmeDegisti(false);
        u.saat += 30000;
        d->konumaGit(4, 0);
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->kaydetmeDegisti(true);
        const qint64 gecis = u.saat;
        u.saat += 30000;
        d->konumaGit(5, 0);
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].bas, gecis);
        QCOMPARE(u.oturumlar[0].basBolum, 4);
        QCOMPARE(u.oturumlar[0].sonBolum, 5);
    }

    // Boştan başka bölüme çevirerek dönüş: biten oturum son etkinliğin bölümünde (2) kalır, yenisi 3'te başlar.
    void bostan_cevirmeyle_donuste_bolumler()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER, 2, 0, 0);
        QVERIFY(bekle(*d));
        const qint64 t0 = u.saat;
        u.saat += 30000;
        d->etkinlik();
        u.saat += OkumaOturumu::BOSTA_MS + 1000;
        const qint64 donus = u.saat;
        d->konumaGit(3, 0);
        QVERIFY(bekle(*d));
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].bas, t0);
        QCOMPARE(u.oturumlar[0].son, t0 + 30000);
        QCOMPARE(u.oturumlar[0].basBolum, 2);
        QCOMPARE(u.oturumlar[0].sonBolum, 2);
        u.saat += 20000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 2);
        QCOMPARE(u.oturumlar[1].bas, donus);
        QCOMPARE(u.oturumlar[1].basBolum, 3);
        QCOMPARE(u.oturumlar[1].sonBolum, 3);
    }

    // Kitap ekleme Aşama 3 Görev 14: paket v3 PDF'in bekleyen bölümü. Gezinme olağan; bekleyen bölümde konum yazılmaz,
    // okuma süresi işlemez (etkinlik ve pencerenin etkinleşmesi sürdürmez). Paket büyüyünce (paketBuyudu) kitap açık
    // kalır, bekleyen sayfanın yerine metni gelir; konum yazılmaz (okurun gidişi değil). Görünen yerin PDF sayfası.
    void pdf_bekleyen_bolum_ve_buyume()
    {
        QTemporaryDir kok;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), kok.path() + u'/' + PDF_KITABI));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        QVERIFY(d->pdf());
        QCOMPARE(d->pdfSayfaSayisi(), 12);
        QVERIFY(!d->taranmis());
        QVERIFY(!d->bekliyor());
        QCOMPARE(d->bolum(), 0);
        QCOMPARE(d->gorunenKaynakSayfa(), 1);
        const auto bekleyenler = [&] {
            QList<bool> l;
            for (const QVariant& v : d->icindekiler())
                l << v.toMap().value(u"bekliyor"_s).toBool();
            return l;
        };
        QCOMPARE(bekleyenler(), (QList<bool>{false, true, false, true}));
        // Sayfa 2'nin işaretinden sonrası 2. sayfa.
        const OkunanBolumP bir = d->okunanBolum(0);
        int ikinci = -1;
        for (const Sayfa& s : bir->bolum->sayfalar)
            for (const Blok& b : s.bloklar)
                if (b.tur == BlokTuru::SayfaIsareti && b.kaynakSayfa == 2)
                    ikinci = b.bas();
        QVERIFY(ikinci > 0);
        d->kaydirmaAyarla(bir->sayfalar.first().hamUstu(ikinci) + 1);
        QVERIFY(d->ustSatirHami() >= ikinci);
        QCOMPARE(d->gorunenKaynakSayfa(), 2);
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);   // hazır bölümde kaydırma konum yazar

        // Bekleyen bölüme geçiş: konum ve okuma süresi yazılmaz.
        u.konumlar.clear();
        u.saat += 30000;
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 1);
        QVERIFY(d->bekliyor());
        QCOMPARE(d->gorunenKaynakSayfa(), 5);
        const qsizetype oturumSayisi = u.oturumlar.size();   // girerken açık aralık kapandı
        QTest::qWait(600);
        u.saat += 60000;
        d->etkinlik();
        d->kaydirmaAyarla(10);
        d->uygulamaEtkin(false);
        u.saat += 60000;
        d->uygulamaEtkin(true);
        u.saat += 60000;
        d->etkinlik();
        QVERIFY(u.konumlar.isEmpty());
        QCOMPARE(u.oturumlar.size(), oturumSayisi);
        QVERIFY(!d->canliOkuma());

        // Hazır bölüme geçiş: yeniden okunur ve yazılır.
        const qint64 gecis = u.saat;
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 2);
        QVERIFY(!d->bekliyor());
        QCOMPARE(d->gorunenKaynakSayfa(), 7);
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);
        u.saat += 30000;   // oturum en az 5 sn sürmeli (OkumaOturumu::EN_AZ_MS)
        d->onceki();   // bekleyen bölüme geri
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 1);
        QVERIFY(d->bekliyor());
        QCOMPARE(u.oturumlar.last().bas, gecis);   // bölüm 2'deki aralık
        QCOMPARE(u.oturumlar.last().son, gecis + 30000);

        // Büyüme: bölüm 2 (sıra 1) gelir; kitap açık kalır, bekleyen sayfanın yerine metni.
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), kok.path() + u'/' + PDF_KITABI));
        k->kitaplarimUnut(PDF_KITABI);
        u.konumlar.clear();
        QSignalSpy kapandi(d.get(), &OkuyucuDenetleyici::kitapKapandi);
        d->paketBuyudu(u"u-00000000000000000000000000000000"_s);   // başka kitap: bir şey olmaz
        d->paketBuyudu(PDF_KITABI);
        QTRY_VERIFY_WITH_TIMEOUT(!d->bekliyor(), 10000);
        QVERIFY(bekle(*d));
        QCOMPARE(d->kitap(), PDF_KITABI);
        QCOMPARE(d->bolum(), 1);
        QVERIFY(!d->okunanBolum(1)->bolum->metin.isEmpty());
        QCOMPARE(bekleyenler(), (QList<bool>{false, false, false, false}));
        QCOMPARE(kapandi.size(), 0);
        QTest::qWait(600);
        QVERIFY(u.konumlar.isEmpty());   // büyüme okurun gidişi değil
        d->kapat();
    }

    // A2 I1: eklenen kitapta hücre ve blok sınırını aşan seçimin kopyası ayraçlıdır (Android `kopyaMetni`); seçim
    // metni ve ofsetler bölüm metnine bağlı kalır. Külliyat kitabında kopya seçim metninin aynısıdır.
    void eklenen_kitapta_kopya_ayracli()
    {
        sinama::kulliyatGerek();
        const QString v2 = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        const auto k = std::make_shared<const Kulliyat>(
            ortakKulliyat()->kok(), qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        const Bolum uc = k->bolum(*k->kitap(v2), 2);
        const int a = int(uc.metin.indexOf(u"değer"_s)), b = int(uc.metin.indexOf(u"güneş"_s, a)) + 5;
        d->ac(v2, 2, a, 0);
        QVERIFY(bekle(*d));
        d->secimAyarla(2, a, b, false);
        const QVariantMap s = d->secim();
        QVERIFY(!s.isEmpty());
        QCOMPARE(s.value(u"metin"_s).toString(), u"değergüneş"_s);
        QCOMPARE(s.value(u"kopya"_s).toString(), u"değer\ngüneş"_s);
        d->kapat();

        auto r = denetleyici(u);
        r->kutuAyarla(TEK, {});
        r->ac(SOZLER);
        QVERIFY(bekle(*r));
        const Bolum& rb = *r->okunanBolum(r->bolum())->bolum;
        r->secimAyarla(rb.sira, 0, int(std::min<qsizetype>(400, rb.metin.size())), false);
        QVERIFY(!r->secim().isEmpty());
        QCOMPARE(r->secim().value(u"kopya"_s).toString(), r->secim().value(u"metin"_s).toString());
        r->kapat();
    }

    // A2 m4: eklenen kitabın resmi (alt metniyle), bağlantıları (iç ve dış, hedefiyle) ve tablo hücreleri sayfanın
    // erişilebilirlik öğeleridir; kutuları sayfadaki yerleridir.
    void eklenen_kitabin_erisilebilir_ogeleri()
    {
        const QString v2 = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        const auto k = std::make_shared<const Kulliyat>(
            ortakKulliyat()->kok(), qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(v2, 0, 0, 0);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        pencere.resize(800, 700);
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        QHash<QString, QVariantMap> bulunan;   // "tür:ad"
        const auto topla = [&] {
            oge.setSira(d->sira());
            for (const QVariant& v : oge.erisilebilirOgeler()) {
                const QVariantMap m = v.toMap();
                QVERIFY2(m.value(u"width"_s).toReal() > 0 && m.value(u"height"_s).toReal() > 0,
                         qPrintable(m.value(u"ad"_s).toString()));
                bulunan.insert(m.value(u"tur"_s).toString() + u':' + m.value(u"ad"_s).toString(), m);
            }
        };
        const auto ilkiTamam = [&] {
            return bulunan.contains(u"resim:Renk geçişi"_s) && bulunan.contains(u"baglanti:ölçümler tablosunda"_s)
                   && bulunan.contains(u"baglanti:örnek sitede"_s);
        };
        for (int i = 0; i < 40 && !ilkiTamam(); ++i) {
            topla();
            d->sonraki();
        }
        // Tablo üçüncü bölümde (b_3_3): başlık satırının bulunduğu sayfadan açılır.
        const Bolum uc = k->bolum(*k->kitap(v2), 2);
        d->ac(v2, 2, int(uc.metin.indexOf(u"değer"_s)), 0);
        QVERIFY(bekle(*d));
        for (int i = 0; i < 3 && !bulunan.contains(u"hucre:ışık"_s); ++i) {
            topla();
            d->sonraki();
        }
        QVERIFY2(bulunan.contains(u"resim:Renk geçişi"_s), qPrintable(QStringList(bulunan.keys()).join(u", ")));
        QCOMPARE(bulunan.value(u"resim:Renk geçişi"_s).value(u"alt"_s).toString(), u"Renk geçişi"_s);
        QVERIFY(!bulunan.value(u"resim:Renk geçişi"_s).value(u"yol"_s).toString().isEmpty());
        QCOMPARE(bulunan.value(u"baglanti:ölçümler tablosunda"_s).value(u"hedef"_s).toString(), u"#b_3_3"_s);
        QCOMPARE(bulunan.value(u"baglanti:örnek sitede"_s).value(u"hedef"_s).toString(), u"https://ornek.org/kitap?a=1"_s);
        const QString anahtarlar = QStringList(bulunan.keys()).join(u", ");
        QVERIFY2(bulunan.contains(u"hucre:değer"_s), qPrintable(anahtarlar));
        QVERIFY2(bulunan.contains(u"hucre:güneş"_s), qPrintable(anahtarlar));
        // Gövde hücreleri; açıklamaları başlık satırındaki sütun adı (2 sütunluk "değer" başlığı iki sütunu da adlandırır).
        QCOMPARE(bulunan.value(u"hucre:güneş"_s).value(u"aciklama"_s).toString(), u"ad"_s);
        QCOMPARE(bulunan.value(u"hucre:ışık"_s).value(u"aciklama"_s).toString(), u"değer"_s);
        QCOMPARE(bulunan.value(u"hucre:12"_s).value(u"aciklama"_s).toString(), u"değer"_s);
        d->kapat();
    }

    // Görev 14: büyüme hazır bölümdeki okurun yerine dokunmaz (sayfa, kaydırma, seçim aynı; yeniden dizgi yok), komşu
    // bekleyen bölüm bellekte yenisiyle yer değiştirir.
    void pdf_buyume_hazir_bolume_dokunmaz()
    {
        QTemporaryDir kok;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), kok.path() + u'/' + PDF_KITABI));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        d->kaydirmaAyarla(80);
        const qreal kaydirma = d->kaydirma();
        QVERIFY(kaydirma > 0);
        const OkunanBolumP once = d->okunanBolum(0);
        const OkunanBolumP komsu = d->okunanBolum(1);
        QVERIFY(komsu && komsu->bolum->metin.isEmpty());
        d->secimAyarla(0, 10, 30);
        const QVariantMap secim = d->secim();
        QVERIFY(!secim.isEmpty());
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), kok.path() + u'/' + PDF_KITABI));
        k->kitaplarimUnut(PDF_KITABI);
        d->paketBuyudu(PDF_KITABI);
        QTRY_VERIFY_WITH_TIMEOUT(d->okunanBolum(1) && !d->okunanBolum(1)->bolum->metin.isEmpty(), 10000);
        QVERIFY(bekle(*d));
        QCOMPARE(d->okunanBolum(0), once);
        QCOMPARE(d->kaydirma(), kaydirma);
        QCOMPARE(d->secim(), secim);
        QCOMPARE(d->bolum(), 0);
        QVERIFY(Dizgici::toplamDizmeSayaci() > dizme);   // yalnız gelen bölüm dizildi (ve sayıldı)
        d->kapat();
    }

    // Ruling A3-44 (T14 I-1): `taranmis` bir okuma oturumu boyunca sabittir. Son büyümede kitap taranmış çıksa da
    // açık oturumda gelen bölüm de denetlenemedi işaretiyle dizilir, `taranmis` ve kitapDegisti değişmez; ardından gelen
    // ayar değişimi (aynı kutu, yalnız tema) yeniden dizgiyi başlatmaz ya da işaretleri birden silmez. Yeni değer
    // yalnız sonraki açılışta etkir.
    void pdf_buyumede_taranmis_oturumda_sabit()
    {
        QTemporaryDir kok;
        const QString yer = kok.path() + u'/' + PDF_KITABI;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), yer));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        QVERIFY(!d->taranmis());
        QVERIFY(d->bolumBekliyor(1));
        // Son büyüme: bütün bölümler hazır, sunucu kitabı taranmış buldu.
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), yer));
        QVERIFY(paketiDegistir(yer, [](QJsonObject& kok) {
            QJsonObject meta = kok.value(u"meta").toObject();
            QJsonObject denetim = meta.value(u"denetim").toObject();
            denetim.insert(u"taranmis"_s, true);
            meta.insert(u"denetim"_s, denetim);
            kok.insert(u"meta"_s, meta);
        }));
        k->kitaplarimUnut(PDF_KITABI);
        QVERIFY(k->pdfBilgisi(PDF_KITABI).taranmis);
        QSignalSpy kitapDegisti(d.get(), &OkuyucuDenetleyici::kitapDegisti);
        d->paketBuyudu(PDF_KITABI);
        QTRY_VERIFY_WITH_TIMEOUT(!d->bolumBekliyor(1), 10000);
        QVERIFY(bekle(*d));
        QVERIFY(!d->taranmis());
        QCOMPARE(kitapDegisti.size(), 0);
        // Gelen 2. bölüm (PDF sayfa 5–6; 6 denetlenemedi) oturumun kuralıyla dizilir.
        d->konumaGit(1, 0);
        QVERIFY(bekle(*d, true));   // sayım da biter: aşağıdaki dizme sayacı arka plandaki sayımı da sayar
        QCOMPARE(d->bolum(), 1);
        QCOMPARE(denetimIsaretleri(*d, 1, SayfaDenetimi::Denetlenemedi), 1);
        // Aynı ayarla ayar değişimi (kutuAyarla → ayarlarDegisti): yeniden dizgi yok.
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        d->kutuAyarla(TEK, {});
        QTest::qWait(400);   // DIZGI_BEKLEMESI_MS'den uzun
        QVERIFY(bekle(*d));
        QCOMPARE(Dizgici::toplamDizmeSayaci(), dizme);
        QCOMPARE(denetimIsaretleri(*d, 1, SayfaDenetimi::Denetlenemedi), 1);
        // Yalnız tema: kâğıt yeni renkte yeniden çizilir, işaretler yerinde kalır.
        const int tema = Ayarlar::ornek()->okumaTemasi();
        Ayarlar::ornek()->okumaTemasiAyarla(tema == 1 ? 2 : 1);
        QTest::qWait(50);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 1);
        QCOMPARE(denetimIsaretleri(*d, 1, SayfaDenetimi::Denetlenemedi), 1);
        QVERIFY(!d->taranmis());
        Ayarlar::ornek()->okumaTemasiAyarla(tema);
        QVERIFY(bekle(*d));
        // Sonraki açılış: taranmış kitapta denetlenemedi işareti çizilmez.
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        QVERIFY(d->taranmis());
        d->konumaGit(1, 0);
        QVERIFY(bekle(*d));
        QCOMPARE(denetimIsaretleri(*d, 1, SayfaDenetimi::Denetlenemedi), 0);
        d->kapat();
    }

    // T14 m3: büyüme okurun o an süren gezintisini ezmez. Okur bekleyen 4. bölümdeyken 1. bölüme gidiyor (bölüm daha
    // yüklenirken) ve tam o sırada 4. bölüm gelir: okur gitmek istediği 1. bölüme varır, geri çekilmez.
    void pdf_buyume_suren_gezintiyi_ezmez()
    {
        QTemporaryDir kok;
        const QString yer = kok.path() + u'/' + PDF_KITABI;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), yer));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        d->konumaGit(3, 0);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 3);
        QVERIFY(d->bekliyor());
        QVERIFY(!d->okunanBolum(0));   // uzak bölüm bellekte değil: gidiş yükleme bekler
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), yer));
        k->kitaplarimUnut(PDF_KITABI);
        d->paketBuyudu(PDF_KITABI);
        // Yeni paketin bilgisi işte okunsun; sonucu olay döngüsünde beklerken okur gezinir.
        QThread::msleep(400);
        d->konumaGit(0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!d->bolumBekliyor(3), 10000);
        QVERIFY(bekle(*d));
        QCOMPARE(d->bolum(), 0);
        QVERIFY(!d->bekliyor());
        d->kapat();
    }

    // T14 m3: büyümede gösterilen bekleyen bölümün metni yüklenene dek ekran boş kâğıda düşmez: yapı "hazır" dese de
    // eski (boş) görünüm ekrandayken bölüm bekliyor sayılır (katman kalır, konum yazılmaz).
    // Bölüm işi `.then` bağlanmadan biterse (yoğun makine) Qt devamı hemen çağırır, aralık yaşanmaz: senaryo yinelenir.
    void pdf_buyume_bos_aralik_yok()
    {
        int aralik = 0;
        for (int deneme = 0; deneme < 10 && aralik == 0; ++deneme) {
            buyumeAraligi(aralik);
            if (QTest::currentTestFailed())
                return;
        }
        QVERIFY(aralik > 0);   // aralık gerçekten yaşandı (yapı yeni, görünüm eski)
    }

    // T14 m2: bölüm sayısı değişen büyüme (biçim beklemez ama servis büyüme saydıysa) yok sayılmaz: yapı yeniden
    // kurulur, kitap kapanmaz, okur aynı bölümde aynı üst satırda kalır (yeniden dizgi gibi; konum yazılmaz).
    void pdf_buyume_bolum_sayisi_degisirse_yeniden_kurulur()
    {
        QTemporaryDir kok;
        const QString yer = kok.path() + u'/' + PDF_KITABI;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), yer));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        // 1. bölümün (hazır) ortasında: sayfa 2'nin işaretinden sonraki satır en üstte.
        const OkunanBolumP bir = d->okunanBolum(0);
        int ikinci = -1;
        for (const Sayfa& s : bir->bolum->sayfalar)
            for (const Blok& b : s.bloklar)
                if (b.tur == BlokTuru::SayfaIsareti && b.kaynakSayfa == 2)
                    ikinci = b.bas();
        QVERIFY(ikinci > 0);
        d->kaydirmaAyarla(bir->sayfalar.first().hamUstu(ikinci) + 1);
        QVERIFY(bekle(*d));
        const int ust = d->ustSatirHami();
        const qreal kaydirma = d->kaydirma();
        QVERIFY(ust >= ikinci);
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);   // okurun kaydırması yazıldı (400 ms)
        QCOMPARE(d->icindekiler().size(), 4);
        // Yeni paket: bütün bölümler hazır ve sonda henüz dönüştürülmemiş beşinci bir bölüm.
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), yer));
        QVERIFY(paketiDegistir(yer, [](QJsonObject& kok) {
            QJsonObject meta = kok.value(u"meta").toObject();
            meta.insert(u"durum"_s, u"donusturuluyor"_s);
            meta.insert(u"kaynakSayfaSayisi"_s, 13);
            meta.insert(u"pageCount"_s, 5);
            meta.insert(u"endPage"_s, 5);
            QJsonArray durum = meta.value(u"bolumDurumu").toArray();
            durum.append(u"bekliyor"_s);
            meta.insert(u"bolumDurumu"_s, durum);
            QJsonArray ozet = meta.value(u"metinOzetleri").toArray();
            ozet.append(QJsonValue::Null);
            meta.insert(u"metinOzetleri"_s, ozet);
            kok.insert(u"meta"_s, meta);
            QJsonArray toc = kok.value(u"toc").toArray();
            toc.append(QJsonObject{{u"id"_s, u"t5"_s}, {u"title"_s, u"Ek"_s}, {u"pageNumber"_s, 5}, {u"depth"_s, 1},
                                   {u"children"_s, QJsonArray()}, {u"kaynakSayfa"_s, 13}});
            kok.insert(u"toc"_s, toc);
        }));
        k->kitaplarimUnut(PDF_KITABI);
        QCOMPARE(k->pdfBilgisi(PDF_KITABI).bekleyen.size(), 5);
        u.konumlar.clear();
        QSignalSpy kapandi(d.get(), &OkuyucuDenetleyici::kitapKapandi);
        // A3 genel denetim M1 (T14 n1): bölüm sayısı QML'e bildirilir (çift sayfa kaydırıcısı "Bölüm x / 5").
        const QMetaProperty sayiOzelligi =
            d->metaObject()->property(d->metaObject()->indexOfProperty("bolumSayisi"));
        QVERIFY(sayiOzelligi.hasNotifySignal());
        QSignalSpy sayi(d.get(), sayiOzelligi.notifySignal());
        QCOMPARE(d->bolumSayisi(), 4);
        // M7: günlüğe kitabın kimliği (dosya özetinin öneki: hangi kitabın okunduğunu gösterir) yazılmaz.
        static QMutex gunlukKilidi;
        static QStringList gunluk;
        gunluk.clear();
        QLoggingCategory::setFilterRules(u"kelam.*=true"_s);
        const auto oncekiIsleyici = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& m) {
            QMutexLocker kilit(&gunlukKilidi);
            gunluk << m;
        });
        auto gunluguBirak = qScopeGuard([&] {
            qInstallMessageHandler(oncekiIsleyici);
            QLoggingCategory::setFilterRules(QString());
        });
        d->paketBuyudu(PDF_KITABI);
        QTRY_COMPARE_WITH_TIMEOUT(d->icindekiler().size(), 5, 10000);
        QVERIFY(bekle(*d));
        gunluguBirak.dismiss();
        qInstallMessageHandler(oncekiIsleyici);
        QLoggingCategory::setFilterRules(QString());
        {
            QMutexLocker kilit(&gunlukKilidi);
            const auto buyume = [](const QString& m) { return m.contains(u"büyüdü"); };
            QVERIFY2(std::any_of(gunluk.cbegin(), gunluk.cend(), buyume), qPrintable(gunluk.join(u'\n')));
            for (const QString& m : std::as_const(gunluk))
                QVERIFY2(!m.contains(PDF_KITABI), qPrintable(m));
        }
        QCOMPARE(d->bolumSayisi(), 5);
        QVERIFY(sayi.size() >= 1);
        QCOMPARE(kapandi.size(), 0);
        QCOMPARE(d->kitap(), PDF_KITABI);
        QCOMPARE(d->bolum(), 0);
        QCOMPARE(d->ustSatirHami(), ust);
        QCOMPARE(d->kaydirma(), kaydirma);
        QVERIFY(!d->bolumBekliyor(1));
        QVERIFY(d->bolumBekliyor(4));
        QTest::qWait(600);
        QVERIFY(u.konumlar.isEmpty());   // büyüme okurun gidişi değil
        d->kapat();
    }

    // Anytype Aşama 1 Task 3: bir sayfa kesintisiz ≥ 10 sn görününce bölüm okunmuş sayılır (sanal saat; 1 sn'lik
    // zamanlayıcı gerçek). 9 sn → kayıt yok, 10 sn → bir kayıt; aynı sayfada beklemek ikinci kayıt üretmez.
    void okunan_bolum_on_saniyede()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const int bolum = d->bolum();
        u.saat += 9000;
        QTest::qWait(1100);
        QVERIFY(u.okunanlar.isEmpty());
        u.saat += 1000;
        QTest::qWait(1100);
        QCOMPARE(u.okunanlar.size(), 1);
        QCOMPARE(u.okunanlar.first().kitap, SOZLER);
        QCOMPARE(u.okunanlar.first().bolum, bolum);
        u.saat += 30000;
        QTest::qWait(1100);
        QCOMPARE(u.okunanlar.size(), 1);
        d->kapat();
    }

    // Boşta (10 dk etkinliksiz) görünüm okuma sayılmaz: sanal saat atlar, kayıt yok; etkinlikle sayfa yeniden sayılır.
    void okunan_bolum_bostayken_sayilmaz()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        u.saat += OkumaOturumu::BOSTA_MS + 1000;   // başında kimse yok (zamanlayıcı bu arada tetiklenmedi)
        QTest::qWait(1100);
        QVERIFY(u.okunanlar.isEmpty());
        d->etkinlik();   // okur döndü
        QTest::qWait(1100);
        QVERIFY(u.okunanlar.isEmpty());
        u.saat += 10000;
        QTest::qWait(1100);
        QCOMPARE(u.okunanlar.size(), 1);
        d->kapat();
    }

    // Sayfa değişince süre sıfırlanır; pasif pencere ve kaydetmeyen kip sayılmaz.
    void okunan_bolum_sayfa_degisince_pasifken_ve_kaydetmeyen_kipte_sayilmaz()
    {
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        u.saat += 6000;
        d->sonraki();
        QVERIFY(bekle(*d));
        u.saat += 6000;   // ilk sayfada 6 sn + ikincide 6 sn: hiçbiri 10 sn değil
        QTest::qWait(1100);
        QVERIFY(u.okunanlar.isEmpty());
        d->uygulamaEtkin(false);
        QTest::qWait(1100);   // bir tık: kapı yoksa izleme burada başlardı
        u.saat += 60000;
        QTest::qWait(1100);
        QVERIFY(u.okunanlar.isEmpty());
        d->uygulamaEtkin(true);
        d->kaydetmeDegisti(false);
        QTest::qWait(1100);
        u.saat += 60000;
        QTest::qWait(1100);
        QVERIFY(u.okunanlar.isEmpty());
        d->kapat();
        QVERIFY(u.okunanlar.isEmpty());
    }

    // Aşama 3 Görev 6: pencere pasifleşince açık kitap, yazımlarından sonra bir kez bildirilir (Anytype'a okuma kısması
    // kalkar); etkinleşme ve kitapsız okuyucu bildirmez.
    void pasiflesince_acik_kitap_bildirilir()
    {
        Uclar u;
        auto d = denetleyici(u);
        QSignalSpy pasif(d.get(), &OkuyucuDenetleyici::okumaPasiflesti);
        qsizetype yazilmis = -1;
        connect(d.get(), &OkuyucuDenetleyici::okumaPasiflesti, this, [&] { yazilmis = u.oturumlar.size(); });
        d->uygulamaEtkin(false);
        d->uygulamaEtkin(true);
        QCOMPARE(pasif.size(), 0);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        u.saat += 60000;
        d->uygulamaEtkin(false);
        QCOMPARE(pasif.size(), 1);
        QCOMPARE(pasif[0][0].toString(), SOZLER);
        QCOMPARE(yazilmis, 1);
        d->uygulamaEtkin(true);
        QCOMPARE(pasif.size(), 1);
        d->kapat();
        QCOMPARE(pasif.size(), 1);
    }

    // Uygulamanın okuyucusu ikisini de AnytypeVekili::kitapKapandi'ya bağlar; başka kitap açmak öncekini kapatır.
    void kapanis_ve_pasiflesme_anytypea_bildirilir()
    {
        QStringList cagrilar;
        AnytypeVekili* v = AnytypeVekili::ornek();
        v->sinamaKancasi([&](const QString& ad, const QString& arguman) { cagrilar << ad + u':' + arguman; });
        auto geriAl = qScopeGuard([v] { v->sinamaKancasi({}); });
        OkuyucuDenetleyici d;
        d.kutuAyarla(TEK, {});
        d.ac(SOZLER);
        QVERIFY(bekle(d));
        d.uygulamaEtkin(false);
        QCOMPARE(cagrilar, QStringList{u"kitapKapandi:"_s + SOZLER});
        d.uygulamaEtkin(true);
        d.ac(LEMALAR);
        QCOMPARE(cagrilar, (QStringList{u"kitapKapandi:"_s + SOZLER, u"kitapKapandi:"_s + SOZLER}));
        QVERIFY(bekle(d));
        d.kapat();
        QCOMPARE(cagrilar.size(), 3);
        QCOMPARE(cagrilar.last(), u"kitapKapandi:"_s + LEMALAR);
    }

    // Genel denetim I1: üstüne başka kitap açılan okuma ekranı okunmuyor. Örtülürken o ana dek okunan yazılır; örtülüyken
    // geçen süre, pencereye dönüşler ve kapanış ona süre, bölüm ya da son okuma yazmaz. Geri dönülünce kaldığı yerden sayar.
    void ortulu_okuma_ekranina_sure_yazilmaz()
    {
        sinama::kulliyatGerek();
        Uclar ua, ub;
        ua.sonOkumaUcu = true;
        auto a = denetleyici(ua);
        auto b = denetleyici(ub);
        QSignalSpy durum(a.get(), &OkuyucuDenetleyici::okumaDurumuDegisti);
        const auto ilerlet = [&](qint64 ms) { ua.saat += ms; ub.saat += ms; };
        a->kutuAyarla(TEK, {});
        b->kutuAyarla(TEK, {});
        a->ac(SOZLER);
        QVERIFY(bekle(*a));
        ilerlet(60000);
        a->ustteAyarla(false);   // B, A'nın üstüne açılıyor
        QCOMPARE(ua.oturumlar.size(), 1);
        QCOMPARE(ua.oturumlar[0].son - ua.oturumlar[0].bas, 60000);
        QCOMPARE(ua.sonOkumalar.size(), 1);
        QVERIFY(!a->canliOkuma());
        QCOMPARE(durum.size(), 1);
        b->ac(LEMALAR);
        QVERIFY(bekle(*b));
        const qsizetype okunanA = ua.okunanlar.size();   // örtülürken bir dakikadır görünen bölüm (varsa)
        for (int i = 0; i < 3; ++i) {   // B okunurken pencere değiştirilip dönülüyor
            ilerlet(120000);
            a->uygulamaEtkin(false);
            b->uygulamaEtkin(false);
            ilerlet(30000);
            a->uygulamaEtkin(true);
            b->uygulamaEtkin(true);
            QVERIFY(!a->canliOkuma());
            QVERIFY(b->canliOkuma());
        }
        QTest::qWait(1100);   // bölüm izleyicisinin tıkı
        ilerlet(15000);
        QTest::qWait(1100);
        QCOMPARE(ua.oturumlar.size(), 1);
        QCOMPARE(ua.sonOkumalar.size(), 1);
        QCOMPARE(ua.konumlar.size(), 0);
        QCOMPARE(ua.okunanlar.size(), okunanA);
        QCOMPARE(ub.oturumlar.size(), 3);
        b->kapat();
        // Geri dönülür: süre dönüş anından.
        a->ustteAyarla(true);
        QCOMPARE(durum.size(), 2);
        QVERIFY(a->canliOkuma());
        const qint64 donus = ua.saat;
        ilerlet(20000);
        a->etkinlik();
        a->kapat();
        QCOMPARE(ua.oturumlar.size(), 2);
        QCOMPARE(ua.oturumlar[1].bas, donus);
        QCOMPARE(ua.oturumlar[1].son, donus + 20000);
    }

    // Örtülü ekranda bekleyen bölümün metni gelince (paket büyüdü) süre başlamaz; ekran üste gelince başlar.
    void ortuluyken_buyume_sureyi_baslatmaz()
    {
        QTemporaryDir kok;
        QVERIFY(klasorKopyala(pdfFiksturu(u"kismi"_s), kok.path() + u'/' + PDF_KITABI));
        const auto k = std::make_shared<const Kulliyat>(ortakKulliyat()->kok(), kok.path());
        Uclar u;
        auto d = std::make_unique<OkuyucuDenetleyici>(k, u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d->kutuAyarla(TEK, {});
        d->ac(PDF_KITABI);
        QVERIFY(bekle(*d));
        d->sonraki();
        QVERIFY(bekle(*d));
        QVERIFY(d->bekliyor());
        d->ustteAyarla(false);
        const qsizetype oturum = u.oturumlar.size();
        QVERIFY(klasorKopyala(pdfFiksturu(u"tam"_s), kok.path() + u'/' + PDF_KITABI));
        k->kitaplarimUnut(PDF_KITABI);
        d->paketBuyudu(PDF_KITABI);
        QTRY_VERIFY_WITH_TIMEOUT(!d->bekliyor(), 10000);
        QVERIFY(bekle(*d));
        QVERIFY(!d->canliOkuma());
        u.saat += 60000;
        d->ustteAyarla(true);
        QVERIFY(d->canliOkuma());
        const qint64 donus = u.saat;
        u.saat += 20000;
        d->etkinlik();
        d->kapat();
        QCOMPARE(u.oturumlar.size(), oturum + 1);
        QCOMPARE(u.oturumlar.last().bas, donus);
    }

    // Örtülüyken kapanan (pencere kapandı) ekranın konumu örtülürken yazılmıştı: son okuma tarihi ilerlemez. İçindekiler'den
    // gidiş örtülüyken gelir: konum yazılır, oturum ekran üste gelince yeni bölümden başlar.
    void ortuluyken_kapanis_ve_gidis()
    {
        sinama::kulliyatGerek();
        Uclar u;
        u.sonOkumaUcu = true;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->ustteAyarla(false);
        QCOMPARE(u.oturumlar.size(), 1);
        u.saat += 30000;
        d->konumaGit(2, 0);
        QVERIFY(bekle(*d));
        QVERIFY(!d->canliOkuma());
        d->ustteAyarla(true);
        const qint64 donus = u.saat;
        QTRY_COMPARE(u.konumlar.size(), 1);
        u.saat += 10000;
        d->ustteAyarla(false);
        QCOMPARE(u.oturumlar.size(), 2);
        QCOMPARE(u.oturumlar[1].bas, donus);
        QCOMPARE(u.oturumlar[1].basBolum, 2);
        QCOMPARE(u.oturumlar[1].sonBolum, 2);
        const qsizetype konum = u.konumlar.size(), son = u.sonOkumalar.size();
        u.saat += 3600000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 2);
        QCOMPARE(u.konumlar.size(), konum);
        QCOMPARE(u.sonOkumalar.size(), son);
    }

    void oturum_pencere_pasifken_durur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        QSignalSpy kapandi(d.get(), &OkuyucuDenetleyici::kitapKapandi);
        d->kutuAyarla(TEK, {});
        const qint64 t0 = u.saat;
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        u.saat += 30000;
        d->sonraki();   // etkinlik
        u.saat += 30000;
        d->uygulamaEtkin(false);
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].kitap, SOZLER);
        QCOMPARE(u.oturumlar[0].bas, t0);
        QCOMPARE(u.oturumlar[0].son, t0 + 60000);
        u.saat += 600000;   // pasifken geçen süre sayılmaz
        d->uygulamaEtkin(true);
        u.saat += 10000;
        d->etkinlik();
        // Karar 5a: açıkken başka kitap açmak önceki oturumu yazar.
        d->ac(LEMALAR);
        QCOMPARE(u.oturumlar.size(), 2);
        QCOMPARE(u.oturumlar[1].kitap, SOZLER);
        QCOMPARE(u.oturumlar[1].son - u.oturumlar[1].bas, 10000);
        QCOMPARE(kapandi.size(), 1);
        QVERIFY(bekle(*d));
        u.saat += 20000;
        u.konumlar.clear();
        d->sonraki();
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 3);
        QCOMPARE(u.oturumlar[2].kitap, LEMALAR);
        QCOMPARE(u.oturumlar[2].son - u.oturumlar[2].bas, 20000);
        QCOMPARE(u.konumlar.size(), 1);
        QCOMPARE(kapandi.size(), 2);
        QCOMPARE(kapandi.last().first().toString(), LEMALAR);
        d->kapat();   // ikinci kapat bir şey yazmaz
        QCOMPARE(u.oturumlar.size(), 3);
        QCOMPARE(kapandi.size(), 2);
    }

    // Dipnotlu Pırlanta bölümünde metnin ortasındaki ve bir dipnotun içindeki konum her görünüm değişikliğinde görünen
    // sayfada kalır (liste sayfalamayı değiştirir, ofsetler değişmez).
    void gorunum_degisince_konum_korunur()
    {
        const QString kitapKimligi = u"herkul:pirlanta:asrin-getirdigi-tereddutler1-144"_s;
        const Bolum b = ortakKulliyat()->bolum(kitap(kitapKimligi), 1);
        int govde = -1, dipnot = -1;
        for (qsizetype i = b.sayfalar.size() / 2; i < b.sayfalar.size() && dipnot < 0; ++i)
            for (const Blok& k : b.sayfalar[i].bloklar) {
                if (k.tur == BlokTuru::Paragraf && govde < 0)
                    govde = (k.bas() + k.son()) / 2;
                if (k.tur == BlokTuru::Dipnot && k.son() - k.bas() > 20)
                    dipnot = (k.bas() + k.son()) / 2;
            }
        QVERIFY(govde > 0 && dipnot > govde);
        for (const int R : {govde, dipnot}) {
            init();
            Uclar u;
            auto d = denetleyici(u);
            d->kutuAyarla(QSizeF(660, 560), QSizeF(486, 560));
            Ayarlar::ornek()->kitapYazisiAyarla(2);
            Ayarlar::ornek()->puntoAyarla(19);
            d->ac(kitapKimligi);
            QVERIFY(bekle(*d));
            d->konumaGit(1, R);
            QVERIFY(bekle(*d));
            const auto kontrol = [&](const char* ne) {
                QVERIFY2(bekle(*d), ne);
                const bool sag = Ayarlar::ornek()->ciftSayfa() && icerir(d->sayfa(d->sira() + 1), R);
                const EkranSayfasi* s = d->sayfa(d->sira() + (sag ? 1 : 0));
                QVERIFY2(icerir(s, R), ne);
                QCOMPARE(d->bolum(), 1);
                if (!Ayarlar::ornek()->ciftSayfa()) {   // kaydırılan sayfada satırı da görünür
                    const qreal y = s->hamUstu(R);
                    QVERIFY2(y >= d->kaydirma() - 1 && y < d->kaydirma() + d->gorunumYuksekligi(), ne);
                }
            };
            kontrol("açılış");
            Ayarlar::ornek()->kitapYazisiAyarla(0);
            kontrol("Literata");
            Ayarlar::ornek()->puntoAyarla(27);
            kontrol("27");
            Ayarlar::ornek()->satirAyarla(2.15);
            kontrol("2.15");
            d->kutuAyarla(QSizeF(560, 560), QSizeF(486, 560));
            kontrol("560");
            Ayarlar::ornek()->ciftSayfaAyarla(true);
            kontrol("çift sayfa");
            Ayarlar::ornek()->okumaTemasiAyarla(1);
            kontrol("Sepya");
            if (QTest::currentTestFailed())
                return;
        }
    }

    // SayfaOgesi::noktadaki: dipnot işaretinin dikdörtgeni → notun metni (NotMetni) ve haptaki numara (Risale'de
    // işaret metinde "[1]"); metin numarayla başlıyorsa (Pırlanta: "1 Bkz.: …") numara metinden çıkar.
    void dipnot_metni_data()
    {
        QTest::addColumn<QString>("kitap");
        QTest::newRow("Sözler") << SOZLER;
        QTest::newRow("Kırık Testi") << u"herkul:pirlanta:kirik-testi1-kirik-testi-182"_s;
    }
    void dipnot_metni()
    {
        sinama::kulliyatGerek();
        QFETCH(QString, kitap);
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(kitap);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        pencere.resize(800, 700);
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        int bulundu = 0, ayrilan = 0;
        for (int i = 0; i < 38 && !bulundu; ++i) {
            oge.setSira(d->sira());
            const auto v = d->sayfaVerisi(d->sira());
            for (const EtkinAralik& e : v.sayfa().etkinler) {
                if (e.tur != EtkinAralik::Dipnot)
                    continue;
                const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(e.bas, e.son);
                QVERIFY(!r.isEmpty());
                const QVariantMap m = oge.noktadaki(r.first().center());
                QCOMPARE(m.value(u"tur"_s).toString(), u"dipnot"_s);
                const QString beklenen = dipnotMetni(*v.bolum->bolum, v.sayfa().basiliSira, e.deger);
                QVERIFY(!beklenen.isEmpty());
                static const QRegularExpression sayi(u"\\d+"_s);
                const QString numara = sayi.match(v.bolum->bolum->metin.mid(e.bas, e.son - e.bas)).captured();
                QVERIFY(!numara.isEmpty());
                QCOMPARE(m.value(u"numara"_s).toString(), numara);   // ayraçsız: pencerenin başlığı "DİPNOT 1"
                QVERIFY(m.value(u"html"_s).toString().startsWith(u"<p"_s));
                const bool ayir = beklenen.startsWith(numara + u' ');
                ayrilan += ayir;
                QCOMPARE(m.value(u"metin"_s).toString(), ayir ? beklenen.mid(numara.size() + 1) : beklenen);
                QVERIFY(oge.kelimeAt(r.first().center()).isEmpty());   // dipnot işareti önce gelir
                ++bulundu;
                break;
            }
            if (!bulundu)
                d->sonraki();
        }
        QVERIFY(bulundu);
        if (kitap != SOZLER)
            QCOMPARE(ayrilan, 1);   // Pırlanta notu numarasıyla başlar
        QCOMPARE(oge.noktadaki(QPointF(-5, -5)).value(u"tur"_s).toString(), QString());
    }

    // SayfaOgesi::kelimeAt (Review Focus: satır sonunda hecelenmiş kelime bütün alınır): bilinen kelimenin ortası →
    // kelime, bölüm aralığı, bağlam, konum (locator v2); hecelenmiş kelimenin ikinci yarısı → kelimenin tamamı;
    // boşluk ve sayfa dışı → boş harita.
    void kelime_dokunusu_sayfada()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QCOMPARE(d->koleksiyon(), u"risale"_s);
        QQuickWindow pencere;
        pencere.resize(800, 700);
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        const auto tireKomsusu = [](const QString& metin, int bas, int son) {
            return (bas > 0 && metin.at(bas - 1) == QChar(0x00AD)) || (son < metin.size() && metin.at(son) == QChar(0x00AD));
        };
        // Bölüm metninde bloklar ayırıcısız bitişir ("…Birinci SözBİSMİLLÂH"): desen eşleşmesi tek bloğun içinde olmalı.
        const auto blokIcinde = [](const Bolum& b, int bas, int son) {
            for (const Sayfa& s : b.sayfalar)
                for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
                    for (const Blok& k : *l)
                        if (k.bas() <= bas && son <= k.son())
                            return true;
            return false;
        };
        bool bilinen = false, heceli = false, bosluk = false;
        for (int i = 0; i < 60 && !(bilinen && heceli && bosluk); ++i) {
            oge.setSira(d->sira());
            const auto v = d->sayfaVerisi(d->sira());
            const Bolum& b = *v.bolum->bolum;
            auto it = kelimeDeseni().globalMatch(b.metin, v.sayfa().hamBas);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                const int bas = int(m.capturedStart()), son = int(m.capturedEnd());
                if (bas >= v.sayfa().hamSon)
                    break;
                const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son);
                if (r.isEmpty() || tireKomsusu(b.metin, bas, son) || !blokIcinde(b, bas, son))
                    continue;
                if (!bilinen && r.size() == 1 && m.capturedLength() >= 4) {
                    const QVariantMap k = oge.kelimeAt(r.first().center());
                    QCOMPARE(k.value(u"kelime"_s).toString(), m.captured());
                    QCOMPARE(k.value(u"bolum"_s).toInt(), b.sira);
                    QCOMPARE(k.value(u"bas"_s).toInt(), bas);
                    QCOMPARE(k.value(u"son"_s).toInt(), son);
                    const QString baglam = k.value(u"baglam"_s).toString();
                    QCOMPARE(baglam.mid(k.value(u"baglamOfseti"_s).toInt(), m.capturedLength()), m.captured());
                    QVERIFY(k.contains(u"anlam"_s));
                    const QJsonObject konum = QJsonDocument::fromJson(k.value(u"konumJson"_s).toString().toUtf8()).object();
                    QCOMPARE(konum.value(u"version"_s).toInt(), 2);
                    QCOMPARE(konum.value(u"textPosition"_s).toInt(), bas);
                    QCOMPARE(k.value(u"konumJson"_s).toString(), d->konumJsonu(b.sira, bas));
                    QCOMPARE(k.value(u"sinir"_s).toRectF(), r.first());
                    bilinen = true;
                }
                if (!heceli && r.size() >= 2 && r.at(1).top() > r.at(0).top()) {
                    const QVariantMap k = oge.kelimeAt(r.at(1).center());
                    QCOMPARE(k.value(u"kelime"_s).toString(), m.captured());
                    QCOMPARE(k.value(u"bas"_s).toInt(), bas);
                    QCOMPARE(k.value(u"son"_s).toInt(), son);
                    QCOMPARE(k.value(u"sinir"_s).toRectF(), r.at(0).united(r.at(1)));
                    heceli = true;
                }
                if (!bosluk && son < v.sayfa().hamSon && b.metin.at(son) == u' ') {
                    const QList<QRectF> sr = v.sayfa().araliginDikdortgenleri(son, son + 1);
                    if (sr.size() == 1 && sr.first().width() >= 2) {
                        QVERIFY(oge.kelimeAt(sr.first().center()).isEmpty());
                        bosluk = true;
                    }
                }
            }
            d->sonraki();
            QVERIFY(bekle(*d));
        }
        QVERIFY(bilinen);
        QVERIFY(heceli);
        QVERIFY(bosluk);
        QVERIFY(oge.kelimeAt(QPointF(-5, -5)).isEmpty());
    }

    // Dizgi kitabın vurgusuyla (Risale sıcak, Pırlanta mavi) ve okuma temasının renkleriyle kurulur; bölüm başı
    // sayfası bilinir (ekranın üst etiketi orada gizlenir).
    void kitap_ve_tema_renkleri_dizgide()
    {
        sinama::kulliyatGerek();
        const auto etiketRengi = [](const OkuyucuDenetleyici& d) {
            for (const auto& e : d.sayfaVerisi(d.sira()).sayfa().ekMetinler)
                return e.duzen->formats().first().format.foreground().color();
            return QColor();
        };
        Uclar u;
        auto d = denetleyici(u);
        SayfaOgesi oge;
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        QVERIFY(!oge.bolumBasi());
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->konumaGit(22, 0);
        QVERIFY(bekle(*d));
        oge.setSira(d->sira());
        QVERIFY(oge.bolumBasi());
        QCOMPARE(etiketRengi(*d), QColor(u"#AD5414"_s));
        // Temel renk gövdenindir: sayfa Sepya'da #443728 ile çizilir; dizgideki başlık da o temanın mürekkebidir.
        Ayarlar::ornek()->okumaTemasiAyarla(1);
        QVERIFY(bekle(*d));
        QCOMPARE(Tema::ornek()->sayfaRenkleri(d->risale()).yazi, QColor(u"#443728"_s));
        const QList<QTextLayout::FormatRange> f = d->sayfaVerisi(d->sira()).sayfa().parcalar.first().duzen->formats();
        QVERIFY(!f.isEmpty());
        QCOMPARE(f.first().format.foreground().color(), OkuyucuPaleti::al(1, true).murekkep);
        d->sonraki();
        oge.setSira(d->sira());
        QVERIFY(!oge.bolumBasi());
        Ayarlar::ornek()->okumaTemasiAyarla(0);
        d->ac(u"herkul:pirlanta:sonsuz-nur1-148"_s);
        QVERIFY(bekle(*d));
        QCOMPARE(etiketRengi(*d), QColor(u"#2D458E"_s));
    }

    // Kopyalanan alıntıda dizginin görünmez karakterleri (yumuşak tire, LRM, sözcük bağlayıcı) bulunmaz.
    void dizgi_isaretleri_silinir()
    {
        QCOMPARE(dizgiIsaretleriSil(u"es\u00ADmâ-\u2060i \u200E¹\u2028hüsnâ"_s), u"esmâ-i ¹ hüsnâ"_s);
    }

    // Lügat çizgisi: Risale'de anlamı olan her sözün altında, ayrıca bakılmış kelimelerde; kesişende bir kez. Dizgi işinde
    // hesaplanır. Bakılmış kelimenin noktasında tür "boya"dır.
    void lugat_cizgileri()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->boyamaKumesiAyarla({u"hikmet"_s, u"olan"_s});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        int anlamli = 0, bakilmis = 0, ikisi = 0;
        for (int i = 0; i < 40; ++i) {
            const auto v = d->sayfaVerisi(d->sira());
            const EkranSayfasi& s = v.sayfa();
            const QList<QLineF>& cizgiler = v.bolum->lugatCizgileri.at(v.alt);
            const auto& araliklar = v.bolum->boyaAraliklari.at(v.alt);
            // Her sözün her satır parçasının altında onu bütünüyle kapsayan tek çizgi var.
            const auto altiCizili = [&](int bas, int son) {
                const QString& m = v.bolum->bolum->metin;
                while (bas < son && m[bas].isSpace())
                    ++bas;
                while (bas < son && m[son - 1].isSpace())
                    --son;
                for (const QLineF& c : s.altCizgiler(bas, son)) {
                    const auto n = std::count_if(cizgiler.cbegin(), cizgiler.cend(), [&](const QLineF& x) {
                        return x.y1() == c.y1() && x.x1() < c.x2() - 0.01 && c.x1() + 0.01 < x.x2();
                    });
                    const bool kapsar = std::any_of(cizgiler.cbegin(), cizgiler.cend(), [&](const QLineF& x) {
                        return x.y1() == c.y1() && x.x1() <= c.x1() + 0.01 && c.x2() <= x.x2() + 0.01;
                    });
                    if (n != 1 || !kapsar)
                        return false;
                }
                return true;
            };
            for (const EtkinAralik& e : s.etkinler) {
                if (e.tur != EtkinAralik::Anlam)
                    continue;
                ++anlamli;
                QVERIFY2(altiCizili(e.bas, e.son), qPrintable(v.bolum->bolum->metin.mid(e.bas, e.son - e.bas)));
            }
            oge.setSira(d->sira());
            for (const auto& [bas, son] : araliklar) {
                const QString soz = katliAnahtar(v.bolum->bolum->metin.mid(bas, son - bas));
                QVERIFY(soz == u"hikmet"_s || soz == u"olan"_s);
                QVERIFY2(altiCizili(bas, son), qPrintable(soz));
                bool dipnotUstunde = false;
                for (const EtkinAralik& e : s.etkinler) {
                    dipnotUstunde = dipnotUstunde || (e.tur == EtkinAralik::Dipnot && e.bas < son && bas < e.son);
                    ikisi += e.tur == EtkinAralik::Anlam && e.bas < son && bas < e.son;
                }
                if (dipnotUstunde)
                    continue;
                ++bakilmis;
                const QVariantMap m = oge.noktadaki(s.araliginDikdortgenleri(bas, son).first().center());
                QCOMPARE(m.value(u"tur"_s).toString(), u"boya"_s);
                QCOMPARE(katliAnahtar(m.value(u"metin"_s).toString()), soz);
            }
            d->sonraki();
            QVERIFY(bekle(*d));
        }
        QVERIFY2(anlamli > 500 && bakilmis > 10 && ikisi > 0, qPrintable(u"%1 %2 %3"_s.arg(anlamli).arg(bakilmis).arg(ikisi)));
    }

    // Ayarlar › Bakılan kelimelerin altını çiz kapalıyken küme olsa da yalnız anlamı olan sözlerin altı çizilir; yeniden
    // dizgi sayfa konumunu korur.
    void boyama_ayari_kapaliyken_boyamaz()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->boyamaKumesiAyarla({u"olan"_s});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        // Anlamı olmayan bakılmış bir kelimenin ve anlamlı bir sözün altında çizgi var mı.
        const auto cizili = [&](bool bakilmis) {
            const auto v = d->sayfaVerisi(d->sira());
            const auto& cizgiler = v.bolum->lugatCizgileri.at(v.alt);
            const QString& metin = v.bolum->bolum->metin;
            const auto anlamda = [&](int ham) {
                return std::any_of(v.sayfa().etkinler.cbegin(), v.sayfa().etkinler.cend(), [ham](const EtkinAralik& e) {
                    return e.tur == EtkinAralik::Anlam && e.bas <= ham && ham < e.son;
                });
            };
            for (auto it = kelimeDeseni().globalMatch(metin, v.sayfa().hamBas); it.hasNext();) {
                const auto m = it.next();
                if (m.capturedStart() >= v.sayfa().hamSon)
                    break;
                const int bas = int(m.capturedStart());
                if (bakilmis ? (katliAnahtar(m.captured()) == u"olan"_s && !anlamda(bas)) : anlamda(bas)) {
                    const QLineF c = v.sayfa().altCizgiler(bas, int(m.capturedEnd())).value(0);
                    const QPointF orta = c.center();
                    return std::any_of(cizgiler.cbegin(), cizgiler.cend(), [&](const QLineF& x) {
                        return x.y1() == orta.y() && x.x1() < orta.x() && orta.x() < x.x2();
                    });
                }
            }
            return false;
        };
        bool boyali = false;
        for (int i = 0; i < 300 && !boyali; ++i) {
            boyali = cizili(true) && cizili(false);
            if (!boyali) {
                d->sonraki();
                QVERIFY(bekle(*d));
            }
        }
        QVERIFY(boyali);
        const int sira = d->sira(), bolum = d->bolum();
        const int hamBas = d->sayfaVerisi(sira).sayfa().hamBas;
        Ayarlar::ornek()->boyamaAyarla(false);
        QVERIFY(bekle(*d));
        {
            const auto v = d->sayfaVerisi(d->sira());
            QVERIFY(!cizili(true));
            QVERIFY(cizili(false));
            QVERIFY(v.bolum->boyaAraliklari.at(v.alt).isEmpty());
            QCOMPARE(d->bolum(), bolum);
            QCOMPARE(d->sira(), sira);
            QCOMPARE(v.sayfa().hamBas, hamBas);
        }
        // Yeniden açınca çizgi döner.
        Ayarlar::ornek()->boyamaAyarla(true);
        QVERIFY(bekle(*d));
        QVERIFY(cizili(true));
        QCOMPARE(d->sayfaVerisi(d->sira()).sayfa().hamBas, hamBas);
    }

    // --- okudukça solan renk (tasarım 2026-12-26 Okur Sunum §5) ---

    // Ayar ve adımlar yalnız süslerdir: bölüm yeniden dizilmez, metin düğümü kurulmaz. Kapalıyken sayfa bugünkü gibidir.
    void solma_yeniden_dizmez()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->boyamaKumesiAyarla({u"olan"_s, u"ve"_s, u"bir"_s});
        d->solmaAdimlariAyarla({{u"ve"_s, 2}, {u"bir"_s, 4}});
        d->ac(SOZLER, 3, 0, 0);
        QVERIFY(bekle(*d, true));
        const auto uygun = [&] {
            const auto v = d->sayfaVerisi(d->sira());
            const QStringList y = v.bolum->boyaYazilislari.at(v.alt);
            return y.contains(u"ve"_s) && y.contains(u"bir"_s) && y.contains(u"olan"_s);
        };
        for (int i = 0; i < 60 && !uygun(); ++i) {
            d->sonraki();
            QVERIFY(bekle(*d, true));
        }
        QVERIFY(uygun());
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());

        const auto once = d->sayfaVerisi(d->sira());
        QVERIFY(!once.solmali);
        QVERIFY(once.solma.isEmpty());
        const quint64 dizgi = Dizgici::toplamDizmeSayaci();
        QSignalSpy solma(d.get(), &OkuyucuDenetleyici::solmaDegisti), sayfa(d.get(), &OkuyucuDenetleyici::sayfaDegisti);
        d->solmaAdimlariAyarla({{u"ve"_s, 3}, {u"bir"_s, 4}});
        QCOMPARE(solma.size(), 0);   // ayar kapalı: çizilecek bir şey yok
        Ayarlar::ornek()->solmaAyarla(true);
        QCOMPARE(solma.size(), 1);
        const auto v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.bolum, once.bolum);
        QVERIFY(v.solmali);
        const auto adimlari = [&](const OkuyucuDenetleyici::SayfaVerisi& sv) {
            QHash<QString, int> l;   // yazılış → çizilen adım; kutular kelimenin dikdörtgenleri
            qsizetype i = 0;
            const auto& araliklar = sv.bolum->boyaAraliklari.at(sv.alt);
            for (qsizetype k = 0; k < araliklar.size(); ++k) {
                const QString y = sv.bolum->boyaYazilislari.at(sv.alt).at(k);
                const int adim = sv.solma.value(i).adim;
                if (adim == 4) {
                    const QRectF isaret = sv.solma.at(i++).kutu;
                    const QList<QLineF> alt = sv.sayfa().altCizgiler(araliklar[k].first, araliklar[k].second);
                    const bool altinda = std::ranges::any_of(alt, [&](const QLineF& c) {
                        return c.y1() == isaret.top() && c.x1() <= isaret.left() + 0.5 && isaret.right() <= c.x2() + 0.5;
                    });
                    if (!altinda || isaret.height() != 2 || isaret.width() > 12)
                        return QHash<QString, int>{{u"işaret yerinde değil: "_s + y, -1}};
                } else {
                    // Dolgu yazının boyundadır: satır kutusunun içinde, kelimenin altındaki çizgiye değmez.
                    const QList<QLineF> alt = sv.sayfa().altCizgiler(araliklar[k].first, araliklar[k].second);
                    for (const QRectF& r : sv.sayfa().araliginDikdortgenleri(araliklar[k].first, araliklar[k].second)) {
                        const SolmaCizimi c = sv.solma.value(i++);
                        const bool deger = std::ranges::any_of(alt, [&](const QLineF& l) {
                            return l.y1() < c.kutu.bottom() && c.kutu.top() < l.y1() && l.x1() < c.kutu.right() && c.kutu.left() < l.x2();
                        });
                        if (c.adim != adim || deger || c.kutu.left() != r.left() || c.kutu.width() != r.width() || !r.contains(c.kutu)
                            || c.kutu.height() < r.height() / 2)
                            return QHash<QString, int>{{u"kutu yerinde değil: "_s + y, -1}};
                    }
                }
                l.insert(y, adim);
            }
            return i == sv.solma.size() ? l : QHash<QString, int>{{u"fazla kutu"_s, -1}};
        };
        QCOMPARE(adimlari(v), (QHash<QString, int>{{u"olan"_s, 0}, {u"ve"_s, 3}, {u"bir"_s, 4}}));
        d->solmaAdimlariAyarla({{u"olan"_s, 1}});
        QCOMPARE(solma.size(), 2);
        QCOMPARE(adimlari(d->sayfaVerisi(d->sira())), (QHash<QString, int>{{u"olan"_s, 1}, {u"ve"_s, 0}, {u"bir"_s, 0}}));
        d->solmaAdimlariAyarla({{u"olan"_s, 1}});   // aynısı: iş yok
        QCOMPARE(solma.size(), 2);
        // Risale'nin anlam çizgisi solmaz; bakılmış kelimenin kesiği anlam çizgileri arasında değildir.
        const auto& anlam = v.bolum->anlamCizgileri.at(v.alt);
        QVERIFY(anlam.size() < v.bolum->lugatCizgileri.at(v.alt).size());
        const bool anlamli = std::ranges::any_of(v.sayfa().etkinler, [](const EtkinAralik& e) { return e.tur == EtkinAralik::Anlam; });
        QCOMPARE(!anlam.isEmpty(), anlamli);
        Ayarlar::ornek()->solmaAyarla(false);
        QVERIFY(!d->sayfaVerisi(d->sira()).solmali);
        QTest::qWait(400);   // dizgi ertelemesi dolsa da
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci(), dizgi);
        QCOMPARE(d->sayfaVerisi(d->sira()).bolum, once.bolum);
        QCOMPARE(sayfa.size(), 0);
    }

    // Sayfa süresi dolunca, bırakılınca bildirilir; yalnız görülen kısımdaki bakılmış kelimeler, UTC günüyle.
    void sayfa_okununca_gorulen_kelimeler()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->solmaAyarla(true);
        d->kutuAyarla(QSizeF(632, 200), {});
        d->boyamaKumesiAyarla({u"ve"_s, u"bir"_s, u"olan"_s, u"bu"_s, u"o"_s, u"ile"_s, u"gibi"_s, u"hem"_s, u"ki"_s, u"her"_s});
        d->ac(SOZLER, 3, 0, 0);
        QVERIFY(bekle(*d));
        const qint64 gun = u.saat / 86'400'000;
        const auto kelimeler = [&](qreal ilk, qreal son) {   // [ilk, son] kaydırmaları arasında görülenler
            const auto v = d->sayfaVerisi(d->sira());
            const int bas = v.sayfa().gorunenAralik(ilk, 200).first, bit = v.sayfa().gorunenAralik(son, 200).second;
            QSet<QString> l;
            for (qsizetype k = 0; k < v.bolum->boyaAraliklari.at(v.alt).size(); ++k)
                if (const auto [a, b] = v.bolum->boyaAraliklari.at(v.alt).at(k); a < bit && bas < b)
                    l.insert(v.bolum->boyaYazilislari.at(v.alt).at(k));
            return l;
        };
        for (int i = 0; i < 40 && (kelimeler(0, 0).isEmpty() || kelimeler(0, 0) == kelimeler(0, 100)
                                   || kelimeler(0, 100) == kelimeler(0, 1e6)); ++i) {
            d->sonraki();
            QVERIFY(bekle(*d));
        }
        QVERIFY(!kelimeler(0, 0).isEmpty() && kelimeler(0, 0) != kelimeler(0, 100) && kelimeler(0, 100) != kelimeler(0, 1e6));
        QVERIFY(u.okunanSayfalar.isEmpty());   // hızlı çevirme saymaz
        const auto kume = [](const QStringList& l) { return QSet<QString>(l.begin(), l.end()); };

        const QSet<QString> ustte = kelimeler(0, 0), ikisi = kelimeler(0, 100);
        u.saat += 900;   // süre dolmadı
        d->sonraki();
        QVERIFY(bekle(*d));
        QVERIFY(u.okunanSayfalar.isEmpty());
        d->onceki();
        QVERIFY(bekle(*d));
        u.saat += 60'000;
        d->etkinlik();
        QVERIFY(u.okunanSayfalar.isEmpty());   // yazım bırakılınca: renk göz önünde değişmez
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(u.okunanSayfalar.size(), 1);
        QCOMPARE(kume(u.okunanSayfalar.first().yazilislar), ustte);
        QCOMPARE(u.okunanSayfalar.first().yazilislar.size(), ustte.size());
        QCOMPARE(u.okunanSayfalar.first().gun, gun);

        // Geri dönülünce süre dolmuştur; kaydırınca görülenler de eklenir.
        d->onceki();
        QVERIFY(bekle(*d));
        d->kaydirmaAyarla(100);
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(u.okunanSayfalar.size(), 2);
        QCOMPARE(kume(u.okunanSayfalar.last().yazilislar), ikisi);

        // Kitap kapanınca da.
        d->onceki();
        QVERIFY(bekle(*d));
        d->kapat();
        QCOMPARE(u.okunanSayfalar.size(), 3);
        QCOMPARE(kume(u.okunanSayfalar.last().yazilislar), ikisi);
    }

    // Çift sayfada iki sayfa birlikte okunur.
    void cift_sayfa_birlikte_okunur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->solmaAyarla(true);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, CIFT);
        d->boyamaKumesiAyarla({u"ve"_s, u"bir"_s, u"olan"_s, u"bu"_s, u"o"_s, u"ile"_s, u"gibi"_s, u"hem"_s, u"ki"_s, u"her"_s});
        d->ac(SOZLER, 3, 0, 0);
        QVERIFY(bekle(*d));
        const auto kelimeler = [&](int i) {
            const auto v = d->sayfaVerisi(d->sira() + i);
            return v ? QSet<QString>(v.bolum->boyaYazilislari.at(v.alt).begin(), v.bolum->boyaYazilislari.at(v.alt).end()) : QSet<QString>();
        };
        for (int i = 0; i < 40 && (kelimeler(0).isEmpty() || (kelimeler(1) - kelimeler(0)).isEmpty()); ++i) {
            d->sonraki();
            QVERIFY(bekle(*d));
        }
        const QSet<QString> beklenen = kelimeler(0) | kelimeler(1);
        QVERIFY(beklenen != kelimeler(0));
        u.saat += 61'000;
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(u.okunanSayfalar.size(), 1);
        QCOMPARE(QSet<QString>(u.okunanSayfalar.first().yazilislar.begin(), u.okunanSayfalar.first().yazilislar.end()), beklenen);
    }

    void sayfa_suresi_durur_data()
    {
        QTest::addColumn<QString>("hal");
        for (const char* h : {"okunuyor", "solma kapalı", "boyama kapalı", "pencere geride", "başka ekran", "örtülü", "kaydetmeyen"})
            QTest::newRow(h) << QString::fromUtf8(h);
    }
    // Okunmayan sürede (biri bile varsa) süre işlemez; yalnız "okunuyor"da sayfa okunur.
    void sayfa_suresi_durur()
    {
        sinama::kulliyatGerek();
        QFETCH(QString, hal);
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar* a = Ayarlar::ornek();
        a->solmaAyarla(hal != u"solma kapalı"_s);
        a->boyamaAyarla(hal != u"boyama kapalı"_s);
        d->kutuAyarla(TEK, {});
        d->boyamaKumesiAyarla({u"ve"_s, u"bir"_s, u"olan"_s, u"bu"_s});
        d->ac(SOZLER, 3, 0, 0);
        QVERIFY(bekle(*d));
        if (hal != u"boyama kapalı"_s) {
            const auto v = d->sayfaVerisi(d->sira());
            QVERIFY(!v.bolum->boyaAraliklari.at(v.alt).isEmpty());
        }
        if (hal == u"pencere geride"_s)
            d->uygulamaEtkin(false);
        else if (hal == u"başka ekran"_s)
            d->ustteAyarla(false);
        else if (hal == u"örtülü"_s)
            d->sayfaOrtuluAyarla(true);
        else if (hal == u"kaydetmeyen"_s)
            d->kaydetmeDegisti(false);
        u.saat += 61'000;
        d->uygulamaEtkin(true);
        d->ustteAyarla(true);
        d->sayfaOrtuluAyarla(false);
        d->kaydetmeDegisti(true);
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(u.okunanSayfalar.size(), hal == u"okunuyor"_s ? 1 : 0);
    }

    // Gece yarısını ekranda geçiren dolmuş sayfa dünün gününe yazılır; süre yeni gün için baştan sayılır.
    void sayfa_suresi_gun_degisince()
    {
        sinama::kulliyatGerek();
        Uclar u;
        const qint64 gun = u.saat / 86'400'000;
        u.saat = (gun + 1) * 86'400'000 - 61'000;
        auto d = denetleyici(u);
        Ayarlar::ornek()->solmaAyarla(true);
        d->kutuAyarla(TEK, {});
        d->boyamaKumesiAyarla({u"ve"_s, u"bir"_s, u"olan"_s, u"bu"_s});
        d->ac(SOZLER, 3, 0, 0);
        QVERIFY(bekle(*d));
        u.saat += 60'500;
        d->sayfaOrtuluAyarla(true);
        d->sayfaOrtuluAyarla(false);
        u.saat += 1'000;
        d->sayfaOrtuluAyarla(true);
        d->sayfaOrtuluAyarla(false);
        QVERIFY(u.okunanSayfalar.isEmpty());
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(u.okunanSayfalar.size(), 1);
        QCOMPARE(u.okunanSayfalar.first().gun, gun);
        d->onceki();
        QVERIFY(bekle(*d));
        u.saat += 61'000;
        d->kapat();
        QCOMPARE(u.okunanSayfalar.size(), 2);
        QCOMPARE(u.okunanSayfalar.last().gun, gun + 1);
    }

    // Başında kimse olmayan pencere ertesi günü okunmuş yapmaz: boşta süre işlemez.
    void sayfa_suresi_bosta_durur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        const qint64 gun = u.saat / 86'400'000;
        auto d = denetleyici(u);
        Ayarlar::ornek()->solmaAyarla(true);
        d->kutuAyarla(TEK, {});
        d->boyamaKumesiAyarla({u"ve"_s, u"bir"_s, u"olan"_s, u"bu"_s});
        d->ac(SOZLER, 3, 0, 0);
        QVERIFY(bekle(*d));
        u.saat += OkumaOturumu::BOSTA_MS + 1;
        d->sayfaOrtuluAyarla(true);
        d->sayfaOrtuluAyarla(false);
        u.saat += 86'400'000;
        d->sayfaOrtuluAyarla(true);
        d->sayfaOrtuluAyarla(false);
        u.saat += 61'000;
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(u.okunanSayfalar.size(), 1);
        QCOMPARE(u.okunanSayfalar.first().gun, gun);
    }

    // Veri iş parçacığında, okuma modelinden (SozlukOzeti::boyamaKumesi): açılmış (TDV ya da Kubbealtı açılış toplamı
    // > 0) maddelere bağlı sözcüklerin boşluksuz katliAnahtar'ı ∪ o sözcüklerin bakışlarındaki boş olmayan
    // katliYazilis; silinenler ve açılmamış maddeler hariç.
    void boyama_kumesi_veri_isinde()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        {
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            const auto koy = [&](const QString& ns, const QString& key, const QJsonObject& doc, bool silindi = false) {
                depo.uzaktanUygula(Kayit{ns, key, silindi ? std::nullopt : std::optional(doc),
                                         u"1764600000000-0000-sinama01"_s, silindi, 1});
            };
            const auto acilis = [&](const QString& site, const QString& madde, int sayi) {
                koy(u"madde_acilis"_s, site + u':' + madde + u":sinama01"_s, {{u"sayi"_s, sayi}, {u"son"_s, 1}});
            };
            koy(u"sozcuk"_s, u"t1|k1"_s, {{u"gorunen"_s, u"Hikmet"_s}, {u"katliAnahtar"_s, u"hikmet"_s}});
            koy(u"sozcuk"_s, u"t2|k2"_s, {{u"katliAnahtar"_s, u"lisan ı hal"_s}});
            koy(u"sozcuk"_s, u"t3|k3"_s, {{u"katliAnahtar"_s, u"ihlas"_s}}, true);
            koy(u"sozcuk"_s, u"t4|"_s, {{u"katliAnahtar"_s, u""_s}});
            koy(u"sozcuk"_s, u"t5|k5"_s, {{u"katliAnahtar"_s, u"zaman"_s}});   // açılmamış
            koy(u"sozcuk"_s, u"t6|"_s, {{u"katliAnahtar"_s, u"mekan"_s}});     // açılış 0
            koy(u"sozcuk_bakis"_s, u"b1"_s, {{u"sozcuk"_s, u"t2|k2"_s}, {u"katliYazilis"_s, u"efkar ı"_s}});
            koy(u"sozcuk_bakis"_s, u"b2"_s, {{u"sozcuk"_s, u"t1|k1"_s}, {u"katliYazilis"_s, u" "_s}});
            koy(u"sozcuk_bakis"_s, u"b3"_s, {{u"sozcuk"_s, u"t5|k5"_s}, {u"katliYazilis"_s, u"zamanı"_s}});
            acilis(u"tdv"_s, u"t1"_s, 1);
            acilis(u"kubbealti"_s, u"k2"_s, 2);
            acilis(u"tdv"_s, u"t3"_s, 1);
            acilis(u"tdv"_s, u"t6"_s, 0);
        }
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy kume(vekil, &VeriVekili::boyamaKumesiDegisti);
        vekil->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(kume.size(), 1, 5000);
        QCOMPARE(vekil->boyamaKumesi(), (QSet<QString>{u"hikmet"_s, u"efkar ı"_s}));
        // Denetleyici vekilin kümesini izler (varsayılan kurucu).
        OkuyucuDenetleyici d;
        d.kutuAyarla(TEK, {});
        d.ac(SOZLER);
        QVERIFY(bekle(d));
        bool boyali = false;
        for (int i = 0; i < 60 && !boyali; ++i) {
            const auto v = d.sayfaVerisi(d.sira());
            boyali = !v.bolum->boyaAraliklari.at(v.alt).isEmpty();
            d.sonraki();
            QVERIFY(bekle(d));
        }
        QVERIFY(boyali);
        d.kapat();
        vekil->durdur();
    }

    // İnceleme 1: telefonun sayfa ortasındaki konumu açıp kapatmak onu masaüstü sayfasının başına çekmez. Açılış
    // inişi yazmaz; konum değişmediyse kapat() yazmaz; yeniden dizgi konum değişikliği sayılmaz; konumaGit ile
    // gelinen ham (sayfanın içindeyse) aynen yazılır.
    void acilip_kapaninca_konum_kaymaz()
    {
        const Bolum b8 = ortakKulliyat()->bolum(kitap(SOZLER), 8);
        const int ham = int(b8.metin.size() / 2) + 7;
        KitapDurumu kayitli;
        kayitli.konumJson = konum::olustur(b8, ham, konum::sayfaSirasi(b8, ham), int(b8.sayfalar.size()));
        kayitli.ilerleme = 0.25;
        Uclar u;
        u.durumlar.insert(SOZLER, kayitli);
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(icerir(d->sayfa(d->sira()), ham));
        QVERIFY(d->sayfa(d->sira())->hamBas < ham);   // sayfa ortası
        QTest::qWait(500);
        d->kutuAyarla(QSizeF(600, 540), {});   // yeniden dizgi: konum değişikliği değil
        QVERIFY(bekle(*d));
        QTest::qWait(500);
        QVERIFY(u.konumlar.isEmpty());   // açılış ve yeniden dizgi 400 ms'de yazmaz
        // Kapanış (Android saveAndPause gibi) her zaman yazar: konum değişmediyse kayıtlı konum ve ilerleme aynen
        // (yalnız lastReadTime ilerler).
        d->kapat();
        QCOMPARE(u.konumlar.size(), 1);
        QCOMPARE(u.konumlar[0].json, kayitli.konumJson);
        QCOMPARE(u.konumlar[0].ilerleme, 0.25);

        // Pencere pasifleşince de (Android onPause) aynı kural.
        u.konumlar.clear();
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->uygulamaEtkin(false);
        QCOMPARE(u.konumlar.size(), 1);
        QCOMPARE(u.konumlar[0].json, kayitli.konumJson);
        d->uygulamaEtkin(true);

        // konumaGit (ör. arama sonucu) ile gelinen ham sayfanın içindedir: o yazılır, sayfa başı değil; sonraki
        // kapanış aynı konumu yineler.
        u.konumlar.clear();
        d->konumaGit(8, ham + 40);
        QVERIFY(bekle(*d));
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);
        QCOMPARE(QJsonDocument::fromJson(u.konumlar[0].json.toUtf8()).object().value(u"textPosition"_s).toInt(), ham + 40);
        d->kapat();
        QCOMPARE(u.konumlar.size(), 2);
        QCOMPARE(u.konumlar[1].json, u.konumlar[0].json);
        QCOMPARE(u.konumlar[1].ilerleme, u.konumlar[0].ilerleme);

        // Kayıtlı konumu olmayan kitap: kapanışta açılış sayfasının konumu bir kez yazılır.
        u.konumlar.clear();
        u.durumlar.clear();
        d->ac(LEMALAR);
        QVERIFY(bekle(*d));
        const int ilkHam = d->sayfa(0)->hamBas;
        d->kapat();
        QCOMPARE(u.konumlar.size(), 1);
        QCOMPARE(u.konumlar[0].kitap, LEMALAR);
        QCOMPARE(QJsonDocument::fromJson(u.konumlar[0].json.toUtf8()).object().value(u"textPosition"_s).toInt(), ilkHam);
    }

    // Gerçek veri iş parçacığıyla: açıp sayfa çevirmeden kapatmak konumu değiştirmez, lastReadTime'ı ilerletir; ilk
    // kez açılan kitap kapanınca "Okumaya devam et"te görünür.
    void kapanis_son_okumayi_gunceller()
    {
        QTemporaryDir dizin;
        const Bolum b8 = ortakKulliyat()->bolum(kitap(SOZLER), 8);
        const int ham = int(b8.metin.size() / 2) + 7;
        const QString konumJson = konum::olustur(b8, ham, konum::sayfaSirasi(b8, ham), int(b8.sayfalar.size()));
        const qint64 eski = 1'700'000'000'000;
        {
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            depo.uzaktanUygula(Kayit{u"kitap"_s, SOZLER,
                                     QJsonObject{{u"readingProgress"_s, 0.25}, {u"locatorJson"_s, konumJson},
                                                 {u"lastReadTime"_s, eski}, {u"isFavorite"_s, false},
                                                 {u"rafta"_s, true}},
                                     u"1700000000000-0000-telefon001"_s, false, 1});
        }
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy yenilendi(vekil, &VeriVekili::kitapDurumlariYenilendi);
        vekil->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(yenilendi.size(), 1, 5000);
        KutuphaneModeli kutuphane(ortakKulliyat(), vekil);
        QTRY_VERIFY_WITH_TIMEOUT(kutuphane.yuklendi(), 10000);
        QCOMPARE(kutuphane.devam().value(u"kimlik"_s).toString(), SOZLER);
        {
            OkuyucuDenetleyici d;
            d.kutuAyarla(TEK, {});
            d.ac(SOZLER);
            QVERIFY(bekle(d));
            QSignalSpy degisti(vekil, &VeriVekili::kitapDurumuDegisti);
            d.kapat();
            QVERIFY(degisti.wait(5000));
        }
        const KitapDurumu sonra = vekil->kitapDurumlari().value(SOZLER);
        QCOMPARE(QJsonDocument::fromJson(sonra.konumJson.toUtf8()).object().value(u"textPosition"_s).toInt(), ham);
        QCOMPARE(sonra.konumJson, konumJson);
        QCOMPARE(sonra.ilerleme, 0.25);
        QVERIFY(sonra.sonOkuma > eski);

        // İlk kez açılan kitap (kaydı yok) kapanınca devam paneline gelir.
        {
            OkuyucuDenetleyici d;
            d.kutuAyarla(TEK, {});
            d.ac(LEMALAR);
            QVERIFY(bekle(d));
            QSignalSpy degisti(vekil, &VeriVekili::kitapDurumuDegisti);
            d.kapat();
            QVERIFY(degisti.wait(5000));
        }
        QVERIFY(vekil->kitapDurumlari().contains(LEMALAR));
        QTRY_COMPARE_WITH_TIMEOUT(kutuphane.devam().value(u"kimlik"_s).toString(), LEMALAR, 5000);
        vekil->durdur();
    }

    // Ruling 8a: sayfa değişmeden zorla yazım son okuma ucundan gider (depodaki güncel konum korunur); sayfa
    // değişince konum ucu.
    void zorla_yazim_son_okuma_ucundan()
    {
        const Bolum b8 = ortakKulliyat()->bolum(kitap(SOZLER), 8);
        const int ham = int(b8.metin.size() / 2) + 7;
        KitapDurumu kayitli;
        kayitli.konumJson = konum::olustur(b8, ham, konum::sayfaSirasi(b8, ham), int(b8.sayfalar.size()));
        kayitli.ilerleme = 0.25;
        Uclar u;
        u.sonOkumaUcu = true;
        u.durumlar.insert(SOZLER, kayitli);
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->uygulamaEtkin(false);
        d->uygulamaEtkin(true);
        d->kapat();
        QVERIFY(u.konumlar.isEmpty());
        QCOMPARE(u.sonOkumalar.size(), 2);
        QCOMPARE(u.sonOkumalar[1].kitap, SOZLER);
        QCOMPARE(u.sonOkumalar[1].json, kayitli.konumJson);   // yedek: kayıt yoksa yazılacak olan
        // Sayfa çevrilince konum ucu (yeni konum).
        u.sonOkumalar.clear();
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->sonraki();
        QVERIFY(bekle(*d));
        d->kapat();
        QVERIFY(u.sonOkumalar.isEmpty());
        QCOMPARE(u.konumlar.size(), 1);
        QVERIFY(u.konumlar[0].json != kayitli.konumJson);
    }

    // Ruling 8a uçtan uca (gerçek veri iş parçacığı + sahte sunucu): kitap açıkken telefondan daha yeni konum gelir;
    // sayfa çevirmeden kapatmak kayıtlı konumu uzak konum olarak bırakır, lastReadTime ilerler.
    void uzaktan_gelen_konum_kapanista_korunur()
    {
        QTemporaryDir dizin;
        const Bolum b8 = ortakKulliyat()->bolum(kitap(SOZLER), 8);
        const int ham1 = int(b8.metin.size() / 3), ham2 = int(b8.metin.size() * 2 / 3);
        const QString l1 = konum::olustur(b8, ham1, konum::sayfaSirasi(b8, ham1), int(b8.sayfalar.size()));
        const QString l2 = konum::olustur(b8, ham2, konum::sayfaSirasi(b8, ham2), int(b8.sayfalar.size()));
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& t) { return sunucu.istemci(t); });
        QSignalSpy yenilendi(vekil, &VeriVekili::kitapDurumlariYenilendi);
        vekil->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(yenilendi.size(), 1, 5000);
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, u"u1"_s);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        vekil->konumYaz(SOZLER, l1, 0.25);
        vekil->esitle(u"ilk"_s);
        QTRY_VERIFY_WITH_TIMEOUT(sunucu.kayit(u"kitap"_s, SOZLER).has_value(), 5000);
        {
            OkuyucuDenetleyici d;
            d.kutuAyarla(TEK, {});
            d.ac(SOZLER);
            QVERIFY(bekle(d));
            QVERIFY(icerir(d.sayfa(d.sira()), ham1));
            // Telefon okur (daha yeni HLC), masaüstü çeker; okur bu sırada sayfa çevirmez.
            const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
            QJsonObject tel = *sunucu.kayit(u"kitap"_s, SOZLER)->doc;
            tel.insert(u"locatorJson"_s, l2);
            tel.insert(u"readingProgress"_s, 0.5);
            tel.insert(u"lastReadTime"_s, simdi);
            sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, Hlc::bicim(simdi + 1000, 0, u"telefon01"_s));
            vekil->esitle(u"periyodik"_s);
            QTRY_COMPARE_WITH_TIMEOUT(vekil->kitapDurumlari().value(SOZLER).konumJson, l2, 5000);
            const qint64 uzakSonOkuma = vekil->kitapDurumlari().value(SOZLER).sonOkuma;
            QSignalSpy degisti(vekil, &VeriVekili::kitapDurumuDegisti);
            QTest::qWait(5);
            d.kapat();
            QVERIFY(degisti.wait(5000));
            const KitapDurumu sonra = vekil->kitapDurumlari().value(SOZLER);
            QCOMPARE(sonra.konumJson, l2);
            QCOMPARE(sonra.ilerleme, 0.5);
            QVERIFY(sonra.sonOkuma > 0);
            QVERIFY(sonra.sonOkuma != uzakSonOkuma);
        }
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // İnceleme 3: veri iş parçacığı bir eşitleme döngüsünde (ağ) beklerken kitap kapatılıp yeniden açılır: yeniden
    // açılış kuyruktaki son konumdan (iyimser önbellek) açar, eski konumdan değil.
    void dongu_beklerken_kapatip_acinca_son_konum()
    {
        QTemporaryDir dizin;
        const Bolum b8 = ortakKulliyat()->bolum(kitap(SOZLER), 8);
        const int ham1 = int(b8.metin.size() / 4), ham2 = int(b8.metin.size() * 3 / 4);
        const QString l1 = konum::olustur(b8, ham1, konum::sayfaSirasi(b8, ham1), int(b8.sayfalar.size()));
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        QSemaphore girdi, birak;
        std::atomic<bool> engelle{false};
        sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.cekIcinde = [&] {
                if (engelle) {
                    girdi.release();
                    birak.acquire();
                }
            };
        });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& t) { return sunucu.istemci(t); });
        QSignalSpy yenilendi(vekil, &VeriVekili::kitapDurumlariYenilendi);
        vekil->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(yenilendi.size(), 1, 5000);
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, u"u1"_s);
        vekil->onayVer();
        vekil->konumYaz(SOZLER, l1, 0.25);
        QTRY_COMPARE_WITH_TIMEOUT(vekil->kitapDurumlari().value(SOZLER).konumJson, l1, 5000);
        {
            OkuyucuDenetleyici d;
            d.kutuAyarla(TEK, {});
            d.ac(SOZLER);
            QVERIFY(bekle(d));
            QVERIFY(icerir(d.sayfa(d.sira()), ham1));
            engelle = true;
            vekil->esitle(u"engel"_s);
            QVERIFY(girdi.tryAcquire(1, 5000));   // veri iş parçacığı ağda bekliyor
            d.konumaGit(8, ham2);
            QVERIFY(bekle(d));
            d.kapat();   // yazım kuyrukta, döngünün arkasında
        }
        {
            OkuyucuDenetleyici d;
            d.kutuAyarla(TEK, {});
            d.ac(SOZLER);
            QVERIFY(bekle(d));
            QVERIFY2(icerir(d.sayfa(d.sira()), ham2), "yeniden açılış eski konumdan açtı");
            d.kapat();
        }
        engelle = false;
        birak.release();
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // Çift sayfada konumaGit sağ sayfadaki bir yere gelince yazılan konum o yerdir (sol sayfanın başı değil).
    void cift_sayfada_sag_sayfadaki_capa_yazilir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, CIFT);
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const EkranSayfasi sag = *d->sayfa(d->sira() + 3);   // ikinci çiftin sağı
        const int ham = sag.hamBas + 25;
        d->konumaGit(0, ham);
        QVERIFY(bekle(*d));
        QCOMPARE(d->sira(), 2);
        QVERIFY(icerir(d->sayfa(3), ham));
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);
        const QJsonObject j = QJsonDocument::fromJson(u.konumlar[0].json.toUtf8()).object();
        QCOMPARE(j.value(u"textPosition"_s).toInt(), ham);
        QCOMPARE(u.konumlar[0].ilerleme, konum::ilerleme(0, d->bolumSayisi(), sag.basiliSira, sag.basiliSayisi));
    }

    // İnceleme 2: macOS izleme dörtgeninde çevirmeden sonra gelen eylemsizlik (ScrollMomentum) olayları, sonraki
    // ScrollBegin'e dek yok sayılır (1 sn boyunca gelseler de tek çevirme).
    void izleme_dortgeni_eylemsizligi_tek_cevirme()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);   // dikey çevirme yalnız çift sayfada (tek sayfa: yatay_cevirme_...)
        d->kutuAyarla(TEK, CIFT);
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->tekerlek({}, {0, -10}, Qt::ScrollBegin);
        d->tekerlek({}, {0, -40}, Qt::ScrollUpdate);
        d->tekerlek({}, {0, -45}, Qt::ScrollUpdate);
        QCOMPARE(d->sira(), 2);
        d->tekerlek({}, {}, Qt::ScrollEnd);
        for (int i = 0; i < 20; ++i) {   // 1 sn boyunca eylemsizlik
            u.saat += 50;
            d->tekerlek({}, {0, -60}, Qt::ScrollMomentum);
        }
        QCOMPARE(d->sira(), 2);
        // Yeni hareket yine çevirir; çevirme olmayan hareketin eylemsizliği sayılır.
        u.saat += 50;
        d->tekerlek({}, {0, -20}, Qt::ScrollBegin);
        d->tekerlek({}, {0, -30}, Qt::ScrollUpdate);
        d->tekerlek({}, {}, Qt::ScrollEnd);
        QCOMPARE(d->sira(), 2);
        u.saat += 50;
        d->tekerlek({}, {0, -40}, Qt::ScrollMomentum);
        QCOMPARE(d->sira(), 4);
        u.saat += 300;
        d->tekerlek({}, {0, -90}, Qt::ScrollMomentum);
        QCOMPARE(d->sira(), 4);
    }

    // Notu kaynakta bulunmayan işaret ("?", Pırlanta'da 48): hapı çizilir ama basılmaz; el imleci ve vurgu yok.
    void notsuz_isaret_basilmaz()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(u"herkul:pirlanta:ilahi-davete-icabet-hac"_s);
        QVERIFY(bekle(*d));
        d->basiliSayfayaGit(36);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        const auto v = d->sayfaVerisi(d->sira());
        int notsuz = 0;
        for (const Hap& h : v.sayfa().haplar) {
            if (h.yazi->text() != u"?"_s)
                continue;
            ++notsuz;
            const QVariantMap m = oge.noktadaki(h.kutu.center());
            QCOMPARE(m.value(u"tur"_s).toString(), QString());
            QCOMPARE(m.value(u"hap"_s).toInt(), -1);
            QCOMPARE(m.value(u"kelime"_s).toBool(), false);
            QVERIFY(oge.kelimeAt(h.kutu.center()).isEmpty());
        }
        QVERIFY(notsuz >= 1);
    }

    // Düz metnin (arama sonucu) Arapçası her durumda Herkul Mushaf (gövdenin 1.3 katı).
    void duz_metnin_arapcasi_mushafla()
    {
        const QString metin = u"Bak: بِسْمِ اللّٰهِ الرَّحْمٰنِ ve <devamı> & son"_s;
        QTextDocument belge;
        belge.setHtml(mushafliHtml(metin, 17));
        QCOMPARE(belge.toPlainText(), metin);
        int arapca = 0, latin = 0;
        for (QTextBlock b = belge.begin(); b.isValid(); b = b.next()) {
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment f = it.fragment();
                const QString t = f.text();
                const bool ar = std::any_of(t.cbegin(), t.cend(), [](QChar c) { return arapcaKarakteri(c); });
                const QFont yazi = f.charFormat().font();
                if (ar) {
                    ++arapca;
                    QVERIFY2(yazi.families().contains(YaziTipleri::arapcaAilesi()), qPrintable(t));
                    QCOMPARE(yazi.pixelSize(), qRound(17 * 1.3));
                    for (QChar c : t)
                        QVERIFY2(arapcaKarakteri(c) || c.isSpace() || c.isMark(), qPrintable(t));
                } else if (!t.trimmed().isEmpty()) {
                    ++latin;
                    QVERIFY(!yazi.families().contains(YaziTipleri::arapcaAilesi()));
                }
            }
        }
        QVERIFY(arapca >= 1);
        QVERIFY(latin >= 2);
        QCOMPARE(mushafliHtml(u"yalnız <Latin>"_s, 17).contains(u"Mushaf"_s), false);
    }

    // İnceleme 4: içindekilerdeki "okunuyor" satırı üst başlıktaki kısımla aynıdır (aynı basılı sayfada başlayan
    // üst ve alt başlıkta da: Lem'alar s. 40 Üçüncü Lem'a ve Birinci Nükte).
    void icindekiler_ve_ust_baslik_ayni_kural()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(LEMALAR);
        QVERIFY(bekle(*d));
        for (int no : {40, 41, 48, 33, 27, 59}) {
            d->basiliSayfayaGit(no);
            QVERIFY(bekle(*d));
            const QVariantMap s = d->icindekiler().at(d->simdikiIcindekiler()).toMap();
            const QString ust = d->ustBaslik();
            const QString beklenen = s.value(u"derinlik"_s).toInt() > 0
                                         ? d->ustBaslik().section(u" · "_s, 0, 0) + u" · "_s + s.value(u"baslik"_s).toString()
                                         : s.value(u"baslik"_s).toString();
            QVERIFY2(ust == beklenen || (s.value(u"derinlik"_s).toInt() == 0 && ust.startsWith(beklenen)),
                     qPrintable(u"s. %1: %2 ≠ %3"_s.arg(no).arg(ust, beklenen)));
        }
        d->basiliSayfayaGit(40);
        QVERIFY(bekle(*d));
        QCOMPARE(d->ustBaslik(), u"Üçüncü Lem'a · Birinci Nükte"_s);
        QCOMPARE(d->icindekiler().at(d->simdikiIcindekiler()).toMap().value(u"baslik"_s).toString(), u"Birinci Nükte"_s);
    }

    // İnceleme 6: pencere pasifken okurun çevirmesi oturumu sürdürür (süre sayılır).
    void pasifken_cevirme_oturumu_surdurur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        u.saat += 60000;
        d->uygulamaEtkin(false);
        QCOMPARE(u.oturumlar.size(), 1);
        u.saat += 100000;   // pasif
        const qint64 t = u.saat;
        d->sonraki();   // ör. odaksız pencerede tekerlek
        u.saat += 30000;
        d->sonraki();
        u.saat += 10000;
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 2);
        QCOMPARE(u.oturumlar[1].bas, t);
        QCOMPARE(u.oturumlar[1].son, t + 40000);
    }

    // İnceleme 7: yeniden dizgi sürerken (boyut ya da tek/çift değişimi) kutuya uymayan eski sayfa çizilmez; sayfa
    // öğesi kırpar (sahne düğümünde: altta ve üstte kutuda, yanlarda seçili halkanın payıyla; piksel sınaması
    // tst_sayfa_cizimi::sayfa_altta_kirpilir).
    void kutuya_uymayan_sayfa_cizilmez()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        QVERIFY(oge.uyumlu());
        oge.setSize(QSizeF(486, 560));
        QVERIFY(!oge.uyumlu());
        d->kutuAyarla(QSizeF(486, 560), {});
        QVERIFY(bekle(*d));
        QVERIFY(oge.uyumlu());
        oge.setHeight(500);   // yalnız yükseklik: kırpılır, çizilir
        QVERIFY(oge.uyumlu());
    }

    // ---- Task 8b: tek sayfada bir basılı sayfa = bir görünüm, içinde dikey kaydırma, yana çevirme ----

    // Sayfanın satır yüksekliği (punto × satır) ve görünüm yüksekliği TEK.height.
    static qreal satirY() { return Ayarlar::ornek()->punto() * Ayarlar::ornek()->satir(); }

    // Bölümde görünümden uzun bir basılı sayfa bulup oraya gider (okurun gitmesi).
    static bool uzunSayfayaGit(OkuyucuDenetleyici& d, int bolum, qreal enAz)
    {
        d.konumaGit(bolum, 0);
        if (!bekle(d))
            return false;
        const auto v = d.sayfaVerisi(d.sira());
        for (const EkranSayfasi& e : v.bolum->sayfalar)
            if (e.yukseklik >= enAz) {
                d.konumaGit(bolum, e.hamBas);
                return bekle(d) && d.sayfa(d.sira())->hamBas == e.hamBas;
            }
        return false;
    }

    void tek_sayfada_basili_sayfa_basina_bir_gorunum()
    {
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        QVERIFY(d->kaydirmali());
        const Bolum b0 = ortakKulliyat()->bolum(kitap(SOZLER), 0);
        const auto v = d->sayfaVerisi(0);
        QCOMPARE(v.bolum->sayfalar.size(), b0.sayfalar.size());   // Birinci Söz'ün basılı sayfalarının hepsi dolu
        bool uzun = false;
        for (int i = 0; i < int(b0.sayfalar.size()); ++i) {
            const EkranSayfasi* s = d->sayfa(d->sira());
            QVERIFY(s);
            QCOMPARE(s->altSayisi, 1);
            QCOMPARE(s->basiliSira, i);
            QCOMPARE(d->basiliNo(), b0.sayfalar[i].no.value_or(0));
            QCOMPARE(d->icerikYuksekligi(), s->yukseklik);
            QCOMPARE(d->kaydirma(), 0.0);
            uzun = uzun || s->yukseklik > TEK.height();
            d->sonraki();
        }
        QVERIFY(uzun);
        QCOMPARE(d->bolum(), 1);
        QCOMPARE(d->gorunumYuksekligi(), TEK.height());
        // Kitap boyunca sayfa sayısı basılı sayfa sayısıdır (boş basılı sayfa görünüm vermez).
        int basili = 0;
        for (const BolumBilgisi& bb : ortakKulliyat()->bolumler(kitap(SOZLER)))
            basili += int(bb.sayfaNolari.size());
        QVERIFY(d->sayfaSayisi() <= basili && d->sayfaSayisi() > basili - 20);
        QCOMPARE(d->bolumSonu(), u"Bölümün sonuna %1 sayfa"_s.arg(d->sayfaVerisi(d->sira()).bolum->sayfalar.size() - 1));
    }

    void tek_sayfada_dikey_kaydirma()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 400));
        const int sira = d->sira();
        const qreal enCok = d->icerikYuksekligi() - TEK.height();
        QSignalSpy degisti(d.get(), &OkuyucuDenetleyici::kaydirmaDegisti);
        d->tekerlek({0, -120}, {});   // fare tekerleği: bir çentik üç satır
        QCOMPARE(d->kaydirma(), 3 * satirY());
        QVERIFY(d->kaydirmaYumusak());
        QCOMPARE(d->sira(), sira);
        QVERIFY(degisti.size() >= 1);
        d->tekerlek({0, 120}, {});
        QCOMPARE(d->kaydirma(), 0.0);
        d->tekerlek({0, 120}, {});   // üstte yukarı: yerinde kalır, önceki sayfaya geçmez
        QCOMPARE(d->kaydirma(), 0.0);
        QCOMPARE(d->sira(), sira);
        u.saat += 1000;
        d->tekerlek({0, -30}, {0, -50});   // izleme dörtgeni: piksel esas, yumuşatma yok
        QCOMPARE(d->kaydirma(), 50.0);
        QVERIFY(!d->kaydirmaYumusak());
        d->satirKaydir(1);   // ↓
        QCOMPARE(d->kaydirma(), 50 + satirY());
        d->satirKaydir(-1);
        QCOMPARE(d->kaydirma(), 50.0);
        d->ekranKaydir(1);   // Boşluk: görünüm eksi bir satır
        QCOMPARE(d->kaydirma(), std::min(enCok, 50 + TEK.height() - satirY()));
        // Sonda: tekerlek sayfa çevirmez (ipucu sinyali), sınırda durur.
        QSignalSpy dayandi(d.get(), &OkuyucuDenetleyici::sonaDayandi);
        for (int i = 0; i < 100; ++i)
            d->tekerlek({}, {0, -60});
        QCOMPARE(d->kaydirma(), enCok);
        QCOMPARE(d->sira(), sira);
        QVERIFY(d->sonda());
        QVERIFY(dayandi.size() >= 1);
        d->tekerlek({0, -120}, {});
        QCOMPARE(d->sira(), sira);
        // Boşluk sonda sonraki basılı sayfaya geçer, en üstte açar; Üst+Boşluk en üstte önceki sayfaya (en üstte).
        d->ekranKaydir(1);
        QCOMPARE(d->sira(), sira + 1);
        QCOMPARE(d->kaydirma(), 0.0);
        d->ekranKaydir(-1);
        QCOMPARE(d->sira(), sira);
        QCOMPARE(d->kaydirma(), 0.0);
        // Mutlak kaydırma (kaydırma çubuğu) sınırlanır.
        d->kaydirmaAyarla(-40);
        QCOMPARE(d->kaydirma(), 0.0);
        d->kaydirmaAyarla(1e6);
        QCOMPARE(d->kaydirma(), enCok);
        // Görünüm yükseldikçe sınır daralır; yeniden dizgi yok (yalnız genişlik dizgiye girer).
        // Bütün iş parçacıklarının sayacı: dizgi işçi iş parçacığında koşar (çağıranınki hep aynı kalırdı).
        QVERIFY(bekle(*d));
        QVERIFY(d->bosta(false));
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        d->kutuAyarla(QSizeF(TEK.width(), TEK.height() + 200), {});
        QVERIFY(d->bosta(false));
        QCOMPARE(d->kaydirma(), d->icerikYuksekligi() - TEK.height() - 200);
        QCOMPARE(Dizgici::toplamDizmeSayaci(), dizme);
    }

    void tek_sayfada_yatay_cevirme_sonraki_basili_sayfa()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 300));
        const int sira = d->sira();
        const int basili = d->sayfa(sira)->basiliSira;
        d->kaydirmaAyarla(200);
        u.saat += 1000;
        d->tekerlek({}, {-90, -10});   // sola sürükleme → sonraki basılı sayfa, en üstte
        QCOMPARE(d->sira(), sira + 1);
        QCOMPARE(d->sayfa(d->sira())->basiliSira, basili + 1);
        QCOMPARE(d->kaydirma(), 0.0);
        QVERIFY(!d->kaydirmaYumusak());   // sayfa değişimi canlandırılmaz
        u.saat += 300;
        d->tekerlek({}, {90, 5});   // sağa → önceki; telefondaki gibi en üstte açılır
        QCOMPARE(d->sira(), sira);
        QCOMPARE(d->kaydirma(), 0.0);
        u.saat += 300;
        d->tekerlek({-120, 0}, {});   // yatay tekerlek (eğik tekerlek) çentiği
        QCOMPARE(d->sira(), sira + 1);
        d->onceki();   // ← PgUp ve ekrandaki ok
        QCOMPARE(d->sira(), sira);
        d->sonraki();
        QCOMPARE(d->sira(), sira + 1);
        // Eylemsizlik koruması: yatay hareket çevirdiyse eylemsizliği (iki eksende de) sonraki harekete dek yok sayılır.
        u.saat += 1000;
        d->tekerlek({}, {-10, 0}, Qt::ScrollBegin);
        d->tekerlek({}, {-50, -2}, Qt::ScrollUpdate);
        d->tekerlek({}, {-40, 0}, Qt::ScrollUpdate);
        QCOMPARE(d->sira(), sira + 2);
        d->tekerlek({}, {}, Qt::ScrollEnd);
        for (int i = 0; i < 20; ++i) {
            u.saat += 50;
            d->tekerlek({}, {-60.0, i % 2 ? -30.0 : 0.0}, Qt::ScrollMomentum);
        }
        QCOMPARE(d->sira(), sira + 2);
        QCOMPARE(d->kaydirma(), 0.0);
        // Çevirmeyen dikey hareketin eylemsizliği kaydırır.
        u.saat += 50;
        d->tekerlek({}, {0, -20}, Qt::ScrollBegin);
        d->tekerlek({}, {0, -30}, Qt::ScrollUpdate);
        d->tekerlek({}, {}, Qt::ScrollEnd);
        d->tekerlek({}, {0, -25}, Qt::ScrollMomentum);
        QCOMPARE(d->sira(), sira + 2);
        QCOMPARE(d->kaydirma(), std::min(75.0, std::max(0.0, d->icerikYuksekligi() - TEK.height())));
        // Dikey ağırlıklı hareketteki küçük yatay sapma çevirmez.
        u.saat += 1000;
        for (int i = 0; i < 10; ++i)
            d->tekerlek({}, {-15, -40});
        QCOMPARE(d->sira(), sira + 2);
    }

    // Kaldığın yer: görünümün üstündeki tamamı görünen satırın ofseti; yalnız değişince, 400 ms sonra yazılır;
    // geri yüklenince o satır en üstte. Telefonun satır ortasındaki konumu da o satırı en üste getirir ve okur
    // kaydırmadan kapatırsa aynen kalır.
    void tek_sayfada_konum_ust_satir_yazilir_ve_geri_yuklenir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 500));
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);   // okurun gitmesi (konumaGit) yazıldı
        u.konumlar.clear();
        d->kaydirmaAyarla(3);   // üst satır değişmedi (yarım satır altında): yazım yok
        QTest::qWait(500);
        QVERIFY(u.konumlar.isEmpty());
        d->tekerlek({}, {0, -247});
        const EkranSayfasi s = *d->sayfa(d->sira());
        const qreal y = d->kaydirma();
        QCOMPARE(y, 250.0);
        const int ust = s.ustSatirHami(y);
        QCOMPARE(d->ustSatirHami(), ust);
        QVERIFY(s.hamUstu(ust) > y - satirY() / 2);   // tamamı görünen ilk satır (yalnız üst boşluğu kesilebilir)
        QVERIFY(s.hamUstu(ust) < y + satirY());
        QTest::qWait(100);
        QVERIFY(u.konumlar.isEmpty());   // 400 ms sabit kalmadı
        QTRY_COMPARE_WITH_TIMEOUT(u.konumlar.size(), 1, 5000);
        const QJsonObject j = QJsonDocument::fromJson(u.konumlar[0].json.toUtf8()).object();
        QCOMPARE(j.value(u"textPosition"_s).toInt(), ust);
        QCOMPARE(j.value(u"version"_s).toInt(), 2);
        QCOMPARE(j.value(u"href"_s).toString(), konum::href(3));
        QCOMPARE(u.konumlar[0].ilerleme, konum::ilerleme(3, d->bolumSayisi(), s.basiliSira, s.basiliSayisi));
        d->kapat();   // değişmedi: aynı konum (yalnız lastReadTime)
        QCOMPARE(u.konumlar.size(), 2);
        QCOMPARE(u.konumlar[1].json, u.konumlar[0].json);

        // Geri yükleme: aynı basılı sayfa, o satır en üstte.
        Uclar u2;
        KitapDurumu kayitli;
        kayitli.konumJson = u.konumlar[0].json;
        kayitli.ilerleme = u.konumlar[0].ilerleme;
        u2.durumlar.insert(SOZLER, kayitli);
        auto d2 = denetleyici(u2);
        d2->kutuAyarla(TEK, {});
        d2->ac(SOZLER);
        QVERIFY(bekle(*d2));
        QCOMPARE(d2->sayfa(d2->sira())->hamBas, s.hamBas);
        QCOMPARE(d2->kaydirma(), s.hamUstu(ust));
        QCOMPARE(d2->ustSatirHami(), ust);
        QTest::qWait(500);
        QVERIFY(u2.konumlar.isEmpty());   // açılış inişi yazmaz

        // Telefon konumu satır ortasında: satır en üstte; kaydırmadan kapatınca telefonun konumu aynen kalır.
        const Bolum b3 = ortakKulliyat()->bolum(kitap(SOZLER), 3);
        const SatirYeri& orta = s.satirYerleri[s.satirYerleri.size() / 2];
        const int tel = orta.ham + 5;
        kayitli.konumJson = konum::olustur(b3, tel, s.basiliSira, s.basiliSayisi);
        u2.durumlar.insert(SOZLER, kayitli);
        d2->ac(SOZLER);
        QVERIFY(bekle(*d2));
        QCOMPARE(d2->sayfa(d2->sira())->hamBas, s.hamBas);
        QCOMPARE(d2->kaydirma(), std::min(orta.ust, s.yukseklik - TEK.height()));
        u2.konumlar.clear();
        d2->kapat();
        QCOMPARE(u2.konumlar.size(), 1);
        QCOMPARE(u2.konumlar[0].json, kayitli.konumJson);
    }

    // Boyut ya da yazı değişince üst satır korunur: yeni dizgide o satırın başı (ya da içinde kaldığı satır) en üstte.
    void tek_sayfada_boyut_degisince_ust_satir_korunur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 500));
        const int basili = d->sayfa(d->sira())->basiliSira;
        d->kaydirmaAyarla(301);
        const int T = d->ustSatirHami();
        const auto kontrol = [&](const char* ne) {
            const EkranSayfasi* s = d->sayfa(d->sira());
            QVERIFY2(s && s->basiliSira == basili, ne);
            QVERIFY2(icerir(s, T), ne);
            // T'yi içeren satır en üstte (sınırlanmadıysa).
            const qreal beklenen = std::min(s->hamUstu(T), s->yukseklik - d->gorunumYuksekligi());
            QVERIFY2(std::abs(d->kaydirma() - beklenen) < 0.01,
                     qPrintable(u"%1: %2 ≠ %3"_s.arg(QString::fromUtf8(ne)).arg(d->kaydirma()).arg(beklenen)));
            QVERIFY2(d->kaydirma() > 0, ne);
        };
        d->kutuAyarla(QSizeF(486, 520), {});
        QVERIFY(bekle(*d));
        kontrol("486");
        for (int w : {600, 560, 900, 632}) {   // pencere sürüklenirken art arda
            d->kutuAyarla(QSizeF(w, 500 + w / 10), {});
            QTest::qWait(40);
        }
        QVERIFY(bekle(*d));
        kontrol("632");
        Ayarlar::ornek()->puntoAyarla(27);
        QVERIFY(bekle(*d));
        kontrol("punto 27");
        Ayarlar::ornek()->satirAyarla(2.2);
        QVERIFY(bekle(*d));
        kontrol("satır 2.2");
        // Çift sayfaya geçip dönünce de aynı satır.
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, CIFT);
        QVERIFY(bekle(*d));
        QVERIFY(d->sayfa(d->sira()) && (icerir(d->sayfa(d->sira()), T) || icerir(d->sayfa(d->sira() + 1), T)));
        Ayarlar::ornek()->ciftSayfaAyarla(false);
        QVERIFY(bekle(*d));
        kontrol("çiftten dönüş");
    }

    // Arama isabeti (konumaGit, işaretli) görünüme kaydırılır: isabet görünümün içinde, en üst kenara yapışmadan.
    // Bölüm başına gidiş başlığı da gösterir; okur başlığı geçip ilk satıra kaydırmışsa yeniden dizgi onu başa döndürmez.
    void tek_sayfada_bolum_basligi_gecilince_korunur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const EkranSayfasi& s = *d->sayfa(d->sira());
        const qreal ilk = s.satirYerleri.first().ust;
        QVERIFY(ilk > 100);   // başlık ofsetsiz yazı: ilk satır onun altında
        QVERIFY(s.yukseklik > TEK.height() + ilk);
        d->konumaGit(0, s.hamBas);
        QCOMPARE(d->kaydirma(), 0.0);
        for (const qreal y : {ilk, 40.0}) {
            d->kaydirmaAyarla(y);
            Ayarlar::ornek()->okumaTemasiAyarla(y == ilk ? 1 : 2);
            QVERIFY(!d->bosta());
            QVERIFY(bekle(*d));
            QCOMPARE(d->kaydirma(), y);
        }
    }

    // Okur yüklenmemiş bir bölüme giderken yeniden dizgi başlarsa istenen yer yeni hedeftir: eski sayfanın kaydırması ya da
    // üst satırı yeni bölüme taşınmaz (bölüm başında başlık görünür).
    void tek_sayfada_gidis_suruyorken_yeniden_dizgi()
    {
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const int R = int(ortakKulliyat()->bolum(kitap(SOZLER), 30).metin.size() / 2);
        int genislik = 600;
        const auto kaydirVeGit = [&](const std::function<void()>& git, bool renk) {
            d->konumaGit(3, int(ortakKulliyat()->bolum(kitap(SOZLER), 3).metin.size() / 2));
            QVERIFY(bekle(*d));
            QVERIFY(d->kaydirma() > 100);
            if (renk)
                Ayarlar::ornek()->okumaTemasiAyarla(Ayarlar::ornek()->okumaTemasi() == 1 ? 0 : 1);
            else
                d->kutuAyarla(QSizeF(genislik += 4, TEK.height()), {});
            QTest::qSleep(200);   // dizgi saati doldu; olay döngüsü dönünce bölüm gelmeden çalışır
            git();
            QVERIFY(!d->bosta());
            QVERIFY(bekle(*d));
        };
        for (const bool renk : {false, true}) {
            kaydirVeGit([&] { d->konumaGit(22, 0); }, renk);
            QCOMPARE(d->bolum(), 22);
            QCOMPARE(d->kaydirma(), 0.0);   // başlık görünür
            kaydirVeGit([&] { d->konumaGit(30, R); }, renk);
            QCOMPARE(d->bolum(), 30);
            const EkranSayfasi* s = d->sayfa(d->sira());
            QVERIFY(icerir(s, R));
            QCOMPARE(d->kaydirma(), std::min(s->hamUstu(R), s->yukseklik - d->gorunumYuksekligi()));
        }
        // Okurun gidişidir: konum yazılır.
        u.konumlar.clear();
        kaydirVeGit([&] { d->konumaGit(12, 0); }, false);
        QTRY_VERIFY_WITH_TIMEOUT(!u.konumlar.isEmpty(), 3000);
    }

    void tek_sayfada_arama_isabeti_gorunume_kaydirilir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 500));
        const EkranSayfasi s = *d->sayfa(d->sira());
        const SatirYeri& sona = s.satirYerleri[s.satirYerleri.size() - 3];   // sayfanın sonlarında bir satır
        d->kaydirmaAyarla(0);
        d->konumaGit(3, sona.ham + 2, 6);
        QVERIFY(bekle(*d));
        const auto v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.sayfa().hamBas, s.hamBas);
        QVERIFY(!v.isaret.isEmpty());
        const qreal y = d->kaydirma();
        QVERIFY(y > 0);
        for (const QRectF& r : v.isaret)
            QVERIFY2(r.top() >= y + 0.0 && r.bottom() <= y + TEK.height(),
                     qPrintable(u"%1..%2 görünüm %3..%4"_s.arg(r.top()).arg(r.bottom()).arg(y).arg(y + TEK.height())));
        // Sayfanın ortasındaki isabet en üstte değil, üstünde birkaç satır kalır (telefondaki gibi).
        const SatirYeri& orta = s.satirYerleri[s.satirYerleri.size() / 2];
        d->konumaGit(3, orta.ham, 4);
        QVERIFY(bekle(*d));
        const qreal y2 = d->kaydirma();
        QVERIFY(orta.ust - y2 >= 2 * satirY() - 0.01);
        QVERIFY(orta.alt <= y2 + TEK.height());
        // Başka kitaptan arama sonucuyla açılış da aynı.
        Uclar u2;
        auto d2 = denetleyici(u2);
        d2->kutuAyarla(TEK, {});
        d2->ac(SOZLER, 3, sona.ham + 2, 6);
        QVERIFY(bekle(*d2));
        QCOMPARE(d2->kaydirma(), y);
    }

    // Karar 5a: kaydırma okuma etkinliğidir (oturum son etkinlikte biter).
    void tek_sayfada_kaydirma_etkinlik_sayilir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        const qint64 t0 = u.saat;
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 300));
        u.oturumlar.clear();
        u.saat += 40000;
        d->tekerlek({}, {0, -30});
        u.saat += OkumaOturumu::BOSTA_MS + 60000;   // sonra boşta
        d->kapat();
        QCOMPARE(u.oturumlar.size(), 1);
        QCOMPARE(u.oturumlar[0].bas, t0);
        QCOMPARE(u.oturumlar[0].son, t0 + 40000);   // son etkinlik: kaydırma
    }

    // Kaydırma GUI iş parçacığında külliyata ve dizgiciye dokunmaz; sayfa öğesi kaydırmada düğüm kurmaz.
    void tek_sayfada_kaydirma_dizgisiz_ve_cizimsiz()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QVERIFY(uzunSayfayaGit(*d, 3, TEK.height() + 300));
        QQuickWindow pencere;
        pencere.resize(int(TEK.width()), int(TEK.height()));
        QQuickItem gorunum(pencere.contentItem());
        gorunum.setSize(TEK);
        gorunum.setClip(true);
        SayfaOgesi oge(&gorunum);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        oge.setSize(QSizeF(TEK.width(), oge.icerikYuksekligi()));
        QCOMPARE(oge.icerikYuksekligi(), d->icerikYuksekligi());
        pencere.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pencere));
        pencere.grabWindow();
        const quint64 kurulum = oge.dugumKurulumu();
        QVERIFY(kurulum >= 1);
        const quint64 erisim = Kulliyat::buIsParcacigindakiErisim();
        const quint64 dizme = Dizgici::dizmeSayaci();
        for (int i = 0; i < 20; ++i) {
            d->tekerlek({}, {0, -13});
            oge.setY(-d->kaydirma());   // Okuma.qml'deki bağ
            pencere.grabWindow();
        }
        QVERIFY(d->kaydirma() > 0);
        QCOMPARE(oge.dugumKurulumu(), kurulum);
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), erisim);
        QCOMPARE(Dizgici::dizmeSayaci(), dizme);
        // Kaydırılmış görünümde isabet: öğe koordinatı = sayfa koordinatı.
        const EkranSayfasi& s = *d->sayfa(d->sira());
        const SatirYeri& l = s.satirYerleri[s.satirYerleri.size() / 2];
        const QPointF p(5, (l.ust + l.alt) / 2);
        QCOMPARE(s.hamKonum(p).has_value(), true);
    }


    void sayfa_cizimi_yarim_kareden_kisa()
    {
        sinama::kulliyatGerek();
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->konumaGit(24, 0);   // en büyük bölüm
        QVERIFY(bekle(*d));
        // En yoğun sayfa: en çok görünen karakter.
        const auto v0 = d->sayfaVerisi(d->sira());
        int enYogun = 0, enCok = 0;
        for (int i = 0; i < v0.bolum->sayfalar.size(); ++i) {
            int n = 0;
            for (const SatirParcasi& p : v0.bolum->sayfalar[i].parcalar)
                for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k)
                    n += p.duzen->lineAt(k).textLength();
            if (n > enCok) {
                enCok = n;
                enYogun = i;
            }
        }
        d->konumaGit(24, v0.bolum->sayfalar[enYogun].hamBas);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        pencere.resize(int(TEK.width()), int(TEK.height()));
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(QSizeF(TEK.width(), d->icerikYuksekligi()));   // tek sayfa: bütün basılı sayfa (kaydırılır)
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        pencere.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pencere));
        // Her ölçümde düğümler yeniden kurulur: komşu sayfaya gidip dönülür (yalnız en yoğun sayfanın süresi alınır).
        const int yogunSira = d->sira();
        QList<qint64> sureler;
        for (int i = 0; i < 7; ++i) {
            oge.setSira(yogunSira);
            pencere.grabWindow();
            sureler << oge.sonCizimSuresiNs();
            oge.setSira(yogunSira + 1);
            pencere.grabWindow();
        }
        std::sort(sureler.begin(), sureler.end());
        qInfo("en yoğun sayfa: %d karakter; updatePaintNode en az %.2f ms, ortanca %.2f ms, en çok %.2f ms", enCok,
              sureler.first() / 1e6, sureler[3] / 1e6, sureler.last() / 1e6);
        QVERIFY(sureler.first() > 0);
        QVERIFY2(sureler[3] < 8'000'000, qPrintable(QString::number(sureler[3] / 1e6)));
    }

    // Task 8b: külliyatın en uzun basılı sayfası (Tesbihat #38, 909 px genişlikte ~17 000 px) tek düğümde çizilir;
    // kaydırma yalnız öğenin y'sini değiştirir, düğüm kurmaz. Süreler bilgi için (Release, yazılım çizici).
    void en_uzun_sayfa_kaydirmasi_kare_kurmaz()
    {
        sinama::kulliyatGerek();
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        const QSizeF kutu(909, 583);   // 1440×900 penceredeki tek sayfa görünümü
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(kutu, {});
        d->ac(u"herkul:dua:tesbihat"_s);
        QVERIFY(bekle(*d));
        d->konumaGit(38, 0);
        QVERIFY(bekle(*d));
        QVERIFY2(d->icerikYuksekligi() > 15000, qPrintable(QString::number(d->icerikYuksekligi())));
        QQuickWindow pencere;
        pencere.resize(int(kutu.width()), int(kutu.height()));
        QQuickItem gorunum(pencere.contentItem());
        gorunum.setSize(kutu);
        gorunum.setClip(true);
        SayfaOgesi oge(&gorunum);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        oge.setSize(QSizeF(kutu.width(), oge.icerikYuksekligi()));
        pencere.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pencere));
        QElapsedTimer t;
        QList<qint64> duran, kayan;
        for (int i = 0; i < 9; ++i) {
            t.start();
            pencere.grabWindow();
            duran << t.nsecsElapsed();
        }
        const qint64 cizim = oge.sonCizimSuresiNs();
        const quint64 kurulum = oge.dugumKurulumu();
        for (int i = 0; i < 40; ++i) {
            d->tekerlek({}, {0, -97});
            oge.setY(-d->kaydirma());
            t.start();
            pencere.grabWindow();
            kayan << t.nsecsElapsed();
        }
        std::sort(duran.begin(), duran.end());
        std::sort(kayan.begin(), kayan.end());
        qInfo("en uzun sayfa %.0f px, %d karakter: updatePaintNode %.2f ms; kare (grabWindow) duran ortanca %.2f ms, "
              "kayarken ortanca %.2f ms, en çok %.2f ms",
              d->icerikYuksekligi(), d->sayfa(d->sira())->hamSon - d->sayfa(d->sira())->hamBas, cizim / 1e6,
              duran[4] / 1e6, kayan[20] / 1e6, kayan.last() / 1e6);
        QCOMPARE(oge.dugumKurulumu(), kurulum);   // kaydırma düğüm kurmadı
        QVERIFY(d->kaydirma() > 3000);
        QVERIFY2(cizim < 8'000'000, qPrintable(QString::number(cizim / 1e6)));
    }

    // ---- Okuma araçları (Task 5) ----

    // Bilinen bir cümleye vurgu → sayfada çizilir (renk yuva 0, alfa 40); yeniden dizgi yok, metin düğümü yeniden
    // kurulmaz (yalnız süsler). Aynı liste yeniden verilince çapalama işi başlamaz.
    void vurgu_sayfada_cizilir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 3);
        QVERIFY(!k.isEmpty());
        const Bolum& b = *v.bolum->bolum;
        const int bas = k.first().first, son = k.last().second;
        QQuickWindow pencere;
        pencere.resize(800, 700);
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        pencere.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pencere));
        pencere.grabWindow();
        const quint64 kurulum = oge.dugumKurulumu(), sus = oge.susKurulumu();
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        const quint64 capalama = d->capalamaSayisi();

        const Isaret i = yeniVurgu(b, bas, son, renkBasvurusu(0, TUR_VURGU));
        QCOMPARE(i.renk, u"@highlight-slot:0:40"_s);
        d->isaretlerAyarla({i});
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->capalamaSayisi(), capalama + 1);
        QCOMPARE(d->cozulmusIsaretler(b.sira).size(), 1);
        QCOMPARE(d->cozulmusIsaretler(b.sira).first().bas, bas);
        QCOMPARE(d->cozulmusIsaretler(b.sira).first().son, son);
        v = d->sayfaVerisi(d->sira());
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son);
        QCOMPARE(v.vurgular.size(), r.size());
        for (qsizetype j = 0; j < r.size(); ++j) {
            QCOMPARE(v.vurgular[j].kutu, r[j]);
            QCOMPARE(v.vurgular[j].renk, QColor::fromString(u"#40D6C58D"_s));
            QVERIFY(!v.vurgular[j].altCizgi);
        }
        // Vurgunun üstüne tıklama: anahtarı ve bu sayfadaki sınırı; dışında boş.
        const QVariantMap isaret = oge.isaretAt(r.first().center());
        QCOMPARE(isaret.value(u"anahtar"_s).toString(), i.anahtar);
        QRectF sinir;
        for (const QRectF& x : r)
            sinir = sinir.isNull() ? x : sinir.united(x);
        QCOMPARE(isaret.value(u"sinir"_s).toRectF(), sinir);
        QVERIFY(oge.isaretAt(QPointF(-5, -5)).isEmpty());
        const QList<QRectF> disari = v.sayfa().araliginDikdortgenleri(son + 1, son + 2);
        if (!disari.isEmpty() && disari.first().width() > 2)
            QVERIFY(oge.isaretAt(disari.first().center()).isEmpty());
        pencere.grabWindow();
        QCOMPARE(oge.dugumKurulumu(), kurulum);   // metin düğümü yeniden kurulmadı
        QVERIFY(oge.susKurulumu() > sus);
        QCOMPARE(Dizgici::toplamDizmeSayaci(), dizme);   // yeniden dizgi yok
        // Aynı liste (vekil her anlık görüntüde yayar): iş yok.
        d->isaretlerAyarla({i});
        QCOMPARE(d->capalamaSayisi(), capalama + 1);
        // Kaldırınca hemen (işsiz) kalkar.
        d->isaretlerAyarla({});
        QCOMPARE(d->capalamaSayisi(), capalama + 1);
        QVERIFY(d->sayfaVerisi(d->sira()).vurgular.isEmpty());
    }

    // Dar pencere yeniden dizgisi (sözlük Task 11): vurgu yeni dizginin dikdörtgenleriyle çizilir, yeniden çapalanmaz.
    void vurgu_yeniden_dizgide_kalir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 3);
        QVERIFY(!k.isEmpty());
        const std::shared_ptr<const Bolum> b = v.bolum->bolum;
        const int bas = k.first().first, son = k.last().second;
        d->isaretlerAyarla({yeniVurgu(*b, bas, son, renkBasvurusu(0, TUR_VURGU))});
        QVERIFY(bekle(*d));
        const quint64 capalama = d->capalamaSayisi();
        const QSizeF dar(420, TEK.height());
        d->kutuAyarla(dar, {});
        QVERIFY(bekle(*d));
        d->konumaGit(b->sira, bas);
        QVERIFY(bekle(*d));
        v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.bolum->kutu.width(), dar.width());
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son);
        QVERIFY(!r.isEmpty());
        QCOMPARE(v.vurgular.size(), r.size());
        for (qsizetype j = 0; j < r.size(); ++j)
            QCOMPARE(v.vurgular[j].kutu, r[j]);
        QCOMPARE(d->capalamaSayisi(), capalama);   // metin aynı: çapa korunur
    }

    // underline → taban çizgisinin 3 px altında 2 px'lik çizgi (satırın içinde).
    void alt_cizgi_ince_cizgi()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 2);
        QVERIFY(!k.isEmpty());
        const Bolum& b = *v.bolum->bolum;
        const int bas = k.first().first, son = k.last().second;
        d->isaretlerAyarla({yeniVurgu(b, bas, son, renkBasvurusu(2, TUR_ALT_CIZGI), TUR_ALT_CIZGI)});
        QVERIFY(bekle(*d));
        v = d->sayfaVerisi(d->sira());
        QList<qreal> tabanlar;
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son, &tabanlar);
        QCOMPARE(v.vurgular.size(), r.size());
        QCOMPARE(tabanlar.size(), r.size());
        for (qsizetype j = 0; j < r.size(); ++j) {
            const VurguCizimi& z = v.vurgular[j];
            QVERIFY(z.altCizgi);
            QCOMPARE(z.kutu.height(), 2.0);
            QCOMPARE(z.kutu.center().y(), tabanlar[j] + 3);
            QCOMPARE(z.kutu.left(), r[j].left());
            QCOMPARE(z.kutu.width(), r[j].width());
            QVERIFY(z.kutu.top() > r[j].center().y() && z.kutu.bottom() <= r[j].bottom());
            QCOMPARE(z.renk, QColor::fromString(u"#FFA7B59D"_s));
        }
    }

    // Düzeltme turu 2 (R-I1): "Not al"da yalnız noktası değişen bölüm yeniden dizilir: taslak 📓 bir dizgi; kayıt gelip
    // taslak kalkınca (nokta aynı) dizgi yok; not silinince bir dizgi. Komşu bölümler dizilmez, açık seçim kalır, kitabın
    // sayfa sayımı baştan başlamaz (sayimBitti hiç düşmez).
    void not_noktasi_degisince_yalniz_o_bolum_dizilir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        d->konumaGit(5, 0);
        QVERIFY(bekle(*d, true));
        d->sonraki();
        QVERIFY(bekle(*d, true));
        auto v = d->sayfaVerisi(d->sira());
        const Bolum b = *v.bolum->bolum;
        QCOMPARE(b.sira, 5);
        QVERIFY(d->okunanBolum(4) && d->okunanBolum(6));   // komşular yüklü
        const auto k = kelimeler(v, 3);
        QVERIFY(!k.isEmpty());
        d->secimAyarla(b.sira, k.first().first, k.last().second);
        QVERIFY(!d->secim().isEmpty());
        bool sayimDustu = false;
        connect(d.get(), &OkuyucuDenetleyici::sayfaDegisti, d.get(), [&] { sayimDustu = sayimDustu || !d->sayimBitti(); });
        const int toplam = d->sayfaSayisi();
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        const int nokta = anytype::cumleSonu(b, k.last().second);
        d->notTaslagiGoster(b.sira, nokta, u"taslak-1"_s);
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci() - dizme, quint64(1));
        QVERIFY(d->okunanBolum(5)->notNoktalari.contains(nokta));
        QVERIFY(!d->secim().isEmpty());
        QCOMPARE(d->secim().value(u"bas"_s).toInt(), k.first().first);
        // Kayıt gelir, taslak kalkar (aynı nokta): dizgi yok.
        const Isaret n = yeniVurgu(b, k.first().first, k.last().second, NOT_RENGI, TUR_VURGU, u"bir"_s);
        d->isaretlerAyarla({n});
        d->notTaslagiKaldir(u"taslak-1"_s);
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci() - dizme, quint64(1));
        QVERIFY(d->okunanBolum(5)->notNoktalari.contains(nokta));
        // Not silinir: bir dizgi.
        d->isaretlerAyarla({});
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci() - dizme, quint64(2));
        QVERIFY(d->okunanBolum(5)->notNoktalari.isEmpty());
        QVERIFY(!d->secim().isEmpty());
        QVERIFY(!sayimDustu);
        QVERIFY(d->sayimBitti());
        QCOMPARE(d->sayfaSayisi(), toplam);
        QCOMPARE(d->bolum(), 5);
    }

    // Düzeltme turu 2 (R-I1): seçim açıkken eşitlemeden (telefondan) bu bölüme not gelir: seçim durur, yalnız bu bölüm
    // dizilir, sayım sıfırlanmaz; okurun yeri (üst satır) kayıtlı kalır.
    void uzak_not_gelince_secim_korunur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        d->konumaGit(5, 0);
        QVERIFY(bekle(*d, true));
        d->sonraki();
        QVERIFY(bekle(*d, true));
        auto v = d->sayfaVerisi(d->sira());
        const Bolum b = *v.bolum->bolum;
        const auto k = kelimeler(v, 3);
        QVERIFY(!k.isEmpty());
        d->secimAyarla(b.sira, k.first().first, k.last().second);
        const QVariantMap secim = d->secim();
        QVERIFY(!secim.isEmpty());
        bool sayimDustu = false;
        connect(d.get(), &OkuyucuDenetleyici::sayfaDegisti, d.get(), [&] { sayimDustu = sayimDustu || !d->sayimBitti(); });
        const int ust = d->ustSatirHami();
        QSignalSpy yerinde(d.get(), &OkuyucuDenetleyici::yerindeDizildi);
        bool kaydirmaYerinde = true;   // yerinde dizgide yayılan kaydırma bildirimi yerindeDiziliyor iken
        connect(d.get(), &OkuyucuDenetleyici::kaydirmaDegisti, d.get(), [&] { kaydirmaYerinde = kaydirmaYerinde && d->yerindeDiziliyor(); });
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        d->isaretlerAyarla({yeniVurgu(b, k.first().first, k.last().second, renkBasvurusu(1, TUR_VURGU), TUR_VURGU,
                                      u"telefondan"_s)});
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci() - dizme, quint64(1));
        QVERIFY(!d->okunanBolum(5)->notNoktalari.isEmpty());
        QCOMPARE(d->secim().value(u"bas"_s), secim.value(u"bas"_s));
        QCOMPARE(d->secim().value(u"son"_s), secim.value(u"son"_s));
        QVERIFY(!sayimDustu);
        QCOMPARE(d->ustSatirHami(), ust);
        QVERIFY(kaydirmaYerinde);
        QCOMPARE(yerinde.size(), 1);   // okuma ekranı seçim çubuğunu kapatmaz, seçimin yeni yerine taşır
        QCOMPARE(yerinde.first().first().toInt(), 5);   // dizilen bölüm (vurgu menüsü yalnız kendi bölümünde kapanır, R3-m1)
        QVERIFY(!d->yerindeDiziliyor());
    }

    // Düzeltme turu 3 (P42): bölüm notunun 📓'ü bölüm başlığının son harfinin sağında (P40 biçimi), notun kayıtlı yeri
    // başka sayfada olsa da. Eşitlemeyle gelen bölüm notu (isaretlerAyarla) yalnız o bölümü dizer; bölüm notu çapalanmaz,
    // metni boyamaz (bolum_notu_cizilmez). İki bölüm notu tek 📓 (en yenisi).
    void bolum_notunun_isareti_baslikta()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        d->konumaGit(1, 0);
        QVERIFY(bekle(*d, true));
        auto v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.alt, 0);
        const Bolum b = *v.bolum->bolum;
        QVERIFY(!b.baslik.trimmed().isEmpty());
        const quint64 capalama = d->capalamaSayisi();
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        const Isaret n = yeniBolumNotu(b, SOZLER, int(b.metin.size()) / 2, 3, 9, u"bölüm notu"_s, ZAMAN);
        d->isaretlerAyarla({n});
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci() - dizme, quint64(1));
        QCOMPARE(d->capalamaSayisi(), capalama);
        v = d->sayfaVerisi(d->sira());
        QVERIFY(v.vurgular.isEmpty());
        QCOMPARE(v.notlar.size(), 1);
        QCOMPARE(v.notlar.first().anahtar, n.anahtar);
        QCOMPARE(v.notlar.first().metin, u"bölüm notu"_s);
        const QRectF k = v.notlar.first().kutu;
        const EkranSayfasi& s = v.sayfa();
        // Başlık metindeyse ilk bloktur (son harfi ofsetli); değilse ofsetsiz başlık yazısı (EkMetin).
        const Blok& ilk = b.sayfalar.first().bloklar.first();
        const auto ek = std::find_if(s.ekMetinler.cbegin(), s.ekMetinler.cend(), [&](const EkMetin& m) {
            return m.duzen->text().startsWith(b.baslik.trimmed());
        });
        qreal sag = -1, ust = 0, alt = 0;
        if (ek != s.ekMetinler.cend()) {
            const int son = int(b.baslik.trimmed().size());
            const QTextLine l = ek->duzen->lineForTextPosition(son);
            sag = ek->konum.x() + l.cursorToX(son);
            ust = ek->konum.y() + l.y();
            alt = ust + l.height();
        } else {
            QCOMPARE(ilk.tur, BlokTuru::Baslik);
            int son = ilk.son();
            while (son > ilk.bas() && b.metin.at(son - 1).isSpace())
                --son;
            const QList<QRectF> r = s.araliginDikdortgenleri(son - 1, son);
            QVERIFY(!r.isEmpty());
            sag = r.last().right();
            ust = r.last().top();
            alt = r.last().bottom();
        }
        QVERIFY2(k.left() >= sag - 0.5 && k.left() <= sag + 4, qPrintable(u"kutu %1, son harf %2"_s.arg(k.left()).arg(sag)));
        QVERIFY(k.top() >= ust - 0.5 && k.bottom() <= alt + 0.5);
        // İkinci bölüm notu (daha yeni): yine tek 📓, en yenisinin.
        Isaret n2 = yeniBolumNotu(b, SOZLER, 10, 0, 9, u"ikinci"_s, ZAMAN + 1000);
        d->isaretlerAyarla({n, n2});
        QVERIFY(bekle(*d, true));
        v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.notlar.size(), 1);
        QCOMPARE(v.notlar.first().anahtar, n2.anahtar);
        // Bölüm notları silinince 📓 gider.
        d->isaretlerAyarla({});
        QVERIFY(bekle(*d, true));
        QVERIFY(d->sayfaVerisi(d->sira()).notlar.isEmpty());
        QVERIFY(d->okunanBolum(1)->notNoktalari.isEmpty());
    }

    // Düzeltme turu 3 (R2-m2): "Not al" taslağı kaydolunca (Defter taslakBitti(kaydedildi)) kayıt okuyucuya geç gelse de
    // 📓 bir an bile kalkmaz: taslağın noktası kayıt çapalanana dek tutulur; dizgi yok.
    void taslak_kayda_gecerken_tek_dizgi()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        d->sonraki();
        QVERIFY(bekle(*d, true));
        auto v = d->sayfaVerisi(d->sira());
        const Bolum b = *v.bolum->bolum;
        const auto k = kelimeler(v, 3);
        QVERIFY(!k.isEmpty());
        Isaret n = yeniVurgu(b, k.first().first, k.last().second, NOT_RENGI, TUR_VURGU, u"bir"_s);
        const int nokta = anytype::cumleSonu(b, k.last().second);
        d->notTaslagiGoster(b.sira, nokta, n.anahtar);
        QVERIFY(bekle(*d, true));
        QVERIFY(d->okunanBolum(b.sira)->notNoktalari.contains(nokta));
        const quint64 dizme = Dizgici::toplamDizmeSayaci();
        d->notTaslagiKaldir(n.anahtar, true);
        QTest::qWait(60);
        QVERIFY(bekle(*d, true));
        QVERIFY(d->okunanBolum(b.sira)->notNoktalari.contains(nokta));   // kayıt gelmeden 📓 durur
        QCOMPARE(d->sayfaVerisi(d->sira()).notlar.size(), 1);
        d->isaretlerAyarla({n});
        QVERIFY(bekle(*d, true));
        QCOMPARE(Dizgici::toplamDizmeSayaci() - dizme, quint64(0));
        QCOMPARE(d->sayfaVerisi(d->sira()).notlar.size(), 1);
        QCOMPARE(d->sayfaVerisi(d->sira()).notlar.first().anahtar, n.anahtar);
        // Bırakılan (kaydolmayan) taslak hemen kalkar.
        d->notTaslagiGoster(b.sira, int(b.metin.size()) - 1, u"taslak-2"_s);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->okunanBolum(b.sira)->notNoktalari.size(), 2);
        d->notTaslagiKaldir(u"taslak-2"_s, false);
        QVERIFY(bekle(*d, true));
        QCOMPARE(d->okunanBolum(b.sira)->notNoktalari, QList<int>{nokta});
    }

    // Düzeltme turu 3 (R2-m2): kayıt, taslağı kaydolmuş sayılmadan önce gelirse (aynı anahtar, aynı nokta) 📓 kaydın:
    // ipucu ve erişilebilir ad notun yazısı ("Yeni not" değil).
    void taslak_ve_kaydi_birlikteyken_kaydin_yazisi()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        auto v = d->sayfaVerisi(d->sira());
        const Bolum b = *v.bolum->bolum;
        const auto k = kelimeler(v, 3);
        QVERIFY(!k.isEmpty());
        const Isaret n = yeniVurgu(b, k.first().first, k.last().second, NOT_RENGI, TUR_VURGU, u"bir"_s);
        d->notTaslagiGoster(b.sira, anytype::cumleSonu(b, k.last().second), n.anahtar);
        QVERIFY(bekle(*d, true));
        d->isaretlerAyarla({n});
        QVERIFY(bekle(*d, true));
        v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.notlar.size(), 1);
        QCOMPARE(v.notlar.first().anahtar, n.anahtar);
        QCOMPARE(v.notlar.first().metin, u"bir"_s);
    }

    // Düzeltme turu 2 (P41c): sayım 📓'lerin yerini bilir: yüklenmemiş bölüme gelen notlar o bölümü yeniden saydırır;
    // bölüm sonra açılınca kitabın sayfa sayısı kıpırdamaz. Çift sayfada (ekran sayfası kâğıt boyunda; tek sayfada ekran
    // sayfası basılı sayfadır, uzar).
    void sayim_not_yerlerini_bilir()
    {
        Uclar u;
        auto d = denetleyici(u);
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        d->kutuAyarla(TEK, CIFT);
        QVERIFY(d->ciftSayfa());
        d->ac(SOZLER);
        QVERIFY(bekle(*d, true));
        const int x = 22;   // uzun bölüm, yüklü değil
        QVERIFY(!d->okunanBolum(x));
        const Bolum b = ortakKulliyat()->bolum(kitap(SOZLER), x);
        QList<Isaret> l;
        for (auto it = kelimeDeseni().globalMatch(b.metin); it.hasNext() && l.size() < 600;) {
            const QRegularExpressionMatch m = it.next();
            const int bas = int(m.capturedStart()), son = int(m.capturedEnd());
            if (son - bas >= 3 && blokIcinde(b, bas, son))
                l << yeniVurgu(b, bas, son, renkBasvurusu(1, TUR_VURGU), TUR_VURGU, u"n"_s);
        }
        QVERIFY(l.size() >= 400);
        const int once = d->sayfaSayisi();
        d->isaretlerAyarla(l);
        QVERIFY(bekle(*d, true));
        const int sayili = d->sayfaSayisi();
        QVERIFY2(sayili > once, qPrintable(u"%1 → %2"_s.arg(once).arg(sayili)));
        d->konumaGit(x, 0);
        QVERIFY(bekle(*d, true));
        QVERIFY(!d->okunanBolum(x)->notNoktalari.isEmpty());
        QCOMPARE(d->sayfaSayisi(), sayili);
    }

    // Düzeltme turu 1, I2: sağdan sola (Arapça) blokta 📓 son harfin solunda durur; satırdaki hiçbir harfe binmez.
    void not_isareti_arapca_satirda_solda()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        const Bolum b = *d->sayfaVerisi(d->sira()).bolum->bolum;   // kopya: not eklenince bölüm yeniden dizilir
        const Blok* arapca = nullptr;
        for (const Sayfa& s : b.sayfalar)
            for (const Blok& bl : s.bloklar)
                if (!arapca && bl.tur == BlokTuru::Arapca && bl.son() - bl.bas() > 30)
                    arapca = &bl;
        QVERIFY(arapca);
        const int bas = arapca->bas() + 4, son = arapca->bas() + 12;
        d->konumaGit(b.sira, bas);
        QVERIFY(bekle(*d));
        d->isaretlerAyarla({yeniVurgu(b, bas, son, NOT_RENGI, TUR_VURGU, u"Arapça not"_s)});
        QVERIFY(bekle(*d));
        const auto v = d->sayfaVerisi(d->sira());
        QCOMPARE(v.notlar.size(), 1);
        const QRectF k = v.notlar.first().kutu;
        int nokta = anytype::cumleSonu(b, son);
        while (b.metin.at(nokta - 1).isSpace())
            --nokta;
        const QList<QRectF> sonHarf = v.sayfa().araliginDikdortgenleri(nokta - 1, nokta);
        QVERIFY(!sonHarf.isEmpty());
        QVERIFY2(k.right() <= sonHarf.last().left() + 0.5,
                 qPrintable(u"kutu %1–%2, son harf %3–%4"_s.arg(k.left()).arg(k.right()).arg(sonHarf.last().left())
                                .arg(sonHarf.last().right())));
        // Satırdaki harflerin hiçbirine binmez.
        for (int i = arapca->bas(); i < nokta; ++i)
            for (const QRectF& r : v.sayfa().araliginDikdortgenleri(i, i + 1))
                if (qAbs(r.center().y() - sonHarf.last().center().y()) < 2)
                    QVERIFY2(!k.adjusted(1, 1, -1, -1).intersects(r), qPrintable(QString::number(i)));
    }

    // Görev 9: "Not al"ın notu (NOT_RENGI) metni boyamaz, 📓'ü bittiği cümlenin sonunda; notlu alt çizgi çizilir, 📓 sonunda
    // (eski köşe noktasının yerine).
    void not_isareti()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 14);   // en az iki satır
        QVERIFY(!k.isEmpty());
        const Bolum b = *v.bolum->bolum;   // kopya: not eklenince bölüm yeniden dizilir (eski OkunanBolum bırakılır)
        const int bas = k.first().first, son = k.last().second;
        const Isaret n = yeniVurgu(b, bas, son, NOT_RENGI, TUR_VURGU, u"bir not\nikinci satır"_s);
        d->isaretlerAyarla({n});
        QVERIFY(bekle(*d));
        v = d->sayfaVerisi(d->sira());
        QVERIFY(d->cozulmusIsaretler(b.sira).first().notlu);
        QVERIFY(v.vurgular.isEmpty());
        int nokta = anytype::cumleSonu(b, son);
        while (b.metin.at(nokta - 1).isSpace())
            --nokta;
        if (nokta <= v.sayfa().hamSon) {
            QCOMPARE(v.notlar.size(), 1);
            QCOMPARE(v.notlar.first().anahtar, n.anahtar);
            QCOMPARE(v.notlar.first().metin, u"bir not"_s);
            const qreal sag = v.sayfa().araliginDikdortgenleri(nokta - 1, nokta).last().right();
            QVERIFY(v.notlar.first().kutu.left() >= sag && v.notlar.first().kutu.left() <= sag + 4);
        }
        d->isaretlerAyarla({yeniVurgu(b, bas, son, renkBasvurusu(1, TUR_ALT_CIZGI), TUR_ALT_CIZGI, u"not"_s)});
        QVERIFY(bekle(*d));
        v = d->sayfaVerisi(d->sira());
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son);
        QCOMPARE(v.vurgular.size(), r.size());
        for (qsizetype j = 0; j < r.size(); ++j) {
            QVERIFY(v.vurgular[j].altCizgi);
            QCOMPARE(v.vurgular[j].satir, r[j]);
        }
        QCOMPARE(v.notlar.size(), 1);
        QVERIFY(v.notlar.first().kutu.left() >= r.last().right() && v.notlar.first().kutu.left() <= r.last().right() + 4);
        QCOMPARE(v.notlar.first().satir.top(), r.last().top());
        QCOMPARE(v.notlar.first().satir.height(), r.last().height());
        // Notsuz işaretin 📓'ü yok.
        d->isaretlerAyarla({yeniVurgu(b, bas, son, renkBasvurusu(1, TUR_VURGU), TUR_VURGU, QString())});
        QVERIFY(bekle(*d));
        QVERIFY(d->sayfaVerisi(d->sira()).notlar.isEmpty());
    }

    // Review Focus 1: telefonda eski bir külliyat sürümüyle (önünde 500 karakter fazla) yapılmış vurgu: kayıtlı
    // ofsetler kaymış, v2 konumları doğru alıntı ve bağlamla → doğru aralığa çizilir (kayıtlı ofsetler değişmez).
    void kaymis_ofset_alintiyla_cozulur()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 4);
        QVERIFY(!k.isEmpty());
        const Bolum& b = *v.bolum->bolum;
        const int bas = k.first().first, son = k.last().second;
        const QString secili = b.metin.mid(bas, son - bas);
        const QString eskiMetin = QString(500, u'x') + b.metin;
        const auto [basKonum, sonKonum] = vurguKonumlari(eskiMetin, bas + 500, son + 500, secili, konum::href(b.sira));
        Isaret i;
        i.anahtar = u"kaymis"_s;
        i.kitap = SOZLER;
        i.bolum = b.sira;
        i.bas = bas + 500;
        i.son = son + 500;
        i.basKonum = basKonum;
        i.sonKonum = sonKonum;
        i.secili = secili;
        i.renk = renkBasvurusu(1, TUR_VURGU);
        i.olusturma = i.guncelleme = ZAMAN;
        QVERIFY(b.metin.mid(i.bas, son - bas) != secili);   // kayıtlı aralık gerçekten kaymış
        d->isaretlerAyarla({i});
        QVERIFY(bekle(*d));
        const QList<CozulmusIsaret> c = d->cozulmusIsaretler(b.sira);
        QCOMPARE(c.size(), 1);
        QCOMPARE(c.first().anahtar, u"kaymis"_s);
        QCOMPARE(c.first().bas, bas);
        QCOMPARE(c.first().son, son);
        v = d->sayfaVerisi(d->sira());
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(bas, son);
        QCOMPARE(v.vurgular.size(), r.size());
        for (qsizetype j = 0; j < r.size(); ++j)
            QCOMPARE(v.vurgular[j].kutu, r[j]);
    }

    // Review Focus 1: alıntısı metinde olmayan vurgu çizilmez; IsaretVekili'nin özetinde (Notlar) kalır, silinmez,
    // yeniden yazılmaz (giden'e girmez). Gerçek VeriVekili + varsayılan kurucu.
    void cozulemeyen_vurgu_cizilmez_listede_kalir()
    {
        QTemporaryDir dizin;
        const Bolum b0 = ortakKulliyat()->bolum(kitap(SOZLER), 0);
        // Açılış sayfası (bölüm 0, ilk basılı sayfa) içindeki bir bloğun ikinci-dördüncü kelimeleri.
        int bas = -1, son = -1;
        for (const Blok& k : b0.sayfalar.first().bloklar) {
            QList<std::pair<int, int>> l;
            for (auto it = kelimeDeseni().globalMatch(b0.metin.mid(k.bas(), k.son() - k.bas())); it.hasNext();) {
                const auto m = it.next();
                l.append({k.bas() + int(m.capturedStart()), k.bas() + int(m.capturedEnd())});
            }
            if (l.size() >= 5 && !b0.metin.mid(l[1].first, l[3].second - l[1].first).contains(QChar(0x00AD))) {
                bas = l[1].first;
                son = l[3].second;
                break;
            }
        }
        QVERIFY(bas >= 0);
        const Isaret cozulur = [&] {
            Isaret i = yeniVurgu(b0, bas, son, renkBasvurusu(0, TUR_VURGU));
            i.anahtar = u"cozulur"_s;
            return i;
        }();
        const QString yok = u"Bu cümle külliyatta hiç geçmez zzqx"_s;
        Isaret cozulmez = cozulur;
        cozulmez.anahtar = u"cozulmez"_s;
        cozulmez.secili = yok;
        std::tie(*cozulmez.basKonum, *cozulmez.sonKonum) = vurguKonumlari(b0.metin, bas, son, yok, konum::href(0));
        const QString hlc = Hlc::bicim(ZAMAN, 0, u"7e1e5c0ffee00000000000000000000a"_s);
        {
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            QVERIFY(depo.islem([&] {
                depo.birlesikYaz(isaret_ns::NOT, cozulur.anahtar, cozulur.belge(), hlc, 1);
                depo.birlesikYaz(isaret_ns::NOT, cozulmez.anahtar, cozulmez.belge(), hlc, 2);
            }));
        }
        VeriVekili* vekil = VeriVekili::ornek();
        IsaretVekili* isaretler = IsaretVekili::ornek();
        vekil->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(isaretler->kitapIsaretleri(SOZLER).size(), 2, 10000);
        const quint64 yazim = isaretler->yazimSayaci();
        {
            OkuyucuDenetleyici d;
            d.kutuAyarla(TEK, {});
            d.ac(SOZLER);
            QVERIFY(bekle(d));
            QCOMPARE(d.bolum(), 0);
            const QList<CozulmusIsaret> c = d.cozulmusIsaretler(0);
            QCOMPARE(c.size(), 1);
            QCOMPARE(c.first().anahtar, u"cozulur"_s);
            const auto v = d.sayfaVerisi(d.sira());
            QCOMPARE(v.vurgular.size(), v.sayfa().araliginDikdortgenleri(bas, son).size());
            QTest::qWait(200);
            QCOMPARE(isaretler->kitapIsaretleri(SOZLER).size(), 2);   // Notlar'da kalır
            QCOMPARE(isaretler->yazimSayaci(), yazim);                // hiçbir yazım yok
        }
        vekil->durdur();
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        for (const Isaret& i : {cozulur, cozulmez}) {
            QVERIFY(!depo.gidenHlc(isaret_ns::NOT, i.anahtar));   // geri gönderilmez
            const auto k = depo.kayit(isaret_ns::NOT, i.anahtar);
            QVERIFY(k && !k->silindi);
            QCOMPARE(k->hlc, hlc);
            QCOMPARE(Isaret::belgeden(i.anahtar, *k->doc, ZAMAN).secili, i.secili);
        }
    }

    // Bölüm notu (type "section") çizilmez ve çapalanmaz.
    void bolum_notu_cizilmez()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const Bolum& b = *v.bolum->bolum;
        const int ofset = (v.sayfa().hamBas + v.sayfa().hamSon) / 2;
        const quint64 capalama = d->capalamaSayisi();
        d->isaretlerAyarla({yeniBolumNotu(b, SOZLER, ofset, v.sayfa().basiliSira, v.sayfa().basiliSayisi,
                                          u"bölüm notu"_s, ZAMAN)});
        QVERIFY(bekle(*d));
        QCOMPARE(d->capalamaSayisi(), capalama);
        QVERIFY(d->cozulmusIsaretler(b.sira).isEmpty());
        QVERIFY(d->sayfaVerisi(d->sira()).vurgular.isEmpty());
    }

    // Seçim uçları kelime içindeyse kelime sınırına genişler; sayfa dışı kırpılır; okurun çevirmesi seçimi kaldırır.
    void secim_kelime_sinirina_genisler()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->sonraki();
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 2);
        QVERIFY(!k.isEmpty());
        const Bolum& b = *v.bolum->bolum;
        QSignalSpy degisti(d.get(), &OkuyucuDenetleyici::secimDegisti);
        d->secimAyarla(b.sira, k.last().second - 1, k.first().first + 1);   // ters sırada, iki kelimenin ortası
        QCOMPARE(degisti.size(), 1);
        QVariantMap s = d->secim();
        QCOMPARE(s.value(u"bolum"_s).toInt(), b.sira);
        QCOMPARE(s.value(u"bas"_s).toInt(), k.first().first);
        QCOMPARE(s.value(u"son"_s).toInt(), k.last().second);
        QCOMPARE(s.value(u"metin"_s).toString(), b.metin.mid(k.first().first, k.last().second - k.first().first));
        QCOMPARE(s.value(u"sira"_s).toInt(), d->sira());
        v = d->sayfaVerisi(d->sira());
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(k.first().first, k.last().second);
        QCOMPARE(v.secim, r);
        QRectF sinir;
        for (const QRectF& x : r)
            sinir = sinir.isNull() ? x : sinir.united(x);
        QCOMPARE(s.value(u"sinir"_s).toRectF(), sinir);
        // Sayfa dışı kırpılır.
        d->secimAyarla(b.sira, 0, int(b.metin.size()));
        s = d->secim();
        QVERIFY(s.value(u"bas"_s).toInt() >= v.sayfa().hamBas);
        QVERIFY(s.value(u"son"_s).toInt() <= v.sayfa().hamSon);
        // Okur sayfa değiştirince seçim kalkar.
        d->sonraki();
        QVERIFY(bekle(*d));
        QVERIFY(d->secim().isEmpty());
        QVERIFY(d->sayfaVerisi(d->sira()).secim.isEmpty());
    }

    // Task 5 incelemesi (Minor 1): yeniden dizgi (pencere/punto) seçimi kaldırır ve yayar — seçim çubuğu eski
    // Genişletmesiz seçim (vurgu menüsü: işaretin kendi aralığı): uçlar kelime sınırına genişlemez.
    void secim_genisletmesiz_tam_aralik()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->sonraki();
        QVERIFY(bekle(*d));
        const auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 2);
        QVERIFY(!k.isEmpty());
        const Bolum& b = *v.bolum->bolum;
        d->secimAyarla(b.sira, k.first().first + 1, k.last().second - 1, false);
        const QVariantMap s = d->secim();
        QCOMPARE(s.value(u"bas"_s).toInt(), k.first().first + 1);
        QCOMPARE(s.value(u"son"_s).toInt(), k.last().second - 1);
        QCOMPARE(s.value(u"metin"_s).toString(),
                 b.metin.mid(k.first().first + 1, k.last().second - k.first().first - 2));
    }

    // dizginin konumunda kalmaz (plan: "yeniden dizgi seçimi ve çubuğu kapatır").
    void secim_yeniden_dizgide_temizlenir()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 2);
        QVERIFY(!k.isEmpty());
        d->secimAyarla(v.bolum->bolum->sira, k.first().first, k.last().second);
        QVERIFY(!d->secim().isEmpty());
        QSignalSpy degisti(d.get(), &OkuyucuDenetleyici::secimDegisti);
        d->kutuAyarla(QSizeF(420, TEK.height()), {});
        QVERIFY(bekle(*d));
        QVERIFY(degisti.size() >= 1);
        QVERIFY(d->secim().isEmpty());
        QVERIFY(d->sayfaVerisi(d->sira()).secim.isEmpty());
    }

    // Tek kelimelik seçimin Lügat dokunuşu kelimeAt'ınkiyle aynı; 64 kod noktasından uzun seçim Lügat'e gitmez.
    void secim_dokunusu_lugat_bicimi()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        const auto v = d->sayfaVerisi(d->sira());
        const auto k = kelimeler(v, 15);
        QVERIFY(!k.isEmpty());
        const Bolum& b = *v.bolum->bolum;
        const auto w = k[1];
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(w.first, w.second);
        QCOMPARE(r.size(), 1);
        const QVariantMap kelime = oge.kelimeAt(r.first().center());
        QVERIFY(!kelime.isEmpty());
        d->secimAyarla(b.sira, w.first, w.second);
        const QVariantMap secim = d->secimDokunusu();
        for (const QString& a : {u"kelime"_s, u"bolum"_s, u"bas"_s, u"son"_s, u"baglam"_s, u"baglamOfseti"_s,
                                 u"anlam"_s, u"konumJson"_s, u"sinir"_s})
            QCOMPARE(secim.value(a), kelime.value(a));
        // Çekirdek: 64 kod noktası sınırı.
        const auto uzun = secimDokunusu(b, {}, k.first().first, k.last().second);
        QVERIFY(b.metin.mid(k.first().first, k.last().second - k.first().first).simplified().size() > 64);
        QVERIFY(uzun && uzun->kelime.toUcs4().size() > 64);   // Lügat'e ulaşır: "Seçim uzun" (söz öbeği, S2)
        QVERIFY(uzun->kelime.size() <= 161);
        d->secimAyarla(b.sira, k.first().first, k.last().second);
        QVERIFY(!d->secim().isEmpty());
        QVERIFY(!d->secimDokunusu().isEmpty());
        // Boşluksuz uzun metin (kelime değil) yine gitmez.
        Bolum tek;
        tek.metin = QString(70, u'a');
        QVERIFY(!secimDokunusu(tek, {}, 0, 70));
        QVERIFY(secimDokunusu(tek, {}, 0, 64));
        // Herkul anlamı: öbekte yalnız bütününü kapsayan anlam; içindeki kelimeninki öbeğin manası gibi gösterilmez.
        Bolum cumle;
        cumle.metin = u"gel sahrânın Mâlik-i Ebedî, gör"_s;
        const auto anlam = [&](int bas, int son, int aBas, int aSon) {
            const auto s = secimDokunusu(cumle, {{aBas, aSon, EtkinAralik::Anlam, u"mana"_s}}, bas, son);
            return s ? s->anlam : u"YOK"_s;
        };
        QCOMPARE(anlam(4, 12, 4, 12), u"mana"_s);    // tek kelime
        QCOMPARE(anlam(4, 26, 4, 12), QString());    // "sahrânın Mâlik-i Ebedî"
        QCOMPARE(anlam(13, 26, 13, 26), u"mana"_s);  // "Mâlik-i Ebedî"
        QCOMPARE(anlam(12, 27, 13, 26), u"mana"_s);  // boşluk ve virgülüyle
        // 64'e kadar olan seçim gider: ilk kelimeden 64 kod noktası sığan kelimelere dek.
        int son = k.first().second;
        for (const auto& [a, c] : k)
            if (b.metin.mid(k.first().first, c - k.first().first).simplified().size() <= 64)
                son = c;
        const auto kisa = secimDokunusu(b, {}, k.first().first, son);
        QVERIFY(kisa);
        QCOMPARE(kisa->kelime, b.metin.mid(k.first().first, son - k.first().first).simplified());
        QCOMPARE(kisa->baglam.mid(kisa->baglamOfseti, kisa->kelime.size()), kisa->kelime);
    }

    // Yer imi ofseti sayfanın ortasındaysa o sayfada yerImi dolu, sonrakinde boş; yerImineGit o sayfaya götürür.
    void yer_imi_sayfa_araliginda()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        d->sonraki();
        QVERIFY(bekle(*d));
        const int sira = d->sira();
        const auto v = d->sayfaVerisi(sira);
        const int ofset = (v.sayfa().hamBas + v.sayfa().hamSon) / 2;
        YerImi y;
        y.anahtar = u"y1"_s;
        y.kitap = SOZLER;
        y.bolum = v.bolum->sira;
        y.konum = YerImi::karakterKonumu(ofset);
        y.baslik = u"s. 28"_s;
        y.olusturma = y.guncelleme = ZAMAN;
        YerImi baska = y;   // başka kitabınki yok sayılır
        baska.anahtar = u"y2"_s;
        baska.kitap = LEMALAR;
        QSignalSpy degisti(d.get(), &OkuyucuDenetleyici::yerImiDegisti);
        d->yerImleriAyarla({baska, y});
        QVERIFY(degisti.size() >= 1);
        QCOMPARE(d->yerImi(), u"y1"_s);
        const QVariantList l = d->yerImleriListesi();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().toMap().value(u"anahtar"_s).toString(), u"y1"_s);
        QCOMPARE(l.first().toMap().value(u"baslik"_s).toString(), u"s. 28"_s);
        QCOMPARE(l.first().toMap().value(u"bolumBasligi"_s).toString(), d->sayfaVerisi(sira).bolum->bolum->baslik);
        QCOMPARE(l.first().toMap().value(u"tarih"_s).toDateTime(), QDateTime::fromMSecsSinceEpoch(ZAMAN));
        d->sonraki();
        QVERIFY(bekle(*d));
        QCOMPARE(d->yerImi(), QString());
        d->yerImineGit(u"y1"_s);
        QVERIFY(bekle(*d));
        QCOMPARE(d->sira(), sira);
        QCOMPARE(d->yerImi(), u"y1"_s);
        QCOMPARE(d->konumHami(), d->ustSatirHami());
    }

    // hamAt: satırın dışındaki nokta -1; satırın yazısının sağındaki boşlukta satırın en yakın karakteri.
    void ham_at_satir_disi()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        const EkranSayfasi& s = *d->sayfa(d->sira());
        QCOMPARE(oge.bolum(), d->bolum());   // sürükleme seçimi bu bölümde (Task 6)
        QCOMPARE(oge.hamAt(QPointF(-5, -5)), -1);
        QCOMPARE(oge.hamAt(QPointF(10, s.yukseklik + 100)), -1);
        bool sagda = false;
        for (const SatirYeri& l : s.satirYerleri) {
            const QPointF p(TEK.width() - 1, (l.ust + l.alt) / 2);
            if (s.hamKonum(p))
                continue;   // satır kutunun sonuna dek dolu
            const int ham = oge.hamAt(p);
            QVERIFY(ham >= l.ham);
            QVERIFY(ham >= s.hamBas && ham < s.hamSon);
            sagda = true;
            break;
        }
        QVERIFY(sagda);
        // Yazının üstünde hamKonum ile aynı.
        const SatirYeri& l = s.satirYerleri.first();
        const QPointF p(20, (l.ust + l.alt) / 2);
        if (s.hamKonum(p))
            QCOMPARE(oge.hamAt(p), *s.hamKonum(p));
    }

    // Karar O10: Pırlanta notunun işaretin sayfasındaki kopyası ofsetsizdir (EkMetin). Üstüne basmak, sürüklemek ve Lügat
    // hiçbir şey yapmaz: noktadaki boş, kelime ve işaret yok, hamAt -1 (sürükleme seçimi metnin son satırında kalır);
    // bölümün hiçbir aralığı (seçim, vurgu, arama) kopyanın üstüne çizilmez.
    void ofsetsiz_not_secilmez()
    {
        sinama::kulliyatGerek();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(u"herkul:pirlanta:kirik-testi1-kirik-testi-182"_s);
        QVERIFY(bekle(*d));
        d->konumaGit(0, 0);
        QVERIFY(bekle(*d));
        QQuickWindow pencere;
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(d.get());
        oge.setSira(d->sira());
        const auto v = d->sayfaVerisi(d->sira());
        const EkranSayfasi& s = v.sayfa();
        QCOMPARE(s.basiliSira, 0);
        const auto kopya = std::find_if(s.ekMetinler.cbegin(), s.ekMetinler.cend(), [](const EkMetin& m) { return m.dipnot; });
        QVERIFY(kopya != s.ekMetinler.cend());
        const QString& metin = v.bolum->bolum->metin;
        const QList<QRectF> araliklar = s.araliginDikdortgenleri(0, int(metin.size()));
        int denenen = 0;
        const int satirSonu = kopya->satirSayisi < 0 ? kopya->duzen->lineCount() : kopya->ilkSatir + kopya->satirSayisi;
        for (int k = kopya->ilkSatir; k < satirSonu; ++k) {
            const QTextLine l = kopya->duzen->lineAt(k);
            const QRectF satir(kopya->konum + QPointF(l.x(), l.y()), QSizeF(l.naturalTextWidth(), l.height()));
            for (const QRectF& r : araliklar)
                QVERIFY(!r.intersects(satir));
            for (const qreal x : {0.05, 0.3, 0.5, 0.9}) {
                const QPointF p(satir.left() + x * satir.width(), satir.center().y());
                QVERIFY(!s.hamKonum(p));
                const QVariantMap n = oge.noktadaki(p);
                QCOMPARE(n.value(u"tur"_s).toString(), QString());
                QCOMPARE(n.value(u"kelime"_s).toBool(), false);
                QCOMPARE(n.value(u"hap"_s).toInt(), -1);
                QVERIFY(oge.kelimeAt(p).isEmpty());
                QVERIFY(oge.isaretAt(p).isEmpty());
                QCOMPARE(oge.hamAt(p), -1);
                ++denenen;
            }
        }
        QVERIFY(denenen >= 8);
        // Metnin son satırı seçilir: sürükleme orada kalır.
        const SatirYeri& son = s.satirYerleri.last();
        QVERIFY(oge.hamAt(QPointF(20, (son.ust + son.alt) / 2)) >= son.ham);
    }

    // Denetleyici kendi işlerine sahip çıkar: yıkıcıdan sonra onun başlattığı hiçbir dizgi işi sürmez (kuyruktakiler
    // başlamadan biter, sürenler beklenir). Yoksa süreç kapanırken (QTEST_MAIN exec() çağırmaz, aboutToQuit gelmez)
    // havuz QGuiApplication'dan sonra beklenir ve süren dizgi yazı tipi veritabanına erişip çöker.
    void yikici_kendi_islerini_bekler()
    {
        sinama::kulliyatGerek();
        Uclar u;
        for (int tur = 0; tur < 3; ++tur) {
            {
                auto d = denetleyici(u);
                d->kutuAyarla(TEK, {});
                d->ac(SOZLER);
                QTRY_VERIFY_WITH_TIMEOUT(d->hazir(), 30000);
                // Sayım ya da komşu bölüm işi havuzda gerçekten çalışırken yıkılır (Sözler'in 40'ı aşkın bölümü sayılmadı).
                QVERIFY(!d->bosta(true));
                QTRY_VERIFY_WITH_TIMEOUT(OkuyucuDenetleyici::surenIsSayisi() > 0, 30000);
            }
            QCOMPARE(OkuyucuDenetleyici::surenIsSayisi(), 0);
        }
    }

    // Uygulama sayım sürerken, yeniden dizginin hemen ardından kapanır: aboutToQuit (exec()'ten dönüş) denetleyicinin
    // yıkıcısından önce gelir ve sayım havuzunda sırada bekleyen iş vardır. Kapanış süreli biter: sıradaki iş atılırsa
    // QFuture'ı hiç bitmez ve yıkıcı süresiz bekler. "Kapanıyor" bayrağı süreç boyu kalır: kendi CTest girdisi.
    void sayim_surerken_kapanis_asilmaz()
    {
        sinama::kulliyatGerek();
        KELAM_YAVAS();
        Uclar u;
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        d->ac(SOZLER);
        QTRY_VERIFY_WITH_TIMEOUT(d->hazir(), 30000);
        auto* sayim = qApp->findChild<QThreadPool*>(u"kelam-okuyucu-sayim"_s);
        QVERIFY(sayim);
        // Sayım havuzu dolu tutulur; yeniden dizginin sayımı arkasında sırada kalır.
        QSemaphore birak;
        sayim->start([&birak] { birak.acquire(); });
        Ayarlar::ornek()->puntoAyarla(Ayarlar::ornek()->punto() + 1);
        QVERIFY(!d->bosta());
        QVERIFY(bekle(*d));
        QVERIFY(!d->bosta(true));

        QSemaphore bitti;
        std::thread bekci([&bitti] {
            if (!bitti.tryAcquire(1, 60000)) {
                std::fputs("sayim_surerken_kapanis_asilmaz: kapanış 60 sn'de bitmedi\n", stderr);
                std::_Exit(3);
            }
        });
        std::thread birakan([&birak] {   // aboutToQuit havuzu bekler; iş kapanış başladıktan sonra biter
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            birak.release();
        });
        QElapsedTimer sure;
        sure.start();
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        QCoreApplication::exec();
        d.reset();
        const qint64 ms = sure.elapsed();
        bitti.release();
        bekci.join();
        birakan.join();
        qInfo("Kapanış: %lld ms", ms);
        QCOMPARE(OkuyucuDenetleyici::surenIsSayisi(), 0);
    }

    // Kendi CTest girdisinde (taze süreç, soğuk külliyat ve yazı tipleri): kayıtlı konum Sözler'in en büyük bölümünde
    // (24, Yirmi Beşinci Söz) → ac()'tan ilk sayfanın hazır olmasına dek < 300 ms (global kısıt; yavaş makinede
    // KELAM_ACILIS_SINIRI_MS). Ölçü SureOlcer'in: yük altında duvar saati uzar, işlemci süresi uzamaz.
    void kitap_acilisi_300ms_altinda()
    {
        sinama::kulliyatGerek();
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        const qint64 sinir = qEnvironmentVariableIsSet("KELAM_ACILIS_SINIRI_MS")
                                 ? qEnvironmentVariableIntValue("KELAM_ACILIS_SINIRI_MS") : 300;
        const Bolum b24 = Kulliyat(Kaynaklar::herkulKoku()).bolum(*Kulliyat(Kaynaklar::herkulKoku()).kitap(SOZLER), 24);
        const int ham = int(b24.metin.size() / 2);
        Uclar u;
        KitapDurumu k;
        k.konumJson = konum::olustur(b24, ham, konum::sayfaSirasi(b24, ham), int(b24.sayfalar.size()));
        u.durumlar.insert(SOZLER, k);
        // Ortak külliyat bu süreçte soğuk (b24 ayrı nesneyle okundu).
        auto d = denetleyici(u);
        d->kutuAyarla(TEK, {});
        SureOlcer sure;
        sure.baslat();
        d->ac(SOZLER);
        QTRY_VERIFY_WITH_TIMEOUT(d->hazir(), 5000);
        const qint64 ms = sure.olcu();
        qInfo("Sözler bölüm 24 (%lld karakter) soğuk açılış: %lld ms (duvar %lld, işlemci %lld)",
              qint64(b24.metin.size()), ms, sure.duvarMs(), sure.islemciMs());
        QCOMPARE(d->bolum(), 24);
        QVERIFY(icerir(d->sayfa(d->sira()), ham));
        QVERIFY2(ms < sinir, qPrintable(u"%1 ms (sınır %2; duvar %3)"_s.arg(ms).arg(sinir).arg(sure.duvarMs())));
        // Sayım ve komşu bölümler bitsin: süreç onlar sürerken kapanmaz.
        QVERIFY(bekle(*d, true));
    }
};

QTEST_MAIN(TstOkuyucu)
#include "tst_okuyucu.moc"
