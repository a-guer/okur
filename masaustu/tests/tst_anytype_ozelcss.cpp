// OzelCss (tasarım §8.3): Anytype custom.css'ine eklenen, işaret satırlarıyla sınırlı Okur bölümü. Motorsuz.
#include <QtTest>

#include "cekirdek/anytype/OzelCss.h"

#include <QRegularExpression>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

class TstAnytypeOzelcss : public QObject {
    Q_OBJECT
private slots:
    void test_bolum_isaretleri()
    {
        const QString b = okurBolumu(QByteArray("TTF"));
        QVERIFY(b.startsWith(u"/* okur:baslangic */"_s));
        QVERIFY(b.trimmed().endsWith(u"/* okur:son */"_s));
        QCOMPARE(b.count(u"/* okur:baslangic */"_s), 1);
        QCOMPARE(b.count(u"/* okur:son */"_s), 1);
        QVERIFY(b.contains(u"@font-face"_s));
        QVERIFY(b.contains(u"font-family: \"Okur Herkul\";"_s));
        // Gömülü yazı tipi: "TTF" baytlarının base64'ü.
        QVERIFY(b.contains(u"src: url(data:font/ttf;base64,%1)"_s.arg(QString::fromLatin1(QByteArray("TTF").toBase64()))));
        // Editör kuralı: aile listesinin BAŞINA Okur Herkul.
        QVERIFY(b.contains(QRegularExpression(uR"(\.editableWrap \.editable[^{]*\{[^}]*font-family: "Okur Herkul", )"_s)));
    }

    void test_unicode_range_degerleri()
    {
        const QString b = okurBolumu({});
        QVERIFY(b.contains(
            u"unicode-range: U+0600-06FF, U+0750-077F, U+08A0-08FF, U+FB50-FDFF, U+FE70-FEFF;"_s));
    }

    void test_birlestir_digerini_korur()
    {
        const QString diger = u"body { color: red; }\n.a { margin: 0; }\n"_s;
        const QString eski = okurBolumu(QByteArray("ESKI"));
        const QString yeni = okurBolumu(QByteArray("YENI"));
        // Boş dosyaya eklenir.
        QCOMPARE(birlestir({}, yeni), yeni);
        // Başkasının kurallarının yanına eklenir, onlar aynen kalır.
        const QString bir = birlestir(diger, eski);
        QVERIFY(bir.startsWith(diger));
        QVERIFY(bir.contains(eski));
        // Eski Okur bölümü değişir: tek kopya, yeni içerik; başı ve sonu başkasının kuralları korunur.
        const QString iki = birlestir(u"/* benim */\n"_s + bir + u"\n.son { top: 0; }\n"_s, yeni);
        QCOMPARE(iki.count(u"/* okur:baslangic */"_s), 1);
        QVERIFY(iki.contains(QString::fromLatin1(QByteArray("YENI").toBase64())));
        QVERIFY(!iki.contains(QString::fromLatin1(QByteArray("ESKI").toBase64())));
        QVERIFY(iki.startsWith(u"/* benim */\nbody { color: red; }"_s));
        QVERIFY(iki.contains(u".son { top: 0; }"_s));
        // Yinelemeli birleştirme kararlıdır (idempotent).
        QCOMPARE(birlestir(iki, yeni), iki);
    }

    void test_cikar_yalniz_okuru_siler()
    {
        const QString diger = u"body { color: red; }\n"_s;
        const QString tam = birlestir(diger, okurBolumu(QByteArray("X")));
        QCOMPARE(cikar(tam), diger);
        QCOMPARE(cikar(okurBolumu(QByteArray("X"))), QString());
        // Okur bölümü yoksa dosya aynen kalır.
        QCOMPARE(cikar(diger), diger);
        // Bölüm ortadaysa iki yanı korunur.
        const QString orta = u"/* a */\n"_s + okurBolumu(QByteArray("X")) + u"\n/* b */\n"_s;
        const QString c = cikar(orta);
        QVERIFY(c.contains(u"/* a */"_s) && c.contains(u"/* b */"_s));
        QVERIFY(!c.contains(u"okur:"_s));
    }

    // Bölüm ASCII kalmalı: AnytypeUygulamasi dosyayı Latin-1 gidiş-dönüşüyle yazar, ASCII dışı harf bozulurdu.
    void test_bolum_ascii()
    {
        QByteArray ttf;
        for (int i = 0; i < 256; ++i)
            ttf.append(char(i));
        for (const QChar c : okurBolumu(ttf))
            QVERIFY2(c.unicode() < 0x80, qPrintable(u"U+%1"_s.arg(uint(c.unicode()), 4, 16)));
    }

