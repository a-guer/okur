#pragma once

// Kendi kitabını ekleme ve Kitaplarım rafının GUI tarafı (QML tekili KitapVekili; C++ ile ornek() paylaşılır).
// Ağ ve disk işi "kelam-kitap" iş parçacığındaki KitapServisi'nde yapılır; bu sınıf yalnız kuyruklu çağrı ve
// sinyalle konuşur. Kayıtlar VeriVekili'nden (eşitlemenin `kitaplarim` ad alanı) gelir; yerel durum (indiriliyor,
// hazır...) servisten. Eklenen kitap yokken hiçbir şey görünmez: kitaplar boş, ekleme boş.
//
// Servis iş parçacığı VeriVekili hazır olunca kurulur, durunca (ya da uygulama kapanırken) bitirilir.

#include "cekirdek/kitaplarim/GrupKitaplari.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

class QJSEngine;
class QQmlEngine;
class QThread;

namespace kelam {

class KitapServisi;
class KitapSunucusu;
class VeriVekili;

class KitapVekili : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // {kimlik, baslik, yazar, bicim: "EPUB"|"TXT"|"MD"|"PDF", asilAdi, durum, hata, yerelDurum, oran, kapak (file URL),
    // eklenme, paylasildi, gruptan, pdf ({sayfa, biten, tahminiSn, neden, devamZamani} ya da null), kontrol (kontrol
    // edilmesi gereken sayfa sayısı), taranmis, duzenlendi}; eklenme azalan.
    Q_PROPERTY(QVariantList kitaplar READ kitaplar NOTIFY kitaplarDegisti)
    // Eşitleme açık (VeriVekili.esitlemeDurumu.acik): kitap eklenebilir.
    Q_PROPERTY(bool eklenebilir READ eklenebilir NOTIFY eklenebilirDegisti)
    // {ad, oran} (yükleme sürerken), {ad, oran, tur: "indirme"} ("Aslını indir…" sürerken) ya da boş.
    Q_PROPERTY(QVariantMap ekleme READ ekleme NOTIFY eklemeDegisti)
    // {kabul, kullanim, kota} (onayiYenile / onay verilince dolar) ya da boş.
    Q_PROPERTY(QVariantMap onay READ onay NOTIFY onayDegisti)
    // KitapMetinleri'nin hepsi {ad: metin} ve ONAY_PARAGRAFLARI (liste): QML metni buradan alır (Android'le aynı
    // kaynak).
    Q_PROPERTY(QVariantMap metinler READ metinler CONSTANT)
    // Gruptan rafı (G18): başkasının paylaştığı, bende olmayan kitaplar, en yeni paylaşım önce: {kimlik, baslik, yazar,
    // bicim, kapak (file URL ya da boş), paylasanMetni, ekleniyor}. Metinler düzdür (Text.PlainText). Eşitleme kapalıyken
    // boş. ekleniyor: istek sürüyor, onay bekliyor ya da eklendi ve kaydı henüz gelmedi (kart kayıt gelince kalkar).
    Q_PROPERTY(QVariantList grupKitaplari READ grupKitaplari NOTIFY grupKitaplariDegisti)
    // Paylaşırken son yazılan ad (yalnız bu cihazda; Ayarlar).
    Q_PROPERTY(QString sonPaylasimAdi READ sonPaylasimAdi NOTIFY sonPaylasimAdiDegisti)
    // M12 / R22: Kütüphane'de boş raf ipucu (KITAPLARIM_BOS) gösterilsin mi. Yalnız kayıtlar okunmuş ve boşken, yükleme
    // sürmezken (şerit kendisi söyler) ve kalıcı bayrak (Ayarlar.kitaplarimIpucuKapandi) konmamışken. "Tümü" süzgeci
    // QML'in koşuludur. Android'deki kitaplarimIpucuGorunsun ile aynı kural.
    Q_PROPERTY(bool rafIpucu READ rafIpucu NOTIFY rafIpucuDegisti)
    // M13: az önce eklenen, rafın geçmesini bekleyen kitap (yoksa boş). Kütüphane kartını gösterince sonEklenenGoruldu.
    Q_PROPERTY(QString sonEklenen READ sonEklenen NOTIFY sonEklenenDegisti)
    Q_PROPERTY(QStringList bilgiYazilanlar READ bilgiYazilanlar NOTIFY bilgiYazilanlarDegisti)

public:
    // M13: ekleme bu kadar önce istendiyse (ya da onay verildiyse) raf kitaba geçer; geçmezse süre dolunca ileti.
    static constexpr int GECIS_SURESI_MS = 15000;
    // Bu cihazdan paylaşılan ya da bırakılan kitabın kaydı eşitlenene dek rozet ve menünün yerel bilgiyle gösterildiği
    // en uzun süre (Android YerelPaylasimlar.SURE_MS).
    static constexpr int YEREL_PAYLASIM_MS = 120'000;
    // İki "eklendi" iletisi bu aralıkta gelirse ikincisi ikisini birlikte anar (Kütüphane iletiyi 4 sn gösterir).
    static constexpr int ILETI_SURESI_MS = 4000;
    static constexpr int ILETI_AD_ENCOK = 3;   // birleşik "eklendi" iletisi en çok son 3 adı anar

