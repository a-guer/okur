#pragma once

// Okuyucu denetleyicisi (QML OkuyucuDenetleyici): açık kitabın ekran sayfaları, gezinme, kaldığın yer, okuma
// oturumu ve içindekiler durumu. Ekran Okuma.qml / Icindekiler.qml; sayfa çizimi SayfaOgesi.
//
// İş parçacıkları. GUI iş parçacığı külliyata ve dizgiciye hiç dokunmaz (sınama: Kulliyat::buIsParcacigindakiErisim
// ve Dizgici::dizmeSayaci artmaz):
//   - açılış işi (ön plan havuzu): kitap bilgisi, bölümler, içindekiler, kayıtlı konumun bölümü (konum::geriYukle)
//     ve o bölümün dizgisi; konum::coz ile ham ofset → sayfaBul;
//   - bölüm işi (ön plan havuzu, 2 iş parçacığı): bir bölümün yüklenip dizilmesi + lügat çizgileri.
//     Gösterilen bölümün komşuları (±1) arkadan dizilir; bellekte yalnız bunlar (ve gösterilen) tutulur;
//   - sayım işi (düşük öncelikli tek iş parçacığı): bütün bölümlerin ekran sayfası sayısı, sırayla, düzenler
//     tutulmadan. Bitene dek sayılmamış bölümler basılı sayfa sayısıyla orantılı tahmin edilir (sira/sayfaSayisi
//     kesinleşince sayfaDegisti).
// Düzenler (QTextLayout) işte kurulur ve GUI'ye verilir; sonra yalnız GUI (isabet) ve çizim iş parçacığı
// (SayfaOgesi::updatePaintNode, GUI beklerken) kullanır: ikisi sahne eşitlemesiyle sıralanır, eşzamanlı değil.
//
// Tek sayfa (Task 8b, kullanıcı isteği 2026-12-03; plandaki "uzun basılı sayfa alt sayfalara bölünür" kararı yalnız tek
// sayfada geçersiz): dizgi kaydirmali, her dolu basılı sayfa tek ekran sayfası (sira/sayfaSayisi basılı sayfa sayar).
// Görünüm yüksekliği dizgiye girmez (yalnız kaydırma sınırı). Kaydırma kaydirma_ ∈ [0, içerik − görünüm]; dikey
// tekerlek/izleme dörtgeni/↑↓/Boşluk kaydırır, sayfa çevirmez (sonda sonaDayandi); yatay hareket basılı sayfa çevirir
// (eylemsizlik koruması çift sayfadaki gibi). Yeni sayfa (geri dönüşte de, telefondaki gibi) en üstte açılır; konuma
// gidişte (geri yükleme, içindekiler, arama) o ofsetin satırı en üstte, arama isabetinde üstünde pay (≤ 160 px). Kaldığın
// yer = görünümün üstünde tamamı görünen ilk satırın ofseti (EkranSayfasi::ustSatirHami): okur kaydırıp üst satır
// değişince çapa o olur ve 400 ms sonra yazılır; iniş ve yeniden dizgi yazmaz. Yeniden dizgide (boyut, yazı) ustCapa_
// satırı yine en üste gelir; Lügat'ta açık kelime (secili_) görünürken yeniden dizilirse (dar pencerede panel açılınca)
// ve görünümün dışına ya da alttaki solma payına düşerse en az kaydırmayla görünür yere gelir, ustCapa_ değişmez (panel
// kapanınca okur eski yerindedir). Kaydırma okuma etkinliğidir (Karar 5a). Çift sayfa değişmedi.
//
// Gezinme: çevirme yalnız hazır sayfalar arasında yapılır; hedef bölüm hazır değilse istek bekler (GUI bloklanmaz,
// son istek geçerli). Çift sayfada görünen çift bölüm içinde (2k, 2k+1), çevirme 2'şer; bölümün tek kalan son
// sayfasının sağı boştur. ciftSayfa = Ayarlar.ciftSayfa && çift sayfa kutusu verilmiş (QML pencere ≥ 1200 iken verir).
//
// Konum korunur: punto/satır/kitap yazısı/iki yana/okuma teması/boya kümesi/boya ayarı ya da kutu değişince 150 ms sonra yeniden
// dizilir; o sırada eski sayfa görünmeye devam eder. Çapa geçerli sayfanın hamBas'ıdır (konumaGit ile gelindiyse
// istenen ham): yeni dizgide çapayı içeren sayfa gösterilir.
//
// Kaldığın yer: okur sayfa değiştirip sayfa 400 ms sabit kalınca konumYaz(kitap, konum::olustur(bolum, ham, basiliSira,
// basiliSayisi), konum::ilerleme(...)); ham, gösterilen sayfada (çiftte sağ sayfada da) ise çapa, değilse sayfa başı.
// Açılış ve yeniden dizgi inişi yazmaz. kapat() ve pasifleşme (Android saveAndPause) her zaman yazar: konum
// değişmediyse kayıtlı konum ve ilerleme aynen (yalnız lastReadTime ilerler); kayıtlı konum yoksa açılış sayfası.
// Oturum (Karar 5a: OkumaOturumu'nun her dönüşü oturumYaz'a gider): ac → ac; çevirme ve etkinlik() → etkinlik;
// uygulamaEtkin(false/true) → duraklat/devam; 5 dk'da bir bosalt; kapat → kapat. Oturum başladığı ve bittiği bölümü de
// taşır (Aşama 3, C4): açılış eşzamansız olduğundan bölüm ilk inişte bilinir; indir() her inişte bolumBilindi çağırır.
// Canlı okuma (masaüstü Orman Task 14): canliOkuma() şu an okunan kitap (OkumaOturumu::okuyor; açılış ve etkin süre
// oturumdan). Varsayılan kurucuyla kurulan okuyucu kitap açınca VeriVekili'ye canlı okumanın kaynağı olarak kaydolur
// (OrmanRaporcu oradan sorar); okuma durumu (okuyor) duraklat / devam / etkinlik / boşaltmayla değişince
// okumaDurumuDegisti → VeriVekili::okumaDegisti. Açılış ve kapanış kitapAcildi / kitapKapandi'yla gider.
//
// Okuma araçları (alt proje 4, Task 5):
//   - İşaretler (vurgu, alt çizgi, not; bölüm notu çizilmez) açık kitabınkilerdir; varsayılan kurucuda IsaretVekili'nin
//     her anlık görüntüsünden. Çapalama (CapaCozucu: kayıtlı aralık alıntıyla uyuşmuyorsa alıntı + bağlamla arama;
//     Android resolveReaderNote) bölümün metnine yapılır, YENİDEN DİZGİ YAPILMAZ: bölüm işinde (dizgiden sonra) ve
//     işaretler değişince çapalama havuzunda (QtConcurrent). Kitabın işaret listesi değişmediyse (vekil her anlık
//     görüntüde yayar) hiçbir iş başlamaz; değişince yalnız girdisi değişen yüklü bölümler yeniden çapalanır. Sonuç
//     gelene dek değişmeyen işaretlerin eski çözümü çizilir (titreme yok), silinenler hemen kalkar. Çözülemeyen işaret
//     çizilmez; listede kalır, silinmez, geri yazılmaz (çapalama yalnız okur).
//   - Çizim dikdörtgenleri (SayfaVerisi::vurgular) GUI'de EkranSayfasi::araliginDikdortgenleri ile, sayfa başına
//     önbellekli (bölüm dizgisi, çapa sonucu ya da okuma teması değişince yeniden).
//   - Metin seçimi [bas, son) gösterilen sayfalarda (seçim çubuğu; Lügat panelinin seciliAyarla'sından ayrı). Okurun
//     sayfa değiştirmesi seçimi temizler.
//   - Yer imi (Karar 5): gösterilen ekran sayfasında (çiftte iki sayfada) [hamBas, hamSon) içinde karakter()'i olan,
//     aynı bölümdeki ilk yer imi.
//
// PDF (paket v3; kitap ekleme Aşama 3 Görev 14):
//   - pdf / pdfSayfaSayisi / taranmis açılış işinde Kulliyat::pdfBilgisi'nden (yapıyla). taranmis dizgiye girer
//     (denetlenemedi işareti çizilmez). gorunenKaynakSayfa(): görünen yerin PDF sayfası (GUI'de, bellekteki bloklardan:
//     üst satırdan önceki son sayfa işareti, yoksa bölümün ilk sayfası; Kulliyat::kaynakSayfa'nın kuralı).
//   - Bekleyen bölüm (bolumHazir false): Kulliyat onu boş bölüm verir, ekran BOLUM_BEKLIYOR gösterir (bekliyor). Gezinme
//     olağandır; ama konum yazılmaz (girerken bekleyen 400 ms yazımı önceki sayfayla hemen yazılır), oturum duraklar
//     (etkinlik ve pencerenin etkinleşmesi sürdürmez), bölüm okunmuş sayılmaz.
//   - Büyüme (paketBuyudu; KitapVekili'den, Görev 11'in tek kararı): kitap kapanmaz. Yeni bilgi işte okunur; hazır
//     olan bölümlere dokunulmaz (sayfa, kaydırma, seçim aynı), bekleyenden hazıra geçenler bellekten düşer ve sayımları
//     yenilenir (yoldaki eski iş sonucu bölüm sürümüyle atılır); gösterilen bölüm bekliyorduysa metni yüklenir ve
//     başına inilir (okurun gidişi sayılmaz) — okur o sırada başka yere gidiyorsa (yükleme sürüyor) gidişi bozulmaz.
//     Yeni metin inene dek gösterilen bölüm bekliyor sayılır (boş kâğıt yok, konum yazılmaz). `taranmis` oturumda
//     sabittir (A3-44): büyümede değişirse sonraki açılışta etkir. Bölüm sayısı değiştiyse (biçim beklemez) yapı
//     yeniden kurulur ve okur yeniden dizgideki gibi aynı satırda kalır (seçim kapanır). Açılış sürerken gelirse
//     açılıştan sonra uygulanır.

