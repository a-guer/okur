#include <QtTest>

#include "cekirdek/arama/Katlama.h"

using namespace kelam;
using namespace Qt::StringLiterals;

// Android sozluk/Normallestirme.kt (strongLookupKey/foldedLookupKey), KelimeDeseni.kt ve herkul/reader/Boyama.kt
// aktarımı; beklenen değerler Android NormallestirmeTest ve brief'ten.
class TstKatlama : public QObject {
    Q_OBJECT

private slots:
    void katli_anahtar()
    {
        QCOMPARE(katliAnahtar(u"Kur’ân"_s), u"kuran"_s);
        QCOMPARE(katliAnahtar(u"İHLÂS"_s), u"ihlas"_s);
        QCOMPARE(katliAnahtar(u"IŞIK"_s), u"ışık"_s);
        QCOMPARE(katliAnahtar(u"lisan-ı hâl"_s), u"lisan ı hal"_s);
        // Android NormallestirmeTest: makron katlanır, Türkçe harfler ayrı kalır.
        QCOMPARE(katliAnahtar(u"istikāmet"_s), katliAnahtar(u"istikamet"_s));
        QVERIFY(katliAnahtar(u"kuran"_s) != katliAnahtar(u"küran"_s));
        QCOMPARE(katliAnahtar(u"MA'RİFET"_s), katliAnahtar(u"mârifet"_s));
        // Ayrışmış (NFD) girdi de aynı anahtara iner; baştaki/sondaki ve çoklu boşluk tekler.
        QCOMPARE(katliAnahtar(u"  Kâinat  ,  hikmet "_s), u"kainat hikmet"_s);
        QCOMPARE(katliAnahtar(QString()), QString());
    }

    void guclu_anahtar()
    {
        QCOMPARE(gucluAnahtar(u"Kur’ân"_s), u"kur'ân"_s);
        QVERIFY(gucluAnahtar(u"I"_s) != gucluAnahtar(u"İ"_s));
        QCOMPARE(gucluAnahtar(u"I"_s), u"ı"_s);
        QCOMPARE(gucluAnahtar(u"lisan-ı  hâl!"_s), u"lisan ı hâl"_s);
        QCOMPARE(gucluAnahtar(u"`Ali´"_s), u"'ali'"_s);
    }

    void kelime_deseni()
    {
        const auto eslesmeler = [](const QString& m) {
            QStringList l;
            for (auto it = kelimeDeseni().globalMatch(m); it.hasNext();)
                l << it.next().captured();
            return l;
        };
        QCOMPARE(eslesmeler(u"lisan-ı"_s), QStringList{u"lisan-ı"_s});
        QCOMPARE(eslesmeler(u"Kur’ân'ın, hikmet- ve -ı"_s), (QStringList{u"Kur’ân'ın"_s, u"hikmet"_s, u"ve"_s, u"ı"_s}));
        QCOMPARE(eslesmeler(u"bir 12 iki"_s), (QStringList{u"bir"_s, u"iki"_s}));
    }

    void boyama_araliklari()
    {
        QCOMPARE(boyamaAraliklari(u"bir hikmet var"_s, {u"hikmet"_s}), (QList<std::pair<int, int>>{{4, 10}}));
        // Katlanmış hâliyle eşleşir (büyük harf, şapka, kesme); bileşik kelime bütün olarak bakılır.
        QCOMPARE(boyamaAraliklari(u"HİKMETİ ve Kur’ân ile hikmet-i"_s, {u"hikmeti"_s, u"kuran"_s}),
                 (QList<std::pair<int, int>>{{0, 7}, {11, 17}}));
        QVERIFY(boyamaAraliklari(u"bir hikmet var"_s, {}).isEmpty());
    }

    // Külliyat kaynağındaki yumuşak tire (U+00AD, ≈2000 yerde: "Haz­reti") kelimeyi bölmez; aralık özgün metnin
    // ofsetleriyle (tire dahil) döner. Kelime dokunuşu (Dokunus.cpp) da tireyi yok sayar: bakılan kelime boyanır.
    void boyama_yumusak_tireli_kaynak()
    {
        const QString shy(QChar(0x00AD));
        QCOMPARE(boyamaAraliklari(u"bir Haz"_s + shy + u"reti var"_s, {u"hazreti"_s}),
                 (QList<std::pair<int, int>>{{4, 12}}));
        // Baştaki/sondaki tire aralığa girmez; tireli kelimenin iki parçası ayrı ayrı boyanmaz.
        QCOMPARE(boyamaAraliklari(shy + u"hikmet"_s + shy + u" haz"_s, {u"hikmet"_s, u"haz"_s}),
                 (QList<std::pair<int, int>>{{1, 7}, {9, 12}}));
        QVERIFY(boyamaAraliklari(u"Haz"_s + shy + u"reti"_s, {u"haz"_s, u"reti"_s}).isEmpty());
        // Birden çok tire ve bileşik kelime.
        QCOMPARE(boyamaAraliklari(u"te"_s + shy + u"fek"_s + shy + u"kür-ün"_s, {u"tefekkür ün"_s, u"tefekkürün"_s}),
                 (QList<std::pair<int, int>>{{0, 13}}));
    }
};

QTEST_GUILESS_MAIN(TstKatlama)
#include "tst_katlama.moc"
