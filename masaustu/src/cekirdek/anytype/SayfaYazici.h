#pragma once

// Kitap sayfası yazıcı (tasarım §6.1, §7.4): KitapSayfasiPlani'nı Anytype sayfasına yazar. Yalnız Okur'un blokları
// (yer imleri, bölüm toggle'ları ve içindeki kitap metni, okunmadı satırları) yeniden yazılır; eşleme kaydında
// (EslemeKaydi) olmayan her blok kullanıcınındır: silinmez, değiştirilmez. Kitap metninin içine konan kullanıcı
// bloğu bölümün not alanının sonuna taşınır ("Anytype'ta eklendi" etiketiyle); bölüm bölünür/birleşirken notlar ve
// aralarındaki kullanıcı blokları bölümleriyle birlikte taşınır.
//
// hesapla() saftır: sayfanın şimdiki blokları + kayıt + plan → işlemler + yeni kayıt. Yeni bloklar motor kimliği
// alana dek "@yeni:<n>" yer tutucusuyla anılır (insert_blocks kimlik kabul etmez); yürütücü (sayfayiYaz) eklemeleri
// sırayla yapar, oluşan kimlikleri yerine koyar. Eklemeler doğrudan yerine yapılır (insert_blocks after/before/
// inside+position; heart core/api/v2 SKILL.md), sonra taşımalar, güncellemeler ve en sonda ayrı PATCH'lerde silmeler.
//
// Kitap metni bölüm anahtarına değil bloğa göre eşlenir: planın beklediği her blok, kayıttaki Okur bloklarından
// üretim özeti aynı olanla (sıra korunarak) eşleşir; eşleşmeyen aralıklarda aynı türden bloklar sırayla eşlenip
// update_block ile düzeltilir. Böylece okuma ilerleyince bölüm yeniden yazılmaz (yalnız kalan eklenir); bölünmede
// toggle'ı, bloklarının çoğu kendisine düşen bölüm tutar, öbür parçanın blokları move_block ile yeni toggle'a
// taşınır (plan bir toggle'a en çok ~400 blok koyar, ruling P12: bir bölünme en çok ~200 taşıma). Ara durumda metin
// hiç karışık sırada görünmez: taşıma sınırdan en uzak uçtan başlar, başlık en son güncellenir. Silme hiçbir zaman
// alt ağaç götürmez: aşağıdan yukarı, `recursive`siz; içinde kalacak bir blok olan Okur bloğu silinmez (kayıtta "e"
// altında bekler). Görmediğimiz bir kullanıcı çocuğu varsa motor silmeyi reddeder, o blok kalır, gerisi sürer.
//
// Sayfa düzeni: [🔖 Yer imleri başlığı, yer imi listesi (satır başına bir yer imi)] sonra plan bölümleri: Metin =
// toggle (metin = başlık) + çocukları (girinti 1) kitap metni, toggle'ın hemen altında (girinti 0) bölümün notları;
// Okunmadi = gri, ortalı tek paragraf. En sonda (Aşama 2, Görev 6) [🔤 başlığı, liste paragrafları (paragraf başına en çok
// KELIME_PARAGRAF_SINIRI bağlantı, " · " ile)]; liste boşsa hiçbiri. 🔤 bölümünün ardındaki kullanıcı blokları onun ardında
// kalır; listeye bir kelime eklenince yalnız değişen paragraf güncellenir.
//
// Kelime bağlantıları (Görev 6; C12, A2-3): kitap metnindeki `anlam`'lı sözcük, IcerikKaynagi::kelimeNesnesi bir Kelime
// sayfası verirse ona bağlanır. Yerelde nesne yoksa ve kelime dizini tam değilse (ilk kelime aktarımı bitmedi) kayıttaki
// (`kl.n`, başka cihazın koyduğu) bağlantı kalır; dizin tamken yerelde olmayan bağlantı kalkar. Değişen kitap metni
// bloğu mevcut eşleme yoluyla (üretim özeti) update_block alır. 🔤 öğesi de aynı kuralla (Ruling A2-25): yerel nesne; yoksa
// ve dizin tam değilse `kl.n`[girdi anahtarı]; ikisi de yoksa öğe atlanır. Yazılan her bağlantı (kitap metninde katlı
// yazılış, 🔤'de girdi anahtarı → nesne) yeni kayda (`kl.n`) girer. Sözlük okunamadıysa (kelimeVerisiYok) 🔤'ye dokunulmaz:
// kayıttaki blokları güncellenmeden, silinmeden kalır; `kl.n` aynen taşınır.
//
// 📖 Okuma günlüğü ve kitap özellikleri (Aşama 3 Görev 5; Ek §4, §6). IcerikKaynagi::okuma verilmişse hesapla onu son
// tabanla (kayıt) bir kez çağırır: dönen özellikler `ozellikler`e katılır, ay blokları 📖'yı kurar, birleşik katkılar ve
// bitirmeler yeni kayda girer. Verilmemişse (Aşama 1/2 yolu) günlüğe dokunulmaz; kayıttaki `g`, `a`, `bt` aynen taşınır.
//   Düzen: [📖 başlığı (heading_3), ay başına bir paragraf (gün başına bir satır, `\n` ile; satırlar kacis'tan geçer)], ayları
//   tarih sırasıyla. Hiç ay yoksa başlık da yoktur.
//   Yer: günlük sayfada hiç yokken son plan bölümünün not alanının ardına, 🔤 başlığının önüne (üst düzey sıranın bir
//   parçası olarak) eklenir. Sayfada varken Okur onu TAŞIMAZ (kullanıcı 📖'yı başka yere almış olabilir): eksik başlık ilk
//   var olan ay bloğunun önüne, eksik ay kendinden önceki ayın (yoksa başlığın) hemen ardına eklenir. Üst düzeydeki günlük
//   blokları ve ardlarındaki kullanıcı blokları üst düzey sıraya "serbest" girer: sırası tutanlar çapa olur (yeni plan
//   bölümü 📖'nın önüne, yeni 🔤 ardına düşer), tutmayanlar sıradan çıkar; hiçbiri taşınmaz.
//   Sahiplik: kayıttaki başlık ve ay blokları Okur'undur. Üretim özeti değişen (yeni gün, süre) ya da Anytype'ta elle
//   değiştirilen (R14) blok update_block ile aslına döner; kayıtta olup sayfada olmayan yeniden eklenir. Günlük bloğunun
//   altına konan kullanıcı bloğuna dokunulmaz. Artık istenmeyen (satırı kalmayan ay, aysız başlık) blok silinir; altında blok
//   varsa kalır. Bir Okur bloğunun (bölüm toggle'ı) içine alınmış günlük bloğu yeniden kullanılmaz: silinir, yerine yenisi
//   eklenir (toggle'ın silinmesini tıkamasın).
//   Okunamayan ay (EslemeKaydi::gunlukEksik, A3-8/K2): o ayın bloğu eklenmez, güncellenmez, silinmez; kayıt girdisi aynen
//   kalır. Öbür aylar, bütün özellikler ve Durum yazılır. Ay anahtarı geçerli `yyyy-MM` olmayan ay (bozuk bitirme anı) hiç
//   yazılmaz.
//   Eksik parça (C7): kayıt eksik parçalıyken (EslemeKaydi::eksikParca) günlüğe dokunulmaz, kayıttaki `g`/`a`/`bt` aynen
//   taşınır; `okur_bitirme`, `okur_okuma_sayisi` ve `okur_durum` o yazımda yazılmaz. Öbür özellikler yazılır.
// Özellikler (§7.4): Anytype'taki değer Okur'un son yazdığından farklıysa (ozellik_degeri::ayniDeger: motorun okuma biçimine
// dayanıklı) özellik `el` listesine girer, bir daha yazılmaz.

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KelimeDurumlari.h"
#include "cekirdek/anytype/KitapOzellikleri.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QTimeZone>

