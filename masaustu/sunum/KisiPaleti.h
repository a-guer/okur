#pragma once

// Kişi renkleri: on yuva, üç okuma teması (OkuyucuPaleti::AYDINLIK, SEPYA, KARANLIK). Çizgi rengi yazıya (@isim) da
// yeter: temanın kâğıdına ve yüzeyine karşı ≥ 4,5:1; yuvalar birbirinden ve mürekkepten OKLab'da ayrıdır (tst_sunum_yer
// ölçer). Yuvanın tonu üç temada aynı ailedendir. Renk tek başına kimlik taşımaz: yanında hep @isim vardır.

#include <QColor>

namespace kelam::sunum::kisi_paleti {

inline constexpr int YUVA_SAYISI = 10;

// yuva [0, YUVA_SAYISI) dışına taşarsa başa sarar.
QColor cizgi(int yuva, int okumaTemasi);
// Vurgunun metin arkasındaki dolgusu: çizgi renginin yarı saydamı.
QColor dolgu(int yuva, int okumaTemasi);

} // namespace kelam::sunum::kisi_paleti
