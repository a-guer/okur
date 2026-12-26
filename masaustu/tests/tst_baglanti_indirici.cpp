// Bağlantıdan ekle (MD8) güvenli indirici: tasarım eki §5, Karar B10, Ruling B2/B7. Gerçek internete gidilmez: sahte
// TLS sunucusu 127.0.0.1'de yalnız-sınama sertifikasıyla dinler; çözücü bir sınama haritasıdır, "bağlan" kancası
// denetlenmiş {ip, 443}'ü sahte sunucunun kapısına çevirir (yalnız denetimden sonra), sahte kök yalnız burada eklenir.
// Bütün sınama boyunca Qt günlüğü yakalanır; sonda adres, ad ya da yol geçmediği denetlenir (ön tarama K27).

#include "cekirdek/baglanti/GuvenliIndirici.h"
#include "cekirdek/baglanti/ResimTuru.h"
#include "yardimci/SahteTlsSunucusu.h"

#include <QElapsedTimer>
#include <QSemaphore>
#include <QFile>
#include <QMutex>
#include <QNetworkProxy>
#include <QSslCertificate>
#include <QTest>
#include <QThread>
#include <QUrlQuery>

using namespace kelam::baglanti;
using kelam::sinama::SahteTlsSunucusu;
using Yanit = SahteTlsSunucusu::Yanit;
using Istek = SahteTlsSunucusu::Istek;

Q_DECLARE_METATYPE(std::optional<Hata>)

