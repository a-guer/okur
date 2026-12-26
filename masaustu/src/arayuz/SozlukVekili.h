#pragma once

// Sözlüğün GUI tarafı (QML tekili SozlukVekili; C++ ile ornek() paylaşılır). Okuma modeli (SozlukOzeti) veri iş
// parçacığında kurulur ve VeriVekili üzerinden anlık görüntü olarak gelir; GUI iş parçacığında SQLite'a dokunulmaz.
//
// İyimser önbellek: yerel yazımlar (bakış, madde açılışı, not, listeden çıkar) veri iş parçacığına kuyruklanır ve
// aynı anda son anlık görüntünün üstüne uygulanır; böylece veri iş parçacığı bir eşitleme döngüsünde ağ beklerken de
// sayılar ve "Geçtiği yerler" hemen güncellenir. Her yazım artan bir sıra alır; gelen anlık görüntü o ana dek
// işlenmiş en büyük sırayı taşır (SozlukOzeti::sonYazim) ve yalnız ondan büyük sıradaki bekleyenler yeniden uygulanır
// (iki kez sayılmaz). Veri iş parçacığı hazır değilse (çalışmıyor, açılıyor ya da depo açılamadı) yazım düşer (özet
// değişmez, bekleyende kalmaz). Veri iş parçacığı durunca (VeriVekili hazır değil) özet ve bekleyenler boşalır; her
// bekleyen ayrıca verildiği veri oturumuyla etiketlidir ve başka oturumun anlık görüntüsü gelince düşer.
//
// Ağ yanı (Task 6): sözlük sunucusu istemcisi ve yanıt önbelleği kendi iş parçacığında ("kelam-sozluk",
// SozlukServisi); baslat/durdur onu kurar ve bitirir. bak/tdvMadde/kubbealtiMadde bir istek kimliği döndürür ve sonuç
// sonra o kimlikle sinyal olarak gelir (çağıran eski isteğin geç cevabını kimlikle ayıklar). Bağlantı nabzı
// (SozlukNabzi) GUI'de; yoklaması sözlük iş parçacığında.

#include "arayuz/SozlukNabzi.h"
#include "cekirdek/sozluk/SozlukIstemci.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/sozluk/TdvHtml.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <optional>

class QJSEngine;
class QQmlEngine;
class QThread;

namespace kelam {

class SozlukServisi;
class VeriVekili;

class SozlukVekili : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Görünen özet her değiştiğinde artar (QML bağları bununla yenilenir).
    Q_PROPERTY(quint64 surum READ surum NOTIFY ozetDegisti)
    // Bu veri oturumunun ilk anlık görüntüsü geldi mi (Görev 9 düzeltme 3, Y1): gelmeden "sözcüğün kaydı yok" denmez.
    Q_PROPERTY(bool ozetHazir READ ozetHazir NOTIFY ozetDegisti)
    // Sözlük sunucusuna bağlantı (SozlukNabzi::Baglanti: 0 bilinmiyor, 1 var, 2 yok).
    Q_PROPERTY(int baglanti READ baglanti NOTIFY baglantiDegisti)
    // Sözlük ağ izni (bkz. agIzinli): bir kerelik bildirim bekleniyor mu, sözlük kapalı mı tutuluyor.
    Q_PROPERTY(bool onayBekliyor READ onayBekliyor NOTIFY agDurumuDegisti)
    Q_PROPERTY(bool agKapali READ agKapali NOTIFY agDurumuDegisti)
    // Bildirimin metinleri (OnayMetinleri.h; QML'de yinelenmez): baslik, giris, metin, tamam, kapaliTut.
    Q_PROPERTY(QVariantMap onayMetinleri READ onayMetinleri CONSTANT)

public:
    static SozlukVekili* ornek();                          // VeriVekili::ornek()'e bağlı
    static SozlukVekili* create(QQmlEngine*, QJSEngine*);   // QML tekil fabrikası → ornek()
    // Varsayılan kurucu yok (bilerek): QML tekili create() ile kurulsun (Ayarlar'daki not).
    explicit SozlukVekili(VeriVekili* veri, QObject* ebeveyn = nullptr);
    ~SozlukVekili() override;

