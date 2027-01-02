#pragma once

// Külliyat ve kitap araması (Task 9). Arka uç ölçümle seçildi (tst_arama::olcum, rapor ve commit mesajı):
// bütün bölüm metni M = 53 130 951 UTF-16 birimi (≤ 60 M) ve katlanmış metinde "hikmet" taraması 26 ms (≤ 150 ms)
// → bellek içi (FTS5 trigram değil).
//
// Dizin: arama sırasıyla (aramaKitapSirasi, Karar 9a) her bölümün ÖZGÜN metni + başlığı + basılı sayfa tablosu. Brief
// "yalnız katlanmış metin" diyordu; özgün metin aynı bellekle (UTF-16, uzunluk korunur) daha çok iş görür ve ölçüldü:
//   - tarama karakter başına katlama tablosuyla yapılır (64 Ki girdilik tablo; "hikmet" 21 ms, katlanmış metinde
//     QStringView::indexOf 26 ms);
//   - parçacıklar (önce/eşleşme/sonra) ve `yer` bölüm yeniden yüklenmeden kurulur (bölüm yüklemek ~2.3 ms/bölüm);
//   - şapkasız kapalıyken eşleşme zaten özgün metnin aramaKatla(…, false) hâliyle karşılaştırılır: ayrı doğrulama
//     adımına ve şapka konumu listesine gerek kalmaz.
// Görünmez karakterler (U+00AD yumuşak tire, U+200E/F yön imleri; şapkasızda ayrık şapka U+0302) taramada sözcük
// içinde atlanır: "hazreti" "Haz\u00ADreti"yi bulur; sonucun uzunluğu metindeki gerçek aralıktır (işaret tam oturur).
// Parçacıklar yalnız gösterimdir: dipnot işaretleri ([1], Pırlanta'da 1) ve görünmez karakterler atılır.
// Önbellek: <onbellekDizini>/arama-v1.bin (bölüm başına qCompress'li metin; anahtar = corpus/ altındaki her dosyanın
// göreli yolu + boyu + değişme zamanının SHA-1'i + KELAM_SURUM + biçim sürümü: külliyat depodan canlı okunur, git pull
// ile değişir). Bozuk ya da eski önbellek (sayılar sınırlı, okuma hatası ve bad_alloc yakalanır) yok sayılır, dizin
// yeniden kurulur.
//
// İş parçacıkları: hazirla() işi tek, düşük öncelikli bir iş parçacığında yapar (önbellekten okur ya da kendi
// Kulliyat örneğiyle sırayla çıkarır: paralel çıkarma Kulliyat'ın 6 dosyalık LRU önbelleğini dövüyordu, 12 s; sırayla
// 1.6 s, Release). Okuyucunun Kulliyat'ının kilidiyle çekişmez. ara() const ve iş parçacığı güvenlidir; GUI iş
// parçacığında çağrılmaz (Kitap kapsamı dizin hazır değilken kitabı diskten yükler).
// Uygulama kapanırken (aboutToQuit) ve yıkıcıda süren iş durdurulup beklenir.
//
// Eklenen kitaplar (Kitaplarım): ekKitaplarAyarla ile verilir, "Tümü"nde külliyattan sonra taranır. Ayrı ve yalnız
// bellektedir (arama-v1.bin'e girmez); liste değişince yalnız yeni kitaplar kendi iş parçacığında okunur.

#include "cekirdek/kulliyat/Kulliyat.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

class QThread;

namespace kelam {

// Arama katlaması; uzunluk korur (UTF-16 birimi başına): Türkçe küçük harf (I → ı, İ → i, öteki QChar::toLower);
// kesme türleri (’ ‘ ` ´ ʼ ʹ ʻ) → ', satır sonu/sekme/U+00A0/U+2028/U+2029 → boşluk; sapkasiz ise â → a, î → i,
// û → u (büyükleri de). ç/ş/ğ/ö/ü ve ı/i ayrımı kalır ("isik" "ışık"ı bulmaz).
QString aramaKatla(const QString& metin, bool sapkasiz);

// Arama sonuçlarının ve "Kitaplara göre" panelinin kitap sırası (Karar 9a). Fırlatır: Kulliyat::raflar() gibi.
// ekKitaplar (eklenenler) verildikleri sırayla sona konur.
QList<KitapBilgisi> aramaKitapSirasi(const Kulliyat& kulliyat, const QList<KitapBilgisi>& ekKitaplar = {});

struct AramaKapsami {
    enum Tur { Tumu, Risale, Kitap } tur = Tumu;
    QString kitap;   // Kitap kapsamında kitap kimliği

    bool operator==(const AramaKapsami&) const = default;
};

struct AramaSonucu {
    QString kitap;    // kimlik
    int bolum = 0;
    int ham = 0;      // bölüm metnindeki UTF-16 ofset
    int uzunluk = 0;
    QString yer;      // "<bölüm başlığı> · s. 312" (basılı sayfası yoksa yalnız başlık)
    QString once, eslesme, sonra;   // parçacık: once + eslesme + sonra metinde ardışık (baştaki/sondaki "…" hariç)

