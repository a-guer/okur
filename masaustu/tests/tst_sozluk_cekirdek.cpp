// Sözlük çekirdeği (Task 1): sunucu JSON'u, bakış bağlamı, TDV HTML'i, kelime dokunuşu. Android
// SozlukJsonTest, BaglamTest, TdvHtmlTest, KelimeDeseniTest karşılıkları; fikstürler Android'inkiler
// (app/src/test/resources/sozluk, kopyalanmaz).

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QVariant>
#include <QtTest>

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/kulliyat/MetinKurucu.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukModelleri.h"
#include "cekirdek/sozluk/SozlukYazici.h"
#include "cekirdek/sozluk/TdvHtml.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

QByteArray oku(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return f.readAll();
}

using Aralik = std::optional<std::pair<int, int>>;

Aralik aralik(int bas, int son)
{
    return std::pair{bas, son};
}

// Bloklar sırayla bölüm metnine yazılır; aralarına "\n\n" (blok dışı) girer.
Bolum bolumYap(const QStringList& bloklar)
{
    MetinKurucu m;
    QList<Blok> liste;
    for (const QString& metin : bloklar) {
        if (!liste.isEmpty())
            m.atla(QStringLiteral("\n\n"));
        Blok b;
        b.parcalar << m.parca(metin);
        liste << b;
    }
    return Bolum{0, QStringLiteral("Deneme"), {Sayfa{1, liste, {}}}, m.metin()};
}

} // namespace

class SozlukCekirdekSinamasi : public QObject {
    Q_OBJECT

private slots:
    // --- JSON (SozlukJsonTest) ---

    void bak_ihlas()
    {
        const BakSonucu r = sozluk_json::bak(oku(QStringLiteral("bak-ihlas")));
        QCOMPARE(r.kelime, QStringLiteral("ihlâs"));
        QVERIFY(!r.ifade);
        QCOMPARE(r.yontem, QStringLiteral("kural"));
        QVERIFY(r.tdv);
        QCOMPARE(r.tdv->id, QStringLiteral("ihlas"));
        QCOMPARE(r.tdv->baslik, QStringLiteral("İHLÂS"));
        QCOMPARE(r.tdv->url, QStringLiteral("https://islamansiklopedisi.org.tr/ihlas"));
        QVERIFY(r.tdv->emin);
        QCOMPARE(r.tdv->tur, TdvTur::Dogrudan);
        QVERIFY(r.kubbealti);
        QCOMPARE(r.kubbealti->id, QStringLiteral("694355"));
        QCOMPARE(r.kubbealti->gramer, std::optional<QString>(QStringLiteral("i.")));
        QVERIFY(!r.kubbealti->giris);
        QVERIFY(r.kubbealti->emin);
        QCOMPARE(r.kubbealti->anlamlar.size(), 4);
        QCOMPARE(r.kubbealti->anlamlar[0].sira, 1);
        QCOMPARE(r.kubbealti->anlamlar[2].sira, 3);
        QVERIFY(r.kubbealti->anlamlar[0].metin.startsWith(QStringLiteral("Riyâsız")));
    }

    void bak_ilgili_tur_ve_bos_tanim()
    {
        const BakSonucu r = sozluk_json::bak(oku(QStringLiteral("bak-ilgili")));
        QVERIFY(r.tdv);
        QCOMPARE(r.tdv->tur, TdvTur::Ilgili);
        QCOMPARE(r.tdv->tanim, QString());
        QVERIFY(!r.tdv->ozet.isEmpty());
    }

    void bak_bos_null_alanlar()
    {
        const BakSonucu r = sozluk_json::bak(oku(QStringLiteral("bak-bos")));
        QCOMPARE(r.kelime, QStringLiteral("qxzv"));
        QVERIFY(!r.tdv);
        QVERIFY(!r.kubbealti);
    }

