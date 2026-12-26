#pragma once

// Anytype ile konuşan her şey burada, "kelam-anytype" iş parçacığında (AnytypeVekili kurar; SozlukServisi gibi).
// Motor yaşam döngüsü (başlat, hesap aç/gir, çökünce yeniden başlat, kapat), "Kitaplar" alanı + Kitap türü +
// özellikler (idempotent: önce aranır, yoksa oluşturulur), kalıcı iş kuyruğu ve sırlar (ifade, API anahtarı).
//
// Tek iş parçacığı, tek iş: AnytypeIstemcisi çağrıları iç içe QEventLoop'ta bekler; bu sırada kuyruklu yuvalar
// (isEkle, cikis, zamanlayıcı) yeniden girebilir. `mesgul_` bir iş ya da kurulum sürerken ikinci bir işin
// başlamasını engeller; ertelenebilir istekler (cikis, kapat, motor çöktü) işin bitiminde yapılır.
//
// Kuyruk: Depo durum anahtarları `anytype.kuyruk.<12 haneli sıra>` (JSON {tur, anahtar, veri}); aynı tür+anahtar
// birleşir (son veri geçer; çalışan işe birleşilmez). İşleyici false dönerse iş kuyrukta kalır, bekleme 1, 5, 30,
// 120 sn (tavan 120); kitap sayfası daha yeni bir Okur'unsa 6 saat (yeni veri gelince hemen). Kuyruk yalnız motor
// Hazir iken işlenir.
//
// Tek cihazda açık (tasarım §5.5): motor Hazir olunca oturum nesnesi hazırlanır (OturumNesnesi) ve OturumDenetcisi
// ~5 sn'de bir (bekleyen cihazda 2 sn) çalışır; nabız 30 sn'de bir yazılır. Uzun bir iş dizisi sırasında da işler
// arasında çalışır (nabız 2 dk susmasın). Kaydetmeyen kipte (başka cihazda canlı oturum) kuyruk işlenmez: iki yazıcı
// olmaz. Kapanış istenince (Kapatiliyor) KAPANIS_UYARI_MS boyunca kuyruk sürer, sonra oturum bırakılır ve
// kapanisHazir() yayılır.
//
// Başka cihazda açılmış hesapta "Kitaplar" alanı görünmüyorsa hesabın ilk eşitlemesi beklenir (alaniBekle): servis Hazir'dır
// ama kuyruk işlenmez; eşitleme bitince alan hâlâ yoksa açılır. Beklemenin başı kalıcıdır (anytype.alan.bekleme); alanTavanMs
// dolunca alanDurumu "bulunamadı" der, kullanıcı "Yeniden bak" (alaniYenidenAra) ya da onayıyla "Yeni alan aç" (yeniAlanAc)
// seçebilir; bekleme arkada sürer (P30). Beklemeden yalnız hesabın açıldığı anda açılır; yarım kalan açma kalıcı kayıtla
// (anytype.alan.acma) bilinir ve kendiliğinden yinelenmez; saklanan alan listeden düştüyse de yenisi yalnız onayla açılır.
// Alan aşamasındaki geçici hata girişi düşürmez, yoklamada sınırlı sayıda yeniden denenir. Bu cihazın açmadığı bir alanda
// Okur'un özellikleri ya da Kitap türü eksikse, alan üç kez eşitlenmiş okunmadan açılmaz (öbür cihazınkiler inince yeni iç
// anahtarla ikinci kopya doğmasın). Birden çok "Kitaplar"
// varsa kimliği küçük olan, hiç yoksa adı değişmiş saklanan alan kullanılır; seçilen alan saklanandan farklıysa alana bağlı
// durum anahtarları silinir ve ilk aktarım yeniden yapılır (Defter kaydı, önceki sürümler ve kuyruk kalır).
//
// Kelime şeması (Kelime türü, kelime ve Lügat özellikleri; C3) kitap şemasından ayrı denetlenir: eksikse ve alanda tam şema
// görülmemişse (anytype.sema.surum < 2) yalnız alan bu oturumda bu cihazda açıldıysa ya da art arda üç kez eşitlenmiş
// okunduysa açılır ("eşitlendi" kısayolu sayılmaz). Beklerken alan hazırdır, kitap işleri koşar; kelime işleri bekler.
//
// Okuma şeması (Aşama 3, C8): `okur_durum` (Durum; select, seçenekleri Okunuyor ve Bitti) ayrı denetlenir. Alanda yoksa ve
// anytype.sema.surum < 3 ise kelime şemasının bekleme kuralıyla açılır; AÇILIŞ YALNIZ yazabilir() İKEN yapılır (K3: kapı ve
// tek cihaz kuralı; alan hazırlığının "şema açılışı" istisnası buraya uzanmaz). Özellik var ama iki seçenekten biri yoksa
// (kullanıcı silmiş, adını değiştirmiş) şema hazır sayılmaz, seçenek oluşturulmaz (K5): motor tutmadığı seçenek adını
// reddeder ve Durum'la aynı istekteki bütün özellik yazımı düşerdi. Hazır değilken sayfalar Durum'suz yazılır
// (KitapVerisi::durumYazilir); hiçbir iş beklemez. Hazır olunca Durum, Kitap türüne op kanalıyla eklenir (K4; hata sayfa
// yazımını durdurmaz); ekleme alan başına bir kez yapılır (anytype.sema.durum-turde), kullanıcı Durum'u türün öne
// çıkanlarından sonradan kaldırırsa yeniden eklenmez.
//
// Durum anahtarları (Depo): anytype.hesap, anytype.alan, anytype.alan.acma, anytype.alan.bekleme,
// anytype.alan.hesap (araya başka hesap girdiyse alanın sahibi), anytype.tur.kitap, anytype.tur.kelime,
// anytype.sema.surum (1 kitap, 2 kitap+kelime, 3 kitap+kelime+okuma), anytype.ozellik.<anahtar>, anytype.oturum.nesne,
// anytype.lugat(.gorunum.*, .engel). Hesaptan çıkışta anytype.kubbealti.* (yerel Kubbealtı önbelleği) kalır.
// Sırlar (SirDeposu): anytype-ifadesi, anytype-api-anahtari. Günlüğe, hata metnine, sinyallere (yeniIfade dışında)
// sır yazılmaz. Anahtar zinciri yoksa ifade diske hiç yazılmaz, yalnız bu oturumda bellekte durur (P46, tasarım §2;
// BellekteTutanSirDeposu): sonraki açılışta kullanıcı 12 kelimeyi yeniden girer.

#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "arayuz/AnytypeEsitleyici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/MotorMesajlari.h"
#include "cekirdek/anytype/OturumDenetcisi.h"
#include "cekirdek/anytype/OturumNesnesi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/SirDeposu.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace kelam {

class Hlc;
class HerkulAnlamlari;
class HerkulAnlamDeposu;

enum class AnytypeDurumu { Kurulmamis, Baslatiliyor, Hazir, Esitleniyor, Hata };

// Sayfa işi başına kitap metni işlem birimi; SayfaYazici::VARSAYILAN_BLOK_BUTCESI ile aynı (cpp'de static_assert;
// SayfaYazici.h ve Külliyat modelleri buraya taşınmasın diye ayrı).
inline constexpr int SAYFA_BLOK_BUTCESI = 1500;

// Kitap sayfası işinin türü (anahtar: bookId).
inline const QString KITAP_SAYFASI_ISI = QStringLiteral("kitap_sayfasi");
// Kitap sayfasındaki notların iki yönlü eşitlenmesi (NotEsitleyici); anahtar: bookId.
inline const QString KITAP_CEK_ISI = QStringLiteral("kitap_cek");
// Tek notun yazımı; anahtar: not anahtarı (syncId), veri: {"metin": Defter'in düzenleme metni, "kitap": bookId}. `not`
// kaydı yazıldıktan SONRA eklenir. Not (ya da yazısı) Okur'da silindiyse metin boştur; kayıt bütünüyle silindiyse "kitap" şart.
// "metin" hiç yoksa düzenleme metni bilinmiyordur (kaydı başka bir pencere yazdı): kaydın metni satır farkıyla, beklemeden
// yazılır.
inline const QString NOT_YAZ_ISI = QStringLiteral("not_yaz");
// Çift sayfa birleştirme (R15, CiftBirlestirici); anahtar "kitap:<bookId>", "kelime:<anahtar>" (Görev 5) ya da "lugat"
// (LugatKoleksiyonu). Kitap/kelime işlerini ciftleriTara, Lügat işini lugatHazirla ekler.
inline const QString CIFT_BIRLESTIR_ISI = QStringLiteral("cift_birlestir");
// Kelime sayfası yazımı ve notlarının çekilmesi (anahtar: katlanmış anahtar; işleyiciler Görev 5 ve 7). Kelime şeması hazır
// değilken (C3) kelime işleri deneme sayılmadan bekler, kitap işleri sürer.
// R1-m5: kelimeVerisiniDoldur kuyruğu bu adla okur (A2-41): tek sabit (KelimeDurumlari.h).
inline const QString& KELIME_SAYFASI_ISI = anytype::kelime_durum::KELIME_ISI;
inline const QString KELIME_CEK_ISI = QStringLiteral("kelime_cek");
// A2-37: yazım kapısı kapalıyken çekme Okur'a inecekleri yerelde uyguladı, Anytype'a yazılacakları (kayıt parçası, Okur'daki
// değişiklik, sürüm blokları) bıraktı: kapıyı bekleyen tarama (kitap_kaydi → kitap_cek'in işleyicisi; kelime_kaydi →
// kelime_cek'inki). Kapı açılınca sayfayı yeniden okur, en yeni hâli yazar (arada gelen çekmeyle çelişmez). Anahtar çekmeninki;
// kullanıcının değişikliği sayılmaz (gösterge sayısı, çıkış beklemesi).
inline const QString KITAP_KAYDI_ISI = QStringLiteral("kitap_kaydi");
inline const QString KELIME_KAYDI_ISI = QStringLiteral("kelime_kaydi");

struct AnytypeIsi {
    QString tur;
    QString anahtar;
    QJsonObject veri;
};

