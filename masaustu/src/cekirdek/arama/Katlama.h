#pragma once

// Sözlük anahtarları ve kelime deseni (Android sozluk/Normallestirme.kt strongLookupKey/foldedLookupKey,
// KelimeDeseni.kt KELIME_DESENI, herkul/reader/Boyama.kt boyamaAraliklari birebir aktarımı). Arama (Task 9)
// ve okuyucudaki soluk sözlük boyaması aynı katlamayı kullanır.
//
//   gucluAnahtar  NFC; I → ı, İ → i, sonra küçük harf; harf/rakam/işaret kalır, kesme türleri ' olur, öteki her
//                 karakter boşluk; boşluklar teklenir, baştaki/sondaki atılır. Şapka ve ı/i ayrımı kalır.
//   katliAnahtar  gucluAnahtar'ın NFD'sinde U+0302 (şapka), U+0304 (makron) ve kesmeler atılır; NFC. ç/ş/ğ/ö/ü ve
//                 ı/i ayrımı kalır ("kuran" ≠ "küran").
// Karakter sınıfları Java Character.getType gibi UTF-16 birimi başına (vekil çiftler boşluk olur).

#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QString>

#include <utility>

namespace kelam {

QString gucluAnahtar(const QString& deger);
QString katliAnahtar(const QString& deger);

// [\p{L}\p{M}]+(?:['’\-][\p{L}\p{M}]+)* — iş parçacığı güvenli (paylaşılan, değişmez desen).
const QRegularExpression& kelimeDeseni();

// metin'de katlanmış hâli kume'de olan her kelimenin aralığı [bas, son) (UTF-16 ofset), sırayla. Yumuşak tire
// (U+00AD) kelimeyi bölmez ("Haz\u00ADreti" → "hazreti"); aralık özgün metnin ofsetleriyledir.
QList<std::pair<int, int>> boyamaAraliklari(const QString& metin, const QSet<QString>& kume);

} // namespace kelam
