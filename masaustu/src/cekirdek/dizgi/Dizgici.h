#pragma once

// Bölüm → ekran sayfaları. Her blok bir QTextLayout'tur; basılı sayfa ekrana sığmazsa satır
// sınırında alt sayfalara bölünür (çift sayfa). Tek sayfada (DizgiAyarlari::kaydirmali, Task 8b) basılı
// sayfa bölünmez: her dolu basılı sayfa tek ekran sayfasıdır, yüksekliği içeriği kadardır ve okuyucu
// onu dikey kaydırır. Bütün koordinatlar sayfa kutusunun sol üst köşesine göredir (piksel). Değerler
// herkul.org okuyucusunun ölçülerinden (docs/superpowers/specs/2026-12-16-herkul-metin-gorunumu.md); tablo Dizgici.cpp başında.
//
// Görünen metin bölüm metninden türetilir (HTML gibi boşluk daraltma, satır sonu U+2028, dipnot
// işaretinde ayraçsız rakam); DuzenBilgisi::ofsetler her görünen karakteri bölüm metnindeki
// ofsetine eşler. Konumlar (hamBas, hamKonum, etkinler) hep bölüm metni ofsetidir.

#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QColor>
#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

class QTextLayout;

namespace kelam {

// Okuyucu paletinin sayfaya giden renkleri (Tema::sayfaRenkleri). vurgulu: eğik vurgu ve Arapça (herkul.org'un kırmızısı).
struct SayfaRenkleri {
    QColor yazi, murekkep, soluk, vurgu, yumusakVurgu, vurguCizgisi, cizgi, vurgulu, anlamCizgisi;
    // Küçük, okunması gereken soluk yazı (PDF sayfa denetim işareti): kâğıtta ≥ 4.5 kontrast (palet soluk); `soluk`
    // (süs: "— 85 —") daha açıktır.
    QColor ikincil;
    // Altyazı (0,85 em, normal metin; Ruling B34): kâğıtta ≥ 4.5 (palet soluk), bağlantı panelinin önizlemesiyle aynı.
    // Geçersizse `soluk`.
    QColor altyazi;
    bool operator==(const SayfaRenkleri&) const = default;
};

// Varsayılanlar dizginin kendisinindir (sınamalar bunlarla ölçer); uygulamanınkiler Ayarlar'da: Lora, 19 px, 1.85.
struct DizgiAyarlari {
    GovdeYazisi yazi = GovdeYazisi::Literata;
    qreal punto = 20;      // gövde yazısı (px); uygulamada 15–27
    qreal satir = 1.8;     // satır yüksekliği = punto × satir; uygulamada 1.2–2.2
    bool ikiYana = true;   // IKI_YANA hizalı bloklar iki yana yaslanır (son satır hariç)
    bool ciftSayfa = false;
    bool heceleme = true;  // paragraf ve dipnotlarda Türkçe heceleme (yumuşak tire, görünen metinde)
    // Basılı sayfa bölünmez (tek sayfa, dikey kaydırma): kutu.height() kullanılmaz, sayfa içeriği kadar uzar.
    bool kaydirmali = false;
    QSizeF kutu;           // metin kutusu (bir sayfa; kaydirmali iken yalnız genişlik)
    // Eklenen kitapta resmin en büyük yüksekliği (plan R11 `sinir`; 0 = sınırsız). Çağıran verir: sayfalı kipte kutu
    // yüksekliği, kaydırmalıda görünümün %80'i. Sayfalı kipte resim hiçbir zaman kutudan yüksek dizilmez.
    qreal resimSiniri = 0;
    SayfaRenkleri renk;
    // Eklenen kitapta resim varlığının diskteki yolu (Kulliyat::kitaplarimVarligi; R13: geçersiz ya da yoksa boş →
    // yer tutucu, sütun genişliğinde 3 satır). Dizgi işinde çağrılır. Boşsa (sınamalar) varlık adı yeter: resim kendi
    // boyunda dizilir, ResimYeri::yol boş kalır.
    std::function<QString(const QString& varlik)> varlikYolu;
    // Paket v3 PDF (S12): kitabın sayfalarının çoğu taranmış; `denetlenemedi` işareti çizilmez (kontrol çizilir).
    bool taranmis = false;
};

// Dipnot işareti ("[12]") satırda küçük bir haptır: kutusu ve içindeki yazı ("12"). Düzende aynı rakamlar saydam durur
// ve hapın yerini (dış boşluğuyla) tutar; görünen yazı budur. Kutunun rengini çizen taraf verir (yumusakVurgu; üstüne
// gelince vurgu, yazı kâğıt rengi).
struct Hap {
    QRectF kutu;
    std::shared_ptr<const QTextLayout> yazi;
    QPointF konum;
    int bas = 0, son = 0;   // işaretin bölüm ofsetleri [bas, son)
    int satir = 0;          // düzendeki satırı
    int ilk = 0, adet = 0;  // düzendeki rakamları (görünen konum)
};

// Not işaretinin (📓, Görev 9) satırdaki yeri: dipnot hapı gibi satırda kendi yerini tutar (not noktasından önceki son
// yazılı karakterin ardında, sözcük bağlayıcıyla ona bağlı). `kutu` hapın kutusu kadar (kare; altı taban çizgisinin 1 px
// üstünde). Düzende saydam bir rakam ve onun harf aralığı yeri tutar (iki yana yaslarken esnemez); yön işareti rakamı
// paragrafın yönünde son harfin doğru yanına koyar (sağdan sola satırda solunda). Çizen taraf (QML) simgeyi kutuya koyar.
struct NotYeri {
    int ofset = 0;          // not noktası (bölüm ofseti; Dizgici::BASLIK_NOTU: bölüm notu, başlıkta)
    QRectF kutu;
    int satir = 0;          // düzendeki satırı
    int konum = 0;          // düzendeki rakamın görünen konumu
    bool sagdanSola = false;   // paragraf sağdan sola: son harf işaretin sağında (dokunma payı aynalanır)
};

// Bir düzenin (bloğun) eşlemesi; düzen koordinatlarında.
struct DuzenBilgisi {
    QList<int> ofsetler;   // görünen konum → bölüm ofseti; uzunluk = görünen metin + 1 (sonda blok sonu)
    QList<QRectF> satirlar;   // her satırın kutusu (sabit satır yüksekliği; x = 0, genişlik = kutu)
    QList<Hap> haplar;        // dipnot işaretleri, metin sırasıyla
    QList<NotYeri> notYerleri;   // not işaretleri (diz'e verilen not noktaları), metin sırasıyla
    qreal inis = 0;           // yazının taban çizgisinin altındaki payı (descent)
    int gorunen(int ham) const;   // ofseti ≥ ham olan ilk görünen konum (yoksa metin uzunluğu)
};

// Bir düzenin bir sayfadaki satırları: `addTextLayout(konum, duzen, …, ilkSatir, satirSayisi)`.
struct SatirParcasi {
    std::shared_ptr<const QTextLayout> duzen;
    int ilkSatir = 0;
    int satirSayisi = 0;
    QPointF konum;   // düzen başlangıcının sayfadaki yeri (önceki sayfalardaki satırlar yukarıda kalır)
    std::shared_ptr<const DuzenBilgisi> bilgi;

