#include "VeriSinamasi.h"

#include "SahteEsitlemeSunucusu.h"
#include "SahteKitapSunucusu.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/BaglantiVekili.h"
#include "cekirdek/baglanti/GuvenliIndirici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/kitaplarim/BilgiMetni.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QBuffer>
#include <QClipboard>
#include <QCryptographicHash>
#include <QImage>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQmlEngine>
#include <QQmlNetworkAccessManagerFactory>
#include <QThread>
#include <QGuiApplication>
#include <QDropEvent>
#include <QJsonDocument>
#include <QMimeData>
#include <QMutex>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSemaphore>
#include <QtQuickTest>

#include <atomic>

// Kitap ekleme sınaması (qml/tst_kitap_ekleme.qml): qml_veri_main.cpp'nin tohumları (VeriSinamasi) üstüne gerçek
// KitapVekili ve "kelam-kitap" iş parçacığı, sahte eşitleme ve kitap sunucusuyla. Sahte kitap sunucusu onay
// verilene dek yüklemeyi 403 kitap_onayi_gerekli ile geri çevirir; parcalariTut() yüklemeyi parça parça yürütür.
// Dönüştürmenin bittiği an kitaplarimTohumla(..., "hazir", ...) ile verilir. birak() gerçek sürükle-bırak olayları yollar.

namespace {

// ---- Bağlantıdan ekle (Görev 7 paneli; qml/tst_baglanti_paneli.qml) ----
// Panel gerçek BaglantiVekili'yle sınanır: sayfa sahte indiriciden (ağ yok), önizleme uçları ortak sahte sunucudan
// (KitapVekili::baglantiSunucusu → OrtakSunucu → bu hâl). Kapılar ("sayfa", "onizleme", "resim", "md") tutulunca ilgili
// adım baglantiGec ile tek tek geçer (iptalde de çözülür). Hâl her baglantiKur'da yenilenir; süren iş eskisini tutar.
struct BaglantiHali {
    QMutex kilit;
    QJsonObject sonuc;
    QByteArray html = "<html><body><p>Merhaba</p></body></html>";
    QUrl sonAdres = QUrl(QStringLiteral("https://ornek.test/yazi/1"));
    std::optional<kelam::baglanti::Hata> sayfaHatasi;
    QString baslatHatasi;
    int baslatHataDurumu = 422;
    QString mdHatasi;   // doluysa her onizlemeMd bu kodla düşer (503)
    int mdHataSayisi = 0;   // ilk bu kadar onizlemeMd 503 (onizleme_hazirlanamadi) alır, sonrakiler başarılı
    QHash<QString, QByteArray> resimler;   // adres → bayt (yoksa varsayılan PNG)
    QSet<QString> resimHatalari;           // adres → ResimGecersiz
    QByteArray varsayilanResim;
    QSet<QString> tutulan;
    QSemaphore sayfaKapisi, onizlemeKapisi, resimKapisi, mdKapisi;
    // kayıt
    QStringList sayfalar, istenenResimler, silinenler;
    QList<QJsonArray> mdIstekleri;
    int baslatSayisi = 0, sayac = 0;

    bool tutuluyor(const QString& kapi)
    {
        QMutexLocker k(&kilit);
        return tutulan.contains(kapi);
    }
    // Kapıdan geçiş: tutulmuyorsa hemen; tutuluyorsa izin ya da iptal (en çok 20 sn).
    void gec(const QString& kapi, QSemaphore& s, const std::function<bool()>& iptal = {})
    {
        if (!tutuluyor(kapi))
            return;
        const QDeadlineTimer son(20000);
        while (!s.tryAcquire(1, 20)) {
            if ((iptal && iptal()) || son.hasExpired())
                return;
        }
    }
    QString kimlik() { return QStringLiteral("o") + QString::number(++sayac).rightJustified(22, u'0'); }
};

QByteArray pngBaytlari(int g, int y)
{
    QImage resim(g, y, QImage::Format_RGB32);
    resim.fill(QColor(0x5B, 0x8C, 0x6E));
    QByteArray b;
    QBuffer tampon(&b);
    tampon.open(QIODevice::WriteOnly);
    resim.save(&tampon, "PNG");
    return b;
}

// Başlığı geçerli (boyutu okunur: akış "hazır" sayar) ama gövdesi bozuk PNG: QML Image çözemez (Ruling B28).
QByteArray bozukPng(int g, int y)
{
    QByteArray b = pngBaytlari(g, y);
    const qsizetype idat = b.indexOf("IDAT");
    if (idat > 0)
        for (qsizetype i = idat + 4; i < b.size() - 12; ++i)
            b[i] = char(0xA5);
    return b;
}

class SahteBaglantiIndiricisi : public kelam::baglanti::SayfaIndirici {
public:
    explicit SahteBaglantiIndiricisi(std::shared_ptr<BaglantiHali> h) : h_(std::move(h)) {}

    kelam::baglanti::IndirilenSayfa sayfaIndir(const QUrl& adres, const kelam::baglanti::Iptal& iptal) override
    {
        {
            QMutexLocker k(&h_->kilit);
            h_->sayfalar << adres.toString();
        }
        h_->gec(QStringLiteral("sayfa"), h_->sayfaKapisi, iptal);
        if (iptal())
            throw kelam::baglanti::IndirmeHatasi(kelam::baglanti::Hata::Iptal);
        QMutexLocker k(&h_->kilit);
        if (h_->sayfaHatasi)
            throw kelam::baglanti::IndirmeHatasi(*h_->sayfaHatasi);
        return {h_->html, h_->sonAdres, QStringLiteral("utf-8")};
    }

