#pragma once

// HerkulCorpus.kt aktarımı: paketlenmiş Herkul JSON'unu (herkul/corpus/) kitaplara, bölümlere,
// sayfalara ve parçalara okur. Bölüm bölme ve bölüm metni Android'dekiyle birebir aynıdır,
// çünkü kayıtlı konumlar bu metindeki ofsetlerdir (tst_kulliyat taban çizgisi sınaması).
// İş parçacığı güvenlidir.

#include "cekirdek/kulliyat/Modeller.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QMutex>
#include <QPair>
#include <QStringList>

#include <climits>
#include <functional>
#include <memory>

namespace kelam {

class MetinKurucu;

// Hata sözleşmesi: dosya okuyan her yöntem eksik ya da bozuk JSON'da, eksik Risale sayfasında ve
// aralık dışı bölümde KulliyatHatasi (Türkçe ileti) fırlatır. Başarısız çağrı önbelleğe girmez:
// dosya düzelince aynı nesneyle yeniden denenebilir. Fırlatmayanlar ayrıca işaretlidir.
// Kullanıcının eklediği kitabın kimliği mi: `u-<32 onaltılı küçük harf>`.
bool kitaplarimKimligi(const QString& kimlik);
// Eklenen kitabın bilgisi (yolu <kok>/<kimlik>/book.json); dosya okumaz.
KitapBilgisi kitaplarimBilgisi(const QString& kok, const QString& kimlik, const QString& baslik, const QString& yazar);

// Paket v3 PDF kitabının okuyucu bilgisi (Kulliyat::pdfBilgisi). sayfaSayisi 0: PDF değil (v1/v2, külliyat, bulunmayan).
struct PdfBilgisi {
    int sayfaSayisi = 0;       // meta.kaynakSayfaSayisi
    bool taranmis = false;     // meta.denetim.taranmis (S12: denetlenemedi işaretleri çizilmez, PDF_TARANMIS bir kez)
    QList<int> ilkSayfalar;    // bölüm başına ilk PDF sayfası (toc kaynakSayfa; yoksa 0)
    QList<bool> bekleyen;      // bölüm başına: bekliyor (bolumHazir false)
    bool operator==(const PdfBilgisi&) const = default;
};

class Kulliyat {
public:
    // herkulKoku: .../assets/herkul (corpus/ ve covers/ içerir). kitaplarimKoku: kullanıcının indirilmiş paketleri
    // (<kök>/<u-kimlik>/book.json + chunks/); boşsa Kitaplarım yok. Fırlatmaz.
    explicit Kulliyat(QString herkulKoku, QString kitaplarimKoku = {});
    QString kok() const { return m_kok; }    // fırlatmaz

