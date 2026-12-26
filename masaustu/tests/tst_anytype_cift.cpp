// Çift sayfa birleştirme (Aşama 2 Görev 1, R15), motorsuz: seçim (saf ve sahte HTTP ile okuyarak), taşıma planı (saf),
// yürütücü (SahteSayfa: yarıda kalma, arşivden önce değişiklik, daha yeni Okur'un kaydı), durum taraması, kayıt sürümü
// (A2-1) ve A1 yazıcısının yerinde olmayan notu taşıması (gerileme). Gerçek motor: tst_anytype_cift_motor. Seçim, taşıma
// planı ve kısa tarih kayitli:: üzerinden: ortak üreticide (tst_anytype_ortak) cift.json / kelime_plani.json örneği olur;
// Kurulum'un yaz()'ı sayfa.json'a (yerinde olmayan not → move_block).

#include <QtTest>

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/SayfaYazici.h"

#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahteSayfa.h"

#include <QJsonDocument>

using namespace kelam;
using namespace kelam::anytype;
using namespace kelam::anytype::ortak;
using namespace Qt::StringLiterals;
using kelam::sinama::SahteHttpSunucusu;

namespace {

const QTimeZone ISTANBUL = QTimeZone::fromSecondsAheadOfUtc(3 * 3600);
// 14 Ara 2026 09:05 (İstanbul)
const qint64 SIMDI = QDateTime(QDate(2026, 12, 14), QTime(9, 5), ISTANBUL).toMSecsSinceEpoch();

QJsonObject bl(const QString& id, const QString& tur, const QString& metin, int girinti = 0)
{
    QJsonObject o{{u"id"_s, id}, {u"type"_s, tur}, {u"text"_s, metin}};
    if (girinti > 0) o.insert(u"indent"_s, girinti);
    return o;
}

QJsonObject belge(const QJsonArray& bloklar, const QString& id = u"F"_s)
{
    return QJsonObject{{u"id"_s, id}, {u"blocks"_s, bloklar}};
}

QString gri(const QString& m) { return u"<font color=\"grey\">%1</font>"_s.arg(m); }

// Fazla: Okur toggle'ı + kitap metni, n2 (iki satır, ikincisi iç içe) ve sürüm blokları, n3 (bir satır).
struct OrnekFazla {
    QJsonArray bloklar{bl(u"t1"_s, u"toggle"_s, u"Bölüm"_s), bl(u"m1"_s, u"paragraph"_s, u"Kitap metni."_s, 1),
        bl(u"x1"_s, u"paragraph"_s, u"Not iki"_s), bl(u"x2"_s, u"bulleted_list_item"_s, u"alt satır"_s, 1),
        bl(u"s1"_s, u"paragraph"_s, gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s)),
        bl(u"s2"_s, u"paragraph"_s, u"eski"_s, 1), bl(u"y1"_s, u"paragraph"_s, u"Not üç"_s)};
    TasimaGirdisi girdi;
    OrnekFazla()
    {
        girdi.okurBloklari = {u"t1"_s, u"m1"_s};
        EslemeKaydi::Not n2;
        n2.bloklar = {u"x1"_s, u"x2"_s};
        n2.kendi = {u"x1"_s, u"x2"_s};
        n2.zemin = {{u"x1"_s, u"yellow"_s}};
        n2.surum = {{u"s1"_s, u"-"_s}, {u"s2"_s, u"-"_s}};
        n2.zaman = SIMDI;
        n2.komsu = {u"t1"_s, u"y1"_s};
        girdi.notlar.insert(u"n2"_s, n2);
        EslemeKaydi::Not n3;
        n3.bloklar = {u"y1"_s};
        n3.zaman = SIMDI;
        girdi.notlar.insert(u"n3"_s, n3);
    }
};

QStringList metinler(const QJsonArray& a)
{
    QStringList l;
    for (const QJsonValue& v : a) l << v.toObject().value(u"text"_s).toString();
    return l;
}
QList<int> goreliler(const QJsonArray& a)
{
    QList<int> l;
    for (const QJsonValue& v : a) l << v.toObject().value(u"relative_indent"_s).toInt();
    return l;
}

// Kurulumla yazılmış iki sayfa: fazlada ek not ve sonda serbest blok.
struct CiftKurulumu {
    Kurulum kalanK, fazlaK;
    SahteSayfa kalan, fazla;
    CiftKurulumu()
    {
        fazlaK = kalanK;
        fazlaK.notEkle(u"n2"_s, 1, u"Gama bir."_s, u"İkinci not"_s, 200);
        fazlaK.notEkle(u"n3"_s, 1, u"Delta bir."_s, u"Üçüncü not\nikinci satırı"_s, 300);
        QVERIFY(yaz(kalan, kalanK));
        QVERIFY(yaz(fazla, fazlaK));
        fazla.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Serbest yazı"_s);
        const QString ust = fazla.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Liste başı"_s);
        fazla.kullaniciEkle(QJsonObject{{u"inside"_s, ust}, {u"position"_s, u"last"_s}}, u"iç satır"_s);
    }
    bool birlestir(CiftBirlestirici::Sonuc* sonuc, QString* hata)
    {
        *sonuc = {};
        return CiftBirlestirici::birlestir(kalan, {CiftBirlestirici::Fazla{u"F"_s, &fazla}},
            [this](const QString&, QString*) {
                fazla.arsiv = true;
                return true;
            },
            defteri(kalan), [] { return true; }, SIMDI, ISTANBUL, sonuc, hata);
    }
    int sayi(const QString& metin)
    {
        int n = 0;
        for (const QString& s : kalan.duzen()) n += s.section(u'|', 2) == metin;
        return n;
    }
};

}  // namespace

class TstAnytypeCift : public QObject {
    Q_OBJECT

private slots:
    // ------------------------------------------------------------------------------------------------------------ seçim
    void test_kalan_en_eski()
    {
        CiftSecimi s = kayitli::ciftSec({{3, u"c"_s}, {1, u"a"_s}, {2, u"b"_s}});
        QCOMPARE(s.kalan, u"a"_s);
        QCOMPARE(s.fazlalar, (QStringList{u"b"_s, u"c"_s}));
        s = kayitli::ciftSec({{5, u"z"_s}, {5, u"m"_s}});
        QCOMPARE(s.kalan, u"m"_s);
        QCOMPARE(s.fazlalar, QStringList{u"z"_s});
        s = kayitli::ciftSec({{LLONG_MAX, u"a"_s}, {7, u"q"_s}});   // tarihsiz en sona
        QCOMPARE(s.kalan, u"q"_s);
        QVERIFY(kayitli::ciftSec({}).kalan.isEmpty());
    }

