#pragma once

// Kayıt düzeyinde eşitleme döngüsü (Android EsitlemeMotoru.kt'nin masaüstü karşılığı). Yalnız veri iş parçacığında
// (Depo'nun iş parçacığı) kullanılır; ağ çağrıları eşzamanlıdır ve hiçbir Depo işleminin içinde yapılmaz.
//
// Döngü (dongu):
//  1. esitleme.onay != "1" → Atlandi; kapanış işareti (esitleme.kapaniyor) varsa onay hiçbir yoldan
//     kendiliğinden yenilenmez → Kapandi. Kimlik denetimi çağıranındır (kimlik yoksa dongu çağrılmaz).
//  2. desteklenmiyor 24 saatten yeniyse → Desteklenmiyor (ağa çıkılmaz).
//  3. ÖNCE ÇEK (Ruling 5b, her döngüde): imleçten (yoksa 0'dan) `more` bitene dek; her sayfanın blobları işlem
//     dışında indirilir, sayfa tek işlemde ve her kayıt kendi kayıt noktasında uygulanır (bozuk kayıt yalnız
//     kendini düşürür, esitleme.dusen++). İmleç yoktu ve hiç kayıt gelmediyse (boş sunucu) bütün silinmemiş
//     kayıtlar kendi HLC'leriyle giden'e dökülür (K8). Bekleyen yazımı olmayan kaydın (mezar dahil) buradakinden eski
//     uzak sürümü, kaydın sunucuda olduğu bilinmiyorsa (seq 0) onu ezmez; buradaki kendi HLC'siyle giden'e girer (A2-51).
//     Baştan çekme bütün sıraları sıfırlar: kural her kayda işler, karar çekmenin sonundadır. İmleçten çekmede baştan
//     çekmede görülmemiş ya da gönderilemeyip düşmüş (A2-52) kayda işler. `kitaplarim` bunun dışındadır (onu
//     yalnız sunucu yazar).
//  4. PUSH: giden → kayit'tan belge; yerel denetimi geçmeyen düşer; bloblar belgeden önce yüklenir; ≤500/≤4 MB
//     paketler; kabul → gonderildi (HLC değişmediyse); ret → kazanan pull'daki gibi uygulanır.
//  5. Her yanıtın epoch'u kayıtlıdan farklıysa: epoch yazılır, imleç silinir, döngü biter (sonraki döngü 3'ü
//     baştan yapar).
//  6. son = saat(), desteklenmiyor ve alan_doldu silinir → Tamam. hlc.son her durumda yazılır (yalnız büyür).
//
// `kitap` uygulaması (K7): yerelde bekleyen yazım var ve yerel HLC büyükse yerelYaz(kitapBirlestir(yerel, uzak),
// yerel HLC) — isFavorite/rafta uzaktan, konum yerelden; diğer durumlarda (3'teki eski sürüm dışında)
// Depo::uzaktanUygula. İstisna (Ruling
// 8a, inceleme 1): bekleyen yazım yalnız son okumaysa (KitapYazici::SON_OKUMA_TABANI) ve uzak kayıt onun tabanından
// yeniyse uzak belge (konum dahil) alınır, lastReadTime ikisinin büyüğü olur.
//
// `not` (8c düzeltme turu 1, tasarım §7.9): genel LWW'den önce bekleyen yerel yazım korunur. Yerelde gönderilmeyi
// bekleyen yazım ve uzak kayıt ikisi de notun metnini değiştirmişse (taban: IsaretYazici::NOT_TABANI, yazımın neyin
// üstüne yapıldığı) metin sessizce ezilmez: bir taraf yalnız tabanın sonuna eklemişse (son satırı uzatmış olabilir) ya da
// yeni olan öbürünü zaten taşıyorsa birleşir (birleşik belge taze HLC'yle yerelde yazılır, gider); değilse yeni olan
// geçer (uzak kayıt tabanın sürümünden de eskiyse hiç birleşmez: sunucu geridedir, NOT_TABANI_HLC), eskinin metni
// anytype::defter_kaydi::oncekiYaz ile "Önceki sürüm" olarak saklanır (Defter'de işaretten açılır,
// Anytype'a not_yaz işiyle gider). Uzak taraf notu silmiş ya da boşaltmışsa bekleyen metin düzeltmesi kazanır (P34, not
// kaybolmaz; P35: notun son hâliyle aynı metin Önceki sürüm olmaz). Push reddinin kazananı da buradan geçer. Kurallar iki
// istemcinin ortak fikstüründe: app/src/test/resources/anytype/bekleyen_not.json.
//
// `orman_gunu` (masaüstü Orman Task 11; Android OkumaAdAlanlari.ormanGunu): completed = yerel || uzak. Yerel true, uzak
// false ya da silme → yerel kalır ve taze HLC'yle yerelYaz edilir (GERI_GONDER; uygulandı bildirilmez). Uzak true →
// bekleyen yerel yazım düşer, uzak kayıt uygulanır. Diğer durumlar Depo::uzaktanUygula. Push reddinin kazananı da
// aynı kuraldan geçer. Başlangıç gününden (OrmanGunleri ormanBaslangicindanOnce) önceki günün uzak yazımı yok sayılır ve
// karşılığında silme gönderilmez (eski sürümlü cihazla karşılıklı gönderme döngüsü olmaz), silmesi uygulanır; kasadan da
// (geriKoy) dönmez.
//
// İlk tam çekme (esitleme.ilk_cekme): bir döngünün çekmesi `more` bitene dek (epoch değişmeden) tamamlanınca yazılır;
// gün kaydı ve rapor ancak bundan sonra (VeriServisi::ormanHazir). İmleçle birlikte silinir; yerelOnayiKapat da siler.
//
// Sözlük ad alanları (sozcuk, sozcuk_bakis, sozcuk_notu, madde_acilis, tdv_gizli, kelime_rengi, kelime_tekrar,
// kelime_solma; Android EsitlemeMotoru ile aynı):
//  - Her çekme sayfası (sozlukOnceligi(ns), seq) sırasıyla uygulanır (açılış/gizli ve sözlük dışı 0, sözcük 1,
//    bakış/not 2): ebeveyn sözcük aynı sayfadaki çocuklarından önce yazılır, sözcük silmesinin kademesi önce gelir.
//  - Kayıt SozlukAdAlanlari::uygula(k, yerelBekliyor = giden satırı var) ile birleşir. GeriGonder: birleşik belge
//    taze HLC'yle yerelYaz edilir (Android tazeIsaretle), sonraki gönderimde gider. Beklet (ebeveyni gelmemiş çocuk
//    ham yazılır, okuma modelinde görünmez) ve Uygulandi bildirilir; Yoksay bildirilmez ve düşen sayılmaz.
//  - Push reddinde kazanan (Android kazananiBenimse): giden satırının HLC'si gönderilenle aynıysa satır silinir ve
//    kazanan yerelBekliyor=false ile birleşir (GeriGonder → yeniden gider); kayıt uçuştayken yeniden yazıldıysa
//    kazanan uygulanmaz, yeni yazım sonraki döngüde çekilen kazananla birleşerek gider.
//  - K8 dökümü SozlukAdAlanlari::dokulur'dan geçer: öbür cihazın madde_acilis payı (G-sayaçta masaüstü yalnız
//    kendi payını yazar/gönderir/döker) ve ebeveyni canlı olmayan bakış/not dökülmez.
//
// Hata eşlemesi: index'li 400/413 bad_*|too_large|hlc_future → o değişiklik düşer, kalan yeniden; body_too_large →
// paket ikiye bölünür (tek değişiklikte düşer); sync_quota → alan_doldu = saat(), AlanDoldu; 403
// sync_consent_required → hesapDurumu(): kayıtlı epoch yok ya da aynı → onay(true) ve döngü bir kez yeniden;
// farklı → kapanış (başka cihazda kapandı); 401 → KimlikReddedildi (yerel veri kalır); 404 → desteklenmiyor;
// AgHatasi ve SQLite hatası → Tekrar.

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/kitaplarim/KitapKenari.h"
#include "cekirdek/sozluk/SozlukAdAlanlari.h"

