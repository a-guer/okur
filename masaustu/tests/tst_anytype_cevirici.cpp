#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/Varlik.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
// Çekirdek çağrıları kayitli:: üzerinden: ortak üreticide (tst_anytype_ortak) her çağrı bir fikstür örneği olur.
namespace kayitli = kelam::anytype::ortak::kayitli;

namespace {

// Parçaları ardışık ofsetlerle dizer; Bolum::metin parça metinlerinin birleşimidir.
struct Kurucu {
    QString metin;
    Parca parca(const QString& m, ParcaTuru tur = ParcaTuru::Metin, bool kalin = false, bool egik = false,
                const QString& anlam = {})
    {
        Parca p;
        p.bas = int(metin.size());
        p.metin = m;
        p.tur = tur;
        p.kalin = kalin;
        p.egik = egik;
        p.anlam = anlam;
        metin += m;
        return p;
    }
};

Blok blok(BlokTuru tur, const QList<Parca>& parcalar, Hiza hiza = Hiza::Sol, int derinlik = 1)
{
    Blok b;
    b.tur = tur;
    b.hiza = hiza;
    b.derinlik = derinlik;
    b.parcalar = parcalar;
    return b;
}

// Satır satır hücre parçaları; tabloda metin hücrelerdedir.
Blok tabloBlogu(const QList<QList<QList<Parca>>>& satirlar)
{
    auto t = std::make_shared<Tablo>();
    for (const QList<QList<Parca>>& hucreler : satirlar) {
        TabloSatiri s;
        for (const QList<Parca>& h : hucreler) {
            TabloHucresi x;
            x.sutun = int(s.hucreler.size());
            x.parcalar = h;
            s.hucreler << x;
        }
        t->sutunSayisi = std::max(t->sutunSayisi, int(s.hucreler.size()));
        t->satirlar << s;
    }
    Blok b;
    b.tur = BlokTuru::Tablo;
    b.tablo = t;
    return b;
}

Bolum bolumOlustur(const Kurucu& k, const QList<Sayfa>& sayfalar)
{
    Bolum b;
    b.metin = k.metin;
    b.sayfalar = sayfalar;
    return b;
}

Bolum tekBlok(const Kurucu& k, const Blok& b)
{
    Sayfa s;
    s.bloklar << b;
    return bolumOlustur(k, {s});
}

QJsonObject ilk(const QJsonArray& a, int i = 0) { return a.at(i).toObject(); }
QString metni(const QJsonArray& a, int i = 0) { return ilk(a, i).value(u"text"_s).toString(); }

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

// AnyBlock metnini düz metne çözer: kaçışları açar, <u>/<font> etiketlerini, ** ve * işaretlerini ve bağlantı
// sözdizimini (bağlantı metni kalır) atar.
QString duzMetin(const QString& t)
{
    static const QRegularExpression etiket(u"\\G</?(?:u|font)(?: [^>]*)?>"_s);
    static const QRegularExpression baglantiSonu(u"\\G\\]\\(anytype://object\\?objectId=[^)]*\\)"_s);
    QString c;
    const qsizetype n = t.size();
    for (qsizetype i = 0; i < n;) {
        const QChar ch = t[i];
        if (ch == u'\\' && i + 1 < n) {
            c += t[i + 1];
            i += 2;
        } else if (ch == u'<') {
            const auto m = etiket.match(t, i);
            if (m.hasMatch()) {
                i += m.capturedLength();
            } else {
                c += ch;
                ++i;
            }
        } else if (ch == u'*' || ch == u'[') {
            ++i;
        } else if (ch == u']') {
            const auto m = baglantiSonu.match(t, i);
            if (m.hasMatch()) {
                i += m.capturedLength();
            } else {
                c += ch;
                ++i;
            }
        } else {
            c += ch;
            ++i;
        }
    }
    return c;
}

QString bosluksuz(const QString& s)
{
    QString c;
    for (const QChar ch : s)
        if (!ch.isSpace())
            c += ch;
    return c;
}

const QString UST = u"⁰¹²³⁴⁵⁶⁷⁸⁹"_s;
QString ustSimgeRakam(const QString& r)
{
    QString s;
    for (const QChar c : r)
        s += UST[c.unicode() - u'0'];
    return s;
}

// Modelden, dönüştürücüden bağımsız beklenen düz akış: parçaların metni; dipnot işareti "[n]" ya da "n" → üst simge;
// işaretsiz sayfa dipnotu için sıra numarası öneki; sayfa ayraçları. Boşluk/satır sonu bosluksuz() ile atılır.
QString beklenenAkis(const Bolum& b)
{
    QString e;
    auto blokMetni = [](const Blok& bl) {
        QString m;
        for (const Parca& p : bl.parcalar) {
            if (p.tur == ParcaTuru::DipnotIsareti) {
                // "[12]" ve (Pırlanta'da) ayraçsız "12"
                static const QRegularExpression sayi(u"^(?:\\[\\s*(\\d+)\\s*\\]|(\\d+))$"_s);
                const auto r = sayi.match(p.metin.trimmed());
                m += r.hasMatch() ? ustSimgeRakam(r.captured(1) + r.captured(2)) : p.metin;
            } else {
                m += p.metin;
            }
        }
        return m;
    };
    for (const Sayfa& s : b.sayfalar) {
        for (const Blok& bl : s.bloklar)
            e += blokMetni(bl) + u'\n';
        for (qsizetype i = 0; i < s.dipnotlar.size(); ++i) {
            const Blok& bl = s.dipnotlar[i];
            const QString m = blokMetni(bl);
            const bool isaretli = !bl.parcalar.isEmpty() && bl.parcalar.first().tur == ParcaTuru::DipnotIsareti;
            if (!bosluksuz(m).isEmpty())
                e += (isaretli ? QString() : ustSimgeRakam(QString::number(i + 1))) + m + u'\n';
        }
        if (s.no && *s.no > 0)
            e += u"— "_s + QString::number(*s.no) + u" —\n"_s;
    }
    return e;
}

// Çıktının düz akışı (bloklar sırayla).
QString cikisAkisi(const QJsonArray& a)
{
    QString c;
    for (int i = 0; i < a.size(); ++i)
        c += duzMetin(metni(a, i)) + u'\n';
    return c;
}

// Etiketler dengeli mi; birleştirici işaret hemen bir açılış/kapanış sınırının ardından gelmemeli.
void etiketleriSina(const QString& t)
{
    static const QRegularExpression ac(u"(?<!\\\\)<(u|font)[ >]"_s), kapat(u"(?<!\\\\)</(u|font)>"_s);
    QVERIFY2(t.count(ac) == t.count(kapat), qPrintable(t.left(300)));
}

// Kaçışsız `[` içerir mi (öncesinde tek sayıda ters bölü olmayan).
bool kacissizKose(const QString& s)
{
    int ters = 0;
    for (const QChar c : s) {
        if (c == u'[' && ters % 2 == 0)
            return true;
        ters = c == u'\\' ? ters + 1 : 0;
    }
    return false;
}

} // namespace

