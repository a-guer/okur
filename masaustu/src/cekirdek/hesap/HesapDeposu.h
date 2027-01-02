#pragma once

// Bu kurulumun sunucu bağlantısı (veri iş parçacığında; Depo ve SirDeposu ile). Gizli olanlar SirDeposu'nda:
// token `cihaz-tokeni`, özel anahtar `okuyucu-anahtari`. Gizli olmayanlar `durum`'da:
//   hesap.kullanici (userId), hesap.sunucu_cihaz (sunucunun "c…" kimliği), hesap.ad, hesap.cihaz_adi, hesap.sunucu,
//   hesap.onay_zamani (veri paylaşım onayı, ms), hesap.okuyucu_anahtari (açık nokta, base64; parmak izi için),
//   hesap.reddedildi ("1": sunucu 401 verdi, token silindi),
//   hesap.sunum_izni ("1": sunucuya göre "Sunumda görünsün" açık), hesap.sunum_adi (burada verilen ad),
//   hesap.sunum_belirsiz ("1": açma isteği gönderildi, sonucu öğrenilemedi; izin sunucuda açık olabilir).
// Sunuma kapatma isteği hesap.* DIŞINDA, hesaba bağlı: sunum.kapatma.<userId>. Sunucu onaylayınca silinir; çıkışta ve hesap
// değişiminde kalır, yalnız o hesabın bağlantısıyla gider.
// Takip'in imzalı profilinden (profilUygula): hesap.ad onun adıyla değişir, hesap.kullanici_adi (Takip'teki kullanıcı adı;
// okuyucunun kendi adını değiştirmesi için, Android "Adı değiştir"), hesap.profil_surumu (son bakılan sunucu sürümü).
// Uygulanan profilin imza zamanı hesap.* DIŞINDA, hesaba bağlı: profil.ad_zamani.<userId> (çıkış ve yeniden bağlanma
// eski adı geri getiremez; Android ImzaliZamanlar).
// Bağlı = hesap.kullanici ve token var. Token ve özel anahtar yalnız dönen Kimlik'te ve SirDeposu'nda durur;
// HesapBilgisi (GUI'ye giden) onları taşımaz.

#include "cekirdek/depo/Depo.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/hesap/SirDeposu.h"

#include <QByteArray>
#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <optional>
#include <utility>

namespace kelam {

struct HesapBilgisi {
    bool bagli = false;
    bool reddedildi = false;        // 401 sonrası (token silindi, hesap.* duruyor)
    bool kimlikOkunamadi = false;   // hesap.* var, token yok ve reddedilmedi (anahtar zinciri bu oturumda yok vb.)
    bool kimlikBekleniyor = false;  // hesap.* var, token'ın yanıtı gelmedi (macOS izin penceresi açık): yeniden denenir
    QString kullanici, ad, cihazAdi, sunucuCihaz, parmakIzi;
    // Sırların durduğu yer (SirTuru): "anahtarZinciri", "dosya", "oturum"; sır deposu henüz kurulmadıysa boş.
    QString sirDeposu;
    QUrl sunucu;
    qint64 onayZamani = 0;
    QStringList yetenek;            // sunucunun bu bağlantıda son yanıtında aldığını söylediği kayıtlar (eski sunucuda boş)
    bool sunumAcik = false;         // "Sunumda görünsün" sunucuda açık ve kapatılması istenmemiş
    bool sunumKapaniyor = false;    // kapatma isteği sunucuya daha ulaşmadı
    bool sunumBelirsiz = false;     // açma isteğinin sonucu öğrenilemedi: izin sunucuda açık olabilir, "kapalı" denmez
    QString sunumAdi;               // açıkken: bu bilgisayarda verilen ad (öbür cihazda açıldıysa boş)
    QString hesapSatiri() const;    // "<ad> · <cihaz adı>" (eksikler "Hesap" / "Bu bilgisayar")
    bool operator==(const HesapBilgisi&) const = default;
};

// VeriServisi::kayitOl'un sonucu (GUI'ye). Token taşımaz.
struct KayitSonucu {
    // HesapDegisimi: kod başka hesabındı ve eski hesabın sunucuda olduğu bilinmeyen notları var; hiçbir şey yazılmadı, yanıt bekleniyor
    // (VeriServisi::hesapDegisiminiYanitla).
    enum class Tur { Tamam, Sunucu, Ag, Yerel, HesapDegisimi };
    Tur tur = Tur::Yerel;
    int durum = 0;          // Sunucu: HTTP durumu
    QString kod, ileti;     // Sunucu: error/message; Yerel: ekrandaki metin
    HesapBilgisi hesap;     // Tamam
    int silinecekNot = 0;   // HesapDegisimi
    bool kanitsiz = false;  // HesapDegisimi: sayı kesin değil (EsitlemeMotoru::silinecekNotlar)
};

class HesapDeposu {
public:
    static inline const QString TOKEN = QStringLiteral("cihaz-tokeni");
    static inline const QString OZEL_ANAHTAR = QStringLiteral("okuyucu-anahtari");
    static inline const QString ONEK = QStringLiteral("hesap.");
    static inline const QString KULLANICI = QStringLiteral("hesap.kullanici");
    static inline const QString SUNUCU_CIHAZ = QStringLiteral("hesap.sunucu_cihaz");
    static inline const QString AD = QStringLiteral("hesap.ad");
    static inline const QString CIHAZ_ADI = QStringLiteral("hesap.cihaz_adi");
    static inline const QString SUNUCU = QStringLiteral("hesap.sunucu");
    static inline const QString ONAY_ZAMANI = QStringLiteral("hesap.onay_zamani");
    static inline const QString OKUYUCU_ANAHTARI = QStringLiteral("hesap.okuyucu_anahtari");
    static inline const QString REDDEDILDI = QStringLiteral("hesap.reddedildi");
    static inline const QString KULLANICI_ADI = QStringLiteral("hesap.kullanici_adi");
    static inline const QString PROFIL_SURUMU = QStringLiteral("hesap.profil_surumu");
    static inline const QString YETENEK = QStringLiteral("hesap.yetenek");
    static inline const QString SUNUM_IZNI = QStringLiteral("hesap.sunum_izni");
    static inline const QString SUNUM_ADI = QStringLiteral("hesap.sunum_adi");
    static inline const QString SUNUM_BELIRSIZ = QStringLiteral("hesap.sunum_belirsiz");
    static inline const QString SUNUM_KAPATMA_ONEKI = QStringLiteral("sunum.kapatma.");
    static inline const QString AD_ZAMANI_ONEKI = QStringLiteral("profil.ad_zamani.");

