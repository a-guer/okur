// Not içeriği (Task 6), motorsuz: NotBloklari biçim çevirisi ve NotEsitleyici'nin iki yönlü eşitlemesi (sahte sayfa, gerçek
// Depo). Gerçek motor: tst_anytype_not_motor.

#include <QJsonDocument>
#include <QtTest>

#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretYazici.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SahteSayfa.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTemporaryDir>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
using namespace kelam::anytype::ortak;

namespace {

// Kurucular (Ortam, blok, par, T0, CIHAZ, tarih, eskiBaslik) ve kayıtlı eşitleme: yardimci/OrtakSenaryo.h.

// Yazma kapısı işin ortasında kapanabilen çekme (`izin` her soruda yeniden çağrılır); çekme izni hep sürer (A2-35).
bool cekKapiyla(Ortam& o, std::function<bool()> izin)
{
    NotEsitleyici::Baglam b = NotEsitleyici::depoBaglami(o.depo, o.hlc);
    b.yazimIzni = std::move(izin);
    b.yerelSurebilir = [] { return true; };
    b.saat = [&o] { return o.saat; };
    b.cihazAdi = u"masa_ustu"_s;
    b.defter = defteri(o.s);
    o.hata.clear();
    return NotEsitleyici(b).esitle(o.s, {}, &o.sonuc, &o.hata);
}

}  // namespace

class TstAnytypeNot : public QObject {
    Q_OBJECT

private slots:
    // ---- NotBloklari ----
    void test_gidis_donus_data()   // satırlar: OrtakSenaryo.h gidisDonusSatirlari (not_bloklari.json da)
    {
        QTest::addColumn<QString>("metin");
        QTest::addColumn<QString>("tur");
        QTest::addColumn<QString>("yazi");
        for (const GidisDonus& g : gidisDonusSatirlari()) QTest::newRow(g.ad) << g.metin << g.tur << g.yazi;
    }
    void test_gidis_donus()
    {
        QFETCH(QString, metin);
        QFETCH(QString, tur);
        QFETCH(QString, yazi);
        const QJsonArray b = NotBloklari::bloklar(metin);
        QCOMPARE(b.size(), 1);
        QCOMPARE(b[0].toObject().value(u"type"_s).toString(), tur);
        QCOMPARE(b[0].toObject().value(u"text"_s).toString(), yazi);
        if (tur == u"checkbox"_s) QCOMPARE(b[0].toObject().value(u"checked"_s).toBool(), metin.startsWith(u"[x]"_s));
        QCOMPARE(NotBloklari::metin(b).value_or(u"<yok>"_s), metin);
    }

    void test_cok_satir_gidis_donus()
    {
        const QString m = COK_SATIRLI_NOT;
        const QJsonArray b = NotBloklari::bloklar(m);
        QCOMPARE(b.size(), 8);
        QCOMPARE(NotBloklari::metin(b).value_or(QString()), m);
        QCOMPARE(NotBloklari::duzMetin(b), u"Ders\n\nbir\niki\nbitti\nsöz\nilk\nson satır"_s);
    }

    void test_rastgele_metin_kaybolmaz()
    {
        // Özel karakterlerden rastgele satırlar: blok → metin → blok aynı blokları verir, düz metin de aynıdır.
        const QString harfler = u"**__ab  <[]`~\\-1.#>&u/"_s;
        QRandomGenerator r(20261216);
        for (int i = 0; i < 20000; ++i) {
            QString m;
            const int n = r.bounded(1, 14);
            for (int k = 0; k < n; ++k) m += harfler[r.bounded(int(harfler.size()))];
            const QJsonArray b = NotBloklari::bloklar(m);
            const auto geri = NotBloklari::metin(b);
            QVERIFY2(geri, qPrintable(m));
            QVERIFY2(NotBloklari::bloklar(*geri) == b, qPrintable(m + u" → "_s + *geri));
            QCOMPARE(NotBloklari::duzMetin(NotBloklari::bloklar(*geri)), NotBloklari::duzMetin(b));
        }
    }

    void test_temsil_edilemeyen_data()   // OrtakSenaryo.h temsilEdilemeyenSatirlar
    {
        QTest::addColumn<QJsonArray>("bloklar");
        for (const auto& [ad, b] : temsilEdilemeyenSatirlar()) QTest::newRow(ad) << b;
    }
    void test_temsil_edilemeyen()
    {
        QFETCH(QJsonArray, bloklar);
        QVERIFY(!NotBloklari::metin(bloklar).has_value());
    }

    void test_duz_metin_isaretsiz()
    {
        QCOMPARE(NotBloklari::duzMetin(QJsonArray{
                     par(u"bir <font color=\"red\">**iki**</font> <u>üç</u> [dört](https://a.b/c_(d)) `beş*` ~~altı~~ a\\_b \\<u>"_s)}),
            u"bir iki üç dört beş* altı a_b <u>"_s);
        // Yazısız blok not.note'u boşaltmaz.
        QCOMPARE(NotBloklari::duzMetin(QJsonArray{QJsonObject{{u"type"_s, u"image"_s}}}), u"[resim]"_s);
        QCOMPARE(NotBloklari::duzMetin(NotBloklari::duzMetinden(u" a*b_\n\n# c "_s)), u"a*b_\n# c"_s);
    }

    // P28: salt okunur görünüm ve pano. Yazı kaçışlı, işaretler biçim olur, listeler tek listede.
    void test_html()
    {
        const QJsonArray b = NotBloklari::bloklar(HTML_NOTU);
        QCOMPARE(NotBloklari::html(b),
            u"<h2>Baş &lt;lık&gt;</h2><p><b>Kalın <i>iç</i></b> &amp; yazı</p><ul><li>bir</li><li>iki</li></ul><p></p>"
            "<ol><li>ilk</li><li>son</li></ol><blockquote>söz</blockquote><p>☐ yap</p><p>☑ bitti</p><p>2 * 3</p>"_s);
        QCOMPARE(NotBloklari::gorunenMetin(b),
            u"Baş <lık>\nKalın iç & yazı\n• bir\n• iki\n\n1. ilk\n2. son\nsöz\n☐ yap\n☑ bitti\n2 * 3"_s);
    }

    void test_ozet_normal()
    {
        const QString o = NotBloklari::ozet(QJsonArray{par(u"a\\_b \\~ c"_s), blok(u"checkbox"_s, u"x"_s, {{u"checked"_s, false}})});
        QCOMPARE(o.size(), 16);
        // Kimlik, girinti kökü, hiza, gereksiz kaçış ve yazılmayan varsayılan sayılmaz.
        QCOMPARE(NotBloklari::ozet(QJsonArray{blok(u"paragraph"_s, u"a_b ~ c"_s, {{u"id"_s, u"b1"_s}, {u"indent"_s, 2}, {u"align"_s, u"left"_s}}),
                     blok(u"checkbox"_s, u"x"_s, {{u"id"_s, u"b2"_s}, {u"indent"_s, 2}})}),
            o);
        const QJsonArray a{par(u"a"_s)};
        for (const QJsonArray& b : {QJsonArray{par(u"b"_s)}, QJsonArray{blok(u"quote"_s, u"a"_s)}, QJsonArray{par(u"**a**"_s)},
                 QJsonArray{par(u"a"_s), par(QString())}, QJsonArray{blok(u"paragraph"_s, u"a"_s, {{u"color"_s, u"red"_s}})}})
            QVERIFY(NotBloklari::ozet(a) != NotBloklari::ozet(b));
        QVERIFY(NotBloklari::ozet(QJsonArray{blok(u"checkbox"_s, u"x"_s, {{u"checked"_s, true}})})
            != NotBloklari::ozet(QJsonArray{blok(u"checkbox"_s, u"x"_s)}));
    }

    // ---- NotEsitleyici ----
    void test_karar()
    {
        using K = NotEsitleyici::Karar;
        const QJsonArray eski{par(u"a"_s)}, yeni{par(u"b"_s)};
        const EslemeKaydi::Not k{{u"b1"_s}, NotBloklari::ozet(eski), T0, Hlc::bicim(T0, 0, CIHAZ)};
        OkurNotu ayni, degisen;
        ayni.hlc = k.hlc;
        degisen.hlc = Hlc::bicim(T0 + 5000, 0, CIHAZ);
        QCOMPARE(NotEsitleyici::karar(ayni, k, eski, T0 + 9000), K::Degismedi);
        QCOMPARE(NotEsitleyici::karar(degisen, k, eski, T0 + 9000), K::YalnizOkur);
        QCOMPARE(NotEsitleyici::karar(ayni, k, yeni, T0 + 1000), K::YalnizAnytype);
        QCOMPARE(NotEsitleyici::karar(degisen, k, yeni, T0 + 1000), K::Ikisi_OkurYeni);
        QCOMPARE(NotEsitleyici::karar(degisen, k, yeni, T0 + 9000), K::Ikisi_AnytypeYeni);
    }

    void test_surum_blogu_bicimi()
    {
        const qint64 t = QDateTime(QDate(2026, 12, 16), QTime(9, 5)).toMSecsSinceEpoch();
        const QJsonArray b = NotEsitleyici::surumBloklari(u"Önceki sürüm"_s, u"masa_ustu"_s, t,
            QJsonArray{blok(u"checkbox"_s, u"**iş**"_s, {{u"id"_s, u"x"_s}, {u"checked"_s, true}, {u"indent"_s, 2}}),
                blok(u"paragraph"_s, u"alt"_s, {{u"indent"_s, 3}})});
        QCOMPARE(b, (QJsonArray{par(u"<font color=\"grey\">Önceki sürüm · masa\\_ustu · 16 Ara 2026 09:05</font>"_s),
                        blok(u"checkbox"_s, u"**iş**"_s, {{u"checked"_s, true}, {u"relative_indent"_s, 1}}),
                        blok(u"paragraph"_s, u"alt"_s, {{u"relative_indent"_s, 2}})}));
    }

