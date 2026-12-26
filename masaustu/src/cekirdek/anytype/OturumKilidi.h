#pragma once

// Aynı Anytype hesabıyla Okur'un tek cihazda açık olması (tasarım §5.5): oturum kaydının biçimi ve saf karar
// mantığı. Anytype'ta, "Kitaplar" alanında tek bir gizli nesne (gizli özellik `okur_oturum`, JSON) tutulur; açık
// cihaz 30 sn'de bir nabız yazar, 2 dk nabızsız kayıt ölüdür. Bu dosyada ağ ve saat yoktur: karar, kayıt + bu cihaz +
// şimdiki zamanın saf işlevidir (OturumDenetcisi uygular).

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>

#include <optional>

namespace kelam::anytype {

struct KapatmaIstegi {
    QString cihaz;
    QString ad;
    qint64 zaman = 0;
    bool operator==(const KapatmaIstegi&) const = default;
};

struct OturumKaydi {
    QString cihaz;   // boş: oturum kimsede değil
    QString ad;      // cihaz adı (şeritte gösterilir)
    qint64 acilis = 0;
    qint64 nabiz = 0;
    std::optional<KapatmaIstegi> istek;
    // Hesapta Okur açmış cihazlar: kurulum kimliği (HLC cihazı) → adı. Her yazan kendi adını ekler, öncekileri korur; oturum
    // bırakılınca da kalır. Defter notu kimin yazdığını bununla söyler (P27).
    QMap<QString, QString> adlar;

    bool bos() const { return cihaz.isEmpty(); }
    // JSON ↔ kayıt. Bozuk / boş / nesne olmayan metin → boş kayıt (karar `Al` verir).
    static OturumKaydi jsondan(const QByteArray& json);
    QByteArray jsona() const;
    bool operator==(const OturumKaydi&) const = default;
};

enum class OturumKarari {
    Al,            // oturumu bu cihaz yazar (kayıt boş/ölü, ya da bu cihaz hakkını geri alıyor)
    BaskasiAcik,   // başka cihazda canlı oturum var: kaydetmeyen kip
    BekleBirak,    // başka cihazdan kapanmasını istedik, bırakmasını bekliyoruz
    Kapan,         // bu cihazdan kapanması istendi (ya da oturum başkasına geçti): kapanış uyarısı
    Surdur         // şimdiki durum sürer (nabız; ağ yoksa dokunma)
};

// Başka cihazın canlılığı, ONUN saatiyle değil, nabzının DEĞİŞTİĞİNİ gözlemleyerek ölçülür (saatler arası fark
// ne olursa olsun): aynı nabız yerel saatimizle OLU_MS boyunca değişmediyse cihaz ölüdür. İlk görüşte, değişim henüz
// gözlenemediği için kayıttaki nabız yerel saatle karşılaştırılır (en iyi tahmin: çökmüş bir kaydı hemen alabilmek
// için); sonraki her görüşte yalnız değişim ölçülür. Saati çok geri olan canlı bir cihaz ilk görüşte ölü sayılabilir;
// nabzı değiştiği anda canlı sayılır (iki yazıcı sürmez: bkz. acilis kuralı).
class NabizIzleyici {
public:
    // kayit'ı gözler (her okumada çağrılır) ve canlı mı döner. Boş kayıt canlı değildir.
    bool gozle(const OturumKaydi& kayit, qint64 yerelSimdi);
    // Gözlemi değiştirmeden son gözleme göre canlılık (gozle'den sonra aynı kayıt için).
    bool canli(const OturumKaydi& kayit, qint64 yerelSimdi) const;

private:
    struct Gorus {
        qint64 nabiz = 0;
        qint64 an = 0;        // yerel saat: nabzın değiştiği (ya da ilk görüldüğü) an, ilk görüşte yaşa göre geri çekilmiş
        bool ilkOlu = false;  // ilk görüşte ölü sayıldı (değişmedikçe ölü)
    };
    QHash<QString, Gorus> gorusler_;
};

namespace OturumKilidi {

constexpr qint64 NABIZ_MS = 30000;
constexpr qint64 OLU_MS = 120000;
constexpr qint64 ISTEK_ZAMAN_ASIMI_MS = 60000;
constexpr qint64 KAPANIS_UYARI_MS = 10000;

// Canlı = nabzı OLU_MS içinde olan, sahipli kayıt (kayıttaki nabız ve `simdi` aynı saatten: yalnız bu cihazın kendi
// kaydı için güvenilir; başka cihazın saati farklı olabilir, ona NabizIzleyici bakar).
bool canli(const OturumKaydi& kayit, qint64 simdi);

// Karar tablosu (öncelik sırasıyla):
//  1. ağ yok → Surdur (çevrimdışı açılış kaydeden kiptir; dokunulmaz).
//  2. kayıt boş/ölü → Al.
//  3. kayıt bu cihazın: başkasının isteği varsa Kapan; yoksa oturumu daha önce aldıysak Surdur, almadıysak (yeniden
//     açılış) Al.
//  4. kayıt başka cihazın ve canlı:
//       - bizim isteğimiz varsa BekleBirak;
//       - oturumu biz almıştık (sahibiydik): kayıt kendi `istek`'ini taşıyorsa (o cihaz "yine de burada kaydet"
//         dedi) Kapan; yoksa kayıt bizden önce açılmışsa BaskasiAcik (yarışı biz kaybettik); değilse Al (hakkımızı
//         geri alırız; öbürü bir sonraki okumada BaskasiAcik'a düşer);
//       - almamıştık: BaskasiAcik; yalnız çevrimdışı açılıp (kaydeden kipte, oturumu hiç almadan) ağ gelince başkası
//         BİZDEN SONRA açılmış çıkarsa (`kaydediyordu`, kayıt.acilis > buAcilis) oturumu biz alırız: yalnız sonradan
//         açılan cihaz kaydetmeyen kipe düşer (öbürü bir sonraki okumada, acilis kuralıyla düşer).
// `buAcilis` yalnız son yarış kuralında kullanılır (saatler farklı olabilir: yanlış sıralama en kötü ihtimalle
// kaydetmeyen kip verir, iki yazıcı bırakmaz).
// canliGozlemi: başka cihazın kaydının canlılığı NabizIzleyici'den biliniyorsa verilir (yoksa nabız saatle ölçülür).
OturumKarari karar(const OturumKaydi& kayit, const QString& buCihaz, qint64 buAcilis, qint64 simdi, bool agVar,
                   bool sahibiydik = false, bool kaydediyordu = false, std::optional<bool> canliGozlemi = std::nullopt);

// Kayıt başka bir cihazın, canlı ve bu cihazın isteği ISTEK_ZAMAN_ASIMI_MS'den uzun süredir yanıtsız.
bool yanitYok(const OturumKaydi& kayit, const QString& buCihaz, qint64 simdi,
              std::optional<bool> canliGozlemi = std::nullopt);

}  // namespace OturumKilidi

}  // namespace kelam::anytype