    void test_sec_tarihsiz_aramada_okur()
    {
        SahteHttpSunucusu s([](const SahteHttpSunucusu::Istek& i) {
            SahteHttpSunucusu::Yanit y;
            if (i.yol.contains("/objects/p1"))
                y.govde = R"({"object":{"id":"p1","properties":{"created_date":"2026-12-14T10:00:00Z"}}})";
            else if (i.yol.contains("/objects/p2"))
                y.govde = R"({"object":{"id":"p2","properties":{"created_date":"2026-12-13T10:00:00Z"}}})";
            else if (i.yol.contains("/objects/p3"))
                y.govde = R"({"object":{"id":"p3","properties":{}}})";
            else
                y = {404, R"({"code":"object_not_found","message":"yok"})"};
            return y;
        });
        AnytypeIstemcisi i;
        i.jsonApiBagla(s.adres(), "k");
        QString hata;
        auto secim = CiftBirlestirici::secOkuyarak(i, u"a"_s, QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}, QJsonObject{{u"id"_s, u"p2"_s}}}, &hata);
        QVERIFY2(secim, qPrintable(hata));
        QCOMPARE(secim->kalan, u"p2"_s);
        QCOMPARE(secim->fazlalar, QStringList{u"p1"_s});
        QCOMPARE(s.istekler().size(), 2);
        // Tek sonuçta okunmaz.
        secim = CiftBirlestirici::secOkuyarak(i, u"a"_s, QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}}, &hata);
        QVERIFY(secim);
        QCOMPARE(secim->kalan, u"p1"_s);
        QCOMPARE(s.istekler().size(), 2);
        // Okunamayan aday: seçim yok (yanlış sayfa fazla sayılmasın).
        hata.clear();
        secim = CiftBirlestirici::secOkuyarak(i, u"a"_s, QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}, QJsonObject{{u"id"_s, u"p9"_s}}}, &hata);
        QVERIFY(!secim);
        QVERIFY(!hata.isEmpty());
        // Okunan aday oluşturma tarihi taşımıyor (m4): seçim yok (iki cihaz farklı kalan seçmesin).
        hata.clear();
        secim = CiftBirlestirici::secOkuyarak(i, u"a"_s, QJsonArray{QJsonObject{{u"id"_s, u"p1"_s}}, QJsonObject{{u"id"_s, u"p3"_s}}}, &hata);
        QVERIFY(!secim);
        QVERIFY(!hata.isEmpty());
    }

    // ----------------------------------------------------------------------------------------------------------- taşıma
    void test_okur_bloklari_atilir()
    {
        TasimaGirdisi fazla;
        fazla.okurBloklari = {u"t1"_s, u"m1"_s, u"y"_s};
        const QJsonArray b{bl(u"y"_s, u"heading_3"_s, u"🔖 Yer imleri"_s), bl(u"t1"_s, u"toggle"_s, u"Bölüm"_s),
            bl(u"m1"_s, u"paragraph"_s, u"Kitap metni."_s, 1)};
        const TasimaPlani p = kayitli::tasima(TasimaGirdisi{}, fazla, belge(b), SIMDI, ISTANBUL);
        QVERIFY(!p.birlestirilemez);
        QVERIFY(p.partiler.isEmpty());
    }

    // C6 (Aşama 3): fazla sayfanın 📖 başlığı ve ay paragrafları Okur'undur (kaydının taşıma girdisinde); kalana kullanıcı
    // bloğu diye kopyalanmaz, kalıcı ikinci bir günlük olmaz. Yalnız kullanıcının günlüğün arasına koyduğu blok taşınır.
    // Fazlanın katkı ve bitirmelerinin kalana taşınması (K17) A3 genel dalgasında.
    void test_fazladaki_gunluk_kalana_kopyalanmaz()
    {
        EslemeKaydi k;
        k.gunluk.baslik = u"g0"_s;
        k.gunluk.aylar[u"2026-11"_s].blok = u"g11"_s;
        k.gunluk.aylar[u"2026-12"_s].blok = u"g12"_s;
        k.bitirmeler = {Bitirme{SIMDI, 24}};
        const TasimaGirdisi fazla = k.tasimaGirdisi();
        const QJsonArray b{bl(u"g0"_s, u"heading_3"_s, u"📖 Okuma günlüğü"_s),
            bl(u"g11"_s, u"paragraph"_s, u"30 Kas 2026 · 35 dk · Birinci Söz → İkinci Söz"_s),
            bl(u"u1"_s, u"paragraph"_s, u"Kendi notum"_s),
            bl(u"g12"_s, u"paragraph"_s, u"1 Ara 2026 · 25 dk · İkinci Söz\n14 Ara 2026 · 1 sa 1 dk · Kitabı bitirdin"_s)};
        const TasimaPlani p = kayitli::tasima(TasimaGirdisi{}, fazla, belge(b), SIMDI, ISTANBUL);
        QVERIFY(!p.birlestirilemez);
        QCOMPARE(p.partiler.size(), 1);
        QCOMPARE(p.partiler[0].fazlaBloklari, QStringList{u"u1"_s});
        QCOMPARE(metinler(p.partiler[0].bloklar),
            (QStringList{gri(u"Başka bir cihazın sayfasından taşındı · 14 Ara 2026"_s), u"Kendi notum"_s}));
    }

    void test_eksik_not_tasinir()
    {
        const OrnekFazla f;
        const TasimaPlani p = kayitli::tasima(TasimaGirdisi{}, f.girdi, belge(f.bloklar), SIMDI, ISTANBUL);
        QVERIFY(!p.birlestirilemez);
        QCOMPARE(p.partiler.size(), 2);
        const TasimaPartisi& a = p.partiler[0];
        QCOMPARE(a.not_, u"n2"_s);
        QVERIFY(!a.surum);
        QCOMPARE(a.capa, (QJsonObject{{u"position"_s, u"last"_s}}));
        QCOMPARE(a.fazlaBloklari, (QStringList{u"x1"_s, u"x2"_s, u"s1"_s, u"s2"_s}));
        QCOMPARE(metinler(a.bloklar).first(), u"Not iki"_s);
        QCOMPARE(goreliler(a.bloklar), (QList<int>{0, 1, 0, 1}));
        for (const QJsonValue& v : a.bloklar) {
            QVERIFY(!v.toObject().contains(u"id"_s));
            QVERIFY(!v.toObject().contains(u"indent"_s));
        }
        QCOMPARE(p.partiler[1].not_, u"n3"_s);
        QCOMPARE(p.partiler[1].fazlaBloklari, QStringList{u"y1"_s});

        // Yürütücüyle: not kalanın kaydına yeni kimlikleriyle girer (kendi, zemin, sürüm eşlenir; komşuluk bilinmez).
        SahteSayfa kalan, fazla;
        for (const QJsonValue& v : f.bloklar) {
            const QJsonObject o = v.toObject();
            const QString ust = o.value(u"indent"_s).toInt() == 0 ? QString() : (o.value(u"id"_s) == u"m1"_s ? u"t1"_s : o.value(u"id"_s) == u"x2"_s ? u"x1"_s : u"s1"_s);
            QJsonObject alan = o;
            alan.remove(u"id"_s);
            alan.remove(u"indent"_s);
            fazla.d.insert(o.value(u"id"_s).toString(), SahteSayfa::Dugum{alan, ust, {}});
            if (ust.isEmpty())
                fazla.kok << o.value(u"id"_s).toString();
            else
                fazla.d[ust].cocuk << o.value(u"id"_s).toString();
        }
        EslemeKaydi fk;
        fk.bolumler << EslemeKaydi::Bolum{u"0.0-0.10"_s, u"t1"_s, {u"m1"_s}, {}, {}, {}};
        for (auto it = f.girdi.notlar.cbegin(); it != f.girdi.notlar.cend(); ++it) fk.notlar.insert(it.key(), it.value());
        const auto fp = fk.parcalar();
        for (auto it = fp.cbegin(); it != fp.cend(); ++it) fazla.ozellikler.insert(it.key(), it.value());
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(CiftBirlestirici::birlestir(kalan, {CiftBirlestirici::Fazla{u"F"_s, &fazla}},
                     [&](const QString&, QString*) { return fazla.arsiv = true; }, defteri(kalan), {}, SIMDI, ISTANBUL,
                     &sonuc, &hata),
            qPrintable(hata));
        QVERIFY(fazla.arsiv);
        const EslemeKaydi k = kalan.kayit();
        QVERIFY(k.tasinan.isEmpty());
        QVERIFY(k.notlar.contains(u"n2"_s) && k.notlar.contains(u"n3"_s));
        const EslemeKaydi::Not n2 = k.notlar[u"n2"_s];
        QCOMPARE(n2.bloklar.size(), 2);
        QCOMPARE(kalan.metni(n2.bloklar[0]), u"Not iki"_s);
        QCOMPARE(kalan.metni(n2.bloklar[1]), u"alt satır"_s);
        QCOMPARE(n2.kendi, n2.bloklar);
        QCOMPARE(n2.zemin.keys(), QStringList{n2.bloklar[0]});
        QCOMPARE(n2.surum.size(), 2);
        for (auto it = n2.surum.cbegin(); it != n2.surum.cend(); ++it) QVERIFY(kalan.d.contains(it.key()));
        QVERIFY(n2.komsu.isEmpty());
        QCOMPARE(kalan.duzen(), (QStringList{u"0|paragraph|Not iki"_s, u"1|bulleted_list_item|alt satır"_s,
                                    u"0|paragraph|"_s + gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s), u"1|paragraph|eski"_s,
                                    u"0|paragraph|Not üç"_s}));
        QVERIFY(kalan.defter.value(u"cift"_s).isEmpty());
    }

    void test_ayni_not_atilir()
    {
        const OrnekFazla f;
        TasimaGirdisi kalan;
        EslemeKaydi::Not n2;
        n2.bloklar = {u"k1"_s};
        n2.ozet = NotBloklari::ozet(QJsonArray{f.bloklar[2], f.bloklar[3]});
        kalan.notlar.insert(u"n2"_s, n2);
        TasimaPlani p = kayitli::tasima(kalan, f.girdi, belge(f.bloklar), SIMDI, ISTANBUL);
        // Not aynı: satırları atılır, ama fazla notun kendi sürüm blokları kalan notun altına taşınır (I2).
        QCOMPARE(p.partiler.size(), 2);
        QVERIFY(p.partiler[0].surum);
        QCOMPARE(p.partiler[0].not_, u"n2"_s);
        QCOMPARE(p.partiler[0].capa, (QJsonObject{{u"after"_s, u"k1"_s}}));
        QCOMPARE(metinler(p.partiler[0].bloklar), (QStringList{gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s), u"eski"_s}));
        QCOMPARE(goreliler(p.partiler[0].bloklar), (QList<int>{0, 1}));
        QCOMPARE(p.partiler[0].fazlaBloklari, (QStringList{u"s1"_s, u"s2"_s}));
        QCOMPARE(p.partiler[1].not_, u"n3"_s);
        // Kalan notun altında aynı sürüm zaten varsa taşınmaz.
        kalan.surumImzalari[u"n2"_s].insert(CiftBirlestirici::surumGrubuImzasi(QJsonArray{f.bloklar[4], f.bloklar[5]}));
        p = kayitli::tasima(kalan, f.girdi, belge(f.bloklar), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 1);
        QCOMPARE(p.partiler[0].not_, u"n3"_s);
    }

    void test_farkli_not_onceki_surum()
    {
        const OrnekFazla f;
        TasimaGirdisi kalan;
        EslemeKaydi::Not n2;
        n2.bloklar = {u"k1"_s, u"k2"_s};
        n2.ozet = u"baska"_s;
        kalan.notlar.insert(u"n2"_s, n2);
        TasimaPlani p = kayitli::tasima(kalan, f.girdi, belge(f.bloklar), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 2);
        const TasimaPartisi& s = p.partiler[0];
        QVERIFY(s.surum);
        QCOMPARE(s.not_, u"n2"_s);
        QCOMPARE(s.capa, (QJsonObject{{u"after"_s, u"k2"_s}}));
        // Fazla notun metni "Önceki sürüm · Çift sayfa", ardından fazla notun kendi sürüm blokları (I2), tek partide.
        QCOMPARE(metinler(s.bloklar),
            (QStringList{gri(u"Önceki sürüm · Çift sayfa · 14 Ara 2026 09:05"_s), u"Not iki"_s, u"alt satır"_s,
                gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s), u"eski"_s}));
        QCOMPARE(goreliler(s.bloklar), (QList<int>{0, 1, 2, 0, 1}));
        QCOMPARE(s.fazlaBloklari, (QStringList{u"x1"_s, u"x2"_s, u"s1"_s, u"s2"_s}));
        // Kalan notun güncel metniyle aynıysa sürüm eklenmez (P35); fazla notun sürüm blokları yine taşınır.
        kalan.notlar[u"n2"_s].ozet = NotBloklari::ozet(QJsonArray{f.bloklar[2], f.bloklar[3]});
        p = kayitli::tasima(kalan, f.girdi, belge(f.bloklar), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 2);
        QCOMPARE(metinler(p.partiler[0].bloklar), (QStringList{gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s), u"eski"_s}));

        // Yürütücüyle: sürüm blokları kalan notun altında ve kaydında.
        CiftKurulumu c;
        // Fazlada n1'in metni farklı (öbür cihaz değiştirmiş).
        const QString x = c.fazla.kayit().notlar[u"n1"_s].bloklar.first();
        c.fazla.d[x].alan[u"text"_s] = u"Birinci not (öbür cihaz)"_s;
        c.fazla.degisme = SIMDI;   // sürüm başlığının tarihi fazlanın son değişmesi
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        const EslemeKaydi k = c.kalan.kayit();
        const QStringList satirlar = c.kalan.duzen();
        const QString kalanNot = k.notlar[u"n1"_s].bloklar.first();
        const int i = int(satirlar.indexOf(u"0|paragraph|Birinci not"_s));
        QVERIFY(i >= 0);
        QCOMPARE(satirlar.value(i + 1), u"0|paragraph|"_s + gri(u"Önceki sürüm · Çift sayfa · 14 Ara 2026 09:05"_s));
        QCOMPARE(satirlar.value(i + 2), u"1|paragraph|Birinci not (öbür cihaz)"_s);
        QCOMPARE(k.notlar[u"n1"_s].surum.size(), 2);
        QCOMPARE(k.notlar[u"n1"_s].bloklar.first(), kalanNot);
    }

    void test_serbest_bloklar_sona()
    {
        TasimaGirdisi fazla;
        fazla.okurBloklari = {u"t1"_s, u"m1"_s};
        const QJsonArray b{bl(u"t1"_s, u"toggle"_s, u"Bölüm"_s), bl(u"m1"_s, u"paragraph"_s, u"Kitap."_s, 1),
            bl(u"u0"_s, u"paragraph"_s, u"toggle içinde"_s, 1), bl(u"u1"_s, u"paragraph"_s, u"bir"_s),
            bl(u"u2"_s, u"checkbox"_s, u"iki"_s, 1), bl(u"u3"_s, u"quote"_s, u"üç"_s)};
        TasimaGirdisi kalan;
        TasimaPlani p = kayitli::tasima(kalan, fazla, belge(b), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 1);
        const TasimaPartisi& s = p.partiler[0];
        QCOMPARE(s.capa, (QJsonObject{{u"position"_s, u"last"_s}}));
        QVERIFY(s.not_.isEmpty());
        QCOMPARE(metinler(s.bloklar), (QStringList{gri(u"Başka bir cihazın sayfasından taşındı · 14 Ara 2026"_s),
                                          u"toggle içinde"_s, u"bir"_s, u"iki"_s, u"üç"_s}));
        QCOMPARE(goreliler(s.bloklar), (QList<int>{0, 0, 0, 1, 0}));
        QCOMPARE(s.bloklar[3].toObject().value(u"type"_s).toString(), u"checkbox"_s);
        QCOMPARE(s.fazlaBloklari, (QStringList{u"u0"_s, u"u1"_s, u"u2"_s, u"u3"_s}));
        QCOMPARE(s.fazlaImzalari.size(), s.fazlaBloklari.size());
        QCOMPARE(s.fazlaImzalari[1], CiftBirlestirici::kopyaImzasi(b[3].toObject()));
        // İmleç doluyken ikinci taşıma boş; yeni blok etiketsiz gelir.
        for (int i = 0; i < s.fazlaBloklari.size(); ++i) kalan.tasinan[u"F"_s].insert(s.fazlaBloklari[i], s.fazlaImzalari[i]);
        QVERIFY(kayitli::tasima(kalan, fazla, belge(b), SIMDI, ISTANBUL).partiler.isEmpty());
        QJsonArray b2 = b;
        b2 << bl(u"u4"_s, u"paragraph"_s, u"sonradan"_s);
        p = kayitli::tasima(kalan, fazla, belge(b2), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 1);
        QCOMPARE(metinler(p.partiler[0].bloklar), QStringList{u"sonradan"_s});
        // Kopyalanmış blok fazlada sonradan değişti (I1): yeniden, "(değişti)" etiketiyle taşınır; eskisi kalanda kalır.
        b2[4] = bl(u"u2"_s, u"checkbox"_s, u"iki (düzeltildi)"_s, 1);
        p = kayitli::tasima(kalan, fazla, belge(b2), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 1);
        QCOMPARE(metinler(p.partiler[0].bloklar),
            (QStringList{gri(u"Başka bir cihazın sayfasından taşındı (değişti) · 14 Ara 2026"_s), u"iki (düzeltildi)"_s, u"sonradan"_s}));
        QCOMPARE(goreliler(p.partiler[0].bloklar), (QList<int>{0, 0, 0}));
        QCOMPARE(p.partiler[0].fazlaBloklari, (QStringList{u"u2"_s, u"u4"_s}));
        // 256'dan uzun: üst düzey sınırlarda partilere bölünür, etiket yalnız ilkinde.
        QJsonArray uzun{bl(u"t1"_s, u"toggle"_s, u"Bölüm"_s)};
        for (int i = 0; i < 300; ++i) uzun << bl(u"v%1"_s.arg(i), u"paragraph"_s, u"satır %1"_s.arg(i));
        p = kayitli::tasima(TasimaGirdisi{}, fazla, belge(uzun), SIMDI, ISTANBUL);
        QCOMPARE(p.partiler.size(), 2);
        QCOMPARE(p.partiler[0].bloklar.size(), SayfaYazici::BLOK_SINIRI);
        QCOMPARE(p.partiler[0].fazlaBloklari.size(), SayfaYazici::BLOK_SINIRI - 1);
        QCOMPARE(p.partiler[1].bloklar.size(), 300 - (SayfaYazici::BLOK_SINIRI - 1));
    }

    void test_temsil_edilemez_birlestirilmez()
    {
        TasimaGirdisi fazla;
        const QJsonArray b{bl(u"u1"_s, u"paragraph"_s, u"bir"_s),
            QJsonObject{{u"id"_s, u"tb"_s}, {u"type"_s, u"table"_s}, {u"columns"_s, QJsonArray{QJsonObject{}}}}};
        TasimaPlani p = kayitli::tasima(TasimaGirdisi{}, fazla, belge(b), SIMDI, ISTANBUL);
        QVERIFY(p.birlestirilemez);
        QCOMPARE(p.neden, CiftBirlestirici::NEDEN_KOPYA);
        QVERIFY(p.partiler.isEmpty());
        // Okumanın uyarısı (motorun gösteremediği içerik) da birleştirmeyi durdurur.
        QJsonObject u = belge(QJsonArray{b[0]});
        u.insert(u"warnings"_s, QJsonArray{QJsonObject{{u"message"_s, u"x"_s}}});
        p = kayitli::tasima(TasimaGirdisi{}, fazla, u, SIMDI, ISTANBUL);
        QVERIFY(p.birlestirilemez);
        QCOMPARE(p.neden, CiftBirlestirici::NEDEN_KOPYA);

        // Yürütücüyle: hiçbir şey yazılmaz, arşiv yok, engel.
        CiftKurulumu c;
        c.fazla.d.insert(u"tablo"_s, SahteSayfa::Dugum{QJsonObject{{u"type"_s, u"table"_s}}, {}, {}});
        c.fazla.kok << u"tablo"_s;
        const int yama = c.kalan.yamaSayisi;
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        QVERIFY(sonuc.engel);
        QCOMPARE(sonuc.engelFazlalar, QStringList{u"F"_s});
        QCOMPARE(sonuc.engelNedeni, CiftBirlestirici::NEDEN_KOPYA);
        QVERIFY(sonuc.arsivlenen.isEmpty());
        QVERIFY(!c.fazla.arsiv);
        QCOMPARE(c.kalan.yamaSayisi, yama);
    }

    void test_fazla_kaydi_bozuk_birlestirilmez()
    {
        const OrnekFazla f;
        for (int durum = 0; durum < 3; ++durum) {
            TasimaGirdisi g = f.girdi;
            (durum == 0 ? g.bozuk : durum == 1 ? g.eksikParca : g.yeniSurum) = true;
            const TasimaPlani p = kayitli::tasima(TasimaGirdisi{}, g, belge(f.bloklar), SIMDI, ISTANBUL);
            QVERIFY(p.birlestirilemez);
            QVERIFY(p.partiler.isEmpty());
            QCOMPARE(p.neden, durum == 2 ? CiftBirlestirici::NEDEN_YENI : CiftBirlestirici::NEDEN_BOZUK);
            QVERIFY(!p.neden.isEmpty());
        }
    }

    void test_kalan_yeni_surum_yazilmaz()
    {
        CiftKurulumu c;
        c.kalan.ozellikler[EslemeKaydi::parcaAnahtari(0)] = u"{\"s\":4,\"q\":16}"_s;
        const int yama = c.kalan.yamaSayisi;
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY(!c.birlestir(&sonuc, &hata));
        QVERIFY(sonuc.guncelle);
        QCOMPARE(hata, SayfaYazici::GUNCELLE_HATASI);
        QCOMPARE(c.kalan.yamaSayisi, yama);
        QVERIFY(!c.fazla.arsiv);
    }

    void test_yarida_kalan_birlestirme_ikilenmez()
    {
        const QStringList tasinanlar{u"İkinci not"_s, u"Üçüncü not"_s, u"ikinci satırı"_s, u"Serbest yazı"_s, u"Liste başı"_s,
            u"iç satır"_s};
        const auto denetle = [&](CiftKurulumu& c) {
            for (const QString& m : tasinanlar) QVERIFY2(c.sayi(m) == 1, qPrintable(m + u": "_s + QString::number(c.sayi(m))));
            QVERIFY(c.fazla.arsiv);
            const EslemeKaydi k = c.kalan.kayit();
            QVERIFY(k.tasinan.isEmpty());
            for (const QString& n : {u"n2"_s, u"n3"_s}) {
                QVERIFY2(k.notlar.contains(n), qPrintable(n));
                for (const QString& id : k.notlar[n].bloklar) QVERIFY(c.kalan.d.contains(id));
            }
            QCOMPARE(c.kalan.metni(k.notlar[u"n2"_s].bloklar.first()), u"İkinci not"_s);
            QVERIFY(c.kalan.defter.value(u"cift"_s).isEmpty());
            QCOMPARE(k.gerekliSurum(), 1);
        };
        // İkinci partinin PATCH'i düşer (uygulanmadı).
        {
            CiftKurulumu c;
            c.kalan.yamaHatasi = c.kalan.yamaSayisi + 2;
            CiftBirlestirici::Sonuc sonuc;
            QString hata;
            QVERIFY(!c.birlestir(&sonuc, &hata));
            QVERIFY(!sonuc.ertele && !sonuc.guncelle);
            QVERIFY(!c.fazla.arsiv);
            QCOMPARE(c.kalan.kayit().gerekliSurum(), 2);   // ilk parti ve imleci yazıldı
            c.kalan.yamaHatasi = 0;
            QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
            denetle(c);
        }
        // PATCH uygulandı ama yanıtı (oluşan kimlikler) gelmedi (ya da Okur defteri yazamadan kapandı): parti sırası serbest
        // bloklar, n2, n3. Not partisinde niyet defterde kalır, kimlikler imzayla bulunup kayda girer.
        for (int sira = 1; sira <= 3; ++sira) {
            CiftKurulumu c;
            c.kalan.kosulluKesinti = SahteSayfa::KosulluKesinti::Yanit;
            c.kalan.kosulluKesintiSirasi = sira;
            CiftBirlestirici::Sonuc sonuc;
            QString hata;
            QVERIFY(!c.birlestir(&sonuc, &hata));
            QCOMPARE(c.kalan.kayit().gerekliSurum(), 2);   // uygulanan partinin imleci kayıtta
            if (sira > 1) QVERIFY(!c.kalan.defter.value(u"cift"_s).isEmpty());   // not partisinin niyeti kaldı
            QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
            denetle(c);
        }
    }

    void test_arsivden_once_fazla_degisti()
    {
        CiftKurulumu c;
        bool degisti = false;
        c.kalan.yamaOncesi = [&](SahteSayfa&) {
            if (std::exchange(degisti, true)) return;
            c.fazla.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Sonradan eklenen"_s);
            ++c.fazla.surum;
        };
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY(!c.birlestir(&sonuc, &hata));
        QVERIFY(sonuc.ertele);
        QVERIFY(!c.fazla.arsiv);
        QVERIFY(sonuc.arsivlenen.isEmpty());
        QVERIFY(c.kalan.kayit().tasinan.contains(u"F"_s));
        QCOMPARE(c.sayi(u"Serbest yazı"_s), 1);
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        QVERIFY(c.fazla.arsiv);
        QCOMPARE(sonuc.arsivlenen, QStringList{u"F"_s});
        QCOMPARE(c.sayi(u"Serbest yazı"_s), 1);
        QCOMPARE(c.sayi(u"Sonradan eklenen"_s), 1);
        QCOMPARE(c.sayi(u"İkinci not"_s), 1);
        QVERIFY(c.kalan.kayit().tasinan.isEmpty());
        // Arşivlenmiş fazlayla yeniden: hiçbir şey yazılmaz.
        const int yama = c.kalan.yamaSayisi;
        QVERIFY(c.birlestir(&sonuc, &hata));
        QCOMPARE(c.kalan.yamaSayisi, yama);
    }

    void test_birlesen_not_bolumune_tasinir()
    {
        // Birleştirmeden sonra notu bilen cihazın kitap sayfası yazımı notu bölümüne taşır (A1 kuralı); serbest bloklar sonda.
        CiftKurulumu c;
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        QVERIFY(yaz(c.kalan, c.fazlaK));
        SahteSayfa t;
        QVERIFY(yaz(t, c.fazlaK));
        t.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, gri(u"Başka bir cihazın sayfasından taşındı · 14 Ara 2026"_s));
        t.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Serbest yazı"_s);
        const QString ust = t.kullaniciEkle(QJsonObject{{u"position"_s, u"last"_s}}, u"Liste başı"_s);
        t.kullaniciEkle(QJsonObject{{u"inside"_s, ust}, {u"position"_s, u"last"_s}}, u"iç satır"_s);
        QCOMPARE(c.kalan.duzen(), t.duzen());
    }


    // I1: fazlada kopyalandıktan sonra düzeltilen blok yeniden taşınır (serbest blok "(değişti)" etiketiyle, not "Önceki sürüm"
    // olarak); fazla ancak düzeltme de taşınınca arşivlenir.
    void test_arsivden_once_kopyalanmis_blok_degisti()
    {
        CiftKurulumu c;
        c.fazla.degisme = SIMDI;
        const auto bul = [&](const QString& metin) {
            for (auto it = c.fazla.d.cbegin(); it != c.fazla.d.cend(); ++it)
                if (it->alan.value(u"text"_s).toString() == metin) return it.key();
            return QString();
        };
        const QString serbest = bul(u"Serbest yazı"_s);
        const QString not2 = bul(u"İkinci not"_s);
        QVERIFY(!serbest.isEmpty() && !not2.isEmpty());
        // Partiler: serbest bloklar, n2, n3 (+ n2 kimlikleri). Üçüncü PATCH'ten önce öbür cihaz ikisini de düzeltir.
        int yama = 0;
        c.kalan.yamaOncesi = [&](SahteSayfa&) {
            if (++yama != 3) return;
            c.fazla.d[serbest].alan[u"text"_s] = u"Serbest yazı (düzeltildi)"_s;
            c.fazla.d[not2].alan[u"text"_s] = u"İkinci not (düzeltildi)"_s;
            ++c.fazla.surum;
        };
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY(!c.birlestir(&sonuc, &hata));
        QVERIFY(sonuc.ertele);
        QVERIFY(!c.fazla.arsiv);
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        QVERIFY(c.fazla.arsiv);
        QCOMPARE(c.sayi(u"Serbest yazı"_s), 1);
        QCOMPARE(c.sayi(u"Serbest yazı (düzeltildi)"_s), 1);
        QCOMPARE(c.sayi(gri(u"Başka bir cihazın sayfasından taşındı (değişti) · 14 Ara 2026"_s)), 1);
        QCOMPARE(c.sayi(u"İkinci not"_s), 1);
        const QStringList satirlar = c.kalan.duzen();
        const int i = int(satirlar.indexOf(u"0|paragraph|İkinci not"_s));
        QVERIFY(i >= 0);
        QCOMPARE(satirlar.value(i + 1), u"0|paragraph|"_s + gri(u"Önceki sürüm · Çift sayfa · 14 Ara 2026 09:05"_s));
        QCOMPARE(satirlar.value(i + 2), u"1|paragraph|İkinci not (düzeltildi)"_s);
        const EslemeKaydi k = c.kalan.kayit();
        QCOMPARE(k.notlar[u"n2"_s].surum.size(), 2);
        QVERIFY(k.tasinan.isEmpty());
        QVERIFY(c.kalan.defter.value(u"cift"_s).isEmpty());
    }

    // I2: fazla notun "Önceki sürüm" blokları (kullanıcının) kalan notun altına taşınır ve kalan notun sürümü olur.
    void test_fazla_notun_surumleri_tasinir()
    {
        CiftKurulumu c;
        EslemeKaydi fk = c.fazla.kayit();
        const QString son = fk.notlar[u"n1"_s].bloklar.last();
        const QString h = c.fazla.kullaniciEkle(QJsonObject{{u"after"_s, son}}, gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s));
        const QString e = c.fazla.kullaniciEkle(QJsonObject{{u"inside"_s, h}, {u"position"_s, u"last"_s}}, u"eski metin"_s);
        QVERIFY(!h.isEmpty() && !e.isEmpty());
        fk.notlar[u"n1"_s].surum = {{h, u"-"_s}, {e, u"-"_s}};
        const auto fp = fk.parcalar();
        for (auto it = fp.cbegin(); it != fp.cend(); ++it) c.fazla.ozellikler.insert(it.key(), it.value());
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        QVERIFY(c.fazla.arsiv);
        const QStringList satirlar = c.kalan.duzen();
        const int i = int(satirlar.indexOf(u"0|paragraph|Birinci not"_s));
        QVERIFY(i >= 0);
        QCOMPARE(satirlar.value(i + 1), u"0|paragraph|"_s + gri(u"Önceki sürüm · Ofis · 01 Ara 2026 10:00"_s));
        QCOMPARE(satirlar.value(i + 2), u"1|paragraph|eski metin"_s);
        QCOMPARE(c.sayi(u"eski metin"_s), 1);
        const EslemeKaydi k = c.kalan.kayit();
        QCOMPARE(k.notlar[u"n1"_s].surum.size(), 2);
        for (auto it = k.notlar[u"n1"_s].surum.cbegin(); it != k.notlar[u"n1"_s].surum.cend(); ++it)
            QVERIFY(c.kalan.d.contains(it.key()));
    }

    // I3: yarım birleştirmenin arasında kitap sayfası yazımı koşarsa not ikilenmez: (a) n2'nin kimlikleri yalnız defterde
    // (kaydı yazacak PATCH düştü), (b) n2 partisinin yanıtı kayboldu (yalnız niyet).
    void test_araya_kitap_yazimi_girince_not_ikilenmez()
    {
        const auto denetle = [](CiftKurulumu& c) {
            for (const QString& m : {u"İkinci not"_s, u"Üçüncü not"_s, u"Serbest yazı"_s})
                QVERIFY2(c.sayi(m) == 1, qPrintable(m + u": "_s + QString::number(c.sayi(m))));
        };
        for (int durum = 0; durum < 2; ++durum) {
            CiftKurulumu c;
            if (durum == 0) {
                c.kalan.yamaHatasi = c.kalan.yamaSayisi + 3;
            } else {
                c.kalan.kosulluKesinti = SahteSayfa::KosulluKesinti::Yanit;
                c.kalan.kosulluKesintiSirasi = 2;
            }
            CiftBirlestirici::Sonuc sonuc;
            QString hata;
            QVERIFY(!c.birlestir(&sonuc, &hata));
            QVERIFY(!c.kalan.defter.value(u"cift"_s).isEmpty());
            c.kalan.yamaHatasi = 0;
            // Araya bu cihazın kitap sayfası yazımı girer (Okur'da n2 ve n3 var).
            QVERIFY(yaz(c.kalan, c.fazlaK));
            denetle(c);
            QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
            QVERIFY(c.fazla.arsiv);
            QVERIFY(yaz(c.kalan, c.fazlaK));
            denetle(c);
            QVERIFY(c.kalan.defter.value(u"cift"_s).isEmpty());
            QVERIFY(c.kalan.kayit().tasinan.isEmpty());
        }
    }

    // m3: birleştirme ortasında fazla arşivlenirse (kullanıcı ya da öbür cihaz) defterdeki kimlikler kayda girer, sonra silinir.
    void test_birlestirme_ortasinda_fazla_arsivlenirse_not_kayda_girer()
    {
        CiftKurulumu c;
        c.kalan.yamaHatasi = c.kalan.yamaSayisi + 3;
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY(!c.birlestir(&sonuc, &hata));
        c.kalan.yamaHatasi = 0;
        c.fazla.arsiv = true;
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        const EslemeKaydi k = c.kalan.kayit();
        QVERIFY(k.tasinan.isEmpty());
        QVERIFY(k.notlar.contains(u"n2"_s));
        QCOMPARE(c.kalan.metni(k.notlar[u"n2"_s].bloklar.value(0)), u"İkinci not"_s);
        QVERIFY(c.kalan.defter.value(u"cift"_s).isEmpty());
        QVERIFY(yaz(c.kalan, c.fazlaK));
        QCOMPARE(c.sayi(u"İkinci not"_s), 1);
        QCOMPARE(c.sayi(u"Üçüncü not"_s), 1);
    }

    // m12 (§7.3): kalanda Anytype'ta silinmiş not (kayıtta var, blokları yok) fazladan geri getirilmez; öbür notlar taşınır.
    void test_kalanda_silinmis_not_diriltilmez()
    {
        CiftKurulumu c;
        Kurulum k2 = c.kalanK;
        k2.notEkle(u"n2"_s, 1, u"Gama bir."_s, u"İkinci not"_s, 200);
        QVERIFY(yaz(c.kalan, k2));
        QJsonArray sil;
        const EslemeKaydi kk = c.kalan.kayit();
        QVERIFY(kk.notlar.contains(u"n2"_s));
        for (const QString& id : kk.notlar[u"n2"_s].bloklar) sil << QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, id}};
        QString hata;
        QVERIFY2(c.kalan.yamala(sil, &hata), qPrintable(hata));
        QCOMPARE(c.sayi(u"İkinci not"_s), 0);
        CiftBirlestirici::Sonuc sonuc;
        QVERIFY2(c.birlestir(&sonuc, &hata), qPrintable(hata));
        QVERIFY(c.fazla.arsiv);
        QCOMPARE(c.sayi(u"İkinci not"_s), 0);
        QCOMPARE(c.sayi(u"Üçüncü not"_s), 1);
    }

    // m2: birden çok fazlada engel nedeni fazla başına tutulur.
    void test_engel_nedeni_fazla_basina()
    {
        CiftKurulumu c;
        c.fazla.d.insert(u"tablo"_s, SahteSayfa::Dugum{QJsonObject{{u"type"_s, u"table"_s}}, {}, {}});
        c.fazla.kok << u"tablo"_s;
        SahteSayfa g;
        QVERIFY(yaz(g, c.fazlaK));
        g.ozellikler[EslemeKaydi::parcaAnahtari(0)] = u"{bozuk"_s;
        CiftBirlestirici::Sonuc sonuc;
        QString hata;
        QVERIFY2(CiftBirlestirici::birlestir(c.kalan, {CiftBirlestirici::Fazla{u"F"_s, &c.fazla}, CiftBirlestirici::Fazla{u"G"_s, &g}},
                     [](const QString&, QString*) { return false; }, defteri(c.kalan), {}, SIMDI, ISTANBUL, &sonuc, &hata),
            qPrintable(hata));
        QCOMPARE(sonuc.engelFazlalar, (QStringList{u"F"_s, u"G"_s}));
        QCOMPARE(sonuc.engelNedenleri.value(u"F"_s), CiftBirlestirici::NEDEN_KOPYA);
        QCOMPARE(sonuc.engelNedenleri.value(u"G"_s), CiftBirlestirici::NEDEN_BOZUK);
        QCOMPARE(sonuc.engelNedeni, CiftBirlestirici::NEDEN_KOPYA + u", "_s + CiftBirlestirici::NEDEN_BOZUK);
    }

    // A2-7 (I5): ilk deneme algılamadan ve yazımın kesintisiz açılmasından en az 2 dk sonra; alan eşitlenmiş ve yüklenmemiş
    // nesne yokken.
    void test_baslama_bekcisi()
    {
        const QJsonObject esit{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
        const qint64 B = CiftBekcisi::BASLAMA_MS;
        CiftBekcisi b;
        b.yazabilir(true, 1000);
        QCOMPARE(b.bekleme(u"kitap:K"_s, 1000, esit), B);   // algılandı şimdi
        QCOMPARE(b.bekleme(u"kitap:K"_s, 1000 + B - 5, esit), 5);
        QCOMPARE(b.bekleme(u"kitap:K"_s, 1000 + B, esit), 0);
        // Yazım kesildi (kaydetmeyen kip, oturum belirsiz): yeniden açıldıktan 2 dk sonra.
        b.yazabilir(false, 1000 + B);
        QVERIFY(b.bekleme(u"kitap:K"_s, 1000 + B, esit) > 0);
        b.yazabilir(true, 5000 + B);
        QCOMPARE(b.bekleme(u"kitap:K"_s, 5000 + B, esit), B);
        QCOMPARE(b.bekleme(u"kitap:K"_s, 5000 + 2 * B, esit), 0);
        // Alan eşitlenmemiş ya da yüklenmemiş nesne var ya da okunamadı: ERTELEME_MS sonra.
        const qint64 t = 5000 + 2 * B;
        QCOMPARE(b.bekleme(u"kitap:K"_s, t, QJsonObject{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 0}}),
            CiftBirlestirici::ERTELEME_MS);
        QCOMPARE(b.bekleme(u"kitap:K"_s, t, QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 2}}),
            CiftBirlestirici::ERTELEME_MS);
        QCOMPARE(b.bekleme(u"kitap:K"_s, t, QJsonObject{{u"status"_s, u"synced"_s}}), CiftBirlestirici::ERTELEME_MS);
        QCOMPARE(b.bekleme(u"kitap:K"_s, t, QJsonObject{}), CiftBirlestirici::ERTELEME_MS);
        // Yalnız yerel alanda (LocalOnly) başka cihaz yoktur.
        QCOMPARE(b.bekleme(u"kitap:K"_s, t, QJsonObject{{u"status"_s, u"local_only"_s}}), 0);
        // Başka bir iş kendi algılanışından sayar.
        QCOMPARE(b.bekleme(u"kitap:L"_s, t, esit), B);
        CiftBekcisi hic;   // yazımın açıldığı hiç görülmedi
        QCOMPARE(hic.bekleme(u"kitap:K"_s, t, esit), B);
        // m-a: iş bitince algılama unutulur; aynı kitapta sonradan beliren çift yeniden 2 dk bekler.
        b.bitti(u"kitap:K"_s);
        QCOMPARE(b.bekleme(u"kitap:K"_s, t + 10, esit), B);
        // m-c: eski (imzasız) imleçteki blok taşınmış sayılır, yeniden kopyalanmaz.
        TasimaGirdisi fazla;
        const QJsonArray bloklar{bl(u"u1"_s, u"paragraph"_s, u"bir"_s)};
        TasimaGirdisi kalan;
        kalan.tasinan[u"F"_s].insert(u"u1"_s, QString());
        QVERIFY(kayitli::tasima(kalan, fazla, belge(bloklar), SIMDI, ISTANBUL).partiler.isEmpty());
    }

    // ---------------------------------------------------------------------------------------------------------- tarama
    void test_engel_tarama()
    {
        const auto engelS = [](const QStringList& f, const QString& n, int surum, qint64 zaman) {
            return QString::fromUtf8(QJsonDocument(QJsonObject{{u"f"_s, QJsonArray::fromStringList(f)}, {u"n"_s, n},
                {u"s"_s, surum}, {u"z"_s, zaman}}).toJson(QJsonDocument::Compact));
        };
        const auto engel = [&](const QStringList& f, const QString& n) { return engelS(f, n, EslemeKaydi::SURUM, SIMDI - 1000); };
        const auto tara = [](const QList<std::pair<QString, QString>>& d) { return kayitli::tara(d, SIMDI); };
        CiftTaramasi t = tara({{u"anytype.cift.K1"_s, u"[\"f1\"]"_s},
            {u"anytype.cift.K1.engel"_s, engel({u"f1"_s}, u"neden bir"_s)}});
        QVERIFY(t.isler.isEmpty());   // aynı küme: iş eklenmez
        QVERIFY(t.silinecek.isEmpty());
        QCOMPARE(t.uyarilar.size(), 1);
        QCOMPARE(t.uyarilar[0], (CiftTaramasi::Uyari{u"kitap"_s, u"K1"_s, u"neden bir"_s}));
        // Küme değişti: iş eklenir, engelli fazla için uyarı sürer.
        t = tara({{u"anytype.cift.K2"_s, u"[\"f1\",\"f2\"]"_s},
            {u"anytype.cift.K2.engel"_s, engel({u"f1"_s}, u"n"_s)}});
        QCOMPARE(t.isler, QStringList{u"kitap:K2"_s});
        QCOMPARE(t.uyarilar.size(), 1);
        // Küme boşaldı: anahtar ve engel silinir, uyarı yok.
        t = tara({{u"anytype.cift.K3"_s, u"[]"_s}, {u"anytype.cift.K3.engel"_s, engel({u"f1"_s}, u"n"_s)},
            {u"anytype.cift.K4"_s, QString()}});
        QCOMPARE(t.isler, QStringList{});
        QCOMPARE(t.uyarilar.size(), 0);
        QCOMPARE(QSet<QString>(t.silinecek.begin(), t.silinecek.end()),
            (QSet<QString>{u"anytype.cift.K3"_s, u"anytype.cift.K3.engel"_s, u"anytype.cift.K4"_s}));
        // Kelime sayfası anahtarı kelime işi üretir; Lügat engeli uyarıdır.
        t = tara({{u"anytype.cift.kelime.abc"_s, u"[\"f\"]"_s},
            {u"anytype.lugat.engel"_s, engel({u"f"_s}, u"n2"_s)}});
        QCOMPARE(t.isler, QStringList{u"kelime:abc"_s});
        QCOMPARE(t.uyarilar.size(), 1);
        QCOMPARE(t.uyarilar[0].tur, u"lugat"_s);
        QCOMPARE(t.uyarilar[0].neden, u"n2"_s);
        // m1: engel bir gün sonra ya da Okur'un kayıt sürümü değişince (güncellendi) yeniden denenir; uyarı sürer.
        const QString kume = u"[\"f1\"]"_s;
        t = tara({{u"anytype.cift.K5"_s, kume},
            {u"anytype.cift.K5.engel"_s, engelS({u"f1"_s}, u"n"_s, EslemeKaydi::SURUM, SIMDI - CiftBirlestirici::ENGEL_YENIDEN_MS)}});
        QCOMPARE(t.isler, QStringList{u"kitap:K5"_s});
        QCOMPARE(t.uyarilar.size(), 1);
        t = tara({{u"anytype.cift.K5"_s, kume},
            {u"anytype.cift.K5.engel"_s, engelS({u"f1"_s}, u"n"_s, EslemeKaydi::SURUM - 1, SIMDI - 1000)}});
        QCOMPARE(t.isler, QStringList{u"kitap:K5"_s});
        t = tara({{u"anytype.cift.K5"_s, kume}, {u"anytype.cift.K5.engel"_s, u"{\"f\":[\"f1\"],\"n\":\"n\"}"_s}});
        QCOMPARE(t.isler, QStringList{u"kitap:K5"_s});   // sürümü ve zamanı olmayan (eski) engel
    }

    // ----------------------------------------------------------------------------------------------------- kayıt sürümü
    void test_kayit_surumu()
    {
        const EslemeKaydi a1 = ornekKayit();
        const QString j1 = a1.yaz();
        const auto p1 = a1.parcalar();
        QVERIFY(j1.contains(u"\"s\":1"_s));
        QVERIFY(!j1.contains(u"\"ta\""_s));
        EslemeKaydi k = tasinanliKayit();   // OrtakSenaryo.h (kayit.json da bundan): ornekKayit + ta[F] = {b1, b2}
        QCOMPARE(k.gerekliSurum(), 2);
        const QString j2 = k.yaz();
        QVERIFY(j2.contains(u"\"s\":2"_s));
        QVERIFY2(j2.contains(u"\"ta\":{\"F\":{\"b1\":\"0123456789ab\",\"b2\":\"ba9876543210\"}}"_s), qPrintable(j2));
        const EslemeKaydi c = EslemeKaydi::coz(j2);
        QVERIFY(!c.bozuk && !c.yeniSurum);
        QVERIFY(c == k);
        const auto p2 = k.parcalar();
        QVERIFY(p2.value(EslemeKaydi::parcaAnahtari(0)).contains(u"\"s\":2"_s));
        QJsonObject oz;
        for (auto it = p2.cbegin(); it != p2.cend(); ++it) oz.insert(it.key(), it.value());
        const EslemeKaydi c2 = EslemeKaydi::parcalardan(oz);
        QVERIFY(!c2.bozuk && !c2.eksikParca && !c2.yeniSurum);
        QCOMPARE(c2.tasinan, k.tasinan);
        QVERIFY(!c2.kimlikler().contains(u"b1"_s));
        // Yalnız baş parça değişir.
        QJsonObject p1j;
        for (auto it = p1.cbegin(); it != p1.cend(); ++it) p1j.insert(it.key(), it.value());
        QCOMPARE(k.degisenParcalar(p1j).keys(), QStringList{EslemeKaydi::parcaAnahtari(0)});
        // İmleç boşalınca Aşama 1 kaydı bayt bayt aynı.
        k.tasinan.clear();
        QCOMPARE(k.gerekliSurum(), 1);
        QCOMPARE(k.yaz(), j1);
        QCOMPARE(k.parcalar(), p1);
        // Bilinmeyen daha yeni sürüm.
        QVERIFY(EslemeKaydi::coz(u"{\"s\":4,\"b\":\"başka biçim\"}"_s).yeniSurum);
        QVERIFY(EslemeKaydi::parcalardan(QJsonObject{{EslemeKaydi::parcaAnahtari(0), u"{\"s\":4,\"q\":16}"_s}}).yeniSurum);
        // Bozuk imleç kaydı bozar.
        const QString taMetni = u"\"ta\":{\"F\":{\"b1\":\"0123456789ab\",\"b2\":\"ba9876543210\"}}"_s;
        QVERIFY(EslemeKaydi::coz(QString(j2).replace(taMetni, u"\"ta\":[1]"_s)).bozuk);
        // m-c: 2ebd108'in dizi biçimli imleci kaydı bozmaz; imzasız ("") okunur, taşınmış sayılır.
        const EslemeKaydi eski = EslemeKaydi::coz(QString(j2).replace(taMetni, u"\"ta\":{\"F\":[\"b1\"]}"_s));
        QVERIFY(!eski.bozuk);
        QCOMPARE(eski.tasinan.value(u"F"_s), (QMap<QString, QString>{{u"b1"_s, QString()}}));
    }

    void test_kisa_tarih()
    {
        QCOMPARE(kayitli::kisaTarih(u"dakika"_s, SIMDI, ISTANBUL), u"14 Ara 2026 09:05"_s);
        QCOMPARE(kayitli::kisaTarih(u"gun"_s, SIMDI, ISTANBUL), u"14 Ara 2026"_s);
        const qint64 t = QDateTime(QDate(2026, 2, 3), QTime(7, 4), ISTANBUL).toMSecsSinceEpoch();
        QCOMPARE(kayitli::kisaTarih(u"dakika"_s, t, ISTANBUL), u"03 Şub 2026 07:04"_s);
        QCOMPARE(kayitli::kisaTarih(u"gun"_s, t, ISTANBUL), u"3 Şub 2026"_s);
        // QLocale'in Türkçe kısa ay adlarıyla aynı (fikstürler değişmez).
        for (int ay = 1; ay <= 12; ++ay) {
            const QDateTime z(QDate(2026, ay, 9), QTime(23, 59), ISTANBUL);
            QCOMPARE(kayitli::kisaTarih(u"dakika"_s, z.toMSecsSinceEpoch(), ISTANBUL),
                QLocale(QLocale::Turkish, QLocale::Turkey).toString(z, u"dd MMM yyyy HH:mm"_s));
        }
    }

    void test_kalmis_imlec()
    {
        // Kitap sayfası yazımı imleci korur; fazla artık yoksa (arşivde) siler ve kayıt Aşama 1 biçimine bayt bayt döner.
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        EslemeKaydi kk = s.kayit();
        kk.tasinan.insert(u"F"_s, {{u"z"_s, u"0123456789ab"_s}});
        const auto p = kk.parcalar();
        for (auto it = p.cbegin(); it != p.cend(); ++it) s.ozellikler.insert(it.key(), it.value());
        k.notEkle(u"n9"_s, 1, u"Gama bir."_s, u"Yeni not"_s, 900);   // yazım bir şey değiştirsin
        QVERIFY(yaz(s, k));
        QCOMPARE(s.kayit().tasinan.value(u"F"_s).keys(), QStringList{u"z"_s});
        QStringList sorulan;
        IcerikKaynagi ic = k.icerik();
        ic.fazlaYasiyor = [&](const QString& f) {
            sorulan << f;
            return true;
        };
        QString hata;
        SayfaYazici::YerelDefter d = defteri(s);
        QVERIFY2(SayfaYazici::sayfayiYaz(s, k.plan(), ic, {}, &hata, INT_MAX, nullptr, &d), qPrintable(hata));
        QCOMPARE(sorulan, QStringList{u"F"_s});
        QCOMPARE(s.kayit().gerekliSurum(), 2);
        ic.fazlaYasiyor = [](const QString&) { return false; };
        QVERIFY2(SayfaYazici::sayfayiYaz(s, k.plan(), ic, {}, &hata, INT_MAX, nullptr, &d), qPrintable(hata));
        QVERIFY(s.kayit().tasinan.isEmpty());
        QVERIFY(s.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().contains(u"\"s\":1"_s));
        // Aynı içerikte yazılmış A1 sayfasıyla kayıt aynı.
        SahteSayfa t;
        QVERIFY(yaz(t, k));
        for (int i = 0; i < EslemeKaydi::PARCA_SAYISI; ++i)
            QCOMPARE(s.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty(),
                t.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty());
    }

    // ----------------------------------------------------------------------------------------- A1 gerileme (K4)
    void test_yerinde_olmayan_not_tasinir()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList temiz = s.duzen();
        // Kullanıcı notu sayfanın sonuna taşımış (ya da not başka bir sayfadan sona kopyalanmış).
        const QStringList bloklar = s.kayit().notlar[u"n1"_s].bloklar;
        QVERIFY(!bloklar.isEmpty());
        QString hata;
        QJsonArray tasi;
        for (const QString& id : bloklar) tasi << QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, id}, {u"position"_s, u"last"_s}};
        QVERIFY2(s.yamala(tasi, &hata), qPrintable(hata));
        QVERIFY(s.duzen() != temiz);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temiz);
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiCift() { return new TstAnytypeCift; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(TstAnytypeCift)
#endif
#include "tst_anytype_cift.moc"
