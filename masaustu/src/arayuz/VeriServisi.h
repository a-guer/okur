#pragma once

// Veri iş parçacığı: Depo ve Hlc burada yaşar; bütün SQLite okuma/yazımı (ve sonraki görevlerde eşitleme
// ağ çağrıları) bu nesnenin iş parçacığında yapılır. GUI tarafı yalnız kuyruklu çağrı ve sinyalle konuşur
// (VeriVekili). Sonraki görevler uç ekler (Task 5 yazıcılar, Task 10 eşitleme, Task 11 kimlik).

#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/KayitGonderici.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/isaret/IsaretOzeti.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/orman/OrmanRaporu.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanHesabi.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class IsaretYazici;   // VeriServisi.cpp içerir (yalnız isaretYaz imzasında)
class Kulliyat;
class SozlukYazici;   // VeriServisi.cpp içerir (yalnız sozlukYaz imzasında)

class VeriServisi : public QObject {
    Q_OBJECT
public:
    explicit VeriServisi(QObject* ebeveyn = nullptr);
    ~VeriServisi() override;

    // Yalnız veri iş parçacığında, baslat()'tan sonra (aksi hâlde nullptr). Başka iş parçacığından çağrı
    // Debug'da Q_ASSERT ile durur: GUI kodu SQLite'a bu yoldan ulaşamaz.
    Depo* depo() const;
    Hlc* hlc() const;

    // Görev 9 düzeltme 3 (m3): hesap nesli. Başka hesaba bağlanılıp önceki hesabın verisi silinince bir artar
    // (kelimeTaslaklari ile GUI'ye bildirilir). GUI yazımlarına o an bildiği nesil eklenir; silmeden önce kuyruğa girmiş
    // (eski nesilli) sözlük ve taslak yazımı silmeden sonra işlense de yazılmaz: eski hesabın verisi yeni hesaba gitmez.
    // HER_HESAP: nesil denetlenmez (doğrudan çağıranlar, sınamalar).
    static constexpr quint64 HER_HESAP = ~quint64(0);
    // Her iş parçacığından okunabilir (kopya, kilitle).
    QString kurulumKimligi() const;

    // Kitap ekleme (Task 7): kitap sunucusunun adresi ve cihaz token'ı (eşitleme sunucusuyla aynı). Her iş
    // parçacığından, kilitli kopya; kimlik ya da eşitleme onayı yoksa (ya da bağlantı dosyası yoksa) boş.
    struct SunucuKimligi {
        QUrl sunucu;
        QString token;
        QString hesap = {};   // sunucudaki kullanıcı; bilinmiyorsa boş
        // Yarım kalan ekleme işinin bağlandığı hesap (denetim I-1): yeniden bağlanınca belirteç değişir, hesap kalır.
        QString sahip() const { return sunucu.toString() + u'\n' + (hesap.isEmpty() ? token : hesap); }
    };
    std::optional<SunucuKimligi> kitapKimligi() const;
    // Servisten bağımsız yaşayan kaynak (servis yok edilince boş döner); başka iş parçacıklarındaki KitapServisi için.
    std::function<std::optional<SunucuKimligi>()> kitapKimligiKaynagi() const;

    // Tek cihazda açık (tasarım §5.5): false iken bu servis kullanıcı verisi YAZMAZ (not, vurgu, yer imi, okuma konumu,
    // okuma günlüğü, sözlük bakışı/notu, orman günü). Bütün bu yazımlar tek kapıdan geçer (yazimaIzinVar); eşitlemenin
    // uzaktan uyguladığı kayıtlar kullanıcı yazımı değildir, etkilenmez. Her iş parçacığından çağrılabilir.
    void kaydetmeAyarla(bool kaydet) { kaydediyor_.store(kaydet); }
    bool kaydediyor() const { return kaydediyor_.load(); }

    static bool kurulumKimligiGecerli(const QString& kimlik);   // ^[0-9a-f]{32}$
    // Kayıt/eşitleme sunucusu biliniyor mu (varsayilanSunucu(): KELAM_SUNUCU ya da içe aktarılmış bağlantı dosyası;
    // her çağrıda okunur, iş parçacığı güvenli). Değilse hesap bağlı olsa da eşitleme, plan sorgusu ve Takip raporu
    // ağa çıkmaz ve günlüğe yazmaz (eski sürümle bağlanmış hesap yerinde kalır; içe aktarınca kaldığı yerden sürer).
    static bool baglantiVar();

    // Eşitleme ağ çağrılarının aktarım zaman aşımı. Veri iş parçacığı bu kadar bekleyebilir; okuyucu bu arada
    // GUI'nin iyimser önbelleğinden açılır (VeriVekili), kuyruktaki yazımlar sonra işlenir.
    static constexpr int ISTEK_ZAMAN_ASIMI_MS = 10000;
    static constexpr int SUNUM_SORMA_MS = 5000;   // yanıtı kaybolan açmadan sonra gelen kutusu: pencere meşgul bekler

