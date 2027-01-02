#pragma once

// Seçilen söz öbeği (tasarım 2026-12-24 §5): yazılışın düzeltilmesi, kelimelere ayrılması ve parçaların bakış istekleri. Düzeltme
// ve ayırma sözlük sunucusununkiyle aynıdır (sozluk-sunucu ifade.py ifade_duzelt, ifade_parcalari); ortak vakalar
// tests/veri/ifade_yazilislari.json'da, telefonun sınaması da onu okur.

#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace kelam {

inline constexpr int EN_COK_IFADE_KELIMESI = 6;
inline constexpr int EN_COK_IFADE_PARCASI = 4;
inline constexpr int EN_UZUN_IFADE = 64;   // kod noktası (sunucunun sınırı)

// Tire çeşitleri "-" olur, satır sonunda bölünen kelime birleşir, görünmez ve denetim karakterleri ile kenar noktalaması düşer,
// boşluklar tekleşir.
QString ifadeDuzelt(const QString& s);
// Öbeğin kelimeleri; ayrı yazılmış tamlama eki ("mevhibe i") önceki kelimeye katılır, noktalama kelime sayılmaz.
QStringList ifadeParcalari(const QString& s);

// Tek: bugünkü kelime araması. Obek: 2–6 kelime, en çok 64 kod noktası. Uzun: fazlası (istek gitmez).
enum class SecimTuru { Tek, Obek, Uzun };
SecimTuru secimTuru(const QString& s);

// Seçilen öbeğin (secim.kelime) bakılacak parçaları, sırayla: en çok 4; "ve, ile, bir, bu, o, da, de, ki" atlanır. Bağlamları
// kitaptakidir (öbeğin kelimeleri ve geniş çevresi, boşluklarıyla): aynı kelimeye kitapta tek başına bakmakla önbelleği ortaktır.
QList<BakIstegi> parcaIstekleri(const BakIstegi& secim);

// Sözlük başlığı (parantezi atılmış; " – " ile ayrılmış yazılışlarından biri) bütün öbek mi, yoksa yalnız bir kelimesi mi.
// Boşluksuz katlı karşılaştırılır; ı/i ve yan yana aynı harf birdir (sunucunun bitisik_anahtar'ı, telefonun baslikObeginMi'si).
// İkisinde de öbüründe olmayan uzatma varsa söz başkadır (Hâkim ≠ Hakîm); yalnız birinin yazmadığı uzatma ayırmaz.
bool baslikObeginMi(const QString& baslik, const QString& ifade);

// Öbeğin önbellek anahtarı: "ifade<sürüm>|<öbek>|<geniş sol>|<geniş sağ>" (düzeltilmiş öbek; parçalar güçlü anahtar). Cevap
// cümledeki anlama bağlı olduğundan çevre metin de girer. ifadeOneki: "ifade<sürüm>|<öbek>", ardından gelen "|" ile öbeğin bütün
// cümleleri.
QString ifadeAnahtari(const BakIstegi& istek, QStringView surum = BAKIS_SURUMU);
QString ifadeOneki(const QString& ifade, QStringView surum = BAKIS_SURUMU);

} // namespace kelam
