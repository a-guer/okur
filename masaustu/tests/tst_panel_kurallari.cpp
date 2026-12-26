// Son düzenleme panelinin saf kuralları (Görev 7; Android PanelKurallari.kt'nin eşi) ve BicimUygulayici'nin belge
// üstündeki işi (Ruling B6: düz metne yalnız biçim aralıkları; metin değişmez, işaretleme yorumlanmaz).

#include "arayuz/BicimUygulayici.h"
#include "arayuz/PanelKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QTest>
#include <QTextBlock>
#include <QTextDocument>

using namespace kelam;
using namespace Qt::StringLiterals;

class PanelKurallariSinamasi : public QObject {
    Q_OBJECT

private slots:
    void kapatma_karari_data()
    {
        QTest::addColumn<QString>("neden");
        QTest::addColumn<QString>("durum");
        QTest::addColumn<bool>("degisti");
        QTest::addColumn<bool>("taslakVar");
        QTest::addColumn<bool>("taslakDegisti");
        QTest::addColumn<QString>("beklenen");
        // Esc (Android geri tuşu): açık taslak önce kapanır; yazılmışsa sorulur.
        QTest::newRow("esc yükleniyor") << u"esc"_s << u"indiriliyor"_s << false << false << false << u"kapat"_s;
        QTest::newRow("esc hata") << u"esc"_s << u"hata"_s << false << false << false << u"kapat"_s;
        QTest::newRow("esc ekleniyor") << u"esc"_s << u"ekleniyor"_s << true << false << false << u"yoksay"_s;
        QTest::newRow("esc hazır temiz") << u"esc"_s << u"hazir"_s << false << false << false << u"kapat"_s;
        QTest::newRow("esc hazır değişti") << u"esc"_s << u"hazir"_s << true << false << false << u"sorPanel"_s;
        QTest::newRow("esc taslak temiz") << u"esc"_s << u"hazir"_s << true << true << false << u"taslagiKapat"_s;
        QTest::newRow("esc taslak yazılmış") << u"esc"_s << u"hazir"_s << false << true << true << u"sorTaslak"_s;
        // Vazgeç: açık taslak (değişmemiş olsa da) ya da değişiklik varken sorar.
        QTest::newRow("vazgeç temiz") << u"vazgec"_s << u"hazir"_s << false << false << false << u"kapat"_s;
        QTest::newRow("vazgeç değişti") << u"vazgec"_s << u"hazir"_s << true << false << false << u"sorPanel"_s;
        QTest::newRow("vazgeç taslak") << u"vazgec"_s << u"hazir"_s << false << true << false << u"sorPanel"_s;
        QTest::newRow("vazgeç ekleniyor") << u"vazgec"_s << u"ekleniyor"_s << true << true << true << u"yoksay"_s;
        QTest::newRow("vazgeç ayıklanıyor") << u"vazgec"_s << u"ayiklaniyor"_s << false << false << false << u"kapat"_s;
        // Pencere kapatma (Düzeltme 1, I1): değişiklik ya da açık taslak varsa sorar; eklenirken de sorar (iş yiter).
        QTest::newRow("pencere temiz") << u"pencere"_s << u"hazir"_s << false << false << false << u"kapat"_s;
        QTest::newRow("pencere değişti") << u"pencere"_s << u"hazir"_s << true << false << false << u"sorPanel"_s;
        QTest::newRow("pencere taslak") << u"pencere"_s << u"hazir"_s << false << true << false << u"sorPanel"_s;
        QTest::newRow("pencere ekleniyor") << u"pencere"_s << u"ekleniyor"_s << false << false << false << u"sorPanel"_s;
        QTest::newRow("pencere yükleniyor") << u"pencere"_s << u"indiriliyor"_s << false << false << false << u"kapat"_s;
        QTest::newRow("pencere boş") << u"pencere"_s << u"bos"_s << false << false << false << u"kapat"_s;
        // Panel açıkken bırakılan adres (I2): değişiklik varsa sorar, eklenirken yok sayılır; yoksa doğrudan açılır.
        QTest::newRow("bırakma temiz") << u"birakma"_s << u"hazir"_s << false << false << false << u"kapat"_s;
        QTest::newRow("bırakma değişti") << u"birakma"_s << u"hazir"_s << true << false << false << u"sorPanel"_s;
        QTest::newRow("bırakma taslak") << u"birakma"_s << u"hazir"_s << false << true << true << u"sorPanel"_s;
        QTest::newRow("bırakma ekleniyor") << u"birakma"_s << u"ekleniyor"_s << true << false << false << u"yoksay"_s;
        QTest::newRow("bırakma hata") << u"birakma"_s << u"hata"_s << false << false << false << u"kapat"_s;
    }
    void kapatma_karari()
    {
        QFETCH(QString, neden);
        QFETCH(QString, durum);
        QFETCH(bool, degisti);
        QFETCH(bool, taslakVar);
        QFETCH(bool, taslakDegisti);
        QFETCH(QString, beklenen);
        QCOMPARE(PanelKurallari::kapatmaKarari(neden, durum, degisti, taslakVar, taslakDegisti), beklenen);
    }

