// Kaldığın yer: locator v2 (HerkulBookReader.locatorJson/resolve/pageOf), eski biçimler
// (ReaderViewModel.restorePosition) ve ilerleme formülü. Gerçek külliyat: Sözler bölüm 3.
#include <QtTest>

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

Bolum sozlerBolumu(int sira)
{
    const auto kitap = kulliyat().kitap(u"herkul:risale:sozler"_s);
    Q_ASSERT(kitap);
    return kulliyat().bolum(*kitap, sira);
}

// Android org.json (JSONStringer.string) dize kaçışı: '"', '\\', '/' ve U+001F'e kadar denetim karakterleri.
QString androidDizesi(const QString& s)
{
    QString o = u"\""_s;
    for (QChar c : s) {
        switch (c.unicode()) {
        case '"': o += u"\\\""_s; break;
        case '\\': o += u"\\\\"_s; break;
        case '/': o += u"\\/"_s; break;
        case '\t': o += u"\\t"_s; break;
        case '\b': o += u"\\b"_s; break;
        case '\n': o += u"\\n"_s; break;
        case '\r': o += u"\\r"_s; break;
        case '\f': o += u"\\f"_s; break;
        default:
            if (c.unicode() <= 0x1F)
                o += u"\\u%1"_s.arg(int(c.unicode()), 4, 16, QChar(u'0'));
            else
                o += c;
        }
    }
    return o + u"\""_s;
}

QJsonObject nesne(const QString& json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

// Üst düzey anahtarlar, metindeki sırayla (QJsonObject sıralar; sıra ham metinden okunur).
QStringList anahtarSirasi(const QString& json)
{
    QStringList sonuc;
    int derinlik = 0;
    bool dizede = false;
    QString dize;
    for (qsizetype i = 0; i < json.size(); ++i) {
        const QChar c = json[i];
        if (dizede) {
            if (c == u'\\') {
                dize += c;
                dize += json[++i];
            } else if (c == u'"') {
                dizede = false;
                if (derinlik == 1 && json.mid(i + 1).trimmed().startsWith(u':'))
                    sonuc.append(dize);
            } else {
                dize += c;
            }
        } else if (c == u'"') {
            dizede = true;
            dize.clear();
        } else if (c == u'{' || c == u'[') {
            ++derinlik;
        } else if (c == u'}' || c == u']') {
            --derinlik;
        }
    }
    return sonuc;
}

} // namespace

class TstKonum : public QObject {
    Q_OBJECT

private slots:
    void href_bicimi()
    {
        QCOMPARE(konum::href(3), u"OEBPS/chapter-0003.xhtml"_s);
        QCOMPARE(konum::href(1234), u"OEBPS/chapter-1234.xhtml"_s);
        QCOMPARE(konum::hreftenBolum(u"OEBPS/chapter-0003.xhtml"_s), std::optional(3));
        QCOMPARE(konum::hreftenBolum(u"chapter-0012.xhtml#p4"_s), std::optional(12));
        QCOMPARE(konum::hreftenBolum(u"OEBPS/xchapter-0003.xhtml"_s), std::nullopt);
        QCOMPARE(konum::hreftenBolum(u"OEBPS/chapter-003.xhtml"_s), std::nullopt);
        QCOMPARE(konum::hreftenBolum(u"OEBPS/chapter-٠٠٠٣.xhtml"_s), std::nullopt);   // Java \d ASCII
        QCOMPARE(konum::hreftenBolum(QString()), std::nullopt);
    }

