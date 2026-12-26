#include <QtTest>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtConcurrent/QtConcurrentRun>

#include "cekirdek/orman/DogaOrmani.h"
#include "cekirdek/orman/DogaSahnesi.h"
#include "cekirdek/orman/SahneTurleri.h"
#include "yardimci/OrmanFiksturu.h"
#include "yardimci/Yavas.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

// BENIOKU "Vakalar" (uzun-1800 yalnız dünya özetidir: uzun_1800_ozeti).
const QStringList VAKALAR{u"bos"_s,       u"tek-gun"_s,  u"ada-doluyor"_s, u"cok-kuru"_s,
                          u"ayni-tarih"_s, u"uzun-260"_s, u"bugunlu"_s};

QDate tarihOku(const QJsonValue& v)
{
    const QDate d = QDate::fromString(v.toString(), Qt::ISODate);
    if (!d.isValid())
        qFatal("tarih okunamadı: %s", qPrintable(v.toString()));
    return d;
}

// BENIOKU "Geçmiş": grow'un girdisi (sırası korunur), ilk günü, bugünü ve bugünün büyümesi.
struct Gecmis {
    QList<OrmanAgaci> agaclar;
    std::optional<QDate> ilkGun;
    QDate bugun;
    std::optional<float> buyume;
};

Gecmis gecmisOku(const QJsonObject& g)
{
    Gecmis s;
    for (const QJsonValue& v : g[u"trees"].toArray()) {
        const QJsonArray a = v.toArray();
        s.agaclar.append(OrmanAgaci{tarihOku(a[0]), a[1].toBool()});
    }
    if (!g[u"firstDay"].isNull())
        s.ilkGun = tarihOku(g[u"firstDay"]);
    s.bugun = tarihOku(g[u"today"]);
    if (!g[u"growth"].isNull())
        s.buyume = fF(g[u"growth"]);
    return s;
}

// Geçmişin ormanı ve sahneleri (Kotlin dumpCase): bugünün ağacı yalnız büyüme verilmişse.
struct Sahneler {
    DogaOrmani orman;
    AgacGorunusu gorunus;
    std::optional<BugununAgaci> bugun;
};

Sahneler sahnelerKur(const Gecmis& g)
{
    DogaOrmani orman = DogaOrmani::buyut(g.agaclar, g.ilkGun);
    const AgacGorunusu gorunus = *orman.bugununGorunusu(g.bugun);
    std::optional<BugununAgaci> bugun;
    if (g.buyume)
        bugun = BugununAgaci{gorunus, *g.buyume};
    return Sahneler{std::move(orman), gorunus, bugun};
}

const QJsonObject& sahneDosyasi(const QString& vaka)
{
    static QHash<QString, QJsonObject> onbellek;
    auto it = onbellek.find(vaka);
    if (it == onbellek.end())
        it = onbellek.insert(vaka, fiksturOku(u"sahne-%1.json.qz"_s.arg(vaka)).object());
    return *it;
}

void vakalar()
{
    QTest::addColumn<QString>("vaka");
    for (const QString& v : VAKALAR)
        QTest::addRow("%s", qPrintable(v)) << v;
}

QString ozetMetni(const OrmanSahnesi& s)
{
    return QString::fromLatin1(sahneOzeti(s).toHex());
}

} // namespace

// Sahne kurma: Kotlin NatureScene (DryMask, IslandDesert, GroundCaps ve NatureForest'ın sandOf/groundOf'u) çevirisi
// altın sahne-<vaka>.json.qz ve tarama.json.qz'e karşı (MasaustuAltinDokumTest). Girdi yalnız fikstürün geçmişi.
class TstOrmanSahne : public QObject {
    Q_OBJECT
private slots:
    void ada_sahnesi_altin_data() { vakalar(); }
    void ada_sahnesi_altin()
    {
        QFETCH(QString, vaka);
        const QJsonObject& s = sahneDosyasi(vaka);
        const Sahneler k = sahnelerKur(gecmisOku(s[u"history"].toObject()));
        ayniSahne(DogaSahnesi::ada(k.orman, k.bugun), s[u"island"].toObject());
        if (QTest::currentTestFailed())
            return;
        // İkinci kurulum önbellekten (kum ve zemin) aynı sahneyi verir.
        ayniSahne(DogaSahnesi::ada(k.orman, k.bugun), s[u"island"].toObject());
    }

