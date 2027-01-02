// Okur Sunum'un en kötü durumu: 9 kişi, kişi başı 2000 not ve 5000 bakış, hepsi aynı kitapta, onda biri açık bölümde.
// İlk çekme, bölüm açma, kitap sayıları ve bellek ölçülür, yazdırılır; sınırlar ölçülenin çok üstündedir (yavaş makinede
// de geçsin), bozulmayı yakalar. Arayüz iş parçacığının nabzı bütün bu sürede tutulur.

#include "cekirdek/kulliyat/Kulliyat.h"
#include "sunum/SunumVerisi.h"
#include "yardimci/SahteSunum.h"
#include "yardimci/Yavas.h"

#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

using namespace kelam;
using namespace kelam::sunum;
using namespace kelam::sinama;

namespace {

const QString KITAP = u"herkul:pirlanta:deneme"_s;
constexpr int KISI = 9, NOT = 2000, BAKIS = 5000, BOLUM = 40, SAYFA = 10, CUMLE = 24;

const QStringList KELIMELER{u"zeytin"_s, u"bahçe"_s, u"rüzgâr"_s, u"defter"_s, u"kandil"_s, u"yağmur"_s, u"pencere"_s, u"serçe"_s,
                            u"ıhlamur"_s, u"sokak"_s, u"menekşe"_s, u"köprü"_s, u"değirmen"_s, u"ırmak"_s, u"çeşme"_s, u"sandık"_s};

// Arayüz iş parçacığının iki olay arasındaki en uzun boşluğu.
class Nabiz {
public:
    Nabiz()
    {
        QObject::connect(&zaman_, &QTimer::timeout, &zaman_, [this] { enUzun_ = std::max(enUzun_, saat_.restart()); });
        zaman_.setTimerType(Qt::PreciseTimer);
        zaman_.start(1);
        saat_.start();
    }
    qint64 al() { return std::exchange(enUzun_, 0); }

private:
    QTimer zaman_;
    QElapsedTimer saat_;
    qint64 enUzun_ = 0;
};

double bellekMb()
{
#ifdef Q_OS_LINUX
    QFile f(u"/proc/self/statm"_s);
    if (f.open(QIODevice::ReadOnly))
        return f.readAll().split(' ').value(1).toDouble() * double(sysconf(_SC_PAGESIZE)) / (1024 * 1024);
#endif
    return 0;
}

QString kelime(int n) { return KELIMELER.at(n % KELIMELER.size()); }

} // namespace

