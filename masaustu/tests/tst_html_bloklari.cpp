#include <QtTest>

#include "cekirdek/kulliyat/HtmlBloklari.h"
#include "cekirdek/kulliyat/MetinKurucu.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {
struct Sonuc {
    QList<Blok> bloklar;
    QString metin;
    QSet<QString> dogrulanacak;
};

Sonuc bloklar(const QString& html)
{
    MetinKurucu metin;
    Sonuc sonuc;
    HtmlBloklari h(metin);
    sonuc.bloklar = h.ayristir(html);
    sonuc.dogrulanacak = h.dogrulanacakHedefler();
    sonuc.metin = metin.metin();
    return sonuc;
}

// Bloklardaki dipnot işaretleri (numara olmayan): "metin→hedef".
QStringList isaretler(const Sonuc& s)
{
    QStringList l;
    for (const Blok& b : s.bloklar)
        for (const Parca& p : b.parcalar)
            if (p.tur == ParcaTuru::DipnotIsareti && !p.numara)
                l << p.metin + QStringLiteral("→") + p.hedef;
    return l;
}

QString parcaMetni(const Blok& blok)
{
    QString s;
    for (const Parca& p : blok.parcalar)
        s += p.metin;
    return s;
}
}

class TstHtmlBloklari : public QObject {
    Q_OBJECT
private slots:
    void nbsp_ve_sayisal_varlik()
    {
        const Sonuc s = bloklar(QStringLiteral("<p>a&nbsp;b&#1614;</p>"));
        // Jsoup gibi: &nbsp; U+00A0 olur, boşluğa çevrilmez.
        QCOMPARE(s.metin, QStringLiteral("a bَ"));
        QCOMPARE(s.bloklar.size(), 1);
        QCOMPARE(s.bloklar[0].tur, BlokTuru::Paragraf);
    }

    void onaltilik_varlik_ve_lt_gt()
    {
        QCOMPARE(bloklar(QStringLiteral("<p>&lt;&#x41;&gt;&amp;</p>")).metin, QStringLiteral("<A>&"));
    }

    void p_icinde_div_p_yi_kapatir()
    {
        const html::Agac agac = html::parcala(QStringLiteral("<p>a<div>b</div>c</p>"));
        // p, div, "c" ve eşsiz </p>'nin açtığı boş p: Jsoup'un ağacı.
        QCOMPARE(agac.kokler.size(), 4);
        QCOMPARE(agac.dugum(agac.kokler[0]).ad, QStringLiteral("p"));
        QCOMPARE(agac.dugum(agac.kokler[1]).ad, QStringLiteral("div"));
        QVERIFY(agac.dugum(agac.kokler[2]).metinMi);
        QCOMPARE(agac.dugum(agac.kokler[3]).ad, QStringLiteral("p"));
        QVERIFY(agac.dugum(agac.kokler[3]).cocuklar.isEmpty());

        const Sonuc s = bloklar(QStringLiteral("<p>a<div>b</div>c</p>"));
        QCOMPARE(s.metin, QStringLiteral("abc"));
        QCOMPARE(s.bloklar.size(), 2);
        QCOMPARE(parcaMetni(s.bloklar[0]), QStringLiteral("a"));
        QCOMPARE(parcaMetni(s.bloklar[1]), QStringLiteral("b"));
    }

    void bosluk_dugumleri_metne_girer()
    {
        const Sonuc s = bloklar(QStringLiteral("<p>a</p>\n<p>b</p>"));
        QCOMPARE(s.metin, QStringLiteral("a\nb"));
        QCOMPARE(s.bloklar.size(), 2);
        QCOMPARE(s.bloklar[1].bas(), 2);
    }

    void cr_korunur()
    {
        const html::Agac agac = html::parcala(QStringLiteral("<p>a\r\nb\rc</p>"));
        const html::Dugum& p = agac.dugum(agac.kokler[0]);
        QCOMPARE(agac.dugum(p.cocuklar[0]).metin, QStringLiteral("a\r\nb\rc"));
        // Bölüm metninde CR'ler Kotlin'deki gibi gezici tarafından LF olur.
        QCOMPARE(bloklar(QStringLiteral("<p>a\r\nb\rc</p>")).metin, QStringLiteral("a\nb\nc"));
    }