class AnytypeServisi : public QObject {
    Q_OBJECT

public:
    // Okur sunucusunun bu açılıştaki ilk çekmesi (yazma kapısının (c) koşulu; okurCekmesiAyarla).
    enum OkurCekmesi { OkurCekmesiBekleniyor = 0, OkurCekmesiBitti = 1, OkurSunucusuUlasilamiyor = 2 };
    // R1-m1: kelime işi art arda bu kadar başarısız olunca (ya da bekletilince) kuyruk kaydı "tukendi" işaretlenir:
    // kelimeVerisiniDoldur onu bilinmeyen saymaz (iş yine yeniden denenir). m-c: deneme sayısı yetmez, ilk başarısızlıktan
    // bu yana en az KELIME_TUKENME_MS geçmiş olmalı (birkaç saniyelik geçici motor hatası kelimeyi tüketmez).
    static constexpr int KELIME_TUKENME_DENEMESI = 3;
    static constexpr qint64 KELIME_TUKENME_MS = 120000;

public:
    using SirFabrikasi = std::function<std::unique_ptr<SirDeposu>(const QString& veriDizini)>;
    // false → iş kuyrukta kalır; *hata (isteğe bağlı) yalnız günlüğe (sır içermemeli).
    using Isleyici = std::function<bool(anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata)>;

    // Sır deposu servisten uzun yaşar: Okur hesabı değişip servis yeniden kurulurken anahtar zinciri yoksa ifade yalnız
    // bellektedir (P46), önceki hesabınki kaybolmasın. Aynı anda tek servis kullanır.
    using SirYuvasi = std::shared_ptr<BellekteTutanSirDeposu>;

    struct Ayar {
        QString veriDizini;                              // <veriDizini>/kelam.sqlite (Depo), motorDizini (motor)
        std::shared_ptr<SirYuvasi> sirYuvasi;            // boşsa servis kendi deposunu kurar
        QString motorYolu;                               // boşsa anytype::motorYolu()
        anytype::AgKipi ag = agKipiOrtamdan();           // uygulamada Varsayilan; KELAM_ANYTYPE_AG=yerel → YalnizYerel
        SirFabrikasi sirFabrikasi;                       // servisin iş parçacığında çağrılır
        bool otomatikBaslat = true;                      // baslat()'ta kayıtlı ifade varsa motoru açıp girer
        int motorHazirSn = 30;
        bool oturumAcik = oturumOrtamdan();               // KELAM_OTURUM_KAPI=0 → oturum denetimi yok (yalnız sınamalar)
        QString cihaz;                                   // boşsa Hlc cihaz kimliği (durum cihaz.kurulum)
        QString cihazAdi;                                // boşsa anytype::defter_kaydi::cihazAdi (hesabın ya da makinenin adı)
        qint64 acilis = 0;                               // boşsa şimdi (ms)
        int kapanisUyariMs = int(anytype::OturumKilidi::KAPANIS_UYARI_MS);
        int oturumAraligiMs = 0;                         // >0 ise tik aralığı bunun (yalnız sınamalar)
        int sayfaBlokButcesi = SAYFA_BLOK_BUTCESI;   // sayfa işi başına kitap metni işlem birimi
        bool kendiliginden = true;   // AnytypeEsitleyici: değişiklikler, çekme ve ilk aktarım (kapalısı yalnız sınamalar)
        int esitlemeErtelemeMs = 3000;
        int cekmeAraligiMs = 60'000;
        qint64 okumaKismaMs = AnytypeEsitleyici::OKUMA_KISMA_MS;
        // İlk aktarımdan önce alanın ilk eşitlemesi (bu cihazda açılmamış hesap, ağda): yoklama aralığı ve kullanıcıya
        // "eşitlenemedi" denmeden önceki süre.
        int alanYoklamaMs = 5000;
        int alanTavanMs = 5 * 60'000;
        // Bulunan alanın verisi bu kadar sürede inmezse kullanıcıya söylenir (aktarimBeklemesi 3); beklenmeye devam edilir.
        int alanInmediMs = 60'000;
        // Düşen alan açma isteğinden sonra alanın listede aranma süresi: motor yanıtladıysa / yanıtsız kaldıysa (motor işi bir
        // dakikaya dek sürdürür).
        int alanAcmaYanitliMs = 15'000;
        int alanAcmaYanitsizMs = 90'000;
        // Herkul anlam dizininin önbellek dosyası; boşsa Kaynaklar::onbellekDizini()/HERKUL_ANLAM_DOSYASI.
        QString herkulOnbellegi;
        // Yazma kapısı (A2-28 R1): Okur sunucusunun bu açılıştaki ilk çekmesi beklenir (okurCekmesiAyarla). Ürün AnytypeVekili'den
        // hep true kurar; false (yalnız sınamalar) bu koşulu sağlanmış sayar.
        bool okurCekmesiBekle = false;
        // Anytype'ın bu açılıştaki ilk tam eşitlemesinin yoklama aralığı (yazma kapısı).
        int kapiYoklamaMs = 1000;
        // Hesabın açılma sınırları. İlk giriş: hesap bu bilgisayarda hiç açılmadı ya da kelimeleri okur girdi (ağdan iner).
        int ilkGirisMs = 10 * 60'000;
        int hesapOlusturmaMs = 3 * 60'000;
        int hesapAcmaMs = 30'000;
        int ifadeYoklamaMs = 5000;   // yazılamayan 12 kelime (izin penceresi açık) bu arayla yeniden yazılır
    };
    static bool oturumOrtamdan();
    // Kurulum adımı düşünce kullanıcıya giden Türkçe cümle (ayrıntı yalnız günlüğe; minor m1). Giriş'te motorun BAD_INPUT'u
    // yanlış ifade sayılır.
    enum class Asama { Motor, Olusturma, Giris, Alan };
    static QString kullaniciHatasi(Asama asama, const QString& ayrinti);
    static anytype::AgKipi agKipiOrtamdan();

    // Motor çalışma dizini; her Okur hesabının kendisinin (`ek`: anytype::hesap_bagi::ek).
    static QString motorDizini(const QString& veriDizini, const QString& ek = {});

    explicit AnytypeServisi(Ayar ayar, QObject* ebeveyn = nullptr);
    ~AnytypeServisi() override;

    // İşleyici kaydı (her iş türü için bir tane; iş parçacığından bağımsız çağrılabilir). Kayıttan sonra bekleyen
    // işler hemen yeniden denenir.
    void isleyiciEkle(const QString& tur, Isleyici isleyici);

    // Kapanış isteği (herhangi bir iş parçacığından): yeni iş başlamaz.
    void kapanisIste() { kapaniyor_ = true; }

    // İşleyicilerin okuyabileceği (servis iş parçacığında): "Kitaplar" alanı ve Kitap türü kimlikleri.
    QString alanKimligi() const { return alan_; }
    // Kitap türünün JSON API anahtarı (`okur_kitap`; liste uçları tür kimliği vermez, API anahtarla da adresler).
    QString kitapTuruAnahtari() const { return kitapTuru_; }
    // Kelime şeması bu alanda hazır mı (C3); değilse kelime işleri bekler.
    bool kelimeSemasiHazir() const { return kelimeSemasiHazir_; }
    // Okuma şeması (okur_durum ve seçenekleri) bu alanda hazır mı (C8); değilse kitap sayfaları Durum'suz yazılır.
    bool okumaSemasiHazir() const { return okumaSemasiHazir_; }
    // Sınama: okuma şemasını hazır / hazır değil sayar (alan hazırlığı yapılmadan; yoklama başlatmaz).
    void sinamaOkumaSemasi(bool hazir) { okumaSemasiHazir_ = hazir; }
    AnytypeDurumu durum() const { return durum_; }

    // 12 kelimelik ifade kullanıcıca onaylandı mı (AnytypeVekili::ifadeOnaylandi; herhangi bir iş parçacığından):
    // onaylanana dek kurulum bitmemiştir, kendiliğinden hiçbir iş eklenmez.
    void onayAyarla(bool onaylandi);

    // Herkul anlam dizini (C5): kelime_sayfasi işleyicisi al() boşken isiErtele(5'000) ile döner. kapat() durdurur.
    HerkulAnlamDeposu& herkulAnlamDeposu() { return *herkul_; }

