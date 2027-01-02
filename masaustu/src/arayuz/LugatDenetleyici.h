#pragma once

// Lügat panelinin denetleyicisi (QML LugatDenetleyici; Android PencereDurumTutucu + KelimeViewModel'in panel yanı).
//
// ac(okuyucu, dokunus): panel hemen "araniyor" ile açılır (ağ beklenmez), tıklanan kelime okuyucuda seçili işaretlenir
// ve sözlük iş parçacığına bakış gider. Her ac yeni bir istek kimliği alır; gelen sonuç yalnız son kimlikse paneli
// değiştirir (eski kelimenin geç cevabı yeni paneli ezmez, kapatılmış paneli açmaz). Eski bakış iptal edilmez: sonucu
// (Android gibi) yine kaydedilir — bulunduysa vekil.bakisKaydet(sonuc, kelime, yer).
//
// Satırlar pencereSatirlari ile kurulur; TDV ve Kubbealtı sayıları (G-sayaç toplamı) görünen özetten, her ozetDegisti'de
// yenilenir. sozcuk = kayıtlı sözcüğün anahtarı (özette varsa), notMetni o sözcüğün en yeni notu. "Geçtiği yerler"
// (sözcüğün bakışları, en yeni 5) etiketleri külliyattan QtConcurrent havuzunda hazırlanır; GUI iş parçacığı külliyata
// dokunmaz, sonuç yalnız en son başlatılan hazırlığınsa yazılır.
//
// Not (Android KelimeViewModel.notKaydet: sözcük başına birden çok not): sonuç gösterilirken notYaz en yeni notu
// günceller ya da (not yoksa) yeni not yazar; boş metin ve not varsa notu siler. Aranırken (sözcük bilinmiyor) metin o
// bakışın TASLAĞIdır: boş metin taslağı siler, hiçbir notu silmez; dolu taslak o bakışın sonucu kaydedilirken sözcüğe
// YENİ not olarak yazılır (var olan nota dokunmaz; kullanıcının görmediği notun üstüne yazılmaz). Taslak bakışa bağlıdır:
// panel kapansa ya da başka kelimeye geçse de o bakışın sonucu gelince yazılır. Yazılamazsa (sonuç yok, kaydetmeyen kip)
// aramaTaslagiBitti ile geri verilir: panelin taslak deposu (KelimeTaslaklari) saklar, kaydetmeye dönünce taslakIcinBak
// ile yeniden bakılıp yazılır (Görev 9 düzeltme 2). Kaydetmeyen kipte bakış kaydedilmeye de çalışılmaz.
//
// Odaklı düzenleme: not alanı odak alınca notDuzenlemeBasladi o anki hedefi (sözcük, en yeni notun anahtarı ve metni,
// bakış) yakalar; odak kaybındaki notYaz o hedefe yazar: düzenleme sürerken eşitlemeyle başka bir not en yeni olsa da
// onun üstüne yazılmaz, odakta not yoksa yeni not olur, boş metin yalnız yakalanan notu siler, odaktan beri
// değişmeyen metin yazılmaz (arada uzaktan düzenlenen notu ezmez). Aranırken alınan odakta sonuç düzenleme sürerken
// gelirse yazı yeni nottur. ac ve kapat yakalanan hedefi bırakır.
//
// Kök (tasarım 2027-01-01 §1.3): sonuç gösterilirken basılan kelimenin Kubbealtı maddesinin kökleri ayrıca sorulur, gelince satırların
// altına eklenir (üstteki satırlar yerinden oynamaz). Hiçbir kayda girmez; geç gelen başka kelimenin altına düşmez.
//
// Bildirimler: degisti yalnız panelin gösterdiği bir şey (açıklık, kelime, kök, durum, satırlar, sözcük) değişince;
// notDegisti yalnız notMetni değişince (ilgisiz özet değişimi QML not alanını yeniden bağlamaz). Kapalı panelin
// durumu boştur.
//
// Söz öbeği (seçimde 2–6 kelime; tasarım 2026-12-24 §5): öbeğin kendi maddesi çevre metniyle sorulur (SozlukVekili::ifade).
// Gösterilen metin hep sözlüğündür. Durum bu sürede "araniyor"dur ama parçaları beklemez: hemen kayıtsız bakılırlar (Kelimeler'e,
// boyamaya iz düşmez), geldikçe görünürler. Bulunan madde onların yerine geçer; bugünkü sonuç gibi gösterilir ve kaydedilir (not
// alanı da). Cümledeki anlamı başka olan madde anlam diye gösterilmez, kaydına girmez: "anlamı farklı" satırıdır, basınca
// açılır; cümleye uyduğu bilinen madde yoksa parçalar onun üstünde kalır. /v1/ifade'yi tanımayan sunucuda (404) ve ağ yokken önce
// yayımlanmış uygulamanın yolu denenir: bütün öbek /v1/bak'ta (404'te önbellek, sonra ağ; bağlantı yokken yalnız önbellek). O uç
// öbeğin bir kelimesinin maddesini de verebilir: cevap ancak başlıklarından biri bütün öbekse (baslikObeginMi) kabul edilir,
// değilse iz bırakmadan parçalarda kalınır. Öbeğe daha önce (eski sürümde, belki başka maddenin sözcüğünde) not yazılmışsa sozcuk
// ve notMetni parçalarda da odur. 7 ve daha çok kelimede istek gitmez ("uzun"). Panel kapanınca ya da başka kelimeye geçince geç
// gelen parça ve sonuç yok sayılır.

