#pragma once

// Ekran görüntüsü kipi (Task 13): `kelam-okur --ekran-al <dizin> [--ekran <ad>]... [--boyut <G>x<Y>]`.
// --boyut pencere boyutu (varsayılan 1440×900, tuvaldeki gibi). --ekran tekrarlanabilir (sırayla). Ek ekranlar yalnız
// adıyla istenir (tuval eşi yok ya da başka sekme): `okuma-kaydirilmis` (Task 8b; Sözler s. 417'den görünümden uzun
// ilk basılı sayfaya gider, sayfayı %45 kaydırır), `buyuk-pencere` (Lügat panelinden TDV · CENNET büyük penceresi),
// `kelimelerim` (Kelimeler ekranının Kelimelerim sekmesi), `ayarlar-esitleme` (Ayarlar'ın Eşitleme sekmesi: Bağlantı ve
// Sorumlunla paylaşım), `hesap-bildirimi` (bir kerelik hesap bildirimi, kütüphanenin üstünde), `kayit-onayi` ve
// `ayarlar-kayitlar` (okuma süreleri ve hata özetleri izni; Ayarlar'daki anahtarları), `ayarlar-kayit-silme`, `cikis-sorusu`
// (Ayarlar › Eşitleme'de "Çıkış yapılsın mı?" soru penceresi). Bağlantı dosyası (masaüstü 6): `ayarlar-baglanti-yok`
// ve `ayarlar-baglanti-var` (Ayarlar › Eşitleme; dosya yok / hesabın sunucusuyla örnek dosya: "Yüklü · 127.0.0.1"),
// `ayarlar-sunucu-farkli` (eski hesap, dosyanın sunucusu başka: "Yüklü · 100.64.0.1" ve kalıcı ipucu),
// `baglan-baglanti-yok` (Bağlan'ın kod adımı yerine kart), Anytype (Aşama 1 Task 2; motorsuz, AnytypeVekili'nin durumu
// sürülür): `anytype-secim`, `anytype-giris` (12 kutu dolu + hata), `anytype-yeni-hesap` (örnek 12 kelime, onaysız),
// `anytype-hazirlaniyor`, `anytype-kurulum-hatasi` (kelimeler + Yeniden dene/Hesaptan çık), `ayarlar-anytype`,
// `ayarlar-anytype-hata`; kurulum kapısı bu kipte kapalıdır (KELAM_ANYTYPE_KAPI=0), `lugat-baglanti-yok` (Sözler s. 417'de önbellekte olmayan
// "Mebhası": panelde kart, üst çubukta sözlük noktası yok). "-baglanti-yok" ekranlarında KELAM_SUNUCU ve
// KELAM_SOZLUK_SUNUCU kaldırılır (bağlantısız kurulumun kendisi: ağa yine bir şey gitmez); dosyalı iki ayarlar
// ekranında yalnız KELAM_SUNUCU kalkar (kayıt sunucusu dosyadan); öbür ekranlar ortamı geri kurar ve örnek dosyayı siler.
//
// Geçici bir veri/ayar dizininde fikstür kurulur (sahte bağlı kimlik, eşitleme kapalı, sunucu kapalı yerel kapı;
// Sözler %41 + s. 417, Mektubat %18 + s. 328, Lem'alar s. 40 — tuvalin başlıkta adını verdiği bölümler; tuvalin
// sayfa numaraları kurgusal —, iki kitap Bitti), gerçek Main açılır ve her ekran açık (t04) ve koyu (t11) temada
// `<dizin>/<ekran>-<acik|koyu>.png` olarak kaydedilir (QQuickWindow::grabWindow; pencere 1440×900,
// QT_SCALE_FACTOR=2 ile 2880×1800). Kullanıcının verisine, ayarlarına, anahtar zincirine ve ağa dokunulmaz (sırlar
// geçici dizinde 0600 dosyada).
//
// Sözlük fikstürü (Sözlük II Task 10; kayıtlar eşitleme sözleşmesinde, açılış payları bu cihazın anahtarıyla):
//   - tuvalin (EkranKelimeler) altı TDV satırı: TEFEKKÜR, İHLÂS, HİKMET, SEBAT, SÜKÛT, İSTİĞNÂ; tanımlar, eklenme
//     1 Aralık … 26 Kasım 2026, TDV 3/5/1/0/2/0 kez, not 1/0/2/0/0/0; TEFEKKÜR'ün bakışı Sözler s. 833
//     ("tefekkürün": Tekrar kartının alıntısı);
//   - CENNET (Lügat panelinin kelimesi): TDV 3 / Kubbealtı 1 kez açılmış, listeden çıkarılmış (gizli: TDV listesi
//     tuvaldeki gibi altı satır), bir not, bir bakış (Mektubat s. 326 "Cennete"; Sözler s. 417'deki bakışı Lügat
//     ekranının kendi araması yazar: "Geçtiği yerler" tuvaldeki gibi iki satır);
//   - s. 417'nin bakılmış kelimeleri (beşini, Cennete, vaziyete) önceki gibi: "beşini" ve "vaziyete" yalnız Kubbealtı'lı,
//     açılmış sözcükler; "Cennete" CENNET'in bakışından;
//   - sözlük önbelleği (`sozluk-onbellek.sqlite`): s. 417'deki "Cennete" dokunuşunun bak anahtarı (iki sözlükte emin:
//     ağa gidilmez), tdv|cennet, kub|611802 — sentetik yanıtlar (kaynağa gömülü tests/veri/ekran-al/*.json).
// Sözlük bağlantısı "bağlı"ya sabitlenir (SozlukVekili::baglantiSabitle; sahte sunucu yok).
//
// Lügat (`lugat`): Sözler s. 417'de sayfadaki "Cennete"ye basılır (SayfaOgesi::kelimeAt → Okuma.kelimeAc), panel
// "Aranıyor…"dan önbellekteki sonuca geçince, "Geçtiği yerler" ve not dolunca alınır. Ekran açıkken yalnız tema
// değişir (ikinci tema yeni bakış yazmaz: iki çerçeve aynı veriyi gösterir). Seçili kelimenin kutusu (pencere
// koordinatı) her çerçeveden sonra `secili <png> x y genişlik yükseklik` satırıyla yazılır (sınama halkayı denetler).
//
// Anytype Aşama 2 Görev 9 (motorsuz, AnytypeVekili'nin sınama sürücüleri): `lugat-anytype` (CENNET'in Kelime sayfası
// "Anytype'ta", nokta klavye odağında ve ipucu açık, notu salt okunur), `lugat-kaydetmiyor` (başka cihazda açık oturum:
// soluk not alanı), `kelimeler-anytype` (TDV Listesi, TEFEKKÜR'ün notu salt okunur). Sepya için KELAM_EKRAN_OKUMA_TEMASI=1.
//
// Tek cihazda açık (Aşama 1 Task 11): `okuma-kaydetmiyor`, `okuma-bekleniyor`, `okuma-yanit-yok` (Sözler s. 417 + şerit) ve
// `okuma-kapatiliyor` (10 sn'lik uyarı penceresi); oturum AnytypeVekili::sinamaOturum ile sürülür ("Ofis Mac").
//
// Kitaplarım (kitap ekleme Aşama 1 Görev 8): `kitaplarim` (kütüphanenin sonundaki raf: dönüştürülüyor, okunan EPUB, TXT,
// indirilecek, dönüştürülemedi) ve `kitaplarim-okuma` (eklenen EPUB'ın ikinci bölümü). Fikstür
// tests/veri/ekran-al/kitaplarim.json: beş `kitaplarim` kaydı ve iki v1 paketi (kurgu metin, dönüştürücünün çıktısı).
//
// Çıkış kodları: 0 tamam; 2 kullanım hatası (bilinmeyen ekran, eksik dizin); 3 `RHI yok` (Qt Quick yazılım
// çizicisine düştü: cam bulanıklığı, gölgeler, sayfa metni ve seçili kelime çizilmez, görüntü tuvalle
// karşılaştırılamaz); 4 ekran hazır olmadı ya da görüntü yazılamadı.
//
// Notlar fikstürü (okuma araçları Task 12; `not`/`yer_imi` kayıtları eşitleme sözleşmesinde, Android'in yazacağı gibi):
// Sözler'de 9 vurgu (biri alt çizgi) + 5 not + 2 yer imi (`Tümü · 14`, `Vurgular · 9`, `Notlar · 5`, `Yer imleri · 2`).
// İlk dört satır tuvaldeki yerler (s. 312 bugün, s. 309 dün + not, s. 301 28 Kasım, s. 296 27 Kasım + not) ve
// sayfalarının gerçek cümleleri; öbürleri daha eski, s. 417'den (okuma/Lügat çerçeveleri) uzak sayfalarda. Tarihler
// planSaati()'ne göre sabit; EkranAl kurulunca IsaretlerModeli'nin varsayılan saati de planSaati() olur (etiketler
// duvar saatinden bağımsız). `notlar` ekranı kütüphaneden Sözler'in Notlar'ını açar, ilk satırı seçer; ilk dört
// etiket beklenen ve bağlam dolunca alınır.
//
// Plan fikstürü (`durum`'a doğrudan, mühürsüz; locator'lar tools/herkul/build_plan.py biçiminde, gerçek bölüm
// uzunluklarıyla): Sözler (25 Kasım–24 Aralık, kitap başından günde 30 s.; bugün s. 294 → 324), Mektubat (5 Kasım–
// 22 Aralık, günde 10 s.; s. 328'deki okur bugünkü hedefi geçmiş), Lem'alar (3 Aralık'tan üç günde bir: haftada 3 gün;
// bugün ataması yok); `okuma_kaydi` 26 Kasım–4 Aralık (9 gün), `plan_gunu_ozeti` Pzt–Per 0,71/0,91/0,38/1 (tamam).
// `plan` ekranı sabit saatli (planSaati: 2026-12-04 14:00, Cuma) bir PlanDenetleyici verir (motorun çocuğu: ekrandan
// uzun yaşar) ve Sözler'in konumunu planKonumlari'ndaki s. 312'ye alır (Bugün 12 sayfa daha, 18/30); sonraki başka
// ekran önce özgün konumu (s. 417) geri yazar.
//
// Orman fikstürü (masaüstü Orman Task 12): tests/veri/orman'ın uzun-260 geçmişi `orman_gunu` olarak (189 ağaç, 71
// kuru, 260 gün; tarihler fikstürünkiler: ada tuvaldekiyle aynı büyür). Eşitleme fikstürde kapalı olduğundan kapı
// VeriVekili::ormanHazirSabitle ile açılır. orman-ada: bugünün ağacı %37 (OrmanDenetleyici::bugunSabitle; tuvalin
// bugunlu fidanı), orman-harita: dikildi (Android'in sayımıyla 190 ağaç · 71 kuru · 261 gün; tuval 189/71/260
// yazar), orman-bos: kayıtlı gün ve plan yok sayılır (kaynakSabitle), orman-esitleme-kapali: kapı kapalı. Saat
// planSaati(); her ekran kendi denetleyicisiyle açılır, sahneler (ada, harita) gelince alınır.
//
// Ekranlar ekran dışta, tema içte döner: okuyucuyu açmak "son okunan"ı değiştirdiğinden kütüphane önce alınır.

