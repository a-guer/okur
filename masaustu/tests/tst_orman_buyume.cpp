#include <QtTest>

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

#include "cekirdek/orman/AdaGiydirme.h"
#include "cekirdek/orman/AdaYerleri.h"
#include "cekirdek/orman/Biyom.h"
#include "cekirdek/orman/DogaOrmani.h"
#include "cekirdek/orman/SahneTurleri.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam::orman;
using namespace Qt::StringLiterals;

namespace {

// BENIOKU "Vakalar". uzun-1800'de giydirme (props, dressed) ve bugünün yeri yok; dikimler ve bugünün görünüşü var.
const QStringList VAKALAR{u"bos"_s,       u"tek-gun"_s,  u"ada-doluyor"_s, u"cok-kuru"_s,
                          u"ayni-tarih"_s, u"uzun-260"_s, u"bugunlu"_s,     u"uzun-1800"_s};

const QJsonObject& adaOku(const QString& vaka)
{
    static QHash<QString, QJsonObject> onbellek;
    auto it = onbellek.find(vaka);
    if (it == onbellek.end())
        it = onbellek.insert(vaka, fiksturOku(u"ada-%1.json.qz"_s.arg(vaka)).object());
    return *it;
}

QDate tarihOku(const QJsonValue& v)
{
    const QDate d = QDate::fromString(v.toString(), Qt::ISODate);
    if (!d.isValid())
        qFatal("tarih okunamadı: %s", qPrintable(v.toString()));
    return d;
}

QString tarihMetni(const QDate& d)
{
    return d.toString(Qt::ISODate);
}

// BENIOKU "Geçmiş" → grow'a verilen girdi (sırası korunur) ve ikinci bağımsız değişkeni.
std::pair<QList<OrmanAgaci>, std::optional<QDate>> gecmisOku(const QJsonObject& gecmis)
{
    QList<OrmanAgaci> agaclar;
    for (const QJsonValue& v : gecmis[u"trees"].toArray()) {
        const QJsonArray a = v.toArray();
        agaclar.append(OrmanAgaci{tarihOku(a[0]), a[1].toBool()});
    }
    std::optional<QDate> ilkGun;
    if (!gecmis[u"firstDay"].isNull())
        ilkGun = tarihOku(gecmis[u"firstDay"]);
    return {agaclar, ilkGun};
}

DogaOrmani ormanOku(const QJsonObject& o)
{
    const auto [agaclar, ilkGun] = gecmisOku(o[u"history"].toObject());
    return DogaOrmani::buyut(agaclar, ilkGun);
}

QString biyomAdi(Biyom b)
{
    switch (b) {
    case Biyom::Yesil: return u"GREEN"_s;
    case Biyom::Turkuaz: return u"TEAL"_s;
    case Biyom::Sonbahar: return u"AUTUMN"_s;
    case Biyom::Cicekli: return u"BLOSSOM"_s;
    }
    return {};
}

QString aileAdi(AgacAilesi a)
{
    switch (a) {
    case AgacAilesi::Cam: return u"PINE"_s;
    case AgacAilesi::Yuvarlak: return u"ROUND"_s;
    case AgacAilesi::Kubik: return u"BLOCKY"_s;
    case AgacAilesi::Semsiye: return u"UMBRELLA"_s;
    }
    return {};
}

QString turAdi(AdaGiydirme::Tur t)
{
    switch (t) {
    case AdaGiydirme::Tur::Ot: return u"GRASS"_s;
    case AdaGiydirme::Tur::Cali: return u"BUSH"_s;
    case AdaGiydirme::Tur::Kaya: return u"BOULDER"_s;
    case AdaGiydirme::Tur::Sivri: return u"SPIRE"_s;
    }
    return {};
}

QString jsonMetni(const QJsonArray& a)
{
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}

QString yerMetni(const Yer& y)
{
    return jsonMetni(QJsonArray{y.no, fMetin(y.x), fMetin(y.y), fMetin(y.z), y.koru, aileAdi(y.aile)});
}

QString dikimMetni(const Dikim& d)
{
    return jsonMetni(QJsonArray{d.yer.no, tarihMetni(d.tarih), d.tamam});
}

QString parcaMetni(const AdaGiydirme::Parca& p)
{
    return jsonMetni(QJsonArray{turAdi(p.tur), p.model, p.renk, fMetin(p.x), fMetin(p.y), fMetin(p.z), fMetin(p.yaw),
                                fMetin(p.olcek), fMetin(p.yaricap), fMetin(p.faz), p.obek});
}

// BENIOKU "Örnek"
QString ornekMetni(const ModelOrnegi& m)
{
    const int salinim = m.salinim == Salinim::Yok ? 0 : (m.salinim == Salinim::Agac ? 1 : 2);
    return jsonMetni(QJsonArray{m.model, m.renk, fMetin(m.x), fMetin(m.y), fMetin(m.z), fMetin(m.yaw), fMetin(m.olcek),
                                salinim, fMetin(m.faz), m.zemin});
}

// Listeleri sırayla karşılaştırır; ilk farkı (ya da uzunluk farkını) yer adıyla QFAIL eder.
template <class T, class F>
bool ayniListe(const QList<T>& bulunan, const QJsonArray& beklenen, F metin, const QString& yer)
{
    const qsizetype n = std::min(bulunan.size(), beklenen.size());
    for (qsizetype i = 0; i < n; ++i) {
        const QString b = metin(bulunan[i]);
        const QString e = jsonMetni(beklenen[i].toArray());
        if (b != e) {
            QTest::qFail(qPrintable(u"%1 %2: beklenen %3, bulunan %4"_s.arg(yer).arg(i).arg(e, b)), __FILE__, __LINE__);
            return false;
        }
    }
    if (bulunan.size() != beklenen.size()) {
        const QString ileti = u"%1 sayısı: beklenen %2, bulunan %3"_s.arg(yer).arg(beklenen.size()).arg(bulunan.size());
        QTest::qFail(qPrintable(ileti), __FILE__, __LINE__);
        return false;
    }
    return true;
}

// Bir ormanın bütün dikimleri ada ada: [ada no, yer no, tarih, tamam].
QStringList dikimDizisi(const DogaOrmani& orman)
{
    QStringList l;
    for (const DogaAdasi& ada : orman.adalar()) {
        for (const Dikim& d : ada.dikimler())
            l.append(u"%1/%2/%3/%4"_s.arg(ada.no()).arg(d.yer.no).arg(tarihMetni(d.tarih),
                                                                      d.tamam ? u"true"_s : u"false"_s));
    }
    return l;
}

} // namespace