#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/okuma/OkumaOturumu.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/okuma/SayfaSayaci.h"
#include "cekirdek/okuma/SureSayaci.h"
#include "cekirdek/orman/OrmanRaporu.h"

#include <QElapsedTimer>
#include <QFuture>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QPointF>
#include <QSet>
#include <QSizeF>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class Ayarlar;
class IsaretVekili;
class SureIzleyici;
class VeriVekili;
class Tema;

// Dizilmiş bölüm (değişmez; GUI'ye verildikten sonra yalnız okunur).
struct OkunanBolum {
    int sira = 0;
    std::shared_ptr<const Bolum> bolum;
    QList<EkranSayfasi> sayfalar;
    QSizeF kutu;                                     // dizildiği metin kutusu
    // Sayfa başına kesik alt çizgiler: anlamı olan sözler (Risale) ve bakılmış kelimeler; çizginin üst kenarı.
    QList<QList<QLineF>> lugatCizgileri;
    QList<QList<QLineF>> anlamCizgileri;   // yalnız anlamı olan sözlerinki (renk solarken bakılmış kelimeler dolgudur)
    QList<QList<std::pair<int, int>>> boyaAraliklari;   // sayfa başına bakılmış kelimeler [bas, son) (bölüm ofseti)
    QList<QStringList> boyaYazilislari;    // aynı sırada katlı yazılışları
    QList<int> notNoktalari;   // dizgide yer tutan not işaretleri (📓; sıralı)
};
using OkunanBolumP = std::shared_ptr<const OkunanBolum>;

// Çapalanmış işaret: bölüm metnindeki çözülmüş aralık (kayıtlı ofsetler değişmez).
struct CozulmusIsaret {
    QString anahtar;
    int bas = 0, son = 0;
    QString renk, tur;
    bool notlu = false;
    bool operator==(const CozulmusIsaret&) const = default;
};

// Bir sayfadaki vurgu çiziminin satır parçası: dolgu (kutu = satırın metin dikdörtgeni) ya da alt çizgi (kutu =
// taban çizgisinin 3 px altında 2 px'lik çizgi). Metni boyamayan işaretler (metinBoyanmaz: bölüm notu, "Not al") yok.
struct VurguCizimi {
    QRectF kutu;
    QRectF satir;   // satırın metin dikdörtgeni (dolguda kutu ile aynı)
    QColor renk;
    bool altCizgi = false;
    bool operator==(const VurguCizimi&) const = default;
};

// Okudukça solan kelimenin satır parçası (Ayarlar.solma): kutu satırın metin dikdörtgeni, son adımda (yalnız işaret)
// kelimenin altındaki küçük işaretin yeri. Dizgide yer tutmaz, yalnız süs katmanında çizilir.
struct SolmaCizimi {
    QRectF kutu;
    int adim = 0;   // kelime_solma::adim
    QColor yazi;    // kelimenin yazı rengi; geçersizse gövdeninki
    bool operator==(const SolmaCizimi&) const = default;
};

// Sayfadaki not işareti (📓, Görev 9): notlu işaretin noktası bu sayfadaysa. Nokta: metni boyamayan notta (bölüm notu, "Not
// al") bittiği cümlenin sonu (anytype::cumleSonu), renkli vurguda vurgunun sonu. Dizgi o noktada dipnot hapı gibi yer
// tutar (NotYeri): `kutu` o yer (kare, altı taban çizgisinin 1 px üstünde; sağdan sola satırda son harfin solunda), `satir`
// satırın kutusu. Aynı noktadaki notlardan en son oluşturulanı (bir işaret). `metin` notun ilk satırı (ekran okuyucu ve
// ipucu); Defter'in taslağında boş.
struct NotIsaretiCizimi {
    QString anahtar;
    QRectF kutu;
    QRectF satir;
    QString metin;
    bool sagdanSola = false;   // paragraf sağdan sola (dokunma payı aynalanır)
    int yuva = -1;             // vurgu notunda vurgunun palet yuvası: 📓 vurgunun renginde (Görev 9b, m9); başka notta -1
    bool operator==(const NotIsaretiCizimi&) const = default;
};

