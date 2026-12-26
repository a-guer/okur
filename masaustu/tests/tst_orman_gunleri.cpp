// Masaüstü Orman Task 11: orman günleri. Ağaç listesi (ReadingForest.trees), `orman_gunu` okuması (bozuk belge
// false), gün kaydı (ReadingPlanTracker.record: bugün tamam, geçmiş kuru yalnız kayıt yoksa, plan_gunu_ozeti yalnız
// değişince) ve kayıt kapısı: eşitleme açık ve ilk tam çekme bitmeden VeriServisi hiçbir orman günü yazmaz.
// VEYA kuralı (uzak kayıt uygulaması) tst_esitleme_motoru'nda.

#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimeZone>

#include "arayuz/VeriServisi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/plan/PlanAlici.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace NS = kelam::orman_ns;

namespace {

using T = PlanDurumTuru;

const QString KURULUM = u"0123456789abcdef0123456789abcdef"_s;
const QString TELEFON = u"telefon01"_s;
const qint64 SIMDI = 1'765'000'000'000;

QDate t(const char* iso) { return QDate::fromString(QString::fromLatin1(iso), Qt::ISODate); }

PlanGunHali hal(const QString& kitap, const QString& baslik, bool atama, bool bugunAtanmis, PlanDurumu durum,
                std::optional<int> gunNo = 3)
{
    PlanGunHali h;
    h.kitap = kitap;
    h.baslik = baslik;
    h.gun = PlanGunDurumu{atama, bugunAtanmis, durum};
    h.gunNo = gunNo;
    h.gunSayisi = 10;
    h.baslangic = t("2026-12-03");
    h.bitis = t("2026-12-12");
    return h;
}

const PlanDurumu TAMAM{T::Tamam, 1, 0};

std::optional<Kayit> bul(const GunKaydiSonucu& s, const QString& ns, const QString& key)
{
    for (const Kayit& k : s.yazilacaklar)
        if (k.ns == ns && k.key == key)
            return k;
    return std::nullopt;
}

int say(const GunKaydiSonucu& s, const QString& ns)
{
    int n = 0;
    for (const Kayit& k : s.yazilacaklar)
        n += k.ns == ns;
    return n;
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

} // namespace

class TstOrmanGunleri : public QObject {
    Q_OBJECT

private slots:
    // ReadingForest.trees: okuma gününden önceki kayıtlar, tarih sırasıyla; bugün ve sonrası listede yok.
    void agaclar_okuma_gunune_kadar()
    {
        const QHash<QDate, bool> kayitli{{t("2026-12-01"), true},
                                         {t("2026-11-29"), false},
                                         {t("2026-12-04"), true},
                                         {t("2026-12-05"), true},
                                         {t("2026-12-06"), false}};
        const QList<orman::OrmanAgaci> a = ormanAgaclari(kayitli, t("2026-12-05"));
        QCOMPARE(a.size(), 3);
        QCOMPARE(a.at(0).tarih, t("2026-11-29"));
        QVERIFY(!a.at(0).tamam);
        QCOMPARE(a.at(1).tarih, t("2026-12-01"));
        QVERIFY(a.at(1).tamam);
        QCOMPARE(a.at(2).tarih, t("2026-12-04"));
        QVERIFY(a.at(2).tamam);
        QVERIFY(ormanAgaclari({}, t("2026-12-05")).isEmpty());
    }