// Orman büyütme ve ada giydirme: Kotlin NatureForest.grow/lookFor ve IslandDressing'in çevirisi altın
// ada-<vaka>.json.qz ve sahne-<vaka>.json.qz'e karşı (MasaustuAltinDokumTest). Girdi yalnız fikstürün geçmişi.
class TstOrmanBuyume : public QObject {
    Q_OBJECT
private slots:
    void dikimler_altin()
    {
        int adaSayisi = 0;
        int dikimSayisi = 0;
        for (const QString& vaka : VAKALAR) {
            const QJsonObject& o = adaOku(vaka);
            const DogaOrmani orman = ormanOku(o);
            QCOMPARE(QString::number(orman.tohum()), o[u"seed"].toString());
            const QJsonArray adalar = o[u"islands"].toArray();
            QCOMPARE(orman.adalar().size(), adalar.size());
            for (qsizetype i = 0; i < adalar.size(); ++i) {
                const QJsonObject e = adalar[i].toObject();
                const DogaAdasi& ada = orman.adalar()[i];
                const QString yer = u"%1 ada %2"_s.arg(vaka).arg(i);
                QCOMPARE(ada.no(), e[u"index"].toInt());
                QCOMPARE(ada.tohum(), orman.tohum());
                const QJsonArray off = e[u"offset"].toArray();
                QCOMPARE(fMetin(ada.offX()), off[0].toString());
                QCOMPARE(fMetin(ada.offY()), off[1].toString());
                QCOMPARE(fMetin(ada.offZ()), off[2].toString());
                QCOMPARE(biyomAdi(ada.biyom()), e[u"biome"].toString());
                QCOMPARE(ada.dolu(), e[u"isFull"].toBool());
                const QJsonArray sinir = e[u"bounds"].toArray();
                QCOMPARE(fMetin(ada.arazi().minX), sinir[0].toString());
                QCOMPARE(fMetin(ada.arazi().maxZ), sinir[3].toString());
                QCOMPARE(ada.arazi().levhalar.size(), e[u"slabs"].toArray().size());
                QList<int> renkler;
                for (const QJsonValue& v : e[u"slabColours"].toArray())
                    renkler.append(v.toInt());
                QCOMPARE(ada.levhaRenkleri(), renkler);
                if (!ayniListe(ada.plan().yerler, e[u"spots"][u"list"].toArray(), yerMetni, yer + u" yer"_s))
                    return;
                if (!ayniListe(ada.dikimler(), e[u"plantings"].toArray(), dikimMetni, yer + u" dikim"_s))
                    return;
                ++adaSayisi;
                dikimSayisi += int(ada.dikimler().size());
            }
            // Her geçmiş günü bir dikim; son ada hep açık.
            QCOMPARE(qsizetype(dikimDizisi(orman).size()), o[u"history"][u"trees"].toArray().size());
            QVERIFY(!orman.adalar().last().dolu());
        }
        QCOMPARE(adaSayisi, 1 + 1 + 1 + 3 + 1 + 17 + 1 + 114);
        QVERIFY(dikimSayisi > 2000);
    }

