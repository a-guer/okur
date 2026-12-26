#include "cekirdek/baglanti/GuvenliIndirici.h"

#include "cekirdek/Surum.h"
#include "cekirdek/baglanti/ResimTuru.h"

#include <QDeadlineTimer>
#include <QHostInfo>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QWaitCondition>

#include <atomic>

namespace kelam::baglanti {

namespace {

constexpr int DILIM_MS = 25;
constexpr qint64 OKUMA_TAMPONU = 256 * 1024;
const QByteArray SAYFA_KABUL = QByteArrayLiteral("text/html,application/xhtml+xml;q=0.9");
const QByteArray RESIM_KABUL = QByteArrayLiteral("image/webp,image/png,image/jpeg,image/gif;q=0.9");
const QByteArray DILLER = QByteArrayLiteral("tr, en;q=0.8");

// Çerez ne gönderilir ne saklanır (istek öznitelikleri de Manual; bu ikinci güvence).
class BosKavanoz : public QNetworkCookieJar {
public:
    using QNetworkCookieJar::QNetworkCookieJar;
    QList<QNetworkCookie> cookiesForUrl(const QUrl&) const override { return {}; }
    bool setCookiesFromUrl(const QList<QNetworkCookie>&, const QUrl&) override { return false; }
};

enum class Son { Suruyor, Tamam, Ag, Sertifika, BaglantiSuresi, CokBuyuk, Kesildi };

// Bir çağrının (sayfa ya da resim listesi) ağ iş parçacığıyla paylaşılan durumu.
struct Ortak {
    QMutex kilit;
    QWaitCondition kosul;
    qint64 toplam = 0;         // resimlerde: ağdan okunan bütün gövde baytları (B24: başarısızlar düşülmez)
    qint64 toplamAzami = -1;   // -1: sınırsız (sayfa)
};

// Tek HTTP GET. Girdiler gönderilmeden yazılır; çıktılar Ortak::kilit altında, son Suruyor'dan çıkınca değişmez.
struct Alis {
    QUrl hedef;            // https://<ip>:<kapı>/yol?sorgu
    QByteArray host;       // özgün ad (Host başlığı)
    QString dogrulamaAdi;  // sertifika bu ada göre doğrulanır
    QByteArray kabul, referer, ajan;
    qint64 sinir = 0;      // açılmış gövde sınırı
    int baglantiMs = BAGLANTI_SURESI_MS;
    bool toplamaSayilir = false;   // resim isteği (toplama sayılır, baş baytı denetlenir)

