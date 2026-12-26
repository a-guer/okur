// Kelime dizini ve Kelime sayfası planlayıcısı (Okur × Anytype Aşama 2, Görev 3): motorsuz. Senaryolar bellekte kurulan
// SozlukOzeti'lerdir (kelime_senaryo ad alanı, yardimci/OrtakSenaryo.h: yalnız veri, sabit ms zamanları); çekirdek
// kayitli:: üzerinden çağrılır, ortak üreticide (tst_anytype_ortak) her çağrı kelime_dizini.json / kelime_plani.json
// örneği olur. Bir sınama
// (test_tohumdan_kur) depo yolunu da dener: tohum → SozlukOzeti::kur → notHlc = Depo::kayit(...)->hlc.

#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SozlukTohumu.h"

#include <QJsonArray>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace kelam;
using namespace kelam::anytype;

// Senaryolar (kelime_senaryo: SozlukOzeti kurucuları, TamSayfa) ve kayıtlı çağrılar: yardimci/OrtakSenaryo.h.
namespace kayitli = kelam::anytype::ortak::kayitli;

using namespace kelam::anytype::ortak::kelime_senaryo;

namespace {

QStringList anahtarlari(const QList<PlanBlogu>& l)
{
    QStringList r;
    for (const PlanBlogu& b : l)
        r << b.k;
    return r;
}

const PlanBlogu* blokBul(const KelimeSayfasiPlani& p, const QString& k)
{
    for (const PlanBlogu& b : p.okurBloklari)
        if (b.k == k)
            return &b;
    return nullptr;
}

QString metni(const KelimeSayfasiPlani& p, const QString& k)
{
    const PlanBlogu* b = blokBul(p, k);
    return b ? b->blok.value(u"text"_s).toString() : u"<yok:%1>"_s.arg(k);
}

QString turu(const KelimeSayfasiPlani& p, const QString& k)
{
    const PlanBlogu* b = blokBul(p, k);
    return b ? b->blok.value(u"type"_s).toString() : u"<yok:%1>"_s.arg(k);
}

QList<PlanBlogu> yerOlmayanlar(const QList<PlanBlogu>& l)
{
    QList<PlanBlogu> r;
    for (const PlanBlogu& b : l)
        if (!b.k.startsWith(u"yer:"_s) && b.k != u"bas:yerler"_s)
            r << b;
    return r;
}

// Girdi; yoksa boş girdi (karşılaştırmalar düşsün, sınama çökmesin).
KelimeGirdisi al(const KelimeDizini& d, const QString& anahtar) { return d.girdi(anahtar).value_or(KelimeGirdisi{}); }

const QString GRI_AC = u"<font color=\"grey\">"_s;
const QString GRI_KAPA = u"</font>"_s;

} // namespace

class KelimePlanSinamasi : public QObject {
    Q_OBJECT

private slots:
    void test_anahtar_madde_basligindan()
    {
        // "hakikatin"e basılmış, madde (sözcük) "hakikat".
        const Sozcuk s = sozcuk(u"hakikat"_s, QString(), u"hakikat"_s, T(0));
        const KelimeDizini d = kayitli::dizinKur(ozetKur({s}, {bakis(u"b1"_s, s, K1, T(0), u"hakikatin"_s)}), notHlc);
        QCOMPARE(d.anahtarlar(), QStringList{u"hakikat"_s});
        const auto g = d.girdi(u"hakikat"_s);
        QVERIFY(g);
        QCOMPARE(g->yazilislar, (QSet<QString>{u"hakikat"_s, u"hakikatin"_s}));
        QCOMPARE(g->gorunen, u"hakikat"_s);
        QCOMPARE(g->bakisSayisi, 1);
        QCOMPARE(d.sayfaAnahtari(u"hakikatin"_s), u"hakikat"_s);
        QCOMPARE(d.sayfaAnahtari(u"hakikat"_s), u"hakikat"_s);
        QCOMPARE(d.sayfaAnahtari(u"hakiki"_s), QString());
        QVERIFY(!d.girdi(u"hakikatin"_s));
    }

    void test_ayni_katli_iki_sozcuk_tek_girdi()
    {
        Sozcuk tdv = sozcuk(u"ihlas"_s, QString(), u"İHLÂS"_s, T(5), T(9));
        tdv.favori = true;
        const Sozcuk kub = sozcuk(QString(), u"694355"_s, u"ihlâs"_s, T(0), T(3));
        QCOMPARE(tdv.katliAnahtar, u"ihlas"_s);
        QCOMPARE(kub.katliAnahtar, u"ihlas"_s);
        const Bakis b1 = bakis(u"b1"_s, tdv, K1, T(9), u"ihlası"_s);
        const Bakis b2 = bakis(u"b2"_s, kub, K1, T(3), u"ihlâs"_s);
        const KelimeDizini d = kayitli::dizinKur(ozetKur({tdv, kub}, {b1, b2}), notHlc);

        QCOMPARE(d.anahtarlar(), QStringList{u"ihlas"_s});
        const auto g = d.girdi(u"ihlas"_s);
        QVERIFY(g);
        QCOMPARE(g->anahtar, u"ihlas"_s);
        QCOMPARE(g->gorunen, u"ihlâs"_s);   // ilkBakis'i en küçük sözcüğün
        QCOMPARE(g->sozcukler.size(), 2);
        QCOMPARE(g->sozcukler.at(0), kub);
        QCOMPARE(g->sozcukler.at(1), tdv);
        QCOMPARE(g->bakislar, (QList<Bakis>{b1, b2}));   // tarih azalan
        QVERIFY(g->favori);
        QCOMPARE(g->ilkBakis, T(0));
        QCOMPARE(g->sonBakis, T(9));
        QCOMPARE(g->bakisSayisi, 2);
        QCOMPARE(g->yazilislar, (QSet<QString>{u"ihlas"_s, u"ihlası"_s}));
    }

