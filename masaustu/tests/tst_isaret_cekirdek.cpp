// İşaret çekirdeği (okuma araçları Task 2): not/yer_imi eşitleme belgeleri (Android OkumaAdAlanlariTest,
// EsitlemeMotoruTest.notBelgesi; fikstür tests/veri/isaret-sozlesme.json), vurgu renkleri
// (ReaderHighlightPalette), düzenleme planı (AnnotationNoteEditPlannerTest'in birebir karşılıkları) ve konumlar
// (createHighlightLocatorPair, HerkulBookReader.selectionInfo, newSectionNoteSession, addBookmark).

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QtTest>

#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/Konum.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

QJsonObject sozlesme()
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/isaret-sozlesme.json"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object();
}

QSet<QString> anahtarlar(const QJsonObject& o)
{
    const QStringList l = o.keys();
    return {l.begin(), l.end()};
}

QSet<QString> kume(const QJsonArray& dizi)
{
    QSet<QString> k;
    for (const QJsonValue& v : dizi)
        k.insert(v.toString());
    return k;
}

QJsonObject nesne(const QString& json)
{
    QJsonParseError hata;
    const QJsonDocument d = QJsonDocument::fromJson(json.toUtf8(), &hata);
    if (hata.error != QJsonParseError::NoError || !d.isObject())
        qFatal("JSON nesnesi değil: %s", qPrintable(json));
    return d.object();
}

bool uuidMi(const QString& s)
{
    static const QRegularExpression desen(
        u"^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$"_s);
    return desen.match(s).hasMatch();
}

// Anahtarlar metinde verilen sırayla geçiyor mu.
bool sirali(const QString& json, const QStringList& sira)
{
    qsizetype onceki = -1;
    for (const QString& ad : sira) {
        const qsizetype i = json.indexOf(u'"' + ad + u"\":"_s);
        if (i <= onceki)
            return false;
        onceki = i;
    }
    return true;
}

// AnnotationNoteEditPlannerTest
const QString METIN = u"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"_s;

Isaret isaret(const QString& anahtar, int bas, int son, const QString& tur = u"underline"_s,
              const QString& renk = u"red"_s, const QString& notMetni = {}, qint64 olusturma = 100)
{
    Isaret i;
    i.anahtar = anahtar;
    i.kitap = u"book"_s;
    i.bolum = 2;
    i.bas = bas;
    i.son = son;
    i.secili = METIN.mid(bas, son - bas);
    i.notMetni = notMetni;
    i.renk = renk;
    i.tur = tur;
    i.olusturma = olusturma;
    i.guncelleme = olusturma;
    return i;
}

const QString CUMLE_METNI = u"Opening text. Sentence A is here. Closing text."_s;

// Bölüm 3; basılı sayfalar 311, 312 (ya da numarasız).
Bolum bolum(bool basili = true)
{
    Bolum b;
    b.sira = 3;
    b.baslik = u"Bölüm"_s;
    b.metin = CUMLE_METNI;
    b.sayfalar = {Sayfa{basili ? std::optional<int>(311) : std::nullopt, {}, {}},
                  Sayfa{basili ? std::optional<int>(312) : std::nullopt, {}, {}}};
    return b;
}

} // namespace

class IsaretCekirdekSinamasi : public QObject {
    Q_OBJECT

private slots:
    // --- Sözleşme ---

    void not_belgesi_11_alan()
    {
        const QJsonObject s = sozlesme();
        for (const QString& ad : {u"not"_s, u"not_motor"_s}) {
            const QJsonObject ornek = s.value(ad).toObject();
            const QJsonObject belge = ornek.value(u"belge"_s).toObject();
            const Isaret i = Isaret::belgeden(ornek.value(u"anahtar"_s).toString(), belge, 5000);
            const QJsonObject geri = i.belge();
            QCOMPARE(anahtarlar(geri).size(), 11);
            QCOMPARE(anahtarlar(geri), kume(ornek.value(u"alanlar"_s).toArray()));
            QCOMPARE(geri, belge);
        }
        const QJsonObject belge = s.value(u"not"_s).toObject().value(u"belge"_s).toObject();
        const Isaret i = Isaret::belgeden(u"s1"_s, belge, 5000);
        QCOMPARE(i.anahtar, u"s1"_s);
        QCOMPARE(i.kitap, u"herkul:x"_s);
        QCOMPARE(i.bolum, 1);
        QCOMPARE(i.son, 5);
        QCOMPARE(i.basKonum, std::optional<QString>(u"{\"a\":1}"_s));
        QCOMPARE(i.sonKonum, std::nullopt);
        QCOMPARE(i.secili, u"seçim"_s);
        QCOMPARE(i.notMetni, u"not"_s);
        QCOMPARE(i.renk, u"sari"_s);
        QCOMPARE(i.olusturma, 100);
        QCOMPARE(i.guncelleme, 5000);
        QVERIFY(i.notlu());
        // Konum JSON nesnesi olarak değil dize olarak gider.
        QVERIFY(i.belge().value(u"startLocatorJson"_s).isString());
        QCOMPARE(i.belge().value(u"startLocatorJson"_s).toString(), u"{\"a\":1}"_s);
    }