    // Kuyruk uzunluğu (sınama/tanılama; servis iş parçacığında).
    int kuyrukBoyu() const { return int(kuyruk_.size()); }

public slots:
    // Depoyu ve sırları açar, kuyruğu yükler; kayıtlı ifade varsa (otomatikBaslat) motoru açıp girer.
    void baslat();
    void girisYap(QString ifade);
    void hesapOlustur();
    // Kayıtlı ifadeyle yeniden dener (Hata durumundan). Okur istedi: reddedilmiş anahtar zinciri izni yeniden sorulur.
    void yenidenDene();
    // Bekleme ekranının "Geri"si: süren giriş ya da hesap oluşturma kesilir, motor durur; hata gösterilmez. Hesap açıldıysa
    // bir şey yapmaz. Daha gösterilmemiş yeni hesabın kelimeleri saklanmaz.
    void kurulumuBirak();
    // Motoru durdurur; kayıt/kuyruk/ifade kalır. Bittiğinde kapatildi() yayılır.
    void kapat();
    // Anytype hesabını bu cihazdan çıkarır: motor durur; ifade, API anahtarı, hesaba bağlı `anytype.` durum anahtarları ve
    // <veriDizini>/anytype/ silinir. Anytype'a henüz gitmemiş olabilecek nota bağlı yerel metinler kalır (I1: Defter'in
    // biçimli notları, "Önceki sürüm"ler, iş kuyruğu; yeniden girişte gönderilir). Arapça yazı tipi seçeneği de kapanır,
    // custom.css'teki Okur bölümü çıkar. Okur hesabına dokunmaz.
    void cikis();
    // Sırdaki ifadeyi yeniIfade ile bir kez daha yayar (kurulum onaylanmadan uygulama kapanmışsa kelimeler yeniden
    // gösterilsin diye). Günlüğe yazılmaz.
    void ifadeyiYenidenYayinla();
    void isEkle(AnytypeIsi is);
    // Kelimenin notu Okur'da yazıldı ya da silindi (A2A-40): arşivde olmayan sayfası varsa işi şimdi eklenir; kelimenin noktası
    // karşılaştırmaya (kısma, süren aktarım, hazır olmayan dizin) dek "Anytype'ta" kalmaz. Karşılaştırma aynı işi üretirse birleşir.
    void kelimeNotuDegisti(const QString& katliAnahtar);
    // `not_yaz` sözleşmesi: önce `not` kaydı, sonra iş; kayıt silinmişse işte "kitap". Uygunsa true ve *kitap.
    static bool notIsiGecerli(const Depo& depo, const AnytypeIsi& is, QString* kitap, QString* neden);
    // Süren işin kalanı. isEkle'den farkı: aynı tür ve anahtarla bekleyen iş varsa o daha yenidir, verisi değişmez.
    void devamEkle(AnytypeIsi is);
    // Kelime sayfasının bağlantıları değişti (K19 yayılımı): kitapların `kitap_sayfasi` işleri. `aktarim` (kelime ilk
    // aktarımının işi) ve aktarım bitmemişse işler eklenmez, kalıcı listeye birikir (A2-24; aktarım sonunda birer iş).
    void kitapYayilimi(const QStringList& kitaplar, bool aktarim);
    // "O cihazı kapat" / "Yine de burada kaydet" (kaydetmeyen kipteki şeritten).
    void kapatmaIste();
    void yineDeKaydet();
    // Okur'un `not`, `yer_imi` ya da `okunan_bolum` kayıtları değişti (AnytypeEsitleyici::kayitlarDegisti).
    void kayitlarDegisti();
    // Yalnız okuma değişti (AnytypeEsitleyici::okumaDegisti) / okuyucu kitabı kapattı ya da pasifleşti (kitapKapandi).
    void okumaDegisti();
    void kitapKapandi(const QString& kitap);
    // Kitabın Anytype sayfasındaki notlar hemen çekilsin (Defter açıldı).
    void kitapCek(const QString& kitap);
    // Kelime sayfasındaki notlar hemen çekilsin (Lügat paneli bir kelimeyle açıldı; Görev 7, K12): `kelime_cek` işi.
    void kelimeCek(const QString& katliAnahtar);
    // "Kitaplar" alanı beklenirken hemen bir yoklama (Ayarlar › Anytype "Yeniden bak"); beklemenin süresi sıfırlanmaz.
    void alaniYenidenAra();
    // Kullanıcı onayladı ("Yeni alan aç"): sıradaki yoklamada liste yeniden okunur; "Kitaplar" varsa o kullanılır, liste
    // okunamazsa ya da görünen bir alan bağlanamıyorsa açılmaz (hata yayılır), yoksa açılır. Yalnız beklerken.
    void yeniAlanAc();
    // Okur'un yazdığı ama motorun ağa henüz yüklemediği nesne sayısı (alanın `GET /v2/spaces/{id}/sync` yanıtındaki
    // pending_object_count; K41, P48): yuklenmemisDegisti yayılır. "Hesaptan çık" penceresi açılırken sorulur: çıkışta motor
    // dizini silinir, yüklenmemiş içerik onunla giderdi. İş sürüyorsa (istemci meşgul) iş bitince yoklanır.
    void yuklenmemisiYokla();
    // `anytype.cift.*` durumlarından birleştirme işleri ve uyarılar (C10): açılışta ve her kitap_sayfasi / kelime_sayfasi /
    // cift_birlestir işinden sonra. Kuyrukta aynı iş varsa eklenmez (ertelenen iş beklemesini korur).
    void ciftleriTara();
    // Bilgisayardaki Okur hesabı değişmiş olabilir (VeriVekili::hesapDegisti): kurulum hâlâ onun mu; değilse
    // hesapUyusmadi yayılır ve bu servis artık hiçbir şey yazmaz, çekmez.
    void hesabiDenetle();
    // Yazma kapısının (c) koşulu: Okur sunucusunun bu açılıştaki ilk çekmesi (VeriVekili::sunucuCekmesiDegisti).
    void okurCekmesiAyarla(int durum);
    // "Hesaptan çık" penceresinin "Gönderilene dek bekle"si (P48): kapı açıkken kuyruk boşalıp motorun yüklenmemiş nesnesi
    // kalmayınca çıkılır; kapı kapalıyken (çevrimdışı, eşitleniyor) çıkılmaz, bekleme sürer. cikisBeklemesiniBirak: "Vazgeç".
    // Hesap ya da "Kitaplar" alanı açılamıyorsa (cikisEngelli; A2A-38) bekleme sonuç vermez: servis bırakır (kalan -1), sonradan
    // açılsa da kendiliğinden çıkmaz.
    void cikisIcinBekle();
    void cikisBeklemesiniBirak();
    // Ayarlar › Anytype "Arapçayı Anytype'ta da Herkul hattıyla göster" (Aşama 3 Ek §5): bu bilgisayardaki Anytype
    // uygulamasının custom.css'ine Okur bölümü yazılır ya da çıkarılır. Motordan ve hesaptan bağımsızdır; seçenek bilgisayara
    // aittir (durum anahtarı `anytype.` önekinin dışında: Okur hesabı değişince yerinde kalır). Dosya yazılamazsa ya da açarken
    // Anytype yoksa seçenek değişmez, hata() yayılır. Her çağrıdan sonra arapcaYaziTipiDurumu.
    void arapcaYaziTipiAyarla(bool acik);
    // Anytype uygulaması yeniden aranır; seçenek açıksa bölüm tazelenir (aynıysa dosyaya dokunulmaz). baslat()'ta ve Ayarlar ›
    // Anytype gösterilince.
    void arapcaYaziTipiniTazele();

signals:
    // Bu servisin açtığı kurulum artık bilgisayardaki Okur hesabının değil (ya da belirsizken hesap belli oldu); bir kez.
    // Servis yeniden kurulmalı (AnytypeVekili): sahibi baslat()'ta belirlenir.
    void hesapUyusmadi();
    // Kurulum açılamadı (depo ya da sır deposu okunamıyor), yeniden denenecek: kurulu olup olmadığı bilinmiyor.
    void acilamadi(QString neden);
    // baslat()'ta, kuruluDegisti'den önce: kurulumun sahibinin eki (anytype::hesap_bagi::ek; ayar adları için).
    void sahipBelli(QString ek);
    void durumDegisti(AnytypeDurumu durum);
    // hesapOlustur'da, ifade sırda saklandıktan sonra bir kez; ayrıca ifadeyiYenidenYayinla ile istenince.
    void yeniIfade(QString ifade);
    void hata(QString kullaniciMetni);
    void kuruluDegisti(bool kurulu);   // sırda ifade var mı; baslat()'tan sonra ilk kez yayılır
    // İfadenin saklanışı (P46): kalici false ise anahtar zinciri yok, ifade yalnız bu oturumda bellekte (diske yazılmaz).
    // yenidenGirilmeli: hesap bu cihazda kuruluydu ama ifade kaydedilmediği için yok (sonraki açılış): "12 kelimeni yeniden
    // gir". baslat()'ta, kurulu değişince ve çıkışta yayılır.
    void ifadeSaklamasi(bool kalici, bool yenidenGirilmeli);
    void motorSurumuBelli(QString surum);
    void kapatildi();                  // kapat() tamamlandı (iş parçacığı bitirilebilir)
    // Oturum durumu (OturumDenetcisi::Durum sayısı) ya da diğer cihazın adı değişti.
    // devralindi: Kapatılıyor'da oturum başka cihaza geçti (yerel kapı da kapanır).
    void oturumDegisti(int durum, QString baskaCihazAdi, bool devralindi);
    // Oturum kararı verildi (ilk Belirsiz olmayan durum, yayınlananla aynı olsa da; oturum denetimi yoksa açılışta): vekilin
    // soğuk açılış kapısı (AnytypeVekili::oturumKarari). Durum değiştiyse oturumDegisti'den SONRA yayılır.
    void oturumKarariVerildi();
    // Bu cihazdan kapanması istendi (ad: isteyen cihaz); kapanisHazir() KAPANIS_UYARI_MS sonra gelir.
    void kapanmaIstendi(QString cihazAdi);
    // Anytype'tan gelen değişiklik `not` kayıtlarına yazıldı (metin ya da silme): önbellekler yenilenmeli, Okur eşitlemesi
    // haber almalı.
    void notlarDegisti(const QString& kitap, const QStringList& anahtarlar);
    // Anytype'taki kelime notu düzenlemesi `sozcuk_notu` kayıtlarına yazıldı ya da not silindi (Görev 7; C14, K24): sözlük özeti
    // yenilenir, Okur eşitlemesi haber alır (AnytypeVekili → VeriVekili::sozlukDisaridanYazildi).
    void sozlukDisaridanYazildi(const QStringList& notlar);
    // Salt okunur kelime notları (`anytype.kelime.saltokunur.*`; K30): açılışta ve değişince, tam liste.
    void kelimeSaltOkunurlarDegisti(const QStringList& notlar);
    // Defter'in yerel kaydı (anytype::defter_kaydi) sayfadan yenilendi.
    void defterDegisti(const QString& kitap);   // boş: bütün kitaplar (cihaz adı öğrenildi)
    // Uyarı süresi doldu, bekleyen yazımlar bitirildi, oturum bırakıldı: uygulama kapanabilir.
    void kapanisHazir();
    // İlk aktarımın ilerlemesi (kitap); toplam 0: aktarım sürmüyor.
    void aktarimDegisti(int biten, int toplam);
    // Kelime ilk aktarımının ilerlemesi (Görev 8; kitaplarınkinden sonra); toplam 0: sürmüyor.
    void kelimeAktarimDegisti(int biten, int toplam);
    // İlk aktarım alanın (alan görünmüyorsa hesabın) ilk eşitlemesini bekliyor: 0 beklemiyor, 1 bekliyor, 2 tavan doldu
    // (beklemeyi sürdürür), 3 "Kitaplar" bulundu ama verisi bu cihaza inmiyor (beklemeyi sürdürür).
    void aktarimBeklemesi(int durum);
    // "Kitaplar" alanı (P30). sorun: 0 yok; 1 süre doldu, alan bulunamadı ("Yeniden bak", "Yeni alan aç"); 2 süre doldu ve
    // görünen bir alan çevrimdışı ya da bağlanıyor (liste okunamadı da): yalnız "Yeniden bak". ikiAlan: hesapta birden çok
    // "Kitaplar" alanı var, Okur birini kullanıyor.
    void alanDurumu(int sorun, bool ikiAlan);
    // Anytype'ın ağ durumu: alanın eşitleme durumu "offline" (oturum denetiminin tikinde okunur; P32).
    void cevrimdisiDegisti(bool cevrimdisi);
    // Gönderilmeyi bekleyen değişiklik sayısı (kitap_cek ve uzun bekletilenler dışındaki kuyruk işleri) ve son başarılı eşitleme anı (epoch ms;
    // 0: bu açılışta yok). Değişince yayılır (P32).
    // guncellemeBekleyen: sayfası daha yeni bir Okur'un kaydını taşıdığı için uzun bekletilen iş (I3; gösterge "Okur'u
    // güncelle" der, "eşitli" demez).
    void bekleyenDegisti(int bekleyen, qint64 sonEsitleme, int guncellemeBekleyen);
    // Kelime şemasını (alanın eşitlenmesini) bekleyen kelime işleri: bekleyenDegisti'de ve çıkış beklemesinde sayılmaz (kapı açık
    // olsa da gidemez), ama gösterge "eşitli" demesin (C-I2).
    void bekleyenKelimeDegisti(int bekleyen);
    // yuklenmemisiYokla'nın sonucu (okunamazsa 0).
    void yuklenmemisDegisti(int yuklenmemis);
    // Birleştirilemeyen çift sayfalar: satır başına bir uyarı ("“<başlık>” için ikinci bir sayfa birleştirilemedi…").
    void ciftUyarilariDegisti(QStringList uyarilar);
    // Kelime sayfası işinin durumu (Görev 9, K11): tur KELIME_SAYFASI_ISI, anahtar katlı anahtar; durum doğrudan EsitlemeNoktasi
    // adlarıyla: "esitleniyor" (iş kuyrukta ya da çalışıyor ve GostergeSuzgeci::GECIKME_MS'i aştı; kısa yazım duyurulmaz,
    // §7.11), "esitli" (yazıldı), "bagliDegil" (başarısız; iş kuyrukta kalır, yeniden denenir), "" (yazıldı ama sayfa yok:
    // kullanıcı arşivlemiş), "bekliyor" (A2-36: iş kuyrukta ama Anytype'a yazılamıyor — çevrimdışı, başka cihaz kaydediyor,
    // alanın ilk eşitlemesi; değişikliği Anytype'a gitmedi).
    void isDurumu(const QString& tur, const QString& anahtar, const QString& durum);
    // Açılışta ve alan değişince kelime durumlarının tam listesi: sayfası olan (arşivlenmemiş) kelimeler "esitli"; kuyrukta
    // bekleyenler "esitleniyor" ya da (yazılamıyorsa) "bekliyor".
    void kelimeDurumlari(const QVariantMap& durumlar);
    // I5 / düzeltme 2 (I-1): kelime şeması alanın eşitlenmesini alanTavanMs'den uzun bekliyor (true) ya da bekleme bitti (false).
    // Hata değil, bilgi durumu (Ayarlar bilgi satırı gösterir).
    void kelimeBeklemesiDegisti(bool bekliyor);
    // Yazma kapısı (A2-22/A2-28/A2-31 R1): 0 açık; kapalıysa nedeni 1 çevrimdışı, 2 Anytype'ın bu açılıştaki ilk eşitlemesi
    // bitmedi, 3 Okur sunucusunun ilk çekmesi bitmedi (öncelik bu sırayla; 4–6: kapiNedeni). Değişince ve baslat()'ta yayılır.
    void yazmaKapisiDegisti(int neden);
    // Çıkış beklemesi (cikisIcinBekle): bekliyor ve kalan (gönderilmemiş değişiklik + motorun yüklenmemiş nesnesi; bilinmiyorsa
    // -1). Bekleme bitince (çıkıldı ya da bırakıldı) bekliyor false.
    void cikisBeklemesiDegisti(bool bekliyor, int kalan);
    // Arapça yazı tipi seçeneği: acik; uygulama "yok" (Anytype bulunamadı) | "hazir" | "cssKapali" (Anytype'ta "Apply custom
    // CSS" kapalı); hata: son denemenin nedeni (boş: başarılı). Seçenek değişirken hata() bundan sonra, aynı metinle gelir.
    void arapcaYaziTipiDurumu(bool acik, const QString& uygulama, const QString& hata);

public:   // yalnız sınamalar
    // Motorsuz: istemci kurulmaz, durum Hazir olur (kuyruk işlenir).
    void sinamaHazirYap();
    // Motorsuz: hesaba girilmiş (ya da hesap açılmış) sayılır, JSON API sahte sunucudadır; alan hazırlama gerçek yoldan gider.
    void sinamaHesapAc(const QUrl& api, const QString& hesapId, bool yeniHesap);
    qint64 sinamaMotorPid() const;
    // Hesabın durumu ve "Kitaplar" alanının sorunu (0 yok; alanDurumu) motorsuz verilir.
    void sinamaDurum(AnytypeDurumu d) { durumAyarla(d); }
    void sinamaAlanDurumu(int sorun) { alanDurumuYay(sorun, false); }
    // Hesap kurulumunda alan hazırlama adımını hataya zorlar (kurulum yarıda kalma sınaması).
    void sinamaAlaniBozdur(bool b) { alanBozuk_ = b; }
    int sinamaYenidenBaslatmaSayisi() const { return int(yenidenBaslatmalar_.size()); }
    const anytype::OturumDenetcisi* sinamaDenetci() const { return denetci_.get(); }
    int sinamaSayfaIsiSayisi() const { return sayfaIsiSayisi_; }
    // İstemcinin bu açılışta ürettiği uygulama bağlantısı (API anahtarı) sayısı; istemci yoksa -1.
    int sinamaUygulamaBaglantisi() const { return istemci_ ? istemci_->uygulamaBaglantisiSayisi() : -1; }
    // Motorsuz çekme sınaması: sayfa listesini (hafif sorgu) bu verir.
    void sinamaSayfalar(std::function<QList<AnytypeEsitleyici::SayfaBilgisi>()> f) { sinamaSayfalar_ = std::move(f); }
    // Motorsuz kelime çekme sınaması: Kelime sayfalarının listesi (nesne, değişme).
    void sinamaKelimeSayfalari(std::function<QList<AnytypeEsitleyici::SayfaBilgisi>()> f) { sinamaKelimeSayfalari_ = std::move(f); }
    AnytypeEsitleyici* sinamaEsitleyici() const { return esitleyici_.get(); }
    // Motorsuz: alanın eşitleme durumu (`GET /v2/spaces/{id}/sync` yanıtı) bunu verir. Servis başlamadan verilir.
    void sinamaAlanEsitlemesi(std::function<QJsonObject()> f) { sinamaAlanEsitlemesi_ = std::move(f); }
    // Çalışan işin işleyicisinden: iş uzun bekletilsin (sayfa daha yeni bir Okur'un durumu, PARK_MS).
    void sinamaIsiBeklet() { isiBeklet_ = true; }
    // Yazma kapısının (b) ve (c) koşulları (motorsuz sınama): false verilen koşul yeniden beklenir.
    void sinamaYazmaKapisi(bool anytypeEsitlendi, bool okurCekti);
    // Okur sunucusunun ilk çekmesi (OkurCekmesi), okurCekmesiBekle'den bağımsız.
    void sinamaOkurCekmesi(int durum);
    // Kuyruk, sırasıyla "tür:anahtar" (servis iş parçacığında).
    QStringList sinamaKuyruk() const;
    // Çevrimdışı durumu (motorsuz sınama; üründe oturum tik'i esitlemeDurumu'ndan verir).
    void sinamaCevrimdisi(bool c) { cevrimdisiYay(c); }
    // Kelime şeması alanın eşitlenmesini bekliyor (I5; kelime işleri bekleyen sayılmaz).
    void sinamaKelimeSemaBekliyor(bool b)
    {
        kelimeSemaBekliyor_ = b;
        bekleyenYay();
    }
    // Duvar saati (epoch ms; üründe QDateTime::currentMSecsSinceEpoch): uyku sıçraması sınaması (A2-42).
    void sinamaDuvarSaati(std::function<qint64()> f) { duvarSaati_ = std::move(f); }
    // Motor yeniden başladı (motorsuz sınama): motor durur, aynı sahte istemciyle yeniden "hazır" olunur (A2-42).
    void sinamaMotorYenidenBasladi();
    // m-c: tükenme süresi (sınama kısaltır).
    void sinamaKelimeTukenmeMs(qint64 ms) { kelimeTukenmeMs_ = ms; }
    // Kelime durumlarının tam listesi yeniden yayılır (kelimeDurumlari; üründe açılışta ve alan değişince).
    void sinamaKelimeDurumlariniYay() { kelimeDurumlariniYay(); }
    // Son ciftleriTara'nın uyarıları (servis iş parçacığında okunur).
    QStringList ciftUyarilari() const { return ciftUyarilari_; }
    // Motor art arda çöktü, servis vazgeçti (yenidenBaslat'ın sınırı).
    void sinamaVazgec();
    // Kuyruk kaydının yazımını hataya zorlar (depo hatası).
    void sinamaKuyrukYazimiBoz(bool b) { kuyrukYazimiBozuk_ = b; }
    // Motorsuz oturum sınaması: verilen kaynakla denetçi kurulur (kaynak servisten uzun yaşar); ağ "synced" sayılır.
    void sinamaOturumKur(anytype::OturumKaynagi& kaynak, const QString& cihaz, const QString& ad, qint64 acilis);
    // Oturum tik'inin okuduğu alan durumu (sinamaOturumKur'dan sonra; öntanım "synced").
    void sinamaEsitlemeDurumu(const QString& durum) { esitlemeSinama_ = durum; }
    // Bakım turu sayısı (8b m10: kapı kapalıyken çıkış beklemesi boşuna uyanmasın).
    int sinamaBakimSayisi() const { return bakimSayisi_; }
    // Motorsuz (sinamaHazirYap'tan sonra): JSON API sahte sunucuda.
    void sinamaJsonApi(const QUrl& api)
    {
        if (istemci_) istemci_->jsonApiBagla(api, "sinama");
    }
    // A2-7 bekçisi atlanır (cift_birlestir işi hemen koşar).
    void sinamaCiftBekcisiniAtla() { ciftBekcisiAtla_ = true; }
    QString sinamaLugatHazirla(QString* hata, anytype::LugatKoleksiyonu::Hazirlik* sonuc = nullptr)
    {
        return istemci_ ? lugatHazirla(*istemci_, hata, sonuc) : QString();
    }
    // Herkul anlam dizini HerkulAnlamDeposu yerine bundan (nullptr: hazır değil); `uyariMs`: kalıcı bekleme uyarısının eşiği.
    void sinamaHerkul(std::function<std::shared_ptr<const HerkulAnlamlari>()> f, qint64 uyariMs)
    {
        sinamaHerkul_ = std::move(f);
        herkulUyariMs_ = uyariMs;
    }
    // Eşitleyicinin Herkul parmak izi bundan (nullopt: dizin hazır değil); verilmezse HerkulAnlamDeposu'ndan.
    void sinamaHerkulParmakIzi(std::optional<QByteArray> iz)
    {
        sinamaIzVar_ = true;
        sinamaIz_ = std::move(iz);
    }
    // Çalışan işleyici işini erteler (deneme sayılmaz): sınama işleyicileri için.
    void sinamaIsiErtele(qint64 ms) { isiErtele(ms); }
    // Çalışan kitap işini eksik kayıt ertelemesiyle erteler (A2-31 R2; sınama işleyicileri için).
    void sinamaEksikKayitErtele() { eksikKayitErtele(); }
    int sinamaKelimeDizinKurmaSayisi() const;

private:
    struct Is {
        qint64 sira = 0;
        AnytypeIsi is;
        int deneme = 0;
        qint64 sonrakiMs = 0;   // saat_ göre
        bool eksikErtelendi = false;  // kitap işi eksik kayıt yüzünden ertelendi (A2-31 R2; kalıcı değil)
        quint64 eksikNesli = 0;       // R1-m2: ertelendiğindeki kelimeNesli_ (neden değişmediyse yeniden ekleme beklemeyi sıfırlamaz)
        bool eksikAktarimBitti = false;
        // m7 (Android G8 denetimi, dal sonu): bekleme sürerken yeni veri birleşti (ör. çalışan kelime işinin kendi yayılımı);
        // nesil sonra artarsa bekleme o an sıfırlanır (eksikBeklemeleriniYokla). Kalıcı değil.
        bool birlesmeBekliyor = false;
        bool tukendi = false;         // R1-m1: kelime işi denemesi tükendi ya da bekletildi (kayıtta "tukendi"; kalıcı)
        qint64 ilkHataMs = -1;        // m-c: art arda başarısızlıkların ilki (saat_ göre; -1: yok)
    };
    class Mesgul;

