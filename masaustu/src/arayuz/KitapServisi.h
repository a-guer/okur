#pragma once

// Kitap ekleme ve Kitaplarım paketlerinin ağ/disk tarafı: "kelam-kitap" iş parçacığında yaşar (KitapVekili kurar).
// Yükleme, indirme ve silme burada, kitap sunucusuna karşı (KitapSunucusu) yapılır; GUI iş parçacığı yalnız
// kuyruklu çağrı ve sinyalle konuşur. Ağ çağrıları GUI iş parçacığında asla yapılmaz.
//
// Kitap onayı yükleme isteğinden önce sorulur: onay yokken dosyanın adı, özeti ve boyutu dahil hiçbir şey çıkmaz.
// Gruptan ekleme onayı sunucunun yanıtından öğrenir (403 kitap_onayi_gerekli; gruptaki PDF onay istemez). Onay
// penceresi ikisi için birdir: kabulde bekleyen yükleme de gruptan ekleme de sürer, ret ikisini de düşürür.
//
// İş sırası tek kuyruktur: iptal edilen yüklemelerin sunucudaki oturumunu kapatma, yüklemeler (sırayla), asıl dosya
// indirmeleri, inmiş paketlerin açılış denetimi, Gruptan listesi ve kapakları, paket indirmeleri (eklenme sırasıyla,
// tek tek). Paylaşma, bırakma ve gruptan ekleme silme gibi hemen yapılır (uzun işin ortasında da). Uzun işler parça/dosya
// aralarında olay döngüsünü işletir; bu yüzden yuvalar iş sürerken de çalışabilir (yalnız durum değiştirirler, işi
// sürmekte olan çağrı bitince sonucu görür).
//
// Gruptan listesi eşitleme kaydı değildir: ayrı uçtan sorulur, önbelleği (GrupOnbellegi) çevrimdışıyken gösterilir.
// Çevrimdışı gruptan ekleme kuyruğa alınmaz.
//
// PDF (Aşama 3): Okur'un "Kitap ekle"si PDF'i sunucuya sormadan reddeder (yalnız sunucu sahibi ekler). Sahibin
// eklediği PDF çevirisi sürerken de iner (biten bölümleri yayımlanmış büyüyen paket); okunan kopyası varken yerel durum
// "hazir" kalır, yeni paket yalnız yeni dosyalarıyla iner ve büyüme kuralı tutarsa kitapGuncellendi yerine paketBuyudu
// yayılır.
//
// `kitaplarim` ad alanını bu sınıf yazmaz ve sunucuya göndermez; kayıtlar VeriServisi'nden okunur gelir.

#include "arayuz/VeriServisi.h"
#include "cekirdek/kitaplarim/GrupKitaplari.h"
#include "cekirdek/kitaplarim/KitapSunucusu.h"
#include "cekirdek/kitaplarim/KitapKenari.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class KitapServisi : public QObject {
    Q_OBJECT

