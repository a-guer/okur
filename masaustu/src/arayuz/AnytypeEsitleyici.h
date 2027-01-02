#pragma once

// Okur kayıtları ile Anytype kitap sayfaları arasındaki kendiliğinden eşitleme ve ilk aktarım (Anytype Aşama 1 Task 7,
// tasarım §5.5, §7.7–§7.9). AnytypeServisi'nin parçasıdır, onun iş parçacığında yaşar: ne zaman hangi kuyruk işinin
// gerektiğine karar verir, işi servis yapar.
//
// Uzlaştırma: `not`, `yer_imi` ve `okunan_bolum` kayıtları, Anytype'a en son iş olarak verilmiş hâlleriyle (kitap başına
// `anytype.esitlenen.<bookId>`) karşılaştırılır; farkı olan kitaba `kitap_sayfasi`, yazısı değişen nota `not_yaz` eklenir.
// Kayıtların değiştiği haberi yalnız karşılaştırmayı tetikler (ERTELEME_MS sessizlik). Bu yüzden Anytype kapalıyken,
// kilitliyken, ifade onaylanmamışken, kaydetmeyen kipte ya da haber kaybolmuşken biriken değişiklik iş olarak
// saklanmaz; kapı açılınca aynı karşılaştırma açığı kapatır. İş kuyruğa kaydedildikten sonra görüntü ilerler (aynı işlemde).
//   - Silinen kaydın belgesi yoktur: kitabı görüntüden bilinir. Görüntüde olmayan mezar Anytype'a hiç gitmemiştir.
//   - Depodan bütünüyle kaybolmuş kayıt (Okur hesabı değişti) silinmiş sayılmaz: yalnız görüntüden düşer.
//   - `not_yaz`: silinen/boşalan notta {"metin": "", "kitap"}; bu cihazda değişen notta yalnız {"kitap"} (satır farkıyla,
//     beklemeden yazılır; Defter'in bekleyen biçimli işini ezmez). Başka cihazda değişen dolu metin bu işi almaz: biçimli
//     hâlini o cihaz Anytype'a yazıyor olabilir; NotEsitleyici::BEKLEME_MS dolunca kitap bir kez çekilir.
//
// Okuma (Aşama 3 Görev 6; Ek §6): görüntüde kitabın okuma özeti de vardır (`o`): günlüğe girecek günlerin katkıları (dakika,
// bölümler), ilerleme yüzdesi, favori, son okumanın günü. Yalnız bu değiştiyse kitaba en sık OKUMA_KISMA_MS'de bir sayfa işi:
//   - Aralık bellekte, kitabın son okuma taşıyan işinden sayılır (not, yer imi ve bölüm işi kısmayı beklemez, okumayı da
//     taşır). kitapKapandi kaldırır.
//   - Kısılan turda görüntünün `o`su ilerlemez, karşılaştırma kendini kısmanın biteceği ana kurar; uygulama kapanırsa fark
//     sonraki açılışta gider.
//   - Kuyrukta zaten bekleyen sayfa işi okumayı da yazacaktır: iş ne kopyalanır ne beklemesi sıfırlanır (devamEkle).
//   - Sayfası olmayan kitap yalnız okuması yüzünden ancak ilk aktarım bitip alan hazır olunca iş alır (K7).
//   - Okuması depodan bütünüyle kaybolan kitap (Okur hesabı değişti) kısılmadan görüntüden düşer, iş almaz.
//
// Çekme: CEKME_ARALIGI_MS'de bir tek aramayla yalnız değişim tarihi bu süreçte görülenden farklı sayfalar (`kitap_cek`);
// sürecin ilk turunda hepsi. Kapı aynı süreçte yeniden açılınca hemen bir tur koşar (yalnız değişenler). Geç eşitlenen düzenleme tarihi değiştirmeyebilir: her sayfa ayrıca en çok TAM_CEKME_MS'de bir okunur
// (turda en çok bir kitap).
//
// Kelime çekme (Aşama 2 Görev 7, K37): aynı turda tek hafif sorguyla (`kelimeSayfalari`) Kelime sayfalarına bakılır; yalnız
// değişim tarihi bu süreçte görülenden farklı ve Okur'da en az bir canlı `sozcuk_notu`'su olan kelimelerin sayfaları
// `kelime_cek` alır (sürecin ilk turunda hepsi). Nesne → anahtar eşlemesi yerel `anytype.kelime.<anahtar>` durumlarından
// (yalnız noktasız anahtarlar: `.yetim`, `.arsiv`, `saltokunur.<not>`, `~lugatsiz.` sayılmaz); bilinmeyen nesne atlanır.
//
// İlk aktarım (§7.7): `anytype.aktarim.durum` "bitti" değilse, `not` ya da `yer_imi` kaydı olan kitaplar anahtar sırasıyla
// teker teker kuyruğa girer; biten kitap `anytype.aktarim.son`. Yarıda kalan aktarım sıradaki kitaptan sürer. Başlamadan önce
// alanın ilk eşitlemesi beklenir (`alanHazir`; bu cihazda açılmamış hesap, P24): öbür cihazın sayfaları inmeden sayfa açılırsa
// her kitabın iki sayfası olur. ALAN_TAVAN_MS dolunca kullanıcıya söylenir, bekleme seyrekleşerek sürer.
//
// Kelime eşitlemesi (Aşama 2 Görev 8, C4): aynı uzlaştırmada sözlükten KelimeDizini kurulur; her anahtarın görüntüsü
// (`anytype.esitlenen-kelime.<anahtar>`: girdinin özeti, Kubbealtı önbelleği doluysa onunla birlikte özetlenmiş; ve bakışlarının
// kitapları) değiştiyse `kelime_sayfasi`, görüntü iş kuyruğa girdiği işlemde ilerler. Dizinden düşen anahtarın görüntüsü
// düşer (sayfaya dokunulmaz). Bakışların kitap kümesi değişen kelime için sayfası olan kitaplara `kitap_sayfasi` (🔤; Görev 6
// denetimi M1 a). Özet Herkul dizininin parmak izini taşır: dizin hazır değilken kelime işi ve görüntüsü yazılmaz,
// alanYoklamaMs sonra yeniden bakılır. Yalnız kitapların ilk aktarımı bittikten ve kelime aktarımı bittikten sonra.
//
// Kelime ilk aktarımı (K31, K20): kitapların aktarımı bitince, `anytype.aktarim.kelime.durum` yoksa başlar ("suruyor");
// anahtarlar KelimeDizini::anahtarlar() sırasıyla teker teker `kelime_sayfasi` {"aktarim":true} alır (görüntüsü aynı işlemde);
// biten anahtar `anytype.aktarim.kelime.son`, yarıda kalan aktarım sıradakinden sürer. Bu sırada olağan kelime uzlaştırması
// yoktur. Yayılımın kitapları kalıcı listede birikir (AnytypeServisi::kitapYayilimi); sonda her birine bir `kitap_sayfasi`,
// durum "bitti" (kitap sayfalarında kelime dizini tam sayılır). Ertelenen iş (Herkul dizini kuruluyor) sırayı ilerletmez;
// kitap aktarımında ertelenen iş (A2-31 R2) sıradakine geçirir.

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {
namespace anytype {
class KelimeDizini;
}

class Depo;
class Kulliyat;
struct AnytypeIsi;

class AnytypeEsitleyici {
public:
    static constexpr int ERTELEME_MS = 3000;
    static constexpr int CEKME_ARALIGI_MS = 60'000;
    static constexpr qint64 TAM_CEKME_MS = 10 * 60'000;
    // Yalnız okuması değişen kitaba en sık bu aralıkla sayfa işi (Aşama 3 Ek §6).
    static constexpr qint64 OKUMA_KISMA_MS = 5 * 60'000;
    static inline const QString AKTARIM_DURUM = QStringLiteral("anytype.aktarim.durum");
    static inline const QString AKTARIM_SON = QStringLiteral("anytype.aktarim.son");
    static inline const QString GORUNTU_ONEKI = QStringLiteral("anytype.esitlenen.");
    // Sayfaları yazılmış planın sürümü (anytype::PLAN_SURUMU): farklıysa sayfası olan her kitaba bir sayfa işi (8c düzeltme
    // turu 1, M5); yoksa yeni kurulumdur, yalnız yazılır.
    static inline const QString PLAN_SURUMU = QStringLiteral("anytype.plan_surumu");
    // `kitap_sayfasi` verisi: kitabın ilk yazımı; okunan bölümlere ekBolumler de katılır.
    static inline const QString ILK = QStringLiteral("ilk");

    struct SayfaBilgisi {
        QString nesne, kitap;
        qint64 degisme = 0;   // last_modified_date (ms)
    };
    struct Baglam {
        std::function<Depo*()> depo;
        std::function<bool()> acik;   // Anytype'a yazılabilir mi (hazır, girilmiş, ifade onaylı, kaydeden kip)
        std::function<void(const AnytypeIsi&)> isEkle;      // son veri geçer
        std::function<void(const AnytypeIsi&)> devamEkle;   // bekleyenin verisi kalır
        std::function<bool(const QString& tur, const QString& anahtar)> isVar;
        std::function<std::optional<QList<SayfaBilgisi>>(QString* hata)> sayfalar;   // tek hafif sorgu
        // Kelime sayfaları (nesne, değişme; `kitap` boş); tek hafif sorgu. Boşsa kelime çekme yok.
        std::function<std::optional<QList<SayfaBilgisi>>(QString* hata)> kelimeSayfalari;
        std::function<bool(const QString& kitap)> kitapVar;   // külliyatta var mı
        std::function<qint64()> saat;    // tekdüze (ms)
        std::function<qint64()> simdi;   // duvar saati (ms)
        std::function<void(int biten, int toplam)> aktarim;   // toplam 0: aktarım sürmüyor
        // Alanın ilk eşitlemesi: boşsa hazır. Motora hafif sorgu gidebilir.
        enum class Alan { Bekliyor, Dogrulaniyor, Hazir };   // Dogrulaniyor: eşitlendi görüldü, ardışık okumalar sürüyor
        std::function<Alan()> alanHazir;
        std::function<void(int durum)> bekleme;                // 0 yok, 1 alan bekleniyor, 2 tavan doldu
        // Herkul anlam dizininin parmak izi (kelime görüntüsünün özetine girer); nullopt: dizin hazır değil. Boşsa boş iz.
        std::function<std::optional<QByteArray>()> herkulParmakIzi;
        std::function<void(int biten, int toplam)> kelimeAktarim;   // kelime ilk aktarımı; toplam 0: sürmüyor
        // Okur sunucusunun ilk çekmesi bitti mi (sözlük indi); kelime aktarımı ondan önce başlamaz (M-1). Boşsa bitti.
        std::function<bool()> okurCekti;
        int alanYoklamaMs = 5000;
        int alanTavanMs = 5 * 60'000;
        int ertelemeMs = ERTELEME_MS;
        int cekmeAraligiMs = CEKME_ARALIGI_MS;
        qint64 okumaKismaMs = OKUMA_KISMA_MS;
    };
    explicit AnytypeEsitleyici(Baglam baglam);

    // Okur kayıtları değişti (yerel yazım ya da Okur sunucusundan).
    void kayitlarDegisti();
    // Yalnız okuma değişti (`okuma_kaydi`, ilerleme yüzdesi; yerel yazım ya da Okur sunucusundan): karşılaştırma en geç
    // ertelemeMs sonra; daha erkene kurulmuş karşılaştırma ertelenmez, kelime dizini yeniden kurulmaz.
    void okumaDegisti();
    // Okuyucu kitabı kapattı ya da pencere pasifleşti: kitabın okuma kısması kalkar, karşılaştırma ertelemeMs sonra.
    void kitapKapandi(const QString& kitap);
    // Defter açıldı: kitabın sayfası hemen çekilir. Kapı kapalıysa bir şey olmaz (açılınca hepsi çekilir).
    void kitapCek(const QString& kitap);
    // Lügat paneli bir kelimeyle açıldı (K12): kelimenin sayfasındaki notlar hemen çekilir. Kapı kapalıysa bir şey olmaz.
    void kelimeCek(const QString& katliAnahtar);
    // NotEsitleyici Anytype'taki metni kayda yazdı: kaydın `beklenen` hâli eşitlenmişse yeni hâli de eşitlenmiştir.
    void okuraYazildi(const QString& kitap, const QString& not_, const QString& beklenen, const QString& hlc, bool yazili);

    // Sıradaki işin vakti (saat()'e göre); kapı kapalıysa yok.
    std::optional<qint64> sonraki();
    bool vadesiGeldi();
    void calis();   // vadesi gelenler; motora hafif sorgu gidebilir
    // Servis bir işi bitirdi. tamam=false: kuyrukta kaldı (deneme sayısı) ya da bekletildi: uzun beklemeye alındı ya da
    // işleyici deneme saymadan erteledi (iş kuyrukta, kendiliğinden yeniden denenir). Bekletilen iş iki aktarımda da
    // sıradakine geçirir (8a düzeltme 1, m7: tek anlam); kitap sayfaları işi bekleyen kelimeyi bilinmiyor sayar (A2-41).
    void isBitti(const AnytypeIsi& is, bool tamam, bool bekletildi, int deneme);
    int dizinKurmaSayisi() const { return dizinKurma_; }   // sınamalar
    void sifirla();   // Anytype hesabından çıkıldı (durum anahtarları silindi)

    // Kitabın ilk yazımında okunmuş sayılan bölümler: yer imi bulunanlar ve son okunan konumun bölümü.
    static QSet<int> ekBolumler(const Depo& depo, const QString& kitap, int bolumSayisi);

private:
    struct NotHali {
        QString hlc;
        bool yazili = false;
        bool operator==(const NotHali&) const = default;
    };
    struct Goruntu {
        QMap<QString, NotHali> notlar;
        QMap<QString, QString> yerImleri;   // anahtar → HLC
        QSet<int> bolumler;
        QString okuma;   // okuma özeti; boş: yok (Aşama 3'ten önceki görüntüde de)
        bool isaretli() const { return !notlar.isEmpty() || !yerImleri.isEmpty(); }
        bool operator==(const Goruntu&) const = default;
        QString yaz() const;
        static Goruntu coz(const QString& json);
    };
    struct Kayitlar {
        QMap<QString, Goruntu> kitaplar;
        QSet<QString> silinenNotlar, silinenYerImleri;
    };

    bool kapiDenetle();
    Kayitlar oku(const Depo& depo) const;
    // Bekleyen karşılaştırmayı en geç `ms`ye kurar; daha erkene kurulmuşu ertelemez.
    void enGecUzlastir(qint64 ms) { uzlastirMs_ = std::min(uzlastirMs_.value_or(ms), ms); }
    void uzlastir(Depo& depo);
    void cekmeTuru();
    void kelimeCekmeTuru(const Depo& depo);
    void aktarimSurdur(Depo& depo, const Kayitlar& k);
    void aktarimYay(int biten, int toplam);
    void beklemeYay(int durum);
    // ---- kelimeler (Görev 8) ----
    void kelimeUzlastir(Depo& depo);
    void kelimeAktarimSurdur(Depo& depo, const anytype::KelimeDizini& dizin, const QByteArray& iz);
    const anytype::KelimeDizini& dizinAl(const Depo& depo);
    void herkulBekle();
    void kelimeAktarimiBitir(Depo& depo);
    void kelimeAktarimYay(int biten, int toplam);
    std::optional<QByteArray> herkulIzi() const;

    Baglam b_;
    bool acikti_ = false;
    std::optional<qint64> uzlastirMs_;      // bekleyen karşılaştırma
    QHash<QString, qint64> sonOkumaIsi_;    // kitap → okumayı taşıyan son sayfa işinin anı (saat(); kısma)
    qint64 cekmeMs_ = 0;
    QHash<QString, qint64> tarih_;          // nesne → son görülen değişim tarihi
    QHash<QString, qint64> sonCekme_;       // kitap → saat()
    QHash<QString, qint64> kelimeTarih_;    // Kelime sayfası → son görülen değişim tarihi
    struct BekleyenNot {
        QString kitap;
        qint64 ms = 0;   // saat()
    };
    QHash<QString, BekleyenNot> bekleyenler_;   // not → başka cihazın metni için beklenen sürenin dolduğu an
    QString aktarilan_;
    std::pair<int, int> yayinlanan_{0, 0};
    std::optional<qint64> beklemeBasi_;   // ilk aktarım alanın eşitlenmesini bekliyor (saat())
    int bekleme_ = 0;
    std::optional<qint64> kelimeMs_;      // bekleyen kelime karşılaştırması (Herkul dizini beklenirken, aktarım bitince)
    QString aktarilanKelime_;
    std::pair<int, int> kelimeYayinlanan_{0, 0};
    // Kurulan sözlük dizini (m1): kayıtlar değişince (kayitlarDegisti), kapı açılınca ve sıfırlanınca yeniden kurulur.
    std::shared_ptr<const anytype::KelimeDizini> dizin_;
    int dizinKurma_ = 0;
    qint64 herkulBekleme_ = 0;   // Herkul dizini beklenirken yoklama aralığı (ms; seyrekleşir)
};

}  // namespace kelam
