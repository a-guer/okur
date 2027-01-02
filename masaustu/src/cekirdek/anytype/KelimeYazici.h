#pragma once

// Kelime sayfası yazıcı (Okur × Anytype Aşama 2, Görev 5; tasarım §6.3, §7.4, §7.6). KelimeSayfasiPlani'nı Anytype'taki
// Kelime sayfasına yazar. Yalnız Okur'un blokları (bölüm başlıkları, Herkul, TDV, Kubbealtı, Geçtiği yerler) ve §6.3
// özellikleri yazılır; eşleme kaydında (KelimeEslemesi) olmayan her blok kullanıcınındır: işlem almaz. Not blokları
// kullanıcınındır, yalnız Görev 7 kurallarıyla yazılır; burada yalnız kayıtta taşınır.
//
// hesapla() saftır: sayfanın blokları ve özellikleri + kayıt + plan → işlemler + yeni kayıt. Kurallar:
//  - Kayıttaki Okur bloğunun üretim özeti plandakinden farklıysa (plan değişti) ya da geri okunan metnin özeti kayıttakinden
//    farklıysa (kullanıcı düzenledi; R14: motorun kanonikleştirmesi değişiklik sayılmaz) update_block ile plana döner.
//  - Planda olup sayfada olmayan blok (yeni ya da kullanıcının sildiği) eklenir (K3): bölümündeki bir önceki Okur bloğunun
//    ardına ({"after": id}); bölümde yoksa sonraki bölümün başlığının önüne; o da yoksa önceki bölümün son Okur bloğunun ardına
//    (önceki bölüm "Notlarım" ise sayfanın sonuna: notlar başlığın altındadır); hiçbiri yoksa sayfanın sonuna. Ardışık yeni
//    bloklar tek insert_blocks'ta. Yeni blok yürütücü kimlik alana dek "@yeni:<k>" diye anılır.
//  - Plandan düşen Okur bloğu silinir (C13, A1 kuralı): aşağıdan yukarı, `recursive`siz; altında silinmeyecek bir blok
//    (kullanıcının girintili bloğu) olan Okur bloğu kalır ve kayıtta bekler.
//  - plan.korunacakOnekler ile başlayan Okur blokları silinmez, güncellenmez (Kubbealtı önbelleği olmayan cihaz).
//  - Bozuk kayıt (K35, A2-20): yalnız üretim özeti plan bloğuyla birebir tutan, kendi bölümünün içindeki (kendi başlığından
//    sonra, sayfadaki bir sonraki bölüm başlığından önce) üst düzey kayıtsız blok plan sırasıyla geri sahiplenilir; başlığı
//    bulunamayan bölümün blokları yeniden eklenir. Kalanlar kullanıcınındır (motor biçimli metni kanonikleştirdiğinden biçimli
//    bloklar birebir tutmayabilir: nadir bir kopya kabul edilir, kullanıcı içeriğine dokunulmaz).
//  - Şüpheli blok (KelimeEslemesi.h; A2-20) hiç güncellenmez ve silinmez: imzası plan bloğununkini tuttukça yerini korur;
//    tutmazsa ya da plandan düşerse kayıttan bırakılır, yerine gerekiyorsa yenisi eklenir.
//  - Özellikler §7.4: sayfadaki değer kayıttakinden farklıysa kullanıcı değiştirmiştir: `elle`'ye girer, bir daha yazılmaz
//    (`name` dahil). Karşılaştırma tarih/sayı/boş değer biçimine dayanıklıdır (motorun okuduğu biçim farklı olabilir).
//    Sayfadaki değer Okur'un şimdi yazacağı değerse elle sayılmaz. Yürütücü özellikleri kayıtla AYNI set_properties'te yazar
//    (I2): arada kesilen yazım Okur'un kendi değerini elle saydırmaz.
//  - Kayıtta olup blokları sayfada hiç kalmamış not silinenNotlar'a (Görev 7: "Anytype'ta silinmiş").
//
// yaz() akışı (K29, C11, A2-3, A2-14, K34):
//  - `okur_kelime_anahtari = "<anahtar>"` aranır (CiftBirlestirici::secOkuyarak). Birden çoksa en eskisi yazılır, öbürleri
//    `anytype.cift.kelime.<anahtar>`'a (birleştirme işini servisin ciftleriTara'sı ekler); tek sayfada dolu anahtar boşaltılır.
//  - Arama boş ve `anytype.kelime.<anahtar>` doluysa önce nesneOku: canlıysa o kullanılır (arama dizini gecikmesi). Arşivde ya da
//    yoksa ("HTTP 404/410") kullanıcı arşivlemiştir: `anytype.kelime.<anahtar>.arsiv = girdi.sonBakis`, oluşturulmaz; yalnız sonradan
//    `girdi.sonBakis > arsiv` (yeni bakış) ise yeniden oluşturulur (Idempotency-Key'e ":<eski>"). Elde canlı sayfa olduğu her
//    durumda `.arsiv` silinir (I3: bayat işaret sonraki arşivi yeni bakış olmadan yeniden açtırmasın).
//  - Oluşturmadan önce yazimIzni(); nesneOlustur'un Idempotency-Key'i tekrarAnahtari().
//  - Kayıtta `lugat` yoksa sayfa Lügat'a eklenir (Baglam::lugat; her yazımdan önce yazimIzni, A2-16); başarıda "lugat":true
//    (Sonuc::lugatta). Lügat'sız kalan sayfayı servis LUGATSIZ_ONEKI ile işaretler, Lügat hazır olunca yeniden yazdırır (I4).
//  - Nesne kimliği `anytype.kelime.<anahtar>`'a. Kimlik yeniyse ya da yazılışlar büyüdüyse Sonuc::baglantiDegisti; kayda göre
//    eklenen ve düşen yazılışlar Sonuc::degisenYazilislar (yayılım yalnız onlarla: yayilimYazilislari, Görev 8).
//  - Kalmış birleştirme imleci (`ta`, tek sayfa varken): fazla arşivde ya da yoksa imleç silinir.
//
// Yarıda kalma: her insert_blocks tek PATCH'tir; öncesinde niyet (çapa, plan k'leri, üretim özetleri, imzalar), sonrasında
// oluşan kimlikler yerel defterin "yetim"ine yazılır (`anytype.kelime.<anahtar>.yetim`). Sonraki yazım kimliği bilinen
// blokları kayda katar; niyeti A1 niyetiBul gibi YALNIZ çapanın hemen yanındaki ardışık kardeşlerde imzayla arar (hepsi
// tutmalı): üretim özeti birebir tutan Okur'un, yalnız imzası tutan şüphelidir. Sayfanın geri kalanı aranmaz.
//
// Notlar (Görev 7; K8, C6, C14, C15, K26, K30): her `sozcuk_notu` "Notlarım" başlığının altında bir blok grubudur (düz
// paragraflar, NotBloklari::duzMetinden); kaydı KelimeEslemesi::notlar'da (EslemeKaydi::Not: bloklar, ozet, duzOzet, hlc,
// kendi, surum), blok başına geri okunan metnin özeti KelimeEslemesi::metinOzet'te (K26: kullanıcının değiştirdiği blok
// bilinsin). notlariEsitle (sayfayiYaz da sonunda çağırır, SayfaGirdisi::notlar verilmişse) her notu ayrı tek PATCH'te,
// If-Match ile yazar; kaydı en sonda tek set_properties'te:
//  - Kaydı yok, Okur'da canlı: bir önceki notun (notSirasi) ardına, yoksa sonrakinin önüne, o da yoksa başlığın ardına yazılır.
//    Başlık sayfada yoksa yazılmaz (Sonuc::sayfaYaz: kelime_sayfasi başlığı yazar).
//  - İki tarafın düz metni aynıysa yalnız kayıt ilerler (yankı). Değilse NotEsitleyici::karar (genel):
//    YalnizAnytype / Ikisi_AnytypeYeni → Okur'a duzMetin (yaz, beklenen HLC ile); Ikisi'de Okur'un metni önce sayfaya "Önceki
//    sürüm" olarak eklenir. YalnizOkur / Ikisi_OkurYeni → bloklar satır satır Okur'un metnine döner; Ikisi'de Anytype'taki hâl
//    "Önceki sürüm · Anytype" olur. Düz yazılamayan (duzYazilabilir değil) not salt okunurdur: bloklarına yazılmaz, altına
//    "Okur'daki sürüm" eklenir; `anytype.kelime.saltokunur.<not>` kalıcıdır, düzelince silinir.
//  - Okur'a yazım reddedilirse (arada Okur'da değişti) kaydın özetleri ve HLC'si ilerlemez: sonraki çekme yeniden karar verir.
//  - Notun bütün blokları Anytype'ta silinmiş (ya da yazısı boşaltılmış): Okur değişmemişse koşullu mezar (C6); Okur'da
//    gönderilmemiş düzeltme varsa not yeniden yazılır (P34).
//  - Okur'da silinmiş not (K26; P20, P22, P24, P26): değişmemiş Okur blokları (`kendi`) ve değişmemiş sürüm blokları silinir
//    (aşağıdan yukarı, recursive'siz); kullanıcının değiştirdiği kalır, not kayıttan çıkar.
//  - Kayıtta olmayan her blok (Notlarım altına eklenen dahil) kullanıcınındır, `sozcuk_notu` olmaz.
//  - Kayıt hiç yoksa (Okur hesabı değişti) not dokunulmadan kalır.
// Yarıda kalma: eklemeden önce niyet (çapa, imzalar, satırların düz özeti), sonra kimlikler yerel defterin "notyazim"ine;
// sonraki iş notun kaydı yokken bunları geri sahiplenir (yankı kuralıyla kayıt ilerler, ikilenmez); düz özeti tutmayan blok
// (noktalama, vurgu farkı) kullanıcınındır. Aynı sürüm grubu notun altında duruyorsa yeniden eklenmez.
//
// Eşzamanlıdır (AnytypeIstemcisi); servisin iş parçacığında çağrılır.

