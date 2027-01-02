// Sözlük ad alanları (Task 2): belge sözleşmesi ve uzak kaydın birleştirme kuralları. Android
// SozlukAdAlanlariTest'in birebir karşılıkları, aynı değerlerle; Depo gerçek (geçici SQLite).
//
// Android'deki sözcük/bakış/not tabloları masaüstünde kayit satırlarıdır: "satır yok" = canlı kayıt yok, BEKLET'in
// karşılığı ham yazılmış ama ebeveyni canlı olmayan çocuk (ebeveyniCanli == false).

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/sozluk/SozlukAdAlanlari.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "yardimci/Yavas.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString KURULUM = u"a1b2c3d4e5f60718293a4b5c6d7e8f90"_s;

QJsonObject sozcukBelgesi(qint64 ilk, qint64 son, const QString& tur = TUR_ILGILI, const QString& gorunen = u"X"_s)
{
    return QJsonObject{{u"gorunen"_s, gorunen},     {u"katliAnahtar"_s, u"x"_s},  {u"tdvBaslik"_s, u"X başlık"_s},
                       {u"tdvTanim"_s, u"x tanımı"_s}, {u"tdvTur"_s, tur},          {u"favori"_s, false},
                       {u"favoriTarih"_s, QJsonValue::Null}, {u"ilkBakis"_s, ilk}, {u"sonBakis"_s, son}};
}

QJsonObject bakisBelgesi(const QString& sozcuk = u"x|k"_s)
{
    return QJsonObject{{u"sozcuk"_s, sozcuk},       {u"kitapId"_s, u"herkul:pirlanta:a"_s}, {u"bolum"_s, 3},
                       {u"konum"_s, 42},            {u"locatorJson"_s, QJsonValue::Null},
                       {u"cevreMetin"_s, u"çevre metin"_s}, {u"tarih"_s, 700},         {u"katliYazilis"_s, u"x"_s}};
}

QJsonObject notBelgesi(const QString& sozcuk, const QString& metin)
{
    return QJsonObject{{u"sozcuk"_s, sozcuk}, {u"metin"_s, metin}};
}

QJsonObject acilisBelgesi(int sayi, qint64 son)
{
    return QJsonObject{{u"sayi"_s, sayi}, {u"son"_s, son}};
}

QSet<QString> anahtarlar(const QJsonObject& o)
{
    const QStringList l = o.keys();
    return {l.begin(), l.end()};
}

QJsonObject sozlesme()
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/sozluk-sozlesme.json"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

class SozlukAdAlanlariSinamasi : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dizin;
    std::unique_ptr<Depo> depo;
    std::unique_ptr<SozlukAdAlanlari> alanlar;
    qint64 seq = 0;
    int yerelSayac = 0;

    // Android AdAlaniTestOrtami.kayit: telefonun HLC'si (varsayılan 5 000 ms), doc yoksa silme.
    SozlukSonucu uygula(const QString& ns, const QString& key, const std::optional<QJsonObject>& doc,
                        bool yerelBekliyor = false, qint64 ms = 5000)
    {
        const UzakKayit k{ns, key, doc, Hlc::bicim(ms, 0, u"telefon001"_s), !doc.has_value(), ++seq};
        SozlukSonucu sonuc = SozlukSonucu::Yoksay;
        if (!depo->islem([&] { sonuc = alanlar->uygula(k, yerelBekliyor); }))
            qFatal("uygula işlemi geri alındı");
        return sonuc;
    }

    // Yerel yazım (masaüstü HLC'si) ve giden'in temizlenmesi: Android testindeki sozcukUpsert + gideniTemizle.
    void yerel(const QString& ns, const QString& key, const QJsonObject& doc)
    {
        depo->yerelYaz(ns, key, doc, Hlc::bicim(1000, ++yerelSayac, KURULUM));
        depo->gidenTemizle();
    }

    void sozcuk(const QString& tdvId = u"x"_s, const QString& kubbealtiId = u"k"_s, qint64 ilk = 100, qint64 son = 500,
                const QString& tur = TUR_ILGILI)
    {
        yerel(sozluk_ns::SOZCUK, sozcukAnahtari(tdvId, kubbealtiId), sozcukBelgesi(ilk, son, tur));
    }

    std::optional<Kayit> canli(const QString& ns, const QString& key) const
    {
        std::optional<Kayit> k = depo->kayit(ns, key);
        if (!k || k->silindi || !k->doc)
            return std::nullopt;
        return k;
    }

    std::optional<Sozcuk> sozcukOku(const QString& key) const
    {
        const auto k = canli(sozluk_ns::SOZCUK, key);
        const auto cift = sozcukCifti(key);
        if (!k || !cift)
            return std::nullopt;
        return Sozcuk::belgeden(cift->first, cift->second, *k->doc, Hlc::ms(k->hlc));
    }

    QStringList gidenAnahtarlar() const
    {
        QStringList l;
        for (const Depo::Giden& g : depo->giden(-1)) {
            const auto k = depo->kayit(g.ns, g.key);
            l << g.ns + u'/' + g.key + (k && k->silindi ? u" silindi"_s : QString());
        }
        l.sort();
        return l;
    }