    void yer_imi_belgesi_6_alan()
    {
        const QJsonObject ornek = sozlesme().value(u"yer_imi"_s).toObject();
        const QJsonObject belge = ornek.value(u"belge"_s).toObject();
        const YerImi y = YerImi::belgeden(u"y1"_s, belge, 5000);
        QCOMPARE(y.kitap, u"herkul:x"_s);
        QCOMPARE(y.bolum, 2);
        QCOMPARE(y.konum, 0.5);
        QCOMPARE(y.konumJson, std::nullopt);
        QCOMPARE(y.baslik, u"Başlık"_s);
        QCOMPARE(y.olusturma, 10);
        QCOMPARE(y.guncelleme, 5000);
        const QJsonObject geri = y.belge();
        QCOMPARE(anahtarlar(geri), kume(ornek.value(u"alanlar"_s).toArray()));
        QCOMPARE(geri, belge);
        QVERIFY(geri.value(u"locatorJson"_s).isNull());
    }

    void eksik_alanlar_varsayilanla()
    {
        const QJsonObject belge{{u"bookId"_s, u"herkul:x"_s}};
        const Isaret i = Isaret::belgeden(u"k"_s, belge, 9000);
        QCOMPARE(i.kitap, u"herkul:x"_s);
        QCOMPARE(i.tur, u"highlight"_s);
        QCOMPARE(i.olusturma, 9000);
        QCOMPARE(i.guncelleme, 9000);
        QCOMPARE(i.bolum, 0);
        QCOMPARE(i.bas, 0);
        QCOMPARE(i.son, 0);
        QCOMPARE(i.basKonum, std::nullopt);
        QCOMPARE(i.sonKonum, std::nullopt);
        QCOMPARE(i.secili, QString());
        QCOMPARE(i.notMetni, QString());
        QCOMPARE(i.renk, QString());
        QVERIFY(!i.notlu());

        const YerImi y = YerImi::belgeden(u"y"_s, belge, 9000);
        QCOMPARE(y.konum, 0.0);
        QCOMPARE(y.baslik, QString());
        QCOMPARE(y.olusturma, 9000);
        QCOMPARE(y.konumJson, std::nullopt);
    }

    void bilinmeyen_alan_korunur()
    {
        QJsonObject taban = sozlesme().value(u"not"_s).toObject().value(u"belge"_s).toObject();
        taban.insert(u"gelecek"_s, 1);
        Isaret i = Isaret::belgeden(u"s1"_s, taban, 5000);
        i.notMetni = u"yeni"_s;
        const QJsonObject yeni = i.belge(taban);
        QCOMPARE(yeni.value(u"gelecek"_s), QJsonValue(1));
        QCOMPARE(yeni.value(u"note"_s).toString(), u"yeni"_s);
        QCOMPARE(yeni.size(), 12);

        QJsonObject yTaban = sozlesme().value(u"yer_imi"_s).toObject().value(u"belge"_s).toObject();
        yTaban.insert(u"gelecek"_s, 1);
        const YerImi y = YerImi::belgeden(u"y1"_s, yTaban, 5000);
        QCOMPARE(y.belge(yTaban).value(u"gelecek"_s), QJsonValue(1));
    }

    void null_locator_null_yazilir()
    {
        Isaret i;
        i.kitap = u"k"_s;
        const QJsonObject b = i.belge();
        QVERIFY(b.contains(u"startLocatorJson"_s));
        QVERIFY(b.value(u"startLocatorJson"_s).isNull());
        QVERIFY(b.contains(u"endLocatorJson"_s));
        QVERIFY(b.value(u"endLocatorJson"_s).isNull());
        // Dolu konum yazılır; geri okununca dize olarak gelir.
        i.sonKonum = u"{\"b\":2}"_s;
        QCOMPARE(Isaret::belgeden(u"x"_s, i.belge(), 1).sonKonum, std::optional<QString>(u"{\"b\":2}"_s));

        YerImi y;
        QVERIFY(y.belge().contains(u"locatorJson"_s));
        QVERIFY(y.belge().value(u"locatorJson"_s).isNull());
    }

    void yer_imi_karakter_kodu()
    {
        QCOMPARE(YerImi::karakterKonumu(1234), -1235.0);
        QCOMPARE(YerImi::karakterKonumu(-5), -1.0);
        YerImi y;
        y.konum = YerImi::karakterKonumu(1234);
        QCOMPARE(y.karakter(), std::optional<int>(1234));
        QCOMPARE(y.belge().value(u"position"_s).toDouble(), -1235.0);
        y.konum = 3.0;
        QCOMPARE(y.karakter(), std::nullopt);
        y.konum = 0.0;
        QCOMPARE(y.karakter(), std::nullopt);
    }

    void anahtar_uuid_bicimi()
    {
        const QString a = yeniAnahtar();
        const QString b = yeniAnahtar();
        QVERIFY2(uuidMi(a), qPrintable(a));
        QVERIFY2(uuidMi(b), qPrintable(b));
        QCOMPARE(a.size(), 36);
        QVERIFY(a != b);
    }

