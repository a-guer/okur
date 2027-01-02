#include "cekirdek/esitleme/EsitlemeSunucusu.h"

#include "cekirdek/esitleme/Paket.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QCoreApplication>
#include <QThread>
#include <atomic>
#include <QWaitCondition>

#include <chrono>

namespace kelam {

SunucuHatasi::SunucuHatasi(int durum_, QString kod_, QString ileti_, std::optional<int> index_,
                           std::optional<qint64> alinan_)
    : std::runtime_error("Sunucu hatası " + std::to_string(durum_) + " " + kod_.toStdString()),
      durum(durum_), kod(std::move(kod_)), ileti(std::move(ileti_)), index(index_), alinan(alinan_)
{
}

// ---- JsonIstemcisi ----

namespace {

// Bir çağrının ağ iş parçacığıyla paylaşılan durumu. cevap yalnız ağ iş parçacığında okunur/yazılır.
struct Bekleme {
    QMutex kilit;
    QWaitCondition kosul;
    bool bitti = false;
    bool agHatasi = false;
    bool cokBuyuk = false;   // yanıt çağıranın sınırını aştı
    int durum = 0;
    QByteArray govde;
    QByteArray baslik;   // istenen yanıt başlığı (yanitliCagir)
    QPointer<QNetworkReply> cevap;
};

// QNetworkReply'nin ağ katmanı hataları (bağlantı, zaman aşımı, iptal, TLS, vekil): 1–199.
bool agKatmani(QNetworkReply::NetworkError h)
{
    return h != QNetworkReply::NoError && int(h) < 200;
}

} // namespace

struct JsonIstemcisi::Ic {
    QUrl sunucu;
    int zamanAsimiMs;
    AgIptali iptal;
    QThread is;
    QObject* isci = nullptr;                 // ağ iş parçacığında yaşar
    QNetworkAccessManager* erisim = nullptr; // isci'nin çocuğu, ağ iş parçacığında kurulur
};

JsonIstemcisi::JsonIstemcisi(QUrl sunucu, int zamanAsimiMs, AgIptali iptal) : ic_(std::make_unique<Ic>())
{
    if (!sunucu.path().endsWith(u'/'))
        sunucu.setPath(sunucu.path() + u'/');
    ic_->sunucu = std::move(sunucu);
    ic_->zamanAsimiMs = zamanAsimiMs;
    ic_->iptal = std::move(iptal);
    ic_->is.setObjectName(QStringLiteral("kelam-ag"));
    ic_->isci = new QObject;
    ic_->isci->moveToThread(&ic_->is);
    QObject::connect(&ic_->is, &QThread::finished, ic_->isci, &QObject::deleteLater);
    ic_->is.start();
}

JsonIstemcisi::~JsonIstemcisi()
{
    // Süren yanıtlar erisim'le (isci'nin çocuğu) birlikte ağ iş parçacığında silinir.
    ic_->is.quit();
    ic_->is.wait();
}

QJsonObject JsonIstemcisi::cagir(const QByteArray& yontem, const QString& yol, const QString& token,
                                 const std::optional<QByteArray>& govde, qint64 enCokBayt)
{
    const QByteArray ham = istekYap(yontem, yol, token, govde, "application/json", "application/json", enCokBayt);
    if (ham.trimmed().isEmpty())
        return {};
    const QJsonDocument belge = QJsonDocument::fromJson(ham);
    if (!belge.isObject())
        throw AgHatasi("Geçersiz sunucu yanıtı");
    return belge.object();
}

QByteArray JsonIstemcisi::hamCagir(const QByteArray& yontem, const QString& yol, const QString& token,
                                   const std::optional<QByteArray>& govde, const QByteArray& icerikTuru,
                                   qint64 enCokBayt)
{
    return istekYap(yontem, yol, token, govde, icerikTuru, "*/*", enCokBayt);
}

JsonIstemcisi::Yanit JsonIstemcisi::yanitliCagir(const QByteArray& yontem, const QString& yol, const QString& token,
                                                 const std::optional<QByteArray>& govde, const QByteArray& icerikTuru,
                                                 qint64 enCokBayt, const QByteArray& baslikAdi)
{
    Yanit y;
    y.govde = istekYap(yontem, yol, token, govde, icerikTuru, "*/*", enCokBayt, &y.durum, baslikAdi, &y.baslik);
    return y;
}

namespace {
std::atomic<bool> guiDenetimiAcik{false};
}

void JsonIstemcisi::guiIsParcacigiDenetimi(bool acik)
{
    guiDenetimiAcik = acik;
}

QByteArray JsonIstemcisi::istekYap(const QByteArray& yontem, const QString& yol, const QString& token,
                                   const std::optional<QByteArray>& govde, const QByteArray& icerikTuru,
                                   const QByteArray& kabul, qint64 enCokBayt, int* durumCikti,
                                   const QByteArray& baslikAdi, QByteArray* baslikCikti)
{
    Q_ASSERT_X(QThread::currentThread() != &ic_->is, "JsonIstemcisi", "ağ iş parçacığında çağrılmaz");
    Q_ASSERT_X(!guiDenetimiAcik.load() || !QCoreApplication::instance()
                   || QThread::currentThread() != QCoreApplication::instance()->thread(),
               "JsonIstemcisi", "GUI iş parçacığında çağrılmaz (bloklar)");
    if (ic_->iptal && ic_->iptal())
        throw AgHatasi("Ağ çağrısı iptal edildi");
    auto b = std::make_shared<Bekleme>();
    Ic* ic = ic_.get();
    const QUrl adres = ic->sunucu.resolved(QUrl(yol));
    const bool gonderildi = QMetaObject::invokeMethod(ic->isci, [ic, b, adres, yontem, token, govde, icerikTuru, kabul,
                                                                       enCokBayt, baslikAdi] {
        if (!ic->erisim) {
            ic->erisim = new QNetworkAccessManager(ic->isci);
            ic->erisim->setProxy(QNetworkProxy::NoProxy);   // tailnet adresi; sistem vekili oraya ulaşamaz
        }
        QNetworkRequest istek(adres);
        istek.setTransferTimeout(std::chrono::milliseconds(ic->zamanAsimiMs));
        // Qt 6 varsayılanı NoLessSafeRedirectPolicy başka kökene de izler: Okur sunucusuna giden istek izlemez.
        istek.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        istek.setRawHeader("Accept", kabul);
        if (!token.isEmpty())
            istek.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        if (enCokBayt > 0)
            istek.setRawHeader("Accept-Encoding", "identity");   // açılınca büyüyen yanıt sınırı dolanmasın
        QNetworkReply* cevap;
        if (govde) {
            istek.setHeader(QNetworkRequest::ContentTypeHeader, icerikTuru);
            cevap = ic->erisim->sendCustomRequest(istek, yontem, *govde);
        } else {
            cevap = ic->erisim->sendCustomRequest(istek, yontem);
        }
        b->cevap = cevap;
        if (enCokBayt > 0) {
            const auto denetle = [b, cevap, enCokBayt] {
                if (cevap->bytesAvailable() <= enCokBayt
                    && cevap->header(QNetworkRequest::ContentLengthHeader).toLongLong() <= enCokBayt)
                    return;
                {
                    QMutexLocker k(&b->kilit);
                    b->cokBuyuk = true;
                }
                cevap->abort();   // finished'i hemen yayar
            };
            QObject::connect(cevap, &QNetworkReply::metaDataChanged, cevap, denetle);
            QObject::connect(cevap, &QNetworkReply::readyRead, cevap, denetle);
        }
        QObject::connect(cevap, &QNetworkReply::finished, cevap, [b, cevap, baslikAdi] {
            const QVariant durum = cevap->attribute(QNetworkRequest::HttpStatusCodeAttribute);
            QMutexLocker k(&b->kilit);
            if (b->cokBuyuk) {
                b->durum = durum.toInt();
            } else if (agKatmani(cevap->error()) || !durum.isValid()) {
                b->agHatasi = true;
            } else {
                b->durum = durum.toInt();
                b->govde = cevap->readAll();
                if (!baslikAdi.isEmpty())
                    b->baslik = cevap->rawHeader(baslikAdi);
            }
            b->bitti = true;
            b->kosul.wakeAll();
            cevap->deleteLater();
        });
    }, Qt::QueuedConnection);
    if (!gonderildi)
        throw AgHatasi("Ağ iş parçacığına ulaşılamadı");

    {
        QMutexLocker k(&b->kilit);
        while (!b->bitti) {
            b->kosul.wait(&b->kilit, 25);
            if (!b->bitti && ic->iptal && ic->iptal()) {
                k.unlock();
                QMetaObject::invokeMethod(ic->isci, [b] {
                    if (b->cevap)
                        b->cevap->abort();
                }, Qt::QueuedConnection);
                throw AgHatasi("Ağ çağrısı iptal edildi");
            }
        }
    }
    if (b->cokBuyuk)
        throw SunucuHatasi(b->durum, QStringLiteral("yanit_cok_buyuk"), {});
    if (b->agHatasi)
        throw AgHatasi("Sunucuya ulaşılamadı");
    if (b->durum < 200 || b->durum > 299) {
        const QJsonObject h = QJsonDocument::fromJson(b->govde).object();
        std::optional<int> index;
        if (h.value(u"index").isDouble())
            index = h.value(u"index").toInt();
        throw SunucuHatasi(b->durum, h.value(u"error").toString(), h.value(u"message").toString(), index,
                           h.value(u"alinan").isDouble() ? std::optional<qint64>(h.value(u"alinan").toInteger())
                                                         : std::nullopt);
    }
    if (durumCikti)
        *durumCikti = b->durum;
    if (baslikCikti)
        *baslikCikti = b->baslik;
    return b->govde;
}

// ---- HttpEsitlemeSunucusu ----

namespace {

[[noreturn]] void gecersiz()
{
    throw AgHatasi("Geçersiz sunucu yanıtı");
}

QString metin(const QJsonObject& o, QStringView ad)
{
    const QJsonValue v = o.value(ad);
    if (!v.isString())
        gecersiz();
    return v.toString();
}

qint64 sayi(const QJsonObject& o, QStringView ad, std::optional<qint64> varsayilan = std::nullopt)
{
    const QJsonValue v = o.value(ad);
    if (v.isDouble())
        return v.toInteger();
    if (v.isUndefined() && varsayilan)
        return *varsayilan;
    gecersiz();
}

UzakKayit kayit(const QJsonObject& r, qint64 seq)
{
    UzakKayit k;
    k.ns = metin(r, u"ns");
    k.key = metin(r, u"key");
    k.hlc = metin(r, u"hlc");
    k.silindi = r.value(u"deleted").toBool(false);
    k.seq = seq;
    if (!k.silindi && r.value(u"doc").isObject())
        k.doc = r.value(u"doc").toObject();
    return k;
}

} // namespace

CekYaniti cekYanitiCoz(const QJsonObject& y, qint64 since)
{
    if (!y.value(u"changes").isArray())
        gecersiz();
    CekYaniti yanit;
    for (const QJsonValue& v : y.value(u"changes").toArray()) {
        if (!v.isObject())
            gecersiz();
        const QJsonObject r = v.toObject();
        yanit.degisiklikler.append(kayit(r, sayi(r, u"seq")));
    }
    yanit.next = sayi(y, u"next", since);
    yanit.more = y.value(u"more").toBool(false);
    yanit.epoch = sayi(y, u"epoch", 0);
    return yanit;
}

HttpEsitlemeSunucusu::HttpEsitlemeSunucusu(QUrl sunucu, QString token, int zamanAsimiMs, AgIptali iptal)
    : istemci_(std::move(sunucu), zamanAsimiMs, std::move(iptal)), token_(std::move(token))
{
}

HttpEsitlemeSunucusu::~HttpEsitlemeSunucusu() = default;

qint64 HttpEsitlemeSunucusu::onay(bool kabul)
{
    const QJsonObject govde{{QStringLiteral("version"), ONAY_SURUMU}, {QStringLiteral("accepted"), kabul}};
    const QJsonObject y = istemci_.cagir("POST", QStringLiteral("v1/sync/consent"), token_,
                                         QJsonDocument(govde).toJson(QJsonDocument::Compact));
    return sayi(y, u"epoch");
}

GonderYaniti HttpEsitlemeSunucusu::gonder(const QList<GidenDegisiklik>& degisiklikler)
{
    const QJsonObject y = istemci_.cagir("POST", QStringLiteral("v1/sync/push"), token_, paket::govde(degisiklikler));
    if (!y.value(u"results").isArray())
        gecersiz();
    const QJsonArray sonuclar = y.value(u"results").toArray();
    if (sonuclar.size() != degisiklikler.size())
        gecersiz();
    GonderYaniti yanit;
    yanit.epoch = sayi(y, u"epoch", 0);
    for (const QJsonValue& v : sonuclar) {
        if (!v.isObject())
            gecersiz();
        const QJsonObject r = v.toObject();
        GonderSonucu s;
        s.ns = metin(r, u"ns");
        s.key = metin(r, u"key");
        if (!r.value(u"accepted").isBool())
            gecersiz();
        s.kabul = r.value(u"accepted").toBool();
        s.seq = sayi(r, u"seq", 0);
        if (!s.kabul && r.value(u"hlc").isString())
            s.kazanan = kayit(r, s.seq);
        yanit.sonuclar.append(s);
    }
    return yanit;
}

CekYaniti HttpEsitlemeSunucusu::cek(qint64 since, int limit)
{
    return cekYanitiCoz(istemci_.cagir("GET", QStringLiteral("v1/sync/pull?since=%1&limit=%2").arg(since).arg(limit), token_),
                        since);
}

void HttpEsitlemeSunucusu::blobKoy(const QString& sha, const QByteArray& veri)
{
    const QJsonObject govde{{QStringLiteral("data"), QString::fromLatin1(veri.toBase64())}};
    istemci_.cagir("PUT", QStringLiteral("v1/sync/blob/") + sha, token_, QJsonDocument(govde).toJson(QJsonDocument::Compact));
}

std::optional<QByteArray> HttpEsitlemeSunucusu::blobAl(const QString& sha)
{
    QJsonObject y;
    try {
        y = istemci_.cagir("GET", QStringLiteral("v1/sync/blob/") + sha, token_);
    } catch (const SunucuHatasi& h) {
        if (h.durum == 404)
            return std::nullopt;
        throw;
    }
    const auto cozum = QByteArray::fromBase64Encoding(metin(y, u"data").toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!cozum)
        gecersiz();
    return *cozum;
}

HesapDurumu HttpEsitlemeSunucusu::hesapDurumu()
{
    const QJsonObject y = istemci_.cagir("GET", QStringLiteral("v1/inbox"), token_);
    return HesapDurumu{int(sayi(y, u"syncConsent", 0)), sayi(y, u"syncEpoch", 0)};
}

} // namespace kelam
