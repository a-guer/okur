#include "cekirdek/sozluk/SozlukIstemci.h"

#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <QElapsedTimer>
#include <QIODevice>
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

#include <algorithm>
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

namespace {

// Bir kez okunan gövde. Qt, cevap gelmeden kopan bağlantıda isteği kendiliğinden yeniden gönderir; başa dönemeyen gövdeyi gönderemez ve
// hata verir (tdv-sor: aynı soru iki kez hak yemesin).
class TekOkunanGovde : public QIODevice {
public:
    TekOkunanGovde(const QByteArray& govde, QObject* ebeveyn) : QIODevice(ebeveyn), govde_(govde) { open(QIODevice::ReadOnly | QIODevice::Unbuffered); }
    qint64 size() const override { return govde_.size(); }
    bool reset() override { return false; }

protected:
    qint64 readData(char* hedef, qint64 enCok) override
    {
        const qint64 n = std::min(enCok, qint64(govde_.size()) - okunan_);
        if (n <= 0)
            return enCok > 0 ? -1 : 0;
        std::copy_n(govde_.constData() + okunan_, n, hedef);
        okunan_ += n;
        return n;
    }
    qint64 writeData(const char*, qint64) override { return -1; }

private:
    const QByteArray govde_;
    qint64 okunan_ = 0;
};

} // namespace

