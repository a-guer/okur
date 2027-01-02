#include "cekirdek/dizgi/Dizgici.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/dizgi/Heceleme.h"
#include "cekirdek/dizgi/TabloDizgisi.h"
#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/MetinKurucu.h"

#include <QFontMetricsF>
#include <QGlyphRun>
#include <QHash>
#include <QSet>
#include <QRawFont>
#include <QTextLayout>

#include <algorithm>
#include <atomic>
#include <limits>

// Dizgi kuralları: herkul.org okuyucusunun biçimleri (docs/superpowers/specs/2026-12-16-herkul-metin-gorunumu.md §1).
// P = punto, L = P × satir, D = max(14, 0.74 P), boy = bloğun yazı boyu. "Yeni" kitaplar Risale, Pırlanta ve eklenen
// kitaplardır (Kitaplarım: tablonun Risale satırları); tümü Arapça olanlarda (Arapça kitap, dua, tesbihat) kırmızı yoktur
// ve Arapça 1.45 P'dir (satırı yine 1.8 boy). Ağırlıkla Arapça eklenen kitap (Bolum::arapcaAgirlikli) yeni ölçülerde,
// kırmızısızdır: kırmızı karışık metinde vurgudur.
//
//   Tür                 Yazı               Satır             Renk          Hiza          Alt (üst)
//   Paragraf, Liste     gövde 400, P       L                 gövde         bloğun        Pırlanta 24, Risale 12
//   Bölüm başlığı       gövde 500, 40 px*  1.1 boy           mürekkep      sol           24, çizgi 64×2, 44
//   Pırlanta başlığı    gövde 700, .95 P   max(28, 1.25 boy) gövde         sol           16 (24)
//   Risale başlığı      gövde 700,         max(28, 1.25 boy) gövde         bloğun        12 (12)
//                       1.2 / 1.1 / 1.0 P
//   Arapça, Pırlanta    Mushaf 1.5 P       1.8 boy           vurgulu       sağ           24
//   Arapça, Risale      Mushaf 1.3 P       1.8 boy           vurgulu       bloğun, orta  12
//   Farsça              Mushaf 1.3 P       1.9 boy           gövde         sağ           24
//   Şiir                gövde 400 eğik, P  L                 gövde         sol, 26 px    24; solunda 2 px çizgi
//   İmza                gövde 400 eğik, D  D × 20/14         gövde %70     sağ           24
//   Şiirin altında imza gövde 400, D       D × 20/14         gövde %70     sol, 26 px    24 (4); şiirin çizgisi sürer
//   Kaynakça            gövde 400, D       D × 20/14         gövde %80     bloğun        24
//   Dipnot              gövde 400, D       D × 20/14         gövde %80     iki yana,     8; sayfa altı listesinde
//                                                                         4 px içeriden
//   * metin kutusu 480 px'ten darsa 30 px; harf aralığı -0.02 em.
//
//   "bloğun" hizasında IKI_YANA iki yana yaslıdır (ayar kapalıysa sola); başlıkta ve Risale Arapçasında ortalanır.
//   Herkul Souven'de 400'ün yerine Light (Android gibi).
//   Bölüm başlığı: bölümün ilk ekran sayfasının başında "N. BÖLÜM" etiketi (arayüz 700, 11 px, +0.16 em, vurgu; altında
//   16 px), başlık ve çizgisi. Başlık Pırlanta'da derinlik 0 bloğu, Risale'de bölüm adını taşıyan ilk başlık bloğudur;
//   öyle bir blok yoksa ofsetsiz yazıdır (EkMetin) ve metindeki bloklar olduğu gibi kalır. Eklenen kitapta Risale'deki
//   gibi, ama etiketsiz: kapak ve önsöz de bölüm sayıldığından "N. BÖLÜM" kitabın kendi numarasını tutmazdı.
//   Şiir: komşu iki şiir bloğundan en az biri tek dizeyse (satır sonu yok) araları 0'dır ve çizgi sürer: kaynakta dize
//   başına bir blok vardır. İkisi de çok dizeliyse kıtadır, araları 24 px.
//   Satır içi: eğik → eğik + vurgulu; kalın → 700; Arapça (ParcaTuru::Arapca ve Arapça Unicode aralıkları) → Mushaf
//   1.3 boy, vurgulu, satır en az 1.8 × Arapça boyu. Bloğun kendi eğiği (şiir, imza) kırmızı yapmaz. İmza ve kaynakçanın
//   saydamlığı içindeki vurguya da uygulanır (sitede bloğun opaklığıdır).
//   1.8'lik Arapça satırda üst satırın harekesi alttakine değmez (bütün külliyatın satır çiftlerinde ölçüldü).
//   Dipnot işareti: küçük hap (Hap). Yazısı ayraçsız işaret, arayüz 700, max(12, 0.63 P), vurgu; kutusu en az 20 × 20,
//   yazının iki yanında 4 px, dışında 2 px, altı taban çizgisinde. Düzende aynı rakamlar saydam durur; hapın genişliğini
//   son rakamın harf aralığı verir (boşluk karakteri değil: iki yana yaslarken esnemez). Önünde sözcük bağlayıcı (hap
//   sözünden kopup alt satıra düşmez) ve LRM (Arapça sözden sonra rakam Arapça sayıya dönüp sözün soluna kaçmaz) var.
//   Dipnot listesi: basılı sayfanın metni bitince 24 px, tam genişlik 1 px çizgi, 16 px, "Dipnotlar" (gövde 700, D, %60),
//   8 px, notlar. Pırlanta'da notlar sayfanın sonundaki kesintisiz Dipnot bloklarıdır ve numaraları metindedir
//   (Parca::numara: 700, vurgu); ardından metin gelen Dipnot bloğu yerinde kalır. Risale'de not sayfanın `dipnotlar`
//   listesindedir, numarası metinde yoktur: onu gösteren işaretin sayısı (yoksa sırası) EkMetin olarak konur ve ilk satır
//   5 px sağından başlar. Çizgi ve "Dipnotlar" ilk notun ilk satırıyla aynı yapraktadır; taşan liste başlıksız sürer.
//   Pırlanta'da kaynak bölümün notlarını son sayfalarına koyar; site notu işaretin sayfasının altında da gösterir (Karar
//   O10): işaretin notu başka basılı sayfadaysa sayfanın en sonuna ayrı bir "Dipnotlar" listesinde ofsetsiz kopyası
//   (EkMetin) dizilir, her not bir kez ve bütün paragraflarıyla. Asıl bloklar yerinde kalır; aralarında kopyası gösterilen
//   varsa listelerinin başlığı "Bölümün dipnotları"dır. Kopya ofsetli satırlardan sonra geldiği için onların yeri
//   değişmez; yaprağa sığmayan kopya sonraki yaprağa taşar (metni olmayan yaprak, bkz. diz).
//   Eklenen kitap Risale yolunu izler: notlar sayfanın `dipnotlar` listesindedir, numarası işaretin sayısıdır (işaret
//   tablo hücresinde de olabilir: notNumarasi hücrelere bakar); bölüm tek basılı sayfadır, liste bölümün sonundadır; O10
//   kopyası yoktur, not penceresi (notBul) tek yoldur.
//   Heceleme: başlık ve Arapça dışındaki bloklarda Türkçe hece sınırlarına yumuşak tire (Heceleme.h); terkip ekinin
//   (esmâ-i) tiresinden sonra sözcük bağlayıcı: ek tek başına alt satıra düşmez. İkisi de yalnız görünen metinde;
//   ofsetler değişmez.
//   Boşluk: Android appendRuns gibi HTML daraltması (baştaki/sondaki boşluk yok, ardışık tek); bloğun sonundaki satır
//   sonları çizilmez, içindekiler korunur (metindeki \n Pırlanta HTML'inin kaynak biçimidir, daraltılır).
//   Eklenen kitabın (paket v2) blokları (plan R6, R11; ölçüler Android'le aynı):
//   Liste maddesi      paragraf; girinti derinlik × 1,6 em; işaret (cizim::listeIsareti) süs yazısıdır (SusYazisi, metne
//                      girmez): gövde yazısıyla, ilk satırın taban çizgisinde, girintinin 0,4 em dışında biter. `devam`
//                      işaretsiz. Altyazı olan madde (li içindeki figcaption) altyazıdır: işaretsiz, girintisiz.
//   Alıntı             girinti 1,2 em (maddeyse + liste girintisi); 0,4 em'de 2 px `cizgi` çizgisi bloğun satırları
//                      boyunca, bitişik alıntılarda kesintisiz.
//   Altyazı            gövde 400, 0,85 P, satırı 0,85 P × satır, soluk (eğiği de), ortalı.
//   Sayfa işareti      "— 85 —", gövde 0,8 P, soluk, ortalı; üstte ve altta 0,5 em (kutunun içinde); metne girmez.
//   Resim              cizim::resimBoyutu(…, kutu genişliği, resimSiniri; sayfalı kipte en çok kutu yüksekliği), ortalı;
//                      bölünmez (kalan yere sığmazsa sonraki yaprakta). Varlıksız resim yer tutucudur: kutu genişliğinde,
//                      3 L yüksekliğinde, ortasında "Resim gösterilemiyor" ve alt (altyazı yazısıyla).
//   Tablo              TabloDizgisi.h: ızgara (kutudan darsa ortalı; hücre gövde P, başlık hücresi 700 ve `boya`
//                      dolgusu, 1 px çizgiler, iç boşluk 0,4 / 0,25 em, yazı dikeyde ortalı) satır gruplarından yapraklara
//                      bölünür; ilk satır grubu başlıksa süren yaprak onun ofsetsiz kopyasıyla açılır (başlık + en yüksek
//                      grup sığıyorsa). Sığmazsa kart düzeni (R19): ilk satır başlıksa "sütun şeridi" (başlık hücreleri
//                      kart etiketi yazısıyla yan yana, aralarında ofsetsiz "·", 0,4 em), her veri hücresi tam genişlikte,
//                      satır başına yaslı paragraf, üstünde sütunun adı (ofsetsiz, gövde 700, 0,75 P, soluk; değerin
//                      üst yarım satır aralığı kadar ona yakın); kartın hücreleri arası 0,5 em, kartlar arası 1 em ve
//                      ortasında tam genişlik 1 px çizgi. Ortasından yaprağa bölünen kartın devamı "<kartın ilk yazılı
//                      hücresi, en çok 40 karakter, fazlası …> (sürüyor)" ile açılır (etiket yazısıyla, ofsetsiz, altında
//                      1 em). Hücrelerde heceleme yok (iki düzende aynı görünen metin).
//   Bağlantı           yalnız güvenli olanı (iç bağlantı, http/https/mailto; CizimKurallari): vurgu rengi, altı çizili,
//                      EtkinAralik::Baglanti.
//   Resim, sayfa işareti ve ızgaranın bir satır grubu bölünmez birer "satır"dır; ızgaranın satır kutusu tam piksele
//   oturur (çizgiler bulanık çizilmez).
// Bloklar arası boşluk CSS kenar boşluğu gibi çöker: max(öncekinin altı, bunun üstü); sayfa başında yok. Başlık sonraki
// bloğun ilk satırıyla aynı sayfada kalır. Satır kutusu sabit yüksekliktedir; taban çizgisi bloğun yazısının
// ascent+descent'i kutuda ortalanarak bulunur (CSS yarım satır aralığı).

