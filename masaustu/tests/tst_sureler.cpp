// Okuma süresi sayacı ve gün dosyası (kayıt planı Görev 9). Telefonla ortak örnekler e2e/src/test/resources/sure-ornekleri.json
// (Kotlin SureSayaciTest aynı dosyayı koşar); öbür sınamalar SureSayaciTest.kt ve SureDeposuTest.kt'nin karşılığıdır.

#include "cekirdek/okuma/SureDeposu.h"
#include "cekirdek/okuma/SureSayaci.h"
#include "cekirdek/plan/Muhur.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>

#include <memory>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString BEN = u"KK-0001"_s;
const QString BUGUN = u"2026-12-24"_s;

qint64 an(const char* iso)
{
    return QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate).toMSecsSinceEpoch();
}

SureParcasi sayfaSuresi(int no, qint64 ms = 5000, const QString& gun = BUGUN, const QString& kitap = u"herkul:a"_s)
{
    return SayfaSuresi{gun, {kitap, 0, no}, ms};
}

SureParcasi maddeSuresi(const QString& kimlik, qint64 ms = 5000, const QString& baslik = u"MADDE"_s)
{
    return MaddeSuresi{BUGUN, kimlik, baslik, ms, true};
}

QJsonObject json(const BekleyenGun& b) { return QJsonDocument::fromJson(b.metin).object(); }

// Basılı sayfa → ms (bütün kitaplar).
QMap<int, qint64> sayfaSureleri(const BekleyenGun& b)
{
    QMap<int, qint64> s;
    for (const QJsonValue& k : json(b).value("sayfalar"_L1).toArray()) {
        for (const QJsonValue& p : k.toObject().value("p"_L1).toArray())
            s.insert(p.toArray().at(1).toInt(), p.toArray().at(2).toInteger());
    }
    return s;
}

QByteArray dizi(const QJsonValue& v) { return QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact); }

} // namespace

namespace kelam {
// QCOMPARE düşünce parçayı yazsın.
static char* toString(const SureParcasi& p)
{
    QString m;
    if (const auto* s = std::get_if<SayfaSuresi>(&p))
        m = u"%1 %2/%3/%4 %5"_s.arg(s->gun, s->yer.kitap).arg(s->yer.bolum).arg(s->yer.sayfa).arg(s->ms);
    else if (const auto* d = std::get_if<MaddeSuresi>(&p))
        m = u"%1 %2 (%3) %4 %5"_s.arg(d->gun, d->kimlik, d->baslik).arg(d->ms).arg(d->yeniBakis);
    return qstrdup(qPrintable(m));
}
} // namespace kelam

class TstSureler : public QObject {
    Q_OBJECT

    // --- Sayaç (saat: an_, UTC) ---
    qint64 an_ = 0;
    QList<SureParcasi> gelen_;
    std::unique_ptr<SureSayaci> sayac_;
    const SayfaYeri yer_{u"herkul:a"_s, 0, 1};

    static SureParcasi sayfa(const SayfaYeri& yer, qint64 ms) { return SayfaSuresi{u"1970-01-01"_s, yer, ms}; }
    static SureParcasi parca(const QString& kimlik, qint64 ms, bool yeni = true)
    {
        return MaddeSuresi{u"1970-01-01"_s, kimlik, kimlik.toUpper(), ms, yeni};
    }
    void obek(const QStringList& kimlikler)
    {
        QList<TdvMaddesi> m;
        for (const QString& k : kimlikler)
            m << TdvMaddesi{k, k.toUpper()};
        sayac_->maddeler(m);
    }

    // --- Depo ---
    std::unique_ptr<QTemporaryDir> gecici_;
    QString dizin_;
    qint64 simdi_ = 0;
    qint64 tekduze_ = 0;
    std::shared_ptr<ArkaYazici> yazici_;

