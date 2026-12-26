#pragma once

// "Kitaplar" alanındaki "Lügat" koleksiyonu (tasarım §6.3; Aşama 2 Görev 4): Okur'un oluşturduğu Kelime sayfaları burada üye
// olur. Koleksiyon gizli `okur_lugat = true` özelliğiyle tanınır (adı kullanıcınındır); kimliği `anytype.lugat`'ta.
//
// Görünümler (K40) bir kez kurulur: koleksiyonun varsayılan görünümü "Kelimelerim" olur (süzgeçsiz; Son bakış azalan; sütunlar
// SUTUNLAR sırasıyla, öbür sütunlar gizli), "TDV Listesi" onun kopyasıdır (TDV Listesinde = evet). Kurulum, koleksiyona
// `okur_lugat_kurulum = 1` yazan PATCH'le aynı PATCH'tir (atomik): yarıda kalırsa sonraki hazırlık baştan kurar, bittiyse bir daha
// kurmaz. Kullanıcı görünümleri sonra değiştirir ya da silerse Okur dokunmaz.
//
// Üyelik: Okur yalnız ekler (eksik olanı; kullanıcının eklediğini çıkarmaz). `cikar` yalnız çift Kelime sayfası birleştirmesinde
// fazla sayfa için kullanılır (K17).
//
// Çift Lügat (iki cihaz çevrimdışıyken ayrı ayrı açtı): en eski kalır (CiftBirlestirici::secOkuyarak). birlestir fazlaların
// üyelerini kalana ekler, kalanı geri okuyup doğrular, fazlayı arşivden hemen önce yeniden okur (değiştiyse arşivlemez, ertele) ve
// arşivler (`DELETE …/objects/{id}`, kalıcı silme yok). Fazlada Okur'un kurmadığı görünüm varsa arşivlemez:
// `anytype.lugat.engel = {"f":[…],"n":NEDEN_GORUNUM,"z":ms}` (servis uyarıyı gösterir; ENGEL_YENIDEN_MS sonra yeniden denenir).
//
// A2-15: kullanıcı Lügat'ı arşivlediyse (saklanan kimlik doğrudan okumayla arşivde, arşivde olmayan başka `okur_lugat` adayı yok)
// Okur yenisini AÇMAZ: hazirla Hazirlik::Arsivde döner, `anytype.lugat.arsivde = 1` yazılır (servis "Lügat Anytype'ta arşivde"
// uyarısını gösterir); kelime sayfaları sürer, yalnız Lügat'a ekleme atlanır. Arşivden geri alınınca durum kendiliğinden silinir.
// Saklanan kimlik yoksa (yeni cihaz) arşivdeki `okur_lugat` koleksiyonu ayrıca aranır (motorun arama süzgeci `is_archived`
// anahtarını tanıyınca varsayılan "arşivliler hariç" kalkar). Kalıcı silinmiş (404/410) saklanan kimlik için yenisi açılır: çöpten
// de silinmiş koleksiyonun geri dönüş yolu yoktur (Okur kalıcı silmez; bunu yalnız kullanıcı yapar).
//
// A2-16: her POST/PATCH/DELETE'ten önce `izin` sorulur (verilmişse); kapalıysa hiçbir şey yazılmaz, hata IZINSIZ (deneme değil,
// erteleme: servis isiErtele).
//
// Oluşturma (I3, A2-18): POST'tan önce yerel "Lügat oluşturuluyor" işareti `anytype.lugat.olusturma = {"k": Idempotency-Key,
// "z": başlangıç ms}` yazılır; `POST …/collections` o anahtarla gider, başarıyla işaret silinir. Yanıt kaybolunca: aynı motor
// sürecinde yeniden denemede aynı anahtar aynı koleksiyonu döndürür. Motor yeniden başladıysa (anahtar deposu süreç içi) işaret
// varken önce arama yapılır: işaretten (OKSUZ_PAYI_MS payıyla) sonra ve OKSUZ_TAVANI_MS içinde açılmış, adı "Lügat",
// `okur_lugat`'sız, arşivde olmayan koleksiyon benimsenir (okur_lugat işaretlenir, aday olur; POST yok). hazirla alan eşitlendikten sonra çağrılır (kelime şeması
// C3 beklemesi). Öbür cihazın Lügat'ı da varsa iki aday olur: en eski kalır, öbürü cift_birlestir:lugat ile birleşir (bedeli:
// nadiren geçici ikinci Lügat). Eski biçimli işaret (yalnız anahtar, zamansız) için arama yapılmaz.
//
// Eşzamanlıdır (AnytypeIstemcisi); servisin iş parçacığında çağrılır.

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace kelam {
class Depo;
}