namespace kelam {

namespace {

thread_local quint64 dizmeSayisi = 0;   // çağıran iş parçacığının sayacı
std::atomic<quint64> toplamDizmeSayisi{0};   // bütün iş parçacıkları (yeniden dizgi oldu mu sınaması)

constexpr char16_t satirAyirici = 0x2028;
constexpr char16_t soldanSagaIsareti = 0x200E;   // LRM
constexpr char16_t sagdanSolaIsareti = 0x200F;   // RLM
constexpr char16_t yumusakTire = 0x00AD;
constexpr char16_t sozcukBaglayici = 0x2060;   // önündeki tireden sonra satır bölünmez
// Daha uzun "başlık" blokları (Risale'de paragraf uzunluğunda girişler) üst başlık olmaz.
constexpr qsizetype enUzunUstBaslik = 80;

// Bölüm başlığı ve şiir (piksel; sitede de puntodan bağımsız).
constexpr qreal etiketYuk = 18, etiketAlt = 16;            // "N. BÖLÜM"
constexpr qreal baslikCizgiUst = 24, baslikCizgiEn = 64, baslikCizgiKalin = 2, baslikAlt = 44;
constexpr qreal siirCizgiKalin = 2, siirBosluk = 24;
constexpr qreal siirImzaUst = 4;

// Dipnot listesi ve hap (piksel).
constexpr qreal listeUst = 24, listeCizgiKalin = 1, listeCizgiAlt = 16, listeBaslikAlt = 8;
constexpr qreal notAra = 8, notYan = 4, notNumaraAra = 5;
constexpr qreal hapEnAz = 20, hapIc = 4, hapDis = 2;

// Eklenen kitap (em; R11): liste girintisi (derinlik başına), alıntı girintisi, işaretin girintiye uzaklığı, alıntı
// çizgisinin x'i; kart düzeninde kartın hücreleri arası (2 × dikey iç boşluk) ve kartlar arası. Alıntı çizgisi 2 px.
constexpr qreal listeGirintisi = 1.6, alintiGirintisi = 1.2, isaretAra = 0.4, alintiCizgisiX = 0.4;
constexpr qreal hucreArasi = 0.5, kartArasi = 1;
constexpr qreal listeMaddeAraligi = 0.5;   // M4: ardışık liste maddeleri arası, paragraf aralığının oranı (Android)
constexpr qreal seritAra = 0.4;           // sütun şeridinde "·" ayracının iki yanı (em)
constexpr qsizetype surenAdiEnCok = 40;   // "(sürüyor)" etiketindeki kart adının en çok uzunluğu (sonra "…")

// Kart etiketlerinin adı (sütun adı, "(sürüyor)"daki kart adı) en çok 40 karakter: daha uzunsa 40'ıncıdan önceki son
// boşlukta (o boşluk 20'den önceyse 40'ta) kesilir, sonuna "…". Ofsetsiz etiket bölünmez; sayfa boyu bir başlık hücresi
// adıyla kutudan taşardı.
QString etiketAdi(QString ad)
{
    if (ad.size() > surenAdiEnCok) {
        const qsizetype kes = ad.lastIndexOf(u' ', surenAdiEnCok);
        ad = ad.left(kes > surenAdiEnCok / 2 ? kes : surenAdiEnCok).trimmed() + QChar(0x2026);
    }
    return ad;
}
constexpr qreal alintiCizgiKalin = 2;

// Herkul'ün Arapça aralıkları (Android ARABIC_RANGE): U+0600–06FF, 0750–077F, 08A0–08FF,
// FB50–FDFF, FE70–FEFF.
bool arapcaMi(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= 0x0600 && u <= 0x06FF) || (u >= 0x0750 && u <= 0x077F) || (u >= 0x08A0 && u <= 0x08FF)
           || (u >= 0xFB50 && u <= 0xFDFF) || (u >= 0xFE70 && u <= 0xFEFF);
}

// Parçada çizilecek yazı var mı.
bool yaziliMi(const Parca& p)
{
    return p.tur != ParcaTuru::SatirSonu && !ic::kotlinBos(p.metin);
}

// Blok sayfada bir şey çizer mi (tabloda hücrelerin yazısı; resim ve sayfa işareti çizilir). Sayfanın sonundaki not
// listesi bundan sonra başlar: ardından metinli tablo ya da resim gelen not yerinde kalır.
bool gorunurMu(const Blok& b)
{
    if (b.tur == BlokTuru::Resim)
        return b.resim.has_value();
    if (b.tur == BlokTuru::SayfaIsareti)   // denetim satırı da çizilir (taranmış kitapta denetlenemedi değil)
        return !ic::kotlinBos(b.etiket) || b.denetim == SayfaDenetimi::Kontrol
               || b.denetim == SayfaDenetimi::Denetlenemedi;
    return b.parcaBul(yaziliMi);
}

bool arapcaYazili(BlokTuru t)   // blok bütünüyle Mushaf, sağdan sola
{
    return t == BlokTuru::Arapca || t == BlokTuru::Farsca;
}

bool kesmeMi(QChar c)
{
    return c == u'\'' || c == u'\u2019';
}

// Terkip eki: harften (ya da harf ve kesmeden) sonraki tirenin ardından (y)ı/i/u/ü ve sözcüğün sonu ("esmâ-i", "âlâ-yı",
// "kat'-ı"). Ardından kesme ve harf gelirse ek değildir ("l-İ'câz"). Ekin ilk harfi i'de.
bool terkipEki(QStringView metin, qsizetype i)
{
    static const QString unluler = QStringLiteral("ıiuüIİUÜ");
    if (i < 2 || metin[i - 1] != u'-' || !(metin[i - 2].isLetter() || (i > 2 && kesmeMi(metin[i - 2]) && metin[i - 3].isLetter())))
        return false;
    if (i < metin.size() && (metin[i] == u'y' || metin[i] == u'Y'))
        ++i;
    if (i >= metin.size() || !unluler.contains(metin[i]))
        return false;
    if (i + 2 < metin.size() && kesmeMi(metin[i + 1]) && metin[i + 2].isLetter())
        return false;
    return i + 1 == metin.size() || !metin[i + 1].isLetterOrNumber();
}

// Şiir bloğu tek dize mi (içinde satır sonu yok; sondaki sayılmaz).
bool tekDize(const Blok& b)
{
    bool satirSonu = false;
    bool yazi = false;
    for (const Parca& p : b.parcalar) {
        if (p.tur == ParcaTuru::SatirSonu) {
            satirSonu = yazi;
        } else if (!ic::kotlinBos(p.metin)) {
            if (satirSonu)
                return false;
            yazi = true;
        }
    }
    return true;
}

QColor saydam(QColor renk, qreal alfa)
{
    renk.setAlphaF(float(renk.alphaF() * alfa));
    return renk;
}

// Görünen karakterin biçimi; aynı biçimli komşular tek FormatRange olur.
// Isaret: dipnot hapının yer tutucusu; Numara: notun metindeki numarası. Son: hapın ya da (ardında boşluk yoksa) numaranın
// son karakteri; arkasındaki aralık harf aralığıdır.
// Baglanti: güvenli bağlantı (vurgu rengi, altı çizili).
// NotTutucu: not işaretinin (📓, NotYeri) yer tutucusu (bağlayıcı, yön işareti ve saydam rakam; rakam Son'dur).
enum Bayrak : quint8 { Kalin = 1, Egik = 2, Arapca = 4, Isaret = 8, Numara = 16, Son = 32, Baglanti = 64, NotTutucu = 128 };
// Düzende 📓 yeri: not noktalarında (Noktalar) ve/veya bloğun sonunda bölüm notuna (Baslik, P42).
enum NotKipi : quint8 { NotYok = 0, Noktalar = 1, Baslik = 2 };

struct Stil {
    QFont yazi;               // düzenin temel yazısı
    QFont kalin, egik, kalinEgik, arapca;
    QColor renk, egikRenk, arapcaRenk;
    qreal satirYuk = 0;
    qreal arapcaSatirYuk = 0;   // Arapça karakterli satırın en az yüksekliği (0: kural yok)
    std::optional<Qt::Alignment> hiza;   // boşsa bloğun hizası
    Qt::Alignment ikiYana = Qt::AlignJustify;   // bloğun hizası IKI_YANA iken
    Qt::LayoutDirection yon = Qt::LeftToRight;
    qreal solBosluk = 0, sagBosluk = 0;
    qreal ust = 0, alt = 0;
    bool heceli = false;
    bool siirCizgisi = false;
};

struct Duzen {
    std::shared_ptr<QTextLayout> duzen;
    std::shared_ptr<DuzenBilgisi> bilgi;
    qreal yukseklik() const { return bilgi->satirlar.isEmpty() ? 0 : bilgi->satirlar.last().bottom(); }
};

// Risale'de notun numarası: metinde karşılığı yok, ilk satırın başında durur.
struct NotNumarasi {
    std::shared_ptr<const QTextLayout> duzen;
    QPointF konum;   // notun düzeninin koordinatlarında
};

// Öğenin türü. Metin dışındakiler (eklenen kitap) bölünmez "satırlar"dır: bilgi->satirlar yükseklikleri taşır (Resim ve
// Isaret tek satır, Izgara her satır grubu için bir satır), düzenleri yoktur.
enum class OgeTuru { Metin, Resim, Isaret, Izgara, Serit };

// Izgara tablonun dizilmiş hücreleri (hücre sırasıyla; metinsiz hücrede düzen yok).
struct IzgaraVerisi {
    tablo::Izgara izgara;
    QList<std::optional<Duzen>> duzenler;
    QList<QList<EtkinAralik>> etkinler;
    // Tablonun ilk satır grubu bütünüyle başlıksa grubun sonu: yeni yaprakta süren ızgara onun ofsetsiz kopyasıyla açılır
    // (sayfalı kipte, başlık + en yüksek grup kutuya sığıyorsa); yoksa 0.
    int baslikSonu = 0;
};

// Kart düzeninde başlık satırı "sütun şeridi" (R19): başlık hücreleri kart etiketi yazısıyla yan yana akar, aralarında
// ofsetsiz "·". Her hücre kendi düzeni ve ofsetleriyle bir parçadır; şeridin her satırı bölünmez birimdir (Oge satırı).
struct SeritVerisi {
    struct Hucre {
        Duzen duzen;
        QList<EtkinAralik> etkinler;
        int satir = 0;
        QPointF konum;   // y şerit satırının üstüne göre
    };
    QList<Hucre> hucreler;   // okuma sırasıyla
    QList<std::pair<int, SusYazisi>> ayraclar;   // (satır, "·"; konumun y'si satırın üstüne göre)
};

struct Oge : Duzen {
    OgeTuru tur = OgeTuru::Metin;
    qreal x = 0;   // düzenin sayfadaki x'i (liste ve alıntı girintisi)
    std::shared_ptr<const QTextLayout> isaret;   // liste işareti
    QPointF isaretYeri;                          // x sayfada, y düzenin koordinatlarında
    std::optional<qreal> alintiX;                // alıntı çizgisinin x'i
    bool kartBasi = false;                       // kart düzeninde yeni kartın ilk hücresi: üstünde kartlar arası çizgi
    bool kartIlk = false;                        // kartın ilk hücresi (önceki kart olmasa da)
    std::optional<Duzen> kartEtiketi;            // kart hücresinin sütun adı (ofsetsiz, ilk satırın üstünde)
    qreal kartEtiketiKay = 0;                    // etiketten sonra değer bu kadar yukarı (satırın üst yarım aralığı)
    std::optional<Duzen> kartSuren;              // kart yaprak başında ortasından sürerse: "<ilk hücre> (sürüyor)"
    std::shared_ptr<const SeritVerisi> serit;    // Serit
    std::optional<ResimYeri> resim;              // Resim: kutunun y'si öğenin üstüne göre
    std::optional<SusYazisi> sus;                // Isaret: konumun y'si öğenin üstüne göre
    std::optional<SusYazisi> denetimYazisi;      // Isaret: PDF denetim satırı (y öğenin üstüne göre)
    std::optional<AsilIsareti> asil;             // Isaret: denetim satırının dokunma kutusu (y öğenin üstüne göre)
    std::shared_ptr<const IzgaraVerisi> izgara;  // Izgara
    qreal ust = 0, alt = 0;
    std::optional<qreal> oncekiyleAra;   // önceki blokla arası kesin bu (şiirin dizeleri, altındaki imza, ardışık notlar)
    qreal araCarpani = 1;                // oncekiyleAra yoksa olağan aranın çarpanı (ardışık liste maddeleri: 0.5)
    bool listeBasi = false;      // sayfa altı listesinin ilk notu: üstüne çizgi ve "Dipnotlar" konur
    bool bolumunNotlari = false;   // listeBasi'nin başlığı "Bölümün dipnotları" (notlardan biri başka sayfada da gösterildi)
    bool ofsetsiz = false;       // Pırlanta notunun işaretin sayfasındaki kopyası: EkMetin olarak dizilir (Karar O10)
    std::optional<NotNumarasi> numara;
    bool siirCizgisi = false;
    bool bolumBasligi = false;   // altına başlık çizgisi konur
    std::optional<int> baslik;   // başlık derinliği
    QString baslikMetni;
    QList<EtkinAralik> etkinler;
};

// Bölümün ilk ekran sayfasının başı: etiket (eklenen kitapta yok) ve metinde karşılığı yoksa başlık.
struct BolumUstu {
    std::optional<Duzen> etiket;
    std::optional<Duzen> baslik;
};

// Sayfa altı listesinin başlığı. suren: listenin taştığı yaprağın üstündeki (çift sayfa; Karar O13).
struct ListeBasligi {
    Duzen ilk, suren;
};

class Kurucu {
public:
    Kurucu(const DizgiAyarlari& a, Bicim bicim, bool arapcaAgirlikli, QList<int> notlar = {})
        : m_a(a), m_bicim(bicim), m_risaleGibi(bicim == Bicim::Risale || bicim == Bicim::Kitaplarim),
          m_yeni(m_risaleGibi || bicim == Bicim::Pirlanta), m_kirmizi(m_yeni && !arapcaAgirlikli)
    {
        m_notlar = std::move(notlar);
        m_baslikNotu = m_notlar.removeAll(Dizgici::BASLIK_NOTU) > 0;
        std::sort(m_notlar.begin(), m_notlar.end());
        const bool pirlanta = bicim == Bicim::Pirlanta;
        const SayfaRenkleri& r = a.renk;
        const qreal P = a.punto;
        const qreal L = P * a.satir;
        const qreal D = std::max(14, qRound(0.74 * P));
        const qreal dSatir = qRound(D * 20 / 14);
        const qreal ara = pirlanta ? 24 : m_risaleGibi ? 12 : a.ciftSayfa ? 0.7 * P : P;
        const int normal = a.yazi == GovdeYazisi::HerkulSouven ? 300 : 400;
        const Qt::Alignment sol = Qt::AlignLeft | Qt::AlignAbsolute, sag = Qt::AlignRight | Qt::AlignAbsolute;

        m_paragraf = govdeStili(P, normal, L, r.yazi);
        m_paragraf.alt = ara;
        m_paragraf.heceli = true;

        m_siir = govdeStili(P, normal, L, r.yazi, true);
        m_siir.hiza = sol;
        m_siir.solBosluk = siirCizgiKalin + siirBosluk;
        m_siir.siirCizgisi = true;
        m_siir.alt = ara;
        m_siir.heceli = true;

        m_imza = govdeStili(D, normal, dSatir, r.yazi, true, 0.7);
        m_imza.hiza = sag;
        m_imza.alt = ara;
        m_siirImzasi = govdeStili(D, normal, dSatir, r.yazi, false, 0.7);
        m_siirImzasi.hiza = sol;
        m_siirImzasi.solBosluk = m_siir.solBosluk;
        m_siirImzasi.siirCizgisi = true;
        m_siirImzasi.alt = ara;

        m_kaynakca = govdeStili(D, normal, dSatir, r.yazi, false, 0.8);
        m_kaynakca.alt = ara;
        m_kaynakca.heceli = true;

        // Eklenen kitap: altyazı, tablo hücreleri.
        m_ara = ara;
        m_normal = normal;
        // Altyazı normal boy metindir: okunur soluk (Ruling B34; süs soluğu `soluk` 4.5:1'in altında).
        const QColor altyaziRengi = r.altyazi.isValid() ? r.altyazi : r.soluk;
        m_altyazi = govdeStili(0.85 * P, normal, 0.85 * P * a.satir, altyaziRengi);
        m_altyazi.hiza = Qt::AlignHCenter;
        m_altyazi.egikRenk = altyaziRengi;   // altyazıdaki eğik (eser adı) vurgu değildir: kırmızı olmaz
        m_altyazi.alt = ara;
        m_hucre = govdeStili(P, normal, L, r.yazi);
        m_baslikHucresi = govdeStili(P, 700, L, r.yazi);
        m_kartEtiketi = govdeStili(0.75 * P, 700, std::round(1.4 * 0.75 * P), r.soluk);
        m_kartEtiketi.hiza = Qt::AlignLeft;   // yönle (Arapça başlık sağda)

        if (m_yeni) {
            m_arapca = arapcaStili((pirlanta ? 1.5 : 1.3) * P, 1.8, m_kirmizi ? r.vurgulu : r.yazi);
            m_arapca.ikiYana = Qt::AlignHCenter;
            if (pirlanta)
                m_arapca.hiza = sag;
        } else {
            m_arapca = arapcaStili(1.45 * P, 1.8, r.yazi);
        }
        m_arapca.alt = ara;
        m_farsca = arapcaStili(1.3 * P, 1.9, r.yazi);
        m_farsca.hiza = sag;
        m_farsca.alt = ara;

        m_dipnot = govdeStili(D, normal, dSatir, r.yazi, false, 0.8);
        m_dipnot.solBosluk = m_dipnot.sagBosluk = notYan;
        m_dipnot.alt = ara;
        m_dipnot.heceli = true;
        m_dipnotBasligi = govdeStili(D, 700, dSatir, r.yazi, false, 0.6);
        m_dipnotBasligi.hiza = sol;
        m_hapYazisi = YaziTipleri::arayuz(qRound(std::max(12.0, 0.63 * P)), 700);
        m_hapYazisi.setKerning(false);   // yer tutucuda son rakam ayrı biçimlidir: genişlik aynı kalsın

        for (int i = 0; i < 3; ++i) {
            static constexpr qreal risaleOrani[] = {1.2, 1.1, 1.0};
            static constexpr qreal eskiOran[] = {1.4, 1.15, 1.0};
            const qreal boy = qRound(pirlanta ? std::max(18.0, 0.95 * P) : (m_yeni ? risaleOrani : eskiOran)[i] * P);
            Stil& s = m_baslik[i];
            s = govdeStili(boy, 700, m_yeni ? std::max(28.0, 1.25 * boy) : 1.3 * boy, r.yazi);
            s.ikiYana = Qt::AlignHCenter;
            if (pirlanta)
                s.hiza = sol;
            s.ust = pirlanta ? 24 : m_yeni ? 12 : 0;
            s.alt = pirlanta ? 16 : m_yeni ? 12 : 0.9 * P;
        }

        const qreal boy = a.kutu.width() < 480 ? 30 : 40;
        m_bolumBasligi = govdeStili(boy, 500, 1.1 * boy, r.murekkep);
        m_bolumBasligi.hiza = sol;
        m_bolumBasligi.kalin = m_bolumBasligi.yazi;
        m_bolumBasligi.kalinEgik = m_bolumBasligi.egik;
        for (QFont* f : {&m_bolumBasligi.yazi, &m_bolumBasligi.kalin, &m_bolumBasligi.egik, &m_bolumBasligi.kalinEgik})
            f->setLetterSpacing(QFont::AbsoluteSpacing, -0.02 * boy);
        m_bolumBasligi.alt = baslikAlt;
    }

    // onceki: sayfada bu bloktan hemen önce dizilen blok (yoksa null). bolumBasligi: blok bölümün başlığı. numara: notun
    // metinde olmayan numarası (Risale). notKipi: 📓'lere yer açılacak mı (NotKipi; Pırlanta'nın ofsetsiz kopyasında yok,
    // bölüm notunun işaretini alan blokta Baslik da).
    // Tablo bloğu öğe vermez: tabloOgeleri.
    std::optional<Oge> oge(const Blok& blok, const Blok* onceki, bool bolumBasligi, const QString& numara = {},
                           quint8 notKipi = Noktalar) const
    {
        if (blok.tur == BlokTuru::Resim)
            return resimOgesi(blok);
        if (blok.tur == BlokTuru::SayfaIsareti)
            return isaretOgesi(blok);
        if (blok.tur == BlokTuru::Tablo)
            return std::nullopt;
        const bool siirAlti = onceki && onceki->tur == BlokTuru::Siir;
        const Stil& s = blok.altyazi && !bolumBasligi ? m_altyazi : stil(blok, siirAlti, bolumBasligi);
        // Eklenen kitabın girintisi (liste, alıntı): düzen girinti kadar dardır, sağdan sola blokta girinti sağdadır.
        const qreal P = m_a.punto;
        const bool liste = blok.liste && !blok.altyazi;
        const bool sagdan = arapcaYazili(blok.tur);
        const qreal girinti = (blok.alinti ? alintiGirintisi * P : 0)
                              + (liste ? listeGirintisi * P * std::clamp(blok.liste->derinlik, 1, 4) : 0);
        Oge o;
        if (!numara.isEmpty())
            o.numara = notNumarasi(numara, s);
        auto d = duzenKur(blok, s, o.etkinler, o.numara ? &*o.numara : nullptr, m_a.kutu.width() - girinti, notKipi);
        if (!d)
            return std::nullopt;
        static_cast<Duzen&>(o) = std::move(*d);
        o.x = sagdan ? 0 : girinti;
        if (liste) {
            if (const QString isaret = cizim::listeIsareti(*blok.liste); !isaret.isEmpty()) {
                o.isaret = tekSatir(isaret, m_paragraf.yazi, m_a.renk.yazi);
                const QTextLine ilk = o.duzen->lineAt(0), il = o.isaret->lineAt(0);
                const qreal x = sagdan ? m_a.kutu.width() - girinti + isaretAra * P : girinti - isaretAra * P - il.naturalTextWidth();
                o.isaretYeri = QPointF(x, ilk.y() + ilk.ascent() - il.ascent());
            }
        }
        if (blok.alinti)
            o.alintiX = std::round(sagdan ? m_a.kutu.width() - alintiCizgisiX * P : alintiCizgisiX * P);   // 2 px tam pikselde
        o.ust = s.ust;
        o.alt = s.alt;
        o.siirCizgisi = s.siirCizgisi;
        o.bolumBasligi = bolumBasligi;
        if (siirAlti && blok.tur == BlokTuru::Siir && (tekDize(blok) || tekDize(*onceki)))
            o.oncekiyleAra = 0;
        else if (siirAlti && blok.tur == BlokTuru::Imza)
            o.oncekiyleAra = siirImzaUst;
        else if (onceki && onceki->tur == BlokTuru::Dipnot && blok.tur == BlokTuru::Dipnot)
            o.oncekiyleAra = notAra;
        else if (liste && onceki && listeMaddesi(*onceki))
            // M4 (A2 I2; Android LISTE_MADDE_ARALIGI): ardışık liste maddeleri arası paragraf aralığının yarısı. Araya
            // giren başlık, resim, tablo ya da paragraf `onceki`yi değiştirir: listenin başı ve sonu tam aralıktır.
            o.araCarpani = listeMaddeAraligi;
        if (blok.tur == BlokTuru::Baslik) {
            o.baslik = blok.derinlik;
            QString b;
            for (const Parca& p : blok.parcalar)
                b += p.metin;
            o.baslikMetni = b.simplified();
        }
        return o;
    }

    // Metin olarak dizilen liste maddesi (altyazı, resim, tablo ve sayfa işareti değil; Android `listeMaddesi`).
    static bool listeMaddesi(const Blok& b)
    {
        return b.liste && !b.altyazi && b.tur != BlokTuru::Resim && b.tur != BlokTuru::Tablo
               && b.tur != BlokTuru::SayfaIsareti;
    }

    // Blok bölümün başlığı mı: Pırlanta'da derinlik 0; Risale'de ve eklenen kitapta bölüm adını taşıyan başlık
    // (katlanmış; dipnot işareti sayılmaz). Yalnız bölümün ilk bloğu için sorulur.
    bool bolumunBasligi(const Blok& b, const QString& ad) const
    {
        if (b.tur != BlokTuru::Baslik)
            return false;
        if (m_bicim == Bicim::Pirlanta)
            return b.derinlik == 0;
        QString metin;
        for (const Parca& p : b.parcalar)
            if (p.tur != ParcaTuru::DipnotIsareti)
                metin += p.tur == ParcaTuru::SatirSonu ? QStringLiteral(" ") : p.metin;
        return m_risaleGibi && katliAnahtar(metin) == katliAnahtar(ad);
    }