#include <QMetaType>
#include <QSet>

#include <functional>
#include <optional>

namespace kelam {

enum class DonguSonucu { Tamam, Atlandi, Desteklenmiyor, Kapandi, Tekrar, KimlikReddedildi, AlanDoldu };

struct EsitlemeDurumu {
    bool acik = false;                 // onay verilmiş ve kapanış yok (kimlik VeriServisi'nde eklenir)
    std::optional<qint64> son;         // son başarılı döngü (ms)
    bool desteklenmiyor = false, baskaCihazdaKapandi = false, alanDoldu = false, calisiyor = false;
    int bekleyen = 0;                  // giden satırı
    // Açık eşitlemede bu motorun ömründe (oturumda) başarıyla biten bir çekme var: sunucunun kayıtları görüldü,
    // "yalnız bu cihazda" işaretleri kondu. Kapanış, hesap ya da epoch değişimi düşürür; önceki oturumunki sayılmaz.
    bool cekmeBitti = false;
    bool operator==(const EsitlemeDurumu&) const = default;
};

// Eski hesabın kayıtları saklanamadı (diskte yer yok, yazılamıyor): hesap değişmedi, hiçbir kayıt silinmedi.
class SaklamaHatasi : public DepoHatasi {
public:
    using DepoHatasi::DepoHatasi;
};

// Hesap değişince ekranlardan kalkıp saklanacak (A2-48), sunucuda olduğu bilinmeyen not ve yer imleri. kanitsiz: sayı kesin değil (bütün notlar),
// sunucuda kopyaları olmayabilir.
struct SilinecekNotlar {
    int sayi = 0;
    bool kanitsiz = false;
    bool operator==(const SilinecekNotlar&) const = default;
};

namespace esitleme_durum {
inline const QString ONAY = QStringLiteral("esitleme.onay");
inline const QString IMLEC = QStringLiteral("esitleme.imlec");
inline const QString EPOCH = QStringLiteral("esitleme.epoch");
inline const QString HESAP = QStringLiteral("esitleme.hesap");
inline const QString SON = QStringLiteral("esitleme.son");
inline const QString DESTEKLENMIYOR = QStringLiteral("esitleme.desteklenmiyor");
inline const QString BASKA_CIHAZDA_KAPANDI = QStringLiteral("esitleme.baska_cihazda_kapandi");
inline const QString KAPANIYOR = QStringLiteral("esitleme.kapaniyor");
inline const QString ALAN_DOLDU = QStringLiteral("esitleme.alan_doldu");
inline const QString DUSEN = QStringLiteral("esitleme.dusen");
// Bu hesapla ilk tam çekme bitti (masaüstü Orman Task 11): çekme `more` bitene dek bir kez tamamlanınca "1". İmleçle
// birlikte silinir (kapanış, epoch değişimi), onay yerelde kapanınca da (Çıkış, 401, yerel ret): o arada sunucuda
// değişen günleri bilmeyiz. Hesap değişince esitleme.* ile gider.
inline const QString ILK_CEKME = QStringLiteral("esitleme.ilk_cekme");
// K26: yokken giden kuyruğunda olmayan her canlı not ve yer imi sunucudadır. Kuyruğun ya da sunucudaki kopyaların
// kaybolduğu her yol işareti aynı işlemde koyar; tam döküm (dok) ve hesap değişimi (esitleme.* silinir) kaldırır.
inline const QString NOT_KANITSIZ = QStringLiteral("esitleme.not_kanitsiz");
// "1": kayıtların sırasına (seq) güvenilmez, hesap değişince hepsi bilinmeyen olarak saklanır (soruda sayılmaz); işareti
// bilmeyen sürümde kapatılmış depo. "0": kanıt kayıt kayıttır. Sunucuda görülen ya da sunucunun kabul ettiği ve burada
// değişmemiş her kaydın sırası var; sırası olmayan ve kuyrukta olmayan kayıt bilinmeyendir. Sunucudaki kopyalar silinince
// (her cihazda kapatma, epoch değişimi; kim kapatırsa kapatsın) de "0" kalır (A2A-42): sırası olan kayıt hesap dönünce baştan
// çekmenin kararını bekler, öbür cihazda silinen dirilmez; sunucuda yoksa yine gider. Yokken imleç ve NOT_KANITSIZ geçerlidir.
inline const QString KAYIT_KANITSIZ = QStringLiteral("esitleme.kayit_kanitsiz");
// notIsaretiniKur bir kez koştu ("esitleme." önekinde değil: hesap değişince silinmez).
inline const QString NOT_ISARETI_KURULDU = QStringLiteral("not_isareti.kuruldu");
// Eklenen kitap (`kitaplarim`) başına: son baştan çekmede sunucu bu kaydı vermedi (onay geri çekilip açıldı, sunucu
// yedekten döndü) ya da eldeki kayıttan eski bir mezarını verdi (yedekten döndü). Kayıt silinmez; kitap "yalnız bu
// cihazda"dır (KitaplarimKaydi::yalnizBurada). Hesap değişip dönünce de böyledir (kitaplariGeriKoy). Kayıt yeniden gelince,
// daha yeni mezarı gelince ve hesap değişince kalkar;
// hiçbir yere gönderilmez.
inline const QString YALNIZ_BURADA_ONEKI = QStringLiteral("esitleme.yalniz_burada.");
inline const QString HLC_SON = QStringLiteral("hlc.son");
inline const QString BLOB_ONEKI = QStringLiteral("blob.");
} // namespace esitleme_durum

class EsitlemeMotoru {
public:
    static constexpr qint64 GUN_MS = 86400000;
    static constexpr int SAYFA_SINIRI = 1000;

