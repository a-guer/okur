#pragma once

// GUI tarafındaki vekil (QML tekili VeriVekili). Veri iş parçacığını (QThread "kelam-veri") kurar, VeriServisi'ni
// oraya taşır ve onunla yalnız kuyruklu çağrı/sinyalle konuşur; GUI iş parçacığında SQLite'a dokunmaz.
// QML ve C++ aynı örneği görür (ornek()).

#include "arayuz/VeriServisi.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/okuma/KitapDurumu.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

class QJSEngine;
class QQmlEngine;
class QThread;

namespace kelam {

// Ayarlar › Eşitleme durum satırı (Task 12). Öncelik: başka cihazda kapandı → `Eşitleme başka bir cihazda
// kapatıldı.`; alan doldu → `Eşitleme alanı doldu`; sunucu desteklemiyor → `Sunucu eşitlemeyi henüz
// desteklemiyor; …`; hiç eşitlenmemiş → `Henüz eşitlenmedi`; değilse `Son eşitleme: 2 Ara 14:05` (QLocale
// Turkish, yerel saat, `d MMM HH:mm`; Android EsitlemeMetinleri.tarih gibi son başka yıldansa `d MMM yyyy HH:mm`).
QString sonEsitlemeMetni(const EsitlemeDurumu& durum, qint64 simdi);

class VeriVekili : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool hazir READ hazir NOTIFY hazirDegisti)
    Q_PROPERTY(QString kurulumKimligi READ kurulumKimligi NOTIFY hazirDegisti)
    // {acik, son (ms ya da null), desteklenmiyor, baskaCihazdaKapandi, alanDoldu, calisiyor, bekleyen, cekmeBitti}
    Q_PROPERTY(QVariantMap esitlemeDurumu READ esitlemeDurumu NOTIFY esitlemeDurumuDegisti)
    // Bağlantı (Task 11; token yok): {bagli, satir ("<hesap> · <cihaz adı>"), parmakIzi, kullanici, ad, cihazAdi,
    // sunucuCihaz, reddedildi, sirDeposu ("anahtarZinciri" | "dosya" | "oturum" | "")}. Ayarlar ekranı (Task 12) gösterir.
    Q_PROPERTY(QVariantMap hesap READ hesap NOTIFY hesapDegisti)
    // "Sunumda görünsün" (Ayarlar › Eşitleme › Sunum): {gorunur (bağlı ve sunucu alıyor), acik (sunucu onayladı), kapaniyor
    // (kapatma daha ulaşmadı), belirsiz (açmanın yanıtı gelmedi: açık olabilir), ad (açıkken; bu bilgisayarda yazıldıysa)}.
    Q_PROPERTY(QVariantMap sunum READ sunum NOTIFY sunumDegisti)
    // Ayarlar › Eşitleme metinleri (C++ sabitlerinden; QML yinelemez): anahtar, kapali, simdiEsitle, esitleniyor,
    // kapatBaslik, kapatMetni, kapat, vazgec, kapatilamadi, herCihazda, herCihazdaMetni, herCihazdaDugme,
    // yalnizBurada, yalnizBuradaDugme, onceEsitle,
    // onayBaslik, onayMetni, onayKabul, onayRed, cikisBaslik, cikisYap, sirAnahtarZinciri, sirDosya, sirOturum.
    Q_PROPERTY(QVariantMap metinler READ metinler CONSTANT)
    // Kayıt/eşitleme sunucusu biliniyor mu (VeriServisi::baglantiVar: KELAM_SUNUCU ya da içe aktarılmış bağlantı
    // dosyası). Değilse eşitleme, plan, Takip raporu ve bağlanma ağa çıkmaz; Bağlan ekranı ve sözlük paneli içe aktarma
    // kartını gösterir (Task 3).
    Q_PROPERTY(bool baglantiVar READ baglantiVar NOTIFY baglantiDegisti)
    // Etkin kayıt sunucusunun adı (varsayilanSunucu: KELAM_SUNUCU, yoksa içe aktarılmış bağlantı dosyası; Ayarlar ›
    // Eşitleme: "Yüklü · <sunucu>"); bağlantı yoksa boş. baglantiOrtamdan: ortam değişkeni dosyanın önüne geçiyor.
    Q_PROPERTY(QString baglantiSunucusu READ baglantiSunucusu NOTIFY baglantiDegisti)
    Q_PROPERTY(bool baglantiOrtamdan READ baglantiOrtamdan NOTIFY baglantiDegisti)
    // Hesap var (okundu) ve bağlandığı kayıt sunucusu etkin olandan farklı (baglantiDosyasi::ayniSunucu): Ayarlar ›
    // Eşitleme'de kalıcı ipucu (çıkış yapıp yeniden bağlan). Saklanmaz; hesaptan ve bağlantıdan her değişimde
    // hesaplanır, yeniden açılışta da. Hesap okunmadan (baslat → hesapDegisti) false.
    Q_PROPERTY(bool baglantiSunucusuFarkli READ baglantiSunucusuFarkli NOTIFY baglantiSunucusuFarkliDegisti)

