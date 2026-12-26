// Ortak çizim kuralları (R11, R8): fikstür iki istemcinin sözleşmesidir (Android aynı dosyayı okur).
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include <cmath>
#include <limits>

#include "cekirdek/kitaplarim/CizimKurallari.h"

using namespace kelam;
using namespace kelam::cizim;
using namespace Qt::StringLiterals;

namespace {
constexpr qreal TOLERANS = 0.01;

QJsonObject fikstur()
{
    QFile f(qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/cizim-kurallari.json"_s);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QList<qreal> sayilar(const QJsonValue& v)
{
    QList<qreal> s;
    for (const auto& e : v.toArray())
        s.append(e.toDouble());
    return s;
}

QString goster(const QList<qreal>& s)
{
    QStringList p;
    for (qreal x : s)
        p << QString::number(x, 'f', 4);
    return u"["_s + p.join(u", "_s) + u"]"_s;
}

ListeOgesi liste(bool sirali, int derinlik, int numara = 0, const QString& stil = {}, bool devam = false)
{
    ListeOgesi o;
    o.sirali = sirali;
    o.numara = numara;
    o.derinlik = derinlik;
    o.stil = stil;
    o.devam = devam;
    return o;
}
}   // namespace

class TstKitapCizimKurallari : public QObject {
    Q_OBJECT
private slots:
    void ortak_fikstur();
    void liste_isareti_brief();
    void kotu_girdide_cokmez();
    void ana_makine_gosterimi();
    void sapma_karakterli_adres_acilmaz();
    void mailto_diyez_acilmaz();
};

void TstKitapCizimKurallari::ortak_fikstur()
{
    const QJsonObject k = fikstur();
    QVERIFY2(!k.isEmpty(), "fikstür okunamadı (KELAM_DEPO_KOKU)");
    int toplam = 0;

    // Eksik bölüm ya da boş dizi sessizce geçmesin.
    for (const char* ad : {"listeIsareti", "sayfaIsareti", "sutunGenislikleri", "satirYukseklikleri", "resimBoyutu",
                           "baglantiGuvenli", "icBaglanti", "baglantiAcilabilir"})
        QVERIFY2(k.value(QLatin1String(ad)).toArray().size() >= 5, ad);

    for (const auto& v : k[u"listeIsareti"_s].toArray()) {
        const QJsonObject d = v.toObject(), g = d[u"girdi"_s].toObject();
        ListeOgesi o;
        o.sirali = g[u"ordered"_s].toBool();
        o.numara = g[u"number"_s].toInt();
        o.derinlik = g[u"depth"_s].toInt(1);
        o.stil = g[u"style"_s].toString();
        o.devam = g[u"devam"_s].toBool();
        QCOMPARE(listeIsareti(o), d[u"cikti"_s].toString());
        ++toplam;
    }
    for (const auto& v : k[u"sayfaIsareti"_s].toArray()) {
        const QJsonObject d = v.toObject();
        QCOMPARE(sayfaIsareti(d[u"girdi"_s].toString()), d[u"cikti"_s].toString());
        ++toplam;
    }
    int sira = 0;
    for (const auto& v : k[u"sutunGenislikleri"_s].toArray()) {
        const QJsonObject d = v.toObject();
        const auto sonuc = sutunGenislikleri(sayilar(d[u"enAz"_s]), sayilar(d[u"enCok"_s]), d[u"genislik"_s].toDouble(),
                                             d[u"enAzSinir"_s].toDouble(), d[u"enAzTavan"_s].toDouble());
        const QString ad = u"sutun #"_s + QString::number(sira++);
        if (d[u"cikti"_s].isNull()) {
            QVERIFY2(!sonuc.has_value(), qPrintable(ad));
        } else {
            const QList<qreal> beklenen = sayilar(d[u"cikti"_s]);
            QVERIFY2(sonuc.has_value(), qPrintable(ad));
            QVERIFY2(sonuc->size() == beklenen.size(), qPrintable(ad));
            for (int i = 0; i < beklenen.size(); ++i)
                QVERIFY2(std::abs(sonuc->at(i) - beklenen.at(i)) <= TOLERANS,
                         qPrintable(ad + u" beklenen "_s + goster(beklenen) + u" gelen "_s + goster(*sonuc)));
        }
        ++toplam;
    }
    sira = 0;
    for (const auto& v : k[u"satirYukseklikleri"_s].toArray()) {
        const QJsonObject d = v.toObject();
        QList<HucreYuksekligi> hucreler;
        for (const auto& h : d[u"hucreler"_s].toArray()) {
            const QJsonObject o = h.toObject();
            hucreler.append({o[u"satir"_s].toInt(), o[u"satirAyir"_s].toInt(), o[u"yukseklik"_s].toDouble()});
        }
        const QList<qreal> sonuc = satirYukseklikleri(d[u"satirSayisi"_s].toInt(), hucreler);
        const QList<qreal> beklenen = sayilar(d[u"cikti"_s]);
        const QString ad = u"satir #"_s + QString::number(sira++);
        QVERIFY2(sonuc.size() == beklenen.size(), qPrintable(ad));
        for (int i = 0; i < beklenen.size(); ++i)
            QVERIFY2(std::abs(sonuc.at(i) - beklenen.at(i)) <= TOLERANS,
                     qPrintable(ad + u" beklenen "_s + goster(beklenen) + u" gelen "_s + goster(sonuc)));
        ++toplam;
    }
    sira = 0;
    for (const auto& v : k[u"resimBoyutu"_s].toArray()) {
        const QJsonObject d = v.toObject();
        const QList<qreal> dogal = sayilar(d[u"dogal"_s]), beklenen = sayilar(d[u"cikti"_s]);
        const QSizeF sonuc = resimBoyutu(QSizeF(dogal.at(0), dogal.at(1)), d[u"sutun"_s].toDouble(), d[u"sinir"_s].toDouble());
        const QString ad = u"resim #"_s + QString::number(sira++);
        QVERIFY2(std::abs(sonuc.width() - beklenen.at(0)) <= TOLERANS, qPrintable(ad + u" genişlik"_s));
        QVERIFY2(std::abs(sonuc.height() - beklenen.at(1)) <= TOLERANS, qPrintable(ad + u" yükseklik"_s));
        ++toplam;
    }
    sira = 0;
    for (const auto& v : k[u"baglantiGuvenli"_s].toArray()) {
        const QJsonObject d = v.toObject();
        const QString girdi = d[u"girdi"_s].toString();
        QVERIFY2(baglantiGuvenli(girdi) == d[u"cikti"_s].toBool(),
                 qPrintable(u"bağlantı #"_s + QString::number(sira) + u": "_s + girdi.left(60)));
        ++sira;
        ++toplam;
    }
    // İstemci kuralı (sunucuda yok): onaylanan adres açılabilir mi ve onay penceresinin ana makine satırı. mailto
    // alıcıları yüzde kodu çözülerek denetlenir ve gösterilir (m4, m6, m7; Android aynı listeyi sınar).
    for (const auto& v : k[u"baglantiAcilabilir"_s].toArray()) {
        const QJsonObject d = v.toObject();
        const QString girdi = d[u"girdi"_s].toString();
        QVERIFY2(baglantiAcilabilir(girdi) == d[u"acilabilir"_s].toBool(), qPrintable(u"açılabilir: "_s + girdi));
        // Eşlik düzeltme m4: açma kapısı (KitapVekili::disBaglantiAc) aynı kararı verir; "Aç" görünüp açılmamazlık yok.
        QVERIFY2(acilacakAdres(girdi).isValid() == d[u"acilabilir"_s].toBool(), qPrintable(u"açma kapısı: "_s + girdi));
        QCOMPARE(baglantiAnaMakinesi(girdi), d[u"anaMakine"_s].toString());
        ++toplam;
    }
    for (const auto& v : k[u"icBaglanti"_s].toArray()) {
        const QJsonObject d = v.toObject();
        const QString girdi = d[u"girdi"_s].toString();
        const auto sonuc = icBaglanti(girdi);
        if (d[u"cikti"_s].isNull()) {
            QVERIFY2(!sonuc.has_value(), qPrintable(girdi));
        } else {
            const QJsonArray b = d[u"cikti"_s].toArray();
            QVERIFY2(sonuc.has_value(), qPrintable(girdi));
            QCOMPARE(sonuc->first, b.at(0).toInt());
            QCOMPARE(sonuc->second, b.at(1).toString());
        }
        ++toplam;
    }
    QVERIFY(toplam >= 230);
}

// Brief'teki değerler fikstürden bağımsız, doğrudan.
void TstKitapCizimKurallari::liste_isareti_brief()
{
    QCOMPARE(listeIsareti(liste(false, 1)), u"•"_s);
    QCOMPARE(listeIsareti(liste(false, 2)), u"◦"_s);
    QCOMPARE(listeIsareti(liste(false, 4)), u"▪"_s);
    QCOMPARE(listeIsareti(liste(true, 1, 3)), u"3."_s);
    QCOMPARE(listeIsareti(liste(true, 1, 27, u"a"_s)), u"aa."_s);
    QCOMPARE(listeIsareti(liste(true, 1, 2, u"A"_s)), u"B."_s);
    QCOMPARE(listeIsareti(liste(true, 1, 4, u"i"_s)), u"iv."_s);
    QCOMPARE(listeIsareti(liste(true, 1, 1994, u"I"_s)), u"MCMXCIV."_s);
    QCOMPARE(listeIsareti(liste(true, 1, 4000, u"i"_s)), u"4000."_s);
    QCOMPARE(sayfaIsareti(u"85"_s), u"— 85 —"_s);
    QCOMPARE(resimBoyutu({600, 2000}, 600, 900), QSizeF(270, 900));
    QVERIFY(baglantiGuvenli(u"https://a.org/"_s + QString(2034, u'x')));   // 2048 kod noktası
    QVERIFY(!baglantiGuvenli(u"https://a.org/"_s + QString(2035, u'x')));   // 2049
    QVERIFY(icBaglanti(u"#b_3_12"_s).has_value());
}

void TstKitapCizimKurallari::kotu_girdide_cokmez()
{
    const qreal nan = std::numeric_limits<qreal>::quiet_NaN(), sonsuz = std::numeric_limits<qreal>::infinity();
    const int enBuyuk = std::numeric_limits<int>::max(), enKucuk = std::numeric_limits<int>::min();

    for (qreal x : {nan, sonsuz, -sonsuz, 0.0, -1.0, 1e300}) {
        (void)sutunGenislikleri({x, 5}, {x, 5}, x, x, x);
        (void)sutunGenislikleri({1, 2}, {3, 4}, x, 1, 2);
        const QSizeF b = resimBoyutu({x, x}, x, x);
        QVERIFY(std::isfinite(b.width()) && std::isfinite(b.height()));
        const QSizeF c = resimBoyutu({100, 50}, x, 10);
        QVERIFY(std::isfinite(c.width()) && std::isfinite(c.height()));
        (void)satirYukseklikleri(3, {{0, 2, x}, {1, 1, x}});
    }
    (void)satirYukseklikleri(enBuyuk, {});   // bellek yutmaz: sınırlı döner
    (void)satirYukseklikleri(enKucuk, {{0, 1, 5}});
    QCOMPARE(satirYukseklikleri(2, {{0, enBuyuk, 70}, {1, enKucuk, 5}}).size(), 2);
    (void)listeIsareti(liste(true, enBuyuk, enBuyuk, u"i"_s));
    (void)listeIsareti(liste(true, enKucuk, enKucuk, u"a"_s));
    QCOMPARE(listeIsareti(liste(true, 1, enBuyuk, u"a"_s)).isEmpty(), false);   // 2^31−1 harfe çevrilir, döner
    (void)sayfaIsareti(QString(1000000, u'x'));
    QVERIFY(!baglantiGuvenli(QString(5000000, u'h')));
    QVERIFY(!icBaglanti(QString(5000000, u'#')).has_value());
    QVERIFY(!icBaglanti(u"#b_"_s + QString(5000000, u'9') + u"_1"_s).has_value());
}

// Onay penceresinin ana makine satırı (Android KitapBaglantiKarariTest.ana_makine_gosterimi ile aynı durumlar).
void TstKitapCizimKurallari::ana_makine_gosterimi()
{
    using cizim::baglantiAnaMakinesi;
    QCOMPARE(baglantiAnaMakinesi(u"https://iyi.com@kotu.com/"_s), u"kotu.com"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://ornek.org/kitap?a=1"_s), u"ornek.org"_s);
    QCOMPARE(baglantiAnaMakinesi(u"HTTPS://Ornek.ORG:8080/x"_s), u"ornek.org"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://kullanici:parola@örnek.org/"_s), u"xn--rnek-4qa.org"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://[::1]:8080/"_s), u"[::1]"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://[FE80::1%25eth0]/"_s), u"[fe80::1%25eth0]"_s);
    QCOMPARE(baglantiAnaMakinesi(u"mailto:a@b.c"_s), u"a@b.c"_s);
    QCOMPARE(baglantiAnaMakinesi(u"mailto:a@b.c,,d@e.f"_s), u"a@b.c, d@e.f"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://faß.de/"_s), u"faß.de"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://FAẞ.de/"_s), u"faß.de"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://ας.gr/"_s), u"ας.gr"_s);
    QCOMPARE(baglantiAnaMakinesi(u"https://a.org/faß"_s), u"a.org"_s);
    for (const QString& kotu : {u"javascript:alert(1)"_s, u"file:///etc/passwd"_s, u"https:///x"_s, QString(), u"#b_1_0"_s})
        QCOMPARE(baglantiAnaMakinesi(kotu), QString());
}

// I3/n1 (Android eşi): ana makinede sapma karakteri ya da ACE'ye çevrilemeyen ad varsa açılmaz; yolda, sorguda ve
// kullanıcı adında ß sorun değildir.
void TstKitapCizimKurallari::sapma_karakterli_adres_acilmaz()
{
    using cizim::baglantiAcilabilir;
    for (const QString& acilir : {u"https://ornek.org/kitap?a=1"_s, u"http://örnek.org/"_s, u"https://a.org/faß?x=ß"_s,
                                  u"https://faß@a.org/"_s, u"mailto:a@b.c"_s, u"mailto:faß@a.org"_s, u"https://[::1]/"_s})
        QVERIFY2(baglantiAcilabilir(acilir), qPrintable(acilir));
    for (const QString& acilmaz : {u"https://faß.de/"_s, u"https://FAẞ.de/"_s, u"https://ας.gr/"_s,
                                   u"https://a\u200Cb.com/"_s, u"https://a\u200Db.com/"_s, u"mailto:a@b.c,d@faß.de"_s,
                                   u"https://"_s + QString(64, u'a') + u".com/"_s,
                                   u"javascript:alert(1)"_s, u"file:///etc/passwd"_s, QString()})
        QVERIFY2(!baglantiAcilabilir(acilmaz), qPrintable(acilmaz));
    // Çevrilemeyen ad ham gösterilir.
    QCOMPARE(cizim::baglantiAnaMakinesi(u"https://"_s + QString(64, u'A') + u".com/"_s), QString(64, u'a') + u".com"_s);
}

// mailto'da '#' (alanda ya da yerel kısımda) açılmaz (Android baglantiAcilabilir eşi): QUrl/Uri '#'den sonrasını parça
// sayar; pencerede alıcı "…@banka.com.tr" gibi okunur, e-posta "destek@kotu.com"a gider.
void TstKitapCizimKurallari::mailto_diyez_acilmaz()
{
    for (const QString& a : {u"mailto:destek@kotu.com#@banka.com.tr"_s, u"mailto:a#b@c.d"_s, u"mailto:a@b.c#"_s,
                             u"mailto:x@y.z,destek@kotu.com#@banka.com.tr"_s})
        QVERIFY2(!cizim::baglantiAcilabilir(a), qPrintable(a));
    QVERIFY(cizim::baglantiAcilabilir(u"mailto:destek@banka.com.tr"_s));
    QVERIFY(cizim::baglantiAcilabilir(u"https://a.org/#bolum"_s));   // http(s)'te parça serbest
}

QTEST_APPLESS_MAIN(TstKitapCizimKurallari)
#include "tst_kitap_cizim_kurallari.moc"