    Son son = Son::Suruyor;
    bool kes = false, sslHatasi = false, toplamAsildi = false, basDenetlendi = false;
    int durum = 0;
    QByteArray konum, icerikTuru, govde;
    qint64 okunan = 0;
    QPointer<QNetworkReply> cevap;   // yalnız ağ iş parçacığında
};

constexpr qsizetype RESIM_BASI = 16;

// Yanıtı sonucu belli olur olmaz bitirir ve bağlantıyı keser (gövdenin kalanı okunmaz, bağlantı yeniden kullanılmaz).
// Kilit tutulurken çağrılır; abort çağıran kilidi bıraktıktan sonra yapar.
void sonucuYaz(Ortak& o, Alis& a, QNetworkReply* c)
{
    a.durum = c->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    a.konum = c->rawHeader("Location");
    a.icerikTuru = c->rawHeader("Content-Type");
    a.son = Son::Tamam;
    o.kosul.wakeAll();
}

// Gövdeyi sınırla okur: sınırı en çok 1 bayt aşınca keser. Resimde ilk 16 bayt resim değilse orada keser.
// false: yanıt kesildi.
bool oku(Ortak& o, Alis& a, QNetworkReply* c)
{
    while (c->bytesAvailable() > 0) {
        const qint64 istenen = std::max<qint64>(1, std::min(c->bytesAvailable(), a.sinir - a.okunan + 1));
        const QByteArray parca = c->read(istenen);
        if (parca.isEmpty())
            break;
        QMutexLocker k(&o.kilit);
        if (a.son != Son::Suruyor)
            return false;
        a.okunan += parca.size();
        bool asti = a.okunan > a.sinir;
        if (a.toplamaSayilir && o.toplamAzami >= 0) {
            o.toplam += parca.size();   // B24: ağdan okunan her bayt, sınırı aşan parça dahil
            if (o.toplam > o.toplamAzami) {
                asti = true;
                a.toplamAsildi = true;
            }
        }
        if (asti) {
            a.son = Son::CokBuyuk;
            o.kosul.wakeAll();
            k.unlock();
            c->abort();
            return false;
        }
        a.govde.append(parca);
        if (a.toplamaSayilir && !a.basDenetlendi && a.govde.size() >= RESIM_BASI) {
            a.basDenetlendi = true;
            if (resimTuru(a.govde.left(RESIM_BASI)).isEmpty()) {
                sonucuYaz(o, a, c);   // çağıran ResimGecersiz sayar
                k.unlock();
                c->abort();
                return false;
            }
        }
    }
    return true;
}

std::optional<Hata> sonHatasi(Son son)
{
    switch (son) {
    case Son::Tamam: return std::nullopt;
    case Son::Ag: return Hata::Ulasilamadi;
    case Son::Sertifika: return Hata::Sertifika;
    case Son::BaglantiSuresi: return Hata::ZamanAsimi;
    case Son::CokBuyuk: return Hata::CokBuyuk;
    case Son::Kesildi:
    case Son::Suruyor: break;
    }
    return Hata::Iptal;
}

// 2xx ve 3xx dışı durumlar.
Hata durumHatasi(int durum)
{
    if (durum == 401 || durum == 403)
        return Hata::GirisGerekli;
    if (durum == 404 || durum == 410)
        return Hata::Bulunamadi;
    return Hata::HttpHatasi;
}

// Host başlığı ve sertifika adı: IP yazılıysa kanonik IP (IPv6 köşeli ayraçla), yoksa ACE küçük harfli ad.
QString ozgunAd(const QUrl& adres)
{
    if (const auto ip = yaziliIp(adres)) {
        QHostAddress a = *ip;
        a.setScopeId({});
        return a.protocol() == QAbstractSocket::IPv6Protocol ? u'[' + a.toString() + u']' : a.toString();
    }
    return anaMakineAdi(adres);
}

// "https://ana.makine/" (yalnız köken; Referer).
QByteArray koken(const QUrl& sayfa)
{
    return "https://" + ozgunAd(sayfa).toLatin1() + "/";
}

// Content-Type → (ortam türü, charset).
std::pair<QByteArray, QString> icerikCoz(const QByteArray& baslik)
{
    const QList<QByteArray> parcalar = baslik.split(';');
    const QByteArray tur = parcalar.value(0).trimmed().toLower();
    static const QRegularExpression gecerli(QStringLiteral("^[A-Za-z0-9._-]{1,40}$"));
    QString kodlama;
    for (qsizetype i = 1; i < parcalar.size(); ++i) {
        const qsizetype esit = parcalar[i].indexOf('=');
        if (esit < 0 || parcalar[i].left(esit).trimmed().toLower() != "charset")
            continue;
        QByteArray deger = parcalar[i].mid(esit + 1).trimmed();
        if (deger.size() >= 2 && deger.startsWith('"') && deger.endsWith('"'))
            deger = deger.mid(1, deger.size() - 2);
        const QString d = QString::fromLatin1(deger);
        if (gecerli.match(d).hasMatch())
            kodlama = d;
        break;
    }
    return {tur, kodlama};
}

// Bir sıçramanın ad çözümü: çözüm havuzunda çalışır, sonucu Ortak::kilit altında yazar ve Ortak::kosul'u uyandırır.
// Havuz işi Cozum'u zayıf tutar: çağıran vazgeçince (sayfada yerel tutucu düşer, resimde Is silinir) kuyrukta bekleyen
// iş sorgu yapmadan düşer, süren sorgunun sonucu yazılmaz (Görev 5 yeniden denetimi N1).
struct Cozum {
    bool bitti = false;
    QList<QHostAddress> adresler;
};

// En çok COZUM_HAVUZU_AZAMI iş parçacıklı çözüm havuzu. Bilerek silinmez: asılı bir çözüm ne indiricinin yıkımını
// ne uygulamanın kapanışını bekletir. Havuz dolarsa yeni çözümler kuyrukta bekler; çağıran yine kendi süresi ve iptaliyle döner.
QThreadPool* cozumHavuzu()
{
    static QThreadPool* havuz = [] {
        auto* h = new QThreadPool;
        h->setMaxThreadCount(COZUM_HAVUZU_AZAMI);
        h->setObjectName(QStringLiteral("kelam-baglanti-dns"));
        return h;
    }();
    return havuz;
}

bool htmlTuru(const QByteArray& icerikTuru)
{
    const QByteArray tur = icerikCoz(icerikTuru).first;
    return tur == "text/html" || tur == "application/xhtml+xml";
}

} // namespace

Hedef varsayilanBaglan(const Hedef& denetlenen)
{
    return denetlenen;
}

QList<QHostAddress> varsayilanCozucu(const QString& ad)
{
    const QHostInfo bilgi = QHostInfo::fromName(ad);
    return bilgi.error() == QHostInfo::NoError ? bilgi.addresses() : QList<QHostAddress>{};
}

SayfaIndirici::~SayfaIndirici() = default;

struct GuvenliIndirici::Ic {
    Ayarlar ayar;
    QSslConfiguration tls;
    QByteArray ajan;
    QThread is;
    QObject* isci = nullptr;                   // ağ iş parçacığında yaşar
    QNetworkAccessManager* erisim = nullptr;   // isci'nin çocuğu, ağ iş parçacığında kurulur
    std::atomic<qint64> sonOkunan{0};

