#pragma once

// Anytype masaüstü uygulamasının kullanıcı klasörü ve oradaki `custom.css` (Aşama 3 Ek §5, tasarım §8.3). Motorsuzdur:
// yalnız dosya sistemine bakar. Anytype (anytype-ts, Electron) `custom.css`'i `userData` klasöründen okur:
// `userData` = uygulama veri kökü + uygulama adı; `<userData>/devconfig.json`'daki `userDataPath` doluysa o.

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <optional>

namespace kelam::anytype {

struct AnytypeUygulamaKlasoru {
    QString klasor;              // custom.css'in bulunduğu (bulunacağı) klasör
    bool ozelCssKapali = false;  // devconfig.json'da "disableCss": true (Anytype menüsünde "Apply custom CSS" kapalı)
};

// Uygulama veri kökleri, aranış sırasıyla. `KELAM_ANYTYPE_UYGULAMA_KOKU` doluysa yalnız o (sınamalar).
// Linux: `$XDG_CONFIG_HOME` (boşsa `~/.config`), Flatpak `~/.var/app/io.anytype.anytype/config`,
// Snap `~/snap/anytype/current/.config`. macOS: `~/Library/Application Support`.
QStringList varsayilanKokler();

// Her kök için önce `anytype`, sonra `Anytype` alt klasörü aday olur; içinde `devconfig.json` dosyası olan ilk aday
// seçilir. JSON'daki `userDataPath` mutlak bir yolsa klasör odur. Bozuk JSON: klasör adayın kendisi, CSS kapalı değil.
// Hiçbir aday yoksa boş (Anytype bu bilgisayarda kurulu değil).
std::optional<AnytypeUygulamaKlasoru> anytypeUygulamaKlasoru(const QStringList& kokler = varsayilanKokler());

// Anytype kaldırılmış (devconfig.json yok) ama klasörü kalmış olabilir: aynı adaylardan içinde `custom.css` duranlar. Yalnız
// Okur bölümünü çıkarmak için; `userDataPath` ile taşınmış klasör devconfig.json olmadan bilinemez.
QStringList kalanOzelCssKlasorleri(const QStringList& kokler = varsayilanKokler());

// `<klasor>/custom.css`'e Okur bölümünü yazar (`acik`) ya da çıkarır. Okur bölümü dışındaki baytlar aynen kalır
// (tek ek: dosya satır sonuyla bitmiyorsa bölümden önce bir satır sonu; bkz. OzelCss.h).
// Sonuç mevcut içerikle aynıysa dosyaya hiç dokunmaz (dosya yokken kapatmak dosya oluşturmaz); değilse atomik yazar.
// Başarıda true. Hata olursa false, dosya değişmez ve `hata` (boş değilse) yol içermeyen Türkçe tek cümle alır.
bool ozelCssUygula(const QString& klasor, bool acik, const QByteArray& yaziTipiTtf, QString* hata);

} // namespace kelam::anytype
