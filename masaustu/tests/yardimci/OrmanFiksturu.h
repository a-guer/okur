#pragma once

// Orman altın fikstürleri (tests/veri/orman/*.json.qz; biçim BENIOKU.md'de). Android üreticisinin döktüğü değerler
// C++ çevirisiyle bit bit karşılaştırılır. Dosyalar kaynak ağacından okunur (KELAM_DEPO_KOKU; kopya yok).

#include "cekirdek/orman/SahneTurleri.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace kelam::orman {

// tests/veri/orman/<ad> (ad: "temel.json.qz" gibi tam dosya adı), qUncompress + JSON. Okunamazsa qFatal.
QJsonDocument fiksturOku(const QString& ad);

// "f:3f800000" → float, "d:3ff0000000000000" → double (bitler aynen). Biçim bozuksa qFatal.
float fF(const QJsonValue& deger);
double fD(const QJsonValue& deger);
// Fikstür kodlaması: float → "f:3f800000", double → "d:3ff0000000000000" (karşılaştırma ve iletiler için).
QString fMetin(float deger);
QString dMetin(double deger);

// Fikstürdeki bir Sahne nesnesi (BENIOKU "Sahne": bounds, instances, framed, drySpots, mask, caps) → OrmanSahnesi.
// "framed" farkları instances'ın kopyasına uygulanır.
OrmanSahnesi sahneOku(const QJsonObject& sahne);

// BENIOKU "Sahne özeti": üretimin sahneOzeti'si (DogaSahnesi.h) küçük harf onaltılık, fikstürün "sha256" alanı gibi.
QString sahneOzetiMetni(const OrmanSahnesi& sahne);

// İlk farkın metni ("örnek 1234 alan yaw: beklenen 3f8…, bulunan 3f9…"); aynıysa boş. Sıra: sınırlar, örnekler,
// çerçeve, kuru yerler, maske, kapaklar, en sonda özet (sha256).
QString sahneFarki(const OrmanSahnesi& bulunan, const QJsonObject& beklenen);

// sahneFarki boş değilse QFAIL eder. QFAIL yalnız bu işlevden döner: çağıran sonra
// `if (QTest::currentTestFailed()) return;` ile durmalı.
void ayniSahne(const OrmanSahnesi& bulunan, const QJsonObject& beklenen);

} // namespace kelam::orman
