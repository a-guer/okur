#pragma once

// Okur'un bellekteki bölüm modelini (kulliyat/Modeller.h) AnyBlock v2 bloklarına çevirir (tasarım §8.2).
// Motorsuzdur: yalnız veri dönüştürür; yazımı Task 7 yapar. İşaretleme sözdizimi AnyBlock v2 SPEC §"inline marks":
// `**kalın**`, `*eğik*`, `<u>`, `<font color/background>`, `[söz](anytype://object?objectId=<kimlik>)`, `\n` yumuşak satır.

#include "cekirdek/kulliyat/Modeller.h"

#include <QJsonArray>
#include <QList>
#include <QString>

#include <functional>

namespace kelam::anytype {

// Bölüm metni (Bolum::metin) UTF-16 ofsetleriyle [bas, son) vurgu aralığı.
struct VurguAraligi {
    int bas = 0;
    int son = 0;
    QString renk;            // Okur rengi (anytypeRengi ile eşlenir); boşsa arka plan yok
    bool altiCizili = false;
};

struct CeviriAyari {
    // Katlanmış anahtardan Kelime sayfasının nesne kimliği; boşsa ya da boş dönerse bağlantı yazılmaz.
    std::function<QString(const QString& katliAnahtar)> kelimeNesnesi;
    QList<VurguAraligi> vurgular;
};

// Bölümün bütün sayfalarını bloklara çevirir; `girinti` her bloğun `indent`'idir (0..32).
QJsonArray bolumBloklari(const kelam::Bolum& bolum, const CeviriAyari& ayar, int girinti);

// `* \ ` [ ] ~ < _` karakterlerinin ve geçerli bir HTML varlığı başlatan `&`'in (`&amp;`, `&lt;`, `&#65;`…) önüne `\` koyar.
QString kacis(const QString& metin);

// `[<kaçışlı etiket>](anytype://object?objectId=<yüzde-kodlu kimlik>)`: çeviricinin yazdığı bağlantı biçimi.
QString nesneBaglantisi(const QString& etiket, const QString& nesne);

// Okur işaret rengini (#RGB/#ARGB/#RRGGBB/#AARRGGBB, yuva başvurusu, adlı renk) Anytype'ın on renginden
// en yakınına eşler: grey, yellow, orange, red, pink, purple, blue, ice, teal, lime. Alfa yok sayılır. Paletin altı yuvası
// (renkYuvasi) sabit tabloyla: yellow, red, lime, ice, orange (kahve), grey.
QString anytypeRengi(const QString& okurRengi);

} // namespace kelam::anytype
