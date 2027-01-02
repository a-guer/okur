// Kâğıt dokusu (KagitDokusu): her makinede aynı, sınırlı, dikişsiz ve üstündeki yazı okunur (tasarım 2027-01-01 §3.2, §3.4).

#include "arayuz/CizimDugumleri.h"
#include "arayuz/KagitDokusu.h"
#include "arayuz/Tema.h"

#include <QtTest>

#include <algorithm>
#include <cmath>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

int alfa(const QImage& r, int x, int y) { return qAlpha(r.pixel(x, y)); }

// Komşu iki sütun (ya da satır) arasındaki ortalama alfa farkı.
double komsuFarki(const QImage& r, int a, int b, bool sutun)
{
    double t = 0;
    for (int i = 0; i < r.width(); ++i)
        t += std::abs(sutun ? alfa(r, a, i) - alfa(r, b, i) : alfa(r, i, a) - alfa(r, i, b));
    return t / r.width();
}

} // namespace

class TstKagitDokusu : public QObject {
    Q_OBJECT

private slots:
    void kareler_data()
    {
        QTest::addColumn<bool>("koyu");
        QTest::newRow("acik") << false;
        QTest::newRow("koyu") << true;
    }
    void kareler()
    {
        QFETCH(bool, koyu);
        const QImage r = kagitDokusu(koyu);
        QCOMPARE(r.size(), QSize(256, 256));
        QCOMPARE(r.format(), QImage::Format_ARGB32_Premultiplied);
        const int sinir = koyu ? 4 : 6;
        int enAz = 255, enCok = 0;
        double toplam = 0;
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                const QRgb p = reinterpret_cast<const QRgb*>(r.constScanLine(y))[x];   // ham, öncül çarpımlı
                const int a = qAlpha(p);
                enAz = std::min(enAz, a);
                enCok = std::max(enCok, a);
                toplam += a;
                QCOMPARE(p, koyu ? qRgba(a, a, a, a) : qRgba(0, 0, 0, a));   // beyaz / siyah
            }
        QCOMPARE(enAz, 0);
        QCOMPARE(enCok, sinir);
        const double ortalama = toplam / (256 * 256);
        QVERIFY2(ortalama > 0.5 && ortalama < sinir * 0.7, qPrintable(QString::number(ortalama)));
        // Döşenince dikiş görünmez: karşı kenarlar da komşudur.
        for (const bool sutun : {true, false}) {
            double icte = 0;
            for (int i = 0; i < 255; ++i)
                icte = std::max(icte, komsuFarki(r, i, i + 1, sutun));
            const double kenarda = komsuFarki(r, 255, 0, sutun);
            QVERIFY2(kenarda <= icte, qPrintable(u"%1 > %2"_s.arg(kenarda).arg(icte)));
        }
    }

    void hep_ayni()
    {
        for (const bool koyu : {false, true}) {
            const QImage a = kagitDokusuUret(koyu), b = kagitDokusuUret(koyu);
            QCOMPARE(QByteArrayView(a.constBits(), a.sizeInBytes()), QByteArrayView(b.constBits(), b.sizeInBytes()));
            QCOMPARE(kagitDokusu(koyu), a);
        }
        KagitDokusuSaglayici s;
        QSize boyut;
        QCOMPARE(s.requestImage(u"acik"_s, &boyut, {}), kagitDokusu(false));
        QCOMPARE(boyut, QSize(256, 256));
        QCOMPARE(s.requestImage(u"koyu"_s, &boyut, {}), kagitDokusu(true));
    }

    // Dokunun en koyu (koyu temada en açık) noktasında yazı okunur; sekiz tema, düz ve Risale.
    void dokuda_yazi_okunur()
    {
        for (int tema = 0; tema < OkuyucuPaleti::SAYI; ++tema)
            for (const bool risale : {false, true}) {
                const OkuyucuPaleti p = OkuyucuPaleti::al(tema, risale);
                const QImage r = kagitDokusu(p.koyu);
                int enCok = 0;
                for (int y = 0; y < 256; ++y)
                    for (int x = 0; x < 256; ++x)
                        enCok = std::max(enCok, alfa(r, x, y));
                const float a = float(enCok) / 255, t = p.koyu ? 1 : 0;
                const QColor kagit = QColor::fromRgbF(t * a + p.yuzey.redF() * (1 - a), t * a + p.yuzey.greenF() * (1 - a),
                                                      t * a + p.yuzey.blueF() * (1 - a));
                for (const auto& [ad, yazi, alt] : {std::tuple{u"gövde"_s, p.govde, 7.0}, {u"soluk"_s, p.soluk, 4.5}, {u"bağlantı"_s, p.vurgu, 4.5}}) {
                    const double k = cizim::karsitlik(yazi, kagit);
                    QVERIFY2(k >= alt, qPrintable(u"tema %1 risale %2 %3: %4"_s.arg(tema).arg(risale).arg(ad).arg(k)));
                }
            }
    }
};

QTEST_MAIN(TstKagitDokusu)
#include "tst_kagit_dokusu.moc"