public:
    static constexpr int CIKIS_DONGUSU_MS = 2000;
    static VeriVekili* ornek();
    static VeriVekili* create(QQmlEngine*, QJSEngine*);   // QML tekil fabrikası → ornek()
    ~VeriVekili() override;

    // Çalışıyorsa önce durdurur; QThread kurar, VeriServisi'ni taşır, baslat'ı kuyruklu çağırır.
    void baslat(const QString& veriDizini);
    // İş parçacığını bitirir ve bekler; servis (ve Depo) veri iş parçacığında yok edilir. baslat() bunu
    // QCoreApplication::aboutToQuit'e de bağlar; yıkıcı ise süreli bekler (5 sn, aşılırsa uyarı).
    void durdur();
    VeriServisi* servis() const { return servis_; }
    // Kitap ekleme (Task 7): KitapServisi'nin kimlik kaynağı (veri servisi yoksa boş dönen kaynak; servisten bağımsız
    // yaşar) ve son Kitaplarım kayıtları (hazır olunca dolar, durdur() boşaltır; değişince kitaplarimDegisti).
    std::function<std::optional<VeriServisi::SunucuKimligi>()> kitapKimligiKaynagi() const;
    QList<KitaplarimKaydi> kitaplarim() const { return kitaplarim_; }
    // kitaplarim() ile birlikte okunan kenar; liste daha okunmadıysa boş.
    std::optional<KitapKenari> kitapKenari() const { return kitaplarimOkundu_ ? std::optional(kitapKenari_) : std::nullopt; }
    // Bu oturumda veri servisi Kitaplarım listesini okudu mu (boş liste de sayılır; durdur() sıfırlar). hazir() önce
    // gelir: arada boş kitaplarim() "liste yok" demektir, "kayıt yok" değil (istemci dalgası m1).
    bool kitaplarimOkundu() const { return kitaplarimOkundu_; }
    // Eklenen kitapların bilinen adları (silinenlerin son adı dahil; kitaplarimDegisti'den önce yenilenir). Tek kitapta
    // ad bilinmiyorsa "Silinmiş kitap": kullanıcıya ham kimlik gösterilmez.
    QHash<QString, QString> eklenenKitapAdlari() const { return kitaplarimAdlari_; }
    QString eklenenKitapAdi(const QString& kimlik) const;

    bool hazir() const { return hazir_; }
    // Okur sunucusunun bu açılıştaki ilk çekmesi bitti mi (Anytype yazma kapısının (c) koşulu; VeriServisi::sunucuCekmesiDegisti).
    bool sunucuCekmesiBitti() const { return sunucuCekmesi_ == 1; }
    // 0 bekleniyor, 1 bitti, 2 ulaşılamıyor (VeriServisi::sunucuCekmesiDegisti).
    int sunucuCekmesi() const { return sunucuCekmesi_; }
    // Veri oturumu: her baslat/durdur artırır (SozlukVekili ve IsaretVekili bekleyen yazımlarını bununla etiketler).
    quint64 nesil() const { return nesil_; }
    // Görev 9 düzeltme 3 (m3): veri servisinin hesap nesli, GUI'nin son duyduğu (kelimeTaslaklariGeldi ile gelir; önceki
    // hesabın verisi silinince artar). GUI'nin sözlük ve taslak yazımları bununla etiketlenir: silmeden önce kuyruğa girmiş
    // yazım yeni hesaba yazılmaz (VeriServisi::HER_HESAP).
    quint64 hesapNesli() const { return hesapNesli_; }
    QString kurulumKimligi() const { return kurulum_; }

    // Okuma yazımları veri iş parçacığına kuyruklanır (çalışmıyorsa düşer). Konum ve son okuma yazımları önbelleği
    // hemen (iyimser) günceller: veri iş parçacığı bir eşitleme döngüsünde ağ beklerken kitap yeniden açılırsa
    // kuyruktaki son konumdan açılır. Veri iş parçacığının sonucu gelince önbellek depodaki hâlle doğrulanır;
    // bekleyen yerel yazım varken gelen uzak bildirimler önbelleği eskitmez (sonuç zaten onları içerir).
    Q_INVOKABLE void konumYaz(const QString& kitap, const QString& konumJson, double ilerleme);
    Q_INVOKABLE void oturumYaz(const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum);
    Q_INVOKABLE void bolumOkundu(const QString& kitap, int bolum, qint64 simdi);   // Task 3: okunan_bolum kaydı
    // Ruling 8a: sayfa değişmeden kapanış (VeriServisi::sonOkumaYaz).
    Q_INVOKABLE void sonOkumaYaz(const QString& kitap, const QString& yedekKonumJson, double yedekIlerleme);
    // Tek cihazda açık (§5.5): false iken veri servisi kullanıcı verisi yazmaz (VeriServisi::kaydetmeAyarla). Servis
    // yokken de saklanır, baslat'ta uygulanır. Çağrı hemen etkilidir (atomik): ardından kuyruğa konan yazımlar yeni
    // kuralı görür. `sirayla`: servis kuralı, daha önce kuyruğa konan yazımlardan sonra uygular (kaydetmeyen kipe geçişte
    // bekleyen metinler yazılsın, P25); arada gelen yeni çağrı onu geçersiz kılar.
    void kaydetmeAyarla(bool kaydet, bool sirayla = false);
    bool kaydediyor() const { return kaydetme_; }
    // Okuyucu kitabı kapattı (zamanlayıcı bir döngü ister): kitapKapatildi yayılır.
    Q_INVOKABLE void kitapKapandi();
    // Okuyucu bir kitap açtı (Takip raporu, masaüstü Orman Task 13): kitapAcilisi yayılır.
    Q_INVOKABLE void kitapAcildi();
    // Canlı okuma (masaüstü Orman Task 14): okuyucu şu anki okumasını buradan verir, OrmanRaporcu buradan sorar
    // (okuyucu QML'de kurulur; raporcu main.cpp'de). Son kaydolan sahip geçerlidir; bırakan yalnız kendi kaydını
    // siler. okumaDegisti: okuyucunun okuma durumu değişti (duraklat / devam / boştan dönüş) → okumaDurumuDegisti.
    void canliKaynakAyarla(QObject* sahip, std::function<std::optional<CanliOkuma>()> kaynak);
    void canliKaynakBirak(QObject* sahip);
    std::optional<CanliOkuma> canliOkuma() const;
    void okumaDegisti();

    // Eşitleme. esitle bir döngü ister; kuyrukta bekleyen istek varsa onunla birleşir (en çok bir bekleyen + bir
    // çalışan döngü). Ağ ve SQLite yalnız veri iş parçacığında.
    Q_INVOKABLE void esitle(const QString& neden);
    Q_INVOKABLE void onayVer();
    Q_INVOKABLE void onayiGeriAl();
    // Task 11 "Şimdi değil": yalnız yerel ret (onay 0; gönderilmemişler bekler); sunucuya dokunmaz. Okur eşitlemeyi
    // reddettiğinde onayiGeriAl DEĞİL bu çağrılır (onayiGeriAl sunucudaki bütün eşitleme verisini siler).
    Q_INVOKABLE void onayiReddet();
    // Ayarlar'daki anahtarla açmak: onayVer ve ardından mutlaka bir döngü (aynı kuyruk çağrısında). esitle()'nin
    // birleştirmesi, kuyrukta onaydan önce bekleyen (Atlandi dönecek) bir isteğe yeni döngüyü yutturmaz.
    Q_INVOKABLE void esitlemeyiAc();
    // Ekran yardımcıları. esitlemeSatiri: esitlemeDurumu haritasından durum satırı (kapalıyken ve özel durum yoksa
    // "Kapalı. …"; değilse sonEsitlemeMetni, şimdiki saatle). cikisMetni: Çıkış penceresinin metni (bekleyen > 0
    // ise gönderilmemiş değişiklik cümlesiyle). parmakIziSatiri: "Anahtar parmak izi: …".
    Q_INVOKABLE QString esitlemeSatiri(const QVariantMap& durum) const;
    Q_INVOKABLE QString cikisMetni(int bekleyen) const;
    // Kapatma penceresinde yerel seçeneğin açıklaması (bekleyen > 0 ise bekleyecek değişiklik sayısıyla).
    Q_INVOKABLE QString yalnizBuradaMetni(int bekleyen) const;
    Q_INVOKABLE QString parmakIziSatiri(const QString& parmakIzi) const;
    QVariantMap metinler() const;
    // Task 11: kimlik (token yalnız bellekte ve veri iş parçacığında). Her çağrı kimlik neslini artırır: önceki
    // kimlikle başlamış döngünün 401'i yeni kimliği reddettirmez (kimlikReddedildi yayılmaz).
    void kimlikAyarla(const QUrl& sunucu, const QString& token, const QString& hesap = {});
    void kimlikSil();
    QVariantMap esitlemeDurumu() const;
    EsitlemeDurumu esitlemeDurumuHam() const { return esitlemeDurumu_; }
    // Sınamalar: sahte sunucu üreticisi (sonraki baslat'tan geçerli).
    void sunucuFabrikasiAyarla(VeriServisi::SunucuFabrikasi f) { fabrika_ = std::move(f); }
    // Sır deposu üreticisi (sonraki baslat'tan geçerli). main.cpp gerçek anahtar zinciri + 0600 dosya yedeğini verir;
    // verilmezse sır yoktur (sınamalar gerçek anahtar zincirine dokunmaz).
    void sirDeposuFabrikasiAyarla(VeriServisi::SirDeposuFabrikasi f) { sirFabrikasi_ = std::move(f); }
    // Sınamalar: veri iş parçacığının "şimdi"si (okuma günü, gün kaydı, rapor; sonraki baslat'tan geçerli). Boşsa
    // duvar saati.
    void saatAyarla(std::function<qint64()> saat) { saat_ = std::move(saat); }

    // Hesap (Task 11). baslat() hesabı her seferinde yeniden okutur (kimlik yalnız bellekte); okununca
    // hesapBelirlendi true olur ve hesapDegisti yayılır (veri iş parçacığı açılamadıysa da: bağlı değil).
    // baslatildi: bu süreçte veri iş parçacığı en az bir kez başlatıldı mı (başlatılmadıysa Bağlan kapısı yoktur).
    bool baslatildi() const { return baslatildi_; }
    bool hesapBelirlendi() const { return hesapBelirlendi_; }
    HesapBilgisi hesapBilgisi() const { return hesap_; }
    QVariantMap hesap() const;
    // Bağlan: kayıt, sırlar ve hesap değişimi veri iş parçacığında (VeriServisi::kayitOl) → kayitBitti. Veri iş
    // parçacığı çalışmıyorsa kayitBitti hemen (yerel hata) yayılır.
    void baglan(const QUrl& sunucu, const QString& kod, qint64 onayZamani);
    // kayitBitti(HesapDegisimi) sorusunun yanıtı; true ise sonuç yine kayitBitti ile gelir.
    void hesapDegisiminiYanitla(bool degistir);
    // Çıkış: kimlik, token, özel anahtar ve hesap.* silinir; veri kalır → hesapDegisti (bağlı değil).
    Q_INVOKABLE void cikisYap();
    QVariantMap sunum() const;
    // VeriServisi::sunumAc / sunumKapat, bağlı hesapla. Açmanın ve ad değişikliğinin sonucu sunumSonucu; kapatmada `sunum`
    // hemen "kapaniyor" olur.
    Q_INVOKABLE void sunumAc(const QString& ad) { sunumGonder(ad, false); }
    Q_INVOKABLE void sunumAdiniDegistir(const QString& ad) { sunumGonder(ad, true); }
    Q_INVOKABLE void sunumKapat();
    // GUI önbelleği: hazır olunca bütün `kitap` kayıtlarıyla dolar (kitapDurumlariYenilendi), sonra her
    // değişiklikle güncellenir (kitapDurumuDegisti). durdur() boşaltır.
    QHash<QString, KitapDurumu> kitapDurumlari() const { return kitapDurumlari_; }
    // Okuyucunun soluk sözlük boyaması için katlanmış yazılışlar (okuma modelinin boyamaKumesi, veri iş parçacığında
    // her sözlük özetiyle kurulur); hazır olunca dolar, değişince boyamaKumesiDegisti; durdur() boşaltır.
    QSet<QString> boyamaKumesi() const { return boyamaKumesi_; }
    // SozlukVekili'nin iyimser özetinden (rengi kaldır / renklendir): veri iş parçacığı ağ beklerken de sayfa hemen değişir.
    // Sonraki özetin kümesi üstüne yazar.
    void boyamaKumesiGoster(const QSet<QString>& kume);
    // Okudukça solan yazılışlar → adım 1–4 (SozlukOzeti::solmaAdimlari; tam renkliler yok). boyamaKumesi ile aynı kurallar.
    QHash<QString, int> solmaAdimlari() const { return solmaAdimlari_; }
    void solmaAdimlariGoster(const QHash<QString, int>& adimlar);
    // Sözlük özeti (SozlukVekili) veri iş parçacığından yeniden istenir → sozlukOzeti. Çalışmıyorsa yok sayılır.
    void sozlukOzetiIste();
    // İşaret özeti (IsaretVekili) veri iş parçacığından yeniden istenir → isaretOzeti. Çalışmıyorsa yok sayılır.
    void isaretOzetiIste();
    // Kaydedilmemiş kelime notu taslakları (Görev 9 düzeltme 2; KelimeTaslaklari.qml): yalnız bu cihazda kalıcı JSON
    // (VeriServisi::kelimeTaslaklariniYaz; kaydetmeyen kipte de yazılır, boş metin siler). kelimeTaslaklariniIste →
    // kelimeTaslaklariGeldi(json, false); hesap değişince kelimeTaslaklariGeldi("", true), sonra yeni hesabınkiler. Çalışmıyorsa yok sayılır. Yazım
    // hesapNesli ile etiketlenir (önceki hesabın taslakları yeni hesaba yazılmaz).
    Q_INVOKABLE void kelimeTaslaklariYaz(const QString& json);
    Q_INVOKABLE void kelimeTaslaklariniIste();
    // Defter taslakları (birleşme k5, Ö-1; DefterBekleyenleri): VeriServisi::defterTaslagiYaz (boş json siler; yazım
    // hesapNesli ile etiketlenir, M-1; yoldaki: sonucu bilinmeyen yazımın sırası, o düştüyse taslak silinmez, düşen metne döner).
    // defterTaslaklariniIste → defterTaslaklariGeldi(taslaklar, false); hesap değişince defterTaslaklariGeldi({}, true),
    // sonra yeni hesabınkiler.
    // Çalışmıyorsa yok sayılır.
    void defterTaslagiYaz(const QString& anahtar, const QString& json, const QString& eskiAnahtar = {}, quint64 yoldaki = 0);
    void defterTaslaklariniIste();
    // VeriServisi::yalnizBuradakiKitabiSil → kitaplarimDegisti. Çalışmıyorsa yok sayılır.
    void yalnizBuradakiKitabiSil(const QString& kitap);
    // Defter panelinin verisi istenir → defterVerisi. Çalışmıyorsa yok sayılır.
    void defterVerisiIste(const QString& kitap);
    // Anytype'tan gelen not değişikliği depoya yazıldı → VeriServisi::isaretlerDisaridanYazildi (anahtarlar: HLC'leri
    // gözlenecek `not` kayıtları, A2-30).
    void isaretlerDisaridanYazildi(const QStringList& anahtarlar = {});
    // Anytype'tan gelen kelime notu değişikliği depoya yazıldı → VeriServisi::sozlukDisaridanYazildi (Görev 7).
    void sozlukDisaridanYazildi(const QStringList& notlar = {});
    // Okuma planları (okuma araçları Task 9). planlariYenile: Plan ekranı açılınca; veri iş parçacığında
    // VeriServisi::planlariYenile(true) (son denemeden 10 sn geçtiyse sorar). Çalışmıyorsa yok sayılır.
    Q_INVOKABLE void planlariYenile();
    // Gün kaydı (masaüstü Orman Task 11): veri iş parçacığında VeriServisi::ormanGunleriniKaydet (eşitleme açık ve ilk
    // tam çekme bitmediyse orada hiçbir şey yapılmaz). Plan ekranı her hesabında çağırır. Çalışmıyorsa yok sayılır.
    void ormanGunleriniKaydet();
    // Takip'e rapor ve 19:00 devri gün kaydı (masaüstü Orman Task 13): veri iş parçacığında VeriServisi::ormanRaporla /
    // devirKaydi (OrmanRaporcu'nun istekleri, main.cpp bağlar). Çalışmıyorsa yok sayılır.
    void ormanRaporla(const RaporIstegi& istek);
    // VeriServisi::kayitGonderimiAyarla (sonraki baslat'tan geçerli) ve kayitSilmeleriniYap.
    void kayitGonderimiAyarla(std::shared_ptr<const KayitIzinleri> izinler, std::function<void(const KayitIsi&)> gonder)
    {
        kayitIzinleri_ = std::move(izinler);
        kayitGonder_ = std::move(gonder);
    }
    void kayitSilmeleriniYap();
    void devirKaydi(qint64 an);
    // Son plan verisi (planlar, gün özetleri, okuma süreleri); hazır olunca dolar, her değişiklikte planVerisiDegisti.
    // durdur() boşaltır.
    const PlanVerisi& planVerisi() const { return planVerisi_; }
    // Orman (masaüstü Orman Task 12): VeriServisi::ormanHazir'in son bildirdiği (eşitleme açık ve ilk tam çekme bitti);
    // değişince ormanHazirDegisti. durdur() false yapar. ormanHazirSabitle (yalnız sınamalar ve ekran görüntüsü)
    // servisin bildirdiğinin yerine geçer; nullopt sabitlemeyi kaldırır.
    bool ormanHazir() const { return ormanHazirSabit_.value_or(ormanHazir_); }
    void ormanHazirSabitle(std::optional<bool> hazir);
    // Her çağrıda okunur (önbellek yok).
    bool baglantiVar() const { return VeriServisi::baglantiVar(); }
    // Bağlantı dosyası içe aktarıldı (baglantiDosyasi::kaydet'ten sonra; Task 3'ün giriş noktası çağırır):
    // baglantiDegisti yayılır (adresler değişmiş olabilir: değer aynı kalsa da) ve bağlantı varsa bir eşitleme döngüsü
    // istenir (sonunda plan sorgusu). Adres ve anahtar her istekte yeniden okunduğundan başka bir şey yenilenmez.
    void baglantiYenile();
    QString baglantiSunucusu() const;
    bool baglantiOrtamdan() const;
    bool baglantiSunucusuFarkli() const { return sunucuFarkli_; }
    // Bağlantı dosyasını içe aktarır (Ayarlar, Bağlan ekranı, sözlük paneli; QML FileDialog'un yerel dosya adresi).
    // Dosya okunur ve doğrulanır (baglantiDosyasi::oku: en çok AZAMI_BOYUT); geçersizse hiçbir şey kaydedilmez, önceki
    // bağlantı yerinde kalır ve Türkçe hata döner. Geçerliyse ayar deposuna kaydedilir (baglantiDosyasi::kaydet),
    // baglantiYenile çağrılır ve "" döner. Kayıtlı bir hesap varsa ve dosyanın kayıt sunucusu hesabın bağlandığı
    // sunucudan farklıysa (baglantiDosyasi::ayniSunucu) ayrıca baglantiSunucuDegisti yayılır: hesap silinmez; eşitleme,
    // plan ve rapor okur yeniden bağlanana dek hesabın sunucusuna gider.
    Q_INVOKABLE QString baglantiIceAktar(const QUrl& dosya);