#include <climits>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {
class Depo;
class Kulliyat;
struct KitapBolumu;   // HerkulAnlamlari.h
}  // namespace kelam

namespace kelam::anytype {

class AnytypeIstemcisi;

struct NotIcerigi {
    QJsonArray bloklar;   // belge biçimi (type, text, indent)
    QString hlc;          // `not` kaydının HLC'si
};

// 🔤 listesinin bir öğesi (Ruling A2-25): girdinin anahtarı (KelimeGirdisi::anahtar, katlı), görünen adı ve yereldeki Kelime
// sayfası (boş: yerelde yok; dizin tam değilse kayıttaki `kl.n`[anahtar] kullanılır).
struct BakilanKelime {
    QString anahtar, gorunen, nesne;
    bool operator==(const BakilanKelime&) const = default;
};

// Kitabın okuma verisinden hesaplananlar (Aşama 3 Görev 5; SayfaYazici::kitapOkumasi): özellik değerleri, 📖 ay blokları ve
// yeni kayda yazılacak birleşik katkılar ile bitirmeler.
struct KitapOkumasi {
    QJsonObject ozellikler;
    QList<GunlukAyi> aylar;
    GunlukKatkilari katkilar;
    QList<Bitirme> bitirmeler;
};

// Yazıcının okuduğu içerik (saf hesap için dışarıdan verilir).
struct IcerikKaynagi {
    std::function<const kelam::Bolum*(int sira)> bolum;                           // nullptr → yok
    std::function<std::optional<NotIcerigi>(const QString& anahtar)> notIcerigi;  // nullopt → not yok
    QJsonObject ozellikler;   // yazılmak istenen özellik değerleri (Aşama 1: okur_yazar)
    qint64 simdi = 0;         // yeni notların `zaman`ı (ms)
    // Kalmış çift birleştirme imleci (EslemeKaydi::tasinan): fazla sayfa hâlâ duruyor mu (çöpte ya da yoksa false). Boşsa
    // imleçlere dokunulmaz. Yalnız aramada tek sayfa varken verilir.
    std::function<bool(const QString& fazla)> fazlaYasiyor;
    // Kelime bağlantıları (Görev 6): katlı yazılış → Kelime sayfası (boş: yerelde yok). Boşsa yalnız kayıttaki bağlantılar
    // (kelimeDizinTam değilse).
    std::function<QString(const QString& yazilisKatli)> kelimeNesnesi;
    QList<BakilanKelime> bakilanKelimeler;   // 🔤 listesi, sırayla
    bool kelimeDizinTam = false;   // ilk kelime aktarımı bitti: yerelde olmayan bağlantı kaldırılabilir (A2-3)
    bool kelimeVerisiYok = false;  // sözlük okunamadı: 🔤'ye dokunulmaz, dizin tam sayılmaz (A2-25)
    // A2-31 R2 (Görev 8): verilmişse, kayıt eksik parçalıyken (EslemeKaydi::eksikParca) dizin tam değilse hiçbir şey yazılmaz;
    // çağrılır, sayfayiYaz false döner (çağıran işi erteler). Verilmemişse (Aşama 1 yolu, sınamalar) eskisi gibi yazılır.
    std::function<void()> eksikKayitta;
    // A2-41 (8a düzeltme 1): sayfası bilinmeyen kelime (yazılış ya da girdi anahtarı): dizin tamken de kayıttaki bağlantısı
    // ve 🔤 öğesi kalır. Boşsa bilinmeyen yok.
    std::function<bool(const QString& yazilisVeyaAnahtar)> kelimeBilinmiyor;
    // Aşama 3 (Görev 5): okuma günlüğü ve kitap özellikleri, sayfanın kaydına (son taban) göre. hesapla bir kez çağırır. Boşsa
    // günlük ve yeni özellikler yok: kayıttaki günlük ve bitirmeler aynen taşınır (Aşama 1/2 yolu, sınamalar).
    std::function<KitapOkumasi(const EslemeKaydi& kayit)> okuma;
};

struct SayfaYazimi {
    QList<QJsonObject> islemler;
    EslemeKaydi yeniKayit;
    bool eksik = false;          // bütçe doldu: kitap metninin bir kısmı sonraki yazıma kaldı
    QStringList etiketler;       // eklenen "Anytype'ta eklendi" etiketlerinin yer tutucuları (kayda girmez)
    QStringList silinenNotlar;   // kayıttaki, blokları sayfada (kimlikle) hiç kalmamış notlar (Task 6 işler)
};

// Bir Anytype sayfasına yazım kapısı (gerçekte AnytypeIstemcisi + nesne kimliği; sınamada sahte sayfa).
class SayfaHedefi {
public:
    virtual ~SayfaHedefi() = default;
    // `capa` insert_blocks hedefi ({"after"|"before": id} | {"inside": id, "position": "first"|"last"} |
    // {"position": "first"|"last"}); blokların `indent`'i yok sayılır, `relative_indent` geçerli. Kimlikler sırayla.
    virtual bool bloklariEkle(const QJsonObject& capa, const QJsonArray& bloklar, QStringList* kimlikler, QString* hata) = 0;
    // En çok 512 işlem.
    virtual bool yamala(const QJsonArray& islemler, QString* hata) = 0;
    // yamala, If-Match ile (etag boşsa koşulsuz); dönen: yanıt ("etag", "created_blocks"). Uygulanmazsa nullopt.
    virtual std::optional<QJsonObject> yamalaKosullu(const QJsonArray& islemler, const QString& etag, QString* hata) = 0;
    // Nesnenin okunuşu: "etag", "blocks" (düz, `indent`li) ve "properties" ({anahtar: değer}).
    virtual std::optional<QJsonObject> oku(QString* hata) = 0;
};

class SayfaYazici {
public:
    static constexpr int BLOK_SINIRI = 256;    // insert_blocks başına
    static constexpr int ISLEM_SINIRI = 512;   // PATCH başına
    // Bir kuyruk işinin bütçesi (birim). Eklenen blok başına 1; ağır işlem (taşıma, güncelleme, silme, bir ekleme
    // işlemi) başına `ceil(bütçe × belge bloğu / IS_RENDER_BUTCESI)` — motor her ağır işlemde bütün belgeyi yeniden
    // işler. Bütçenin tamamı ağır işleme gitse bir işin motor işi en çok IS_RENDER_BUTCESI blok-işleme olur.
    // İşin ilk harcaması bütçeyi aşabilir (çok uzun not): yoksa o iş hiçbir zaman yapılamazdı.
    // Değer AnytypeServisi.h'de de yazılı (başlık içermesin diye; cpp denetler).
    static constexpr int VARSAYILAN_BLOK_BUTCESI = 1500;
    static constexpr int EKLEME_SINIRI = 1024;   // bir bloklariEkle çağrısı = tek PATCH (yarıda kalmaz)
    // Motor (heart v2 edit.go) sınırı: PATCH başına yeniden işleyen işlem × (belge + yük blokları) ≤ 2^20. Ölçüm
    // (Sözler, 8,7 bin blok, yüklü ARM sanal makine): işlem başına ~180 ms; sınırdaki PATCH (~120 işlem) ~20 sn.
    static constexpr int PATCH_RENDER_SINIRI = 1 << 20;
    // Bir kuyruk işinin ağır işlemlerine ayrılan motor işi (blok-işleme): 2^18 ≈ 30 işlem × 8,7 bin blok ≈ 5 sn.
    static constexpr double IS_RENDER_BUTCESI = double(1 << 18);
    static inline const QString YENI_ONEKI = QStringLiteral("@yeni:");
    static inline const QString OZELLIK_ESLEME = QStringLiteral("okur_esleme");
    static inline const QString OZELLIK_KITAP = QStringLiteral("okur_kitap_kimligi");
    static inline const QString OZELLIK_YAZAR = QStringLiteral("okur_yazar");
    static inline const QString YER_IMLERI_BASLIGI = QStringLiteral("🔖 Yer imleri");
    static inline const QString KELIME_BASLIGI = QStringLiteral("🔤 Bu kitapta baktığın kelimeler");   // P36
    static constexpr int KELIME_PARAGRAF_SINIRI = 50;   // 🔤 paragrafı başına bağlantı
    static inline const QString KELIME_AYRACI = QStringLiteral(" · ");
    static inline const QString GUNLUK_BASLIGI = QStringLiteral("📖 Okuma günlüğü");   // Aşama 3 Ek §4.1
    // C7: kayıt eksik parçalıyken yazılmayan özellikler (bitirmeler kayda da yazılmaz).
    static inline const QStringList EKSIK_KAYITTA_YAZILMAYANLAR{QStringLiteral("okur_bitirme"),
        QStringLiteral("okur_okuma_sayisi"), QStringLiteral("okur_durum")};
    static inline const QString OZELLIK_DURUM = QStringLiteral("okur_durum");
    static inline const QString OZELLIK_KELIME_SAYISI = QStringLiteral("okur_kelime_sayisi");
    // Kitabın sayfa kimliğinin durum anahtarı (`anytype.sayfa.<kitap>`).
    static QString sayfaDurumAnahtari(const QString& kitap) { return QStringLiteral("anytype.sayfa.") + kitap; }
    static inline const QString EKLENDI_ETIKETI = QStringLiteral("<font color=\"grey\">Anytype'ta eklendi</font>");

