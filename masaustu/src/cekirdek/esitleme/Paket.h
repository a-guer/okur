#pragma once

// Push gövdesi, paketleme ve göndermeden önceki yerel denetim (sunucunun `sync_change` kuralları).

#include "cekirdek/esitleme/EsitlemeSunucusu.h"

#include <QJsonValue>

namespace kelam::paket {

constexpr int EN_COK_DEGISIKLIK = 500;
constexpr qsizetype EN_COK_BAYT = 4194304;   // istemci sınırı (sunucu 6 MB)
constexpr qsizetype BELGE_SINIRI = 262144;   // sunucunun SYNC_DOC_MAX'ı
constexpr int ANAHTAR_SINIRI = 256;          // kod noktası
constexpr qint64 GELECEK_SINIRI_MS = 86400000;

// Bir değişikliğin push gövdesindeki kompakt JSON'u: {"deleted":…,"doc":…|null,"hlc":…,"key":…,"ns":…}.
QByteArray degisiklikJson(const GidenDegisiklik& d);
// {"changes":[…]} (kompakt; gönderilen baytların kendisi).
QByteArray govde(const QList<GidenDegisiklik>& degisiklikler);
// Sırayı koruyarak ≤ enCokDegisiklik ve govde() ≤ enCokBayt olan paketler. Tek başına sınırı aşan değişiklik
// kendi paketinde kalır (sunucu body_too_large derse motor onu düşürür).
QList<QList<GidenDegisiklik>> paketle(const QList<GidenDegisiklik>& degisiklikler,
                                      int enCokDegisiklik = EN_COK_DEGISIKLIK, qsizetype enCokBayt = EN_COK_BAYT);
// Sunucunun reddedeceği değişikliğin kodu: "bad_ns" | "bad_key" | "bad_hlc" | "hlc_future" | "too_large".
std::optional<QString> yerelDenetim(const GidenDegisiklik& d, qint64 simdi);
// Sunucunun ölçtüğü belge boyu: Python json.dumps(ensure_ascii=False, separators=(",", ":"))'in UTF-8 boyu
// (Android SunucuJsonBoyu). Sayılar Qt'nin yazdığı biçimle sayılır (gönderilen de odur).
qsizetype sunucuJsonBoyu(const QJsonValue& deger);

} // namespace kelam::paket
