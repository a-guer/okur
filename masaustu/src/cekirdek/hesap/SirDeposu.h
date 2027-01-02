#pragma once

// Sırlar (cihaz tokenı `cihaz-tokeni`, okuyucu özel anahtarı `okuyucu-anahtari`): önce işletim sisteminin anahtar
// zinciri (QtKeychain, servis "Kelam Okur"), kullanılamıyorsa `<veriDizini>/sirlar.json` (izin 0600). Değerler
// hiçbir günlüğe yazılmaz; günlükte yalnız sır adı ve hata türü görünür. Servis adı iç kimliktir: görünen ad "Okur"
// olunca değişmedi (değişirse önceden kaydedilmiş sırlar bulunmaz).
//
// Çağrılar eşzamanlıdır ve GUI iş parçacığında yapılmaz (veri iş parçacığı çağırır). Anahtar zinciri işleri süreç
// boyunca tek bir "kelam-sir" iş parçacığında (kendi olay döngüsüyle; libsecret/D-Bus geri çağrıları orada döner)
// çalışır; çağıran yalnız sonucu bekler (iç içe QEventLoop yok, Task 4 devri). QtKeychain'in iş sıralayıcısı
// (JobExecutor) ilk kullanıldığı iş parçacığına bağlıdır: bu yüzden iş parçacığı tektir ve sürecin sonuna dek yaşar.

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

// Sırların nerede durduğu (Bağlandı adımı ve Ayarlar söyler).
enum class SirTuru {
    AnahtarZinciri,   // işletim sisteminin anahtar zinciri
    Dosya,            // anahtar zinciri yok/çalışmıyor: <veriDizini>/sirlar.json, 0600
    Oturum,           // okur anahtar zincirine erişimi reddetti ya da yanıt gelmedi: yalnız bellekte (bu oturum)
};
// Son işlemin hata türü (anahtar zinciri seçimi için).
enum class SirHatasi { Yok, Reddedildi, ZamanAsimi, Diger };

class SirDeposu {
public:
    virtual ~SirDeposu() = default;
    virtual SirTuru tur() const = 0;
    virtual SirHatasi sonHata() const { return SirHatasi::Yok; }
    virtual bool yaz(const QString& ad, const QByteArray& deger) = 0;
    // Yoksa ya da okunamadıysa boş.
    virtual std::optional<QByteArray> oku(const QString& ad) = 0;
    // Silindi ya da zaten yoktu → true.
    virtual bool sil(const QString& ad) = 0;

    // Anahtar zincirine bakmayan depo (sirDeposuSec dosyaya ya da oturuma düştüyse o); öbürlerinde kendisi.
    virtual SirDeposu& duzDepo() { return *this; }
    // Reddedilen okumalar süreç boyunca yeniden sorulmaz (pencere yinelenmesin); okur "Yeniden dene" deyince unutulur.
    virtual void reddiUnut() {}
    // Bu süreçte daha önce yanıt verdi: yeniden yoklanmaz (araya giren bir izin penceresi yoklamayı bekletirdi).
    virtual bool calistigiBiliniyor() const { return false; }

    // Bozuk sır dosyası yedekleri (`<dosyaYolu>.bozuk-<ms>`, DosyaSirDeposu ve sirDeposuSec'in taşıması bırakır).
    // sirDeposuSec ve DosyaSirDeposu dosya yolunu kurar; anahtar zinciri seçilse de yol bilinir.
    void yedekYoluAyarla(const QString& dosyaYolu) { yedekYolu_ = dosyaYolu; }
    // Çıkış (HesapDeposu::cikis): yedekler silinir. İçlerinde eski bir token ya da özel anahtar okunabilir biçimde
    // durabilir; Çıkış'tan sonra bu bilgisayarda hiçbir sır kalmamalı. Yedek, okur bağlıyken bozuk dosyadaki sırların
    // sessizce kaybolmaması içindi; Çıkış o sırları zaten bırakır. Silinen sayı döner.
    int bozukYedekleriSil();

private:
    QString yedekYolu_;
};

enum class ZincirIslemi { Yaz, Oku, Sil };
struct ZincirYaniti {
    enum class Tur { Tamam, KayitYok, Reddedildi, ErisimYok, Diger };
    Tur tur = Tur::Diger;
    QByteArray veri;   // Oku
    QString ileti;     // günlük için (değer değil)
};

