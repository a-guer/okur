#pragma once

// Takip'e giden not kutusu (masaüstü Orman Task 13): Android forestsync/NotKutusu.kt (notKutusuMetni) ve
// ForestSyncEngine.sharedNotes / SozlukDao.paylasilacakNotlar / paylasilacakFavoriler birebir; mühür
// ForestServerClient.sealNotes ile aynı bağlam ("notes:<userId>", yönetici anahtarına).
//
// Kutunun düz metni {"notes":[…],"sozcukNotlari":[…],"favoriler":[…]}; listeler yeniden eskiye. Her öğe org.json
// (Android) JSONObject.toString biçiminde yazılır: alanlar Android'in ekleme sırasıyla, dize kaçışı AOSP JSONStringer
// gibi (", \, / ve denetim karakterleri). Bayt sayısı (UTF-8) bütçeyi aşarsa önce en eski favoriler, sonra en eski
// kelime notları, en sonda en eski kitap notları düşer. Saf işlevler, iş parçacığı güvenli.

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QString>

#include <optional>

namespace kelam {

class Depo;
struct SozlukOzeti;

// Bir kelime notu; yöneticiye gider. tdvId/kubbealtiId boş olabilir ('' = o sözlükte madde yok).
struct KelimeNotuPaylasim {
    QString sozcuk, tdvId, kubbealtiId, metin;
    qint64 tarih = 0;
    bool operator==(const KelimeNotuPaylasim&) const = default;
};

// Bir favori kelime (TDV listesi); yöneticiye gider.
struct FavoriPaylasim {
    QString sozcuk, tdvId, kubbealtiId;
    qint64 tarih = 0;
    bool operator==(const FavoriPaylasim&) const = default;
};

namespace not_kutusu {
inline constexpr int NOTES_SHARED_MAX = 2000;            // ForestSyncEngine: en yeni bu kadar not / kelime notu
inline constexpr int NOTE_TEXT_MAX = 2000;               // kitap notunun text ve note alanları (UTF-16 birimi)
inline constexpr int NOTES_SHARED_BYTES = 1'500'000;     // kutunun düz metni bunun altında kalır
inline constexpr int KELIME_NOTU_METIN_SINIRI = 2000;    // NotKutusu.kt
} // namespace not_kutusu

// notKutusuMetni (NotKutusu.kt): notlar kitap notlarıdır (paylasilanNotlar'ın nesneleri). Sonuç butce'yi aşmaz
// (boş zarf bile sığmazsa boş zarf).
QString notKutusuMetni(const QJsonArray& notlar, const QList<KelimeNotuPaylasim>& sozcukNotlari,
                       const QList<FavoriPaylasim>& favoriler, int butce);

// ForestSyncEngine.sharedNotes: `not` kayıtlarından (silinmemiş, type "pdf_ink_" ile başlamayan) güncelleme (kaydın
// HLC ms'i) azalan en çok NOTES_SHARED_MAX tanesi; her biri {id, bookId, bookTitle, type, text, note, color,
// chapterIndex, createdAt, updatedAt} (text/note NOTE_TEXT_MAX'a kırpılır, bookTitle kitapAdlari'ndan, yoksa "").
// Biriken bayt NOTES_SHARED_BYTES'ı aşınca durulur. SQL hatasında DepoHatasi.
QJsonArray paylasilanNotlar(const Depo& depo, const QHash<QString, QString>& kitapAdlari);

// SozlukDao.paylasilacakNotlar: canlı sözcüklerin notları, güncelleme azalan (eşitte not anahtarı azalan), en çok
// sinir tane; sozcuk sözcüğün görünen yazılışı.
QList<KelimeNotuPaylasim> paylasilacakKelimeNotlari(const SozlukOzeti& ozet, int sinir);

// SozlukDao.paylasilacakFavoriler: TDV listesi eklenme azalan (eşitte sözcük anahtarı azalan); sozcuk tdvBaslik
// (boşsa görünen), tarih eklenme.
QList<FavoriPaylasim> paylasilacakFavoriler(const SozlukOzeti& ozet);

// ForestServerClient.sealNotes: kutunun düz metni yönetici noktasına "notes:<kullanici>" bağlamıyla mühürlenir.
// Mühürlenemezse nullopt.
std::optional<QString> notKutusuMuhurle(const QByteArray& yoneticiNoktasi, const QString& kullanici,
                                        const QString& metin);

} // namespace kelam