    // Eşitleme sunucusu üreticisi (sınamalar sahte sunucu verir); boşsa HttpEsitlemeSunucusu. Veri iş parçacığına
    // taşınmadan önce ya da orada çağrılır.
    using SunucuFabrikasi = std::function<std::unique_ptr<EsitlemeSunucusu>(const QUrl& sunucu, const QString& token)>;
    void sunucuFabrikasiAyarla(SunucuFabrikasi f) { fabrika_ = std::move(f); }
    // Sır deposu üreticisi (Task 11): ilk gerektiğinde (hesap yüklenirken ya da bağlanırken) veri iş parçacığında bir
    // kez çağrılır. Uygulama sirDeposuSec(<veriDizini>/sirlar.json, AnahtarZinciriDeposu) verir; boşsa sır yoktur
    // (hiçbir zaman bağlı değil: eski sınamalar gerçek anahtar zincirine dokunmaz).
    using SirDeposuFabrikasi = std::function<std::unique_ptr<SirDeposu>(const QString& veriDizini)>;
    void sirDeposuFabrikasiAyarla(SirDeposuFabrikasi f) { sirFabrikasi_ = std::move(f); }
    // Plan sunucusu üreticisi (okuma araçları Task 9; sınamalar sahte verir); boşsa HttpPlanSunucusu (kimliğin sunucu
    // adresi ve token'ı, ISTEK_ZAMAN_ASIMI_MS, kapanış başlayınca iptal). Kimlik değişince yeniden kurulur. Veri iş
    // parçacığına taşınmadan önce ya da orada çağrılır. Takip raporu (ormanRaporla) aynı üreticiden ayrı bir istemci
    // alır (boşsa HttpPlanSunucusu, kapanış süresi dolunca kesilir).
    using PlanSunucusuFabrikasi =
        std::function<std::unique_ptr<PlanSunucusu>(const QUrl& sunucu, const QString& token)>;
    void planSunucusuFabrikasiAyarla(PlanSunucusuFabrikasi f) { planFabrikasi_ = std::move(f); }
    // Okuma süreleri ve hata özetleri (kayıt tasarımı §4–6): izinler (durationSharing için) ve gönderici. gonder veri iş
    // parçacığından çağrılır, bekletmez (KayitGonderici::gonder). Verilmezse kayıt gönderilmez. Taşınmadan önce çağrılır.
    void kayitGonderimiAyarla(std::shared_ptr<const KayitIzinleri> izinler, std::function<void(const KayitIsi&)> gonder)
    {
        kayitIzinleri_ = std::move(izinler);
        kayitGonder_ = std::move(gonder);
    }
    // Aşağıdaki üçü YALNIZ SINAMALAR içindir (uygulama vermez) ve veri iş parçacığına taşınmadan önce (ya da orada)
    // çağrılır: iş parçacıkları arasında kilitsiz okunur.
    // Plan zamanlamasının duvar saati (ms; sınamalar sahte saat verir). Varsayılan QDateTime::currentMSecsSinceEpoch.
    void saatAyarla(std::function<qint64()> saat) { saat_ = std::move(saat); }
    // Plan doğrulamasının bölüm uzunluğu (yalnız sınamalar); boşsa paylaşılan külliyattan (ortakKulliyat,
    // kulliyatBolumUzunlugu), ilk gerektiğinde veri iş parçacığında.
    void bolumUzunluguAyarla(PlanAlici::BolumUzunlugu f) { bolumUzunlugu_ = std::move(f); }
    // İmzaların yönetici açık noktası (65 bayt; yalnız sınamalar fikstürün sınama anahtarını verir). Boşsa
    // muhur::yoneticiNoktasi (KELAM_YONETICI_ANAHTARI ya da içe aktarılmış bağlantı dosyası; o da yoksa boş). Nokta
    // yoksa plan sorulmaz ve not kutulu rapor gitmez ("bağlantı yok" gibi; boş noktayla mühür denenmez).
    void yoneticiNoktasiAyarla(QByteArray nokta) { yoneticiNoktasi_ = std::move(nokta); }

    // Global Constraints › Plan alma zamanı: eşitleme isteğinin sonunda son denemeden (plan.son_deneme) en az bu kadar
    // geçtiyse; Plan ekranı açılınca en az PLAN_EKRAN_ARALIGI_MS.
    static constexpr qint64 PLAN_ARALIGI_MS = 300'000;
    static constexpr int KIMLIK_YOKLAMA_MS = 5000;   // token'ın yanıtı beklenirken (HesapBilgisi::kimlikBekleniyor)
    static constexpr qint64 PLAN_EKRAN_ARALIGI_MS = 10'000;

    // Her iş parçacığından: uygulama kapanıyor; ağ çağrıları sureMs sonra kesilir (AgHatasi → döngü Tekrar) ve
    // süre dolduktan sonra gelen eşitleme istekleri yapılmaz. Veri iş parçacığının kuyruğu (son konum, oturum)
    // böylece en çok sureMs kadar ağ bekler (Task 4 devri).
    void kapanisBaslat(int sureMs);
    // Her iş parçacığından: kuyrukta bekleyen eşitleme isteği yoksa true döner ve istek bekliyor işaretlenir
    // (çağıran esitle'yi kuyruğa ekler); varsa false (istek birleşir). Böylece kuyrukta en çok bir istek
    // bekler, bir de çalışan döngü: zamanlayıcı sınırsız döngü biriktiremez.
    bool esitlemeIstegiAyir();

    // Orman günleri (masaüstü Orman Task 11): eşitleme açık (kimlik ve onay) ve bu hesapla ilk tam çekme bitti
    // (EsitlemeMotoru::ilkCekmeBitti). Yalnız veri iş parçacığında. Gün kaydı ve rapor yalnız bu iken yapılır.
    bool ormanHazir() const;

public slots:
    // <veriDizini>/kelam.sqlite açılır (dizin yoksa kurulur); durum.cihaz.kurulum yoksa ya da geçersizse
    // 32 küçük onaltılık üretilip yazılır; Hlc(kurulum, duvar saati, durum.hlc.son). Başarıda hazir,
    // başarısızlıkta acilamadi yayılır. İkinci çağrı yok sayılır.
    void baslat(const QString& veriDizini);
    void kayitlariGonder(const QString& ns);

    // Okuma yazıcıları (Task 5). Depo açık değilse yok sayılır; SQL hatası günlüğe yazılır (içerik yazılmaz).
    // konumYaz: KitapYazici (simdi = duvar saati) → kitapDurumuDegisti.
    // Genel denetim K2: okuma ve işaret yazımları da (sözlük gibi) kuyruğa koyanın bildiği hesap neslini taşır; eskiyse yazılmaz.
    void konumYaz(const QString& kitap, const QString& konumJson, double ilerleme, quint64 hesapNesli = HER_HESAP);
    // oturumYaz: OkumaKaydiYazici (cihaz = kurulum kimliği). basBolum/sonBolum: başladığı ve bittiği bölüm (−1 bilinmiyor).
    // Bölümlerin öntanımı yok: hesap nesli sessizce bölüm yerine geçmesin (C5).
    void oturumYaz(const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum, quint64 hesapNesli = HER_HESAP);
    // bolumOkundu (Anytype Aşama 1 Task 3): bölümün bir sayfası ≥ 10 sn göründü → `okunan_bolum` kaydı
    // (OkunanBolumYazici; ilk korunur, son = simdi). Kullanıcı verisi yazımıdır: tek kapıdan (yazimaIzinVar) geçer.
    void bolumOkundu(const QString& kitap, int bolum, qint64 simdi, quint64 hesapNesli = HER_HESAP);
    // Bütün `kitap` kayıtları (silinenler rafta=false) → kitapDurumlari.
    void kitapDurumlariniGonder();