    // Plan için gerekenler (servis Depo + Külliyat'tan kurar; sınama elle).
    struct KitapVerisi {
        kelam::KitapBilgisi kitap;
        QList<kelam::Bolum> bolumler;
        QSet<int> okunan;
        QList<kelam::Isaret> isaretler;
        QList<kelam::YerImi> yerImleri;
        QHash<QString, QString> notHlc;   // not anahtarı → kaydın HLC'si
        QHash<QString, QJsonArray> notBloklari;   // biçimli içeriği bilinen not (Defter'den); yoksa not.note düz yazılır
        // Kelime bağlantıları ve 🔤 listesi (Görev 6, K5): yaz() IcerikKaynagi'nın aynı adlı alanlarına kopyalar.
        std::function<QString(const QString& yazilisKatli)> kelimeNesnesi;
        QList<BakilanKelime> bakilanKelimeler;
        bool kelimeDizinTam = false;
        bool kelimeVerisiYok = false;
        std::function<bool(const QString& yazilisVeyaAnahtar)> kelimeBilinmiyor;   // A2-41; boşsa bilinmeyen yok
        // Okuma günlüğü ve özellikler (Aşama 3 Görev 5): kitapVerisi Depo'dan doldurur; yaz() bunlardan IcerikKaynagi::okuma'yı
        // kurar (kitapOkumasi).
        GunlukKatkilari yerelKatkilar;            // bu cihazın bildiği `okuma_kaydi` katkıları (yerelKatkilar)
        QList<OkunanBolumKaydi> okunanKayitlari;  // `okunan_bolum` kayıtları (bölüm, ilk, son)
        kelam::KitapDurumu durum;                 // `kitap` belgesi: ilerleme, son okuma, favori
        int kelimeSayisi = 0;                     // KelimeDizini::kitaptakiler sayısı (kelimeVerisiniDoldur); dizin yoksa 0
        bool durumYazilir = false;                // okuma şeması hazır (okur_durum ve seçenekleri alanda; servis doldurur, C8/K5)
    };
    // Kitabın okuma verisi, sayfanın kaydına göre (saf): katkilariBirlestir(yerel, kayıttaki) → kitapOzellikleri (bitirmeler
    // ve önceki değerler kayıttan; kelime sayısı kelimeVerisiYok iken bilinmiyor) → gunlukAylari(…, `dilim`). durumYazilir
    // değilse `okur_durum` dönmez. yaz() dilim olarak makinenin dilimini verir (C9; bitirme günü çoğunlukla katkıdan, A3-15).
    static KitapOkumasi kitapOkumasi(const KitapVerisi& veri, const EslemeKaydi& kayit, const QTimeZone& dilim);