    QList<kelam::baglanti::ResimSonucu> resimleriIndir(const QList<QUrl>& adresler, const QUrl&,
                                                      const std::function<void(int, int)>& ilerleme,
                                                      const kelam::baglanti::Iptal& iptal) override
    {
        QList<kelam::baglanti::ResimSonucu> l;
        for (const QUrl& a : adresler) {
            h_->gec(QStringLiteral("resim"), h_->resimKapisi, iptal);
            if (iptal())
                throw kelam::baglanti::IndirmeHatasi(kelam::baglanti::Hata::Iptal);
            kelam::baglanti::ResimSonucu r;
            r.adres = a;
            {
                QMutexLocker k(&h_->kilit);
                const QString s = a.toString();
                h_->istenenResimler << s;
                if (h_->resimHatalari.contains(s)) {
                    r.hata = kelam::baglanti::Hata::ResimGecersiz;
                } else {
                    r.bayt = h_->resimler.value(s, h_->varsayilanResim);
                    r.tur = QStringLiteral("png");
                }
            }
            l << r;
            ilerleme(int(l.size()), int(adresler.size()));
        }
        return l;
    }

private:
    std::shared_ptr<BaglantiHali> h_;
};

// Motorun ağ erişimi: her istek sayılır ve geçersiz adrese çevrilip reddedilir (Ruling B6: panel hiçbir şey indirmez).
class SayacliAg : public QNetworkAccessManager {
public:
    SayacliAg(std::atomic<int>& sayac, QObject* ebeveyn) : QNetworkAccessManager(ebeveyn), sayac_(sayac) {}

protected:
    QNetworkReply* createRequest(Operation op, const QNetworkRequest&, QIODevice* veri) override
    {
        ++sayac_;
        return QNetworkAccessManager::createRequest(op, QNetworkRequest(QUrl(QStringLiteral("gecersiz:"))), veri);
    }

private:
    std::atomic<int>& sayac_;
};

class SayacliAgFabrikasi : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager* create(QObject* ebeveyn) override { return new SayacliAg(sayac, ebeveyn); }
    std::atomic<int> sayac{0};
};

SayacliAgFabrikasi& agFabrikasi()
{
    static SayacliAgFabrikasi f;
    return f;
}

// KitapServisi her iş için yeni bir sunucu nesnesi ister: hepsi bu ortak hâle bağlanır ("kelam-kitap" iş parçacığından).
struct KitapHali {
    QMutex kilit;
    kelam::sinama::SahteKitapSunucusu sahte;
    bool onayli = false;
    qint64 kullanim = 0;
    QVariantList onaylar;
    QStringList silinenler, yuklenenAdlar;
    int yuklemeIstekleri = 0;   // geri çevrilenler dahil
    QString yuklemeHatasi;      // doluysa yükleme bu sunucu koduyla geri çevrilir
    std::atomic<bool> tut{false};
    QSemaphore izin;
    // Başlık/yazar yazıldı (kitap iş parçacığından): sınama sunucunun kaydı yeni adla yazmasını taklit eder.
    std::function<void(QString, QString, QString)> bilgiYazildi;
    // Bağlantıdan ekle önizlemesi (yoksa uçlar 404 not_found: önizlemesiz eski sunucu).
    std::shared_ptr<BaglantiHali> baglanti;
};