    // Bölümün başlığı yazılır mı (metinde ya da ofsetsiz, bolumUstu): bölüm notunun işareti orada (P42).
    bool baslikYazilir(const Bolum& bolum) const { return m_yeni && !bolum.baslik.trimmed().isEmpty(); }
    bool baslikNotu() const { return m_baslikNotu; }

    // Bölümün ilk ekran sayfasının başı; tümü Arapça kitapta (ve adsız bölümde) yok.
    std::optional<BolumUstu> bolumUstu(const Bolum& bolum, bool baslikMetinde) const
    {
        if (!m_yeni || bolum.baslik.trimmed().isEmpty())
            return std::nullopt;
        Stil e;
        e.yazi = YaziTipleri::arayuz(11, 700);
        e.yazi.setLetterSpacing(QFont::AbsoluteSpacing, 0.16 * 11);
        e.renk = m_a.renk.vurgu;
        e.hiza = Qt::AlignLeft | Qt::AlignAbsolute;
        e.satirYuk = etiketYuk;
        BolumUstu u;
        if (m_bicim != Bicim::Kitaplarim)
            u.etiket = ekDuzen(QStringLiteral("%1. BÖLÜM").arg(bolum.sira + 1), e);
        if (!baslikMetinde)
            u.baslik = ekDuzen(bolum.baslik, m_bolumBasligi, m_baslikNotu ? Baslik : NotYok);
        return u;
    }

    // Sayfa altı listesinin başlıkları.
    ListeBasligi listeBasligi(const QString& ad) const
    {
        return {*ekDuzen(ad, m_dipnotBasligi), *ekDuzen(ad + QStringLiteral(" (sürüyor)"), m_dipnotBasligi)};
    }

    // Pırlanta notunun işaretin sayfasındaki ofsetsiz kopyası (Karar O10): Dipnot biçiminde, içindeki işaretler hap olmaz.
    // numara: notun ilk bloğunda işaretin sayısı. Sınıfsız <p> notunda (Paragraf; Word'ün Notice'i, Calibre) numara düz
    // yazıdır: baştaki aynı sayı (ayraçlıysa ayraçsız) numara biçimini alır; metinde numara hiç yoksa Risale'deki gibi
    // ayrıca konur. onceki: kopyalardan bir önceki blok.
    std::optional<Oge> notKopyasi(Blok blok, const Blok* onceki, const QString& numara) const
    {
        bool numarali = false;
        bool bas = true;
        for (qsizetype i = 0; i < blok.parcalar.size(); ++i) {
            Parca& p = blok.parcalar[i];
            if (p.tur == ParcaTuru::DipnotIsareti && !p.numara)
                p.tur = ParcaTuru::Metin;
            if (blok.tur != BlokTuru::Dipnot && bas && !numara.isEmpty() && p.tur != ParcaTuru::SatirSonu && !ic::kotlinBos(p.metin)) {
                bas = false;
                const QString kirpik = ic::kotlinKirp(p.metin);
                if (kirpik == numara) {
                    p.numara = true;
                } else if (kirpik.startsWith(u'[') && hapMetni(kirpik) == numara) {
                    // Word ve Calibre notunun numarası ayraçlı ("[5]", "[1.]"): haptaki gibi yalnız sayı çizilir.
                    p.numara = true;
                    p.metin = numara;
                } else if (kirpik.startsWith(numara) && !kirpik.at(numara.size()).isDigit()) {
                    // "1 Bkz." tek parça: baştaki sayı ayrı numara parçası olur (kopya ofsetsizdir; ofset yine sürer).
                    const qsizetype once = p.metin.indexOf(numara);
                    Parca n = p;
                    n.metin = p.metin.left(once + numara.size());
                    n.numara = true;
                    p.bas += int(n.metin.size());
                    p.metin = p.metin.mid(n.metin.size());
                    blok.parcalar.insert(i, n);
                    ++i;
                }
            }
        }
        for (const Parca& p : std::as_const(blok.parcalar))
            numarali = numarali || p.numara;
        blok.tur = BlokTuru::Dipnot;
        // Kopya notun 📓'ü yoktur, yer de tutmaz (P41d): işaret notun kendi (ofsetli) yerinde, tek.
        auto o = oge(blok, onceki, false, numarali ? QString() : numara, NotYok);
        if (o) {
            o->ofsetsiz = true;
            o->etkinler.clear();
        }
        return o;
    }

    // Tablonun öğeleri: tek ızgara öğesi ya da kart düzeninin hücre paragrafları (TabloDizgisi.h). Metinsiz tablo öğe vermez.
    QList<Oge> tabloOgeleri(const Blok& blok) const
    {
        if (!blok.tablo || !gorunurMu(blok))
            return {};
        const Tablo& t = *blok.tablo;
        const qreal P = m_a.punto;
        const tablo::Olculer olcu{0.4 * P, 0.25 * P, 3 * P, 12 * P};
        if (tablo::hucreSayisi(t) <= tablo::IZGARA_HUCRE_AZAMI) {
            auto v = std::make_shared<IzgaraVerisi>();
            QList<std::optional<Hazirlik>> hazir;
            QList<tablo::HucreOlcusu> olculer;
            for (const TabloSatiri& satir : t.satirlar) {
                for (const TabloHucresi& h : satir.hucreler) {
                    v->etkinler.append(QList<EtkinAralik>());
                    hazir << hazirla(hucreBlogu(h), hucreStili(h), v->etkinler.last());
                    olculer << (hazir.last() ? olc(*hazir.last()) : tablo::HucreOlcusu{});
                }
            }
            std::optional<tablo::Izgara> izgara;
            if (const auto sutunlar = tablo::sutunSinirlari(t, olculer, m_a.kutu.width(), olcu)) {
                QList<qreal> yukseklikler;
                qsizetype i = 0;
                for (const TabloSatiri& satir : t.satirlar) {
                    for (const TabloHucresi& h : satir.hucreler) {
                        std::optional<Hazirlik>& z = hazir[i++];
                        if (z)
                            satirla(*z, hucreStili(h), tablo::yaziGenisligi(*sutunlar, h, olcu));
                        yukseklikler << (z ? z->duzen.yukseklik() : 0);
                        v->duzenler << (z ? std::optional<Duzen>(std::move(z->duzen)) : std::nullopt);
                    }
                }
                izgara = tablo::izgaraKur(t, *sutunlar, yukseklikler, olcu);
            }
            if (izgara) {
                v->izgara = std::move(*izgara);
                // Sayfalı kipte kutudan yüksek satır grubu: kart düzeni (R6).
                const tablo::Izgara& g = v->izgara;
                bool sigar = true;
                auto bilgi = std::make_shared<DuzenBilgisi>();
                for (qsizetype k = 0; k < g.grupSonlari.size(); ++k) {
                    const qreal ust = g.satirlar[k == 0 ? 0 : g.grupSonlari[k - 1]], alt = g.satirlar[g.grupSonlari[k]];
                    sigar = sigar && (m_a.kaydirmali || alt - ust <= m_a.kutu.height());
                    bilgi->satirlar << QRectF(0, ust, m_a.kutu.width(), alt - ust);
                }
                if (sigar && !bilgi->satirlar.isEmpty()) {
                    // Başlık grubu: ilk grubun bütün hücreleri başlık; yaprakta başlık + en yüksek grup sığmalı (kart kararı
                    // bundan etkilenmez).
                    if (!m_a.kaydirmali && g.grupSonlari.size() > 1) {
                        const int son = g.grupSonlari.first();
                        bool baslik = true;
                        for (const tablo::IzgaraHucresi& c : g.hucreler)
                            if (c.satir < son)
                                baslik = baslik && c.baslik;
                        qreal enYuksek = 0;
                        for (qsizetype k = 1; k < bilgi->satirlar.size(); ++k)
                            enYuksek = std::max(enYuksek, bilgi->satirlar[k].height());
                        if (baslik && g.satirlar[son] + enYuksek <= m_a.kutu.height())
                            v->baslikSonu = son;
                    }
                    Oge o;
                    o.tur = OgeTuru::Izgara;
                    o.bilgi = std::move(bilgi);
                    o.izgara = std::move(v);
                    o.ust = o.alt = m_ara;
                    return {o};
                }
            }
        }
        // Kart düzeni: her satır bir kart, hücreler sırasıyla tam genişlikte; metinsiz hücre ve satır atlanır. Tablonun ilk
        // satırı başlıksa (bütün hücreleri) öteki kartların hücrelerinin üstünde sütunun adı ofsetsiz küçük yazıdır: sütun
        // adı olmadan kartta "12°" ne olduğu bilinmez (ad en çok 40 karakter: etiketAdi). Başlık satırı sütun şerididir; şerit
        // kurulamazsa (N2) ilk kart olarak kalır (metni bölümün metnidir).
        QList<QString> sutunAdlari(std::max(0, t.sutunSayisi));
        const bool baslikSatiri = !t.satirlar.isEmpty() && !t.satirlar.first().hucreler.isEmpty()
                                  && std::all_of(t.satirlar.first().hucreler.cbegin(), t.satirlar.first().hucreler.cend(),
                                                 [](const TabloHucresi& h) { return h.baslik; });
        if (baslikSatiri) {
            for (const TabloHucresi& h : t.satirlar.first().hucreler) {
                QString ad;
                for (const Parca& p : h.parcalar)
                    if (p.tur != ParcaTuru::DipnotIsareti)
                        ad += p.tur == ParcaTuru::SatirSonu ? QStringLiteral(" ") : p.metin;
                for (int c = h.sutun; c < h.sutun + h.sutunAyir && c < sutunAdlari.size(); ++c)
                    if (c >= 0)
                        sutunAdlari[c] = etiketAdi(ad.simplified());
            }
        }
        QList<Oge> sonuc;
        // Şerit kurulamazsa (sayfalı kipte satırı kutudan yüksek: N2) başlık satırı ilk kart olur, satır satır bölünür.
        bool seritli = false;
        if (baslikSatiri)
            if (std::optional<Oge> serit = seritOgesi(t.satirlar.first())) {
                sonuc << std::move(*serit);
                seritli = true;
            }
        QHash<int, Duzen> etiketler;   // sütun → adının düzeni (sütundaki bütün kartlarda aynı düzen)
        const QFontMetricsF degerOlcusu(m_hucre.yazi);
        const qreal etiketKay = std::max<qreal>(0, (m_hucre.satirYuk - degerOlcusu.ascent() - degerOlcusu.descent()) / 2);
        for (qsizetype r = seritli ? 1 : 0; r < t.satirlar.size(); ++r) {
            const TabloSatiri& satir = t.satirlar[r];
            // Kart yaprak başında ortasından sürerse yaprak "<kartın ilk yazılı hücresi> (sürüyor)" ile açılır.
            std::optional<Duzen> suren;
            for (const TabloHucresi& h : satir.hucreler) {
                QString ad;
                for (const Parca& p : h.parcalar)
                    if (p.tur != ParcaTuru::DipnotIsareti)
                        ad += p.tur == ParcaTuru::SatirSonu ? QStringLiteral(" ") : p.metin;
                ad = ad.simplified();
                if (ad.isEmpty())
                    continue;
                suren = ekDuzen(etiketAdi(ad) + QStringLiteral(" (sürüyor)"), m_kartEtiketi);
                break;
            }
            bool kartBasi = true;
            for (const TabloHucresi& h : satir.hucreler) {
                Oge o;
                // Kartta hücreler alt alta bir sütundur: hepsi satır başına yaslı (iki yana; sağdan sola yazıda sağa),
                // hücrenin kendi hizası (sağa yaslı sayı, ortalı başlık) tam genişlikte dağınık görünürdü.
                Blok hb = hucreBlogu(h);
                hb.hiza = Hiza::IkiYana;
                auto d = duzenKur(hb, hucreStili(h), o.etkinler);
                if (!d)
                    continue;
                static_cast<Duzen&>(o) = std::move(*d);
                o.ust = o.alt = m_ara;
                if (baslikSatiri && r > 0 && h.sutun >= 0 && h.sutun < sutunAdlari.size() && !sutunAdlari[h.sutun].isEmpty()) {
                    if (!etiketler.contains(h.sutun))
                        etiketler.insert(h.sutun, *ekDuzen(sutunAdlari[h.sutun], m_kartEtiketi));
                    o.kartEtiketi = etiketler.value(h.sutun);
                    o.kartEtiketiKay = etiketKay;
                }
                if (!sonuc.isEmpty())
                    o.oncekiyleAra = (kartBasi ? kartArasi : hucreArasi) * P;
                o.kartBasi = kartBasi && !sonuc.isEmpty();
                o.kartIlk = kartBasi;
                o.kartSuren = suren;
                kartBasi = false;
                sonuc << std::move(o);
            }
        }
        return sonuc;
    }

private:
    // Kartın başlık satırı: sütun şeridi (SeritVerisi). Hücre metinsizse atlanır; hiç hücre yoksa öğe yok. Hücreler kart
    // etiketi yazısıyla, soldan sağa (başlıkların çoğu Arapça harfle başlıyorsa sağdan sola) akar; satıra sığmayan alt
    // satıra geçer, kutudan geniş hücre kendi içinde bölünür.
    std::optional<Oge> seritOgesi(const TabloSatiri& satir) const
    {
        const Stil& s = m_kartEtiketi;
        const qreal W = m_a.kutu.width(), ara = seritAra * m_a.punto;
        auto v = std::make_shared<SeritVerisi>();
        const std::shared_ptr<const QTextLayout> nokta = tekSatir(QStringLiteral("·"), s.yazi, m_a.renk.soluk);
        const qreal noktaEni = nokta->lineAt(0).naturalTextWidth();
        QList<qreal> yukseklikler;
        QList<qreal> enler;
        qreal x = 0;
        int sagdan = 0;
        for (const TabloHucresi& h : satir.hucreler) {
            Blok hb = hucreBlogu(h);
            hb.hiza = Hiza::Sol;
            SeritVerisi::Hucre c;
            std::optional<Hazirlik> z = hazirla(hb, s, c.etkinler);
            if (!z)
                continue;
            satirla(*z, s, W);
            qreal en = 0;
            for (int k = 0; k < z->duzen.duzen->lineCount(); ++k)
                en = std::max(en, z->duzen.duzen->lineAt(k).naturalTextWidth());
            if (z->duzen.duzen->lineCount() == 1) {   // satır kutusu yazı kadar (isabet ve sınır hücrede kalsın)
                en = std::min(W, std::ceil(en) + 1);
                satirla(*z, s, en);
            } else {
                en = W;
            }
            const QString metin = z->duzen.duzen->text();
            for (const QChar ch : metin) {
                if (ch.isLetter()) {
                    sagdan += arapcaMi(ch) ? 1 : -1;
                    break;
                }
            }
            if (yukseklikler.isEmpty())
                yukseklikler << 0;
            const qreal gerek = (x > 0 ? 2 * ara + noktaEni : 0) + en;
            if (x > 0 && x + gerek > W) {
                yukseklikler << 0;
                x = 0;
            }
            const int sira = int(yukseklikler.size()) - 1;
            const qreal y = z->duzen.duzen->lineAt(0).y();
            if (x > 0) {
                v->ayraclar << std::pair{sira, SusYazisi{QPointF(x + ara, y), nokta, true}};
                x += 2 * ara + noktaEni;
            }
            c.duzen = std::move(z->duzen);
            c.satir = sira;
            c.konum = QPointF(x, 0);
            enler << en;
            x += en;
            yukseklikler.last() = std::max(yukseklikler.last(), c.duzen.yukseklik());
            v->hucreler << std::move(c);
        }
        if (v->hucreler.isEmpty())
            return std::nullopt;
        // Şerit satırı bölünmez: sayfalı kipte kutudan yüksek satır (sayfa boyu başlık hücresi) taşardı (N2).
        if (!m_a.kaydirmali && m_a.kutu.height() > 0
            && std::any_of(yukseklikler.cbegin(), yukseklikler.cend(), [&](qreal h) { return h > m_a.kutu.height(); }))
            return std::nullopt;
        if (sagdan > 0) {   // sağdan sola şerit: x aynalanır
            for (qsizetype i = 0; i < v->hucreler.size(); ++i)
                v->hucreler[i].konum.setX(W - v->hucreler[i].konum.x() - enler[i]);
            for (auto& [sira, y] : v->ayraclar)
                y.konum.setX(W - y.konum.x() - noktaEni);
        }
        Oge o;
        o.tur = OgeTuru::Serit;
        o.bilgi = std::make_shared<DuzenBilgisi>();
        qreal y = 0;
        for (const qreal h : yukseklikler) {
            o.bilgi->satirlar << QRectF(0, y, W, h);
            y += h;
        }
        o.serit = std::move(v);
        o.ust = o.alt = m_ara;
        return o;
    }

    static Blok hucreBlogu(const TabloHucresi& h)
    {
        Blok b;
        b.hiza = h.hiza;
        b.parcalar = h.parcalar;
        return b;
    }

    const Stil& hucreStili(const TabloHucresi& h) const { return h.baslik ? m_baslikHucresi : m_hucre; }