public:
    using KimlikKaynagi = std::function<std::optional<VeriServisi::SunucuKimligi>()>;
    using SunucuFabrikasi = std::function<std::unique_ptr<KitapSunucusu>(const VeriServisi::SunucuKimligi&)>;

    static constexpr int YOKLAMA_ARALIGI_MS = 2000;
    static constexpr int YOKLAMA_AZAMI_MS = 120000;   // yalnız EPUB/TXT; dönüşen PDF süresiz yoklanır
    static constexpr int PDF_YOKLAMA_ARALIGI_MS = 15000;
    // "Aslını göster"in sayfa görüntüleri: <kök>/<kitap>/<n>.webp (kök Kaynaklar::sayfaGoruntusuKoku, veri dizinine
    // bağlı), toplam bu kadar (en eski düşer). Önbellek hesaba bağlı (<kök>/.sahip: sunucu ve belirtecin damgası);
    // başka hesapta boşalır.
    static constexpr qint64 SAYFA_ONBELLEGI_AZAMI = 200 * 1024 * 1024;
    static constexpr int ISTEK_ZAMAN_ASIMI_MS = 60000;
    static constexpr int OTURUM_KAPATMA_ZAMAN_ASIMI_MS = 5000;   // kuyruğu tutmasın: gitmezse sunucu eskisini düşürür
    static constexpr int GRUP_ZAMAN_ASIMI_MS = 15000;   // Gruptan listesi ve kapakları (kuyruğu uzun tutmasın)
    // G16: liste eşitleme döngüsünden sonra en çok 60 sn'de bir, Kütüphane açılınca en çok 10 sn'de bir sorulur.
    static constexpr qint64 GRUP_DONGU_ARALIGI_MS = 60'000;
    static constexpr qint64 GRUP_EKRAN_ARALIGI_MS = 10'000;

    // kok: indirilen paketlerin kökü (Kaynaklar::kitaplarimKoku()), kulliyat: paketleri okuyan külliyat (ortakKulliyat()).
    // İkisi de verilmezse bunlar kullanılır. Gruptan önbelleği kökün bulunduğu klasördedir (veri dizini).
    explicit KitapServisi(KimlikKaynagi kimlik, QObject* ebeveyn = nullptr);
    KitapServisi(KimlikKaynagi kimlik, QString kok, std::shared_ptr<const Kulliyat> kulliyat,
                 QObject* ebeveyn = nullptr);
    ~KitapServisi() override;

    // Sınama kancası: sunucu üreticisi (boşsa HttpKitapSunucusu). İş parçacığına taşınmadan önce çağrılır.
    void sunucuFabrikasiAyarla(SunucuFabrikasi f) { fabrika_ = std::move(f); }
    // Gruptan listesinin yenileme saati (ms, geri gitmeyen); yalnız sınamalar değiştirir.
    void saatAyarla(std::function<qint64()> saat) { saat_ = std::move(saat); }
    // Dönüştürme yoklaması (varsayılan 2 sn'de bir, en çok 2 dk; PDF 15 sn'de bir, süresiz); yalnız sınamalar değiştirir.
    void yoklamaAyarla(int araMs, int azamiMs, int pdfAraMs = PDF_YOKLAMA_ARALIGI_MS)
    {
        yoklamaAraMs_ = araMs;
        yoklamaAzamiMs_ = azamiMs;
        pdfYoklamaAraMs_ = pdfAraMs;
    }
    // Sayfa görüntüsü önbelleğinin sınırı (bayt); yalnız sınamalar değiştirir.
    void sayfaOnbellegiAzamiAyarla(qint64 bayt) { sayfaOnbellegiAzami_ = bayt; }
    // Her iş parçacığından: kapanış; süren ağ çağrıları ve aktarımlar kesilir, yeni iş başlamaz.
    void kapat();
    // Her iş parçacığından (GUI doğrudan çağırır): süren yükleme ve açık HTTP isteği hemen kesilir, ardından bekleyen
    // yükleme kuyruğu boşaltılır (iptal yuvası kuyruğa girer). Yuva kuyruğu iş sürerken işlenmediğinden bayrak atomik.
    // Şeritte görünen iş: İptal yalnız onu keser (asıl indirme sürerken eklenen kitaplar, yükleme sürerken istenen
    // asıl indirme sürer). AsilIndirme sırasını bekleyen asıl indirmeleri de düşürür (hiç başlamazlar).
    enum class Gorunen { Yukleme, AsilIndirme };
    void iptalEt(Gorunen is = Gorunen::Yukleme);
    // Her iş parçacığından: bu kitabın paketi iniyorsa indirme hemen kesilir (kayıt düştü ya da silinecek).
    void indirmeyiKes(const QString& kitap);