    // Üstteki mananın altındaki kelimeler (`kelime_maddeleri`): sırasıyla; bozuk öğe yalnız kendisi atlanır.
    void bak_kelime_maddeleri()
    {
        const auto tdv = [](const QByteArray& id) {
            return QByteArray(R"({"id":"ID","baslik":"A","tanim":"t","ozet":"o","url":"u","emin":true,"tur":"dogrudan"})").replace("ID", id);
        };
        const auto kub = [](const QByteArray& id) {
            return QByteArray(R"({"id":"ID","baslik":"A","anlamlar":[{"sira":1,"metin":" Mânâ:  olduğu gibi "}],"emin":false})").replace("ID", id);
        };
        const auto oge = [](const QByteArray& soz, const QByteArray& t, const QByteArray& k) {
            return QByteArray(R"({"soz":"SOZ","tdv":TDV,"kubbealti":KUB})").replace("SOZ", soz).replace("TDV", t).replace("KUB", k);
        };
        const auto oku = [&](const QByteArray& alan) {
            const BakSonucu r = sozluk_json::bak(QByteArray(R"({"kelime":"Hz","ifade":"Hz. Ali","kubbealti":null,"tdv":TDV ALAN})").replace("TDV", tdv("ali")).replace("ALAN", alan));
            if (!r.tdv || r.tdv->id != QStringLiteral("ali"))
                qFatal("üstteki mana yitti: %s", alan.constData());
            return r.kelimeMaddeleri;
        };
        const auto liste = [&](const QByteArray& ogeler) { return oku(QByteArray(R"(,"kelime_maddeleri":[OGE])").replace("OGE", ogeler)); };
        QList<KelimeMaddesi> l = liste(oge("Hz.", tdv("hazret"), kub("2")));
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].soz, QStringLiteral("Hz."));
        QVERIFY(l[0].tdv && l[0].kubbealti);
        QCOMPARE(l[0].tdv->id, QStringLiteral("hazret"));
        QCOMPARE(l[0].tdv->tur, TdvTur::Dogrudan);
        QCOMPARE(l[0].kubbealti->anlamlar.first().metin, QStringLiteral(" Mânâ:  olduğu gibi "));
        QVERIFY(!l[0].kubbealti->emin);
        l = liste(oge("a", "null", kub("1")) + "," + oge("b", tdv("t2"), "null") + "," + oge("c", "null", kub("3")) + "," + oge("d", "null", kub("4")));
        QCOMPARE(l.size(), 4);
        QCOMPARE(l[0].soz + l[1].soz + l[2].soz + l[3].soz, QStringLiteral("abcd"));
        QVERIFY(!l[0].tdv && l[1].tdv && !l[1].kubbealti && l[3].kubbealti);
        for (const QByteArray alan : {"", R"(,"kelime_maddeleri":null)", R"(,"kelime_maddeleri":[])", R"(,"kelime_maddeleri":{})",
                                      R"(,"kelime_maddeleri":"metin")", R"(,"kelime_maddeleri":3)"})
            QVERIFY2(oku(alan).isEmpty(), alan.constData());
        const QByteArrayList bozuk{"null", "7", R"("x")", "[]", "{}", R"({"yeni":1})", oge("bos", "null", "null"), oge("", "null", kub("1")),
                                   oge(" ", "null", kub("1")), QByteArray(R"({"tdv":TDV})").replace("TDV", tdv("t")), oge("metin", R"("x")", "[1]"),
                                   oge("kimliksiz", "{}", R"({"id":"","baslik":"B"})")};
        for (const QByteArray& b : bozuk)
            QVERIFY2(liste(b).isEmpty(), b.constData());
        l = liste((bozuk + QByteArrayList{oge("sağlam", "{}", kub("5"))} + bozuk).join(','));
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].soz, QStringLiteral("sağlam"));
        QVERIFY(!l[0].tdv && l[0].kubbealti);   // bir sözlüğün bozuk maddesi öbürünü götürmez
    }

    // Cümleye uyan anlamın numarası; liste sözlükteki sırada kalır (Anytype sayfasına giden de). Tanınmayan değer yok sayılır.
    void bak_uyan_anlam_sirasi()
    {
        for (const auto& [alan, beklenen] : {std::pair<QByteArray, int>{"", 0}, {R"(,"anlam_sira":2)", 2}, {R"(,"anlam_sira":null)", 0},
                                             {R"(,"anlam_sira":0)", 0}, {R"(,"anlam_sira":-1)", 0}, {R"(,"anlam_sira":[2])", 0}}) {
            const QByteArray k = QByteArray(R"({"id":"5","baslik":"K","anlamlar":[{"sira":1,"metin":"bir"},{"sira":2,"metin":"iki"}],"emin":true ALAN})").replace("ALAN", alan);
            const BakSonucu s = sozluk_json::bak(QByteArray(R"({"kelime":"a","tdv":null,"kubbealti":KUB,"kelime_maddeleri":[{"soz":"b","tdv":null,"kubbealti":KUB}]})").replace("KUB", k));
            QCOMPARE(s.kelimeMaddeleri.size(), 1);
            for (const KubbealtiOzet& o : {*s.kubbealti, *s.kelimeMaddeleri.first().kubbealti}) {
                QVERIFY2(o.anlamSira.value_or(0) == beklenen, alan.constData());
                QCOMPARE(o.anlamlar.at(0).sira, 1);
                QCOMPARE(o.anlamlar.at(1).sira, 2);
            }
        }
    }

    // Kendi tanımı olan TDV başlığının ayrıntısının yazıldığı madde; eksik ya da bozuksa yoktur.
    void tdv_yonlendirdigi_madde()
    {
        for (const auto& [alan, beklenen] : {std::pair<QByteArray, QString>{R"(,"yonlendirdigi":{"id":"el-hidaye","baslik":"el-HİDÂYE"})", u"el-hidaye|el-HİDÂYE"_s},
                                             {"", {}}, {R"(,"yonlendirdigi":null)", {}}, {R"(,"yonlendirdigi":"x")", {}}, {R"(,"yonlendirdigi":[1])", {}},
                                             {R"(,"yonlendirdigi":{})", {}}, {R"(,"yonlendirdigi":{"id":"","baslik":"B"})", {}},
                                             {R"(,"yonlendirdigi":{"id":"b","baslik":" "})", {}}}) {
            const QByteArray t = QByteArray(R"({"id":"fethul-kadir","baslik":"FETHU’l-KADÎR","ozet":"t","tur":"dogrudan" ALAN})").replace("ALAN", alan);
            const BakSonucu s = sozluk_json::bak(QByteArray(R"({"kelime":"a","tdv":TDV,"kelime_maddeleri":[{"soz":"b","tdv":TDV}]})").replace("TDV", t));
            const IfadeSonucu i = sozluk_json::ifade(QByteArray(R"({"durum":"madde","tdv":TDV})").replace("TDV", t));
            QCOMPARE(s.kelimeMaddeleri.size(), 1);
            QVERIFY(s.tdv && i.madde.baskaTdv.has_value() + i.madde.tdv.has_value() == 1);
            for (const TdvOzet& o : {*s.tdv, *s.kelimeMaddeleri.first().tdv, *i.madde.tdv}) {
                QCOMPARE(o.id, u"fethul-kadir"_s);
                QVERIFY2((o.yonlendirdigi ? o.yonlendirdigi->id + u'|' + o.yonlendirdigi->baslik : QString()) == beklenen, alan.constData());
            }
        }
    }

    void bilinmeyen_tur_ilgili_olur()
    {
        const QByteArray s = R"({"kelime":"a","ifade":null,"yontem":"x","tdv":{"id":"a","baslik":"A","tanim":"t","ozet":"o","url":"u","emin":false,"tur":"x"},"kubbealti":null})";
        const BakSonucu r = sozluk_json::bak(s);
        QVERIFY(r.tdv);
        QCOMPARE(r.tdv->tur, TdvTur::Ilgili);
        QVERIFY(!r.tdv->emin);
    }

    void eksik_alanlar_varsayilan()
    {
        // org.json'daki gibi: eksik alan null sayılır; nesne olmayan "tdv" yok sayılır.
        const BakSonucu r = sozluk_json::bak(R"({"kelime":"a","tdv":"metin","kubbealti":{"id":7}})");
        QCOMPARE(r.yontem, QString());
        QVERIFY(!r.ifade);
        QVERIFY(!r.tdv);
        QVERIFY(r.kubbealti);
        QCOMPARE(r.kubbealti->id, QStringLiteral("7"));
        QVERIFY(r.kubbealti->anlamlar.isEmpty());
        QVERIFY(!r.kubbealti->emin);
    }

    void tdv_madde()
    {
        const TdvMadde m = sozluk_json::tdvMadde(oku(QStringLiteral("tdv-ihlas")));
        QCOMPARE(m.slug, QStringLiteral("ihlas"));
        QCOMPARE(m.baslik, QStringLiteral("İHLÂS"));
        QCOMPARE(m.arapca, std::optional<QString>(QStringLiteral("الإخلاص")));
        QVERIFY(m.url.startsWith(QStringLiteral("https://")));
        QVERIFY(!m.bolumler.isEmpty());
        QVERIFY(!m.bolumler[0].baslik);
        QCOMPARE(m.bolumler[0].muellifler, QStringList{QStringLiteral("ÖRNEK MÜELLİF")});
        QVERIFY(!m.bolumler[0].govdeHtml.trimmed().isEmpty());
        QVERIFY(m.bolumler[0].bibliyografyaHtml);
        QVERIFY(m.bolumler[0].kunye && m.bolumler[0].kunye->startsWith(QStringLiteral("Bu madde")));
    }

    void kubbealti_madde()
    {
        const KubbealtiMadde m = sozluk_json::kubbealtiMadde(oku(QStringLiteral("kubbealti-694355")));
        QCOMPARE(m.id, QStringLiteral("694355"));
        QCOMPARE(m.baslik, QStringLiteral("İHLÂS"));
        QVERIFY(!m.telaffuz);
        QVERIFY(m.koken && m.koken->startsWith(QStringLiteral("Ar.")));
        QCOMPARE(m.gramer, std::optional<QString>(QStringLiteral("i.")));
        QCOMPARE(m.anlamlar.size(), 4);
        QCOMPARE(m.anlamlar[3].sira, 4);
    }

    void kokler()
    {
        const QList<KokMaddesi> acik = sozluk_json::kokler(oku(u"kok-acik"_s));
        QCOMPARE(acik.size(), 1);
        QCOMPARE(acik.first().id, u"102"_s);
        QCOMPARE(acik.first().baslik, u"ŞEFKAT"_s);
        QCOMPARE(acik.first().gramer, std::optional(u"i."_s));
        QVERIFY(acik.first().arapca && !acik.first().giris);
        QCOMPARE(acik.first().anlamlar.size(), 4);
        QCOMPARE(acik.first().anlamlar.at(1).sira, 2);
        QVERIFY(acik.first().acik);
        const QList<KokMaddesi> zincir = sozluk_json::kokler(oku(u"kok-zincir"_s));
        QCOMPARE(zincir.size(), 2);
        QCOMPARE(zincir.first().baslik, u"GÖZLÜK"_s);   // yakın önce
        QVERIFY(zincir.first().giris && zincir.last().acik);
        QVERIFY(!sozluk_json::kokler(oku(u"kok-kapali"_s)).first().acik);
        QVERIFY(sozluk_json::kokler(oku(u"kok-bos"_s)).isEmpty());
        // Bozuk öğe atlanır, ötekiler durur; "acik" yoksa kapalı sayılır.
        const auto bozuk = sozluk_json::kokler(R"({"kokler":[7,{"id":"1"},{"baslik":"A"},{"id":"2","baslik":"B"}]})");
        QCOMPARE(bozuk.size(), 1);
        QCOMPARE(bozuk.first().id, u"2"_s);
        QVERIFY(!bozuk.first().acik);
        QVERIFY(sozluk_json::kokler("{}").isEmpty());
        QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::kokler("[]"));
    }

    void tamsayi_aralik_disi()
    {
        // org.json optInt gibi kesilir; int aralığının dışı kırpılır, NaN varsayılan (0) olur (tanımsız davranış yok).
        const KubbealtiMadde m = sozluk_json::kubbealtiMadde(
            R"({"id":"1","baslik":"A","anlamlar":[{"sira":1e20},{"sira":-1e20},{"sira":"1e20"},{"sira":"nan"},)"
            R"({"sira":2.9},{"sira":"-7"}]})");
        QList<int> siralar;
        for (const KubbealtiAnlam& a : m.anlamlar)
            siralar << a.sira;
        QCOMPARE(siralar, (QList<int>{std::numeric_limits<int>::max(), std::numeric_limits<int>::min(),
                                      std::numeric_limits<int>::max(), 0, 2, -7}));
    }

    void muellifler_deger_metne()
    {
        // JSONArray.optString(i): null → "", mantıksal → "true"/"false", sayı → metni, iç içe → JSON metni.
        const TdvMadde m = sozluk_json::tdvMadde(
            R"({"slug":"a","bolumler":[{"muellifler":["A",null,true,false,3,1.5,[1]]}]})");
        QCOMPARE(m.bolumler.size(), 1);
        QCOMPARE(m.bolumler[0].muellifler,
                 (QStringList{QStringLiteral("A"), QString(), QStringLiteral("true"), QStringLiteral("false"),
                              QStringLiteral("3"), QStringLiteral("1.5"), QStringLiteral("[1]")}));
    }

    void nesne_olmayan_json_firlatir()
    {
        for (const QByteArray& s : {QByteArray("[]"), QByteArray("<html>"), QByteArray(""), QByteArray("{\"a\":")}) {
            QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::bak(s));
            QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::tdvMadde(s));
            QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::kubbealtiMadde(s));
            QVERIFY(!sozluk_json::nesneMi(s));
        }
        QVERIFY(sozluk_json::nesneMi("{}"));
        QVERIFY(sozluk_json::nesneMi(oku(QStringLiteral("bak-ihlas"))));
    }

    // --- Bağlam (BaglamTest) ---

    void baglam_ortada()
    {
        const QString cumle = QStringLiteral("Allah'a bu işte ihlâs ile çalışmak gerekir");
        const BakIstegi beklenen{QStringLiteral("ihlâs"), QStringLiteral("bu işte "), QStringLiteral(" ile çal"),
                                 QStringLiteral("Allah'a bu işte "), QStringLiteral(" ile çalışmak gerekir")};
        QCOMPARE(bakIstegi(cumle, 16, QStringLiteral("ihlâs")), beklenen);
    }

    void baglam_blok_basinda()
    {
        QCOMPARE(bakIstegi(QStringLiteral("ihlâs ile"), 0, QStringLiteral("ihlâs")).sol, QString());
    }

    void baglam_kisa_sag()
    {
        QCOMPARE(bakIstegi(QStringLiteral("şu ihlâs ile"), 3, QStringLiteral("ihlâs")).sag, QStringLiteral(" ile"));
    }

    void baglam_tireli_kelime()
    {
        QCOMPARE(bakIstegi(QStringLiteral("ve insan-ı kâmil"), 11, QStringLiteral("kâmil")).sol, QStringLiteral("insan-ı "));
    }

    void baglam_cok_baytli()
    {
        QCOMPARE(bakIstegi(QStringLiteral("âââââââââââ ı"), 12, QStringLiteral("ı")).sol.size(), 8);
    }

    void baglam_genis_sinir()
    {
        const QString metin = QString(100, u'x') + QStringLiteral(" söz ") + QString(100, u'y');
        const BakIstegi r = bakIstegi(metin, 101, QStringLiteral("söz"));
        QCOMPARE(r.genisSol.size(), 40);
        QCOMPARE(r.genisSag.size(), 40);
        QCOMPARE(r.sol.size(), 8);
        QCOMPARE(r.sag.size(), 8);
    }

    void baglam_sinir_disi_konum_kirpilir()
    {
        QCOMPARE(bakIstegi(QStringLiteral("kısa"), 99, QStringLiteral("x")).sag, QString());
        const BakIstegi r = bakIstegi(QStringLiteral("kısa"), -5, QStringLiteral("kı"));
        QCOMPARE(r.sol, QString());
        QCOMPARE(r.sag, QStringLiteral("sa"));
    }

    void birinci_soz_iki_kelime_ayri_anahtar()
    {
        const BakIstegi a{QStringLiteral("Birinci"), QStringLiteral("Söz"), QString(), {}, {}};
        const BakIstegi b{QStringLiteral("Birinci"), QString(), QStringLiteral("Söz"), {}, {}};
        QVERIFY(bakAnahtari(a) != bakAnahtari(b));
        QCOMPARE(bakAnahtari(a), QStringLiteral("bak2|söz|birinci|||"));
        QCOMPARE(bakAnahtari(b), QStringLiteral("bak2||birinci|söz||"));
    }

    void bak_anahtari_guclu_katlama()
    {
        // gucluAnahtar: I → ı, şapka kalır, noktalama boşluk olur, kenarlar kırpılır.
        const BakIstegi r{QStringLiteral("İHLÂS"), QStringLiteral("bu işte "), QStringLiteral(", Ile"), {}, {}};
        QCOMPARE(bakAnahtari(r), QStringLiteral("bak2|bu işte|ihlâs|ıle||"));
    }

    // Sunucu 40'ar harfe göre seçer: yakın çevresi aynı, devamı başka iki kişi ayrı kayıttır.
    void bak_anahtari_genis_cevre()
    {
        const auto istek = [](const QString& metin) { return bakIstegi(metin, int(metin.indexOf(u"Abdullah")), QStringLiteral("Abdullah")); };
        const BakIstegi a = istek(QStringLiteral("Dün Hazreti Abdullah b. Ebû Bekir geldi")), b = istek(QStringLiteral("Dün Hazreti Abdullah b. Ebû Evfâ geldi"));
        QCOMPARE(a.sag, b.sag);
        QCOMPARE(bakAnahtari(a), QStringLiteral("bak2|hazreti|abdullah|b ebû|dün hazreti|b ebû bekir geldi"));
        QVERIFY(bakAnahtari(a) != bakAnahtari(b));
        QCOMPARE(bakAnahtari(a), bakAnahtari(istek(QStringLiteral("Dün, Hazreti Abdullah b. Ebû Bekir geldi."))));
    }

    // --- TDV HTML (TdvHtmlTest) ---

    void paragraflara_boler()
    {
        QCOMPARE(tdvParagraflari(QStringLiteral("<p>bir</p>\n<p class=\"x\">iki</p><P>üç</P>")),
                 (QStringList{QStringLiteral("bir"), QStringLiteral("iki"), QStringLiteral("üç")}));
    }

    void kalin_korunur()
    {
        QCOMPARE(tdvParagraflari(QStringLiteral("<p>kökü <b>hulûs</b> olan <i>ihlâs</i><sup>1</sup></p>")),
                 QStringList{QStringLiteral("kökü <b>hulûs</b> olan <i>ihlâs</i><sup>1</sup>")});
    }

    void bos_paragraf_atilir()
    {
        QCOMPARE(tdvParagraflari(QStringLiteral("<p> </p><p>dolu</p><p>&nbsp;</p><p><br></p><h3>başlık</h3>"
                                                "<ul><li>madde</li><li> </li></ul><pre>pre</pre>")),
                 (QStringList{QStringLiteral("dolu"), QStringLiteral("başlık"), QStringLiteral("madde"),
                              QStringLiteral("<pre>pre</pre>")}));
    }

    void buyuk_madde_hizli_bolunur()
    {
        const QString paragraf = QStringLiteral(
            "<p>Sözlükte “arınmak” mânasındaki <b>hulûs</b> kökünden <i>ihlâs</i> türetilmiştir.<sup>3</sup></p>\n");
        QString html;
        while (html.size() < 200'000)
            html += paragraf;
        (void)tdvParagraflari(html);   // ısınma
        QElapsedTimer t;
        t.start();
        const QStringList sonuc = tdvParagraflari(html);
        const qint64 ms = t.elapsed();
        qInfo("200 KB madde %lld ms'de bölündü", ms);
        QCOMPARE(sonuc.size(), int(html.size() / paragraf.size() + (html.size() % paragraf.size() ? 1 : 0)));
        QVERIFY2(ms < 200, qPrintable(QStringLiteral("%1 ms").arg(ms)));
        // Güvenli HTML'e indirme de (sözlük iş parçacığında, bölmeden önce) doğrusal.
        t.restart();
        const QString guvenli = tdvGuvenliHtml(html);
        const qint64 guvenliMs = t.elapsed();
        qInfo("200 KB madde %lld ms'de güvenli HTML'e indirildi", guvenliMs);
        QCOMPARE(tdvParagraflari(guvenli), sonuc);
        QVERIFY2(guvenliMs < 200, qPrintable(QStringLiteral("%1 ms").arg(guvenliMs)));
    }

    void tdv_gorunumu_sirasi()
    {
        const TdvMadde m = sozluk_json::tdvMadde(oku(QStringLiteral("tdv-ihlas")));
        const TdvGorunumu g = tdvGorunumu(m);
        QCOMPARE(g.baslik, QStringLiteral("İHLÂS"));
        QCOMPARE(g.arapca, std::optional<QString>(QStringLiteral("الإخلاص")));
        QCOMPARE(g.url, m.url);
        QVERIFY(g.tam);
        QVERIFY(g.ogeler.size() > 4);
        QCOMPARE(g.ogeler[0].tur, TdvOgesi::Tur::Tanim);
        QCOMPARE(g.ogeler[0].metin, m.tanim.trimmed());
        QCOMPARE(g.ogeler[1].tur, TdvOgesi::Tur::Muellif);
        QCOMPARE(g.ogeler[1].metin, QStringLiteral("ÖRNEK MÜELLİF"));
        QCOMPARE(g.ogeler[2].tur, TdvOgesi::Tur::Paragraf);
        QVERIFY(g.ogeler[2].metin.contains(QStringLiteral("<b>hulûs</b>")));
        QVERIFY(g.ogeler[2].duz.contains(QStringLiteral("hulûs/halâs kökünden")));
        const auto bibBasligi = std::find_if(g.ogeler.cbegin(), g.ogeler.cend(), [](const TdvOgesi& o) {
            return o.tur == TdvOgesi::Tur::BibliyografyaBasligi;
        });
        QVERIFY(bibBasligi != g.ogeler.cend());
        QCOMPARE((bibBasligi + 1)->tur, TdvOgesi::Tur::Bibliyografya);
        QCOMPARE(g.ogeler.last().tur, TdvOgesi::Tur::Kunye);
        QVERIFY(g.ogeler.last().metin.startsWith(QStringLiteral("Bu madde")));
        static const QRegularExpression etiket(QStringLiteral("<[^>]*>"));
        for (const TdvOgesi& o : g.ogeler) {
            QVERIFY2(!o.duz.contains(etiket), qPrintable(o.duz.left(80)));
            QVERIFY2(!o.duz.contains(QStringLiteral("&nbsp;")) && !o.duz.contains(QStringLiteral("&amp;")),
                     qPrintable(o.duz.left(80)));
            QVERIFY(!o.duz.trimmed().isEmpty() || o.tur == TdvOgesi::Tur::BibliyografyaBasligi);
        }
    }

    // Uzak içerik hiç yüklenmez (onay: yalnız sözlük sunucusuna gidilir): TDV gövdesi sözlük iş parçacığında
    // b i em strong sup sub a br p'ye indirilir; a'da yalnız href kalır; img/style/script/iframe/link ve CSS url() gider.
    void tdv_govdesi_guvenli()
    {
        TdvMadde m;
        m.baslik = QStringLiteral("X");
        TdvBolum b;
        b.govdeHtml = QStringLiteral(
            "<p class=\"a\">bir <img src=\"http://x/a.png\" onerror=\"alert(1)\"><b onclick=\"y\" style=\"color:red\">kalın</b>"
            "<span style=\"background:url(http://x/b.png)\">iki</span></p>"
            "<p><a href=\"https://islamansiklopedisi.org.tr/x\" style=\"background-image:url('http://x/c')\" target=_blank>bağ</a>"
            " <i>eğik</i><sup>1</sup><br/>son</p>"
            "<style>p{background:url(http://x/d.png)}</style><script>document.write('<img src=http://x/e>')</script>"
            "<iframe src=\"http://x/f\">çerçeve</iframe><link rel=stylesheet href=\"http://x/g.css\">"
            "<table background=\"http://x/h.png\"><tr><td style=\"background:url(http://x/i)\">hücre</td></tr></table>"
            "<p><!-- <img src=http://x/j> -->yorum <IMG SRC=http://x/k>büyük <a href='javascript:alert(1)'>js</a>"
            " <font color=red face=\"x\">yazı</font> son <img src=\"http://x/l\"</p>"
            "<div><script>a<p>b</p>c</script>kalan</div>");
        b.bibliyografyaHtml =
            QStringLiteral("<p><em>Kaynak</em> <strong style=\"x\">kalın</strong><sub>2</sub><img src=http://x/m></p>");
        m.bolumler << b;
        const TdvGorunumu g = tdvGorunumu(m);
        QStringList metinler;
        for (const TdvOgesi& o : g.ogeler) {
            if (o.tur != TdvOgesi::Tur::Paragraf && o.tur != TdvOgesi::Tur::Bibliyografya)
                continue;
            metinler << o.metin;
            for (const QString& yasak : {u"http://x"_s, u"url("_s, u"style"_s, u"<img"_s, u"<IMG"_s, u"onerror"_s,
                                         u"onclick"_s, u"javascript"_s, u"<span"_s, u"<font"_s, u"class="_s})
                QVERIFY2(!o.metin.contains(yasak, Qt::CaseInsensitive), qPrintable(yasak + u" ← "_s + o.metin));
        }
        QCOMPARE(metinler, (QStringList{
                               u"bir <b>kalın</b>iki"_s,
                               u"<a href=\"https://islamansiklopedisi.org.tr/x\">bağ</a> <i>eğik</i><sup>1</sup><br>son"_s,
                               u"hücre"_s,
                               u"yorum büyük <a>js</a> yazı son"_s,
                               u"kalan"_s,
                               u"<em>Kaynak</em> <strong>kalın</strong><sub>2</sub>"_s,
                           }));
        QCOMPARE(g.ogeler.last().duz, u"Kaynak kalın2"_s);
        // Kapanmamış etiket metin olarak kaçırılır (Qt'nin ayrıştırıcısı onu etiket sanmasın).
        QCOMPARE(tdvGuvenliHtml(u"a <img src=\"http://x/n"_s), u"a &lt;img src=\"http://x/n"_s);
        QCOMPARE(tdvGuvenliHtml(u"<P>a</P><H3 id=x>b</H3><BR>"_s), u"<p>a</p><h3>b</h3><br>"_s);
    }

    // Sunucunun `ozet`i ile aynı kural (tdv_aday.py ozet, aday.py kisalt).
    void tdv_kisa_mana()
    {
        TdvMadde m;
        m.tanim = QStringLiteral(" Kısa tanım. ");
        TdvBolum bos, ilk, ikinci;
        bos.baslik = QStringLiteral("Başlık");
        ilk.baslik = QStringLiteral("Giriş");
        ilk.muellifler = {QStringLiteral("Yazar")};
        ilk.govdeHtml = QStringLiteral("<p>Bir <i>eğik</i>\n söz.</p><p>İkinci &amp; son.</p>");
        ikinci.govdeHtml = QStringLiteral("<p>Öbür bölüm.</p>");
        m.bolumler = {bos, ilk, ikinci};
        QCOMPARE(tdvGorunumu(m).kisa, QStringLiteral("Kısa tanım."));
        m.tanim = QStringLiteral("  ");
        QCOMPARE(tdvGorunumu(m).kisa, QStringLiteral("Bir eğik söz. İkinci & son."));
        // Uzun bölüm sözcük sınırından kesilir, sondaki virgül atılır.
        const QString kelime = QStringLiteral("abcdefghi, ");   // 11 harf: 21 kez = 231, 22. sözcük 240'ı aşar
        m.bolumler[1].govdeHtml = QStringLiteral("<p>") + kelime.repeated(40) + QStringLiteral("</p>");
        QCOMPARE(tdvGorunumu(m).kisa, kelime.repeated(21).chopped(2) + QStringLiteral("…"));
        m.bolumler.clear();
        QCOMPARE(tdvGorunumu(m).kisa, QString());
    }

    void tdv_gorunumu_bos_alanlar_atlanir()
    {
        TdvMadde m;
        m.baslik = QStringLiteral("X");
        m.arapca = QStringLiteral("  ");
        m.tanim = QStringLiteral("  ");
        TdvBolum b;
        b.baslik = QStringLiteral(" Bölüm ");
        b.govdeHtml = QStringLiteral("<p>a &amp; b</p>");
        b.bibliyografyaHtml = QStringLiteral("<p>&nbsp;</p>");
        b.kunye = QStringLiteral(" ");
        m.bolumler << b;
        const TdvGorunumu g = tdvGorunumu(m);
        QVERIFY(!g.arapca);
        QCOMPARE(g.ogeler.size(), 2);
        QCOMPARE(g.ogeler[0].tur, TdvOgesi::Tur::BolumBasligi);
        QCOMPARE(g.ogeler[0].metin, QStringLiteral("Bölüm"));
        QCOMPARE(g.ogeler[1].tur, TdvOgesi::Tur::Paragraf);
        QCOMPARE(g.ogeler[1].duz, QStringLiteral("a & b"));
    }

    // --- Kelime aralığı (KelimeDeseniTest) ---

    void kelime_araligi_tireli_tek_kelime()
    {
        QCOMPARE(kelimeAraligi(QStringLiteral("ve insan-ı kâmil"), 5), aralik(3, 10));
    }

    void kelime_araligi_sapkali()
    {
        QCOMPARE(kelimeAraligi(QStringLiteral("ve insan-ı kâmil"), 12), aralik(11, 16));
    }

    void kelime_araligi_boslukta_bos()
    {
        QCOMPARE(kelimeAraligi(QStringLiteral("ve insan-ı kâmil"), 2), Aralik());
    }

    void kelime_araligi_noktalamada_bos()
    {
        QCOMPARE(kelimeAraligi(QStringLiteral("ihlâs, ve"), 5), Aralik());
    }

    void kelime_araligi_kesme_isareti()
    {
        QCOMPARE(kelimeAraligi(QStringLiteral("Allah’ın rızâsı"), 2), aralik(0, 8));
    }

    // --- Kelime dokunuşu (HerkulPageView.tapAt) ---

    void heceli_kelime_tam_alinir()
    {
        // Görünen metindeki yumuşak tire ("tefek-kürün") yalnız dizgide; bölüm metninde kelime bütündür.
        const Bolum bolum = bolumYap({QStringLiteral("…zaman tefekkürün zamanıdır…")});
        const int bas = int(bolum.metin.indexOf(QStringLiteral("tefekkürün")));
        const auto d = kelimeDokunusu(bolum, {}, bas + 5);
        QVERIFY(d);
        QCOMPARE(d->kelime, QStringLiteral("tefekkürün"));
        QCOMPARE(d->bas, bas);
        QCOMPARE(d->son, bas + 10);
        QCOMPARE(d->baglam, QStringLiteral("…zaman tefekkürün zamanıdır…"));
        QCOMPARE(d->baglamOfseti, bas);
        QCOMPARE(d->anlam, QString());
    }

    void kaynak_yumusak_tireli_kelime()
    {
        // Külliyat kaynağında da yumuşak tire var ("Haz­reti"): sunucuya ve bağlama tiresiz gider,
        // bas/son bölüm metnindeki ham aralıktır.
        const QString ham = QStringLiteral("Efendimiz Haz­reti Muhammed");
        const Bolum bolum = bolumYap({ham});
        const int bas = int(bolum.metin.indexOf(QStringLiteral("Haz")));
        for (int i : {bas, bas + 3, bas + 4, bas + 7}) {
            const auto d = kelimeDokunusu(bolum, {}, i);
            QVERIFY2(d, qPrintable(QString::number(i)));
            QCOMPARE(d->kelime, QStringLiteral("Hazreti"));
            QCOMPARE(d->bas, bas);
            QCOMPARE(d->son, bas + 8);
            QCOMPARE(d->baglam, QStringLiteral("Efendimiz Hazreti Muhammed"));
            QCOMPARE(d->baglam.mid(d->baglamOfseti, d->kelime.size()), d->kelime);
        }
    }

    // Bölümün kelimeleri, her ofsette dokunuşun bulacağı kelimelerin aynısıdır (Okur Sunum bakışın yerini bununla bulur):
    // yumuşak tire bölmez, blok sınırı ve bitişik tablo hücreleri böler.
    void bolumun_kelimeleri_dokunusla_ayni()
    {
        Bolum bolum = bolumYap({QStringLiteral("Efendimiz Haz\u00ADreti Muhammed’in lisan-ı"), QStringLiteral("hâli, 12. yıl."),
                                QStringLiteral("birinciikinci")});
        auto tablo = std::make_shared<Tablo>();
        tablo->sutunSayisi = 2;
        Blok& son = bolum.sayfalar.last().bloklar.last();
        const int t = son.parcalar.first().bas;
        TabloHucresi h1, h2;
        Parca p1, p2;
        p1.bas = t;
        p1.metin = QStringLiteral("birinci");
        p2.bas = t + 7;
        p2.metin = QStringLiteral("ikinci");
        h1.parcalar = {p1};
        h2.sutun = 1;
        h2.parcalar = {p2};
        tablo->satirlar = {TabloSatiri{{h1, h2}}};
        son.parcalar.clear();
        son.tur = BlokTuru::Tablo;
        son.tablo = tablo;
        QList<std::pair<int, int>> beklenen;
        for (int i = 0; i < bolum.metin.size(); ++i)
            if (const auto d = kelimeDokunusu(bolum, {}, i); d && (beklenen.isEmpty() || beklenen.last().first != d->bas))
                beklenen.append({d->bas, d->son});
        QCOMPARE(beklenen.size(), 8);
        QCOMPARE(bolumKelimeleri(bolum), beklenen);
        QVERIFY(bolumKelimeleri(Bolum{}).isEmpty());
    }

    void kesmeli_ve_tireli_kelime()
    {
        const QString uzun = QString(80, u'a') + u' ';
        const QString ikinci = QStringLiteral("Allah’ın lisan-ı ") + uzun + QStringLiteral("son");
        const Bolum bolum = bolumYap({uzun + QStringLiteral("önceki blok"), ikinci, QStringLiteral("sonraki blok")});
        const int blokBasi = int(bolum.metin.indexOf(ikinci));
        const int blokSonu = blokBasi + int(ikinci.size());

        const auto allah = kelimeDokunusu(bolum, {}, blokBasi + 6);   // kesmeden sonra
        QVERIFY(allah);
        QCOMPARE(allah->kelime, QStringLiteral("Allah’ın"));
        QCOMPARE(allah->bas, blokBasi);
        QCOMPARE(allah->baglamOfseti, 0);   // blok başında kırpılır, önceki bloğa taşmaz

        const int lisan = blokBasi + int(ikinci.indexOf(QStringLiteral("lisan-ı")));
        const auto l = kelimeDokunusu(bolum, {}, lisan + 6);   // "ı", tireden sonra
        QVERIFY(l);
        QCOMPARE(l->kelime, QStringLiteral("lisan-ı"));
        QCOMPARE(l->bas, lisan);
        QCOMPARE(l->son, lisan + 7);

        for (const auto& d : {*allah, *l}) {
            QVERIFY(d.baglam.size() <= 60 + d.kelime.size() + 60);
            QCOMPARE(d.baglam.mid(d.baglamOfseti, d.kelime.size()), d.kelime);
            QVERIFY(ikinci.contains(d.baglam));
            QVERIFY(!d.baglam.contains(QStringLiteral("blok")));
        }
        QCOMPARE(l->baglam.left(l->baglamOfseti), ikinci.left(lisan - blokBasi));   // sol 60'tan kısa: blok başı
        QCOMPARE(l->baglam.size() - l->baglamOfseti - 7, 60);                       // sağ tam 60

        const auto son = kelimeDokunusu(bolum, {}, blokSonu - 1);
        QVERIFY(son);
        QCOMPARE(son->kelime, QStringLiteral("son"));
        QCOMPARE(son->baglamOfseti, 60);
        QVERIFY(son->baglam.endsWith(QStringLiteral("son")));   // blok sonunda kırpılır
    }

    void herkul_anlami_degen_aralik()
    {
        const Bolum bolum = bolumYap({QStringLiteral("Hem namına hareket eder")});
        const int bas = int(bolum.metin.indexOf(QStringLiteral("namına")));
        // Anlam kelimenin yalnız "nam" kısmını kapsar; dokunuş "ına" üstünde.
        const QList<EtkinAralik> etkinler{
            {bas + 3, bas + 6, EtkinAralik::Dipnot, QStringLiteral("dipnot")},
            {bas, bas + 3, EtkinAralik::Anlam, QStringLiteral("isim")},
        };
        const auto d = kelimeDokunusu(bolum, etkinler, bas + 4);
        QVERIFY(d);
        QCOMPARE(d->kelime, QStringLiteral("namına"));
        QCOMPARE(d->anlam, QStringLiteral("isim"));

        // Değmeyen anlam alınmaz.
        const QList<EtkinAralik> uzak{{0, 3, EtkinAralik::Anlam, QStringLiteral("hem")}};
        QCOMPARE(kelimeDokunusu(bolum, uzak, bas + 4)->anlam, QString());
    }

    void herkul_anlami_alttaki_once()
    {
        // Bir anlam ifadeyi ("Asâ-yı Mûsâ") kapsar, öteki yalnız kelimeye değer: parmağın altındaki kazanır.
        const Bolum bolum = bolumYap({QStringLiteral("o Asâ-yı Mûsâ gibi")});
        const int asa = int(bolum.metin.indexOf(QStringLiteral("Asâ")));
        const int musa = int(bolum.metin.indexOf(QStringLiteral("Mûsâ")));
        const QList<EtkinAralik> etkinler{
            {asa, asa + 3, EtkinAralik::Anlam, QStringLiteral("değnek")},
            {asa, musa + 4, EtkinAralik::Anlam, QStringLiteral("Hz. Mûsâ'nın asâsı")},
        };
        QCOMPARE(kelimeDokunusu(bolum, etkinler, musa + 1)->anlam, QStringLiteral("Hz. Mûsâ'nın asâsı"));
        QCOMPARE(kelimeDokunusu(bolum, etkinler, asa + 1)->anlam, QStringLiteral("değnek"));
    }

    void blok_disi_bos()
    {
        const Bolum bolum = bolumYap({QStringLiteral("birinci"), QStringLiteral("ikinci")});
        const int ara = int(bolum.metin.indexOf(u'\n'));
        QVERIFY(ara > 0);
        QVERIFY(!kelimeDokunusu(bolum, {}, ara));
        QVERIFY(!kelimeDokunusu(bolum, {}, ara + 1));
        QVERIFY(!kelimeDokunusu(bolum, {}, -1));
        QVERIFY(!kelimeDokunusu(bolum, {}, int(bolum.metin.size())));
        QVERIFY(kelimeDokunusu(bolum, {}, ara + 2));
    }

    void bosluk_ve_noktalama_bos()
    {
        const Bolum bolum = bolumYap({QStringLiteral("ihlâs, ve")});
        QVERIFY(!kelimeDokunusu(bolum, {}, 5));
        QVERIFY(!kelimeDokunusu(bolum, {}, 6));
        QCOMPARE(kelimeDokunusu(bolum, {}, 7)->kelime, QStringLiteral("ve"));
    }

    void dipnot_blogu_da_dokunulur()
    {
        MetinKurucu m;
        Blok govde, dipnot;
        govde.parcalar << m.parca(QStringLiteral("gövde"));
        m.atla(QStringLiteral("\n"));
        dipnot.parcalar << m.parca(QStringLiteral("dipnot metni"));
        const Bolum bolum{0, QStringLiteral("D"), {Sayfa{1, {govde}, {dipnot}}}, m.metin()};
        const auto d = kelimeDokunusu(bolum, {}, int(bolum.metin.indexOf(QStringLiteral("metni"))));
        QVERIFY(d);
        QCOMPARE(d->kelime, QStringLiteral("metni"));
        QCOMPARE(d->baglam, QStringLiteral("dipnot metni"));
    }

    // Eklenen kitabın tablosu: komşu hücrelerin metni bitişiktir ("Ad" + "Değer"); kelime ve bağlam hücrede kalır.
    void tablo_hucresinde_dokunulur()
    {
        MetinKurucu m;
        const auto hucre = [&](const QString& metin) {
            TabloHucresi h;
            if (!metin.isEmpty())
                h.parcalar << m.parca(metin);
            return h;
        };
        Blok once, tablo;
        once.parcalar << m.parca(QStringLiteral("önceki"));
        tablo.tur = BlokTuru::Tablo;
        tablo.tablo = std::make_shared<const Tablo>(
            Tablo{2, {TabloSatiri{{hucre(QStringLiteral("Ad")), hucre({})}},
                      TabloSatiri{{hucre(QStringLiteral("gün ışığı")), hucre(QStringLiteral("değer"))}}}});
        const Bolum bolum{0, QStringLiteral("D"), {Sayfa{{}, {once, tablo}, {}}}, m.metin()};
        QCOMPARE(bolum.metin, QStringLiteral("öncekiAdgün ışığıdeğer"));
        const auto dokun = [&](int ham) {
            const auto d = kelimeDokunusu(bolum, {}, ham);
            return d ? d->kelime + u'|' + d->baglam : QString();
        };
        QCOMPARE(dokun(5), QStringLiteral("önceki|önceki"));
        QCOMPARE(dokun(6), QStringLiteral("Ad|Ad"));
        QCOMPARE(dokun(8), QStringLiteral("gün|gün ışığı"));
        QCOMPARE(dokun(16), QStringLiteral("ışığı|gün ışığı"));
        QCOMPARE(dokun(17), QStringLiteral("değer|değer"));
    }

    // notKaydet'e zaman verilince (GUI'nin iyimser yazımının zamanı) olusturma/guncelleme o zamandır, yazıcının saati
    // değil: veri iş parçacığı yazımı geç işlese de iyimser ve kayıtlı not aynı sırada kalır (Görev 9, A2-17).
    void test_not_kaydet_verilen_zamanla()
    {
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"depo.sqlite"_s));
        QVERIFY(depo.ac());
        qint64 zaman = 5'000;
        Hlc hlc(u"a1b2c3d4e5f60718293a4b5c6d7e8f90"_s, [&zaman] { return zaman; });
        SozlukYazici yazici(depo, hlc, [&zaman] { return zaman; });
        const QString s = u"ihlas|694355"_s;
        QCOMPARE(yazici.bakisKaydet(sozluk_json::bak(oku(u"bak-ihlas"_s)), u"ihlâs"_s, std::nullopt, QString()),
                 std::optional<QString>(s));
        QVERIFY(yazici.notKaydet(u"n1"_s, s, u"ilk"_s, 4'200));
        SozcukNotu n = *SozcukNotu::belgeden(u"n1"_s, *depo.kayit(sozluk_ns::NOT, u"n1"_s)->doc, 0);
        QCOMPARE(n.olusturma, qint64(4'200));
        QCOMPARE(n.guncelleme, qint64(4'200));
        // Düzenleme: olusturma kalır, guncelleme verilen zaman; zamansız çağrı yazıcının saatini kullanır.
        QVERIFY(yazici.notKaydet(u"n1"_s, s, u"iki"_s, 4'700));
        n = *SozcukNotu::belgeden(u"n1"_s, *depo.kayit(sozluk_ns::NOT, u"n1"_s)->doc, 0);
        QCOMPARE(n.olusturma, qint64(4'200));
        QCOMPARE(n.guncelleme, qint64(4'700));
        QVERIFY(yazici.notKaydet(u"n1"_s, s, u"üç"_s));
        n = *SozcukNotu::belgeden(u"n1"_s, *depo.kayit(sozluk_ns::NOT, u"n1"_s)->doc, 0);
        QCOMPARE(n.guncelleme, qint64(5'000));
    }

    // A2-32 N2: notKaydet/notSil damga basmadan önce var olan kaydın HLC'sini gözler. Kaydı saati ileride bir yazıcı (Anytype
    // iş parçacığının hlc.son'dan kurduğu Hlc, başka cihaz) yazmışken bu yazıcının saati geride ve o damgayı henüz görmemiş:
    // Okur düzenlemesinin damgası yine öncekinden büyük olur (eski damgayla "eski düzenleme" sayılıp ezilmez).
    void test_not_kaydet_var_olan_hlc_gozlenir()
    {
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"depo.sqlite"_s));
        QVERIFY(depo.ac());
        qint64 geri = 5'000, ileri = 900'000;
        const QString cihaz = u"a1b2c3d4e5f60718293a4b5c6d7e8f90"_s;
        Hlc okur(cihaz, [&geri] { return geri; });
        Hlc anytype(cihaz, [&ileri] { return ileri; });
        SozlukYazici yazici(depo, okur, [&geri] { return geri; });
        SozlukYazici disari(depo, anytype, [&ileri] { return ileri; });
        const QString s = u"ihlas|694355"_s;
        QCOMPARE(yazici.bakisKaydet(sozluk_json::bak(oku(u"bak-ihlas"_s)), u"ihlâs"_s, std::nullopt, QString()),
                 std::optional<QString>(s));
        QVERIFY(yazici.notKaydet(u"n1"_s, s, u"ilk"_s));
        const auto yazilan = disari.notMetniYaz(u"n1"_s, depo.kayit(sozluk_ns::NOT, u"n1"_s)->hlc, u"anytype"_s);
        QVERIFY(yazilan);
        QVERIFY(yazici.notKaydet(u"n1"_s, s, u"okur"_s));
        const Kayit k = *depo.kayit(sozluk_ns::NOT, u"n1"_s);
        QCOMPARE(k.doc->value(u"metin"_s).toString(), u"okur"_s);
        QVERIFY2(k.hlc > *yazilan, qPrintable(k.hlc + u" <= "_s + *yazilan));
        // Silme de: mezarın damgası ileri saatli yazımdan büyük.
        const auto yeniden = disari.notMetniYaz(u"n1"_s, k.hlc, u"yine anytype"_s);
        QVERIFY(yeniden);
        yazici.notSil(u"n1"_s);
        const Kayit m = *depo.kayit(sozluk_ns::NOT, u"n1"_s);
        QVERIFY(m.silindi);
        QVERIFY2(m.hlc > *yeniden, qPrintable(m.hlc + u" <= "_s + *yeniden));
    }

    // --- Anytype'tan gelen not metni (Aşama 2 Görev 7; C14, K24) ---

    // notMetniYaz yalnız kayıt canlı, HLC'si hâlâ beklenen ve sözcüğü canlıyken yazar; yazınca giden'e işaretler ve yeni HLC'yi
    // döner. notSilKosullu aynı koşulla mezar bırakır.
    void test_not_metni_yaz_kosullu()
    {
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"depo.sqlite"_s));
        QVERIFY(depo.ac());
        qint64 zaman = 1'000;
        Hlc hlc(u"a1b2c3d4e5f60718293a4b5c6d7e8f90"_s, [&zaman] { return zaman; });
        SozlukYazici yazici(depo, hlc, [&zaman] { return zaman; });
        const QString s = u"ihlas|694355"_s;
        const BakSonucu bak = sozluk_json::bak(oku(u"bak-ihlas"_s));
        QCOMPARE(yazici.bakisKaydet(bak, u"ihlâs"_s, std::nullopt, QString()), std::optional<QString>(s));
        QVERIFY(yazici.notKaydet(u"n1"_s, s, u"ilk"_s));
        const QString ilkHlc = depo.kayit(sozluk_ns::NOT, u"n1"_s)->hlc;
        depo.gidenTemizle();

        // Beklenen HLC tutmuyor: yazılmaz.
        zaman = 2'000;
        QCOMPARE(yazici.notMetniYaz(u"n1"_s, u"eski"_s, u"anytype"_s), std::nullopt);
        QCOMPARE(depo.kayit(sozluk_ns::NOT, u"n1"_s)->doc->value(u"metin"_s).toString(), u"ilk"_s);
        QCOMPARE(depo.gidenSayisi(), 0);

        // Tutuyor: yazılır, yeni HLC öncekinden büyük ve döner; olusturma kalır, guncelleme ilerler; giden'e işaretlenir.
        const auto yeni = yazici.notMetniYaz(u"n1"_s, ilkHlc, u"  anytype\nikinci  "_s);
        QVERIFY(yeni);
        QVERIFY(*yeni > ilkHlc);
        const Kayit k = *depo.kayit(sozluk_ns::NOT, u"n1"_s);
        QCOMPARE(k.hlc, *yeni);
        const SozcukNotu n = *SozcukNotu::belgeden(u"n1"_s, *k.doc, 0);
        QCOMPARE(n.metin, u"anytype\nikinci"_s);
        QCOMPARE(n.olusturma, qint64(1'000));
        QCOMPARE(n.guncelleme, qint64(2'000));
        QCOMPARE(depo.gidenSayisi(), 1);

        // Aynı metin: yazmadan kabul (HLC aynı kalır).
        depo.gidenTemizle();
        QCOMPARE(yazici.notMetniYaz(u"n1"_s, *yeni, u"anytype\nikinci"_s), yeni);
        QCOMPARE(depo.gidenSayisi(), 0);
        // Boş metin yazılmaz (boşalan not silme yoludur).
        QCOMPARE(yazici.notMetniYaz(u"n1"_s, *yeni, u"  "_s), std::nullopt);

        // Koşullu silme: HLC tutmuyorsa silmez, tutuyorsa mezar bırakır.
        QVERIFY(!yazici.notSilKosullu(u"n1"_s, ilkHlc));
        QVERIFY(depo.kayit(sozluk_ns::NOT, u"n1"_s)->doc);
        QVERIFY(yazici.notSilKosullu(u"n1"_s, *yeni));
        QVERIFY(depo.kayit(sozluk_ns::NOT, u"n1"_s)->silindi);
        QCOMPARE(depo.gidenSayisi(), 1);
        // Mezara yazılmaz, yeniden silinmez.
        const QString mezar = depo.kayit(sozluk_ns::NOT, u"n1"_s)->hlc;
        QCOMPARE(yazici.notMetniYaz(u"n1"_s, mezar, u"geri"_s), std::nullopt);
        QVERIFY(!yazici.notSilKosullu(u"n1"_s, mezar));

        // Sözcük ölü (uzaktan silindi): canlı not da yazılmaz.
        QVERIFY(yazici.notKaydet(u"n2"_s, s, u"iki"_s));
        const QString h2 = depo.kayit(sozluk_ns::NOT, u"n2"_s)->hlc;
        QVERIFY(depo.islem([&] { depo.yerelSil(sozluk_ns::SOZCUK, s, hlc.damga()); }));
        depo.gidenTemizle();
        QCOMPARE(yazici.notMetniYaz(u"n2"_s, h2, u"yeni"_s), std::nullopt);
        QCOMPARE(depo.gidenSayisi(), 0);
    }

    // --- Söz öbeği (tasarım 2026-12-24 §5) ---

    // Sunucunun ifade.py'siyle ve telefonla ortak yazılışlar.
    void ifade_yazilislari()
    {
        QFile f(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/ifade_yazilislari.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonArray vakalar = QJsonDocument::fromJson(f.readAll()).object().value(u"vakalar"_s).toArray();
        QVERIFY(vakalar.size() >= 25);
        for (const QJsonValue& v : vakalar) {
            const QString yazilis = v[u"yazilis"].toString();
            QCOMPARE(ifadeDuzelt(yazilis), v[u"duzeltilmis"].toString());
            QStringList parcalar;
            for (const QJsonValue& p : v[u"parcalar"].toArray())
                parcalar << p.toString();
            QCOMPARE(ifadeParcalari(yazilis), parcalar);
            const SecimTuru t = secimTuru(yazilis);
            QCOMPARE(t == SecimTuru::Tek ? u"tek"_s : t == SecimTuru::Obek ? u"obek"_s : u"uzun"_s, v[u"tur"].toString());
        }
    }

    // Parçalar birbirinin bağlamıdır, boşluklarıyla (sunucunun açıklama için baktığı istekle aynı); bağlaçlar atlanır, en çok 4.
    void parca_istekleri()
    {
        const QList<BakIstegi> l = parcaIstekleri({u"mevhibe i  sübhaniye,"_s, {}, {}, {}, {}});
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0], (BakIstegi{u"mevhibe-i"_s, {}, u" sübhani"_s, {}, u" sübhaniye"_s}));
        QCOMPARE(l[1], (BakIstegi{u"sübhaniye"_s, u"vhibe-i "_s, {}, u"mevhibe-i "_s, {}}));
        const auto kelimeler = [](const QString& s) {
            QStringList k;
            for (const BakIstegi& b : parcaIstekleri({s, {}, {}, {}, {}}))
                k << b.kelime;
            return k;
        };
        QCOMPARE(kelimeler(u"kalb ve rûh ile sır da"_s), (QStringList{u"kalb"_s, u"rûh"_s, u"sır"_s}));
        QCOMPARE(kelimeler(u"iman hayat ruh akıl kalb nefis"_s), (QStringList{u"iman"_s, u"hayat"_s, u"ruh"_s, u"akıl"_s}));
        QCOMPARE(kelimeler(u"Bu da"_s), QStringList());
        // Bağlam kitaptakidir: aynı kelimeye tek başına bakmakla aynı istek.
        const QString cumle = u"Bir gün mevhibe-i sübhaniye dedi."_s;
        const QList<BakIstegi> kitapta = parcaIstekleri(bakIstegi(cumle, 8, u"mevhibe-i sübhaniye"_s));
        QCOMPARE(kitapta.size(), 2);
        QCOMPARE(bakAnahtari(kitapta[0]), bakAnahtari(bakIstegi(cumle, 8, u"mevhibe-i"_s)));
        QCOMPARE(bakAnahtari(kitapta[1]), bakAnahtari(bakIstegi(cumle, 18, u"sübhaniye"_s)));
        QCOMPARE(kitapta[1].genisSag, u" dedi."_s);
        // Az kelimeli ama 64 kod noktasını aşan öbek de uzundur.
        QCOMPARE(secimTuru(QString(32, u'x') + u' ' + QString(31, u'y')), SecimTuru::Obek);
        QCOMPARE(secimTuru(QString(32, u'x') + u' ' + QString(32, u'y')), SecimTuru::Uzun);
        QCOMPARE(ifadeAnahtari({u"“Mevhibe‑i sübhaniye,”"_s, u"x"_s, u"y"_s, u"Bir gün "_s, u" dedi."_s}),
                 u"ifade2|mevhibe i sübhaniye|bir gün|dedi"_s);
        QCOMPARE(ifadeAnahtari({u"mevhibe-i süb-\nhaniye"_s, {}, {}, {}, {}}), ifadeOneki(u"mevhibe-i sübhaniye"_s) + u"||"_s);
    }

    // Eski /v1/bak cevabı öbeğin mi, yoksa yalnız bir kelimesinin mi (telefonun IfadeTest vakaları).
    void baslik_butun_obegin_mi()
    {
        const QList<std::pair<QString, QString>> evet{{u"LİSÂN-I HÂL"_s, u"lisan-ı hal"_s},
                                                      {u"Sübhâniyye Mevhibesi"_s, u"sübhaniye mevhibesi"_s},
                                                      {u"EHLİSÜNNET"_s, u"ehl-i sünnet"_s},
                                                      {u"LİSÂN-ı HÂL (kitap)"_s, u"lisan-ı hal"_s},
                                                      {u"HAL LİSANI – LİSÂN-I HÂL"_s, u"lisan ı hal"_s},
                                                      {u"LİSÂN-I HÂL"_s, u"“Lisan‑ı hal,”"_s}};
        for (const auto& [baslik, ifade] : evet)
            QVERIFY2(baslikObeginMi(baslik, ifade), qPrintable(baslik + u" = "_s + ifade));
        for (const QString& baslik : {u"LİSAN"_s, u"HAL"_s, u"LİSÂN-I HÂL EHLİ"_s, u""_s, u"( )"_s})
            QVERIFY2(!baslikObeginMi(baslik, u"lisan-ı hal"_s), qPrintable(baslik));
        QVERIFY(!baslikObeginMi(u"( )"_s, u"…"_s));
        // Şapkasız aynı, ayrı sözler: hâkim (hükmeden) ile hakîm (hikmet sahibi). Öbür şapka farkları yazım farkıdır.
        QVERIFY(!baslikObeginMi(u"HAKÎM-İ MUTLAK"_s, u"Hâkim-i Mutlak"_s));
        QVERIFY(!baslikObeginMi(u"KADÎR-İ MUTLAK"_s, u"Kâdir-i Mutlak"_s));
        // Kural yalnız vezin değildir: ikisinde de öbüründe olmayan uzatma varsa söz başkadır; birinin yazmadığı ayırmaz.
        QVERIFY(!baslikObeginMi(u"LİSÂN-I HAL"_s, u"lisan-ı hâl"_s));
        QVERIFY(baslikObeginMi(u"LİSÂN-I HÂL"_s, u"lisan-ı hâl"_s));
        QVERIFY(baslikObeginMi(u"LİSAN-I HAL"_s, u"lisân-ı hâl"_s));
        QVERIFY(baslikObeginMi(u"HAK – HAKÎM-İ MUTLAK"_s, u"hakîm-i mutlâk"_s));
        for (const QString& ifade : {u"Hakîm-i Mutlak"_s, u"hakim-i mutlak"_s, u"hakîm-i mutlâk"_s})
            QVERIFY2(baslikObeginMi(u"HAKÎM-İ MUTLAK"_s, ifade), qPrintable(ifade));
    }

    void ifade_json()
    {
        using Durum = IfadeSonucu::Durum;
        const auto durum = [](const QByteArray& d) {
            return sozluk_json::ifade("{\"ifade\":\"a b\",\"tdv\":null,\"kubbealti\":null,\"durum\":\"" + d + "\"}").durum;
        };
        QCOMPARE(durum("yok"), Durum::Yok);
        for (const char* d : {"aranamadi", "aranabilir", "yeni-durum", "madde"})   // maddesiz "madde" de belirsizdir
            QCOMPARE(durum(d), Durum::Aranamadi);
        const IfadeSonucu m = sozluk_json::ifade(
            R"({"ifade":"nefs-i emmâre","tdv":null,"kubbealti":{"id":"9","baslik":"NEFİS","anlamlar":[],"emin":true,"bicim":{"baslik":"Nefs-i emmâre","metin":"Örnek biçim"}},"durum":"madde"})");
        QCOMPARE(m.durum, Durum::Madde);
        QCOMPARE(m.madde.kubbealti->id, u"9"_s);
        QCOMPARE(m.madde.kubbealti->bicim->baslik, u"Nefs-i emmâre"_s);
        QCOMPARE(m.madde.kubbealti->bicim->metin, u"Örnek biçim"_s);
        QVERIFY(!sozluk_json::bak(oku(u"bak-ihlas"_s)).kubbealti->bicim);   // alan yok (eski sunucu, biçimsiz madde)
        // Deyim mi, maddenin türemişi mi: " – " yalnız yazılışları ayırır.
        for (const auto& [baslik, deyim] : {std::pair{u"Nefs-i emmâre"_s, true}, {u"Söz almak – vermek"_s, true}, {u"Sübhâniyye"_s, false},
                                            {u"Aptalca – Aptalcasına"_s, false}, {u"Acâyibat – Acâibat"_s, false}})
            QVERIFY2((KubbealtiBicim{baslik, u"m"_s}.cokKelimeli() == deyim), qPrintable(baslik));
        // Eksik ya da boş biçim yok sayılır.
        QVERIFY(!sozluk_json::bak(R"({"kubbealti":{"id":"9","bicim":{"baslik":"A","metin":" "}}})").kubbealti->bicim);
        QVERIFY(!sozluk_json::bak(R"({"kubbealti":{"id":"9","bicim":null}})").kubbealti->bicim);
        QVERIFY(m.madde.digerleri.isEmpty());   // alan yoksa
        QCOMPARE(m.madde.kubbealti->uyum, AnlamUyumu::Bilinmiyor);
        QVERIFY(!m.madde.kubbealti->anlamSira);
        // Cümledeki anlamı: uyan ve bilinmeyen gösterilecek maddedir, başka anlamdaki ayrı durur.
        const auto uyum = [](const QByteArray& tdv, const QByteArray& kub) {
            return sozluk_json::ifade("{\"durum\":\"madde\",\"tdv\":{\"id\":\"a\",\"uyum\":\"" + tdv
                                      + "\"},\"kubbealti\":{\"id\":\"7\",\"anlam_sira\":2,\"yonlendiren\":\" K’ye\\nbakan \",\"uyum\":\"" + kub + "\"}}");
        };
        IfadeSonucu u = uyum("uygun", "baska");
        QCOMPARE(u.durum, Durum::Madde);
        QCOMPARE(u.madde.tdv->uyum, AnlamUyumu::Uygun);
        QVERIFY(!u.madde.kubbealti && !u.madde.baskaTdv);
        QCOMPARE(u.madde.baskaKubbealti->id, u"7"_s);
        u = uyum("baska", "yeni-deger");
        QVERIFY(!u.madde.tdv && u.madde.baskaTdv);
        QCOMPARE(u.madde.kubbealti->uyum, AnlamUyumu::Bilinmiyor);
        QCOMPARE(u.madde.kubbealti->anlamSira.value_or(-1), 2);
        QCOMPARE(u.madde.kubbealti->yonlendiren, u"K’ye bakan"_s);
        QVERIFY(u.madde.baskaTdv->yonlendiren.isEmpty());
        QCOMPARE(uyum("baska", "baska").durum, Durum::Madde);
        const IfadeSonucu es = sozluk_json::ifade(
            R"({"durum":"madde","tdv":{"id":"a","baslik":"A B","emin":false,"tur":"dogrudan"},"digerleri":{"tdv":[{"id":"b","baslik":"A B","ayirt":" İstanbul’da\ncami "},{"id":""},5],"kubbealti":[{"id":"7","baslik":"A B"}]}})");
        QCOMPARE(es.madde.digerleri.size(), 2);
        QCOMPARE(es.madde.digerleri[0].site + es.madde.digerleri[0].id, u"tdvb"_s);
        QCOMPARE(es.madde.digerleri[0].ayirt, u"İstanbul’da cami"_s);
        QVERIFY(es.madde.digerleri[1].ayirt.isEmpty() && es.madde.tdv->ayirt.isEmpty());   // alan yoksa
        QCOMPARE(sozluk_json::ifade(R"({"tdv":{"id":"a","ayirt":"Trabzon’da"}})").madde.tdv->ayirt, u"Trabzon’da"_s);
        QCOMPARE(sozluk_json::ifade(R"({"kubbealti":{"id":"1","ayirt":"isim"}})").madde.kubbealti->ayirt, u"isim"_s);
        QCOMPARE(es.madde.digerleri[1].site + es.madde.digerleri[1].id, u"kubbealti7"_s);
        // Tek kelimenin cevabındaki "digerleri" bütün adaylardır, gösterilmez.
        QVERIFY(sozluk_json::bak(R"({"digerleri":{"tdv":[{"id":"b","baslik":"B"}],"kubbealti":[]}})").digerleri.isEmpty());
        QVERIFY_THROWS_EXCEPTION(SozlukJsonHatasi, sozluk_json::ifade("<html>"));
    }

    // --- Tür kayıtları ---

    void metatipler_kayitli()
    {
        BakSonucu s;
        s.kelime = QStringLiteral("ihlâs");
        QCOMPARE(QVariant::fromValue(s).value<BakSonucu>().kelime, s.kelime);
        const BakIstegi i{QStringLiteral("a"), {}, {}, {}, {}};
        QCOMPARE(QVariant::fromValue(i).value<BakIstegi>(), i);
        QVERIFY(QMetaType::fromType<std::optional<BakisYeri>>().isValid());
        QVERIFY(QMetaType::fromType<CevapTuru>().isValid());
        QVERIFY(QMetaType::fromType<PencereDurumu>().isValid());
        QVERIFY(QMetaType::fromType<TdvMadde>().isValid());
        QVERIFY(QMetaType::fromType<KubbealtiMadde>().isValid());
        QVERIFY(QMetaType::fromType<BakisYeri>().isValid());
    }
};

QTEST_MAIN(SozlukCekirdekSinamasi)
#include "tst_sozluk_cekirdek.moc"
