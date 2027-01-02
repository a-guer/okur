#pragma once

// Hesap değişince sunucuda kopyası bilinmeyen eklenen kitap silinmez (A3-28): kaydı yerel depoda sahibinin kasasında
// (EsitlemeMotoru), paketi Kitaplarım kökünde `.kenar/<sahip>/<kimlik>` altında durur (Android KitapKenari). Kitabı okuyan,
// listeleyen, süpüren hiçbir yol oraya bakmaz. Kimlik dosyanın özetidir: aynı kitap iki hesapta olabilir, paket yerinde
// bırakılamaz.
//
// Dosya işlevleri yinelenebilir ve yalnız yeniden adlandırır: süreç nerede ölürse ölsün sonraki liste kaldığı yerden sürdürür.

#include <QHash>
#include <QMetaType>
#include <QSet>
#include <QString>
#include <QStringList>

namespace kelam {

// Yerel deponun Kitaplarım listesiyle birlikte okunan hâli. Sahipler hesabın etiketidir (hesap_bagi::etiket).
struct KitapKenari {
    QString sahip;                               // şimdiki hesap; hiç bağlanılmadıysa boş
    QHash<QString, QSet<QString>> kitaplar;      // sahip → kaydı kasada duran kitaplar
    bool operator==(const KitapKenari&) const = default;
};

namespace kitapKenari {

// Paketi sahibinin kenarına alır; yarıda kalmış yer değiştirmede `.eski-<kimlik>` kopyasını. Yeri varsa bakılmıştır. Kopya
// yoksa boş klasör konur: sonradan köke inen, öbür hesabın kendi kopyasıdır.
enum class Alma { Alindi, Bakilmis, Alinamadi };
Alma al(const QString& kok, const QString& sahip, const QString& kitap);
bool yeriVar(const QString& kok, const QString& sahip, const QString& kitap);
// Sahibin kenarında yeri olan kitaplar.
QStringList kitaplar(const QString& kok, const QString& sahip);
// Paket yerine döner (yerinde kopya olmamalı); kopyası yoksa yalnız yeri kalkar.
bool geriKoy(const QString& kok, const QString& sahip, const QString& kitap);
// `kalan`da olmayan kalıntılar silinir.
void yalnizBunlarKalsin(const QString& kok, const QHash<QString, QSet<QString>>& kalan);

} // namespace kitapKenari
} // namespace kelam

Q_DECLARE_METATYPE(kelam::KitapKenari)