public slots:
    void ekle(const QString& dosyaYolu);
    // Bağlantıdan ekle paketi (<önbellek>/baglanti/<iş>/<ad>.textpack): ekle gibi kuyruğa girer; iş bittiğinde (başarı,
    // kalıcı hata, iptal, onay reddi ya da eşitleme kapalı) dosya ve onu taşıyan baglanti/<iş>/ klasörü silinir.
    // [sahip]: paketin hazırlandığı hesap (SunucuKimligi::sahip); boşsa bağlı hesap.
    void geciciEkle(const QString& dosyaYolu, const QString& sahip = {});
    // Eşitleme hesabı bağlandı ya da değişti: bu hesabın bekletilen eklemeleri sürer (denetim I-1).
    void hesapDegisti();
    void onayVer(bool kabul);
    // Verilmiş onayı sunucuda geri çeker (sunucu eklenen kitapları siler; kopyalar mezar kayıtlarıyla kalkar).
    void onayiGeriCek();
    void onayDurumuSor();
    void sil(const QString& kitap);
    void asliniIndir(const QString& kitap, const QString& hedefYol);
    // VeriServisi::kitaplarimDegisti: canlı kayıtların tamamı. kenar: aynı anda okunan kitap kenarı (A3-28); yoksa bilinen
    // son hâli geçer.
    void kayitlarDegisti(const QList<kelam::KitaplarimKaydi>& kayitlar, const std::optional<kelam::KitapKenari>& kenar = {});
    // A1 m8 (Android `kitaplarimYerelKimlikler` + `uzlastirma`): Kitaplarım kökünde kaydı olmayan kitabın izleri
    // (`<id>`, `.indirme/<id>`, `.eski-<id>`, `.eksik-<id>`, `.guncelle-<id>`, "Aslını göster" görüntüleri) silinir.
    // Yalnız geçerli kitap kimliği (`u-` + 32 onaltılık) taşıyan adlara bakılır; başka ad ve sembolik bağ izlenmez.
    // Yalnız `oncesi`nden önce değişmiş izler: bu oturumda yazılan (kaydı yolda olan bir iş) süpürülmez; sembolik bağ
    // (uygulama hiç kurmaz) zamanına bakılmadan yalnız kendisi kalkar. Kayıtlar kesin olmalı: vekil bunu servis
    // oturumunda bir kez, veri servisi hazırken (yerel deponun kayıtları okunmuşken; Android açılış uzlaştırması gibi)
    // oturumun başlangıcından bir saniye öncesiyle çağırır.
    void kayitsizlariSupur(const QDateTime& oncesi);
    void yenidenDene();
    // EsitlemeDurumu::cekmeBitti; kayıtların listesinden (kayitlarDegisti) sonra gelir. true olunca gecmeyeniKoru'nun
    // bıraktığı kopyalara yeniden bakılır.
    void cekmeDurumuAl(bool bitti);

    // ---- PDF (Aşama 3) ----
    // Başlık/yazar (S20): değerler sunucuya olduğu gibi gider; başarıda eşitleme istenir (yeni ad kayıtla gelir),
    // başarısızlıkta hata(kitap, metin).
    void bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar);
    // "Aslını göster": önbellekteyse ağa çıkmadan, değilse indirilip önbelleğe yazılarak sayfaGoruntusu. Alınamazsa
    // sayfaGoruntusu(kitap, sayfa, "", neden) (görüntüsü yoksa SAYFA_GORUNTUSU_YOK); genel hata yayılmaz: nedeni
    // "Aslını göster" paneli kendisi gösterir (Görev 14), okuma ekranında ikinci bildirim çıkmaz.
    void sayfaGoruntusuIste(const QString& kitap, int sayfa);

    // ---- grupla paylaşma (Aşama 4) ----
    void paylas(const QString& kitap, const QString& ad);   // sonuç paylasimBitti; onay gerekirse önce onayGerekli (G30)
    void birak(const QString& kitap);                       // sonuç paylasimBitti (başkası da paylaşıyorsa önce halaGrupta)
    void gruptanEkle(const QString& kitap);                 // sonuç gruptanEklemeBitti; onay gerekirse önce onayGerekli
    // Önbellekteki liste (hesap başına bir kez) → grupDegisti; ağa çıkmaz.
    void grubuGoster();
    // Önbelleği gösterir, süresi geldiyse listeyi sunucudan yeniler. ekran: Kütüphane açıldı; değilse eşitleme döngüsü
    // bitti. Hata kullanıcıya bildirilmez (eldeki liste kalır). Eski sunucuda (404) liste boşalır, servis yeniden
    // kurulana dek bir daha sorulmaz.
    void grubuYenile(bool ekran);
    // Çıkış, 401 ya da eşitleme kapandı: liste, önbelleği, onay bekleyen gruptan eklemeler ve paylaşmalar silinir (inmiş
    // kitaplar durur); "Aslını göster" görüntü önbelleği de.
    // Kapanış sürerken de yapılır.
    void grubuTemizle();