    // Sıçramanın DNS'siz denetimi (çağıranın iş parçacığında). IP yazılıysa o adres; değilse nullopt (çözüm gerekir).
    // Hata → IndirmeHatasi.
    static std::optional<QList<QHostAddress>> onDenetim(const QUrl& adres)
    {
        if (const auto h = adresHatasi(adres))
            throw IndirmeHatasi(*h);
        if (const auto ip = yaziliIp(adres))
            return QList<QHostAddress>{*ip};
        return std::nullopt;
    }

    // Çözümü havuzda başlatır (sıçrama başına bir kez).
    std::shared_ptr<Cozum> cozumBaslat(const std::shared_ptr<Ortak>& o, const QString& ad)
    {
        auto z = std::make_shared<Cozum>();
        const Cozucu cozucu = ayar.cozucu;
        const std::weak_ptr<Cozum> zayif = z;
        cozumHavuzu()->start([o, zayif, cozucu, ad] {
            if (zayif.expired())
                return;   // vazgeçildi: kuyruktan sorgusuz düşer
            QList<QHostAddress> adresler;
            if (cozucu)
                adresler = cozucu(ad);
            const std::shared_ptr<Cozum> z = zayif.lock();
            if (!z)
                return;
            QMutexLocker k(&o->kilit);
            z->adresler = adresler;
            z->bitti = true;
            o->kosul.wakeAll();
        });
        return z;
    }

    // Sayfa sıçraması: denetim, gerekirse çözüm (iptal ve süre yoklanarak beklenir), sonra hedefSec.
    Hedef hedefBul(const std::shared_ptr<Ortak>& o, const QUrl& adres, const QDeadlineTimer& sure, const Iptal& iptal)
    {
        if (const auto on = onDenetim(adres))
            return hedefSec(*on);
        const auto z = cozumBaslat(o, anaMakineAdi(adres));
        bekle(*o, [&z] { return z->bitti; }, sure, iptal, [] {});
        return hedefSec(z->adresler);   // bitti kilit altında görüldü; sonuç bir daha yazılmaz
    }