#include "arayuz/OkuyucuDenetleyici.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/PencereSunumu.h"
#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

namespace kelam {

class SozlukVekili;

// Pencere satırlarının QML haritaları: [{tur: "tdv"|"herkul"|"kubbealti"|"eminDegil"|"ilgiliTdv"|"ileti", baslik,
// etiket (satirEtiketi), metin, anlamlar, sayi}]; aynı adlı maddelerde {ayirt}; "parca"da ayrıca {sira, acilir, emin}, "digerMadde"de {site, maddeId}.
// Söz öbeğinde: "obekDurumu" {araniyor}, "parcalarBasligi", "sozlukteYok", "baskaAnlam" {site, maddeId}; maddesinde {buyukBaslik,
// dipnot, yonlendirme}; "kok"ta {site, maddeId} (Lügat paneli ve büyük penceredeki küçük pencere).
QVariantList satirHaritalari(const QList<PencereSatiri>& satirlar);

class LugatDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool acik READ acik NOTIFY degisti)
    Q_PROPERTY(QString kelime READ kelime NOTIFY degisti)        // tıklanan biçim
    // Panelin başlığı: kelime; üstteki mana parçası olduğu bütününse bütünün adı. Not, renk ve taslak hep basılan kelimenindir (kelime).
    Q_PROPERTY(QString baslik READ baslik NOTIFY degisti)
    Q_PROPERTY(QString kok READ kok NOTIFY degisti)              // kokYazisi(gorunen, kelime); üstteki mana bütününse boş
    // "araniyor" | "sonuc" | "bulunamadi" | "ulasilamadi" | "kapali" | "parcalar" (söz öbeğinin parçaları) | "uzun"; panel kapalıyken boş. "kapali": sonuç gelmedi ve
    // sözlük "Sözlüğü kapalı tut"la kapalı (SozlukVekili::agKapali); ileti satırı yok, panel kendi satırını ve
    // "Sözlüğü aç" düğmesini (sozluguAc) gösterir.
    Q_PROPERTY(QString durum READ durum NOTIFY degisti)
    // Seçim, kendi maddesi (henüz) bulunmamış bir söz öbeği: not alanı yok (not sözcüğe yazılır); öbeğin eski notu varsa var.
    Q_PROPERTY(bool obek READ obek NOTIFY degisti)
    Q_PROPERTY(bool sozlukKapali READ sozlukKapali NOTIFY sozlukKapaliDegisti)
    // satirHaritalari
    Q_PROPERTY(QVariantList satirlar READ satirlar NOTIFY degisti)
    Q_PROPERTY(QString sozcuk READ sozcuk NOTIFY degisti)        // kayıtlı sözcük anahtarı; yoksa boş
    // En çok 5, en yeni önce: [{etiket, alinti, kitap, bolum, konum, uzunluk, acilir}]; acilir false: kitap bu
    // bilgisayarda yok (satır edilgin, yereGit bir şey yapmaz)
    Q_PROPERTY(QVariantList yerler READ yerler NOTIFY yerlerDegisti)
    // Kelimenin sayfadaki rengi: "boyali" ("Rengi kaldır") | "kaldirilmis" ("Renklendir") | "" (boyanmaz: maddesi açılmamış,
    // "Bakılan kelimelerin altını çiz" kapalı ya da panel kapalı). Ağa bağlı değildir: ulaşılamadıda da doludur.
    Q_PROPERTY(QString renkDurumu READ renkDurumu NOTIFY degisti)
    Q_PROPERTY(QString notMetni READ notMetni NOTIFY notDegisti)   // sözcüğün en yeni notu

