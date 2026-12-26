#pragma once

// Okuma planı dosyası: Android herkul/readingplan/ReadingPlanImporter.kt (parse + validate) aktarımı. Plan Orman
// Takip'te (tools/herkul/build_plan.py biçiminde) hazırlanır; her takvim günü için bir denetim noktası: bölüm sırası
// + o bölümün metnindeki ofsetle bir konum (locator). Saf işlevler, iş parçacığı güvenli.
//
// Biçim: kök `kitap_id` (zorunlu, boş değil), `kitap` (yoksa kimlik), `gunluk_kelime_hedefi` (0), `baslangic_tarihi`
// (ISO yyyy-MM-dd, zorunlu), `gunler` (boş olmayan dizi); gün `gun` (yoksa sıra+1), `tarih` (ISO, zorunlu),
// `kelime_hedefi_kumulatif` (0), `hedef {chapterIndex ≥ 0, href (boş değil), locator (nesne, aynen saklanır)}`.
// Fazladan alanlar yok sayılır. Sayılar org.json optInt kuralıyla okunur (JsonAlani.h).

#include <QDate>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>

#include <functional>
#include <optional>

namespace kelam {

struct PlanGunu {
    int gun = 0;
    QDate tarih;
    int bolum = 0;          // hedef.chapterIndex
    QString href;           // hedef.href
    QJsonObject konum;      // hedef.locator, aynen
    int kumulatifKelime = 0;
    int hedefOfset() const;      // locator.textPosition (yoksa 0; Android target())
    int bolumUzunlugu() const;   // locator.textLength (yoksa 0)
    bool operator==(const PlanGunu&) const = default;
};

struct OkumaPlani {
    QString planId;         // Orman Takip'in plan kimliği (plan dosyasında yok; alıcı doldurur)
    qint64 surum = 0;       // revision (alıcı doldurur)
    QString kitap, baslik;  // kitap_id, kitap
    int gunlukKelime = 0;
    QDate baslangic;
    QList<PlanGunu> gunler;   // gun sırasıyla
    QDate bitis() const;      // son günün tarihi, yoksa baslangic
    bool operator==(const OkumaPlani&) const = default;
};

// ReadingPlanImporter.parse: JSON değil, kök nesne değil ya da zorunlu bir alan eksik/geçersizse nullopt.
std::optional<OkumaPlani> planAyristir(const QString& json);

// ReadingPlanImporter.validate: bolumUzunlugu(bolum) o bölümün metin uzunluğu (bölüm ya da kitap yoksa nullopt).
// Günler gun sırasıyla: hreftenBolum(href) == bolum; locator'da textLength varsa bölüm uzunluğuna eşit;
// 0 ≤ textPosition ≤ uzunluk; (bolum, textPosition) bir öncekinden kesin büyük. Değilse false ve (verildiyse) neden
// (Türkçe, Android iletisinin karşılığı; plan içeriği yalnız gün ve bölüm numarasıyla anılır).
bool planDogrula(const OkumaPlani& p, const std::function<std::optional<int>(int bolum)>& bolumUzunlugu,
                 QString* neden = nullptr);

} // namespace kelam

Q_DECLARE_METATYPE(kelam::OkumaPlani)