    void v2_alanlari_ve_uzunluklar()
    {
        // Sözler bölüm 3 (Dördüncü Söz) iki basılı sayfadır (47–48): sayfa 1 = son sayfa. Çok sayfalı
        // progression (2/(n-1)) aşağıda bölüm 0'da (Birinci Söz, 14 sayfa) sınanır.
        const Bolum b = sozlerBolumu(3);
        const QString& metin = b.metin;
        const int n = int(b.sayfalar.size());
        QVERIFY2(n == 2 && metin.size() > 1200, "Sözler bölüm 3: iki basılı sayfa, 1200 karakterden uzun");
        const QString json = konum::olustur(b, 1000, 1, n);
        QCOMPARE(anahtarSirasi(json), (QStringList{u"version"_s, u"textPosition"_s, u"textLength"_s, u"exact"_s,
                                                   u"prefix"_s, u"suffix"_s, u"progression"_s, u"href"_s}));
        const QJsonObject o = nesne(json);
        QCOMPARE(o.value(u"version"_s).toInteger(), 2);
        QCOMPARE(o.value(u"textPosition"_s).toInteger(), 1000);
        QCOMPARE(o.value(u"exact"_s).toString(), metin.mid(1000, 96));
        QCOMPARE(o.value(u"prefix"_s).toString(), metin.mid(968, 32));
        QCOMPARE(o.value(u"suffix"_s).toString(), metin.mid(1096, 32));
        QCOMPARE(o.value(u"textLength"_s).toInteger(), metin.size());
        QCOMPARE(o.value(u"href"_s).toString(), u"OEBPS/chapter-0003.xhtml"_s);
        QCOMPARE(o.value(u"progression"_s).toDouble(), 1.0 / (n - 1));
        const Bolum birinci = sozlerBolumu(0);
        const int m = int(birinci.sayfalar.size());
        QVERIFY(m > 2);
        const QJsonObject cok = nesne(konum::olustur(birinci, 1000, 2, m));
        QCOMPARE(cok.value(u"progression"_s).toDouble(), 2.0 / (m - 1));
        QCOMPARE(cok.value(u"href"_s).toString(), u"OEBPS/chapter-0000.xhtml"_s);
        // Tam sayılar tam sayı olarak yazılır.
        QVERIFY2(json.contains(u"\"textPosition\":1000,"_s), qPrintable(json.left(80)));

        // Basılı sayfası tek olan bölüm: progression = konum / uzunluk; uçlar kırpılır.
        const QJsonObject tek = nesne(konum::olustur(b, 500, 0, 1));
        QCOMPARE(tek.value(u"progression"_s).toDouble(), 500.0 / metin.size());
        const QJsonObject son = nesne(konum::olustur(b, int(metin.size()) + 50, 0, 1));
        QCOMPARE(son.value(u"textPosition"_s).toInteger(), metin.size());
        QCOMPARE(son.value(u"exact"_s).toString(), QString());
        QCOMPARE(nesne(konum::olustur(b, -7, 0, n)).value(u"prefix"_s).toString(), QString());
    }

    void android_konumu_ayni_ofsete_cozulur()
    {
        const Bolum b = sozlerBolumu(3);
        const QString& m = b.metin;
        const int p = 1500;
        // Android'in yazdığı biçim (org.json: '/' kaçışlı, anahtar sırası locatorJson'daki gibi).
        const QString json = u"{\"version\":2,\"textPosition\":%1,\"textLength\":%2,\"exact\":%3,\"prefix\":%4,"
                             "\"suffix\":%5,\"progression\":0.25,\"href\":\"OEBPS\\/chapter-0003.xhtml\"}"_s
                                 .arg(p)
                                 .arg(m.size())
                                 .arg(androidDizesi(m.mid(p, 96)), androidDizesi(m.mid(p - 32, 32)),
                                      androidDizesi(m.mid(p + 96, 32)));
        QCOMPARE(konum::coz(m, json), std::optional(p));
        const auto bas = konum::geriYukle(json, 0.9, 40);
        QCOMPARE(bas.bolum, 3);
        QCOMPARE(bas.konumJson, json);
    }