// İçindekiler satırı (ağaç düzleştirilmiş, okuma sırasıyla).
struct IcindekilerSatiri {
    QString baslik;
    int derinlik = 0;           // 0 = üst düzey
    int bolum = -1;             // −1: bölümü bulunamadı (gidilemez)
    std::optional<int> basiliNo;
    int basiliSira = -1;        // bölümdeki basılı sayfa sırası; −1: bölüm başı
    QString katli;              // katliAnahtar(baslik): "Bölüm ara" süzgeci
};

// Açılış işinin kitap yapısı.
struct KitapYapisi {
    KitapBilgisi kitap;
    QList<BolumBilgisi> bolumler;
    QList<IcindekilerSatiri> icindekiler;
    std::optional<int> sonBasiliNo;   // kitabın en büyük basılı sayfa numarası
    PdfBilgisi pdf;                   // paket v3 PDF (Görev 14); değilse boş
};

// Dış bağlantılar: saat (ms) ve okuma verisi uçları. Varsayılanlar duvar saati ve VeriVekili; sınamalar verir.
struct OkuyucuBaglantilari {
    std::function<qint64()> saat;
    std::function<KitapDurumu(const QString& kitap)> durum;
    std::function<void(const QString& kitap, const QString& konumJson, double ilerleme)> konumYaz;
    // basBolum, sonBolum: oturumun başladığı ve bittiği bölüm sırası (0 tabanlı; −1 bilinmiyor).
    std::function<void(const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum)> oturumYaz;
    // Anytype Aşama 1 Task 3: bir sayfa kesintisiz ≥ 10 sn göründü → bölüm okundu (okunan_bolum kaydı). Boşsa yok.
    std::function<void(const QString& kitap, int bolum, qint64 simdi)> bolumOkundu;
    // Ruling 8a: sayfa değişmeden zorla yazım. Depodaki güncel konum korunur, yalnız lastReadTime ilerler (bu arada
    // eşitlemeyle gelen daha yeni uzak konum diriltilmez); kayıtlı konum yoksa yedek konum yazılır. Boşsa
    // konumYaz(yedek) kullanılır.
    std::function<void(const QString& kitap, const QString& yedekKonumJson, double yedekIlerleme)> sonOkumaYaz;
    // Okunan sayfa bırakıldı: görülen kısmındaki bakılmış kelimelerin katlı yazılışları ve okunduğu UTC günü (renk solması;
    // cekirdek/okuma/SayfaSayaci.h). Boşsa yok.
    std::function<void(const QStringList& yazilislar, qint64 gun)> sayfaOkundu;
    std::function<qint64()> tekduze;   // sayfa süresinin saati (ms; duvar saati değişse de geri gitmez); boşsa saat
    SureIzleyici* sure = nullptr;   // okuma süreleri; boşsa bildirilmez
    static OkuyucuBaglantilari varsayilan();
};

class OkuyucuDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString kitap READ kitap NOTIFY kitapDegisti)
    Q_PROPERTY(QString kitapBasligi READ kitapBasligi NOTIFY kitapDegisti)
    Q_PROPERTY(bool hazir READ hazir NOTIFY sayfaDegisti)                 // gösterilecek sayfa var
    Q_PROPERTY(QString hata READ hata NOTIFY kitapDegisti)                // kitap okunamadıysa
    Q_PROPERTY(QString ustBaslik READ ustBaslik NOTIFY sayfaDegisti)      // "Yirmi Üçüncü Söz · Birinci Mebhas"
    Q_PROPERTY(int sira READ sira NOTIFY sayfaDegisti)                    // kitap boyunca ekran sayfası (çiftte sol)
    Q_PROPERTY(int sayfaSayisi READ sayfaSayisi NOTIFY sayfaDegisti)
    Q_PROPERTY(bool sayimBitti READ sayimBitti NOTIFY sayfaDegisti)       // sira/sayfaSayisi kesin
    Q_PROPERTY(QString sayfaEtiketi READ sayfaEtiketi NOTIFY sayfaDegisti)   // "s. 312 / 760" | "Bölüm 3 / 40"
    // Bölüm içi yer: "Bölüm 3 · Sayfa 2 / 14" (ekran sayfası, bölümün ekran sayfaları); bolumIciSira 1'den (0: sayfa yok).
    Q_PROPERTY(QString bolumEtiketi READ bolumEtiketi NOTIFY sayfaDegisti)
    Q_PROPERTY(int bolumIciSira READ bolumIciSira NOTIFY sayfaDegisti)
    Q_PROPERTY(bool risale READ risale NOTIFY kitapDegisti)   // Bicim::Risale: okuyucu paletinin sıcak tonu
    Q_PROPERTY(QString ciftEtiketi READ ciftEtiketi NOTIFY sayfaDegisti)     // "248–249 / 512" | "Bölüm 3 / 40"
    Q_PROPERTY(double ilerleme READ ilerleme NOTIFY sayfaDegisti)
    Q_PROPERTY(QString bolumSonu READ bolumSonu NOTIFY sayfaDegisti)      // "Bölümün sonuna 6 sayfa" | "Bölümün son sayfası"
    Q_PROPERTY(int bolum READ bolum NOTIFY sayfaDegisti)
    // kitapDegisti'nde ve bölüm sayısı değişen büyümede (A3 genel denetim M1) bildirilir.
    Q_PROPERTY(int bolumSayisi READ bolumSayisi NOTIFY bolumSayisiDegisti)
    Q_PROPERTY(int basiliNo READ basiliNo NOTIFY sayfaDegisti)            // 0: yok
    Q_PROPERTY(int sonBasiliNo READ sonBasiliNo NOTIFY kitapDegisti)      // 0: kitapta basılı sayfa yok
    Q_PROPERTY(bool ciftSayfa READ ciftSayfa NOTIFY ciftSayfaDegisti)
    // [{baslik, derinlik, sayfa, durum: "okundu"|"okunuyor"|"", bolum, ham, katli, bekliyor}]; ham −1: basılı sayfa
    // başı; bekliyor: bölümü (paket v3) henüz dönüştürülmedi (A3-40: soluk, "Bekleniyor").
    Q_PROPERTY(QVariantList icindekiler READ icindekiler NOTIFY icindekilerDegisti)
    Q_PROPERTY(int simdikiIcindekiler READ simdikiIcindekiler NOTIFY icindekilerDegisti)   // "okunuyor" satırı; −1
    Q_PROPERTY(QString alinti READ alinti NOTIFY sayfaDegisti)            // geçerli sayfanın ilk ~200 karakteri
    // Tek sayfa (Task 8b): basılı sayfa bölünmez, görünüm içinde dikey kaydırılır.
    Q_PROPERTY(bool kaydirmali READ kaydirmali NOTIFY ciftSayfaDegisti)
    Q_PROPERTY(qreal kaydirma READ kaydirma NOTIFY kaydirmaDegisti)                   // görünümün üstü (sayfa y'si)
    Q_PROPERTY(bool kaydirmaYumusak READ kaydirmaYumusak NOTIFY kaydirmaDegisti)     // son değişim adımlı (canlandır)
    Q_PROPERTY(qreal icerikYuksekligi READ icerikYuksekligi NOTIFY sayfaDegisti)     // gösterilen sayfanın yüksekliği
    Q_PROPERTY(qreal gorunumYuksekligi READ gorunumYuksekligi NOTIFY kaydirmaDegisti)
    Q_PROPERTY(qreal solmaPayi READ solmaPayi CONSTANT)   // görünümün kesilen kenarında metnin solduğu yükseklik
    Q_PROPERTY(bool sonda READ sonda NOTIFY kaydirmaDegisti)                         // görünüm sayfanın sonunda
    // Metin seçimi: {bolum, bas, son, metin (yumuşak tiresiz), sira (seçimin ekran sayfası), sinir (o sayfadaki
    // dikdörtgenlerin birleşimi)}; seçim yoksa boş.
    Q_PROPERTY(QVariantMap secim READ secim NOTIFY secimDegisti)
    Q_PROPERTY(QString yerImi READ yerImi NOTIFY yerImiDegisti)        // gösterilen sayfadaki yer iminin anahtarı ya da ""
    // [{anahtar, baslik, bolumBasligi, tarih (oluşturma, Date)}] bölüm, ofset sırasıyla.
    Q_PROPERTY(QVariantList yerImleri READ yerImleriListesi NOTIFY yerImiDegisti)
    // PDF (Görev 14): kaynak sayfası olan paket v3 kitabı; sayfa sayısı; taranmış (S12); gösterilen bölüm bekliyor.
    Q_PROPERTY(bool pdf READ pdf NOTIFY kitapDegisti)
    Q_PROPERTY(int pdfSayfaSayisi READ pdfSayfaSayisi NOTIFY kitapDegisti)
    Q_PROPERTY(bool taranmis READ taranmis NOTIFY kitapDegisti)
    Q_PROPERTY(bool bekliyor READ bekliyor NOTIFY sayfaDegisti)