public:
    static constexpr int YER_SINIRI = 5;

    explicit LugatDenetleyici(QObject* ebeveyn = nullptr);   // SozlukVekili::ornek(), ortakKulliyat()
    LugatDenetleyici(SozlukVekili* vekil, std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn = nullptr);
    ~LugatDenetleyici() override;

    // dokunus: SayfaOgesi::kelimeAt'ın haritası. Kelimesi boşsa hiçbir şey yapmaz.
    Q_INVOKABLE void ac(kelam::OkuyucuDenetleyici* okuyucu, const QVariantMap& dokunus);
    Q_INVOKABLE void kapat();                       // seçili işaret kalkar; panel kapanır (taslak bakışla kalır)
    Q_INVOKABLE void maddeAc(const QString& tur);   // "tdv" | "kubbealti" | "ilgiliTdv" → maddeAcIstendi
    Q_INVOKABLE void parcaAc(int sira);             // söz öbeğinin parçasının maddesi → maddeAcIstendi
    // Öbekle aynı adlı öteki madde ya da üstteki mananın altındaki kelimenin maddesi → maddeAcIstendi
    Q_INVOKABLE void digerMaddeAc(const QString& site, const QString& id);
    Q_INVOKABLE void kokMaddesiAc(const QString& maddeId);   // gösterilen kök → maddeAcIstendi
    Q_INVOKABLE void notYaz(const QString& metin);
    Q_INVOKABLE void notDuzenlemeBasladi();         // not alanı odak aldı: yazım hedefi yakalanır
    Q_INVOKABLE void yereGit(int satir);            // → konumaGitIstendi
    // Boyalıysa yazılışın bütün sözcüklerinin (maddesi açılmamış olanlar da) rengini kaldırır, kaldırılmışsa hepsini geri
    // getirir (tasarım 2026-12-24 R1–R3);
    // hiçbir sözcük, bakış, not ya da açılış sayısı silinmez. Kaydetmeyen kipte bir şey yapmaz (panel açıklar).
    Q_INVOKABLE void rengiDegistir();
    // Sözlüğü yeniden açar (SozlukVekili::sozluguAc); panel açıksa aynı kelimeye hemen yeniden bakar.
    Q_INVOKABLE void sozluguAc();
    // Panel açıksa aynı kelimeye yeniden bakar (bağlantı dosyası içe aktarılınca: "ulaşılamadı" sonucu yenilenir).
    Q_INVOKABLE void yenidenBak();
    // Görev 9 düzeltme 2 (I1): panelin son açılışının bakış bilgisi {kelime, kitap, bolum, bas, son, baglam, baglamOfseti,
    // konumJson} (kaydedilmemiş bakış taslağı bununla saklanır); kapalıyken boş.
    Q_INVOKABLE QVariantMap aramaBilgisi() const;
    // Başsız bakış: panel açılmaz, okuyucuya dokunulmaz; `bilgi` (aramaBilgisi'nin haritası) kelimesine bakılır, taslak o
    // bakışın taslağıdır (sonuç gelince bakış kaydedilir, taslak yeni not olarak yazılır; aramaTaslagiBitti). Boş taslak
    // ya da kelime bir şey yapmaz.
    Q_INVOKABLE void taslakIcinBak(const QVariantMap& bilgi, const QString& taslak);

    bool acik() const { return acik_; }
    QString kelime() const { return kelime_; }
    QString baslik() const;
    QString kok() const { return kok_; }
    QString durum() const;
    QVariantList satirlar() const { return satirlar_; }
    QString sozcuk() const { return sozcuk_; }
    QVariantList yerler() const { return yerler_; }
    QString notMetni() const { return notMetni_; }
    QString renkDurumu() const { return renk_; }
    bool obek() const { return obek_ != Obek::Yok; }
    bool sozlukKapali() const;