    // Çözülmüş adreslerden bağlanılacak uç (çağıranın iş parçacığında): boş → Ulasilamadi; biri izinsiz → YerelAdres;
    // ilk adres → baglan (yalnız denetimden sonra).
    Hedef hedefSec(const QList<QHostAddress>& adresler)
    {
        if (adresler.isEmpty())
            throw IndirmeHatasi(Hata::Ulasilamadi);
        for (const QHostAddress& a : std::as_const(adresler)) {
            if (a.isNull() || !(ayar.izin ? ayar.izin(a) : ipIzinli(a)))
                throw IndirmeHatasi(Hata::YerelAdres);
        }
        QHostAddress ilk = adresler.first();
        bool v4 = false;
        const quint32 dort = ilk.toIPv4Address(&v4);
        if (v4 && ilk.protocol() == QAbstractSocket::IPv6Protocol)
            ilk = QHostAddress(dort);   // IPv4 eşlemeli: aynı adrese IPv4 ile
        const Hedef denetlenen{ilk, 443};
        return ayar.baglan ? ayar.baglan(denetlenen) : denetlenen;
    }

    std::shared_ptr<Alis> gonder(const std::shared_ptr<Ortak>& o, const QUrl& adres, const Hedef& h,
                                 const QByteArray& kabul, const QByteArray& referer, qint64 sinir, bool toplamaSayilir)
    {
        auto a = std::make_shared<Alis>();
        QUrl hedef;
        hedef.setScheme(QStringLiteral("https"));
        QHostAddress ip = h.ip;
        ip.setScopeId({});
        hedef.setHost(ip.toString());
        hedef.setPort(h.kapi);
        const QString yol = adres.path(QUrl::FullyEncoded);
        hedef.setPath(yol.isEmpty() ? QStringLiteral("/") : yol, QUrl::TolerantMode);
        if (adres.hasQuery())
            hedef.setQuery(adres.query(QUrl::FullyEncoded), QUrl::TolerantMode);
        a->hedef = hedef;
        a->dogrulamaAdi = ozgunAd(adres);
        a->host = a->dogrulamaAdi.toLatin1();
        a->kabul = kabul;
        a->referer = referer;
        a->ajan = ajan;
        a->sinir = sinir;
        a->baglantiMs = ayar.baglantiMs;
        a->toplamaSayilir = toplamaSayilir;
        Ic* ic = this;
        QMetaObject::invokeMethod(isci, [ic, o, a] { ic->baslat(o, a); }, Qt::QueuedConnection);
        return a;
    }