    // Resim: çizim boyutunda, ortalı kutu; varlıksız (ya da ölçüsü bozuk) resim yer tutucudur.
    std::optional<Oge> resimOgesi(const Blok& b) const
    {
        if (!b.resim)
            return std::nullopt;
        const ResimVerisi& r = *b.resim;
        const qreal W = m_a.kutu.width();
        qreal sinir = m_a.resimSiniri > 0 ? m_a.resimSiniri : 0;
        if (!m_a.kaydirmali && m_a.kutu.height() > 0)
            sinir = sinir > 0 ? std::min(sinir, m_a.kutu.height()) : m_a.kutu.height();
        // R13: varlık çözülemiyorsa (geçersiz ad, dosya yok ya da bağ) yer tutucu.
        const QString yol = !r.varlik.isEmpty() && m_a.varlikYolu ? m_a.varlikYolu(r.varlik) : QString();
        const bool varlikli = !r.varlik.isEmpty() && (!m_a.varlikYolu || !yol.isEmpty());
        QSizeF boyut = varlikli ? cizim::resimBoyutu(QSizeF(r.genislik, r.yukseklik), W, sinir) : QSizeF();
        if (boyut.isEmpty())
            boyut = QSizeF(W, 3 * m_paragraf.satirYuk);
        ResimYeri y;
        y.kutu = QRectF(std::round((W - boyut.width()) / 2), 0, boyut.width(), boyut.height());
        y.varlik = varlikli ? r.varlik : QString();
        y.yol = yol;
        y.alt = r.alt;
        y.blok = b.kimlik;
        y.yerTutucuYazisi = yerTutucuYazisi(r.alt, y.kutu.size(), y.yerTutucuKonumu);
        Oge o;
        o.tur = OgeTuru::Resim;
        o.resim = y;
        o.bilgi = std::make_shared<DuzenBilgisi>();
        o.bilgi->satirlar << QRectF(0, 0, W, boyut.height());
        o.ust = o.alt = m_ara;
        return o;
    }

    // Yer tutucunun ortalı yazısı: "Resim gösterilemiyor" ve (varsa) alt, altyazı yazısıyla, soluk. Kutuya sığmayan alt
    // "…" ile kısalır; ilk satır bile sığmıyorsa yok. konum kutunun sol üstüne göre.
    std::shared_ptr<const QTextLayout> yerTutucuYazisi(const QString& alt, QSizeF kutu, QPointF& konum) const
    {
        const Stil& s = m_altyazi;
        const qreal yatay = 0.4 * m_a.punto, dikey = 0.25 * m_a.punto;
        const qreal genislik = kutu.width() - 2 * yatay;
        const int enCok = int((kutu.height() - 2 * dikey) / s.satirYuk);
        if (enCok < 1 || genislik < 3 * m_a.punto)
            return {};
        const QFontMetricsF olcu(s.yazi);
        const auto kur = [&](const QString& metin) {
            auto d = std::make_shared<QTextLayout>(metin, s.yazi);
            QTextOption o;
            o.setAlignment(Qt::AlignHCenter);
            o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            o.setUseDesignMetrics(true);
            d->setTextOption(o);
            QTextCharFormat f;
            f.setForeground(m_a.renk.soluk);
            d->setFormats({QTextLayout::FormatRange{0, int(metin.size()), f}});
            d->setCacheEnabled(true);
            qreal y = 0;
            d->beginLayout();
            for (QTextLine satir = d->createLine(); satir.isValid(); satir = d->createLine()) {
                satir.setLineWidth(genislik);
                satir.setPosition(QPointF(0, y + (s.satirYuk - olcu.ascent() - olcu.descent()) / 2 + olcu.ascent() - satir.ascent()));
                y += s.satirYuk;
            }
            d->endLayout();
            return d;
        };
        QString a = alt.simplified();
        const auto metin = [&](bool kisa) {
            return a.isEmpty() ? KitapMetinleri::RESIM_GOSTERILEMIYOR
                               : KitapMetinleri::RESIM_GOSTERILEMIYOR + QChar(satirAyirici) + a + (kisa ? QStringLiteral("…") : QString());
        };
        auto d = kur(metin(false));
        while (d->lineCount() > enCok && !a.isEmpty()) {
            a.chop(std::max<qsizetype>(1, a.size() / 8));
            a = a.trimmed();
            d = kur(metin(!a.isEmpty()));
        }
        if (d->lineCount() > enCok)
            return {};
        konum = QPointF(yatay, std::round((kutu.height() - d->lineCount() * s.satirYuk) / 2));
        return d;
    }

    // Sayfa işareti: "— 85 —", 0,8 em, soluk, ortalı; üstte ve altta 0,5 em. Paket v3 PDF'te altında denetim satırı
    // (Görev 14, S12): `kontrol` → SAYFA_KONTROL, `denetlenemedi` → SAYFA_DENETLENEMEDI (taranmış kitapta değil);
    // 0,75 em, ikincil renk (≥ 4.5 kontrast), ortalı, dar kutuda en çok 3 satıra sarılır. Basılınca aslı açılsın diye
    // kutusu asilIsaretleri'ne girer (kaynakSayfa'sı yoksa girmez). Etiketi boş Tamam işareti yer kaplamaz (T17).
    std::optional<Oge> isaretOgesi(const Blok& b) const
    {
        const QString etiket = b.etiket.simplified();
        const QString denetim = b.denetim == SayfaDenetimi::Kontrol ? KitapMetinleri::SAYFA_KONTROL
                                : b.denetim == SayfaDenetimi::Denetlenemedi && !m_a.taranmis
                                    ? KitapMetinleri::SAYFA_DENETLENEMEDI
                                    : QString();
        if (etiket.isEmpty() && denetim.isEmpty())
            return std::nullopt;
        const qreal P = m_a.punto, W = m_a.kutu.width();
        const qreal boy = 0.8 * P;
        Oge o;
        o.tur = OgeTuru::Isaret;
        qreal y = 0.5 * P;   // üst boşluk
        if (!etiket.isEmpty()) {
            auto d = tekSatir(cizim::sayfaIsareti(etiket), YaziTipleri::govde(m_a.yazi, boy, m_normal), m_a.renk.soluk);
            const QTextLine l = d->lineAt(0);
            const qreal yaziYuk = l.ascent() + l.descent();
            const qreal satirYuk = std::max(yaziYuk, 1.3 * boy);
            o.sus = SusYazisi{QPointF(std::round((W - l.naturalTextWidth()) / 2), y + (satirYuk - yaziYuk) / 2), d, true};
            y += satirYuk;
        }
        if (!denetim.isEmpty()) {
            const QFont yazi = YaziTipleri::govde(m_a.yazi, 0.75 * P, m_normal);
            auto d = std::make_shared<QTextLayout>(denetim, yazi);
            QTextOption secenek(Qt::AlignHCenter);
            secenek.setUseDesignMetrics(true);
            secenek.setWrapMode(QTextOption::WordWrap);
            d->setTextOption(secenek);
            QTextCharFormat f;
            f.setForeground(m_a.renk.ikincil.isValid() ? m_a.renk.ikincil : m_a.renk.soluk);
            d->setFormats({QTextLayout::FormatRange{0, int(denetim.size()), f}});
            d->setCacheEnabled(true);
            const qreal genislik = std::max<qreal>(1, W);
            d->beginLayout();
            qreal satirY = 0;
            for (int i = 0; i < 3; ++i) {
                QTextLine l = d->createLine();
                if (!l.isValid())
                    break;
                l.setLineWidth(genislik);
                l.setPosition(QPointF(0, satirY));
                satirY += l.height();
            }
            d->endLayout();
            const qreal yazi0 = etiket.isEmpty() ? 0 : 0.15 * P;   // etiketle arası
            const qreal yaziYuk = satirY;
            // Dokunma kutusu en az 24 px: yazı ortada, pay iki yana eşit.
            const qreal kutuYuk = std::max<qreal>(24, yaziYuk + 0.3 * P);
            const qreal kutuUst = y + yazi0;
            const qreal yaziUst = kutuUst + (kutuYuk - yaziYuk) / 2;
            o.denetimYazisi = SusYazisi{QPointF(0, std::round(yaziUst)), d, true};
            // Hizalama payı x()'te değil, naturalTextRect()'te (QTextLine).
            qreal sol = W, sag = 0;
            for (int i = 0; i < d->lineCount(); ++i) {
                const QRectF r = d->lineAt(i).naturalTextRect();
                sol = std::min(sol, r.left());
                sag = std::max(sag, r.right());
            }
            if (b.kaynakSayfa > 0) {
                const qreal pay = 0.4 * P;
                o.asil = AsilIsareti{QRectF(std::max<qreal>(0, sol - pay), kutuUst,
                                            std::min<qreal>(W, sag + pay) - std::max<qreal>(0, sol - pay), kutuYuk),
                                     b.kaynakSayfa, b.denetim};
            }
            y = kutuUst + kutuYuk;
        }
        o.bilgi = std::make_shared<DuzenBilgisi>();
        o.bilgi->satirlar << QRectF(0, 0, W, y + 0.5 * P);
        o.ust = 0;
        o.alt = m_ara;
        return o;
    }

    // Tek satırlık yazı (hap, not numarası): kendi renginde, (0, 0)'da.
    static std::shared_ptr<const QTextLayout> tekSatir(const QString& metin, const QFont& yazi, const QColor& renk)
    {
        auto d = std::make_shared<QTextLayout>(metin, yazi);
        QTextOption o;
        o.setUseDesignMetrics(true);
        o.setWrapMode(QTextOption::NoWrap);
        d->setTextOption(o);
        QTextCharFormat f;
        f.setForeground(renk);
        d->setFormats({QTextLayout::FormatRange{0, int(metin.size()), f}});
        d->setCacheEnabled(true);
        d->beginLayout();
        d->createLine();
        d->endLayout();
        return d;
    }

    NotNumarasi notNumarasi(const QString& numara, const Stil& s) const
    {
        return {tekSatir(numara, s.kalin, m_a.renk.vurgu), QPointF(s.solBosluk, 0)};
    }

    // Aynı sayının hapı bölümde bir kez dizilir.
    const std::shared_ptr<const QTextLayout>& hapYazisi(const QString& metin) const
    {
        std::shared_ptr<const QTextLayout>& d = m_hapYazilari[metin];
        if (!d)
            d = tekSatir(metin, m_hapYazisi, m_a.renk.vurgu);
        return d;
    }

    static qreal hapGenisligi(const QTextLayout& yazi)
    {
        return std::max(hapEnAz, yazi.lineAt(0).naturalTextWidth() + 2 * hapIc);
    }

    // Ofsetsiz yazı: not noktaları yer açmaz (notKipi yalnız Baslik olabilir: ofsetsiz bölüm başlığı).
    std::optional<Duzen> ekDuzen(const QString& metin, const Stil& s, quint8 notKipi = NotYok) const
    {
        Blok b;
        Parca p;
        p.metin = metin;
        b.parcalar << p;
        QList<EtkinAralik> etkinler;
        return duzenKur(b, s, etkinler, nullptr, -1, notKipi);
    }

    // Bloğun görünen metni, satırları ve ofset eşlemesi; görünen metin yoksa boş. genislik: düzenin genişliği (< 0: kutu).
    // numara verilirse ilk satır onun sağından başlar ve numara o satırın taban çizgisine oturtulur.
    std::optional<Duzen> duzenKur(const Blok& blok, const Stil& s, QList<EtkinAralik>& etkinler, NotNumarasi* numara = nullptr,
                                  qreal genislik = -1, quint8 notKipi = Noktalar) const
    {
        std::optional<Hazirlik> h = hazirla(blok, s, etkinler, notKipi);
        if (!h)
            return std::nullopt;
        satirla(*h, s, genislik < 0 ? m_a.kutu.width() : genislik, numara);
        return std::move(h->duzen);
    }

    // Satırlanmamış düzen: görünen metin, biçimler, ofsetler ve haplar.
    struct Hazirlik {
        Duzen duzen;
        QList<quint8> bayraklar;
    };

    // notKipi: not noktalarında (Noktalar) ve bloğun sonunda bölüm notuna (Baslik) 📓 yeri açılır.
    std::optional<Hazirlik> hazirla(const Blok& blok, const Stil& s, QList<EtkinAralik>& etkinler, quint8 notKipi = Noktalar) const
    {
        auto bilgi = std::make_shared<DuzenBilgisi>();
        QString metin;
        QList<quint8> bayraklar;
        gorunenMetin(blok, metin, bayraklar, bilgi->ofsetler, etkinler, bilgi->haplar);
        if (metin.isEmpty())
            return std::nullopt;
        const bool arapcaBlok = arapcaYazili(blok.tur);
        if (!arapcaBlok) {
            araKarakterler(metin, bayraklar, bilgi->ofsetler, m_a.heceleme && s.heceli);
            for (qsizetype i = 0; i < metin.size(); ++i)
                if (arapcaMi(metin[i]) && !(bayraklar[i] & (Isaret | Numara)))
                    bayraklar[i] |= Arapca;
        }
        if (notKipi != NotYok)
            notYerleriniAc(blok, s, metin, bayraklar, bilgi->ofsetler, bilgi->notYerleri, notKipi);
        haplariYerlestir(bayraklar, bilgi->haplar);

        // QTextCharFormat değişken eksen taşımaz (Qt 6.8–6.10): parçanın eksenleri temel yazıdan gelir. Temelde `wght`
        // bırakılmaz, yoksa 700'lük parça da 400 çizilirdi; ağırlığı biçimin setWeight'i (adlı örnek) verir. Literata'nın
        // `opsz`'u temelde kalır: adlı örneklerin hepsi 12'dir, blok içinde ise boy aynıdır.
        QFont temel = s.yazi;
        temel.unsetVariableAxis("wght");
        auto duzen = std::make_shared<QTextLayout>(metin, temel);
        QTextOption secenek;
        secenek.setAlignment(s.hiza.value_or(hizala(blok.hiza, s.ikiYana)));
        secenek.setTextDirection(s.yon);
        secenek.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        secenek.setUseDesignMetrics(true);   // ipucusuz ilerlemeler: dizgi çözünürlükten bağımsız
        duzen->setTextOption(secenek);
        duzen->setFormats(bicimler(s, bayraklar, bilgi->haplar));
        duzen->setCacheEnabled(true);   // şekillendirme saklanır; çizim yeniden şekillendirmez
        return Hazirlik{Duzen{std::move(duzen), std::move(bilgi)}, std::move(bayraklar)};
    }

    // Düzeni genislik'te satırlar (yeniden satırlanabilir: önceki satırlar atılır).
    void satirla(Hazirlik& h, const Stil& s, qreal genislik, NotNumarasi* numara = nullptr) const
    {
        QTextLayout& duzen = *h.duzen.duzen;
        DuzenBilgisi& bilgi = *h.duzen.bilgi;
        const QList<quint8>& bayraklar = h.bayraklar;
        bilgi.satirlar.clear();
        const QFontMetricsF olcu(s.yazi);
        const qreal govdeYuk = olcu.ascent() + olcu.descent();
        bilgi.inis = olcu.descent();
        qreal y = 0;
        duzen.beginLayout();
        for (QTextLine satir = duzen.createLine(); satir.isValid(); satir = duzen.createLine()) {
            const qreal sol = s.solBosluk + (numara && bilgi.satirlar.isEmpty()
                                                 ? numara->duzen->lineAt(0).naturalTextWidth() + notNumaraAra : 0);
            satir.setLineWidth(std::max<qreal>(1, genislik - sol - s.sagBosluk));
            qreal yuk = s.satirYuk;
            if (s.arapcaSatirYuk > 0) {
                const int bas = satir.textStart(), son = bas + satir.textLength();
                for (int i = bas; i < son; ++i) {
                    if (bayraklar[i] & Arapca) {
                        yuk = std::max(yuk, s.arapcaSatirYuk);
                        break;
                    }
                }
            }
            const qreal tabanCizgisi = y + (yuk - govdeYuk) / 2 + olcu.ascent();
            satir.setPosition(QPointF(sol, tabanCizgisi - satir.ascent()));
            if (numara && bilgi.satirlar.isEmpty())
                numara->konum.setY(tabanCizgisi - numara->duzen->lineAt(0).ascent());
            bilgi.satirlar << QRectF(0, y, genislik, yuk);
            y += yuk;
        }
        duzen.endLayout();
        for (Hap& hap : bilgi.haplar)
            hapKutusu(hap, duzen, bilgi.satirlar);
        for (NotYeri& n : bilgi.notYerleri)
            notKutusu(n, duzen, bilgi.satirlar);
    }

    // Not işaretinin (📓) kutusu: hapınkiyle aynı boy (kare), altı taban çizgisinin 1 px üstünde.
    qreal notKutusuBoyu() const
    {
        return std::max(hapEnAz, qreal(qRound(m_hapYazisi.pixelSize() * 20 / 12.0)));
    }
    qreal notYeriGenisligi() const { return notKutusuBoyu() + 2 * hapDis; }

    // Not noktasından önceki son yazılı karakterin ardına yer tutucu: sözcük bağlayıcı (son sözden kopmaz), paragrafın
    // yönünde işaret (sağdan sola paragrafta rakam son harfin soluna, soldan sağada Arapça sözden sonra sağına düşer) ve
    // saydam rakam (Son; harf aralığı yerin genişliğidir). Eklenenlerin ofseti ardındaki karakterinki (araKarakterler gibi).
    // Bölüm notunun yeri (kip Baslik) bloğun son yazılı karakterinin ardı, NotYeri::ofset BASLIK_NOTU; orada başka notun yeri
    // de varsa onun ardı (P43).
    void notYerleriniAc(const Blok& blok, const Stil& s, QString& metin, QList<quint8>& bayraklar, QList<int>& ofsetler,
                        QList<NotYeri>& yerler, quint8 kip) const
    {
        const bool baslik = (kip & Baslik) && m_baslikNotu;
        const QList<int> notlar = (kip & Noktalar) ? m_notlar : QList<int>();
        if (notlar.isEmpty() && !baslik)
            return;
        const auto yazisiz = [&](qsizetype i) {
            return metin[i].isSpace() || metin[i] == QChar(yumusakTire) || metin[i] == QChar(sozcukBaglayici)
                   || metin[i] == QChar(satirAyirici);
        };
        QList<std::pair<qsizetype, int>> eklenecek;   // (ardına eklenecek görünen konum, not noktası)
        for (const int n : notlar) {
            if (n <= blok.bas() || n > blok.son())
                continue;
            qsizetype p = -1;
            for (qsizetype i = 0; i < metin.size() && ofsetler[i] < n; ++i)
                p = i;
            while (p >= 0 && yazisiz(p))
                --p;
            if (p < 0 || (bayraklar[p] & NotTutucu) || (!eklenecek.isEmpty() && eklenecek.last().first == p))
                continue;
            eklenecek.append({p, n});
        }
        if (baslik) {
            // Son harfte başka notun 📓'ü da varsa bölüm notununki onun hemen ardına (P43: iki işaret yan yana).
            qsizetype p = metin.size() - 1;
            while (p >= 0 && yazisiz(p))
                --p;
            if (p >= 0 && !(bayraklar[p] & NotTutucu))
                eklenecek.append({p, Dizgici::BASLIK_NOTU});
        }
        if (eklenecek.isEmpty())
            return;
        const QChar yon(s.yon == Qt::RightToLeft ? sagdanSolaIsareti : soldanSagaIsareti);
        QString yeniMetin;
        QList<quint8> yeniBayraklar;
        QList<int> yeniOfsetler;
        qsizetype k = 0;
        for (qsizetype i = 0; i < metin.size(); ++i) {
            yeniMetin += metin[i];
            yeniBayraklar << bayraklar[i];
            yeniOfsetler << ofsetler[i];
            while (k < eklenecek.size() && eklenecek[k].first == i) {
                const int ofset = ofsetler[i + 1];
                for (const QChar c : {QChar(sozcukBaglayici), yon, QChar(u'0')}) {
                    yeniMetin += c;
                    yeniBayraklar << quint8(c == QChar(u'0') ? (NotTutucu | Son) : NotTutucu);
                    yeniOfsetler << ofset;
                }
                yerler << NotYeri{eklenecek[k].second, {}, 0, int(yeniMetin.size()) - 1, s.yon == Qt::RightToLeft};
                ++k;
            }
        }
        yeniOfsetler << ofsetler.last();
        metin = std::move(yeniMetin);
        bayraklar = std::move(yeniBayraklar);
        ofsetler = std::move(yeniOfsetler);
    }

