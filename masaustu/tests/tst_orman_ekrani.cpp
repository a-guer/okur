// Masaüstü Orman Task 12: Orman ekranının denetleyicisi (QML'siz). OrmanDenetleyici gerçek VeriVekili (geçici dizin;
// `orman_gunu` kayıtları depoya doğrudan yazılır), sabit saat; eşitleme kapısı VeriVekili::ormanHazirSabitle ile
// açılır (gerçek kapı Task 11'de sınandı). Geçmişler altın fikstürlerden (tests/veri/orman): kurulan sahneler
// Android'in döktüğü sahnelerle özet özet aynı olmalı.

#include <QtTest>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OrmanDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "arayuz/orman/OrmanOgesi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam;
using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

bool bekle(const std::function<bool()>& kosul, int ms = 30000)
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

QJsonObject vaka(const QString& ad)
{
    return fiksturOku(u"sahne-"_s + ad + u".json.qz"_s).object();
}

std::shared_ptr<const OrmanSahnesi> sahne(const QVariant& v)
{
    return v.canConvert<OrmanSahnesiKutusu>() ? v.value<OrmanSahnesiKutusu>().sahne : nullptr;
}

QString ozet(const QVariant& v)
{
    const auto s = sahne(v);
    return s ? sahneOzetiMetni(*s) : QString();
}

// Geçici bir depo: fikstür geçmişinin günleri `orman_gunu` (Android'in yazdığı belge) olarak, ek günlerle.
class Ortam {
public:
    explicit Ortam(const QJsonArray& gunler, const QHash<QDate, bool>& ekler = {})
    {
        Depo depo(dizin_.filePath(u"kelam.sqlite"_s));
        if (!depo.ac())
            qFatal("depo açılamadı");
        const QString cihaz = u"0123456789abcdef0123456789abcdef"_s;
        const qint64 ms = 1'700'000'000'000;
        int sayac = 0;
        QHash<QDate, bool> hepsi = ekler;
        for (const QJsonValue& g : gunler)
            hepsi.insert(QDate::fromString(g[0].toString(), Qt::ISODate), g[1].toBool());
        depo.islem([&] {
            for (auto it = hepsi.cbegin(); it != hepsi.cend(); ++it)
                depo.yerelYaz(orman_ns::ORMAN_GUNU, it.key().toString(Qt::ISODate),
                              QJsonObject{{u"completed"_s, it.value()}, {u"recordedAt"_s, ms}},
                              Hlc::bicim(ms, ++sayac, cihaz));
        });
        VeriVekili* veri = VeriVekili::ornek();
        veri->baslat(dizin_.path());
        const int beklenen = int(hepsi.size());
        if (!bekle([&] { return veri->hazir() && veri->planVerisi().ormanGunleri.size() == beklenen; }))
            qFatal("veri iş parçacığı orman günlerini vermedi");
        veri->ormanHazirSabitle(true);
    }
    ~Ortam()
    {
        VeriVekili::ornek()->ormanHazirSabitle(std::nullopt);
        VeriVekili::ornek()->durdur();
    }

private:
    QTemporaryDir dizin_;
};

std::function<QDateTime()> saat(QDate gun)
{
    return [gun] { return QDateTime(gun, QTime(14, 0)); };
}

} // namespace