    // Kullanıcının tek satırı bile silinmez; art arda çağrılar aynı baytları verir (A3-10).
    // `kullanici`: `cikar`dan sonra kalması gereken tam içerik. `onde`: yeni bölümün önünde kalması gereken kısım.
    void test_isaret_tablosu_data()
    {
        QTest::addColumn<QString>("mevcut");
        QTest::addColumn<QString>("kullanici");
        QTest::addColumn<QString>("onde");
        const QString bas = u"/* okur:baslangic */\n"_s;
        const QString son = u"/* okur:son */\n"_s;
        const QString eski = okurBolumu(QByteArray("ESKI"));
        const QString a = u".a{}\n"_s, benim = u".benim{color:red}\n"_s, c = u".c{}\n"_s;
        const QString kural = u"@font-face{}\n"_s;
        const auto crlf = [](QString m) { return m.replace(u"\n"_s, u"\r\n"_s); };

        const auto sat = [](const char* ad, const QString& mevcut, const QString& kullanici, const QString& onde) {
            QTest::newRow(ad) << mevcut << kullanici << onde;
        };
        sat("isaret yok", a + benim, a + benim, a + benim);
        sat("bos dosya", {}, {}, {});
        sat("yalniz bosluk", u" \n\n"_s, u" \n\n"_s, u" \n\n"_s);
        sat("sonda bos satirlar", a + u"\n\n"_s, a + u"\n\n"_s, a + u"\n\n"_s);
        sat("yarim: yalniz baslangic, basta", bas + kural + benim, kural + benim, kural + benim);
        sat("yarim: yalniz baslangic, ortada", a + bas + kural + benim, a + kural + benim, a + kural + benim);
        sat("yarim: yalniz baslangic, sonda", a + benim + bas, a + benim, a + benim);
        sat("yarim: yalniz bitis, basta", son + a + benim, a + benim, a + benim);
        sat("yarim: yalniz bitis, sonda", a + benim + son, a + benim, a + benim);
        sat("yetim baslangic + tam bolum", a + bas + kural + benim + eski + c, a + kural + benim + c, a + kural + benim);
        sat("tam bolum + yetim bitis", a + eski + benim + son + c, a + benim + c, a);
        sat("tam bolum + yetim baslangic", a + eski + benim + bas + c, a + benim + c, a);
        sat("ters sira", a + son + benim + bas + c, a + benim + c, a + benim + c);
        sat("ic ice", a + bas + benim + eski + c + son + kural, a + benim + c + kural, a + benim);
        sat("iki tam bolum, arada kural", a + eski + benim + eski + c, a + benim + c, a);
        sat("iki tam bolum bitisik", a + eski + eski + c, a + c, a);
        sat("uc bolum + yetimler", bas + a + eski + son + benim + eski + bas + c + eski, a + benim + c, a);
        sat("cevresinde bos satir", a + u"\n"_s + eski + u"\n"_s + c, a + u"\n\n"_s + c, a + u"\n"_s);
        sat("CRLF kullanici", crlf(a + benim) + eski + crlf(c), crlf(a + benim + c), crlf(a + benim));
        sat("CRLF butun dosya", crlf(a + eski + benim + eski + c), crlf(a + benim + c), crlf(a));
        sat("CRLF tam bolum + yetim bitis", crlf(a + bas + benim + son + son + c), crlf(a + c), crlf(a));
        sat("CRLF yetim baslangic", crlf(a + bas + benim), crlf(a + benim), crlf(a + benim));
        // Sonda satır sonu yoksa bölümden önce bir satır sonu eklenir; kapatınca o satır sonu kalır (başlıkta yazılı).
        sat("sonda satir sonu yok", u".a{}"_s, u".a{}"_s, u".a{}\n"_s);
        sat("bolumun sonunda satir sonu yok", a + eski.chopped(1), a, a);
        sat("yetim, sonda satir sonu yok", a + benim + bas.chopped(1), a + benim, a + benim);
        sat("bolumden sonra satir sonu yok", a + eski + u".c{}"_s, a + u".c{}"_s, a);
        // Yetim işaret kullanıcının satırını paylaşıyorsa satıra dokunulmaz, işaret de kalır (A3-12): kullanıcının yorumunun
        // parçası olabilir, çıkarılsa yorum açık kalır ve ardındaki kurallar etkisizleşirdi.
        const auto dokunulmaz = [&](const char* ad, const QString& m) { sat(ad, m, m, m); };
        dokunulmaz("yetim isaret kullanici satirinda", u".a{} /* okur:baslangic */ .b{}\n"_s + c);
        dokunulmaz("yetim isaret kullanici satirinin sonunda", u".a{} /* okur:son */\n"_s + c);
        dokunulmaz("yetim isaret kullanici satirinin basinda", a + u"/* okur:son */.b{}\n"_s);
        dokunulmaz("CRLF yetim isaret kullanici satirinda", crlf(a + u".b{} /* okur:son */\n"_s + c));
        dokunulmaz("yetim isaret kullanicinin yorumunda", u"/* not: /* okur:baslangic */\n"_s + benim);
        sat("yorumdaki yetim isaret + tam bolum", u"/* not: /* okur:baslangic */\n"_s + benim + eski + c,
            u"/* not: /* okur:baslangic */\n"_s + benim + c, u"/* not: /* okur:baslangic */\n"_s + benim);
        // Bölüm çıkınca bırakılan iki yetim eşleşip aralarındaki kullanıcı kurallarını bölüm saydırmasın: bırakılan başlangıçtan
        // sonraki bitişten yalnız işaret çıkar.
        sat("bolumun iki yaninda satir paylasan yetimler",
            u".x{} /* okur:baslangic */\n"_s + benim + eski + c + u".y{} /* okur:son */\n"_s,
            u".x{} /* okur:baslangic */\n"_s + benim + c + u".y{} \n"_s, u".x{} /* okur:baslangic */\n"_s + benim);
        // Satırı paylaşan yalnız Okur'un kendi bölümüyse kullanıcının yazısı yoktur: işaret de çıkar.
        sat("tam bolumle ayni satirda yetim isaret", a + eski.chopped(1) + u" /* okur:son */\n"_s + c, a + c, a);
        sat("bolumun ardinda ayni satirda kural", a + eski.chopped(1) + u".b{}\n"_s, a + u".b{}\n"_s, a);
        sat("girintili yetim isaret", a + u"  /* okur:son */ \t\n"_s + c, a + c, a + c);
        sat("bolum kullanici satirina bitisik", u".a{}"_s + eski.chopped(1) + u" .b{}\n"_s, u".a{} .b{}\n"_s,
            u".a{}\n"_s);
    }

