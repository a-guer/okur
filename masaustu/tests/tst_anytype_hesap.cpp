// Anytype kurulumu kurulduğu Okur hesabına bağlıdır (hesap_bagi): aynı bilgisayarda Okur hesabı değişince önceki hesabın
// Anytype'ına ne yazılır ne ondan çekilir; ifadesi, eşlemesi ve kuyruğu saklanır, o hesap dönünce sürer. Motorlu bölüm
// KELAM_ANYTYPE_MOTORU yoksa QSKIP (LocalOnly).

#include "arayuz/AnytypeServisi.h"
#include "arayuz/AnytypeVekili.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/GrpcWeb.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/HesapBagi.h"
#include "cekirdek/anytype/KelimeDurumlari.h"
#include "cekirdek/anytype/OzelCss.h"
#include "cekirdek/anytype/Protobuf.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "yardimci/SahteAnytype.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/Varlik.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <csignal>
#include <memory>

using namespace Qt::StringLiterals;
using namespace kelam;
namespace hb = kelam::anytype::hesap_bagi;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
const QString BU_CIHAZ = u"buCihaz"_s;
const QString HESAP_A = u"kullanici-a"_s;
const QString HESAP_B = u"kullanici-b"_s;
const QString NOT_A = u"11111111-1111-4111-8111-111111111111"_s;
const QString VURGU_A = u"22222222-2222-4222-8222-222222222222"_s;
const QString NOT_B = u"33333333-3333-4333-8333-333333333333"_s;
const QString IFADE_A = u"sinama ifadesi a"_s;
const QString IFADE_B = u"sinama ifadesi b"_s;

QString motorEnv() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }
qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }

struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;

    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        is.setObjectName(u"kelam-anytype-test"_s);
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
    }
    void baslat() { QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection); }
    ~Calisan() { durdur(); }
    void durdur()
    {
        if (!servis) return;
        AnytypeServisi* s = servis.release();
        s->kapanisIste();
        QObject::connect(&is, &QThread::finished, s, &QObject::deleteLater);
        QObject::connect(s, &AnytypeServisi::kapatildi, &is, &QThread::quit, Qt::DirectConnection);
        QMetaObject::invokeMethod(s, &AnytypeServisi::kapat, Qt::QueuedConnection);
        is.wait();
    }
    template <typename F> void yurut(F&& f)
    {
        QMetaObject::invokeMethod(servis.get(), std::forward<F>(f), Qt::BlockingQueuedConnection);
    }
    void haberVer() { QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::kayitlarDegisti, Qt::QueuedConnection); }
    void isEkle(const QString& tur, const QString& anahtar, const QJsonObject& veri = {})
    {
        AnytypeServisi* s = servis.get();
        QMetaObject::invokeMethod(s, [s, is = AnytypeIsi{tur, anahtar, veri}] { s->isEkle(is); }, Qt::QueuedConnection);
    }
    int kuyruk()
    {
        int n = -1;
        yurut([&] { n = servis->kuyrukBoyu(); });
        return n;
    }
    AnytypeDurumu durum()
    {
        AnytypeDurumu d = AnytypeDurumu::Hata;
        yurut([&] { d = servis->durum(); });
        return d;
    }
};

// Koşan işler ("tür:anahtar").
struct Sayac {
    mutable QMutex kilit;
    QStringList isler;
    static std::shared_ptr<Sayac> kur(Calisan& c)
    {
        auto s = std::make_shared<Sayac>();
        for (const QString& tur : {KITAP_SAYFASI_ISI, KITAP_CEK_ISI, NOT_YAZ_ISI, KELIME_SAYFASI_ISI, KELIME_CEK_ISI})
            c.servis->isleyiciEkle(tur, [s](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
                QMutexLocker l(&s->kilit);
                s->isler << is.tur + u':' + is.anahtar;
                return true;
            });
        return s;
    }
    QStringList al() const
    {
        QMutexLocker l(&kilit);
        return isler;
    }
    void temizle()
    {
        QMutexLocker l(&kilit);
        isler.clear();
    }
};

// Kalıcı, anahtar zinciri gibi davranan dosyalı depo.
class DosyaliZincir : public DosyaSirDeposu {
public:
    using DosyaSirDeposu::DosyaSirDeposu;
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
};

// İki veri dizininin ortak anahtar zinciri; bir ad için okuma bozulabilir.
struct Zincir {
    QMutex kilit;
    QHash<QString, QByteArray> d;
    QHash<QString, SirHatasi> bozuk;
    int okuma = 0;
    QString deger(const QString& ad) { QMutexLocker l(&kilit); return QString::fromUtf8(d.value(ad)); }
    void koy(const QString& ad, const QString& v) { QMutexLocker l(&kilit); d.insert(ad, v.toUtf8()); }
    SirHatasi silHatasi = SirHatasi::Yok;
    SirHatasi yazHatasi = SirHatasi::Yok;   // Yok değilse hiçbir şey yazılamaz (sirDeposuSec'in yoklaması da)
    int yazim = 0;
    void yazHatasiAyarla(SirHatasi h) { QMutexLocker l(&kilit); yazHatasi = h; }
    int yazimSayisi() { QMutexLocker l(&kilit); return yazim; }
    void boz(const QString& ad, SirHatasi h) { QMutexLocker l(&kilit); bozuk.insert(ad, h); }
    void onar() { QMutexLocker l(&kilit); bozuk.clear(); }
    int okumaSayisi() { QMutexLocker l(&kilit); return okuma; }
};
class ZincirDeposu : public SirDeposu {
public:
    explicit ZincirDeposu(std::shared_ptr<Zincir> z) : z_(std::move(z)) {}
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
    SirHatasi sonHata() const override { return son_; }
    bool yaz(const QString& ad, const QByteArray& v) override
    {
        {
            QMutexLocker l(&z_->kilit);
            ++z_->yazim;
            son_ = z_->yazHatasi;
        }
        if (son_ != SirHatasi::Yok)
            return false;
        z_->koy(ad, QString::fromUtf8(v));
        return true;
    }
    std::optional<QByteArray> oku(const QString& ad) override
    {
        QMutexLocker l(&z_->kilit);
        ++z_->okuma;
        son_ = z_->bozuk.value(ad, SirHatasi::Yok);
        return son_ == SirHatasi::Yok && z_->d.contains(ad) ? std::optional(z_->d.value(ad)) : std::nullopt;
    }
    bool sil(const QString& ad) override
    {
        QMutexLocker l(&z_->kilit);
        son_ = z_->silHatasi;
        return son_ == SirHatasi::Yok && (z_->d.remove(ad), true);
    }

private:
    std::shared_ptr<Zincir> z_;
    SirHatasi son_ = SirHatasi::Yok;
};
AnytypeServisi::Ayar zincirle(AnytypeServisi::Ayar a, const std::shared_ptr<Zincir>& z)
{
    a.sirFabrikasi = [z](const QString&) { return std::make_unique<ZincirDeposu>(z); };
    return a;
}

// Motorun yerine: adresi yazıp stdin kapanana dek bekleyen betik; gRPC-Web komutlarını sınamanın HTTP sunucusu yanıtlar.
// Hesap açılır (JSON API adresi ve anahtarı verilir), sonraki JSON API çağrıları "{}" alır (alan açılamaz: yanıtta kimlik yok).
struct SahteMotor {
    enum Acilis { Hemen, Gec, Hic };
    static constexpr int GEC_MS = 1200;
    std::atomic<int> acilis{Hemen};      // AccountSelect / AccountCreate
    std::atomic<int> olusturmaKodu{0};
    std::atomic<int> alanListesi{200};   // GET /v2/spaces'ın kodu
    std::atomic<int> cokme{0};           // ilk bu kadar GET /v2/spaces'ta motor süreci ölür
    QTemporaryDir dizin;
    sinama::SahteHttpSunucusu http{[this](const sinama::SahteHttpSunucusu::Istek& i) { return yanit(i); }};

    SahteMotor()
    {
        QFile f(yol());
        if (!f.open(QIODevice::WriteOnly)) qFatal("betik");
        f.write("#!/bin/sh\necho $$ > \"$0.pid\"\necho 'gRPC Web proxy started at: 127.0.0.1:" + QByteArray::number(http.adres().port())
                + "'\nexec cat >/dev/null\n");
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    QString yol() const { return dizin.filePath(u"motor.sh"_s); }
    int istek(const char* ad) const
    {
        const QList<sinama::SahteHttpSunucusu::Istek> l = http.istekler();
        return int(std::count_if(l.cbegin(), l.cend(), [&](const auto& i) { return i.yol.endsWith(ad); }));
    }
    AnytypeServisi::Ayar ayar(AnytypeServisi::Ayar a) const
    {
        a.motorYolu = yol();
        a.otomatikBaslat = true;
        a.ifadeYoklamaMs = 200;
        a.alanYoklamaMs = 100;
        a.alanAcmaYanitliMs = 0;
        return a;
    }

private:
    sinama::SahteHttpSunucusu::Yanit yanit(const sinama::SahteHttpSunucusu::Istek& i)
    {
        using anytype::ProtoYazici;
        ProtoYazici y;
        sinama::SahteHttpSunucusu::Yanit r;
        const QByteArray ad = i.yol.mid(i.yol.lastIndexOf('/') + 1);
        if (!i.yol.contains("ClientCommands")) {
            if (i.yontem == "GET" && i.yol.startsWith("/v2/spaces?")) {
                r.durum = alanListesi;
                if (cokme > 0) {
                    --cokme;
                    QFile f(yol() + u".pid"_s);
                    if (!f.open(QIODevice::ReadOnly)) qFatal("pid");
                    if (const int pid = f.readAll().trimmed().toInt(); pid > 1) ::kill(pid, SIGKILL);
                    r.gecikmeMs = 300;
                }
            }
            return r;
        }
        if (ad == "WalletCreate") {
            y.metin(2, IFADE_A);
        } else if (ad == "WalletCreateSession") {
            y.metin(2, u"belirtec"_s);
            y.metin(4, u"hesap"_s);
        } else if (ad == "AccountSelect" || ad == "AccountCreate") {
            ProtoYazici h, hesap;
            h.varint(1, ad == "AccountCreate" ? olusturmaKodu.load() : 0);
            hesap.metin(1, u"hesap"_s);
            y.ic(1, h);
            y.ic(2, hesap);
            r.yanitsiz = acilis == Hic;
            r.gecikmeMs = acilis == Gec ? GEC_MS : 0;
        } else if (ad == "AccountChangeJsonApiAddr") {
            ProtoYazici d;
            d.varint(1, 1);
            d.metin(2, u"127.0.0.1:%1"_s.arg(http.adres().port()));
            y.ic(1, d);
        } else if (ad == "AccountLocalLinkCreateApp") {
            y.metin(2, u"api-anahtari"_s);
        }
        const QByteArray son = "grpc-status:0\r\n";
        r.govde = anytype::GrpcWeb::cerceveyle(y.bitir()) + QByteArray("\x80\0\0\0", 4) + char(son.size()) + son;
        return r;
    }
};

// Başka bir bağlantıdan tablo adını değiştirir (okuma hatası üretmek için).
void tabloAdi(const QString& yol, const QString& eski, const QString& yeni)
{
    {
        QSqlDatabase b = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"bozucu"_s);
        b.setDatabaseName(yol);
        if (!b.open() || !QSqlQuery(b).exec(u"ALTER TABLE %1 RENAME TO %2"_s.arg(eski, yeni))) qFatal("tablo");
    }
    QSqlDatabase::removeDatabase(u"bozucu"_s);
}

// Veri iş parçacığının yaptıkları: kendi Depo bağlantısı, gerçek hesap değişimi (EsitlemeMotoru::hesabaBaglanildi).
struct Okur {
    QTemporaryDir dizin;
    std::unique_ptr<Depo> depo;
    int sayac = 0;