signals:
    void hazirDegisti();
    void acilamadi(const QString& neden);
    void kitapDurumuDegisti(const QString& kimlik);
    void kitapDurumlariYenilendi();
    void boyamaKumesiDegisti();
    void solmaAdimlariDegisti();
    // Veri iş parçacığının sözlük anlık görüntüsü (bu oturumun; eski oturumunkiler süzülür). SozlukVekili dinler.
    void sozlukOzeti(const kelam::SozlukOzeti& ozet);
    // Veri iş parçacığının işaret anlık görüntüsü (bu oturumun). IsaretVekili dinler.
    void isaretOzeti(const kelam::IsaretOzeti& ozet);
    void defterVerisi(const kelam::anytype::DefterVerisi& veri);
    void kelimeTaslaklariGeldi(const QString& json, bool silindi);
    // Kelime notu taslağının yazımı bitti (VeriServisi::kelimeTaslagiYazildi; SozlukVekili taslakNotuBitti diye yayar).
    void kelimeTaslagiYazildi(const QString& taslak, bool yazildi);
    void defterTaslaklariGeldi(const QVariantMap& taslaklar, bool silindi);
    void defterNotuYazildi(const QString& kitap, const QString& anahtar, const QString& metin);
    // Defter'in yazımı veri iş parçacığında yapılamadı (kaydetmeyen kip, depo hatası): metin yitmesin, Defter geri alır.
    // taslak, taslakJson: yerel depodaki taslağın anahtarı ve hâli (VeriServisi::defterNotuYazilamadi; M-3).
    void defterNotuYazilamadi(const QString& kitap, const QString& anahtar, const QString& metin, const QString& taban,
                              const QString& taslak, const QString& taslakJson, const QStringList& yaninda, quint64 yazim);
    void planVerisiDegisti();
    // planlariYenile veri iş parçacığına kuyruklandı (Plan ekranı açılınca; sınamalar dinler).
    void planlarIstendi();
    // ormanGunleriniKaydet veri iş parçacığına kuyruklandı (sınamalar dinler).
    void ormanKaydiIstendi();
    void ormanHazirDegisti();
    void esitlemeDurumuDegisti();
    void kimlikReddedildi();
    void sunucuCekmesiDegisti(int durum);
    void gidenDegisti(int bekleyen);
    // Kelime notu yazıldı ya da silindi (VeriServisi::kelimeNotuDegisti): kelimenin katlı anahtarı.
    void kelimeNotuDegisti(const QString& katliAnahtar);
    // `not`, `yer_imi` ya da `okunan_bolum` yazıldı (VeriServisi::anytypeKayitlariDegisti).
    void anytypeKayitlariDegisti();
    // Yalnız okuma değişti (VeriServisi::okumaKayitlariDegisti; okumaDurumuDegisti başka şeydir: canlı okuma).
    void okumaKayitlariDegisti();
    void okurHesabiDegisti();   // VeriServisi::okurHesabiDegisti
    void kitapKapatildi();
    void kitapAcilisi();
    void okumaDurumuDegisti();
    // Kapanış başladı (durdur; baslat'ın yeniden başlatması dahil): son eşitleme döngüsü kuyruğa girdi, veri iş
    // parçacığı henüz durmadı. Bu sinyale doğrudan bağlı kod kapanış raporunu kuyruğa ekleyebilir (o da
    // CIKIS_DONGUSU_MS'nin içinde gider). Kapanıştan önce gün kaydı her zaman kuyruğa girer (ormanGunleriniKaydet).
    void kapanisBasladi();
    // Takip'in atadığı planlar değişti (VeriServisi::planlarDegisti).
    void planlarDegisti();
    void kitaplarimDegisti();
    // onayiGeriAl'ın sonucu (her çağrıda bir kez; veri iş parçacığı çalışmıyorsa hemen false).
    void onayGeriAlindi(bool basarili);
    // Eşitleme bu anda kapandı (onay bu ya da başka cihazda geri alındı; VeriServisi::esitlemeKapandi): kapanış başına
    // bir kez, onay kapalı kaldıkça yinelenmez (Android kapanisiBitir kancası).
    void esitlemeKapandi();
    void hesapDegisti();
    void sunumDegisti();
    void sunumSonucu(bool basarili, const QString& ileti);
    void kayitBitti(const kelam::KayitSonucu& sonuc);
    // baglantiYenile: bağlantı dosyası içe aktarıldı (baglantiVar değişmiş olabilir).
    void baglantiDegisti();
    void baglantiSunucusuFarkliDegisti();
    // baglantiIceAktar: içe aktarılan kayıt sunucusu hesabın bağlandığından farklı (yeniden bağlanmak gerekecek).
    void baglantiSunucuDegisti();

