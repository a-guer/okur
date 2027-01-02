// Kitap aktarımı: parçalı yükleme, paket indirme (K3) ve asıl dosya indirme; sahte bellek sunucusuna karşı.

#include <QtTest>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>

#include <limits>

#include "cekirdek/kitaplarim/KitapAktarimi.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"
#include "yardimci/SahteKitapSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {
using Araliklar = QList<std::pair<qint64, qint64>>;   // kanıt aralıkları (ofset, uzunluk)
constexpr qint64 MIB = 1024 * 1024;
const QString epubKimligi = u"u-b830f1d3c6061c7bceef78e4cd036205"_s;
const QString v2Kimligi = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
const QString pdfKimligi = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;   // ortak PDF fikstürü (kismi → tam)

QString v2FiksturKlasoru()
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s;
}

QString fiksturKlasoru()
{
    return v2FiksturKlasoru() + u"/v1"_s;
}

// Büyüyen PDF paketinin iki yayımı: "kismi" (1. ve 3. bölüm) ve "tam".
QString pdfFiksturu(const QString& surum)
{
    return v2FiksturKlasoru() + u"/pdf/"_s + surum;
}

// Klasörün altındaki bütün dosyaların göreli yolları (gizliler dahil), sıralı.
QStringList dosyaAgaci(const QString& klasor)
{
    QStringList l;
    QDirIterator it(klasor, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        l << QDir(klasor).relativeFilePath(it.next());
    l.sort();
    return l;
}

QByteArray rastgele(qint64 boyut)
{
    QByteArray b(int(boyut), Qt::Uninitialized);
    quint32 x = 12345;
    for (int i = 0; i < b.size(); ++i) {
        x = x * 1664525u + 1013904223u;
        b[i] = char(x >> 24);
    }
    return b;
}

QString shaDosya(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    return QString::fromLatin1(h.result().toHex());
}

bool yaz(const QString& yol, const QByteArray& veri)
{
    QFile f(yol);
    return f.open(QIODevice::WriteOnly) && f.write(veri) == veri.size();
}

// Sıkıştırılmamış tek girdili ZIP'in başı (yerel başlık + ad + veri): Markdown paketi ve adı değiştirilmiş EPUB.
QByteArray zipBasi(const QByteArray& ad, const QByteArray& veri)
{
    QByteArray b("PK\x03\x04", 4);
    const auto u16 = [&b](int v) { b.append(char(v & 0xFF)).append(char((v >> 8) & 0xFF)); };
    const auto u32 = [&u16](qsizetype v) {
        u16(int(v & 0xFFFF));
        u16(int((v >> 16) & 0xFFFF));
    };
    u16(20);              // sürüm
    u16(0);               // bayraklar
    u16(0);               // yöntem: saklı
    u16(0);               // saat
    u16(0);               // tarih
    u32(0);               // crc (denetlenmez)
    u32(veri.size());     // sıkıştırılmış boy
    u32(veri.size());     // açık boy
    u16(int(ad.size()));
    u16(0);               // ek alan
    return b + ad + veri;
}

QByteArray oku(const QString& yol)
{
    QFile f(yol);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

Ilerleme sessiz()
{
    return [](qint64, qint64) { return true; };
}

// Sunucunun paket özeti hesabı: yola göre (bayt) sıralı "yol\tsha256\tboyut\n" satırlarının SHA-256'sı.
QString manifestOzeti(QList<PaketDosyasi> dosyalar)
{
    std::sort(dosyalar.begin(), dosyalar.end(),
              [](const PaketDosyasi& a, const PaketDosyasi& b) { return a.yol.toUtf8() < b.yol.toUtf8(); });
    QByteArray satirlar;
    for (const PaketDosyasi& d : dosyalar)
        satirlar += (d.yol + u'\t' + d.sha256 + u'\t' + QString::number(d.boyut) + u'\n').toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(satirlar, QCryptographicHash::Sha256).toHex());
}

// Verilen dosya listesini kendi tutarlı özetiyle sunan sahte sunucu.
struct Manifestli : SahteKitapSunucusu {
    QList<PaketDosyasi> dosyalar;
    QString ozet;
    explicit Manifestli(QList<PaketDosyasi> d) : dosyalar(std::move(d)), ozet(manifestOzeti(dosyalar)) {}
    PaketManifesti paket(QString) override { return {ozet, 2, dosyalar}; }
};

QString ozetOku(const QString& kimlik, const QString& klasor = fiksturKlasoru())
{
    QFile f(klasor + u"/manifestler/"_s + kimlik + u".json"_s);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(u"paketOzeti").toString();
}
} // namespace

class TstKitapAktarimi : public QObject {
    Q_OBJECT

    SahteKitapSunucusu paketSunucusu() const
    {
        SahteKitapSunucusu s;
        s.fiksturKlasoru = fiksturKlasoru();
        s.paketKimligi = epubKimligi;
        return s;
    }

private slots:
    void yukleme_parcalari_4mib()
    {
        QTemporaryDir d;
        const QByteArray veri = rastgele(9 * MIB);
        const QString yol = d.filePath(u"kitap.epub"_s);
        QVERIFY(yaz(yol, veri));
        SahteKitapSunucusu s;
        QList<qint64> bildirilen;
        const QString id = kitapYukle(s, yol, u"Kitap.epub"_s, [&](qint64 bitti, qint64 toplam) {
            bildirilen.append(bitti);
            return toplam == 9 * MIB;
        });
        const QString sha = QString::fromLatin1(QCryptographicHash::hash(veri, QCryptographicHash::Sha256).toHex());
        QCOMPARE(id, u"u-"_s + sha.left(32));
        QCOMPARE(s.ofsetler, (QList<qint64>{0, 4 * MIB, 8 * MIB}));
        QCOMPARE(s.boylar, (QList<qint64>{4 * MIB, 4 * MIB, 1 * MIB}));
        QCOMPARE(bildirilen.last(), 9 * MIB);
    }