    static inline const QString DUZEN_DEFTERI = QStringLiteral("duzen");
    // A2-37: kapı kapalıyken uygulanıp sayfaya yazılamamış kayıt {"t": sayfanın o anki kaydı, "k": bu cihazın uyguladığı hâl,
    // "s": silme gözlemi} (NotEsitleyici ve KelimeYazici'nın not eşitlemesi yazar). Sayfanın kaydı hâlâ t ise kayıt yazan her
    // iş (kitap/kelime sayfası da) k'yi taban alır (genel denetim I-2): yerel taban düşmez.
    static inline const QString KAYIT_BEKLER_DEFTERI = QStringLiteral("kayitbekler");
    // Bu cihazın kalıcı defteri (Depo durum tablosu, kitap başına). Anytype'a değil yerele yazılır, yazım kapısı
    // kapalıyken de yazılabilir. Adlar: "yetim" (eklenmiş ama henüz kayda girmemiş blokların kimlikleri ve süren
    // eklemenin niyeti: yarıda kalan yazım kopya bırakmasın), "bozuk" (üzerine yazılmadan önce bozuk kaydın aslı),
    // "duzen" (sayfanın düzeni değişti, kayıt henüz yazılmadı: notların kayıtlı komşuları tutmayabilir).
    struct YerelDefter {
        std::function<QString(const QString& ad)> oku;
        std::function<void(const QString& ad, const QString& deger)> yaz;
    };

