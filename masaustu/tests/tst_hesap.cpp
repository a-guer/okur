// Task 11: okuyucu anahtarı (P-256), kayıt sözleşmesi (POST /v1/register, şema 4), kod temizleme, hata metinleri,
// sırlar (anahtar zinciri → 0600 dosya), onay metinleri (Android ile aynı), Bağlan akışı ve uygulama kapısı.
// Canlı sunucuya hiç gidilmez: kayıt yerel bir saplamaya (SahteHttpSunucusu üstünde RFC 6238 kod denetimiyle),
// eşitleme SahteEsitlemeSunucusu'na gider; sınama ortamında KELAM_SUNUCU kapalı bir yerel kapıdır.

#include <QtTest>

#include <QDeadlineTimer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QWaitCondition>
#include <QXmlStreamReader>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

#include "arayuz/Ayarlar.h"
#include "arayuz/BaglanDenetleyici.h"
#include "arayuz/KayitPaylasimi.h"
#include "arayuz/OrmanRaporcu.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/anytype/HesapBagi.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "yardimci/SahteHttpSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

// P-256 üreteç noktası G (65 bayt, sıkıştırılmamış): Android ParmakIziTest ile aynı vektör.
const QByteArray G = QByteArray::fromBase64(
    "BGsX0fLhLEJH+Lzm5WOkQPJ3A32BLeszoPShOUXYmMKWT+NC4v4af5uO5+tKfA+eFivOM1drMV7Oy7ZAaDe/UfU=");
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString KONUM = uR"({"version":2,"textPosition":10,"progression":0.1})"_s;

QJsonObject nesne(const QByteArray& b) { return QJsonDocument::fromJson(b).object(); }
QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

// Android activation_strings.xml'den bir dize (Android kaçışları \n, \', \", \\ çözülür).
QString androidDizesi(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/main/res/values/activation_strings.xml"));
    if (!f.open(QIODevice::ReadOnly))
        return QStringLiteral("<dosya yok>");
    QXmlStreamReader x(&f);
    while (!x.atEnd()) {
        if (x.readNext() == QXmlStreamReader::StartElement && x.name() == u"string"
            && x.attributes().value(u"name") == ad) {
            const QString ham = x.readElementText();
            QString c;
            for (qsizetype i = 0; i < ham.size(); ++i) {
                if (ham[i] == u'\\' && i + 1 < ham.size()) {
                    const QChar s = ham[++i];
                    c += s == u'n' ? QChar(u'\n') : s == u't' ? QChar(u'\t') : s;
                } else {
                    c += ham[i];
                }
            }
            return c;
        }
    }
    return QStringLiteral("<%1 yok>").arg(ad);
}

// Dosyadaki token sırrı ({"kullanici", "token"}) → token (yoksa boş).
QString dosyadakiToken(const QString& yol, QString* kullanici = nullptr)
{
    const QJsonObject o = QJsonDocument::fromJson(DosyaSirDeposu(yol).oku(HesapDeposu::TOKEN).value_or(QByteArray())).object();
    if (kullanici)
        *kullanici = o.value(u"kullanici"_s).toString();
    return o.value(u"token"_s).toString();
}

// Yoklaması ayarlanabilen bellek içi "anahtar zinciri".
class SahteAnahtarZinciri : public SirDeposu {
public:
    explicit SahteAnahtarZinciri(bool calisir, QHash<QString, QByteArray>* depo = nullptr,
                                 SirHatasi hata = SirHatasi::Diger)
        : calisir_(calisir), hata_(hata), depo_(depo ? depo : &kendi_) {}
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
    SirHatasi sonHata() const override { return son_; }
    bool okuBozuk = false;   // okunan değer yazılandan farklı (yoklama başarısız)
    // yazSiniri >= 0: o kadar yazım başarılı olur, sonrakiler başarısız; silBozuk: sil hep başarısız.
    int yazSiniri = -1;
    bool silBozuk = false;
    bool yaz(const QString& ad, const QByteArray& d) override
    {
        if (!calisir_ || yazSiniri == 0) {
            son_ = hata_;
            return false;
        }
        son_ = SirHatasi::Yok;
        if (yazSiniri > 0)
            --yazSiniri;
        depo_->insert(ad, d);
        return true;
    }
    std::optional<QByteArray> oku(const QString& ad) override
    {
        if (!calisir_) {
            son_ = hata_;
            return std::nullopt;
        }
        son_ = SirHatasi::Yok;
        if (!depo_->contains(ad))
            return std::nullopt;
        return okuBozuk ? depo_->value(ad) + "x" : depo_->value(ad);
    }
    bool sil(const QString& ad) override
    {
        if (!calisir_ || silBozuk) {
            son_ = hata_;
            return false;
        }
        son_ = SirHatasi::Yok;
        depo_->remove(ad);
        return true;
    }

private:
    bool calisir_;
    SirHatasi hata_;
    SirHatasi son_ = SirHatasi::Yok;
    QHash<QString, QByteArray> kendi_;
    QHash<QString, QByteArray>* depo_;
};

// İki iş parçacığının paylaştığı tek anahtar zinciri (süreçte iki AnahtarZinciriDeposu nesnesi, bir zincir). Yoklama
// yazımı ikinci bir yoklama yazımını bekler: seçimler iç içe girebiliyorsa her koşuda girer (şansa bırakılmaz). Seçim
// sıralıysa ikinci yazım hiç gelmez, bekleme BULUSMA_MS sonunda biter; süre yalnız bu yolu uzatır.
struct OrtakZincir {
    static constexpr int BULUSMA_MS = 1000;
    QMutex kilit;
    QWaitCondition kosul;
    QHash<QString, QByteArray> kayit;
    QList<int> yoklamaIslemleri;   // sırayla: işlemi yapan deponun numarası
    QStringList yoklamaAdlari;     // yazılan yoklama adları
    SirHatasi red = SirHatasi::Yok;   // Yok değilse her yazım bu hatayla başarısız
    SirHatasi okumaHatasi = SirHatasi::Yok, silmeHatasi = SirHatasi::Yok;
    std::function<void(const QString&)> okuyunca;   // yoklama dışı okumadan sonra (kilitsiz)
    QString yazilamayan;              // bu ad yazılamaz (taşıma yarım kalır)
    int okuma = 0;                    // yoklama dışı okuma sayısı
};

class OrtakZincirDeposu : public SirDeposu {
public:
    OrtakZincirDeposu(OrtakZincir& ortak, int no) : ortak_(ortak), no_(no) {}
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
    SirHatasi sonHata() const override { return son_; }
    bool yaz(const QString& ad, const QByteArray& d) override
    {
        QMutexLocker k(&ortak_.kilit);
        son_ = ortak_.red != SirHatasi::Yok ? ortak_.red : ad == ortak_.yazilamayan ? SirHatasi::Diger : SirHatasi::Yok;
        if (son_ == SirHatasi::Yok)
            ortak_.kayit.insert(ad, d);
        if (ad.startsWith(u"yoklama"_s)) {
            ortak_.yoklamaIslemleri.append(no_);
            ortak_.yoklamaAdlari.append(ad);
            ortak_.kosul.wakeAll();
            const QDeadlineTimer sure(OrtakZincir::BULUSMA_MS);
            while (ortak_.yoklamaAdlari.size() < 2 && ortak_.kosul.wait(&ortak_.kilit, sure)) { }
        }
        return son_ == SirHatasi::Yok;
    }
    std::optional<QByteArray> oku(const QString& ad) override
    {
        QMutexLocker k(&ortak_.kilit);
        const bool yoklama = ad.startsWith(u"yoklama"_s);
        son_ = yoklama ? SirHatasi::Yok : ortak_.okumaHatasi;
        if (yoklama)
            ortak_.yoklamaIslemleri.append(no_);
        else
            ++ortak_.okuma;
        const auto it = ortak_.kayit.constFind(ad);
        const auto v = it == ortak_.kayit.cend() || son_ != SirHatasi::Yok ? std::nullopt : std::optional(*it);
        k.unlock();
        if (!yoklama && ortak_.okuyunca)
            ortak_.okuyunca(ad);
        return v;
    }
    bool sil(const QString& ad) override
    {
        QMutexLocker k(&ortak_.kilit);
        const bool yoklama = ad.startsWith(u"yoklama"_s);
        son_ = yoklama ? SirHatasi::Yok : ortak_.silmeHatasi;
        if (yoklama)
            ortak_.yoklamaIslemleri.append(no_);
        if (son_ != SirHatasi::Yok)
            return false;
        ortak_.kayit.remove(ad);
        return true;
    }

private:
    OrtakZincir& ortak_;
    int no_;
    SirHatasi son_ = SirHatasi::Yok;
};

// main.cpp'deki gibi: iki iş parçacığı (veri, Anytype) aynı dosya ve aynı zincirle aynı anda depo seçer.
std::array<std::unique_ptr<SirDeposu>, 2> ayniAndaSec(const QString& yol, OrtakZincir& ortak)
{
    std::array<std::unique_ptr<SirDeposu>, 2> s;
    std::thread a([&] { s[0] = sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0)); });
    std::thread b([&] { s[1] = sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 1)); });
    a.join();
    b.join();
    return s;
}

// macOS'in anahtar zinciri, AnahtarZinciriDeposu'nun altında: işler sırayla yürür; eski derlemenin yazdığı (yabanci)
// kaydı okumak ya da değiştirmek izin penceresi açar ve pencere yanıtlanana dek arkasındaki her iş bekler.
class SahteMac {
public:
    enum Yanit { IzinVer, HepIzinVer, Reddet };
    explicit SahteMac(bool tikali = false) : tikali_(tikali)
    {
        AnahtarZinciriDeposu::sinamaArkaUcu([this](ZincirIslemi i, const QString&, const QString& ad, const QByteArray& d,
                                                   std::function<void(ZincirYaniti)> bitti) {
            const std::lock_guard k(kilit_);
            kuyruk_.append({i, ad, d, std::move(bitti)});
            yurut();
        });
    }
    ~SahteMac() { AnahtarZinciriDeposu::sinamaArkaUcu({}); }
    void koy(const QString& ad, const QByteArray& d, bool yabanci = false)
    {
        const std::lock_guard k(kilit_);
        kayit_.insert(ad, d);
        if (yabanci)
            yabanci_.insert(ad);
    }
    QByteArray deger(const QString& ad) const { const std::lock_guard k(kilit_); return kayit_.value(ad); }
    QStringList adlar() const { const std::lock_guard k(kilit_); return kayit_.keys(); }
    int pencere() const { const std::lock_guard k(kilit_); return pencere_; }
    bool pencereAcik() const { const std::lock_guard k(kilit_); return acik_; }
    void yanitla(Yanit y)
    {
        const std::lock_guard k(kilit_);
        const Is is = kuyruk_.takeFirst();
        acik_ = false;
        if (y == HepIzinVer)
            yabanci_.remove(is.ad);
        if (y == Reddet)
            is.bitti({ZincirYaniti::Tur::ErisimYok, {}, {}});
        else
            yap(is);
        yurut();
    }
    void tikaniklikAc() { const std::lock_guard k(kilit_); tikali_ = false; yurut(); }

private:
    struct Is { ZincirIslemi islem; QString ad; QByteArray deger; std::function<void(ZincirYaniti)> bitti; };
    void yap(const Is& is)
    {
        const bool var = kayit_.contains(is.ad);
        if (is.islem == ZincirIslemi::Yaz)
            kayit_.insert(is.ad, is.deger);
        else if (is.islem == ZincirIslemi::Sil)
            kayit_.remove(is.ad);
        is.bitti({var || is.islem == ZincirIslemi::Yaz ? ZincirYaniti::Tur::Tamam : ZincirYaniti::Tur::KayitYok,
                  is.islem == ZincirIslemi::Oku ? kayit_.value(is.ad) : QByteArray(), {}});
    }
    void yurut()
    {
        while (!tikali_ && !acik_ && !kuyruk_.isEmpty()) {
            if (kuyruk_.first().islem != ZincirIslemi::Sil && yabanci_.contains(kuyruk_.first().ad)) {
                acik_ = true;
                ++pencere_;
                return;
            }
            yap(kuyruk_.takeFirst());
        }
    }
    mutable std::mutex kilit_;
    QHash<QString, QByteArray> kayit_;
    QSet<QString> yabanci_;
    QList<Is> kuyruk_;
    bool tikali_ = false, acik_ = false;
    int pencere_ = 0;
};

std::unique_ptr<SirDeposu> macSec(const QString& yol, int zamanAsimiMs = 60)
{
    return sirDeposuSec(yol, std::make_unique<AnahtarZinciriDeposu>(u"Sınama"_s, zamanAsimiMs));
}

// Sınamaların varsayılan sır deposu: dosyada durur (sınama okuyabilsin) ama anahtar zinciri gibi görünür (Bağlandı
// adımında "dosyada" bildirimi çıkmaz).
class DosyadakiZincir : public DosyaSirDeposu {
public:
    using DosyaSirDeposu::DosyaSirDeposu;
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
};

// Yerel kayıt saplaması: sunucunun register kuralları (server/forest_server.py) — bekleyen cihazların RFC 6238
// kodu (±1 adım), consentAt > 0, geçerli readerKey, deviceId deseni, kind; aynı kurulum yeniden bağlanınca aynı
// cihaz satırı; device_limit / throttled ayarlanabilir. Bekleyen cihaz kullanılınca harcanır.
class KayitSaplamasi {
public:
    struct Bekleyen { QByteArray sir; QString kullanici, cihazAdi; bool harcandi = false; };

    KayitSaplamasi()
        : http_([this](const SahteHttpSunucusu::Istek& i) { return isle(i); })
    {
    }
    QUrl adres() const { return http_.adres(); }
    QList<SahteHttpSunucusu::Istek> istekler() const { return http_.istekler(); }
    // Bekleyen cihaz ekler; şimdiki kodunu döner.
    QString bekleyenEkle(const QString& kullanici, const QString& cihazAdi)
    {
        QMutexLocker k(&kilit_);
        Bekleyen b{QByteArray::number(bekleyenler_.size()) + "-sir-20-bayt-xxxxxxxx", kullanici, cihazAdi};
        bekleyenler_.append(b);
        return kayitKoduUret(b.sir, QDateTime::currentMSecsSinceEpoch());
    }
    void hataVer(int durum, const QString& kod, const QString& ileti)
    {
        QMutexLocker k(&kilit_);
        hata_ = {durum, kod, ileti};
    }
    QString sonToken() const { QMutexLocker k(&kilit_); return sonToken_; }
    QString sonOkuyucuAnahtari() const { QMutexLocker k(&kilit_); return sonAnahtar_; }
    int cihazSayisi() const { QMutexLocker k(&kilit_); return int(cihazlar_.size()); }

private:
    SahteHttpSunucusu::Yanit hataYaniti(int durum, const QString& kod, const QString& ileti)
    {
        return {durum, json({{u"error"_s, kod}, {u"message"_s, ileti}})};
    }
    SahteHttpSunucusu::Yanit isle(const SahteHttpSunucusu::Istek& i)
    {
        QMutexLocker k(&kilit_);
        if (i.yol != "/v1/register" || i.yontem != "POST")
            return hataYaniti(404, u"not_found"_s, u"Yok."_s);
        if (hata_.durum) {
            const auto h = hata_;
            hata_ = {};
            return hataYaniti(h.durum, h.kod, h.ileti);
        }
        const QJsonObject g = nesne(i.govde);
        if (g.value(u"consentAt"_s).toDouble() <= 0)
            return hataYaniti(400, u"consent_required"_s, u"Veri paylaşım onayı gerekli."_s);
        const QByteArray nokta = QByteArray::fromBase64(g.value(u"readerKey"_s).toString().toLatin1());
        if (!OkuyucuAnahtari::gecerliMi(nokta))
            return hataYaniti(400, u"bad_key"_s, u"Geçersiz anahtar."_s);
        const QString kurulum = g.value(u"deviceId"_s).toString();
        if (!QRegularExpression(u"^[A-Za-z0-9_-]{8,64}$"_s).match(kurulum).hasMatch())
            return hataYaniti(400, u"bad_device_id"_s, u"Cihaz kimliği geçersiz."_s);
        if (g.value(u"kind"_s).toString() != u"bilgisayar")
            return hataYaniti(400, u"bad_device_kind"_s, u"Cihaz türü geçersiz."_s);
        const QString kod = kayitKodunuTemizle(g.value(u"code"_s).toString());
        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        QList<int> eslesen;
        for (int n = 0; n < bekleyenler_.size(); ++n) {
            if (bekleyenler_[n].harcandi)
                continue;
            for (int adim : {-1, 0, 1})
                if (!kod.isEmpty() && kayitKoduUret(bekleyenler_[n].sir, simdi + adim * 30000) == kod) {
                    eslesen.append(n);
                    break;
                }
        }
        if (eslesen.size() != 1)
            return hataYaniti(403, u"code_invalid"_s, u"Kod doğru değil ya da süresi geçti."_s);
        Bekleyen& b = bekleyenler_[eslesen[0]];
        b.harcandi = true;
        const QString anahtar = b.kullanici + u':' + kurulum;
        if (!cihazlar_.contains(anahtar))
            cihazlar_.insert(anahtar, u"c"_s + QString::number(cihazlar_.size() + 100));
        sonToken_ = u"tok-"_s + QString::number(++tokenSayaci_) + u"-gizli-0123456789abcdef"_s;
        sonAnahtar_ = g.value(u"readerKey"_s).toString();
        return {200, json({{u"userId"_s, b.kullanici}, {u"token"_s, sonToken_}, {u"deviceId"_s, cihazlar_.value(anahtar)},
                           {u"deviceName"_s, b.cihazAdi}})};
    }

    struct Hata { int durum = 0; QString kod, ileti; };
    mutable QMutex kilit_;
    QList<Bekleyen> bekleyenler_;
    QHash<QString, QString> cihazlar_;
    Hata hata_;
    QString sonToken_, sonAnahtar_;
    int tokenSayaci_ = 0;
    SahteHttpSunucusu http_;
};

// Bütün iletileri (bütün iş parçacıklarından, debug dahil) toplar.
struct IletiToplayici {
    static inline QMutex kilit;
    static inline QStringList iletiler;
    static inline QtMessageHandler onceki = nullptr;
    static void isle(QtMsgType tur, const QMessageLogContext& b, const QString& m)
    {
        {
            QMutexLocker k(&kilit);
            iletiler.append(qFormatLogMessage(tur, b, m));
        }
        if (onceki)
            onceki(tur, b, m);
    }
    IletiToplayici()
    {
        QMutexLocker k(&kilit);
        iletiler.clear();
        onceki = qInstallMessageHandler(&IletiToplayici::isle);
        QLoggingCategory::setFilterRules(u"*.debug=true\nqt.*.debug=false"_s);
    }
    ~IletiToplayici()
    {
        qInstallMessageHandler(onceki);
        QLoggingCategory::setFilterRules(QString());
    }
    QStringList al() const { QMutexLocker k(&kilit); return iletiler; }
};

// Gerçek veri iş parçacığı + dosya sırları + kayıt saplaması + sahte eşitleme sunucusu.
struct Ortam {
    QTemporaryDir dizin;
    KayitSaplamasi kayit;
    SahteEsitlemeSunucusu esitleme{[] { return QDateTime::currentMSecsSinceEpoch(); }};
    VeriVekili* vekil = VeriVekili::ornek();
    // Eşitleme istemcisinin kurulduğu adresler (veri iş parçacığında, sunucu fabrikasından).
    QMutex adresKilidi;
    QList<QUrl> istemciAdresleri_;
    QList<QUrl> istemciAdresleri()
    {
        QMutexLocker k(&adresKilidi);
        return istemciAdresleri_;
    }

    QString sirYolu() const { return dizin.filePath(u"sirlar.json"_s); }
    // Boşsa DosyadakiZincir; verilirse (ör. sirDeposuSec + sahte anahtar zinciri) o.
    std::function<std::unique_ptr<SirDeposu>(const QString& yol)> sirUretici;
    void baslat()
    {
        vekil->sunucuFabrikasiAyarla([this](const QUrl& adres, const QString& t) {
            {
                QMutexLocker k(&adresKilidi);
                istemciAdresleri_.append(adres);
            }
            return esitleme.istemci(t);
        });
        const QString yol = sirYolu();
        auto uretici = sirUretici;
        vekil->sirDeposuFabrikasiAyarla([yol, uretici](const QString&) -> std::unique_ptr<SirDeposu> {
            if (uretici)
                return uretici(yol);
            return std::make_unique<DosyadakiZincir>(yol);
        });
        vekil->baslat(dizin.path());
    }
    bool hazir() { return QTest::qWaitFor([this] { return vekil->hazir() && vekil->hesapBelirlendi(); }, 10000); }
    void durdur() { vekil->durdur(); }
    ~Ortam()
    {
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
        vekil->sirDeposuFabrikasiAyarla({});
    }
    std::unique_ptr<Depo> depo()
    {
        auto d = std::make_unique<Depo>(dizin.filePath(u"kelam.sqlite"_s));
        if (!d->ac())
            return nullptr;
        return d;
    }
    // Denetleyiciyi paylaşım onayı → kod → bağlandı adımına götürür.
    bool baglan(BaglanDenetleyici& d, const QString& kullanici, const QString& cihaz = u"MacBook"_s)
    {
        if (d.adim() == BaglanDenetleyici::PaylasimOnayi)
            d.paylasimiKabulEt();
        d.baglan(kayit.bekleyenEkle(kullanici, cihaz));
        return QTest::qWaitFor([&] { return d.adim() != BaglanDenetleyici::Baglaniyor; }, 10000)
            && d.adim() == BaglanDenetleyici::Baglandi;
    }
};

