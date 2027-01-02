#include <QtTest>

#include <atomic>
#include <thread>

#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSemaphore>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <stdexcept>

#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "arayuz/IsaretVekili.h"
#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretOzeti.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/depo/Depo.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {
const QString H1 = u"1733011200000-0000-masaustu01"_s;
const QString H2 = u"1733011200000-0001-masaustu01"_s;
const QString H3 = u"1733011300000-0000-telefon001"_s;

QJsonObject belge(double ilerleme)
{
    return QJsonObject{{u"readingProgress"_s, ilerleme}, {u"isFavorite"_s, false}};
}

// Depo'nun kendi bağlantısı (veritabanı dosyasına göre); SQLite'ın kendiliğinden geri alışını taklit etmek için.
QSqlDatabase depoBaglantisi(const QString& dosya)
{
    for (const QString& ad : QSqlDatabase::connectionNames()) {
        QSqlDatabase db = QSqlDatabase::database(ad, false);
        if (ad.startsWith(u"kelam-depo-"_s) && db.databaseName() == dosya)
            return db;
    }
    return {};
}

// Doğrudan SQLite'tan tek değer (Depo'nun açık bağlantısından bağımsız ikinci bağlantı).
QVariant tekDeger(const QString& dosya, const QString& sql)
{
    const QString ad = u"tst_depo_okuma"_s;
    QVariant deger;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, ad);
        db.setDatabaseName(dosya);
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(sql) && q.next())
                deger = q.value(0);
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(ad);
    return deger;
}
} // namespace

class TstDepo : public QObject {
    Q_OBJECT
    QTemporaryDir gecici;
    int sira = 0;

    QString yeniDosya() { return gecici.filePath(u"depo%1.sqlite"_s.arg(++sira)); }

private slots:
    // İlk açılışta veri ve Anytype iş parçacıkları kelam.sqlite'ı aynı anda kurar: WAL'e geçiş busy_timeout'u beklemez,
    // sıralanmazsa biri "database is locked" ile açılamazdı.
    void ayni_anda_ilk_acilis_ikisi_de_acilir()
    {
        for (int tur = 0; tur < 150; ++tur) {
            QTemporaryDir dizin;
            const QString yol = dizin.filePath(u"kelam.sqlite"_s);
            std::atomic<int> hazir{0}, acilan{0};
            const auto ac = [&] {
                Depo d(yol);
                ++hazir;
                while (hazir < 2)
                    std::this_thread::yield();
                acilan += d.ac();
            };
            std::thread a(ac), b(ac);
            a.join();
            b.join();
            QVERIFY2(acilan == 2, qPrintable(u"tur %1"_s.arg(tur)));
        }
    }

    void sema_wal_ve_surum()
    {
        const QString dosya = yeniDosya();
        {
            Depo depo(dosya);
            QVERIFY(depo.ac());
        }
        QCOMPARE(tekDeger(dosya, u"PRAGMA journal_mode"_s).toString(), u"wal"_s);
        QCOMPARE(tekDeger(dosya, u"PRAGMA user_version"_s).toInt(), 1);
        for (const QString& tablo : {u"kayit"_s, u"giden"_s, u"durum"_s})
            QCOMPARE(tekDeger(dosya, u"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='%1'"_s.arg(tablo)).toInt(), 1);
        // Yeniden açılış şemayı bozmaz, veri kalır.
        {
            Depo depo(dosya);
            QVERIFY(depo.ac());
            depo.durumYaz(u"a"_s, u"1"_s);
        }
        Depo depo(dosya);
        QVERIFY(depo.ac());
        QCOMPARE(depo.durum(u"a"_s), std::optional<QString>(u"1"_s));
    }

