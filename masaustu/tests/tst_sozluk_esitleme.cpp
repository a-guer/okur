// Sözlük ad alanlarının eşitleme motorunda uygulanması (Task 4): gerçek Depo (geçici SQLite) + SahteEsitlemeSunucusu
// + SozlukYazici, elle saat. "Telefon" sunucuya doğrudan yazan öbür cihazdır (kendi kurulum kimliğiyle).
// Spec Kabul 1 (G-sayaç toplamı) ve Kabul 2'nin (bakış telefona gider, telefonda listeden çıkarılan düşer)
// masaüstü yanı, GERI_GONDER, push reddinde kazananın birleşmesi, BEKLET karşılığı, sayfa önceliği, döküm süzgeci
// ve Review Focus "gizleme ve açma, son yazan kazanır".

#include <QtTest>

#include <QFile>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/sozluk/SozlukYazici.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace D = kelam::esitleme_durum;

namespace {

const QString KURULUM = u"0123456789abcdef0123456789abcdef"_s;   // masaüstü kurulum kimliği
const QString TELEFON = u"t1e5c0ffee0000000000000000000001"_s;   // telefonun kurulum kimliği (32 hane)
const QString MASAUSTU_TOKEN = u"masaustu"_s;
const qint64 BASLANGIC = 1'764'600'000'000;

const QString IHLAS = u"ihlas|694355"_s;
const QString X_K = u"x|k"_s;

QString telefonHlc(qint64 ms) { return Hlc::bicim(ms, 0, TELEFON); }

BakSonucu fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return sozluk_json::bak(f.readAll());
}

QJsonObject sozcukBelgesi(qint64 ilk, qint64 son, const QString& tur = TUR_ILGILI)
{
    return QJsonObject{{u"gorunen"_s, u"X"_s},           {u"katliAnahtar"_s, u"x"_s}, {u"tdvBaslik"_s, u"X"_s},
                       {u"tdvTanim"_s, u"x tanımı"_s},    {u"tdvTur"_s, tur},          {u"favori"_s, false},
                       {u"favoriTarih"_s, QJsonValue::Null}, {u"ilkBakis"_s, ilk},      {u"sonBakis"_s, son}};
}

QJsonObject bakisBelgesi(const QString& sozcuk, qint64 tarih = 700)
{
    return QJsonObject{{u"sozcuk"_s, sozcuk},         {u"kitapId"_s, u"herkul:risale:sozler"_s}, {u"bolum"_s, 3},
                       {u"konum"_s, 42},              {u"locatorJson"_s, QJsonValue::Null},
                       {u"cevreMetin"_s, u"çevre"_s}, {u"tarih"_s, tarih},                     {u"katliYazilis"_s, u"x"_s}};
}

QSet<QString> anahtarlar(const QJsonObject& o)
{
    const QStringList l = o.keys();
    return {l.begin(), l.end()};
}

struct Ortam {
    QTemporaryDir dizin;
    qint64 saat = BASLANGIC;
    Depo depo{dizin.filePath(u"kelam.sqlite"_s)};
    Hlc hlc{KURULUM, [this] { return saat; }};
    BlobDeposu blob{dizin.filePath(u"blob"_s)};
    SahteEsitlemeSunucusu sunucu{[this] { return saat; }};
    std::unique_ptr<EsitlemeSunucusu> istemci = sunucu.istemci(MASAUSTU_TOKEN);
    EsitlemeMotoru motor{depo, hlc, blob, [this] { return saat; }};
    SozlukYazici yazici{depo, hlc, [this] { return saat; }};
    QList<std::pair<QString, QString>> uygulananlar;
    const BakisYeri yer{u"herkul:risale:sozler"_s, 3, 120, u"{\"k\":1}"_s, u"bağlam metni"_s};

    Ortam()
    {
        if (!depo.ac())
            qFatal("depo açılamadı");
        motor.uygulandiginda([this](const QString& ns, const QString& key) { uygulananlar.append({ns, key}); });
    }
    bool onayla() { return motor.onayVer(*istemci) == DonguSonucu::Tamam; }
    DonguSonucu dongu() { return motor.dongu(*istemci); }
    SozlukOzeti ozet() const { return SozlukOzeti::kur(depo); }
    QString durum(const QString& a) const { return depo.durum(a).value_or(QString()); }
    int gonderSayisi() const { return int(sunucu.gonderilenler().size()); }
    QJsonObject sunucuBelgesi(const QString& ns, const QString& key) const
    {
        const auto k = sunucu.kayit(ns, key);
        return k && k->doc ? *k->doc : QJsonObject{};
    }
    QString bakIhlas()
    {
        const std::optional<QString> s =
            yazici.bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, yer, QUuid::createUuid().toString(QUuid::WithoutBraces));
        if (!s)
            qFatal("bakisKaydet yazmadı");
        return *s;
    }
    QStringList tdvMaddeleri() const
    {
        QStringList l;
        for (const TdvSatiri& s : ozet().tdvListesi())
            l << s.tdvId;
        l.sort();
        return l;
    }
};

} // namespace

