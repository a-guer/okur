#pragma once

// Okuyucuda kelime dokunuşu (Android herkul/reader/HerkulPageView.tapAt ve sozluk/KelimeDeseni.kelimeAraligi).
// Kelime bölüm metninde (Bolum::metin) aranır, görünen metinde değil: dizginin hece sınırlarına koyduğu yumuşak
// tire bölüm metninde yoktur, satır sonunda bölünmüş kelime ("tefek-kürün") bütün alınır.

#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QList>
#include <QString>

#include <optional>
#include <utility>

namespace kelam {

// Dokunulan kelimenin iki yanında sözlüğe giden bağlam (blok sınırında kırpılır).
inline constexpr int BAGLAM_KARAKTERI = 60;

// metin'de konum'u içeren kelimenin (kelimeDeseni: içteki ' ’ - kelimeyi bölmez) aralığı [bas, son); konum
// boşluk ya da noktalamadaysa boş.
std::optional<std::pair<int, int>> kelimeAraligi(const QString& metin, int konum);

struct KelimeDokunusu {
    QString kelime;          // sunucuya giden biçim (kaynaktaki yumuşak tireler atılmış)
    int bas = 0, son = 0;    // bölüm metnindeki ham aralık [bas, son)
    QString baglam;          // blok içinde kelime ± BAGLAM_KARAKTERI (yumuşak tiresiz)
    int baglamOfseti = 0;    // baglam içinde kelimenin başı: baglam.mid(baglamOfseti, kelime.size()) == kelime
    QString anlam;           // Herkul anlamı: dokunulan yerin altındaki, yoksa kelimeye değen EtkinAralik::Anlam
};

// ham: dokunulan karakterin bölüm ofseti (EkranSayfasi::hamKonum). Bir blok (gövde ya da dipnot) içinde bir
// kelimeye düşmüyorsa (bloklar arası, boşluk, noktalama) boş. etkinler: sayfanın etkin aralıkları.
std::optional<KelimeDokunusu> kelimeDokunusu(const Bolum& bolum, const QList<EtkinAralik>& etkinler, int ham);

// Bölümün bütün kelimeleri, metindeki sırayla: kelimeDokunusu'nun bulacağı ham aralıklar [bas, son).
QList<std::pair<int, int>> bolumKelimeleri(const Bolum& bolum);

// Seçimden Lügat'e giden dokunuş (okuma araçları Task 5; seçim çubuğundaki Lügat). Seçili aralık [bas, son) (bölüm
// ofseti) aynen kalır; kelime = aralığın metni yumuşak tiresiz ve simplified(); boşsa ya da tek kelime SECIM_KELIME_SINIRI'ndan
// uzunsa (kod noktası) boş. Sınırı aşan birkaç kelime gelir (Lügat "Seçim uzun" der; UZUN_SECIM_BASLIGI'nda kesilir). baglam:
// bas'ın bloğunda iki yanda BAGLAM_KARAKTERI (yumuşak tiresiz; tek kelimelik seçimde kelimeDokunusu'nunkiyle aynı), blok
// sınırında kırpılır. anlam: tek kelimede aralığa değen, birkaç kelimede bütününü kapsayan ilk EtkinAralik::Anlam.
inline constexpr int SECIM_KELIME_SINIRI = 64;
inline constexpr int UZUN_SECIM_BASLIGI = 160;
std::optional<KelimeDokunusu> secimDokunusu(const Bolum& bolum, const QList<EtkinAralik>& etkinler, int bas, int son);

} // namespace kelam