    void gelecek_surum_acilmaz()
    {
        const QString dosya = yeniDosya();
        {
            Depo depo(dosya);
            QVERIFY(depo.ac());
        }
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"surum"_s);
            db.setDatabaseName(dosya);
            QVERIFY(db.open());
            QSqlQuery(db).exec(u"PRAGMA user_version = 2"_s);
            db.close();
        }
        QSqlDatabase::removeDatabase(u"surum"_s);
        Depo depo(dosya);
        QVERIFY(!depo.ac());
    }

    void iki_depo_ayni_anda_acilir()   // bağlantı adları benzersiz
    {
        Depo a(yeniDosya()), b(yeniDosya());
        QVERIFY(a.ac());
        QVERIFY(b.ac());
        a.durumYaz(u"x"_s, u"a"_s);
        QCOMPARE(b.durum(u"x"_s), std::nullopt);
    }

    void yerel_yazim_gidene_isaret_birakir()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"herkul:risale:sozler"_s, belge(0.25), H1);
        const auto k = depo.kayit(u"kitap"_s, u"herkul:risale:sozler"_s);
        QVERIFY(k);
        QCOMPARE(k->doc, std::optional<QJsonObject>(belge(0.25)));
        QCOMPARE(k->hlc, H1);
        QVERIFY(!k->silindi);
        QCOMPARE(depo.gidenSayisi(), 1);
        const auto g = depo.giden(10);
        QCOMPARE(g.size(), 1);
        QCOMPARE(g[0].ns, u"kitap"_s);
        QCOMPARE(g[0].key, u"herkul:risale:sozler"_s);
        QCOMPARE(g[0].hlc, H1);
        // İkinci yazım aynı satırı günceller.
        depo.yerelYaz(u"kitap"_s, u"herkul:risale:sozler"_s, belge(0.5), H2);
        QCOMPARE(depo.gidenSayisi(), 1);
        QCOMPARE(depo.giden(10)[0].hlc, H2);
        QCOMPARE(depo.kayit(u"kitap"_s, u"herkul:risale:sozler"_s)->doc, std::optional<QJsonObject>(belge(0.5)));
    }

    void giden_hlc_sirasinda_ve_sinirli()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"c"_s, belge(0.1), H3);
        depo.yerelYaz(u"kitap"_s, u"a"_s, belge(0.1), H2);
        depo.yerelYaz(u"okuma_kaydi"_s, u"b"_s, belge(0.1), H1);
        const auto g = depo.giden(2);
        QCOMPARE(g.size(), 2);
        QCOMPARE(g[0].hlc, H1);
        QCOMPARE(g[1].hlc, H2);
        QCOMPARE(depo.giden(-1).size(), 3);   // negatif: sınırsız
        depo.gidenDusur(u"kitap"_s, u"a"_s);
        QCOMPARE(depo.gidenSayisi(), 2);
        depo.gidenTemizle();
        QCOMPARE(depo.gidenSayisi(), 0);
        QCOMPARE(depo.butunKayitlar().size(), 3);   // kayıtlar yerinde
    }

    void gonderildi_yalniz_ayni_hlc_siler()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.1), H1);
        // H1 gönderilirken H2 yazıldı.
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.2), H2);
        depo.gonderildi(u"kitap"_s, u"k"_s, H1, 5);
        QCOMPARE(depo.gidenSayisi(), 1);
        QCOMPARE(depo.giden(10)[0].hlc, H2);
        QCOMPARE(depo.kayit(u"kitap"_s, u"k"_s)->seq, 0);   // sunucudaki, buradaki sürüm değil
        depo.yerelYaz(u"kitap"_s, u"y"_s, belge(0.3), H2);
        depo.gonderildi(u"kitap"_s, u"k"_s, H2, 6);
        QCOMPARE(depo.gidenSayisi(), 1);
        QCOMPARE(depo.kayit(u"kitap"_s, u"k"_s)->seq, 6);
        QCOMPARE(depo.kayit(u"kitap"_s, u"y"_s)->seq, 0);
        // Yalnız verilen kaydın sırası sıfırlanır; sırasız bildirim var olan sırayı değiştirmez.
        depo.gonderildi(u"kitap"_s, u"y"_s, H2, 7);
        depo.yerelYaz(u"kitap"_s, u"y"_s, belge(0.4), H3);
        depo.gonderildi(u"kitap"_s, u"y"_s, H3);
        QCOMPARE(depo.kayit(u"kitap"_s, u"y"_s)->seq, 7);
        depo.sirayiSifirla(u"kitap"_s, u"k"_s);
        QCOMPARE(depo.kayit(u"kitap"_s, u"k"_s)->seq, 0);
        QCOMPARE(depo.kayit(u"kitap"_s, u"y"_s)->seq, 7);
        depo.siralariSifirla();
        QCOMPARE(depo.kayit(u"kitap"_s, u"y"_s)->seq, 0);
    }

    void gidene_ekle_yoksa()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.1), H2);
        depo.gideneEkleYoksa(u"kitap"_s, u"k"_s, H1);   // var: dokunulmaz
        depo.gideneEkleYoksa(u"kitap"_s, u"y"_s, H3);
        const auto g = depo.giden(10);
        QCOMPARE(g.size(), 2);
        QCOMPARE(g[0].key, u"k"_s);
        QCOMPARE(g[0].hlc, H2);
        QCOMPARE(g[1].key, u"y"_s);
    }

    void uzak_daha_yeniyse_gecer_ve_gideni_siler()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.1), H1);
        const Kayit uzak{u"kitap"_s, u"k"_s, belge(0.9), H3, false, 42};
        QCOMPARE(depo.uzaktanUygula(uzak), Depo::Uygulama::Uygulandi);
        const auto k = depo.kayit(u"kitap"_s, u"k"_s);
        QCOMPARE(k->doc, std::optional<QJsonObject>(belge(0.9)));
        QCOMPARE(k->hlc, H3);
        QCOMPARE(k->seq, 42);
        QCOMPARE(depo.gidenSayisi(), 0);
    }

    void yerel_bekleyen_daha_yeniyse_uzak_yoksayilir()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.5), H2);
        const Kayit uzak{u"kitap"_s, u"k"_s, belge(0.9), H1, false, 7};
        QCOMPARE(depo.uzaktanUygula(uzak), Depo::Uygulama::Yoksayildi);
        const auto k = depo.kayit(u"kitap"_s, u"k"_s);
        QCOMPARE(k->doc, std::optional<QJsonObject>(belge(0.5)));
        QCOMPARE(k->hlc, H2);
        QCOMPARE(k->seq, 0);
        QCOMPARE(depo.giden(10)[0].hlc, H2);
    }

    void bekleyen_yoksa_eski_uzak_da_gecer()   // sunucu otoritedir; giden yoksa yerel hlc'ye bakılmaz
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.uzaktanUygula({u"not"_s, u"k"_s, belge(0.5), H3, false, 5});
        QCOMPARE(depo.uzaktanUygula({u"not"_s, u"k"_s, belge(0.1), H1, false, 9}), Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.kayit(u"not"_s, u"k"_s)->hlc, H1);
        QCOMPARE(depo.kayit(u"not"_s, u"k"_s)->seq, 9);
    }

    // Bekleyen yazımın gövdesi (kayit satırı) yoksa korunacak bir yerel belge yoktur: uzak uygulanır ve
    // sahipsiz giden satırı HLC'sinden bağımsız silinir (gönderilecek belge kalmadı).
    void sahipsiz_giden_uzakla_silinir()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.gideneEkleYoksa(u"kitap"_s, u"eski"_s, H1);   // uzaktan küçük
        depo.gideneEkleYoksa(u"kitap"_s, u"yeni"_s, H3);   // uzaktan büyük
        QCOMPARE(depo.uzaktanUygula({u"kitap"_s, u"eski"_s, belge(0.7), H2, false, 5}), Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.uzaktanUygula({u"kitap"_s, u"yeni"_s, belge(0.8), H2, false, 6}), Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.kayit(u"kitap"_s, u"eski"_s)->doc, std::optional<QJsonObject>(belge(0.7)));
        QCOMPARE(depo.kayit(u"kitap"_s, u"yeni"_s)->doc, std::optional<QJsonObject>(belge(0.8)));
        QCOMPARE(depo.kayit(u"kitap"_s, u"yeni"_s)->seq, 6);
        QCOMPARE(depo.gidenSayisi(), 0);
    }

    void esit_hlc_gideni_siler()   // kendi yazımımızın yankısı
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.5), H2);
        QCOMPARE(depo.uzaktanUygula({u"kitap"_s, u"k"_s, belge(0.5), H2, false, 11}), Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.gidenSayisi(), 0);
        QCOMPARE(depo.kayit(u"kitap"_s, u"k"_s)->seq, 11);
    }

    void bilinmeyen_ad_alani_ham_saklanir()
    {
        const QString dosya = yeniDosya();
        Depo depo(dosya);
        QVERIFY(depo.ac());
        const QJsonObject ic{{u"dizi"_s, QJsonArray{1, u"iki"_s, QJsonObject{{u"üç"_s, 3.5}}, QJsonValue()}},
                             {u"büyük"_s, 9007199254740991.0},
                             {u"boş"_s, QJsonObject{}},
                             {u"metin"_s, u"İhlâs \"tırnak\" \\ \u0007"_s},
                             {u"evet"_s, true}};
        const QJsonObject doc{{u"zAlan"_s, ic}, {u"aAlan"_s, u"x"_s}};
        QCOMPARE(depo.uzaktanUygula({u"gelecek_ns"_s, u"anahtar:1"_s, doc, H3, false, 3}), Depo::Uygulama::Uygulandi);
        const auto k = depo.kayit(u"gelecek_ns"_s, u"anahtar:1"_s);
        QVERIFY(k && k->doc);
        QCOMPARE(QJsonDocument(*k->doc), QJsonDocument(doc));
        QCOMPARE(depo.kayitlar(u"gelecek_ns"_s).size(), 1);
        QCOMPARE(depo.gidenSayisi(), 0);   // uzaktan gelen geri gönderilmez
        // Kompakt JSON saklanır.
        QCOMPARE(tekDeger(dosya, u"SELECT doc FROM kayit WHERE ns='gelecek_ns'"_s).toString(),
                 QString::fromUtf8(QJsonDocument(doc).toJson(QJsonDocument::Compact)));
    }

    void silme_kaydi_saklanir()
    {
        const QString dosya = yeniDosya();
        Depo depo(dosya);
        QVERIFY(depo.ac());
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.5), H1);
        depo.gonderildi(u"kitap"_s, u"k"_s, H1);
        QCOMPARE(depo.uzaktanUygula({u"kitap"_s, u"k"_s, std::nullopt, H3, true, 8}), Depo::Uygulama::Uygulandi);
        const auto k = depo.kayit(u"kitap"_s, u"k"_s);
        QVERIFY(k);
        QVERIFY(k->silindi);
        QCOMPARE(k->doc, std::nullopt);
        QCOMPARE(k->hlc, H3);
        QVERIFY(tekDeger(dosya, u"SELECT doc FROM kayit WHERE ns='kitap'"_s).isNull());
        QCOMPARE(tekDeger(dosya, u"SELECT deleted FROM kayit WHERE ns='kitap'"_s).toInt(), 1);
        QCOMPARE(depo.kayitlar(u"kitap"_s).size(), 1);
    }

    // --- Sözlük ad alanlarının yazımları (Task 2) ---

    void birlesik_yaz_gidene_dokunmaz_hlc_buyugu_kalir()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.yerelYaz(u"sozcuk"_s, u"x|k"_s, belge(0.1), H2);
        QVERIFY(depo.islem([&] { depo.birlesikYaz(u"sozcuk"_s, u"x|k"_s, belge(0.2), H1, 7); }));
        auto k = depo.kayit(u"sozcuk"_s, u"x|k"_s);
        QCOMPARE(k->doc, std::optional<QJsonObject>(belge(0.2)));
        QCOMPARE(k->hlc, H2);   // yerelinki büyük: kalır
        QCOMPARE(k->seq, 7);
        QVERIFY(!k->silindi);
        QCOMPARE(depo.gidenHlc(u"sozcuk"_s, u"x|k"_s), std::optional<QString>(H2));

        QVERIFY(depo.islem([&] { depo.birlesikYaz(u"sozcuk"_s, u"x|k"_s, belge(0.3), H3, 9); }));
        k = depo.kayit(u"sozcuk"_s, u"x|k"_s);
        QCOMPARE(k->hlc, H3);
        QCOMPARE(k->seq, 9);
        QCOMPARE(depo.gidenHlc(u"sozcuk"_s, u"x|k"_s), std::optional<QString>(H2));

        // Yeni anahtar verilen HLC ve seq'le eklenir; mezar taşı canlanır; giden'e işaret bırakılmaz.
        QVERIFY(depo.islem([&] { depo.birlesikYaz(u"tdv_gizli"_s, u"y"_s, belge(0.4), H1, 3); }));
        k = depo.kayit(u"tdv_gizli"_s, u"y"_s);
        QCOMPARE(k->hlc, H1);
        QCOMPARE(k->seq, 3);
        QCOMPARE(depo.uzaktanUygula({u"tdv_gizli"_s, u"z"_s, std::nullopt, H1, true, 4}), Depo::Uygulama::Uygulandi);
        QVERIFY(depo.islem([&] { depo.birlesikYaz(u"tdv_gizli"_s, u"z"_s, belge(0.5), H2, 5); }));
        k = depo.kayit(u"tdv_gizli"_s, u"z"_s);
        QVERIFY(!k->silindi);
        QCOMPARE(k->doc, std::optional<QJsonObject>(belge(0.5)));
        QCOMPARE(k->hlc, H2);
        QCOMPARE(depo.gidenSayisi(), 1);
    }

    void kademeli_sil_hlc_ve_gideni_korur()
    {
        const QString dosya = yeniDosya();
        Depo depo(dosya);
        QVERIFY(depo.ac());
        QCOMPARE(depo.uzaktanUygula({u"sozcuk_notu"_s, u"n1"_s, belge(0.1), H1, false, 5}), Depo::Uygulama::Uygulandi);
        depo.yerelYaz(u"sozcuk_notu"_s, u"n1"_s, belge(0.2), H2);   // bekleyen çocuk düzenlemesi
        QVERIFY(depo.islem([&] { depo.kademeliSil(u"sozcuk_notu"_s, u"n1"_s); }));
        const auto k = depo.kayit(u"sozcuk_notu"_s, u"n1"_s);
        QVERIFY(k);
        QVERIFY(k->silindi);
        QCOMPARE(k->doc, std::nullopt);
        QCOMPARE(k->hlc, H2);
        QCOMPARE(k->seq, 5);
        QVERIFY(tekDeger(dosya, u"SELECT doc FROM kayit WHERE key='n1'"_s).isNull());
        // Bekleyen yazım silme olarak gider.
        QCOMPARE(depo.gidenHlc(u"sozcuk_notu"_s, u"n1"_s), std::optional<QString>(H2));

        // Olmayan kayıt için satır açılmaz.
        QVERIFY(depo.islem([&] { depo.kademeliSil(u"sozcuk_notu"_s, u"yok"_s); }));
        QVERIFY(!depo.kayit(u"sozcuk_notu"_s, u"yok"_s));
        QCOMPARE(depo.gidenSayisi(), 1);
    }

    // Sözcük silmesinin kademesi için: canlı kayıtlardan belgesinin alanı (JSON metni) verilen değer olanlar.
    // SQLite JSON1 olmayan derlemede (json_valid yok) aynı sonuç C++ taramasıyla bulunur.
    void alan_degeriyle_canli_anahtarlar_data()
    {
        QTest::addColumn<bool>("json");
        QTest::newRow("json1") << true;
        QTest::newRow("tarama") << false;
    }
    void alan_degeriyle_canli_anahtarlar()
    {
        QFETCH(bool, json);
        Depo depo(yeniDosya(), json ? Depo::JsonDestegi::Algila : Depo::JsonDestegi::Yok);
        QVERIFY(depo.ac());
        QCOMPARE(depo.jsonDestegi(), json);
        const auto koy = [&](const QString& ns, const QString& key, const QJsonValue& sozcuk) {
            QCOMPARE(depo.uzaktanUygula({ns, key, QJsonObject{{u"sozcuk"_s, sozcuk}, {u"m"_s, 1}}, H1, false, 1}),
                     Depo::Uygulama::Uygulandi);
        };
        koy(u"sozcuk_bakis"_s, u"b1"_s, u"x|k"_s);
        koy(u"sozcuk_bakis"_s, u"b2"_s, u"y|k"_s);
        koy(u"sozcuk_bakis"_s, u"b3"_s, u"x|k"_s);
        koy(u"sozcuk_bakis"_s, u"b4"_s, 5);
        koy(u"sozcuk_bakis"_s, u"b5"_s, u"x|k"_s);
        koy(u"sozcuk_bakis"_s, u"b6"_s, u"x\"'|k"_s);
        koy(u"sozcuk_notu"_s, u"n1"_s, u"x|k"_s);
        QCOMPARE(depo.uzaktanUygula({u"sozcuk_bakis"_s, u"b0"_s, QJsonObject{{u"m"_s, 1}}, H1, false, 1}),
                 Depo::Uygulama::Uygulandi);
        QVERIFY(depo.islem([&] { depo.kademeliSil(u"sozcuk_bakis"_s, u"b3"_s); }));
        QCOMPARE(depo.alanDegeriyleAnahtarlar(u"sozcuk_bakis"_s, u"sozcuk"_s, u"x|k"_s), (QStringList{u"b1"_s, u"b5"_s}));
        QCOMPARE(depo.alanDegeriyleAnahtarlar(u"sozcuk_notu"_s, u"sozcuk"_s, u"x|k"_s), QStringList{u"n1"_s});
        QCOMPARE(depo.alanDegeriyleAnahtarlar(u"sozcuk_bakis"_s, u"sozcuk"_s, u"x\"'|k"_s), QStringList{u"b6"_s});
        QCOMPARE(depo.alanDegeriyleAnahtarlar(u"sozcuk_bakis"_s, u"sozcuk"_s, u"5"_s), QStringList{});   // sayı metin değil
        QVERIFY(depo.alanDegeriyleAnahtarlar(u"sozcuk_bakis"_s, u"yok"_s, u"x|k"_s).isEmpty());
    }

    void yerel_sil_mezar_tasi_ve_giden()
    {
        const QString dosya = yeniDosya();
        Depo depo(dosya);
        QVERIFY(depo.ac());
        QCOMPARE(depo.uzaktanUygula({u"tdv_gizli"_s, u"x"_s, belge(0.1), H1, false, 6}), Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.gidenSayisi(), 0);
        depo.yerelSil(u"tdv_gizli"_s, u"x"_s, H2);
        auto k = depo.kayit(u"tdv_gizli"_s, u"x"_s);
        QVERIFY(k);   // satır kalır (mezar taşı)
        QVERIFY(k->silindi);
        QCOMPARE(k->doc, std::nullopt);
        QCOMPARE(k->hlc, H2);
        QCOMPARE(k->seq, 6);
        QCOMPARE(depo.gidenHlc(u"tdv_gizli"_s, u"x"_s), std::optional<QString>(H2));

        // Zaten silinmiş: dokunulmaz.
        depo.gidenTemizle();
        depo.yerelSil(u"tdv_gizli"_s, u"x"_s, H3);
        QCOMPARE(depo.kayit(u"tdv_gizli"_s, u"x"_s)->hlc, H2);
        QCOMPARE(depo.gidenSayisi(), 0);
        // Kayıt yok: satır açılmaz, giden'e yazılmaz.
        depo.yerelSil(u"tdv_gizli"_s, u"yok"_s, H3);
        QVERIFY(!depo.kayit(u"tdv_gizli"_s, u"yok"_s));
        QCOMPARE(depo.gidenSayisi(), 0);

        // Bir işlemin içinde de çalışır; giden kaydın HLC'siyle aynı.
        depo.yerelYaz(u"sozcuk_notu"_s, u"n1"_s, belge(0.2), H1);
        depo.gidenTemizle();
        QVERIFY(depo.islem([&] { depo.yerelSil(u"sozcuk_notu"_s, u"n1"_s, H3); }));
        QCOMPARE(depo.giden(-1).size(), 1);
        QCOMPARE(depo.giden(-1)[0].hlc, H3);
        QCOMPARE(depo.kayit(u"sozcuk_notu"_s, u"n1"_s)->hlc, H3);
    }

    void kayitlar_ad_alanina_gore()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.uzaktanUygula({u"not"_s, u"b"_s, belge(1), H1, false, 1});
        depo.uzaktanUygula({u"not"_s, u"a"_s, belge(1), H1, false, 2});
        depo.uzaktanUygula({u"kitap"_s, u"z"_s, belge(1), H1, false, 3});
        const auto notlar = depo.kayitlar(u"not"_s);
        QCOMPARE(notlar.size(), 2);
        QCOMPARE(notlar[0].key, u"a"_s);
        QCOMPARE(notlar[1].key, u"b"_s);
        const auto hepsi = depo.butunKayitlar();
        QCOMPARE(hepsi.size(), 3);
        QCOMPARE(hepsi[0].ns, u"kitap"_s);
        QCOMPARE(depo.kayit(u"not"_s, u"yok"_s), std::nullopt);
    }

    void durum_islemleri()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        QCOMPARE(depo.durum(u"esitleme.imlec"_s), std::nullopt);
        depo.durumYaz(u"esitleme.imlec"_s, u"12"_s);
        depo.durumYaz(u"esitleme.imlec"_s, u"13"_s);
        depo.durumYaz(u"esitleme.epoch"_s, u"2"_s);
        depo.durumYaz(u"esitlemeX"_s, u"kalır"_s);        // önek "esitleme." değil
        depo.durumYaz(u"esitleme%_"_s, u"kalır"_s);       // LIKE joker karakterleri önek sayılmaz
        depo.durumYaz(u"blob.abc"_s, u"1"_s);
        QCOMPARE(depo.durum(u"esitleme.imlec"_s), std::optional<QString>(u"13"_s));
        depo.durumSil(u"esitleme.imlec"_s);
        QCOMPARE(depo.durum(u"esitleme.imlec"_s), std::nullopt);
        depo.durumOnekiSil(u"esitleme."_s);
        QCOMPARE(depo.durum(u"esitleme.epoch"_s), std::nullopt);
        QCOMPARE(depo.durum(u"esitlemeX"_s), std::optional<QString>(u"kalır"_s));
        QCOMPARE(depo.durum(u"esitleme%_"_s), std::optional<QString>(u"kalır"_s));
        QCOMPARE(depo.durum(u"blob.abc"_s), std::optional<QString>(u"1"_s));
    }

    // Düzeltme 1 (m3): hlc.son gibi yalnız büyüyen durum tek SQL ifadesiyle koşullu yazılır (oku-karşılaştır-yaz yarışı yok):
    // ayrı bağlantılı iki iş parçacığı karışık sırayla yazsa da en büyük değer kalır.
    void durum_yalniz_buyur()
    {
        const QString yol = yeniDosya();
        Depo depo(yol);
        QVERIFY(depo.ac());
        depo.durumBuyut(u"hlc.son"_s, u"0000002"_s);
        QCOMPARE(depo.durum(u"hlc.son"_s), std::optional<QString>(u"0000002"_s));
        depo.durumBuyut(u"hlc.son"_s, u"0000001"_s);
        QCOMPARE(depo.durum(u"hlc.son"_s), std::optional<QString>(u"0000002"_s));
        depo.durumBuyut(u"hlc.son"_s, u"0000003"_s);
        QCOMPARE(depo.durum(u"hlc.son"_s), std::optional<QString>(u"0000003"_s));
        // Y-m9 (8b): iki iş parçacıklı kısım yalnız duman sınamasıdır; eski oku-karşılaştır-yaz biçimi de büyük olasılıkla
        // geçerdi (yarış penceresi dar). Ayırt eden yukarıdaki sıralı kısım ("0000001 küçültmez"): durumBuyut tek SQL ifadesi.
        const auto yazici = [&yol](int bas) {
            Depo d(yol);
            if (!d.ac()) return;
            for (int i = 0; i < 300; ++i)
                d.durumBuyut(u"yaris"_s, u"%1"_s.arg(bas + (i % 2 ? 1000 - i : i), 7, 10, QLatin1Char('0')));
        };
        std::thread a(yazici, 0), b(yazici, 1);
        a.join();
        b.join();
        QCOMPARE(depo.durum(u"yaris"_s), std::optional<QString>(u"0001000"_s));   // b: 1 + (1000 - 1)
    }

    void islem_hatada_geri_alinir()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        const bool sonuc = depo.islem([&] {
            depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.5), H1);
            depo.durumYaz(u"a"_s, u"1"_s);
            throw std::runtime_error("deneme");
        });
        QVERIFY(!sonuc);
        QCOMPARE(depo.kayit(u"kitap"_s, u"k"_s), std::nullopt);
        QCOMPARE(depo.gidenSayisi(), 0);
        QCOMPARE(depo.durum(u"a"_s), std::nullopt);
        // Başarılı işlem kalıcıdır; işlemden sonra depo kullanılabilir.
        QVERIFY(depo.islem([&] { depo.durumYaz(u"b"_s, u"2"_s); }));
        QCOMPARE(depo.durum(u"b"_s), std::optional<QString>(u"2"_s));
    }

    void ic_ice_islem_yalniz_kendini_geri_alir()   // Task 10: pull sayfası tek işlem, her kayıt ayrı
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        int basarisiz = 0;
        QVERIFY(depo.islem([&] {
            depo.durumYaz(u"dis"_s, u"1"_s);
            if (!depo.islem([&] { depo.durumYaz(u"ic1"_s, u"1"_s); throw std::runtime_error("bozuk"); }))
                ++basarisiz;
            if (!depo.islem([&] { depo.durumYaz(u"ic2"_s, u"1"_s); }))
                ++basarisiz;
        }));
        QCOMPARE(basarisiz, 1);
        QCOMPARE(depo.durum(u"dis"_s), std::optional<QString>(u"1"_s));
        QCOMPARE(depo.durum(u"ic1"_s), std::nullopt);
        QCOMPARE(depo.durum(u"ic2"_s), std::optional<QString>(u"1"_s));
    }

    // SQLite FULL/IOERR/NOMEM/BUSY'de bütün işlemi kendiliğinden geri alabilir. Sonra ROLLBACK TO başarısız
    // olur ve iç SAVEPOINT'ler kendi işlemini başlatıp RELEASE'te kalıcılaşırdı. Taklit: iç işte bağlantıda
    // doğrudan ROLLBACK, ardından hata.
    void kendiliginden_geri_alis_dis_islemi_bozar()
    {
        const QString dosya = yeniDosya();
        Depo depo(dosya);
        QVERIFY(depo.ac());
        bool ic = true, ic2 = true, dogrudanYazimHata = false;
        const bool dis = depo.islem([&] {
            depo.durumYaz(u"a"_s, u"1"_s);
            ic = depo.islem([&] {
                depo.durumYaz(u"b"_s, u"1"_s);
                QSqlQuery(depoBaglantisi(dosya)).exec(u"ROLLBACK"_s);
                throw DepoHatasi("SQLITE_FULL taklidi");
            });
            // Açılamayan iç işlem "geri alındı" değil "başlatılamadı" diye günlüğe yazılır.
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^İşlem başlatılamadı: dış işlem kendiliğinden geri alındı$"_s));
            ic2 = depo.islem([&] { depo.durumYaz(u"c"_s, u"1"_s); });
            try {
                depo.durumYaz(u"d"_s, u"1"_s);
            } catch (const DepoHatasi&) {
                dogrudanYazimHata = true;
                throw;
            }
        });
        QVERIFY(!ic);
        QVERIFY(!ic2);
        QVERIFY(dogrudanYazimHata);
        QVERIFY(!dis);
        for (const QString& k : {u"a"_s, u"b"_s, u"c"_s, u"d"_s})
            QCOMPARE(depo.durum(k), std::nullopt);
        // Depo sonra yine kullanılabilir.
        QVERIFY(depo.islem([&] { depo.durumYaz(u"e"_s, u"1"_s); }));
        QCOMPARE(depo.durum(u"e"_s), std::optional<QString>(u"1"_s));
    }

    void hesap_verisi_silinir_kurulum_kalir()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.durumYaz(u"cihaz.kurulum"_s, u"0123456789abcdef0123456789abcdef"_s);
        depo.durumYaz(u"esitleme.imlec"_s, u"5"_s);
        depo.durumYaz(u"esitleme.onay"_s, u"1"_s);
        depo.durumYaz(u"blob.abc"_s, u"1"_s);
        depo.yerelYaz(u"kitap"_s, u"k"_s, belge(0.5), H1);
        depo.uzaktanUygula({u"not"_s, u"n"_s, belge(1), H3, false, 4});
        depo.hesapVerisiniSil();
        QCOMPARE(depo.butunKayitlar().size(), 0);
        QCOMPARE(depo.gidenSayisi(), 0);
        QCOMPARE(depo.durum(u"esitleme.imlec"_s), std::nullopt);
        QCOMPARE(depo.durum(u"esitleme.onay"_s), std::nullopt);
        QCOMPARE(depo.durum(u"blob.abc"_s), std::nullopt);
        QCOMPARE(depo.durum(u"cihaz.kurulum"_s), std::optional<QString>(u"0123456789abcdef0123456789abcdef"_s));
    }

    // Okuma araçları Task 9: hesap değişince alınmış planlar da gider (plan listesi hesaba mühürlüdür).
    void hesap_verisini_sil_plan_onekini_siler()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.durumYaz(u"cihaz.kurulum"_s, u"0123456789abcdef0123456789abcdef"_s);
        depo.durumYaz(u"plan.liste_zamani"_s, u"100"_s);
        depo.durumYaz(u"plan.bilinen"_s, u"{}"_s);
        depo.durumYaz(u"plan.kitap.herkul:risale:sozler"_s, u"{}"_s);
        depo.durumYaz(u"plan.son_deneme"_s, u"5"_s);
        depo.durumYaz(u"planx.baska"_s, u"1"_s);   // birebir önek: "plan." değil
        depo.durumYaz(u"hlc.son"_s, u"h"_s);
        depo.hesapVerisiniSil();
        QVERIFY(depo.durumlar(u"plan."_s).isEmpty());
        QCOMPARE(depo.durum(u"planx.baska"_s), std::optional<QString>(u"1"_s));
        QCOMPARE(depo.durum(u"hlc.son"_s), std::optional<QString>(u"h"_s));
        QCOMPARE(depo.durum(u"cihaz.kurulum"_s), std::optional<QString>(u"0123456789abcdef0123456789abcdef"_s));
    }

    // Görev 9 düzeltme 2 (I1): kaydedilmemiş kelime notu taslakları cihazın yerel durumudur ("taslak." öneki); hesap değişince
    // (önceki hesabın verisiyle birlikte) silinir: bir hesabın taslağı başka hesabın aynı kelimesine yazılmaz.
    void hesap_verisini_sil_kelime_taslaklarini_siler()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.durumYaz(u"taslak.kelime"_s, uR"({"t":{"ihlas|694355":"yazılmamış"}})"_s);
        depo.durumYaz(u"taslakx.baska"_s, u"1"_s);   // birebir önek
        depo.hesapVerisiniSil();
        QCOMPARE(depo.durum(u"taslak.kelime"_s), std::nullopt);
        QCOMPARE(depo.durum(u"taslakx.baska"_s), std::optional<QString>(u"1"_s));
    }

    // Görev 9 düzeltme 2 (I1): taslaklar veri iş parçacığında `durum` tablosuna yazılır (kaydetmeyen kipte de: kullanıcı verisi
    // değil, eşitlenmez), yeniden açılışta istenince aynen gelir; başka hesaba bağlanınca GUI'ye "silindi" ile bildirilir, sahibinin
    // kasasına gider ve sahibi dönünce kendiliğinden gelir (A3-29).
    void kelime_taslaklari_kalici_hesapla_gidip_gelir()
    {
        QTemporaryDir veri;
        QVERIFY(veri.isValid());
        VeriVekili* vekil = VeriVekili::ornek();
        QList<QPair<QString, bool>> gelen;
        const QMetaObject::Connection bag = connect(vekil, &VeriVekili::kelimeTaslaklariGeldi, this,
                                                    [&](const QString& json, bool silindi) { gelen.append({json, silindi}); });
        const auto ayir = qScopeGuard([&] {
            disconnect(bag);
            vekil->kaydetmeAyarla(true);
            vekil->durdur();
        });
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        vekil->kelimeTaslaklariniIste();
        QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 1, 5000);
        QCOMPARE(gelen.at(0), (QPair<QString, bool>(QString(), false)));
        // Kaydetmeyen kipte de yazılır.
        vekil->kaydetmeAyarla(false);
        const QString json = uR"({"t":{"ihlas|694355":"yazılmamış"}})"_s;
        vekil->kelimeTaslaklariYaz(json);
        vekil->durdur();
        {
            Depo depo(veri.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            QCOMPARE(depo.durum(u"taslak.kelime"_s), std::optional<QString>(json));
        }
        // Yeniden açılış: aynı metin gelir.
        QSignalSpy ikinci(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(ikinci.wait(5000));
        vekil->kelimeTaslaklariniIste();
        QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 2, 5000);
        QCOMPARE(gelen.at(1), (QPair<QString, bool>(json, false)));
        // Boş metin anahtarı siler.
        vekil->kelimeTaslaklariYaz(QString());
        vekil->kelimeTaslaklariniIste();
        QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 3, 5000);
        QCOMPARE(gelen.at(2), (QPair<QString, bool>(QString(), false)));
        // Başka hesaba bağlanınca "silindi" bildirilir, sonra yeni hesabınkiler (yok) gelir.
        vekil->kelimeTaslaklariYaz(json);
        VeriServisi* s = vekil->servis();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QCOMPARE(gelen.size(), 3);   // ilk hesap: silinmez
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 5, 5000);
        QCOMPARE(gelen.at(3), (QPair<QString, bool>(QString(), true)));
        QCOMPARE(gelen.at(4), (QPair<QString, bool>(QString(), false)));
        // Yeni hesabın kendi taslağı da karışmaz; sahibi dönünce onunki gelir.
        const QString yeni = uR"({"t":{"ihlas|694355":"yeni hesabın"}})"_s;
        vekil->kelimeTaslaklariYaz(yeni);
        for (const auto& [hesap, beklenen] : {std::pair(u"hesap-a"_s, json), std::pair(u"hesap-b"_s, yeni)}) {
            gelen.clear();
            QMetaObject::invokeMethod(s, [s, hesap] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, hesap); },
                                      Qt::BlockingQueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 2, 5000);
            QCOMPARE(gelen.at(0), (QPair<QString, bool>(QString(), true)));
            QCOMPARE(gelen.at(1), (QPair<QString, bool>(beklenen, false)));
        }
    }

    // Görev 9 düzeltme 3 (m3): hesap değişirken GUI'nin silmeyi duymadan kuyruğa koyduğu taslak yazımı, silmeden sonra işlense de
    // yeni hesabın yerel deposuna yazılmaz (eski hesabın notları yeni hesabın kelimelerine gitmesin). GUI silmeyi duyduktan
    // sonraki yazım yazılır.
    void kelime_taslaklari_hesap_degisimindeki_bayat_yazim_dusmez()
    {
        QTemporaryDir veri;
        QVERIFY(veri.isValid());
        VeriVekili* vekil = VeriVekili::ornek();
        QList<QPair<QString, bool>> gelen;
        const QMetaObject::Connection bag = connect(vekil, &VeriVekili::kelimeTaslaklariGeldi, this,
                                                    [&](const QString& json, bool silindi) { gelen.append({json, silindi}); });
        const auto ayir = qScopeGuard([&] {
            disconnect(bag);
            vekil->durdur();
        });
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        vekil->kelimeTaslaklariniIste();
        QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 1, 5000);
        VeriServisi* s = vekil->servis();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        const QString eski = uR"({"t":{"ihlas|694355":"eski hesabın notu"}})"_s;
        vekil->kelimeTaslaklariYaz(eski);
        // Veri iş parçacığı yeni hesaba bağlanıp eski hesabın verisini siler; GUI bunu henüz duymadan (aynı turda) eski
        // taslakları yazar: yazım silmeden sonra işlenir.
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        vekil->kelimeTaslaklariYaz(eski);
        QMetaObject::invokeMethod(s, [] {}, Qt::BlockingQueuedConnection);   // kuyruk işlendi
        {
            std::optional<QString> durum;
            QMetaObject::invokeMethod(s, [s, &durum] { durum = s->depo()->durum(u"taslak.kelime"_s); },
                                      Qt::BlockingQueuedConnection);
            QCOMPARE(durum, std::optional<QString>());
        }
        QTRY_COMPARE_WITH_TIMEOUT(gelen.size(), 3, 5000);
        QCOMPARE(gelen.at(1), (QPair<QString, bool>(QString(), true)));
        QCOMPARE(gelen.at(2), (QPair<QString, bool>(QString(), false)));
        // Silmeyi duyduktan sonra yazılan (yeni hesabın) taslak yazılır.
        const QString yeni = uR"({"t":{"ihlas|694355":"yeni hesabın notu"}})"_s;
        vekil->kelimeTaslaklariYaz(yeni);
        QMetaObject::invokeMethod(s, [] {}, Qt::BlockingQueuedConnection);
        std::optional<QString> durum;
        QMetaObject::invokeMethod(s, [s, &durum] { durum = s->depo()->durum(u"taslak.kelime"_s); },
                                  Qt::BlockingQueuedConnection);
        QCOMPARE(durum, std::optional<QString>(yeni));
    }

    // 8a R1-m4 (dal sonu): başka hesaba bağlanılıp önceki hesabın verisi silinince Anytype eşitleyicisine haber gider
    // (anytypeKayitlariDegisti): kelime dizini önbelleği geçersizlenir, süren kelime aktarımı silinen kelimelere iş vermez.
    void hesap_degisince_anytype_kayitlari_degisti_yayilir()
    {
        QTemporaryDir veri;
        QVERIFY(veri.isValid());
        VeriVekili* vekil = VeriVekili::ornek();
        const auto ayir = qScopeGuard([&] { vekil->durdur(); });
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        VeriServisi* s = vekil->servis();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QSignalSpy degisti(s, &VeriServisi::anytypeKayitlariDegisti);
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        QCOMPARE(degisti.size(), 1);
    }

    // Genel denetim K2: hesap değişirken GUI'nin silmeyi duymadan kuyruğa koyduğu konum, son okuma, okuma günlüğü, okunan bölüm
    // ve işaret (yer imi; Defter notu da aynı yoldan) yazımları silmeden sonra işlense de yeni hesabın deposuna yazılmaz.
    // GUI silmeyi duyduktan sonraki yazım yazılır.
    void hesap_degisimindeki_bayat_okuma_ve_isaret_yazimi_dusmez()
    {
        QTemporaryDir veri;
        QVERIFY(veri.isValid());
        VeriVekili* vekil = VeriVekili::ornek();
        const auto ayir = qScopeGuard([&] { vekil->durdur(); });
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        VeriServisi* s = vekil->servis();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        const quint64 once = vekil->hesapNesli();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        // GUI henüz duymadı (aynı tur): eski hesabın kuyruğa giren yazımları.
        QCOMPARE(vekil->hesapNesli(), once);
        const QString kitap = u"herkul:risale:sozler"_s;
        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        vekil->konumYaz(kitap, uR"({"bolum":1})"_s, 0.25);
        vekil->sonOkumaYaz(u"herkul:risale:mektubat"_s, uR"({"bolum":2})"_s, 0.5);
        vekil->oturumYaz(kitap, simdi - 120'000, simdi, -1, -1);
        vekil->bolumOkundu(kitap, 3, simdi);
        YerImi y;
        y.anahtar = yeniAnahtar();
        y.kitap = kitap;
        y.bolum = 3;
        y.konum = YerImi::karakterKonumu(10);
        y.baslik = u"s. 1"_s;
        y.olusturma = y.guncelleme = simdi;
        IsaretVekili::ornek()->yerImiYaz(y);
        QMetaObject::invokeMethod(s, [] {}, Qt::BlockingQueuedConnection);   // kuyruk işlendi
        auto sayilar = [&] {
            QStringList ns;
            QMetaObject::invokeMethod(s, [s, &ns] {
                for (const QString& n : {u"kitap"_s, u"okuma_kaydi"_s, u"okuma_araligi"_s, okunan_bolum::NS, isaret_ns::YER_IMI})
                    if (!s->depo()->kayitlar(n).isEmpty())
                        ns << n;
            }, Qt::BlockingQueuedConnection);
            return ns;
        };
        QCOMPARE(sayilar(), QStringList());
        // Silmeyi duyduktan sonra yazılan (yeni hesabın) konum ve yer imi yazılır.
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hesapNesli() != once, 5000);
        vekil->konumYaz(kitap, uR"({"bolum":1})"_s, 0.25);
        y.anahtar = yeniAnahtar();
        IsaretVekili::ornek()->yerImiYaz(y);
        QMetaObject::invokeMethod(s, [] {}, Qt::BlockingQueuedConnection);
        QCOMPARE(sayilar(), (QStringList{u"kitap"_s, isaret_ns::YER_IMI}));
    }

    void durumlar_onekle_anahtar_sirasiyla()
    {
        Depo depo(yeniDosya());
        QVERIFY(depo.ac());
        depo.durumYaz(u"plan.kitap.b"_s, u"2"_s);
        depo.durumYaz(u"plan.kitap.a"_s, u"1"_s);
        depo.durumYaz(u"plan.kitap_"_s, u"x"_s);   // LIKE jokeri yok: "_" birebir
        depo.durumYaz(u"plan.kitapX"_s, u"y"_s);
        depo.durumYaz(u"plan.liste_zamani"_s, u"9"_s);
        const QList<std::pair<QString, QString>> beklenen{{u"plan.kitap.a"_s, u"1"_s}, {u"plan.kitap.b"_s, u"2"_s}};
        QCOMPARE(depo.durumlar(u"plan.kitap."_s), beklenen);
        QCOMPARE(depo.durumlar(u"plan."_s).size(), 5);
        QVERIFY(depo.durumlar(u"yok."_s).isEmpty());
    }

    void qml_tekili_ayni_ornek()
    {
        {
            QQmlEngine motor;
            QQmlComponent bilesen(&motor);
            bilesen.setData("import QtQml\nimport KelamOkur\n"
                            "QtObject { property QtObject v: VeriVekili; property bool h: VeriVekili.hazir }",
                            QUrl());
            std::unique_ptr<QObject> nesne(bilesen.create());
            QVERIFY2(nesne, qPrintable(bilesen.errorString()));
            QCOMPARE(nesne->property("v").value<QObject*>(), VeriVekili::ornek());
            QCOMPARE(nesne->property("h").toBool(), false);
        }
        QVERIFY(VeriVekili::ornek());   // motor yok olunca tekil yaşamaya devam eder (CppOwnership)
    }

    // Kapanıştan hemen önce veri iş parçacığına kuyruklanan yazımlar (Task 5/8: son konum ve oturum) kaybolmamalı.
    // Zorlanmış koşul: veri iş parçacığı bir işle meşgulken N yazım kuyruklanır ve hemen durdur() çağrılır;
    // yazımlar, o anda işlenen olay toplu işinden sonra kuyruğa girdiği için ancak kapanış onların arkasına
    // kuyruklanırsa işlenir.
    void kapanista_kuyruktaki_yazimlar_kaybolmaz()
    {
        QTemporaryDir veri;
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        VeriServisi* servis = vekil->servis();
        QSemaphore basladi;
        QMetaObject::invokeMethod(servis, [&basladi] {
            basladi.release();
            QThread::msleep(200);
        }, Qt::QueuedConnection);
        QVERIFY(basladi.tryAcquire(1, 5000));
        constexpr int N = 50;
        for (int i = 0; i < N; ++i)
            QMetaObject::invokeMethod(servis, [servis, i] { servis->depo()->durumYaz(u"sinama.%1"_s.arg(i), QString::number(i)); },
                                      Qt::QueuedConnection);
        vekil->durdur();
        Depo depo(veri.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        int bulunan = 0;
        for (int i = 0; i < N; ++i)
            bulunan += depo.durum(u"sinama.%1"_s.arg(i)) == std::optional<QString>(QString::number(i));
        QCOMPARE(bulunan, N);
    }

    void gecersiz_kurulum_kimligi_yenilenir()
    {
        QTemporaryDir veri;
        {
            Depo depo(veri.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            depo.durumYaz(u"cihaz.kurulum"_s, u"BOZUK-kimlik"_s);
        }
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        QTest::ignoreMessage(QtWarningMsg, "Geçersiz kurulum kimliği yenilendi.");
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        const QString kimlik = vekil->kurulumKimligi();
        QVERIFY2(VeriServisi::kurulumKimligiGecerli(kimlik), qPrintable(kimlik));
        vekil->durdur();
        Depo depo(veri.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        QCOMPARE(depo.durum(u"cihaz.kurulum"_s), std::optional<QString>(kimlik));
    }

    void veri_servisi_ayri_is_parcaciginda()
    {
        QTemporaryDir veri;
        QVERIFY(veri.isValid());
        VeriVekili* vekil = VeriVekili::ornek();
        QVERIFY(!vekil->hazir());
        QSignalSpy hazir(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(hazir.wait(5000));
        QCOMPARE(hazir.count(), 1);
        QVERIFY(vekil->hazir());
        QVERIFY(vekil->servis());
        QVERIFY(vekil->servis()->thread() != qApp->thread());
        QVERIFY(vekil->servis()->thread()->isRunning());
        const QString kurulum = vekil->kurulumKimligi();
        QVERIFY2(QRegularExpression(u"^[0-9a-f]{32}$"_s).match(kurulum).hasMatch(), qPrintable(kurulum));
        QVERIFY(QFileInfo::exists(veri.filePath(u"kelam.sqlite"_s)));

        // Kayıtlar veri iş parçacığında okunur, GUI iş parçacığındaki alıcıya kuyrukla (QList<Kayit> kopyası) gelir.
        Qt::HANDLE okuyan = nullptr;
        connect(vekil->servis(), &VeriServisi::kayitlar, vekil->servis(),
                [&] { okuyan = QThread::currentThreadId(); }, Qt::DirectConnection);
        std::optional<QList<Kayit>> gelen;
        Qt::HANDLE alan = nullptr;
        connect(vekil->servis(), &VeriServisi::kayitlar, this, [&](const QString& ns, const QList<Kayit>& liste) {
            if (ns == u"kitap"_s) {
                gelen = liste;
                alan = QThread::currentThreadId();
            }
        });
        QMetaObject::invokeMethod(vekil->servis(), "kayitlariGonder", Qt::QueuedConnection, Q_ARG(QString, u"kitap"_s));
        QTRY_VERIFY_WITH_TIMEOUT(gelen.has_value(), 5000);
        QVERIFY(gelen->isEmpty());
        QVERIFY(okuyan && okuyan != QThread::currentThreadId());
        QCOMPARE(alan, QThread::currentThreadId());

        // İkinci açılışta aynı kurulum kimliği.
        vekil->durdur();
        QVERIFY(!vekil->hazir());
        QCOMPARE(vekil->servis(), nullptr);
        QSignalSpy ikinci(vekil, &VeriVekili::hazirDegisti);
        vekil->baslat(veri.path());
        QVERIFY(ikinci.wait(5000));
        QCOMPARE(vekil->kurulumKimligi(), kurulum);
        vekil->durdur();
    }

    // Okur Sunum kişilerin kayıtlarını yalnız bellekte tutar: ":memory:" uyarısız açılır, her örnek ayrı bir veritabanıdır,
    // özetler dosyadakiyle aynı kurulur, geçici tablolar da bellekte kalır ve diske hiçbir şey yazılmaz.
    void bellekte_depo()
    {
        QTemporaryDir bos;
        const QString eski = QDir::currentPath();
        QVERIFY(QDir::setCurrent(bos.path()));
        const auto don = qScopeGuard([&] { QDir::setCurrent(eski); });
        QTest::failOnWarning(QRegularExpression(u".*"_s));
        {
            Depo a(Depo::BELLEKTE), b(Depo::BELLEKTE);
            QVERIFY(a.ac());
            QVERIFY(b.ac());
            QVERIFY(a.islem([&] {
                a.uzaktanUygula({u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, u"herkul:x"_s}, {u"note"_s, u"uydurma"_s}}, H1, false, 3});
                a.uzaktanUygula({u"sozcuk_bakis"_s, u"b1"_s,
                                 QJsonObject{{u"sozcuk"_s, u"deneme|"_s}, {u"kitapId"_s, u"herkul:x"_s}}, H1, false, 4});
                a.uzaktanUygula({u"sozcuk"_s, u"deneme|"_s, QJsonObject{{u"gorunen"_s, u"deneme"_s}}, H1, false, 5});
                a.uzaktanUygula({u"okuma_kaydi"_s, u"herkul:x:2026-01-02:cihaz"_s, 
                                 QJsonObject{{u"duration"_s, 60000}, {u"startTime"_s, 0}, {u"endTime"_s, 0}}, H1, false, 6});
            }));
            QCOMPARE(IsaretOzeti::kur(a).isaretler.value(u"herkul:x"_s).size(), 1);
            QVERIFY(b.butunKayitlar().isEmpty());
            QSqlQuery gecici(depoBaglantisi(Depo::BELLEKTE));
            QVERIFY(gecici.exec(u"PRAGMA temp_store"_s) && gecici.next());
            QCOMPARE(gecici.value(0).toInt(), 2);
            const SozlukOzeti s = SozlukOzeti::kur(a);
            QCOMPARE(s.sozcukler.size(), 1);
            QCOMPARE(s.bakislar.value(u"deneme|"_s).size(), 1);
            QCOMPARE(anytype::butunYerelKatkilar(a).value(u"herkul:x"_s).size(), 1);
        }
        QCOMPARE(QDir(bos.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot), QStringList());
    }
};

QTEST_MAIN(TstDepo)
#include "tst_depo.moc"
