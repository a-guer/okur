#pragma once

// İşaretlerin yerel yazımları (Android ReadingRepositoryImpl.applyAnnotationEdit, addBookmark, deleteBookmark
// karşılıkları). Her yöntem tek Depo::islem'dir ve yazdığı her kaydı Depo::yerelYaz/yerelSil ile taze HLC'yle
// giden'e işaretler; başka yazım yoktur. Yalnız veri iş parçacığında (Depo'nun iş parçacığı). SQL hatasında işlem
// geri alınır ve DepoHatasi fırlatılır; iletisi asıl nedeni (sorgu adı ve SQLite hata metni) taşır.
//
//   planYaz     silinen → yerelSil(not); güncellenen → yalnız depoda canlıysa yerelYaz(not, Isaret::belge(taban))
//               (Room @Update: yok, silinmiş ya da belgesiz kayıt atlanır; bayat görünümden yapılan düzenleme
//               uzaktan silinmiş işareti diriltmez); eklenen → her zaman yerelYaz. Belge depodaki canlı belgenin
//               üstüne yazılır: telefonun bilinmeyen alanları korunur.
//   yerImiYaz   kayıt yoksa ekleme, canlıysa güncelleme: yerelYaz(yer_imi, YerImi::belge(taban)); silinmiş ya da
//               belgesiz kayıt (mezar taşı) atlanır (Room @Update).
//   yerImiSil   yerelSil(yer_imi) (canlı değilse yazılmaz).
//   notMetniYaz, notSil   Anytype'tan dönen değişiklik (anytype::NotEsitleyici): yalnız kayıt canlıysa ve HLC'si hâlâ
//               `beklenen` ise; kullanıcı arada yazdıysa hiçbir şey yapılmaz. Belgenin yalnız `note` alanı değişir.
//               notSil: renkli vurgunun yalnız notu boşalır (vurgu kalır); metni boyamayan kayıt
//               (bölüm notu, "Not al"; metinBoyanmaz, P38) mezar olur.
// Anytype servisi ayrı iş parçacığında kendi Hlc'siyle yazar: her damgadan önce var olan kaydın HLC'si gözlenir, yeni
// damga ondan hep büyüktür.
// Anahtarı boş işaret ya da yer imi eşitlenemez: yazılmaz.

#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"

#include <QString>

#include <functional>
#include <optional>

namespace kelam {

class Depo;
class Hlc;

class IsaretYazici {
public:
    IsaretYazici(Depo& depo, Hlc& hlc);

    // Bekleyen `not` yazımının tabanı (8c düzeltme turu 1, tasarım §7.9): kayıt bekleyen yazım yokken ilk kez yerelde
    // yazılırken sunucudan bilinen son metni (`note`). Değeri düz metin; giden satırı gidince EsitlemeMotoru siler.
    // Uzak kayıt bekleyen yazımı ezecekken neyin üstüne yazıldığını buradan bilir (birleştir ya da "Önceki sürüm").
    static inline const QString NOT_TABANI = QStringLiteral("esitleme.not_tabani.");
    // Tabanın alındığı sürümün HLC'si. Uzak kayıt bundan eskiyse sunucu geridedir (yedek, sıfırlanma): metni öbür taraf
    // değiştirmiş sayılmaz (E-I1). Eski sürümün yazdığı tabanda yoktur.
    static inline const QString NOT_TABANI_HLC = QStringLiteral("esitleme.not_tabani_hlc.");

    void planYaz(const IsaretPlani& plan);
    void yerImiYaz(const YerImi& y);
    void yerImiSil(const QString& anahtar);
    // Dönen: kaydın yeni HLC'si; yazılmadıysa nullopt.
    std::optional<QString> notMetniYaz(const QString& anahtar, const QString& beklenen, const QString& metin);
    bool notSil(const QString& anahtar, const QString& beklenen);

private:
    // Var olan kayıttan kesin büyük yeni damga.
    QString damga(const QString& ns, const QString& anahtar);
    // `not` kaydı yerelde yazılmadan önce: bekleyen yazım yoksa kaydın şimdiki metni ve damgası taban olur.
    void notTabaniKoy(const QString& anahtar);
    void islem(const char* ad, const std::function<void()>& is);

    Depo& depo_;
    Hlc& hlc_;
};

} // namespace kelam
