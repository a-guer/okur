#pragma once

// Yerel depo (SQLite, QSQLITE): üç tablo.
//   kayit(ns, key, doc, hlc, deleted, seq)  bütün ad alanlarının son bilinen hâli; doc kompakt JSON ya da NULL
//   giden(ns, key, hlc)                     sunucuya gönderilecek yerel yazımlar (yazma anındaki HLC'yle)
//   durum(anahtar, deger)                   cihaz/eşitleme durumu (cihaz.kurulum, esitleme.*, hlc.son, blob.*, hesap.*,
//                                           plan.* — alınmış okuma planları, PlanAlici)
//
// İş parçacığı kuralı: Depo yalnız ac()'ı çağıran iş parçacığında kullanılır (Qt SQL bağlantısı iş parçacığına
// bağlıdır) ve orada yok edilir. Uygulamada bu iş parçacığı veri iş parçacığıdır (VeriServisi); GUI iş
// parçacığında SQLite yazımı yapılmaz.
//
// Hata: ac() false, islem() false döner. Diğer bütün yöntemler SQL hatasında DepoHatasi fırlatır
// (ileti sorgu adını ve SQLite hata metnini taşır, belge içeriğini taşımaz).

#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

class QThread;

#include <functional>
#include <optional>
#include <stdexcept>
#include <utility>

namespace kelam {

struct Kayit {
    QString ns, key;
    std::optional<QJsonObject> doc;   // silindi ise boş
    QString hlc;
    bool silindi = false;
    qint64 seq = 0;                   // sunucu sırası (0: sunucuda olduğu bilinmiyor); yerel yazım var olanı değiştirmez
};

class DepoHatasi : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Depo {
public:
    // SQLite JSON1 (json_valid/json_extract) ac()'ta bir kez denetlenir; yoksa JSON sorguları C++ taramasına düşer.
    // Yok: denetimi atlayıp taramayı zorlar (yalnız sınama, iki yolun aynı sonucu verdiğini göstermek için).
    enum class JsonDestegi { Algila, Yok };

    // Diske hiçbir şey yazmayan depo: her örnek kendi veritabanıdır, örnekle birlikte yok olur (Okur Sunum: kişi verisi).
    static inline const QString BELLEKTE = QStringLiteral(":memory:");

    // Bağlantı adı her örnek için benzersizdir; açan iş parçacığında kullanılır.
    explicit Depo(QString dosya, JsonDestegi json = JsonDestegi::Algila);
    ~Depo();
    Depo(const Depo&) = delete;
    Depo& operator=(const Depo&) = delete;

    // Şemayı kurar (IF NOT EXISTS), journal_mode = WAL, busy_timeout = 5000, user_version = 1.
    // user_version > 1 (daha yeni sürümün deposu) → false; dosyaya dokunulmaz.
    bool ac();
    QString dosya() const { return dosya_; }
    bool jsonDestegi() const { return json_; }   // ac()'tan sonra anlamlı

    std::optional<Kayit> kayit(const QString& ns, const QString& key) const;
    QList<Kayit> kayitlar(const QString& ns) const;      // key sırasıyla
    QList<Kayit> butunKayitlar() const;                   // (ns, key) sırasıyla
    // ns'nin canlı kayıtlarından belgesinin üst düzey `alan` alanı JSON metni olarak `deger`e eşit olanların
    // anahtarları, key sırasıyla (SQLite json_extract; sayı/bool/null değerler eşleşmez). Sözcük silmesinin kademesi
    // çocukları belgeleri ayrıştırmadan böyle bulur. JSON1 yoksa aynı sonuç ns'nin canlı belgeleri C++'ta taranarak
    // bulunur (yalnız metin değerler eşleşir).
    QStringList alanDegeriyleAnahtarlar(const QString& ns, const QString& alan, const QString& deger) const;

    // kayit'a yazar (deleted = 0, seq korunur) ve giden'e (ns, key, hlc) işaret bırakır; tek işlem.
    void yerelYaz(const QString& ns, const QString& key, const QJsonObject& doc, const QString& hlc);

    // Yerel silme (bağlayıcı kural): satır KALDIRILMAZ; kayit satırı deleted = 1, doc = NULL ve yeni HLC'yle
    // mezar taşı olarak kalır (seq korunur) ve giden'e (ns, key, hlc) işaret bırakır; tek işlem. Satır
    // kaldırılırsa uzaktanUygula karşılaştıracak yerel HLC bulamaz ve silmeden daha eski bir uzak güncelleme
    // sessizce kazanır (silinen kayıt geri gelir). Kayıt yoksa ya da zaten silinmişse hiçbir şey yazılmaz.
    void yerelSil(const QString& ns, const QString& key, const QString& hlc);