    void yukleme_kaldigi_yerden()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"kitap.txt"_s);
        QVERIFY(yaz(yol, rastgele(9 * MIB)));
        SahteKitapSunucusu s;
        s.baslangicAlinan = 4 * MIB;
        s.uyusmazlikAlinanlari = {8 * MIB};
        kitapYukle(s, yol, u"kitap.txt"_s, sessiz());
        QCOMPARE(s.ofsetler, (QList<qint64>{4 * MIB, 8 * MIB}));
        QCOMPARE(s.boylar.last(), 1 * MIB);
    }

    void ayni_dosya_yuklenmez()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"kitap.EPUB"_s);   // büyük harfli uzantı da geçerli
        QVERIFY(yaz(yol, rastgele(1000)));
        SahteKitapSunucusu s;
        s.var = true;
        const QString id = kitapYukle(s, yol, u"kitap.EPUB"_s, sessiz());
        QVERIFY(id.startsWith(u"u-"_s));
        QVERIFY(s.ofsetler.isEmpty());
    }

    void sunucu_oturumu_yoksa_yeniden_baslar()
    {
        // 404 (sunucu yeniden başladı): istemci yeniden başlatıp devam eder.
        struct Yeniden : SahteKitapSunucusu {
            bool ilk = true;
            ParcaSonucu parcaGonder(QString y, qint64 o, QByteArray p) override
            {
                if (ilk) {
                    ilk = false;
                    throw KitapHatasi(u"not_found"_s, u"x"_s, 404);
                }
                return SahteKitapSunucusu::parcaGonder(y, o, p);
            }
        } s;
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5000)));
        kitapYukle(s, yol, u"k.txt"_s, sessiz());
        QCOMPARE(s.yuklemeBaslatSayisi, 2);
        QCOMPARE(s.ofsetler, (QList<qint64>{0}));
    }

    // Oturumu düşen yükleme iptal edilmişse yeniden başlatılmaz: hiçbir istek çıkmaz, kapatılacak oturum da kalmaz.
    void iptal_edilen_yukleme_404ten_sonra_yeniden_baslamaz()
    {
        struct Dusen : SahteKitapSunucusu {
            bool iptal = false;
            int sonrakiIstekler = 0;
            YuklemeBaslangici yuklemeBaslat(QString sha, qint64 b, QString a, QString c) override
            {
                sonrakiIstekler += iptal;
                return SahteKitapSunucusu::yuklemeBaslat(sha, b, a, c);
            }
            ParcaSonucu parcaGonder(QString, qint64, QByteArray) override
            {
                sonrakiIstekler += iptal;
                iptal = true;   // kullanıcı parça giderken İptal'e bastı
                throw KitapHatasi(u"not_found"_s, u"x"_s, 404);
            }
        } s;
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5000)));
        QString oturum;
        const Ilerleme iptalYoksa = [&](qint64, qint64) { return !s.iptal; };
        QVERIFY_EXCEPTION_THROWN(kitapYukle(s, yol, u"k.txt"_s, iptalYoksa, &oturum), AktarimIptali);
        QCOMPARE(s.sonrakiIstekler, 0);
        QCOMPARE(s.yuklemeBaslatSayisi, 1);
        QVERIFY(oturum.isEmpty());
    }

    // Sunucu kitabı oluşturduysa iptal geç kalmıştır: kitap bildirilir (yoksa "iptal edilen" kitap rafta belirirdi).
    void son_parcadan_sonra_iptal_kitabi_bildirir()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5000)));
        SahteKitapSunucusu s;
        const Ilerleme dur = [](qint64, qint64) { return false; };
        QVERIFY(kitapYukle(s, yol, u"k.txt"_s, dur).startsWith(u"u-"_s));
        s.var = true;
        QVERIFY(kitapYukle(s, yol, u"k.txt"_s, dur).startsWith(u"u-"_s));
    }

    // Yarıda kalan yüklemenin oturum kimliği çağırana kalır (iptalde kapatabilsin); biten yüklemede boştur.
    void acik_oturum_bildirilir()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5 * MIB)));
        SahteKitapSunucusu s;
        QString oturum;
        const Ilerleme dur = [](qint64, qint64) { return false; };
        QVERIFY_EXCEPTION_THROWN(kitapYukle(s, yol, u"k.txt"_s, dur, &oturum), AktarimIptali);
        QCOMPARE(QStringList{oturum}, s.acikOturumlar);
        kitapYukle(s, yol, u"k.txt"_s, sessiz(), &oturum);
        QVERIFY(oturum.isEmpty());
    }

    // ---- dosyaya sahip olma kanıtı (G7, G27) ----

    // İstemci dalgası m2: kitap kimliği kuralının ortak vektörü (server/test_kitaplik.py test_kimlik_vektoru ve
    // Android aynı sabitleri bekler). Sınamalardaki asilKimligi yardımcısı istemcinin kopyasıyla türettiği için sunucu
    // kuralı değişse yeşil kalırdı; bu sabitler kalmaz.
    void kimlik_vektoru()
    {
        QByteArray veri;
        for (int i = 0; i < 16; ++i)
            for (int b = 0; b < 256; ++b)
                veri.append(char(b));
        const QByteArray sha = QCryptographicHash::hash(veri, QCryptographicHash::Sha256);
        QCOMPARE(sha.toHex(), QByteArray("c8f5d0341d54d951a71b136e6e2afcb14d11ed8489a7ae126a8fee0df6ecf193"));
        for (const QString& kimlik : {u"u-c8f5d0341d54d951a71b136e6e2afcb1"_s, u"u-3ba111771a32b8185ffe854de67e5696"_s,
                                      u"u-57b250e50a89aa7a6e9d468bfa4309ee"_s})
            QVERIFY2(kelam::asilKimlikleTutar(kimlik, sha), qPrintable(kimlik));
        QVERIFY(!kelam::asilKimlikleTutar(u"u-c8f5d0341d54d951a71b136e6e2afcb2"_s, sha));
        QVERIFY(!kelam::asilKimlikleTutar(u"u-3ba111771a32b8185ffe854de67e5697"_s, sha));
    }

    // Ortak vektör: server/test_kitaplik.py KanitTesti.test_kanit_vektoru ve Android sınaması aynı değeri bekler.
    void kanit_vektoru()
    {
        QByteArray dilim(256, Qt::Uninitialized);
        for (int i = 0; i < 256; ++i)
            dilim[i] = char(i);
        QTemporaryDir d;
        const QString yol = d.filePath(u"vektor.bin"_s);
        QVERIFY(yaz(yol, dilim.repeated(8192)));
        QFile f(yol);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const Kanit k{QByteArray::fromHex("00112233445566778899aabbccddeeff"),
                      {{0, 32768}, {1000000, 32768}, {2064384, 32768}}};
        QCOMPARE(kelam::kanitOzeti(f, k), u"fed23d0e2a8ed0385e42c2a38f3dbf6eda7c147d4768f25b9a39e2c39f7a94c0"_s);
    }

    // Kısa dosyada tek aralık bütün dosyadır: okuma tamponundan (256 KiB) uzun aralığın tamamı özetlenir.
    void kanit_uzun_aralik()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"uzun.bin"_s);
        const QByteArray veri = rastgele(MIB + 100);
        QVERIFY(yaz(yol, veri));
        QFile f(yol);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray tuz(16, '\x05');
        const auto beklenen = [&](qint64 ofset, qint64 boy) {
            return QString::fromLatin1(
                QCryptographicHash::hash(tuz + veri.mid(ofset, boy), QCryptographicHash::Sha256).toHex());
        };
        QCOMPARE(kelam::kanitOzeti(f, Kanit{tuz, {{0, MIB}}}), beklenen(0, MIB));
        QCOMPARE(kelam::kanitOzeti(f, Kanit{tuz, {{7, 256 * 1024 + 1}}}), beklenen(7, 256 * 1024 + 1));
        QCOMPARE(kelam::kanitOzeti(f, Kanit{tuz, {{0, MIB + 100}}}), beklenen(0, MIB + 100));
    }

    void kanit_tutarsa_yuklenmez()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.epub"_s);
        const QByteArray veri = rastgele(5 * MIB);
        QVERIFY(yaz(yol, veri));
        SahteKitapSunucusu s;
        const QByteArray tuz(16, '\x07');
        s.kanit = Kanit{tuz, {{0, 32768}, {3 * MIB + 5, 32768}, {5 * MIB - 32768, 32768}}};
        s.kanitOzeti = QString::fromLatin1(
            QCryptographicHash::hash(tuz + veri.left(32768) + veri.mid(3 * MIB + 5, 32768) + veri.right(32768),
                                     QCryptographicHash::Sha256).toHex());
        s.baslangicAlinan = 4 * MIB;   // yarım yükleme olsa da önce kanıt
        qint64 son = 0;
        QString oturum;
        const QString id = kitapYukle(s, yol, u"k.epub"_s, [&](qint64 bitti, qint64) { son = bitti; return true; }, &oturum);
        QCOMPARE(id, u"u-"_s + shaDosya(yol).left(32));
        QVERIFY(s.ofsetler.isEmpty());   // hiç parça gitmedi
        QCOMPARE(s.kanitYanitlari, QStringList{s.kanitOzeti});
        QCOMPARE(son, 5 * MIB);
        QVERIFY(oturum.isEmpty());
    }

    void kanit_reddedilirse_yukler_data()
    {
        QTest::addColumn<QString>("kod");
        QTest::addColumn<int>("durum");
        QTest::newRow("uyuşmuyor") << QString() << 0;   // sahte, özet tutmadığı için 400 kanit_uyusmuyor der
        QTest::newRow("geçersiz") << u"kanit_gecersiz"_s << 409;
        QTest::newRow("sunucu hatası") << u"server_error"_s << 500;   // kanıt ucu bozuk: tam yükleme yine çalışır
        QTest::newRow("vekil sayfası") << QString(u"http"_s) << 502;
    }
    void kanit_reddedilirse_yukler()
    {
        QFETCH(QString, kod);
        QFETCH(int, durum);
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.epub"_s);
        QVERIFY(yaz(yol, rastgele(9 * MIB)));
        SahteKitapSunucusu s;
        s.kanit = Kanit{QByteArray(16, 'x'), {{0, 32768}}};
        s.kanitOzeti = u"tutmaz"_s;
        s.kanitHatasi = kod;
        s.kanitHataDurumu = durum;
        s.baslangicAlinan = 4 * MIB;
        QVERIFY(kitapYukle(s, yol, u"k.epub"_s, sessiz()).startsWith(u"u-"_s));
        QCOMPARE(s.kanitYanitlari.size(), 1);   // yeniden denenmez
        QCOMPARE(s.yuklemeBaslatSayisi, 1);     // aynı oturum, kaldığı yerden
        QCOMPARE(s.ofsetler, (QList<qint64>{4 * MIB, 8 * MIB}));
    }

    void bozuk_kanit_yok_sayilir_data()
    {
        QTest::addColumn<Araliklar>("araliklar");
        using A = Araliklar;
        QTest::newRow("sonu aşar") << A{{0, 100}, {4950, 51}};
        QTest::newRow("dışarıda") << A{{5000, 1}};
        QTest::newRow("negatif") << A{{-1, 10}};
        QTest::newRow("boş aralık") << A{{0, 0}};
        QTest::newRow("taşan toplama") << A{{1, std::numeric_limits<qint64>::max()}};
        QTest::newRow("dosyadan çok okutan") << A{{0, 5000}, {0, 5000}};
        QTest::newRow("aralıksız") << A{};
    }
    void bozuk_kanit_yok_sayilir()
    {
        QFETCH(Araliklar, araliklar);
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5000)));
        SahteKitapSunucusu s;
        s.kanit = Kanit{QByteArray(16, 'x'), araliklar};
        QVERIFY(kitapYukle(s, yol, u"k.txt"_s, sessiz()).startsWith(u"u-"_s));
        QVERIFY(s.kanitYanitlari.isEmpty());
        QCOMPARE(s.ofsetler, (QList<qint64>{0}));
    }

    // Özetten sonra değişen dosya kanıtlanmaz; tam yükleme yolu denenir (sunucu özeti zaten kendisi denetler). Silinen
    // dosya açık tutamaçtan okunabilse de kanıtlanmaz.
    void degisen_dosya_kanitlanmaz_data()
    {
        QTest::addColumn<int>("tur");
        QTest::newRow("zamanı değişti") << 0;
        QTest::newRow("boyutu değişti") << 1;
        QTest::newRow("silindi") << 2;
    }
    void degisen_dosya_kanitlanmaz()
    {
        QFETCH(int, tur);
        struct Degistiren : SahteKitapSunucusu {
            QString yol;
            int tur = 0;
            YuklemeBaslangici yuklemeBaslat(QString sha, qint64 b, QString a, QString c) override
            {
                if (tur == 2) {
                    QFile::remove(yol);
                } else if (QFile f(yol); f.open(QIODevice::ReadWrite)) {
                    const QDateTime onceki = f.fileTime(QFileDevice::FileModificationTime);
                    if (tur == 1)
                        f.seek(f.size());   // sona eklenir, zamanı eskisi gibi bırakılır
                    f.write("degisti");
                    f.flush();   // zamanı sonradan ezmesin
                    f.setFileTime(tur == 1 ? onceki : onceki.addSecs(60), QFileDevice::FileModificationTime);
                }
                return SahteKitapSunucusu::yuklemeBaslat(sha, b, a, c);
            }
        } s;
        QTemporaryDir d;
        s.yol = d.filePath(u"k.txt"_s);
        s.tur = tur;
        QVERIFY(yaz(s.yol, rastgele(5000)));
        s.kanit = Kanit{QByteArray(16, 'x'), {{0, 5000}}};
        QVERIFY(kitapYukle(s, s.yol, u"k.txt"_s, sessiz()).startsWith(u"u-"_s));
        QVERIFY(s.kanitYanitlari.isEmpty());
        QCOMPARE(s.ofsetler, (QList<qint64>{0}));
    }

    // Doğru kanıtın yanıtı yolda kaybolursa kitap eklenmiştir: yeniden başlatınca "var" gelir. Oturumu bulunamayan (404)
    // kanıtta da yeniden başlatılır. Kullanıcı ikisinde de hata görmez.
    void kanit_yaniti_kaybolursa_yeniden_baslar_data()
    {
        QTest::addColumn<QString>("kod");
        QTest::addColumn<int>("durum");
        QTest::addColumn<bool>("islendi");
        QTest::newRow("ağ, işlenmiş") << u"ag"_s << 0 << true;
        QTest::newRow("ağ, işlenmemiş") << u"ag"_s << 0 << false;
        QTest::newRow("404, başka cihaz bitirmiş") << u"not_found"_s << 404 << true;
        QTest::newRow("404, kanıtsız oturum") << u"not_found"_s << 404 << false;
    }
    void kanit_yaniti_kaybolursa_yeniden_baslar()
    {
        QFETCH(QString, kod);
        QFETCH(int, durum);
        QFETCH(bool, islendi);
        struct Kaybeden : SahteKitapSunucusu {
            bool islendi = false;
            QString kanitGonder(QString y, QString o) override
            {
                try {
                    return SahteKitapSunucusu::kanitGonder(y, o);
                } catch (...) {
                    var = islendi;
                    kanitHatasi.clear();
                    throw;
                }
            }
        } s;
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        const QByteArray veri = rastgele(5000);
        QVERIFY(yaz(yol, veri));
        s.islendi = islendi;
        s.kanitHatasi = kod;
        s.kanitHataDurumu = durum;
        s.kanit = Kanit{QByteArray(16, 'x'), {{0, 5000}}};
        s.kanitOzeti = QString::fromLatin1(
            QCryptographicHash::hash(QByteArray(16, 'x') + veri, QCryptographicHash::Sha256).toHex());
        QVERIFY(kitapYukle(s, yol, u"k.txt"_s, sessiz()).startsWith(u"u-"_s));
        QCOMPARE(s.yuklemeBaslatSayisi, 2);
        // İşlenmemiş ağ hatasında kanıt hâlâ açıktır ve yeniden gönderilir; kanıtsız oturumda dosya yüklenir.
        QCOMPARE(s.kanitYanitlari.size(), !islendi && durum == 0 ? 2 : 1);
        QCOMPARE(s.ofsetler.size(), !islendi && durum == 404 ? 1 : 0);
    }

    // Doğru kanıt ama kitap paya sığmıyor (G27): alan doldu denir, parça gitmez; oturum kimliği çağırana kalır (kapatır).
    void kanittan_sonra_kota_doldu()
    {
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5000)));
        SahteKitapSunucusu s;
        s.kanit = Kanit{QByteArray(16, 'x'), {{0, 5000}}};
        s.kanitHatasi = u"kota_doldu"_s;
        s.kanitHataDurumu = 413;
        QString oturum;
        try {
            kitapYukle(s, yol, u"k.txt"_s, sessiz(), &oturum);
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::KOTA_DOLDU);
        }
        QVERIFY(s.ofsetler.isEmpty());
        QCOMPARE(QStringList{oturum}, s.acikOturumlar);
    }

    // Kanıt giderken İptal: ağ hatası gibi kesilen çağrıdan sonra hiçbir istek çıkmaz.
    void kanit_sirasinda_iptal()
    {
        struct Iptalli : SahteKitapSunucusu {
            bool iptal = false;
            QString kanitGonder(QString, QString) override
            {
                iptal = true;
                throw KitapHatasi(u"ag"_s, KitapMetinleri::SUNUCUYA_ULASILAMADI);
            }
        } s;
        QTemporaryDir d;
        const QString yol = d.filePath(u"k.txt"_s);
        QVERIFY(yaz(yol, rastgele(5000)));
        s.kanit = Kanit{QByteArray(16, 'x'), {{0, 5000}}};
        QString oturum;
        QVERIFY_EXCEPTION_THROWN(kitapYukle(s, yol, u"k.txt"_s, [&](qint64, qint64) { return !s.iptal; }, &oturum),
                                 AktarimIptali);
        QCOMPARE(s.yuklemeBaslatSayisi, 1);
        QVERIFY(s.ofsetler.isEmpty());
        QCOMPARE(QStringList{oturum}, s.acikOturumlar);
    }

    void yuklenemeyecek_dosyanin_nedeni_data()
    {
        QTest::addColumn<QString>("ad");
        QTest::addColumn<QString>("metin");
        QTest::newRow("klasör") << u"klasor.epub"_s << KitapMetinleri::BICIM_DESTEKLENMIYOR;
        QTest::newRow("boş") << u"bos.txt"_s << KitapMetinleri::DOSYA_OKUNAMADI;
        QTest::newRow("yok") << u"yok.txt"_s << KitapMetinleri::DOSYA_OKUNAMADI;
    }
    void yuklenemeyecek_dosyanin_nedeni()
    {
        QFETCH(QString, ad);
        QFETCH(QString, metin);
        QTemporaryDir d;
        QVERIFY(QDir(d.path()).mkdir(u"klasor.epub"_s));
        QVERIFY(yaz(d.filePath(u"bos.txt"_s), QByteArray()));
        SahteKitapSunucusu s;
        try {
            kitapYukle(s, d.filePath(ad), ad, sessiz());
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, metin);
        }
        QCOMPARE(s.cagriSayisi, 0);
    }

    // 200 MiB sınırı biçimden bağımsız (Markdown da TXT gibi, MD2/M7).
    void buyuk_dosya_sunucuya_gitmeden_reddedilir_data()
    {
        QTest::addColumn<QString>("ad");
        QTest::newRow("buyuk.epub") << u"buyuk.epub"_s;
        QTest::newRow("buyuk.md") << u"buyuk.md"_s;
    }
    void buyuk_dosya_sunucuya_gitmeden_reddedilir()
    {
        QFETCH(QString, ad);
        QTemporaryDir d;
        const QString buyuk = d.filePath(ad);
        {
            QFile f(buyuk);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QVERIFY(f.resize(200 * MIB + 1));
        }
        SahteKitapSunucusu s;
        try {
            kitapYukle(s, buyuk, ad, sessiz());
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::DOSYA_COK_BUYUK);
        }
        QCOMPARE(s.cagriSayisi, 0);

        const QString pdf = d.filePath(u"kitap.pdf"_s);
        QVERIFY(yaz(pdf, rastgele(100)));
        try {
            kitapYukle(s, pdf, u"kitap.pdf"_s, sessiz());
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::PDF_YALNIZ_SAHIP);   // S37
        }
        QCOMPARE(s.cagriSayisi, 0);
    }

    // S37: PDF'i yalnız sunucu sahibi ekler. Uzantısı .pdf olan da, başka biçim adıyla gelen (ilk baytları "%PDF-") da
    // sunucuya gitmeden reddedilir; imza boyuttan önce bakılır (büyük PDF "çok büyük" değil PDF reddi alır). Bilinmeyen
    // biçim eskisi gibi.
    void pdf_sunucuya_gitmez_data()
    {
        QTest::addColumn<QString>("ad");
        QTest::addColumn<QByteArray>("icerik");
        QTest::addColumn<qint64>("boyut");
        QTest::addColumn<QString>("metin");
        QTest::newRow("a.pdf") << u"a.pdf"_s << QByteArray("rastgele") << qint64(0) << KitapMetinleri::PDF_YALNIZ_SAHIP;
        QTest::newRow("A.PDF") << u"A.PDF"_s << QByteArray("x") << qint64(0) << KitapMetinleri::PDF_YALNIZ_SAHIP;
        QTest::newRow("%PDF- içerikli b.epub") << u"b.epub"_s << QByteArray("%PDF-1.7\n...") << qint64(0)
                                              << KitapMetinleri::PDF_YALNIZ_SAHIP;
        QTest::newRow("%PDF- içerikli c.txt") << u"c.txt"_s << QByteArray("%PDF-") << qint64(0)
                                             << KitapMetinleri::PDF_YALNIZ_SAHIP;
        QTest::newRow("%PDF- içerikli d.md") << u"d.md"_s << QByteArray("%PDF-1.5") << qint64(0)
                                            << KitapMetinleri::PDF_YALNIZ_SAHIP;
        QTest::newRow("büyük %PDF-") << u"buyuk.epub"_s << QByteArray("%PDF-1.4") << 200 * MIB + 1
                                     << KitapMetinleri::PDF_YALNIZ_SAHIP;
        QTest::newRow(".mobi") << u"d.mobi"_s << QByteArray("%PDF-") << qint64(0)
                               << KitapMetinleri::BICIM_DESTEKLENMIYOR;
    }
    void pdf_sunucuya_gitmez()
    {
        QFETCH(QString, ad);
        QFETCH(QByteArray, icerik);
        QFETCH(qint64, boyut);
        QFETCH(QString, metin);
        QTemporaryDir d;
        const QString yol = d.filePath(ad);
        QVERIFY(yaz(yol, icerik));
        if (boyut > 0) {
            QFile f(yol);
            QVERIFY(f.open(QIODevice::ReadWrite) && f.resize(boyut));
        }
        SahteKitapSunucusu s;
        try {
            kitapYukle(s, yol, ad, sessiz());
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, metin);
        }
        QCOMPARE(s.cagriSayisi, 0);
        // "%PDF" ile başlayan ama imzası tamamlanmamış metin PDF değildir.
        if (ad == u"c.txt") {
            QVERIFY(yaz(yol, "%PDF dosyası üzerine notlar"));
            kitapDosyasiniDenetle(yol);
        }
    }

    // MD10: sunucuya giden biçim uzantıdan, büyük/küçük harf duyarsız; .md ve .markdown → "md". Başka her şey (pdf dahil)
    // boş: kitapDosyasiniDenetle onu reddeder.
    void kitap_bicimi_data()
    {
        QTest::addColumn<QString>("ad");
        QTest::addColumn<QString>("bicim");
        QTest::newRow("a.md") << u"a.md"_s << u"md"_s;
        QTest::newRow("B.MD") << u"B.MD"_s << u"md"_s;
        QTest::newRow("c.markdown") << u"c.markdown"_s << u"md"_s;
        QTest::newRow("D.MarkDown") << u"D.MarkDown"_s << u"md"_s;
        QTest::newRow("e.epub") << u"e.epub"_s << u"epub"_s;
        QTest::newRow("F.TXT") << u"F.TXT"_s << u"txt"_s;
        QTest::newRow("g.md.txt") << u"g.md.txt"_s << u"txt"_s;
        QTest::newRow("h.mdx") << u"h.mdx"_s << QString();
        QTest::newRow("i.mkd") << u"i.mkd"_s << QString();
        QTest::newRow(".md (yalnız uzantı)") << u".md"_s << u"md"_s;
        QTest::newRow("j.pdf") << u"j.pdf"_s << QString();
        QTest::newRow("k (uzantısız)") << u"k"_s << QString();
        // MD6: Markdown paketi (TextBundle'ın tek dosyalık biçimi) ve adı .zip olanı sunucuya "textpack" gider.
        QTest::newRow("a.textpack") << u"a.textpack"_s << u"textpack"_s;
        QTest::newRow("B.TEXTPACK") << u"B.TEXTPACK"_s << u"textpack"_s;
        QTest::newRow("c.zip") << u"c.zip"_s << u"textpack"_s;
        QTest::newRow("d.ZIP") << u"d.ZIP"_s << u"textpack"_s;
        QTest::newRow("e.tar") << u"e.tar"_s << QString();
    }
    void kitap_bicimi()
    {
        QFETCH(QString, ad);
        QFETCH(QString, bicim);
        QCOMPARE(kitapBicimi(ad), bicim);
        QCOMPARE(kitapBicimi(u"/ev/kişi/Belgeler.d/"_s + ad), bicim);   // klasör adındaki nokta sayılmaz
    }

    // Markdown dosyası yerel denetimden geçer ve sunucuya `bicim: "md"` ile, görünen adı olduğu gibi gider; .mdx gitmez.
    void md_bicimi_kabul_data()
    {
        QTest::addColumn<QString>("ad");
        QTest::addColumn<QString>("bicim");   // boş: BICIM_DESTEKLENMIYOR
        QTest::newRow("yazi.md") << u"yazi.md"_s << u"md"_s;
        QTest::newRow("YAZI.MD") << u"YAZI.MD"_s << u"md"_s;
        QTest::newRow("yazi.markdown") << u"yazi.markdown"_s << u"md"_s;
        QTest::newRow("Kitap.EPUB") << u"Kitap.EPUB"_s << u"epub"_s;
        QTest::newRow("not.TXT") << u"not.TXT"_s << u"txt"_s;
        QTest::newRow("yazi.mdx") << u"yazi.mdx"_s << QString();
    }
    void md_bicimi_kabul()
    {
        QFETCH(QString, ad);
        QFETCH(QString, bicim);
        struct BicimKaydeden : SahteKitapSunucusu {
            QStringList adlar, bicimler;
            YuklemeBaslangici yuklemeBaslat(QString sha, qint64 boyut, QString a, QString b) override
            {
                adlar << a;
                bicimler << b;
                return SahteKitapSunucusu::yuklemeBaslat(sha, boyut, a, b);
            }
        } s;
        QTemporaryDir d;
        const QString yol = d.filePath(ad);
        QVERIFY(yaz(yol, "# Başlık\n\nBir paragraf, *eğik* ve **kalın**.\n\n[^1]: Dipnot.\n"));
        if (bicim.isEmpty()) {
            try {
                kitapYukle(s, yol, ad, sessiz());
                QFAIL("KitapHatasi bekleniyordu");
            } catch (const KitapHatasi& h) {
                QCOMPARE(h.kullaniciMetni, KitapMetinleri::BICIM_DESTEKLENMIYOR);
            }
            QCOMPARE(s.cagriSayisi, 0);
            return;
        }
        kitapDosyasiniDenetle(yol);
        const QString gorunen = u"Görünen "_s + ad;
        QVERIFY(!kitapYukle(s, yol, gorunen, sessiz()).isEmpty());
        QCOMPARE(s.bicimler, QStringList{bicim});
        QCOMPARE(s.adlar, QStringList{gorunen});
    }

    // MD6: ZIP imzalı Markdown paketi (.textpack ya da .zip) sunucuya `bicim: "textpack"` ve görünen adıyla gider.
    // İmzasız paket okunamaz sayılır; ilk girdisi EPUB'un `mimetype`'ı olan .zip (adı değiştirilmiş EPUB) desteklenmez.
    // İkisi de sunucuya gitmez.
    void textpack_kabul_data()
    {
        QTest::addColumn<QString>("ad");
        QTest::addColumn<QByteArray>("icerik");
        QTest::addColumn<QString>("metin");   // boş: yüklenir
        const QByteArray paket = zipBasi("text.md", "# Başlık\n\nBir paragraf.\n");
        QTest::newRow("yazi.textpack") << u"yazi.textpack"_s << paket << QString();
        QTest::newRow("yazi.zip") << u"yazi.zip"_s << paket << QString();
        QTest::newRow("YAZI.TEXTPACK") << u"YAZI.TEXTPACK"_s << paket << QString();
        QTest::newRow("imzasız .textpack") << u"duz.textpack"_s << QByteArray("# Başlık\n\nZIP değil.\n")
                                            << KitapMetinleri::DOSYA_OKUNAMADI;
        QTest::newRow("yarım imza") << u"yarim.zip"_s << QByteArray("PK\x03", 3) << KitapMetinleri::DOSYA_OKUNAMADI;
        QTest::newRow("EPUB adı .zip") << u"kitap.zip"_s << zipBasi("mimetype", "application/epub+zip")
                                       << KitapMetinleri::BICIM_DESTEKLENMIYOR;
        QTest::newRow("EPUB adı .textpack") << u"kitap.textpack"_s << zipBasi("mimetype", "application/epub+zip")
                                            << KitapMetinleri::BICIM_DESTEKLENMIYOR;
        // Android `kitapIcerigiUygunMu` ile aynı kural: `mimetype` içeriğinin ilk 64 baytında, harf duyarsız arama.
        QTest::newRow("EPUB türü baştaki boşlukla") << u"bosluk.zip"_s << zipBasi("mimetype", " application/epub+zip\n")
                                                   << KitapMetinleri::BICIM_DESTEKLENMIYOR;
        QTest::newRow("EPUB türü BOM'lu") << u"bom.zip"_s << zipBasi("mimetype", "\xEF\xBB\xBF" "application/epub+zip")
                                         << KitapMetinleri::BICIM_DESTEKLENMIYOR;
        QTest::newRow("EPUB türü büyük harfle") << u"buyuk.zip"_s << zipBasi("mimetype", "APPLICATION/EPUB+ZIP")
                                               << KitapMetinleri::BICIM_DESTEKLENMIYOR;
        QTest::newRow("ODF (kararı sunucu verir)") << u"belge.zip"_s
                                                  << zipBasi("mimetype", "application/vnd.oasis.opendocument.text")
                                                  << QString();
        QTest::newRow("PDF adı .zip") << u"belge.zip"_s << QByteArray("%PDF-1.7\n") << KitapMetinleri::PDF_YALNIZ_SAHIP;
    }
    void textpack_kabul()
    {
        QFETCH(QString, ad);
        QFETCH(QByteArray, icerik);
        QFETCH(QString, metin);
        struct BicimKaydeden : SahteKitapSunucusu {
            QStringList adlar, bicimler;
            YuklemeBaslangici yuklemeBaslat(QString sha, qint64 boyut, QString a, QString b) override
            {
                adlar << a;
                bicimler << b;
                return SahteKitapSunucusu::yuklemeBaslat(sha, boyut, a, b);
            }
        } s;
        QTemporaryDir d;
        const QString yol = d.filePath(ad);
        QVERIFY(yaz(yol, icerik));
        if (!metin.isEmpty()) {
            try {
                kitapYukle(s, yol, ad, sessiz());
                QFAIL("KitapHatasi bekleniyordu");
            } catch (const KitapHatasi& h) {
                QCOMPARE(h.kullaniciMetni, metin);
            }
            QCOMPARE(s.cagriSayisi, 0);
            return;
        }
        kitapDosyasiniDenetle(yol);
        QVERIFY(!kitapYukle(s, yol, ad, sessiz()).isEmpty());
        QCOMPARE(s.bicimler, QStringList{u"textpack"_s});
        QCOMPARE(s.adlar, QStringList{ad});
    }

    // Kartın biçim rozeti (M10): md → "MD"; Markdown paketi de "MD" (MD6); öbürleri eskisi gibi, bilinmeyen EPUB sayılır.
    void bicim_rozeti_md()
    {
        QCOMPARE(bicimRozeti(u"md"_s), u"MD"_s);
        QCOMPARE(bicimRozeti(u"MD"_s), u"MD"_s);
        QCOMPARE(bicimRozeti(u"textpack"_s), u"MD"_s);
        QCOMPARE(bicimRozeti(u"TEXTPACK"_s), u"MD"_s);
        QCOMPARE(bicimRozeti(u"epub"_s), u"EPUB"_s);
        QCOMPARE(bicimRozeti(u"txt"_s), u"TXT"_s);
        QCOMPARE(bicimRozeti(u"TXT"_s), u"TXT"_s);
        QCOMPARE(bicimRozeti(u"pdf"_s), u"PDF"_s);
        QCOMPARE(bicimRozeti(QString()), u"EPUB"_s);
    }

    // MD4/MD7: yapay zekâ yönergesi ve açıklama satırı harfi harfine (tasarım eki §4); biçim listesi geçen metinler MD3.
    void md_yonergesi_aynen()
    {
        QCOMPARE(KitapMetinleri::MD_YONERGESI,
                 u"Bu sayfadaki ana yazıyı Markdown olarak ver. Hiçbir kelimeyi değiştirme, kısaltma, özetleme, düzeltme "
                 "yapma; kelimesi kelimesine aktar. Menü, reklam, yorum ve sayfa altı yazılarını alma. Başlıkları # ile, "
                 "dipnotları [^1] ile göster. Resimleri ve grafikleri yerinde ![açıklama](adres) biçiminde bırak."_s);
        QCOMPARE(KitapMetinleri::MD_ACIKLAMA,
                 u"Bir web yazısını eklemek için yapay zekâya şunu yaz, çıkan metni .md dosyası olarak kaydet"_s);
        QCOMPARE(KitapMetinleri::DOSYA_SEC, u"Dosya seç…"_s);
        QCOMPARE(KitapMetinleri::WEB_YAZISI_BASLIK, u"Web yazısı ekle"_s);
        QCOMPARE(KitapMetinleri::KOPYALA, u"Kopyala"_s);
        QCOMPARE(KitapMetinleri::KOPYALANDI, u"Kopyalandı"_s);
        QCOMPARE(KitapMetinleri::YONERGE_KOPYALANDI, u"Yönerge kopyalandı; yapay zekâya yapıştırabilirsin."_s);
        QCOMPARE(KitapMetinleri::YONERGEYI_KOPYALA, u"Yapay zekâ yönergesini kopyala"_s);
        QCOMPARE(KitapMetinleri::KAPAT, u"Kapat"_s);
        QCOMPARE(KitapMetinleri::PDF_YALNIZ_SAHIP,
                 u"PDF eklenemiyor. EPUB, metin ve Markdown dosyası ekleyebilir ya da bir web adresinden alabilirsin."_s);
        // PDF eklemenin yolu kalmadı: silinen PDF kitabı yalnız Gruptan rafından geri gelir (telefon aynı metni sınar).
        QCOMPARE(KitapMetinleri::SIL_PDF_METNI,
                 u"Bu kitap bütün cihazlarından kalksın mı? Notların ve vurguların silinmez. PDF artık eklenemediği için, "
                 "kitap Gruptan rafında değilse onu yeniden ekleyemezsin."_s);
    }

    // §10'un yeni adlarından var olan sabitle aynı metni taşıyanlar o sabitin eşidir (tek kaynak): aynı nesne.
    void metin_esleri_tek_kaynak()
    {
        QCOMPARE(&KitapMetinleri::BASLIK_ETIKETI, &KitapMetinleri::BASLIK_ALANI);
        QCOMPARE(&KitapMetinleri::YAZAR_ETIKETI, &KitapMetinleri::YAZAR_ALANI);
        QCOMPARE(&KitapMetinleri::TUR_RESIM, &KitapMetinleri::RESIM);
        // QML'e giden liste eşleri de adıyla taşır.
        QMap<QString, QString> hepsi;
        for (const auto& [ad, metin] : KitapMetinleri::tumu())
            hepsi.insert(ad, metin);
        QCOMPARE(hepsi.value(u"BASLIK_ETIKETI"_s), u"Başlık"_s);
        QCOMPARE(hepsi.value(u"TUR_RESIM"_s), u"Resim"_s);
    }

    // Bağlantıdan ekle (MD8/MD9) ve Markdown paketi (MD6): tasarım eki §10'un güncellenen ve yeni bütün metinleri harfi
    // harfine. Android KitapMetinleriTest `baglanti_metinleri_aynen` aynı listeyi sınar.
    void baglanti_metinleri_aynen()
    {
        namespace M = KitapMetinleri;
        const QList<QPair<QString, QString>> beklenen = {
            // Güncellenen (biçim listesi geçen her yer)
            {M::EKLENEBILEN_BICIMLER, u"EPUB, düz metin (.txt), Markdown (.md) ya da Markdown paketi (.textpack, .zip)"_s},
            {M::BICIM_DESTEKLENMIYOR,
             u"Yalnız EPUB, düz metin (.txt), Markdown (.md) ve Markdown paketi (.textpack, .zip) eklenebilir."_s},
            {M::PDF_YALNIZ_SAHIP,
             u"PDF eklenemiyor. EPUB, metin ve Markdown dosyası ekleyebilir ya da bir web adresinden alabilirsin."_s},
            {M::KITAPLARIM_BOS,
             u"“Kitap ekle” ile kendi EPUB, düz metin ve Markdown dosyalarını ya da bir web yazısının adresini "
             "ekleyebilirsin."_s},
            // Giriş ve aşamalar
            {M::BAGLANTIDAN_EKLE, u"Bağlantıdan ekle"_s},
            {M::ADRES_ETIKETI, u"Web yazısının adresi"_s},
            {M::ADRES_YER_TUTUCU, u"https://…"_s},
            {M::AL, u"Al"_s},
            {M::OKURA_EKLE, u"Okur'a ekle"_s},
            {M::SAYFA_INDIRILIYOR, u"Sayfa indiriliyor…"_s},
            {M::YAZI_AYIKLANIYOR, u"Yazı ayıklanıyor…"_s},
            {M::RESIMLER_INDIRILIYOR, u"Resimler indiriliyor (%1)…"_s},
            {M::EKLENIYOR_BILDIRIMI, u"Yazı kitaplığına ekleniyor."_s},
            // Panel
            {M::DUZENLEME_BASLIK, u"Eklemeden önce gözden geçir"_s},
            {M::BASLIK_ETIKETI, u"Başlık"_s},
            {M::YAZAR_ETIKETI, u"Yazar"_s},
            {M::ADSIZ_YAZI, u"Adsız yazı"_s},
            {M::OKUMA_SURESI, u"~%1 dk okuma"_s},
            {M::RESIM_SAYISI, u"%1 resim"_s},
            {M::PARCAYI_DUZENLE, u"Düzenle"_s},
            {M::PARCAYI_CIKAR, u"Çıkar"_s},
            {M::CIKARILDI, u"Çıkarıldı"_s},
            {M::GERI_AL, u"Geri al"_s},
            {M::GUNCELLENIYOR, u"Güncelleniyor…"_s},
            {M::ONIZLEME_GUNCELLENEMEDI,
             u"Önizleme güncellenemedi. Ekle'ye basınca yeniden denenir; olmazsa bu parçayı çıkarabilirsin."_s},
            {M::ONIZLEME_GUNCELLENDI,
             u"Önizleme güncellendi; vurgulanan parçaya bir bak, sonra Ekle'ye yeniden bas."_s},
            {M::PARCA_GUNCELLENDI, u"Güncellendi, bir bak"_s},
            {M::RESIM_ALINAMADI, u"Resim alınamadı"_s},
            {M::RESIMLER_ALINAMADI, u"%1 resim alınamadı; yerlerinde açıklamaları kalacak."_s},
            {M::EKLE, u"Ekle"_s},
            {M::DEGISIKLIKLER_ATILSIN_MI, u"Yaptığın değişiklikler atılsın mı?"_s},
            {M::AT, u"At"_s},
            {M::DUZENLEMEYE_DON, u"Düzenlemeye dön"_s},
            {M::TUR_PARAGRAF, u"Paragraf"_s},
            {M::TUR_BASLIK, u"Başlık, düzey %1"_s},
            {M::TUR_LISTE, u"Liste, %1 madde"_s},
            {M::TUR_TABLO, u"Tablo, %1 sütun, %2 satır"_s},
            {M::TUR_RESIM, u"Resim"_s},
            {M::TUR_ALINTI, u"Alıntı"_s},
            // Hatalar
            {M::ADRES_GECERSIZ, u"Bu bir web adresi değil. https:// ile başlayan bir adres yapıştır."_s},
            {M::ADRES_HTTPS_DEGIL, u"Yalnız güvenli (https://) adresler açılabilir."_s},
            {M::ADRES_YEREL, u"Bu adres yerel ağa ya da bu cihaza gidiyor; Okur onu açmaz."_s},
            {M::SAYFA_ULASILAMADI, u"Sayfaya ulaşılamadı. Bağlantını ve adresi denetle."_s},
            {M::SAYFA_ZAMAN_ASIMI, u"Sayfa zamanında yanıt vermedi; biraz sonra yeniden dene."_s},
            {M::SAYFA_BULUNAMADI, u"Bu adreste bir sayfa yok."_s},
            {M::SAYFA_HTTP_HATASI, u"Sayfa açılmadı; site bir hata döndürdü (%1)."_s},
            {M::SAYFA_GIRIS_GEREKLI,
             u"Bu sayfa giriş istiyor ya da Okur'a kapalı. Yazıyı .md olarak kaydedip Dosya seç… ile ekleyebilirsin."_s},
            {M::YONLENDIRME_COK, u"Sayfa çok fazla yönlendirme yaptı; açılamadı."_s},
            {M::SAYFA_COK_BUYUK, u"Sayfa çok büyük (5 MB üstü); açılamadı."_s},
            {M::SAYFA_HTML_DEGIL, u"Bu adres bir web sayfası değil. Dosyaysa indirip Dosya seç… ile ekle."_s},
            {M::SERTIFIKA_HATASI, u"Sitenin güvenlik sertifikası doğrulanamadı; sayfa açılmadı."_s},
            {M::ONIZLEME_BOS,
             u"Bu sayfada okunacak bir yazı bulunamadı. Sayfa yazısını betikle yüklüyor olabilir; yazıyı .md olarak "
             "kaydedip Dosya seç… ile ekleyebilirsin."_s},
            {M::YAZI_COK_UZUN, u"Bu yazı tek seferde eklenemeyecek kadar uzun; bazı parçaları çıkar."_s},
            {M::ONIZLEME_HAZIRLANAMADI, u"Yazı hazırlanamadı; biraz sonra yeniden dene."_s},
            {M::ONIZLEME_YOGUN, u"Şu an çok istek var; biraz sonra yeniden dene."_s},
            {M::ONIZLEME_DESTEKLENMIYOR, u"Sunucu bu özelliği henüz desteklemiyor; sunucu güncellenince açılır."_s},
            {M::PAYLASILAN_ADRES_YOK, u"Paylaşılan metinde bir web adresi yok."_s},
        };
        QCOMPARE(beklenen.size(), 57);
        for (const auto& [metin, beklenenMetin] : beklenen)
            QCOMPARE(metin, beklenenMetin);
        // Yer tutucular masaüstünde QString::arg ile dolar.
        QCOMPARE(M::RESIMLER_INDIRILIYOR.arg(u"3/7"_s), u"Resimler indiriliyor (3/7)…"_s);
        QCOMPARE(M::TUR_TABLO.arg(3).arg(5), u"Tablo, 3 sütun, 5 satır"_s);
        QCOMPARE(M::SAYFA_HTTP_HATASI.arg(500), u"Sayfa açılmadı; site bir hata döndürdü (500)."_s);
    }

    void paket_indirme_dogrular_ve_atomik()
    {
        QTemporaryDir kok;
        SahteKitapSunucusu s = paketSunucusu();
        const QString ozet = ozetOku(epubKimligi);
        QVERIFY(!ozet.isEmpty());
        paketIndir(s, kok.path(), epubKimligi, ozet, sessiz());
        QVERIFY(QFile::exists(kok.path() + u'/' + epubKimligi + u"/book.json"_s));
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), ozet);
        QVERIFY(!QDir(kok.path() + u"/.indirme/"_s + epubKimligi).exists());

        // Bozuk dosya: KitapHatasi, paket klasörü hiç oluşmaz.
        QTemporaryDir kok2;
        SahteKitapSunucusu b = paketSunucusu();
        b.bozukYol = u"chunks/1-3.json"_s;
        QVERIFY_EXCEPTION_THROWN(paketIndir(b, kok2.path(), epubKimligi, ozet, sessiz()), KitapHatasi);
        QVERIFY(!QDir(kok2.path() + u'/' + epubKimligi).exists());
        QVERIFY(!QFile::exists(kok2.path() + u"/.indirme/"_s + epubKimligi + u"/chunks/1-3.json"_s));
    }

    void paket_ozeti_beklenenden_farkliysa_reddedilir()
    {
        QTemporaryDir kok;
        SahteKitapSunucusu s = paketSunucusu();
        try {
            paketIndir(s, kok.path(), epubKimligi, QString(64, u'0'), sessiz());
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            // m7: sunucudaki paket kayıttan önde olabilir (büyüyen paket); kalıcı hata değil, ayrı kodla.
            QCOMPARE(h.kod, PAKET_OZETI_DEGISTI);
        }
        QVERIFY(!QDir(kok.path() + u'/' + epubKimligi).exists());
        QCOMPARE(s.istenenDosyalar.size(), 0);   // dosya istenmeden reddedilir
    }

    // Büyüyen paket (v3): kurulu "kismi"nin SHA'sı tutan dosyaları ağa çıkmadan oradan alınır, yalnız yeni bölümler ve
    // book.json iner; kurulu kopya yerine geçene dek dokunulmaz.
    void buyuyen_paket_yalniz_yeniyi_indirir()
    {
        QTemporaryDir kok;
        SahteKitapSunucusu s;
        s.fiksturKlasoru = pdfFiksturu(u"kismi"_s);
        s.paketKimligi = pdfKimligi;
        const QString kismi = ozetOku(pdfKimligi, s.fiksturKlasoru);
        QVERIFY(!kismi.isEmpty());
        QCOMPARE(paketIndir(s, kok.path(), pdfKimligi, kismi, sessiz()), kismi);
        QCOMPARE(yerelPaketOzeti(kok.path(), pdfKimligi), kismi);

        s.fiksturKlasoru = pdfFiksturu(u"tam"_s);
        const QString tam = ozetOku(pdfKimligi, s.fiksturKlasoru);
        QVERIFY(!tam.isEmpty() && tam != kismi);
        s.istenenDosyalar.clear();
        qint64 sonBitti = 0, sonToplam = 0;
        const QString kurulan = paketIndir(s, kok.path(), pdfKimligi, tam, [&](qint64 b, qint64 t) {
            sonBitti = b;
            sonToplam = t;
            return true;
        });
        QCOMPARE(kurulan, tam);
        QCOMPARE(yerelPaketOzeti(kok.path(), pdfKimligi), tam);
        QVERIFY(!s.istenenDosyalar.contains(u"chunks/1-1.json"_s));
        QVERIFY(!s.istenenDosyalar.contains(u"chunks/3-3.json"_s));
        QVERIFY(!s.istenenDosyalar.contains(u"cover.webp"_s));
        const QSet<QString> istenen(s.istenenDosyalar.cbegin(), s.istenenDosyalar.cend());
        QCOMPARE(istenen, (QSet<QString>{u"book.json"_s, u"chunks/2-2.json"_s, u"chunks/4-4.json"_s}));
        QCOMPARE(sonBitti, sonToplam);   // kopyalanan dosyalar da ilerlemeye sayılır
        QVERIFY(!QDir(kok.path() + u"/.indirme"_s).exists());
    }

    // Paket indirilirken büyüdü: ilk manifest "kismi" ama gelen book.json "tam"ın; manifest bir kez yeniden istenir,
    // yeni manifestle biter (dönüş yeni özettir), .indirme temiz kalır.
    void paket_indirilirken_buyurse()
    {
        struct Buyuyen : SahteKitapSunucusu {
            int paketIstekleri = 0;
            PaketManifesti paket(QString k) override
            {
                const QString onceki = fiksturKlasoru;
                fiksturKlasoru = pdfFiksturu(++paketIstekleri == 1 ? u"kismi"_s : u"tam"_s);
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                fiksturKlasoru = onceki;
                return p;
            }
        } s;
        s.fiksturKlasoru = pdfFiksturu(u"tam"_s);   // dosyalar her zaman yeni yayımdan
        s.paketKimligi = pdfKimligi;
        QTemporaryDir kok;
        const QString kismi = ozetOku(pdfKimligi, pdfFiksturu(u"kismi"_s));
        const QString tam = ozetOku(pdfKimligi, pdfFiksturu(u"tam"_s));
        QCOMPARE(paketIndir(s, kok.path(), pdfKimligi, kismi, sessiz()), tam);
        QCOMPARE(s.paketIstekleri, 2);
        QCOMPARE(yerelPaketOzeti(kok.path(), pdfKimligi), tam);
        QVERIFY(!QDir(kok.path() + u"/.indirme"_s).exists());

        // Manifest yeniden sorulsa da aynı paket gelirse (dosya gerçekten bozuk) KitapHatasi, paket kurulmaz.
        QTemporaryDir kok2;
        SahteKitapSunucusu b;
        b.fiksturKlasoru = pdfFiksturu(u"tam"_s);
        b.paketKimligi = pdfKimligi;
        b.bozukYol = u"book.json"_s;
        QVERIFY_EXCEPTION_THROWN(paketIndir(b, kok2.path(), pdfKimligi, tam, sessiz()), KitapHatasi);
        QVERIFY(!QDir(kok2.path() + u'/' + pdfKimligi).exists());

        // İkinci uyuşmazlık (yeni manifestte de tutmuyor): KitapHatasi; manifest en çok iki kez sorulur.
        struct HepBuyuyen : Buyuyen {
            QByteArray dosyaParcasi(QString k, QString yol, qint64 ofset) override
            {
                QByteArray v = Buyuyen::dosyaParcasi(k, yol, ofset);
                if (yol == u"book.json" && ofset == 0 && !v.isEmpty())
                    v[0] = char(v[0] ^ 0x55);
                return v;
            }
        } h;
        h.fiksturKlasoru = pdfFiksturu(u"tam"_s);
        h.paketKimligi = pdfKimligi;
        QTemporaryDir kok3;
        QVERIFY_EXCEPTION_THROWN(paketIndir(h, kok3.path(), pdfKimligi, kismi, sessiz()), KitapHatasi);
        QCOMPARE(h.paketIstekleri, 2);
        QVERIFY(!QDir(kok3.path() + u'/' + pdfKimligi).exists());
    }

    // Büyüme kuralı: eskide hazır bölümlerin metin özeti yenide aynıysa büyümedir; yalnız iki meta da bolumDurumu
    // taşıyorsa (v3 büyüyen paket).
    void buyume_kurali()
    {
        const auto meta = [](const QJsonArray& ozetler, bool buyuyen = true) {
            QJsonObject m{{u"metinOzetleri"_s, ozetler}};
            if (buyuyen) {
                QJsonArray durum;
                for (const QJsonValue& o : ozetler)
                    durum.append(o.isString() ? u"hazir"_s : u"bekliyor"_s);
                m.insert(u"bolumDurumu"_s, durum);
            }
            return m;
        };
        const QJsonValue yok = QJsonValue::Null;
        QVERIFY(paketBuyudu(meta({u"a"_s, yok, u"c"_s, yok}), meta({u"a"_s, u"b"_s, u"c"_s, u"d"_s})));
        QVERIFY(paketBuyudu(meta({u"a"_s, yok}), meta({u"a"_s, yok})));             // aynı
        QVERIFY(paketBuyudu(meta({u"a"_s, yok}), meta({u"a"_s, u"b"_s, u"e"_s})));   // bölüm eklendi
        QVERIFY(!paketBuyudu(meta({u"a"_s, u"b"_s}), meta({u"a"_s, u"x"_s})));      // hazır bölüm değişti
        QVERIFY(!paketBuyudu(meta({u"a"_s, u"b"_s}), meta({u"a"_s, yok})));         // hazır bölüm geri gitti
        QVERIFY(!paketBuyudu(meta({u"a"_s, u"b"_s}), meta({u"a"_s})));              // bölüm azaldı
        QVERIFY(!paketBuyudu(meta({u"a"_s}, false), meta({u"a"_s}, false)));        // EPUB/TXT
        QVERIFY(!paketBuyudu(meta({u"a"_s}), meta({u"a"_s}, false)));
        QVERIFY(!paketBuyudu(QJsonObject{{u"bolumDurumu"_s, QJsonArray{}}}, meta({u"a"_s})));   // özetsiz eski

        // Ortak fikstür: kismi → tam büyümedir, tersi değildir.
        const auto fiksturMetasi = [](const QString& surum) {
            QFile f(pdfFiksturu(surum) + u'/' + pdfKimligi + u"/book.json"_s);
            return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(u"meta").toObject()
                                               : QJsonObject();
        };
        QVERIFY(!fiksturMetasi(u"tam"_s).isEmpty());
        QVERIFY(paketBuyudu(fiksturMetasi(u"kismi"_s), fiksturMetasi(u"tam"_s)));
        QVERIFY(!paketBuyudu(fiksturMetasi(u"tam"_s), fiksturMetasi(u"kismi"_s)));
        QCOMPARE(kuruluPaketMetasi(pdfFiksturu(u"tam"_s), pdfKimligi), fiksturMetasi(u"tam"_s));
        QVERIFY(kuruluPaketMetasi(pdfFiksturu(u"tam"_s), u"u-yok"_s).isEmpty());
    }

    // Biçim sürümü indirmeden ÖNCE denetlenir (T11 m5; Android `enBuyukBicim`): manifest bu sürümün okuyamayacağı biçimi
    // bildiriyorsa hiçbir dosya istenmeden YENI_BICIM_GEREKLI, yerel dizin değişmez (inip silinme döngüsü yok). İndirilirken
    // büyüyen paketin yeni manifesti yeni biçim bildirirse de aynı. Biçim 3 (PDF) iner.
    void bicim_4_indirilmez()
    {
        struct Bicimli : SahteKitapSunucusu {
            int bicim = 4;
            PaketManifesti paket(QString k) override
            {
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                p.bicimSurumu = bicim;
                return p;
            }
        } s;
        s.fiksturKlasoru = pdfFiksturu(u"kismi"_s);
        s.paketKimligi = pdfKimligi;
        const QString kismi = ozetOku(pdfKimligi, s.fiksturKlasoru);
        QTemporaryDir kok;
        try {
            paketIndir(s, kok.path(), pdfKimligi, kismi, sessiz(), {}, DESTEKLENEN_BICIM_SURUMU);
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kod, YENI_BICIM_GEREKLI);
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::GUNCELLE);
        }
        QCOMPARE(s.istenenDosyalar.size(), 0);
        QCOMPARE(QDir(kok.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList());

        s.bicim = 3;
        QCOMPARE(paketIndir(s, kok.path(), pdfKimligi, kismi, sessiz(), {}, DESTEKLENEN_BICIM_SURUMU), kismi);
        QCOMPARE(yerelPaketOzeti(kok.path(), pdfKimligi), kismi);
        // Sınır verilmezse (varsayılan) biçim denetlenmez.
        s.bicim = 4;
        QTemporaryDir kok3;
        QCOMPARE(paketIndir(s, kok3.path(), pdfKimligi, kismi, sessiz()), kismi);

        struct Buyuyen : SahteKitapSunucusu {
            int paketIstekleri = 0;
            PaketManifesti paket(QString k) override
            {
                const QString onceki = fiksturKlasoru;
                fiksturKlasoru = pdfFiksturu(++paketIstekleri == 1 ? u"kismi"_s : u"tam"_s);
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                fiksturKlasoru = onceki;
                p.bicimSurumu = paketIstekleri == 1 ? 3 : 4;
                return p;
            }
        } b;
        b.fiksturKlasoru = pdfFiksturu(u"tam"_s);   // dosyalar yeni yayımdan: book.json ilk manifestle tutmaz
        b.paketKimligi = pdfKimligi;
        QTemporaryDir kok2;
        QVERIFY_THROWS_EXCEPTION(KitapHatasi, paketIndir(b, kok2.path(), pdfKimligi, kismi, sessiz(), {}, 3));
        QCOMPARE(b.paketIstekleri, 2);
        QVERIFY(!QDir(kok2.path() + u'/' + pdfKimligi).exists());
        // İkinci manifestten sonra dosya istenmedi: son istek tutmayan book.json.
        QVERIFY(!b.istenenDosyalar.isEmpty() && b.istenenDosyalar.last() == u"book.json"_s);
        QVERIFY(!QDir(kok2.path() + u"/.indirme/"_s + pdfKimligi + u"/chunks"_s).exists());
    }

    void paket_yolu_disariya_cikamaz()
    {
        struct Kotu : SahteKitapSunucusu {
            PaketManifesti paket(QString k) override
            {
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                p.dosyalar[0].yol = u"../kacak.json"_s;
                return p;
            }
        } s;
        s.fiksturKlasoru = fiksturKlasoru();
        s.paketKimligi = epubKimligi;
        QTemporaryDir kok;
        QVERIFY_EXCEPTION_THROWN(paketIndir(s, kok.path(), epubKimligi, ozetOku(epubKimligi), sessiz()), KitapHatasi);
        QCOMPARE(s.istenenDosyalar.size(), 0);
    }

    void paket_indirme_iptal_sonra_surer()
    {
        QTemporaryDir kok;
        SahteKitapSunucusu s = paketSunucusu();
        const QString ozet = ozetOku(epubKimligi);
        const PaketManifesti m = s.paket(epubKimligi);
        QVERIFY(m.dosyalar.size() >= 2);
        const qint64 ilkBoyut = m.dosyalar[0].boyut;
        s.istenenDosyalar.clear();
        bool iptalEdildi = false;
        try {
            paketIndir(s, kok.path(), epubKimligi, ozet, [&](qint64 bitti, qint64) { return bitti < ilkBoyut; });
        } catch (const AktarimIptali&) {
            iptalEdildi = true;
        }
        QVERIFY(iptalEdildi);
        const QString yarim = kok.path() + u"/.indirme/"_s + epubKimligi;
        QVERIFY(QFile::exists(yarim + u'/' + m.dosyalar[0].yol));
        QVERIFY(!QDir(kok.path() + u'/' + epubKimligi).exists());

        s.istenenDosyalar.clear();
        paketIndir(s, kok.path(), epubKimligi, ozet, sessiz());
        QStringList beklenen;
        for (int i = 1; i < m.dosyalar.size(); ++i)
            beklenen << m.dosyalar[i].yol;
        QCOMPARE(s.istenenDosyalar, beklenen);
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), ozet);
    }

    // Sunucuda v2'ye yükselen kitap: cihazdaki v1 kopyanın yerine bütünüyle yeni paket geçer.
    void paket_guncellenince_eski_kopya_degisir()
    {
        QTemporaryDir kok;
        const QString hedef = kok.path() + u'/' + v2Kimligi;
        const QString eskiFikstur = fiksturKlasoru() + u'/' + epubKimligi;
        for (const QString& ad : dosyaAgaci(eskiFikstur)) {
            QVERIFY(QDir().mkpath(QFileInfo(hedef + u'/' + ad).absolutePath()));
            QVERIFY(QFile::copy(eskiFikstur + u'/' + ad, hedef + u'/' + ad));
        }
        QVERIFY(QDir().mkpath(hedef + u"/eski"_s));
        QVERIFY(yaz(hedef + u"/eski/yalniz-v1.json"_s, "{}"));
        const QString eskiOzet = yerelPaketOzeti(kok.path(), v2Kimligi);

        SahteKitapSunucusu s;
        s.fiksturKlasoru = v2FiksturKlasoru();
        s.paketKimligi = v2Kimligi;
        const QString ozet = ozetOku(v2Kimligi, v2FiksturKlasoru());
        QVERIFY(!ozet.isEmpty() && ozet != eskiOzet);

        // Yeni paket bütünüyle doğrulanana dek eskisi yerinde: kesilen ve bozuk inen indirme ona dokunmaz.
        QVERIFY_EXCEPTION_THROWN(paketIndir(s, kok.path(), v2Kimligi, ozet, [](qint64, qint64) { return false; }), AktarimIptali);
        QCOMPARE(yerelPaketOzeti(kok.path(), v2Kimligi), eskiOzet);
        s.bozukYol = u"chunks/1-3.json"_s;
        QVERIFY_EXCEPTION_THROWN(paketIndir(s, kok.path(), v2Kimligi, ozet, sessiz()), KitapHatasi);
        QCOMPARE(yerelPaketOzeti(kok.path(), v2Kimligi), eskiOzet);

        s.bozukYol.clear();
        paketIndir(s, kok.path(), v2Kimligi, ozet, sessiz());
        QCOMPARE(yerelPaketOzeti(kok.path(), v2Kimligi), ozet);
        QCOMPARE(dosyaAgaci(hedef), dosyaAgaci(v2FiksturKlasoru() + u'/' + v2Kimligi));
        QVERIFY(!QDir(hedef + u"/eski"_s).exists());
        QCOMPARE(QDir(kok.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{v2Kimligi});
    }

    // Yer değiştirme yarıda kesilmişse (çökme) kenara alınmış eski kopya sonraki çağrıda, hangi kitap için olursa olsun
    // ve sunucuya ulaşılamasa da silinir.
    void yarida_kalan_eski_kopya_supurulur()
    {
        QTemporaryDir kok;
        const QString artik = kok.path() + u"/.eski-"_s + v2Kimligi;
        QVERIFY(QDir().mkpath(artik + u"/chunks"_s));
        QVERIFY(yaz(artik + u"/chunks/1-3.json"_s, "[]"));
        // Yeni kopya yerinde (yer değiştirmenin ikinci adı da bitmişti): artık yalnız eskisi.
        QVERIFY(QDir().mkpath(kok.path() + u'/' + v2Kimligi + u"/chunks"_s));
        QVERIFY(yaz(kok.path() + u'/' + v2Kimligi + u"/chunks/1-3.json"_s, "[1]"));
        SahteKitapSunucusu s = paketSunucusu();
        s.fiksturKlasoru = kok.path() + u"/yok"_s;
        QVERIFY_EXCEPTION_THROWN(paketIndir(s, kok.path(), epubKimligi, ozetOku(epubKimligi), sessiz()), KitapHatasi);
        QVERIFY(!QFileInfo::exists(artik));
        QCOMPARE(oku(kok.path() + u'/' + v2Kimligi + u"/chunks/1-3.json"_s), QByteArray("[1]"));
    }

    // M1 (Android KitapAktarimi eşi): süreç iki ad değişikliği arasında öldüyse (<id> yok, eski paket .eski-<id>'de)
    // sonraki çağrı eski kopyayı silmez, yerine geri koyar: çevrimdışıyken de kitap açılır. Sonraki başarılı indirme
    // onu kurala göre değiştirir. Adı Kitaplarım kimliği olmayan ya da klasör olmayan artık yine silinir.
    void yer_degistirmede_cokme_eskiyi_geri_koyar()
    {
        QTemporaryDir kok;
        const QString v1Ozeti = ozetOku(epubKimligi);
        {
            SahteKitapSunucusu s = paketSunucusu();
            paketIndir(s, kok.path(), epubKimligi, v1Ozeti, sessiz());
        }
        const QString hedef = kok.path() + u'/' + epubKimligi, eski = kok.path() + u"/.eski-"_s + epubKimligi;
        QVERIFY(QDir().rename(hedef, eski));   // birinci ad değişikliğinden sonra çöktü
        QVERIFY(yaz(kok.path() + u"/.eski-dosya"_s, "x"));
        QVERIFY(QDir().mkpath(kok.path() + u"/.eski-baska/chunks"_s));
        SahteKitapSunucusu cevrimdisi = paketSunucusu();
        cevrimdisi.fiksturKlasoru = kok.path() + u"/yok"_s;
        QVERIFY_EXCEPTION_THROWN(paketIndir(cevrimdisi, kok.path(), epubKimligi, v1Ozeti, sessiz()), KitapHatasi);
        QVERIFY(!QFileInfo::exists(eski));
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), v1Ozeti);
        QVERIFY(!QFileInfo::exists(kok.path() + u"/.eski-dosya"_s));
        QVERIFY(!QFileInfo::exists(kok.path() + u"/.eski-baska"_s));
        // Başka kitabın indirmesi de geri koyar (süpürme her çağrının başında).
        QVERIFY(QDir().rename(hedef, eski));
        QVERIFY_EXCEPTION_THROWN(paketIndir(cevrimdisi, kok.path(), v2Kimligi, v1Ozeti, sessiz()), KitapHatasi);
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), v1Ozeti);
    }

    // ".eski-*" adlı sembolik bağ izlenmez: bağ kalkar, gösterdiği klasörün içi korunur (kendi adı dahil).
    void eski_kopya_adli_bag_izlenmez()
    {
        QTemporaryDir kok, disari;
        QVERIFY(yaz(disari.path() + u"/korunan.txt"_s, "x"));
        const QString bag1 = kok.path() + u"/.eski-baska"_s, bag2 = kok.path() + u"/.eski-"_s + epubKimligi;
        QVERIFY(QFile::link(disari.path(), bag1));
        QVERIFY(QFile::link(disari.path(), bag2));
        SahteKitapSunucusu s = paketSunucusu();
        paketIndir(s, kok.path(), epubKimligi, ozetOku(epubKimligi), sessiz());
        QVERIFY(QFileInfo::exists(disari.path() + u"/korunan.txt"_s));
        QVERIFY(!QFileInfo(bag1).isSymLink());
        QVERIFY(!QFileInfo(bag2).isSymLink());
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), ozetOku(epubKimligi));
    }

    // Dosya sayısı, toplam boyut ve cihazdaki boş yer (Android ile aynı sınırlar): aşan paket hiçbir dosya istenmeden
    // reddedilir.
    void paket_sinirlari()
    {
        const QString sha(64, u'a');
        QList<PaketDosyasi> cok;
        for (int i = 0; i <= PAKET_DOSYA_AZAMI; ++i)
            cok.append({u"d/%1.json"_s.arg(i), sha, 1});
        const QList<PaketDosyasi> buyuk{{u"book.json"_s, sha, PAKET_BOYUT_AZAMI + 1}};
        const QList<PaketDosyasi> tasan{{u"a.json"_s, sha, std::numeric_limits<qint64>::max()},
                                        {u"b.json"_s, sha, std::numeric_limits<qint64>::max()}};
        for (const QList<PaketDosyasi>& d : {cok, buyuk, tasan}) {
            Manifestli s(d);
            QTemporaryDir kok;
            try {
                paketIndir(s, kok.path(), epubKimligi, s.ozet, sessiz());
                QFAIL("kabul edildi");
            } catch (const KitapHatasi& h) {
                QCOMPARE(h.kod, u"paket_cok_buyuk"_s);
                QCOMPARE(h.kullaniciMetni, KitapMetinleri::SUNUCU_HATASI);
            }
            QCOMPARE(s.istenenDosyalar.size(), 0);
        }
        QCOMPARE(PAKET_DOSYA_AZAMI, 10'000);
        QCOMPARE(PAKET_BOYUT_AZAMI, qint64(1) << 30);

        // Boş yer: toplam + 32 MiB pay yetmezse "yer_yok"; ölçülen, var olan ilk üst klasör.
        QTemporaryDir ust;
        const QString kok = ust.path() + u"/henuz/yok"_s;
        SahteKitapSunucusu s = paketSunucusu();
        qint64 toplam = 0;
        for (const PaketDosyasi& d : s.paket(epubKimligi).dosyalar)
            toplam += d.boyut;
        QString olculen;
        try {
            paketIndir(s, kok, epubKimligi, ozetOku(epubKimligi), sessiz(), [&](const QString& yol) {
                olculen = yol;
                return toplam + YER_PAYI - 1;
            });
            QFAIL("yer yokken indi");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kod, u"yer_yok"_s);
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::YER_KALMADI);
        }
        QCOMPARE(olculen, ust.path());
        QCOMPARE(s.istenenDosyalar.size(), 0);
        paketIndir(s, kok, epubKimligi, ozetOku(epubKimligi), sessiz(), [&](const QString&) { return toplam + YER_PAYI; });
        QCOMPARE(yerelPaketOzeti(kok, epubKimligi), ozetOku(epubKimligi));
    }

    // "a" ile "a/b" birlikte olamaz; nokta ile başlayan parça yerel özete girmezdi (her eşitlemede yeniden inerdi);
    // özet tam eşleşmeli (sondaki satır sonu da reddedilir).
    void onek_cakisan_gizli_yol_ve_bicimsiz_ozet_reddedilir()
    {
        const QString sha(64, u'a');
        const QList<QList<PaketDosyasi>> durumlar{
            {{u"a"_s, sha, 1}, {u"a/b"_s, sha, 1}},
            {{u"a/b"_s, sha, 1}, {u"a"_s, sha, 1}},
            {{u"x/a"_s, sha, 1}, {u"x/a/b/c"_s, sha, 1}},
            {{u".gizli"_s, sha, 1}},
            {{u"chunks/.x.json"_s, sha, 1}},
            {{u".d/x.json"_s, sha, 1}},
            {{u"book.json"_s, sha + u'\n', 1}},
        };
        for (const QList<PaketDosyasi>& d : durumlar) {
            Manifestli s(d);
            QTemporaryDir kok;
            QVERIFY_EXCEPTION_THROWN(paketIndir(s, kok.path(), epubKimligi, s.ozet, sessiz()), KitapHatasi);
            QCOMPARE(s.istenenDosyalar.size(), 0);
        }
    }

    // Yer değiştirmeden önce bütün ağacın (gizliler dahil) özeti denetlenir: indirme sürerken klasöre sızan dosya
    // yayımlanmaz.
    void tasimadan_once_agac_ozeti()
    {
        for (const QString& sizan : {u"sizan.json"_s, u".sizan"_s, u"chunks/.gizli/x"_s}) {
            QTemporaryDir kok;
            struct Sizdiran : SahteKitapSunucusu {
                QString hedef;
                QByteArray dosyaParcasi(QString k, QString y, qint64 o) override
                {
                    QDir().mkpath(QFileInfo(hedef).absolutePath());
                    QFile f(hedef);
                    if (f.open(QIODevice::WriteOnly))
                        f.write("{}");
                    return SahteKitapSunucusu::dosyaParcasi(k, y, o);
                }
            } s;
            s.fiksturKlasoru = fiksturKlasoru();
            s.paketKimligi = epubKimligi;
            s.hedef = kok.path() + u"/.indirme/"_s + epubKimligi + u'/' + sizan;
            QVERIFY_EXCEPTION_THROWN(paketIndir(s, kok.path(), epubKimligi, ozetOku(epubKimligi), sessiz()), KitapHatasi);
            QVERIFY2(!QFileInfo::exists(kok.path() + u'/' + epubKimligi), qPrintable(sizan));
        }
    }

    void paket_manifest_disi_dosyanin_bosalan_klasoru_silinir()
    {
        QTemporaryDir kok;
        SahteKitapSunucusu s = paketSunucusu();
        const QString ozet = ozetOku(epubKimligi);
        const QString artik = kok.path() + u"/.indirme/"_s + epubKimligi + u"/ekstra/derin/x.bin"_s;
        QVERIFY(QDir().mkpath(QFileInfo(artik).absolutePath()));
        QVERIFY(yaz(artik, QByteArray("artik")));
        paketIndir(s, kok.path(), epubKimligi, ozet, sessiz());
        QVERIFY(!QDir(kok.path() + u'/' + epubKimligi + u"/ekstra"_s).exists());
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), ozet);
    }

    void paket_indirme_yarim_dosyadan_surer()
    {
        QTemporaryDir kok;
        SahteKitapSunucusu s = paketSunucusu();
        const PaketManifesti m = s.paket(epubKimligi);
        // Son dosyanın ilk 10 baytı daha önce inmiş.
        const PaketDosyasi son = m.dosyalar.last();
        QFile kaynak(fiksturKlasoru() + u'/' + epubKimligi + u'/' + son.yol);
        QVERIFY(kaynak.open(QIODevice::ReadOnly));
        const QString yarim = kok.path() + u"/.indirme/"_s + epubKimligi + u'/' + son.yol;
        QVERIFY(QDir().mkpath(QFileInfo(yarim).absolutePath()));
        QVERIFY(yaz(yarim, kaynak.read(10)));
        paketIndir(s, kok.path(), epubKimligi, m.paketOzeti, sessiz());
        QCOMPARE(yerelPaketOzeti(kok.path(), epubKimligi), m.paketOzeti);
    }

    void asil_indir_parcali()
    {
        QTemporaryDir d;
        SahteKitapSunucusu s;
        s.asil = rastgele(9 * MIB);
        const QString hedef = d.filePath(u"kitap.epub"_s);
        asilIndir(s, asilKimligi(s.asil), hedef, sessiz());
        QCOMPARE(s.asilParcaSayisi, 3);
        QCOMPARE(shaDosya(hedef),
                 QString::fromLatin1(QCryptographicHash::hash(s.asil, QCryptographicHash::Sha256).toHex()));
        QVERIFY(!QFile::exists(hedef + u".part"_s));
    }

    // A1 m7: inen asıl dosya boyutla yetinilmeden kimliğe göre özetiyle doğrulanır (sunucu asıl için özet yollamaz;
    // kimlik içeriğin özetinden türer). Bütün biçimlerin kimliği tutar; aynı boyda bozuk bayt "Yükleme bozuldu",
    // hedefteki eski dosya kalır; kimlik biçimi geçersizse doğrulanamaz.
    void asil_ozetle_dogrulanir()
    {
        QTemporaryDir d;
        const QString hedef = d.filePath(u"kitap.epub"_s);
        for (const QString& bicim : {u"epub"_s, u"txt"_s, u"pdf"_s, u"md"_s, u"textpack"_s}) {
            SahteKitapSunucusu s;
            s.asil = rastgele(1 * MIB);
            asilIndir(s, asilKimligi(s.asil, bicim), hedef, sessiz());
            QCOMPARE(oku(hedef), s.asil);
        }
        SahteKitapSunucusu s;
        s.asil = rastgele(5 * MIB);
        const QString kimlik = asilKimligi(s.asil);
        s.asil[4 * MIB + 3] = char(s.asil[4 * MIB + 3] ^ 0x5a);   // boy aynı, bir bayt bozuk
        QVERIFY(yaz(hedef, "eski icerik"));
        try {
            asilIndir(s, kimlik, hedef, sessiz());
            QFAIL("KitapHatasi bekleniyordu");
        } catch (const KitapHatasi& h) {
            QCOMPARE(h.kullaniciMetni, KitapMetinleri::YUKLEME_BOZULDU);
        }
        QCOMPARE(oku(hedef), QByteArray("eski icerik"));
        QCOMPARE(QDir(d.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);   // geçici dosya kalmadı
        SahteKitapSunucusu x;
        x.asil = rastgele(1000);
        QVERIFY_THROWS_EXCEPTION(KitapHatasi, asilIndir(x, u"u-x"_s, hedef, sessiz()));
        QCOMPARE(oku(hedef), QByteArray("eski icerik"));
    }

    void asil_indir_kisa_yanit_eskiyi_korur()
    {
        QTemporaryDir d;
        SahteKitapSunucusu s;
        s.asil = rastgele(5 * MIB);
        s.asilBildirilenBoyut = 9 * MIB;   // sunucu 9 MiB der ama 5 MiB verir
        const QString hedef = d.filePath(u"kitap.epub"_s);
        QVERIFY(yaz(hedef, "eski icerik"));
        QVERIFY_THROWS_EXCEPTION(KitapHatasi, asilIndir(s, u"u-x"_s, hedef, sessiz()));
        QCOMPARE(oku(hedef), QByteArray("eski icerik"));
        QCOMPARE(QDir(d.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);   // geçici dosya kalmadı
    }

    void asil_indir_hedef_dizinse_eskiyi_korur()   // yer değiştirme (rename) başarısız
    {
        QTemporaryDir d;
        SahteKitapSunucusu s;
        s.asil = rastgele(1 * MIB);
        const QString hedef = d.filePath(u"kitap.epub"_s);
        QVERIFY(QDir().mkpath(hedef));
        QVERIFY(yaz(hedef + u"/eski.txt"_s, "eski"));
        QVERIFY_THROWS_EXCEPTION(KitapHatasi, asilIndir(s, asilKimligi(s.asil), hedef, sessiz()));
        QCOMPARE(oku(hedef + u"/eski.txt"_s), QByteArray("eski"));
        QCOMPARE(QDir(d.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).size(), 1);
    }

#ifdef Q_OS_UNIX
    void asil_indir_yazma_hatasi_eskiyi_korur()   // disk dolu benzeri: dosya boyutu sınırı (EFBIG)
    {
        QTemporaryDir d;
        SahteKitapSunucusu s;
        s.asil = rastgele(3 * MIB);
        const QString hedef = d.filePath(u"kitap.epub"_s);
        QVERIFY(yaz(hedef, "eski icerik"));
        struct rlimit eski {};
        QVERIFY(getrlimit(RLIMIT_FSIZE, &eski) == 0);
        auto eskiSinyal = signal(SIGXFSZ, SIG_IGN);
        const struct rlimit dar {1 * MIB, eski.rlim_max};
        QVERIFY(setrlimit(RLIMIT_FSIZE, &dar) == 0);
        bool firladi = false;
        try {
            asilIndir(s, asilKimligi(s.asil), hedef, sessiz());
        } catch (const KitapHatasi&) {
            firladi = true;
        }
        setrlimit(RLIMIT_FSIZE, &eski);
        signal(SIGXFSZ, eskiSinyal);
        QVERIFY(firladi);
        QCOMPARE(oku(hedef), QByteArray("eski icerik"));
        QCOMPARE(QDir(d.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
    }
#endif

    void kaydi_cozulur()
    {
        const QString key = u"u-"_s + QString(32, u'a');
        QJsonObject doc{{u"title"_s, u"Başlık"_s}, {u"author"_s, u"Yazar"_s}, {u"kaynakBicimi"_s, u"epub"_s},
                        {u"durum"_s, u"hazir"_s}, {u"hata"_s, QJsonValue::Null}, {u"paketOzeti"_s, u"abc"_s},
                        {u"boyut"_s, 1234}, {u"asilAdi"_s, u"a.epub"_s}, {u"eklenme"_s, 99}};
        const auto k = KitaplarimKaydi::coz(key, doc);
        QVERIFY(k);
        QCOMPARE(k->baslik, u"Başlık"_s);
        QCOMPARE(k->hata, QString());
        QCOMPARE(k->boyut, qint64(1234));
        QCOMPARE(k->eklenme, qint64(99));
        QVERIFY(!KitaplarimKaydi::coz(u"u-xyz"_s, doc));
        QVERIFY(!KitaplarimKaydi::coz(key + u'\n', doc));   // sondaki satır sonu da anahtarın parçası
        QVERIFY(!k->paylasildi && !k->gruptan);   // eski kayıt
        doc.insert(u"paylasildi"_s, true);
        doc.insert(u"ekleyen"_s, QJsonValue::Null);
        QVERIFY(KitaplarimKaydi::coz(key, doc)->paylasildi);
        QVERIFY(!KitaplarimKaydi::coz(key, doc)->gruptan);
        doc.insert(u"ekleyen"_s, u"grup"_s);
        QVERIFY(KitaplarimKaydi::coz(key, doc)->gruptan);
        doc.remove(u"durum"_s);
        QVERIFY(!KitaplarimKaydi::coz(key, doc));
    }

    // Aşama 3 alanları (K9): pdf, denetimOzeti, duzenlendi; pdf'siz EPUB kaydı eskisi gibi.
    void pdf_kaydi_cozulur()
    {
        const QString key = u"u-"_s + QString(32, u'b');
        QJsonObject doc{{u"title"_s, u"Fener"_s}, {u"kaynakBicimi"_s, u"pdf"_s}, {u"durum"_s, u"duraklatildi"_s},
                        {u"paketOzeti"_s, u"abc"_s}, {u"duzenlendi"_s, true},
                        {u"pdf"_s, QJsonObject{{u"sayfa"_s, 312}, {u"biten"_s, 140}, {u"tahminiSn"_s, 5400},
                                               {u"neden"_s, u"gunluk"_s}, {u"devamZamani"_s, qint64(1766000000000)}}},
                        {u"denetimOzeti"_s, QJsonObject{{u"kontrol"_s, 7}, {u"denetlenemedi"_s, 2},
                                                        {u"taranmis"_s, true}}}};
        auto k = KitaplarimKaydi::coz(key, doc);
        QVERIFY(k && k->pdf);
        QCOMPARE(*k->pdf, (PdfDurumu{312, 140, 5400, u"gunluk"_s, qint64(1766000000000)}));
        QCOMPARE(k->denetim, (DenetimOzeti{7, 2, true}));
        QVERIFY(k->duzenlendi);
        QCOMPARE(k->durum, u"duraklatildi"_s);
        QCOMPARE(bicimRozeti(k->kaynakBicimi), u"PDF"_s);

        // Süren çeviride neden ve devamZamani null; türü yanlış alanlar 0/boş, negatif sayılar 0.
        doc.insert(u"pdf"_s, QJsonObject{{u"sayfa"_s, u"12"_s}, {u"biten"_s, -3}, {u"tahminiSn"_s, 1.5},
                                         {u"neden"_s, QJsonValue::Null}, {u"devamZamani"_s, QJsonValue::Null}});
        doc.insert(u"denetimOzeti"_s, QJsonObject{{u"kontrol"_s, u"x"_s}, {u"taranmis"_s, 1}});
        k = KitaplarimKaydi::coz(key, doc);
        QVERIFY(k && k->pdf);
        QCOMPARE(*k->pdf, PdfDurumu{});
        QCOMPARE(k->denetim, DenetimOzeti{});

        // İncelenmemiş PDF ve EPUB: pdf null ya da yok → nullopt; denetim sıfır; duzenlendi false.
        doc.insert(u"pdf"_s, QJsonValue::Null);
        doc.insert(u"denetimOzeti"_s, QJsonValue::Null);
        doc.remove(u"duzenlendi"_s);
        k = KitaplarimKaydi::coz(key, doc);
        QVERIFY(k && !k->pdf);
        QCOMPARE(k->denetim, DenetimOzeti{});
        QVERIFY(!k->duzenlendi);
        const QJsonObject epub{{u"title"_s, u"E"_s}, {u"kaynakBicimi"_s, u"epub"_s}, {u"durum"_s, u"hazir"_s},
                               {u"paketOzeti"_s, u"abc"_s}};
        k = KitaplarimKaydi::coz(key, epub);
        QVERIFY(k && !k->pdf && !k->duzenlendi);
        QCOMPARE(k->denetim, DenetimOzeti{});
        QCOMPARE(k->durum, u"hazir"_s);
        QCOMPARE(k->baslik, u"E"_s);
    }

    // Kurulu özet işareti (A3-41, Android `kuruluOlarakIsaretle`/`kuruluPaketOzeti`): paket klasörünün içinde gizli dosya;
    // yerel paket özetine girmez, geçersiz içerik ve kimlik yok sayılır.
    void kurulu_isaret()
    {
        QTemporaryDir d;
        const QString kok = d.path();
        QVERIFY(QDir().mkpath(kok + u'/' + pdfKimligi));
        QFile b(kok + u'/' + pdfKimligi + u"/book.json"_s);
        QVERIFY(b.open(QIODevice::WriteOnly) && b.write("{}") == 2);
        b.close();
        QCOMPARE(kuruluPaketOzeti(kok, pdfKimligi), QString());
        const QString yerel = yerelPaketOzeti(kok, pdfKimligi);
        const QString ozet(64, u'a');
        kuruluOlarakIsaretle(kok, pdfKimligi, ozet);
        QCOMPARE(kuruluPaketOzeti(kok, pdfKimligi), ozet);
        QCOMPARE(yerelPaketOzeti(kok, pdfKimligi), yerel);   // gizli dosya pakete sayılmaz
        QVERIFY(!QFile::exists(kok + u'/' + pdfKimligi + u"/.paket-ozeti.yeni"_s));
        const QString isaret = kok + u'/' + pdfKimligi + u"/.paket-ozeti"_s;
        for (const QByteArray& bozuk : {QByteArray("zzz"), QByteArray(64, 'A'), QByteArray(200, 'a')}) {
            QFile f(isaret);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bozuk) == bozuk.size());
            f.close();
            QCOMPARE(kuruluPaketOzeti(kok, pdfKimligi), QString());
        }
        kuruluOlarakIsaretle(kok, pdfKimligi, ozet);
        QCOMPARE(kuruluPaketOzeti(kok, pdfKimligi), ozet);   // üzerine yazılır
        QCOMPARE(kuruluPaketOzeti(kok, u"../x"_s), QString());
        kuruluOlarakIsaretle(kok, u"u-yok"_s, ozet);           // paket yoksa klasör kurulmaz
        QVERIFY(!QFileInfo::exists(kok + u"/u-yok"_s));
    }

    // İndirme koşulu (Android `indirilebilir`): PDF çeviri sürerken ve duraklamışken de iner; EPUB/TXT yalnız hazırken.
    void indirme_kosulu()
    {
        KitaplarimKaydi k;
        k.paketOzeti = u"abc"_s;
        const QList<std::tuple<QString, QString, bool>> durumlar{
            {u"pdf"_s, u"hazir"_s, true},        {u"pdf"_s, u"donusturuluyor"_s, true},
            {u"pdf"_s, u"duraklatildi"_s, true}, {u"pdf"_s, u"onay_bekliyor"_s, false},
            {u"pdf"_s, u"hata"_s, false},        {u"pdf"_s, u"bilinmeyen"_s, false},
            {u"epub"_s, u"hazir"_s, true},       {u"epub"_s, u"donusturuluyor"_s, false},
            {u"txt"_s, u"duraklatildi"_s, false},
        };
        for (const auto& [bicim, durum, beklenen] : durumlar) {
            k.kaynakBicimi = bicim;
            k.durum = durum;
            QVERIFY2(indirilebilir(k) == beklenen, qPrintable(bicim + u' ' + durum));
        }
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"donusturuluyor"_s;
        k.paketOzeti.clear();   // henüz hiçbir bölümü yayımlanmamış
        QVERIFY(!indirilebilir(k));
    }

    // Onay metni paragraf paragraf (iki istemcide aynı sabitler). PDF dönüştürme kalktı: sahibin PDF'lerinden söz edilmez;
    // onay sürümü değişmez, kabul etmiş olana yeniden sorulmaz.
    void onay_metni_paragraflari()
    {
        const QStringList p = KitapMetinleri::onayParagraflari();
        QCOMPARE(p.size(), 3);
        QCOMPARE(p.join(u' '),
                 u"Eklediğin dosya ve Okur'un ondan çıkardığı metin okuma grubunun Okur sunucusunda saklanır; sunucu "
                 "bunları okuyabilir. Kitap bütün cihazlarına bu sunucudan iner. Bir kitabı "
                 "grupla paylaşırsan sunucudaki herkes onu görür ve kendi "
                 "kitaplığına ekleyebilir; notların, vurguların ve okuman yalnız sende kalır. Bu onayı Ayarlar › "
                 "Eşitleme'den geri çekebilirsin: eklediğin kitaplar sunucudan ve cihazlarından silinir. Kendi ekleyip "
                 "daha önce sildiklerin sunucudan yaklaşık 30 gün içinde silinir; aynı dosyayı başkası da eklediyse onda "
                 "kalır. Sunucu sahibinin ekledikleri kitaplığında kalır, notların silinmez."_s);
        for (const QString& paragraf : p) {
            QVERIFY(paragraf.endsWith(u'.'));
            QVERIFY(!paragraf.contains(u"PDF"_s));
        }
    }

    // "<ad>: <metin>"; klasör adresinin sonundaki eğik çizgi adı boşaltmaz.
    void dosya_hatasi_adla()
    {
        QCOMPARE(KitapMetinleri::dosyaHatasi(u"/a/b/roman.epub"_s, u"M"_s), u"roman.epub: M"_s);
        QCOMPARE(KitapMetinleri::dosyaHatasi(u"/a/b/klasor.epub/"_s, u"M"_s), u"klasor.epub: M"_s);
        QCOMPARE(KitapMetinleri::dosyaHatasi(u"/a/b//"_s, u"M"_s), u"b: M"_s);
        QCOMPARE(KitapMetinleri::dosyaHatasi(u"/"_s, u"M"_s), u"M"_s);
        QCOMPARE(KitapMetinleri::dosyaHatasi(QString(), u"M"_s), u"M"_s);
    }

    void metinler_androidle_ayni()
    {
        const QString dosya = qEnvironmentVariable("KELAM_DEPO_KOKU") +
                              u"/app/src/main/java/com/huangder/lumibooks/kitaplarim/KitapMetinleri.kt"_s;
        QFile f(dosya);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(dosya));   // iki istemcide zorunlu
        const QString kaynak = QString::fromUtf8(f.readAll());
        QMap<QString, QString> kotlin;
        static const QRegularExpression desen(u"const\\s+val\\s+([A-Z_0-9]+)\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\""_s);
        for (auto it = desen.globalMatch(kaynak); it.hasNext();) {
            const auto m = it.next();
            QString ham = m.captured(2), cozulmus;
            for (int i = 0; i < ham.size(); ++i) {
                if (ham[i] != u'\\' || i + 1 >= ham.size()) {
                    cozulmus += ham[i];
                    continue;
                }
                const QChar c = ham[++i];
                if (c == u'n') cozulmus += u'\n';
                else if (c == u't') cozulmus += u'\t';
                else if (c == u'u' && i + 4 < ham.size()) {
                    cozulmus += QChar(ham.mid(i + 1, 4).toUShort(nullptr, 16));
                    i += 4;
                } else cozulmus += c;
            }
            kotlin.insert(m.captured(1), cozulmus);
        }
        // Eşler: `const val AD = ESAD` (tek kaynak); başlıktaki eşlerle aynı olmalı.
        QMap<QString, QString> kotlinEsleri;
        static const QRegularExpression esDeseni(u"const\\s+val\\s+([A-Z_0-9]+)\\s*=\\s*([A-Z][A-Z_0-9]*)\\s*$"_s,
                                                 QRegularExpression::MultilineOption);
        for (auto it = esDeseni.globalMatch(kaynak); it.hasNext();) {
            const auto m = it.next();
            kotlinEsleri.insert(m.captured(1), m.captured(2));
            kotlin.insert(m.captured(1), kotlin.value(m.captured(2)));
        }
        QMap<QString, QString> masaustuEsleri;
        for (const auto& [ad, es] : KitapMetinleri::esler())
            masaustuEsleri.insert(ad, es);
        QVERIFY(!masaustuEsleri.isEmpty());
        QCOMPARE(kotlinEsleri, masaustuEsleri);
        QMap<QString, QString> masaustu;
        for (const auto& [ad, metin] : KitapMetinleri::tumu())
            masaustu.insert(ad, metin);
        QCOMPARE(kotlin.keys(), masaustu.keys());
        for (auto it = masaustu.cbegin(); it != masaustu.cend(); ++it)
            QCOMPARE(kotlin.value(it.key()), it.value());
    }
};

QTEST_GUILESS_MAIN(TstKitapAktarimi)
#include "tst_kitap_aktarimi.moc"
