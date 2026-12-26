#pragma once

#include "cekirdek/kitaplarim/GrupKitaplari.h"

#include <QString>

namespace kelam {

// Başlık ve yazarın en çok uzunluğu, kod noktası (sunucunun `BILGI_MAX`'ı).
constexpr int BILGI_AZAMI = 200;

// Başlık/yazar, sunucunun saklayacağı biçimde (S20; sunucu `Kitaplik._bilgi_metni`, Android BilgiMetni.kt ile aynı):
// denetim, biçim ve yalnız vekil karakterleri atılır (bitiştirmeyen/bitiştiren birleştirici Farsça/Osmanlıca yazımın
// parçasıdır, kalır); NFC; boşluklar (Python isspace kümesi) teke iner, baştaki ve sondaki atılır; en çok BILGI_AZAMI
// kod noktası. Yalnız boşluk ve birleştiriciden oluşuyorsa "" (kitabın kendi bilgisi kullanılır).
QString bilgiMetni(const QString& ham);
// bilgiMetni'nin kesmeden önceki uzunluğu (kod noktası): alanın sınırı bununla denetlenir.
int bilgiUzunlugu(const QString& ham);
// Başlık/yazar alanında `onceki`den `yeni`ye düzenleme (paylasimAdiSigdir kuralı, sınır BILGI_AZAMI).
SigdirilmisAd bilgiAlaniSigdir(const QString& onceki, const QString& yeni);

} // namespace kelam