    // Sözlük yazımları (alt proje 3, Task 5): SozlukYazici ile tek işlem; ardından hlc.son saklanır, giden bildirilir
    // ve okuma modeli yeniden kurulur. yazim: GUI'nin verdiği sıra (SozlukVekili); kurulan her özetin sonYazim'ı o
    // ana dek işlenmiş en büyük sıradır (yazım hata verse ya da hiçbir şey yazmasa da: GUI bekleyeni bırakır).
    // Kurulum birleştirilir: aynı anda kuyrukta bekleyen yazımlar tek kurulumla yansır (kuyruğun sonuna eklenen tek
    // istek). Depo açık değilse yok sayılır.
    // hesapNesli: yazımı kuyruğa koyanın bildiği hesap nesli (yukarıda); eskiyse yazılmaz.
    void sozlukBakisKaydet(quint64 yazim, const kelam::BakSonucu& sonuc, const QString& basilan,
                           const std::optional<kelam::BakisYeri>& yer, const QString& bakisAnahtari,
                           quint64 hesapNesli = HER_HESAP);
    void sozlukMaddeAcildi(quint64 yazim, const QString& site, const QString& maddeId, quint64 hesapNesli = HER_HESAP);
    // zaman: GUI'nin iyimser yazımının zamanı (notun olusturma/guncellemesi; kayıtlı ve iyimser not aynı sırada kalır);
    // 0: yazıcının saati. taslak (Görev 9 düzeltme 3, m1): kaydedilmemiş bir kelime notu taslağının yazımıysa kimliği.
    // Not gerçekten yazılırsa taslak AYNI işlemde yerel depodan ("taslak.kelime"nin `g` bölümü) düşer; reddedilirse,
    // veritabanı hatasında, kapı kapalıysa ya da hesap nesli eskiyse taslak kalır. Sonuç → kelimeTaslagiYazildi.
    void sozlukNotKaydet(quint64 yazim, const QString& notAnahtari, const QString& sozcuk, const QString& metin,
                         qint64 zaman = 0, const QString& taslak = {}, quint64 hesapNesli = HER_HESAP);
    void sozlukNotSil(quint64 yazim, const QString& notAnahtari, const QString& taslak = {},
                      quint64 hesapNesli = HER_HESAP);
    void sozlukListedenCikar(quint64 yazim, const QString& tdvId, quint64 hesapNesli = HER_HESAP);
    // Kelimenin rengi: kaldir ise kelime_rengi kapalı, değilse açık yazılır (SozlukYazici::rengiKaldir/rengiGeriGetir). Anytype
    // tetiklenmez: rengin orada karşılığı yok.
    void sozlukRengiDegistir(quint64 yazim, const QString& kelime, bool kaldir, quint64 hesapNesli = HER_HESAP);
    // Kelime kartının düğmesi ve son basışın geri alınması (SozlukYazici::tekrarBas/tekrarGeriAl). Anytype tetiklenmez: kartın
    // orada karşılığı yok.
    void sozlukTekrarBas(quint64 yazim, const QString& sozcuk, kelam::kelime_tekrar::Dugme dugme, qint64 zaman,
                         quint64 hesapNesli = HER_HESAP);
    void sozlukTekrarGeriAl(quint64 yazim, const QString& sozcuk, const kelam::TekrarKaydi& beklenen,
                            const kelam::TekrarKaydi& onceki, quint64 hesapNesli = HER_HESAP);
    // Okunan sayfadaki kelimelerin okuma günü (renk solması; SozlukYazici::sayfaOkundu). Anytype tetiklenmez.
    void sozlukSayfaOkundu(quint64 yazim, const QStringList& yazilislar, qint64 gun, quint64 hesapNesli = HER_HESAP);
    // Kaydedilmemiş kelime notu taslakları (Görev 9 düzeltme 2, I1; KelimeTaslaklari.qml'in kalıcı yanı): yalnız bu cihazda,
    // eşitlenmez; `durum` tablosunda tek JSON ("taslak.kelime"). Kullanıcı verisi kapısından geçmez: kaydetmeyen kipte de
    // yazılır (yazılamayan not yitmesin diye tutulur). Boş metin anahtarı siler. Hesap değişince
    // sahibinin kasasına gider (EsitlemeMotoru::hesabaBaglanildi; A3-29); kelimeTaslaklari("", true, yeni nesil), sonra yeni
    // hesabınkiler yayılır. hesapNesli eskiyse (silmeden önce kuyruğa girmiş: eski
    // hesabın taslakları) yazılmaz (Görev 9 düzeltme 3, m3). Yazılıp düşürülmüş taslakların (`g` bölümü) bayat kopyası
    // yazılmaz (m1).
    void kelimeTaslaklariniYaz(const QString& json, quint64 hesapNesli = HER_HESAP);
    void kelimeTaslaklariniGonder();   // → kelimeTaslaklari(json, false, nesil); yoksa ""
    // Defter taslakları (birleşme k5, Ö-1; DefterBekleyenleri'nin kalıcı yanı): not anahtarı başına `durum`
    // "taslak.defter.<anahtar>" (JSON). Kelime notu taslakları gibi kapıdan geçmez (kaydetmeyen kipte de yazılır); boş json
    // siler. defterNotuYaz taslağı yazımla aynı işlemde düşürür. Hesap değişince kelime taslakları gibi
    // kasaya gider; defterTaslaklari({}, true), sonra yeni hesabınkiler yayılır. hesapNesli eskiyse (silmeden önce kuyruğa girmiş: önceki hesabın taslağı) yazılmaz
    // (ileri birleşme M-1; kelimeTaslaklariniYaz gibi).
    // eskiAnahtar: not anahtar değiştirdiyse (silinenin yerine yeni not) eski anahtarın taslağı aynı işlemde silinir.
    // yoldaki: silmede, notun sonucu henüz bilinmeyen yazımının sırası (yoksa 0). O yazım düştüyse metin yalnız taslaktadır:
    // silinmez, düştüğü andaki hâline döner (o arada yarım silinmiş metin yazılmış olabilir; GUI, düştüğünü duyunca karar verir).
    // Notun yeri olmayan json, üstüne yazdığı ya da sildirdiği taslağın yerini ve türünü alır: yerli taslak yersizle ezilmez.
    void defterTaslagiYaz(const QString& anahtar, const QString& json, quint64 hesapNesli = HER_HESAP,
                          const QString& eskiAnahtar = {}, quint64 yoldaki = 0);
    void defterTaslaklariniGonder();   // → defterTaslaklari(anahtar → json, false)
    // Okuma modeli hemen kurulur → sozlukOzeti, solmaAdimlari ve boyamaKumesi (özetin boyamaKumesi: açılmış maddeler). Hazır olunca,
    // sözlük ad alanlarından uzak kayıt uygulanınca ve hesap verisi silinince de.
    void sozlukOzetiniGonder();