    void test_yazilis_iki_girdide()
    {
        // "hakikati" iki girdide: son bakan kazanır; eşitlikte anahtarı küçük olan.
        const Sozcuk a = sozcuk(u"hakikat"_s, QString(), u"hakikat"_s, T(0), T(5));
        Sozcuk b = sozcuk(u"hakiki"_s, QString(), u"hakikî"_s, T(1), T(8));
        QCOMPARE(b.katliAnahtar, u"hakiki"_s);
        const QList<Bakis> bakislar{bakis(u"b1"_s, a, K1, T(5), u"hakikati"_s), bakis(u"b2"_s, b, K1, T(8), u"hakikati"_s)};
        QCOMPARE(kayitli::dizinKur(ozetKur({a, b}, bakislar), notHlc).sayfaAnahtari(u"hakikati"_s), u"hakiki"_s);

        b.sonBakis = T(5);
        QCOMPARE(kayitli::dizinKur(ozetKur({a, b}, bakislar), notHlc).sayfaAnahtari(u"hakikati"_s), u"hakikat"_s);
        b.sonBakis = T(4);
        const KelimeDizini d = kayitli::dizinKur(ozetKur({a, b}, bakislar), notHlc);
        QCOMPARE(d.sayfaAnahtari(u"hakikati"_s), u"hakikat"_s);
        QCOMPARE(d.sayfaAnahtari(u"hakiki"_s), u"hakiki"_s);
        QCOMPARE(d.anahtarlar(), (QStringList{u"hakikat"_s, u"hakiki"_s}));   // ilkBakis artan
        // Ruling A2-13: yazılış bir girdinin kendi anahtarıysa o girdi kazanır. "hakiki"ye basılıp "hakikat" maddesine
        // gidilmiş ve hakikat daha yeni bakılmış olsa da "hakiki" metni "hakiki" sayfasına bağlanır.
        const QList<Bakis> bakislar2{bakis(u"b1"_s, a, K1, T(9), u"hakiki"_s), bakis(u"b2"_s, b, K1, T(4), u"hakiki"_s)};
        Sozcuk a2 = a;
        a2.sonBakis = T(9);
        const KelimeDizini d2 = kayitli::dizinKur(ozetKur({a2, b}, bakislar2), notHlc);
        QVERIFY(al(d2, u"hakikat"_s).yazilislar.contains(u"hakiki"_s));
        QCOMPARE(d2.sayfaAnahtari(u"hakiki"_s), u"hakiki"_s);
        QCOMPARE(d2.sayfaAnahtari(u"hakikat"_s), u"hakikat"_s);
        // Kendi anahtarı olan girdi yoksa brief kuralı (son bakan): b silinmiş gibi.
        const KelimeDizini d3 = kayitli::dizinKur(ozetKur({a2}, {bakislar2.first()}), notHlc);
        QCOMPARE(d3.sayfaAnahtari(u"hakiki"_s), u"hakikat"_s);
    }

    void test_bos_anahtar_atlanir()
    {
        Sozcuk bos = sozcuk(u"x"_s, QString(), u"x"_s, T(0));
        bos.katliAnahtar.clear();
        const Sozcuk dolu = sozcuk(u"nur"_s, QString(), u"nur"_s, T(1));
        const KelimeDizini d = kayitli::dizinKur(
            ozetKur({bos, dolu}, {bakis(u"b1"_s, bos, K1, T(0), u"x"_s), bakis(u"b2"_s, dolu, K1, T(1), u"nur"_s)},
                    {notu(u"n1"_s, bos, u"not"_s, T(0), T(0))}),
            notHlc);
        QCOMPARE(d.anahtarlar(), QStringList{u"nur"_s});
        QVERIFY(!d.girdi(QString()));
        QCOMPARE(d.kitaptakiler(K1), QStringList{u"nur"_s});
        QCOMPARE(d.sayfaAnahtari(u"x"_s), QString());
        QCOMPARE(d.ozet(QString(), PARMAK_IZI), QString());
    }

    void test_tdv_listesi_uyeligi()
    {
        const Sozcuk dogrudan = sozcuk(u"tefekkur"_s, QString(), u"tefekkür"_s, T(0));
        const Sozcuk gizli = sozcuk(u"sebat"_s, QString(), u"sebat"_s, T(1));
        const Sozcuk acilmisIlgili = sozcuk(u"zaman"_s, QString(), u"zaman"_s, T(2), 0, TUR_ILGILI);
        const Sozcuk acilmamisIlgili = sozcuk(u"vakit"_s, QString(), u"vakit"_s, T(3), 0, TUR_ILGILI);
        const Sozcuk yalnizKubbealti = sozcuk(QString(), u"800001"_s, u"sükût"_s, T(4));
        SozlukOzeti o = ozetKur({dogrudan, gizli, acilmisIlgili, acilmamisIlgili, yalnizKubbealti});
        o.gizliler.insert(u"sebat"_s);
        o.acilislar[u"tdv"_s][u"zaman"_s] = 2;
        const KelimeDizini d = kayitli::dizinKur(o, notHlc);
        QVERIFY(al(d, u"tefekkür"_s).tdvListesinde);
        QVERIFY(!al(d, u"sebat"_s).tdvListesinde);
        QVERIFY(al(d, u"zaman"_s).tdvListesinde);
        QVERIFY(!al(d, u"vakit"_s).tdvListesinde);
        QVERIFY(!al(d, katliAnahtar(u"sükût"_s)).tdvListesinde);

        // Ruling A2-11: üyelik madde kimliğiyle. Aynı TDV maddesi katlı anahtarı farklı iki sözcükte: ikisi de listede
        // (temsilci yalnız birinin sözcüğüdür); madde gizlenince ikisi de çıkar ve iki özet de değişir.
        const Sozcuk ihlas = sozcuk(u"ihlas"_s, QString(), u"ihlâs"_s, T(5), T(6));
        const Sozcuk ihlasi = sozcuk(u"ihlas"_s, u"694355"_s, u"ihlâsı"_s, T(7), T(9), TUR_ILGILI);
        QVERIFY(ihlas.katliAnahtar != ihlasi.katliAnahtar);
        SozlukOzeti o2 = ozetKur({ihlas, ihlasi});
        const KelimeDizini d2 = kayitli::dizinKur(o2, notHlc);
        QVERIFY(al(d2, ihlas.katliAnahtar).tdvListesinde);
        QVERIFY(al(d2, ihlasi.katliAnahtar).tdvListesinde);
        o2.gizliler.insert(u"ihlas"_s);
        const KelimeDizini d3 = kayitli::dizinKur(o2, notHlc);
        QVERIFY(!al(d3, ihlas.katliAnahtar).tdvListesinde);
        QVERIFY(!al(d3, ihlasi.katliAnahtar).tdvListesinde);
        QVERIFY(d3.ozet(ihlas.katliAnahtar, PARMAK_IZI) != d2.ozet(ihlas.katliAnahtar, PARMAK_IZI));
        QVERIFY(d3.ozet(ihlasi.katliAnahtar, PARMAK_IZI) != d2.ozet(ihlasi.katliAnahtar, PARMAK_IZI));
    }

