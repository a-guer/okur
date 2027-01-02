#pragma once

// Sözlük modelleri (Android sozluk/istemci/SozlukJson.kt, Baglam.kt veri sınıfları ve ui pencere durumu
// aktarımı). Sunucu yanıtları bunlara ayrıştırılır (SozlukJson.h); iş parçacıkları arasında sinyalle
// taşınabilsinler diye Q_DECLARE_METATYPE ile kayıtlıdırlar.

#include <QList>
#include <QMetaType>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>

namespace kelam {

enum class TdvTur { Dogrudan, Ilgili };

// Söz öbeğinin maddesindeki anlam cümledekiyle aynı mı (/v1/ifade'nin "uyum"u; alan yoksa Bilinmiyor).
enum class AnlamUyumu { Bilinmiyor, Uygun, Baska };

struct TdvBaslik {
    QString id, baslik;
};

struct TdvOzet {
    QString id, baslik, tanim, ozet, url;
    bool emin = false;
    TdvTur tur = TdvTur::Ilgili;
    QString ayirt = {};   // DigerMadde::ayirt gibi
    AnlamUyumu uyum = AnlamUyumu::Bilinmiyor;
    QString yonlendiren = {};   // söz öbeğinde: okuru bu maddeye gönderen başlık ("Selimiye Camii" → KIBRIS), yoksa boş
    // Kendi tanımı olan başlığın ayrıntısını anlatan madde (FETHU'l-KADÎR → el-HİDÂYE); url onun sayfasıdır.
    std::optional<TdvBaslik> yonlendirdigi = std::nullopt;
};

struct KubbealtiAnlam {
    int sira = 0;
    QString metin;
};

// Maddenin içindeki ilgili biçim ("● Sübhâniyye" SÜBHAN maddesinde): bakılan kelime maddenin başlığı değil bu biçimdir.
struct KubbealtiBicim {
    QString baslik, metin;
    // Deyim ya da tamlama ("Baş kaldırmak", "Söz almak – vermek"); maddenin tek kelimelik türemişi ("Sübhâniyye",
    // "Aptalca – Aptalcasına") değil.
    bool cokKelimeli() const
    {
        static const QRegularExpression AYRAC(QStringLiteral("\\s+[–-]\\s+")), BOSLUK(QStringLiteral("\\s"));
        const QStringList yazilislar = baslik.split(AYRAC);
        return std::any_of(yazilislar.cbegin(), yazilislar.cend(), [](const QString& y) { return y.trimmed().contains(BOSLUK); });
    }
    bool operator==(const KubbealtiBicim&) const = default;
};

struct KubbealtiOzet {
    QString id, baslik;
    std::optional<QString> arapca, gramer, giris;
    QList<KubbealtiAnlam> anlamlar;
    bool emin = false;
    std::optional<KubbealtiBicim> bicim = std::nullopt;   // eski sunucuda ve biçimsiz maddede yok
    QString ayirt = {};                                   // DigerMadde::ayirt gibi
    AnlamUyumu uyum = AnlamUyumu::Bilinmiyor;
    std::optional<int> anlamSira = std::nullopt;   // cümledeki anlamın numarası: KubbealtiAnlam::sira; bicim varsa metnindeki "2." gibi numara
    QString yonlendiren = {};                      // TdvOzet::yonlendiren gibi
    std::optional<int> anlamYeri = std::nullopt;   // cümledeki anlamın listedeki yeri (0'dan): numara birkaç maddede yinelenir
    // Gösterilen numara; sözlükte yoksa yeri.
    int anlamNumarasi(qsizetype yer) const { return anlamlar.at(yer).sira > 0 ? anlamlar.at(yer).sira : int(yer) + 1; }
    // Cümledeki anlamın listedeki yeri; bilinmiyorsa ya da bicim'in metnindeyse -1.
    qsizetype uyanAnlam() const
    {
        if (bicim)
            return -1;
        if (anlamYeri && *anlamYeri >= 0 && *anlamYeri < anlamlar.size())
            return *anlamYeri;
        for (qsizetype i = 0; anlamSira && i < anlamlar.size(); ++i)
            if (anlamNumarasi(i) == *anlamSira)
                return i;
        return -1;
    }
};

struct DigerMadde {
    QString site, id, baslik;   // site: "tdv" | "kubbealti"; başlıklar aynı olabilir, kimlik site + id'dir
    QString ayirt;              // aynı adlıları ayıran kısa düz metin (sunucuda en çok 60 karakter), yoksa boş
};

// Pencerede üstteki mananın altında gösterilen kelime: cümledeki yazılışı ve kendi maddeleri (en az biri dolu).
struct KelimeMaddesi {
    QString soz;
    std::optional<TdvOzet> tdv;
    std::optional<KubbealtiOzet> kubbealti;
};

struct BakSonucu {
    QString kelime;
    std::optional<QString> ifade;
    QString yontem;
    std::optional<TdvOzet> tdv;
    std::optional<KubbealtiOzet> kubbealti;
    // Yalnız söz öbeğinde (/v1/ifade): öbekle aynı adlı öteki maddeler. /v1/bak'ın "digerleri" bütün adaylardır, okunmaz.
    QList<DigerMadde> digerleri = {};
    // Yalnız söz öbeğinde: maddesi var ama cümledeki anlamı başka. Anlam diye gösterilmez, bakış kaydına girmez.
    std::optional<TdvOzet> baskaTdv = std::nullopt;
    std::optional<KubbealtiOzet> baskaKubbealti = std::nullopt;
    // Basılan kelime bir tamlamanın, kişi adının ya da deyimin parçasıysa üstte gösterilmeyen kelimeler, sırasıyla. Bütünün maddesi varsa
    // tdv ve kubbealti onundur, metindeki yazılışı ifade'dir. Yoksa ikisi basılan kelimenindir (maddesi yoksa ikisi de boş) ve liste
    // tamlamanın öbür kelimeleridir. Kayda giren: kaydedilecek().
    QList<KelimeMaddesi> kelimeMaddeleri = {};
    // Üstte bütün varken basılan kelimenin kendisi; üstteki zaten onunsa boş.
    std::optional<KelimeMaddesi> basilan() const
    {
        for (const KelimeMaddesi& m : kelimeMaddeleri)
            if (m.soz == kelime.trimmed())
                return m;
        return std::nullopt;
    }
    bool ustteMaddeVar() const { return tdv || kubbealti; }
    // Üstteki mana basılan kelimenin değil, onu içine alan sözündür.
    bool butun() const { return (ifade && !ifade->trimmed().isEmpty()) || basilan(); }
    // Kelimeler'e yazılacak sonuç: üstteki. Üstteki Kubbealtı maddesi bütünün yalnız içinde geçtiği maddeyse ("baş kaldırmıştı" →
    // BAŞ) ne bütünün ne basılan kelimenindir: bütünün kendi TDV maddesi varsa yalnız o (RAVZA-i MUTAHHARA), yoksa basılan kelimenin
    // kendi maddesi (KALDIRMAK) yazılır; o da yoksa ya da öbek seçildiyse içinde geçtiği madde.
    BakSonucu kaydedilecek() const
    {
        if (!kubbealti || !kubbealti->bicim)
            return *this;
        BakSonucu s;
        if (tdv && tdv->tur == TdvTur::Dogrudan) {
            s = *this;
            if (kubbealti->bicim->cokKelimeli())
                s.kubbealti.reset();
            return s;
        }
        if (kelimeMaddeleri.isEmpty() || kelimeMaddeleri.first().soz != kelime.trimmed())
            return *this;
        s.kelime = kelimeMaddeleri.first().soz;
        s.yontem = yontem;
        s.tdv = kelimeMaddeleri.first().tdv;
        s.kubbealti = kelimeMaddeleri.first().kubbealti;
        return s;
    }
};

// Söz öbeğinin cevabı (/v1/ifade); gösterilen metin hep sözlüğündür. Aranamadi: arama yapılamadı ya da tanınmayan durum.
struct IfadeSonucu {
    enum class Durum { Madde, Yok, Aranamadi } durum = Durum::Aranamadi;
    BakSonucu madde;   // Madde: öbeğin kendi maddesi; ikisinin de anlamı başkaysa yalnız baskaTdv / baskaKubbealti
};

struct TdvBolum {
    int sira = -1;   // sunucunun verdiği sıra (liste sırası değil); sorunun yerleri bununla gelir
    std::optional<QString> baslik;
    QStringList muellifler;
    QString govdeHtml;
    std::optional<QString> bibliyografyaHtml, kunye;
};

struct TdvMadde {
    QString slug, baslik;
    std::optional<QString> arapca;
    QString tanim, url;
    QList<TdvBolum> bolumler;
};

struct KubbealtiMadde {
    QString id, baslik;
    std::optional<QString> arapca, telaffuz, koken, gramer, giris;
    QList<KubbealtiAnlam> anlamlar;
    // Yalnız kelime kartında (SozlukServisi::kubbealtiMana), kartın sözü maddenin kendisi değil içindeki bir deyimse: deyimin
    // manası (bicim) ya da, manası bu cihazda saklı değilse, yalnız içinde geçtiği (icinde). İkisinde de giris ve anlamlar boştur.
    std::optional<KubbealtiBicim> bicim = std::nullopt;
    bool icinde = false;
};

// Maddenin kökü (/v1/kok/<id>): kökün kendi Kubbealtı maddesi, metni sözlüğün aynısı. acik değilse bağ kesindir ama mana
// uzaklaşmış olabilir: yalnız adı gösterilir.
struct KokMaddesi {
    QString id, baslik;
    std::optional<QString> arapca, gramer, giris;
    QList<KubbealtiAnlam> anlamlar;
    bool acik = false;
};

// Yazılan harflerle başlayan madde (/v1/oneri). kaynak: "tdv" | "kubbealti".
struct Oneri {
    QString kaynak, id, baslik;
};

// TDV maddesini okurken ya da maddesiz (genel) sorulan sorunun cevabı (/v1/tdv-sor): cevabın yazılı olduğu yerler. Yapay zekânın hiçbir cümlesi yoktur;
// `alinti` sunucunun ansiklopediden kestiği metindir ve ekranda maddenin kendi metninde vurgulanır.
enum class SoruSonucu { Madde, Baska, Yok, Aranamadi };
struct SoruYeri {
    QString slug, baslik;
    int sira = 0;                       // TdvBolum::sira
    QString bolumBasligi, araBaslik;    // yoksa boş
    int paragraf = 0;                   // bölümün gövdesindeki sırası (TdvOgesi::paragraf)
    QString alinti;
};
struct SoruCevabi {
    SoruSonucu sonuc = SoruSonucu::Aranamadi;
    bool emin = false;
    bool kelimeyle = false;    // yerler yapay zekânın değil sözcük aramasınındır
    bool sinirDoldu = false;   // bugünkü soru hakkı doldu
    QList<SoruYeri> yerler;    // en çok 3, önem sırasıyla
};

// Sunucuya giden bakış: kelime ve iki yanındaki dar (8) ve geniş (40) bağlam (Baglam.h bakIstegi).
struct BakIstegi {
    QString kelime, sol, sag, genisSol, genisSag;
    bool operator==(const BakIstegi&) const = default;
};

// Kelime kartının sorduğu söz (kartSozu).
struct KartSozu {
    QString katliYazilis;             // bakışınki
    std::optional<BakIstegi> istek;   // kartın cümlesinde bu söze bakan istek (ayniCumledeMi); söz cümlede bulunamadıysa boş
    bool cokKelimeli = false;         // cümledeki yazılışı; tireli kelime ("Ravza-i") tektir
    bool deyimOlabilir = false;       // çok kelimeli, başlığın bütün yazılışları tek kelime ve söz o başlık değil
};

// Kelimeye bakılan yer (sozcuk_bakis belgesinin kitap/konum alanları).
struct BakisYeri {
    QString kitapId;
    int bolum = 0, konum = 0;
    std::optional<QString> locatorJson;
    QString cevreMetin;
};

// İstemci cevabının türü: 2xx + JSON nesnesi → Tamam; 404/400 → Yok; öteki her şey → Ulasilamadi.
enum class CevapTuru { Tamam, Yok, Ulasilamadi };

struct PencereDurumu {
    enum class Tur { Yukleniyor, Sonuc, Bulunamadi, Ulasilamadi } tur = Tur::Yukleniyor;
    BakSonucu sonuc;
    bool onbellekten = false;
    bool karsilastirilmadi = false;   // tek kelime: başka cümlede bakılmış ya da hangi cümlede bakıldığı bilinmeyen kayıt
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::BakSonucu)
Q_DECLARE_METATYPE(kelam::BakIstegi)
Q_DECLARE_METATYPE(kelam::IfadeSonucu)
Q_DECLARE_METATYPE(kelam::BakisYeri)
Q_DECLARE_METATYPE(std::optional<kelam::BakisYeri>)
Q_DECLARE_METATYPE(kelam::CevapTuru)
Q_DECLARE_METATYPE(kelam::PencereDurumu)
Q_DECLARE_METATYPE(kelam::TdvMadde)
Q_DECLARE_METATYPE(kelam::KubbealtiMadde)
Q_DECLARE_METATYPE(kelam::KokMaddesi)
Q_DECLARE_METATYPE(QList<kelam::KokMaddesi>)
Q_DECLARE_METATYPE(QList<kelam::Oneri>)
Q_DECLARE_METATYPE(kelam::SoruCevabi)