#include <QDateTime>
#include <QEvent>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include "cekirdek/kulliyat/Modeller.h"
#include "cekirdek/sozluk/Dokunus.h"

#include <functional>
#include <memory>
#include <optional>

class QQmlApplicationEngine;
class QQuickItem;
class QQuickWindow;
class QTemporaryDir;
class QTimer;

namespace kelam {

class EkranSozlukSunucusu;
class Kulliyat;
class OrmanDenetleyici;
class PlanDenetleyici;

class EkranAl : public QObject {
    Q_OBJECT

public:
    struct Secenekler {
        QString dizin;          // çıktı dizini (yoksa kurulur)
        QStringList ekranlar;   // sırayla; --ekran yoksa hepsi
        QSize boyut{1440, 900};  // pencere (mantıksal piksel)
    };

    // kutuphane, okuma, cift-sayfa, icindekiler, arama, ayarlar, lugat, kelimeler, notlar, plan, orman-ada,
    // orman-harita, orman-bos, orman-esitleme-kapali, baglan.
    static const QStringList& ekranlar();
    // PDF (Görev 14): kitap-pdf-isaret (sayfa denetim işareti), kitap-pdf-asil (Aslını göster paneli), kitap-pdf-bekleyen
    // (bekleyen bölüm), kitap-pdf-taranmis (PDF_TARANMIS bandı); "cift-sayfa-" önekleriyle çift sayfada.
    // Yalnız --ekran ile istenen ekranlar: okuma-kaydirilmis, buyuk-pencere, kelimelerim, ayarlar-esitleme,
    // hesap-bildirimi(-surum1), kayit-onayi, ayarlar-kayitlar, ayarlar-kayit-silme, cikis-sorusu, ayarlar-baglanti-yok, ayarlar-baglanti-var, baglan-baglanti-yok,
    // lugat-baglanti-yok, ayarlar-sunucu-farkli, anytype-*, ayarlar-anytype(-hata), okuma-<oturum durumu>, kitaplarim,
    // kitaplarim-okuma, kitap-onay, kitap-ekleme, kitap-ekle(-kopyalandi) (Markdown M11), kitap-indirme, kitap-birakma,
    // kitap-menu, kitap-silme, kitap-uzerine-yazma, ayarlar-kitaplarim, ayarlar-kitap-onayi,
    // ayarlar-sunum-kapali, -acik, -bekliyor, -pasif (Sunum paneli), ayarlar-sunum-izni (penceresi); grupla paylaşma (Aşama 4): gruptan, kitap-paylas,
    // kitap-paylas-hata, kitap-birakma-onayi, kitap-menu-paylasilan, kitap-silme-paylasilan.
    static const QStringList& ekEkranlar();