    // Sözlük iş parçacığı ("kelam-sozluk"): çalışıyorsa önce durdurur; önbellek <veriDizini>/sozluk-onbellek.sqlite.
    // Kendini QCoreApplication::aboutToQuit → durdur'a bağlar.
    void baslat(const QString& veriDizini);
    // Süren istekleri keser, iş parçacığını bitirir ve en çok 5 sn bekler; nabız durur. Bekleyen isteklerin cevabı
    // gelmez.
    void durdur();
    bool calisiyor() const { return is_ != nullptr; }
    // Sınamalar: sunucu adresi üreticisi (sonraki baslat'tan geçerli); verilmezse SozlukIstemci::varsayilanAdres.
    void adresAyarla(std::function<QUrl()> adres) { adres_ = std::move(adres); }
    // Sınamalar: yazımların duvar saati (verilmezse QDateTime::currentMSecsSinceEpoch).
    void sinamaSaat(std::function<qint64()> saat) { saat_ = std::move(saat); }
    SozlukServisi* servis() const { return servis_; }
    // Eklenen kitapların adları (VeriVekili::eklenenKitapAdlari): "Geçtiği yerler" etiketi için.
    QHash<QString, QString> eklenenKitapAdlari() const;

    // Ağ izni. Sözlüksüz 0.1.0'la bağlanmış kurulum (hesap bağlı, Ayarlar.sozlukOnaySurumu < SozlukOnayiMetinleri::
    // SURUM) bir kerelik bildirimi onaylayana dek (onayBekliyor) ya da "Sözlüğü kapalı tut" seçildiyse (agKapali,
    // Ayarlar.sozlukKapali) sözlük sunucusuna hiçbir istek gitmez: bakış ve madde istekleri yalnız yerel önbellekten
    // (yoksa Ulaşılamadı), nabız yoklaması başarısız döner (sağlık isteği verilmez). Bağlı olmayan kurulumda bildirim
    // beklenmez: Bağlan akışı güncel onay metnini gösterir ve sürümü yazar.
    bool onayBekliyor() const;
    bool agKapali() const;
    bool agIzinli() const { return !onayBekliyor() && !agKapali(); }
    // Bildirimin düğmeleri: true "Tamam" (sözlük açık), false "Sözlüğü kapalı tut"; ikisi de sürümü yazar.
    Q_INVOKABLE void sozlukOnayi(bool acik);
    // "Sözlüğü kapalı tut"tan dönüş (Lügat panelinin "Sözlüğü aç" düğmesi): Ayarlar.sozlukKapali false.
    Q_INVOKABLE void sozluguAc();
    static QVariantMap onayMetinleri();

    // Sözlük istekleri: kimlik döner, sonuç sonra o kimlikle gelir (hiçbir zaman bu çağrının içinde). Sözlük iş
    // parçacığı çalışmıyorsa ya da ağ izni yoksa (agIzinli) sonuç Ulaşılamadı'dır.
    quint64 bak(const BakIstegi& istek, bool kayitsiz, bool yalnizOnbellek = false);   // → bakildi
    quint64 ifade(const BakIstegi& istek);    // söz öbeği (/v1/ifade) → ifadeGeldi
    quint64 tdvMadde(const QString& slug);                // sabit = ozet().tdvAcildi(slug) → tdvGeldi
    quint64 kubbealtiMadde(const QString& id);            // → kubbealtiGeldi
    // Kelime kartının Kubbealtı manası → kubbealtiGeldi. Açılış saymaz. Önce önbellek (madde, yoksa bakış ya da öbek cevabındaki);
    // yoksa ag ise sunucu, değilse Ulaşılamadı. Kartın sözü madde içi deyimse yalnız onunki (SozlukServisi::kubbealtiMana).
    quint64 kubbealtiMana(const QString& id, const KartSozu& soz, bool ag);
    // Kayıtta tanımı olmayan TDV maddesinin kısa manası → tdvGeldi (TdvGorunumu::kisa); aynı sıra. Açılış saymaz, sabitlemez.
    quint64 tdvMana(const QString& slug, bool ag);
    // Büyük pencerenin yükleme yolu (Android BuyukPencere.ac / yenidenDene): say ise ÖNCE maddeAcildi (sayı +1,
    // iyimser yazım; TDV'de sabitleme), SONRA tdvMadde / kubbealtiMadde — TDV isteği böylece sabit = true taşır.
    // site "tdv" ya da "kubbealti"; başka site ya da boş kimlik → 0 (istek yok).
    Q_INVOKABLE quint64 maddeYukle(const QString& site, const QString& maddeId, bool say);