    void dunya_sahnesi_altin_data() { vakalar(); }
    void dunya_sahnesi_altin()
    {
        QFETCH(QString, vaka);
        const QJsonObject& s = sahneDosyasi(vaka);
        const Sahneler k = sahnelerKur(gecmisOku(s[u"history"].toObject()));
        const OrmanSahnesi dunya = DogaSahnesi::dunya(k.orman, k.bugun);
        ayniSahne(dunya, s[u"world"].toObject());
        if (QTest::currentTestFailed())
            return;
        // Kotlin worldMask: haritanın sahnesinin maskesi.
        const std::optional<KurulukMaskesiVerisi> maske = DogaSahnesi::dunyaMaskesi(k.orman, k.bugun.has_value());
        QCOMPARE(maske.has_value(), dunya.maske.has_value());
        if (maske) {
            QCOMPARE(maske->kum, dunya.maske->kum);
            QCOMPARE(maske->seviyeler, dunya.maske->seviyeler);
        }
    }

    void fidan_sahnesi_altin_data() { vakalar(); }
    void fidan_sahnesi_altin()
    {
        QFETCH(QString, vaka);
        const QJsonObject& s = sahneDosyasi(vaka);
        const Sahneler k = sahnelerKur(gecmisOku(s[u"history"].toObject()));
        std::optional<AgacGorunusu> gorunus;
        if (k.bugun)
            gorunus = k.bugun->gorunus;
        ayniSahne(DogaSahnesi::fidan(gorunus, k.bugun ? k.bugun->buyume : 0.0f), s[u"sapling"].toObject());
        if (QTest::currentTestFailed())
            return;
        ayniSahne(DogaSahnesi::fidan(k.gorunus, 1.0f), s[u"saplingLook"].toObject());
    }

    // Boş geçmiş: ilk ada var (levhaları, giydirmesi, kapakları), ağaç yok, çöl yok.
    void bos_gecmis_ilk_ada()
    {
        const Sahneler k = sahnelerKur(gecmisOku(sahneDosyasi(u"bos"_s)[u"history"].toObject()));
        QCOMPARE(k.orman.adalar().size(), 1);
        for (const OrmanSahnesi& s : {DogaSahnesi::ada(k.orman, std::nullopt), DogaSahnesi::dunya(k.orman, std::nullopt)}) {
            QVERIFY(std::any_of(s.ornekler.cbegin(), s.ornekler.cend(), [](const ModelOrnegi& m) { return m.zemin; }));
            QVERIFY(std::none_of(s.ornekler.cbegin(), s.ornekler.cend(),
                                 [](const ModelOrnegi& m) { return m.salinim == Salinim::Agac; }));
            QVERIFY(s.kuruYerler.isEmpty());
            QVERIFY(!s.maske);
            QVERIFY(s.maxX > s.minX && s.maxZ > s.minZ);
        }
    }

    // sahneOzeti üretimde: 32 ham bayt, alanların her biti girer.
    void sahne_ozeti_her_biti_okur()
    {
        const OrmanSahnesi asil = sahneOku(sahneDosyasi(u"bugunlu"_s)[u"island"].toObject());
        const QByteArray o = sahneOzeti(asil);
        QCOMPARE(o.size(), 32);
        QCOMPARE(ozetMetni(asil), sahneDosyasi(u"bugunlu"_s)[u"island"][u"sha256"].toString());
        OrmanSahnesi s = asil;
        s.cerceve[3].faz = std::nextafter(s.cerceve[3].faz, 100.0f);
        QVERIFY(sahneOzeti(s) != o);
        s = asil;
        s.maske->seviyeler[7] = char(s.maske->seviyeler[7] ^ 1);
        QVERIFY(sahneOzeti(s) != o);
        s = asil;
        s.kapaklar[0].indeksler[0] ^= 1u;
        QVERIFY(sahneOzeti(s) != o);
        s = asil;
        s.kuruYerler[0].y = -s.kuruYerler[0].y;
        QVERIFY(sahneOzeti(s) != o);
    }