    // Rakamın glifinin yeri (ters yönlü satırda cursorToX güvenilmez); kutu dış boşluktan sonra.
    void notKutusu(NotYeri& n, const QTextLayout& duzen, const QList<QRectF>& satirlar) const
    {
        const QTextLine satir = duzen.lineForTextPosition(n.konum);
        n.satir = satir.lineNumber();
        qreal x = satir.cursorToX(n.konum);
        const QList<QGlyphRun> glifler = satir.glyphRuns(n.konum, 1);
        if (!glifler.isEmpty() && !glifler.first().positions().isEmpty())
            x = glifler.first().positions().first().x();
        const QRectF& kutu = satirlar[n.satir];
        const qreal yuk = std::min(kutu.height(), notKutusuBoyu());
        const qreal ust = std::clamp(satir.y() + satir.ascent() - 1 - yuk, kutu.top(), kutu.bottom() - yuk);
        n.kutu = QRectF(x + hapDis, ust, yuk, yuk);
    }

    // Tablo hücresinin yazı genişlikleri (R11): en uzun bölünmez sözcük ve tek satır (satır sonlarında bölünür).
    static tablo::HucreOlcusu olc(Hazirlik& h)
    {
        QTextLayout& d = *h.duzen.duzen;
        const QTextOption eski = d.textOption();
        tablo::HucreOlcusu o;
        for (const auto kip : {QTextOption::NoWrap, QTextOption::WordWrap}) {
            QTextOption sec = eski;
            sec.setWrapMode(kip);
            d.setTextOption(sec);
            d.beginLayout();
            for (QTextLine satir = d.createLine(); satir.isValid(); satir = d.createLine()) {
                satir.setLineWidth(kip == QTextOption::NoWrap ? 1e6 : 1);
                qreal& olcu = kip == QTextOption::NoWrap ? o.enCok : o.enAz;
                olcu = std::max(olcu, satir.naturalTextWidth());
            }
            d.endLayout();
        }
        d.setTextOption(eski);
        // Sütun sınırları tam piksele yuvarlanır (sütun 1 px'e dek daralabilir): ölçü yukarı yuvarlanır ve 1 px pay alır,
        // yoksa tek satıra sığan yazının son sözcüğü alt satıra düşerdi.
        o.enAz = std::ceil(o.enAz) + 1;
        o.enCok = std::ceil(o.enCok) + 1;
        return o;
    }

    // Hapların düzendeki rakamları (araya giren karakterlerden sonra; sıraları metin sırasıdır).
    static void haplariYerlestir(const QList<quint8>& bayraklar, QList<Hap>& haplar)
    {
        qsizetype i = 0;
        for (Hap& h : haplar) {
            while (!((bayraklar[i] & Isaret) && (bayraklar[i] & Son)))
                ++i;
            h.ilk = int(i) + 1 - h.adet;
            ++i;
        }
    }

    // Hapın yeri: rakamların başladığı nokta, dış boşluktan sonra; altı taban çizgisinin 1 px üstünde (sitedeki gibi),
    // satır kutusunun içinde. Yazı kutunun ortasındadır (dikeyde büyük harf yüksekliğiyle).
    void hapKutusu(Hap& h, const QTextLayout& duzen, const QList<QRectF>& satirlar) const
    {
        const QTextLine satir = duzen.lineForTextPosition(h.ilk);
        h.satir = satir.lineNumber();
        // Ters yönlü satırda cursorToX güvenilmez (bkz. karakterAraligi): rakamın glifinin yeri.
        qreal x = satir.cursorToX(h.ilk);
        const QList<QGlyphRun> glifler = satir.glyphRuns(h.ilk, 1);
        if (!glifler.isEmpty() && !glifler.first().positions().isEmpty())
            x = glifler.first().positions().first().x();
        const QRectF& kutu = satirlar[h.satir];
        const QFontMetricsF olcu(m_hapYazisi);
        const qreal yuk = std::min(kutu.height(), std::max(hapEnAz, qreal(qRound(m_hapYazisi.pixelSize() * 20 / 12.0))));
        const qreal ust = std::clamp(satir.y() + satir.ascent() - 1 - yuk, kutu.top(), kutu.bottom() - yuk);
        h.kutu = QRectF(x + hapDis, ust, hapGenisligi(*h.yazi), yuk);
        const QTextLine yazi = h.yazi->lineAt(0);
        h.konum = QPointF(h.kutu.center().x() - yazi.naturalTextWidth() / 2,
                          ust + qRound((yuk + olcu.capHeight()) / 2) - yazi.ascent());
    }

    // Gövde yazılı blok. blokEgik: bloğun kendi yazısı eğik (kırmızı yapmaz). alfa bloğun opaklığıdır (içindeki vurgu da).
    Stil govdeStili(qreal boy, int agirlik, qreal satirYuk, const QColor& renk, bool blokEgik = false, qreal alfa = 1) const
    {
        Stil s;
        const GovdeYazisi y = m_a.yazi;
        s.yazi = YaziTipleri::govde(y, boy, agirlik, blokEgik);
        s.kalin = YaziTipleri::govde(y, boy, 700, blokEgik);
        s.egik = YaziTipleri::govde(y, boy, agirlik, true);
        s.kalinEgik = YaziTipleri::govde(y, boy, 700, true);
        const qreal arapcaBoy = qRound((m_yeni ? 1.3 : 1.45) * boy);
        s.arapca = YaziTipleri::arapca(arapcaBoy);
        s.renk = alfa < 1 ? saydam(renk, alfa) : renk;
        s.egikRenk = s.arapcaRenk = !m_kirmizi ? s.renk : alfa < 1 ? saydam(m_a.renk.vurgulu, alfa) : m_a.renk.vurgulu;
        s.satirYuk = satirYuk;
        s.arapcaSatirYuk = std::max(satirYuk, 1.8 * arapcaBoy);
        return s;
    }

    // Bütünüyle Mushaf, sağdan sola blok: içindeki eğik, kalın ve Arapça parçalar da aynı yazı ve renktedir.
    Stil arapcaStili(qreal boy, qreal satirOrani, const QColor& renk) const
    {
        Stil s = govdeStili(m_a.punto, 400, satirOrani * qRound(boy), renk);
        s.yazi = YaziTipleri::arapca(boy);
        s.kalin = s.egik = s.kalinEgik = s.arapca = s.yazi;
        s.egikRenk = s.arapcaRenk = renk;
        s.yon = Qt::RightToLeft;
        s.arapcaSatirYuk = 0;
        return s;
    }

    const Stil& stil(const Blok& blok, bool siirAlti, bool bolumBasligi) const
    {
        if (bolumBasligi)
            return m_bolumBasligi;
        switch (blok.tur) {
        case BlokTuru::Dipnot:
            return m_dipnot;
        case BlokTuru::Baslik:
            return m_baslik[std::clamp(blok.derinlik, 1, 3) - 1];
        case BlokTuru::Arapca:
            return m_arapca;
        case BlokTuru::Farsca:
            return m_farsca;
        case BlokTuru::Siir:
            return m_siir;
        case BlokTuru::Imza:
            return siirAlti ? m_siirImzasi : m_imza;
        case BlokTuru::Kaynakca:
            return m_kaynakca;
        case BlokTuru::Paragraf:
        case BlokTuru::Liste:
        case BlokTuru::Resim:          // paket v2: kendi öğeleri var (resimOgesi, isaretOgesi, tabloOgeleri)
        case BlokTuru::Tablo:
        case BlokTuru::SayfaIsareti:
            break;
        }
        return m_paragraf;
    }

    Qt::Alignment hizala(Hiza h, Qt::Alignment ikiYana) const
    {
        switch (h) {
        case Hiza::IkiYana:
            break;
        case Hiza::Orta:
            return Qt::AlignHCenter;
        case Hiza::Sol:
            return Qt::AlignLeft | Qt::AlignAbsolute;
        case Hiza::Sag:
            return Qt::AlignRight | Qt::AlignAbsolute;
        }
        // İki yana yaslama ayarı kapalıysa AlignLeft: sağdan sola blokta baş taraf.
        return ikiYana == Qt::AlignJustify && !m_a.ikiYana ? Qt::AlignLeft : ikiYana;
    }

    // Android appendRuns: görünen metin, her karakterin biçimi ve bölüm ofseti.
    // Şiirde satır sonu <br>'dir (SatirSonu); metindeki \n Pırlanta HTML'inin kaynak biçimidir ve
    // Android gibi daraltılır.
    void gorunenMetin(const Blok& blok, QString& metin, QList<quint8>& bayraklar,
                      QList<int>& ofsetler, QList<EtkinAralik>& etkinler, QList<Hap>& haplar) const
    {
        const QList<Parca>& parcalar = blok.parcalar;
        qsizetype sonGorunen = -1;   // sondaki satır sonları çizilmez
        for (qsizetype i = 0; i < parcalar.size(); ++i)
            if (parcalar[i].tur != ParcaTuru::SatirSonu && !ic::kotlinBos(parcalar[i].metin))
                sonGorunen = i;
        const auto ekle = [&](QChar c, int ofset, quint8 bayrak) {
            metin += c;
            ofsetler << ofset;
            bayraklar << bayrak;
        };
        bool sonBosluk = true;
        for (qsizetype i = 0; i <= sonGorunen; ++i) {
            const Parca& p = parcalar[i];
            if (p.tur == ParcaTuru::SatirSonu) {
                ekle(QChar(satirAyirici), p.bas, 0);
                sonBosluk = true;
                continue;
            }
            if (p.tur == ParcaTuru::DipnotIsareti && !p.numara) {
                // Hap bölünmez: bütün karakterleri işaretin başını gösterir.
                const QString yazi = hapMetni(p.metin);
                if (yazi.isEmpty())
                    continue;
                ekle(QChar(sozcukBaglayici), p.bas, Isaret);
                ekle(QChar(soldanSagaIsareti), p.bas, Isaret);
                for (qsizetype j = 0; j < yazi.size(); ++j)
                    ekle(yazi[j], p.bas, j + 1 == yazi.size() ? Isaret | Son : Isaret);
                Hap h;
                h.yazi = hapYazisi(yazi);
                h.bas = p.bas;
                h.son = p.son();
                h.adet = int(yazi.size());
                haplar << h;
                sonBosluk = false;
                if (!p.hedef.isEmpty())
                    etkinler << EtkinAralik{p.bas, p.son(), EtkinAralik::Dipnot, p.hedef};
                continue;
            }
            // Bağlantı yalnız metin parçasında ve güvenliyse (iç ya da http/https/mailto); güvensizi düz metindir.
            const bool baglanti = !p.numara && !p.baglanti.isEmpty()
                                  && (cizim::icBaglanti(p.baglanti) || cizim::baglantiGuvenli(p.baglanti));
            const quint8 bayrak = p.numara ? quint8(Numara)
                                           : quint8((p.kalin ? Kalin : 0) | (p.egik ? Egik : 0) | (p.tur == ParcaTuru::Arapca ? Arapca : 0)
                                                    | (baglanti ? Baglanti : 0));
            for (qsizetype j = 0; j < p.metin.size(); ++j) {
                const QChar c = p.metin[j];
                if (ic::kotlinBosluk(c)) {
                    const bool sondaki = i == sonGorunen && ic::kotlinBos(QStringView(p.metin).mid(j));
                    if (!sonBosluk && !sondaki)
                        ekle(QChar(u' '), p.bas + int(j), bayrak);
                    sonBosluk = true;
                } else {
                    ekle(c, p.bas + int(j), bayrak);
                    sonBosluk = false;
                }
            }
            // Numara metne bitişikse ("1Kehf") arası açılır.
            if (p.numara && !sonBosluk && i < sonGorunen && !parcalar[i + 1].metin.isEmpty() && !ic::kotlinBosluk(parcalar[i + 1].metin[0]))
                bayraklar.last() |= Son;
            if (!p.anlam.isEmpty())
                etkinler << EtkinAralik{p.bas, p.son(), EtkinAralik::Anlam, p.anlam};
            if (baglanti)
                etkinler << EtkinAralik{p.bas, p.son(), EtkinAralik::Baglanti, p.baglanti};
        }
        ofsetler << std::max(blok.son(), ofsetler.isEmpty() ? blok.son() : ofsetler.last());
    }

    // Görünen metne eklenen, bölümde karşılığı olmayan karakterler: hece sınırlarına yumuşak tire (satır sonunda tire,
    // başka yerde genişliksiz) ve terkip ekinin önüne sözcük bağlayıcı (satır orada bölünmez). Eklenen karakter
    // sonraki harfin ofsetini ve biçimini alır.
    static void araKarakterler(QString& metin, QList<quint8>& bayraklar, QList<int>& ofsetler, bool heceli)
    {
        const QList<int> tireler = heceli ? tireKonumlari(metin) : QList<int>();
        if (tireler.isEmpty() && !metin.contains(u'-'))
            return;
        QString yeniMetin;
        QList<quint8> yeniBayraklar;
        QList<int> yeniOfsetler;
        yeniMetin.reserve(metin.size() + tireler.size());
        yeniBayraklar.reserve(bayraklar.size() + tireler.size());
        yeniOfsetler.reserve(ofsetler.size() + tireler.size());
        qsizetype k = 0;
        for (qsizetype i = 0; i < metin.size(); ++i) {
            const bool tire = k < tireler.size() && tireler[k] == i;
            k += tire;
            if (!(bayraklar[i] & (Isaret | Numara | Arapca)) && (tire || terkipEki(metin, i))) {
                yeniMetin += QChar(tire ? yumusakTire : sozcukBaglayici);
                yeniBayraklar << bayraklar[i];
                yeniOfsetler << ofsetler[i];
            }
            yeniMetin += metin[i];
            yeniBayraklar << bayraklar[i];
            yeniOfsetler << ofsetler[i];
        }
        yeniOfsetler << ofsetler.last();
        metin = std::move(yeniMetin);
        bayraklar = std::move(yeniBayraklar);
        ofsetler = std::move(yeniOfsetler);
    }

    QList<QTextLayout::FormatRange> bicimler(const Stil& s, const QList<quint8>& bayraklar, const QList<Hap>& haplar) const
    {
        QList<QTextLayout::FormatRange> sonuc;
        qsizetype hap = 0;
        for (qsizetype i = 0; i < bayraklar.size();) {
            qsizetype j = i + 1;
            while (j < bayraklar.size() && bayraklar[j] == bayraklar[i] && !(bayraklar[i] & Son))
                ++j;
            const quint8 b = bayraklar[i];
            QTextCharFormat f;
            QColor renk = s.renk;
            if (b & NotTutucu) {
                QFont yazi = m_hapYazisi;
                if (b & Son)   // rakam: yerin kalan genişliği
                    yazi.setLetterSpacing(QFont::AbsoluteSpacing,
                                          notYeriGenisligi() - QFontMetricsF(m_hapYazisi).horizontalAdvance(QChar(u'0')));
                f.setFont(yazi);
                renk = Qt::transparent;
            } else if (b & Isaret) {
                QFont yazi = m_hapYazisi;
                if (b & Son) {   // tek karakter: hapın kalan genişliği
                    const QTextLayout& y = *haplar[hap++].yazi;
                    yazi.setLetterSpacing(QFont::AbsoluteSpacing, hapGenisligi(y) + 2 * hapDis - y.lineAt(0).naturalTextWidth());
                }
                f.setFont(yazi);
                renk = Qt::transparent;
            } else if (b & Numara) {
                QFont yazi = s.kalin;
                if (b & Son)
                    yazi.setLetterSpacing(QFont::AbsoluteSpacing, notNumaraAra);
                f.setFont(yazi);
                renk = m_a.renk.vurgu;
            } else if (b & Arapca) {
                f.setFont(s.arapca);
                renk = s.arapcaRenk;
            } else if (b & Egik) {
                f.setFont((b & Kalin) ? s.kalinEgik : s.egik);
                renk = s.egikRenk;
            } else if (b & Kalin) {
                f.setFont(s.kalin);
            } else if (!s.yazi.variableAxisTags().isEmpty()) {
                f.setFont(s.yazi);
            }
            if ((b & Baglanti) && !(b & (Isaret | Numara))) {
                f.setFontUnderline(true);
                renk = m_a.renk.vurgu;
            }
            // Gövde rengi yazılmaz: çizen taraf düğümün rengini verir.
            if (renk != m_a.renk.yazi)
                f.setForeground(renk);
            if (!f.isEmpty())
                sonuc << QTextLayout::FormatRange{int(i), int(j - i), f};
            i = j;
        }
        return sonuc;
    }

