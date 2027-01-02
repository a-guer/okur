#pragma once

// Anytype motoru (anytype-heart `grpc-server`) ikilisinin yeri. Sıra: KELAM_ANYTYPE_MOTORU ortam değişkeni →
// <uygulamaDizini>/../Resources/anytype/grpc-server (macOS paketi) → <uygulamaDizini>/../lib/kelam-okur/anytype/
// grpc-server (Linux kurulumu) → <depoKoku>/masaustu/anytype/.indirilen/<hedef>/grpc-server (depodan çalışma).
// İlk var olan dosya döner; hiçbiri yoksa boş.

#include <QString>

namespace kelam::anytype {

// Bu makinenin motor hedefi (anytype/surum.json paket adı): linux-amd64, linux-arm64, darwin-arm64, darwin-amd64;
// bilinmiyorsa boş.
QString motorHedefi();

// Açık bağımsız değişkenli biçim (sınamalar için): QSysInfo::kernelType() ve currentCpuArchitecture() değerleri.
QString motorHedefi(const QString& cekirdek, const QString& mimari);

// Açık bağımsız değişkenli biçim (sınamalar için).
QString motorYolu(const QString& uygulamaDizini, const QString& depoKoku, const QString& hedef);

// Çalışan uygulama için: applicationDirPath(), derleme sırasındaki depo kökü ve motorHedefi().
QString motorYolu();

}  // namespace kelam::anytype
