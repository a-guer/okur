#pragma once

// Görünüm ayarları (QML tekili Ayarlar; C++ ile ornek() paylaşılır). Yalnız bu bilgisayarda: QSettings, grup
// "gorunum"; eşitlenmez. Değerler yazarken de okurken de sınırlanır (elle bozulmuş dosya da güvenle okunur).
// Dosya: KELAM_AYAR_DOSYASI (sınamalar) ya da kullanıcı yapılandırma dizininde kelam-okur/kelam-okur.ini.

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <memory>

class QJSEngine;
class QQmlEngine;
class QSettings;

namespace kelam {

class KayitIzinleri;

class Ayarlar : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // 0 açık (t04), 1 koyu (t11), 2 sistem; varsayılan 2. Başka değer yok sayılır.
    Q_PROPERTY(int temaKipi READ temaKipi WRITE temaKipiAyarla NOTIFY degisti)
    // Okuma alanının teması: -1 uygulama temasını izle (açık → Aydınlık, koyu → Karanlık; varsayılan), 0 Aydınlık,
    // 1 Sepya, 2 Karanlık, 3 Parşömen, 4 Adaçayı, 5 Kül, 6 Kestane, 7 Gece. Okuma ekranının çerçevesi onu izler (Tema),
    // öteki ekranlar izlemez.
    Q_PROPERTY(int okumaTemasi READ okumaTemasi WRITE okumaTemasiAyarla NOTIFY degisti)
    // 0 Literata, 1 Herkul Souven, 2 Lora; varsayılan 2 (anahtar yoksa ya da geçersizse).
    Q_PROPERTY(int kitapYazisi READ kitapYazisi WRITE kitapYazisiAyarla NOTIFY degisti)
    Q_PROPERTY(int punto READ punto WRITE puntoAyarla NOTIFY degisti)            // 15..27 px; 19
    Q_PROPERTY(double satir READ satir WRITE satirAyarla NOTIFY degisti)         // 1.2..2.2, 0.05 adım; 1.85
    Q_PROPERTY(bool ikiYana READ ikiYana WRITE ikiYanaAyarla NOTIFY degisti)     // true
    // Metin sütununun genişliği: 0 Otomatik (varsayılan), −1 Tam, 560..1600 px ("gorunum/metinGenisligi"; ekrandaki ölçü
    // OkumaOlculeri'nden). Yazarken eski sürümün anahtarı da ("gorunum/sayfaGenisligi") en yakın basamakla yazılır; okurken
    // ikisi çelişirse son seçim eskisidir (eski sürümde değiştirilmiş). Okurken hiçbir şey yazılmaz.
    Q_PROPERTY(int metinGenisligi READ metinGenisligi WRITE metinGenisligiAyarla NOTIFY degisti)
    // Eski biçim: 0 Dar, 1 Normal, 2 Geniş (metinGenisligi'nin en yakın basamağı; yazınca 560 / 660 / 780) ve pencereden
    // bağımsız ölçü (px; Otomatik 660, Tam 1600). Yalnız Okur Sunum kullanır.
    Q_PROPERTY(int sayfaGenisligi READ sayfaGenisligi WRITE sayfaGenisligiAyarla NOTIFY degisti)
    Q_PROPERTY(int metinOlcusu READ metinOlcusu NOTIFY degisti)
    Q_PROPERTY(bool kagitDokusu READ kagitDokusu WRITE kagitDokusuAyarla NOTIFY degisti)   // false
    Q_PROPERTY(bool ciftSayfa READ ciftSayfa WRITE ciftSayfaAyarla NOTIFY degisti)   // false
    // Bakılan kelimelerin altını çiz (okuyucuda kesik çizgi); "gorunum/boyama", varsayılan true.
    Q_PROPERTY(bool boyama READ boyama WRITE boyamaAyarla NOTIFY degisti)
    // Okudukça renk solsun (tasarım 2026-12-26 Okur Sunum §5): bakılan kelimeler dolguyla boyanır, dolgu okundukça solar;
    // "gorunum/solma", varsayılan false. `boyama` kapalıyken etkisizdir.
    Q_PROPERTY(bool solma READ solma WRITE solmaAyarla NOTIFY degisti)
    // Sözlük bildiriminin görülen sürümü ("sozluk/onaySurumu", varsayılan 0; SozlukOnayiMetinleri::SURUM) ve
    // "Sözlüğü kapalı tut" ("sozluk/kapali", varsayılan false: sözlük sunucusuna hiç gidilmez). Yalnız bu bilgisayarda.
    Q_PROPERTY(int sozlukOnaySurumu READ sozlukOnaySurumu WRITE sozlukOnaySurumuAyarla NOTIFY degisti)
    Q_PROPERTY(bool sozlukKapali READ sozlukKapali WRITE sozlukKapaliAyarla NOTIFY degisti)
    // Hesap (paylaşım) onayı metninin görülen sürümü ("hesap/onaySurumu", varsayılan 0; HesapOnayiMetinleri::SURUM):
    // eski metinle bağlanmış kuruluma bir kerelik plan bildirimi. Yalnız bu bilgisayarda.
    Q_PROPERTY(int hesapOnaySurumu READ hesapOnaySurumu WRITE hesapOnaySurumuAyarla NOTIFY degisti)
    // Takip'e paylaşım (masaüstü Orman Task 14; Android'de de cihaz başına). "Notlarımı sorumlumla paylaş"
    // ("hesap/notPaylasimi", varsayılan true, Android gibi). "Şu an okuduğum kitabı paylaş": kabul edilen canlı
    // paylaşım metninin sürümü ("hesap/canliPaylasimOnaySurumu", varsayılan 0; CanliPaylasimMetinleri::SURUM);
    // canliPaylasim bu sürüm güncel metninkine yetişmişse açıktır. Açmak metni kabul etmektir (güncel sürüm yazılır),
    // kapatmak 0 yazar.
    Q_PROPERTY(bool notPaylasimi READ notPaylasimi WRITE notPaylasimiAyarla NOTIFY degisti)
    Q_PROPERTY(int canliPaylasimOnaySurumu READ canliPaylasimOnaySurumu WRITE canliPaylasimOnaySurumuAyarla
                   NOTIFY degisti)
    Q_PROPERTY(bool canliPaylasim READ canliPaylasim WRITE canliPaylasimAyarla NOTIFY degisti)
    // Kitabı grupla paylaşırken son yazılan ad ("kitap/sonPaylasimAdi", varsayılan boş; paylasimAdi kuralıyla yazılır).
    Q_PROPERTY(QString sonPaylasimAdi READ sonPaylasimAdi WRITE sonPaylasimAdiAyarla NOTIFY degisti)
    // R22: Kütüphane'deki boş raf ipucu kalıcı olarak kapandı ("kitap/ipucuKapandi", varsayılan false; yalnız bu
    // bilgisayarda). × ile, ilk başarılı eklemede ya da raf ilk kez dolu gelince konur (KitapVekili); bir kez yazılır,
    // uygulamada geri açılmaz. Kurucuda (QML'den önce) okunur: ipucu bayrak bilinmeden görünmez.
    Q_PROPERTY(bool kitaplarimIpucuKapandi READ kitaplarimIpucuKapandi NOTIFY degisti)

public:
    static constexpr int PUNTO_EN_AZ = 15, PUNTO_EN_COK = 27;
    static constexpr double SATIR_EN_AZ = 1.2, SATIR_EN_COK = 2.2, SATIR_ADIM = 0.05;