// QtKeychain. Her çağrı en çok zamanAsimiMs bekler; aşılırsa başarısız sayılır (sonHata ZamanAsimi). macOS'te güncellenen
// uygulama (yeni ad-hoc imza) eski kaydı okurken izin penceresi açılır, okurun yanıtı bu süreden uzun sürebilir: okuma
// arkada sürer, sonraki oku() ona katılır (beklemeden) ve yanıtı alır; kayıt başına tek pencere açılır, izinle okunan değer
// süreçte tutulur, ret reddiUnut'a dek hatırlanır (sonHata Reddedildi). Öyle bir iş sürerken yeni yazım başlatılmaz. Süresi
// aşılan yazımın arkasından yalnız yoklama kaydı silinir; gerçek sırrın eski değeri zincirde kalır.
class AnahtarZinciriDeposu : public SirDeposu {
public:
    static constexpr int VARSAYILAN_ZAMAN_ASIMI_MS = 15000;
    // İşi başlatır ve hemen döner; bitti herhangi bir iş parçacığından bir kez çağrılır.
    using ArkaUc = std::function<void(ZincirIslemi, const QString& servis, const QString& ad, const QByteArray& deger,
                                      std::function<void(ZincirYaniti)> bitti)>;
    // Yalnız sınama: QtKeychain yerine (boş: yine QtKeychain). Süreçteki zincir durumu sıfırlanır.
    static void sinamaArkaUcu(ArkaUc arkaUc);
    // Uygulama kapanıyor (main.cpp, aboutToQuit): süren ve yeni bütün beklemeler en çok ms sonra biter. Kapanışta ana iş
    // parçacığı veri iş parçacığını bekler; macOS'te QtKeychain'in yanıtı ana iş parçacığından geldiği için hiç gelmezdi.
    static void kapanis(int ms);
    explicit AnahtarZinciriDeposu(QString servis = QStringLiteral("Kelam Okur"),
                                  int zamanAsimiMs = VARSAYILAN_ZAMAN_ASIMI_MS);
    bool yaz(const QString& ad, const QByteArray& deger) override;
    std::optional<QByteArray> oku(const QString& ad) override;
    bool sil(const QString& ad) override;
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
    SirHatasi sonHata() const override { return sonHata_; }
    void reddiUnut() override;
    bool calistigiBiliniyor() const override;

private:
    QString servis_;
    int zamanAsimiMs_;
    SirHatasi sonHata_ = SirHatasi::Yok;
};

// Düz JSON dosyası {ad: base64}; her yazım QSaveFile ile, dosya izni tam ReadOwner|WriteOwner (0600; yazmadan önce
// verilir). Var olan dosyanın daha geniş izni yazımda düzeltilir. Dosya bozuksa (JSON nesnesi değil) okunan bir şey
// yoktur; ilk yazım onu silmez, `<yol>.bozuk-<ms>` (0600) olarak yedekler ve yeni dosyaya geçer. Geçerli dosyadaki
// diğer girdiler (tanınmayanlar dahil) her yazımda korunur. Yedekleri Çıkış siler (SirDeposu::bozukYedekleriSil).
class DosyaSirDeposu : public SirDeposu {
public:
    explicit DosyaSirDeposu(QString yol);
    bool yaz(const QString& ad, const QByteArray& deger) override;
    std::optional<QByteArray> oku(const QString& ad) override;
    bool sil(const QString& ad) override;
    SirTuru tur() const override { return SirTuru::Dosya; }
    // Taşıma: değer hâlâ buysa siler (arada yenisi yazılmış olabilir). Dosya boş kaldıysa kaldırır.
    bool silDegismediyse(const QString& ad, const QByteArray& deger);
    bool bossaKaldir();
    QStringList adlar();
    QString yol() const { return yol_; }

private:
    QString yol_;
};

// Yalnız bu oturum: yazımlar bellekte kalır (düz dosyaya gitmez); okuma önce bellekten, sonra (varsa) önceki bir
// açılışın 0600 dosyasından; silme ikisinden de siler. Okur anahtar zincirine erişimi açıkça reddettiğinde ya da
// anahtar zinciri yanıt vermediğinde kullanılır.
class OturumSirDeposu : public SirDeposu {
public:
    explicit OturumSirDeposu(QString dosyaYolu);
    bool yaz(const QString& ad, const QByteArray& deger) override;
    std::optional<QByteArray> oku(const QString& ad) override;
    bool sil(const QString& ad) override;
    SirTuru tur() const override { return SirTuru::Oturum; }

private:
    DosyaSirDeposu dosya_;
    QHash<QString, QByteArray> bellek_;
    QSet<QString> silinen_;
};