    static KitapVekili* ornek();                           // VeriVekili::ornek()'e bağlı
    static KitapVekili* create(QQmlEngine*, QJSEngine*);   // QML tekil fabrikası → ornek()
    ~KitapVekili() override;

    // Sınamalar: sahte sunucu üreticisi (sonraki servis kuruluşundan geçerli).
    using SunucuFabrikasi = std::function<std::unique_ptr<KitapSunucusu>(const QUrl& sunucu, const QString& token)>;
    void sunucuFabrikasiAyarla(SunucuFabrikasi f);
    // Bağlantıdan ekle (BaglantiVekili) için iş başına sunucu: herhangi bir iş parçacığından çağrılır; eşitleme kapalıysa
    // ya da servis yokken nullptr. iptal true dönünce süren istek kesilir.
    using BaglantiSunucusu = std::function<std::shared_ptr<KitapSunucusu>(const std::function<bool()>& iptal)>;
    BaglantiSunucusu baglantiSunucusu() const;

    QVariantList kitaplar() const { return kitaplar_; }
    bool eklenebilir() const { return eklenebilir_; }
    QVariantMap ekleme() const { return ekleme_; }
    QVariantMap onay() const { return onay_; }
    QVariantMap metinler() const;
    QVariantList grupKitaplari() const { return grupKitaplari_; }
    QString sonPaylasimAdi() const;
    bool rafIpucu() const;
    QString sonEklenen() const { return sonEklenen_; }
    // Başlık/yazarı kaydedilmekte olan kitaplar (pencere meşgul görünür; pencereden bağımsız).
    QStringList bilgiYazilanlar() const;
    // R22: × düğmesi. Bayrak kalıcıdır.
    Q_INVOKABLE void ipucuKapat();
    // M13: Kütüphane eklenen kitabın kartını gösterdi: bekleyenlerin hepsi görülmüş sayılır, ileti çıkmaz.
    Q_INVOKABLE void sonEklenenGoruldu();
    // Bildirim tekili şimdi [metin]'i gösteriyor (Kütüphane bağlar): son "eklendi" iletisi değilse birleşik iletinin ad
    // listesi sıfırlanır (m7: yerini başka ileti aldı, eski adlar ekranda değil).
    Q_INVOKABLE void iletiGosterildi(const QString& metin);
    // Sınamalar: geçiş süresi (ms).
    void gecisSuresiAyarla(int ms) { gecisSuresiMs_ = ms; }
    // Yerel paylaşma bilgisinin süresi (sınama; olağanı YEREL_PAYLASIM_MS); süresi dolanlar hemen düşer.
    void yerelPaylasimSuresiAyarla(int ms);
    // Task 8'in raf modeli için (eklenme azalan).
    QList<KitaplarimOgesi> ogeler() const { return ogeler_; }
    // Gruptan rafının modeli için grupKitaplari'nın kaynağı (G18 süzgecinden geçmiş, en yeni paylaşım önce; kapakYolu
    // inmiş kapak) ve "ekleniyor" gösterilen kimlikler. İkisi değişince grupKitaplariDegisti.
    QList<GrupKitabi> grupOgeleri() const { return grupOgeleri_; }
    QSet<QString> gruptanEklenenler() const;
    // Gruptan kartındaki "<ad> paylaştı" / PAYLASAN_ADSIZ (tek yer: vekilin listesi ve KutuphaneModeli). Düz metindir.
    static QString paylasanMetni(const QString& paylasan);
    // Paylaşma penceresinin önizlemesi: yazılan ad sunucuya gideceği gibi düzeltilip (paylasimAdi) bu metne çevrilir.
    Q_INVOKABLE QString paylasanOnizlemesi(const QString& ad) const;
    // Ad alanının düzenlemesi sunucunun sayımıyla sığdırılır (paylasimAdiSigdir): {metin, imlec (-1: dokunma)}.
    Q_INVOKABLE QVariantMap paylasimAdiSigdir(const QString& onceki, const QString& yeni) const;