    qint64 simdi() const { return saat_.elapsed(); }
    void durumAyarla(AnytypeDurumu d);
    void hataBildir(const QString& metin);
    bool kuruluMu() const { return kurulu_; }
    void kuruluAyarla(bool k);
    void ifadeSaklamasiYay();
    // 12 kelime anahtar zincirine yazılamadı (sir_ bellekte tutuyor): yanıt gelmediyse sonra yeniden denenir, yoksa söylenir.
    void ifadeYazilamadi(SirHatasi neden);
    QString sirOku(const QString& ad);
    bool sirYaz(const QString& ad, const QString& deger);

    // ---- Okur hesabı bağı (anytype::hesap_bagi) ----
    // baslat()'ta: kurulumun sahibi belirlenir, sırları ve motor dizini ona göre adlandırılır. Tamam dışında hiçbir şey yazılmaz,
    // ifade kullanılmaz, motor açılmaz. Bekle: hesap belirsiz (hesabiDenetle yeniden dener). DepoOkunamadi, SirOkunamadi: o an
    // okunamadı ("yok" sayılmaz), yeniden denenir. Tamam'da *neden doluysa kullanıcıya söylenir.
    enum class Acilis { Tamam, Bekle, DepoOkunamadi, SirOkunamadi };
    Acilis sahibiBelirle(QString* neden);
    // Son sirOku/oku boş döndü: sır yok mu, okunamadı mı.
    bool sirOkunamadi() const { return sir_ && sir_->sonHata() != SirHatasi::Yok; }
    QString zincirNedeni() const;
    void acilisiErtele(const QString& neden, bool yenidenDene = true);
    bool zincirReddedildi() const { return sir_ && sir_->sonHata() == SirHatasi::Reddedildi; }   // kendiliğinden sorulmaz
    void yenidenDenemeyiKur();   // artan aralıkla
    void denemeyiSurdur();       // yenidenDene'nin kendisi; zamanlayıcı da çağırır (reddedilen izin yeniden sorulmaz)
    void ifadeOkunamadi();       // kurulu ama ifadesi o an okunamıyor: 12 kelime sorulmaz
    enum class HesapBagi { Uygun, Uyusmuyor, Okunamadi };
    HesapBagi hesapBagi() const;
    // Her istek, iş ve bakım öncesi: kurulum hâlâ bilgisayardaki hesabın mı. Uyuşmuyorsa servis susar (uyusmadi_).
    bool hesapUygun();
    // Kasadan inen kurulum (hesap_bagi::DONUS): hesabın kayıtları Okur sunucusundan bir kez tam indi mi.
    void donusuDenetle();

