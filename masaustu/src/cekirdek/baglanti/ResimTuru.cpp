#include "cekirdek/baglanti/ResimTuru.h"

namespace kelam::baglanti {

QString resimTuru(const QByteArray& bas)
{
    if (bas.startsWith("\xFF\xD8\xFF"))
        return QStringLiteral("jpg");
    if (bas.startsWith("\x89PNG\r\n\x1A\n"))
        return QStringLiteral("png");
    if (bas.startsWith("GIF87a") || bas.startsWith("GIF89a"))
        return QStringLiteral("gif");
    if (bas.size() >= 12 && bas.startsWith("RIFF") && bas.mid(8, 4) == "WEBP")
        return QStringLiteral("webp");
    return {};
}

} // namespace kelam::baglanti
