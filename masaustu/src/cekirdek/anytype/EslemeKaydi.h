#pragma once

// Kitap sayfasının eşleme kaydı (tasarım §7.4, §7.5): Okur'un sayfaya yazdığı her bloğun kimliği. Kayıtta OLMAYAN her
// blok kullanıcınındır ve korunur.
//
// Sayfada kayıt PARCA_SAYISI gizli metin özelliğine bölünür (iki cihaz aynı bilgiyi görsün; her yazım nesnenin
// geçmişine değerin tamamını ekler, bu yüzden yalnız değişen parça yazılır):
//   okur_esleme     (baş): {"s":1,"q":16,"d":[<dolu parça>,…],"y":{…},"e":[…]?,"p":{…},"el":[…]?,"ta":{…}?,
//                           "kl":{"b","l","u","o"}?,"g":{"b","u","o"}?,"bt":[[<an>,<bölüm>],…]?}
//                           // kl: "n"siz (bağlantılar parçalarda, "kn"); g: 📖 başlığı (Aşama 3)
//   okur_esleme_<i> (i = 1…15): {"a":{<yyyy-MM>:<ay>,…}?,"b":[<bölüm>,…],"n":{<not>…},"kn":{<yazılış>:<nesne>,…}?}
//                           ya da boş
// Bölüm, başlangıcının (anahtarın "<bas>" ucu) özetine göre bir parçaya düşer (okuma ilerleyince başlangıç değişmez:
// yalnız o parça yeniden yazılır); not anahtarının özetine göre; kelime bağlantısı (kl.n girdisi) yazılışın özetine
// göre (Ruling A2-26; "kn" yalnız doluysa yazılır); günlük ayı "g:<yyyy-MM>"nin özetine göre ("a" yalnız doluysa;
// bugün okununca yalnız o ayın parçası yeniden yazılır). Okurken bölümler başlangıç sırasına dizilir (plan sırası); bütün
// "kn"ler kl.n'de birleşir (A2-26 öncesi biçim: kl.n baş parçanın "kl"sinde; o da okunur, ilk yazım parçalara taşır).
// Tek JSON biçimi (yaz/coz) sınama ve teşhis içindir; alanlar aynıdır (kl.n "kl" içinde). JSON nesnelerinin anahtarları
// yazımda alfabetik dizilir (QJsonObject; ASCII olmayan anahtar UTF-16 birim sırasıyla, kaçışsız UTF-8); aşağıdaki
// alan sırası yalnız belgelemedir:
//
//   {"s":1,
//    "y":{"b":"<başlık>","l":"<liste>","u":"<üretim özetleri>","o":"<okunan özetler>"},       // yer imleri
//    "b":[{"k":"<bölüm anahtarı>","t":"<toggle>","m":["<kitap metni bloğu>",…],"u":"…","o":"…","n":["<not>",…]}],
//    "e":[<bölüm>,…],              // yalnız doluysa: sayfada kalan ama bir bölüme yerleşmemiş Okur blokları
//    "n":{"<not anahtarı>":{"b":["<id>",…],"z":"<16hex>","t":<ms>,"h":"<hlc>","d":"<8hex>",
//          "k":["<önceki komşu>","<sonraki komşu>"],"a":["<üst>","<alt>",…],"kk":["<öte>","<öte>"],
//          "w":"<blok başına 1: Okur'un, 0: kullanıcının>",
//          "v":{"<sürüm bloğu>":"<8hex ya da ->",…},
//          "zm":{"<id>":"<Okur'un yazdığı Anytype zemini>",…}}},   // "d", "k", "w" eski kayıtta yok; "a", "kk", "v", "zm" doluysa
//    "p":{"<özellik>":<son yazılan değer>},
//    "el":["<özellik>",…],         // yalnız doluysa: elle değiştirilen özellikler (bir daha yazılmaz)
//    "ta":{"<fazla sayfa>":{"<kalana kopyalanmış fazla bloğu>":"<kopya anındaki imzası, 12hex>",…}},   // yalnız doluysa:
//                                    // süren çift birleştirmesi (Aşama 2); imzası değişen fazla bloğu yeniden taşınır
//    "kl":{"b":"<🔤 başlığı>","l":["<liste paragrafı>",…],"u":"…","o":"…",       // yalnız doluysa (Aşama 2, Görev 6):
//          "n":{"<yazılış (katlı) | girdi anahtarı>":"<Kelime sayfası>",…}},   // 🔤 listesi ve bu sayfada yazılmış kelime
//                                    // bağlantıları (kitap metninde yazılış, 🔤'de girdi anahtarı; A2-25). "l"de
//                                    // eklenemeyen paragrafın yeri "" olabilir.
//    "g":{"b":"<📖 başlığı>","u":"<üretim özeti>","o":"<okunan özet>"},   // yalnız başlık varsa (Aşama 3 Ek §6)
//    "bt":[[<bitirme anı ms>,<eşiği geçen bölüm ya da -1>],…],             // yalnız doluysa; eski öğe biçimi <ms> da okunur
//    "a":{"<yyyy-MM>":{"i":"<ay paragrafı>","u":"…","o":"…",               // yalnız doluysa; parçalı biçimde parçalarda
//          "c":{"<gg>":{"<cihaz özeti>":[süre, başZaman, başBölüm, sonZaman, sonBölüm]}}}}}   // gün × cihaz katkısı
//
// Kayıt sürümü (A2-1, A3-1/C1): okunabilen en yüksek SURUM; yazılan "s" gerekliSurum(): Aşama 2'nin anlamadığı günlük ya
// da bitirme (`g`, `a`, `bt`) taşıyan kayıt 3; değilse Aşama 1'in anlamadığı bilgi (`ta`, `kl`) taşıyan kayıt 2, taşımayan
// 1 (eski Okur'lar günlüksüz sayfaya yazmaya devam eder; çıktıları bayt bayt aynı). Okunamayan ay girdisi (dizi boyu 5
// değil, sayı değil, tür yanlış, geçersiz ay ya da gün) kaydı bozmaz ve eksik parçalı da saymaz (A3-8/K2): girdi JSON değeri
// olarak AYNEN saklanır (Gunluk::okunamayan), her yazımda kendi parçasına aynen geri yazılır, gunlukEksik() olur; yazıcı
// yalnız o ayın bloğuna ve girdisine dokunmaz. Bir parçanın "a"sı nesne değilse (hangi ayları taşıdığı bilinmez) kayıt
// eksik parçalıdır (C7).
//
// Özetler kimliğe göre değil, sırayla tek dizede durur (kimlik kayıtta bir kez geçer): bölümde [toggle, m…] sırası,
// yer imlerinde [b, l]. "u" blok başına URETIM_OZETI hex, "o" blok başına METIN_OZETI hex; bilinmeyen özet '-' ile
// doldurulur. Bölüm anahtarı `k`: "<basBolum>.<basOfset>-<sonBolum>.<sonOfset>"; okunmadı satırı "u<bas>-<son>".
// Bölümün "m" listesi bölüme eşlenmiş BÜTÜN kitap metni bloklarıdır (parçalı yazımda bir kısmı henüz başka bir
// toggle'da bekliyor olabilir), plan sırasıyla.
// okunan özet (o): motordan GERİ OKUNAN metnin özeti (elle değişikliği bulmak için karşılaştırma tabanı, ruling
// R14); üretim özeti (u): Okur'un yazdığı bloğun (tür, hiza, metin) özeti — yeni planın beklediği blokla eşleşme
// (okuma ilerleyince, bölünme ve birleşmede bloklar yeniden yazılmadan yeniden kullanılır) bununla yapılır.

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