    struct Baglam {
        std::function<std::optional<KitapVerisi>(const QString& kitap, QString* hata)> veri;
        std::function<std::optional<QString>(const QString& anahtar)> durumOku;
        std::function<void(const QString& anahtar, const QString& deger)> durumYaz;
        std::function<bool()> yazimIzni;   // false → Anytype'a hiçbir şey yazılmaz (kaydetmeyen kip, belirsiz durum)
        std::function<qint64()> saat;      // ms; boşsa şimdi
        QString kitapTuru = QStringLiteral("okur_kitap");
        int blokButcesi = VARSAYILAN_BLOK_BUTCESI;   // yazım (kuyruk işi) başına kitap metni işlem birimi
        // A2-31 R2: IcerikKaynagi::eksikKayitta'ya geçer (kayıt eksik, kelime dizini tam değil: çağıran işi erteler).
        std::function<void()> eksikKayitta;
    };

    explicit SayfaYazici(Baglam baglam);

    // Saf: işlemler (insert_blocks, move_block, update_block, set_properties, delete_block) ve yeni kayıt.
    // mevcutBloklar sayfanın düz blok listesi (id, type, text, indent); mevcutOzellikler sayfanın özellik değerleri.
    // Yeni kayıtta güncellenen/eklenen blokların metinOzet'i ve yeni notların ozet'i boştur (yürütücü geri okur).
    //
    // Parçalı yazım (kuyruk işi kısa kalsın, tasarım §5.5 kapanış süresi): bir yazımda en çok `blokButcesi` birim
    // harcanır (VARSAYILAN_BLOK_BUTCESI). Üst düzey sıra ve kitap metni plan sırasıyla tek bütçeden: biri sığmazsa
    // sonrakilerin hiçbiri yapılmaz, yetişmeyen bloklar yerinde bekler (kayıtta). Başlık güncellemesi bölümü
    // tamamlanınca, silme kalan bütçeyle. Böylece her yazımın sonu tutarlı bir sayfadır ve kesilen yazım bir
    // sonrakinde kaldığı yerden sürer.
    static SayfaYazimi hesapla(const KitapSayfasiPlani& plan, const EslemeKaydi& kayit, const QJsonArray& mevcutBloklar,
        const IcerikKaynagi& icerik, const QJsonObject& mevcutOzellikler = {}, int blokButcesi = INT_MAX);