    void test_isaret_tablosu()
    {
        QFETCH(const QString, mevcut);
        QFETCH(const QString, kullanici);
        QFETCH(const QString, onde);
        const QString yeni = okurBolumu(QByteArray("YENI"));

        const QString bir = birlestir(mevcut, yeni);
        QCOMPARE(bir.left(onde.size()), onde);
        QCOMPARE(bir.mid(onde.size(), yeni.size()), yeni);
        // Tek bölüm; kalan işaret yalnız kullanıcının satırındaki yetimler.
        QCOMPARE(bir.count(u"okur:"_s), 2 + kullanici.count(u"okur:"_s));
        // Bölümün iki yanı birlikte kullanıcının içeriğidir (sonda eklenen satır sonu dışında).
        const QString arkada = bir.mid(onde.size() + yeni.size());
        if (kullanici.startsWith(onde)) {
            QCOMPARE(onde + arkada, kullanici);
        } else { // bölümden önce satır sonu eklendi; başka fark yok
            QVERIFY(onde.endsWith(u'\n'));
            QCOMPARE(onde.chopped(1) + arkada, kullanici);
        }
        QCOMPARE(birlestir(bir, yeni), bir);
        QCOMPARE(birlestir(birlestir(bir, yeni), yeni), bir);

        const QString cikmis = cikar(mevcut);
        QCOMPARE(cikmis, kullanici);
        QCOMPARE(cikar(cikmis), cikmis);
        // Kapat-aç-kapat: kullanıcının içeriği yine tam (en çok sonda bir satır sonu eklenir).
        const QString yeniden = cikar(birlestir(cikmis, yeni));
        QVERIFY2(yeniden == cikmis || yeniden == cikmis + u'\n', qPrintable(yeniden));
        // Aç-kapat: bölümün dışında kalan aynen döner.
        QCOMPARE(cikar(bir), onde + arkada);
        QCOMPARE(cikar(cikar(bir)), onde + arkada);
    }
};

QTEST_GUILESS_MAIN(TstAnytypeOzelcss)
#include "tst_anytype_ozelcss.moc"
