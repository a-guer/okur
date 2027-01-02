#pragma once

// Plan 1'in eşitleme uçları (server/forest_server.py, şema 4) ve eşitlemenin kullandığı hesap ucu (`/v1/inbox`).
// Android esitleme/EsitlemeSunucusu.kt'nin karşılığı. Çağrılar eşzamanlıdır ve veri iş parçacığında yapılır
// (GUI iş parçacığında asla).
//
// Hatalar: sunucunun 2xx olmayan yanıtı SunucuHatasi (durum, gövdedeki "error" kodu ve "message", push'ta
// "index"); bağlantı/zaman aşımı/iptal ve 2xx ama beklenen biçimde olmayan yanıt AgHatasi (döngü sonra yeniden
// dener). İletilerde token, belge ya da anahtar yer almaz.

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUrl>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>

namespace kelam {

struct GidenDegisiklik {
    QString ns, key;
    std::optional<QJsonObject> doc;   // silmede boş (gövdede "doc": null)
    QString hlc;
    bool silindi = false;
};

struct UzakKayit {
    QString ns, key;
    // Silinmemiş kayıtta boşsa belge nesne değildi (bozuk kayıt: motor onu düşürür).
    std::optional<QJsonObject> doc;
    QString hlc;
    bool silindi = false;
    qint64 seq = 0;
};

struct GonderSonucu {
    QString ns, key;
    bool kabul = false;
    qint64 seq = 0;
    std::optional<UzakKayit> kazanan;   // reddedilende sunucudaki (daha büyük HLC'li) kayıt
};

struct GonderYaniti {
    QList<GonderSonucu> sonuclar;   // değişikliklerle aynı sırada
    qint64 epoch = 0;
};

struct CekYaniti {
    QList<UzakKayit> degisiklikler;
    qint64 next = 0;
    bool more = false;
    qint64 epoch = 0;
};

// Çekme yanıtının gövdesi {changes, next, more, epoch}; `next` yoksa since. Beklenen biçimde değilse AgHatasi. Okur Sunum'un
// kayıt ucu da bu biçimdedir.
CekYaniti cekYanitiCoz(const QJsonObject& yanit, qint64 since);

struct HesapDurumu {
    int onay = 0;
    qint64 epoch = 0;
};

class SunucuHatasi : public std::runtime_error {
public:
    SunucuHatasi(int durum, QString kod, QString ileti, std::optional<int> index = std::nullopt,
                 std::optional<qint64> alinan = std::nullopt);
    int durum;
    QString kod, ileti;
    std::optional<int> index;
    std::optional<qint64> alinan;   // kitap yüklemesinde 409 ofset_uyusmuyor: sunucudaki gerçek ofset
};

class AgHatasi : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class EsitlemeSunucusu {
public:
    virtual ~EsitlemeSunucusu() = default;
    // POST /v1/sync/consent {version: 1, accepted}; yanıttaki epoch. Ret sunucudaki bütün eşitleme verisini siler,
    // epoch'u artırır ve her cihazda onayı kapatır.
    virtual qint64 onay(bool kabul) = 0;
    // POST /v1/sync/push (en çok 500 değişiklik, gövde ≤ 4 MB; paketleme çağıranın işi).
    virtual GonderYaniti gonder(const QList<GidenDegisiklik>& degisiklikler) = 0;
    // GET /v1/sync/pull?since=&limit=
    virtual CekYaniti cek(qint64 since, int limit = 1000) = 0;
    // PUT /v1/sync/blob/<sha> {data: base64}
    virtual void blobKoy(const QString& sha, const QByteArray& veri) = 0;
    // GET /v1/sync/blob/<sha>; 404 → boş.
    virtual std::optional<QByteArray> blobAl(const QString& sha) = 0;
    // GET /v1/inbox → syncConsent, syncEpoch.
    virtual HesapDurumu hesapDurumu() = 0;
};

// İstek iptali: true dönerse bekleyen çağrı hemen kesilir ve AgHatasi fırlar (uygulama kapanışı).
using AgIptali = std::function<bool()>;

// Eşzamanlı JSON/HTTP istemcisi. QNetworkAccessManager kendi iş parçacığında ("kelam-ag") yaşar ve olay döngüsüyle
// zaman uyumsuz çalışır; çağıran iş parçacığı yalnız sonucu bekler (iç içe QEventLoop yok: veri iş parçacığının
// kuyruğundaki çağrılar — kapanış isteği dahil — bir ağ çağrısının ortasında çalışamaz). Bekleme 25 ms'lik
// dilimlerle iptal'i yoklar. zamanAsimiMs: QNetworkRequest aktarım zaman aşımı (bu süre veri akmazsa kesilir).
// Vekil sunucu kullanılmaz (tailnet adresi). Task 11'in kayıt istemcisi de bunu kullanır. Yönlendirme izlenmez
// (belirteç başka ana makineye gitmez): 3xx, 2xx olmayan öteki yanıtlar gibi SunucuHatasi'dır.
class JsonIstemcisi {
public:
    JsonIstemcisi(QUrl sunucu, int zamanAsimiMs = 30000, AgIptali iptal = {});
    ~JsonIstemcisi();
    JsonIstemcisi(const JsonIstemcisi&) = delete;
    JsonIstemcisi& operator=(const JsonIstemcisi&) = delete;