namespace {

QMutex gunlukKilidi;
QStringList gunluk;
QtMessageHandler oncekiIsleyici = nullptr;

void gunlukYakala(QtMsgType tur, const QMessageLogContext& baglam, const QString& ileti)
{
    {
        QMutexLocker k(&gunlukKilidi);
        gunluk.append(ileti);
    }
    if (oncekiIsleyici)
        oncekiIsleyici(tur, baglam, ileti);
}

const QHostAddress YEREL_DONGU(QStringLiteral("127.0.0.1"));
const QHostAddress OZEL(QStringLiteral("10.0.0.1"));

const QByteArray PNG = QByteArray::fromHex("89504e470d0a1a0a0000000d4948445200000001000000010806000000") +
                       QByteArray(40, '\x01');
const QByteArray JPEG = QByteArray::fromHex("ffd8ffe000104a46494600010100000100010000") + QByteArray(40, '\x02');

Yanit html(const QByteArray& govde = "<html><body>yazi</body></html>")
{
    Yanit y;
    y.govde = govde;
    y.basliklar = {{"Content-Type", "text/html; charset=utf-8"}};
    return y;
}

Yanit yonlendir(const QByteArray& konum, int durum = 302)
{
    Yanit y;
    y.durum = durum;
    y.basliklar = {{"Location", konum}};
    return y;
}

Yanit durumlu(int durum)
{
    Yanit y;
    y.durum = durum;
    return y;
}

Yanit yanitsiz()
{
    Yanit y;
    y.yanitsiz = true;
    return y;
}

Yanit resim(const QByteArray& bayt, int gecikmeMs = 0)
{
    Yanit y;
    y.govde = bayt;
    y.basliklar = {{"Content-Type", "image/png"}};
    y.gecikmeMs = gecikmeMs;
    return y;
}

QByteArray crc32(const QByteArray& veri)
{
    quint32 c = 0xffffffffu;
    for (const char b : veri) {
        c ^= quint8(b);
        for (int k = 0; k < 8; ++k)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    c ^= 0xffffffffu;
    QByteArray s(4, 0);
    for (int i = 0; i < 4; ++i)
        s[i] = char((c >> (8 * i)) & 0xff);
    return s;
}

// qCompress'in zlib akışından gzip (RFC 1952): başlık + ham deflate + CRC32 + boy.
QByteArray gzip(const QByteArray& veri)
{
    const QByteArray z = qCompress(veri, 9).mid(4);   // 4 bayt Qt boyu
    const QByteArray ham = z.mid(2, z.size() - 6);     // 2 bayt zlib başlığı, 4 bayt adler32
    QByteArray boy(4, 0);
    for (int i = 0; i < 4; ++i)
        boy[i] = char((quint32(veri.size()) >> (8 * i)) & 0xff);
    return QByteArray::fromHex("1f8b0800000000000003") + ham + crc32(veri) + boy;
}

// Bir sınamanın sahte dünyası: sunucu, çözücü haritası, sayaçlı izin ve kanca.
struct Dunya {
    explicit Dunya(SahteTlsSunucusu::Isleyici isleyici, const QString& sertifika = QStringLiteral("ornek-test.crt"),
                   const QHostAddress& dinle = QHostAddress(QHostAddress::LocalHost))
        : sunucu(std::move(isleyici), sertifika, dinle)
    {
    }

    GuvenliIndirici::Ayarlar ayarlar()
    {
        GuvenliIndirici::Ayarlar a;
        a.cozucu = [this](const QString& ad) {
            const int sira = ++cozucuSayaci;
            if (sirali)
                return sirali(sira);
            if (ad == u"ornek.test" || ad == u"baska.test" || ad.endsWith(u".ornek.test"))
                return QList<QHostAddress>{YEREL_DONGU};
            if (ad == u"yerel.test")
                return QList<QHostAddress>{OZEL};
            if (ad == u"karisik.test")
                return QList<QHostAddress>{YEREL_DONGU, OZEL};
            return QList<QHostAddress>{};
        };
        a.izin = [this](const QHostAddress& ip) {
            ++izinSayaci;
            return ip == YEREL_DONGU || ipIzinli(ip);
        };
        a.baglan = [this](const Hedef& h) {
            kancaKayitlari.append(h);
            return Hedef{YEREL_DONGU, sunucu.kapi()};
        };
        const QList<QSslCertificate> kok =
            QSslCertificate::fromPath(SahteTlsSunucusu::veriYolu(QStringLiteral("sinama-kok.crt")));
        Q_ASSERT(kok.size() == 1);
        a.ekKokler = kok;
        a.surum = QStringLiteral("9.8.7");
        return a;
    }

    SahteTlsSunucusu sunucu;
    std::atomic<int> cozucuSayaci{0}, izinSayaci{0};   // çözücü çözüm havuzunda çalışır
    QList<Hedef> kancaKayitlari;
    std::function<QList<QHostAddress>(int)> sirali;   // verilirse çözücü çağrı sırasına göre yanıtlar
};

std::optional<Hata> sayfaHatasi(GuvenliIndirici& ind, const QUrl& adres, int* kod = nullptr, Iptal iptal = {})
{
    try {
        ind.sayfaIndir(adres, iptal);
    } catch (const IndirmeHatasi& h) {
        if (kod)
            *kod = h.httpKodu;
        return h.tur;
    }
    return std::nullopt;
}

const Iptal hic = [] { return false; };

} // namespace

class BaglantiIndiriciSinamasi : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        oncekiIsleyici = qInstallMessageHandler(gunlukYakala);
    }

    void sayfa_indirilir()
    {
        const QByteArray govde = "<html><body>\xfd\xf0\xfe yaz\xfd</body></html>";
        Dunya d([&](const Istek&) {
            Yanit y = html(govde);
            y.basliklar = {{"Content-Type", "text/html; charset=windows-1254"}};
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        const QUrl adres(QStringLiteral("https://ornek.test/yazi?a=1"));
        const IndirilenSayfa s = ind.sayfaIndir(adres, hic);
        QCOMPARE(s.govde, govde);
        QCOMPARE(s.kodlama, QStringLiteral("windows-1254"));
        QCOMPARE(s.sonAdres, adres);
        const QList<Istek> istekler = d.sunucu.istekler();
        QCOMPARE(istekler.size(), 1);
        const Istek& i = istekler.first();
        QCOMPARE(i.yontem, QByteArray("GET"));
        QCOMPARE(i.surum, QByteArray("HTTP/1.1"));   // yalnız HTTP/1.1 (B22)
        QCOMPARE(i.yol, QByteArray("/yazi?a=1"));
        QCOMPARE(i.basliklar.value("host"), QByteArray("ornek.test"));
        QVERIFY(i.basliklar.value("user-agent").contains("Okur/9.8.7"));
        QCOMPARE(i.basliklar.value("user-agent"), QByteArray("Mozilla/5.0 (compatible; Okur/9.8.7)"));
        QCOMPARE(i.basliklar.value("accept-language"), QByteArray("tr, en;q=0.8"));
        QCOMPARE(i.basliklar.value("accept"), QByteArray("text/html,application/xhtml+xml;q=0.9"));
        QVERIFY(!i.basliklar.contains("referer"));
        QVERIFY(!i.basliklar.contains("cookie"));
        QVERIFY(!i.basliklar.contains("authorization"));
        QCOMPARE(d.cozucuSayaci.load(), 1);
        QCOMPARE(d.kancaKayitlari, (QList<Hedef>{{YEREL_DONGU, 443}}));
    }

    void sertifika_ada_gore_dogrulanir()
    {
        {
            Dunya d([](const Istek&) { return html(); });
            GuvenliIndirici ind(d.ayarlar());
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::nullopt);
        }
        {
            Dunya d([](const Istek&) { return html(); });
            auto a = d.ayarlar();
            a.ekKokler.clear();
            GuvenliIndirici ind(a);
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::Sertifika));
            QVERIFY(d.sunucu.istekler().isEmpty());
        }
        {
            Dunya d([](const Istek&) { return html(); }, QStringLiteral("baska-test.crt"));
            GuvenliIndirici ind(d.ayarlar());
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::Sertifika));
            QVERIFY(d.sunucu.istekler().isEmpty());
            // Aynı sunucu kendi adıyla doğrulanır (bağlanılan IP değil, özgün ad sayılır).
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://baska.test/"))), std::nullopt);
        }
    }

    void http_reddedilir()
    {
        Dunya d([](const Istek&) { return html(); });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("http://ornek.test/"))), std::optional(Hata::HttpsDegil));
        QCOMPARE(d.sunucu.istekler().size(), 0);
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
        QCOMPARE(d.cozucuSayaci.load(), 0);
        QVERIFY(d.kancaKayitlari.isEmpty());
    }

    void yonlendirme_zinciri()
    {
        // /z<n>?son=<k>: n < k ise bir sonrakine (n == 2'de köken değişir: cdn.ornek.test), n == k ise sayfa.
        Dunya d([](const Istek& i) {
            const QUrl u(QString::fromLatin1("https://x" + i.yol));
            const QString yol = u.path();
            if (yol == u"/yok")
                return durumlu(302);
            if (yol == u"/httpye")
                return yonlendir("http://ornek.test/son");
            if (yol == u"/kullanici")
                return yonlendir("https://ornek.test@yerel.test/son");
            if (yol == u"/boskullanici")
                return yonlendir("https://@cdn.ornek.test/son");
            if (yol == u"/tersbolu")
                return yonlendir("https://cdn.ornek.test\\@yerel.test/son");
            if (yol == u"/a/goreli")
                return yonlendir("../b/c?d=1", 301);
            if (yol == u"/b/c")
                return html();
            if (yol.startsWith(u"/z")) {
                const int n = yol.mid(2).toInt();
                const int k = QUrlQuery(u).queryItemValue(QStringLiteral("son")).toInt();
                if (n >= k)
                    return html();
                const QByteArray sonraki = "/z" + QByteArray::number(n + 1) + "?son=" + QByteArray::number(k);
                return yonlendir(n == 2 ? "https://cdn.ornek.test" + sonraki : sonraki, n % 2 ? 307 : 302);
            }
            return durumlu(404);
        });
        GuvenliIndirici ind(d.ayarlar());
        const IndirilenSayfa s = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/z0?son=5")), hic);
        QCOMPARE(s.sonAdres, QUrl(QStringLiteral("https://cdn.ornek.test/z5?son=5")));
        QCOMPARE(d.sunucu.istekler().size(), 6);
        QCOMPARE(d.sunucu.istekler().at(3).basliklar.value("host"), QByteArray("cdn.ornek.test"));
        QCOMPARE(d.cozucuSayaci.load(), 6);

        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/z0?son=6"))),
                 std::optional(Hata::CokYonlendirme));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/httpye"))), std::optional(Hata::HttpsDegil));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/yok"))), std::optional(Hata::Ulasilamadi));
        // Location'ın yetki bölümünde @ ya da \ (B22).
        for (const char* yol : {"/kullanici", "/boskullanici", "/tersbolu"})
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test") + QLatin1StringView(yol))),
                     std::optional(Hata::AdresGecersiz));
        const IndirilenSayfa g = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/a/goreli")), hic);
        QCOMPARE(g.sonAdres, QUrl(QStringLiteral("https://ornek.test/b/c?d=1")));
        for (const Istek& i : d.sunucu.istekler())
            QVERIFY(i.yol != "/son");
    }

    void yonlendirmede_yerel_adres()
    {
        Dunya d([](const Istek& i) {
            if (i.yol == "/")
                return yonlendir("https://yerel.test/");
            return html();
        });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::YerelAdres));
        QCOMPARE(d.cozucuSayaci.load(), 2);
        QVERIFY(d.izinSayaci.load() >= 2);   // izin yerel.test'in adresiyle de çağrıldı
        QCOMPARE(d.kancaKayitlari.size(), 1);   // yalnız ilk sıçrama
        QCOMPARE(d.sunucu.baglantiSayisi(), 1);
        for (const Hedef& h : d.kancaKayitlari)
            QVERIFY(h.ip != OZEL);
    }

    void yeniden_baglama_yok()
    {
        Dunya d([](const Istek&) { return html(); });
        d.sirali = [](int sira) { return QList<QHostAddress>{sira == 1 ? YEREL_DONGU : OZEL}; };
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::nullopt);
        QCOMPARE(d.cozucuSayaci.load(), 1);
        QCOMPARE(d.kancaKayitlari, (QList<Hedef>{{YEREL_DONGU, 443}}));
        QCOMPARE(d.sunucu.istekler().size(), 1);
    }

    void karisik_dns_reddedilir()
    {
        Dunya d([](const Istek&) { return html(); });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://karisik.test/"))), std::optional(Hata::YerelAdres));
        QVERIFY(d.kancaKayitlari.isEmpty());
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
        // Çözülemeyen ad: ulaşılamadı.
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://bilinmeyen.test/"))), std::optional(Hata::Ulasilamadi));
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
    }

    void boyut_siniri()
    {
        const QByteArray altiMiB(6 * 1024 * 1024, 'x');
        const QByteArray sikisik = gzip(altiMiB);
        QVERIFY(sikisik.size() < 64 * 1024);
        Dunya d([&](const Istek& i) {
            Yanit y = html();
            if (i.yol == "/buyuk")
                y.akisBayt = SAYFA_AZAMI + 1;
            else if (i.yol == "/tam")
                y.akisBayt = SAYFA_AZAMI;
            else if (i.yol == "/cokbuyuk")
                y.akisBayt = 64 * 1024 * 1024;
            else if (i.yol == "/gzip") {
                y.govde = sikisik;
                y.basliklar.append(qMakePair(QByteArray("Content-Encoding"), QByteArray("gzip")));
            }
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/buyuk"))), std::optional(Hata::CokBuyuk));
        QVERIFY(ind.sonOkunan() > 0);
        QVERIFY2(ind.sonOkunan() <= SAYFA_AZAMI + 64 * 1024, qPrintable(QString::number(ind.sonOkunan())));
        // Sıkıştırma istenmez (Accept-Encoding: identity, sınır bizim); yine de sıkıştırılmış gelen yanıt açılmaz,
        // reddedilir (30 KiB → 6 MiB'lık gövde belleğe açılmaz).
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/gzip"))), std::optional(Hata::Ulasilamadi));
        QCOMPARE(ind.sonOkunan(), 0);
        for (const Istek& i : d.sunucu.istekler())
            QCOMPARE(i.basliklar.value("accept-encoding"), QByteArray("identity"));
        const IndirilenSayfa tam = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/tam")), hic);
        QCOMPARE(tam.govde.size(), SAYFA_AZAMI);
        // Sınır aşılınca indirme kesilir: sunucu 64 MiB'ın hepsini yazamaz.
        const qint64 once = d.sunucu.yazilanAkis();
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/cokbuyuk"))),
                 std::optional(Hata::CokBuyuk));
        QTest::qWait(300);
        const qint64 yazilan = d.sunucu.yazilanAkis() - once;
        QVERIFY2(yazilan < 16 * 1024 * 1024, qPrintable(QString::number(yazilan)));
    }

    // Ruling B31 (Android `tur_boy_sirasi` ile aynı satırlar): 2xx'te sıra kodlama → tür → boy. Büyük PDF (bildirilen
    // boylu ya da boysuz) HtmlDegil, büyük HTML (bildirilen ya da boysuz) CokBuyuk; tür ve bildirilen boy gövde
    // okunmadan karar verir.
    void tur_boy_sirasi()
    {
        const QByteArray buyuk(SAYFA_AZAMI + 1, 'a');
        Dunya d([&](const Istek& i) {
            Yanit y = html();
            if (i.yol.endsWith(".pdf"))
                y.basliklar = {{"Content-Type", "application/pdf"}};
            if (i.yol.startsWith("/parcali"))
                y.akisBayt = SAYFA_AZAMI + 1;
            else
                y.govde = buyuk;
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        constexpr qint64 MIB = 1024 * 1024;
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/buyuk.pdf"))), std::optional(Hata::HtmlDegil));
        QVERIFY2(ind.sonOkunan() < MIB, qPrintable(QString::number(ind.sonOkunan())));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/parcali.pdf"))), std::optional(Hata::HtmlDegil));
        QVERIFY2(ind.sonOkunan() < MIB, qPrintable(QString::number(ind.sonOkunan())));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/buyuk.html"))), std::optional(Hata::CokBuyuk));
        QVERIFY2(ind.sonOkunan() < MIB, qPrintable(QString::number(ind.sonOkunan())));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/parcali.html"))),
                 std::optional(Hata::CokBuyuk));
    }

    // Sonuç belli olunca yanıt hemen kesilir; gövdenin kalanı (bağlantıyı yeniden kullanmak için de) okunmaz. Sunucunun
    // 64 MiB'lık akışlardan yazabildiği bayt ölçülür (çekirdek tamponları payı: < 16 MiB).
    void sunucudan_okunan_sinirli()
    {
        constexpr qint64 AKIS = 64 * 1024 * 1024, PAY = 16 * 1024 * 1024;
        Dunya d([](const Istek& i) {
            Yanit y = html();
            y.akisBayt = AKIS;
            if (i.yol == "/tur") {
                y.basliklar = {{"Content-Type", "image/png"}};
            } else if (i.yol == "/durum") {
                y.durum = 500;
            } else if (i.yol == "/yon") {
                y.durum = 302;
                y.basliklar = {{"Location", "/kucuk"}};
            } else if (i.yol == "/kucuk") {
                y.akisBayt = -1;
            } else if (i.yol == "/gecersiz.png") {
                y.basliklar = {{"Content-Type", "image/png"}};   // gövde 'a'…: resim değil
            } else if (i.yol.startsWith("/buyuk")) {
                y.basliklar = {{"Content-Type", "image/png"}};
                y.akisBasi = PNG;
                if (i.yol.startsWith("/buyuk-t"))
                    y.akisBayt = 32 * 1024 * 1024;
            }
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        const auto olc = [&d](const std::function<void()>& is) {
            const qint64 once = d.sunucu.yazilanAkis();
            is();
            QTest::qWait(300);
            return d.sunucu.yazilanAkis() - once;
        };
        qint64 y = olc([&] {
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/tur"))), std::optional(Hata::HtmlDegil));
        });
        QVERIFY2(y < PAY, qPrintable(QString::number(y)));
        y = olc([&] {
            int kod = 0;
            QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/durum")), &kod),
                     std::optional(Hata::HttpHatasi));
            QCOMPARE(kod, 500);
        });
        QVERIFY2(y < PAY, qPrintable(QString::number(y)));
        y = olc([&] { QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/yon"))), std::nullopt); });
        QVERIFY2(y < PAY, qPrintable(QString::number(y)));
        y = olc([&] {
            const QList<ResimSonucu> s = ind.resimleriIndir({QUrl(QStringLiteral("https://ornek.test/gecersiz.png"))},
                                                            QUrl(QStringLiteral("https://ornek.test/")),
                                                            [](int, int) {}, hic);
            QCOMPARE(s.first().hata, std::optional(Hata::ResimGecersiz));
        });
        QVERIFY2(y < PAY, qPrintable(QString::number(y)));
        y = olc([&] {
            const QList<ResimSonucu> s = ind.resimleriIndir({QUrl(QStringLiteral("https://ornek.test/buyuk.png"))},
                                                            QUrl(QStringLiteral("https://ornek.test/")),
                                                            [](int, int) {}, hic);
            QCOMPARE(s.first().hata, std::optional(Hata::CokBuyuk));
        });
        QVERIFY2(y < RESIM_AZAMI + PAY, qPrintable(QString::number(y)));

        // Toplam sınırı: 8 × 32 MiB geçerli başlı resim, sınır 1 MiB → hepsi CokBuyuk, en çok o an sürenler istenir.
        auto a = d.ayarlar();
        a.resimToplamAzami = 1024 * 1024;
        GuvenliIndirici kucuk(a);
        const int istekOnce = int(d.sunucu.istekler().size());
        y = olc([&] {
            QList<QUrl> adresler;
            for (int i = 0; i < 8; ++i)
                adresler.append(QUrl(QStringLiteral("https://ornek.test/buyuk-t%1.png").arg(i)));
            const QList<ResimSonucu> s =
                kucuk.resimleriIndir(adresler, QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
            for (const ResimSonucu& r : s)
                QCOMPARE(r.hata, std::optional(Hata::CokBuyuk));
        });
        const int istek = int(d.sunucu.istekler().size()) - istekOnce;
        QVERIFY2(istek <= ESZAMANLI_RESIM, qPrintable(QString::number(istek)));
        QVERIFY2(y < 3 * PAY, qPrintable(QString::number(y)));
    }

    void tur_denetimi()
    {
        Dunya d([](const Istek& i) {
            Yanit y = html();
            if (i.yol == "/png")
                y.basliklar = {{"Content-Type", "image/png"}};
            else if (i.yol == "/xhtml")
                y.basliklar = {{"Content-Type", "application/xhtml+xml"}};
            else if (i.yol == "/yok")
                y.basliklar = {};
            else if (i.yol == "/buyukharf")
                y.basliklar = {{"Content-Type", "Text/HTML; Charset=\"ISO-8859-9\""}};
            else if (i.yol == "/kotukodlama")
                y.basliklar = {{"Content-Type", "text/html; charset=a b"}};
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/png"))), std::optional(Hata::HtmlDegil));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/yok"))), std::optional(Hata::HtmlDegil));
        const IndirilenSayfa x = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/xhtml")), hic);
        QCOMPARE(x.kodlama, QString());
        const IndirilenSayfa b = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/buyukharf")), hic);
        QCOMPARE(b.kodlama, QStringLiteral("ISO-8859-9"));
        const IndirilenSayfa k = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/kotukodlama")), hic);
        QCOMPARE(k.kodlama, QString());
    }

    void http_durumlari_data()
    {
        QTest::addColumn<int>("durum");
        QTest::addColumn<std::optional<Hata>>("hata");
        QTest::addColumn<int>("kod");
        QTest::newRow("401") << 401 << std::optional(Hata::GirisGerekli) << 401;
        QTest::newRow("403") << 403 << std::optional(Hata::GirisGerekli) << 403;
        QTest::newRow("404") << 404 << std::optional(Hata::Bulunamadi) << 404;
        QTest::newRow("410") << 410 << std::optional(Hata::Bulunamadi) << 410;
        QTest::newRow("500") << 500 << std::optional(Hata::HttpHatasi) << 500;
        QTest::newRow("418") << 418 << std::optional(Hata::HttpHatasi) << 418;
    }
    void http_durumlari()
    {
        QFETCH(int, durum);
        QFETCH(std::optional<Hata>, hata);
        QFETCH(int, kod);
        Dunya d([durum](const Istek&) {
            Yanit y = html("hata");
            y.durum = durum;
            if (durum == 401)
                y.basliklar.append(qMakePair(QByteArray("WWW-Authenticate"), QByteArray("Basic realm=\"x\"")));
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        int alinan = 0;
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")), &alinan), hata);
        QCOMPARE(alinan, kod);
        QCOMPARE(d.sunucu.istekler().size(), 1);
    }

    void zaman_asimi()
    {
        Dunya d([](const Istek&) { return yanitsiz(); });
        auto a = d.ayarlar();
        a.sayfaMs = 300;
        GuvenliIndirici ind(a);
        QElapsedTimer t;
        t.start();
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::ZamanAsimi));
        QVERIFY2(t.elapsed() < 8000, qPrintable(QString::number(t.elapsed())));
    }

    void iptal()
    {
        Dunya d([](const Istek&) {
            Yanit y = html();
            y.gecikmeMs = 10000;
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        QElapsedTimer t;
        t.start();
        const Iptal iptal = [&t] { return t.elapsed() > 100; };
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")), nullptr, iptal),
                 std::optional(Hata::Iptal));
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        // Başlamadan iptal: istek gitmez.
        const int once = d.sunucu.baglantiSayisi();
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")), nullptr, [] { return true; }),
                 std::optional(Hata::Iptal));
        QCOMPARE(d.sunucu.baglantiSayisi(), once);
    }

    // Gövde ortasında kopan bağlantı kullanıcı iptali değildir: ağ hatası (iletili), Iptal (sessiz) değil.
    void kopan_baglanti_iptal_degil()
    {
        Dunya d([](const Istek& i) {
            Yanit y = i.yol == "/r.png" ? resim(PNG + QByteArray(100000, '\x05')) : html(QByteArray(100000, 'h'));
            y.kopmaBayt = 50000;
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        const auto h = sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")));
        QCOMPARE(h, std::optional(Hata::Ulasilamadi));
        QVERIFY(!hataMetni(*h).isEmpty());
        const QList<ResimSonucu> s = ind.resimleriIndir({QUrl(QStringLiteral("https://ornek.test/r.png"))},
                                                        QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QCOMPARE(s.first().hata, std::optional(Hata::Ulasilamadi));
        QVERIFY(s.first().bayt.isEmpty());
    }

    void cerez_gonderilmez()
    {
        Dunya d([](const Istek& i) {
            if (i.yol == "/") {
                Yanit y = yonlendir("/iki");
                y.basliklar.append(qMakePair(QByteArray("Set-Cookie"), QByteArray("a=b; Path=/")));
                return y;
            }
            Yanit y = html();
            y.basliklar.append(qMakePair(QByteArray("Set-Cookie"), QByteArray("c=d; Path=/")));
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::nullopt);
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/iki"))), std::nullopt);
        const QList<Istek> istekler = d.sunucu.istekler();
        QCOMPARE(istekler.size(), 3);
        for (const Istek& i : istekler)
            QVERIFY(!i.basliklar.contains("cookie"));
    }

    void vekil_kullanilmaz()
    {
        Dunya d([](const Istek&) { return html(); });
        // Uygulama vekili, sistem yapılandırması ve ortam vekili (B21): hiçbiri kullanılmaz.
        const QNetworkProxy onceki = QNetworkProxy::applicationProxy();
        const QByteArray oncekiOrtam = qgetenv("https_proxy"), oncekiOrtamB = qgetenv("HTTPS_PROXY");
        std::optional<Hata> h1, h2;
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("192.0.2.1"), 9));
        {
            GuvenliIndirici ind(d.ayarlar());
            h1 = sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")));
        }
        QNetworkProxy::setApplicationProxy(onceki);
        qputenv("https_proxy", "http://192.0.2.1:9");
        qputenv("HTTPS_PROXY", "http://192.0.2.1:9");
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        {
            GuvenliIndirici ind(d.ayarlar());
            h2 = sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")));
        }
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(onceki);
        const auto geriKoy = [](const char* ad, const QByteArray& deger) {
            if (deger.isNull())
                qunsetenv(ad);
            else
                qputenv(ad, deger);
        };
        geriKoy("https_proxy", oncekiOrtam);
        geriKoy("HTTPS_PROXY", oncekiOrtamB);
        QCOMPARE(h1, std::nullopt);
        QCOMPARE(h2, std::nullopt);
        QCOMPARE(d.sunucu.istekler().size(), 2);
    }

    void resimler()
    {
        Dunya d([](const Istek& i) {
            if (i.yol == "/r1.png")
                return resim(PNG, 150);
            if (i.yol == "/r2.jpg")
                return resim(JPEG, 150);
            if (i.yol == "/r3.svg")
                return resim("<svg xmlns=\"http://www.w3.org/2000/svg\"></svg>", 150);
            if (i.yol == "/r4.png") {
                Yanit y = resim({}, 150);
                y.akisBayt = RESIM_AZAMI + 1;
                y.akisBasi = PNG;   // geçerli başlı, ama büyük
                return y;
            }
            if (i.yol == "/r5.png")
                {
                Yanit y = durumlu(404);
                y.govde = "yok";
                y.gecikmeMs = 150;
                return y;
            }
            Yanit y = html("<!DOCTYPE html><html></html>");
            y.gecikmeMs = 150;
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        const QList<QUrl> adresler = {
            QUrl(QStringLiteral("https://ornek.test/r1.png")), QUrl(QStringLiteral("https://ornek.test/r2.jpg")),
            QUrl(QStringLiteral("https://ornek.test/r3.svg")), QUrl(QStringLiteral("https://ornek.test/r4.png")),
            QUrl(QStringLiteral("https://ornek.test/r5.png")), QUrl(QStringLiteral("/r6.png")),
        };
        QList<QPair<int, int>> ilerleme;
        const QList<ResimSonucu> s = ind.resimleriIndir(
            adresler, QUrl(QStringLiteral("https://ornek.test/yazi/bir?x=1")),
            [&](int bitti, int toplam) { ilerleme.append({bitti, toplam}); }, hic);
        QCOMPARE(s.size(), 6);
        for (int i = 0; i < 6; ++i)
            QCOMPARE(s[i].adres, adresler[i]);
        QCOMPARE(s[0].hata, std::nullopt);
        QCOMPARE(s[0].tur, QStringLiteral("png"));
        QCOMPARE(s[0].bayt, PNG);
        QCOMPARE(s[1].hata, std::nullopt);
        QCOMPARE(s[1].tur, QStringLiteral("jpg"));
        QCOMPARE(s[1].bayt, JPEG);
        QCOMPARE(s[2].hata, std::optional(Hata::ResimGecersiz));
        QVERIFY(s[2].bayt.isEmpty());
        QCOMPARE(s[3].hata, std::optional(Hata::CokBuyuk));
        QCOMPARE(s[4].hata, std::optional(Hata::Bulunamadi));
        QCOMPARE(s[5].hata, std::optional(Hata::ResimGecersiz));
        QCOMPARE(ilerleme.size(), 6);
        QCOMPARE(ilerleme.last(), qMakePair(6, 6));
        const QList<Istek> istekler = d.sunucu.istekler();
        QCOMPARE(istekler.size(), 6);
        for (const Istek& i : istekler) {
            QCOMPARE(i.basliklar.value("referer"), QByteArray("https://ornek.test/"));
            QCOMPARE(i.basliklar.value("host"), QByteArray("ornek.test"));
            QVERIFY(!i.basliklar.value("accept").contains("avif"));
            QVERIFY(!i.basliklar.value("accept").contains("svg"));
            QCOMPARE(i.basliklar.value("accept"), QByteArray("image/webp,image/png,image/jpeg,image/gif;q=0.9"));
            QVERIFY(!i.basliklar.contains("cookie"));
        }
        QVERIFY2(d.sunucu.enCokEszamanli() <= ESZAMANLI_RESIM, qPrintable(QString::number(d.sunucu.enCokEszamanli())));
        QVERIFY2(d.sunucu.enCokEszamanli() >= 2, qPrintable(QString::number(d.sunucu.enCokEszamanli())));
    }

    void resim_toplam_siniri()
    {
        Dunya d([](const Istek&) { return resim(PNG + QByteArray(1000 - PNG.size(), '\x03'), 50); });
        auto a = d.ayarlar();
        a.resimToplamAzami = 2500;
        GuvenliIndirici ind(a);
        QList<QUrl> adresler;
        for (int i = 0; i < 8; ++i)
            adresler.append(QUrl(QStringLiteral("https://ornek.test/t%1.png").arg(i)));
        const QList<ResimSonucu> s = ind.resimleriIndir(adresler, QUrl(QStringLiteral("https://ornek.test/")),
                                                        [](int, int) {}, hic);
        QCOMPARE(s.size(), 8);
        int tamam = 0;
        qint64 toplam = 0;
        for (const ResimSonucu& r : s) {
            if (!r.hata) {
                ++tamam;
                toplam += r.bayt.size();
            } else {
                QCOMPARE(r.hata, std::optional(Hata::CokBuyuk));
            }
        }
        QVERIFY2(tamam <= 2, qPrintable(QString::number(tamam)));
        QVERIFY(toplam <= 2500);
        QVERIFY(d.sunucu.istekler().size() < 8);
    }

    // B24: başarısız/geçersiz resimlerin baytları da toplamdan düşülmez; dolunca kalanlar istek atılmadan CokBuyuk.
    void resim_toplami_gecersizleri_sayar()
    {
        constexpr int BOY = 3000, SINIR = 10000, SAYI = 20;
        Dunya d([](const Istek&) { return html(QByteArray(BOY, 'h')); });   // hepsi geçersiz (HTML)
        auto a = d.ayarlar();
        a.resimToplamAzami = SINIR;
        GuvenliIndirici ind(a);
        QList<QUrl> adresler;
        for (int i = 0; i < SAYI; ++i)
            adresler.append(QUrl(QStringLiteral("https://ornek.test/g%1.png").arg(i)));
        const QList<ResimSonucu> s = ind.resimleriIndir(adresler, QUrl(QStringLiteral("https://ornek.test/")),
                                                        [](int, int) {}, hic);
        QCOMPARE(s.size(), SAYI);
        int gecersiz = 0, buyuk = 0;
        for (const ResimSonucu& r : s) {
            QVERIFY(r.hata.has_value());
            gecersiz += r.hata == Hata::ResimGecersiz;
            buyuk += r.hata == Hata::CokBuyuk;
        }
        QCOMPARE(gecersiz + buyuk, SAYI);
        // Tamamı okunabilen geçersiz resimlerin toplamı sınırı aşamaz: en çok SINIR / BOY.
        QVERIFY2(gecersiz <= SINIR / BOY, qPrintable(QString::number(gecersiz)));
        QVERIFY(buyuk >= SAYI - SINIR / BOY);
        // Sınır dolunca yeni istek gitmez: yalnız o an sürenler (en çok ESZAMANLI_RESIM) fazladan istenmiş olabilir.
        const int istek = int(d.sunucu.istekler().size());
        QVERIFY2(istek <= SINIR / BOY + 1 + ESZAMANLI_RESIM, qPrintable(QString::number(istek)));
        QVERIFY(s.last().hata == Hata::CokBuyuk);
    }

    void resim_sayisi()
    {
        Dunya d([](const Istek&) { return resim(PNG); });
        GuvenliIndirici ind(d.ayarlar());
        QList<QUrl> adresler;
        for (int i = 0; i < 101; ++i)
            adresler.append(QUrl(QStringLiteral("https://ornek.test/s%1.png").arg(i)));
        int sonBitti = 0, sonToplam = 0;
        const QList<ResimSonucu> s = ind.resimleriIndir(
            adresler, QUrl(QStringLiteral("https://ornek.test/")),
            [&](int bitti, int toplam) {
                sonBitti = bitti;
                sonToplam = toplam;
            },
            hic);
        QCOMPARE(s.size(), RESIM_SAYI_AZAMI);
        QCOMPARE(d.sunucu.istekler().size(), RESIM_SAYI_AZAMI);
        QCOMPARE(sonBitti, 100);
        QCOMPARE(sonToplam, 100);
        for (const Istek& i : d.sunucu.istekler())
            QVERIFY(i.yol != "/s100.png");
        for (const ResimSonucu& r : s)
            QCOMPARE(r.hata, std::nullopt);
    }

    void resim_iptal()
    {
        Dunya d([](const Istek&) { return resim(PNG, 10000); });
        GuvenliIndirici ind(d.ayarlar());
        QElapsedTimer t;
        t.start();
        bool atti = false;
        try {
            ind.resimleriIndir({QUrl(QStringLiteral("https://ornek.test/a.png"))},
                               QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {},
                               [&t] { return t.elapsed() > 100; });
        } catch (const IndirmeHatasi& h) {
            atti = h.tur == Hata::Iptal;
        }
        QVERIFY(atti);
        QVERIFY(t.elapsed() < 2000);
    }

    void resim_zaman_asimi()
    {
        Dunya d([](const Istek& i) {
            if (i.yol == "/yavas.png")
                return yanitsiz();
            return resim(PNG);
        });
        auto a = d.ayarlar();
        a.resimMs = 1500;   // hızlı resim yüklü makinede de bu sürede biter; yavaş olan hiç yanıt vermez
        GuvenliIndirici ind(a);
        QElapsedTimer t;
        t.start();
        const QList<ResimSonucu> s = ind.resimleriIndir(
            {QUrl(QStringLiteral("https://ornek.test/yavas.png")), QUrl(QStringLiteral("https://ornek.test/a.png"))},
            QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QCOMPARE(s[0].hata, std::optional(Hata::ZamanAsimi));
        QCOMPARE(s[1].hata, std::nullopt);
        QVERIFY(t.elapsed() < 8000);
    }

    // Genel indirme süresi: süren resimler kesilir, başlamamışlar istek atılmadan ZamanAsimi.
    void indirme_suresi()
    {
        Dunya d([](const Istek&) { return yanitsiz(); });
        auto a = d.ayarlar();
        a.indirmeMs = 500;
        GuvenliIndirici ind(a);
        QList<QUrl> adresler;
        for (int i = 0; i < 8; ++i)
            adresler.append(QUrl(QStringLiteral("https://ornek.test/i%1.png").arg(i)));
        QElapsedTimer t;
        t.start();
        const QList<ResimSonucu> s =
            ind.resimleriIndir(adresler, QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QVERIFY2(t.elapsed() < 8000, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(s.size(), 8);
        for (const ResimSonucu& r : s)
            QCOMPARE(r.hata, std::optional(Hata::ZamanAsimi));
        QVERIFY2(d.sunucu.istekler().size() <= ESZAMANLI_RESIM, qPrintable(QString::number(d.sunucu.istekler().size())));
    }

    // I1: çözüm çağıranın iş parçacığını tutmaz; iptal ve süreler çözüm sürerken de işler, geç dönen sonuç atılır.
    void yavas_cozumde_sure()
    {
        Dunya d([](const Istek&) { return html(); });
        auto a = d.ayarlar();
        auto dur = std::make_shared<QSemaphore>();
        a.cozucu = [dur](const QString&) {
            dur->tryAcquire(1, 10000);
            return QList<QHostAddress>{YEREL_DONGU};
        };
        a.sayfaMs = 300;
        GuvenliIndirici ind(a);
        QElapsedTimer t;
        t.start();
        const auto h = sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")));
        const qint64 gecen = t.elapsed();
        dur->release(10);
        QCOMPARE(h, std::optional(Hata::ZamanAsimi));
        QVERIFY2(gecen < 2000, qPrintable(QString::number(gecen)));
        QTest::qWait(100);
        QVERIFY(d.kancaKayitlari.isEmpty());   // geç dönen çözüm bağlantıya dönüşmez
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
    }

    void yavas_cozumde_iptal()
    {
        Dunya d([](const Istek&) { return html(); });
        auto a = d.ayarlar();
        auto dur = std::make_shared<QSemaphore>();
        a.cozucu = [dur](const QString&) {
            dur->tryAcquire(1, 10000);
            return QList<QHostAddress>{YEREL_DONGU};
        };
        GuvenliIndirici ind(a);
        QElapsedTimer t;
        t.start();
        const auto h = sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")), nullptr,
                                   [&t] { return t.elapsed() > 100; });
        const qint64 gecen = t.elapsed();
        dur->release(10);
        QCOMPARE(h, std::optional(Hata::Iptal));
        QVERIFY2(gecen < 1000, qPrintable(QString::number(gecen)));
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
    }

    void yavas_cozumlu_resim_obur_resimleri_bekletmez()
    {
        Dunya d([](const Istek&) { return resim(PNG); });
        auto a = d.ayarlar();
        // İki bölümün çözümü ayrı ayrı bırakılır: tek semaforda ilk çözüm için verilen izni ikinci bölümünki kapabilirdi.
        auto dur = std::make_shared<QSemaphore>();
        auto durIptal = std::make_shared<QSemaphore>();
        a.cozucu = [dur, durIptal](const QString& ad) {
            if (ad == u"yavas.test")
                dur->tryAcquire(1, 10000);
            else if (ad == u"yavas-iptal.test")
                durIptal->tryAcquire(1, 10000);
            return QList<QHostAddress>{YEREL_DONGU};
        };
        a.resimMs = 1500;
        GuvenliIndirici ind(a);
        QElapsedTimer t;
        t.start();
        QList<int> bitisler;
        const QList<ResimSonucu> s = ind.resimleriIndir(
            {QUrl(QStringLiteral("https://yavas.test/y.png")), QUrl(QStringLiteral("https://ornek.test/a.png")),
             QUrl(QStringLiteral("https://ornek.test/b.png")), QUrl(QStringLiteral("https://ornek.test/c.png"))},
            QUrl(QStringLiteral("https://ornek.test/")), [&](int, int) { bitisler.append(int(t.elapsed())); }, hic);
        const qint64 gecen = t.elapsed();
        dur->release(1);   // geç dönen çözüm atılır; ikinci bölümü etkilemez
        QCOMPARE(s[0].hata, std::optional(Hata::ZamanAsimi));
        QCOMPARE(s[1].hata, std::nullopt);
        QCOMPARE(s[2].hata, std::nullopt);
        QCOMPARE(s[3].hata, std::nullopt);
        QVERIFY2(gecen < 5000, qPrintable(QString::number(gecen)));
        QCOMPARE(bitisler.size(), 4);
        QVERIFY2(bitisler[0] < 1400, qPrintable(QString::number(bitisler[0])));   // hızlılar yavaşı beklemedi
        // Resimlerde de iptal çözüm sürerken işler.
        QElapsedTimer t2;
        t2.start();
        bool iptalEdildi = false;
        try {
            ind.resimleriIndir({QUrl(QStringLiteral("https://yavas-iptal.test/z.png"))}, QUrl(QStringLiteral("https://ornek.test/")),
                               [](int, int) {}, [&t2] { return t2.elapsed() > 100; });
        } catch (const IndirmeHatasi& h) {
            iptalEdildi = h.tur == Hata::Iptal;
        }
        durIptal->release(1);
        QVERIFY(iptalEdildi);
        QVERIFY2(t2.elapsed() < 1000, qPrintable(QString::number(t2.elapsed())));
    }

    // M1: 2xx yanıtta bozuk çerçeve ve kopuş yarım gövdeyi başarı saydırmaz. (Qt 6.10 onaltılık olmayan boy satırını
    // 0, yani son parça okuyor; ProtocolFailure'ı sahte sunucudan üretemedik. 200 ve üstü kodlu hataların Ag sayılması
    // savunma amaçlı, bu sınama yalnız kopuşlu yolu tutar.)
    void bozuk_cerceve_basari_degil()
    {
        Dunya d([](const Istek& i) {
            Yanit y = i.yol == "/r.png" ? resim(PNG + QByteArray(40000, '\x06')) : html(QByteArray(40000, 'h'));
            y.bozukParca = true;
            return y;
        });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::Ulasilamadi));
        const QList<ResimSonucu> s = ind.resimleriIndir({QUrl(QStringLiteral("https://ornek.test/r.png"))},
                                                        QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QCOMPARE(s.first().hata, std::optional(Hata::Ulasilamadi));
    }

    // M2: sertifika dışı TLS hatası (karşı taraf TLS konuşmuyor) Sertifika değil, Ulasilamadi.
    void tls_hatasi_sertifika_degil()
    {
        Dunya d([](const Istek&) { return html(); });
        d.sunucu.tlsiKapat(true);
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::Ulasilamadi));
        QVERIFY(d.sunucu.baglantiSayisi() >= 1);
    }

    // M5: bildirilen Content-Length sınırın üstündeyse gövde okunmaz; resimde toplam bütçe harcanmaz.
    void bildirilen_boy_siniri()
    {
        const QByteArray buyukSayfa(SAYFA_AZAMI + 1, 'h');
        const QByteArray buyukResim = PNG + QByteArray(RESIM_AZAMI + 1 - PNG.size(), '\x07');
        Dunya d([&](const Istek& i) {
            if (i.yol == "/buyuk.png")
                return resim(buyukResim);
            if (i.yol == "/kucuk.png")
                return resim(PNG);
            return html(buyukSayfa);
        });
        auto a = d.ayarlar();
        a.resimToplamAzami = 1024 * 1024;
        GuvenliIndirici ind(a);
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::CokBuyuk));
        QCOMPARE(ind.sonOkunan(), 0);
        const QList<ResimSonucu> s = ind.resimleriIndir(
            {QUrl(QStringLiteral("https://ornek.test/buyuk.png")), QUrl(QStringLiteral("https://ornek.test/kucuk.png"))},
            QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QCOMPARE(s[0].hata, std::optional(Hata::CokBuyuk));
        QCOMPARE(s[1].hata, std::nullopt);   // 1 MiB'lık bütçe büyük resme harcanmadı
    }

    // Görev 5 yeniden denetimi N3 (M4 / B24): toplamı aşan parça da sayılır; o an süren resimler sonraki okumalarında
    // CokBuyuk olur (boşluğa sığan küçük resim de bitmez), yeni istek atılmaz.
    void resim_toplami_suren_resimleri_de_keser()
    {
        constexpr int SINIR = 20000;
        Dunya d([](const Istek& i) {
            if (i.yol == "/a.png")
                return resim(PNG + QByteArray(SINIR + 1 - PNG.size(), '\x08'));   // tek başına sınırı 1 bayt aşar
            return resim(PNG, i.yol == "/e.png" || i.yol == "/f.png" ? 0 : 3000);  // b–d: a bitince yanıt verir
        });
        auto a = d.ayarlar();
        a.resimToplamAzami = SINIR;
        GuvenliIndirici ind(a);
        QList<QUrl> adresler;
        for (const char* ad : {"a", "b", "c", "d", "e", "f"})
            adresler.append(QUrl(QStringLiteral("https://ornek.test/%1.png").arg(QLatin1String(ad))));
        const QList<ResimSonucu> s =
            ind.resimleriIndir(adresler, QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QCOMPARE(s.size(), 6);
        for (const ResimSonucu& r : s)
            QCOMPARE(r.hata, std::optional(Hata::CokBuyuk));
        QCOMPARE(d.sunucu.istekler().size(), ESZAMANLI_RESIM);   // e ve f hiç istenmedi
    }

    // N2: çözüm sürerken toplam dolarsa çözüm bitince bağlantı kurulmaz (kanca çağrılmaz), resim CokBuyuk.
    void toplam_dolunca_cozulen_resim_istenmez()
    {
        constexpr int SINIR = 20000;
        Dunya d([](const Istek&) { return resim(PNG + QByteArray(SINIR + 1 - PNG.size(), '\x09')); });
        auto a = d.ayarlar();
        auto aBitti = std::make_shared<QSemaphore>();
        a.cozucu = [aBitti](const QString& ad) {
            if (ad == u"yavas.test")
                aBitti->tryAcquire(1, 10000);   // ornek.test'teki resim toplamı aşıp bitene dek (ilerleme) çözülmez
            return QList<QHostAddress>{YEREL_DONGU};
        };
        a.resimToplamAzami = SINIR;
        GuvenliIndirici ind(a);
        const QList<ResimSonucu> s = ind.resimleriIndir(
            {QUrl(QStringLiteral("https://ornek.test/a.png")), QUrl(QStringLiteral("https://yavas.test/b.png"))},
            QUrl(QStringLiteral("https://ornek.test/")), [aBitti](int, int) { aBitti->release(); }, hic);
        QCOMPARE(s[0].hata, std::optional(Hata::CokBuyuk));
        QCOMPARE(s[1].hata, std::optional(Hata::CokBuyuk));
        QCOMPARE(d.kancaKayitlari.size(), 1);   // yalnız a için bağlanıldı
        QCOMPARE(d.sunucu.istekler().size(), 1);
    }

    // N1: vazgeçilen çözüm kuyrukta beklerken sorgu yapmadan düşer. Havuzun 4 iş parçacığı bekleyen çözümlerle doludur;
    // kuyruğa giren sayfa çözümü iptal edilir; havuz boşalınca çözücü 5. kez çağrılmaz.
    void vazgecilen_cozum_kuyrukta_sorgu_yapmaz()
    {
        Dunya d([](const Istek&) { return resim(PNG); });
        auto a = d.ayarlar();
        auto dur = std::make_shared<QSemaphore>();
        auto cagri = std::make_shared<std::atomic<int>>(0);
        a.cozucu = [dur, cagri](const QString&) {
            ++*cagri;
            dur->tryAcquire(1, 10000);
            return QList<QHostAddress>{YEREL_DONGU};
        };
        // Havuzu tek resimleriIndir çağrısıyla doldurabilmek için havuz, eşzamanlı resim sayısını aşmamalı.
        static_assert(COZUM_HAVUZU_AZAMI <= ESZAMANLI_RESIM);
        GuvenliIndirici resimci(a), sayfaci(a);
        std::atomic<bool> resimIptal{false};
        QThread* arka = QThread::create([&] {
            QList<QUrl> adresler;
            for (int i = 0; i < COZUM_HAVUZU_AZAMI; ++i)
                adresler.append(QUrl(QStringLiteral("https://dolu%1.test/r.png").arg(i)));
            try {
                resimci.resimleriIndir(adresler, QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {},
                                       [&resimIptal] { return resimIptal.load(); });
            } catch (const IndirmeHatasi&) {
            }
        });
        arka->start();
        QTRY_COMPARE(cagri->load(), COZUM_HAVUZU_AZAMI);   // havuzun bütün iş parçacıkları çözücüde bekliyor
        QElapsedTimer t;
        t.start();
        QCOMPARE(sayfaHatasi(sayfaci, QUrl(QStringLiteral("https://ornek.test/")), nullptr,
                             [&t] { return t.elapsed() > 100; }),
                 std::optional(Hata::Iptal));
        resimIptal = true;
        QVERIFY(arka->wait(5000));
        delete arka;
        dur->release(100);
        QTest::qWait(500);
        QCOMPARE(cagri->load(), COZUM_HAVUZU_AZAMI);
    }

    // M6: geçersiz ya da http(s) dışı Location → AdresGecersiz; boş Location → Ulasilamadi (iki istemcide aynı).
    void yonlendirme_konum_esligi_data()
    {
        QTest::addColumn<QByteArray>("konum");
        QTest::addColumn<std::optional<Hata>>("hata");
        QTest::newRow("ftp") << QByteArray("ftp://ornek.test/a") << std::optional(Hata::AdresGecersiz);
        QTest::newRow("geçersiz") << QByteArray("https://[::1/a") << std::optional(Hata::AdresGecersiz);
        QTest::newRow("javascript") << QByteArray("javascript:alert(1)") << std::optional(Hata::AdresGecersiz);
        QTest::newRow("boş") << QByteArray(" ") << std::optional(Hata::Ulasilamadi);
    }
    void yonlendirme_konum_esligi()
    {
        QFETCH(QByteArray, konum);
        QFETCH(std::optional<Hata>, hata);
        Dunya d([konum](const Istek&) { return yonlendir(konum); });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), hata);
        QCOMPARE(d.sunucu.istekler().size(), 1);
    }

    // M7: IPv6 hedef: istek adresi köşeli ayraçlı IPv6, Host ve sertifika özgün ad.
    void ipv6_hedef()
    {
        Dunya d([](const Istek&) { return html(); }, QStringLiteral("ornek-test.crt"),
                QHostAddress(QHostAddress::LocalHostIPv6));
        if (d.sunucu.kapi() == 0)
            QSKIP("::1 dinlenemiyor (IPv6 yok)");
        const QHostAddress v6(QStringLiteral("::1"));
        auto a = d.ayarlar();
        a.cozucu = [v6](const QString&) { return QList<QHostAddress>{v6}; };
        a.izin = [v6](const QHostAddress& ip) { return ip == v6; };
        const quint16 kapi = d.sunucu.kapi();
        QList<Hedef> kayit;
        a.baglan = [&kayit, kapi](const Hedef& h) {
            kayit.append(h);
            return Hedef{h.ip, kapi};
        };
        GuvenliIndirici ind(a);
        const IndirilenSayfa s = ind.sayfaIndir(QUrl(QStringLiteral("https://ornek.test/v6?a=1")), hic);
        QCOMPARE(s.sonAdres, QUrl(QStringLiteral("https://ornek.test/v6?a=1")));
        QCOMPARE(kayit, (QList<Hedef>{{v6, 443}}));
        QCOMPARE(d.sunucu.istekler().size(), 1);
        QCOMPARE(d.sunucu.istekler().first().basliklar.value("host"), QByteArray("ornek.test"));
        QCOMPARE(d.sunucu.istekler().first().yol, QByteArray("/v6?a=1"));
    }

    void kanca_denetimden_sonra()
    {
        Dunya d([](const Istek&) { return html(); });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test:8443/"))), std::optional(Hata::AdresGecersiz));
        QCOMPARE(d.cozucuSayaci.load(), 0);
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://yerel.test/"))), std::optional(Hata::YerelAdres));
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://karisik.test/"))), std::optional(Hata::YerelAdres));
        QVERIFY(d.kancaKayitlari.isEmpty());
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
        // Başarılı istekte de kanca yalnız 443 ve izinli IP ile çağrılır.
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test:443/"))), std::nullopt);
        QCOMPARE(d.kancaKayitlari.size(), 1);
        for (const Hedef& h : d.kancaKayitlari) {
            QCOMPARE(h.kapi, quint16(443));
            QVERIFY(h.ip == YEREL_DONGU || ipIzinli(h.ip));
        }
    }

    void varsayilan_ayarlar_uretim()
    {
        const GuvenliIndirici::Ayarlar a{};
        const Hedef h{QHostAddress(QStringLiteral("1.2.3.4")), 443};
        QVERIFY(a.baglan);
        QCOMPARE(a.baglan(h), h);
        QVERIFY(a.ekKokler.isEmpty());
        QVERIFY(a.cozucu);
        QVERIFY(a.izin);
        QCOMPARE(a.baglantiMs, BAGLANTI_SURESI_MS);
        QCOMPARE(a.sayfaMs, SAYFA_SURESI_MS);
        QCOMPARE(a.resimMs, RESIM_SURESI_MS);
        QCOMPARE(a.indirmeMs, INDIRME_SURESI_MS);
        QCOMPARE(a.resimToplamAzami, RESIM_TOPLAM_AZAMI);
    }

    void varsayilan_izin_loopback_reddeder()
    {
        const GuvenliIndirici::Ayarlar v{};
        for (const char* yasak : {"127.0.0.1", "::1", "10.0.0.1", "100.64.0.1", "::ffff:127.0.0.1"})
            QVERIFY2(!v.izin(QHostAddress(QString::fromLatin1(yasak))), yasak);
        QVERIFY(v.izin(QHostAddress(QStringLiteral("8.8.8.8"))));

        Dunya d([](const Istek&) { return html(); });
        auto a = d.ayarlar();
        a.izin = GuvenliIndirici::Ayarlar{}.izin;
        GuvenliIndirici ind(a);
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::YerelAdres));
        QVERIFY(d.kancaKayitlari.isEmpty());
        QCOMPARE(d.sunucu.baglantiSayisi(), 0);
    }

    // Çözücünün döndürdüğü 16 baytlık IPv6 biçimleri (gömülü IPv4 dahil) varsayılan izinle ham baytlar üzerinden
    // denetlenir: eşlemeli, uyumlu, NAT64, 6to4, Teredo, SIIT → YerelAdres ve bağlantı yok; eşlemeli genel adres
    // izinlidir ve kancaya IPv4 olarak gider.
    void cozucu_ipv6_gomulu_data()
    {
        QTest::addColumn<QString>("adres");
        QTest::addColumn<bool>("izinli");
        QTest::newRow("eşlemeli döngü") << "::ffff:127.0.0.1" << false;
        QTest::newRow("eşlemeli özel") << "::ffff:10.0.0.1" << false;
        QTest::newRow("eşlemeli onaltılık") << "::ffff:7f00:1" << false;
        QTest::newRow("uyumlu") << "::127.0.0.1" << false;
        QTest::newRow("uyumlu genel") << "::8.8.8.8" << false;
        QTest::newRow("SIIT") << "::ffff:0:a00:1" << false;
        QTest::newRow("NAT64 özel") << "64:ff9b::a00:1" << false;
        QTest::newRow("yerel NAT64") << "64:ff9b:1::808:808" << false;
        QTest::newRow("6to4") << "2002:7f00:1::1" << false;
        QTest::newRow("Teredo") << "2001:0:4136:e378:8000:63bf:3fff:fdd2" << false;
        QTest::newRow("eşlemeli genel") << "::ffff:8.8.8.8" << true;
        QTest::newRow("NAT64 genel") << "64:ff9b::808:808" << true;
    }
    void cozucu_ipv6_gomulu()
    {
        QFETCH(QString, adres);
        QFETCH(bool, izinli);
        const QHostAddress ip(adres);
        QCOMPARE(ip.protocol(), QAbstractSocket::IPv6Protocol);
        Dunya d([](const Istek&) { return html(); });
        auto a = d.ayarlar();
        a.izin = GuvenliIndirici::Ayarlar{}.izin;   // üretim kuralı
        a.cozucu = [ip](const QString&) { return QList<QHostAddress>{ip}; };
        GuvenliIndirici ind(a);
        const auto h = sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/")));
        if (!izinli) {
            QCOMPARE(h, std::optional(Hata::YerelAdres));
            QVERIFY(d.kancaKayitlari.isEmpty());
            QCOMPARE(d.sunucu.baglantiSayisi(), 0);
            return;
        }
        QCOMPARE(h, std::nullopt);
        QCOMPARE(d.kancaKayitlari.size(), 1);
        if (adres.startsWith(u"::ffff:")) {
            QCOMPARE(d.kancaKayitlari.first().ip, QHostAddress(QStringLiteral("8.8.8.8")));
            QCOMPARE(d.kancaKayitlari.first().ip.protocol(), QAbstractSocket::IPv4Protocol);
        }
    }

    void yonlendirmede_ip_yazili_data()
    {
        QTest::addColumn<QByteArray>("konum");
        QTest::newRow("10.0.0.1") << QByteArray("https://10.0.0.1/");
        QTest::newRow("eşlemeli") << QByteArray("https://[::ffff:a00:1]/");
        QTest::newRow("onaltılık") << QByteArray("https://0x0a000001/");
        QTest::newRow("tailnet") << QByteArray("https://[fd7a:115c:a1e0::1]/");
        QTest::newRow("döngü") << QByteArray("https://127.0.0.1/");
        QTest::newRow("ondalık") << QByteArray("https://2130706433/");
    }
    void yonlendirmede_ip_yazili()
    {
        QFETCH(QByteArray, konum);
        Dunya d([konum](const Istek& i) {
            if (i.yol == "/")
                return yonlendir(konum);
            return html();
        });
        GuvenliIndirici ind(d.ayarlar());
        QCOMPARE(sayfaHatasi(ind, QUrl(QStringLiteral("https://ornek.test/"))), std::optional(Hata::YerelAdres));
        QCOMPARE(d.cozucuSayaci.load(), 1);
        QCOMPARE(d.kancaKayitlari.size(), 1);
        QCOMPARE(d.sunucu.istekler().size(), 1);
    }

    void resim_yonlendirmesi_yerel()
    {
        Dunya d([](const Istek& i) {
            if (i.yol == "/y1")
                return yonlendir("https://yerel.test/a.png");
            if (i.yol == "/y2")
                return yonlendir("https://10.0.0.1/a.png");
            if (i.yol == "/y3")
                return yonlendir("http://ornek.test/a.png");
            if (i.yol.startsWith("/d")) {
                const int n = i.yol.mid(2).toInt();
                return yonlendir("/d" + QByteArray::number(n + 1));
            }
            if (i.yol == "/y5")
                return yonlendir("https://cdn.ornek.test/iyi.png");
            return resim(PNG);
        });
        GuvenliIndirici ind(d.ayarlar());
        const QList<ResimSonucu> s = ind.resimleriIndir(
            {QUrl(QStringLiteral("https://ornek.test/y1")), QUrl(QStringLiteral("https://ornek.test/y2")),
             QUrl(QStringLiteral("https://ornek.test/y3")), QUrl(QStringLiteral("https://ornek.test/d0")),
             QUrl(QStringLiteral("https://ornek.test/y5"))},
            QUrl(QStringLiteral("https://ornek.test/")), [](int, int) {}, hic);
        QCOMPARE(s.size(), 5);
        QCOMPARE(s[0].hata, std::optional(Hata::YerelAdres));
        QCOMPARE(s[1].hata, std::optional(Hata::YerelAdres));
        QCOMPARE(s[2].hata, std::optional(Hata::HttpsDegil));
        QCOMPARE(s[3].hata, std::optional(Hata::CokYonlendirme));
        QCOMPARE(s[4].hata, std::nullopt);
        QCOMPARE(s[4].tur, QStringLiteral("png"));
        for (const Hedef& h : d.kancaKayitlari)
            QCOMPARE(h.ip, YEREL_DONGU);
        for (const Istek& i : d.sunucu.istekler())
            QVERIFY(i.yol != "/a.png");
        int dSayisi = 0;
        for (const Istek& i : d.sunucu.istekler())
            dSayisi += i.yol.startsWith("/d");
        QCOMPARE(dSayisi, YONLENDIRME_AZAMI + 1);
    }

    // En sonda koşar: bütün sınamaların günlüğü.
    void gunluk_adres_yok()
    {
        QMutexLocker k(&gunlukKilidi);
        for (const QString& satir : std::as_const(gunluk)) {
            for (const char* yasak : {"ornek.test", "baska.test", "yerel.test", "karisik.test", "127.0.0.1", "10.0.0.1",
                                      "/yazi", "a=1", "/r1.png", "/z0", "son=", "/goreli"})
                QVERIFY2(!satir.contains(QLatin1StringView(yasak)), qPrintable(satir.left(200)));
        }
    }

    void cleanupTestCase()
    {
        qInstallMessageHandler(oncekiIsleyici);
    }
};

QTEST_GUILESS_MAIN(BaglantiIndiriciSinamasi)
#include "tst_baglanti_indirici.moc"