    void kuyruguYukle();
    QString kuyrukAnahtari(qint64 sira) const;
    void isiYaz(const Is& is);
    void isiSil(qint64 sira);
    void durumKaydet(const QString& anahtar, const QString& deger);
    // A2-30: Okur kaydına (not, sozcuk_notu) başarılı yazımdan sonra Hlc'nin son damgası `hlc.son`'a (yalnız daha büyükse);
    // VeriServisi ayrıca yazılan kaydın HLC'sini gözler (isaretlerDisaridanYazildi / sozlukDisaridanYazildi).
    void hlcSakla(const Hlc& hlc);

    void planla();
    void bakim();
    void isleriSurdur();
    bool yenisiVar(const Is& is) const;
    void zamanlayiciKur();

    std::unique_ptr<anytype::AnytypeIstemcisi> yeniIstemci();   // istek kapısı kurulu (hesapUygun)
    bool motoruBaslat(QString* hata);
    void motoruDurdur();
    void motorDustuIsle(int kod);
    void yenidenBaslat();
    // Kayıtlı ya da verilen ifadeyle oturumu açar; alanı hazırlar; Hazir yapar. ifade boşsa yeni hesap.
    bool oturumKur(const QString& ifade, bool yeniHesap, bool okurGirdi = false);
    // oturumKur'un hesap açıldıktan sonrası: alan, Hazir, oturum nesnesi.
    bool hesapHazir(const QString& hesapId, bool yeniHesap);
    // Adı "Kitaplar" olan alan (yoksa boş) ve isteğe bağlı bütün alanların kimlikleri. false: liste okunamadı.
    // Birden çok "Kitaplar" varsa kimliği küçük olan; hiç yoksa listede duran saklanan alan (adı değişmiş). Listede
    // duran saklanan alan, daha yüklenen (ya da durumu okunamayan) bir başkası için bırakılmaz. *kitaplar: adı "Kitaplar" olan
    // alan sayısı.
    bool kitaplarAlani(QString* alan, QStringList* hepsi, QString* hata, int* kitaplar = nullptr);
    // Bekle: alanda şema eksik ve alan henüz üç kez eşitlenmiş okunmadı (bir sonraki yoklamada yeniden denenir).
    // Yukleniyor: alan bulundu ama verisi bu cihaza inmedi; süresiz beklenir. AcmaDustu: alan açma isteği düştü (öbür
    // hatalardan ayrı: alan yine de açılmış olabilir).
    enum class Hazirlik { Tamam, Bekle, Yukleniyor, Hata, AcmaDustu };
    Hazirlik alaniHazirla(QString alan, QString* hata);
    // Eksik özellik ya da tür bu alanda açılabilir mi: alan bu cihazda açıldı ya da eşitlendiği görüldü, ağsız kip, ya da
    // alan şimdi art arda ALAN_TAMAM_SAYISI kez eşitlenmiş okundu (her çağrı bir yoklama).
    bool semaAcilabilir(const QString& alan);
    // Alan hazırlığının sonucu sayılır. true: yeniden denenmez (geçici hata, 5xx ya da yanıt yok, art arda ALAN_GECICI_DENEMESI
    // kez; öbürleri giriş anında hemen, yoklamada ALAN_HAZIRLIK_DENEMESI kez). Sonucu belirsiz açma sayılmaz: alan süresi
    // dolana dek yalnız listede aranır (alanAcmaBekleMs_).
    bool alanDenemesiBitti(Hazirlik hz, const QString& hata);
    bool alanHatasiylaBitir(const QString& hata);   // oturumu kullanıcı cümlesiyle bitirir; false döner
    qint64 alanDenemeArasi() const;   // art arda hatadan sonraki bekleme: yoklama aralığından başlayıp katlanır
    bool alanSaklaniyor() const;   // bu Anytype hesabının alanı bu cihazda biliniyor (okunamazsa evet)
    // Alan açma kaydı (anytype.alan.acma): istekten ÖNCE yazılır, alan bulununca ya da istek kesin uygulanmadıysa silinir.
    // Varken alan kendiliğinden açılmaz, yalnız kullanıcının "Yeni alan aç" onayıyla: ilk istek açmış olabilir.
    bool alanAcmaKaydet();
    void alanAcmaKaydiniSil();
    void alanAcmaKaydiniOku(const QString& hesapId);   // önceki açılıştan kalan; başka hesabınki silinir
    // Seçilen alan saklanandan farklı: alana bağlı durum anahtarları aynı işlemde silinir (sayfadan okunmuş sürümler önceki
    // hâllere çevrilir, o notlara `not_yaz` eklenir), eşitleyici sıfırlanır. false: işlem düştü, hiçbir şey değişmedi.
    bool alanDegisti(const QString& yeni);
    void alanSil(const QString& anahtar);   // tek durum anahtarını siler (hata günlüğe)
    void alanDurumuYay(int sorun, bool ikiAlan);
    void bekleyenYay();
    void cevrimdisiYay(bool cevrimdisi);
    // Başka cihazda açılmış hesapta "Kitaplar" görünmüyor: hesabın ilk eşitlemesi bitmeden yenisi açılmaz (çift alan olmasın).
    void alaniBekle();
    void alanBeklemesiYay(int durum);
    // Beklemenin yayılacak durumu (aktarimBeklemesi): alan ayar_.alanInmediMs'dir yükleniyorsa 3 (bu cihazın açtığı alan başka
    // cihazdan inmez, onda söylenmez), yoksa 1 ya da 2 (uzun).
    int beklemeDurumu(Hazirlik hz, bool uzun);
    // Alanın eşitleme okuması; alınamazsa boş. Verisi inmemiş alanın bekleyen nesnesi de yoktur, motor onu "synced" gösterir:
    // yüklenirken "syncing" okunur. Şema, ilk aktarım, yazma kapısı ve çıkış denetimleri hep buradan geçer.
    QJsonObject alanEsitlemesi(const QString& alan);
    QJsonArray sayfalar(const QString& yol, QString* hata, bool tamKimlik = false);
    void oturumuBasarisizBitir(const QString& metin);
    bool bekleyenVar() const { return cikisBekliyor_ || kapatBekliyor_ || dustu_; }
    void cikisIc();
    void kapatIc();
    bool arapcaYaziTipiAcik() const;