    int baglanti() const { return baglanti_; }
    // Bağlantı nabzı (okuma ekranı açıkken): 20 sn'de bir GET /v1/saglik.
    Q_INVOKABLE void nabizBaslat();
    Q_INVOKABLE void nabizDurdur();
    // Nabız çalışıyor mu (sınamalar: Okuma ekranından çıkınca durmalı).
    Q_INVOKABLE bool nabizCalisiyor() const;
    // Yalnız --ekran-al: bağlantı durumu sabitlenir, nabız onu değiştirmez.
    void baglantiSabitle(int durum);

    quint64 surum() const { return surum_; }
    bool ozetHazir() const { return ozetHazir_; }
    // Son anlık görüntü + sırası anlık görüntünün sonYazim'ından büyük bekleyen iyimser yazımlar.
    const SozlukOzeti& ozet() const { return gorunen_; }
    // Verilen son yazım sırası ve henüz anlık görüntüye girmemiş yazım sayısı (sınamalar ve tanılama).
    quint64 yazimSayaci() const { return sira_; }
    int bekleyenYazimSayisi() const { return int(bekleyen_.size()); }

    // Bakış kaydı (Lügat paneli sonucu gösterince); bakış anahtarı burada üretilir (UUID, küçük harf).
    void bakisKaydet(const BakSonucu& sonuc, const QString& basilan, const std::optional<BakisYeri>& yer);
    // Büyük pencere açıldı: bu cihazın payı +1; TDV ise gizlilik kalkar ve önbellekteki tam metin sabitlenir.
    Q_INVOKABLE void maddeAcildi(const QString& site, const QString& maddeId);
    // Notu yazar ve anahtarını döndürür (notAnahtari boşsa yeni UUID). Metin boşsa ya da sözcük anahtarı geçersizse
    // hiçbir şey yazılmaz ve boş dize döner (silmek için notSil).
    Q_INVOKABLE QString notKaydet(const QString& sozcuk, const QString& notAnahtari, const QString& metin);
    Q_INVOKABLE void notSil(const QString& notAnahtari);
    // Görev 9 düzeltme 3 (m1): kaydedilmemiş kelime notu taslağının yazımı/silmesi (KelimeTaslaklari, LugatDenetleyici).
    // notKaydet/notSil gibi; ek olarak taslak kimliği taşır: veri iş parçacığı not gerçekten yazılınca taslağı aynı işlemde
    // yerel depodan düşürür ve sonucu taslakNotuBitti(taslak, yazildi) ile bildirir (reddedildi, veritabanı hatası, kapı
    // kapalı ya da önceki hesabın yazımı: false). Kuyruğa girmezse boş dize / false döner ve sonuç gelmez.
    Q_INVOKABLE QString taslakNotuYaz(const QString& sozcuk, const QString& notAnahtari, const QString& metin,
                                      const QString& taslak);
    Q_INVOKABLE bool taslakNotuSil(const QString& notAnahtari, const QString& taslak);
    // TDV listesinden çıkar (gizle); önbellekteki tam metnin sabitliği kalkar (LRU'ya döner).
    Q_INVOKABLE void listedenCikar(const QString& tdvId);
    // Kelimenin rengi (SozlukOzeti::renkDurumu): görünen özet ve okuyucunun boya kümesi hemen değişir.
    // false: yazılmadı (değişecek bir şey yok ya da veri iş parçacığı hazır değil).
    bool rengiKaldir(const QString& kelime);
    bool rengiGeriGetir(const QString& kelime);
    // Kelime kartının düğmesi (kural: KelimeTekrar.h): görünen özetteki kayıt hemen değişir. false: yazılmadı (sözcüğün kaydı
    // yok ya da veri iş parçacığı hazır değil).
    bool tekrarBas(const QString& sozcuk, kelime_tekrar::Dugme dugme);
    // Son basışı geri alır: kayıt hâlâ `beklenen` ise `onceki` olur. false: arada değişti ya da yazılamadı.
    bool tekrarGeriAl(const QString& sozcuk, const TekrarKaydi& beklenen, const TekrarKaydi& onceki);
    // Yazımların duvar saati (sinamaSaat; kart sırası da bununla hesaplanır).
    qint64 simdi() const;
    // Bütün cihazların payları toplamı (görünen özetten).
    Q_INVOKABLE int acilisSayisi(const QString& site, const QString& maddeId) const;
    // Sözcük kaydının Anytype tarafındaki kimlikleri (görünen özetten; Lügat paneli, Anytype Aşama 2 Görev 9):
    // {katliAnahtar: Kelime sayfasının anahtarı, notAnahtari: en yeni notun anahtarı (LugatDenetleyici::notMetni'nin notu;
    // not yoksa yok)}. Kayıt yoksa boş harita.
    Q_INVOKABLE QVariantMap sozcukKimlikleri(const QString& sozcuk) const;
    // Notun görünen hâli (Görev 9 düzeltme 2; bekleyen kelime notu taslağı yazılırken arada değişmiş mi): {sozcuk, metin};
    // not yoksa (silinmiş ya da hiç olmamış) boş harita.
    Q_INVOKABLE QVariantMap notBilgisi(const QString& notAnahtari) const;
    // Veri servisi kullanıcı verisi yazıyor mu (VeriVekili::kaydediyor; tek cihazda açık §5.5). Veri vekili yoksa false.
    bool kaydediyor() const;

signals:
    void ozetDegisti();
    void baglantiDegisti();
    void agDurumuDegisti();
    void bakildi(quint64 istek, const kelam::PencereDurumu& durum);
    void ifadeGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::IfadeSonucu& sonuc);
    void tdvGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::TdvGorunumu& gorunum);
    void kubbealtiGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::KubbealtiMadde& madde);
    void taslakNotuBitti(const QString& taslak, bool yazildi);