    // --- Renk ---

    void renk_basvurusu()
    {
        QCOMPARE(renkBasvurusu(2, u"highlight"_s), u"@highlight-slot:2:40"_s);
        QCOMPARE(renkBasvurusu(9, u"underline"_s), u"@highlight-slot:5:FF"_s);
        QCOMPARE(renkBasvurusu(-1, u"section"_s), u"@highlight-slot:0:40"_s);
        QCOMPARE(VARSAYILAN_PALET.size(), 6);
        QCOMPARE(NOT_RENGI, u"#40D6C58D"_s);
        QCOMPARE(BOLUM_NOTU_RENGI, u"#00000000"_s);
    }

    void renk_cozumu()
    {
        QCOMPARE(renkCoz(u"@highlight-slot:2:40"_s, false).rgba(), QRgb(0x40A7B59D));
        QCOMPARE(renkCoz(u"@highlight-slot:5:FF"_s, true).rgba(), QRgb(0xFFAFB0AC));
        QCOMPARE(renkCoz(u"@highlight-slot:1"_s, false).rgba(), QRgb(0xFFCFA09A));   // alfasız → opak
        QCOMPARE(renkCoz(u"#40D6C58D"_s, false).rgba(), QRgb(0x40D6C58D));
        QCOMPARE(renkCoz(u"#FFEB3B"_s, false).rgba(), QRgb(0xFFFFEB3B));
        QCOMPARE(renkCoz(u"#00000000"_s, false).rgba(), QRgb(0x00000000));
        QCOMPARE(renkCoz(u"sari"_s, false).rgba(), QRgb(0xFFDDC07E));
        QCOMPARE(renkCoz(u"sari"_s, true).rgba(), QRgb(0xFF8A6F3A));
        QCOMPARE(renkCoz(u" sari "_s, false).rgba(), QRgb(0xFFDDC07E));   // parseColor'ın tanımadığı ad
        QCOMPARE(renkCoz(u"@highlight-slot:9:40"_s, false).rgba(), QRgb(0xFFDDC07E));
        QCOMPARE(renkCoz(QString(), true).rgba(), QRgb(0xFF8A6F3A));
    }

    // resolveReaderHighlightColor: metin kırpılıp '#' atılarak palette aranır (saklanan alfa korunur), palette
    // olmayan metin yalnız tam "#RRGGBB"/"#AARRGGBB" ise kendisidir (Color.parseColor), gerisi goldSoft.
    void renk_cozumu_paleti_kirpip_arar()
    {
        QCOMPARE(renkCoz(u"D6C58D"_s, false).rgba(), QRgb(0xFFD6C58D));
        QCOMPARE(renkCoz(u" #D6C58D"_s, false).rgba(), QRgb(0xFFD6C58D));
        QCOMPARE(renkCoz(u"40D6C58D"_s, false).rgba(), QRgb(0x40D6C58D));
        QCOMPARE(renkCoz(u" #40cfa09a "_s, true).rgba(), QRgb(0x40CFA09A));
        QCOMPARE(renkCoz(u"123456"_s, false).rgba(), QRgb(0xFFDDC07E));    // paletsiz, '#'sız: parseColor reddeder
        QCOMPARE(renkCoz(u" #123456"_s, false).rgba(), QRgb(0xFFDDC07E));  // paletsiz, boşluklu
        QCOMPARE(renkCoz(u"#ABC"_s, false).rgba(), QRgb(0xFFDDC07E));      // 3 hane palette yok, parseColor reddeder
        QCOMPARE(renkCoz(u"#ZZD6C58D"_s, true).rgba(), QRgb(0xFF8A6F3A));  // RGB palette ama alfa bozuk: parseColor reddeder
    }

    void renk_yuvasi()
    {
        QCOMPARE(renkYuvasi(u"#40CFA09A"_s), std::optional<int>(1));
        QCOMPARE(renkYuvasi(u"#cfa09a"_s), std::optional<int>(1));
        QCOMPARE(renkYuvasi(u"@highlight-slot:4:FF"_s), std::optional<int>(4));
        QCOMPARE(renkYuvasi(u"#123456"_s), std::nullopt);
        QCOMPARE(renkYuvasi(u"sari"_s), std::nullopt);
    }

    // --- Planlayıcı (AnnotationNoteEditPlannerTest) ---

