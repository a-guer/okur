// Takip T3 uçtan uca kabul: MASAÜSTÜ tarafı. Yalnız e2e/…/UctanUcaKabulTest.kt sürer: o gerçek sunucuyu
// (python3 server/forest_server.py, 127.0.0.1, rastgele kapı, geçici dizin) kaldırır, Takip tarafını Orman Takip'in
// GÜNCEL Kotlin kodu (viewer AdminApi) ile yürütür ve bu sınamayı iki kez `ctest -R ^takip_uctan_uca$` ile, aşamayı ve
// sunucuyu ortam değişkenleriyle vererek koşar. Ortam yoksa (olağan denetle.sh koşusu) QSKIP.
//
// Masaüstü gerçek koduyla, uygulamanın veri iş parçacığındaki VeriServisi'yle (GUI ve zamanlayıcılar yok) yürür;
// sahte sunucu yok: kayıt, eşitleme onayı, eşitleme, plan alma, Takip raporu ve canlı durum gerçek HTTP ile o sunucuya.
//   baglan: Bağlan ekranı → VeriServisi::kayitOl (Takip'in gösterdiği kod) → onayVer → esitle("ilk"): orman hazır.
//           Sonuç: hesap, sunucudaki cihaz kimliği, cihaz adı, ekrandaki parmak izi (yönetici Takip'te karşılaştırır).
//   oku:    uygulama yeniden açılır (hesapYukle; sırlar dosyadan) → esitle → Plan ekranı açılır (planlariYenile(true)):
//           Takip'in atadığı plan gelir → okuyucu bugünkü hedefin ötesine okur (konumYaz, okuyucunun v2 konumu) ve
//           oturum kaydı düşer (oturumYaz) → OrmanRaporcu (sanal saat): açılış ve planlar_degisti istekleri →
//           ormanRaporla (gün kaydı + tam rapor + canlı okuma) → 2 dk sonra canlı tik: yalnız durum.
//   planal: uygulama yeniden açılır → esitle → Plan ekranı (planlariYenile(true)): Takip'in bu cihaz için (yeniden)
//           mühürlediği planlar gelir. Plan önceden kurulmuş hesaba sonradan eklenen masaüstü (ayrı dizin = ayrı
//           bilgisayar) ve yeniden mühürlemeden sonra ilk masaüstünün yeni sürümü almasını sınar.
// oku ve planal sonucunda ekrandaki hesap da var (Takip'in imzalı profili plan yenilemesinde uygulanır: ad, kullanıcı adı).
// Her aşama sonucunu <dizin>/sonuc-<aşama>.json'a yazar (yalnız başarıyla biterse; QSKIP'te dosya yok, JUnit bunu
// "koşmadı" sayar). Token, özel anahtar, kod hiçbir dosyaya bu sınamadan yazılmaz (sırlar DosyaSirDeposu'nda, geçici
// dizinde; JUnit sonunda siler).
//
// Ortam: KELAM_UCTAN_UCA_ASAMA (baglan|oku|planal), KELAM_UCTAN_UCA_DIZIN, KELAM_UCTAN_UCA_SUNUCU (http://127.0.0.1:<kapı>/),
// KELAM_UCTAN_UCA_YONETICI (yönetici açık anahtarı, base64 nokta: bağlantı dosyasının yoneticiAnahtari'yla aynı biçim),
// KELAM_UCTAN_UCA_SAAT (ms; masaüstünün plan/rapor saati, sınama boyunca sabit), baglan'da KELAM_UCTAN_UCA_KOD.

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OrmanRaporcu.h"
#include "arayuz/VeriServisi.h"
#include "cekirdek/Surum.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/orman/OrmanRaporu.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanHesabi.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
constexpr qint64 DAKIKA = 60'000;

QString ortam(const char* ad) { return qEnvironmentVariable(ad); }

bool sonucYaz(const QString& dizin, const QString& asama, const QJsonObject& sonuc)
{
    QSaveFile f(QDir(dizin).filePath(u"sonuc-"_s + asama + u".json"_s));
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(sonuc).toJson(QJsonDocument::Compact)) > 0
           && f.commit();
}

// Uygulamanın veri servisi: sırlar dizindeki dosyada (anahtar zinciri yok), saat sabit (KELAM_UCTAN_UCA_SAAT + kayma).
struct Masaustu {
    explicit Masaustu(const QString& dizin, qint64 saat) : saat_(saat)
    {
        const QString sirYolu = QDir(dizin).filePath(u"sirlar.json"_s);
        s.saatAyarla([this] { return saat_; });
        s.sirDeposuFabrikasiAyarla([sirYolu](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(sirYolu);
        });
        s.baslat(QDir(dizin).filePath(u"veri"_s));
    }
    qint64 saat_;
    VeriServisi s;
};

