// Okuma araçları Task 11: Plan ekranının QML'siz bağlaması. PlanDenetleyici gerçek VeriVekili (geçici dizin; plan
// `durum`'a doğrudan yazılır) ve gerçek külliyatla; ekranın okuduğu QML özellikleri (baslik, hedef, hafta, kitaplar)
// veri değişince yeniden hesaplanır; plan dışı kitabın değişikliği hesap tetiklemez.

#include <QtTest>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/PlanDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanHesabi.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
const QString MEKTUBAT = u"herkul:risale:mektubat"_s;

bool bekle(const std::function<bool()>& kosul, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (kosul())
            return true;
        QTest::qWait(5);
    }
    return false;
}

} // namespace

class TstPlanEkrani : public QObject {
    Q_OBJECT

private slots:
    void veri_degisince_yeniden_hesaplar()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        VeriVekili* veri = VeriVekili::ornek();
        const auto kulliyat = ortakKulliyat();
        const KitapBilgisi kitap = *kulliyat->kitap(SOZLER);
        const auto konum = [&](int bolum, int ofset) {
            const Bolum b = kulliyat->bolum(kitap, bolum);
            return konum::olustur(b, ofset, konum::sayfaSirasi(b, ofset), int(b.sayfalar.size()));
        };

        // Sözler: 3/4/5 Aralık hedefleri bölüm 1/2/3 başı; okur bölüm 1 başında (4 Aralık hedefinin gerisinde değil,
        // bugünkü hedefe sayfa var).
        QJsonArray gunler;
        for (int i = 0; i < 3; ++i) {
            const Bolum b = kulliyat->bolum(kitap, i + 1);
            gunler.append(QJsonObject{
                {u"gun"_s, i + 1},
                {u"tarih"_s, QDate(2026, 12, 3).addDays(i).toString(Qt::ISODate)},
                {u"hedef"_s, QJsonObject{{u"chapterIndex"_s, i + 1},
                                         {u"href"_s, konum::href(i + 1)},
                                         {u"locator"_s, QJsonObject{{u"version"_s, 2},
                                                                    {u"href"_s, konum::href(i + 1)},
                                                                    {u"textPosition"_s, 0},
                                                                    {u"textLength"_s, int(b.metin.size())},
                                                                    {u"exact"_s, u"x"_s}}}}}});
        }
        const QJsonObject dosya{{u"kitap_id"_s, SOZLER},
                                {u"kitap"_s, u"Sözler"_s},
                                {u"baslangic_tarihi"_s, u"2026-12-03"_s},
                                {u"gunler"_s, gunler}};
        {
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            const qint64 ms = QDateTime::currentMSecsSinceEpoch();
            Hlc hlc(u"0123456789abcdef0123456789abcdef"_s, [ms] { return ms; });
            KitapYazici(depo, hlc).konumYaz(SOZLER, konum(2, 0), 0.1, ms);
            depo.durumYaz(plan_durum::KITAP_ONEKI + SOZLER,
                          QString::fromUtf8(QJsonDocument(QJsonObject{
                              {u"planId"_s, u"p-sozler"_s},
                              {u"revision"_s, 1},
                              {u"json"_s, QString::fromUtf8(QJsonDocument(dosya).toJson(QJsonDocument::Compact))}})
                                                .toJson(QJsonDocument::Compact)));
        }
        veri->baslat(dizin.path());
        QVERIFY(bekle([&] { return veri->hazir() && !veri->planVerisi().planlar.isEmpty(); }));

        // 4 Aralık 19:30 → okuma günü 5 Aralık (hedef bölüm 3 başı); okur bölüm 2 başında.
        PlanDenetleyici d(veri, kulliyat, [] { return QDateTime(QDate(2026, 12, 4), QTime(19, 30)); });
        QSignalSpy kayit(veri, &VeriVekili::ormanKaydiIstendi);
        d.etkin(true);
        QVERIFY(bekle([&] { return d.hazir() && d.baslik().endsWith(u" sayfa daha"_s); }));
        QVERIFY(kayit.size() >= 1);   // masaüstü Orman Task 11: her hesap gün kaydını ister
        const qsizetype ilkKayit = kayit.size();
        QVERIFY(d.planVar());
        QCOMPARE(d.baslaKitabi(), SOZLER);
        QCOMPARE(d.hedef().value(u"halka"_s).toDouble(), 0.0);
        QCOMPARE(d.hafta().size(), 7);
        QCOMPARE(d.hafta().at(5).toMap().value(u"opaklik"_s).toDouble(), 0.55);
        QCOMPARE(d.kitaplar().size(), 1);
        QCOMPARE(d.kitaplar().at(0).toMap().value(u"ad"_s).toString(), u"Sözler"_s);
        const int ilkYuzde = d.kitaplar().at(0).toMap().value(u"yuzde"_s).toInt();

        // Plan dışı kitap: hesap yok.
        QTest::qWait(200);
        const quint64 once = toplamPlanHesabiSayaci();
        QSignalSpy degisti(&d, &PlanDenetleyici::degisti);
        veri->konumYaz(MEKTUBAT, QString(), 0.1);
        QTest::qWait(300);
        QCOMPARE(toplamPlanHesabiSayaci(), once);
        QCOMPARE(degisti.size(), 0);

        // Plan kitabı bugünkü hedefe (bölüm 3 başı) gelir: yeni başlık, dolu halka, bugünün çubuğu tam ve opak.
        veri->konumYaz(SOZLER, konum(3, 0), 0.3);
        QVERIFY2(bekle([&] { return d.baslik() == u"Bugünkü okuma tamam"_s; }), qPrintable(d.baslik()));
        QVERIFY(kayit.size() > ilkKayit);
        QVERIFY(toplamPlanHesabiSayaci() > once);
        QVERIFY(degisti.size() >= 1);
        QCOMPARE(d.hedef().value(u"halka"_s).toDouble(), 1.0);
        QCOMPARE(d.hafta().at(5).toMap().value(u"yukseklik"_s).toInt(), 96);
        QCOMPARE(d.hafta().at(5).toMap().value(u"opaklik"_s).toDouble(), 1.0);
        QVERIFY(d.kitaplar().at(0).toMap().value(u"yuzde"_s).toInt() > ilkYuzde);

        d.etkin(false);
        veri->durdur();
    }
};

QTEST_MAIN(TstPlanEkrani)
#include "tst_plan_ekrani.moc"
