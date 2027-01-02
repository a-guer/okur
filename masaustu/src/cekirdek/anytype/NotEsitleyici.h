#pragma once

// Not metninin Okur ile Anytype arasında iki yönlü eşitlenmesi (tasarım §7.3, §7.9). Sayfadaki yerleri SayfaYazici'nın
// işidir; burada yalnız eşleme kaydındaki notların içeriği karşılaştırılır.
//
// Karar: Okur tarafı, kaydın HLC'si eşleme kaydındakinden büyükse; Anytype tarafı, blokların özeti kayıttakinden farklıysa
// değişmiştir. Yalnız biri değişmişse o geçer. İkisi de değişmişse yenisi geçer, eskisi notun altına soluk
// "Önceki sürüm · <cihaz> · <tarih>" bloğu olarak eklenir. O blok eşleme kaydına girmez (kullanıcınındır): özete karışmaz,
// aynısı notun altında duruyorsa bir daha eklenmez. Kayıt yalnız Okur'un yazdığı sürüm bloklarının özetini tutar (`surum`): not
// Okur'da silinince değişmemiş olanlar onunla gider, kullanıcının değiştirdiği kalır (P24). İki tarafın metni zaten aynıysa yalnız kayıt güncellenir (yankı).
//
// Not kaybolmasın:
//   - Okur kaydı yalnız şu koşulların hepsi sağlanınca silinir: sayfa bütünüyle okunmuş ve çöpte değil, kayıt sağlam ve
//     eksiksiz, yarım kalmış ekleme yok, notu anan bölüm kayıtta ve sayfada, notun hiçbir bloğu sayfada (kimlikle) değil,
//     Okur'da değişmemiş ve sayfa notun kayıttan çıkarılmasını okunan hâliyle (If-Match) kabul etmiş. Bölümü de gitmişse
//     (ya da bilinmiyorsa) not yeniden yazılır (SayfaYazici). Kitapta vurgusu olan kaydın yalnız notu boşalır.
//   - Düzenleme metniyle gösterilemeyen notun bloklarına yazılmaz; Okur'da değişen metin altına "Okur'daki sürüm" bloğu
//     olarak eklenir, `not.note` kullanıcının yazdığı gibi kalır.
//   - Okur'a yazım HLC karşılaştırmalıdır (arada değişen kayda yazılmaz); Anytype'a yazım tek PATCH'te, If-Match iledir.
//   - İşin düzenleme metni kaydın bugünkü metni değilse (kuyrukta beklerken telefondan yenisi gelmiş, iş kesilip yeniden
//     denenmiş) iş bayattır: metni atılır, not tarama gibi eşitlenir.
//
// Anytype'ta nota eklenen satırlar (Enter): notun iki satırı arasındaki yazı bloğu, nota bitişik yazı bloğu ise son
// eşitlemeden sonra belirmişse (kayıttaki komşuyla notun arasında) ya da kayıtlı satırdan eksilen parçayı taşıyorsa notun
// satırı olur. Serbest kalanlar: eski komşular, sürüm blokları, "Anytype'ta eklendi" ve ardı, yazı olmayan ya da
// düzenleme metniyle gösterilemeyen bloklar, girintili çocuklar, boş satırın ötesi (boş satır silinse ya da dolsa da). Arada
// bir eski komşu varsa not onun üzerinden taşınmıştır: aralığın bütünü serbesttir ve öyle kalır (kayıtta `serbest`).
//
// Yanlış katılma kullanıcının yazısını sildirmesin: kayıt, satırın Okur'un mu (yazdığı ya da onun yazdığından bölünen) yoksa
// komşulukla mı katılmış olduğunu tutar (`kendi`). Not Okur'da silinince yalnız Okur'unkiler silinir; gerisi sayfada kalır ve
// bir daha hiçbir nota katılmaz. Kullanıcının Okur'da nottan tek tek çıkardığı satır ise silinir.
//
// Kayıtta olup Okur'da silinmiş ya da yazısı boşaltılmış not taramada silinmez, Sonuc::silinenler ile bildirilir: eşitleme
// görüntüsü olmayan cihaz da (P24) notun kendi işini ekler.
//
// Bir blok hiçbir zaman iki notun olmaz: yarım kalan işin eklediği satırlar ("notyazim" defteri) en baştan kendi notunundur;
// hangi nota ait olduğu bilinemiyorsa o işte nota bitişik hiçbir satır katılmaz, bugünkü komşular eski sayılır.
//
// Düzenleme metni olmadan (tarama) Anytype'a yazılan düz metin satır satır eşlenir: değişmeyen satırın biçimi kalır. Okur'da
// silinen notun blokları yalnız o notun kendi işinde (`not_yaz`) silinir, taramada asla.

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"

#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimeZone>

#include <functional>
#include <optional>

