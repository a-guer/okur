#pragma once

// `kitap` ad alanı belgesi (Plan 2 belge sözleşmesi): {readingProgress, locatorJson, lastReadTime, isFavorite,
// rafta}; eksik alan varsayılanla okunur (0, null, 0, false, true). Silinmiş `kitap` kaydı = raftan gizli.
//
// Masaüstü isFavorite ve rafta'yı hiçbir zaman değiştirmez: konum yazımı var olan belgedeki değerleri korur
// (KitapYazici), eşitlemede yerel konum yazımı bekliyorken gelen uzak belgeyle birleştirilir (kitapBirlestir).

#include <QJsonObject>
#include <QMetaType>
#include <QString>

#include <optional>

namespace kelam {

struct KitapDurumu {
    QString kimlik;
    double ilerleme = 0;
    QString konumJson;      // boş = null
    qint64 sonOkuma = 0;    // ms
    bool favori = false;
    bool rafta = true;
    bool silindi = false;

    // doc boşsa varsayılanlar; silindi → rafta = false (belgeden bağımsız).
    static KitapDurumu belgeden(const QString& kimlik, const std::optional<QJsonObject>& doc, bool silindi);
    // Tam olarak 5 alan; lastReadTime tam sayı, boş konum null (Android koy(…, null) gibi).
    QJsonObject belge() const;

    bool operator==(const KitapDurumu&) const = default;
};

// Yerelde bekleyen (daha yeni) konum yazımıyla uzaktan gelen belgenin birleşimi: uzak belge temeldir (bilinmeyen
// alanları korunur), readingProgress/locatorJson/lastReadTime yerelden, isFavorite/rafta uzaktan (eksikse
// varsayılan) alınır; sonuçta 5 sözleşme alanının hepsi bulunur. Uzak kayıt silinmişse (raftan kaldırma)
// çağıran uzak olarak KitapDurumu::belgeden(kimlik, {}, true).belge()'yi verir.
QJsonObject kitapBirlestir(const QJsonObject& yerel, const QJsonObject& uzak);

} // namespace kelam

Q_DECLARE_METATYPE(kelam::KitapDurumu)