public:
    explicit OkuyucuDenetleyici(QObject* ebeveyn = nullptr);
    OkuyucuDenetleyici(std::shared_ptr<const Kulliyat> kulliyat, OkuyucuBaglantilari baglantilar, Ayarlar* ayarlar,
                       Tema* tema, QObject* ebeveyn = nullptr);
    ~OkuyucuDenetleyici() override;

    // Tek cihazda açık (§5.5; AnytypeVekili::kaydediyor değişince çağrılır, sınamalar doğrudan verir): kaydetmeyen
    // kipte okuma kaydı yazılmaz (oturumYaz atlar); kaydetmeye dönüşte o dönemde biriken aralık atılır, yeni aralık
    // geçiş anında başlar. Kaydetmeye geçmeden önceki (kapı kapanmadan okunan) en çok 5 dk'lık aralık yazılamaz:
    // kapı sinyalden önce kapanır; kayıp kabul edilmiştir.
    void kaydetmeDegisti(bool kaydediyor);

    // Lügat panelinde TDV metni görünen maddeler (okuma süreleri; panel kapalıyken boş) ve okurun kelimeye baktığı an.
    void sozlukMaddeleriAyarla(const QList<TdvMaddesi>& maddeler);
    void sozlugeBakildi();

    Q_INVOKABLE void ac(const QString& kitap);
    // Kitabı kayıtlı konum yerine verilen konumda açar (arama sonucu): açılış işi doğrudan o bölümü dizer,
    // [ham, ham + isaretUzunlugu) işaretlenir. Okurun gitmesi sayılır (konum 400 ms sonra yazılır).
    Q_INVOKABLE void ac(const QString& kitap, int bolum, int ham, int isaretUzunlugu);
    Q_INVOKABLE void kapat();
    Q_INVOKABLE void sonraki();
    Q_INVOKABLE void onceki();
    Q_INVOKABLE void ilk();
    Q_INVOKABLE void son();
    // Basılı sayfa numarası yoksa (boş basılı sayfa ekran sayfası vermez, ya da numara kitapta yok) en yakın sayfa.
    Q_INVOKABLE void basiliSayfayaGit(int no);
    Q_INVOKABLE void icindekilerdenGit(int satir);
    Q_INVOKABLE void bolumBasinaGit();
    // ham'ı içeren sayfa; isaretUzunlugu > 0 ise [ham, ham + uzunluk) Tema.isaret ile işaretlenir (sonraki çevirmeye dek).
    // Kitap açılırken çağrılırsa ertelenir ve kayıtlı konumun yerine geçer.
    Q_INVOKABLE void konumaGit(int bolum, int ham, int isaretUzunlugu = 0);
    // Eklenen kitabın iç bağlantısı ("#b_<s>_<i>", cizim::icBaglanti): bölümü yükler, hedef bloğun başına gider (konumaGit
    // gibi; blok bölümde yoksa bölümün başına, Android'le aynı). Biçim geçersiz, kitap açık değil ya da bölüm yoksa false.
    Q_INVOKABLE bool icBaglantiyaGit(const QString& hedef);
    // Tek sayfa ve çift sayfa metin kutuları (piksel). Çift kutu boşsa çift sayfa olamaz.
    Q_INVOKABLE void kutuAyarla(QSizeF tekSayfaKutusu, QSizeF ciftSayfaKutusu);
    Q_INVOKABLE void etkinlik();
    Q_INVOKABLE void uygulamaEtkin(bool etkin);
    // Okuma ekranı yığında üstte mi (Okuma.qml, StackView). Üstüne başka ekran açılınca pencere pasifleşmiş gibi konum ve
    // oturum yazılır, oturum durur; yeniden üste gelince sürer. Örtülüyken pencereye dönüş, çevirme ve kaydırma oturumu
    // başlatmaz, bölüm okunmuş sayılmaz (telefondaki onlyCovered gibi): aynı anda iki kitaba süre yazılmaz.
    Q_INVOKABLE void ustteAyarla(bool ustte);
    // Sayfayı bir pencere ya da panel örtüyor (sözlüğün büyük penceresi, çift sayfanın üstündeki Lügat paneli): renk solmasının
    // sayfa süresi durur. Oturum ve okunan bölüm etkilenmez.
    Q_INVOKABLE void sayfaOrtuluAyarla(bool ortulu);
    // Tek sayfada (Task 8b): dikey hareket kaydırır (çentik = üç satır, yumuşak; piksel aynen), sayfa çevirmez; yatay
    // hareket (baskın eksen yatay) 80 px / 120'lik çentikte basılı sayfa çevirir; eylemsizlik kuralları aşağıdaki gibi.
    // Çift sayfada (değişmedi) tekerlek: dikey bir çentik (120) = bir sayfa; izleme dörtgeni (piksel) 80 px birikince bir sayfa, çevirmeden
    // sonra 250 ms gelen eylemsizlik olayları yok sayılır. Baskın eksen; aşağı/sağa → sonraki.
    // faz: Qt::ScrollPhase (WheelEvent.phase). Bir hareket (ScrollBegin…ScrollEnd) sayfa çevirdiyse ardından gelen
    // ScrollMomentum olayları sonraki ScrollBegin'e dek yok sayılır.
    Q_INVOKABLE void tekerlek(QPointF aci, QPointF piksel, int faz = Qt::NoScrollPhase);
    Q_INVOKABLE QString katliAnahtar(const QString& metin) const;
    // Lügat panelinin seçili kelimesi [bas, son) (bölüm ofseti): sayfaVerisi'nin secili dikdörtgenleri. Arama işaretinden
    // ayrıdır: sayfa çevirmede kalır, yalnız seciliTemizle (panel kapanınca) ya da kitap kapanınca gider.
    Q_INVOKABLE void seciliAyarla(int bolum, int bas, int son);
    Q_INVOKABLE void seciliTemizle();
    // Bölümdeki ham ofsetin konumu (locator v2): konum::olustur(bolum, ham, basılı sayfa sırası, basılı sayfa sayısı).
    // Bölüm bellekte (gösterilen ya da komşu) değilse boş: GUI iş parçacığında külliyat okunmaz.
    Q_INVOKABLE QString konumJsonu(int bolum, int ham) const;
    // Lügat paneline giden dokunuşun haritası (SayfaOgesi::kelimeAt ve secimDokunusu aynı biçimi verir).
    QVariantMap dokunusHaritasi(const KelimeDokunusu& d, int bolum, const QRectF& sinir) const;
    // Açık kitabın koleksiyonu ("risale", "pirlanta", …); kitap açık değilse boş.
    QString koleksiyon() const;
    // Tek sayfada dikey kaydırma (çift sayfada etkisiz). Kaydırma [0, icerik − gorunum] aralığında tutulur; okurun
    // eylemidir: oturum etkinliği (Karar 5a) ve üst satır değişince 400 ms sonra konum yazımı.
    Q_INVOKABLE void kaydirmaAyarla(qreal y);          // mutlak (kaydırma çubuğu)
    Q_INVOKABLE void satirKaydir(int satir);           // ↑/↓: satır yüksekliği (punto × satır) kadar
    // Boşluk / Üst+Boşluk: görünüm eksi bir satır. Sonda Boşluk sonraki basılı sayfaya, başta Üst+Boşluk öncekine geçer.
    Q_INVOKABLE void ekranKaydir(int yon);

    // Kitap boyunca sıradaki ekran sayfası (gösterilen çift ve yüklü bölümler); yoksa nullptr.
    const EkranSayfasi* sayfa(int sira) const;
    struct SayfaVerisi {
        OkunanBolumP bolum;
        int alt = -1;
        QList<QRectF> isaret;   // arama işareti (konumaGit) dikdörtgenleri
        QList<QRectF> secili;   // Lügat panelinin seçili kelimesi (seciliAyarla)
        QList<VurguCizimi> vurgular;   // çapalanmış işaretler (Task 5)
        QList<QRectF> secim;           // metin seçimi (secimAyarla)
        QList<NotIsaretiCizimi> notlar;   // 📓 işaretleri (Görev 9)
        bool solmali = false;             // Ayarlar.solma: bakılmış kelimeler kesik çizgi yerine `solma` ile çizilir
        QList<SolmaCizimi> solma;
        explicit operator bool() const { return bolum && alt >= 0 && alt < bolum->sayfalar.size(); }
        const EkranSayfasi& sayfa() const { return bolum->sayfalar.at(alt); }
    };
    SayfaVerisi sayfaVerisi(int sira) const;
    // Sayfanın ekranda görünen yazısının bölüm ofsetleri [bas, son): tek sayfada kaydırılmış görünüm, çift sayfada sayfanın
    // tamamı. Sayfa ya da görünen satır yoksa boş aralık.
    std::pair<int, int> gorunenAralik(int sira) const;
    // Sayfanın üstündeki başlıklar: bölüm başlığı ve (içindekilerden ya da dizgiden) kısım başlığı (yoksa boş).
    std::pair<QString, QString> basliklar(const SayfaVerisi& v) const;
    // Boya kümesi (katlanmış yazılışlar). Varsayılan kurucuda VeriVekili'den gelir (okuma modelinin boyamaKumesi:
    // açılmış maddeler). Ayarlar.boyama kapalıyken etkin küme boştur.
    void boyamaKumesiAyarla(const QSet<QString>& kume);
    // Rengi solmuş yazılışlar → adım (VeriVekili::solmaAdimlari). Yeniden dizgi istemez: yalnız süsler değişir.
    void solmaAdimlariAyarla(const QHash<QString, int>& adimlar);

    // ---- Okuma araçları (Task 5) ----
    // Açık kitabın işaretleri ve yer imleri (başka kitabınkiler yok sayılır). Varsayılan kurucuda IsaretVekili'den.
    // Liste öncekiyle aynıysa hiçbir şey yapılmaz.
    void isaretlerAyarla(const QList<kelam::Isaret>& isaretler);
    void yerImleriAyarla(const QList<YerImi>& yerImleri);
    // Bölümün çapalanmış (çizilen) işaretleri; bölüm yüklü değilse ya da çapalanmadıysa boş.
    QList<CozulmusIsaret> cozulmusIsaretler(int bolum) const;
    // Bölümün son çapalama girdisi (kayıtlı halleriyle; çapalama yoksa boş). Bunda olup cozulmusIsaretler'de olmayan
    // işaret çözülemedi; bunda (aynı haliyle) olmayan bölüm işareti henüz çapalanmadı (iş sürüyor).
    QList<kelam::Isaret> capalananlar(int bolum) const;
    OkunanBolumP okunanBolum(int bolum) const;   // yüklü değilse boş
    // Uçlar kelime içindeyse kelime sınırına genişler (genislet = false: genişlemez; vurgu menüsü işaretin kendi
    // aralığını seçer), baştaki/sondaki boşluk atılır, gösterilen sayfaların dışı kırpılır. Boş kalırsa seçim
    // temizlenir.
    Q_INVOKABLE void secimAyarla(int bolum, int bas, int son, bool genislet = true);
    Q_INVOKABLE void secimTemizle();
    // Defter'de yazılmayı bekleyen "Not al" taslaklarının 📓'ü (kaydı yok; Görev 9): `bolum`un `ofset`inde. Taslak kaydolunca
    // ya da bırakılınca anahtarıyla kaldırılır; birden çok taslak olabilir.
    Q_INVOKABLE void notTaslagiGoster(int bolum, int ofset, const QString& anahtar);
    // kaydedildi: taslak kaydoldu (Defter); noktası kayıt çapalanana dek kalır (R2-m2).
    Q_INVOKABLE void notTaslagiKaldir(const QString& anahtar, bool kaydedildi = false);
    QVariantMap secim() const;
    // Seçimin Lügat dokunuşu (LugatDenetleyici::ac biçimi; secimDokunusu): seçim yoksa ya da tek kelime çok uzunsa boş.
    Q_INVOKABLE QVariantMap secimDokunusu() const;
    QString yerImi() const { return yerImi_; }
    QVariantList yerImleriListesi() const;
    Q_INVOKABLE void yerImineGit(const QString& anahtar);
    // Yeni yer iminin ofseti: tek sayfada görünümün üst satırı, çiftte sayfa başı (ustSatirHami).
    int konumHami() const { return ustSatirHami(); }

    // ---- PDF (Görev 14) ----
    bool pdf() const { return yapi_ && yapi_->pdf.sayfaSayisi > 0; }
    int pdfSayfaSayisi() const { return yapi_ ? yapi_->pdf.sayfaSayisi : 0; }
    // Açılıştaki değer; oturum boyunca değişmez (A3-44: büyümede değişirse sonraki açılışta etkir).
    bool taranmis() const { return yapi_ && yapi_->pdf.taranmis; }
    bool bekliyor() const;   // gösterilen bölüm (paket v3) henüz dönüştürülmedi
    // Bölüm (paket v3) henüz dönüştürülmedi; QML'de sayfa öğesinin kendi bölümü için (çift sayfanın iki yanı). Büyümede
    // metni gelen gösterilen bölüm, yeni dizgisi ekrana inene dek bekliyor sayılır (boş kâğıt aralığı yok).
    Q_INVOKABLE bool bolumBekliyor(int bolum) const;
    // Görünen yerin PDF sayfası (1..pdfSayfaSayisi); PDF değilse ya da sayfa yoksa 0. GUI'de, bellekteki bloklardan.
    Q_INVOKABLE int gorunenKaynakSayfa() const;
    // Açık kitabın paketi büyüdü (KitapServisi'nin büyüme kararı; varsayılan kurucuda KitapVekili::paketBuyudu'ya
    // bağlı). Başka kitapsa bir şey yapmaz.
    Q_INVOKABLE void paketBuyudu(const QString& kitap);
    // Sınamalar: başlatılan çapalama işi sayısı (bölüm işindeki çapalama dahil).
    quint64 capalamaSayisi() const { return capalamaSayisi_; }
    // Sınamalar: bekleyen iş kalmadı (açılış, bölüm işleri, yeniden dizgi; sayimDahil ise bölüm sayımı da).
    bool bosta(bool sayimDahil = true) const;
    // Sınamalar: bütün denetleyicilerin havuzlarda süren (başlamış, bitmemiş) iş sayısı.
    static int surenIsSayisi();

    QString kitap() const { return kimlik_; }
    QString kitapBasligi() const;
    // Şu an okunan kitap (Task 14; ForestLiveReading.snapshot): kitap açık ve okunuyorsa; değilse yok.
    std::optional<CanliOkuma> canliOkuma() const;
    bool hazir() const { return bool(gorunen_); }
    QString hata() const { return hata_; }
    QString ustBaslik() const;
    int sira() const { return sira_; }
    int sayfaSayisi() const { return sayfaSayisi_; }
    bool sayimBitti() const;
    QString sayfaEtiketi() const;
    QString bolumEtiketi() const;
    int bolumIciSira() const { return gorunen_ ? alt_ + 1 : 0; }
    bool risale() const { return yapi_ && yapi_->kitap.bicim == Bicim::Risale; }
    QString ciftEtiketi() const;
    double ilerleme() const;
    QString bolumSonu() const;
    int bolum() const { return bolum_; }
    int bolumSayisi() const;
    int basiliNo() const;
    int sonBasiliNo() const;
    bool ciftSayfa() const;
    QVariantList icindekiler() const;
    int simdikiIcindekiler() const { return simdikiIcindekiler_; }
    QString alinti() const;
    bool kaydirmali() const { return !ciftSayfa(); }
    qreal kaydirma() const { return kaydirma_; }
    bool kaydirmaYumusak() const { return yumusak_; }
    qreal icerikYuksekligi() const;
    qreal gorunumYuksekligi() const { return tekKutu_.height(); }
    bool sonda() const;
    static constexpr QSizeF SOLMA_ISARETI{12, 2};   // son adımın kelimenin altındaki kırmızı işareti
    static constexpr qreal SOLMA_PAYI = 28;
    qreal solmaPayi() const { return SOLMA_PAYI; }
    // Görünümün üstünde tamamı görünen ilk satırın bölüm ofseti (tek sayfa; çiftte sayfa başı). Sınama ve tanılama.
    int ustSatirHami() const;
    // notIcinDiz'in yeni dizgiyi yerine koyduğu an (kaydirmaDegisti okurun kaydırması değil).
    Q_INVOKABLE bool yerindeDiziliyor() const { return yerindeDiziliyor_; }
    // Ekran sayfasında çizilen işaretler (metni boyamayanlar hariç), metin sırasıyla: [{anahtar, sinir}] (sinir: işaretin
    // sayfadaki ilk dikdörtgeni). Klavyeyle vurgu menüsü (Görev 9b, m6).
    Q_INVOKABLE QVariantList sayfaVurgulari(int sira) const;