    // P44 öncesi Android eşi notlu bir işaretle kuruluydu; notlu işaret artık korunduğu için ilk işaret notsuz (kırpma
    // kuralı notsuzda aynı).
    void replacementUpdatesLeftRemainderDeletesCoveredNoteAndInsertsNewCoverage()
    {
        const Isaret ilk = isaret(u"1"_s, 10, 20, u"underline"_s, u"red"_s);
        const Isaret ikinci = isaret(u"2"_s, 22, 25, u"underline"_s, u"green"_s);

        const IsaretPlani plan = araligiDegistir({ilk, ikinci}, METIN, u"book"_s, 2, 15, 30, u"underline"_s,
                                                 u"blue"_s, 999);

        QCOMPARE(plan.silinen.size(), 1);
        QCOMPARE(plan.silinen.first().anahtar, u"2"_s);
        Isaret kisalan = ilk;
        kisalan.son = 15;
        kisalan.secili = METIN.mid(10, 5);
        QCOMPARE(plan.guncellenen, QList<Isaret>{kisalan});
        QCOMPARE(plan.eklenen.size(), 1);
        const Isaret& yeni = plan.eklenen.first();
        QCOMPARE(yeni.anahtar, QString());
        QCOMPARE(yeni.bas, 15);
        QCOMPARE(yeni.son, 30);
        QCOMPARE(yeni.renk, u"blue"_s);
        QCOMPARE(yeni.notMetni, QString());
        QCOMPARE(yeni.olusturma, 999);
        QCOMPARE(yeni.secili, METIN.mid(15, 15));
        QCOMPARE(yeni.tur, u"underline"_s);
        QCOMPARE(yeni.kitap, u"book"_s);
        QCOMPARE(yeni.bolum, 2);
    }

    // Review Focus: telefondaki vurgunun ortasından başlayan yeni vurgu (notsuz; notlu olan P44'le korunur).
    void ortadan_degistirme_sol_kalir_sag_kalinti()
    {
        Isaret ozgun = isaret(u"7"_s, 10, 30, u"underline"_s, u"red"_s, QString(), 123);
        ozgun.basKonum = u"{\"eski\":1}"_s;
        ozgun.sonKonum = u"{\"eski\":2}"_s;

        const IsaretPlani plan = araligiDegistir({ozgun}, METIN, u"book"_s, 2, 15, 20, u"underline"_s,
                                                 u"blue"_s, 999);

        QVERIFY(plan.silinen.isEmpty());
        Isaret sol = ozgun;
        sol.son = 15;
        sol.secili = METIN.mid(10, 5);
        sol.basKonum.reset();   // sınır değişti: konumlar planiHazirla'da yeniden kurulur
        sol.sonKonum.reset();
        QCOMPARE(plan.guncellenen, QList<Isaret>{sol});
        QCOMPARE(plan.guncellenen.first().anahtar, u"7"_s);
        QCOMPARE(plan.eklenen.size(), 2);
        const auto renkli = [&](const QString& renk) {
            for (const Isaret& i : plan.eklenen)
                if (i.renk == renk)
                    return i;
            qFatal("renk yok");
            return Isaret{};   // Qt 6.8'de qFatal noreturn işaretli olmayabilir
        };
        const Isaret yerine = renkli(u"blue"_s);
        const Isaret sag = renkli(u"red"_s);
        QCOMPARE(yerine.bas, 15);
        QCOMPARE(yerine.son, 20);
        QCOMPARE(sag.bas, 20);
        QCOMPARE(sag.son, 30);
        QCOMPARE(sag.notMetni, QString());
        QCOMPARE(sag.olusturma, 123);
        QCOMPARE(sag.anahtar, QString());   // yeni anahtar planiHazirla'da
        QCOMPARE(sag.secili, METIN.mid(20, 10));
        QCOMPARE(sag.basKonum, std::nullopt);
        // Sıra: başa, sonra sona göre.
        QCOMPARE(plan.eklenen.first().bas, 15);
    }

    void differentAnnotationTypeIsNotPartOfPlan()
    {
        const Isaret vurgu = isaret(u"1"_s, 10, 20, u"highlight"_s, u"yellow"_s);
        const Isaret alti = isaret(u"2"_s, 10, 20, u"underline"_s, u"red"_s);

        const IsaretPlani plan = araligiDegistir({vurgu, alti}, METIN, u"book"_s, 2, 15, 25, u"underline"_s,
                                                 u"blue"_s, 999);

        for (const Isaret& i : plan.silinen)
            QVERIFY(i.anahtar != vurgu.anahtar);
        for (const Isaret& i : plan.guncellenen)
            QVERIFY(i.anahtar != vurgu.anahtar);
        for (const Isaret& i : plan.eklenen)
            QVERIFY(i.tur != u"highlight"_s);
        // Başka kitap ya da bölüm de dışarıda kalır.
        Isaret baskaBolum = alti;
        baskaBolum.bolum = 3;
        Isaret baskaKitap = alti;
        baskaKitap.kitap = u"other"_s;
        const IsaretPlani dis = araligiDegistir({baskaBolum, baskaKitap}, METIN, u"book"_s, 2, 15, 25,
                                                u"underline"_s, u"blue"_s, 999);
        QVERIFY(dis.silinen.isEmpty());
        QVERIFY(dis.guncellenen.isEmpty());
        QCOMPARE(dis.eklenen.size(), 1);
    }