    void taslak_degisti()
    {
        const QVariantMap ilk{{u"p1"_s, u"bir"_s}, {u"p2"_s, u"iki"_s}};
        QVERIFY(!PanelKurallari::taslakDegisti({}, ilk));
        QVERIFY(!PanelKurallari::taslakDegisti({{u"p1"_s, u"bir"_s}}, ilk));
        QVERIFY(PanelKurallari::taslakDegisti({{u"p1"_s, u"bir"_s}, {u"p2"_s, u"iki!"_s}}, ilk));
        // İlk hâli bilinmeyen (bayat) taslak sayılmaz.
        QVERIFY(!PanelKurallari::taslakDegisti({{u"p9"_s, u"x"_s}}, ilk));
    }

    void ekle_etkin()
    {
        QVERIFY(PanelKurallari::ekleEtkin(u"hazir"_s, true, false));
        QVERIFY(!PanelKurallari::ekleEtkin(u"hazir"_s, true, true));   // açık taslak
        QVERIFY(!PanelKurallari::ekleEtkin(u"hazir"_s, false, false));
        QVERIFY(!PanelKurallari::ekleEtkin(u"ekleniyor"_s, true, false));
        QVERIFY(!PanelKurallari::ekleEtkin(u"indiriliyor"_s, true, false));
    }

    void tamam_karari()
    {
        QCOMPARE(PanelKurallari::tamamKarari(u"  \n"_s, u"md"_s), u"cikar"_s);
        QCOMPARE(PanelKurallari::tamamKarari(u"md"_s, u"md"_s), u"kapat"_s);
        QCOMPARE(PanelKurallari::tamamKarari(u"md!"_s, u"md"_s), u"uygula"_s);
    }

    void birakilan_adres_data()
    {
        QTest::addColumn<QString>("metin");
        QTest::addColumn<QString>("beklenen");
        QTest::newRow("https") << u"https://ornek.test/y"_s << u"https://ornek.test/y"_s;
        QTest::newRow("boşluklu") << u"  http://ornek.test/z \n"_s << u"http://ornek.test/z"_s;
        QTest::newRow("büyük harf") << u"HTTPS://ornek.test/"_s << u"HTTPS://ornek.test/"_s;
        QTest::newRow("uri-list yorumlu") << u"# kaynak\r\nhttps://a.test/1\r\nhttps://b.test/2\r\n"_s
                                          << u"https://a.test/1"_s;
        QTest::newRow("düz metin") << u"merhaba dünya"_s << QString();
        QTest::newRow("cümle içinde") << u"bak: https://ornek.test/y"_s << QString();
        QTest::newRow("iki sözcük") << u"https://ornek.test/y ve"_s << QString();
        QTest::newRow("ftp") << u"ftp://ornek.test/y"_s << QString();
        QTest::newRow("dosya") << u"file:///tmp/a.md"_s << QString();
        QTest::newRow("boş") << QString() << QString();
    }
    void birakilan_adres()
    {
        QFETCH(QString, metin);
        QFETCH(QString, beklenen);
        QCOMPARE(PanelKurallari::birakilanAdres(metin), beklenen);
    }

