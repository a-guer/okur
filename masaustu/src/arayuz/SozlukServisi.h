#pragma once

// Sözlüğün ağ ve önbellek tarafı: "kelam-sozluk" iş parçacığında yaşar (SozlukVekili kurar). Sözlük sunucusu
// istemcisi (QNetworkAccessManager), yanıt önbelleği SQLite'ı, JSON ayrıştırma ve TDV maddesinin paragraf bölme /
// düz metin hazırlığı (tdvGorunumu) burada; GUI iş parçacığı yalnız sonuç sinyallerini alır. Sözlük KAYITLARI
// (sözcük, bakış, açılış, not) burada yazılmaz: onlar veri iş parçacığında (SozlukVekili → VeriServisi).
//
// Bakış (Android SozlukDeposu.bakVe): önbellekteki sonuç iki sözlükte de emin ise ağa gidilmez (onbellekten); değilse
// (zayıf ya da yok) önce ağ: cevap ayrıştırılabilir ve en az bir sözlük doluysa önbelleğe yazılır ve döner; iki
// sözlük de boşsa Bulunamadı (zayıf önbellek satırı silinir); Yok → Bulunamadı; ulaşılamaz ya da ayrıştırılamazsa
// önbellekteki (zayıf) sonuç, o da yoksa Ulaşılamadı. Bozuk önbellek satırı ıska sayılır.
// Bakış emin olmayan cevapla (emin: false; ya da "bulunamadı", yapay zekâ cevap vermeden: kural, aranamadi) saklı emin kaydın
// yerine geçmez: saklı olan gösterilir ve kaydedilir. Hangi cümlede bakıldığı bilinmeyen kayıt (önceki sürümünki; ulaşılamayınca
// yalnız yakın çevresi aynı olan) PencereDurumu::karsilastirilmadi ile döner.
// Önceki sürümün kaydı (Baglam.h BAKIS_SURUMU; bakış ve öbek) emin de olsa sorulur: yalnız ulaşılamayınca ve yenisi yoksa ya da
// yukarıdaki gibi gösterilir, sunucu cevaplayınca ("yok" da) silinir. Öbek aranamadıysa ya da uç yoksa cevaplanmış sayılmaz, kayıt durur.
// Söz öbeği (/v1/ifade, tasarım 2026-12-24 S7, S10): cevap öbek ve çevresiyle saklanır (ifadeAnahtari); önbellekteyse ağa
// gidilmez. Yalnız kesin cevap saklanır: "yok" ve anlamı cümleyle karşılaştırılmış madde. Ağ yoksa öbeğin başka bir cümlede
// bulunmuş maddesi, anlamı karşılaştırılmamış (Bilinmiyor) olarak döner; yoksa saklı "yok"u, o da yoksa Ulaşılamadı.
// Madde: önbellek (ayrıştırılabiliyor ve başlığı doluysa) → ağ; ağdan gelen ayrıştırılamaz ya da başlıksızsa
// Ulaşılamadı ve önbelleğe yazılmaz; yazılırken sabit = çağıranın verdiği (TDV: büyük pencerede açılmış ve gizli
// değil, SozlukOzeti::tdvAcildi), Kubbealtı hiç sabit değil. Madde uçuştayken (ağdan iniyor) gelen sabitle hatırlanır
// ve yanıt yazılırken çağıranın verdiğinin yerine o uygulanır; uçuş (başarılı ya da değil) bitince unutulur.

#include "cekirdek/sozluk/SozlukIstemci.h"
#include "cekirdek/sozluk/SozlukModelleri.h"
#include "cekirdek/sozluk/TdvHtml.h"

#include <QHash>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class SozlukOnbellegi;

class SozlukServisi : public QObject {
    Q_OBJECT

public:
    static inline const QString ONBELLEK_DOSYASI = QStringLiteral("sozluk-onbellek.sqlite");

    // adres her istekte okunur; saat önbellek erişim zamanları için (ms).
    SozlukServisi(std::function<QUrl()> adres, std::function<qint64()> saat, SozlukSureleri sureler = {},
                  QObject* ebeveyn = nullptr);
    ~SozlukServisi() override;