    void metin_kaymissa_alintiyla_bulunur()
    {
        const Bolum b = sozlerBolumu(3);
        const QString& m = b.metin;
        const int p = 1000;
        QVERIFY2(!m[p].isSpace(), "alıntı boşlukla başlamamalı (çözüm ilk boşluksuz karaktere düşer)");
        QCOMPARE(m.count(m.mid(p, 96)), 1);
        QJsonObject o = nesne(konum::olustur(b, p, 1, int(b.sayfalar.size())));
        o[u"textPosition"_s] = p + 50;   // metin değişmiş: kayıtlı ofset 50 kaymış
        QCOMPARE(konum::coz(m, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact))), std::optional(p));
        // Alıntı hiç bulunamazsa kayıtlı ofsete düşülür.
        o[u"exact"_s] = u"bu cümle Sözler'de geçmez ve geçmeyecek"_s;
        QCOMPARE(konum::coz(m, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact))), std::optional(p + 50));
    }

    void eski_bicim_karakter_ofseti()
    {
        const QString eski = u"{\"type\":\"lumi_reader_position\",\"chapterIndex\":4,\"chapterFraction\":0.3,\"characterOffset\":120}"_s;
        const auto bas = konum::geriYukle(eski, 0.9, 40);
        QCOMPARE(bas.bolum, 4);
        QVERIFY(!bas.konumJson.isEmpty());
        QCOMPARE(konum::hreftenBolum(nesne(bas.konumJson).value(u"href"_s).toString()), std::optional(4));
        QCOMPARE(konum::coz(sozlerBolumu(4).metin, bas.konumJson), std::optional(120));
        // characterOffset yoksa chapterFraction (progression) kullanılır; chapterIndex aralığa kırpılır.
        const auto kesir = konum::geriYukle(u"{\"type\":\"lumi_reader_position\",\"chapterIndex\":99,\"chapterFraction\":0.5}"_s, 0, 10);
        QCOMPARE(kesir.bolum, 9);
        QCOMPARE(konum::coz(u"0123456789"_s, kesir.konumJson), std::optional(5));
        // chapterIndex yoksa ilerlemeden.
        QCOMPARE(konum::geriYukle(u"{\"type\":\"lumi_reader_position\"}"_s, 0.35, 10).bolum, 3);
    }

    void yalniz_ilerleme()
    {
        const QString m = sozlerBolumu(3).metin;
        QCOMPARE(konum::coz(m, u"{\"progression\":0.5}"_s), std::optional(int(m.size() / 2)));
        QCOMPARE(konum::coz(m, u"{\"progression\":1.7}"_s), std::optional(int(m.size())));   // kırpılır
        QCOMPARE(konum::coz(m, u"{\"progression\":-1}"_s), std::optional(0));
        QCOMPARE(konum::coz(m, u"{\"textPosition\":99999999}"_s), std::optional(int(m.size())));
        QCOMPARE(konum::coz(m, u"{\"href\":\"OEBPS/chapter-0003.xhtml\"}"_s), std::nullopt);
        QCOMPARE(konum::coz(m, u"{\"exact\":\"   \",\"textPosition\":-3}"_s), std::nullopt);
    }

    void bozuk_konum_ilerlemeye_duser()
    {
        const auto bas = konum::geriYukle(u"{"_s, 0.42, 10);
        QCOMPARE(bas.bolum, 4);
        QVERIFY(bas.konumJson.isEmpty());
        QCOMPARE(konum::coz(u"metin"_s, u"{"_s), std::nullopt);
        for (const QString& bozuk : {QString(), u"[1,2]"_s, u"42"_s, u"null"_s, u"{\"textPosition\":"_s}) {
            const auto b = konum::geriYukle(bozuk, 0.42, 10);
            QCOMPARE(b.bolum, 4);
            QVERIFY(b.konumJson.isEmpty());
            QCOMPARE(konum::coz(u"metin"_s, bozuk), std::nullopt);
        }
        // Olmayan sayılar çökertmez: NaN/sonsuz/negatif ilerleme ve sıfır bölüm.
        QCOMPARE(konum::geriYukle({}, std::nan(""), 10).bolum, 0);
        QCOMPARE(konum::geriYukle({}, 5.0, 10).bolum, 9);
        QCOMPARE(konum::geriYukle({}, -1.0, 10).bolum, 0);
        QCOMPARE(konum::geriYukle({}, 0.5, 0).bolum, 0);
    }

    void href_disi_bolum_ilerlemeden()
    {
        const QString json = u"{\"version\":2,\"textPosition\":10,\"href\":\"OEBPS/chapter-0099.xhtml\"}"_s;
        const auto bas = konum::geriYukle(json, 0.25, 10);
        QCOMPARE(bas.bolum, 2);
        QCOMPARE(bas.konumJson, json);   // Android gibi konum aynen kalır
        QCOMPARE(konum::geriYukle(u"{\"progression\":0.5}"_s, 0.25, 10).bolum, 2);   // href yok
    }

    void ilerleme_formulu()
    {
        QCOMPARE(konum::ilerleme(2, 10, 4, 5), 0.3);
        QCOMPARE(konum::ilerleme(0, 0, 0, 0), 0.0);
        // ReaderSavedProgressTest
        QCOMPARE(konum::ilerleme(0, 2, 0, 4), 0.125);
        QCOMPARE(konum::ilerleme(0, 2, 2, 4), 0.375);
        QCOMPARE(konum::ilerleme(9, 10, 3, 4), 1.0);
        QCOMPARE(konum::ilerleme(0, 1, 0, 1), 1.0);
        QCOMPARE(konum::ilerleme(0, 1, 0, 0), 0.0);
        QCOMPARE(konum::ilerleme(15, 10, 9, 4), 1.0);   // kırpılır
    }

    void sayfa_sirasi()
    {
        const Bolum b = sozlerBolumu(0);   // bölüm 3 yalnız iki sayfa; sayfa 2 için Birinci Söz
        const int bas2 = b.sayfalar[2].bloklar.first().bas();
        QCOMPARE(konum::sayfaSirasi(b, bas2), 2);
        QCOMPARE(konum::sayfaSirasi(b, bas2 - 1), 1);
        QCOMPARE(konum::sayfaSirasi(b, -5), 0);
        QCOMPARE(konum::sayfaSirasi(b, int(b.metin.size()) + 10), int(b.sayfalar.size()) - 1);
        // Gidiş-dönüş: her sayfanın başından oluşturulan konum o sayfaya çözülür.
        const int n = int(b.sayfalar.size());
        for (int i = 0; i < n; ++i) {
            if (b.sayfalar[i].bloklar.isEmpty())
                continue;
            const int bas = b.sayfalar[i].bloklar.first().bas();
            const auto ham = konum::coz(b.metin, konum::olustur(b, bas, i, n));
            QVERIFY(ham);
            QCOMPARE(konum::sayfaSirasi(b, *ham), i);
        }
    }
};

QTEST_GUILESS_MAIN(TstKonum)
#include "tst_konum.moc"
