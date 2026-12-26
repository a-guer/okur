#include <QAbstractItemModelTester>
#include <QtTest>

#include <QDateTime>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <memory>

#include "arayuz/Ayarlar.h"
#include "arayuz/AramaModeli.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/Tema.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/arama/AramaDizini.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
// Sözler'de bir kez geçer (On Sekizinci Söz, basılı sayfa 318; külliyattan seçildi).
const QString TEK_GECEN = u"Ey sersem nefsim, ne zaman uyanacaksın"_s;

// Bütün sınamaların paylaştığı hazır dizin (önbellek yapı dizininde: KELAM_ONBELLEK_DIZINI; ilk koşu kurar).
std::shared_ptr<AramaDizini> hazirDizin()
{
    sinama::kulliyatGerek();
    static std::shared_ptr<AramaDizini> d;
    if (!d) {
        d = std::make_shared<AramaDizini>(*ortakKulliyat(), Kaynaklar::onbellekDizini());
        QSignalSpy bitti(d.get(), &AramaDizini::hazirlandi);
        d->hazirla();
        if (!d->hazir() && bitti.isEmpty())
            bitti.wait(600000);
    }
    return d;
}

QString ozgun(const QString& kitap, int bolum)
{
    sinama::kulliyatGerek();
    const auto k = ortakKulliyat();
    return k->bolum(*k->kitap(kitap), bolum).metin;
}

// Parçacıktaki boşluk dönüşümü (satır sonu → boşluk) metne de uygulanır; baştaki/sondaki "…" atılır.
QString parcacikMetni(const AramaSonucu& s)
{
    QString once = s.once, sonra = s.sonra;
    if (once.startsWith(u'…'))
        once.remove(0, 1);
    if (sonra.endsWith(u'…'))
        sonra.chop(1);
    return once + s.eslesme + sonra;
}

QString bosluklastir(QString m)
{
    for (QChar& c : m)
        if (c == u'\n' || c == u'\r' || c == u'\t' || c == QChar(0x2028) || c == QChar(0x2029))
            c = u' ';
    return m;
}

// Arama sırası (Karar 9a): Risale (Sözler, Mektubat, Lem'alar, Şuâlar, …), Pırlanta, Dua/Tesbihat/Arapça.
int kitapSirasi(const QString& kimlik)
{
    sinama::kulliyatGerek();
    const auto l = aramaKitapSirasi(*ortakKulliyat());
    for (int i = 0; i < l.size(); ++i)
        if (l[i].kimlik == kimlik)
            return i;
    return -1;
}

// Gösterim metni: dipnot işaretleri ([1], Pırlanta'da 1) ve görünmez karakterler (U+00AD, LRM/RLM) atılır,
// satır sonları boşluk olur (parçacık kuralı).
QString gosterimMetni(const Bolum& b)
{
    QList<std::pair<int, int>> isaretler;
    for (const Sayfa& s : b.sayfalar)
        for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
            for (const Blok& bl : *l)
                for (const Parca& p : bl.parcalar)
                    if (p.tur == ParcaTuru::DipnotIsareti)
                        isaretler.append({p.bas, p.son()});
    QString m;
    for (int i = 0; i < b.metin.size(); ++i) {
        const char16_t c = b.metin[i].unicode();
        if (c == 0x00AD || c == 0x200E || c == 0x200F)
            continue;
        if (std::any_of(isaretler.cbegin(), isaretler.cend(), [i](auto r) { return r.first <= i && i < r.second; }))
            continue;
        m += b.metin[i];
    }
    return bosluklastir(m);
}


void yaz(const QString& yol, const QByteArray& icerik)
{
    QDir().mkpath(QFileInfo(yol).path());
    QFile f(yol);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(icerik) != icerik.size())
        qFatal("Yazılamadı: %s", qPrintable(yol));
}

// Küçük geçici külliyat: bir Risale kitabı (iki basılı sayfa), books.json boş.
void kucukKulliyat(const QString& kok, const QByteArray& books = "[]")
{
    yaz(kok + u"/corpus/books.json"_s, books);
    yaz(kok + u"/corpus/risale/deneme/book.json"_s,
        R"({"meta":{"title":"Deneme","author":"Y"},"toc":[{"title":"Birinci","pageNumber":7}],
            "pagesIndex":[{"pageNumber":7},{"pageNumber":8}],
            "chunksIndex":[{"firstPage":7,"lastPage":8,"path":"chunks/0001.json"}]})");
    yaz(kok + u"/corpus/risale/deneme/chunks/0001.json"_s,
        R"([{"pageNumber":7,"blocks":[{"id":"b1","type":"paragraph","content":[{"text":"Işık ve HİKMET; ihlâs ile hal."}]}]},
            {"pageNumber":8,"blocks":[{"id":"b2","type":"paragraph","content":[{"text":"Kur’ân hikmettir, ışık."}]}]}])");
}

// Ortak v1 Kitaplarım fikstürü.
const QString EPUB_KITABI = u"u-b830f1d3c6061c7bceef78e4cd036205"_s;
const QString METIN_KITABI = u"u-435a4425b1fe4c9fa0a42dd99a1a8b20"_s;

void paketKopyala(const QString& kitap, const QString& kok, const QString& surum = u"v1/"_s)
{
    const QString kaynak = QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/") + surum + kitap;
    QDirIterator it(kaynak, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString yol = it.next();
        QFile f(yol);
        if (!f.open(QIODevice::ReadOnly))
            qFatal("Okunamadı: %s", qPrintable(yol));
        yaz(kok + u'/' + kitap + yol.mid(kaynak.size()), f.readAll());
    }
}

bool bekle(const std::function<bool()>& kosul, int ms = 120000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (kosul())
            return true;
        QTest::qWait(5);
    }
    return kosul();
}

struct Uclar {
    qint64 saat = 1'764'600'000'000;
    OkuyucuBaglantilari baglantilar()
    {
        OkuyucuBaglantilari b;
        b.saat = [this] { return saat; };
        b.durum = [](const QString& k) {
            KitapDurumu d;
            d.kimlik = k;
            return d;
        };
        b.konumYaz = [](const QString&, const QString&, double) {};
        b.oturumYaz = [](const QString&, qint64, qint64, int, int) {};
        return b;
    }
};

} // namespace