    void removeInsideNoteSplitsAndKeepsNoteOnlyOnPersistedLeftPart()
    {
        const Isaret ozgun = isaret(u"7"_s, 10, 30, u"underline"_s, u"red"_s, u"memo"_s, 123);

        // Notlu işaret yalnız kendisi kaldırılınca planlanır (P44; Sil'in yolu, soru sorulmuştur).
        QVERIFY(araligiKaldir({ozgun}, METIN, u"book"_s, 2, 15, 20, u"underline"_s).bos());
        const IsaretPlani plan = araligiKaldir({ozgun}, METIN, u"book"_s, 2, 15, 20, u"underline"_s, u"7"_s);

        QVERIFY(plan.silinen.isEmpty());
        QCOMPARE(plan.guncellenen.size(), 1);
        QCOMPARE(plan.guncellenen.first().notMetni, u"memo"_s);
        QCOMPARE(plan.guncellenen.first().bas, 10);
        QCOMPARE(plan.guncellenen.first().son, 15);
        QCOMPARE(plan.eklenen.size(), 1);
        QCOMPARE(plan.eklenen.first().bas, 20);
        QCOMPARE(plan.eklenen.first().son, 30);
        QCOMPARE(plan.eklenen.first().notMetni, QString());
    }

    // Arayüz M2 (9b n1): Sil'in kendi notlu işareti başka bir notlu işaretle kısmen çakışsa da kırpılmaz, silinir.
    void removeOverlappingNoteDeletesTargetNotTrimmed()
    {
        const Isaret hedef = isaret(u"7"_s, 10, 30, u"underline"_s, u"red"_s, u"memo"_s, 123);
        const Isaret obur = isaret(u"8"_s, 25, 35, u"underline"_s, u"blue"_s, u"öbür"_s, 124);

        const IsaretPlani plan = araligiKaldir({hedef, obur}, METIN, u"book"_s, 2, 10, 30, u"underline"_s, u"7"_s);

        QCOMPARE(plan.silinen, QList<Isaret>{hedef});
        QVERIFY(plan.guncellenen.isEmpty());
        QVERIFY(plan.eklenen.isEmpty());
    }

    void removeFullyCoveredNoteDeletesItWithoutReplacement()
    {
        const Isaret ozgun = isaret(u"7"_s, 10, 20);

        const IsaretPlani plan = araligiKaldir({ozgun}, METIN, u"book"_s, 2, 5, 25, u"underline"_s);

        QCOMPARE(plan.silinen, QList<Isaret>{ozgun});
        QVERIFY(plan.guncellenen.isEmpty());
        QVERIFY(plan.eklenen.isEmpty());
    }

    // Yalnız dokunan aralıklar (eski.son == bas, eski.bas == son) kesişmez: plana girmez.
    void yalniz_dokunan_araliklar_dokunulmaz()
    {
        const QList<Isaret> mevcut{isaret(u"sol"_s, 5, 10), isaret(u"sag"_s, 20, 25)};

        const IsaretPlani degistir =
            araligiDegistir(mevcut, METIN, u"book"_s, 2, 10, 20, u"underline"_s, u"blue"_s, 500);
        QVERIFY(degistir.silinen.isEmpty());
        QVERIFY(degistir.guncellenen.isEmpty());
        QCOMPARE(degistir.eklenen.size(), 1);
        QCOMPARE(degistir.eklenen.first().bas, 10);
        QCOMPARE(degistir.eklenen.first().son, 20);

        QVERIFY(araligiKaldir(mevcut, METIN, u"book"_s, 2, 10, 20, u"underline"_s).bos());
    }

    // Özdeş aralık eskiyi tamamen örter: eski silinir, yerine yeni işaret (notsuz eski; notlu olan P44'le korunur).
    void ozdes_aralik_eskiyi_siler()
    {
        const Isaret eski = isaret(u"7"_s, 10, 20, u"underline"_s, u"red"_s);

        const IsaretPlani plan = araligiDegistir({eski}, METIN, u"book"_s, 2, 10, 20, u"underline"_s, u"blue"_s, 500);
        QCOMPARE(plan.silinen, QList<Isaret>{eski});
        QVERIFY(plan.guncellenen.isEmpty());
        QCOMPARE(plan.eklenen.size(), 1);
        QCOMPARE(plan.eklenen.first().bas, 10);
        QCOMPARE(plan.eklenen.first().son, 20);
        QCOMPARE(plan.eklenen.first().renk, u"blue"_s);
        QCOMPARE(plan.eklenen.first().notMetni, QString());

        const IsaretPlani kaldir = araligiKaldir({eski}, METIN, u"book"_s, 2, 10, 20, u"underline"_s);
        QCOMPARE(kaldir.silinen, QList<Isaret>{eski});
        QVERIFY(kaldir.guncellenen.isEmpty());
        QVERIFY(kaldir.eklenen.isEmpty());
    }

    // --- P44 "not kaybolmaz" (Görev 9b düzeltme turu 1, C1) ---

