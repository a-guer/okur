// Kelime türü ve Lügat koleksiyonu, GERÇEK motor (LocalOnly; Aşama 2 Görev 4). Servisin alan hazırlığı Kelime türünü ve kelime
// özelliklerini bir kez açar (ikinci girişte sayılar aynı). Lügat bir kez açılır, görünümleri bir kez kurulur (kullanıcı silerse
// yeniden kurulmaz; kurulum yarıda kaldıysa sonraki hazırlık kurar), üyeler tekrarsız eklenir, çift Lügat en eskide birleşir ve
// fazla arşivlenir; kullanıcının görünüm eklediği fazla arşivlenmez. Düzeltme 1: kullanıcının arşivlediği Lügat'ın yerine yenisi
// açılmaz (saklanan kimlik silinmiş cihazda da: arşivliler ayrıca aranır), geri alınınca sürer; arşivli üyeli fazla birleşir;
// koleksiyon açma Idempotency-Key'i tanır. Her Lügat sınaması kendi alanında. KELAM_ANYTYPE_MOTORU yoksa QSKIP.

#include <QtTest>

#include "arayuz/AnytypeServisi.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/SirDeposu.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutex>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

QString motorYolu() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }
QString kodla(const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }

struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;
    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
    }
    ~Calisan()
    {
        AnytypeServisi* s = servis.release();
        s->kapanisIste();
        QObject::connect(&is, &QThread::finished, s, &QObject::deleteLater);
        QObject::connect(s, &AnytypeServisi::kapatildi, &is, &QThread::quit, Qt::DirectConnection);
        QMetaObject::invokeMethod(s, &AnytypeServisi::kapat, Qt::QueuedConnection);
        is.wait();
    }
};

// Alanın tür ve özellik anahtarları (servisin iş parçacığında, motorla).
struct Sema {
    QMutex kilit;
    QStringList turler, ozellikler;
    bool bitti = false;
};

}  // namespace

