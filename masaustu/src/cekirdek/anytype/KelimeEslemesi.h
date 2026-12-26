#pragma once

// Kelime sayfasının eşleme kaydı (Okur × Anytype Aşama 2, Görev 5; tasarım §6.3, §7.4, §7.5). Kitap sayfasının kaydından
// (EslemeKaydi) ayrıdır: Kelime sayfası küçüktür, kayıt tek gizli özellikte (`okur_esleme`) tek JSON olarak durur. Okur'un
// yazdığı her bloğun kimliği kayıttadır; kayıtta OLMAYAN her blok kullanıcınındır ve korunur.
//
//   {"s":1,"tur":"kelime",
//    "bloklar":{"<plan k>":"<blok kimliği>",…},     // Okur blokları (KelimeSayfasiPlani::okurBloklari'nın k'si)
//    "metinOzet":{"<kimlik>":"<8hex>",…},           // motordan GERİ OKUNAN metnin özeti (R14; elle değişikliği bulmak için)
//    "uretimOzet":{"<kimlik>":"<12hex>",…},         // Okur'un yazdığı bloğun özeti (EslemeKaydi::uretimOzeti)
//    "notlar":{"<sozcuk_notu anahtarı>":{…},…},     // EslemeKaydi::Not alanları, kitap kaydındaki biçimle (b, z, t, h, d, …)
//    "ozellikler":{"<ad>":<son yazılan>,…},         // §7.4: Okur'un son yazdığı değer
//    "elle":["<ad>",…],                             // yalnız doluysa: kullanıcının değiştirdiği özellikler (bir daha yazılmaz)
//    "yazilislar":["<katlı yazılış>",…],            // sıralı; büyüyünce kitap sayfalarındaki bağlantılar yenilenir (Görev 6)
//    "lugat":true,                                  // yalnız true iken: sayfa Lügat'a bir kez eklendi (K34; çıkarılırsa geri
//                                                   // eklenmez)
//    "ta":{"<fazla>":{"<blok>":"<12hex>"},…},       // yalnız doluysa: süren çift birleştirmesi (EslemeKaydi::tasinan ile aynı)
//    "sup":["<kimlik>",…]}                          // yalnız doluysa: şüpheli bloklar (Ruling A2-20; aşağıda)
//
// Belirleyicidir (anahtarlar sıralı, sıkı JSON): iki istemci aynı kaydı aynı bayt dizisiyle yazar (Android eşi aynı biçim).
// coz: boş metin → boş kayıt (sayfa henüz yazılmamış); bozuk/eksik veri → boş kayıt + bozuk (istisna yok); "s" > SURUM → boş
// kayıt + yeniSurum (K36: bu Okur o sayfaya yazmaz, "Okur'u güncelle"). Bozuk kayıtla `lugat` ve `elle` de yitirilir:
// kullanıcının Lügat'tan çıkardığı sayfa bir kez yeniden eklenir, boşalttığı özellik yeniden yazılır (kabul edilmiş bedel).
//
// Şüpheli blok (A2-20): yarıda kalmış eklemenin niyetiyle çapanın hemen yanında imzası (tür + harf/rakam) tutarak bulunan,
// ama üretim özeti birebir tutmayan blok. Okur'un olduğu kesin değildir: `bloklar`'da plan bloğunun yerini tutar ama Okur onu
// hiç güncellemez ve silmez. Plan metni imzasını değiştirince ya da blok plandan düşünce kayıttan bırakılır (kullanıcınındır)
// ve gerekiyorsa yerine yenisi eklenir: kullanıcı içeriği korunur, nadir bir ikilenme kabul edilir.

#include "cekirdek/anytype/EslemeKaydi.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

namespace kelam::anytype {

struct KelimeEslemesi {
    static constexpr int SURUM = 1;   // okunabilen ve yazılan en yüksek kelime kaydı sürümü
    static inline const QString TUR = QStringLiteral("kelime");
    static inline const QString OZELLIK = QStringLiteral("okur_esleme");

    QMap<QString, QString> bloklar;      // plan k → blok kimliği
    QMap<QString, QString> metinOzet;    // blok kimliği → geri okunan metnin özeti (EslemeKaydi::METIN_OZETI hex)
    QMap<QString, QString> uretimOzet;   // blok kimliği → yazılan bloğun özeti (EslemeKaydi::URETIM_OZETI hex)
    QMap<QString, EslemeKaydi::Not> notlar;
    QJsonObject ozellikler;
    QStringList elle;
    QStringList yazilislar;
    bool lugat = false;
    QHash<QString, QMap<QString, QString>> tasinan;

    QSet<QString> supheli;   // şüpheli blok kimlikleri ("sup"; yukarıda)
    bool bozuk = false;
    bool yeniSurum = false;

    static KelimeEslemesi coz(const QString& json);
    QString yaz() const;

    // Okur'un blokları ve not blokları.
    QSet<QString> kimlikler() const;
    // Çift birleştirmenin girdisi: Okur blokları okurBloklari'na, notlar, süren birleştirme, okunabilirlik.
    TasimaGirdisi tasimaGirdisi() const;

    // Kitap kaydının biçimiyle (CiftBirlestirici'nin yürütücüsü ve defteri için): Okur blokları (şüpheliler hariç: birleştirmede
    // kullanıcınınmış gibi kalana kopyalanır) `eski`'de tek bölüm, notlar, tasinan, bozuk/yeniSurum. kitapKaydindanAl yalnız notları ve tasinan'ı geri alır.
    EslemeKaydi kitapKaydi() const;
    void kitapKaydindanAl(const EslemeKaydi& kayit);

    // Kalıcı alanlar (bellekteki bozuk/yeniSurum hariç).
    bool operator==(const KelimeEslemesi& o) const
    {
        return bloklar == o.bloklar && metinOzet == o.metinOzet && uretimOzet == o.uretimOzet && notlar == o.notlar
            && ozellikler == o.ozellikler && elle == o.elle && kume(yazilislar) == kume(o.yazilislar) && lugat == o.lugat
            && tasinan == o.tasinan && supheli == o.supheli;
    }

private:
    // yazilislar kayıtta sıralı ve teklidir (yaz); karşılaştırma da öyle.
    static QStringList kume(QStringList l)
    {
        l.sort();
        l.removeDuplicates();
        return l;
    }
};

}  // namespace kelam::anytype