    explicit Okur(const QString& hesap = HESAP_A)
    {
        depo = std::make_unique<Depo>(dizin.filePath(u"kelam.sqlite"_s));
        if (!depo->ac()) qFatal("depo açılamadı");
        depo->durumYaz(u"cihaz.kurulum"_s, BU_CIHAZ);
        if (!hesap.isEmpty()) baglan(hesap);
    }
    // VeriServisi::kaydiTamamla'nın depo işi: hesap.* ile hesap değişimi aynı işlemde.
    bool baglan(const QString& hesap)
    {
        Hlc hlc(BU_CIHAZ, simdi);
        BlobDeposu bloblar(dizin.filePath(u"bloblar"_s));
        EsitlemeMotoru motor(*depo, hlc, bloblar, simdi);
        bool silindi = false;
        const bool tamam = depo->islem([&] {
            silindi = motor.hesabaBaglanildi(hesap);
            depo->durumYaz(HesapDeposu::KULLANICI, hesap);
        });
        if (!tamam) qFatal("hesap yazılamadı");
        return silindi;
    }
    void cikis() { depo->durumOnekiSil(HesapDeposu::ONEK); }
    QString damga() { return Hlc::bicim(simdi(), ++sayac % 9999, BU_CIHAZ); }
    void isaret(const QString& anahtar, const QString& metin, int bas = 10, const QString& renk = {})
    {
        Isaret i;
        i.renk = renk;
        i.anahtar = anahtar;
        i.kitap = SOZLER;
        i.bolum = 0;
        i.bas = bas;
        i.son = bas + 30;
        i.notMetni = metin;
        i.olusturma = 1765000000000;
        depo->yerelYaz(isaret_ns::NOT, anahtar, i.belge(), damga());
    }
    QString durum(const QString& a) const { return depo->durum(a).value_or(u"<yok>"_s); }
    QString sirDosyasi() const { return dizin.filePath(u"sirlar.json"_s); }
    QString sir(const QString& ad) const { return QString::fromUtf8(DosyaSirDeposu(sirDosyasi()).oku(ad).value_or(QByteArray())); }
    QString ifadeAdi() const { return u"anytype-ifadesi"_s + hb::ek(*depo, hb::etiket(HESAP_A)); }
    void sirKoy(const QString& ad, const QString& deger) const { DosyaSirDeposu(sirDosyasi()).yaz(ad, deger.toUtf8()); }
    // Damgadan önceki sürümün bıraktığı kurulum: eksiz sırlar, `anytype.*` durumları, damga yok.
    void eskiKurulum(const QString& ifade = IFADE_A)
    {
        sirKoy(u"anytype-ifadesi"_s, ifade);
        sirKoy(u"anytype-api-anahtari"_s, u"anahtar-a"_s);
        if (const auto damga = depo->durum(hb::SAHIP)) depo->durumYaz(hb::ESKI, *damga);   // ilk açılışta sahiplenilmiş
        depo->durumYaz(u"anytype.hesap"_s, u"anytype-hesabi-a"_s);
        depo->durumYaz(u"anytype.alan"_s, u"alan-a"_s);
        depo->durumYaz(u"anytype.sayfa."_s + SOZLER, u"sayfa-a"_s);
        depo->durumYaz(u"anytype.defter."_s + NOT_A, u"{\"metin\":\"biçimli\"}"_s);
        depo->durumYaz(u"anytype.kuyruk.000000000007"_s,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"tur"_s, NOT_YAZ_ISI}, {u"anahtar"_s, NOT_A},
                {u"veri"_s, QJsonObject{{u"metin"_s, u"A'nın gönderilmemişi"_s}, {u"kitap"_s, SOZLER}}}}).toJson(QJsonDocument::Compact)));
    }
    // Bu bilgisayar `sunucu`yla eşitlenir (onay dahil).
    void esitle(sinama::SahteEsitlemeSunucusu& sunucu)
    {
        Hlc hlc(BU_CIHAZ, simdi);
        BlobDeposu bloblar(dizin.filePath(u"bloblar"_s));
        EsitlemeMotoru motor(*depo, hlc, bloblar, simdi);
        const auto istemci = sunucu.istemci(u"masaustu"_s);
        if (motor.onayVer(*istemci) != DonguSonucu::Tamam || motor.dongu(*istemci) != DonguSonucu::Tamam) qFatal("eşitlenemedi");
    }
    // Okur sunucusundan ilk tam çekme bitti.
    void ilkCekme() { depo->durumYaz(esitleme_durum::ILK_CEKME, u"1"_s); }

    AnytypeServisi::Ayar ayar() const
    {
        AnytypeServisi::Ayar a;
        a.veriDizini = dizin.path();
        a.ag = anytype::AgKipi::YalnizYerel;
        a.otomatikBaslat = false;
        a.sirFabrikasi = [yol = sirDosyasi()](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaliZincir>(yol);
        };
        a.esitlemeErtelemeMs = 100;
        a.cekmeAraligiMs = 1000;
        return a;
    }
    AnytypeServisi::Ayar motorluAyar() const
    {
        AnytypeServisi::Ayar a = ayar();
        a.motorYolu = motorEnv();
        a.motorHazirSn = 60;
        a.otomatikBaslat = true;
        return a;
    }
};

bool sakinles(Calisan& c)
{
    return QTest::qWaitFor([&] { return c.kuyruk() == 0; }, 120000);
}

struct SayfaHali {
    int adet = 0;
    QStringList metinler;
    QByteArray bloklar;   // bütün bloklar (biçimleriyle)
    QStringList notlar;   // eşleme kaydındaki notlar
    QJsonObject ozellikler;
};

// Servisin iş parçacığında, motorla: kitabın sayfası.
bool sayfaOku(Calisan& c, SayfaHali* s)
{
    auto bitti = std::make_shared<std::atomic<bool>>(false);
    c.servis->isleyiciEkle(u"oku"_s, [s, bitti, sv = c.servis.get()](anytype::AnytypeIstemcisi& i, const AnytypeIsi&, QString*) {
        QString h;
        const QString alan = sv->alanKimligi();
        const QJsonArray l = i.ara(alan, u"okur_kitap"_s, u"%1 = \"%2\""_s.arg(anytype::SayfaYazici::OZELLIK_KITAP, SOZLER), &h);
        s->adet = int(l.size());
        if (const auto o = l.isEmpty() ? std::nullopt : i.nesneOku(alan, l[0].toObject().value(u"id"_s).toString(), &h)) {
            const QJsonObject n = anytype::nesneGovdesi(*o);
            s->ozellikler = n.value(u"properties"_s).toObject();
            s->notlar = anytype::EslemeKaydi::parcalardan(s->ozellikler).notlar.keys();
            s->notlar.sort();
            const QJsonArray b = n.value(u"blocks"_s).toArray();
            s->bloklar = QJsonDocument(b).toJson(QJsonDocument::Compact);
            s->metinler.clear();
            for (const QJsonValue& v : b) s->metinler << v.toObject().value(u"text"_s).toString();
        }
        *bitti = true;
        return true;
    });
    c.isEkle(u"oku"_s, u"1"_s);
    return QTest::qWaitFor([&] { return bitti->load(); }, 60000);
}

}  // namespace

