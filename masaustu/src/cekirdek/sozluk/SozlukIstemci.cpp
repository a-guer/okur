#include "cekirdek/sozluk/SozlukIstemci.h"

#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QThread>
#include <QTimer>

#include <chrono>
#include <utility>

Q_LOGGING_CATEGORY(lcSozlukIstemci, "kelam.sozluk.istemci")

namespace kelam {
namespace {

// QNetworkReply'nin ağ katmanı hataları (bağlantı, zaman aşımı, iptal, TLS, vekil): 1–199. 200 ve üstü HTTP
// durumundan türetilmiştir (EsitlemeSunucusu ile aynı ayrım).
bool agKatmani(QNetworkReply::NetworkError h)
{
    return h != QNetworkReply::NoError && int(h) < 200;
}

// Taban adres: geçerli, http/https ve sunuculu olmalı (Android toHttpUrlOrNull). Sorgu ve parça atılır.
std::optional<QUrl> taban(const QUrl& adres)
{
    if (!adres.isValid() || adres.host().isEmpty())
        return std::nullopt;
    const QString sema = adres.scheme().toLower();
    if (sema != QLatin1String("http") && sema != QLatin1String("https"))
        return std::nullopt;
    return adres.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment);
}

} // namespace

struct SozlukIstemci::Cagri {
    QUrl url;
    QByteArray govde;   // boş değilse POST
    bool post = false;
    Geri geri;
    int deneme = 0;
};

QUrl SozlukIstemci::varsayilanAdres()
{
    const QString ortam = qEnvironmentVariable("KELAM_SOZLUK_SUNUCU").trimmed();
    if (!ortam.isEmpty())
        return QUrl(ortam);
    const auto baglanti = baglantiDosyasi::etkin();
    return baglanti ? baglanti->sozlukSunucusu : QUrl();
}

SozlukIstemci::SozlukIstemci(std::function<QUrl()> adres, SozlukSureleri sureler, QObject* ebeveyn)
    : QObject(ebeveyn), adres_(std::move(adres)), sureler_(sureler)
{
}

SozlukIstemci::~SozlukIstemci()
{
    hepsiniKes();
}

void SozlukIstemci::saglik(std::function<void(bool)> geri)
{
    cagir({QStringLiteral("v1"), QStringLiteral("saglik")}, {},
          [geri = std::move(geri)](CevapTuru tur, const QByteArray&) { geri(tur == CevapTuru::Tamam); });
}

void SozlukIstemci::bak(const BakIstegi& istek, Geri geri)
{
    // Sunucunun 400 vereceği istek hiç gönderilmez: boş ya da 64 kod noktasından uzun kelime bulunamadı sayılır.
    if (istek.kelime.trimmed().isEmpty() || istek.kelime.toUcs4().size() > EN_UZUN_KELIME) {
        sonradan([geri = std::move(geri)] { geri(CevapTuru::Yok, {}); });
        return;
    }
    const QJsonObject govde{{QStringLiteral("kelime"), istek.kelime},
                            {QStringLiteral("sol"), istek.sol},
                            {QStringLiteral("sag"), istek.sag},
                            {QStringLiteral("genis_sol"), istek.genisSol},
                            {QStringLiteral("genis_sag"), istek.genisSag},
                            // Madde içi deyimi ve `kelime_maddeleri`ni ayırt eden uygulama; alan yoksa sunucu eski uygulamaya göre cevap verir.
                            {QStringLiteral("surum"), 2}};
    cagir({QStringLiteral("v1"), QStringLiteral("bak")}, QJsonDocument(govde).toJson(QJsonDocument::Compact),
          std::move(geri));
}

void SozlukIstemci::ifade(const BakIstegi& istek, Geri geri)
{
    const QString duzgun = ifadeDuzelt(istek.kelime);
    if (secimTuru(duzgun) != SecimTuru::Obek) {
        sonradan([geri = std::move(geri)] { geri(CevapTuru::Yok, {}); });
        return;
    }
    const QJsonObject govde{{QStringLiteral("ifade"), duzgun},
                            {QStringLiteral("genis_sol"), istek.genisSol},
                            {QStringLiteral("genis_sag"), istek.genisSag}};
    cagir({QStringLiteral("v1"), QStringLiteral("ifade")}, QJsonDocument(govde).toJson(QJsonDocument::Compact), std::move(geri));
}

void SozlukIstemci::tdvMadde(const QString& slug, Geri geri)
{
    cagir({QStringLiteral("v1"), QStringLiteral("tdv"), slug}, {}, std::move(geri));
}

void SozlukIstemci::kubbealtiMadde(const QString& id, Geri geri)
{
    cagir({QStringLiteral("v1"), QStringLiteral("kubbealti"), id}, {}, std::move(geri));
}

void SozlukIstemci::hepsiniKes()
{
    kesildi_ = true;
    const QSet<QNetworkReply*> suren = std::exchange(suren_, {});
    for (QNetworkReply* r : suren) {
        r->disconnect(this);   // finished geri çağrıyı tetiklemesin
        r->abort();
        r->deleteLater();
    }
}