    // "Not al" kaydı (highlight, NOT_RENGI) ve bölüm notu planın dışında: vurgulama, örtme ve kaldırma onlara dokunmaz.
    void p44_not_al_kaydina_dokunulmaz()
    {
        const Isaret notAl = isaret(u"n"_s, 10, 20, TUR_VURGU, NOT_RENGI, u"notum"_s);
        Isaret bolumNotu = isaret(u"b"_s, 12, 12, TUR_BOLUM, BOLUM_NOTU_RENGI, u"bölüm"_s);
        for (const auto& [bas, son] : {std::pair{5, 25}, std::pair{15, 25}, std::pair{12, 18}, std::pair{10, 20}}) {
            const IsaretPlani p = araligiDegistir({notAl, bolumNotu}, METIN, u"book"_s, 2, bas, son, TUR_VURGU,
                                                  renkBasvurusu(0, TUR_VURGU), 999);
            QVERIFY(p.silinen.isEmpty());
            QVERIFY(p.guncellenen.isEmpty());
            QCOMPARE(p.eklenen.size(), 1);   // yalnız yeni vurgu, bütün aralıkta
            QCOMPARE(p.eklenen.first().bas, bas);
            QCOMPARE(p.eklenen.first().son, son);
            QVERIFY(araligiKaldir({notAl, bolumNotu}, METIN, u"book"_s, 2, bas, son, TUR_VURGU).bos());
        }
        // Notsuz "Not al" kaydı da (yazılmadan kalmış) dokunulmaz: metni boyamaz, vurgu değildir.
        Isaret bos = notAl;
        bos.notMetni.clear();
        QVERIFY(araligiKaldir({bos}, METIN, u"book"_s, 2, 5, 25, TUR_VURGU).bos());
    }

    // Notlu vurgu korunur: yeni vurgu yalnız çakışmayan aralıklara düşer (yarım ve iki yandan örtme); tümüyle örtülüyse
    // yeni vurgu olmaz. Aynı aralıktaki notsuz vurgu eskisi gibi kırpılır.
    void p44_notlu_vurgu_korunur()
    {
        const QString r = renkBasvurusu(1, TUR_VURGU);
        const Isaret notlu = isaret(u"v"_s, 10, 20, TUR_VURGU, renkBasvurusu(3, TUR_VURGU), u"vurgunun notu"_s);
        const Isaret notsuz = isaret(u"x"_s, 22, 28, TUR_VURGU, renkBasvurusu(2, TUR_VURGU));
        // İki yandan: [5,10) ve [20,30); notsuz [22,28) tümüyle örtülür, silinir.
        IsaretPlani p = araligiDegistir({notlu, notsuz}, METIN, u"book"_s, 2, 5, 30, TUR_VURGU, r, 999);
        QCOMPARE(p.silinen, QList<Isaret>{notsuz});
        QVERIFY(p.guncellenen.isEmpty());
        QCOMPARE(p.eklenen.size(), 2);
        QCOMPARE(std::pair(p.eklenen[0].bas, p.eklenen[0].son), std::pair(5, 10));
        QCOMPARE(std::pair(p.eklenen[1].bas, p.eklenen[1].son), std::pair(20, 30));
        for (const Isaret& e : p.eklenen) {
            QCOMPARE(e.renk, r);
            QCOMPARE(e.secili, METIN.mid(e.bas, e.son - e.bas));
            QVERIFY(e.notMetni.isEmpty());
        }
        // Yarım örtme: yalnız [20,25).
        p = araligiDegistir({notlu}, METIN, u"book"_s, 2, 15, 25, TUR_VURGU, r, 999);
        QVERIFY(p.silinen.isEmpty() && p.guncellenen.isEmpty());
        QCOMPARE(p.eklenen.size(), 1);
        QCOMPARE(std::pair(p.eklenen[0].bas, p.eklenen[0].son), std::pair(20, 25));
        // Tümüyle örtülü (içinde ya da aynısı): yeni vurgu yok.
        QVERIFY(araligiDegistir({notlu}, METIN, u"book"_s, 2, 12, 18, TUR_VURGU, r, 999).bos());
        QVERIFY(araligiDegistir({notlu}, METIN, u"book"_s, 2, 10, 20, TUR_VURGU, r, 999).bos());
        QVERIFY(korunmayanAraliklar({notlu}, u"book"_s, 2, 12, 18, TUR_VURGU).isEmpty());
        QCOMPARE(korunmayanAraliklar({notlu}, u"book"_s, 2, 5, 30, TUR_VURGU),
                 (QList<std::pair<int, int>>{{5, 10}, {20, 30}}));
        // Kaldırma: notlu vurgu yalnız kendisi istenince (Sil, soru sorulduktan sonra) gider.
        QVERIFY(araligiKaldir({notlu}, METIN, u"book"_s, 2, 5, 25, TUR_VURGU).bos());
        QCOMPARE(araligiKaldir({notlu}, METIN, u"book"_s, 2, 10, 20, TUR_VURGU, u"v"_s).silinen, QList<Isaret>{notlu});
    }

    void invalidRangeProducesEmptyPlan()
    {
        const QList<Isaret> mevcut{isaret(u"1"_s, 1, 3)};
        QVERIFY(araligiKaldir(mevcut, METIN, u"book"_s, 2, 5, 5, u"underline"_s).bos());
        QVERIFY(araligiKaldir(mevcut, METIN, u"book"_s, 2, -1, 3, u"underline"_s).bos());
        QVERIFY(araligiKaldir(mevcut, METIN, u"book"_s, 2, 0, 37, u"underline"_s).bos());
        QVERIFY(araligiDegistir(mevcut, METIN, u"book"_s, 2, 6, 5, u"underline"_s, u"blue"_s, 1).bos());
        QVERIFY(!araligiKaldir(mevcut, METIN, u"book"_s, 2, 0, 36, u"underline"_s).bos());
        QVERIFY(IsaretPlani{}.bos());
    }