    // HerkulCorpus.books() sırası. Fırlatır: books.json ya da bir Risale book.json /
    // Arapça kitap / dua dosyası eksik ya da bozuksa. Yalnız başarılı sonuç saklanır.
    QList<KitapBilgisi> kitaplar() const;
    // Kimlik `u-<32 onaltılı küçük harf>` ise Kitaplarım paketi (book.json yoksa nullopt, olumsuz sonuç saklanmaz;
    // bozuksa fırlatır); kitaplar()/raflar() yalnız külliyatı içerir. Öteki kimliklerde fırlatır: kitaplar() gibi.
    std::optional<KitapBilgisi> kitap(const QString& kimlik) const;
    // "Risale-i Nur", "Pırlanta", "Dua", "Tesbihat", "Arapça eserler". Fırlatır: kitaplar() gibi.
    QList<Raf> raflar() const;
    QList<BolumBilgisi> bolumler(const KitapBilgisi& kitap) const;         // fırlatır: kaynak eksik/bozuk
    QList<IcindekilerDugumu> icindekiler(const KitapBilgisi& kitap) const; // fırlatır: kaynak eksik/bozuk
    // Fırlatır: kaynak ya da Risale parça dosyası eksik/bozuk, bölüm aralık dışı, bölümün bir
    // sayfası parçalarda yok, bilinmeyen Risale hizası. Kitaplarım paket v3'ün bekleyen bölümü (bolumHazir false)
    // fırlatmaz: başlığıyla, metni boş ve bloksuz tek sayfalı bölümdür.
    Bolum bolum(const KitapBilgisi& kitap, int sira) const;
    QString kapakYolu(const KitapBilgisi& kitap) const;   // covers/<slug>.* ya da boş; fırlatmaz
    // Kitaplarım resminin dosyası: <kök>/<kimlik>/assets/<varlik>. Kimlik ya da ad (`<64 onaltılı>.jpg|png|gif|webp`)
    // geçersizse ya da dosya yoksa boş. Kilit almaz, tek dosya denetimi yapar (her iş parçacığından); fırlatmaz.
    QString kitaplarimVarligi(const QString& kimlik, const QString& varlik) const;
    // Kitaplarım kitabının klasörü, kitaplarimVarligi'nin yollarıyla aynı biçimde ("<normal kök>/<kimlik>/"); kimlik
    // geçersizse ya da kök yoksa boş (önbelleğin yol öneki).
    QString kitaplarimKlasoru(const QString& kimlik) const;
    // Kitaplarım paketinin bütün bölümlerini sırayla verir (paket denetimi; `her` false dönerse bırakılır) ve sonuna
    // varınca kitabın Arapça ağırlığını saklar: sonraki bolum() çağrıları onu bedelsiz bilir. Verilen bölümlerde
    // arapcaAgirlikli boştur. Fırlatır: bolum() gibi.
    void kitaplarimTara(const KitapBilgisi& kitap, const std::function<bool(const Bolum&)>& her) const;
    // Eklenen kitapların eşitleme kaydındaki adı (kimlik → başlık, yazar): kitap() paketinki (meta.title/author) yerine
    // bunları verir. Paket aynı dosyayı ekleyen herkesle ortaktır ve başlıksız kitapta "Adsız kitap" der. Listede
    // olmayan ya da başlığı boş kitapta paketinki kalır. Her iş parçacığından; fırlatmaz.
    void kitaplarimBasliklariAyarla(const QHash<QString, QPair<QString, QString>>& basliklar) const;
    // Paket v3 (PDF): eklenen kitabın `bolum`. bölümü okunabilir mi. Bekleyen bölüm (`meta.bolumDurumu[i] == "bekliyor"`,
    // yalnız biçim ≥ 3'te okunur) hazır değildir: başlığı bölümlerde/içindekilerde durur, bolum() onu metni boş, bloksuz
    // tek sayfalı bölüm olarak verir (yükleme hatası değil). v1/v2 paketinde her bölüm hazırdır. Sınır dışı sıra,
    // bulunmayan ya da okunamayan kitap, külliyat kitabı: false. Fırlatmaz.
    bool bolumHazir(const QString& kimlik, int bolum) const;
    // Paket v3: `bolum`. bölümün `ham` ofsetinin PDF sayfası: ham'dan önceki (ya da ham'daki) son sayfa işaretinin
    // kaynakSayfa'sı; öncesinde işaret yoksa (ya da bölüm bekliyorsa) bölümün ilk sayfası (`toc[i].kaynakSayfa`). İşaret
    // birleşen paragrafta paragraftan sonra gelir: paragrafın içi başladığı sayfadadır. Kaynak sayfası olmayan kitapta
    // (v1/v2), sınır dışı bölümde, bulunmayan kitapta 0. Fırlatmaz (Android `sourcePage`).
    int kaynakSayfa(const QString& kimlik, int bolum, int ham) const;
    // Paket v3 PDF'in sayfa sayısı, taranmışlığı, bölüm başlarının PDF sayfaları ve bekleyen bölümleri (yalnız book.json;
    // bölüm parçası okunmaz). PDF değilse, kitap bulunamaz ya da okunamazsa boş (sayfaSayisi 0). Fırlatmaz.
    PdfBilgisi pdfBilgisi(const QString& kimlik) const;
    // Bir Kitaplarım paketinin önbellekteki JSON'larını ve ölçüsünü düşürür (paket yeniden indirildi ya da silindi).
    // Fırlatmaz.
    void kitaplarimUnut(const QString& kimlik) const;
    quint64 dosyaOkumaSayaci() const;                     // önbellek ıskası sayısı (sınamalar için); fırlatmaz
    // Çağıran iş parçacığının bütün nesnelerdeki dosya/önbellek erişimi sayısı (thread_local; JSON isteği ya da dizin
    // listesi, ıska olsun olmasın): okuyucunun GUI iş parçacığında külliyata hiç dokunmadığını sınamak için (önbellek
    // isabeti de kilidi bekleyebilir: kilit dosya okunurken tutulur). Fırlatmaz.
    static quint64 buIsParcacigindakiErisim();
    // Yalnız sınamalar: bölüm dışı not tablosu kurulduktan sonra, saklanmadan önce kuran iş parçacığında çağrılır
    // (kitabın kaynağıyla). İki kitabın kurulumunun üst üste bindiğini süre ölçmeden göstermek için: kanca bekletir,
    // kurulum bir kilit tutuyorsa öbür kitap buraya varamaz. İş parçacıkları başlamadan verilir; üretimde boş.
    void sinamaDisNotKancasi(std::function<void(const QString& kaynak)> kanca) { m_disNotKancasi = std::move(kanca); }

private:
    struct Belge {
        QJsonValue kok;
        QHash<QString, QStringList> anahtarSirasi;   // yalnız anahtar sırası önemli dosyalarda
    };
    using BelgeP = std::shared_ptr<const Belge>;