    void test_not_sirasi_ve_hlc()
    {
        const Sozcuk s = sozcuk(u"hikmet"_s, QString(), u"hikmet"_s, T(0), T(9));
        const QList<SozcukNotu> notlar{notu(u"n-b"_s, s, u"ikinci"_s, T(2), T(9)), notu(u"n-a"_s, s, u"birinci"_s, T(1), T(3)),
                                       notu(u"n-c"_s, s, u"üçüncü"_s, T(3), T(4)), notu(u"n-0"_s, s, u"eş"_s, T(2), T(5))};
        const KelimeDizini d = kayitli::dizinKur(ozetKur({s}, {}, notlar), notHlc);
        const auto g = d.girdi(u"hikmet"_s);
        QVERIFY(g);
        QStringList sira, metinler;
        for (const KelimeNotu& n : g->notlar) {
            sira << n.not_.anahtar;
            metinler << n.not_.metin;
            QCOMPARE(n.hlc, u"hlc:"_s + n.not_.anahtar);
        }
        QCOMPARE(sira, (QStringList{u"n-a"_s, u"n-0"_s, u"n-b"_s, u"n-c"_s}));   // olusturma artan, eşitte anahtar artan
        QCOMPARE(metinler, (QStringList{u"birinci"_s, u"eş"_s, u"ikinci"_s, u"üçüncü"_s}));
        const KelimeSayfasiPlani p = kayitli::kelimePlani(*g, AnlamKaynagi(), {}, yerEtiketiSahte);
        QCOMPARE(p.notlar, sira);

        // notHlc verilmezse hlc boş.
        const auto g2 = kayitli::dizinKur(ozetKur({s}, {}, notlar), {}).girdi(u"hikmet"_s);
        QVERIFY(g2);
        QCOMPARE(g2->notlar.at(0).hlc, QString());
    }

    void test_kitaptaki_kelimeler()
    {
        const Sozcuk a = sozcuk(u"hakikat"_s, QString(), u"hakikat"_s, T(0));
        const Sozcuk b = sozcuk(u"hakiki"_s, QString(), u"hakiki"_s, T(0));
        const Sozcuk c = sozcuk(u"nur"_s, QString(), u"nur"_s, T(0));
        const QList<Bakis> bakislar{
            bakis(u"b1"_s, a, K1, T(5), u"hakikati"_s),
            bakis(u"b2"_s, b, K1, T(3), u"hakikati"_s),   // iki girdili yazılış: kendi sözcüğü (hakiki) sayılır
            bakis(u"b3"_s, c, K1, T(4), u"nur"_s),
            bakis(u"b4"_s, a, K1, T(1), u"hakikat"_s),
            bakis(u"b5"_s, c, K2, T(0), u"nurun"_s),
            bakis(u"b6"_s, b, K2, T(6), u"hakiki"_s),
            bakis(u"b7"_s, c, K2, T(7), u"nur"_s),
        };
        const KelimeDizini d = kayitli::dizinKur(ozetKur({a, b, c}, bakislar), notHlc);
        QCOMPARE(d.kitaptakiler(K1), (QStringList{u"hakikat"_s, u"hakiki"_s, u"nur"_s}));
        QCOMPARE(d.kitaptakiler(K2), (QStringList{u"nur"_s, u"hakiki"_s}));
        QCOMPARE(d.kitaptakiler(u"herkul:risale:lemalar"_s), QStringList());
    }

