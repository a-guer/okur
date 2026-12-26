// Okuyucunun işaret işlemleri (okuma araçları Task 5): IsaretDenetleyici, gerçek VeriVekili (geçici dizinde,
// "kelam-veri" iş parçacığı) + IsaretVekili + varsayılan kurucuyla OkuyucuDenetleyici (Sözler, gerçek külliyat).

#include <QtTest>

#include <QTextDocument>

#include <QClipboard>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QSemaphore>
#include <QThreadPool>

#include <array>
#include <cmath>
#include <memory>

#include "arayuz/Ayarlar.h"
#include "arayuz/IsaretDenetleyici.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/IsaretlerModeli.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/CizimDugumleri.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/SayfaOgesi.h"
#include "arayuz/Tema.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/DisaAktarim.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/Konum.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
const QSizeF TEK(632, 560);

bool bekle(const std::function<bool()>& kosul, int ms = 60000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (kosul())
            return true;
        QTest::qWait(5);
    }
    return false;
}

struct Ortam {
    QTemporaryDir dizin;
    VeriVekili* veri = VeriVekili::ornek();
    IsaretVekili* vekil = IsaretVekili::ornek();
    std::unique_ptr<OkuyucuDenetleyici> oku;
    std::unique_ptr<IsaretDenetleyici> isaretci;

    bool baslat()
    {
        veri->baslat(dizin.path());
        if (!bekle([this] { return veri->hazir(); }, 10000))
            return false;
        oku = std::make_unique<OkuyucuDenetleyici>();
        oku->kutuAyarla(TEK, {});
        oku->ac(SOZLER);
        isaretci = std::make_unique<IsaretDenetleyici>();
        isaretci->setOkuyucu(oku.get());
        // Bölüm 0'ın ikinci basılı sayfası (ilki kısa başlık sayfası olabilir).
        if (!yerlesti())
            return false;
        oku->sonraki();
        return yerlesti();
    }
    // Yazımlar veri iş parçacığından döndü (bekleyen yok: hepsi bir anlık görüntüde) ve okuyucu boşta (çapalama dahil).
    // Yazım sırası vekilde süreç boyunca artar, veri oturumununki sıfırdan başlar: sonYazim == yazimSayaci denenmez.
    bool yerlesti()
    {
        return bekle([this] {
            return vekil->bekleyenYazimSayisi() == 0 && oku->bosta(false);
        });
    }
    OkuyucuDenetleyici::SayfaVerisi sayfa() const { return oku->sayfaVerisi(oku->sira()); }
    const Bolum& bolum() const { return *sayfa().bolum->bolum; }
    // Sayfanın ortasından n ardışık (her biri ≥ 3 harf, tek blokta, yumuşak tiresiz) kelime.
    QList<std::pair<int, int>> kelimeler(int n) const
    {
        const auto v = sayfa();
        const Bolum& b = *v.bolum->bolum;
        QList<std::pair<int, int>> hepsi;
        for (auto it = kelimeDeseni().globalMatch(b.metin, v.sayfa().hamBas); it.hasNext();) {
            const auto m = it.next();
            if (m.capturedStart() >= v.sayfa().hamSon)
                break;
            hepsi.append({int(m.capturedStart()), int(m.capturedEnd())});
        }
        for (qsizetype i = hepsi.size() / 3; i + n <= hepsi.size(); ++i) {
            const auto l = hepsi.mid(i, n);
            const QString t = b.metin.mid(l.first().first, l.last().second - l.first().first);
            bool uygun = !t.contains(QChar(0x00AD)) && !t.contains(QChar(0x2028)) && !t.contains(u'\n');
            for (const auto& [a, c] : l)
                uygun = uygun && c - a >= 3;
            if (uygun)
                return l;
        }
        return {};
    }
    QList<Isaret> isaretler() const { return vekil->kitapIsaretleri(SOZLER); }
    ~Ortam()
    {
        isaretci.reset();
        if (oku)
            oku->kapat();
        oku.reset();
        veri->durdur();
    }
};

// Dışa aktarma sınamalarının işareti (Android BookNotesExportFormatterTest.note).
Isaret aktarimIsareti(const QString& secili, const QString& notMetni, int bolum, const QString& tur = TUR_VURGU)
{
    Isaret i;
    i.anahtar = yeniAnahtar();
    i.kitap = u"kitap"_s;
    i.bolum = bolum;
    i.son = int(secili.size());
    i.secili = secili;
    i.notMetni = notMetni;
    i.renk = u"#FFEB3B"_s;
    i.tur = tur;
    i.olusturma = bolum;
    return i;
}

// Notlar modeli sınamalarının ortamı: gerçek VeriVekili (geçici dizin) + IsaretVekili + gerçek külliyat; okuyucu yok.
struct ModelOrtami {
    QTemporaryDir dizin;
    VeriVekili* veri = VeriVekili::ornek();
    IsaretVekili* vekil = IsaretVekili::ornek();
    std::shared_ptr<const Kulliyat> kulliyat = ortakKulliyat();
    qint64 simdi = QDateTime::currentMSecsSinceEpoch();
    std::unique_ptr<IsaretlerModeli> model;

    bool baslat()
    {
        veri->baslat(dizin.path());
        if (!bekle([this] { return veri->hazir(); }, 10000))
            return false;
        model = std::make_unique<IsaretlerModeli>(vekil, veri, kulliyat, [this] { return simdi; });
        return true;
    }
    Bolum bolum(const QString& kitap, int sira) const { return kulliyat->bolum(*kulliyat->kitap(kitap), sira); }
    // Bölüm metninde [bas, son) işareti (vurgu konumlarıyla, Android planlayıcı yolu).
    Isaret isaret(const Bolum& b, const QString& kitap, int bas, int son, const QString& tur, const QString& notMetni,
                  qint64 olusturma) const
    {
        Isaret i;
        i.anahtar = yeniAnahtar();
        i.kitap = kitap;
        i.bolum = b.sira;
        i.bas = bas;
        i.son = son;
        i.secili = b.metin.mid(bas, son - bas);
        const auto [bk, sk] = vurguKonumlari(b.metin, bas, son, i.secili, konum::href(b.sira));
        i.basKonum = bk;
        i.sonKonum = sk;
        i.notMetni = notMetni;
        i.renk = tur == TUR_BOLUM ? BOLUM_NOTU_RENGI : renkBasvurusu(0, tur);
        i.tur = tur;
        i.olusturma = i.guncelleme = olusturma;
        return i;
    }
    void yaz(const QList<Isaret>& l)
    {
        IsaretPlani p;
        p.eklenen = l;
        vekil->planUygula(p);
    }
    YerImi yerImi(const Bolum& b, const QString& kitap, int ofset, qint64 olusturma)
    {
        const int sira = konum::sayfaSirasi(b, ofset);
        YerImi y = yeniYerImi(b, kitap, ofset, sira, int(b.sayfalar.size()), olusturma);
        vekil->yerImiYaz(y);
        return y;
    }
    bool yerlesti()
    {
        return bekle([this] { return vekil->bekleyenYazimSayisi() == 0; });
    }
    ~ModelOrtami()
    {
        model.reset();
        veri->durdur();
    }
};

// CIE76 ΔE (sRGB → Lab, D65): iki rengin göze uzaklığı (~2 fark edilir, ≥ 25 açıkça başka renk).
double deltaE(const QColor& a, const QColor& b)
{
    const auto lab = [](const QColor& c) {
        const auto d = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        const double r = d(c.redF()), g = d(c.greenF()), bl = d(c.blueF());
        const double x = (0.4124 * r + 0.3576 * g + 0.1805 * bl) / 0.95047, y = 0.2126 * r + 0.7152 * g + 0.0722 * bl,
                     z = (0.0193 * r + 0.1192 * g + 0.9505 * bl) / 1.08883;
        const auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116; };
        return std::array<double, 3>{116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))};
    };
    const auto p = lab(a), q = lab(b);
    return std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
}

// Basılı sayfa numarası (Sözler'de her bölümde basılı sayfa var).
int basiliNo(const Bolum& b, int ofset)
{
    return b.sayfalar.at(konum::sayfaSirasi(b, ofset)).no.value_or(-1);
}

} // namespace