struct SozlukIstemci::Cagri {
    QUrl url;
    QByteArray govde;   // boş değilse POST
    bool post = false;
    bool dizi = false;
    bool tekDeneme = false;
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

void SozlukIstemci::kayitsizAc(std::function<void(KayitsizDestek)> bildir)
{
    kayitsiz_ = true;
    destekBildir_ = std::move(bildir);
}

void SozlukIstemci::destekYap(KayitsizDestek destek, const QUrl& adres)
{
    destekAdresi_ = adres;
    if (std::exchange(destek_, destek) != destek && destekBildir_)
        destekBildir_(destek);
}

void SozlukIstemci::saglikCevabi(const QUrl& adres, CevapTuru tur, const QByteArray& govde)
{
    if (tur == CevapTuru::Tamam && tdvSorBildir_)
        tdvSorBildir_(sozluk_json::tdvSorVar(govde), sozluk_json::tdvSorGenelVar(govde));
    if (!kayitsiz_)
        return;
    const bool var = tur == CevapTuru::Tamam && QJsonDocument::fromJson(govde).object().value(u"kayitsiz") == QJsonValue(true);
    // Cevap vermeyen (ya da sağlık yerine başka şey dönen) sunucunun ne desteklediği bilinmez.
    destekYap(var ? KayitsizDestek::Var : tur == CevapTuru::Tamam ? KayitsizDestek::Yok : KayitsizDestek::Bilinmiyor, adres);
}

void SozlukIstemci::destekSor(const QUrl& adres)
{
    adreseCagir(adres, {QStringLiteral("v1"), QStringLiteral("saglik")}, {}, [this, adres](CevapTuru tur, const QByteArray& govde) {
        saglikCevabi(adres, tur, govde);
        const bool var = destek_ == KayitsizDestek::Var;
        QList<Bekleyen> bunlar;
        for (qsizetype i = 0; i < destekBekleyen_.size();) {
            if (destekBekleyen_[i].adres == adres)
                bunlar << destekBekleyen_.takeAt(i);
            else
                ++i;
        }
        for (const Bekleyen& b : bunlar)
            b.sonra(var);
    });
}

QJsonObject SozlukIstemci::govdeyeIsaret(QJsonObject govde) const
{
    if (kayitsiz_)
        govde.insert(QStringLiteral("kayitsiz"), true);
    return govde;
}

void SozlukIstemci::saglik(std::function<void(bool)> geri)
{
    const QUrl adres = adres_ ? adres_() : QUrl();
    adreseCagir(adres, {QStringLiteral("v1"), QStringLiteral("saglik")}, {},
                [this, adres, geri = std::move(geri)](CevapTuru tur, const QByteArray& govde) {
                    saglikCevabi(adres, tur, govde);
                    geri(tur == CevapTuru::Tamam);
                });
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
    cagir({QStringLiteral("v1"), QStringLiteral("bak")}, QJsonDocument(govdeyeIsaret(govde)).toJson(QJsonDocument::Compact),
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
    cagir({QStringLiteral("v1"), QStringLiteral("ifade")}, QJsonDocument(govdeyeIsaret(govde)).toJson(QJsonDocument::Compact),
          std::move(geri));
}

void SozlukIstemci::tdvMadde(const QString& slug, Geri geri)
{
    cagir({QStringLiteral("v1"), QStringLiteral("tdv"), slug}, {}, std::move(geri));
}

void SozlukIstemci::kubbealtiMadde(const QString& id, Geri geri)
{
    cagir({QStringLiteral("v1"), QStringLiteral("kubbealti"), id}, {}, std::move(geri));
}

void SozlukIstemci::oneri(const QString& q, Geri geri)
{
    // QUrlQuery '+' işaretini kaçırmaz; sunucu onu boşluk okurdu.
    cagir({QStringLiteral("v1"), QStringLiteral("oneri")}, {}, std::move(geri), {"q=" + QUrl::toPercentEncoding(q), true});
}

void SozlukIstemci::tdvSor(const QString& soru, const QString& slug, Geri geri, bool kayitsiz)
{
    QJsonObject govde{{QStringLiteral("soru"), soru}, {QStringLiteral("kayitsiz"), kayitsiz}};
    if (!slug.isEmpty())
        govde.insert(QStringLiteral("slug"), slug);
    cagir({QStringLiteral("v1"), QStringLiteral("tdv-sor")}, QJsonDocument(govdeyeIsaret(govde)).toJson(QJsonDocument::Compact),
          std::move(geri), {.tekDeneme = true});
}

void SozlukIstemci::kok(const QString& id, Geri geri)
{
    cagir({QStringLiteral("v1"), QStringLiteral("kok"), id}, {}, std::move(geri));
}

void SozlukIstemci::hepsiniKes()
{
    kesildi_ = true;
    destekBekleyen_.clear();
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

void SozlukIstemci::cagir(const QStringList& yol, const QByteArray& postGovdesi, Geri geri, const SozlukIstekEki& ek)
{
    const QUrl adres = adres_ ? adres_() : QUrl();
    if (!kayitsiz_) {
        adreseCagir(adres, yol, postGovdesi, std::move(geri), ek);
        return;
    }
    // İstek, kabulü görülen adrese gider (arada adres değişse de).
    auto gonder = [this, adres, yol, postGovdesi, ek, geri = std::move(geri)](bool var) {
        if (!var) {
            geri(CevapTuru::Ulasilamadi, {});
            return;
        }
        adreseCagir(adres, yol, postGovdesi, [this, adres, geri](CevapTuru tur, const QByteArray& govde) {
            if (tur == CevapTuru::Ulasilamadi && destekAdresi_ == adres)
                destekYap(KayitsizDestek::Bilinmiyor, adres);
            geri(tur, govde);
        }, ek);
    };
    if (destek_ == KayitsizDestek::Var && destekAdresi_ == adres) {
        gonder(true);
        return;
    }
    const bool soruluyor = std::any_of(destekBekleyen_.cbegin(), destekBekleyen_.cend(),
                                       [&](const Bekleyen& b) { return b.adres == adres; });
    destekBekleyen_ << Bekleyen{adres, std::move(gonder)};
    if (!soruluyor)
        destekSor(adres);
}

void SozlukIstemci::adreseCagir(const QUrl& adres, const QStringList& yol, const QByteArray& postGovdesi, Geri geri,
                                const SozlukIstekEki& ek)
{
    const std::optional<QUrl> t = kesildi_ ? std::nullopt : taban(adres);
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
    if (!ek.sorgu.isEmpty())
        url.setQuery(QString::fromLatin1(ek.sorgu), QUrl::StrictMode);
    if (!url.isValid()) {
        sonradan([geri = std::move(geri)] { geri(CevapTuru::Ulasilamadi, {}); });
        return;
    }
    auto c = std::make_shared<Cagri>();
    c->url = url;
    c->post = !postGovdesi.isNull();
    c->govde = postGovdesi;
    c->dizi = ek.dizi;
    c->tekDeneme = ek.tekDeneme;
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
        if (c->tekDeneme) {
            auto* govde = new TekOkunanGovde(c->govde, this);
            cevap = erisim_->post(istek, govde);
            govde->setParent(cevap);
        } else {
            cevap = erisim_->post(istek, c->govde);
        }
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
            if (c->deneme == 1 && !c->tekDeneme && !kesildi_ && sure.elapsed() < sureler_.tekrarSiniriMs) {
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
            // Tamam, ucun beklenen biçimdeki JSON'udur (captive portal / vekil HTML'i Ulaşılamadı).
            if (c->dizi ? sozluk_json::diziMi(govde) : sozluk_json::nesneMi(govde))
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