    void giydirme_altin()
    {
        int adaSayisi = 0;
        int colluAda = 0;
        int bugunluAda = 0;
        int kuruTutam = 0;
        for (const QString& vaka : VAKALAR) {
            const QJsonObject& o = adaOku(vaka);
            const DogaOrmani orman = ormanOku(o);
            const QJsonArray adalar = o[u"islands"].toArray();
            for (qsizetype i = 0; i < adalar.size(); ++i) {
                const QJsonObject e = adalar[i].toObject();
                if (!e.contains(u"props"))
                    continue;
                const DogaAdasi& ada = orman.adalar()[i];
                const QString yer = u"%1 ada %2"_s.arg(vaka).arg(i);

                // Kotlin layout: yerel, sırasıyla.
                const QList<AdaGiydirme::Parca>& parcalar = ada.giydirmeParcalari();
                if (!ayniListe(parcalar, e[u"props"].toArray(), parcaMetni, yer + u" parça"_s))
                    return;
                QVERIFY(&ada.giydirmeParcalari() == &parcalar); // bir kez kurulur

                // Kotlin desert.isEmpty, dressed = dressingOf(island, false), son adada dressingOf(island, true).
                QCOMPARE(ada.col().bos(), e[u"desertEmpty"].toBool());
                if (!ayniListe(AdaGiydirme::giydir(ada, false), e[u"dressed"].toArray(), ornekMetni,
                               yer + u" giydirme"_s))
                    return;
                const bool son = i == adalar.size() - 1;
                QCOMPARE(e[u"dressedToday"].isArray(), son);
                // Öbür adalar dolu: bugünlü biçim dressed'in aynısı.
                const QJsonArray bugunlu = son ? e[u"dressedToday"].toArray() : e[u"dressed"].toArray();
                if (!ayniListe(AdaGiydirme::giydir(ada, true), bugunlu, ornekMetni, yer + u" bugünlü giydirme"_s))
                    return;
                // Kotlin dryTufts: dress'in sonu, çölden bağımsız.
                const QList<ModelOrnegi> tutamlar = AdaGiydirme::kuruTutamlar(ada);
                kuruTutam += int(tutamlar.size());
                ++adaSayisi;
                colluAda += ada.col().bos() ? 0 : 1;
                bugunluAda += son && bugunlu != e[u"dressed"].toArray() ? 1 : 0;
            }
        }
        QCOMPARE(adaSayisi, 25);
        QVERIFY(colluAda >= 15);
        QVERIFY(bugunluAda >= 1); // bugünün yerinin yeşil tutulması giydirmeyi değiştirir
        QVERIFY(kuruTutam > 0);
    }