    // Review Focus 2: `completed` bool değilse ya da yoksa false (org.json optBoolean: "true"/"false" dizesi de);
    // tarih olmayan anahtar atlanır, silinmiş kayıt (mezar taşı) yok sayılır.
    void bozuk_belge_false()
    {
        QVERIFY(!ormanGunuTamam(std::nullopt));
        QVERIFY(!ormanGunuTamam(QJsonObject{}));
        QVERIFY(!ormanGunuTamam(QJsonObject{{u"completed"_s, u"evet"_s}}));
        QVERIFY(!ormanGunuTamam(QJsonObject{{u"completed"_s, QJsonValue::Null}}));
        QVERIFY(!ormanGunuTamam(QJsonObject{{u"completed"_s, 1}}));
        QVERIFY(ormanGunuTamam(QJsonObject{{u"completed"_s, true}}));
        QVERIFY(ormanGunuTamam(QJsonObject{{u"completed"_s, u"TRUE"_s}}));

        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const QString h = Hlc::bicim(SIMDI, 0, TELEFON);
        qint64 seq = 0;
        const auto uygula = [&](const QString& key, const std::optional<QJsonObject>& doc, bool silindi = false) {
            QCOMPARE(depo.uzaktanUygula({NS::ORMAN_GUNU, key, doc, h, silindi, ++seq}), Depo::Uygulama::Uygulandi);
        };
        uygula(u"2026-12-01"_s, QJsonObject{});
        uygula(u"2026-12-02"_s, QJsonObject{{u"completed"_s, u"evet"_s}});
        uygula(u"2026-12-03"_s, std::nullopt);   // silinmemiş, belgesi null
        uygula(u"2026-12-04"_s, QJsonObject{{u"completed"_s, QJsonValue::Null}});
        uygula(u"2026-12-05"_s, QJsonObject{{u"completed"_s, true}, {u"recordedAt"_s, 5}});
        uygula(u"2026-12-06"_s, QJsonObject{{u"completed"_s, true}}, true);   // silindi
        uygula(u"bozuk"_s, QJsonObject{{u"completed"_s, true}});
        uygula(u"2026-13-01"_s, QJsonObject{{u"completed"_s, true}});
        const QHash<QDate, bool> g = ormanGunleriOku(depo);
        QCOMPARE(g.size(), 5);
        QCOMPARE(g.value(t("2026-12-01"), true), false);
        QCOMPARE(g.value(t("2026-12-02"), true), false);
        QCOMPARE(g.value(t("2026-12-03"), true), false);
        QCOMPARE(g.value(t("2026-12-04"), true), false);
        QCOMPARE(g.value(t("2026-12-05"), false), true);
        QVERIFY(!g.contains(t("2026-12-06")));
    }

    // Bugün tamamsa bugünün orman_gunu'su true (kayıtlı true değilse; false ise true'ya döner); değilse yazılmaz.
    void kayit_bugun_tamam()
    {
        const QDate bugun = t("2026-12-05");
        const QList<PlanGunHali> tamam{hal(u"k"_s, u"Sözler"_s, true, true, TAMAM)};
        GunKaydiSonucu s = gunuKaydet(tamam, {bugun}, {}, std::nullopt, bugun, SIMDI);
        const auto k = bul(s, NS::ORMAN_GUNU, u"2026-12-05"_s);
        QVERIFY(k && k->doc);
        QCOMPARE(*k->doc, (QJsonObject{{u"completed"_s, true}, {u"recordedAt"_s, SIMDI}}));
        QVERIFY(!k->silindi);
        QVERIFY(k->hlc.isEmpty());
        QCOMPARE(say(s, NS::ORMAN_GUNU), 1);

        // Kayıtlı false → true'ya döner; kayıtlı true → yeniden yazılmaz.
        s = gunuKaydet(tamam, {bugun}, {{bugun, false}}, std::nullopt, bugun, SIMDI);
        QVERIFY(bul(s, NS::ORMAN_GUNU, u"2026-12-05"_s));
        s = gunuKaydet(tamam, {bugun}, {{bugun, true}}, std::nullopt, bugun, SIMDI);
        QCOMPARE(say(s, NS::ORMAN_GUNU), 0);

        // Bugünkü ataması olmayan (önden okunan 1. gün) ya da sürmekte olan gün tamam değildir.
        s = gunuKaydet({hal(u"k"_s, u"Sözler"_s, true, false, TAMAM)}, {bugun.addDays(1)}, {}, std::nullopt, bugun,
                       SIMDI);
        QCOMPARE(say(s, NS::ORMAN_GUNU), 0);
        s = gunuKaydet({hal(u"k"_s, u"Sözler"_s, true, true, TAMAM),
                        hal(u"m"_s, u"Mektubat"_s, true, true, {T::Suruyor, 0.5, 0})},
                       {bugun}, {}, std::nullopt, bugun, SIMDI);
        QCOMPARE(say(s, NS::ORMAN_GUNU), 0);
        // Hiç plan yoksa hiçbir şey yazılmaz.
        QVERIFY(gunuKaydet({}, {}, {}, std::nullopt, bugun, SIMDI).yazilacaklar.isEmpty());
    }

