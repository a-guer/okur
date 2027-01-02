#pragma once

// Anytype özellik değerlerinin motorun okuduğu biçime dayanıklı karşılaştırması (ruling A3-1/C2, A3-5; tek kopya).
// Okur'un yazdığı değer motordan başka biçimde geri okunabilir: tarih milisaniyeli ISO ya da sayı (saniye/ms), `false`,
// `0` ve boş değer hiç okutulmayabilir, tek seçim (select) tek öğeli ad dizisi olarak okunur (heart v0.51.15:
// "Okunuyor" yazılır, ["Okunuyor"] okunur; tst_anytype_sayfa_motor test_motor_ozellik_bicimleri). Aşama 2'de
// KelimeYazici'nin anonim ad alanında doğdu (A2); kitap özellikleri (Aşama 3) aynı kuralları kullanır.

#include <QJsonObject>
#include <QJsonValue>

#include <optional>

namespace kelam::anytype::ozellik_degeri {

// `yyyy-MM-dd` ile başlayan (ardından `T`, boşluk ya da son) dize.
bool tarihMetni(const QJsonValue& v);
// Tarih değerinin ms'si: sayı (1e11'den küçükse saniye, değilse ms) ya da Qt::ISODateWithMs ile okunan tarih metni;
// başka her şey ya da okunamayan metin boş. Dilimsiz metin ("2026-01-05", "2026-01-05T08:00:00") makinenin YEREL
// saatiyle okunur (Qt); Okur hep `Z`'li RFC 3339 yazar. Başka biçim beklenirse (motorun geri okuması, Android'in "p"si)
// dilim açıkça ele alınmalı.
std::optional<qint64> tarihMs(const QJsonValue& v);
// Boş değer: yok, null, false, "", [] (motor boş/false değeri okunuşta vermeyebilir).
bool bos(const QJsonValue& v);
// İki değer aynı mı: ikisi de boş; ya da biri yok/null öbürü 0 (motor 0'ı vermeyebilir; `bos` 0'ı boş saymaz); ya da biri
// dize öbürü o dizeyi taşıyan tek öğeli dizi (seçim); ya da ikisi de tarih olarak okunup aynı an; ya da aynı sayı; ya da
// eşit JSON.
bool ayniDeger(const QJsonValue& a, const QJsonValue& b);

// İş sürerken kullanıcının Anytype'ta değiştirdiği özellik ezilmez (Aşama 3 genel denetimi I2): işin sonundaki geri okumada
// (geri) değeri ilk okunandan (ilk) farklı olan özellik yazilacak'tan çıkar, kayitli'daki değeri işten öncekine (eskiKayitli;
// yoksa hiç) döner. Sonraki iş sayfadaki değeri kayıttakinden farklı bulup elle verilmiş sayar.
// Değişen değer yazılacak olana ya da geri okunan sayfanın kendi kaydındaki değere (geriKayitli; kayıt okunamadıysa boş)
// eşitse onu Okur (öbür cihaz) yazmıştır: kullanıcının sayılmaz, Okur'un değeri yazılır (m-1).
void isteDegiseniBirak(QJsonObject* yazilacak, QJsonObject* kayitli, const QJsonObject& eskiKayitli, const QJsonObject& ilk,
    const QJsonObject& geri, const QJsonObject& geriKayitli);

}  // namespace kelam::anytype::ozellik_degeri