signals:
    // dosyaYolu gruptan eklemede ve paylaşmada boştur.
    void onayGerekli(const QString& dosyaYolu);
    void ekleniyor(const QString& ad, double oran);
    void eklendi(const QString& kitap);
    // Yükleme kuyruğu boşaldı (başarıyla, hatayla ya da iptalle).
    void kuyrukBosaldi();
    void esitlemeIstendi();
    // yerelDurum: "yok" | "denetleniyor" (inmiş, açılış denetimi sürüyor) | "indiriliyor" | "hazir" | "guncelle" | "hata".
    void yerelDegisti(const QString& kitap, const QString& yerelDurum, double oran);
    // Yerel durumun ayrıntısı, değişince yerelDegisti'den hemen önce: hataKodu kalıcı indirme hatasının kodu (A3-38;
    // yalnız "hata"da, geçici hatada boş), kopyaVar diskte denetlenmiş okunabilir bir kopyanın kaldığı (yalnız "hata" ve
    // "guncelle"de anlamlı; A3-42). Yalnız ayrıntı değişse de yerelDegisti aynı durumla yeniden yayılır.
    void yerelAyrintiDegisti(const QString& kitap, const QString& hataKodu, bool kopyaVar);
    // bilgiYaz'ın sonucu; hataMetni boşsa başarılı (ayrıca hata yayılmaz: pencere söyler).
    void bilgiBitti(const QString& kitap, const QString& hataMetni);
    void onayDurumu(int surum, bool kabul, qint64 kullanim, qint64 kota);
    // kitap boşsa yükleme/onay hatasıdır. Metin yalnız ekranda gösterilir (günlüğe yazılmaz): token ve yol içermez;
    // yükleme hatasında dosyanın adıyla başlar (DOSYA_HATASI).
    void hata(const QString& kitap, const QString& kullaniciMetni);
    void asilIndirildi(const QString& kitap);
    // "Aslını indir…" sürüyor (ad: hedef dosyanın adı); bitince ya da iptalde kuyrukBosaldi.
    void asilIniyor(const QString& ad, double oran);
    // Sunucudan silindi (listeden düşmeden önce; yerel kopya kalkar).
    void silindi(const QString& kitap);
    // R14: bu cihazdaki paket yeni özetli bir paketle değiştirildi ya da açılış denetiminde silindi (açık kitap kapanır;
    // yeni paket okunamadıysa da eski kopya gitmiştir). İlk indirmede yayılmaz.
    void kitapGuncellendi(const QString& kitap);
    // Büyüyen paket (v3) kuruldu ve büyüme kuralı tuttu (paketBuyudu): kitapGuncellendi yerine; açık kitap kapanmaz.
    void paketBuyudu(const QString& kitap);
    // Sayfa görüntüsü bu cihazda hazır (yol: önbellekteki dosya); alınamadıysa yol boş, hata nedeni (KitapMetinleri) ve
    // yenidenDenenir: "Yeniden dene" anlamlı mı (Android asilHataYenidenDenenir: 404, geçersiz numara ve WebP olmayan
    // yanıtta false; ağ, sunucu hatası, eşitleme yokken true). Başarıda false.
    void sayfaGoruntusu(const QString& kitap, int sayfa, const QString& yol, const QString& hata, bool yenidenDenenir);
    // Gruptan listesinin tamamı (kendi kitapların dahil; süzmek vekilin işi).
    void grupDegisti(const QList<kelam::GrupKitabi>& kitaplar);
    // Kapak bu cihazda hazır (sha: GrupKitabi::kapak).
    void grupKapagiHazir(const QString& sha, const QString& yol);
    // paylas ve birak'ın sonucu; hataMetni boşsa başarılı.
    void paylasimBitti(const QString& kitap, const QString& hataMetni);
    void halaGrupta(const QString& kitap);
    // Başarısızlığın metni önce hata(kitap, ...) ile gelir; reddedilen onayda metin yoktur.
    void gruptanEklemeBitti(const QString& kitap, bool eklendi);