class OrtakSunucu : public kelam::KitapSunucusu {
public:
    explicit OrtakSunucu(KitapHali& h) : h_(h) {}
    kelam::OnayDurumu onayDurumu() override
    {
        QMutexLocker k(&h_.kilit);
        kelam::OnayDurumu d = h_.sahte.onayDurumu();
        d.kabul = h_.onayli;
        d.kullanim = h_.kullanim;
        return d;
    }
    void onay(bool kabul) override
    {
        QMutexLocker k(&h_.kilit);
        h_.sahte.onay(kabul);
        h_.onayli = kabul;
        h_.onaylar << kabul;
    }
    kelam::YuklemeBaslangici yuklemeBaslat(QString s, qint64 b, QString a, QString c) override
    {
        QMutexLocker k(&h_.kilit);
        ++h_.yuklemeIstekleri;
        if (!h_.yuklemeHatasi.isEmpty())
            throw kelam::KitapHatasi(h_.yuklemeHatasi, kelam::kitapHataMetni(h_.yuklemeHatasi), 429);
        if (!h_.onayli) {
            ++h_.sahte.cagriSayisi;
            throw kelam::KitapHatasi(QStringLiteral("kitap_onayi_gerekli"), kelam::KitapMetinleri::ESITLEME_KAPALI, 403);
        }
        h_.yuklenenAdlar << a;
        return h_.sahte.yuklemeBaslat(s, b, a, c);
    }
    kelam::ParcaSonucu parcaGonder(QString y, qint64 o, QByteArray p) override
    {
        if (h_.tut)
            h_.izin.tryAcquire(1, 10000);
        QMutexLocker k(&h_.kilit);
        return h_.sahte.parcaGonder(y, o, p);
    }
    void yuklemeIptal(QString y) override
    {
        QMutexLocker k(&h_.kilit);
        h_.sahte.yuklemeIptal(y);
    }
    kelam::KitapDurumuYaniti durum(QString kitap) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.durum(kitap);
    }
    kelam::PaketManifesti paket(QString kitap) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.paket(kitap);
    }
    QByteArray dosyaParcasi(QString kitap, QString y, qint64 o) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.dosyaParcasi(kitap, y, o);
    }
    QByteArray asilParcasi(QString kitap, qint64 o) override
    {
        if (h_.tut)
            h_.izin.tryAcquire(1, 10000);
        QMutexLocker k(&h_.kilit);
        return h_.sahte.asilParcasi(kitap, o);
    }
    void sil(QString kitap) override
    {
        QMutexLocker k(&h_.kilit);
        h_.sahte.sil(kitap);
        h_.silinenler << kitap;
    }
    QByteArray sayfaGoruntusu(const QString& kitap, int sayfa) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.sayfaGoruntusu(kitap, sayfa);
    }
    void bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar) override
    {
        if (h_.tut)   // meşgul sınaması: yanıt parcaBirak'a dek bekler
            h_.izin.tryAcquire(1, 10000);
        std::function<void(QString, QString, QString)> yazildi;
        {
            QMutexLocker k(&h_.kilit);
            h_.sahte.bilgiYaz(kitap, baslik, yazar);   // ulaşılamazsa fırlatır
            yazildi = h_.bilgiYazildi;
        }
        if (yazildi)
            yazildi(kitap, baslik, yazar);
    }
    QString kanitGonder(QString y, QString ozet) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.kanitGonder(y, ozet);
    }
    void paylas(QString kitap, QString ad) override
    {
        QMutexLocker k(&h_.kilit);
        if (!h_.onayli)   // G30: paylaşma da kitap onayı ister
            throw kelam::KitapHatasi(QStringLiteral("kitap_onayi_gerekli"), kelam::KitapMetinleri::ESITLEME_KAPALI, 403);
        h_.sahte.paylas(kitap, ad);
    }
    bool birak(QString kitap) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.birak(kitap);
    }
    QString ekle(QString kitap) override
    {
        QMutexLocker k(&h_.kilit);
        if (!h_.onayli)   // G2: Kitaplığıma ekle kitap onayı ister
            throw kelam::KitapHatasi(QStringLiteral("kitap_onayi_gerekli"), kelam::KitapMetinleri::ESITLEME_KAPALI, 403);
        return h_.sahte.ekle(kitap);
    }
    std::optional<kelam::GrupListesi> grupKitaplari(QString surum) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.grupKitaplari(surum);
    }
    QByteArray grupKapagi(QString kitap, qint64 o) override
    {
        QMutexLocker k(&h_.kilit);
        return h_.sahte.grupKapagi(kitap, o);
    }
    // Bağlantıdan ekle önizlemesi (Görev 7 paneli): ortak kilit tutulmadan BaglantiHali'ne (kapıda beklerken kitap
    // işleri durmasın). Kitap onayı yoksa yükleme gibi 403 kitap_onayi_gerekli.
    kelam::OnizlemeYaniti onizlemeBaslat(const QByteArray&, const QString&) override
    {
        const auto b = baglanti(true);
        b->gec(QStringLiteral("onizleme"), b->onizlemeKapisi);
        QMutexLocker k(&b->kilit);
        ++b->baslatSayisi;
        if (!b->baslatHatasi.isEmpty())
            throw kelam::KitapHatasi(b->baslatHatasi, kelam::kitapHataMetni(b->baslatHatasi), b->baslatHataDurumu);
        return {true, b->kimlik(), b->sonuc};
    }
    kelam::OnizlemeYaniti onizlemeAl(const QString& kimlik) override
    {
        const auto b = baglanti(false);
        QMutexLocker k(&b->kilit);
        return {true, kimlik, b->sonuc};
    }
    kelam::OnizlemeYaniti onizlemeMd(const QJsonArray& parcalar) override
    {
        const auto b = baglanti(false);
        {
            QMutexLocker k(&b->kilit);
            b->mdIstekleri << parcalar;
        }
        b->gec(QStringLiteral("md"), b->mdKapisi);
        QMutexLocker k(&b->kilit);
        if (!b->mdHatasi.isEmpty())
            throw kelam::KitapHatasi(b->mdHatasi, kelam::kitapHataMetni(b->mdHatasi), 503);
        if (b->mdHataSayisi > 0) {
            --b->mdHataSayisi;
            const QString kod = QStringLiteral("onizleme_hazirlanamadi");
            throw kelam::KitapHatasi(kod, kelam::kitapHataMetni(kod), 503);
        }
        QJsonArray donen;
        for (const QJsonValue& v : parcalar) {
            const QString kimlik = v.toObject().value(QStringLiteral("kimlik")).toString();
            const QString md = v.toObject().value(QStringLiteral("md")).toString();
            const QJsonObject blok{{QStringLiteral("id"), kimlik + QStringLiteral("_0")},
                                   {QStringLiteral("type"), QStringLiteral("paragraph")},
                                   {QStringLiteral("alignment"), QStringLiteral("justify")},
                                   {QStringLiteral("content"),
                                    QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                                           {QStringLiteral("text"), md}}}}};
            donen.append(QJsonObject{{QStringLiteral("kimlik"), kimlik}, {QStringLiteral("md"), md},
                                     {QStringLiteral("bloklar"), QJsonArray{blok}},
                                     {QStringLiteral("liste_bas"), false}, {QStringLiteral("liste_son"), false}});
        }
        return {true, b->kimlik(), QJsonObject{{QStringLiteral("surum"), 1}, {QStringLiteral("parcalar"), donen}}};
    }
    void onizlemeSil(const QString& kimlik) override
    {
        std::shared_ptr<BaglantiHali> b;
        {
            QMutexLocker k(&h_.kilit);
            b = h_.baglanti;
        }
        if (!b)
            return;
        QMutexLocker k(&b->kilit);
        b->silinenler << kimlik;
    }