    // Orman kopyası bağımsız: adaları ayrı depoda, önbellekleri (ada çölü ve giydirmesi, sahne önbelleği) ayrı.
    // Kaynak bir iş parçacığında kullanılırken kopyalanıp kopyası başka iş parçacıklarında kullanılabilir; hepsi
    // altın sahneyi verir.
    void kopya_is_parcaciklarinda_bagimsiz()
    {
        const QJsonObject s = sahneDosyasi(u"uzun-260"_s);
        const Sahneler k = sahnelerKur(gecmisOku(s[u"history"].toObject()));
        const QString dunyaOzeti = s[u"world"][u"sha256"].toString();
        const QString adaOzeti = s[u"island"][u"sha256"].toString();
        DogaOrmani kaynak = k.orman;
        // Kaynak işçide önbelleklerini doldururken kopyalanır; kopyalar başka işçilerde kurulur.
        QFuture<QString> a = QtConcurrent::run([&kaynak] { return ozetMetni(DogaSahnesi::dunya(kaynak, std::nullopt)); });
        DogaOrmani kopya = kaynak;
        DogaOrmani atanan = k.orman;
        atanan = kaynak;
        QFuture<QString> b = QtConcurrent::run([&kopya] { return ozetMetni(DogaSahnesi::dunya(kopya, std::nullopt)); });
        QFuture<QString> c = QtConcurrent::run([&atanan] { return ozetMetni(DogaSahnesi::ada(atanan, std::nullopt)); });
        QCOMPARE(a.result(), dunyaOzeti);
        QCOMPARE(b.result(), dunyaOzeti);
        QCOMPARE(c.result(), adaOzeti);
        // Hiçbir önbellek nesnesi paylaşılmıyor.
        QVERIFY(kopya.adalar().constData() != kaynak.adalar().constData());
        QVERIFY(atanan.adalar().constData() != kaynak.adalar().constData());
        QVERIFY(&kopya.sahneOnbellegi() != &kaynak.sahneOnbellegi());
        QVERIFY(&atanan.sahneOnbellegi() != &kaynak.sahneOnbellegi());
        for (qsizetype i = 0; i < kaynak.adalar().size(); ++i) {
            QVERIFY(&kopya.adalar()[i].col() != &kaynak.adalar()[i].col());
            QVERIFY(&kopya.adalar()[i].giydirmeParcalari() != &kaynak.adalar()[i].giydirmeParcalari());
        }
        QVERIFY(&atanan.adalar().last().col() != &kaynak.adalar().last().col());
        // Kopyanın kopyası da sıfırdan kurar ve aynı sahneyi verir.
        const DogaOrmani ikinci = kopya;
        QCOMPARE(ozetMetni(DogaSahnesi::dunya(ikinci, std::nullopt)), dunyaOzeti);
    }

    // uzun-1800: yalnız dünya sınırları, sayıları, maske boyu ve bütün özet (fikstür boyutu için).
    void uzun_1800_ozeti()
    {
        KELAM_YAVAS();
        const QJsonObject s = sahneDosyasi(u"uzun-1800"_s);
        const Gecmis g = gecmisOku(s[u"history"].toObject());
        QVERIFY(!g.buyume);
        const DogaOrmani orman = DogaOrmani::buyut(g.agaclar, g.ilkGun);
        QCOMPARE(orman.adalar().size(), s[u"islandCount"].toInteger());
        const OrmanSahnesi d = DogaSahnesi::dunya(orman, std::nullopt);
        const QJsonObject e = s[u"world"].toObject();
        const QJsonArray sinir = e[u"bounds"].toArray();
        QCOMPARE(fMetin(d.minX), sinir[0].toString());
        QCOMPARE(fMetin(d.maxX), sinir[1].toString());
        QCOMPARE(fMetin(d.minZ), sinir[2].toString());
        QCOMPARE(fMetin(d.maxZ), sinir[3].toString());
        QCOMPARE(fMetin(d.maxY), sinir[4].toString());
        QCOMPARE(d.ornekler.size(), e[u"instanceCount"].toInteger());
        QCOMPARE(d.kapaklar.size(), e[u"capCount"].toInteger());
        QCOMPARE(d.kuruYerler.size(), e[u"drySpotCount"].toInteger());
        QVERIFY(d.maske);
        QCOMPARE(d.maske->en, e[u"maskSize"][0].toInt());
        QCOMPARE(d.maske->boy, e[u"maskSize"][1].toInt());
        QCOMPARE(ozetMetni(d), e[u"sha256"].toString());
    }