    static Ayarlar* ornek();
    static Ayarlar* create(QQmlEngine*, QJSEngine*);   // QML tekil fabrikası → ornek()
    // Boş dosya: KELAM_AYAR_DOSYASI ya da varsayılan konum. Varsayılan kurucu yok (bilerek): olsaydı QML tekili
    // create() yerine kendi örneğini kurardı (qqmlprivate.h singletonConstructionMode) ve QML'in yazdığı ayarlar
    // C++'taki ornek()'e (Tema, okuyucu) ulaşmazdı.
    explicit Ayarlar(const QString& dosya, QObject* ebeveyn = nullptr);
    ~Ayarlar() override;

    int temaKipi() const { return temaKipi_; }
    int kitapYazisi() const { return kitapYazisi_; }
    int okumaTemasi() const { return okumaTemasi_; }
    int punto() const { return punto_; }
    double satir() const { return satir_; }
    bool ikiYana() const { return ikiYana_; }
    int metinGenisligi() const { return metinGenisligi_; }
    int sayfaGenisligi() const;
    int metinOlcusu() const;
    bool kagitDokusu() const { return kagitDokusu_; }
    bool ciftSayfa() const { return ciftSayfa_; }
    bool boyama() const { return boyama_; }
    bool solma() const { return solma_; }
    int sozlukOnaySurumu() const { return sozlukOnaySurumu_; }
    bool sozlukKapali() const { return sozlukKapali_; }
    int hesapOnaySurumu() const { return hesapOnaySurumu_; }
    bool notPaylasimi() const { return notPaylasimi_; }
    int canliPaylasimOnaySurumu() const { return canliPaylasimOnaySurumu_; }
    bool canliPaylasim() const;
    QString sonPaylasimAdi() const { return sonPaylasimAdi_; }
    bool kitaplarimIpucuKapandi() const { return kitaplarimIpucuKapandi_; }

