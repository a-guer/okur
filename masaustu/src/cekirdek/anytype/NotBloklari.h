#pragma once

// Notun üç biçimi ve aralarındaki çeviri (tasarım §7.9):
//   blok listesi      Anytype'taki biçimli hâl (belge biçimi: type, text, checked, indent).
//   düzenleme metni   Defter'in düzenlediği metin. Satır başına bir blok; önekler: "# ", "## ", "### " başlık,
//                     "- " madde, "1. " numaralı madde, "> " alıntı, "[ ] " / "[x] " onay kutusu, öneksiz paragraf. Satır içi
//                     `**kalın**` ve `*italik*`. Yazı olarak gereken `*` ve satır başı önekleri `\` ile ("\- böyle").
//   düz metin         `not.note` kopyası: işaretsiz, satır başına bir blok.
//
// Satır içi işaretleme çözümü motorun sınırlayıcı yığınıyla aynıdır (any-block codec/anyblockjson/inline.go): eşi
// olmayan `*` yazı sayılır. Düzenleme metninde `*` dışındaki işaretler (`_`, `[`, `<`, `~`, ters tırnak) yazıdır ve
// yazarken kaçışlanır: kullanıcının yazdığı "<u" motorda 400 hatası vermez.

#include <QJsonArray>
#include <QString>
#include <QStringList>

#include <optional>

namespace kelam::anytype {

struct NotBloklari {
    static QJsonArray bloklar(const QString& duzenlemeMetni);
    // nullopt: bloklardan biri düzenleme metniyle gösterilemez (resim, tablo, toggle, renk (Okur'un zemini değil), bağlantı,
    // altı çizili, üstü çizili,
    // kod, blok içi satır, iç içe girinti). O not Okur'da salt okunurdur, bloklarına yazılmaz.
    static std::optional<QString> metin(const QJsonArray& anytypeBloklari);
    static QString duzMetin(const QJsonArray& anytypeBloklari);
    // Okunur hâl (salt okunur not, sürüm; P28: işaret görünmez). gorunenMetin: satır başına bir blok, maddede "• ", numaralıda
    // sıra numarası, kutuda ☐/☑. html: pano için anlamlı etiketler (h1–h3, ul/ol, blockquote, b, i). ekranHtml: aynı satırlar
    // TextEdit için (başlık kalın, madde asılı girintili; alıntı ve biten kutu `soluk` renkte).
    static QString gorunenMetin(const QJsonArray& anytypeBloklari);
    static QString html(const QJsonArray& anytypeBloklari);
    static QString ekranHtml(const QJsonArray& anytypeBloklari, const QString& soluk);
    // Normalleştirilmiş dizinin SHA-256'sının ilk 16 hex'i: yazılan blokla motordan geri okunanı aynı özeti verir (kaçış
    // farkları, yazılmayan varsayılanlar, kimlikler, hiza, vurgunun iç içe yazılış sırası sayılmaz).
    static QString ozet(const QJsonArray& anytypeBloklari);

