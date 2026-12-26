#include "cekirdek/AyarDosyasi.h"

namespace kelam {

std::unique_ptr<QSettings> ayarDosyasi(const QString& dosya)
{
    QString yol = dosya;
    if (yol.isEmpty())
        yol = qEnvironmentVariable("KELAM_AYAR_DOSYASI");
    if (!yol.isEmpty())
        return std::make_unique<QSettings>(yol, QSettings::IniFormat);
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("kelam-okur"),
                                       QStringLiteral("kelam-okur"));
}

} // namespace kelam