    // Sınamalar ve tanılama; yalnız servisin iş parçacığında kullanılır. baslat'tan önce null.
    SozlukOnbellegi* onbellek() const { return onbellek_.get(); }
    SozlukIstemci* istemci() const { return istemci_; }

public slots:
    // <veriDizini>/sozluk-onbellek.sqlite açılır (açılamazsa önbelleksiz sürer) ve istemci bu iş parçacığında kurulur.
    void baslat(const QString& veriDizini);
    // Okur Sunum: önbellek yalnız bellekte (diske dosya yazılmaz) ve istemci kayıtsız kipte (SozlukIstemci::kayitsizAc).
    void kayitsizBaslat();
    // kayitsiz: TDV metnindeki kelime (iz bırakmaz). Servis hiçbir durumda kayıt yazmadığından akış aynıdır; yalnız
    // tanılama günlüğünde ayrılır.
    // ag false: sözlük sunucusuna gidilmez (SozlukVekili::agIzinli; bildirim bekleniyor ya da sözlük kapalı tutuluyor);
    // yalnız önbellek (zayıf sonuç da), yoksa Ulaşılamadı.
    void bak(quint64 istek, const kelam::BakIstegi& b, bool kayitsiz, bool ag = true);
    void ifade(quint64 istek, const BakIstegi& b, bool ag = true);
    void tdvMadde(quint64 istek, const QString& slug, bool sabit, bool ag = true);
    void kubbealtiMadde(quint64 istek, const QString& id, bool ag = true);
    // Kubbealtı maddesinin kökleri: önbellek ("kok1|<id>"; yalnız dolu cevap saklanır), yoksa (ag) sunucu. Hata, eski sunucu ve
    // ulaşılamama boş listedir: kök gösterilmez, hata da söylenmez. → koklerGeldi
    void kokler(quint64 istek, const QString& id, bool ag = true);
    // Yazılan harflerle başlayan maddeler; saklanmaz. Sunucunun uç tanımaması da (404) hatadır, "yok" değil. → onerilerGeldi
    void oneri(quint64 istek, const QString& q, bool ag = true);
    // TDV maddesinde soru (slug boşsa genel soru); ne soru ne cevap saklanır. Yok: sunucu ucu ya da maddeyi tanımıyor (cevap değil). → soruGeldi
    void tdvSor(quint64 istek, const QString& soru, const QString& slug, bool kayitsiz, bool ag = true);
    // Kelime kartının manası: önbellekteki madde, yoksa önbellekteki bir bakış ya da öbek cevabındaki aynı madde (sözlüğün aynı
    // anlamları); ikisi de yoksa kubbealtiMadde gibi (ag). Kartın sözü maddenin içindeki bir deyimse maddenin
    // anlamları yerine KubbealtiMadde::bicim ya da icinde; sunucuya gidilmez. Deyim olduğu kartın cümlesinin saklı cevabından; o yoksa çok
    // kelimeli sözde başka cümlelerdeki cevaplardan (hepsi aynı deyimse) ya da soz.deyimOlabilir'den anlaşılır. → kubbealtiGeldi
    void kubbealtiMana(quint64 istek, const QString& id, const kelam::KartSozu& soz, bool ag);
    // Tanımı olmayan TDV maddesinin kartta gösterilen kısa manası (TdvGorunumu::kisa): Lügat penceresinin bu cihazda saklı özeti
    // (yalnız kisa dolu, tam = false); yoksa tdvMadde gibi (ag). → tdvGeldi
    void tdvMana(quint64 istek, const QString& slug, bool ag);
    void sabitle(const QString& anahtar, bool sabit);
    void saglikYokla();
    // Süren istekleri keser (kapanış); sonraki istekler Ulaşılamadı döner.
    void kapat();

signals:
    void bakildi(quint64 istek, const kelam::PencereDurumu& durum);
    // tur Yok: sunucu öbek aramayı bilmiyor (404). sonuc yalnız Tamam'da geçerli.
    void ifadeGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::IfadeSonucu& sonuc);
    void tdvGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::TdvGorunumu& gorunum);
    void kubbealtiGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::KubbealtiMadde& madde);
    void koklerGeldi(quint64 istek, const QList<kelam::KokMaddesi>& kokler);
    void onerilerGeldi(quint64 istek, kelam::CevapTuru tur, const QList<kelam::Oneri>& oneriler);
    void soruGeldi(quint64 istek, kelam::CevapTuru tur, const kelam::SoruCevabi& cevap);
    void tdvSorBilindi(bool var, bool genel);   // her sağlık cevabında
    void saglikSonucu(bool saglikli);
    // Yalnız kayitsizBaslat'tan sonra: SozlukIstemci::KayitsizDestek (0 bilinmiyor, 1 var, 2 yok).
    void kayitsizDestekDegisti(int destek);
    // Tanılama ve sınama: madde isteği alındı (anahtar "tdv|<slug>" ya da "kub|<id>", çağıranın verdiği sabit).
    void maddeIstendi(const QString& anahtar, bool sabit);

private:
    void istemciKur();
    std::optional<BakSonucu> sakliBak(const QString& anahtar);
    PencereDurumu cevrimdisiBak(const BakIstegi& b);
    // eskiSurum: önceki sürümün kaydı da sayılır.
    std::optional<PencereDurumu> sakliEminBak(const BakIstegi& b, bool eskiSurum);
    std::optional<IfadeSonucu> sakliIfade(const QString& anahtar);   // yalnız kesin cevap
    // Yanıtı, önceki sürümün kaydının yerine yazar.
    void yenile(const QString& anahtar, const QString& eskiAnahtar, const QByteArray& govde);
    // Bağlantı yokken: önceki sürümün bu cümledeki, yoksa öbeğin başka bir cümlede saklanmış cevabı; o da yoksa Ulaşılamadı.
    void cevrimdisiIfade(quint64 istek, const BakIstegi& b);
    void ucusaCikti(const QString& anahtar) { ++ucustaki_[anahtar]; }
    // Uçuş bitti: yazılacak sabitlik (uçuşta sabitle geldiyse o, yoksa verilen); son uçuşsa bekleyen unutulur.
    bool ucusBitti(const QString& anahtar, bool sabit);

    std::function<QUrl()> adres_;
    std::function<qint64()> saat_;
    SozlukSureleri sureler_;
    SozlukIstemci* istemci_ = nullptr;   // çocuk; baslat'ta kurulur
    std::unique_ptr<SozlukOnbellegi> onbellek_;
    QHash<QString, int> ucustaki_;         // anahtar → ağdan inen istek sayısı
    QHash<QString, bool> bekleyenSabit_;   // uçuştayken istenen sabitlik
};

} // namespace kelam