    // İşaret yazımları (okuma araçları Task 4): IsaretYazici ile tek işlem; sözlük yazımlarıyla aynı kural (yazim:
    // IsaretVekili'nin sırası; özet kurulumu birleştirilir; kurulan her özetin sonYazim'ı o ana dek işlenmiş en büyük
    // işaret yazımıdır, yazım hata verse de). Depo açık değilse yok sayılır.
    void isaretPlaniYaz(quint64 yazim, const kelam::IsaretPlani& plan, quint64 hesapNesli = HER_HESAP);
    // Defter'de yazılan not (Anytype Aşama 1 Task 8): kayıt düzenleme başlarkenki hâlinde değilse (başka cihaz, Anytype) o hâl
    // saklanır; biçimli metin ve not kaydı yazılır → defterNotuYazildi. Kaydetmeyen kipte hiçbiri yazılmaz.
    void defterNotuYaz(quint64 yazim, const kelam::anytype::DefterYazimi& d, quint64 hesapNesli = HER_HESAP);
    // Defter panelinin verisi (okunan bölümler, biçimli notlar, saklanan eski hâller) → defterVerisi.
    void defterVerisiniGonder(const QString& kitap);
    void yerImiYaz(quint64 yazim, const kelam::YerImi& y, quint64 hesapNesli = HER_HESAP);
    void yerImiSil(quint64 yazim, const QString& anahtar, quint64 hesapNesli = HER_HESAP);
    // Okuma modeli hemen kurulur → isaretOzeti. Hazır olunca, `not`/`yer_imi` uzak kaydı uygulanınca ve hesap verisi
    // silinince de.
    void isaretOzetiniGonder();
    // `not` kayıtlarını depoya başka bir servis (Anytype) yazdı: özet yeniden gönderilir, giden bildirilir (Okur eşitlemesi).
    // A2-30: yazılan kayıtların (anahtarlar) HLC'si gözlenir ve hlc.son saklanır; bu servisin sonraki damgası onlardan büyüktür
    // (aynı cihaz kimliğiyle aynı damga verilip Okur düzenlemesi "değişmedi" sayılmasın).
    void isaretlerDisaridanYazildi(const QStringList& anahtarlar = {});
    // `sozcuk_notu` kayıtlarını depoya Anytype servisi yazdı (Aşama 2 Görev 7; C14): HLC'leri gözlenir (A2-30), sözlük özeti
    // yenilenir, giden bildirilir.
    void sozlukDisaridanYazildi(const QStringList& notlar = {});

    // Ruling 8a: sayfa değişmeden kapanış/pasifleşme. Depodaki güncel `kitap` belgesinin yalnız lastReadTime'ı
    // ilerler (eşitlemeyle gelmiş daha yeni uzak konum korunur); kayıtlı konum yoksa yedek konum yazılır
    // (konumYaz). → kitapDurumuDegisti.
    void sonOkumaYaz(const QString& kitap, const QString& yedekKonumJson, double yedekIlerleme,
                     quint64 hesapNesli = HER_HESAP);

    // Eşitleme (Task 10). kimlikAyarla: sunucu adresi ve cihaz token'ı yalnız bellekte tutulur (Task 11 sırrı
    // anahtar zincirinde saklar). hesap boş değilse EsitlemeMotoru::hesabaBaglanildi (başka hesapsa yerel hesap
    // verisi silinir). nesil: GUI'nin kimlik sayacı; kimlikReddedildi onu geri verir.
    // Hesap değişimi yazılamazsa kimlik kurulmaz ve false döner: eski hesabın verisi yeni hesaba eşitlenemez.
    bool kimlikAyarla(const QUrl& sunucu, const QString& token, const QString& hesap = {}, quint64 nesil = 0);
    void kimlikSil();
    // Bir döngü (kimlik ya da bağlantı yoksa ağa çıkılmaz). Döngü başında/sonunda esitlemeDurumuDegisti (calisiyor).
    void esitle(const QString& neden);
    void onayVer();
    // Her cihazda kapatma (sunucu onayı geri alınır, sunucudaki eşitleme verisi silinir); sonucu
    // onayGeriAlmaBitti ile bildirilir (Ayarlar penceresi hata gösterir).
    void onayiGeriAl();
    // Task 11 "Şimdi değil": yalnız yerel ret (EsitlemeMotoru::onayiYereldeReddet); sunucuya dokunulmaz.
    void onayiReddet();
    void esitlemeDurumunuGonder();
    // `kitaplarim` ad alanındaki canlı kayıtlar → kitaplarimDegisti (hazır olunca bir kez, sonra uzak kayıt
    // uygulandıkça). Bu ad alanını yalnız sunucu yazar: hiçbir yerel yazıcıdan geçmez, `giden`'e girmez.
    void kitaplarimiGonder();
    // Sunucuda bulunmayan, yalnız bu cihazda kalan eklenen kitabı (KitaplarimKaydi::yalnizBurada) kullanıcı kaldırdı: kayıt
    // yalnız burada silinir (sunucuya gitmez), liste yeniden gönderilir (paketi kitap servisi siler). Notlar durur. Kitap
    // bu arada sunucuda yeniden belirdiyse hiçbir şey yapılmaz.
    void yalnizBuradakiKitabiSil(const QString& kitap, quint64 hesapNesli = HER_HESAP);
    // Adlar depoda (`durum`) birikir: mezar kaydı ad taşımaz, notlar ve kelimeler ise kalır.
    QHash<QString, QString> kitaplarimAdlariniYenile(const QList<KitaplarimKaydi>& liste);