    // Çöle bağlı dallar (Kotlin dress) yapay bir çölle: bir öbeğin bir çalısı çölde ise öbek bütün gider; çöldeki ot
    // ve kaya kuru renge döner, sivri rengini korur; tutam yargısı kuru tutamları süzer; boş yargı çölsüz sayılır.
    void giydirme_col_dallari()
    {
        const DogaOrmani orman = ormanOku(adaOku(u"uzun-260"_s));
        // Çalı öbeği, ot, kaya ve sivrisi olan, kurumuş ağaçlı bir ada.
        const DogaAdasi* ada = nullptr;
        for (const DogaAdasi& a : orman.adalar()) {
            const QList<AdaGiydirme::Parca>& p = a.giydirmeParcalari();
            const auto var = [&](AdaGiydirme::Tur t) {
                return std::any_of(p.cbegin(), p.cend(), [&](const AdaGiydirme::Parca& x) { return x.tur == t; });
            };
            if (var(AdaGiydirme::Tur::Cali) && var(AdaGiydirme::Tur::Ot) && var(AdaGiydirme::Tur::Kaya)
                && var(AdaGiydirme::Tur::Sivri) && !AdaGiydirme::kuruTutamlar(a).isEmpty()) {
                ada = &a;
                break;
            }
        }
        QVERIFY(ada);
        const QList<AdaGiydirme::Parca>& parcalar = ada->giydirmeParcalari();
        const BiyomPaleti& p = palet(ada->biyom());
        const QList<ModelOrnegi> tutamlar = AdaGiydirme::kuruTutamlar(*ada);

        // Çölsüz: her parça kendi renginde, sonra bütün kuru tutamlar. Boş yargı aynı.
        const AdaGiydirme::Yerde hicbiri = [](float, float) { return false; };
        const QList<ModelOrnegi> yesil = AdaGiydirme::giydir(*ada, hicbiri);
        QCOMPARE(yesil.size(), parcalar.size() + tutamlar.size());
        for (qsizetype i = 0; i < parcalar.size(); ++i)
            QCOMPARE(yesil[i].renk, parcalar[i].renk);
        QCOMPARE(ornekMetni(yesil.last()), ornekMetni(tutamlar.last()));
        QCOMPARE(AdaGiydirme::giydir(*ada, AdaGiydirme::Yerde()).size(), yesil.size());

        // Çöl: ilk öbeğin yalnız ilk çalısının tam yeri, her otun ve kayanın ve sivrinin yeri.
        const auto ilkCali = std::find_if(parcalar.cbegin(), parcalar.cend(),
                                          [](const AdaGiydirme::Parca& x) { return x.tur == AdaGiydirme::Tur::Cali; });
        const int obek = ilkCali->obek;
        const float cx = ilkCali->x;
        const float cz = ilkCali->z;
        const AdaGiydirme::Yerde col = [&](float x, float z) {
            if (x == cx && z == cz)
                return true;
            return std::any_of(parcalar.cbegin(), parcalar.cend(), [&](const AdaGiydirme::Parca& y) {
                return y.tur != AdaGiydirme::Tur::Cali && y.x == x && y.z == z;
            });
        };
        int kalanTutam = 0;
        const AdaGiydirme::Yerde tutam = [&](float, float) { return (kalanTutam++ % 2) == 0; };
        const QList<ModelOrnegi> giyik = AdaGiydirme::giydir(*ada, col, tutam);
        qsizetype j = 0;
        int giden = 0;
        for (const AdaGiydirme::Parca& x : parcalar) {
            if (x.tur == AdaGiydirme::Tur::Cali && x.obek == obek) {
                ++giden; // öbeğin bütün çalıları gider (çölde olmayanlar da)
                continue;
            }
            QVERIFY(j < giyik.size());
            QCOMPARE(giyik[j].model, x.model);
            switch (x.tur) {
            case AdaGiydirme::Tur::Ot: QCOMPARE(giyik[j].renk, p.kuruOt); break;
            case AdaGiydirme::Tur::Kaya: QCOMPARE(giyik[j].renk, p.kuruKaya); break;
            case AdaGiydirme::Tur::Sivri: QCOMPARE(giyik[j].renk, x.renk); break;
            case AdaGiydirme::Tur::Cali: QCOMPARE(giyik[j].renk, x.renk); break; // başka öbek, çölde değil
            }
            ++j;
        }
        QVERIFY(giden >= 1);
        // Kuru tutamlar: tutam yargısının kalır dedikleri (sırayla her ikinci), adanın kendi koordinatında sorulur.
        QCOMPARE(giyik.size(), j + (tutamlar.size() + 1) / 2);
        for (qsizetype t = 0; t < tutamlar.size(); t += 2)
            QCOMPARE(ornekMetni(giyik[j + t / 2]), ornekMetni(tutamlar[t]));
    }

