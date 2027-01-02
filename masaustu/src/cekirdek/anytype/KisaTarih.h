#pragma once

// Anytype'a yazılan kısa tarihler (tek yardımcı; Aşama 2 Global Constraints): sabit Türkçe ay tablosu
// (Oca Şub Mar Nis May Haz Tem Ağu Eyl Eki Kas Ara), QLocale yok — Android'in NotEsitleyici.tarih/gunTarihi'yle eş.

#include <QDate>
#include <QString>
#include <QTimeZone>

namespace kelam::anytype::kisa_tarih {

// "14 Ara 2026" (gün sıfırsız; Defter'in yer imi günüyle aynı biçim). Okuma günlüğünün satır başı (Aşama 3).
// Geçersiz tarih (ya da geçersiz dilimle çıkan geçersiz an) boş dize verir.
QString gun(const QDate& tarih);
// gun(ms'nin `dilim`deki tarihi).
QString gun(qint64 ms, const QTimeZone& dilim);
// "14 Ara 2026 09:05" ("dd MMM yyyy HH:mm": gün ve saat iki haneli; "Önceki sürüm" başlığı).
QString dakika(qint64 ms, const QTimeZone& dilim);
// Ay anahtarı `yyyy-MM`; 9999'dan büyük yıl '+' almadan yazılır (Qt sürümünden bağımsız; rfc3339 da böyle).
QString yilAy(const QDate& tarih);
// RFC 3339 UTC, saniyeye kesilmiş: `yyyy-MM-dd'T'HH:mm:ss'Z'` (eksi an aşağı yuvarlanır). Anytype tarih özellikleri
// (okur_ilk_bakis, okur_baslama, …).
QString rfc3339(qint64 ms);

}  // namespace kelam::anytype::kisa_tarih