    // Kitap bu cihazda açılamıyorsa kullanıcıya söylenecek neden; açılabiliyorsa (ya da eklenen kitap değilse) boş.
    Q_INVOKABLE QString acilmazNedeni(const QString& kimlik) const;
    // Eklenen kitabın dış bağlantısı (R8, R16): {guvenli, anaMakine, acilabilir} (cizim::baglantiGuvenli,
    // baglantiAnaMakinesi, baglantiAcilabilir). Güvensiz adreste onay penceresi açılmaz.
    Q_INVOKABLE QVariantMap baglantiBilgisi(const QString& adres) const;
    // Kitap ekle penceresinin "Kopyala"sı (MD4): metni panoya yazar (yalnız kullanıcının basmasıyla çağrılır). Pano metni
    // geri okununca aynıysa YONERGE_KOPYALANDI bildirimi yayılır ve true döner; pano yoksa ya da yazılamadıysa false,
    // bildirim yok (yönerge kutusundan elle seçilip kopyalanabilir).
    Q_INVOKABLE bool panoyaKopyala(const QString& metin);
    // Onaylanan dış adresi tarayıcıda açar: kural ve açılabilirlik yeniden denetlenir, sonra QUrl katı kipte geçerli,
    // şeması http/https/mailto ve (mailto dışında) ana makinesi pencerede gösterilenle aynı olmalı; değilse false, hiçbir
    // şey açılmaz. QDesktopServices::openUrl başarısızsa da false (pencere BAGLANTI_ACILAMADI der).
    Q_INVOKABLE bool disBaglantiAc(const QString& adres);
    Q_INVOKABLE void ekle(const QUrl& dosya);
    // Bağlantıdan ekle paketi (<önbellek>/baglanti/<iş>/<ad>.textpack): ekle(QUrl::fromLocalFile(yol)) gibi kuyruğa
    // girer; iş bitince (başarı, kalıcı hata, iptal) dosya ve klasörü silinir. Eşitleme kapalıysa hemen silinir.
    void geciciPaketiEkle(const QString& yol, const QString& sahip = {});   // sahip: hazırlandığı hesap (I-1)
    // onaySoruldu'nun yanıtı; false yalnız bekleyen kuyruğu boşaltır (sunucuya gitmez).
    Q_INVOKABLE void onayla(bool kabul);
    // Ayarlar: verilmiş onayı geri çeker; sunucu eklenen bütün kitapları siler. Sonuç onayDegisti ya da bildirim.
    Q_INVOKABLE void onayiGeriCek();
    Q_INVOKABLE void sil(const QString& kimlik);
    Q_INVOKABLE void asliniIndir(const QString& kimlik, const QUrl& hedef);
    // Başlık/yazar (S20); sonuç kayıtla gelir, hata bildirim olarak.
    // Başlık/yazar (S20). Sonuç bilgiBitti ile gelir (hataMetni boşsa başarılı); aynı kitabın isteği sürerken ikinci
    // çağrı yok sayılır (bilgiYazilanlar).
    Q_INVOKABLE void bilgiYaz(const QString& kimlik, const QString& baslik, const QString& yazar);
    // Başlık/yazar alanının düzenlemesi sunucunun sayımıyla sığdırılır (bilgiAlaniSigdir): {metin, imlec}.
    Q_INVOKABLE QVariantMap bilgiAlaniSigdir(const QString& onceki, const QString& yeni) const;
    // "Aslını göster": sonuç sayfaGoruntusu.
    Q_INVOKABLE void sayfaGoruntusuIste(const QString& kimlik, int sayfa);
    // "Aslını indir…" için önerilen yer: <İndirilenler>/<asilAdi>.
    Q_INVOKABLE QUrl asilKayitAdresi(const QString& kimlik) const;
    // Kaydetme penceresinde seçilen ad → {adres, ad, uzerineYazar}: kitabın uzantısı yoksa eklenir (Markdown'da .md
    // de .markdown da kitabın uzantısı sayılır; büyük/küçük harf duyarsız). uzerineYazar:
    // uzantı eklenince var olan bir dosyaya denk geldi; sistem penceresi bunu sormamıştır, yazmadan önce sorulmalı.
    // Dosyaya özgü bildirim: "<dosya adı>: <metin>" (yalnız ekranda).
    Q_INVOKABLE QString dosyaHatasi(const QUrl& dosya, const QString& metin) const;
    Q_INVOKABLE QVariantMap asilHedefi(const QString& kimlik, const QUrl& secilen) const;
    Q_INVOKABLE void iptal();
    Q_INVOKABLE void onayiYenile();
    // Grupla paylaşma. Sonuç paylasimBitti ile gelir; aynı kitabın isteği sürerken ikinci çağrı yok sayılır.
    Q_INVOKABLE void paylas(const QString& kimlik, const QString& ad);
    Q_INVOKABLE void birak(const QString& kimlik);
    // Gruptan rafından kitaplığa ekler; hata bildirim ile gelir. Sürerken ikinci çağrı yok sayılır.
    Q_INVOKABLE void gruptanEkle(const QString& kimlik);
    // Kütüphane açılınca (en çok 10 sn'de bir sunucuya gider).
    Q_INVOKABLE void grubuYenile();