    // insert_blocks DIŞINDAKİ işlemleri en çok `enCok` (≤ ISLEM_SINIRI) işlemlik PATCH'lere böler (sıra korunur).
    static QList<QJsonArray> paketle(const QList<QJsonObject>& islemler, int enCok = ISLEM_SINIRI);
    // `belgeBloklari` bloklu sayfada bir PATCH'e sığan işlem sayısı (motorun yeniden işleme sınırına göre).
    static int paketBoyu(int belgeBloklari);

    // Bir plan bölümünün kitap metni blokları (girinti 1): aralık bölüm ortasında başlıyor/bitiyorsa yalnız o
    // aralığın blokları; sınır blok ortasına düşerse blok sınırda bölünür.
    static QJsonArray bolumMetni(const PlanBolumu& bolum, const KitapSayfasiPlani& plan, const IcerikKaynagi& icerik);

    // Sayfayı okur, hesaplar, yazar, geri okur ve kaydı yazar. İşlem yoksa hiçbir şey yazmaz.
    // *devamVar: bütçe doldu, aynı sayfa için bir yazım daha gerekir.
    // Kayıt daha yeni bir Okur sürümündense (EslemeKaydi::yeniSurum) hiçbir şey yazmaz, false döner (*yeniSurum).
    // Kayıt iş başına en çok bir kez ve yalnız değişen parçalarıyla yazılır (EslemeKaydi::parcalar).
    // Yarıda kalma: her ekleme tek PATCH'tir; öncesinde niyeti, sonrasında oluşan kimlikler defterin "yetim"ine yazılır.
    // Sonraki yazım kimliği bilinen blokları (yerlerindeyse) Okur'un sayar: yeniden kullanır ya da siler. Niyetle
    // (öncülün hemen ardında tür+metin imzası) bulunan bloklar yalnız beklenen blokla birebir tutarsa kullanılır;
    // asla silinmez, güncellenmez. İsteğin uygulanmadığı kesinse (meşgul, 4xx) niyet hemen silinir.
    // Motor özellikleri kesin reddederse (kullanıcı Durum'un seçeneğini silmiş) kayıt özelliksiz yazılır, false döner: bloklar
    // kayıtlıdır, özellikler sonraki denemede yeniden gönderilir.
    // Bölümüyle birlikte sayfadan kaybolmuş not (boşaltılmış sayfa, silinmiş bölüm) yeniden yazılır: bölüm geri gelirken
    // notun "Anytype'ta silinmiş" sayılıp Okur'dan da silinmesi önlenir.
    static bool sayfayiYaz(SayfaHedefi& hedef, const KitapSayfasiPlani& plan, const IcerikKaynagi& icerik,
        const std::function<bool()>& yazimIzni, QString* hata, int blokButcesi = INT_MAX, bool* devamVar = nullptr,
        const YerelDefter* defter = nullptr, bool* yeniSurum = nullptr);
    // Plan sayfanın kaydı okunduktan sonra kurulur (D11): kurucu, okunan bölümleri okunmusBolumler(yerel, kayit) ile
    // tamamlar. Başka bir cihaz yazmış, okunan bölüm kaydı bu cihaza henüz gelmemiş olabilir; o bölümler okunmuş
    // sayılmazsa metinleri sayfadan silinirdi.
    using PlanKurucu = std::function<KitapSayfasiPlani(const EslemeKaydi& kayit)>;
    static bool sayfayiYaz(SayfaHedefi& hedef, const PlanKurucu& planKur, const IcerikKaynagi& icerik,
        const std::function<bool()>& yazimIzni, QString* hata, int blokButcesi = INT_MAX, bool* devamVar = nullptr,
        const YerelDefter* defter = nullptr, bool* yeniSurum = nullptr);
    // Kayda göre kitap metni sayfada olan bölümler (bölüm sırası); okunmadı satırları ve aralığın 0 ofsetli son bölümü
    // (orada metin yok) sayılmaz.
    static QSet<int> yazilmisBolumler(const EslemeKaydi& kayit);
    // D11: bu cihazın okuduğu bölümler + kayıtta metni olan bölümler (yazilmisBolumler).
    static QSet<int> okunmusBolumler(const QSet<int>& yerel, const EslemeKaydi& kayit);

