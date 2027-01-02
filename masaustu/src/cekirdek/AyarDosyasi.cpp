#include "cekirdek/AyarDosyasi.h"

#include "cekirdek/Kaynaklar.h"

namespace kelam {

std::unique_ptr<QSettings> ayarDosyasi(const QString& dosya)
{
    QString yol = dosya;
    if (yol.isEmpty())
        yol = Kaynaklar::uygulamaOrtami("KELAM_AYAR_DOSYASI");
    if (!yol.isEmpty())
        return std::make_unique<QSettings>(yol, QSettings::IniFormat);
    const QString ad = Kaynaklar::uygulamaAdi();
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, ad, ad);
}

} // namespace kelam
