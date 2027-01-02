#pragma once

// Sayfanın süsleri için sahne grafiği düğümleri (SayfaOgesi, MetinSusleri): her işlev bir rengin bütün kutularını tek
// düğümde verir. Ayrıntılar .cpp'de. Vurgu dolgusunun rengi de burada: sayfa (SayfaOgesi) ve Defter'in metni (BolumHtml)
// aynı kuralla boyar.

#include <QColor>
#include <QLineF>
#include <QList>
#include <QRectF>
#include <QSGGeometryNode>

namespace kelam::cizim {

constexpr qreal HAP_KOSESI = 4;

QSGGeometryNode* yuvarlakDikdortgenler(const QList<QRectF>& dikdortgenler, const QColor& renk, qreal yaricap);
QSGGeometryNode* hapKutulari(const QList<QRectF>& kutular, const QColor& renk, qreal yaricap, qreal pikselOrani);
QList<QRectF> kesikler(const QList<QLineF>& cizgiler);
QSGGeometryNode* halkalar(const QList<QRectF>& dikdortgenler, const QColor& renk, qreal yaricap, qreal ic, qreal dis);
QSGGeometryNode* dikdortgenler(const QList<QRectF>& l, const QColor& renk);

// ---- Vurgu dolgusunun rengi ----
constexpr double YAZI_KARSITLIGI = 4.5;   // dolgunun üstündeki yazı (WCAG AA)
constexpr double KOYU_DOYGUNLUK = 2.5;    // koyu kâğıtta vurgu renginin doygunluk çarpanı

// WCAG göreli parlaklık ve karşıtlık oranı.
double parlaklik(const QColor& c);
double karsitlik(const QColor& a, const QColor& b);
// İki rengin üst üste göründüğü renk; alt opaksa (kâğıt) sonuç da opaktır.
QColor ustune(const QColor& ust, const QColor& alt);
// Vurgu dolgusu yazıyı okunur bırakır: renklerden birinin karşıtlığı yetmezse dolgunun alfası düşer (yazı dolgunun
// üstündedir, rengi sabittir).
QColor okunurDolgu(QColor dolgu, const QColor& zemin, const QList<QColor>& yazilar, float enAzAlfa = 0.05f);
// Koyu kâğıtta rengin parlaklığı aynı kalarak doygunluğu KOYU_DOYGUNLUK katına çıkar (yalnız çizimde).
QColor doygun(const QColor& c);
// Bir yerde üst üste binen vurgu renklerinin (eskiden yeniye: en yeni en üstte) çizilen dolgusu: koyu kâğıtta her biri
// doygunlaşır, birleşir, sonuç `zemin` üstünde `yazilar`ı okunur bırakır. Yarı saydam; zeminle karıştırılmamış.
QColor vurguDolgusu(const QList<QColor>& eskidenYeniye, const QColor& zemin, const QList<QColor>& yazilar, bool koyu);

} // namespace kelam::cizim