    // sirlar boş olabilir (sırsız: hiçbir zaman bağlı değil).
    HesapDeposu(Depo& depo, SirDeposu* sirlar);

    // Yalnız hesap.* (sırlara dokunmaz): bagli ve kimlikOkunamadi false.
    HesapBilgisi bilgi() const;
    // hesap.* ve (hesap varsa) token. Kimlik yalnız bağlıyken ve token sırrının hesabı hesap.kullanici ise.
    // SQL hatasında DepoHatasi.
    std::pair<HesapBilgisi, std::optional<Kimlik>> yukle();
    // Yeni bağlantı: önce eski hesap.* silinip kalıcılaşır, sonra sırlar (token kendi hesabına bağlı JSON, özel
    // anahtar), en son hesap.* tek işlemde (kullanıcı en son). Yarıda kalan deneme bağlı görünmez ve önceki hesabı
    // yeni token'la eşleyemez. false: sır yazılamadı (eski bağlantı da düşmüştür). SQL hatasında DepoHatasi.
    // ayniIslemde: hesap.* ile aynı işlemde yapılacak depo işi (hesap değişiminin silmeleri); fırlatırsa hiçbiri yazılmaz.
    bool kaydet(const Kimlik& kimlik, qint64 onayZamani, const OkuyucuAnahtari::Cift& anahtar,
                const std::function<void()>& ayniIslemde = {});
    // 401: token silinir, hesap.reddedildi = "1"; veri ve hesap.* kalır.
    void reddedildi();
    // Çıkış: token, özel anahtar, bozuk sır dosyası yedekleri ve bütün hesap.* silinir; veri kalır.
    void cikis();
    // Orman Takip'in imzalı okuyucu profili (Android ForestSyncEngine.applyProfile + ForestServerClient.openProfile/
    // profilAyristir). gelen: GET v1/inbox yanıtı. "profile" {revision, box} yoksa ya da revision hesap.profil_surumu'ndan
    // büyük değilse hiçbir şey yapılmaz. Kutu okuyucunun özel anahtarıyla (ozelDer, PKCS#8 DER; saklanmaz) açılıp
    // yöneticinin (yoneticiNoktasi) imzasıyla, ikisi de "profile:<hesap.kullanici>" bağlamında doğrulanır; içerik
    // {"name", "username", "issuedAt"}. Açılmaz, imza geçersiz, ad (kırpılmış) boş ya da issuedAt bu hesapta uygulanandan
    // büyük değilse sessizce yok sayılır (ad değişmez). Uygunsa hesap.ad, (boş değilse) hesap.kullanici_adi ve imza zamanı
    // yazılır. revision her durumda yazılır (o sürüm yeniden açılmaz); hepsi tek işlemde. true: ad uygulandı.
    // Günlüğe ad, kullanıcı adı ya da kutu yazılmaz. SQL hatasında DepoHatasi.
    bool profilUygula(const QJsonObject& gelen, const QByteArray& yoneticiNoktasi, const QByteArray& ozelDer);
    // Gelen kutusu biçimindeki yanıtın "yetenek" listesi (yoksa boş: eski sunucu) ve "sunumIzni". true: biri değişti. Bekleyen
    // kapatmaya dokunmaz; açmanın belirsizliğini bitirir. SQL hatasında DepoHatasi.
    bool yetenekUygula(const QJsonObject& gelen);
    // Açma isteği gidiyor (true) ya da kesin reddedildi (false). İstekten ÖNCE yazılır; yazılamazsa istek gitmez:
    // uygulama yanıtı alamadan kapansa da belirsizlik kalır. Onu sunucunun söylediği bitirir (yetenekUygula, sunumAcildi,
    // sunumKapandi, sunumIzniBitti). SQL hatasında DepoHatasi.
    void sunumBelirsizYaz(bool belirsiz);
    // Sunucunun onayladığı izin: açılınca ad da yazılır, kapanınca o hesabın bekleyen kapatması düşer. SQL hatasında DepoHatasi.
    void sunumAcildi(const QString& ad);
    void sunumKapandi(const QString& kullanici);
    void sunumKapatmaIste(const QString& kullanici);
    // Eşitleme sunucuda kapandı: izin onunla bitti (bekleyen kapatma yine gider). true: açıktı ya da belirsizdi.
    bool sunumIzniBitti();

private:
    void sunumYaz(bool acik, const QString& ad);
    Depo& depo_;
    SirDeposu* sirlar_;
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::HesapBilgisi)
Q_DECLARE_METATYPE(kelam::KayitSonucu)