    void test_plan_bolum_sirasi()
    {
        const TamSayfa t;
        const KelimeDizini d = kayitli::dizinKur(t.ozet(), notHlc);
        const auto g = d.girdi(u"tefekkür"_s);
        QVERIFY(g);
        const KelimeSayfasiPlani p = kayitli::kelimePlani(*g, &TamSayfa::anlamlar, t.kubbealti, yerEtiketiSahte);

        QCOMPARE(anahtarlari(p.okurBloklari),
                 (QStringList{u"bas:herkul"_s, u"herkul:düşünme"_s, u"bas:tdv"_s, u"tdv:tefekkur:baslik"_s,
                              u"tdv:tefekkur:tanim"_s, u"bas:kubbealti"_s, u"kub:700001:baslik"_s, u"kub:700001:1"_s,
                              u"kub:700001:2"_s, u"bas:notlar"_s, u"bas:yerler"_s, u"yer:b1"_s}));
        QCOMPARE(p.ad, u"tefekkür"_s);
        QCOMPARE(p.notlar, QStringList{u"n1"_s});
        QCOMPARE(p.korunacakOnekler, QSet<QString>{u"kub:700099:"_s});

        const QStringList basliklar{u"bas:herkul"_s, u"bas:tdv"_s, u"bas:kubbealti"_s, u"bas:notlar"_s, u"bas:yerler"_s};
        const QStringList basMetinleri{u"Herkul anlamı"_s, u"TDV"_s, u"Kubbealtı"_s, u"Notlarım"_s, u"Geçtiği yerler"_s};
        for (qsizetype i = 0; i < basliklar.size(); ++i) {
            QCOMPARE(turu(p, basliklar.at(i)), u"heading_3"_s);
            QCOMPARE(metni(p, basliklar.at(i)), basMetinleri.at(i));
        }
        QCOMPARE(metni(p, u"herkul:düşünme"_s), u"düşünme"_s);   // tek anlam: sayısız
        QCOMPARE(turu(p, u"herkul:düşünme"_s), u"paragraph"_s);
        QCOMPARE(metni(p, u"tdv:tefekkur:baslik"_s), u"**TEFEKKÜR**"_s);
        QCOMPARE(metni(p, u"tdv:tefekkur:tanim"_s), u"Bir konu üzerinde derinlemesine düşünme."_s);
        QCOMPARE(turu(p, u"tdv:tefekkur:tanim"_s), u"paragraph"_s);
        QCOMPARE(metni(p, u"kub:700001:baslik"_s), u"**tefekkür** تفكّر"_s);
        QCOMPARE(turu(p, u"kub:700001:1"_s), u"numbered_list_item"_s);
        QCOMPARE(metni(p, u"kub:700001:1"_s), u"Düşünme."_s);
        QCOMPARE(metni(p, u"kub:700001:2"_s), u"Derin düşünce."_s);
        QCOMPARE(metni(p, u"yer:b1"_s), u"YER:b1"_s);   // yerEtiketi'nin çıktısı olduğu gibi
        QCOMPARE(turu(p, u"yer:b1"_s), u"paragraph"_s);
        for (const PlanBlogu& b : p.okurBloklari)
            QCOMPARE(b.blok.keys(), (QStringList{u"text"_s, u"type"_s}));

        const QJsonObject beklenen{{u"name"_s, u"tefekkür"_s},
                                   {u"okur_kelime_anahtari"_s, u"tefekkür"_s},
                                   {u"okur_tdv_listesi"_s, true},
                                   {u"okur_favori"_s, false},
                                   {u"okur_ilk_bakis"_s, u"2026-05-28T20:26:40Z"_s},
                                   {u"okur_son_bakis"_s, u"2026-05-28T20:31:40Z"_s},
                                   {u"okur_bakis_sayisi"_s, 1}};
        QCOMPARE(p.ozellikler, beklenen);

        // Kubbealtı önbelleği boş, Herkul anlamı yok, TDV yok, not ve bakış yok: hiçbir bölüm yazılmaz; Kubbealtı
        // blokları ve başlığı korunur. HerkulAnlamlari (boş dizin) yolu da aynı.
        const Sozcuk yalniz = sozcuk(QString(), u"700001"_s, u"sebat"_s, T(0) + 999);
        const auto g2 = kayitli::dizinKur(ozetKur({yalniz}), notHlc).girdi(u"sebat"_s);
        QVERIFY(g2);
        const HerkulAnlamlari bosDizin;
        const KelimeSayfasiPlani p2 = kayitli::kelimePlani(*g2, bosDizin, {}, yerEtiketiSahte);
        QVERIFY(p2.okurBloklari.isEmpty());
        QVERIFY(p2.notlar.isEmpty());
        QCOMPARE(p2.korunacakOnekler, (QSet<QString>{u"kub:700001:"_s, u"bas:kubbealti"_s, u"bas:notlar"_s}));
        QCOMPARE(p2.ozellikler.value(u"okur_ilk_bakis"_s).toString(), u"2026-05-28T20:26:40Z"_s);   // saniyeye kesilir
        QCOMPARE(p2.ozellikler.value(u"okur_tdv_listesi"_s), QJsonValue(false));
        QCOMPARE(p2.ozellikler.value(u"okur_bakis_sayisi"_s), QJsonValue(0));
    }

    void test_herkul_anlam_bicimi()
    {
        const Sozcuk s = sozcuk(u"hakikat"_s, QString(), u"hakikat"_s, T(0));
        const auto g = kayitli::dizinKur(ozetKur({s}, {bakis(u"b1"_s, s, K1, T(0), u"hakikatin"_s)}), notHlc)
                           .girdi(u"hakikat"_s);
        QVERIFY(g);
        const AnlamKaynagi kaynak = [](const QString& k) -> QList<AnlamSayisi> {
            if (k == u"hakikat"_s)
                return {{u"gerçek"_s, 5}, {u"doğru"_s, 2}};
            if (k == u"hakikatin"_s)
                return {{u"hak"_s, 2}, {u"gerçek"_s, 1}, {u"*nadir*"_s, 1}, {u"gerçeğin"_s, 1}};
            return {};
        };
        const KelimeSayfasiPlani p = kayitli::kelimePlani(*g, kaynak, {}, yerEtiketiSahte);
        QStringList herkul;
        for (const PlanBlogu& b : p.okurBloklari)
            if (b.k.startsWith(u"herkul:"_s))
                herkul << b.k;
        // Birleşik, sayı azalan, eşitlikte UTF-16 birim sırası.
        QCOMPARE(herkul, (QStringList{u"herkul:gerçek"_s, u"herkul:doğru"_s, u"herkul:hak"_s, u"herkul:*nadir*"_s,
                                      u"herkul:gerçeğin"_s}));
        QCOMPARE(metni(p, u"herkul:gerçek"_s), u"gerçek "_s + GRI_AC + u"· 6 kez"_s + GRI_KAPA);
        QCOMPARE(metni(p, u"herkul:doğru"_s), u"doğru "_s + GRI_AC + u"· 2 kez"_s + GRI_KAPA);
        QCOMPARE(metni(p, u"herkul:*nadir*"_s), u"\\*nadir\\* "_s + GRI_AC + u"· 1 kez"_s + GRI_KAPA);
        QCOMPARE(p.okurBloklari.first().k, u"bas:herkul"_s);

        // Tek anlam: yalnız anlam (kaçışlı), sayısız.
        const AnlamKaynagi tek = [](const QString& k) -> QList<AnlamSayisi> {
            if (k == u"hakikat"_s)
                return {{u"gerçek <öz>"_s, 7}};
            return {};
        };
        const KelimeSayfasiPlani p2 = kayitli::kelimePlani(*g, tek, {}, yerEtiketiSahte);
        QCOMPARE(metni(p2, u"herkul:gerçek <öz>"_s), u"gerçek \\<öz>"_s);
    }