    const DizgiAyarlari& m_a;
    const Bicim m_bicim;
    const bool m_risaleGibi;   // Risale ve eklenen kitap: aralıklar, bölüm başlığı
    const bool m_yeni;         // Risale, Pırlanta, eklenen kitap: yeni Arapça ölçüsü
    const bool m_kirmizi;      // yeni biçimde Arapça ve eğik vurgu kırmızı; ağırlıkla Arapça eklenen kitapta değil
    Stil m_paragraf, m_siir, m_imza, m_siirImzasi, m_kaynakca, m_arapca, m_farsca, m_dipnot, m_dipnotBasligi, m_bolumBasligi;
    Stil m_baslik[3];   // derinlik 1, 2, ≥3
    Stil m_altyazi, m_hucre, m_baslikHucresi, m_kartEtiketi;   // eklenen kitap
    qreal m_ara = 0;    // paragrafın alt boşluğu (eklenen kitabın resim, işaret ve tablosu da)
    int m_normal = 400;   // gövdenin normal ağırlığı
    QFont m_hapYazisi;
    QList<int> m_notlar;   // not işaretlerinin yer tutacağı noktalar (sıralı; BASLIK_NOTU dışında)
    bool m_baslikNotu = false;   // bölüm notu var: işareti başlıkta (P42)
    mutable QHash<QString, std::shared_ptr<const QTextLayout>> m_hapYazilari;
};

// Bir basılı sayfayı ekran sayfalarına böler (satır kutuya sığmazsa yeni alt sayfa). Tek sayfada (kaydirmali) bölmez:
// basılı sayfa tek ekran sayfasıdır, yüksekliği içeriği kadardır. Her satırın yeri (SatirYeri) burada kaydedilir; süsler
// satırlarıyla birlikte bölünür (şiir çizgisi her yaprakta kendi satırları kadar). `ust` bölümün ilk sayfasının başıdır:
// ilk satırla aynı yapraktadır; ilk satır onunla sığmıyorsa baş kendi yaprağında kalır, başlık da sığmıyorsa satır
// sınırında sonraki yapraklara bölünür. Ofsetsiz notlar (Oge::ofsetsiz) satır satır EkMetin olarak dizilir; ofsetli
// satırlardan sonra geldikleri için onları kaydırmazlar. Yalnız ofsetsiz yazı taşıyan yaprağın ofsetini diz() verir.
class Sayfalayici {
public:
    Sayfalayici(const DizgiAyarlari& a, const Bolum& bolum, int basiliSira, const QList<Oge>& ogeler,
                QList<std::pair<int, QString>>& basliklar, const std::optional<BolumUstu>& ust, const ListeBasligi& dipnotBasligi,
                const ListeBasligi& bolumunDipnotlariBasligi)
        : m_a(a), m_bolum(bolum), m_basiliSira(basiliSira), m_ogeler(ogeler), m_ust(ust), m_dipnotBasligi(dipnotBasligi),
          m_bolumunDipnotlariBasligi(bolumunDipnotlariBasligi), m_basliklar(basliklar)
    {
    }

    QList<EkranSayfasi> bol()
    {
        const QList<Oge>& ogeler = m_ogeler;
        // Tek sayfada (kaydirmali) basılı sayfa bölünmez: sayfa içeriği kadar uzar.
        const qreal H = m_a.kaydirmali ? std::numeric_limits<qreal>::infinity() : m_a.kutu.height();
        yeniSayfa();
        ustuKoy(H);
        qreal oncekiAlt = 0;
        for (qsizetype i = 0; i < ogeler.size(); ++i) {
            const Oge& o = ogeler[i];
            const QList<QRectF>& satirlar = o.bilgi->satirlar;
            const qreal listeBasi = o.listeBasi ? listeCizgiKalin + listeCizgiAlt + listeBasligi(o).ilk.yukseklik() + listeBaslikAlt : 0;
            for (int k = 0; k < satirlar.size(); ++k) {
                const qreal h = satirlar[k].height();
                // Bölüm başlığının son satırı altındaki çizgiyle aynı yaprakta kalır.
                const qreal cizgi = o.bolumBasligi && k + 1 == satirlar.size() ? baslikCizgiUst + baslikCizgiKalin : 0;
                if (k > 0) {
                    if (!m_bos && m_y + h + cizgi > H) {
                        yeniSayfa();
                        if (m_liste)
                            surenBasligiKoy();
                        kartSurenKoy(o);
                    }
                    yerlestir(i, o, k);
                    continue;
                }
                const auto bosluk = [&] {
                    return m_bos ? 0 : o.listeBasi ? listeUst : o.oncekiyleAra.value_or(std::max(oncekiAlt, o.ust) * o.araCarpani);
                };
                const qreal etiket = o.kartEtiketi ? o.kartEtiketi->yukseklik() : 0;   // ilk satırla aynı yaprakta
                qreal gerek = bosluk() + listeBasi + etiket + h + cizgi;
                // Başlık sonraki bloğun ilk satırıyla kalır (dipnot listesiyle değil).
                if (o.baslik && i + 1 < ogeler.size() && !ogeler[i + 1].listeBasi) {
                    const Oge& sonraki = ogeler[i + 1];
                    const qreal tum = bosluk() + o.yukseklik() + (o.bolumBasligi ? baslikCizgiUst + baslikCizgiKalin : 0)
                                      + std::max(o.alt, sonraki.ust)
                                      + (sonraki.kartEtiketi ? sonraki.kartEtiketi->yukseklik() : 0)
                                      + sonraki.bilgi->satirlar.first().height();
                    // Eklenen kitabın öğeleri (resim, tablo, kart) uzun olabilir: boş yaprakta sığıyorsa başlık onunla
                    // yeni yaprağa geçer (yaprağın dibinde öksüz kalmaz). Külliyatın kuralı aynen.
                    const bool v2 = sonraki.tur != OgeTuru::Metin || sonraki.kartEtiketi;
                    if (tum <= H || (v2 && tum - bosluk() <= H))
                        gerek = tum;
                }
                bool yeni = false;
                if (!m_bos && m_y + gerek > H)
                    yeni = true;
                else if (m_bos && m_basVar && m_y + listeBasi + etiket + h + cizgi > H)
                    yeni = true;   // yaprakta yalnız bölümün başı var ve ilk satır onunla sığmıyor
                if (yeni) {
                    yeniSayfa();
                    if (m_liste && !o.listeBasi)
                        surenBasligiKoy();
                    if (!o.kartIlk)
                        kartSurenKoy(o);
                }
                if (o.kartBasi && !m_bos) {   // kartlar arası çizgi: aranın ortasında, tam genişlik
                    const qreal y = std::floor(m_y + bosluk() / 2) + 0.5;
                    m_sayfa.cizgiler << SusCizgisi{QLineF(0, y, m_a.kutu.width(), y), 1};
                }
                m_y += bosluk();
                if (o.listeBasi) {
                    m_liste = &listeBasligi(o);
                    dipnotBasligiKoy(m_liste->ilk);
                }
                if (o.kartEtiketi) {   // ad değerine yakın: değerin satırının üst yarım aralığı kadar yukarı
                    ekMetinKoy(*o.kartEtiketi, false);
                    m_y -= o.kartEtiketiKay;
                }
                if (o.baslik && o.baslikMetni.size() <= enUzunUstBaslik) {
                    while (!m_basliklar.isEmpty() && m_basliklar.last().first >= *o.baslik)
                        m_basliklar.removeLast();
                    m_basliklar.append({*o.baslik, o.baslikMetni});
                }
                yerlestir(i, o, k);
            }
            if (o.bolumBasligi)
                baslikCizgisiKoy();
            oncekiAlt = o.alt;
        }
        sayfayiKapat();
        for (qsizetype k = 0; k < m_sonuc.size(); ++k) {
            m_sonuc[k].alt = int(k);
            m_sonuc[k].altSayisi = int(m_sonuc.size());
        }
        return m_sonuc;
    }

private:
    void yeniSayfa()
    {
        if (m_acik)
            sayfayiKapat();
        m_sayfa = EkranSayfasi{};
        m_sayfa.bolum = m_bolum.sira;
        m_sayfa.basiliSira = m_basiliSira;
        m_sayfa.basiliSayisi = int(m_bolum.sayfalar.size());
        m_sayfa.basiliNo = m_bolum.sayfalar[m_basiliSira].no;
        m_parcaEtkinleri.clear();
        m_siirCizgisi = -1;
        m_alinti = -1;
        m_alintiOgesi = -1;
        m_y = 0;
        m_bos = true;
        m_basVar = false;
        m_acik = true;
    }

    // Etiket ve (metinde yoksa) başlık ile çizgisi. Başlık yaprağa sığmazsa satır sınırında sonraki yapraklara bölünür;
    // çizgi son satırıyla kalır.
    void ustuKoy(qreal H)
    {
        if (!m_ust)
            return;
        // Bölümün ilk yaprağı: üst başlık gizlenir (Okuma.qml). Eklenen kitapta etiket yok (BolumUstu::etiket boş);
        // başlık metindeyse ek yazı da yok, yaprak yine bölüm başıdır.
        m_sayfa.bolumBasi = true;
        if (m_ust->etiket) {
            ekMetinKoy(*m_ust->etiket, false);
            m_basVar = true;
            m_y += etiketAlt;
        }
        if (!m_ust->baslik)
            return;
        const Duzen& baslik = *m_ust->baslik;
        const QList<QRectF>& satirlar = baslik.bilgi->satirlar;
        for (int k = 0; k < satirlar.size(); ++k) {
            const qreal cizgi = k + 1 == satirlar.size() ? baslikCizgiUst + baslikCizgiKalin : 0;
            if (k > 0 && m_y + satirlar[k].height() + cizgi > H)
                yeniSayfa();
            notYerleriniKoy(*baslik.bilgi, k, 0);   // bölüm notunun 📓'ü (P42)
            ekSatirKoy(baslik.duzen, satirlar[k], k, false);
            m_basVar = true;
        }
        baslikCizgisiKoy();
        m_y += baslikAlt;
    }

    void baslikCizgisiKoy()
    {
        m_y += baslikCizgiUst;
        m_sayfa.susler << SusKutusu{SusKutusu::BaslikCizgisi, QRectF(0, m_y, baslikCizgiEn, baslikCizgiKalin)};
        m_y += baslikCizgiKalin;
    }

    const ListeBasligi& listeBasligi(const Oge& o) const { return o.bolumunNotlari ? m_bolumunDipnotlariBasligi : m_dipnotBasligi; }

    void dipnotBasligiKoy(const Duzen& baslik)
    {
        m_sayfa.susler << SusKutusu{SusKutusu::DipnotCizgisi, QRectF(0, m_y, m_a.kutu.width(), listeCizgiKalin)};
        m_y += listeCizgiKalin + listeCizgiAlt;
        ekMetinKoy(baslik, false);
        m_y += listeBaslikAlt;
    }

    // Tek parça ofsetsiz düzen m_y'de; dizgi kutusu düzenin satırları.
    void ekMetinKoy(const Duzen& d, bool dipnot)
    {
        EkMetin m{d.duzen, QPointF(0, m_y)};
        m.dipnot = dipnot;
        m.ust = m_y;
        m.alt = m_y + d.yukseklik();
        m_sayfa.ekMetinler << m;
        m_y = m.alt;
    }

    // Kart önceki yaprakta başladı, bu yaprak onun ortasıyla açılıyor: "<kartın ilk hücresi> (sürüyor)" (ofsetsiz, kart
    // etiketi yazısıyla), altında kartlar arası aralık (sütun adlarından ayrılsın). Yaprak boş sayılır.
    void kartSurenKoy(const Oge& o)
    {
        if (!o.kartSuren || !m_bos)
            return;
        ekMetinKoy(*o.kartSuren, false);
        m_y += kartArasi * m_a.punto;
    }

    // Liste önceki yaprakta başladı, bu yaprak onunla açılıyor: üstte çizgi ve "… (sürüyor)" (ofsetsiz). Yaprak
    // boş sayılır: ilk not satırı sığmasa da buraya konur.
    void surenBasligiKoy()
    {
        dipnotBasligiKoy(m_liste->suren);
    }

    // Ofsetsiz düzenin k. satırı m_y'de (kutu: satırın düzendeki kutusu); aynı düzenin bu yapraktaki son satırına bitişikse
    // onun EkMetin'i uzar.
    void ekSatirKoy(const std::shared_ptr<const QTextLayout>& duzen, const QRectF& kutu, int k, bool dipnot)
    {
        bool uzadi = false;
        for (auto it = m_sayfa.ekMetinler.rbegin(); it != m_sayfa.ekMetinler.rend(); ++it) {
            if (it->duzen != duzen)
                continue;
            uzadi = it->satirSayisi >= 0 && it->ilkSatir + it->satirSayisi == k;
            it->satirSayisi += uzadi;
            if (uzadi)
                it->alt = m_y + kutu.height();
            break;
        }
        if (!uzadi)
            m_sayfa.ekMetinler << EkMetin{duzen, QPointF(0, m_y - kutu.top()), k, 1, dipnot, m_y, m_y + kutu.height()};
        m_y += kutu.height();
    }

    // Satırın hapları, sayfa koordinatlarında (düzen x'te başlar). Kutunun üstü tam piksele oturur (satırdan taşmıyorsa).
    void haplariKoy(const DuzenBilgisi& bilgi, int k, qreal x)
    {
        const QRectF& satir = bilgi.satirlar[k];
        for (Hap h : bilgi.haplar) {
            if (h.satir != k)
                continue;
            const qreal ust = h.kutu.top() + m_y - satir.top();
            qreal kay = qRound(ust) - ust;
            if (ust + kay < m_y || ust + kay + h.kutu.height() > m_y + satir.height())
                kay = 0;
            h.kutu.translate(x, m_y - satir.top() + kay);
            h.konum += QPointF(x, m_y - satir.top() + kay);
            m_sayfa.haplar << h;
        }
    }

    // Satırın not işaretleri (haplariKoy gibi).
    void notYerleriniKoy(const DuzenBilgisi& bilgi, int k, qreal x)
    {
        const QRectF& satir = bilgi.satirlar[k];
        for (NotYeri n : bilgi.notYerleri) {
            if (n.satir != k)
                continue;
            const qreal ust = n.kutu.top() + m_y - satir.top();
            qreal kay = qRound(ust) - ust;
            if (ust + kay < m_y || ust + kay + n.kutu.height() > m_y + satir.height())
                kay = 0;
            n.kutu.translate(x, m_y - satir.top() + kay);
            m_sayfa.notYerleri << n;
        }
    }

    // Alıntı satırının çizgisi: aynı bloğun önceki satırına ya da bitişik alıntı bloğuna ekliyse uzar, değilse yeni çizgi.
    void alintiCizgisiKoy(qsizetype ogeSirasi, const Oge& o, int k, qreal yuk)
    {
        const qreal x = *o.alintiX;
        if (m_alinti >= 0 && (k > 0 || m_alintiOgesi == ogeSirasi - 1) && m_sayfa.cizgiler[m_alinti].cizgi.x1() == x) {
            m_sayfa.cizgiler[m_alinti].cizgi.setP2(QPointF(x, m_y + yuk));
        } else {
            m_alinti = m_sayfa.cizgiler.size();
            m_sayfa.cizgiler << SusCizgisi{QLineF(x, m_y, x, m_y + yuk), alintiCizgiKalin};
        }
        m_alintiOgesi = ogeSirasi;
    }

    // Izgara tablonun k. satır grubu m_y'de (tam piksele aşağı yuvarlanır: çizgiler keskin; yukarıdaki boşluk ≥ 0 kalır).
    // Hücreler okuma sırasıyla parça olur; her tablo satırı tek SatirYeri. Çizgiler yaprak kapanınca ya da başka öğe
    // gelince bu yaprağa düşen satırların tamamı için bir kez kurulur (tabloCizgileriniKoy).
    void izgaraGrubuKoy(const Oge& o, int k)
    {
        const IzgaraVerisi& v = *o.izgara;
        const tablo::Izgara& g = v.izgara;
        const int bas = k == 0 ? 0 : g.grupSonlari[k - 1], son = g.grupSonlari[k];
        const qreal dx = std::round((m_a.kutu.width() - g.genislik()) / 2);   // kutudan dar tablo ortalı (altyazısı gibi)
        if (k > 0 && m_bos && v.baslikSonu > 0)
            izgaraBasligiKopyala(v, dx);
        const qreal dy = std::floor(m_y + 1e-6) - g.satirlar[bas];
        if (m_tablo && m_tablo->oge == &o && m_tablo->son == bas && m_tablo->dy == dy) {
            m_tablo->son = son;
        } else {
            tabloCizgileriniKoy();
            m_tablo = TabloParcasi{&o, bas, son, dx, dy};
        }
        for (const tablo::IzgaraHucresi& c : g.hucreler) {
            if (c.satir < bas || c.satir >= son)
                continue;
            if (c.baslik)
                m_sayfa.dolgular << c.kutu.translated(dx, dy);
            const std::optional<Duzen>& d = v.duzenler[c.sira];
            if (!d)
                continue;
            const QPointF konum = c.yazi.topLeft() + QPointF(dx, dy);
            m_sayfa.parcalar << SatirParcasi{d->duzen, 0, d->duzen->lineCount(), konum, d->bilgi};
            m_parcaEtkinleri << &v.etkinler[c.sira];
            for (Hap h : d->bilgi->haplar) {
                h.kutu.translate(konum);
                h.konum += konum;
                m_sayfa.haplar << h;
            }
            for (NotYeri n : d->bilgi->notYerleri) {
                n.kutu.translate(konum);
                m_sayfa.notYerleri << n;
            }
        }
        for (int r = bas; r < son; ++r) {   // satırın ilk hamı: o satırda başlayan ilk yazılı hücre
            for (const tablo::IzgaraHucresi& c : g.hucreler) {
                if (c.satir == r && v.duzenler[c.sira]) {
                    m_sayfa.satirYerleri << SatirYeri{g.satirlar[r] + dy, g.satirlar[r + 1] + dy, v.duzenler[c.sira]->bilgi->ofsetler.first()};
                    break;
                }
            }
        }
        m_y = g.satirlar[son] + dy;
        m_bos = false;
    }