class TstSozlukEsitleme : public QObject {
    Q_OBJECT

private slots:
    // Spec Kabul 1: telefonda 3, masaüstünde 2 açılış → iki yanda toplam 5; telefonun payına dokunulmaz.
    void acilis_g_sayaci_iki_cihaz_toplami_bes()
    {
        Ortam o;
        const QString telefonPayi = acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, TELEFON);
        const QString kendiPayi = acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, KURULUM);
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, telefonPayi, QJsonObject{{u"sayi"_s, 3}, {u"son"_s, BASLANGIC - 9000}},
                              telefonHlc(BASLANGIC - 9000));
        const auto telefonKaydi = o.sunucu.kayit(sozluk_ns::ACILIS, telefonPayi);
        QVERIFY(o.onayla());
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.saat += 10;
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.ozet().acilis(u"tdv"_s, u"ihlas"_s), 5);
        QCOMPARE(o.sunucuBelgesi(sozluk_ns::ACILIS, kendiPayi).value(u"sayi"_s).toInt(), 2);
        QCOMPARE(o.sunucu.kayit(sozluk_ns::ACILIS, telefonPayi)->seq, telefonKaydi->seq);
        QCOMPARE(o.sunucu.kayit(sozluk_ns::ACILIS, telefonPayi)->hlc, telefonKaydi->hlc);
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.ozet().acilis(u"tdv"_s, u"ihlas"_s), 5);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // G-sayaç: masaüstü yalnız kendi payını gönderir, boş sunucuya dökümde de öbür cihazın payı gitmez.
    void masaustu_yalniz_kendi_payini_yazar()
    {
        Ortam o;
        const QString telefonPayi = acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, TELEFON);
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, telefonPayi, QJsonObject{{u"sayi"_s, 3}, {u"son"_s, BASLANGIC - 9000}},
                              telefonHlc(BASLANGIC - 9000));
        QVERIFY(o.onayla());
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            o.saat += 30000;
        }
        o.sunucu.bosalt();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // epoch değişti: imleç silinir
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // baştan çekilir, boş: döküm
        int acilisGonderimi = 0;
        for (const QList<GidenDegisiklik>& paket : o.sunucu.gonderilenler())
            for (const GidenDegisiklik& g : paket)
                if (g.ns == sozluk_ns::ACILIS) {
                    QVERIFY2(g.key.endsWith(u':' + KURULUM), qPrintable(g.key));
                    ++acilisGonderimi;
                }
        QCOMPARE(acilisGonderimi, 2);   // ilk gönderim + döküm
        QVERIFY(!o.sunucu.kayit(sozluk_ns::ACILIS, telefonPayi));
        QCOMPARE(o.sunucuBelgesi(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, KURULUM)).value(u"sayi"_s).toInt(), 2);
        QCOMPARE(o.ozet().acilis(u"tdv"_s, u"ihlas"_s), 5);   // telefonun payı yerelde kalır
    }

    // Spec Kabul 2'nin masaüstü yanı: masaüstünde bakılan kelime sözleşme belgeleriyle sunucuya gider.
    void masaustunde_bakilan_telefona_gider()
    {
        Ortam o;
        QVERIFY(o.onayla());
        const QString bakisAnahtari = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const std::optional<QString> s =
            o.yazici.bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, o.yer, bakisAnahtari);
        QCOMPARE(s, std::optional<QString>(IHLAS));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject sozcuk = o.sunucuBelgesi(sozluk_ns::SOZCUK, IHLAS);
        QCOMPARE(anahtarlar(sozcuk),
                 (QSet<QString>{u"gorunen"_s, u"katliAnahtar"_s, u"tdvBaslik"_s, u"tdvTanim"_s, u"tdvTur"_s, u"favori"_s,
                                u"favoriTarih"_s, u"ilkBakis"_s, u"sonBakis"_s}));
        QCOMPARE(sozcuk.value(u"tdvBaslik"_s).toString(), u"İHLÂS"_s);
        QCOMPARE(sozcuk.value(u"tdvTur"_s).toString(), TUR_DOGRUDAN);
        QVERIFY(sozcuk.value(u"favoriTarih"_s).isNull());
        const QJsonObject bakis = o.sunucuBelgesi(sozluk_ns::BAKIS, bakisAnahtari);
        QCOMPARE(anahtarlar(bakis),
                 (QSet<QString>{u"sozcuk"_s, u"kitapId"_s, u"bolum"_s, u"konum"_s, u"locatorJson"_s, u"cevreMetin"_s,
                                u"tarih"_s, u"katliYazilis"_s}));
        QCOMPARE(bakis.value(u"sozcuk"_s).toString(), IHLAS);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Spec Kabul 2: telefonda "Listeden çıkar" masaüstünden de düşer.
    void telefonda_listeden_cikarilan_masaustunden_duser()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.bakIhlas();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.tdvMaddeleri(), QStringList{u"ihlas"_s});
        o.saat += 5000;
        o.sunucu.telefonYazar(sozluk_ns::GIZLI, u"ihlas"_s, gizliBelgesi(o.saat), telefonHlc(o.saat));
        o.saat += 5000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().tdvListesi().isEmpty());
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Tasarım 2026-12-24 R5: telefonun yazdığı renk kaydı masaüstünde işler, masaüstününki aynı biçimde sunucuya gider. Bakış,
    // sözcük ve açılış sayısı kalır.
    void renk_iki_yonlu_esitlenir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.bakIhlas();
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const SozlukOzeti once = o.ozet();
        QVERIFY(once.boyamaKumesi().contains(u"ihlas"_s));
        o.saat += 5000;
        const auto telefonda = [&](bool kapali) {
            const QByteArray belge = QByteArray(R"({"kapali":)") + (kapali ? "true" : "false") + R"(,"tarih":)" + QByteArray::number(o.saat)
                                     + R"(,"kok":"ihlas"})";
            o.sunucu.telefonYazar(u"kelime_rengi"_s, u"ihlas"_s, QJsonDocument::fromJson(belge).object(), telefonHlc(o.saat));
        };
        telefonda(true);
        o.saat += 5000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().boyamaKumesi().isEmpty());
        QVERIFY(o.ozet().sozcukler == once.sozcukler);
        QVERIFY(o.ozet().bakislar == once.bakislar);
        QVERIFY(o.ozet().acilislar == once.acilislar);
        QCOMPARE(o.depo.gidenSayisi(), 0);

        o.yazici.rengiGeriGetir(u"ihlâs"_s);
        const qint64 tarih = o.ozet().renkler.value(u"ihlas"_s).tarih;
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.sunucu.kayit(u"kelime_rengi"_s, u"ihlas"_s)->silindi);
        QCOMPARE(o.sunucuBelgesi(u"kelime_rengi"_s, u"ihlas"_s),
                 (QJsonObject{{u"kapali"_s, false}, {u"tarih"_s, tarih}, {u"kok"_s, u"ihlas"_s}}));
        QVERIFY(o.ozet().boyamaKumesi() == once.boyamaKumesi());
        o.saat += 5000;
        telefonda(true);
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().boyamaKumesi().isEmpty());
    }

    // Kelime kartı iki masaüstü ve telefon arasında: belge aynen gider, son yazan kazanır.
    void tekrar_iki_cihazda_son_yazan_kazanir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.bakIhlas();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);

        QTemporaryDir ikinciDizin;
        Depo depo2{ikinciDizin.filePath(u"kelam.sqlite"_s)};
        QVERIFY(depo2.ac());
        Hlc hlc2{u"fedcba9876543210fedcba9876543210"_s, [&] { return o.saat; }};
        BlobDeposu blob2{ikinciDizin.filePath(u"blob"_s)};
        EsitlemeMotoru motor2{depo2, hlc2, blob2, [&] { return o.saat; }};
        SozlukYazici yazici2{depo2, hlc2, [&] { return o.saat; }};
        const auto istemci2 = o.sunucu.istemci(u"ikinci"_s);
        QCOMPARE(motor2.onayVer(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        const auto birinci = [&] { return o.ozet().tekrarlar.value(IHLAS); };
        const auto ikinci = [&] { return SozlukOzeti::kur(depo2).tekrarlar.value(IHLAS); };

        o.saat += 1000;
        o.yazici.tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum, o.saat);
        const TekrarKaydi ilk = birinci();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.sunucuBelgesi(u"kelime_tekrar"_s, IHLAS), ilk.belge());
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(ikinci(), ilk);
        QCOMPARE(SozlukOzeti::kur(depo2).tekrarAdayi(IHLAS)->kayit, std::optional(ilk));

        // İkisi de çevrimdışıyken bastı: sonra basan (ikinci) kazanır, hangisi önce gönderirse göndersin.
        o.saat += 1000;
        o.yazici.tekrarBas(IHLAS, kelime_tekrar::Dugme::TekrarSor, o.saat);
        o.saat += 1000;
        yazici2.tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum, o.saat);
        const TekrarKaydi son = ikinci();
        QCOMPARE(son.basamak, 2);
        o.saat += 1000;
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(birinci(), son);
        QCOMPARE(ikinci(), son);

        // Başka cihazda ilerleyen kartın eski basışı geri alınmaz.
        o.yazici.tekrarGeriAl(IHLAS, ilk, {});
        QCOMPARE(birinci(), son);

        // Telefon kapatır: kart iki masaüstünde de sorulmaz.
        o.saat += 1000;
        TekrarKaydi kapali = son;
        kapali.kapali = true;
        const QJsonObject ek{{u"yeni_alan"_s, 7}};   // bu sürümün bilmediği alan
        o.sunucu.telefonYazar(u"kelime_tekrar"_s, IHLAS, kapali.belge(ek), telefonHlc(o.saat));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.uygulananlar.contains(std::pair(u"kelime_tekrar"_s, IHLAS)));
        QVERIFY(!kelime_tekrar::kartOlur(*o.ozet().tekrarAdayi(IHLAS)));
        QCOMPARE(o.depo.gidenSayisi(), 0);

        // Masaüstünde yeniden açılır: yalnız kapali değişir, öbür cihazda da sorulur.
        o.saat += 1000;
        o.yazici.tekrarBas(IHLAS, kelime_tekrar::Dugme::YenidenSor, o.saat);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.sunucuBelgesi(u"kelime_tekrar"_s, IHLAS), son.belge(ek));
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(ikinci(), son);
    }

    // Okunan günler (kelime_solma) kümedir: telefon ve iki masaüstü çevrimdışıyken yazsa da hiçbir gün kaybolmaz ve eşitleme durulur.
    void solma_gunleri_uc_cihazda_birlesir()
    {
        Ortam o;
        const QString ns = u"kelime_solma"_s, k = u"ihlas"_s;
        const auto belge = [](const QJsonArray& gunler) { return QJsonObject{{u"gunler"_s, gunler}}; };
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QTemporaryDir ikinciDizin;
        Depo depo2{ikinciDizin.filePath(u"kelam.sqlite"_s)};
        QVERIFY(depo2.ac());
        Hlc hlc2{u"fedcba9876543210fedcba9876543210"_s, [&] { return o.saat; }};
        BlobDeposu blob2{ikinciDizin.filePath(u"blob"_s)};
        EsitlemeMotoru motor2{depo2, hlc2, blob2, [&] { return o.saat; }};
        const auto istemci2 = o.sunucu.istemci(u"ikinci"_s);
        QCOMPARE(motor2.onayVer(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);

        o.sunucu.telefonYazar(ns, k, belge({20813, 20815}), telefonHlc(o.saat));
        o.saat += 1000;
        depo2.yerelYaz(ns, k, belge({20814}), hlc2.damga());
        o.saat += 1000;
        o.depo.yerelYaz(ns, k, belge({20815, 20816}), o.hlc.damga());
        const QJsonObject hepsi = belge({20813, 20814, 20815, 20816});
        for (int i = 0; i < 3; ++i) {
            o.saat += 1000;
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        }
        QCOMPARE(o.sunucuBelgesi(ns, k), hepsi);
        QCOMPARE(*o.depo.kayit(ns, k)->doc, hepsi);
        QCOMPARE(*depo2.kayit(ns, k)->doc, hepsi);
        QVERIFY(o.uygulananlar.contains(std::pair(ns, k)));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(depo2.gidenSayisi(), 0);
        const int gonderim = o.gonderSayisi();
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(motor2.dongu(*istemci2), DonguSonucu::Tamam);
        QCOMPARE(o.gonderSayisi(), gonderim);   // geri gönderme sürmez
    }

    // Sunucu yedekten eski damgalı kayıtla döndü: buradaki sürüm yeni olsa da eski kaydın günleri birleşir.
    void solma_eski_damgali_kayit_da_birlesir()
    {
        Ortam o;
        const QString ns = u"kelime_solma"_s, k = u"ihlas"_s;
        const auto belge = [](const QJsonArray& gunler) { return QJsonObject{{u"gunler"_s, gunler}}; };
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.depo.yerelYaz(ns, k, belge({20816}), o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.sunucu.unut(ns, k);
        o.sunucu.telefonYazar(ns, k, belge({20813}), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(*o.depo.kayit(ns, k)->doc, belge({20813, 20816}));
        QCOMPARE(o.sunucuBelgesi(ns, k), belge({20813, 20816}));
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Kart kaydı da öbür kayıtlar gibi: onay geri çekilince sunucudan silinir, yerelde kalır; başka hesaba geçince yerelden de.
    void tekrar_onay_geri_cekme_ve_hesap_degisimi()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.bakIhlas();
        o.yazici.tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum, o.saat);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kelime_tekrar"_s, IHLAS));
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        QVERIFY(!o.sunucu.kayit(u"kelime_tekrar"_s, IHLAS));
        QCOMPARE(o.ozet().tekrarlar.value(IHLAS).basamak, 1);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(!o.depo.kayit(u"kelime_tekrar"_s, IHLAS));
        QVERIFY(o.ozet().tekrarlar.isEmpty());
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Telefonda rengi kaldırılan kelimenin başka cümledeki yeni çifti ve renk kaydı hangi sırayla gelirse gelsin kelime boyanmaz.
    void renk_ve_yeni_cift_sirasi_onemsiz_data()
    {
        QTest::addColumn<bool>("once");
        QTest::newRow("önce renk") << true;
        QTest::newRow("önce sözcük") << false;
    }
    void renk_ve_yeni_cift_sirasi_onemsiz()
    {
        QFETCH(bool, once);
        Ortam o;
        QVERIFY(o.onayla());
        o.bakIhlas();
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QString yeni = u"ihlas|k-telefon"_s;
        const auto renk = [&] {
            o.sunucu.telefonYazar(u"kelime_rengi"_s, u"ihlas"_s,
                                  QJsonObject{{u"kapali"_s, true}, {u"tarih"_s, o.saat}, {u"kok"_s, u"ihlas"_s}}, telefonHlc(o.saat));
        };
        QJsonObject belge = sozcukBelgesi(o.saat, o.saat);
        belge.insert(u"katliAnahtar"_s, u"ihlas"_s);
        const auto sozcuk = [&] { o.sunucu.telefonYazar(sozluk_ns::SOZCUK, yeni, belge, telefonHlc(o.saat)); };
        o.saat += 5000;
        once ? renk() : sozcuk();
        o.saat += 5000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        once ? sozcuk() : renk();
        o.saat += 5000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().sozcukler.contains(yeni));
        QVERIFY(o.ozet().boyamaKumesi().isEmpty());
        QCOMPARE(o.ozet().renkDurumu(u"ihlas"_s), KelimeRengi::Kaldirilmis);
        QCOMPARE(o.depo.gidenSayisi(), 0);   // eşitleme kayıt türetmez
    }

    // Yerel bekleyen sözcük telefonunkiyle birleşir (ilkBakis min, sonBakis max), GERI_GONDER birleşiği taşır;
    // sonraki döngüde gönderim yok.
    void sozcuk_telefonla_birlesir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // imleç kurulsun
        o.sunucu.telefonYazar(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(100, 500), telefonHlc(BASLANGIC - 1000));
        o.depo.yerelYaz(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(50, 400), o.hlc.damga());
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject s = o.sunucuBelgesi(sozluk_ns::SOZCUK, X_K);
        QCOMPARE(s.value(u"ilkBakis"_s).toInteger(), 50);
        QCOMPARE(s.value(u"sonBakis"_s).toInteger(), 500);
        QCOMPARE(o.sunucu.kayit(sozluk_ns::SOZCUK, X_K)->hlc.section(u'-', 2), KURULUM);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const int gonderim = o.gonderSayisi();
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.gonderSayisi(), gonderim);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
    }

    // Push reddi: telefon gönderim sırasında daha yeni bir belge yazar → kazanan yerelBekliyor=false ile birleşir,
    // GERI_GONDER → sonraki döngüde kabul; son belge min/max.
    void reddedilen_sozcuk_kazanani_birlesir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.depo.yerelYaz(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(50, 400), o.hlc.damga());
        bool yazildi = false;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (yazildi)
                    return;
                yazildi = true;
                o.sunucu.telefonYazar(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(100, 500, TUR_DOGRUDAN),
                                      telefonHlc(o.saat + 5000));
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(yazildi);
        // Kazanan birleşti ve taze HLC'yle yeniden gönderilmeyi bekliyor.
        const Kayit yerel = *o.depo.kayit(sozluk_ns::SOZCUK, X_K);
        QCOMPARE(yerel.doc->value(u"ilkBakis"_s).toInteger(), 50);
        QCOMPARE(yerel.doc->value(u"sonBakis"_s).toInteger(), 500);
        QCOMPARE(yerel.doc->value(u"tdvTur"_s).toString(), TUR_DOGRUDAN);
        QVERIFY(o.depo.gidenHlc(sozluk_ns::SOZCUK, X_K));
        QVERIFY(*o.depo.gidenHlc(sozluk_ns::SOZCUK, X_K) > telefonHlc(o.saat + 5000));
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject s = o.sunucuBelgesi(sozluk_ns::SOZCUK, X_K);
        QCOMPARE(s.value(u"ilkBakis"_s).toInteger(), 50);
        QCOMPARE(s.value(u"sonBakis"_s).toInteger(), 500);
        QCOMPARE(s.value(u"tdvTur"_s).toString(), TUR_DOGRUDAN);
        QCOMPARE(o.sunucu.kayit(sozluk_ns::SOZCUK, X_K)->hlc.section(u'-', 2), KURULUM);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const int gonderim = o.gonderSayisi();
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.gonderSayisi(), gonderim);
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
    }

    // Android kazananiBenimse: kayıt gönderim uçuştayken yeniden yazıldıysa kazanan uygulanmaz; yeni yerel yazım
    // sonraki döngüde (çekilen kazananla birleşerek) gider.
    void ucustayken_yeniden_yazilan_sozcukte_kazanan_uygulanmaz()
    {
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.depo.yerelYaz(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(50, 400), o.hlc.damga());
        bool yazildi = false;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (yazildi)
                    return;
                yazildi = true;
                o.sunucu.telefonYazar(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(100, 500), telefonHlc(o.saat + 5000));
                o.depo.yerelYaz(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(50, 450), o.hlc.damga());
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(yazildi);
        QCOMPARE(o.depo.kayit(sozluk_ns::SOZCUK, X_K)->doc->value(u"sonBakis"_s).toInteger(), 450);
        QVERIFY(o.depo.gidenHlc(sozluk_ns::SOZCUK, X_K));
        // Kazanan uygulanmasa da HLC'si gözlenir (Android kazananiBenimse başında hlc.observe): sonraki yerel damga
        // gözlenen kazanandan büyüktür.
        QVERIFY(Hlc::ms(o.hlc.son()) >= o.saat + 5000);
        QVERIFY(o.hlc.damga() > telefonHlc(o.saat + 5000));
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject s = o.sunucuBelgesi(sozluk_ns::SOZCUK, X_K);
        QCOMPARE(s.value(u"ilkBakis"_s).toInteger(), 50);
        QCOMPARE(s.value(u"sonBakis"_s).toInteger(), 500);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // BEKLET karşılığı: ebeveyni gelmemiş bakış ham saklanır, görünmez ve düşmez; ebeveyn gelince görünür.
    void ebeveyni_sonra_gelen_bakis_gorunur()
    {
        Ortam o;
        o.sunucu.telefonYazar(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi(X_K), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.ozet().bakislar.isEmpty());
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        o.sunucu.telefonYazar(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(100, 500), telefonHlc(BASLANGIC - 4000));
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const SozlukOzeti oz = o.ozet();
        QCOMPARE(oz.bakislar.value(X_K).size(), 1);
        QCOMPARE(oz.bakislar.value(X_K).first().anahtar, u"b1"_s);
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
        QCOMPARE(o.gonderSayisi(), 0);
    }

    // Bir sayfa (öncelik, seq) sırasıyla uygulanır: sözcük bakıştan önce. Sözcük silmesi ve aynı sayfadaki eski
    // bakış: bakış görünmez.
    void sayfa_oncelik_sirasiyla_uygulanir()
    {
        Ortam o;
        o.sunucu.telefonYazar(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi(X_K), telefonHlc(BASLANGIC - 5000));
        o.sunucu.telefonYazar(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(100, 500), telefonHlc(BASLANGIC - 4000));
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"x"_s, TELEFON),
                              QJsonObject{{u"sayi"_s, 1}, {u"son"_s, 1}}, telefonHlc(BASLANGIC - 3000));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QList<std::pair<QString, QString>> beklenen{{sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"x"_s, TELEFON)},
                                                          {sozluk_ns::SOZCUK, X_K},
                                                          {sozluk_ns::BAKIS, u"b1"_s}};
        QCOMPARE(o.uygulananlar, beklenen);
        QCOMPARE(o.ozet().bakislar.value(X_K).size(), 1);

        // Aynı sayfada önce eski bir bakış, sonra sözcüğün silmesi.
        o.sunucu.telefonYazar(sozluk_ns::BAKIS, u"b2"_s, bakisBelgesi(X_K, 800), telefonHlc(BASLANGIC - 2000));
        o.sunucu.telefonYazar(sozluk_ns::SOZCUK, X_K, std::nullopt, telefonHlc(BASLANGIC - 1000));
        o.uygulananlar.clear();
        o.saat += 30000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QList<std::pair<QString, QString>> beklenen2{{sozluk_ns::SOZCUK, X_K}, {sozluk_ns::BAKIS, u"b2"_s}};
        QCOMPARE(o.uygulananlar, beklenen2);
        const SozlukOzeti oz = o.ozet();
        QVERIFY(!oz.sozcukler.contains(X_K));
        QVERIFY(oz.bakislar.isEmpty());
        QCOMPARE(o.gonderSayisi(), 0);
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
    }

    // K8 dökümü: öbür cihazın açılış payı ve ebeveyni canlı olmayan bakış/not dökülmez; kalanlar kendi HLC'leriyle.
    void bos_sunucu_dokumu_baska_cihaz_payini_ve_yetim_cocugu_dokmez()
    {
        Ortam o;
        const auto koy = [&](const QString& ns, const QString& key, const QJsonObject& doc, qint64 ms) {
            QCOMPARE(o.depo.uzaktanUygula(Kayit{ns, key, doc, telefonHlc(ms), false, 7}), Depo::Uygulama::Uygulandi);
        };
        const QString telefonPayi = acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, TELEFON);
        const QString kendiPayi = acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, KURULUM);
        koy(sozluk_ns::SOZCUK, X_K, sozcukBelgesi(100, 500), BASLANGIC - 900);
        koy(sozluk_ns::BAKIS, u"b-canli"_s, bakisBelgesi(X_K), BASLANGIC - 800);
        koy(sozluk_ns::BAKIS, u"b-yetim"_s, bakisBelgesi(u"yok|yok"_s), BASLANGIC - 700);
        koy(sozluk_ns::NOT, u"n-canli"_s, QJsonObject{{u"sozcuk"_s, X_K}, {u"metin"_s, u"a"_s}}, BASLANGIC - 650);
        koy(sozluk_ns::NOT, u"n-yetim"_s, QJsonObject{{u"sozcuk"_s, u"yok|yok"_s}, {u"metin"_s, u"b"_s}}, BASLANGIC - 600);
        koy(sozluk_ns::ACILIS, telefonPayi, QJsonObject{{u"sayi"_s, 3}, {u"son"_s, 1}}, BASLANGIC - 500);
        koy(sozluk_ns::ACILIS, kendiPayi, QJsonObject{{u"sayi"_s, 2}, {u"son"_s, 1}}, BASLANGIC - 400);
        koy(sozluk_ns::GIZLI, u"ihlas"_s, gizliBelgesi(1), BASLANGIC - 300);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(sozluk_ns::SOZCUK, X_K));
        QCOMPARE(o.sunucu.kayit(sozluk_ns::SOZCUK, X_K)->hlc, telefonHlc(BASLANGIC - 900));
        QVERIFY(o.sunucu.kayit(sozluk_ns::BAKIS, u"b-canli"_s));
        QVERIFY(o.sunucu.kayit(sozluk_ns::NOT, u"n-canli"_s));
        QVERIFY(o.sunucu.kayit(sozluk_ns::ACILIS, kendiPayi));
        QVERIFY(o.sunucu.kayit(sozluk_ns::GIZLI, u"ihlas"_s));
        QVERIFY(!o.sunucu.kayit(sozluk_ns::ACILIS, telefonPayi));
        QVERIFY(!o.sunucu.kayit(sozluk_ns::BAKIS, u"b-yetim"_s));
        QVERIFY(!o.sunucu.kayit(sozluk_ns::NOT, u"n-yetim"_s));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        // Yetimler yerelde ham kalır (ebeveyn gelince görünür).
        QVERIFY(o.depo.kayit(sozluk_ns::BAKIS, u"b-yetim"_s));
        QVERIFY(o.depo.kayit(sozluk_ns::ACILIS, telefonPayi));
    }

    // Review Focus: telefonda "Listeden çıkar" ile masaüstünde aynı maddenin açılması (biri çevrimdışı) → son yazan
    // kazanır, iki cihazda aynı liste, gidip gelen döngü yok.
    void gizleme_ve_acma_son_yazan_kazanir_data()
    {
        QTest::addColumn<bool>("telefonSonra");
        QTest::newRow("telefon gizler, masaüstü sonra açar") << false;
        QTest::newRow("masaüstü açar, telefon sonra gizler") << true;
    }

    void gizleme_ve_acma_son_yazan_kazanir()
    {
        QFETCH(bool, telefonSonra);
        if (telefonSonra)
            gizlemeTelefonSonra();
        else
            gizlemeMasaustuSonra();
    }