namespace kelam::anytype {

class AnytypeIstemcisi;

class LugatKoleksiyonu {
public:
    static inline const QString AD = QStringLiteral("Lügat");
    static inline const QString KELIMELERIM = QStringLiteral("Kelimelerim");
    static inline const QString TDV_LISTESI = QStringLiteral("TDV Listesi");
    // Koleksiyonun gizli özellikleri (türde değil, nesnede; tür kapsamlı aramada görünmezler, arama türsüz yapılır).
    static inline const QString OZELLIK = QStringLiteral("okur_lugat");
    static inline const QString KURULUM = QStringLiteral("okur_lugat_kurulum");
    static inline const QString TDV_OZELLIGI = QStringLiteral("okur_tdv_listesi");
    static inline const QString SON_BAKIS = QStringLiteral("okur_son_bakis");
    // `POST …/collections`'ın ürettiği varsayılan görünümün kimliği (Okur'un kurduğu, kullanıcının değil).
    static inline const QString VARSAYILAN_GORUNUM = QStringLiteral("default");
    // Durum anahtarları (Depo; alana bağlı: alan değişince silinir).
    static inline const QString DURUM = QStringLiteral("anytype.lugat");
    static inline const QString DURUM_KELIMELERIM = QStringLiteral("anytype.lugat.gorunum.kelimelerim");
    static inline const QString DURUM_TDV = QStringLiteral("anytype.lugat.gorunum.tdv");
    static inline const QString ENGEL = QStringLiteral("anytype.lugat.engel");   // CiftBirlestirici::LUGAT_ENGELI
    static inline const QString NEDEN_GORUNUM = QStringLiteral("kullanıcının görünümleri var");
    static inline const QString DURUM_ARSIVDE = QStringLiteral("anytype.lugat.arsivde");      // A2-15
    static inline const QString DURUM_OLUSTURMA = QStringLiteral("anytype.lugat.olusturma");  // I3: Idempotency-Key
    static inline const QString ARSIVDE_UYARISI = QStringLiteral(
        "Lügat Anytype'ta arşivde: kelime sayfaları yazılmaya devam eder ama Lügat'a eklenmez. Arşivden geri alırsan Okur kaldığı yerden sürdürür.");
    static inline const QString IZINSIZ =
        QStringLiteral("Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)");
    static constexpr qint64 OKSUZ_PAYI_MS = 5000;   // created_date saniye çözünürlüklü
    // Görev 4 m-1 (dal sonu): işaretten bu kadar sonra açılan koleksiyon Okur'un öksüzü sayılmaz (kullanıcının sonradan açtığı
    // "Lügat" benimsenmez); bu yaştaki işaret, öksüz bulunmazsa silinir.
    static constexpr qint64 OKSUZ_TAVANI_MS = 24LL * 3600 * 1000;
    using YazimIzni = std::function<bool()>;
    enum class Hazirlik { Hazir, Hata, Arsivde, Izinsiz };
    static constexpr int PARTI = 500;         // add_items / remove_items işlemi başına üye
    static constexpr int PATCH_ISLEMI = 4;    // üyelik PATCH'i başına işlem
    static constexpr qint64 ENGEL_YENIDEN_MS = 24LL * 3600 * 1000;

    // "Kelimelerim"in sütunları, bu sırayla.
    static const QStringList& sutunlar();

