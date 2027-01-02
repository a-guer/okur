#pragma once

// Kelime sayfasının Okur bloklarını ve özelliklerini kelime girdisinden hesaplayan SAF planlayıcı (Okur × Anytype
// Aşama 2, Görev 3; tasarım §6.3). Motorsuzdur, G/Ç yapmaz; yazımı KelimeYazici (Görev 5) yapar. Android eşi
// (anytype/cekirdek/KelimeSayfasiPlani.kt) aynı girdiden aynı planı üretir (ortak fikstür kelime_plani.json).
//
// Sayfa düzeni (bölüm sırası sabit; boş bölüm başlığıyla birlikte yazılmaz; başlıklar heading_3, ötekiler paragraph):
//   bas:herkul    "Herkul anlamı"   girdinin yazılışlarının Herkul anlamları birleşik (aynı anlamın sayıları toplanır),
//                                   sayı azalan, eşitlikte UTF-16 birim sırası (A2-10); anlam başına bir blok
//                                   `herkul:<anlam>`. Birden çok anlam varsa her satır `<anlam> <font color="grey">·
//                                   N kez</font>`, tek anlamda yalnız `<anlam>`.
//   bas:tdv       "TDV"             her tdvId için (sözcük sırasıyla, tekil) `tdv:<id>:baslik` `**<tdvBaslik>**` ve
//                                   tanım boş değilse `tdv:<id>:tanim` tanım. Madde birden çok sözcükteyse temsilci
//                                   sonBakis'i en büyük olan (eşitlikte sözcük anahtarı büyük olan; TDV listesi
//                                   kuralı); tdvBaslik boşsa gorunen.
//   bas:kubbealti "Kubbealtı"       kaydı olan her kubbealtiId için (sözcük sırasıyla, tekil) `kub:<id>:baslik`
//                                   `**<baslik>**` (Arapça varsa ardından bir boşluk ve Arapça) ve boş olmayan her
//                                   anlam numbered_list_item `kub:<id>:<sira>` (aynı sıra yinelenirse `<sira>~<n>`).
//   bas:notlar    "Notlarım"        yalnız not varsa; not blokları KelimeYazici'nındır (Görev 7), planda yalnız
//                                   `notlar` (sozcuk_notu anahtarları, olusturma sırasıyla). Not yoksa başlık yazılmaz
//                                   ama `bas:notlar` korunacaklara girer: sayfada varsa (son not silindi, altında
//                                   kullanıcı blokları olabilir) silinmez.
//   bas:yerler    "Geçtiği yerler"  en yeni 50 bakış (girdi sırası), her biri `yer:<bakış anahtarı>` yerEtiketi(bakış);
//                                   aşarsa `yer:fazla` `<font color="grey">… ve N yer daha</font>`.
// Metinler kacis'lidir (yerEtiketi'ninki hazır gelir). "Boş" her yerde yalnız boşluktan ibaret de demektir; boşluk
// QChar::isSpace (Kotlin Char.isWhitespace ile eş: NBSP, U+2000–200A, U+3000 dahil).
//
// korunacakOnekler: kaydı olmayan her kubbealtiId için `kub:<id>:`; Kubbealtı bölümü bu yüzden boş kalıyorsa
// `bas:kubbealti` da (önbellek boşken sayfadaki eski Kubbealtı blokları silinmesin); not yoksa `bas:notlar`.
//
// Plan girdinin, anlamların, Kubbealtı kayıtlarının ve yerEtiketi'nin saf işlevidir; yerEtiketi'nin saat dilimi de planın
// girdisidir (aynı dilimde iki istemci aynı planı üretir; ortak fikstür sabit dilim kullanır). Biçim değişince
// KELIME_PLAN_SURUMU (KelimeDizini.h) artırılır.
//
// ozellikler: name (gorunen), okur_kelime_anahtari, okur_tdv_listesi, okur_favori, okur_ilk_bakis, okur_son_bakis
// (RFC 3339 UTC, saniyeye kesilmiş: `yyyy-MM-ddTHH:mm:ssZ`), okur_bakis_sayisi.

#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimeZone>

#include <functional>
#include <optional>

namespace kelam::anytype {

inline constexpr int YER_SINIRI = 50;   // "Geçtiği yerler"de en çok bu kadar bakış

// Kubbealtı maddesinin yerel önbellekteki hâli (`anytype.kubbealti.<kubbealtiId>`).
struct KubbealtiKaydi {
    QString baslik;
    std::optional<QString> arapca;
    QList<kelam::KubbealtiAnlam> anlamlar;
};
bool operator==(const KubbealtiKaydi& a, const KubbealtiKaydi& b);

// {"baslik": …, "arapca": … (yoksa yazılmaz), "anlamlar": [{"sira": n, "metin": …}, …]}.
QJsonObject kubbealtiJson(const kelam::KubbealtiOzet& ozet);
// baslik boş (yalnız boşluk dahil) ya da metin değilse, arapca varsa metin değilse, anlamlar dizi değilse ya da bir anlam
// {sira: tam sayı, metin: metin} değilse nullopt.
std::optional<KubbealtiKaydi> kubbealtiJsondan(const QJsonObject& json);

struct PlanBlogu {
    QString k;          // kararlı, içerikten türeyen anahtar (yukarıdaki biçimler)
    QJsonObject blok;   // {"type": …, "text": …}
    bool operator==(const PlanBlogu&) const = default;
};

struct KelimeSayfasiPlani {
    QString ad;
    QList<PlanBlogu> okurBloklari;
    QStringList notlar;
    QJsonObject ozellikler;
    QSet<QString> korunacakOnekler;
};

// Katlanmış yazılıştan Herkul anlamları (HerkulAnlamlari::anlamlar ile aynı sözleşme).
using AnlamKaynagi = std::function<QList<kelam::AnlamSayisi>(const QString& katli)>;

KelimeSayfasiPlani kelimePlani(const KelimeGirdisi& girdi, const kelam::HerkulAnlamlari& anlamlar,
                               const QHash<QString, KubbealtiKaydi>& kubbealti,
                               const std::function<QString(const kelam::Bakis&)>& yerEtiketi);
KelimeSayfasiPlani kelimePlani(const KelimeGirdisi& girdi, const AnlamKaynagi& anlamlar,
                               const QHash<QString, KubbealtiKaydi>& kubbealti,
                               const std::function<QString(const kelam::Bakis&)>& yerEtiketi);

// "Geçtiği yerler" satırı (servis kitap/bölüm/sayfa bilgisini bulup bununla kurar):
// `<Kitap adı> · <bölüm başlığı>, s.<basılı sayfa> — “<cevreMetin>” <font color="grey">· <kisa_tarih::gun></font>`.
// Sayfa yoksa (ya da ≤ 0) ", s.…" düşer; bölüm başlığı boşsa " · <bölüm başlığı>" düşer. Metinler kacis'lenir,
// cevreMetin'in boşlukları teklenir (QString::simplified).
QString yerEtiketi(const QString& kitapAdi, const QString& bolumBasligi, std::optional<int> basiliSayfa,
                   const QString& cevreMetin, qint64 tarih, const QTimeZone& dilim);

} // namespace kelam::anytype