    // `not.note` düz metninden ilk yazım: boş olmayan her satır bir paragraf, metin olduğu gibi (işaretleme yorumlanmaz).
    static QJsonArray duzMetinden(const QString& notMetni);
    // Düz metnin düzenleme biçimi: satırlar olduğu gibi (boş satırlar dahil), yazı olan işaretler kaçışlı.
    static QString duzdenMetin(const QString& duz);
    // Blokların düz metni yeniden bloklara çevrilince aynı blokları veriyor mu (ozet(duzMetinden(duzMetin(y))) == ozet(y)):
    // yalnız düz paragraflar. y: b'nin yazısı olan blokları, yazı bloklarının metni kenarları kırpılmış (A2-29: satır kenarı
    // boşluğu ve boş paragraf sayılmaz; tür, girinti, renk, zemin, vurgu sayılır; yazısız not yazılabilirdir). Değilse (renk, kalın, başlık, madde, resim…) düz metinli kayda bağlı not (sozcuk_notu) salt
    // okunurdur: Okur'daki değişiklik bloklarına yazılmaz (Aşama 2 Görev 7, K30).
    static bool duzYazilabilir(const QJsonArray& anytypeBloklari);
    // İki düz metin aynı mı: satır kenarındaki boşluklar ve boş satırlar sayılmaz (duzMetinden onları yazmaz).
    static bool ayniMetin(const QString& a, const QString& b);
    // Aynı nota iki yoldan yalnız satır eklenmişse (Defter'de yazarken not başka yoldan da uzamış) ikisini birden taşıyan metin;
    // biri eski satıra dokunmuşsa nullopt. taban: kullanıcı yazmaya başlarken notun düz metni; oteki: notun şimdiki, yeni:
    // kullanıcının yazdığı düzenleme metni. yeni, taban'ın sonuna eklemiş (son satırını da uzatmış olabilir), oteki araya ya da
    // sona satır eklemiş olmalı. Ötekinin satırları önce gelir; biri öbürünün ekini zaten taşıyorsa ikilenmez.
    static std::optional<QString> ekleriBirlestir(const QString& taban, const QString& oteki, const QString& yeni);
    static bool icerir(const QStringList& l, const QStringList& parca);   // parca, l'nin art arda satırları mı
    // Düz metin `uzun`, `kisa`nın yazılı satırlarının hepsini art arda taşıyor mu (ayniMetin'deki gibi kenar boşluğu ve boş
    // satır sayılmaz).
    static bool kapsar(const QString& uzun, const QString& kisa);
    // Eşitlemede bekleyen yerel yazım, sonra yazılmış uzak kayıtla karşılaşınca (8c düzeltme turu 1): ikisi de `taban`
    // düz metninin üstüne yazılmış. Uzak (düz) tabanın satırlarına dokunmadan yalnız sona satır eklemişse: yerel (düzenleme
    // metni, biçimi korunur) + uzağın eki, zaman sırasıyla. Yerel eki zaten taşıyorsa yerel. Uzak tabana dokunmuşsa nullopt.
    // Son satırın uzatılması da ek sayılır (8c düzeltme turu 2): uzatılan satır yerelde değişmemişse uzantı ona eklenir.
    static std::optional<QString> uzakEkiniEkle(const QString& taban, const QString& yerel, const QString& uzakDuz);
    // Simetriği (Mi-1): yerel (düzenleme metni) tabana yalnız eklemiş (son satırını da uzatmış olabilir), uzak eski satırlara
    // dokunmuş. Uzağın metni (kaçışlı düz) + yerelin eki, biçimiyle. Yerel tabana dokunmuşsa nullopt.
    static std::optional<QString> yerelEkiniEkle(const QString& taban, const QString& yerel, const QString& uzakDuz);
    // Okur'un vurgu notlarına koyduğu blok zemini mi (tasarım §7.10, Görev 9b): paletin altı renginin Anytype karşılığı
    // (anytypeRengi). Bu zemin notun okunuşuna karışmaz: notu salt okunur yapmaz (metin), özeti değiştirmez (ozet), düz
    // metne sızmaz. Başka bir zemin (kullanıcının) yine renk sayılır: not salt okunur kalır, Okur ona dokunmaz.
    static bool okurZemini(const QString& anytypeRengi);
    static bool yaziBlogu(const QJsonObject& blok);   // paragraf, başlık, madde, alıntı, onay kutusu
    // Yazı bloklarına `background_color` = zemin (boşsa bloklar olduğu gibi). Var olan başka (kullanıcının) zemine dokunmaz.
    static QJsonArray zeminli(const QJsonArray& bloklar, const QString& zemin);
    // Düz metnin ayniMetin'e göre özeti (8 hex): `not` kaydının HLC'si yalnız renk değişince de ilerler, metin değişti mi?
    static QString duzOzet(const QString& metin);
};

}  // namespace kelam::anytype
