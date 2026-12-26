// Okuma süreleri ve hata özetlerinin izni ve gönderimi (kayıt planı Görev 11); sunucu sahte. Gerçek sunucuyla bütün zincir:
// tst_kayit_sunucu. Pencere ve Ayarlar satırları: qml/tst_bilesenler.qml, qml/tst_ayarlar.qml.

#include <QtTest>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTemporaryDir>

#include <memory>

#include "arayuz/Ayarlar.h"
#include "arayuz/KayitPaylasimi.h"
#include "arayuz/OrmanRaporcu.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitGonderici.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/okuma/SureDeposu.h"
#include "yardimci/SahteHttpSunucusu.h"

using namespace kelam;
using kelam::sinama::SahteHttpSunucusu;
using namespace Qt::StringLiterals;

namespace {

const QString BEN = u"KK-0001"_s;
const QString BASKA = u"KK-0002"_s;
const QStringList YENI{u"sure1"_s, u"hata1"_s};
constexpr qint64 GUN = 24LL * 3600 * 1000;

QString oku(const QString& yol)
{
    QFile f(qEnvironmentVariable("KELAM_DEPO_KOKU") + u'/' + yol);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// Kotlin'deki `const val AD = "…" + "…"`.
QString kotlinDizesi(const QString& kaynak, const QString& ad)
{
    const auto m = QRegularExpression(u"const val "_s + ad + u" = ((?:\"[^\"\n]*\"[\\s+]*)+)"_s).match(kaynak);
    QString sonuc;
    static const QRegularExpression parca(u"\"([^\"]*)\""_s);
    for (auto it = parca.globalMatch(m.captured(1)); it.hasNext();)
        sonuc += it.next().captured(1);
    return sonuc;
}

// İstekleri sırayla yazar: "sureler <gün,gün>", "hatalar <sayı>", "sil sure1". kanca fırlatabilir ve izin değiştirebilir.
struct Sunucu {
    QMutex kilit;
    QStringList istekler;
    QJsonArray sonGunler, sonHatalar;
    int kurulan = 0;
    std::function<void(const QString& istek)> kanca;

    QStringList al()
    {
        const QMutexLocker k(&kilit);
        return std::exchange(istekler, {});
    }
    // Arkada süren gönderimin ilk isteğini bekler.
    QStringList bekle()
    {
        QStringList l;
        (void)QTest::qWaitFor([&] { return !(l = al()).isEmpty(); });
        return l;
    }
    void yaz(const QString& istek)
    {
        {
            const QMutexLocker k(&kilit);
            istekler << istek;
        }
        if (kanca)
            kanca(istek);
    }
};

struct Istemci : KayitSunucusu {
    explicit Istemci(Sunucu& s) : s_(s) {}
    void sureler(const QJsonArray& gunler) override
    {
        QStringList l;
        for (const QJsonValue& g : gunler)
            l << g[u"gun"_s].toString().mid(5);
        s_.sonGunler = gunler;
        s_.yaz(u"sureler "_s + l.join(u','));
    }
    void hatalar(const QJsonArray& hatalar) override
    {
        s_.sonHatalar = hatalar;
        s_.yaz(u"hatalar %1"_s.arg(hatalar.size()));
    }
    void sil(KayitTuru tur) override { s_.yaz(u"sil "_s + kayitYetenegi(tur)); }
    Sunucu& s_;
};

struct Ortam {
    QTemporaryDir gecici;
    const QString dizin = gecici.path() + u"/kayit"_s;
    qint64 tekduze = 1'000'000;
    qint64 duvar = QDateTime(QDate(2026, 12, 24), QTime(10, 0), QTimeZone(QTimeZone::UTC)).toMSecsSinceEpoch();
    std::shared_ptr<KayitIzinleri> izinler = std::make_shared<KayitIzinleri>();
    std::shared_ptr<SureDeposu> sureler = std::make_shared<SureDeposu>(
        dizin, [this] { return duvar; }, [] { return QTimeZone(QTimeZone::UTC); }, [this] { return tekduze; });
    HataGunlugu hatalar{dizin, u"0.3.2"_s, [this] { return duvar; }};
    Sunucu sunucu;
    int depoIstendi = 0;
    std::unique_ptr<KayitGonderici> gonderici = kur();

    Ortam() { hatalar.hesapAyarla(BEN); }

    std::unique_ptr<KayitGonderici> kur()
    {
        KayitGonderici::Baglantilar b;
        b.izinler = izinler;
        b.sureler = [this] {
            ++depoIstendi;
            return sureler;
        };
        b.hatalar = [this] { return &hatalar; };
        b.tekduze = [this] { return tekduze; };
        b.sunucu = [this](const KayitIsi&, AgIptali) {
            ++sunucu.kurulan;
            return std::make_unique<Istemci>(sunucu);
        };
        return std::make_unique<KayitGonderici>(b);
    }

    void oku(const QString& hesap = BEN, int sayfa = 7)
    {
        const QString gun = QDateTime::fromMSecsSinceEpoch(duvar, QTimeZone(QTimeZone::UTC)).date().toString(Qt::ISODate);
        sureler->ekle(hesap, SayfaSuresi{gun, {u"herkul:risale:sozler"_s, 0, sayfa}, 60'000});
    }
    void hata(HataKodu kod = HataKodu::Sozluk) { hatalar.yaz(kod, std::runtime_error("gizli")); }

    KayitIsi is(const QString& hesap = BEN) const
    {
        KayitIsi i;
        i.sunucu = QUrl(u"http://127.0.0.1:9/"_s);
        i.token = u"jeton"_s;
        i.hesap = hesap;
        i.yonetici = nokta();
        i.yetenek = YENI;
        return i;
    }
    // İşi verir, bitmesini bekler ve isteklerini döner.
    QStringList gonder(const KayitIsi& i)
    {
        gonderici->gonder(i);
        gonderici->durdur();
        gonderici = kur();   // yeni açılış gibi: durum dosyadan
        return sunucu.al();
    }
    QStringList gonder() { return gonder(is()); }

    static QByteArray nokta()
    {
        static const QByteArray n = OkuyucuAnahtari::uret().acikNokta;
        return n;
    }
};

} // namespace

class TstKayitPaylasimi : public QObject {
    Q_OBJECT

private slots:
    void metinler_telefonla_birebir()
    {
        const QString k = oku(u"app/src/main/java/com/huangder/lumibooks/ui/settings/KayitPaylasimi.kt"_s);
        if (k.isEmpty())
            QSKIP("Android kaynağı yok (açık depo)");
        namespace M = KayitOnayiMetinleri;
        const QList<std::pair<QString, QString>> hepsi{
            {u"BASLIK"_s, M::BASLIK}, {u"GIRIS"_s, M::GIRIS}, {u"SURE"_s, M::SURE}, {u"SURE_METNI"_s, M::SURE_METNI},
            {u"HATA"_s, M::HATA}, {u"HATA_METNI"_s, M::HATA_METNI}, {u"SONRA"_s, M::SONRA}, {u"TAMAM"_s, M::TAMAM},
            {u"KAPATINCA"_s, M::KAPATINCA}, {u"SIL"_s, M::SIL}, {u"SIL_ONAYI"_s, M::SIL_ONAYI},
            {u"VAZGEC"_s, M::VAZGEC}, {u"SILINECEK"_s, M::SILINECEK}};
        for (const auto& [ad, metin] : hepsi)
            QCOMPARE(metin, kotlinDizesi(k, ad));
        // Telefon soruyu türden kurar: "…gönderilen ${if (tur == KayitTuru.SURE) "süreler" else "hata özetleri"} silinsin mi?"
        QString soru = M::SURE_SIL_SORUSU;
        QVERIFY(k.contains(soru.replace(u"süreler"_s, uR"(${if (tur == KayitTuru.SURE) "süreler" else "hata özetleri"})"_s)));
        QCOMPARE(M::HATA_SIL_SORUSU, QString(M::SURE_SIL_SORUSU).replace(u"süreler"_s, u"hata özetleri"_s));
        QVERIFY(M::SURE_METNI.size() > 100);
        // Ana metnin yeni maddesi de aynıdır.
        const QString xml = oku(u"app/src/main/res/values/activation_strings.xml"_s);
        const QString madde = PaylasimOnayiMetinleri::OGELER.section(u'\n', -1);
        QVERIFY(madde.startsWith(u"• Ayrıca sorulur, yalnız sen açarsan"_s));
        QVERIFY(xml.contains(u"\\n"_s + madde + u"</string>"_s));
        // Bağlanmış okurların raporları yeni bir yanıt beklemez.
        QCOMPARE(HesapOnayiMetinleri::SURUM, 2);
        QCOMPARE(M::SURUM, 1);
    }

    // Seçim hesabındır, kapalı başlar; yalnız "Tamam" ya da Ayarlar'daki seçim yanıttır.
    void izin_hesabindir_ve_saklanir()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"a.ini"_s);
        {
            Ayarlar a(dosya);
            KayitIzinleri& i = *a.kayitIzinleri();
            QVERIFY(!i.sorulmali({}));
            QVERIFY(i.sorulmali(BEN));
            QCOMPARE(i.izin(BEN), KayitIzni{});
            i.yanitla(BEN, true, false);
            QVERIFY(!i.sorulmali(BEN));
            QVERIFY(i.acik(BEN, KayitTuru::Sure) && !i.acik(BEN, KayitTuru::Hata));
            QVERIFY(i.sorulmali(BASKA));
            QCOMPARE(i.izin(BASKA), KayitIzni{});
            i.paylas(BASKA, KayitTuru::Hata, false);   // Ayarlar'da dokundu: yanıttır
            QVERIFY(!i.sorulmali(BASKA));
            QCOMPARE(i.izin(BASKA).hata.kapatma, 0);
            i.paylas(BEN, KayitTuru::Sure, false);
            i.paylas(BEN, KayitTuru::Sure, true);
            QCOMPARE(i.izin(BEN).sure, (KayitAnahtari{true, 1}));
        }
        Ayarlar b(dosya);
        QCOMPARE(b.kayitIzinleri()->izin(BEN), (KayitIzni{1, 0, {true, 1}, {false, 0}}));
        QVERIFY(!b.kayitIzinleri()->sorulmali(BASKA));
    }

    void kapatmak_yanit_degil_en_cok_uc_kez()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"a.ini"_s);
        for (int acilis = 0; acilis < 3; ++acilis) {
            Ayarlar a(dosya);
            QVERIFY(a.kayitIzinleri()->sorulmali(BEN));
            a.kayitIzinleri()->kapatildi(BEN);
            QVERIFY(!a.kayitIzinleri()->sorulmali(BEN));   // bu açılışta bir daha değil
            QVERIFY(a.kayitIzinleri()->sorulmali(BASKA));
        }
        Ayarlar a(dosya);
        QVERIFY(!a.kayitIzinleri()->sorulmali(BEN));
        QCOMPARE(a.kayitIzinleri()->izin(BEN), (KayitIzni{0, 3, {}, {}}));
    }

    void ne_zaman_sorulur()
    {
        auto izinler = std::make_shared<KayitIzinleri>();
        KayitPaylasimi p(izinler);
        QSignalSpy izin(&p, &KayitPaylasimi::izinDegisti);
        QCOMPARE(p.soran(), QString());
        p.durumAyarla(BEN, {}, true);   // eski sunucu
        QCOMPARE(p.soran(), QString());
        QVERIFY(!p.sureGorunur() && !p.hataGorunur());
        p.durumAyarla(BEN, YENI, false);   // eşitleme kapalı: hiçbir kayıt gitmezdi
        QCOMPARE(p.soran(), QString());
        QVERIFY(p.sureGorunur() && p.hataGorunur());
        p.durumAyarla(BEN, {u"hata1"_s}, true);
        QCOMPARE(p.soran(), BEN);
        QVERIFY(!p.sureGorunur() && p.hataGorunur());
        p.kapatildi(BEN);
        QCOMPARE(p.soran(), QString());
        p.durumAyarla(BASKA, YENI, true);
        QCOMPARE(p.soran(), BASKA);
        p.yanitla(BASKA, false, false);
        QCOMPARE(izin.size(), 0);   // iki anahtar da kapalı kaldı: gidecek, silinecek bir şey yok
        QCOMPARE(p.soran(), QString());
        p.surePaylas(true);
        p.surePaylas(true);
        QCOMPARE(izin.size(), 1);
        QVERIFY(p.sureAcik());
        p.durumAyarla(BASKA, {}, true);   // sunucu eskiye döndü: açık anahtar kapatılabilsin
        QVERIFY(p.sureGorunur() && !p.hataGorunur());
        p.durumAyarla({}, {}, false);   // çıkış
        QVERIFY(!p.sureAcik());
        p.surePaylas(true);
        QCOMPARE(izin.size(), 1);
    }

    void sunucunun_aldiklari_baglantiyla_saklanir()
    {
        QTemporaryDir d;
        Depo depo(d.filePath(u"okur.db"_s));
        QVERIFY(depo.ac());
        HesapDeposu h(depo, nullptr);
        const QJsonObject yanit{{u"yetenek"_s, QJsonArray{u"sure1"_s, u"hata1"_s, 3}}};
        QVERIFY(!h.yetenekUygula(yanit));   // hesap yok
        depo.durumYaz(HesapDeposu::KULLANICI, BEN);
        QVERIFY(h.yetenekUygula(yanit));
        QVERIFY(!h.yetenekUygula(yanit));
        QCOMPARE(h.bilgi().yetenek, YENI);
        QVERIFY(h.yetenekUygula({{u"userId"_s, BEN}}));   // eski sunucuya dönüldü
        QCOMPARE(h.bilgi().yetenek, QStringList());
        QVERIFY(h.yetenekUygula(yanit));
        h.cikis();
        QCOMPARE(h.bilgi().yetenek, QStringList());
    }

    void kapaliyken_ve_eski_sunucuda_istek_yok()
    {
        Ortam o;
        o.oku();
        o.hata();
        QCOMPARE(o.gonder(), QStringList());
        QCOMPARE(o.depoIstendi, 0);
        o.izinler->yanitla(BEN, true, true);
        KayitIsi eski = o.is();
        eski.yetenek = {};
        o.sunucu.kurulan = 0;
        QCOMPARE(o.gonder(eski), QStringList());
        QCOMPARE(o.sunucu.kurulan, 0);
        eski.yetenek = {u"hata1"_s};
        QCOMPARE(o.gonder(eski), QStringList{u"hatalar 1"_s});
        KayitIsi sil = o.is();
        sil.yalnizSil = true;   // eşitleme kapalı: kayıt bekler
        QCOMPARE(o.gonder(sil), QStringList());
        QCOMPARE(o.gonder(), QStringList{u"sureler 12-24"_s});
        QCOMPARE(o.gonder(), QStringList());   // gidenler bir daha gitmez
    }

    void bir_hesabin_kaydi_baskasiyla_gitmez()
    {
        Ortam o;
        o.izinler->yanitla(BEN, true, true);
        o.izinler->yanitla(BASKA, true, true);
        o.oku();
        o.hata();
        o.hatalar.hesapAyarla(BASKA);
        QCOMPARE(o.gonder(o.is(BASKA)), QStringList());
        QCOMPARE(o.gonder(), (QStringList{u"sureler 12-24"_s, u"hatalar 1"_s}));
        // Kutu yalnız hesabın bağlamıyla açılır; hata satırında metin yok.
        QVERIFY(!o.sunucu.sonGunler.first()[u"kutu"_s].toString().isEmpty());
        QCOMPARE(o.sunucu.sonHatalar.first()[u"kod"_s].toString(), u"SOZLUK"_s);
        QVERIFY(!QJsonDocument(o.sunucu.sonHatalar).toJson().contains("gizli"));
    }

    void onar_gun_ve_bozuk_satir()
    {
        Ortam o;
        o.izinler->yanitla(BEN, true, false);
        const qint64 son = o.duvar;
        for (int g = 11; g >= 0; --g) {
            o.duvar = son - g * GUN;
            o.oku();
        }
        // Birinci isteğin tamamı ve içindeki tek bozuk gün 400: öbür günler gider, bozuğu cihazda bekler (telefon gibi).
        o.sunucu.kanca = [](const QString& i) {
            if (i.contains(u"12-15"_s))
                throw SunucuHatasi(400, u"bad_durations"_s, QString());
        };
        QStringList beklenen{u"sureler 12-13,12-14,12-15,12-16,12-17,12-18,12-19,12-20,12-21,12-22"_s};
        for (int g = 13; g <= 22; ++g)
            beklenen << u"sureler 12-%1"_s.arg(g);
        beklenen << u"sureler 12-23,12-24"_s;
        QCOMPARE(o.gonder(), beklenen);
        QCOMPARE(o.gonder(), QStringList{u"sureler 12-15"_s});
    }

    void sunucu_hatasinda_kayit_bekler()
    {
        Ortam o;
        o.izinler->yanitla(BEN, true, true);
        o.oku();
        o.hata();
        o.hata(HataKodu::Okuyucu);
        const QStringList ikisi{u"sureler 12-24"_s, u"hatalar 2"_s};
        o.sunucu.kanca = [](const QString&) { throw SunucuHatasi(500, u"internal"_s, QString()); };
        QCOMPARE(o.gonder(), ikisi);
        o.sunucu.kanca = [](const QString&) { throw AgHatasi("yarım yanıt"); };
        QCOMPARE(o.gonder(), ikisi);
        o.sunucu.kanca = {};
        QCOMPARE(o.gonder(), ikisi);
        QCOMPARE(o.gonder(), QStringList());
        // Sunucunun almadığı tek hata özeti öbürlerini tutmaz.
        o.duvar += HataGunlugu::SIKLIK_MS + 1;
        o.hata();
        o.hata(HataKodu::Okuyucu);
        o.sunucu.kanca = [&o](const QString& i) {
            if (i == u"hatalar 2"_s || o.sunucu.sonHatalar.first()[u"kod"_s].toString() == u"SOZLUK"_s)
                throw SunucuHatasi(400, u"bad_errors"_s, QString());
        };
        QCOMPARE(o.gonder(), (QStringList{u"hatalar 2"_s, u"hatalar 1"_s, u"hatalar 1"_s}));
        QCOMPARE(o.gonder(), QStringList());
    }

    void okurken_on_bes_dakikada_bir()
    {
        Ortam o;
        o.izinler->yanitla(BEN, true, false);
        KayitIsi okurken = o.is();
        okurken.okunuyor = true;
        const auto gonder = [&](const KayitIsi& i) {   // aynı açılış
            o.oku();
            o.gonderici->gonder(i);
            QStringList l;
            (void)QTest::qWaitFor([&] { return !(l = o.sunucu.al()).isEmpty(); }, 200);
            return int(l.size());
        };
        QCOMPARE(gonder(okurken), 1);
        o.tekduze += KayitGonderici::OKURKEN_ARALIK_MS - 1;
        QCOMPARE(gonder(okurken), 0);
        QCOMPARE(gonder(o.is()), 1);   // kitap kapandı ya da uygulama kapanıyor: hemen
        o.tekduze += KayitGonderici::OKURKEN_ARALIK_MS - 1;
        QCOMPARE(gonder(okurken), 0);
        o.tekduze += 1;
        QCOMPARE(gonder(okurken), 1);
    }

    void kapatinca_sunucudaki_kopya_silinir()
    {
        Ortam o;
        o.izinler->yanitla(BEN, true, true);
        o.izinler->paylas(BEN, KayitTuru::Sure, false);
        QCOMPARE(o.gonder(), QStringList{u"sil sure1"_s});   // bu bilgisayar göndermemişti; başka cihazınki de silinir
        QCOMPARE(o.gonder(), QStringList());
        o.izinler->paylas(BEN, KayitTuru::Sure, true);
        o.oku();
        o.hata();
        QCOMPARE(o.gonder().size(), 2);
        o.izinler->paylas(BEN, KayitTuru::Sure, false);
        KayitIsi sil = o.is();
        sil.yalnizSil = true;
        // Sunucuya ulaşılamıyor: istek bekler, program kapanıp açılsa da.
        o.sunucu.kanca = [](const QString&) { throw AgHatasi("ağ yok"); };
        QCOMPARE(o.gonder(sil), (QStringList{u"sil sure1"_s, u"sil sure1"_s}));
        // Bu arada yeniden açtı: önce eski kopya silinir, sonra yenisi gider.
        o.sunucu.kanca = {};
        o.izinler->paylas(BEN, KayitTuru::Sure, true);
        o.oku(BEN, 8);
        QCOMPARE(o.gonder(), (QStringList{u"sil sure1"_s, u"sureler 12-24"_s}));
        // Başka hesabın oturumunda silinmez; o hesap dönünce silinir.
        o.izinler->paylas(BEN, KayitTuru::Hata, false);
        QCOMPARE(o.gonder(o.is(BASKA)), QStringList());
        QCOMPARE(o.gonder(), QStringList{u"sil hata1"_s});
        QCOMPARE(o.gonder(), QStringList());
        // Hata özetlerini kapatmak cihazdaki dosyayı silmez.
        QVERIFY(QFile::exists(o.dizin + u"/hata.jsonl"_s));
    }

    void silinemeyen_kopya_bildirilir()
    {
        Ortam o;
        o.izinler->yanitla(BEN, true, false);
        o.oku();
        o.gonderici->gonder(o.is());
        QCOMPARE(o.sunucu.bekle().size(), 1);
        QVERIFY(!o.gonderici->silmeBekliyor());
        o.izinler->paylas(BEN, KayitTuru::Sure, false);
        o.sunucu.kanca = [](const QString&) { throw AgHatasi("ağ yok"); };
        o.gonderici->gonder(o.is());
        QTRY_VERIFY(o.gonderici->silmeBekliyor());
        o.gonderici->durdur();
        o.sunucu.kanca = {};
        o.gonderici = o.kur();
        o.sunucu.al();
        o.gonderici->gonder(o.is());
        QCOMPARE(o.sunucu.bekle(), QStringList{u"sil sure1"_s});
        QTRY_VERIFY(!o.gonderici->silmeBekliyor());
    }

    // Gönderim sürerken kapatıldı: sonraki istek yapılmaz, sunucuya giden son istek silmedir (yanıt kaybolmuş olsa da).
    void gonderirken_kapatmak()
    {
        for (const bool yanitKayip : {false, true}) {
            Ortam o;
            o.izinler->yanitla(BEN, true, false);
            const qint64 son = o.duvar;
            for (int g = 11; g >= 0; --g) {
                o.duvar = son - g * GUN;
                o.oku();
            }
            o.sunucu.kanca = [&](const QString& i) {
                if (i.startsWith(u"sureler"_s)) {
                    o.izinler->paylas(BEN, KayitTuru::Sure, false);
                    if (yanitKayip)
                        throw AgHatasi("yanıt kayboldu");
                }
            };
            const QStringList istekler = o.gonder();
            QCOMPARE(istekler.size(), 2);
            QCOMPARE(istekler.last(), u"sil sure1"_s);
        }
    }

    // Pencereyi iki anahtar kapalıyken yanıtlamak bir şey silmez. Kapalı anahtarın altındaki "Sunucudaki kayıtlarımı sil" siler:
    // anahtar kapalı kalır, pencerenin yanıtı sayılmaz, sunucuya ulaşana dek bekler.
    void elle_silme()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"a.ini"_s);
        {
            Ayarlar a(dosya);
            a.kayitIzinleri()->silmeIste(BEN, KayitTuru::Hata);
            QVERIFY(a.kayitIzinleri()->sorulmali(BEN));
        }
        Ortam o;
        o.izinler->yanitla(BEN, false, false);
        QCOMPARE(o.gonder(), QStringList());
        const Ayarlar a(dosya);   // istek program kapanınca da durur
        o.izinler = a.kayitIzinleri();
        o.izinler->yanitla(BEN, false, false);
        o.gonderici = o.kur();
        o.sunucu.kanca = [](const QString&) { throw AgHatasi("ağ yok"); };
        QCOMPARE(o.gonder(), (QStringList{u"sil hata1"_s, u"sil hata1"_s}));
        KayitIsi eski = o.is();
        eski.yetenek = {};
        QCOMPARE(o.gonder(eski), QStringList());
        o.sunucu.kanca = {};
        QCOMPARE(o.gonder(o.is(BASKA)), QStringList());
        QCOMPARE(o.gonder(), QStringList{u"sil hata1"_s});
        QCOMPARE(o.gonder(), QStringList());
        QVERIFY(!o.izinler->acik(BEN, KayitTuru::Hata));

        // Uygulamadaki nesne: silme hemen istenir, rapor istenmez. Bağlı hesap yokken etkisiz.
        KayitPaylasimi p(o.izinler);
        QSignalSpy silme(&p, &KayitPaylasimi::silmeIstendi), izin(&p, &KayitPaylasimi::izinDegisti);
        p.sureleriSil();
        QCOMPARE(silme.size(), 0);
        p.durumAyarla(BEN, YENI, false);
        p.sureleriSil();
        p.hatalariSil();
        QCOMPARE(silme.size(), 2);
        QCOMPARE(izin.size(), 0);
        QCOMPARE(o.gonder(), (QStringList{u"sil sure1"_s, u"sil hata1"_s}));
    }

    // Biten silme izinle aynı dosyadadır: veri klasörü temizlenip aynı hesaba dönülünce yinelenmez, okurun öbür cihazlarındaki
    // kayıtlar kendiliğinden gitmez.
    void biten_silme_izinle_saklanir()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"a.ini"_s);
        {
            Ortam o;
            const Ayarlar a(dosya);
            o.izinler = a.kayitIzinleri();
            o.gonderici = o.kur();
            o.izinler->paylas(BEN, KayitTuru::Sure, true);
            o.izinler->paylas(BEN, KayitTuru::Sure, false);
            o.izinler->paylas(BEN, KayitTuru::Sure, true);
            QCOMPARE(o.gonder(), QStringList{u"sil sure1"_s});
        }
        Ortam o;   // boş veri klasörü
        const Ayarlar a(dosya);
        o.izinler = a.kayitIzinleri();
        o.gonderici = o.kur();
        QCOMPARE(o.izinler->izin(BEN).sure, (KayitAnahtari{true, 1, 1}));
        o.oku();
        QCOMPARE(o.gonder(), QStringList{u"sureler 12-24"_s});
    }

    // Ayar dosyası yazılamazken (disk dolu gibi) kapatma hemen geçerlidir, kaydedilene dek yeniden denenir ve okura söylenir; açma
    // geçerli olmaz ve sonradan kendiliğinden açılmaz.
    void kaydedilemeyen_secim()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"a.ini"_s);
        const auto yazilabilir = [&](bool evet) {
            return QFile::setPermissions(dosya, evet ? QFile::ReadOwner | QFile::WriteOwner : QFile::Permissions(QFile::ReadOwner));
        };
        const auto diskte = [&](const QByteArray& satir) {   // QSettings süreç içinde yazılmamışı da gösterir
            QFile f(dosya);
            return f.open(QIODevice::ReadOnly) && f.readAll().split('\n').contains(satir);
        };
        Ayarlar a(dosya);
        Ortam o;
        o.izinler = a.kayitIzinleri();
        o.gonderici = o.kur();
        KayitPaylasimi p(o.izinler);
        QSignalSpy izin(&p, &KayitPaylasimi::izinDegisti);
        p.durumAyarla(BEN, YENI, true);
        p.surePaylas(true);
        QVERIFY(diskte("KK-0001\\sure=true"));
        QVERIFY(yazilabilir(false));
        if (QFile f(dosya); f.open(QIODevice::ReadWrite))
            QSKIP("Bu kullanıcı salt okunur dosyaya da yazıyor (root).");

        p.surePaylas(false);
        QVERIFY(!p.sureAcik() && p.sureKaydedilemedi() && !p.hataKaydedilemedi());
        QCOMPARE(izin.size(), 2);
        p.hataPaylas(true);
        QVERIFY(!p.hataAcik() && p.hataKaydedilemedi());
        QCOMPARE(izin.size(), 2);   // ölçüm ve gönderim başlamaz
        p.yanitla(BASKA, true, true);
        QCOMPARE(izin.size(), 2);
        QVERIFY(!o.izinler->acik(BASKA, KayitTuru::Sure) && o.izinler->kaydedilemedi(BASKA, KayitTuru::Sure));
        o.izinler->kaydetmeyiDene();
        QVERIFY(p.sureKaydedilemedi());
        QVERIFY(diskte("KK-0001\\sure=true"));

        // Silme onaylanınca seçim de yeniden yazılır; satır kendiliğinden kalkar.
        QVERIFY(yazilabilir(true));
        QSignalSpy degisti(&p, &KayitPaylasimi::degisti);
        QCOMPARE(o.gonder(), QStringList{u"sil sure1"_s});
        QTRY_VERIFY(!degisti.isEmpty());
        QVERIFY(!p.sureKaydedilemedi() && !p.hataKaydedilemedi());
        for (const char* satir : {"KK-0001\\sure=false", "KK-0001\\sureKapatma=1", "KK-0001\\sureSilinen=1", "KK-0001\\hata=false",
                                  "KK-0002\\sure=false"})
            QVERIFY2(diskte(satir), satir);
        QVERIFY(o.izinler->kaydedilemedi(BASKA, KayitTuru::Hata));
        o.izinler->kaydetmeyiDene();
        QVERIFY(!o.izinler->kaydedilemedi(BASKA, KayitTuru::Hata));
        p.hataPaylas(true);
        QVERIFY(p.hataAcik() && !p.hataKaydedilemedi());
        QVERIFY(diskte("KK-0001\\hata=true"));
    }

    // Dosyadaki bozuk satır yazamamak değildir.
    void bozuk_ayar_dosyasi_yazilir()
    {
        QTemporaryDir d;
        const QString dosya = d.filePath(u"a.ini"_s);
        Ayarlar a(dosya);
        QFile f(dosya);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("[kayit]\nbozuk satır\n") > 0);
        f.close();
        a.kayitIzinleri()->paylas(BEN, KayitTuru::Sure, true);
        QVERIFY(a.kayitIzinleri()->acik(BEN, KayitTuru::Sure) && !a.kayitIzinleri()->kaydedilemedi(BEN, KayitTuru::Sure));
    }

    void silme_butun_cihazlari_ister()
    {
        SahteHttpSunucusu http([](const SahteHttpSunucusu::Istek&) { return SahteHttpSunucusu::Yanit{}; });
        HttpKayitSunucusu s(http.adres(), u"jeton"_s);
        s.sil(KayitTuru::Sure);
        s.sil(KayitTuru::Hata);
        const auto l = http.istekler();
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0].yontem + ' ' + l[0].yol, "DELETE /v1/sureler?hepsi=1"_ba);
        QCOMPARE(l[1].yontem + ' ' + l[1].yol, "DELETE /v1/hatalar?hepsi=1"_ba);
    }

    // Yavaş sunucu kimseyi bekletmez; kapanışın süresi dolunca kalan iş yapılmaz.
    void yavas_sunucu_ve_kapanis()
    {
        QSemaphore birak;
        Ortam o;
        const auto takilma = qScopeGuard([&] { birak.release(10); });   // sınama düşerse gönderen iş parçacığı beklemesin
        o.izinler->yanitla(BEN, true, false);
        o.oku();
        o.sunucu.kanca = [&](const QString&) { birak.acquire(); };
        QElapsedTimer t;
        t.start();
        o.gonderici->gonder(o.is());
        o.gonderici->gonder(o.is());
        QVERIFY(t.elapsed() < 100);
        QCOMPARE(o.sunucu.bekle().size(), 1);
        o.oku(BEN, 8);
        o.gonderici->kapanisBasladi(0);
        birak.release();
        o.gonderici->durdur();
        QCOMPARE(o.sunucu.al(), QStringList());
        o.gonderici->gonder(o.is());   // durduktan sonra iş alınmaz
        QCOMPARE(o.sunucu.al(), QStringList());
    }

    void raporcu_okunuyor_der()
    {
        qint64 saat = QDateTime(QDate(2026, 12, 24), QTime(10, 0)).toMSecsSinceEpoch();
        OrmanRaporcu r([&] { return saat; });
        QList<std::pair<QString, bool>> l;
        connect(&r, &OrmanRaporcu::raporla, this, [&](const RaporIstegi& i) { l.append({i.neden, i.okunuyor}); });
        r.hazirAyarla(true);
        r.onayAyarla(true);
        r.baslat();
        r.kitapAcildi();
        saat += OrmanRaporcu::ARALIK_MS;
        r.denetle();
        r.kitapKapandi();
        r.kitapAcildi();
        r.kapanis();
        QCOMPARE(l, (QList<std::pair<QString, bool>>{{u"acilis"_s, false}, {u"kitap_acildi"_s, true}, {u"zamanlayici"_s, true},
                                                     {u"kitap_kapandi"_s, false}, {u"kitap_acildi"_s, true}, {u"kapanis"_s, false}}));
    }
};

QTEST_MAIN(TstKayitPaylasimi)
#include "tst_kayit_paylasimi.moc"
