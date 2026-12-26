#pragma once

// İşaret okuma modeli: `not` ve `yer_imi` ad alanlarının kayit satırlarından kurulan değişmez anlık görüntü (Android
// NoteDao/BookmarkDao okuma sorgularının karşılığı). Veri iş parçacığında IsaretOzeti::kur ile kurulur, GUI'ye değer
// olarak gider (sözlükteki SozlukOzeti düzeni).
//
//   isaretler   kitap → canlı işaretler (vurgu, alt çizgi, not, bölüm notu), olusturma azalan, eşitte anahtar azalan
//   yerImleri   kitap → canlı yer imleri, olusturma azalan, eşitte anahtar azalan
//
// Boş liste tutulmaz (kitabın son işareti silinince kitap anahtarı da düşer).
//
// İyimser GUI önbelleği: GUI'nin yerel yazımları (IsaretYazimi) veri iş parçacığına kuyruklanır ve aynı anda son
// anlık görüntünün üstüne iyimserUygula ile uygulanır. Her yazımın GUI'de verilmiş bir sırası vardır; veri iş
// parçacığı her anlık görüntüye o ana dek işlediği en büyük sırayı (sonYazim) koyar. Gelen anlık görüntünün üstüne
// yalnız sira > sonYazim olan bekleyenler yeniden uygulanır: hiçbir yazım iki kez sayılmaz.

#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

#include <optional>

namespace kelam {

class Depo;

// GUI'de verilen yerel yazım (IsaretYazici'nın yöntemleriyle birebir): plan (planYaz), yerImi (yerImiYaz),
// silinenYerImi (yerImiSil); boş olanlar yok sayılır. Hepsi verilirse bu sırayla uygulanır.
struct IsaretYazimi {
    quint64 sira = 0;
    IsaretPlani plan;
    std::optional<YerImi> yerImi;
    QString silinenYerImi;
};

struct IsaretOzeti {
    QHash<QString, QList<Isaret>> isaretler;   // kitap → canlı işaretler, olusturma azalan, eşitte anahtar azalan
    QHash<QString, QList<YerImi>> yerImleri;   // kitap → olusturma azalan, eşitte anahtar azalan
    // Yazılı işaret → kaydı son yazan cihazın kimliği (HLC'den). Bu oturumda yazılıp depodan henüz dönmemiş işaret yoktur:
    // yazan bu cihazdır. Defter başka cihazın notuna ek yaparken onun kaydına yazmaz (P27).
    QHash<QString, QString> cihazlar;
    quint64 sonYazim = 0;                      // bu özetin içerdiği son yerel yazımın sırası

    // Veri iş parçacığında (Depo'nun iş parçacığı); iki ad alanının kayitlar()'ından. SQL hatasında DepoHatasi.
    static IsaretOzeti kur(const Depo& depo);

    // Yerel yazımı bellekte uygular; sonuç, aynı yazımı IsaretYazici'yla yazıp kur'la yeniden kurmakla aynıdır
    // (aynı saat ve anahtarlarla). Silinen → çıkar; güncellenen → yalnız özette varsa yerine koy (kitabı değiştiyse
    // eski kitabın listesinden çıkar; yoksa atlanır: yazıcı silineni diriltmez); eklenen → yerine koy ya da ekle;
    // yer imi → yerine koy ya da ekle. Anahtarı boş olan yok sayılır (IsaretYazici yazmaz). sonYazim'a dokunmaz.
    // Tek ayrım: özette olmayan ama depoda mezar taşı olan anahtarlı yer imini yazıcı atlar, burada eklenir; GUI
    // yer imini yalnız yeni anahtarla ekler, yalnız görünen yer imini günceller (sonraki anlık görüntü düzeltir).
    void iyimserUygula(const IsaretYazimi& y);

    std::optional<Isaret> isaret(const QString& anahtar) const;
    QStringList isaretliKitaplar() const;   // işareti ya da yer imi olan kitaplar, sıralı
};

} // namespace kelam

Q_DECLARE_METATYPE(kelam::IsaretOzeti)