void SozlukIstemci::sonradan(std::function<void()> f)
{
    // Geri çağrı hiçbir zaman çağrının içinde gelmez (çağıran istek kimliğini önce saklayabilsin).
    QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection);
}

void SozlukIstemci::cagir(const QStringList& yol, const QByteArray& postGovdesi, Geri geri)
{
    const std::optional<QUrl> t = kesildi_ ? std::nullopt : taban(adres_ ? adres_() : QUrl());
    if (!t) {
        sonradan([geri = std::move(geri)] { geri(CevapTuru::Ulasilamadi, {}); });
        return;
    }
    // Yol parçaları yüzde kodlanır ("a b" → a%20b, "/" → %2F): parça sınırları sunucuda korunur.
    QByteArray yolMetni = t->path(QUrl::FullyEncoded).toUtf8();
    while (yolMetni.endsWith('/'))   // "http://h:p/" → "/v1/…" (StripTrailingSlash kök "/"u bırakır)
        yolMetni.chop(1);
    for (const QString& parca : yol)
        yolMetni += '/' + QUrl::toPercentEncoding(parca);
    QUrl url = *t;
    url.setPath(QString::fromLatin1(yolMetni), QUrl::StrictMode);
    if (!url.isValid()) {
        sonradan([geri = std::move(geri)] { geri(CevapTuru::Ulasilamadi, {}); });
        return;
    }
    auto c = std::make_shared<Cagri>();
    c->url = url;
    c->post = !postGovdesi.isNull();
    c->govde = postGovdesi;
    c->geri = std::move(geri);
    gonder(c);
}

void SozlukIstemci::gonder(const std::shared_ptr<Cagri>& c)
{
    Q_ASSERT(thread() == QThread::currentThread());   // ağ yalnız istemcinin (sözlük) iş parçacığında
    if (!erisim_) {
        erisim_ = new QNetworkAccessManager(this);
        erisim_->setProxy(QNetworkProxy::NoProxy);   // tailnet adresi; sistem vekili oraya ulaşamaz
    }
    ++c->deneme;
    QNetworkRequest istek(c->url);
    // Okuma: veri alışverişi olmadan okumaMs geçerse aktarım kesilir (sunucunun YZ beklemesi 15 sn).
    istek.setTransferTimeout(std::chrono::milliseconds(sureler_.okumaMs));
    QNetworkReply* cevap;
    if (c->post) {
        istek.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json; charset=utf-8"));
        cevap = erisim_->post(istek, c->govde);
    } else {
        cevap = erisim_->get(istek);
    }
    suren_.insert(cevap);
    QElapsedTimer sure;
    sure.start();

    // Bağlanma: istek baglanmaMs içinde gönderilemediyse (bağlantı kurulamadı) kesilir.
    auto gonderildi = std::make_shared<bool>(false);
    connect(cevap, &QNetworkReply::requestSent, this, [gonderildi] { *gonderildi = true; });
    QTimer::singleShot(sureler_.baglanmaMs, cevap, [cevap, gonderildi] {
        if (!*gonderildi && cevap->isRunning())
            cevap->abort();
    });

    connect(cevap, &QNetworkReply::finished, this, [this, c, cevap, sure] {
        suren_.remove(cevap);
        cevap->deleteLater();
        const QNetworkReply::NetworkError hata = cevap->error();
        if (agKatmani(hata)) {
            // Ağ hatası: ilk deneme kısa sürdüyse (tünel yeniden kuruluyordu) bir kez daha; uzun sürdüyse
            // (zaman aşımı) beklemeyi ikiye katlamaz. Qt de (QNetworkAccessManager) kapanmış kalıcı bağlantıda isteği
            // bize söylemeden yeniden gönderebilir: sunucu aynı isteği birden çok kez görebilir (istekler yan etkisiz).
            if (c->deneme == 1 && !kesildi_ && sure.elapsed() < sureler_.tekrarSiniriMs) {
                qCDebug(lcSozlukIstemci) << "Ağ hatası, yeniden deneniyor:" << hata;
                gonder(c);
                return;
            }
            qCDebug(lcSozlukIstemci) << "Sözlük sunucusuna ulaşılamadı:" << hata;
            c->geri(CevapTuru::Ulasilamadi, {});
            return;
        }
        const int durum = cevap->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (durum >= 200 && durum < 300) {
            QByteArray govde = cevap->readAll();
            // Tamam ayrıştırılabilir JSON nesnesidir (captive portal / vekil HTML'i Ulaşılamadı).
            if (sozluk_json::nesneMi(govde))
                c->geri(CevapTuru::Tamam, std::move(govde));
            else
                c->geri(CevapTuru::Ulasilamadi, {});
            return;
        }
        // 400: sunucu isteği geçersiz buldu (boş / uzun kelime) — "bulunamadı", "ulaşılamadı" değil.
        c->geri(durum == 404 || durum == 400 ? CevapTuru::Yok : CevapTuru::Ulasilamadi, {});
    });
}

} // namespace kelam