// Ekrandaki hesap (son hesapDegisti: açılıştaki hesapYukle ya da plan yenilemesinin uyguladığı Takip profili) ve
// Takip'in imzalı profilinden gelen kullanıcı adı.
QJsonObject hesapAlanlari(const QSignalSpy& hesap, const Depo& depo)
{
    const auto bilgi = hesap.last().first().value<HesapBilgisi>();
    return {{u"hesapAdi"_s, bilgi.ad},
            {u"hesapSatiri"_s, bilgi.hesapSatiri()},
            {u"kullaniciAdi"_s, depo.durum(HesapDeposu::KULLANICI_ADI).value_or(QString())}};
}

QJsonObject birlestir(QJsonObject a, const QJsonObject& b)
{
    for (auto it = b.begin(); it != b.end(); ++it)
        a.insert(it.key(), it.value());
    return a;
}

} // namespace

class TstTakipUctanUca : public QObject {
    Q_OBJECT

    QString asama_, dizin_;
    qint64 saat_ = 0;

private slots:
    void initTestCase()
    {
        asama_ = ortam("KELAM_UCTAN_UCA_ASAMA");
        dizin_ = ortam("KELAM_UCTAN_UCA_DIZIN");
        if (asama_.isEmpty() || dizin_.isEmpty())
            QSKIP("Yalnız e2e UctanUcaKabulTest (gerçek sunucu ve Takip) sürer.");
        const QString sunucu = ortam("KELAM_UCTAN_UCA_SUNUCU");
        QVERIFY2(QUrl(sunucu).host() == u"127.0.0.1"_s, "yalnız yerel sınama sunucusu");
        // Uygulamanın kendi yolları: kayıt/eşitleme/Takip sunucusu KELAM_SUNUCU, yönetici anahtarı
        // KELAM_YONETICI_ANAHTARI (bağlantı dosyası yerine; muhur::yoneticiNoktasi).
        qputenv("KELAM_SUNUCU", sunucu.toUtf8());
        qputenv("KELAM_YONETICI_ANAHTARI", ortam("KELAM_UCTAN_UCA_YONETICI").toUtf8());
        bool tamam = false;
        saat_ = ortam("KELAM_UCTAN_UCA_SAAT").toLongLong(&tamam);
        QVERIFY(tamam && saat_ > 0);
        QVERIFY(VeriServisi::baglantiVar());
    }

    void baglan()
    {
        if (asama_ != u"baglan"_s)
            QSKIP("başka aşama");
        Masaustu m(dizin_, saat_);
        QVERIFY(m.s.depo());
        QSignalSpy bitti(&m.s, &VeriServisi::kayitBitti);
        // Bağlan ekranı: yazılan kod temizlenir (BaglanDenetleyici), veri paylaşım onayı zamanıyla.
        const QString kod = kayitKodunuTemizle(ortam("KELAM_UCTAN_UCA_KOD"));
        QCOMPARE(kod.size(), 8);
        m.s.kayitOl(varsayilanSunucu(), kod, saat_, 1);
        QCOMPARE(bitti.size(), 1);
        const auto sonuc = bitti.first().first().value<KayitSonucu>();
        QVERIFY2(sonuc.tur == KayitSonucu::Tur::Tamam, qPrintable(sonuc.kod + u" "_s + sonuc.ileti));
        QVERIFY(sonuc.hesap.bagli);
        // Eşitleme onayı (Hesap ekranı) ve ilk tam çekme: orman hazır (gün kaydı ve rapor ancak böyle).
        m.s.onayVer();
        m.s.esitle(u"ilk"_s);
        QVERIFY(m.s.ormanHazir());
        // Takip henüz onaylamadı: plan listesi yok, hiçbir plan yok.
        QVERIFY(PlanAlici::planlar(*m.s.depo()).isEmpty());
        QVERIFY(sonucYaz(dizin_, asama_,
                         QJsonObject{{u"kullanici"_s, sonuc.hesap.kullanici},
                                     {u"cihaz"_s, sonuc.hesap.sunucuCihaz},
                                     {u"cihazAdi"_s, sonuc.hesap.cihazAdi},
                                     {u"hesapAdi"_s, sonuc.hesap.ad},
                                     {u"parmakIzi"_s, sonuc.hesap.parmakIzi},
                                     {u"hesapSatiri"_s, sonuc.hesap.hesapSatiri()}}));
    }

