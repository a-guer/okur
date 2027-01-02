#pragma once

// Sözlük okuma modeli: sekiz sözlük ad alanının kayit satırlarından kurulan değişmez anlık görüntü (Android
// SozlukDao'nun okuma sorgularının karşılığı). Veri iş parçacığında SozlukOzeti::kur ile kurulur, GUI'ye değer
// olarak gider; TDV listesi, Kelimelerim, boyama kümesi ve açılış sayıları bundan türetilir.
//
//   TDV listesi   (tdvTur == "dogrudan" sözcüklerin TDV maddeleri ∪ madde_acilis toplamı > 0 TDV maddeleri) − gizli;
//                 madde başına tek satır, temsilci en son sonBakis (eşitte anahtar büyük olan), eklenme = maddenin
//                 en eski ilkBakis'i, not sayısı maddenin bütün sözcüklerinden. Yalnız sözcüğü olan maddeler.
//   boyama        açılmış (TDV ya da Kubbealtı toplamı > 0) maddelere bağlı sözcüklerin boşluksuz katliAnahtar'ı ∪
//                 o sözcüklerin bakışlarındaki boş olmayan katliYazilis (boşluklu da dahil). Gizlilik boyamayı
//                 etkilemez. Rengi kaldırılan yazılış boyanmaz (kelime_rengi; tasarım 2026-12-24 R10, telefonla ortak):
//                   kapalı sözcük    başlığı boşluksuz, başlığının kaydı kapalı, hiçbir yazılışının açık kaydı yok
//                   kapalı başlayan  kaydı yok; ilk bakıldığı gün onu taşıyan sözcüklerin hepsi o gün kapalıydı (hesaplanır)
//                   boyalı yazılış   kaydı kapalı değil ve onu taşıyan açılmış sözcük var; kaydı hiç yoksa kapalı başlamamış ve bu
//                                    sözcüklerin en az biri kapalı olmayan sözcük
//   solma         okudukça solan renk (KelimeSolmasi.h): puan, yazılışa bakılan anlardan, okunduğu günlerden (kelime_solma), renk
//                 kaydından ve (o yazılışa hiç bakılmamışsa) onu başlık olarak taşıyan sözcüklere ilk bakıştan hesaplanır. Yalnız
//                 boyalı yazılışın anlamı vardır; ayara bakılmaz (ayar çizimde ve gün yazılmasında sorulur).
//   BEKLET        ebeveyni (sözcüğü) canlı olmayan bakış ve not görünmez; ebeveyn gelince kendiliğinden görünür.
//   kartlar       tekrarAdaylari: her canlı sözcük ve varsa kelime_tekrar kaydı; hangisi ne zaman sorulur: KelimeTekrar.h. Sözcüğü
//                 canlı olmayan kaydın kartı görünmez, kayıt durur.
//
// İyimser GUI önbelleği (Task 5): GUI'nin yerel yazımları veri iş parçacığına kuyruklanır ve aynı anda son anlık
// görüntünün üstüne iyimserUygula ile uygulanır (SozlukVekili). Her yazımın GUI'de verilmiş bir sırası vardır;
// veri iş parçacığı her anlık görüntüye o ana dek işlediği en büyük sırayı (sonYazim) koyar. Gelen anlık görüntünün
// üstüne yalnız sira > sonYazim olan bekleyenler yeniden uygulanır: hiçbir yazım iki kez sayılmaz.

#include "cekirdek/sozluk/KelimeTekrar.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

namespace kelam {

class Depo;

// Kelimenin sayfadaki rengi. Kaldirilmis: maddesi açılmış ama rengi kaldırıldığı için boyanmıyor.
enum class KelimeRengi { Yok, Boyali, Kaldirilmis };

enum class Siralama { Eklenme, Alfabe, EnCok };   // Kelimelerim'de Eklenme = son bakış

struct TdvSatiri {
    QString sozcuk, tdvId, kubbealtiId, baslik /* tdvBaslik ?: gorunen */, tanim;
    qint64 eklenme = 0;
    int acilis = 0, notSayisi = 0;
};

struct KelimeSatiri {
    QString sozcuk, gorunen;
    qint64 sonBakis = 0;
    bool tdvVar = false;
    int bakisSayisi = 0, notSayisi = 0;
    QString katliAnahtar;   // sözcüğün saklanan katlı anahtarı (arama bununla)
};

// GUI'de verilen yerel yazım (SozlukYazici'nın yöntemleriyle birebir; iyimserUygula aynı kuralları bellekte uygular).
struct IyimserYazim {
    quint64 sira = 0;
    enum class Tur { Bakis, Acilis, NotKaydet, NotSil, Gizle, RenkKaldir, RenkGeriGetir, TekrarBas, TekrarGeriAl, SolmaGunu } tur = Tur::Bakis;
    BakSonucu sonuc;                  // Bakis
    QString basilan;                  // Bakis: tıklanan biçim (katliYazilis); RenkKaldir/RenkGeriGetir: kelime
    std::optional<BakisYeri> yer;     // Bakis
    QString anahtar;                  // bakış/not anahtarı ya da tdvId (Gizle)
    QString site, maddeId;            // Acilis
    QString sozcuk, metin;            // NotKaydet; TekrarBas/TekrarGeriAl: sozcuk
    kelime_tekrar::Dugme dugme = kelime_tekrar::Dugme::TekrarSor;   // TekrarBas
    TekrarKaydi beklenen = {}, onceki = {};   // TekrarGeriAl
    QStringList yazilislar;           // SolmaGunu: okunan sayfanın katlı yazılışları
    qint64 gun = 0;                   // SolmaGunu: okunduğu UTC günü
    QString taslak;                   // NotKaydet/NotSil: kaydedilmemiş kelime notu taslağının kimliği (yoksa boş)
    qint64 zaman = 0;                 // duvar saati (ms): sonBakis/tarih/guncelleme
};

struct SozlukOzeti {
    QHash<QString, Sozcuk> sozcukler;                 // canlı; anahtar → sözcük
    QHash<QString, QList<Bakis>> bakislar;            // sözcük → tarih azalan (eşitte anahtar azalan); yalnız ebeveyni canlı
    QHash<QString, QList<SozcukNotu>> notlar;         // sözcük → guncelleme azalan (eşitte anahtar azalan)
    QHash<QString, QHash<QString, int>> acilislar;    // site → maddeId → bütün payların toplamı
    QSet<QString> gizliler;                           // canlı tdv_gizli
    QHash<QString, RenkKaydi> renkler;                // canlı kelime_rengi: katlı yazılış → kayıt
    QHash<QString, TekrarKaydi> tekrarlar;            // canlı kelime_tekrar: sözcük → kayıt (sözcüğü olmayan da)
    QHash<QString, QList<qint64>> solmalar;           // canlı kelime_solma: katlı yazılış → okunduğu günler (artan)
    quint64 sonYazim = 0;                             // bu özetin içerdiği son yerel yazımın sırası (Task 5)