    std::unique_ptr<SureDeposu> depo(const QString& dizin = {})
    {
        return std::make_unique<SureDeposu>(
            dizin.isEmpty() ? dizin_ : dizin, [this] { return simdi_; }, [] { return QTimeZone(QTimeZone::UTC); },
            [this] { return tekduze_; }, yazici_);
    }
    static void yaz(SureDeposu& d, const QList<SureParcasi>& parcalar, const QString& hesap = BEN)
    {
        for (const SureParcasi& p : parcalar)
            d.ekle(hesap, p);
        d.kaydet(true);
    }
    static BekleyenGun tek(const QList<BekleyenGun>& b) { return b.size() == 1 ? b.first() : BekleyenGun{}; }
    QStringList dosyalar() const { return QDir(dizin_).entryList(QDir::Files | QDir::Hidden, QDir::Name); }
    void dosyaYaz(const QString& ad, const QByteArray& icerik) const
    {
        QVERIFY(QDir().mkpath(dizin_));
        QFile f(QDir(dizin_).filePath(ad));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(icerik);
    }

private slots:
    void init()
    {
        an_ = 0;
        gelen_.clear();
        sayac_ = std::make_unique<SureSayaci>([this] { return an_; }, [this] { return an_; },
                                              [] { return QTimeZone(QTimeZone::UTC); },
                                              [this](const SureParcasi& p) { gelen_ << p; });
        gecici_ = std::make_unique<QTemporaryDir>();
        QVERIFY(gecici_->isValid());
        dizin_ = gecici_->filePath(u"kayit"_s);
        simdi_ = an("2026-12-24T10:00:00Z");
        tekduze_ = 0;
        yazici_ = std::make_shared<ArkaYazici>();
    }