class TstArama : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(YaziTipleri::yukle());
        QElapsedTimer t;
        t.start();
        const bool hazir = hazirDizin()->hazir();   // her sınama ayrıca hazir() ister
        qInfo().noquote() << u"Dizin hazır: %1, %2 ms (önbellekten: %3)"_s.arg(hazir).arg(t.elapsed())
                                 .arg(hazirDizin()->onbellektenYuklendi());
    }

    // Arka uç kararı için ölçüm (yalnız KELAM_OLCUM=1; Release'te anlamlı).
    void olcum()
    {
        if (!qEnvironmentVariableIsSet("KELAM_OLCUM"))
            QSKIP("Ölçüm: KELAM_OLCUM=1 ile koşar.");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"olcum"_s);
            db.setDatabaseName(u":memory:"_s);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec(u"SELECT sqlite_version()"_s) && q.next());
            const QString surum = q.value(0).toString();
            QStringList secenekler;
            QVERIFY(q.exec(u"PRAGMA compile_options"_s));
            while (q.next())
                secenekler << q.value(0).toString();
            qInfo().noquote() << u"SQLite %1; ENABLE_FTS5 %2"_s.arg(surum)
                                     .arg(secenekler.contains(u"ENABLE_FTS5"_s) ? u"var"_s : u"yok"_s);
        }
        QSqlDatabase::removeDatabase(u"olcum"_s);

        const Kulliyat k(Kaynaklar::herkulKoku());   // soğuk
        QElapsedTimer t;
        t.start();
        QList<QString> metinler;
        qint64 m = 0;
        for (const KitapBilgisi& kb : k.kitaplar()) {
            const int n = int(k.bolumler(kb).size());
            for (int i = 0; i < n; ++i) {
                metinler << k.bolum(kb, i).metin;
                m += metinler.last().size();
            }
        }
        const qint64 cikarma = t.elapsed();
        t.restart();
        QList<QString> katli;
        for (const QString& s : std::as_const(metinler))
            katli << aramaKatla(s, true);
        const qint64 katlama = t.elapsed();
        const QString sorgu = u"hikmet"_s;
        qint64 enIyi = 1 << 30;
        int sayi = 0;
        for (int tur = 0; tur < 5; ++tur) {
            t.restart();
            sayi = 0;
            for (const QString& s : std::as_const(katli))
                for (qsizetype p = s.indexOf(sorgu); p >= 0; p = s.indexOf(sorgu, p + sorgu.size()))
                    ++sayi;
            enIyi = std::min(enIyi, t.elapsed());
        }
        qInfo().noquote() << u"M = %1 UTF-16 birimi, %2 bölüm; çıkarma %3 ms (sırayla), katlama %4 ms; katlanmış "
                             "metinde \"hikmet\" (indexOf) %5 ms, %6 eşleşme"_s
                                 .arg(m).arg(metinler.size()).arg(cikarma).arg(katlama).arg(enIyi).arg(sayi);
        // Seçilen arka ucun kendi taraması (özgün metin, katlama tablosu), Tumu kapsamı, sınır 500 + sayılar.
        qint64 dizinde = 1 << 30;
        QHash<QString, int> sayilar;
        for (int tur = 0; tur < 5; ++tur) {
            sayilar.clear();
            t.restart();
            hazirDizin()->ara(sorgu, {}, true, 500, &sayilar);
            dizinde = std::min(dizinde, t.elapsed());
        }
        int toplam = 0;
        for (int s : std::as_const(sayilar))
            toplam += s;
        qInfo().noquote() << u"AramaDizini::ara(\"hikmet\", Tumu, şapkasız, 500) %1 ms, %2 eşleşme, %3 kitap"_s
                                 .arg(dizinde).arg(toplam).arg(sayilar.size());
        QCOMPARE(toplam, sayi);
    }

    void katlama_uzunlugu_korur()
    {
        const QString m = ozgun(SOZLER, 3);
        QVERIFY(m.size() > 1000);
        QCOMPARE(aramaKatla(m, true).size(), m.size());
        QCOMPARE(aramaKatla(m, false).size(), m.size());
        QCOMPARE(aramaKatla(u"İHLÂS IŞIK Îmân ÛMÛR"_s, true), u"ihlas ışık iman umur"_s);
        QCOMPARE(aramaKatla(u"İHLÂS IŞIK Îmân ÛMÛR"_s, false), u"ihlâs ışık îmân ûmûr"_s);
        QCOMPARE(aramaKatla(u"Kur’ân\nKur‘an a b"_s, false), u"kur'ân kur'an a b"_s);
        QCOMPARE(aramaKatla(u"ÇĞÖŞÜ çğöşü"_s, true), u"çğöşü çğöşü"_s);
        // Vekil çift (Arapça dışı düzlem) bozulmaz.
        const QString vekil = u"a\U0001D400b"_s;
        QCOMPARE(aramaKatla(vekil, true).size(), vekil.size());
    }

    void turkce_buyuk_kucuk()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        // "İHLÂS" şapkasız → "ihlâs" (ve "ihlas") geçen yerler.
        const QList<AramaSonucu> ihlas = d->ara(u"İHLÂS"_s, {}, true);
        QVERIFY(!ihlas.isEmpty());
        bool sapkali = false;
        for (const AramaSonucu& s : ihlas) {
            QCOMPARE(aramaKatla(s.eslesme, true), u"ihlas"_s);
            sapkali = sapkali || aramaKatla(s.eslesme, false) == u"ihlâs"_s;
        }
        QVERIFY(sapkali);
        // Şapkasız kapalı: yalnız "ihlâs" (büyük/küçük fark etmez).
        for (const AramaSonucu& s : d->ara(u"İHLÂS"_s, {}, false))
            QCOMPARE(aramaKatla(s.eslesme, false), u"ihlâs"_s);
        // "isik" "ışık"ı bulmaz; "IŞIK" bulur.
        for (const AramaSonucu& s : d->ara(u"isik"_s, {}, true))
            QCOMPARE(aramaKatla(s.eslesme, true), u"isik"_s);
        const QList<AramaSonucu> isik = d->ara(u"IŞIK"_s, {}, false);
        QVERIFY(isik.size() > 10);
        bool kucuk = false;
        for (const AramaSonucu& s : isik) {
            QCOMPARE(aramaKatla(s.eslesme, false), u"ışık"_s);
            kucuk = kucuk || s.eslesme == u"ışık"_s;
        }
        QVERIFY(kucuk);
        // "İ" ile yazılan sorgu "i"yi bulur, "ı"yı bulmaz.
        for (const AramaSonucu& s : d->ara(u"İLİM"_s, {}, false))
            QCOMPARE(aramaKatla(s.eslesme, false), u"ilim"_s);
    }

    void sapkasiz_kapali_iken_sapka_ayri()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        AramaKapsami sozler{AramaKapsami::Kitap, SOZLER};
        QHash<QString, int> kapali, acik;
        const QList<AramaSonucu> k = d->ara(u"hal"_s, sozler, false, 100000, &kapali);
        QVERIFY(!k.isEmpty());
        for (const AramaSonucu& s : k)
            QCOMPARE(aramaKatla(s.eslesme, false), u"hal"_s);   // "hâl" eşleşmez
        const QList<AramaSonucu> a = d->ara(u"hal"_s, sozler, true, 100000, &acik);
        bool hal = false;
        for (const AramaSonucu& s : a)
            hal = hal || aramaKatla(s.eslesme, false) == u"hâl"_s;
        QVERIFY(hal);
        QVERIFY(acik.value(SOZLER) > kapali.value(SOZLER));
        // Sorgudaki şapka da şapkasız açıkken yok sayılır.
        QCOMPARE(d->ara(u"hâl"_s, sozler, true, 100000).size(), a.size());
    }

    void sonuc_basili_sayfa_ve_ozet()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        QHash<QString, int> sayilar;
        const QList<AramaSonucu> l = d->ara(u"EY SERSEM NEFSİM, NE ZAMAN UYANACAKSIN"_s, {AramaKapsami::Kitap, SOZLER}, true, 500, &sayilar);
        QCOMPARE(l.size(), 1);
        QCOMPARE(sayilar.value(SOZLER), 1);
        const AramaSonucu& s = l.first();
        QCOMPARE(s.kitap, SOZLER);
        QCOMPARE(s.bolum, 17);
        QCOMPARE(s.eslesme, TEK_GECEN);   // özgün yazılış
        QCOMPARE(s.uzunluk, int(TEK_GECEN.size()));
        QCOMPARE(s.yer, u"On Sekizinci Söz · s. 318"_s);
        QVERIFY(s.yer.endsWith(u"s. 318"_s));
        const QString metin = ozgun(SOZLER, s.bolum);
        QCOMPARE(metin.mid(s.ham, s.uzunluk), TEK_GECEN);
        // Basılı sayfa okuyucununkiyle aynı kural (konum::sayfaSirasi).
        const auto k = ortakKulliyat();
        const Bolum b = k->bolum(*k->kitap(SOZLER), s.bolum);
        QCOMPARE(b.sayfalar[konum::sayfaSirasi(b, s.ham)].no.value_or(0), 318);
        // Parçacık metinde ardışık; eşleşme ortada; iki yanda bağlam var.
        // Parçacık yalnız gösterimdir: dipnot işaretleri ve görünmez karakterler atılmış metinde ardışık.
        const QString parca = parcacikMetni(s);
        QVERIFY2(gosterimMetni(b).contains(parca), qPrintable(parca));
        QVERIFY(s.once.size() >= 20 && s.sonra.size() >= 20);
        QVERIFY(s.once.size() <= 90 && s.sonra.size() <= 140);
        QVERIFY(!s.once.contains(u'\n') && !s.sonra.contains(u'\n'));
    }

    void basili_sayfasi_olmayan_kitapta_yer_basliktir()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        const QList<AramaSonucu> l = d->ara(u"a"_s, {AramaKapsami::Kitap, u"herkul:dua:cevsen"_s}, true, 3);
        QCOMPARE(l.size(), 3);
        for (const AramaSonucu& s : l) {
            QVERIFY(!s.yer.isEmpty());
            QVERIFY(!s.yer.contains(u"s. "_s));
        }
    }

    void kapsam_risale()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        QHash<QString, int> sayilar, tumu;
        const QList<AramaSonucu> l = d->ara(u"hikmet"_s, {AramaKapsami::Risale, {}}, true, 500, &sayilar);
        QVERIFY(!l.isEmpty());
        for (const AramaSonucu& s : l)
            QVERIFY2(s.kitap.startsWith(u"herkul:risale:"_s), qPrintable(s.kitap));
        for (auto it = sayilar.cbegin(); it != sayilar.cend(); ++it)
            QVERIFY(it.key().startsWith(u"herkul:risale:"_s));
        d->ara(u"hikmet"_s, {}, true, 500, &tumu);
        QVERIFY(tumu.size() > sayilar.size());   // Pırlanta'da da geçer
        for (auto it = sayilar.cbegin(); it != sayilar.cend(); ++it)
            QCOMPARE(tumu.value(it.key()), it.value());
    }

    void kapsam_kitap()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        QHash<QString, int> sayilar, tumu;
        const QList<AramaSonucu> l = d->ara(u"hikmet"_s, {AramaKapsami::Kitap, SOZLER}, true, 100000, &sayilar);
        QVERIFY(l.size() > 10);
        for (const AramaSonucu& s : l)
            QCOMPARE(s.kitap, SOZLER);
        QCOMPARE(sayilar.keys(), QList<QString>{SOZLER});
        QCOMPARE(sayilar.value(SOZLER), int(l.size()));
        d->ara(u"hikmet"_s, {}, true, 500, &tumu);
        QCOMPARE(tumu.value(SOZLER), sayilar.value(SOZLER));
        QVERIFY(d->ara(u"hikmet"_s, {AramaKapsami::Kitap, u"herkul:yok:boyle"_s}, true).isEmpty());
    }

    void sinir_ve_sayilar()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        QHash<QString, int> sayilar;
        const QList<AramaSonucu> l = d->ara(u"hikmet"_s, {}, true, 10, &sayilar);
        QCOMPARE(l.size(), 10);
        int toplam = 0;
        for (int s : std::as_const(sayilar))
            toplam += s;
        QVERIFY(toplam > 10);
        // Sıra: kitap sırası + bölüm + ofset.
        const QList<AramaSonucu> hepsi = d->ara(u"hikmet"_s, {}, true, 100000);
        QCOMPARE(int(hepsi.size()), toplam);
        for (int i = 1; i < hepsi.size(); ++i) {
            const auto a = std::make_tuple(kitapSirasi(hepsi[i - 1].kitap), hepsi[i - 1].bolum, hepsi[i - 1].ham);
            const auto b = std::make_tuple(kitapSirasi(hepsi[i].kitap), hepsi[i].bolum, hepsi[i].ham);
            QVERIFY(a < b);
        }
        for (int i = 0; i < l.size(); ++i)
            QCOMPARE(std::make_tuple(l[i].kitap, l[i].bolum, l[i].ham),
                     std::make_tuple(hepsi[i].kitap, hepsi[i].bolum, hepsi[i].ham));
        QHash<QString, int> s0;
        QCOMPARE(d->ara(u"hikmet"_s, {}, true, 0, &s0).size(), 0);   // sınır 0: yalnız sayılar
        QCOMPARE(s0, sayilar);
    }

    void kisa_sorgu()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        QHash<QString, int> sayilar;
        const QList<AramaSonucu> l = d->ara(u"a"_s, {AramaKapsami::Kitap, SOZLER}, true, 500, &sayilar);
        QCOMPARE(l.size(), 500);
        QVERIFY(sayilar.value(SOZLER) > 10000);
        QVERIFY(d->ara(QString(), {}, true).isEmpty());
        QVERIFY(d->ara(QString(), {AramaKapsami::Kitap, SOZLER}, true).isEmpty());
        QVERIFY(!d->ara(u"a"_s, {}, false, 5).isEmpty());   // Tumu'da da çalışır (bellek içi)
    }

    // A3 genel denetim M2 (T12 m1, T13 m1): "Tümü" bu cihazda rafta açılan eklenen kitapları tarar (KartMetni
    // kitapAcilir; rafla aynı kural): yeniden dönüştürülen ya da dönüştürülemeyen EPUB'un eski kopyası aranmaz;
    // sunucuda yarıda kalan PDF'in, "Okur'u güncelle" (A3-42) ve kalıcı indirme hatasındaki kopyalar aranır.
    void ek_kitaplar_rafla_ayni()
    {
        const auto oge = [](const QString& kimlik, const QString& bicim, const QString& durum, const QString& yerel,
                            bool kopya) {
            KitaplarimOgesi o;
            o.kayit.kimlik = kimlik;
            o.kayit.baslik = kimlik;
            o.kayit.kaynakBicimi = bicim;
            o.kayit.durum = durum;
            o.kayit.paketOzeti = QString(64, u'0');
            o.yerelDurum = yerel;
            o.kopyaVar = kopya;
            o.yerelHata = kopya && yerel == u"hata" ? u"not_found"_s : QString();
            return o;
        };
        const QList<KitaplarimOgesi> l{
            oge(u"u-a"_s, u"epub"_s, u"hazir"_s, u"hazir"_s, false),
            oge(u"u-b"_s, u"epub"_s, u"donusturuluyor"_s, u"hazir"_s, false),
            oge(u"u-c"_s, u"epub"_s, u"hata"_s, u"hazir"_s, false),
            oge(u"u-d"_s, u"pdf"_s, u"hata"_s, u"hazir"_s, false),
            oge(u"u-e"_s, u"pdf"_s, u"hazir"_s, u"guncelle"_s, true),
            oge(u"u-f"_s, u"pdf"_s, u"hazir"_s, u"hata"_s, true),
            oge(u"u-g"_s, u"pdf"_s, u"donusturuluyor"_s, u"yok"_s, false),
            oge(u"u-h"_s, u"epub"_s, u"hazir"_s, u"denetleniyor"_s, false),
        };
        QStringList bulunan;
        for (const KitapBilgisi& k : aranacakEkKitaplar(l))
            bulunan << k.kimlik;
        QCOMPARE(bulunan, (QStringList{u"u-a"_s, u"u-d"_s, u"u-e"_s, u"u-f"_s}));
    }

    void hazir_olmadan_kitap_kapsami_calisir()
    {
        QTemporaryDir onbellek;
        AramaDizini d(*ortakKulliyat(), onbellek.path());   // hazirla() çağrılmadı
        QVERIFY(!d.hazir());
        QVERIFY(d.ara(u"hikmet"_s, {}, true).isEmpty());
        QVERIFY(d.ara(u"hikmet"_s, {AramaKapsami::Risale, {}}, true).isEmpty());
        QHash<QString, int> s1, s2;
        const QList<AramaSonucu> a = d.ara(u"hikmet"_s, {AramaKapsami::Kitap, SOZLER}, true, 500, &s1);
        const QList<AramaSonucu> b = hazirDizin()->ara(u"hikmet"_s, {AramaKapsami::Kitap, SOZLER}, true, 500, &s2);
        QVERIFY(!a.isEmpty());
        QCOMPARE(a.size(), b.size());
        QCOMPARE(s1, s2);
        for (int i = 0; i < a.size(); ++i) {
            QCOMPARE(a[i].ham, b[i].ham);
            QCOMPARE(a[i].yer, b[i].yer);
            QCOMPARE(a[i].once, b[i].once);
        }
        QCOMPARE(d.kitapBasligi(SOZLER), u"Sözler"_s);
        QVERIFY(!QFile::exists(onbellek.filePath(u"arama-v1.bin"_s)));   // önbellek yazılmadı
    }

    void onbellek_yazilir_okunur_ve_bozugu_yeniden_kurulur()
    {
        QTemporaryDir kok, onbellek;
        kucukKulliyat(kok.path());
        const Kulliyat k(kok.path());
        const QString dosya = onbellek.filePath(u"arama-v1.bin"_s);
        const AramaKapsami deneme{AramaKapsami::Kitap, u"herkul:risale:deneme"_s};
        const auto hazirla = [&](AramaDizini& d) {
            QSignalSpy bitti(&d, &AramaDizini::hazirlandi);
            d.hazirla();
            d.hazirla();   // ikinci çağrı yeni iş başlatmaz
            QVERIFY(bitti.wait(30000));
            QCOMPARE(bitti.size(), 1);
            QVERIFY(d.hazir());
        };
        {
            AramaDizini d(k, onbellek.path());
            QSignalSpy ilerleme(&d, &AramaDizini::ilerledi);
            hazirla(d);
            QVERIFY(!d.onbellektenYuklendi());
            QVERIFY(QFile::exists(dosya));
            QVERIFY(!ilerleme.isEmpty());
            QCOMPARE(ilerleme.last().at(0).toInt(), ilerleme.last().at(1).toInt());
            const QList<AramaSonucu> l = d.ara(u"hikmet"_s, {}, true);
            QCOMPARE(l.size(), 2);
            QCOMPARE(l[0].eslesme, u"HİKMET"_s);
            QCOMPARE(l[0].yer, u"Birinci · s. 7"_s);
            QCOMPARE(l[1].yer, u"Birinci · s. 8"_s);
            QCOMPARE(d.ara(u"kur'an"_s, deneme, true).size(), 1);   // ’ = '
            QCOMPARE(d.ara(u"kur'an"_s, deneme, false).size(), 0);  // şapka ayrı
        }
        {
            AramaDizini d(k, onbellek.path());
            hazirla(d);
            QVERIFY(d.onbellektenYuklendi());
            const QList<AramaSonucu> l = d.ara(u"hikmet"_s, {}, true);
            QCOMPARE(l.size(), 2);
            QCOMPARE(l[0].once, u"Işık ve "_s);
            QCOMPARE(l[1].yer, u"Birinci · s. 8"_s);
            QCOMPARE(d.kitapBasligi(u"herkul:risale:deneme"_s), u"Deneme"_s);
        }
        // Bozuk önbellek: yok sayılır, yeniden kurulur ve üzerine yazılır.
        QFile f(dosya);
        QVERIFY(f.open(QIODevice::ReadWrite));
        const qint64 boy = f.size();
        QVERIFY(f.resize(boy / 2));
        f.close();
        {
            AramaDizini d(k, onbellek.path());
            hazirla(d);
            QVERIFY(!d.onbellektenYuklendi());
            QCOMPARE(d.ara(u"ışık"_s, {}, false).size(), 2);
            QCOMPARE(QFileInfo(dosya).size(), boy);
        }
        // Külliyattaki herhangi bir dosya değişince önbellek eskir (külliyat depodan canlı okunur: git pull).
        {
            const QString parca = kok.filePath(u"corpus/risale/deneme/chunks/0001.json"_s);
            QFile pf(parca);
            QVERIFY(pf.open(QIODevice::ReadWrite));
            QVERIFY(pf.setFileTime(QDateTime::currentDateTime().addSecs(-3600), QFileDevice::FileModificationTime));
            pf.close();
            AramaDizini d(k, onbellek.path());
            hazirla(d);
            QVERIFY(!d.onbellektenYuklendi());
            AramaDizini d2(k, onbellek.path());
            hazirla(d2);
            QVERIFY(d2.onbellektenYuklendi());   // değişmeden ikinci açılış önbellekten
        }
        // Bit kayması: liste sayısı devleşirse bad_alloc ile çökmez; yok sayılıp yeniden kurulur.
        {
            QFile bf(dosya);
            QVERIFY(bf.open(QIODevice::ReadWrite));
            QByteArray icerik = bf.readAll();
            QByteArray baslik;   // QDataStream'deki "Birinci" (bölüm başlığı); ardından sayfa başları listesinin sayısı
            {
                QDataStream g(&baslik, QIODevice::WriteOnly);
                g.setVersion(QDataStream::Qt_6_5);
                g << u"Birinci"_s;
            }
            const qsizetype yer = icerik.indexOf(baslik);
            QVERIFY(yer > 0);
            const qsizetype sayi = yer + baslik.size();
            QCOMPARE(icerik.mid(sayi, 4), QByteArray::fromHex("00000002"));
            icerik.replace(sayi, 4, QByteArray::fromHex("7fffffff"));
            QVERIFY(bf.seek(0));
            QCOMPARE(bf.write(icerik), icerik.size());
            bf.close();
            AramaDizini d(k, onbellek.path());
            hazirla(d);
            QVERIFY(!d.onbellektenYuklendi());
            QCOMPARE(d.ara(u"hikmet"_s, {}, true).size(), 2);
        }
        // Külliyat değişince (books.json boyu) önbellek eskir.
        yaz(kok.filePath(u"corpus/books.json"_s), "[ ]");
        {
            const Kulliyat k2(kok.path());
            AramaDizini d(k2, onbellek.path());
            hazirla(d);
            QVERIFY(!d.onbellektenYuklendi());
        }
    }

    // Eklenen kitaplar "Tümü"nde külliyattan sonra taranır; arama-v1.bin'e girmez, liste değişince dizin yeniden kurulmaz.
    void eklenen_kitap_tumu_kapsaminda()
    {
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(EPUB_KITABI, kitaplarim.path());
        paketKopyala(METIN_KITABI, kitaplarim.path());
        const Kulliyat k(kok.path(), kitaplarim.path());
        AramaDizini d(k, onbellek.path());
        QSignalSpy hazirlandi(&d, &AramaDizini::hazirlandi);
        QSignalSpy ekHazir(&d, &AramaDizini::ekKitaplarHazir);
        d.hazirla();
        QVERIFY(bekle([&] { return d.hazir(); }));
        const QString bin = onbellek.filePath(u"arama-v1.bin"_s);
        QFile f(bin);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray once = f.readAll();
        f.close();
        QVERIFY(d.ara(u"armut"_s, {}, false).isEmpty());

        const KitapBilgisi epub = *k.kitap(EPUB_KITABI), metin = *k.kitap(METIN_KITABI);
        d.ekKitaplarAyarla({epub, metin});
        QVERIFY(bekle([&] { return ekHazir.size() == 1; }));
        QList<AramaSonucu> l = d.ara(u"armut"_s, {}, false);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].kitap, EPUB_KITABI);
        QCOMPARE(l[0].bolum, 1);
        QCOMPARE(l[0].ham, int(k.bolum(epub, 1).metin.indexOf(u"armut"_s)));
        QCOMPARE(l[0].uzunluk, 5);
        QCOMPARE(l[0].yer, u"Duâ ve Liste"_s);   // basılı sayfa numarası yok
        // Sıra: önce külliyat ("ışık" Deneme'de iki kez), sonra ekler verildiği sırayla.
        QHash<QString, int> sayilar;
        l = d.ara(u"ışık"_s, {}, false, 500, &sayilar);
        QCOMPARE(l.size(), 3);
        QCOMPARE(l.first().kitap, u"herkul:risale:deneme"_s);
        QCOMPARE(l.last().kitap, EPUB_KITABI);
        QCOMPARE(sayilar.value(EPUB_KITABI), 1);
        l = d.ara(u"şişli"_s, {}, false);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0].kitap, EPUB_KITABI);
        QCOMPARE(l[1].kitap, METIN_KITABI);
        QCOMPARE(d.kitapSirasi(u"herkul:risale:deneme"_s), 0);
        QCOMPARE(d.kitapSirasi(EPUB_KITABI), 1);
        QCOMPARE(d.kitapSirasi(METIN_KITABI), 2);
        QCOMPARE(d.kitapBasligi(EPUB_KITABI), u"Örnek Kitap"_s);
        QVERIFY(d.ara(u"armut"_s, {AramaKapsami::Risale, {}}, false).isEmpty());
        const QList<KitapBilgisi> sira = aramaKitapSirasi(k, {epub, metin});
        QCOMPARE(sira.size(), 3);
        QCOMPARE(sira[1].kimlik, EPUB_KITABI);
        QCOMPARE(sira[2].kimlik, METIN_KITABI);

        // Aynı liste iş başlatmaz; silinen kitap hemen düşer; yeniden inen paket yeniden okunur.
        d.ekKitaplarAyarla({epub, metin});
        QCOMPARE(ekHazir.size(), 1);
        d.ekKitaplarAyarla({metin});
        QVERIFY(d.ara(u"armut"_s, {}, false).isEmpty());
        QVERIFY(bekle([&] { return ekHazir.size() == 2; }));
        QCOMPARE(d.kitapSirasi(METIN_KITABI), 1);
        const QString parca = kitaplarim.path() + u'/' + EPUB_KITABI + u"/chunks/1-3.json"_s;
        QFile p(parca);
        QVERIFY(p.open(QIODevice::ReadOnly));
        QByteArray icerik = p.readAll();
        p.close();
        yaz(parca, icerik.replace("armut", "kavun"));
        k.kitaplarimUnut(EPUB_KITABI);
        d.ekKitaplarAyarla({epub, metin});
        QVERIFY(bekle([&] { return ekHazir.size() == 3; }));
        QCOMPARE(d.ara(u"kavun"_s, {}, false).size(), 1);

        // Bozuk paket öbürlerini engellemez.
        KitapBilgisi yok = epub;
        yok.kimlik = yok.slug = u"u-"_s + QString(32, u'0');
        yok.kaynak = kitaplarim.path() + u"/yok/book.json"_s;
        d.ekKitaplarAyarla({yok, metin});
        QVERIFY(bekle([&] { return ekHazir.size() == 4; }));
        QCOMPARE(d.ara(u"şişli"_s, {}, false).size(), 1);

        QCOMPARE(hazirlandi.size(), 1);   // ana dizin yeniden kurulmadı
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll() == once);
        QVERIFY(!once.contains("u-b830"));
    }

    // Paket v3'ün bekleyen bölümü (metni yok) dizinde aranmaz, sonuç vermez, dizini düşürmez; hazır bölümler bulunur.
    // Paket büyüyünce (ekKitapYenile) yeni bölüm dizine girer; dizindeki eski kopya o ana dek aranmaya devam eder.
    void arama_bekleyeni_atlar()
    {
        const QString pdf = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(pdf, kitaplarim.path(), u"pdf/kismi/"_s);
        const Kulliyat k(kok.path(), kitaplarim.path());
        AramaDizini d(k, onbellek.path());
        QSignalSpy ekHazir(&d, &AramaDizini::ekKitaplarHazir);
        d.hazirla();
        QVERIFY(bekle([&] { return d.hazir(); }));
        const KitapBilgisi kitap = *k.kitap(pdf);
        d.ekKitaplarAyarla({kitap});
        QVERIFY(bekle([&] { return ekHazir.size() == 1; }));
        QCOMPARE(d.kitapSirasi(pdf), 1);
        QList<AramaSonucu> l = d.ara(u"levhada"_s, {}, false);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].bolum, 2);
        QCOMPARE(l[0].ham, int(k.bolum(kitap, 2).metin.indexOf(u"Levhada"_s)));
        QVERIFY(d.ara(u"kibrit"_s, {}, false).isEmpty());   // bekleyen 2. bölüm
        QVERIFY(d.ara(u"harita"_s, {}, false).isEmpty());   // bekleyen 4. bölüm
        l = d.ara(u"fener"_s, {}, false);
        QVERIFY(!l.isEmpty());
        for (const AramaSonucu& r : l)
            QVERIFY2(k.bolumHazir(pdf, r.bolum), qPrintable(QString::number(r.bolum)));
        // Kitap kapsamı (dizinsiz yol) da bekleyen bölümü atlar.
        l = d.ara(u"fener"_s, {AramaKapsami::Kitap, pdf}, false);
        QVERIFY(!l.isEmpty());
        for (const AramaSonucu& r : l)
            QVERIFY(k.bolumHazir(pdf, r.bolum));

        // Paket büyüdü: listede olmayan kitabı yenilemek iş başlatmaz; listedeki yeniden okunur.
        paketKopyala(pdf, kitaplarim.path(), u"pdf/tam/"_s);
        k.kitaplarimUnut(pdf);
        d.ekKitapYenile(u"u-"_s + QString(32, u'0'));
        QTest::qWait(50);
        QCOMPARE(ekHazir.size(), 1);
        QCOMPARE(d.ara(u"levhada"_s, {}, false).size(), 1);   // yenilenirken eski kopya aranır
        d.ekKitapYenile(pdf);
        QVERIFY(bekle([&] { return ekHazir.size() == 2; }));
        l = d.ara(u"kibrit"_s, {}, false);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].kitap, pdf);
        QCOMPARE(l[0].bolum, 1);
        QCOMPARE(l[0].ham, int(k.bolum(kitap, 1).metin.indexOf(u"kibrit"_s)));
        QCOMPARE(d.ara(u"harita"_s, {}, false).size(), 1);
        QCOMPARE(d.ara(u"levhada"_s, {}, false).size(), 1);
    }

    // S20: arama sonucunun kitap adı verilen kitap bilgisinden (kaydın adı); ad değişince dizin yeniden okunmadan değişir.
    void baslik_ustunlugu()
    {
        const QString pdf = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(pdf, kitaplarim.path(), u"pdf/tam/"_s);
        const Kulliyat k(kok.path(), kitaplarim.path());
        AramaDizini d(k, onbellek.path());
        QSignalSpy ekHazir(&d, &AramaDizini::ekKitaplarHazir);
        d.hazirla();
        QVERIFY(bekle([&] { return d.hazir(); }));
        KitapBilgisi kitap = *k.kitap(pdf);
        QCOMPARE(kitap.baslik, u"Fener Defteri"_s);
        kitap.baslik = u"Düzenlenen Ad"_s;
        d.ekKitaplarAyarla({kitap});
        QVERIFY(bekle([&] { return ekHazir.size() == 1; }));
        QCOMPARE(d.kitapBasligi(pdf), u"Düzenlenen Ad"_s);
        kitap.baslik = u"Fener Defteri"_s;
        d.ekKitaplarAyarla({kitap});
        QCOMPARE(d.kitapBasligi(pdf), u"Fener Defteri"_s);
        QTest::qWait(50);
        QCOMPARE(ekHazir.size(), 2);   // yalnız yeniden yerleştirildi (okunacak kitap yok)
    }

    // Paket v2 tablosu: hücreler metinde bitişiktir; parçacık hücrede kesilir, hücredeki dipnot işareti gösterilmez.
    void tablo_hucresinde_parcacik()
    {
        const QString kimlik = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(kimlik, kitaplarim.path(), {});
        const Kulliyat k(kok.path(), kitaplarim.path());
        AramaDizini d(k, onbellek.path());
        d.hazirla();
        QVERIFY(bekle([&] { return d.hazir(); }));
        QSignalSpy ekHazir(&d, &AramaDizini::ekKitaplarHazir);
        d.ekKitaplarAyarla({*k.kitap(kimlik)});
        QVERIFY(bekle([&] { return ekHazir.size() == 1; }));
        const auto bul = [&](const QString& sorgu) {
            const QList<AramaSonucu> l = d.ara(sorgu, {}, false);
            for (const AramaSonucu& s : l)
                if (s.kitap == kimlik)
                    return s.once + u'[' + s.eslesme + u']' + s.sonra;
            return QString();
        };
        QCOMPARE(bul(u"güneş"_s), u"[güneş]"_s);
        QCOMPARE(bul(u"gündüz"_s), u"ısı ([gündüz])"_s);
        QCOMPARE(bul(u"ışığı"_s), u"نور [ışığı]"_s);          // "ayنور ışığı[2]3"
        QCOMPARE(bul(u"Alıntı metni"_s), u"[Alıntı metni]."_s);   // metinsiz blokların sınırı da bozulmaz
        // Hücreler metinde ayraçsız bitişik: eşleşme hücre sınırını (tablonun sonu dahil) aşmaz.
        QCOMPARE(bul(u"ışık12"_s), QString());
        QCOMPARE(bul(u"addeğer"_s), QString());
        QCOMPARE(bul(u"dönçerçeveli"_s), QString());
        QCOMPARE(bul(u"12"_s), u"[12]"_s);
    }

    // Toplu indirmede kitaplar tek tek gelir: okunmakta olan kitap, listeye yenisi girince baştan okunmaz, biter bitmez
    // aranır. Listeden çıkıp dönen (yeniden inen) kitap yeniden okunur.
    void eklenen_kitaplar_gelirken_okunan_korunur()
    {
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(EPUB_KITABI, kitaplarim.path());
        paketKopyala(METIN_KITABI, kitaplarim.path());
        const Kulliyat k(kok.path(), kitaplarim.path());
        AramaDizini d(k, onbellek.path());
        d.hazirla();
        QVERIFY(bekle([&] { return d.hazir(); }));
        const KitapBilgisi epub = *k.kitap(EPUB_KITABI), metin = *k.kitap(METIN_KITABI);
        QStringList durumlar;   // her yerleşmede aranabilen kitaplar
        connect(&d, &AramaDizini::ekKitaplarHazir, &d, [&] {
            QStringList l;
            for (const AramaSonucu& s : d.ara(u"şişli"_s, {}, false))
                l << (s.kitap == EPUB_KITABI ? u"epub"_s : u"metin"_s);
            durumlar << l.join(u'+');
        });
        d.ekKitaplarAyarla({epub});
        d.ekKitaplarAyarla({epub, metin});   // epub okunurken
        QVERIFY(bekle([&] { return durumlar.contains(u"epub+metin"_s); }));
        QCOMPARE(durumlar, (QStringList{u"epub"_s, u"epub+metin"_s}));

        // Okunurken paketi değişen kitap: listeden çıkar ("indiriliyor"), klasörü değişir, döner.
        d.ekKitaplarAyarla({});
        durumlar.clear();
        d.ekKitaplarAyarla({epub});
        d.ekKitaplarAyarla({});
        const QString parca = kitaplarim.path() + u'/' + EPUB_KITABI + u"/chunks/1-3.json"_s;
        QFile p(parca);
        QVERIFY(p.open(QIODevice::ReadOnly));
        QByteArray icerik = p.readAll();
        p.close();
        QTest::qSleep(100);   // ilk okuma eski dosyayı bitirmiş olsun
        yaz(parca, icerik.replace("armut", "kavun"));
        d.ekKitaplarAyarla({epub});
        QVERIFY(bekle([&] { return durumlar.contains(u"epub"_s); }));
        QCOMPARE(d.ara(u"kavun"_s, {}, false).size(), 1);
        QVERIFY(d.ara(u"armut"_s, {}, false).isEmpty());
    }

    // "Kitap" kapsamı eklenen kitapta, ek dizin kurulmamışken de diskten.
    void eklenen_kitap_kitap_kapsaminda()
    {
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(EPUB_KITABI, kitaplarim.path());
        const Kulliyat k(kok.path(), kitaplarim.path());
        AramaDizini d(k, onbellek.path());
        for (const bool hazir : {false, true}) {
            if (hazir) {
                d.hazirla();
                QVERIFY(bekle([&] { return d.hazir(); }));
            }
            QHash<QString, int> sayilar;
            const QList<AramaSonucu> l = d.ara(u"eğik söz"_s, {AramaKapsami::Kitap, EPUB_KITABI}, false, 500, &sayilar);
            QCOMPARE(l.size(), 1);
            QCOMPARE(l[0].kitap, EPUB_KITABI);
            QCOMPARE(l[0].bolum, 0);
            QCOMPARE(l[0].ham, int(k.bolum(*k.kitap(EPUB_KITABI), 0).metin.indexOf(u"eğik söz"_s)));
            QCOMPARE(sayilar.value(EPUB_KITABI), 1);
            QCOMPARE(d.kitapBasligi(EPUB_KITABI), u"Örnek Kitap"_s);
        }
        QVERIFY(d.ara(u"eğik söz"_s, {AramaKapsami::Kitap, u"u-"_s + QString(32, u'0')}, false).isEmpty());
    }

    // Kitap eklenince ekrandaki "Tümü" sonuçları kendiliğinden tazelenir; panelde kitap sonda.
    void model_eklenen_kitapla_tazelenir()
    {
        QTemporaryDir kok, onbellek, kitaplarim;
        kucukKulliyat(kok.path());
        paketKopyala(EPUB_KITABI, kitaplarim.path());
        const Kulliyat k(kok.path(), kitaplarim.path());
        const auto d = std::make_shared<AramaDizini>(k, onbellek.path());
        AramaModeli m(d);
        m.sorguAyarla(u"ışık"_s);
        QVERIFY(bekle([&] { return m.hazir() && m.bosta(); }));
        QCOMPARE(m.toplam(), 2);
        // Tazeleme artımlıdır: liste sıfırlanmaz (ekran sıfırlanınca başa döner), yalnız yeni satırlar eklenir.
        QSignalSpy sifir(&m, &QAbstractItemModel::modelReset);
        QSignalSpy eklendi(&m, &QAbstractItemModel::rowsInserted);
        QSignalSpy cikti(&m, &QAbstractItemModel::rowsRemoved);
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        d->ekKitaplarAyarla({*k.kitap(EPUB_KITABI)});
        QVERIFY(bekle([&] { return m.bosta() && m.toplam() == 3; }, 10000));
        QCOMPARE(m.ozet(), u"2 kitapta 3 sonuç"_s);
        QCOMPARE(m.kitaplar().last().toMap().value(u"kimlik"_s).toString(), EPUB_KITABI);
        QCOMPARE(m.kitaplar().last().toMap().value(u"ad"_s).toString(), u"Örnek Kitap"_s);
        QCOMPARE(m.data(m.index(2), AramaModeli::KitapBasligiRol).toString(), u"Örnek Kitap"_s);
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(eklendi.first().at(1).toInt(), 2);
        d->ekKitaplarAyarla({});
        QVERIFY(bekle([&] { return m.bosta() && m.toplam() == 2; }, 10000));
        QCOMPARE(cikti.size(), 1);
        QCOMPARE(sifir.size(), 0);
        m.sorguAyarla(u"hikmet"_s);   // yeni sorgu: baştan
        QVERIFY(bekle([&] { return m.bosta(); }, 10000));
        QCOMPARE(sifir.size(), 1);
    }

    void arama_sirasi_risale_once()
    {
        const QList<KitapBilgisi> l = aramaKitapSirasi(*ortakKulliyat());
        QCOMPARE(l.size(), ortakKulliyat()->kitaplar().size());
        QStringList bas;
        for (int i = 0; i < 15; ++i)
            bas << l[i].slug;
        QCOMPARE(bas, (QStringList{u"sozler"_s, u"mektubat"_s, u"lemalar"_s, u"sualar"_s, u"asa-yi-musa"_s,
                                   u"isaratulicaz"_s, u"mesnevi-i-nuriye"_s, u"barla-lahikasi"_s,
                                   u"kastamonu-lahikasi"_s, u"emirdag-lahikasi"_s, u"sikke-i-tasdik-i-gaybi"_s,
                                   u"muhakemat"_s, u"iman-ve-kufur-muvazeneleri"_s, u"tarihce-i-hayat"_s,
                                   u"ilk-donem-eserleri"_s}));
        // Ardından Pırlanta (books.json sırası), sonra Dua, Tesbihat, Arapça eserler.
        int i = 15;
        while (i < l.size() && l[i].koleksiyon == u"risale"_s)
            ++i;
        QCOMPARE(l[i].kimlik, u"herkul:pirlanta:asrin-getirdigi-tereddutler1-144"_s);
        while (i < l.size() && l[i].koleksiyon == u"pirlanta"_s)
            ++i;
        QCOMPARE(l[i].slug, u"aksam-dualari"_s);
        QCOMPARE(l.last().slug, u"tevhidname"_s);
        // Sonuçlar bu sırada: "hikmet"in ilk sonucu Sözler'de.
        QCOMPARE(hazirDizin()->ara(u"hikmet"_s, {}, true, 1).first().kitap, SOZLER);
        QCOMPARE(hazirDizin()->kitapSirasi(u"herkul:risale:sualar"_s), 3);
    }

    void gorunmez_karakterler_atlanir()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        const auto bul = [](const QList<AramaSonucu>& l, int bolum, int ham) {
            for (const AramaSonucu& s : l)
                if (s.bolum == bolum && s.ham == ham)
                    return s;
            return AramaSonucu{};
        };
        // Yumuşak tire: "Haz\u00ADreti" (Dua, bkd 0. bölüm @2624). Uzunluk metindeki gerçek aralık.
        const QString bkd = u"herkul:dua:bkd"_s;
        AramaSonucu s = bul(d->ara(u"hazreti"_s, {AramaKapsami::Kitap, bkd}, false, 100000), 0, 2624);
        QCOMPARE(s.uzunluk, 8);
        QCOMPARE(ozgun(bkd, 0).mid(2624, 8), u"Haz\u00ADreti"_s);
        QCOMPARE(s.eslesme, u"Hazreti"_s);   // gösterimde yumuşak tire yok
        QVERIFY(!s.once.contains(QChar(0x00AD)) && !s.sonra.contains(QChar(0x00AD)));
        QCOMPARE(bul(d->ara(u"haz\u00ADreti"_s, {AramaKapsami::Kitap, bkd}, false, 100000), 0, 2624).uzunluk, 8);
        // Soldan-sağa imi (LRM): "pek çok\u200E şey".
        const QString atg = u"herkul:pirlanta:asrin-getirdigi-tereddutler2-152"_s;
        s = bul(d->ara(u"pek çok şey"_s, {AramaKapsami::Kitap, atg}, false, 100000), 2, 188);
        QCOMPARE(s.uzunluk, 12);
        QCOMPARE(ozgun(atg, 2).mid(188, 12), u"pek çok\u200E şey"_s);
        // Ayrık şapka (a + U+0302): şapkasız açıkken yok sayılır (Dua, ekd 20. bölüm).
        const QString ekd = u"herkul:dua:ekd"_s;
        s = bul(d->ara(u"akıbetimizi"_s, {AramaKapsami::Kitap, ekd}, true, 100000), 20, 3482);
        QCOMPARE(s.uzunluk, 12);
        QCOMPARE(ozgun(ekd, 20).mid(3482, 12), u"a\u0302kıbetimizi"_s);
        QCOMPARE(bul(d->ara(u"âhirette"_s, {AramaKapsami::Kitap, ekd}, true, 100000), 20, 3548).uzunluk, 9);
        QCOMPARE(bul(d->ara(u"akıbetimizi"_s, {AramaKapsami::Kitap, ekd}, false, 100000), 20, 3482).uzunluk, 0);
    }

    void parcacikta_dipnot_isareti_yok()
    {
        const auto d = hazirDizin();
        const QRegularExpression isaret(u"\\[\\d+\\.?\\]"_s);
        int ham = 0;
        for (const AramaSonucu& s : d->ara(u"ihlâs"_s, {AramaKapsami::Kitap, u"herkul:risale:lemalar"_s}, false)) {
            QVERIFY2(!isaret.match(s.once + s.eslesme + s.sonra).hasMatch(), qPrintable(s.once + s.eslesme + s.sonra));
            const QString m = ozgun(u"herkul:risale:lemalar"_s, s.bolum);
            const int bas = std::max(0, s.ham - 70), son = std::min(int(m.size()), s.ham + s.uzunluk + 110);
            if (isaret.match(m.mid(bas, son - bas)).hasMatch())
                ++ham;   // ham pencerede işaret vardı
        }
        QVERIFY(ham > 0);   // sınama boş değil
    }

    // Görev 9: InDesign işareti (Kırık Testi 16: "derindir.”⁶ tavsiyesinde") artık dipnot işaretidir: parçacıkta görünmez,
    // iki yanındaki arama çalışır. Önbellek biçimi değişti: önceki biçimin dosyası (işaret aralıkları eksik) reddedilir
    // (onbellek_bicimi_4).
    void yeni_bicimli_isaret_parcacikta_yok()
    {
        const auto d = hazirDizin();
        const AramaKapsami kt16{AramaKapsami::Kitap, u"herkul:pirlanta:kirik-testi-16"_s};
        const QList<AramaSonucu> once = d->ara(u"derindir"_s, kt16, false, 1000);
        const auto bul = [](const QList<AramaSonucu>& l, const QString& parca) {
            for (const AramaSonucu& s : l)
                if (parcacikMetni(s).contains(parca))
                    return true;
            return false;
        };
        QVERIFY(bul(once, u"derindir.” tavsiyesinde"_s));
        QVERIFY(!bul(once, u"derindir.”6"_s));
        const QList<AramaSonucu> sonra = d->ara(u"tavsiyesinde buyurduğu"_s, kt16, false, 1000);
        QVERIFY(bul(sonra, u"derindir.” tavsiyesinde buyurduğu"_s));
    }

    // Önbellek biçimi 4 (okuma-duzeni ile kitap-k5'in birleşmesi): iki dal da biçimi 3'e çıkarmıştı (Görev 9'un işaret
    // aralıkları; eklenen kitabın hücre sınırları). Biçim 2 ve iki daldan birinin 3'ü okunmaz, dizin yeniden kurulur.
    void onbellek_bicimi_4()
    {
        QTemporaryDir kok, onbellek;
        kucukKulliyat(kok.path());
        const Kulliyat k(kok.path());
        const QString dosya = onbellek.filePath(u"arama-v1.bin"_s);
        const auto hazirla = [&](AramaDizini& d) {
            QSignalSpy bitti(&d, &AramaDizini::hazirlandi);
            d.hazirla();
            QVERIFY(bitti.wait(30000));
        };
        {
            AramaDizini d(k, onbellek.path());
            hazirla(d);
        }
        for (const quint32 eski : {2u, 3u}) {
            QFile f(dosya);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QDataStream g(&f);
            quint32 im = 0, surum = 0;
            g >> im >> surum;
            QCOMPARE(surum, 4u);
            // Aynı dosya eski biçimi deseydi okunmaz, yeniden kurulur (ve yeniden 4 yazılır).
            QVERIFY(f.seek(4));
            g << eski;
            f.close();
            AramaDizini d(k, onbellek.path());
            hazirla(d);
            QVERIFY2(!d.onbellektenYuklendi(), qPrintable(QString::number(eski)));
        }
        AramaDizini d(k, onbellek.path());
        hazirla(d);
        QVERIFY(d.onbellektenYuklendi());
    }

    void kitap_kapsami_hazirlanmadan_iptal_edilir()
    {
        QTemporaryDir onbellek;
        AramaDizini d(*ortakKulliyat(), onbellek.path());
        const AramaKapsami mesnevi{AramaKapsami::Kitap, u"herkul:risale:mesnevi-i-nuriye"_s};
        const quint64 once = Kulliyat::buIsParcacigindakiErisim();
        int cagri = 0;
        QVERIFY(d.ara(u"hikmet"_s, mesnevi, true, 500, nullptr, [&] { return ++cagri > 2; }).isEmpty());
        QVERIFY(Kulliyat::buIsParcacigindakiErisim() - once < 8);   // kitabın bölümleri yüklenmedi
        QVERIFY(!d.ara(u"hikmet"_s, mesnevi, true).isEmpty());   // yarım kitap saklanmadı
    }

    void okuyucu_gorunmez_karakterli_eslesmeyi_tam_isaretler()
    {
        const QString bkd = u"herkul:dua:bkd"_s;
        Ayarlar::ornek()->ciftSayfaAyarla(false);
        Uclar u;
        OkuyucuDenetleyici d(ortakKulliyat(), u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
        d.kutuAyarla(QSizeF(632, 560), {});
        d.ac(bkd, 0, 2624, 8);
        QVERIFY(bekle([&] { return d.bosta(false) && d.hazir(); }));
        const OkuyucuDenetleyici::SayfaVerisi v = d.sayfaVerisi(d.sira());
        QVERIFY(v);
        QVERIFY(v.sayfa().hamBas <= 2624 && 2632 <= v.sayfa().hamSon);
        QVERIFY(!v.isaret.isEmpty());
        QCOMPARE(v.isaret, v.sayfa().araliginDikdortgenleri(2624, 2632));
        d.kapat();
    }

    void iptal_edilince_birakir()
    {
        const auto d = hazirDizin();
        QVERIFY(d->hazir());
        int cagri = 0;
        QHash<QString, int> sayilar;
        const QList<AramaSonucu> l = d->ara(u"a"_s, {}, true, 500, &sayilar, [&] { return ++cagri > 3; });
        QVERIFY(cagri > 3);
        int toplam = 0;
        for (int s : std::as_const(sayilar))
            toplam += s;
        QVERIFY(toplam < 4'000'000);   // bütün külliyatta 4.7 M "a"
    }

    void model_ozet_ve_kitaplar()
    {
        AramaModeli m(hazirDizin());
        QVERIFY(m.hazir());
        QCOMPARE(m.ozet(), QString());
        m.sorguAyarla(u"hikmet"_s);
        QVERIFY(m.mesgul() || !m.bosta());
        QVERIFY(bekle([&] { return m.bosta(); }));
        QVERIFY(!m.mesgul());
        QHash<QString, int> sayilar;
        hazirDizin()->ara(u"hikmet"_s, {}, false, 0, &sayilar);
        int toplam = 0;
        for (int s : std::as_const(sayilar))
            toplam += s;
        QCOMPARE(m.toplam(), toplam);
        QCOMPARE(m.rowCount(), std::min(toplam, int(AramaModeli::SINIR)));
        const QLocale tr(QLocale::Turkish, QLocale::Turkey);
        QCOMPARE(m.ozet(), u"%1 kitapta %2 sonuç · ilk 500"_s.arg(sayilar.size()).arg(tr.toString(toplam)));
        QVERIFY(toplam < 1000 || m.ozet().contains(u'.'));   // binlik ayırıcı: 5.072
        // Panel: arama sırası (Karar 9a; Sözler başta).
        const QVariantList k = m.kitaplar();
        QCOMPARE(k.size(), sayilar.size());
        QCOMPARE(k.first().toMap().value(u"kimlik"_s).toString(), SOZLER);
        for (int i = 1; i < k.size(); ++i)
            QVERIFY(kitapSirasi(k[i - 1].toMap().value(u"kimlik"_s).toString())
                    < kitapSirasi(k[i].toMap().value(u"kimlik"_s).toString()));
        QCOMPARE(m.data(m.index(0), AramaModeli::KimlikRol).toString(), SOZLER);
        const QVariantMap ilk = k.first().toMap();
        QCOMPARE(ilk.value(u"sayi"_s).toInt(), sayilar.value(ilk.value(u"kimlik"_s).toString()));
        QVERIFY(!ilk.value(u"ad"_s).toString().isEmpty());
        // Roller.
        const QModelIndex i0 = m.index(0);
        QVERIFY(!m.data(i0, AramaModeli::KitapBasligiRol).toString().isEmpty());
        QCOMPARE(aramaKatla(m.data(i0, AramaModeli::EslesmeRol).toString(), false), u"hikmet"_s);
        QVERIFY(m.roleNames().values().contains("kitapBasligi"));
        QVERIFY(m.roleNames().values().contains("eslesme"));

        // Panelde bir kitaba basmak: kapsam kitap, panel aynı kalır.
        m.kitapAyarla(SOZLER);
        m.kapsamAyarla(u"kitap"_s);
        QVERIFY(bekle([&] { return m.bosta(); }));
        QCOMPARE(m.toplam(), sayilar.value(SOZLER));
        QVERIFY(sayilar.value(SOZLER) > AramaModeli::SINIR);
        QCOMPARE(m.ozet(), u"1 kitapta %1 sonuç · ilk 500"_s.arg(tr.toString(sayilar.value(SOZLER))));
        QCOMPARE(m.rowCount(), AramaModeli::SINIR);
        QCOMPARE(m.kitaplar().size(), sayilar.size());
        for (int i = 0; i < m.rowCount(); ++i)
            QCOMPARE(m.data(m.index(i), AramaModeli::KimlikRol).toString(), SOZLER);

        // Risale taban kapsamı: panel yalnız Risale kitapları.
        m.kapsamAyarla(u"risale"_s);
        QVERIFY(bekle([&] { return m.bosta(); }));
        for (const QVariant& v : m.kitaplar())
            QVERIFY(v.toMap().value(u"kimlik"_s).toString().startsWith(u"herkul:risale:"_s));
        m.kapsamAyarla(u"kitap"_s);
        QVERIFY(bekle([&] { return m.bosta(); }));
        for (const QVariant& v : m.kitaplar())
            QVERIFY(v.toMap().value(u"kimlik"_s).toString().startsWith(u"herkul:risale:"_s));

        // Bulunamayan.
        m.sorguAyarla(u"qqzzxxqq"_s);
        m.simdiAra();
        QVERIFY(bekle([&] { return m.bosta(); }));
        QCOMPARE(m.rowCount(), 0);
        QCOMPARE(m.ozet(), u"Sonuç bulunamadı"_s);
        m.sorguAyarla(u"   "_s);
        m.simdiAra();
        QVERIFY(bekle([&] { return m.bosta(); }));
        QCOMPARE(m.ozet(), QString());
    }

    void model_en_yeni_istek_kazanir()
    {
        AramaModeli m(hazirDizin());
        QHash<QString, int> hik, hikmet;
        hazirDizin()->ara(u"hik"_s, {}, false, 0, &hik);
        hazirDizin()->ara(u"hikmet"_s, {}, false, 0, &hikmet);
        const auto topla = [](const QHash<QString, int>& h) {
            int t = 0;
            for (int s : h)
                t += s;
            return t;
        };
        QVERIFY(topla(hik) != topla(hikmet));
        QList<int> gorulen;
        connect(&m, &AramaModeli::sonuclarDegisti, this, [&] { gorulen << m.toplam(); });
        m.sorguAyarla(u"hik"_s);
        m.simdiAra();   // başlar
        m.sorguAyarla(u"hikmet"_s);
        m.simdiAra();   // eskisini geçersiz kılar
        QVERIFY(bekle([&] { return m.bosta(); }));
        QCOMPARE(m.toplam(), topla(hikmet));
        QVERIFY2(!gorulen.contains(topla(hik)), "eski sorgunun sonucu uygulandı");
        // Yazarken (simdiAra olmadan) 200 ms sonra tek arama.
        gorulen.clear();
        m.sorguAyarla(u"i"_s);
        m.sorguAyarla(u"ih"_s);
        m.sorguAyarla(u"ihlas"_s);
        QVERIFY(bekle([&] { return m.bosta(); }));
        QCOMPARE(m.sorgu(), u"ihlas"_s);
        QCOMPARE(gorulen.size(), 1);
    }

    void model_gui_is_parcaciginda_diske_dokunmaz()
    {
        QTemporaryDir onbellek;
        auto d = std::make_shared<AramaDizini>(*ortakKulliyat(), onbellek.path());
        const quint64 once = Kulliyat::buIsParcacigindakiErisim();
        AramaModeli m(d);   // hazırlığı başlatır (iş parçacığında)
        m.kitapAyarla(SOZLER);
        m.kapsamAyarla(u"kitap"_s);
        m.sorguAyarla(u"hikmet"_s);
        m.simdiAra();
        QVERIFY(bekle([&] { return m.bosta() && m.rowCount() > 0; }));
        QVERIFY(bekle([&] { return d->hazir(); }, 600000));
        m.kapsamAyarla(u"tumu"_s);
        QVERIFY(bekle([&] { return m.bosta(); }));
        QVERIFY(m.toplam() > 1000);
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), once);
    }

    void model_hazir_olmadan_bekletir()
    {
        QTemporaryDir kok, onbellek;
        kucukKulliyat(kok.path());
        const Kulliyat k(kok.path());
        auto d = std::make_shared<AramaDizini>(k, onbellek.path());
        AramaModeli m(d);
        QVERIFY(!m.hazir());
        m.sorguAyarla(u"hikmet"_s);
        m.simdiAra();
        QVERIFY2(m.ozet().startsWith(u"Dizin hazırlanıyor"_s), qPrintable(m.ozet()));
        QVERIFY(m.mesgul());
        QVERIFY(bekle([&] { return m.hazir() && m.bosta(); }, 30000));
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(m.ozet(), u"1 kitapta 2 sonuç"_s);
        QCOMPARE(m.data(m.index(0), AramaModeli::YerRol).toString(), u"Birinci · s. 7"_s);
        QCOMPARE(m.data(m.index(0), AramaModeli::KitapBasligiRol).toString(), u"Deneme"_s);
    }

    void sonuca_basinca_sayfa_acilir()
    {
        AramaModeli m(hazirDizin());
        m.kitapAyarla(SOZLER);
        m.kapsamAyarla(u"kitap"_s);
        m.sorguAyarla(TEK_GECEN);
        m.simdiAra();
        QVERIFY(bekle([&] { return m.bosta(); }));
        QCOMPARE(m.rowCount(), 1);
        QSignalSpy git(&m, &AramaModeli::konumaGit);
        m.ac(0);
        QCOMPARE(git.size(), 1);
        const QString kitap = git.first().at(0).toString();
        const int bolum = git.first().at(1).toInt(), ham = git.first().at(2).toInt(),
                  uzunluk = git.first().at(3).toInt();
        QCOMPARE(kitap, SOZLER);
        QCOMPARE(bolum, 17);
        QCOMPARE(uzunluk, int(TEK_GECEN.size()));
        m.ac(5);   // aralık dışı: yok sayılır
        QCOMPARE(git.size(), 1);

        Ayarlar::ornek()->ciftSayfaAyarla(false);
        // Okuyucu: ac + konumaGit (açılış sürerken; ertelenir ve kayıtlı konumun yerine geçer).
        for (int yol = 0; yol < 2; ++yol) {
            Uclar u;
            OkuyucuDenetleyici d(ortakKulliyat(), u.baglantilar(), Ayarlar::ornek(), Tema::ornek());
            d.kutuAyarla(QSizeF(632, 560), {});
            if (yol == 0) {
                d.ac(kitap);
                d.konumaGit(bolum, ham, uzunluk);
            } else {
                d.ac(kitap, bolum, ham, uzunluk);
            }
            QVERIFY(bekle([&] { return d.bosta(false) && d.hazir(); }));
            QCOMPARE(d.bolum(), bolum);
            const OkuyucuDenetleyici::SayfaVerisi v = d.sayfaVerisi(d.sira());
            QVERIFY(v);
            QVERIFY2(v.sayfa().hamBas <= ham && ham < v.sayfa().hamSon,
                     qPrintable(u"%1..%2 / %3"_s.arg(v.sayfa().hamBas).arg(v.sayfa().hamSon).arg(ham)));
            QVERIFY(!v.isaret.isEmpty());   // eşleşme işaretli
            QCOMPARE(d.basiliNo(), 318);
            d.kapat();
        }
    }
};

QTEST_MAIN(TstArama)
#include "tst_arama.moc"