    // Okuma düzeni (Görev 8). Okuma ekranının eşleri, ayarları ilk evrede kurulur (öbür ekranlarda varsayılana döner):
    // okuma-sepya (okuma teması Sepya), okuma-literata / okuma-souven (kitap yazısı; varsayılan Lora), okuma-dar /
    // okuma-genis (sayfa genişliği 560 / 780; varsayılan 660), okuma-aa (Aa paneli açık), okuma-tutamak / okuma-surukle (fare
    // kâğıdın sağ kenarında; kenar sürükleniyor), cift-sayfa-sepya /
    // cift-sayfa-literata / cift-sayfa-souven, lugat-vurgu (Lügat; s. 417'de alt çizgi, eski opak vurgu, onun
    // üstünde ve ayrı yerde yeni vurgu — ayrı koşuda alınmalı: işaretler fikstürde kalır), alti-renk (s. 417'de paletin altı
    // vurgusu yan yana, kırmızı âyette ve gövdede; o da ayrı koşuda), dipnot-penceresi (metin-dipnot'un sayfasında
    // hapa basılmış: dipnot penceresi açık; KELAM_EKRAN_KITAP/BOLUM/SAYFA verilirse o sayfanın notlu ilk hapı), dipnot-penceresi-risale (Sözler'in ilk işareti; Sözler'in konumunu
    // değiştirir, s. 417 ekranlarıyla aynı koşuda alınmaz), dipnot-penceresi-uzun
    // (6000 karakterden uzun not: pencerenin içi kayar; KELAM_EKRAN_KAYDIRMA yüzde kadar kaydırır). metin-* ekranları bir metin türünü gösterir;
    // yeri arayarak bulunur (metinHedefi), hedef görünmeden alınmaz.
    static const QStringList& metinEkranlari();

