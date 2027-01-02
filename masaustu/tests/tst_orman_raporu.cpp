// Masaüstü Orman Task 13: Takip'e rapor ve not kutusu (spec §6). reportData alan alan Android sözleşmesiyle
// (tests/veri/orman_raporu/rapor.json, ForestSyncEngine.buildPayload + run'dan elle yazıldı) karşılaştırılır; not
// kutusu sınama anahtarıyla açılır; tam rapor / yalnız durum / hiçbir şey kuralı, gün kaydı, eşitleme kapısı, 401, ağ
// hatası, kapanış ve OrmanRaporcu zamanlaması. Anahtarlar yalnız bu sınamada üretilen geçici anahtarlardır.
//
// Not (moc): ham dize (uR"(…)") içindeki tek sayıda tırnak moc'u şaşırtır; dizeler kaçışlı yazılır.

#include <QtTest>

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "arayuz/Ayarlar.h"
#include "arayuz/BaglanDenetleyici.h"
#include "arayuz/OrmanRaporcu.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Surum.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitGonderici.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/orman/NotKutusu.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/orman/OrmanRaporu.h"
#include "cekirdek/plan/Muhur.h"
#include "cekirdek/plan/PlanAlici.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahtePlanSunucusu.h"
#include "yardimci/SozlukTohumu.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace NS = kelam::orman_ns;
namespace N = kelam::rapor_neden;