private:
    std::shared_ptr<BaglantiHali> baglanti(bool onayIster)
    {
        QMutexLocker k(&h_.kilit);
        if (!h_.baglanti)
            throw kelam::KitapHatasi(QStringLiteral("not_found"), kelam::kitapHataMetni(QStringLiteral("not_found")), 404);
        if (onayIster && !h_.onayli)
            throw kelam::KitapHatasi(QStringLiteral("kitap_onayi_gerekli"), kelam::KitapMetinleri::ESITLEME_KAPALI, 403);
        return h_.baglanti;
    }

    KitapHali& h_;
};

} // namespace

class KitapSinamasi : public VeriSinamasi {
    Q_OBJECT

public:
    KitapSinamasi() : esitleme_([] { return QDateTime::currentMSecsSinceEpoch(); })
    {
        kelam::VeriVekili::ornek()->sunucuFabrikasiAyarla(
            [this](const QUrl&, const QString& token) { return esitleme_.istemci(token); });
        kelam::KitapVekili::ornek()->sunucuFabrikasiAyarla(
            [this](const QUrl&, const QString&) { return std::make_unique<OrtakSunucu>(*hal_); });
        // Gruptan listesinin 10 sn kuralı sınamada saatle aşılır (grupTohumla).
        kelam::KitapVekili::ornek()->servisSaatiAyarla([this] { return saat_.load(); });
    }