#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/anytype/SayfaYazici.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace kelam::anytype {

class AnytypeIstemcisi;

struct KelimeYazimi {
    QList<QJsonObject> islemler;   // insert_blocks (yerlerine, plan sırasıyla), update_block, set_properties, delete_block
    KelimeEslemesi yeniKayit;      // yeni/güncellenen blokların metinOzet'i boş (yürütücü geri okur)
    QStringList silinenNotlar;     // kayıttaki, blokları sayfada hiç kalmamış notlar (Görev 7)
};

// Okur'daki `sozcuk_notu` kaydının bugünkü hâli.
struct KelimeNotuHali {
    QString metin;   // düz metin (silindiyse boş)
    QString hlc;
    bool silindi = false;   // mezar
};

// Notların eşitlenmesinin Okur tarafı (servis Depo + SozlukYazici'dan kurar; sınama bellekte).
struct KelimeNotBaglami {
    std::function<std::optional<KelimeNotuHali>(const QString& notAnahtari)> oku;   // nullopt: kayıt hiç yok
    // SozlukYazici::notMetniYaz / notSilKosullu (beklenen HLC ile koşullu).
    std::function<std::optional<QString>(const QString& notAnahtari, const QString& beklenen, const QString& metin)> yaz;
    std::function<bool(const QString& notAnahtari, const QString& beklenen)> sil;
    std::function<std::optional<QString>(const QString& anahtar)> durumOku;
    std::function<void(const QString& anahtar, const QString& deger)> durumYaz;   // boş değer: sil
    std::function<bool()> yazimIzni;   // her PATCH'ten önce (A2-16)
    // A2-37 (yalnız çekmede, kelime_cek): yazım kapısı kapalıyken çekme sürebilir mi. Sürerse Okur'a inecekler (Anytype'taki
    // düzenleme, silinen not) yerelde uygulanır; Anytype'a yazımı gereken not (Okur'daki değişiklik, iki tarafın da
    // değiştiği not, yeni not) ve kayıt kapıyı bekler (KelimeNotSonucu::kayitBekliyor). Boşsa kapalı kapı çekmeyi keser.
    std::function<bool()> yerelSurebilir;
    std::function<qint64()> saat;      // ms; boşsa şimdi
    QString cihaz;                     // bu cihazın HLC kimliği
    QString cihazAdi;                  // sürüm başlığında; başka cihazın kaydında "başka cihaz"
    SayfaYazici::YerelDefter defter;   // "notyazim" (yarım kalan not eklemesi)
    bool gecerli() const { return bool(oku); }
};