    // metin-* ekranının hedefi: kitap, bölüm, gidilecek ofset (basılı sayfanın ya da bölümün başı) ve görünmesi
    // gereken aralık [bas, son) (blok ya da dipnot işareti) ile türü. Bulunamazsa nullopt.
    struct MetinHedefi {
        QString kitap;
        int bolum = 0;
        int git = 0;
        int bas = 0, son = 0;
        BlokTuru tur = BlokTuru::Paragraf;
        bool isaret = false;   // [bas, son) dipnot işareti (hap)
    };
    static std::optional<MetinHedefi> metinHedefi(const Kulliyat& kulliyat, const QString& ekran);

    // Kitabın basılı sayfa no'sunun gövde bloklarında tam kelime olarak geçen ilk `kelime`nin dokunuşu (Lügat'ın
    // göreceği bağlamla); bolum verilirse bölüm sırası oraya. Yoksa nullopt.
    static std::optional<KelimeDokunusu> sayfadakiKelime(const Kulliyat& kulliyat, const QString& kitap, int no,
                                                         const QString& kelime, int* bolum = nullptr);

    // Plan ve Notlar ekranlarının sabit saati: 2026-12-04 14:00 yerel (Cuma; tuvalde bugün Cum).
    static QDateTime planSaati();
    // Plan ekranının kitap konumları (fikstürünkinden farklı olanlar): kitap → (locatorJson, ilerleme).
    static QHash<QString, std::pair<QString, double>> planKonumlari(const Kulliyat& kulliyat);

    // argv (program adı hariç). --ekran-al yoksa nullopt ve hata boş; kullanım hatasında nullopt ve hata dolu.
    static std::optional<Secenekler> ayristir(const QStringList& argumanlar, QString* hata);

    // QGuiApplication'dan önce: geçici dizin kurulur, KELAM_AYAR_DOSYASI, KELAM_VERI_DIZINI ve KELAM_SUNUCU
    // (kapalı yerel kapı) oraya/oraya yönlenir. Geçici dizin süreç bitene dek yaşar. Veri dizini döner. İstenen
    // ekranlarda PDF ekranı (adında "kitap-pdf") varsa KELAM_ONBELLEK_DIZINI de oradadır ("Aslını göster" görüntüleri
    // kullanıcının önbelleğine yazılmaz; arama dizini o ekranlarda gerekmez).
    static QString ortamKur(const QStringList& ekranlar = {});