class TstAnytypeHesap : public QObject {
    Q_OBJECT

private slots:
    // Okur hesabı değişti: açık servis yeni hesabın kaydı için önceki hesabın Anytype'ında hiçbir iş koşmaz.
    void test_baska_hesap_baglaninca_is_kosmaz()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        c.baslat();
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        o.isaret(NOT_A, u"A'nın notu"_s);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(s->al().contains(KITAP_SAYFASI_ISI + u':' + SOZLER), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 10000);
        s->temizle();
        QVERIFY(o.baglan(HESAP_B));
        QVERIFY(!o.depo->kayit(isaret_ns::NOT, NOT_A));   // A'nın kaydı mezar bırakmadan silindi
        o.isaret(NOT_B, u"B'nin notu"_s);
        c.haberVer();
        c.isEkle(NOT_YAZ_ISI, NOT_B, {{u"metin"_s, u"B'nin notu"_s}, {u"kitap"_s, SOZLER}});
        QTest::qWait(1500);
        QCOMPARE(s->al(), QStringList());
    }

    // ---- Bağın kuralları (hesap_bagi) ----
    void test_bilgisayardaki_hesap()
    {
        Okur o{QString()};
        QCOMPARE(hb::simdiki(*o.depo), std::optional<QString>(QString()));   // hiç hesap yok
        o.depo->durumYaz(HesapDeposu::KULLANICI, HESAP_A);   // yerel verinin sahibi henüz yazılmamış
        QCOMPARE(hb::simdiki(*o.depo), std::optional<QString>(hb::etiket(HESAP_A)));
        o.baglan(HESAP_A);
        QCOMPARE(hb::simdiki(*o.depo), std::optional<QString>(hb::etiket(HESAP_A)));
        QVERIFY(hb::uygun(*o.depo, hb::etiket(HESAP_A)));
        QVERIFY(!hb::uygun(*o.depo, hb::etiket(HESAP_B)));
        o.cikis();   // Okur'dan yalnız çıkıldı: yerel veri A'nın, hesap değişimi değil
        QCOMPARE(hb::simdiki(*o.depo), std::optional<QString>(hb::etiket(HESAP_A)));
        QVERIFY(hb::uygun(*o.depo, hb::etiket(HESAP_A)));
        o.depo->durumYaz(HesapDeposu::KULLANICI, HESAP_B);   // bağlanma yarıda kaldı: kimin olduğu belirsiz
        QCOMPARE(hb::simdiki(*o.depo), std::nullopt);
        QVERIFY(!hb::uygun(*o.depo, hb::etiket(HESAP_A)));
        QVERIFY(!hb::uygun(*o.depo, hb::etiket(HESAP_B)));
        QCOMPARE(hb::uzlastir(*o.depo), std::nullopt);
        QCOMPARE(o.durum(hb::SAHIP), hb::etiket(HESAP_A));
        o.cikis();
        o.depo->durumYaz(hb::SAHIP, hb::etiket(HESAP_B));   // etkin kurulum başkasının (ör. eski bir Okur sürümü hesap değiştirdi)
        QVERIFY(!hb::uygun(*o.depo, hb::etiket(HESAP_A)));
        o.depo->durumYaz(hb::SAHIP, hb::etiket(HESAP_A));
        o.depo->durumSil(esitleme_durum::HESAP);   // hiç hesap izi yok, damga duruyor: aynı kullanıcı
        QCOMPARE(hb::simdiki(*o.depo), std::optional<QString>(hb::etiket(HESAP_A)));
        QCOMPARE(hb::etiket(HESAP_A).size(), 32);
        QVERIFY(!hb::etiket(HESAP_A).contains(HESAP_A));
    }

    // Hesap değişince önceki kurulum olduğu gibi kasaya kalkar, dönünce olduğu gibi iner; yenisi boş başlar.
    void test_kurulum_sahibiyle_gider_gelir()
    {
        Okur o;
        o.eskiKurulum();
        const auto once = o.depo->durumlar(hb::ETKIN);
        QVERIFY(o.baglan(HESAP_B));
        QVERIFY(o.depo->durumlar(hb::ETKIN).isEmpty());
        QCOMPARE(o.durum(hb::SAHIP), hb::etiket(HESAP_B));
        o.depo->durumYaz(u"anytype.alan"_s, u"alan-b"_s);
        QVERIFY(o.baglan(HESAP_A));
        auto sonra = o.depo->durumlar(hb::ETKIN);
        sonra.removeIf([](const auto& p) { return p.first == hb::DONUS; });
        QCOMPARE(sonra, once);
        QCOMPARE(o.durum(hb::DONUS), u"1"_s);
        QVERIFY(o.baglan(HESAP_B));
        QCOMPARE(o.durum(u"anytype.alan"_s), u"alan-b"_s);
        QCOMPARE(hb::ek(*o.depo, hb::etiket(HESAP_A)), QString());   // damgadan önceki kurulumun sahibi eski adlarla sürer
        QCOMPARE(hb::ek(*o.depo, hb::etiket(HESAP_B)), u'.' + hb::etiket(HESAP_B));
    }

    // Bu sürümden önceki kurulum, sürüm ilk kez bir hesap değişimiyle karşılaşsa da önceki hesabındır.
    void test_damgasiz_kurulum_degisimde_oncekine_baglanir()
    {
        Okur o;
        o.eskiKurulum();
        o.depo->durumSil(hb::SAHIP);
        o.depo->durumSil(hb::ESKI);
        QVERIFY(o.baglan(HESAP_B));
        QVERIFY(o.depo->durumlar(hb::ETKIN).isEmpty());
        QCOMPARE(o.durum(hb::ESKI), hb::etiket(HESAP_A));
        QCOMPARE(o.durum(hb::KASA + hb::etiket(HESAP_A) + u".alan"_s), u"alan-a"_s);
    }

    // Hesap değişimi yarıda kesilirse kurulum da değişmemiştir (aynı işlem).
    void test_yarida_kalan_degisim_kurulumu_tasimaz()
    {
        Okur o;
        o.eskiKurulum();
        o.isaret(NOT_A, u"A'nın notu"_s);
        const auto once = o.depo->durumlar(QString());
        Hlc hlc(BU_CIHAZ, simdi);
        BlobDeposu bloblar(o.dizin.filePath(u"bloblar"_s));
        EsitlemeMotoru motor(*o.depo, hlc, bloblar, simdi);
        QVERIFY(!o.depo->islem([&] {
            motor.hesabaBaglanildi(HESAP_B);
            throw std::runtime_error("elektrik kesildi");
        }));
        QCOMPARE(o.depo->durumlar(QString()), once);
        QVERIFY(o.depo->kayit(isaret_ns::NOT, NOT_A));
        QVERIFY(hb::uygun(*o.depo, hb::etiket(HESAP_A)));
    }

    // Yazım koşulu tutmuyorsa bağlantının hiçbir yazımı (işlemli, tek ifadeli) geçmez.
    void test_depo_yazim_kosulu()
    {
        Okur o;
        o.isaret(NOT_A, u"x"_s);
        const auto durumlar = o.depo->durumlar(QString());
        const int giden = o.depo->gidenSayisi();
        QVERIFY(giden > 0);
        bool izin = false;
        Depo d(o.dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(d.ac());
        d.yazimKosuluAyarla([&] { return izin; });
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.durumYaz(u"x"_s, u"1"_s));
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.durumBuyut(u"x"_s, u"1"_s));
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.durumSil(esitleme_durum::HESAP));
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.durumOnekiSil(u"esitleme."_s));
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.gidenTemizle());
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.kademeliSil(isaret_ns::NOT, NOT_A));
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, d.yerelSil(isaret_ns::NOT, NOT_A, o.damga()));
        QVERIFY(!d.islem([&] { d.durumYaz(u"x"_s, u"1"_s); }));
        QCOMPARE(o.depo->durumlar(QString()), durumlar);
        QCOMPARE(o.depo->gidenSayisi(), giden);
        QVERIFY(!o.depo->kayit(isaret_ns::NOT, NOT_A)->silindi);
        izin = true;
        d.durumYaz(u"x"_s, u"1"_s);
        QVERIFY(d.islem([&] { d.durumYaz(u"y"_s, u"1"_s); }));
        QCOMPARE(o.durum(u"x"_s) + o.durum(u"y"_s), u"11"_s);
    }

    // P46: anahtar zinciri yoksa hesaba göre adlandırılmış ifade de diske yazılmaz.
    void test_hesapli_ifade_de_diske_yazilmaz()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        const QString ad = u"anytype-ifadesi."_s + hb::etiket(HESAP_B);
        BellekteTutanSirDeposu d(std::make_unique<DosyaSirDeposu>(yol), {u"anytype-ifadesi"_s});
        QVERIFY(!d.kalici(ad));
        QVERIFY(d.yaz(ad, IFADE_B.toUtf8()));
        QCOMPARE(d.oku(ad), std::optional<QByteArray>(IFADE_B.toUtf8()));
        QCOMPARE(DosyaSirDeposu(yol).adlar(), QStringList());
        QVERIFY(d.kalici(u"anytype-api-anahtari."_s + hb::etiket(HESAP_B)));
        BellekteTutanSirDeposu z(std::make_unique<DosyaliZincir>(yol), {u"anytype-ifadesi"_s});
        QVERIFY(z.kalici(ad));
    }

    // ---- Servis ----
    // Mevcut kurulum (damga yok) ilk açılışta bağlı hesabındır: ifade yeniden sorulmaz, kuyruk sürer.
    void test_eski_kurulum_ilk_acilista_baglanir()
    {
        Okur o;
        o.eskiKurulum();
        o.depo->durumSil(hb::SAHIP);
        o.depo->durumSil(hb::ESKI);
        {
            Calisan c(o.ayar());
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            QSignalSpy ek(c.servis.get(), &AnytypeServisi::sahipBelli);
            c.baslat();
            QTRY_COMPARE(kurulu.size(), 1);
            QCOMPARE(kurulu[0][0].toBool(), true);
            QCOMPARE(ek.size(), 1);
            QCOMPARE(ek[0][0].toString(), QString());
            QCOMPARE(c.kuyruk(), 1);
        }
        QCOMPARE(o.durum(hb::SAHIP), hb::etiket(HESAP_A));
        QCOMPARE(o.sir(u"anytype-ifadesi"_s), IFADE_A);
        QCOMPARE(o.sir(u"anytype-sahibi"_s), hb::etiket(HESAP_A));
        QCOMPARE(o.durum(hb::DONUS), u"<yok>"_s);
    }

    // B kurulumu baştan görür; A'nın ifadesi okunmaz, B'nin çıkışı onu silmez; A dönünce ifadesi ve işleri yerindedir.
    void test_yeni_hesap_bastan_kurar_onceki_donunce_surer()
    {
        Okur o;
        o.eskiKurulum();
        QVERIFY(QDir().mkpath(AnytypeServisi::motorDizini(o.dizin.path())));
        QVERIFY(o.baglan(HESAP_B));
        const QString ekB = u'.' + hb::etiket(HESAP_B);
        {
            Calisan c(o.ayar());
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            QSignalSpy ifade(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy kelimeler(c.servis.get(), &AnytypeServisi::kelimeDurumlari);
            c.baslat();
            QTRY_COMPARE(kurulu.size(), 1);
            QCOMPARE(kurulu[0][0].toBool(), false);
            QCOMPARE(c.kuyruk(), 0);
            c.yurut([&] {
                c.servis->ifadeyiYenidenYayinla();
                c.servis->yenidenDene();
                QCOMPARE(c.servis->alanKimligi(), QString());
            });
            QCOMPARE(c.durum(), AnytypeDurumu::Kurulmamis);
            QVERIFY(ifade.isEmpty());
            // B'nin kendi kurulumu ve çıkışı A'nınkine dokunmaz.
            o.sirKoy(u"anytype-ifadesi"_s + ekB, IFADE_B);
            QVERIFY(QDir().mkpath(AnytypeServisi::motorDizini(o.dizin.path(), ekB)));
            c.yurut([&] { c.servis->cikis(); });
        }
        QCOMPARE(o.sir(u"anytype-ifadesi"_s + ekB), QString());
        QVERIFY(!QDir(AnytypeServisi::motorDizini(o.dizin.path(), ekB)).exists());
        QVERIFY(QDir(AnytypeServisi::motorDizini(o.dizin.path())).exists());
        QCOMPARE(o.sir(u"anytype-ifadesi"_s), IFADE_A);
        QCOMPARE(o.sir(u"anytype-api-anahtari"_s), u"anahtar-a"_s);
        QVERIFY(o.baglan(HESAP_A));
        Calisan c(o.ayar());
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        c.baslat();
        QTRY_COMPARE(kurulu.size(), 1);
        QCOMPARE(kurulu[0][0].toBool(), true);
        QStringList kuyruk;
        c.yurut([&] { kuyruk = c.servis->sinamaKuyruk(); QCOMPARE(c.servis->alanKimligi(), u"alan-a"_s); });
        QCOMPARE(kuyruk, QStringList{NOT_YAZ_ISI + u':' + NOT_A});
        QVERIFY(o.durum(u"anytype.kuyruk.000000000007"_s).contains(u"A'nın gönderilmemişi"_s));
    }

    // Yerel depo silinip bilgisayara başka hesap bağlanırsa eksiz ifade ona geçmez; kendi sahibine geçer.
    void test_depo_silinince_ifade_sahibinde_kalir()
    {
        for (const auto& [hesap, beklenen] : {std::pair{HESAP_B, false}, std::pair{HESAP_A, true}}) {
            Okur o(hesap);   // yeni depo
            o.sirKoy(u"anytype-ifadesi"_s, IFADE_A);
            o.sirKoy(u"anytype-sahibi"_s, hb::etiket(HESAP_A));
            Calisan c(o.ayar());
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            c.baslat();
            QTRY_COMPARE(kurulu.size(), 1);
            QCOMPARE(kurulu[0][0].toBool(), beklenen);
        }
    }

    // Kimin olduğu bilinmeyen eksiz ifade (yerel depo yeni, bağlı hesap yok) açılmaz ve ezilmez; hesap bağlanınca yalnız işaretin
    // gösterdiği hesap onu alır.
    void test_hesapsiz_depoda_kalmis_ifade_acilmaz()
    {
        struct Hal { QString isaret, hesap; bool kurulu; };
        for (const Hal& h : {Hal{hb::etiket(HESAP_A), HESAP_B, false}, Hal{hb::etiket(HESAP_A), HESAP_A, true}, Hal{QString(), HESAP_B, false}}) {
            Okur o{QString()};
            const auto z = std::make_shared<Zincir>();
            z->koy(u"anytype-ifadesi"_s, IFADE_A);
            if (!h.isaret.isEmpty()) z->koy(u"anytype-sahibi"_s, h.isaret);
            Calisan c(zincirle(o.ayar(), z));
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            QSignalSpy ifade(c.servis.get(), &AnytypeServisi::yeniIfade);
            c.baslat();
            c.yurut([&] { c.servis->ifadeyiYenidenYayinla(); c.servis->hesapOlustur(); c.servis->cikis(); });
            QTest::qWait(300);
            QVERIFY(kurulu.isEmpty() && ifade.isEmpty());
            QCOMPARE(z->deger(u"anytype-ifadesi"_s), IFADE_A);
            QCOMPARE(o.depo->durumlar(hb::ETKIN), (QList<std::pair<QString, QString>>{}));
            o.baglan(h.hesap);
            c.yurut([&] { c.servis->hesabiDenetle(); });
            QTRY_COMPARE(kurulu.size(), 1);
            QCOMPARE(kurulu[0][0].toBool(), h.kurulu);
            QCOMPARE(z->deger(u"anytype-sahibi"_s), h.isaret);
        }
    }

    // A2-48: hesabın saklanan kayıtları depoya dönmeden Anytype'ı açılmaz (sayfalar eksik kayıtla yazılırdı).
    void test_saklananlar_donmeden_acilmaz()
    {
        for (const bool kanitsiz : {true, false}) {
            Okur o;
            o.isaret(NOT_A, u"not"_s);
            o.eskiKurulum();
            if (kanitsiz) {    // sırası yok, kuyrukta da değil
                o.depo->gidenTemizle();
            } else {           // sırası var, düzenlemesi bekliyor
                const Kayit k = *o.depo->kayit(isaret_ns::NOT, NOT_A);
                o.depo->uzaktanUygula({k.ns, k.key, k.doc, k.hlc, false, 7});
                o.isaret(NOT_A, u"düzenleme"_s);
            }
            o.depo->kayitlariSakla(hb::etiket(HESAP_A), kanitsiz);
            Calisan c(o.ayar());
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            c.baslat();
            QTest::qWait(300);
            QVERIFY(kurulu.isEmpty());
            o.depo->saklananlariSil(hb::etiket(HESAP_A));
            QTRY_COMPARE_WITH_TIMEOUT(kurulu.size(), 1, 9000);
            QVERIFY(kurulu[0][0].toBool());
        }
    }

    // A2-49: dönen hesabın sunucudaki kayıtları depodadır, saklanan satırları yalnız çekmenin kararını bekler: Anytype açılır ve
    // kapının nedeni söylenir (eşitleme kapalı: 6). Kayıt depoda yoksa açılmaz.
    void test_karar_bekleyen_saklananlar_acilisi_engellemez()
    {
        for (const bool eksik : {false, true}) {
            Okur o;
            o.isaret(NOT_A, u"not"_s);
            o.eskiKurulum();
            const Kayit k = *o.depo->kayit(isaret_ns::NOT, NOT_A);
            o.depo->uzaktanUygula({k.ns, k.key, k.doc, k.hlc, false, 7});   // sunucuda
            o.depo->durumYaz(esitleme_durum::IMLEC, u"7"_s);
            o.baglan(HESAP_B);
            o.baglan(HESAP_A);
            QVERIFY(o.depo->kayit(isaret_ns::NOT, NOT_A));
            QVERIFY(o.depo->saklananVar(hb::etiket(HESAP_A)));
            if (eksik) {
                Depo d(o.dizin.filePath(u"kelam.sqlite"_s));
                QVERIFY(d.ac());
                d.uzaktanUygula({k.ns, k.key, k.doc, u"0"_s, false, 7});   // depodaki saklanandan eski
            }
            Calisan c(o.ayar());
            QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            c.baslat();
            c.yurut([&] { c.servis->onayAyarla(true); c.servis->sinamaHazirYap(); });
            if (eksik) {
                QTest::qWait(300);
                QVERIFY(kurulu.isEmpty());
                continue;
            }
            QTRY_COMPARE(kurulu.size(), 1);
            QTRY_COMPARE(kapi.last()[0].toInt(), 6);
        }
    }

    // Veritabanı gitmiş, motor dizini kalmış, işaret A'yı gösteriyor: dizin yalnız bir kurulum olduğunu söyler, kimin olduğunu
    // değil. Hesapsız açılışta A'nın hesabı açılmaz, sonra B onu sahiplenmez, A bağlanırsa sürer. İşaret yoksa dizin kanıttır.
    void test_kalmis_motor_dizini_isareti_ezmez()
    {
        struct Hal { QString isaret, hesap; bool kurulu; };
        for (const bool onceHesapsiz : {true, false})
            for (const Hal& h : {Hal{hb::etiket(HESAP_A), HESAP_B, false}, Hal{hb::etiket(HESAP_A), HESAP_A, true}, Hal{QString(), HESAP_A, true}}) {
                Okur o{QString()};
                QVERIFY(QDir(o.dizin.path()).mkpath(u"anytype"_s));
                const auto z = std::make_shared<Zincir>();
                z->koy(u"anytype-ifadesi"_s, IFADE_A);
                if (!h.isaret.isEmpty()) z->koy(u"anytype-sahibi"_s, h.isaret);
                if (onceHesapsiz) {
                    Calisan c(zincirle(o.ayar(), z));
                    QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
                    c.baslat();
                    QTest::qWait(200);
                    QCOMPARE(kurulu.size(), h.isaret.isEmpty() ? 1 : 0);
                }
                o.depo->durumYaz(HesapDeposu::KULLANICI, h.hesap);
                Calisan c(zincirle(o.ayar(), z));
                QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
                c.baslat();
                QTRY_COMPARE(kurulu.size(), 1);
                QCOMPARE(kurulu[0][0].toBool(), h.kurulu);
                QCOMPARE(z->deger(u"anytype-sahibi"_s), hb::etiket(HESAP_A));
                QCOMPARE(z->deger(u"anytype-ifadesi"_s), IFADE_A);
            }
    }

    // Motor dizini var, işaret okunamıyor: dizin tek başına karar verdirmez; okununca doğru karar verilir.
    void test_motor_dizini_varken_isaret_okunamayinca_beklenir()
    {
        for (const auto& [hesap, beklenen] : {std::pair{HESAP_B, false}, std::pair{HESAP_A, true}}) {
            Okur o{QString()};
            o.depo->durumYaz(HesapDeposu::KULLANICI, hesap);
            QVERIFY(QDir(o.dizin.path()).mkpath(u"anytype"_s));
            const auto z = std::make_shared<Zincir>();
            z->koy(u"anytype-ifadesi"_s, IFADE_A);
            z->koy(u"anytype-sahibi"_s, hb::etiket(HESAP_A));
            z->boz(u"anytype-sahibi"_s, SirHatasi::ZamanAsimi);
            Calisan c(zincirle(o.ayar(), z));
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            c.baslat();
            QTest::qWait(300);
            QVERIFY(kurulu.isEmpty());
            z->onar();
            QTRY_COMPARE_WITH_TIMEOUT(kurulu.size(), 1, 9000);
            QCOMPARE(kurulu[0][0].toBool(), beklenen);
        }
    }

    // İşaret "yok" değil "okunamadı": karar verilmez, yanlış işaret yazılmaz; zincir düzelince kendiliğinden sürer.
    void test_isaret_okunamayinca_karar_verilmez()
    {
        for (const auto& [hesap, beklenen] : {std::pair{HESAP_B, false}, std::pair{HESAP_A, true}}) {
            Okur o(hesap);   // yeni depo
            const auto z = std::make_shared<Zincir>();
            z->koy(u"anytype-ifadesi"_s, IFADE_A);
            z->koy(u"anytype-sahibi"_s, hb::etiket(HESAP_A));
            z->boz(u"anytype-sahibi"_s, SirHatasi::ZamanAsimi);
            Calisan c(zincirle(o.ayar(), z));
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            c.baslat();
            QTest::qWait(300);
            QVERIFY(kurulu.isEmpty());
            QCOMPARE(z->deger(u"anytype-sahibi"_s), hb::etiket(HESAP_A));
            z->onar();
            QTRY_COMPARE_WITH_TIMEOUT(kurulu.size(), 1, 9000);
            QCOMPARE(kurulu[0][0].toBool(), beklenen);
            QCOMPARE(z->deger(u"anytype-sahibi"_s), hb::etiket(HESAP_A));
        }
    }

    // İşaret yok, ifadenin kalıp kalmadığı okunamadı: "kurulmamış" denip geçilmez; okununca kalan ifadenin nedeni söylenir.
    void test_kalmis_ifade_okunamayinca_beklenir()
    {
        Okur o(HESAP_B);
        const auto z = std::make_shared<Zincir>();
        z->koy(u"anytype-ifadesi"_s, IFADE_A);
        z->boz(u"anytype-ifadesi"_s, SirHatasi::ZamanAsimi);
        Calisan c(zincirle(o.ayar(), z));
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.baslat();
        QTest::qWait(300);
        QVERIFY(kurulu.isEmpty());
        z->onar();
        QTRY_COMPARE_WITH_TIMEOUT(hata.size(), 1, 9000);
        QCOMPARE(kurulu.size(), 1);
        QCOMPARE(kurulu[0][0].toBool(), false);
    }

    // Yerelde kurulum izi yok, hesabın kendi ifadesi okunamadı: ne kurulu ne kurulmamış denir, okununca belli olur.
    void test_kanitsiz_ifade_okunamayinca_beklenir()
    {
        Okur o(HESAP_B);
        const QString ad = u"anytype-ifadesi."_s + hb::etiket(HESAP_B);
        const auto z = std::make_shared<Zincir>();
        z->boz(ad, SirHatasi::ZamanAsimi);
        Calisan c(zincirle(o.ayar(), z));
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        QSignalSpy acilamadi(c.servis.get(), &AnytypeServisi::acilamadi);
        c.baslat();
        QTRY_COMPARE(acilamadi.size(), 1);
        QVERIFY(kurulu.isEmpty());
        z->onar();
        QTRY_COMPARE_WITH_TIMEOUT(kurulu.size(), 1, 9000);
        QCOMPARE(kurulu[0][0].toBool(), false);
    }

    // İnceleme 3 (b4ed68a5): yoklaması yanıtsız kalan zincir (sirDeposuSec oturuma düşer) "sır yok" sayılmaz: 12 kelime sorulmaz,
    // sahip işareti yanlış yazılmaz, zincir yanıt verince kendiliğinden sürer.
    void test_yoklamasi_yanitsiz_zincirde_kelimeler_sorulmaz()
    {
        for (const auto& [hesap, beklenen] : {std::pair{HESAP_A, true}, std::pair{HESAP_B, false}}) {
            Okur o(hesap);
            QVERIFY(QDir(o.dizin.path()).mkpath(u"anytype"_s));
            const auto z = std::make_shared<Zincir>();
            z->koy(u"anytype-sahibi"_s, hb::etiket(HESAP_A));
            z->koy(u"anytype-ifadesi"_s, IFADE_A);
            z->yazHatasi = SirHatasi::ZamanAsimi;
            AnytypeServisi::Ayar a = o.ayar();
            a.sirFabrikasi = [z](const QString& vd) {
                return sirDeposuSec(QDir(vd).filePath(u"sirlar.json"_s), std::make_unique<ZincirDeposu>(z));
            };
            Calisan c(a);
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            QSignalSpy acilamadi(c.servis.get(), &AnytypeServisi::acilamadi);
            c.baslat();
            QTRY_COMPARE(acilamadi.size(), 1);
            QVERIFY(kurulu.isEmpty());
            QCOMPARE(o.depo->durum(hb::ESKI), std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(kurulu.size(), 1, 9000);
            QCOMPARE(kurulu[0][0].toBool(), beklenen);
            QCOMPARE(z->deger(u"anytype-ifadesi"_s), IFADE_A);
        }
    }

    // İnceleme 1 (b4ed68a5): çıkışta zincirden silinemeyen sırlar söylenir ve sonraki açılışta geri gelmez (ikisi de).
    void test_cikista_silinemeyen_sirlar_geri_gelmez()
    {
        Okur o;
        o.eskiKurulum();
        const auto z = std::make_shared<Zincir>();
        z->koy(u"anytype-ifadesi"_s, IFADE_A);
        z->koy(u"anytype-api-anahtari"_s, u"api"_s);
        AnytypeServisi::Ayar a = o.ayar();
        a.sirFabrikasi = [z](const QString& vd) {
            return sirDeposuSec(QDir(vd).filePath(u"sirlar.json"_s), std::make_unique<ZincirDeposu>(z));
        };
        for (const bool cikis : {true, false}) {
            Calisan c(a);
            QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
            QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
            c.baslat();
            QTRY_COMPARE(kurulu.size(), 1);
            QCOMPARE(kurulu[0][0].toBool(), cikis);
            if (!cikis)
                break;
            z->silHatasi = SirHatasi::Diger;
            c.yurut([&] { c.servis->cikis(); });
            QTRY_COMPARE(hata.size(), 1);
            z->silHatasi = SirHatasi::Yok;
        }
        QCOMPARE(z->deger(u"anytype-ifadesi"_s), QString());
        QCOMPARE(z->deger(u"anytype-api-anahtari"_s), QString());
    }

    // Kullanıcı zincire izin vermedi: kendiliğinden yeniden sorulmaz, "Yeniden dene" sorar.
    void test_reddedilen_zincir_yalniz_istenince_sorulur()
    {
        Okur o;
        const auto z = std::make_shared<Zincir>();
        z->koy(u"anytype-sahibi"_s, hb::etiket(HESAP_A));
        z->koy(u"anytype-ifadesi"_s, IFADE_A);
        z->boz(u"anytype-sahibi"_s, SirHatasi::Reddedildi);
        Calisan c(zincirle(o.ayar(), z));
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        c.baslat();
        const int okuma = z->okumaSayisi();
        QTest::qWait(6500);
        QCOMPARE(z->okumaSayisi(), okuma);
        z->onar();
        c.yurut([&] { c.servis->yenidenDene(); });
        QTRY_COMPARE(kurulu.size(), 1);
        QCOMPARE(kurulu[0][0].toBool(), true);
    }

    // Aynı zincir, iki veri dizini: ayrı dizinde başka hesap (kurulumu yok) eksiz ifadeyi sahiplenmez; asıl dizindeki tek
    // kullanıcının 12 kelimesi, işaret yanlış olsa bile yeniden sorulmaz.
    void test_baska_veri_dizini_tek_kullaniciyi_etkilemez()
    {
        for (const bool yanlisIsaret : {false, true}) {
            const auto z = std::make_shared<Zincir>();
            z->koy(u"anytype-ifadesi"_s, IFADE_A);
            if (yanlisIsaret) z->koy(u"anytype-sahibi"_s, hb::etiket(HESAP_B));
            else {
                Okur t(HESAP_B);
                Calisan c(zincirle(t.ayar(), z));
                QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
                QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
                c.baslat();
                QTRY_COMPARE(kurulu.size(), 1);
                QCOMPARE(kurulu[0][0].toBool(), false);
                QTRY_COMPARE(hata.size(), 1);   // nedeni söylenir
                QVERIFY(!hata[0][0].toString().contains(IFADE_A));
                QCOMPARE(z->deger(u"anytype-sahibi"_s), QString());
            }
            Okur o;
            o.eskiKurulum();
            o.depo->durumSil(hb::SAHIP);
            o.depo->durumSil(hb::ESKI);
            for (int acilis = 0; acilis < 2; ++acilis) {
                Calisan c(zincirle(o.ayar(), z));
                QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
                c.baslat();
                QTRY_COMPARE(kurulu.size(), 1);
                QCOMPARE(kurulu[0][0].toBool(), true);
            }
            QCOMPARE(z->deger(u"anytype-sahibi"_s), yanlisIsaret ? hb::etiket(HESAP_B) : hb::etiket(HESAP_A));
        }
    }

    // Kurulu tek kullanıcı, ifade o an okunamıyor: 12 kelime sorulmaz (kurulu), neden söylenir, kendiliğinden yeniden denenir.
    void test_ifade_okunamayinca_kelimeler_sorulmaz()
    {
        Okur o;
        o.eskiKurulum();
        const auto z = std::make_shared<Zincir>();
        z->koy(u"anytype-ifadesi"_s, IFADE_A);
        z->boz(u"anytype-ifadesi"_s, SirHatasi::ZamanAsimi);
        Calisan c(zincirle(o.ayar(), z));
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.baslat();
        QTRY_COMPARE(kurulu.size(), 1);
        QCOMPARE(kurulu[0][0].toBool(), true);
        QCOMPARE(c.durum(), AnytypeDurumu::Hata);
        QCOMPARE(hata.size(), 1);
        c.yurut([&] { c.servis->hesapOlustur(); });   // eksiz ifadenin üstüne yeni hesap yazılmaz
        QCOMPARE(z->deger(u"anytype-ifadesi"_s), IFADE_A);
        z->onar();
        QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Kurulmamis, 9000);   // otomatikBaslat kapalı: motor açılmaz
        QCOMPARE(kurulu.size(), 1);
    }

    // Depo açılışta bir kez açılamadı: Anytype kapalı kalır ama uygulamayı bekletmez; kendiliğinden yeniden denenir.
    void test_acilamayan_depo_yeniden_denenir()
    {
        Okur o;
        o.eskiKurulum();
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"kelam.sqlite"_s);
        QVERIFY(QDir().mkpath(yol));   // dosyanın yerinde dizin: açılamaz
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(o.ayar().sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; });
        v.baslat(dizin.path());
        QTRY_VERIFY(v.property("acilamiyor").toBool());
        QVERIFY(!v.kuruluBelli());
        QVERIFY(!v.sonHata().isEmpty());
        QCOMPARE(v.gosterge(), u"bagliDegil"_s);   // "kurulmadı" denmez
        QVERIFY(QDir().rmdir(yol));
        o.depo.reset();
        QVERIFY(QFile::copy(o.dizin.filePath(u"kelam.sqlite"_s), yol));
        QTRY_VERIFY_WITH_TIMEOUT(v.kuruluBelli(), 9000);
        QVERIFY(v.kurulu());
        QVERIFY(!v.property("acilamiyor").toBool());
        QVERIFY(v.sonHata().isEmpty());
        v.durdur();
    }

    // Servis fark etmeden A→B→A oldu: yerel kayıtlar bu arada silindi, eski servis sürmez.
    void test_gidip_donen_hesabi_eski_servis_surdurmez()
    {
        Okur o;
        o.eskiKurulum();
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        c.isEkle(NOT_YAZ_ISI, NOT_B, {{u"metin"_s, u"x"_s}, {u"kitap"_s, SOZLER}});
        QTRY_COMPARE(uyusmadi.size(), 1);
        QTest::qWait(500);
        QCOMPARE(s->al(), QStringList());
    }

    // Hesap o an okunamıyor (geçici): bakım durup kalmaz, "Hesaptan çık" sessizce yutulmaz.
    void test_gecici_okuma_hatasindan_sonra_surer()
    {
        Okur o;
        o.eskiKurulum();
        const QString yol = o.dizin.filePath(u"kelam.sqlite"_s);
        Calisan c(o.ayar());
        Sayac::kur(c);
        auto sorgu = std::make_shared<std::atomic<int>>(0);
        c.servis->sinamaSayfalar([sorgu] { ++*sorgu; return QList<AnytypeEsitleyici::SayfaBilgisi>{}; });
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        QTRY_VERIFY_WITH_TIMEOUT(sorgu->load() > 0, 10000);
        tabloAdi(yol, u"durum"_s, u"durum_x"_s);
        QTest::qWait(2500);   // çekme aralığı 1 sn: en az bir bakım okuyamadı
        c.yurut([&] { c.servis->cikis(); });
        QTRY_COMPARE(hata.size(), 1);
        const int once = sorgu->load();
        tabloAdi(yol, u"durum_x"_s, u"durum"_s);
        QCOMPARE(o.sir(u"anytype-ifadesi"_s), IFADE_A);
        QTRY_VERIFY_WITH_TIMEOUT(sorgu->load() > once, 9000);
        QVERIFY(uyusmadi.isEmpty());
    }

    // Uyuşmazlıktan sonra servisin kendi yazma izni de kapalıdır: bekleyen kelime "yazılıyor" değil "bekliyor" görünür.
    void test_uyusmayan_servis_yazabilir_gorunmez()
    {
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        a.oturumAcik = false;
        Calisan c(a);
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::isDurumu);
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        c.isEkle(KELIME_SAYFASI_ISI, u"kelime"_s);
        QCOMPARE(c.kuyruk(), 1);
        o.baglan(HESAP_B);
        c.yurut([&] { c.servis->hesabiDenetle(); });
        QTRY_COMPARE(uyusmadi.size(), 1);
        QTest::qWait(2200);
        for (const auto& d : durum) QVERIFY(d[2].toString() != u"esitleniyor"_s);
    }

    // Açık servis hesap değişimini kendisi fark eder (bir kez söyler); ne iş ne çekme yürütür, B'nin durumuna yazmaz.
    void test_acik_servis_hesap_degisince_susar()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        auto sorgu = std::make_shared<std::atomic<int>>(0);
        c.servis->sinamaSayfalar([sorgu] {
            ++*sorgu;
            return QList<AnytypeEsitleyici::SayfaBilgisi>{{u"sayfa-a"_s, SOZLER, simdi()}};
        });
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        o.isaret(NOT_A, u"A'nın notu"_s);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(sorgu->load() > 0 && s->al().contains(KITAP_CEK_ISI + u':' + SOZLER), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 10000);
        QVERIFY(uyusmadi.isEmpty());
        o.baglan(HESAP_B);
        const int degisimde = sorgu->load();
        QTest::qWait(2500);   // çekme aralığı 1 sn
        QCOMPARE(sorgu->load(), degisimde);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(uyusmadi.size(), 1, 5000);
        s->temizle();
        const int onceki = sorgu->load();
        c.yurut([&] { c.servis->kitapCek(SOZLER); });
        c.isEkle(NOT_YAZ_ISI, NOT_B, {{u"metin"_s, u"B"_s}, {u"kitap"_s, SOZLER}});
        c.yurut([&] { c.servis->hesabiDenetle(); c.servis->cikis(); });
        QTest::qWait(1500);
        QCOMPARE(s->al(), QStringList());
        QCOMPARE(sorgu->load(), onceki);
        QCOMPARE(uyusmadi.size(), 1);
        QCOMPARE(o.depo->durumlar(hb::ETKIN), (QList<std::pair<QString, QString>>{}));
    }

    // Hesap değişti, servis henüz fark etmedi: önceki hesabın ifadesi gösterilmez, motoru açılmaz, kurulumu silinmez, kuyruğuna
    // iş girmez.
    void test_degisimin_hemen_ardindan_gelen_cagrilar()
    {
        const QList<std::pair<const char*, std::function<void(AnytypeServisi*)>>> cagrilar{
            {"ifade", [](AnytypeServisi* s) { s->ifadeyiYenidenYayinla(); }},
            {"motor", [](AnytypeServisi* s) { s->yenidenDene(); }},
            {"giriş", [](AnytypeServisi* s) { s->girisYap(IFADE_B); }},
            {"çıkış", [](AnytypeServisi* s) { s->cikis(); }},
            {"iş", [](AnytypeServisi* s) { s->isEkle({NOT_YAZ_ISI, NOT_B, {{u"metin"_s, u"B"_s}, {u"kitap"_s, SOZLER}}}); }},
        };
        for (const auto& [ad, cagri] : cagrilar) {
            Okur o;
            o.eskiKurulum();
            QVERIFY(QDir().mkpath(AnytypeServisi::motorDizini(o.dizin.path())));
            Calisan c(o.ayar());
            c.baslat();
            QSignalSpy ifade(c.servis.get(), &AnytypeServisi::yeniIfade);
            QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
            QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
            o.baglan(HESAP_B);
            c.yurut([&] { cagri(c.servis.get()); });
            QCOMPARE(c.kuyruk(), 1);   // yalnız A'nın bekleyeni
            QTRY_COMPARE(uyusmadi.size(), 1);
            QVERIFY2(ifade.isEmpty() && durum.isEmpty(), ad);
            QCOMPARE(o.sir(u"anytype-ifadesi"_s), IFADE_A);
            QVERIFY2(QDir(AnytypeServisi::motorDizini(o.dizin.path())).exists(), ad);
            QCOMPARE(o.depo->durumlar(hb::ETKIN), (QList<std::pair<QString, QString>>{}));
        }
    }

    // Motor (gRPC) istekleri de aynı kapıdan geçer.
    void test_istek_kapisi_motoru_da_kapatir()
    {
        anytype::AnytypeIstemcisi i;
        i.istekKapisiAyarla([] { return false; });
        QString h;
        QVERIFY(i.motorSurumu(&h).isEmpty());
        QVERIFY2(h.startsWith(u"istek gönderilmedi"_s), qPrintable(h));
        QVERIFY(anytype::AnytypeIstemcisi::uygulanmadigiKesin(h));
    }

    // Hesap bir işin ortasında değişirse işin sonraki isteği çıkmaz, durumu yeni hesabınkine yazılmaz.
    void test_isin_ortasinda_degisen_hesap()
    {
        Okur o;
        o.eskiKurulum();
        sinama::SahteHttpSunucusu http([](const sinama::SahteHttpSunucusu::Istek&) { return sinama::SahteHttpSunucusu::Yanit{}; });
        Calisan c(o.ayar());
        auto sonuc = std::make_shared<QStringList>();
        auto bitti = std::make_shared<std::atomic<bool>>(false), sonrakiKostu = std::make_shared<std::atomic<bool>>(false);
        c.servis->isleyiciEkle(u"sonraki"_s, [sonrakiKostu](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            *sonrakiKostu = true;
            return true;
        });
        c.servis->isleyiciEkle(u"uzun"_s, [&o, sonuc, bitti, sv = c.servis.get()](anytype::AnytypeIstemcisi& i, const AnytypeIsi&, QString*) {
            QString h;
            *sonuc << (i.istek("PATCH", u"/v2/x"_s, QJsonObject{}, &h) ? u"gitti"_s : h);
            {
                Depo d(o.dizin.filePath(u"kelam.sqlite"_s));   // veri iş parçacığı
                if (!d.ac()) qFatal("depo");
                Hlc hlc(BU_CIHAZ, simdi);
                BlobDeposu bloblar(o.dizin.filePath(u"bloblar"_s));
                EsitlemeMotoru motor(d, hlc, bloblar, simdi);
                d.islem([&] { motor.hesabaBaglanildi(HESAP_B); d.durumYaz(HesapDeposu::KULLANICI, HESAP_B); });
            }
            h.clear();
            *sonuc << (i.istek("PATCH", u"/v2/x"_s, QJsonObject{}, &h) ? u"gitti"_s : u"gitmedi"_s);
            *sonuc << (anytype::AnytypeIstemcisi::uygulanmadigiKesin(h) ? u"kesin"_s : h);
            sv->kitapYayilimi({SOZLER}, true);   // kelime aktarımı sürüyor: listeyi doğrudan duruma yazar
            *bitti = true;
            return true;
        });
        c.baslat();
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaJsonApi(http.adres());
        });
        c.yurut([&] {   // aynı turda: ikisi de kuyrukta
            c.servis->isEkle({u"uzun"_s, u"1"_s, {}});
            c.servis->isEkle({u"sonraki"_s, u"1"_s, {}});
        });
        QTRY_VERIFY_WITH_TIMEOUT(bitti->load(), 10000);
        c.kuyruk();
        QCOMPARE(*sonuc, (QStringList{u"gitti"_s, u"gitmedi"_s, u"kesin"_s}));
        const auto istekler = http.istekler();
        QCOMPARE(std::count_if(istekler.cbegin(), istekler.cend(), [](const auto& i) { return i.yol == "/v2/x"; }), 1);
        QVERIFY(!sonrakiKostu->load());
        QCOMPARE(o.depo->durumlar(hb::ETKIN), (QList<std::pair<QString, QString>>{}));
    }

    // Hesap bir iş sürerken değişti, iş başka istek göndermeden bitti: kuyruğun sonraki işi yine koşmaz.
    void test_kuyrugun_ortasinda_degisen_hesap()
    {
        Okur o;
        Calisan c(o.ayar());
        const auto kosan = std::make_shared<QStringList>();
        for (const QString& tur : {u"ilk"_s, u"sonraki"_s})
            c.servis->isleyiciEkle(tur, [kosan, tur, yol = o.dizin.filePath(u"kelam.sqlite"_s)](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
                *kosan << tur;
                Depo d(yol);
                if (!d.ac() || !d.islem([&] { hb::degistir(d, HESAP_A, HESAP_B); d.durumYaz(esitleme_durum::HESAP, HESAP_B); d.durumYaz(HesapDeposu::KULLANICI, HESAP_B); }))
                    qFatal("depo");
                return true;
            });
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->isEkle({u"ilk"_s, u"1"_s, {}});
            c.servis->isEkle({u"sonraki"_s, u"1"_s, {}});
        });
        QTRY_COMPARE_WITH_TIMEOUT(uyusmadi.size(), 1, 10000);
        QTest::qWait(300);
        c.kuyruk();
        QCOMPARE(*kosan, QStringList{u"ilk"_s});
    }

    // Okur'dan yalnız çıkmak ve aynı hesapla yeniden bağlanmak hesap değişimi değildir.
    void test_cikis_ve_ayni_hesap_degisim_degil()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        o.cikis();
        c.yurut([&] { c.servis->hesabiDenetle(); });
        o.isaret(NOT_A, u"çıkıştan sonra"_s);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(s->al().contains(KITAP_SAYFASI_ISI + u':' + SOZLER), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 10000);
        s->temizle();
        QVERIFY(!o.baglan(HESAP_A));
        c.yurut([&] { c.servis->hesabiDenetle(); });
        o.isaret(VURGU_A, u"yeniden bağlandı"_s, 200);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(s->al().contains(KITAP_SAYFASI_ISI + u':' + SOZLER), 10000);
        QVERIFY(uyusmadi.isEmpty());
        QCOMPARE(o.durum(hb::DONUS), u"<yok>"_s);
    }

    // Kimin olduğu belirsiz (yarıda kalmış bağlanma): ifade okunmaz, iş koşmaz; hesap belli olunca bir kez haber verilir.
    void test_belirsiz_hesapta_anytype_acilmaz()
    {
        Okur o;
        o.eskiKurulum();
        o.depo->durumYaz(HesapDeposu::KULLANICI, HESAP_B);
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        QSignalSpy ifade(c.servis.get(), &AnytypeServisi::yeniIfade);
        QSignalSpy uyusmadi(c.servis.get(), &AnytypeServisi::hesapUyusmadi);
        c.baslat();
        c.yurut([&] {
            c.servis->ifadeyiYenidenYayinla();
            c.servis->sinamaHazirYap();
            c.servis->hesabiDenetle();
        });
        c.haberVer();
        c.isEkle(NOT_YAZ_ISI, NOT_A, {{u"metin"_s, u"x"_s}, {u"kitap"_s, SOZLER}});
        QTest::qWait(1000);
        QCOMPARE(s->al(), QStringList());
        QVERIFY(kurulu.isEmpty() && ifade.isEmpty() && uyusmadi.isEmpty());
        o.baglan(HESAP_B);   // VeriServisi::hesapYukle bağlanmayı tamamladı
        c.yurut([&] { c.servis->hesabiDenetle(); });
        QTRY_COMPARE(kurulu.size(), 1);
        QCOMPARE(kurulu[0][0].toBool(), false);
        QCOMPARE(o.durum(hb::KASA + hb::etiket(HESAP_A) + u".alan"_s), u"alan-a"_s);
    }

    // Arapça yazı tipi seçeneği (Aşama 3 Görev 7b) bilgisayarındır: hesap değişince seçenek ve custom.css'teki Okur bölümü kalır,
    // yeni hesabın servisi onu tazeler. "Hesaptan çık" ikisini de kaldırır; eski servisin gecikmiş çıkışı kaldırmaz.
    void test_arapca_yazi_tipi_hesapla_degismez_cikista_kalkar()
    {
        Okur o;
        o.eskiKurulum();
        const sinama::SahteAnytype uygulama(o.dizin.path());
        uygulama.yaz(u"custom.css"_s, sinama::KULLANICI_CSS);
        const QByteArray bolumlu = sinama::KULLANICI_CSS + sinama::okurCss();
        const QList<QVariant> acik{true, u"hazir"_s, QString()}, kapali{false, u"hazir"_s, QString()};
        {
            Calisan c(o.ayar());
            c.baslat();
            c.yurut([&] { c.servis->arapcaYaziTipiAyarla(true); });
            QCOMPARE(uygulama.css(), bolumlu);
            QVERIFY(o.baglan(HESAP_B));
            c.yurut([&] { c.servis->cikis(); });   // A'nın servisi değişimi henüz bilmiyor
            QCOMPARE(uygulama.css(), bolumlu);
        }
        QCOMPARE(o.durum(sinama::YAZI_TIPI_ANAHTARI), u"1"_s);
        uygulama.yaz(u"custom.css"_s, sinama::KULLANICI_CSS + anytype::okurBolumu("ESKI").toLatin1());
        {
            Calisan c(o.ayar());
            QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
            c.baslat();
            QCOMPARE(durum.last(), acik);
            QCOMPARE(uygulama.css(), bolumlu);
            QCOMPARE(o.durum(hb::SAHIP), hb::etiket(HESAP_B));
            c.yurut([&] { c.servis->cikis(); });
            QCOMPARE(durum.last(), kapali);
            QCOMPARE(uygulama.css(), sinama::KULLANICI_CSS);
            QCOMPARE(o.durum(sinama::YAZI_TIPI_ANAHTARI), u"<yok>"_s);
        }
        QCOMPARE(o.sir(u"anytype-ifadesi"_s), IFADE_A);   // B'nin çıkışı A'nın kurulumuna dokunmadı
        QVERIFY(o.baglan(HESAP_A));
        Calisan c(o.ayar());
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        c.baslat();
        QCOMPARE(durum.last(), kapali);   // çıkışla kapanan seçenek A ile geri gelmez
        QCOMPARE(uygulama.css(), sinama::KULLANICI_CSS);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"alan-a"_s);
    }

    // Hesap belirsizken (Anytype açılmaz) da bölüm tazelenir, Ayarlar doğru durumu görür ve seçenek kapatılabilir: tazeleme
    // sahiplik kararından önce gelir.
    void test_arapca_yazi_tipi_belirsiz_hesapta_da_tazelenir()
    {
        Okur o;
        o.eskiKurulum();
        const sinama::SahteAnytype uygulama(o.dizin.path());
        uygulama.yaz(u"custom.css"_s, sinama::KULLANICI_CSS + anytype::okurBolumu("ESKI").toLatin1());
        o.depo->durumYaz(sinama::YAZI_TIPI_ANAHTARI, u"1"_s);
        o.depo->durumYaz(HesapDeposu::KULLANICI, HESAP_B);
        Calisan c(o.ayar());
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::arapcaYaziTipiDurumu);
        c.baslat();
        QVERIFY(kurulu.isEmpty());   // Anytype açılmadı
        QCOMPARE(durum.size(), 1);
        QCOMPARE(durum.last(), (QList<QVariant>{true, u"hazir"_s, QString()}));
        QCOMPARE(uygulama.css(), sinama::KULLANICI_CSS + sinama::okurCss());
        c.yurut([&] { c.servis->arapcaYaziTipiAyarla(false); });
        QCOMPARE(durum.last(), (QList<QVariant>{false, u"hazir"_s, QString()}));
        QCOMPARE(uygulama.css(), sinama::KULLANICI_CSS);
        QCOMPARE(o.durum(sinama::YAZI_TIPI_ANAHTARI), u"<yok>"_s);
    }

    // A döndü, kayıtları Okur sunucusundan henüz inmedi: boş depoyla ne yazılır ne çekilir; inince kaldığı yerden sürer.
    void test_donen_hesap_kayitlari_inmeden_yazmaz()
    {
        Okur o;
        o.eskiKurulum();
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        c.baslat();
        c.yurut([&] {
            c.servis->onayAyarla(true);
            c.servis->sinamaHazirYap();
        });
        o.isaret(VURGU_A, {}, 60, u"sari"_s);   // kayıtların bir kısmı indi: karşılaştırma yarım depoyla yapılmaz
        c.haberVer();
        o.depo->durumYaz(esitleme_durum::ONAY, u"1"_s);
        c.haberVer();
        QTest::qWait(1000);
        QCOMPARE(s->al(), QStringList());
        QCOMPARE(c.kuyruk(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(kapi.last()[0].toInt(), 3, 9000);
        o.isaret(NOT_A, u"A'nın notu"_s);
        o.ilkCekme();
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(s->al().contains(NOT_YAZ_ISI + u':' + NOT_A), 10000);
        QTRY_COMPARE(kapi.last()[0].toInt(), 0);
        QCOMPARE(o.durum(hb::DONUS), u"<yok>"_s);
    }

    // Dönen hesabın Okur eşitlemesi kapalı: Anytype kapalı kalır, nedeni ayrıdır (6); açılınca olağan bekleme (3), kayıtlar inince
    // sürer. "Hesaptan çık" bu korumayı kaldırmaz.
    void test_donen_hesapta_esitleme_kapaliysa_nedeni_soylenir()
    {
        Okur o;
        o.eskiKurulum();
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        c.baslat();
        c.yurut([&] { c.servis->onayAyarla(true); c.servis->sinamaHazirYap(); });
        QTRY_COMPARE(kapi.last()[0].toInt(), 6);
        c.yurut([&] { c.servis->okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti); });
        QTest::qWait(500);
        QCOMPARE(kapi.last()[0].toInt(), 6);
        QCOMPARE(s->al(), QStringList());
        QCOMPARE(c.kuyruk(), 1);
        o.depo->durumYaz(esitleme_durum::ONAY, u"1"_s);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(kapi.last()[0].toInt(), 3, 9000);
        QCOMPARE(s->al(), QStringList());
        o.ilkCekme();
        QTRY_COMPARE_WITH_TIMEOUT(kapi.last()[0].toInt(), 0, 9000);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 9000);
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        Calisan d(o.ayar());
        d.baslat();
        d.yurut([&] { d.servis->cikis(); });
        QCOMPARE(o.durum(hb::DONUS), u"1"_s);
    }

    // Okur eşitlemesi kapalıyken (kapı 6) çıkışı beklemek sonuç vermez (C-I1): istenen bekleme hemen, süren bekleme kapı kapanınca
    // bırakılır (kalan -1: çıkış değil; pencere önce nedeni öğrenir). Sonradan açılıp her şey gitse de kendiliğinden çıkılmaz.
    void test_okur_esitlemesi_kapaliyken_cikis_beklenmez_data()
    {
        QTest::addColumn<bool>("beklerken");
        QTest::newRow("basta") << false;
        QTest::newRow("beklerken") << true;
    }
    void test_okur_esitlemesi_kapaliyken_cikis_beklenmez()
    {
        QFETCH(bool, beklerken);
        Okur o;
        o.eskiKurulum();
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        QStringList sira;   // servis iş parçacığında dolar, yurut beklerken okunur
        connect(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti, c.servis.get(), [&](int neden) {
            if (neden == 6) sira << u"kapali"_s;
        });
        connect(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti, c.servis.get(), [&](bool b, int) {
            if (!b) sira << u"birakildi"_s;
        });
        QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::cikisBeklemesiDegisti);
        if (beklerken)
            o.depo->durumYaz(esitleme_durum::ONAY, u"1"_s);
        c.baslat();
        c.yurut([&] {
            c.servis->sinamaAlanEsitlemesi([] { return QJsonObject{{u"status"_s, u"local_only"_s}, {u"pending_object_count"_s, 0}}; });
            c.servis->onayAyarla(true);
            c.servis->sinamaHazirYap();
        });
        QTRY_COMPARE_WITH_TIMEOUT(kapi.last()[0].toInt(), beklerken ? 3 : 6, 9000);
        c.yurut([&] { c.servis->cikisIcinBekle(); });
        if (beklerken) {
            QTRY_VERIFY(!bekleme.isEmpty() && bekleme.last()[0].toBool());
            o.depo->durumYaz(esitleme_durum::ONAY, u"0"_s);
            c.haberVer();
            QTRY_COMPARE_WITH_TIMEOUT(kapi.last()[0].toInt(), 6, 9000);
        }
        QTRY_VERIFY(!bekleme.isEmpty() && !bekleme.last()[0].toBool());
        QCOMPARE(bekleme.last()[1].toInt(), -1);
        QStringList olan;
        c.yurut([&] { olan = sira; });
        QCOMPARE(olan, (QStringList{u"kapali"_s, u"birakildi"_s}));
        const qsizetype once = bekleme.size();
        o.depo->durumYaz(esitleme_durum::ONAY, u"1"_s);
        o.ilkCekme();
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(kapi.last()[0].toInt(), 0, 9000);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 9000);
        QTest::qWait(2500);   // ağsız alanda ilk okuma (1 sn sonra) çıkarırdı
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(bekleme.size(), once);
    }

    // Hesap hiç değişmedi, eşitleme kapalı: tek kullanıcının Anytype'ı bundan etkilenmez.
    void test_esitlemesi_kapali_tek_kullanici_etkilenmez()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.eskiKurulum();
        o.depo->durumSil(hb::SAHIP);
        o.depo->durumSil(hb::ESKI);
        o.depo->durumYaz(esitleme_durum::ONAY, u"0"_s);
        for (int acilis = 0; acilis < 2; ++acilis) {
            Calisan c(o.ayar());
            const auto s = Sayac::kur(c);
            QSignalSpy kapi(c.servis.get(), &AnytypeServisi::yazmaKapisiDegisti);
            c.baslat();
            c.yurut([&] { c.servis->onayAyarla(true); c.servis->sinamaHazirYap(); });
            o.isaret(NOT_A, u"not %1"_s.arg(acilis));
            c.haberVer();
            QTRY_VERIFY_WITH_TIMEOUT(s->al().contains(KITAP_SAYFASI_ISI + u':' + SOZLER), 10000);
            for (const auto& k : kapi) QCOMPARE(k[0].toInt(), 0);
        }
    }

    // Kasada kurulum yok, yalnız önbellek ve kuyruk var (Anytype'ı hiç kurmamış hesap): dönünce yapacağı kurulum kilitlenmez.
    void test_kurulumu_olmayan_hesap_donunce_beklemez()
    {
        Okur o;
        o.depo->durumYaz(u"anytype.kubbealti.x"_s, u"{}"_s);
        o.depo->durumYaz(u"anytype.kuyruk.000000000001"_s, u"{}"_s);
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        QCOMPARE(o.durum(u"anytype.kubbealti.x"_s), u"{}"_s);
        QCOMPARE(o.durum(hb::DONUS), u"<yok>"_s);
    }

    // A'nın Okur'a hiç gitmemiş yazımı ve silmesi kuyruktayken hesap değişti: dönünce işler düşmez, kayıtları da geri gelir
    // (Okur'dan inen daha yeniyse o kalır).
    void test_bekleyen_not_isleri_kayitlariyla_doner()
    {
        const QString SILINEN = VURGU_A, YENI = NOT_B;
        Okur o;
        o.eskiKurulum();
        o.isaret(NOT_A, u"A'nın gönderilmemişi"_s);
        o.isaret(SILINEN, u"silinecek"_s, 60);
        const Kayit eski = *o.depo->kayit(isaret_ns::NOT, SILINEN);
        o.depo->yerelSil(isaret_ns::NOT, SILINEN, o.damga());
        o.isaret(YENI, u"yerel"_s, 120);
        int sira = 20;
        for (const auto& [n, metin] : {std::pair{SILINEN, QString()}, std::pair{YENI, u"yerel"_s}})
            o.depo->durumYaz(u"anytype.kuyruk.0000000000%1"_s.arg(++sira),
                QString::fromUtf8(QJsonDocument(QJsonObject{{u"tur"_s, NOT_YAZ_ISI}, {u"anahtar"_s, n},
                    {u"veri"_s, QJsonObject{{u"metin"_s, metin}, {u"kitap"_s, SOZLER}}}}).toJson(QJsonDocument::Compact)));
        o.baglan(HESAP_B);
        QVERIFY(!o.depo->kayit(isaret_ns::NOT, NOT_A));
        QCOMPARE(o.depo->gidenSayisi(), 0);
        o.baglan(HESAP_A);
        QVERIFY(o.depo->kayit(isaret_ns::NOT, NOT_A));
        QCOMPARE(Isaret::belgeden(NOT_A, *o.depo->kayit(isaret_ns::NOT, NOT_A)->doc, 0).notMetni, u"A'nın gönderilmemişi"_s);
        QVERIFY(o.depo->gidenHlc(isaret_ns::NOT, NOT_A));   // Okur'a da gider
        QVERIFY(o.depo->gidenHlc(isaret_ns::NOT, SILINEN));
        // Okur sunucusu: silinen notun silmeden önceki hâli (dirilmez), öbürünün daha yeni hâli.
        o.depo->uzaktanUygula(eski);
        QVERIFY(o.depo->kayit(isaret_ns::NOT, SILINEN)->silindi);
        o.isaret(YENI, u"sunucudan"_s, 120);
        // Bir kez daha gidip gelince depodaki daha yeni hâl saklananla ezilmez.
        const QString yeniHlc = o.depo->kayit(isaret_ns::NOT, YENI)->hlc;
        o.baglan(HESAP_B);
        o.baglan(HESAP_A);
        QCOMPARE(o.depo->kayit(isaret_ns::NOT, YENI)->hlc, yeniHlc);
        QVERIFY(o.depo->kayit(isaret_ns::NOT, SILINEN)->silindi);
        o.ilkCekme();
        Calisan c(o.ayar());
        const auto s = Sayac::kur(c);
        c.baslat();
        c.yurut([&] { c.servis->sinamaHazirYap(); });
        QTRY_VERIFY_WITH_TIMEOUT(s->al().contains(NOT_YAZ_ISI + u':' + SILINEN), 10000);
    }

    // ---- Vekil ----
    // Hesap değişince GUI önceki hesabın kurulumunu hemen bırakır; onay (12 kelime yazıldı mı) hesaba aittir; anahtar zinciri
    // yokken yalnız bellekte duran ifade (P46) hesaplar arasında gidip gelince kaybolmaz.
    void test_vekil_yeni_hesaba_gecer()
    {
        Okur o;
        o.eskiKurulum();
        const sinama::SahteAnytype uygulama(o.dizin.path());
        ayarDosyasi()->setValue(u"anytype/ifadeOnaylandi"_s, false);   // A kelimeleri henüz onaylamadı
        auto temizle = qScopeGuard([] {
            const auto a = ayarDosyasi();
            a->remove(u"anytype/ifadeOnaylandi"_s);
            a->remove(u"anytype/ifadeOnaylandi."_s + hb::etiket(HESAP_B));
        });
        VeriVekili& veri = *VeriVekili::ornek();
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla([yol = o.sirDosyasi()](const QString&) { return std::make_unique<DosyaSirDeposu>(yol); });
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; });
        v.okurHesabiniIzle(&veri);
        v.baslat(o.dizin.path());
        QTRY_VERIFY(v.kuruluBelli());
        QVERIFY(v.kurulu());
        QVERIFY(!v.ifadeOnaylandi());
        v.arapcaYaziTipiAyarla(true);
        QTRY_VERIFY(v.arapcaYaziTipi());
        QCOMPARE(o.sir(u"anytype-ifadesi"_s), QString());   // P46: diskten belleğe alındı
        QSignalSpy ifade(&v, &AnytypeVekili::ifadeHazir);

        o.baglan(HESAP_B);
        emit veri.okurHesabiDegisti();
        QVERIFY(!v.kuruluBelli());   // aynı GUI turunda
        QVERIFY(!v.kurulu());
        emit veri.hesapDegisti();
        QTRY_VERIFY(v.kuruluBelli());
        QVERIFY(!v.kurulu());
        QVERIFY(v.ifadeOnaylandi());
        QVERIFY(v.arapcaYaziTipi());   // bilgisayarın seçeneği: yeni hesapta da açık
        QVERIFY(!v.ifadeYenidenGirilmeli());
        v.ifadeyiYenidenGoster();
        v.ifadeOnayla();   // B'nin onayı A'nınkini değiştirmez
        QTest::qWait(200);
        QVERIFY(ifade.isEmpty());

        o.baglan(HESAP_A);
        emit veri.okurHesabiDegisti();
        QTRY_VERIFY(v.kuruluBelli());
        QVERIFY(v.kurulu());
        QVERIFY(!v.ifadeOnaylandi());
        QVERIFY(!QFile::exists(o.sirDosyasi()) || o.sir(u"anytype-ifadesi"_s).isEmpty());

        emit veri.okurHesabiDegisti();   // yenilenirken kapanış: eski iş parçacığı beklenir, yenisi kurulmaz
        v.durdur();
        QTest::qWait(200);
        QVERIFY(!v.calisiyor());
        QVERIFY(!v.kuruluBelli());
    }

    // Hesapsız yapılmış kurulumu bilgisayarın ilk hesabı devralır (yerel veri de onun olur).
    void test_vekil_ilk_hesap_kurulumu_devralir()
    {
        sinama::kulliyatGerek();
        Okur o{QString()};
        o.eskiKurulum();
        VeriVekili& veri = *VeriVekili::ornek();
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(o.ayar().sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) {
            a.otomatikBaslat = false;
            a.ag = anytype::AgKipi::YalnizYerel;
            a.esitlemeErtelemeMs = 100;
        });
        v.okurHesabiniIzle(&veri);
        v.baslat(o.dizin.path());
        QTRY_VERIFY(v.kuruluBelli() && v.kurulu());
        QVERIFY(!o.baglan(HESAP_A));
        QSignalSpy belli(&v, &AnytypeVekili::kuruluDegisti);
        emit veri.hesapDegisti();
        QTRY_VERIFY(belli.size() >= 2 && v.kuruluBelli());
        QVERIFY(v.kurulu());
        QCOMPARE(o.durum(hb::SAHIP), hb::etiket(HESAP_A));
        QCOMPARE(o.durum(u"anytype.alan"_s), u"alan-a"_s);
        QCOMPARE(o.durum(hb::DONUS), u"<yok>"_s);
        // Aynı hesabın sonraki bildirimleri servisi yeniden kurmaz.
        belli.clear();
        emit veri.hesapDegisti();
        QTest::qWait(300);
        QVERIFY(belli.isEmpty());
        // Yeniden kurulan servis onayı (12 kelime yazıldı) bilir: işleri kendiliğinden ekler.
        auto kosan = std::make_shared<std::atomic<int>>(0);
        v.isleyiciEkle(KITAP_SAYFASI_ISI, [kosan](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) { ++*kosan; return true; });
        v.okurCekmesiAyarla(AnytypeServisi::OkurCekmesiBitti);
        QMetaObject::invokeMethod(v.servis(), [s = v.servis()] { s->sinamaHazirYap(); }, Qt::BlockingQueuedConnection);
        o.isaret(NOT_A, u"not"_s);
        v.kayitlarDegisti();
        QTRY_VERIFY_WITH_TIMEOUT(kosan->load() > 0, 10000);
    }

    // Uçtan uca: veri servisi başka hesaba geçince vekil yeni hesabın kurulumunu gösterir.
    void test_veri_servisinden_vekile()
    {
        Okur o;
        o.eskiKurulum();
        VeriVekili& veri = *VeriVekili::ornek();
        AnytypeVekili v(nullptr);
        v.sirDeposuFabrikasiAyarla(o.ayar().sirFabrikasi);
        v.ayarlariDegistir([](AnytypeServisi::Ayar& a) { a.otomatikBaslat = false; });
        v.okurHesabiniIzle(&veri);
        veri.baslat(o.dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(veri.hazir(), 10000);
        v.baslat(o.dizin.path());
        QTRY_VERIFY(v.kuruluBelli() && v.kurulu());
        const auto baglan = [&](const QString& hesap) {
            QMetaObject::invokeMethod(veri.servis(), [s = veri.servis(), hesap] {
                s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"sinama"_s, hesap, 1);
            }, Qt::BlockingQueuedConnection);
        };
        o.cikis();
        baglan(HESAP_A);
        QTest::qWait(300);
        QVERIFY(v.kuruluBelli() && v.kurulu());
        baglan(HESAP_B);
        QTRY_VERIFY(!v.kurulu());
        QTRY_VERIFY(v.kuruluBelli());
        QVERIFY(!v.kurulu());
        v.durdur();
        veri.durdur();
    }

    // ---- Hesabın açılması (sahte motor) ----
    // İlk girişte hesap ağdan iner, dakikalar sürebilir: AccountSelect'in sınırı uzundur. Bu bilgisayarda açılmış hesabın
    // kendiliğinden başlaması ve öbür çağrılar eski sınırda kalır.
    void test_ilk_giris_uzun_beklenir()
    {
        QCOMPARE(AnytypeServisi::Ayar().ilkGirisMs, 600'000);
        QCOMPARE(AnytypeServisi::Ayar().hesapOlusturmaMs, 180'000);
        QCOMPARE(AnytypeServisi::Ayar().hesapAcmaMs, 30'000);
        enum { OkurGirdi, HicAcilmadi, AcilmisHesap, YeniHesap };
        for (const int yol : {OkurGirdi, HicAcilmadi, AcilmisHesap, YeniHesap}) {
            Okur o;
            SahteMotor m;
            m.acilis = SahteMotor::Gec;
            AnytypeServisi::Ayar a = m.ayar(o.ayar());
            a.hesapAcmaMs = 300;
            if (yol == HicAcilmadi || yol == AcilmisHesap) {
                o.eskiKurulum();
                if (yol == HicAcilmadi) o.depo->durumSil(u"anytype.hesap"_s);
            }
            Calisan c(a);
            QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
            c.baslat();
            if (yol == OkurGirdi) c.yurut([&] { c.servis->girisYap(IFADE_A); });
            if (yol == YeniHesap) c.yurut([&] { c.servis->hesapOlustur(); });
            if (yol == HicAcilmadi)   // giriş biter; saklanan alan listede yok: hata değil, onay beklenir
                QTRY_COMPARE(c.durum(), AnytypeDurumu::Hazir);
            else
                QTRY_VERIFY(!hata.isEmpty());   // alan hazırlığı ("{}") ya da süre
            QCOMPARE(m.istek("AccountChangeJsonApiAddr"), yol == AcilmisHesap ? 0 : 1);
        }
    }

    // Alan listesi geçici olarak okunamıyor: giriş yanmaz, hesap yeniden açılmadan (motor yeniden başlamadan) sürer; düzelmezse
    // sonunda hata gösterilir, kelimeler kalır.
    void test_alan_hatasinda_oturum_kalir()
    {
        Okur o;
        SahteMotor m;
        m.alanListesi = 503;
        Calisan c(m.ayar(o.ayar()));
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.baslat();
        c.yurut([&] { c.servis->girisYap(IFADE_A); });
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(hata.size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(hata.size(), 1, 8000);
        QCOMPARE(c.durum(), AnytypeDurumu::Hata);
        QCOMPARE(m.istek("AccountSelect"), 1);
        QCOMPARE(o.sir(o.ifadeAdi()), IFADE_A);
    }

    // Motor, girişin alan aşamasında çöktü: ölü motorla beklenmez, yeniden başlatılır.
    void test_alan_asamasinda_coken_motor_yeniden_baslar()
    {
        Okur o;
        SahteMotor m;
        m.cokme = 1;
        AnytypeServisi::Ayar a = m.ayar(o.ayar());
        a.alanAcmaYanitliMs = 60'000;   // sahte motor alan açamaz: burada hata olmasın
        Calisan c(a);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.baslat();
        c.yurut([&] { c.servis->girisYap(IFADE_A); });
        QTRY_COMPARE_WITH_TIMEOUT(m.istek("AccountSelect"), 2, 5000);
        QTest::qWait(1000);
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(hata.size(), 0);
        QCOMPARE(m.istek("AccountSelect"), 2);
    }

    // Uzun süren açılış çıkışı, "Hesaptan çık"ı ve "Geri"yi bekletmez: istek kesilir, motor durur, hata gösterilmez.
    void test_suren_acilis_hemen_kesilir()
    {
        enum { Kapat, Cikis, Birak };
        for (const bool yeni : {false, true}) {
            for (const int yol : {Kapat, Cikis, Birak}) {
                Okur o;
                SahteMotor m;
                m.acilis = SahteMotor::Hic;
                Calisan c(m.ayar(o.ayar()));
                QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
                QSignalSpy ifade(c.servis.get(), &AnytypeServisi::yeniIfade);
                c.baslat();
                AnytypeServisi* s = c.servis.get();
                QMetaObject::invokeMethod(s, [s, yeni] { yeni ? s->hesapOlustur() : s->girisYap(IFADE_A); }, Qt::QueuedConnection);
                QTRY_COMPARE(m.istek(yeni ? "AccountCreate" : "AccountSelect"), 1);
                QTest::qWait(100);
                QCOMPARE(c.durum(), AnytypeDurumu::Baslatiliyor);   // iş parçacığı olay işler: arayüz donmaz
                QElapsedTimer t;
                t.start();
                if (yol == Kapat) {
                    c.durdur();
                } else {
                    c.yurut([&] { yol == Cikis ? s->cikis() : s->kurulumuBirak(); });
                    QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Kurulmamis, 3000);
                    c.yurut([&] { QCOMPARE(s->sinamaMotorPid(), 0); });
                    QCOMPARE(ifade.size(), 0);
                }
                QVERIFY2(t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));
                QCOMPARE(hata.size(), 0);
                // Kapanırken ağda oluşmuş olabilecek hesabın kelimeleri saklanır; okurun bıraktığı kurulumunki saklanmaz.
                QCOMPARE(o.sir(o.ifadeAdi()), yeni && yol == Kapat ? IFADE_A : QString());
                if (yol == Birak) {   // hemen yeniden girilebilir
                    m.acilis = SahteMotor::Hemen;
                    c.yurut([&] { s->girisYap(IFADE_B); });
                    QTRY_COMPARE(o.sir(o.ifadeAdi()), IFADE_B);
                }
            }
        }
    }

    // AccountCreate hesabı ağa çıkarmadan reddettiyse kelimeler kurulmuş hesap gibi saklanmaz; oluşmuş olabilirse saklanır.
    void test_olusmayan_hesabin_kelimeleri_saklanmaz()
    {
        for (const auto& [kod, saklanir] : {std::pair{2, false}, std::pair{106, false}, std::pair{108, false},
                                            std::pair{1, true}, std::pair{101, true}}) {
            Okur o;
            SahteMotor m;
            m.olusturmaKodu = kod;
            Calisan c(m.ayar(o.ayar()));
            QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
            QSignalSpy ifade(c.servis.get(), &AnytypeServisi::yeniIfade);
            c.baslat();
            c.yurut([&] { c.servis->hesapOlustur(); });
            QTRY_COMPARE(hata.size(), 1);
            QCOMPARE(o.sir(o.ifadeAdi()), saklanir ? IFADE_A : QString());
            QCOMPARE(ifade.size(), saklanir ? 1 : 0);
            QCOMPARE(c.durum(), saklanir ? AnytypeDurumu::Hata : AnytypeDurumu::Kurulmamis);
        }
    }

    // Yeni hesabın kelimeleri izin penceresi yüzünden yazılamasa da hesap kurulmuştur: kurulum ekranı geri gelip ikinci bir
    // hesap açılmaz (kelimeleri ilkinin yerini alırdı).
    void test_yeni_hesap_kelimeleri_yazilamadan_da_kurulu()
    {
        Okur o;
        SahteMotor m;
        const auto z = std::make_shared<Zincir>();
        Calisan c(m.ayar(zincirle(o.ayar(), z)));
        QSignalSpy kurulu(c.servis.get(), &AnytypeServisi::kuruluDegisti);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.baslat();
        z->yazHatasiAyarla(SirHatasi::ZamanAsimi);
        c.yurut([&] { c.servis->hesapOlustur(); });
        QTRY_VERIFY(!hata.isEmpty());   // alan hazırlığı ("{}")
        QCOMPARE(kurulu.isEmpty() ? false : kurulu.last()[0].toBool(), true);
        c.yurut([&] { c.servis->hesapOlustur(); });
        QTest::qWait(200);
        QCOMPARE(m.istek("AccountCreate"), 1);
        z->yazHatasiAyarla(SirHatasi::Yok);
        QTRY_COMPARE(z->deger(o.ifadeAdi()), IFADE_A);
    }

    // Yeniden inceleme 2 (f4c9fdb7): girişte yazılamayan 12 kelime sessizce kaybolmaz: pencere kapanınca yazılır, yine
    // yazılamazsa okura bir kez söylenir ve kendiliğinden yeniden sorulmaz.
    void test_giriste_yazilamayan_kelimeler_sonra_yazilir()
    {
        for (const SirHatasi sonra : {SirHatasi::Yok, SirHatasi::Reddedildi}) {
            Okur o;
            SahteMotor m;
            const auto z = std::make_shared<Zincir>();
            Calisan c(m.ayar(zincirle(o.ayar(), z)));
            QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
            const auto kelimeHatasi = [&] {
                return std::count_if(hata.cbegin(), hata.cend(),
                    [](const QList<QVariant>& h) { return h[0].toString().startsWith(u"12 kelimen anahtar zincirine"_s); });
            };
            c.baslat();
            z->yazHatasiAyarla(SirHatasi::ZamanAsimi);
            c.yurut([&] { c.servis->girisYap(IFADE_A); });
            QTest::qWait(700);   // pencere açık: birkaç deneme
            QCOMPARE(z->deger(o.ifadeAdi()), QString());
            QCOMPARE(kelimeHatasi(), 0);
            z->yazHatasiAyarla(sonra);
            if (sonra == SirHatasi::Yok) {
                QTRY_COMPARE(z->deger(o.ifadeAdi()), IFADE_A);
                QCOMPARE(kelimeHatasi(), 0);
                continue;
            }
            QTRY_COMPARE(kelimeHatasi(), 1);
            const int n = z->yazimSayisi();
            QTest::qWait(700);
            QCOMPARE(z->yazimSayisi(), n);
            QCOMPARE(kelimeHatasi(), 1);
            z->yazHatasiAyarla(SirHatasi::Yok);   // okur izni verip yeniden denedi
            c.yurut([&] { c.servis->yenidenDene(); });
            QTRY_COMPARE(z->deger(o.ifadeAdi()), IFADE_A);
        }
    }

    // ---- Motorlu ----
    // Bu makinede olmayan hesap yerel ağda aranır, AccountSelect hiç dönmez: gerçek motor da çıkışta hemen durur.
    void test_motorlu_bitmeyen_giris_kesilir()
    {
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        QString ifade;
        {
            Okur o;
            Calisan c(o.motorluAyar());
            c.baslat();
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
            ifade = o.sir(o.ifadeAdi());
        }
        for (const bool birak : {true, false}) {
            Okur o;
            Calisan c(o.motorluAyar());
            QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
            c.baslat();
            AnytypeServisi* s = c.servis.get();
            QMetaObject::invokeMethod(s, [s, ifade] { s->girisYap(ifade); }, Qt::QueuedConnection);
            QTest::qWait(8000);
            QCOMPARE(c.durum(), AnytypeDurumu::Baslatiliyor);
            QElapsedTimer t;
            t.start();
            if (birak) {
                c.yurut([&] { s->kurulumuBirak(); });
                QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Kurulmamis, 12000);
            } else {
                c.durdur();
            }
            qInfo() << "kesme ms:" << t.elapsed();
            QVERIFY(t.elapsed() < 8000);
            QCOMPARE(hata.size(), 0);
        }
    }

    // B'nin notu A'nın sayfasına girmez; B kendi hesabını kurar; A dönünce sayfası olduğu gibidir ve yazımı sürer.
    void test_motorlu_iki_hesap()
    {
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        sinama::kulliyatGerek();
        Okur o;
        const auto notlariKoy = [&] {
            o.isaret(NOT_A, u"A'nın notu"_s);
            o.isaret(VURGU_A, {}, 200, u"#FFF59D"_s);
        };
        SayfaHali once, sonra, b;
        QString hesapA;
        {
            Calisan c(o.motorluAyar());
            c.baslat();
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
            hesapA = o.durum(u"anytype.hesap"_s);
            notlariKoy();
            c.haberVer();
            QTRY_VERIFY_WITH_TIMEOUT(o.depo->durum(u"anytype.sayfa."_s + SOZLER), 120000);
            QTest::qWait(1500);
            QVERIFY(sakinles(c));
            QVERIFY(sayfaOku(c, &once));
            QCOMPARE(once.notlar, QStringList{NOT_A});
            QVERIFY(o.baglan(HESAP_B));
            o.isaret(NOT_B, u"B'nin notu"_s, 400);
            c.haberVer();
            QTest::qWait(8000);
        }
        {
            Calisan c(o.motorluAyar());   // B: ifade sorulur (motor A'nınkiyle açılmaz), kendi hesabını kurar
            c.baslat();
            QCOMPARE(c.durum(), AnytypeDurumu::Kurulmamis);
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
            QVERIFY(o.durum(u"anytype.hesap"_s) != hesapA);
            c.haberVer();
            QTRY_VERIFY_WITH_TIMEOUT(o.depo->durum(u"anytype.sayfa."_s + SOZLER), 120000);
            QTest::qWait(1500);
            QVERIFY(sakinles(c));
            QVERIFY(sayfaOku(c, &b));
            QCOMPARE(b.notlar, QStringList{NOT_B});
            QVERIFY(b.metinler.filter(u"A'nın notu"_s).isEmpty());
        }
        QVERIFY(o.baglan(HESAP_A));
        Calisan c(o.motorluAyar());
        c.baslat();   // kayıtlı ifadesiyle kendisi girer
        QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
        QCOMPARE(o.durum(u"anytype.hesap"_s), hesapA);
        QTest::qWait(3000);
        notlariKoy();   // Okur sunucusundan indi
        o.ilkCekme();
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(hb::DONUS), u"<yok>"_s, 15000);
        QTest::qWait(1500);
        QVERIFY(sakinles(c));
        QVERIFY(sayfaOku(c, &sonra));
        QCOMPARE(sonra.adet, 1);
        QCOMPARE(sonra.notlar, once.notlar);
        QCOMPARE(sonra.bloklar, once.bloklar);
        o.isaret(NOT_B, u"A'nın ikinci notu"_s, 400);
        c.haberVer();
        QTest::qWait(1500);
        QVERIFY(sakinles(c));
        QVERIFY(sayfaOku(c, &sonra));
        QCOMPARE(sonra.notlar, (QStringList{NOT_A, NOT_B}));
        c.durdur();
    }

    // K3 (A2-48): A'nın Anytype'a gitmiş ama Okur sunucusunda olmayan vurguları ve kelimeleri A→B→A'dan sonra sayfada kalır.
    // Eşitleme hep kapalı (dönünce boş sunucuyla açılır) ya da açık ama son değişiklikler çevrimdışı.
    void test_motorlu_sunucuda_olmayan_vurgu_ve_kelime_kalir_data()
    {
        QTest::addColumn<bool>("cevrimdisi");
        QTest::newRow("eşitleme hep kapalı") << false;
        QTest::newRow("çevrimdışı") << true;
    }
    void test_motorlu_sunucuda_olmayan_vurgu_ve_kelime_kalir()
    {
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        sinama::kulliyatGerek();
        QFETCH(bool, cevrimdisi);
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const auto bilgi = kulliyat.kitap(SOZLER);
        QVERIFY(bilgi);
        QString kelime;   // Sözler'in ilk bölümünde Herkul anlamı olan bir kelime
        for (const Sayfa& sf : kulliyat.bolum(*bilgi, 0).sayfalar)
            for (const Blok& bl : sf.bloklar)
                for (const Parca& p : bl.parcalar)
                    if (kelime.isEmpty() && !p.anlam.isEmpty() && p.metin.trimmed() == p.metin && !p.metin.contains(u' ')) kelime = p.metin;
        QVERIFY(!kelime.isEmpty());
        const QList<KitapBolumu> yalniz{{SOZLER, 0}};
        const auto anlamlar = HerkulAnlamlari::kur(kulliyat, &yalniz);
        QVERIFY(anlamlar);
        const auto herkul = std::make_shared<const HerkulAnlamlari>(*anlamlar);

        Okur o;
        sinama::SahteEsitlemeSunucusu sunucu(simdi);
        if (cevrimdisi) {
            o.isaret(NOT_A, u"gönderilmiş not"_s);
            o.esitle(sunucu);
        }
        o.isaret(VURGU_A, {}, 200, u"#FFF59D"_s);
        Sozcuk z;
        z.tdvId = u"t1"_s;
        z.gorunen = z.katliAnahtar = katliAnahtar(kelime);
        z.tdvTur = TUR_DOGRUDAN;
        z.ilkBakis = z.sonBakis = 1000;
        o.depo->yerelYaz(sozluk_ns::SOZCUK, sozcukAnahtari(z.tdvId, {}), z.belge(), o.damga());
        Bakis b;
        b.anahtar = u"44444444-4444-4444-8444-444444444444"_s;
        b.sozcuk = sozcukAnahtari(z.tdvId, {});
        b.kitapId = SOZLER;
        b.cevreMetin = u"çevre"_s;
        b.tarih = 1000;
        b.katliYazilis = z.katliAnahtar;
        o.depo->yerelYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), o.damga());
        SayfaHali once, sonra;
        {
            Calisan c(o.motorluAyar());
            c.yurut([&] { c.servis->sinamaHerkul([herkul] { return herkul; }, 600'000); });
            c.baslat();
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 240000);
            QTest::qWait(1500);
            QVERIFY(sakinles(c));
            QVERIFY(sayfaOku(c, &once));
            QCOMPARE(once.adet, 1);
            QVERIFY(once.metinler.join(u'\n').contains(anytype::SayfaYazici::KELIME_BASLIGI));
        }
        o.baglan(HESAP_B);
        QVERIFY(o.depo->butunKayitlar().isEmpty());
        o.baglan(HESAP_A);
        Calisan c(o.motorluAyar());
        c.yurut([&] { c.servis->sinamaHerkul([herkul] { return herkul; }, 600'000); });
        c.baslat();
        QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
        o.esitle(sunucu);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(hb::DONUS), u"<yok>"_s, 15000);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);   // sayfa Okur'un bugünkü kayıtlarından yeniden yazılır
        QTest::qWait(3000);
        QVERIFY(sakinles(c));
        QVERIFY(sayfaOku(c, &sonra));
        QCOMPARE(sonra.adet, 1);
        QCOMPARE(sonra.metinler, once.metinler);
        QCOMPARE(sonra.bloklar, once.bloklar);
        QVERIFY(sunucu.kayit(isaret_ns::NOT, VURGU_A));
        QVERIFY(sunucu.kayit(sozluk_ns::SOZCUK, sozcukAnahtari(z.tdvId, {})));
        c.durdur();
    }

    // Kapı kapalıyken bekleyen yeni not ve not silmesi hesap değişiminden sağ çıkar: A dönünce ikisi de sayfaya işlenir.
    void test_motorlu_bekleyen_isler_donunce_gider()
    {
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        sinama::kulliyatGerek();
        Okur o;
        SayfaHali s;
        {
            Calisan c(o.motorluAyar());
            c.baslat();
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
            o.isaret(NOT_A, u"kalan"_s);
            o.isaret(VURGU_A, u"silinecek"_s, 200);
            c.haberVer();
            QTRY_VERIFY_WITH_TIMEOUT(o.depo->durum(u"anytype.sayfa."_s + SOZLER), 120000);
            QTest::qWait(1500);
            QVERIFY(sakinles(c));
            QVERIFY(sayfaOku(c, &s));
            QCOMPARE(s.notlar, (QStringList{NOT_A, VURGU_A}));
            c.yurut([&] { c.servis->sinamaOkurCekmesi(AnytypeServisi::OkurCekmesiBekleniyor); });
            o.isaret(NOT_B, u"bekleyen yeni not"_s, 400);
            o.depo->yerelSil(isaret_ns::NOT, VURGU_A, o.damga());
            c.isEkle(NOT_YAZ_ISI, NOT_B, {{u"metin"_s, u"bekleyen yeni not"_s}, {u"kitap"_s, SOZLER}});
            c.isEkle(NOT_YAZ_ISI, VURGU_A, {{u"metin"_s, QString()}, {u"kitap"_s, SOZLER}});
            QVERIFY(c.kuyruk() >= 2);
            o.baglan(HESAP_B);
        }
        o.baglan(HESAP_A);
        o.isaret(NOT_A, u"kalan"_s);   // Okur'dan yalnız gönderilmiş olan iner
        o.ilkCekme();
        Calisan c(o.motorluAyar());
        c.baslat();
        QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Hazir, 240000);
        c.haberVer();
        QTest::qWait(3000);
        QVERIFY(sakinles(c));
        QTest::qWait(1500);
        QVERIFY(sakinles(c));
        QVERIFY(sayfaOku(c, &s));
        QCOMPARE(s.notlar, (QStringList{NOT_A, NOT_B}));
        QVERIFY(!s.metinler.filter(u"bekleyen yeni not"_s).isEmpty());
        QVERIFY(s.metinler.filter(u"silinecek"_s).isEmpty());
        c.durdur();
    }
};

QTEST_MAIN(TstAnytypeHesap)
#include "tst_anytype_hesap.moc"