private:
    struct YerelDurum {
        QString durum = QStringLiteral("yok");
        double oran = 0;
        QString hataKodu;    // kalıcı indirme hatası (yalnız "hata"da)
        bool kopya = false;  // "hata"/"guncelle"de diskte denetlenmiş okunabilir kopya
    };
    struct AsilIsi {
        QString kitap, hedef;
    };

    // kimlik yoksa null. iptal: bu işin iptal bayrağı (kapanış her zaman keser).
    // hesap: sunucu nesnesinin konuştuğu hesabın anahtarı (sunucu + belirteç), aynı kimlik okumasından.
    std::unique_ptr<KitapSunucusu> sunucuAl(const std::atomic<bool>* iptal, QString* hesap = nullptr,
                                            int zamanAsimiMs = ISTEK_ZAMAN_ASIMI_MS);
    bool onayVar(KitapSunucusu& sunucu, const QString& hesap);        // bilinen onay; bilinmiyorsa sunucuya sorar
    void onayDurumuAl(KitapSunucusu& sunucu, const QString& hesap);   // sunucuya sorar, saklar, bildirir
    bool durdurulmali() const { return kapaniyor_.load(); }
    void isleriYurut();
    void iptal(Gorunen is);
    bool oturumKapatmayiYurut();
    bool yuklemeyiYurut();
    bool asilIsiniYurut();
    bool denetimiYurut();   // önceki oturumdan inmiş paketler: her çağrıda bir kitap, en yeniden eskiye
    bool guncelleDenetiminiYurut();   // A3-42: yeniden açılışta "guncelle" kalan kitabın diskteki kopyası (bir kitap)
    bool kopyaDenetiminiYurut();      // indirilemeyen ("hata") PDF kaydının kurulu kopyası: yalnız denetim (bir kitap)
    // Yalnız bu cihazda kalan kitaplar (yalnizBurada): kurulu kopya denetlenip "hazir" olur (bir kitap). Sunucuda kopyası
    // olmadığı için geçemeyen kopya da SİLİNMEZ: bu sürüm okuyamıyorsa "guncelle", dosyaları eksikse "yok".
    bool yalnizBuradakileriYurut();
    bool indirmeyiYurut();
    bool grubuYurut();        // listeyi sorar; istek yoksa eksik bir kapağı indirir
    QList<KitaplarimKaydi> bekleyenHazirlar() const;   // sonucu bilinmeyen hazır kayıtlar, eklenme artan
    void eksikleriAyir();   // aynı özetle SINIR kez eksik çıkanlar "hata"da kalır, indirilmez (eksikSayaci)
    // Yüklenecek dosya ve başlatıldığı hesap (SunucuKimligi::sahip): yalnız o hesap bağlıyken gider (denetim I-1).
    struct Yukleme {
        QString yol, sahip;
    };
    void kuyrugaAl(const QString& yol, const QString& sahip);
    void dosyayiYukle(const Yukleme& is);
    QString bagliSahip() const;   // bağlı hesap; eşitleme kapalıysa boş
    bool onayBaskasinin(const QString& sahip) const;  // onay sorusu bu hesabın değildi
    // Geçici paketse dosya ve (baglanti/<iş>/ düzenindeyse) klasörü silinir; değilse hiçbir şey.
    void geciciyiBirak(const QString& yol);
    void yoklamaTiki();
    void yoklamayaAl(const QString& kitap, bool pdf, const QString& durum);
    QString kuruluOzeti(const QString& kitap) const;   // kuruluOzet_ önbelleğinden, yoksa diskten
    void sayfaOnbelleginiBuda(const QString& korunan);   // toplam sınırı aşılınca en eski görüntüler düşer
    void sayfaOnbelleginiBosalt();                        // bütün görüntüler; yoldaki yazım düşer (kuşak)
    void sayfaOnbelleginiSahibeBagla(const QString& hesap);   // başka hesabınsa boşaltır, sahibi (.sahip) yazar
    void yerelAyarla(const QString& kitap, const QString& durum, double oran = 0, const QString& hataKodu = {},
                     bool kopya = false);
    bool kopyaKaldi(const QString& kitap) const;   // kurulu işaretli kopya diskte (paketIndir eskisini geri koyar)
    void guncelleKaydet(const QString& kitap, const QString& ozet);   // guncelleOzeti_ + disk işareti
    void guncelleUnut(const QString& kitap);
    void yerelTemizle(const QString& kitap);
    void paketiSil(const QString& kitap);
    // Hesap değişiminin dosya yanı: başka hesabın kasadaki kitaplarının paketi kenara alınır, bu hesabınki yerine döner (öbür
    // hesaptan kalan kopyanın yerine), kalıntılar silinir. Paketi değişen kitap baştan tanınır. Süren indirme önce kesilir:
    // onun kitabına iş bitince bakılır (kenarBekliyor_).
    void kenariUzlastir(const QHash<QString, KitaplarimKaydi>& yeni);
    // Kaydı kasada, paketi daha yerini bulmamış: son kopya olabilir, silinmez.
    bool yerindeKalmali(const QString& kitap) const;
    bool bagli() const { return kimlik_ && kimlik_(); }   // eşitleme açık ve kimlik yüklü
    // Denetimden geçmeyen kopya yalnız bu oturumda bir çekme bittiyse silinir. Kimliğin olması yetmez: eşitleme başka
    // cihazda kapatılmış ya da ilk çekme yarıda kalmış olabilir, kitap daha "yalnız bu cihazda" işaretini almamıştır.
    bool silinebilir() const { return cekmeBitti_ && bagli(); }
    // Silinemeyen kopyanın durumu "guncelle" ya da "yok" olur; çekme bitince olağan yol işler.
    void gecmeyeniKoru(const QString& kitap, PaketDenetimi sonuc);
    void eksikPaketiSil(const QString& kitap, const QString& ozet);   // paketiSil + art arda eksik sayısı bir artar
    bool indir(const KitaplarimKaydi& k);   // false: ağa çıkılamadı (iş yapılmadı)
    bool onayBekliyor() const
    {
        return !onayBekleyen_.yol.isEmpty() || !onayBekleyenEklemeler_.isEmpty() || !onayBekleyenPaylasimlar_.isEmpty();
    }
    void onayiDusur();        // bekleyen yükleme, gruptan ekleme ve paylaşmalar bırakılır
    void grupBekleyenleriDusur(const QString& paylasimMetni);   // yalnız son ikisi; paylaşmalar bu metinle biter
    void paylasimiYap(const QString& kitap, const QString& ad);
    void grupEklemesiniYap(const QString& kitap);
    QString grupHesabi() const;   // oturumdaki hesabın damgası (belirteç geri çıkarılamaz); kimlik yoksa boş
    bool grubuHazirla();      // kimlik varsa true: bu hesabın önbelleği okunmuş ve (doluysa) gösterilmiştir
    void grubuAl();
    void grupKapagiIndir(const GrupKitabi& k);
    void grubuBosalt();       // liste ve önbelleği
    void grubuKaydet();
    void grubuBildir();       // önce bu cihazdaki kapaklar, sonra liste
    bool hesapReddedildi(const KitapHatasi& h);   // 401 ya da eşitleme onayı yok: listeyi boşaltır

    KimlikKaynagi kimlik_;
    SunucuFabrikasi fabrika_;
    QString kok_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    int yoklamaAraMs_ = YOKLAMA_ARALIGI_MS, yoklamaAzamiMs_ = YOKLAMA_AZAMI_MS, pdfYoklamaAraMs_ = PDF_YOKLAMA_ARALIGI_MS;
    QString sayfaKoku_;                       // Kaynaklar::sayfaGoruntusuKoku()
    quint64 sayfaKusagi_ = 0;                 // önbellek her boşaldığında artar
    qint64 sayfaOnbellegiAzami_ = SAYFA_ONBELLEGI_AZAMI;
    std::atomic<bool> kapaniyor_{false};
    std::atomic<bool> yuklemeIptal_{false};
    std::atomic<bool> indirmeIptal_{false};

    bool calisiyor_ = false;
    bool isGeldi_ = false;                  // isleriYurut çalışırken yeniden çağrıldı: kuyruklara bir kez daha bakılır
    QList<Yukleme> yuklemeler_;
    QList<Yukleme> bekletilenler_;          // başka hesabın (ya da eşitleme kapanınca kalan) yüklemeleri: sahibi dönünce sürer
    QSet<QString> geciciler_;               // geciciEkle ile gelen, iş bitince silinecek paketler
    Yukleme onayBekleyen_;                  // yol boş: yok
    QString grupOnaySahibi_;                // aşağıdaki ikisinin hesabı
    QStringList onayBekleyenEklemeler_;     // onay penceresini bekleyen gruptan eklemeler
    QList<QPair<QString, QString>> onayBekleyenPaylasimlar_;   // ve paylaşmalar (kitap, ad)
    QString onayliHesap_;                   // kitap onayı bilinen hesap (sunucuAl'ın anahtarı); bilinmiyorsa boş
    QStringList kapatilacakOturumlar_;      // iptal edilen yüklemelerin sunucudaki oturumları
    QList<AsilIsi> asilIsleri_;
    std::atomic<bool> yukleniyor_{false};   // bir yükleme sürüyor (iptalEt(Yukleme) onu keser)
    bool yuklemeSuruyor_ = false;           // dosyayiYukle içinde (yeni tur anlamak için)
    std::atomic<bool> asilIptal_{false};
    std::atomic<bool> asilIniyor_{false};   // bir asıl indirme sürüyor (iptalEt(AsilIndirme) onu keser)

    QHash<QString, KitaplarimKaydi> kayitlar_;
    QSet<QString> silinenler_;                  // bu oturumda sunucudan sildiğimiz, listeden henüz düşmemiş
    QHash<QString, YerelDurum> yerel_;
    QHash<QString, QString> degerlendirilen_;   // kitap -> denetimi yapılmış paketOzeti
    QHash<QString, QString> denetlenecek_;      // kitap -> diskteki paketin özeti (kayıttakiyle aynı), denetim bekliyor
    QHash<QString, QString> guncelleOzeti_;     // "guncelle" sonucu veren paketOzeti (aynısı yeniden denenmez)
    QSet<QString> guncelleDenetimi_;            // yeniden açılışta "guncelle" kalan, diskteki kopyası denetlenecek
    QSet<QString> basarisiz_;                   // indirmesi başarısız: yenidenDene'ye dek beklenir
    QString indirilen_;                         // inmekte olan kitap
    mutable QMutex indirilenKilidi_;
    QString indirilenAtomik_;                   // indirilen_'in her iş parçacığından okunan kopyası
    QHash<QString, QString> sonHata_;           // kitap -> son bildirilen indirme hatası (ardışık aynısı bastırılır)
    // Dönüşümü yoklanan kitaplar. EPUB/TXT (yüklemeden sonra) her vuruşta, en çok yoklamaAzamiMs_ boyunca; PDF
    // (çevirisi süren ya da duraklamış, gruptan eklenen) pdfYoklamaAraMs_'de bir, süresiz.
    struct Yoklanan {
        qint64 baslangic = 0, sonYoklama = 0;   // ms
        bool pdf = false;
        QString sonDurum;                       // PDF: bilinen son durum (değişince eşitleme istenir)
    };
    QHash<QString, Yoklanan> donusenler_;
    // kitap -> diskteki kurulu özet işaretinin önbelleği ("" = işaret yok; A3-41). Kurulan paket kayıttakinden yeni
    // olabilir (indirilirken büyüdü); yeniden açılışta okunan kopya bununla tanınır.
    mutable QHash<QString, QString> kuruluOzet_;
    QHash<QString, QString> kopyaDenetlendi_;   // kitap -> kayıttan farklıyken denetlenip "hazır" sayılan kurulu özet
    QSet<QString> yalnizDenetlendi_;            // yalnizBurada kitaplardan bu oturumda bakılanlar
    bool cekmeBitti_ = false;
    std::optional<KitapKenari> kenar_;          // son listeyle gelen
    bool kenarBekliyor_ = false;
    QSet<QString> sunucusuzKalan_;              // gecmeyeniKoru'nun bıraktıkları: çekme bitene dek bakılmaz
    QHash<QString, QString> okunanAday_;        // kitap -> denetime okunan PDF kopyası olarak alınan kurulu özet
    QHash<QString, QString> ozetDegisti_;       // kitap -> sunucusu kayıttan önde çıkan paketOzeti (yeni kayıt beklenir)
    QTimer* yoklama_ = nullptr;

    std::function<qint64()> saat_;
    GrupOnbellegi grupOnbellegi_;
    GrupListesi grup_;
    QString grupHesabi_;                        // grup_'un ait olduğu hesap; boş: önbellek okunmadı
    bool grupIstendi_ = false;
    bool grupDesteklenmiyor_ = false;           // eski sunucu
    std::optional<qint64> grupSonDeneme_, grupSonBasari_;
    QSet<QString> hazirKapaklar_, bozukKapaklar_;   // bozuk: özeti tutmadı ya da çok büyük, bu oturumda yeniden istenmez
    QSet<QString> bekleyenKapaklar_;            // inemedi: sonraki yenilemede yeniden denenir
};

} // namespace kelam
