#pragma once

// Okuma planı hesabı (Android herkul/readingplan birebir) ve Plan ekranı türetmeleri:
//   okumaGunu            ReadingDayClock.effectiveReadingDate (19:00 devri)
//   gercekYer            ReadingPositionParser.parse (href → bölüm: konum::hreftenBolum)
//   ulasilabilir         ReadingPositionResolver.reachable
//   bugununGunu          ReadingPlanEvaluator.todayDay
//   degerlendir          ReadingPlanEvaluator.evaluate (kesir: fractionBetween; mesafe: içindeki distance)
//   bugunTamam/Buyume    ReadingForest.isTodayComplete / todayGrowth
//   planGorunumu         Plan ekranı (Global Constraints › Plan ekranı türetmeleri, Metinler)
// Saf işlevler, iş parçacığı güvenli. planGorunumu ve kulliyatSayfaBilgisi külliyat okuyabilir: GUI iş parçacığında
// çağrılmaz (PlanDenetleyici QtConcurrent'ta çağırır).

#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanDosyasi.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

#include <compare>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class Kulliyat;

enum class PlanDurumTuru { Tamam, Suruyor, Geride, Baslamadi };   // COMPLETE, IN_PROGRESS, BEHIND, NOT_STARTED

// ReadingPosition: (bölüm, bölüm metnindeki UTF-16 ofset); önce bölüme, sonra ofsete göre sıralı.
struct OkumaYeri {
    int bolum = 0, ofset = 0;
    auto operator<=>(const OkumaYeri&) const = default;
};

// ReadingPlanStatus: kesir bugünkü dilimin dolgusu [0, 1] (Tamam 1; Geride ve Baslamadi 0).
struct PlanDurumu {
    PlanDurumTuru tur = PlanDurumTuru::Baslamadi;
    double kesir = 0;
    int gerideGun = 0;
    bool operator==(const PlanDurumu&) const = default;
};

constexpr int DEVIR_SAATI = 19;   // ReadingDayClock.ROLLOVER_TIME
// Okuma günü: simdi'nin kendi saatiyle ≥ 19:00 ise ertesi gün, değilse aynı gün.
QDate okumaGunu(const QDateTime& simdi);

// `kitap` belgesinin locatorJson'u → gerçek yer. "type":"lumi_reader_position" → chapterIndex (< 0 ise yok) ve
// characterOffset (yoksa 0); değilse "exact" anahtarı, boş olmayan ve bölüme çözülen href, textPosition ≥ 0 gerekir.
// Boş, bozuk ya da nesne olmayan JSON → yok.
std::optional<OkumaYeri> gercekYer(const QString& konumJson);

// Bir ekranın gösterebileceği en çok karakter (üst sınır; Android ReadingPositionResolver.SCREEN_CHARS ile aynı).
// Okuyucular ilk görünen satırı kaydeder: dibe inen okurun konumu ≥ bölüm uzunluğu − bir ekranlık metin.
// Ölçüm (Task 12 düzeltme turu 1, Dizgici, basılı sayfasız bütün bölümler, en küçük punto 14, satır 1,2, Literata ve
// Herkul Souven, dolu ekranlar): tek sayfa metin kutusu en geniş 972 px; çift sayfa iki 484 px'lik bölme (kitap en çok
// 1180). Pencere yüksekliği 900 / 1440 / 2160 px'te tek sayfa 4 939 / 7 159 / 11 724, çift sayfa 4 805 / 8 013 /
// 13 291 karakter (en çoğu Büyük Cevşen'in son bölümü). Telefon (Android, en küçük yazı 19 × 0,6 = 11,4 sp, satır
// 1,65; 412 dp genişlik, 24 + 24 dp iç boşluk, ~900 dp yükseklik) ~45 satır × ~70 karakter ≈ 3 200. 2160 px (4K, %100
// ölçek) çift sayfanın üstündeki yuvarlak sayı.
constexpr int EKRAN_PAYI = 15'000;