    QRectF sinir() const;   // parçanın satır kutularının sayfadaki birleşimi
    int hamBas() const;     // ilk satırın ilk karakterinin bölüm ofseti
    int hamSon() const;     // son satırdan sonraki ilk görünen karakterin (ya da blok sonunun) ofseti
};

// Bir satırın sayfadaki dikey yeri ve ilk karakterinin bölüm ofseti (y sırasıyla; dizgi işinde kurulur, GUI düzene
// dokunmadan üst satırı ve konumun satırını bulur).
struct SatirYeri {
    qreal ust = 0, alt = 0;
    int ham = 0;
};

struct EtkinAralik {
    int bas = 0, son = 0;   // bölüm ofsetleri [bas, son)
    // Baglanti: eklenen kitabın bağlantısı (Parca::baglanti); yalnız icBaglanti ya da baglantiGuvenli olan (CizimKurallari)
    enum Tur { Dipnot, Anlam, Baglanti } tur = Dipnot;
    QString deger;          // dipnot hedefi, lügat anlamı ya da bağlantı adresi
};

// Metnin altına çizilen süs; rengini çizen taraf türden verir (SiirCizgisi vurguCizgisi, BaslikCizgisi vurgu,
// DipnotCizgisi cizgi).
struct SusKutusu {
    enum Tur { SiirCizgisi, BaslikCizgisi, DipnotCizgisi } tur = SiirCizgisi;
    QRectF kutu;
};

// Bölüm metninde karşılığı olmayan yazı ("N. BÖLÜM", metinde bulunmayan bölüm başlığı, "Dipnotlar", Risale'de not
// numarası, Pırlanta'da başka sayfadaki notun işaretin sayfasındaki kopyası). Ofseti yoktur: isabete, seçime, aramaya ve
// satır yerlerine girmez. Rengi düzenin biçimlerindedir. Yaprağa sığmayan yazı satır sınırında bölünür: her yaprak
// düzenin [ilkSatir, ilkSatir + satirSayisi) satırlarını çizer (satirSayisi < 0: ilkSatir'dan sona dek).
struct EkMetin {
    std::shared_ptr<const QTextLayout> duzen;
    QPointF konum;   // düzen başlangıcının sayfadaki yeri
    int ilkSatir = 0;
    int satirSayisi = -1;
    bool dipnot = false;   // Pırlanta notunun ofsetsiz kopyası (Karar O10)
    qreal ust = 0, alt = 0;   // çizilen satırlarının dizgi kutusu (sayfa y'si; satırın kendi ölçüsü, glif taşması hariç)
};

// Eklenen kitabın resmi (paket v2): sayfadaki kutusu (çizim boyutu, ortalı). varlik boşsa yer tutucudur (R11: soluk
// çerçeve, ortasında yerTutucuYazisi). yerTutucuYazisi her resimde kurulur (çözülemeyen resimde de gösterilir): "Resim
// gösterilemiyor" ve (varsa) alt; konumu kutunun sol üstüne göredir, rengi soluktur.
struct ResimYeri {
    QRectF kutu;
    QString varlik;   // assets/ altındaki ad (Kulliyat::kitaplarimVarligi ile çözülür)
    QString yol;      // varlığın diskteki yolu (DizgiAyarlari::varlikYolu); boşsa yer tutucu
    QString alt;
    QString blok;     // bloğun kimliği ("b_2_18")
    std::shared_ptr<const QTextLayout> yerTutucuYazisi;
    QPointF yerTutucuKonumu;
};

// Metinde karşılığı olmayan küçük yazı: liste işareti ("3.", "•"), sayfa işareti ("— 85 —"). Ofseti yoktur (EkMetin gibi);
// soluksa soluk renkte çizilir (sayfa işareti), değilse gövde renginde. konum düzenin başlangıcıdır.
struct SusYazisi {
    QPointF konum;
    std::shared_ptr<const QTextLayout> duzen;
    bool soluk = false;
};

// Düz çizgi (alıntı çubuğu 2 px, tablo ve kart çizgileri 1 px; renk `cizgi`). cizgi çizginin orta hattıdır: tam piksel
// kenarlara oturacak biçimde verilir (1 px'lik çizgi n + 0,5'te, 2 px'lik n'de).
struct SusCizgisi {
    QLineF cizgi;
    qreal kalinlik = 1;
};

// PDF sayfa işaretinin denetim satırı (SAYFA_KONTROL / SAYFA_DENETLENEMEDI; Görev 14): basılınca o PDF sayfasının aslı
// açılır. kutu dokunma hedefidir (satırın genişliği ve en az 24 px yükseklik; sayfa koordinatı). Metne katkısızdır.
struct AsilIsareti {
    QRectF kutu;
    int sayfa = 0;   // kaynakSayfa (1..9999)
    SayfaDenetimi denetim = SayfaDenetimi::Kontrol;
};

struct EkranSayfasi {
    int bolum = 0;
    int basiliSira = 0;     // Bolum::sayfalar içindeki sıra
    int basiliSayisi = 0;
    std::optional<int> basiliNo;
    bool bolumBasi = false; // bölümün ilk yaprağı (etiket, başlık; eklenen kitapta başlık metinde olabilir)
    int alt = 0;            // basılı sayfanın kaçıncı ekran sayfası
    int altSayisi = 1;
    int hamBas = 0;         // ilk görünen karakterin bölüm ofseti
    int hamSon = 0;         // son görünen karakterden sonraki ilk görünen karakterin (ya da blok sonunun) ofseti
    // Sayfa sonunda geçerli en derin başlık bloğu (≤ 80 karakter); yoksa bölüm başlığı. İçindekiler
    // ağacına bakmaz (diz yalnız Bolum alır); başlık blokları içindekilerle çoğunlukla örtüşür.
    QString ustBaslik;
    // Satır parçaları sayfa sırasıyla (ofsete göre artan). Eklenen kitapta parçanın konum.x'i sıfırdan büyük olabilir
    // (liste ve alıntı girintisi, tablo hücresi); ızgara tablonun bir satırındaki hücreler aynı y'dedir.
    QList<SatirParcasi> parcalar;
    QList<SusKutusu> susler;
    // Eklenen kitap (paket v2): resimler, süs yazıları, çizgiler ve başlık hücrelerinin dolguları (renk `boya`).
    QList<ResimYeri> resimler;
    QList<SusYazisi> susYazilari;
    QList<AsilIsareti> asilIsaretleri;
    QList<SusCizgisi> cizgiler;
    QList<QRectF> dolgular;
    QList<EkMetin> ekMetinler;
    QList<Hap> haplar;
    QList<NotYeri> notYerleri;     // not işaretlerinin yerleri (sayfa koordinatı)
    QList<EtkinAralik> etkinler;
    qreal yukseklik = 0;           // içerik yüksekliği: son satırın altı
    // Bütün satırlar, yukarıdan aşağı; y'ye ve hama göre artan. Izgara tablonun her satırı tek SatirYeri'dir (satırın
    // üstü/altı, satırdaki ilk hücre yazısının hamı).
    QList<SatirYeri> satirYerleri;

