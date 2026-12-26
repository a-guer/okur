#include "SecimGosterimi.h"

#include <algorithm>
#include <map>

#include "Modeller.h"
#include "cekirdek/konum/CapaCozucu.h"

namespace kelam {

namespace {
const QString HUCRE_AYRACI = QStringLiteral(" | ");   // R5/R15'teki düz tablo biçimiyle aynı
const QString SATIR_AYRACI = QStringLiteral("\n");    // blok ve tablo satırı arası
} // namespace

QString secimGosterimi(const Bolum& bolum, int bas, int son)
{
    const QString& metin = bolum.metin;
    const int a = std::clamp(bas, 0, int(metin.size()));
    const int z = std::clamp(son, a, int(metin.size()));
    std::map<int, const QString*> ayraclar;
    const auto sinir = [&](int ofset, const QString& ayrac) {
        if (ofset <= a || ofset >= z)
            return;
        // Satır ayracı hücre ayracından üstündür (satırın ilk hücresi, blok başı).
        if (&ayrac == &SATIR_AYRACI || !ayraclar.contains(ofset))
            ayraclar[ofset] = &ayrac;
    };
    for (const Sayfa& sayfa : bolum.sayfalar)
        for (const QList<Blok>* bloklar : {&sayfa.bloklar, &sayfa.dipnotlar})
            for (const Blok& blok : *bloklar) {
                sinir(blok.bas(), SATIR_AYRACI);
                if (!blok.tablo)
                    continue;
                sinir(blok.son(), SATIR_AYRACI);
                for (const TabloSatiri& satir : blok.tablo->satirlar) {
                    int k = 0;
                    for (const TabloHucresi& hucre : satir.hucreler) {
                        if (hucre.parcalar.isEmpty())
                            continue;   // Android: boş hücre sayılmaz (mapNotNull)
                        sinir(hucre.parcalar.first().bas, k++ == 0 ? SATIR_AYRACI : HUCRE_AYRACI);
                    }
                }
            }
    QString sonuc;
    sonuc.reserve(z - a + 3 * int(ayraclar.size()));
    int i = a;
    for (const auto& [ofset, ayrac] : ayraclar) {
        sonuc += QStringView(metin).mid(i, ofset - i);
        if (ayrac == &HUCRE_AYRACI || !metin.at(ofset - 1).isSpace())
            sonuc += *ayrac;
        i = ofset;
    }
    sonuc += QStringView(metin).mid(i, z - i);
    return sonuc;
}

bool secimOrtusur(const Bolum& bolum, int bas, int son, const QString& secili)
{
    const int a = std::clamp(bas, 0, int(bolum.metin.size()));
    const int z = std::clamp(son, a, int(bolum.metin.size()));
    if (z <= a)
        return false;
    QString aralik = bolum.metin.mid(a, z - a), kayitli = secili;
    return aralik.removeIf(CapaCozucu::bosluk) == kayitli.removeIf(CapaCozucu::bosluk);
}

QString erisimMetni(const QString& gosterim)
{
    QString s = gosterim;
    return s.replace(QStringLiteral(" | "), QStringLiteral(", "));
}

} // namespace kelam