namespace kelam {
class Depo;
class Hlc;
}  // namespace kelam

namespace kelam::anytype {

// `not` kaydının bugünkü hâli.
struct OkurNotu {
    Isaret isaret;
    QString hlc;
    bool silindi = false;   // mezar
};

class NotEsitleyici {
public:
    enum class Karar { YalnizOkur, YalnizAnytype, Ikisi_OkurYeni, Ikisi_AnytypeYeni, Degismedi };
    static Karar karar(const OkurNotu& okurNotu, const EslemeKaydi::Not& kayit, const QJsonArray& anytypeBloklari,
        qint64 anytypeDegisme);
    // Genel karar (Aşama 2 Görev 7; K8, C15): düz metinli Okur kaydı (`sozcuk_notu.metin`) için. Okur tarafı, HLC kayıttakinden
    // büyük VE düz metnin özeti (NotBloklari::duzOzet) kayıttakinden farklıysa değişmiştir (yalnız HLC'si ilerleyen kayıt
    // değişmiş sayılmaz); Anytype tarafı, blokların özeti kayıttakinden farklıysa. İkisi değişmişse yenisi (Okur: HLC'nin ms'si,
    // Anytype: sayfanın değişme zamanı). Yukarıdaki A1 kararı (vurgu notları) aynen kalır.
    static Karar karar(const QString& okurHlc, const QString& okurMetni, const EslemeKaydi::Not& kayit,
        const QJsonArray& anytypeBloklari, qint64 anytypeDegisme);

    // Vurgu notunun bloklarına konan Okur zemini (§7.10, Görev 9b): vurgunun renginin Anytype karşılığı (anytypeRengi);
    // vurgusuz notta (IsaretRenkleri vurgusuz) boş. Metni değişmeyen yazılabilir notta taramada, ayrı update_block ile ve
    // yalnız Okur'un yazdığı satırlara konur (P45; yazdığı zemin eşleme kaydında `zemin`). Motor reddederse atlanır (I1).
    // NotBloklari bu zemini notun okunuşunda yok sayar.
    static QString vurguZemini(const Isaret& isaret);

    // Düzenleme metni kaydın bugünkü hâli mi (boş metin: silinmiş ya da yazısı boş)? `not.note` = duzMetin(bloklar(metin)).
    static bool guncel(const OkurNotu& okur, const QString& duzenleme);

    // Soluk başlık + `eski` bloklar (girinti 1), insert_blocks yükü biçiminde. `baslik`: "Önceki sürüm". Tarih
    // kisa_tarih::dakika (`dilim`; varsayılan yerel saat).
    static QJsonArray surumBloklari(const QString& baslik, const QString& cihazAdi, qint64 zaman, const QJsonArray& eski,
        const QTimeZone& dilim = QTimeZone(QTimeZone::LocalTime));

    // Düzenleme metni olmayan Okur değişikliği (telefon, eski not penceresi) bu kadar bekler: biçimli hâlini yazan cihazın
    // işi önce gelsin.
    static constexpr qint64 BEKLEME_MS = 10 * 60 * 1000;
    // R2-m1: kapı kapalıyken (yerel kip) Anytype'ta bloğu silinmiş not Okur'da ancak bu kadar sonraki bir okumada hâlâ
    // yoksa ve sayfa çöpte değilse silinir (çöp bayrağı okunuşta gecikebilir; If-Match'li kayıt yazımı yok).
    static constexpr qint64 SILME_GOZLEMI_MS = 30 * 1000;

    struct Baglam {
        std::function<std::optional<OkurNotu>(const QString& anahtar)> oku;   // nullopt: kayıt hiç yok
        // Yalnız kaydın HLC'si `beklenen` ise; dönen: yeni HLC (nullopt: arada değişmiş, yazılmadı).
        std::function<std::optional<QString>(const QString& anahtar, const QString& beklenen, const QString& metin)> yaz;
        std::function<bool(const QString& anahtar, const QString& beklenen)> sil;
        // `yaz`ın yazdığı metin Anytype'taki düzenlemedir (birleşik değil): kaydın yeni HLC'si ve Anytype'taki değişme zamanı.
        std::function<void(const QString& anahtar, const QString& hlc, qint64 zaman)> anytypeYazdi;
        std::function<bool()> yazimIzni;
        // A2-37: yazım kapısı kapalıyken (yazimIzni false) çekme (tarama; düzenlemesiz) sürebilir mi. Sürerse Okur'a inecek her
        // şey yerelde uygulanır (Anytype'taki düzenleme, Anytype'ta silinen notun Okur'da silinmesi, Defter'in metinleri);
        // Anytype'a yazılacaklar (kayıt parçası, Okur'daki değişiklik, sürüm ve zemin blokları) yazılmaz: Sonuc::kayitBekliyor,
        // servis kapıyı bekleyen bir tarama işi ekler (o iş sayfayı yeniden okuyup en yeni hâli yazar). Boşsa ya da false ise
        // kapalı kapı çekmeyi keser (eski davranış).
        std::function<bool()> yerelSurebilir;
        // Kapı kapalıyken iki tarafın da değiştiği notta Anytype'ınki Okur'a inerken Okur'un sürümü (düzenleme metni bloklarıyla)
        // saklanır: kapı açılınca notun altına "Önceki sürüm" olarak eklenir (defter_kaydi::oncekiYaz ve notun işi). Boşsa o not
        // kapı açılınca eşitlenir.
        std::function<void(const QString& anahtar, const QString& ad, qint64 zaman, const QJsonArray& bloklar)> oncekiSakla;
        std::function<qint64()> saat;   // ms; boşsa şimdi
        QString cihaz;                  // bu cihazın HLC kimliği
        QString cihazAdi;
        SayfaYazici::YerelDefter defter;   // SayfaYazici'nın "yetim" ve "duzen"i (yalnız okunur), "notyazim"
    };
    static Baglam depoBaglami(Depo& depo, Hlc& hlc);   // oku/yaz/sil/anytypeYazdi/cihaz