#include "cekirdek/anytype/OkumaGunlugu.h"   // GunKatkisi, GunlukKatkilari, Bitirme (tersi yok; K13)

namespace kelam::anytype {

// UTF-8 SHA-256'nın ilk `uzunluk` hex'i (küçük harf).
QString ozet(const QString& metin, int uzunluk);
inline QString ozet16(const QString& metin) { return ozet(metin, 16); }

struct TasimaGirdisi;

struct EslemeKaydi {
    static constexpr int SURUM = 3;   // okunabilen en yüksek kayıt sürümü (3: Aşama 3 günlüğü)
    static constexpr int URETIM_OZETI = 12;   // hex; eşleşme bununla (48 bit: büyük kitapta bile çakışma yok sayılır)
    static constexpr int METIN_OZETI = 8;     // hex; yalnız elle değişikliği bulmak için
    static constexpr int PARCA_SAYISI = 16;   // baş + 15 parça özelliği
    static inline const QString BILINMEYEN_KOMSU = QStringLiteral("?");
    // i. parçanın özellik anahtarı: 0 → "okur_esleme", i → "okur_esleme_<i>".
    static QString parcaAnahtari(int i);

    // Bir bloğun (belge biçimi: type, text, align) üretim özeti.
    static QString uretimOzeti(const QJsonObject& blok);
    // Geri okunan metnin özeti.
    static QString metinOzeti(const QString& metin) { return ozet(metin, METIN_OZETI); }