    // ---- tek cihazda açık (§5.5) ----
    bool oturumVadesiGeldi() const
    {
        return oturumAcik() && oturumVar_ && (denetci_ || oturumYeniden_) && simdi() >= sonrakiOturumMs_;
    }
    bool oturumAcik() const { return ayar_.oturumAcik; }
    // Oturum Anytype'a yazmaya izin veriyor mu: oturum denetimi açıkken yalnız denetçi Serbest ("kaydeden") ya da kapanış
    // uyarısında oturum hâlâ bizdeyse; Belirsiz'de (denetçi yok / ilk başarılı tik'e dek) hayır. Uyarı süresi dolunca yeni iş
    // alınmaz (kapanisDoldu_). Eşitleyici yalnız buna bakar: kapı kapalıyken de değişiklikleri kuyruğa koyar (bekleyen görünür).
    bool oturumYazabilir() const
    {
        return !uyusmadi_ && !donusBekliyor_ && !alanBekleniyor_ && (!oturumAcik() || (denetci_ && !kapanisSuresiDoldu() && denetci_->anytypeYazabilir()));
    }
    // Anytype'a yazılır mı (kuyruktaki her iş, işin içindeki her yazım izni, kelime şeması, çift birleştirme bekçisi): oturum
    // izni ve yazma kapısı (A2-22/A2-28/A2-31 R1): çevrimiçi, bu açılışta Anytype'ın ilk tam eşitlemesi bitti, Okur sunucusunun
    // ilk çekmesi bitti. Kapalıyken işler kuyrukta bekler (kalıcı), açılınca sırayla gider.
    bool yazabilir() const { return oturumYazabilir() && kapiNedeni() == 0; }
    // 0 açık; 1 çevrimdışı, 2 Anytype'ın ilk eşitlemesi, 3 Okur'un ilk çekmesi sürüyor, 4 Okur sunucusuna ulaşılamıyor (ilk
    // çekme ağ hatasıyla bitmedi), 5 Anytype eşitleme hatası veriyor (m2: "error"; depolama sınırı, uyumsuz ağ sürümü), 6 hesap
    // bu bilgisayara döndü ama Okur eşitlemesi kapalı: kayıtları inemez, boş depodan vurguları silinmesin (öncelikli)
    // (yazmaKapisiDegisti).
    int kapiNedeni() const
    {
        return donusBekliyor_ && okurEsitlemesiKapali_ ? 6
            : cevrimdisi_ ? 1
            : !anytypeEsitlendi_ ? (anytypeHatasi_ ? 5 : 2)
            : donusBekliyor_ || okurCekmesi_ == OkurCekmesiBekleniyor ? 3
            : okurCekmesi_ == OkurSunucusuUlasilamiyor ? 4
                                                        : 0;
    }
    // A2-35: Anytype'tan çekme (kitap_cek, kelime_cek) Okur sunucusunu beklemez; çevrimiçi ve Anytype'ın ilk eşitlemesi yeter
    // (bayat motor sayfasından yanlış "silinmiş" çıkarımı olmasın). Çekmenin Anytype'a yazımları yine yazabilir()'e sorar.
    bool cekebilir() const { return oturumYazabilir() && !cevrimdisi_ && anytypeEsitlendi_; }
    static bool cekmeIsi(const QString& tur);
    bool isAcik(const QString& tur) const { return cekmeIsi(tur) ? cekebilir() : yazabilir(); }
    void kapiYay();
    // Bu açılışta Anytype'ın ilk tam eşitlemesi: alan art arda ALAN_TAMAM_SAYISI kez "synced" ve bekleyen nesne 0 okunmalı
    // (ağsız alan hemen). Okuma ağ durumunu da verir (çevrimdışı).
    void anytypeEsitlemesiniYokla();
    // A2-42 (A2-22'nin amacı: "eşitleme bitene kadar beklesin"): Anytype koşulu çevrimdışından dönüşte, motor durunca ve uyku
    // sonrası yeniden beklenir; kapı yine art arda ALAN_TAMAM_SAYISI "synced + bekleyen 0" okumasıyla açılır.
    void anytypeKosulunuYenidenKur(const char* neden);
    // Dal sonu m-b: oturum tik'inin okuduğu alan durumu "error" mı (kapı açıkken de izlenir).
    void anytypeHatasiGozle(bool hata);
    void duvarSaatiniDenetle();
    bool anytypeYoklanabilir() const
    {
        return !anytypeEsitlendi_ && (sinamaAlanEsitlemesi_ || (istemci_ && !alan_.isEmpty() && !alanBekleniyor_));
    }
    // Çıkış beklemesi (cikisIcinBekle): kalan hesaplanır, yayılır; kapı açık, kuyruk boş ve yüklenmemiş nesne yoksa çıkılır.
    void cikisBeklemesiniIsle();
    // Beklemek sonuç vermez: hesap ya da alan açılamıyor (A2A-38), Okur eşitlemesi kapalı (kapı 6; yayılmış neden: pencere bilir).
    bool cikisEngelli() const { return durum_ == AnytypeDurumu::Hata || alanSorunu_ > 0 || yayinlananKapi_ == 6; }
    void engelliyseBeklemeyiBirak();
    // m5: gönderilmeyi bekleyen iş sayısı (gösterge, bekleyenYay; çıkış beklemesi, cikisBeklemesiniIsle): çekme ve kayıt
    // işleri, uzun bekletilenler (sayfa daha yeni bir Okur'un) ve kelime şeması beklerken kelime işleri dışında.
    int gonderilecekSayisi() const;
    // Uyarı süresi doldu mu: zamanlayıcı olay döngüsü dönmeden tetiklenemez (iş döngüsü eşzamanlıdır), bu yüzden bitiş
    // anına ayrıca bakılır.
    bool kapanisSuresiDoldu() const { return kapanisDoldu_ || (kapanisBitisMs_ > 0 && simdi() >= kapanisBitisMs_); }
    void oturumuBaslat();
    // Denetçiyi kaynakla kurar; kapanış uyarısı sürüyorsa yeni denetçi Kapatılıyor'da sürer (bayraklar ve bitiş anı
    // sıfırlanmaz). denetciyiKaldir kaldırılan denetçinin kapanış durumunu (sahiplik, isteyen) saklar.
    void denetciKur(anytype::OturumKaynagi& kaynak, const QString& cihaz, const QString& ad, qint64 acilis);
    void denetciyiKaldir();
    bool kapanista() const { return kapanisDoldu_ || kapanisBitisMs_ > 0; }
    void oturumTikIc();
    void oturumuBirak();
    void oturumYayinla(const anytype::OturumDenetcisi::Sonuc& s);
    void kapanisUyarisiBitti();
    // "kitap_sayfasi" işi: anahtar = bookId (SayfaYazici; Depo + ortak külliyat).
    // not: sayfada henüz olmayan düzenlenmiş not (anahtar, düzenleme metni): biçimli eklensin.
    // is.veri AnytypeEsitleyici::ILK taşıyorsa kitabın ilk yazımıdır (ek okunmuş bölümler).
    bool kitapSayfasiYaz(anytype::AnytypeIstemcisi& istemci, const QString& kitap, const AnytypeIsi& devam, QString* hata,
        const std::optional<std::pair<QString, QString>>& not_ = {});
    class Sayfalar;   // SayfaYazici'nın servis bağlamı (cpp'de)
    // Sayfa daha yeni bir Okur'un kaydını taşıyor: iş bekler, kullanıcıya bir kez (anahtar başına) söylenir.
    void guncelleBildir(const QString& anahtar, const QString& metin = anytype::SayfaYazici::GUNCELLE_HATASI);
    // Kelime sayfası işleri (AnytypeKelimeIsleri.cpp, Görev 5). "kelime_sayfasi": Herkul dizini hazır değilse ertelenir
    // (5 sn; herkulUyariMs_ boyunca gelmezse görünür uyarı bir kez), girdi sözlükte yoksa iş biter, Lügat hazırlanır (arşivdeyse
    // ya da açılamadıysa sayfa Lügat'sız yazılır; izinsizse ertelenir), KelimeYazici yazar. "cift_birlestir:kelime:<anahtar>":
    // Lügat hazırken CiftBirlestirici::kelimeBirlestir, ardından kelime_sayfasi {"baglanti":true}.
    bool kelimeSayfasiYaz(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata);
    bool kelimeCiftiBirlestir(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata);
    // "kelime_cek:<anahtar>" (Görev 7): kelimenin sayfası (`anytype.kelime.<anahtar>`) okunur, notlar iki yönlü eşitlenir
    // (KelimeYazici::notlariEsitle); sayfa yoksa ya da "Notlarım" başlığı eksikse kelime_sayfasi eklenir.
    bool kelimeNotlariniCek(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata);
    // Notların Okur tarafı: servisin Depo'su, SozlukYazici (koşullu yazım), yazım kapısı, cihaz adı, kelimenin yerel defteri.
    anytype::KelimeNotBaglami kelimeNotBaglami(Hlc& hlc, const QString& anahtar);
    // Not eşitlemesinin sonucu: Okur'a yazılan notlar için sinyal, salt okunurluk değiştiyse liste yeniden yayılır.
    void kelimeNotSonucunuIsle(const anytype::KelimeNotSonucu& sonuc);
    void kelimeSaltOkunurlariYay();
    anytype::KelimeYazici::Baglam kelimeBaglami(const QString& lugat);
    void herkulBeklemesiniIsle();
    // "kitap_cek" ve "not_yaz" işleri.
    bool notlariEsitle(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata);
    // "cift_birlestir" işi.
    bool ciftBirlestir(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata);
    // Lügat koleksiyonunun kimliği (LugatKoleksiyonu::hazirla; boş: *sonuc Hazir değil). Çift Lügat görülürse cift_birlestir:lugat
    // işi eklenir (engeli aynı fazlalar için tazeyse eklenmez); fazla kalmadıysa engel silinir. Kelime sayfası işleyicisi (Görev 5)
    // çağırır: Arsivde (A2-15) hata değildir, sayfa yazılır, yalnız Lügat'a eklenmez; Izinsiz'de iş ertelenir (isiErtele). Yazım
    // izni (A2-16) her Lügat yazımından önce sorulur. Arşiv durumu değişince ciftUyarilari yeniden yayılır.
    QString lugatHazirla(anytype::AnytypeIstemcisi& istemci, QString* hata, anytype::LugatKoleksiyonu::Hazirlik* sonuc = nullptr);
    // Kelime şeması (C3): eksikse ve açılabiliyorsa özellikler, sonra Kelime türü açılır (R5). Her çağrı en çok bir eşitleme
    // yoklaması yapar. true: hazır. false: bekliyor (*hata boş) ya da açılamadı. `ozellikler`/`turler`: alan hazırlığının az
    // önce okuduğu anahtarlar (verilmezse okunur).
    bool kelimeSemasiniHazirla(const QString& alan, QString* hata, const QSet<QString>* ozellikler = nullptr,
        const QSet<QString>* turler = nullptr);
    // Okuma şeması (C8, K3–K5; dosya başı). Her çağrı en çok bir eşitleme yoklaması yapar. true: hazır. false: bekliyor
    // (*hata boş: kapı kapalı ya da alan eşitlenmedi) ya da açılamadı / seçenekler eksik (*hata dolu).
    bool okumaSemasiniHazirla(const QString& alan, QString* hata, const QSet<QString>* ozellikler = nullptr);
    // Okuma şeması hazır oldu: Durum'suz yazılmış sayfalar (ONEK_DURUMSUZ) bir kez yeniden kuyruğa girer.
    void durumsuzlariKuyrugaAl();
    // Sıradaki okuma şeması yoklamasına kalan süre: beklerken alanYoklamaMs, açılamadıysa üstel.
    qint64 okumaSemaBeklemesi(const QString& hata);
    // I5: C3 beklemesi (bekleme başı kalıcı, alanTavanMs sonra bir kez uyarı).
    void kelimeSemaBeklemesiniIsle();
    void kelimeBeklemesiYay(bool bekliyor);
    // Sıradaki kelime şeması yoklamasına kalan süre: beklerken alanYoklamaMs, açılamadıysa üstel (m2).
    qint64 kelimeSemaBeklemesi(const QString& hata);
    // Kelime işi mi (kelime_sayfasi, kelime_cek, cift_birlestir:kelime:* ve :lugat): kelime şeması hazır değilken koşmaz.
    static bool kelimeIsi(const AnytypeIsi& is);
    bool kelimeAcabilir(const AnytypeIsi& is) const { return kelimeSemasiHazir_ || !kelimeIsi(is); }
    // Kuyrukta kelime şemasını bekleyen iş var mı (yoklama yalnız o zaman).
    bool kelimeSemasiBekleniyor();
    // Çalışan işin işleyicisinden: iş `ms` sonra yeniden denensin; deneme sayılmaz, hata değildir.
    void isiErtele(qint64 ms) { isiErteleMs_ = ms; }
    static constexpr qint64 EKSIK_KAYIT_ERTELEME_MS = 2 * 60'000;   // A2-31 R2
    // Çalışan kitap işi eksik kayıt yüzünden ertelendi: kelime dizini tamlanmadan yeniden eklenmesi beklemesini sıfırlamaz.
    void eksikKayitErtele()
    {
        isiErtele(EKSIK_KAYIT_ERTELEME_MS);
        eksikKayitErtelendi_ = true;
    }
    bool eksikKayitErtelendi_ = false;
    // R1-m2: kelime dizininin "bilinen" kümesini değiştiren olay sayacı (kelime işi bitti, düşürüldü ya da denemesi tükendi).
    quint64 kelimeNesli_ = 0;
    void kelimeIsiTukendi(Is& j);
    void eksikBeklemeleriniYokla();   // m7: kelimeNesli_ arttıktan sonra
    bool kitapEksikErtelendi(const QString& kitap) const;
    bool kelimeAktarimiBitti() const;
    // Görev 9 (K11): kelime sayfası işlerinin isDurumu yayını. kelimeIsiBasladi iş kuyruğa girince (isEkle, kuyruguYukle),
    // kelimeIsiBitti işleyiciden sonra (devam: daha yenisi var ya da ertelendi; iş sürüyor sayılır).
    void kelimeIsiBasladi(const QString& anahtar);
    void kelimeIsiBitti(const QString& anahtar, bool tamam, bool devam);
    void kelimeIsDurumlariniDuyur();
    void kelimeIsSaatiniKur();
    void kelimeDurumlariniYay();
    bool kelimeSayfasiVar(const QString& anahtar) const;
    // Biten not işinden sonra Defter'in yerel kaydı: sayfadaki biçimli metinler, bölümler, eklenen "Önceki sürüm"ler.
    // `yazilan`: Anytype'a giden düzenleme metni; Defter'in bundan yeni bekleyen metni ezilmez.
    void defteriYenile(const QString& kitap, const anytype::NotEsitleyici::Sonuc& sonuc,
        const std::optional<anytype::NotEsitleyici::Duzenleme>& yazilan);
    QString esitlemeDurumu();
    // İlk aktarım alanın ilk eşitlemesini bekliyor (ağda, bu cihazda açılmamış hesap, aktarım başlamamış): sayfa açabilecek
    // işler (kitap_sayfasi, not_yaz) çalışmaz. alanEsitlendi motora sorar; üç ardışık "synced" ve 0 bekleyen nesne.
    bool ilkEsitlemeBekleniyor() const;
    AnytypeEsitleyici::Baglam::Alan alanEsitlendi();
    void esitleyiciKur();