// Basılı numarası olmayan son sayfanın (sayfasız kitapta bölümün tek sayfası) bölüm sonu hedefi: başı
// ≤ uzunluk − EKRAN_PAYI olan en büyük blok başı (bloklar ve dipnotlar); yoksa bölüm başı (0): bir ekrana sığan
// bölüm açılınca tamam. Sayfa başı (bölüm başı) olsaydı bölümün %40'ındaki okur tamam görünürdü; son blok başı
// olsaydı son blok bir ekrandan kısayken dibe inen okur hedefe hiç varamazdı.
int sayfasizBolumSonu(const QList<int>& blokBaslari, int uzunluk);

// Hedefi bölüm metninin sonunda (textPosition ≥ textLength > 0) olan gün, o bölümün içi dolu son basılı sayfasının
// başına (sonSayfaBasi; basılı numarası olmayan son sayfada sayfasizBolumSonu) çekilir; sonSayfaBasi yoksa gün aynen
// kalır. Diğer günler aynen.
QList<PlanGunu> ulasilabilir(const QList<PlanGunu>& gunler,
                             const std::function<std::optional<int>(int bolum)>& sonSayfaBasi);

// Günler gun sırasıyla: gün ilk günün tarihinden önceyse ilk gün; değilse tarihi güne eşit gün; yoksa yok.
std::optional<PlanGunu> bugununGunu(const QList<PlanGunu>& gunler, const QDate& gun);

// Kitabın gerçek bölüm uzunluğu (külliyat bölüm metni, UTF-16); bilinmiyorsa nullopt ya da ≤ 0.
using GercekBolumUzunlugu = std::function<std::optional<int>(int bolum)>;

// Hedef = (bolum, hedefOfset()). Gün yoksa ya da gerçek yer yoksa Baslamadi; geçmiş günlerden hedefi gerçeğin
// ilerisinde olanlar > 0 → Geride(sayı); bugünkü gün yok → Tamam; gerçek ≥ bugünkü hedef → Tamam; değilse Suruyor
// (kesir karakter ağırlıklı, en çok 0,99; bugünkü hedef bir önceki gecikmiş hedeften ileride değilse 1). Kesrin bölüm
// uzunlukları önce gercekUzunluk'tan (kitap varsa; Android ReadingPlanEvaluator.evaluate'in chapterLength'i), yoksa
// mesafe()'deki plan uzunlukları / ortalamadan.
PlanDurumu degerlendir(const QList<PlanGunu>& gunler, const QDate& gun, const std::optional<OkumaYeri>& gercek,
                       const GercekBolumUzunlugu& gercekUzunluk = {});

// fractionBetween'deki distance: kitabın başından karakter uzaklığı. Bölüm uzunlukları günlerin textLength'lerinden
// (> 0 olanlar; aynı bölümde sonuncusu), bilinmeyen bölüm bilinenlerin ortalaması (hiç yoksa 1); ofset bölüm
// uzunluğuyla sınırlanır.
double mesafe(const QList<PlanGunu>& gunler, const OkumaYeri& y);

// ReadingForest.PlanDay: bir planın okuma günündeki hâli.
struct PlanGunDurumu {
    bool atamaVar = false;       // bugununGunu var (ilk günden önce 1. gün dahil)
    bool bugunAtanmis = false;   // o günün tarihi okuma günü (önden okunan 1. günde false)
    PlanDurumu durum;
};
// En az bir planın tarihi bugün olan ataması var ve ataması olan her plan Tamam.
bool bugunTamam(const QList<PlanGunDurumu>& planlar);
// Ataması olan planların ortalaması (Tamam 1, Suruyor kesir, diğerleri 0); atama yoksa 0.
double bugunBuyume(const QList<PlanGunDurumu>& planlar);

// Türkçe sayı eki (kesme işaretiyle): ayrılma "'den/'dan/'ten/'tan", yönelme "'e/'a/'ye/'ya"; sayının okunuşunun son
// sözcüğüne göre (Global Constraints › Metinler). Negatifte mutlak değer.
QString sayiEki(qint64 sayi, bool ayrilma);