    void test_yerler_en_yeni_50()
    {
        // Yalnız Kubbealtı maddesi, önbellekte kaydı yok: sayfada yalnız "Geçtiği yerler" bölümü.
        const Sozcuk s = sozcuk(QString(), u"800002"_s, u"nur"_s, T(0), T(59));
        QList<Bakis> bakislar;
        for (int i = 0; i < 60; ++i)
            bakislar << bakis(u"b%1"_s.arg(i, 2, 10, QChar(u'0')), s, K1, T(i), u"nur"_s);
        const auto g = kayitli::dizinKur(ozetKur({s}, bakislar), notHlc).girdi(u"nur"_s);
        QVERIFY(g);
        const KelimeSayfasiPlani p = kayitli::kelimePlani(*g, AnlamKaynagi(), {}, yerEtiketiSahte);
        QStringList beklenen{u"bas:yerler"_s};
        for (int i = 59; i >= 10; --i)
            beklenen << u"yer:b%1"_s.arg(i, 2, 10, QChar(u'0'));
        beklenen << u"yer:fazla"_s;
        QCOMPARE(anahtarlari(p.okurBloklari), beklenen);
        QCOMPARE(metni(p, u"yer:fazla"_s), GRI_AC + u"… ve 10 yer daha"_s + GRI_KAPA);
        QCOMPARE(turu(p, u"yer:fazla"_s), u"paragraph"_s);
        QCOMPARE(p.ozellikler.value(u"okur_bakis_sayisi"_s), QJsonValue(60));

        // Tam 50: fazla satırı yok.
        const auto g50 = kayitli::dizinKur(ozetKur({s}, bakislar.mid(10)), notHlc).girdi(u"nur"_s);
        QVERIFY(g50);
        const KelimeSayfasiPlani p50 = kayitli::kelimePlani(*g50, AnlamKaynagi(), {}, yerEtiketiSahte);
        QCOMPARE(p50.okurBloklari.size(), 51);
        QVERIFY(!blokBul(p50, u"yer:fazla"_s));
    }

    void test_yer_etiketi_tarihi()
    {
        // 2026-05-31T22:30:00Z: UTC'de 31 Mayıs, UTC+3'te 1 Haziran (sabit ay tablosu, iki dilim).
        const qint64 tarih = 1'780'266'600'000;
        const QTimeZone utc = QTimeZone::UTC;
        const QTimeZone ist = QTimeZone::fromSecondsAheadOfUtc(3 * 3600);
        QCOMPARE(kayitli::yerEtiketi(u"Sözler"_s, u"Birinci Söz"_s, 12, u"Bismillah her hayrın başıdır"_s, tarih, utc),
                 u"Sözler · Birinci Söz, s.12 — “Bismillah her hayrın başıdır” "_s + GRI_AC + u"· 31 May 2026"_s + GRI_KAPA);
        QCOMPARE(kayitli::yerEtiketi(u"Sözler"_s, u"Birinci Söz"_s, 12, u"Bismillah her hayrın başıdır"_s, tarih, ist),
                 u"Sözler · Birinci Söz, s.12 — “Bismillah her hayrın başıdır” "_s + GRI_AC + u"· 1 Haz 2026"_s + GRI_KAPA);
        // Sayfa bulunamazsa ", s.…" düşer; metinler kaçışlı, çevre metnin boşlukları teklenir.
        QCOMPARE(kayitli::yerEtiketi(u"Söz*ler"_s, u"On_Birinci Söz"_s, std::nullopt, u"  a*b \n  c  "_s, tarih, ist),
                 u"Söz\\*ler · On\\_Birinci Söz — “a\\*b c” "_s + GRI_AC + u"· 1 Haz 2026"_s + GRI_KAPA);
        // Boşluk = QChar::isSpace (Kotlin Char.isWhitespace): NBSP de teklenir ve kırpılır.
        QCOMPARE(kayitli::yerEtiketi(u"Sözler"_s, u"Söz"_s, 3, u"\u00A0a\u00A0\u00A0b\u2003"_s, tarih, utc),
                 u"Sözler · Söz, s.3 — “a b” "_s + GRI_AC + u"· 31 May 2026"_s + GRI_KAPA);
        QCOMPARE(kayitli::yerEtiketi(u"Sözler"_s, QString(), 0, u"x"_s, 1'786'784'400'000, utc),
                 u"Sözler — “x” "_s + GRI_AC + u"· 15 Ağu 2026"_s + GRI_KAPA);
    }

