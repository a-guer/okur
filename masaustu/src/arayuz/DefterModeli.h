#pragma once

// Defter panelinin listesi (Anytype Aşama 1 Task 8, tasarım §5.2): kitabın okundukça büyüyen kaydı. Anytype'tan değil,
// kitap sayfasıyla aynı planla (anytype::planla) Okur verisinden çizilir; Anytype bağlı değilken de çalışır.
//
// Satırlar (`tur`): "yerimi_baslik" ve altında "yerimi"ler; sonra plan bölümleri: "bolum" (kapalı başlar) | "okunmadi",
// açık bölümün metni "metin" satırlarında (BolumHtml; bir satır en çok ~14 blok: uzun bölüm tembel kurulur), bölümün
// notları "not".
//
// İş bölümü: külliyat okuma ve planlama havuzda (QtConcurrent), depo okuma veri iş parçacığında (VeriVekili::
// defterVerisiIste); GUI iş parçacığında yalnız satır farkı uygulanır. Yenilenme satırları yerinde tutar (kimliğe göre ekle/
// sil/değiş): yazılan alan, açık bölüm ve kaydırma yeri korunur.
//
// Not metni: düzenleme sürerken kullanıcının yazdığı; yoksa biçimli hâli (anytype::DefterNotu; düz hâli `not.note`'la
// aynıysa); o da yoksa `not.note` (telefondan gelmiş, Anytype'a henüz yazılmamış metin). notYaz YAZIM_MS sonra kaydeder
// (sürekli yazarken en çok ENCOK_MS): not kaydı, biçimli hâli ve `not_yaz` işi (VeriServisi::defterNotuYaz).
// Düzenleme sürerken not başka yoldan değişirse kullanıcının yazdığı geçer, öteki "Önceki sürüm" olarak saklanır (§7.9;
// veri iş parçacığı karar verir). Not bu sırada silinmişse yazılan yeni not olur. Yazısı bütünüyle silinen not
// kendiliğinden kaydedilmez: notSil (onaylandı) ya da notGeriAl (vazgeçildi) beklenir (§7.3).
// Sayfanın notları tek not gibi akar (P27, P29): aynı kitap sayfasının (anytype::notSayfasi) vurgusuz notları bir `grup`tur,
// oluşturulma sırasıyla art arda parçalardır ve her parçanın sonunda kimin ne zaman yazdığını söyleyen işaret vardır. Son
// parça başka cihazınsa (ya da salt okunursa) ardından boş bir `devam` satırı gelir: oraya yazılan bu cihazın yeni kaydı
// olur, öteki cihazın kaydına dokunulmaz (böylece iki cihazın eki çakışamaz). Boş kalan devam kaydedilmez. Ortadaki yabancı
// parçanın sonuna yazılan, ardından bu cihazın parçası geliyorsa onun başına girer (basinaYazilacak). Kaydetmeyen kipte yazılıp
// kapanan devam yazısı dönüşte kendi anahtarıyla yerine gelir. Renkli vurgunun notu gruba girmez (`grup` boş); satırı vurgunun
// rengini taşır (renkYuvasi, Görev 9b): renk değişince satır yerinde güncellenir. Sayfada vurgu notları vurgusuzların
// altında, metindeki sırayla (planın `notlar` sırası, §7.10).
// Silme sorusu açıkken not başka yerde değişmişse silinmez (silmedenDegisti). Onaylanan silmede (§7.3) metni boyamayan
// kayıt (bölüm notu, "Not al") bütünüyle silinir; renkli vurgunun yalnız notu.
// "Not al" (Görev 9, notAl): aynı kitap sayfasında vurgusuz not varsa o grubun sonu yazılacak yerdir; yoksa taslak satırı
// (taslaklar_) açılır: devam satırı gibi kayıt değildir, ilk yazıyla kendi anahtarı, yeri ve alıntısıyla kaydolur, boş
// bırakılırsa (taslakBirak) kalkar. Notsuz vurgunun notu da böyle yazılır.
// Kaydetmeyen kipte (§5.5) yazılmaz; yazılamamış metin bekler (bellekte ve Okur'un yerel deposunda: DefterBekleyenleri),
// kaydetmeye dönünce yazılır.