    Ayar ayar_;
    std::unique_ptr<HerkulAnlamDeposu> herkul_;
    std::unique_ptr<AnytypeEsitleyici> esitleyici_;
    std::atomic<bool> onayli_{true};
    std::function<QList<AnytypeEsitleyici::SayfaBilgisi>()> sinamaSayfalar_;
    std::function<QList<AnytypeEsitleyici::SayfaBilgisi>()> sinamaKelimeSayfalari_;
    std::function<QJsonObject()> sinamaAlanEsitlemesi_;
    bool kuyrukYazimiBozuk_ = false;
    int alanTamam_ = 0;   // ardışık "eşitlendi" yoklaması
    // "Kitaplar" alanının bekleniyor olması (alaniBekle); süreler saat_ göre.
    bool alanBekleniyor_ = false;
    int alanBeklemesi_ = 0;        // yayılan aktarimBeklemesi
    int alanHazirlikHatasi_ = 0;   // art arda düşen hazırlık
    QString yuklenenAlan_;         // bulunan ama yüklenen alan ve ilk görüldüğü an (saat_)
    qint64 yuklemeBasiMs_ = 0;
    bool alanAcmaKayitli_ = false;
    qint64 alanAcmaBekleMs_ = 0;   // bu ana dek (saat_) açılmış olabilecek alan listede aranır
    QString alanAcmaHatasi_;       // o istek bu oturumda düştü: süre dolunca alan hâlâ yoksa bununla biter
    qint64 alanBeklemeBasi_ = 0, alanSonrakiMs_ = 0;   // baş: epoch ms (anytype.alan.bekleme)
    QStringList alanKumesi_;       // son yoklamada görünen alanlar
    int alanSorunu_ = 0;           // yayılan alanDurumu
    bool ikiAlan_ = false;
    bool yeniAlanIzni_ = false;    // kullanıcı "Yeni alan aç"ı onayladı (sıradaki yoklama)
    int semaTamam_ = 0;            // eksik şemalı alanın ardışık "eşitlendi" yoklaması
    bool kelimeSemasiHazir_ = false;   // C3: Kelime türü ve kelime/Lügat özellikleri bu alanda var
    int kelimeSemaTamam_ = 0;          // kelime şeması eksik alanın ardışık "eşitlendi" yoklaması
    qint64 kelimeSemaSonrakiMs_ = 0;   // sıradaki kelime şeması yoklaması (saat_ göre)
    bool okumaSemasiHazir_ = false;    // C8: okur_durum ve seçenekleri bu alanda var
    bool okumaSemaYoklanir_ = false;   // alan hazırlığı yapıldı (motorsuz sınama kipinde yoklama yok)
    int okumaSemaTamam_ = 0;           // okur_durum eksik alanın ardışık "eşitlendi" yoklaması
    qint64 okumaSemaSonrakiMs_ = 0;    // sıradaki okuma şeması yoklaması (saat_ göre)
    int okumaSemaHatasi_ = 0;          // art arda açılamama (üstel geri çekilme)
    QString okumaSemaSonHata_;         // günlük yalnız hata değişince
    bool anytypeHatasi_ = false;   // m2: alanın son eşitleme okuması "error" (kapı nedeni 5)
    bool kelimeSemaBekliyor_ = false;  // I5: C3 beklemesinde (alan eşitlenmedi): kelime işleri göstergenin bekleyeninde sayılmaz
    bool kelimeSemaUyarildi_ = false;  // I5: "bekliyor" durumu bu bekleyişte yayıldı
    bool kelimeBeklemesiYayinlanan_ = false;   // son kelimeBeklemesiDegisti değeri
    int kelimeSemaHatasi_ = 0;         // m2: art arda açılamama (üstel geri çekilme)
    QString kelimeSemaSonHata_;        // m2: günlük yalnız hata değişince
    bool ciftBekcisiAtla_ = false;     // yalnız sınama
    QString kelimeAlani_;              // bu oturumda bu cihazda açılan alan (kelime şeması beklemeden açılır)
    bool cevrimdisi_ = false;      // yayılan cevrimdisiDegisti
    // Yazma kapısı (A2-22/A2-28): Anytype'ın tam eşitlemesi bitti (ağsız kipte baştan) ve Okur'un ilk çekmesi bitti
    // (okurCekmesiBekle değilse baştan). Anytype'ınki hesaptan çıkışta ve A2-42 durumlarında (çevrimdışından dönüş, motorun
    // durması, uyku) yeniden beklenir.
    bool anytypeEsitlendi_ = false;
    int okurCekmesi_ = OkurCekmesiBitti;   // OkurCekmesi
    int kapiTamam_ = 0;              // ardışık "eşitlendi" okuması
    std::function<qint64()> duvarSaati_;   // boşsa QDateTime::currentMSecsSinceEpoch (sınama verir)
    std::optional<qint64> duvarFarki_;     // son bakımda duvar saati − saat_ (uyku sıçraması, A2-42)
    // Uyku sayılan sıçrama: NTP'nin olağan küçük düzeltmeleri kapıyı kapatmasın; bir dakikalık kapak kapatması yakalanır.
    static constexpr qint64 UYKU_ESIGI_MS = 60'000;
    qint64 kapiSonrakiMs_ = 0;       // sıradaki yoklama (saat_ göre)
    int yayinlananKapi_ = -1;
    // P48 "Gönderilene dek bekle".
    bool cikisBekleniyor_ = false;
    int cikisKalan_ = -1;            // yayılan kalan
    qint64 cikisSonrakiMs_ = 0;      // sıradaki yüklenmemiş yoklaması (saat_ göre)
    int cikisTamam_ = 0;             // ardışık "eşitlendi + bekleyen 0" okuması (I2: ilk eşitleme kapısıyla aynı kural)
    qint64 sonIsBitisMs_ = -1;       // son işin bittiği an (saat_ göre): çıkış yoklaması ondan en az bir aralık sonra
    // Son çıkış okumasından sonra bir iş bitti: sayaç sıfırlanır (Y-m2). Zaman değil bayrak: iş okumayla aynı milisaniyede
    // bitebilir.
    bool okumadanSonraIsBitti_ = false;
    static constexpr qint64 CIKIS_YOKLAMA_MS = 1000;
    int yayinlananBekleyen_ = -1, yayinlananBekletilen_ = -1, yayinlananKelime_ = 0;
    qint64 sonEsitleme_ = 0, yayinlananSonEsitleme_ = -1;
    std::unique_ptr<Depo> depo_;
    std::optional<QString> sahip_;   // kurulumun sahibi (hesap_bagi etiketi); belirlenemediyse boş
    QString sahipEki_;
    QString nesil_;                  // sahibin belirlendiği andaki hesap_bagi::nesil
    bool uyusmadi_ = true;           // kurulum artık bilgisayardaki hesabın değil (ya da sahibi henüz belirlenmedi)
    bool donusBekliyor_ = false;
    bool okurEsitlemesiKapali_ = false;   // yalnız donusBekliyor_ iken izlenir
    bool acildi_ = false;            // baslat() tamamlandı
    bool ifadeBekleniyor_ = false;   // ifadeOkunamadi
    QTimer* denemeSaati_ = nullptr;
    QTimer* ifadeSaati_ = nullptr;   // ifadeYazilamadi
    int deneme_ = 0;
    static constexpr int DENEME_USTU = 6;   // en uzun aralık: DONUS_YOKLAMA_MS × 2^6 ≈ 5 dk
    static constexpr qint64 DONUS_YOKLAMA_MS = 5000;
    std::shared_ptr<BellekteTutanSirDeposu> sir_;   // anytype-ifadesi anahtar zinciri yoksa yalnız bellekte (P46)
    std::unique_ptr<anytype::AnytypeIstemcisi> istemci_;
    std::unique_ptr<anytype::OturumNesnesi> oturumNesnesi_;
    std::unique_ptr<anytype::OturumDenetcisi> denetci_;
    QElapsedTimer saat_;
    int bakimSayisi_ = 0;   // yalnız sınama
    QTimer* zaman_ = nullptr;
    QTimer* kapanisSaati_ = nullptr;
    qint64 sonrakiOturumMs_ = 0;     // saat_ göre
    qint64 acilisMs_ = 0;            // bu sürecin açılışı (epoch ms)
    int oturumTikSayisi_ = 0;
    qint64 kapanisBitisMs_ = 0;      // saat_ göre: uyarının biteceği an (0: uyarı yok)
    bool kapanisDoldu_ = false;      // kapanış uyarısı bitti: yeni iş alınmaz, yalnız süren iş biter
    bool kapanisSahip_ = false;      // kapanışta kaldırılan denetçi oturumun sahibi miydi (yeniden kurulumda sürer)
    QString kapanisAd_;              // kapanmayı isteyen cihazın adı (yeniden kurulumda sürer)
    QString esitlemeSinama_;         // yalnız sınama: boş değilse esitlemeDurumu() bunu döner
    int yayinlananDurum_ = 0;
    QString yayinlananAd_;
    bool yayinlananDevralindi_ = false;
    bool oturumIlkTik_ = true;
    bool oturumYeniden_ = false;       // oturum nesnesi hazırlanamadı: sonrakiOturumMs_'de yeniden denenir
    bool cihazKapatBekliyor_ = false;     // kapatmaIste, iş sürerken ertelendi
    bool yineDeKaydetBekliyor_ = false;