    // ---- saf: PATCH işlem gövdeleri ----
    // Görünüm kurulumu: `gorunum` koleksiyonun varsayılan görünümü (okunduğu gibi: id, columns). Sırasıyla: update_view (ad,
    // sıra, SUTUNLAR dışında görünen sütunlar gizli), her sütun için update_view (yeni sütun sona eklenir: sıra korunur),
    // insert_view "TDV Listesi" (copy_from, süzgeç), set_properties okur_lugat_kurulum = 1. `lugatIsareti`: okur_lugat = true
    // da aynı set_properties'e girer. insert_view'un indisi (created_views anahtarı "ops[<i>]") *tdvIslemi'ne.
    // m7: görünüm el değmemişse (ad "All", süzgeçsiz, ada göre artan ya da sırasız) ad/süzgeç/sıra yazılır; kullanıcı o arada
    // değiştirdiyse yalnız sütunlar.
    static QJsonArray kurulumIslemleri(const QJsonObject& gorunum, bool lugatIsareti, int* tdvIslemi = nullptr);
    // add_items ya da remove_items (`islem`), PARTI'lik parçalar; sıra korunur.
    static QJsonArray uyelikIslemleri(const QString& islem, const QStringList& nesneler);

    // ---- saf: koleksiyonun okunuşu (nesneOku gövdesi) ----
    static QStringList uyeler(const QJsonObject& koleksiyon);        // collection_items
    static QJsonArray gorunumler(const QJsonObject& koleksiyon);     // dataview bloğunun views'i
    static bool kurulu(const QJsonObject& koleksiyon);               // okur_lugat_kurulum >= 1
    // Okur'un kurmadığı görünümler (kimlikler): varsayılan görünüm ve (kuruluysa) "TDV Listesi" Okur'undur.
    static QStringList kullaniciGorunumleri(const QJsonObject& koleksiyon);

    // ---- saf: birleştirme işinin gerekliliği (servis) ----
    // `fazlalar` için cift_birlestir:lugat işi gerekir mi: engel yok, kümesi farklı, ya da ENGEL_YENIDEN_MS'den eski.
    static bool birlesimGerekli(const QString& engel, const QStringList& fazlalar, qint64 simdi);

    // ---- motorla ----
    // Lügat'ın kimliği (boş: *sonuc Hazir değil; Arsivde'de *hata = ARSIVDE_UYARISI, Izinsiz'de IZINSIZ). Saklanan kimlik okunur
    // (arşivde değilse aday), `okur_lugat = true` koleksiyonlar aranır; birden çoksa en eskisi döner, öbürleri *fazlalar'a
    // (eskiden yeniye; çağıran cift_birlestir:lugat ekler). Hiç yoksa ve arşivde de değilse açılır (kimlik hemen saklanır). Eksikse
    // okur_lugat ve (K40) görünümler kurulur; görünüm kimlikleri anytype.lugat.gorunum.*'a.
    static QString hazirla(AnytypeIstemcisi& istemci, const QString& alan, Depo& depo, QStringList* fazlalar, QString* hata,
        const YazimIzni& izin = {}, Hazirlik* sonuc = nullptr);
    // Üye olmayanları ekler (zaten üye olan atlanır; PARTI'lik add_items).
    static bool ekle(AnytypeIstemcisi& istemci, const QString& alan, const QString& lugat, const QStringList& nesneler,
        QString* hata, const YazimIzni& izin = {});
    // Üye olanları çıkarır (remove_items).
    static bool cikar(AnytypeIstemcisi& istemci, const QString& alan, const QString& lugat, const QStringList& nesneler,
        QString* hata, const YazimIzni& izin = {});

    struct Sonuc {
        QStringList arsivlenen;   // arşivlenen (ya da zaten arşivde olan) fazlalar
        QStringList engelli;      // kullanıcı görünümü taşıdığı için arşivlenmeyenler
        bool ertele = false;      // bir fazla kopyadan sonra değişti: sonra yeniden (CiftBirlestirici::ERTELEME_MS)
    };
    // K33. false: hata (iş yeniden denenir; IZINSIZ ise ertelenir) ya da sonuc->ertele. Engel hata değildir (ENGEL yazılır,
    // true). I6: fazlanın arşivdeki ya da kalıcı silinmiş üyeleri kalana geçmese de birleştirme sürer (doğrulamada sayılmaz;
    // motor onları reddederse eklenecekler ayıklanıp yeniden denenir).
    static bool birlestir(AnytypeIstemcisi& istemci, const QString& alan, const QString& kalan, const QStringList& fazlalar,
        Depo& depo, Sonuc* sonuc, QString* hata, const YazimIzni& izin = {});
};

}  // namespace kelam::anytype