    // Okuma planları (okuma araçları Task 9). planlariYenile: kimlik (sunucu, token, hesap.kullanici) ve özel anahtar
    // varsa ve son denemeden (plan.son_deneme; saat geri gittiyse beklenmez) ekran ? PLAN_EKRAN_ARALIGI_MS :
    // PLAN_ARALIGI_MS geçtiyse son deneme yazılır ve PlanAlici::yenile çalışır (onaydan bağımsız). Özel anahtar
    // SirDeposu'ndan yalnız bu sırada okunur, saklanmaz (kopyası elden geldiğince sıfırlanır); anahtar zinciri
    // reddederse bu kimlikte (kimlik değişene ya da uygulama yeniden açılana dek) yeniden okunmaz ve plan sorulmaz;
    // yanıt vermezse sonraki çağrıda yeniden bakılır. Tamam/Eksik → planVerisiniGonder; 401 → eşitlemenin kimlik reddi yolu (kimlikReddedildi).
    // Kapanış başladıysa (kapanisBaslat), bağlantı yoksa (baglantiVar) ya da yönetici noktası yoksa sorulmaz (anahtar
    // zincirine de son denemeye de dokunulmaz). esitle() her sonuçta sonunda planlariYenile(false) çağırır. Aynı gelen
    // kutusundaki Takip'in imzalı profili (401 dışında) HesapDeposu::profilUygula ile uygulanır; ad değiştiyse hesapBildir.
    // Kutudaki `ormanBaslangici` da uygulanır (ormanBaslangiciniUygula). Liste eksiksiz uygulandıysa (Tamam, Degismedi)
    // gün kaydı: onayı bekleyen geçmiş günler kurur.
    void planlariYenile(bool ekran);
    // planVerisiKur → planVerisi. Hazır olunca (VeriVekili ister), planlar değişince, plan_gunu_ozeti/okuma_kaydi/
    // orman_gunu uzaktan uygulanınca, oturumYaz'dan sonra ve hesap verisi silinince.
    void planVerisiniGonder();
    // Gün kaydı (Android ReadingPlanTracker.evaluate + record): ormanHazir değilse hiçbir şey yapılmaz. Planlar, plan
    // kitaplarının `kitap` belgeleri ve külliyat (sayfa bilgisi kitap başına bir kez kurulur) Plan ekranıyla aynı
    // hesaba (planGunHalleri) girer; okuma günü saat()'ten (19:00 devri). gunuKaydet'in kayıtları tek işlemde
    // yerelYaz'la (taze HLC) yazılır → gidenDegisti; bir şey yazıldıysa planVerisi (orman günleri de onda). Plan ve
    // Orman ekranı her hesabında (VeriVekili kuyruğuyla) çağırır; rapor (Task 13) göndermeden önce veri iş
    // parçacığında doğrudan çağırır (eşzamanlı).
    void ormanGunleriniKaydet();
    // 19:00 devri (masaüstü Orman Task 13; OrmanRaporcu::gunKaydi): ormanGunleriniKaydet, ama okuma günü ve kayıt
    // zamanı an'dan. Devir geçtikten sonra işlense de (veri iş parçacığı ağ beklerken) biten gün o güne yazılır.
    void devirKaydi(qint64 an);
    // Takip'e rapor (masaüstü Orman Task 13; spec §6, OrmanRaporu.h). Kimlik yoksa ya da kapanış süresi dolduysa
    // hiçbir şey yapılmaz. istek.yalnizDurum (Task 14 canlı durumu): gün kaydı ve rapor yok, istek.canli varsa yalnız
    // POST v1/status. Değilse önce gün kaydı (ormanGunleriniKaydet). Bağlantı yoksa (baglantiVar) burada sessizce
    // durulur: gün kaydı yereldir, ağa bir şey çıkmaz. ormanHazir değilse rapor gitmez (istek.canli varsa yalnız durum).
    // Hazırsa rapor ve (not paylaşımı açıksa) not kutusunun düz metni kurulur; raporTuru Tam ise kutu yönetici
    // anahtarına mühürlenir (anahtar yoksa ya da mühürlenemezse rapor gitmez: kutusuz rapor sunucudaki kutuyu silerdi;
    // yalnız mühürleme hatası günlüğe uyarı yazar) ve POST v1/report; başarıda plan.rapor.son_tam / son_ozet yazılır.
    // Durum ise POST v1/status. 401 → eşitlemenin kimlik reddi yolu (kimlikReddedildi); ağ ve diğer sunucu hataları
    // yalnız günlüğe (sonraki istek yeniden dener). Sunucu: planSunucusuFabrikasiAyarla'nın üreticisi ya da
    // HttpPlanSunucusu (kapanış süresi DOLUNCA kesilir: kapanış raporu kapanisBaslat'ın süresi içinde gidebilir).
    // Başarılı isteğin ardından (rapor gerekmediyse de) biriken okuma süreleri ve hata özetleri göndericiye verilir.
    void ormanRaporla(const kelam::RaporIstegi& istek);
    // Anahtar kapatılmış olabilir: sunucudaki kopyanın bekleyen silinmesi göndericiye verilir (eşitleme kapalıyken de).
    void kayitSilmeleriniYap();