    BelgeP json(const QString& yol) const;
    QStringList dosyalar(const QString& dizin) const;
    QList<std::pair<QString, QList<int>>> risaleBolumleri(const KitapBilgisi& kitap) const;
    Bolum risaleBolumu(const KitapBilgisi& kitap, int sira) const;
    Bolum kitaplarimBolumu(const KitapBilgisi& kitap, int sira) const;   // ağırlığı ölçmeden
    bool arapcaAgirlikli(const KitapBilgisi& kitap) const;               // fırlatmaz (ölçülemezse false)
    QJsonArray makaleler(const KitapBilgisi& kitap) const;
    // Pırlanta makalesi; dogrulanacak: Görev 9 biçimli işaretlerin hedefleri (HtmlBloklari).
    Bolum pirlantaHam(int sira, const QJsonObject& makale, QSet<QString>* dogrulanacak = nullptr) const;
    Bolum pirlantaBolumu(const KitapBilgisi& kitap, int sira, const QJsonArray& makaleler) const;
    // Kitabın bölüm dışı notları (Bolum::disNotlar'ın kaynağı): hedef → adaylar. Kitap başına bir kez kurulur.
    struct DisNot {
        int sira = 0;          // notun bölümü
        QString numara;        // notunNumarasi
        QList<Blok> bloklar;   // notun kesitleri
    };
    using DisNotlarP = std::shared_ptr<const QHash<QString, QList<DisNot>>>;
    DisNotlarP disNotlar(const KitapBilgisi& kitap, const QJsonArray& makaleler) const;
    QStringList girdiBasliklari(const KitapBilgisi& kitap) const;
    void girdiKur(const KitapBilgisi& kitap, int sira, MetinKurucu& metin, QList<Blok>& bloklar) const;