private:
    // Review Focus (a): telefon gizler (t1), masaüstü sonra açar (t2 > t1, mezar taşı) → sunucuda gizlilik silinmiş,
    // masaüstü listesinde var; ek döngülerde gönderim yok.
    void gizlemeMasaustuSonra()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.bakIhlas();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        o.sunucu.telefonYazar(sozluk_ns::GIZLI, u"ihlas"_s, gizliBelgesi(o.saat), telefonHlc(o.saat));   // t1
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.tdvMaddeleri().isEmpty());
        // Masaüstü çevrimdışıyken açar.
        o.saat += 1000;
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);   // t2 > t1: mezar taşı
        const QString t2 = *o.depo.gidenHlc(sozluk_ns::GIZLI, u"ihlas"_s);
        QVERIFY(t2 > o.sunucu.kayit(sozluk_ns::GIZLI, u"ihlas"_s)->hlc);
        QCOMPARE(o.tdvMaddeleri(), QStringList{u"ihlas"_s});
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(sozluk_ns::GIZLI, u"ihlas"_s)->silindi);
        QCOMPARE(o.sunucu.kayit(sozluk_ns::GIZLI, u"ihlas"_s)->hlc, t2);
        QCOMPARE(o.tdvMaddeleri(), QStringList{u"ihlas"_s});
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const int gonderim = o.gonderSayisi();
        for (int i = 0; i < 2; ++i) {
            o.saat += 30000;
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        }
        QCOMPARE(o.gonderSayisi(), gonderim);
        QCOMPARE(o.tdvMaddeleri(), QStringList{u"ihlas"_s});
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
    }

    // Review Focus (b): masaüstü açar (t2, çevrimdışı, mezar taşı bekliyor), telefon sonra gizler (t3 > t2) →
    // çekmede yerel bekliyor (yok sayılır, düşmez), push reddedilir, kazanan uygulanır: masaüstü listesinde yok,
    // sunucuda gizli canlı; döngü sakin.
    void gizlemeTelefonSonra()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.bakIhlas();
        o.sunucu.telefonYazar(sozluk_ns::GIZLI, u"ihlas"_s, gizliBelgesi(BASLANGIC - 5000), telefonHlc(BASLANGIC - 5000));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.tdvMaddeleri().isEmpty());
        o.saat += 1000;
        o.yazici.maddeAcildi(u"tdv"_s, u"ihlas"_s);   // t2
        const QString t2 = *o.depo.gidenHlc(sozluk_ns::GIZLI, u"ihlas"_s);
        QCOMPARE(o.tdvMaddeleri(), QStringList{u"ihlas"_s});
        o.saat += 1000;
        const QString t3 = telefonHlc(o.saat);
        QVERIFY(t3 > t2);
        o.sunucu.telefonYazar(sozluk_ns::GIZLI, u"ihlas"_s, gizliBelgesi(o.saat), t3);
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.tdvMaddeleri().isEmpty());
        QVERIFY(!o.sunucu.kayit(sozluk_ns::GIZLI, u"ihlas"_s)->silindi);
        QCOMPARE(o.sunucu.kayit(sozluk_ns::GIZLI, u"ihlas"_s)->hlc, t3);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.durum(D::DUSEN).toInt(), 0);
        const int gonderim = o.gonderSayisi();
        for (int i = 0; i < 2; ++i) {
            o.saat += 30000;
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        }
        QCOMPARE(o.gonderSayisi(), gonderim);
        QVERIFY(o.tdvMaddeleri().isEmpty());
        // Açılış sayısı (G-sayaç) gizlemeden bağımsız gitti.
        QCOMPARE(o.sunucuBelgesi(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, KURULUM)).value(u"sayi"_s).toInt(), 1);
    }
};

QTEST_GUILESS_MAIN(TstSozlukEsitleme)
#include "tst_sozluk_esitleme.moc"
