#pragma once

// HerkulModels.kt aktarımı. Kayıtlı konumlar (notlar, yer imleri, okuma konumu, planlar)
// `bölüm sırası + Bolum::metin içindeki UTF-16 ofset`tir; bu metin Android'dekiyle birebir aynıdır.

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <memory>
#include <optional>
#include <stdexcept>

namespace kelam {

enum class Bicim { Risale, Pirlanta, ArapcaKitap, Dua, Tesbihat, Kitaplarim };   // Kitaplarim: kullanıcı paketi (Risale düzeni, sayfa no yok)
// Resim, Tablo, SayfaIsareti yalnız eklenen kitapta (paket v2); oradaki liste maddesi `Liste` değil, `Blok::liste` taşıyan
// Paragraf/Arapca bloktur.
enum class BlokTuru { Paragraf, Baslik, Arapca, Dipnot, Siir, Farsca, Imza, Kaynakca, Liste, Resim, Tablo, SayfaIsareti };
enum class Hiza { IkiYana, Sol, Orta, Sag };
enum class ParcaTuru { Metin, Arapca, DipnotIsareti, SatirSonu };
// PDF sayfasının aslıyla karşılaştırılma sonucu (paket v3 `pageMarker.denetim`; Android `PageAudit`): Tamam (ya da
// bilinmeyen değer), Kontrol (aslıyla tam eşleşmedi), Denetlenemedi (karşılaştırılamadı).
enum class SayfaDenetimi { Tamam, Kontrol, Denetlenemedi };

// Biçimli metin parçası. `metin.mid(bas, parca.metin.size()) == parca.metin` her parça için doğrudur.
struct Parca {
    int bas = 0;
    QString metin;
    ParcaTuru tur = ParcaTuru::Metin;
    QString anlam;   // Risale'deki lügat ("anlam"); yoksa boş
    bool kalin = false;
    bool egik = false;
    QString hedef;   // dipnot işaretinin hedefi: sayfadaki dipnot kimliği ya da bölümdeki çapa
    bool numara = false;   // Dipnot bloğunun başındaki bağlantılı not numarası (Pırlanta)
    QString baglanti = {};   // paket v2 bağlantısı: "#b_<s>_<i>" ya da dış adres. Şeması burada denetlenmez
    int son() const { return bas + int(metin.size()); }
};

// --- Eklenen kitap (paket v2) ---

// Liste maddesi; işaret metinde yoktur, çizilir.
struct ListeOgesi {
    bool sirali = false;
    int numara = 0;      // yalnız sıralıda; ±999 999 999
    int derinlik = 1;    // 1–4
    QString stil;        // "a", "A", "i", "I"; ondalıkta boş
    bool devam = false;  // işareti çizilmez: maddenin sonraki bloğu ya da işaretsiz liste
    bool operator==(const ListeOgesi&) const = default;
};

struct ResimVerisi {
    QString varlik;   // assets/ altındaki ad (Kulliyat::kitaplarimVarligi); boşsa yer tutucu çizilir
    int genislik = 0, yukseklik = 0;   // piksel; varlik doluyken ikisi 1–16384, çarpımı ≤ 40 000 000 (R2)
    QString alt;      // ≤ 1000 kod noktası
};

// Hücreler ızgaranın içindedir: sutun + sutunAyir ≤ sutunSayisi, satır + satirAyir ≤ satır sayısı.
struct TabloHucresi {
    int sutun = 0, sutunAyir = 1, satirAyir = 1;
    bool baslik = false;
    Hiza hiza = Hiza::Sol;
    QList<Parca> parcalar;   // boş olabilir
};
struct TabloSatiri {
    QList<TabloHucresi> hucreler;
};
struct Tablo {
    int sutunSayisi = 0;
    QList<TabloSatiri> satirlar;
};

struct Blok {
    QString kimlik;
    BlokTuru tur = BlokTuru::Paragraf;
    int derinlik = 1;   // başlık düzeyi 1–6; Pırlanta makale başlığında 0
    Hiza hiza = Hiza::IkiYana;
    QList<Parca> parcalar;
    QSet<QString> capalar;   // blok içindeki bağlantı hedefleri (Pırlanta dipnotları)
    // Paket v2. Tabloda metin `parcalar`da değil hücrelerdedir: blok metnini gezen kod herAkis/parcaBul kullanır.
    std::optional<ListeOgesi> liste;
    bool alinti = false;
    bool altyazi = false;                 // resim ya da tablo altyazısı
    std::optional<ResimVerisi> resim;     // tur == Resim
    std::shared_ptr<const Tablo> tablo;   // tur == Tablo
    QString etiket;                       // SayfaIsareti: basılı sayfanın numarası ("85", "xii"); ≤ 16 kod noktası
    // Paket v3 (PDF), yalnız SayfaIsareti'nde dolu: PDF sayfası (1–9999; yoksa ya da bozuksa 0) ve denetim sonucu.
    int kaynakSayfa = 0;
    SayfaDenetimi denetim = SayfaDenetimi::Tamam;
    int yer = 0;                          // bloğun bölüm metnindeki ofseti (yalnız eklenen kitapta yazılır)
    // Masaüstünün eki (Görev 9): bu blokta başlayan notların kimliği → notun bölüm metnindeki başı. InDesign'da kimlik
    // notun önündeki _idFootnote div'indedir (capalar'da önceki bloğa düşer), not bloğun başıdır; Word'de bir blokta
    // birden çok not vardır, not kendi _ftnN çapasından sonrakine dek sürer. capalar'dan önce aranır.
    QHash<QString, int> notCapalari;
    bool wordNotu = false;   // Masaüstünün eki (O18): Word'ün not paragrafı (<p class="notice">), çapası olsun olmasın