#include "arayuz/BolumHtml.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHash>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

#include <functional>
#include <limits>
#include <memory>
#include <optional>

namespace kelam {

class AnytypeVekili;
class IsaretVekili;
class VeriVekili;

// Defter'de yazılıp henüz kaydedilemeyen not metinlerinin sayısı (bütün Defter modelleri ve kapanmış panellerden kalanlar;
// KelimeTaslaklari.sayi'ya katılır: kapanış sorusu ve devralma uyarısı).
//
// Defter taslakları (birleşme k5, Ö-1): bekleyen her metin (Not al dahil) yazıldığı anda Okur'un yerel deposunda da tutulur
// (VeriVekili::defterTaslagiYaz → `durum` "taslak.defter.<not anahtarı>": kitap, metin, taban, notun son bilinen hâli; yalnız
// bu cihazda, eşitlenmez, Anytype'a gitmez; kaydetmeyen kipte de yazılır: Görev 9'un kelime notu taslakları gibi). Çökme,
// sistemin kapatması ya da kaydetmeyen kipte kapatma metni yitirmez: açılışta yerel depodan okunur, kitabın Defter'i açılınca
// geri gelir; kaydediliyorsa (işaret özeti geldikten sonra) Defter açılmadan da yazılır. Taslak ancak yazım gerçekten
// başarılı olunca, yazımla aynı işlemde silinir (VeriServisi::defterNotuYaz); geri alınan ya da boşalan düzenlemenin
// taslağını model siler. Hesap değişince sahibinin kasasına gider, dönünce gelir (M-4, A3-29).
// Eski sürümün (kitap-k5) kitap başına not taslağı (yerel ayar dosyası, Ayarlar::notTaslagi; I-1) ilk açılışta buraya taşınır
// ("taslak.defter.eski.<kitap>"): yeri bilinmediğinden yazılmaz, Defter'in başında gösterilir (kopyalanır, atılır); ayar
// dosyasından ancak yerel depoya yazıldığı görülünce silinir.
class DefterBekleyenleri : public QObject {
    Q_OBJECT
    friend class DefterModeli;
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int sayi READ sayi NOTIFY sayiDegisti)
    // sayi'dan yerel depoda saklananlar (uygulama kapanınca yitmez) ve saklanamayanlar (veri deposu açık değil: yitirilir).
    Q_PROPERTY(int saklanan READ saklanan NOTIFY sayiDegisti)
    Q_PROPERTY(int yitecek READ yitecek NOTIFY sayiDegisti)
    // eskiTaslaklarDegisti'de artar (QML bağları eskiTaslak'ı bununla yeniden sorar).
    Q_PROPERTY(int eskiSurum READ eskiSurum NOTIFY eskiTaslaklarDegisti)

public:
    static DefterBekleyenleri* ornek();
    static DefterBekleyenleri* create(QQmlEngine*, QJSEngine*);
    int sayi() const { return sayi_; }
    int saklanan() const { return sayi_ - yitecek_; }
    int yitecek() const { return yitecek_; }
    int eskiSurum() const { return eskiSurum_; }
    bool yuklendi() const { return yuklendi_; }   // yerel depodaki taslaklar bu veri oturumunda okundu
    int tasimaDenemesi() const { return tasimaDenemesi_; }   // eski taslakların bu veri oturumunda kaç kez yazıldığı
    void yenile();
    // Kaydetmeye dönünce açık Defter'i olmayan kitapların bekleyen metinlerini yazar (bir kez bağlanır).
    void anytypeBagla(AnytypeVekili* anytype);