    EsitlemeMotoru(Depo& depo, Hlc& hlc, BlobDeposu& bloblar, std::function<qint64()> saat);

    DonguSonucu dongu(EsitlemeSunucusu& sunucu);

    // Onay yalnız buradan yazılır: kapanış işaretleri kalkar, esitleme.onay = "1", sonra sunucuya bildirilir
    // (epoch yazılır). Ağ/sunucu hatasında yerel onay kalır (sonraki döngü 403'te kendisi yeniler) ve sonuç
    // Tekrar / Desteklenmiyor / KimlikReddedildi olur; başarıda Tamam.
    DonguSonucu onayVer(EsitlemeSunucusu& sunucu);
    // Sunucuda onay(false) (bütün eşitleme verisi silinir, her cihazda kapanır), sonra yerel kapanış (tek işlem:
    // imleç, epoch, blob. işaretleri silinir; onay "0"; kapanış işareti). Sunucu hatasında yerel durum değişmez
    // (Tekrar / KimlikReddedildi); başarıda Kapandi. Yerel kayıtlar, giden ve tabanlar kalır (A2-51): açılınca yarışırlar.
    // NOT_KANITSIZ istekten önce konur, yalnız kesin rette (4xx, 404 dışında) ve bu istek koyduysa kalkar (K28).
    DonguSonucu onayiGeriAl(EsitlemeSunucusu& sunucu);
    // Bağlan: kayıtlı esitleme.hesap başka bir kullanıcıysa tek işlemde önceki hesabın bütün kayıtları saklanır (A2-48, A2-49),
    // yerel hesap verisi (kayit, giden, esitleme.*, blob.*) silinir, Anytype kurulumu sahibine göre değişir
    // (anytype::hesap_bagi), `kullanici`nın saklanan kayıtları geri konur; sonra esitleme.hesap = kullanici. true: önceki
    // hesabın verisi kalktı. Saklanamazsa SaklamaHatasi: hiçbir şey değişmez.
    // Geri konanlardan sunucuda olduğu bilinmeyenler kuyruğa girer. Bilinenler kuyruğa girmez, saklanan satırları durur; kararı
    // baştan ve sonuna dek süren ilk çekme verir (donguIc): görülen (canlı ya da mezar) düşer, görülmeyen ya da sunucuda daha
    // eski sürümü kalan kendi HLC'siyle kuyruğa girer.
    bool hesabaBaglanildi(const QString& kullanici);
    // hesabaBaglanildi'nin saklamasını önceden yapar (bağlantı bilgisi değişmeden): yazılamıyorsa SaklamaHatasi. Hesap sonra
    // değişmezse saklananlariGeriKoy çağrılır.
    void degisimeHazirla(const QString& kullanici);
    // Etkin hesabın saklanan kayıtları kaldıysa depoya döner (yarım kalmış değişim, arada koşmuş eski sürüm); açılışta ve baştan
    // çekmeden önce de çağrılır. Depodaki daha yeniyse o kalır. SQL hatasında DepoHatasi.
    void saklananlariGeriKoy();
    // Kaydı kasada duran eklenen kitaplar ve şimdiki hesap: paketlerinin yerini KitapServisi buna göre düzeltir.
    KitapKenari kitapKenari() const;
    // Hesap değişirse saklanacak notlar (kitap notu, vurgu, yer imi, kelime notu; her kitaptan): işaret
    // (esitleme.not_kanitsiz) yokken yalnız gönderilmemiş olanlar, varken hepsi. Bekleyen silmeler sayılmaz. SQL
    // hatasında DepoHatasi.
    SilinecekNotlar silinecekNotlar() const;
    // Açılışta: işareti bilmeyen sürüm "Şimdi değil"de ya da kapanışta kuyruğu işaretsiz boşaltmış olabilir: kuyrukta
    // olmayan not var ve imleç yok ya da notun sunucu sırası hiç gelmemiş. Depo başına bir kez bakılır. İmleç varken
    // denetim bu motorun ilk başarılı çekmesinden sonraya (gönderimden önce) kalır: eski sürümün son döngüde gönderdiği
    // notun sırası o çekmeyle gelir, yanlış alarm olmaz (K28 minor). O arada silinecekNotlar eski kuralla sayar
    // (fazla sayım, güvenli yön). SQL hatasında DepoHatasi.
    void notIsaretiniKur();
    // 401 (geçerli token) ve Çıkış: yalnız yerel onay "0" olur ve ilk tam çekme işareti silinir (tek işlem); imleç,
    // giden ve hesap kaydı kalır. Aynı hesaba yeniden bağlanınca sunucu onayı ancak okur yeniden onaylayınca
    // (onayVer) yenilenir — aynı epoch'taki 403 yolu onu sessizce yenileyemez (döngü onaysız Atlandi döner). SQL
    // hatasında DepoHatasi.
    void yerelOnayiKapat();
    // Task 11 "Şimdi değil" (eşitleme onayına hayır): YALNIZ YEREL ret — sunucuya dokunulmaz (onayiGeriAl'in
    // aksine sunucu verisi silinmez). yerelOnayiKapat gibi: giden, tabanlar ve imleç kalır (A2-50), onay açılana dek hiçbir
    // şey gönderilmez; açılınca bekleyen yazımlar kendi HLC'leriyle yarışır. giden kayıt başına tek satırdır, sınırsız
    // büyümez. SQL hatasında DepoHatasi.
    void onayiYereldeReddet();

