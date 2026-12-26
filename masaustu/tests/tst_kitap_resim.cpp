// Eklenen kitabın resim önbelleği (plan R12, Görev 9): ölçekli çözme, EXIF yönü, bozuk ve dev başlıklı dosya, 128 MiB
// LRU sınırı. Resimler sınama içinde üretilir (geçici dizinde).

#include "arayuz/ResimOnbellegi.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

quint32 crc32(const QByteArray& v)
{
    quint32 c = 0xFFFFFFFFu;
    for (const char b : v) {
        c ^= quint8(b);
        for (int k = 0; k < 8; ++k)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

// Sıkıştırmasız (stored) tek bloklu zlib akışı (≤ 65535 bayt).
QByteArray zlibSakli(const QByteArray& v)
{
    quint32 a = 1, b = 0;
    for (const char c : v) {
        a = (a + quint8(c)) % 65521;
        b = (b + a) % 65521;
    }
    QByteArray z("\x78\x01\x01", 3);
    const quint16 boy = quint16(v.size());
    z += char(boy & 0xFF);
    z += char(boy >> 8);
    z += char(~boy & 0xFF);
    z += char((~boy >> 8) & 0xFF);
    z += v;
    QByteArray adler(4, 0);
    qToBigEndian((b << 16) | a, adler.data());
    return z + adler;
}

QByteArray pngParcasi(const char tur[4], const QByteArray& veri)
{
    QByteArray p;
    p.resize(4);
    qToBigEndian(quint32(veri.size()), p.data());
    QByteArray govde = QByteArray(tur, 4) + veri;
    p += govde;
    QByteArray crc(4, Qt::Uninitialized);
    qToBigEndian(crc32(govde), crc.data());
    return p + crc;
}

// Başlığı (IHDR) w×h diyen ama tek satırlık veri taşıyan PNG (piksel bombası).
QByteArray bombaPng(quint32 w, quint32 h)
{
    QByteArray ihdr(13, 0);
    qToBigEndian(w, ihdr.data());
    qToBigEndian(h, ihdr.data() + 4);
    ihdr[8] = 8;   // bit derinliği
    ihdr[9] = 2;   // RGB
    const QByteArray sikisik = zlibSakli(QByteArray(1 + 3 * int(w), 0));   // tek satır
    return QByteArray("\x89PNG\r\n\x1a\n", 8) + pngParcasi("IHDR", ihdr) + pngParcasi("IDAT", sikisik)
           + pngParcasi("IEND", {});
}

// JPEG'in başına yön etiketli (0x0112) tek girdili EXIF APP1 bölümü konur.
QByteArray exifYonlu(const QByteArray& jpeg, quint16 yon)
{
    QByteArray tiff("MM\0*\0\0\0\x08", 8);
    tiff += QByteArray("\0\x01", 2);                       // girdi sayısı
    tiff += QByteArray("\x01\x12\0\x03\0\0\0\x01", 8);     // Orientation, SHORT, 1
    QByteArray deger(4, 0);
    qToBigEndian(yon, deger.data());
    tiff += deger;
    tiff += QByteArray(4, 0);                              // sonraki IFD yok
    const QByteArray govde = QByteArray("Exif\0\0", 6) + tiff;
    QByteArray app1("\xff\xe1", 2);
    QByteArray boy(2, 0);
    qToBigEndian(quint16(govde.size() + 2), boy.data());
    return jpeg.left(2) + app1 + boy + govde + jpeg.mid(2);
}

} // namespace

class TstKitapResim : public QObject {
    Q_OBJECT

    QTemporaryDir dizin_;

    QString yaz(const QString& ad, const QByteArray& veri)
    {
        const QString yol = dizin_.filePath(ad);
        QFile f(yol);
        if (!f.open(QIODevice::WriteOnly) || f.write(veri) != veri.size())
            qFatal("sınama dosyası yazılamadı");
        return yol;
    }

    QString resimYaz(const QString& ad, QSize boyut, const char* bicim, QColor renk = Qt::darkCyan)
    {
        QImage r(boyut, QImage::Format_RGB32);
        r.fill(renk);
        QByteArray veri;
        QBuffer b(&veri);
        b.open(QIODevice::WriteOnly);
        if (!r.save(&b, bicim))
            qFatal("sınama resmi kaydedilemedi");
        return yaz(ad, veri);
    }

    // Önbellek resmi çözene dek bekler (hazir ya da basarisiz).
    static QImage bekleAl(ResimOnbellegi& o, const QString& yol, QSize boyut)
    {
        QImage r = o.al(yol, boyut);
        if (!r.isNull())
            return r;
        QSignalSpy hazir(&o, &ResimOnbellegi::hazir), basarisiz(&o, &ResimOnbellegi::basarisiz);
        if (!QTest::qWaitFor([&] { return !hazir.isEmpty() || !basarisiz.isEmpty(); }, 20000))
            return {};
        return o.al(yol, boyut);
    }

private slots:
    void initTestCase() { QVERIFY(dizin_.isValid()); }

    // 2000×1000 PNG, istek 400×200 → 400×200; istek büyükse doğal boy (büyütülmez); oran korunur.
    void olcekli_cozulur()
    {
        const QString yol = resimYaz(u"genis.png"_s, {2000, 1000}, "PNG");
        QCOMPARE(ResimOnbellegi::coz(yol, {400, 200}).size(), QSize(400, 200));
        QCOMPARE(ResimOnbellegi::coz(yol, {400, 400}).size(), QSize(400, 200));
        QCOMPARE(ResimOnbellegi::coz(yol, {4000, 2000}).size(), QSize(2000, 1000));
        QCOMPARE(ResimOnbellegi::coz(yol, {}).size(), QSize(2000, 1000));
        const QString jpg = resimYaz(u"genis.jpg"_s, {2000, 1000}, "JPG");
        QCOMPARE(ResimOnbellegi::coz(jpg, {400, 200}).size(), QSize(400, 200));
        // Önbellek yoluyla: önce boş, hazir'dan sonra aynı resim; ikinci istek önbellekten.
        ResimOnbellegi o;
        QSignalSpy hazir(&o, &ResimOnbellegi::hazir);
        QVERIFY(o.al(yol, {400, 200}).isNull());
        QTRY_COMPARE(hazir.size(), 1);
        QCOMPARE(hazir.first().at(0).toString(), yol);
        QCOMPARE(hazir.first().at(1).toSize(), QSize(400, 200));
        QCOMPARE(o.al(yol, {400, 200}).size(), QSize(400, 200));
        QCOMPARE(o.maliyet(), qint64(400 * 200 * 4));
        QCOMPARE(hazir.size(), 1);
    }

    // Yönü 6 olan JPEG (dosyada 60×40, 90° döner): görünen 40×60, oran sunucunun yazdığı width/height'la (yön 5–8'de
    // yer değiştirmiş) aynı; ölçekli istek de görünen eksenlerde.
    void exif_yonu()
    {
        QImage kaynak(60, 40, QImage::Format_RGB32);
        kaynak.fill(Qt::white);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 10; ++x)
                kaynak.setPixelColor(x, y, Qt::black);   // dosyada sol kenar koyu → 6'da (saat yönü 90°) üst kenar
        QByteArray jpeg;
        QBuffer b(&jpeg);
        b.open(QIODevice::WriteOnly);
        QVERIFY(kaynak.save(&b, "JPG", 95));
        const QString yol = yaz(u"yon6.jpg"_s, exifYonlu(jpeg, 6));
        const QImage tam = ResimOnbellegi::coz(yol, {});
        QCOMPARE(tam.size(), QSize(40, 60));
        QVERIFY(tam.pixelColor(20, 2).lightness() < 80);     // koyu kenar üstte
        QVERIFY(tam.pixelColor(20, 57).lightness() > 180);
        const QImage kucuk = ResimOnbellegi::coz(yol, {20, 30});
        QCOMPARE(kucuk.size(), QSize(20, 30));
        QVERIFY(kucuk.width() < kucuk.height());
        QVERIFY(kucuk.pixelColor(10, 1).lightness() < 100);
        // Sunucu (R2) yön 5–8'de width/height'ı değiştirir: 40×60 → çizim kutusu 20×30, çözülen de 20×30.
        QCOMPARE(double(kucuk.width()) / kucuk.height(), 40.0 / 60.0);
    }

    // Rastgele bayt (uzantısı .png): boş resim, basarisiz bir kez; yeniden istenince yeniden çözülmez.
    void bozuk_dosya_bos()
    {
        QByteArray cop(4096, Qt::Uninitialized);
        QRandomGenerator rastgele(42);
        for (char& c : cop)
            c = char(rastgele.bounded(256));
        const QString yol = yaz(u"bozuk.png"_s, cop);
        QVERIFY(ResimOnbellegi::coz(yol, {100, 100}).isNull());
        // Doğru imzalı ama kesik PNG de.
        const QString dogru = resimYaz(u"kesik-kaynak.png"_s, {300, 300}, "PNG", Qt::red);
        QFile f(dogru);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString kesik = yaz(u"kesik.png"_s, f.readAll().left(60));
        QVERIFY(ResimOnbellegi::coz(kesik, {100, 100}).isNull());
        QVERIFY(ResimOnbellegi::coz(dizin_.filePath(u"yok.png"_s), {100, 100}).isNull());

        ResimOnbellegi o;
        QSignalSpy basarisiz(&o, &ResimOnbellegi::basarisiz), hazir(&o, &ResimOnbellegi::hazir);
        QVERIFY(o.al(yol, {100, 100}).isNull());
        QVERIFY(o.al(yol, {100, 100}).isNull());   // sürerken ikinci iş yok
        QTRY_COMPARE(basarisiz.size(), 1);
        QCOMPARE(basarisiz.first().at(0).toString(), yol);
        QVERIFY(o.basarisizMi(yol, {100, 100}));
        QVERIFY(o.al(yol, {100, 100}).isNull());
        QTest::qWait(100);
        QCOMPARE(basarisiz.size(), 1);
        QCOMPARE(hazir.size(), 0);
        QCOMPARE(o.maliyet(), 0);
    }

    // IHDR 20000×20000 (1,6 GB'lık çözüm) boyutsuz istenir: boş resim, 1 sn içinde, bellek ayrılmadan. Kenarı 16384'ü
    // aşmayan ama 40 milyon pikselden büyük başlık da.
    void ayirma_siniri()
    {
        const QString yol = yaz(u"bomba.png"_s, bombaPng(20000, 20000));
        QElapsedTimer t;
        t.start();
        QVERIFY(ResimOnbellegi::coz(yol, {}).isNull());
        QVERIFY(ResimOnbellegi::coz(yol, {400, 400}).isNull());
        const QString yol2 = yaz(u"bomba2.png"_s, bombaPng(16000, 3000));
        QVERIFY(ResimOnbellegi::coz(yol2, {}).isNull());
        QVERIFY2(t.elapsed() < 1000, qPrintable(QString::number(t.elapsed())));
        ResimOnbellegi o;
        QSignalSpy basarisiz(&o, &ResimOnbellegi::basarisiz);
        QVERIFY(bekleAl(o, yol, {}).isNull());
        QCOMPARE(basarisiz.size(), 1);
    }

    // Çözülmüş toplam 130 MiB'ı aşınca en eski kullanılan düşer; maliyet hep ≤ 128 MiB.
    void onbellek_siniri()
    {
        ResimOnbellegi o;
        QCOMPARE(o.sinir(), 128LL * 1024 * 1024);
        const QSize boyut(3000, 3800);   // RGB32: 45,6 MB; üçü 136,8 MB (130,4 MiB)
        QStringList yollar;
        for (int i = 0; i < 3; ++i)
            yollar << resimYaz(u"buyuk%1.png"_s.arg(i), boyut, "PNG", QColor::fromHsv(i * 90, 200, 200));
        QVERIFY(!bekleAl(o, yollar[0], boyut).isNull());
        QVERIFY(!bekleAl(o, yollar[1], boyut).isNull());
        QVERIFY(o.maliyet() <= o.sinir());
        QVERIFY(o.iceriyor(yollar[0], boyut) && o.iceriyor(yollar[1], boyut));
        QVERIFY(!o.al(yollar[0], boyut).isNull());   // 0 kullanıldı: en eskisi artık 1
        QVERIFY(!bekleAl(o, yollar[2], boyut).isNull());
        QVERIFY(o.maliyet() <= o.sinir());
        QVERIFY(o.iceriyor(yollar[2], boyut));
        QVERIFY(o.iceriyor(yollar[0], boyut));
        QVERIFY(!o.iceriyor(yollar[1], boyut));
        QCOMPARE(o.maliyet(), 2 * qint64(boyut.width()) * boyut.height() * 4);
    }

    // I2: önbellek sınırından büyük tek resim önbelleğe sığacak kadar küçültülüp eklenir; hazir bir kez gelir, yeniden
    // çözme başlamaz (eskiden "hazır" deyip önbelleğe koymuyordu: her al() yeniden çözüyordu).
    void sinirdan_buyuk_tek_resim_dongu_yapmaz()
    {
        const QString yol = resimYaz(u"iri.png"_s, {800, 800}, "PNG", Qt::darkGreen);   // 800×800×4 = 2,4 MiB
        ResimOnbellegi o(1024 * 1024);
        QSignalSpy hazir(&o, &ResimOnbellegi::hazir), basarisiz(&o, &ResimOnbellegi::basarisiz);
        QVERIFY(o.al(yol, {800, 800}).isNull());
        QTRY_COMPARE(hazir.size() + basarisiz.size(), 1);
        for (int i = 0; i < 5; ++i) {
            const QImage r = o.al(yol, {800, 800});
            QVERIFY(!r.isNull());
            QVERIFY(r.sizeInBytes() <= o.sinir());
            QCOMPARE(r.width(), r.height());   // oran korunur
        }
        QTest::qWait(500);
        QCOMPARE(hazir.size() + basarisiz.size(), 1);
        QCOMPARE(o.cozmeSayisi(), 1);
        QVERIFY(o.maliyet() <= o.sinir());
    }

    // I2: tam ekran isteği önbellek sınırının yarısına (bayt) ve 8192 px kenara sığar, oranı korur; küçük istek aynen.
    void tam_ekran_istegi_kisilir()
    {
        const QSize kucuk(2880, 1800);
        QCOMPARE(KitapResmi::tamEkranIstegi(kucuk), kucuk);
        for (const QSize& iri : {QSize(10240, 4320), QSize(20000, 20000), QSize(16384, 1000), QSize(3000, 9000)}) {
            const QSize k = KitapResmi::tamEkranIstegi(iri);
            QVERIFY2(k.width() <= 8192 && k.height() <= 8192, qPrintable(u"%1×%2"_s.arg(k.width()).arg(k.height())));
            QVERIFY(qint64(k.width()) * k.height() * 4 <= ResimOnbellegi::SINIR_BAYT / 2);
            QVERIFY(qAbs(double(k.width()) / k.height() - double(iri.width()) / iri.height()) < 0.02);
        }
        QCOMPARE(KitapResmi::tamEkranIstegi(QSize()), QSize());
    }

    // I1 (önbellek tarafı): önbellekten düşen resim al() ile yeniden istenene dek yeniden çözülmez; her istek bir kez
    // çözülür (çözme sayısı istek sayısını aşmaz).
    void tahliye_kendiliginden_cozmez()
    {
        ResimOnbellegi o(3 * 200 * 200 * 4);   // üç resimlik
        QStringList yollar;
        for (int i = 0; i < 5; ++i)
            yollar << resimYaz(u"kucuk%1.png"_s.arg(i), {200, 200}, "PNG", QColor::fromHsv(i * 60, 200, 200));
        QSignalSpy hazir(&o, &ResimOnbellegi::hazir);
        for (const QString& y : yollar)
            o.al(y, {200, 200});
        QTRY_COMPARE(hazir.size(), 5);
        QTest::qWait(300);
        QCOMPARE(hazir.size(), 5);
        QCOMPARE(o.cozmeSayisi(), 5);
        QVERIFY(o.maliyet() <= o.sinir());
    }

    // A2 m2 (R3): adı `.png` ama içeriği SVG ya da ICO olan varlık çözülmez (beyaz liste: PNG, JPEG, GIF, WebP); Qt'nin
    // SVG çözücüsüne hiç gitmez. Gerçek PNG ve JPEG çözülür.
    void beyaz_liste_disi_bicim_bos()
    {
        const QString svg = yaz(u"svg-icerikli.png"_s,
                                "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"30\">"
                                "<rect width=\"40\" height=\"30\" fill=\"red\"/></svg>");
        QVERIFY(ResimOnbellegi::coz(svg, {}).isNull());
        QVERIFY(ResimOnbellegi::coz(svg, {20, 15}).isNull());
        QImage kucuk(16, 16, QImage::Format_ARGB32);
        kucuk.fill(Qt::blue);
        QByteArray ico;
        QBuffer b(&ico);
        b.open(QIODevice::WriteOnly);
        QVERIFY(kucuk.save(&b, "ICO"));
        QVERIFY(ResimOnbellegi::coz(yaz(u"ico-icerikli.png"_s, ico), {}).isNull());
        QVERIFY(!ResimOnbellegi::coz(resimYaz(u"gercek.png"_s, {40, 30}, "PNG"), {}).isNull());
        QVERIFY(!ResimOnbellegi::coz(resimYaz(u"gercek-jpeg.png"_s, {40, 30}, "JPEG"), {}).isNull());   // ad uzantısı yanıltmaz
    }

    // A2 m3: çözücüde küçültülemeyen biçimin (PNG, GIF, WebP) büyük resmi önce tam boyda çözülür (36 MP: 144 MB). İki
    // iş parçacığında aynı anda iki büyük resim bu tepeyi ikiye katlardı: çözmeden önce başlıktan ölçülen büyük tam çözüm
    // (> 32 MiB) tek tek yapılır. Tepe bellek (VmHWM) ölçülür ve yazılır.
    void buyuk_tam_cozumler_sirayla()
    {
        const QSize boyut(6000, 6000);
        const QString a = resimYaz(u"dev-a.png"_s, boyut, "PNG", Qt::darkRed);
        const QString b = resimYaz(u"dev-b.png"_s, boyut, "PNG", Qt::darkGreen);
        const auto vm = [](const QByteArray& alan) -> qint64 {
            QFile f(u"/proc/self/status"_s);
            if (!f.open(QIODevice::ReadOnly))
                return -1;
            for (const QByteArray& satir : f.readAll().split('\n'))
                if (satir.startsWith(alan + ':'))
                    return satir.mid(alan.size() + 1).trimmed().split(' ').first().toLongLong() * 1024;
            return -1;
        };
        QFile sifirla(u"/proc/self/clear_refs"_s);   // VmHWM'yi şimdiki RSS'e indirir (Linux)
        const bool olculur = sifirla.open(QIODevice::WriteOnly) && sifirla.write("5") == 1;
        sifirla.close();
        const qint64 taban = vm("VmRSS");
        ResimOnbellegi::eszamanliTamCozumSifirla();
        ResimOnbellegi o;
        QSignalSpy hazir(&o, &ResimOnbellegi::hazir);
        QVERIFY(o.al(a, {600, 600}).isNull());
        QVERIFY(o.al(b, {600, 600}).isNull());
        QTRY_COMPARE_WITH_TIMEOUT(hazir.size(), 2, 60000);
        QCOMPARE(o.al(a, {600, 600}).size(), QSize(600, 600));
        QCOMPARE(o.al(b, {600, 600}).size(), QSize(600, 600));
        QCOMPARE(ResimOnbellegi::enCokEszamanliTamCozum(), 1);
        if (olculur) {
            const qint64 tepe = vm("VmHWM") - taban;
            qInfo("iki 36 MP PNG aynı anda istendi: tepe bellek artışı %lld MiB", tepe / (1024 * 1024));
            QVERIFY2(tepe < 220LL * 1024 * 1024, qPrintable(QString::number(tepe / (1024 * 1024))));
        }
        // Küçük resimler (ve JPEG'in çözücüde küçültülen büyükleri) beklemez: tam çözüm sayılmaz.
        ResimOnbellegi::eszamanliTamCozumSifirla();
        QVERIFY(!ResimOnbellegi::coz(resimYaz(u"orta.png"_s, {1000, 1000}, "PNG"), {100, 100}).isNull());
        QCOMPARE(ResimOnbellegi::enCokEszamanliTamCozum(), 0);
    }

    // N-I1: tam ekranda keskin piksel (Nearest) yalnız kullanıcı 3×'i aşınca ve resim mantıksal pikselde 3 katından çok
    // büyütülmüşse. Aygıt pikseli oranı karara girmez (Retina'da varsayılan sığdırma doğrusal kalır).
    void suzgec_karari()
    {
        // 600×400 fotoğraf 1440×900 pencerede ≈ 1,95× sığar: varsayılan görünüm doğrusal (DPR 1 ve 2'de aynı karar).
        QVERIFY(!KitapResmi::keskinMi(600 * 1.95, 600, 1));
        QVERIFY(!KitapResmi::keskinMi(600 * 1.95 * 2.9, 600, 2.9));   // 3×'e dek doğrusal
        QVERIFY(KitapResmi::keskinMi(600 * 1.95 * 4, 600, 4));
        QVERIFY(KitapResmi::keskinMi(40 * 2 * 6, 40, 6));              // küçük resim 6×
        QVERIFY(!KitapResmi::keskinMi(1300 * 6, 4000, 6));             // büyük fotoğraf 6×: mantıksal oran ≈ 2
        QVERIFY(!KitapResmi::keskinMi(100, 0, 6));                     // bozuk girdi
    }
};

QTEST_MAIN(TstKitapResim)
#include "tst_kitap_resim.moc"