    void dipnot_baglantisi_hedef_olur()
    {
        const Sonuc s = bloklar(QStringLiteral(
            "<p>x<a href=\"#fn1\" class=\"footnote-link\">1</a></p>"));
        QCOMPARE(s.bloklar.size(), 1);
        const Parca& isaret = s.bloklar[0].parcalar.last();
        QCOMPARE(isaret.metin, QStringLiteral("1"));
        QCOMPARE(isaret.tur, ParcaTuru::DipnotIsareti);
        QCOMPARE(isaret.hedef, QStringLiteral("fn1"));
    }

    void bilinmeyen_varlik_metin_kalir()
    {
        QCOMPARE(bloklar(QStringLiteral("<p>a &foo; b&</p>")).metin, QStringLiteral("a &foo; b&"));
    }

    void br_kapanisi_satir_sonu_olur()
    {
        const Sonuc s = bloklar(QStringLiteral("<p>a<br></br>b</p>"));
        QCOMPARE(s.metin, QStringLiteral("ab"));
        int satirSonu = 0;
        for (const Parca& p : s.bloklar[0].parcalar)
            satirSonu += p.tur == ParcaTuru::SatirSonu;
        QCOMPARE(satirSonu, 2);
    }

    void li_li_yi_kapatir()
    {
        const html::Agac agac = html::parcala(QStringLiteral("<ul><li>a<li>b</ul>"));
        const html::Dugum& ul = agac.dugum(agac.kokler[0]);
        QCOMPARE(ul.cocuklar.size(), 2);
        QCOMPARE(bloklar(QStringLiteral("<ul><li>a<li>b</ul>")).bloklar.size(), 2);
    }

    void bicem_siniflari_ve_basliklar()
    {
        const Sonuc s = bloklar(QStringLiteral(
            "<h3>B</h3><p class=\"Norm-arabic\">ع</p><p class=\"Spot-Siir\"><b>k</b><span class=\"Vurgu\">e</span></p>"));
        QCOMPARE(s.bloklar.size(), 3);
        QCOMPARE(s.bloklar[0].tur, BlokTuru::Baslik);
        QCOMPARE(s.bloklar[0].derinlik, 3);
        QCOMPARE(s.bloklar[0].hiza, Hiza::Orta);
        QCOMPARE(s.bloklar[1].tur, BlokTuru::Arapca);
        QCOMPARE(s.bloklar[1].parcalar[0].tur, ParcaTuru::Arapca);
        QCOMPARE(s.bloklar[2].tur, BlokTuru::Siir);
        QVERIFY(s.bloklar[2].parcalar[0].kalin);
        QVERIFY(s.bloklar[2].parcalar[1].egik);
    }

    void capa_onceki_bloga_duser()
    {
        // Kotlin'deki sıra: öğenin kimliği flush/start'tan önce eklenir; blok öğesinin kendi
        // kimliği bir önceki (yayımlanmış) bloğun çapalarına düşer. Android davranışı korunur.
        const Sonuc s = bloklar(QStringLiteral("<p>a</p><p id=\"x\">b<span id=\"y\">c</span></p>"));
        QCOMPARE(s.bloklar.size(), 2);
        QVERIFY(s.bloklar[0].capalar.contains(QStringLiteral("x")));
        QVERIFY(s.bloklar[1].capalar.contains(QStringLiteral("y")));
        QVERIFY(!s.bloklar[1].capalar.contains(QStringLiteral("x")));
    }

    void ust_duzeyde_satir_ici_ogeler_paragraf_acar()
    {
        const Sonuc s = bloklar(QStringLiteral(" <span>a</span> b<div>c</div>"));
        QCOMPARE(s.metin, QStringLiteral(" a bc"));
        QCOMPARE(s.bloklar.size(), 2);
        QCOMPARE(parcaMetni(s.bloklar[0]), QStringLiteral("a b"));
    }

    void oznitelik_cesitleri()
    {
        const html::Agac agac = html::parcala(QStringLiteral(
            "<P CLASS='x' _idgen data-a=b ID=\"i&amp;j\" class=\"ikinci\">t</P><o:p></o:p><class=calibre1></class=calibre1>"));
        const html::Dugum& p = agac.dugum(agac.kokler[0]);
        QCOMPARE(p.ad, QStringLiteral("p"));
        QCOMPARE(p.oznitelik(u"class"), QStringLiteral("x"));
        QCOMPARE(p.oznitelik(u"data-a"), QStringLiteral("b"));
        QCOMPARE(p.oznitelik(u"id"), QStringLiteral("i&j"));
        QCOMPARE(p.oznitelik(u"yok"), QString());
        QCOMPARE(agac.dugum(agac.kokler[1]).ad, QStringLiteral("o:p"));
        QCOMPARE(agac.dugum(agac.kokler[2]).ad, QStringLiteral("class=calibre1"));
    }

