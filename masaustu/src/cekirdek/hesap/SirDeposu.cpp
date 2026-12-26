#include "cekirdek/hesap/SirDeposu.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QThread>
#include <QWaitCondition>

#include <qt6keychain/keychain.h>

#include <atomic>
#include <mutex>

Q_LOGGING_CATEGORY(lcSir, "kelam.sir")

namespace kelam {

// ---- AnahtarZinciriDeposu ----

namespace {

// Bir anahtar zinciri işinin çağıranla paylaşılan sonucu (iş, çağıran zaman aşımıyla vazgeçtikten sonra bitebilir).
struct ZincirSonucu {
    QMutex kilit;
    QWaitCondition kosul;
    bool bitti = false;
    ZincirYaniti yanit;
    bool asti = false;   // bir çağıran vazgeçti (ZincirDurumu::kilit altında)
    QByteArray yazilan;  // süresi aşan yazımın değeri (ZincirDurumu::yazimlar)

    bool bittiMi() { const QMutexLocker k(&kilit); return bitti; }
};

// Süreç boyunca tek "kelam-sir" iş parçacığı ve onda yaşayan bir nesne: QtKeychain işleri orada kurulur ve
// başlatılır (JobExecutor ilk kullanıldığı iş parçacığına bağlıdır). Uygulama nesnesi yıkılırken durdurulur.
QObject* zincirIscisi()
{
    static QThread* is = nullptr;
    static QObject* isci = nullptr;
    static std::once_flag bayrak;
    std::call_once(bayrak, [] {
        is = new QThread;
        is->setObjectName(QStringLiteral("kelam-sir"));
        isci = new QObject;
        isci->moveToThread(is);
        is->start();
        qAddPostRoutine([] {
            is->quit();
            if (!is->wait(QDeadlineTimer(2000)))
                qCWarning(lcSir) << "Anahtar zinciri iş parçacığı durmadı; bırakılıyor.";
        });
    });
    return isci;
}

using Islem = ZincirIslemi;
using Yanit = ZincirYaniti::Tur;

Yanit yanitTuru(QKeychain::Error h)
{
    switch (h) {
    case QKeychain::NoError: return Yanit::Tamam;
    case QKeychain::EntryNotFound: return Yanit::KayitYok;
    case QKeychain::AccessDeniedByUser: return Yanit::Reddedildi;
    case QKeychain::AccessDenied: return Yanit::ErisimYok;
    default: return Yanit::Diger;
    }
}

void qtKeychainArkaUcu(Islem islem, const QString& servis, const QString& ad, const QByteArray& deger,
                       std::function<void(ZincirYaniti)> bitti)
{
    QObject* isci = zincirIscisi();
    Q_ASSERT_X(QThread::currentThread() != isci->thread(), "AnahtarZinciriDeposu", "kelam-sir iş parçacığında çağrılmaz");
    const bool gonderildi = QMetaObject::invokeMethod(isci, [bitti, islem, servis, ad, deger] {
        QKeychain::Job* is = nullptr;
        switch (islem) {
        case Islem::Yaz: {
            auto* y = new QKeychain::WritePasswordJob(servis);
            y->setBinaryData(deger);
            is = y;
            break;
        }
        case Islem::Oku:
            is = new QKeychain::ReadPasswordJob(servis);
            break;
        case Islem::Sil:
            is = new QKeychain::DeletePasswordJob(servis);
            break;
        }
        is->setAutoDelete(true);
        is->setInsecureFallback(false);   // düz dosya yedeği bizim (0600), QSettings'in değil
        is->setKey(ad);
        QObject::connect(is, &QKeychain::Job::finished, is, [bitti](QKeychain::Job* j) {
            ZincirYaniti y{yanitTuru(j->error()), {}, QStringLiteral("hata %1: %2").arg(int(j->error())).arg(j->errorString())};
            if (auto* r = qobject_cast<QKeychain::ReadPasswordJob*>(j); r && y.tur == Yanit::Tamam)
                y.veri = r->binaryData();
            bitti(std::move(y));
        });
        is->start();
    }, Qt::QueuedConnection);
    if (!gonderildi)
        bitti({Yanit::Diger, {}, QStringLiteral("iş parçacığına ulaşılamadı")});
}

// Yoklamanın sır adı öneki: süresi aşılan yazımının arkasından yalnız bu adlar silinir.
const QString YOKLAMA_ONEKI = QStringLiteral("yoklama-");

qint64 simdiMs()
{
    return QDeadlineTimer::current().deadline();
}

// Süreçteki bütün AnahtarZinciriDeposu örneklerinin ortak durumu. Yıkılmaz: kapanışta bırakılan iş parçacığı kullanabilir.
// İşler sırayla yürür: yanıt bekleyen bir izin penceresi arkasındaki her işi bekletir.
struct ZincirDurumu {
    QMutex kilit;   // ZincirSonucu::kilit'ten önce alınır
    AnahtarZinciriDeposu::ArkaUc arkaUc = qtKeychainArkaUcu;
    // Süren, izinle okunmuş ve reddedilmiş okumalar ("servis\nad"): geç gelen yanıt boşa gitmesin, aynı kayıt için ikinci
    // pencere açılmasın. Yazım ve silme girdiyi kaldırır.
    QHash<QString, std::shared_ptr<ZincirSonucu>> okumalar;
    // Süresi aşan yazımlar: aynı değerin sonraki yazımı ona katılır, sonucunu bir kez alır (ikinci pencere açılmasın).
    QHash<QString, std::shared_ptr<ZincirSonucu>> yazimlar;
    QList<std::shared_ptr<ZincirSonucu>> asanlar;   // süresi aşılmış, hâlâ süren işler
    QSet<QString> calisanServisler;
    std::atomic<qint64> kapanisMs{0};   // 0: kapanmıyor
};

ZincirDurumu& zincirDurumu()
{
    static ZincirDurumu* const d = new ZincirDurumu;
    return *d;
}

bool reddedildi(ZincirYaniti::Tur t)
{
    return t == Yanit::Reddedildi || t == Yanit::ErisimYok;
}

std::shared_ptr<ZincirSonucu> calistir(Islem islem, const QString& servis, const QString& ad, const QByteArray& deger,
                                       int zamanAsimiMs)
{
    ZincirDurumu& d = zincirDurumu();
    const QString anahtar = servis + QLatin1Char('\n') + ad;
    std::shared_ptr<ZincirSonucu> s;
    AnahtarZinciriDeposu::ArkaUc arkaUc;
    bool baslat = true, bekle = true;
    {
        const QMutexLocker k(&d.kilit);
        d.asanlar.removeIf([](const std::shared_ptr<ZincirSonucu>& a) { return a->bittiMi(); });
        bekle = d.asanlar.isEmpty();   // öndeki iş yanıt bekliyorsa bu da bitmez: süre baştan harcanmaz
        if (islem == Islem::Oku)
            s = d.okumalar.value(anahtar);
        else if (const auto onceki = d.yazimlar.take(anahtar); onceki && islem == Islem::Yaz && onceki->yazilan == deger)
            s = onceki;
        if (s) {
            baslat = false;
        } else {
            s = std::make_shared<ZincirSonucu>();
            if (islem == Islem::Oku)
                d.okumalar.insert(anahtar, s);
            else if (islem == Islem::Yaz && !bekle)
                return s;   // başarısız denecek yazım sonradan zincirdekinin üstüne yazmasın: hiç başlatılmaz
            else
                d.okumalar.remove(anahtar);
        }
        arkaUc = d.arkaUc;
    }
    if (baslat) {
        arkaUc(islem, servis, ad, deger, [s](ZincirYaniti y) {
            const QMutexLocker k(&s->kilit);
            s->yanit = std::move(y);
            s->bitti = true;
            s->kosul.wakeAll();
        });
    }
    bool bitti = false;
    Yanit tur = Yanit::Diger;
    {
        const QMutexLocker k(&s->kilit);
        const qint64 son = simdiMs() + (bekle ? zamanAsimiMs : 0);
        while (!s->bitti) {
            const qint64 kapanis = d.kapanisMs.load();
            const qint64 kalan = (kapanis ? std::min(son, kapanis) : son) - simdiMs();
            if (kalan <= 0)
                break;
            s->kosul.wait(&s->kilit, QDeadlineTimer(std::min<qint64>(kalan, 100)));   // kapanış arada başlayabilir
        }
        bitti = s->bitti;
        tur = s->yanit.tur;
    }
    {
        const QMutexLocker k(&d.kilit);
        if (!bitti) {
            if (!std::exchange(s->asti, true))
                d.asanlar.append(s);
            if (islem == Islem::Yaz && !ad.startsWith(YOKLAMA_ONEKI)) {
                s->yazilan = deger;
                d.yazimlar.insert(anahtar, s);
            }
        } else if (tur == Yanit::Tamam) {
            d.calisanServisler.insert(servis);
        } else if (islem == Islem::Oku && !reddedildi(tur) && d.okumalar.value(anahtar) == s) {
            d.okumalar.remove(anahtar);
        }
    }
    // Vazgeçilen yoklama yazımı sonradan tamamlanıp geride kalmasın. Gerçek bir sırrın adı silinmez: yazım okurun yanıtını
    // bekliyor olabilir, reddederse zincirdeki iyi değer dururdu ve bu silme onu götürürdü.
    if (!bitti && islem == Islem::Yaz && ad.startsWith(YOKLAMA_ONEKI))
        arkaUc(Islem::Sil, servis, ad, {}, [](const ZincirYaniti&) {});
    return s;
}

SirHatasi hataTuru(const ZincirSonucu& s, const QString& ad)
{
    if (!s.bitti)
        return SirHatasi::ZamanAsimi;
    switch (s.yanit.tur) {
    case Yanit::Tamam:
    case Yanit::KayitYok:
        return SirHatasi::Yok;
    case Yanit::Reddedildi:
        return SirHatasi::Reddedildi;
    case Yanit::ErisimYok:
        // macOS izin penceresinde "Reddet" böyle gelir: kendiliğinden yeniden sorulmaz. Yoklamanın kaydı kendimizindir,
        // pencere açılmaz: orada zincir kullanılamıyor demektir (dosyaya düşülür).
        return ad.startsWith(YOKLAMA_ONEKI) ? SirHatasi::Diger : SirHatasi::Reddedildi;
    default:
        return SirHatasi::Diger;
    }
}

const char* islemAdi(Islem i)
{
    switch (i) {
    case Islem::Yaz: return "yazılamadı";
    case Islem::Oku: return "okunamadı";
    case Islem::Sil: return "silinemedi";
    }
    return "";
}

// Sonucu günlüğe (değer asla yazılmaz) ve başarıya çevirir. Kayıt yoksa (EntryNotFound) okumada ve silmede hata değil.
bool degerlendir(const ZincirSonucu& s, Islem islem, const QString& ad, int zamanAsimiMs)
{
    if (!s.bitti) {
        qCWarning(lcSir).noquote() << "Anahtar zinciri:" << ad << islemAdi(islem) << "(" << zamanAsimiMs
                                   << "ms içinde yanıt yok).";
        return false;
    }
    if (s.yanit.tur == Yanit::Tamam)
        return true;
    if (s.yanit.tur == Yanit::KayitYok && islem != Islem::Yaz)
        return false;
    qCInfo(lcSir).noquote() << "Anahtar zinciri:" << ad << islemAdi(islem) << "(" << s.yanit.ileti << ").";
    return false;
}

} // namespace

AnahtarZinciriDeposu::AnahtarZinciriDeposu(QString servis, int zamanAsimiMs)
    : servis_(std::move(servis)), zamanAsimiMs_(zamanAsimiMs)
{
}

void AnahtarZinciriDeposu::sinamaArkaUcu(ArkaUc arkaUc)
{
    ZincirDurumu& d = zincirDurumu();
    const QMutexLocker k(&d.kilit);
    d.arkaUc = arkaUc ? std::move(arkaUc) : ArkaUc(qtKeychainArkaUcu);
    d.okumalar.clear();
    d.yazimlar.clear();
    d.asanlar.clear();
    d.calisanServisler.clear();
    d.kapanisMs = 0;
}

void AnahtarZinciriDeposu::kapanis(int ms)
{
    zincirDurumu().kapanisMs = simdiMs() + std::max(ms, 0);
}

void AnahtarZinciriDeposu::reddiUnut()
{
    ZincirDurumu& d = zincirDurumu();
    const QMutexLocker k(&d.kilit);
    d.okumalar.removeIf([](const auto& o) {
        const QMutexLocker l(&o.value()->kilit);
        return o.value()->bitti && reddedildi(o.value()->yanit.tur);
    });
}

bool AnahtarZinciriDeposu::calistigiBiliniyor() const
{
    ZincirDurumu& d = zincirDurumu();
    const QMutexLocker k(&d.kilit);
    return d.calisanServisler.contains(servis_);
}

bool AnahtarZinciriDeposu::yaz(const QString& ad, const QByteArray& deger)
{
    const auto s = calistir(Islem::Yaz, servis_, ad, deger, zamanAsimiMs_);
    QMutexLocker k(&s->kilit);
    sonHata_ = hataTuru(*s, ad);
    return degerlendir(*s, Islem::Yaz, ad, zamanAsimiMs_);
}

std::optional<QByteArray> AnahtarZinciriDeposu::oku(const QString& ad)
{
    const auto s = calistir(Islem::Oku, servis_, ad, {}, zamanAsimiMs_);
    QMutexLocker k(&s->kilit);
    sonHata_ = hataTuru(*s, ad);
    if (!degerlendir(*s, Islem::Oku, ad, zamanAsimiMs_))
        return std::nullopt;
    return s->yanit.veri;
}

bool AnahtarZinciriDeposu::sil(const QString& ad)
{
    const auto s = calistir(Islem::Sil, servis_, ad, {}, zamanAsimiMs_);
    QMutexLocker k(&s->kilit);
    sonHata_ = hataTuru(*s, ad);
    return degerlendir(*s, Islem::Sil, ad, zamanAsimiMs_) || (s->bitti && s->yanit.tur == Yanit::KayitYok);
}

// ---- DosyaSirDeposu ----

namespace {

constexpr QFileDevice::Permissions SAHIBE = QFileDevice::ReadOwner | QFileDevice::WriteOwner;

// Dosya yoksa boş nesne; var ama JSON nesnesi değilse (ya da okunamıyorsa) boş optional (bozuk).
std::optional<QJsonObject> dosyaOku(const QString& yol)
{
    QFile f(yol);
    if (!f.exists())
        return QJsonObject();
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    QJsonParseError hata;
    const QJsonDocument belge = QJsonDocument::fromJson(f.readAll(), &hata);
    if (hata.error != QJsonParseError::NoError || !belge.isObject())
        return std::nullopt;
    return belge.object();
}

bool dosyaYaz(const QString& yol, const QJsonObject& o)
{
    if (!QDir().mkpath(QFileInfo(yol).absolutePath())) {
        qCWarning(lcSir) << "Sır dosyasının dizini kurulamadı:" << yol;
        return false;
    }
    QSaveFile f(yol);
    // İzin, içerik yazılmadan önce geçici dosyaya verilir (yeniden adlandırınca hedefe geçer).
    if (!f.open(QIODevice::WriteOnly) || !f.setPermissions(SAHIBE)) {
        qCWarning(lcSir) << "Sır dosyası yazılamadı:" << yol;
        f.cancelWriting();
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    if (!f.commit()) {
        qCWarning(lcSir) << "Sır dosyası yazılamadı:" << yol;
        return false;
    }
    return true;
}

const QString BOZUK_EKI = QStringLiteral(".bozuk-");

// Bozuk dosya silinmez: `<yol>.bozuk-<ms>` (0600) adıyla kenara alınır. Yedeklenemezse false.
bool bozuguYedekle(const QString& yol)
{
    const QString yedek = yol + BOZUK_EKI + QString::number(QDateTime::currentMSecsSinceEpoch());
    if (!QFile::rename(yol, yedek)) {
        qCWarning(lcSir) << "Sır dosyası bozuk ve yedeklenemedi; olduğu gibi bırakıldı:" << yol;
        return false;
    }
    QFile::setPermissions(yedek, SAHIBE);
    qCWarning(lcSir) << "Sır dosyası bozuktu; yedeklendi:" << yedek;
    return true;
}

// Yazım için var olan içerik: bozuksa dosya yedeklenir (silinmez) ve boş nesneyle sürülür; yedeklenemezse yazılmaz.
std::optional<QJsonObject> yazimIcinOku(const QString& yol)
{
    if (std::optional<QJsonObject> o = dosyaOku(yol))
        return o;
    if (!bozuguYedekle(yol))
        return std::nullopt;
    return QJsonObject();
}

} // namespace

namespace {
// Aynı süreçteki bütün DosyaSirDeposu örnekleri (Okur veri iş parçacığı ve Anytype iş parçacığı aynı sirlar.json'u
// kullanır) oku-değiştir-yaz'ı tek kilitle sıralar; yoksa biri ötekinin sırrını ezebilir.
QMutex& dosyaKilidi()
{
    static QMutex k;
    return k;
}
}  // namespace

DosyaSirDeposu::DosyaSirDeposu(QString yol) : yol_(std::move(yol))
{
    yedekYoluAyarla(yol_);
}

bool DosyaSirDeposu::yaz(const QString& ad, const QByteArray& deger)
{
    QMutexLocker kilit(&dosyaKilidi());
    std::optional<QJsonObject> o = yazimIcinOku(yol_);
    if (!o)
        return false;
    o->insert(ad, QString::fromLatin1(deger.toBase64()));
    return dosyaYaz(yol_, *o);
}

std::optional<QByteArray> DosyaSirDeposu::oku(const QString& ad)
{
    QMutexLocker kilit(&dosyaKilidi());
    const std::optional<QJsonObject> o = dosyaOku(yol_);
    if (!o) {
        qCWarning(lcSir) << "Sır dosyası bozuk; okunamadı:" << yol_;
        return std::nullopt;
    }
    const QJsonValue v = o->value(ad);
    if (!v.isString())
        return std::nullopt;
    return QByteArray::fromBase64(v.toString().toLatin1());
}

bool DosyaSirDeposu::sil(const QString& ad)
{
    QMutexLocker kilit(&dosyaKilidi());
    // Bozuk dosyaya dokunulmaz (içindeki değer zaten okunamaz; bir sonraki yazım yedekler).
    std::optional<QJsonObject> o = dosyaOku(yol_);
    if (!o || !o->contains(ad))
        return true;
    o->remove(ad);
    return dosyaYaz(yol_, *o);
}

bool DosyaSirDeposu::silDegismediyse(const QString& ad, const QByteArray& deger)
{
    QMutexLocker kilit(&dosyaKilidi());
    std::optional<QJsonObject> o = dosyaOku(yol_);
    if (!o || o->value(ad).toString() != QString::fromLatin1(deger.toBase64()))
        return false;
    o->remove(ad);
    return dosyaYaz(yol_, *o);
}

bool DosyaSirDeposu::bossaKaldir()
{
    QMutexLocker kilit(&dosyaKilidi());
    const std::optional<QJsonObject> o = dosyaOku(yol_);
    if (!o || !o->isEmpty())
        return false;
    QFile::remove(yol_);
    return true;
}

QStringList DosyaSirDeposu::adlar()
{
    QMutexLocker kilit(&dosyaKilidi());
    return dosyaOku(yol_).value_or(QJsonObject()).keys();
}

// ---- Yedekler ----

int SirDeposu::bozukYedekleriSil()
{
    if (yedekYolu_.isEmpty())
        return 0;
    const QFileInfo bilgi(yedekYolu_);
    const QDir dizin = bilgi.absoluteDir();
    const QString onek = bilgi.fileName() + BOZUK_EKI;
    int silinen = 0;
    for (const QString& ad : dizin.entryList(QDir::Files | QDir::Hidden)) {
        if (!ad.startsWith(onek))
            continue;
        if (QFile::remove(dizin.filePath(ad)))
            ++silinen;
        else
            qCWarning(lcSir) << "Bozuk sır dosyası yedeği silinemedi:" << dizin.filePath(ad);
    }
    if (silinen > 0)
        qCInfo(lcSir) << "Bozuk sır dosyası yedekleri silindi:" << silinen;
    return silinen;
}

// ---- OturumSirDeposu ----

OturumSirDeposu::OturumSirDeposu(QString dosyaYolu) : dosya_(std::move(dosyaYolu))
{
    yedekYoluAyarla(dosya_.yol());
}

bool OturumSirDeposu::yaz(const QString& ad, const QByteArray& deger)
{
    bellek_.insert(ad, deger);
    silinen_.remove(ad);
    return true;
}

std::optional<QByteArray> OturumSirDeposu::oku(const QString& ad)
{
    if (bellek_.contains(ad))
        return bellek_.value(ad);
    if (silinen_.contains(ad) || !QFile::exists(dosya_.yol()))
        return std::nullopt;
    return dosya_.oku(ad);
}

bool OturumSirDeposu::sil(const QString& ad)
{
    bellek_.remove(ad);
    silinen_.insert(ad);
    return dosya_.sil(ad);
}

// ---- BellekteTutanSirDeposu ----

BellekteTutanSirDeposu::BellekteTutanSirDeposu(std::unique_ptr<SirDeposu> ic, QSet<QString> yalnizBellek)
    : ic_(std::move(ic)), adlar_(std::move(yalnizBellek))
{
}

// Adın kendisi ya da hesaba göre ekli hâli ("<ad>.<etiket>", anytype::hesap_bagi::ek).
bool BellekteTutanSirDeposu::bellekte(const QString& ad) const
{
    return ic_->tur() != SirTuru::AnahtarZinciri && adlar_.contains(ad.section(QLatin1Char('.'), 0, 0));
}

void BellekteTutanSirDeposu::diskiTemizle(const QString& ad)
{
    if (temiz_.contains(ad))
        return;
    temiz_.insert(ad);
    SirDeposu& duz = ic_->duzDepo();   // anahtar zincirindeki değer düz metin değildir, orada kalır
    const std::optional<QByteArray> eski = duz.oku(ad);
    if (!eski)
        return;
    if (!bellek_.contains(ad))
        bellek_.insert(ad, *eski);
    if (duz.sil(ad))
        qCInfo(lcSir) << "Anahtar zinciri yok; önceki sürümün diske yazdığı sır silindi, yalnız bellekte:" << ad;   // yalnız ad
    else
        qCWarning(lcSir) << "Önceki sürümün diske yazdığı sır silinemedi:" << ad;
}

bool BellekteTutanSirDeposu::yaz(const QString& ad, const QByteArray& deger)
{
    if (!bellekte(ad)) {
        bekleyen_.remove(ad);
        const bool yazildi = ic_->yaz(ad, deger);
        if (!yazildi && adlar_.contains(ad.section(QLatin1Char('.'), 0, 0)))
            bekleyen_.insert(ad, deger);
        return yazildi;
    }
    diskiTemizle(ad);
    bellek_.insert(ad, deger);
    return true;
}

bool BellekteTutanSirDeposu::bekleyeniYaz()
{
    const QHash<QString, QByteArray> kalan = bekleyen_;
    return std::all_of(kalan.keyValueBegin(), kalan.keyValueEnd(), [this](const auto& k) { return yaz(k.first, k.second); });
}

std::optional<QByteArray> BellekteTutanSirDeposu::oku(const QString& ad)
{
    if (const auto it = bekleyen_.constFind(ad); it != bekleyen_.cend())
        return *it;
    if (!bellekte(ad))
        return ic_->oku(ad);
    diskiTemizle(ad);
    if (const auto it = bellek_.constFind(ad); it != bellek_.cend())
        return *it;
    return ic_->oku(ad);
}

bool BellekteTutanSirDeposu::sil(const QString& ad)
{
    bellek_.remove(ad);
    bekleyen_.remove(ad);
    if (bellekte(ad))
        temiz_.insert(ad);
    return ic_->sil(ad);
}

// ---- Seçim ----

namespace {

// Süreçteki seçimler (Okur veri iş parçacığı ve Anytype iş parçacığı açılışta aynı anda seçer) tek sıradadır: yoklama ile
// taşıma birbirine karışmaz. Bilerek yıkılmaz: kapanışta bırakılan bir iş parçacığı hâlâ bekliyor olabilir.
struct SecimSirasi {
    QMutex kilit;
    std::atomic<quint64> biten{0};           // biten yoklama sayısı
    SirHatasi sonHata = SirHatasi::Yok;      // son yoklamanın hatası (kilit altında)
};

SecimSirasi& secimSirasi()
{
    static SecimSirasi* const s = new SecimSirasi;
    return *s;
}

// Okurun reddi ya da yanıtsızlık: sır düz dosyaya yazılmaz.
bool erisilemedi(SirHatasi h)
{
    return h == SirHatasi::Reddedildi || h == SirHatasi::ZamanAsimi;
}

// Kurulumun anahtar zinciriyle geçmişi: `<dosyaYolu>.zincir`, {"kullanildi": true, "silinecek": [ad…]}. Yalnız adlar, değer yok.
class ZincirKaydi {
public:
    explicit ZincirKaydi(const QString& dosyaYolu) : yol_(dosyaYolu + QStringLiteral(".zincir")) {}
    // Zincir bu kurulumda bir kez seçildi ya da orada sırrımız okundu mu: Secret Service'i hiç olmayan Linux'un hatası (QtKeychain OtherError) geçici bir
    // arızadan ayırt edilemez; hiç kullanılmadıysa orada bizim sırrımız yoktur.
    bool kullanildi() const { return oku().value(KULLANILDI).toBool(); }
    void kullanildiYaz() { degistir([](QJsonObject& o) { o.insert(KULLANILDI, true); }); }
    // Okurun sildiği ama zincirden silinemeyen adlar: yok sayılır, zincir seçilen ilk açılışta silinir.
    QStringList silinecekler() const { return oku().value(SILINECEK).toVariant().toStringList(); }
    void ekle(const QString& ad) { listele(ad, true); }
    bool cikar(const QString& ad) { return listele(ad, false); }

private:
    static inline const QString KULLANILDI = QStringLiteral("kullanildi"), SILINECEK = QStringLiteral("silinecek");
    QJsonObject oku() const
    {
        const QMutexLocker k(&dosyaKilidi());
        return dosyaOku(yol_).value_or(QJsonObject());
    }
    void degistir(const std::function<void(QJsonObject&)>& f)
    {
        const QMutexLocker k(&dosyaKilidi());
        const QJsonObject eski = dosyaOku(yol_).value_or(QJsonObject());
        QJsonObject yeni = eski;
        f(yeni);
        if (yeni != eski)
            dosyaYaz(yol_, yeni);
    }
    bool listele(const QString& ad, bool olsun)
    {
        bool vardi = false;
        degistir([&](QJsonObject& o) {
            QStringList l = o.value(SILINECEK).toVariant().toStringList();
            vardi = l.removeAll(ad) > 0;
            if (olsun)
                l.append(ad);
            if (vardi || olsun)
                o.insert(SILINECEK, QJsonArray::fromStringList(l));
        });
        return vardi;
    }
    QString yol_;
};

// sirDeposuSec'in döndürdüğü depo. duz: zincir seçildiyse sirlar.json (yalnız taşınamamış sırlar için), seçilemediyse yazımların
// gittiği dosya ya da oturum. Okuma önce duz'a, sonra zincire bakar: zincirdeki sır seçilemeyen açılışta da yok sayılmaz.
class SecilmisDepo : public SirDeposu {
public:
    SecilmisDepo(std::unique_ptr<SirDeposu> zincir, std::unique_ptr<SirDeposu> duz, const QString& dosyaYolu, bool secildi,
                 SirHatasi yoklamaHatasi)
        : zincir_(std::move(zincir)), duz_(std::move(duz)), kayit_(dosyaYolu), secildi_(secildi),
          reddedildi_(yoklamaHatasi == SirHatasi::Reddedildi)
    {
        yedekYoluAyarla(dosyaYolu);
        if (yoklamaHatasi == SirHatasi::ZamanAsimi)
            ara_.setRemainingTime(ARA_MS);
    }
    SirTuru tur() const override { return secildi_ ? zincir_->tur() : duz_->tur(); }
    SirHatasi sonHata() const override { return sonHata_; }
    SirDeposu& duzDepo() override { return secildi_ ? static_cast<SirDeposu&>(*this) : *duz_; }
    void reddiUnut() override
    {
        reddedildi_ = false;
        zincir_->reddiUnut();
    }
    bool yaz(const QString& ad, const QByteArray& deger) override
    {
        sonHata_ = SirHatasi::Yok;
        if (!secildi_)
            return duz_->yaz(ad, deger);   // silinecekse kalır: zincirdeki eskidir, sonraki açılış önce siler sonra taşır
        // Önce listeden çıkar: arada süreç ölürse yeni değer silinmesin.
        const bool silinecekti = kayit_.cikar(ad);
        if (!zincir_->yaz(ad, deger)) {
            sonHata_ = zincir_->sonHata();
            if (silinecekti && sonHata_ != SirHatasi::ZamanAsimi)   // süresi aşılan yazım yine de tamamlanabilir
                kayit_.ekle(ad);
            return false;
        }
        return duz_->sil(ad);   // yoksa sonraki açılış dosyadaki bayat değeri yeninin üstüne taşırdı
    }
    std::optional<QByteArray> oku(const QString& ad) override
    {
        sonHata_ = SirHatasi::Yok;
        if (std::optional<QByteArray> v = duz_->oku(ad))
            return v;
        if (kayit_.silinecekler().contains(ad))
            return std::nullopt;
        if (!bakilir())
            return std::nullopt;
        std::optional<QByteArray> v = zincir_->oku(ad);
        hatayiAl();
        if (v && !secildi_)
            kayit_.kullanildiYaz();   // 0.3.0'dan güncellenen kurulum: zincirde sırrımız var
        return v;
    }
    bool sil(const QString& ad) override
    {
        sonHata_ = SirHatasi::Yok;
        const bool duzden = duz_->sil(ad);
        bool zincirden = false;
        if (bakilir()) {
            zincirden = zincir_->sil(ad);
            if (!zincirden)
                zincirden = hatayiAl() == SirHatasi::Yok;   // zincir hiç olmadı: silinecek bir şey de yok
        }
        if (zincirden) {
            kayit_.cikar(ad);
        } else {
            kayit_.ekle(ad);
            qCWarning(lcSir) << "Sır anahtar zincirinden silinemedi; sonraki açılışta yeniden denenecek:" << ad;   // yalnız ad
        }
        return duzden && zincirden;
    }

private:
    static constexpr int ARA_MS = 3000;

