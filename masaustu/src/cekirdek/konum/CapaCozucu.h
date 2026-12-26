#pragma once

// HighlightAnchorResolver.kt'nin birebir aktarımı: kayıtlı bir aralığı (vurgu, not, okuma konumu) metin
// değişmiş olsa da bulur. Sıra: kayıtlı aralık alıntıyla aynıysa (boşluklar yok sayılarak) ve v2 konumuyla
// uyuşuyorsa olduğu gibi; değilse alıntının metindeki her geçişi bağlamla (önceki/sonraki 32 karakter)
// puanlanır, eşitlikte beklenen konuma (textPosition/textLength ya da progression) yakın olan, sonra ilk
// olan seçilir. Karşılaştırmada boşluklar (Kotlin isWhitespace + NBSP, ZWSP, ZWNJ, ZWJ, WJ, BOM) atılır.

#include <QString>

#include <optional>

namespace kelam {

struct MetinReferansi {
    QString exact, prefix, suffix;
    std::optional<int> textPosition, textLength;
    std::optional<double> progression;
};

struct CapaCozucu {
    struct Aralik {
        int bas, son;
        bool operator==(const Aralik&) const = default;
    };

    static std::optional<Aralik> coz(const QString& metin, int depoBas, int depoSon, const QString& secili,
                                     const std::optional<MetinReferansi>& referans = std::nullopt);

    // parseHighlightTextReference: başlangıç konumu nesne olarak ayrışmazsa boş. suffix yalnız version ≥ 2'de;
    // textLength başlangıçta yoksa bitiş konumundan.
    static std::optional<MetinReferansi> referans(const QString& basJson, const QString& sonJson, const QString& secili);

    // Kotlin Char.isWhitespace(): Zs/Zl/Zp (NBSP dahil), U+0009–000D, U+001C–001F.
    static bool bosluk(QChar c);
    // Kotlin String.isBlank(): her karakter [bosluk].
    static bool bos(const QString& metin);
};

} // namespace kelam