    struct Bolum {
        QString k;
        QString toggle;                    // Metin: toggle; okunmadı: gri paragraf
        QStringList metin;                 // toggle'ın çocukları (kitap metni), sırayla; parçalı yazımda bir kısmı
        QMap<QString, QString> metinOzet;  // blok kimliği → geri okunan metnin özeti (bellekte; dizede sırayla)
        QMap<QString, QString> uretimOzet; // blok kimliği → yazılan bloğun özeti
        QStringList notlar;                // bölümün not anahtarları
        bool operator==(const Bolum&) const = default;
    };
    struct Not {
        QStringList bloklar;
        QString ozet;
        qint64 zaman = 0;
        QString hlc;
        QString duzOzet = {};   // son eşitlemedeki düz metnin özeti (NotBloklari::duzOzet); boş olabilir
        // Son eşitlemede ilk satırın hemen önündeki ve son satırın hemen ardındaki kardeş bloğun kimliği (boş: yok,
        // "?": bilinmiyor). Boş liste: eski kayıt, ikisi de bilinmiyor. Aradan sonra belirmiş yazı bloğu nota katılır.
        QStringList komsu = {};   // [önceki, sonraki]
        // Notun iki satırı arasında kalmış, notun olmayan yazı (satır onun üzerinden taşınmış): aralığın üst ve alt satırı,
        // çift çift. Bu aralıktaki hiçbir yazı nota katılmaz.
        QStringList serbest = {};
        // Komşuların ötesindeki ilk yazı bloğu (kullanıcının) [önceki, sonraki]: komşu uzağa taşınsa da eski olduğu bilinsin.
        QStringList ote = {};
        // `bloklar`ın Okur'un yazdıkları ve onlardan bölünenler. Gerisini kullanıcı yazmış, komşuluk kuralıyla nota katılmıştır:
        // not Okur'da silinince sayfada kalır. Eski kayıtta boş (bilinmiyor; hiçbiri silinmez).
        QStringList kendi = {};
        // Okur'un notun altına yazdığı sürüm blokları ("Önceki sürüm", "Okur'daki sürüm": başlık ve satırları) → geri okunan
        // metinlerinin özeti (bilinmiyorsa "-"). Kullanıcınındır sayılır (kimlikler()'de yok, nota katılmaz); yalnız not
        // Okur'da silinince, değişmemişse onunla gider.
        QMap<QString, QString> surum = {};
        // Okur'un vurgu zemini yazdığı bloklar → yazdığı zemin (Görev 9b, P45). Okur zemini yalnız bunlarda (zemin hâlâ
        // yazdığıysa) ve hiç zemini olmayan kendi bloklarında yönetir; kullanıcının değiştirdiği zemine dokunmaz.
        QMap<QString, QString> zemin = {};
        bool operator==(const Not&) const = default;
    };
    struct YerImleri {
        QString baslik, liste;
        QMap<QString, QString> metinOzet, uretimOzet;
        bool operator==(const YerImleri&) const = default;
    };

