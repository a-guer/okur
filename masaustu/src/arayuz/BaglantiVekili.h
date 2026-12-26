#pragma once

// "Bağlantıdan ekle" akışı (MD8/MD9, tasarım eki §4): adres → güvenli indirme → önizleme (sunucuya yalnız HTML
// gider) → panel (çıkar / geri al / düzelt / başlık, yazar) → resimler → Ekle: birleştir (B7) → MD5b (B18) →
// `.textpack` → KitapVekili kuyruğu. Android `BaglantiAkisi` ile birebir davranış (Ruling B25).
//
// İş parçacıkları: bütün durum GUI iş parçacığında, bu nesnede tutulur ve yalnız orada değişir. Engelleyen işler
// (indirme, sunucu çağrıları, dosya yazımı) vekilin kendi iş havuzunda koşar ve sonucu kuyruklu çağrıyla, iş
// numarasıyla (nesil) geri verir; eski işin geç gelen sonucu yok sayılır, artığı silinir. Vazgeç süren indirmeyi ve
// sunucu isteğini (uzun yoklama dahil) 25 ms içinde keser.
//
// - Eşitleme kapalıysa (sunucu sağlayıcısı boş döner) ne sayfaya ne sunucuya gidilir: ESITLEME_KAPALI.
// - 403 kitap_onayi_gerekli → onayGerekli() (QML var olan onay penceresini açar) → onayYaniti(true): onay verilir ve
//   aynı HTML yeniden gönderilir; false: akış boşa döner, sunucuya başka çağrı gitmez (K24).
// - Düzeltmeler (K11): aynı anda en çok bir onizlemeMd; uçarken gelenler bekler, yanıttan sonra son hâlleriyle tek
//   istekte gider. Dönen (yalıtılmış) md parçanın md'si olur (Ruling B4). Ekle uçan düzeltmeyi bekler; doğrulanmamış
//   parça varsa (bekleyen düzeltmeler de katılarak) bir kez yeniden önizletir; olmazsa eklemez,
//   hataMetni = ONIZLEME_GUNCELLENEMEDI, durum "hazir" kalır (B13/B19). Olursa da hemen eklemez (Ruling B33): yeni
//   hâl gösterilir, değişen parçalar modelde "guncellendi" olur, hataMetni = ONIZLEME_GUNCELLENDI; ikinci Ekle ekler.
// - Hesap (denetim I-1): iş, önizlemeyi hazırlayan hesaba bağlıdır (KitapSunucusu::sahip). Eşitleme kapanır ya da hesap
//   değişirse düzeltme ve paket gitmez; panel düzenlemeleriyle durur, Ekle ESITLEME_KAPALI der, aynı hesapta sürer.
// - Resimler: taban son adrese, kaynak ona göre çözülür; adres kuralından geçmeyen indiriciye hiç verilmez. İnen resim
//   <kök>/<iş>/r<n>'ye yazılır; boyutu QImageReader::size() ile (çözülmeden) okunur: 40 MP / 16384 kenar üstü ya da
//   kısa kenarı 8 px altı "alınamadı" (B21). Paket yalnız kalan parçaların kullandığı hazır resimleri taşır.
// - Önizleme kimliği alındıysa iş hangi yolla biterse bitsin (hata, zaman aşımı, onay reddi, vazgeç, yeni al, ekleme)
//   onizlemeSil çağrılır (Ruling B23; en iyi çaba). Sunucuya giden istekte sayfa adresi yoktur.
// - Günlüğe hiçbir şey yazılmaz (adres, alan adı, başlık, yol, kimlik).

#include "arayuz/OnizlemeModeli.h"
#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/kitaplarim/KitapSunucusu.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

class QJSEngine;
class QQmlEngine;