    void bugunun_gorunusu_altin()
    {
        for (const QString& vaka : VAKALAR) {
            const QJsonObject s = fiksturOku(u"sahne-%1.json.qz"_s.arg(vaka)).object();
            QCOMPARE(s[u"generation"].toInt(), DogaOrmani::NESIL);
            const DogaOrmani orman = ormanOku(s);
            QCOMPARE(QString::number(orman.tohum()), s[u"seed"].toString());
            QCOMPARE(orman.adalar().size(), s[u"islandCount"].toInteger());
            const auto [adaSirasi, yer] = orman.bugununYeri();
            QCOMPARE(adaSirasi, int(orman.adalar().size()) - 1);
            if (s.contains(u"todaySpot")) {
                QCOMPARE(adaSirasi, s[u"todaySpot"][u"island"].toInt());
                QCOMPARE(yer.no, s[u"todaySpot"][u"spot"].toInt());
            }
            const QDate bugun = tarihOku(s[u"history"][u"today"]);
            const AgacGorunusu g = *orman.bugununGorunusu(bugun);
            const QJsonObject e = s[u"todayLook"].toObject();
            QCOMPARE(g.model, e[u"model"].toString());
            QCOMPARE(g.renk, e[u"colour"].toInt());
            QCOMPARE(fMetin(g.olcek), e[u"scale"].toString());
            QCOMPARE(fMetin(g.yaw), e[u"yaw"].toString());
            // todayLook = lookFor(todaySpot, son adanın biyomu, gün)
            const AgacGorunusu h = *DogaOrmani::gorunusIcin(yer, orman.adalar().last().biyom(), bugun);
            QCOMPARE(h.model, g.model);
            QCOMPARE(fMetin(h.olcek), fMetin(g.olcek));
        }

        // Kotlin TreeSizes
        QCOMPARE(AgacBoylari::tacYaricapi(u"Tree_1_A"_s), 1.9346f);
        QCOMPARE(AgacBoylari::yukseklik(u"Tree_4_C"_s), 10.7740f);
        QCOMPARE(AgacBoylari::yukseklik(u"Tree_Bare_2_C"_s), 7.6136f);
        QCOMPARE(AgacBoylari::modeller().size(), 32);
        QCOMPARE(AgacBoylari::ciplaklar().size(), 6);
        for (const QString& m : AgacBoylari::ciplaklar())
            QVERIFY(AgacBoylari::modeller().contains(m));
        for (AgacAilesi a : {AgacAilesi::Cam, AgacAilesi::Yuvarlak, AgacAilesi::Kubik, AgacAilesi::Semsiye}) {
            for (const QString& m : aileModelleri(a))
                QVERIFY(AgacBoylari::modeller().contains(m));
        }
    }

    // ayni-tarih: aynı tarihte true+false ve false+true, karışık sırada. grow (tarih, !tamam) ile kararlı sıralar.
    void ayni_tarih_sirasi()
    {
        const QJsonObject o = adaOku(u"ayni-tarih"_s);
        const auto [agaclar, ilkGun] = gecmisOku(o[u"history"].toObject());
        const DogaOrmani orman = DogaOrmani::buyut(agaclar, ilkGun);
        QCOMPARE(orman.adalar().size(), 1);
        const QList<Dikim>& dikimler = orman.adalar()[0].dikimler();
        QCOMPARE(dikimler.size(), agaclar.size());
        int ayniGun = 0;
        for (qsizetype i = 1; i < dikimler.size(); ++i) {
            QVERIFY(dikimler[i - 1].tarih <= dikimler[i].tarih);
            if (dikimler[i - 1].tarih == dikimler[i].tarih) {
                QVERIFY(dikimler[i - 1].tamam); // sağlıklı önce
                QVERIFY(!dikimler[i].tamam);
                ++ayniGun;
            }
        }
        QCOMPARE(ayniGun, 2);
        QVERIFY(ayniListe(dikimler, o[u"islands"][0][u"plantings"].toArray(), dikimMetni, u"ayni-tarih dikim"_s));

        // Girdi sırası sonucu değiştirmez.
        QList<OrmanAgaci> ters = agaclar;
        std::reverse(ters.begin(), ters.end());
        QCOMPARE(dikimDizisi(DogaOrmani::buyut(ters)), dikimDizisi(orman));
    }