// KK-0001'e bağlanır ("Şimdi değil"), bir not bırakır (gonderilmis: kuyrukta değil ve imleç var) ve çıkış yapar.
bool eskiHesaptaNotBirak(Ortam& o, BaglanDenetleyici& d, bool isaretli = false)
{
    if (!o.baglan(d, u"KK-0001"_s))
        return false;
    d.devam();
    d.esitlemeOnayi(false);
    o.durdur();
    {
        auto depo = o.depo();
        if (!depo)
            return false;
        depo->yerelYaz(u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"gizli metin"_s}},
                       Hlc::bicim(QDateTime::currentMSecsSinceEpoch() - 5000, 0, QString(32, u'a')));
        if (isaretli)
            depo->durumYaz(esitleme_durum::NOT_KANITSIZ, u"1"_s);
    }
    o.baslat();
    if (!o.hazir())
        return false;
    d.cikisYap();
    return QTest::qWaitFor([&] { return d.kapi() == u"baglan"_s && !o.vekil->hesapBilgisi().bagli; }, 5000);
}

// KK-0002'nin koduyla bağlanmayı dener; soru ya da sonuç gelene dek bekler.
bool baskaHesabiDene(Ortam& o, BaglanDenetleyici& d, const QString& kullanici = u"KK-0002"_s)
{
    d.baglan(o.kayit.bekleyenEkle(kullanici, u"Masaüstü"_s));
    return QTest::qWaitFor([&] {
        return d.adim() != BaglanDenetleyici::Baglaniyor || !d.hesapDegisimiMetni().isEmpty();
    }, 10000);
}

bool dosyadaCalistir(const QString& dosya, const QString& sql)
{
    bool tamam = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"yan"_s);
        db.setDatabaseName(dosya);
        tamam = db.open() && QSqlQuery(db).exec(sql);
        db.close();
    }
    QSqlDatabase::removeDatabase(u"yan"_s);
    return tamam;
}

// Geçerli bir bağlantı dosyası (geçici sınama anahtarıyla) yazar; yolu döner.
QString baglantiDosyasiYaz(const QString& yol, const QUrl& kayitSunucusu)
{
    const QJsonObject o{
        {u"tur"_s, u"okur-baglanti"_s},
        {u"surum"_s, 1},
        {u"kayitSunucusu"_s, kayitSunucusu.toString()},
        {u"sozlukSunucusu"_s, u"http://127.0.0.1:9/"_s},
        {u"yoneticiAnahtari"_s, OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::uret().acikNokta)},
    };
    QFile f(yol);
    if (!f.open(QIODevice::WriteOnly))
        qFatal("Yazılamadı: %s", qPrintable(yol));
    f.write(QJsonDocument(o).toJson());
    return yol;
}

// Hesap bağlanır (kayıt saplamasının adresiyle), eşitleme açılır ve ilk döngü sunucuya gider.
bool baglanVeEsitle(Ortam& o)
{
    {
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        if (!QTest::qWaitFor([&] { return d.kapi() == u"baglan"_s; }, 5000) || !o.baglan(d, u"KK-0007"_s))
            return false;
    }
    if (!QTest::qWaitFor([&] { return o.vekil->hesapBilgisi().bagli; }, 5000))
        return false;
    o.vekil->onayVer();
    o.vekil->esitle(u"sinama"_s);
    return QTest::qWaitFor([&] { return o.esitleme.cagrilar().contains(o.kayit.sonToken() + u":cek"_s); }, 5000)
        && QTest::qWaitFor([&] { return !o.vekil->esitlemeDurumuHam().calisiyor; }, 5000);
}

} // namespace