    QMutex isleyiciKilidi_;
    QHash<QString, Isleyici> isleyiciler_;

    std::deque<Is> kuyruk_;
    qint64 sonSira_ = 0;
    qint64 calisanSira_ = 0;

    AnytypeDurumu durum_ = AnytypeDurumu::Kurulmamis;
    QString alan_, kitapTuru_;   // kitapTuru_ = tür API anahtarı
    bool mesgul_ = false;
    bool dustu_ = false;
    bool cikisBekliyor_ = false;
    bool kurulumBirakildi_ = false;   // kurulumuBirak: süren oturumKur sessizce biter
    bool kurulumKesildi() const { return kapaniyor_ || cikisBekliyor_ || kurulumBirakildi_; }
    bool kapatBekliyor_ = false;
    bool kurulu_ = false;        // sırda ifade var
    bool planlandi_ = false;
    bool alanBozuk_ = false;   // yalnız sınama
    bool oturumVar_ = false;     // motor açık ve hesaba girilmiş (ya da sinamaHazirYap)
    std::atomic<bool> kapaniyor_{false};
    std::deque<qint64> yenidenBaslatmalar_;
    int sayfaIsiSayisi_ = 0;
    QSet<QString> guncelleBildirildi_;   // "Okur'u güncelle" bu oturumda bildirilen kitaplar (her denemede değil)
    bool isiBeklet_ = false;   // çalışan işin işleyicisi: başarısız iş PARK_MS bekler (yeni veri gelince hemen)
    bool yuklenmemisYoklanacak_ = false;   // yuklenmemisiYokla iş sürerken istendi: iş bitince
    qint64 isiErteleMs_ = 0;   // çalışan işin işleyicisi: başarısız iş bu kadar sonra (deneme sayılmadan)
    QStringList ciftUyarilari_;
    anytype::CiftBekcisi ciftBekcisi_;   // A2-7: birleştirme ne zaman başlar (saat_ göre)
    QHash<QString, int> ciftOnarim_;     // kitap → kalanı onarılmayı bekleyen art arda birleştirme denemesi (m7)
    static constexpr int CIFT_ONARIM_SINIRI = 5;
    qint64 herkulBeklemeBasi_ = 0;   // Herkul dizinini bekleyen ilk kelime işi (saat_ göre; 0: beklenmiyor)
    bool herkulUyarildi_ = false;
    qint64 herkulUyariMs_ = 3 * 60'000;
    std::function<std::shared_ptr<const HerkulAnlamlari>()> sinamaHerkul_;
    bool sinamaIzVar_ = false;               // sinamaHerkulParmakIzi verildi
    std::optional<QByteArray> sinamaIz_;
    // m2: kelime işinin Anytype'a yazılabildiği an (çevrimdışı ya da yazma kapısı kapalıyken "esitleniyor" duyurulmaz).
    bool kelimeYazilabilir() const { return yazabilir() && !cevrimdisi_; }
    bool kelimeYazilabilirdi_ = true;
    static constexpr qint64 KELIME_IZLEME_MS = 500;
    qint64 kelimeTukenmeMs_ = KELIME_TUKENME_MS;
    QHash<QString, qint64> kelimeIsBasi_;   // Görev 9: kuyruğa giren kelime_sayfasi işi → ilk giriş anı (saat_ göre)
    QSet<QString> kelimeIsDuyuruldu_;       // "esitleniyor" duyurulmuş olanlar
    QSet<QString> kelimeIsBekliyor_;        // A2-36: "bekliyor" duyurulmuş olanlar (yazılamazken kuyrukta)
    QTimer* kelimeIsSaati_ = nullptr;
};

}  // namespace kelam

Q_DECLARE_METATYPE(kelam::AnytypeDurumu)