    // Hesap (Task 11). Kimlik yalnız bellekte tutulur: her baslat'tan sonra hesapYukle çağrılır (VeriVekili::baslat
    // kuyruğa ekler). hesap.* ve token varsa kimlik kurulur (hesap değiştiyse eski hesabın kayıtları saklanır, A2-48;
    // gönderilmemiş not varsa kimlik kurulmaz, kimlikOkunamadi: yeniden bağlanırken sorulur) →
    // hesapDegisti. Token'ın yanıtı gelmediyse (HesapBilgisi::kimlikBekleniyor) KIMLIK_YOKLAMA_MS'de bir yeniden denenir.
    // nesil: GUI'nin kimlik sayacı (kimlikReddedildi onu geri verir).
    void hesapYukle(quint64 nesil);
    // Bağlan: yeni P-256 çifti (her bağlanmada; Android HesapDeposu.newReaderKeyPair gibi) → POST /v1/register →
    // sırlar (token, özel anahtar) → hesap.* (başka hesapsa aynı işlemde eski hesabın kayıtları saklanıp yerel verisi silinir;
    // saklanamazsa hiçbir şey değişmez, HesapDegisimiMetinleri::SAKLANAMADI) → kimlik → kayitBitti ve
    // hesapDegisti. Hata kayitBitti'yle döner; yarıda kalan deneme bağlı görünmez. sunucu boşsa (bağlantı dosyası yok)
    // ağa çıkılmaz: BaglanMetinleri::BAGLANTI_DOSYASI_YOK.
    // Başka hesap ve gönderildiği bilinmeyen not varsa yanıt bellekte tutulur, hiçbir şey yazılmadan
    // kayitBitti(HesapDegisimi) gelir; hesapDegisiminiYanitla(true) kaldığı yerden sürdürür
    // (not arada arttıysa yeni sayıyla yeniden sorar), false unutur. Sayı koddan önce okunur: okunamazsa kod harcanmaz
    // (HAZIRLANAMADI).
    void kayitOl(const QUrl& sunucu, const QString& kod, qint64 onayZamani, quint64 nesil);
    void hesapDegisiminiYanitla(bool degistir);
    // "Sunumda görünsün" (HesapDeposu: hesap.sunum_izni, sunum.kapatma.<hesap>). hesap: basıldığı andaki hesap; bağlı olan o
    // değilse hiçbir şey açılmaz. sunumAc yalnız sunucu onaylayınca yazar → sunumSonucu; yalnizAd: açık iznin adı değişir,
    // izin bu arada başka cihazda kapatıldıysa (gelen kutusuna bakılır) yeniden açılmaz. Açmanın yanıtı gelmediyse gelen
    // kutusu hemen sorulur: açılmışsa sonuç başarıdır, değilse HesapBilgisi::sunumBelirsiz kalır ve vazgeçen sunumKapat'ı
    // çağırır. sunumKapat isteği önce kalıcı yazar (→ sunumKapatmaAlindi), sonra gönderir; ulaşmadıysa her eşitleme isteğinde
    // (onay kapalıyken de) ve çıkışta yinelenir.
    void sunumAc(const QString& hesap, const QString& ad, bool yalnizAd);
    void sunumKapat(const QString& hesap);
    // Çıkış: kimlik ve yerel onay kapanır (kimlikSil), token, özel anahtar ve hesap.* silinir; veri kalır →
    // hesapDegisti.
    void cikis();

signals:
    void hazir(const QString& kurulumKimligi);
    void acilamadi(const QString& neden);
    void kayitlar(const QString& ns, const QList<kelam::Kayit>& kayitlar);
    void kitapDurumlari(const QList<kelam::KitapDurumu>& durumlar);
    void kitapDurumuDegisti(const kelam::KitapDurumu& durum);   // eşitleme ve hesap değişimi (uzaktan)
    // konumYaz/sonOkumaYaz'ın sonucu (her çağrıda bir kez, hata olsa da depodaki hâliyle): GUI iyimser önbelleği
    // onunla doğrular.
    void yerelKitapYazildi(const kelam::KitapDurumu& durum);
    void boyamaKumesi(const QSet<QString>& kume);
    void solmaAdimlari(const QHash<QString, int>& adimlar);   // boyamaKumesi'nden hemen önce
    void sozlukOzeti(const kelam::SozlukOzeti& ozet);
    void isaretOzeti(const kelam::IsaretOzeti& ozet);
    void defterVerisi(const kelam::anytype::DefterVerisi& veri);
    // Kaydedilmemiş kelime notu taslakları (kelimeTaslaklariniGonder; silindi: hesap değişti, öncekininkiler bırakılır) ve o
    // anki hesap nesli.
    void kelimeTaslaklari(const QString& json, bool silindi, quint64 hesapNesli);
    // Kelime notu taslağının yazımı bitti (sozlukNotKaydet/sozlukNotSil'in taslak kimliğiyle): yazildi ise taslak yerel
    // depodan da düştü; değilse kalır.
    void kelimeTaslagiYazildi(const QString& taslak, bool yazildi);
    // Defter taslakları (defterTaslaklariniGonder; anahtar "taslak.defter." öneksiz; silindi: hesap değişti, öncekininkiler bırakılır).
    void defterTaslaklari(const QVariantMap& taslaklar, bool silindi);
    // Kelime notu gerçekten yazıldı ya da silindi (sozlukNotKaydet/sozlukNotSil; metni değişmeyen kayıt sayılmaz): kelimenin katlı
    // anahtarı. Kelimenin Anytype sayfası varsa işi karşılaştırma beklenmeden eklenir (AnytypeServisi::kelimeNotuDegisti; A2A-40).
    void kelimeNotuDegisti(const QString& katliAnahtar);
    // Defter'in notu depoya yazıldı: `not_yaz` işi şimdi eklenebilir (iş kayıttan önce gelirse bayat sayılır).
    void defterNotuYazildi(const QString& kitap, const QString& anahtar, const QString& metin);
    // taslak: yerel depodaki Defter taslağının not anahtarı (DefterYazimi.taslak ya da anahtar); taslakJson: o anki hâli (yoksa
    // düşen yazımdan kurulanı, depoda değildir); yazim: düşen yazımın sırası. Defter'i kapanmış kitabın kaydı onunla alınır
    // (ileri birleşme M-3).
    void defterNotuYazilamadi(const QString& kitap, const QString& anahtar, const QString& metin, const QString& taban,
                              const QString& taslak, const QString& taslakJson, const QStringList& yaninda, quint64 yazim);
    // `not`, `yer_imi`, `okunan_bolum` ya da sözlük kayıtları yazıldı (bu cihazda ya da Okur sunucusundan; sözlük: Aşama 2
    // Görev 8, C4) ya da hesap değişince yerel veri silindi: Anytype eşitlemesi karşılaştırır. Anytype'ın kendi yazımı
    // (isaretlerDisaridanYazildi, sozlukDisaridanYazildi) bunu bilerek yaymaz: yankı olmaz; eşitleyicinin kelime dizini
    // önbelleği o notları görmese de kitap tarafı taze dizinle karar verir (R1-m4).
    void anytypeKayitlariDegisti();
    // Yalnız okuma değişti: bu cihazın okuma oturumu yazıldı, kitabın ilerleme yüzdesi (tam sayı) değişti ya da Okur
    // sunucusundan `okuma_kaydi` / `kitap` uygulandı. Anytype eşitlemesi karşılaştırır (seyrek, AnytypeEsitleyici::okumaDegisti);
    // bu yazımlar anytypeKayitlariDegisti yaymaz.
    void okumaKayitlariDegisti();
    // Bilgisayardaki Okur hesabı değişti, önceki hesabın yerel verisi silindi (kayitBitti ve hesapDegisti'den önce):
    // AnytypeVekili yeni hesabın kurulumuna geçer.
    void okurHesabiDegisti();
    // Anytype yazma kapısının (c) koşulu (A2-28 R1): Okur sunucusunun bu açılıştaki (ya da yeni kimlikteki) ilk çekmesi:
    // 0 bekleniyor, 1 bitti (çekilecek sunucu yok ya da döngü Tekrar dışında bitti), 2 ulaşılamıyor (henüz bitmedi ve son döngü
    // Tekrar: ağ hatası). kimlikAyarla 0 yapar; bittikten sonraki ağ hatası durumu değiştirmez.
    void sunucuCekmesiDegisti(int durum);
    void planVerisi(const kelam::PlanVerisi& veri);
    void esitlemeDurumuDegisti(const kelam::EsitlemeDurumu& durum);
    // 401: sunucu bu cihazı tanımıyor. Kimlik yalnız reddedilen token hâlâ geçerliyse unutulur; nesil o kimliğin.
    void kimlikReddedildi(quint64 nesil);
    // Yerel yazımdan sonra (zamanlayıcının 3 sn'lik birleştirmesi için); bekleyen giden satırı.
    void gidenDegisti(int bekleyen);
    // Hesap okundu ya da değişti (yükleme, bağlanma, 401, çıkış). Token taşımaz.
    void hesapDegisti(const kelam::HesapBilgisi& hesap);
    void sunumSonucu(bool basarili, const QString& ileti);   // sunumAc'ın sonucu; bir de yazılamamış ve ulaşmamış kapatma
    void sunumKapatmaAlindi();   // sunumKapat isteği yazdı (hesapDegisti'den sonra)
    void kayitBitti(const kelam::KayitSonucu& sonuc);
    // onayiGeriAl'ın sonucu: true → eşitleme her cihazda kapandı; false → sunucuya ulaşılamadı (yerel durum aynı).
    void onayGeriAlmaBitti(bool basarili);
    // Motor eşitlemeyi şimdi kapattı (DonguSonucu::Kapandi: onay geri alındı, başka cihazda kapandı ya da yarım kalan
    // kapanış tamamlandı). Her biri onay "1" iken olur, kapanıştan sonra onay "0" kalır: kapanış başına bir kez yayılır
    // (Android EsitlemeMotoru.kapanisiBitir'in kancası; eşlik düzeltme I1).
    void esitlemeKapandi();
    // ormanHazir değişti (eşitleme durumu her bildirildiğinde denetlenir; ilk değer false).
    void ormanHazirDegisti(bool hazir);
    // planlariYenile Takip'in atadığı planları değiştirdi (PlanSonucu::Tamam; Android REASON_PLANS_CHANGED).
    void planlarDegisti();
    // Canlı (silinmemiş) Kitaplarım kayıtları; silinmişler listede yok.
    void kitaplarimDegisti(const QList<kelam::KitaplarimKaydi>& kayitlar);
    // Hesabı değişmiş, kaydı kasada duran kitaplar (EsitlemeMotoru::kitapKenari); listeyle aynı anda okunur, ondan hemen önce.
    void kitapKenariOkundu(const kelam::KitapKenari& kenar);
    // Eklenen kitapların bilinen adları (kimlik → ad), silinenlerin son adı dahil; her kitaplarimDegisti'den hemen önce.
    void kitaplarimAdlari(const QHash<QString, QString>& adlar);

private:
    // false: yazılmadı (depo yok, kapı kapalı, hesap nesli eski ya da DepoHatasi).
    bool sozlukYaz(quint64 yazim, quint64 hesapNesli, const char* ad, const std::function<void(SozlukYazici&)>& is,
                   bool anytype = true);
    void defterYazimiDustu(quint64 yazim, const kelam::anytype::DefterYazimi& d);
    QString yerliTaslak(const QString& json, const QStringList& eskiler, const QString& dusen) const;
    // Taslak yazımı (m1): `is` true dönerse (not yazıldı) taslak aynı işlemde yerel depodan düşer; işlem geri alınırsa
    // DepoHatasi. Taslaksız (boş kimlik) yalnız `is`.
    bool taslakla(const QString& taslak, const std::function<bool()>& is);
    void taslagiDusur(const QString& taslak);
    QString bitenleriSuz(const QString& json) const;
    void sozlukOzetiPlanla();
    void isaretYaz(quint64 yazim, const char* ad, const std::function<void(IsaretYazici&)>& is,
                   quint64 hesapNesli = HER_HESAP);
    void isaretOzetiPlanla();
    // Kullanıcı verisi yazan her yolun ilk satırı: kaydetmeyen kipte false (günlüğe ad yazılır, içerik değil).
    bool yazimaIzinVar(const char* ad) const;
    // K2: hesapNesli eskiyse (önceki hesabın verisi silinmeden önce kuyruğa girmiş) günlüğe yazar, true döner.
    bool eskiHesap(quint64 hesapNesli, const char* ad) const;
    void hlcSakla();
    // A2-30: başka servisin yazdığı kayıtların (canlı ya da mezar) HLC'si hlc_'ye gözletilir, hlc.son saklanır.
    void disaridanGozle(const QString& ns, const QStringList& anahtarlar);
    void gidenBildir();
    void yerelSonucBildir(const QString& kitap, const std::optional<KitapDurumu>& durum);
    EsitlemeSunucusu* sunucu();   // kimlik ya da bağlantı yoksa nullptr
    QByteArray yoneticiNoktasi() const;   // yoneticiNoktasi_ ya da muhur::yoneticiNoktasi(); yoksa boş
    PlanSunucusu* planSunucusu();
    void sonucIsle(DonguSonucu sonuc, const QString& token);
    void uygulananlariBildir();
    bool kapaniyor() const;
    SirDeposu* sirlar();
    void hesapBildir();
    void sirTuruEkle(HesapBilgisi& b) const;
    void ormanHazirBildir();
    PlanSunucusu* raporSunucusu();
    void yetenekYaz(const QJsonObject& gelen);   // sunucunun son yanıtı; değiştiyse hesapBildir
    // Yanıttaki ağaç başlangıç günü yeniyse önceki orman günlerini siler (OrmanGunleri; tek işlem) → gidenDegisti, planVerisi.
    // Kaydetmeyen kipte uygulanmaz, saklanmaz.
    void ormanBaslangiciniUygula(const QJsonObject& gelen);
    void kayitGonder(bool okunuyor, bool yalnizSil);
    // Yanıtı kaybolan açma: gelen kutusu "açık" diyorsa yazar ve true döner.
    bool sunumAcilmis();
    // Bağlı hesabın bekleyen kapatmasını gönderir; istendi: bekleyen yazılamadıysa da. false: kapanmadı.
    bool sunumKapatmayiGonder(bool istendi = false);
    void gunKaydi(qint64 simdi);
    // Planların okuma günündeki hâli (Plan ekranıyla aynı hesap); tarihler verilirse planların bütün gün tarihleri.
    QList<PlanGunHali> planHalleri(const QList<OkumaPlani>& planlar, const QDate& gun, QList<QDate>* tarihler);
    QList<std::pair<QString, QString>> kutuphane();   // külliyat (kimlik, başlık); okunamazsa boş