    // uzun-260'a bir gün eklemek eski 260 dikimin yerini oynatmaz (tohum en eski günden; dolum yalnız ileri).
    void sona_eklenen_gun_eskiyi_oynatmaz()
    {
        const auto [agaclar, ilkGun] = gecmisOku(adaOku(u"uzun-260"_s)[u"history"].toObject());
        QCOMPARE(agaclar.size(), 260);
        const DogaOrmani eski = DogaOrmani::buyut(agaclar);
        const QStringList eskiDikimler = dikimDizisi(eski);
        QDate son = agaclar.first().tarih;
        for (const OrmanAgaci& a : agaclar)
            son = std::max(son, a.tarih);
        for (bool tamam : {true, false}) {
            QList<OrmanAgaci> yeni = agaclar;
            yeni.append(OrmanAgaci{son.addDays(1), tamam});
            const DogaOrmani orman = DogaOrmani::buyut(yeni);
            QCOMPARE(orman.tohum(), eski.tohum());
            const QStringList dikimler = dikimDizisi(orman);
            QCOMPARE(dikimler.size(), 261);
            QCOMPARE(dikimler.mid(0, 260), eskiDikimler);
            // Sağlıklı yeni gün dünün "bugününün yeri"ne düşer.
            if (tamam) {
                const auto [adaSirasi, yer] = eski.bugununYeri();
                QCOMPARE(dikimler.last(), u"%1/%2/%3/true"_s.arg(eski.adalar()[adaSirasi].no()).arg(yer.no).arg(
                                              tarihMetni(son.addDays(1))));
            }
        }
    }

    // Boş geçmiş ilk günden tohumlanır; ilkGun yoksa tohum 0 (Kotlin seedFor).
    void bos_gecmis_tohumu()
    {
        const QDate gun(2026, 1, 5);
        QCOMPARE(epochGunu(gun), qint64(20458));
        QCOMPARE(epochGunu(QDate(1970, 1, 1)), qint64(0));
        QCOMPARE(epochGunu(QDate(1969, 12, 31)), qint64(-1));
        const DogaOrmani orman = DogaOrmani::buyut({}, gun);
        QCOMPARE(orman.tohum(), qint64(20458));
        QCOMPARE(orman.adalar().size(), 1);
        QVERIFY(orman.adalar()[0].dikimler().isEmpty());
        QCOMPARE(DogaOrmani::buyut({}).tohum(), qint64(0));
        // Geçmiş varsa ilkGun yok sayılır: en eski gün.
        const QList<OrmanAgaci> iki{{QDate(2026, 1, 7), true}, {QDate(2026, 1, 6), false}};
        QCOMPARE(DogaOrmani::buyut(iki, gun).tohum(), qint64(20459));
    }

    // Geçersiz tarih (Kotlin'de olamaz) yanlış tohum vermez: girdisi yok sayılır, geçersiz ilk gün verilmemiş sayılır.
    void gecersiz_tarih_yok_sayilir()
    {
        const QList<OrmanAgaci> iki{{QDate(2026, 1, 7), true}, {QDate(2026, 1, 6), false}};
        QList<OrmanAgaci> bozuk = iki;
        bozuk.insert(1, OrmanAgaci{QDate(), true});
        const DogaOrmani orman = DogaOrmani::buyut(bozuk);
        QCOMPARE(orman.tohum(), qint64(20459));
        QCOMPARE(dikimDizisi(orman), dikimDizisi(DogaOrmani::buyut(iki)));
        QCOMPARE(DogaOrmani::buyut({}, QDate()).tohum(), qint64(0));
        QCOMPARE(DogaOrmani::buyut({OrmanAgaci{QDate(), false}}, QDate(2026, 1, 5)).tohum(), qint64(20458));

        // Görünüş girişleri geçersiz günde çökmez, boş döner; geçerli günde dolu.
        const auto [adaNo, yer] = orman.bugununYeri();
        QVERIFY(!orman.bugununGorunusu(QDate()).has_value());
        QVERIFY(!DogaOrmani::gorunusIcin(yer, orman.adalar()[adaNo].biyom(), QDate()).has_value());
        QVERIFY(orman.bugununGorunusu(QDate(2026, 1, 8)).has_value());
    }
};

QTEST_GUILESS_MAIN(TstOrmanBuyume)
#include "tst_orman_buyume.moc"