    // Servis iş parçacığı (VeriVekili hazır olunca kendiliğinden; sınamalar elle çağırabilir). durdur kapanışta da
    // çağrılır (aboutToQuit).
    void servisiBaslat();
    void durdur();
    bool servisCalisiyor() const { return servis_ != nullptr; }
    // Ekran görüntüleri (EkranAl) ve model sınamaları: servissiz sabit durum; nullopt gerçek duruma döndürür. grup:
    // servisin listesiymiş gibi (süzülmemiş), grupKapaklari: kapak özeti → dosya yolu.
    struct SinamaDurumu {
        bool eklenebilir = false;
        QVariantMap ekleme, onay;
        QList<GrupKitabi> grup;
        QHash<QString, QString> grupKapaklari;
        QSet<QString> grupEkleniyor;   // "Kitaplığıma ekle"si sürüyor gösterilen kartlar
        bool rafIpucu = false;         // boş raf ipucu gösterilir (Kitaplarım kayıtlarından bağımsız)
        // Kitaplarım'a eklenen sabit öğeler (kayıt + yerel hâl; ör. PDF kartının durumları), gerçek kayıtların yanında.
        QList<KitaplarimOgesi> ogeler = {};
    };
    void sinamaDurumu(const std::optional<SinamaDurumu>& durum);
    // Sınamalar: kitap servisinin saati (Gruptan listesinin 10 sn kuralı); sonraki servis kuruluşundan geçerli.
    void servisSaatiAyarla(std::function<qint64()> saat) { servisSaati_ = std::move(saat); }

signals:
    void kitaplarDegisti();
    void ogelerDegisti();
    void eklenebilirDegisti();
    void eklemeDegisti();
    void onayDegisti();
    // Kitap eklemek için onay gerekiyor (QML onay penceresini açar; onayla(bool) ile yanıtlanır).
    void onaySoruldu();
    void bildirim(const QString& metin);
    void kitapSilindi(const QString& kimlik);
    // R14: bu cihazdaki paketi değişti (KitapServisi::kitapGuncellendi); açık kitap Okuma.qml'de kapanır.
    void kitapGuncellendi(const QString& kimlik);
    // Büyüyen paket kuruldu ve büyüme kuralı tuttu (KitapServisi::paketBuyudu): açık kitap kapanmaz.
    void paketBuyudu(const QString& kimlik);
    // Sayfa görüntüsü hazır (adres: file URL) ya da alınamadı (adres boş; hata: nedeni, KitapMetinleri; Görev 14: panel
    // gösterir, ayrıca bildirim çıkmaz); yenidenDenenir: panel "Yeniden dene"yi gösterir mi
    // (KitapServisi::sayfaGoruntusu).
    void sayfaGoruntusu(const QString& kimlik, int sayfa, const QString& adres, const QString& hata,
                        bool yenidenDenenir);
    void grupKitaplariDegisti();
    void sonPaylasimAdiDegisti();
    // Gruptan ekleme bitti (eklendi: sunucu ekledi, kayıt bekleniyor; değilse düştü ve iletisi bildirim'le gelir).
    void gruptanEklemeBitti(const QString& kimlik, bool eklendi);
    // paylas/birak bitti; hataMetni boşsa başarılı (hata metnini pencere gösterir). Başarıda önce bildirim gelir (A4 I1,
    // Android PaylasimDenetcisi): PAYLASILDI, bırakılan kitabı başkası da paylaşıyorsa HALA_GRUPTA, değilse
    // PAYLASIM_BIRAKILDI; kartın rozeti ve menüsü kayıt eşitlenmeden yeni hâle geçer.
    void paylasimBitti(const QString& kimlik, const QString& hataMetni);
    void rafIpucuDegisti();
    void sonEklenenDegisti();
    void bilgiBitti(const QString& kimlik, const QString& hataMetni);
    void bilgiYazilanlarDegisti();

private:
    explicit KitapVekili(VeriVekili* veri, QObject* ebeveyn);