    std::unique_ptr<Depo> depo_;
    std::unique_ptr<Hlc> hlc_;
    std::unique_ptr<BlobDeposu> blob_;
    std::unique_ptr<EsitlemeMotoru> motor_;
    SunucuFabrikasi fabrika_;
    SirDeposuFabrikasi sirFabrikasi_;
    std::unique_ptr<SirDeposu> sirlar_;
    bool sirlarKuruldu_ = false;
    QString veriDizini_;
    struct Kimlik { QUrl sunucu; QString token; quint64 nesil = 0; QString hesap = {}; };
    std::optional<Kimlik> kimlik_;
    int sunucuCekmesi_ = 0;
    void sunucuCekmesiAyarla(int durum);
    struct BekleyenKayit;
    std::unique_ptr<BekleyenKayit> bekleyenKayit_;   // hesap değişimi sorusunun yanıtını bekleyen bağlantı (token bellekte)
    KayitSonucu kaydiTamamla(const BekleyenKayit& b);
    KayitSonucu hesapDegisimiSor(std::unique_ptr<BekleyenKayit> b, const SilinecekNotlar& notlar);   // b'yi bekletir
    void hesapVerisiSilindi();   // ekranlar eski hesabın verisini bırakır
    std::unique_ptr<EsitlemeSunucusu> sunucu_;
    PlanSunucusuFabrikasi planFabrikasi_;
    std::unique_ptr<PlanSunucusu> planSunucusu_;
    std::unique_ptr<PlanSunucusu> raporSunucusu_;
    std::shared_ptr<const KayitIzinleri> kayitIzinleri_;
    std::function<void(const KayitIsi&)> kayitGonder_;
    std::function<qint64()> saat_;
    PlanAlici::BolumUzunlugu bolumUzunlugu_;
    QByteArray yoneticiNoktasi_;
    // Anahtar zinciri okuyucu anahtarını bu kimlikte vermedi (SirHatasi::Reddedildi): kimlik değişene ya
    // da uygulama yeniden açılana dek ne anahtar okunur ne plan sorulur.
    bool anahtarReddedildi_ = false;
    std::optional<quint64> beklenenKimlik_;   // hesapYukle'nin nesli: token'ın yanıtı bekleniyor
    bool calisiyor_ = false;
    QList<std::pair<QString, QString>> uygulananlar_;
    quint64 sonYazim_ = 0;          // işlenmiş en büyük sözlük yazım sırası
    quint64 hesapNesli_ = 0;        // Görev 9 düzeltme 3 (m3): hesap verisi her silinişte +1
    QSet<QString> bitenTaslaklar_;  // m1: bu hesapta yazılıp yerel depodan düşen taslak kimlikleri (bayat kopya süzülür)
    bool ozetPlanli_ = false;       // kuyrukta bekleyen birleştirilmiş özet kurulumu var
    quint64 isaretSonYazim_ = 0;    // işlenmiş en büyük işaret yazım sırası
    // Defter notunun düşen son yazımı (not anahtarı → …; yazılınca silinir). Ardından sıradaki yazım, düşen metni kayıtta sanarak
    // verilmişti: tabanı, yanında kalanlar ve (kayıt hiç doğmadıysa) eklemesi buradan alınır.
    struct DusenYazim {
        QString duz, taban;
        QStringList yaninda;
        bool ekleme = false;
        quint64 yazim = 0;   // sırası
        QString taslak = {}, json = {};   // taslağının anahtarı ve düştüğü andaki hâli
    };
    QHash<QString, DusenYazim> dusenYazimlar_;
    bool isaretOzetPlanli_ = false; // kuyrukta bekleyen birleştirilmiş işaret özeti kurulumu var
    std::atomic<bool> istekBekliyor_{false};
    std::atomic<bool> kaydediyor_{true};   // kaydetmeAyarla
    std::atomic<qint64> kapanisSiniri_{0};   // QDeadlineTimer::current ms (steady); 0: kapanmıyor
    bool ormanHazir_ = false;   // son bildirilen ormanHazir
    std::shared_ptr<const Kulliyat> kulliyat_;   // gün kaydının külliyatı (ilk gerektiğinde ortakKulliyat)
    // Gün kaydının plan kitabı sayfa bilgisi (külliyatta yoksa nullopt; basılı numara ve başlık olmadan): kitap başına
    // bir kez kurulur, bölümler ilk istekte yüklenir ve uygulama boyunca kalır.
    QHash<QString, std::optional<SayfaBilgisi>> sayfaOnbellegi_;
    mutable QMutex kurulumKilidi_;
    QString kurulum_;
    struct KimlikKutusu {
        QMutex kilit;
        std::optional<SunucuKimligi> deger;
    };
    std::shared_ptr<KimlikKutusu> kimlikKutusu_ = std::make_shared<KimlikKutusu>();
    void kitapKimliginiYenile(bool acik);
};

} // namespace kelam