namespace {

const QString KULLANICI = u"u1"_s;
const QString TELEFON = u"telefon01"_s;
const QString PLAN_KITABI = u"deneme:kitap"_s;
const QString SOZLER = u"herkul:risale:sozler"_s;
const qint64 TELEFON_MS = 1'764'950'400'000;
const QString NOT_ANAHTARI = u"11111111-2222-4333-8444-555555555555"_s;

QDate t(const char* iso) { return QDate::fromString(QString::fromLatin1(iso), Qt::ISODate); }
qint64 yerel(const char* iso, int saat, int dakika = 0, int saniye = 0)
{
    return QDateTime(t(iso), QTime(saat, dakika, saniye)).toMSecsSinceEpoch();
}

QString planDosyasi(const QString& kitap, const QStringList& tarihler)
{
    QJsonArray gunler;
    for (int i = 0; i < tarihler.size(); ++i)
        gunler.append(QJsonObject{
            {u"gun"_s, i + 1},
            {u"tarih"_s, tarihler.at(i)},
            {u"hedef"_s, QJsonObject{{u"chapterIndex"_s, i + 1},
                                     {u"href"_s, u"chapter-%1.xhtml"_s.arg(i + 1)},
                                     {u"locator"_s, QJsonObject{{u"textPosition"_s, 0}, {u"textLength"_s, 1000}}}}}});
    const QJsonObject dosya{{u"kitap_id"_s, kitap},
                            {u"kitap"_s, u"Deneme"_s},
                            {u"baslangic_tarihi"_s, tarihler.first()},
                            {u"gunler"_s, gunler}};
    return QString::fromUtf8(QJsonDocument(QJsonObject{
        {u"planId"_s, u"p-deneme"_s},
        {u"revision"_s, 1},
        {u"json"_s, QString::fromUtf8(QJsonDocument(dosya).toJson(QJsonDocument::Compact))}})
                                 .toJson(QJsonDocument::Compact));
}

QJsonObject konum(int bolum, int ofset)
{
    return QJsonObject{{u"locatorJson"_s,
                        u"{\"type\":\"lumi_reader_position\",\"chapterIndex\":%1,\"characterOffset\":%2}"_s.arg(bolum)
                            .arg(ofset)},
                       {u"readingProgress"_s, 0.4}};
}

// "//" ile başlayan satırlar atılır.
QJsonObject yorumluJson(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Okunamadı: %s", qPrintable(yol));
    QByteArray temiz;
    for (const QByteArray& satir : f.readAll().split('\n'))
        if (!satir.trimmed().startsWith("//"))
            temiz += satir + '\n';
    QJsonParseError hata{};
    const QJsonDocument d = QJsonDocument::fromJson(temiz, &hata);
    if (hata.error != QJsonParseError::NoError)
        qFatal("JSON bozuk: %s", qPrintable(hata.errorString()));
    return d.object();
}

// Sayı türleri (double 1.0 / tam sayı 1) metin üzerinden eşitlenir.
QJsonObject metindenGecir(const QJsonObject& o)
{
    return QJsonDocument::fromJson(QJsonDocument(o).toJson(QJsonDocument::Compact)).object();
}

QJsonObject belgeAc(const QString& metin) { return QJsonDocument::fromJson(metin.toUtf8()).object(); }

// Depoda o günün orman_gunu'su var ve tamam.
bool gunTamam(const Depo& depo, const QString& iso)
{
    const std::optional<Kayit> k = depo.kayit(NS::ORMAN_GUNU, iso);
    return k && ormanGunuTamam(k->doc);
}

// Veri iş parçacığı olmadan (sınama iş parçacığında) bir VeriServisi; sahte eşitleme ve Takip sunucusu, sabit saat.
class Ortam {
public:
    explicit Ortam(qint64 saat, std::optional<QUrl> httpTakip = std::nullopt)
        : saat_(saat), esitleme([] { return QDateTime::currentMSecsSinceEpoch(); }), takip(KULLANICI),
          yonetici(OkuyucuAnahtari::uret()), takipAdresi(httpTakip.value_or(QUrl(u"http://127.0.0.1:9/"_s)))
    {
        // Sözlük: 3 kelime notu (tefekkür 1, hikmet 2), TDV listesi TEFEKKÜR, İHLÂS, HİKMET.
        if (!tohumla(dizin.filePath(u"kelam.sqlite"_s), kelimelerTohumu()))
            qFatal("Sözlük tohumu yazılamadı");
        s.saatAyarla([this] { return saat_; });
        s.sunucuFabrikasiAyarla([this](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        if (!httpTakip)
            s.planSunucusuFabrikasiAyarla([this](const QUrl&, const QString&) { return takip.istemci(); });
        s.yoneticiNoktasiAyarla(yonetici.acikNokta);
        s.baslat(dizin.path());
    }

    // Kimlik, onay ve ilk tam çekme: ormanHazir.
    bool hazirla()
    {
        s.kimlikAyarla(takipAdresi, u"tok"_s, KULLANICI);
        s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        s.onayVer();
        s.esitle(u"ilk"_s);
        return s.ormanHazir();
    }

    void tohum()
    {
        Depo& d = *s.depo();
        const QString h = Hlc::bicim(TELEFON_MS, 0, TELEFON);
        qint64 seq = 1000;
        d.durumYaz(plan_durum::KITAP_ONEKI + PLAN_KITABI,
                   planDosyasi(PLAN_KITABI, {u"2026-12-03"_s, u"2026-12-04"_s, u"2026-12-05"_s}));
        d.durumYaz(plan_durum::LISTE_ONAYI, QString::number(saat_));   // plan listesi şimdi onaylandı: geçmiş gün kurur
        d.yerelYaz(u"kitap"_s, PLAN_KITABI, konum(2, 500), s.hlc()->damga());
        const auto gun = [&](const QString& tarih) {
            d.birlesikYaz(NS::ORMAN_GUNU, tarih, QJsonObject{{u"completed"_s, true}, {u"recordedAt"_s, TELEFON_MS}}, h,
                          ++seq);
        };
        gun(u"2026-11-20"_s);
        gun(u"2026-12-03"_s);
        d.birlesikYaz(NS::PLAN_GUNU_OZETI, u"2026-11-20"_s,
                      QJsonObject{{u"growth"_s, 0.1}, {u"complete"_s, true}, {u"hasAssignment"_s, true},
                                  {u"booksJson"_s, u"[]"_s}},
                      h, ++seq);
        d.birlesikYaz(NS::PLAN_GUNU_OZETI, u"2026-12-04"_s,
                      QJsonObject{{u"growth"_s, 0.75}, {u"complete"_s, false}, {u"hasAssignment"_s, true},
                                  {u"booksJson"_s,
                                   u"[{\"bookId\":\"deneme:kitap\",\"title\":\"Deneme\",\"status\":\"IN_PROGRESS\","
                                   "\"fraction\":0.75,\"daysBehind\":0,\"dayNumber\":2,\"dayCount\":3,"
                                   "\"startDate\":\"2026-12-03\",\"endDate\":\"2026-12-05\"}]"_s}},
                      h, ++seq);
        const auto sure = [&](const QString& anahtar, qint64 ms) {
            d.birlesikYaz(u"okuma_kaydi"_s, anahtar,
                          QJsonObject{{u"duration"_s, ms}, {u"startTime"_s, 0}, {u"endTime"_s, ms}}, h, ++seq);
        };
        sure(SOZLER + u":2026-12-04:"_s + TELEFON, 600'000);
        sure(SOZLER + u":2026-12-05:"_s + TELEFON, 60'000);
        sure(PLAN_KITABI + u":2026-12-05:"_s + TELEFON, 120'000);
        d.yerelYaz(u"okuma_kaydi"_s, SOZLER + u":2026-12-04:"_s + s.kurulumKimligi(),
                   QJsonObject{{u"duration"_s, 300'000}, {u"startTime"_s, 0}, {u"endTime"_s, 300'000}},
                   s.hlc()->damga());
        // Canlı paylaşım kapalıyken gönderilmeyen okuma aralıkları: biri 35 günden eski, biri dün.
        d.birlesikYaz(u"okuma_araligi"_s, TELEFON + u":"_s + QString::number(saat_ - 40LL * 86'400'000),
                      QJsonObject{{u"endTime"_s, saat_ - 36LL * 86'400'000}, {u"bookId"_s, SOZLER}}, h, ++seq);
        d.birlesikYaz(u"okuma_araligi"_s, TELEFON + u":"_s + QString::number(saat_ - 86'400'000),
                      QJsonObject{{u"endTime"_s, saat_ - 86'000'000}, {u"bookId"_s, SOZLER}}, h, ++seq);
        Isaret vurgu;
        vurgu.anahtar = NOT_ANAHTARI;
        vurgu.kitap = SOZLER;
        vurgu.bolum = 4;
        vurgu.secili = QString(2100, u'a');   // NOTE_TEXT_MAX'a kırpılır
        vurgu.notMetni = u"Güzel/yerinde"_s;
        vurgu.renk = u"#FFEB3B"_s;
        vurgu.olusturma = TELEFON_MS - 1000;
        d.birlesikYaz(isaret_ns::NOT, vurgu.anahtar, vurgu.belge(), h, ++seq);
        Isaret murekkep = vurgu;
        murekkep.anahtar = u"99999999-2222-4333-8444-555555555555"_s;
        murekkep.tur = u"pdf_ink_pen"_s;
        d.birlesikYaz(isaret_ns::NOT, murekkep.anahtar, murekkep.belge(), h, ++seq);
    }

    void saatAyarla(qint64 saat) { saat_ = saat; }
    qint64 saat() const { return saat_; }
    QList<SahtePlanSunucusu::Rapor> raporlar() const { return takip.raporlar(); }

    qint64 saat_;
    QTemporaryDir dizin;
    SahteEsitlemeSunucusu esitleme;
    SahtePlanSunucusu takip;
    OkuyucuAnahtari::Cift yonetici;
    QUrl takipAdresi;
    VeriServisi s;
};

const qint64 SAAT = yerel("2026-12-05", 10);

RaporIstegi istek(const QString& neden, std::optional<QJsonObject> canli = std::nullopt)
{
    RaporIstegi i;
    i.neden = neden;
    i.canli = std::move(canli);
    return i;
}

QJsonObject canliDurum(const QString& neden)
{
    return QJsonObject{{u"reason"_s, neden}, {u"liveSharing"_s, false}, {u"reading"_s, QJsonValue::Null}};
}

// OrmanRaporcu'nun ürettiği istekler (sanal saat) ve sahte okuyucu: okunurken etkin süre saatle artar.
struct RaporcuOrtami {
    qint64 saat = SAAT;
    OrmanRaporcu r{[this] { return saat; }};
    QList<RaporIstegi> istekler;
    std::optional<CanliOkuma> okuma;   // okunan kitap (etkinMs açılıştan beri)

    RaporcuOrtami(bool canliPaylasim = true, bool onay = true)
    {
        QObject::connect(&r, &OrmanRaporcu::raporla, &r, [this](const RaporIstegi& i) { istekler.append(i); });
        r.canliKaynakAyarla([this]() -> std::optional<CanliOkuma> {
            if (!okuma)
                return std::nullopt;
            CanliOkuma o = *okuma;
            o.etkinMs = saat - o.acilis;
            return o;
        });
        r.paylasimAyarla(true, canliPaylasim);
        r.onayAyarla(onay);
        r.baslat();
        r.hazirAyarla(true);
        istekler.clear();   // açılış
    }
    void oku() { okuma = CanliOkuma{SOZLER, u"Sözler"_s, saat, 0}; }
    void ilerle(qint64 ms)
    {
        saat += ms;
        r.denetle();
    }
    // Son isteğin liveData'sındaki reading (yoksa nullopt; null ise QJsonValue::Null).
    static std::optional<QJsonValue> okunan(const RaporIstegi& i)
    {
        if (!i.canli)
            return std::nullopt;
        return i.canli->value(u"reading"_s);
    }
    qsizetype canliSayisi() const
    {
        return std::count_if(istekler.cbegin(), istekler.cend(), [](const RaporIstegi& i) { return i.canli.has_value(); });
    }
};

QJsonObject okunanKitap(qint64 acilis, qint64 etkinMs)
{
    return QJsonObject{{u"bookId"_s, SOZLER}, {u"title"_s, u"Sözler"_s}, {u"startedAt"_s, acilis},
                       {u"activeMs"_s, etkinMs}};
}

} // namespace

class TstOrmanRaporu : public QObject {
    Q_OBJECT

private slots:
    // Spec §6 "Tam rapor": reportData Android buildPayload + run ile alan alan aynı (beklenen dosya elle yazıldı).
    void rapor_alanlari_android_ile_ayni()
    {
        sinama::kulliyatGerek();
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        const qint64 once = QDateTime::currentMSecsSinceEpoch();
        o.s.ormanRaporla(istek(N::ACILIS));
        const qint64 sonra = QDateTime::currentMSecsSinceEpoch();
        const auto raporlar = o.raporlar();
        QCOMPARE(raporlar.size(), 1);
        QVERIFY(!raporlar[0].liveData);   // canlı durum Task 14: gelmeyen liveData sunucuda eskisini korur
        QVERIFY(raporlar[0].notesBox);
        QJsonObject d = raporlar[0].reportData;
        QCOMPARE(d.value(u"appVersion"_s).toString(), surum());
        d.insert(u"appVersion"_s, u"@SURUM@"_s);
        QCOMPARE(d.value(u"sentAt"_s).toInteger(), SAAT);
        d.insert(u"sentAt"_s, 0);
        QJsonArray ozetler = d.value(u"snapshots"_s).toArray();
        QVERIFY(!ozetler.isEmpty());
        QJsonObject bugun = ozetler.last().toObject();
        QCOMPARE(bugun.value(u"date"_s).toString(), u"2026-12-05"_s);
        const qint64 guncelleme = bugun.value(u"updatedAt"_s).toInteger();
        QVERIFY2(guncelleme >= once - 1000 && guncelleme <= sonra + 1000, qPrintable(QString::number(guncelleme)));
        bugun.insert(u"updatedAt"_s, 0);
        ozetler.replace(ozetler.size() - 1, bugun);
        d.insert(u"snapshots"_s, ozetler);
        QVERIFY(!d.contains(u"intervals"_s));
        QVERIFY(!d.contains(u"localPlans"_s));

        const QJsonObject bulunan = metindenGecir(d);
        const QJsonObject beklenen =
            metindenGecir(yorumluJson(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/orman_raporu/rapor.json")));
        QCOMPARE(bulunan.keys(), beklenen.keys());
        for (const QString& alan : beklenen.keys())
            QVERIFY2(bulunan.value(alan) == beklenen.value(alan),
                     qPrintable(alan + u": bulunan "_s
                                + QString::fromUtf8(QJsonDocument(QJsonObject{{alan, bulunan.value(alan)}})
                                                        .toJson(QJsonDocument::Compact))));
    }

    // K19: kullanıcının kendi eklediği kitabın adı Takip'e gitmez (raporda da mühürlü not kutusunda da); okuma süresi ve
    // paylaşılan not, adsız, kimlikle gider.
    void eklenen_kitabin_adi_gitmez()
    {
        const QString eklenen = u"u-b830f1d3c6061c7bceef78e4cd036205"_s, ad = u"Özel Günlüğüm"_s;
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        Depo& d = *o.s.depo();
        const QString h = Hlc::bicim(TELEFON_MS, 0, TELEFON);
        qint64 seq = 5000;
        d.birlesikYaz(u"kitaplarim"_s, eklenen,
                      QJsonObject{{u"title"_s, ad}, {u"author"_s, ad}, {u"asilAdi"_s, ad + u".epub"_s},
                                  {u"kaynakBicimi"_s, u"epub"_s}, {u"durum"_s, u"hazir"_s}, {u"eklenme"_s, 1}},
                      h, ++seq);
        d.birlesikYaz(u"okuma_kaydi"_s, eklenen + u":2026-12-05:"_s + TELEFON,
                      QJsonObject{{u"duration"_s, 120'000}, {u"startTime"_s, 0}, {u"endTime"_s, 120'000}}, h, ++seq);
        Isaret i;
        i.anahtar = u"22222222-2222-4333-8444-555555555555"_s;
        i.kitap = eklenen;
        i.secili = u"alıntı"_s;
        i.renk = u"#FFEB3B"_s;
        i.olusturma = i.guncelleme = TELEFON_MS;
        d.birlesikYaz(isaret_ns::NOT, i.anahtar, i.belge(), h, ++seq);
        o.s.kitaplarimiGonder();
        o.s.ormanRaporla(istek(N::ACILIS));
        QCOMPARE(o.raporlar().size(), 1);
        const QString rapor =
            QString::fromUtf8(QJsonDocument(o.raporlar().last().reportData).toJson(QJsonDocument::Compact));
        QVERIFY(rapor.contains(eklenen));
        QVERIFY(!rapor.contains(ad));
        const auto acik = muhur::kutuAc(o.yonetici.ozelDer, *o.raporlar().last().notesBox, u"notes:"_s + KULLANICI);
        QVERIFY(acik);
        const QString kutu = QString::fromUtf8(*acik);
        QVERIFY2(kutu.contains(u"\"bookId\":\""_s + eklenen + u"\",\"bookTitle\":\"\""_s), qPrintable(kutu));
        QVERIFY(!kutu.contains(ad));
    }

    // liveSharing iken (Task 14 onayı) intervals: son 35 günün okuma_araligi'leri, başa göre, {start, end, bookId}.
    void canli_paylasimda_araliklar()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        RaporIstegi i = istek(N::ACILIS);
        i.canliPaylasim = true;
        o.s.ormanRaporla(i);
        QCOMPARE(o.raporlar().size(), 1);
        const QJsonObject d = o.raporlar().last().reportData;
        QCOMPARE(d.value(u"liveSharing"_s), QJsonValue(true));
        const QJsonArray beklenen{QJsonObject{{u"start"_s, SAAT - 86'400'000},
                                              {u"end"_s, SAAT - 86'000'000},
                                              {u"bookId"_s, SOZLER}}};
        QCOMPARE(metindenGecir(QJsonObject{{u"a"_s, d.value(u"intervals"_s)}}),
                 metindenGecir(QJsonObject{{u"a"_s, beklenen}}));
    }

    // Spec §1/§6: rapordan önce gün kaydı. Okur bugünü bitirdi, henüz kaydedilmedi: rapor önce kaydeder, forest'ta
    // bugün true, today.complete true.
    void rapor_oncesi_gun_kaydi()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        o.s.depo()->yerelYaz(u"kitap"_s, PLAN_KITABI, konum(3, 0), o.s.hlc()->damga());
        QVERIFY(!o.s.depo()->kayit(NS::ORMAN_GUNU, u"2026-12-05"_s));
        o.s.ormanRaporla(istek(N::KITAP_KAPANDI));
        QVERIFY(gunTamam(*o.s.depo(), u"2026-12-05"_s));
        QCOMPARE(o.raporlar().size(), 1);
        const QJsonObject d = o.raporlar().last().reportData;
        QVERIFY(d.value(u"forest"_s).toArray().contains(QJsonObject{{u"date"_s, u"2026-12-05"_s}, {u"completed"_s, true}}));
        QCOMPARE(d.value(u"today"_s).toObject().value(u"complete"_s), QJsonValue(true));
        QCOMPARE(d.value(u"today"_s).toObject().value(u"growth"_s).toDouble(), 1.0);
    }

    // 19:00 devri: devirden sonra işlenen devirKaydi(an) biten günü o güne yazar (yeni okuma gününe değil).
    void devir_kaydi_biten_gunu_yazar()
    {
        Ortam o(yerel("2026-12-05", 19, 0, 5));   // veri iş parçacığı devirden sonra işledi
        QVERIFY(o.hazirla());
        o.tohum();
        o.s.depo()->yerelYaz(u"kitap"_s, PLAN_KITABI, konum(3, 0), o.s.hlc()->damga());
        o.s.devirKaydi(yerel("2026-12-05", 18, 59, 58));
        QVERIFY(gunTamam(*o.s.depo(), u"2026-12-05"_s));
        QVERIFY(!o.s.depo()->kayit(NS::ORMAN_GUNU, u"2026-12-06"_s));
        QVERIFY(o.takip.cagrilar().isEmpty());   // gün kaydı rapor göndermez
    }

    // Ağaç sıfırlama İ1: rapor ve durum yanıtındaki `ormanBaslangici` hemen uygulanır (plan verisi Orman ekranına gider),
    // silmeler bir kez eşitlenir; aynı yanıt yeniden gelince hiçbir şey yazılmaz. Null ve ileri tarih bir şey değiştirmez.
    // Öbür kayıtlar durur; B'den önceki plan günü yeniden kurumaz.
    void baslangic_gunu_yanittan_uygulanir_data()
    {
        QTest::addColumn<bool>("durum");
        QTest::newRow("rapor") << false;
        QTest::newRow("durum") << true;
    }
    void baslangic_gunu_yanittan_uygulanir()
    {
        QFETCH(bool, durum);
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        Depo& d = *o.s.depo();
        o.s.ormanGunleriniKaydet();   // 4 Aralık kurur
        const QDate a(2026, 11, 20), b(2026, 12, 3), c(2026, 12, 4);
        QCOMPARE(ormanGunleriOku(d), (QHash<QDate, bool>{{a, true}, {b, true}, {c, false}}));
        o.s.esitle(u"gonder"_s);
        const auto oburleri = [&] {
            QStringList l;
            for (const Kayit& k : d.butunKayitlar())
                if (k.ns != NS::ORMAN_GUNU)
                    l << k.ns + u'|' + k.key + u'|' + k.hlc + u'|' + QString::number(k.silindi) + u'|'
                             + QString::fromUtf8(QJsonDocument(k.doc.value_or(QJsonObject{})).toJson(QJsonDocument::Compact));
            return l;
        };
        const QStringList once = oburleri();
        QSignalSpy veri(&o.s, &VeriServisi::planVerisi);
        int sira = 0;
        const auto yanitla = [&](const QJsonValue& gun) {
            o.takip.ormanBaslangiciAyarla(gun);
            veri.clear();
            RaporIstegi i = istek(N::BAGLANDI, canliDurum(N::BAGLANDI));
            i.yalnizDurum = durum;
            i.canli->insert(u"sira"_s, ++sira);
            o.s.ormanRaporla(i);
        };
        yanitla(QJsonValue::Null);
        yanitla(u"2026-12-06"_s);
        QCOMPARE(ormanGunleriOku(d).size(), 3);
        QVERIFY(!d.durum(plan_durum::ORMAN_BASLANGICI));
        QCOMPARE(veri.size(), 0);

        yanitla(u"2026-12-05"_s);
        QVERIFY(ormanGunleriOku(d).isEmpty());
        QCOMPARE(d.durum(plan_durum::ORMAN_BASLANGICI), std::optional<QString>(u"2026-12-05"_s));
        QCOMPARE(veri.size(), 1);
        QVERIFY(veri.last().at(0).value<PlanVerisi>().ormanGunleri.isEmpty());
        QCOMPARE(oburleri(), once);
        o.s.esitle(u"gonder"_s);
        QVERIFY(o.esitleme.kayit(NS::ORMAN_GUNU, u"2026-12-04"_s)->silindi);
        QCOMPARE(d.gidenSayisi(), 0);

        const auto hlcler = [&] {
            QStringList l;
            for (const Kayit& k : d.kayitlar(NS::ORMAN_GUNU))
                l << k.hlc;
            return l;
        };
        const QStringList mezarlar = hlcler();
        QCOMPARE(mezarlar.size(), 3);
        yanitla(u"2026-12-05"_s);
        yanitla(QJsonValue::Null);
        o.s.ormanGunleriniKaydet();   // 3 ve 4 Aralık planda, liste onaylı: B'den önce oldukları için yazılmaz
        QCOMPARE(hlcler(), mezarlar);
        QCOMPARE(d.gidenSayisi(), 0);
        QCOMPARE(d.durum(plan_durum::ORMAN_BASLANGICI), std::optional<QString>(u"2026-12-05"_s));
    }

    // Tek cihazda açık kuralı: kaydetmeyen kipte silme de yapılmaz, gün saklanmaz (kip bitince sonraki yanıtla uygulanır).
    void kaydetmeyen_kipte_baslangic_uygulanmaz()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        o.takip.ormanBaslangiciAyarla(u"2026-12-05"_s);
        o.s.kaydetmeAyarla(false);
        o.s.ormanRaporla(istek(N::ACILIS));
        QCOMPARE(ormanGunleriOku(*o.s.depo()).size(), 2);
        QVERIFY(!o.s.depo()->durum(plan_durum::ORMAN_BASLANGICI));
        o.s.kaydetmeAyarla(true);
        o.s.ormanRaporla(istek(N::BAGLANDI, canliDurum(N::BAGLANDI)));
        QVERIFY(ormanGunleriOku(*o.s.depo()).isEmpty());
    }

    // Özet (rapor + kutunun düz metni) değişmedikçe tam rapor yok: canlı durum varsa yalnız durum, yoksa hiçbir şey.
    // reason/sentAt özete girmez; veri ya da not değişince yeniden tam rapor.
    void ozet_degismeyince_yalniz_durum()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        o.s.ormanRaporla(istek(N::ACILIS));
        QCOMPARE(o.raporlar().size(), 1);
        QVERIFY(o.s.depo()->durum(rapor_durum::SON_OZET));
        QCOMPARE(o.s.depo()->durum(rapor_durum::SON_TAM), std::optional<QString>(QString::number(SAAT)));

        o.saatAyarla(SAAT + 60'000);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        o.s.ormanRaporla(istek(N::KITAP_KAPANDI));
        QCOMPARE(o.raporlar().size(), 1);
        QCOMPARE(o.takip.durumlar().size(), 0);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI, canliDurum(N::ZAMANLAYICI)));
        QCOMPARE(o.raporlar().size(), 1);
        QCOMPARE(o.takip.durumlar(), QList<QJsonObject>{canliDurum(N::ZAMANLAYICI)});

        // Okuma süresi değişti: tam rapor (canlı durum onunla gider).
        o.s.depo()->yerelYaz(u"okuma_kaydi"_s, SOZLER + u":2026-12-05:"_s + o.s.kurulumKimligi(),
                             QJsonObject{{u"duration"_s, 1000}, {u"startTime"_s, 0}, {u"endTime"_s, 1000}},
                             o.s.hlc()->damga());
        o.s.ormanRaporla(istek(N::ZAMANLAYICI, canliDurum(N::ZAMANLAYICI)));
        QCOMPARE(o.raporlar().size(), 2);
        QCOMPARE(o.raporlar().last().liveData, std::optional<QJsonObject>(canliDurum(N::ZAMANLAYICI)));
        QCOMPARE(o.takip.durumlar().size(), 1);
        // Yalnız not kutusu değişti (reportData aynı kalsa da): tam rapor.
        SozcukNotu n;
        n.anahtar = u"aaaaaaaa-2222-4333-8444-555555555555"_s;
        n.sozcuk = sozcukAnahtari(u"ihlas"_s, u"694355"_s);
        n.metin = u"yeni"_s;
        n.olusturma = n.guncelleme = TELEFON_MS;
        o.s.depo()->yerelYaz(sozluk_ns::NOT, n.anahtar, n.belge(), o.s.hlc()->damga());
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 3);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 3);
    }

