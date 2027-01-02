#pragma once

// Kitap sunucusu uçları (server/kitaplik.py, /v1/kitap...). Çağrılar eşzamanlıdır ve veri/aktarım iş
// parçacığında yapılır (GUI iş parçacığında asla). Hata: KitapHatasi (kullaniciMetni kullanıcıya gösterilebilir;
// token, yol ve dosya adı içermez).

#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/kitaplarim/GrupKitaplari.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUrl>

#include <optional>
#include <stdexcept>
#include <utility>

namespace kelam {

class KitapHatasi : public std::runtime_error {
public:
    KitapHatasi(QString kod, QString kullaniciMetni, int durum = 0);
    QString kullaniciMetni;
    // sunucu hata kodu ("kota_doldu"...), ağ hatasında "ag", anlaşılmayan yanıtta "yanit", yerel denetimde "yerel"
    QString kod;
    int durum = 0;    // HTTP durumu (yoksa 0)
};

// K1 hata kodunun kullanıcıya görünen metni (KitapMetinleri); tanınmayan kod → SUNUCU_HATASI (sunucu yanıt verdi:
// SUNUCUYA_ULASILAMADI yalnız ağ hatasının metnidir).
QString kitapHataMetni(const QString& sunucuKodu);
// 413 `kota_doldu`'nun metni, sunucunun bildirdiği kotayla (A1 m6; kota ayarlanabilir, sabit "5 GB" değil): "5 GB",
// "2,5 GB", 1 GiB'tan küçükse "500 MB". Kota bilinmiyorsa (<= 0) sayısız KOTA_DOLDU. Android `kotaDolduMetni` ile aynı.
QString kotaDolduMetni(qint64 kota);

struct OnayDurumu {
    int surum = 0;
    bool kabul = false;
    qint64 kullanim = 0, kota = 0;
};

// Dosyaya sahip olma sorusu (G7): içerik sunucuda var; istemci dosyayı yüklemek yerine sha256(tuz ‖ aralıkların
// baytları, sırayla) ile yanıtlayabilir. Tek kullanımlıktır.
struct Kanit {
    QByteArray tuz;                                  // 16 bayt
    QList<std::pair<qint64, qint64>> araliklar;      // (ofset, uzunluk)
};

struct YuklemeBaslangici {
    bool var = false;       // sunucuda aynı içerik zaten var; kitap kullanıcıya eklendi
    QString kitap, yuklemeId;
    qint64 alinan = 0;
    std::optional<Kanit> kanit = std::nullopt;   // yoksa (ya da yanıttaki biçimi bozuksa) dosya yüklenir
};

struct ParcaSonucu {
    qint64 alinan = 0;
    QString kitap;          // son parça kabul edildiyse kitap kimliği
    bool uyusmazlik = false;   // 409 ofset_uyusmuyor: `alinan` sunucudaki gerçek ofset
};

struct KitapDurumuYaniti {
    QString durum, hata, asilAdi;
    qint64 asilBoyutu = 0;
};

struct PaketDosyasi {
    QString yol, sha256;
    qint64 boyut = 0;
};

struct PaketManifesti {
    QString paketOzeti;
    int bicimSurumu = 0;
    QList<PaketDosyasi> dosyalar;
};

// Bağlantıdan ekle önizlemesi (MD9, tasarım eki §6.1; Ruling B20). hazir: 200, sonuc sunucunun ham sonucu
// (onizlemeAyristir okur). Değilse 202: iş sürüyor, kimlik ile onizlemeAl sorulur. kimlik işin kimliğidir (200'de
// X-Onizleme-Kimlik başlığından, 202'de gövdeden; biçimi bozuksa boş); iş bitince onizlemeSil ile silinir.
struct OnizlemeYaniti {
    bool hazir = false;
    QString kimlik;
    QJsonObject sonuc;
};

// `…/paket` yanıtı → manifest; beklenen biçimde değilse KitapHatasi "yanit".
PaketManifesti paketManifesti(const QJsonObject& yanit);
// Paket dosyasının adres parçası: "dosya/<yol>?ofset=<n>" (yolun her parçası kaçışlı).
QString paketDosyasiYolu(const QString& yol, qint64 ofset);

// Hazır paketin geldiği yer (paketIndir yalnız bunu ister): okurun kitap uçları ya da Okur Sunum'un salt okunur uçları.
// Hata: KitapHatasi.
class PaketKaynagi {
public:
    virtual ~PaketKaynagi() = default;
    virtual PaketManifesti paket(QString kitap) = 0;
    virtual QByteArray dosyaParcasi(QString kitap, QString yol, qint64 ofset) = 0;
};

class KitapSunucusu : public PaketKaynagi {
public:
    // Bağlantının hesabı (VeriServisi::SunucuKimligi::sahip); nesneyi kuran yazar. Yarım iş başka hesaba gitmesin (I-1).
    QString sahip;
    virtual OnayDurumu onayDurumu() = 0;
    virtual void onay(bool kabul) = 0;
    virtual YuklemeBaslangici yuklemeBaslat(QString sha256, qint64 boyut, QString ad, QString bicim) = 0;
    virtual ParcaSonucu parcaGonder(QString yuklemeId, qint64 ofset, QByteArray parca) = 0;
    // Yarım yüklemeyi bırakır: sunucu parçaları siler, oturum kullanıcının açık yükleme sınırından düşer (bilinmeyen:
    // 404).
    virtual void yuklemeIptal(QString yuklemeId) = 0;
    virtual KitapDurumuYaniti durum(QString kitap) = 0;
    virtual QByteArray asilParcasi(QString kitap, qint64 ofset) = 0;
    virtual void sil(QString kitap) = 0;