struct KelimeNotSonucu {
    QStringList degisen;              // Okur'a yazılan ya da silinen notlar
    bool sayfaYaz = false;            // "Notlarım" başlığı sayfada yok ya da kayıt bozuk: kelime_sayfasi yazmalı
    bool saltOkunurDegisti = false;   // bir notun salt okunurluğu değişti (anytype.kelime.saltokunur.*)
    bool kayitBekliyor = false;       // A2-37: kapı kapalıydı; Okur'a inenler uygulandı, Anytype'a yazılacaklar kapıyı bekliyor
};

class KelimeYazici {
public:
    static inline const QString OZELLIK_ANAHTAR = QStringLiteral("okur_kelime_anahtari");
    static inline const QString YENI_ONEKI = QStringLiteral("@yeni:");
    // Lügat hazır değilken Lügat'sız yazılmış sayfanın yerel işareti (anahtarın ardına katlı anahtar; Lügat hazır olunca servis
    // işaretlilere kelime_sayfasi ekler). `~` katlı anahtarda geçmez: `anytype.kelime.<anahtar>.*` ile çakışmaz.
    static inline const QString LUGATSIZ_ONEKI = QStringLiteral("anytype.kelime.~lugatsiz.");
    static inline const QString TEKRAR_ONEKI = QStringLiteral("okur-kelime:");
    static constexpr int TEKRAR_SINIRI = 255;   // motor Idempotency-Key'de yalnız 1–255 görünür ASCII kabul eder
    static inline const QString GUNCELLE_HATASI = QStringLiteral(
        "Bu kelimenin Anytype sayfası Okur'un daha yeni bir sürümüyle yazılmış; sayfayı güncellemek için Okur'u güncelle.");