class TstIsaretler : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(YaziTipleri::yukle());
        Ayarlar* a = Ayarlar::ornek();
        a->puntoAyarla(20);
        a->satirAyarla(1.8);
        a->kitapYazisiAyarla(0);
        a->ikiYanaAyarla(true);
        a->ciftSayfaAyarla(false);
        a->temaKipiAyarla(0);
    }

    // Seçim → vurgu: yuva 3 alfa 40, selectedText seçimin metni, seçim temizlenir; okuyucu çizer.
    void vurgula_seciliyi_yazar()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(3);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k.first().first, k.last().second);
        const QString metin = o.oku->secim().value(u"metin"_s).toString();
        QVERIFY(!metin.isEmpty());
        o.isaretci->vurgula(3);
        QVERIFY(o.oku->secim().isEmpty());
        QList<Isaret> l = o.isaretler();   // iyimser: hemen
        QCOMPARE(l.size(), 1);
        QVERIFY(o.yerlesti());
        l = o.isaretler();
        QCOMPARE(l.size(), 1);
        const Isaret& i = l.first();
        QCOMPARE(i.renk, u"@highlight-slot:3:40"_s);
        QCOMPARE(i.tur, TUR_VURGU);
        QCOMPARE(i.secili, metin);
        QCOMPARE(i.bolum, b);
        QCOMPARE(i.bas, k.first().first);
        QCOMPARE(i.son, k.last().second);
        QVERIFY(i.notMetni.isEmpty());
        QVERIFY(i.basKonum && i.sonKonum);
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 1);
        QVERIFY(!o.sayfa().vurgular.isEmpty());
        QCOMPARE(o.isaretci->isaret(i.anahtar).value(u"yuva"_s).toInt(), 3);
        // Seçim yokken no-op.
        o.isaretci->vurgula(0);
        QCOMPARE(o.isaretler().size(), 1);
    }

    // --- Kendiliğinden renk (Görev 9b, §7.10): vurgula() yuva vermeden; renk sayfanın kullanılmayan ilk yuvası ---

    // Sayfanın (vurgunun başladığı kitap sayfası) art arda vurguları: kelimeler tek tek, sırayla. Yuvalar.
    static QList<int> sirayla(Ortam& o, const QList<std::pair<int, int>>& kelimeler)
    {
        QList<int> yuvalar;
        const int b = o.bolum().sira;
        for (const auto& [bas, son] : kelimeler) {
            o.oku->secimAyarla(b, bas, son);
            o.isaretci->vurgula();
            if (!o.oku->secim().isEmpty() || !o.yerlesti())
                return {};
            for (const Isaret& i : o.isaretler())
                if (i.bas == bas && i.son == son)
                    yuvalar << renkYuvasi(i.renk).value_or(-1);
        }
        return yuvalar;
    }
    static bool tekSayfada(const Ortam& o, const QList<std::pair<int, int>>& k)
    {
        const auto s = anytype::notSayfasi(o.bolum(), k.first().first);
        return std::all_of(k.cbegin(), k.cend(), [&](const auto& w) { return anytype::notSayfasi(o.bolum(), w.first) == s; });
    }

    // Araya sayfa girmedikçe renkler sırayla değişir: 0, 1, … 5. Seçim temizlenir, kayıt yuva başvurusu taşır.
    void renkler_sirayla()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(6);
        QVERIFY(k.size() == 6 && tekSayfada(o, k));
        QCOMPARE(sirayla(o, k), (QList<int>{0, 1, 2, 3, 4, 5}));
        for (const Isaret& i : o.isaretler())
            QCOMPARE(i.renk, renkBasvurusu(*renkYuvasi(i.renk), TUR_VURGU));
        QCOMPARE(o.oku->cozulmusIsaretler(o.bolum().sira).size(), 6);
    }

    // Yeni kitap sayfasında renkler yuva 0'dan yeniden başlar; önceki sayfa sırasını sürdürür.
    void yeni_sayfa_bastan()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto ilk = o.kelimeler(2);
        QVERIFY(ilk.size() == 2 && tekSayfada(o, ilk));
        QCOMPARE(sirayla(o, ilk), (QList<int>{0, 1}));
        const int b = o.bolum().sira;
        const auto eskiSayfa = anytype::notSayfasi(o.bolum(), ilk.first().first);
        QList<std::pair<int, int>> sonraki;
        for (int n = 0; n < 12 && sonraki.isEmpty(); ++n) {
            o.oku->sonraki();
            QVERIFY(o.yerlesti());
            if (o.bolum().sira != b)
                break;
            const auto k = o.kelimeler(1);
            if (!k.isEmpty() && anytype::notSayfasi(o.bolum(), k.first().first) != eskiSayfa)
                sonraki = k;
        }
        QVERIFY2(!sonraki.isEmpty(), "aynı bölümde sonraki kitap sayfası bulunamadı");
        QCOMPARE(sirayla(o, sonraki), QList<int>{0});
    }

    // Silinen vurgunun rengi boşa çıkar: sıradaki vurgu onu alır.
    void silinen_renk_yeniden_kullanilir()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(4);
        QVERIFY(k.size() == 4 && tekSayfada(o, k));
        QCOMPARE(sirayla(o, k.mid(0, 3)), (QList<int>{0, 1, 2}));
        QString ikinci;
        for (const Isaret& i : o.isaretler())
            if (i.bas == k[1].first)
                ikinci = i.anahtar;
        o.isaretci->sil(ikinci);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.isaretler().size(), 2);
        QCOMPARE(sirayla(o, k.mid(3, 1)), QList<int>{1});
    }

    // Altı renk de sayfada kullanılmışsa yedinci vurgu en son yapılanın ardındaki renktir: 5 → 0, sonra 1.
    void yedinci_vurgu_basa_doner()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(8);
        QVERIFY(k.size() == 8 && tekSayfada(o, k));
        QCOMPARE(sirayla(o, k), (QList<int>{0, 1, 2, 3, 4, 5, 0, 1}));
    }

    // --- P44 "not kaybolmaz" (Görev 9b düzeltme turu 1, C1): vurgulama ve silme notları silmez, kırpmaz, taşımaz ---

    // Seçimden "Not al" kaydı (Defter'in ilk yazımı gibi).
    static Isaret notAlKaydi(Ortam& o, int bas, int son, const QString& metin)
    {
        o.oku->secimAyarla(o.bolum().sira, bas, son);
        Isaret i = o.isaretci->notAl().value(u"isaret"_s).value<Isaret>();
        i.notMetni = metin;
        IsaretPlani p;
        p.eklenen << i;
        o.vekil->planUygula(p);
        return i;
    }
    static std::optional<Isaret> kayit(const Ortam& o, const QString& anahtar)
    {
        for (const Isaret& i : o.isaretler())
            if (i.anahtar == anahtar)
                return i;
        return std::nullopt;
    }

    // "Not al" notunun cümlesi (ve dahası) vurgulanır: not, alıntısı ve noktası aynen kalır; yeni vurgu bütün seçimde.
    void not_al_ustune_vurgu_notu_silmez()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(6);
        QVERIFY(k.size() == 6);
        const Isaret n = notAlKaydi(o, k[1].first, k[3].second, u"cümlenin notu"_s);
        QVERIFY(o.yerlesti());
        const Isaret once = *kayit(o, n.anahtar);
        for (const auto& [a, z] : {std::pair{0, 5}, std::pair{2, 4}}) {   // tümüyle ve yarım örten
            o.oku->secimAyarla(o.bolum().sira, k[a].first, k[z].second);
            o.isaretci->vurgula();
            QVERIFY(o.yerlesti());
            const std::optional<Isaret> sonra = kayit(o, n.anahtar);
            QVERIFY2(sonra, "Not al kaydı silindi");
            QCOMPARE(sonra->notMetni, once.notMetni);
            QCOMPARE(sonra->secili, once.secili);
            QCOMPARE(sonra->bas, once.bas);
            QCOMPARE(sonra->son, once.son);
            QCOMPARE(sonra->sonKonum, once.sonKonum);   // not noktası (📓) yerinde
        }
    }

    // Notlu vurgunun yarısı yeniden vurgulanır: notlu vurgu olduğu gibi kalır; yeni vurgu yalnız çakışmayan kısma düşer.
    void notlu_vurgu_yarim_ortulunce_korunur()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(6);
        QVERIFY(k.size() == 6);
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k[0].first, k[2].second);
        o.isaretci->vurgula();
        QVERIFY(o.yerlesti());
        const QString v = o.isaretler().first().anahtar;
        o.isaretci->notYaz(v, u"vurgunun notu"_s);
        QVERIFY(o.yerlesti());
        const Isaret once = *kayit(o, v);
        o.oku->secimAyarla(b, k[1].first, k[4].second);
        o.isaretci->vurgula();
        QVERIFY(o.yerlesti());
        const std::optional<Isaret> sonra = kayit(o, v);
        QVERIFY2(sonra, "notlu vurgu silindi");
        QCOMPARE(sonra->notMetni, u"vurgunun notu"_s);
        QCOMPARE(std::pair(sonra->bas, sonra->son), std::pair(once.bas, once.son));
        QCOMPARE(sonra->renk, once.renk);
        QCOMPARE(o.isaretler().size(), 2);
        for (const Isaret& i : o.isaretler())
            if (i.anahtar != v) {
                QCOMPARE(i.bas, once.son);          // yalnız çakışmayan kısım
                QCOMPARE(i.son, k[4].second);
                QVERIFY(i.notMetni.isEmpty());
            }
    }

    // Notlu vurgu tümüyle örtülür (içinden ya da aynısı seçilir): yeni vurgu oluşmaz, kısa bilgi gösterilir.
    void notlu_vurgu_tam_ortulunce_yeni_vurgu_olusmaz()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(4);
        QVERIFY(k.size() == 4);
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k[0].first, k[3].second);
        o.isaretci->vurgula();
        QVERIFY(o.yerlesti());
        const QString v = o.isaretler().first().anahtar;
        o.isaretci->notYaz(v, u"kalsın"_s);
        QVERIFY(o.yerlesti());
        QSignalSpy bilgi(o.isaretci.get(), &IsaretDenetleyici::bildirim);
        for (const auto& [a, z] : {std::pair{1, 2}, std::pair{0, 3}}) {
            o.oku->secimAyarla(b, k[a].first, k[z].second);
            o.isaretci->vurgula();
            QVERIFY(o.yerlesti());
            QCOMPARE(o.isaretler().size(), 1);
            QCOMPARE(kayit(o, v)->notMetni, u"kalsın"_s);
            QVERIFY(o.oku->secim().isEmpty());
        }
        QCOMPARE(bilgi.size(), 2);
        QCOMPARE(bilgi.first().first().toString(), IsaretDenetleyici::NOTLU_VURGU_KORUNDU);
    }

    // Notsuz vurgu Sil'le kaldırılır: aralığındaki "Not al" notu kalır.
    void notsuz_vurgu_silinince_not_al_kalir()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(5);
        QVERIFY(k.size() == 5);
        const Isaret n = notAlKaydi(o, k[1].first, k[2].second, u"silinmesin"_s);
        QVERIFY(o.yerlesti());
        o.oku->secimAyarla(o.bolum().sira, k[0].first, k[4].second);
        o.isaretci->vurgula();
        QVERIFY(o.yerlesti());
        QString vurgu;
        for (const Isaret& i : o.isaretler())
            if (i.anahtar != n.anahtar)
                vurgu = i.anahtar;
        QVERIFY(!vurgu.isEmpty());
        o.isaretci->sil(vurgu);
        QVERIFY(o.yerlesti());
        QVERIFY(!kayit(o, vurgu));
        const std::optional<Isaret> kalan = kayit(o, n.anahtar);
        QVERIFY2(kalan, "Not al kaydı silindi");
        QCOMPARE(kalan->notMetni, u"silinmesin"_s);
    }

    // Var olan [a, b) vurgusunun ortasından başlayan yeni vurgu: sol parça anahtarını korur, yeni eklenir
    // (planlayıcı: araligiDegistir).
    void vurgula_ust_uste_kirpar()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(6);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k[0].first, k[3].second);
        o.isaretci->vurgula(0);
        QVERIFY(o.yerlesti());
        const QString eski = o.isaretler().first().anahtar;
        o.oku->secimAyarla(b, k[2].first, k[5].second);
        o.isaretci->vurgula(1);
        QVERIFY(o.yerlesti());
        const QList<Isaret> l = o.isaretler();
        QCOMPARE(l.size(), 2);
        const auto sol = std::find_if(l.cbegin(), l.cend(), [&](const Isaret& i) { return i.anahtar == eski; });
        QVERIFY(sol != l.cend());
        QCOMPARE(sol->bas, k[0].first);
        QCOMPARE(sol->son, k[2].first);
        QCOMPARE(sol->secili, o.bolum().metin.mid(k[0].first, k[2].first - k[0].first));
        QCOMPARE(sol->renk, renkBasvurusu(0, TUR_VURGU));
        const auto yeni = std::find_if(l.cbegin(), l.cend(), [&](const Isaret& i) { return i.anahtar != eski; });
        QCOMPARE(yeni->bas, k[2].first);
        QCOMPARE(yeni->son, k[5].second);
        QCOMPARE(yeni->renk, renkBasvurusu(1, TUR_VURGU));
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 2);
    }

    // Task 5 incelemesi (Minor 2): iyimser yazımdan hemen sonra (yeni vurgu henüz çapalanmadan) üst üste ikinci
    // vurgu ilkini yine kırpar: çapalaması süren işaret saklanan ofsetleriyle mevcut sayılır.
    void ust_uste_capalama_surerken_kirpar()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(6);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        // Çapalama havuzunu (tek iş parçacıklı) tut: iş, QFuture::then bağlanmadan biterse devam vurgula() içinde
        // hemen çalışır ve "çapalama sürüyor" ön koşulu kendiliğinden bozulurdu (ara sıra düşen sınama).
        QThreadPool* capaHavuzu = qApp->findChild<QThreadPool*>(u"kelam-okuyucu-capa"_s);
        QVERIFY(capaHavuzu);
        QSemaphore tut;
        capaHavuzu->start([&tut] { tut.acquire(); });
        auto birak = qScopeGuard([&tut] { tut.release(); });
        o.oku->secimAyarla(b, k[0].first, k[3].second);
        o.isaretci->vurgula(0);
        QCOMPARE(o.isaretler().size(), 1);
        const QString eski = o.isaretler().first().anahtar;
        QVERIFY(o.oku->cozulmusIsaretler(b).isEmpty());   // çapalama sürüyor (havuz tutuluyor)
        o.oku->secimAyarla(b, k[2].first, k[5].second);
        o.isaretci->vurgula(1);
        birak.dismiss();
        tut.release();
        QVERIFY(o.yerlesti());
        const QList<Isaret> l = o.isaretler();
        QCOMPARE(l.size(), 2);
        const auto sol = std::find_if(l.cbegin(), l.cend(), [&](const Isaret& i) { return i.anahtar == eski; });
        QVERIFY(sol != l.cend());
        QCOMPARE(sol->bas, k[0].first);
        QCOMPARE(sol->son, k[2].first);
        const auto yeni = std::find_if(l.cbegin(), l.cend(), [&](const Isaret& i) { return i.anahtar != eski; });
        QCOMPARE(yeni->bas, k[2].first);
        QCOMPARE(yeni->son, k[5].second);
        // Aynı bölümde çapalanıp çözülemeyen (kaymış, bulunamayan) işaret ise mevcut sayılmaz: dokunulmaz.
        Isaret kayip = *yeni;
        kayip.anahtar = yeniAnahtar();
        kayip.secili = u"Bu cümle külliyatta hiç geçmez zzqx"_s;
        kayip.bas = k[0].first;
        kayip.son = k[5].second;
        std::tie(*kayip.basKonum, *kayip.sonKonum) =
            vurguKonumlari(o.bolum().metin, kayip.bas, kayip.son, kayip.secili, konum::href(b));
        IsaretPlani p;
        p.eklenen << kayip;
        o.vekil->planUygula(p);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 2);   // kayıp çizilmez
        o.oku->secimAyarla(b, k[1].first, k[1].second);
        o.isaretci->vurgula(2);
        QVERIFY(o.yerlesti());
        const auto hala = std::find_if(o.isaretler().cbegin(), o.isaretler().cend(),
                                       [&](const Isaret& i) { return i.anahtar == kayip.anahtar; });
        QVERIFY(hala != o.isaretler().cend());
        QCOMPARE(hala->bas, kayip.bas);
        QCOMPARE(hala->son, kayip.son);
    }

    // Kaydın onayı (veri iş parçacığının anlık görüntüsü) işaretin yalnız güncelleme zamanını değiştirir (iyimserde GUI
    // saati, kayıtta HLC damgası): yeniden çapalanırken çizim kalır. Yoksa vurgu bir an kaybolur, V menüsü onu atlar
    // (Görev 9 A2-17: qml_isaret test_klavyeyle_vurgu_menusu kararsızlığı). Gerçek değişiklik (renk) hemen kalkar.
    void yalniz_zamani_degisen_isaretin_cizimi_kalir()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(3);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k.first().first, k.last().second);
        o.isaretci->vurgula(0);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 1);
        const Isaret ilk = o.isaretler().first();
        QThreadPool* capaHavuzu = qApp->findChild<QThreadPool*>(u"kelam-okuyucu-capa"_s);
        QVERIFY(capaHavuzu);
        QSemaphore tut;
        capaHavuzu->start([&tut] { tut.acquire(); });
        auto birak = qScopeGuard([&tut] { tut.release(); });
        Isaret zamani = ilk;
        zamani.guncelleme += 1234;
        IsaretPlani p;
        p.guncellenen << zamani;
        o.vekil->planUygula(p);
        QCOMPARE(o.isaretler().first().guncelleme, zamani.guncelleme);
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 1);   // çapalama sürüyor ama çizim kaldı
        Isaret renkli = zamani;
        renkli.renk = u"@highlight-slot:2:40"_s;
        IsaretPlani r;
        r.guncellenen << renkli;
        o.vekil->planUygula(r);
        QVERIFY(o.oku->cozulmusIsaretler(b).isEmpty());   // renk değişti: eski çizim kalkar
        birak.dismiss();
        tut.release();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 1);
        QCOMPARE(o.oku->cozulmusIsaretler(b).first().renk, renkli.renk);
    }

    // Görev 9, "Not al" (§7.1): kayıt yazmaz, Defter'e taslak verir (kayıt ilk yazıyla doğar). Taslak: seçimin aralığı ve
    // alıntısı, NOT_RENGI; not noktası seçimin bittiği cümlenin sonu, endLocatorJson'da. Seçim temizlenir.
    void not_al_taslak_ve_cumle_sonu()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.isaretci->notAl().isEmpty());   // seçim yok
        const auto k = o.kelimeler(2);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k.first().first, k.last().second);
        const QVariantMap t = o.isaretci->notAl();
        QVERIFY(o.oku->secim().isEmpty());
        QVERIFY(o.isaretler().isEmpty());
        QVERIFY(t.value(u"yeni"_s).toBool());
        const Isaret i = t.value(u"isaret"_s).value<Isaret>();
        QCOMPARE(t.value(u"anahtar"_s).toString(), i.anahtar);
        QCOMPARE(i.kitap, SOZLER);
        QCOMPARE(i.bolum, b);
        QCOMPARE(i.bas, k.first().first);
        QCOMPARE(i.son, k.last().second);
        QCOMPARE(i.secili, o.bolum().metin.mid(i.bas, i.son - i.bas));
        QCOMPARE(i.renk, NOT_RENGI);
        QCOMPARE(i.tur, TUR_VURGU);
        QVERIFY(i.notMetni.isEmpty());
        const int nokta = anytype::cumleSonu(o.bolum(), i.son);
        QVERIFY(nokta >= i.son);
        QCOMPARE(t.value(u"nokta"_s).toInt(), nokta);
        QCOMPARE(t.value(u"bolum"_s).toInt(), b);
        const QJsonObject bas = QJsonDocument::fromJson(i.basKonum->toUtf8()).object();
        const QJsonObject son = QJsonDocument::fromJson(i.sonKonum->toUtf8()).object();
        QCOMPARE(bas.value(u"textPosition"_s).toInt(), i.bas);
        QCOMPARE(son.value(u"textPosition"_s).toInt(), nokta);
        QCOMPARE(son.value(u"exact"_s).toString(), i.secili);

        // Taslağın 📓'ü kayıt yokken de cümle sonunda görünür: dizgi orada dipnot hapı gibi yer açar (düzeltme turu 1, I1).
        o.oku->notTaslagiGoster(b, nokta, i.anahtar);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.sayfa().notlar.size(), 1);
        QCOMPARE(o.sayfa().notlar.first().anahtar, i.anahtar);
        const auto yeriDogru = [&] {
            const EkranSayfasi sayfa = o.sayfa().sayfa();
            int son = nokta;
            while (o.bolum().metin.at(son - 1).isSpace())
                --son;
            QList<qreal> tabanlar;
            const QList<QRectF> r = sayfa.araliginDikdortgenleri(son - 1, son, &tabanlar);
            const QRectF k = o.sayfa().notlar.first().kutu;
            // Son harfin hemen sağında, altı taban çizgisinin 1 px üstünde, büyük harf hizasında; kare.
            QVERIFY2(!r.isEmpty() && k.left() >= r.last().right() && k.left() <= r.last().right() + 4,
                     qPrintable(u"kutu %1, harf sağı %2"_s.arg(k.left()).arg(r.isEmpty() ? -1 : r.last().right())));
            QVERIFY(qAbs(k.bottom() - (tabanlar.last() - 1)) <= 1);
            QCOMPARE(k.width(), k.height());
            QVERIFY(k.height() >= 20);
            // Sonraki yazılı harfe binmez.
            int j = nokta;
            while (j < o.bolum().metin.size() && o.bolum().metin.at(j).isSpace())
                ++j;
            const QList<QRectF> sonraki = sayfa.araliginDikdortgenleri(j, j + 1);
            if (!sonraki.isEmpty() && qAbs(sonraki.first().center().y() - r.last().center().y()) < 2)
                QVERIFY(!k.intersects(sonraki.first()));
        };
        yeriDogru();

        // Yazılan kayıt metni boyamaz; işareti yine cümle sonunda, notun yazısıyla.
        Isaret yazilan = i;
        yazilan.notMetni = u"Notum"_s;
        IsaretPlani plan;
        plan.eklenen << yazilan;
        o.vekil->planUygula(plan);
        o.oku->notTaslagiKaldir(i.anahtar);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->cozulmusIsaretler(b).size(), 1);
        QVERIFY(o.sayfa().vurgular.isEmpty());
        QCOMPARE(o.sayfa().notlar.size(), 1);
        QCOMPARE(o.sayfa().notlar.first().anahtar, i.anahtar);
        QCOMPARE(o.sayfa().notlar.first().metin, u"Notum"_s);
        yeriDogru();
        // Var olan işaretin taslağı: kaydın kendisi, yeni değil.
        const QVariantMap v = o.isaretci->notAl(i.anahtar);
        QVERIFY(!v.value(u"yeni"_s).toBool());
        QCOMPARE(v.value(u"isaret"_s).value<Isaret>(), *o.vekil->ozet().isaret(i.anahtar));
    }

    // Sayfaya not (tasarım 2026-12-24 N3, N4, N9): seçimsiz; ekranda biten son cümle seçilip "Not al" denmiş gibi. Kayıt yazmaz.
    void sayfa_notu_not_al_taslagidir()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const Bolum& b = o.bolum();
        const auto [bas, son] = o.oku->gorunenAralik(o.oku->sira());
        QVERIFY(bas < son);
        const QVariantMap t = o.isaretci->sayfaNotu();
        QVERIFY(t.value(u"yeni"_s).toBool());
        QVERIFY(!t.value(u"notlu"_s).toBool());
        QVERIFY(o.isaretler().isEmpty());
        const Isaret i = t.value(u"isaret"_s).value<Isaret>();
        QCOMPARE(t.value(u"anahtar"_s).toString(), i.anahtar);
        QCOMPARE(t.value(u"bolum"_s).toInt(), b.sira);
        QCOMPARE(t.value(u"nokta"_s).toInt(), anytype::cumleSonu(b, i.son));
        const auto beklenen = anytype::sayfaNotuAraligi(b, bas, son);
        QVERIFY(beklenen);
        QCOMPARE(i.bas, beklenen->first);
        QCOMPARE(i.son, beklenen->second);
        QVERIFY(i.bas >= bas && i.son <= son);
        // Aynı cümle seçilip "Not al" denseydi: anahtar ve an dışında aynı kayıt.
        o.oku->secimAyarla(b.sira, i.bas, i.son, false);
        Isaret ayni = o.isaretci->notAl().value(u"isaret"_s).value<Isaret>();
        ayni.anahtar = i.anahtar;
        ayni.olusturma = i.olusturma;
        ayni.guncelleme = i.guncelleme;
        QCOMPARE(i, ayni);

        // Sayfada not varken: taslak yine döner (var olan nota Defter yönlendirir), ama `notlu`: geçici 📓 çizilmez.
        Isaret yazilan = i;
        yazilan.notMetni = u"Sayfanın notu"_s;
        IsaretPlani p;
        p.eklenen << yazilan;
        o.vekil->planUygula(p);
        QVERIFY(o.yerlesti());
        QVERIFY(o.isaretci->sayfaNotu().value(u"notlu"_s).toBool());
        o.oku->sonraki();
        QVERIFY(o.yerlesti());
        QVERIFY(!o.isaretci->sayfaNotu().value(u"notlu"_s).toBool());   // not o sayfanındır
    }

    // Kaydırılmış tek sayfada not görünen yazıya düşer, sayfanın görünmeyen başına ya da sonuna değil.
    void sayfa_notu_gorunen_kisma_duser()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        o.oku->kutuAyarla(QSizeF(TEK.width(), 260), {});
        QVERIFY(o.yerlesti());
        const EkranSayfasi sayfa = o.sayfa().sayfa();
        QVERIFY2(sayfa.yukseklik > 3 * 260, "sayfa kısa");
        const auto [bas0, son0] = o.oku->gorunenAralik(o.oku->sira());
        QCOMPARE(bas0, sayfa.satirYerleri.first().ham);
        QVERIFY(son0 < sayfa.hamSon);
        QVERIFY(o.isaretci->sayfaNotu().value(u"isaret"_s).value<Isaret>().son <= son0);
        o.oku->kaydirmaAyarla(300);
        const auto [bas1, son1] = o.oku->gorunenAralik(o.oku->sira());
        QVERIFY(bas1 > bas0 && son1 > son0);
        const Isaret i = o.isaretci->sayfaNotu().value(u"isaret"_s).value<Isaret>();
        QVERIFY(i.bas >= bas1 && i.son <= son1);
        o.oku->kaydirmaAyarla(1e6);
        QCOMPARE(o.oku->gorunenAralik(o.oku->sira()).second, sayfa.hamSon);
    }

    // Çift sayfada sağ sayfanın notu; bölümün sağı boş son sayfasında solunki.
    // Çift sayfada son basılan sayfa; bilinmiyorsa (ya da artık görünmüyorsa) sol; yazısı yoksa öbürü.
    void sayfa_notu_cift_sayfada()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto geri = qScopeGuard([] { Ayarlar::ornek()->ciftSayfaAyarla(false); });
        o.oku->kutuAyarla(TEK, QSizeF(420, 700));
        Ayarlar::ornek()->ciftSayfaAyarla(true);
        QVERIFY(o.yerlesti());
        QVERIFY(o.oku->ciftSayfa());
        QVERIFY(o.oku->sayfaVerisi(o.oku->sira() + 1));
        const EkranSayfasi sag = o.oku->sayfaVerisi(o.oku->sira() + 1).sayfa();
        const EkranSayfasi ilkSol = o.sayfa().sayfa();
        const int solSira = o.oku->sira();
        for (const int tercih : {-1, solSira, solSira + 7}) {
            const QVariantMap t = o.isaretci->sayfaNotu(tercih);
            const Isaret i = t.value(u"isaret"_s).value<Isaret>();
            QVERIFY(i.bas >= ilkSol.hamBas && i.son <= ilkSol.hamSon);
            QCOMPARE(t.value(u"sira"_s).toInt(), solSira);
        }
        const QVariantMap t = o.isaretci->sayfaNotu(solSira + 1);
        const Isaret i = t.value(u"isaret"_s).value<Isaret>();
        QVERIFY(i.bas >= sag.hamBas && i.son <= sag.hamSon);
        QCOMPARE(t.value(u"sira"_s).toInt(), solSira + 1);
        QVERIFY(!t.value(u"sayfa"_s).toString().isEmpty());
        // Sağı boş yaprak aranır (bölümün tek kalan son sayfası).
        for (int k = 0; k < 60 && o.oku->sayfaVerisi(o.oku->sira() + 1); ++k) {
            o.oku->sonraki();
            QVERIFY(o.yerlesti());
        }
        QVERIFY2(!o.oku->sayfaVerisi(o.oku->sira() + 1), "sağı boş sayfa bulunamadı");
        const EkranSayfasi sol = o.sayfa().sayfa();
        const Isaret j = o.isaretci->sayfaNotu(o.oku->sira() + 1).value(u"isaret"_s).value<Isaret>();
        QVERIFY(!j.anahtar.isEmpty());
        QCOMPARE(j.bolum, o.bolum().sira);
        QVERIFY(j.bas >= sol.hamBas && j.son <= sol.hamSon);
    }

    // Telefondaki silme hatalarının (tasarım §2.2, V1–V3) masaüstünde olmadığının kanıtı: Sil, basılan vurguyu bütünüyle
    // siler; örtüştüğü öbür notlu vurguya dokunmaz.
    void ortusen_vurgularda_sil_yalniz_basilani_siler_data()
    {
        QTest::addColumn<int>("bas");
        QTest::addColumn<int>("son");
        QTest::addColumn<QString>("notMetni");
        QTest::newRow("V1 notlunun içinde, notsuz") << 2 << 3 << QString();
        QTest::newRow("V2 notluyla yarım örtüşen, notsuz") << 4 << 7 << QString();
        QTest::newRow("V3 notluyla yarım örtüşen, notlu") << 4 << 7 << u"silinecek not"_s;
    }
    void ortusen_vurgularda_sil_yalniz_basilani_siler()
    {
        sinama::kulliyatGerek();
        QFETCH(int, bas);
        QFETCH(int, son);
        QFETCH(QString, notMetni);
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(8);
        QVERIFY(k.size() == 8);
        const auto vurgu = [&](int a, int z, int yuva, const QString& metin) {
            Isaret i = yeniNot(o.bolum(), SOZLER, k[a].first, k[z].second, o.sayfa().sayfa().basiliSira,
                               o.sayfa().sayfa().basiliSayisi, metin, 1000 + a);
            i.renk = renkBasvurusu(yuva, TUR_VURGU);
            return i;
        };
        const Isaret kalan = vurgu(1, 5, 0, u"kalan not"_s), silinecek = vurgu(bas, son, 1, notMetni);
        IsaretPlani p;
        p.eklenen << kalan << silinecek;
        o.vekil->planUygula(p);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->cozulmusIsaretler(o.bolum().sira).size(), 2);
        const auto kayit = [&] {   // kalan notun depodaki hâli
            const QList<Isaret> l = o.isaretler();
            const auto it = std::find_if(l.cbegin(), l.cend(), [&](const Isaret& i) { return i.anahtar == kalan.anahtar; });
            return it == l.cend() ? Isaret{} : *it;
        };
        const Isaret once = kayit();
        QCOMPARE(once.notMetni, u"kalan not"_s);
        o.isaretci->sil(silinecek.anahtar);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.isaretler().size(), 1);
        const Isaret sonra = kayit();
        QCOMPARE(sonra.notMetni, once.notMetni);
        QCOMPARE(sonra.secili, once.secili);
        QCOMPARE(sonra.renk, once.renk);
        QCOMPARE(sonra.basKonum, once.basKonum);
        QCOMPARE(sonra.sonKonum, once.sonKonum);
        QCOMPARE(sonra.guncelleme, once.guncelleme);   // yeniden yazılmadı
        QVERIFY(sonra == once);
    }

    // Renkli vurgunun notu: vurgu çizilir, 📓 vurgunun sonunda (eski köşe noktasının yerine).
    void renkli_vurgunun_notu_isareti_sonunda()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(2);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k.first().first, k.last().second);
        o.isaretci->vurgula(2);
        QVERIFY(o.yerlesti());
        QVERIFY(o.sayfa().notlar.isEmpty());
        const QString a = o.isaretler().first().anahtar;
        o.isaretci->notYaz(a, u"vurgu notu"_s);
        QVERIFY(o.yerlesti());
        QVERIFY(!o.sayfa().vurgular.isEmpty());
        QCOMPARE(o.sayfa().notlar.size(), 1);
        QCOMPARE(o.sayfa().notlar.first().yuva, 2);   // m9: 📓 vurgunun renginde
        const QList<QRectF> r = o.sayfa().sayfa().araliginDikdortgenleri(k.last().second - 1, k.last().second);
        const QRectF kutu = o.sayfa().notlar.first().kutu;
        QVERIFY(kutu.left() >= r.last().right() && kutu.left() <= r.last().right() + 4);
    }

    // Düzeltme turu 1, Mi-7 (P38): notu boşaltılan "Not al" kaydı görünmez vurgu olarak kalmaz, silinir; renkli vurgu kalır.
    void not_yaz_bos_not_al_kaydini_siler()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(2);
        QVERIFY(!k.isEmpty());
        o.oku->secimAyarla(o.bolum().sira, k.first().first, k.last().second);
        Isaret yeni = o.isaretci->notAl().value(u"isaret"_s).value<Isaret>();
        yeni.notMetni = u"not"_s;
        IsaretPlani p;
        p.eklenen << yeni;
        o.vekil->planUygula(p);
        QVERIFY(o.yerlesti());
        o.isaretci->notYaz(yeni.anahtar, u"  "_s);
        QVERIFY(o.yerlesti());
        QVERIFY(o.isaretler().isEmpty());
    }

    // Metni boyamayan işaretler: bölüm notu ve "Not al" rengi (NOT_RENGI); palette olmayan eski renk boyar.
    void metni_boyamayanlar()
    {
        QVERIFY(metinBoyanmaz(TUR_BOLUM, BOLUM_NOTU_RENGI));
        QVERIFY(metinBoyanmaz(TUR_VURGU, NOT_RENGI));
        QVERIFY(metinBoyanmaz(TUR_VURGU, NOT_RENGI.toLower()));
        QVERIFY(!metinBoyanmaz(TUR_VURGU, renkBasvurusu(0, TUR_VURGU)));
        QVERIFY(!metinBoyanmaz(TUR_VURGU, u"#D6C58D"_s));
        QVERIFY(!metinBoyanmaz(TUR_VURGU, u"sari"_s));
        QVERIFY(!metinBoyanmaz(TUR_ALT_CIZGI, renkBasvurusu(0, TUR_ALT_CIZGI)));
    }

    // Görev 9b: vurgu notunun renkleri üç okuma temasında okunaklı ve ayırt edilir. Kenar (karanlıkta vurgunun doygun alt
    // çizgisi de) yüzeye karşı ≥ 4,5:1, kartın zemini üstündeki mürekkep ≥ 4,5:1, kenar zemine karşı ≥ 3:1; altı kenar
    // birbirinden belirgin uzak. QML'e okuyucu paletiyle gider (vurguKenarlari, vurguZeminleri).
    void vurgu_renkleri_okunakli()
    {
        for (int t : {OkuyucuPaleti::AYDINLIK, OkuyucuPaleti::SEPYA, OkuyucuPaleti::KARANLIK}) {
            const OkuyucuPaleti p = OkuyucuPaleti::al(t);
            const QVariantMap m = p.sozluk();
            QCOMPARE(m.value(u"vurguKenarlari"_s).toList().size(), 6);
            QCOMPARE(m.value(u"vurguZeminleri"_s).toList().size(), 6);
            for (int y = 0; y < 6; ++y) {
                const QColor k = vurguKenarRengi(y, p.koyu), z = vurguZeminRengi(y, p.yuzey, p.koyu);
                const QString ad = u"tema %1 yuva %2"_s.arg(t).arg(y);
                QVERIFY2(cizim::karsitlik(k, p.yuzey) >= 4.5, qPrintable(ad));
                QVERIFY2(cizim::karsitlik(k, p.sayfa) >= 4.5, qPrintable(ad));
                QVERIFY2(cizim::karsitlik(p.murekkep, z) >= 4.5, qPrintable(ad));
                QVERIFY2(cizim::karsitlik(p.soluk, z) >= 4.5, qPrintable(ad + u" soluk"_s));
                QVERIFY2(cizim::karsitlik(k, z) >= 3.0, qPrintable(ad));
                QCOMPARE(m.value(u"vurguKenarlari"_s).toList()[y].value<QColor>(), k);
                QCOMPARE(m.value(u"vurguZeminleri"_s).toList()[y].value<QColor>(), z);
                for (int w = 0; w < y; ++w) {
                    const double d = deltaE(k, vurguKenarRengi(w, p.koyu));
                    QVERIFY2(d >= 25, qPrintable(ad + u" ~ "_s + QString::number(w) + u": ΔE "_s + QString::number(d)));
                }
            }
        }
        QCOMPARE(VURGU_RENK_ADLARI, (QStringList{u"Sarı"_s, u"Gül"_s, u"Yeşil"_s, u"Mavi"_s, u"Kahve"_s, u"Gri"_s}));
        QCOMPARE(OkuyucuPaleti::al(0).sozluk().value(u"vurguAdlari"_s).toStringList(), VURGU_RENK_ADLARI);
        QCOMPARE(vurguKenarRengi(9, false), vurguKenarRengi(5, false));
        QCOMPARE(vurguKenarRengi(-1, true), vurguKenarRengi(0, true));
    }

    // m8/m9 (düzeltme turu 1): vurgunun altındaki doygun çizgi her temada (karanlıkta 1,5 px, açıkta 1 px), dolgunun alt
    // kenarında, vurgu notunun kenar renginde. Altı çizgi türü ve palette olmayan renk çizgi almaz; en yeni en üstte.
    void vurgu_alt_cizgisi_doygun()
    {
        QList<VurguCizimi> l;
        VurguCizimi yeni;
        yeni.kutu = QRectF(10, 20, 50, 24);
        yeni.renk = renkCoz(renkBasvurusu(4, TUR_VURGU), false);
        VurguCizimi eski = yeni;
        eski.kutu = QRectF(40, 20, 50, 24);
        eski.renk = renkCoz(renkBasvurusu(1, TUR_VURGU), false);
        VurguCizimi alt = yeni;
        alt.altCizgi = true;
        VurguCizimi yabanci = yeni;
        yabanci.renk = QColor(u"#123456"_s);
        l << yeni << alt << yabanci << eski;   // yeniden eskiye
        for (const bool koyu : {false, true}) {
            const auto c = SayfaOgesi::doygunCizgiler(l, koyu);
            QCOMPARE(c.size(), 2);
            const qreal kalin = koyu ? 1.5 : 1.0;
            QCOMPARE(c[0].second, vurguKenarRengi(1, koyu));   // eski önce (altta)
            QCOMPARE(c[1].second, vurguKenarRengi(4, koyu));
            QCOMPARE(c[1].first, QRectF(10, 44 - kalin, 50, kalin));
        }
    }

    // Renk değişimi yalnız rengi değiştirir: not, konumlar ve ofsetler aynen.
    void renk_degistir_notu_korur()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(2);
        QVERIFY(!k.isEmpty());
        o.oku->secimAyarla(o.bolum().sira, k.first().first, k.last().second);
        Isaret yeni = o.isaretci->notAl().value(u"isaret"_s).value<Isaret>();   // Defter'in ilk yazımı gibi
        yeni.notMetni = u"kalsın"_s;
        IsaretPlani p;
        p.eklenen << yeni;
        o.vekil->planUygula(p);
        QVERIFY(o.yerlesti());
        const Isaret once = o.isaretler().first();
        QCOMPARE(o.isaretci->isaret(once.anahtar).value(u"yuva"_s).toInt(), 0);   // #40D6C58D paletteki yuva 0
        o.isaretci->renkDegistir(once.anahtar, 2);
        QVERIFY(o.yerlesti());
        const Isaret sonra = o.isaretler().first();
        QCOMPARE(sonra.anahtar, once.anahtar);
        QCOMPARE(sonra.renk, u"@highlight-slot:2:40"_s);
        QCOMPARE(sonra.notMetni, u"kalsın"_s);
        QCOMPARE(sonra.basKonum, once.basKonum);
        QCOMPARE(sonra.sonKonum, once.sonKonum);
        QCOMPARE(sonra.bas, once.bas);
        QCOMPARE(sonra.son, once.son);
        QCOMPARE(sonra.secili, once.secili);
        const QVariantMap m = o.isaretci->isaret(once.anahtar);
        QCOMPARE(m.value(u"yuva"_s).toInt(), 2);
        QCOMPARE(m.value(u"not"_s).toString(), u"kalsın"_s);
        QCOMPARE(m.value(u"tur"_s).toString(), TUR_VURGU);
        QCOMPARE(m.value(u"bas"_s).toInt(), once.bas);
    }

    // notYaz yalnız notu yazar; boş not → düz vurgu (renk aynen).
    void not_yaz_bos_duz_vurgu()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(2);
        QVERIFY(!k.isEmpty());
        o.oku->secimAyarla(o.bolum().sira, k.first().first, k.last().second);
        o.isaretci->vurgula(4);
        QVERIFY(o.yerlesti());
        const QString a = o.isaretler().first().anahtar;
        o.isaretci->notYaz(a, u"yeni not"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.isaretler().first().notMetni, u"yeni not"_s);
        QCOMPARE(o.isaretci->isaret(a).value(u"not"_s).toString(), u"yeni not"_s);
        QVERIFY(o.oku->cozulmusIsaretler(o.bolum().sira).first().notlu);
        o.isaretci->notYaz(a, QString());
        QVERIFY(o.yerlesti());
        const Isaret i = o.isaretler().first();
        QCOMPARE(i.anahtar, a);
        QVERIFY(i.notMetni.isEmpty());
        QCOMPARE(i.renk, renkBasvurusu(4, TUR_VURGU));
        QVERIFY(!o.oku->cozulmusIsaretler(o.bolum().sira).first().notlu);
    }

    // Sil: vurgu (aralığıyla) ve bölüm notu (doğrudan) kalkar.
    void sil_kaldirir()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(2);
        QVERIFY(!k.isEmpty());
        const int b = o.bolum().sira;
        o.oku->secimAyarla(b, k.first().first, k.last().second);
        o.isaretci->vurgula(0);
        const EkranSayfasi s = o.sayfa().sayfa();
        IsaretPlani p;
        p.eklenen << yeniBolumNotu(o.bolum(), SOZLER, s.hamBas, s.basiliSira, s.basiliSayisi, u"bölüm"_s, 1);
        o.vekil->planUygula(p);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.isaretler().size(), 2);
        const QString bolumNotu = p.eklenen.first().anahtar;
        QString vurgu;
        for (const Isaret& i : o.isaretler())
            if (i.anahtar != bolumNotu)
                vurgu = i.anahtar;
        QVERIFY(!o.sayfa().vurgular.isEmpty());
        o.isaretci->sil(vurgu);
        QCOMPARE(o.isaretler().size(), 1);   // iyimser: hemen
        QVERIFY(o.sayfa().vurgular.isEmpty());
        o.isaretci->sil(bolumNotu);
        QVERIFY(o.isaretler().isEmpty());
        QVERIFY(o.yerlesti());
        QVERIFY(o.isaretler().isEmpty());
        QVERIFY(o.isaretci->isaret(vurgu).isEmpty());
    }

    // Yer imi: yoksa eklenir (başlık "s. <basılı no>", ofset konumHami), varsa kaldırılır; bildirimler.
    void yer_imi_degistir_iki_yon()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        QSignalSpy bildirim(o.isaretci.get(), &IsaretDenetleyici::bildirim);
        QCOMPARE(o.oku->yerImi(), QString());
        const int ham = o.oku->konumHami();
        o.isaretci->yerImiDegistir();
        QCOMPARE(bildirim.size(), 1);
        QCOMPARE(bildirim.takeFirst().at(0).toString(), u"Yer imi eklendi"_s);
        QCOMPARE(o.vekil->kitapYerImleri(SOZLER).size(), 1);
        const YerImi y = o.vekil->kitapYerImleri(SOZLER).first();
        QCOMPARE(o.oku->yerImi(), y.anahtar);   // iyimser: hemen
        QVERIFY(o.oku->basiliNo() > 0);
        QCOMPARE(y.baslik, u"s. %1"_s.arg(o.oku->basiliNo()));
        QCOMPARE(y.karakter(), std::optional<int>(ham));
        QCOMPARE(y.bolum, o.oku->bolum());
        QVERIFY(y.konumJson);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->yerImleriListesi().size(), 1);
        o.isaretci->yerImiDegistir();
        QCOMPARE(bildirim.size(), 1);
        QCOMPARE(bildirim.takeFirst().at(0).toString(), u"Yer imi kaldırıldı"_s);
        QVERIFY(o.vekil->kitapYerImleri(SOZLER).isEmpty());
        QCOMPARE(o.oku->yerImi(), QString());
        QVERIFY(o.yerlesti());
        QVERIFY(o.vekil->kitapYerImleri(SOZLER).isEmpty());
    }

    // İçindekiler'in Yer imleri sekmesi (Task 6): anahtarla kaldırma (gösterilen sayfada olmasa da) ve seçim
    // çubuğunun renk noktaları için varsayılan palet.
    void yer_imi_sil_anahtarla()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        QCOMPARE(o.isaretci->palet(), VARSAYILAN_PALET);
        QSignalSpy bildirim(o.isaretci.get(), &IsaretDenetleyici::bildirim);
        o.isaretci->yerImiDegistir();
        QVERIFY(o.yerlesti());
        const QString anahtar = o.vekil->kitapYerImleri(SOZLER).first().anahtar;
        o.oku->sonraki();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.oku->yerImi(), QString());   // başka sayfa
        bildirim.clear();
        o.isaretci->yerImiSil(u"yok"_s);
        QCOMPARE(o.vekil->kitapYerImleri(SOZLER).size(), 1);
        QCOMPARE(bildirim.size(), 0);
        o.isaretci->yerImiSil(anahtar);
        QVERIFY(o.vekil->kitapYerImleri(SOZLER).isEmpty());
        QCOMPARE(bildirim.size(), 1);
        QCOMPARE(bildirim.takeFirst().at(0).toString(), u"Yer imi kaldırıldı"_s);
        QVERIFY(o.yerlesti());
        QVERIFY(o.vekil->kitapYerImleri(SOZLER).isEmpty());
        QVERIFY(o.oku->yerImleriListesi().isEmpty());
    }

    // Kopyala: seçimin düz metni panoya.
    // BookNotesExportFormatterTest.formatsHighlightsNotesAndBookmarksInSeparateSections, Türkçe etiketlerle; yapı
    // birebir: bölüm başlığı, her girdi önünde boş satır, sonda tek "\n".
    void disa_aktarim_bicimi()
    {
        const Isaret vurgu = aktarimIsareti(u"  vurgu metni "_s, {}, 0);
        const Isaret n = aktarimIsareti(u"kaynak"_s, u" notum\n"_s, 1);
        YerImi y;
        y.anahtar = yeniAnahtar();
        y.kitap = u"kitap"_s;
        y.bolum = 2;
        y.konum = 3;
        y.baslik = u"s. 7"_s;
        y.olusturma = 3;
        const QString t = disaAktarimMetni(u"Sözler"_s, {vurgu, n},
                                           {DisaAktarimYerImi{y, u"Hayat çok kısadır;\n\nahiret ise ebedî bir dünya"_s,
                                                              QString()}},
                                           {{0, u"Açılış"_s}, {1, u"Dönüm"_s}});
        QVERIFY(t.contains(u"【Vurgular：】"_s));
        QVERIFY(t.contains(u"【Vurgulanan metin】vurgu metni"_s));
        QVERIFY(t.contains(u"【Bölüm】Açılış"_s));
        QVERIFY(t.contains(u"【Notlar：】"_s));
        QVERIFY(t.contains(u"【Kaynak metin】kaynak"_s));
        QVERIFY(t.contains(u"【Not】notum"_s));
        QVERIFY(t.contains(u"【Yer imleri：】"_s));
        QVERIFY(t.contains(u"【Yer imi metni】Hayat…dünya"_s));
        QVERIFY(t.contains(u"【Bölüm】Bölüm 3"_s));   // başlıksız bölümün yedeği
        QVERIFY(t.contains(u"【Kitap】Sözler"_s));
        QVERIFY(t.endsWith(u'\n') && !t.endsWith(u"\n\n"_s));
        QCOMPARE(t, u"【Vurgular：】\n"
                    "\n"
                    "【Vurgulanan metin】vurgu metni\n"
                    "【Bölüm】Açılış\n"
                    "【Kitap】Sözler\n"
                    "\n"
                    "【Notlar：】\n"
                    "\n"
                    "【Kaynak metin】kaynak\n"
                    "【Not】notum\n"
                    "【Bölüm】Dönüm\n"
                    "【Kitap】Sözler\n"
                    "\n"
                    "【Yer imleri：】\n"
                    "\n"
                    "【Yer imi metni】Hayat…dünya\n"
                    "【Bölüm】Bölüm 3\n"
                    "【Kitap】Sözler\n"_s);
        // Boş kitap: üç başlık, aralarında boş satır.
        QCOMPARE(disaAktarimMetni(u"Sözler"_s, {}, {}, {}), u"【Vurgular：】\n\n【Notlar：】\n\n【Yer imleri：】\n"_s);
        // Sayfa metni yoksa yer iminin başlığı; o da boşsa "(Sayfa metni yok)". Bölüm başlığı verilmişse o.
        YerImi bos = y;
        bos.baslik = u" "_s;
        const QString t2 = disaAktarimMetni(u"Sözler"_s, {}, {{y, std::nullopt, u"Yirminci Söz"_s}, {bos, u"  "_s, {}}},
                                            {});
        QVERIFY(t2.contains(u"【Yer imi metni】s. 7\n【Bölüm】Yirminci Söz\n"_s));
        QVERIFY(t2.contains(u"【Yer imi metni】(Sayfa metni yok)\n【Bölüm】Bölüm 3\n"_s));
        // Sıra verilen sıradır.
        const QString t3 = disaAktarimMetni(u"K"_s, {n, aktarimIsareti(u"ikinci"_s, u"iki"_s, 0)}, {}, {});
        QVERIFY(t3.indexOf(u"【Kaynak metin】kaynak"_s) < t3.indexOf(u"【Kaynak metin】ikinci"_s));
    }

    // pageExcerptCountsUnicodeCodePointsAndUsesFirstParagraph + yedekler.
    void sayfa_ozeti()
    {
        const DisaAktarimEtiketleri e;
        QCOMPARE(sayfaOzeti(u"😀甲乙丙丁戊\n\n中间内容收尾甲乙丙丁戊"_s, u"yedek"_s, e.sayfaYok), u"😀甲乙丙丁…甲乙丙丁戊"_s);
        QCOMPARE(sayfaOzeti(std::nullopt, u"s. 12"_s, e.sayfaYok), u"s. 12"_s);
        QCOMPARE(sayfaOzeti(u" \r\n "_s, u" s. 12 "_s, e.sayfaYok), u"s. 12"_s);
        QCOMPARE(sayfaOzeti(std::nullopt, {}, e.sayfaYok), u"(Sayfa metni yok)"_s);
        QCOMPARE(sayfaOzeti(u""_s, u"  "_s, e.sayfaYok), u"(Sayfa metni yok)"_s);
        // ≤ 10 kod noktası: boşlukları birleşmiş metnin tamamı (😀 tek kod noktası; UTF-16 uzunluğu 11).
        QCOMPARE(sayfaOzeti(u"😀 bi\r\niki\tü"_s, {}, e.sayfaYok), u"😀 bi iki ü"_s);
        QCOMPARE(sayfaOzeti(u"\n\n  ilk satır\n\nikinci kısım burada biter"_s, {}, e.sayfaYok), u"ilk s…biter"_s);
    }

    // suggestedFileNameRemovesInvalidPathCharacters + boş başlık yedeği.
    void dosya_adi()
    {
        const DisaAktarimEtiketleri e;
        QCOMPARE(e.dosyaEki, u"yer-imleri-ve-notlar"_s);
        QCOMPARE(onerilenDosyaAdi(u"Söz/ler"_s, e.dosyaEki), u"Söz_ler-yer-imleri-ve-notlar.txt"_s);
        QCOMPARE(onerilenDosyaAdi(u"a\\b:c*d?e\"f<g>h|i"_s, e.dosyaEki), u"a_b_c_d_e_f_g_h_i-yer-imleri-ve-notlar.txt"_s);
        QCOMPARE(onerilenDosyaAdi(u"  "_s, e.dosyaEki), u"Okur-yer-imleri-ve-notlar.txt"_s);
        QCOMPARE(onerilenDosyaAdi(u" Sözler "_s, e.dosyaEki), u"Sözler-yer-imleri-ve-notlar.txt"_s);
    }

    // Vurgular: notsuz vurgu ve alt çizgi (BookNotesUiState highlights + underlines); notsuz bölüm notu hiçbir yerde
    // yok; notlu bölüm notu Notlar'da (kaynak metni boş).
    void alt_cizgi_vurgularda_bolum_notu_haric()
    {
        const Isaret alt = aktarimIsareti(u"alt çizgi"_s, {}, 0, TUR_ALT_CIZGI);
        const Isaret bolumNotu = aktarimIsareti({}, u"  "_s, 0, TUR_BOLUM);
        const Isaret notluBolum = aktarimIsareti({}, u"bölüm notum"_s, 1, TUR_BOLUM);
        const QString t = disaAktarimMetni(u"Sözler"_s, {alt, bolumNotu, notluBolum}, {}, {{0, u"Açılış"_s}});
        QCOMPARE(t, u"【Vurgular：】\n"
                    "\n"
                    "【Vurgulanan metin】alt çizgi\n"
                    "【Bölüm】Açılış\n"
                    "【Kitap】Sözler\n"
                    "\n"
                    "【Notlar：】\n"
                    "\n"
                    "【Kaynak metin】\n"
                    "【Not】bölüm notum\n"
                    "【Bölüm】Bölüm 2\n"
                    "【Kitap】Sözler\n"
                    "\n"
                    "【Yer imleri：】\n"_s);
    }

    // 9 vurgu (7 vurgu + 2 alt çizgi) + 5 not (notlu alt çizgi ve notlu bölüm notu dahil) + 2 yer imi; notsuz bölüm notu
    // sayılmaz. Tümü 14 / Vurgular 9 / Notlar 5 / Yer imleri 2; süzgeç ve sıra (olusturma azalan).
    void sekme_sayilari_ve_suzgec()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b = o.bolum(SOZLER, 2);
        QList<Isaret> l;
        qint64 t = o.simdi - 100000;
        for (int k = 0; k < 7; ++k)
            l << o.isaret(b, SOZLER, 100 + 20 * k, 110 + 20 * k, TUR_VURGU, {}, t++);
        for (int k = 0; k < 2; ++k)
            l << o.isaret(b, SOZLER, 300 + 20 * k, 310 + 20 * k, TUR_ALT_CIZGI, {}, t++);
        for (int k = 0; k < 3; ++k)
            l << o.isaret(b, SOZLER, 400 + 20 * k, 410 + 20 * k, TUR_VURGU, u"not %1"_s.arg(k), t++);
        l << o.isaret(b, SOZLER, 500, 510, TUR_ALT_CIZGI, u"alt çizgi notu"_s, t++);
        l << o.isaret(b, SOZLER, 520, 520, TUR_BOLUM, u"bölüm notu"_s, t++);
        l << o.isaret(b, SOZLER, 530, 530, TUR_BOLUM, u"  "_s, t++);
        o.yaz(l);
        o.yerImi(b, SOZLER, 600, t++);
        o.yerImi(b, SOZLER, 700, t++);
        // Başka kitabın işareti sayılmaz.
        o.yaz({o.isaret(o.bolum(u"herkul:risale:mektubat"_s, 1), u"herkul:risale:mektubat"_s, 10, 20, TUR_VURGU, {}, t++)});
        QVERIFY(o.yerlesti());

        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        QCOMPARE(m.kitap(), SOZLER);
        QCOMPARE(m.tumu(), 14);
        QCOMPARE(m.vurgular(), 9);
        QCOMPARE(m.notlar(), 5);
        QCOMPARE(m.yerImleri(), 2);
        QCOMPARE(m.sekme(), 0);
        QCOMPARE(m.rowCount(), 14);
        QCOMPARE(m.secili(), 0);
        // Sıra: olusturma azalan (en son yazılan notlu bölüm notu başta).
        QCOMPARE(m.satir(0).value(u"tur"_s).toString(), TUR_BOLUM);
        for (int r = 1; r < m.rowCount(); ++r)
            QVERIFY(m.satir(r - 1).value(u"olusturma"_s).toLongLong() > m.satir(r).value(u"olusturma"_s).toLongLong());

        QSignalSpy degisti(&m, &IsaretlerModeli::degisti);
        m.sekmeAyarla(1);
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(m.rowCount(), 9);
        for (int r = 0; r < m.rowCount(); ++r) {
            QVERIFY(!m.satir(r).value(u"notlu"_s).toBool());
            QVERIFY(m.satir(r).value(u"tur"_s).toString() != TUR_BOLUM);
        }
        QCOMPARE(m.satir(0).value(u"tur"_s).toString(), TUR_ALT_CIZGI);
        QCOMPARE(m.satir(0).value(u"alinti"_s).toString(), alintiGosterimi(b.metin.mid(320, 10).simplified()));

        m.sekmeAyarla(2);
        QCOMPARE(m.rowCount(), 5);
        QStringList notlar;
        for (int r = 0; r < m.rowCount(); ++r) {
            QVERIFY(m.satir(r).value(u"notlu"_s).toBool());
            notlar << m.satir(r).value(u"not"_s).toString();
        }
        QCOMPARE(notlar, (QStringList{u"bölüm notu"_s, u"alt çizgi notu"_s, u"not 2"_s, u"not 1"_s, u"not 0"_s}));
        // Bölüm notunun alıntısı bölüm başlığıdır (satır etiketleri QtConcurrent'ta hazırlanır; gelene dek "Bölüm 3").
        QTRY_COMPARE(m.satir(0).value(u"alinti"_s).toString(), b.baslik);

        m.sekmeAyarla(3);
        QCOMPARE(m.rowCount(), 2);
        QVERIFY(m.satir(0).value(u"yerImi"_s).toBool());
        QCOMPARE(m.satir(0).value(u"tur"_s).toString(), isaret_ns::YER_IMI);
        QCOMPARE(m.bosMetin(), QString());

        // Kitaplar: işaretli iki kitap, sayıları (işaret + yer imi).
        const QVariantList k = m.kitaplar();
        QCOMPARE(k.size(), 2);
        QVariantMap sozler;
        for (const QVariant& v : k)
            if (v.toMap().value(u"kimlik"_s) == SOZLER)
                sozler = v.toMap();
        QCOMPARE(sozler.value(u"sayi"_s).toInt(), 16);
        QVERIFY(bekle([&] { return m.kitapBasligi() == u"Sözler"_s; }));

        // Boş metinler.
        m.kitapAyarla(u"herkul:risale:mektubat"_s);
        m.sekmeAyarla(2);
        QCOMPARE(m.rowCount(), 0);
        QCOMPARE(m.bosMetin(), u"Bu kitapta henüz not yok"_s);
        m.sekmeAyarla(3);
        QCOMPARE(m.bosMetin(), u"Henüz yer imi yok"_s);
        m.kitapAyarla(u"herkul:risale:lemalar"_s);
        QCOMPARE(m.bosMetin(), u"Bu kitapta henüz işaret yok"_s);
        // Açılan işaretsiz kitap da kitap listesinde (0).
        QCOMPARE(m.kitaplar().size(), 3);
    }

    // Görev 9: Notlar'ın yeni notu Defter'in yazım yoluyla kaydolur: kayda düz metin, biçimli hâli Defter kaydına (`not_yaz`).
    void yeni_not_defter_yoluyla()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        QSignalSpy defter(o.veri, &VeriVekili::defterNotuYazildi);
        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        m.yeniNot(u"**Kalın** söz\n- madde"_s);
        QVERIFY(bekle([&] { return !o.vekil->kitapIsaretleri(SOZLER).isEmpty(); }));
        const Isaret i = o.vekil->kitapIsaretleri(SOZLER).first();
        QCOMPARE(i.notMetni, u"Kalın söz\nmadde"_s);
        QVERIFY(bekle([&] { return defter.size() == 1; }));
        QCOMPARE(defter.first().at(1).toString(), i.anahtar);
        QCOMPARE(defter.first().at(2).toString(), u"**Kalın** söz\n- madde"_s);
    }

    // yer etiketi: bugün / dün / "28 Kasım" / başka yılda "28 Kasım 2025"; basılı sayfasız "Bölüm 4 · …". Modelde
    // etiket havuzdan gelir: kayıtlı ofsetin basılı sayfası.
    void yer_etiketi()
    {
        sinama::kulliyatGerek();
        const QDateTime simdi(QDate(2026, 12, 9), QTime(12, 0));
        const qint64 s = simdi.toMSecsSinceEpoch();
        QCOMPARE(yerEtiketi(312, 0, QDateTime(QDate(2026, 12, 9), QTime(0, 1)).toMSecsSinceEpoch(), s),
                 u"s. 312 · bugün"_s);
        QCOMPARE(yerEtiketi(309, 0, QDateTime(QDate(2026, 12, 8), QTime(23, 59)).toMSecsSinceEpoch(), s),
                 u"s. 309 · dün"_s);
        QCOMPARE(yerEtiketi(301, 0, QDateTime(QDate(2026, 11, 28), QTime(9, 0)).toMSecsSinceEpoch(), s),
                 u"s. 301 · 28 Kasım"_s);
        QCOMPARE(yerEtiketi(301, 0, QDateTime(QDate(2025, 11, 28), QTime(9, 0)).toMSecsSinceEpoch(), s),
                 u"s. 301 · 28 Kasım 2025"_s);
        QCOMPARE(yerEtiketi(std::nullopt, 3, s, s), u"Bölüm 4 · bugün"_s);
        // Yılbaşı: 31 Aralık dündür.
        QCOMPARE(yerEtiketi(5, 0, QDateTime(QDate(2025, 12, 31), QTime(22, 0)).toMSecsSinceEpoch(),
                            QDateTime(QDate(2026, 1, 1), QTime(8, 0)).toMSecsSinceEpoch()),
                 u"s. 5 · dün"_s);

        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b = o.bolum(SOZLER, 3);
        const int ofset = int(b.metin.size()) / 2;
        o.yaz({o.isaret(b, SOZLER, ofset, ofset + 12, TUR_VURGU, {}, o.simdi - 86400000)});
        o.yerImi(b, SOZLER, 40, o.simdi);
        QVERIFY(o.yerlesti());
        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        QCOMPARE(m.rowCount(), 1);
        QVERIFY(bekle([&] {
            return m.satir(0).value(u"yer"_s).toString() == u"s. %1 · dün"_s.arg(basiliNo(b, ofset));
        }));
        m.sekmeAyarla(3);
        QVERIFY(bekle([&] {
            return m.satir(0).value(u"yer"_s).toString() == u"s. %1 · bugün"_s.arg(basiliNo(b, 40));
        }));
        QCOMPARE(m.satir(0).value(u"alinti"_s).toString(), b.baslik);
    }

    // varsayilanKitap: işaretli kitaplardan son okunan; yoksa son okunan; yoksa ilk işaretli; hiçbiri yoksa boş.
    // kitap boş verilince ona çözülür.
    void varsayilan_kitap_kurali()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        IsaretlerModeli& m = *o.model;
        QCOMPARE(m.varsayilanKitap(), QString());
        QCOMPARE(m.kitap(), QString());
        QCOMPARE(m.bosMetin(), u"Henüz notun ya da vurgun yok"_s);

        const QString a = u"herkul:risale:lemalar"_s, b = u"herkul:risale:mektubat"_s, c = SOZLER;
        o.yaz({o.isaret(o.bolum(c, 1), c, 10, 20, TUR_VURGU, {}, 1)});
        o.yerImi(o.bolum(b, 1), b, 10, 2);
        QVERIFY(o.yerlesti());
        // Okunan yok: ilk işaretli (sıralı kimlik).
        QCOMPARE(m.varsayilanKitap(), b);
        // Yalnız işaretsiz kitap okundu: son okunan.
        o.veri->konumYaz(a, {}, 0.1);
        QCOMPARE(m.varsayilanKitap(), a);
        // İşaretli bir kitap okundu: o (sonra işaretsiz kitap daha yeni okunsa da).
        QTest::qWait(5);
        o.veri->konumYaz(c, {}, 0.1);
        QTest::qWait(5);
        o.veri->konumYaz(a, {}, 0.2);
        QCOMPARE(m.varsayilanKitap(), c);
        QTest::qWait(5);
        o.veri->konumYaz(b, {}, 0.2);
        QCOMPARE(m.varsayilanKitap(), b);

        // Boş kitap → varsayılana çözülür ve orada kalır.
        IsaretlerModeli yeni(o.vekil, o.veri, o.kulliyat, [&] { return o.simdi; });
        yeni.kitapAyarla(QString());
        QCOMPARE(yeni.kitap(), b);
        QCOMPARE(yeni.rowCount(), 0);
        QCOMPARE(yeni.yerImleri(), 1);
        QTest::qWait(5);
        o.veri->konumYaz(c, {}, 0.3);
        QCOMPARE(yeni.kitap(), b);
    }

    // Yeni not: kitabın kayıtlı konumunda bölüm notu (type section, bas = son = konumun ofseti, renk #00000000, iki
    // konum sayfa konumu); kayıtlı konum yoksa bölüm 0 ofset 0. Boş metin yazılmaz. Gelen not seçilir.
    void yeni_not_bolum_notu()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b = o.bolum(SOZLER, 2);
        const int ofset = int(b.metin.size()) / 3;
        const int ham = b.sayfalar.at(konum::sayfaSirasi(b, ofset)).bloklar.first().bas();
        const int sira = konum::sayfaSirasi(b, ham);
        o.veri->konumYaz(SOZLER, konum::olustur(b, ham, sira, int(b.sayfalar.size())), 0.2);
        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        m.sekmeAyarla(1);
        m.yeniNot(u"  "_s);
        QTest::qWait(50);
        QVERIFY(o.vekil->kitapIsaretleri(SOZLER).isEmpty());
        m.yeniNot(u"Bölüm notum"_s);
        QVERIFY(bekle([&] { return !o.vekil->kitapIsaretleri(SOZLER).isEmpty(); }));
        const Isaret i = o.vekil->kitapIsaretleri(SOZLER).first();
        QCOMPARE(i.tur, TUR_BOLUM);
        QCOMPARE(i.bolum, 2);
        QCOMPARE(i.bas, ham);
        QCOMPARE(i.son, ham);
        QCOMPARE(i.secili, QString());
        QCOMPARE(i.notMetni, u"Bölüm notum"_s);
        QCOMPARE(i.renk, BOLUM_NOTU_RENGI);
        QCOMPARE(*i.basKonum, konum::olustur(b, ham, sira, int(b.sayfalar.size())));
        QCOMPARE(i.sonKonum, i.basKonum);
        // Vurgular sekmesinde görünmez: Tümü'ye geçilir ve seçilir.
        QVERIFY(bekle([&] { return m.secili() >= 0 && m.seciliSatir().value(u"anahtar"_s) == i.anahtar; }));
        QCOMPARE(m.sekme(), 0);

        // Kayıtlı konumu olmayan kitap: bölüm 0, ofset 0.
        const QString mektubat = u"herkul:risale:mektubat"_s;
        m.kitapAyarla(mektubat);
        m.yeniNot(u"Başta"_s);
        QVERIFY(bekle([&] { return !o.vekil->kitapIsaretleri(mektubat).isEmpty(); }));
        const Isaret j = o.vekil->kitapIsaretleri(mektubat).first();
        QCOMPARE(j.bolum, 0);
        QCOMPARE(j.bas, 0);
        QCOMPARE(j.tur, TUR_BOLUM);

        // notYaz: boşaltılan bölüm notu silinir; vurgunun notu boşalınca düz vurgu kalır.
        m.notYaz(j.anahtar, u" "_s);
        QVERIFY(o.vekil->kitapIsaretleri(mektubat).isEmpty());
        const Bolum mb = o.bolum(mektubat, 1);
        o.yaz({o.isaret(mb, mektubat, 10, 30, TUR_VURGU, u"notlu"_s, 5)});
        QVERIFY(o.yerlesti());
        const QString va = o.vekil->kitapIsaretleri(mektubat).first().anahtar;
        m.notYaz(va, u"yeni not"_s);
        QCOMPARE(o.vekil->kitapIsaretleri(mektubat).first().notMetni, u"yeni not"_s);
        m.notYaz(va, {});
        QCOMPARE(o.vekil->kitapIsaretleri(mektubat).size(), 1);
        QVERIFY(!o.vekil->kitapIsaretleri(mektubat).first().notlu());
        // sil: yalnız o kayıt (işaret ya da yer imi).
        const YerImi y = o.yerImi(mb, mektubat, 50, 6);
        QVERIFY(o.yerlesti());
        m.sil(va);
        QVERIFY(o.vekil->kitapIsaretleri(mektubat).isEmpty());
        QCOMPARE(o.vekil->kitapYerImleri(mektubat).size(), 1);
        m.sil(y.anahtar);
        QVERIFY(o.vekil->kitapYerImleri(mektubat).isEmpty());
    }

    // git: çözülmüş aralık (eski külliyat sürümüyle kaymış ofset alıntı + bağlamla bulunur); yer iminde uzunluk 0.
    // Bağlam: işaretin bloğu ± bir blok (en çok 1 200 karakter), işaret <span> dolgulu, HTML kaçışlı.
    void git_cozulmus_aralik()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b = o.bolum(SOZLER, 2);
        const int bas = int(b.metin.size()) / 2, son = bas + 15;
        Isaret i = o.isaret(b, SOZLER, bas, son, TUR_VURGU, u"not"_s, 10);
        i.bas += 7;   // telefondaki eski sürüm: ofsetler kaymış, alıntı ve konum aynı
        i.son += 7;
        o.yaz({i});
        o.yerImi(b, SOZLER, 900, 5);
        QVERIFY(o.yerlesti());
        IsaretlerModeli& m = *o.model;
        m.isaretRengiAyarla(QColor(1, 2, 3, 4));
        m.kitapAyarla(SOZLER);
        QCOMPARE(m.rowCount(), 1);
        QVERIFY(bekle([&] { return m.git(0).value(u"ham"_s).toInt() == bas; }));
        const QVariantMap g = m.git(0);
        QCOMPARE(g.value(u"kitap"_s).toString(), SOZLER);
        QCOMPARE(g.value(u"bolum"_s).toInt(), 2);
        QCOMPARE(g.value(u"uzunluk"_s).toInt(), son - bas);
        QVERIFY(m.git(5).isEmpty());

        QVERIFY(bekle([&] { return m.baglam().value(u"hazir"_s).toBool(); }));
        const QString html = m.baglam().value(u"metin"_s).toString();
        QVERIFY2(html.contains(u"<span style=\"background-color:#04010203\">"_s), qPrintable(html));
        QVERIFY(!m.baglam().value(u"paragraflar"_s).toList().isEmpty());
        QVERIFY(m.baglam().value(u"paragraflar"_s).toList().size() <= 3);
        QTextDocument d;
        d.setHtml(html);
        const QString duz = d.toPlainText();
        QVERIFY(duz.size() <= IsaretlerModeli::BAGLAM_EN_COK + 10);
        QVERIFY(duz.simplified().contains(b.metin.mid(bas, son - bas).simplified()));

        m.sekmeAyarla(3);
        QCOMPARE(m.git(0).value(u"ham"_s).toInt(), 900);
        QCOMPARE(m.git(0).value(u"uzunluk"_s).toInt(), 0);
        QVERIFY(bekle([&] { return m.baglam().value(u"hazir"_s).toBool(); }));
        QVERIFY(!m.baglam().value(u"metin"_s).toString().contains(u"background-color"_s));
    }

    // Kart alıntısı blok sınırında ve satır sonunda (şiir, Arapça satır) boşluklu: metinde ayırıcı karakter yok,
    // okuyucuda satır kırılır; kartta kelimeler yapışmaz ("gör:Bir" → "gör: Bir"). Kayıtlı seçili metin değişmez.
    void kart_alintisi_blok_sinirinda_bosluk()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        int satirSonu = -1;
        Bolum b;
        for (int n = 0; n < 12 && satirSonu < 0; ++n) {
            b = o.bolum(SOZLER, n);
            for (const Sayfa& sy : b.sayfalar)
                for (const Blok& bl : sy.bloklar)
                    if (satirSonu < 0 && bl.bas() > 6 && bl.bas() < b.metin.size() - 6
                        && !b.metin.at(bl.bas() - 1).isSpace() && !b.metin.at(bl.bas()).isSpace())
                        satirSonu = bl.bas();
        }
        QVERIFY(satirSonu > 0);
        const int bas = satirSonu - 6, son = satirSonu + 6;
        o.yaz({o.isaret(b, SOZLER, bas, son, TUR_VURGU, QString(), 10)});
        QVERIFY(o.yerlesti());
        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        const QString beklenen = alintiGosterimi((b.metin.mid(bas, 6) + u' ' + b.metin.mid(satirSonu, 6)).simplified());
        QVERIFY2(bekle([&] { return m.data(m.index(0), IsaretlerModeli::AlintiRol).toString() == beklenen; }),
                 qPrintable(m.data(m.index(0), IsaretlerModeli::AlintiRol).toString() + u" ≠ "_s + beklenen));
        QCOMPARE(o.vekil->kitapIsaretleri(SOZLER).first().secili, b.metin.mid(bas, 12));
    }

    // Eklenen kitapta (paket v2) hücreler metinde bitişiktir: kart alıntısı ve bağlam onları ayırır; resim ve sayfa
    // işareti bağlamda bir komşu paragrafın yerini tutmaz. Kart alıntısı kopyanın ve Android not kartının kuralıyla
    // (secimGosterimi, R17: aynı satırın hücreleri " | ", satırlar satır sonuyla, kartta boşluk) — istemci dalgası m6.
    void tablo_ve_resimde_alinti_ve_baglam()
    {
        const QString kitap = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        ModelOrtami o;
        o.kulliyat = std::make_shared<const Kulliyat>(
            Kaynaklar::herkulKoku(), qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        QVERIFY(o.baslat());
        IsaretlerModeli& m = *o.model;
        const auto baglam = [&] {
            QTextDocument d;
            QStringList l;
            for (const QVariant& p : m.baglam().value(u"paragraflar"_s).toList()) {
                d.setHtml(p.toMap().value(u"metin"_s).toString());
                l << d.toPlainText();
            }
            return l;
        };

        const Bolum uc = o.bolum(kitap, 2);
        const int bas = int(uc.metin.indexOf(u"güneş"_s)), son = int(uc.metin.indexOf(u"12ısı"_s)) + 2;
        const Isaret tabloda = o.isaret(uc, kitap, bas, son, TUR_VURGU, QString(), 10);
        o.yaz({tabloda});
        QVERIFY(o.yerlesti());
        m.kitapAyarla(kitap);
        const QString beklenen = alintiGosterimi(u"güneş | ışık | 12"_s);
        QVERIFY2(bekle([&] { return m.data(m.index(0), IsaretlerModeli::AlintiRol).toString() == beklenen; }),
                 qPrintable(m.data(m.index(0), IsaretlerModeli::AlintiRol).toString()));
        // k5 dalga denetimi Minor 4: ekran okuyucu ayracı "dikey çizgi" diye okumasın: erişim adında hücreler ", ".
        QCOMPARE(m.data(m.index(0), IsaretlerModeli::AlintiErisimRol).toString(), alintiGosterimi(u"güneş, ışık, 12"_s));
        QVERIFY(bekle([&] { return m.baglam().value(u"hazir"_s).toBool(); }));
        QCOMPARE(baglam(), (QStringList{u"Tablo 1. Ölçümler"_s,
                                        u"ad\ndeğer\ngüneş\nışık\n12\nısı \n(gündüz)\n7\nay\nنور ışığı[2]\n3\nboş ve eksik hücreli, başa dön"_s,
                                        u"Çerçeveli resim"_s}));
        m.sil(tabloda.anahtar);
        QVERIFY(o.yerlesti());

        // "Dağın önündeki yol uzundu. " ile "Resimden sonra söz sürdü." arasında işaret ve resim var.
        const Bolum iki = o.bolum(kitap, 1);
        const int r = int(iki.metin.indexOf(u"Resimden sonra"_s));
        o.yaz({o.isaret(iki, kitap, r, r + 8, TUR_VURGU, QString(), 20)});
        QVERIFY(o.yerlesti());
        QVERIFY(bekle([&] { return m.baglam().value(u"hazir"_s).toBool() && baglam().value(1).startsWith(u"Resimden"_s); }));
        QCOMPARE(baglam(), (QStringList{u"Dağın önündeki yol uzundu. "_s, u"Resimden sonra söz sürdü."_s, u"Kayıp resim aşağıda."_s}));
    }

    // k5 dalga 2 denetimi Minor 2: ofset kaymış, kayıtlı söz çözülen aralıktan yalnız boşlukla ayrılıyor (satır sonu/boşluk
    // değişmiş). Kart yine ayraçlı gösterir; Defter sözüyle aynı tek kural (secimOrtusur: boşluklar yok sayılır).
    void tablo_alintisi_bosluklu_kayitta_ayrilir()
    {
        const QString kitap = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        ModelOrtami o;
        o.kulliyat = std::make_shared<const Kulliyat>(
            Kaynaklar::herkulKoku(), qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        QVERIFY(o.baslat());
        IsaretlerModeli& m = *o.model;
        const Bolum uc = o.bolum(kitap, 2);
        const int bas = int(uc.metin.indexOf(u"güneş"_s)), son = int(uc.metin.indexOf(u"12ısı"_s)) + 2;
        Isaret i = o.isaret(uc, kitap, bas, son, TUR_VURGU, QString(), 10);
        i.bas += 7;
        i.son += 7;
        i.secili = u"güneş\nışık 12"_s;
        o.yaz({i});
        QVERIFY(o.yerlesti());
        m.kitapAyarla(kitap);
        const QString beklenen = alintiGosterimi(u"güneş | ışık | 12"_s);
        QVERIFY2(bekle([&] { return m.data(m.index(0), IsaretlerModeli::AlintiRol).toString() == beklenen; }),
                 qPrintable(m.data(m.index(0), IsaretlerModeli::AlintiRol).toString()));
    }

    // Kart alıntısı çift yönlü metinde soldan sağa satır: LRM + “ + FSI … PDI + ”. Arapça ve karışık (Türkçe sonu Arapça)
    // alıntıda tırnaklar doğru uçlarda, satır sağa yaslanmaz (ilk güçlü karakter LRM).
    void alinti_tirnaklari_yalitilmis()
    {
        sinama::kulliyatGerek();
        QCOMPARE(alintiGosterimi(u"söz"_s), u"\u200E“\u2068söz\u2069”"_s);
        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b = o.bolum(SOZLER, 2);
        int arBas = -1, arSon = -1;   // ardından Türkçe gelen Arapça blok
        for (const Sayfa& sy : b.sayfalar)
            for (const Blok& bl : sy.bloklar)
                if (arBas < 0 && bl.tur == BlokTuru::Arapca && bl.son() - bl.bas() > 12
                    && b.metin.mid(bl.son(), 25).contains(QRegularExpression(u"[A-Za-zÇĞİÖŞÜçğıöşü]{3}"_s))) {
                    arBas = bl.bas();
                    arSon = bl.son();
                }
        QVERIFY(arBas >= 0);
        // Karışık: Arapçanın son 10 karakteri + ardından gelen 25 karakter Türkçe.
        QVERIFY(arSon + 25 <= b.metin.size());
        o.yaz({o.isaret(b, SOZLER, arBas, arSon, TUR_VURGU, QString(), 20),
               o.isaret(b, SOZLER, arSon - 10, arSon + 25, TUR_VURGU, QString(), 10)});
        QVERIFY(o.yerlesti());
        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        QCOMPARE(m.rowCount(), 2);
        QVERIFY(bekle([&] { return m.satir(0).value(u"yer"_s).toString().startsWith(u"s. "_s); }));
        for (int r = 0; r < 2; ++r) {
            const QString a = m.satir(r).value(u"alinti"_s).toString();
            QVERIFY2(a.startsWith(u"\u200E“\u2068"_s) && a.endsWith(u"\u2069”"_s), qPrintable(a));
            QVERIFY2(!a.isRightToLeft(), qPrintable(a));
            QVERIFY(a.contains(QRegularExpression(u"[\u0600-\u06FF]"_s)));
        }
        // olusturma 10 < 20: karışık alıntı ikinci satır.
        QVERIFY2(m.satir(1).value(u"alinti"_s).toString().contains(QRegularExpression(u"[A-Za-zÇĞİÖŞÜçğıöşü]{3}"_s)), qPrintable(m.satir(0).value(u"alinti"_s).toString() + u" | "_s + m.satir(1).value(u"alinti"_s).toString()));
        // Dışa aktarma alıntısı değişmez (telefon biçimi).
        QVERIFY(!disaAktarimMetni(u"Sözler"_s, o.vekil->kitapIsaretleri(SOZLER), {}, {}).contains(u'\u2068'));
    }

    // Kitap listesi başlıklar gelmeden ham kimlik göstermez: her `degisti`de ya boş ya da başlıklı.
    void kitap_listesi_ham_kimlik_gostermez()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b = o.bolum(SOZLER, 2);
        o.yaz({o.isaret(b, SOZLER, 100, 120, TUR_VURGU, QString(), 10)});
        QVERIFY(o.yerlesti());
        // Yeni model: başlıklar henüz gelmemişken kitap seçilir ve işaretler vardır.
        IsaretlerModeli m(o.vekil, o.veri, o.kulliyat, [&o] { return o.simdi; });
        QStringList hamlar;
        const auto denetle = [&] {
            for (const QVariant& v : m.kitaplar()) {
                const QVariantMap k = v.toMap();
                if (k.value(u"baslik"_s) == k.value(u"kimlik"_s))
                    hamlar << k.value(u"kimlik"_s).toString();
            }
            if (!m.kitap().isEmpty() && m.kitapBasligi().isEmpty() && !m.kitaplar().isEmpty())
                hamlar << u"başlıksız seçili"_s;
        };
        connect(&m, &IsaretlerModeli::degisti, &m, denetle);
        m.kitapAyarla(SOZLER);
        denetle();
        QVERIFY(bekle([&] { return !m.kitaplar().isEmpty(); }));
        QCOMPARE(m.kitapBasligi(), u"Sözler"_s);
        QVERIFY2(hamlar.isEmpty(), qPrintable(hamlar.join(u", "_s)));
    }

    // Dışa aktarma dosyaya: UTF-8, içerik disaAktarimMetni ile aynı (işaretler ve yer imleri özetin sırasıyla, bölüm
    // başlıkları ve yer iminin basılı sayfa metni külliyattan). Yazılamayan yol false.
    void disa_aktar_dosyaya()
    {
        sinama::kulliyatGerek();
        ModelOrtami o;
        QVERIFY(o.baslat());
        const Bolum b2 = o.bolum(SOZLER, 2), b4 = o.bolum(SOZLER, 4);
        o.yaz({o.isaret(b2, SOZLER, 100, 130, TUR_VURGU, {}, 3), o.isaret(b4, SOZLER, 200, 240, TUR_VURGU, u"notum"_s, 4),
               o.isaret(b2, SOZLER, 300, 320, TUR_ALT_CIZGI, {}, 5)});
        const YerImi y = o.yerImi(b4, SOZLER, 1000, 6);
        QVERIFY(o.yerlesti());
        IsaretlerModeli& m = *o.model;
        m.kitapAyarla(SOZLER);
        QVERIFY(bekle([&] { return m.kitapBasligi() == u"Sözler"_s; }));
        QCOMPARE(m.dosyaAdi(), u"Sözler-yer-imleri-ve-notlar.txt"_s);
        QVERIFY(m.klasor().isLocalFile());

        const QString yol = o.dizin.filePath(u"Sözler-yer-imleri-ve-notlar.txt"_s);
        QSignalSpy bitti(&m, &IsaretlerModeli::disaAktarildi);
        m.disaAktar(QUrl::fromLocalFile(yol));
        // İş, .then() bağlanmadan biterse devam disaAktar() içinde hemen çalışır (QFuture::then belgesi): sinyal o
        // zaman çağrı dönmeden gelmiştir.
        QVERIFY(m.disaAktariliyor() || bitti.count() == 1);
        QVERIFY(bitti.count() == 1 || bitti.wait(20000));
        QCOMPARE(bitti.first().first().toBool(), true);
        QVERIFY(!m.disaAktariliyor());
        QFile f(yol);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString icerik = QString::fromUtf8(f.readAll());

        const auto kb = *o.kulliyat->kitap(SOZLER);
        QHash<int, QString> basliklar;
        const QList<BolumBilgisi> bolumler = o.kulliyat->bolumler(kb);
        for (int k = 0; k < bolumler.size(); ++k)
            basliklar.insert(k, bolumler.at(k).baslik);
        const QString beklenen = disaAktarimMetni(
            u"Sözler"_s, o.vekil->kitapIsaretleri(SOZLER),
            {DisaAktarimYerImi{y, yerImiSayfaMetni(b4, y), bolumler.at(4).baslik}}, basliklar);
        QCOMPARE(icerik, beklenen);
        QVERIFY(icerik.contains(u"【Not】notum"_s));
        QVERIFY(!icerik.contains(u"【Yer imi metni】(Sayfa metni yok)"_s));

        bitti.clear();
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"Dışa aktarma dosyası açılamadı"_s));
        m.disaAktar(QUrl::fromLocalFile(o.dizin.filePath(u"yok/olmayan/dosya.txt"_s)));
        // Açılamayan dosya hemen başarısız olur; devam disaAktar() içinde çalışmış olabilir (yukarıdaki not).
        QVERIFY(bitti.count() == 1 || bitti.wait(20000));
        QCOMPARE(bitti.first().first().toBool(), false);
    }


    void kopyala_panoya()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        const auto k = o.kelimeler(4);
        QVERIFY(!k.isEmpty());
        QGuiApplication::clipboard()->setText(u"eski"_s);
        o.isaretci->kopyala();   // seçim yok: dokunmaz
        QCOMPARE(QGuiApplication::clipboard()->text(), u"eski"_s);
        o.oku->secimAyarla(o.bolum().sira, k.first().first, k.last().second);
        o.isaretci->kopyala();
        QCOMPARE(QGuiApplication::clipboard()->text(),
                 o.bolum().metin.mid(k.first().first, k.last().second - k.first().first));
        QCOMPARE(QGuiApplication::clipboard()->text(), o.oku->secim().value(u"metin"_s).toString());
    }
};

QTEST_MAIN(TstIsaretler)
#include "tst_isaretler.moc"
