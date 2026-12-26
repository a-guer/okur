#pragma once

// Çift sayfa birleştirme (tasarım §7.6, Ruling R15, A2-2; önce Kitap). İki cihaz çevrimdışıyken aynı kitabın sayfasını
// oluşturursa eşitlemeden sonra aramada iki sayfa görünür. En eski sayfa (created_date; eşitlikte küçük kimlik) KALIR; öbürünün
// (FAZLA) kullanıcı içeriği kalana kopyalanır, geri okumayla doğrulanır, arşivden hemen önce fazla yeniden okunur ve
// değişmemişse fazla ARŞİVLENİR (`DELETE …/objects/{id}`, kalıcı silme yok). Okur başka hiçbir sayfayı silmez.
// Kelime sayfaları (Görev 5) aynı yürütücüyle birleşir: kayıt KayitKapisi ile okunur/yazılır (kelimeKapisi: Kelime kaydının
// Okur blokları atılır, notları kitap notu gibi taşınır); fazla arşivden hemen önce Lügat'tan çıkarılır.
//
// Ne taşınır (tasima, saf):
//  - Fazlanın Okur blokları (yer imleri, bölüm toggle'ları, kitap metni, okunmadı satırları) atılır: kalanda Okur yeniden yazar.
//  - Kalanda olmayan not: blokları (ve "Önceki sürüm" blokları) aynı sırayla sayfanın sonuna; kalanın kaydına yeni kimlikleriyle
//    girer (`kendi`, `zemin`, `surum` eşlenir; komşuluk bilgisi bilinmez sayılır). Bölümüne taşımayı sonraki `kitap_sayfasi`
//    yapar (A1 kuralı). Notlar kullanıcı bloklarından SONRA eklenir: A1 yazıcısı notun ardındaki kullanıcı bloklarını nota
//    bağlayıp onunla taşır; böylece notlar bölümlerine giderken serbest bloklar sonda kalır (A2-5).
//  - Kalanda aynı özetle duran notun satırları atılır. Farklıysa fazlanınki "Önceki sürüm · Çift sayfa · <tarih>" olarak kalan
//    notun altına eklenir (kalan notun `surum`u); kalan notun metniyle aynıysa eklenmez (P35). Her iki durumda fazla notun kendi
//    sürüm grupları (kullanıcının) da kalan notun altına taşınır; kalan notun altında aynısı varsa taşınmaz (I2).
//  - Kalanın kaydında olup blokları sayfadan silinmiş not (§7.3: Anytype'ta silindi) fazladan geri getirilmez.
//  - Kayıtsız (kullanıcı) bloklar sıra ve girintileriyle sona; önlerine bir kez soluk "Başka bir cihazın sayfasından taşındı ·
//    <gün>" etiketi.
//  - Kopyalandıktan sonra fazlada değişen blok (imzası `ta`dakinden farklı) yeniden taşınır: kullanıcı bloğu "(değişti)"
//    etiketiyle, not satırı "Önceki sürüm" olarak (I1). Eski kopyası kalanda kalır.
//  - Fazlanın kaydı bozuk / eksik / daha yeni bir Okur'un, ya da kopyalanamayan blok varsa hiçbir şey taşınmaz
//    (birlestirilemez, neden metniyle; A2-2a).
//
// Yarıda kalma (A2-2b): her parti TEK PATCH'tir: insert_blocks + kalanın kaydına `ta[fazla] += kopyalanan fazla blokları ve
// kopya anındaki imzaları` (set_properties). PATCH atomik olduğundan kopya ile imleç birlikte uygulanır ya da hiçbiri; sonraki
// koşu `ta`da aynı imzayla duran blokları bir daha kopyalamaz. Oluşan kimlikler (notların yeni blokları) kalanın kaydına bir sonraki partinin PATCH'inde (sonuncuda ayrı
// PATCH) yazılır; o arada yerel defterde (`anytype.sayfa.cift.<kitap>`) niyet + kimlik kalıbıyla tutulur. Yanıtı kaybolan
// partinin kimlikleri sonraki koşuda imzayla (tür + harf/rakam) bulunur; bulunamazsa o bloklar kullanıcınındır (silinmez).
// Arada koşan kitap sayfası yazımı defteri okur (defteriKat): kimliği bilinen not kayda katılır, yeniden yazılmaz (I3). Fazla
// birleştirme ortasında arşivlenirse defterdeki kimlikler imleç silinirken kayda girer (m3).
//
// Arşivden önce (A2-2c): fazla yeniden okunur; etag ya da last_modified_date kopyadan öncekinden farklıysa arşivlenmez
// (ertele): sonraki koşu `ta` sayesinde yalnız yeni ya da değişmiş içeriği kopyalar. Kayıtta `ta` varken kayıt sürümü 2'dir
// (A2-1): Aşama 1 Okur o sayfaya yazmaz.
//
// Ne zaman (A2-7, CiftBekcisi): ilk deneme algılamadan ve Anytype'a yazımın kesintisiz açılmasından en az 2 dk (ölü oturum
// süresi, §5.5) sonra, yalnız alan eşitlenmiş ve yüklenmemiş nesne yokken: iki cihaz aynı çifti aynı anda birleştirmesin
// (etag her cihazın kendi kopyasında denetlenir).

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/SayfaYazici.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimeZone>

