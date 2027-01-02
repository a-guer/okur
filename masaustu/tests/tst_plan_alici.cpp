// Okuma araçları Task 9: plan dosyası (ReadingPlanImporter aktarımı), plan alıcı (ForestSyncEngine.applyAssignedPlans +
// ForestServerClient.plan aktarımı) ve veri iş parçacığının plan zamanlaması / plan verisi. Kutular
// tests/veri/muhur/plan-alici.json'dan (araclar/muhur-fikstur.py --senaryo plan-alici; sunucunun seal_box'ı, Orman
// Takip'in imza biçimi, yalnız sınama anahtarları); sahte sunucu gerçek uçların yanıt biçimini verir.

#include <QtTest>

#include <QDateTime>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <chrono>
#include <thread>

#include "arayuz/VeriServisi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanDosyasi.h"
#include "cekirdek/Kaynaklar.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahtePlanSunucusu.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace PD = kelam::plan_durum;

namespace {

const QString KULLANICI = u"KK-0001"_s;
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString MEKTUBAT = u"herkul:risale:mektubat"_s;
const QString P_SOZLER = u"plan-sozler-01"_s;
const QString P_MEKTUBAT = u"plan-mektubat-01"_s;
const QString P_SOZLER_YENI = u"plan-sozler-02"_s;

// Android ReadingPlanImporterTest.validJson (tools/herkul/build_plan.py biçimi), birebir.
const QString ANDROID_PLANI = uR"({
  "kitap": "Sonsuz Nur - 1",
  "kitap_id": "pirlanta-sonsuz-nur1-148",
  "olusturma_tarihi": "2026-09-16",
  "baslangic_tarihi": "2026-09-16",
  "gunluk_kelime_hedefi": 2200,
  "toplam_kelime": 118342,
  "toplam_gun": 2,
  "gunler": [
    {
      "gun": 1,
      "tarih": "2026-09-16",
      "kelime_hedefi_kumulatif": 2200,
      "hedef": {
        "chapterIndex": 0,
        "href": "chapter-0000.xhtml",
        "locator": {
          "version": 2, "href": "chapter-0000.xhtml", "textPosition": 1500,
          "textLength": 8000, "exact": "bir paragraf", "prefix": "", "suffix": "",
          "progression": 0.19
        }
      }
    },
    {
      "gun": 2,
      "tarih": "2026-09-17",
      "kelime_hedefi_kumulatif": 4400,
      "hedef": {
        "chapterIndex": 1,
        "href": "chapter-0001.xhtml",
        "locator": {
          "version": 2, "href": "chapter-0001.xhtml", "textPosition": 300,
          "textLength": 9000, "exact": "baska paragraf", "prefix": "", "suffix": "",
          "progression": 0.03
        }
      }
    }
  ]
})"_s;