    // Ortak örnekler: olaylar gerçek depodan geçer, sonuç gün dosyasıdır.
    void ortak_ornekler_data()
    {
        QTest::addColumn<QJsonObject>("ornek");
        QFile f(qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/e2e/src/test/resources/sure-ornekleri.json"_s);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
        const QJsonArray ornekler = QJsonDocument::fromJson(f.readAll()).object().value("ornekler"_L1).toArray();
        QVERIFY(ornekler.size() >= 21);
        for (const QJsonValue& o : ornekler)
            QTest::newRow(qPrintable(o.toObject().value("ad"_L1).toString())) << o.toObject();
    }
    void ortak_ornekler()
    {
        QFETCH(QJsonObject, ornek);
        const QTimeZone bolge(ornek.value("bolge"_L1).toString().toLatin1());
        QVERIFY(bolge.isValid());
        const qint64 bas = QDateTime::fromString(ornek.value("duvar"_L1).toString(), Qt::ISODate).toMSecsSinceEpoch();
        QVERIFY(bas > 0);
        qint64 gecen = 0, kayma = 0;
        const auto duvar = [&] { return bas + gecen + kayma; };
        SureDeposu depo(dizin_, duvar, [&] { return bolge; }, [&] { return gecen; });
        SureSayaci sayac([&] { return gecen; }, duvar, [&] { return bolge; },
                         [&](const SureParcasi& p) { depo.ekle(BEN, p); });
        for (const QJsonValue& olay : ornek.value("olaylar"_L1).toArray()) {
            const QJsonArray e = olay.toArray();
            gecen = e.at(0).toInteger();
            const QString tur = e.at(1).toString();
            if (tur == "sayfa"_L1) {
                QList<SayfaYeri> yerler;
                for (const QJsonValue& y : e.at(2).toArray())
                    yerler << SayfaYeri{y.toArray().at(0).toString(), y.toArray().at(1).toInt(), y.toArray().at(2).toInt()};
                sayac.sayfa(yerler);
            } else if (tur == "birak"_L1) {
                sayac.sayfayiBirak();
            } else if (tur == "madde"_L1) {
                sayac.madde(e.at(2).toString(), e.at(3).toString(), e.at(4).toBool());
            } else if (tur == "maddeBirak"_L1) {
                sayac.maddeyiBirak();
            } else if (tur == "etkinlik"_L1) {
                sayac.etkinlik();
            } else if (tur == "ses"_L1) {
                sayac.sesliOkuma(e.at(2).toBool());
            } else if (tur == "saat"_L1) {
                kayma += e.at(2).toInteger();
            } else {
                QFAIL(qPrintable(u"bilinmeyen olay "_s + tur));
            }
        }
        depo.kaydet(true);
        const QJsonObject beklenen = ornek.value("beklenen"_L1).toObject();
        const QList<BekleyenGun> gunler = depo.bekleyenler(BEN);
        QStringList adlar;
        for (const BekleyenGun& g : gunler)
            adlar << g.gun;
        QCOMPARE(adlar, beklenen.keys());
        for (const BekleyenGun& g : gunler) {
            const QJsonObject b = beklenen.value(g.gun).toObject(), d = json(g);
            QCOMPARE(d.value("gun"_L1).toString(), g.gun);
            QCOMPARE(dizi(d.value("sayfalar"_L1)), dizi(b.value("sayfalar"_L1)));
            QCOMPARE(dizi(d.value("tdv"_L1)), dizi(b.value("tdv"_L1)));
            QCOMPARE(d.value("diger"_L1).toInteger(-1), b.value("diger"_L1).toInteger(-2));
        }
    }

    // ---- Sayaç ----

    void ekranda_sayfa_yokken_olaylar_bostur()
    {
        sayac_->etkinlik();
        sayac_->sayfayiBirak();
        sayac_->maddeyiBirak();
        an_ = 10'000;
        sayac_->sayfa({});
        sayac_->sesliOkuma(false);
        QCOMPARE(gelen_, QList<SureParcasi>());
    }

    void bos_sayfa_listesi_oncekini_birakir()
    {
        sayac_->sayfa({yer_});
        an_ = 4'000;
        sayac_->sayfa({});   // numarasız sayfaya geçildi
        an_ = 60'000;
        sayac_->sayfayiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({sayfa(yer_, 4'000)}));
    }

    void madde_acikken_degisen_sayfa_bekler()
    {
        const SayfaYeri sonraki{u"herkul:a"_s, 0, 2};
        sayac_->sayfa({yer_});
        an_ = 5'000;
        sayac_->madde(u"ihlas"_s, u"İHLÂS"_s);
        an_ = 10'000;
        sayac_->sayfa({sonraki});
        an_ = 20'000;
        sayac_->maddeyiBirak();
        an_ = 24'000;
        sayac_->sayfayiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({sayfa(yer_, 5'000),
                                             MaddeSuresi{u"1970-01-01"_s, u"ihlas"_s, u"İHLÂS"_s, 15'000, true},
                                             sayfa(sonraki, 4'000)}));
    }

    // Öbek penceresinde birkaç maddenin TDV metni birlikte durur: süre eşit bölünür, toplam gerçek süredir.
    void birlikte_gorunen_maddeler_sureyi_paylasir()
    {
        sayac_->sayfa({yer_});
        an_ = 5'000;
        obek({u"a"_s, u"b"_s, u"c"_s});
        an_ = 15'000;
        sayac_->maddeyiBirak();
        an_ = 20'000;
        sayac_->sayfayiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({parca(u"a"_s, 3'334), parca(u"b"_s, 3'333), parca(u"c"_s, 3'333), sayfa(yer_, 10'000)}));
    }

    // Parçalar tek tek gelir: ekranda kalan maddenin bakışı sürer, sayısı artmaz.
    void sonradan_gelen_parca_oncekinin_bakisini_bolmez()
    {
        obek({u"a"_s});
        an_ = 4'000;
        obek({u"a"_s, u"b"_s});
        an_ = 5'000;
        obek({u"a"_s, u"b"_s});
        an_ = 10'000;
        sayac_->maddeyiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({parca(u"a"_s, 7'000), parca(u"b"_s, 3'000)}));
    }

    // Alt sınıra maddenin ekranda kaldığı süreyle bakılır, payıyla değil.
    void paylasilan_sure_alt_siniri_yukseltmez()
    {
        obek({u"a"_s, u"b"_s});
        an_ = 999;
        sayac_->maddeyiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>());
        obek({u"a"_s, u"b"_s});
        an_ += 1'200;
        sayac_->maddeyiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({parca(u"a"_s, 600), parca(u"b"_s, 600)}));
    }

    void obekten_buyuk_pencereye_gecis_ayni_bakistir()
    {
        obek({u"a"_s, u"b"_s});
        an_ = 4'000;
        sayac_->maddeyiBirak();
        an_ = 5'000;
        sayac_->madde(u"b"_s, u"B"_s, true);
        an_ = 8'000;
        sayac_->maddeyiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({parca(u"a"_s, 2'000), parca(u"b"_s, 2'000), parca(u"b"_s, 3'000, false)}));
    }

    void bos_madde_listesi_birakmaktir()
    {
        obek({u"a"_s});
        an_ = 4'000;
        obek({});
        an_ = 9'000;
        sayac_->maddeyiBirak();
        QCOMPARE(gelen_, QList<SureParcasi>({parca(u"a"_s, 4'000)}));
    }

    // Bedel: ana iş parçacığında sayfa başına ortalama 0,1 ms altı ve hiç disk yazımı yok.
    void on_bin_sayfa_degisimi_ucuzdur()
    {
        SureDeposu d(dizin_);
        qint64 gecen = 0;
        SureSayaci s([&] { return gecen; }, [&] { return 1'766'563'200'000 + gecen; },
                     [] { return QTimeZone(QTimeZone::LocalTime); }, [&](const SureParcasi& p) { d.ekle(BEN, p); });
        QElapsedTimer sure;
        sure.start();
        for (int i = 0; i < 10'000; ++i) {
            gecen += 5'000;
            s.sayfa({{u"herkul:a"_s, i / 40, i}});
        }
        const double ortalamaMs = double(sure.nsecsElapsed()) / 10'000 / 1e6;
        QVERIFY2(ortalamaMs < 0.1, qPrintable(u"ortalama %1 ms"_s.arg(ortalamaMs)));
        QVERIFY(!QDir(dizin_).exists());
    }

    // ---- Depo ----

    void dosya_bicimi()
    {
        yaz(*depo(), {sayfaSuresi(41), sayfaSuresi(41, 2'000), maddeSuresi(u"ihlas"_s, 42'000, u"İHLÂS"_s)});
        const BekleyenGun b = tek(depo()->bekleyenler(BEN));
        QVERIFY2(QRegularExpression(u"^[A-Za-z0-9]{6}$"_s).match(b.parca).hasMatch(), qPrintable(b.parca));
        QCOMPARE(dosyalar(), QStringList(u"sure-%1-%2.json"_s.arg(BUGUN, b.parca)));
        const QString beklenen =
            uR"({"surum":1,"hesap":"KK-0001","gun":"2026-12-24","parca":"%1","sira":1,"gonderilen":0,"sayfalar":[{"k":"herkul:a","p":[[0,41,7000,2]]}],"tdv":[{"m":"ihlas","b":"İHLÂS","ms":42000,"n":1}],"diger":0})"_s;
        QCOMPARE(json(b), QJsonDocument::fromJson(beklenen.arg(b.parca).toUtf8()).object());
        QCOMPARE(b.sira, 1);
        // Bakılan kelimeler açık metindir: dosyayı yalnız sahibi okur.
        const auto baskasi = QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther;
        QVERIFY(!(QFile::permissions(QDir(dizin_).filePath(dosyalar().first())) & baskasi));
    }

    // Yazıcı durdurulmuşken ekle ve kaydet bekletmez ve diske dokunmaz: yazan çağıran (GUI iş parçacığı) değildir.
    void cagiran_diske_yazmaz()
    {
        QSemaphore ac;
        yazici_->gonder([&] { ac.acquire(); });
        const auto d = depo();
        for (int i = 1; i <= 100; ++i) {
            d->ekle(BEN, sayfaSuresi(i));
            d->kaydet(true);
        }
        const bool dizinVar = QDir(dizin_).exists();
        ac.release();
        QVERIFY(!dizinVar);
        QCOMPARE(sayfaSureleri(tek(d->bekleyenler(BEN))).size(), 100);
    }

    void altmis_saniye_dolmadan_yazilmaz()
    {
        const auto d = depo();
        d->kaydet(false);
        yazici_->bekle([] {});
        QVERIFY2(!QDir(dizin_).exists(), "yazacak bir şey yok");
        d->ekle(BEN, sayfaSuresi(1));
        d->kaydet(false);
        QCOMPARE(tek(d->bekleyenler(BEN)).sira, 1);
        d->ekle(BEN, sayfaSuresi(2));
        tekduze_ += 59'999;
        d->kaydet(false);
        QCOMPARE(tek(d->bekleyenler(BEN)).sira, 1);
        tekduze_ += 1;
        d->kaydet(false);
        const BekleyenGun b = tek(d->bekleyenler(BEN));
        QCOMPARE(b.sira, 2);
        QCOMPARE(sayfaSureleri(b).keys(), QList<int>({1, 2}));
        tekduze_ += 600'000;
        d->kaydet(true);
        QCOMPARE(tek(d->bekleyenler(BEN)).sira, 2);   // yenisi yokken yazılmaz
    }

    void sonraki_acilis_ayni_parcayi_surdurur()
    {
        yaz(*depo(), {sayfaSuresi(1)});
        const BekleyenGun ilk = tek(depo()->bekleyenler(BEN));
        yaz(*depo(), {sayfaSuresi(1), sayfaSuresi(2)});
        const BekleyenGun b = tek(depo()->bekleyenler(BEN));
        QCOMPARE(b.parca, ilk.parca);
        QCOMPARE(b.sira, 2);
        QCOMPARE(sayfaSureleri(b), (QMap<int, qint64>{{1, 10'000}, {2, 5'000}}));
    }

    void bozuk_dosya_atilir_yeni_parca_acilir_data()
    {
        QTest::addColumn<QByteArray>("bozuk");
        QTest::newRow("yarim") << QByteArray("{\"surum\":1,\"hes");   // ham dizgide tek sayıda tırnak moc'u şaşırtır
        QTest::newRow("bos") << QByteArray();
        QTest::newRow("dizi") << QByteArray("[]");
        const QString kalip =
            uR"({"surum":%1,"hesap":"KK-0001","gun":"2026-12-24","parca":"%2","sira":3,"gonderilen":0,"sayfalar":[%3],"tdv":[],"diger":0})"_s;
        QTest::newRow("eksik satir") << kalip.arg(u"1"_s, u"abc123"_s, uR"({"k":"a","p":[[1]]})"_s).toUtf8();
        QTest::newRow("adi tutmuyor") << kalip.arg(u"1"_s, u"baska1"_s, QString()).toUtf8();
        QTest::newRow("ileri surum") << kalip.arg(u"2"_s, u"abc123"_s, QString()).toUtf8();
    }
    void bozuk_dosya_atilir_yeni_parca_acilir()
    {
        QFETCH(QByteArray, bozuk);
        dosyaYaz(u"sure-2026-12-24-abc123.json"_s, bozuk);
        yaz(*depo(), {sayfaSuresi(1)});
        const BekleyenGun b = tek(depo()->bekleyenler(BEN));
        QVERIFY(!b.parca.isEmpty() && b.parca != u"abc123"_s);
        QCOMPARE(b.sira, 1);
        QCOMPARE(dosyalar().size(), 1);
    }

    // Veri temizliği ya da yeniden kurulum: sunucudaki eski parça ezilmesin diye yeni parça (Review Focus 2).
    void silden_sonra_yeni_parca_acilir()
    {
        const auto d = depo();
        yaz(*d, {sayfaSuresi(1)});
        const QString eski = tek(d->bekleyenler(BEN)).parca;
        dosyaYaz(u"hata.jsonl"_s, "{}");
        QVERIFY(SureDeposu::dosyaVar(dizin_));
        d->ekle(BEN, sayfaSuresi(2));   // daha yazılmamış süre de gider
        d->sil(BEN);
        QCOMPARE(dosyalar(), QStringList(u"hata.jsonl"_s));
        QVERIFY(!SureDeposu::dosyaVar(dizin_));
        d->kaydet(true);
        QCOMPARE(d->bekleyenler(BEN), QList<BekleyenGun>());
        yaz(*d, {sayfaSuresi(3)});
        const BekleyenGun b = tek(d->bekleyenler(BEN));
        QVERIFY(!b.parca.isEmpty() && b.parca != eski);
        QCOMPARE(sayfaSureleri(b).keys(), QList<int>({3}));
    }

    // Yanıt kaybolursa aynı kutu yeniden gider; gönderim sürerken gelen süre işaretten sonra da bekler (Review Focus 1).
    void gonderim_surerken_gelen_sure_bekler()
    {
        const auto d = depo();
        yaz(*d, {sayfaSuresi(1)});
        const BekleyenGun giden = tek(d->bekleyenler(BEN));
        QCOMPARE(tek(d->bekleyenler(BEN)), giden);
        yaz(*d, {sayfaSuresi(2)});
        d->gonderildi(giden.gun, giden.parca, giden.sira);
        const BekleyenGun b = tek(d->bekleyenler(BEN));
        QCOMPARE(b.parca, giden.parca);
        QCOMPARE(b.sira, 2);
        QCOMPARE(sayfaSureleri(b).keys(), QList<int>({1, 2}));   // günün tamamı gider
        d->gonderildi(b.gun, b.parca, b.sira);
        d->gonderildi(giden.gun, giden.parca, giden.sira);   // geç gelen eski yanıt işareti geri almaz
        QCOMPARE(d->bekleyenler(BEN), QList<BekleyenGun>());
        QCOMPARE(dosyalar().size(), 1);   // süren günün dosyası durur
        QCOMPARE(depo()->bekleyenler(BEN), QList<BekleyenGun>());
    }

    void biten_ve_gonderilen_gun_silinir()
    {
        const auto d = depo();
        yaz(*d, {sayfaSuresi(1, 5'000, u"2026-12-23"_s), sayfaSuresi(2)});
        const QList<BekleyenGun> b = d->bekleyenler(BEN);
        QCOMPARE(b.size(), 2);
        QCOMPARE(b.at(0).gun, u"2026-12-23"_s);
        QCOMPARE(b.at(1).gun, BUGUN);
        d->gonderildi(b.at(0).gun, b.at(0).parca, b.at(0).sira);
        d->gonderildi(b.at(1).gun, b.at(1).parca, b.at(1).sira);
        QCOMPARE(dosyalar(), QStringList(u"sure-%1-%2.json"_s.arg(BUGUN, b.at(1).parca)));
        simdi_ = an("2026-12-24T19:00:00Z");   // okuma günü döndü
        d->bekleyenler(BEN);
        QCOMPARE(dosyalar(), QStringList());
    }

    void gonderilemeyen_otuz_gun_bekler()
    {
        const QDate g = QDate::fromString(BUGUN, Qt::ISODate);
        const QString otuz = g.addDays(-30).toString(Qt::ISODate);
        yaz(*depo(), {sayfaSuresi(1, 5'000, g.addDays(-31).toString(Qt::ISODate)), sayfaSuresi(2, 5'000, otuz)});
        QCOMPARE(tek(depo()->bekleyenler(BEN)).gun, otuz);
        QCOMPARE(dosyalar().size(), 1);
    }

    // Gönderim hiç yapılamasa da (sunucu eski) yeni süreçteki ilk yazım eskiyi ve yarım kalmış geçici dosyayı siler.
    void ilk_yazim_eskiyi_siler()
    {
        yaz(*depo(), {sayfaSuresi(1)});
        yazici_->bekle([] {});
        dosyaYaz(u"sure-2026-12-24-abc123.json.Xy12Zq"_s, "{");
        simdi_ += 31LL * 24 * 60 * 60 * 1000;
        const QString yeniGun = QDate::fromString(BUGUN, Qt::ISODate).addDays(31).toString(Qt::ISODate);
        yaz(*depo(), {sayfaSuresi(2, 5'000, yeniGun)});
        yazici_->bekle([] {});
        QCOMPARE(dosyalar().size(), 1);
        QVERIFY(dosyalar().first().startsWith(u"sure-%1-"_s.arg(yeniGun)));
    }

    void obur_hesabin_dosyasi_donmez_ve_karismaz()
    {
        const auto d = depo();
        yaz(*d, {sayfaSuresi(1)});
        yaz(*d, {sayfaSuresi(2)}, u"KK-0002"_s);
        QCOMPARE(sayfaSureleri(tek(d->bekleyenler(BEN))).keys(), QList<int>({1}));
        QCOMPARE(sayfaSureleri(tek(d->bekleyenler(u"KK-0002"_s))).keys(), QList<int>({2}));
        QCOMPARE(d->bekleyenler(u"KK-0003"_s), QList<BekleyenGun>());
    }

    // Seçim hesabındır: birinin izni geri alması öbürünün bekleyen günlerine (dosyada ya da bellekte) dokunmaz.
    void sil_yalniz_o_hesabin_surelerini_siler()
    {
        const auto d = depo();
        yaz(*d, {sayfaSuresi(1)});
        yaz(*d, {sayfaSuresi(2)}, u"KK-0002"_s);
        d->ekle(BEN, sayfaSuresi(3));
        d->ekle(u"KK-0002"_s, sayfaSuresi(4));
        d->sil(BEN);
        d->kaydet(true);
        QCOMPARE(d->bekleyenler(BEN), QList<BekleyenGun>());
        QCOMPARE(sayfaSureleri(tek(d->bekleyenler(u"KK-0002"_s))).keys(), QList<int>({2, 4}));
    }

    // 601. sayfa ve 301. madde: Kotlin'de de yalnız kendi sınamasında (ortak örneklerde yok).
    void gunluk_sinirdan_fazlasi_digere_eklenir()
    {
        const auto d = depo();
        for (int i = 1; i <= 601; ++i) {
            d->ekle(BEN, sayfaSuresi(i, 3'000));
            if (i == 300)
                d->kaydet(true);
        }
        for (int i = 1; i <= 301; ++i)
            d->ekle(BEN, maddeSuresi(u"m%1"_s.arg(i), 4'000));
        d->ekle(BEN, maddeSuresi(u"m7"_s, 1'000));
        d->ekle(BEN, sayfaSuresi(5, 1'000));   // var olan satır sınırdan etkilenmez
        d->kaydet(true);
        const BekleyenGun b = tek(d->bekleyenler(BEN));
        QCOMPARE(sayfaSureleri(b).size(), 600);
        QCOMPARE(sayfaSureleri(b).value(5), 4'000);
        const QJsonArray tdv = json(b).value("tdv"_L1).toArray();
        QCOMPARE(tdv.size(), 300);
        QCOMPARE(tdv.at(6).toObject().value("ms"_L1).toInteger(), 5'000);
        QCOMPARE(json(b).value("diger"_L1).toInteger(), 7'000);
    }

    // Düz metin 60 KB'ı aşarsa en kısa süreli maddeler "diğer"e katılır: sunucu 64 KB'den büyük kutuyu reddeder, reddedilen
    // gün 30 gün boyunca boşuna gönderilirdi. Toplam süre değişmez.
    void en_dolu_gunun_kutusu_altmis_dort_kb_altindadir()
    {
        const auto d = depo();
        for (int i = 1; i <= 700; ++i) {
            const QString kitap = u"herkul:risale:%1-%2"_s.arg(u"uzun"_s.repeated(5)).arg(i % 40);
            d->ekle(BEN, SayfaSuresi{BUGUN, {kitap, 100 + i % 60, 1000 + i}, 80'000'000});
        }
        qint64 maddeToplami = 0;
        for (int i = 1; i <= 300; ++i) {
            maddeToplami += 1'000'000 + i;
            d->ekle(BEN, maddeSuresi(u"uzun-kimlik-"_s.repeated(5) + QString::number(i), 1'000'000 + i, u"ŞÜÇĞİÖ"_s.repeated(10)));
        }
        d->kaydet(true);
        const BekleyenGun b = tek(d->bekleyenler(BEN));
        QVERIFY2(b.metin.size() >= 55'000 && b.metin.size() <= 60'000, qPrintable(QString::number(b.metin.size())));
        // Alıcı: P-256'nın üreteç noktası (geçerli bir açık anahtar yeter).
        const QByteArray alici = QByteArray::fromHex("046b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296"
                                                     "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5");
        const std::optional<QString> kutu = muhur::kutuMuhurle(alici, b.metin, u"sureler:"_s + BEN);
        QVERIFY(kutu);
        QVERIFY(QByteArray::fromBase64(kutu->toLatin1()).size() <= 64 * 1024);
        QList<qint64> tdv;
        for (const QJsonValue& m : json(b).value("tdv"_L1).toArray())
            tdv << m.toObject().value("ms"_L1).toInteger();
        QList<qint64> enUzunlar;
        for (qsizetype i = 301 - tdv.size(); i <= 300; ++i)
            enUzunlar << 1'000'000 + i;
        QCOMPARE(tdv, enUzunlar);
        qint64 toplam = json(b).value("diger"_L1).toInteger();
        for (qint64 ms : tdv)
            toplam += ms;
        for (qint64 ms : sayfaSureleri(b))
            toplam += ms;
        QCOMPARE(toplam, 700 * 80'000'000LL + maddeToplami);
    }

    void yazilamayan_sure_kaybolmaz()
    {
        const QString engel = gecici_->filePath(u"engel"_s);
        QFile f(engel);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        const auto d = depo(engel + u"/kayit"_s);
        yaz(*d, {sayfaSuresi(1)});
        QCOMPARE(d->bekleyenler(BEN), QList<BekleyenGun>());
        QVERIFY(QFile::remove(engel));
        yaz(*d, {sayfaSuresi(1)});
        QCOMPARE(sayfaSureleri(tek(d->bekleyenler(BEN))), (QMap<int, qint64>{{1, 10'000}}));
    }

    // Program kapanırken sıradaki yazım bitirilir.
    void kapanista_siradaki_yazim_biter()
    {
        yazici_.reset();
        {
            SureDeposu d(dizin_, [this] { return simdi_; }, [] { return QTimeZone(QTimeZone::UTC); });
            yaz(d, {sayfaSuresi(1)});
        }
        QCOMPARE(dosyalar().size(), 1);
    }
};

QTEST_GUILESS_MAIN(TstSureler)
#include "tst_sureler.moc"
