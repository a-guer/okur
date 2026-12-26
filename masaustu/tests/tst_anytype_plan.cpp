#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/Varlik.h"

#include <QRegularExpression>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
// Çekirdek çağrıları kayitli:: üzerinden: ortak üreticide (tst_anytype_ortak) her çağrı bir fikstür örneği olur.
namespace kayitli = kelam::anytype::ortak::kayitli;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

KitapBilgisi sozlerKitabi()
{
    const auto k = kulliyat().kitap(SOZLER);
    return k ? *k : KitapBilgisi{};
}

// Sözler'in ilk 8 bölümü (Birinci … Sekizinci Söz), bir kez yüklenir.
const QList<Bolum>& sozler()
{
    static const QList<Bolum> b = [] {
        QList<Bolum> l;
        const KitapBilgisi kitap = sozlerKitabi();
        for (int i = 0; i < 8; ++i)
            l << kulliyat().bolum(kitap, i);
        return l;
    }();
    return b;
}

Isaret isaretYap(const QString& anahtar, int bolum, int bas, int son, const QString& notMetni, qint64 olusturma,
                 const QString& tur = TUR_VURGU)
{
    Isaret i;
    i.anahtar = anahtar;
    i.kitap = SOZLER;
    i.bolum = bolum;
    i.bas = bas;
    i.son = son;
    i.secili = sozler()[bolum].metin.mid(bas, son - bas);
    i.notMetni = notMetni;
    i.renk = u"#FFEB3B"_s;
    i.tur = tur;
    i.olusturma = i.guncelleme = olusturma;
    return i;
}

// Bölümde `bas`tan sonraki ilk ". " (nokta + boşluk) öncesine kadar bir seçim: seçim cümle ortasında biter.
struct Secim { int bas, son; };
Secim cumleOrtasi(int bolum, int arama)
{
    const QString& m = sozler()[bolum].metin;
    const int nokta = int(m.indexOf(u". "_s, arama));
    return {nokta - 25, nokta - 3};
}

QString okunanMetin(const QList<Bolum>& bolumler, const QSet<int>& okunan)
{
    QList<int> s(okunan.begin(), okunan.end());
    std::sort(s.begin(), s.end());
    QString m;
    for (int b : s)
        m += bolumler[b].metin;
    return m;
}

// Sentetik bölüm kurucusu: blokların parçaları ardışık ofsetlerle dizilir.
struct Kurucu {
    Bolum bolum;
    Sayfa sayfa;
    Parca ekle(Blok& b, const QString& m, ParcaTuru tur = ParcaTuru::Metin, const QString& hedef = {})
    {
        Parca p;
        p.bas = int(bolum.metin.size());
        p.metin = m;
        p.tur = tur;
        p.hedef = hedef;
        bolum.metin += m;
        b.parcalar << p;
        return p;
    }
    void blokBit(Blok& b, bool dipnot = false)
    {
        (dipnot ? sayfa.dipnotlar : sayfa.bloklar) << b;
    }
    Bolum bitir()
    {
        sayfa.no = 7;
        bolum.sayfalar = {sayfa};
        return bolum;
    }
};

} // namespace

class TstAnytypePlan : public QObject {
    Q_OBJECT

    // Sentetik bölümler: her biri tek paragraf; başlıklar "N. Bölüm".
    static Bolum sentetik(int sira, const QString& metin)
    {
        Kurucu k;
        k.bolum.sira = sira;
        k.bolum.baslik = QStringLiteral("%1. Bölüm").arg(sira + 1);
        if (!metin.isEmpty()) {
            Blok b;
            k.ekle(b, metin);
            k.blokBit(b);
        }
        return k.bitir();
    }
    static Isaret sentetikIsaret(const QString& anahtar, const QList<Bolum>& bl, int bolum, int son, qint64 olusturma)
    {
        Isaret i;
        i.anahtar = anahtar; i.kitap = SOZLER; i.bolum = bolum; i.bas = std::max(0, son - 1); i.son = son;
        i.notMetni = u"n"_s; i.olusturma = olusturma;
        Q_UNUSED(bl);
        return i;
    }


private slots:
    void initTestCase()
    {
        // Burada atlanmaz: atlanan initTestCase, aynı süreçteki sonraki sınıfları (tst_anytype_ortak) da sessizce boş geçirir.
        // Külliyat isteyen işlevler kulliyat() kapısında tek tek atlanır.
        if (!sinama::kulliyatVar() && !sinama::varlikZorunlu())
            return;
        QVERIFY(kulliyat().kitap(SOZLER).has_value());
        QVERIFY(sozler().size() == 8);
        qInfo() << "Bölüm başlıkları:" << sozler()[0].baslik << sozler()[1].baslik << sozler()[5].baslik;
    }

    // --- Not sayfası (P29): bölmenin ve gruplamanın birimi ---

    // Basılı sayfalar: {no, paragraflar}; aralarında satır sonu, dipnot sayfasının sonunda.
    static Bolum sayfali(int sira, const QList<std::pair<std::optional<int>, QStringList>>& sayfalar, const QString& dipnot = {})
    {
        Bolum b;
        b.sira = sira;
        b.baslik = QStringLiteral("%1. Bölüm").arg(sira + 1);
        const auto blok = [&](const QString& m) {
            if (!b.metin.isEmpty()) b.metin += u'\n';
            Parca p;
            p.bas = int(b.metin.size());
            p.metin = m;
            b.metin += m;
            Blok bl;
            bl.parcalar << p;
            return bl;
        };
        for (const auto& [no, paragraflar] : sayfalar) {
            Sayfa s;
            s.no = no;
            for (const QString& m : paragraflar) s.bloklar << blok(m);
            if (&no == &sayfalar.first().first && !dipnot.isEmpty()) {
                Blok d = blok(dipnot);
                d.tur = BlokTuru::Dipnot;
                s.dipnotlar << d;
            }
            b.sayfalar << s;
        }
        return b;
    }

    void test_not_sayfasi_basili()
    {
        const Bolum b = sayfali(0, {{5, {u"Bir iki."_s, u"Üç dört."_s}}, {6, {u"Beş."_s}}, {6, {u"Altı."_s}}, {7, {u"Yedi."_s}}}, u"Dipnot."_s);
        const int s6 = int(b.metin.indexOf(u"Beş"_s)), s7 = int(b.metin.indexOf(u"Yedi"_s)), son = int(b.metin.size());
        QCOMPARE(kayitli::notSayfasi(b, 0), (NotSayfasi{0, s6}));
        QCOMPARE(kayitli::notSayfasi(b, s6 - 2), (NotSayfasi{0, s6}));       // sayfanın dipnotu sayfasındadır
        QCOMPARE(kayitli::notSayfasi(b, s6), (NotSayfasi{s6, s7}));
        QCOMPARE(kayitli::notSayfasi(b, int(b.metin.indexOf(u"Altı"_s))), (NotSayfasi{s6, s7}));   // aynı numara tek sayfa
        QCOMPARE(kayitli::notSayfasi(b, s7), (NotSayfasi{s7, son}));
        QCOMPARE(kayitli::notSayfasi(b, son), (NotSayfasi{s7, son}));
        QCOMPARE(kayitli::notSayfasi(b, 100000), (NotSayfasi{s7, son}));
        QCOMPARE(kayitli::notSayfasi(b, -3), (NotSayfasi{0, s6}));
        QCOMPARE(kayitli::notSayfasi(Bolum{}, 4), (NotSayfasi{0, 0}));
    }