    bool operator==(const AramaSonucu&) const = default;
};

class AramaDizini : public QObject {
    Q_OBJECT

public:
    // kulliyat bu nesneden uzun yaşamalı.
    AramaDizini(const Kulliyat& kulliyat, QString onbellekDizini, QObject* ebeveyn = nullptr);
    ~AramaDizini() override;

    // Arka planda önbellekten yükler ya da kurar; birden çok çağrı tek iş başlatır. Bitince hazirlandi (başarısızsa
    // da: hazir() false kalır, hata() dolu). Hazır olana dek yalnız Kitap kapsamı çalışır.
    void hazirla();
    bool hazir() const;
    QString hata() const;
    // Bu cihazda okunabilen eklenen kitapların tamamı (GUI iş parçacığı). Listeden düşen kitap hemen aranmaz olur; yeni
    // kitaplar arka planda okunur; okuma sürerken gelenler onu baştan başlatmaz, ardından okunur. İçeriği değişen paket listeden düşüp yeniden girmelidir. Okunanlar yerleştikçe
    // ekKitaplarHazir; aynı listede hiçbir şey olmaz. Okunamayan kitap atlanır (liste değişince yeniden denenir).
    void ekKitaplarAyarla(const QList<KitapBilgisi>& kitaplar);
    // Listedeki eklenen kitabın paketi yerinde değişti (büyüyen paket v3'ün yeni bölümü indi ya da yeniden indi): kitap
    // arka planda yeniden okunur; o ana dek dizindeki eski kopyası aranır. Listede olmayan kitapta hiçbir şey yapmaz.
    void ekKitapYenile(const QString& kimlik);
    bool onbellektenYuklendi() const;   // son hazırlık önbellekten mi (sınamalar)

    // sorgu aramaKatla ile katlanır (baştaki/sondaki boşluk korunur; kırpmak çağıranın işi). Sonuçlar kitap sırası
    // + bölüm + ofset, örtüşmeyen eşleşmeler; en çok sinir tane (parçacıklı). kitapSayilari: kapsamdaki BÜTÜN
    // eşleşmelerin kitap başına sayısı (sinirdan bağımsız). Dizin hazır değilken Tumu/Risale boş döner.
    // iptal true dönerse arama bölüm aralarında bırakılır (sonuç eksik; çağıran atar).
    QList<AramaSonucu> ara(const QString& sorgu, const AramaKapsami& kapsam, bool sapkasiz, int sinir = 500,
                           QHash<QString, int>* kitapSayilari = nullptr,
                           const std::function<bool()>& iptal = {}) const;

    // Kitap kimliğinden başlık (dizin hazırsa dizinden; değilse külliyattan). Fırlatmaz; bilinmiyorsa boş.
    QString kitapBasligi(const QString& kimlik) const;
    // Kitabın arama sırası (külliyat, sonra ek kitaplar); dizin hazır değilse ya da kitap yoksa −1.
    int kitapSirasi(const QString& kimlik) const;

    struct Bolum;
    struct Kitap;
    struct Veri;

signals:
    void hazirlandi();
    void ekKitaplarHazir();
    void ilerledi(int bitti, int toplam);   // kitap sayısıyla

private:
    std::shared_ptr<const Veri> veri() const;
    std::shared_ptr<const Veri> ek() const;
    void ekKur();    // ekIstenen_'de olup ek_'te olmayanları okur
    void ekYerlestir(const QList<std::shared_ptr<const Kitap>>& okunan);
    // Dizinden ya da (hazır değilken) diskten; diskten yüklenen son kitap saklanır. iptal true dönerse yükleme bölüm
    // arasında bırakılır, yarım kitap saklanmaz (nullptr).
    std::shared_ptr<const Kitap> kitapVerisi(const QString& kimlik, const std::function<bool()>& iptal) const;
    void durdur();   // süren hazırlığı bırakır ve bekler (GUI iş parçacığı)

    const Kulliyat& kulliyat_;
    QString onbellekDizini_;
    mutable QMutex kilit_;
    std::shared_ptr<const Veri> veri_;                // kilit_ ile
    mutable std::shared_ptr<const Kitap> sonKitap_;   // kilit_ ile; dizin hazır değilken yüklenen son kitap
    QString hata_;
    bool onbellekten_ = false;
    std::atomic<bool> hazir_{false};
    std::atomic<bool> durdur_{false};
    QThread* is_ = nullptr;

    std::shared_ptr<const Veri> ek_;                  // kilit_ ile; eklenen kitaplar
    QList<KitapBilgisi> ekIstenen_;
    QThread* ekIs_ = nullptr;
    QList<KitapBilgisi> ekOkunan_;                    // süren okumanın kitapları
    QSet<QString> ekYenilenecek_;                     // ekKitapYenile: dizinde olsa da yeniden okunacaklar
    QSet<QString> ekGecersiz_;                        // okunurken listeden çıkanlar (paketi değişmiş olabilir): sonucu atılır
    quint64 ekNesil_ = 0;                             // kilit_ ile; liste her değişince artar (sonKitap_ eskimesin)
    std::atomic<bool> ekIptal_{false};                // kapanıyor: süren okuma bırakılır
};

} // namespace kelam