private:
    bool yaz(IyimserYazim y);   // false: düştü (kuyruğa girmedi)
    bool renkYaz(IyimserYazim::Tur tur, const QString& kelime);
    void sabitle(const QString& anahtar, bool sabit);
    void saglikIste(std::function<void(bool)> geri);
    void baglantiYap(int durum);
    void anlikGoruntu(const SozlukOzeti& ozet);
    void bosalt();
    void yenidenKur();
    void agDurumunuYenile();

    QPointer<VeriVekili> veri_;
    SozlukOzeti taban_;                // son anlık görüntü
    // Bekleyen yazım ve verildiği veri oturumu (VeriVekili::nesil). Anlık görüntü başka oturumdan gelirse o oturumun
    // olmayan bekleyenler düşer: eski oturumun kuyruğu ya işlendi (depoda, yeni görüntüde zaten var) ya da kayboldu.
    struct Bekleyen {
        IyimserYazim yazim;
        quint64 nesil = 0;
    };
    QList<Bekleyen> bekleyen_;         // sira > taban_.sonYazim
    SozlukOzeti gorunen_;
    quint64 sira_ = 0;
    qint64 sonZaman_ = 0;   // yaz(): son yazımın zamanı (kesin artan)
    std::function<qint64()> saat_;   // yalnız sınama
    quint64 surum_ = 0;
    bool ozetHazir_ = false;   // bu veri oturumunda anlık görüntü geldi

    // Sözlük iş parçacığı
    std::function<QUrl()> adres_;
    QThread* is_ = nullptr;
    SozlukServisi* servis_ = nullptr;
    quint64 sozlukNesli_ = 0;   // her baslat/durdur artırır: eski iş parçacığının geç sinyalleri yok sayılır
    quint64 istekSayaci_ = 0;
    QList<std::function<void(bool)>> saglikBekleyen_;   // sırayla (servis cevapları sırayla verir)
    SozlukNabzi* nabiz_ = nullptr;
    int baglanti_ = SozlukNabzi::Bilinmiyor;
    bool baglantiSabit_ = false;
    bool onayBekliyor_ = false, agKapali_ = false;   // son bildirilen ağ durumu
};

} // namespace kelam
