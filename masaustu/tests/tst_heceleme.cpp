#include <QtTest>

#include <array>

#include "cekirdek/dizgi/Heceleme.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {
// "ki·tap·la·rı" → hece sınırları
QString heceli(const QString& kelime)
{
    QString s = kelime;
    const QList<int> sinirlar = heceSinirlari(kelime);
    for (qsizetype i = sinirlar.size() - 1; i >= 0; --i)
        s.insert(sinirlar[i], u'·');
    return s;
}
} // namespace

class TstHeceleme : public QObject {
    Q_OBJECT
private slots:
    void bilinen_sozcukler_data()
    {
        QTest::addColumn<QString>("kelime");
        QTest::addColumn<QString>("beklenen");
        QTest::newRow("kitapları") << u"kitapları"_s << u"ki·tap·la·rı"_s;
        QTest::newRow("İstanbul") << u"İstanbul"_s << u"İs·tan·bul"_s;
        QTest::newRow("korkmak") << u"korkmak"_s << u"kork·mak"_s;          // 3 ünsüz: son ünsüzden önce
        QTest::newRow("saatlerce") << u"saatlerce"_s << u"sa·at·ler·ce"_s;  // ünlü ünlü
        QTest::newRow("arabalar") << u"arabalar"_s << u"ara·ba·lar"_s;      // başta tek harf kalmaz
        QTest::newRow("Türkçenin") << u"Türkçenin"_s << u"Türk·çe·nin"_s;
        QTest::newRow("büyük harf") << u"KİTAPLARI"_s << u"Kİ·TAP·LA·RI"_s;
        QTest::newRow("şapkalı") << u"hikâyecikler"_s << u"hi·kâ·ye·cik·ler"_s;
        QTest::newRow("program") << u"programlar"_s << u"prog·ram·lar"_s;   // baştaki öbek ilk hecede
        QTest::newRow("uzun") << u"kuvvetlenmesi"_s << u"kuv·vet·len·me·si"_s;
        QTest::newRow("kısa") << u"kitap"_s << u"kitap"_s;
        QTest::newRow("rakamlı") << u"1923yılında"_s << u"1923yılında"_s;
        const QString arapca = QString::fromUtf16(std::array<char16_t, 8>{0x0627, 0x0644, 0x0631, 0x062D, 0x0645, 0x0646, 0x0627, 0x0644}.data(), 8);
        QTest::newRow("Arapça") << arapca << arapca;
    }
    void bilinen_sozcukler()
    {
        QFETCH(QString, kelime);
        QFETCH(QString, beklenen);
        QCOMPARE(heceli(kelime), beklenen);
    }

    void metinde_sozcukler_ayri()
    {
        // "Allah'ın" kesmeyle bölünür; noktalama ve biçim karakteri (LRM) sözcük değildir.
        const QString metin = u"Bir kitapları"_s + QChar(0x200E) + u"okudu, İstanbul'daki mütevazı adam."_s;   // LRM
        QList<int> beklenen;
        for (const auto& [sozcuk, sinirlar] : {std::pair{u"kitapları"_s, QList<int>{2, 5, 7}},
                                               std::pair{u"İstanbul"_s, QList<int>{2, 5}},
                                               std::pair{u"mütevazı"_s, QList<int>{2, 4, 6}}}) {
            const int bas = int(metin.indexOf(sozcuk));
            for (int s : sinirlar)
                beklenen << bas + s;
        }
        QCOMPARE(tireKonumlari(metin), beklenen);
    }
};

QTEST_GUILESS_MAIN(TstHeceleme)
#include "tst_heceleme.moc"
