#pragma once

// Anytype masaüstü `custom.css` dosyasına Okur'un eklediği bölüm (tasarım §8.3): Herkul Mushaf'ı `data:` olarak gömen
// `@font-face` (yalnız Arapça aralıklarda) ve editör metninin font ailesinin başına bu aileyi koyan kural.
// Bölüm `/* okur:baslangic */ … /* okur:son */` satırlarıyla sınırlıdır; dosyanın geri kalanına dokunulmaz.
// Yalnız eşleşmiş başlangıç+bitiş bölümdür; bitiş, önündeki en yakın başlangıçla eşleşir. Eşi olmayan işaretten yalnız
// işaret satırı kaldırılır, çevresi kullanıcının sayılır (yarım kalmış eski Okur kuralları dosyada kalabilir: emin
// olunmayan satır silinmez); işaret kullanıcının yazısıyla aynı satırdaysa o satıra dokunulmaz.
// `birlestir` ve `cikar` yinelenince aynı sonucu verir.
// Motorsuzdur: yalnız metin dönüştürür.

#include <QByteArray>
#include <QString>

namespace kelam::anytype {

// İşaret satırları dahil, satır sonuyla biten tek bölüm; yalnız ASCII. `yaziTipiTtf` ham TTF baytlarıdır.
QString okurBolumu(const QByteArray& yaziTipiTtf);

// `mevcut` içindeki ilk Okur bölümünü `okurBolumu` ile değiştirir, ötekileri çıkarır; hiç yoksa sona ekler. Bölümün
// önünde satır sonu yoksa bir tane eklenir (`cikar` onu geri almaz); başka içerik aynen kalır.
QString birlestir(const QString& mevcut, const QString& okurBolumu);

// Bütün Okur bölümlerini ve kendi satırındaki eşsiz işaretleri siler; başka içerik (boş satırlar dahil) aynen kalır.
QString cikar(const QString& mevcut);

} // namespace kelam::anytype