class TstAnytypeLugatMotor : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    std::unique_ptr<Depo> m_depo;
    QString m_alan;
    int m_alanSayisi = 0;

    // Lügat sınamaları için ortak motor (ilk istenişte); her sınamanın alanı ve Depo'su ayrı.
    bool motoruAc()
    {
        if (m_i) return true;
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString hata, ifade;
        if (!m_i->baslat({motorYolu(), m_dizin->path(), std::chrono::seconds(30)}, &hata)
            || !m_i->hesapOlustur(u"Okur Lügat"_s, AgKipi::YalnizYerel, &ifade, &hata)) {
            qWarning() << "motor açılamadı:" << hata;
            m_i->kapat();   // m8: yarım açılış sonraki sınamalara bozuk motor bırakmasın
            m_i.reset();
            return false;
        }
        return true;
    }

    // Yeni bir "Kitaplar" alanı ve Okur'un kelime şeması (servisin açtığının aynısı).
    bool yeniAlan()
    {
        if (!motoruAc()) return false;
        QString hata;
        m_alan = m_i->alanOlustur(u"Kitaplar"_s, &hata);
        if (m_alan.isEmpty()) return false;
        QJsonArray tanimlar;
        for (const auto& [anahtar, bicim] : {std::pair{u"okur_kelime_anahtari"_s, u"text"_s}, {u"okur_tdv_listesi"_s, u"checkbox"_s},
                 {u"okur_favori"_s, u"checkbox"_s}, {u"okur_ilk_bakis"_s, u"date"_s}, {u"okur_son_bakis"_s, u"date"_s},
                 {u"okur_bakis_sayisi"_s, u"number"_s}, {u"okur_lugat"_s, u"checkbox"_s}, {u"okur_lugat_kurulum"_s, u"number"_s}}) {
            if (m_i->ozellikOlustur(m_alan, QJsonObject{{u"key"_s, anahtar}, {u"name"_s, anahtar}, {u"format"_s, bicim}}, &hata)
                    .isEmpty()) {
                qWarning() << "ozellikOlustur:" << hata;
                return false;
            }
            if (!anahtar.startsWith(u"okur_lugat"_s)) tanimlar << QJsonObject{{u"property"_s, anahtar}};
        }
        if (m_i->turOlustur(m_alan,
                   QJsonObject{{u"name"_s, u"Kelime"_s}, {u"plural_name"_s, u"Kelimeler"_s}, {u"api_key"_s, u"okur_kelime"_s},
                       {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
                   &hata)
                .isEmpty()) {
            qWarning() << "turOlustur:" << hata;
            return false;
        }
        m_depo = std::make_unique<Depo>(m_dizin->filePath(u"kelam-%1.sqlite"_s.arg(++m_alanSayisi)));
        return m_depo->ac();
    }

    QString kelime(const QString& ad)
    {
        QString hata;
        const QString id = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kelime"_s}, {u"properties"_s, QJsonObject{{u"name"_s, ad}, {u"okur_kelime_anahtari"_s, ad}}}},
            u"okur-kelime:"_s + kodla(ad), &hata);   // Idempotency-Key: yalnız görünür ASCII
        if (id.isEmpty()) qWarning() << "nesneOlustur:" << hata;
        return id;
    }

    QJsonObject oku(const QString& id)
    {
        QString hata;
        const auto o = m_i->nesneOku(m_alan, id, &hata);
        if (!o) qWarning() << "nesneOku:" << hata;
        return o ? nesneGovdesi(*o) : QJsonObject();
    }

    // Okur'un kurmadığı bir koleksiyon ("Lügat", okur_lugat = true; görünümler kurulmamış).
    QString yalinLugat()
    {
        QString hata;
        const auto y = m_i->istek("POST", u"/v2/spaces/"_s + kodla(m_alan) + u"/collections"_s,
            QJsonObject{{u"name"_s, u"Lügat"_s}}, &hata);
        if (!y) {
            qWarning() << "collections:" << hata;
            return {};
        }
        const QString id = y->value(u"id"_s).toString();
        if (!m_i->yamala(m_alan, id,
                QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_lugat"_s, true}}}}}, &hata)) {
            qWarning() << "set_properties:" << hata;
            return {};
        }
        return id;
    }

    QStringList lugatlar()
    {
        QString hata;
        QStringList l;
        for (const QJsonValue& v : m_i->ara(m_alan, {}, u"okur_lugat = true"_s, &hata)) l << v.toObject().value(u"id"_s).toString();
        if (!hata.isEmpty()) qWarning() << "ara:" << hata;
        l.sort();
        return l;
    }

    // Arama dizini gecikmeli güncellenir: `n` sonuç görünene dek en çok 15 sn.
    bool lugatBekle(int n)
    {
        QElapsedTimer t;
        t.start();
        while (lugatlar().size() != n && t.elapsed() < 15000) QTest::qWait(250);
        return lugatlar().size() == n;
    }

    static QStringList adlar(const QJsonArray& gorunumler)
    {
        QStringList l;
        for (const QJsonValue& v : gorunumler) l << v.toObject().value(u"name"_s).toString();
        return l;
    }

    static QStringList gorunenSutunlar(const QJsonObject& gorunum)
    {
        QStringList l;
        for (const QJsonValue& v : gorunum.value(u"columns"_s).toArray())
            if (!v.toObject().value(u"hidden"_s).toBool()) l << v.toObject().value(u"property"_s).toString();
        return l;
    }

    QString durum(const QString& a) const { return m_depo->durum(a).value_or(u"<yok>"_s); }

private slots:
    void initTestCase()
    {
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu Lügat testi atlandı");
    }

    void cleanupTestCase()
    {
        if (m_i) m_i->kapat();
    }

    // Servisin alan hazırlığı: Kelime türü ve kelime özellikleri açılır; aynı hesaba yeniden girişte hiçbiri ikinci kez açılmaz.
    void test_kelime_turu_ve_ozellikler()
    {
        QTemporaryDir dizin;
        AnytypeServisi::Ayar ayar;
        ayar.veriDizini = dizin.path();
        ayar.motorYolu = motorYolu();
        ayar.motorHazirSn = 60;
        ayar.ag = AgKipi::YalnizYerel;
        ayar.otomatikBaslat = false;
        ayar.kendiliginden = false;
        ayar.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        const auto semaOku = [](Calisan& c, const QString& alan) {
            auto s = std::make_shared<Sema>();
            c.servis->isleyiciEkle(u"sema"_s, [s, alan](AnytypeIstemcisi& i, const AnytypeIsi&, QString* hata) {
                QMutexLocker l(&s->kilit);
                for (const auto& [yol, liste] : {std::pair{u"/types"_s, &s->turler}, {u"/properties"_s, &s->ozellikler}}) {
                    const auto y = i.istek("GET", u"/v2/spaces/"_s + kodla(alan) + yol, std::nullopt, hata, {{u"limit"_s, u"500"_s}});
                    if (!y) return false;
                    for (const QJsonValue& v : y->value(u"data"_s).toArray()) *liste << v.toObject().value(u"key"_s).toString();
                }
                s->bitti = true;
                return true;
            });
            QMetaObject::invokeMethod(c.servis.get(), [sv = c.servis.get()] { sv->isEkle({u"sema"_s, u"1"_s, {}}); },
                Qt::QueuedConnection);
            return s;
        };
        const auto hazirBekle = [](QSignalSpy& durumlar) {
            return QTest::qWaitFor(
                [&] { return !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir; }, 240000);
        };
        QString ifade, alan;
        QStringList turler, ozellikler;
        {
            Calisan c(ayar);
            QSignalSpy yeni(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QVERIFY(hazirBekle(durumlar));
            QCOMPARE(yeni.size(), 1);
            ifade = yeni.first().at(0).toString();
            Depo d(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            alan = d.durum(u"anytype.alan"_s).value_or(QString());
            QVERIFY(!alan.isEmpty());
            QCOMPARE(d.durum(u"anytype.tur.kelime"_s).value_or(QString()), u"okur_kelime"_s);
            QCOMPARE(d.durum(u"anytype.sema.surum"_s).value_or(QString()), u"3"_s);   // kitap + kelime + okuma şeması
            for (const char* k : {"okur_kelime_anahtari", "okur_tdv_listesi", "okur_ilk_bakis", "okur_son_bakis", "okur_bakis_sayisi",
                     "okur_lugat", "okur_lugat_kurulum"})
                QVERIFY2(d.durum(u"anytype.ozellik."_s + QLatin1String(k)).has_value(), k);
            auto s = semaOku(c, alan);
            QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(&s->kilit); return s->bitti; }(), 30000);
            turler = s->turler;
            ozellikler = s->ozellikler;
            QCOMPARE(turler.count(u"okur_kelime"_s), 1);
            QCOMPARE(turler.count(u"okur_kitap"_s), 1);
            for (const char* k : {"okur_kelime_anahtari", "okur_esleme", "okur_tdv_listesi", "okur_favori", "okur_ilk_bakis",
                     "okur_son_bakis", "okur_bakis_sayisi", "okur_lugat", "okur_lugat_kurulum"})
                QCOMPARE(ozellikler.count(QString::fromLatin1(k)), 1);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }
        {
            Calisan c(ayar);
            QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
            QMetaObject::invokeMethod(c.servis.get(), [sv = c.servis.get(), ifade] { sv->girisYap(ifade); }, Qt::QueuedConnection);
            QVERIFY(hazirBekle(durumlar));
            auto s = semaOku(c, alan);
            QTRY_VERIFY_WITH_TIMEOUT([&] { QMutexLocker l(&s->kilit); return s->bitti; }(), 30000);
            QCOMPARE(s->turler.size(), turler.size());
            QCOMPARE(s->ozellikler.size(), ozellikler.size());
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
        }
    }

    void test_lugat_hazirla_bir_kez()
    {
        QVERIFY(yeniAlan());
        QStringList fazlalar;
        QString hata;
        const QString lugat = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QVERIFY2(!lugat.isEmpty(), qPrintable(hata));
        QVERIFY(fazlalar.isEmpty());
        QCOMPARE(durum(LugatKoleksiyonu::DURUM), lugat);
        const QJsonObject k = oku(lugat);
        QCOMPARE(k.value(u"properties"_s).toObject().value(u"name"_s).toString(), u"Lügat"_s);
        QCOMPARE(k.value(u"properties"_s).toObject().value(u"okur_lugat"_s).toBool(), true);
        QCOMPARE(k.value(u"properties"_s).toObject().value(u"okur_lugat_kurulum"_s).toInt(), 1);
        const QJsonArray g = LugatKoleksiyonu::gorunumler(k);
        QCOMPARE(adlar(g), (QStringList{u"Kelimelerim"_s, u"TDV Listesi"_s}));
        const QJsonObject kelimelerim = g[0].toObject(), tdv = g[1].toObject();
        QCOMPARE(gorunenSutunlar(kelimelerim), LugatKoleksiyonu::sutunlar());
        QCOMPARE(gorunenSutunlar(tdv), LugatKoleksiyonu::sutunlar());
        const QJsonArray sira = kelimelerim.value(u"sorts"_s).toArray();
        QCOMPARE(sira.size(), 1);
        QCOMPARE(sira[0].toObject().value(u"property"_s).toString(), u"okur_son_bakis"_s);
        QCOMPARE(sira[0].toObject().value(u"direction"_s).toString(), u"desc"_s);
        QVERIFY(kelimelerim.value(u"filters"_s).toArray().isEmpty());
        const QJsonArray suzgec = tdv.value(u"filters"_s).toArray();
        QCOMPARE(suzgec.size(), 1);
        QCOMPARE(suzgec[0].toObject().value(u"property"_s).toString(), u"okur_tdv_listesi"_s);
        QCOMPARE(suzgec[0].toObject().value(u"value"_s).toBool(), true);
        QCOMPARE(durum(LugatKoleksiyonu::DURUM_KELIMELERIM), kelimelerim.value(u"id"_s).toString());
        QCOMPARE(durum(LugatKoleksiyonu::DURUM_TDV), tdv.value(u"id"_s).toString());
        // İkinci hazırlık: aynı koleksiyon, hiçbir şey yazılmaz.
        QVERIFY(lugatBekle(1));
        const QString etag = oku(lugat).value(u"etag"_s).toString();
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata), lugat);
        QVERIFY(fazlalar.isEmpty());
        QCOMPARE(oku(lugat).value(u"etag"_s).toString(), etag);
        // Saklanan kimlik silinmiş cihaz (yeniden kurulum) da aramada bulur, ikincisini açmaz.
        m_depo->durumSil(LugatKoleksiyonu::DURUM);
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata), lugat);
        QCOMPARE(lugatlar(), QStringList{lugat});
    }

    // Kurulumdan sonra kullanıcı "TDV Listesi"ni siler, "Kelimelerim"i yeniden adlandırır: Okur yeniden kurmaz, adı geri almaz.
    void test_gorunum_kullaniciya_birakilir()
    {
        QVERIFY(yeniAlan());
        QStringList fazlalar;
        QString hata;
        const QString lugat = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QVERIFY2(!lugat.isEmpty(), qPrintable(hata));
        const QString tdv = durum(LugatKoleksiyonu::DURUM_TDV);
        QVERIFY(m_i->yamala(m_alan, lugat,
            QJsonArray{QJsonObject{{u"op"_s, u"delete_view"_s}, {u"view"_s, tdv}},
                QJsonObject{{u"op"_s, u"update_view"_s}, {u"view"_s, u"default"_s}, {u"set"_s, QJsonObject{{u"name"_s, u"Sözlüğüm"_s}}}}},
            &hata));
        QVERIFY(lugatBekle(1));
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata), lugat);
        QCOMPARE(adlar(LugatKoleksiyonu::gorunumler(oku(lugat))), QStringList{u"Sözlüğüm"_s});
    }

    // Lügat açıldı, kurulum PATCH'i gitmeden kesildi (okur_lugat var, görünümler kurulmamış): sonraki hazırlık kurar.
    void test_yarida_kalan_gorunum_kurulumu()
    {
        QVERIFY(yeniAlan());
        const QString yarim = yalinLugat();
        QVERIFY(!yarim.isEmpty());
        m_depo->durumYaz(LugatKoleksiyonu::DURUM, yarim);
        QStringList fazlalar;
        QString hata;
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata), yarim);
        QVERIFY2(hata.isEmpty(), qPrintable(hata));
        QVERIFY(fazlalar.isEmpty());
        const QJsonObject k = oku(yarim);
        QVERIFY(LugatKoleksiyonu::kurulu(k));
        QCOMPARE(adlar(LugatKoleksiyonu::gorunumler(k)), (QStringList{u"Kelimelerim"_s, u"TDV Listesi"_s}));
        // Okur'un okur_lugat işaretini koyamadan kesilen oluşturma: saklanan kimlikten tanınır, işaret ve kurulum gelir.
        QString h;
        const auto y = m_i->istek("POST", u"/v2/spaces/"_s + kodla(m_alan) + u"/collections"_s, QJsonObject{{u"name"_s, u"Lügat"_s}}, &h);
        QVERIFY2(y, qPrintable(h));
        const QString isaretsiz = y->value(u"id"_s).toString();
        QVERIFY(m_i->istek("DELETE", u"/v2/spaces/"_s + kodla(m_alan) + u"/objects/"_s + kodla(yarim), std::nullopt, &h));
        QVERIFY(lugatBekle(0));   // arşivlenen aramadan düşer
        m_depo->durumYaz(LugatKoleksiyonu::DURUM, isaretsiz);
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata), isaretsiz);
        const QJsonObject k2 = oku(isaretsiz);
        QCOMPARE(k2.value(u"properties"_s).toObject().value(u"okur_lugat"_s).toBool(), true);
        QVERIFY(LugatKoleksiyonu::kurulu(k2));
    }

    // ekle üyeleri tekrarlamaz; kullanıcının Lügat'a eklediği nesne çıkarılmaz.
    void test_lugat_ekle_tekrarsiz()
    {
        QVERIFY(yeniAlan());
        QStringList fazlalar;
        QString hata;
        const QString lugat = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QVERIFY2(!lugat.isEmpty(), qPrintable(hata));
        const QString k1 = kelime(u"hakikat"_s), k2 = kelime(u"iman"_s), k3 = kelime(u"marifet"_s);
        const QString kullanici = kelime(u"kendi notum"_s);
        QVERIFY(!k1.isEmpty() && !k2.isEmpty() && !k3.isEmpty() && !kullanici.isEmpty());
        QVERIFY2(LugatKoleksiyonu::ekle(*m_i, m_alan, lugat, {k1, k2}, &hata), qPrintable(hata));
        QVERIFY(m_i->yamala(m_alan, lugat, LugatKoleksiyonu::uyelikIslemleri(u"add_items"_s, {kullanici}), &hata));
        const QString etag = oku(lugat).value(u"etag"_s).toString();
        QVERIFY2(LugatKoleksiyonu::ekle(*m_i, m_alan, lugat, {k2, k1}, &hata), qPrintable(hata));
        QCOMPARE(oku(lugat).value(u"etag"_s).toString(), etag);   // hepsi üye: yazım yok
        QVERIFY2(LugatKoleksiyonu::ekle(*m_i, m_alan, lugat, {k2, k3}, &hata), qPrintable(hata));
        QCOMPARE(LugatKoleksiyonu::uyeler(oku(lugat)), (QStringList{k1, k2, kullanici, k3}));
        QVERIFY2(LugatKoleksiyonu::cikar(*m_i, m_alan, lugat, {k2}, &hata), qPrintable(hata));
        QCOMPARE(LugatKoleksiyonu::uyeler(oku(lugat)), (QStringList{k1, kullanici, k3}));
    }

    // İki cihaz ayrı Lügat açtı: en eskisi kalır, üyeler birleşir, fazla arşive gider; sonraki hazırlık tek Lügat görür.
    void test_cift_lugat_birlesir()
    {
        QVERIFY(yeniAlan());
        const QString k1 = kelime(u"hakikat"_s), k2 = kelime(u"iman"_s), k3 = kelime(u"marifet"_s);
        QString hata;
        const QString eski = yalinLugat();
        QVERIFY(!eski.isEmpty());
        QTest::qWait(1200);   // created_date saniye çözünürlüklü
        QStringList fazlalar;
        const QString yeni = yalinLugat();   // bu cihazın Lügat'ı: Okur'un görünümleri kurulu, kendi üyeleri
        QVERIFY(!yeni.isEmpty());
        QVERIFY2(m_i->yamala(m_alan, yeni,
                     LugatKoleksiyonu::kurulumIslemleri(LugatKoleksiyonu::gorunumler(oku(yeni)).first().toObject(), false), &hata),
            qPrintable(hata));
        QVERIFY2(LugatKoleksiyonu::ekle(*m_i, m_alan, eski, {k1}, &hata), qPrintable(hata));
        QVERIFY2(LugatKoleksiyonu::ekle(*m_i, m_alan, yeni, {k2, k3, k1}, &hata), qPrintable(hata));
        m_depo->durumYaz(LugatKoleksiyonu::DURUM, yeni);
        QVERIFY(lugatBekle(2));
        const QString kalan = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QCOMPARE(kalan, eski);
        QCOMPARE(fazlalar, QStringList{yeni});
        QCOMPARE(durum(LugatKoleksiyonu::DURUM), eski);
        QVERIFY(LugatKoleksiyonu::kurulu(oku(eski)));   // kalanın görünümleri kuruldu
        LugatKoleksiyonu::Sonuc sonuc;
        QVERIFY2(LugatKoleksiyonu::birlestir(*m_i, m_alan, kalan, fazlalar, *m_depo, &sonuc, &hata), qPrintable(hata));
        QCOMPARE(sonuc.arsivlenen, QStringList{yeni});
        QVERIFY(sonuc.engelli.isEmpty());
        QStringList uyeler = LugatKoleksiyonu::uyeler(oku(eski));
        uyeler.sort();
        QStringList beklenen{k1, k2, k3};
        beklenen.sort();
        QCOMPARE(uyeler, beklenen);
        QVERIFY(arsivde(oku(yeni)));
        QVERIFY(lugatBekle(1));
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata), eski);
        QVERIFY(fazlalar.isEmpty());
        QCOMPARE(durum(LugatKoleksiyonu::ENGEL), u"<yok>"_s);
    }

    // Fazlaya kullanıcı kendi görünümünü eklemiş: üyeleri kalana geçer ama fazla arşivlenmez, engel yazılır.
    void test_kullanici_gorunumlu_fazla_arsivlenmez()
    {
        QVERIFY(yeniAlan());
        const QString k1 = kelime(u"hakikat"_s), k2 = kelime(u"iman"_s);
        QString hata;
        const QString eski = yalinLugat();
        QTest::qWait(1200);
        const QString yeni = yalinLugat();
        QVERIFY(!eski.isEmpty() && !yeni.isEmpty());
        QVERIFY(m_i->yamala(m_alan, yeni, LugatKoleksiyonu::uyelikIslemleri(u"add_items"_s, {k1, k2}), &hata));
        QVERIFY(m_i->yamala(m_alan, yeni,
            QJsonArray{QJsonObject{{u"op"_s, u"insert_view"_s}, {u"name"_s, u"Benim tablom"_s}}}, &hata));
        QVERIFY(lugatBekle(2));
        QStringList fazlalar;
        const QString kalan = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QCOMPARE(kalan, eski);
        QCOMPARE(fazlalar, QStringList{yeni});
        LugatKoleksiyonu::Sonuc sonuc;
        QVERIFY2(LugatKoleksiyonu::birlestir(*m_i, m_alan, kalan, fazlalar, *m_depo, &sonuc, &hata), qPrintable(hata));
        QVERIFY(sonuc.arsivlenen.isEmpty());
        QCOMPARE(sonuc.engelli, QStringList{yeni});
        QVERIFY(!arsivde(oku(yeni)));
        QStringList uyeler = LugatKoleksiyonu::uyeler(oku(eski));
        uyeler.sort();
        QStringList beklenen{k1, k2};
        beklenen.sort();
        QCOMPARE(uyeler, beklenen);
        const QJsonObject engel = QJsonDocument::fromJson(durum(LugatKoleksiyonu::ENGEL).toUtf8()).object();
        QCOMPARE(engel.value(u"f"_s).toArray(), QJsonArray{yeni});
        QCOMPARE(engel.value(u"n"_s).toString(), LugatKoleksiyonu::NEDEN_GORUNUM);
        QVERIFY(!LugatKoleksiyonu::birlesimGerekli(durum(LugatKoleksiyonu::ENGEL), fazlalar, QDateTime::currentMSecsSinceEpoch()));
    }

    // A2-15: kullanıcı Lügat'ı arşivledi. Yenisi açılmaz (saklanan kimlik silinmiş cihazda da), arşivden geri alınınca sürer.
    void test_kullanicinin_arsivledigi_lugat()
    {
        QVERIFY(yeniAlan());
        QStringList fazlalar;
        QString hata;
        const QString lugat = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QVERIFY2(!lugat.isEmpty(), qPrintable(hata));
        const QString yol = u"/v2/spaces/"_s + kodla(m_alan) + u"/objects/"_s + kodla(lugat);
        QVERIFY2(m_i->istek("DELETE", yol, std::nullopt, &hata), qPrintable(hata));
        QVERIFY(lugatBekle(0));
        auto d = LugatKoleksiyonu::Hazirlik::Hazir;
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata, {}, &d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Arsivde);
        QCOMPARE(durum(LugatKoleksiyonu::DURUM_ARSIVDE), u"1"_s);
        // Yeni cihaz: saklanan kimlik yok; arşivdeki Lügat aramada ayrıca bulunur.
        m_depo->durumSil(LugatKoleksiyonu::DURUM);
        hata.clear();
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata, {}, &d), QString());
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Arsivde);
        QCOMPARE(durum(LugatKoleksiyonu::DURUM), lugat);
        QVERIFY(lugatlar().isEmpty());   // yenisi açılmadı
        QVERIFY2(m_i->istek("POST", yol + u"/restore"_s, QJsonObject{}, &hata), qPrintable(hata));
        QVERIFY(lugatBekle(1));
        hata.clear();
        QCOMPARE(LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata, {}, &d), lugat);
        QCOMPARE(d, LugatKoleksiyonu::Hazirlik::Hazir);
        QCOMPARE(durum(LugatKoleksiyonu::DURUM_ARSIVDE), u"<yok>"_s);
    }

    // I6: fazlanın bir üyesi arşivde (kullanıcı ya da çift kelime birleştirmesi arşivledi): birleştirme takılmaz.
    void test_arsivli_uyeli_fazla_birlesir()
    {
        QVERIFY(yeniAlan());
        const QString k1 = kelime(u"hakikat"_s), k2 = kelime(u"iman"_s);
        QString hata;
        const QString eski = yalinLugat();
        QTest::qWait(1200);
        const QString yeni = yalinLugat();
        QVERIFY(!eski.isEmpty() && !yeni.isEmpty());
        QVERIFY(m_i->yamala(m_alan, yeni, LugatKoleksiyonu::uyelikIslemleri(u"add_items"_s, {k1, k2}), &hata));
        QVERIFY2(m_i->istek("DELETE", u"/v2/spaces/"_s + kodla(m_alan) + u"/objects/"_s + kodla(k2), std::nullopt, &hata),
            qPrintable(hata));
        QVERIFY(lugatBekle(2));
        QStringList fazlalar;
        const QString kalan = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QCOMPARE(kalan, eski);
        QCOMPARE(fazlalar, QStringList{yeni});
        LugatKoleksiyonu::Sonuc sonuc;
        QVERIFY2(LugatKoleksiyonu::birlestir(*m_i, m_alan, kalan, fazlalar, *m_depo, &sonuc, &hata), qPrintable(hata));
        QCOMPARE(sonuc.arsivlenen, QStringList{yeni});
        QVERIFY(LugatKoleksiyonu::uyeler(oku(eski)).contains(k1));
        QVERIFY(arsivde(oku(yeni)));
    }

    // A2-18: oluşturma yanıtı kayboldu ve motor yeniden başladı (anahtar unutuldu) gibi: işaret var, işaretsiz "Lügat" açılmış.
    // hazirla onu tür kapsamlı aramada bulur, benimser (işaretler, kurar); ikinci koleksiyon açılmaz.
    void test_oksuz_lugat_benimsenir()
    {
        QVERIFY(yeniAlan());
        QString hata;
        m_depo->durumYaz(LugatKoleksiyonu::DURUM_OLUSTURMA,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"k"_s, u"okur-lugat:unutulan"_s},
                                                {u"z"_s, double(QDateTime::currentMSecsSinceEpoch() - 1000)}})
                    .toJson(QJsonDocument::Compact)));
        const auto y = m_i->istek("POST", u"/v2/spaces/"_s + kodla(m_alan) + u"/collections"_s, QJsonObject{{u"name"_s, u"Lügat"_s}},
            &hata);
        QVERIFY2(y, qPrintable(hata));
        const QString oksuz = y->value(u"id"_s).toString();
        // Tür kapsamlı arama dizini gecikmeli: koleksiyon aramada görünene dek (gerçekte hazirla alan eşitlendikten çok sonra koşar).
        const auto gorunur = [&] {
            QString h;
            for (const QJsonValue& v : m_i->ara(m_alan, u"collection"_s, {}, &h))
                if (v.toObject().value(u"id"_s).toString() == oksuz) return true;
            return false;
        };
        QElapsedTimer t;
        t.start();
        while (!gorunur() && t.elapsed() < 15000) QTest::qWait(250);
        QVERIFY(gorunur());
        QStringList fazlalar;
        hata.clear();
        const QString lugat = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        QVERIFY2(lugat == oksuz, qPrintable(hata));
        QCOMPARE(durum(LugatKoleksiyonu::DURUM_OLUSTURMA), u"<yok>"_s);
        QVERIFY(LugatKoleksiyonu::kurulu(oku(oksuz)));
        QVERIFY(lugatBekle(1));
        QCOMPARE(lugatlar(), QStringList{oksuz});
    }

    // I3: koleksiyon açma Idempotency-Key'i tanır (aynı anahtar ve gövde → aynı koleksiyon).
    void test_koleksiyon_acma_tekrar_anahtari()
    {
        QVERIFY(yeniAlan());
        QString hata;
        const QString yol = u"/v2/spaces/"_s + kodla(m_alan) + u"/collections"_s;
        const QList<std::pair<QByteArray, QByteArray>> ust{{"Idempotency-Key", "okur-lugat:sinama-1"}};
        const auto y1 = m_i->istek("POST", yol, QJsonObject{{u"name"_s, u"Lügat"_s}}, &hata, {}, ust);
        QVERIFY2(y1, qPrintable(hata));
        const auto y2 = m_i->istek("POST", yol, QJsonObject{{u"name"_s, u"Lügat"_s}}, &hata, {}, ust);
        QVERIFY2(y2, qPrintable(hata));
        QVERIFY(!y1->value(u"id"_s).toString().isEmpty());
        QCOMPARE(y2->value(u"id"_s).toString(), y1->value(u"id"_s).toString());
    }
};

QTEST_GUILESS_MAIN(TstAnytypeLugatMotor)
#include "tst_anytype_lugat_motor.moc"