    // Tek notun düzenlenmesi (`not_yaz`); metin: Defter'in düzenleme metni. Not Okur'da silinmişse (mezar ya da boş
    // metin) metin boştur. metin yoksa (nullopt) düzenleme metni bilinmiyor ama kaydı bu cihaz yazdı, biçimli hâli
    // beklenmez: kaydın bugünkü metni tarama gibi (satır farkıyla, biçimi bozmadan) ama BEKLEME_MS beklemeden yazılır.
    // Defter'de düzenleme sürerken başka yoldan gelmiş ve kullanıcının yazdığıyla değişmiş hâl: Okur kaydında artık yoktur,
    // not yazılmadan önce altına "Önceki sürüm" bloğu olarak eklenir (aynısı duruyorsa eklenmez).
    struct OncekiSurum {
        QString ad;
        qint64 zaman = 0;
        QJsonArray bloklar;
    };
    // Okur'un notun altına yazdığı sürüm bloğu, geri okunan hâliyle (Defter gösterir, P25).
    struct SurumBlogu {
        QString baslik;   // "Önceki sürüm · <cihaz> · <tarih>" (düz metin)
        QString metin;    // altındaki satırların düzenleme metni
        bool operator==(const SurumBlogu&) const = default;
    };
    struct Duzenleme {
        QString anahtar;
        std::optional<QString> metin;
        QList<OncekiSurum> oncekiler = {};
    };
    struct Sonuc {
        QStringList degisen;       // not.note'u Anytype'tan yazılan ya da silinen notlar
        bool sayfaYaz = false;     // bölümler ya da eksik notlar için kitap sayfası yeniden yazılmalı
        bool devamVar = false;     // iş bütçesi doldu: aynı iş bir kez daha
        bool sayfadaYok = false;   // düzenlenen not sayfada yok: SayfaYazici eklemeli
        bool yeniSurum = false;    // kayıt daha yeni bir Okur'un; dokunulmadı
        bool oncekilerEklendi = false;   // Duzenleme::oncekiler sayfada
        // Taramada (düzenleme yok): kayıtta olup Okur'da silinmiş ya da yazısı boşaltılmış notlar. Blokları yalnız kendi
        // işleri (`not_yaz` {metin: ""}) siler; servis o işi ekler.
        QStringList silinenler;
        // Sayfadaki notların şimdiki düzenleme metni (nullopt: gösterilemiyor, salt okunur) ve metni sayfada olan bölümler.
        // Yalnız iş bütünüyle bittiyse dolu.
        QHash<QString, std::optional<QString>> metinler;
        // `metinler`deki notların sayfada duran, Okur'un yazdığı sürüm blokları (sayfa sırasıyla; yoksa boş liste).
        QHash<QString, QList<SurumBlogu>> surumler;
        QSet<int> sayfadakiler;
        // A2-37: yazım kapısı kapalıydı (Baglam::yerelSurebilir): Okur'a inenler uygulandı, Anytype'a yazılacaklar (kayıt parçası
        // dahil) kapıyı bekliyor.
        bool kayitBekliyor = false;
    };
    explicit NotEsitleyici(Baglam baglam) : b_(std::move(baglam)) {}
    // duzenleme yoksa sayfadaki bütün notlar taranır (`kitap_cek`). Hatada false; biten notların izi
    // defterde ve Okur kaydında durur, sonraki iş kaldığı yerden sürer.
    bool esitle(SayfaHedefi& hedef, const std::optional<Duzenleme>& duzenleme, Sonuc* sonuc, QString* hata);

private:
    Baglam b_;
};

}  // namespace kelam::anytype
