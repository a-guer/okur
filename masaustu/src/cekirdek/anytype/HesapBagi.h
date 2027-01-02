#pragma once

// Anytype kurulumunun Okur hesabına bağı. Her Okur kullanıcısının KENDİ Anytype hesabı vardır; aynı bilgisayarda Okur hesabı
// değişince önceki hesabın Anytype'ına ne yazılır ne ondan çekilir (tasarım "kapsam dışı"). Yerelde tek bir "etkin" kurulum
// durur (`anytype.*` durum anahtarları); damga (SAHIP) onun kimin olduğunu söyler. Hesap değişince etkin kurulum olduğu gibi
// önceki sahibinin kasasına (KASA + etiket) kalkar, yeni hesabınki (varsa) kasadan iner; hiçbir şey silinmez.
//
// Taşıma hesap değişimiyle AYNI Depo işlemindedir (EsitlemeMotoru::hesabaBaglanildi): yarıda kesilirse ikisi de olmamıştır.
// Sırlar (12 kelime, API anahtarı) ve motor dizini taşınmaz, sahibine göre adlandırılır (ek()): sırlar SQLite işlemine
// giremez, taşınırken kaybolmasın. Damgadan önceki kurulumun sahibi (ESKI) eski, eksiz adları kullanmayı sürdürür. Eksiz adlar
// ancak kanıtla sahiplenilir (yerel depoda kurulumun izi ya da sır deposundaki sahip işareti): anahtar zinciri bütün veri
// dizinlerinde ortaktır, orada duran eksiz ifade başkasının olabilir.
//
// Etiket: kullanıcı kimliğinin SHA-256'sının ilk 32 onaltılık hanesi (sır adında, dizin adında, günlükte kimlik durmasın).
// Boş etiket: bu bilgisayar hiç Okur hesabına bağlanmamış (Anytype yine kurulabilir; ilk bağlanan hesap onu devralır).

#include <QString>

#include <optional>

namespace kelam {
class Depo;
}

namespace kelam::anytype::hesap_bagi {

inline const QString ETKIN = QStringLiteral("anytype.");
inline const QString SAHIP = QStringLiteral("anytypeBagi.sahip");
inline const QString ESKI = QStringLiteral("anytypeBagi.eski");
inline const QString KASA = QStringLiteral("anytypeKasa.");
// Her hesap değişiminde artar: hesap gidip dönse de (A→B→A) değişimden önce açılmış servis sürmez (A'nın yerel kayıtları arada
// silinmiştir).
inline const QString NESIL = QStringLiteral("anytypeBagi.nesil");
// Kurulum kasadan indi, hesabın kayıtları (hesap değişirken silinmişti) Okur sunucusundan henüz inmedi: bu sürerken Anytype'a
// yazılmaz (boş depodan üretilen sayfa vurguları ve listeleri silerdi).
inline const QString DONUS = QStringLiteral("anytype.donus");

QString etiket(const QString& kullanici);

// Bu bilgisayarda şimdi hangi hesap var: bağlı hesap ve yerel verinin sahibi. Okur'dan yalnız çıkılmışsa yerel verinin
// sahibi (hesap değişimi değildir); hiç hesap yoksa damganın sahibi. nullopt: ikisi çelişiyor (yarıda kalmış bağlanma),
// kimin olduğu bilinmiyor. Okunamazsa DepoHatasi.
std::optional<QString> simdiki(const Depo& depo);

// Etkin kurulum `sahip`in ve bilgisayardaki hesap da o mu; `nesil` verilirse o zamandan beri hesap hiç değişmemiş mi.
bool uygun(const Depo& depo, const QString& sahip, const std::optional<QString>& nesil = {});
QString nesil(const Depo& depo);

// Etkin `anytype.*` içinde gerçekten kurulmuş bir hesap var mı (önbellek ve kuyruk kurulum sayılmaz).
bool kurulumVar(const Depo& depo);

// Etkin kurulumu bilgisayardaki hesabınkine getirir: damga yoksa (bu sürümden önceki kurulum) o hesaba bağlar, damga
// başkasınınsa kasalarla değiştirir. eskiDizin: eksiz motor dizini duruyor (kurulumun izi). Dönen: sahip; nullopt: hesap
// belirsiz, hiçbir şey değişmedi. Yazılamazsa DepoHatasi.
std::optional<QString> uzlastir(Depo& depo, bool eskiDizin = false);

// Hesap `yeni` oluyor (önceki: `onceki`, yoksa ilk bağlanış). Hesap değişiminin işleminin içinde çağrılır.
void degistir(Depo& depo, const std::optional<QString>& onceki, const QString& yeni);

// Sahibin sır adlarına ve motor dizinine eklenen ek: boş (damgadan önceki kurulumun sahibi ya da sahipsiz) ya da ".<etiket>".
QString ek(const Depo& depo, const QString& sahip);

}  // namespace kelam::anytype::hesap_bagi