    // y'de başlayan görünümde tamamı görünen ilk satırın ofseti: kutusunun üst çeyreğinden fazlası kesilmemiş ilk
    // satır (üst çeyrek satır aralığıdır, yazı değil). y son satırın da altındaysa son satırınki; satır yoksa hamBas.
    int ustSatirHami(qreal y) const;
    // ham'ı içeren satırın üstü: ofseti ≤ ham olan son satır (ham sayfadan önceyse ilk satır). İlk satırda 0: sayfanın
    // başına gidilince satırın üstündeki bölüm başlığı da görünür.
    qreal hamUstu(int ham) const;

    // [y, y + yukseklik) görünümünde görünen satırların ofset aralığı [bas, son); üst ya da alt çeyreğinden fazlası kesilen
    // satır sayılmaz (ustSatirHami'nin kuralı). Görünen satır yoksa (resim) boş aralık.
    std::pair<int, int> gorunenAralik(qreal y, qreal yukseklik) const;

    // Nokta bir satırın yazılı kısmındaysa altındaki karakterin bölüm ofseti; değilse boş. Izgara tablonun bir satırında
    // birden çok parça aynı y'dedir: noktanın x'indeki hücre.
    std::optional<int> hamKonum(QPointF nokta) const;
    // Bölüm aralığının [bas, son) bu sayfadaki satır satır dikdörtgenleri. tabanlar verilirse her dikdörtgenin
    // satırının taban çizgisi (sayfa y'si) eklenir (alt çizgi).
    QList<QRectF> araliginDikdortgenleri(int bas, int son, QList<qreal>* tabanlar = nullptr) const;
    // Bölüm aralığının satır satır alt çizgileri: yazının inişinin altında, çizginin üst kenarı (tam piksel).
    QList<QLineF> altCizgiler(int bas, int son) const;
};

// İş parçacığı: Qt 6'da QFontDatabase::supportsThreadedFontRendering() yoktur (6.8.2 ve 6.10.2
// başlıklarında denetlendi; Qt 5'teki koşul Qt 6'nın desteklediği platformlarda hep doğrudur), bu
// yüzden diz() koşulsuz bir iş parçacığında çağrılabilir. Bir düzen kurulduktan sonra başka bir iş
// parçacığına verilebilir (sınama: is_parcaciginda_dizilen_ana_iste_okunur), ama hiçbir zaman
// EŞZAMANLI kullanılmaz: QTextLayout'un const yöntemleri (cursorToX, glyphRuns, çizim) iç
// önbelleği tembelce değiştirir. Kullanan taraf (Task 8) bir düzene aynı anda tek iş parçacığından
// erişir (ör. çizim iş parçacığı çizerken GUI isabet sorgusu yapmaz ya da kendi kopyasını kullanır).
class Dizgici {
public:
    explicit Dizgici(DizgiAyarlari ayarlar);
    // İş parçacığı güvenli, yan etkisiz (dizmeSayaci dışında). Bölüm en az bir sayfa verir. iptal (verildiyse) her
    // basılı sayfadan önce sorulur; true dönerse dizgi durur ve sonuç boştur. notNoktalari: not işaretlerinin (📓) yer
    // tutacağı bölüm ofsetleri (NotYeri; Görev 9); BASLIK_NOTU bölüm notudur.
    QList<EkranSayfasi> diz(const Bolum& bolum, Bicim bicim, const std::function<bool()>& iptal = {},
                            const QList<int>& notNoktalari = {}) const;
    // Çağıran iş parçacığındaki diz() çağrı sayısı (thread_local): GUI iş parçacığında dizgi
    // yapılmadığını sınamak için.
    static quint64 dizmeSayaci();
    // Bütün iş parçacıklarındaki diz() çağrı sayısı: okuyucunun (havuzda) yeniden dizip dizmediğini sınamak için.
    static quint64 toplamDizmeSayaci();
    // Bölüm notunun not noktası (P42): işareti bölüm başlığının son harfinin sağında (metindeki başlık bloğu ya da
    // ofsetsiz başlık yazısı); bölümün başlığı yoksa ilk yazılı bloğunun sonunda. NotYeri::ofset de budur.
    static constexpr int BASLIK_NOTU = -1;

private:
    DizgiAyarlari m_ayar;
};

// Herkul'ün Arapça aralıkları (Android ARABIC_RANGE): U+0600–06FF, 0750–077F, 08A0–08FF, FB50–FDFF, FE70–FEFF.
bool arapcaKarakteri(QChar c);

// Dipnot işaretinin hapta görünen yazısı: "[12]" → "12"; "?" olduğu gibi kalır.
QString hapMetni(const QString& isaret);

// Düzen metninden (QTextLayout::text) dizginin eklediği görünmez karakterler atılır (yumuşak tire, LRM, sözcük
// bağlayıcı); satır sonu boşluk olur.
QString dizgiIsaretleriSil(QString metin);

// Düz metnin Arapçası Mushaf'la zengin metni (Qt rich text; arama sonuçları): HTML kaçışlı metin; Arapça koşular (Arapça karakterler ve
// aralarındaki boşluk/harekeler) Herkul Mushaf, gövdenin 1.3 katı boyutta (dizgideki satır içi Arapça kuralı).
QString mushafliHtml(const QString& metin, qreal govdePuntosu);

// Sayfanın kısa alıntısı (not kartı, paylaşım): görünen satırların metni, en çok ~200 karakter ("…" ile). Sayfa bir
// başlık bloğuyla başlıyorsa o atlanır (kartın başlığı zaten üst başlıktır); tablo hücresiyle başlayan sayfada atlanmaz.
QString sayfaAlintisi(const EkranSayfasi& sayfa, const Bolum& bolum);

// hamBas ≤ ham olan son sayfa; ham ilk sayfadan önceyse 0; liste boşsa -1.
int sayfaBul(const QList<EkranSayfasi>& sayfalar, int ham);

} // namespace kelam
