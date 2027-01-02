#pragma once

// Okuma işaretlerinin eşitleme belgeleri (Android esitleme/belge/NotAdAlanlari.kt'nin belge yanı). Belgeler
// telefondakilerle birebir: alanlar camelCase, null alanlar yazılır, okurken eksik ya da null alan varsayılanla
// dolar (org.json opt* kuralları: konum/JsonAlani.h, metin alanları sozluk_json::degerMetni).
//
//   not      anahtar syncId (UUID)   {bookId, chapterIndex, startPosition, endPosition, startLocatorJson,
//                                     endLocatorJson, selectedText, note, color, type, createdAt}
//   yer_imi  anahtar syncId (UUID)   {bookId, chapterIndex, position, locatorJson, title, createdAt}
//
// İki konum alanı JSON metnidir (dize) ya da null. Varsayılanlar: chapterIndex/startPosition/endPosition 0,
// konum null, metinler "", type "highlight", createdAt kaydın HLC ms'i; yer_imi position 0.0, title "".
// guncelleme belgeye yazılmaz: kaydın HLC ms'idir. Not, `note`'u boş olmayan (Kotlin isBlank değil) işarettir;
// ayrı tür yoktur. Bölüm notu type "section"dır.

#include <QJsonObject>
#include <QMetaType>
#include <QString>

#include <optional>

namespace kelam {

namespace isaret_ns {
inline const QString NOT = QStringLiteral("not");
inline const QString YER_IMI = QStringLiteral("yer_imi");
} // namespace isaret_ns

inline const QString TUR_VURGU = QStringLiteral("highlight");
inline const QString TUR_ALT_CIZGI = QStringLiteral("underline");
inline const QString TUR_BOLUM = QStringLiteral("section");

// Yeni syncId: rastgele (sürüm 4) UUID, 36 karakter, küçük harf, tireli (Android UUID.randomUUID().toString()).
QString yeniAnahtar();

struct Isaret {
    QString anahtar, kitap;
    int bolum = 0, bas = 0, son = 0;
    std::optional<QString> basKonum, sonKonum;
    QString secili, notMetni, renk, tur = TUR_VURGU;
    qint64 olusturma = 0, guncelleme = 0;

    bool notlu() const;   // notMetni Kotlin isBlank değil
    // 11 alanın hepsi yazılır (konum yoksa null); taban'daki bilinmeyen alanlar korunur.
    QJsonObject belge(const QJsonObject& taban = {}) const;
    static Isaret belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs);
    bool operator==(const Isaret&) const = default;
};

struct YerImi {
    QString anahtar, kitap;
    int bolum = 0;
    double konum = 0;   // < 0: -(karakter ofseti + 1); ≥ 0: eski sayfa sırası
    std::optional<QString> konumJson;
    QString baslik;
    qint64 olusturma = 0, guncelleme = 0;

    std::optional<int> karakter() const;      // konum < 0 → int(-konum - 1), değilse boş
    static double karakterKonumu(int ofset);  // -(max(0, ofset) + 1)
    // 6 alanın hepsi yazılır (konumJson yoksa null); taban'daki bilinmeyen alanlar korunur.
    QJsonObject belge(const QJsonObject& taban = {}) const;
    static YerImi belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs);
    bool operator==(const YerImi&) const = default;
};

} // namespace kelam

// Veri iş parçacığına kuyruklu çağrılar ve sinyaller için.
Q_DECLARE_METATYPE(kelam::Isaret)
Q_DECLARE_METATYPE(kelam::YerImi)