    // Eski sürümün kitap taslağı (I-1); yoksa boş.
    Q_INVOKABLE QString eskiTaslak(const QString& kitap) const;
    Q_INVOKABLE void eskiTaslagiAt(const QString& kitap);
    Q_INVOKABLE void eskiTaslagiGeriKoy(const QString& kitap, const QString& metin);
    // Yalnız sınamalar: uygulamanın yeniden açılışı gibi bellekteki bekleyenler boşaltılır; veri hazırsa yerel depodan
    // yeniden okunur (değilse hazır olunca).
    Q_INVOKABLE void sinamaYenidenAc();

signals:
    void sayiDegisti();
    void eskiTaslaklarDegisti();

private:
    // Varsayılan kurucu yok (bilerek): olsaydı QML tekili create() yerine kendi örneğini kurardı (Ayarlar.h).
    explicit DefterBekleyenleri(QObject* ebeveyn);
    void sahipsizleriYaz();
    void veriHazir();
    void taslaklarGeldi(const QVariantMap& taslaklar, bool silindi);
    void eskileriTasi(const QVariantMap& taslaklar);
    void eskiYaz(const QString& kitap);
    void yuklenenleriYaz();
    int sayi_ = 0, yitecek_ = 0, eskiSurum_ = 0, tasimaDenemesi_ = 0;
    bool anytypeBagli_ = false, yuklendi_ = false, yuklenenVar_ = false;
    bool sahipsizYaziliyor_ = false;   // sahipsizleriYaz sürüyor (yeniden girilmez)
    static bool bekliyor(const QString& anahtar);   // notun yazılmamış metni bellekte (açık bir Defter'de ya da sahipsiz)
    QHash<QString, QString> eskiler_;   // kitap → eski sürümün taslağı
};

class DefterModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString kitap READ kitap NOTIFY kitapDegisti)
    Q_PROPERTY(QString kitapBasligi READ kitapBasligi NOTIFY hazirDegisti)
    Q_PROPERTY(bool hazir READ hazir NOTIFY hazirDegisti)   // satırlar kuruldu
    // Notların Defter hâli okundu (kitap metni olmadan da: notDurumu, notYaz, notSil çalışır; Notlar ekranı, Görev 9).
    Q_PROPERTY(bool notlarHazir READ notlarHazir NOTIFY hazirDegisti)
    // Defter açılınca Anytype'taki notlar istensin mi (AnytypeVekili::defterAcildi); Notlar ekranının modeli istemez.
    Q_PROPERTY(bool anytypeCek READ anytypeCek WRITE anytypeCekAyarla NOTIFY anytypeCekDegisti)
    Q_PROPERTY(QString hata READ hata NOTIFY hazirDegisti)  // kitap okunamadıysa
    Q_PROPERTY(bool bos READ bos NOTIFY satirlarDegisti)    // okunan bölüm, not ve yer imi yok
    Q_PROPERTY(int bekleyenYazim READ bekleyenYazim NOTIFY yazimDegisti)   // henüz kaydedilmemiş not sayısı
    // Bunlardan metni boş olmayanlar (boş metin hiç yazılmaz, silme sorusunu bekler): başlık yalnız bunlar için
    // "Kaydediliyor…" der (dal denetimi M3).
    Q_PROPERTY(int bekleyenMetin READ bekleyenMetin NOTIFY yazimDegisti)