class TstHesap : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Sınama ortamı canlı sunucuya gidemez: KELAM_SUNUCU kapalı bir yerel kapıdır.
        QCOMPARE(varsayilanSunucu().host(), u"127.0.0.1"_s);
    }

    // ---- Okuyucu anahtarı ----

    void anahtar_p256_65_bayt()
    {
        const OkuyucuAnahtari::Cift c = OkuyucuAnahtari::uret();
        QCOMPARE(c.acikNokta.size(), 65);
        QCOMPARE(quint8(c.acikNokta[0]), quint8(0x04));
        QVERIFY(OkuyucuAnahtari::gecerliMi(c.acikNokta));
        const QString b64 = OkuyucuAnahtari::acikBase64(c.acikNokta);
        QCOMPARE(QByteArray::fromBase64(b64.toLatin1()), c.acikNokta);
        QCOMPARE(b64.size(), 88);
        // Özel anahtar (PKCS#8 DER) kendi açık noktasını verir; iki üretim farklıdır.
        QVERIFY(!c.ozelDer.isEmpty());
        QCOMPARE(OkuyucuAnahtari::ozeldenAcik(c.ozelDer).value_or(QByteArray()), c.acikNokta);
        QVERIFY(OkuyucuAnahtari::uret().acikNokta != c.acikNokta);
        // Eğri dışı nokta, yanlış önek ve boy geçersiz.
        QVERIFY(OkuyucuAnahtari::gecerliMi(G));
        QByteArray egriDisi = G;
        egriDisi[64] = char(egriDisi[64] ^ 1);
        QVERIFY(!OkuyucuAnahtari::gecerliMi(egriDisi));
        QByteArray onek = G;
        onek[0] = 2;
        QVERIFY(!OkuyucuAnahtari::gecerliMi(onek));
        QVERIFY(!OkuyucuAnahtari::gecerliMi(G.left(64)));
        QVERIFY(!OkuyucuAnahtari::ozeldenAcik("bozuk").has_value());
    }

    void parmak_izi_bicimi()
    {
        QCOMPARE(OkuyucuAnahtari::parmakIzi(G), u"698B EA63 DC44 A344"_s);
        static const QRegularExpression desen(u"^[0-9A-F]{4}( [0-9A-F]{4}){3}$"_s);
        for (int i = 0; i < 5; ++i) {
            const QString p = OkuyucuAnahtari::parmakIzi(OkuyucuAnahtari::uret().acikNokta);
            QVERIFY2(desen.match(p).hasMatch(), qPrintable(p));
        }
        QVERIFY(OkuyucuAnahtari::parmakIzi(G.left(64)).isEmpty());
    }

    // ---- Kod ----

    void kod_temizleme()
    {
        QCOMPARE(kayitKodunuTemizle(u"1234 5678"_s), u"12345678"_s);
        QCOMPARE(kayitKodunuTemizle(u"1234-5678"_s), u"12345678"_s);
        QCOMPARE(kayitKodunuTemizle(u" 12345678 "_s), u"12345678"_s);
        QCOMPARE(kayitKodunuTemizle(u"1234567"_s), QString());
        QCOMPARE(kayitKodunuTemizle(u"123456789"_s), QString());
        QCOMPARE(kayitKodunuTemizle(u"abcd efgh"_s), QString());
        QCOMPARE(kayitKodunuTemizle(u"١٢٣٤٥٦٧٨"_s), QString());   // yalnız ASCII rakam (sunucu gibi)
    }

    void kayit_kodu_rfc6238()
    {
        // RFC 6238 Ek B, SHA-1, sır ASCII "12345678901234567890" (Android KayitKoduTest ile aynı).
        const QByteArray sir = "12345678901234567890";
        QCOMPARE(kayitKoduUret(sir, 59LL * 1000), u"94287082"_s);
        QCOMPARE(kayitKoduUret(sir, 1111111109LL * 1000), u"07081804"_s);
        QCOMPARE(kayitKoduUret(sir, 1234567890LL * 1000), u"89005924"_s);
        QCOMPARE(kayitKoduUret(sir, 2000000000LL * 1000), u"69279037"_s);
    }

    // ---- Kayıt sözleşmesi ----

    void kayit_govdesi_yeni_sozlesme()
    {
        SahteHttpSunucusu sunucu([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"userId"_s, u"KK-0007"_s}, {u"token"_s, u"tok-xyz"_s},
                                                       {u"deviceId"_s, u"cAbC123"_s}, {u"deviceName"_s, u"MacBook"_s}})};
        });
        const OkuyucuAnahtari::Cift c = OkuyucuAnahtari::uret();
        KayitIstegi istek;
        istek.kod = u"12345678"_s;
        istek.onayZamani = 1764600000123;
        istek.okuyucuAnahtari = OkuyucuAnahtari::acikBase64(c.acikNokta);
        istek.kurulumKimligi = u"0123456789abcdef0123456789abcdef"_s;
        const Kimlik k = KayitIstemcisi(sunucu.adres()).kayitOl(istek);

        const auto istekler = sunucu.istekler();
        QCOMPARE(istekler.size(), 1);
        QCOMPARE(istekler[0].yontem, "POST");
        QCOMPARE(istekler[0].yol, "/v1/register");
        QVERIFY(!istekler[0].basliklar.contains("authorization"));
        const QJsonObject g = nesne(istekler[0].govde);
        QStringList anahtarlar = g.keys();
        anahtarlar.sort();
        QCOMPARE(anahtarlar, (QStringList{u"code"_s, u"consentAt"_s, u"deviceId"_s, u"kind"_s, u"readerKey"_s}));
        QCOMPARE(g.value(u"code"_s).toString(), u"12345678"_s);
        QCOMPARE(qint64(g.value(u"consentAt"_s).toDouble()), 1764600000123LL);
        QCOMPARE(g.value(u"readerKey"_s).toString(), istek.okuyucuAnahtari);
        QCOMPARE(g.value(u"deviceId"_s).toString(), istek.kurulumKimligi);
        QCOMPARE(g.value(u"kind"_s).toString(), u"bilgisayar"_s);
        for (const QString& yok : {u"username"_s, u"password"_s, u"name"_s})
            QVERIFY(!g.contains(yok));

        QCOMPARE(k.sunucu, sunucu.adres());
        QCOMPARE(k.kullaniciKimligi, u"KK-0007"_s);
        QCOMPARE(k.token, u"tok-xyz"_s);
        QCOMPARE(k.sunucuCihazKimligi, u"cAbC123"_s);
        QCOMPARE(k.cihazAdi, u"MacBook"_s);
        QCOMPARE(k.hesapAdi, u"KK-0007"_s);   // username yok: hesap userId ile gösterilir (Android gibi)

        // username varsa o; deviceName yoksa boş (gösterimde "Bu bilgisayar"); token yoksa geçersiz yanıt.
        SahteHttpSunucusu iki([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"userId"_s, u"KK-0008"_s}, {u"token"_s, u"t2"_s},
                                                       {u"deviceId"_s, u"c2"_s}, {u"username"_s, u"ahmet"_s}})};
        });
        const Kimlik k2 = KayitIstemcisi(iki.adres()).kayitOl(istek);
        QCOMPARE(k2.hesapAdi, u"ahmet"_s);
        QCOMPARE(k2.cihazAdi, QString());
        QCOMPARE(BaglanMetinleri::hesapSatiri(k2.hesapAdi, k2.cihazAdi), u"ahmet · Bu bilgisayar"_s);
        QCOMPARE(BaglanMetinleri::hesapSatiri(QString(), QString()), u"Hesap · Bu bilgisayar"_s);
        SahteHttpSunucusu bozuk([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{200, json({{u"userId"_s, u"KK-1"_s}, {u"deviceId"_s, u"c"_s}})};
        });
        QVERIFY_THROWS_EXCEPTION(AgHatasi, KayitIstemcisi(bozuk.adres()).kayitOl(istek));
        // 403 code_invalid → SunucuHatasi (kod, ileti).
        SahteHttpSunucusu red([](const SahteHttpSunucusu::Istek&) {
            return SahteHttpSunucusu::Yanit{403, json({{u"error"_s, u"code_invalid"_s}, {u"message"_s, u"x"_s}})};
        });
        try {
            KayitIstemcisi(red.adres()).kayitOl(istek);
            QFAIL("SunucuHatasi bekleniyordu");
        } catch (const SunucuHatasi& h) {
            QCOMPARE(h.durum, 403);
            QCOMPARE(h.kod, u"code_invalid"_s);
        }
    }

    void hata_metinleri()
    {
        QCOMPARE(baglanHataMetni(SunucuHatasi(403, u"code_invalid"_s, u"Kod doğru değil ya da süresi geçti."_s)),
                 u"Kod doğru değil ya da süresi geçti. Takip'teki güncel kodu gir."_s);
        QCOMPARE(baglanHataMetni(SunucuHatasi(409, u"device_limit"_s, u"x"_s)),
                 u"Cihaz sınırı doldu; Orman Takip'ten bir cihazı çıkarın."_s);
        QCOMPARE(baglanHataMetni(SunucuHatasi(429, u"throttled"_s,
                                              u"Çok fazla hatalı deneme. Birkaç dakika sonra tekrar deneyin."_s)),
                 u"Çok fazla hatalı deneme. Birkaç dakika sonra tekrar deneyin."_s);
        QCOMPARE(baglanHataMetni(SunucuHatasi(400, u"consent_required"_s, u"Veri paylaşım onayı gerekli."_s)),
                 QString());
        QCOMPARE(baglanHataMetni(SunucuHatasi(502, QString(), QString())),
                 u"Sunucu isteği kabul etmedi; biraz sonra yeniden dene."_s);
        QCOMPARE(agHataMetni(), androidDizesi(u"forest_network_error"_s));
        QCOMPARE(agHataMetni(), u"Sunucuya ulaşılamadı. Tailscale bağlı mı (Mullvad VPN açıksa Tailscale ile birlikte "
                                 "çalışacak şekilde ayarlı mı) ve adres doğru mu, kontrol edip tekrar dene."_s);
    }

    // Ruling 12a: masaüstünün paylaşım onayı yalnız masaüstünün gerçekten gönderdiğini anlatır (eşitleme açıkken
    // okuma verileri ve Takip raporu; canlı paylaşım açıksa o an okunan kitap). Yapı ve ton Android'inki (başlık,
    // gövde, maddeler, ne zaman, gerekli, düğmeler); yalnız gerçekten ortak olan dizeler Android'le karşılaştırılır.
    void onay_metinleri_masaustune_ozgu()
    {
        QCOMPARE(PaylasimOnayiMetinleri::BASLIK, androidDizesi(u"forest_consent_title"_s));
        QCOMPARE(PaylasimOnayiMetinleri::GOVDE,
                 u"Sunucuya bağlandığında Okur bu bilgisayardan dışarıya yalnız aşağıdakileri gönderir:"_s);
        QCOMPARE(PaylasimOnayiMetinleri::OGELER,
                 u"• Bağlanırken bir kez: Orman Takip'teki kod, bu bilgisayarın cihaz kimliği ve okuyucu anahtarının "
                 "açık yarısı\n"
                 "• Cihazlar arasında eşitlemeyi açarsan bu bilgisayardaki okuma verilerin: notlar, vurgular, yer "
                 "imleri, okuduğun bölümler, kitaplarda kaldığın yerler, okuma kayıtları, baktığın kelimeler "
                 "(geçtiği yer ve çevresindeki "
                 "metinle), kelime notların, sözlükte madde açma sayıların, listeden çıkardığın maddeler ve ayarlar\n"
                 "• Eşitlenen okuma verilerin okuma grubunun sunucusunda, sunucunun okuyabileceği biçimde saklanır ve "
                 "oradan öbür cihazlarına gelir\n"
                 "• Bir kelimeye ya da seçtiğin kısa bir metne baktığında: o kelime ya da metin ve iki yanındaki en çok 40'ar harflik metin, anlamı bulunsun diye "
                 "sözlük sunucusuna gider; hesabın ve cihaz kimliğin gitmez. Bir sözlük maddesini açınca (Kelimeler "
                 "ekranından da) o maddenin kimliği sözlük sunucusuna gider. Sözlük sunucusu kelimeyi ya da "
                 "metni yanındaki birkaç harfle ve bulduğu anlamla saklar; doğru maddeyi ve cümledeki anlamı "
                 "seçmek için gerekirse baktığın kelimeyi ya da metni iki yanındaki o metinle birlikte bir yapay zekâ "
                 "hizmetine sorar. Yapay zekâ yalnız doğru maddeyi bulmaya yarar; anlam yazmaz, gösterilen metin "
                 "sözlüğün kendisidir. Sözlükte ararken yazdığın harfler ve sözlüğe sorduğun soru (bir TDV maddesinin içinde "
                 "sorduysan o maddenin kimliğiyle birlikte) sözlük sunucusuna gider. Sunucu soruyu, cevabın yazılı olduğu yeri bulması için yapay zekâ "
                 "hizmetine sorar; sorunun metnini saklamaz. Sözlük sunucusu bulduğu maddenin kaynak sayfasını (TDV ya da Lügatim) bir kez "
                 "açar; bu ziyarette senden bir bilgi gitmez.\n"
                 "• Eşitleme açıkken sorumluna: okuma ormanın, okuma planlarının durumu, kitap başına günlük okuma "
                 "sürelerin ve \"Notlarımı sorumlumla paylaş\" açıksa kitap notların, vurguların, kelime notların ve "
                 "favori kelimelerin (sorumlunun anahtarıyla şifreli; yalnız sorumlun açabilir)\n"
                 "• \"Şu an okuduğum kitabı paylaş\"ı açarsan sorumluna: o an okuduğun kitap, kaç dakikadır okuduğun "
                 "ve günün hangi saatlerinde okuduğun\n"
                 "• Ayrıca sorulur, yalnız sen açarsan: hangi sayfayı ne kadar okuduğun, baktığın her TDV kelimesinde ne "
                 "kadar durduğun (şifreli; yalnız sorumlun okur) ve programın hata özetleri"_s);
        // Spec §6: "… raporlar göndermez" cümlesinin yerine Takip raporu cümlesi (birebir); sonra Ruling 11b'nin
        // zamanlaması (rapor yalnız eşitleme açıkken; canlı durum okurken 2 dakikada bir).
        QCOMPARE(PaylasimOnayiMetinleri::RAPOR,
                 u"Bu bilgisayar da telefon gibi okuma ormanını, okuma planlarının durumunu ve okuma sürelerini "
                 "sorumluna gönderir; not paylaşımı açıksa notlarını da (sorumlunun anahtarıyla şifreli). Şu an "
                 "okuduğun kitap yalnız canlı paylaşımı açarsan gider."_s);
        QVERIFY(!PaylasimOnayiMetinleri::NE_ZAMAN.contains(u"göndermez"_s));
        // Android forest_consent_when'in hayırhah cümlesi birebir: sorumlu bildirilen her şeyi (notlar hariç) bir
        // arkadaşına salt okunur gösterebilir.
        QCOMPARE(PaylasimOnayiMetinleri::HAYIRHAH,
                 u"Sorumlun, bu bilgileri (notlar hariç) bir arkadaşına \"hayırhah\" olarak salt okunur gösterebilir."_s);
        QVERIFY(androidDizesi(u"forest_consent_when"_s).contains(PaylasimOnayiMetinleri::HAYIRHAH));
        QCOMPARE(PaylasimOnayiMetinleri::NE_ZAMAN,
                 PaylasimOnayiMetinleri::RAPOR + u" "_s + PaylasimOnayiMetinleri::HAYIRHAH
                 + u" Ormanın telefonundakiyle aynı kalsın diye bunlar yalnız cihazlar arasında eşitleme açıkken "
                   "gider: açılışta, bir kitabı açınca ve kapatınca, uygulama açıkken 5 dakikada bir ve uygulamayı "
                   "kapatırken. Canlı paylaşım açıksa okuduğun kitap, okurken 2 dakikada bir ve okumayı bırakınca "
                   "gider. Bunların dışında, eşitlemeyi açmadıkça okuma grubunun sunucusuna okuma verin gitmez; yalnız "
                   "sorumlunun bu bilgisayara atadığı okuma planları açılışta, uygulama "
                 "açıkken 5 dakikada bir ve Plan ekranını açınca sorulur (istekle yalnız bu bilgisayarın bağlantı kimliği gider); sözlük "
                 "sunucusuna yalnız bir kelimeye ya da seçtiğin kısa bir metne baktığında o metin, bir sözlük maddesini "
                 "açınca o maddenin kimliği, sözlükte ararken yazdığın harfler ve soru sorunca o soru gider; okurken "
                 "bağlantıyı denetlemek için 20 saniyede bir içi boş bir yoklama yapılır. "
                 "Eşitlemeyi açarsan uygulama açıkken eşitler: açılışta, 30 saniyede bir, bir değişiklikten birkaç "
                 "saniye sonra, bir kitabı kapattığında, uygulamayı kapatırken ve ağ geri gelince. Uygulama "
                 "kapalıyken hiçbir şey gitmez. Bağlantı şifrelidir; aynı kayıt iki cihazda değiştiyse en son "
                 "değişen geçerli olur. Eşitlemeyi, not paylaşımını ve canlı paylaşımı Ayarlar › Eşitleme'den "
                   "istediğin zaman kapatabilirsin."_s);
        QVERIFY(!PaylasimOnayiMetinleri::NE_ZAMAN.contains(u"açtığında"_s));
        // Masaüstünün göndermediği Android maddeleri (alışkanlıklar, telefona özgü ad/kimlik satırı) yok.
        const QString hepsi = PaylasimOnayiMetinleri::GOVDE + PaylasimOnayiMetinleri::OGELER + PaylasimOnayiMetinleri::NE_ZAMAN;
        for (const QString& yok : {u"günlük hedef"_s, u"alışkanlık"_s, u"hiçbir şey gitmez;"_s})
            QVERIFY2(!hepsi.contains(yok), qPrintable(yok));
        QCOMPARE(hepsi.count(u"hayırhah"_s), 1);
        // Sürüm 2 bildirimi de aynı anlamı taşır: rapor cümlesi, hayırhah. Not paylaşımı orada bir anahtarla seçilir
        // (güncelleyen kurulumda kapalı başlar; final inceleme I2): metin açık başladığını söylemez.
        QVERIFY(HesapOnayiMetinleri::METIN.startsWith(PaylasimOnayiMetinleri::RAPOR + u" "_s
                                                      + PaylasimOnayiMetinleri::HAYIRHAH));
        QVERIFY(!HesapOnayiMetinleri::METIN.contains(u"başlangıçta açık"_s));
        QVERIFY(HesapOnayiMetinleri::METIN.contains(u"Aşağıdaki seçimleri sonra da Ayarlar › Eşitleme'den"_s));
        // Not ve canlı paylaşım ayarları adlarıyla (Ayarlar › Eşitleme'deki anahtarlar) birer kez anılır; plan sorgusu
        // (GET /v1/inbox, /v1/plans) anlatılır.
        QCOMPARE(hepsi.count(u"Notlarımı sorumlumla paylaş"_s), 1);
        QCOMPARE(hepsi.count(u"Şu an okuduğum kitabı paylaş"_s), 1);
        QCOMPARE(PaylasimAyarMetinleri::NOT_ANAHTARI, u"Notlarımı sorumlumla paylaş"_s);
        QCOMPARE(PaylasimAyarMetinleri::CANLI_ANAHTARI, u"Şu an okuduğum kitabı paylaş"_s);
        QVERIFY(PaylasimOnayiMetinleri::NE_ZAMAN.contains(u"5 dakikada bir ve Plan ekranını açınca sorulur"_s));
        // Canlı paylaşım metni: Android'in "Yeni paylaşım onayı" anlamı (o an okunan kitap, okuma saatleri; ilerleme
        // notlar hariç hayırhah olarak gösterilebilir; kapalıyken bunlar gitmez, öbürleri gider).
        QCOMPARE(CanliPaylasimMetinleri::SURUM, 1);
        for (const QString& var : {u"o an bu bilgisayarda okuduğun kitabı"_s, u"günün hangi saatlerinde"_s,
                                   u"ilerlemeni (notların hariç) bir arkadaşına hayırhah olarak gösterebilir"_s,
                                   u"gönderilmez"_s})
            QVERIFY2(CanliPaylasimMetinleri::METIN.contains(var), qPrintable(var));
        QVERIFY(androidDizesi(u"forest_consent_items"_s).contains(u"hangi günlerin ağacı"_s));   // Android'de var
        QCOMPARE(PaylasimOnayiMetinleri::GEREKLI, androidDizesi(u"forest_consent_required"_s));
        QCOMPARE(PaylasimOnayiMetinleri::KABUL, androidDizesi(u"forest_consent_accept"_s));
        QCOMPARE(PaylasimOnayiMetinleri::VAZGEC, androidDizesi(u"forest_consent_decline"_s));
        QCOMPARE(PaylasimOnayiMetinleri::OGELER.count(u'\n'), 6);
        // Sözlük sunucusu cümlesi doğru olmalı (Ruling 12a): genis bağlam 40 karakter (Baglam.cpp GENIS), nabız 20 sn
        // (SozlukNabzi), istek kimlik taşımaz (SozlukIstemci başlık/gövde: yalnız kelime ve bağlam).
        QVERIFY(PaylasimOnayiMetinleri::OGELER.contains(u"40'ar harflik"_s));
        // Sunucunun kaynak sayfasını açması (sozluk-sunucu: TDV / Lügatim ziyareti) da söylenir; ziyarette okurdan
        // bilgi gitmez.
        QVERIFY(PaylasimOnayiMetinleri::OGELER.contains(
            u"Sözlük sunucusu bulduğu maddenin kaynak sayfasını (TDV ya da Lügatim) bir kez açar; bu ziyarette "
            "senden bir bilgi gitmez.\n"_s));
        QVERIFY(PaylasimOnayiMetinleri::NE_ZAMAN.contains(u"20 saniyede bir"_s));
        // Madde açılışı (büyük pencere; Kelimeler ekranından da) maddenin kimliğini sözlük sunucusuna gönderir
        // (SozlukIstemci GET /v1/tdv/<slug>, /v1/kubbealti/<id>); "Listeden çıkar" (tdv_gizli) eşitlenir.
        QVERIFY(PaylasimOnayiMetinleri::OGELER.contains(u"o maddenin kimliği sözlük sunucusuna gider"_s));
        QVERIFY(PaylasimOnayiMetinleri::OGELER.contains(u"listeden çıkardığın maddeler"_s));
        // Sözlük maddesi (tek başına da gösterilir: eski kurulumlara bir kerelik sözlük bildirimi) OGELER'in bir maddesi.
        QVERIFY(PaylasimOnayiMetinleri::OGELER.split(u'\n').contains(u"• "_s + PaylasimOnayiMetinleri::SOZLUK_MADDESI));
        // Yapay zekânın sözlükteki yeri (tasarım 2026-12-24 §5): sade söylenir, onunla onay sürümü yükselmedi.
        QVERIFY(PaylasimOnayiMetinleri::SOZLUK_MADDESI.contains(
            u"Yapay zekâ yalnız doğru maddeyi bulmaya yarar; anlam yazmaz, gösterilen metin sözlüğün kendisidir."_s));
        // Elle arama ve TDV'de soru (tasarım 2027-01-01 §5): yeni giden bilgi, sürüm 2. Maddesiz soru (tasarım 2027-01-02): sürüm 3.
        QCOMPARE(SozlukOnayiMetinleri::SURUM, 3);
        QCOMPARE(SozlukOnayiMetinleri::GIRIS,
                 u"Sözlükte giden bilgiler değişti. Sözlüğü kullandığında bu bilgisayardan yalnız şunlar gider:"_s);
        // P11: iki istemcide birebir (Android EsitlemeMetinleri.ONAY_METNI); "okuduğun bölümler" eklendi.
        QCOMPARE(EsitlemeOnayiMetinleri::METIN,
                 u"Okuma verilerin (notlar, vurgular, kelimeler, okuduğun bölümler, kaldığın yerler, ayarlar) "
                 "cihazların arasında eşitlenmek için sunucuda saklanacak."_s);
        QCOMPARE(CikisMetinleri::metin(0), u"Bu cihazdaki kitapların ve okuma verilerin yerinde kalır; yeniden "
                                           "bağlanmak için Orman Takip'ten yeni kod gerekir."_s);
        QCOMPARE(CikisMetinleri::metin(3), CikisMetinleri::metin(0)
                 + u" Gönderilmemiş 3 değişiklik var; aynı hesaba yeniden bağlanıp eşitlemeyi açınca gönderilir, "
                   "ama bağlı değilken sildiklerin geri gelebilir."_s);
    }

    // ---- Sırlar ----

    void anahtar_zinciri_yoksa_dosyaya_duser()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"alt/sirlar.json"_s);
        std::unique_ptr<SirDeposu> s = sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false));
        QCOMPARE(s->tur(), SirTuru::Dosya);
        QVERIFY(s->yaz(u"cihaz-tokeni"_s, "tok-gizli"));
        QVERIFY(s->yaz(u"okuyucu-anahtari"_s, QByteArray("\x00\x01\xff ikili", 10)));
        const QFile::Permissions izin = QFile::permissions(yol)
            & (QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::WriteGroup
               | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther);
        QCOMPARE(izin, QFile::ReadOwner | QFile::WriteOwner);
        // Yeni bir örnek aynı dosyadan okur; ikili değer bozulmaz.
        DosyaSirDeposu yeniden(yol);
        QCOMPARE(yeniden.oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-gizli"));
        QCOMPARE(yeniden.oku(u"okuyucu-anahtari"_s).value_or(QByteArray()), QByteArray("\x00\x01\xff ikili", 10));
        QVERIFY(!yeniden.oku(u"yok"_s).has_value());
        QVERIFY(yeniden.sil(u"cihaz-tokeni"_s));
        QVERIFY(yeniden.sil(u"cihaz-tokeni"_s));   // yoktu: yine true
        QVERIFY(!DosyaSirDeposu(yol).oku(u"cihaz-tokeni"_s).has_value());
        // Gevşek izinli var olan dosya ilk yazımda 0600'e çekilir.
        QFile::setPermissions(yol, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        QVERIFY(yeniden.yaz(u"a"_s, "b"));
        QCOMPARE(QFile::permissions(yol) & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        // Anahtar zinciri yoksa (verilmediyse) de dosya.
        QVERIFY(dynamic_cast<DosyaSirDeposu*>(sirDeposuSec(yol).get()));
    }

    void anahtar_zinciri_calisirsa_dosyadakiler_tasinir()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        QVERIFY(DosyaSirDeposu(yol).yaz(u"cihaz-tokeni"_s, "tok-eski"));
        QHash<QString, QByteArray> zincir;
        std::unique_ptr<SirDeposu> s = sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(true, &zincir));
        QCOMPARE(s->tur(), SirTuru::AnahtarZinciri);
        QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-eski"));
        QCOMPARE(zincir.keys(), QStringList{u"cihaz-tokeni"_s});   // yoklama kendini siler
        QVERIFY(!QFile::exists(yol));              // düz dosya kalmaz
    }

    // Mac 0.3.0: açılışta veri ve Anytype iş parçacıkları depoyu aynı anda seçer. Biri ötekinin yoklama değerini okursa
    // çalışan anahtar zincirini yok sayar; Anytype'ın 12 kelimesi yalnız bellekte kalır ve her açılışta yeniden istenir.
    void ayni_anda_iki_secim_ikisi_de_anahtar_zinciri()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        QVERIFY(DosyaSirDeposu(yol).yaz(u"cihaz-tokeni"_s, "tok-eski"));
        OrtakZincir ortak;
        const auto s = ayniAndaSec(yol, ortak);
        QCOMPARE(s[0]->tur(), SirTuru::AnahtarZinciri);
        QCOMPARE(s[1]->tur(), SirTuru::AnahtarZinciri);
        // Dosyadaki sır taşındı, yoklamalardan iz kalmadı.
        QCOMPARE(ortak.kayit, (QHash<QString, QByteArray>{{u"cihaz-tokeni"_s, "tok-eski"}}));
        QVERIFY(!QFile::exists(yol));
        // Seçimler iç içe girmez: önce birinin yaz/oku/sil'i, sonra ötekinin.
        const int ilk = ortak.yoklamaIslemleri.value(0);
        QCOMPARE(ortak.yoklamaIslemleri, (QList<int>{ilk, ilk, ilk, 1 - ilk, 1 - ilk, 1 - ilk}));
        // Süreç içi sıra ikinci bir Okur sürecini kapsamaz: yoklama adı her seçimde başkadır.
        QCOMPARE(ortak.yoklamaAdlari.size(), 2);
        QVERIFY(ortak.yoklamaAdlari[0] != ortak.yoklamaAdlari[1]);
    }

    // Ret ya da zaman aşımı, o sırada bekleyen seçim için de geçerlidir: okura ikinci kez sorulmaz, bekleyen (kapanışta
    // beklenen veri iş parçacığı olabilir) kendi süresini baştan harcamaz. Sonraki bir seçim yeniden yoklar.
    void bekleyen_secim_reddi_paylasir()
    {
        for (const SirHatasi h : {SirHatasi::Reddedildi, SirHatasi::ZamanAsimi}) {
            QTemporaryDir dizin;
            const QString yol = dizin.filePath(u"sirlar.json"_s);
            OrtakZincir ortak;
            ortak.red = h;
            const auto s = ayniAndaSec(yol, ortak);
            QCOMPARE(s[0]->tur(), SirTuru::Oturum);
            QCOMPARE(s[1]->tur(), SirTuru::Oturum);
            QCOMPARE(ortak.yoklamaAdlari.size(), 1);
            ortak.red = SirHatasi::Yok;
            QCOMPARE(sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 2))->tur(), SirTuru::AnahtarZinciri);
        }
    }

    // Mac 0.3.0'ın yarışı sırları iki yere bölmüştür: yeni sürümün ilk açılışında hepsi anahtar zincirinde toplanır. Aynı ad
    // iki yerdeyse dosyadaki yenidir: sır dosyaya ancak anahtar zinciri seçilemeyen bir açılışta yazılır, seçilen ilk açılışta
    // da oradan silinir; zincirdeki o yazımdan önceden kalmıştır (yeniden bağlanınca sunucu eski token'ı düşürür).
    void bolunmus_sirlar_ilk_acilista_birlesir()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        OrtakZincir ortak;
        ortak.kayit = {{u"cihaz-tokeni"_s, "tok-eski"}, {u"anytype-ifadesi.x"_s, "kelimeler"}};
        QVERIFY(DosyaSirDeposu(yol).yaz(u"cihaz-tokeni"_s, "tok-yeni"));
        QVERIFY(DosyaSirDeposu(yol).yaz(u"anytype-api-anahtari.x"_s, "api"));
        for (int acilis = 0; acilis < 3; ++acilis) {
            ortak.yoklamaAdlari.clear();
            const auto s = ayniAndaSec(yol, ortak);
            for (const auto& d : s) {
                QCOMPARE(d->tur(), SirTuru::AnahtarZinciri);
                QCOMPARE(d->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-yeni"));
                QCOMPARE(d->oku(u"anytype-ifadesi.x"_s).value_or(QByteArray()), QByteArray("kelimeler"));
                QCOMPARE(d->oku(u"anytype-api-anahtari.x"_s).value_or(QByteArray()), QByteArray("api"));
            }
            QVERIFY(!QFile::exists(yol));
            QCOMPARE(ortak.kayit.size(), 3);
        }
    }

    // Taşınamayan sır dosyada kalır ve oradan okunur. Aynı ad sonradan anahtar zincirine yazılırsa ya da silinirse dosyadaki
    // de kalkar: sonraki açılış bayat değeri yeninin üstüne taşıyamaz.
    void yarim_tasima_yeni_degeri_ezmez()
    {
        for (const bool sil : {false, true}) {
            QTemporaryDir dizin;
            const QString yol = dizin.filePath(u"sirlar.json"_s);
            OrtakZincir ortak;
            ortak.yoklamaAdlari = {u"-"_s, u"-"_s};   // tek iş parçacığı: buluşma beklenmez
            ortak.yazilamayan = u"cihaz-tokeni"_s;
            QVERIFY(DosyaSirDeposu(yol).yaz(u"cihaz-tokeni"_s, "tok-1"));
            {
                const auto s = sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0));
                QCOMPARE(s->tur(), SirTuru::AnahtarZinciri);
                QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-1"));
                QVERIFY(!s->yaz(u"cihaz-tokeni"_s, "tok-2"));   // yazılamadı: eldeki durur
                QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-1"));
                ortak.yazilamayan.clear();
                QVERIFY(s->yaz(u"cihaz-tokeni"_s, "tok-2"));
                QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-2"));
                if (sil)
                    QVERIFY(s->sil(u"cihaz-tokeni"_s));
            }
            const auto s = sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0));
            QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), sil ? QByteArray() : QByteArray("tok-2"));
        }
    }

    // Yoklaması bir açılışta başarısız olan zincirdeki sırlar "yok" sayılmaz: hesap bağlı kalır, 12 kelime istenmez, ikisi de
    // zincirde durur. O açılışta yazılan token sonrakinde geçerlidir; silinen sır geri gelmez.
    void zincir_secilemeyen_acilista_sirlar_kaybolmaz()
    {
        const QString ifade = u"anytype-ifadesi"_s;
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        OrtakZincir ortak;
        ortak.yoklamaAdlari = {u"-"_s, u"-"_s};
        const auto ac = [&](SirHatasi h) {
            ortak.red = h;
            return BellekteTutanSirDeposu(sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0)), {ifade});
        };
        const auto tok = [](SirDeposu& s) { return s.oku(u"cihaz-tokeni"_s).value_or(QByteArray()); };
        const auto kelime = [&](SirDeposu& s) { return s.oku(ifade).value_or(QByteArray()); };
        {
            auto s = ac(SirHatasi::Yok);
            QVERIFY(s.yaz(u"cihaz-tokeni"_s, "tok-1") && s.yaz(ifade, "kelimeler"));
        }
        for (const SirHatasi h : {SirHatasi::Diger, SirHatasi::Yok, SirHatasi::ZamanAsimi, SirHatasi::Diger, SirHatasi::Yok}) {
            auto s = ac(h);
            QCOMPARE(s.tur(), h == SirHatasi::Yok ? SirTuru::AnahtarZinciri
                              : h == SirHatasi::Diger ? SirTuru::Dosya : SirTuru::Oturum);
            if (h == SirHatasi::ZamanAsimi) {   // yanıtsız yoklamanın ardından süre bir daha harcanmaz; biraz sonra bakılır
                QCOMPARE(tok(s), QByteArray());
                QCOMPARE(s.sonHata(), SirHatasi::ZamanAsimi);
            }
            QTRY_COMPARE_WITH_TIMEOUT(tok(s), QByteArray("tok-1"), 6000);
            QCOMPARE(kelime(s), QByteArray("kelimeler"));
            QCOMPARE(kelime(s), QByteArray("kelimeler"));
            QCOMPARE(ortak.kayit.value(ifade), QByteArray("kelimeler"));   // okumak zincirden silmez
            QVERIFY(!DosyaSirDeposu(yol).adlar().contains(ifade));         // düz dosyaya da yazmaz
        }
        {
            auto s = ac(SirHatasi::Diger);
            QVERIFY(s.yaz(u"cihaz-tokeni"_s, "tok-2"));
            QCOMPARE(tok(s), QByteArray("tok-2"));
            QVERIFY(s.sil(ifade));   // Anytype'tan çıkış
            QCOMPARE(kelime(s), QByteArray());
        }
        {
            auto s = ac(SirHatasi::Yok);
            QCOMPARE(tok(s), QByteArray("tok-2"));
            QCOMPARE(kelime(s), QByteArray());
        }
        // Okur reddettiyse zincire bir daha dokunulmaz (yeni bir izin penceresi açılmasın); sırlar yerinde kalır.
        ortak.okuma = 0;
        auto s = ac(SirHatasi::Reddedildi);
        QCOMPARE(tok(s), QByteArray());
        QCOMPARE(ortak.okuma, 0);
        QCOMPARE(ortak.kayit.value(u"cihaz-tokeni"_s), QByteArray("tok-2"));
    }

    // İnceleme 1 (b4ed68a5): anahtar zincirinden silinemeyen sır için sil() false döner; adı saklanır, sonraki açılışta silinir.
    // Arada yeniden girilen değer silinmez.
    void silinemeyen_sir_geri_gelmez()
    {
        const QString ad = u"anytype-ifadesi.x"_s;
        for (const bool yenidenGirildi : {false, true}) {
            for (const SirHatasi h : {SirHatasi::Reddedildi, SirHatasi::ZamanAsimi, SirHatasi::Diger, SirHatasi::Yok}) {
                QTemporaryDir dizin;
                const QString yol = dizin.filePath(u"sirlar.json"_s);
                OrtakZincir ortak;
                ortak.yoklamaAdlari = {u"-"_s, u"-"_s};
                const auto ac = [&] { return sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0)); };
                QVERIFY(ac()->yaz(ad, "eski"));
                ortak.red = h;   // Yok: zincir seçilir ama silme başarısız
                ortak.silmeHatasi = h == SirHatasi::Yok ? SirHatasi::Diger : h;
                {
                    const auto s = ac();
                    QVERIFY(!s->sil(ad));
                    QVERIFY(!s->oku(ad).has_value());
                    QCOMPARE(s->sonHata(), SirHatasi::Yok);   // silindi: "okunamadı" değil
                    QCOMPARE(ac()->oku(ad), std::nullopt);    // zincir hâlâ silemiyorken de
                }
                ortak.silmeHatasi = SirHatasi::Yok;
                if (yenidenGirildi) {
                    QVERIFY(ac()->yaz(ad, "yeni"));   // h Yok/değil: zincire ya da düz depoya
                    if (h == SirHatasi::Reddedildi || h == SirHatasi::ZamanAsimi)
                        continue;   // yalnız o oturumun belleğinde
                }
                ortak.red = SirHatasi::Yok;
                for (int acilis = 0; acilis < 2; ++acilis)
                    QCOMPARE(ac()->oku(ad).value_or("yok"), QByteArray(yenidenGirildi ? "yeni" : "yok"));
                QCOMPARE(ortak.kayit.size(), yenidenGirildi ? 1 : 0);
            }
        }
    }

    // İnceleme 3: zincirdeki sırrın okunamaması "yok" sayılmaz, sonra yeniden denenir. Secret Service'i hiç olmayan Linux
    // (yoklama ve okuma Diger; geçici arızadan ayırt edilemez) zinciri hiç kullanmamış kurulumda "sır yok"tur.
    void okunamayan_sir_yok_sayilmaz()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        OrtakZincir ortak;
        ortak.yoklamaAdlari = {u"-"_s, u"-"_s};
        const auto ac = [&](SirHatasi h) {
            ortak.red = ortak.okumaHatasi = ortak.silmeHatasi = h;
            return sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0));
        };
        {
            const auto s = ac(SirHatasi::Diger);   // hizmet hiç yok
            QCOMPARE(s->tur(), SirTuru::Dosya);
            QVERIFY(!s->oku(u"a"_s).has_value());
            QCOMPARE(s->sonHata(), SirHatasi::Yok);
            QVERIFY(s->sil(u"a"_s));
            QCOMPARE(s->sonHata(), SirHatasi::Yok);
        }
        // 0.3.0'dan güncellenen kurulum: zincir daha seçilmedi ama içinde sırrımız okundu; silinemezse artık söylenir.
        ortak.kayit.insert(u"a"_s, "0");
        {
            const auto s = ac(SirHatasi::Diger);
            ortak.okumaHatasi = SirHatasi::Yok;
            QCOMPARE(s->oku(u"a"_s).value_or("yok"), QByteArray("0"));
            QVERIFY(!s->sil(u"a"_s));
        }
        QVERIFY(ac(SirHatasi::Yok)->yaz(u"a"_s, "1"));
        for (const SirHatasi h : {SirHatasi::Diger, SirHatasi::ZamanAsimi, SirHatasi::Reddedildi}) {
            const auto s = ac(h);
            QVERIFY(!s->oku(u"a"_s).has_value());
            QCOMPARE(s->sonHata(), h);
            ortak.okumaHatasi = SirHatasi::Yok;
            if (h == SirHatasi::Reddedildi) {   // kendiliğinden değil, okur isteyince
                QVERIFY(!s->oku(u"a"_s).has_value());
                s->reddiUnut();
            }
            QTRY_COMPARE_WITH_TIMEOUT(s->oku(u"a"_s).value_or("yok"), QByteArray("1"), 6000);
            QCOMPARE(s->sonHata(), SirHatasi::Yok);
            QVERIFY(!s->oku(u"b"_s).has_value());   // gerçekten yok
            QCOMPARE(s->sonHata(), SirHatasi::Yok);
        }
    }

    // Taşıma sürerken dosyaya yazılan yeni değer silinmez.
    void tasima_sirasinda_yazilan_deger_kalir()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        DosyaSirDeposu dosya(yol);
        QVERIFY(dosya.yaz(u"cihaz-tokeni"_s, "tok-1"));
        OrtakZincir ortak;
        ortak.yoklamaAdlari = {u"-"_s, u"-"_s};
        ortak.okuyunca = [&](const QString&) {
            ortak.okuyunca = {};
            dosya.yaz(u"cihaz-tokeni"_s, "tok-2");
        };
        for (int acilis = 0; acilis < 2; ++acilis) {
            const auto s = sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0));
            QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok-2"));
        }
    }

    // ---- Güncellemeden sonra macOS izin penceresi (yeni imza, eski kayıtlar) ----

    // Geç gelen yanıt boşa gitmez: bekleyen okumaya katılınır, kayıt başına tek pencere açılır, izinle okunan yeniden sorulmaz.
    void izin_penceresi_kayit_basina_bir()
    {
        SahteMac mac;
        mac.koy(u"a"_s, "1", true);
        mac.koy(u"b"_s, "2", true);
        AnahtarZinciriDeposu z(u"Sınama"_s, 60);
        const auto beklemede = [&](const QString& ad) { return !z.oku(ad) && z.sonHata() == SirHatasi::ZamanAsimi; };
        QVERIFY(beklemede(u"a"_s));
        QElapsedTimer t;
        t.start();
        AnahtarZinciriDeposu uzun(u"Sınama"_s, 5000);   // pencere açıkken yeni bir okuma ayrıca süre harcamaz
        QVERIFY(!uzun.oku(u"b"_s).has_value());
        for (int i = 0; i < 5; ++i)
            QVERIFY(beklemede(u"a"_s) && beklemede(u"b"_s));
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(mac.pencere(), 1);
        mac.yanitla(SahteMac::IzinVer);   // "Always Allow" değil
        QCOMPARE(z.oku(u"a"_s).value_or(QByteArray()), QByteArray("1"));
        QCOMPARE(z.oku(u"a"_s).value_or(QByteArray()), QByteArray("1"));
        QCOMPARE(mac.pencere(), 2);   // b'ninki
        mac.yanitla(SahteMac::Reddet);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(!z.oku(u"b"_s).has_value());
            QCOMPARE(z.sonHata(), SirHatasi::Reddedildi);
        }
        QCOMPARE(mac.pencere(), 2);
        z.reddiUnut();   // okur "Yeniden dene"ye bastı
        QVERIFY(!z.oku(u"b"_s).has_value());
        QCOMPARE(mac.pencere(), 3);
        mac.yanitla(SahteMac::HepIzinVer);
        QCOMPARE(z.oku(u"b"_s).value_or(QByteArray()), QByteArray("2"));
        // Kendi yazdığımız ve sildiğimiz değer eski okumadan gelmez.
        QVERIFY(z.yaz(u"b"_s, "3"));
        QCOMPARE(z.oku(u"b"_s).value_or(QByteArray()), QByteArray("3"));
        QVERIFY(z.sil(u"b"_s));
        QVERIFY(!z.oku(u"b"_s).has_value());
        QCOMPARE(z.sonHata(), SirHatasi::Yok);
    }

    // Süresi aşılan yazımın arkasından yalnız yoklama silinir: gerçek bir sırrın kaydı (okur reddetse de) yerinde kalır.
    void suresi_asan_yazim_var_olan_kaydi_silmez()
    {
        for (const auto yanit : {SahteMac::Reddet, SahteMac::IzinVer}) {
            SahteMac mac;
            mac.koy(u"cihaz-tokeni"_s, "iyi", true);
            mac.koy(u"okuyucu-anahtari"_s, "ozel");
            AnahtarZinciriDeposu z(u"Sınama"_s, 60);
            QVERIFY(!z.yaz(u"cihaz-tokeni"_s, "yeni"));
            QCOMPARE(z.sonHata(), SirHatasi::ZamanAsimi);
            QVERIFY(!z.yaz(u"okuyucu-anahtari"_s, "yeni"));   // pencere açıkken: başlatılmaz, sonradan da yazılmaz
            QCOMPARE(z.sonHata(), SirHatasi::ZamanAsimi);
            mac.yanitla(yanit);
            QCOMPARE(mac.deger(u"cihaz-tokeni"_s), QByteArray(yanit == SahteMac::Reddet ? "iyi" : "yeni"));
            QCOMPARE(mac.deger(u"okuyucu-anahtari"_s), QByteArray("ozel"));
        }
        QTemporaryDir dizin;
        SahteMac mac(true);
        QCOMPARE(macSec(dizin.filePath(u"sirlar.json"_s))->tur(), SirTuru::Oturum);
        mac.tikaniklikAc();
        QCOMPARE(mac.adlar(), QStringList());   // yoklama geride kalmaz
    }

    // Bir hizmetin izin penceresi açıkken öteki hizmetin seçimi zinciri "yanıtsız" sayıp oturuma düşmez.
    void pencere_acikken_oteki_secim_zincirde_kalir()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        SahteMac mac;
        mac.koy(u"anytype-ifadesi"_s, "kelimeler", true);
        mac.koy(u"cihaz-tokeni"_s, "tok", true);
        const auto anytype = macSec(yol);
        QVERIFY(!anytype->oku(u"anytype-ifadesi"_s).has_value());
        const auto veri = macSec(yol);
        QCOMPARE(veri->tur(), SirTuru::AnahtarZinciri);
        QVERIFY(!veri->oku(u"cihaz-tokeni"_s).has_value());
        QCOMPARE(veri->sonHata(), SirHatasi::ZamanAsimi);
        mac.yanitla(SahteMac::IzinVer);
        mac.yanitla(SahteMac::IzinVer);
        QCOMPARE(anytype->oku(u"anytype-ifadesi"_s).value_or(QByteArray()), QByteArray("kelimeler"));
        QCOMPARE(veri->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok"));
        QCOMPARE(mac.pencere(), 2);
    }

    // Uçtan uca: okur izin penceresini geç yanıtlar. Bağlan ekranı açılmaz, izin gelince hesap kendiliğinden bağlanır; reddederse
    // Bağlan ekranı nedenini söyler, zincirdeki token durur, pencere yinelenmez.
    void gec_izin_verilince_hesap_kendiliginden_baglanir()
    {
        for (const bool izin : {true, false}) {
            Ortam o;
            const QString& TOKEN = HesapDeposu::TOKEN;
            QByteArray token;
            {
                o.baslat();
                QVERIFY(baglanVeEsitle(o));
                o.durdur();
                DosyaSirDeposu d(o.sirYolu());
                token = d.oku(TOKEN).value();
                QFile::remove(o.sirYolu());
            }
            SahteMac mac;
            mac.koy(TOKEN, token, true);
            o.sirUretici = [](const QString& yol) { return macSec(yol, 200); };
            o.baslat();
            BaglanDenetleyici d;
            QStringList kapilar;
            connect(&d, &BaglanDenetleyici::kapiDegisti, &d, [&] { kapilar.append(d.kapi()); });
            QVERIFY(o.hazir());
            QTRY_COMPARE(d.kapi(), u"uygulama"_s);
            QVERIFY(!o.vekil->hesapBilgisi().bagli);
            QVERIFY(o.vekil->hesapBilgisi().kimlikBekleniyor);
            QTest::qWait(6000);   // en az bir yeniden deneme
            QCOMPARE(d.kapi(), u"uygulama"_s);
            QCOMPARE(mac.pencere(), 1);
            const auto cekmeler = o.esitleme.cagrilar().size();
            mac.yanitla(izin ? SahteMac::IzinVer : SahteMac::Reddet);
            if (izin) {
                QTRY_VERIFY_WITH_TIMEOUT(o.vekil->hesapBilgisi().bagli, 8000);
                QVERIFY(!o.vekil->hesapBilgisi().kimlikBekleniyor);
                QTRY_VERIFY(o.esitleme.cagrilar().size() > cekmeler);   // eşitleme beklemeden sürer
                QVERIFY(!kapilar.contains(u"baglan"_s));
            } else {
                QTRY_COMPARE_WITH_TIMEOUT(d.kapi(), u"baglan"_s, 8000);
                QCOMPARE(d.bilgi(), BaglanMetinleri::KIMLIK_OKUNAMADI);
                QTest::qWait(6000);
                QCOMPARE(mac.pencere(), 1);
            }
            QCOMPARE(mac.deger(TOKEN), token);
        }
    }

    // Yeniden inceleme 1: token'ın yanıtı beklenirken "ilk çekme bitti" denmez (Anytype yazma kapısı açılırdı). İzin gelince
    // çekmeden sonra, ret gelince ya da çıkılınca bağlı olmayan kurulumdaki gibi açılır.
    void token_beklenirken_ilk_cekme_bitmis_sayilmaz()
    {
        for (const int yol : {0, 1, 2}) {   // izin, ret, çıkış
            Ortam o;
            o.baslat();
            QVERIFY(baglanVeEsitle(o));
            o.durdur();
            const QByteArray token = DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::TOKEN).value();
            QFile::remove(o.sirYolu());
            SahteMac mac;
            mac.koy(HesapDeposu::TOKEN, token, true);
            o.sirUretici = [](const QString& y) { return macSec(y, 200); };
            o.baslat();
            QVERIFY(o.hazir());
            QTRY_VERIFY(o.vekil->hesapBilgisi().kimlikBekleniyor);
            const auto cekmeler = o.esitleme.cagrilar().size();
            o.vekil->esitle(u"acilis"_s);
            QTest::qWait(500);
            QCOMPARE(o.vekil->sunucuCekmesi(), 0);
            QCOMPARE(o.esitleme.cagrilar().size(), cekmeler);
            if (yol == 2)
                o.vekil->cikisYap();
            else
                mac.yanitla(yol == 0 ? SahteMac::HepIzinVer : SahteMac::Reddet);
            QTRY_COMPARE_WITH_TIMEOUT(o.vekil->sunucuCekmesi(), 1, 8000);
            QCOMPARE(o.esitleme.cagrilar().size() > cekmeler, yol == 0);
            QCOMPARE(o.vekil->hesapBilgisi().bagli, yol == 0);
        }
    }

    // Yeniden inceleme 2: pencere açıkken yazılamayan 12 kelime bellekte kalır, pencere kapanınca yazılır; kendi penceresinde
    // süresi aşan yazım yeniden denenince ikinci pencere açmaz.
    void yazilamayan_ifade_bellekte_kalir()
    {
        const QString IFADE = u"anytype-ifadesi.x"_s, API = u"anytype-api-anahtari.x"_s;
        for (const int yol : {0, 1, 2}) {   // önde başka pencere; kendi penceresi: izin, ret
            QTemporaryDir dizin;
            SahteMac mac;
            mac.koy(API, "a", yol == 0);
            mac.koy(IFADE, "eski", yol != 0);
            BellekteTutanSirDeposu s(macSec(dizin.filePath(u"sirlar.json"_s)), {u"anytype-ifadesi"_s});
            if (yol == 0)
                QVERIFY(!s.oku(API));
            QVERIFY(!s.yaz(IFADE, "yeni"));
            QCOMPARE(s.sonHata(), SirHatasi::ZamanAsimi);
            QVERIFY(s.bekleyenVar());
            QCOMPARE(s.oku(IFADE).value_or("yok"), QByteArray("yeni"));
            QVERIFY(!s.bekleyeniYaz());
            QCOMPARE(mac.pencere(), 1);
            mac.yanitla(yol == 2 ? SahteMac::Reddet : SahteMac::HepIzinVer);
            QCOMPARE(s.bekleyeniYaz(), yol != 2);
            QCOMPARE(mac.pencere(), 1);
            QCOMPARE(mac.deger(IFADE), yol == 2 ? QByteArray("eski") : QByteArray("yeni"));
            if (yol == 2)
                QCOMPARE(s.sonHata(), SirHatasi::Reddedildi);
            QCOMPARE(s.bekleyenVar(), yol == 2);
            QCOMPARE(s.oku(IFADE).value_or("yok"), QByteArray("yeni"));
            QVERIFY(s.sil(IFADE));
            QVERIFY(!s.bekleyenVar());
            QVERIFY(!s.oku(IFADE));
        }
    }

    // Yeniden inceleme 3: eski değeri silinemeyen ad taşınınca silinecekler listesinden çıkar; sonraki açılış yeni değeri silmez.
    void tasinan_deger_sonraki_acilista_silinmez()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s), ad = u"cihaz-tokeni"_s;
        OrtakZincir ortak;
        ortak.kayit.insert(ad, "T1");
        ortak.yoklamaAdlari = {u"-"_s, u"-"_s};   // tek iş parçacığı: buluşma beklenmez
        const auto ac = [&](SirHatasi yazma, SirHatasi silme) {
            ortak.red = yazma;
            ortak.silmeHatasi = silme;
            return sirDeposuSec(yol, std::make_unique<OrtakZincirDeposu>(ortak, 0));
        };
        QCOMPARE(ac(SirHatasi::Diger, SirHatasi::Diger)->oku(ad).value_or("yok"), QByteArray("T1"));
        {
            const auto s = ac(SirHatasi::Diger, SirHatasi::Diger);
            QVERIFY(!s->sil(ad));
            QVERIFY(s->yaz(ad, "T2"));
        }
        QCOMPARE(ac(SirHatasi::Yok, SirHatasi::Diger)->oku(ad).value_or("yok"), QByteArray("T2"));
        QCOMPARE(ac(SirHatasi::Yok, SirHatasi::Yok)->oku(ad).value_or("yok"), QByteArray("T2"));
    }

    // İzin penceresi (ya da yanıtsız yoklama) beklerken çıkış takılmaz.
    void pencere_acikken_cikis_takilmaz()
    {
        for (const bool yoklamada : {false, true}) {
            Ortam o;
            o.baslat();
            QVERIFY(baglanVeEsitle(o));
            o.durdur();
            QFile::remove(o.sirYolu());
            SahteMac mac(yoklamada);
            mac.koy(HesapDeposu::TOKEN, "{}", true);
            o.sirUretici = [](const QString& yol) { return macSec(yol, 15000); };
            o.baslat();
            QTRY_VERIFY(yoklamada ? o.vekil->hazir() : mac.pencereAcik());
            QTest::qWait(100);
            QElapsedTimer t;
            t.start();
            AnahtarZinciriDeposu::kapanis(500);   // main.cpp: aboutToQuit
            o.durdur();
            QVERIFY2(t.elapsed() < 4000, qPrintable(QString::number(t.elapsed())));
        }
    }

    // İnceleme 3: okur anahtar zincirine erişimi reddetti ya da yanıt gelmedi → düz dosyaya yazılmaz, sır yalnız bu
    // oturumda (bellekte); önceden dosyada olan okunabilir. Yoklama değeri geride kalmaz.
    void anahtar_zinciri_reddedilirse_yalniz_oturumda()
    {
        for (const SirHatasi h : {SirHatasi::Reddedildi, SirHatasi::ZamanAsimi}) {
            QTemporaryDir dizin;
            const QString yol = dizin.filePath(u"sirlar.json"_s);
            std::unique_ptr<SirDeposu> s = sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false, nullptr, h));
            QCOMPARE(s->tur(), SirTuru::Oturum);
            QVERIFY(s->yaz(u"cihaz-tokeni"_s, "tok"));
            QCOMPARE(s->oku(u"cihaz-tokeni"_s).value_or(QByteArray()), QByteArray("tok"));
            QVERIFY(!QFile::exists(yol));
            QVERIFY(!s->sil(u"cihaz-tokeni"_s));   // zincirde de olabilir, silinemedi
            QVERIFY(!s->oku(u"cihaz-tokeni"_s).has_value());
            // Önceki bir açılışın dosyası okunur (yeni yazım ona gitmez); silme ondan da siler.
            QVERIFY(DosyaSirDeposu(yol).yaz(u"eski"_s, "e"));
            std::unique_ptr<SirDeposu> s2 = sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false, nullptr, h));
            QCOMPARE(s2->oku(u"eski"_s).value_or(QByteArray()), QByteArray("e"));
            QVERIFY(s2->yaz(u"yeni"_s, "y"));
            QVERIFY(!DosyaSirDeposu(yol).oku(u"yeni"_s).has_value());
            QVERIFY(!s2->sil(u"eski"_s));
            QVERIFY(!DosyaSirDeposu(yol).oku(u"eski"_s).has_value());
        }
        // Başka hata (arka uç yok vb.) → 0600 dosya.
        QTemporaryDir dizin;
        QCOMPARE(sirDeposuSec(dizin.filePath(u"s.json"_s), std::make_unique<SahteAnahtarZinciri>(false))->tur(),
                 SirTuru::Dosya);
        // Yazılan ama doğru okunamayan yoklama silinir.
        QHash<QString, QByteArray> zincir;
        auto bozuk = std::make_unique<SahteAnahtarZinciri>(true, &zincir);
        bozuk->okuBozuk = true;
        QCOMPARE(sirDeposuSec(dizin.filePath(u"s.json"_s), std::move(bozuk))->tur(), SirTuru::Dosya);
        QVERIFY(zincir.isEmpty());
    }

    // İnceleme 6: bozuk sirlar.json bir sonraki yazımda öteki sırları sessizce silmez: bozuk dosya yedeklenir (0600).
    void bozuk_sir_dosyasi_yedeklenir()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        const QByteArray bozuk = "{\"cihaz-tokeni\":\"dG9r\", bozuk";
        {
            QFile f(yol);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(bozuk);
        }
        QFile::setPermissions(yol, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        DosyaSirDeposu s(yol);
        QVERIFY(!s.oku(u"cihaz-tokeni"_s).has_value());
        QVERIFY(s.yaz(u"okuyucu-anahtari"_s, "k"));
        QCOMPARE(s.oku(u"okuyucu-anahtari"_s).value_or(QByteArray()), QByteArray("k"));
        const QStringList yedekler = QDir(dizin.path()).entryList({u"sirlar.json.bozuk-*"_s}, QDir::Files);
        QCOMPARE(yedekler.size(), 1);
        QFile y(QDir(dizin.path()).filePath(yedekler.first()));
        QVERIFY(y.open(QIODevice::ReadOnly));
        QCOMPARE(y.readAll(), bozuk);
        QCOMPARE(y.permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther),
                 QFile::Permissions());
        // Geçerli JSON'daki diğer (dize olmayan dahil) girdiler bir yazımda korunur.
        {
            QFile f(yol);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("{\"a\":\"YQ==\",\"tuhaf\":5}");
        }
        QVERIFY(s.yaz(u"b"_s, "b"));
        QCOMPARE(s.oku(u"a"_s).value_or(QByteArray()), QByteArray("a"));
        QFile g(yol);
        QVERIFY(g.open(QIODevice::ReadOnly));
        QVERIFY(g.readAll().contains("\"tuhaf\":5"));
    }

    // Ruling 11b: anahtar zincirine taşınırken bozuk sirlar.json silinmez, yazımdaki gibi yedeklenir (0600).
    void tasimada_bozuk_dosya_yedeklenir()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"sirlar.json"_s);
        const QByteArray bozuk = "{\"cihaz-tokeni\":\"dG9r\", bozuk";
        {
            QFile f(yol);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(bozuk);
        }
        QHash<QString, QByteArray> zincir;
        std::unique_ptr<SirDeposu> s = sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(true, &zincir));
        QCOMPARE(s->tur(), SirTuru::AnahtarZinciri);
        QVERIFY(!QFile::exists(yol));
        const QStringList yedekler = QDir(dizin.path()).entryList({u"sirlar.json.bozuk-*"_s}, QDir::Files);
        QCOMPARE(yedekler.size(), 1);
        QFile y(QDir(dizin.path()).filePath(yedekler.first()));
        QVERIFY(y.open(QIODevice::ReadOnly));
        QCOMPARE(y.readAll(), bozuk);
        QCOMPARE(y.permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther),
                 QFile::Permissions());
    }

    // Ruling 11b: Çıkış bozuk sır dosyası yedeklerini de siler (içlerinde eski token ya da özel anahtar olabilir);
    // anahtar zinciri, dosya ve oturum depolarında. Başka dosyalara dokunulmaz.
    void cikis_bozuk_yedekleri_siler()
    {
        for (int tur = 0; tur < 3; ++tur) {
            QTemporaryDir dizin;
            const QString yol = dizin.filePath(u"sirlar.json"_s);
            for (const QString& ad : {u"sirlar.json.bozuk-1"_s, u"sirlar.json.bozuk-2"_s, u"baska.json"_s,
                                      u"sirlar.jsonx.bozuk-3"_s}) {
                QFile f(dizin.filePath(ad));
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("x");
            }
            std::unique_ptr<SirDeposu> s =
                tur == 0 ? sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(true))
                : tur == 1 ? sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false))
                           : sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false, nullptr,
                                                                                    SirHatasi::Reddedildi));
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            HesapDeposu h(depo, s.get());
            QVERIFY(h.kaydet(Kimlik{QUrl(u"http://s/"_s), u"KK-A"_s, u"tok-A"_s, u"cA"_s, u"KK-A"_s, u"Mac"_s}, 5,
                             OkuyucuAnahtari::uret()));
            h.cikis();
            QVERIFY2(QDir(dizin.path()).entryList({u"sirlar.json.bozuk-*"_s}, QDir::Files).isEmpty(),
                     qPrintable(QString::number(tur)));
            QVERIFY(QFile::exists(dizin.filePath(u"baska.json"_s)));
            QVERIFY(QFile::exists(dizin.filePath(u"sirlar.jsonx.bozuk-3"_s)));
            QVERIFY(!s->oku(HesapDeposu::TOKEN).has_value());
        }
    }

    // Gerçek QtKeychain (bu makinede arka uç olsun olmasın): süresi içinde döner, takılmaz, çökmez.
    void gercek_anahtar_zinciri_takilmaz()
    {
        QElapsedTimer t;
        t.start();
        AnahtarZinciriDeposu z(u"Kelam Okur Sınama"_s, 3000);
        const bool yazildi = z.yaz(u"yoklama-sinama"_s, "x");
        if (yazildi) {
            QCOMPARE(z.oku(u"yoklama-sinama"_s).value_or(QByteArray()), QByteArray("x"));
            QVERIFY(z.sil(u"yoklama-sinama"_s));
        }
        QVERIFY2(t.elapsed() < 3 * 3000 + 2000, qPrintable(QString::number(t.elapsed())));
        qInfo() << "Anahtar zinciri bu makinede" << (yazildi ? "çalışıyor" : "yok");
    }

    // ---- HesapDeposu: yarıda kalan bağlanma ----

    // İnceleme 1: B'ye bağlanırken token yazıldı, özel anahtar yazılamadı ve token silinemedi. Önceki hesabın (A)
    // hesap.* kaydı B'nin token'ıyla eşleşip "A olarak bağlı" görünmemeli (A'nın yerel verisi B'ye eşitlenirdi).
    void yarim_kalan_baglanma_eski_hesabi_yeni_tokenla_eslemez()
    {
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        SahteAnahtarZinciri zincir(true);
        HesapDeposu h(depo, &zincir);
        const OkuyucuAnahtari::Cift a = OkuyucuAnahtari::uret();
        QVERIFY(h.kaydet(Kimlik{QUrl(u"http://s/"_s), u"KK-A"_s, u"tok-A"_s, u"cA"_s, u"KK-A"_s, u"Mac"_s}, 5, a));
        QVERIFY(h.yukle().first.bagli);
        QCOMPARE(h.yukle().second->token, u"tok-A"_s);

        // B: ilk sır (token) yazılır, ikincisi (özel anahtar) yazılamaz, temizlik silmesi de başarısız.
        zincir.yazSiniri = 1;
        zincir.silBozuk = true;
        const OkuyucuAnahtari::Cift b = OkuyucuAnahtari::uret();
        QVERIFY(!h.kaydet(Kimlik{QUrl(u"http://s/"_s), u"KK-B"_s, u"tok-B"_s, u"cB"_s, u"KK-B"_s, u"Mac"_s}, 6, b));
        // Sonraki açılış: bağlı değil; hiçbir hesap B'nin token'ıyla eşleşmez.
        const auto [bilgi, kimlik] = h.yukle();
        QVERIFY(!bilgi.bagli);
        QVERIFY(!kimlik.has_value());
        QVERIFY(bilgi.kullanici != u"KK-A"_s);

        // Aynı durum, temizlik silmesi çalışırken.
        zincir.yazSiniri = -1;
        zincir.silBozuk = false;
        QVERIFY(h.kaydet(Kimlik{QUrl(u"http://s/"_s), u"KK-A"_s, u"tok-A2"_s, u"cA"_s, u"KK-A"_s, u"Mac"_s}, 7, a));
        zincir.yazSiniri = 1;
        QVERIFY(!h.kaydet(Kimlik{QUrl(u"http://s/"_s), u"KK-B"_s, u"tok-B2"_s, u"cB"_s, u"KK-B"_s, u"Mac"_s}, 8, b));
        QVERIFY(!h.yukle().first.bagli);
    }

    // İnceleme 1 (ikinci savunma): token sırrı kendi hesabına bağlıdır; hesap.kullanici başka bir hesabı
    // gösteriyorsa (ör. eski bir sürümün yarım kaydı) kimlik kurulmaz.
    void token_yalniz_kendi_hesabiyla_eslesir()
    {
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        SahteAnahtarZinciri zincir(true);
        HesapDeposu h(depo, &zincir);
        QVERIFY(h.kaydet(Kimlik{QUrl(u"http://s/"_s), u"KK-B"_s, u"tok-B"_s, u"cB"_s, u"KK-B"_s, u"Mac"_s}, 5,
                         OkuyucuAnahtari::uret()));
        QVERIFY(h.yukle().first.bagli);
        depo.durumYaz(HesapDeposu::KULLANICI, u"KK-A"_s);
        const auto [bilgi, kimlik] = h.yukle();
        QVERIFY(!bilgi.bagli);
        QVERIFY(!kimlik.has_value());
        QVERIFY(bilgi.kimlikOkunamadi);
    }

    // ---- Akış, kapı ve hesap değişimi (gerçek veri iş parçacığı) ----

    void kapi_kimlik_yoksa_baglan_ekrani()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::PaylasimOnayi));
        QCOMPARE(d.bilgi(), QString());
        // Vazgeç ekranda tutar; kabul kod adımına geçirir.
        d.paylasimiReddet();
        QCOMPARE(d.adim(), int(BaglanDenetleyici::PaylasimOnayi));
        QCOMPARE(d.bilgi(), u"Bağlanmadan uygulama açılmaz."_s);
        d.paylasimiKabulEt();
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.bilgi(), QString());
        // Biçimsiz kod sunucuya gitmez.
        d.baglan(u"1234"_s);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.hata(), u"8 haneli kodu gir."_s);
        QCOMPARE(o.kayit.istekler().size(), 0);
    }

    // Masaüstü 6 Task 2: kayıt sunucusu yokken (KELAM_SUNUCU da bağlantı dosyası da yok) Bağlan ağa çıkmaz ve Türkçe
    // ileti gösterir; VeriVekili.baglantiVar false. Bağlantı dosyası içe aktarılıp baglantiDegisti yayılınca (adres
    // denetleyici kurulduktan sonra gelse de) aynı denetleyiciyle bağlanılır.
    void baglanti_dosyasi_yokken_baglanma_aga_cikmaz()
    {
        // Ayar deposunun baglanti grubu silinir: yalnız sınamanın kendi ayar dosyasında (doğrudan koşu geliştiricinin
        // gerçek ayarlarını silmesin).
        QVERIFY(qEnvironmentVariableIsSet("KELAM_AYAR_DOSYASI"));
        const QByteArray eskiSunucu = qgetenv("KELAM_SUNUCU");
        const auto geriAl = qScopeGuard([&eskiSunucu] {
            qputenv("KELAM_SUNUCU", eskiSunucu);
            ayarDosyasi()->remove(u"baglanti"_s);
            VeriVekili::ornek()->baglantiYenile();
        });
        qunsetenv("KELAM_SUNUCU");
        ayarDosyasi()->remove(u"baglanti"_s);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        QVERIFY(!o.vekil->baglantiVar());
        QCOMPARE(o.vekil->property("baglantiVar").toBool(), false);
        BaglanDenetleyici d;
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        d.paylasimiKabulEt();
        QSignalSpy kayit(o.vekil, &VeriVekili::kayitBitti);
        d.baglan(o.kayit.bekleyenEkle(u"KK-0001"_s, u"MacBook"_s));
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.hata(), BaglanMetinleri::BAGLANTI_DOSYASI_YOK);
        // Kısa devre eşzamanlıdır: istek veri iş parçacığına hiç kuyruklanmaz.
        QCOMPARE(o.kayit.istekler().size(), 0);
        QCOMPARE(kayit.size(), 0);

        // İçe aktarma (Task 3'ün giriş noktası da aynısını yapar): kaydet, sonra baglantiYenile.
        QSignalSpy degisti(o.vekil, &VeriVekili::baglantiDegisti);
        baglantiDosyasi::kaydet(*ayarDosyasi(),
                                {o.kayit.adres(), QUrl(u"http://127.0.0.1:9/"_s),
                                 OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::uret().acikNokta)});
        o.vekil->baglantiYenile();
        QCOMPARE(degisti.size(), 1);
        QVERIFY(o.vekil->baglantiVar());
        QCOMPARE(d.hata(), QString());   // eski "bağlantı dosyası yok" iletisi kalkar
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        QCOMPARE(o.kayit.istekler().size(), 1);
    }

    // Masaüstü 6 Task 3: içe aktarma giriş noktası (VeriVekili::baglantiIceAktar) gerçek veri iş parçacığıyla. Eski
    // sürümle bağlanmış, eşitlemesi açık hesap; yeni sürümde ne KELAM_SUNUCU ne bağlantı dosyası var. Hesabın sunucusunu
    // taşıyan dosya içe aktarılınca dosya kaydedilir, baglantiDegisti yayılır ve baglantiYenile'nin istediği eşitleme
    // döngüsü sunucuya gider (30 sn'lik tik beklenmez). Sunucu aynı: uyarı yok.
    void baglanti_dosyasi_ice_aktarilinca_esitleme_gider()
    {
        QVERIFY(qEnvironmentVariableIsSet("KELAM_AYAR_DOSYASI"));
        const QByteArray eskiSunucu = qgetenv("KELAM_SUNUCU");
        const auto geriAl = qScopeGuard([&eskiSunucu] {
            qputenv("KELAM_SUNUCU", eskiSunucu);
            ayarDosyasi()->remove(u"baglanti"_s);
            VeriVekili::ornek()->baglantiYenile();
        });
        ayarDosyasi()->remove(u"baglanti"_s);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        QVERIFY(baglanVeEsitle(o));
        qunsetenv("KELAM_SUNUCU");
        QVERIFY(!o.vekil->baglantiVar());

        const qsizetype once = o.esitleme.cagrilar().size();
        QSignalSpy degisti(o.vekil, &VeriVekili::baglantiDegisti);
        QSignalSpy sunucuDegisti(o.vekil, &VeriVekili::baglantiSunucuDegisti);
        const QString yol = baglantiDosyasiYaz(o.dizin.filePath(u"okur-baglanti.json"_s), o.kayit.adres());
        QCOMPARE(o.vekil->baglantiIceAktar(QUrl::fromLocalFile(yol)), QString());
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(sunucuDegisti.size(), 0);
        QVERIFY(o.vekil->baglantiVar());
        QCOMPARE(baglantiDosyasi::etkin().value_or(baglantiDosyasi::Bilgi{}).kayitSunucusu, o.kayit.adres());
        QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().mid(once).contains(o.kayit.sonToken() + u":cek"_s), 5000);
    }

    // Review Focus 1: hesabın bağlandığından başka bir kayıt sunucusu taşıyan dosya da kaydedilir (dönüş boş), ama
    // baglantiSunucuDegisti yayılır (arayüz "Sunucu değişti; …" der). Hesap kendiliğinden silinmez: bağlı kalır ve
    // eşitleme hesabın sunucusuna gitmeyi sürdürür.
    void baglanti_sunucusu_degisince_uyarir_hesap_kalir()
    {
        QVERIFY(qEnvironmentVariableIsSet("KELAM_AYAR_DOSYASI"));
        const QByteArray eskiSunucu = qgetenv("KELAM_SUNUCU");
        const auto geriAl = qScopeGuard([&eskiSunucu] {
            qputenv("KELAM_SUNUCU", eskiSunucu);
            ayarDosyasi()->remove(u"baglanti"_s);
            VeriVekili::ornek()->baglantiYenile();
        });
        ayarDosyasi()->remove(u"baglanti"_s);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        QVERIFY(baglanVeEsitle(o));
        qunsetenv("KELAM_SUNUCU");

        // Hesabın sunucusu, yalnız sondaki eğik çizgisi farklı: aynı sunucu sayılır.
        QString ayni = o.kayit.adres().toString();
        QVERIFY(ayni.endsWith(u'/'));
        ayni.chop(1);
        QSignalSpy sunucuDegisti(o.vekil, &VeriVekili::baglantiSunucuDegisti);
        QCOMPARE(o.vekil->baglantiIceAktar(QUrl::fromLocalFile(
                     baglantiDosyasiYaz(o.dizin.filePath(u"ayni.json"_s), QUrl(ayni)))),
                 QString());
        QCOMPARE(sunucuDegisti.size(), 0);

        const QUrl baska(u"http://127.0.0.2:8787/"_s);
        QCOMPARE(o.vekil->baglantiIceAktar(QUrl::fromLocalFile(
                     baglantiDosyasiYaz(o.dizin.filePath(u"baska.json"_s), baska))),
                 QString());
        QCOMPARE(sunucuDegisti.size(), 1);
        QCOMPARE(baglantiDosyasi::etkin().value_or(baglantiDosyasi::Bilgi{}).kayitSunucusu, baska);
        QVERIFY(o.vekil->hesapBilgisi().bagli);
        QCOMPARE(o.vekil->hesapBilgisi().sunucu, o.kayit.adres());
        o.durdur();
        {
            auto depo = o.depo();
            QVERIFY(depo);
            QCOMPARE(depo->durum(HesapDeposu::SUNUCU).value_or(QString()), o.kayit.adres().toString());
        }
        // Yeniden açılış: hesap bağlı, kapı uygulama; eşitleme istemcisi yeniden kurulur ve hesabın sunucusuna gider
        // (yeni dosyanın sunucusuna değil), ta ki kullanıcı yeniden bağlanana dek.
        o.baslat();
        QVERIFY(o.hazir());
        QVERIFY(o.vekil->hesapBilgisi().bagli);
        BaglanDenetleyici d;
        QCOMPARE(d.kapi(), u"uygulama"_s);
        const qsizetype once = o.esitleme.cagrilar().size();
        const qsizetype istemciOnce = o.istemciAdresleri().size();
        o.vekil->esitle(u"sinama"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().mid(once).contains(o.kayit.sonToken() + u":cek"_s), 5000);
        const QList<QUrl> adresler = o.istemciAdresleri().mid(istemciOnce);
        QCOMPARE(adresler, QList<QUrl>{o.kayit.adres()});
    }

    // Kalıcı ipucu (Ayarlar › Eşitleme): hesap var ve bağlandığı kayıt sunucusu etkin olandan (ortam değişkeni, yoksa
    // bağlantı dosyası) farklıysa baglantiSunucusuFarkli. Bayrak saklanmaz, hesaptan ve bağlantıdan hesaplanır: yeniden
    // açılışta da doğrudur. Durum satırı etkin sunucuyu ve ortam değişkeninden gelip gelmediğini gösterir.
    void baglanti_sunucusu_farkli_kalici()
    {
        QVERIFY(qEnvironmentVariableIsSet("KELAM_AYAR_DOSYASI"));
        const QByteArray eskiSunucu = qgetenv("KELAM_SUNUCU");
        const auto geriAl = qScopeGuard([&eskiSunucu] {
            qputenv("KELAM_SUNUCU", eskiSunucu);
            ayarDosyasi()->remove(u"baglanti"_s);
            VeriVekili::ornek()->baglantiYenile();
        });
        ayarDosyasi()->remove(u"baglanti"_s);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        QSignalSpy farkli(o.vekil, &VeriVekili::baglantiSunucusuFarkliDegisti);
        const QUrl baska(u"http://127.0.0.2:8787/"_s);

        // Hesap yok: başka sunuculu dosya da olsa false.
        qunsetenv("KELAM_SUNUCU");
        QCOMPARE(o.vekil->baglantiIceAktar(QUrl::fromLocalFile(
                     baglantiDosyasiYaz(o.dizin.filePath(u"baska.json"_s), baska))),
                 QString());
        QVERIFY(!o.vekil->baglantiSunucusuFarkli());
        QCOMPARE(o.vekil->baglantiSunucusu(), u"127.0.0.2"_s);
        QVERIFY(!o.vekil->baglantiOrtamdan());

        // Hesap bağlanır (ortam değişkeni hesabın sunucusu): etkin sunucu ortamdan, aynı → false.
        qputenv("KELAM_SUNUCU", o.kayit.adres().toString().toUtf8());
        o.vekil->baglantiYenile();
        QVERIFY(baglanVeEsitle(o));
        QVERIFY(!o.vekil->baglantiSunucusuFarkli());
        QCOMPARE(o.vekil->baglantiSunucusu(), o.kayit.adres().host());
        QVERIFY(o.vekil->baglantiOrtamdan());
        QCOMPARE(farkli.size(), 0);

        // Ortam değişkeni kalkınca etkin olan dosyanınki (başka sunucu) → true.
        qunsetenv("KELAM_SUNUCU");
        o.vekil->baglantiYenile();
        QVERIFY(o.vekil->baglantiSunucusuFarkli());
        QCOMPARE(farkli.size(), 1);
        QCOMPARE(o.vekil->baglantiSunucusu(), u"127.0.0.2"_s);

        // Aynı sunucu (yalnız sondaki eğik çizgi farklı) içe aktarılınca false.
        QString ayni = o.kayit.adres().toString();
        ayni.chop(1);
        QCOMPARE(o.vekil->baglantiIceAktar(QUrl::fromLocalFile(
                     baglantiDosyasiYaz(o.dizin.filePath(u"ayni.json"_s), QUrl(ayni)))),
                 QString());
        QVERIFY(!o.vekil->baglantiSunucusuFarkli());
        QCOMPARE(farkli.size(), 2);

        // Yeniden başka sunucu, sonra yeniden açılış: saklanan bayrak yok, yine true.
        QCOMPARE(o.vekil->baglantiIceAktar(QUrl::fromLocalFile(
                     baglantiDosyasiYaz(o.dizin.filePath(u"baska.json"_s), baska))),
                 QString());
        QVERIFY(o.vekil->baglantiSunucusuFarkli());
        o.durdur();
        o.baslat();
        // Hesap henüz okunmadı (hesapBelirlendi false): bilinmeyen hesap farklı sayılmaz; değer depodaki hesaptan gelir.
        QVERIFY(!o.vekil->baglantiSunucusuFarkli());
        QVERIFY(o.hazir());
        QVERIFY(o.vekil->hesapBilgisi().bagli);
        QVERIFY(o.vekil->baglantiSunucusuFarkli());
    }

    void baglanma_akisi_ve_kalici_kimlik()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            d.saatAyarla([] { return qint64(1764600000999); });
            QTRY_COMPARE(d.kapi(), u"baglan"_s);
            QVERIFY(o.baglan(d, u"KK-0007"_s, u"MacBook"_s));
            QCOMPARE(d.hesapSatiri(), u"KK-0007 · MacBook"_s);
            const QString izi = OkuyucuAnahtari::parmakIzi(QByteArray::fromBase64(o.kayit.sonOkuyucuAnahtari().toLatin1()));
            QCOMPARE(d.parmakIzi(), izi);
            QCOMPARE(d.kapi(), u"baglan"_s);   // akış bitmeden uygulama açılmaz
            const QJsonObject g = nesne(o.kayit.istekler().last().govde);
            QCOMPARE(qint64(g.value(u"consentAt"_s).toDouble()), 1764600000999LL);
            QCOMPARE(g.value(u"deviceId"_s).toString(), o.vekil->kurulumKimligi());
            d.devam();
            QCOMPARE(d.adim(), int(BaglanDenetleyici::EsitlemeOnayi));
            QSignalSpy bitti(&d, &BaglanDenetleyici::tamamlandi);
            d.esitlemeOnayi(false);
            QCOMPARE(bitti.size(), 1);
            QCOMPARE(d.kapi(), u"uygulama"_s);
        }
        // Token dosyada (sınamada anahtar zinciri yok), açık bilgiler durum'da.
        DosyaSirDeposu sirlar(o.sirYolu());
        QString sirHesabi;
        QCOMPARE(dosyadakiToken(o.sirYolu(), &sirHesabi), o.kayit.sonToken());
        QCOMPARE(sirHesabi, u"KK-0007"_s);   // token kendi hesabına bağlı
        const QByteArray ozel = sirlar.oku(HesapDeposu::OZEL_ANAHTAR).value_or(QByteArray());
        QCOMPARE(OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::ozeldenAcik(ozel).value_or(QByteArray())),
                 o.kayit.sonOkuyucuAnahtari());
        o.durdur();
        {
            auto depo = o.depo();
            QVERIFY(depo);
            QCOMPARE(depo->durum(HesapDeposu::KULLANICI).value_or(QString()), u"KK-0007"_s);
            QCOMPARE(depo->durum(HesapDeposu::CIHAZ_ADI).value_or(QString()), u"MacBook"_s);
            QCOMPARE(depo->durum(HesapDeposu::SUNUCU).value_or(QString()), o.kayit.adres().toString());
            QCOMPARE(depo->durum(HesapDeposu::ONAY_ZAMANI).value_or(QString()), u"1764600000999"_s);
            QVERIFY(depo->durum(HesapDeposu::SUNUCU_CIHAZ).value_or(QString()).startsWith(u'c'));
            QCOMPARE(depo->durum(HesapDeposu::OKUYUCU_ANAHTARI).value_or(QString()), o.kayit.sonOkuyucuAnahtari());
            // Token ve özel anahtar depoda hiçbir yerde yok.
            QFile f(o.dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray ham = f.readAll() + [&] {
                QFile w(o.dizin.filePath(u"kelam.sqlite-wal"_s));
                return w.open(QIODevice::ReadOnly) ? w.readAll() : QByteArray();
            }();
            QVERIFY(!ham.contains(o.kayit.sonToken().toUtf8()));
            QVERIFY(!ham.contains(ozel.toBase64()));
        }
        // Yeniden açılış: kimlik yüklenir (bellekte), kapı uygulama; eşitleme o token'la gider.
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d2;
        QCOMPARE(d2.kapi(), u"uygulama"_s);
        QVERIFY(o.vekil->hesapBilgisi().bagli);
        QCOMPARE(o.vekil->hesap().value(u"satir"_s).toString(), u"KK-0007 · MacBook"_s);
        o.vekil->onayVer();
        o.vekil->esitle(u"sinama"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().contains(o.kayit.sonToken() + u":cek"_s), 5000);
    }

    void esitleme_onayi_kabulu_ilk_donguyu_baslatir()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        d.devam();
        d.esitlemeOnayi(true);
        QCOMPARE(d.kapi(), u"uygulama"_s);
        const QString t = o.kayit.sonToken();
        QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().contains(t + u":onay"_s), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().contains(t + u":cek"_s), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(o.vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
    }

    void esitleme_onayi_reddi_yalniz_yerel()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        d.devam();
        d.esitlemeOnayi(false);
        QCOMPARE(d.kapi(), u"uygulama"_s);
        o.vekil->esitle(u"sinama"_s);
        QTest::qWait(300);
        // Sunucuya onay (ret dahil) gitmez; onaysız döngü ağa çıkmaz.
        for (const QString& c : o.esitleme.cagrilar())
            QVERIFY2(!c.endsWith(u":onay"_s) && !c.endsWith(u":cek"_s), qPrintable(c));
        QVERIFY(!o.vekil->esitlemeDurumu().value(u"acik"_s).toBool());
        o.durdur();
        QCOMPARE(o.depo()->durum(u"esitleme.onay"_s).value_or(u"0"_s), u"0"_s);
    }

    // Yeni bağlanma güncel onay metnini (sözlük maddesi dahil) gösterir: sözlük bildirimi (eski kurulumlara bir
    // kerelik) bir daha sorulmaz. Önceki onayla doğrudan kod adımına dönen bağlanma metni göstermez: sürüm değişmez.
    void yeni_baglanma_sozluk_bildirimini_gecer()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->sozlukOnaySurumuAyarla(0);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QTRY_COMPARE(d.kapi(), u"baglan"_s);
            QCOMPARE(d.adim(), int(BaglanDenetleyici::PaylasimOnayi));
            QCOMPARE(a->sozlukOnaySurumu(), 0);
            QVERIFY(o.baglan(d, u"KK-0007"_s));
            QCOMPARE(a->sozlukOnaySurumu(), SozlukOnayiMetinleri::SURUM);
            QTRY_VERIFY(o.vekil->hesapBilgisi().bagli);
            QVERIFY(!SozlukVekili::ornek()->onayBekliyor());
        }
        a->sozlukOnaySurumuAyarla(SozlukOnayiMetinleri::SURUM);
    }

    // Güncel onay metninden (Takip raporu, canlı paylaşım: sürüm 2) önce bağlanmış kurulum (bağlı, hesapOnaySurumu 1
    // ya da plan bildiriminden de önceki 0): uygulama kapısında bildirim bir kez. "Aç" canlı paylaşımı açar, "Şimdi
    // değil" kapalı bırakır; ikisi de sürümü yazar. Yeni bağlanma güncel metni gösterdiği için sürümü yazar ve canlı
    // paylaşımı (önceki hesaptan açık kalmış olsa da) kapalı başlatır. Raporlar bildirimi bekler
    // (hesap_bildirimi_yanitlanmadan_rapor_gitmez).
    void hesap_onayi_surum_2_bir_kez_gosterilir()
    {
        Ayarlar* a = Ayarlar::ornek();
        QCOMPARE(HesapOnayiMetinleri::SURUM, 2);
        a->hesapOnaySurumuAyarla(1);
        a->canliPaylasimAyarla(true);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        QVERIFY(!d.hesapBildirimiBekliyor());   // bağlı değil: Bağlan akışı güncel metni gösterecek
        QVERIFY(o.baglan(d, u"KK-0008"_s));
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QVERIFY(!a->canliPaylasim());
        d.devam();
        d.esitlemeOnayi(false);
        QCOMPARE(d.kapi(), u"uygulama"_s);
        QTRY_VERIFY(o.vekil->hesapBilgisi().bagli);
        QVERIFY(!d.hesapBildirimiBekliyor());

        // Sürüm 1 ile bağlanmış kurulum: bildirim bekler; "Şimdi değil" sürümü yazar, canlı paylaşım kapalı kalır.
        QSignalSpy degisti(&d, &BaglanDenetleyici::hesapBildirimiDegisti);
        a->hesapOnaySurumuAyarla(1);
        QVERIFY(degisti.size() >= 1);
        QVERIFY(d.hesapBildirimiBekliyor());
        d.hesapBildirimiYanitla(false, false);
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QVERIFY(!a->canliPaylasim());
        QVERIFY(!a->notPaylasimi());
        QVERIFY(!d.hesapBildirimiBekliyor());
        d.hesapBildirimiYanitla(true, true);   // bir daha gelmez; yanıt bir şey değiştirmez
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QVERIFY(!a->canliPaylasim());
        QVERIFY(!a->notPaylasimi());
        // Sürüm 0 (plan bildiriminden önce): yine bir kez; "Aç" canlı paylaşımı açar.
        a->hesapOnaySurumuAyarla(0);
        QVERIFY(d.hesapBildirimiBekliyor());
        d.hesapBildirimiYanitla(true, true);
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QCOMPARE(a->canliPaylasimOnaySurumu(), CanliPaylasimMetinleri::SURUM);
        QVERIFY(a->canliPaylasim());
        QVERIFY(a->notPaylasimi());
        QVERIFY(!d.hesapBildirimiBekliyor());
        // Daha yeni bir sürüm (ileride) geri yazılmaz.
        a->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM + 1);
        d.hesapBildirimiYanitla(false, false);
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM + 1);
        QVERIFY(a->canliPaylasim());   // bekleyen bildirim yokken yanıt açık olanları kapatmaz
        QVERIFY(a->notPaylasimi());

        const QVariantMap m = BaglanDenetleyici::metinler();
        QCOMPARE(m.value(u"hesapBildirimiBaslik"_s).toString(), u"Sorumluna giden raporlar"_s);
        QCOMPARE(m.value(u"hesapBildirimiMetni"_s).toString(), HesapOnayiMetinleri::METIN);
        QCOMPARE(m.value(u"hesapBildirimiPlanMetni"_s).toString(), HesapOnayiMetinleri::PLAN_METNI);
        QCOMPARE(m.value(u"hesapBildirimiCanliSoru"_s).toString(), u"Şu an okuduğun kitabı da paylaşmak ister misin?"_s);
        QCOMPARE(m.value(u"hesapBildirimiCanliMetni"_s).toString(), CanliPaylasimMetinleri::METIN);
        QCOMPARE(m.value(u"hesapBildirimiAc"_s).toString(), u"Aç"_s);
        QCOMPARE(m.value(u"hesapBildirimiSimdiDegil"_s).toString(), u"Şimdi değil"_s);
        QCOMPARE(m.value(u"hesapBildirimiNotAnahtari"_s).toString(), u"Notlarımı da sorumlumla paylaş"_s);
        QCOMPARE(m.value(u"hesapBildirimiNotMetni"_s).toString(), HesapOnayiMetinleri::NOT_METNI);
        QVERIFY(HesapOnayiMetinleri::METIN.startsWith(PaylasimOnayiMetinleri::RAPOR));
        QVERIFY(HesapOnayiMetinleri::METIN.contains(u"yalnız cihazlar arasında eşitleme açıkken"_s));
        // Final inceleme I2: güncelleyen kurulumda not paylaşımı kapalı başlar; metin açık başladığını söylemez.
        QVERIFY(!HesapOnayiMetinleri::METIN.contains(u"başlangıçta açık"_s));
        QVERIFY(HesapOnayiMetinleri::NOT_METNI.contains(u"şifreli"_s));
        QVERIFY(HesapOnayiMetinleri::PLAN_METNI.contains(u"bağlantı kimliği"_s));
        a->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
        a->canliPaylasimAyarla(false);
        a->notPaylasimiAyarla(true);
        o.durdur();
    }

    // Sürüm 2 bildiriminden önce bağlanmış kurulumda (hesapOnaySurumu 1 ya da 0; eski metin notların bu bilgisayardan
    // sorumluya gitmeyeceğini söylüyordu) bildirim yanıtlanana kadar Takip'e hiçbir istek çıkmaz: ne rapor (not
    // kutusuyla), ne canlı durum, ne kapanış. main.cpp'deki gibi raporcu Ayarlar'ı izler; bildirimin düğmesi
    // (BaglanDenetleyici::hesapBildirimiYanitla) bekleyen raporu bırakır. "Aç" canlı paylaşımı da açar. Final inceleme
    // I2: not paylaşımı bildirimdeki anahtarla seçilir (güncelleyen kurulumda kapalı başlar); Ayarlar'daki varsayılan
    // açık değer yanıta kadar hiçbir isteğe girmez, yanıt önce not paylaşımını yazar.
    void hesap_bildirimi_yanitlanmadan_rapor_gitmez_data()
    {
        QTest::addColumn<int>("eskiSurum");
        QTest::addColumn<bool>("ac");
        QTest::addColumn<bool>("notlar");
        QTest::newRow("sürüm 1, Şimdi değil, notlar kapalı") << 1 << false << false;
        QTest::newRow("sürüm 0, Aç, notlar kapalı") << 0 << true << false;
        QTest::newRow("sürüm 1, Şimdi değil, notlar açıldı") << 1 << false << true;
    }
    void hesap_bildirimi_yanitlanmadan_rapor_gitmez()
    {
        QFETCH(int, eskiSurum);
        QFETCH(bool, ac);
        QFETCH(bool, notlar);
        Ayarlar* a = Ayarlar::ornek();
        a->hesapOnaySurumuAyarla(eskiSurum);
        a->notPaylasimiAyarla(true);
        a->canliPaylasimAyarla(false);
        qint64 saat = 1'700'000'000'000;
        bool okunuyor = true;
        OrmanRaporcu r([&saat] { return saat; });
        QList<RaporIstegi> istekler;
        connect(&r, &OrmanRaporcu::raporla, &r, [&istekler](const RaporIstegi& i) { istekler.append(i); });
        r.canliKaynakAyarla([&]() -> std::optional<CanliOkuma> {
            if (!okunuyor)
                return std::nullopt;
            return CanliOkuma{u"sozler"_s, u"Sözler"_s, saat, 0};
        });
        r.ayarlariIzle(a);
        r.baslat();
        r.hazirAyarla(true);
        r.kitapAcildi();
        r.okumaDegisti();
        saat += OrmanRaporcu::ARALIK_MS + OrmanRaporcu::DURUM_GECIKMESI_MS;
        r.denetle();
        QVERIFY(istekler.isEmpty());

        BaglanDenetleyici d;
        d.hesapBildirimiYanitla(ac, notlar);
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QCOMPARE(a->notPaylasimi(), notlar);
        QCOMPARE(istekler.size(), 1);
        // Paylaşım ayarı değişti (canlı açıldı ya da not paylaşımı varsayılandan kapandı): baglandi (her zaman tam).
        QCOMPARE(istekler[0].neden, ac || !notlar ? rapor_neden::BAGLANDI : rapor_neden::ACILIS);
        QVERIFY(!istekler[0].yalnizDurum);
        QCOMPARE(istekler[0].notPaylasimi, notlar);   // kapalıysa ilk raporda not kutusu yok
        QCOMPARE(istekler[0].canliPaylasim, ac);
        QCOMPARE(istekler[0].canli.has_value(), ac);   // "Aç": okunan kitap hemen; "Şimdi değil": canlı veri yok

        // Yanıttan sonra ayarlar yine izlenir: not paylaşımı değişince hemen yeni hâliyle rapor.
        a->notPaylasimiAyarla(!notlar);
        QCOMPARE(istekler.size(), 2);
        QCOMPARE(istekler[1].notPaylasimi, !notlar);
        r.durdur();
        a->notPaylasimiAyarla(true);
        a->canliPaylasimAyarla(false);
    }

    // Hiç onay vermemiş yeni kurulum (hesapOnaySurumu 0, bağlı değil): Bağlan'daki güncel onay metnini kabul etmek
    // sürüm 2'yi yazar ve raporu açar (bildirim gösterilmez). Kabulden önce hiçbir istek çıkmaz; kabulle bekleyen
    // istek, bağlanma bitince (main.cpp gibi kayitBitti → baglandi) baglandi raporu gider.
    // Final inceleme M3: sürüm 2 bildirimi açıkken uygulama kapanırsa (pencere kapanır, kapanış raporu istenir, QML
    // motoru yıkılır) Popup'ın yıkılışı yanıt sayılmaz: sürüm ilerlemez, Takip'e hiçbir şey gitmez, bildirimdeki
    // kaydedilmemiş seçim yazılmaz; sonraki açılışta bildirim yeniden gelir.
    void bildirim_acikken_kapanis_yanit_sayilmaz()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->canliPaylasimAyarla(false);
        a->notPaylasimiAyarla(false);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QTRY_COMPARE(d.kapi(), u"baglan"_s);
            QVERIFY(o.baglan(d, u"KK-0010"_s));
            d.devam();
            d.esitlemeOnayi(false);
            QTRY_VERIFY(o.vekil->hesapBilgisi().bagli);
        }
        a->hesapOnaySurumuAyarla(1);
        qint64 saat = 1'700'000'000'000;
        OrmanRaporcu r([&saat] { return saat; });
        QList<RaporIstegi> istekler;
        connect(&r, &OrmanRaporcu::raporla, &r, [&istekler](const RaporIstegi& i) { istekler.append(i); });
        r.ayarlariIzle(a);
        r.baslat();
        r.hazirAyarla(true);

        const auto bildirimiAc = [](QQmlApplicationEngine& motor) -> QObject* {
            motor.loadFromModule("KelamOkur", "Main");
            if (motor.rootObjects().size() != 1)
                return nullptr;
            QObject* p = motor.rootObjects().first()->findChild<QObject*>(u"hesapOnayPenceresi"_s);
            if (!p || !QTest::qWaitFor([p] { return p->property("opened").toBool(); }, 10000))
                return nullptr;
            return p;
        };
        {
            auto motor = std::make_unique<QQmlApplicationEngine>();
            QObject* p = bildirimiAc(*motor);
            QVERIFY(p);
            QVERIFY(p->setProperty("notlariPaylas", true));   // seçildi ama yanıtlanmadı
            auto* pencere = qobject_cast<QQuickWindow*>(motor->rootObjects().first());
            QVERIFY(pencere);
            pencere->close();
            QTest::qWait(50);
            r.kapanis();   // main.cpp: aboutToQuit → kapanisBasladi → kapanis
            motor.reset();
            QCoreApplication::processEvents();
        }
        QCOMPARE(a->hesapOnaySurumu(), 1);
        QVERIFY(istekler.isEmpty());
        QVERIFY(!a->notPaylasimi());
        QVERIFY(!a->canliPaylasim());

        // Sonraki açılış: bildirim yeniden gelir.
        {
            QQmlApplicationEngine motor;
            QVERIFY(bildirimiAc(motor));
        }
        QCOMPARE(a->hesapOnaySurumu(), 1);
        a->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
        a->notPaylasimiAyarla(true);
        o.durdur();
    }

    // Okuma süreleri izni (kayıt planı Görev 11) okurken açılmaz: not panelinin tuttuğu tuşlar pencereye gitmez. Açıkken okuma
    // ekranı gelirse kendiliğinden kapanır, odağı almaz ve kapatılmış sayılmaz.
    void kayit_izni_okurken_tuslari_almaz()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
        a->sozlukOnaySurumuAyarla(SozlukOnayiMetinleri::SURUM);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QTRY_COMPARE(d.kapi(), u"baglan"_s);
            QVERIFY(o.baglan(d, u"KK-0012"_s));
            d.devam();
            d.esitlemeOnayi(false);
            QTRY_VERIFY(o.vekil->hesapBilgisi().bagli);
        }
        QQmlApplicationEngine motor;
        motor.loadFromModule("KelamOkur", "Main");
        QCOMPARE(motor.rootObjects().size(), 1);
        auto* pencere = qobject_cast<QQuickWindow*>(motor.rootObjects().first());
        QVERIFY(pencere);
        auto* yigin = pencere->findChild<QQuickItem*>(u"yigin"_s);
        QObject* izin = pencere->findChild<QObject*>(u"kayitOnayPenceresi"_s);
        QObject* gezgin = motor.singletonInstance<QObject*>("KelamOkur", "Gezgin");
        QVERIFY(yigin && izin && gezgin);
        const auto ustteki = [&] { return yigin->property("currentItem").value<QQuickItem*>(); };
        QTRY_VERIFY(ustteki());
        pencere->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(pencere));

        QQmlComponent okuma(&motor);   // okuma ekranı yerine: adı ve tuşları tutan alanı
        okuma.setData("import QtQuick\nFocusScope { objectName: 'okumaEkrani'\n TextEdit { objectName: 'tutucu'; focus: true } }", QUrl());
        QVERIFY2(okuma.isReady(), qPrintable(okuma.errorString()));
        const auto okumayiAc = [&] {
            QMetaObject::invokeMethod(gezgin, "ac", Q_ARG(QVariant, QVariant::fromValue(&okuma)), Q_ARG(QVariant, QVariant()));
            auto* alan = ustteki()->findChild<QQuickItem*>(u"tutucu"_s);
            if (alan)
                alan->forceActiveFocus();
            return alan;
        };
        const auto yetenek = [](const QString& hesap) {
            KayitPaylasimi::ornek()->durumAyarla(hesap, {u"sure1"_s, u"hata1"_s}, true);
        };
        QQuickItem* alan = okumayiAc();
        QVERIFY(alan);
        QTest::keyClick(pencere, Qt::Key_A);
        yetenek(u"KK-0012"_s);
        QCOMPARE(KayitPaylasimi::ornek()->soran(), u"KK-0012"_s);
        QTest::qWait(400);
        QVERIFY(!izin->property("visible").toBool());
        QTest::keyClick(pencere, Qt::Key_B);
        QCOMPARE(alan->property("text").toString(), u"ab"_s);

        QMetaObject::invokeMethod(gezgin, "geri");
        QTRY_VERIFY(izin->property("opened").toBool());
        QTRY_VERIFY(!yigin->property("busy").toBool());
        alan = okumayiAc();
        QVERIFY(alan);
        for (const Qt::Key tus : {Qt::Key_A, Qt::Key_B, Qt::Key_Return, Qt::Key_C}) {   // kapanış geçişi sürerken de
            QTest::keyClick(pencere, tus);
            QTest::qWait(60);
        }
        QTRY_VERIFY(!izin->property("visible").toBool());
        QTRY_VERIFY(!yigin->property("busy").toBool());
        QTest::keyClick(pencere, Qt::Key_D);
        QCOMPARE(alan->property("text").toString(), u"ab\ncd"_s);
        QVERIFY(alan->hasActiveFocus());
        QCOMPARE(a->kayitIzinleri()->izin(u"KK-0012"_s), KayitIzni{});   // yanıt da kapatma da sayılmadı
        KayitPaylasimi::ornek()->durumAyarla({}, {}, false);
        o.durdur();
    }

    void yeni_kurulum_onayla_rapor_acilir()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->hesapOnaySurumuAyarla(0);
        a->notPaylasimiAyarla(true);
        a->canliPaylasimAyarla(false);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        qint64 saat = 1'700'000'000'000;
        OrmanRaporcu r([&saat] { return saat; });
        QList<RaporIstegi> istekler;
        connect(&r, &OrmanRaporcu::raporla, &r, [&istekler](const RaporIstegi& i) { istekler.append(i); });
        connect(o.vekil, &VeriVekili::kayitBitti, &r, [&r](const KayitSonucu& s) {
            if (s.tur == KayitSonucu::Tur::Tamam)
                r.baglandi();
        });
        r.ayarlariIzle(a);
        r.baslat();
        r.hazirAyarla(true);
        r.kitapAcildi();
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::PaylasimOnayi));
        QVERIFY(!d.hesapBildirimiBekliyor());
        QVERIFY(istekler.isEmpty());

        d.paylasimiKabulEt();
        QCOMPARE(a->hesapOnaySurumu(), HesapOnayiMetinleri::SURUM);
        QCOMPARE(istekler.size(), 1);
        QCOMPARE(istekler[0].neden, rapor_neden::ACILIS);
        QVERIFY(!istekler[0].yalnizDurum);
        QVERIFY(istekler[0].notPaylasimi);
        QVERIFY(!istekler[0].canliPaylasim);
        QVERIFY(o.baglan(d, u"KK-0009"_s));
        QTRY_COMPARE(istekler.size(), 2);
        QCOMPARE(istekler[1].neden, rapor_neden::BAGLANDI);
        QVERIFY(!d.hesapBildirimiBekliyor());
        r.durdur();
        o.durdur();
    }

    // Sözlüksüz 0.1.0'la bağlanmış kurulum (bağlı, Ayarlar.sozlukOnaySurumu < 1): bir kerelik sözlük bildirimi
    // onaylanmadan sözlük sunucusuna hiçbir istek gitmez (bakış, TDV/Kubbealtı maddesi, nabız yoklaması; hepsi
    // "ulaşılamadı"). "Tamam" sürümü yazar ve ağı açar; "Sözlüğü kapalı tut" sürümü yazar, ağ kapalı kalır.
    void sozluk_bildirimi_onaylanmadan_aga_cikilmaz_data()
    {
        QTest::addColumn<bool>("acik");
        QTest::newRow("Tamam") << true;
        QTest::newRow("Sözlüğü kapalı tut") << false;
    }
    void sozluk_bildirimi_onaylanmadan_aga_cikilmaz()
    {
        QFETCH(bool, acik);
        Ayarlar* a = Ayarlar::ornek();
        a->sozlukKapaliAyarla(false);
        SozlukVekili* sozluk = SozlukVekili::ornek();
        QFile bakDosyasi(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/bak-ihlas.json"));
        QVERIFY(bakDosyasi.open(QIODevice::ReadOnly));
        const QByteArray bakJson = bakDosyasi.readAll();
        SahteHttpSunucusu sozlukSunucusu([bakJson](const SahteHttpSunucusu::Istek& i) {
            if (i.yol == "/v1/saglik")
                return SahteHttpSunucusu::Yanit{200, R"({"durum":"tamam"})"};
            if (i.yol == "/v1/bak")
                return SahteHttpSunucusu::Yanit{200, bakJson};
            return SahteHttpSunucusu::Yanit{404, "{}"};
        });
        QTemporaryDir sozlukDizini;
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        const QUrl adres = sozlukSunucusu.adres();
        sozluk->adresAyarla([adres] { return adres; });
        sozluk->baslat(sozlukDizini.path());
        QVERIFY(!sozluk->onayBekliyor());   // bağlı değil: Bağlan akışı metni gösterecek
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QTRY_COMPARE(d.kapi(), u"baglan"_s);
            QVERIFY(o.baglan(d, u"KK-0007"_s));
        }
        QTRY_VERIFY(o.vekil->hesapBilgisi().bagli);
        // Eski kurulum: bağlı ama sözlük bildirimini görmemiş.
        QSignalSpy agDurumu(sozluk, &SozlukVekili::agDurumuDegisti);
        a->sozlukOnaySurumuAyarla(0);
        QVERIFY(sozluk->onayBekliyor());
        QCOMPARE(agDurumu.size(), 1);

        const auto bakVeBekle = [&] {
            QSignalSpy bakildi(sozluk, &SozlukVekili::bakildi);
            const quint64 id = sozluk->bak(BakIstegi{u"ihlâs"_s, {}, {}, {}, {}}, true);
            if (!QTest::qWaitFor([&] { return !bakildi.isEmpty(); }, 10000))
                return PencereDurumu::Tur::Yukleniyor;
            [&] { QCOMPARE(bakildi.first().at(0).toULongLong(), id); }();
            return bakildi.first().at(1).value<PencereDurumu>().tur;
        };
        QCOMPARE(bakVeBekle(), PencereDurumu::Tur::Ulasilamadi);
        QSignalSpy tdv(sozluk, &SozlukVekili::tdvGeldi);
        QSignalSpy kub(sozluk, &SozlukVekili::kubbealtiGeldi);
        QVERIFY(sozluk->maddeYukle(u"tdv"_s, u"ihlas"_s, false) != 0);
        QVERIFY(sozluk->maddeYukle(u"kubbealti"_s, u"694355"_s, false) != 0);
        QTRY_COMPARE(tdv.size(), 1);
        QTRY_COMPARE(kub.size(), 1);
        QCOMPARE(tdv.first().at(1).value<CevapTuru>(), CevapTuru::Ulasilamadi);
        QCOMPARE(kub.first().at(1).value<CevapTuru>(), CevapTuru::Ulasilamadi);
        sozluk->nabizBaslat();   // hemen yoklar
        QTest::qWait(300);
        sozluk->nabizDurdur();
        QCOMPARE(sozlukSunucusu.istekler().size(), 0);

        // Bildirimin düğmesi: iki durumda da sürüm yazılır, bildirim bir daha gelmez.
        sozluk->sozlukOnayi(acik);
        QCOMPARE(a->sozlukOnaySurumu(), SozlukOnayiMetinleri::SURUM);
        QCOMPARE(a->sozlukKapali(), !acik);
        QVERIFY(!sozluk->onayBekliyor());
        QCOMPARE(sozluk->agKapali(), !acik);
        if (acik) {
            QCOMPARE(bakVeBekle(), PencereDurumu::Tur::Sonuc);
            QVERIFY(!sozlukSunucusu.istekler().isEmpty());
        } else {
            // Kapalı tutulan sözlük ağa hiç çıkmaz; panel kapalı (ulaşılamadı) durumunu gösterir.
            QCOMPARE(bakVeBekle(), PencereDurumu::Tur::Ulasilamadi);
            sozluk->nabizBaslat();
            QTest::qWait(300);
            sozluk->nabizDurdur();
            QCOMPARE(sozlukSunucusu.istekler().size(), 0);
        }
        sozluk->durdur();
        sozluk->adresAyarla({});
        a->sozlukKapaliAyarla(false);
        a->sozlukOnaySurumuAyarla(SozlukOnayiMetinleri::SURUM);
    }

    // Sürüm 1'i onaylamış kurulum (sözlüğü kullanıyordu): bildirim bir kez daha çıkar; yanıtlanana dek istek gitmez ama saklı madde
    // açılır. Sözlüğü kapalı tutan kuruluma sorulmaz ve sözlük kendiliğinden açılmaz; "Sözlüğü aç" deyince sorulur.
    void sozluk_onayi_surum_2_bir_kez_sorulur()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->sozlukKapaliAyarla(false);
        SozlukVekili* sozluk = SozlukVekili::ornek();
        QFile maddeDosyasi(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/tdv-soru-maddesi.json"));
        QVERIFY(maddeDosyasi.open(QIODevice::ReadOnly));
        const QByteArray maddeJson = maddeDosyasi.readAll();
        SahteHttpSunucusu sunucu([maddeJson](const SahteHttpSunucusu::Istek& i) {
            if (i.yol.startsWith("/v1/tdv/"))
                return SahteHttpSunucusu::Yanit{200, maddeJson};
            if (i.yol.startsWith("/v1/oneri"))
                return SahteHttpSunucusu::Yanit{200, "[]"};
            return SahteHttpSunucusu::Yanit{200, R"({"durum":"yok","tdv_sor":true,"tdv_sor_genel":true})"};
        });
        QTemporaryDir dizin;
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        const QUrl adres = sunucu.adres();
        sozluk->adresAyarla([adres] { return adres; });
        sozluk->baslat(dizin.path());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QTRY_COMPARE(d.kapi(), u"baglan"_s);
            QVERIFY(o.baglan(d, u"KK-0009"_s));
        }
        QTRY_VERIFY(o.vekil->hesapBilgisi().bagli);
        QVERIFY(!sozluk->onayBekliyor());   // yeni bağlanan metni Bağlan akışında gördü
        QSignalSpy tdv(sozluk, &SozlukVekili::tdvGeldi);
        const auto maddeAc = [&](const QString& slug) {
            tdv.clear();
            sozluk->maddeYukle(u"tdv"_s, slug, false);
            return QTest::qWaitFor([&] { return !tdv.isEmpty(); }, 10000) ? tdv.first().at(1).value<CevapTuru>() : CevapTuru::Yok;
        };
        QCOMPARE(maddeAc(u"degirmenci"_s), CevapTuru::Tamam);   // saklandı
        sozluk->tdvSorVarMi(true);
        QTRY_VERIFY(sozluk->tdvSorGenelVar());

        a->sozlukOnaySurumuAyarla(2);   // sürüm 2'yi onaylamış kurulum: maddesiz soru için bir kez daha sorulur
        QVERIFY(sozluk->onayBekliyor());
        const qsizetype n = sunucu.istekler().size();
        QCOMPARE(maddeAc(u"degirmenci"_s), CevapTuru::Tamam);
        QCOMPARE(maddeAc(u"baska"_s), CevapTuru::Ulasilamadi);
        QSignalSpy soru(sozluk, &SozlukVekili::soruGeldi), oneri(sozluk, &SozlukVekili::onerilerGeldi);
        sozluk->tdvSor(u"kim?"_s, u"degirmenci"_s);
        sozluk->oneri(u"or"_s);
        sozluk->tdvSor(u"kim?"_s, {});
        sozluk->tdvSorVarMi();
        sozluk->tdvSorVarMi(true);
        QTRY_VERIFY(soru.size() == 2 && !oneri.isEmpty());
        QCOMPARE(soru.first().at(1).value<CevapTuru>(), CevapTuru::Ulasilamadi);
        QCOMPARE(sunucu.istekler().size(), n);
        // Kutu da bunu söyler; 64 harfi aşan yazıda da (genel soru daha önce bilinmiş olsa bile) ileti kalkmaz.
        {
            QVERIFY(sozluk->tdvSorGenelVar());
            QQmlEngine motor;
            QQmlComponent bilesen(&motor);
            bilesen.loadFromModule("KelamOkur", "SozlukAramaKutusu");
            const std::unique_ptr<QObject> kutu(bilesen.create());
            QVERIFY2(kutu, qPrintable(bilesen.errorString()));
            QObject* alan = kutu->property("contentItem").value<QQuickItem*>()->findChild<QObject*>(u"sozlukAramaAlani"_s);
            QObject* arama = kutu->property("arama").value<QObject*>();
            QVERIFY(alan && arama);
            for (const int boy : {10, 100}) {
                alan->setProperty("metin", QString(boy, u'a'));
                QTRY_COMPARE(arama->property("durum").toString(), u"hata"_s);
                QCOMPARE(arama->property("ileti").toString(), u"Sözlük bildirimi yanıtlanınca aranır; yazdığın harfler henüz gönderilmedi."_s);
            }
            QCOMPARE(sunucu.istekler().size(), n);
        }
        sozluk->sozlukOnayi(true);
        QVERIFY(!sozluk->onayBekliyor() && sozluk->agIzinli());
        QCOMPARE(a->sozlukOnaySurumu(), 3);
        QCOMPARE(maddeAc(u"baska"_s), CevapTuru::Tamam);

        a->sozlukKapaliAyarla(true);
        a->sozlukOnaySurumuAyarla(1);
        QVERIFY(!sozluk->onayBekliyor() && sozluk->agKapali());
        const qsizetype m = sunucu.istekler().size();
        QCOMPARE(maddeAc(u"ucuncu"_s), CevapTuru::Ulasilamadi);
        sozluk->sozluguAc();
        QVERIFY(sozluk->onayBekliyor() && !sozluk->agIzinli());
        QCOMPARE(maddeAc(u"ucuncu"_s), CevapTuru::Ulasilamadi);
        QCOMPARE(sunucu.istekler().size(), m);
        sozluk->sozlukOnayi(true);
        QCOMPARE(maddeAc(u"ucuncu"_s), CevapTuru::Tamam);

        sozluk->durdur();
        sozluk->adresAyarla({});
        a->sozlukOnaySurumuAyarla(SozlukOnayiMetinleri::SURUM);
    }

    void kayit_hatalari_akista()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        d.paylasimiKabulEt();
        // Yanlış kod.
        d.baglan(u"0000 0000"_s);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Kod), 10000);
        QCOMPARE(d.hata(), u"Kod doğru değil ya da süresi geçti. Takip'teki güncel kodu gir."_s);
        // Cihaz sınırı, kısıtlama (sunucunun iletisi).
        o.kayit.hataVer(409, u"device_limit"_s, u"Cihaz sınırı doldu; Orman Takip'ten bir cihazı çıkarın."_s);
        d.baglan(u"1111 1111"_s);
        QTRY_COMPARE_WITH_TIMEOUT(d.hata(), u"Cihaz sınırı doldu; Orman Takip'ten bir cihazı çıkarın."_s, 10000);
        o.kayit.hataVer(429, u"throttled"_s, u"Çok fazla hatalı deneme. Birkaç dakika sonra tekrar deneyin."_s);
        d.baglan(u"1111 1111"_s);
        QTRY_COMPARE_WITH_TIMEOUT(d.hata(), u"Çok fazla hatalı deneme. Birkaç dakika sonra tekrar deneyin."_s, 10000);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        // consent_required → paylaşım onayı adımı.
        o.kayit.hataVer(400, u"consent_required"_s, u"Veri paylaşım onayı gerekli."_s);
        d.baglan(u"1111 1111"_s);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::PaylasimOnayi), 10000);
        QCOMPARE(d.hata(), QString());
        // Ağ hatası → Android forest_network_error.
        d.paylasimiKabulEt();
        d.sunucuAyarla(QUrl(u"http://127.0.0.1:9/"_s));
        d.baglan(u"1111 1111"_s);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Kod), 20000);
        QCOMPARE(d.hata(), agHataMetni());
        QCOMPARE(d.kapi(), u"baglan"_s);
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        QVERIFY(!DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::TOKEN).has_value());
    }

    void baska_hesaba_baglaninca_depo_temizlenir()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        d.devam();
        d.esitlemeOnayi(false);
        o.vekil->konumYaz(SOZLER, KONUM, 0.1);
        QTRY_VERIFY(o.vekil->kitapDurumlari().contains(SOZLER));
        d.cikisYap();
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QVERIFY(o.baglan(d, u"KK-0002"_s, u"Masaüstü"_s));
        QCOMPARE(d.hesapSatiri(), u"KK-0002 · Masaüstü"_s);
        QTRY_VERIFY(!o.vekil->kitapDurumlari().contains(SOZLER));
        o.durdur();
        auto depo = o.depo();
        QVERIFY(!depo->kayit(u"kitap"_s, SOZLER).has_value());
        QCOMPARE(depo->gidenSayisi(), 0);
        QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0002"_s);
        QCOMPARE(depo->durum(HesapDeposu::KULLANICI).value_or(QString()), u"KK-0002"_s);
    }

    // K25/K26: gönderilmemiş notu saklayacak hesap değişimi önce sorulur; o ana dek hiçbir şey yazılmaz. Vazgeçince eski
    // hesabın verisi ve bağı durur, aynı hesap sorusuz bağlanır.
    void baska_hesap_once_sorulur_vazgecilir_data()
    {
        QTest::addColumn<bool>("isaretli");
        QTest::addColumn<QString>("metin");
        QTest::newRow("gönderilmemiş") << false
            << u"Bu cihazda eski hesaba henüz gönderilmemiş 1 not var. Hesabı değiştirirsen bu bilgisayarda saklanır, "
               "yeni hesapta görünmez; eski hesaba dönünce geri gelir."_s;
        QTest::newRow("kopyası olmayabilir") << true
            << u"Bu cihazdaki 1 notun sunucuda kopyası olmayabilir. Hesabı değiştirirsen bu bilgisayarda saklanır, yeni hesapta "
               "görünmez; eski hesaba dönünce geri gelir."_s;
    }
    void baska_hesap_once_sorulur_vazgecilir()
    {
        QFETCH(bool, isaretli);
        QFETCH(QString, metin);
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d, isaretli));
        QVERIFY(baskaHesabiDene(o, d));
        QCOMPARE(d.hesapDegisimiMetni(), metin);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Baglaniyor));   // ekran yanıtı bekler
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        QVERIFY(!DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::TOKEN).has_value());
        {
            auto depo = o.depo();   // ikinci bağlantı: yalnız okur
            QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0001"_s);
            QVERIFY(!depo->durum(HesapDeposu::KULLANICI));
            QVERIFY(depo->kayit(u"not"_s, u"n1"_s));
        }
        d.hesapDegisiminiYanitla(false);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.hesapDegisimiMetni(), QString());
        QCOMPARE(d.bilgi(), u"Hesap değiştirilmedi. Bu kod kullanıldı; yeniden denemek için yeni kod gerekir."_s);
        QCOMPARE(d.hata(), QString());
        d.hesapDegisiminiYanitla(true);   // geç ikinci yanıt hesabı değiştirmez
        QVERIFY(baskaHesabiDene(o, d, u"KK-0001"_s));
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Baglandi));   // aynı hesap: soru yok
        QCOMPARE(d.hesapSatiri(), u"KK-0001 · Masaüstü"_s);
        o.durdur();
        auto depo = o.depo();
        QVERIFY(depo->kayit(u"not"_s, u"n1"_s));
        QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0001"_s);
        QCOMPARE(dosyadakiToken(o.sirYolu()), o.kayit.sonToken());
    }

    void baska_hesap_onaylaninca_degisir()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        QVERIFY(baskaHesabiDene(o, d));
        QVERIFY(!d.hesapDegisimiMetni().isEmpty());
        QSignalSpy isaretler(o.vekil, &VeriVekili::isaretOzeti);
        d.hesapDegisiminiYanitla(true);
        d.hesapDegisiminiYanitla(true);   // çift basış
        QCOMPARE(d.hesapDegisimiMetni(), QString());
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Baglandi), 10000);
        QCOMPARE(d.hesapSatiri(), u"KK-0002 · Masaüstü"_s);
        QCOMPARE(dosyadakiToken(o.sirYolu()), o.kayit.sonToken());
        QTRY_VERIFY(!isaretler.isEmpty());   // ekranlar eski hesabın notlarını bırakır
        o.durdur();
        auto depo = o.depo();
        QVERIFY(!depo->kayit(u"not"_s, u"n1"_s));
        QCOMPARE(depo->gidenSayisi(), 0);
        QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0002"_s);
        QCOMPARE(depo->durum(HesapDeposu::KULLANICI).value_or(QString()), u"KK-0002"_s);
    }

    // A2-48: eski hesaba dönünce saklanan not ve kitap ekranlara da döner.
    void eski_hesaba_donunce_kayitlari_gelir()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        o.vekil->konumYaz(SOZLER, KONUM, 0.1);
        QVERIFY(baskaHesabiDene(o, d));
        d.hesapDegisiminiYanitla(true);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Baglandi), 10000);
        QTRY_VERIFY(!o.vekil->kitapDurumlari().contains(SOZLER));
        QVERIFY(!o.depo()->kayit(u"not"_s, u"n1"_s));
        d.devam();
        d.esitlemeOnayi(false);
        d.cikisYap();
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        QVERIFY(baskaHesabiDene(o, d, u"KK-0001"_s));
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Baglandi));   // KK-0002'nin notu yok: soru yok
        QTRY_VERIFY(o.vekil->kitapDurumlari().contains(SOZLER));
        o.durdur();
        QVERIFY(o.depo()->kayit(u"not"_s, u"n1"_s));
    }

    // Eski hesabın kayıtları saklanamazsa hesap değişmez, nedeni görünür, hiçbir şey silinmez; yer açılınca yeni kodla değişir.
    void saklanamazsa_hesap_degismez()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        QVERIFY(baskaHesabiDene(o, d));
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s),
                                u"CREATE TRIGGER dolu BEFORE INSERT ON saklanan BEGIN SELECT RAISE(ABORT, 'x'); END"_s));
        d.hesapDegisiminiYanitla(true);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Kod), 10000);
        QCOMPARE(d.hata(), HesapDegisimiMetinleri::SAKLANAMADI);
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        QVERIFY(!DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::TOKEN).has_value());
        {
            auto depo = o.depo();
            QVERIFY(depo->kayit(u"not"_s, u"n1"_s));
            QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0001"_s);
            QVERIFY(!depo->durum(HesapDeposu::KULLANICI));
        }
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s), u"DROP TRIGGER dolu"_s));
        QVERIFY(baskaHesabiDene(o, d));
        d.hesapDegisiminiYanitla(true);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Baglandi), 10000);
        QCOMPARE(d.hesapSatiri(), u"KK-0002 · Masaüstü"_s);
    }

    // Saklama tuttu ama bağlantı yazılamadı: eski hesap kalır, saklananlar geri döner (ikinci kopya kalmaz).
    void saklama_sonrasi_baglanti_yazilamazsa_kayitlar_yerinde()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        QVERIFY(baskaHesabiDene(o, d));
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s),
                                u"CREATE TRIGGER hesap_bozuk BEFORE DELETE ON kayit BEGIN SELECT RAISE(ABORT, 'x'); END"_s));
        d.hesapDegisiminiYanitla(true);
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Kod), 10000);
        QCOMPARE(d.hata(), BaglanMetinleri::KAYDEDILEMEDI);
        auto depo = o.depo();
        QVERIFY(depo->kayit(u"not"_s, u"n1"_s));
        QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0001"_s);
        QVERIFY(!depo->saklananVar(anytype::hesap_bagi::etiket(u"KK-0001"_s)));
    }

    // Soru açıkken not eklenmişse yanıt gösterilen sayıya verilmiştir: yeni sayıyla yeniden sorulur.
    void soru_acikken_not_artarsa_yeniden_sorulur()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        QVERIFY(baskaHesabiDene(o, d));
        QCOMPARE(d.hesapDegisimiMetni(), HesapDegisimiMetinleri::metin(1, false));
        o.depo()->yerelYaz(u"not"_s, u"n2"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"yeni"_s}},
                           Hlc::bicim(QDateTime::currentMSecsSinceEpoch(), 0, QString(32, u'a')));
        d.hesapDegisiminiYanitla(true);
        QTRY_COMPARE_WITH_TIMEOUT(d.hesapDegisimiMetni(), HesapDegisimiMetinleri::metin(2, false), 10000);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Baglaniyor));
        QVERIFY(o.depo()->kayit(u"not"_s, u"n1"_s));
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        d.hesapDegisiminiYanitla(true);   // aynı kodla sürer
        QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Baglandi), 10000);
        o.durdur();
        QVERIFY(!o.depo()->kayit(u"not"_s, u"n2"_s));
    }

    // Sayı koddan önce okunur: okunamazsa kod harcanmaz (sunucuya gidilmez).
    void sayi_okunamazsa_kod_harcanmaz()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        const qsizetype once = o.kayit.istekler().size();
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s), u"ALTER TABLE giden RENAME TO giden_yok"_s));
        QVERIFY(baskaHesabiDene(o, d));
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.hata(), u"Bağlantı hazırlanamadı; yeniden dene."_s);
        QCOMPARE(o.kayit.istekler().size(), once);
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s), u"ALTER TABLE giden_yok RENAME TO giden"_s));
        QVERIFY(baskaHesabiDene(o, d));
        QVERIFY(!d.hesapDegisimiMetni().isEmpty());
    }

    // Hesap yazımı ve silmeler tek işlem: silme yazılamazsa yeni hesaba da bağlanılmaz (eski hesabın notu ona
    // eşitlenemez), notlar yerinde kalır.
    void hesap_yazimi_ve_silme_tek_islem()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(eskiHesaptaNotBirak(o, d));
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s),
                                u"CREATE TRIGGER hesap_bozuk BEFORE DELETE ON kayit BEGIN SELECT RAISE(ABORT, 'x'); END"_s));
        QVERIFY(baskaHesabiDene(o, d));
        d.hesapDegisiminiYanitla(true);
        QTRY_VERIFY_WITH_TIMEOUT(d.adim() != BaglanDenetleyici::Baglaniyor, 10000);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.hata(), BaglanMetinleri::KAYDEDILEMEDI);
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        QVERIFY(!DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::TOKEN).has_value());
        o.durdur();
        auto depo = o.depo();
        QVERIFY(depo->kayit(u"not"_s, u"n1"_s));
        QVERIFY(!depo->durum(HesapDeposu::KULLANICI));
        QCOMPARE(depo->durum(u"esitleme.hesap"_s).value_or(QString()), u"KK-0001"_s);
    }

    // Eski sürümün yarım bıraktığı bağlanma (hesap.* yeni, yerel veri eski hesabın): açılış notları sormadan silmez.
    void acilista_baska_hesabin_notu_sormadan_silinmez()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QVERIFY(eskiHesaptaNotBirak(o, d));
        }
        o.durdur();
        {
            auto depo = o.depo();
            DosyaSirDeposu sirlar(o.sirYolu());
            QVERIFY(HesapDeposu(*depo, &sirlar)
                        .kaydet(Kimlik{o.kayit.adres(), u"KK-0002"_s, u"tok-B"_s, u"cB"_s, u"KK-0002"_s, u"PC"_s}, 5,
                                OkuyucuAnahtari::uret()));
        }
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        QCOMPARE(d.kapi(), u"baglan"_s);
        QCOMPARE(d.bilgi(), BaglanMetinleri::KIMLIK_OKUNAMADI);
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(baskaHesabiDene(o, d));
        QVERIFY(!d.hesapDegisimiMetni().isEmpty());   // yeniden bağlanınca sorulur
        o.durdur();
        QVERIFY(o.depo()->kayit(u"not"_s, u"n1"_s));
    }

    // Metinler Android HesapDegisimiMetinleri ve BaglanMetinleri ile aynı. metin() burada yok: masaüstü kayıtları saklar
    // (A2-48), telefon henüz siler; telefon A2-48'i alınca karşılaştırması geri konur.
    void hesap_degisimi_metinleri_androidle_ayni()
    {
        // Android kaynakları açık depo anlık görüntüsünde yoktur (yalnız KitapMetinleri.kt); özel depoda eksiklik hatadır.
        if (!QFile::exists(qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/main/AndroidManifest.xml"_s))
            QSKIP("Android kaynakları açık depo anlık görüntüsünde yok");
        const QString kok = qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/main/java"_s;
        QString kaynak;
        for (QDirIterator it(kok, {u"HesapDegisimi*.kt"_s, u"BaglanMetinleri.kt"_s, u"*Baglan*.kt"_s}, QDir::Files,
                             QDirIterator::Subdirectories); it.hasNext();) {
            QFile f(it.next());
            QVERIFY(f.open(QIODevice::ReadOnly));
            kaynak += QString::fromUtf8(f.readAll());
        }
        namespace H = HesapDegisimiMetinleri;
        for (const QString& m : {H::BASLIK, H::DEGISTIR, H::VAZGEC, H::BIRAKILDI, BaglanMetinleri::HAZIRLANAMADI})
            QVERIFY2(kaynak.contains(m), qPrintable(m));
    }

    void ayni_hesaba_yeniden_baglaninca_veri_kalir()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        d.devam();
        d.esitlemeOnayi(false);
        o.vekil->konumYaz(SOZLER, KONUM, 0.1);
        QTRY_VERIFY(o.vekil->kitapDurumlari().contains(SOZLER));
        const QString eskiToken = o.kayit.sonToken();
        d.cikisYap();
        QTRY_COMPARE(d.kapi(), u"baglan"_s);
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        {
            DosyaSirDeposu s(o.sirYolu());
            QVERIFY(!s.oku(HesapDeposu::TOKEN).has_value());
            QVERIFY(!s.oku(HesapDeposu::OZEL_ANAHTAR).has_value());
        }
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        QVERIFY(o.kayit.sonToken() != eskiToken);
        QCOMPARE(o.kayit.cihazSayisi(), 1);   // aynı kurulum: aynı cihaz satırı
        d.devam();
        d.esitlemeOnayi(false);
        QTest::qWait(100);
        QVERIFY(o.vekil->kitapDurumlari().contains(SOZLER));
        o.durdur();
        auto depo = o.depo();
        QVERIFY(depo->kayit(u"kitap"_s, SOZLER).has_value());
        QCOMPARE(dosyadakiToken(o.sirYolu()), o.kayit.sonToken());
    }

    void kimlik_reddi_baglan_ekranina_doner()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        d.devam();
        d.esitlemeOnayi(true);
        QTRY_VERIFY_WITH_TIMEOUT(o.vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        o.vekil->konumYaz(SOZLER, KONUM, 0.1);
        QTRY_VERIFY(o.vekil->kitapDurumlari().contains(SOZLER));
        // Takip'ten çıkarıldı: bu cihazın her çağrısı 401.
        const QString token = o.kayit.sonToken();
        o.esitleme.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.insert(token); });
        o.vekil->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(d.kapi(), u"baglan"_s, 10000);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.bilgi(), u"Bu cihazın bağlantısı sunucuda kaldırılmış. Yeni kod gerekiyor; verilerin bu cihazda duruyor."_s);
        QCOMPARE(d.hata(), QString());
        QVERIFY(!DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::TOKEN).has_value());
        QVERIFY(!o.vekil->hesapBilgisi().bagli);
        QVERIFY(o.vekil->hesapBilgisi().reddedildi);
        o.durdur();
        {
            auto depo = o.depo();
            QVERIFY(depo->kayit(u"kitap"_s, SOZLER).has_value());   // veri yerinde
            QCOMPARE(depo->durum(HesapDeposu::KULLANICI).value_or(QString()), u"KK-0001"_s);
            QCOMPARE(depo->durum(HesapDeposu::REDDEDILDI).value_or(QString()), u"1"_s);
        }
        // Yeniden açılışta da aynı bilgiyle kod adımı; yeni kodla yeniden bağlanınca bilgi kalkar.
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d2;
        d2.sunucuAyarla(o.kayit.adres());
        QCOMPARE(d2.kapi(), u"baglan"_s);
        QCOMPARE(d2.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d2.bilgi(), d.bilgi());
        QVERIFY(o.baglan(d2, u"KK-0001"_s));
        QCOMPARE(d2.bilgi(), QString());
        QVERIFY(!o.vekil->hesapBilgisi().reddedildi);
    }

    // 401'de bekleyen Sunum kapatması gidemez: Bağlan ekranı iznin açık kaldığını da söyler.
    void kimlik_reddinde_bekleyen_sunum_kapatmasi_soylenir()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        d.sunucuAyarla(o.kayit.adres());
        QVERIFY(o.baglan(d, u"KK-0001"_s));
        o.durdur();
        for (const bool bekliyor : {false, true}) {
            {
                auto depo = o.depo();
                HesapDeposu h(*depo, nullptr);
                h.reddedildi();
                if (bekliyor)
                    h.sunumKapatmaIste(u"KK-0001"_s);
            }
            o.baslat();
            QVERIFY(o.hazir());
            BaglanDenetleyici d2;
            QCOMPARE(d2.kapi(), u"baglan"_s);
            QCOMPARE(d2.bilgi(), BaglanMetinleri::BAGLANTI_KALDIRILDI
                                     + (bekliyor ? u"\n\n"_s + SunumMetinleri::CIKIS_UYARISI : QString()));
            o.durdur();
        }
    }

    // İnceleme 3: anahtar zinciri yoksa Bağlandı adımı bir kez söyler; Ayarlar için hesap.sirDeposu.
    void anahtar_zinciri_yoksa_baglandida_bildirilir()
    {
        {
            Ortam o;
            o.sirUretici = [](const QString& yol) { return sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false)); };
            o.baslat();
            QVERIFY(o.hazir());
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QVERIFY(o.baglan(d, u"KK-0001"_s));
            QCOMPARE(d.bilgi(), u"Anahtar zinciri kullanılamadı; bağlantı bilgisi bu bilgisayarda yalnız senin "
                                 "okuyabileceğin bir dosyada."_s);
            QCOMPARE(o.vekil->hesap().value(u"sirDeposu"_s).toString(), u"dosya"_s);
            QVERIFY(!dosyadakiToken(o.sirYolu()).isEmpty());
            d.devam();
            QCOMPARE(d.bilgi(), QString());   // bir kez
        }
        {
            Ortam o;
            o.sirUretici = [](const QString& yol) {
                return sirDeposuSec(yol, std::make_unique<SahteAnahtarZinciri>(false, nullptr, SirHatasi::Reddedildi));
            };
            o.baslat();
            QVERIFY(o.hazir());
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QVERIFY(o.baglan(d, u"KK-0001"_s));
            QCOMPARE(d.bilgi(), BaglanMetinleri::SIR_OTURUMDA);
            QCOMPARE(o.vekil->hesap().value(u"sirDeposu"_s).toString(), u"oturum"_s);
            QVERIFY(!QFile::exists(o.sirYolu()));   // açık ret: düz dosyaya yazılmaz
            d.devam();
            d.esitlemeOnayi(true);
            const QString t = o.kayit.sonToken();
            QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().contains(t + u":cek"_s), 5000);   // oturumda çalışır
        }
        {
            Ortam o;   // anahtar zinciri: bildirim yok
            o.baslat();
            QVERIFY(o.hazir());
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QVERIFY(o.baglan(d, u"KK-0001"_s));
            QCOMPARE(d.bilgi(), QString());
            QCOMPARE(o.vekil->hesap().value(u"sirDeposu"_s).toString(), u"anahtarZinciri"_s);
        }
    }

    void kimlik_okunamazsa_baglan_ekrani()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        {
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            QVERIFY(o.baglan(d, u"KK-0001"_s));
            d.devam();
            d.esitlemeOnayi(false);
        }
        o.durdur();
        QFile::remove(o.sirYolu());   // ör. başka oturumun anahtar zinciri
        o.baslat();
        QVERIFY(o.hazir());
        BaglanDenetleyici d;
        QCOMPARE(d.kapi(), u"baglan"_s);
        QCOMPARE(d.adim(), int(BaglanDenetleyici::Kod));
        QCOMPARE(d.bilgi(), BaglanMetinleri::KIMLIK_OKUNAMADI);
    }

    void token_gunluge_yazilmaz()
    {
        IletiToplayici toplayici;
        QString token, kod;
        QByteArray ozelDer;
        {
            Ortam o;
            o.baslat();
            QVERIFY(o.hazir());
            BaglanDenetleyici d;
            d.sunucuAyarla(o.kayit.adres());
            d.paylasimiKabulEt();
            kod = o.kayit.bekleyenEkle(u"KK-0001"_s, u"MacBook"_s);
            d.baglan(kod);
            QTRY_COMPARE_WITH_TIMEOUT(d.adim(), int(BaglanDenetleyici::Baglandi), 10000);
            token = o.kayit.sonToken();
            ozelDer = DosyaSirDeposu(o.sirYolu()).oku(HesapDeposu::OZEL_ANAHTAR).value_or(QByteArray());
            d.devam();
            d.esitlemeOnayi(true);
            QTRY_VERIFY_WITH_TIMEOUT(o.esitleme.cagrilar().contains(token + u":cek"_s), 5000);
            // 401 yolu.
            o.esitleme.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.insert(token); });
            o.vekil->esitle(u"sinama"_s);
            QTRY_COMPARE_WITH_TIMEOUT(d.kapi(), u"baglan"_s, 10000);
            // Ağ hatası yolu (aynı kodla).
            d.sunucuAyarla(QUrl(u"http://127.0.0.1:9/"_s));
            d.baglan(kod);
            QTRY_COMPARE_WITH_TIMEOUT(d.hata(), agHataMetni(), 20000);
        }
        const QStringList iletiler = toplayici.al();
        // Özel anahtarın kendi baytları: PKCS#8 P-256'da skaler 36. bayttan başlar (öncesi her anahtarda aynı başlık).
        // base64'te 48. karakterden sonraki 40 karakter yalnız skalerden gelir.
        QVERIFY(!token.isEmpty() && kod.size() == 8);
        QCOMPARE(ozelDer.size(), 138);
        QCOMPARE(ozelDer.mid(34, 2), QByteArray("\x04\x20", 2));
        const QByteArray skaler = ozelDer.mid(36, 32);
        const QStringList ozelIzler{QString::fromLatin1(ozelDer.toBase64().mid(48, 40)),
                                    QString::fromLatin1(skaler.toHex()), QString::fromLatin1(skaler.toHex().toUpper()),
                                    QString::fromLatin1(skaler.toBase64()).left(40)};
        QVERIFY2(!iletiler.isEmpty(), "hiç ileti toplanmadı (debug açık olmalı)");
        for (const QString& i : iletiler) {
            QVERIFY2(!i.contains(token), qPrintable(i));
            for (const QString& iz : ozelIzler)
                QVERIFY2(!i.contains(iz), qPrintable(i));
            QVERIFY2(!i.contains(kod), qPrintable(i));
        }
    }

    // Main.qml kapısı: kimlik yoksa Bağlan ekranı açılır.
    void uygulama_kapisi_baglan_ekranini_acar()
    {
        Ortam o;
        o.baslat();
        QVERIFY(o.hazir());
        QQmlApplicationEngine motor;
        motor.loadFromModule("KelamOkur", "Main");
        QCOMPARE(motor.rootObjects().size(), 1);
        auto* pencere = qobject_cast<QQuickWindow*>(motor.rootObjects().first());
        QVERIFY(pencere);
        auto* yigin = pencere->findChild<QQuickItem*>(u"yigin"_s);
        QVERIFY(yigin);
        QTRY_VERIFY(yigin->property("currentItem").value<QQuickItem*>()
                    && yigin->property("currentItem").value<QQuickItem*>()->objectName() == u"baglanEkrani");
    }
};

int main(int argc, char** argv)
{
    QGuiApplication uygulama(argc, argv);
    TstHesap sinama;
    return QTest::qExec(&sinama, argc, argv);
}

#include "tst_hesap.moc"
