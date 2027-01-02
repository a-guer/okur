#pragma once

// Bir kişinin sunumda görünen verisi. Kayıtlar yalnız bellekteki bir Depo'da durur (KisiKayitlari; SunumIscisi'nin iş
// parçacığında), ekranlar ondan kurulan değişmez özeti (KisiOzeti) okur. Diske hiçbir şey yazılmaz.
//
// Sunucu bütün tarihleri gün başına indirir (server/sunum.py): gün içindeki sıra kaydın seq'idir. Bu yüzden özet,
// Okur'un hazır özetlerinden (IsaretOzeti, SozlukOzeti: sıra bilmezler) değil aynı belge çözücülerinden kurulur; görünme
// kuralları aynıdır (sözcüğü olmayan bakış ve kelime notu görünmez).
//
// "Listeden çıkar" denmiş kelimeler (tdv_gizli) özete hiç girmez: bakışları ve notlarıyla birlikte.

#include "cekirdek/anytype/KitapOzellikleri.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/esitleme/EsitlemeSunucusu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QSet>
#include <QString>

#include <memory>
#include <optional>

namespace kelam::sunum {

struct KisiNotu {
    Isaret isaret;
    qint64 seq = 0;
    bool bolumNotu() const { return isaret.tur == TUR_BOLUM; }
    bool notAl() const;   // "Not al" ile düşülmüş: metin boyanmaz, işareti cümlenin sonundadır
};

struct KisiBakisi {
    Bakis bakis;
    qint64 seq = 0;
};

struct KisiKelimeNotu {
    SozcukNotu icerik;
    qint64 seq = 0;
};

// Kişinin bir kitaptaki izleri. Listeler yeniden eskiye: gün, sonra seq.
struct KisiKitabi {
    QList<KisiNotu> notlar;                        // vurgu, altı çizili, "Not al" notu, bölüm notu
    QList<KisiBakisi> bakislar;
    QHash<int, QList<qsizetype>> bolumNotlari;     // bölüm → notlar'daki sıralar
    QHash<int, QList<qsizetype>> bolumBakislari;   // bölüm → bakislar'daki sıralar
    std::optional<KitapDurumu> durum;              // kaldığı yer
    QList<anytype::OkunanBolumKaydi> okunan;
    QMap<QString, qint64> gunler;                  // yyyy-MM-dd → ms, bütün cihazlar; yalnız okunan günler
    qint64 sure = 0;                               // gunler'in toplamı
};

struct KisiOzeti {
    QHash<QString, KisiKitabi> kitaplar;
    QHash<QString, Sozcuk> sozcukler;                       // canlı ve gizlenmemiş
    QHash<QString, QList<KisiKelimeNotu>> kelimeNotlari;    // sözcük → yeniden eskiye
    QHash<QString, KitaplarimKaydi> eklenenler;             // kendi eklediği kitaplar (paylaşılıp paylaşılmadığı bilinmez)
    qint64 genelSure = 0;                                   // bütün kitaplar
    int genelGun = 0;                                       // en az bir kitabın okunduğu gün sayısı

    // Depo'nun iş parçacığında. SQL hatasında DepoHatasi.
    static KisiOzeti kur(const Depo& depo);
};
using KisiOzetiP = std::shared_ptr<const KisiOzeti>;

// Kişinin kayıtları (bellekte). Kurulduğu iş parçacığında kullanılır ve yok edilir.
class KisiKayitlari {
public:
    KisiKayitlari();   // DepoHatasi: bellek deposu açılamadı
    void uygula(const QList<UzakKayit>& kayitlar);
    KisiOzetiP ozet() const { return std::make_shared<const KisiOzeti>(KisiOzeti::kur(depo_)); }

private:
    Depo depo_;
};

} // namespace kelam::sunum

Q_DECLARE_METATYPE(kelam::sunum::KisiOzetiP)