    struct Baglam {
        std::function<std::optional<QString>(const QString& anahtar)> durumOku;
        std::function<void(const QString& anahtar, const QString& deger)> durumYaz;
        std::function<bool()> yazimIzni;   // false → Anytype'a hiçbir şey yazılmaz (kaydetmeyen kip, belirsiz durum)
        std::function<qint64()> saat;      // ms; boşsa şimdi
        QString kelimeTuru = QStringLiteral("okur_kelime");
        QString lugat;                     // Lügat koleksiyonunun kimliği; boşsa Lügat'a eklenmez (sonraki yazımda yeniden)
        KelimeNotBaglami notlar;           // geçerliyse yaz() notları da eşitler (defteri yaz() doldurur)
    };

    struct Sonuc {
        QString nesne;
        bool baglantiDegisti = false;   // yeni sayfa ya da yazılışlar büyüdü: kitap sayfalarındaki bağlantılar (Görev 6)
        bool guncelle = false;          // kayıt daha yeni bir Okur'un: hiçbir şey yazılmadı (GUNCELLE_HATASI)
        bool arsivde = false;           // kullanıcı sayfayı arşivlemiş, yeni bakış yok: oluşturulmadı (iş başarılı)
        bool arsivYeni = false;         // arşiv bu yazımda görüldü (`.arsiv` yeni yazıldı): bağlantılar kitaplardan kalksın (M1 d)
        bool yeniKimlik = false;        // sayfa bu yazımda bulundu ya da açıldı (yerel kimlik değişti)
        QSet<QString> degisenYazilislar;   // kayıttakine göre eklenen ve düşen yazılışlar (Görev 6 denetimi M1 b, c; M2)
        bool lugatta = false;           // yazım sonunda kayıtta "lugat" var (Lügat'a bir kez eklendi)
        QStringList silinenNotlar;
        KelimeNotSonucu notlar;         // SayfaGirdisi::notlar / Baglam::notlar verildiyse
    };

