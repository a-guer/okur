#pragma once

// Okuma süreleri, gün başına bir dosya: <veriDizini>/kayit/sure-<gün>-<parça>.json (kayıt tasarımı §4; telefonun
// SureDeposu.kt'siyle aynı biçim ve kurallar). ekle() yalnız bellekteki tabloya dokunur; dosyayı yalnız yazıcı iş parçacığı
// okur ve yazar. Nesne kurulunca dizin oluşmaz. Süre paylaşımı kapalıyken nesne kurulmaz (dosyaVar() kurmadan bakar).
//
// `parca` dosya ilk açılırken üretilir: veri temizliğinden sonra yeni parça açılır, sunucudaki eski parça ezilmez. `sira` her
// yazımda artar; gönderilen kutu günün tamamı olduğundan yinelenmesi zararsızdır. İşlevler her iş parçacığından çağrılabilir;
// "bekler" denenler GUI iş parçacığından çağrılmaz.

#include "cekirdek/ArkaYazici.h"
#include "cekirdek/okuma/SureSayaci.h"

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace kelam {

// Gönderilecek gün: metin dosyanın tamamıdır (en çok 60 KB, UTF-8) ve `sureler:<hesap>` bağlamıyla mühürlenip kutu olur.
struct BekleyenGun {
    QString gun;
    QString parca;
    int sira = 0;
    QByteArray metin;
    bool operator==(const BekleyenGun&) const = default;
};

class SureDeposu {
public:
    static constexpr qint64 YAZIM_ARALIGI_MS = 60'000;
    static constexpr int OMUR_GUN = 30;          // gönderilemeyen gün bu kadar bekler
    static constexpr int SAYFA_AZAMI = 600;      // günde ayrı satır; fazlasının süresi "diger"e
    static constexpr int MADDE_AZAMI = 300;
    static constexpr int METIN_AZAMI = 60'000;   // aşarsa en kısa süreli maddeler "diger"e

    // Boş verilen saatler sistemindir. yazici verilmezse deponun kendi iş parçacığı olur.
    explicit SureDeposu(QString dizin, std::function<qint64()> saat = {}, std::function<QTimeZone()> bolge = {},
                        std::function<qint64()> tekduze = {}, std::shared_ptr<ArkaYazici> yazici = {});
    // Sıradaki yazımlar bitirilir; kaydet() edilmemiş süre yazılmaz.
    ~SureDeposu();
    SureDeposu(const SureDeposu&) = delete;
    SureDeposu& operator=(const SureDeposu&) = delete;

    void ekle(const QString& hesap, const SureParcasi& parca);

    // Bellektekini arka planda dosyaya geçirir; beklemez. zorla değilse (sayfa bırakılırken) en sık 60 saniyede bir; arkaya
    // geçerken, kitap kapanırken ve bildirimden önce zorla.
    void kaydet(bool zorla);

    // Hesabın gönderilmemiş günleri, eskiden yeniye. Bekler.
    QList<BekleyenGun> bekleyenler(const QString& hesap);
    // Sunucu bu parçayı sira'sına dek aldı (ya da geçersiz saydı). Biten günün dosyası silinir. Bekler.
    void gonderildi(const QString& gun, const QString& parca, int sira);
    // Hesap izni geri aldı: yalnız onun bellekteki ve cihazdaki süreleri silinir; izin hesabındır, bu bilgisayarda oturum açmış
    // öbür hesabın bekleyen günleri durur. Bekler.
    void sil(const QString& hesap);

    // Depoyu kurmadan: dizinde süre dosyası var mı.
    static bool dosyaVar(const QString& dizin);

private:
    struct GunTablosu;
    struct GunDosyasi;
    using Anahtar = std::pair<QString, QString>;   // hesap, gün

    // Yalnız yazıcı iş parçacığında:
    void bekleyeniYaz();
    void temizle();
    bool bittiMi(const GunDosyasi& g) const;
    QDate bugun() const;
    QStringList dosyalar(const QString& kalip) const;
    std::optional<GunDosyasi> oku(const QString& ad) const;
    bool yaz(GunDosyasi& g) const;

    const QString dizin_;
    const std::function<qint64()> saat_;
    const std::function<QTimeZone()> bolge_;
    const std::function<qint64()> tekduze_;

    QMutex kilit_;   // aşağıdaki üçü
    QMap<Anahtar, std::shared_ptr<GunTablosu>> bekleyen_;   // daha dosyaya geçmemiş süreler
    std::optional<qint64> sonYazim_;
    QMap<QString, int> nesil_;   // hesap → sil() sayısı: ondan önce alınmış, yazılamamış süre geri konmasın

    QDate temizlenenGun_;   // yazıcı iş parçacığında: eskilerin en son silindiği okuma günü

    std::shared_ptr<ArkaYazici> yazici_;
};

} // namespace kelam