    // Saatte bir değişmese de tam rapor; baglandi ve planlar_degisti her zaman tam.
    void saatte_bir_tam()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        o.s.ormanRaporla(istek(N::ACILIS));
        QCOMPARE(o.raporlar().size(), 1);
        o.saatAyarla(SAAT + TAM_RAPOR_ARALIGI_MS - 1);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 1);
        o.saatAyarla(SAAT + TAM_RAPOR_ARALIGI_MS);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 2);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 2);
        o.s.ormanRaporla(istek(N::BAGLANDI));
        QCOMPARE(o.raporlar().size(), 3);
        o.s.ormanRaporla(istek(N::PLANLAR_DEGISTI));
        QCOMPARE(o.raporlar().size(), 4);
        QCOMPARE(o.raporlar().last().reportData.value(u"reason"_s).toString(), N::PLANLAR_DEGISTI);

        // Saf karar: hiç tam rapor yoksa (sonTam yok) bir saat geçmiş sayılır.
        QCOMPARE(raporTuru(u"x"_s, u"x"_s, std::nullopt, SAAT, N::ZAMANLAYICI, false), RaporTuru::Tam);
        QCOMPARE(raporTuru(u"x"_s, u"x"_s, SAAT, SAAT + 1, N::ZAMANLAYICI, false), RaporTuru::Yok);
        QCOMPARE(raporTuru(u"x"_s, u"x"_s, SAAT, SAAT + 1, N::ZAMANLAYICI, true), RaporTuru::Durum);
        QCOMPARE(raporTuru(u"y"_s, u"x"_s, SAAT, SAAT + 1, N::ZAMANLAYICI, true), RaporTuru::Tam);
        QCOMPARE(raporTuru(u"x"_s, std::nullopt, SAAT, SAAT + 1, N::ZAMANLAYICI, false), RaporTuru::Tam);
        QVERIFY(herZamanTam(N::BAGLANDI) && herZamanTam(N::PLANLAR_DEGISTI) && !herZamanTam(N::ACILIS));
    }

    // Not kutusu yönetici anahtarına ("notes:<userId>") mühürlü; sınama anahtarıyla açılır: kitap notları (PDF
    // mürekkebi yok, metin 2000'e kırpılı), kelime notları ve favoriler, Android'in alan sırası ve kaçışıyla.
    void not_kutusu_acilir()
    {
        sinama::kulliyatGerek();
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        o.s.ormanRaporla(istek(N::ACILIS));
        QCOMPARE(o.raporlar().size(), 1);
        const QString kutu = *o.raporlar().last().notesBox;
        QVERIFY(!muhur::kutuAc(o.yonetici.ozelDer, kutu, u"notes:baska"_s));
        const auto acik = muhur::kutuAc(o.yonetici.ozelDer, kutu, u"notes:"_s + KULLANICI);
        QVERIFY(acik);
        const QString metin = QString::fromUtf8(*acik);
        const QJsonObject k = belgeAc(metin);
        QCOMPARE(k.keys(), (QStringList{u"favoriler"_s, u"notes"_s, u"sozcukNotlari"_s}));
        QVERIFY(metin.startsWith(u"{\"notes\":[{\"id\":\""_s + NOT_ANAHTARI + u"\",\"bookId\":\"herkul:risale:sozler\","_s
                                 u"\"bookTitle\":\"Sözler\",\"type\":\"highlight\",\"text\":\""_s));
        QVERIFY(metin.contains(u"\"note\":\"Güzel\\/yerinde\",\"color\":\"#FFEB3B\",\"chapterIndex\":4,"_s
                               u"\"createdAt\":1764950399000,\"updatedAt\":1764950400000}]"_s));

        const QJsonArray notlar = k.value(u"notes"_s).toArray();
        QCOMPARE(notlar.size(), 1);
        QCOMPARE(notlar[0].toObject().value(u"text"_s).toString(), QString(2000, u'a'));
        QCOMPARE(notlar[0].toObject().value(u"note"_s).toString(), u"Güzel/yerinde"_s);

        const QJsonArray kelime = k.value(u"sozcukNotlari"_s).toArray();
        QCOMPARE(kelime.size(), 3);
        QCOMPARE(kelime[0].toObject(), (QJsonObject{{u"sozcuk"_s, u"tefekkür"_s}, {u"tdv_id"_s, u"tefekkur"_s},
                                                    {u"kubbealti_id"_s, u"700001"_s},
                                                    {u"metin"_s, u"Düşünmek ibadettir."_s},
                                                    {u"tarih"_s, gun(2026, 12, 1, 13)}}));
        QCOMPARE(kelime[1].toObject().value(u"metin"_s).toString(), u"ikinci not"_s);
        QCOMPARE(kelime[2].toObject().value(u"metin"_s).toString(), u"birinci not"_s);
        QCOMPARE(kelime[2].toObject().value(u"kubbealti_id"_s).toString(), QString());
        QVERIFY(metin.contains(u"{\"sozcuk\":\"tefekkür\",\"tdv_id\":\"tefekkur\",\"kubbealti_id\":\"700001\","_s
                               u"\"metin\":\"Düşünmek ibadettir.\",\"tarih\":"_s));

        const QJsonArray favoriler = k.value(u"favoriler"_s).toArray();
        QCOMPARE(favoriler.size(), 3);
        QCOMPARE(favoriler[0].toObject(), (QJsonObject{{u"sozcuk"_s, u"TEFEKKÜR"_s}, {u"tdv_id"_s, u"tefekkur"_s},
                                                       {u"kubbealti_id"_s, u"700001"_s},
                                                       {u"tarih"_s, gun(2026, 12, 1)}}));
        QCOMPARE(favoriler[1].toObject().value(u"sozcuk"_s).toString(), u"İHLÂS"_s);
        QCOMPARE(favoriler[2].toObject().value(u"sozcuk"_s).toString(), u"HİKMET"_s);
        QVERIFY(metin.endsWith(u"{\"sozcuk\":\"HİKMET\",\"tdv_id\":\"hikmet\",\"kubbealti_id\":\"\",\"tarih\":"_s
                               + QString::number(gun(2026, 11, 29)) + u"}]}"_s));
    }

    // notKutusuMetni (NotKutusu.kt): bütçe aşılınca önce en eski favoriler, sonra en eski kelime notları, en sonda en
    // eski kitap notları düşer; boş zarf bile sığmazsa boş zarf. Kaçış AOSP JSONStringer'ınki.
    void not_kutusu_butce()
    {
        const QJsonArray notlar{QJsonObject{{u"id"_s, u"n1"_s}, {u"text"_s, u"a/b\"c\n\u0001"_s}},
                                QJsonObject{{u"id"_s, u"n2"_s}}};
        const QList<KelimeNotuPaylasim> kelime{{u"k1"_s, u"t1"_s, u""_s, u"m1"_s, 2}, {u"k2"_s, u"t2"_s, u""_s, u"m2"_s, 1}};
        const QList<FavoriPaylasim> fav{{u"f1"_s, u"t1"_s, u""_s, 2}, {u"f2"_s, u"t2"_s, u""_s, 1}};
        const QString tam = notKutusuMetni(notlar, kelime, fav, 1 << 30);
        QCOMPARE(tam, u"{\"notes\":[{\"id\":\"n1\",\"text\":\"a\\/b\\\"c\\n\\u0001\"},{\"id\":\"n2\"}],"_s
                      u"\"sozcukNotlari\":[{\"sozcuk\":\"k1\",\"tdv_id\":\"t1\",\"kubbealti_id\":\"\",\"metin\":\"m1\","_s
                      u"\"tarih\":2},{\"sozcuk\":\"k2\",\"tdv_id\":\"t2\",\"kubbealti_id\":\"\",\"metin\":\"m2\","_s
                      u"\"tarih\":1}],\"favoriler\":[{\"sozcuk\":\"f1\",\"tdv_id\":\"t1\",\"kubbealti_id\":\"\","_s
                      u"\"tarih\":2},{\"sozcuk\":\"f2\",\"tdv_id\":\"t2\",\"kubbealti_id\":\"\",\"tarih\":1}]}"_s);
        const int boy = int(tam.toUtf8().size());
        QCOMPARE(notKutusuMetni(notlar, kelime, fav, boy), tam);
        const auto kutu = [&](int butce) {
            const QString m = notKutusuMetni(notlar, kelime, fav, butce);
            [&] { QVERIFY2(m.toUtf8().size() <= qMax(butce, 46), qPrintable(m)); }();
            const QJsonObject o = belgeAc(m);
            return QList<qsizetype>{o.value(u"notes"_s).toArray().size(), o.value(u"sozcukNotlari"_s).toArray().size(),
                                    o.value(u"favoriler"_s).toArray().size()};
        };
        QCOMPARE(kutu(boy - 1), (QList<qsizetype>{2, 2, 1}));
        QVERIFY(notKutusuMetni(notlar, kelime, fav, boy - 1).contains(u"\"f1\""_s));
        const int favsiz = int(notKutusuMetni(notlar, kelime, {}, 1 << 30).toUtf8().size());
        QCOMPARE(kutu(favsiz), (QList<qsizetype>{2, 2, 0}));
        QCOMPARE(kutu(favsiz - 1), (QList<qsizetype>{2, 1, 0}));
        const int yalnizNot = int(notKutusuMetni(notlar, {}, {}, 1 << 30).toUtf8().size());
        QCOMPARE(kutu(yalnizNot), (QList<qsizetype>{2, 0, 0}));
        QCOMPARE(kutu(yalnizNot - 1), (QList<qsizetype>{1, 0, 0}));
        QCOMPARE(notKutusuMetni(notlar, kelime, fav, 0), u"{\"notes\":[],\"sozcukNotlari\":[],\"favoriler\":[]}"_s);
    }

    // Not paylaşımı kapalı: notesSharing false, noteCount 0, kutu yok (sunucu bu cihazın kutusunu siler). Açılınca özet
    // değiştiğinden hemen tam rapor ve kutu.
    void not_paylasimi_kapali()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        RaporIstegi i = istek(N::ACILIS);
        i.notPaylasimi = false;
        o.s.ormanRaporla(i);
        QCOMPARE(o.raporlar().size(), 1);
        const auto r = o.raporlar().last();
        QCOMPARE(r.reportData.value(u"notesSharing"_s), QJsonValue(false));
        QCOMPARE(r.reportData.value(u"noteCount"_s).toInteger(), 0);
        QVERIFY(!r.notesBox);
        o.s.ormanRaporla(i);
        QCOMPARE(o.raporlar().size(), 1);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 2);
        QVERIFY(o.raporlar().last().notesBox);
        QCOMPARE(o.raporlar().last().reportData.value(u"noteCount"_s).toInteger(), 4);
    }

    // Okuma süreleri ve hata özetleri (kayıt planı Görev 11): iş, başarılı raporun ardından (rapor gerekmediyse de) verilir;
    // eski sunucuda ne alan ne iş vardır; durationSharing bağlı hesabın süre anahtarıdır.
    void kayit_isleri_rapordan_sonra()
    {
        Ortam o(SAAT);
        const auto izinler = std::make_shared<KayitIzinleri>();
        QList<KayitIsi> isler;
        o.s.kayitGonderimiAyarla(izinler, [&](const KayitIsi& i) { isler << i; });
        QVERIFY(o.hazirla());
        o.tohum();
        izinler->yanitla(KULLANICI, true, false);
        o.s.ormanRaporla(istek(N::ACILIS));
        QVERIFY(!o.raporlar().last().reportData.contains(u"durationSharing"_s));
        o.s.kayitSilmeleriniYap();
        QCOMPARE(isler.size(), 0);

        o.takip.yetenekAyarla({u"sure1"_s});
        QSignalSpy hesap(&o.s, &VeriServisi::hesapDegisti);
        o.s.ormanRaporla(istek(N::KITAP_ACILDI, canliDurum(N::KITAP_ACILDI)));   // yanıt sunucunun aldığını söyler
        QCOMPARE(hesap.size(), 1);
        QCOMPARE(isler.size(), 1);
        QCOMPARE(isler.last().hesap, KULLANICI);
        QCOMPARE(isler.last().token, u"tok"_s);
        QCOMPARE(isler.last().yetenek, QStringList{u"sure1"_s});
        QCOMPARE(isler.last().yonetici, o.yonetici.acikNokta);
        QVERIFY(!isler.last().okunuyor && !isler.last().yalnizSil);

        RaporIstegi i = istek(N::ZAMANLAYICI);
        i.okunuyor = true;
        o.s.ormanRaporla(i);
        QCOMPARE(o.raporlar().last().reportData.value(u"durationSharing"_s), QJsonValue(true));
        QCOMPARE(hesap.size(), 1);
        QCOMPARE(isler.size(), 2);
        QVERIFY(isler.last().okunuyor);
        const qsizetype rapor = o.raporlar().size();
        o.s.ormanRaporla(istek(N::KITAP_KAPANDI));   // özet aynı: rapor yok, biriken süre yine gider
        QCOMPARE(o.raporlar().size(), rapor);
        QCOMPARE(isler.size(), 3);
        izinler->paylas(KULLANICI, KayitTuru::Sure, false);
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));   // anahtar özete girer
        QCOMPARE(o.raporlar().size(), rapor + 1);
        QCOMPARE(o.raporlar().last().reportData.value(u"durationSharing"_s), QJsonValue(false));
        QCOMPARE(isler.size(), 4);

        // Canlı durum tek başına, başarısız rapor: iş yok. Eşitleme kapalı: yalnız silme işi.
        RaporIstegi d = istek(N::ZAMANLAYICI, canliDurum(N::ZAMANLAYICI));
        d.yalnizDurum = true;
        o.s.ormanRaporla(d);
        izinler->paylas(KULLANICI, KayitTuru::Sure, true);
        o.takip.hataAyarla([](const QString&) { throw AgHatasi("bağlantı yok"); });
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(isler.size(), 4);
        o.takip.hataAyarla({});
        o.s.onayiReddet();
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(isler.size(), 4);
        o.s.kayitSilmeleriniYap();
        QCOMPARE(isler.size(), 5);
        QVERIFY(isler.last().yalnizSil);
    }

    // Spec §6 "Ön koşul": eşitleme kapalıyken ya da ilk çekme bitmeden ne rapor ne gün kaydı.
    void hazir_degilken_rapor_yok()
    {
        Ortam o(SAAT);
        o.tohum();
        o.s.depo()->yerelYaz(u"kitap"_s, PLAN_KITABI, konum(3, 0), o.s.hlc()->damga());
        o.s.ormanRaporla(istek(N::ACILIS));   // kimlik yok
        o.s.kimlikAyarla(o.takipAdresi, u"tok"_s, KULLANICI);
        o.s.depo()->durumYaz(HesapDeposu::KULLANICI, KULLANICI);
        o.s.ormanRaporla(istek(N::BAGLANDI));   // onay yok
        o.s.onayVer();
        QVERIFY(!o.s.ormanHazir());
        o.s.ormanRaporla(istek(N::BAGLANDI));   // ilk çekme yok
        QVERIFY(o.takip.cagrilar().isEmpty());
        QVERIFY(!o.s.depo()->kayit(NS::ORMAN_GUNU, u"2026-12-05"_s));
        QVERIFY(!o.s.depo()->durum(rapor_durum::SON_TAM));
        // Canlı durum (Task 14) hazır olmadan da gider; rapor yine yok.
        o.s.ormanRaporla(istek(N::KITAP_ACILDI, canliDurum(N::KITAP_ACILDI)));
        QCOMPARE(o.takip.cagrilar(), QStringList{u"POST v1/status"_s});
        QVERIFY(o.raporlar().isEmpty());
        o.s.esitle(u"ilk"_s);
        QVERIFY(o.s.ormanHazir());
        o.s.ormanRaporla(istek(N::BAGLANDI));
        QCOMPARE(o.raporlar().size(), 1);
    }

    // 401 (cihaz Takip'te silindi): eşitlemenin reddedilmiş giriş yolu; rapor durumu yazılmaz, kimlik gider.
    void hata_401_reddedilmis_giris()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        o.takip.hataAyarla([](const QString& uc) {
            if (uc == u"report")
                throw SunucuHatasi(401, u"unknown_user"_s, QString());
        });
        QSignalSpy red(&o.s, &VeriServisi::kimlikReddedildi);
        o.s.ormanRaporla(istek(N::ACILIS));
        QCOMPARE(red.size(), 1);
        QCOMPARE(o.s.depo()->durum(HesapDeposu::REDDEDILDI), std::optional<QString>(u"1"_s));
        QVERIFY(!o.s.depo()->durum(rapor_durum::SON_TAM));
        QVERIFY(!o.s.ormanHazir());
        const qsizetype cagri = o.takip.cagrilar().size();
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.takip.cagrilar().size(), cagri);
    }

    // Ağ hatası ve 401 dışı sunucu hatası: çökmez, kimlik kalır, durum yazılmaz; sonraki istek yeniden tam gönderir.
    void ag_hatasi_cokmez()
    {
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        int hata = 0;
        o.takip.hataAyarla([&hata](const QString& uc) {
            if (uc != u"report")
                return;
            if (hata == 1)
                throw AgHatasi("bağlantı yok");
            if (hata == 2)
                throw SunucuHatasi(500, u"server_error"_s, u"Sunucu hatası."_s);
        });
        QSignalSpy red(&o.s, &VeriServisi::kimlikReddedildi);
        hata = 1;
        o.s.ormanRaporla(istek(N::ACILIS));
        hata = 2;
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.takip.cagrilar().count(u"POST v1/report"_s), 2);
        QVERIFY(o.raporlar().isEmpty());
        QVERIFY(!o.s.depo()->durum(rapor_durum::SON_TAM));
        QVERIFY(!o.s.depo()->durum(rapor_durum::SON_OZET));
        QCOMPARE(red.size(), 0);
        QVERIFY(o.s.ormanHazir());
        hata = 0;
        o.s.ormanRaporla(istek(N::ZAMANLAYICI));
        QCOMPARE(o.raporlar().size(), 1);
    }

    // Kapanış: süre dolduysa hiçbir şey; süre içinde HTTP raporu gider ve yanıt gelmezse süre dolunca kesilir (10 sn
    // zaman aşımı beklenmez). İstek: POST /v1/report, Bearer token, {reportData, notesBox} (liveData yok).
    void kapanista_iptal()
    {
        {
            Ortam o(SAAT);
            QVERIFY(o.hazirla());
            o.tohum();
            o.s.kapanisBaslat(0);
            o.s.ormanRaporla(istek(N::KAPANIS));
            QVERIFY(o.takip.cagrilar().isEmpty());
        }
        SahteHttpSunucusu http([](const SahteHttpSunucusu::Istek& i) {
            SahteHttpSunucusu::Yanit y;
            if (i.yol == "/v1/report")
                y.yanitsiz = true;
            else
                y.govde = "{\"messages\":[]}";
            return y;
        });
        Ortam o(SAAT, http.adres());
        QVERIFY(o.hazirla());
        o.tohum();
        o.s.kapanisBaslat(300);
        QElapsedTimer sure;
        sure.start();
        o.s.ormanRaporla(istek(N::KAPANIS));
        QVERIFY2(sure.elapsed() < 3000, qPrintable(QString::number(sure.elapsed())));
        const auto istekler = http.istekler();
        QVERIFY(!istekler.isEmpty());
        const auto& son = istekler.last();
        QCOMPARE(son.yontem, QByteArray("POST"));
        QCOMPARE(son.yol, QByteArray("/v1/report"));
        QCOMPARE(son.basliklar.value("authorization"), QByteArray("Bearer tok"));
        const QJsonObject govde = QJsonDocument::fromJson(son.govde).object();
        QCOMPARE(govde.keys(), (QStringList{u"notesBox"_s, u"reportData"_s}));
        QCOMPARE(govde.value(u"reportData"_s).toObject().value(u"reason"_s).toString(), N::KAPANIS);
        QVERIFY(!o.s.depo()->durum(rapor_durum::SON_TAM));
    }

    // Yalnız durum ucu: POST /v1/status {liveData}.
    void durum_ucu_http()
    {
        SahteHttpSunucusu http([](const SahteHttpSunucusu::Istek&) { return SahteHttpSunucusu::Yanit{}; });
        HttpPlanSunucusu s(http.adres(), u"tok"_s, 5000);
        s.durum(canliDurum(N::ZAMANLAYICI));
        s.rapor(QJsonObject{{u"a"_s, 1}}, canliDurum(N::ACILIS), u"KUTU"_s);
        const auto istekler = http.istekler();
        QCOMPARE(istekler.size(), 2);
        QCOMPARE(istekler[0].yol, QByteArray("/v1/status"));
        QCOMPARE(QJsonDocument::fromJson(istekler[0].govde).object(),
                 (QJsonObject{{u"liveData"_s, canliDurum(N::ZAMANLAYICI)}}));
        QCOMPARE(istekler[1].yol, QByteArray("/v1/report"));
        QCOMPARE(QJsonDocument::fromJson(istekler[1].govde).object(),
                 (QJsonObject{{u"reportData"_s, QJsonObject{{u"a"_s, 1}}}, {u"liveData"_s, canliDurum(N::ACILIS)},
                              {u"notesBox"_s, u"KUTU"_s}}));
        QCOMPARE(istekler[1].basliklar.value("authorization"), QByteArray("Bearer tok"));
    }

    // Mühür (e2e SealedBox.seal): açılır, her seferinde farklı, başka bağlamla ya da bozulunca açılmaz.
    void muhur_gidis_donus()
    {
        const OkuyucuAnahtari::Cift a = OkuyucuAnahtari::uret();
        const QByteArray metin = "{\"notes\":[]} ğüşiöç";
        const auto k1 = muhur::kutuMuhurle(a.acikNokta, metin, u"notes:u1"_s);
        const auto k2 = muhur::kutuMuhurle(a.acikNokta, metin, u"notes:u1"_s);
        QVERIFY(k1 && k2);
        QVERIFY(*k1 != *k2);
        QCOMPARE(QByteArray::fromBase64(k1->toLatin1()).size(), muhur::EK + metin.size());
        QCOMPARE(muhur::kutuAc(a.ozelDer, *k1, u"notes:u1"_s), std::optional<QByteArray>(metin));
        QVERIFY(!muhur::kutuAc(a.ozelDer, *k1, u"notes:u2"_s));
        QVERIFY(!muhur::kutuAc(OkuyucuAnahtari::uret().ozelDer, *k1, u"notes:u1"_s));
        QCOMPARE(muhur::kutuAc(a.ozelDer, *muhur::kutuMuhurle(a.acikNokta, {}, u"b"_s), u"b"_s),
                 std::optional<QByteArray>(QByteArray()));
        QVERIFY(!muhur::kutuMuhurle(QByteArray(65, '\x04'), metin, u"b"_s));
    }

    // OrmanRaporcu: açılış hazır olana dek bekler; baglandi bekleyenin yerine geçer; 5 dakikada bir; hazır değilken
    // tik bekletilmez; kapanışta son istek ve sonra hiçbir şey.
    void raporcu_nedenleri()
    {
        qint64 saat = SAAT;
        OrmanRaporcu r([&saat] { return saat; });
        r.onayAyarla(true);
        QList<RaporIstegi> spy;
        connect(&r, &OrmanRaporcu::raporla, this, [&spy](const RaporIstegi& i) { spy.append(i); });
        const auto nedenler = [&spy] {
            QStringList l;
            for (const RaporIstegi& i : std::as_const(spy)) {
                if (i.canli || i.yalnizDurum || !i.notPaylasimi || i.canliPaylasim)
                    l << u"beklenmeyen"_s;   // canlı kaynak yok, ayarlar varsayılan
                l << i.neden;
            }
            return l;
        };
        r.kitapAcildi();   // baslat'tan önce: yok
        r.baslat();
        QCOMPARE(spy.size(), 0);
        QCOMPARE(r.bekleyen(), std::optional<QString>(N::ACILIS));
        r.kitapAcildi();
        QCOMPARE(r.bekleyen(), std::optional<QString>(N::ACILIS));
        r.baglandi();
        r.kitapKapandi();
        QCOMPARE(r.bekleyen(), std::optional<QString>(N::BAGLANDI));
        saat += OrmanRaporcu::ARALIK_MS;
        r.denetle();   // hazır değil: tik bekletilmez
        QCOMPARE(r.bekleyen(), std::optional<QString>(N::BAGLANDI));
        r.hazirAyarla(true);
        QCOMPARE(nedenler(), QStringList{N::BAGLANDI});
        QVERIFY(!r.bekleyen());
        r.kitapAcildi();
        r.kitapKapandi();
        QCOMPARE(nedenler(), (QStringList{N::BAGLANDI, N::KITAP_ACILDI, N::KITAP_KAPANDI}));
        saat += OrmanRaporcu::ARALIK_MS - 1;
        r.denetle();
        QCOMPARE(spy.size(), 3);
        saat += 1;
        r.denetle();
        QCOMPARE(nedenler().last(), N::ZAMANLAYICI);
        r.denetle();
        QCOMPARE(spy.size(), 4);
        r.hazirAyarla(false);
        saat += OrmanRaporcu::ARALIK_MS;
        r.denetle();
        r.hazirAyarla(true);
        QCOMPARE(spy.size(), 4);
        r.planlarDegisti();
        QCOMPARE(nedenler().last(), N::PLANLAR_DEGISTI);
        r.kapanis();
        QCOMPARE(nedenler().last(), N::KAPANIS);
        r.kitapAcildi();
        saat += OrmanRaporcu::ARALIK_MS;
        r.denetle();
        QCOMPARE(spy.size(), 6);
    }

    // ---- Canlı durum (Task 14, spec §6) ----

    // Kitap kapalıyken ve boştayken canlı durum gitmez: tikler liveData'sız, yalnız durum isteği yok. Okuma boşta
    // kalınca (duraklat ya da 10 dk etkinliksiz; okuyucu kaynağı okumayı vermez) bir kez null, sonra hiçbir şey.
    void bosta_durum_gonderilmez()
    {
        RaporcuOrtami o;
        for (int i = 0; i < 10; ++i)
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        o.r.okumaDegisti();
        QCOMPARE(o.canliSayisi(), 0);
        QCOMPARE(o.istekler.size(), 3);   // 20 dakikada 5 dakikalık tikler (6., 12., 18. dk), canlı durumsuz
        for (const RaporIstegi& i : std::as_const(o.istekler))
            QVERIFY(!i.yalnizDurum && i.neden == N::ZAMANLAYICI);

        o.istekler.clear();
        o.oku();
        o.r.kitapAcildi();
        QCOMPARE(o.canliSayisi(), 1);
        o.okuma.reset();   // boşta: kaynak okumayı vermez, okuyucu henüz bildirmedi (10 dk etkinliksiz)
        o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        QCOMPARE(o.istekler.size(), 2);
        QVERIFY(o.istekler.last().yalnizDurum);
        QCOMPARE(o.istekler.last().neden, N::OKUMA_DURUMU);
        QCOMPARE(RaporcuOrtami::okunan(o.istekler.last()), std::optional<QJsonValue>(QJsonValue::Null));
        o.r.okumaDegisti();   // okuyucu da bildirdi: değişiklik yok
        for (int i = 0; i < 10; ++i)
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        QCOMPARE(o.canliSayisi(), 2);
        for (const RaporIstegi& i : o.istekler.sliced(2))
            QVERIFY(!i.canli && !i.yalnizDurum);
    }

    // Kitap okunurken 2 dakikada bir yalnız durum (etkin süre güncel); başka bir istek liveData taşıdıysa 2 dakika
    // ondan sayılır. Duraklatınca bir kez null; devam edince okuma yeniden. Veri iş parçacığında yalnız durum isteği
    // gün kaydı ve rapor yapmadan POST v1/status olur.
    void okurken_iki_dakikada_bir()
    {
        RaporcuOrtami o;
        const qint64 acilis = o.saat;
        o.oku();
        o.r.kitapAcildi();
        QCOMPARE(o.istekler.size(), 1);
        QCOMPARE(o.istekler[0].neden, N::KITAP_ACILDI);
        QVERIFY(!o.istekler[0].yalnizDurum);
        QCOMPARE(*o.istekler[0].canli, (QJsonObject{{u"reason"_s, N::KITAP_ACILDI}, {u"liveSharing"_s, true},
                                                   {u"reading"_s, okunanKitap(acilis, 0)}}));
        QVERIFY(o.istekler[0].canliPaylasim);
        o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS - 1);
        QCOMPARE(o.istekler.size(), 1);
        o.ilerle(1);   // 2 dk
        QCOMPARE(o.istekler.size(), 2);
        QVERIFY(o.istekler[1].yalnizDurum);
        QCOMPARE(*o.istekler[1].canli, (QJsonObject{{u"reason"_s, N::OKUMA_DURUMU}, {u"liveSharing"_s, true},
                                                   {u"reading"_s, okunanKitap(acilis, 120'000)}}));
        o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);   // 4 dk
        QCOMPARE(o.istekler.size(), 3);
        QVERIFY(o.istekler[2].yalnizDurum);
        o.ilerle(60'000);   // 5 dk: zamanlayıcı canlı durumu taşır
        QCOMPARE(o.istekler.size(), 4);
        QCOMPARE(o.istekler[3].neden, N::ZAMANLAYICI);
        QVERIFY(!o.istekler[3].yalnizDurum);
        QCOMPARE(RaporcuOrtami::okunan(o.istekler[3]), std::optional<QJsonValue>(okunanKitap(acilis, 300'000)));
        o.ilerle(60'000);   // 6 dk: son liveData'dan 1 dk
        QCOMPARE(o.istekler.size(), 4);
        o.ilerle(60'000);   // 7 dk
        QCOMPARE(o.istekler.size(), 5);
        QVERIFY(o.istekler[4].yalnizDurum);
        // Duraklat: birleştirme süresi dolunca bir kez null; duraklatılmışken tik yok.
        o.okuma.reset();
        o.r.okumaDegisti();
        QCOMPARE(o.istekler.size(), 5);
        o.ilerle(OrmanRaporcu::DURUM_GECIKMESI_MS);
        QCOMPARE(o.istekler.size(), 6);
        QVERIFY(o.istekler[5].yalnizDurum);
        QCOMPARE(RaporcuOrtami::okunan(o.istekler[5]), std::optional<QJsonValue>(QJsonValue::Null));
        o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);   // 9 dk
        QCOMPARE(o.istekler.size(), 6);
        // Devam: birleştirme süresi dolunca okuma.
        o.okuma = CanliOkuma{SOZLER, u"Sözler"_s, acilis, 0};
        o.r.okumaDegisti();
        o.ilerle(OrmanRaporcu::DURUM_GECIKMESI_MS);
        QCOMPARE(o.istekler.size(), 7);
        QVERIFY(o.istekler[6].yalnizDurum);
        QVERIFY(RaporcuOrtami::okunan(o.istekler[6])->isObject());

        // Veri iş parçacığı: yalnız durum isteği rapor ve gün kaydı yapmadan status ucuna gider (özet yeni olsa da).
        Ortam v(SAAT);
        QVERIFY(v.hazirla());
        v.tohum();
        v.s.depo()->yerelYaz(u"kitap"_s, PLAN_KITABI, konum(3, 0), v.s.hlc()->damga());   // bugün tamam
        v.s.ormanRaporla(o.istekler[6]);
        QCOMPARE(v.raporlar().size(), 0);
        QCOMPARE(v.takip.durumlar(), QList<QJsonObject>{*o.istekler[6].canli});
        QVERIFY(!v.s.depo()->kayit(NS::ORMAN_GUNU, u"2026-12-05"_s));   // gün kaydı yapılmadı
        QVERIFY(!v.s.depo()->durum(rapor_durum::SON_TAM));
        RaporIstegi bos = o.istekler[6];
        bos.canli.reset();
        v.s.ormanRaporla(bos);
        QCOMPARE(v.takip.durumlar().size(), 1);
        QCOMPARE(v.raporlar().size(), 0);
    }

    // Kitap kapanınca tam olarak bir kez reading:null (kapanma isteğiyle); sonra ne tik ne bildirim. Uygulama kitap
    // açıkken kapanırsa kapanış isteği null taşır. Orman hazır değilken de canlı durum hemen gider (rapor bekler).
    void kapaninca_bir_kez_null()
    {
        const auto nullSayisi = [](const QList<RaporIstegi>& l) {
            return std::count_if(l.cbegin(), l.cend(), [](const RaporIstegi& i) {
                return RaporcuOrtami::okunan(i) == std::optional<QJsonValue>(QJsonValue::Null);
            });
        };
        {
            RaporcuOrtami o;
            o.oku();
            o.r.kitapAcildi();
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
            o.okuma.reset();
            o.r.kitapKapandi();
            QCOMPARE(o.istekler.last().neden, N::KITAP_KAPANDI);
            QVERIFY(!o.istekler.last().yalnizDurum);
            QCOMPARE(RaporcuOrtami::okunan(o.istekler.last()), std::optional<QJsonValue>(QJsonValue::Null));
            o.r.okumaDegisti();
            for (int i = 0; i < 10; ++i)
                o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
            o.r.kapanis();
            QCOMPARE(nullSayisi(o.istekler), 1);
            QCOMPARE(o.istekler.last().neden, N::KAPANIS);
            QVERIFY(!o.istekler.last().canli);
        }
        {
            RaporcuOrtami o;
            o.oku();
            o.r.kitapAcildi();
            o.r.kapanis();   // okuyucu kitabı kapatmadan uygulama kapanıyor: kaynak hâlâ okuma verse de null
            QCOMPARE(o.istekler.last().neden, N::KAPANIS);
            QCOMPARE(RaporcuOrtami::okunan(o.istekler.last()), std::optional<QJsonValue>(QJsonValue::Null));
            QCOMPARE(nullSayisi(o.istekler), 1);
        }
        {
            RaporcuOrtami o;
            o.r.hazirAyarla(false);
            o.oku();
            o.r.kitapAcildi();
            QCOMPARE(o.istekler.size(), 1);
            QVERIFY(o.istekler[0].yalnizDurum);
            QVERIFY(RaporcuOrtami::okunan(o.istekler[0])->isObject());
            QCOMPARE(o.r.bekleyen(), std::optional<QString>(N::KITAP_ACILDI));
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
            QCOMPARE(o.istekler.size(), 2);
            QVERIFY(o.istekler[1].yalnizDurum);
            o.okuma.reset();
            o.r.kitapKapandi();
            QCOMPARE(o.istekler.size(), 3);
            QVERIFY(o.istekler[2].yalnizDurum);
            QCOMPARE(RaporcuOrtami::okunan(o.istekler[2]), std::optional<QJsonValue>(QJsonValue::Null));
            o.r.hazirAyarla(true);   // bekleyen rapor gider; canlı durum değişmedi, kitap kapalı: liveData yok
            QCOMPARE(o.istekler.size(), 4);
            QCOMPARE(o.istekler[3].neden, N::KITAP_ACILDI);
            QVERIFY(!o.istekler[3].canli);
            QCOMPARE(nullSayisi(o.istekler), 1);
        }
    }

    // Canlı paylaşım kapalıyken liveData hiç eklenmez (okurken de, durum değişince de); istekler liveSharing:false.
    // Açılınca hemen baglandi isteği okumayla; kapatılınca bir kez {liveSharing:false, reading:null}, sonra yine hiç.
    void onaysiz_canli_yok()
    {
        RaporcuOrtami o(false);
        o.oku();
        o.r.kitapAcildi();
        for (int i = 0; i < 5; ++i)
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        o.okuma.reset();
        o.r.okumaDegisti();
        o.r.kitapKapandi();
        QCOMPARE(o.canliSayisi(), 0);
        QCOMPARE(o.istekler.size(), 3);   // kitap açıldı, 6. dakikanın tiki, kitap kapandı
        for (const RaporIstegi& i : std::as_const(o.istekler))
            QVERIFY(!i.canliPaylasim && !i.yalnizDurum);

        o.istekler.clear();
        o.oku();
        o.r.paylasimAyarla(true, true);
        QCOMPARE(o.istekler.size(), 1);
        QCOMPARE(o.istekler[0].neden, N::BAGLANDI);
        QVERIFY(o.istekler[0].canliPaylasim);
        QVERIFY(RaporcuOrtami::okunan(o.istekler[0])->isObject());
        o.r.paylasimAyarla(true, true);   // değişmedi
        QCOMPARE(o.istekler.size(), 1);
        o.r.paylasimAyarla(true, false);
        QCOMPARE(o.istekler.size(), 2);
        QCOMPARE(o.istekler[1].neden, N::BAGLANDI);
        QVERIFY(!o.istekler[1].canliPaylasim);
        QCOMPARE(*o.istekler[1].canli, canliDurum(N::BAGLANDI));
        for (int i = 0; i < 5; ++i)
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        o.r.kapanis();
        QCOMPARE(o.canliSayisi(), 2);
    }

    // Hesap onayı güncel değilken (sürüm 2 bildirimi yanıtlanmadı; eski onay notların gitmeyeceğini söylüyordu) hiçbir
    // istek çıkmaz: ne rapor (not kutusu), ne yalnız durum, ne kapanış. İstekler tek bekleyende birleşir ve yanıt
    // gelince gider.
    void onay_bildirimi_yanitlanmadan_istek_yok()
    {
        RaporcuOrtami o(true, false);
        QCOMPARE(o.r.bekleyen(), std::optional<QString>(N::ACILIS));
        o.oku();
        o.r.kitapAcildi();
        o.r.okumaDegisti();
        o.r.paylasimAyarla(false, true);
        o.r.paylasimAyarla(true, true);
        o.r.planlarDegisti();
        for (int i = 0; i < 5; ++i)
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        o.r.hazirAyarla(false);
        o.r.okumaDegisti();
        o.ilerle(OrmanRaporcu::DURUM_GECIKMESI_MS);
        o.r.hazirAyarla(true);
        QVERIFY(o.istekler.isEmpty());

        o.r.onayAyarla(true);
        QCOMPARE(o.istekler.size(), 1);
        QCOMPARE(o.istekler[0].neden, N::BAGLANDI);   // tek bekleyen: her zaman tam olan diğerlerinin yerine
        QVERIFY(!o.istekler[0].yalnizDurum);
        QVERIFY(o.istekler[0].notPaylasimi);
        QVERIFY(RaporcuOrtami::okunan(o.istekler[0])->isObject());
        o.r.onayAyarla(true);
        QCOMPARE(o.istekler.size(), 1);
        o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);   // sonra her şey olağan: okunan kitap gider
        QCOMPARE(o.istekler.size(), 2);
        QVERIFY(RaporcuOrtami::okunan(o.istekler[1])->isObject());

        // Kapanış da (kitap açıkken, orman hazır değilken de) yanıtsız gitmez.
        for (const bool hazir : {true, false}) {
            RaporcuOrtami k(true, false);
            k.r.hazirAyarla(hazir);
            k.oku();
            k.r.kitapAcildi();
            k.r.kapanis();
            QVERIFY(k.istekler.isEmpty());
        }
    }

    // Canlı paylaşım açılınca okunan kitap yoksa liveData eklenmez: reading:null Takip'teki telefonun canlı okumasını
    // silerdi. Kitap okunmaya başlayınca gelir.
    void canli_acilinca_okuma_yoksa_null_yok()
    {
        RaporcuOrtami o(false);
        o.r.paylasimAyarla(true, true);
        QCOMPARE(o.istekler.size(), 1);
        QCOMPARE(o.istekler[0].neden, N::BAGLANDI);
        QVERIFY(o.istekler[0].canliPaylasim);
        QVERIFY(!o.istekler[0].canli);
        for (int i = 0; i < 3; ++i)
            o.ilerle(OrmanRaporcu::CANLI_ARALIK_MS);
        QCOMPARE(o.canliSayisi(), 0);
        o.oku();
        o.r.okumaDegisti();
        o.ilerle(OrmanRaporcu::DURUM_GECIKMESI_MS);
        QCOMPARE(o.canliSayisi(), 1);
        QVERIFY(RaporcuOrtami::okunan(o.istekler.last())->isObject());
    }

    // Okuma durumu hızla değişirse (ör. pencereler arasında gidip gelme) DURUM_GECIKMESI_MS içindeki değişimler tek
    // yalnız durum isteğinde birleşir: son hâl gider.
    void durum_degisimleri_birlesir()
    {
        RaporcuOrtami o;
        o.oku();
        o.r.kitapAcildi();
        QCOMPARE(o.canliSayisi(), 1);
        o.istekler.clear();
        for (int i = 0; i < 3; ++i) {
            o.okuma.reset();
            o.r.okumaDegisti();
            o.ilerle(300);
            o.oku();
            o.r.okumaDegisti();
            o.ilerle(300);
        }
        o.okuma.reset();
        o.r.okumaDegisti();
        QVERIFY(o.istekler.isEmpty());
        o.ilerle(OrmanRaporcu::DURUM_GECIKMESI_MS);
        QCOMPARE(o.istekler.size(), 1);
        QVERIFY(o.istekler[0].yalnizDurum);
        QCOMPARE(RaporcuOrtami::okunan(o.istekler[0]), std::optional<QJsonValue>(QJsonValue::Null));
        o.ilerle(OrmanRaporcu::DURUM_GECIKMESI_MS);
        QCOMPARE(o.istekler.size(), 1);
    }

    // "Notlarımı sorumlumla paylaş" kapatılınca hemen (baglandi: her zaman tam) ve sonraki her rapor notesSharing:false
    // ve kutusuz gider; açılınca kutu yeniden.
    void not_paylasimi_ayari_sonraki_rapora()
    {
        RaporcuOrtami o(false);
        o.r.paylasimAyarla(false, false);
        QCOMPARE(o.istekler.size(), 1);
        QCOMPARE(o.istekler[0].neden, N::BAGLANDI);
        QVERIFY(!o.istekler[0].notPaylasimi);
        o.ilerle(OrmanRaporcu::ARALIK_MS);
        QCOMPARE(o.istekler.size(), 2);
        QVERIFY(!o.istekler[1].notPaylasimi);

        Ortam v(SAAT);
        QVERIFY(v.hazirla());
        v.tohum();
        v.s.ormanRaporla(istek(N::ACILIS));
        QVERIFY(v.raporlar().last().notesBox);
        v.s.ormanRaporla(o.istekler[0]);
        QCOMPARE(v.raporlar().size(), 2);
        QVERIFY(!v.raporlar().last().notesBox);
        QCOMPARE(v.raporlar().last().reportData.value(u"notesSharing"_s).toBool(true), false);
        o.r.paylasimAyarla(true, false);
        QVERIFY(o.istekler.last().notPaylasimi);
        v.s.ormanRaporla(o.istekler.last());
        QCOMPARE(v.raporlar().size(), 3);
        QVERIFY(v.raporlar().last().notesBox);
    }

    // 19:00 devrinden 2 sn önce gunKaydi(an); uyku yüzünden geç tetiklense de an devirden önce; her gün bir kez.
    void raporcu_devir_kaydi()
    {
        qint64 saat = yerel("2026-12-05", 18, 50);
        OrmanRaporcu r([&saat] { return saat; });
        r.onayAyarla(true);
        QSignalSpy gun(&r, &OrmanRaporcu::gunKaydi);
        r.baslat();
        saat = yerel("2026-12-05", 18, 59, 57) + 999;
        r.denetle();
        QCOMPARE(gun.size(), 0);
        saat += 1;
        r.denetle();
        QCOMPARE(gun.size(), 1);
        QCOMPARE(gun.last().at(0).toLongLong(), yerel("2026-12-05", 18, 59, 58));
        saat = yerel("2026-12-05", 20, 0);
        r.denetle();
        QCOMPARE(gun.size(), 1);
        saat = yerel("2026-12-07", 9, 0);   // 6 Aralık'ın devri uykuda geçti
        r.denetle();
        QCOMPARE(gun.size(), 2);
        QCOMPARE(gun.last().at(0).toLongLong(), yerel("2026-12-06", 18, 59, 58));
        r.denetle();
        QCOMPARE(gun.size(), 2);
    }

    // Final inceleme I2: sürüm 2 bildiriminden önce bağlanmış (güncelleyen) kurulumda not paylaşımı bildirimdeki
    // anahtarla seçilir ve kapalı başlar: Ayarlar'daki varsayılan açık değer yanıta kadar hiçbir isteğe girmez,
    // dokunulmadan yanıtlanan bildirimden sonraki ilk raporda not kutusu yoktur; anahtar açıldıysa vardır.
    void guncelleyen_kurulumda_not_kutusu_bildirimle_data()
    {
        QTest::addColumn<bool>("notlar");
        QTest::newRow("anahtar kapalı (dokunulmadı)") << false;
        QTest::newRow("anahtar açıldı") << true;
    }
    void guncelleyen_kurulumda_not_kutusu_bildirimle()
    {
        QFETCH(bool, notlar);
        Ayarlar* a = Ayarlar::ornek();
        a->hesapOnaySurumuAyarla(1);
        a->notPaylasimiAyarla(true);   // spec varsayılanı (yeni kurulum gibi)
        a->canliPaylasimAyarla(false);
        Ortam o(SAAT);
        QVERIFY(o.hazirla());
        o.tohum();
        OrmanRaporcu r([&o] { return o.saat(); });
        QObject::connect(&r, &OrmanRaporcu::raporla, &r, [&o](const RaporIstegi& i) { o.s.ormanRaporla(i); });
        r.ayarlariIzle(a);
        r.baslat();
        r.hazirAyarla(true);
        r.kitapAcildi();
        QVERIFY(o.takip.cagrilar().isEmpty());

        BaglanDenetleyici d;
        d.hesapBildirimiYanitla(false, notlar);
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QCOMPARE(o.raporlar().size(), 1);
        QCOMPARE(o.raporlar()[0].notesBox.has_value(), notlar);
        QCOMPARE(o.raporlar()[0].reportData.value(u"notesSharing"_s), QJsonValue(notlar));
        r.durdur();
        a->notPaylasimiAyarla(true);
    }

    // Final inceleme I1: okur günü 19:00'dan önce bitirdi, kapak kapandı (ne 5 dakikalık tik ne devir işledi); ertesi
    // sabah uyanınca ilk olay (vadesi geçmiş tik, kitap açma ya da kapanış) rapor ister. Devir kaydı rapordan önce
    // kuyruğa girmeli: yoksa rapor yeni okuma gününde biten günü kuru yazar ve Takip'e öyle gider. Gerçek servis
    // (sınama iş parçacığında), raporcuyla aynı sanal saat.
    void uyanista_devir_rapordan_once_data()
    {
        QTest::addColumn<int>("yol");
        QTest::newRow("tik") << 0;
        QTest::newRow("kitap_acildi") << 1;
        QTest::newRow("kapanis") << 2;
        QTest::newRow("bekleyen") << 3;   // orman hazır değilken bekletilen istek, uyanınca hazır olunca gider
    }
    void uyanista_devir_rapordan_once()
    {
        QFETCH(int, yol);
        Ortam o(yerel("2026-12-05", 18, 40));
        QVERIFY(o.hazirla());
        o.tohum();
        OrmanRaporcu r([&o] { return o.saat(); });
        QStringList sira;
        QList<QJsonObject> raporlar;
        QObject::connect(&r, &OrmanRaporcu::gunKaydi, &r, [&](qint64 an) {
            sira << u"gun %1"_s.arg(QDateTime::fromMSecsSinceEpoch(an).toString(u"MM-dd HH:mm:ss"_s));
            o.s.devirKaydi(an);
        });
        QObject::connect(&r, &OrmanRaporcu::raporla, &r, [&](const RaporIstegi& i) {
            sira << u"rapor "_s + i.neden;
            const qsizetype once = o.raporlar().size();
            o.s.ormanRaporla(i);
            if (o.raporlar().size() > once)
                raporlar << o.raporlar().last().reportData;
        });
        r.paylasimAyarla(true, false);
        r.onayAyarla(true);
        r.hazirAyarla(true);
        r.baslat();   // açılış raporu 18:40'ta: gün henüz bitmedi
        sira.clear();
        raporlar.clear();
        // 18:47: günün okuması bitti (plan kitabının 3. bölümü); sonra uyku.
        o.saatAyarla(yerel("2026-12-05", 18, 47));
        o.s.depo()->yerelYaz(u"kitap"_s, PLAN_KITABI, konum(3, 0), o.s.hlc()->damga());
        if (yol == 3) {
            r.hazirAyarla(false);
            r.kitapKapandi();   // bekler
            QVERIFY(sira.isEmpty());
        }
        o.saatAyarla(yerel("2026-12-06", 8, 0));
        if (yol == 0)
            r.denetle();
        else if (yol == 1)
            r.kitapAcildi();
        else if (yol == 2)
            r.kapanis();
        else
            r.hazirAyarla(true);

        QVERIFY2(!sira.isEmpty() && sira.first() == u"gun 12-05 18:59:58"_s, qPrintable(sira.join(u", "_s)));
        QVERIFY2(sira.size() >= 2 && sira.at(1).startsWith(u"rapor "_s), qPrintable(sira.join(u", "_s)));
        QCOMPARE(sira.count(u"gun 12-05 18:59:58"_s), 1);
        QVERIFY(!raporlar.isEmpty());
        const QJsonObject biten{{u"date"_s, u"2026-12-05"_s}, {u"completed"_s, true}};
        for (const QJsonObject& d : std::as_const(raporlar))
            QVERIFY2(d.value(u"forest"_s).toArray().contains(biten),
                     qPrintable(QString::fromUtf8(QJsonDocument(d.value(u"forest"_s).toArray()).toJson(
                         QJsonDocument::Compact))));
        QVERIFY(gunTamam(*o.s.depo(), u"2026-12-05"_s));
        if (yol == 0) {   // devir bir kez: sonraki tik yeniden yaymaz
            o.saatAyarla(yerel("2026-12-06", 8, 6));
            r.denetle();
            QCOMPARE(sira.count(u"gun 12-05 18:59:58"_s), 1);
        }
    }

    // Görev 11 devri: okur günü bitirdi ve uygulamayı hemen kapattı (hiçbir ekran yeniden hesaplamadı): kapanış yolu
    // gün kaydını yapar ve son eşitleme onu sunucuya taşır. Gerçek veri iş parçacığı (VeriVekili), gerçek saat.
    void kapanista_gun_kaydi()
    {
        QTemporaryDir dizin;
        // Sabit saat (bugün 12:00): sınama 19:00 devrinde ya da gece yarısında koşsa da gün aynı kalır.
        const qint64 sabit = QDateTime(QDate::currentDate(), QTime(12, 0)).toMSecsSinceEpoch();
        const QDate bugun = okumaGunu(QDateTime::fromMSecsSinceEpoch(sabit));
        const QString iso = bugun.toString(Qt::ISODate);
        {
            Depo d(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.durumYaz(plan_durum::KITAP_ONEKI + PLAN_KITABI,
                       planDosyasi(PLAN_KITABI, {bugun.addDays(-2).toString(Qt::ISODate),
                                                 bugun.addDays(-1).toString(Qt::ISODate), iso}));
            d.yerelYaz(u"kitap"_s, PLAN_KITABI, konum(3, 0),
                       Hlc::bicim(QDateTime::currentMSecsSinceEpoch() - 60'000, 0, u"0123456789abcdef0123456789abcdef"_s));
        }
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* v = VeriVekili::ornek();
        v->sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        v->saatAyarla([sabit] { return sabit; });
        QSignalSpy kapanis(v, &VeriVekili::kapanisBasladi);
        v->baslat(dizin.path());
        QTRY_VERIFY(v->hazir());
        v->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"masaustu"_s, KULLANICI);
        v->onayVer();
        v->esitle(u"ilk"_s);
        QTRY_VERIFY_WITH_TIMEOUT(v->ormanHazir(), 10000);
        QVERIFY(v->planVerisi().ormanGunleri.isEmpty());   // hiçbir ekran kaydetmedi
        v->durdur();
        QCOMPARE(kapanis.size(), 1);
        v->sunucuFabrikasiAyarla({});
        v->saatAyarla({});
        const auto sunucuda = esitleme.kayit(NS::ORMAN_GUNU, iso);
        QVERIFY(sunucuda && sunucuda->doc);
        QVERIFY(ormanGunuTamam(sunucuda->doc));
        Depo d(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        QVERIFY(gunTamam(d, iso));
    }
};

QTEST_MAIN(TstOrmanRaporu)
#include "tst_orman_raporu.moc"