signals:
    void degisti();
    void notDegisti();
    void yerlerDegisti();
    void sozlukKapaliDegisti();
    void maddeAcIstendi(const QString& site, const QString& maddeId);
    void konumaGitIstendi(const QString& kitap, int bolum, int ham, int uzunluk);
    // Taslaklı bir bakış bitti (Görev 9 düzeltme 2): kelime bakılan biçim, sözcük sonucun sözcük anahtarı (sonuç yoksa boş),
    // metin taslak (kırpılmış). yazildi: taslak yeni not olarak yazıldı; değilse (kaydetmeyen kip, sonuç yok, yazım
    // reddedildi) yazılmadı ve metin çağırana geri verilir (KelimeTaslaklari saklar). Düzeltme 3: yazım denendiyse sinyal
    // veri iş parçacığının sonucu gelince yayılır (m1: yazıldı denmeden önce gerçekten yazıldı). bulunamadi: kelime
    // sözlükte yok (Bulunamadı; Y1: not hiç yazılamaz, kelime değişmeden yeniden bakılmaz).
    void aramaTaslagiBitti(const QString& kelime, const QString& sozcuk, const QString& metin, bool yazildi,
                           bool bulunamadi);

private:
    // Odak alındığındaki yazım hedefi.
    struct NotHedefi {
        quint64 istek = 0;
        QString sozcuk, anahtar, metin;
    };
    struct Istek {
        QString kelime;
        std::optional<BakisYeri> yer;
        QString taslak;   // aranırken yazılan not (kırpılmış; boşsa yok)
        BakIstegi bak;
        std::optional<CevapTuru> ifadeCevabi;   // doluysa /v1/ifade bunu dedi, bütün öbek eski yoldan aranıyor
    };
    // Panelin bildirime konu durumu (degisti yalnız bu değişince).
    struct Gorunum {
        bool acik = false;
        bool obek = false;
        QString kelime, kok, durum, sozcuk, renk;
        QVariantList satirlar;
        bool operator==(const Gorunum&) const = default;
    };
    Gorunum gorunum() const { return {acik_, obek(), kelime_, kok_, durum(), sozcuk_, renk_, satirlar_}; }
    // Önceki görünüm ve not metniyle karşılaştırıp gerekenleri yayar.
    void bildir(const Gorunum& onceki, const QString& oncekiNot);

    static Istek istekKur(const QVariantMap& dokunus, const QString& kitap);
    void bakildi(quint64 istek, const PencereDurumu& gelen);
    // Söz öbeği.
    quint64 bakisIste(const Istek& istek);   // öbekse ifade, değilse bak; bekleyen_'e konur
    void ifadeGeldi(quint64 istek, CevapTuru tur, const IfadeSonucu& s);
    void butunObegeBak(quint64 istek, CevapTuru tur);   // eski yol
    // Taslak geri verilir, panel parçalarda kalır. kesin: sunucu cevap verdi, öbeğin bu anlamda maddesi yok. baska: anlamı
    // başka olan maddeler.
    void maddesizObek(quint64 istek, ObekAramasi arama, bool kesin, const BakSonucu& baska = {});
    // Öbek paneldeyken: bu yazılışla bakılmış ve notu olan sözcük (en son bakılanı); yoksa boş.
    QString obeginNotluSozcugu() const;
    // Sonucun sözcüğünün eski kimliğiyle notu olan sözcük: yönlendiren TDV başlığı önce hedefinin kimliğiyle (hilm → hilim), bütünün
    // yalnız içinde geçtiği Kubbealtı maddesi de TDV'siyle birlikte yazılırdı. Ona bu yazılışla bakılmış olmalı: hedef madde başka
    // kelimenin de sözcüğüdür (Makāsıdü'l-felâsife → GAZZÂLÎ). Yoksa boş.
    QString eskiKimliginNotluSozcugu() const;
    void notuOku();   // sozcuk_'ün en yeni notu
    void kokleriBirak();
    void koklerGeldi(quint64 istek, const QList<KokMaddesi>& kokler);
    void parcalariIste(const BakIstegi& secim);
    void parcaGeldi(qsizetype i, const PencereDurumu& d);
    void obegiBirak();
    // Görünen özetten: sayılar, sözcük, kök, not ve (bakışlar değiştiyse) geçtiği yerler. ozettenYenile değişeni
    // bildirir; ozettenOku bildirmez (çağıran bildirir).
    void ozettenYenile();
    void ozettenOku();
    void rengiOku();   // renk_: görünen özet ve ayardan (bildirmez)
    void yerleriHazirla(const QList<Bakis>& bakislar);
    void satirlariKur();
    void dusenleriYedekle();
    void notuYaz(const QString& metin, const NotHedefi& hedef);

    QPointer<SozlukVekili> vekil_;
    std::shared_ptr<const Kulliyat> kulliyat_;
    QPointer<OkuyucuDenetleyici> okuyucu_;
    QVariantMap dokunus_;   // panelin son açılışı (sozluguAc yeniden bakar)
    QString kitap_;         // son açılışın kitabı (aramaBilgisi)
    bool sozlukKapali_ = false;

    QHash<quint64, Istek> bekleyen_;   // cevabı beklenen bakışlar (eskiler de kaydedilir)
    // Yazımı süren bakış taslakları (taslak kimliği → kelime, sözcük, metin): sonuç gelince aramaTaslagiBitti.
    struct TaslakYazimi {
        QString kelime, sozcuk, metin;
    };
    QHash<QString, TaslakYazimi> taslakYazimlari_;
    quint64 istek_ = 0;                // panelin son bakışı
    bool acik_ = false;
    QString kelime_, kok_, herkul_, sozcuk_, notMetni_, notAnahtari_, renk_;
    std::optional<NotHedefi> notHedefi_;
    PencereDurumu pencere_;

    // Basılan kelimenin sözlükteki kökü (kokSatirlari; kok_ yalnız başlığın yanındaki "→ kök" yazısıdır). Kayda girmez.
    QList<KokMaddesi> kokMaddeleri_;
    quint64 kokIstegi_ = 0;

    // Araniyor: öbeğin maddesi soruluyor (parçaları geliyor); Parcalar: gösterilecek maddesi yok. Bulununca Yok'a döner.
    enum class Obek { Yok, Araniyor, Parcalar, Uzun } obek_ = Obek::Yok;
    QList<ObekParcasi> parcalar_;
    QList<quint64> parcaIstekleri_;   // parcalar_ ile aynı sırada; gelince 0
    QList<KelimeMaddesi> parcaYedekleri_;   // öbeğin cevabındaki kelime maddeleri: kendi bakışı düşen parçanın yerine
    ObekAramasi arama_ = ObekAramasi::Sorulamadi;   // obek_ Araniyor ya da Parcalar iken
    bool eskiUc_ = false;             // öbek /v1/ifade'yi tanımayan sunucuya (ya da bağlantı yokken) soruldu
    BakSonucu baskaAnlam_;            // arama_ AnlamiBaska iken: baskaTdv, baskaKubbealti, digerleri
    QVariantList satirlar_;
    QList<TdvMaddesi> tdvMaddeleri_;   // satirlar_'da TDV metni görünenler (okuma süreleri)

    QVariantList yerler_;
    QStringList yerAnahtarlari_;   // gösterilen (ya da hazırlanan) bakışların anahtarları
    quint64 yerNesli_ = 0;
};

} // namespace kelam