    // Fikstür: veriDizini/kelam.sqlite (kitap durumları, kurulum kimliği, hesap) ve veriDizini/sirlar.json (sahte
    // token, okuyucu anahtarı). Hata metni hata'ya.
    static bool fiksturKur(const QString& veriDizini, QString* hata = nullptr);

    // Bağlantıdan ekle paneli (Görev 7): motor kurulmadan önce, ağsız bir BaglantiVekili kurulur. Sayfa ve resimler
    // gömülü fikstürden, önizleme yerel sahte sunucudan gelir ("baglanti-paneli*" ekranları); hiçbir şey eklenmez.
    static void baglantiVekiliKur(QObject* ebeveyn);

    EkranAl(QQmlApplicationEngine& motor, Secenekler secenekler, QObject* ebeveyn = nullptr);
    ~EkranAl() override;

    // Bütün ekranları sırayla alır; bitince QCoreApplication::exit(kod).
    void baslat();

private:
    struct Evre {
        std::function<void()> yap;
        std::function<bool()> hazir;
        QString ad;
        std::function<QString()> hata = {};   // boş değilse ekran hiç hazır olmayacak: hemen 4 ile biter
    };

    void sonrakiAdim();
    void evreyiBaslat();
    void denetle();
    void kaydet();
    void bitir(int kod, const QString& ileti = {});

    QList<Evre> evreler(const QString& ekran);
    QQuickItem* gecerliEkran() const;
    QObject* okuyucu() const;
    bool resimlerYuklendi(QQuickItem* kok) const;
    // Pencereye fare olayı (pencere koordinatı); sol düğme basılıyken oynatma sürüklemedir.
    void fare(QEvent::Type tur, const QPointF& yer);
    bool fareBasili_ = false;
    QVariant gezgin(const char* islev, const QString& ekran, const QVariantMap& ozellikler = {});
    // Lügat ve büyük pencere evreleri (Okuma ekranı, Sözler s. 417, "Cennete").
    QObject* lugat() const;
    bool lugatHazir() const;
    bool buyukPencereHazir() const;
    bool lugatKartiHazir() const;   // lugat-baglanti-yok: panel "ulaşılamadı"da, kart görünür
    // Bağlantı kipi: Ortam (KELAM_SUNUCU kapalı kapı; dosya yok), Yok (ortam da dosya da yok), Dosya (ortam + örnek
    // bağlantı dosyası). Değişince VeriVekili::baglantiYenile.
    enum class BaglantiKipi { Ortam, Yok, Dosya, DosyaFarkli };
    void baglantiKur(BaglantiKipi kip);
    BaglantiKipi baglantiKipi_ = BaglantiKipi::Ortam;
    std::optional<std::pair<QVariantMap, QRectF>> sayfadaBul(const QString& kelime) const;   // dokunuş, pencere kutusu
    // metin-*: hedefin başı okuyucunun gösterdiği sayfada ve görünümün içinde mi (tek sayfada kaydırmaya göre).
    bool hedefGorunur(const MetinHedefi& h) const;

    QQmlApplicationEngine& motor_;
    Secenekler secenekler_;
    QQuickWindow* pencere_ = nullptr;
    QTimer* saat_ = nullptr;
    QList<std::pair<QString, int>> adimlar_;   // (ekran, tema kipi)
    int adim_ = -1;
    QList<Evre> evreler_;
    int evre_ = 0;
    qint64 evreBasi_ = 0;
    qint64 hazirSaati_ = 0;
    EkranSozlukSunucusu* sozlukSunucusu();
    EkranSozlukSunucusu* sozlukSunucusu_ = nullptr;   // elle arama ve soru ekranlarının yerel sunucusu (çocuk)
    std::unique_ptr<QObject> baglanti_;   // baglan ekranının kendi BaglanDenetleyici'si
    QPointer<PlanDenetleyici> plan_;      // plan ekranının sabit saatli denetleyicisi (motorun çocuğu)
    QPointer<OrmanDenetleyici> orman_;    // orman ekranlarının (her ekranda yenisi; motorun çocuğu)
    QHash<QString, std::pair<QString, double>> asilKonumlar_;   // plan ekranının değiştirdiği konumların özgünü
    Evre konumEvresi(const QHash<QString, std::pair<QString, double>>& konumlar, const QString& ad);
    bool bitti_ = false;
};

} // namespace kelam