    void ogeleriKur();
    void kayitlarDegisti();
    void eklenebilirYenile();
    void cekmeDurumunuGonder();   // servise EsitlemeDurumu::cekmeBitti; kayıt listesiyle aynı kuyruktan, ondan sonra
    void onayiUnut();
    void kapaliysaGrubuTemizle();   // eşitleme kapalıyken (çıkış, 401, açılış) Gruptan önbelleği silinir
    void grubuKur();
    void grubuUnut();   // yalnız ekrandaki hâli
    bool paylasimBaslat(const QString& kimlik, bool paylas);
    // Şeritteki iş türü (indirme: asıl indirme, değilse yükleme) kesilir; öbür tür sürer.
    void kes(bool indirme);
    void ipucuYenile();
    // M13: servis kitabı ekledi (ad: yüklenen dosyanın adı).
    void eklendi(const QString& kitap, const QString& ad);
    void eklendiginiSoyle(const QString& ad);

    VeriVekili* veri_;
    QThread* is_ = nullptr;
    KitapServisi* servis_ = nullptr;
    quint64 nesil_ = 0;
    SunucuFabrikasi fabrika_;
    struct SunucuKutusu;   // baglantiSunucusu'nun her iş parçacığından okuduğu kimlik kaynağı ve fabrika
    std::shared_ptr<SunucuKutusu> kutu_;