    // ---- PDF (Aşama 3) ----
    // PDF'in sayfasının (1'den) görüntüsü (`GET …/sayfa/<n>.webp`, WebP baytları; "Aslını göster"). Görüntüsü olmayan
    // sayfa 404 `sayfa_yok` → SAYFA_GORUNTUSU_YOK. 1–SAYFA_NUMARASI_AZAMI dışındaki numara sunucuya gitmez (aynı metin).
    virtual QByteArray sayfaGoruntusu(const QString& kitap, int sayfa) = 0;
    // Bu kullanıcının kitabın başlığını/yazarını düzenlemesi (`POST …/bilgi`, S20; yalnız kendi kaydı değişir). Değerler
    // gövdeye olduğu gibi gider (temizliği sunucu yapar); boş alan kitabın kendi bilgisine döner. Yeni ad kayıtla gelir.
    virtual void bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar) = 0;

    // Sunucunun sayfa deseni `[1-9][0-9]{0,3}`.
    static constexpr int SAYFA_NUMARASI_AZAMI = 9999;

    // ---- grupla paylaşma (Aşama 4) ----
    // Dosya kanıtının yanıtı (ozet: 64 küçük harf hex) → kitap kimliği. 400 kanit_uyusmuyor ve 409 kanit_gecersiz:
    // aynı oturum tam yüklemeyle sürer.
    virtual QString kanitGonder(QString yuklemeId, QString ozet) = 0;
    // Yinelenirse yalnız görünen ad değişir.
    virtual void paylas(QString kitap, QString ad) = 0;
    // Döner: kitabı başka biri de paylaşıyor (Gruptan rafında kalır).
    virtual bool birak(QString kitap) = 0;
    // Gruptaki kitabı kitaplığa ekler → kitap kimliği. 404: artık paylaşılmıyor (GRUPTAN_KALKMIS).
    virtual QString ekle(QString kitap) = 0;
    // surum: eldeki listenin damgası (yoksa boş); nullopt: liste değişmedi.
    virtual std::optional<GrupListesi> grupKitaplari(QString surum) = 0;
    // Kapağın [ofset]'ten başlayan en çok 4 MiB'ı (sonunda boş).
    virtual QByteArray grupKapagi(QString kitap, qint64 ofset) = 0;