signals:
    void kitapDegisti();
    void bolumSayisiDegisti();
    void sayfaDegisti();
    void ciftSayfaDegisti();
    void icindekilerDegisti();
    void kitapKapandi(const QString& kitap);
    // Kitap açıkken pencere pasifleşti; konum ve oturum yazımlarından sonra (Anytype'a okuma günlüğü beklemeden gitsin).
    void okumaPasiflesti(const QString& kitap);
    void kitapAcildi(const QString& kitap);   // Takip raporu (masaüstü Orman Task 13)
    void okumaDurumuDegisti();                // canlı okuma (Task 14): okunuyor ↔ okunmuyor
    void konumYazildi(const QString& konumJson);   // her konum yazımında (sınama ve tanılama)
    void kaydirmaDegisti();
    void kaydirildi();      // okur aynı sayfada kaydırdı (sayfa değişimi ve yeniden dizgi değil): kaydırma tutamağı belirir
    void sonaDayandi();     // tek sayfada sondayken aşağı kaydırma istendi (ekran "sonraki sayfa →" ipucunu gösterir)
    void seciliDegisti();   // seçili kelime değişti (SayfaOgesi yeniden çizer)
    void secimDegisti();
    void yerImiDegisti();
    void solmaDegisti();       // solma ayarı ya da adımları değişti (SayfaOgesi yalnız süsleri yeniden çizer)
    void isaretlerDegisti();   // bir bölümün çapalanmış işaretleri değişti (SayfaOgesi yeniden çizer)
    // `bolum` 📓'leri için yerinde yeniden dizildi (seçim ve yer korundu): okuma ekranı seçim çubuğunu seçimin yeni
    // yerine taşır; vurgu menüsünü yalnız işaretin bölümüyse kapatır (Görev 9b, R3-m1). Bu iş sırasında yayılan
    // kaydirmaDegisti'de yerindeDiziliyor() true.
    void yerindeDizildi(int bolum);