private:
    explicit VeriVekili(QObject* ebeveyn = nullptr);
    void kapat(bool bildir, int sureMs = -1);   // sureMs < 0: kuyruk bitene dek bekler

    QThread* is_ = nullptr;
    VeriServisi* servis_ = nullptr;
    bool hazir_ = false;
    int sunucuCekmesi_ = 0;   // VeriServisi::sunucuCekmesiDegisti
    QString kurulum_;
    QHash<QString, KitapDurumu> kitapDurumlari_;
    QSet<QString> boyamaKumesi_;
    QHash<QString, int> solmaAdimlari_;
    PlanVerisi planVerisi_;
    QList<KitaplarimKaydi> kitaplarim_;
    KitapKenari kitapKenari_;
    bool kitaplarimOkundu_ = false;   // kitaplarimOkundu()
    QHash<QString, QString> kitaplarimAdlari_;   // durdurmada kalır; sonraki oturum kendi adlarıyla değiştirir
    bool ormanHazir_ = false;
    std::optional<bool> ormanHazirSabit_;
    void ormanHazirAyarla(bool hazir);
    QHash<QString, int> yerelBekleyen_;   // kitap → sonucu henüz gelmemiş yerel yazım sayısı
    void iyimserYaz(const QString& kitap, const QString& konumJson, double ilerleme);
    EsitlemeDurumu esitlemeDurumu_;
    VeriServisi::SunucuFabrikasi fabrika_;
    VeriServisi::SirDeposuFabrikasi sirFabrikasi_;
    std::function<qint64()> saat_;
    std::shared_ptr<const KayitIzinleri> kayitIzinleri_;
    std::function<void(const KayitIsi&)> kayitGonder_;
    QPointer<QObject> canliSahibi_;
    std::function<std::optional<CanliOkuma>()> canliKaynak_;
    bool baslatildi_ = false;
    bool hesapBelirlendi_ = false;
    HesapBilgisi hesap_;
    int sunumKapatmalari_ = 0;   // veri iş parçacığının daha almadığı kapatmalar: gecikmiş "açık" bilgisi onları ezmez
    void sunumGonder(const QString& ad, bool yalnizAd);
    bool sunucuFarkli_ = false;
    // sunucuFarkli_'yi hesap_ ve etkin sunucudan yeniden hesaplar; değiştiyse baglantiSunucusuFarkliDegisti.
    void sunucuFarkliGuncelle();
    quint64 kimlikNesli_ = 0;
    bool kaydetme_ = true;   // kaydetmeAyarla
    std::shared_ptr<std::atomic<quint64>> kapiSirasi_ = std::make_shared<std::atomic<quint64>>(0);
    quint64 nesil_ = 0;   // her baslat/durdur artırır; eski oturumun kuyruktaki sinyalleri yok sayılır
    quint64 hesapNesli_ = 0;   // hesapNesli(); her baslat'ta sıfır (yeni servis sıfırdan sayar)
};

} // namespace kelam