    EsitlemeDurumu durum() const;
    // esitleme.ilk_cekme var (gün kaydının ve raporun ön koşulu; onay ayrıca denetlenir). SQL hatasında DepoHatasi.
    bool ilkCekmeBitti() const;

    // Uzaktan uygulanan her kayıt (işlem kalıcılaştıktan sonra).
    void uygulandiginda(std::function<void(const QString& ns, const QString& key)> f) { uygulandi_ = std::move(f); }

private:
    struct Dongu;
    struct Hazir;
    DonguSonucu calistir(EsitlemeSunucusu& sunucu, bool onayYenilendi);
    void donguIc(Dongu& d);
    DonguSonucu hataEsle(const SunucuHatasi& h, EsitlemeSunucusu& sunucu, bool onayYenilendi);
    void cek(Dongu& d);
    void dok();
    void gonder(Dongu& d);
    void paketGonder(Dongu& d, const QList<Hazir>& paket);
    void bol(Dongu& d, const QList<Hazir>& paket);
    void dusur(const Hazir& h, const QString& kod);
    void tabanTemizle(const QString& ns, const QString& key);
    bool blobYukle(Dongu& d, const QString& sha);
    void bloblariIndir(Dongu& d, const QList<UzakKayit>& kayitlar);
    // Bir uzak kaydı kendi kayıt noktasında uygular; false: bozuk ya da uygulanamadı (dusen sayılır).
    // kazanan: push reddinin kazananı (giden satırı çağıranca silindi; sözlükte yerelBekliyor = false).
    bool kayitUygula(const UzakKayit& k, QList<std::pair<QString, QString>>& uygulananlar, bool kazanan = false);
    void kazananiUygula(const Hazir& h, const UzakKayit& kazanan);
    // `not` kaydında bekleyen yerel yazım ile uzak kayıt ikisi de metni değiştirmişse (8c düzeltme turu 1, §7.9). Dönen:
    // kayıt uygulandıktan sonra taze HLC'yle yerelde yazılacak birleşik belge. Birleşmezse eski olanın metni "Önceki
    // sürüm" olarak saklanır (saklandi = true).
    std::optional<QJsonObject> bekleyenNotuKoru(const UzakKayit& k, bool& saklandi);
    // orman_gunu VEYA kuralı (kayıt noktasının içinde); true: yerel kayıt uzaktan değişti.
    bool ormanGunuUygula(const UzakKayit& k);
    bool epochGozle(Dongu& d, qint64 epoch);
    bool kapat(bool baskaCihazda);
    void dusenArtir(int n = 1);
    // İşlemin içinden, imleç silinmeden çağrılır. Sunucudaki kopyalar kayboldu: cihazda not varsa NOT_KANITSIZ konur; kayıtların
    // kendi kanıtı (sırası) kalır.
    void kopyalarSilindi();
    // notIsaretiniKur'un koşulu ve denetimi (tek işlem; işaret ve "kuruldu" birlikte yazılır).
    bool notIsaretiGerekli() const;
    void notIsaretiDenetimi();
    // Kayıtların sırasına güvenilmez (KAYIT_KANITSIZ): hesap değişirse hepsi bilinmeyen saklanır.
    bool hepsiKanitsiz() const;
    void sakla(const QString& kullanici);
    void geriKoy(const QString& kullanici);
    // Hesap değişiminin işleminde (A3-28): sunucuda kopyası olduğu bilinmeyen eklenen kitapların kayıtları `kullanici`nın
    // kasasına konur / kasadan "yalnız bu cihazda" diye geri gelir. Bilinen: hesabın hâlâ açık oturumunda, bu
    // süreçte bir çekme bitti, eşitleme o zamandan beri kapanmadı (imleç duruyor) ve kitap işaretli değil; dönüşte yeniden iner.
    void kitaplariSakla(const QString& kullanici);
    void kitaplariGeriKoy(const QString& kullanici);
    // Buradaki kayıt (mezar dahil) uzaktakinden yeni, bekleyen yazımı yok ve sunucuda olduğu bilinmiyor (seq 0; baştan çekme
    // başlarken hepsi öyledir): uzaktaki onu ezmez (A2-51), eskisiniKarsila.
    bool eskiSurumMu(const UzakKayit& k) const;
    // İşlemin içinde: buradaki kendi HLC'siyle kuyruğa girer, eskisinden yalnız eskisindenAlinir olan alınır. Sunucu yine
    // reddederse kayıt düşer; imleç geçtiğinden yeni bir uzak sürüm gelene dek denenmez (A2-52).
    void eskisiniKarsila(const UzakKayit& k, QList<std::pair<QString, QString>>& uygulananlar);
    // Eski sürümden yine de alınacak bir şey var mı: farklı not metni ("Önceki sürüm"), sözlük ve okunan bölüm birleşmesi,
    // tamamlanmış orman günü. Öbür kayıtlar ve burada silinmişler olduğu gibi kalır.
    static bool eskisindenAlinir(const UzakKayit& k, const Kayit& yerel);
    // Baştan çekmenin karar vereceği, sunucuda olduğu bilinen saklananlar (ns, key).
    QSet<QPair<QString, QString>> kararBekleyenler() const;
    // Son işlemin içinde: çekmede görülmeyenler kendi HLC'leriyle kuyruğa girer, bekleyen karar kalmaz.
    void gorulmeyenleriKuyrugaAl(const QSet<QPair<QString, QString>>& gorulmeyen);
    // Gönderilemeyen değişiklik: kuyruktaki satırı siler, aynı işlemde yalnız o kaydı bilinmeyen yapar (canlı bir notsa
    // NOT_KANITSIZ da).
    void gonderilmedenSil(const Hazir& h);
    void bildir(const QList<std::pair<QString, QString>>& uygulananlar);

    Depo& depo_;
    Hlc& hlc_;
    BlobDeposu& bloblar_;
    std::function<qint64()> saat_;
    std::function<void(const QString&, const QString&)> uygulandi_;
    SozlukAdAlanlari sozluk_{depo_, hlc_.cihaz()};
    // Yalnız ILK_CEKME ile (durum().cekmeBitti) ya da imleçle (kitaplariSakla) birlikte geçerli.
    bool oturumdaCekildi_ = false;
    bool notIsaretiBekliyor_ = false;   // notIsaretiniKur imleç varken ertelendi
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::EsitlemeDurumu)