    // Hata ayıklama derlemesinde çağrının GUI (uygulama) iş parçacığından yapılmasını yakalar (çağrı bloklar).
    // Varsayılan kapalı (sınamalar ana iş parçacığından çağırır); uygulama açılışında açılır.
    static void guiIsParcacigiDenetimi(bool acik);

    // yol sunucu adresine göreli ("v1/sync/push"); token boşsa Authorization gönderilmez. 2xx → gövde nesnesi
    // (boş gövde → boş nesne); 2xx olmayan → SunucuHatasi; diğerleri → AgHatasi.
    // enCokBayt > 0: yanıt gövdesi bundan büyükse indirme hemen kesilir → SunucuHatasi "yanit_cok_buyuk".
    QJsonObject cagir(const QByteArray& yontem, const QString& yol, const QString& token,
                      const std::optional<QByteArray>& govde = std::nullopt, qint64 enCokBayt = 0);

    // Ham gövdeli çağrı (kitap dosyası parçaları): 2xx → ham yanıt gövdesi; 2xx olmayan → SunucuHatasi (JSON
    // gövdeden); diğerleri → AgHatasi. Gönderilen gövdenin Content-Type'ı icerikTuru'dur. enCokBayt: cagir gibi.
    QByteArray hamCagir(const QByteArray& yontem, const QString& yol, const QString& token,
                        const std::optional<QByteArray>& govde = std::nullopt,
                        const QByteArray& icerikTuru = "application/octet-stream", qint64 enCokBayt = 0);

    // hamCagir gibi; ayrıca 2xx yanıtın HTTP durumu (200/202 ayrımı) ve baslikAdi yanıt başlığının değeri (yoksa boş).
    struct Yanit {
        int durum = 0;
        QByteArray govde;
        QByteArray baslik;
    };
    Yanit yanitliCagir(const QByteArray& yontem, const QString& yol, const QString& token,
                       const std::optional<QByteArray>& govde, const QByteArray& icerikTuru, qint64 enCokBayt,
                       const QByteArray& baslikAdi);

private:
    QByteArray istekYap(const QByteArray& yontem, const QString& yol, const QString& token,
                        const std::optional<QByteArray>& govde, const QByteArray& icerikTuru, const QByteArray& kabul,
                        qint64 enCokBayt, int* durumCikti = nullptr, const QByteArray& baslikAdi = {},
                        QByteArray* baslikCikti = nullptr);
    struct Ic;
    std::unique_ptr<Ic> ic_;
};

class HttpEsitlemeSunucusu : public EsitlemeSunucusu {
public:
    HttpEsitlemeSunucusu(QUrl sunucu, QString token, int zamanAsimiMs = 30000, AgIptali iptal = {});
    ~HttpEsitlemeSunucusu() override;

    qint64 onay(bool kabul) override;
    GonderYaniti gonder(const QList<GidenDegisiklik>& degisiklikler) override;
    CekYaniti cek(qint64 since, int limit = 1000) override;
    void blobKoy(const QString& sha, const QByteArray& veri) override;
    std::optional<QByteArray> blobAl(const QString& sha) override;
    HesapDurumu hesapDurumu() override;

    QString token() const { return token_; }

    static constexpr int ONAY_SURUMU = 1;

private:
    JsonIstemcisi istemci_;
    const QString token_;
};

} // namespace kelam