    void oku()
    {
        if (asama_ != u"oku"_s)
            QSKIP("başka aşama");
        // Uygulama yeniden açıldı; Plan ekranı bir dakika sonra açılıyor (son plan denemesinden 10 sn'den çok sonra).
        Masaustu m(dizin_, saat_ + DAKIKA);
        QVERIFY(m.s.depo());
        QSignalSpy hesap(&m.s, &VeriServisi::hesapDegisti);
        m.s.hesapYukle(2);
        QCOMPARE(hesap.size(), 1);
        const auto bilgi = hesap.first().first().value<HesapBilgisi>();
        QVERIFY(bilgi.bagli);
        m.s.esitle(u"acilis"_s);
        QVERIFY(m.s.ormanHazir());
        QSignalSpy degisti(&m.s, &VeriServisi::planlarDegisti);
        m.s.planlariYenile(true);
        QCOMPARE(degisti.size(), 1);   // Takip'in imzalı listesi ve imzalı planı alındı, doğrulandı, saklandı
        const QList<OkumaPlani> planlar = PlanAlici::planlar(*m.s.depo());
        QCOMPARE(planlar.size(), 1);
        const OkumaPlani& p = planlar.first();
        QCOMPARE(p.kitap, SOZLER);

        // Okuma: bugünün hedefi (okuma günü 19:00 devriyle) bir ekran ötesine; 24 dakikalık oturum.
        const QDate gun = okumaGunu(QDateTime::fromMSecsSinceEpoch(m.saat_));
        const std::optional<PlanGunu> hedef = bugununGunu(p.gunler, gun);
        QVERIFY(hedef && hedef->tarih == gun);
        // Konum masaüstü okuyucusunun yazdığı biçimde (locator v2; OkuyucuDenetleyici::konumJson): kitabın gerçek bölüm
        // metninden, sayfanın başındaki ham ofsetle (T3 denetimi m1: eski Android lumi_reader_position biçimi değil).
        const auto kulliyat = ortakKulliyat();
        QVERIFY(kulliyat && kulliyat->kitap(SOZLER));
        const Bolum bolum = kulliyat->bolum(*kulliyat->kitap(SOZLER), hedef->bolum);
        const int ham = hedef->hedefOfset() + 50;
        QVERIFY(ham < int(bolum.metin.size()));
        const QString konum = konum::olustur(bolum, ham, konum::sayfaSirasi(bolum, ham), int(bolum.sayfalar.size()));
        QVERIFY(QJsonDocument::fromJson(konum.toUtf8()).object().contains(u"exact"_s));
        m.s.konumYaz(SOZLER, konum, 0.05);
        const qint64 bas = m.saat_ - 25 * DAKIKA, son = m.saat_ - DAKIKA;
        m.s.oturumYaz(SOZLER, bas, son, hedef->bolum, hedef->bolum);

        // Rapor zamanlaması üretimdeki OrmanRaporcu'dan (sanal saatle; T3 denetimi m2): main.cpp'deki gibi raporla →
        // ormanRaporla, canlı okuma kaynağı okuyucunun açık kitabı. Ayarlar (not ve canlı paylaşım açık, hesap onayı
        // güncel) başlamadan önce; orman hazır; açılış isteği, sonra Takip'in atadığı plan alındı (planlarDegisti).
        // Neden, paylaşım bayrakları, onay kapısı ve yalnız durum kararı üretim kodundan gelir.
        qint64 raporSaati = m.saat_;
        qint64 etkin = 24 * DAKIKA;
        OrmanRaporcu raporcu([&raporSaati] { return raporSaati; });
        QList<RaporIstegi> istekler;
        connect(&raporcu, &OrmanRaporcu::raporla, &m.s, [&](const RaporIstegi& i) {
            istekler << i;
            m.s.ormanRaporla(i);
        });
        raporcu.canliKaynakAyarla([&] { return std::optional<CanliOkuma>(CanliOkuma{SOZLER, u"Sözler"_s, bas, etkin}); });
        raporcu.paylasimAyarla(true, true);
        raporcu.onayAyarla(true);
        raporcu.hazirAyarla(m.s.ormanHazir());
        raporcu.baslat();
        raporcu.planlarDegisti();
        QCOMPARE(istekler.size(), 2);
        QCOMPARE(istekler.at(0).neden, rapor_neden::ACILIS);
        QCOMPARE(istekler.at(1).neden, rapor_neden::PLANLAR_DEGISTI);
        for (const RaporIstegi& i : std::as_const(istekler)) {
            QVERIFY(i.notPaylasimi && i.canliPaylasim && !i.yalnizDurum);
            QVERIFY(i.canli);
        }
        // Gün kaydı: bugünün ağacı yeşerdi, planın dünkü (okunmamış) günü kurudu; tam rapor sunucuya ulaştı.
        const std::optional<Kayit> bugun = m.s.depo()->kayit(orman_ns::ORMAN_GUNU, gun.toString(Qt::ISODate));
        QVERIFY(bugun && ormanGunuTamam(bugun->doc));
        const std::optional<Kayit> dun = m.s.depo()->kayit(orman_ns::ORMAN_GUNU, gun.addDays(-1).toString(Qt::ISODate));
        QVERIFY(dun && !ormanGunuTamam(dun->doc));
        QCOMPARE(m.s.depo()->durum(rapor_durum::SON_TAM), std::optional<QString>(QString::number(m.saat_)));

        // Kitap açık kalmaya devam: 2 dakikalık canlı durum tiki (yalnız POST v1/status), raporcunun kararıyla.
        raporSaati += OrmanRaporcu::CANLI_ARALIK_MS;
        etkin = 25 * DAKIKA;
        raporcu.denetle();
        QCOMPARE(istekler.size(), 3);
        QCOMPARE(istekler.last().neden, rapor_neden::OKUMA_DURUMU);
        QVERIFY(istekler.last().yalnizDurum && istekler.last().canli);
        raporcu.durdur();

        QVERIFY(sonucYaz(dizin_, asama_,
                         birlestir(QJsonObject{{u"planId"_s, p.planId},
                                               {u"surum"_s, p.surum},
                                               {u"kitap"_s, p.kitap},
                                               {u"baslik"_s, p.baslik},
                                               {u"gunSayisi"_s, int(p.gunler.size())},
                                               {u"okumaGunu"_s, gun.toString(Qt::ISODate)},
                                               {u"hedefBolum"_s, hedef->bolum},
                                               {u"hedefOfset"_s, hedef->hedefOfset()},
                                               {u"surumAdi"_s, surum()},
                                               {u"oturumBas"_s, bas},
                                               {u"oturumSon"_s, son}},
                                   hesapAlanlari(hesap, *m.s.depo()))));
    }