    void duzenleme_etiketi()
    {
        namespace M = KitapMetinleri;
        const auto satir = [](const QString& tur, const QVariantMap& ek = {}) {
            QVariantMap s{{u"tur"_s, tur}, {u"metin"_s, u"x"_s}, {u"isaret"_s, QString()}};
            s.insert(ek);
            return QVariant(s);
        };
        QCOMPARE(PanelKurallari::duzenlemeEtiketi({satir(u"paragraf"_s)}, u"paragraf"_s), M::PARCAYI_DUZENLE + u": Paragraf"_s);
        QCOMPARE(PanelKurallari::duzenlemeEtiketi({satir(u"baslik"_s, {{u"duzey"_s, 2}})}, u"baslik"_s),
                 M::PARCAYI_DUZENLE + u": Başlık, düzey 2"_s);
        QCOMPARE(PanelKurallari::duzenlemeEtiketi({satir(u"liste"_s, {{u"isaret"_s, u"•"_s}}), satir(u"liste"_s),
                                                   satir(u"liste"_s, {{u"isaret"_s, u"•"_s}})},
                                                  u"liste"_s),
                 M::PARCAYI_DUZENLE + u": Liste, 2 madde"_s);
        QCOMPARE(PanelKurallari::duzenlemeEtiketi({}, u"alinti"_s), M::PARCAYI_DUZENLE + u": Alıntı"_s);
    }

    // ---- BicimUygulayici ----

    void bicim_araliklari()
    {
        QTextDocument belge;
        const QString metin = u"Kalın ve eğik ve bağ <img src=x>"_s;
        belge.setPlainText(metin);
        const QVariantList araliklar{
            QVariantMap{{u"bas"_s, 0}, {u"son"_s, 5}, {u"kalin"_s, true}},
            QVariantMap{{u"bas"_s, 9}, {u"son"_s, 13}, {u"egik"_s, true}},
            QVariantMap{{u"bas"_s, 17}, {u"son"_s, 20}, {u"baglanti"_s, true}},
        };
        const QVariantMap renkler{{u"baglanti"_s, QColor(u"#2D458E"_s)}, {u"egik"_s, QColor(u"#B91C1C"_s)}};
        BicimUygulayici::belgeyeUygula(&belge, araliklar, renkler);
        QCOMPARE(belge.toPlainText(), metin);   // metin değişmez
        QVariantMap b = BicimUygulayici::belgedeBicim(&belge, 2);
        QVERIFY(b.value(u"kalin"_s).toBool());
        QVERIFY(!b.value(u"egik"_s).toBool());
        b = BicimUygulayici::belgedeBicim(&belge, 10);
        QVERIFY(b.value(u"egik"_s).toBool());
        QCOMPARE(b.value(u"renk"_s).value<QColor>(), QColor(u"#B91C1C"_s));
        b = BicimUygulayici::belgedeBicim(&belge, 18);
        QVERIFY(b.value(u"altiCizili"_s).toBool());
        QCOMPARE(b.value(u"renk"_s).value<QColor>(), QColor(u"#2D458E"_s));
        b = BicimUygulayici::belgedeBicim(&belge, 7);
        QVERIFY(!b.value(u"kalin"_s).toBool() && !b.value(u"egik"_s).toBool() && !b.value(u"altiCizili"_s).toBool());
        QVERIFY(!b.value(u"renk"_s).value<QColor>().isValid());   // TextEdit'in rengi
        // Yeniden uygulama eski biçimi bırakmaz (aynı metin, başka aralık).
        BicimUygulayici::belgeyeUygula(&belge, {QVariantMap{{u"bas"_s, 6}, {u"son"_s, 8}, {u"kalin"_s, true}}}, {});
        QVERIFY(!BicimUygulayici::belgedeBicim(&belge, 2).value(u"kalin"_s).toBool());
        QVERIFY(BicimUygulayici::belgedeBicim(&belge, 7).value(u"kalin"_s).toBool());
        QVERIFY(!BicimUygulayici::belgedeBicim(&belge, 10).value(u"egik"_s).toBool());
        QCOMPARE(belge.toPlainText(), metin);
    }