    void temaKipiAyarla(int kip);
    void kitapYazisiAyarla(int yazi);
    void okumaTemasiAyarla(int tema);
    void puntoAyarla(int punto);
    void satirAyarla(double satir);
    void ikiYanaAyarla(bool acik);
    void metinGenisligiAyarla(int genislik);
    void sayfaGenisligiAyarla(int basamak);
    void kagitDokusuAyarla(bool acik);
    void ciftSayfaAyarla(bool acik);
    void boyamaAyarla(bool acik);
    void solmaAyarla(bool acik);
    void sozlukOnaySurumuAyarla(int surum);
    void sozlukKapaliAyarla(bool kapali);
    void hesapOnaySurumuAyarla(int surum);
    void notPaylasimiAyarla(bool acik);
    void canliPaylasimOnaySurumuAyarla(int surum);
    void canliPaylasimAyarla(bool acik);
    void sonPaylasimAdiAyarla(const QString& ad);
    void kitaplarimIpucunuKapat();   // bir kez yazar; sonraki çağrılar bir şey yapmaz
    // Yalnız sınamalar: bayrağı siler (uygulamada ipucu hiç geri açılmaz).
    void kitaplarimIpucunuSinamadaSifirla();

    // Ayarlar'ın tema kartı: uygulama teması (0..2), okuma temasını da izlemeye (−1) döndürür. İki ayar tek `degisti` ile
    // (arada yarım durum görülmez); geçersiz değer yok sayılır. Aa panelinin okuma teması yalnız okumaTemasi'nı yazar.
    Q_INVOKABLE void temaKipiSec(int kip);
    // Eski sürümün (kitap-k5) kaydedilemeyen not taslağı (kitap başına, her kitapta: eklenen ve külliyat; yalnız bu cihazda;
    // "notTaslaklari/<kitap>"). Boş metin taslağı siler. Birleşmeden (k5 → anytype) beri yeni taslak yazılmaz: açılışta
    // DefterBekleyenleri Defter taslağına taşır (I-1), yerel depoya yazıldığı görülünce buradan siler.
    Q_INVOKABLE QString notTaslagi(const QString& kitap) const;
    Q_INVOKABLE void notTaslagiYaz(const QString& kitap, const QString& metin);
    QHash<QString, QString> notTaslaklari() const;   // kitap → taslak (hepsi)
    void notTaslaklariniHepsiniSil();                // hesap verisi silinince (M-4): külliyatınki de
    // m1: kaydı kalmayan eklenen kitabın ("u-") taslağına hiçbir ekrandan ulaşılmaz: [kitaplar] dışındakiler silinir
    // (KitapVekili, her okunmuş kayıt listesinde; Android KitaplarimAdAlani.uzlastir). Eşitleme kapanınca eklenen
    // kitapların hepsi (Android eklenenKitaplarinkiniSil). Külliyat kitabının taslağı ikisinde de kalır (m6).
    void notTaslaklariniSuz(const QSet<QString>& kitaplar);
    // PDF_TARANMIS (Görev 14, S12): taranmış PDF'in uyarısı bu cihazda her kitapta bir kez ("taranmisGosterildi/<kimlik>";
    // eşitlenmez). Bant ekrana çıkınca yazılır (görülmeden harcanmaz).
    Q_INVOKABLE bool taranmisGosterildi(const QString& kitap) const;
    Q_INVOKABLE void taranmisGosterildiYaz(const QString& kitap);
    void taranmisGosterildiSil(const QString& kitap);   // sınamalar ve ekran alma (her görüntüde ilk açılış)
    void notTaslaklariniSil();

    // Okuma süreleri ve hata özetleri paylaşımı ("kayit/<hesap>/…"; seçim hesabındır, varsayılan kapalı). İş parçacığı güvenli
    // okunur; yalnız GUI iş parçacığı değiştirir ve değişiklik hemen diske geçer.
    std::shared_ptr<KayitIzinleri> kayitIzinleri() const { return kayitIzinleri_; }

    static int puntoSinirla(int punto);
    static double satirSinirla(double satir);   // en yakın 0.05 adıma yuvarlar, sınırlar

signals:
    void degisti();

private:
    void yaz(const QString& anahtar, const QVariant& deger);              // "gorunum/<anahtar>"
    void tamYaz(const QString& tamAnahtar, const QVariant& deger);

    std::unique_ptr<QSettings> ayar_;
    std::shared_ptr<KayitIzinleri> kayitIzinleri_;
    int temaKipi_ = 2;
    int kitapYazisi_ = 2;
    int okumaTemasi_ = -1;
    int punto_ = 19;
    double satir_ = 1.85;
    bool ikiYana_ = true;
    int metinGenisligi_ = 0;
    bool kagitDokusu_ = false;
    bool ciftSayfa_ = false;
    bool boyama_ = true;
    bool solma_ = false;
    int sozlukOnaySurumu_ = 0;
    bool sozlukKapali_ = false;
    int hesapOnaySurumu_ = 0;
    bool notPaylasimi_ = true;
    int canliPaylasimOnaySurumu_ = 0;
    QString sonPaylasimAdi_;
    bool kitaplarimIpucuKapandi_ = false;
};

} // namespace kelam