    void atlanan_ogeler_metne_girmez()
    {
        QCOMPARE(bloklar(QStringLiteral("<p>a<img src=x>b<script>var x = '<p>';</script>c</p>")).metin,
                 QStringLiteral("abc"));
    }

    void siniftan_tur_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<BlokTuru>("tur");
        QTest::addColumn<Hiza>("hiza");   // P11: eskiden paragraf sayılan türler paragrafın hizasını korur
        const auto p = [](const char* sinif, const QString& metin = QStringLiteral("metin")) {
            return QStringLiteral("<p class=\"%1\">%2</p>").arg(QString::fromUtf8(sinif), metin);
        };
        const QString arapca = QStringLiteral("«قَالَ اللّٰهُ» (12)");
        const QString karisik = QStringLiteral("قَالَ dedi");
        const auto satir = [](const char* ad, const QString& html, BlokTuru tur, Hiza hiza = Hiza::IkiYana) {
            QTest::newRow(ad) << html << tur << hiza;
        };
        satir("h2", QStringLiteral("<h2>metin</h2>"), BlokTuru::Baslik, Hiza::Orta);
        satir("Baslik-konu", p("Baslik-konu"), BlokTuru::Baslik, Hiza::Orta);
        satir("x4-ba-l-k", p("x4-ba-l-k"), BlokTuru::Baslik, Hiza::Orta);
        satir("Baslik-siir", p("Baslik-siir"), BlokTuru::Baslik, Hiza::Orta);
        satir("Bd__Dipnot", p("Bd__Dipnot"), BlokTuru::Dipnot);
        satir("dip-siir", p("dip-siir"), BlokTuru::Dipnot);
        satir("Normal-Farsca", p("Normal-Farsca", arapca), BlokTuru::Farsca);
        satir("xml:lang=fa-IR", QStringLiteral("<p class=\"Normal\" xml:lang=\"fa-IR\">%1</p>").arg(arapca), BlokTuru::Farsca);
        satir("lang=fa", QStringLiteral("<p lang=\"fa\">%1</p>").arg(arapca), BlokTuru::Farsca);
        satir("Sureyya__Norm_arabic", p("Sureyya__Norm_arabic", karisik), BlokTuru::Arapca);
        satir("Normal-Arabic-Siir", p("Normal-Arabic-Siir", karisik), BlokTuru::Arapca);
        satir("Spot-Siir", p("Spot-Siir"), BlokTuru::Siir, Hiza::Orta);
        satir("Norm-Siir", p("Norm-Siir"), BlokTuru::Siir);
        satir("Bd__Siir_2", p("Bd__Siir_2"), BlokTuru::Siir);
        satir("x-iir1", p("x-iir1"), BlokTuru::Siir);
        satir("Takdim-isim", p("Takdim-isim"), BlokTuru::Imza);
        satir("Bd__Takdim_isim", p("Bd__Takdim_isim"), BlokTuru::Imza);
        satir("bibliyografya", p("bibliyografya"), BlokTuru::Kaynakca);
        satir("_3_İndeks_Bibliyografya", p("_3_İndeks_Bibliyografya_bibliyografya_KZT2"), BlokTuru::Kaynakca);
        satir("li", QStringLiteral("<ul><li class=\"bulleted\">metin</li></ul>"), BlokTuru::Liste);
        satir("bütün harfleri Arapça Normal", p("Normal", arapca), BlokTuru::Arapca);
        satir("uzatmalı Arapça", p("Norm", QStringLiteral("بِسْـــمِ اللّٰهِ")), BlokTuru::Arapca);
        satir("Arapça söz ve dipnot işareti",
              p("Norm", arapca + QStringLiteral("<a href=\"#n\" class=\"footnote-link\">a</a>")), BlokTuru::Arapca);
        satir("bütün harfleri Arapça Spot-Siir", p("Spot-Siir", arapca), BlokTuru::Arapca, Hiza::Orta);
        satir("bütün harfleri Arapça Norm-Siir", p("Norm-Siir", arapca), BlokTuru::Arapca);
        satir("karışık Normal", p("Normal", karisik), BlokTuru::Paragraf);
        satir("karışık Norm-Siir", p("Norm-Siir", karisik), BlokTuru::Siir);
        satir("harfsiz Normal", p("Normal", QStringLiteral("* * * 12")), BlokTuru::Paragraf);
        satir("Normal", p("Normal"), BlokTuru::Paragraf);
    }

    void siniftan_tur()
    {
        QFETCH(QString, html);
        const Sonuc s = bloklar(html);
        QCOMPARE(s.bloklar.size(), 1);
        QTEST(s.bloklar[0].tur, "tur");
        QTEST(s.bloklar[0].hiza, "hiza");
    }

    void italik_ve_kalin_siniflari_data()
    {
        QTest::addColumn<QString>("sinif");
        QTest::addColumn<bool>("egik");
        QTest::addColumn<bool>("kalin");
        QTest::newRow("ITALIC") << QStringLiteral("ITALIC") << true << false;
        QTest::newRow("Sureyya__italic") << QStringLiteral("Sureyya__italic") << true << false;
        QTest::newRow("Bd__italik") << QStringLiteral("Bd__italik") << true << false;
        QTest::newRow("Vurgu") << QStringLiteral("Vurgu") << true << false;
        // "İtalik"in kaynakta bozuk yazılmış hâlleri (herkul.org bunları vurgulu gösterir).
        QTest::newRow("x-talik") << QStringLiteral("x-talik") << true << false;
        QTest::newRow("Metin--talic") << QStringLiteral("Metin--talic") << true << false;
        QTest::newRow("_bold_italik") << QStringLiteral("_bold_italik") << true << true;
        QTest::newRow("Bold") << QStringLiteral("Bold") << false << true;
        QTest::newRow("biblio_bold") << QStringLiteral("biblio_bold") << false << true;
        QTest::newRow("char-style-override1") << QStringLiteral("char-style-override1") << false << false;
    }

    void italik_ve_kalin_siniflari()
    {
        QFETCH(QString, sinif);
        const Sonuc s = bloklar(QStringLiteral("<p>a<span class=\"%1\">b</span></p>").arg(sinif));
        QCOMPARE(s.bloklar.size(), 1);
        QCOMPARE(s.bloklar[0].parcalar.size(), 2);
        QVERIFY(!s.bloklar[0].parcalar[0].egik && !s.bloklar[0].parcalar[0].kalin);
        QTEST(s.bloklar[0].parcalar[1].egik, "egik");
        QTEST(s.bloklar[0].parcalar[1].kalin, "kalin");
    }

    void siir_satir_sonlari()
    {
        // Kaynaktaki <br class="calibre1"> bozulup <class=calibre1> öğesi olmuş.
        for (const QString& html : {QStringLiteral("<p class=\"Norm-Siir\">a<class=calibre1></class=calibre1>b</p>"),
                                    QStringLiteral("<p class=\"Norm-Siir\">a<class=calibre11>b</class=calibre11></p>")}) {
            const Sonuc s = bloklar(html);
            QCOMPARE(s.metin, QStringLiteral("ab"));
            QCOMPARE(s.bloklar.size(), 1);
            QCOMPARE(s.bloklar[0].tur, BlokTuru::Siir);
            const QList<Parca>& p = s.bloklar[0].parcalar;
            QCOMPARE(p.size(), 3);
            QCOMPARE(p[0].metin, QStringLiteral("a"));
            QCOMPARE(p[1].tur, ParcaTuru::SatirSonu);
            QCOMPARE(p[1].bas, 1);
            QCOMPARE(p[2].metin, QStringLiteral("b"));
            QCOMPARE(p[2].bas, 1);
        }
        // Blok dışında satır sonu yok, metin de yok (<br> gibi).
        QCOMPARE(bloklar(QStringLiteral("<p>a</p><class=calibre1></class=calibre1><p>b</p>")).bloklar.size(), 2);
    }

    void dipnot_numarasi_data()
    {
        QTest::addColumn<QString>("icerik");
        QTest::addColumn<QStringList>("numaralar");
        QTest::addColumn<ParcaTuru>("tur");
        const auto satir = [](const char* ad, const char* icerik, const QStringList& numaralar,
                              ParcaTuru tur = ParcaTuru::Metin) {
            QTest::newRow(ad) << QString::fromUtf8(icerik) << numaralar << tur;
        };
        satir("footnote-anchor", "<a class=\"footnote-anchor\" href=\"#f-1-backlink\" id=\"f-1\">1</a> Bakara, 2/3.",
              {QStringLiteral("1")});
        satir("_idFootnoteAnchor",
              " <span class=\"Bd__Dipnot-Başvurusu\"><a class=\"_idFootnoteAnchor _idGenColorInherit\" href=\"#f-2-backlink\">12</a></span> Bakara.",
              {QStringLiteral("12")});
        satir("footnote-link", "<a class=\"footnote-link\" href=\"#f-3-backlink\" id=\"f-3\">3</a>İçtihadî meseleler",
              {QStringLiteral("3")}, ParcaTuru::DipnotIsareti);
        satir("not içindeki ikinci bağlantı numara değil",
              "<a class=\"footnote-anchor\" href=\"#f-4-backlink\">4</a> Bkz.<a class=\"footnote-link\" href=\"#f-5\">5</a>",
              {QStringLiteral("4")});
        satir("yazıyla başlayan devam", "sûresi, 2/23.<a class=\"footnote-anchor\" href=\"#f-6-backlink\">6</a> Âl-i İmrân", {});
        satir("kaynak sayısıyla başlayan devam", "<span class=\"char-style-override1\">8/170.</span>", {});
        satir("sınıfsız bağlantı", "<a href=\"#x\">7</a> metin", {});
    }

    void dipnot_numarasi()
    {
        QFETCH(QString, icerik);
        QFETCH(QStringList, numaralar);
        const Sonuc s = bloklar(QStringLiteral("<p class=\"Dipnot\">%1</p>").arg(icerik));
        QCOMPARE(s.bloklar.size(), 1);
        QStringList bulunan;
        for (const Parca& p : s.bloklar[0].parcalar) {
            if (p.numara) {
                bulunan << p.metin;
                QTEST(p.tur, "tur");
            }
        }
        QCOMPARE(bulunan, numaralar);
        // Gövdedeki işaret numara değildir.
        const Sonuc govde = bloklar(QStringLiteral("<p>%1</p>").arg(icerik));
        for (const Parca& p : govde.bloklar[0].parcalar)
            QVERIFY(!p.numara);
    }

    // Görev 9 (O14): InDesign, Kırık Testi 19, Word ve Calibre işaretleri; hedef '#'ten sonrasıdır. Geri bağlantılar
    // (notun içindeki numara) işaret olmaz. Yeni biçimlerin hedefleri doğrulanacaktır: bölümde notu bulunmazsa düz yazı
    // kalır (Kulliyat); bugünkü footnote-link işaretleri doğrulanmaz.
    void yeni_isaret_bicimleri_data()
    {
        QTest::addColumn<QString>("icerik");
        QTest::addColumn<QStringList>("beklenen");
        QTest::newRow("InDesign") << u"<span class=\"_Dipnot-Başvurusu\"><a class=\"_idFootnoteLink\" href=\"#footnote-206-2\" id=\"footnote-206-2-backlink\">2</a></span>"_s
                                  << QStringList{u"2→footnote-206-2"_s};
        QTest::newRow("Kırık Testi 19") << u"<span id=\"footnote-001-backlink\"><a class=\"_idFootnoteLink\" _idgencolorinherit href=\"Kirik_Testi-19__ePub-3.xhtml#footnote-001\">1</a></span>"_s
                                        << QStringList{u"1→footnote-001"_s};
        QTest::newRow("Word ftn") << u"<a href=\"#_ftn12\" name=\"_ftnref12\"><sup>[12]</sup></a>"_s << QStringList{u"[12]→_ftn12"_s};
        QTest::newRow("Word edn") << u"<a href=\"#_edn3\" name=\"_ednref3\"><sup>[iii]</sup></a>"_s << QStringList{u"[iii]→_edn3"_s};
        QTest::newRow("Calibre dipnotlar") << u"<a class=\"calibre4\" href=\"#dipnotlar8\" id=\"_dipnotlar8\"><sup class=\"calibre5\">[8]</sup></a>"_s
                                           << QStringList{u"[8]→dipnotlar8"_s};
        QTest::newRow("Calibre footnote") << u"<span class=\"Dipnot-Ba-vurusu1\"><a class=\"calibre3\" href=\"#footnote-207-2\" id=\"footnote-207-2-backlink\">2</a></span>"_s
                                          << QStringList{u"2→footnote-207-2"_s};
        QTest::newRow("Calibre default") << u"<sup class=\"calibre4\"><a class=\"calibre5\" href=\"#default551\" id=\"_default551\"><sup class=\"calibre6\">[1]</sup></a></sup>"_s
                                         << QStringList{u"[1]→default551"_s};
        QTest::newRow("ters sınıflı") << u"<a class=\"footnote-anchor\" href=\"#footnote-196-1\" id=\"footnote-196-1-backlink\">1</a>"_s
                                      << QStringList{u"1→footnote-196-1"_s};
        // Geri bağlantılar ve dipnot olmayan bağlar.
        QTest::newRow("InDesign geri") << u"<a class=\"_idFootnoteAnchor\" href=\"#footnote-206-2-backlink\">2</a>"_s << QStringList{};
        QTest::newRow("KT19 geri") << u"<a class=\"_idFootnoteAnchor\" href=\"K-3.xhtml#footnote-001-backlink\">1</a>"_s << QStringList{};
        QTest::newRow("Word geri") << u"<a href=\"#_ftnref5\" name=\"_ftn5\">[5]</a>"_s << QStringList{};
        QTest::newRow("Word edn geri") << u"<a href=\"#_ednref5\" name=\"_edn5\">[5]</a>"_s << QStringList{};
        QTest::newRow("Calibre geri") << u"<a class=\"calibre9\" href=\"#_dipnotlar1\" id=\"dipnotlar1\">[1.]</a>"_s << QStringList{};
        QTest::newRow("Calibre default geri") << u"<a class=\"calibre5\" href=\"#_default551\" id=\"default551\">[1]</a>"_s << QStringList{};
        QTest::newRow("dizin işareti") << u"<a href=\"#_idIndexMarker012\">x</a>"_s << QStringList{};
        QTest::newRow("dış bağ") << u"<a href=\"https://onlinepirlanta.com/a/\">x</a>"_s << QStringList{};
    }
    void yeni_isaret_bicimleri()
    {
        QFETCH(QString, icerik);
        QFETCH(QStringList, beklenen);
        const Sonuc s = bloklar(u"<p>derindir.\u201d"_s + icerik + u" dedi.</p>"_s);
        QCOMPARE(isaretler(s), beklenen);
        QSet<QString> hedefler;
        for (const QString& i : beklenen)
            hedefler << i.section(u"→"_s, 1);
        QCOMPARE(s.dogrulanacak, hedefler);
        // Metin değişmez: işaretin yazısı bölüm metninde aynen durur.
        QVERIFY(s.metin.startsWith(u"derindir.\u201d"_s));
        QVERIFY(s.metin.endsWith(u" dedi."_s));
    }

    void bugunku_isaretler_dogrulanmaz()
    {
        const Sonuc s = bloklar(u"<p>x<a href=\"#fn1\" class=\"footnote-link\">1</a><a role=\"doc-noteref\" href=\"#fn2\">2</a></p>"_s);
        QCOMPARE(isaretler(s), (QStringList{u"1→fn1"_s, u"2→fn2"_s}));
        QVERIFY(s.dogrulanacak.isEmpty());
    }

    // InDesign'da not kimliği notun önündeki boş (ya da yalnız metinsiz öğe taşıyan) _idFootnote div'indedir. Kimlik
    // sonraki bloğun notCapalari'na, bloğun başı ofsetiyle yazılır; capalar (Android'in anchors'ı) eskisi gibi. KT14'te not div'in içindedir: yine içindeki ilk bloğa.
    void indesign_not_kimligi_sonraki_bloga()
    {
        const Sonuc s = bloklar(
            u"<p class=\"_Norm\">Gövde.</p>\n<div class=\"_idFootnotes\">\n</div>\n"
            "<div class=\"_idFootnote\" id=\"footnote-206-2\">\n</div>\n"
            "<p class=\"_Dipnot\"><a class=\"_idFootnoteAnchor\" href=\"#footnote-206-2-backlink\">2</a><span> </span>Âl-i İmrân, 3/173.</p>\n"
            "<div class=\"_idFootnote\" epub:type=\"footnote\" id=\"footnote-206-3\"><a id=\"GBS.0192.03\"></a></div>\n"
            "<p class=\"_Dipnot\"><a class=\"_idFootnoteAnchor\" href=\"#footnote-206-3-backlink\">3</a> Bakara, 2/1.</p>\n"
            "<div id=\"footnote-165\" class=\"_idFootnote\">\n<p class=\"Dipnot\"><a class=\"_idFootnoteAnchor\" href=\"#footnote-165-backlink\">4</a>\tEnfâl, 8/60.</p>\n</div>"_s);
        QCOMPARE(s.bloklar.size(), 4);
        // capalar değişmez: kimlik önceki bloğa düşer; önceki blok yazısız (_idFootnotes) ise hiçbir bloğa.
        for (const Blok& b : s.bloklar)
            QVERIFY(!b.capalar.contains(u"footnote-206-2"_s));
        QVERIFY(s.bloklar[1].capalar.contains(u"footnote-206-3"_s));
        QVERIFY(s.bloklar[2].capalar.contains(u"footnote-165"_s));
        QVERIFY(s.bloklar[0].notCapalari.isEmpty());
        for (int i = 1; i <= 3; ++i) {
            QCOMPARE(s.bloklar[i].notCapalari.size(), 1);
            QCOMPARE(s.bloklar[i].notCapalari.cbegin().value(), s.bloklar[i].bas());
        }
        QVERIFY(s.bloklar[1].notCapalari.contains(u"footnote-206-2"_s));
        QVERIFY(s.bloklar[2].notCapalari.contains(u"footnote-206-3"_s));
        QVERIFY(s.bloklar[3].notCapalari.contains(u"footnote-165"_s));
        // _idFootnotes (çoğul) kapsayıcıdır, not kimliği değil.
        for (const Blok& b : s.bloklar)
            QVERIFY(!b.notCapalari.contains(QString()));
    }

    // Word: bir Notice bloğunda birden çok not; her _ftnN/_ednN çapası notun bloktaki başıdır (geri bağlantının yazısı).
    void word_notlari_tek_blokta()
    {
        const Sonuc s = bloklar(
            u"<p class=\"notice\">121, ahkâm 21.<br></br><a href=\"#_ftnref5\" name=\"_ftn5\">[5]</a> Buhârî, rikak 41.<br></br>"
            "<a href=\"#_ftnref6\" name=\"_ftn6\">[6]</a> Buhârî, tevhîd 15.<br></br><a href=\"#_ednref1\" name=\"_edn1\">[i]</a> Son.</p>"_s);
        QCOMPARE(s.bloklar.size(), 1);
        const Blok& b = s.bloklar[0];
        QCOMPARE(b.notCapalari.size(), 3);
        QCOMPARE(s.metin.mid(b.notCapalari.value(u"_ftn5"_s), 3), u"[5]"_s);
        QCOMPARE(s.metin.mid(b.notCapalari.value(u"_ftn6"_s), 3), u"[6]"_s);
        QCOMPARE(s.metin.mid(b.notCapalari.value(u"_edn1"_s), 3), u"[i]"_s);
        // capalar eskisi gibi
        QVERIFY(b.capalar.contains(u"_ftn5"_s));
        QVERIFY(b.capalar.contains(u"_ftn6"_s));
        QVERIFY(isaretler(s).isEmpty());
    }

    void verisi_olmayan_turler()
    {
        QCOMPARE(bloklar(QStringLiteral("<p class=\"Soru\">metin</p>")).bloklar[0].tur, BlokTuru::Paragraf);

        const Sonuc alinti = bloklar(QStringLiteral("<blockquote>\n<p>a<br></br>b</p>\n</blockquote><p>c</p>"));
        QCOMPARE(alinti.bloklar.size(), 2);
        QCOMPARE(alinti.bloklar[0].tur, BlokTuru::Siir);
        QCOMPARE(alinti.bloklar[0].hiza, Hiza::IkiYana);
        QCOMPARE(alinti.bloklar[1].tur, BlokTuru::Paragraf);

        const Sonuc ayrac = bloklar(QStringLiteral("<p>a</p><hr class=\"HorizontalRule-1\"/><p>b</p>"));
        QCOMPARE(ayrac.metin, QStringLiteral("ab"));
        QCOMPARE(ayrac.bloklar.size(), 2);
    }
};

QTEST_GUILESS_MAIN(TstHtmlBloklari)
#include "tst_html_bloklari.moc"