#include <functional>
#include <optional>
#include <utility>

namespace kelam::anytype {

class AnytypeIstemcisi;

using NotKaydi = EslemeKaydi::Not;

struct CiftSecimi {
    QString kalan;
    QStringList fazlalar;   // eskiden yeniye
};

struct TasimaPartisi {
    QJsonObject capa;           // insert_blocks hedefi ({"position":"last"} | {"after": id})
    QJsonArray bloklar;         // insert_blocks yükü (relative_indent'li, kimliksiz)
    QStringList fazlaBloklari;  // kopyalanan fazla blokları (kalanın `ta`sına)
    QStringList fazlaImzalari;  // onların kopya anındaki imzaları (kopyaImzasi), fazlaBloklari ile aynı sırada
    QString not_;               // notun blokları ya da (surum) kalan notun altına sürüm; boş: kullanıcı blokları
    bool surum = false;
};

struct TasimaPlani {
    QList<TasimaPartisi> partiler;
    bool birlestirilemez = false;
    QString neden;
};

// Durum anahtarlarının taranışı (servisin ciftleriTara'sı; C10).
struct CiftTaramasi {
    QStringList isler;       // cift_birlestir iş anahtarları: "kitap:<bookId>", "kelime:<anahtar>"
    QStringList silinecek;   // boşalmış çift anahtarları ve artık işe yaramayan engelleri
    struct Uyari {
        QString tur, ad, neden;   // tur: "kitap" | "kelime" | "lugat"
        bool operator==(const Uyari&) const = default;
    };
    QList<Uyari> uyarilar;
};

class CiftBirlestirici {
public:
    static inline const QString NEDEN_BOZUK = QStringLiteral("sayfanın Okur kaydı okunamadı");
    static inline const QString NEDEN_YENI = QStringLiteral("Okur'un daha yeni bir sürümüyle yazılmış");
    static inline const QString NEDEN_KOPYA = QStringLiteral("kopyalanamayan içerik var");
    static inline const QString ETIKET = QStringLiteral("Başka bir cihazın sayfasından taşındı");
    static inline const QString SURUM_BASLIGI = QStringLiteral("Önceki sürüm");
    static inline const QString SURUM_CIHAZI = QStringLiteral("Çift sayfa");
    static inline const QString DEFTER_ADI = QStringLiteral("cift");   // SayfaYazici::yerelDefter: anytype.sayfa.cift.<kitap>
    static constexpr qint64 ERTELEME_MS = 60'000;
    // Birleştirilemeyen çift (engel) bu kadar sonra ya da Okur'un kayıt sürümü değişince yeniden denenir (m1).
    static constexpr qint64 ENGEL_YENIDEN_MS = 24LL * 3600 * 1000;

    // Fazla bloğunun kopya anındaki imzası (`ta`): yükte yazılan her alan; değişince blok yeniden taşınır (I1).
    static QString kopyaImzasi(const QJsonObject& blok);
    // Bir sürüm grubunun (başlık ve altındakiler, okunduğu gibi indent'li) imzası: kalan notun altında aynısı var mı (I2).
    static QString surumGrubuImzasi(const QJsonArray& grup);