    // Sayfayı `okur_kitap_kimligi = "<kitap>"` aramasıyla bulur ya da oluşturur ve yazar. Birden çok sayfa
    // varsa en eski kullanılır (CiftBirlestirici::secOkuyarak), diğerlerinin kimlikleri `anytype.cift.<kitap>` durum
    // anahtarına yazılır (birleştirmeyi servis yapar); tek sayfada dolu anahtar boşaltılır. Önbellekteki
    // (`anytype.sayfa.<kitap>`) sayfa çöpe atılmışsa kullanılmaz. Defter: `anytype.sayfa.<ad>.<kitap>`. Tek sayfada kayıtta
    // kalmış birleştirme imleci (`ta`) varsa fazlası okunur; çöpte ya da yoksa imleç silinir.
    bool yaz(AnytypeIstemcisi& istemci, const QString& alan, const QString& kitap, QString* hata);

    // Kitabın var olan sayfası (oluşturmaz): önbellekteki, yoksa aramadaki en eski. Yoksa boş; motor hatasında boş ve
    // *hata dolu. Çöpte olup olmadığına bakmaz.
    QString sayfaBul(AnytypeIstemcisi& istemci, const QString& alan, const QString& kitap, QString* hata);
    // Kitabın yerel defteri, durum tablosunda (bu nesne sonuçtan uzun yaşamalı).
    YerelDefter yerelDefter(const QString& kitap) const;
    // Gerçek sayfa (istemci sonuçtan uzun yaşamalı).
    static std::unique_ptr<SayfaHedefi> hedefYap(AnytypeIstemcisi& istemci, const QString& alan, const QString& nesne);