    // ---- Bağlantıdan ekle önizlemesi (MD9; server/onizlemeler.py) ----
    // POST /v1/kitap/onizleme[?kodlama=…]: istemcinin indirdiği sayfanın ham HTML'i (sayfanın adresi gitmez). Hatalar
    // KitapHatasi koduyla (onizleme_bos, yazi_cok_uzun, onizleme_sinirli, onizleme_hazirlanamadi, bad_onizleme,
    // sayfa_cok_buyuk, not_found, kitap_onayi_gerekli). Yanıt sınırı ONIZLEME_YANITI_AZAMI.
    virtual OnizlemeYaniti onizlemeBaslat(const QByteArray& html, const QString& kodlama) = 0;
    // GET /v1/kitap/onizleme/<kimlik> (uzun yoklama, en çok 20 sn). Biçimi bozuk kimlik sunucuya gitmez (404 not_found).
    virtual OnizlemeYaniti onizlemeAl(const QString& kimlik) = 0;
    // POST /v1/kitap/onizleme/md: {"surum": 1, "parcalar": [{kimlik, md}]}. Yanıttaki her parça sunucunun yalıtılmış
    // md'sini, bayraklarını ve bloklarını taşır.
    virtual OnizlemeYaniti onizlemeMd(const QJsonArray& parcalar) = 0;
    // DELETE /v1/kitap/onizleme/<kimlik>; bilinmeyen kimlik (404) da başarıdır, bozuk kimlik gitmez.
    virtual void onizlemeSil(const QString& kimlik) = 0;

    // Sunucu sonucu en çok 16 MiB (ONIZLEME_CIKTI_MAX); 20 MiB'a dek okunur.
    static constexpr qint64 ONIZLEME_YANITI_AZAMI = 20LL * 1024 * 1024;
};

class HttpKitapSunucusu : public KitapSunucusu {
public:
    HttpKitapSunucusu(QUrl sunucu, QString token, int zamanAsimiMs = 60000, AgIptali iptal = {});
    ~HttpKitapSunucusu() override;

    OnayDurumu onayDurumu() override;
    void onay(bool kabul) override;
    YuklemeBaslangici yuklemeBaslat(QString sha256, qint64 boyut, QString ad, QString bicim) override;
    ParcaSonucu parcaGonder(QString yuklemeId, qint64 ofset, QByteArray parca) override;
    void yuklemeIptal(QString yuklemeId) override;
    KitapDurumuYaniti durum(QString kitap) override;
    PaketManifesti paket(QString kitap) override;
    QByteArray dosyaParcasi(QString kitap, QString yol, qint64 ofset) override;
    QByteArray asilParcasi(QString kitap, qint64 ofset) override;
    void sil(QString kitap) override;
    QByteArray sayfaGoruntusu(const QString& kitap, int sayfa) override;
    void bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar) override;
    QString kanitGonder(QString yuklemeId, QString ozet) override;
    void paylas(QString kitap, QString ad) override;
    bool birak(QString kitap) override;
    QString ekle(QString kitap) override;
    std::optional<GrupListesi> grupKitaplari(QString surum) override;
    QByteArray grupKapagi(QString kitap, qint64 ofset) override;
    OnizlemeYaniti onizlemeBaslat(const QByteArray& html, const QString& kodlama) override;
    OnizlemeYaniti onizlemeAl(const QString& kimlik) override;
    OnizlemeYaniti onizlemeMd(const QJsonArray& parcalar) override;
    void onizlemeSil(const QString& kimlik) override;

    static constexpr int ONAY_SURUMU = 1;

private:
    template <class F>
    auto cevir(F&& is) -> decltype(is());
    qint64 bilinenKota();   // onay ucunun bildirdiği kota; sorulamazsa 0

    JsonIstemcisi istemci_;
    const QString token_;
};

} // namespace kelam