    void test_blok_anahtarlari_kararli()
    {
        TamSayfa t;
        const KelimeDizini d1 = kayitli::dizinKur(t.ozet(), notHlc);
        const KelimeDizini d2 = kayitli::dizinKur(t.ozet(), notHlc);
        const KelimeGirdisi g1 = al(d1, u"tefekkür"_s);
        const KelimeSayfasiPlani p1 = kayitli::kelimePlani(g1, &TamSayfa::anlamlar, t.kubbealti, yerEtiketiSahte);
        const KelimeSayfasiPlani p2 = kayitli::kelimePlani(al(d2, u"tefekkür"_s), &TamSayfa::anlamlar, t.kubbealti,
                                                  yerEtiketiSahte);
        QCOMPARE(p1.okurBloklari, p2.okurBloklari);
        QCOMPARE(p1.ozellikler, p2.ozellikler);
        const QString ozet1 = d1.ozet(u"tefekkür"_s, PARMAK_IZI);
        QCOMPARE(ozet1.size(), 16);
        QVERIFY(QRegularExpression(u"^[0-9a-f]{16}$"_s).match(ozet1).hasMatch());
        QCOMPARE(d2.ozet(u"tefekkür"_s, PARMAK_IZI), ozet1);
        QCOMPARE(KelimeDizini::girdiOzeti(g1, PARMAK_IZI), ozet1);
        // Sabit değer (biçim kilidi; ortak fikstürün ana değeri): biçim sürümü 1, PARMAK_IZI.
        QCOMPARE(ozet1, u"0ba55cf0f1aa8fbc"_s);   // bağımsız hesap (Python) ile doğrulandı
        // Herkul parmak izi değişince (külliyat güncellendi) özet değişir: bütün Kelime sayfaları bir kez yenilenir.
        QVERIFY(d1.ozet(u"tefekkür"_s, "parmak-izi-2") != ozet1);

        // Yeni bakış (aynı yazılış): yalnız yer: blokları, özellikler ve özet değişir.
        t.s1.sonBakis = T(9);
        t.bakislar << bakis(u"b2"_s, t.s1, K2, T(9), u"tefekkürün"_s);
        const KelimeDizini d3 = kayitli::dizinKur(t.ozet(), notHlc);
        const KelimeSayfasiPlani p3 = kayitli::kelimePlani(al(d3, u"tefekkür"_s), &TamSayfa::anlamlar, t.kubbealti,
                                                  yerEtiketiSahte);
        QCOMPARE(yerOlmayanlar(p3.okurBloklari), yerOlmayanlar(p1.okurBloklari));
        QCOMPARE(anahtarlari(p3.okurBloklari).mid(anahtarlari(p3.okurBloklari).indexOf(u"bas:yerler"_s)),
                 (QStringList{u"bas:yerler"_s, u"yer:b2"_s, u"yer:b1"_s}));
        QVERIFY(p3.ozellikler != p1.ozellikler);
        QCOMPARE(p3.ozellikler.value(u"okur_bakis_sayisi"_s), QJsonValue(2));
        QCOMPARE(p3.ozellikler.value(u"okur_son_bakis"_s).toString(), u"2026-05-28T20:35:40Z"_s);
        QCOMPARE(p3.ad, p1.ad);
        QCOMPARE(p3.korunacakOnekler, p1.korunacakOnekler);
        QVERIFY(d3.ozet(u"tefekkür"_s, PARMAK_IZI) != ozet1);

        // Notun HLC'si ya da TDV listesi üyeliği değişince de özet değişir.
        const KelimeDizini d4 = kayitli::dizinKur(TamSayfa().ozet(), [](const QString& k) { return u"hlc2:"_s + k; });
        QVERIFY(d4.ozet(u"tefekkür"_s, PARMAK_IZI) != ozet1);
        SozlukOzeti gizli = TamSayfa().ozet();
        gizli.gizliler.insert(u"tefekkur"_s);
        const KelimeDizini d5 = kayitli::dizinKur(gizli, notHlc);
        QVERIFY(!al(d5, u"tefekkür"_s).tdvListesinde);
        QVERIFY(d5.ozet(u"tefekkür"_s, PARMAK_IZI) != ozet1);
    }