// Bazı sırlar yalnız anahtar zincirinde kalıcıdır (P46: Anytype'ın 12 kelimelik ifadesi diskte düz metin durmaz). İç depo
// anahtar zinciri değilse (Dosya ya da Oturum) bu adlar (ve "<ad>.<hesap etiketi>" hâlleri) diske hiç yazılmaz, yalnız bu nesnenin belleğinde (bu süreç) durur;
// sonraki açılışta yoktur. Önceki bir sürümün diske yazdığı değer ilk okumada belleğe alınır ve diskten silinir. Öbür adlar
// ve anahtar zincirindeki her şey iç depoya olduğu gibi geçer.
class BellekteTutanSirDeposu : public SirDeposu {
public:
    BellekteTutanSirDeposu(std::unique_ptr<SirDeposu> ic, QSet<QString> yalnizBellek);
    SirTuru tur() const override { return ic_->tur(); }
    SirHatasi sonHata() const override { return ic_->sonHata(); }
    void reddiUnut() override { ic_->reddiUnut(); }
    bool yaz(const QString& ad, const QByteArray& deger) override;
    std::optional<QByteArray> oku(const QString& ad) override;
    bool sil(const QString& ad) override;
    // Zincire yazılamayan yalnız-bellek adı (ör. izin penceresi açık) kaybolmaz: bellekte tutulur, oku() onu verir.
    // bekleyeniYaz yeniden dener; hepsi yazıldıysa true, değilse nedeni sonHata'da.
    bool bekleyenVar() const { return !bekleyen_.isEmpty(); }
    bool bekleyeniYaz();
    // Bu ad sonraki açılışa kalır mı (anahtar zinciri ya da yalnız-bellek listesinde değil).
    bool kalici(const QString& ad) const { return !bellekte(ad); }

private:
    bool bellekte(const QString& ad) const;
    // Eski sürümün diske yazdığı değer bir kez belleğe alınır, diskten silinir.
    void diskiTemizle(const QString& ad);

    std::unique_ptr<SirDeposu> ic_;
    QSet<QString> adlar_;
    QHash<QString, QByteArray> bellek_;
    QHash<QString, QByteArray> bekleyen_;
    QSet<QString> temiz_;   // diskteki eski değere bakıldı (ve silindi)
};

// Anahtar zinciri yoklanır (rastgele değerle yaz/oku/sil; yazılan yoklama her durumda silinir); başarılıysa o döner
// ve dosyada kalmış sırlar (önceki bir açılışta anahtar zinciri yokken yazılmış) anahtar zincirine taşınıp dosyadan
// silinir; dosya bozuksa silinmez, yazımdaki gibi `<yol>.bozuk-<ms>` (0600) olarak yedeklenir. Yoklama okurun reddi ya da zaman aşımıyla başarısızsa OturumSirDeposu (okurun açık reddine karşın düz
// dosyaya yazılmaz); başka bir nedenle (arka uç yok, koleksiyon yok…) ya da anahtarZinciri boşsa
// DosyaSirDeposu(dosyaYolu). Seçim günlüğe yazılır (değer yazılmaz). Dönen deponun yedek yolu dosyaYolu'dur.
// Dosyaya ya da oturuma düşülen açılışta da zincirdeki sırlar okunur; okunamazsa sonHata söyler (yoklamanınki dahil), sonra
// yeniden denenebilir. Zinciri hiç kullanmamış kurulumda arka uç hatası "sır yok" sayılır. sil() zincirden silemezse false;
// adı `<dosyaYolu>.zincir`e yazılır, o ad yok sayılır ve zincir seçilen ilk açılışta silinir.
// Aynı ad iki yerdeyse dosyadaki geçerlidir: dosyaya zincir seçilemeyen açılışta yazılır, seçilince taşınıp silinir; olağan
// akışta yenisi odur (0.3.0'ın yarım kalmış bir taşımasından kalan dosyada hangisinin yeni olduğu bilinemez).
// Her iş parçacığından çağrılabilir: süreçteki seçimler (yoklama + taşıma) sıraya girer, yoklama adı her seferinde
// başkadır. Beklerken biten yoklama ret ya da zaman aşımıyla bittiyse bekleyen de yoklamadan OturumSirDeposu alır.
std::unique_ptr<SirDeposu> sirDeposuSec(const QString& dosyaYolu, std::unique_ptr<SirDeposu> anahtarZinciri = nullptr);

} // namespace kelam