private:
    struct Hedef {
        // Konum: hedefKonumu_, Blok: hedefBlok_ bölüm yüklenince çözülür.
        enum Tur { Bas, Son, Ham, Basili, Konum, Blok } tur = Bas;
        int bolum = 0;
        int deger = 0;
        int isaretUzunlugu = 0;
    };
    struct Capa {
        QList<kelam::Isaret> girdi;            // çapalanan işaretler (bölümün, kayıtlı haliyle)
        QList<CozulmusIsaret> cozulmus;
        bool gecici = false;                   // girdi değişti, iş sürüyor: yalnız değişmeyenler
    };
    using CapaP = std::shared_ptr<const Capa>;

    void acHedefle(const QString& kitap, std::optional<Hedef> hedef);
    void ayarlarDegisti();
    void yenidenDiz();
    DizgiAyarlari dizgiAyarlari() const;
    QSet<QString> etkinKume() const;   // Ayarlar.boyama ? boyaKumesi_ : {}
    QSizeF etkinKutu() const;
    void acilisiBaslat();
    void bolumYukle(int bolum);
    void sayimiSurdur();
    void git(const Hedef& h, bool acilisHedefi = false);
    int simdikiSatir(int bolum, int basiliSira) const;   // içindekiler "okunuyor" satırı = üst başlığın kısmı
    void hedefiUygula();
    // Gösterilen sayfayı değiştirir. capa: yeni dizgide aranacak ham (yoksa sayfanın başı). kullanici: okurun
    // çevirmesi (oturum etkinliği + 400 ms sonra konum yazımı); yeniden dizgide false.
    // Tek sayfada ust verilirse o ofsetin satırı en üste (pay kadar aşağıda) kaydırılır; yoksa sayfa en üstte açılır.
    void indir(int bolum, int alt, std::optional<int> capa, bool kullanici, std::optional<int> ust = std::nullopt,
               qreal pay = 0, qreal eskiKaydirma = 0);
    void sayilariGuncelle();
    int bolumSayfaSayisi(int b) const;   // bilinen ya da tahmin
    int adim() const { return ciftSayfa() ? 2 : 1; }
    // Konum yazımı (zorla: kapanış ve pasifleşme). Okur sayfa değiştirdiyse gösterilen konum; değiştirmediyse
    // yalnız zorla iken taban (kayıtlı ya da son yazılan konum, ilerlemesiyle aynen; yoksa açılış sayfası).
    void konumuYaz(bool zorla);
    std::pair<QString, double> gosterilenKonum() const;
    void oturumYaz(const std::optional<Oturum>& o);
    // Okunan bölüm (Task 3): gösterilen sayfa izleyiciye bildirilir (pencere etkin, kaydediyor, sayfa hazır değilse
    // izleme kesilir); eşik dolduysa bag_.bolumOkundu. okunanSaati_ 1 sn'de bir ikisini
    // çağırır; kapanış/pasifleşmede yalnız kontrol (son bir saniye boşa gitmesin).
    void bolumGorunumunuGuncelle();
    void okunanBolumuKontrolEt();
    // Renk solması: ekrandaki sayfanın süresi ve görülen kısmı sayaca; sayfa değiştiyse bırakılan okunduysa kelimeleri
    // bag_.sayfaOkundu'ya. Sayfa ya da görünüm değişince, okuma durup sürünce ve okunanSaati_ ile çağrılır.
    void sayfaSuresiniGuncelle();
    void okunanSayfalariYaz(const QList<SayfaSayaci::Okunan>& okunan);
    qint64 tekduzeSaat() const { return bag_.tekduze ? bag_.tekduze() : bag_.saat(); }
    QList<SolmaCizimi> solmaCizimleri(const OkunanBolumP& v, int alt) const;
    // Ekrandaki basılı sayfa(lar) ve panelin maddeleri SureIzleyici'ye (kayıt tasarımı B1, B8); ekran örtülüyken hiçbiri.
    void sureyiBildir();
    // Okuma sürer (true) ya da konum ve oturum yazılıp durur (uygulamaEtkin, ustteAyarla).
    void okumayiSurdur(bool sursun);
    // is'ten önce ve sonra oturum_.okuyor() farklıysa okumaDurumuDegisti.
    void okumaDurumunuIzle(const std::function<void()>& is);
    void icindekilerDurumunuGuncelle();
    void tumunuBirak();
    // Tek sayfa kaydırması: y sınırlanır; okur ise (kullanici) oturum etkinliği ve üst satır değişince konum yazımı.
    void kaydir(qreal y, bool yumusak, bool kullanici);
    qreal enCokKaydirma() const;
    bool seciliGorunur() const;            // tek sayfada: Lügat'taki kelimenin bir parçası görünümde
    qreal seciliyeKaydir(qreal y) const;   // y'den en az kayan, kelimeyi solma payının üstünde gösteren kaydırma
    qreal satirYuksekligi() const;

    std::shared_ptr<const Kulliyat> kulliyat_;
    OkuyucuBaglantilari bag_;
    Ayarlar* ayarlar_;
    Tema* tema_;
    OkumaOturumu oturum_;
    bool kaydetme_ = true;   // false: kaydetmeyen kip, oturumYaz yazmaz
    bool pencereEtkin_ = true;   // uygulamaEtkin: pasif pencere sayfayı "görünür" saymaz
    bool ustte_ = true;          // ustteAyarla: üstüne başka ekran açılmış okuma ekranı okunmuyor
    bool ortulu_ = false;        // sayfaOrtuluAyarla
    BolumGorunumIzleyici izleyici_;
    SayfaSayaci sayac_;
    OkunanBolumP sayacBolumu_;   // sayac_.sayfa()'nın bölümü (sayfa bırakılınca bölüm bellekten çıkmış olabilir)
    int sayacAdimi_ = 1;         // o sayfada yan yana duran ekran sayfası
    QList<TdvMaddesi> sozlukMaddeleri_;
    QPointer<VeriVekili> canliVekil_;   // yalnız varsayılan kurucuda (QML okuyucusu)

    QString kimlik_;
    QString hata_;
    std::shared_ptr<const KitapYapisi> yapi_;
    quint64 nesil_ = 0;            // dizgi ayarları ya da kitap değişince artar; eski işlerin sonucu atılır
    // Denetleyicinin havuzlara verdiği işler (bitenler yeni iş eklenirken atılır). Yıkıcı iptal bayrağını kaldırır:
    // kuyruktaki iş başlar başlamaz döner; sonra hepsini bekler (süreç kapanırken iş yazı tiplerine erişmesin).
    std::shared_ptr<std::atomic_bool> iptal_ = std::make_shared<std::atomic_bool>(false);
    QList<QFuture<void>> isler_;
    void isEkle(const QFuture<void>& is);
    QHash<int, OkunanBolumP> bolumler_;
    QSet<int> yukleniyor_;
    int acilisSurdu_ = 0;          // süren açılış işi
    QList<int> sayilar_;           // bölüm başına ekran sayfası; −1 bilinmiyor
    QSet<int> yenidenSayilacak_;   // sayılmış, yüklü değilken 📓'leri değişen bölümler (P41c)
    bool sayimSuruyor_ = false;
    std::optional<Hedef> bekleyen_;
    QString hedefKonumu_;              // Hedef::Konum'un konumu (yer imi locatorJson)
    QString hedefBlok_;                // Hedef::Blok'un blok kimliği (iç bağlantı)
    std::optional<Hedef> ertelenen_;   // açılış sürerken istenen konum (ac(kitap, bolum, …) ya da konumaGit)
    bool yenidenDiziliyor_ = false;   // bekleyen hedef yeniden dizgiden (okurun çevirmesi değil)
    bool seciliKorunur_ = false;      // yeniden dizgi başlarken Lügat'taki kelime görünüyordu
    bool acilisInisi_ = false;        // bekleyen hedef açılışın kayıtlı konumu (okurun çevirmesi değil)
    bool konumDegisti_ = false;       // son yazımdan (ya da açılıştan) sonra okur sayfa değiştirdi
    QString tabanKonum_;              // kayıtlı ya da son yazılan konum
    double tabanIlerleme_ = 0;
    bool momentumEngeli_ = false;     // bu hareket çevirdi: eylemsizlik olayları yok sayılır
    DizgiAyarlari aktifAyar_;         // nesil_'in dizgi ayarları
    QSet<QString> aktifKume_;

    OkunanBolumP gorunen_;         // gösterilen bölüm (yeniden dizilirken eskisi kalır)
    int bolum_ = -1, alt_ = 0;
    int capa_ = 0;                 // gösterilen bölümde çapa ham ofseti
    struct BolumAraligi { int bolum = -1, bas = 0, son = 0; };
    BolumAraligi isaret_;
    BolumAraligi secili_;
    BolumAraligi secim_;
    int sira_ = 0, sayfaSayisi_ = 0;
    int simdikiIcindekiler_ = -1;
    QVariantList icindekilerOnbellegi_;

    QSizeF tekKutu_, ciftKutu_;
    QSet<QString> boyaKumesi_;
    QHash<QString, int> solmaAdimlari_;
    bool solmaAcik_ = false;       // Ayarlar.solma'nın çizilen değeri
    bool sonCiftSayfa_ = false;

    QTimer diziciSaati_;           // 150 ms erteleme
    QTimer konumSaati_;            // 400 ms
    QTimer bosaltmaSaati_;         // 5 dk
    QTimer okunanSaati_;           // 1 sn: sayfa görünme süresi (okunan_bolum)
    qint64 sonCevirme_ = -1'000'000;
    QPointF biriken_;              // izleme dörtgeni pikselleri
    QPointF birikenAci_;
    qreal kaydirma_ = 0;           // tek sayfa: görünümün üstünün sayfadaki y'si
    bool yumusak_ = false;
    int ustSatir_ = -1;            // kaydirma_'daki üst satırın ofseti (değişince konum yazılır)
    // Yeniden dizgide en üste gelecek ofset: okur kaydırınca üst satır, inişte istenen ofset (telefonun satır ortasındaki
    // konumu da). Yeniden dizgi değiştirmez: art arda boyut değişimlerinde üst satır geri kaymaz.
    int ustCapa_ = 0;
    QElapsedTimer acilisSuresi_;
    // PDF (Görev 14): bölüm sürümü büyümede (bekleyenden hazıra) artar, yoldaki eski bölüm/sayım sonucu atılır.
    QHash<int, int> bolumSurumu_;
    bool buyumeBekliyor_ = false;      // açılış sürerken paketBuyudu geldi
    bool bekleyenDuraklatti_ = false;  // oturum bekleyen bölüm yüzünden duraklatıldı
    // Gösterilen bölümün metni büyümede geldi ama ekranda hâlâ bekleyen görünümü var (indir yenisini koyunca kalkar).
    bool gorunenBayat_ = false;
    bool yapiBekliyor(int bolum) const;   // yalnız paketin bilgisi (gösterim durumu değil)
    // yeniYapi: bölüm sayısı değiştiyse yeniden kurulan yapı (yoksa boş; yalnız pdf bilgisi değişir).
    void buyumeyiUygula(const PdfBilgisi& yeni, std::shared_ptr<const KitapYapisi> yeniYapi);

    // Okuma araçları (Task 5).
    void isaretleriBol();               // isaretler_ → bolumIsaretleri_; yüklü bölümlerin çapası güncellenir
    void capalaBaslat(int bolum);       // bölüm yüklüyse ve iş sürmüyorsa çapalama havuzunda
    void capaKoy(int bolum, CapaP capa);
    bool capaGuncel(int bolum) const;
    QList<VurguCizimi> vurgular(const OkunanBolumP& v, int alt) const;
    void yerIminiGuncelle(bool listeDegisti);
    std::optional<int> secimSirasi() const;   // seçimin gösterilen ekran sayfası

    QPointer<IsaretVekili> isaretVekili_;   // varsayılan kurucuda: işaretler ve yer imleri buradan
    QList<kelam::Isaret> isaretler_;
    QList<YerImi> yerImleri_;
    QString yerImi_;
    QHash<int, QList<kelam::Isaret>> bolumIsaretleri_;   // açık kitabın çizilecek işaretleri, bölüm başına
    QHash<int, CapaP> capalar_;
    QSet<int> capalaniyor_;
    quint64 capaNesli_ = 0;        // kitap değişince artar
    quint64 capalamaSayisi_ = 0;
    struct VurguOnbellegi {
        OkunanBolumP bolum;
        CapaP capa;
        bool koyu = false;
        QList<VurguCizimi> vurgular;
    };
    mutable QHash<std::pair<int, int>, VurguOnbellegi> vurguOnbellegi_;   // (bölüm, alt)
    mutable QHash<std::pair<int, int>, std::pair<OkunanBolumP, QList<SolmaCizimi>>> solmaOnbellegi_;   // (bölüm, alt)
    QList<NotIsaretiCizimi> notIsaretleri(const OkunanBolumP& v, int alt) const;
    // Bölümün 📓 noktaları (çapadan ve taslaklardan); çapa güncel değilse boş (bilinmiyor).
    std::optional<QList<int>> notNoktalari(int bolum) const;
    void notlarDegistiMi();          // yüklü bölümlerin noktaları dizgidekinden farklıysa yeniden dizgi
    void notlarIcinYenidenDiz();     // noktası değişen her yüklü bölüm için notIcinDiz
    void notIcinDiz(int bolum);      // yalnız bu bölüm yeniden dizilir (seçim, yer ve sayım korunur)
    QSet<int> notDiziliyor_;
    QTimer notDizgiSaati_;
    struct NotTaslagi {
        int bolum = -1, ofset = 0;
        bool kayitBekleniyor = false;   // kaydoldu, kayıt henüz çapada değil
    };
    static constexpr int KAYIT_BEKLEME_MS = 3000;
    bool kayitCapada(int bolum, const QString& anahtar) const;   // bölümün güncel çapasında notlu kayıt
    QList<kelam::Isaret> notGirdisiOf(int bolum) const;           // 📓 girdisi: işaretler + bölüm notları
    QHash<int, QList<kelam::Isaret>> bolumNotlari_;              // notlu bölüm notları, bölüm başına (P42)
    bool yerindeDiziliyor_ = false;
    QHash<QString, NotTaslagi> notTaslaklari_;   // anahtar → geçici 📓'ün yeri
};

} // namespace kelam