QJsonObject androidPlaniNesnesi() { return QJsonDocument::fromJson(ANDROID_PLANI.toUtf8()).object(); }
QString metin(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// Gün i'nin bir alanını değiştirir (yol: "hedef.href" gibi); deger undefined ise alanı siler.
QJsonObject gunDegistir(QJsonObject plan, int i, const QString& yol, const QJsonValue& deger)
{
    QJsonArray gunler = plan.value(u"gunler").toArray();
    QJsonObject gun = gunler.at(i).toObject();
    const QStringList p = yol.split(u'.');
    if (p.size() == 1) {
        if (deger.isUndefined())
            gun.remove(p[0]);
        else
            gun.insert(p[0], deger);
    } else {
        QJsonObject ic = gun.value(p[0]).toObject();
        if (p.size() == 2) {
            if (deger.isUndefined())
                ic.remove(p[1]);
            else
                ic.insert(p[1], deger);
        } else {
            QJsonObject ic2 = ic.value(p[1]).toObject();
            if (deger.isUndefined())
                ic2.remove(p[2]);
            else
                ic2.insert(p[2], deger);
            ic.insert(p[1], ic2);
        }
        gun.insert(p[0], ic);
    }
    gunler.replace(i, gun);
    plan.insert(u"gunler"_s, gunler);
    return plan;
}

struct Fikstur {
    QJsonObject f;
    QByteArray ozelDer, yonetici;

    Fikstur()
    {
        QFile d(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/muhur/plan-alici.json"));
        if (!d.open(QIODevice::ReadOnly))
            qFatal("plan-alici.json açılamadı");
        f = QJsonDocument::fromJson(d.readAll()).object();
        ozelDer = QByteArray::fromBase64(f.value(u"okuyucuOzelDer").toString().toLatin1());
        yonetici = QByteArray::fromBase64(f.value(u"yoneticiNoktasi").toString().toLatin1());
    }
    QJsonObject plan(const QString& ad) const { return f.value(u"planlar").toObject().value(ad).toObject(); }
    QJsonObject liste(const QString& ad) const { return f.value(u"listeler").toObject().value(ad).toObject(); }
};

const Fikstur& fikstur()
{
    static const Fikstur f;
    return f;
}

// Plandaki textLength'leri veren bölüm uzunluğu (Android fikstür planı: bölüm 0 → 8000, 1 → 9000).
std::optional<int> fiksturUzunlugu(const QString& kitap, int bolum)
{
    if (kitap != SOZLER && kitap != MEKTUBAT)
        return std::nullopt;
    if (bolum == 0)
        return 8000;
    if (bolum == 1)
        return 9000;
    return std::nullopt;
}

// Anahtar zinciri gibi davranan sahte sır deposu: okuma sayılır, istenirse okur reddetmiş/zaman aşımı gibi biter.
struct SahteSirDurumu {
    int okuma = 0;
    SirHatasi hata = SirHatasi::Yok;   // Yok: anahtar okunur
    QByteArray anahtar;
};

class SahteSirDeposu : public SirDeposu {
public:
    explicit SahteSirDeposu(std::shared_ptr<SahteSirDurumu> d) : d_(std::move(d)) {}
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
    SirHatasi sonHata() const override { return son_; }
    bool yaz(const QString&, const QByteArray&) override { return true; }
    std::optional<QByteArray> oku(const QString& ad) override
    {
        if (ad != HesapDeposu::OZEL_ANAHTAR)
            return std::nullopt;
        ++d_->okuma;
        son_ = d_->hata;
        if (son_ != SirHatasi::Yok)
            return std::nullopt;
        return d_->anahtar;
    }
    bool sil(const QString&) override { return true; }

private:
    std::shared_ptr<SahteSirDurumu> d_;
    SirHatasi son_ = SirHatasi::Yok;
};

struct Ortam {
    QTemporaryDir dizin;
    Depo depo{dizin.filePath(u"kelam.sqlite"_s)};
    SahtePlanSunucusu sunucu{KULLANICI};
    std::function<std::optional<int>(const QString&, int)> uzunluk = fiksturUzunlugu;
    PlanAlici alici{depo, fikstur().yonetici, [this](const QString& k, int b) { return uzunluk(k, b); }};

    Ortam()
    {
        if (!depo.ac())
            qFatal("depo açılamadı");
    }
    qint64 simdi = 1000;
    PlanSonucu yenile() { return alici.yenile(sunucu, KULLANICI, fikstur().ozelDer, simdi); }
    void liste(const QString& ad) { sunucu.manifestAyarla(fikstur().liste(ad).value(u"kutu").toString()); }
    void plan(const QString& ad)
    {
        const QJsonObject p = fikstur().plan(ad);
        sunucu.planKoy(p.value(u"planId").toString(), p.value(u"revision").toInteger(), p.value(u"kutu").toString());
    }
    QMap<QString, QString> durumlar() const
    {
        QMap<QString, QString> m;
        for (const auto& [a, d] : depo.durumlar(PD::ONEK))
            m.insert(a, d);
        return m;
    }
    QJsonObject durumJson(const QString& a) const
    {
        return QJsonDocument::fromJson(depo.durum(a).value_or(QString()).toUtf8()).object();
    }
    int planCagrisi() const
    {
        int n = 0;
        for (const QString& c : sunucu.cagrilar())
            n += c.startsWith(u"GET v1/plans/"_s);
        return n;
    }
};

} // namespace

class TstPlanAlici : public QObject {
    Q_OBJECT

private slots:
    // ---- Plan dosyası ----

    void plan_ayristirma()
    {
        const auto p = planAyristir(ANDROID_PLANI);
        QVERIFY(p.has_value());
        QCOMPARE(p->kitap, u"pirlanta-sonsuz-nur1-148"_s);
        QCOMPARE(p->baslik, u"Sonsuz Nur - 1"_s);
        QCOMPARE(p->gunlukKelime, 2200);
        QCOMPARE(p->baslangic, QDate(2026, 9, 16));
        QCOMPARE(p->planId, QString());
        QCOMPARE(p->surum, 0);
        QCOMPARE(p->gunler.size(), 2);
        const PlanGunu& g1 = p->gunler[0];
        QCOMPARE(g1.gun, 1);
        QCOMPARE(g1.tarih, QDate(2026, 9, 16));
        QCOMPARE(g1.bolum, 0);
        QCOMPARE(g1.href, u"chapter-0000.xhtml"_s);
        QCOMPARE(g1.kumulatifKelime, 2200);
        QCOMPARE(g1.hedefOfset(), 1500);
        QCOMPARE(g1.bolumUzunlugu(), 8000);
        // locator aynen (fazladan alanlarıyla) saklanır.
        QCOMPARE(g1.konum.value(u"exact"_s).toString(), u"bir paragraf"_s);
        QCOMPARE(g1.konum.value(u"progression"_s).toDouble(), 0.19);
        const PlanGunu& g2 = p->gunler[1];
        QCOMPARE(g2.gun, 2);
        QCOMPARE(g2.bolum, 1);
        QCOMPARE(g2.hedefOfset(), 300);
        QCOMPARE(g2.bolumUzunlugu(), 9000);
        QCOMPARE(g2.kumulatifKelime, 4400);
        QCOMPARE(p->bitis(), QDate(2026, 9, 17));

        // Varsayılanlar: kitap yoksa kimlik, gün yoksa sıra+1, kelime hedefleri 0; günler gün sırasıyla.
        QJsonObject o = androidPlaniNesnesi();
        o.remove(u"kitap"_s);
        o.remove(u"gunluk_kelime_hedefi"_s);
        o = gunDegistir(o, 0, u"gun"_s, QJsonValue::Undefined);
        o = gunDegistir(o, 1, u"kelime_hedefi_kumulatif"_s, QJsonValue::Undefined);
        const auto v = planAyristir(metin(o));
        QVERIFY(v.has_value());
        QCOMPARE(v->baslik, u"pirlanta-sonsuz-nur1-148"_s);
        QCOMPARE(v->gunlukKelime, 0);
        QCOMPARE(v->gunler[0].gun, 1);
        QCOMPARE(v->gunler[1].kumulatifKelime, 0);
        QJsonObject ters = androidPlaniNesnesi();
        QJsonArray g = ters.value(u"gunler").toArray();
        ters.insert(u"gunler"_s, QJsonArray{g[1], g[0]});
        const auto t = planAyristir(metin(ters));
        QVERIFY(t.has_value());
        QCOMPARE(t->gunler[0].gun, 1);
        QCOMPARE(t->gunler[1].gun, 2);
        QCOMPARE(t->bitis(), QDate(2026, 9, 17));
        // textPosition/textLength yoksa 0.
        const auto y = planAyristir(metin(gunDegistir(gunDegistir(androidPlaniNesnesi(), 0, u"hedef.locator.textPosition"_s,
                                                                QJsonValue::Undefined),
                                                     0, u"hedef.locator.textLength"_s, QJsonValue::Undefined)));
        QVERIFY(y.has_value());
        QCOMPARE(y->gunler[0].hedefOfset(), 0);
        QCOMPARE(y->gunler[0].bolumUzunlugu(), 0);
        QVERIFY(!planAyristir(u"bu bir JSON değil"_s));
        QVERIFY(!planAyristir(u"[]"_s));
    }

    void eksik_zorunlu_alan_nullopt_data()
    {
        QTest::addColumn<QString>("json");
        auto kokSil = [](const QString& a) {
            QJsonObject o = androidPlaniNesnesi();
            o.remove(a);
            return metin(o);
        };
        auto kokYaz = [](const QString& a, const QJsonValue& d) {
            QJsonObject o = androidPlaniNesnesi();
            o.insert(a, d);
            return metin(o);
        };
        QTest::newRow("kitap_id") << kokSil(u"kitap_id"_s);
        QTest::newRow("kitap_id bos") << kokYaz(u"kitap_id"_s, u"  "_s);
        QTest::newRow("baslangic_tarihi") << kokSil(u"baslangic_tarihi"_s);
        QTest::newRow("baslangic_tarihi ISO degil") << kokYaz(u"baslangic_tarihi"_s, u"16-09-2026"_s);
        QTest::newRow("gunler bos") << kokYaz(u"gunler"_s, QJsonArray{});
        QTest::newRow("gunler yok") << kokSil(u"gunler"_s);
        QTest::newRow("gun tarih") << metin(gunDegistir(androidPlaniNesnesi(), 1, u"tarih"_s, QJsonValue::Undefined));
        QTest::newRow("gun tarih ISO degil")
            << metin(gunDegistir(androidPlaniNesnesi(), 1, u"tarih"_s, u"not-a-date"_s));
        QTest::newRow("hedef.href") << metin(gunDegistir(androidPlaniNesnesi(), 0, u"hedef.href"_s, QJsonValue::Undefined));
        QTest::newRow("hedef") << metin(gunDegistir(androidPlaniNesnesi(), 0, u"hedef"_s, QJsonValue::Undefined));
        QTest::newRow("hedef.locator")
            << metin(gunDegistir(androidPlaniNesnesi(), 0, u"hedef.locator"_s, QJsonValue::Undefined));
        QTest::newRow("hedef.chapterIndex")
            << metin(gunDegistir(androidPlaniNesnesi(), 0, u"hedef.chapterIndex"_s, QJsonValue::Undefined));
        QTest::newRow("hedef.chapterIndex eksi")
            << metin(gunDegistir(androidPlaniNesnesi(), 0, u"hedef.chapterIndex"_s, -1));
    }

    void eksik_zorunlu_alan_nullopt()
    {
        QFETCH(QString, json);
        QVERIFY(!planAyristir(json).has_value());
    }

    // Plan, gerçek külliyatın Sözler bölüm uzunluklarıyla kurulur: geçer; Android validate'in her reddi false.
    void dogrulama()
    {
        sinama::kulliyatGerek();
        const auto kulliyat = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku());
        const auto uzunluk = kulliyatBolumUzunlugu(kulliyat);
        const auto k = kulliyat->kitap(SOZLER);
        QVERIFY(k.has_value());
        const int u0 = kulliyat->bolum(*k, 0).metin.size(), u1 = kulliyat->bolum(*k, 1).metin.size();
        QVERIFY(u0 > 10 && u1 > 10);
        QCOMPARE(uzunluk(SOZLER, 0), std::optional<int>(u0));
        QVERIFY(!uzunluk(SOZLER, 100000).has_value());
        QVERIFY(!uzunluk(u"yok:kitap"_s, 0).has_value());

        QJsonObject o = androidPlaniNesnesi();
        o.insert(u"kitap_id"_s, SOZLER);
        auto gun = [&o](int i, int bolum, int ofset, int boy) {
            const QString href = u"OEBPS/chapter-%1.xhtml"_s.arg(bolum, 4, 10, QChar(u'0'));
            o = gunDegistir(o, i, u"hedef.chapterIndex"_s, bolum);
            o = gunDegistir(o, i, u"hedef.href"_s, href);
            o = gunDegistir(o, i, u"hedef.locator.href"_s, href);
            o = gunDegistir(o, i, u"hedef.locator.textPosition"_s, ofset);
            o = gunDegistir(o, i, u"hedef.locator.textLength"_s, boy);
        };
        auto gecer = [&](const char* neden) {
            const auto p = planAyristir(metin(o));
            if (!p)
                return false;
            QString hata;
            const bool sonuc = planDogrula(*p, [&](int b) { return uzunluk(p->kitap, b); }, &hata);
            if (!sonuc)
                qDebug().noquote() << neden << "→" << hata;
            return sonuc;
        };
        const QJsonObject temel = [&] {
            gun(0, 0, u0 / 2, u0);
            gun(1, 1, 10, u1);
            return o;
        }();
        QVERIFY(gecer("geçerli"));
        o = temel;
        gun(1, 0, u0, u0);   // aynı bölüm, sonda (ofset == uzunluk) ileride: geçer
        QVERIFY(gecer("aynı bölümde sona"));
        o = gunDegistir(temel, 0, u"hedef.locator.textLength"_s, QJsonValue::Undefined);
        QVERIFY(gecer("textLength yok (Android: yalnız varsa denetlenir)"));

        o = gunDegistir(temel, 1, u"hedef.href"_s, u"OEBPS/chapter-0002.xhtml"_s);
        QVERIFY(!gecer("href bölümle uyuşmuyor"));
        o = gunDegistir(temel, 1, u"hedef.href"_s, u"bolum-1.xhtml"_s);
        QVERIFY(!gecer("href bölüm taşımıyor"));
        o = gunDegistir(temel, 0, u"hedef.locator.textLength"_s, u0 + 1);
        QVERIFY(!gecer("yanlış textLength"));
        o = temel;
        gun(0, 0, u0 + 1, u0);
        QVERIFY(!gecer("textPosition bölümün dışında"));
        o = temel;
        gun(0, 0, -1, u0);
        QVERIFY(!gecer("textPosition eksi"));
        o = temel;
        gun(1, 0, u0 / 2, u0);
        QVERIFY(!gecer("hedef artmıyor (eşit)"));
        o = temel;
        gun(1, 0, u0 / 3, u0);
        QVERIFY(!gecer("hedef geriliyor"));
        o = temel;
        gun(1, 100000, 0, 1);
        QVERIFY(!gecer("kitapta olmayan bölüm"));
        o = temel;
        o.insert(u"kitap_id"_s, u"yok:kitap"_s);
        QVERIFY(!gecer("kitap yok"));
    }

    // ---- Alıcı ----

    void liste_ve_plan_saklanir()
    {
        Ortam o;
        o.liste(u"tek100"_s);
        o.plan(u"sozler@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        QCOMPARE(o.sunucu.cagrilar(), (QStringList{u"GET v1/inbox"_s, u"GET v1/plans/plan-sozler-01"_s}));
        const QList<OkumaPlani> planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 1);
        const OkumaPlani& p = planlar[0];
        QCOMPARE(p.planId, P_SOZLER);
        QCOMPARE(p.surum, 1);
        QCOMPARE(p.kitap, SOZLER);
        QCOMPARE(p.baslik, u"Sözler"_s);
        QCOMPARE(p.gunler.size(), 2);
        QCOMPARE(p.gunler[1].href, u"OEBPS/chapter-0001.xhtml"_s);   // içerikteki "\/" kaçışı çözülür
        QCOMPARE(p.gunler[1].hedefOfset(), 300);
        // Durum anahtarları (Global Constraints › Plan alma).
        const QMap<QString, QString> d = o.durumlar();
        QCOMPARE(d.keys(), (QStringList{u"plan.bilinen"_s, u"plan.kitap.herkul:risale:sozler"_s, u"plan.liste_onayi"_s,
                                       u"plan.liste_zamani"_s}));
        QCOMPARE(d.value(PD::LISTE_ZAMANI), u"100"_s);
        QCOMPARE(o.durumJson(PD::BILINEN),
                 (QJsonObject{{P_SOZLER, QJsonObject{{u"revision"_s, 1}, {u"bookId"_s, SOZLER}}}}));
        const QJsonObject saklanan = o.durumJson(PD::KITAP_ONEKI + SOZLER);
        QCOMPARE(saklanan.value(u"planId"_s).toString(), P_SOZLER);
        QCOMPARE(saklanan.value(u"revision"_s).toInteger(), 1);
        QCOMPARE(saklanan.value(u"json"_s).toString(), fikstur().plan(u"sozler@1"_s).value(u"content"_s).toString());
    }

    void ayni_surum_yeniden_alinmaz()
    {
        Ortam o;
        o.liste(u"tek100"_s);
        o.plan(u"sozler@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        const auto once = o.durumlar();
        QCOMPARE(o.yenile(), PlanSonucu::Degismedi);
        QCOMPARE(o.planCagrisi(), 1);
        QCOMPARE(o.sunucu.cagrilar().count(u"GET v1/inbox"_s), 2);
        QCOMPARE(o.durumlar(), once);
    }

    void yeni_surum_alinir()
    {
        Ortam o;
        o.liste(u"tek100"_s);
        o.plan(u"sozler@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        o.liste(u"tek200"_s);
        o.plan(u"sozler@2"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        QCOMPARE(o.planCagrisi(), 2);
        const auto planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 1);
        QCOMPARE(planlar[0].surum, 2);
        QCOMPARE(planlar[0].gunler[1].hedefOfset(), 600);
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"200"_s);
        QCOMPARE(o.durumJson(PD::BILINEN).value(P_SOZLER).toObject().value(u"revision"_s).toInteger(), 2);
    }

    // Review Focus: sunucu eski bir imzalı listeyi yeniden verir → hiçbir şey değişmez.
    void eski_liste_yok_sayilir()
    {
        Ortam o;
        o.liste(u"iki100"_s);
        o.plan(u"sozler@1"_s);
        o.plan(u"mektubat@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        const auto once = o.durumlar();
        const int cagri = o.planCagrisi();
        o.liste(u"eski50"_s);   // issuedAt 50 < 100; yalnız mektubat
        QCOMPARE(o.yenile(), PlanSonucu::Eski);
        QCOMPARE(o.durumlar(), once);
        QCOMPARE(o.planCagrisi(), cagri);
        QCOMPARE(PlanAlici::planlar(o.depo).size(), 2);
        // Aynı issuedAt'li liste kabul edilir (Android planListesiKabulMu: >=).
        o.liste(u"tek100"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        QCOMPARE(PlanAlici::planlar(o.depo).size(), 1);
    }

    // Review Focus: bir plan alımı ağda kopar → hiçbir plan silinmez, liste zamanı ilerlemez; sonraki başarılı
    // yenileme listede olmayan kitabın planını siler.
    void yarim_almada_silme_yok()
    {
        Ortam o;
        o.liste(u"iki100"_s);
        o.plan(u"sozler@1"_s);
        o.plan(u"mektubat@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        QCOMPARE(PlanAlici::planlar(o.depo).size(), 2);
        o.liste(u"tek200"_s);   // yalnız sözler sürüm 2
        o.plan(u"sozler@2"_s);
        o.sunucu.hataAyarla([](const QString& uc) {
            if (uc == u"plans/plan-sozler-01")
                throw AgHatasi("bağlantı koptu");
        });
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);
        auto planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 2);
        QCOMPARE(planlar[1].kitap, SOZLER);
        QCOMPARE(planlar[1].surum, 1);
        // Android planListesiYaz gibi: kabul edilen listenin zamanı yarım almada da yazılır (eski liste yeniden
        // oynatılamaz); eşit issuedAt'li liste yine kabul edilir, yeniden deneme tamamlayabilir.
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"200"_s);
        o.sunucu.hataAyarla({});
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 1);
        QCOMPARE(planlar[0].kitap, SOZLER);
        QCOMPARE(planlar[0].surum, 2);
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"200"_s);
        QCOMPARE(o.durumJson(PD::BILINEN).keys(), QStringList{P_SOZLER});
        QVERIFY(!o.depo.durum(PD::KITAP_ONEKI + MEKTUBAT));
    }

    // Geri alma penceresi (güvenlik; Android ForestSyncEngine.applyAssignedPlans): yarım kalan bir almadan sonra sunucu
    // eski listeyi yeniden oynatırsa liste eski sayılır, alınmış yeni sürüm geri gitmez.
    void yarim_almadan_sonra_eski_liste_geri_almaz()
    {
        Ortam o;
        o.liste(u"iki100"_s);
        o.plan(u"sozler@1"_s);
        o.plan(u"mektubat@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        o.liste(u"sozlerVeYok200"_s);   // sözler sürüm 2 + sunucuda olmayan plan (404)
        o.plan(u"sozler@2"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"200"_s);
        QCOMPARE(PlanAlici::planlar(o.depo).size(), 2);   // yarım: mektubat silinmez
        // Sunucu sözler sürüm 1'i yeniden sunup eski listeyi oynatır.
        o.plan(u"sozler@1"_s);
        o.liste(u"iki100"_s);
        const int cagri = o.planCagrisi();
        QCOMPARE(o.yenile(), PlanSonucu::Eski);
        QCOMPARE(o.planCagrisi(), cagri);
        const auto planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 2);
        QCOMPARE(planlar[1].kitap, SOZLER);
        QCOMPARE(planlar[1].surum, 2);
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"200"_s);
    }

    // Ağaç sıfırlama İ3: onay anı eksiksiz uygulanan her listede (değişmese de) ilerler; eksik, eski, açılmayan listede ve
    // hatada olduğu yerde kalır.
    void liste_onayi_yalniz_tam_listede()
    {
        Ortam o;
        const auto onay = [&] { return o.durumlar().value(PD::LISTE_ONAYI, u"yok"_s); };
        o.liste(u"tek100"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);   // sunucuda plan yok
        QCOMPARE(onay(), u"yok"_s);
        o.plan(u"sozler@1"_s);
        o.simdi = 2000;
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        QCOMPARE(onay(), u"2000"_s);
        o.simdi = 3000;
        QCOMPARE(o.yenile(), PlanSonucu::Degismedi);
        QCOMPARE(onay(), u"3000"_s);
        o.simdi = 4000;
        o.sunucu.manifestAyarla(std::nullopt);
        QCOMPARE(o.yenile(), PlanSonucu::ListeYok);
        o.liste(u"eski50"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Eski);
        o.liste(u"sozlerVeYok200"_s);
        o.plan(u"sozler@2"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);
        o.sunucu.hataAyarla([](const QString&) { throw AgHatasi("ağ yok"); });
        QCOMPARE(o.yenile(), PlanSonucu::Tekrar);
        o.sunucu.hataAyarla([](const QString&) { throw SunucuHatasi(401, u"unknown_user"_s, QString()); });
        QCOMPARE(o.yenile(), PlanSonucu::KimlikReddedildi);
        QCOMPARE(onay(), u"3000"_s);
    }

    // ForestServerClient.plan: yanıttaki sürüm listedekiyle aynı değilse plan alınmaz.
    void surum_uyusmazligi_hata()
    {
        Ortam o;
        o.liste(u"tek100"_s);    // sözler sürüm 1
        o.plan(u"sozler@2"_s);   // sunucu sürüm 2'yi verir
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);
        QVERIFY(PlanAlici::planlar(o.depo).isEmpty());
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"100"_s);   // liste kabul edildi
        QVERIFY(!o.durumJson(PD::BILINEN).contains(P_SOZLER));
    }

    void imzasiz_plan_saklanmaz()
    {
        for (const QString& ad : {u"sozler@1-baskaYonetici"_s, u"sozler@1-baskaBaglam"_s}) {
            Ortam o;
            o.liste(u"tek100"_s);
            o.plan(ad);
            QCOMPARE(o.yenile(), PlanSonucu::Eksik);
            QVERIFY(PlanAlici::planlar(o.depo).isEmpty());
            QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"100"_s);
        }
        // Sunucu planı bilmiyor (404): yine eksik, çökme yok.
        Ortam o;
        o.liste(u"tek100"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);
        QVERIFY(o.durumlar().value(PD::BILINEN, u"{}"_s) == u"{}"_s);
    }

    // planManifest yoksa, açılmazsa, başka yöneticinin ya da başka bağlamınsa hiçbir şey değişmez.
    void manifest_yok_degisiklik_yok()
    {
        Ortam o;
        o.liste(u"iki100"_s);
        o.plan(u"sozler@1"_s);
        o.plan(u"mektubat@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        const auto once = o.durumlar();
        const int cagri = o.planCagrisi();
        o.sunucu.manifestAyarla(std::nullopt);
        QCOMPARE(o.yenile(), PlanSonucu::ListeYok);
        o.sunucu.manifestAyarla(u"!!!"_s);
        QCOMPARE(o.yenile(), PlanSonucu::ListeYok);
        o.liste(u"baskaYonetici300"_s);
        QCOMPARE(o.yenile(), PlanSonucu::ListeYok);
        o.liste(u"baskaBaglam300"_s);
        QCOMPARE(o.yenile(), PlanSonucu::ListeYok);
        // Doğru açılan ama başka kullanıcının listesi de (bağlam kullanıcıyı taşır).
        o.liste(u"tek200"_s);
        QCOMPARE(o.alici.yenile(o.sunucu, u"KK-0002"_s, fikstur().ozelDer, 1000), PlanSonucu::ListeYok);
        QCOMPARE(o.durumlar(), once);
        QCOMPARE(o.planCagrisi(), cagri);
    }

    void ayni_kitaba_yeni_plan_eskisinin_yerine()
    {
        Ortam o;
        o.liste(u"tek100"_s);
        o.plan(u"sozler@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        o.liste(u"yeni200"_s);
        o.plan(u"sozlerYeni@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        const auto planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 1);
        QCOMPARE(planlar[0].planId, P_SOZLER_YENI);
        QCOMPARE(planlar[0].baslik, u"Sözler (yeni)"_s);
        QCOMPARE(planlar[0].baslangic, QDate(2026, 9, 20));
        QCOMPARE(o.durumJson(PD::BILINEN).keys(), QStringList{P_SOZLER_YENI});
    }

    void gecersiz_plan_saklanmaz()
    {
        Ortam o;
        o.uzunluk = [](const QString& k, int b) -> std::optional<int> {
            return b == 0 ? std::optional<int>(8001) : fiksturUzunlugu(k, b);
        };
        o.liste(u"tek100"_s);
        o.plan(u"sozler@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Eksik);
        QVERIFY(PlanAlici::planlar(o.depo).isEmpty());
        QCOMPARE(o.durumlar().value(PD::LISTE_ZAMANI), u"100"_s);
        // Kitap külliyatta yoksa da.
        Ortam p;
        p.uzunluk = [](const QString&, int) -> std::optional<int> { return std::nullopt; };
        p.liste(u"tek100"_s);
        p.plan(u"sozler@1"_s);
        QCOMPARE(p.yenile(), PlanSonucu::Eksik);
        QVERIFY(PlanAlici::planlar(p.depo).isEmpty());
    }

    void kimlik_reddi_401()
    {
        Ortam o;
        o.liste(u"tek100"_s);
        o.plan(u"sozler@1"_s);
        o.sunucu.hataAyarla([](const QString& uc) {
            if (uc == u"inbox")
                throw SunucuHatasi(401, u"unknown_user"_s, u"Bu kayıt sunucuda bulunamadı."_s);
        });
        QCOMPARE(o.yenile(), PlanSonucu::KimlikReddedildi);
        // Plan alınırken 401: hiçbir şey yazılmaz.
        o.sunucu.hataAyarla([](const QString& uc) {
            if (uc.startsWith(u"plans/"))
                throw SunucuHatasi(401, u"unknown_user"_s, u""_s);
        });
        QCOMPARE(o.yenile(), PlanSonucu::KimlikReddedildi);
        QVERIFY(o.durumlar().isEmpty());
        // Ağ hatası ya da başka sunucu hatası (gelen kutusu): Tekrar.
        o.sunucu.hataAyarla([](const QString& uc) {
            if (uc == u"inbox")
                throw AgHatasi("zaman aşımı");
        });
        QCOMPARE(o.yenile(), PlanSonucu::Tekrar);
        o.sunucu.hataAyarla([](const QString& uc) {
            if (uc == u"inbox")
                throw SunucuHatasi(500, QString(), QString());
        });
        QCOMPARE(o.yenile(), PlanSonucu::Tekrar);
        QVERIFY(o.durumlar().isEmpty());
    }

    void planlar_basliga_gore_sirali()
    {
        Ortam o;
        o.liste(u"iki100"_s);
        o.plan(u"sozler@1"_s);
        o.plan(u"mektubat@1"_s);
        QCOMPARE(o.yenile(), PlanSonucu::Tamam);
        const auto planlar = PlanAlici::planlar(o.depo);
        QCOMPARE(planlar.size(), 2);
        QCOMPARE(planlar[0].baslik, u"Mektubat"_s);
        QCOMPARE(planlar[1].baslik, u"Sözler"_s);
        // Bozuk saklı plan atlanır (çökme yok).
        o.depo.durumYaz(PD::KITAP_ONEKI + u"bozuk"_s, u"{\"json\":\"değil\"}"_s);
        QCOMPARE(PlanAlici::planlar(o.depo).size(), 2);
    }

    // Gerçek uçlar (server/forest_server.py): GET /v1/inbox ve GET /v1/plans/<planId>, Bearer token.
    void http_plan_sunucusu_uclari()
    {
        SahteHttpSunucusu http([](const SahteHttpSunucusu::Istek& i) {
            SahteHttpSunucusu::Yanit y;
            if (i.yol == "/v1/inbox")
                y.govde = R"({"userId":"KK-0001","planManifest":"kutu","plans":[]})";
            else if (i.yol == "/v1/plans/plan-sozler-01")
                y.govde = R"({"planId":"plan-sozler-01","revision":1,"box":"b"})";
            else {
                y.durum = 404;
                y.govde = R"({"error":"not_found","message":"Plan bulunamadı."})";
            }
            return y;
        });
        HttpPlanSunucusu s(http.adres(), u"tok-1"_s, 5000);
        QCOMPARE(s.gelenKutusu().value(u"planManifest"_s).toString(), u"kutu"_s);
        QCOMPARE(s.plan(P_SOZLER).value(u"box"_s).toString(), u"b"_s);
        try {
            s.plan(u"plan-yok-0001"_s);
            QFAIL("404 SunucuHatasi beklenirdi");
        } catch (const SunucuHatasi& h) {
            QCOMPARE(h.durum, 404);
            QCOMPARE(h.kod, u"not_found"_s);
        }
        const auto istekler = http.istekler();
        QCOMPARE(istekler.size(), 3);
        for (const auto& i : istekler) {
            QCOMPARE(i.yontem, QByteArray("GET"));
            QCOMPARE(i.basliklar.value("authorization"), QByteArray("Bearer tok-1"));
        }
        QCOMPARE(istekler[1].yol, QByteArray("/v1/plans/plan-sozler-01"));
    }

    // ---- Veri iş parçacığı (VeriServisi) ----

    // Global Constraints › Plan alma zamanı: eşitleme isteğinin sonunda son denemeden ≥ 300 sn geçtiyse; Plan ekranı
    // açılınca ≥ 10 sn geçtiyse. Kimlik ya da özel anahtar yoksa sorulmaz (yönetici noktası ya da bağlantı yokken de:
    // tst_baglanti_dosyasi).
    void plan_yenileme_araligi()
    {
        QTemporaryDir dizin;
        qint64 saat = 1'765'300'000'000;
        SahteEsitlemeSunucusu esitleme([&saat] { return saat; });
        SahtePlanSunucusu planSunucusu(KULLANICI);
        planSunucusu.manifestAyarla(std::nullopt);
        const QString sirYolu = dizin.filePath(u"sirlar.json"_s);
        VeriServisi s;
        s.yoneticiNoktasiAyarla(fikstur().yonetici);   // yönetici noktası yoksa plan sorulmaz
        s.saatAyarla([&saat] { return saat; });
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        QStringList tokenlar;
        s.planSunucusuFabrikasiAyarla([&](const QUrl&, const QString& token) {
            tokenlar << token;
            return planSunucusu.istemci();
        });
        s.sirDeposuFabrikasiAyarla([](const QString& veriDizini) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(veriDizini).filePath(u"sirlar.json"_s));
        });
        s.baslat(dizin.path());
        QVERIFY(s.depo());
        auto sorgu = [&planSunucusu] { return planSunucusu.cagrilar().count(u"GET v1/inbox"_s); };

        // Kimlik yok: sorulmaz.
        s.esitle(u"a"_s);
        s.planlariYenile(true);
        QCOMPARE(sorgu(), 0);
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, KULLANICI);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        // Özel anahtar yok: sorulmaz (son deneme de yazılmaz).
        s.esitle(u"b"_s);
        QCOMPARE(sorgu(), 0);
        QVERIFY(!s.depo()->durum(PD::SON_DENEME));
        QVERIFY(DosyaSirDeposu(sirYolu).yaz(HesapDeposu::OZEL_ANAHTAR, fikstur().ozelDer));

        s.esitle(u"acilis"_s);
        QCOMPARE(sorgu(), 1);
        QCOMPARE(tokenlar, QStringList{u"tok"_s});
        QCOMPARE(s.depo()->durum(PD::SON_DENEME), std::optional<QString>(QString::number(saat)));
        saat += 60'000;
        s.esitle(u"30sn"_s);
        s.esitle(u"30sn"_s);
        QCOMPARE(sorgu(), 1);
        saat += 239'999;
        s.esitle(u"30sn"_s);
        QCOMPARE(sorgu(), 1);
        saat += 1;   // ilk denemeden 300 sn sonra
        s.esitle(u"30sn"_s);
        QCOMPARE(sorgu(), 2);
        // Plan ekranı: 10 sn kuralı.
        s.planlariYenile(true);
        QCOMPARE(sorgu(), 2);
        saat += 9'999;
        s.planlariYenile(true);
        QCOMPARE(sorgu(), 2);
        saat += 1;
        s.planlariYenile(true);
        QCOMPARE(sorgu(), 3);
        s.planlariYenile(false);
        QCOMPARE(sorgu(), 3);
        // Saat geri gittiyse beklenmez.
        saat -= 3'600'000;
        s.esitle(u"saat"_s);
        QCOMPARE(sorgu(), 4);
        // 401 (gelen kutusu): eşitlemenin kimlik reddi yolu.
        QSignalSpy red(&s, &VeriServisi::kimlikReddedildi);
        planSunucusu.hataAyarla([](const QString& uc) {
            if (uc == u"inbox")
                throw SunucuHatasi(401, u"unknown_user"_s, QString());
        });
        saat += 10'000;
        s.planlariYenile(true);
        QCOMPARE(red.size(), 1);
        QCOMPARE(s.depo()->durum(HesapDeposu::REDDEDILDI), std::optional<QString>(u"1"_s));
        saat += 600'000;
        s.esitle(u"kimliksiz"_s);
        QCOMPARE(sorgu(), 5);   // yalnız reddedilen deneme sayıldı; kimlik unutuldu
    }

    // Anahtar zinciri özel anahtarı okumayı reddederse bu kimlik için yeniden sorulmaz (her 5 dk'da bir parola penceresi
    // açılmasın); kimlik değişince yeniden denenir. Yanıt gelmediyse (süren okumaya katılınır) ya da başka nedenle
    // okunamazsa yeniden denenir.
    void anahtar_zinciri_reddi_kimlik_degisene_dek_sorulmaz()
    {
        {
            QTemporaryDir dizin;
            qint64 saat = 1'765'300'000'000;
            SahteEsitlemeSunucusu esitleme([&saat] { return saat; });
            SahtePlanSunucusu planSunucusu(KULLANICI);
            auto sir = std::make_shared<SahteSirDurumu>();
            sir->hata = SirHatasi::Reddedildi;
            sir->anahtar = fikstur().ozelDer;
            VeriServisi s;
            s.yoneticiNoktasiAyarla(fikstur().yonetici);   // yönetici noktası yoksa plan sorulmaz
            s.saatAyarla([&saat] { return saat; });
            s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
            s.planSunucusuFabrikasiAyarla([&](const QUrl&, const QString&) { return planSunucusu.istemci(); });
            s.sirDeposuFabrikasiAyarla([sir](const QString&) -> std::unique_ptr<SirDeposu> {
                return std::make_unique<SahteSirDeposu>(sir);
            });
            s.baslat(dizin.path());
            s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, KULLANICI);
            s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
            auto sorgu = [&planSunucusu] { return int(planSunucusu.cagrilar().count(u"GET v1/inbox"_s)); };

            s.esitle(u"acilis"_s);
            QCOMPARE(sir->okuma, 1);
            QCOMPARE(sorgu(), 0);
            sir->hata = SirHatasi::Yok;   // okur artık izin verirdi; ama bu kimlikte yeniden sorulmaz
            saat += 600'000;
            s.esitle(u"30sn"_s);
            s.planlariYenile(true);
            QCOMPARE(sir->okuma, 1);
            QCOMPARE(sorgu(), 0);
            // Kimlik yeniden kurulunca (yeniden bağlanma / yeniden açılış) bir kez daha denenir.
            s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, KULLANICI);
            s.esitle(u"yeni-kimlik"_s);
            QCOMPARE(sir->okuma, 2);
            QCOMPARE(sorgu(), 1);
        }
        // Reddedilmeden okunamadıysa (yanıt gelmedi, anahtar yok) bir sonraki fırsatta yeniden okunur.
        for (const SirHatasi hata : {SirHatasi::ZamanAsimi, SirHatasi::Diger}) {
            QTemporaryDir dizin;
            SahteEsitlemeSunucusu esitleme([] { return qint64(1); });
            SahtePlanSunucusu planSunucusu(KULLANICI);
            auto sir = std::make_shared<SahteSirDurumu>();
            sir->hata = hata;
            VeriServisi s;
            s.yoneticiNoktasiAyarla(fikstur().yonetici);   // yönetici noktası yoksa plan sorulmaz
            s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
            s.planSunucusuFabrikasiAyarla([&](const QUrl&, const QString&) { return planSunucusu.istemci(); });
            s.sirDeposuFabrikasiAyarla([sir](const QString&) -> std::unique_ptr<SirDeposu> {
                return std::make_unique<SahteSirDeposu>(sir);
            });
            s.baslat(dizin.path());
            s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, KULLANICI);
            s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
            s.planlariYenile(false);
            s.planlariYenile(false);
            QCOMPARE(sir->okuma, 2);
        }
    }

    // Ağaç sıfırlama İ3, bütün yol (VeriServisi): plan 16-17 Eylül. Bilgisayar 18'inde açılır; liste alınamadıkça ara günler
    // kurumaz. Sonra liste gelir: plan sürüyorsa ikisi de (geç de olsa, tarihleriyle) kurur; bu arada plan kaldırılıp
    // yerine başkası konmuşsa hiçbiri. Yanıttaki başlangıç günü de aynı istekte, kurutmadan önce uygulanır (İ1).
    void gecmis_gun_guncel_listeyle_kurur_data()
    {
        QTest::addColumn<QString>("liste");
        QTest::addColumn<QString>("baslangic");
        QTest::addColumn<QStringList>("kuru");
        QTest::newRow("suruyor") << u"tek100"_s << QString() << QStringList{u"2026-09-16"_s, u"2026-09-17"_s};
        QTest::newRow("kaldirildi") << u"yeni200"_s << QString() << QStringList{};
        QTest::newRow("baslangic") << u"tek100"_s << u"2026-09-17"_s << QStringList{u"2026-09-17"_s};
    }
    void gecmis_gun_guncel_listeyle_kurur()
    {
        QFETCH(QString, liste);
        QFETCH(QString, baslangic);
        QFETCH(QStringList, kuru);
        QTemporaryDir dizin;
        qint64 saat = QDateTime(QDate(2026, 9, 16), QTime(12, 0)).toMSecsSinceEpoch();
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        SahtePlanSunucusu planSunucusu(KULLANICI);
        const auto manifest = [&](const QString& ad) {
            planSunucusu.manifestAyarla(fikstur().liste(ad).value(u"kutu"_s).toString());
        };
        manifest(u"tek100"_s);
        for (const QString& ad : {u"sozler@1"_s, u"sozlerYeni@1"_s}) {
            const QJsonObject p = fikstur().plan(ad);
            planSunucusu.planKoy(p.value(u"planId"_s).toString(), 1, p.value(u"kutu"_s).toString());
        }
        VeriServisi s;
        s.saatAyarla([&saat] { return saat; });
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        s.planSunucusuFabrikasiAyarla([&](const QUrl&, const QString&) { return planSunucusu.istemci(); });
        s.bolumUzunluguAyarla(fiksturUzunlugu);
        s.yoneticiNoktasiAyarla(fikstur().yonetici);
        s.sirDeposuFabrikasiAyarla([](const QString& veriDizini) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(veriDizini).filePath(u"sirlar.json"_s));
        });
        QVERIFY(DosyaSirDeposu(dizin.filePath(u"sirlar.json"_s)).yaz(HesapDeposu::OZEL_ANAHTAR, fikstur().ozelDer));
        s.baslat(dizin.path());
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, KULLANICI);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        s.onayVer();
        const auto gunler = [&] {
            QStringList l;
            for (const Kayit& k : s.depo()->kayitlar(u"orman_gunu"_s))
                if (!k.silindi)
                    l << k.key;
            return l;
        };
        s.esitle(u"ilk"_s);
        QVERIFY(s.ormanHazir());
        QCOMPARE(PlanAlici::planlar(*s.depo()).size(), 1);
        QVERIFY(gunler().isEmpty());

        saat = QDateTime(QDate(2026, 9, 18), QTime(10, 0)).toMSecsSinceEpoch();
        bool agYok = true;
        planSunucusu.hataAyarla([&agYok](const QString&) {
            if (agYok)
                throw AgHatasi("ağ yok");
        });
        s.ormanGunleriniKaydet();
        s.esitle(u"ag-yok"_s);
        s.ormanGunleriniKaydet();
        QVERIFY(gunler().isEmpty());
        agYok = false;
        planSunucusu.manifestAyarla(std::nullopt);   // sunucuda liste silinmiş (S1): Takip yeniden yayımlayana dek beklenir
        saat += 300'000;
        s.esitle(u"liste-yok"_s);
        s.ormanGunleriniKaydet();
        QVERIFY(gunler().isEmpty());

        manifest(liste);
        if (!baslangic.isEmpty())
            planSunucusu.ormanBaslangiciAyarla(baslangic);
        saat += 300'000;
        s.esitle(u"liste-geldi"_s);
        QCOMPARE(gunler(), kuru);
        s.ormanGunleriniKaydet();
        QCOMPARE(gunler(), kuru);
    }

    // Kapanış başlayınca süren plan isteği hemen bırakılır (çıkıştaki son eşitleme döngüsünün süresi ona kalır):
    // yanıt vermeyen sunucuda istek zaman aşımını (10 sn) beklemez.
    void kapanis_suren_plan_istegini_keser()
    {
        SahteHttpSunucusu http([](const SahteHttpSunucusu::Istek&) {
            SahteHttpSunucusu::Yanit y;
            y.yanitsiz = true;
            return y;
        });
        QTemporaryDir dizin;
        QVERIFY(DosyaSirDeposu(dizin.filePath(u"sirlar.json"_s)).yaz(HesapDeposu::OZEL_ANAHTAR, fikstur().ozelDer));
        VeriServisi s;
        s.yoneticiNoktasiAyarla(fikstur().yonetici);   // yönetici noktası yoksa plan sorulmaz
        s.sirDeposuFabrikasiAyarla([](const QString& veriDizini) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(veriDizini).filePath(u"sirlar.json"_s));
        });
        s.baslat(dizin.path());
        s.kimlikAyarla(http.adres(), u"tok"_s);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        std::thread kapanis([&s] {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            s.kapanisBaslat(60'000);   // süre çok uzun: kesen kapanış sınırı değil, kapanışın başlamış olması
        });
        QElapsedTimer sure;
        sure.start();
        s.planlariYenile(true);
        kapanis.join();
        QTRY_COMPARE_WITH_TIMEOUT(http.istekler().size(), qsizetype(1), 2000);
        QVERIFY2(sure.elapsed() < 3000, qPrintable(QString::number(sure.elapsed())));
    }

    // Plan verisi: planlar, plan_gunu_ozeti ve bütün cihazların okuma_kaydi süreleri (tarih başına toplam). Yerel
    // oturum yazımı ve uzaktan gelen okuma kaydı yeni plan verisi yayar.
    void plan_verisi_okuma_kaydi_toplar()
    {
        QTemporaryDir dizin;
        qint64 saat = QDateTime::currentMSecsSinceEpoch();   // Hlc duvar saatini kullanır (sunucu hlc_future demesin)
        SahteEsitlemeSunucusu esitleme([&saat] { return saat; });
        SahtePlanSunucusu planSunucusu(KULLANICI);
        planSunucusu.manifestAyarla(fikstur().liste(u"tek100"_s).value(u"kutu"_s).toString());
        const QJsonObject p = fikstur().plan(u"sozler@1"_s);
        planSunucusu.planKoy(P_SOZLER, 1, p.value(u"kutu"_s).toString());
        VeriServisi s;
        s.saatAyarla([&saat] { return saat; });
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        s.planSunucusuFabrikasiAyarla([&](const QUrl&, const QString&) { return planSunucusu.istemci(); });
        s.bolumUzunluguAyarla(fiksturUzunlugu);
        s.yoneticiNoktasiAyarla(fikstur().yonetici);
        s.sirDeposuFabrikasiAyarla([](const QString& veriDizini) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(veriDizini).filePath(u"sirlar.json"_s));
        });
        QVERIFY(DosyaSirDeposu(dizin.filePath(u"sirlar.json"_s)).yaz(HesapDeposu::OZEL_ANAHTAR, fikstur().ozelDer));
        QSignalSpy veri(&s, &VeriServisi::planVerisi);
        s.baslat(dizin.path());
        Depo& depo = *s.depo();
        const QDate gun(2026, 12, 1), dun(2026, 11, 30);
        const QString telefon = Hlc::bicim(saat - 5000, 0, u"telefon01"_s);
        QCOMPARE(depo.uzaktanUygula({u"okuma_kaydi"_s, SOZLER + u":2026-12-01:telefon01"_s,
                                     QJsonObject{{u"duration"_s, 120'000}, {u"startTime"_s, 1}, {u"endTime"_s, 2}},
                                     telefon, false, 1}),
                 Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.uzaktanUygula({u"okuma_kaydi"_s, MEKTUBAT + u":2026-12-01:telefon02"_s,
                                     QJsonObject{{u"duration"_s, u"30000"_s}}, telefon, false, 2}),
                 Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.uzaktanUygula({u"okuma_kaydi"_s, SOZLER + u":2026-11-30:telefon01"_s,
                                     QJsonObject{{u"duration"_s, 1000}}, telefon, false, 3}),
                 Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.uzaktanUygula({u"okuma_kaydi"_s, SOZLER + u":2026-11-29:telefon01"_s, std::nullopt, telefon,
                                     true, 4}),
                 Depo::Uygulama::Uygulandi);   // silinmiş: sayılmaz
        QCOMPARE(depo.uzaktanUygula({u"okuma_kaydi"_s, u"bozuk-anahtar"_s, QJsonObject{{u"duration"_s, 5}}, telefon,
                                     false, 5}),
                 Depo::Uygulama::Uygulandi);   // tarihsiz: sayılmaz
        QCOMPARE(depo.uzaktanUygula({u"plan_gunu_ozeti"_s, u"2026-11-30"_s,
                                     QJsonObject{{u"growth"_s, 0.4}, {u"complete"_s, false},
                                                 {u"hasAssignment"_s, true}, {u"booksJson"_s, u"[]"_s}},
                                     telefon, false, 6}),
                 Depo::Uygulama::Uygulandi);
        QCOMPARE(depo.uzaktanUygula({u"plan_gunu_ozeti"_s, u"2026-11-29"_s, QJsonObject{{u"complete"_s, true}},
                                     telefon, false, 7}),
                 Depo::Uygulama::Uygulandi);

        const PlanVerisi v = planVerisiKur(depo);
        QVERIFY(v.planlar.isEmpty());
        QCOMPARE(v.okumaSureleri.size(), 2);
        QCOMPARE(v.okumaSureleri.value(gun), 150'000);
        QCOMPARE(v.okumaSureleri.value(dun), 1'000);
        QCOMPARE(v.gunOzetleri.size(), 2);
        QCOMPARE(v.gunOzetleri.value(dun).buyume, 0.4);
        QVERIFY(!v.gunOzetleri.value(dun).tamam);
        QVERIFY(v.gunOzetleri.value(QDate(2026, 11, 29)).tamam);
        QCOMPARE(v.gunOzetleri.value(QDate(2026, 11, 29)).buyume, 0.0);

        // Yerel oturum (bu cihaz) → plan verisi, aynı tarihin toplamına eklenir.
        veri.clear();
        const qint64 son = QDateTime(gun, QTime(10, 0)).toMSecsSinceEpoch();
        s.oturumYaz(SOZLER, son - 60'000, son, -1, -1);
        QCOMPARE(veri.size(), 1);
        QCOMPARE(veri.last().at(0).value<PlanVerisi>().okumaSureleri.value(gun), 210'000);

        // Uzaktan okuma kaydı (eşitleme) → plan verisi.
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, KULLANICI);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        s.onayVer();
        esitleme.telefonYazar(u"okuma_kaydi"_s, SOZLER + u":2026-12-01:telefon03"_s,
                              QJsonObject{{u"duration"_s, 40'000}}, Hlc::bicim(saat, 0, u"telefon03"_s));
        veri.clear();
        s.esitle(u"sinama"_s);
        QVERIFY(!veri.isEmpty());
        const PlanVerisi son2 = veri.last().at(0).value<PlanVerisi>();
        QCOMPARE(son2.okumaSureleri.value(gun), 250'000);
        // Aynı esitle'nin sonunda planlar da alındı (ilk deneme): plan verisinde plan var.
        QCOMPARE(son2.planlar.size(), 1);
        QCOMPARE(son2.planlar[0].planId, P_SOZLER);
    }
};

QTEST_GUILESS_MAIN(TstPlanAlici)
#include "tst_plan_alici.moc"