namespace kelam {

namespace baglanti {
class SayfaIndirici;
struct IndirilenSayfa;
}

class BaglantiVekili : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // bos | indiriliyor | ayiklaniyor | hazir | ekleniyor | hata
    Q_PROPERTY(QString durum READ durum NOTIFY guncellendi)
    // Alt çubuğun metni: SAYFA_INDIRILIYOR, YAZI_AYIKLANIYOR, RESIMLER_INDIRILIYOR (k/n); başka durumda boş.
    Q_PROPERTY(QString asamaMetni READ asamaMetni NOTIFY guncellendi)
    // "hata"da hatanın metni; "hazir"da son Ekle denemesinin iletisi (ONIZLEME_GUNCELLENEMEDI, ONIZLEME_GUNCELLENDI…)
    // ya da boş.
    Q_PROPERTY(QString hataMetni READ hataMetni NOTIFY guncellendi)
    Q_PROPERTY(QString baslik READ baslik NOTIFY guncellendi)
    Q_PROPERTY(QString yazar READ yazar NOTIFY guncellendi)
    // Alan adı · "~N dk okuma" · "M resim" (adresin kendisi gösterilmez).
    Q_PROPERTY(QString bilgiSatiri READ bilgiSatiri NOTIFY guncellendi)
    Q_PROPERTY(kelam::OnizlemeModeli* parcalar READ parcalar CONSTANT)
    Q_PROPERTY(int resimBitti READ resimBitti NOTIFY guncellendi)
    Q_PROPERTY(int resimToplam READ resimToplam NOTIFY guncellendi)
    Q_PROPERTY(int alinamayanResim READ alinamayanResim NOTIFY guncellendi)
    // Çıkarma, düzeltme ya da başlık/yazar değişikliği var (Vazgeç onay sorar).
    Q_PROPERTY(bool degisti READ degisti NOTIFY guncellendi)
    // Resimler bitti, sınır aşılmadı, güncellenen parça yok, eklenecek metin var.
    Q_PROPERTY(bool eklenebilir READ eklenebilir NOTIFY guncellendi)
    // Birleşik Markdown MD5b'yi aşıyor (YAZI_COK_UZUN; Ekle kapalı).
    Q_PROPERTY(bool cokUzun READ cokUzun NOTIFY guncellendi)
    Q_PROPERTY(bool geriAlinabilir READ geriAlinabilir NOTIFY guncellendi)

public:
    using IndiriciFabrikasi = std::function<std::unique_ptr<baglanti::SayfaIndirici>()>;
    // İş başına sunucu nesnesi; iptal true dönünce süren istek kesilmeli. Eşitleme kapalıysa nullptr. Herhangi bir iş
    // parçacığından çağrılır.
    using SunucuSaglayici = std::function<std::shared_ptr<KitapSunucusu>(const std::function<bool()>& iptal)>;
    using Ekleyici = std::function<void(const QString& paketYolu, const QString& sahip)>;

    // Üretimde main.cpp GuvenliIndirici'yi ve KitapVekili'nin sunucusunu verir; sınamalar sahtelerini. Vekil başka
    // hiçbir yoldan ağ nesnesi kurmaz.
    BaglantiVekili(IndiriciFabrikasi indiriciFabrikasi, SunucuSaglayici sunucu, QObject* ebeveyn = nullptr);
    ~BaglantiVekili() override;

    // QML tekili: main.cpp ornekAyarla ile kurar. Kurulmamışsa (ekran görüntüsü kipi) ağsız bir vekil döner: her al
    // ESITLEME_KAPALI verir.
    static BaglantiVekili* ornek();
    static void ornekAyarla(BaglantiVekili* vekil);
    static BaglantiVekili* create(QQmlEngine*, QJSEngine*);

    // Paket hazır olunca (dosya <kök>/<iş>/<başlık>.textpack), işin hesabıyla (KitapSunucusu::sahip): üretimde
    // KitapVekili::geciciPaketiEkle.
    void ekleyiciAyarla(Ekleyici e) { ekleyici_ = std::move(e); }
    // İş klasörlerinin kökü (varsayılan <önbellek>/baglanti). İş yokken değiştirilir.
    void kokAyarla(const QString& kok);
    QString kok() const { return kok_; }
    // Sınamalar: önizleme bekleme süresi (ONIZLEME_SURESI) ve yoklama arası.
    void zamanlamaAyarla(int onizlemeMs, int yoklamaMs)
    {
        onizlemeMs_ = onizlemeMs;
        yoklamaMs_ = yoklamaMs;
    }
    // Açılışta: kökte 24 saatten eski artıklar silinir (süren iş hariç); iş havuzunda, engellemez.
    void supur();
    // Sınamalar: havuzdaki işler bitene dek bekler (en çok ms).
    bool islerBitti(int ms);

    QString durum() const { return durum_; }
    QString asamaMetni() const;
    QString hataMetni() const;
    QString baslik() const;
    QString yazar() const;
    QString bilgiSatiri() const;
    OnizlemeModeli* parcalar() const { return model_; }
    int resimBitti() const;
    int resimToplam() const;
    int alinamayanResim() const;
    bool degisti() const;
    bool eklenebilir() const;
    bool cokUzun() const;
    bool geriAlinabilir() const;