    void basili_sayfasi_olmayan_kitap_1500()
    {
        // 400'er harflik paragraflar: parça, 1500'ü dolduran paragrafın sonunda biter (4 paragraf), sonrakinin başında başlar.
        QStringList l;
        for (int i = 0; i < 10; ++i) l << QString(400, QChar(u'a' + i));
        const Bolum b = sayfali(0, {{std::nullopt, l}});
        const int adim = 4 * 401;
        QCOMPARE(kayitli::notSayfasi(b, 0), (NotSayfasi{0, adim}));
        QCOMPARE(kayitli::notSayfasi(b, adim - 1), (NotSayfasi{0, adim}));
        QCOMPARE(kayitli::notSayfasi(b, adim), (NotSayfasi{adim, 2 * adim}));
        QCOMPARE(kayitli::notSayfasi(b, 2 * adim + 5), (NotSayfasi{2 * adim, int(b.metin.size())}));   // artan parça
        // Tek uzun paragraf bölünmez.
        const Bolum u = sayfali(0, {{std::nullopt, {QString(5000, u'x'), u"son"_s}}});
        QCOMPARE(kayitli::notSayfasi(u, 3000), (NotSayfasi{0, 5001}));
        // Numarasız sayfaların sınırı sayılmaz (EPUB dosya bölmesi): parça bölüm başından ölçülür.
        const Bolum c = sayfali(0, {{std::nullopt, l.mid(0, 2)}, {std::nullopt, l.mid(2)}});
        QCOMPARE(kayitli::notSayfasi(c, 900), (NotSayfasi{0, adim}));
        // Önsözü numarasız kitap: numarasız baş kendi parçasıdır, basılı sayfaya taşmaz.
        const Bolum o = sayfali(0, {{std::nullopt, {u"Önsöz."_s}}, {1, {u"Metin."_s}}});
        QCOMPARE(kayitli::notSayfasi(o, 0), (NotSayfasi{0, 7}));
        QCOMPARE(kayitli::notSayfasi(o, 8), (NotSayfasi{7, 13}));
    }