class TstSunumOlcum : public QObject {
    Q_OBJECT

private slots:
    void en_kotu_durum()
    {
        KELAM_YAVAS();
        QTemporaryDir kok;
        QVERIFY(kulliyatYaz(kok.path(), u"deneme"_s, BOLUM, SAYFA, [](int m, int s) {
            QString y;
            for (int c = 0; c < CUMLE; ++c)
                y += u"Cümle %1 içinde %2 ile %3 yan yana durur, %4 uzaktan görünür. "_s.arg(m * 10000 + s * 100 + c)
                         .arg(kelime(m + s + c), kelime(m + 3 * c + 1), kelime(2 * s + c + 5));
            return y;
        }));
        const QString paketKoku = kok.filePath(u"onbellek/kitaplarim"_s);
        const auto kulliyat = std::make_shared<const Kulliyat>(kok.path(), paketKoku);
        QList<Bolum> bolumler;
        for (int b = 0; b < BOLUM; ++b)
            bolumler.append(kulliyat->bolum(*kulliyat->kitap(KITAP), b));

        SahteSunum s;
        for (int k = 0; k < KISI; ++k) {
            const QString id = okurKimligi(k + 1);
            s.okur(id, u"Kişi %1"_s.arg(k + 1));
            QList<std::tuple<QString, QString, QJsonObject>> l;
            for (const QString& w : KELIMELER)
                l.append({u"sozcuk"_s, w + u'|', sozcukBelgesi(w)});
            for (int i = 0; i < NOT; ++i) {
                const Bolum& b = bolumler.at(i % 10 == 0 ? 0 : i % BOLUM);
                const QString alinti = b.metin.mid(int((qint64(i) * 7919 + k * 131) % (b.metin.size() - 80)), 60);
                l.append({u"not"_s, u"n%1"_s.arg(i), notBelgesi(KITAP, b, alinti, u"uydurma not %1"_s.arg(i), u"@highlight-slot:1:40"_s,
                                                                u"highlight"_s, 1 + i % 300)});
            }
            for (int i = 0; i < BAKIS; ++i) {
                const Bolum& b = bolumler.at(i % 10 == 0 ? 0 : i % BOLUM);
                const QString w = kelime(i / 10 + k);
                l.append({u"sozcuk_bakis"_s, u"b%1"_s.arg(i),
                          bakisBelgesi(w + u'|', KITAP, b, w, int((qint64(i) * 104729) % (b.metin.size() / 2)), 1 + i % 300)});
            }
            for (int g = 1; g <= 300; ++g)
                l.append({u"okuma_kaydi"_s, KITAP + u':' + QDate(2026, 1, 1).addDays(g - 1).toString(Qt::ISODate) + u":cbir"_s,
                          sureBelgesi(60'000)});
            s.kayitlar(id, l);
        }

        SunumVerisi v(kulliyat, paketKoku);
        v.baslat(s.adres(), SahteSunum::ANAHTAR);
        QTRY_COMPARE(v.kisiler()->sayi(), KISI);
        const double once = bellekMb();
        Nabiz nabiz;
        QElapsedTimer saat;
        saat.start();
        v.hepsiniSec(true);
        QTRY_VERIFY_WITH_TIMEOUT(!v.gorunenler().isEmpty(), 120'000);
        const qint64 ilkKisi = saat.elapsed();
        QTRY_COMPARE_WITH_TIMEOUT(v.gorunenler().size(), KISI, 120'000);
        const qint64 cekme = saat.elapsed(), cekmeNabzi = nabiz.al();
        const double sonra = bellekMb();

        // Kitap açılınca: açık bölüm, sonra komşusu.
        const auto hazir = [&](int bolum) {
            for (const auto& g : v.gorunenler())
                if (!v.bolumIsaretleri(g.id, KITAP, bolum))
                    return false;
            return true;
        };
        saat.restart();
        v.bolumleriIste(KITAP, {0, 1});
        QTRY_VERIFY_WITH_TIMEOUT(hazir(0), 60'000);
        const qint64 acma = saat.elapsed();
        QTRY_VERIFY_WITH_TIMEOUT(hazir(1), 60'000);
        const qint64 komsu = saat.elapsed();
        qsizetype isaret = 0, yersiz = 0;
        for (const auto& g : v.gorunenler()) {
            isaret += v.bolumIsaretleri(g.id, KITAP, 0)->isaretler.size();
            yersiz += v.bolumIsaretleri(g.id, KITAP, 0)->yersizler.size();
        }
        const qint64 acmaNabzi = nabiz.al();

        saat.restart();
        const auto sayilar = [&] {
            bool h = true;
            for (const auto& g : v.gorunenler())
                h = v.istatistik(g.id, KITAP).yerBelli && h;
            return h;
        };
        QTRY_VERIFY_WITH_TIMEOUT(sayilar(), 60'000);
        const qint64 istatistik = saat.elapsed();
        // Bir kişinin bütün listesi (kişi sayfası açılınca).
        saat.restart();
        QTRY_VERIFY_WITH_TIMEOUT(v.liste(okurKimligi(1)), 60'000);
        const qint64 liste = saat.elapsed();
        const KisiListesiP satirlar = v.liste(okurKimligi(1));
        const qint64 listeNabzi = nabiz.al();

        // Biri yeni not yazınca: yoklamadan sonra yalnız o çekilir, özeti ve açık bölümü yenilenir.
        s.kayit(okurKimligi(1), u"not"_s, u"yeni"_s, notBelgesi(KITAP, bolumler.at(0), bolumler.at(0).metin.mid(100, 30), u"taze"_s,
                                                                u"@highlight-slot:1:40"_s));
        v.yenidenDene();
        saat.restart();
        const KisiOzetiP eski = v.ozet(okurKimligi(1));
        QTRY_VERIFY_WITH_TIMEOUT(v.ozet(okurKimligi(1)) != eski, 60'000);
        const qint64 artim = saat.elapsed();
        QTest::qWait(300);
        const qint64 artimNabzi = nabiz.al();

        qInfo().noquote() << u"ÖLÇÜM ilk kişi %1 ms, dokuz kişi %2 ms (nabız %3 ms); bölüm %4 karakter: açık %5 ms, komşu %6 ms (nabız "
                             "%7 ms), %8 işaret, %9 yersiz"_s
                                 .arg(ilkKisi).arg(cekme).arg(cekmeNabzi).arg(bolumler.at(0).metin.size()).arg(acma).arg(komsu)
                                 .arg(acmaNabzi).arg(isaret).arg(yersiz);
        qInfo().noquote() << u"ÖLÇÜM sayılar %1 ms, bir kişinin listeleri %2 ms, artım %3 ms (nabız %4 ms); bellek "
                             "%5 → %6 MB"_s
                                 .arg(istatistik).arg(liste).arg(artim).arg(std::max(listeNabzi, artimNabzi)).arg(once, 0, 'f', 0).arg(sonra, 0, 'f', 0);

        QCOMPARE(satirlar->notlar.size(), NOT);
        QCOMPARE(satirlar->kelimeler.size(), KELIMELER.size());
        QVERIFY(isaret >= KISI * NOT / 10);
        QVERIFY(cekme < 60'000);
        QVERIFY(acma < 5'000);
        QVERIFY(std::max({cekmeNabzi, acmaNabzi, listeNabzi, artimNabzi}) < 250);
        QVERIFY(sonra - once < 600);
    }
};

QTEST_MAIN(TstSunumOlcum)
#include "tst_sunum_olcum.moc"