    // Kaydı olmayan geçmiş plan günleri false; var olan kayda (true ya da false) dokunulmaz; bugün ve sonrası yok.
    void kayit_gecmis_kuru_yalniz_yoksa()
    {
        const QDate bugun = t("2026-12-05");
        const QList<QDate> tarihler{t("2026-12-03"), t("2026-12-01"), t("2026-12-02"), t("2026-12-03"),
                                    t("2026-12-04"), bugun, t("2026-12-06")};
        const QHash<QDate, bool> kayitli{{t("2026-12-01"), true}, {t("2026-12-02"), false}};
        const GunKaydiSonucu s = gunuKaydet({hal(u"k"_s, u"Sözler"_s, true, true, {T::Geride, 0, 2})}, tarihler,
                                            kayitli, std::nullopt, bugun, SIMDI);
        QStringList kuru;
        for (const Kayit& k : s.yazilacaklar)
            if (k.ns == NS::ORMAN_GUNU) {
                QCOMPARE(*k.doc, (QJsonObject{{u"completed"_s, false}, {u"recordedAt"_s, SIMDI}}));
                kuru << k.key;
            }
        QCOMPARE(kuru, (QStringList{u"2026-12-03"_s, u"2026-12-04"_s}));
    }

    // plan_gunu_ozeti: Android alanları ve booksJson (başlık sırası, anahtar sırası, Float duyarlığı, null gün).
    void ozet_android_alanlari()
    {
        const QDate bugun = t("2026-12-05");
        QList<PlanGunHali> planlar{
            hal(u"herkul:risale:sualar"_s, u"Şualar"_s, true, true, {T::Suruyor, 0.4, 0}),
            hal(u"herkul:risale:sozler"_s, u"Sözler"_s, true, true, TAMAM),
            hal(u"herkul:risale:mektubat"_s, u"Mektubat"_s, false, false, {T::Baslamadi, 0, 0}, std::nullopt),
            hal(u"herkul:risale:lemalar"_s, u"Lem'alar"_s, true, false, {T::Geride, 0, 2}, 1)};
        const GunKaydiSonucu s = gunuKaydet(planlar, {}, {}, std::nullopt, bugun, SIMDI);
        const auto oz = bul(s, NS::PLAN_GUNU_OZETI, u"2026-12-05"_s);
        QVERIFY(oz && oz->doc);
        const QJsonObject d = *oz->doc;
        QCOMPARE(d.keys(), (QStringList{u"booksJson"_s, u"complete"_s, u"growth"_s, u"hasAssignment"_s}));
        QCOMPARE(d.value(u"growth"_s).toDouble(), double(float((0.4 + 1 + 0) / 3)));
        QCOMPARE(d.value(u"complete"_s), QJsonValue(false));
        QCOMPARE(d.value(u"hasAssignment"_s), QJsonValue(true));
        const QString beklenen =
            u"[{\"bookId\":\"herkul:risale:lemalar\",\"title\":\"Lem'alar\",\"status\":\"BEHIND\",\"fraction\":0,\"daysBehind\":2,"
            u"\"dayNumber\":1,\"dayCount\":10,\"startDate\":\"2026-12-03\",\"endDate\":\"2026-12-12\"},"
            u"{\"bookId\":\"herkul:risale:mektubat\",\"title\":\"Mektubat\",\"status\":\"NOT_STARTED\",\"fraction\":0,"
            u"\"daysBehind\":0,\"dayNumber\":null,\"dayCount\":10,\"startDate\":\"2026-12-03\",\"endDate\":\"2026-12-12\"},"
            u"{\"bookId\":\"herkul:risale:sozler\",\"title\":\"Sözler\",\"status\":\"COMPLETE\",\"fraction\":1,\"daysBehind\":0,"
            u"\"dayNumber\":3,\"dayCount\":10,\"startDate\":\"2026-12-03\",\"endDate\":\"2026-12-12\"},"
            u"{\"bookId\":\"herkul:risale:sualar\",\"title\":\"Şualar\",\"status\":\"IN_PROGRESS\",\"fraction\":0.4000000059604645,"
            u"\"daysBehind\":0,\"dayNumber\":3,\"dayCount\":10,\"startDate\":\"2026-12-03\",\"endDate\":\"2026-12-12\"}]"_s;
        QCOMPARE(d.value(u"booksJson"_s).toString(), beklenen);

        // Bugün kayıtlı true ise özet de tamam (bugün hesapta tamam olmasa da).
        const GunKaydiSonucu s2 = gunuKaydet(planlar, {}, {{bugun, true}}, std::nullopt, bugun, SIMDI);
        QCOMPARE(bul(s2, NS::PLAN_GUNU_OZETI, u"2026-12-05"_s)->doc->value(u"complete"_s), QJsonValue(true));
        // Ataması olan plan yoksa özet yazılmaz.
        QCOMPARE(say(gunuKaydet({planlar.at(2)}, {}, {}, std::nullopt, bugun, SIMDI), NS::PLAN_GUNU_OZETI), 0);
    }