    YerImleri yerImleri;
    QList<Bolum> bolumler;
    QList<Bolum> eski;
    QMap<QString, Not> notlar;
    QJsonObject ozellikler;
    QStringList elle;
    // Süren çift birleştirmesi (CiftBirlestirici, A2-2b): fazla sayfa → kalana kopyalanmış blokları → kopya anındaki imzaları
    // (CiftBirlestirici::kopyaImzasi). Baş parçada "ta", boşken yazılmaz. Bu kayıttaki bloklar değildir (kimlikler()'de yok).
    QHash<QString, QMap<QString, QString>> tasinan;
    // Kitap sayfasının kelime bilgisi (Görev 6; C12, A2-3): 🔤 listesinin başlığı ve paragrafları (paragraf i: listenin
    // [50i, 50i+50) kelimeleri; yazılamamış paragrafın yeri boş), özetleri ("u"/"o": [b, l…] sırasıyla, yer imleri gibi) ve
    // bu sayfada bağlantısı yazılmış yazılışlar → Kelime sayfası. Baş parçada "kl", boşken yazılmaz.
    struct Kelimeler {
        QString baslik;
        QStringList liste;
        QMap<QString, QString> metinOzet, uretimOzet;
        QMap<QString, QString> nesneler;   // yazilisKatli → nesne
        bool bos() const { return baslik.isEmpty() && liste.isEmpty() && nesneler.isEmpty(); }
        bool operator==(const Kelimeler&) const = default;
    };
    Kelimeler kelimeler;
    // 📖 Okuma günlüğü (Aşama 3 Ek §4.1, §6): başlık ve ay paragrafları, özetleri ve ay başına gün × cihaz katkıları
    // (gg → cihaz özeti → katkı). Baş parçada "g" (başlık yoksa yok), her ay kendi parçasında ("a").
    struct GunlukAyiKaydi {
        QString blok, uretimOzet, metinOzet;
        QMap<QString /*gg*/, QMap<QString /*cihaz özeti*/, GunKatkisi>> katkilar;
        bool operator==(const GunlukAyiKaydi&) const = default;
    };
    struct Gunluk {
        QString baslik, baslikUretim, baslikMetin;
        QMap<QString /*yyyy-MM*/, GunlukAyiKaydi> aylar;
        // Okunamayan ay girdileri (A3-8/K2): "a"daki anahtar → kayıttaki JSON değeri, aynen. `aylar`la ortak anahtarı olmaz.
        // Katkıları hesaba girmez (katkilar()); "i"si dize olan girdinin bloğu yine Okur'undur (kimlikler()).
        QMap<QString, QJsonValue> okunamayan;
        bool operator==(const Gunluk&) const = default;
    };
    Gunluk gunluk;
    // Kayıtta okunamayan ay girdisi var (A3-8): eksikParca'dan ayrı; notlar, bölümler, çift birleştirme ve öbür aylar
    // etkilenmez. Veriden türediği için coz(yaz()) sonrasında da kuruludur.
    bool gunlukEksik() const { return !gunluk.okunamayan.isEmpty(); }
    // Sayfanın bitirmeleri (KitapOzellikleri::bitirmeleriBirlestir çıktısı). Baş parçada "bt", boşken yazılmaz.
    QList<Bitirme> bitirmeler;
    // Ayların katkıları tam tarihle (`yyyy-MM-dd` → cihaz özeti → katkı).
    GunlukKatkilari katkilar() const;
    // Kaydın yazılacak sürümü: günlük (okunamayan ay girdisi dahil) ya da bitirme varsa 3; değilse Aşama 1'in anlamadığı
    // bilgi (tasinan, kelimeler) varsa 2, yoksa 1.
    int gerekliSurum() const;
    // Çift birleştirmenin girdisi (CiftBirlestirici::tasima).
    TasimaGirdisi tasimaGirdisi() const;
    // Bellekte (yazılmaz): yarıda kalmış eklemenin niyetiyle (imza) bulunan, sahipliği kesin olmayan bloklar. Yalnız
    // birebir yeniden kullanılır; silinmez, güncellenmez; kullanılmazsa kullanıcınındır.
    QSet<QString> supheli;
    bool bozuk = false;       // çözülemedi: boş kayıt döndü
    // Baştaki "d" listesine göre dolu olması gereken bir parça okunamadı (ya da liste yok): kayıt kullanılır ama
    // "kayıtlı blok sayfada yok" çıkarımıyla hiçbir not silinmez.
    bool eksikParca = false;
    int okunanSurum = 0;      // baş parçadaki "s" (parcalardan; yazılmaz): 2 ise kayıtta kelime izi olabilir (8a düzeltme 1)
    bool yeniSurum = false;   // kayıt daha yeni bir Okur'un (s > SURUM): boş kayıt döndü, sayfaya yazılmamalı