    // Süren ızgaranın yaprağı başlık satırlarının ofsetsiz kopyasıyla açılır: hücre yazıları EkMetin, dolgular ve
    // çizgiler; parçalara, satır yerlerine ve etkinlere girmez. Alt çizgisi yok: süren parçanın üst çizgisi onun yerinde.
    void izgaraBasligiKopyala(const IzgaraVerisi& v, qreal dx)
    {
        const tablo::Izgara& g = v.izgara;
        const qreal dy = std::floor(m_y + 1e-6) - g.satirlar[0];
        for (const tablo::IzgaraHucresi& c : g.hucreler) {
            if (c.satir >= v.baslikSonu)
                continue;
            m_sayfa.dolgular << c.kutu.translated(dx, dy);
            if (const std::optional<Duzen>& d = v.duzenler[c.sira]) {
                const QPointF konum = c.yazi.topLeft() + QPointF(dx, dy);
                m_sayfa.ekMetinler << EkMetin{d->duzen, konum, 0, -1, false, konum.y(), konum.y() + d->yukseklik()};
            }
        }
        const qreal alt = g.satirlar[v.baslikSonu] - 0.5;
        for (SusCizgisi c : tablo::izgaraCizgileri(g, 0, v.baslikSonu)) {
            if (c.cizgi.y1() == alt && c.cizgi.y2() == alt)
                continue;
            c.cizgi.translate(dx, dy);
            m_sayfa.cizgiler << c;
        }
        m_y = g.satirlar[v.baslikSonu] + dy;
    }

    // Sütun şeridinin k. satırı: hücreler parça (konum.x > 0), "·" süs yazısı, satır başına tek SatirYeri.
    void seritSatiriKoy(const Oge& o, int k)
    {
        const SeritVerisi& v = *o.serit;
        const qreal yuk = o.bilgi->satirlar[k].height();
        bool ilk = true;
        for (const SeritVerisi::Hucre& c : v.hucreler) {
            if (c.satir != k)
                continue;
            const QPointF konum = c.konum + QPointF(0, m_y);
            m_sayfa.parcalar << SatirParcasi{c.duzen.duzen, 0, c.duzen.duzen->lineCount(), konum, c.duzen.bilgi};
            m_parcaEtkinleri << &c.etkinler;
            for (Hap h : c.duzen.bilgi->haplar) {
                h.kutu.translate(konum);
                h.konum += konum;
                m_sayfa.haplar << h;
            }
            for (NotYeri n : c.duzen.bilgi->notYerleri) {
                n.kutu.translate(konum);
                m_sayfa.notYerleri << n;
            }
            if (ilk)
                m_sayfa.satirYerleri << SatirYeri{m_y, m_y + yuk, c.duzen.bilgi->ofsetler.first()};
            ilk = false;
        }
        for (const auto& [satir, y] : v.ayraclar) {
            if (satir != k)
                continue;
            SusYazisi a = y;
            a.konum.ry() += m_y;
            m_sayfa.susYazilari << a;
        }
        m_y += yuk;
        m_bos = false;
    }

    void tabloCizgileriniKoy()
    {
        if (!m_tablo)
            return;
        for (SusCizgisi c : tablo::izgaraCizgileri(m_tablo->oge->izgara->izgara, m_tablo->bas, m_tablo->son)) {
            c.cizgi.translate(m_tablo->dx, m_tablo->dy);
            m_sayfa.cizgiler << c;
        }
        m_tablo.reset();
    }

    // Şiir satırının sol çizgisi: aynı bloğun önceki satırına ya da bitişik dizeye ekliyse uzar, değilse yeni çizgi.
    void siirCizgisiKoy(const Oge& o, int k, qreal yuk)
    {
        if ((k > 0 || o.oncekiyleAra) && m_siirCizgisi >= 0) {
            m_sayfa.susler[m_siirCizgisi].kutu.setBottom(m_y + yuk);
        } else {
            m_siirCizgisi = m_sayfa.susler.size();
            m_sayfa.susler << SusKutusu{SusKutusu::SiirCizgisi, QRectF(0, m_y, siirCizgiKalin, yuk)};
        }
    }

    void yerlestir(qsizetype ogeSirasi, const Oge& o, int k)
    {
        if (m_tablo && m_tablo->oge != &o)
            tabloCizgileriniKoy();
        const QRectF& kutu = o.bilgi->satirlar[k];
        switch (o.tur) {
        case OgeTuru::Metin:
            break;
        case OgeTuru::Resim: {
            ResimYeri r = *o.resim;
            r.kutu.translate(0, m_y);
            m_sayfa.resimler << r;
            m_y += kutu.height();
            m_bos = false;
            return;
        }
        case OgeTuru::Isaret: {
            for (const std::optional<SusYazisi>& sus : {o.sus, o.denetimYazisi})
                if (sus) {
                    SusYazisi y = *sus;
                    y.konum.ry() += m_y;
                    m_sayfa.susYazilari << y;
                }
            if (o.asil) {
                AsilIsareti a = *o.asil;
                a.kutu.translate(0, m_y);
                m_sayfa.asilIsaretleri << a;
            }
            m_y += kutu.height();
            m_bos = false;
            return;
        }
        case OgeTuru::Izgara:
            izgaraGrubuKoy(o, k);
            return;
        case OgeTuru::Serit:
            seritSatiriKoy(o, k);
            return;
        }
        if (k == 0 && o.isaret)
            m_sayfa.susYazilari << SusYazisi{QPointF(o.isaretYeri.x(), m_y - kutu.top() + o.isaretYeri.y()), o.isaret, false};
        if (o.alintiX)
            alintiCizgisiKoy(ogeSirasi, o, k, kutu.height());
        if (o.siirCizgisi)
            siirCizgisiKoy(o, k, kutu.height());
        if (k == 0 && o.numara)
            m_sayfa.ekMetinler << EkMetin{o.numara->duzen, o.numara->konum + QPointF(0, m_y), 0, -1, false, m_y,
                                          m_y + kutu.height()};
        if (o.ofsetsiz) {   // isabete, seçime ve satır yerlerine girmez
            ekSatirKoy(o.duzen, kutu, k, true);
            m_bos = false;
            return;
        }
        haplariKoy(*o.bilgi, k, o.x);
        notYerleriniKoy(*o.bilgi, k, o.x);
        if (!m_sayfa.parcalar.isEmpty() && m_sayfa.parcalar.last().duzen == o.duzen
            && m_sayfa.parcalar.last().ilkSatir + m_sayfa.parcalar.last().satirSayisi == k) {
            ++m_sayfa.parcalar.last().satirSayisi;
        } else {
            m_sayfa.parcalar << SatirParcasi{o.duzen, k, 1, QPointF(o.x, m_y - kutu.top()), o.bilgi};
            m_parcaEtkinleri << &o.etkinler;
        }
        m_sayfa.satirYerleri << SatirYeri{m_y, m_y + kutu.height(), o.bilgi->ofsetler[o.duzen->lineAt(k).textStart()]};
        m_y += kutu.height();
        m_bos = false;
    }

    void sayfayiKapat()
    {
        m_acik = false;
        tabloCizgileriniKoy();
        if (m_sayfa.parcalar.isEmpty() && m_sayfa.ekMetinler.isEmpty() && m_sayfa.resimler.isEmpty()
            && m_sayfa.susYazilari.isEmpty() && m_sayfa.cizgiler.isEmpty())
            return;
        if (!m_sayfa.parcalar.isEmpty()) {   // metinsiz yaprağın ofsetini diz() verir
            m_sayfa.hamBas = m_sayfa.parcalar.first().hamBas();
            m_sayfa.hamSon = m_sayfa.parcalar.last().hamSon();
        }
        m_sayfa.yukseklik = m_y;
        m_sayfa.ustBaslik = m_basliklar.isEmpty() ? m_bolum.baslik.simplified() : m_basliklar.last().second;
        for (qsizetype i = 0; i < m_sayfa.parcalar.size(); ++i) {
            const SatirParcasi& p = m_sayfa.parcalar[i];
            const int bas = p.hamBas(), son = p.hamSon();
            for (const EtkinAralik& e : *m_parcaEtkinleri[i]) {
                const int b = std::max(e.bas, bas), s = std::min(e.son, son);
                if (b < s)
                    m_sayfa.etkinler << EtkinAralik{b, s, e.tur, e.deger};
            }
        }
        m_sonuc << m_sayfa;
    }

    const DizgiAyarlari& m_a;
    const Bolum& m_bolum;
    int m_basiliSira;
    const QList<Oge>& m_ogeler;
    const std::optional<BolumUstu>& m_ust;
    const ListeBasligi& m_dipnotBasligi;
    const ListeBasligi& m_bolumunDipnotlariBasligi;
    QList<std::pair<int, QString>>& m_basliklar;   // bölüm boyunca süren başlık yığını (derinlik, metin)
    QList<EkranSayfasi> m_sonuc;
    EkranSayfasi m_sayfa;
    QList<const QList<EtkinAralik>*> m_parcaEtkinleri;   // parçanın düzeninin etkin aralıkları (öğenin ya da hücrenin)
    qsizetype m_siirCizgisi = -1;   // yaprağın son şiir çizgisi (susler'deki yeri)
    qsizetype m_alinti = -1;        // yaprağın son alıntı çizgisi (cizgiler'deki yeri)
    qsizetype m_alintiOgesi = -1;   // onun öğesi
    // Yaprağa düşen ızgara satırları [bas, son) ve tablonun yaprakta kaydırılması: çizgileri tabloCizgileriniKoy kurar.
    struct TabloParcasi {
        const Oge* oge = nullptr;
        int bas = 0, son = 0;
        qreal dx = 0, dy = 0;
    };
    std::optional<TabloParcasi> m_tablo;
    qreal m_y = 0;
    bool m_bos = true;
    bool m_basVar = false;   // yaprakta bölümün başı (etiket, başlık) var
    const ListeBasligi* m_liste = nullptr;   // başlamış sayfa altı listesi: yeni yaprak onun "(sürüyor)" başlığıyla açılır
    bool m_acik = false;
};

} // namespace

// --- DuzenBilgisi, SatirParcasi, EkranSayfasi ---

int EkranSayfasi::ustSatirHami(qreal y) const
{
    if (satirYerleri.isEmpty())
        return hamBas;
    // Satır kutusunun üst çeyreği kesilse de satır tam görünür sayılır: orası satır aralığının üst yarısıdır (satır
    // 1.5–2.2 P, yazı kutunun ortasında), yazı değil. Böylece birkaç piksellik kaydırma üst satırı değiştirmez.
    // ust + h/4 ≤ sonrakinin üstü olduğundan sıralı.
    const auto it = std::partition_point(satirYerleri.cbegin(), satirYerleri.cend(),
                                         [y](const SatirYeri& s) { return s.ust + (s.alt - s.ust) / 4 < y; });
    return it == satirYerleri.cend() ? satirYerleri.last().ham : it->ham;
}

std::pair<int, int> EkranSayfasi::gorunenAralik(qreal y, qreal yukseklik) const
{
    int bas = -1;
    for (const SatirYeri& s : satirYerleri) {
        const qreal pay = (s.alt - s.ust) / 4;
        if (s.ust + pay < y)
            continue;
        if (s.alt - pay > y + yukseklik)
            return bas < 0 ? std::pair{s.ham, s.ham} : std::pair{bas, s.ham};
        if (bas < 0)
            bas = s.ham;
    }
    return bas < 0 ? std::pair{hamSon, hamSon} : std::pair{bas, hamSon};
}

qreal EkranSayfasi::hamUstu(int ham) const
{
    if (satirYerleri.isEmpty())
        return 0;
    // Satır ofsetleri y sırasıyla azalmaz (dipnotlar bölüm metninde sayfanın gövdesinden sonra gelir; yalnız görünmez
    // karakterli satırın ofseti sonrakiyle aynı olabilir: o zaman metni taşıyan sonraki satır seçilir).
    const auto it = std::upper_bound(satirYerleri.cbegin(), satirYerleri.cend(), ham,
                                     [](int v, const SatirYeri& s) { return v < s.ham; });
    return it - satirYerleri.cbegin() <= 1 ? 0 : std::prev(it)->ust;
}

int DuzenBilgisi::gorunen(int ham) const
{
    if (ofsetler.isEmpty())
        return 0;
    return int(std::lower_bound(ofsetler.cbegin(), ofsetler.cend() - 1, ham) - ofsetler.cbegin());
}

QRectF SatirParcasi::sinir() const
{
    if (!bilgi || satirSayisi <= 0)
        return {};
    const QRectF ilk = bilgi->satirlar[ilkSatir];
    const QRectF son = bilgi->satirlar[ilkSatir + satirSayisi - 1];
    return QRectF(ilk.topLeft(), son.bottomRight()).translated(konum);
}

int SatirParcasi::hamBas() const
{
    return bilgi->ofsetler[duzen->lineAt(ilkSatir).textStart()];
}

int SatirParcasi::hamSon() const
{
    const QTextLine son = duzen->lineAt(ilkSatir + satirSayisi - 1);
    return bilgi->ofsetler[son.textStart() + son.textLength()];
}

namespace {

// Görünen karakterin satırdaki yatay aralığı [sol, sag) (yön ne olursa olsun soldan sağa).
// - Bağlaç (fi, لل) içindeki karakterler bağlacı paylaşır: sağ kenar sonraki imleç konumunda kesilir.
// - İmleç konumu olmayan karakterler (kümedeki harekeler) ve biçim karakterleri (LRM) genişliksizdir.
// - Ters yönlü satırdaki karşı yönlü karakterde cursorToX iki kenarı aynı verir (ör. RTL Arapça
//   satırdaki üst simge rakam); o zaman karakterin kendi glifinin konumu ve ilerlemesi kullanılır.
std::pair<qreal, qreal> karakterAraligi(const QTextLayout& duzen, const QTextLine& satir, int i)
{
    const qreal a = satir.cursorToX(i, QTextLine::Leading);
    if (!duzen.isValidCursorPosition(i) || duzen.text().at(i).category() == QChar::Other_Format)
        return {a, a};   // kümedeki hareke ya da görünmez yön işareti (LRM)
    qreal b = satir.cursorToX(i, QTextLine::Trailing);
    const int son = satir.textStart() + satir.textLength();
    int j = i + 1;
    while (j < son && !duzen.isValidCursorPosition(j))
        ++j;
    if (j < son) {
        const qreal c = satir.cursorToX(j, QTextLine::Leading);
        if ((c > std::min(a, b) && c < std::max(a, b)))
            b = c;
    }
    if (a == b) {
        qreal sol = 0, sag = 0;
        bool var = false;
        for (const QGlyphRun& r : satir.glyphRuns(i, 1)) {
            const QList<QPointF> konumlar = r.positions();
            const QList<QPointF> ilerleme = r.rawFont().advancesForGlyphIndexes(r.glyphIndexes(), QRawFont::UseDesignMetrics);
            for (qsizetype g = 0; g < konumlar.size() && g < ilerleme.size(); ++g) {
                const qreal x1 = konumlar[g].x(), x2 = x1 + ilerleme[g].x();
                sol = var ? std::min({sol, x1, x2}) : std::min(x1, x2);
                sag = var ? std::max({sag, x1, x2}) : std::max(x1, x2);
                var = true;
            }
        }
        if (var)
            return {sol, sag};
    }
    return {std::min(a, b), std::max(a, b)};
}

// Hapın satırda tuttuğu yer: kutusu ve dış boşluğu.
QRectF hapYeri(const Hap& h)
{
    return h.kutu.adjusted(-hapDis, 0, hapDis, 0);
}

} // namespace

std::optional<int> EkranSayfasi::hamKonum(QPointF nokta) const
{
    for (const SatirParcasi& p : parcalar) {
        for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
            const QRectF kutu = p.bilgi->satirlar[k].translated(p.konum);
            if (nokta.y() < kutu.top() || nokta.y() >= kutu.bottom())
                continue;
            for (const Hap& h : p.bilgi->haplar)
                if (h.satir == k && hapYeri(h).contains(QPointF(nokta.x() - p.konum.x(), h.kutu.center().y())))
                    return h.bas;
            const QTextLine satir = p.duzen->lineAt(k);
            const QRectF yazi = satir.naturalTextRect().translated(p.konum);
            if (nokta.x() < yazi.left() || nokta.x() >= yazi.right())
                break;   // aynı y'de başka parça olabilir (ızgara tablonun öteki hücreleri)
            // Noktayı içeren en dar karakter; yoksa en yakın (genişliksizler yalnız başka yoksa).
            const qreal x = nokta.x() - p.konum.x();
            int enIyi = -1;
            qreal enAzUzaklik = 0, enAzGenislik = 0;
            for (int i = satir.textStart(); i < satir.textStart() + satir.textLength(); ++i) {
                const auto [sol, sag] = karakterAraligi(*p.duzen, satir, i);
                const qreal genislik = sag > sol ? sag - sol : std::numeric_limits<qreal>::max();
                const qreal uzaklik = x < sol ? sol - x : x >= sag ? x - sag : 0;
                if (enIyi < 0 || uzaklik < enAzUzaklik || (uzaklik == enAzUzaklik && genislik < enAzGenislik)) {
                    enIyi = i;
                    enAzUzaklik = uzaklik;
                    enAzGenislik = genislik;
                }
            }
            if (enIyi < 0)
                return std::nullopt;
            return p.bilgi->ofsetler[enIyi];
        }
    }
    return std::nullopt;
}