    // Ağ iş parçacığında.
    void baslat(const std::shared_ptr<Ortak>& o, const std::shared_ptr<Alis>& a)
    {
        if (!erisim) {
            erisim = new QNetworkAccessManager(isci);
            erisim->setProxy(QNetworkProxy::NoProxy);
            erisim->setCookieJar(new BosKavanoz);
            erisim->setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
            erisim->setStrictTransportSecurityEnabled(false);
        }
        {
            QMutexLocker k(&o->kilit);
            if (a->kes) {
                if (a->son == Son::Suruyor)
                    a->son = Son::Kesildi;
                o->kosul.wakeAll();
                return;
            }
        }
        QNetworkRequest r(a->hedef);
        r.setPeerVerifyName(a->dogrulamaAdi);
        r.setSslConfiguration(tls);
        r.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        r.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        r.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        r.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        r.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
        r.setRawHeader("Host", a->host);
        r.setRawHeader("User-Agent", a->ajan);
        r.setRawHeader("Accept", a->kabul);
        r.setRawHeader("Accept-Language", DILLER);
        // Sıkıştırma istenmez: QNAM kendi eklemediği Accept-Encoding'de yanıtı açmaz, sınırı yalnız bizim sayaç tutar
        // (açma tamponu sıkıştırma bombasıyla şişemez).
        r.setRawHeader("Accept-Encoding", "identity");
        if (!a->referer.isEmpty())
            r.setRawHeader("Referer", a->referer);
        QNetworkReply* c = erisim->get(r);
        c->setReadBufferSize(OKUMA_TAMPONU);
        a->cevap = c;

        // TCP + TLS kurulum süresi: ilk yanıt başlığına (ya da el sıkışmaya) dek.
        auto* kurulum = new QTimer(c);
        kurulum->setSingleShot(true);
        QObject::connect(kurulum, &QTimer::timeout, c, [o, a, c] {
            {
                QMutexLocker k(&o->kilit);
                if (a->son == Son::Suruyor)
                    a->son = Son::BaglantiSuresi;
            }
            c->abort();
        });
        const auto kuruldu = [kurulum] { kurulum->stop(); };
        QObject::connect(c, &QNetworkReply::encrypted, kurulum, kuruldu);
        QObject::connect(c, &QNetworkReply::metaDataChanged, kurulum, kuruldu);
        kurulum->start(a->baglantiMs);

        // Başlıklar gelince: yönlendirme, 2xx dışı durum ya da (sayfada) HTML olmayan tür → gövde okunmadan kes.
        QObject::connect(c, &QNetworkReply::metaDataChanged, c, [o, a, c] {
            const QVariant durum = c->attribute(QNetworkRequest::HttpStatusCodeAttribute);
            if (!durum.isValid())
                return;
            const int d = durum.toInt();
            Son son = Son::Tamam;
            bool bitir = d < 200 || d > 299;
            if (!bitir) {
                const QByteArray kodlama = c->rawHeader("Content-Encoding").trimmed().toLower();
                bool boyVar = false;
                const qint64 boy = c->rawHeader("Content-Length").trimmed().toLongLong(&boyVar);
                // Sıra iki istemcide aynı (B29, Ruling B31): kodlama → tür → boy. Büyük PDF "web sayfası değil" der.
                if (!kodlama.isEmpty() && kodlama != "identity") {
                    son = Son::Ag;   // istenmeyen sıkıştırma: açılmaz
                    bitir = true;
                } else if (!a->toplamaSayilir && !htmlTuru(c->rawHeader("Content-Type"))) {
                    bitir = true;   // çağıran HtmlDegil sayar
                } else if (boyVar && boy > a->sinir) {
                    son = Son::CokBuyuk;   // bildirilen boy sınırın üstünde: gövdeye dokunulmaz
                    bitir = true;
                }
            }
            if (!bitir)
                return;
            {
                QMutexLocker k(&o->kilit);
                if (a->son != Son::Suruyor)
                    return;
                if (son == Son::Tamam) {
                    sonucuYaz(*o, *a, c);
                } else {
                    a->son = son;
                    o->kosul.wakeAll();
                }
            }
            c->abort();
        });

        QObject::connect(c, &QNetworkReply::sslErrors, c, [o, a] {
            QMutexLocker k(&o->kilit);
            a->sslHatasi = true;   // yok sayılmaz: yanıt SslHandshakeFailedError ile biter
        });
        QObject::connect(c, &QNetworkReply::readyRead, c, [o, a, c] { oku(*o, *a, c); });
        QObject::connect(c, &QNetworkReply::finished, c, [o, a, c] {
            oku(*o, *a, c);
            QMutexLocker k(&o->kilit);
            if (a->son == Son::Suruyor) {
                const QNetworkReply::NetworkError hata = c->error();
                const QVariant durum = c->attribute(QNetworkRequest::HttpStatusCodeAttribute);
                const int d = durum.toInt();
                if (a->sslHatasi) {
                    a->son = Son::Sertifika;   // yalnız gerçek doğrulama hataları (sslErrors); el sıkışma kopması Ag
                } else if (hata == QNetworkReply::TimeoutError) {
                    a->son = Son::BaglantiSuresi;
                } else if (!durum.isValid()) {
                    a->son = Son::Ag;
                } else if (d < 200 || d > 299) {
                    sonucuYaz(*o, *a, c);   // durum hatası/yönlendirme (çoğunlukla başlıkta sonuçlanmıştır)
                } else if (hata != QNetworkReply::NoError) {
                    a->son = Son::Ag;   // 2xx'te çerçeve/protokol hatası ya da kopuş: yarım gövde başarı değildir
                } else {
                    sonucuYaz(*o, *a, c);
                }
            }
            o->kosul.wakeAll();
            c->deleteLater();
        });
    }

    // Süren alışı keser (çağıranın iş parçacığından). Okunan baytlar toplamda kalır (B24).
    void kes(const std::shared_ptr<Ortak>& o, const std::shared_ptr<Alis>& a)
    {
        {
            QMutexLocker k(&o->kilit);
            a->kes = true;
            if (a->son == Son::Suruyor)
                a->son = Son::Kesildi;
        }
        QMetaObject::invokeMethod(isci, [a] {
            if (a->cevap)
                a->cevap->abort();
        }, Qt::QueuedConnection);
    }

