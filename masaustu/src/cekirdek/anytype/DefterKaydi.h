#pragma once

// Defter'in bu bilgisayardaki kaydı (Anytype Aşama 1 Task 8). Defter Anytype'tan değil Okur verisinden çizilir; `not.note`
// düz metin olduğu için üç şey ayrıca saklanır (Depo durum tablosu, `anytype.` önekli). "Hesaptan çık" sayfadan okunanları
// siler; Anytype'a henüz gitmemiş olabilecek `anytype.defter.` ve `anytype.onceki.` kalır (I1, yeniden girişte yazılır):
//
//   anytype.defter.<not>              {"m": "<düzenleme metni>", "b": true?}   ya da {"s": true}
//       Notun biçimli hâli: Anytype'tan son okunan bloklar (NotBloklari::metin) ya da Defter'de yazılan. Yalnız düz hâli
//       kaydın `note`'uyla aynıysa geçerlidir; değilse (telefondan yenisi gelmiş) `note` gösterilir. "b": Defter'de yazıldı,
//       Anytype'a henüz gitmedi (`not_yaz` işi metinsiz gelirse bundan tamamlanır). "s": not Anytype'ta Okur'un
//       gösteremediği biçimler taşıyor, salt okunur.
//   anytype.onceki.<not>.<zaman>      {"a": "<kim>", "z": <ms>, "m": "<düzenleme metni>"}
//       Defter'de düzenleme sürerken başka yoldan gelmiş ve kullanıcının yazdığıyla değişmiş hâl (tasarım §7.9). `not_yaz`
//       işi bunu Anytype'ta notun altına "Önceki sürüm" bloğu olarak ekleyince silinir; o andan sayfadan okunur (aşağıda).
//   anytype.surumler.<not>            [{"b": "<başlık>", "m": "<düzenleme metni>"}, …]
//       Notun altında duran, Okur'un yazdığı sürüm blokları ("Önceki sürüm", "Okur'daki sürüm"), Anytype'tan son okunan
//       hâliyle (P25). Kullanıcı Anytype'ta silerse buradan da gider.
//   anytype.sayfadakiler.<kitap>      [<bölüm>,…]
//       Kitap sayfasında metni bulunan bölümler: başka cihazda okunmuş ya da ilk aktarımda okunmuş sayılmış olabilir.
//   anytype.cihazlar                  {"<kurulum kimliği>": "<ad>", …}
//       Hesaptaki Okur cihazlarının adları (OturumKaydi::adlar'dan): notun işaretinde kimin yazdığı.
//   anytype.yazan.<not>               {"h": "<HLC>", "z": <ms>}
//       Notun metnini son olarak Anytype'taki düzenleme yazdı (NotEsitleyici, kayıt bu cihazın HLC'siyle): kaydın HLC'si
//       hâlâ "h" ise Defter'in işareti "Anytype · <z>" der (z: Anytype nesnesinin değişme zamanı). Birleşmede yazılmaz.
//
// Yazanlar: veri iş parçacığı (Defter'in yazımı) ve Anytype iş parçacığı (motordan okunan).

#include "cekirdek/isaret/IsaretPlani.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QSet>
#include <QString>

#include <optional>

namespace kelam {
class Depo;
}

