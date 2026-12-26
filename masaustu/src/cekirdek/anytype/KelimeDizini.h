#pragma once

// Kelime dizini (Okur × Anytype Aşama 2, Görev 3; tasarım §6.3): sözlük okuma modelinden (SozlukOzeti) Kelime
// sayfalarının girdileri. Bir Kelime sayfası bir katlanmış anahtara (sözcüğün katliAnahtar'ı) karşılık gelir; aynı
// anahtarlı bütün `sozcuk` kayıtları (ayrı TDV/Kubbealtı maddeleri) tek girdide toplanır. Motorsuzdur, G/Ç yapmaz;
// Android eşi (anytype/cekirdek/KelimeDizini.kt) aynı özetten aynı girdileri kurar (ortak fikstür kelime_dizini.json).
//
// Kurallar (Karar K9, K25):
//   anahtar       sozcuk.katliAnahtar; boşsa sözcük (bakış ve notlarıyla) atlanır.
//   sozcukler     ilkBakis artan, eşitlikte sözcük anahtarı (tdvId|kubbealtiId) artan (UTF-16 birim sırası).
//   gorunen       sozcukler'in ilkinin (ilkBakis'i en küçük) gorunen'i.
//   bakislar      bütün sözcüklerin bakışları, tarih azalan; eşitlikte bakış anahtarı azalan (SozlukOzeti sırası).
//   notlar        bütün sözcüklerin notları, olusturma artan; eşitlikte not anahtarı artan; hlc = notHlc(anahtar).
//   yazilislar    {anahtar} ∪ bakışların boş olmayan katliYazilis'leri.
//   tdvListesinde sözcüklerden birinin tdvId'si SozlukOzeti::tdvListesi()'nin TdvSatiri::tdvId kümesinde (Ruling A2-11:
//                 madde kimliğiyle; aynı madde katlı anahtarı farklı iki sözcükteyse ikisi de listededir).
//   favori        sözcüklerden biri favori. ilkBakis en küçük, sonBakis en büyük; bakisSayisi = bakışların sayısı.
//
// Sorgular: anahtarlar() ilkBakis artan (eşitlikte anahtar artan). sayfaAnahtari(yazılış): yazılış bir girdinin kendi
// anahtarıysa o girdi (Ruling A2-13: "hakiki" metni "hakiki" sayfasına bağlanır, "hakiki"ye basılıp "hakikat" maddesine
// gidilmiş olsa da); değilse yazılışı taşıyan girdiler içinde sonBakis'i en büyük olan, eşitlikte anahtarı küçük olan;
// yoksa boş. kitaptakiler(kitap): o kitaptaki
// bakışların kendi sözcüğünün katliAnahtar'ı (girdinin anahtarı; sayfaAnahtari değil), kitaptaki ilk bakışın tarihi
// artan (eşitlikte anahtar artan), tekil.
//
// ozet(anahtar, herkulParmakIzi): Kelime sayfasının girdilerinin 16 hex özeti (Görev 8 görüntüsü,
// `anytype.esitlenen-kelime.`; Ruling A2-12: plan biçim sürümü + Herkul parmak izi + girdi + bakışlar). Tembel: her
// çağrıda o girdi için hesaplanır (dizin kurulurken özet hesaplanmaz). UTF-8 SHA-256'nın ilk 16 hex'i; özetlenen metin
// satırlardan oluşur: her satır `\n` ile biter, alanlar U+001F ile ayrılır, sayılar ondalık, bool 0/1, yoksa boş; metin
// alanlarında `\` → `\\`, satır sonu → `\n`, U+001F → `\u001f` (ayraç çakışmasın):
//   v␟KELIME_PLAN_SURUMU␟<herkulParmakIzi (UTF-8)>
//   s␟<sözcük anahtarı>␟gorunen␟katliAnahtar␟tdvId␟kubbealtiId␟tdvBaslik␟tdvTanim␟tdvTur␟favori␟favoriTarih␟ilkBakis␟sonBakis
//                                         (sözcük anahtarı artan)
//   b␟<bakış anahtarı>␟tarih              (bakış anahtarı artan)
//   n␟<not anahtarı>␟hlc                  (not anahtarı artan)
//   t␟tdvListesinde
// Özete girmeyenler (tetiklemesi başka yerde): Kubbealtı önbelleği (`anytype.kubbealti.<id>` dolunca Görev 8, A2-11);
// yer satırlarının kitap adı/bölüm başlığı/basılı sayfası (külliyattakiler Herkul parmak iziyle değişir; Kitaplarım adı
// değişirse yenilenmez); yerEtiketi'nin saat dilimi (planın girdisidir: aynı dilimde belirlenimci); bakış belgesinin
// anahtar ve tarih dışındaki alanları (Okur bakışı yerinde değiştirmez).

#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace kelam {
struct SozlukOzeti;
}

namespace kelam::anytype {

// Kelime sayfası planının (KelimeSayfasiPlani) biçim sürümü: planlayıcının ürettiği metin/biçim/bölüm değişince artırılır;
// özete girdiği için bütün Kelime sayfaları bir kez yeniden yazılır (Ruling A2-12). Android'de aynı değer.
inline constexpr int KELIME_PLAN_SURUMU = 1;

struct KelimeNotu {
    kelam::SozcukNotu not_;
    QString hlc;   // `sozcuk_notu` kaydının HLC'si (Depo::kayit(...)->hlc)
    bool operator==(const KelimeNotu&) const = default;
};

struct KelimeGirdisi {
    QString anahtar, gorunen;
    QList<kelam::Sozcuk> sozcukler;
    QList<kelam::Bakis> bakislar;
    QList<KelimeNotu> notlar;
    QSet<QString> yazilislar;
    bool tdvListesinde = false, favori = false;
    qint64 ilkBakis = 0, sonBakis = 0;
    int bakisSayisi = 0;
    bool operator==(const KelimeGirdisi&) const = default;
};

class KelimeDizini {
public:
    // notHlc boşsa notların hlc'si boş kalır. O(N log N); özet hesaplanmaz.
    static KelimeDizini kur(const kelam::SozlukOzeti& sozluk,
                            const std::function<QString(const QString& notAnahtari)>& notHlc);

    // Yalnız bir anahtarın girdisi (işleyici yolu: bütün dizini kurmadan; sonucu kur(...).girdi(anahtar) ile aynı).
    static std::optional<KelimeGirdisi> tekGirdi(const kelam::SozlukOzeti& sozluk, const QString& anahtar,
                                                 const std::function<QString(const QString& notAnahtari)>& notHlc);

    std::optional<KelimeGirdisi> girdi(const QString& anahtar) const;
    QStringList anahtarlar() const;
    QString sayfaAnahtari(const QString& yazilisKatli) const;
    QStringList kitaptakiler(const QString& bookId) const;
    // herkulParmakIzi: Herkul dizininin parmak izi (HerkulAnlamDeposu'nun kulliyatParmakIzi + biçim). Bilinmeyen
    // anahtarda boş.
    QString ozet(const QString& anahtar, const QByteArray& herkulParmakIzi) const;

    // ozet()'in hesabı (girdiden; dizinsiz de çağrılabilir).
    static QString girdiOzeti(const KelimeGirdisi& girdi, const QByteArray& herkulParmakIzi);

private:
    QHash<QString, KelimeGirdisi> girdiler_;
    QStringList sira_;                          // anahtarlar() sırası
    QHash<QString, QStringList> yazilisGirdileri_;   // yazılış → onu taşıyan girdilerin anahtarları
};

} // namespace kelam::anytype