    QString m_kok;   // herkul kökü
    QString m_kitaplarimKoku;
    mutable QMutex m_kilit;
    mutable QList<std::pair<QString, BelgeP>> m_onbellek;   // en yeni sonda (LRU)
    mutable quint64 m_okuma = 0;
    mutable QMutex m_kitapKilidi;
    mutable std::optional<QList<KitapBilgisi>> m_kitaplar;
    mutable QMutex m_agirlikKilidi;
    mutable QHash<QString, bool> m_arapcaAgirlikli;   // ölçülmüş Kitaplarım kitapları
    mutable QMutex m_baslikKilidi;
    mutable QHash<QString, QPair<QString, QString>> m_basliklar;
    mutable QMutex m_kapakKilidi;
    mutable std::optional<QStringList> m_kapaklar;   // covers/ listesi, ilk kapakYolu() çağrısında
    mutable QMutex m_disNotKilidi;   // yalnız tabloya bakarken ve yazarken; kurulum kilitsiz
    mutable QHash<QString, DisNotlarP> m_disNotlar;   // kitabın kaynağı → bölüm dışı notlar
    std::function<void(const QString&)> m_disNotKancasi;   // sinamaDisNotKancasi
};

// Notun bir parçası: blok ya da bloğun bölüm metnindeki [bas, son) aralığı (Word'de bir blokta birden çok not var).
struct NotDilimi {
    const Blok* blok = nullptr;
    int bas = INT_MIN, son = INT_MAX;   // bütün blokta sınırsız
    bool akis = false;                  // önceki dilimin paragrafı sürer (not sayfa sonunda bölünmüş)
    // Bloğun aralıktaki parçaları; uçtaki parça kesilir (ofseti metindeki yeridir), baştaki satır sonu atılır.
    Blok kesit() const;
};

// İşaretin notu: tek çözücü (dipnot penceresi, sayfa altı kopyası, dipnotMetni). Risale'de sayfanın dipnotları (tek
// blok). Pırlanta'da bölümde önce notCapalari'nda, sonra capalar'da hedefi içeren ilk blok. notCapalari'ndaki not, notun
// başından bloktaki sonraki notun başına dek sürer; blok sonuna dek sürüyorsa ardındaki numarasız Dipnot blokları
// (notDevami) ve sonraki not bloğunun ilk notundan önceki yazısı (Word'de sayfa sonunda bölünen not) da onundur.
// capalar'daki not Dipnot ise devam paragraflarıyla. Bulunamazsa boş. İşaretçiler bolum yaşadıkça geçerli. Fırlatmaz.
QList<NotDilimi> notBul(const Bolum& bolum, int sayfaSirasi, const QString& hedef);
// Bölümün not çapaları (notCapalari ve capalar → ilk bloğu): bir bölümde çok işaret çözülecekse (sayfa altı kopyaları,
// doğrulama) bir kez kurulur, notBul her çağrıda blokları taramaz. Bolum'a işaretçi tutar: bolum yaşadıkça ve
// değişmedikçe geçerli.
class NotDizini {
public:
    explicit NotDizini(const Bolum& bolum);

private:
    friend QList<NotDilimi> notBul(const NotDizini& dizin, int sayfaSirasi, const QString& hedef);
    const Bolum* bolum_;
    QList<const Blok*> bloklar_;   // bölüm sırasıyla
    QHash<QString, qsizetype> notCapasi_, capasi_;
};
QList<NotDilimi> notBul(const NotDizini& dizin, int sayfaSirasi, const QString& hedef);
// Önceki notun devam paragrafı: numarası ve not çapası olmayan Dipnot bloğu.
bool notDevami(const Blok& blok);
// Notun numarası: ilk yazısının başındaki sayı ("2", "[12]", "[3.]" → "3"); yoksa boş. Fırlatmaz.
QString notunNumarasi(const QList<NotDilimi>& not_);
// Notun gösterilecek blokları: dilimlerin kesitleri; akis dilimi öncekine eklenir (gerekirse arada boşluk), tümcenin
// ortasında yeni paragraf açılmaz.
QList<Blok> notBloklari(const QList<NotDilimi>& not_);

// Görev 9 (O16): InDesign/Word/Calibre biçimli işaretin (hedefi dogrulanacak'ta) notu bulunmazsa ya da notun numarası
// işaretin sayısını tutmazsa işaret düz yazı olur (ölü ya da yanlış hap olmaz). Metin ve ofsetler değişmez. Fırlatmaz.
void isaretleriDogrula(Bolum& b, const QSet<QString>& dogrulanacak);

// HerkulBookReader.footnoteText aktarımı: notun ilk dilimi, düz (numarasıyla); bulunamazsa boş (null) dizgi. Fırlatmaz.
QString dipnotMetni(const Bolum& bolum, int sayfaSirasi, const QString& hedef);

} // namespace kelam