    // Bozuk ya da eksik metin → boş kayıt + bozuk=true (istisna yok). s > SURUM → boş kayıt + yeniSurum=true (bozuk
    // değil: cihazlar arası sürüm farkı olağandır, üzerine yazılmaz). Boş metin → boş kayıt (sayfa henüz yazılmamış).
    static EslemeKaydi coz(const QString& json);
    // Belirleyici (anahtarlar sıralı, sıkı) JSON.
    QString yaz() const;

    // Sayfadaki biçim: parça özelliği anahtarı → değeri (PARCA_SAYISI öge; boş parça ""). Belirleyici.
    QMap<QString, QString> parcalar() const;
    // Sayfanın özelliklerinden (eksik parça = boş). Bozuk/yeniSurum kuralları coz() ile aynı; baş boşsa ve hiçbir
    // parça dolu değilse boş kayıt (sayfa henüz yazılmamış).
    static EslemeKaydi parcalardan(const QJsonObject& ozellikler);
    // Teşhis: kayıt özelliklerinin ham değerleri tek JSON nesnesinde.
    static QString parcalarMetni(const QJsonObject& ozellikler);

    // Kaydın sahiplendiği bütün blok kimlikleri (yer imleri, bölümler, notlar, 🔤 listesi, 📖 başlığı ve ay paragrafları;
    // okunamayan ay girdisinin "i"si dahil: not eşitlemesi ve çift birleştirme onu kullanıcı bloğu sanmasın).
    QSet<QString> kimlikler() const;
    // Sayfadaki özelliklerden (`mevcut`) farklı olan parçalar: set_properties'in `set`i. Her yazım nesnenin geçmişine
    // değerin tamamını ekler; değişmeyen parça yazılmaz.
    QJsonObject degisenParcalar(const QJsonObject& mevcut) const;

    bool operator==(const EslemeKaydi& o) const
    {
        return yerImleri == o.yerImleri && bolumler == o.bolumler && eski == o.eski && notlar == o.notlar
            && ozellikler == o.ozellikler && elle == o.elle && tasinan == o.tasinan && kelimeler == o.kelimeler
            && gunluk == o.gunluk && bitirmeler == o.bitirmeler;
    }
};

// Bir sayfanın kaydından çift birleştirmenin gördüğü: Okur'un (bölüm, yer imi) blokları, notlar, süren birleştirme ve kaydın
// okunabilirliği.
struct TasimaGirdisi {
    QSet<QString> okurBloklari;   // yer imleri, bölüm toggle'ları ve kitap metni, okunmadı satırları, 🔤 listesi, 📖 günlüğü
                                  // (notlar hariç)
    QHash<QString, EslemeKaydi::Not> notlar;
    QHash<QString, QMap<QString, QString>> tasinan;
    // Yalnız kalan için (CiftBirlestirici yürütücüsü doldurur): notların altında duran sürüm gruplarının imzaları
    // (surumGrubuImzasi) ve kayıtta olup blokları sayfadan silinmiş notlar (§7.3: fazladan geri getirilmez).
    QHash<QString, QSet<QString>> surumImzalari;
    QSet<QString> silinmis;
    bool bozuk = false, eksikParca = false, yeniSurum = false;
};

}  // namespace kelam::anytype
