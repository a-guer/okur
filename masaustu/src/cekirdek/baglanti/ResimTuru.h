#pragma once

// Resim türü baştaki baytlardan (tasarım eki §5.2; ortak fikstür resim-turleri.json). Content-Type yalnız bilgidir.

#include <QByteArray>
#include <QString>

namespace kelam::baglanti {

// "jpg" | "png" | "gif" | "webp"; başka her şey (SVG, AVIF, HEIC, HTML, kesik baş) "".
QString resimTuru(const QByteArray& bas);

} // namespace kelam::baglanti
