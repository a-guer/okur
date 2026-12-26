#pragma once

// Saklanmış /v1/bak ya da /v1/ifade cevabının içindeki maddeler, numarasıyla: üstteki ve (varsa) `kelime_maddeleri`nde
// tümcenin öbür kelimelerininki (Android sozluk/istemci/OnbellekMaddeleri.kt). Kelime kartının bağlantısız manası buradan
// gelir. Cevap JSON nesnesi değilse SozlukJsonHatasi.

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QByteArray>
#include <QString>

#include <optional>

namespace kelam {

// Manası (giriş ya da numaralı anlam) dolu olan madde.
std::optional<KubbealtiMadde> onbellekKubbealti(const QByteArray& cevap, const QString& id);

// Kelime kartının sözü (bakışın katlı yazılışı) maddenin kendisi mi, içindeki bir deyim mi. Cevap bu sözün değilse boş.
struct SozunMaddesi {
    bool bulundu = false;                 // cevap söze bu maddeyi verdi; o cümlede anlamı başka olan madde sayılmaz
    // Söz maddenin içindeki deyimse manası; maddenin kendisiyse boş.
    std::optional<KubbealtiBicim> deyim;
};
std::optional<SozunMaddesi> onbellekSozu(const QByteArray& cevap, const QString& id, const QString& katliYazilis);

// Lügat penceresinin gösterdiği metin: özet, o boşsa tanım.
std::optional<QString> onbellekTdvOzeti(const QByteArray& cevap, const QString& slug);

} // namespace kelam