    // Bloğun ayrı dizilen metin akışlarını okuma sırasıyla verir: tabloda satır satır her hücre, öteki bloklarda `parcalar`.
    template <typename F>
    void herAkis(F&& islev) const
    {
        if (!tablo) {
            islev(parcalar);
            return;
        }
        for (const TabloSatiri& s : tablo->satirlar)
            for (const TabloHucresi& h : s.hucreler)
                islev(h.parcalar);
    }
    // Okuma sırasında koşulu sağlayan ilk parça; yoksa null.
    template <typename Kosul>
    const Parca* parcaBul(Kosul&& kosul) const
    {
        const auto bul = [&](const QList<Parca>& akis) -> const Parca* {
            for (const Parca& p : akis)
                if (kosul(p))
                    return &p;
            return nullptr;
        };
        if (!tablo)
            return bul(parcalar);
        for (const TabloSatiri& s : tablo->satirlar)
            for (const TabloHucresi& h : s.hucreler)
                if (const Parca* p = bul(h.parcalar))
                    return p;
        return nullptr;
    }

    // Metin aralığı [bas, son): ilk ve son metin parçasından; metinsiz blokta ikisi de `yer`.
    int bas() const
    {
        if (const Parca* p = parcaBul([](const Parca& x) { return x.tur != ParcaTuru::SatirSonu; }))
            return p->bas;
        return parcalar.isEmpty() ? yer : parcalar.first().bas;
    }
    int son() const
    {
        const auto sonParca = [](const QList<Parca>& akis) -> const Parca* {
            for (auto it = akis.crbegin(); it != akis.crend(); ++it)
                if (it->tur != ParcaTuru::SatirSonu)
                    return &*it;
            return nullptr;
        };
        if (!tablo) {
            const Parca* p = sonParca(parcalar);
            return p ? p->son() : bas();
        }
        for (auto s = tablo->satirlar.crbegin(); s != tablo->satirlar.crend(); ++s)
            for (auto h = s->hucreler.crbegin(); h != s->hucreler.crend(); ++h)
                if (const Parca* p = sonParca(h->parcalar))
                    return p->son();
        return bas();
    }
};

// Basılı sayfa; basılı sayfası olmayan kitaplarda bölüm başına tek sayfa, `no` yok.
struct Sayfa {
    std::optional<int> no;
    QList<Blok> bloklar;
    QList<Blok> dipnotlar;
};

struct Bolum {
    int sira = 0;
    QString baslik;
    QList<Sayfa> sayfalar;
    QString metin;   // kayıtlı bir konumun gösterebileceği her karakter, okuma sırasıyla
    // Eklenen kitapta: kitabın tamamı (yalnız bu bölüm değil) ağırlıkla Arapça; Arapça vurgu değil gövdedir.
    bool arapcaAgirlikli = false;
    // Masaüstünün eki (Görev 9): notu kitabın başka bölümünde olan işaretlerin notları, hedef → notun kesitleri (Kırık
    // Testi 14'ün notları son bölümde, Hitap Çiçekleri'ninkiler "Dipnotlar" makalesinde). Metne ve ofsete girmez:
    // parçaların ofseti öbür bölümün metnindedir; yalnız sayfa altı kopyası ve dipnot penceresi kullanır (notBul).
    QHash<QString, QList<Blok>> disNotlar = {};
};

struct BolumBilgisi {
    QString baslik;
    QList<int> sayfaNolari;
};

struct IcindekilerDugumu {
    QString baslik;
    QString aciklama;   // Risale'de başlığın altındaki satır; yoksa boş
    std::optional<int> sayfaNo;
    QList<IcindekilerDugumu> cocuklar;
};

struct KitapBilgisi {
    QString kimlik, koleksiyon, slug, baslik, yazar;
    QString kaynak;   // herkul/corpus/ altındaki kaynak dosyanın yolu
    Bicim bicim = Bicim::Risale;
};

struct Raf {
    QString baslik;
    QList<KitapBilgisi> kitaplar;
};

class KulliyatHatasi : public std::runtime_error {
public:
    explicit KulliyatHatasi(const QString& ileti) : std::runtime_error(ileti.toStdString()) {}
};

} // namespace kelam