    void planiHazirla_yeni_anahtar_ve_konum()
    {
        // isaret() bölüm 2'dedir; bu sınama href'i görmek için bölüm 3'te.
        Isaret ozgun = isaret(u"7"_s, 10, 30, u"underline"_s, u"red"_s, QString(), 123);
        ozgun.bolum = 3;
        IsaretPlani plan = araligiDegistir({ozgun}, METIN, u"book"_s, 3, 15, 20, u"underline"_s, u"blue"_s, 999);
        QCOMPARE(plan.eklenen.size(), 2);

        planiHazirla(plan, METIN, 3, 5555);

        QCOMPARE(plan.guncellenen.size(), 1);
        QCOMPARE(plan.guncellenen.first().anahtar, u"7"_s);
        QCOMPARE(plan.guncellenen.first().guncelleme, 5555);
        QCOMPARE(plan.eklenen.size(), 2);
        QVERIFY(uuidMi(plan.eklenen[0].anahtar));
        QVERIFY(uuidMi(plan.eklenen[1].anahtar));
        QVERIFY(plan.eklenen[0].anahtar != plan.eklenen[1].anahtar);

        QList<Isaret> hepsi = plan.guncellenen + plan.eklenen;
        for (const Isaret& i : hepsi) {
            QCOMPARE(i.guncelleme, 5555);
            QVERIFY(i.basKonum && i.sonKonum);
            const QJsonObject bas = nesne(*i.basKonum);
            const QJsonObject son = nesne(*i.sonKonum);
            QCOMPARE(bas.value(u"version"_s).toInt(), 2);
            QCOMPARE(son.value(u"version"_s).toInt(), 2);
            QCOMPARE(bas.value(u"textPosition"_s).toInt(), i.bas);
            QCOMPARE(son.value(u"textPosition"_s).toInt(), i.son);
            QCOMPARE(bas.value(u"textLength"_s).toInt(), METIN.size());
            QCOMPARE(bas.value(u"exact"_s).toString(), i.secili);
            QVERIFY(bas.value(u"prefix"_s).toString().size() <= 32);
            QCOMPARE(bas.value(u"prefix"_s).toString(), METIN.mid(std::max(0, i.bas - 32), i.bas - std::max(0, i.bas - 32)));
            QCOMPARE(bas.value(u"suffix"_s).toString(), METIN.mid(i.son, 32));
            QCOMPARE(bas.value(u"href"_s).toString(), u"OEBPS/chapter-0003.xhtml"_s);
            QCOMPARE(bas.value(u"progression"_s).toDouble(), double(i.bas) / METIN.size());
        }
    }

    // --- Konum ---

    void vurgu_konumlari_android_ile_ayni()
    {
        const auto [bas, son] = vurguKonumlari(CUMLE_METNI, 14, 33, u""_s, konum::href(2));
        const QJsonObject b = nesne(bas);
        const QJsonObject s = nesne(son);
        QCOMPARE(b.value(u"version"_s).toInt(), 2);
        QCOMPARE(b.value(u"textPosition"_s).toInt(), 14);
        QCOMPARE(s.value(u"textPosition"_s).toInt(), 33);
        QCOMPARE(b.value(u"textLength"_s).toInt(), 47);
        for (const QJsonObject& o : {b, s}) {
            QCOMPARE(o.value(u"exact"_s).toString(), u"Sentence A is here."_s);
            QCOMPARE(o.value(u"prefix"_s).toString(), u"Opening text. "_s);
            QCOMPARE(o.value(u"suffix"_s).toString(), u" Closing text."_s);
            QCOMPARE(o.value(u"progression"_s).toDouble(), 14.0 / 47.0);
            QCOMPARE(o.value(u"href"_s).toString(), u"OEBPS/chapter-0002.xhtml"_s);
            QCOMPARE(o.size(), 8);
        }
        QVERIFY2(sirali(bas, {u"version"_s, u"href"_s, u"textPosition"_s, u"textLength"_s, u"exact"_s, u"prefix"_s,
                              u"suffix"_s, u"progression"_s}),
                 qPrintable(bas));
        // Seçili metin boş değilse aynen alıntıdır; href boşsa yazılmaz.
        const auto [b2, s2] = vurguKonumlari(CUMLE_METNI, 14, 33, u"Sentence A"_s, u"  "_s);
        QCOMPARE(nesne(b2).value(u"exact"_s).toString(), u"Sentence A"_s);
        QVERIFY(!nesne(b2).contains(u"href"_s));
        QCOMPARE(nesne(s2).size(), 7);
        // Uçlar metne kırpılır.
        const auto [b3, s3] = vurguKonumlari(CUMLE_METNI, -4, 99, u""_s, {});
        QCOMPARE(nesne(b3).value(u"textPosition"_s).toInt(), 0);
        QCOMPARE(nesne(s3).value(u"textPosition"_s).toInt(), 47);
        QCOMPARE(nesne(b3).value(u"exact"_s).toString(), CUMLE_METNI);
    }