class TstAnytypeCevirici : public QObject {
    Q_OBJECT
private slots:
    void test_paragraf_ve_hizalar()
    {
        Kurucu k;
        const Parca p = k.parca(u"Merhaba dünya"_s);
        const QList<std::pair<Hiza, QString>> beklenen = {{Hiza::IkiYana, u"justify"_s}, {Hiza::Orta, u"center"_s},
                                                          {Hiza::Sag, u"right"_s}, {Hiza::Sol, QString()}};
        for (const auto& [hiza, ad] : beklenen) {
            const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, {p}, hiza)), {}, 1);
            QCOMPARE(a.size(), 1);
            QCOMPARE(ilk(a).value(u"type"_s).toString(), u"paragraph"_s);
            QCOMPARE(metni(a), u"Merhaba dünya"_s);
            QCOMPARE(ilk(a).value(u"indent"_s).toInt(), 1);
            if (ad.isEmpty())
                QVERIFY(!ilk(a).contains(u"align"_s));   // sol yazılmaz
            else
                QCOMPARE(ilk(a).value(u"align"_s).toString(), ad);
        }
    }

    void test_baslik_derinlikleri()
    {
        const QList<std::pair<int, QString>> beklenen = {{0, u"heading_1"_s}, {1, u"heading_1"_s},
                                                        {2, u"heading_2"_s}, {3, u"heading_3"_s},
                                                        {4, u"heading_3"_s}, {6, u"heading_3"_s}};
        for (const auto& [derinlik, tur] : beklenen) {
            Kurucu k;
            const Parca p = k.parca(u"Başlık"_s);
            const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Baslik, {p}, Hiza::Orta, derinlik)), {}, 0);
            QCOMPARE(ilk(a).value(u"type"_s).toString(), tur);
            QCOMPARE(ilk(a).value(u"align"_s).toString(), u"center"_s);
        }
    }

    void test_kalin_egik()
    {
        Kurucu k;
        const QList<Parca> ps = {k.parca(u"a "_s), k.parca(u"kalın "_s, ParcaTuru::Metin, true),
                                 k.parca(u"eğik"_s, ParcaTuru::Metin, false, true),
                                 k.parca(u" ikisi"_s, ParcaTuru::Metin, true, true)};
        const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, ps)), {}, 0);
        // Boşluk işaretin dışında kalır; kalın dıştadır, eğik içte.
        QCOMPARE(metni(a), u"a **kalın** *eğik* ***ikisi***"_s);
    }

    void test_dipnot_ust_simge_ve_sayfa_sonu()
    {
        Kurucu k;
        Sayfa s;
        s.no = 850;
        s.bloklar << blok(BlokTuru::Paragraf, {k.parca(u"Söz"_s), k.parca(u"[12]"_s, ParcaTuru::DipnotIsareti),
                                               k.parca(u" ve"_s), k.parca(u"[*]"_s, ParcaTuru::DipnotIsareti)});
        s.dipnotlar << blok(BlokTuru::Dipnot, {k.parca(u"Birinci not."_s)});
        s.dipnotlar << blok(BlokTuru::Dipnot, {k.parca(u"[2]"_s, ParcaTuru::DipnotIsareti), k.parca(u" İkinci."_s)});
        const QJsonArray a = kayitli::cevir(bolumOlustur(k, {s}), {}, 1);
        QCOMPARE(a.size(), 4);   // gövde, iki dipnot, sayfa ayracı
        QCOMPARE(metni(a, 0), u"Söz¹² ve\\[\\*\\]"_s);   // sayı olmayan işaret parçanın metni aynen
        QCOMPARE(metni(a, 1), u"<font color=\"grey\">¹ Birinci not.</font>"_s);
        QCOMPARE(metni(a, 2), u"<font color=\"grey\">² İkinci.</font>"_s);
        QCOMPARE(metni(a, 3), u"<font color=\"grey\">— 850 —</font>"_s);
    }

    void test_sayfa_ayraci()
    {
        Kurucu k;
        Sayfa s1, s2;
        s1.no = 849;
        s1.bloklar << blok(BlokTuru::Paragraf, {k.parca(u"bir"_s)});
        s2.bloklar << blok(BlokTuru::Paragraf, {k.parca(u"iki"_s)});   // sayfa numarası yok
        const QJsonArray a = kayitli::cevir(bolumOlustur(k, {s1, s2}), {}, 0);
        QCOMPARE(a.size(), 3);
        QCOMPARE(metni(a, 1), u"<font color=\"grey\">— 849 —</font>"_s);
        QCOMPARE(ilk(a, 1).value(u"align"_s).toString(), u"center"_s);
        QCOMPARE(metni(a, 2), u"iki"_s);
    }

    void test_anlam_nesne_baglantisi()
    {
        Kurucu k;
        const QList<Parca> ps = {k.parca(u"Hazreti "_s),
                                 k.parca(u"Kur’ân"_s, ParcaTuru::Metin, false, false, u"Kuran"_s),
                                 k.parca(u" gibi"_s, ParcaTuru::Metin, false, false, u"x"_s)};
        QStringList sorulan;
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [&](const QString& anahtar) {
            sorulan << anahtar;
            return anahtar == u"kuran"_s ? u"bafy/ab c+d"_s : QString();   // "gibi" için nesne yok
        };
        const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, ps)), ayar, 0);
        QCOMPARE(metni(a), u"Hazreti [Kur’ân](anytype://object?objectId=bafy%2Fab%20c%2Bd) gibi"_s);
        QCOMPARE(sorulan, (QStringList{u"kuran"_s, u"gibi"_s}));
        // Eşleyici yoksa bağlantı da yok.
        QCOMPARE(metni(kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, ps)), {}, 0)), u"Hazreti Kur’ân gibi"_s);
    }

    void test_vurgu_arka_plan()
    {
        Kurucu k;
        const Parca p = k.parca(u"abcdefgh"_s);
        CeviriAyari ayar;
        ayar.vurgular << VurguAraligi{2, 5, u"#D6C58D"_s, false} << VurguAraligi{4, 7, QString(), true};
        const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, {p})), ayar, 0);
        // Dilimler vurgu sınırlarından kesilir; font dışta, <u> içtedir; ortak font açık kalır (SPEC §8.3 adım 5).
        QCOMPARE(metni(a), u"ab<font background=\"yellow\">cd<u>e</u></font><u>fg</u>h"_s);
        // Vurgu parçanın dışındaysa dokunmaz; ofset parça başına göredir.
        Kurucu k2;
        k2.parca(u"0123456789"_s);
        const Parca q = k2.parca(u"xyz"_s);   // bas = 10
        CeviriAyari ayar2;
        ayar2.vurgular << VurguAraligi{11, 12, u"#9DAFC1"_s, false};
        // Kayıtlı çağrılar ayrı deyimlerde: tek ifadede sıraları derleyiciye kalır (arm64 soldan, x86_64 sağdan), ortak
        // fikstürdeki örnek sırası da değişirdi.
        const QJsonArray a2 = kayitli::cevir(tekBlok(k2, blok(BlokTuru::Paragraf, {q})), ayar2, 0);
        const QString renk = kayitli::anytypeRengi(u"#9DAFC1"_s);
        QCOMPARE(metni(a2), u"x<font background=\"%1\">y</font>z"_s.arg(renk));
    }

    void test_ozel_karakterler_kacislanir()
    {
        QCOMPARE(kayitli::kacis(u"a*b\\c`d[e]f~g<h"_s), u"a\\*b\\\\c\\`d\\[e\\]f\\~g\\<h"_s);
        // `_x_` eğik okunur (SPEC §8.1); `\_` geçerli kaçıştır.
        QCOMPARE(kayitli::kacis(u"a_b_c"_s), u"a\\_b\\_c"_s);
        Kurucu k;
        const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, {k.parca(u"[1] x*y"_s)})), {}, 0);
        QCOMPARE(metni(a), u"\\[1\\] x\\*y"_s);
    }

    void test_ve_isareti_yalniz_varlik_basinda_kacislanir()
    {
        // SPEC §8.2: `&` yalnız geçerli bir varlığın başında kaçışlanır; görünür metin `&amp;` aynen kalır.
        QCOMPARE(kayitli::kacis(u"&amp; &lt; &gt; &quot; &apos; &nbsp; &#65; &#x4f; &#X4F;"_s),
            u"\\&amp; \\&lt; \\&gt; \\&quot; \\&apos; \\&nbsp; \\&#65; \\&#x4f; \\&#X4F;"_s);
        QCOMPARE(kayitli::kacis(u"A & B &x &amp &#; &;"_s), u"A & B &x &amp &#; &;"_s);   // varlık değil: dokunulmaz
        Kurucu k;
        const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, {k.parca(u"R&amp;D &lt;b&gt; ve A&B"_s)})), {}, 0);
        QCOMPARE(metni(a), u"R\\&amp;D \\&lt;b\\&gt; ve A&B"_s);
    }

    // Eklenen kitabın (paket v2) blokları: hiçbir metin kaybolmaz. Tablo satır başına bir paragraf (hücreler " | "), liste,
    // alıntı ve altyazı düz paragraf; resim ve sayfa işareti atlanır.
    void kitaplarim_yeni_bloklari()
    {
        Kurucu k;
        Sayfa s;
        Blok madde = blok(BlokTuru::Paragraf, {k.parca(u"madde"_s)});
        madde.liste = ListeOgesi{true, 3, 1, {}, false};
        Blok alinti = blok(BlokTuru::Paragraf, {k.parca(u"alıntı"_s)});
        alinti.alinti = true;
        Blok altyazi = blok(BlokTuru::Paragraf, {k.parca(u"Tablo 1"_s)}, Hiza::Orta);
        altyazi.altyazi = true;
        Blok resim;
        resim.tur = BlokTuru::Resim;
        resim.resim = ResimVerisi{{}, 0, 0, u"açıklama"_s};
        Blok isaret;
        isaret.tur = BlokTuru::SayfaIsareti;
        isaret.etiket = u"85"_s;
        s.bloklar << madde << resim << alinti << isaret << altyazi
                  << tabloBlogu({{{k.parca(u"A"_s)}, {k.parca(u"B"_s)}},
                                 {{k.parca(u"1"_s)}, {k.parca(u"2"_s)}},
                                 {{}, {k.parca(u"x*"_s, ParcaTuru::Metin, true)}, {}},   // boş hücrenin yeri durur
                                 {{}, {}}});                                             // boş satır atlanır
        QJsonArray a = kayitli::cevir(bolumOlustur(k, {s}), {}, 1);
        QStringList metinler;
        for (int i = 0; i < int(a.size()); ++i) {
            QCOMPARE(ilk(a, i).value(u"type"_s).toString(), u"paragraph"_s);
            QCOMPARE(ilk(a, i).value(u"indent"_s).toInt(), 1);
            metinler << metni(a, i);
        }
        QCOMPARE(metinler, (QStringList{u"madde"_s, u"alıntı"_s, u"Tablo 1"_s, u"A | B"_s, u"1 | 2"_s, u" | **x\\*** | "_s}));

        // Vurgu hücreleri kapsasa da ayraca taşmaz; satır sonu ve dipnot işareti hücrede de çalışır.
        Kurucu k2;
        const Blok t = tabloBlogu({{{k2.parca(u"bir"_s), k2.parca({}, ParcaTuru::SatirSonu), k2.parca(u"iki"_s)},
                                    {k2.parca(u"üç"_s), k2.parca(u"[2]"_s, ParcaTuru::DipnotIsareti)}}});
        CeviriAyari ayar;
        ayar.vurgular << VurguAraligi{3, 8, u"#9DAFC1"_s, false};
        a = kayitli::cevir(tekBlok(k2, t), ayar, 0);
        QCOMPARE(a.size(), 1);
        const QString renk = kayitli::anytypeRengi(u"#9DAFC1"_s);
        QCOMPARE(metni(a), u"bir\n<font background=\"%1\">iki</font> | <font background=\"%1\">üç</font>²"_s.arg(renk));
    }

    // Ortak fikstürün her bölümünde çevrilen metin bölüm metninin bütün harflerini taşır.
    void kitaplarim_fiksturu_metin_kaybetmez()
    {
        const QString kimlik = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        const Kulliyat kl(Kaynaklar::herkulKoku(),
                          qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        const KitapBilgisi kitap = *kl.kitap(kimlik);
        const auto harfler = [](const QString& m) {
            QString h;
            for (const QChar c : m)
                if (c.isLetter() || c.isMark())
                    h += c;
            return h;
        };
        for (int i = 0; i < int(kl.bolumler(kitap).size()); ++i) {
            const Bolum b = kl.bolum(kitap, i);
            const QJsonArray a = kayitli::cevir(b, {}, 0);
            QString cevrilen;
            for (int j = 0; j < int(a.size()); ++j)
                cevrilen += duzMetin(metni(a, j));
            QCOMPARE(harfler(cevrilen), harfler(b.metin));
        }
    }

    // Paket v3 (PDF): bekleyen bölüm (metni boş, bloksuz sayfa) boş blok listesine çevrilir, vurgu aralığı olsa da çökmez;
    // hazır bölümlerde sayfa işareti (denetim işaretli olsa da) blok ya da yazı üretmez, metin kaybolmaz.
    void anytype_bekleyen_bolum_cokmez()
    {
        const QString kimlik = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
        const Kulliyat kl(Kaynaklar::herkulKoku(),
                          qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/pdf/kismi"_s);
        const KitapBilgisi kitap = *kl.kitap(kimlik);
        const auto harfler = [](const QString& m) {
            QString h;
            for (const QChar c : m)
                if (c.isLetter() || c.isMark())
                    h += c;
            return h;
        };
        QCOMPARE(kl.bolumler(kitap).size(), 4);
        CeviriAyari ayar;
        ayar.vurgular << VurguAraligi{0, 40, u"#9DAFC1"_s, true};
        for (int i = 0; i < 4; ++i) {
            const Bolum b = kl.bolum(kitap, i);
            const QJsonArray a = bolumBloklari(b, ayar, 0);
            if (!kl.bolumHazir(kimlik, i)) {
                QCOMPARE(b.metin, QString());
                QCOMPARE(a.size(), 0);
                continue;
            }
            QString cevrilen;
            for (int j = 0; j < int(a.size()); ++j)
                cevrilen += duzMetin(metni(a, j));
            QCOMPARE(harfler(cevrilen), harfler(b.metin));
        }
    }

    // SPEC §8.3 adım 5: dış → iç sıra bağlantı > font > <u> > ** > *; dipnotun gri yazı rengi de dilim katmanında.
    void test_dipnot_baglanti_ve_vurgu_kanonik_sirada()
    {
        Kurucu k;
        Sayfa s;
        s.dipnotlar << blok(BlokTuru::Dipnot, {k.parca(u"Nur "_s), k.parca(u"hakikat"_s, ParcaTuru::Metin, true, false, u"hakikat"_s),
                                               k.parca(u" son"_s)});
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [](const QString&) { return u"obj1"_s; };
        const QJsonArray a = kayitli::cevir(bolumOlustur(k, {s}), ayar, 1);
        QCOMPARE(a.size(), 1);
        QCOMPARE(metni(a),
            u"<font color=\"grey\">¹ Nur </font>[<font color=\"grey\">**hakikat**</font>](anytype://object?objectId=obj1)"
            u"<font color=\"grey\"> son</font>"_s);
    }

    void test_dipnot_gri_ve_arka_plan_cakisirsa_tek_etiket()
    {
        Kurucu k;
        const Parca bir = k.parca(u"bir"_s);                              // bas 0
        const Parca sonu = k.parca(u"\n"_s, ParcaTuru::SatirSonu);         // bas 3
        const Parca iki = k.parca(u"ab"_s);                               // bas 4..6
        Sayfa s;
        s.dipnotlar << blok(BlokTuru::Dipnot, {bir, sonu, iki});
        const QString renk = kayitli::anytypeRengi(u"#9DAFC1"_s);
        // İkinci satırın tamamı arka planlı → gri ile aralıkları çakışır: TEK <font> (renk önce, sonra background).
        CeviriAyari ayar;
        ayar.vurgular << VurguAraligi{4, 6, u"#9DAFC1"_s, false};
        QCOMPARE(metni(kayitli::cevir(bolumOlustur(k, {s}), ayar, 1)),
            u"<font color=\"grey\">¹ bir</font>\n<font color=\"grey\" background=\"%1\">ab</font>"_s.arg(renk));
        // Arka plan satırın yalnız bir kısmında → iç içe: gri dışta, arka plan içte.
        CeviriAyari ayar2;
        ayar2.vurgular << VurguAraligi{1, 2, u"#9DAFC1"_s, false};
        QCOMPARE(metni(kayitli::cevir(bolumOlustur(k, {s}), ayar2, 1)),
            u"<font color=\"grey\">¹ b<font background=\"%1\">i</font>r</font>\n<font color=\"grey\">ab</font>"_s.arg(renk));
    }

    void test_dipnot_satir_sonu_griyi_keser()
    {
        Kurucu k;
        Sayfa s;
        s.dipnotlar << blok(BlokTuru::Dipnot, {k.parca(u"bir"_s), k.parca(u"\n"_s, ParcaTuru::SatirSonu), k.parca(u"iki"_s)});
        QCOMPARE(metni(kayitli::cevir(bolumOlustur(k, {s}), {}, 1)),
            u"<font color=\"grey\">¹ bir</font>\n<font color=\"grey\">iki</font>"_s);
    }

    void test_arapca_korunur()
    {
        Kurucu k;
        const QString ar = u"بِسْمِ اللَّهِ"_s;
        QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Arapca, {k.parca(ar, ParcaTuru::Arapca)}, Hiza::Orta)), {}, 0);
        QCOMPARE(metni(a), ar);
        QCOMPARE(ilk(a).value(u"type"_s).toString(), u"paragraph"_s);
        QCOMPARE(ilk(a).value(u"align"_s).toString(), u"center"_s);
        // Şiir: satırlar yumuşak satır sonuyla, hiza korunur; boş bloklar atlanır.
        Kurucu k2;
        const QList<Parca> siir = {k2.parca(u"bir"_s), k2.parca(u"\n"_s, ParcaTuru::SatirSonu), k2.parca(u"iki"_s)};
        a = kayitli::cevir(tekBlok(k2, blok(BlokTuru::Siir, siir, Hiza::Orta)), {}, 0);
        QCOMPARE(metni(a), u"bir\niki"_s);
        QCOMPARE(ilk(a).value(u"align"_s).toString(), u"center"_s);
        Kurucu k3;
        QCOMPARE(kayitli::cevir(tekBlok(k3, blok(BlokTuru::Paragraf, {k3.parca(u"  "_s)})), {}, 0).size(), 0);
    }

    void test_renk_eslemesi()
    {
        const QStringList gecerli = {u"grey"_s, u"yellow"_s, u"orange"_s, u"red"_s, u"pink"_s,
                                     u"purple"_s, u"blue"_s, u"ice"_s, u"teal"_s, u"lime"_s};
        for (const QString& r : VARSAYILAN_PALET) {
            const QString ad = kayitli::anytypeRengi(r);
            QVERIFY2(gecerli.contains(ad), qPrintable(r + u" → "_s + ad));
            QCOMPARE(kayitli::anytypeRengi(r), ad);                                  // deterministik
            QCOMPARE(kayitli::anytypeRengi(u"#40"_s + r.mid(1)), ad);                // alfa etkilemez
            qInfo().noquote() << r << "→" << ad;
        }
        QCOMPARE(kayitli::anytypeRengi(u"#D6C58D"_s), u"yellow"_s);
        QCOMPARE(kayitli::anytypeRengi(NOT_RENGI), u"yellow"_s);
        QCOMPARE(kayitli::anytypeRengi(u"#CFA09A"_s), u"red"_s);   // soluk gül kurusu
        QCOMPARE(kayitli::anytypeRengi(u"#A7B59D"_s), u"lime"_s);
        QCOMPARE(kayitli::anytypeRengi(u"#9DAFC1"_s), u"ice"_s);
        QCOMPARE(kayitli::anytypeRengi(u"#AFB0AC"_s), u"grey"_s);
        // Görev 9b düzeltme turu 1, m3: kahve kroması nötr eşiğinin altında kaldığından griye düşüyordu. Paletin altı yuvası
        // açık tabloyla eşlenir; altısı da ayrı Anytype rengidir (kahve → orange: Anytype'ta kahve yok, en yakın sıcak ton).
        QCOMPARE(kayitli::anytypeRengi(u"#B2A198"_s), u"orange"_s);
        QCOMPARE(kayitli::anytypeRengi(renkBasvurusu(4, TUR_VURGU)), u"orange"_s);
        QStringList yuvalar;
        for (int y = 0; y < 6; ++y)
            yuvalar << kayitli::anytypeRengi(renkBasvurusu(y, TUR_VURGU));
        QCOMPARE(yuvalar, (QStringList{u"yellow"_s, u"red"_s, u"lime"_s, u"ice"_s, u"orange"_s, u"grey"_s}));
        QCOMPARE(kayitli::anytypeRengi(u"#FF0000"_s), u"red"_s);
        QCOMPARE(kayitli::anytypeRengi(u"#0000FF"_s), u"blue"_s);
    }

    void test_vurgu_anlam_sozcugun_ortasinda()
    {
        Kurucu k;
        const QList<Parca> ps = {k.parca(u"bir "_s), k.parca(u"Kur’ân"_s, ParcaTuru::Metin, false, false, u"Kuran"_s)};
        QStringList sorulan;
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [&](const QString& anahtar) {
            sorulan << anahtar;
            return u"id1"_s;
        };
        ayar.vurgular << VurguAraligi{int(u"bir Kur"_s.size()), 100, u"#D6C58D"_s, false};   // sözcüğün ortasından
        const QJsonArray a = kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, ps)), ayar, 0);
        QCOMPARE(sorulan, (QStringList{u"kuran"_s}));   // tüm sözcük, tek arama
        QCOMPARE(metni(a), u"bir [Kur<font background=\"yellow\">’ân</font>](anytype://object?objectId=id1)"_s);
        // Vurgu sözcüğü içeriden başlatıp bitirirse iki dilim de aynı bağlantıyı paylaşır.
        CeviriAyari ayar2 = ayar;
        ayar2.vurgular = {VurguAraligi{6, 8, u"#9DAFC1"_s, true}};
        QCOMPARE(metni(kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, ps)), ayar2, 0)),
                 u"bir [Ku<font background=\"ice\"><u>r’</u></font>ân](anytype://object?objectId=id1)"_s);
    }

    void test_bitisik_dilimler()
    {
        Kurucu k;
        // Aynı biçimli bitişik parçalar tek işarette birleşir.
        QCOMPARE(metni(kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, {k.parca(u"a"_s, ParcaTuru::Metin, true),
                                                                          k.parca(u"b"_s, ParcaTuru::Metin, true)})), {}, 0)),
                 u"**ab**"_s);
        // Kalın sonra eğik, aralarında boşluk yok: SPEC §8.3 adım 5 kanonik biçimi `**a***b*`.
        Kurucu k2;
        QCOMPARE(metni(kayitli::cevir(tekBlok(k2, blok(BlokTuru::Paragraf, {k2.parca(u"a"_s, ParcaTuru::Metin, true),
                                                                           k2.parca(u"b"_s, ParcaTuru::Metin, false, true)})), {}, 0)),
                 u"**a***b*"_s);
        // Ortak işaret açık kalır: kalın, kalın+eğik, kalın.
        Kurucu k3;
        QCOMPARE(metni(kayitli::cevir(tekBlok(k3, blok(BlokTuru::Paragraf,
                                                      {k3.parca(u"a"_s, ParcaTuru::Metin, true),
                                                       k3.parca(u"b"_s, ParcaTuru::Metin, true, true),
                                                       k3.parca(u"c"_s, ParcaTuru::Metin, true)})), {}, 0)),
                 u"**a*b*c**"_s);
    }

    void test_dipnot_satir_sonu_ve_sayfa_numarasiz()
    {
        Kurucu k;
        Sayfa s;
        s.no = 0;   // yükleyicinin "yok" için verdiği değer
        s.bloklar << blok(BlokTuru::Paragraf, {k.parca(u"gövde"_s)});
        s.dipnotlar << blok(BlokTuru::Dipnot, {k.parca(u"bir"_s), k.parca(u"\n"_s, ParcaTuru::SatirSonu), k.parca(u"iki"_s)});
        const QJsonArray a = kayitli::cevir(bolumOlustur(k, {s}), {}, 0);
        QCOMPARE(a.size(), 2);   // "— 0 —" yok
        QCOMPARE(metni(a, 1), u"<font color=\"grey\">¹ bir</font>\n<font color=\"grey\">iki</font>"_s);
    }

    void test_kesim_birlestirici_isaretten_once_olmaz()
    {
        Kurucu k;
        const QString kelime = u"بَسْم"_s;   // ب + fetha + س + sükun + م
        const Parca p = k.parca(kelime);
        CeviriAyari ayar;
        ayar.vurgular << VurguAraligi{1, 3, u"#D6C58D"_s, false};   // ب ile fethanın arasından, س ile sükunun arasına
        const QString t = metni(kayitli::cevir(tekBlok(k, blok(BlokTuru::Paragraf, {p})), ayar, 0));
        QCOMPARE(duzMetin(t), kelime);
        QVERIFY2(!t.contains(QRegularExpression(u"(<font[^>]*>|</font>)\\p{Mn}"_s)), qPrintable(t));
        // Vekil çift (astral harf) bölünmez.
        Kurucu k2;
        const QString astral = u"a\U0001D400b"_s;
        CeviriAyari ayar2;
        ayar2.vurgular << VurguAraligi{2, 3, u"#D6C58D"_s, false};
        const QString t2 = metni(kayitli::cevir(tekBlok(k2, blok(BlokTuru::Paragraf, {k2.parca(astral)})), ayar2, 0));
        QCOMPARE(duzMetin(t2), astral);
        QCOMPARE(t2, astral);   // kesim vekil çiftin içine düşüyordu: ileri itilip boş kalır, işaret yazılmaz
    }

    void test_sozler_birinci_soz_ceviri()
    {
        const auto kitap = kulliyat().kitap(u"herkul:risale:sozler"_s);
        QVERIFY(kitap);
        const Bolum b = kulliyat().bolum(*kitap, 0);
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [](const QString& anahtar) { return u"obj-"_s + anahtar; };
        const QJsonArray a = kayitli::cevir(b, ayar, 1);
        QVERIFY(a.size() > 0);
        for (int i = 0; i < a.size(); ++i) {
            QString t = metni(a, i);
            QVERIFY(!t.trimmed().isEmpty());
            QVERIFY(ilk(a, i).value(u"indent"_s).toInt() == 1);
            // Kaçışsız `[` yalnız bağlantı sözdiziminde olabilir: bağlantıları atınca kalmamalı.
            t.remove(QRegularExpression(u"(?<!\\\\)\\[((?:\\\\.|[^\\]\\\\])*)\\]\\(anytype://object\\?objectId=[^)]*\\)"_s));
            QVERIFY2(!kacissizKose(t), qPrintable(t.left(200)));
            etiketleriSina(metni(a, i));
        }
        // Bütün akış: yalnız bilinen dönüşümlerle (üst simge, ayraç, dipnot önekleri, boşluk) modelle aynı.
        QCOMPARE(bosluksuz(cikisAkisi(a)), bosluksuz(beklenenAkis(b)));
    }

    // Görev 9 (O14): InDesign/Word işaretleri artık dipnot işaretidir; Anytype'a gövdedeki üst simge olarak gider
    // (önceden düz rakam). Bu kitapların sayfaları bir kez yeniden yazılır; metin akışı yalnız bu dönüşümle değişir.
    void test_pirlanta_yeni_bicimli_isaret_ust_simge()
    {
        for (const auto& [kimlik, sira, once, isaret] :
             {std::tuple{u"herkul:pirlanta:kirik_testi_13_mefkure_yolculugu-169"_s, 0, u"vekildir.”"_s, u"²"_s},
              std::tuple{u"herkul:pirlanta:prizma9-kendi-ruhumuzu-ararken-155"_s, 2, u"haşrolursunuz.”"_s, u"¹"_s}}) {
            const auto kitap = kulliyat().kitap(kimlik);
            QVERIFY(kitap);
            const Bolum b = kulliyat().bolum(*kitap, sira);
            const QJsonArray a = kayitli::cevir(b, {}, 1);
            bool bulundu = false;
            for (int i = 0; i < a.size() && !bulundu; ++i) {
                const QString t = duzMetin(metni(a, i));   // biçim işaretleri (eğik *, renk) atılmış
                const qsizetype yer = t.indexOf(once);
                if (yer < 0)
                    continue;
                bulundu = true;
                const QString ardi = t.mid(yer + once.size(), 40);
                QVERIFY2(ardi.startsWith(isaret), qPrintable(ardi));
            }
            QVERIFY2(bulundu, qPrintable(kimlik));
            QCOMPARE(bosluksuz(cikisAkisi(a)), bosluksuz(beklenenAkis(b)));
        }
    }

    void test_sozler_sentetik_vurgularla()
    {
        const auto kitap = kulliyat().kitap(u"herkul:risale:sozler"_s);
        QVERIFY(kitap);
        const Bolum b = kulliyat().bolum(*kitap, 0);
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [](const QString& anahtar) { return u"obj-"_s + anahtar; };
        const QStringList renkler = VARSAYILAN_PALET;
        const int n = int(b.metin.size());
        for (int i = 0, bas = 3; bas < n; ++i, bas += 331) {
            const int uzun = 5 + (i % 9) * 23;
            ayar.vurgular << VurguAraligi{bas, std::min(n, bas + uzun), renkler[i % renkler.size()], i % 3 == 0};
            ayar.vurgular << VurguAraligi{bas + 7 + i % 5, std::min(n, bas + 7 + i % 5 + uzun / 2 + 1), QString(), true};   // örtüşen
            ayar.vurgular << VurguAraligi{bas + 1, bas + 2, renkler[(i + 2) % renkler.size()], false};   // tek harf
        }
        const QJsonArray a = kayitli::cevir(b, ayar, 1);
        QVERIFY(a.size() > 0);
        int vurgulu = 0;
        for (int i = 0; i < a.size(); ++i) {
            const QString t = metni(a, i);
            etiketleriSina(t);
            vurgulu += t.contains(u"<font background"_s) || t.contains(u"<u>"_s);
            QVERIFY2(!t.contains(QRegularExpression(u"(<font[^>]*>|<u>|</font>|</u>)\\p{Mn}"_s)), qPrintable(t.left(300)));
        }
        QVERIFY(vurgulu > 10);
        QCOMPARE(bosluksuz(cikisAkisi(a)), bosluksuz(beklenenAkis(b)));
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiCevirici() { return new TstAnytypeCevirici; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(TstAnytypeCevirici)
#endif
#include "tst_anytype_cevirici.moc"
