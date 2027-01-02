#pragma once

#include <QSettings>
#include <QString>

#include <memory>

namespace kelam {

// Uygulamanın ayar deposu (INI). Sıra: verilen dosya → KELAM_AYAR_DOSYASI ortam değişkeni (sınamalar, ekran
// görüntüsü aracı) → kullanıcı kapsamındaki <ad>/<ad>.ini (Kaynaklar::uygulamaAdi: kelam-okur; ad değiştiyse değişken
// okunmaz). Ayarlar (arayüz) ve bağlantı dosyası (çekirdek) aynı depoyu okur; aynı süreçteki
// QSettings nesneleri aynı dosyanın değişikliklerini hemen görür.
std::unique_ptr<QSettings> ayarDosyasi(const QString& dosya = QString());

} // namespace kelam