    // Saf: created_date en eski kalır, eşitlikte küçük kimlik. Tarihsiz aday (LLONG_MAX) en sona.
    static CiftSecimi sec(QList<std::pair<qint64, QString>> adaylar);
    // Arama satırları (`id`, isteğe bağlı `properties.created_date`): satır tarih taşımıyorsa (v0.51.15) birden çok adayda her
    // biri nesneOku ile okunur. Bir aday okunamaz ya da tarihsizse nullopt ve *hata (yanlış sayfa fazla seçilmesin, iki cihaz
    // farklı kalan seçmesin; m4). Boş aramada boş seçim.
    static std::optional<CiftSecimi> secOkuyarak(AnytypeIstemcisi& istemci, const QString& alan, const QJsonArray& arama,
        QString* hata);

    // Saf: `fazlaBelge` fazlanın okunuşu (blocks: düz, indent'li; warnings). `kalan.notlar` yalnız blokları kalanda duran notlar
    // olmalı (çapa olarak kullanılırlar; ozet şimdiki metinleri); `kalan.surumImzalari`, `kalan.silinmis` yürütücüden. Partiler
    // BLOK_SINIRI içinde kalır. Kimlik eşlemesini yürütücü yapar.
    static TasimaPlani tasima(const TasimaGirdisi& kalan, const TasimaGirdisi& fazla, const QJsonObject& fazlaBelge,
        qint64 simdi, const QTimeZone& dilim);

    struct Sonuc {
        bool engel = false;      // bir fazla birleştirilemedi (engelFazlalar, engelNedeni)
        bool ertele = false;     // bir fazla kopyadan sonra değişti ya da kalanın kaydı okunamadı: ERTELEME_MS sonra yeniden
        bool guncelle = false;   // kalanın kaydı daha yeni bir Okur'un: hiçbir şey yazılmadı
        bool kalanOnarilmali = false;   // kalanın kaydı bozuk ya da eksik: önce kitap sayfası yazımı onarsın (ertele ile)
        QStringList engelFazlalar;
        QMap<QString, QString> engelNedenleri;   // fazla → neden (m2)
        QString engelNedeni;                     // nedenler, tekrarsız, ", " ile
        QStringList arsivlenen;
        QString kalan;
    };

    struct Fazla {
        QString kimlik;
        SayfaHedefi* hedef = nullptr;
    };
    // Sayfanın Okur kaydına kapı: yürütücü kaydı kitap kaydının biçimiyle (EslemeKaydi) görür. Kitap sayfasında parçalı kayıt
    // (EslemeKaydi::parcalardan / degisenParcalar); Kelime sayfasında tek `okur_esleme` (KelimeEslemesi::kitapKaydi: Okur blokları,
    // notlar, `ta`; yazarken yalnız notlar ve `ta` kelime kaydına geri konur).
    struct KayitKapisi {
        std::function<EslemeKaydi(const QJsonObject& govde)> oku;   // nesneGovdesi (properties, blocks)
        // `yeni` kaydın sayfadaki özelliklerden (`ozellikler`) farklı parçaları: set_properties'in `set`i (aynıysa boş).
        std::function<QJsonObject(const EslemeKaydi& yeni, const QJsonObject& ozellikler)> degisen;
        QString guncelleHatasi;   // kalanın kaydı daha yeni bir Okur'un
    };
    static KayitKapisi kitapKapisi();
    static KayitKapisi kelimeKapisi();
    // Yürütücü (motorsuz sınanır): kalan ve fazlalar SayfaHedefi; arşiv `arsivle` ile. Sonuçta false: hata (iş yeniden denenir)
    // ya da guncelle/ertele (*sonuc). Birleştirilemeyen fazla hata değildir (sonuc->engel).
    static bool birlestir(SayfaHedefi& kalan, const QList<Fazla>& fazlalar,
        const std::function<bool(const QString& fazla, QString* hata)>& arsivle, const SayfaYazici::YerelDefter& defter,
        const std::function<bool()>& yazimIzni, qint64 simdi, const QTimeZone& dilim, Sonuc* sonuc, QString* hata,
        const KayitKapisi& kapi = kitapKapisi());

    // Kitap için uçtan uca (servisin `cift_birlestir:kitap:<bookId>` işi): ara, seç, birleştir, durum anahtarları
    // (`anytype.cift.<bookId>`, `.engel`, `anytype.sayfa.<bookId>`). Tek sayfa kaldıysa cift ve engel silinir.
    static bool kitapBirlestir(AnytypeIstemcisi& istemci, const QString& alan, const QString& bookId,
        const SayfaYazici::Baglam& baglam, Sonuc* sonuc, QString* hata);