    // Akışı adres için baştan başlatır (süren iş bırakılır).
    Q_INVOKABLE void al(const QString& adres);
    // Alanın altındaki hata (panel açılmadan); boş girdi ve geçerli adres boş.
    Q_INVOKABLE QString adresDenetle(const QString& adres) const;
    Q_INVOKABLE void parcaCikar(int i);
    // Son çıkarmayı geri alır (yığın sınırsız).
    Q_INVOKABLE void geriAl();
    // "Çıkarıldı · Geri al" şeridi: yalnız i'yi geri koyar; öbür çıkarmalar sırasıyla kalır.
    Q_INVOKABLE void geriKoy(int i);
    // Hemen "guncelleniyor"; sunucu yeniden çizince yalıtılmış md ve bloklar, olmazsa "guncellenemedi" (düzeltme
    // korunur). Boş metin parçayı çıkarır (geri alınabilir).
    Q_INVOKABLE void parcaDuzenle(int i, const QString& md);
    // Ruling B28 (B4): panel inmiş resmi çözemedi → hâli "alinamadi", dosyası silinir, alınamayan sayısına girer,
    // pakete girmez (Markdown'da açıklaması kalır). Kullanıcı değişikliği sayılmaz; yalnız hazır resim, bilinmeyen
    // kimlik ve ekleme sürerken etkisiz.
    Q_INVOKABLE void resimAlinamadi(const QString& kimlik);
    Q_INVOKABLE void baslikYaz(const QString& baslik);
    Q_INVOKABLE void yazarYaz(const QString& yazar);
    Q_INVOKABLE void ekle();
    // İstekler kesilir, indirilenler silinir, önizleme silinir; hiçbir şey eklenmez.
    Q_INVOKABLE void vazgec();
    // Hata ekranındaki "Yeniden dene": aynı adresle baştan.
    Q_INVOKABLE void yenidenDene();
    Q_INVOKABLE void onayYaniti(bool kabul);

signals:
    void guncellendi();
    void onayGerekli();

private:
    struct Is;
    struct IsIptali;
    struct OnayBekleyen;
    struct ResimYazimi;
    using MdSonucu = std::optional<QHash<QString, baglanti::Parca>>;

    // GUI iş parçacığında.
    void birak();
    void bitir(quint64 n, const QString& durum, const QString& hata = {});
    void yayinla(quint64 n, const QString& durum);
    void durumKoy(const QString& durum, const QString& hata = {});
    void yayinlaIs();
    void kimlikKoy(quint64 n, const QString& kimlik);
    void onayIste(quint64 n, std::shared_ptr<OnayBekleyen> bekleyen);
    void hazirla(quint64 n, const QString& sahip, const baglanti::OnizlemeSonucu& sonuc, const QString& klasor,
                 const QUrl& sayfa,
                 std::shared_ptr<baglanti::SayfaIndirici> indirici);
    void resimIlerleme(quint64 n, int bitti);
    void resimlerBitti(quint64 n, const QString& klasor, const QList<ResimYazimi>& sonuclar);
    void mdGonder(bool ekleIcin, const QList<QPair<QString, QString>>& gidecek);
    void mdBitti(quint64 n, bool ekleIcin, const QList<QPair<QString, QString>>& gidecek, const MdSonucu& sonuc);
    void uygula(const QList<QPair<QString, QString>>& gidecek, const MdSonucu& sonuc);
    void ekleSurdur();
    void paketle();
    void paketYazildi(quint64 n, const QString& klasor, const QString& hedef, bool yazildi);
    void geriDon(const QString& uyari);
    void parcalarDegisti();
    template <class F>
    void isle(F&& blok);
    QString birlesik() const;
    bool eklenebilirIc() const;
    void silmeyeGonder(const QString& klasor, const QString& kimlik);

    // İş havuzunda.
    template <class F>
    void havuzda(F&& is);
    template <class F>
    void gonder(F&& f);
    void onizle(quint64 n, std::shared_ptr<IsIptali> si, std::shared_ptr<KitapSunucusu> s,
                std::shared_ptr<baglanti::SayfaIndirici> ind, std::shared_ptr<baglanti::IndirilenSayfa> sayfa,
                bool onayVerildi);
    OnizlemeYaniti bekle(quint64 n, IsIptali& iptal, KitapSunucusu& s, OnizlemeYaniti y);
    MdSonucu mdIste(quint64 n, const QString& sahip, std::shared_ptr<IsIptali> iptal,
                     const QList<QPair<QString, QString>>& gidecek);
    std::shared_ptr<IsIptali> altIptal(const std::shared_ptr<IsIptali>& ust) const;
    std::function<bool()> iptalIslevi(const std::shared_ptr<IsIptali>& iptal) const;
    bool iptalMi(const IsIptali& iptal) const;

    IndiriciFabrikasi indiriciFabrikasi_;
    SunucuSaglayici sunucu_;
    Ekleyici ekleyici_;
    QString kok_;
    int onizlemeMs_ = baglanti::ONIZLEME_SURESI_MS;
    int yoklamaMs_ = 500;
    OnizlemeModeli* model_;

    QString durum_ = QStringLiteral("bos");
    QString hata_;
    QString sonGirdi_;
    quint64 nesil_ = 0;
    std::unique_ptr<Is> is_;
    std::shared_ptr<IsIptali> iptal_;
    std::shared_ptr<OnayBekleyen> onayBekleyen_;
    QString sunucuKimligi_;
    QString aktifKlasor_;
    std::shared_ptr<std::atomic<bool>> kapaniyor_;
    QThreadPool havuz_;
};

} // namespace kelam