public:
    static constexpr int YAZIM_MS = 1000;
    static constexpr int ENCOK_MS = 5000;

    enum Rol {
        TurRolu = Qt::UserRole + 1, BaslikRolu, NotAnahtariRolu, DuzenlemeMetniRolu, SaltOkunurRolu, TarihRolu,
        HedefRolu,       // {bolum, ham, uzunluk}
        AcikRolu,        // bölüm (ya da yer imleri) açık mı
        HtmlRolu,        // metin satırının zengin metni
        SozRolu,         // notun bağlı olduğu söz, alıntı satırı gizliyken de (ekran okuyucu)
        OncekilerRolu,   // notun saklanan eski hâlleri: [{baslik, metin}]
        GrupRolu,        // sayfanın notlarının ortak adı; renkli vurgunun notunda boş
        GrupBasiRolu, GrupSonuRolu,
        IsaretMetniRolu, // "<cihaz> · <gg Aaa yyyy SS:dd>"; cihaz bilinmiyorsa yalnız tarih
        DevamRolu,       // henüz kaydı olmayan, yazılacak yer
        ArdindaDevamRolu, // hemen ardında grubun boş devam satırı var (devam odaksız ve boşken kartın görünen sonu bu parça)
        TaslakRolu,      // "Not al"ın taslağı (Görev 9): henüz yazılmamış yeni not ya da notsuz vurgunun notu
        RenkYuvasiRolu,  // vurgu notunun rengi (Görev 9b, §7.10): vurgunun palet yuvası 0–5; vurgusuz notta -1
        AralikRolu,      // bölüm ve "okunmadı" satırının plan aralığı [basBolum, basOfset, sonBolum, sonOfset] (ortak fikstür)
        SozErisimRolu    // SozRolu'nun ekran okuyucu biçimi (erisimMetni: hücreler ", "; k5 dalga Minor 4)
    };

    // gorulenNotuSil'in sonucu: silindi; kaydetmeyen kipte silinmedi (başka cihaz oturumu tutuyor); not o arada değişti ya
    // da yok, silinmedi.
    enum class SilmeSonucu { Silindi, Kaydetmiyor, Bulunamadi };
    Q_ENUM(SilmeSonucu)

    explicit DefterModeli(QObject* ebeveyn = nullptr);   // tekiller ve ortakKulliyat()
    DefterModeli(VeriVekili* veri, IsaretVekili* isaretler, AnytypeVekili* anytype, std::shared_ptr<const Kulliyat> kulliyat,
                 QObject* ebeveyn = nullptr);
    ~DefterModeli() override;

    int rowCount(const QModelIndex& ebeveyn = {}) const override;
    QVariant data(const QModelIndex& yer, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString kitap() const { return kimlik_; }
    QString kitapBasligi() const { return kitap_ ? kitap_->bilgi.baslik : QString(); }
    bool hazir() const { return hazir_; }
    bool notlarHazir() const;
    bool anytypeCek() const { return anytypeCek_; }
    void anytypeCekAyarla(bool c);
    QString hata() const { return hata_; }
    bool bos() const { return bos_; }
    int bekleyenYazim() const { return int(duzenlenen_.size()); }
    int bekleyenMetin() const;   // yazısı boş olmayan (silme onayı beklemeyen) bekleyenler

    // Defter'i bu kitapla açar ve Anytype'taki notları ister (AnytypeVekili::defterAcildi). Aynı kitapta veriyi tazeler.
    Q_INVOKABLE void kitapAyarla(const QString& bookId);
    Q_INVOKABLE void acKapa(int satir);                                        // bölüm ya da yer imleri
    Q_INVOKABLE void notYaz(const QString& anahtar, const QString& metin);     // düzenleme metni; ertelenir
    Q_INVOKABLE void yazimlariBosalt();                                        // bekleyenleri hemen kaydeder
    Q_INVOKABLE void notSil(const QString& anahtar);
    // Notlar ekranının "Sil"i (AA15, P14): soru `gorulen` metni gösterirken verildi. Kaydetmeyen kipe geçilmişse silinmez
    // (Kaydetmiyor); not o arada başka yerde değiştiyse silinmez (silmedenDegisti, Bulunamadi); değilse notSil (renkli
    // vurguda yalnız not gider, "Not al" kaydı silinir), Silindi.
    Q_INVOKABLE kelam::DefterModeli::SilmeSonucu gorulenNotuSil(const QString& anahtar, const QString& gorulen);
    Q_INVOKABLE void notGeriAl(const QString& anahtar);
    // Yazısı bütünüyle silinmiş, "Bu not silinsin mi?" yanıtı beklenen not (Defter'deki sırayla ilki); yoksa boş.
    Q_INVOKABLE QString silmeBekleyen() const;
    // Notun satırı (Görev 9: not alınca oraya kayılır); yoksa -1.
    Q_INVOKABLE int notaKay(const QString& anahtar) const;
    // `anahtar` başka cihazın notuysa ve hemen ardında boş devam satırı varsa onun anahtarı: notun sonuna yazılan oraya gider.
    Q_INVOKABLE QString bosDevam(const QString& anahtar) const;
    // `anahtar` başka cihazın (ya da salt okunur) parçasıysa ve grupta hemen ardından bu cihazın yazılabilir parçası geliyorsa
    // onun anahtarı: notun sonuna yazılan o parçanın başına yeni satır olarak girer (§7.9, 8c düzeltme turu 1, M1).
    Q_INVOKABLE QString basinaYazilacak(const QString& anahtar) const;

    // "Not al" (Görev 9, §5.2, §7.9): `taslak` IsaretDenetleyici::notAl'ın isaret'i. Aynı kitap sayfasında vurgusuz not
    // varsa yeni satır açılmaz: o grubun son satırının anahtarı döner (son parça bu cihazınsa kendisi, başka cihazınsa
    // grubun devam satırı). Yoksa taslak satırı açılır (kayıt değil; devam satırı gibi ilk yazıyla kaydolur, boşalınca silme
    // sorulmaz) ve taslağın anahtarı döner; satır plan gelince görünür (notaKay). Notsuz vurgunun kaydı da taslak olur
    // (yazılan o kaydın notudur). Model hazır değilse ya da kitap başkaysa boş.
    Q_INVOKABLE QString notAl(const QVariant& taslak);
    // Boş bırakılan taslağın satırı kalkar (taslakBitti). Yazısı olan ya da kaydolmuş taslakta bir şey yapmaz.
    Q_INVOKABLE void taslakBirak(const QString& anahtar);
    Q_INVOKABLE void taslaklariBirak();   // bütün boş taslaklar (Defter kapanırken)
    // Notun Defter'deki hâli (Notlar ekranının düzenleyicisi, Görev 9): {metin (düzenleme metni), saltOkunur}; işaret yoksa boş.
    // Notun (taslağın, devamın da) kitaptaki sayfası: "s. 417"; numarasız metinde "Bölüm 3". Not yoksa boş.
    Q_INVOKABLE QString notYeri(const QString& anahtar) const;
    Q_INVOKABLE QVariantMap notDurumu(const QString& anahtar) const;

    // Metin satırında tıklanan yer: `harf`, satırın zengin metninde ondan önceki boşluk olmayan karakter sayısı.
    // Lügat'e giden harita (OkuyucuDenetleyici::dokunusHaritasi gibi); kelime değilse boş.
    Q_INVOKABLE QVariantMap kelimeDokunusu(int satir, int harf, const QRectF& sinir) const;
    // Metin satırındaki dipnot işaretinin (bölüm ofseti `isaretBasi`) penceresi, sayfadakiyle aynı (SayfaOgesi::noktadaki,
    // NotMetni): {numara, html, metin}. Notu bulunmayan işaret ya da metin satırı değilse boş.
    Q_INVOKABLE QVariantMap dipnot(int satir, int isaretBasi) const;

    void saatAyarla(std::function<qint64()> saat) { saat_ = std::move(saat); }   // sınamalar

signals:
    void kitapDegisti();
    void hazirDegisti();
    void anytypeCekDegisti();
    void satirlarDegisti();
    void yazimDegisti();
    // Düzenleme sürerken not başka yoldan değişmişti: o hâl saklandı.
    void oncekiSaklandi(const QString& anahtar);
    // Düzenlenen not başka yerde silinmişti: yazılan yeni not oldu.
    void yenidenEklendi(const QString& anahtar);
    // Silme sorulurken not başka yerde değişmişti: silinmedi, alan yeni yazıyı gösterir.
    void silmedenDegisti(const QString& anahtar);
    // Taslak artık taslak değil: kaydoldu (kaydedildi) ya da bırakıldı (okuma sayfasının geçici 📓'ü kalkar; kaydolanın
    // noktası kayıt okuyucuya ulaşana dek kalır).
    void taslakBitti(const QString& anahtar, bool kaydedildi);

private:
    struct Kitap {
        KitapBilgisi bilgi;
        QList<Bolum> bolumler;
        QString hata;
    };
    using KitapP = std::shared_ptr<const Kitap>;
    struct Konum {
        int bolum = 0, ofset = 0;
        auto operator<=>(const Konum&) const = default;
    };
    struct Satir {
        QString kimlik;   // satırları yenilemede eşleyen
        QString tur, baslik, not_, tarih, soz, grup;
        int bolum = 0, ham = 0, uzunluk = 0;   // hedef; metin satırında [ham, uzunluk) değil [ham, son)
        int son = 0;
        int yuva = -1;    // vurgu notunun rengi (vurgusuzda -1)
        Konum bas, bit;   // bölümün aralığı
        bool acik = false, grupBasi = false, grupSonu = false;
        bool operator==(const Satir&) const = default;
    };
    struct Duzenleme {
        QString metin;
        QString taban;   // düzenleme başlarken notun düz metni
        QStringList yaninda = {};   // DefterYazimi::yaninda
    };
    // Not yazılırken hatırlanan iki metin (tasarım 2026-12-24 N6; telefondaki SilmeOncesi ile aynı kural): silinirse biri geri
    // gelir, öteki saklanır. Metinler ham.
    struct SilmeOncesi {
        QString enUzun;           // M: ilk değişiklikten önceki yazı ile ekleyen metinlerin en uzunu
        QString duran = enUzun;   // son duran metin: YAZIM_MS değişmeden kalmış ya da kaydedilmiş
        QString son = enUzun;     // alandaki son yazı
        qint64 sonAn = std::numeric_limits<qint64>::max();
        std::optional<QString> sonEkleyen = std::nullopt;   // L: önceki duran metinde olmayan bir şey içeren son duran metin

        void degisti(const QString& onceki, const QString& yeni, qint64 an);
        void durdu();                                                   // `son` duran metin oldu
        std::pair<QString, std::optional<QString>> geriGelen() const;   // geri gelecek metin, varsa saklanacak öteki
    };
    struct YerelMetin {
        quint64 sira = 0;   // IsaretVekili yazım sırası
        QString metin;
        QStringList yaninda = {};
        bool ekleme = false;   // notun kaydı bu yazımla (ya da ondan önce sıradakiyle) doğuyor
    };
    friend class DefterBekleyenleri;
    struct NotGorunumu {
        QString metin;
        bool saltOkunur = false;
        QString isaret = {};      // işaretin yazısı
        bool devam = false;
        bool operator==(const NotGorunumu&) const = default;
    };

    void bagla();
    void sifirla();
    void veriIste();
    void veriGeldi(const anytype::DefterVerisi& v);
    void planIste();
    void satirlariKur();
    void satirlariUygula(QList<Satir> yeni);
    void notlariTazele();
    void bicimiTazele();
    NotGorunumu notGorunumu(const QString& anahtar) const;
    NotGorunumu metniVeKilidi(const QString& anahtar) const;
    NotGorunumu kayitliMetin(const QString& anahtar) const;   // metniVeKilidi, bekleyen düzenleme sayılmadan
    QString isaretMetni(const QString& anahtar) const;
    bool yabanci(const QString& anahtar) const;        // kaydı son yazan başka cihaz
    bool devamMi(const QString& anahtar) const;        // kaydı henüz olmayan devam satırı ya da "Not al" taslağı
    bool taslakMi(const QString& anahtar) const;       // notu henüz yazılmamış "Not al" taslağı
    QString grupAdi(const Isaret& i) const;            // sayfanın notları (vurgusuz); renkli vurgunun notunda boş
    void taslaklariTemizle();                          // kaydolanlar düşer
    bool yazilabilir() const;                          // kaydeden kip
    void notSatirlari(QList<Satir>& l, const QString& bolumBasligi, const QStringList& notlar, const QHash<QString, Isaret>& hepsi);
    QVariantList oncekilerHaritasi(const QString& anahtar) const;
    std::optional<Isaret> isaret(const QString& anahtar) const;
    bool yaz(const QString& anahtar, const Duzenleme& d);   // false: şimdi yazılamıyor
    void sahipsizBirak(const QString& anahtar, const Duzenleme& d) const;   // model kapanırken yazılamamış metin
    // Bekleyen metnin notunun son bilinen hâli, devam parçası mı, "Not al" taslağı mı (sahipsiz ve yerel depo kaydı için).
    void bekleyenKaydi(const QString& anahtar, std::optional<Isaret>& i, bool& devam, bool& taslak) const;
    void silmeyiIzle(const QString& anahtar, const QString& onceki, const QString& yeni);
    std::optional<Duzenleme> silinmedenOnce(const QString& anahtar, const Duzenleme& d) const;
    bool silineniGetir(const QString& anahtar);   // boşaltılmış alana silmeden önceki metni koyar
    void bosaltilanlariGetir();
    void taslagiKoy(const QString& anahtar) const;   // bekleyen metni yerel depoya yazar; yoksa ya da boşsa siler (Ö-1)
    void sahipsizleriAl();                           // kitabın sahipsiz bekleyenleri bu modele
    void kaybolanlariKurtar();
    void yazilamadi(const QString& kitap, const QString& anahtar, const QString& metin, const QString& taban,
                    const QString& taslak, const QString& json, const QStringList& yaninda, quint64 yazim);
    void sahiplen(const QString& anahtar);           // düşen metne burada dokunuldu: öteki Defter'ler kopyasını bırakır
    void kopyayiBirak(const QString& anahtar);
    void yereliTemizle();
    void hesapVerisiSilindi();   // önceki hesabın bekleyen metni ve "Not al" taslakları bırakılır (M-1)
    QString yeniNotOlarakYaz(const QString& eskiAnahtar, const QString& metin, const QStringList& yaninda);
    bool acikMi(const Konum& bas, const Konum& bit) const;

    QPointer<VeriVekili> veri_;
    QPointer<IsaretVekili> isaretler_;
    QPointer<AnytypeVekili> anytype_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    std::function<qint64()> saat_;

    QString kimlik_;
    KitapP kitap_;
    QString hata_;
    bool hazir_ = false, bos_ = true;
    bool anytypeCek_ = true;
    quint64 nesil_ = 0;   // kitap değişince eski yükleme ve planların sonuçları düşer

    std::optional<anytype::DefterVerisi> veriler_;
    bool veriBekleniyor_ = false, veriKirli_ = false;
    bool planSuruyor_ = false, planKirli_ = false;
    anytype::KitapSayfasiPlani plan_;
    QHash<int, QList<anytype::VurguAraligi>> vurgular_;   // bölüm → planın vurguları

    QList<Satir> satirlar_;
    QList<std::pair<Konum, Konum>> acik_;
    bool yerImleriAcik_ = true;

    QHash<QString, Isaret> sonBilinen_;        // görünen notların son hâli (silinirse yeniden eklemek için)
    QHash<QString, QVariantList> gosterilenOncekiler_;   // … ve sürüm listeleri
    QHash<QString, NotGorunumu> gosterilen_;   // modelin son bildirdiği not metinleri
    QHash<QString, Duzenleme> duzenlenen_;
    // Düşen yazımla dönen, burada daha dokunulmamış metinler (duzenlenen_'de) → o yazımın sırası. Kitabı açık her model aynı
    // metni alır.
    QHash<QString, quint64> kopya_;
    QHash<QString, QString> eskiTaslak_;       // silinenin yerine yazılan yeni not → taslağı ona taşınan eski anahtar
    QHash<QString, SilmeOncesi> silmeler_;     // başka nota geçince (sorusu bekleyen dışında), Defter kapanınca biter
    QSet<QString> yanindaYazilan_;             // bu modelin "Önceki sürüm" yaptığı metinler: "başka yerde değişmiş" denmez
    QHash<QString, Isaret> devam_;             // grup → yazılacak yerin not taslağı (anahtarı önceden verilir: satır yerinde kalır)
    QHash<QString, Isaret> taslaklar_;         // "Not al" taslakları (anahtar → kayıt olacak işaret)
    QSet<QString> sahipsizDevamlar_;           // Defter kapanırken yazılamamış devam parçaları (taslağı sonBilinen_'de)
    QHash<QString, YerelMetin> yerel_;         // yazıldı, depodan dönüşü beklenen biçimli metinler
    QTimer yazimSaati_;
    QElapsedTimer ilkYazim_;

    BolumHtml::Ayar bicim_;
    mutable QHash<QString, QString> html_;     // metin satırı kimliği → zengin metin
};

} // namespace kelam
