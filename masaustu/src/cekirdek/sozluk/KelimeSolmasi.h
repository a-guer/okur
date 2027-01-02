#pragma once

// Okudukça rengin solması: saf kural, telefonla birebir (docs/superpowers/specs/2026-12-26-okur-sunum-design.md §5; ortak örnekler
// e2e/src/test/resources/solma-ornekleri.json, tests/tst_kelime_solma.cpp).
//
// Kayıt: ad alanı `kelime_solma`, anahtar katlı yazılış, belge {gunler: [20813, 20815]}: yazılışın okunduğu günler (epoch ms / 86400000,
// UTC; artan, tekil). Puan saklanmaz, her seferinde bütün geçmişten bulunur; bu yüzden eski günler atılmaz. Yalnız boyalı yazılış
// için sorulur: boyalı olup olmadığını SozlukOzeti söyler.

#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QJsonObject>
#include <QList>

#include <optional>

namespace kelam::kelime_solma {

inline constexpr qint64 GUN_MS = 86'400'000;
inline constexpr int EN_COK_PUAN = 8;
inline constexpr int YALNIZ_ISARET = 4;   // son adım: dolgu yok, yalnız küçük kırmızı işaret

// `an`ın (epoch ms) UTC günü.
qint64 gun(qint64 an);

// Yazılışın puanı, 0–EN_COK_PUAN; rengi kaldırılmışsa nullopt (ne renk ne işaret). Listeler sırasız ve yinelenen değerli olabilir.
//   bakislar      yazılışa bakılan anlar (ms)
//   gunler        yazılışın kaydındaki okunan günler
//   kayit         yazılışın kelime_rengi kaydı
//   baslikBakisi  yazılış bir sözcüğün başlığıysa o sözcüğe ilk bakış (ms); yalnız bakislar boşken kullanılır
std::optional<int> puan(const QList<qint64>& bakislar, const QList<qint64>& gunler, const std::optional<RenkKaydi>& kayit,
                        std::optional<qint64> baslikBakisi = std::nullopt);

// 0 tam renk, sonra giderek soluk, YALNIZ_ISARET.
constexpr int adim(int puan) { return puan / 2; }

// Belgedeki günler, artan ve tekil; sayı olmayan öğe atlanır. `gunler` dizisi yoksa nullopt (bozuk belge).
std::optional<QList<qint64>> gunleri(const QJsonObject& doc);
// Günler artan ve tekil yazılır; taban'daki bilinmeyen alanlar korunur.
QJsonObject belge(const QList<qint64>& gunler, const QJsonObject& taban = {});
// İki kümenin birleşimi, artan ve tekil.
QList<qint64> birlestir(const QList<qint64>& a, const QList<qint64>& b);

} // namespace kelam::kelime_solma