    // Özet depodakiyle aynı içerikteyse yazılmaz (5 dk'da bir HLC ilerletip yeniden göndermez); booksJson'un
    // anahtar sırası ya da sayı yazımı (telefonun yazdığı) fark sayılmaz; içerik değişince yazılır.
    void ozet_yalniz_degisince()
    {
        const QDate bugun = t("2026-12-05");
        const QList<PlanGunHali> planlar{hal(u"k"_s, u"Sözler"_s, true, true, {T::Suruyor, 0.5, 0})};
        const GunKaydiSonucu ilk = gunuKaydet(planlar, {}, {}, std::nullopt, bugun, SIMDI);
        Kayit mevcut = *bul(ilk, NS::PLAN_GUNU_OZETI, u"2026-12-05"_s);
        mevcut.hlc = Hlc::bicim(SIMDI, 0, KURULUM);
        QCOMPARE(say(gunuKaydet(planlar, {}, {}, mevcut, bugun, SIMDI + 60'000), NS::PLAN_GUNU_OZETI), 0);

        // Telefonun yazımı: aynı içerik, Android anahtar sırası ve "0.5" yerine 0.50.
        Kayit telefon = mevcut;
        QJsonObject doc = *mevcut.doc;
        doc.insert(u"booksJson"_s,
                   u"[{\"title\":\"Sözler\",\"bookId\":\"k\",\"status\":\"IN_PROGRESS\",\"fraction\":0.50,\"daysBehind\":0,"
                   u"\"dayNumber\":3,\"dayCount\":10,\"startDate\":\"2026-12-03\",\"endDate\":\"2026-12-12\"}]"_s);
        telefon.doc = doc;
        QCOMPARE(say(gunuKaydet(planlar, {}, {}, telefon, bugun, SIMDI), NS::PLAN_GUNU_OZETI), 0);

        // İlerleme değişti → yazılır. Silinmiş özet → yazılır.
        const QList<PlanGunHali> ilerledi{hal(u"k"_s, u"Sözler"_s, true, true, {T::Suruyor, 0.75, 0})};
        QCOMPARE(say(gunuKaydet(ilerledi, {}, {}, mevcut, bugun, SIMDI), NS::PLAN_GUNU_OZETI), 1);
        Kayit silinmis = mevcut;
        silinmis.silindi = true;
        silinmis.doc.reset();
        QCOMPARE(say(gunuKaydet(planlar, {}, {}, silinmis, bugun, SIMDI), NS::PLAN_GUNU_OZETI), 1);
    }

    // Spec §6 "Ön koşul": eşitleme kapalıyken (kimlik yok / onay yok) ve ilk tam çekme sürerken gün kaydı yapılmaz,
    // depoda orman_gunu yazılmaz. Çekme bitince ormanHazir olur ve kayıt yapılır; değişmeyen gün yeniden yazılmaz.
    // Çıkış hazırlığı sıfırlar: yeniden bağlanınca bir tam çekme daha gerekir.
    void hazir_degilken_kayit_yok()
    {
        QTemporaryDir dizin;
        // 5 Aralık 10:00 (yerel saat): okuma günü 5 Aralık.
        const qint64 saat = QDateTime(t("2026-12-05"), QTime(10, 0)).toMSecsSinceEpoch();
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriServisi s;
        s.saatAyarla([saat] { return saat; });
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        QSignalSpy hazir(&s, &VeriServisi::ormanHazirDegisti);
        s.baslat(dizin.path());
        Depo& depo = *s.depo();
        const QString kitap = u"deneme:kitap"_s;
        // Plan 3/4/5 Aralık (bölüm 1/2/3 başı); okur bölüm 3 başında: bugün tamam, 3 ve 4 Aralık kayıtsız.
        depo.durumYaz(plan_durum::KITAP_ONEKI + kitap,
                      planDosyasi(kitap, {u"2026-12-03"_s, u"2026-12-04"_s, u"2026-12-05"_s}));
        depo.yerelYaz(u"kitap"_s, kitap,
                      QJsonObject{{u"locatorJson"_s,
                                   u"{\"type\":\"lumi_reader_position\",\"chapterIndex\":3,\"characterOffset\":0}"_s},
                                  {u"readingProgress"_s, 0.5}},
                      s.hlc()->damga());
        const auto ormanSayisi = [&] { return depo.kayitlar(NS::ORMAN_GUNU).size() + depo.kayitlar(NS::PLAN_GUNU_OZETI).size(); };

        // Kimlik yok.
        s.ormanGunleriniKaydet();
        QVERIFY(!s.ormanHazir());
        QCOMPARE(ormanSayisi(), 0);
        // Kimlik var, onay yok.
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"masaustu"_s, u"u1"_s);
        s.ormanGunleriniKaydet();
        QVERIFY(!s.ormanHazir());
        QCOMPARE(ormanSayisi(), 0);
        // Onay var, ilk çekme yapılmadı; ilk çekme sürerken de (sunucu çekme yanıtını hazırlarken) kayıt yok.
        s.onayVer();
        QVERIFY(!s.ormanHazir());
        s.ormanGunleriniKaydet();
        QCOMPARE(ormanSayisi(), 0);
        bool cekerken = false;
        esitleme.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.cekIcinde = [&] {
                cekerken = true;
                QVERIFY(!s.ormanHazir());
                s.ormanGunleriniKaydet();
            };
        });
        QCOMPARE(hazir.size(), 0);
        s.esitle(u"ilk"_s);
        QVERIFY(cekerken);
        esitleme.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });
        QVERIFY(!esitleme.kayit(NS::ORMAN_GUNU, u"2026-12-05"_s));   // çekerken yazılmadı: push'ta orman günü yok
        QCOMPARE(ormanSayisi(), 0);
        QVERIFY(depo.durum(esitleme_durum::ILK_CEKME));