    bool eklenebilir_ = false;
    bool sinamada_ = false;
    QList<KitaplarimOgesi> sinamaOgeleri_;
    // İptal edilen türün gecikmiş ilerlemesi kuyruk boşalana (ya da o türden yeni iş istenene) dek gösterilmez.
    bool yuklemeIptalEdildi_ = false;
    bool indirmeIptalEdildi_ = false;
    QVariantMap ekleme_, onay_;
    QList<KitaplarimOgesi> ogeler_;
    QVariantList kitaplar_;
    QHash<QString, QPair<QString, double>> yerel_;   // kimlik → (yerelDurum, oran)
    QHash<QString, QString> kapaklar_;               // kimlik → kapak dosya yolu (hazır kopya)
    QSet<QString> bilinenler_;                       // son listedeki kimlikler (düşeni kitapSilindi bildirir)
    QSet<QString> gizlenenler_;                      // rafta gösterilmeyenler (raftaGosterilir); silinmiş sayılmazlar
    QSet<QString> bildirilenSilmeler_;
    qint64 sonEsitleme_ = 0;
    QList<GrupKitabi> grup_;                         // servisin son listesi (süzülmemiş)
    QHash<QString, QString> grupKapaklari_;          // kapak özeti → dosya yolu
    QHash<QString, bool> gruptanEklenen_;            // "ekleniyor" gösterilen kartlar; true: sunucu ekledi, kayıt bekleniyor
    QHash<QString, bool> paylasimSuren_;             // kimlik → paylaşma (true) ya da bırakma sürüyor
    QSet<QString> halaGrupta_;                       // bırakıldı ama başkası da paylaşıyor (paylasimBitti'den önce gelir)
    // A4 I1 (Android YerelPaylasimlar): bu cihazdan az önce paylaşılan (true) ya da bırakılan (false), kaydı henüz
    // eşitlenmemiş kitaplar; ogeleriKur kaydın `paylasildi`sinin yerine bunu koyar. Kayıt aynı değerle gelince, kitap
    // gidince ya da süre (yerelPaylasimMs_) dolunca düşer. zaman: saat_.
    struct YerelPaylasim {
        bool deger = false;
        qint64 zaman = 0;
    };
    QHash<QString, YerelPaylasim> yerelPaylasim_;
    int yerelPaylasimMs_ = YEREL_PAYLASIM_MS;
    QTimer* yerelPaylasimSaati_ = nullptr;
    void yerelPaylasimlariDusur();   // süresi dolanlar düşer; değiştiyse öğeler yeniden kurulur; saat yeniden kurulur
    bool supuruldu_ = false;         // A1 m8: bu servis oturumunda kayıtsız izler süpürüldü
    QDateTime servisBaslangici_;     // A1 m8: bundan (bir saniye payla) sonra yazılan iz süpürülmez
    QSet<QString> bilgiSuren_;                       // başlık/yazarı kaydedilen kitaplar
    QHash<QString, QPair<QString, bool>> yerelAyrinti_;   // kimlik → (kalıcı indirme hatası kodu, kopya var)
    QVariantList grupKitaplari_;
    QList<GrupKitabi> grupOgeleri_;
    std::function<qint64()> servisSaati_;
    bool baslikVerildi_ = false;
    // Boş raf ipucu: kayıtlar bu veri oturumunda okundu (hazırdan sonraki ilk kitaplarimDegisti); son bildirilen değer.
    bool kayitlarOkundu_ = false;
    bool rafIpucu_ = false;
    bool sinamaIpucu_ = false;
    // "Eklendi": son ekleme isteğinin (ya da onayın) anı, yüklenen dosyanın adı, rafın geçmesini bekleyenler (kitap →
    // jeton: süresi dolan zamanlayıcı yalnız kendi isteğini düşürür) ve son iletinin anı ile andığı adlar.
    QElapsedTimer saat_;
    std::optional<qint64> sonEkleme_;
    QString yuklenenAd_;
    QHash<QString, quint64> gecisBekleyen_;
    quint64 gecisJetonu_ = 0;
    QString sonEklenen_;
    int gecisSuresiMs_ = GECIS_SURESI_MS;
    qint64 sonIletiAni_ = -1;
    QStringList sonIletiAdlari_;
    QString sonEklendiMetni_;
    bool baskaIletiGeldi_ = false;
};

} // namespace kelam