namespace kelam::anytype {

struct DefterNotu {
    QString metin;            // düzenleme metni (NotBloklari)
    bool saltOkunur = false;
    bool bekliyor = false;    // Defter'de yazıldı, Anytype'a henüz gitmedi
    bool operator==(const DefterNotu&) const = default;
};

struct OncekiNot {
    QString kayit;    // durum anahtarı
    QString ad;       // kimin yazdığı: "Anytype", cihazın adı, bilinmiyorsa "başka cihaz"
    qint64 zaman = 0;
    QString metin;    // düzenleme metni
    bool operator==(const OncekiNot&) const = default;
};

// Notun altında duran sürüm (sayfadan okunan).
struct SurumNotu {
    QString baslik;
    QString metin;    // düzenleme metni
    bool operator==(const SurumNotu&) const = default;
};

// Defter'de bir notun kaydı (VeriServisi::defterNotuYaz).
struct DefterYazimi {
    IsaretPlani plan;       // not kaydının yazımı (silinen not: silme ya da boşalan `note`)
    QString anahtar, kitap;
    QString metin;          // düzenleme metni; boş: not silindi
    QString taban;          // düzenleme başlarken notun düz metni: kayıt artık bu değilse öteki hâl saklanır (§7.9)
    // Yazım başarılı olunca `anahtar`ın Defter taslağı aynı işlemde düşer (birleşme k5, Ö-1); metni `metin` değilse (o arada
    // yenisi yazıldı) kalır. Silinmiş notun yerine yeni not yazılırken eski anahtar buradadır: onun taslağı koşulsuz düşer.
    QString taslak;
    // `metin`in yanında kalan, bu cihazda yazılmış metinler: aynı işlemde notun "Önceki sürüm"ü olur (tasarım 2026-12-24 N6).
    QStringList yaninda = {};
};

// Defter'in depodan okuduğu her şey (veri iş parçacığında kurulur, GUI'ye değer olarak gider).
struct DefterVerisi {
    QString kitap;
    QSet<int> okunan;                            // `okunan_bolum` kayıtları ve sayfada metni olan bölümler
    QHash<QString, DefterNotu> notlar;           // not anahtarı → biçimli hâli (bütün kitaplar)
    QHash<QString, QList<OncekiNot>> oncekiler;  // not anahtarı → saklanan eski hâller, eskiden yeniye
    QHash<QString, QList<SurumNotu>> surumler;   // not anahtarı → sayfadaki sürümler, sayfa sırasıyla
    QString buCihaz;                             // bu kurulumun kimliği (kayıtların HLC cihazı)
    QHash<QString, QString> cihazlar;            // kurulum kimliği → ad (bu cihaz hep var)
    QHash<QString, qint64> anytypeYazdi;         // not anahtarı → Anytype'taki değişme zamanı (kaydı son yazan Anytype)
    quint64 sonYazim = 0;                        // IsaretVekili'nin işlenmiş son yazım sırası
};

// §7.9 yazma kararı (VeriServisi::defterNotuYaz; Android `defterYazimKarari`, ortak fikstür defter-gruplama.json): Defter'de
// yazılan `metin` (düzenleme metni; silme değil) düzenleme başlarken notun düz metni `taban`'a göre yazılmıştı. Kaydın bugünkü
// düz metni `simdikiDuz` (nullopt: kayıt yok ya da silinmiş), saklı biçimli hâli `bicimli`. Kayıt notluysa ve hem tabandan hem
// yazılandan ayrıysa (başka yoldan değişmiş): öteki hâl nota yalnız satır eklemişse ikisi birleşir (P27, `metin` birleşik),
// değilse yazılan geçer, öteki hâl `onceki` olur (ad `otekiAd`, zaman `otekiZaman`; metni, düz hâli kayıtla aynı ve salt
// okunur değilse biçimli hâl, değilse kaydın düz metninin düzenleme hâli). Öteki durumlarda yazılan olduğu gibi geçer.
struct YazimKarari {
    QString metin;                   // yazılacak düzenleme metni
    std::optional<OncekiNot> onceki; // saklanacak öteki hâl (kayit alanı boş)
    bool operator==(const YazimKarari&) const = default;
};
YazimKarari yazimKarari(const std::optional<QString>& simdikiDuz, const std::optional<DefterNotu>& bicimli,
                        const QString& taban, const QString& metin, const QString& otekiAd, qint64 otekiZaman);

namespace defter_kaydi {

inline const QString NOT_ONEKI = QStringLiteral("anytype.defter.");
inline const QString ONCEKI_ONEKI = QStringLiteral("anytype.onceki.");
inline const QString SAYFA_ONEKI = QStringLiteral("anytype.sayfadakiler.");
inline const QString SURUM_ONEKI = QStringLiteral("anytype.surumler.");
inline const QString CIHAZLAR = QStringLiteral("anytype.cihazlar");
inline const QString YAZAN_ONEKI = QStringLiteral("anytype.yazan.");

std::optional<DefterNotu> notOku(const Depo& depo, const QString& not_);
void notYaz(Depo& depo, const QString& not_, const DefterNotu& d);
void notSil(Depo& depo, const QString& not_);
QList<OncekiNot> oncekiler(const Depo& depo, const QString& not_);
void oncekiYaz(Depo& depo, const QString& not_, OncekiNot o);
QList<SurumNotu> surumler(const Depo& depo, const QString& not_);
// Boş liste kaydı siler. Değişmediyse yazmaz (false).
bool surumlerYaz(Depo& depo, const QString& not_, const QList<SurumNotu>& l);
// Not silindi: biçimli hâli, saklanan ve sayfadan okunan sürümleri gider.
void notunHepsiniSil(Depo& depo, const QString& not_);
// Sayfadaki bölümler; değişmediyse yazmaz (false).
bool sayfadakileriYaz(Depo& depo, const QString& kitap, const QSet<int>& bolumler);
// sayfadakileriYaz'ın yazdığı (K19); kayıt yoksa ya da bozuksa boş.
QSet<int> sayfadakiler(const Depo& depo, const QString& kitap);
QHash<QString, QString> cihazlar(const Depo& depo);
// Bu cihazın adı (notun işareti, oturum kaydı, "Önceki sürüm"): hesabın cihaz adı (HesapDeposu::CIHAZ_ADI), yoksa macOS'ta
// bilgisayar adı, yoksa makine adı; adiSadele'den geçer (8c düzeltme turu 1, M3).
QString cihazAdi(const Depo& depo);
QString adiSadele(const QString& ad);   // kenar boşluğu ve sondaki ".local" / ".lan" atılır
// Bilinenlere ekler; değişmediyse yazmaz (false).
bool cihazlariYaz(Depo& depo, const QMap<QString, QString>& adlar);
// Notun `hlc`li kaydını Anytype yazdı (zaman: Anytype'taki değişme). anytypeYazdi: kaydın HLC'si hâlâ o ise zaman.
void yazanYaz(Depo& depo, const QString& not_, const QString& hlc, qint64 zaman);
std::optional<qint64> anytypeYazdi(const Depo& depo, const QString& not_);
DefterVerisi oku(const Depo& depo, const QString& kitap);

}  // namespace defter_kaydi

}  // namespace kelam::anytype

Q_DECLARE_METATYPE(kelam::anytype::DefterVerisi)
Q_DECLARE_METATYPE(kelam::anytype::DefterYazimi)