        // Hazır: bugün true, 3 ve 4 Aralık false, bugünün özeti.
        QVERIFY(s.ormanHazir());
        QCOMPARE(hazir.size(), 1);
        QCOMPARE(hazir.last().at(0).toBool(), true);
        s.ormanGunleriniKaydet();
        const QHash<QDate, bool> g = ormanGunleriOku(depo);
        QCOMPARE(g, (QHash<QDate, bool>{{t("2026-12-03"), false}, {t("2026-12-04"), false}, {t("2026-12-05"), true}}));
        const auto ozet = depo.kayit(NS::PLAN_GUNU_OZETI, u"2026-12-05"_s);
        QVERIFY(ozet && ozet->doc);
        QCOMPARE(ozet->doc->value(u"complete"_s), QJsonValue(true));
        QCOMPARE(ozet->doc->value(u"growth"_s).toDouble(), 1.0);
        QCOMPARE(depo.gidenSayisi(), 4);   // 3 orman_gunu + özet (kitap ilk döngüde gitti)

        // Değişmeyen gün: hiçbir şey yeniden yazılmaz (HLC'ler aynı).
        QList<Kayit> once = depo.kayitlar(NS::ORMAN_GUNU) + depo.kayitlar(NS::PLAN_GUNU_OZETI);
        s.ormanGunleriniKaydet();
        QList<Kayit> sonra = depo.kayitlar(NS::ORMAN_GUNU) + depo.kayitlar(NS::PLAN_GUNU_OZETI);
        QCOMPARE(sonra.size(), once.size());
        for (qsizetype i = 0; i < once.size(); ++i)
            QCOMPARE(sonra.at(i).hlc, once.at(i).hlc);
        s.esitle(u"gonder"_s);
        QVERIFY(esitleme.kayit(NS::ORMAN_GUNU, u"2026-12-05"_s));

        // Çıkış: hazır değil; yeniden bağlanıp onaylayınca ilk çekme bitene dek hazır değil.
        s.kimlikSil();
        QVERIFY(!s.ormanHazir());
        QCOMPARE(hazir.last().at(0).toBool(), false);
        QVERIFY(!depo.durum(esitleme_durum::ILK_CEKME));
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"masaustu"_s, u"u1"_s);
        s.onayVer();
        QVERIFY(!s.ormanHazir());
        s.esitle(u"yeniden"_s);
        QVERIFY(s.ormanHazir());
    }
};

QTEST_MAIN(TstOrmanGunleri)
#include "tst_orman_gunleri.moc"