    // Veri iş parçacığında (Depo'nun iş parçacığı); sekiz ad alanının kayitlar()'ından. SQL hatasında DepoHatasi.
    static SozlukOzeti kur(const Depo& depo);

    // Yerel yazımı bellekte uygular; sonuç, aynı yazımı SozlukYazici'yla yazıp kur'la yeniden kurmakla aynıdır
    // (aynı zaman ve anahtarla). Bakis: sozcukGuncelle (doldurma kuralı) + yer varsa bakış; Acilis: toplam +1 ve
    // TDV ise gizlilik kalkar; NotKaydet: kırpılır, boş/geçersizse yok sayılır, olusturma korunur; NotSil; Gizle.
    // SozlukYazici'nın yazmayacağı girdi (iki sözlük de boş, anahtarsız bakış, ...) özeti değiştirmez.
    void iyimserUygula(const IyimserYazim& y);

    QList<TdvSatiri> tdvListesi() const;              // sırasız (tdvSuz sıralar)
    QList<KelimeSatiri> kelimelerim() const;          // son bakış azalan
    QSet<QString> boyamaKumesi() const;
    // Sayfada tek kelime olarak geçemeyen yazılış (birden çok kelimelik seçim) boyanmaz: Yok.
    KelimeRengi renkDurumu(const QString& kelime) const;
    KelimeRengi yazilisRengi(const QString& katli) const;   // katlı yazılışın kuraldaki durumu
    // "Rengi kaldır" / "Renklendir": yazılacak kelime_rengi kayıtları (R10); yoksa boş.
    QHash<QString, RenkKaydi> kaldirilacaklar(const QString& katli, qint64 simdi) const;
    QHash<QString, RenkKaydi> renklendirilecekler(const QString& katli, qint64 simdi) const;
    // Boyalı yazılışlardan rengi solmuş olanlar → adım (1–4); tam renkli olan haritada yoktur. boyali: boyamaKumesi().
    QHash<QString, int> solmaAdimlari(const QSet<QString>& boyali) const;
    // Okunan sayfanın yazılışlarından günü yazılacaklar: boyalı, puanı en çoğun altında ve o gün daha yazılmamış.
    QStringList solmaYazilacaklar(const QStringList& yazilislar, qint64 gun) const;
    QList<kelime_tekrar::Aday> tekrarAdaylari() const;   // sırasız
    std::optional<kelime_tekrar::Aday> tekrarAdayi(const QString& sozcuk) const;
    int acilis(const QString& site, const QString& maddeId) const;
    bool tdvAcildi(const QString& slug) const;        // acilis("tdv", slug) > 0 && !gizliler.contains(slug)
    std::optional<Sozcuk> tdvSozcugu(const QString& tdvId) const;   // en son bakılan; büyük pencere çevrimdışı yedeği

private:
    QSet<QString> yazilislari(const QString& anahtar, const Sozcuk& s) const;   // boyayabileceği katlı yazılışlar
    bool acilmis(const Sozcuk& s) const;
    bool kapali(const Sozcuk& s, const QSet<QString>& yazilislar) const;        // kapalı sözcük
    bool kapaliydi(const QString& anahtar, const QString& yazilis, qint64 t0) const;   // sözcük, yazılışa ilk bakılan t0'da
    QHash<QString, int> solmaPuanlari(const QSet<QString>& boyali) const;
    // Kaydı olmayan adaylardan kapalı başlayanlar → ilk taşıyan sözcükleri.
    QHash<QString, QStringList> kapaliBaslayanlar(const QSet<QString>& adaylar) const;
};

// Süz ve sırala. ara katliAnahtar'la katlanır (boşsa süzülmez); TDV: baslik'in katlısı içerir; Kelimelerim:
// katliAnahtar içerir. Alfabe QCollator(tr_TR). TDV: Eklenme = eklenme azalan, EnCok = acilis azalan sonra eklenme
// azalan. Kelimelerim: Eklenme = sonBakis azalan, EnCok = bakisSayisi azalan sonra sonBakis azalan. Kalan eşitlikte
// sözcük anahtarı azalan (kararlı sıra).
QList<TdvSatiri> tdvSuz(QList<TdvSatiri> satirlar, const QString& ara, Siralama s);
QList<KelimeSatiri> kelimeSuz(QList<KelimeSatiri> satirlar, const QString& ara, Siralama s);

} // namespace kelam

Q_DECLARE_METATYPE(kelam::SozlukOzeti)