    void test_kubbealti_json_gidis_donus()
    {
        KubbealtiOzet o;
        o.id = u"700001"_s;
        o.baslik = u"tefekkür"_s;
        o.arapca = u"تفكّر"_s;
        o.gramer = u"a."_s;
        o.anlamlar = {{1, u"Düşünme."_s}, {2, u"Derin düşünce."_s}};
        const QJsonObject j = kayitli::kubbealtiJson(o);
        const QJsonObject beklenen{
            {u"baslik"_s, u"tefekkür"_s},
            {u"arapca"_s, u"تفكّر"_s},
            {u"anlamlar"_s, QJsonArray{QJsonObject{{u"sira"_s, 1}, {u"metin"_s, u"Düşünme."_s}},
                                       QJsonObject{{u"sira"_s, 2}, {u"metin"_s, u"Derin düşünce."_s}}}}};
        QCOMPARE(j, beklenen);
        const auto k = kayitli::kubbealtiJsondan(j);
        QVERIFY(k);
        QCOMPARE(*k, (KubbealtiKaydi{u"tefekkür"_s, u"تفكّر"_s, {{1, u"Düşünme."_s}, {2, u"Derin düşünce."_s}}}));

        o.arapca.reset();
        o.anlamlar.clear();
        const QJsonObject j2 = kayitli::kubbealtiJson(o);
        QVERIFY(!j2.contains(u"arapca"_s));
        QCOMPARE(j2.value(u"anlamlar"_s), QJsonValue(QJsonArray()));
        QCOMPARE(*kayitli::kubbealtiJsondan(j2), (KubbealtiKaydi{u"tefekkür"_s, std::nullopt, {}}));

        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject()));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{{u"baslik"_s, QString()}, {u"anlamlar"_s, QJsonArray()}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{{u"baslik"_s, 3}, {u"anlamlar"_s, QJsonArray()}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{{u"baslik"_s, u"x"_s}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{{u"baslik"_s, u"x"_s}, {u"anlamlar"_s, QJsonObject()}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{
            {u"baslik"_s, u"x"_s}, {u"anlamlar"_s, QJsonArray{QJsonObject{{u"sira"_s, u"1"_s}, {u"metin"_s, u"a"_s}}}}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{
            {u"baslik"_s, u"x"_s}, {u"arapca"_s, 5}, {u"anlamlar"_s, QJsonArray()}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{{u"baslik"_s, u" \u00A0"_s}, {u"anlamlar"_s, QJsonArray()}}));
        QVERIFY(!kayitli::kubbealtiJsondan(QJsonObject{
            {u"baslik"_s, u"x"_s}, {u"anlamlar"_s, QJsonArray{QJsonObject{{u"sira"_s, 1.5}, {u"metin"_s, u"a"_s}}}}}));
    }

    void test_tdv_temsilcisi_ve_bos_tanim()
    {
        // Bir girdide aynı tdvId'li iki sözcük: temsilci sonBakis'i büyük olan; tanım yalnız boşluksa tanım bloğu yok.
        Sozcuk a = sozcuk(u"tefekkur"_s, u"700001"_s, u"tefekkür"_s, T(1), T(3));
        a.tdvBaslik = u"ESKİ"_s;
        a.tdvTanim = u"eski tanım"_s;
        Sozcuk b = sozcuk(u"tefekkur"_s, u"700002"_s, u"Tefekkür"_s, T(2), T(8));
        b.tdvBaslik = u"TEFEKKÜR"_s;
        b.tdvTanim = u"\u00A0 "_s;
        // Sözcük sırasında önce gelen başka bir madde (ilkBakis küçük): bölümde önce o.
        Sozcuk c = sozcuk(u"tefekkur-2"_s, QString(), u"tefekkür"_s, T(0));
        c.tdvBaslik = u"  "_s;   // yalnız boşluk: gorunen yazılır
        c.tdvTanim = u"İkinci madde."_s;
        auto plan = [](const QList<Sozcuk>& l) {
            const auto g = kayitli::dizinKur(ozetKur(l), notHlc).girdi(u"tefekkür"_s);
            return g ? kayitli::kelimePlani(*g, AnlamKaynagi(), {}, yerEtiketiSahte) : KelimeSayfasiPlani{};
        };
        const KelimeSayfasiPlani p = plan({a, b, c});
        QCOMPARE(anahtarlari(p.okurBloklari), (QStringList{u"bas:tdv"_s, u"tdv:tefekkur-2:baslik"_s,
                                                           u"tdv:tefekkur-2:tanim"_s, u"tdv:tefekkur:baslik"_s}));
        QCOMPARE(metni(p, u"tdv:tefekkur-2:baslik"_s), u"**tefekkür**"_s);
        QCOMPARE(metni(p, u"tdv:tefekkur:baslik"_s), u"**TEFEKKÜR**"_s);
        // Eşit sonBakis: sözcük anahtarı büyük olan (tefekkur|700002) temsilci.
        b.sonBakis = a.sonBakis;
        const KelimeSayfasiPlani p2 = plan({a, b});
        QCOMPARE(metni(p2, u"tdv:tefekkur:baslik"_s), u"**TEFEKKÜR**"_s);
        QVERIFY(!blokBul(p2, u"tdv:tefekkur:tanim"_s));
        // a daha yeni: onun başlık ve tanımı.
        a.sonBakis = T(9);
        const KelimeSayfasiPlani p3 = plan({a, b});
        QCOMPARE(metni(p3, u"tdv:tefekkur:baslik"_s), u"**ESKİ**"_s);
        QCOMPARE(metni(p3, u"tdv:tefekkur:tanim"_s), u"eski tanım"_s);
    }

    void test_kubbealti_kenar_durumlari()
    {
        const Sozcuk s1 = sozcuk(QString(), u"700001"_s, u"sebat"_s, T(0));
        const Sozcuk s2 = sozcuk(u"sebat"_s, u"700099"_s, u"Sebat"_s, T(1));
        const auto g = kayitli::dizinKur(ozetKur({s1, s2}), notHlc).girdi(u"sebat"_s);
        QVERIFY(g);
        const QHash<QString, KubbealtiKaydi> kayitlar{
            {u"700001"_s, KubbealtiKaydi{u" \u00A0"_s, u"\u00A0"_s,
                                         {{1, u"a"_s}, {1, u"b"_s}, {2, u"  "_s}, {3, u"c"_s}, {1, u"d"_s}}}}};
        const KelimeSayfasiPlani p = kayitli::kelimePlani(*g, AnlamKaynagi(), kayitlar, yerEtiketiSahte);
        QCOMPARE(anahtarlari(p.okurBloklari),
                 (QStringList{u"bas:tdv"_s, u"tdv:sebat:baslik"_s, u"bas:kubbealti"_s, u"kub:700001:baslik"_s,
                              u"kub:700001:1"_s, u"kub:700001:1~2"_s, u"kub:700001:3"_s, u"kub:700001:1~3"_s}));
        QCOMPARE(metni(p, u"kub:700001:baslik"_s), u"**sebat**"_s);   // boş başlık → gorunen; boş Arapça eklenmez
        QCOMPARE(metni(p, u"kub:700001:1~2"_s), u"b"_s);
        QCOMPARE(metni(p, u"kub:700001:1~3"_s), u"d"_s);
        QCOMPARE(p.korunacakOnekler, (QSet<QString>{u"kub:700099:"_s, u"bas:notlar"_s}));   // bölüm dolu: başlık korunmaz
    }

    void test_notsuz_sayfa()
    {
        // Not yokken "Notlarım" yazılmaz ama sayfada varsa korunur (altında kullanıcı blokları olabilir; denetim m3).
        TamSayfa t;
        t.notlar.clear();
        const auto g = kayitli::dizinKur(t.ozet(), notHlc).girdi(u"tefekkür"_s);
        QVERIFY(g);
        const KelimeSayfasiPlani p = kayitli::kelimePlani(*g, &TamSayfa::anlamlar, t.kubbealti, yerEtiketiSahte);
        QVERIFY(!blokBul(p, u"bas:notlar"_s));
        QVERIFY(p.notlar.isEmpty());
        QCOMPARE(p.korunacakOnekler, (QSet<QString>{u"kub:700099:"_s, u"bas:notlar"_s}));
    }

    void test_esit_sira_kurallari()
    {
        const Sozcuk nur = sozcuk(u"nur"_s, QString(), u"nur"_s, T(1));
        const Sozcuk ahad = sozcuk(u"ahad"_s, QString(), u"ahad"_s, T(1));
        const QList<Bakis> bakislar{bakis(u"ba"_s, nur, K1, T(1), u"nur"_s), bakis(u"bb"_s, nur, K1, T(1), u"nurun"_s),
                                    bakis(u"bc"_s, ahad, K1, T(1), u"ahad"_s)};
        const KelimeDizini d = kayitli::dizinKur(ozetKur({nur, ahad}, bakislar), notHlc);
        QCOMPARE(d.anahtarlar(), (QStringList{u"ahad"_s, u"nur"_s}));      // eşit ilkBakis: anahtar artan
        QCOMPARE(d.kitaptakiler(K1), (QStringList{u"ahad"_s, u"nur"_s}));  // eşit ilk bakış tarihi: anahtar artan
        const KelimeSayfasiPlani p = kayitli::kelimePlani(al(d, u"nur"_s), AnlamKaynagi(), {}, yerEtiketiSahte);
        QStringList yerler;
        for (const PlanBlogu& b : p.okurBloklari)
            if (b.k.startsWith(u"yer:"_s))
                yerler << b.k;
        QCOMPARE(yerler, (QStringList{u"yer:bb"_s, u"yer:ba"_s}));         // eşit tarih: bakış anahtarı azalan
    }

    void test_ekleme_sirasindan_bagimsiz()
    {
        // Aynı veri ters ekleme sırasıyla ve farklı kapasiteyle: QHash yineleme sırası çıktıya sızmamalı.
        const TamSayfa t;
        const Sozcuk a = sozcuk(u"hakikat"_s, QString(), u"hakikat"_s, T(0), T(5));
        const Sozcuk b = sozcuk(u"hakiki"_s, QString(), u"hakikî"_s, T(0), T(5));
        Sozcuk c = sozcuk(u"ihlas"_s, u"694355"_s, u"ihlâsı"_s, T(3), T(4), TUR_ILGILI);
        c.favori = true;
        const Sozcuk e = sozcuk(u"ihlas"_s, QString(), u"ihlâs"_s, T(2));
        const QList<Sozcuk> sozcukler{t.s1, t.s2, a, b, c, e};
        QList<Bakis> bakislar = t.bakislar;
        bakislar << bakis(u"k1"_s, a, K1, T(5), u"hakikati"_s) << bakis(u"k2"_s, b, K1, T(5), u"hakikati"_s)
                 << bakis(u"k3"_s, b, K2, T(2), u"hakiki"_s) << bakis(u"k4"_s, c, K2, T(2), u"ihlası"_s)
                 << bakis(u"k5"_s, a, K2, T(2), u"hakikat"_s) << bakis(u"k6"_s, e, K1, T(3), u"ihlas"_s);
        QList<SozcukNotu> notlar = t.notlar;
        notlar << notu(u"m1"_s, a, u"x"_s, T(1), T(1)) << notu(u"m2"_s, b, u"y"_s, T(1), T(2))
               << notu(u"m3"_s, a, u"z"_s, T(1), T(1));
        SozlukOzeti o1 = ozetKur(sozcukler, bakislar, notlar);
        SozlukOzeti o2 = ozetKur(sozcukler, bakislar, notlar, true);
        o1.acilislar[u"tdv"_s][u"ihlas"_s] = 1;
        o2.acilislar[u"tdv"_s][u"ihlas"_s] = 1;

        const KelimeDizini d1 = kayitli::dizinKur(o1, notHlc);
        const KelimeDizini d2 = kayitli::dizinKur(o2, notHlc);
        QCOMPARE(d1.anahtarlar(), d2.anahtarlar());
        QCOMPARE(d1.anahtarlar().size(), 5);
        QCOMPARE(d1.kitaptakiler(K1), d2.kitaptakiler(K1));
        QCOMPARE(d1.kitaptakiler(K2), d2.kitaptakiler(K2));
        for (const QString& k : d1.anahtarlar()) {
            const KelimeGirdisi g1 = al(d1, k), g2 = al(d2, k);
            QCOMPARE(g1, g2);
            QCOMPARE(d1.ozet(k, PARMAK_IZI), d2.ozet(k, PARMAK_IZI));
            const KelimeSayfasiPlani p1 = kayitli::kelimePlani(g1, &TamSayfa::anlamlar, t.kubbealti, yerEtiketiSahte);
            const KelimeSayfasiPlani p2 = kayitli::kelimePlani(g2, &TamSayfa::anlamlar, t.kubbealti, yerEtiketiSahte);
            QCOMPARE(p1.okurBloklari, p2.okurBloklari);
            QCOMPARE(p1.ozellikler, p2.ozellikler);
            QCOMPARE(p1.notlar, p2.notlar);
            for (const QString& y : g1.yazilislar)
                QCOMPARE(d1.sayfaAnahtari(y), d2.sayfaAnahtari(y));
            // Tek girdi kurulumu (işleyici yolu) dizindekiyle aynı.
            const auto tek = KelimeDizini::tekGirdi(o2, k, notHlc);
            QVERIFY(tek);
            QCOMPARE(*tek, g1);
        }
        QVERIFY(!KelimeDizini::tekGirdi(o2, u"yok"_s, notHlc));
        QVERIFY(!KelimeDizini::tekGirdi(o2, QString(), notHlc));
    }

    void test_tohumdan_kur()
    {
        // Depo yolu: tohum → SozlukOzeti::kur → notHlc = Depo::kayit(sozcuk_notu, anahtar)->hlc (servisin bağlantısı).
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        const QString yol = dizin.filePath(u"kelam.sqlite"_s);
        QVERIFY(sinama::tohumla(yol, sinama::kelimelerTohumu()));
        Depo depo(yol);
        QVERIFY(depo.ac());
        const SozlukOzeti o = SozlukOzeti::kur(depo);
        // Kayıtsız: tohumun bakış/not anahtarları her koşuda yeni UUID (fikstür kararlı olmazdı).
        const KelimeDizini d = KelimeDizini::kur(o, [&](const QString& k) {
            const auto r = depo.kayit(sozluk_ns::NOT, k);
            return r ? r->hlc : QString();
        });
        const QString tefekkur = katliAnahtar(u"tefekkür"_s);
        QCOMPARE(d.anahtarlar(),
                 (QStringList{u"sebat"_s, u"hikmet"_s, u"ihlas"_s, tefekkur, u"zaman"_s}));   // ilkBakis artan
        QVERIFY(al(d, tefekkur).tdvListesinde);
        QVERIFY(!al(d, u"zaman"_s).tdvListesinde);   // açılmamış ilgili madde
        QVERIFY(!al(d, u"sebat"_s).tdvListesinde);   // yalnız Kubbealtı
        QCOMPARE(al(d, tefekkur).yazilislar, (QSet<QString>{tefekkur, katliAnahtar(u"tefekkürün"_s)}));
        const KelimeGirdisi hikmet = al(d, u"hikmet"_s);
        QCOMPARE(hikmet.notlar.size(), 2);
        QCOMPARE(hikmet.notlar.at(0).not_.metin, u"birinci not"_s);
        QCOMPARE(hikmet.notlar.at(1).not_.metin, u"ikinci not"_s);
        const QString hlc = Hlc::bicim(sinama::gun(2026, 1, 1), 0, sinama::TOHUM_CIHAZI);
        QCOMPARE(hikmet.notlar.at(0).hlc, hlc);
        QCOMPARE(d.kitaptakiler(sinama::TOHUM_KITABI), (QStringList{u"hikmet"_s, u"ihlas"_s, tefekkur, u"zaman"_s}));
        QCOMPARE(al(d, u"ihlas"_s).bakisSayisi, 3);
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiKelimePlan() { return new KelimePlanSinamasi; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(KelimePlanSinamasi)
#endif
#include "tst_anytype_kelime_plan.moc"