class TstOrmanEkrani : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<OrmanSahnesiKutusu>();
    }

    // bugunlu: 14 gün, 3'ü kuru; okuma günü 2026-01-20. Bugünün ağacı %37 (bugunSabitle): sahneler fikstürünkiler.
    void ekran_sayilari()
    {
        const QJsonObject v = vaka(u"bugunlu"_s);
        Ortam ortam(v[u"history"][u"trees"].toArray());
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(), saat(QDate(2026, 1, 20)));
        d.bugunSabitle(OrmanBugunu{true, double(fF(v[u"history"][u"growth"])), false});
        QVERIFY(d.hazir());
        d.setEtkin(true);
        QVERIFY(bekle([&] { return d.adaSahnesi().isValid() && d.dunyaSahnesi().isValid() && !d.hesaplaniyor(); }));
        QCOMPARE(d.agacSayisi(), 11);
        QCOMPARE(d.kuruSayisi(), 3);
        QCOMPARE(d.gunSayisi(), 14);
        QVERIFY(!d.bugunDikildi());
        QVERIFY(d.bugunAtama());
        QVERIFY(!d.bos());
        QCOMPARE(float(d.bugunBuyume()), fF(v[u"history"][u"growth"]));
        QCOMPARE(ozet(d.adaSahnesi()), v[u"island"][u"sha256"].toString());
        QCOMPARE(ozet(d.dunyaSahnesi()), v[u"world"][u"sha256"].toString());
        QCOMPARE(ozet(d.fidanSahnesi()), v[u"sapling"][u"sha256"].toString());
        d.setEtkin(false);
    }

    // Okuma günü kayıtlı true (telefon dikti): plan hesabı tamam demese de dikildi, bugünün ağacı sayılır.
    void bugun_dikildi()
    {
        const QJsonObject v = vaka(u"bugunlu"_s);
        Ortam ortam(v[u"history"][u"trees"].toArray(), {{QDate(2026, 1, 20), true}});
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(), saat(QDate(2026, 1, 20)));
        d.bugunSabitle(OrmanBugunu{true, 0.37, false});
        d.setEtkin(true);
        QVERIFY(bekle([&] { return d.adaSahnesi().isValid() && !d.hesaplaniyor(); }));
        QVERIFY(d.bugunDikildi());
        QCOMPARE(d.bugunBuyume(), 1.0);
        QCOMPARE(d.agacSayisi(), 12);
        QCOMPARE(d.kuruSayisi(), 3);
        QCOMPARE(d.gunSayisi(), 15);
        // Bugünün ağacı tam boy: fidan sahnesi büyüme 1'le kurulur (fikstürdeki %37'lik fidandan farklı).
        QVERIFY(ozet(d.fidanSahnesi()) != v[u"sapling"][u"sha256"].toString());
        d.setEtkin(false);
    }

    // Review Focus 4: 1800 günlük geçmiş. etkin(true) hemen döner, sahne sonra gelir; beklerken olay döngüsü akar.
    void arka_planda_kurar()
    {
        const QJsonObject v = vaka(u"uzun-1800"_s);
        Ortam ortam(v[u"history"][u"trees"].toArray());
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(),
                           saat(QDate::fromString(v[u"history"][u"today"].toString(), Qt::ISODate)));
        QElapsedTimer t;
        t.start();
        d.setEtkin(true);
        const qint64 donus = t.elapsed();
        QVERIFY2(donus < 50, qPrintable(u"etkin(true) %1 ms"_s.arg(donus)));
        QVERIFY(!d.dunyaSahnesi().isValid());
        // Olay döngüsü hesap boyunca akar: iki yoklama arası en uzun süre.
        qint64 enUzun = 0;
        QElapsedTimer ara;
        ara.start();
        const bool geldi = bekle([&] {
            enUzun = std::max(enUzun, ara.restart());
            return d.dunyaSahnesi().isValid() && !d.hesaplaniyor();
        }, 120000);
        QVERIFY(geldi);
        QVERIFY2(enUzun < 250, qPrintable(u"olay döngüsü %1 ms durdu"_s.arg(enUzun)));
        QCOMPARE(d.gunSayisi(), 1800);
        QCOMPARE(d.kuruSayisi(), 455);
        QCOMPARE(ozet(d.dunyaSahnesi()), v[u"world"][u"sha256"].toString());
        d.setEtkin(false);
    }

    // Gizliyken değişiklik hesap yapmaz (kirli işaretler); görünür olunca tek hesap; girdi aynıysa hesap yok.
    void gizliyken_hesap_yok()
    {
        const QJsonObject v = vaka(u"bugunlu"_s);
        Ortam ortam(v[u"history"][u"trees"].toArray());
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(), saat(QDate(2026, 1, 20)));
        const quint64 bas = OrmanDenetleyici::hesapSayaci();
        d.bugunSabitle(OrmanBugunu{true, 0.2, false});
        VeriVekili::ornek()->ormanHazirSabitle(false);
        VeriVekili::ornek()->ormanHazirSabitle(true);
        QTest::qWait(300);
        QCOMPARE(OrmanDenetleyici::hesapSayaci(), bas);
        QVERIFY(!d.adaSahnesi().isValid());

        d.setEtkin(true);
        QVERIFY(bekle([&] { return d.adaSahnesi().isValid() && !d.hesaplaniyor(); }));
        const quint64 gorunurken = OrmanDenetleyici::hesapSayaci();
        QCOMPARE(gorunurken - bas, quint64(2));   // ada + fidan, harita

        d.setEtkin(false);
        d.bugunSabitle(OrmanBugunu{true, 0.5, false});
        QTest::qWait(300);
        QCOMPARE(OrmanDenetleyici::hesapSayaci(), gorunurken);
        QVERIFY(!d.hesaplaniyor());

        d.setEtkin(true);
        QVERIFY(bekle([&] { return OrmanDenetleyici::hesapSayaci() == gorunurken + 2 && !d.hesaplaniyor(); }));
        QCOMPARE(d.bugunBuyume(), 0.5);

        // Girdi değişmedi: gizlenip yeniden görünmek hesap yapmaz.
        d.setEtkin(false);
        d.setEtkin(true);
        QTest::qWait(300);
        QCOMPARE(OrmanDenetleyici::hesapSayaci(), gorunurken + 2);
        d.setEtkin(false);
    }

    // Ekran görüntüsünün boş durumu: kayıtlı günler ve plan varlığı sabitlenir (gerçek veride ağaç ve plan olsa da).
    void kaynak_sabitlenir()
    {
        const QJsonObject b = vaka(u"bugunlu"_s);
        Ortam ortam(b[u"history"][u"trees"].toArray());
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(), saat(QDate(2026, 1, 20)));
        d.kaynakSabitle(QHash<QDate, bool>{}, false);
        d.bugunSabitle(OrmanBugunu{false, 0, false});
        d.setEtkin(true);
        QVERIFY(bekle([&] { return d.adaSahnesi().isValid() && !d.hesaplaniyor(); }));
        QVERIFY(d.bos());
        QVERIFY(!d.planVar());
        QCOMPARE(d.gunSayisi(), 0);
        // Sabit kalkınca gerçek veri.
        d.kaynakSabitle(std::nullopt, std::nullopt);
        QVERIFY(bekle([&] { return d.gunSayisi() == 14 && !d.hesaplaniyor(); }));
        QVERIFY(!d.bos());
        d.setEtkin(false);
    }

    // Eşitleme kapalı: ağaç yok, ilk ada (okuma gününden tohumlanmış boş geçmiş: fikstür bos).
    void hazir_degilken_ilk_ada()
    {
        const QJsonObject v = vaka(u"bos"_s);
        const QJsonObject b = vaka(u"bugunlu"_s);
        Ortam ortam(b[u"history"][u"trees"].toArray());
        VeriVekili::ornek()->ormanHazirSabitle(false);
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(),
                           saat(QDate::fromString(v[u"history"][u"firstDay"].toString(), Qt::ISODate)));
        QVERIFY(!d.hazir());
        d.setEtkin(true);
        QVERIFY(bekle([&] { return d.adaSahnesi().isValid() && !d.hesaplaniyor(); }));
        QCOMPARE(d.gunSayisi(), 0);
        QVERIFY(!d.bos());   // boş durum yalnız hazırken
        QCOMPARE(ozet(d.adaSahnesi()), v[u"island"][u"sha256"].toString());
        d.setEtkin(false);
    }

    // Review Important 1: hesap sürerken denetleyiciyi silmek GUI iş parçacığını bekletmez; sahipsiz kalan iş
    // bitince hiçbir şeye dokunmaz, sonraki denetleyici aynı havuzda doğru kurar.
    void kapatinca_beklemez()
    {
        const QJsonObject v = vaka(u"uzun-1800"_s);
        Ortam ortam(v[u"history"][u"trees"].toArray());
        const auto gun = saat(QDate::fromString(v[u"history"][u"today"].toString(), Qt::ISODate));
        auto* d = new OrmanDenetleyici(VeriVekili::ornek(), ortakKulliyat(), gun);
        const quint64 bas = OrmanDenetleyici::hesapSayaci();
        d->setEtkin(true);
        QVERIFY(bekle([&] { return OrmanDenetleyici::hesapSayaci() > bas; }));   // iş başladı
        QVERIFY(d->hesaplaniyor());
        QElapsedTimer t;
        t.start();
        delete d;
        const qint64 sure = t.elapsed();
        QVERIFY2(sure < 500, qPrintable(u"silme %1 ms sürdü"_s.arg(sure)));   // eskisi ~3 sn (Debug); CI payı

        OrmanDenetleyici e(VeriVekili::ornek(), ortakKulliyat(), gun);
        e.setEtkin(true);
        QVERIFY(bekle([&] { return e.dunyaSahnesi().isValid() && !e.hesaplaniyor(); }, 120000));
        QCOMPARE(e.gunSayisi(), 1800);
        QCOMPARE(ozet(e.dunyaSahnesi()), v[u"world"][u"sha256"].toString());
        e.setEtkin(false);
    }

    // Review Important 2: eşitleme açılınca (hazır false → true) yeni hesap gelene dek uygulanan sahne hâlâ
    // "hazır değil" sahnesidir; sahneHazir ona göre kalır, hazır sahne hiçbir an boş sayılarla gelmez.
    void hazir_acilinca_sahne_hazir()
    {
        const QJsonObject v = vaka(u"bugunlu"_s);
        Ortam ortam(v[u"history"][u"trees"].toArray());
        VeriVekili::ornek()->ormanHazirSabitle(false);
        OrmanDenetleyici d(VeriVekili::ornek(), ortakKulliyat(), saat(QDate(2026, 1, 20)));
        d.setEtkin(true);
        QVERIFY(bekle([&] { return d.adaSahnesi().isValid() && !d.hesaplaniyor(); }));
        QVERIFY(!d.sahneHazir());
        QCOMPARE(d.gunSayisi(), 0);

        QList<std::pair<bool, int>> gorulen;
        connect(&d, &OrmanDenetleyici::sahnelerDegisti, &d,
                [&] { gorulen.append({d.sahneHazir(), d.gunSayisi()}); });
        VeriVekili::ornek()->ormanHazirSabitle(true);
        QVERIFY(d.hazir());
        QVERIFY(!d.sahneHazir());   // eski (hazır değil) sahne duruyor
        QVERIFY(bekle([&] { return d.sahneHazir() && !d.hesaplaniyor(); }));
        QCOMPARE(d.gunSayisi(), 14);
        for (const auto& [hazir, gunSayisi] : std::as_const(gorulen))
            QVERIFY(!hazir || gunSayisi == 14);

        // Ters yön: kapanınca hazır sahne yeni hesaba dek sahneHazir kalır ama hazir() hemen false.
        VeriVekili::ornek()->ormanHazirSabitle(false);
        QVERIFY(!d.hazir());
        QVERIFY(bekle([&] { return !d.sahneHazir() && !d.hesaplaniyor(); }));
        QCOMPARE(d.gunSayisi(), 0);
        d.setEtkin(false);
    }
};

QTEST_MAIN(TstOrmanEkrani)
#include "tst_orman_ekrani.moc"