    explicit KelimeYazici(Baglam baglam);

    // Yayılımın (K19) yazılışları (Görev 6 denetimi M1, M2): yeni kimlik, arşivde yeni görülen sayfa ya da `zorla` (çift
    // birleştirmeden gelen iş) → bütün yazılışlar (ve düşenler); değilse yalnız değişen yazılışlar (boşsa yayılım yok).
    static QSet<QString> yayilimYazilislari(const Sonuc& sonuc, const QSet<QString>& yazilislar, bool zorla);

    static KelimeYazimi hesapla(const KelimeSayfasiPlani& plan, const KelimeEslemesi& kayit, const QJsonArray& mevcutBloklar,
        const QJsonObject& mevcutOzellikler = {});

    // Sayfaya yazım (motorsuz sınanır): okur, hesaplar, yazar, geri okur, kaydı (değiştiyse) yazar. İşlem ve kayıt değişikliği
    // yoksa hiçbir şey yazmaz. `yazilislar` kayda yazılır; `lugataEkle` kayıtta "lugat" yokken çağrılır (true: eklendi).
    // `fazlaYasiyor` verilirse kayıttaki birleştirme imleçlerinden ölü fazlanınki silinir. Kayıt daha yeni bir Okur'unsa false
    // ve sonuc->guncelle.
    struct SayfaGirdisi {
        QSet<QString> yazilislar;
        std::function<bool()> lugataEkle;
        std::function<bool(const QString& fazla)> fazlaYasiyor;
        const SayfaYazici::YerelDefter* defter = nullptr;
        const KelimeNotBaglami* notlar = nullptr;   // verilirse blok yazımından sonra notlar eşitlenir (plan.notlar sırasıyla)
    };
    static bool sayfayiYaz(SayfaHedefi& hedef, const KelimeSayfasiPlani& plan, const SayfaGirdisi& girdi,
        const std::function<bool()>& yazimIzni, Sonuc* sonuc, QString* hata);

    bool yaz(AnytypeIstemcisi& istemci, const QString& alan, const KelimeGirdisi& girdi, const KelimeSayfasiPlani& plan,
        Sonuc* sonuc, QString* hata);

    // Notların iki yönlü eşitlenmesi (yukarıda). notSirasi: kelimenin Okur'daki notları, olusturma sırasıyla (plan.notlar).
    // Hatada false; biten notların kaydı yazılamadıysa sonraki iş yankı kuralıyla kaldığı yerden sürer.
    static bool notlariEsitle(SayfaHedefi& hedef, const QStringList& notSirasi, const KelimeNotBaglami& baglam,
        KelimeNotSonucu* sonuc, QString* hata);
    static QString saltOkunurAnahtari(const QString& notAnahtari)
    {
        return QStringLiteral("anytype.kelime.saltokunur.") + notAnahtari;
    }

    // Ruling A2-14: "okur-kelime:" + anahtarın UTF-8 yüzde kodlaması (RFC 3986 ayrılmamışlar açık); 255'i aşarsa
    // "okur-kelime:h:" + SHA-256(anahtar) onaltılık. Arşivli eski sayfa varsa ":" + eski kimliğin kodlaması eklenir; toplam 255'i
    // aşarsa "okur-kelime:h:" + SHA-256(anahtar + ":" + eski).
    static QString tekrarAnahtari(const QString& anahtar, const QString& eskiKimlik = {});
    // Kelime sayfasının araması (okur_kelime_anahtari = "<anahtar>", kaçışlı).
    static QString suzgec(const QString& anahtar);
    // Durum anahtarları.
    static QString durumAnahtari(const QString& anahtar) { return QStringLiteral("anytype.kelime.") + anahtar; }
    static QString ciftAnahtari(const QString& anahtar) { return QStringLiteral("anytype.cift.kelime.") + anahtar; }
    // Kelimenin yerel defteri (`anytype.kelime.<anahtar>.<ad>`; bu nesne sonuçtan uzun yaşamalı).
    SayfaYazici::YerelDefter yerelDefter(const QString& anahtar) const;

private:
    Baglam baglam_;
};

}  // namespace kelam::anytype