    void planal()
    {
        if (asama_ != u"planal"_s)
            QSKIP("başka aşama");
        // Uygulama yeniden açıldı; Plan ekranı bir dakika sonra (son plan denemesinden 10 sn'den çok sonra).
        Masaustu m(dizin_, saat_ + DAKIKA);
        QVERIFY(m.s.depo());
        QSignalSpy hesap(&m.s, &VeriServisi::hesapDegisti);
        m.s.hesapYukle(2);
        QCOMPARE(hesap.size(), 1);
        QVERIFY(hesap.first().first().value<HesapBilgisi>().bagli);
        m.s.esitle(u"acilis"_s);
        QVERIFY(m.s.ormanHazir());
        QSignalSpy degisti(&m.s, &VeriServisi::planlarDegisti);
        m.s.planlariYenile(true);
        QCOMPARE(degisti.size(), 1);   // imzalı liste ve bu cihaza mühürlü plan alındı, doğrulandı, saklandı
        const QList<OkumaPlani> planlar = PlanAlici::planlar(*m.s.depo());
        QCOMPARE(planlar.size(), 1);
        const OkumaPlani& p = planlar.first();
        // Plan bu bilgisayarda gerçekten kullanılabilir: bugünün hedefi var (kitabın gerçek bölüm uzunluklarıyla).
        const QDate gun = okumaGunu(QDateTime::fromMSecsSinceEpoch(m.saat_));
        const std::optional<PlanGunu> hedef = bugununGunu(p.gunler, gun);
        QVERIFY(hedef && hedef->tarih == gun);
        QVERIFY(sonucYaz(dizin_, asama_,
                         birlestir(QJsonObject{{u"planId"_s, p.planId},
                                               {u"surum"_s, p.surum},
                                               {u"kitap"_s, p.kitap},
                                               {u"baslik"_s, p.baslik},
                                               {u"gunSayisi"_s, int(p.gunler.size())},
                                               {u"okumaGunu"_s, gun.toString(Qt::ISODate)},
                                               {u"hedefBolum"_s, hedef->bolum},
                                               {u"hedefOfset"_s, hedef->hedefOfset()}},
                                   hesapAlanlari(hesap, *m.s.depo()))));
    }
};

QTEST_GUILESS_MAIN(TstTakipUctanUca)
#include "tst_takip_uctan_uca.moc"
