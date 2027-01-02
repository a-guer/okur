#pragma once

// Sözlük sunucusu JSON'u → modeller (Android sozluk/istemci/SozlukJson.kt aktarımı). Alan adları sunucudakiyle
// birebir; org.json'daki gibi eksik ya da JSON null alan nullopt / "" olur, dizgi olmayan değer metne çevrilir,
// nesne olmayan "tdv"/"kubbealti" yok sayılır, "tdv.tur" yalnız "dogrudan" ise Dogrudan'dır.

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QByteArray>
#include <QJsonValue>

#include <stdexcept>

namespace kelam {

class SozlukJsonHatasi : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

namespace sozluk_json {

// Kök bir JSON nesnesi değilse (dizi, HTML, bozuk) SozlukJsonHatasi fırlatırlar.
BakSonucu bak(const QByteArray& json);
// Sözlüklerden biri doluysa Madde (durum ne derse desin).
IfadeSonucu ifade(const QByteArray& json);
TdvMadde tdvMadde(const QByteArray& json);   // bolumler[].govde_html, bibliyografya_html
KubbealtiMadde kubbealtiMadde(const QByteArray& json);
// Bilinmeyen durum ya da yersiz "madde"/"baska" cevap değildir: SozlukJsonHatasi.
SoruCevabi soruCevabi(const QByteArray& json);
bool tdvSorVar(const QByteArray& saglik);          // /v1/saglik: sunucu soru cevaplıyor mu (alan yoksa hayır)
bool tdvSorGenelVar(const QByteArray& saglik);     // maddesiz soruyu da (tdv_sor_genel)
QList<Oneri> oneriler(const QByteArray& json);     // kökü dizi; eksik ve bilinmeyen sözlüğün öğesi atlanır
QList<KokMaddesi> kokler(const QByteArray& json);   // yakından uzağa; kimliği ya da başlığı olmayan öğe atlanır

// org.json optString'in değer → metin kuralı: null/eksik → nullopt; dize aynen; mantıksal "true"/"false"; tam sayı
// ondalıksız, kesirli sayı QString::number; dizi/nesne kompakt JSON metni. Eşitleme belgeleri de bunu kullanır.
std::optional<QString> degerMetni(const QJsonValue& deger);

// Gövde ayrıştırılabilir bir JSON nesnesi mi (istemcinin "JSON mu" denetimi: vekil HTML'i Ulaşılamadı'dır).
bool nesneMi(const QByteArray& json);
bool diziMi(const QByteArray& json);

} // namespace sozluk_json
} // namespace kelam