    void bozuk_araliklar()
    {
        QTextDocument belge;
        belge.setPlainText(u"abc"_s);
        BicimUygulayici::belgeyeUygula(&belge,
                                       {QVariantMap{{u"bas"_s, -5}, {u"son"_s, 99}, {u"kalin"_s, true}},
                                        QVariantMap{{u"bas"_s, 2}, {u"son"_s, 1}, {u"egik"_s, true}}, u"x"_s, 3},
                                       {});
        QCOMPARE(belge.toPlainText(), u"abc"_s);
        QVERIFY(BicimUygulayici::belgedeBicim(&belge, 0).value(u"kalin"_s).toBool());
        QVERIFY(BicimUygulayici::belgedeBicim(&belge, 2).value(u"kalin"_s).toBool());
        QVERIFY(!BicimUygulayici::belgedeBicim(&belge, 1).value(u"egik"_s).toBool());
        QVERIFY(BicimUygulayici::belgedeBicim(&belge, 50).isEmpty());
        BicimUygulayici::belgeyeUygula(nullptr, {}, {});   // çökmez
        QVERIFY(BicimUygulayici::belgedeBicim(nullptr, 0).isEmpty());
    }

    void arapca_ve_satir()
    {
        QTextDocument belge;
        const QString metin = u"Bismillah: بسم الله"_s;
        belge.setPlainText(metin);
        BicimUygulayici::belgeyeUygula(&belge, {QVariantMap{{u"bas"_s, 11}, {u"son"_s, int(metin.size())}, {u"arapca"_s, true}}},
                                       {{u"arapcaAilesi"_s, u"Herkul Mushaf"_s}, {u"arapcaPunto"_s, 26.0},
                                        {u"arapca"_s, QColor(u"#B91C1C"_s)}, {u"satirYuksekligi"_s, 35.0}});
        const QVariantMap b = BicimUygulayici::belgedeBicim(&belge, 13);
        QVERIFY(b.value(u"arapca"_s).toBool());
        QCOMPARE(b.value(u"renk"_s).value<QColor>(), QColor(u"#B91C1C"_s));
        // Satır: max(35, 1.8 × 26) sabit yükseklik.
        const QTextBlockFormat bf = belge.firstBlock().blockFormat();
        QCOMPARE(bf.lineHeightType(), int(QTextBlockFormat::FixedHeight));
        QCOMPARE(bf.lineHeight(), 1.8 * 26.0);
        // Bütünüyle Arapça satır sağdan sola.
        QTextDocument tam;
        tam.setPlainText(u"بسم الله"_s);
        BicimUygulayici::belgeyeUygula(&tam, {QVariantMap{{u"bas"_s, 0}, {u"son"_s, 8}, {u"arapca"_s, true}}}, {});
        QVERIFY(BicimUygulayici::belgedeBicim(&tam, 1).value(u"sagdanSola"_s).toBool());
        QVERIFY(!BicimUygulayici::belgedeBicim(&belge, 1).value(u"sagdanSola"_s).toBool());
    }
};

QTEST_MAIN(PanelKurallariSinamasi)
#include "tst_panel_kurallari.moc"