    // Boş veri + sıfır sahte sunucu. esitleme: eşitleme onaylanır (KitapVekili.eklenebilir); onayli: kitap onayı var.
    Q_INVOKABLE bool kitapSifirla(bool esitleme, bool onayli)
    {
        baglantiyiBirak();
        kelam::VeriVekili* veri = kelam::VeriVekili::ornek();
        veri->durdur();   // kitap iş parçacığı da biter: hâl güvenle değişir
        hal_ = std::make_unique<KitapHali>();
        hal_->baglanti = yeniBaglantiHali();
        esitleme_.bosalt();   // önceki sınamanın kitapları
        {
            QMutexLocker k(&baglantiKilidi_);
            baglanti_ = hal_->baglanti;
        }
        paketler_.clear();
        hal_->onayli = onayli;
        hal_->kullanim = qint64(13) << 20;
        hal_->bilgiYazildi = [this](QString kitap, QString baslik, QString yazar) {
            QMetaObject::invokeMethod(this, [this, kitap, baslik, yazar] { bilgiyiKaydaYaz(kitap, baslik, yazar); },
                                      Qt::QueuedConnection);
        };
        ozgunBilgi_.clear();
        // Her sınama boş raf ipucunu ilk kez görür (R22 bayrağı yok) ve M13'ün geçiş süresi olağan değerindedir.
        kelam::Ayarlar::ornek()->kitaplarimIpucunuSinamadaSifirla();
        kelam::KitapVekili::ornek()->gecisSuresiAyarla(kelam::KitapVekili::GECIS_SURESI_MS);
        kelam::KitapVekili::ornek()->yerelPaylasimSuresiAyarla(kelam::KitapVekili::YEREL_PAYLASIM_MS);
        if (!sifirla())
            return false;
        return esitleme ? esitlemeAc() : !kelam::KitapVekili::ornek()->eklenebilir();
    }
    Q_INVOKABLE bool esitlemeAc()
    {
        kelam::VeriVekili* veri = kelam::VeriVekili::ornek();
        veri->kimlikAyarla(QUrl(QStringLiteral("http://127.0.0.1:9/")), QStringLiteral("tok-k"), QStringLiteral("u1"));
        veri->onayVer();
        const QDeadlineTimer son(5000);
        while (!kelam::KitapVekili::ornek()->eklenebilir() && !son.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        return kelam::KitapVekili::ornek()->eklenebilir();
    }
    // Sunucunun verisi gider (yedekten dönmüş gibi: epoch yükselir): eklenen kitaplar yalnız bu cihazda kalır.
    Q_INVOKABLE bool sunucuBosalsin()
    {
        esitleme_.bosalt();
        const QDeadlineTimer son(5000);
        const auto oldu = [] {
            const QList<kelam::KitaplarimKaydi> l = kelam::VeriVekili::ornek()->kitaplarim();
            return !l.isEmpty() && std::all_of(l.cbegin(), l.cend(), [](const auto& k) { return k.yalnizBurada; });
        };
        while (!oldu() && !son.hasExpired()) {
            kelam::VeriVekili::ornek()->esitle(QStringLiteral("sinama"));
            QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 50);
        }
        return oldu();
    }
    // M13: eklenen kitaba geçiş için beklenen süre (ms; kitapSifirla olağan değere döndürür).
    Q_INVOKABLE void gecisSuresi(int ms) { kelam::KitapVekili::ornek()->gecisSuresiAyarla(ms); }
    // A4 I1: yerel paylaşma bilgisinin süresi (ms; kitapSifirla olağan değere döndürür).
    Q_INVOKABLE void yerelPaylasimSuresi(int ms) { kelam::KitapVekili::ornek()->yerelPaylasimSuresiAyarla(ms); }
    // Veri iş parçacığı durur (kayıtlar okunmamış hâl); kitapSifirla yeniden başlatır.
    Q_INVOKABLE void veriyiDurdur() { durdur(); }
    // Başka cihazdan verilen ya da geri çekilen onay.
    Q_INVOKABLE void onayiDegistir(bool onayli)
    {
        QMutexLocker k(&hal_->kilit);
        hal_->onayli = onayli;
    }
    Q_INVOKABLE void yuklemeHatasi(const QString& kod)
    {
        QMutexLocker k(&hal_->kilit);
        hal_->yuklemeHatasi = kod;
    }
    Q_INVOKABLE QUrl klasorYap(const QString& ad) const
    {
        const QUrl adres = dosyaAdresi(ad);
        return QDir().mkpath(adres.toLocalFile()) ? adres : QUrl();
    }
    Q_INVOKABLE void asilAyarla(const QString& ad, const QString& metin)
    {
        QMutexLocker k(&hal_->kilit);
        hal_->sahte.asilAdi = ad;
        hal_->sahte.asil = metin.toUtf8();
    }
    // A1 m7: inen asıl kimlikle doğrulanır; tohumlanan `eklenen` kitabın (u-b830f1d3…) gerçek aslı fikstürdeki
    // v1/ornek.epub'dur. Asıl olarak onu verir, SHA-256'sını (dosyaSha biçiminde) döndürür.
    Q_INVOKABLE QString gercekAsliAyarla(const QString& ad = QStringLiteral("kitap.epub"))
    {
        QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/v1/ornek.epub"));
        if (!f.open(QIODevice::ReadOnly))
            return {};
        QMutexLocker k(&hal_->kilit);
        hal_->sahte.asilAdi = ad;
        hal_->sahte.asil = f.readAll();
        return QString::fromLatin1(QCryptographicHash::hash(hal_->sahte.asil, QCryptographicHash::Sha256).toHex());
    }
    // Gruptan listesi (sahte sunucuda): [{kimlik, baslik, yazar, bicim, paylasan, paylasma, bende, benim}]. Kitap
    // servisinin saati ileri alınıp liste yeniden istenir; vekilin (G18 süzgecinden geçmiş) listesi sunucununkine
    // uyana dek beklenir. Kütüphane açıkken de çağrılabilir (liste gelince raf kurulur).
    Q_INVOKABLE bool grupTohumla(const QVariantList& liste)
    {
        QList<kelam::GrupKitabi> grup;
        QSet<QString> bendekiler;
        for (const kelam::KitaplarimOgesi& o : kelam::KitapVekili::ornek()->ogeler())
            bendekiler.insert(o.kayit.kimlik);
        QStringList beklenen;
        for (const QVariant& v : liste) {
            const QVariantMap m = v.toMap();
            kelam::GrupKitabi g;
            g.kimlik = m.value(QStringLiteral("kimlik")).toString();
            g.baslik = m.value(QStringLiteral("baslik")).toString();
            g.yazar = m.value(QStringLiteral("yazar")).toString();
            g.bicim = m.value(QStringLiteral("bicim"), QStringLiteral("epub")).toString();
            g.paylasan = m.value(QStringLiteral("paylasan")).toString();
            g.paylasma = m.value(QStringLiteral("paylasma")).toLongLong();
            g.boyut = 1000;
            g.bende = m.value(QStringLiteral("bende")).toBool();
            g.benim = m.value(QStringLiteral("benim")).toBool();
            if (!g.bende && !g.benim && !bendekiler.contains(g.kimlik))
                beklenen << g.kimlik;
            grup << g;
        }
        int istekler = 0;
        {
            QMutexLocker k(&hal_->kilit);
            hal_->sahte.grup = grup;
            istekler = int(hal_->sahte.listeIstekleri.size());
        }
        saat_ += 60'000;
        kelam::KitapVekili::ornek()->grubuYenile();
        const QDeadlineTimer son(5000);
        for (;;) {
            QStringList gorunen;
            for (const QVariant& v : kelam::KitapVekili::ornek()->grupKitaplari())
                gorunen << v.toMap().value(QStringLiteral("kimlik")).toString();
            bool istendi = false;
            {
                QMutexLocker k(&hal_->kilit);
                istendi = hal_->sahte.listeIstekleri.size() > istekler;
            }
            std::sort(gorunen.begin(), gorunen.end());
            std::sort(beklenen.begin(), beklenen.end());
            if (istendi && gorunen == beklenen)
                return true;
            if (son.hasExpired())
                return false;
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
    }
    // Aşama 4 uçları ağ hatası verir (true) ya da yanıtlar.
    Q_INVOKABLE void cevrimdisi(bool evet)
    {
        QMutexLocker k(&hal_->kilit);
        hal_->sahte.cevrimdisi = evet;
    }
    // Paylaşmayı bırakmanın yanıtı: kitabı başkası da paylaşıyor.
    Q_INVOKABLE void grupta(bool evet)
    {
        QMutexLocker k(&hal_->kilit);
        hal_->sahte.grupta = evet;
    }
    // {paylasilanlar: [[kimlik, ad]], birakilanlar, eklenenler, listeIstekleri (sayı)}
    Q_INVOKABLE QVariantMap grupCagrilari() const
    {
        QMutexLocker k(&hal_->kilit);
        QVariantList paylasilanlar;
        for (const auto& [kimlik, ad] : std::as_const(hal_->sahte.paylasilanlar))
            paylasilanlar << QVariant(QStringList{kimlik, ad});
        return {{QStringLiteral("paylasilanlar"), paylasilanlar},
                {QStringLiteral("birakilanlar"), hal_->sahte.birakilanlar},
                {QStringLiteral("eklenenler"), hal_->sahte.eklenenler},
                {QStringLiteral("listeIstekleri"), int(hal_->sahte.listeIstekleri.size())}};
    }

    // {toplam (Gruptan okumaları hariç), yukleme, istekler (geri çevrilenler dahil), kapatilanlar, adlar, onaylar,
    // silinenler}
    Q_INVOKABLE QVariantMap cagrilar() const
    {
        QMutexLocker k(&hal_->kilit);
        // toplam: Gruptan listesi ve kapağı okumaları sayılmaz (Kütüphane açılınca liste istenir).
        const int okumalar = int(hal_->sahte.listeIstekleri.size() + hal_->sahte.kapakIstekleri.size());
        return {{QStringLiteral("toplam"), hal_->sahte.cagriSayisi - okumalar},
                {QStringLiteral("yukleme"), hal_->sahte.yuklemeBaslatSayisi},
                {QStringLiteral("istekler"), hal_->yuklemeIstekleri},
                {QStringLiteral("kapatilanlar"), hal_->sahte.iptalIstekleri},
                {QStringLiteral("adlar"), hal_->yuklenenAdlar},
                {QStringLiteral("onaylar"), hal_->onaylar},
                {QStringLiteral("silinenler"), hal_->silinenler}};
    }
    // Başlık/yazar (Görev 13): {kitap, baslik, yazar} listeleri (ulaşılamayanlar dahil); ağ hatası açılıp kapanır.
    Q_INVOKABLE QVariantList bilgiCagrilari() const
    {
        QMutexLocker k(&hal_->kilit);
        QVariantList l;
        for (const QStringList& b : std::as_const(hal_->sahte.bilgiler))
            l << QVariant(b);
        return l;
    }
    Q_INVOKABLE void bilgiUlasilamaz(bool evet)
    {
        QMutexLocker k(&hal_->kilit);
        hal_->sahte.bilgiUlasilamaz = evet;
    }
    // Kitaplarım fikstür paketinin özeti (kaydın paketOzeti; PDF kaydı çevirisi sürerken de taşır).
    Q_INVOKABLE QString fiksturOzeti(const QString& kimlik) const
    {
        for (const char* kok : {"/app/src/test/resources/kitaplarim/v1/manifestler/", "/app/src/test/resources/kitaplarim/manifestler/"}) {
            QFile f(QStringLiteral(KELAM_DEPO_KOKU) + QString::fromLatin1(kok) + kimlik + QStringLiteral(".json"));
            if (f.open(QIODevice::ReadOnly))
                return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("paketOzeti")).toString();
        }
        return {};
    }

