#pragma once

// Önizleme parçalarının birleştirilmesi (Karar B7 / Ruling B12) ve MD5b sınırları (Karar B18). Sunucunun
// `md_yazici.birlestir`'i ve Android `parcalariBirlestir` / `MdSinirlari` ile aynı saf işlevler; ortak fikstürler
// app/src/test/resources/baglanti/{birlestirme,sinirlar}.json.

#include <QList>
#include <QString>

namespace kelam::baglanti {

// Birleştirilecek parça: sunucunun döndürdüğü (yalıtılmış) `md` ve Ruling B12 bayrakları (yalnız sunucu hesaplar).
struct BirlesimParcasi {
    QString md;
    bool listeBas = false;
    bool listeSon = false;
};

// Parçaların `md`'leri `\n\n` ile birleşir. Önceki dolu parça listeyle bitiyor ve sonraki listeyle başlıyorsa araya
// `<!-- -->` girer (HTML bloğu listeyi bitirir; ikinci listenin numaraları kaymaz). Boş `md` atlanır; komşuluk bir
// sonraki dolu parçayla kurulur. Karar türe bakmaz (Ruling B25: plandaki (tür, md) imzası yerine bayraklar).
QString parcalariBirlestir(const QList<BirlesimParcasi>& parcalar);

struct MdSinirlari {
    static constexpr qint64 MD_KAYNAK_MAX = 524'288;
    static constexpr int MD_SATIR_MAX = 65'536;
    static constexpr int MD_BORU_MAX = 100'000;
    static constexpr int MD_DIPNOT_MAX = 20'000;

    // UTF-8 bayt > MD_KAYNAK_MAX, `\n` sayısı > MD_SATIR_MAX, `|` sayısı > MD_BORU_MAX ya da `[^` + `^[` sayısı >
    // MD_DIPNOT_MAX ise true. Tek geçiş, ek bellek yok.
    static bool asar(const QString& md);
};

} // namespace kelam::baglanti