    void secim_konumu_sayfa_ilerlemesi()
    {
        const Bolum b = bolum();
        const auto [bas, son] = secimKonumlari(b, 14, 33, 2, 5);
        const QJsonObject o = nesne(bas);
        QCOMPARE(o.value(u"progression"_s).toDouble(), 0.5);
        QCOMPARE(o.value(u"exact"_s).toString(), u"Sentence A is here."_s);
        QCOMPARE(o.value(u"prefix"_s).toString(), u"Opening text. "_s);
        QCOMPARE(o.value(u"suffix"_s).toString(), u" Closing text."_s);
        QCOMPARE(o.value(u"textPosition"_s).toInt(), 14);
        QCOMPARE(o.value(u"textLength"_s).toInt(), 47);
        QCOMPARE(o.value(u"href"_s).toString(), u"OEBPS/chapter-0003.xhtml"_s);
        QCOMPARE(nesne(son).value(u"textPosition"_s).toInt(), 33);
        QCOMPARE(nesne(son).value(u"exact"_s).toString(), u"Sentence A is here."_s);
        QVERIFY2(sirali(bas, {u"version"_s, u"textPosition"_s, u"textLength"_s, u"exact"_s, u"prefix"_s,
                              u"suffix"_s, u"progression"_s, u"href"_s}),
                 qPrintable(bas));
        QCOMPARE(nesne(secimKonumlari(b, 14, 33, 0, 1).first).value(u"progression"_s).toDouble(), 0.0);
    }

    void yeni_not_secim_konumlariyla()
    {
        const Bolum b = bolum();
        const Isaret n = yeniNot(b, u"herkul:x"_s, 14, 33, 1, 2, u"notum"_s, 4242);
        QVERIFY(uuidMi(n.anahtar));
        QCOMPARE(n.kitap, u"herkul:x"_s);
        QCOMPARE(n.bolum, 3);
        QCOMPARE(n.bas, 14);
        QCOMPARE(n.son, 33);
        QCOMPARE(n.secili, u"Sentence A is here."_s);
        QCOMPARE(n.notMetni, u"notum"_s);
        QCOMPARE(n.renk, NOT_RENGI);
        QCOMPARE(n.tur, TUR_VURGU);
        QCOMPARE(n.olusturma, 4242);
        QCOMPARE(n.guncelleme, 4242);
        const auto [bas, son] = secimKonumlari(b, 14, 33, 1, 2);
        QCOMPARE(n.basKonum, std::optional<QString>(bas));
        QCOMPARE(n.sonKonum, std::optional<QString>(son));
        QVERIFY(n.notlu());
    }

    void bolum_notu_bicimi()
    {
        const Bolum b = bolum();
        const Isaret n = yeniBolumNotu(b, u"herkul:x"_s, 14, 1, 2, u"sayfa notu"_s, 777);
        QVERIFY(uuidMi(n.anahtar));
        QCOMPARE(n.secili, QString());
        QCOMPARE(n.renk, u"#00000000"_s);
        QCOMPARE(n.tur, u"section"_s);
        QCOMPARE(n.tur, TUR_BOLUM);
        QCOMPARE(n.bas, 14);
        QCOMPARE(n.son, n.bas);
        QCOMPARE(n.bolum, 3);
        QCOMPARE(n.notMetni, u"sayfa notu"_s);
        QCOMPARE(n.olusturma, 777);
        QCOMPARE(n.guncelleme, 777);
        const QString sayfa = konum::olustur(b, 14, 1, 2);
        QCOMPARE(n.basKonum, std::optional<QString>(sayfa));
        QCOMPARE(n.sonKonum, std::optional<QString>(sayfa));
    }

    void yeni_yer_imi_basligi()
    {
        const YerImi y = yeniYerImi(bolum(), u"herkul:x"_s, 20, 1, 2, 888);
        QVERIFY(uuidMi(y.anahtar));
        QCOMPARE(y.baslik, u"s. 312"_s);
        QCOMPARE(y.kitap, u"herkul:x"_s);
        QCOMPARE(y.bolum, 3);
        QCOMPARE(y.konum, -21.0);
        QCOMPARE(y.karakter(), std::optional<int>(20));
        QCOMPARE(y.konumJson, std::optional<QString>(konum::olustur(bolum(), 20, 1, 2)));
        QCOMPARE(y.olusturma, 888);
        QCOMPARE(y.guncelleme, 888);

        const YerImi numarasiz = yeniYerImi(bolum(false), u"herkul:x"_s, 20, 1, 2, 888);
        QCOMPARE(numarasiz.baslik, u"Bölüm 4, sayfa 2"_s);
    }
};

QTEST_GUILESS_MAIN(IsaretCekirdekSinamasi)
#include "tst_isaret_cekirdek.moc"