private slots:
    void init()
    {
        dizin = std::make_unique<QTemporaryDir>();
        QVERIFY(dizin->isValid());
        depo = std::make_unique<Depo>(dizin->filePath(u"depo.sqlite"_s));
        QVERIFY(depo->ac());
        alanlar = std::make_unique<SozlukAdAlanlari>(*depo, KURULUM);
        seq = 0;
    }

    void cleanup()
    {
        alanlar.reset();
        depo.reset();
        dizin.reset();
    }

    // --- anahtarlar ---

    void sozcuk_anahtari_duz_dikey_cizgi()
    {
        QCOMPARE(sozcukAnahtari(u"x"_s, u"k"_s), u"x|k"_s);
        QCOMPARE(sozcukAnahtari(QString(), u"k"_s), u"|k"_s);
        QCOMPARE(sozcukCifti(u"x|k"_s), (std::optional<std::pair<QString, QString>>({u"x"_s, u"k"_s})));
        QCOMPARE(sozcukCifti(u"x|"_s), (std::optional<std::pair<QString, QString>>({u"x"_s, QString()})));
        QCOMPARE(sozcukCifti(u"a|b|c"_s), (std::optional<std::pair<QString, QString>>({u"a"_s, u"b|c"_s})));   // ilk |
        QVERIFY(!sozcukCifti(u"|"_s));
        QVERIFY(!sozcukCifti(u"dikeysiz"_s));
        QVERIFY(!sozcukCifti(QString()));
    }

    // --- sozcuk ---

    void sozcuk_ilk_min_son_max()
    {
        sozcuk(u"x"_s, u"k"_s, 100, 500);

        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(50, 400)), SozlukSonucu::GeriGonder);
        QCOMPARE(sozcukOku(u"x|k"_s)->ilkBakis, 50);
        QCOMPARE(sozcukOku(u"x|k"_s)->sonBakis, 500);

        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(50, 600)), SozlukSonucu::Uygulandi);
        QCOMPARE(sozcukOku(u"x|k"_s)->ilkBakis, 50);
        QCOMPARE(sozcukOku(u"x|k"_s)->sonBakis, 600);
        // Uygulama giden'e yazmaz (GERI_GONDER'i motor işaretler).
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    void dogrudan_tur_kalir()
    {
        sozcuk(u"x"_s, u"k"_s, 100, 500, TUR_DOGRUDAN);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(100, 500, TUR_ILGILI)), SozlukSonucu::GeriGonder);
        QCOMPARE(sozcukOku(u"x|k"_s)->tdvTur, TUR_DOGRUDAN);

        // Uzak "dogrudan" yerel "ilgili"yi yükseltir.
        sozcuk(u"y"_s, u"k"_s, 100, 500, TUR_ILGILI);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"y|k"_s, sozcukBelgesi(100, 500, TUR_DOGRUDAN)), SozlukSonucu::Uygulandi);
        QCOMPARE(sozcukOku(u"y|k"_s)->tdvTur, TUR_DOGRUDAN);
    }

    void sozcuk_lww_alanlari_yerel_bekliyorsa_kalir()
    {
        sozcuk(u"x"_s, u"k"_s, 100, 500);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(50, 400, TUR_ILGILI, u"Uzak"_s), true),
                 SozlukSonucu::GeriGonder);
        auto s = sozcukOku(u"x|k"_s);
        QCOMPARE(s->gorunen, u"X"_s);
        QCOMPARE(s->ilkBakis, 50);
        QCOMPARE(s->sonBakis, 500);
        // Bekleyen yoksa uzak kazanır.
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(50, 500, TUR_ILGILI, u"Uzak"_s)),
                 SozlukSonucu::Uygulandi);
        QCOMPARE(sozcukOku(u"x|k"_s)->gorunen, u"Uzak"_s);
    }

    void sozcuk_yoksa_eklenir_silinince_cocuklari_gider()
    {
        QJsonObject doc = sozcukBelgesi(10, 20);
        doc.insert(u"favori"_s, true);
        doc.insert(u"favoriTarih"_s, 15);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|"_s, doc), SozlukSonucu::Uygulandi);
        const auto s = sozcukOku(u"x|"_s);
        QVERIFY(s);
        QCOMPARE(s->gorunen, u"X"_s);
        QCOMPARE(s->ilkBakis, 10);
        QCOMPARE(s->sonBakis, 20);
        QCOMPARE(s->favori, true);
        QCOMPARE(s->favoriTarih, std::optional<qint64>(15));
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi(u"x|"_s)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|"_s, u"a"_s)), SozlukSonucu::Uygulandi);
        // Başka sözcüğün çocuğu kalır.
        sozcuk(u"y"_s, u"k"_s);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b2"_s, bakisBelgesi(u"y|k"_s)), SozlukSonucu::Uygulandi);

        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(!canli(sozluk_ns::SOZCUK, u"x|"_s));
        QVERIFY(!canli(sozluk_ns::BAKIS, u"b1"_s));
        QVERIFY(!canli(sozluk_ns::NOT, u"n1"_s));
        QVERIFY(canli(sozluk_ns::BAKIS, u"b2"_s));
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    // JSON1'siz SQLite'ta (Depo C++ taramasına düşer) sözcük silmesinin kademesi JSON yoluyla birebir aynı sonucu verir.
    void kademe_json1siz_ayni_sonuc()
    {
        const auto calistir = [&](Depo::JsonDestegi kip) {
            alanlar.reset();
            depo.reset();
            depo = std::make_unique<Depo>(dizin->filePath(u"kademe-%1.sqlite"_s.arg(int(kip))), kip);
            [&] { QVERIFY(depo->ac()); }();
            alanlar = std::make_unique<SozlukAdAlanlari>(*depo, KURULUM);
            seq = 0;
            sozcuk();
            sozcuk(u"y"_s, u"k"_s);
            uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi(u"x|k"_s));
            uygula(sozluk_ns::BAKIS, u"b2"_s, bakisBelgesi(u"y|k"_s));
            uygula(sozluk_ns::BAKIS, u"b3"_s, bakisBelgesi(u"x|k"_s));
            uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|k"_s, u"a"_s));
            uygula(sozluk_ns::NOT, u"n2"_s, notBelgesi(u"y|k"_s, u"b"_s));
            // Bozuk belge (sozcuk alanı sayı) ve yetim çocuk eşleşmez.
            uygula(sozluk_ns::NOT, u"n3"_s, QJsonObject{{u"sozcuk"_s, 5}, {u"metin"_s, u"c"_s}});
            uygula(sozluk_ns::NOT, u"n4"_s, notBelgesi(u"z|k"_s, u"d"_s));
            const SozlukSonucu sonuc = uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt, false, 6000);
            QStringList durum{QString::number(int(sonuc))};
            for (const Kayit& k : depo->butunKayitlar())
                durum << k.ns + u'/' + k.key + (k.silindi ? u" silindi"_s : QString());
            return durum;
        };
        const QStringList jsonIle = calistir(Depo::JsonDestegi::Algila);
        QVERIFY(depo->jsonDestegi());
        const QStringList taramayla = calistir(Depo::JsonDestegi::Yok);
        QVERIFY(!depo->jsonDestegi());
        QCOMPARE(taramayla, jsonIle);
        QVERIFY(jsonIle.contains(u"sozcuk_bakis/b1 silindi"_s));
        QVERIFY(jsonIle.contains(u"sozcuk_bakis/b3 silindi"_s));
        QVERIFY(jsonIle.contains(u"sozcuk_notu/n1 silindi"_s));
        QVERIFY(jsonIle.contains(u"sozcuk_bakis/b2"_s));
        QVERIFY(jsonIle.contains(u"sozcuk_notu/n2"_s));
    }

    void silme_yetim_cocuga_dokunmaz()
    {
        // Ebeveyni henüz gelmemiş (BEKLET) ham çocuklar, yerelde canlı olmayan sözcüğün uzak silmesiyle gitmez:
        // Android'de sync_bekleyen'deki çocuk da sözcük silmesinden etkilenmez.
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b-yetim"_s, bakisBelgesi(u"x|k"_s)), SozlukSonucu::Beklet);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n-yetim"_s, notBelgesi(u"x|k"_s, u"a"_s)), SozlukSonucu::Beklet);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt), SozlukSonucu::Uygulandi);
        for (const auto& [ns, key] : {std::pair{sozluk_ns::BAKIS, u"b-yetim"_s}, std::pair{sozluk_ns::NOT, u"n-yetim"_s}}) {
            const auto k = depo->kayit(ns, key);
            QVERIFY(k);
            QVERIFY(!k->silindi);
            QVERIFY(!alanlar->ebeveyniCanli(*k));
        }
        // Ebeveyn sonra gelince görünürler.
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(1, 2)), SozlukSonucu::Uygulandi);
        QVERIFY(alanlar->ebeveyniCanli(*depo->kayit(sozluk_ns::BAKIS, u"b-yetim"_s)));
        QVERIFY(alanlar->ebeveyniCanli(*depo->kayit(sozluk_ns::NOT, u"n-yetim"_s)));
    }

    // Kademe taraması SQL'de (json_extract): 20 000 bakışlık depoda sözcük silmesi hızlı, yalnız o sözcüğün
    // çocukları gider.
    void sozcuk_silmesi_yirmi_bin_bakista_hizli()
    {
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        constexpr int BAKIS = 20000;
        sozcuk();
        QVERIFY(depo->islem([&] {
            for (int i = 0; i < BAKIS; ++i) {
                const QString s = i % 200 == 0 ? u"x|k"_s : u"w%1|"_s.arg(i % 3000);
                depo->birlesikYaz(sozluk_ns::BAKIS, u"00000000-0000-4000-8000-%1"_s.arg(i, 12, 10, QChar(u'0')),
                                  bakisBelgesi(s), Hlc::bicim(5000, 0, u"telefon001"_s), i + 1);
            }
            depo->birlesikYaz(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|k"_s, u"a"_s), Hlc::bicim(5000, 0, u"telefon001"_s), 1);
        }));
        QElapsedTimer sure;
        sure.start();
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt, false, 6000), SozlukSonucu::Uygulandi);
        const qint64 ms = sure.elapsed();
        qInfo("Sözcük silmesi, %d bakış: %lld ms (sınır 200)", BAKIS, ms);
        QVERIFY2(ms < 200, qPrintable(u"%1 ms"_s.arg(ms)));
        int canliBakis = 0;
        for (const Kayit& k : depo->kayitlar(sozluk_ns::BAKIS))
            if (!k.silindi)
                ++canliBakis;
        QCOMPARE(canliBakis, BAKIS - BAKIS / 200);
        QVERIFY(!canli(sozluk_ns::NOT, u"n1"_s));
    }

    void sozcuk_silmesi_yerel_bekliyorsa_yoksayilir()
    {
        sozcuk();
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt, true), SozlukSonucu::Yoksay);
        QVERIFY(sozcukOku(u"x|k"_s));
    }

    void gecersiz_sozcuk_anahtari_yoksayilir()
    {
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"|"_s, sozcukBelgesi(1, 2)), SozlukSonucu::Yoksay);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"dikeysiz"_s, sozcukBelgesi(1, 2)), SozlukSonucu::Yoksay);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"|"_s, std::nullopt), SozlukSonucu::Yoksay);
        QVERIFY(!depo->kayit(sozluk_ns::SOZCUK, u"|"_s));
        sozcuk();
        // Bakış ya da notun `sozcuk` alanı ayrıştırılamazsa beklemez, yok sayılır.
        for (const QString& bozuk : {u"|"_s, u"dikeysiz"_s, QString()}) {
            QCOMPARE(uygula(sozluk_ns::BAKIS, u"b-"_s + bozuk, bakisBelgesi(bozuk)), SozlukSonucu::Yoksay);
            QCOMPARE(uygula(sozluk_ns::NOT, u"n-"_s + bozuk, notBelgesi(bozuk, u"a"_s)), SozlukSonucu::Yoksay);
            QVERIFY(!depo->kayit(sozluk_ns::BAKIS, u"b-"_s + bozuk));
            QVERIFY(!depo->kayit(sozluk_ns::NOT, u"n-"_s + bozuk));
        }
        QJsonObject eksik = bakisBelgesi();
        eksik.remove(u"sozcuk"_s);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b-eksik"_s, eksik), SozlukSonucu::Yoksay);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n-eksik"_s, QJsonObject{{u"metin"_s, u"a"_s}}), SozlukSonucu::Yoksay);
    }

    void yeni_sozcuk_eksik_alanlar_varsayilanla()
    {
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|"_s, QJsonObject{{u"gorunen"_s, u"X"_s}}, false, 7000),
                 SozlukSonucu::Uygulandi);
        const auto s = sozcukOku(u"x|"_s);
        QVERIFY(s);
        QCOMPARE(s->gorunen, u"X"_s);
        QCOMPARE(s->katliAnahtar, QString());
        QCOMPARE(s->tdvBaslik, QString());
        QCOMPARE(s->tdvTanim, QString());
        QCOMPARE(s->tdvTur, QString());
        QCOMPARE(s->favori, false);
        QCOMPARE(s->favoriTarih, std::nullopt);
        QCOMPARE(s->sonBakis, 7000);   // sonBakis yoksa kaydın damgası
        QCOMPARE(s->ilkBakis, 7000);   // ilkBakis yoksa sonBakis
        QCOMPARE(s->tdvId, u"x"_s);
        QCOMPARE(s->kubbealtiId, QString());
        QCOMPARE(s->anahtar(), u"x|"_s);
    }

    // --- sozcuk_bakis ---

    void uzak_bakis_silmesi_satiri_goturur()
    {
        sozcuk();
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi()), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(!canli(sozluk_ns::BAKIS, u"b1"_s));
        QVERIFY(sozcukOku(u"x|k"_s));
        // Yerelde olmayan bakışın silmesi de uygulanmış sayılır.
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"yok"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    void bakis_sozcugu_yoksa_beklet_varsa_ekle()
    {
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi()), SozlukSonucu::Beklet);
        auto k = depo->kayit(sozluk_ns::BAKIS, u"b1"_s);
        QVERIFY(k);   // ham yazıldı, görünmez
        QVERIFY(!alanlar->ebeveyniCanli(*k));
        QVERIFY(!alanlar->dokulur(*k));

        sozcuk();
        k = depo->kayit(sozluk_ns::BAKIS, u"b1"_s);
        QVERIFY(alanlar->ebeveyniCanli(*k));
        const auto b = Bakis::belgeden(k->key, *k->doc, Hlc::ms(k->hlc));
        QVERIFY(b);
        QCOMPARE(b->anahtar, u"b1"_s);
        QCOMPARE(b->sozcuk, u"x|k"_s);
        QCOMPARE(b->kitapId, u"herkul:pirlanta:a"_s);
        QCOMPARE(b->bolum, 3);
        QCOMPARE(b->konum, 42);
        QCOMPARE(b->locatorJson, std::nullopt);
        QCOMPARE(b->cevreMetin, u"çevre metin"_s);
        QCOMPARE(b->tarih, 700);
        QCOMPARE(b->katliYazilis, u"x"_s);
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    void ayni_bakis_iki_kez_gelince_tek_satir()
    {
        sozcuk();
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi()), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi()), SozlukSonucu::Yoksay);
        QCOMPARE(depo->kayitlar(sozluk_ns::BAKIS).size(), 1);
        // Bakış değişmez: farklı içerikle gelse de ilki kalır.
        QJsonObject degisik = bakisBelgesi();
        degisik.insert(u"konum"_s, 99);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, degisik), SozlukSonucu::Yoksay);
        QCOMPARE(depo->kayit(sozluk_ns::BAKIS, u"b1"_s)->doc->value(u"konum"_s).toInt(), 42);
    }

    // --- sozcuk_notu ---

    void kelime_notu_anahtarla_baglanir()
    {
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|"_s, u"a"_s)), SozlukSonucu::Beklet);
        QVERIFY(!alanlar->ebeveyniCanli(*depo->kayit(sozluk_ns::NOT, u"n1"_s)));
        sozcuk(u"x"_s, QString());
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|"_s, u"a"_s)), SozlukSonucu::Uygulandi);
        auto k = depo->kayit(sozluk_ns::NOT, u"n1"_s);
        QVERIFY(alanlar->ebeveyniCanli(*k));
        auto n = SozcukNotu::belgeden(k->key, *k->doc, Hlc::ms(k->hlc));
        QCOMPARE(n->metin, u"a"_s);
        QCOMPARE(n->anahtar, u"n1"_s);
        QCOMPARE(n->sozcuk, u"x|"_s);

        // LWW: güncelleme aynı kayda yazılır; yerel bekliyorsa dokunulmaz; silme kaydı götürür.
        QJsonObject yeni = notBelgesi(u"x|"_s, u"b"_s);
        yeni.insert(u"olusturma"_s, 1);
        yeni.insert(u"guncelleme"_s, 2);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, yeni), SozlukSonucu::Uygulandi);
        k = depo->kayit(sozluk_ns::NOT, u"n1"_s);
        n = SozcukNotu::belgeden(k->key, *k->doc, Hlc::ms(k->hlc));
        QCOMPARE(n->metin, u"b"_s);
        QCOMPARE(n->guncelleme, 2);
        QJsonObject c = yeni;
        c.insert(u"metin"_s, u"c"_s);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, c, true), SozlukSonucu::Yoksay);
        QCOMPARE(depo->kayit(sozluk_ns::NOT, u"n1"_s)->doc->value(u"metin"_s).toString(), u"b"_s);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(!canli(sozluk_ns::NOT, u"n1"_s));
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    void not_olusturma_eksikse_oncekinden()
    {
        // Android: olusturma = doc.optLong("olusturma", onceki?.olusturma ?: damga).
        sozcuk(u"x"_s, QString());
        QJsonObject ilk = notBelgesi(u"x|"_s, u"a"_s);
        ilk.insert(u"olusturma"_s, 11);
        ilk.insert(u"guncelleme"_s, 12);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, ilk), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|"_s, u"b"_s), false, 9000), SozlukSonucu::Uygulandi);
        const auto k = depo->kayit(sozluk_ns::NOT, u"n1"_s);
        const auto n = SozcukNotu::belgeden(k->key, *k->doc, Hlc::ms(k->hlc));
        QCOMPARE(n->metin, u"b"_s);
        QCOMPARE(n->olusturma, 11);
        QCOMPARE(n->guncelleme, 9000);
        // Önceki yoksa kaydın damgası.
        QCOMPARE(uygula(sozluk_ns::NOT, u"n2"_s, notBelgesi(u"x|"_s, u"c"_s), false, 8000), SozlukSonucu::Uygulandi);
        const auto k2 = depo->kayit(sozluk_ns::NOT, u"n2"_s);
        QCOMPARE(SozcukNotu::belgeden(k2->key, *k2->doc, Hlc::ms(k2->hlc))->olusturma, 8000);
    }

    // --- madde_acilis ---

    void madde_acilis_toplami_bes()
    {
        yerel(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"x"_s, KURULUM), acilisBelgesi(2, 200));
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"tdv:x:B"_s, acilisBelgesi(3, 150)), SozlukSonucu::Uygulandi);
        QCOMPARE(alanlar->acilisToplami(u"tdv"_s, u"x"_s), 5);
        // Öbür cihazın sayacı yalnız büyür (G-sayaç): eski değer gelirse düşmez.
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"tdv:x:B"_s, acilisBelgesi(1, 120)), SozlukSonucu::Uygulandi);
        QCOMPARE(alanlar->acilisToplami(u"tdv"_s, u"x"_s), 5);
        const auto b = depo->kayit(sozluk_ns::ACILIS, u"tdv:x:B"_s);
        QCOMPARE(Acilis::belgeden(*b->doc, 0).son, 150);
        // Silme yok sayılır.
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"tdv:x:B"_s, std::nullopt), SozlukSonucu::Yoksay);
        QCOMPARE(alanlar->acilisToplami(u"tdv"_s, u"x"_s), 5);
        QCOMPARE(alanlar->acilisToplami(u"tdv"_s, u"y"_s), 0);
        QCOMPARE(alanlar->acilisToplami(u"kubbealti"_s, u"x"_s), 0);
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    void kendi_cihaz_payi_max_alinir()
    {
        const QString kendi = acilisAnahtariKur(u"tdv"_s, u"x"_s, KURULUM);
        QCOMPARE(kendi, u"tdv:x:"_s + KURULUM);
        // Yeniden kurulum: sunucudaki kendi payı yerelden büyük → yerel pay ona çıkar, gönderilecek bir şey yok.
        QCOMPARE(uygula(sozluk_ns::ACILIS, kendi, acilisBelgesi(4, 900)), SozlukSonucu::Uygulandi);
        QCOMPARE(alanlar->acilisToplami(u"tdv"_s, u"x"_s), 4);
        QCOMPARE(Acilis::belgeden(*depo->kayit(sozluk_ns::ACILIS, kendi)->doc, 0).sayi, 4);
        QCOMPARE(depo->gidenSayisi(), 0);

        // Yerel pay büyükse kalır ve yeniden gönderilir.
        yerel(sozluk_ns::ACILIS, kendi, acilisBelgesi(6, 1100));
        QCOMPARE(uygula(sozluk_ns::ACILIS, kendi, acilisBelgesi(4, 900)), SozlukSonucu::GeriGonder);
        QCOMPARE(alanlar->acilisToplami(u"tdv"_s, u"x"_s), 6);
        const Acilis a = Acilis::belgeden(*depo->kayit(sozluk_ns::ACILIS, kendi)->doc, 0);
        QCOMPARE(a.sayi, 6);
        QCOMPARE(a.son, 1100);
    }

    void kendi_cihaz_payinda_yalniz_son_buyukse_geri_gonder()
    {
        const QString kendi = acilisAnahtariKur(u"tdv"_s, u"x"_s, KURULUM);
        yerel(sozluk_ns::ACILIS, kendi, acilisBelgesi(1, 2000));
        QCOMPARE(uygula(sozluk_ns::ACILIS, kendi, acilisBelgesi(1, 1000)), SozlukSonucu::GeriGonder);
        const Acilis a = Acilis::belgeden(*depo->kayit(sozluk_ns::ACILIS, kendi)->doc, 0);
        QCOMPARE(a.sayi, 1);
        QCOMPARE(a.son, 2000);
    }

    void madde_kimligi_iki_nokta_icerebilir()
    {
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"kubbealti:a:b:B"_s, acilisBelgesi(2, 1)), SozlukSonucu::Uygulandi);
        QCOMPARE(alanlar->acilisToplami(u"kubbealti"_s, u"a:b"_s), 2);
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"bozuk"_s, QJsonObject{{u"sayi"_s, 2}}), SozlukSonucu::Yoksay);
        QVERIFY(!depo->kayit(sozluk_ns::ACILIS, u"bozuk"_s));

        const auto a = acilisAnahtari(u"kubbealti:a:b:B"_s);
        QVERIFY(a);
        QCOMPARE(a->site, u"kubbealti"_s);
        QCOMPARE(a->maddeId, u"a:b"_s);
        QCOMPARE(a->cihaz, u"B"_s);
        QCOMPARE(acilisAnahtariKur(a->site, a->maddeId, a->cihaz), u"kubbealti:a:b:B"_s);
        for (const QString& bozuk : {u"bozuk"_s, u"a:b"_s, u":x:B"_s, u"a::B"_s, u"a:x:"_s, QString()})
            QVERIFY2(!acilisAnahtari(bozuk), qPrintable(bozuk));
    }

    // --- tdv_gizli ---

    void gizliligi_kaldirmak_silme_gonderir()
    {
        yerel(sozluk_ns::GIZLI, u"x"_s, gizliBelgesi(100));
        depo->yerelSil(sozluk_ns::GIZLI, u"x"_s, Hlc::bicim(2000, 0, KURULUM));
        QCOMPARE(gidenAnahtarlar(), QStringList{u"tdv_gizli/x silindi"_s});

        depo->gidenTemizle();
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"y"_s, gizliBelgesi(300)), SozlukSonucu::Uygulandi);
        QCOMPARE(canli(sozluk_ns::GIZLI, u"y"_s)->doc->value(u"tarih"_s).toInteger(), 300);
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"y"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(!canli(sozluk_ns::GIZLI, u"y"_s));
        QCOMPARE(gidenAnahtarlar(), QStringList());

        // LWW: yerel bekliyorsa uzak silme uygulanmaz.
        yerel(sozluk_ns::GIZLI, u"z"_s, gizliBelgesi(100));
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"z"_s, std::nullopt, true), SozlukSonucu::Yoksay);
        QVERIFY(canli(sozluk_ns::GIZLI, u"z"_s));
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"z"_s, gizliBelgesi(400), true), SozlukSonucu::Yoksay);
        QCOMPARE(canli(sozluk_ns::GIZLI, u"z"_s)->doc->value(u"tarih"_s).toInteger(), 100);
    }

    // --- kelime_rengi (kelimenin rengi; tasarım 2026-12-24 R5) ---

    void renk_kaydi_gidis_donus()
    {
        // Telefonun yazdığı kayıt: anahtar katlı yazılış. O yazılışa burada hiç bakılmamışken de saklanır.
        const auto belge = [](bool kapali, qint64 tarih) {
            return QJsonObject{{u"kapali"_s, kapali}, {u"tarih"_s, tarih}, {u"kok"_s, u"kesimi"_s}};
        };
        const QString ns = u"kelime_rengi"_s;
        QCOMPARE(uygula(ns, u"kesim"_s, belge(true, 300)), SozlukSonucu::Uygulandi);
        QCOMPARE(*canli(ns, u"kesim"_s)->doc, belge(true, 300));
        QCOMPARE(uygula(ns, u"kesim"_s, belge(false, 400)), SozlukSonucu::Uygulandi);
        QCOMPARE(*canli(ns, u"kesim"_s)->doc, belge(false, 400));
        QCOMPARE(gidenAnahtarlar(), QStringList());
        QVERIFY(alanlar->dokulur(*depo->kayit(ns, u"kesim"_s)));

        // LWW: yerel bekliyorsa uzak kayıt yok sayılır.
        yerel(ns, u"ilmi"_s, belge(true, 100));
        QCOMPARE(uygula(ns, u"ilmi"_s, belge(false, 400), true), SozlukSonucu::Yoksay);
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, belge(true, 100));

        // Eksik tarih uzak damgadan; bilinmeyen alan kalır.
        QCOMPARE(uygula(ns, u"lisan ı"_s, QJsonObject{{u"kapali"_s, true}, {u"gelecek"_s, 1}}, false, 800), SozlukSonucu::Uygulandi);
        QCOMPARE(*canli(ns, u"lisan ı"_s)->doc, (QJsonObject{{u"kapali"_s, true}, {u"gelecek"_s, 1}, {u"tarih"_s, 800}}));
    }

    // Kelime kartı: belge geldiği gibi yazılır (damgadan tarih eklenmez), LWW, sözcükten bağımsız saklanır.
    void tekrar_kaydi_gidis_donus()
    {
        const QString ns = u"kelime_tekrar"_s;
        const auto belge = [](int basamak, bool kapali) {
            return QJsonObject{{u"basamak"_s, basamak}, {u"vade"_s, 900}, {u"ilk"_s, 100}, {u"son"_s, 300}, {u"sayi"_s, 2}, {u"kapali"_s, kapali}};
        };
        QCOMPARE(uygula(ns, u"x|k"_s, belge(2, false)), SozlukSonucu::Uygulandi);   // sözcük burada henüz yok
        QCOMPARE(*canli(ns, u"x|k"_s)->doc, belge(2, false));
        QJsonObject gelecekli = belge(3, true);
        gelecekli.insert(u"gelecek"_s, 1);
        QCOMPARE(uygula(ns, u"x|k"_s, gelecekli, false, 800), SozlukSonucu::Uygulandi);
        QCOMPARE(*canli(ns, u"x|k"_s)->doc, gelecekli);
        QCOMPARE(gidenAnahtarlar(), QStringList());
        QVERIFY(alanlar->dokulur(*depo->kayit(ns, u"x|k"_s)));

        // LWW: yerel bekliyorsa uzak kayıt yok sayılır.
        yerel(ns, u"y|"_s, belge(1, false));
        QCOMPARE(uygula(ns, u"y|"_s, belge(5, true), true), SozlukSonucu::Yoksay);
        QCOMPARE(*canli(ns, u"y|"_s)->doc, belge(1, false));

        // Sözcük silinirse kart kaydı durur.
        sozcuk();
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(canli(ns, u"x|k"_s));
    }

    // Okunan günler küme birleşimidir; uzaktakinden farklıysa geri gönderilir.
    void solma_gunleri_birlesir()
    {
        const QString ns = u"kelime_solma"_s;
        const auto belge = [](const QJsonArray& gunler) { return QJsonObject{{u"gunler"_s, gunler}}; };
        QCOMPARE(uygula(ns, u"kesim"_s, belge({20815, 20813, 20815})), SozlukSonucu::Uygulandi);   // yerelde yok
        QCOMPARE(*canli(ns, u"kesim"_s)->doc, belge({20813, 20815}));
        QCOMPARE(gidenAnahtarlar(), QStringList());
        QVERIFY(alanlar->dokulur(*depo->kayit(ns, u"kesim"_s)));

        // Uzakta olmayan yerel gün: birleşik geri gönderilir. Bekleyip beklememesi fark etmez.
        QCOMPARE(uygula(ns, u"kesim"_s, belge({20816}), false, 800), SozlukSonucu::GeriGonder);
        QCOMPARE(*canli(ns, u"kesim"_s)->doc, belge({20813, 20815, 20816}));
        yerel(ns, u"ilmi"_s, belge({5, 9}));
        QCOMPARE(uygula(ns, u"ilmi"_s, belge({7}), true), SozlukSonucu::GeriGonder);
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, belge({5, 7, 9}));
        // Uzak kapsıyorsa geri gönderilmez.
        QCOMPARE(uygula(ns, u"ilmi"_s, belge({5, 7, 9, 10}), true), SozlukSonucu::Uygulandi);
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, belge({5, 7, 9, 10}));

        // Bilinmeyen alan uzaktakinden kalır; bozuk belge yereli bozmaz.
        QJsonObject gelecekli = belge({5, 11});
        gelecekli.insert(u"gelecek"_s, 1);
        QCOMPARE(uygula(ns, u"ilmi"_s, gelecekli), SozlukSonucu::GeriGonder);
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, (QJsonObject{{u"gunler"_s, QJsonArray{5, 7, 9, 10, 11}}, {u"gelecek"_s, 1}}));
        QCOMPARE(uygula(ns, u"ilmi"_s, QJsonObject{{u"gunler"_s, 5}}), SozlukSonucu::Yoksay);
        QCOMPARE(uygula(ns, u"yeni"_s, QJsonObject{}), SozlukSonucu::Yoksay);
        QVERIFY(!depo->kayit(ns, u"yeni"_s));
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, (QJsonObject{{u"gunler"_s, QJsonArray{5, 7, 9, 10, 11}}, {u"gelecek"_s, 1}}));
    }

    // Silme son yazan kazanır: bekleyen yerel yazım silmeden yenidir, değilse kayıt silinir.
    void solma_silme()
    {
        const QString ns = u"kelime_solma"_s;
        const QJsonObject b{{u"gunler"_s, QJsonArray{5}}};
        yerel(ns, u"ilmi"_s, b);
        QCOMPARE(uygula(ns, u"ilmi"_s, std::nullopt, true), SozlukSonucu::Yoksay);
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, b);
        QCOMPARE(uygula(ns, u"ilmi"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(!canli(ns, u"ilmi"_s));
        // Silinmiş kayda gelen belge yeniden doğurur; yerel silme bekliyorsa doğurmaz.
        QCOMPARE(uygula(ns, u"ilmi"_s, b, true), SozlukSonucu::Yoksay);
        QVERIFY(!canli(ns, u"ilmi"_s));
        QCOMPARE(uygula(ns, u"ilmi"_s, b), SozlukSonucu::Uygulandi);
        QCOMPARE(*canli(ns, u"ilmi"_s)->doc, b);
        // Sözcüğe bağlı değildir.
        sozcuk();
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(canli(ns, u"ilmi"_s));
    }

    void renk_kaydi_sozcuge_bagli_degil()
    {
        sozcuk();
        QCOMPARE(uygula(sozluk_ns::RENK, u"x"_s, QJsonObject{{u"kapali"_s, true}}), SozlukSonucu::Uygulandi);
        QVERIFY(canli(sozluk_ns::SOZCUK, u"x|k"_s));
        // Sözcük silinirse kayıt kalır; yeniden bakılınca renk kendiliğinden dönmez.
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QVERIFY(canli(sozluk_ns::RENK, u"x"_s));
    }

    // --- sözleşme ---

    void belge_alanlari_sozlesmeyle_ayni()
    {
        const QJsonObject s = sozlesme();
        auto ornek = [&](const QString& ns) {
            const QJsonObject o = s.value(ns).toObject();
            QSet<QString> kume;
            for (const QJsonValue& a : o.value(u"alanlar"_s).toArray())
                kume.insert(a.toString());
            return std::tuple{o.value(u"anahtar"_s).toString(), kume, o.value(u"belge"_s).toObject()};
        };

        {
            const auto [anahtar, alanKumesi, belge] = ornek(sozluk_ns::SOZCUK);
            QCOMPARE(anahtarlar(belge), alanKumesi);
            const auto cift = sozcukCifti(anahtar);
            QVERIFY(cift);
            const Sozcuk sz = Sozcuk::belgeden(cift->first, cift->second, belge, 1);
            QCOMPARE(sz.anahtar(), anahtar);
            QCOMPARE(anahtarlar(sz.belge()), alanKumesi);
            QCOMPARE(sz.belge(), belge);
        }
        {
            const auto [anahtar, alanKumesi, belge] = ornek(sozluk_ns::BAKIS);
            QCOMPARE(anahtarlar(belge), alanKumesi);
            const auto b = Bakis::belgeden(anahtar, belge, 1);
            QVERIFY(b);
            QCOMPARE(b->anahtar, anahtar);
            QCOMPARE(anahtarlar(b->belge()), alanKumesi);
            QCOMPARE(b->belge(), belge);
        }
        {
            const auto [anahtar, alanKumesi, belge] = ornek(sozluk_ns::NOT);
            QCOMPARE(anahtarlar(belge), alanKumesi);
            const auto n = SozcukNotu::belgeden(anahtar, belge, 1);
            QVERIFY(n);
            QCOMPARE(anahtarlar(n->belge()), alanKumesi);
            QCOMPARE(n->belge(), belge);
        }
        {
            const auto [anahtar, alanKumesi, belge] = ornek(sozluk_ns::ACILIS);
            QCOMPARE(anahtarlar(belge), alanKumesi);
            const auto a = acilisAnahtari(anahtar);
            QVERIFY(a);
            QCOMPARE(a->site, u"tdv"_s);
            QCOMPARE(a->maddeId, u"x"_s);
            QCOMPARE(a->cihaz.size(), 32);
            QCOMPARE(Acilis::belgeden(belge, 1).belge(), belge);
        }
        {
            const auto [anahtar, alanKumesi, belge] = ornek(sozluk_ns::GIZLI);
            QCOMPARE(anahtarlar(belge), alanKumesi);
            QCOMPARE(gizliBelgesi(belge.value(u"tarih"_s).toInteger()), belge);
        }
    }

    void oncelikler_ve_ad_alanlari()
    {
        QCOMPARE(sozluk_ns::SOZCUK, u"sozcuk"_s);
        QCOMPARE(sozluk_ns::BAKIS, u"sozcuk_bakis"_s);
        QCOMPARE(sozluk_ns::NOT, u"sozcuk_notu"_s);
        QCOMPARE(sozluk_ns::ACILIS, u"madde_acilis"_s);
        QCOMPARE(sozluk_ns::GIZLI, u"tdv_gizli"_s);
        QCOMPARE(sozluk_ns::RENK, u"kelime_rengi"_s);
        QCOMPARE(sozlukOnceligi(u"kelime_rengi"_s), 0);
        QCOMPARE(sozluk_ns::TEKRAR, u"kelime_tekrar"_s);
        QCOMPARE(sozlukOnceligi(u"kelime_tekrar"_s), 0);
        QCOMPARE(sozluk_ns::SOLMA, u"kelime_solma"_s);
        QVERIFY(sozlukAdAlani(u"kelime_solma"_s));
        QCOMPARE(sozlukOnceligi(u"kelime_solma"_s), 0);
        QCOMPARE(sozlukOnceligi(u"madde_acilis"_s), 0);
        QCOMPARE(sozlukOnceligi(u"tdv_gizli"_s), 0);
        QCOMPARE(sozlukOnceligi(u"sozcuk"_s), 1);
        QCOMPARE(sozlukOnceligi(u"sozcuk_bakis"_s), 2);
        QCOMPARE(sozlukOnceligi(u"sozcuk_notu"_s), 2);
        QCOMPARE(sozlukOnceligi(u"kitap"_s), 0);
        for (const QString& ns : {u"sozcuk"_s, u"sozcuk_bakis"_s, u"sozcuk_notu"_s, u"madde_acilis"_s, u"tdv_gizli"_s,
                                  u"kelime_rengi"_s, u"kelime_tekrar"_s})
            QVERIFY(sozlukAdAlani(ns));
        for (const QString& ns : {u"kitap"_s, u"not"_s, u"sozcukler"_s, QString()})
            QVERIFY(!sozlukAdAlani(ns));
        QCOMPARE(TUR_DOGRUDAN, u"dogrudan"_s);
        QCOMPARE(TUR_ILGILI, u"ilgili"_s);
    }

    void dokum_suzgeci()
    {
        sozcuk();
        yerel(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"x"_s, KURULUM), acilisBelgesi(1, 400));
        yerel(sozluk_ns::GIZLI, u"x"_s, gizliBelgesi(600));
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"tdv:y:B"_s, acilisBelgesi(1, 1)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi()), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"yetim"_s, bakisBelgesi(u"yok|"_s)), SozlukSonucu::Beklet);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|k"_s, u"m"_s)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::NOT, u"yetim-not"_s, notBelgesi(u"yok|"_s, u"m"_s)), SozlukSonucu::Beklet);
        depo->yerelYaz(u"kitap"_s, u"herkul:risale:sozler"_s, QJsonObject{{u"isFavorite"_s, false}},
                       Hlc::bicim(1000, 99, KURULUM));
        yerel(sozluk_ns::GIZLI, u"silinen"_s, gizliBelgesi(1));
        depo->yerelSil(sozluk_ns::GIZLI, u"silinen"_s, Hlc::bicim(2000, 0, KURULUM));

        QStringList dokulen;
        for (const Kayit& k : depo->butunKayitlar())
            if (alanlar->dokulur(k))
                dokulen << k.ns + u'/' + k.key;
        dokulen.sort();
        QCOMPARE(dokulen, (QStringList{u"kitap/herkul:risale:sozler"_s, u"madde_acilis/tdv:x:"_s + KURULUM,
                                       u"sozcuk/x|k"_s, u"sozcuk_bakis/b1"_s, u"sozcuk_notu/n1"_s, u"tdv_gizli/x"_s}));
    }

    void bilinmeyen_alanlar_korunur()
    {
        sozcuk(u"x"_s, u"k"_s, 100, 500);
        QJsonObject uzak = sozcukBelgesi(50, 400);
        uzak.insert(u"gelecek"_s, 1);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, uzak), SozlukSonucu::GeriGonder);
        QJsonObject doc = *depo->kayit(sozluk_ns::SOZCUK, u"x|k"_s)->doc;
        QCOMPARE(doc.value(u"gelecek"_s).toInt(), 1);
        QCOMPARE(doc.value(u"ilkBakis"_s).toInteger(), 50);
        QCOMPARE(doc.value(u"sonBakis"_s).toInteger(), 500);
        // Yerel bekliyorken de (LWW alanları yerelden) uzaktaki bilinmeyen alan kalır.
        uzak.insert(u"gelecek"_s, 2);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, uzak, true), SozlukSonucu::GeriGonder);
        doc = *depo->kayit(sozluk_ns::SOZCUK, u"x|k"_s)->doc;
        QCOMPARE(doc.value(u"gelecek"_s).toInt(), 2);
        // Uzak kazanınca belge olduğu gibi yazılır.
        uzak = sozcukBelgesi(50, 900);
        uzak.insert(u"gelecek"_s, 3);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, uzak), SozlukSonucu::Uygulandi);
        QCOMPARE(*depo->kayit(sozluk_ns::SOZCUK, u"x|k"_s)->doc, uzak);
        // Bakış ve gizli belgeleri de olduğu gibi saklanır.
        QJsonObject bakis = bakisBelgesi();
        bakis.insert(u"gelecek"_s, 4);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakis), SozlukSonucu::Uygulandi);
        QCOMPARE(*depo->kayit(sozluk_ns::BAKIS, u"b1"_s)->doc, bakis);
        // Sozcuk::belge(taban) tabandaki bilinmeyen alanları korur, 9 alanı yazar.
        const Sozcuk s = *sozcukOku(u"x|k"_s);
        const QJsonObject yeniden = s.belge(QJsonObject{{u"gelecek"_s, 5}, {u"gorunen"_s, u"eski"_s}});
        QCOMPARE(yeniden.value(u"gelecek"_s).toInt(), 5);
        QCOMPARE(yeniden.value(u"gorunen"_s).toString(), u"X"_s);
        QCOMPARE(yeniden.size(), 10);
    }

    void varsayilanlar_uzak_hlcden()
    {
        // Yerel kayıt (canlı ya da mezar taşı) uzaktan yeni HLC taşırken, alanları eksik uzak belge saklanırsa
        // birlesikYaz HLC'yi max(yerel, uzak) yapar; HLC'den varsayılanlanan alanlar uzak kaydın damgasından
        // okunmalı (normalleştirilmiş belge saklanır), yerel HLC'ye kaymamalı.
        const QString yeniHlc = Hlc::bicim(9000, 0, KURULUM);
        auto onceden = [&](const QString& ns, const QString& key, const QJsonObject& doc, bool sil = false) {
            QVERIFY(depo->islem([&] {
                depo->birlesikYaz(ns, key, doc, yeniHlc, 1);
                if (sil)
                    depo->kademeliSil(ns, key);
            }));
        };
        auto eksik = [](QJsonObject o, const QStringList& alanlar) {
            for (const QString& a : alanlar)
                o.remove(a);
            return o;
        };

        // sozcuk, birleşik == uzak dalı: sonBakis/ilkBakis uzak damgadan (300).
        onceden(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(300, 300));
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, eksik(sozcukBelgesi(0, 0), {u"ilkBakis"_s, u"sonBakis"_s}), false, 300),
                 SozlukSonucu::Uygulandi);
        QCOMPARE(depo->kayit(sozluk_ns::SOZCUK, u"x|k"_s)->hlc, yeniHlc);
        QCOMPARE(sozcukOku(u"x|k"_s)->sonBakis, 300);
        QCOMPARE(sozcukOku(u"x|k"_s)->ilkBakis, 300);

        // sozcuk, yerel mezar taşı üstüne yeni ekleme.
        onceden(sozluk_ns::SOZCUK, u"y|"_s, sozcukBelgesi(1, 1), true);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"y|"_s, eksik(sozcukBelgesi(0, 0), {u"ilkBakis"_s, u"sonBakis"_s}), false, 400),
                 SozlukSonucu::Uygulandi);
        QCOMPARE(sozcukOku(u"y|"_s)->sonBakis, 400);
        QCOMPARE(sozcukOku(u"y|"_s)->ilkBakis, 400);

        // sozcuk_bakis, yerel mezar taşı üstüne: tarih uzak damgadan.
        onceden(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi(), true);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, eksik(bakisBelgesi(), {u"tarih"_s}), false, 500), SozlukSonucu::Uygulandi);
        {
            const auto k = depo->kayit(sozluk_ns::BAKIS, u"b1"_s);
            QCOMPARE(Bakis::belgeden(k->key, *k->doc, Hlc::ms(k->hlc))->tarih, 500);
        }

        // sozcuk_notu (bekleyen yok): guncelleme uzak damgadan, olusturma önceki kayıttan.
        QJsonObject eskiNot = notBelgesi(u"x|k"_s, u"eski"_s);
        eskiNot.insert(u"olusturma"_s, 100);
        eskiNot.insert(u"guncelleme"_s, 200);
        onceden(sozluk_ns::NOT, u"n1"_s, eskiNot);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|k"_s, u"yeni"_s), false, 600), SozlukSonucu::Uygulandi);
        {
            const auto k = depo->kayit(sozluk_ns::NOT, u"n1"_s);
            const auto n = SozcukNotu::belgeden(k->key, *k->doc, Hlc::ms(k->hlc));
            QCOMPARE(n->metin, u"yeni"_s);
            QCOMPARE(n->olusturma, 100);
            QCOMPARE(n->guncelleme, 600);
        }

        // madde_acilis (öbür cihaz), birleşik == uzak dalı: son uzak damgadan.
        onceden(sozluk_ns::ACILIS, u"tdv:x:B"_s, acilisBelgesi(1, 300));
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"tdv:x:B"_s, QJsonObject{{u"sayi"_s, 2}}, false, 700), SozlukSonucu::Uygulandi);
        {
            const auto k = depo->kayit(sozluk_ns::ACILIS, u"tdv:x:B"_s);
            const Acilis a = Acilis::belgeden(*k->doc, Hlc::ms(k->hlc));
            QCOMPARE(a.sayi, 2);
            QCOMPARE(a.son, 700);
        }

        // tdv_gizli, yerel mezar taşı üstüne: tarih uzak damgadan.
        onceden(sozluk_ns::GIZLI, u"g"_s, gizliBelgesi(1), true);
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"g"_s, QJsonObject{}, false, 800), SozlukSonucu::Uygulandi);
        QCOMPARE(canli(sozluk_ns::GIZLI, u"g"_s)->doc->value(u"tarih"_s).toInteger(), 800);
    }

    void uygulama_giden_yazmaz()
    {
        sozcuk(u"x"_s, u"k"_s, 100, 500);
        yerel(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"x"_s, KURULUM), acilisBelgesi(6, 1100));
        yerel(sozluk_ns::GIZLI, u"g"_s, gizliBelgesi(1));
        QCOMPARE(depo->gidenSayisi(), 0);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, sozcukBelgesi(50, 400)), SozlukSonucu::GeriGonder);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"y|"_s, sozcukBelgesi(1, 2)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, bakisBelgesi()), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b2"_s, bakisBelgesi(u"z|"_s)), SozlukSonucu::Beklet);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, notBelgesi(u"x|k"_s, u"a"_s)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n2"_s, notBelgesi(u"z|"_s, u"a"_s)), SozlukSonucu::Beklet);
        QCOMPARE(uygula(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"x"_s, KURULUM), acilisBelgesi(4, 900)),
                 SozlukSonucu::GeriGonder);
        QCOMPARE(uygula(sozluk_ns::ACILIS, u"tdv:x:B"_s, acilisBelgesi(3, 1)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"g"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::GIZLI, u"h"_s, gizliBelgesi(5)), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::BAKIS, u"b1"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::NOT, u"n1"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(sozluk_ns::SOZCUK, u"x|k"_s, std::nullopt), SozlukSonucu::Uygulandi);
        QCOMPARE(uygula(u"kitap"_s, u"k"_s, QJsonObject{}), SozlukSonucu::Yoksay);   // sözlük dışı ad alanı
        QCOMPARE(depo->gidenSayisi(), 0);
    }

    // --- yerel bakışın sözcük güncellemesi ---

    void sozcuk_guncelle_doldurma_kurali()
    {
        auto sonucYap = [](const QString& baslik, const QString& tanim, TdvTur tur) {
            BakSonucu r;
            r.kelime = u"ihlâs"_s;
            r.tdv = TdvOzet{u"ihlas"_s, baslik, tanim, QString(), QString(), true, tur};
            return r;
        };
        Sozcuk eski;
        eski.gorunen = u"İHLÂS"_s;
        eski.katliAnahtar = katliAnahtar(eski.gorunen);
        eski.tdvId = u"ihlas"_s;
        eski.tdvBaslik = u"İHLÂS"_s;
        eski.tdvTanim = u"Dinde samimiyet."_s;
        eski.tdvTur = QString();
        eski.favori = true;
        eski.favoriTarih = 77;
        eski.ilkBakis = 100;
        eski.sonBakis = 200;

        // Boş başlık/tanım doluyu ezmez; "" tür "ilgili" olur.
        auto s = sozcukGuncelle(eski, sonucYap(QString(), QString(), TdvTur::Ilgili), 900);
        QVERIFY(s);
        QCOMPARE(s->tdvBaslik, u"İHLÂS"_s);
        QCOMPARE(s->tdvTanim, u"Dinde samimiyet."_s);
        QCOMPARE(s->tdvTur, TUR_ILGILI);
        QCOMPARE(s->sonBakis, 900);
        QCOMPARE(s->ilkBakis, 100);
        QCOMPARE(s->gorunen, u"İHLÂS"_s);
        QCOMPARE(s->favori, true);
        QCOMPARE(s->favoriTarih, std::optional<qint64>(77));

        // "dogrudan" yazılır; sonra "ilgili" ile düşmez. Dolu başlık/tanım günceller.
        s = sozcukGuncelle(s, sonucYap(u"İHLAS"_s, u"Yeni tanım"_s, TdvTur::Dogrudan), 1000);
        QCOMPARE(s->tdvTur, TUR_DOGRUDAN);
        QCOMPARE(s->tdvBaslik, u"İHLAS"_s);
        QCOMPARE(s->tdvTanim, u"Yeni tanım"_s);
        s = sozcukGuncelle(s, sonucYap(QString(), QString(), TdvTur::Ilgili), 1100);
        QCOMPARE(s->tdvTur, TUR_DOGRUDAN);
        QCOMPARE(s->sonBakis, 1100);
        QCOMPARE(s->tdvBaslik, u"İHLAS"_s);
    }

    void sozcuk_guncelle_yeni_sozcuk()
    {
        // gorunen = Kubbealtı başlığı ?: TDV başlığı ?: kelime (boş/boşluk olmayan ilk).
        BakSonucu r;
        r.kelime = u"ihlâsın"_s;
        r.tdv = TdvOzet{u"ihlas"_s, u"İHLÂS"_s, u"tanım"_s, QString(), QString(), true, TdvTur::Dogrudan};
        KubbealtiOzet kub;
        kub.id = u"694355"_s;
        kub.baslik = u"ihlâs"_s;
        r.kubbealti = kub;
        auto s = sozcukGuncelle(std::nullopt, r, 500);
        QVERIFY(s);
        QCOMPARE(s->gorunen, u"ihlâs"_s);
        QCOMPARE(s->katliAnahtar, katliAnahtar(u"ihlâs"_s));
        QCOMPARE(s->tdvId, u"ihlas"_s);
        QCOMPARE(s->kubbealtiId, u"694355"_s);
        QCOMPARE(s->anahtar(), u"ihlas|694355"_s);
        QCOMPARE(s->tdvBaslik, u"İHLÂS"_s);
        QCOMPARE(s->tdvTanim, u"tanım"_s);
        QCOMPARE(s->tdvTur, TUR_DOGRUDAN);
        QCOMPARE(s->ilkBakis, 500);
        QCOMPARE(s->sonBakis, 500);
        QCOMPARE(s->favori, false);
        QCOMPARE(s->favoriTarih, std::nullopt);

        r.kubbealti->baslik = u"  "_s;
        QCOMPARE(sozcukGuncelle(std::nullopt, r, 500)->gorunen, u"İHLÂS"_s);
        r.tdv->baslik = QString();
        QCOMPARE(sozcukGuncelle(std::nullopt, r, 500)->gorunen, u"ihlâsın"_s);

        // Yalnız Kubbealtı: TDV alanları boş, tür "".
        BakSonucu yalnizKub;
        yalnizKub.kelime = u"kesim"_s;
        yalnizKub.kubbealti = kub;
        s = sozcukGuncelle(std::nullopt, yalnizKub, 1);
        QCOMPARE(s->anahtar(), u"|694355"_s);
        QCOMPARE(s->tdvTur, QString());

        // İki sözlük de yoksa kaydedilmez.
        BakSonucu bos;
        bos.kelime = u"yok"_s;
        QVERIFY(!sozcukGuncelle(std::nullopt, bos, 1));
        QVERIFY(!sozcukGuncelle(s, bos, 1));
    }
};

QTEST_GUILESS_MAIN(SozlukAdAlanlariSinamasi)
#include "tst_sozluk_ad_alanlari.moc"