    // Sözlük ad alanlarının uzak kayıt uygulaması (SozlukAdAlanlari) için; bir Depo işleminin içinde çağrılır.
    //
    // birlesikYaz: doc'u yazar (deleted = 0, seq verilen); saklanan hlc = max(yerel.hlc, hlc) (dize karşılaştırması,
    // HLC dize sırası zaman sırasıdır). giden'e DOKUNMAZ: GERI_GONDER'i işaretlemek çağıranındır.
    void birlesikYaz(const QString& ns, const QString& key, const QJsonObject& doc, const QString& hlc, qint64 seq);
    // kademeliSil: kayıt varsa deleted = 1, doc = NULL; hlc ve seq aynen kalır. giden'e DOKUNMAZ: bekleyen yerel
    // yazım (ör. ebeveyni uzaktan silinen notun düzenlemesi) silme olarak gider. Kayıt yoksa satır açılmaz.
    void kademeliSil(const QString& ns, const QString& key);

    // Sunucudan gelen kayıt. giden'de aynı anahtar varsa ve yerel kayit.hlc > uzak.hlc → Yoksayildi (yerel
    // bekleyen yazım daha yeni). Değilse kayıt uzakla değiştirilir (doc, hlc, deleted, seq), giden satırı
    // hlc ≤ uzak.hlc ise silinir → Uygulandi. Tek işlem.
    // Sahipsiz giden (kayit satırı yok): korunacak yerel belge olmadığından uzak uygulanır ve giden satırı
    // HLC'sinden bağımsız silinir.
    enum class Uygulama { Uygulandi, Yoksayildi };
    Uygulama uzaktanUygula(const Kayit& uzak);

    struct Giden { QString ns, key, hlc; };
    QList<Giden> giden(int sinir) const;                  // hlc sırasıyla; sinir < 0 → hepsi
    // Yalnız HLC değişmediyse siler: uçuştayken yeniden yazılan kayıt giden'de kalır. seq > 0: sunucunun kabul ettiği kaydın
    // sırası, satır silindiyse aynı işlemde yazılır (kaydın sunucuda olduğu geri çekilmeden de bilinir).
    void gonderildi(const QString& ns, const QString& key, const QString& hlc, qint64 seq = 0);
    // seq = 0: bu kaydın (bütün kayıtların) sunucuda olduğu bilinmiyor; kayitlariSakla onu saklar.
    void sirayiSifirla(const QString& ns, const QString& key);
    void siralariSifirla();
    void gidenDusur(const QString& ns, const QString& key);
    std::optional<QString> gidenHlc(const QString& ns, const QString& key) const;   // bekleyen yazımın HLC'si
    void gideneEkleYoksa(const QString& ns, const QString& key, const QString& hlc);
    void gidenTemizle();
    int gidenSayisi() const;
    // Bu ad alanlarındaki canlı kayıtlar; yalnizGiden: içlerinden gönderilmeyi bekleyenler.
    int canliSayisi(const QStringList& adAlanlari, bool yalnizGiden) const;
    // Bu ad alanlarında giden'de olmayan ve sunucudan da hiç gelmemiş (seq = 0) canlı kayıt var mı.
    bool hicGonderilmemisVar(const QStringList& adAlanlari) const;

    std::optional<QString> durum(const QString& anahtar) const;
    void durumYaz(const QString& anahtar, const QString& deger);
    // Yalnız büyütür (metin karşılaştırması; ör. hlc.son): değer yoksa ya da saklanandan büyükse yazar, tek SQL ifadesiyle.
    void durumBuyut(const QString& anahtar, const QString& deger);
    void durumSil(const QString& anahtar);
    void durumOnekiSil(const QString& onek);              // birebir önek (LIKE jokerleri yok)
    // Birebir `eski` önekli durumların öneki `yeni` olur (aynı adda anahtar varsa taşınan geçer). Dönen: taşınan sayısı.
    int durumOnekiTasi(const QString& eski, const QString& yeni);
    // Anahtarı birebir önekle başlayan durumlar, anahtar sırasıyla (LIKE jokerleri yok).
    QList<std::pair<QString, QString>> durumlar(const QString& onek) const;