    // Release'te 1800 günlük ormanın haritası 2 saniyenin altında kurulur (büyütme dahil).
    void uzun_1800_sure()
    {
        KELAM_YAVAS();
        const Gecmis g = gecmisOku(sahneDosyasi(u"uzun-1800"_s)[u"history"].toObject());
        QElapsedTimer sayac;
        sayac.start();
        const DogaOrmani orman = DogaOrmani::buyut(g.agaclar, g.ilkGun);
        const qint64 buyutme = sayac.elapsed();
        const OrmanSahnesi d = DogaSahnesi::dunya(orman, std::nullopt);
        const qint64 toplam = sayac.elapsed();
        QVERIFY(!d.ornekler.isEmpty());
        qInfo("uzun-1800: büyütme %lld ms, dünya sahnesi %lld ms, toplam %lld ms", buyutme, toplam - buyutme, toplam);
#ifdef QT_NO_DEBUG
        QVERIFY2(toplam < 2000, qPrintable(u"%1 ms"_s.arg(toplam)));
#else
        QSKIP("Süre sınırı yalnız Release'te denetlenir.");
#endif
    }

    // Eşitlik kırıcı taraması: ≥300 rastgele geçmiş (MasaustuAltinDokumTest.sweep) için ada, dünya ve fidan
    // sahnelerinin örnek sayısı ve özeti Kotlin'inkiyle aynı. Farklı olanların hepsi bildirilir.
    void tarama_ozetleri()
    {
        KELAM_YAVAS();
        const QJsonObject t = fiksturOku(u"tarama.json.qz"_s).object();
        QCOMPARE(t[u"generation"].toInt(), DogaOrmani::NESIL);
        const QJsonArray girdiler = t[u"histories"].toArray();
        QVERIFY(girdiler.size() >= 300);
        QStringList farklar;
        int bugunlu = 0;
        int ayniTarihli = 0;
        int bos = 0;
        for (qsizetype i = 0; i < girdiler.size(); ++i) {
            const QJsonObject e = girdiler[i].toObject();
            const Gecmis g = gecmisOku(e[u"history"].toObject());
            bugunlu += g.buyume ? 1 : 0;
            bos += g.agaclar.isEmpty() ? 1 : 0;
            QSet<QDate> gunler;
            for (const OrmanAgaci& a : g.agaclar)
                gunler.insert(a.tarih);
            ayniTarihli += gunler.size() < g.agaclar.size() ? 1 : 0;
            const Sahneler k = sahnelerKur(g);
            if (k.orman.adalar().size() != e[u"islandCount"].toInteger()) {
                farklar << u"%1 ada sayısı: beklenen %2, bulunan %3"_s.arg(i).arg(e[u"islandCount"].toInteger()).arg(
                    k.orman.adalar().size());
                continue;
            }
            std::optional<AgacGorunusu> gorunus;
            if (k.bugun)
                gorunus = k.bugun->gorunus;
            const std::pair<QString, OrmanSahnesi> sahneler[] = {
                {u"island"_s, DogaSahnesi::ada(k.orman, k.bugun)},
                {u"world"_s, DogaSahnesi::dunya(k.orman, k.bugun)},
                {u"sapling"_s, DogaSahnesi::fidan(gorunus, k.bugun ? k.bugun->buyume : 0.0f)},
            };
            for (const auto& [ad, sahne] : sahneler) {
                const QJsonObject b = e[ad].toObject();
                if (sahne.ornekler.size() != b[u"count"].toInteger() || ozetMetni(sahne) != b[u"sha256"].toString())
                    farklar << u"%1 %2: beklenen %3 örnek %4, bulunan %5 örnek %6"_s.arg(i).arg(ad).arg(
                        b[u"count"].toInteger()).arg(b[u"sha256"].toString()).arg(sahne.ornekler.size()).arg(
                        ozetMetni(sahne));
            }
        }
        QVERIFY2(farklar.isEmpty(), qPrintable(farklar.join(u'\n')));
        // Tarama ne kapsıyor: boş geçmiş, aynı tarihli girdiler ve bugünün ağacı.
        QVERIFY(bos >= 3);
        QVERIFY(ayniTarihli >= 30);
        QVERIFY(bugunlu >= 60);
    }
};

QTEST_GUILESS_MAIN(TstOrmanSahne)
#include "tst_orman_sahne.moc"