    // Reddedildiyse okur isteyene dek, yanıtsız kaldıysa kısa bir süre zincire gidilmez (her okuma süreyi baştan harcamasın).
    bool bakilir()
    {
        if (reddedildi_)
            sonHata_ = SirHatasi::Reddedildi;
        else if (!ara_.hasExpired())
            sonHata_ = SirHatasi::ZamanAsimi;
        return sonHata_ == SirHatasi::Yok;
    }
    SirHatasi hatayiAl()
    {
        sonHata_ = zincir_->sonHata();
        if (secildi_)
            return sonHata_;
        if (sonHata_ == SirHatasi::Diger && !kayit_.kullanildi())
            sonHata_ = SirHatasi::Yok;
        else if (sonHata_ == SirHatasi::ZamanAsimi)
            ara_.setRemainingTime(ARA_MS);
        return sonHata_;
    }

    std::unique_ptr<SirDeposu> zincir_, duz_;
    ZincirKaydi kayit_;
    bool secildi_, reddedildi_;
    QDeadlineTimer ara_{0};
    SirHatasi sonHata_ = SirHatasi::Yok;
};

// Anahtar zinciri yazıp okuyup silebiliyor mu. Ad her yoklamada başkadır: ikinci bir Okur sürecinin yoklaması ya da
// önceki bir sürümden kalmış (bu imzanın değiştiremediği) bir kayıt sonucu bozmaz.
bool yokla(SirDeposu& zincir, SirHatasi& hata)
{
    const auto rastgele = [] { return QByteArray::number(QRandomGenerator::system()->generate64(), 16); };
    const QString ad = YOKLAMA_ONEKI + QString::fromLatin1(rastgele());
    const QByteArray deger = rastgele();
    const auto not_al = [&] {
        if (hata == SirHatasi::Yok)
            hata = zincir.sonHata();
    };
    const bool yazildi = zincir.yaz(ad, deger);
    not_al();
    if (!yazildi)
        return false;
    const bool okundu = zincir.oku(ad) == deger;
    not_al();
    // Yoklama değeri sonuç ne olursa olsun silinir (geride kalmasın).
    const bool silindi = zincir.sil(ad);
    not_al();
    return okundu && silindi;
}

} // namespace

std::unique_ptr<SirDeposu> sirDeposuSec(const QString& dosyaYolu, std::unique_ptr<SirDeposu> anahtarZinciri)
{
    if (anahtarZinciri) {
        SecimSirasi& sira = secimSirasi();
        const quint64 once = sira.biten.load();
        const QMutexLocker kilit(&sira.kilit);
        SirHatasi hata = SirHatasi::Yok;
        bool tamam = false;
        if (anahtarZinciri->calistigiBiliniyor()) {
            tamam = true;
        } else if (sira.biten.load() != once && erisilemedi(sira.sonHata)) {
            // Beklerken biten yoklama reddedildi ya da yanıtsız kaldı: okura yeniden sorulmaz, süre baştan harcanmaz
            // (kapanış bu iş parçacığını bekliyor olabilir).
            hata = sira.sonHata;
        } else {
            tamam = yokla(*anahtarZinciri, hata);
            sira.sonHata = tamam ? SirHatasi::Yok : hata;
            ++sira.biten;
        }
        std::unique_ptr<SirDeposu> duz;
        if (tamam) {
            ZincirKaydi kayit(dosyaYolu);
            kayit.kullanildiYaz();
            // Önce okurun sildikleri: dosyada aynı adın yeni bir değeri varsa ardından taşınır.
            for (const QString& ad : kayit.silinecekler())
                if (anahtarZinciri->sil(ad))
                    kayit.cikar(ad);
            auto dosya = std::make_unique<DosyaSirDeposu>(dosyaYolu);
            // Önceki bir açılışta (anahtar zinciri yokken) dosyaya yazılmış sırlar taşınır.
            if (QFile::exists(dosyaYolu)) {
                if (!dosyaOku(dosyaYolu)) {
                    // Bozuk dosya okunamaz, taşınamaz; silinmez (yazımdaki gibi yedeklenir; Çıkış siler).
                    bozuguYedekle(dosyaYolu);
                } else {
                    for (const QString& ad : dosya->adlar()) {
                        const std::optional<QByteArray> v = dosya->oku(ad);
                        if (v && anahtarZinciri->yaz(ad, *v) && anahtarZinciri->oku(ad) == v) {
                            kayit.cikar(ad);   // eskisi silinememiş olabilir: zincirdeki artık yenisidir, sonraki açılış silmesin
                            dosya->silDegismediyse(ad, *v);
                        }
                    }
                    if (!dosya->bossaKaldir())
                        qCWarning(lcSir) << "Sır dosyasındaki bazı değerler anahtar zincirine taşınamadı.";
                }
            }
            qCInfo(lcSir) << "Sırlar işletim sisteminin anahtar zincirinde.";
            duz = std::move(dosya);
        } else if (erisilemedi(hata)) {
            qCWarning(lcSir) << "Anahtar zincirine erişilemedi (" << (hata == SirHatasi::Reddedildi ? "reddedildi" : "yanıt yok")
                             << "); sırlar yalnız bu oturumda tutulacak.";
            duz = std::make_unique<OturumSirDeposu>(dosyaYolu);
        } else {
            qCWarning(lcSir).noquote() << "Anahtar zinciri kullanılamıyor; sırlar izni 0600 olan dosyada:" << dosyaYolu;
            duz = std::make_unique<DosyaSirDeposu>(dosyaYolu);
        }
        return std::make_unique<SecilmisDepo>(std::move(anahtarZinciri), std::move(duz), dosyaYolu, tamam, hata);
    }
    return std::make_unique<DosyaSirDeposu>(dosyaYolu);
}

} // namespace kelam
