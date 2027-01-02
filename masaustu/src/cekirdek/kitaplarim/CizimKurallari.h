#pragma once

// Eklenen kitaplardaki liste, tablo, resim ve bağlantıların ortak çizim kuralları (plan R11, R8). Saf işlevlerdir:
// ölçü ve durum tutmazlar, kötü girdide çökmez, boş ya da "yok" döner. Android `KitapCizimKurallari.kt` aynı kuralları
// uygular; ikisi de app/src/test/resources/kitaplarim/cizim-kurallari.json dosyasıyla sınanır. Bir kuralı
// değiştirirsen fikstürü ve iki istemciyi birlikte değiştir.

#include <QList>
#include <QSizeF>
#include <QString>
#include <QUrl>

#include <optional>
#include <utility>

#include "cekirdek/kulliyat/Modeller.h"

namespace kelam::cizim {

// Madde işareti. Sırasız: derinlik 1 "•", 2 "◦", ≥3 "▪". Sıralı: "<n>."; stil a/A iki tabanlı 26 harf (1 a, 26 z,
// 27 aa), i/I Roma (1–3999). Stilin gösteremediği sayı (harf için n < 1, Roma için dışı) ondalık yazılır.
// `devam` ise işaret çizilmez: boş döner.
QString listeIsareti(const ListeOgesi& oge);

// Basılı sayfa numarası işareti: "— 85 —".
QString sayfaIsareti(const QString& etiket);

// Tablo sütun genişlikleri. a_i = clamp(enAz_i, enAzSinir, enAzTavan), c_i = max(a_i, enCok_i). Σa > genislik ise
// (ya da iki liste aynı uzunlukta değilse) yok: tablo kart düzenine geçer. Σc ≤ genislik ise c; değilse artan yer
// a_i'ye (c_i − a_i) oranında paylaştırılır. Eksi, NaN ve ∞ değerler 0 sayılır (enCok = +∞ dahil), genislik sonlu değilse yok; enAzTavan < enAzSinir ise tavan = sınır.
std::optional<QList<qreal>> sutunGenislikleri(const QList<qreal>& enAz, const QList<qreal>& enCok, qreal genislik,
                                              qreal enAzSinir, qreal enAzTavan);

struct HucreYuksekligi {
    int satir = 0, satirAyir = 1;
    qreal yukseklik = 0;
};

// Satır yükseklikleri. Önce satırı tek satıra yayılan hücrelerin en yükseği; sonra satirAyir > 1 hücreler satıra
// göre (aynı satırda giriş sırasıyla) kapsadıkları satırların toplamından uzunsa fark son kapsanan satıra eklenir.
// satirSayisi ≤ 0 ya da > 1 048 576 (bozuk girdi) → boş liste. Tablo dışına taşan kapsam son satırda kesilir; satırı aralık dışı hücre yok sayılır; satirAyir < 1 → 1.
QList<qreal> satirYukseklikleri(int satirSayisi, const QList<HucreYuksekligi>& hucreler);

// Resmin çizim boyutu: o = min(1, sutun/w, sinir > 0 ? sinir/h : ∞); büyütülmez. Ölçüsü pozitif olmayan resim ya da
// sütun için (0, 0). NaN ve ∞ ölçü (0, 0) yapar; sinir ≤ 0 ya da NaN "sınırsız" sayılır.
QSizeF resimBoyutu(QSizeF dogal, qreal sutun, qreal sinir);

// Dış bağlantı kuralı (R8, R16; sunucudaki `epub._dis_adres` ile aynı sonucu verir, fikstür bunu sabitler).
// Kabul: (1) uzunluk ≤ 2048 Unicode kod noktası (UTF-16 birimi değil); (2) `\`, Cc/Cf/Cs/Zs/Zl/Zp kategorili karakter
// yok; (3) şema (ilk ":"e kadar) büyük/küçük harf duyarsız:
//  - `mailto`: ":" sonrası boş değil ve "?" yok (sorgu hiç kabul edilmez: `?attach=` e-posta istemcisine yerel dosya
//    ekletebilir). "#" serbesttir.
//  - `http`/`https`: ":" sonrası "//" ile başlar ve yetki bölümünün ("//" ile ilk "/", "?" ya da "#" arası) ana makinesi
//    geçerli (boş değil). Ana makine kuralı (Python `urlsplit(...).hostname` ve ValueError'larının karakter
//    düzeyinde karşılığı; `java.net.URI`/`QUrl` kullanılmaz):
//     a. Yetkide ASCII dışı karakter varsa: yetkiden "@", ":", "#", "?" silinir, Unicode NFKC'ye çevrilir
//        (`QString::normalized(NormalizationForm_KC)`, Kotlin `java.text.Normalizer`; sabit tablo yoktur) ve sonuç
//        "/", "?", "#", "@", ":" karakterlerinden birini içeriyorsa reddedilir (ör. U+FF20 "＠", U+2100 "℀" = "a/c").
//     b. "[" ve "]" ya ikisi de vardır ya da ikisi de yoktur (yetkinin her yerinde, kullanıcı bilgisi dahil).
//     c. İkisi de varsa: son "@"dan sonraki bölümde ("[" yoksa bile) ana makine şöyle seçilir: "[" ile başlıyorsa
//        ("[" öncesinde hiçbir şey olamaz) ilk "]"e kadar içi, "]"ten sonrası boş ya da ":" ile başlamalı; "[" yoksa
//        ilk ":"e kadar. Seçilen ana makine IPvFuture (`v`<≥1 onaltılık hane>`.`<≥1 karakter>, yalnız küçük `v`) ya da
//        IPv6 olmalı. IPv6: isteğe bağlı "%kapsam" (boş değil, "%" yok), 1–4 onaltılık haneli gruplar, en çok bir "::"
//        (en az bir grubun yerine), sonda isteğe bağlı noktalı IPv4 (4 sekizli, 1–3 hane, baştaki sıfır yok, ≤ 255;
//        iki grup sayılır), toplam 8 grup. Köşeli parantezde IPv4 ya da ad olmaz.
//     d. Ana makine ("[" yoksa son "@"dan sonra ilk ":"e kadar; varsa köşeli içi) boş olamaz. Kapı değeri denetlenmez.
// Bu kural geçen adresi "açılabilir" yapmaz: çağıran (Görev 9) açmadan önce `QUrl(adres, QUrl::StrictMode)` geçerli mi ve
// şema http/https/mailto mı diye ayrıca denetler; onay penceresi ana makineyi ACE biçiminde gösterir.
bool baglantiGuvenli(const QString& adres);

// Onay penceresinin ana makine satırı (Android `baglantiAnaMakinesi` ile aynı): kural geçmeyen adreste boş. `mailto`'da
// alıcılar yüzde kodu çözülmüş (virgülle ayrılmış, ", " ile birleşir; alan ACE'de: "ali@banka.com.tr%2Ekotu.com" →
// "ali@banka.com.tr.kotu.com"); çözülünce gizli karakter (CR/LF, yön işareti) çıkıyorsa ham; http/https'te kullanıcı bilgisi ve kapı atılmış ana makine, IPv6
// köşeli parantezle, öbürleri ACE biçiminde (`QUrl::toAce`, UTS46: tarayıcının gideceği ad; "iyi.com@kotu.com" →
// "kotu.com"). Ana makinede UTS46 sapma karakteri (ß, ẞ, ς, ZWNJ, ZWJ: IDNA sürümleri farklı eşler) varsa ya da ACE'ye
// çevrilemiyorsa çevrilmeden, küçük harfle gösterilir.
QString baglantiAnaMakinesi(const QString& adres);

// Onaylanan dış adres açılabilir mi: kural geçer ve ana makinede (mailto'da alıcıların alanlarında) sapma karakteri yok,
// ACE'ye çevrilebiliyor; mailto'da '#' yok (parça: "a@kotu.com#@banka.com.tr" banka gibi okunur, kotu.com'a gider) ve
// yüzde kodu çözülmüş her alıcıda '#', '?', gizli karakter yok, en çok bir '@' var (m4: "%23", "%40"); alan çözülmüş
// adla denetlenir ("fa%C3%9F.de" açılmaz); bozuk yüzde dizisi ("%zz") ya da alanda harf, rakam, '-', '.' dışında ASCII
// karakter varsa da açılmaz. Ortak fikstürün "baglantiAcilabilir" bölümü iki istemcide bunu sabitler.
// Değilse gösterilen ad tarayıcının gideceği ad olmayabilir: adres açılmaz (pencerede seçilip
// kopyalanabilir). Android `baglantiAcilabilir` sapma kuralını aynen uygular; çeviri hatasında açmamak A2 kapanış
// notudur (n1: Android'de de böyle olacak).
bool baglantiAcilabilir(const QString& adres);

// Açma kapısı (KitapVekili::disBaglantiAc): onaylanan adresin açılacak QUrl'si; açılmayacaksa geçersiz QUrl. Karar
// baglantiAcilabilir'indir (ortak fikstür; "Aç" görünen her adres açılır, eşlik düzeltme m4); QUrl TolerantMode'da
// kurulur, http/https'te QUrl'nin anladığı ana makine gösterilenle aynı olmalıdır.
QUrl acilacakAdres(const QString& adres);

// "#b_<s>_<i>" (s ≥ 1, i ≥ 0, ondalık, baştaki sıfır yok) → (bölüm sırası s − 1, "b_<s>_<i>"); başka her biçim yok.
std::optional<std::pair<int, QString>> icBaglanti(const QString& link);

}   // namespace kelam::cizim