    // Silmenin eşitlemeden gelen mezarı (kitapSilindi'yi beklemez: yerel silmede zaten yayılmıştır).
    Q_INVOKABLE bool mezarYaz(const QString& kimlik) { return kitaplarimKaydi(kimlik, std::nullopt); }

    // Yükleme ve asıl indirme parçaları (4 MB) parcaBirak() ile tek tek geçer.
    Q_INVOKABLE void parcalariTut() { hal_->tut = true; }
    Q_INVOKABLE void parcaBirak(int sayi) { hal_->izin.release(sayi); }

    // Sınama dizininde dosya (bosluk dolgulu, en az `boyut` bayt).
    Q_INVOKABLE QUrl dosyaYaz(const QString& ad, int boyut = 100) const
    {
        const QUrl adres = dosyaAdresi(ad);
        QFile f(adres.toLocalFile());
        if (!f.open(QIODevice::WriteOnly))
            return {};
        f.write((ad.toUtf8() + '\n').leftJustified(boyut, 'x'));
        return adres;
    }
    // ZIP imzalı dosya (Markdown paketi; yerel denetim yalnız imzaya ve ilk girdiye bakar).
    Q_INVOKABLE QUrl zipYaz(const QString& ad) const
    {
        const QUrl adres = dosyaAdresi(ad);
        QFile f(adres.toLocalFile());
        if (!f.open(QIODevice::WriteOnly))
            return {};
        f.write(QByteArray("PK\x03\x04", 4) + (ad.toUtf8() + '\n').leftJustified(100, 'x'));
        return adres;
    }
    Q_INVOKABLE QString dosyaSha(const QUrl& adres) const
    {
        QFile f(adres.toLocalFile());
        return f.open(QIODevice::ReadOnly)
                   ? QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex())
                   : QString();
    }
    Q_INVOKABLE QString metinSha(const QString& metin) const
    {
        return QString::fromLatin1(QCryptographicHash::hash(metin.toUtf8(), QCryptographicHash::Sha256).toHex());
    }

    // ---- Bağlantıdan ekle (Görev 7) ----
    // Yeni önizleme hâli. ayar: {sonuc (önizleme sonucu, sürüm 1), sayfaHatasi ("YerelAdres"…), baslatHatasi (sunucu
    // kodu) + baslatHataDurumu, mdHatasi (onizlemeMd'nin düştüğü kod), mdHataSayisi (ilk bu kadar onizlemeMd düşer), resimler: {adres: "png:GxY" | "bozuk:GxY" | "hata"}, tut: ["sayfa", "onizleme",
    // "resim", "md"]}. Varsayılan resim 40×30 PNG.
    Q_INVOKABLE void baglantiKur(const QVariantMap& ayar)
    {
        auto h = yeniBaglantiHali();
        h->sonuc = QJsonObject::fromVariantMap(ayar.value(QStringLiteral("sonuc")).toMap());
        const QString sayfaHatasi = ayar.value(QStringLiteral("sayfaHatasi")).toString();
        if (sayfaHatasi == QLatin1String("YerelAdres"))
            h->sayfaHatasi = kelam::baglanti::Hata::YerelAdres;
        else if (sayfaHatasi == QLatin1String("Ulasilamadi"))
            h->sayfaHatasi = kelam::baglanti::Hata::Ulasilamadi;
        h->baslatHatasi = ayar.value(QStringLiteral("baslatHatasi")).toString();
        h->baslatHataDurumu = ayar.value(QStringLiteral("baslatHataDurumu"), 422).toInt();
        h->mdHatasi = ayar.value(QStringLiteral("mdHatasi")).toString();
        h->mdHataSayisi = ayar.value(QStringLiteral("mdHataSayisi")).toInt();
        const QVariantMap resimler = ayar.value(QStringLiteral("resimler")).toMap();
        for (auto it = resimler.cbegin(); it != resimler.cend(); ++it) {
            const QString t = it.value().toString();
            if (t == QLatin1String("hata")) {
                h->resimHatalari.insert(it.key());
                continue;
            }
            const QStringList p = t.section(u':', 1).split(u'x');
            const int g = p.value(0).toInt(), y = p.value(1).toInt();
            h->resimler.insert(it.key(), t.startsWith(QLatin1String("bozuk")) ? bozukPng(g, y) : pngBaytlari(g, y));
        }
        for (const QVariant& k : ayar.value(QStringLiteral("tut")).toList())
            h->tutulan.insert(k.toString());
        {
            QMutexLocker k(&hal_->kilit);
            hal_->baglanti = h;
        }
        QMutexLocker k(&baglantiKilidi_);
        baglanti_ = h;
    }
    // Tutulan kapıdan `sayi` adım geçirir; "hepsi": bütün kapılar açılır (tutma da kalkar).
    Q_INVOKABLE void baglantiGec(const QString& kapi, int sayi)
    {
        const auto h = baglantiHali();
        if (!h)
            return;
        if (kapi == QLatin1String("hepsi")) {
            {
                QMutexLocker k(&h->kilit);
                h->tutulan.clear();
            }
            for (QSemaphore* s : {&h->sayfaKapisi, &h->onizlemeKapisi, &h->resimKapisi, &h->mdKapisi})
                s->release(sayi);
            return;
        }
        QSemaphore& s = kapi == QLatin1String("sayfa")      ? h->sayfaKapisi
                        : kapi == QLatin1String("onizleme") ? h->onizlemeKapisi
                        : kapi == QLatin1String("resim")    ? h->resimKapisi
                                                            : h->mdKapisi;
        s.release(sayi);
    }
    // {sayfalar, resimler (istenen adresler), baslatSayisi, mdIstekleri (sayı), sonMd ([{kimlik, md}]), silinenler
    // (önizleme kimlikleri), paketler (ekleyiciye giden .textpack yolları)}
    Q_INVOKABLE QVariantMap baglantiKayit() const
    {
        const auto h = baglantiHali();
        if (!h)
            return {};
        QMutexLocker k(&h->kilit);
        return {{QStringLiteral("sayfalar"), h->sayfalar},
                {QStringLiteral("resimler"), h->istenenResimler},
                {QStringLiteral("baslatSayisi"), h->baslatSayisi},
                {QStringLiteral("mdIstekleri"), int(h->mdIstekleri.size())},
                {QStringLiteral("sonMd"), h->mdIstekleri.isEmpty() ? QVariantList() : h->mdIstekleri.last().toVariantList()},
                {QStringLiteral("silinenler"), h->silinenler},
                {QStringLiteral("paketler"), paketler_}};
    }
    // Motorun ağ erişimi istek sayısı (Ruling B6: panel hiçbir şey indirmez).
    Q_INVOKABLE int agIstekleri() const { return agFabrikasi().sayac.load(); }

    // Üretimdeki gibi kurulan vekil (KitapKurulumu): sahte indirici, KitapVekili'nin sunucu sağlayıcısı.
    void baglantiVekiliKur(const QString& kok)
    {
        auto* v = new kelam::BaglantiVekili(
            [this] {
                return std::unique_ptr<kelam::baglanti::SayfaIndirici>(
                    std::make_unique<SahteBaglantiIndiricisi>(baglantiHali()));
            },
            kelam::KitapVekili::ornek()->baglantiSunucusu(), this);
        v->kokAyarla(kok);
        v->ekleyiciAyarla([this](const QString& yol, const QString&) { paketler_ << yol; });
        kelam::BaglantiVekili::ornekAyarla(v);
    }

    // Panodaki metin ("Kopyala" sınaması; offscreen'de süreç içi pano).
    Q_INVOKABLE QString panoMetni() const { return QGuiApplication::clipboard()->text(); }

    // Dosya yöneticisinden sürükleme: ogenin ortasına girer; birakma true ise bırakılır, değilse üstünde bekler.
    // Dönen: olay kabul edildi mi.
    Q_INVOKABLE bool surukle(QQuickItem* oge, const QVariantList& adresler, bool birakma)
    {
        QList<QUrl> l;
        for (const QVariant& a : adresler)
            l << a.toUrl();
        mime_ = std::make_unique<QMimeData>();
        mime_->setUrls(l);
        const QPointF yer = oge->mapToScene(QPointF(oge->width() / 2, oge->height() / 2));
        QDragEnterEvent gir(girisYeri(yer), Qt::CopyAction, mime_.get(), Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(oge->window(), &gir);
        if (!birakma)
            return gir.isAccepted();
        QDropEvent birak(yer, Qt::CopyAction, mime_.get(), Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(oge->window(), &birak);
        return birak.isAccepted();
    }
    // Tarayıcıdan sürüklenen düz metin (ör. adres çubuğundaki adres): ogenin ortasına bırakılır.
    Q_INVOKABLE bool metinSurukle(QQuickItem* oge, const QString& metin)
    {
        mime_ = std::make_unique<QMimeData>();
        mime_->setText(metin);
        const QPointF yer = oge->mapToScene(QPointF(oge->width() / 2, oge->height() / 2));
        QDragEnterEvent gir(girisYeri(yer), Qt::CopyAction, mime_.get(), Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(oge->window(), &gir);
        QDropEvent birak(yer, Qt::CopyAction, mime_.get(), Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(oge->window(), &birak);
        return birak.isAccepted();
    }
    Q_INVOKABLE void suruklemeCik(QQuickItem* oge)
    {
        QDragLeaveEvent cik;
        QCoreApplication::sendEvent(oge->window(), &cik);
    }

protected:
    void kitaplarimSunucuya(const QString& kimlik, const std::optional<QJsonObject>& doc, const QString& hlc) override
    {
        esitleme_.telefonYazar(QStringLiteral("kitaplarim"), kimlik, doc, hlc);
    }

private:
    // QDragEnterEvent'in QPoint'li kurucusu 6.12'de kullanımdan kalktı, QPointF'li kurucu 6.12'de geldi.
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    static QPointF girisYeri(const QPointF& yer) { return yer; }
#else
    static QPoint girisYeri(const QPointF& yer) { return yer.toPoint(); }
#endif
    std::shared_ptr<BaglantiHali> yeniBaglantiHali() const
    {
        auto h = std::make_shared<BaglantiHali>();
        h->varsayilanResim = pngBaytlari(40, 30);
        return h;
    }
    std::shared_ptr<BaglantiHali> baglantiHali() const
    {
        QMutexLocker k(&baglantiKilidi_);
        return baglanti_;
    }
    // Süren bağlantı işi bırakılır, kapılar açılır, havuz biter (hâl güvenle değişir).
    void baglantiyiBirak()
    {
        kelam::BaglantiVekili* v = kelam::BaglantiVekili::ornek();
        v->vazgec();
        if (baglantiHali())
            baglantiGec(QStringLiteral("hepsi"), 1000);
        v->islerBitti(10000);
    }

    // Sunucunun `bilgi` ucu gibi (S20): kişinin kaydı yeni adla yazılır; boş (ya da yalnız boşluk) alan kitabın özgün
    // bilgisine döner, ikisi de özgünse `duzenlendi` düşer. Kayıt eşitlemeden gelmiş gibi uygulanır.
    void bilgiyiKaydaYaz(const QString& kitap, const QString& baslik, const QString& yazar)
    {
        std::optional<kelam::Kayit> kayit;
        {
            kelam::Depo depo(dizin_->filePath(QStringLiteral("kelam.sqlite")));
            if (!depo.ac())
                return;
            kayit = depo.kayit(QStringLiteral("kitaplarim"), kitap);
        }
        if (!kayit || !kayit->doc)
            return;
        QJsonObject doc = *kayit->doc;
        if (!ozgunBilgi_.contains(kitap))
            ozgunBilgi_.insert(kitap, {doc.value(QStringLiteral("title")).toString(),
                                       doc.value(QStringLiteral("author")).toString()});
        const auto [ozgunBaslik, ozgunYazar] = ozgunBilgi_.value(kitap);
        const QString b = kelam::bilgiMetni(baslik), y = kelam::bilgiMetni(yazar);
        doc.insert(QStringLiteral("title"), b.isEmpty() ? ozgunBaslik : b);
        doc.insert(QStringLiteral("author"), y.isEmpty() ? ozgunYazar : y);
        doc.insert(QStringLiteral("duzenlendi"), (!b.isEmpty() && b != ozgunBaslik) || (!y.isEmpty() && y != ozgunYazar));
        kitaplarimKaydi(kitap, doc);
    }

    QHash<QString, QPair<QString, QString>> ozgunBilgi_;
    kelam::sinama::SahteEsitlemeSunucusu esitleme_;
    std::unique_ptr<KitapHali> hal_ = std::make_unique<KitapHali>();
    std::unique_ptr<QMimeData> mime_;
    mutable QMutex baglantiKilidi_;
    std::shared_ptr<BaglantiHali> baglanti_;
    QStringList paketler_;
    std::atomic<qint64> saat_{1'000'000'000};   // kitap servisinin saati ("kelam-kitap" iş parçacığı okur)
};

class KitapKurulumu : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
        const QString ayar = qEnvironmentVariable("KELAM_AYAR_DOSYASI");
        if (!ayar.isEmpty())
            QFile::remove(ayar);
        if (!kelam::YaziTipleri::yukle())
            qFatal("Yazı tipleri yüklenemedi");
        // ortakKulliyat() Kitaplarım kökünü ilk çağrıda okur: her şeyden önce ayarlanır.
        qputenv("KELAM_VERI_DIZINI", veriKoku_.path().toUtf8());
        sinama_ = new KitapSinamasi;
        if (!sinama_->sifirla())
            qFatal("Veri iş parçacığı hazır olmadı");
        sinama_->baglantiVekiliKur(veriKoku_.filePath(QStringLiteral("baglanti")));
        qmlRegisterSingletonInstance("KelamSinama", 1, 0, "Sinama", sinama_);
    }
    // Motor her isteği sayan ve reddeden ağ fabrikasıyla (Ruling B6 sınaması; yerel dosya ağsız okunur).
    void qmlEngineAvailable(QQmlEngine* motor) { motor->setNetworkAccessManagerFactory(&agFabrikasi()); }
    void cleanupTestCase()
    {
        if (sinama_)
            sinama_->durdur();
    }

private:
    QTemporaryDir veriKoku_;
    KitapSinamasi* sinama_ = nullptr;   // QML tekili; süreç sonuna dek yaşar
};

QUICK_TEST_MAIN_WITH_SETUP(kelamkitap, KitapKurulumu)
#include "moc_VeriSinamasi.cpp"
#include "qml_kitap_main.moc"