// Bir kitabın plan hesabına gereken külliyat bilgisi (havuzda kurulur, GUI'de çağrılmaz).
struct SayfaBilgisi {
    std::function<std::optional<int>(int bolum, int ofset)> basiliNo;   // s(konum); basılı sayfasız → nullopt
    std::function<std::optional<int>(int bolum)> sonSayfaBasi;          // ulasilabilir (sayfasızda sayfasizBolumSonu)
    GercekBolumUzunlugu bolumUzunlugu;                                  // degerlendir (halka kesri)
    std::function<QString(int bolum)> bolumBasligi;
};
// Külliyattan (bölümler ilk istekte yüklenir, kopyalar arasında paylaşılan önbellekte; iş parçacığı güvenli).
// Kitap yoksa ya da okunamazsa nullopt; okunamayan bölüm nullopt / boş başlık verir.
std::optional<SayfaBilgisi> kulliyatSayfaBilgisi(std::shared_ptr<const Kulliyat> kulliyat, const QString& kitap);

struct PlanGorunumu {
    QString baslik;
    bool planVar = false, basla = false;
    QString baslaKitap;
    struct Hedef {
        QString kitapSatiri, aralikSatiri, bitisSatiri, halkaYazisi;
        double halka = 0;
        bool operator==(const Hedef&) const = default;
    } hedef;
    struct Gun {
        QString ad;
        int yukseklik = 6;
        bool dolu = false;
        double opaklik = 1;
        bool operator==(const Gun&) const = default;
    };
    QList<Gun> hafta;
    int seri = 0;
    QString seriSatiri;
    struct Kitap {
        QString ad;
        int yuzde = 0;
        QString tempo;
        bool geride = false;
        bool operator==(const Kitap&) const = default;
    };
    QList<Kitap> kitaplar;
    // Bugünün ağacı (Orman ekranı; Android ReadingPlanTracker.PlanStanding ve ReadingForestUiState): okuma günü,
    // bugün ataması olan plan var mı (hasAssignment), büyüme (todayGrowth, Float duyarlığında) ve tamam
    // (isTodayComplete; kayıtlı orman günü ayrıca VEYA'lanır).
    QDate okumaGunu;
    bool bugunAtama = false;
    double bugunBuyume = 0;
    bool bugunTamam = false;
    bool operator==(const PlanGorunumu&) const = default;
};

// ReadingPlanTracker.PlanStanding: bir planın okuma günündeki hâli; gün kaydının (OrmanGunleri gunuKaydet) girdisi ve
// plan_gunu_ozeti.booksJson'un bir öğesi. Plan ekranıyla aynı hesap (ulaşılabilir günler, gerçek bölüm uzunlukları).
struct PlanGunHali {
    QString kitap, baslik;      // bookId, title
    PlanGunDurumu gun;          // forestDay (status: gun.durum)
    std::optional<int> gunNo;   // todayDay?.dayNumber (bugununGunu'nun gun'u)
    int gunSayisi = 0;          // days.size
    QDate baslangic, bitis;     // gun numarası en küçük / en büyük günün tarihi; gün yoksa plan başlangıcı
    bool operator==(const PlanGunHali&) const = default;
};
// Planlar verilen sırayla; kitaplar ve sayfalar planGorunumu'ndaki gibi.
QList<PlanGunHali> planGunHalleri(const QList<OkumaPlani>& planlar, const QHash<QString, KitapDurumu>& kitaplar,
                                  const QHash<QString, SayfaBilgisi>& sayfalar, const QDate& gun);

// Plan ekranı (Global Constraints › Plan ekranı türetmeleri). kitaplar: `kitap` belgeleri (gerçek yer); sayfalar: plan
// kitaplarının sayfa bilgisi (olmayan kitap basılı sayfasız sayılır, hedefleri ulaşılabilire çekilmez, Okumaya başla
// kapalı). Planlar başlığa göre (QCollator tr; eşitse kitap kimliği) sıralanır.
PlanGorunumu planGorunumu(const PlanVerisi& v, const QHash<QString, KitapDurumu>& kitaplar,
                          const QHash<QString, SayfaBilgisi>& sayfalar, const QDateTime& simdi);

// planGorunumu çağrı sayıları: çağıran iş parçacığında (thread_local) ve bütün iş parçacıklarında (sınamalar: hesap
// GUI dışında; ilgisiz değişiklik hesap tetiklemez).
quint64 planHesabiSayaci();
quint64 toplamPlanHesabiSayaci();

} // namespace kelam