QList<QRectF> EkranSayfasi::araliginDikdortgenleri(int bas, int son, QList<qreal>* tabanlar) const
{
    QList<QRectF> sonuc;
    if (bas >= son)
        return sonuc;
    for (const SatirParcasi& p : parcalar) {
        int a = p.bilgi->gorunen(bas), b = p.bilgi->gorunen(son);
        for (const Hap& h : p.bilgi->haplar) {   // hap bölünmez: ayracına düşen aralık da bütün hapı kapsar
            if (bas < h.son && h.bas < son) {
                a = std::min(a, h.ilk);
                b = std::max(b, h.ilk + h.adet);
            }
        }
        if (a >= b)
            continue;
        for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
            const QTextLine satir = p.duzen->lineAt(k);
            const int sb = std::max(a, satir.textStart());
            const int ss = std::min(b, satir.textStart() + satir.textLength());
            if (sb >= ss)
                continue;
            qreal sol = 0, sag = 0;
            bool var = false;
            const QString& metin = p.duzen->text();
            for (int i = sb; i < ss; ++i) {
                if (metin[i].category() == QChar::Other_Format)
                    continue;   // yumuşak tire, LRM: satır sonundaki tirenin satırı ayrı dikdörtgen vermez
                auto [x1, x2] = karakterAraligi(*p.duzen, satir, i);
                for (const Hap& h : p.bilgi->haplar) {
                    if (h.ilk <= i && i < h.ilk + h.adet) {
                        x1 = hapYeri(h).left();
                        x2 = hapYeri(h).right();
                    }
                }
                sol = var ? std::min(sol, x1) : x1;
                sag = var ? std::max(sag, x2) : x2;
                var = true;
            }
            if (!var)
                continue;
            const QRectF kutu = p.bilgi->satirlar[k];
            sonuc << QRectF(sol, kutu.top(), sag - sol, kutu.height()).translated(p.konum);
            if (tabanlar)
                *tabanlar << p.konum.y() + satir.y() + satir.ascent();
        }
    }
    return sonuc;
}

QList<QLineF> EkranSayfasi::altCizgiler(int bas, int son) const
{
    QList<QLineF> sonuc;
    for (const SatirParcasi& p : parcalar) {
        const QList<int>& ofsetler = p.bilgi->ofsetler;
        if (ofsetler.last() <= bas || ofsetler.first() >= son)
            continue;
        const QString& metin = p.duzen->text();
        const int a = p.bilgi->gorunen(bas), b = p.bilgi->gorunen(son);
        for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
            const QTextLine satir = p.duzen->lineAt(k);
            int sb = std::max(a, satir.textStart());
            int ss = std::min(b, satir.textStart() + satir.textLength());
            const auto gorunmez = [&](int i) { return metin[i].category() == QChar::Other_Format || metin[i].isSpace(); };
            while (sb < ss && gorunmez(sb))
                ++sb;
            while (sb < ss && gorunmez(ss - 1))
                --ss;
            if (sb >= ss)
                continue;
            // Sözcük tek yönlüdür: iki ucu yeter (araliginDikdortgenleri gibi karakter karakter gidilmez).
            const qreal x1 = satir.cursorToX(sb);
            qreal x2 = satir.cursorToX(ss - 1, QTextLine::Trailing);
            if (ss < satir.textStart() + satir.textLength()) {   // aralık bağlacın (fi) ortasında bitiyorsa orada kesilir
                const qreal c = satir.cursorToX(ss);
                if (c > std::min(x1, x2) && c < std::max(x1, x2))
                    x2 = c;
            }
            const qreal y = qRound(p.konum.y() + satir.y() + satir.ascent() + p.bilgi->inis);
            sonuc << QLineF(p.konum.x() + std::min(x1, x2), y, p.konum.x() + std::max(x1, x2), y);
        }
    }
    return sonuc;
}

// --- Dizgici ---

Dizgici::Dizgici(DizgiAyarlari ayarlar) : m_ayar(std::move(ayarlar)) {}

namespace {

// Pırlanta'da işaretlerin başka basılı sayfadaki notları (Karar O10). Kaynakta bölümün notları son sayfalardadır; site
// notu işaretin sayfasının altında da gösterir. Not, dipnot penceresiyle aynı çözücüden gelir (notBul).
struct NotKopyalari {
    struct Not {
        QString numara;              // işaretin sayısı
        QList<Blok> bloklar;         // notun blokları (notBloklari), bölüm sırasıyla
    };
    QList<QList<Not>> sayfalar;      // basılı sayfa başına, işaret sırasıyla; her not sayfada bir kez
    QSet<const Blok*> kopyalanan;    // kopyası başka sayfada gösterilen bloklar
};

// Hedefi bulunmayan ya da işaretle aynı basılı sayfada başlayan not kopyalanmaz. Devam dilimleri sonraki basılı
// sayfalarda da olabilir (not sayfa sonunda bölünmüş); işaretin sayfasına gelince durur (orada zaten dizilir). Başka
// bölümdeki not (Bolum::disNotlar) bu bölümün hiçbir sayfasında dizilmez: hep kopyalanır.
NotKopyalari notKopyalari(const Bolum& bolum)
{
    NotKopyalari n;
    n.sayfalar.resize(bolum.sayfalar.size());
    const NotDizini dizin(bolum);              // notBul her işarette blokları taramasın
    QHash<const Blok*, qsizetype> sayfasi;   // bölümün bloğu → basılı sayfası
    for (qsizetype si = 0; si < bolum.sayfalar.size(); ++si)
        for (const Blok& b : bolum.sayfalar[si].bloklar)
            sayfasi.insert(&b, si);
    for (qsizetype si = 0; si < bolum.sayfalar.size(); ++si) {
        QSet<QString> gorulen;
        for (const Blok& b : bolum.sayfalar[si].bloklar) {
            b.herAkis([&](const QList<Parca>& akis) {   // tabloda hücre hücre
                for (const Parca& p : akis) {
                    // Bağlantının boşluk metin düğümü hap olmaz (gorunenMetin): numarası onunla alınmaz.
                    if (p.tur != ParcaTuru::DipnotIsareti || p.numara || p.hedef.isEmpty() || gorulen.contains(p.hedef)
                        || hapMetni(p.metin).isEmpty())
                        continue;
                    const QList<NotDilimi> dilimler = notBul(dizin, int(si), p.hedef);
                    if (dilimler.isEmpty() || sayfasi.value(dilimler.first().blok, -1) == si)
                        continue;
                    gorulen.insert(p.hedef);
                    QList<NotDilimi> kopya;   // işaretin sayfasına gelince durur
                    for (const NotDilimi& d : dilimler) {
                        if (sayfasi.value(d.blok, -1) == si)
                            break;
                        kopya << d;
                        n.kopyalanan.insert(d.blok);
                    }
                    NotKopyalari::Not not_{hapMetni(p.metin), notBloklari(kopya)};
                    n.sayfalar[si] << std::move(not_);
                }
            });
        }
    }
    return n;
}

// Risale'de notun numarası: onu gösteren ilk işaretin sayısı; işareti yoksa listedeki sırası.
QString notNumarasi(const Sayfa& sayfa, qsizetype n)
{
    const QString& kimlik = sayfa.dipnotlar[n].kimlik;
    if (!kimlik.isEmpty())
        for (const Blok& b : sayfa.bloklar)   // tabloda hücrelerde
            if (const Parca* p = b.parcaBul([&](const Parca& x) { return x.tur == ParcaTuru::DipnotIsareti && x.hedef == kimlik; }))
                return hapMetni(p->metin);
    return QString::number(n + 1);
}

} // namespace

quint64 Dizgici::dizmeSayaci()
{
    return dizmeSayisi;
}

quint64 Dizgici::toplamDizmeSayaci()
{
    return toplamDizmeSayisi.load(std::memory_order_relaxed);
}

QList<EkranSayfasi> Dizgici::diz(const Bolum& bolum, Bicim bicim, const std::function<bool()>& iptal,
                                 const QList<int>& notNoktalari) const
{
    ++dizmeSayisi;
    toplamDizmeSayisi.fetch_add(1, std::memory_order_relaxed);
    const Kurucu kurucu(m_ayar, bicim, bolum.arapcaAgirlikli, notNoktalari);
    const ListeBasligi dipnotBasligi = kurucu.listeBasligi(QStringLiteral("Dipnotlar"));
    const ListeBasligi bolumunDipnotlariBasligi = kurucu.listeBasligi(QStringLiteral("Bölümün dipnotları"));
    const NotKopyalari kopyalar = bicim == Bicim::Pirlanta ? notKopyalari(bolum) : NotKopyalari{};
    Blok dipnotOrnegi;   // kopyalar arasında: önceki blok Dipnot (aralık notAra)
    dipnotOrnegi.tur = BlokTuru::Dipnot;
    QList<EkranSayfasi> sonuc;
    QList<std::pair<int, QString>> basliklar;
    bool baslikNotuKondu = false;
    for (qsizetype si = 0; si < bolum.sayfalar.size(); ++si) {
        if (iptal && iptal())
            return {};
        const Sayfa& sayfa = bolum.sayfalar[si];
        QList<Oge> ogeler;
        const Blok* onceki = nullptr;
        const bool ilkSayfa = sonuc.isEmpty();
        bool baslikMetinde = false;
        // Sayfanın sonundaki kesintisiz Dipnot blokları listeye girer; ardından metin gelen yerinde kalır. Listedeki bir not
        // başka sayfanın altında da gösterildiyse başlık "Bölümün dipnotları"dır.
        qsizetype liste = sayfa.bloklar.size();
        for (qsizetype i = liste - 1; i >= 0 && (sayfa.bloklar[i].tur == BlokTuru::Dipnot || !gorunurMu(sayfa.bloklar[i])); --i)
            liste = i;
        bool bolumunNotlari = false;
        for (qsizetype i = liste; i < sayfa.bloklar.size() && !bolumunNotlari; ++i)
            bolumunNotlari = kopyalar.kopyalanan.contains(&sayfa.bloklar[i]);
        for (qsizetype i = 0; i < sayfa.bloklar.size(); ++i) {
            const Blok& b = sayfa.bloklar[i];
            if (i == liste)
                onceki = nullptr;
            if (b.tur == BlokTuru::Tablo) {   // eklenen kitap: ızgara ya da kartın hücreleri
                const QList<Oge> t = kurucu.tabloOgeleri(b);
                if (!t.isEmpty()) {
                    ogeler << t;
                    onceki = &b;
                }
                continue;
            }
            const bool baslik = ilkSayfa && ogeler.isEmpty() && kurucu.bolumunBasligi(b, bolum.baslik);
            // Bölüm notunun 📓'ü (P42): metindeki başlıkta; başlık hiç yazılmıyorsa bölümün ilk yazılı bloğunda.
            const bool baslikNotu = !baslikNotuKondu && kurucu.baslikNotu()
                                    && (baslik || (ilkSayfa && !kurucu.baslikYazilir(bolum)));
            if (auto o = kurucu.oge(b, onceki, baslik, {}, baslikNotu ? quint8(Noktalar | Baslik) : quint8(Noktalar))) {
                baslikNotuKondu = baslikNotuKondu
                                  || (o->bilgi && std::any_of(o->bilgi->notYerleri.cbegin(), o->bilgi->notYerleri.cend(),
                                                              [](const NotYeri& n) { return n.ofset == BASLIK_NOTU; }));
                o->listeBasi = i >= liste && !onceki;
                o->bolumunNotlari = o->listeBasi && bolumunNotlari;
                ogeler << std::move(*o);
                onceki = &b;
                baslikMetinde = baslikMetinde || baslik;
            }
        }
        if (liste == sayfa.bloklar.size())
            onceki = nullptr;
        for (qsizetype n = 0; n < sayfa.dipnotlar.size(); ++n) {
            const Blok& b = sayfa.dipnotlar[n];
            if (auto o = kurucu.oge(b, onceki, false, notNumarasi(sayfa, n))) {
                o->listeBasi = !onceki;
                ogeler << std::move(*o);
                onceki = &b;
            }
        }
        // Başka sayfadaki notların kopyaları en sonda, ayrı "Dipnotlar" listesinde: ofsetli satırlar kopyasız dizgideki
        // yerlerinde kalır.
        bool kopyaVar = false;
        for (const NotKopyalari::Not& n : kopyalar.sayfalar.value(si)) {
            for (qsizetype j = 0; j < n.bloklar.size(); ++j) {
                if (auto o = kurucu.notKopyasi(n.bloklar[j], kopyaVar ? &dipnotOrnegi : nullptr, j == 0 ? n.numara : QString())) {
                    o->listeBasi = !kopyaVar;
                    ogeler << std::move(*o);
                    kopyaVar = true;
                }
            }
        }
        if (ogeler.isEmpty())
            continue;   // boş basılı sayfa ekran sayfası vermez (hamBas kesin artan kalır)
        const std::optional<BolumUstu> ust = ilkSayfa ? kurucu.bolumUstu(bolum, baslikMetinde) : std::nullopt;
        sonuc << Sayfalayici(m_ayar, bolum, int(si), ogeler, basliklar, ust, dipnotBasligi, bolumunDipnotlariBasligi).bol();
    }
    // Metni olmayan yaprak (taşan ofsetsiz not listesi, kısa kutuda bölünen bölüm başlığı) ofset almaz: [hamBas, hamSon)
    // boştur, hamBas önceki yaprağın sonu (bölüm başındaysa ilk metinli yaprağın başı). sayfaBul eşitlikte sonrakini
    // verdiğinden bir ofset her zaman metinli yaprağına gider; metinli yapraklarda hamBas kesin artar.
    for (qsizetype n = 0; n < sonuc.size(); ++n) {
        EkranSayfasi& e = sonuc[n];
        if (!e.parcalar.isEmpty())
            continue;
        if (n > 0) {
            e.hamBas = sonuc[n - 1].hamSon;
        } else {
            const auto metinli = std::find_if(sonuc.cbegin(), sonuc.cend(), [](const EkranSayfasi& x) { return !x.parcalar.isEmpty(); });
            e.hamBas = metinli == sonuc.cend() ? 0 : metinli->hamBas;
        }
        e.hamSon = e.hamBas;
    }
    if (sonuc.isEmpty()) {
        EkranSayfasi bos;
        bos.bolum = bolum.sira;
        bos.basiliSayisi = int(bolum.sayfalar.size());
        bos.basiliNo = bolum.sayfalar.isEmpty() ? std::nullopt : bolum.sayfalar.first().no;
        bos.hamSon = int(bolum.metin.size());
        bos.ustBaslik = bolum.baslik.simplified();
        sonuc << bos;
    }
    return sonuc;
}

QString dizgiIsaretleriSil(QString metin)
{
    for (const char16_t c : {yumusakTire, soldanSagaIsareti, sozcukBaglayici})
        metin.remove(QChar(c));
    return metin.replace(QChar(satirAyirici), u' ');
}

QString hapMetni(const QString& isaret)
{
    QString t;
    for (const QChar c : isaret)
        if (!ic::kotlinBosluk(c) && !QStringLiteral("[]().").contains(c))
            t += c;
    return t;
}

bool arapcaKarakteri(QChar c)
{
    return arapcaMi(c);
}

QString mushafliHtml(const QString& metin, qreal govdePuntosu)
{
    const QString acilis = QStringLiteral("<span style=\"font-family:'%1'; font-size:%2px\">")
                               .arg(YaziTipleri::arapcaAilesi())
                               .arg(qRound(govdePuntosu * 1.3));
    QString sonuc;
    const qsizetype n = metin.size();
    for (qsizetype i = 0; i < n;) {
        if (!arapcaMi(metin[i])) {
            qsizetype j = i;
            while (j < n && !arapcaMi(metin[j]))
                ++j;
            sonuc += metin.mid(i, j - i).toHtmlEscaped();
            i = j;
            continue;
        }
        // Arapça koşu: Arapça karakterler ve aralarındaki boşluk/işaret (hareke, ZWNJ) birlikte; sonu son Arapça
        // karakter ya da ona bağlı işaret.
        qsizetype son = i, j = i;
        while (j < n && (arapcaMi(metin[j]) || metin[j].isMark() || metin[j] == u' ' || metin[j].unicode() == 0x200C
                         || metin[j].unicode() == 0x200D)) {
            if (arapcaMi(metin[j]) || metin[j].isMark())
                son = j;
            ++j;
        }
        sonuc += acilis + metin.mid(i, son + 1 - i).toHtmlEscaped() + QStringLiteral("</span>");
        i = son + 1;
    }
    return sonuc;
}

QString sayfaAlintisi(const EkranSayfasi& s, const Bolum& bolum)
{
    // İlk parça bir başlık bloğunun başı mı (eskiden "≤ 80 karakterlik ilk parça" sayılıyordu: tablo hücresini de atıyordu).
    const auto baslikMi = [&](const SatirParcasi& p) {
        if (p.ilkSatir != 0 || s.basiliSira < 0 || s.basiliSira >= bolum.sayfalar.size())
            return false;
        const int bas = p.hamBas();
        for (const Blok& b : bolum.sayfalar[s.basiliSira].bloklar)
            if (b.tur == BlokTuru::Baslik && b.bas() <= bas && bas < b.son())   // baştaki daraltılan boşluk (N1)
                return true;
        return false;
    };
    QStringList parcalar;
    for (int i = 0; i < s.parcalar.size(); ++i) {
        const SatirParcasi& p = s.parcalar[i];
        const QString t = p.duzen->text();
        const QTextLine ilk = p.duzen->lineAt(p.ilkSatir);
        const QTextLine son = p.duzen->lineAt(p.ilkSatir + p.satirSayisi - 1);
        const QString parca = t.mid(ilk.textStart(), son.textStart() + son.textLength() - ilk.textStart());
        if (i == 0 && s.parcalar.size() > 1 && baslikMi(p))
            continue;
        parcalar << parca;
        if (parcalar.join(u' ').size() > 400)
            break;
    }
    QString a = dizgiIsaretleriSil(parcalar.join(u' ')).simplified();
    if (a.size() > 200) {
        int kes = int(a.lastIndexOf(u' ', 199));
        if (kes < 120)
            kes = 199;
        a = a.left(kes).trimmed() + QChar(0x2026);
    }
    return a;
}

int sayfaBul(const QList<EkranSayfasi>& sayfalar, int ham)
{
    if (sayfalar.isEmpty())
        return -1;
    const auto it = std::upper_bound(sayfalar.cbegin(), sayfalar.cend(), ham,
                                     [](int h, const EkranSayfasi& s) { return h < s.hamBas; });
    return it == sayfalar.cbegin() ? 0 : int(it - sayfalar.cbegin()) - 1;
}

} // namespace kelam