    void ayni_sayfada_iki_cihaz_tek_grup()
    {
        // Aynı basılı sayfanın ayrı paragraflarındaki iki not: tek bölme, iki not zaman sırasıyla.
        const QList<Bolum> bl{sayfali(0, {{5, {u"Bir iki. Üç."_s, u"Dört beş. Altı."_s}}, {6, {u"Yedi sekiz."_s}}})};
        Isaret a = sentetikIsaret(u"a"_s, bl, 0, 3, 200), b = sentetikIsaret(u"b"_s, bl, 0, int(bl[0].metin.indexOf(u"beş"_s)) + 2, 100);
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {0}, {a, b}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].notlar, (QStringList{u"b"_s, u"a"_s}));
        QCOMPARE(planMetni(plan.bolumler[0], bl), u"Bir iki. Üç.\nDört beş. Altı.\n"_s);
        QCOMPARE(planMetni(plan.bolumler[1], bl), u"Yedi sekiz."_s);
        QVERIFY2(plan.bolumler[0].baslik.startsWith(u"1. Bölüm · s.5 · "_s), qPrintable(plan.bolumler[0].baslik));
        // Seçimsiz not (bölüm notu) sayfanın en başında: cümlesi o sayfadadır, önceki sayfaya düşmez.
        Isaret c = sentetikIsaret(u"c"_s, bl, 0, int(bl[0].metin.indexOf(u"Yedi"_s)), 300);
        c.bas = c.son;
        c.tur = TUR_BOLUM;
        QCOMPARE(kayitli::planla(sozlerKitabi(), bl, {0}, {a, b, c}, {}).bolumler.size(), 2);
        QCOMPARE(kayitli::planla(sozlerKitabi(), bl, {0}, {a, b, c}, {}).bolumler[1].notlar, QStringList{u"c"_s});
    }

    // Parçaların sırası kayıtların geliş sırasına bağlı değildir: oluşturulma zamanı, eşitse anahtar.
    void siralama_iki_cihazda_ayni()
    {
        const QList<Bolum> bl{sayfali(0, {{5, {u"Bir iki. Üç dört. Beş altı."_s}}, {6, {u"Yedi."_s}}})};
        QList<Isaret> l{sentetikIsaret(u"c"_s, bl, 0, 12, 100), sentetikIsaret(u"a"_s, bl, 0, 20, 200),
                        sentetikIsaret(u"b"_s, bl, 0, 3, 200), sentetikIsaret(u"d"_s, bl, 0, 5, 150)};
        std::sort(l.begin(), l.end(), [](const Isaret& x, const Isaret& y) { return x.anahtar < y.anahtar; });
        do {
            QCOMPARE(kayitli::planla(sozlerKitabi(), bl, {0}, l, {}).bolumler[0].notlar, (QStringList{u"c"_s, u"d"_s, u"a"_s, u"b"_s}));
        } while (std::next_permutation(l.begin(), l.end(), [](const Isaret& x, const Isaret& y) { return x.anahtar < y.anahtar; }));
    }

    void araya_sayfa_girince_ayri()
    {
        const QList<Bolum> bl{sayfali(0, {{5, {u"Bir iki."_s}}, {6, {u"Üç dört."_s}}, {7, {u"Beş altı."_s}}})};
        const Isaret a = sentetikIsaret(u"a"_s, bl, 0, 8, 100);   // sayfanın tam sonunda biter
        const Isaret b = sentetikIsaret(u"b"_s, bl, 0, int(bl[0].metin.indexOf(u"altı"_s)), 200);
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {0}, {a, b}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].notlar, QStringList{u"a"_s});
        QCOMPARE(planMetni(plan.bolumler[0], bl), u"Bir iki.\n"_s);
        QCOMPARE(plan.bolumler[1].notlar, QStringList{u"b"_s});
        QCOMPARE(planMetni(plan.bolumler[1], bl), u"Üç dört.\nBeş altı."_s);
    }

    void sayfa_bolum_sinirini_asmaz()
    {
        // s. 9 iki bölüme yayılır: her bölümün payı kendi sayfasıdır.
        const QList<Bolum> bl{sayfali(0, {{8, {u"Bir."_s}}, {9, {u"İki."_s}}}), sayfali(1, {{9, {u"Üç."_s}}, {10, {u"Dört."_s}}})};
        const Isaret a = sentetikIsaret(u"a"_s, bl, 0, int(bl[0].metin.size()), 100);
        const Isaret b = sentetikIsaret(u"b"_s, bl, 1, 2, 200);
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {0, 1}, {a, b}, {});
        QCOMPARE(plan.bolumler.size(), 3);
        QCOMPARE(plan.bolumler[0].notlar, QStringList{u"a"_s});
        QCOMPARE(plan.bolumler[0].sonOfset, int(bl[0].metin.size()));
        QCOMPARE(plan.bolumler[1].notlar, QStringList{u"b"_s});
        QCOMPARE(planMetni(plan.bolumler[1], bl), u"Üç.\n"_s);
    }

    void test_vurgu_notunun_sayfasi_ve_sirasi()
    {
        const QList<Bolum> bl{sayfali(0, {{5, {u"Bir iki üç."_s}}, {6, {u"Dört beş altı."_s}}})};
        const int s6 = int(bl[0].metin.indexOf(u"Dört"_s));
        Isaret v = sentetikIsaret(u"v"_s, bl, 0, s6 + 8, 100);   // iki sayfaya yayılan vurgu: başladığı sayfa
        v.bas = 4;
        v.renk = renkBasvurusu(2, TUR_VURGU);
        Isaret n = sentetikIsaret(u"n"_s, bl, 0, 8, 200);
        n.renk = NOT_RENGI;                                        // palette ilk rengin RGB'si, yine de vurgusuz
        Isaret w = n;
        w.anahtar = u"w"_s;
        w.son = s6 + 8;                                            // vurgusuz: bittiği yerin sayfası
        w.bas = 4;
        QVERIFY(vurgusuz(n));
        QVERIFY(!vurgusuz(v));
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {0}, {v, n, w}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].notlar, (QStringList{u"n"_s, u"v"_s}));   // vurgu notu altta
        QCOMPARE(plan.bolumler[1].notlar, QStringList{u"w"_s});
    }

    // --- Kendiliğinden vurgu rengi ve not sırası (§7.10, Görev 9b; ortak fikstür vurgu-sirasi.json) ---

    // Sayfadaki vurgu: bas'tan 3 harf, yuva `yuva`, oluşturma `t`.
    static Isaret sayfaVurgusu(const QString& anahtar, int bas, int yuva, qint64 t, const QString& tur = TUR_VURGU)
    {
        Isaret i;
        i.anahtar = anahtar; i.kitap = SOZLER; i.bolum = 0; i.bas = bas; i.son = bas + 3;
        i.renk = renkBasvurusu(yuva, tur); i.tur = tur; i.olusturma = i.guncelleme = t;
        return i;
    }

    // Araya sayfa girmedikçe renkler sırayla değişir; yeni sayfada yuva 0'dan başlar; silinen rengin yuvası yeniden
    // kullanılır; altısı da doluyken yedinci vurgu en son yapılanın ardındaki renktir (6 → 0).
    void test_renk_yuvasi_sirayla()
    {
        const QList<Bolum> bl{sayfali(0, {{5, {u"Bir iki üç dört beş altı yedi sekiz dokuz on."_s}},
                                          {6, {u"On bir on iki on üç on dört."_s}}})};
        const Bolum& b = bl[0];
        const int s6 = int(b.metin.indexOf(u"On bir"_s));
        QList<Isaret> l;
        for (int n = 0; n < 6; ++n) {
            const int bas = 4 * n;
            const int yuva = kayitli::vurguRenkYuvasi(b, l, bas);
            QCOMPARE(yuva, n);
            l << sayfaVurgusu(u"v%1"_s.arg(n), bas, yuva, 100 + n);
        }
        // Yeni sayfa (s. 6): baştan; sonraki vurgu yine sayfasının sırasıyla.
        QCOMPARE(kayitli::vurguRenkYuvasi(b, l, s6), 0);
        l << sayfaVurgusu(u"w0"_s, s6, 0, 200);
        QCOMPARE(kayitli::vurguRenkYuvasi(b, l, s6 + 8), 1);
        // Yedinci vurgu (s. 5'in altı yuvası dolu): en son yapılanın (v5, yuva 5) ardı → 0.
        QCOMPARE(kayitli::vurguRenkYuvasi(b, l, 30), 0);
        l << sayfaVurgusu(u"v6"_s, 30, 0, 300);
        QCOMPARE(kayitli::vurguRenkYuvasi(b, l, 34), 1);   // sekizinci: v6'nın ardı
        // Silinen rengin yuvası yeniden kullanılır (v2 ve v4 gitti: kullanılmayan ilk yuva 2).
        l.erase(std::remove_if(l.begin(), l.end(), [](const Isaret& i) { return i.anahtar == u"v2"_s || i.anahtar == u"v4"_s; }),
                l.end());
        QCOMPARE(kayitli::vurguRenkYuvasi(b, l, 34), 2);
        // Vurgunun sayfası başladığı yerdir: s. 5'te başlayıp s. 6'ya taşan vurgu s. 6'yı doldurmaz.
        QList<Isaret> tasan{sayfaVurgusu(u"t"_s, s6 - 4, 0, 400)};
        tasan[0].son = s6 + 5;
        QCOMPARE(kayitli::vurguRenkYuvasi(b, tasan, s6), 0);
        QCOMPARE(kayitli::vurguRenkYuvasi(b, tasan, 0), 1);
    }

    // Altı çizgi, vurgusuz kayıtlar (Not al, bölüm notu) ve palette olmayan renk sayılmaz; eski düz palet rengi sayılır;
    // rengi değiştirilmiş vurgu şimdiki rengiyle sayılır.
    void test_renk_yuvasi_sayilmayanlar()
    {
        Isaret alt = sayfaVurgusu(u"a"_s, 0, 0, 10, TUR_ALT_CIZGI);
        Isaret notAl = sayfaVurgusu(u"n"_s, 4, 0, 11);
        notAl.renk = NOT_RENGI;
        notAl.notMetni = u"not"_s;
        Isaret bolumNotu = sayfaVurgusu(u"b"_s, 8, 0, 12, TUR_BOLUM);
        bolumNotu.renk = BOLUM_NOTU_RENGI;
        Isaret eskiRenk = sayfaVurgusu(u"e"_s, 12, 0, 13);
        eskiRenk.renk = u"#FFEB3B"_s;
        QCOMPARE(kayitli::siradakiRenkYuvasi({alt, notAl, bolumNotu, eskiRenk}), 0);
        Isaret duzPalet = sayfaVurgusu(u"d"_s, 16, 0, 14);
        duzPalet.renk = u"#D6C58D"_s;   // eski kayıt: paletin ilk renginin düz hex'i
        QCOMPARE(kayitli::siradakiRenkYuvasi({duzPalet}), 1);
        Isaret degisen = sayfaVurgusu(u"c"_s, 20, 0, 15);
        degisen.renk = renkBasvurusu(3, TUR_VURGU);   // kullanıcı 0'dan 3'e çevirdi
        QCOMPARE(kayitli::siradakiRenkYuvasi({degisen}), 0);
        QCOMPARE(kayitli::siradakiRenkYuvasi({duzPalet, degisen}), 1);
        QCOMPARE(kayitli::siradakiRenkYuvasi({}), 0);
    }

    // Altısı da doluyken: en son oluşturulanın (oluşturma, eşitse anahtar) yuvası + 1; kayıtların sırası önemsiz.
    void test_renk_yuvasi_hepsi_doluyken_sonuncunun_ardindan()
    {
        QList<Isaret> l{sayfaVurgusu(u"a"_s, 0, 4, 10), sayfaVurgusu(u"b"_s, 4, 0, 20), sayfaVurgusu(u"c"_s, 8, 3, 60),
                        sayfaVurgusu(u"d"_s, 12, 1, 30), sayfaVurgusu(u"e"_s, 16, 5, 40), sayfaVurgusu(u"f"_s, 20, 2, 50)};
        QCOMPARE(kayitli::siradakiRenkYuvasi(l), 4);   // c (60, yuva 3) en yeni
        std::reverse(l.begin(), l.end());
        QCOMPARE(kayitli::siradakiRenkYuvasi(l), 4);
        l << sayfaVurgusu(u"g"_s, 24, 5, 60);           // aynı damga: anahtarı büyük olan (g) sonuncu → 5 + 1 = 0
        QCOMPARE(kayitli::siradakiRenkYuvasi(l), 0);
    }

    // §7.10: sayfanın notlarında önce vurgusuz notlar (oluşturma sırasıyla), altında vurgu notları metindeki yerine göre
    // (oluşturma sırası değil). Notsuz vurgu satır açmaz.
    void vurgu_notlari_vurgusuzlarin_altinda_metin_sirasiyla()
    {
        const QList<Bolum> bl{sayfali(0, {{5, {u"Bir iki üç dört. Beş altı yedi sekiz. Dokuz on."_s}}, {6, {u"On bir."_s}}})};
        const QString& m = bl[0].metin;
        auto vurgu = [&](const QString& anahtar, const QString& soz, int yuva, qint64 t, const QString& not_) {
            Isaret i = sentetikIsaret(anahtar, bl, 0, int(m.indexOf(soz)) + int(soz.size()), t);
            i.bas = int(m.indexOf(soz));
            i.renk = renkBasvurusu(yuva, TUR_VURGU);
            i.notMetni = not_;
            return i;
        };
        const Isaret v3 = vurgu(u"v3"_s, u"Dokuz"_s, 0, 10, u"üçüncü"_s);    // ilk yapılan, metinde en sonda
        const Isaret v1 = vurgu(u"v1"_s, u"iki"_s, 1, 30, u"birinci"_s);
        const Isaret v2 = vurgu(u"v2"_s, u"altı"_s, 2, 20, u"ikinci"_s);
        const Isaret v2b = vurgu(u"v2b"_s, u"altı yedi"_s, 3, 5, u"aynı başta uzun olan sonra"_s);
        const Isaret notsuz = vurgu(u"x"_s, u"Bir"_s, 4, 1, QString());
        Isaret a = sentetikIsaret(u"a"_s, bl, 0, 4, 300);                      // vurgusuz ("Not al": renk yok)
        Isaret b = sentetikIsaret(u"b"_s, bl, 0, int(m.indexOf(u"on."_s)), 100);
        b.renk = NOT_RENGI;
        const QList<Isaret> hepsi{v3, a, v1, notsuz, v2b, b, v2};
        const QStringList beklenen{u"b"_s, u"a"_s, u"v1"_s, u"v2"_s, u"v2b"_s, u"v3"_s};
        QCOMPARE(kayitli::sayfaNotSirasi(hepsi), beklenen);
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {0}, hepsi, {});
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].notlar, beklenen);
        // Geliş sırası önemsiz (iki cihazda aynı).
        QList<Isaret> ters = hepsi;
        std::reverse(ters.begin(), ters.end());
        QCOMPARE(kayitli::planla(sozlerKitabi(), bl, {0}, ters, {}).bolumler[0].notlar, beklenen);
        QCOMPARE(kayitli::sayfaNotSirasi(ters), beklenen);
    }

    void test_tek_not_iki_bolum()
    {
        const auto s = cumleOrtasi(1, 600);
        const Isaret n = isaretYap(u"n1"_s, 1, s.bas, s.son, u"Düşünce"_s, 10);
        const int kesim = kayitli::notSayfasi(sozler()[1], s.son).son;   // notun basılı sayfasının sonu
        QVERIFY(kesim > s.son);

        const auto plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1, 2}, {n}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        const PlanBolumu& a = plan.bolumler[0];
        QCOMPARE(a.tur, PlanBolumu::Metin);
        QCOMPARE(a.basBolum, 0);
        QCOMPARE(a.basOfset, 0);
        QCOMPARE(a.sonBolum, 1);
        QCOMPARE(a.sonOfset, kesim);
        QCOMPARE(a.notlar, QStringList{u"n1"_s});
        const QString alintiBasi = n.secili.simplified().split(u' ').mid(0, 4).join(u' ');
        QVERIFY2(QRegularExpression(QStringLiteral("^1\\.–2\\. Söz · s\\.%1–\\d+ · “.+…”$").arg(*sozler()[0].sayfalar.first().no)).match(a.baslik).hasMatch(),
                 qPrintable(a.baslik));
        QVERIFY2(a.baslik.contains(u"“"_s + alintiBasi), qPrintable(a.baslik + " / " + alintiBasi));

        const PlanBolumu& b = plan.bolumler[1];
        QCOMPARE(b.basBolum, 1);
        QCOMPARE(b.basOfset, kesim);
        QCOMPARE(b.sonBolum, 2);
        QCOMPARE(b.sonOfset, int(sozler()[2].metin.size()));
        QVERIFY(b.notlar.isEmpty());
        QVERIFY2(QRegularExpression(uR"(^2\.–3\. Söz · s\.\d+–\d+$)"_s).match(b.baslik).hasMatch(), qPrintable(b.baslik));
        qInfo().noquote() << a.baslik << "|" << b.baslik;
    }

    // Ruling P12: uzun okunmuş aralık kitap boyunca sabit kesim noktalarında (~TOGGLE_BLOK_SINIRI blokta bir paragraf
    // başı) parçalanır, sonrakiler " (devam)"; kesimler okumaya ve notlara bağlı değildir (okuma ilerleyince ya da not
    // eklenince önceki parçalar değişmez), bir notun bölmesi en çok bir parçanın içinde kalır.
    void test_uzun_aralik_sabit_kesimlerde_parcalanir()
    {
        auto bolumYap = [](int sira, int paragraf) {
            Kurucu k;
            k.bolum.sira = sira;
            k.bolum.baslik = QStringLiteral("%1. Bölüm").arg(sira + 1);
            for (int i = 0; i < paragraf; ++i) {
                if (i > 0) k.bolum.metin += u"\n"_s;
                Blok b;
                k.ekle(b, QStringLiteral("Paragraf %1-%2.").arg(sira).arg(i));
                k.blokBit(b);
            }
            Bolum b = k.bitir();
            b.sayfalar[0].no.reset();   // numarasız: not ~94 paragraflık parçanın sonunda böler
            return b;
        };
        const QList<Bolum> bl{bolumYap(0, 700), bolumYap(1, 500)};
        int enUzun = 0;
        auto parcalar = [&](const QSet<int>& okunan, const QList<Isaret>& isaretler) {
            QList<std::pair<int, int>> l;
            const auto plan = kayitli::planla(sozlerKitabi(), bl, okunan, isaretler, {});
            for (const PlanBolumu& p : plan.bolumler) {
                if (p.tur != PlanBolumu::Metin) continue;
                l << std::pair{p.basBolum, p.basOfset};
                enUzun = std::max(enUzun, int(planMetni(p, bl).count(u"Paragraf"_s)));
            }
            return std::pair{l, plan};
        };
        const auto [bir, plan1] = parcalar({0}, {});
        QCOMPARE(bir.size(), 2);   // 700 paragraf: 0–399, 400–699
        QCOMPARE(plan1.bolumler[0].baslik.contains(u"(devam)"_s), false);
        QVERIFY2(plan1.bolumler[1].baslik.startsWith(u"1. Bölüm (devam)"_s), qPrintable(plan1.bolumler[1].baslik));
        QCOMPARE(planMetni(plan1.bolumler[0], bl) + planMetni(plan1.bolumler[1], bl), bl[0].metin);
        // Okuma ilerler: önceki kesimler aynı.
        const auto [iki, plan2] = parcalar({0, 1}, {});
        QCOMPARE(iki.mid(0, 2), bir);
        QVERIFY(iki.size() >= 3);
        // Not eklenir: kesimler yerinde, not yalnız kendi parçasını böler.
        Isaret n = sentetikIsaret(u"n1"_s, bl, 0, int(bl[0].metin.indexOf(u"Paragraf 0-150."_s)) + 15, 5);
        n.kitap = sozlerKitabi().kimlik;
        const auto [uc, plan3] = parcalar({0, 1}, {n});
        QCOMPARE(uc.size(), iki.size() + 1);
        for (const auto& k : iki) QVERIFY(uc.contains(k));
        QCOMPARE(plan3.bolumler[0].notlar, QStringList{u"n1"_s});
        QString tum;
        for (const PlanBolumu& p : plan3.bolumler) tum += planMetni(p, bl);
        QCOMPARE(tum, bl[0].metin + bl[1].metin);
        QVERIFY2(enUzun <= TOGGLE_BLOK_SINIRI, qPrintable(QString::number(enUzun)));
    }

    void test_okunmayan_aralik()
    {
        const auto plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1, 2, 5}, {}, {});
        QCOMPARE(plan.bolumler.size(), 3);
        QCOMPARE(plan.bolumler[0].tur, PlanBolumu::Metin);
        QCOMPARE(plan.bolumler[0].baslik.left(8), u"1.–3. Sö"_s);
        QCOMPARE(plan.bolumler[1].tur, PlanBolumu::Okunmadi);
        QCOMPARE(plan.bolumler[1].baslik, u"4.–5. Söz okunmadı"_s);
        QCOMPARE(plan.bolumler[1].basBolum, 3);
        QCOMPARE(plan.bolumler[1].sonBolum, 4);
        QCOMPARE(plan.bolumler[2].tur, PlanBolumu::Metin);
        QVERIFY2(plan.bolumler[2].baslik.startsWith(u"6. Söz · s."_s), qPrintable(plan.bolumler[2].baslik));
        // Başta atlanan bölüm de gri satırdır; tek okunmayan bölüm tek ad alır.
        const auto bas = kayitli::planla(sozlerKitabi(), sozler(), {1}, {}, {});
        QCOMPARE(bas.bolumler.size(), 2);
        QCOMPARE(bas.bolumler[0].baslik, u"1. Söz okunmadı"_s);
        // Hiç okunmadıysa sayfa boştur.
        QVERIFY(kayitli::planla(sozlerKitabi(), sozler(), {}, {}, {}).bolumler.isEmpty());
    }

    void test_ayni_cumle_iki_not()
    {
        const auto s = cumleOrtasi(1, 600);
        // İki not farklı yerde seçilir ama aynı cümle sonuna düşer; girdi sırası oluşturma sırasının tersi.
        const Isaret ikinci = isaretYap(u"ikinci"_s, 1, s.bas + 5, s.son, u"İkinci"_s, 200);
        const Isaret birinci = isaretYap(u"birinci"_s, 1, s.bas, s.son - 2, u"Birinci"_s, 100);
        const auto plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1, 2}, {ikinci, birinci}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].notlar, (QStringList{u"birinci"_s, u"ikinci"_s}));
        QVERIFY(plan.bolumler[1].notlar.isEmpty());
    }

    void test_yeni_not_bolumu_boler()
    {
        const auto sa = cumleOrtasi(1, 600);
        const Isaret eski = isaretYap(u"eski"_s, 1, sa.bas, sa.son, u"Eski"_s, 100);
        const QSet<int> okunan{0, 1, 2};
        const auto once = kayitli::planla(sozlerKitabi(), sozler(), okunan, {eski}, {});
        QCOMPARE(once.bolumler.size(), 2);

        // Mevcut notun bulunduğu bölümün (0'dan eski nota kadar) ortasına yeni not.
        const auto sy = cumleOrtasi(0, 300);
        const Isaret yeni = isaretYap(u"yeni"_s, 0, sy.bas, sy.son, u"Yeni"_s, 200);
        const auto sonra = kayitli::planla(sozlerKitabi(), sozler(), okunan, {eski, yeni}, {});
        QCOMPARE(sonra.bolumler.size(), 3);
        QCOMPARE(sonra.bolumler[0].notlar, QStringList{u"yeni"_s});
        QCOMPARE(sonra.bolumler[1].notlar, QStringList{u"eski"_s});   // eski not sonraki parçada, yerinde
        QCOMPARE(sonra.bolumler[1].sonBolum, once.bolumler[0].sonBolum);
        QCOMPARE(sonra.bolumler[1].sonOfset, once.bolumler[0].sonOfset);
        QCOMPARE(sonra.bolumler[0].sonBolum, 0);
        QCOMPARE(sonra.bolumler[1].basBolum, 0);
        QCOMPARE(sonra.bolumler[1].basOfset, sonra.bolumler[0].sonOfset);
        QCOMPARE(sonra.bolumler[2].basOfset, once.bolumler[1].basOfset);
        QVERIFY(sonra.bolumler[2].notlar.isEmpty());

        // Son (notsuz) parçanın ortasına yeni not: eski bölüm olduğu gibi kalır.
        const auto sk = cumleOrtasi(2, 500);
        const Isaret sondaki = isaretYap(u"sonda"_s, 2, sk.bas, sk.son, u"Sonda"_s, 300);
        const auto uc = kayitli::planla(sozlerKitabi(), sozler(), okunan, {eski, sondaki}, {});
        QCOMPARE(uc.bolumler.size(), 3);
        QCOMPARE(uc.bolumler[0].baslik, once.bolumler[0].baslik);
        QCOMPARE(uc.bolumler[1].notlar, QStringList{u"sonda"_s});
        QCOMPARE(uc.bolumler[2].notlar, QStringList{});
    }

    void test_silinen_not_birlesir()
    {
        const auto s1 = cumleOrtasi(1, 600), s2 = cumleOrtasi(2, 500);
        const Isaret a = isaretYap(u"a"_s, 1, s1.bas, s1.son, u"A"_s, 100);
        const Isaret b = isaretYap(u"b"_s, 2, s2.bas, s2.son, u"B"_s, 200);
        const QSet<int> okunan{0, 1, 2};
        const auto ikili = kayitli::planla(sozlerKitabi(), sozler(), okunan, {a, b}, {});
        QCOMPARE(ikili.bolumler.size(), 3);
        const auto tekli = kayitli::planla(sozlerKitabi(), sozler(), okunan, {a}, {});
        QCOMPARE(tekli.bolumler.size(), 2);
        // Birleşen bölüm: a'nın bitişinden okunan koşunun sonuna.
        QCOMPARE(tekli.bolumler[1].basOfset, ikili.bolumler[1].basOfset);
        QCOMPARE(tekli.bolumler[1].sonBolum, ikili.bolumler[2].sonBolum);
        QCOMPARE(tekli.bolumler[1].sonOfset, ikili.bolumler[2].sonOfset);
        QVERIFY(tekli.bolumler[1].notlar.isEmpty());
        QCOMPARE(planMetni(tekli.bolumler[1], sozler()), planMetni(ikili.bolumler[1], sozler()) + planMetni(ikili.bolumler[2], sozler()));
        // Hiç not kalmayınca tek bölüm.
        QCOMPARE(kayitli::planla(sozlerKitabi(), sozler(), okunan, {}, {}).bolumler.size(), 1);
    }

    void test_metin_kaybi_yok()
    {
        const auto s1 = cumleOrtasi(1, 600), s2 = cumleOrtasi(2, 500), s3 = cumleOrtasi(5, 400), s0 = cumleOrtasi(0, 300);
        const QList<Isaret> hepsi = {
            isaretYap(u"a"_s, 1, s1.bas, s1.son, u"A"_s, 100),
            isaretYap(u"b"_s, 2, s2.bas, s2.son, u"B"_s, 200),
            isaretYap(u"c"_s, 5, s3.bas, s3.son, u"C"_s, 300),
            isaretYap(u"d"_s, 0, s0.bas, s0.son, u"D"_s, 400),
            isaretYap(u"e"_s, 2, s2.bas, s2.son, u""_s, 500),                     // notsuz vurgu: bölmez
            isaretYap(u"f"_s, 1, 5, 5, u""_s, 600, TUR_BOLUM),                    // bölüm notu bölüm başında
        };
        const QList<QSet<int>> kumeler = {{0}, {0, 1, 2}, {0, 1, 2, 5}, {1, 2, 3, 4, 5, 6, 7}, {2, 4, 7}, {0, 5}};
        for (const QSet<int>& okunan : kumeler) {
            for (int kac = 0; kac <= hepsi.size(); ++kac) {
                const auto plan = kayitli::planla(sozlerKitabi(), sozler(), okunan, hepsi.mid(0, kac), {});
                QString birlesik;
                QStringList notlar;
                for (const PlanBolumu& p : plan.bolumler) {
                    birlesik += planMetni(p, sozler());
                    notlar << p.notlar;
                }
                // Notu olan (okunmamış sayılsa da) bölümler okunmuş sayılır.
                QSet<int> etkin = okunan;
                for (const Isaret& i : hepsi.mid(0, kac))
                    if (i.notlu() || i.tur == TUR_BOLUM)
                        etkin.insert(i.bolum);
                QVERIFY2(birlesik == okunanMetin(sozler(), etkin), qPrintable(QStringLiteral("okunan=%1 kac=%2").arg(okunan.size()).arg(kac)));
                // Hiçbir not kaybolmaz ve tekrarlanmaz.
                int beklenen = 0;
                for (const Isaret& i : hepsi.mid(0, kac))
                    beklenen += (i.notlu() || i.tur == TUR_BOLUM) ? 1 : 0;
                QCOMPARE(notlar.size(), beklenen);
                QCOMPARE(QSet<QString>(notlar.begin(), notlar.end()).size(), beklenen);
            }
        }
    }

    void test_alinti_ve_sayfa_basligi()
    {
        const auto s = cumleOrtasi(1, 600);
        Isaret n = isaretYap(u"n"_s, 1, s.bas, s.son, u"x"_s, 1);
        n.secili = u"Bir iki üç dört beş altı yedi sekiz"_s;
        auto plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1}, {n}, {});
        QVERIFY2(plan.bolumler.first().baslik.endsWith(u"“Bir iki üç dört beş altı…”"_s), qPrintable(plan.bolumler.first().baslik));
        // 40 karakteri aşan önek kısalır; en az bir kelime kalır.
        n.secili = u"Muhteşemlikle olağanüstülüğünü anlatamadığımızdan dolayı kelime"_s;
        plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1}, {n}, {});
        QVERIFY2(plan.bolumler.first().baslik.endsWith(u"“Muhteşemlikle olağanüstülüğünü…”"_s), qPrintable(plan.bolumler.first().baslik));
        // Kısaltma işareti noktalamanın yanına binmez.
        QCOMPARE(kayitli::kesilmisAlinti(u"zeki, çevik gibiyim."_s), u"“zeki, çevik gibiyim…”"_s);
        QCOMPARE(kayitli::kesilmisAlinti(u"bir iki,"_s), u"“bir iki…”"_s);
        QCOMPARE(kayitli::kesilmisAlinti(u"durdu…"_s), u"“durdu…”"_s);
        QCOMPARE(kayitli::kesilmisAlinti(u"kim?"_s), u"“kim?…”"_s);
        QCOMPARE(kayitli::kesilmisAlinti(u"..."_s), u"“...…”"_s);
        // Seçili metin yoksa cümle kullanılır.
        n.secili.clear();
        plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1}, {n}, {});
        QVERIFY2(plan.bolumler.first().baslik.contains(u" · “"_s), qPrintable(plan.bolumler.first().baslik));
        // Tek bölüm, tek sayfa aralığı biçimi; notsuz son parça alıntısız.
        const auto tek = kayitli::planla(sozlerKitabi(), sozler(), {2}, {}, {});
        QVERIFY2(QRegularExpression(uR"(^3\. Söz · s\.\d+(–\d+)?$)"_s).match(tek.bolumler.last().baslik).hasMatch(),
                 qPrintable(tek.bolumler.last().baslik));
    }

    void test_vurgu_bolmez_ve_yer_imleri()
    {
        const auto s = cumleOrtasi(1, 600);
        Isaret v = isaretYap(u"v"_s, 1, s.bas, s.son, u""_s, 1);
        v.renk = u"#FFEB3B"_s;
        Isaret u = isaretYap(u"u"_s, 1, 10, 40, u""_s, 2, TUR_ALT_CIZGI);
        Isaret baska = isaretYap(u"z"_s, 2, 10, 40, u""_s, 3);
        YerImi y1, y2, y3;
        y1.anahtar = u"y1"_s; y1.kitap = SOZLER; y1.bolum = 2; y1.konum = YerImi::karakterKonumu(50);
        y2.anahtar = u"y2"_s; y2.kitap = SOZLER; y2.bolum = 0; y2.konum = YerImi::karakterKonumu(900);
        y3.anahtar = u"y3"_s; y3.kitap = u"herkul:risale:baska"_s;
        const auto plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 1, 2}, {v, u, baska}, {y1, y2, y3});
        QCOMPARE(plan.bolumler.size(), 1);
        const auto vur = plan.vurgular(1);
        QCOMPARE(vur.size(), 2);
        QCOMPARE(vur[0].bas, 10);
        QVERIFY(vur[0].altiCizili);
        QCOMPARE(vur[1].bas, s.bas);
        QCOMPARE(vur[1].renk, v.renk);
        QVERIFY(!vur[1].altiCizili);
        QCOMPARE(plan.vurgular(2).size(), 1);
        QVERIFY(plan.vurgular(3).isEmpty());
        // Defter'in sırası (birleşme, en yeni vurgu üstte): işaretlerin sırası (IsaretOzeti: yeniden eskiye) korunur.
        const auto yeniden = plan.vurgularYenidenEskiye(1);
        QCOMPARE(yeniden.size(), 2);
        QCOMPARE(yeniden[0].bas, s.bas);
        QCOMPARE(yeniden[1].bas, 10);
        QCOMPARE(plan.vurgularYenidenEskiye(2).size(), 1);
        QCOMPARE(plan.yerImleri.size(), 2);
        QCOMPARE(plan.yerImleri[0].anahtar, u"y2"_s);   // kitapta sıralı
        QCOMPARE(plan.yerImleri[1].anahtar, u"y1"_s);
    }

    void test_cumle_sonu()
    {
        // Paragraf 1: cümle ortası → nokta + kapanış tırnağı sonrası; paragraf 2: noktasız → paragraf sonu;
        // paragraf 3: Arapça soru işareti; paragraf 4: dipnot işaretli cümle; dipnot bloğu.
        Kurucu k;
        Blok p1, p2, p3, p4, d1;
        k.ekle(p1, u"Ey kardeş! Benden ne “istersin?” diye sordu. Sonra 3.5 oldu."_s);
        k.blokBit(p1);
        const int p1Son = int(k.bolum.metin.size());
        k.ekle(p2, u"Noktasız bir başlık satırı"_s);
        k.blokBit(p2);
        const int p2Bas = p1Son, p2Son = int(k.bolum.metin.size());
        k.ekle(p3, u"هل أنت هنا؟ نعم"_s);
        k.blokBit(p3);
        const int p3Bas = p2Son, p3Son = int(k.bolum.metin.size());
        k.ekle(p4, u"Bu bir hüküm"_s);
        k.ekle(p4, u"[1]"_s, ParcaTuru::DipnotIsareti, u"fn-7-1"_s);
        k.ekle(p4, u". Başka cümle."_s);
        k.blokBit(p4);
        const int p4Bas = p3Son;
        d1.kimlik = u"fn-7-1"_s;
        d1.tur = BlokTuru::Dipnot;
        const int d1Bas = int(k.bolum.metin.size());
        k.ekle(d1, u"Dipnot metni burada."_s);
        k.blokBit(d1, true);
        const Bolum b = k.bitir();
        const QString& m = b.metin;

        const auto at = [&](const QString& parca, int sonra = 0) { return int(m.indexOf(parca, sonra)); };
        // Cümle ortası: soru işareti + kapanış tırnağından sonra.
        QCOMPARE(kayitli::cumleSonu(b, at(u"ist"_s) + 2), at(u"?”"_s) + 2);
        // Sonraki cümle: noktada biter; "3.5" içindeki nokta bitirmez.
        QCOMPARE(kayitli::cumleSonu(b, at(u"diye sor"_s) + 5), at(u"sordu."_s) + 6);
        QCOMPARE(kayitli::cumleSonu(b, at(u"Sonra"_s) + 1), p1Son);
        QCOMPARE(kayitli::cumleSonu(b, at(u"3.5"_s) + 2), p1Son);
        // Seçim cümle sonunda (bitiriciden, boşluktan sonra bile) bitiyorsa yerinde kalır.
        QCOMPARE(kayitli::cumleSonu(b, at(u"kardeş!"_s) + 7), at(u"kardeş!"_s) + 7);
        QCOMPARE(kayitli::cumleSonu(b, at(u"kardeş!"_s) + 8), at(u"kardeş!"_s) + 8);
        QCOMPARE(kayitli::cumleSonu(b, 0), at(u"kardeş!"_s) + 7);
        // Paragraf sonunda nokta yoksa paragraf sonu; bitirici yoksa komşu paragrafa taşmaz.
        QCOMPARE(kayitli::cumleSonu(b, p2Bas + 5), p2Son);
        QCOMPARE(kayitli::cumleSonu(b, p2Son), p2Son);
        // Arapça soru işareti.
        QCOMPARE(kayitli::cumleSonu(b, p3Bas + 2), at(u"؟"_s) + 1);
        QCOMPARE(kayitli::cumleSonu(b, p3Bas + 2) - p3Bas, int(QStringLiteral("هل أنت هنا؟").size()));
        QCOMPARE(kayitli::cumleSonu(b, at(u"نعم"_s) + 1), p3Son);
        // Dipnot işaretinden önceki noktayı izleyen işaret cümleye dahildir: "hüküm[1]." değil "hüküm[1]" + "."
        QCOMPARE(kayitli::cumleSonu(b, p4Bas + 3), at(u". Başka"_s) + 1);
        // Dipnot metnine düşen seçim → bağlı bloğun (p4) sonu.
        QCOMPARE(kayitli::cumleSonu(b, d1Bas + 4), int(p4Bas + QStringLiteral("Bu bir hüküm[1]. Başka cümle.").size()));
        // Metin dışı konumlar kırpılır.
        QCOMPARE(kayitli::cumleSonu(b, 100000), p4Bas + int(QStringLiteral("Bu bir hüküm[1]. Başka cümle.").size()));   // sondaki dipnot → bağlı blok sonu
        QCOMPARE(kayitli::cumleSonu(b, -5), at(u"kardeş!"_s) + 7);
    }

    // --- Sayfa notunun yeri (tasarım 2026-12-24 N4; telefonun NotAlTest'iyle aynı vakalar) ---

    static QString notAraligi(const Bolum& b, int bas, int son)
    {
        const auto a = sayfaNotuAraligi(b, bas, son);
        return a ? QStringLiteral("%1-%2").arg(a->first).arg(a->second) : u"yok"_s;
    }

    void sayfa_notu_ekranda_biten_son_cumle()
    {
        const Bolum b = sentetik(0, u"Birinci cümle. İkinci cümle uzun sürer. Üçüncü."_s);
        QCOMPARE(notAraligi(b, 0, 30), u"0-14"_s);    // "Birinci cümle."; ikincisi sonraki ekranda biter
        QCOMPARE(notAraligi(b, 0, 47), u"40-47"_s);
        QCOMPARE(notAraligi(b, 20, 47), u"40-47"_s);
        QCOMPARE(notAraligi(b, 20, 40), u"20-39"_s);  // önceki ekranda başlamış: görünen kısmı
        // Biten cümle yok: görünen yazı; not noktası aynı basılı sayfada.
        QCOMPARE(notAraligi(b, 16, 30), u"16-30"_s);
        QCOMPARE(notSayfasi(b, cumleSonu(b, 30) - 1), notSayfasi(b, 16));
        // Ekran sınırındaki boşluklar aralığa girmez; sınırlar kırpılır; boş ya da ters aralık yer vermez.
        QCOMPARE(notAraligi(b, 14, 20), u"15-20"_s);
        QCOMPARE(notAraligi(b, -5, 1000), u"40-47"_s);
        QCOMPARE(notAraligi(b, 14, 15), u"yok"_s);
        QCOMPARE(notAraligi(b, 30, 30), u"yok"_s);
        QCOMPARE(notAraligi(b, 30, 10), u"yok"_s);
    }

    void sayfa_notu_bloklar_ve_dipnot()
    {
        // Cümle, noktasız başlık, dipnotlu cümle; ardından dipnot metni.
        Kurucu k;
        Blok p1, p2, p3, d1;
        k.ekle(p1, u"Dedi: “Evet.” Sonra sustu."_s);
        k.blokBit(p1);
        const int p2Bas = int(k.bolum.metin.size());
        k.ekle(p2, u"Noktasız başlık"_s);
        k.blokBit(p2);
        const int p3Bas = int(k.bolum.metin.size());
        k.ekle(p3, u"Bu bir hüküm."_s);
        k.ekle(p3, u"[1]"_s, ParcaTuru::DipnotIsareti, u"fn-7-1"_s);
        k.blokBit(p3);
        const int d1Bas = int(k.bolum.metin.size());
        d1.kimlik = u"fn-7-1"_s;
        d1.tur = BlokTuru::Dipnot;
        k.ekle(d1, u"Dipnot metni burada."_s);
        k.blokBit(d1, true);
        const Bolum b = k.bitir();
        const int son = int(b.metin.size());
        // Dipnot metni sayılmaz; dipnot işareti cümleye dahildir.
        QCOMPARE(notAraligi(b, 0, son), QStringLiteral("%1-%2").arg(p3Bas).arg(d1Bas));
        QCOMPARE(notAraligi(b, d1Bas, son), u"yok"_s);
        // Noktasız başlık biten cümlenin yerine geçmez; tek başına görünüyorsa kendisi.
        QCOMPARE(notAraligi(b, 0, p3Bas), QStringLiteral("14-%1").arg(p2Bas));
        QCOMPARE(notAraligi(b, p2Bas, p3Bas), QStringLiteral("%1-%2").arg(p2Bas).arg(p3Bas));
        QCOMPARE(notAraligi(b, 0, 13), u"0-13"_s);   // kapanış tırnağı cümleye dahil
    }

    void sayfa_notu_yalniz_resimli_ekran_yok()
    {
        Bolum b;
        Sayfa s;
        Blok resim, sus;
        resim.tur = BlokTuru::Resim;
        resim.resim = ResimVerisi{};
        s.bloklar << resim;
        b.sayfalar << s;
        QCOMPARE(notAraligi(b, 0, 0), u"yok"_s);
        QCOMPARE(notAraligi(b, 0, 100), u"yok"_s);
        // Yalnız süs işaretleri de yazı değildir.
        QCOMPARE(notAraligi(sentetik(0, u"* * *"_s), 0, 5), u"yok"_s);
        QCOMPARE(notAraligi(sentetik(0, u"…"_s), 0, 1), u"yok"_s);
    }

    void test_ascii_acilis_tirnagi_yutulmaz()
    {
        for (const QString& tirnak : {u"\""_s, u"'"_s}) {
            const QString m = u"Dedi. "_s + tirnak + u"Evet geldi."_s;
            const Bolum b = sentetik(0, m);
            const int bosluktan = int(m.indexOf(u' ')) + 1;
            QCOMPARE(kayitli::cumleSonu(b, bosluktan), bosluktan);           // boşluktan sonra bitti: tırnak sonraki cümlenin
            QCOMPARE(kayitli::cumleSonu(b, bosluktan - 1), bosluktan - 1);   // nokta sonunda
            QCOMPARE(kayitli::cumleSonu(b, 2), 5);                           // cümle ortası → nokta
        }
        // Gerçek kapanış tırnağı noktadan hemen sonra yutulur.
        const Bolum c = sentetik(0, u"Dedi: \"Evet.\" Sonra."_s);
        QCOMPARE(kayitli::cumleSonu(c, 9), int(QStringLiteral("Dedi: \"Evet.\"").size()));
    }

    void test_calisma_basinda_not_ofset_sifir()
    {
        // Boş bölümde not noktası 0: boş Metin parçası yalnız notu taşır (davranış sabit), not kaybolmaz.
        const QList<Bolum> bl = {sentetik(0, u"Ilk metin."_s), sentetik(1, QString())};
        const Isaret n = sentetikIsaret(u"n"_s, bl, 1, 0, 1);
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {1}, {n}, {});
        QCOMPARE(plan.bolumler.size(), 2);   // 1. bölüm okunmadı + boş parça
        QCOMPARE(plan.bolumler[0].tur, PlanBolumu::Okunmadi);
        QCOMPARE(plan.bolumler[1].tur, PlanBolumu::Metin);
        QCOMPARE(plan.bolumler[1].notlar, QStringList{u"n"_s});
        QCOMPARE(planMetni(plan.bolumler[1], bl), QString());
        // Aynı koşuda önceki parça varsa boş parça açılmaz: notlar tam olarak bir yerde.
        const auto iki = kayitli::planla(sozlerKitabi(), bl, {0, 1}, {n}, {});
        int toplam = 0;
        for (const PlanBolumu& p : iki.bolumler)
            toplam += int(p.notlar.size());
        QCOMPARE(toplam, 1);
        QCOMPARE(planMetni(iki.bolumler[0], bl), bl[0].metin);
    }

    void test_ayni_zaman_damgasi_anahtara_gore()
    {
        const auto s = cumleOrtasi(1, 600);
        const Isaret z = isaretYap(u"z"_s, 1, s.bas, s.son, u"Z"_s, 100);
        const Isaret a = isaretYap(u"a"_s, 1, s.bas, s.son, u"A"_s, 100);
        const Isaret m = isaretYap(u"m"_s, 1, s.bas, s.son, u"M"_s, 100);
        const QStringList beklenen{u"a"_s, u"m"_s, u"z"_s};
        for (const QList<Isaret>& girdi : {QList<Isaret>{z, a, m}, QList<Isaret>{m, z, a}, QList<Isaret>{a, m, z}})
            QCOMPARE(kayitli::planla(sozlerKitabi(), sozler(), {0, 1}, girdi, {}).bolumler.first().notlar, beklenen);
    }

    void test_not_bolum_sonunda()
    {
        const QList<Bolum> bl = {sentetik(0, u"Birinci metin burada."_s), sentetik(1, u"Ikinci metin burada."_s),
                                 sentetik(2, u"Ucuncu metin."_s)};
        const int son1 = int(bl[1].metin.size());
        const Isaret n = sentetikIsaret(u"n"_s, bl, 1, son1, 1);
        QCOMPARE(kayitli::cumleSonu(bl[1], son1), son1);
        const auto plan = kayitli::planla(sozlerKitabi(), bl, {0, 1, 2}, {n}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].sonBolum, 1);
        QCOMPARE(plan.bolumler[0].sonOfset, son1);
        QCOMPARE(plan.bolumler[0].notlar, QStringList{u"n"_s});
        QVERIFY2(plan.bolumler[0].baslik.startsWith(u"1.–2. Bölüm"_s), qPrintable(plan.bolumler[0].baslik));
        QCOMPARE(plan.bolumler[1].basBolum, 1);
        QCOMPARE(plan.bolumler[1].basOfset, son1);
        QCOMPARE(plan.bolumler[1].sonBolum, 2);
        QCOMPARE(plan.bolumler[1].baslik.left(10), u"3. Bölüm ·"_s);   // başlık yalnız 3. bölümü kapsar
        // Metin kaybı yok.
        QCOMPARE(planMetni(plan.bolumler[0], bl) + planMetni(plan.bolumler[1], bl), bl[0].metin + bl[1].metin + bl[2].metin);
    }

    void test_notlu_bolum_okunanda_yok()
    {
        // 2. bölümde (indeks 1) not var ama okunan {0, 2}: bölüm okunmuş sayılır, not düşmez, "okunmadı" satırı olmaz.
        const auto s = cumleOrtasi(1, 600);
        const Isaret n = isaretYap(u"n"_s, 1, s.bas, s.son, u"Not"_s, 1);
        const auto plan = kayitli::planla(sozlerKitabi(), sozler(), {0, 2}, {n}, {});
        QCOMPARE(plan.bolumler.size(), 2);
        for (const PlanBolumu& p : plan.bolumler)
            QCOMPARE(p.tur, PlanBolumu::Metin);
        QCOMPARE(plan.bolumler[0].notlar, QStringList{u"n"_s});
        QCOMPARE(planMetni(plan.bolumler[0], sozler()) + planMetni(plan.bolumler[1], sozler()),
                 sozler()[0].metin + sozler()[1].metin + sozler()[2].metin);
    }

    void test_cumle_sonu_gercek_metin()
    {
        // Gerçek Sözler bölümlerinde her ofset için sonuç ileri gider, blok içinde kalır ve bitiriciyle ya da blok sonuyla biter.
        for (int b = 0; b < 3; ++b) {
            const Bolum& bl = sozler()[b];
            QSet<int> blokSonlari;
            QList<QPair<int, int>> dipnotlar;
            for (const Sayfa& s : bl.sayfalar) {
                for (const Blok& blk : s.bloklar)
                    blokSonlari.insert(blk.son());
                for (const Blok& blk : s.dipnotlar)
                    dipnotlar << qMakePair(blk.bas(), blk.son());
            }
            for (int ofset = 1; ofset < bl.metin.size(); ofset += 37) {
                const int son = kayitli::cumleSonu(bl, ofset);
                bool dipnottaMi = false;
                for (const auto& [db, ds] : dipnotlar)
                    dipnottaMi = dipnottaMi || (db < ofset && ofset <= ds);
                QVERIFY2(son >= 1 && son <= bl.metin.size() && (dipnottaMi || son >= ofset), qPrintable(QString::number(ofset)));
                int ks = son;
                while (ks > 1 && bl.metin[ks - 1].isSpace())
                    --ks;
                const QChar c = bl.metin[ks - 1];
                const bool sonda = blokSonlari.contains(son);
                const bool dipnotKapagi = c == u']' || c == u')' || c == u'\u201D' || c == u'\u2019' || c == u'"';
                // Dipnot metnine düşen ofset bağlı blok sonuna gider; o da blok sonudur.
                QVERIFY2(sonda || dipnotKapagi || c == u'.' || c == u'!' || c == u'?' || c == u'\u2026',
                         qPrintable(QStringLiteral("b=%1 ofset=%2 son=%3 c=%4").arg(b).arg(ofset).arg(son).arg(c)));
            }
        }
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiPlan() { return new TstAnytypePlan; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_MAIN(TstAnytypePlan)
#endif
#include "tst_anytype_plan.moc"