    static bool bitti(Ortak& o, const Alis& a)
    {
        QMutexLocker k(&o.kilit);
        return a.son != Son::Suruyor;
    }

    // kosul (Ortak::kilit altında değerlendirilir) doğru olana dek bekler; 25 ms'de bir iptal ve süre yoklanır, biri
    // gelirse vazgec() çağrılır ve Iptal/ZamanAsimi fırlatılır.
    template<typename Kosul, typename Vazgec>
    static void bekle(Ortak& o, Kosul kosul, const QDeadlineTimer& sure, const Iptal& iptal, Vazgec vazgec)
    {
        for (;;) {
            {
                QMutexLocker k(&o.kilit);
                if (kosul())
                    return;
                o.kosul.wait(&o.kilit, DILIM_MS);
                if (kosul())
                    return;
            }
            if (iptal && iptal()) {
                vazgec();
                throw IndirmeHatasi(Hata::Iptal);
            }
            if (sure.hasExpired()) {
                vazgec();
                throw IndirmeHatasi(Hata::ZamanAsimi);
            }
        }
    }

    // Tek alışın bitmesini bekler; iptal ya da süre dolunca keser ve fırlatır.
    void bekle(const std::shared_ptr<Ortak>& o, const std::shared_ptr<Alis>& a, const QDeadlineTimer& sure,
               const Iptal& iptal)
    {
        bekle(*o, [&a] { return a->son != Son::Suruyor; }, sure, iptal, [this, &o, &a] { kes(o, a); });
    }
};

GuvenliIndirici::GuvenliIndirici(Ayarlar ayarlar) : ic_(std::make_unique<Ic>())
{
    ic_->ayar = std::move(ayarlar);
    QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
    tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    if (!ic_->ayar.ekKokler.isEmpty())
        tls.addCaCertificates(ic_->ayar.ekKokler);
    ic_->tls = tls;
    const QString surum = ic_->ayar.surum.isEmpty() ? kelam::surum() : ic_->ayar.surum;
    ic_->ajan = "Mozilla/5.0 (compatible; Okur/" + surum.toLatin1() + ")";
    ic_->is.setObjectName(QStringLiteral("kelam-baglanti"));
    ic_->isci = new QObject;
    ic_->isci->moveToThread(&ic_->is);
    QObject::connect(&ic_->is, &QThread::finished, ic_->isci, &QObject::deleteLater);
    ic_->is.start();
}

GuvenliIndirici::~GuvenliIndirici()
{
    // Süren yanıtlar erisim'le (isci'nin çocuğu) birlikte ağ iş parçacığında silinir.
    ic_->is.quit();
    ic_->is.wait();
}

qint64 GuvenliIndirici::sonOkunan() const
{
    return ic_->sonOkunan.load();
}

IndirilenSayfa GuvenliIndirici::sayfaIndir(const QUrl& adres, const Iptal& iptal)
{
    Ic* ic = ic_.get();
    ic->sonOkunan = 0;
    const QDeadlineTimer sure(ic->ayar.sayfaMs);
    auto o = std::make_shared<Ortak>();
    QUrl simdiki = adres;
    int yonlendirme = 0;
    for (;;) {
        if (iptal && iptal())
            throw IndirmeHatasi(Hata::Iptal);
        const Hedef h = ic->hedefBul(o, simdiki, sure, iptal);
        if (iptal && iptal())
            throw IndirmeHatasi(Hata::Iptal);
        const auto a = ic->gonder(o, simdiki, h, SAYFA_KABUL, {}, SAYFA_AZAMI, false);
        ic->bekle(o, a, sure, iptal);
        ic->sonOkunan = a->okunan;
        if (const auto hata = sonHatasi(a->son))
            throw IndirmeHatasi(*hata);
        if (a->durum >= 300 && a->durum < 400) {
            if (a->konum.trimmed().isEmpty())
                throw IndirmeHatasi(Hata::Ulasilamadi);
            if (++yonlendirme > YONLENDIRME_AZAMI)
                throw IndirmeHatasi(Hata::CokYonlendirme);
            const QUrl yeni = simdiki.resolved(QUrl::fromEncoded(a->konum.trimmed()));
            if (!yeni.isValid())
                throw IndirmeHatasi(Hata::AdresGecersiz);
            simdiki = yeni;
            continue;
        }
        if (a->durum < 200 || a->durum > 299)
            throw IndirmeHatasi(durumHatasi(a->durum), a->durum);
        if (!htmlTuru(a->icerikTuru))
            throw IndirmeHatasi(Hata::HtmlDegil);
        return {a->govde, simdiki, icerikCoz(a->icerikTuru).second};
    }
}

QList<ResimSonucu> GuvenliIndirici::resimleriIndir(const QList<QUrl>& adresler, const QUrl& sayfa,
                                                   const std::function<void(int, int)>& ilerleme,
                                                   const Iptal& iptal)
{
    Ic* ic = ic_.get();
    const int n = int(std::min<qsizetype>(adresler.size(), RESIM_SAYI_AZAMI));
    QList<ResimSonucu> sonuc(n);
    for (int i = 0; i < n; ++i)
        sonuc[i].adres = adresler[i];
    if (n == 0)
        return sonuc;
    if (iptal && iptal())
        throw IndirmeHatasi(Hata::Iptal);

    auto o = std::make_shared<Ortak>();
    o->toplamAzami = ic->ayar.resimToplamAzami;
    const QByteArray referer = koken(sayfa);
    const QDeadlineTimer genel(ic->ayar.indirmeMs);

    struct Is {
        int sira = 0;
        QUrl simdiki;
        int yonlendirme = 0;
        QDeadlineTimer sure;
        std::shared_ptr<Cozum> cozum;   // ad çözülürken dolu, alis boş
        std::shared_ptr<Alis> alis;
    };
    QList<Is> suren;
    int sonraki = 0, biten = 0;
    bool toplamDoldu = false;

    const auto bitir = [&](int sira, std::optional<Hata> hata, const QByteArray& bayt = {}, const QString& tur = {}) {
        sonuc[sira].hata = hata;
        sonuc[sira].bayt = bayt;
        sonuc[sira].tur = tur;
        ++biten;
        if (ilerleme)
            ilerleme(biten, n);
    };
    // İstek atılmadan hemen önce (çözüm başlatma denetiminden saniyeler sonra bitebilir, yönlendirme de yeni istektir):
    // süre dolduysa ZamanAsimi, toplam (B24) dolduysa CokBuyuk; istek atılmaz (Görev 5 yeniden denetimi N2).
    const auto engel = [&](const Is& is) -> std::optional<Hata> {
        if (is.sure.hasExpired() || genel.hasExpired())
            return Hata::ZamanAsimi;
        if (o->toplamAzami >= 0) {
            QMutexLocker k(&o->kilit);
            if (o->toplam >= o->toplamAzami)
                return Hata::CokBuyuk;
        }
        return std::nullopt;
    };
    // Bir sonraki sıçramayı başlatır: IP yazılıysa hemen ister, değilse çözümü havuzda başlatır (sonucu ana döngü
    // toplar; çözüm bu döngüyü, öbür resimleri, iptali ve süreleri bekletmez). Denetimde düşerse resmi bitirir, false.
    const auto adim = [&](Is& is) {
        is.alis.reset();
        is.cozum.reset();
        if (const auto h = engel(is)) {
            bitir(is.sira, *h);
            return false;
        }
        try {
            if (const auto on = Ic::onDenetim(is.simdiki))
                is.alis = ic->gonder(o, is.simdiki, ic->hedefSec(*on), RESIM_KABUL, referer, RESIM_AZAMI, true);
            else
                is.cozum = ic->cozumBaslat(o, anaMakineAdi(is.simdiki));
            return true;
        } catch (const IndirmeHatasi& e) {
            bitir(is.sira, e.tur);
            return false;
        }
    };
    // Çözümü biten sıçramayı denetleyip ister; düşerse resmi bitirir, false.
    const auto cozumdenGonder = [&](Is& is) {
        const QList<QHostAddress> bulunan = is.cozum->adresler;   // bitti görüldü; bir daha yazılmaz
        is.cozum.reset();
        if (const auto h = engel(is)) {
            bitir(is.sira, *h);
            return false;
        }
        try {
            is.alis = ic->gonder(o, is.simdiki, ic->hedefSec(bulunan), RESIM_KABUL, referer, RESIM_AZAMI, true);
            return true;
        } catch (const IndirmeHatasi& e) {
            bitir(is.sira, e.tur);
            return false;
        }
    };

    while (biten < n) {
        if (iptal && iptal()) {
            for (const Is& is : std::as_const(suren)) {
                if (is.alis)
                    ic->kes(o, is.alis);   // çözülmekte olanların sonucu atılır
            }
            throw IndirmeHatasi(Hata::Iptal);
        }
        while (suren.size() < ESZAMANLI_RESIM && sonraki < n) {
            const int sira = sonraki++;
            if (!toplamDoldu && o->toplamAzami >= 0) {
                QMutexLocker k(&o->kilit);
                toplamDoldu = o->toplam >= o->toplamAzami;
            }
            if (toplamDoldu) {
                bitir(sira, Hata::CokBuyuk);
                continue;
            }
            if (genel.hasExpired()) {
                bitir(sira, Hata::ZamanAsimi);
                continue;
            }
            Is is{sira, sayfa.resolved(adresler[sira]), 0, QDeadlineTimer(ic->ayar.resimMs), {}, {}};
            if (adim(is))
                suren.append(is);
        }
        if (suren.isEmpty())
            continue;
        {
            QMutexLocker k(&o->kilit);
            bool biri = false;
            for (const Is& is : std::as_const(suren))
                biri = biri || (is.alis ? is.alis->son != Son::Suruyor : is.cozum->bitti);
            if (!biri)
                o->kosul.wait(&o->kilit, DILIM_MS);
        }
        for (qsizetype i = 0; i < suren.size();) {
            Is& is = suren[i];
            if (is.cozum) {
                bool cozuldu = false;
                {
                    QMutexLocker k(&o->kilit);
                    cozuldu = is.cozum->bitti;
                }
                if (!cozuldu && (is.sure.hasExpired() || genel.hasExpired())) {
                    bitir(is.sira, Hata::ZamanAsimi);   // geç dönen çözüm atılır
                    suren.removeAt(i);
                } else if (!cozuldu || cozumdenGonder(is)) {
                    ++i;
                } else {
                    suren.removeAt(i);
                }
                continue;
            }
            if (!Ic::bitti(*o, *is.alis)) {
                if (is.sure.hasExpired() || genel.hasExpired()) {
                    ic->kes(o, is.alis);
                    bitir(is.sira, Hata::ZamanAsimi);
                    suren.removeAt(i);
                } else {
                    ++i;
                }
                continue;
            }
            Alis& a = *is.alis;
            if (a.toplamAsildi)
                toplamDoldu = true;
            std::optional<Hata> hata = sonHatasi(a.son);
            if (!hata && a.durum >= 300 && a.durum < 400) {
                if (a.konum.trimmed().isEmpty()) {
                    hata = Hata::Ulasilamadi;
                } else if (++is.yonlendirme > YONLENDIRME_AZAMI) {
                    hata = Hata::CokYonlendirme;
                } else {
                    const QUrl yeni = is.simdiki.resolved(QUrl::fromEncoded(a.konum.trimmed()));
                    if (!yeni.isValid()) {
                        hata = Hata::AdresGecersiz;
                    } else {
                        is.simdiki = yeni;
                        if (adim(is))
                            ++i;
                        else
                            suren.removeAt(i);
                        continue;
                    }
                }
            } else if (!hata && (a.durum < 200 || a.durum > 299)) {
                hata = durumHatasi(a.durum);
            } else if (!hata) {
                const QString tur = resimTuru(a.govde.left(RESIM_BASI));
                if (!tur.isEmpty()) {
                    bitir(is.sira, std::nullopt, a.govde, tur);
                    suren.removeAt(i);
                    continue;
                }
                hata = Hata::ResimGecersiz;
            }
            bitir(is.sira, hata);
            suren.removeAt(i);
        }
    }
    return sonuc;
}

} // namespace kelam::baglanti