    // Depo (`not`, `yer_imi`, `okunan_bolum`, `okuma_kaydi`, `kitap`) + Külliyat'tan kitabın verisi. Kitap yoksa ya da külliyat
    // okunamazsa nullopt (*hata dolar). kelimeSayisi ve durumYazilir burada dolmaz (kelimeVerisiniDoldur, servis).
    static std::optional<KitapVerisi> kitapVerisi(const kelam::Depo& depo, const kelam::Kulliyat& kulliyat,
        const QString& kitap, QString* hata);

    // Yayılım (K19): bir Kelime sayfasının bağlantısı değişince yeniden yazılacak kitap sayfaları. Sayfası olan
    // (`anytype.sayfa.<kitap>` dolu) ve yazılışlardan birinin geçtiği bölümlerden biri okunan ∪ sayfadaki
    // (okunanBolumler ∪ defter_kaydi::sayfadakiler) bölümlerde olan kitaplar (kitap sırasıyla), ardından bakışların kitapları
    // (🔤 listesi; sayfası olanlar). Tekil. Hangi bloğun bağlanacağına yazım kendi D11 kuralıyla karar verir.
    // Kitap sayfasının kelime verisi (K5, Ruling A2-25): Kelime sayfası `anytype.kelime.<sayfaAnahtari>` (kullanıcının
    // arşivlediği, `.arsiv` işaretli sayfa bağlanmaz); 🔤 kitaptakiler sırasıyla, yerel nesnesi olmayanlar boş nesneyle;
    // dizin tam: KELIME_AKTARIM_DURUM "bitti". Sözlük okunamazsa kelimeVerisiYok (*hata dolar), öbür alanlar boş kalır.
    // v->bolumler'de anlamlı parça ve kitapta bakış yoksa dizin kurulmaz (M3): bağlantı işlevi ve liste boş.
    // kelimeSayisi = kitaptakiler sayısı (dizin kurulmadıysa 0; sözlük okunamadıysa yazılmaz, kelimeVerisiYok).
    static inline const QString& KELIME_AKTARIM_DURUM = kelime_durum::AKTARIM_DURUM;   // A2-24: ortak sabit (KelimeDurumlari.h)
    static void kelimeVerisiniDoldur(const kelam::Depo& depo, const QString& kitap, KitapVerisi* v, QString* hata = nullptr);

    static QStringList kelimeYayilimi(const kelam::Depo& depo, const QSet<QString>& yazilislar,
        const std::function<QList<kelam::KitapBolumu>(const QString& katli)>& gectigiBolumler,
        const QStringList& bakisKitaplari);

    // Son yaz()'ın kullandığı sayfa kimliği; devamVar: bütçe doldu, aynı kitap için yeniden yazılmalı.
    QString sayfa() const { return sayfa_; }
    bool devamVar() const { return devamVar_; }
    // Son yaz(): sayfanın kaydı daha yeni bir Okur'un, yazılmadı (kullanıcıya "Okur'u güncelle").
    bool guncellemeGerekli() const { return guncellemeGerekli_; }

    static inline const QString GUNCELLE_HATASI = QStringLiteral(
        "Bu kitabın Anytype sayfası Okur'un daha yeni bir sürümüyle yazılmış; sayfayı güncellemek için Okur'u güncelle.");

private:
    Baglam baglam_;
    QString sayfa_;
    bool devamVar_ = false;
    bool guncellemeGerekli_ = false;

    QString enEskiSayfa(AnytypeIstemcisi& istemci, const QString& alan, const QString& kitap, QString* hata,
        int* sayfaSayisi = nullptr);
};

}  // namespace kelam::anytype