    void test_anytypeta_degisen_okura_yazilir_ve_yankilanmaz()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        o.anytypetaYaz(id[1], {{u"text"_s, u"iki **yeni**"_s}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        const QString onceki = o.not_(N1).hlc;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"bir\niki yeni"_s);
        QCOMPARE(o.sonuc.degisen, QStringList{N1});
        QVERIFY(o.not_(N1).hlc > onceki);
        QCOMPARE(o.not_(N1).doc->value(u"selectedText"_s).toString(), u"alıntı"_s);
        QCOMPARE(o.s.kayit().notlar[N1].hlc, o.not_(N1).hlc);
        QCOMPARE(o.s.yamalar.size(), 1);   // yalnız kayıt
        QCOMPARE(o.s.yamalar[0].size(), 1);
        QCOMPARE(o.s.metni(id[1]), u"iki **yeni**"_s);
        // 8c düzeltme turu 1 (M2): yazıyı Anytype yazdı; Defter'in işareti bunu ve Anytype'taki değişme zamanını gösterir.
        QCOMPARE(anytype::defter_kaydi::anytypeYazdi(o.depo, N1), std::optional<qint64>(T0 + SAAT));
        // Aynı özet ikinci kez: hiçbir yazım yok.
        const int once = o.yazim();
        const QString damga = o.not_(N1).hlc;
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.not_(N1).hlc, damga);
        QVERIFY(o.sonuc.degisen.isEmpty());
    }

    void test_okurda_duzenlenen_yalniz_farkiyla_yazilir()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, NotBloklari::bloklar(u"# Ders\n- bir\n- iki\nson"_s));
        const QString kullanici = o.ekle(par(u"Benim satırım"_s));
        const QString yeni = u"# Ders\n- bir\n- araya **giren**\n[x] iki\nson"_s;
        o.saat = T0 + SAAT;
        const QString damga = o.okurdaYaz(N1, NotBloklari::duzMetin(NotBloklari::bloklar(yeni)), o.saat);
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, yeni}), qPrintable(o.hata));
        QCOMPARE(o.govde(), (QStringList{u"0|heading_1|Ders"_s, u"0|bulleted_list_item|bir"_s,
                                u"0|bulleted_list_item|araya **giren**"_s, u"0|checkbox|iki"_s, u"0|paragraph|son"_s,
                                u"0|paragraph|Benim satırım"_s}));
        const EslemeKaydi::Not k = o.s.kayit().notlar[N1];
        QCOMPARE(k.bloklar.size(), 5);
        QCOMPARE(k.bloklar[0], id[0]);   // değişmeyen satırların kimliği durur
        QCOMPARE(k.bloklar[1], id[1]);
        QCOMPARE(k.bloklar[4], id[3]);
        QVERIFY(!k.bloklar.contains(kullanici));
        QCOMPARE(k.hlc, damga);
        QCOMPARE(o.s.defter.value(u"notyazim"_s), QString());
        // Aynı iş yeniden ve tarama: yazım yok.
        const int once = o.yazim();
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, yeni}));
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.not_(N1).hlc, damga);
        // Onay kutusu başka türe döner (motor kalan `checked`i reddeder).
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"# Ders\n- bir\n- araya **giren**\n- iki\nson"_s}), qPrintable(o.hata));
        QCOMPARE(o.govde()[3], u"0|bulleted_list_item|iki"_s);
        // Yalnız biçim değişince de (not.note aynı) yazılır; satır silinince blok gider.
        o.okurdaYaz(N1, u"Ders\nbir\nson"_s, o.saat + 1000);
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"# Ders\n- **bir**\nson"_s}));
        QCOMPARE(o.govde(), (QStringList{u"0|heading_1|Ders"_s, u"0|bulleted_list_item|**bir**"_s, u"0|paragraph|son"_s,
                                u"0|paragraph|Benim satırım"_s}));
    }

    void test_cakismada_okur_yeni()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.ekle(par(u"Benim satırım"_s));
        o.anytypetaYaz(id[0], {{u"text"_s, u"**anytype** yazısı"_s}}, T0 + SAAT);
        o.okurdaYaz(N1, u"okur yazısı"_s, T0 + 2 * SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"- okur yazısı"_s}), qPrintable(o.hata));
        const QStringList beklenen{u"0|bulleted_list_item|okur yazısı"_s, eskiBaslik(u"Anytype"_s, T0 + SAAT),
            u"1|paragraph|**anytype** yazısı"_s, u"0|paragraph|Benim satırım"_s};
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.notMetni(), u"okur yazısı"_s);
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, id);   // önceki sürüm bloğu kayda girmez
        // Defter sürümü notun altında gösterir (P25): başlığı ve metni geri okunan hâlinden.
        QCOMPARE(o.sonuc.surumler.value(N1),
            (QList<NotEsitleyici::SurumBlogu>{{u"Önceki sürüm · Anytype · "_s + tarih(T0 + SAAT), u"**anytype** yazısı"_s}}));
        // Art arda eşitlemede yeni değişiklik sayılmaz, çoğalmaz.
        const int once = o.yazim();
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            o.s.degisme = o.saat;
            QVERIFY(o.esitle());
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"- okur yazısı"_s}));
        }
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.govde(), beklenen);
    }

    // İki taraf da son ortak hâlin sonuna yalnız satır eklemiş (`kayit.ozet` kanıtlar): çakışma değildir, ikisi de zaman
    // sırasıyla kalır ve sürüm bloğu yazılmaz.
    void iki_taraf_da_ekledi_ikisi_de_durur_data()
    {
        QTest::addColumn<bool>("okurYeni");
        QTest::addColumn<bool>("bicimli");   // Defter'den gelen iş; değilse telefonun düz metni
        QTest::newRow("Okur yeni, Defter") << true << true;
        QTest::newRow("Anytype yeni, Defter") << false << true;
        QTest::newRow("Okur yeni, telefon") << true << false;
        QTest::newRow("Anytype yeni, telefon") << false << false;
    }
    void iki_taraf_da_ekledi_ikisi_de_durur()
    {
        QFETCH(bool, okurYeni);
        QFETCH(bool, bicimli);
        Ortam o;
        const QStringList id = o.notKur(N1, {blok(u"heading_1"_s, u"Ders"_s), par(u"asıl"_s)});
        o.komsulariOgren();   // sonradan beliren satır nota katılır
        const QString ek = o.ekle(par(u"anytype **eki**"_s));
        o.s.degisme = T0 + SAAT;
        const qint64 t = okurYeni ? T0 + 2 * SAAT : T0 + SAAT / 2;
        o.okurdaYaz(N1, u"Ders\nasıl\nokur eki"_s, t, bicimli ? CIHAZ : u"telefon"_s);
        o.saat = T0 + 3 * SAAT;
        const auto is = bicimli ? std::optional(NotEsitleyici::Duzenleme{N1, u"# Ders\nasıl\n- okur eki"_s}) : std::nullopt;
        QVERIFY2(o.esitle(is), qPrintable(o.hata));
        const QString okurEki = bicimli ? u"0|bulleted_list_item|okur eki"_s : u"0|paragraph|okur eki"_s;
        const QString anytypeEki = u"0|paragraph|anytype **eki**"_s;
        QStringList beklenen{u"0|heading_1|Ders"_s, u"0|paragraph|asıl"_s};
        beklenen << (okurYeni ? QStringList{anytypeEki, okurEki} : QStringList{okurEki, anytypeEki});
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.notMetni(), okurYeni ? u"Ders\nasıl\nanytype eki\nokur eki"_s : u"Ders\nasıl\nokur eki\nanytype eki"_s);
        QVERIFY(o.s.kayit().notlar[N1].bloklar.contains(ek));
        QCOMPARE(o.s.kayit().notlar[N1].bloklar.mid(0, 2), id);
        QVERIFY(o.sonuc.surumler.value(N1).isEmpty());
        QVERIFY(o.sonuc.degisen.contains(N1));
        QCOMPARE(anytype::defter_kaydi::anytypeYazdi(o.depo, N1), std::nullopt);   // birleşik metnin yazanı değişmez
        const int once = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.govde(), beklenen);
    }

    // Birleşen metin Okur'a yazıldı, sayfaya yazılırken kesildi: yeniden denenince ek ikilenmez, kaybolmaz.
    void iki_tarafin_eki_kesintide_ikilenmez()
    {
        for (const bool okurYeni : {true, false}) {
            Ortam o;
            o.notKur(N1, {par(u"asıl"_s)});
            o.komsulariOgren();
            o.ekle(par(u"anytype eki"_s));
            o.s.degisme = T0 + SAAT;
            o.okurdaYaz(N1, u"asıl\nokur eki"_s, okurYeni ? T0 + 2 * SAAT : T0 + SAAT / 2);
            o.saat = T0 + 3 * SAAT;
            o.s.yamaHatasi = 1;
            QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"asıl\nokur eki"_s}));
            o.saat += SAAT;
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            const QString beklenen = okurYeni ? u"asıl\nanytype eki\nokur eki"_s : u"asıl\nokur eki\nanytype eki"_s;
            QCOMPARE(o.notMetni(), beklenen);
            QStringList satirlar;
            for (const QString& b : o.govde()) satirlar << b.section(u'|', 2);
            QCOMPARE(satirlar.join(u'\n'), beklenen);
            QVERIFY(o.sonuc.surumler.value(N1).isEmpty());
        }
    }

    // Ortak metin bir tarafta değişmişse ek olduğu kanıtlanamaz: bugünkü kural (önceki sürüm saklanır).
    void ortak_metin_degismisse_surum_saklanir()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"asıl düzeltildi"_s}}, T0 + SAAT);
        o.okurdaYaz(N1, u"asıl\nokur eki"_s, T0 + 2 * SAAT);
        o.saat = T0 + 3 * SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"asıl\nokur eki"_s}), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"asıl\nokur eki"_s);
        QCOMPARE(o.sonuc.surumler.value(N1).size(), 1);
    }

    // Defter'in yazımı: nota düzenleme sürerken başka yoldan yalnız satır eklenmiş, kullanıcı da sonuna yazmış.
    void test_ekleri_birlestir_data()   // OrtakSenaryo.h ekleriBirlestirSatirlari
    {
        QTest::addColumn<QString>("taban");
        QTest::addColumn<QString>("oteki");
        QTest::addColumn<QString>("yeni");
        QTest::addColumn<QString>("sonuc");
        for (const EkSatiri& e : ekleriBirlestirSatirlari()) QTest::newRow(e.ad) << e.taban << e.a << e.b << e.sonuc;   // "-": birleşmez
    }
    void test_ekleri_birlestir()
    {
        QFETCH(QString, taban);
        QFETCH(QString, oteki);
        QFETCH(QString, yeni);
        QFETCH(QString, sonuc);
        QCOMPARE(NotBloklari::ekleriBirlestir(taban, oteki, yeni).value_or(u"-"_s), sonuc);
    }

    // Eşitlemede bekleyen yerel yazım + sonra gelen uzak düz metin (8c düzeltme turu 1, EsitlemeMotoru): uzak yalnız
    // tabanın sonuna eklemişse yerelin biçimli metni + uzağın eki.
    void test_uzak_ekini_ekle_data()   // OrtakSenaryo.h uzakEkiniEkleSatirlari
    {
        QTest::addColumn<QString>("taban");
        QTest::addColumn<QString>("yerel");
        QTest::addColumn<QString>("uzak");
        QTest::addColumn<QString>("sonuc");
        for (const EkSatiri& e : uzakEkiniEkleSatirlari()) QTest::newRow(e.ad) << e.taban << e.a << e.b << e.sonuc;   // "-": birleşmez
    }

    // Simetriği (8c düzeltme turu 2, Mi-1): yerel yalnız eklemiş (son satırı uzatmış olabilir), uzak eski satıra dokunmuş:
    // uzağın metni (düz, kaçışlı) + yerelin eki, biçimiyle.
    void test_yerel_ekini_ekle_data()   // OrtakSenaryo.h yerelEkiniEkleSatirlari
    {
        QTest::addColumn<QString>("taban");
        QTest::addColumn<QString>("yerel");
        QTest::addColumn<QString>("uzak");
        QTest::addColumn<QString>("sonuc");
        for (const EkSatiri& e : yerelEkiniEkleSatirlari()) QTest::newRow(e.ad) << e.taban << e.a << e.b << e.sonuc;   // "-": birleşmez
    }
    void test_yerel_ekini_ekle()
    {
        QFETCH(QString, taban);
        QFETCH(QString, yerel);
        QFETCH(QString, uzak);
        QFETCH(QString, sonuc);
        QCOMPARE(NotBloklari::yerelEkiniEkle(taban, yerel, uzak).value_or(u"-"_s), sonuc);
    }
    void test_uzak_ekini_ekle()
    {
        QFETCH(QString, taban);
        QFETCH(QString, yerel);
        QFETCH(QString, uzak);
        QFETCH(QString, sonuc);
        QCOMPARE(NotBloklari::uzakEkiniEkle(taban, yerel, uzak).value_or(u"-"_s), sonuc);
    }

    // Düzenleme metniyle gösterilemeyen sürüm (kullanıcı Anytype'ta renklendirmiş) düz yazısıyla, yazı olan işaretleri
    // kaçışlı verilir: Defter `2*3*4`ü eğik sanmaz.
    void test_gosterilemeyen_surumun_yazisi_kacisli()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype"_s}}, T0 + SAAT);
        o.okurdaYaz(N1, u"okur"_s, T0 + 2 * SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}), qPrintable(o.hata));
        QString cocuk;
        for (const QJsonValue& v : o.s.bloklarListesi())
            if (v.toObject().value(u"indent"_s).toInt() == 1) cocuk = v.toObject().value(u"id"_s).toString();
        o.anytypetaYaz(cocuk, {{u"text"_s, u"2\\*3\\*4 <font color=\"red\">renkli</font>"_s}}, T0 + 3 * SAAT);
        o.saat = T0 + 3 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        const auto l = o.sonuc.surumler.value(N1);
        QCOMPARE(l.size(), 1);
        QCOMPARE(NotBloklari::gorunenMetin(NotBloklari::bloklar(l[0].metin)), u"2*3*4 renkli"_s);
        QCOMPARE(l[0].metin, u"2\\*3\\*4 renkli"_s);
    }

    // Sürüm bloğunun izi kayıtta yoksa (önceki Okur'un yazdığı, `v`'siz kayıt) blok kullanıcınındır: Defter'de sürüm
    // sayılmaz, not silinince sayfada kalır. İzi olup kullanıcının değiştirdiği blok yeni yazısıyla gösterilir ve kalır.
    void test_izi_olmayan_ve_degistirilmis_surum_data()
    {
        QTest::addColumn<bool>("izsiz");
        QTest::newRow("v'siz kayıt") << true;
        QTest::newRow("elle değiştirilmiş") << false;
    }
    void test_izi_olmayan_ve_degistirilmis_surum()
    {
        QFETCH(bool, izsiz);
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype yazısı"_s}}, T0 + SAAT);
        o.okurdaYaz(N1, u"okur"_s, T0 + 2 * SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}), qPrintable(o.hata));
        QCOMPARE(o.sonuc.surumler.value(N1).size(), 1);
        if (izsiz) {
            o.kayit = o.s.kayit();
            o.kayit.notlar[N1].surum.clear();
            o.kayitKoy();
            for (const QJsonValue& v : o.s.ozellikler) QVERIFY(!v.toString().contains(u"\"v\""_s));
        } else {
            QString cocuk;
            for (const QJsonValue& v : o.s.bloklarListesi())
                if (v.toObject().value(u"indent"_s).toInt() == 1 && v.toObject().value(u"text"_s) == u"anytype yazısı"_s)
                    cocuk = v.toObject().value(u"id"_s).toString();
            o.anytypetaYaz(cocuk, {{u"text"_s, u"düzelttim **bunu**"_s}}, T0 + 3 * SAAT);
        }
        o.saat = T0 + 3 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"okur"_s);
        const auto l = o.sonuc.surumler.value(N1);
        QCOMPARE(l.size(), izsiz ? 0 : 1);
        if (!izsiz) QCOMPARE(l[0].metin, u"düzelttim **bunu**"_s);
        o.depo.yerelSil(isaret_ns::NOT, N1, Hlc::bicim(T0 + 4 * SAAT, 0, CIHAZ));
        o.saat = T0 + 4 * SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}), qPrintable(o.hata));
        QCOMPARE(o.govde(), (QStringList{eskiBaslik(u"Anytype"_s, T0 + SAAT),
                                         izsiz ? u"1|paragraph|anytype yazısı"_s : u"1|paragraph|düzelttim **bunu**"_s}));
    }

    void test_cakismada_anytype_yeni()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"okur yazısı\n* ikinci"_s, T0 + SAAT);
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype yazısı"_s}}, T0 + 2 * SAAT);
        o.saat = T0 + 3 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        const QStringList beklenen{u"0|paragraph|anytype yazısı"_s, eskiBaslik(u"masa\\_ustu"_s, T0 + SAAT),
            u"1|paragraph|okur yazısı"_s, u"1|paragraph|\\* ikinci"_s};
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.notMetni(), u"anytype yazısı"_s);
        const int once = o.yazim();
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
        }
        QCOMPARE(o.yazim(), once);
        // Kayıt yazılamadan kesilseydi: aynı çakışma yeniden görülür, önceki sürüm ikilenmez.
        o.belgeYaz(N1, u"okur yazısı\n* ikinci"_s, Hlc::bicim(T0 + SAAT, 0, CIHAZ));
        o.kayitKoy();
        o.s.degisme = T0 + 4 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.notMetni(), u"anytype yazısı"_s);
    }

    void test_uzun_onceki_surum_tam_korunur()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        QStringList uzun;
        for (int i = 0; i < 600; ++i) uzun << u"satır %1"_s.arg(i);
        o.okurdaYaz(N1, uzun.join(u'\n'), T0 + SAAT);
        o.anytypetaYaz(id[0], {{u"text"_s, u"yeni"_s}}, T0 + 2 * SAAT);
        o.saat = T0 + 3 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QStringList gelen;
        for (const QString& s : o.govde())
            if (s.startsWith(u"1|"_s)) gelen << s.section(u'|', 2);
        QCOMPARE(gelen, uzun);
    }

    void test_yalniz_rengi_degisen_not_okurda_yazilmis_sayilmaz()
    {
        // Anytype'ta metin, hemen ardından Okur'da yalnız vurgunun rengi değişti: kaydın HLC'si yeni ama metin eski.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"**asıl**"_s)});
        o.s.ozellikler = {};
        o.kayit.notlar[N1].duzOzet = NotBloklari::duzOzet(u"asıl"_s);
        o.kayitKoy();
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype"_s}}, T0 + SAAT);
        o.okurdaYaz(N1, u"asıl"_s, T0 + 2 * SAAT);
        o.saat = T0 + 2 * SAAT + 1;   // bekleme de yok
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"anytype"_s);
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|anytype"_s});
        QCOMPARE(o.s.kayit().notlar[N1].duzOzet, NotBloklari::duzOzet(u"anytype"_s));
        // Metin gerçekten değişince çakışma sürer.
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype 2"_s}}, T0 + 3 * SAAT);
        o.okurdaYaz(N1, u"okur"_s, T0 + 4 * SAAT);
        o.saat = T0 + 5 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.govde()[0], u"0|paragraph|okur"_s);
        QVERIFY(o.govde().contains(u"1|paragraph|anytype 2"_s));
    }

    void test_anytypeta_silinen_not_yalniz_rengi_degisince_geri_gelmez()
    {
        // Dal denetimi m2: not Anytype'ta silindi, Okur'da yalnız vurgunun rengi değişti (HLC yeni, metin aynı). Okur'da
        // "sonradan yazılmış" sayılıp sayfaya geri eklenmez; silme Okur'a geçer.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.notKur(u"n2"_s, {par(u"öbür"_s)});
        o.s.ozellikler = {};
        o.kayit.notlar[N1].duzOzet = NotBloklari::duzOzet(u"asıl"_s);
        o.kayitKoy();
        o.anytypetaSil(id[0], T0 + SAAT);
        o.okurdaYaz(N1, u"asıl"_s, T0 + 2 * SAAT);
        o.saat = T0 + 2 * SAAT + 1;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(o.not_(N1).silindi);
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|öbür"_s});
        QVERIFY(!o.s.kayit().notlar.contains(N1));
    }

    void test_ayni_degisiklik_iki_yoldan()
    {
        // Değişiklik Okur sunucusundan da Anytype'tan da geldi: yalnız kayıt güncellenir.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"**ortak** metin"_s}}, T0 + SAAT);
        const QString damga = o.okurdaYaz(N1, u"ortak metin"_s, T0 + SAAT + 10, u"oburCihaz"_s);
        o.saat = T0 + SAAT + 20;
        QVERIFY(o.esitle());
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|**ortak** metin"_s});
        QCOMPARE(o.not_(N1).hlc, damga);
        QCOMPARE(o.s.kayit().notlar[N1].hlc, damga);
        const int once = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
    }

    void test_duz_metin_degisikligi_bicimi_bozmaz()
    {
        // Telefondan gelen not.note: 10 dk beklenir, sonra yalnız değişen satır yazılır; biçim ve tür kalır.
        Ortam o;
        o.notKur(N1, NotBloklari::bloklar(u"# Ders\n[x] **bir** kez\n- iki"_s));
        o.okurdaYaz(N1, u"Ders\nbir kez\niki_2\nüç"_s, T0 + SAAT, u"telefon"_s);
        o.saat = T0 + SAAT + NotEsitleyici::BEKLEME_MS - 1;
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), 0);
        o.saat += 1;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.govde(), (QStringList{u"0|heading_1|Ders"_s, u"0|checkbox|**bir** kez"_s, u"0|bulleted_list_item|iki\\_2"_s,
                                u"0|paragraph|üç"_s}));
        QCOMPARE(o.notMetni(), u"Ders\nbir kez\niki_2\nüç"_s);
    }

    void test_duzenleme_metni_bilinmeyen_yerel_degisiklik_beklemez()
    {
        // Bu cihazda eski not penceresinden yazıldı: biçimli hâli gelmeyecek, beklenmez; değişmeyen satırın biçimi kalır.
        Ortam o;
        o.notKur(N1, NotBloklari::bloklar(u"# Ders\n**bir** kez"_s));
        o.notKur(u"n2"_s, {par(u"öbür"_s)});
        o.okurdaYaz(N1, u"Ders\nbir kez\niki"_s, T0 + SAAT);
        o.okurdaYaz(u"n2"_s, u"öbür değişti"_s, T0 + SAAT);
        o.saat = T0 + SAAT + 1;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, std::nullopt}), qPrintable(o.hata));
        QCOMPARE(o.govde(), (QStringList{u"0|heading_1|Ders"_s, u"0|paragraph|**bir** kez"_s, u"0|paragraph|iki"_s, u"0|paragraph|öbür"_s}));
        const int once = o.yazim();
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, std::nullopt}));
        QCOMPARE(o.yazim(), once);
        // Anytype'ta o arada değişmişse kurallar aynı (§7.9): yenisi geçer, eskisi altta kalır.
        o.anytypetaYaz(o.s.kayit().notlar[N1].bloklar.last(), {{u"text"_s, u"iki anytype"_s}}, T0 + 2 * SAAT);
        o.okurdaYaz(N1, u"Ders\nbir kez\niki okur"_s, T0 + 3 * SAAT);
        o.saat = T0 + 3 * SAAT + 1;
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, std::nullopt}));
        QVERIFY(o.govde().contains(u"0|paragraph|iki okur"_s));
        QVERIFY(o.govde().contains(u"1|paragraph|iki anytype"_s));
    }

    void test_baska_cihazin_eski_surumu_bu_cihaza_yazilmaz()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"telefonda"_s, T0 + SAAT, u"telefon"_s);
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype"_s}}, T0 + 2 * SAAT);
        o.saat = T0 + 3 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.govde()[1], eskiBaslik(u"başka cihaz"_s, T0 + SAAT));
    }

    void test_anytypeta_silinen_not_okurda_silinir()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        o.notKur(u"n2"_s, {par(u"öbür"_s)});
        o.anytypetaSil(id[0], T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());   // bir satırı duruyor: silinmedi, kısaldı
        QCOMPARE(o.notMetni(), u"iki"_s);
        o.anytypetaSil(id[1], T0 + 3 * SAAT);
        o.saat = T0 + 4 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(o.not_(N1).silindi);
        QCOMPARE(o.sonuc.degisen, QStringList{N1});
        QVERIFY(o.sonuc.sayfaYaz);   // bölümler birleşsin
        QVERIFY(!o.s.kayit().notlar.contains(N1));
        QCOMPARE(o.notMetni(u"n2"_s), u"öbür"_s);
        const int once = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
    }

    // Notun blokları sayfada görünmüyor ama silme kesin değil: hiçbir not silinmez.
    void test_silme_guvenligi_data()
    {
        QTest::addColumn<int>("durum");
        int i = 0;
        for (const char* ad : {"sayfa okunamadı", "sayfa çöpte", "kayıt parçası eksik", "ekleme belirsiz", "bölümü de yok",
                 "sayfa boşaltılmış", "Okur'da sonra değişmiş", "kayıt bozuk", "kayıt yeni sürüm", "kayıtta blok yok",
                 "çöpte ama bayrağı henüz görünmüyor", "okumadan sonra değişmiş", "yazım kapalı",
                 "hiçbir bölümün listesinde değil", "bölümü bekleyenlerde", "etag yok",
                 "iki bölüm anıyor, biri kayıp"})
            QTest::newRow(ad) << i++;
    }
    void test_silme_guvenligi()
    {
        QFETCH(int, durum);
        Ortam o;
        const QStringList n1 = o.notKur(N1, {par(u"bir"_s)});
        const QStringList n2 = o.notKur(u"n2"_s, {par(u"iki"_s)});
        o.anytypetaSil(n1[0], T0 + SAAT);
        o.anytypetaSil(n2[0], T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        bool tamam = true;
        switch (durum) {
        case 0: o.s.okumaHatasi = 1; tamam = false; break;
        case 1: o.s.arsiv = true; break;
        case 2:   // notların parçası duruyor, bölümünki kayıp (sayfada başka Okur bloğu var): liste tutmaz
            o.kayit.yerImleri.baslik = o.ekle(blok(u"heading_3"_s, u"Yer imleri"_s));
            o.kayitKoy();
            for (int p = 1; p < EslemeKaydi::PARCA_SAYISI; ++p) {
                const QString a = EslemeKaydi::parcaAnahtari(p);
                if (o.s.ozellikler.value(a).toString().contains(u"0.0-0.9"_s)) o.s.ozellikler[a] = QString();
            }
            QVERIFY(EslemeKaydi::parcalardan(o.s.ozellikler).eksikParca);
            break;
        case 3: o.s.defter[u"yetim"_s] = u"{\"b\":[]}"_s; break;
        case 4:   // not bölümüyle birlikte silinmiş, sayfada başka Okur bloğu duruyor
            o.kayit.yerImleri.baslik = o.ekle(blok(u"heading_3"_s, u"Yer imleri"_s));
            o.kayitKoy();
            o.anytypetaSil(o.kayit.bolumler[0].toggle, T0 + SAAT);
            break;
        case 5:
            o.s.d.clear();
            o.s.kok.clear();
            break;
        case 6:
            o.okurdaYaz(N1, u"bir yeni"_s, T0 + SAAT);
            o.okurdaYaz(u"n2"_s, u"iki yeni"_s, T0 + SAAT);
            break;
        case 7: o.s.ozellikler[u"okur_esleme"_s] = u"{bozuk"_s; break;
        case 8: o.s.ozellikler[u"okur_esleme"_s] = u"{\"s\":4}"_s; tamam = false; break;
        case 9:
            for (auto& n : o.kayit.notlar) n.bloklar.clear();
            o.kayitKoy();
            break;
        case 10: o.s.arsivGecikir = true; tamam = false; break;
        case 11:
            o.s.kosulluOncesi = [](SahteSayfa& s) { ++s.surum; };
            tamam = false;
            break;
        case 12: o.izin = false; tamam = false; break;
        case 13:   // iki cihazın kayıt parçaları birleşmiş: not duruyor, bölüm listesi onu anmıyor
            o.kayit.bolumler[0].notlar.clear();
            o.kayitKoy();
            QVERIFY(!o.s.kayit().eksikParca);
            break;
        case 14:   // parçalı yazım: bölüm "e" altında, toggle'ı ve not listesi yok
            o.kayit.bolumler[0].notlar.clear();
            o.kayit.eski << EslemeKaydi::Bolum();
            o.kayit.eski[0].k = u"0.10-0.19"_s;
            o.kayit.eski[0].metin = {u"yokm"_s};
            o.kayitKoy();
            break;
        case 15: o.s.etagsiz = true; break;
        case 16:
            o.kayit.bolumler << o.kayit.bolumler[0];
            o.kayit.bolumler[1].k = u"0.10-0.19"_s;
            o.kayit.bolumler[1].toggle = u"yokt"_s;
            o.kayitKoy();
            break;
        }
        QCOMPARE(o.esitle(), tamam);
        QVERIFY(!o.not_(N1).silindi);
        QVERIFY(!o.not_(u"n2"_s).silindi);
        QVERIFY(o.notMetni().startsWith(u"bir"_s));
        QCOMPARE(o.sonuc.yeniSurum, durum == 8);
        if (durum == 13 || durum == 14) QVERIFY(o.sonuc.sayfaYaz);   // SayfaYazici geri koyar
        // Anytype'ta silinmiş, Okur'da yazılmış not sayfaya yeniden eklenir.
        if (durum == 6) {
            QVERIFY(o.sonuc.sayfaYaz);
            QVERIFY(o.s.kayit().notlar.isEmpty());
        }
    }

    void test_bu_cihazda_olmayan_kayit_dokunulmaz()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        EslemeKaydi::Not k = o.kayit.notlar[N1];
        o.komsulariOgren();
        o.kayit.notlar.insert(u"baska"_s, EslemeKaydi::Not{{u"yok1"_s}, k.ozet, T0, k.hlc});
        o.kayitKoy();
        o.saat = T0 + SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), 0);
        QVERIFY(o.s.kayit().notlar.contains(u"baska"_s));
        QVERIFY(!o.depo.kayit(isaret_ns::NOT, u"baska"_s).has_value());
    }

    void test_temsil_edilemeyen_nota_yazilmaz()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"<u>asıl</u> yeni"_s}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"asıl yeni"_s);
        // Okur'da (telefonda) sonradan değişti: bloklara yazılmaz, metin kaybolmaz.
        o.okurdaYaz(N1, u"telefonda yazdım"_s, T0 + 3 * SAAT, CIHAZ);
        o.saat = T0 + 4 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        const QStringList beklenen{u"0|paragraph|<u>asıl</u> yeni"_s,
            eskiBaslik(u"masa\\_ustu"_s, T0 + 3 * SAAT, u"Okur'daki sürüm"_s), u"1|paragraph|telefonda yazdım"_s};
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.notMetni(), u"telefonda yazdım"_s);
        const int once = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
        // Çakışmada Anytype yeniyse: Okur'un eskisi altta, not.note Anytype'ın metni.
        o.okurdaYaz(N1, u"bir daha"_s, T0 + 5 * SAAT);
        o.anytypetaYaz(id[0], {{u"text"_s, u"<u>son</u>"_s}}, T0 + 6 * SAAT);
        o.saat = T0 + 7 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"son"_s);
        QCOMPARE(o.s.metni(id[0]), u"<u>son</u>"_s);
        QVERIFY(o.govde().contains(u"1|paragraph|bir daha"_s));
    }

    // Görev 9b (§7.10): vurgu notunun blokları vurgunun renginin zeminini alır (Anytype'ın on renginden en yakını). Okur'un
    // koyduğu zemin notu salt okunur yapmaz, özeti değiştirmez, geri okumada metne sızmaz; vurgunun rengi değişince zemin de
    // değişir; kullanıcının verdiği başka zemin korunur (o not salt okunur kalır, Okur ona yazmaz).
    void okur_zemini_salt_okunur_yapmaz()
    {
        auto zemin = [](const QJsonValue& b) { return b.toObject().value(u"background_color"_s).toString(); };
        const QJsonArray duz = NotBloklari::bloklar(u"# Baş\n- bir **iki**\n[x] üç\ndört"_s);
        QStringList zeminler;
        for (int y = 0; y < 6; ++y) {
            const QString z = anytypeRengi(renkBasvurusu(y, TUR_VURGU));
            zeminler << z;
            QVERIFY2(NotBloklari::okurZemini(z), qPrintable(z));
            const QJsonArray r = NotBloklari::zeminli(duz, z);
            for (const QJsonValue& b : r) QCOMPARE(zemin(b), z);
            QCOMPARE(NotBloklari::metin(r), NotBloklari::metin(duz));
            QCOMPARE(NotBloklari::ozet(r), NotBloklari::ozet(duz));
            QCOMPARE(NotBloklari::duzMetin(r), NotBloklari::duzMetin(duz));
            QCOMPARE(NotBloklari::gorunenMetin(r), NotBloklari::gorunenMetin(duz));
        }
        qInfo() << "Okur'un vurgu zeminleri:" << zeminler;
        QVERIFY(!NotBloklari::okurZemini(u"purple"_s));
        QVERIFY(!NotBloklari::okurZemini(u"default"_s));
        const QJsonArray kullanicinin{blok(u"paragraph"_s, u"a"_s, {{u"background_color"_s, u"purple"_s}})};
        QVERIFY(!NotBloklari::metin(kullanicinin));
        QCOMPARE(zemin(NotBloklari::zeminli(kullanicinin, zeminler[0])[0]), u"purple"_s);
        QCOMPARE(NotBloklari::zeminli(duz, QString()), duz);

        // Eşitleme (P45): zemin yalnız Okur'un yazdığı bloklara (kayıtta `kendi`) ve yalnız Okur'un koyduğu ya da hiç
        // zemini olmayan bloklara yazılır; yazdığı zemin kayıtta blok başına tutulur (`zemin`). Kayıt zeminsiz (önceki
        // sürümün yazdığı); taramada yalnız zemin yazılır, not yazılmış sayılmaz.
        Ortam o;
        o.renkler[N1] = renkBasvurusu(2, TUR_VURGU);
        const QStringList id = o.notKur(N1, NotBloklari::bloklar(u"asıl\n- ikinci\nkatılan"_s));
        o.kayit.notlar[N1].kendi.removeLast();   // üçüncü satır kullanıcının (komşulukla katılmış): zemin almaz
        o.kayitKoy();
        const QString damga = o.not_(N1).hlc;
        o.saat = T0 + SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(zemin(o.s.d.value(id[0]).alan), zeminler[2]);
        QCOMPARE(zemin(o.s.d.value(id[1]).alan), zeminler[2]);
        QCOMPARE(zemin(o.s.d.value(id[2]).alan), QString());
        QCOMPARE(o.s.kayit().notlar[N1].zemin, (QMap<QString, QString>{{id[0], zeminler[2]}, {id[1], zeminler[2]}}));
        QCOMPARE(o.notMetni(), u"asıl\nikinci\nkatılan"_s);
        QCOMPARE(o.not_(N1).hlc, damga);                       // Okur'a yazılmadı
        QCOMPARE(o.sonuc.metinler.value(N1), std::optional<QString>(u"asıl\n- ikinci\nkatılan"_s));   // salt okunur değil
        QCOMPARE(o.s.kayit().notlar[N1].ozet, NotBloklari::ozet(NotBloklari::bloklar(u"asıl\n- ikinci\nkatılan"_s)));
        int once = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);                              // zemin yerindeyken iş yok
        // Okur'da yazılan yeni satır: metin önce yazılır, zemini aynı ya da sonraki taramada (ayrı işlem).
        o.saat = T0 + 2 * SAAT;
        o.okurdaYaz(N1, u"asıl\nikinci\nkatılan\nyeni"_s, o.saat);
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"asıl\n- ikinci\nkatılan\nyeni"_s}), qPrintable(o.hata));
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        const QStringList yeni = o.s.kayit().notlar[N1].bloklar;
        QCOMPARE(yeni.size(), 4);
        QCOMPARE(zemin(o.s.d.value(yeni[3]).alan), zeminler[2]);
        QCOMPARE(zemin(o.s.d.value(id[2]).alan), QString());
        // Kullanıcı Anytype'ta Okur'un zeminini değiştirdi (Okur renklerinden birine) ve birini kaldırdı: Okur geri çevirmez.
        o.anytypetaYaz(id[0], {{u"background_color"_s, zeminler[0]}}, T0 + 3 * SAAT);
        o.anytypetaYaz(id[1], {{u"background_color"_s, u"default"_s}}, T0 + 3 * SAAT);
        o.saat = T0 + 4 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(zemin(o.s.d.value(id[0]).alan), zeminler[0]);
        QCOMPARE(zemin(o.s.d.value(id[1]).alan), u"default"_s);
        // Vurgunun rengi değişti (yalnız renk): Okur'un zeminini taşıyan satır değişir, kullanıcının değiştirdikleri kalır.
        o.renkler[N1] = renkBasvurusu(3, TUR_VURGU);
        o.saat = T0 + 5 * SAAT;
        o.okurdaYaz(N1, u"asıl\nikinci\nkatılan\nyeni"_s, o.saat);
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(zemin(o.s.d.value(yeni[3]).alan), zeminler[3]);
        QCOMPARE(zemin(o.s.d.value(id[0]).alan), zeminler[0]);
        QCOMPARE(zemin(o.s.d.value(id[1]).alan), u"default"_s);
        QCOMPARE(zemin(o.s.d.value(id[2]).alan), QString());
        QCOMPARE(o.notMetni(), u"asıl\nikinci\nkatılan\nyeni"_s);
        // Kullanıcının başka zemini (purple): korunur, not salt okunur olur; salt okunur notun zeminine dokunulmaz (m1).
        o.anytypetaYaz(yeni[3], {{u"background_color"_s, u"purple"_s}}, T0 + 6 * SAAT);
        o.saat = T0 + 7 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(zemin(o.s.d.value(yeni[3]).alan), u"purple"_s);
        QCOMPARE(o.sonuc.metinler.value(N1), std::optional<QString>());
        o.anytypetaYaz(yeni[3], {{u"background_color"_s, zeminler[3]}}, T0 + 8 * SAAT);   // geri Okur'unkine, sonra renk
        o.renkler[N1] = renkBasvurusu(0, TUR_VURGU);
        o.anytypetaYaz(yeni[3], {{u"color"_s, u"red"_s}}, T0 + 8 * SAAT);                 // yazı rengi: salt okunur
        o.okurdaYaz(N1, u"asıl\nikinci\nkatılan\nyeni"_s, T0 + 9 * SAAT);
        o.saat = T0 + 10 * SAAT;
        once = o.yazim();
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(zemin(o.s.d.value(yeni[3]).alan), zeminler[3]);   // salt okunur notta zemin işi yok
        QCOMPARE(o.notMetni(), u"asıl\nikinci\nkatılan\nyeni"_s);
        // Vurgusuz not zemin almaz.
        Ortam v;
        const QStringList vid = v.notKur(N1, {par(u"vurgusuz"_s)});
        v.saat = T0 + SAAT;
        QVERIFY(v.esitle());
        QCOMPARE(zemin(v.s.d.value(vid[0]).alan), QString());
    }

    // I1: motor zemin güncellemesini (update_block background_color) reddederse sayfanın eşitlemesi durmaz: zemin atlanır,
    // ad ve başlıksız uyarı düşülür; öbür notun metni yazılır, iş hatasız biter.
    void zemin_reddedilirse_esitleme_durmaz()
    {
        auto zemin = [](const QJsonValue& b) { return b.toObject().value(u"background_color"_s).toString(); };
        Ortam o;
        o.renkler[N1] = renkBasvurusu(1, TUR_VURGU);
        const QStringList id = o.notKur(N1, {par(u"vurgulu"_s)});
        const QStringList id2 = o.notKur(u"n2"_s, {par(u"öbür"_s)});
        o.s.reddet = [](const QJsonArray& l) {
            for (const QJsonValue& v : l)
                if (v.toObject().value(u"set"_s).toObject().contains(u"background_color"_s)) return true;
            return false;
        };
        o.saat = T0 + SAAT;
        o.okurdaYaz(u"n2"_s, u"öbür değişti"_s, o.saat);
        o.saat = T0 + 2 * SAAT;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"zemin yazılamadı"_s));
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.hata, QString());
        QCOMPARE(zemin(o.s.d.value(id[0]).alan), QString());
        QCOMPARE(o.s.metni(id2[0]), u"öbür değişti"_s);
        QVERIFY(!o.sonuc.devamVar);
    }

    void test_okurda_silinen_not()
    {
        Ortam o;
        const QStringList a = o.notKur(N1, {par(u"bir"_s)});
        const QStringList b = o.notKur(u"n2"_s, {par(u"iki"_s)});
        const QStringList c = o.notKur(u"n3"_s, {par(u"üç"_s)});
        o.saat = T0 + SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());            // not bütünüyle
        o.okurdaYaz(u"n2"_s, QString(), o.saat);                       // yalnız yazısı (vurgu kalır)
        o.depo.yerelSil(isaret_ns::NOT, u"n3"_s, o.hlc.damga());
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());   // taramada hiçbir blok silinmez
        QCOMPARE(o.yazim(), 0);
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QVERIFY(o.sonuc.sayfaYaz);
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{u"n2"_s, QString()}));
        // Anytype'ta o arada değişmiş: yazı kullanıcının bloğu olarak kalır.
        o.anytypetaYaz(c[0], {{u"text"_s, u"üç yeni"_s}}, T0 + 2 * SAAT);
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{u"n3"_s, QString()}));
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|üç yeni"_s});
        QVERIFY(o.s.kayit().notlar.isEmpty());
        QVERIFY(!o.not_(u"n2"_s).silindi);
    }

    // Eşitleme görüntüsü olmayan cihaz (P24): tarama Okur'da silinen ya da yazısı boşaltılan notu silmez, bildirir; silme
    // notun kendi işinde yapılır.
    void test_taramada_okurda_silinen_not_bildirilir()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        o.notKur(u"n2"_s, {par(u"iki"_s)});
        o.notKur(u"n3"_s, {par(u"üç"_s)});
        o.saat = T0 + SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        o.okurdaYaz(u"n2"_s, QString(), o.saat);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|iki"_s, u"0|paragraph|üç"_s}));   // tarama silmez
        QStringList l = o.sonuc.silinenler;
        l.sort();
        QCOMPARE(l, (QStringList{N1, u"n2"_s}));
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{u"n2"_s, QString()}));
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|üç"_s});
        QVERIFY(o.esitle());
        QVERIFY(o.sonuc.silinenler.isEmpty());
    }

    // Kayıttaki Okur sürümünden yeni olmayan mezar (öbür cihazın yeni yazımı bu cihaza henüz inmemiş) taramada iş çıkarmaz;
    // işi de silmediği için her taramada yeniden eklenirdi.
    void test_eski_mezar_taramada_bildirilmez_data()
    {
        QTest::addColumn<qint64>("kayitMs");
        QTest::addColumn<bool>("anytypeDegisti");
        QTest::newRow("eski mezar") << T0 + 2 * SAAT << false;
        QTest::newRow("eski mezar, Anytype değişmiş") << T0 + 2 * SAAT << true;
        QTest::newRow("aynı zamanlı") << T0 + SAAT << false;
    }
    void test_eski_mezar_taramada_bildirilmez()
    {
        QFETCH(qint64, kayitMs);
        QFETCH(bool, anytypeDegisti);
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.kayit.notlar[N1].hlc = Hlc::bicim(kayitMs, 0, CIHAZ);
        o.kayitKoy();
        o.depo.yerelSil(isaret_ns::NOT, N1, Hlc::bicim(T0 + SAAT, 0, CIHAZ));
        if (anytypeDegisti) o.anytypetaYaz(id[0], {{u"text"_s, u"değişti"_s}}, T0 + 3 * SAAT);
        const QStringList once = o.govde();
        o.saat = T0 + 4 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.sonuc.silinenler, QStringList());
        QCOMPARE(o.govde(), once);
        QVERIFY(o.s.kayit().notlar.contains(N1));
        // Yazım inip not ondan sonra silinince yine bildirilir.
        o.okurdaYaz(N1, u"öbür cihaz"_s, T0 + 2 * SAAT + 1);
        o.depo.yerelSil(isaret_ns::NOT, N1, Hlc::bicim(T0 + 3 * SAAT, 0, CIHAZ));
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.sonuc.silinenler, QStringList{N1});
    }

    // Kullanıcı sürüm bloğunun satırını başka bir notun yanına taşımış, satır o nota katılmış: ilk notla birlikte gitmez.
    void test_baska_nota_katilan_surum_satiri_silinmez()
    {
        Ortam o;
        const QString n2 = u"n2"_s;
        o.notKur(N1, {par(u"asıl"_s)});
        const QStringList id2 = o.notKur(n2, {par(u"ikinci"_s)});
        o.ekle(par(u"Benim satırım"_s));
        o.komsulariOgren();
        o.okurdaYaz(N1, u"okur yazısı"_s, T0 + SAAT);
        o.saat = T0 + SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"okur yazısı"_s,
                              {NotEsitleyici::OncekiSurum{u"telefon"_s, T0 + SAAT / 2, NotBloklari::bloklar(u"ara yazı"_s)}}}),
            qPrintable(o.hata));
        const QString baslik = o.s.kok.value(o.s.kok.indexOf(o.s.kayit().notlar[N1].bloklar.last()) + 1);
        QCOMPARE(o.s.d[baslik].cocuk.size(), 1);
        const QString satir = o.s.d[baslik].cocuk[0];
        QVERIFY(o.s.kayit().notlar[N1].surum.contains(satir));
        QString h;
        QVERIFY(o.s.islemUygula(QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, satir}, {u"after"_s, id2[0]}}, &h));
        ++o.s.surum;
        o.s.degisme = T0 + 2 * SAAT;
        o.saat = T0 + 2 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.s.kayit().notlar[n2].bloklar, (QStringList{id2[0], satir}));
        o.saat = T0 + 4 * SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}), qPrintable(o.hata));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|ikinci"_s, u"0|paragraph|ara yazı"_s, u"0|paragraph|Benim satırım"_s}));
        QCOMPARE(o.s.kayit().notlar.keys(), QStringList{n2});
    }

    // Not silinince Okur'un yazdığı sürüm blokları da gider; kullanıcının değiştirdiği sürüm bloğu ve kendi satırı kalır.
    void test_silinen_notun_surum_bloklari_gider_data()
    {
        QTest::addColumn<QString>("kaynak");
        QTest::addColumn<bool>("degisti");
        for (const QString& k : {u"cakisma"_s, u"defter"_s}) {
            QTest::newRow(qPrintable(k)) << k << false;
            QTest::newRow(qPrintable(k + u"-degisen"_s)) << k << true;
        }
    }
    void test_silinen_notun_surum_bloklari_gider()
    {
        QFETCH(QString, kaynak);
        QFETCH(bool, degisti);
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        const QString benim = o.ekle(par(u"Benim satırım"_s));
        if (kaynak == u"cakisma"_s) {
            o.anytypetaYaz(id[0], {{u"text"_s, u"anytype yazısı"_s}}, T0 + SAAT);
            o.okurdaYaz(N1, u"okur yazısı"_s, T0 + 2 * SAAT);
            o.saat = T0 + 2 * SAAT;
            QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"okur yazısı"_s}), qPrintable(o.hata));
        } else {
            o.okurdaYaz(N1, u"okur yazısı"_s, T0 + SAAT);
            o.saat = T0 + SAAT;
            QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"okur yazısı"_s,
                                  {NotEsitleyici::OncekiSurum{u"telefon"_s, T0 + SAAT / 2, NotBloklari::bloklar(u"ara yazı\n- iki"_s)}}}),
                qPrintable(o.hata));
            QVERIFY(o.sonuc.oncekilerEklendi);
        }
        const QStringList d = o.govde();
        QVERIFY2(d.size() >= 4 && d[1].contains(u"Önceki sürüm · "_s), qPrintable(d.join(u'\n')));
        QCOMPARE(d.last(), u"0|paragraph|Benim satırım"_s);
        QStringList beklenen{u"0|paragraph|Benim satırım"_s};
        if (degisti) {
            const qsizetype i = o.s.kok.indexOf(o.s.kayit().notlar[N1].bloklar.last());
            QVERIFY(i > 0);
            o.anytypetaYaz(o.s.kok[i + 1], {{u"text"_s, u"sürüm notum"_s}}, T0 + 3 * SAAT);
            beklenen = o.govde().mid(1);
        }
        o.saat = T0 + 4 * SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}), qPrintable(o.hata));
        QCOMPARE(o.govde(), beklenen);
        QVERIFY(o.s.kok.contains(benim));
        QVERIFY(o.s.kayit().notlar.isEmpty());
    }

    void test_yazisi_bosaltilan_not_silinmez()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, QString()}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QVERIFY(!o.not_(N1).silindi);
        QCOMPARE(o.notMetni(), QString());
        QVERIFY(o.sonuc.sayfaYaz);
        // Onaylanmamış boş düzenleme yazılmaz.
        Ortam p;
        p.notKur(N1, {par(u"bir"_s)});
        p.komsulariOgren();
        QVERIFY(p.esitle(NotEsitleyici::Duzenleme{N1, u" \n"_s}));
        QCOMPARE(p.yazim(), 0);
    }

    void test_altinda_kullanici_blogu_olan_satir_silinmez()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        o.ekle(par(u"benim"_s), QJsonObject{{u"inside"_s, id[1]}});
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"bir"_s, o.saat);
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"bir"_s}), qPrintable(o.hata));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|"_s, u"1|paragraph|benim"_s}));
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, QStringList{id[0]});
    }

    void test_okuma_ile_yazma_arasinda_degisirse_yazilmaz()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"okur"_s, o.saat);
        o.s.kosulluOncesi = [&](SahteSayfa&) { o.anytypetaYaz(id[0], {{u"text"_s, u"araya giren"_s}}, o.saat - 1000); };
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
        QCOMPARE(o.s.metni(id[0]), u"araya giren"_s);
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|okur"_s, eskiBaslik(u"Anytype"_s, o.saat - 1000), u"1|paragraph|araya giren"_s}));
    }

    void test_yaniti_kaybolan_yazim_kullanici_degisikligi_sayilmaz()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"bir\niki yeni"_s, o.saat);
        o.s.yanitKaybi = true;
        o.s.degisme = o.saat;
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki yeni"_s}));
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki yeni"_s}));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|iki yeni"_s}));
        // Ekleme yapılmış ama yanıtı gelmemiş: satır yerinden ve beklenen özetten tanınır (komşu bilinmese de), kopya olmaz,
        // kendi yazdığımız çakışma sanılıp "Önceki sürüm" eklenmez; ardından Okur'da yine değişse de.
        for (const bool yine : {false, true}) {
            Ortam p;
            p.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
            p.komsulariOgren();
            p.saat = p.s.degisme = T0 + SAAT;
            p.okurdaYaz(N1, u"bir\niki yeni\nüç"_s, p.saat);
            p.s.yanitKaybi = true;
            QVERIFY(!p.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki yeni\nüç"_s}));
            const QString son = yine ? u"bir\niki yeni\nüç dört"_s : u"bir\niki yeni\nüç"_s;
            if (yine) p.okurdaYaz(N1, son, p.saat + 5000);
            QVERIFY(p.esitle(NotEsitleyici::Duzenleme{N1, son}));
            QCOMPARE(p.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|iki yeni"_s, u"0|paragraph|"_s + son.section(u'\n', 2)}));
            QCOMPARE(p.notMetni(), son);
        }
        Ortam p;
        p.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        p.saat = p.s.degisme = T0 + SAAT;
        p.okurdaYaz(N1, u"bir\niki yeni\nüç"_s, p.saat);
        p.s.yanitKaybi = true;
        QVERIFY(!p.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki yeni\nüç"_s}));
        QVERIFY(p.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki yeni\nüç"_s}));
        QCOMPARE(p.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|iki yeni"_s, u"0|paragraph|üç"_s}));
        QCOMPARE(p.s.kayit().notlar[N1].bloklar.size(), 3);
        // Eklenen satırların kimliği bilinip kayıt yazılamadan kesilirse satırlar sahipsiz kalmaz.
        o.okurdaYaz(N1, u"bir\niki yeni\nüç"_s, o.saat + 1000);
        o.s.yamaHatasi = o.s.yamaSayisi + 2;   // ilki not, ikincisi kayıt
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki yeni\nüç"_s}));
        QVERIFY(o.esitle());
        QCOMPARE(o.s.kayit().notlar[N1].bloklar.size(), 3);
        QCOMPARE(o.govde().size(), 3);
        QCOMPARE(o.s.defter.value(u"notyazim"_s), QString());
    }

    // ---- Bayat iş: işin metni kaydın bugünkü metni değilse yazılmaz ----
    void test_bayat_is_daha_yeni_okur_metnini_ezmez()
    {
        // Kuyrukta kalmış not_yaz{A}; sonra telefondan P geldi.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"A masada"_s, T0 + SAAT);
        o.okurdaYaz(N1, u"P telefonda"_s, T0 + 2 * SAAT, u"telefon"_s);
        o.saat = T0 + 3 * SAAT;
        QVERIFY2(o.esitle(NotEsitleyici::Duzenleme{N1, u"**A** masada"_s}), qPrintable(o.hata));
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|P telefonda"_s});
        QCOMPARE(o.notMetni(), u"P telefonda"_s);
        o.anytypetaYaz(id[0], {{u"text"_s, u"P telefonda!"_s}}, o.saat);
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"P telefonda!"_s);
        // Telefonun metni tazeyse bekleme sürer: hiçbir şey yazılmaz.
        Ortam p;
        p.notKur(N1, {par(u"asıl"_s)});
        p.okurdaYaz(N1, u"P"_s, T0 + SAAT, u"telefon"_s);
        p.saat = T0 + SAAT + 1000;
        QVERIFY(p.esitle(NotEsitleyici::Duzenleme{N1, u"A"_s}));
        QCOMPARE(p.yazim(), 0);
    }

    void test_bayat_is_cakismada_yeni_okur_metnini_saklar()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"A masada"_s, T0 + SAAT);
        o.okurdaYaz(N1, u"P telefonda"_s, T0 + 2 * SAAT, u"telefon"_s);
        o.anytypetaYaz(id[0], {{u"text"_s, u"X anytype"_s}}, T0 + 3 * SAAT);
        o.saat = T0 + 4 * SAAT;
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"A masada"_s}));
        QCOMPARE(o.notMetni(), u"X anytype"_s);
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|X anytype"_s, eskiBaslik(u"başka cihaz"_s, T0 + 2 * SAAT), u"1|paragraph|P telefonda"_s}));
    }

    void test_yazarken_degisen_not_eski_isle_ezilmez()
    {
        // PATCH sürerken kullanıcı yazmaya devam etti; iş eski metinle yeniden koştu.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"A"_s, T0 + SAAT);
        o.anytypetaYaz(id[0], {{u"text"_s, u"X anytype"_s}}, T0 + 2 * SAAT);
        o.saat = T0 + 2 * SAAT + 1000;
        o.s.kosulluOncesi = [&](SahteSayfa&) { o.okurdaYaz(N1, u"A uzun yeni yazı"_s, o.saat); };
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"A"_s}));
        QVERIFY(o.sonuc.devamVar);
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"A"_s}));
        QCOMPARE(o.notMetni(), u"A uzun yeni yazı"_s);
        QCOMPARE(o.s.metni(id[0]), u"X anytype"_s);   // yeni yazının kendi işi bekleniyor
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"A uzun yeni yazı"_s}));
        QCOMPARE(o.s.metni(id[0]), u"A uzun yeni yazı"_s);
        QCOMPARE(o.notMetni(), u"A uzun yeni yazı"_s);
        QVERIFY(o.govde().contains(u"1|paragraph|X anytype"_s));
    }

    void test_kesilip_yeniden_denenen_is_iki_tarafi_ayirmaz()
    {
        // Çakışmada Anytype geçti, not.note yazıldı, kayıt yazılamadan kesildi; aynı iş yeniden denenir.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"A"_s, T0 + SAAT);
        o.anytypetaYaz(id[0], {{u"text"_s, u"X anytype"_s}}, T0 + 2 * SAAT);
        o.saat = T0 + 3 * SAAT;
        o.s.yamaHatasi = 2;   // ilki sürüm bloğu, ikincisi kayıt
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"A"_s}));
        QCOMPARE(o.notMetni(), u"X anytype"_s);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"A"_s}));
            QCOMPARE(o.govde(), (QStringList{u"0|paragraph|X anytype"_s, eskiBaslik(u"masa\\_ustu"_s, T0 + SAAT), u"1|paragraph|A"_s}));
            QCOMPARE(o.notMetni(), u"X anytype"_s);
            o.saat += SAAT;
        }
    }

    void test_silinen_notun_eski_isi_yazilmaz()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        o.saat = T0 + SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"bir iki"_s}));
        QCOMPARE(o.yazim(), 0);
        QVERIFY(o.not_(N1).silindi);
    }

    // ---- Motorun vurguyu kendi sırasıyla yazması ----
    void test_motorun_vurgu_bicimi_degisiklik_sayilmaz()
    {
        // Gerçek motorun yazılan → okunan çiftleri.
        const QList<std::pair<QString, QString>> ayni{{u"*dış **iç** dış*"_s, u"*dış* ***iç*** *dış*"_s},
            {u"*a **b***"_s, u"*a* ***b***"_s}, {u"**a****b**"_s, u"**ab**"_s}, {u"**a *b***"_s, u"**a *b***"_s}};
        for (const auto& [x, y] : ayni) QVERIFY2(NotBloklari::ozet({par(x)}) == NotBloklari::ozet({par(y)}), qPrintable(x));
        for (const auto& [x, y] : QList<std::pair<QString, QString>>{{u"*a **b***"_s, u"**a *b***"_s}, {u"*a b*"_s, u"*a* *b*"_s},
                 {u"**a** b"_s, u"**a b**"_s}, {u"*a* ***b***"_s, u"*a* **b**"_s}})
            QVERIFY2(NotBloklari::ozet({par(x)}) != NotBloklari::ozet({par(y)}), qPrintable(x));

        Ortam o;
        o.s.kanonik = [](const QString& t) { QString x = t; return x.replace(u"*dış **iç** dış"_s, u"*dış* ***iç*** *dış"_s); };
        o.notKur(N1, {par(u"asıl"_s)});
        for (int k = 1; k <= 4; ++k) {
            const QString m = u"*dış **iç** dış*"_s + QString(k, u'a');
            o.saat += 5000;
            o.okurdaYaz(N1, NotBloklari::duzMetin(NotBloklari::bloklar(m)), o.saat);
            o.s.degisme = o.saat - 3000;   // bir önceki yazımın anı
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, m}));
            QVERIFY(o.esitle());
            QCOMPARE(o.govde(), QStringList{u"0|paragraph|*dış* ***iç*** *dış*"_s + QString(k, u'a')});
        }
        // Bilinmeyen bir biçimlendirme de: özet geri okunandan alınır.
        Ortam p;
        p.s.kanonik = [](const QString& t) { QString x = t; return x.replace(u"**z**"_s, u"*z*"_s); };
        p.notKur(N1, {par(u"asıl"_s)});
        p.okurdaYaz(N1, u"z"_s, T0 + SAAT);
        p.saat = T0 + SAAT;
        QVERIFY(p.esitle(NotEsitleyici::Duzenleme{N1, u"**z**"_s}));
        p.okurdaYaz(N1, u"z 2"_s, T0 + 2 * SAAT);
        p.saat = T0 + 2 * SAAT;
        QVERIFY(p.esitle(NotEsitleyici::Duzenleme{N1, u"z 2"_s}));
        QCOMPARE(p.govde(), QStringList{u"0|paragraph|z 2"_s});
    }

    // ---- Anytype'ta Enter: bölünen ve eklenen satırlar ----
    void test_bolunen_satir_notta_kalir_data()
    {
        QTest::addColumn<bool>("ust");
        QTest::addColumn<QString>("kalan");    // kayıtlı blokta kalan
        QTest::addColumn<QStringList>("yeni"); // yeni bloklar, sayfa sırasıyla
        QTest::addColumn<QString>("not_");
        const QString a = u"birinci cümle."_s, b = u"ikinci cümle."_s;
        QTest::newRow("alt") << false << a << QStringList{b} << a + u'\n' + b;
        QTest::newRow("üst") << true << b << QStringList{a} << a + u'\n' + b;
        QTest::newRow("sonda üst") << true << QString() << QStringList{a + u' ' + b} << a + u' ' + b;
        QTest::newRow("başta alt") << false << QString() << QStringList{a + u' ' + b} << a + u' ' + b;
        QTest::newRow("üçe") << false << u"birinci"_s << QStringList{u"cümle."_s, b} << u"birinci\ncümle.\n"_s + b;
    }
    void test_bolunen_satir_notta_kalir()
    {
        QFETCH(bool, ust);
        QFETCH(QString, kalan);
        QFETCH(QStringList, yeni);
        QFETCH(QString, not_);
        for (const bool komsuBilinir : {false, true}) {
            Ortam o;
            o.ekle(par(u"eski serbest"_s));
            const QStringList id = o.notKur(N1, {par(u"birinci cümle. ikinci cümle."_s)});
            o.ekle(par(u"eski serbest 2"_s));
            if (komsuBilinir) o.komsulariOgren();
            QString capa = id[0];
            QStringList yeniId;
            for (const QString& y : yeni) {
                yeniId << o.ekle(par(y), ust ? QJsonObject{{u"before"_s, id[0]}} : QJsonObject{{u"after"_s, capa}});
                capa = yeniId.last();
            }
            o.anytypetaYaz(id[0], {{u"text"_s, kalan}}, T0 + SAAT);
            o.saat = T0 + 2 * SAAT;
            const QStringList govde = o.govde();
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            QVERIFY2(NotBloklari::ayniMetin(o.notMetni(), not_), qPrintable(o.notMetni()));
            QCOMPARE(o.govde(), govde);
            QCOMPARE(o.s.kayit().notlar[N1].bloklar, ust ? yeniId + id : id + yeniId);
            const int once = o.yazim();
            QVERIFY(o.esitle());
            QCOMPARE(o.yazim(), once);
        }
    }

    void test_anytypeta_eklenen_satir_nota_katilir()
    {
        Ortam o;
        o.ekle(par(u"eski üst"_s));
        const QStringList id = o.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        o.ekle(par(u"eski alt"_s));
        o.komsulariOgren();
        o.s.degisme = T0 + SAAT;
        o.ekle(blok(u"bulleted_list_item"_s, u"**üç**"_s), {{u"after"_s, id[1]}});
        o.ekle(par(u"sıfır"_s), {{u"before"_s, id[0]}});
        o.ekle(par(u"bir buçuk"_s), {{u"after"_s, id[0]}});
        o.saat = T0 + 2 * SAAT;
        const QStringList govde = o.govde();
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"sıfır\nbir\nbir buçuk\niki\nüç"_s);
        QCOMPARE(o.govde(), govde);
        QCOMPARE(o.s.kayit().notlar[N1].bloklar.size(), 5);
        const int once = o.yazim();
        for (int i = 0; i < 2; ++i) QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
        // Katılan satırlar artık notundur: Okur'da düzenlenir, silinir.
        o.okurdaYaz(N1, u"bir\nüç 2"_s, o.saat + 1000);
        o.saat += SAAT;
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"bir\n- üç 2"_s}));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|eski üst"_s, u"0|paragraph|bir"_s, u"0|bulleted_list_item|üç 2"_s, u"0|paragraph|eski alt"_s}));
    }

    void test_eski_komsu_katilmaz()
    {
        // Eski kayıtta komşu bilinmez: bitişik yazı ilk taramada öğrenilir, katılmaz; sonra eklenen katılır.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        const QString eski = o.ekle(par(u"benim"_s));
        o.saat = T0 + SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir"_s);
        QCOMPARE(o.s.kayit().notlar[N1].komsu, (QStringList{o.kayit.bolumler[0].toggle, eski}));
        const int once = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), once);
        o.ekle(par(u"iki"_s), {{u"after"_s, id[0]}});
        o.s.degisme = o.saat;
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir\niki"_s);
        // Bölünen satırın parçasına benzese de eski komşu katılmaz.
        Ortam p;
        const QStringList pid = p.notKur(N1, {par(u"bir cümle"_s)});
        p.ekle(par(u"cümle"_s));
        p.komsulariOgren();
        p.anytypetaYaz(pid[0], {{u"text"_s, u"bir"_s}}, T0 + SAAT);
        p.saat = T0 + 2 * SAAT;
        QVERIFY(p.esitle());
        QCOMPARE(p.notMetni(), u"bir"_s);
        // Eski komşu yerinden kalkınca ötesindeki eski yazı yeni sanılmaz.
        const QString ote = o.ekle(par(u"öte"_s));
        QVERIFY(o.esitle());
        o.anytypetaSil(eski, o.saat);
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir\niki"_s);
        QCOMPARE(o.s.kayit().notlar[N1].komsu.value(1), ote);
    }

    void test_bos_satir_serbest_tutar()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.komsulariOgren();
        const QString bos = o.ekle(par(QString()));
        o.s.degisme = T0 + SAAT;
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, id);
        QCOMPARE(o.yazim(), 0);
        // Enter'dan hemen sonra tarama gelmişti; kullanıcı satırı sonra doldurdu: nota katılır.
        o.anytypetaYaz(bos, {{u"text"_s, u"iki"_s}}, o.saat);
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir\niki"_s);
        // Araya boş satır bırakılan yazı serbesttir.
        o.ekle(par(QString()));
        o.ekle(par(u"serbest"_s));
        o.s.degisme = o.saat;
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir\niki"_s);
    }

    void test_serbest_kalan_bloklar_data()
    {
        QTest::addColumn<QJsonArray>("bloklar");
        QTest::newRow("resim ve ardı") << QJsonArray{QJsonObject{{u"type"_s, u"image"_s}}, par(u"x"_s)};
        QTest::newRow("renkli") << QJsonArray{blok(u"paragraph"_s, u"x"_s, {{u"color"_s, u"red"_s}})};
        QTest::newRow("önceki sürüm ve ardı") << QJsonArray{par(u"<font color=\"grey\">Önceki sürüm · Anytype · 1 Oca 2026 10:00</font>"_s), par(u"x"_s)};
        QTest::newRow("rengi silinmiş sürüm başlığı") << QJsonArray{par(u"Okur'daki sürüm · masa · 1 Oca 2026 10:00"_s)};
        QTest::newRow("eklendi etiketi ve ardı") << QJsonArray{par(SayfaYazici::EKLENDI_ETIKETI), par(u"x"_s)};
        QTest::newRow("toggle") << QJsonArray{blok(u"toggle"_s, u"x"_s)};
    }
    void test_serbest_kalan_bloklar()
    {
        QFETCH(QJsonArray, bloklar);
        // Notun ardında.
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        o.komsulariOgren();
        for (const QJsonValue& v : bloklar) o.ekle(v.toObject());
        // Girintili çocuk da serbesttir.
        o.ekle(par(u"çocuk"_s), {{u"inside"_s, o.kayit.notlar[N1].bloklar[0]}});
        o.s.degisme = T0 + SAAT;
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir"_s);
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, o.kayit.notlar[N1].bloklar);
        // İki satırın arasında: yalnız yazı olan ve etiketin ardında olmayan katılır.
        Ortam p;
        const QStringList id = p.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        for (qsizetype k = bloklar.size() - 1; k >= 0; --k) p.ekle(bloklar[k].toObject(), {{u"after"_s, id[0]}});
        p.s.degisme = T0 + SAAT;
        p.saat = T0 + 2 * SAAT;
        QVERIFY(p.esitle());
        const bool resim = QByteArray(QTest::currentDataTag()) == "resim ve ardı", surum = QByteArray(QTest::currentDataTag()) == "önceki sürüm ve ardı";
        QCOMPARE(p.notMetni(), resim || surum ? u"bir\nx\niki"_s : u"bir\niki"_s);
    }

    void test_iki_notun_arasindaki_yeni_satir_usttekinindir()
    {
        for (const QString& alt : {u"n0"_s, u"n2"_s}) {   // notlar anahtar sırasıyla işlenir: alttaki önce ya da sonra
            Ortam o;
            const QStringList a = o.notKur(N1, {par(u"bir"_s)});
            const QStringList b = o.notKur(alt, {par(u"ikinci cümle. üçüncü cümle."_s)});
            o.komsulariOgren();
            o.ekle(par(u"yeni"_s), {{u"after"_s, a[0]}});
            o.ekle(par(u"ikinci cümle."_s), {{u"before"_s, b[0]}});   // alttaki not üst kipte bölündü
            o.anytypetaYaz(b[0], {{u"text"_s, u"üçüncü cümle."_s}}, T0 + SAAT);
            o.saat = T0 + 2 * SAAT;
            QVERIFY(o.esitle());
            QCOMPARE(o.notMetni(), u"bir\nyeni"_s);
            QCOMPARE(o.notMetni(alt), u"ikinci cümle.\nüçüncü cümle."_s);
            const int once = o.yazim();
            QVERIFY(o.esitle());
            QCOMPARE(o.yazim(), once);
        }
    }

    void test_belirsiz_kayitta_satir_katilmaz()
    {
        // Yarım kalmış eklemenin sahipsiz blokları ya da eksik kayıt parçası varken yeni yazı kullanıcının sayılamaz.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.komsulariOgren();
        o.ekle(par(u"Okur'un yarım bloğu"_s));
        o.s.defter[u"yetim"_s] = u"{\"b\":[]}"_s;
        o.saat = T0 + SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir"_s);
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, id);
        QCOMPARE(o.yazim(), 0);   // komşu da öğrenilmez
    }

    // ---- Yarım kalan iş: eklediği satır komşu nota girmez ----
    void test_yarim_eklemenin_satiri_komsu_nota_girmez_data()
    {
        QTest::addColumn<int>("kesinti");   // 0: kayıt yazımı 409, 1: kayıt yazılamadı, 2: eklemenin yanıtı gelmedi
        QTest::addColumn<int>("sonra");     // n1: 0 Okur'da silinir, 1 masada, 2 telefonda yeniden yazılır
        const char* k[] = {"409", "kesildi", "yanıtsız"};
        const char* z[] = {"n1 silinir", "n1 masada", "n1 telefonda"};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) QTest::addRow("%s, %s", k[i], z[j]) << i << j;
    }
    void test_yarim_eklemenin_satiri_komsu_nota_girmez()
    {
        QFETCH(int, kesinti);
        QFETCH(int, sonra);
        const QString n2 = u"n2"_s, iki = u"yeni baş satır\nikinci not"_s;
        Ortam o;
        o.notKur(N1, {par(u"birinci not"_s)});
        o.notKur(n2, {par(u"ikinci not"_s)});
        const QString uzak = o.ekle(blok(u"toggle"_s, u"Başka yer"_s));
        QVERIFY(o.esitle());
        o.saat = T0 + SAAT;
        o.okurdaYaz(n2, iki, o.saat, u"telefon"_s);
        o.saat += SAAT;
        std::function<void(SahteSayfa&)> araya;
        int kacinci = 0;
        araya = [&](SahteSayfa& s) {
            if (++kacinci == 1) s.kosulluOncesi = araya;   // ilki not, ikincisi kayıt
            else o.anytypetaYaz(uzak, {{u"text"_s, u"Başka yer, yazıyor"_s}}, o.saat);
        };
        if (kesinti == 0) o.s.kosulluOncesi = araya;
        if (kesinti == 1) o.s.yamaHatasi = o.s.yamaSayisi + 2;
        if (kesinti == 2) o.s.yanitKaybi = true;
        QVERIFY(!o.esitle());
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"birinci not"_s);
        QCOMPARE(o.notMetni(n2), iki);
        QCOMPARE(o.govde().mid(0, 3), (QStringList{u"0|paragraph|birinci not"_s, u"0|paragraph|yeni baş satır"_s, u"0|paragraph|ikinci not"_s}));
        QCOMPARE(o.s.kayit().notlar[N1].bloklar.size(), 1);
        QCOMPARE(o.s.kayit().notlar[n2].bloklar.size(), 2);
        o.saat += SAAT;
        if (sonra == 0) {
            o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        } else {
            o.okurdaYaz(N1, u"birinci"_s, o.saat, sonra == 1 ? CIHAZ : u"telefon"_s);
            QVERIFY(sonra == 1 ? o.esitle(NotEsitleyici::Duzenleme{N1, u"birinci"_s}) : o.esitle());
        }
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
        }
        QCOMPARE(o.notMetni(n2), iki);
        QCOMPARE(o.govde().filter(u"yeni baş satır"_s).size(), 1);
    }

    void test_yaniti_gelmeyen_paketten_onceki_satirlar_bilinir()
    {
        // Çok işlemli not birden çok PATCH ister: ilki satırı ekler, ikincisi düşer. İlkinin satırı yine n2'nindir.
        Ortam o;
        const QString n2 = u"n2"_s;
        QJsonArray uzun;
        QStringList yeni{u"baş"_s};
        for (int i = 0; i < 600; ++i) {
            uzun << par(u"satır %1"_s.arg(i));
            yeni << u"değişti %1"_s.arg(i);
        }
        yeni.insert(2, u"satır 0"_s);   // hizalama: başa ekleme, gerisi güncelleme
        yeni.removeAt(1);
        o.notKur(N1, {par(u"birinci not"_s)});
        o.notKur(n2, uzun);
        o.komsulariOgren();
        for (const bool uygulandi : {false, true}) {
            if (uygulandi) {
                yeni[0] = u"baş 2"_s;
                yeni.insert(1, u"baş"_s);
                for (int i = 3; i < yeni.size(); ++i) yeni[i] += u" yine"_s;
            }
            o.saat += SAAT;
            o.okurdaYaz(n2, yeni.join(u'\n'), o.saat, u"telefon"_s);
            o.saat += SAAT;
            int kacinci = 0;
            std::function<void(SahteSayfa&)> ikinci = [&](SahteSayfa& s) {
                if (++kacinci == 1) s.kosulluOncesi = ikinci;
                else if (uygulandi) s.yanitKaybi = true;
                else s.yamaHatasi = s.yamaSayisi + 1;
            };
            o.s.kosulluOncesi = ikinci;
            QVERIFY(!o.esitle());
            QCOMPARE(kacinci, 2);
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            QCOMPARE(o.notMetni(), u"birinci not"_s);
            QCOMPARE(o.notMetni(n2), yeni.join(u'\n'));
            QStringList beklenen{u"0|paragraph|birinci not"_s};
            for (const QString& y : std::as_const(yeni)) beklenen << u"0|paragraph|"_s + y;
            QCOMPARE(o.govde(), beklenen);
            QCOMPARE(o.s.kayit().notlar[n2].bloklar.size(), yeni.size());
        }
    }

    void test_taninmayan_yarim_ekleme_hicbir_nota_katilmaz_data()
    {
        QTest::addColumn<bool>("etagsiz");
        QTest::addColumn<bool>("kayitYeni");   // öbür cihaz n2'nin kaydını bu arada yeniledi: niyet bayat
        QTest::newRow("olağan") << false << false;
        QTest::newRow("etag yok") << true << false;
        QTest::newRow("kayıt yenilenmiş") << false << true;
    }
    void test_taninmayan_yarim_ekleme_hicbir_nota_katilmaz()
    {
        QFETCH(bool, etagsiz);
        QFETCH(bool, kayitYeni);
        // Yanıtı gelmeyen satırı kullanıcı o arada değiştirdi: kimin olduğu bilinemez. Masadaki iş yalnız n2'yi ele alır; n1
        // sonraki taramada da onu kendine katmaz.
        Ortam o;
        const QString n2 = u"n2"_s;
        o.notKur(N1, {par(u"birinci not"_s)});
        o.notKur(n2, {par(u"ikinci not"_s)});
        o.komsulariOgren();
        o.saat = T0 + SAAT;
        o.okurdaYaz(n2, u"baş\nikinci not"_s, o.saat);
        o.s.yanitKaybi = true;
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{n2, u"baş\nikinci not"_s}));
        const QString kayip = o.s.kok[2];
        o.anytypetaYaz(kayip, {{u"text"_s, u"baş değişti"_s}}, o.saat);
        if (kayitYeni) {
            EslemeKaydi k = o.s.kayit();
            o.anytypetaYaz(k.notlar[n2].bloklar[0], {{u"text"_s, u"ikinci not."_s}}, o.saat);
            k.notlar[n2].ozet = NotBloklari::ozet({par(u"ikinci not."_s)});
            k.notlar[n2].hlc = o.okurdaYaz(n2, u"ikinci not."_s, o.saat + 1000, u"obur"_s);
            o.kayit = k;
            o.kayitKoy();
            o.saat += 2000;
            o.okurdaYaz(n2, u"baş\nikinci not"_s, o.saat);
        }
        o.s.etagsiz = etagsiz;
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{n2, u"baş\nikinci not"_s}));
        o.s.etagsiz = false;
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
            QCOMPARE(o.notMetni(), u"birinci not"_s);
            QCOMPARE(o.notMetni(n2), u"baş\nikinci not"_s);
            QVERIFY(o.govde().contains(u"0|paragraph|baş değişti"_s));
        }
        // Reddedilen (409) ekleme ise hiç yapılmamıştır: kullanıcının yeni satırı yine nota katılır.
        o.okurdaYaz(n2, u"baş\nikinci not\nson"_s, o.saat, u"telefon"_s);
        o.saat += SAAT;
        o.s.kosulluOncesi = [&](SahteSayfa&) { o.ekle(par(u"n1'in yeni satırı"_s), {{u"after"_s, o.s.kayit().notlar[N1].bloklar[0]}}); };
        QVERIFY(!o.esitle());
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"birinci not\nn1'in yeni satırı"_s);
        QCOMPARE(o.notMetni(n2), u"baş\nikinci not\nson"_s);
    }

    void test_obur_cihazin_sahiplendigi_satir_iki_nota_girmez()
    {
        // Bu cihaz n2'nin başına satır ekledi, kaydı yazamadı; öbür cihaz satırı n1'e katıp kaydı yazdı.
        Ortam o;
        const QString n2 = u"n2"_s;
        o.notKur(N1, {par(u"birinci not"_s)});
        o.notKur(n2, {par(u"ikinci not"_s)});
        o.komsulariOgren();
        o.saat = T0 + SAAT;
        o.okurdaYaz(n2, u"baş\nikinci not"_s, o.saat, u"telefon"_s);
        o.saat += SAAT;
        o.s.yamaHatasi = o.s.yamaSayisi + 2;
        QVERIFY(!o.esitle());
        const QString bas = o.s.kok[2];
        QCOMPARE(o.s.metni(bas), u"baş"_s);
        EslemeKaydi k = o.s.kayit();
        k.notlar[N1].bloklar << bas;
        k.notlar[N1].ozet = NotBloklari::ozet({par(u"birinci not"_s), par(u"baş"_s)});
        k.notlar[N1].hlc = o.okurdaYaz(N1, u"birinci not\nbaş"_s, o.saat, u"obur"_s);
        o.kayit = k;
        o.kayitKoy();
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
            const EslemeKaydi son = o.s.kayit();
            QVERIFY(son.notlar[N1].bloklar.contains(bas));
            QVERIFY(!son.notlar[n2].bloklar.contains(bas));
            QCOMPARE(o.notMetni(n2), u"baş\nikinci not"_s);
        }
    }

    void test_rastgele_kesintide_satir_kaybolmaz_data()
    {
        QTest::addColumn<quint32>("tohum");
        for (quint32 t = 1; t <= 20; ++t) QTest::addRow("tohum %u", t) << t;   // ortak fikstürde tohum başına bir örnek
    }
    void test_rastgele_kesintide_satir_kaybolmaz()
    {
        // Komşu iki not; iki tarafta rastgele satır ekleme, silme, değiştirme ve rastgele düşen yazımlar. Kimsenin silmediği
        // satır (adıyla izlenir) sayfada ya da Okur'da durur, iki nota girmez; kesintiler bitince iki taraf birbirini tutar.
        QFETCH(quint32, tohum);
        QRandomGenerator r(tohum);
        Ortam o;
        const QString n2 = u"n2"_s;
        const QStringList notlar{N1, n2};
        int sayac = 0;
        QSet<QString> canli, anytypeSildi;
        QHash<QString, QString> onceki;   // notun bir önceki Okur metni
        auto ad = [&] {
            const QString a = u"s%1"_s.arg(++sayac);
            canli.insert(a);
            return a;
        };
        static const QRegularExpression adi(u"s\\d+"_s);
        auto adlar = [](const QString& m) {
            QStringList l;
            for (auto it = adi.globalMatch(m); it.hasNext();) l << it.next().captured();
            return l;
        };
        o.ekle(par(ad()));
        o.notKur(N1, {par(ad()), par(ad())});
        o.notKur(n2, {par(ad())});
        o.ekle(par(ad()));
        o.komsulariOgren();
        for (int adim = 0; adim < 300; ++adim) {
            const QString n = notlar[r.bounded(2)];
            std::optional<NotEsitleyici::Duzenleme> is;
            const QByteArray yer = QByteArray::number(adim);
            o.saat += r.bounded(2) ? SAAT : 60 * 1000;
            const QStringList satirlar = o.s.kayit().notlar.value(n).bloklar;
            const QString okurMetni = o.notMetni(n);
            switch (r.bounded(8)) {
            case 6:
            case 7: {   // telefonda bir önceki metin aynen geri konur (Anytype'ta silinmiş satırın dönmesi beklenmez)
                const QString e = onceki.value(n);
                if (e.isEmpty() || e == okurMetni) break;
                for (const QString& a : adlar(okurMetni)) canli.remove(a);
                for (const QString& a : adlar(e))
                    if (!anytypeSildi.contains(a) && !adlar(o.notMetni(n == N1 ? n2 : N1)).contains(a)) canli.insert(a);
                o.okurdaYaz(n, e, o.saat, u"telefon"_s);
                break;
            }
            case 0:
            case 1: {   // Okur'da satır eklenir, bazen biri silinir
                QStringList l = o.notMetni(n).split(u'\n');
                if (l.size() > 1 && r.bounded(3) == 0)
                    for (const QString& a : adlar(l.takeAt(r.bounded(int(l.size()))))) canli.remove(a);
                l.insert(r.bounded(int(l.size()) + 1), ad());
                const bool masada = r.bounded(2);
                o.okurdaYaz(n, l.join(u'\n'), o.saat, masada ? CIHAZ : u"telefon"_s);
                if (masada) is = NotEsitleyici::Duzenleme{n, l.join(u'\n')};
                break;
            }
            case 2:   // Anytype'ta notun yanına ya da arasına
                if (const QString id = satirlar.value(r.bounded(int(satirlar.size()))); o.s.d.contains(id)) {
                    o.ekle(par(ad()), {{r.bounded(2) ? u"after"_s : u"before"_s, id}});
                    o.s.degisme = o.saat;
                }
                break;
            case 3:   // Anytype'ta satır değişir
                if (const QString id = satirlar.value(r.bounded(int(satirlar.size()))); o.s.d.contains(id))
                    o.anytypetaYaz(id, {{u"text"_s, o.s.metni(id) + u" x"_s}}, o.saat);
                break;
            case 4:   // Anytype'ta satır silinir (not bütünüyle silinmez)
                if (const QString id = satirlar.value(r.bounded(int(satirlar.size()))); satirlar.size() > 2 && o.s.d.contains(id)) {
                    for (const QString& a : adlar(o.s.metni(id))) {
                        canli.remove(a);
                        anytypeSildi.insert(a);
                    }
                    o.anytypetaSil(id, o.saat);
                }
                break;
            default: break;
            }
            if (o.notMetni(n) != okurMetni) onceki[n] = okurMetni;
            const int kesinti = r.bounded(6), kacinci = r.bounded(1, 4);
            // Bu işin `kacinci`. koşullu yamasından hemen önce: etag değişir, yama düşer ya da yanıt kaybolur (veriyle
            // anlatılır: ortak fikstüre girer).
            using KK = SahteSayfa::KosulluKesinti;
            if (kesinti < 3) {
                o.s.kosulluKesinti = kesinti == 0 ? KK::Etag : kesinti == 1 ? KK::Yama : KK::Yanit;
                o.s.kosulluKesintiSirasi = o.s.kosulluSayisi + kacinci;
            }
            o.esitle(is);
            o.s.kosulluKesinti = KK::Yok;
            o.s.yamaHatasi = 0;
            o.s.yanitKaybi = false;
            const bool durulsun = adim % 10 == 9;
            for (int i = 0; durulsun && i < 4; ++i) {
                o.saat += SAAT;
                QVERIFY2(o.esitle(), qPrintable(o.hata));
            }

            const QStringList bir = adlar(o.notMetni()), iki = adlar(o.notMetni(n2));
            for (const QString& a : bir) QVERIFY2(!iki.contains(a), yer + " iki notta: " + a.toUtf8());
            const EslemeKaydi kayit = o.s.kayit();
            for (const QString& id : kayit.notlar[N1].bloklar) QVERIFY2(!kayit.notlar[n2].bloklar.contains(id), yer + " blok iki notta");
            QSet<QString> duran(bir.begin(), bir.end());
            for (const QString& a : iki) duran.insert(a);
            for (const QString& s : o.s.duzen())
                for (const QString& a : adlar(s)) duran.insert(a);
            for (const QString& a : std::as_const(canli)) QVERIFY2(duran.contains(a), yer + " kayboldu: " + a.toUtf8());
            if (!durulsun) continue;
            for (const QString& x : notlar) {
                QStringList l;
                for (const QString& id : kayit.notlar[x].bloklar) l << o.s.metni(id);
                QVERIFY2(NotBloklari::ayniMetin(o.notMetni(x), l.join(u'\n')), yer + ' ' + o.notMetni(x).toUtf8() + " ≠ " + l.join(u'\n').toUtf8());
            }
        }
    }

    void test_eksik_okunan_notun_farki_gizlenmez()
    {
        // İki notta birden kayıtlı satır (eski kayıt): n1'den silinince n2 kendi eksiğini sonraki taramada görür.
        Ortam o;
        const QString n2 = u"n2"_s;
        const QStringList a = o.notKur(N1, {par(u"bir"_s), par(u"ortak"_s)});
        const QStringList b = o.notKur(n2, {par(u"iki"_s)});
        o.kayit.notlar[n2].bloklar = {a[1], b[0]};
        o.kayit.notlar[n2].ozet = NotBloklari::ozet({par(u"ortak"_s), par(u"iki"_s)});
        o.belgeYaz(n2, u"ortak\niki"_s, o.kayit.notlar[n2].hlc);
        o.komsulariOgren();
        o.okurdaYaz(N1, u"bir"_s, T0 + SAAT, u"telefon"_s);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|iki"_s}));
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(n2), u"iki"_s);
    }

    // ---- Kullanıcının eski yazısı: boş satırın ötesi, notun satırları arasında kalan ----
    void test_bos_satirin_otesi_serbest_kalir_data()
    {
        QTest::addColumn<bool>("ust");
        QTest::addColumn<bool>("dolar");   // boş satır doldurulur; yoksa silinir
        QTest::addColumn<int>("bosluk");
        for (const bool ust : {false, true})
            for (const bool dolar : {false, true})
                for (const int b : {1, 2}) QTest::addRow("%s, %s, %d", ust ? "üst" : "alt", dolar ? "dolar" : "silinir", b) << ust << dolar << b;
    }
    void test_bos_satirin_otesi_serbest_kalir()
    {
        QFETCH(bool, ust);
        QFETCH(bool, dolar);
        QFETCH(int, bosluk);
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"not"_s)});
        o.komsulariOgren();
        const QString yon = ust ? u"before"_s : u"after"_s;
        QString uc = id[0];
        QStringList bos;
        for (int i = 0; i < bosluk; ++i) bos << (uc = o.ekle(par(QString()), {{yon, uc}}));
        const QString benim = o.ekle(par(u"benim serbest yazım"_s), {{yon, uc}});
        o.s.degisme = T0 + SAAT;
        o.saat = T0 + 2 * SAAT;
        for (int i = 0; i < 2; ++i) QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"not"_s);
        for (const QString& b : std::as_const(bos))
            if (dolar) o.anytypetaYaz(b, {{u"text"_s, u"dolu"_s}}, o.saat);
            else o.anytypetaSil(b, o.saat);
        o.saat += SAAT;
        for (int i = 0; i < 2; ++i) QVERIFY(o.esitle());
        const QString dolu = QStringList(dolar ? bosluk : 0, u"dolu"_s).join(u'\n');
        QCOMPARE(o.notMetni(), !dolar ? u"not"_s : ust ? dolu + u"\nnot"_s : u"not\n"_s + dolu);   // Enter'la açılan satır notundur
        o.saat += SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        // Kullanıcının doldurduğu satır da onundur (P20); yalnız Okur'un satırı gider.
        QStringList kalan(dolar ? bosluk : 0, u"0|paragraph|dolu"_s);
        kalan.insert(ust ? 0 : kalan.size(), u"0|paragraph|benim serbest yazım"_s);
        QCOMPARE(o.govde(), kalan);
        QVERIFY(o.s.d.contains(benim));
    }

    void test_notun_satirlari_arasinda_kalan_eski_yazi_serbesttir_data()
    {
        QTest::addColumn<int>("kip");
        QTest::newRow("son satır altına taşınır") << 0;
        QTest::newRow("ilk satır üstüne taşınır") << 1;
        QTest::newRow("taşınır, aradakinin biri silinir") << 2;
        QTest::newRow("taşınır, geri taşınır") << 3;
        QTest::newRow("taşınır, üst satır silinir") << 4;
        QTest::newRow("not bütünüyle eski yazının önüne taşınır") << 5;
        QTest::newRow("not bütünüyle eski yazının ardına taşınır") << 6;
    }
    void test_notun_satirlari_arasinda_kalan_eski_yazi_serbesttir()
    {
        QFETCH(int, kip);
        const bool ust = kip == 1 || kip == 5;   // eski yazı notun üstünde
        const QStringList serbest{u"eski serbest 1"_s, u"eski serbest 2"_s};
        Ortam o;
        QStringList eski;
        if (ust)
            for (const QString& s : serbest) eski << o.ekle(par(s));
        const QStringList id = o.notKur(N1, {par(u"a"_s), par(u"b"_s), par(u"c"_s)});
        if (!ust)
            for (const QString& s : serbest) eski << o.ekle(par(s));
        o.komsulariOgren();
        auto tasi = [&](const QString& b, const QString& yon, const QString& capa) {
            QString h;
            if (!o.s.islemUygula({{u"op"_s, u"move_block"_s}, {u"id"_s, b}, {yon, capa}}, &h)) qFatal("%s", qPrintable(h));
            ++o.s.surum;
            o.s.degisme = o.saat;
        };
        auto esitle = [&] {
            for (int i = 0; i < 2; ++i) {
                o.saat += SAAT;
                QVERIFY2(o.esitle(), qPrintable(o.hata));
                QVERIFY2(!o.notMetni().contains(u"serbest"_s), qPrintable(o.notMetni()));
            }
        };
        if (kip == 1) tasi(id[0], u"before"_s, eski[0]);
        else if (kip == 5) for (const QString& b : id) tasi(b, u"before"_s, eski[0]);
        else if (kip == 6) for (auto b = id.rbegin(); b != id.rend(); ++b) tasi(*b, u"after"_s, eski[1]);
        else tasi(id[2], u"after"_s, eski[1]);
        esitle();
        QCOMPARE(o.notMetni(), u"a\nb\nc"_s);
        if (kip == 2) o.anytypetaSil(eski[0], o.saat);
        if (kip == 3) tasi(id[2], u"after"_s, id[1]);
        if (kip == 4) o.anytypetaSil(id[1], o.saat);
        esitle();
        o.saat += SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QStringList beklenen;
        for (const QString& s : serbest) beklenen << u"0|paragraph|"_s + s;
        QCOMPARE(o.govde(), kip == 2 ? beklenen.mid(1) : beklenen);
    }

    void test_komsusu_tasininca_eski_yazi_katilmaz_data()
    {
        QTest::addColumn<int>("kip");
        QTest::newRow("alttaki iki paragraf yer değiştirir") << 0;
        QTest::newRow("üstteki iki paragraf yer değiştirir") << 1;
        QTest::newRow("Önceki sürüm bloğu aşağı taşınır") << 2;
        QTest::newRow("alttaki not aşağı taşınır") << 3;
        QTest::newRow("araya resim ve boş satır") << 4;
        QTest::newRow("alttaki iki satırlık not aşağı taşınır") << 5;
    }
    void test_komsusu_tasininca_eski_yazi_katilmaz()
    {
        // Notun hemen yanındaki blok eski yazının ötesine sürüklenir: aradaki yazı yeni değildir.
        QFETCH(int, kip);
        Ortam o;
        const QString eski = u"eski yazım"_s;
        QString a, b;
        if (kip == 1) {
            b = o.ekle(par(eski));
            a = o.ekle(par(u"komşu"_s));
        }
        const QStringList id = o.notKur(N1, {par(u"not"_s)});
        if (kip == 0 || kip == 4) a = o.ekle(par(u"komşu"_s));
        if (kip == 3) a = o.notKur(u"n2"_s, {par(u"öbür not"_s)}).value(0);
        QStringList obur;
        if (kip == 5) obur = o.notKur(u"n2"_s, {par(u"öbür"_s), par(u"not"_s)});
        if (kip == 4) {
            o.ekle(QJsonObject{{u"type"_s, u"image"_s}});
            o.ekle(par(QString()));
        }
        if (kip != 1) b = o.ekle(par(eski));
        QVERIFY(o.esitle());
        if (kip == 2) {
            o.saat += SAAT;
            o.anytypetaYaz(id[0], {{u"text"_s, u"not anytype"_s}}, o.saat);
            o.saat += SAAT;
            o.okurdaYaz(N1, u"not"_s, o.saat);
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, u"**not**"_s}));
            a = o.s.kok[2];
            QVERIFY(o.s.metni(a).contains(u"Önceki sürüm"_s));
        }
        for (int i = 0; i < 2; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
        }
        QString h;
        for (const QString& x : kip == 5 ? QStringList{obur[1], obur[0]} : QStringList{a})
            QVERIFY(o.s.islemUygula({{u"op"_s, u"move_block"_s}, {u"id"_s, x}, {kip == 1 ? u"before"_s : u"after"_s, b}}, &h));
        ++o.s.surum;
        o.s.degisme = o.saat;
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
            QCOMPARE(o.notMetni(), u"not"_s);
        }
        // Sonra yazılan satır yine katılır.
        o.ekle(par(u"yeni"_s), {{kip == 1 ? u"before"_s : u"after"_s, id[0]}});
        o.s.degisme = o.saat;
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), kip == 1 ? u"yeni\nnot"_s : u"not\nyeni"_s);
    }

    // ---- Not Okur'da silinince yalnız Okur'un blokları gider ----
    void test_katilan_satir_notla_silinmez_data()
    {
        QTest::addColumn<int>("kip");
        QTest::newRow("altta") << 0;
        QTest::newRow("üstte") << 1;
        QTest::newRow("arada") << 2;
        QTest::newRow("Okur'da düzeltilmiş") << 3;
        QTest::newRow("silmeyle aynı işte katılan") << 4;
        QTest::newRow("silme yarıda kalır") << 5;
        QTest::newRow("başka notun satırları arasında") << 6;
        QTest::newRow("katıldıktan sonra bölünmüş") << 7;
    }
    void test_katilan_satir_notla_silinmez()
    {
        QFETCH(int, kip);
        const QString n0 = u"n0"_s, n2 = u"n2"_s, benim = u"benim satırım"_s;
        Ortam o;
        QStringList dis = o.notKur(n0, {par(u"önceki not"_s)});
        if (kip == 1) o.ekle(par(u"eski serbest"_s));   // üstteki satır önceki notun olmasın
        const QStringList id = o.notKur(N1, {par(u"a"_s), par(u"b"_s)});
        if (kip == 6) {
            dis << o.ekle(par(u"önceki notun sonu"_s));
            o.kayit.notlar[n0].bloklar = o.kayit.notlar[n0].kendi = dis;
            o.kayit.notlar[n0].ozet = NotBloklari::ozet({par(u"önceki not"_s), par(u"önceki notun sonu"_s)});
            o.belgeYaz(n0, u"önceki not\nönceki notun sonu"_s, o.kayit.notlar[n0].hlc);
        }
        o.notKur(n2, {par(u"sonraki not"_s)});
        o.komsulariOgren();
        QVERIFY(o.esitle());
        const QString x = o.ekle(par(benim), kip == 1 ? QJsonObject{{u"before"_s, id[0]}} : QJsonObject{{u"after"_s, id[kip == 2 ? 0 : 1]}});
        o.s.degisme = o.saat = T0 + SAAT;
        if (kip != 4) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
            QVERIFY(o.s.kayit().notlar[N1].bloklar.contains(x));
            QCOMPARE(o.s.kayit().notlar[N1].kendi, id);
        }
        QString son = benim;
        if (kip == 3) {
            son = u"benim satırım."_s;
            const QString m = o.notMetni().replace(benim, son);
            o.saat += SAAT;
            o.okurdaYaz(N1, m, o.saat);
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, m}));
            QCOMPARE(o.s.metni(x), son);
        }
        if (kip == 7) {
            son = u"benim"_s;
            o.ekle(par(u"satırım"_s), {{u"after"_s, x}});
            o.anytypetaYaz(x, {{u"text"_s, son}}, o.saat);
            o.saat += SAAT;
            QVERIFY(o.esitle());
            QCOMPARE(o.notMetni(), u"a\nb\nbenim\nsatırım"_s);
        }
        o.saat += SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        if (kip == 5) {
            o.s.yamaHatasi = o.s.yamaSayisi + 2;   // bloklar silindi, kayıt yazılamadı
            QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        }
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QVERIFY(!o.s.kayit().notlar.contains(N1));
        QCOMPARE(o.s.metni(x), son);
        if (kip != 4) QVERIFY(!o.s.d.contains(id[0]) && !o.s.d.contains(id[1]));
        if (kip == 7) QVERIFY(o.govde().contains(u"0|paragraph|satırım"_s));
        for (int i = 0; i < 3; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
            for (const EslemeKaydi::Not& n : o.s.kayit().notlar) QVERIFY(!n.bloklar.contains(x));
            QVERIFY(!o.notMetni(n0).contains(son) && !o.notMetni(n2).contains(son));
        }
        QCOMPARE(o.s.metni(x), son);
    }

    // Silinecek satırların biçimine bakılır, kullanıcının katılan satırınınkine değil: rengi Okur'un satırlarını tutmaz.
    // Okur'un satırını kullanıcı renklendirmişse (düzenleme metniyle gösterilemez) notun satırları sayfada kalır.
    void test_silinen_notta_yalniz_okurun_satirinin_bicimine_bakilir_data()
    {
        QTest::addColumn<bool>("okurunSatiri");
        QTest::newRow("katılan satır renkli") << false;
        QTest::newRow("Okur'un satırı renkli") << true;
    }
    void test_silinen_notta_yalniz_okurun_satirinin_bicimine_bakilir()
    {
        QFETCH(bool, okurunSatiri);
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"a"_s), par(u"b"_s)});
        o.komsulariOgren();
        const QString x = o.ekle(par(u"benim"_s));
        o.s.degisme = T0 + SAAT;
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());   // satır nota katılır, sonra renklendirilir
        o.anytypetaYaz(okurunSatiri ? id[1] : x, {{u"color"_s, u"red"_s}}, o.saat);
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, (QStringList{id[0], id[1], x}));
        QCOMPARE(o.s.kayit().notlar[N1].kendi, id);
        o.saat += SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QVERIFY(!o.s.kayit().notlar.contains(N1));
        QCOMPARE(o.s.metni(x), u"benim"_s);
        QCOMPARE(o.govde().size(), okurunSatiri ? 3 : 1);
    }

    void test_bolunen_satirin_parcalari_notla_silinir_data()
    {
        QTest::addColumn<int>("satir");
        QTest::addColumn<bool>("ust");   // yeni blok kalanın üstünde
        QTest::newRow("ilk") << 0 << true;
        QTest::newRow("orta, alta") << 1 << false;
        QTest::newRow("orta, üste") << 1 << true;
        QTest::newRow("son") << 2 << false;
    }
    void test_bolunen_satirin_parcalari_notla_silinir()
    {
        QFETCH(int, satir);
        QFETCH(bool, ust);
        Ortam o;
        const QStringList metin{u"ilk cümle. devamı."_s, u"orta cümle. devamı."_s, u"son cümle. devamı."_s};
        const QStringList id = o.notKur(N1, {par(metin[0]), par(metin[1]), par(metin[2])});
        o.komsulariOgren();
        const QString bas = metin[satir].section(u' ', 0, 1), dev = metin[satir].section(u' ', 2);
        o.ekle(par(ust ? bas : dev), {{ust ? u"before"_s : u"after"_s, id[satir]}});
        o.anytypetaYaz(id[satir], {{u"text"_s, ust ? dev : bas}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.s.kayit().notlar[N1].bloklar.size(), 4);
        QCOMPARE(o.s.kayit().notlar[N1].kendi.size(), 4);
        o.saat += SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QCOMPARE(o.govde(), QStringList());
    }

    void test_icinde_satir_sonu_olan_notta_bolunme()
    {
        // Bir blok iki satır tutar: not satırlarıyla bloklar bire bir değildir.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"ilk\nsatır"_s), par(u"son cümle. devamı."_s)});
        o.ekle(par(u"devamı."_s), {{u"after"_s, id[1]}});
        o.anytypetaYaz(id[1], {{u"text"_s, u"son cümle."_s}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"ilk\nsatır\nson cümle.\ndevamı."_s);
        QCOMPARE(o.s.kayit().notlar[N1].kendi.size(), 3);
    }

    void test_arasinda_baska_not_olan_nota_satir_katilir()
    {
        Ortam o;
        QStringList dis = o.notKur(N1, {par(u"bir"_s), par(u"iki"_s)});
        o.notKur(u"n2"_s, {par(u"öbür"_s)});
        o.s.kok.removeAll(dis[1]);
        o.s.kok << dis[1];
        for (int i = 0; i < 2; ++i) {
            o.saat += SAAT;
            QVERIFY(o.esitle());
        }
        o.ekle(par(u"üç"_s));
        o.s.degisme = o.saat;
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir\niki\nüç"_s);
        QCOMPARE(o.notMetni(u"n2"_s), u"öbür"_s);
    }

    void test_okurun_ekledigi_satirlar_notla_silinir()
    {
        // Olağan ekleme, kaydı yazılamamış ekleme, yanıtı gelmemiş ekleme.
        for (int kesinti = 0; kesinti < 3; ++kesinti) {
            Ortam o;
            o.notKur(N1, {par(u"a"_s)});
            o.komsulariOgren();
            o.saat = T0 + SAAT;
            const QString m = u"baş\na\nson"_s;
            o.okurdaYaz(N1, m, o.saat);
            if (kesinti == 1) o.s.yamaHatasi = o.s.yamaSayisi + 2;
            if (kesinti == 2) o.s.yanitKaybi = true;
            QCOMPARE(o.esitle(NotEsitleyici::Duzenleme{N1, m}), kesinti == 0);
            QVERIFY(o.esitle());
            QCOMPARE(o.s.kayit().notlar[N1].kendi.size(), 3);
            o.saat += SAAT;
            o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
            QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
            QCOMPARE(o.govde(), QStringList());
        }
    }

    void test_sahibi_bilinmeyen_satir_notla_silinmez()
    {
        // Eski kayıt: hangi bloğu Okur'un yazdığı bilinmiyor.
        Ortam o;
        o.notKur(N1, {par(u"a"_s), par(u"b"_s)});
        o.kayit.notlar[N1].kendi.clear();
        o.kayitKoy();
        o.saat = T0 + SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QVERIFY(!o.s.kayit().notlar.contains(N1));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|a"_s, u"0|paragraph|b"_s}));
    }

    // ---- Kaydı yazılamamış yazımdan sonra Okur metni eski hâline döner ----
    void test_yarim_yazimdan_sonra_geri_alinan_metin_data()
    {
        QTest::addColumn<QString>("ara");
        QTest::addColumn<bool>("yanitsiz");
        QTest::newRow("satır silinir, kayıt düşer") << u"a"_s << false;
        QTest::newRow("satır değişir, kayıt düşer") << u"a\nyanlış"_s << false;
        QTest::newRow("satır silinir, yanıt kaybolur") << u"a"_s << true;
        QTest::newRow("satır eklenir, yanıt kaybolur") << u"a\nönemli satır\nek"_s << true;
    }
    void test_yarim_yazimdan_sonra_geri_alinan_metin()
    {
        QFETCH(QString, ara);
        QFETCH(bool, yanitsiz);
        const QString eski = u"a\nönemli satır"_s;
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"a"_s), par(u"önemli satır"_s)});
        o.kayit.notlar[N1].duzOzet = NotBloklari::duzOzet(eski);
        o.komsulariOgren();
        o.saat += SAAT;
        o.okurdaYaz(N1, ara, o.saat);
        if (yanitsiz) o.s.yanitKaybi = true;
        else o.s.yamaHatasi = o.s.yamaSayisi + 2;
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, ara}));
        o.saat += SAAT;
        o.okurdaYaz(N1, eski, o.saat, u"telefon"_s);
        o.saat += SAAT;
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, ara}));   // bayat iş
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), eski);
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|a"_s, u"0|paragraph|önemli satır"_s}));
        o.saat += SAAT;
        o.anytypetaYaz(id[0], {{u"text"_s, u"a (Anytype)"_s}}, o.saat);
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"a (Anytype)\nönemli satır"_s);
    }

    void test_taninmayan_ekleme_notu_silinince_unutulur()
    {
        // Tanınamayan yarım eklemenin notu telefonda silinir: öbür notlara yazılan yeni satırlar yine Okur'a gelir.
        Ortam o;
        const QString n2 = u"n2"_s;
        o.notKur(N1, {par(u"birinci"_s)});
        o.ekle(par(u"serbest"_s));
        o.notKur(n2, {par(u"ikinci"_s)});
        o.komsulariOgren();
        o.saat += SAAT;
        o.okurdaYaz(n2, u"baş\nikinci"_s, o.saat);
        o.s.yanitKaybi = true;
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{n2, u"baş\nikinci"_s}));
        o.anytypetaYaz(o.s.kok[3], {{u"text"_s, u"baş değişti"_s}}, o.saat);
        o.depo.yerelSil(isaret_ns::NOT, n2, Hlc::bicim(o.saat + 1000, 0, u"telefon"_s));
        o.saat += SAAT;
        QVERIFY(o.esitle());
        o.ekle(par(u"yeni satır"_s), {{u"after"_s, o.s.kayit().notlar[N1].bloklar.last()}});
        o.s.degisme = o.saat;
        o.saat += SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"birinci\nyeni satır"_s);
    }

    void test_okurda_silinen_nota_eklenen_satir_silinmez()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.komsulariOgren();
        o.ekle(par(u"iki"_s));
        o.s.degisme = T0 + SAAT;
        o.saat = T0 + 2 * SAAT;
        o.depo.yerelSil(isaret_ns::NOT, N1, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|bir"_s, u"0|paragraph|iki"_s}));
        QVERIFY(!o.s.kayit().notlar.contains(N1));
    }

    // ---- Silmede vurgu, kayıt yazımı, kalıcı ret ----
    void test_anytypeta_silinen_notun_vurgusu_kalir()
    {
        Ortam o;
        QStringList id;
        for (const QString& n : {N1, u"n2"_s, u"n3"_s}) id << o.notKur(n, {par(n)});
        auto kur = [&](const QString& n, const QString& tur, int son) {
            Isaret i;
            i.anahtar = n;
            i.kitap = u"k"_s;
            i.bas = 5;
            i.son = son;
            i.renk = u"sari"_s;
            i.tur = tur;
            i.notMetni = n;
            o.depo.yerelYaz(isaret_ns::NOT, n, i.belge(), o.not_(n).hlc);
        };
        kur(N1, TUR_VURGU, 20);
        kur(u"n2"_s, TUR_BOLUM, 20);   // bölüm notu: vurgusu yok
        kur(u"n3"_s, TUR_VURGU, 5);    // nokta notu
        for (const QString& x : id) o.anytypetaSil(x, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY(o.esitle());
        QVERIFY(!o.not_(N1).silindi);
        QCOMPARE(o.notMetni(), QString());
        QCOMPARE(o.not_(N1).doc->value(u"color"_s).toString(), u"sari"_s);
        QVERIFY(o.not_(u"n2"_s).silindi);
        QVERIFY(o.not_(u"n3"_s).silindi);
        QCOMPARE(o.sonuc.degisen.size(), 3);
        QVERIFY(o.sonuc.sayfaYaz);
        QVERIFY(o.s.kayit().notlar.isEmpty());
        QVERIFY(o.esitle());
        QVERIFY(o.sonuc.degisen.isEmpty());
    }

    void test_kayit_okunan_halin_uzerine_yazilir()
    {
        // Okuma ile kayıt yazımı arasında öbür cihaz kaydı değiştirdi: ezilmez, iş yeniden denenir.
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"bir yeni"_s}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        o.s.kosulluOncesi = [&](SahteSayfa& s) { ++s.surum; };
        QVERIFY(!o.esitle());
        QCOMPARE(o.yazim(), 0);
        QVERIFY(o.esitle());
        QCOMPARE(o.notMetni(), u"bir yeni"_s);
        QCOMPARE(o.s.kayit().notlar[N1].hlc, o.not_(N1).hlc);
    }

    void test_reddedilen_not_oburlerini_durdurmaz()
    {
        Ortam o;
        const QStringList a = o.notKur(N1, {par(u"bir"_s)});
        const QStringList b = o.notKur(u"n2"_s, {par(u"iki"_s)});
        o.okurdaYaz(N1, u"bir yeni"_s, T0 + SAAT);
        o.anytypetaYaz(b[0], {{u"text"_s, u"iki yeni"_s}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        o.s.reddet = [&](const QJsonArray& l) { return l[0].toObject().value(u"id"_s).toString() == a[0]; };
        QVERIFY(!o.esitle());   // iş bitmedi
        QVERIFY(o.hata.contains(u"400"_s));
        QCOMPARE(o.notMetni(u"n2"_s), u"iki yeni"_s);
        QCOMPARE(o.s.kayit().notlar[u"n2"_s].hlc, o.not_(u"n2"_s).hlc);
        QCOMPARE(o.s.kayit().notlar[N1].ozet, o.kayit.notlar[N1].ozet);
        o.s.reddet = {};
        QVERIFY(o.esitle());
        QCOMPARE(o.s.metni(a[0]), u"bir yeni"_s);
    }

    void test_eski_niyet_baska_cihazin_kaydini_ezmez()
    {
        // Bu cihazın işi yarıda kaldı; öbür cihaz notu o arada yeniden yazdı ve kaydı güncelledi.
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"bir\niki"_s, o.saat);
        o.s.yamaHatasi = 2;   // not yazıldı, kayıt yazılamadı
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki"_s}));
        QVERIFY(!o.s.defter.value(u"notyazim"_s).isEmpty());
        const QStringList yeni{o.ekle(par(u"öbür"_s)), o.ekle(par(u"cihaz"_s))};
        EslemeKaydi k = o.s.kayit();
        k.notlar[N1].bloklar = yeni;
        k.notlar[N1].ozet = NotBloklari::ozet({par(u"öbür"_s), par(u"cihaz"_s)});
        k.notlar[N1].hlc = o.okurdaYaz(N1, u"öbür\ncihaz"_s, o.saat + SAAT, u"obur"_s);
        o.kayit = k;
        o.kayitKoy();
        o.saat += 2 * SAAT;
        QVERIFY(o.esitle());
        QCOMPARE(o.s.kayit().notlar[N1].bloklar, yeni);
        QCOMPARE(o.notMetni(), u"öbür\ncihaz"_s);
    }

    void test_yazim_izni_yoksa_yazilmaz()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"iki"_s, o.saat);
        o.izin = false;
        QVERIFY(!o.esitle(NotEsitleyici::Duzenleme{N1, u"iki"_s}));
        QCOMPARE(o.yazim(), 0);
        QVERIFY(!o.hata.isEmpty());
    }

    // A2-37 (düzeltme 2): kapı kapalıyken (Okur sunucusuna ulaşılamıyor) tarama Okur'a inecek her şeyi yerelde uygular:
    // Anytype'taki düzenleme Okur'a, Anytype'ta silinen not Okur'da silinir, Defter'in metni gelir. Anytype'a hiçbir şey yazılmaz
    // (kayıt parçası dahil); Okur'daki değişikliğin yazımı da kapıyı bekler ama taramayı kesmez. Arada gelen yeni hâl de iner;
    // kapı açılınca kayıt en yeni hâli taşır, inmiş olan yeniden yazılmaz, çakışma sanılmaz.
    void test_kapi_kapaliyken_tarama_okura_iner()
    {
        Ortam o;
        o.notKur(u"n0"_s, {par(u"sıfır"_s)});
        const QStringList a = o.notKur(N1, {par(u"bir"_s)});
        const QStringList b = o.notKur(u"n2"_s, {par(u"iki"_s)});
        o.okurdaYaz(u"n0"_s, u"sıfır okur"_s, T0 + SAAT);   // ilk sırada: Anytype'a yazımı kapıyı bekler
        o.anytypetaYaz(a[0], {{u"text"_s, u"bir **yeni**"_s}}, T0 + SAAT);
        o.anytypetaSil(b[0], T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        o.izin = false;
        o.yerelSurer = true;
        const QJsonObject kayitOnce = o.s.ozellikler;
        const int once = o.yazim();
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.s.ozellikler, kayitOnce);
        QVERIFY(o.sonuc.kayitBekliyor);
        QCOMPARE(o.notMetni(), u"bir yeni"_s);
        QVERIFY(!o.not_(u"n2"_s).silindi);   // R2-m1: silme ikinci okumada (çöp bayrağı gecikebilir)
        QCOMPARE(o.notMetni(u"n0"_s), u"sıfır okur"_s);
        QVERIFY(o.sonuc.degisen.contains(N1));
        QVERIFY(!o.sonuc.degisen.contains(u"n2"_s));
        QCOMPARE(o.sonuc.metinler.value(N1), std::optional<QString>(u"bir **yeni**"_s));   // Defter yenilenir
        // Kapı hâlâ kapalı, Anytype'ta yeniden düzenlendi: o da iner. Silinen not bu ikinci okumada da yok: Okur'da silinir.
        o.anytypetaYaz(a[0], {{u"text"_s, u"bir **daha**"_s}}, T0 + 3 * SAAT);
        o.saat = T0 + 4 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.notMetni(), u"bir daha"_s);
        QVERIFY(o.not_(u"n2"_s).silindi);
        QVERIFY(o.sonuc.degisen.contains(u"n2"_s));
        QVERIFY(o.sonuc.kayitBekliyor);
        // Kapı açıldı (kayıt işi): kayıt en yeni hâli taşır; Okur'daki değişiklik gider; sürüm bloğu (çakışma) yok.
        o.izin = true;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(!o.sonuc.kayitBekliyor);
        const EslemeKaydi k = o.s.kayit();
        QCOMPARE(k.notlar.value(N1).ozet, NotBloklari::ozet({par(u"bir **daha**"_s)}));
        QVERIFY(!k.notlar.contains(u"n2"_s));
        QCOMPARE(o.govde(), (QStringList{u"0|paragraph|sıfır okur"_s, u"0|paragraph|bir **daha**"_s}));
        QCOMPARE(o.notMetni(), u"bir daha"_s);
        QVERIFY(o.not_(u"n2"_s).silindi);
        const int sonra = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), sonra);
    }

    // R2-I1: kapı kapalıyken iki taraf da notun sonuna ekledi. Birleştirme Okur'a yazılıp kayıt ilerlemeseydi sonraki çekme
    // Anytype'ın ekini ikinci kez eklerdi (satır çoğalması). Birleştirme kapıyı bekler: Okur'un metni kalır, kapı açılınca iki
    // tarafa da tekrarsız birleşik not yazılır.
    void test_kapi_kapaliyken_iki_ek_cogalmaz()
    {
        for (const bool okurYeni : {false, true}) {
            Ortam o;
            o.notKur(N1, {par(u"v1"_s)});
            o.komsulariOgren();
            o.ekle(par(u"a2"_s));
            o.s.degisme = T0 + SAAT;
            o.okurdaYaz(N1, u"v1\no"_s, okurYeni ? T0 + SAAT + SAAT / 2 : T0 + SAAT / 2);
            o.saat = T0 + 2 * SAAT;
            o.izin = false;
            o.yerelSurer = true;
            const int once = o.yazim();
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            QVERIFY(o.sonuc.kayitBekliyor);
            // Anytype'ta bir ek daha; sonraki çekme (BEKLEME_MS'den sonra).
            o.ekle(par(u"a3"_s));
            o.s.degisme = T0 + 3 * SAAT;
            o.saat = T0 + 4 * SAAT;
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            const QStringList satirlar = o.notMetni().split(u'\n');
            QVERIFY2(QSet<QString>(satirlar.begin(), satirlar.end()).size() == satirlar.size(), qPrintable(o.notMetni()));
            QCOMPARE(o.yazim(), once);
            QCOMPARE(o.notMetni(), u"v1\no"_s);
            QVERIFY(o.sonuc.kayitBekliyor);
            // Kapı açıldı (kayıt işi): Anytype'ın son eki daha yeni; birleşik not iki tarafta tekrarsız.
            o.izin = true;
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            QVERIFY(!o.sonuc.kayitBekliyor);
            const QStringList beklenen{u"0|paragraph|v1"_s, u"0|paragraph|o"_s, u"0|paragraph|a2"_s, u"0|paragraph|a3"_s};
            QCOMPARE(o.govde(), beklenen);
            QCOMPARE(o.notMetni(), u"v1\no\na2\na3"_s);
            QVERIFY(o.sonuc.surumler.value(N1).isEmpty());
            const int sonra = o.yazim();
            QVERIFY(o.esitle());
            QCOMPARE(o.yazim(), sonra);
            QCOMPARE(o.govde(), beklenen);
        }
    }

    // Genel denetim I-2 (R3-m1): kapı kapalıyken Anytype'ın eki (a2) Okur'a indi, taban yalnız yerelde (kayitbekler.k) ilerledi;
    // sonra iki tarafa da ek geldi (Okur o, Anytype a3). Kapı açılmadan sayfanın kaydı başka bir yazımla değişti (öbür Okur
    // cihazının başka nottaki yazımı; t tutmaz, yerel taban düşer). Birleşik not tekrarsız olmalı: ortak ek (a2) bir kez sayılır.
    void test_yerel_taban_dusunce_iki_ek_cogalmaz()
    {
        for (const bool okurYeni : {false, true}) {
            Ortam o;
            o.notKur(N1, {par(u"v1"_s)});
            o.komsulariOgren();
            o.ekle(par(u"a2"_s));
            o.s.degisme = T0 + SAAT;
            o.saat = T0 + 2 * SAAT;
            o.izin = false;
            o.yerelSurer = true;
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            QCOMPARE(o.notMetni(), u"v1\na2"_s);   // A2-37: Anytype'ın eki Okur'a indi
            QVERIFY(o.sonuc.kayitBekliyor);
            o.okurdaYaz(N1, u"v1\na2\no"_s, okurYeni ? T0 + 4 * SAAT : T0 + 3 * SAAT - SAAT / 2);
            o.ekle(par(u"a3"_s));
            o.s.degisme = T0 + 3 * SAAT;
            o.notKur(u"n2"_s, {par(u"iki"_s)});   // sayfanın kaydı değişti; N1'in kaydı hâlâ v1
            o.saat = T0 + 5 * SAAT;
            o.izin = true;
            o.yerelSurer = false;
            QVERIFY2(o.esitle(), qPrintable(o.hata));
            const QStringList satirlar = o.notMetni().split(u'\n');
            QVERIFY2(QSet<QString>(satirlar.begin(), satirlar.end()).size() == satirlar.size(), qPrintable(o.notMetni()));
            QCOMPARE(o.notMetni(), okurYeni ? u"v1\na2\na3\no"_s : u"v1\na2\no\na3"_s);
            const QStringList govde = o.govde();
            const QStringList beklenen = okurYeni
                ? QStringList{u"0|paragraph|v1"_s, u"0|paragraph|a2"_s, u"0|paragraph|a3"_s, u"0|paragraph|o"_s}
                : QStringList{u"0|paragraph|v1"_s, u"0|paragraph|a2"_s, u"0|paragraph|o"_s, u"0|paragraph|a3"_s};
            QCOMPARE(govde.mid(0, 4), beklenen);
            QVERIFY(o.sonuc.surumler.value(N1).isEmpty());
        }
    }

    // R2-m1: çöpe atılan sayfanın "is_archived" bayrağı okunuşta gecikebilir. Kapı kapalıyken (If-Match'li kayıt yazımı yok)
    // bloğu silinmiş not Okur'da hemen silinmez; SILME_GOZLEMI_MS sonraki bir okumada hâlâ yoksa ve sayfa çöpte değilse silinir.
    void test_kapi_kapaliyken_cop_gecikmesinde_not_silinmez()
    {
        constexpr qint64 G = NotEsitleyici::SILME_GOZLEMI_MS;
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        const QStringList b = o.notKur(u"n2"_s, {par(u"iki"_s)});
        o.anytypetaSil(b[0], T0 + SAAT);
        o.s.arsivGecikir = true;   // sayfa çöpte, okunuşta henüz görünmüyor
        const qint64 t = T0 + 2 * SAAT;
        o.saat = t;
        o.izin = false;
        o.yerelSurer = true;
        const int once = o.yazim();
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(!o.not_(u"n2"_s).silindi);
        QVERIFY(!o.sonuc.degisen.contains(u"n2"_s));
        QVERIFY(o.sonuc.kayitBekliyor);
        o.saat = t + G / 3;   // hemen ardından gelen çekme de silmez
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(!o.not_(u"n2"_s).silindi);
        // Bayrak göründü: çöpteki sayfada hiçbir not silinmez.
        o.s.arsivGecikir = false;
        o.s.arsiv = true;
        o.saat = t + 2 * G;
        QVERIFY(o.esitle());
        QVERIFY(!o.not_(u"n2"_s).silindi);
        QCOMPARE(o.yazim(), once);
        // Çöpten geri alındı, not hâlâ silinmiş: Anytype'taki silme Okur'a geçer (kapı açıkken olduğu gibi).
        o.s.arsiv = false;
        o.saat = t + 3 * G;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(o.not_(u"n2"_s).silindi);
        QVERIFY(o.sonuc.degisen.contains(u"n2"_s));
        QCOMPARE(o.notMetni(), u"bir"_s);
        QCOMPARE(o.yazim(), once);
        o.izin = true;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QVERIFY(!o.s.kayit().notlar.contains(u"n2"_s));
        QVERIFY(o.s.kayit().notlar.contains(N1));
    }

    // M-SY: Anytype'ta silinmiş not Okur'da ancak iki ayrı gözlemle ya da kaydın If-Match'li yazımıyla silinir. Kullanıcı n1'i
    // Anytype'ta siler, n2'yi telefonda düzenler. Çekme kapı açıkken başlar; n2'nin yazımı sürerken kapı kapanır (Okur hesabına
    // yeniden bağlandı: ilk çekme yeniden bekleniyor, çekme izni sürer). Silmeyi koruyan kayıt yazımı artık yapılamaz: karar ilk
    // gözleme döner, iş sürer (A2-53). Kullanıcı silmeyi o anda geri aldıysa not iki yanda da kalır; n2'ye eklenen satır çoğalmaz.
    void test_kapi_silme_kararindan_sonra_kapanirsa_not_silinmez_data()
    {
        QTest::addColumn<bool>("geriAlindi");
        QTest::newRow("silme geri alındı") << true;
        QTest::newRow("silme duruyor") << false;
    }
    void test_kapi_silme_kararindan_sonra_kapanirsa_not_silinmez()
    {
        QFETCH(bool, geriAlindi);
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);   // iş ortasında değişen izin fikstürle anlatılamaz
        const QString n2 = u"n2"_s;
        Ortam o;
        const QString id = o.notKur(N1, {par(u"bir"_s)}).first();
        o.notKur(n2, {par(u"iki"_s)});
        o.komsulariOgren();
        const SahteSayfa::Dugum blogu = o.s.d.value(id);
        const qsizetype yeri = o.s.kok.indexOf(id);
        o.anytypetaSil(id, T0 + SAAT);
        o.okurdaYaz(n2, u"iki telefonda\nyeni satır"_s, T0 + SAAT, u"telefon"_s);
        o.saat = T0 + 2 * SAAT;
        const int once = o.yazim();
        bool kapandi = false;
        const bool tamam = cekKapiyla(o, [&] {
            if (o.yazim() == once) return true;
            if (!std::exchange(kapandi, true) && geriAlindi) {   // Anytype'ta geri al: blok aynı kimlikle yerine döner
                o.s.d.insert(id, blogu);
                o.s.kok.insert(yeri, id);
                ++o.s.surum;
            }
            return false;
        });
        QVERIFY(kapandi);
        QCOMPARE(o.notMetni(), u"bir"_s);
        QVERIFY2(tamam, qPrintable(o.hata));
        QVERIFY(o.sonuc.kayitBekliyor);
        QCOMPARE(o.yazim(), once + 1);   // yalnız n2'nin metni
        QVERIFY(!o.sonuc.degisen.contains(N1));
        // Kapı hâlâ kapalı: hemen ardından gelen çekme silmez, ilk gözlemden SILME_GOZLEMI_MS sonraki siler.
        const auto kapali = [] { return false; };
        o.saat += NotEsitleyici::SILME_GOZLEMI_MS - 1;
        QVERIFY2(cekKapiyla(o, kapali), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), u"bir"_s);
        o.saat += 1;
        QVERIFY2(cekKapiyla(o, kapali), qPrintable(o.hata));
        QCOMPARE(o.notMetni(), geriAlindi ? u"bir"_s : u"<silinmiş>"_s);
        // Kapı açıldı.
        QVERIFY2(cekKapiyla(o, [] { return true; }), qPrintable(o.hata));
        QCOMPARE(o.s.kayit().notlar.contains(N1), geriAlindi);
        QCOMPARE(o.notMetni(), geriAlindi ? u"bir"_s : u"<silinmiş>"_s);
        QCOMPARE(o.notMetni(n2), u"iki telefonda\nyeni satır"_s);
        QStringList beklenen{u"0|paragraph|iki telefonda"_s, u"0|paragraph|yeni satır"_s};
        if (geriAlindi) beklenen.prepend(u"0|paragraph|bir"_s);
        QCOMPARE(o.govde(), beklenen);
    }

    // Kapı işin herhangi bir yerinde kapanır (kalıcı ya da bir anlık): not Okur'da silindiyse sayfanın kaydı da onu bırakmıştır.
    // Kapı açılınca iş tamamlanır; öbür notlara eklenen satırlar çoğalmaz.
    void test_kapi_her_yerde_kapanabilir_silme_kayitsiz_olmaz()
    {
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);
        int silinmeyen = 0;
        for (const bool anlik : {false, true})
            for (int k = 0; k < 12; ++k) {
                Ortam o;
                const QString id = o.notKur(N1, {par(u"bir"_s)}).first();
                for (const QString& n : {u"n2"_s, u"n3"_s}) o.notKur(n, {par(n)});
                o.komsulariOgren();
                o.anytypetaSil(id, T0 + SAAT);
                for (const QString& n : {u"n2"_s, u"n3"_s}) o.okurdaYaz(n, n + u" yeni\n"_s + n + u" ek"_s, T0 + SAAT, u"telefon"_s);
                o.saat = T0 + 2 * SAAT;
                int soru = 0;
                cekKapiyla(o, [&] { return anlik ? soru++ != k : soru++ < k; });
                const bool silindi = o.not_(N1).silindi;
                silinmeyen += !silindi;
                QVERIFY2(!silindi || !o.s.kayit().notlar.contains(N1), qPrintable(u"anlık %1, k %2"_s.arg(anlik).arg(k)));
                for (int i = 0; i < 2; ++i) QVERIFY2(cekKapiyla(o, [] { return true; }), qPrintable(o.hata));
                QVERIFY(o.not_(N1).silindi);
                QCOMPARE(o.govde(), (QStringList{u"0|paragraph|n2 yeni"_s, u"0|paragraph|n2 ek"_s, u"0|paragraph|n3 yeni"_s, u"0|paragraph|n3 ek"_s}));
            }
        QVERIFY(silinmeyen > 2);
    }

    // M-SY: kullanıcı Okur'un daha yeni bir sürümüyle kapı kapalıyken çekti, sonra eski sürüme döndü. Bu sürümün anlamadığı
    // "kayitbekler.k" taban olmaz: sayfanın kaydı geçer. Taban sayılsaydı boş kayıt diye okunur, sayfanın kaydı boşaltılırdı.
    void test_yeni_surumun_bekleyen_kaydi_taban_olmaz()
    {
        const QScopedValueRollback<ortak::Kayitci*> kayitsiz(ortak::kayitci, nullptr);
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"bir"_s)});
        o.komsulariOgren();
        QJsonObject yeni = kayitJson(o.s.kayit());
        yeni[u"s"_s] = EslemeKaydi::SURUM + 1;
        o.s.defter.insert(SayfaYazici::KAYIT_BEKLER_DEFTERI,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"t"_s, o.s.kayit().yaz()},
                {u"k"_s, QString::fromUtf8(QJsonDocument(yeni).toJson(QJsonDocument::Compact))}}).toJson(QJsonDocument::Compact)));
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"bir telefonda"_s, T0 + SAAT / 2, u"telefon"_s);
        QVERIFY2(cekKapiyla(o, [] { return true; }), qPrintable(o.hata));
        QCOMPARE(o.s.kayit().notlar.value(N1).bloklar, id);
        QCOMPARE(o.govde(), QStringList{u"0|paragraph|bir telefonda"_s});
        QCOMPARE(o.notMetni(), u"bir telefonda"_s);
        QVERIFY(o.s.defter.value(SayfaYazici::KAYIT_BEKLER_DEFTERI).isEmpty());
    }

    // A2-37: kapı kapalıyken iki tarafın da değiştiği notta Anytype'ınki (yeni) Okur'a iner; Okur'un sürümü kaybolmaz:
    // saklanır (Baglam::oncekiSakla) ve kapı açılınca notun işiyle altına "Önceki sürüm" olarak eklenir.
    void test_kapi_kapaliyken_cakismada_okurun_surumu_saklanir()
    {
        Ortam o;
        const QStringList id = o.notKur(N1, {par(u"asıl"_s)});
        o.okurdaYaz(N1, u"okur yazısı"_s, T0 + SAAT);
        o.anytypetaYaz(id[0], {{u"text"_s, u"anytype yazısı"_s}}, T0 + 2 * SAAT);
        o.saat = T0 + 3 * SAAT;
        o.izin = false;
        o.yerelSurer = true;
        const int once = o.yazim();
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.yazim(), once);
        QVERIFY(o.sonuc.kayitBekliyor);
        QCOMPARE(o.notMetni(), u"anytype yazısı"_s);
        QCOMPARE(o.saklananlar.size(), 1);
        const Ortam::Saklanan sk = o.saklananlar.first();
        QCOMPARE(sk.anahtar, N1);
        QCOMPARE(sk.ad, u"masa_ustu"_s);
        QCOMPARE(sk.zaman, T0 + SAAT);
        QCOMPARE(NotBloklari::duzMetin(sk.bloklar), u"okur yazısı"_s);
        // Kapı açıldı: notun işi saklananı altına ekler (servis defter_kaydi::oncekiler'i Duzenleme::oncekiler'e koyar).
        o.izin = true;
        NotEsitleyici::Duzenleme d{N1, std::nullopt};
        d.oncekiler << NotEsitleyici::OncekiSurum{sk.ad, sk.zaman, sk.bloklar};
        QVERIFY2(o.esitle(d), qPrintable(o.hata));
        QVERIFY(o.sonuc.oncekilerEklendi);
        const QStringList beklenen{u"0|paragraph|anytype yazısı"_s, eskiBaslik(u"masa\\_ustu"_s, T0 + SAAT),
            u"1|paragraph|okur yazısı"_s};
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.notMetni(), u"anytype yazısı"_s);
        const int sonra = o.yazim();
        QVERIFY(o.esitle());
        QCOMPARE(o.yazim(), sonra);
        QCOMPARE(o.govde(), beklenen);
    }

    // Defter'de düzenleme sürerken gelmiş ve kullanıcının yazdığıyla değişmiş hâl: not yazılmadan önce altına eklenir.
    void test_defterin_onceki_surumu()
    {
        Ortam o;
        o.notKur(N1, {par(u"asıl"_s)});
        o.ekle(par(u"Benim satırım"_s));
        o.saat = T0 + SAAT;
        o.okurdaYaz(N1, u"benim"_s, o.saat);
        NotEsitleyici::Duzenleme d{N1, u"- benim"_s};
        d.oncekiler << NotEsitleyici::OncekiSurum{u"başka cihaz"_s, T0 + 1000, {par(u"telefonda"_s)}};
        QVERIFY2(o.esitle(d), qPrintable(o.hata));
        QVERIFY(o.sonuc.oncekilerEklendi);
        const QStringList beklenen{u"0|bulleted_list_item|benim"_s, eskiBaslik(u"başka cihaz"_s, T0 + 1000),
            u"1|paragraph|telefonda"_s, u"0|paragraph|Benim satırım"_s};
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.sonuc.metinler.value(N1), std::optional<QString>(u"- benim"_s));
        const QList<NotEsitleyici::SurumBlogu> surumler{{u"Önceki sürüm · başka cihaz · "_s + tarih(T0 + 1000), u"telefonda"_s}};
        QCOMPARE(o.sonuc.surumler.value(N1), surumler);
        QVERIFY(o.sonuc.surumler.contains(N1));
        // İş yeniden gelirse ikilenmez; bayat metinli iş de sürümü ekler.
        const int once = o.yazim();
        QVERIFY(o.esitle(d));
        QVERIFY(o.sonuc.oncekilerEklendi);
        QCOMPARE(o.yazim(), once);
        QCOMPARE(o.govde(), beklenen);
        QCOMPARE(o.sonuc.surumler.value(N1), surumler);
    }

    void test_esitlenen_metinler_verilir()
    {
        Ortam o;
        o.notKur(N1, NotBloklari::bloklar(u"# Ders\n**bir**"_s));
        const QStringList id = o.notKur(u"n2"_s, {par(u"iki"_s)});
        o.anytypetaYaz(id[0], {{u"text"_s, u"iki <u>çizgili</u>"_s}}, T0 + SAAT);
        o.saat = T0 + 2 * SAAT;
        QVERIFY2(o.esitle(), qPrintable(o.hata));
        QCOMPARE(o.sonuc.metinler.size(), 2);
        QCOMPARE(o.sonuc.metinler.value(N1), std::optional<QString>(u"# Ders\n**bir**"_s));
        QVERIFY(o.sonuc.metinler.contains(u"n2"_s) && !o.sonuc.metinler.value(u"n2"_s));   // salt okunur
        QVERIFY(!o.sonuc.oncekilerEklendi);
        // Sürümü olmayan not da listede (boş): Defter'deki eski kayıt temizlensin.
        QVERIFY(o.sonuc.surumler.contains(N1) && o.sonuc.surumler.value(N1).isEmpty());
    }

    void test_sayfada_olmayan_duzenleme()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        o.belgeYaz(u"n9"_s, u"yeni not"_s, o.hlc.damga());
        QVERIFY(o.esitle(NotEsitleyici::Duzenleme{u"n9"_s, u"yeni not"_s}));
        QVERIFY(o.sonuc.sayfadaYok);
        QCOMPARE(o.yazim(), 0);
    }

    void test_okur_yazimi_karsilastirmali()
    {
        Ortam o;
        o.notKur(N1, {par(u"bir"_s)});
        IsaretYazici y(o.depo, o.hlc);
        const QString damga = o.not_(N1).hlc;
        QVERIFY(!y.notMetniYaz(N1, Hlc::bicim(T0 - 1, 0, CIHAZ), u"x"_s));
        QVERIFY(!y.notSil(N1, Hlc::bicim(T0 - 1, 0, CIHAZ)));
        QCOMPARE(o.notMetni(), u"bir"_s);
        // Saati geride olan ikinci bir Hlc de var olan kayıttan büyük damga verir.
        Hlc geri(CIHAZ, [] { return T0 - SAAT; });
        const auto yeni = IsaretYazici(o.depo, geri).notMetniYaz(N1, damga, u"iki"_s);
        QVERIFY(yeni && *yeni > damga);
        QCOMPARE(o.notMetni(), u"iki"_s);
        QVERIFY(y.notSil(N1, *yeni));
        QVERIFY(o.not_(N1).silindi);
        QVERIFY(o.not_(N1).hlc > *yeni);
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiNot() { return new TstAnytypeNot; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(TstAnytypeNot)
#endif
#include "tst_anytype_not.moc"