    // Kitabın aramasının süzgeci (okur_kitap_kimligi = "<bookId>", kaçışlı).
    static QString kitapSuzgeci(const QString& bookId);

    // Kelime için uçtan uca (servisin `cift_birlestir:kelime:<anahtar>` işi; Görev 5): ara (okur_kelime_anahtari), seç (en eski
    // kalır), birleştir (Kelime kaydının kapısıyla), durum anahtarları (`anytype.cift.kelime.<anahtar>`, `.engel`,
    // `anytype.kelime.<anahtar>` = kalan). Fazla arşivlenmeden hemen önce Lügat'tan çıkarılır (Baglam::lugat; K17): Lügat'ta tek
    // üye kalır. Tek sayfa kaldıysa çift ve engel silinir. Servis ardından `kelime_sayfasi:<anahtar>` ekler (bağlantılar kalana).
    static bool kelimeBirlestir(AnytypeIstemcisi& istemci, const QString& alan, const QString& anahtar,
        const KelimeYazici::Baglam& baglam, Sonuc* sonuc, QString* hata);

    // Kitap sayfası yazımı için (I3): yarım birleştirmenin defterindeki (DEFTER_ADI) not partileri kalanın kaydına katılır:
    // kimliği bilinenler ve imleci kayıtta olan niyetler (imzayla bulunursa). Kayıtta zaten duran not ezilmez. Defter değişmez.
    static void defteriKat(const QString& defterMetni, EslemeKaydi* kayit, const QJsonArray& sayfaBloklari);
    // Defterin bu fazlaların girdileri silinmiş hâli (imleci silinen ölü fazla).
    static QString defterdenSil(const QString& defterMetni, const QSet<QString>& fazlalar);

    // Saf (C10): `anytype.cift.<ad>` (değer: fazla kimliklerinin JSON dizisi), `anytype.cift.<ad>.engel`
    // ({"f":[…],"n":neden,"fn":{fazla:neden},"s":kayıt sürümü,"z":ms}) ve `anytype.lugat.engel` durumlarından işler, silinecek
    // anahtarlar ve uyarılar. `kelime.` önekli ad Kelime sayfasıdır. Değer boşsa (ya da boş dizi) anahtar ve engeli silinir;
    // engelin kümesi değerle aynıysa iş eklenmez (uyarı kalır), ama engel ENGEL_YENIDEN_MS'den eskiyse ya da başka bir kayıt
    // sürümünün (Okur güncellendi) ise yeniden denenir (m1).
    static CiftTaramasi tara(const QList<std::pair<QString, QString>>& durumlar, qint64 simdi);
    static inline const QString CIFT_ONEKI = QStringLiteral("anytype.cift.");
    static inline const QString ENGEL_SONEKI = QStringLiteral(".engel");
    static inline const QString LUGAT_ENGELI = QStringLiteral("anytype.lugat.engel");
};

// A2-7 (I5): birleştirmenin ne zaman başlayabileceği. Servis yazımın açık olup olmadığını gözler (yazabilir), iş çalışınca
// bekleme'yi sorar: 0 başla, değilse o kadar sonra yeniden sor (deneme sayılmaz).
class CiftBekcisi {
public:
    static constexpr qint64 BASLAMA_MS = 120'000;   // §5.5'in ölü oturum süresi
    // Anytype'a yazım açık mı (kaydeden kip, oturum bizde): kapanınca süre baştan sayılır.
    void yazabilir(bool acik, qint64 simdi);
    // `esitleme`: alanın `GET /v2/spaces/{id}/sync` yanıtı. İş ilk kez soruluyorsa algılanışı şimdidir.
    qint64 bekleme(const QString& is, qint64 simdi, const QJsonObject& esitleme);
    // İş bitti (birleşti ya da tek sayfa kaldı): algılanışı unutulur; aynı sayfada sonradan beliren çift yeniden bekler (m-a).
    void bitti(const QString& is);
    // Alan eşitlenmiş ve yüklenmemiş nesne yok (yalnız yerel alan da hazır sayılır).
    static bool alanHazir(const QJsonObject& esitleme);

private:
    qint64 yazabilirBasi_ = -1;
    QHash<QString, qint64> algilama_;
};

}  // namespace kelam::anytype