    // BEGIN IMMEDIATE / COMMIT; iş istisna fırlatırsa ROLLBACK ve false (istisna yutulur, günlüğe yalnız
    // türü/iletisi yazılır). İç içe çağrı SAVEPOINT kullanır: içteki hata yalnız kendi yazımlarını geri alır.
    // SQLite işlemi kendiliğinden geri alırsa (FULL/IOERR/NOMEM/BUSY) dış işlem bitene dek yeni iç işlem ve
    // sorgu DepoHatasi verir; dış işlem false döner (bütün yazımları gitmiştir).
    bool islem(const std::function<void()>& is);
    bool islemde() const { return islemDerinligi_ > 0; }   // islem() içinde (bu bağlantıda) çağrıldı mı

    // Bu bağlantının her yazımından önce, yazım kilidi alınmışken sorulur (dış işlemin başında; işlem dışı tek yazım da bir
    // işleme alınır): false → hiçbir şey yazılmaz, DepoHatasi (islem() false). Koşulu okuyan sorgu ile yazım arasına başka
    // bir bağlantı giremez. AnytypeServisi: kurulum hâlâ bilgisayardaki Okur hesabının mı (hesap_bagi).
    void yazimKosuluAyarla(std::function<bool()> kosul) { yazimKosulu_ = std::move(kosul); }

    // Hesap değişince (kayitlariSakla'dan sonra): kayit, giden ve "esitleme." / "blob." / "plan." / "taslak." durumları
    // silinir (alınmış okuma planları önceki hesaba mühürlüydü; kaydedilmemiş not taslaklarını
    // EsitlemeMotoru önce sahibinin kasasına kaldırır); cihaz.kurulum ve hlc.son kalır.
    void hesapVerisiniSil();

    // Başka hesaba geçilirken önceki hesabın (sahip) kayıtları ayrı tabloda durur (A2-48, A2-49): hiçbir okuma onları görmez,
    // gönderilmezler. kayitlariSakla: bütün kayıtlar, mezarlar dahil (`kitaplarim`ı yalnız sunucu yazar: EsitlemeMotoru::kitaplariSakla); hangisinin
    // sunucuda olduğu bilindiği satırda durur (Saklanan::bilinen). kanitsiz: sıralara güvenilmez, hepsi bilinmeyen (seq 0
    // yazılır). kararBekler: zaten bilinen olarak saklanan ve burada değişmemiş (aynı HLC) kayıt bilinen kalır (sahibi döndü
    // ama tam çekmesi bitmeden yine gidiyor). Zaten saklanan daha yeniyse o kalır. SQL hatasında DepoHatasi.
    struct Saklanan {
        Kayit kayit;
        std::optional<QString> giden;   // gönderilmeyi bekleyen yazımın HLC'si
        bool bilinen() const { return kayit.seq > 0 && !giden; }   // saklanırken sunucudaydı
    };
    void kayitlariSakla(const QString& sahip, bool kanitsiz, bool kararBekler = false);
    QList<Saklanan> saklananlar(const QString& sahip) const;   // (ns, key) sırasıyla
    bool saklananVar(const QString& sahip) const;
    // Depoya dönmemiş saklanan var mı: bilinmeyen satır ya da depoda kendisi (veya daha yenisi) bulunmayan bilinen satır.
    // Geri konup yalnız çekmenin kararını bekleyenler sayılmaz.
    bool donmemisSaklananVar(const QString& sahip) const;
    // yalnizBilinmeyen: karar bekleyen bilinen satırlar kalır.
    void saklananlariSil(const QString& sahip, bool yalnizBilinmeyen = false);

private:
    class Sorgu;
    bool komut(const QString& sql, QString* hata = nullptr);
    void tekYazim(const std::function<void()>& yazim);   // işlem dışı tek ifadeli yazım: yazım koşulu varsa işlemde
    bool islemCalistir(const std::function<void()>& is, bool firlat);   // firlat: istisnayı geri alıştan sonra yeniden fırlatır

    QString baglantiAdi_;
    QString dosya_;
    bool jsonIste_ = true;   // JsonDestegi::Yok → false
    bool json_ = false;      // ac()'ta algılanan JSON1 desteği
    QThread* acan_ = nullptr;
    int islemDerinligi_ = 0;
    std::function<bool()> yazimKosulu_;
    bool bozuk_ = false;   // açık işlem SQLite tarafından kendiliğinden geri alındı
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::Kayit)
