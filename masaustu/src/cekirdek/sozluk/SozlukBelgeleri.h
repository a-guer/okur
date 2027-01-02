#pragma once

// Sözlük ad alanlarının eşitleme belgeleri (Android esitleme/belge/SozlukAdAlanlari.kt'nin belge yanı ve
// sozluk/veri/SozlukDao.sozcukUpsert'in alan kuralları). Belgeler telefondakilerle birebir: alanlar camelCase,
// null alanlar yazılır (belge anahtarları sözleşmedeki alanların tamamıdır), okurken eksik ya da null alan
// varsayılanla dolar (org.json opt* kuralları: konum/JsonAlani.h, metin alanları sozluk_json::degerMetni).
//
//   sozcuk        anahtar tdvId|kubbealtiId   {gorunen, katliAnahtar, tdvBaslik, tdvTanim, tdvTur, favori,
//                                              favoriTarih, ilkBakis, sonBakis}
//   sozcuk_bakis  anahtar UUID                {sozcuk, kitapId, bolum, konum, locatorJson, cevreMetin, tarih,
//                                              katliYazilis}
//   sozcuk_notu   anahtar UUID                {sozcuk, metin, olusturma, guncelleme}
//   madde_acilis  anahtar site:maddeId:cihaz  {sayi, son}   (G-sayaç payı; cihaz = kurulum kimliği)
//   tdv_gizli     anahtar TDV slug            {tarih}
//   kelime_rengi  anahtar katlı yazılış        {kapali, tarih, kok}   (kelimenin rengi; tasarım 2026-12-24 R5, R10. Yalnız düğmeler yazar, silinmez:
//                 renklendirmek kapali: false yazar)
//   kelime_tekrar anahtar tdvId|kubbealtiId   {basamak, vade, ilk, son, sayi, kapali}   (kelime kartı; tasarım 2026-12-26, kural ve
//                 belge KelimeTekrar.h. Yalnız kartın düğmeleri yazar, silinmez; sözcük silinse de durur)
//   kelime_solma  anahtar katlı yazılış        {gunler}   (okudukça solan renk; tasarım 2026-12-26 Okur Sunum §5, kural ve belge
//                 KelimeSolmasi.h. Yazılışın okunduğu UTC günleri; cihazlar arasında küme birleşimi, budanmaz)
//
// Bakış ve not belgelerinde sözcük yerel kimlikle değil sozcukAnahtari ile anılır. Varsayılanlar: sonBakis yoksa
// kaydın HLC ms'i, ilkBakis yoksa sonBakis; bakış tarih, not olusturma/guncelleme, açılış son yoksa HLC ms'i;
// sayi yoksa 0.

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QJsonObject>
#include <QString>

#include <optional>
#include <utility>

namespace kelam {

namespace sozluk_ns {
inline const QString SOZCUK = QStringLiteral("sozcuk");
inline const QString BAKIS = QStringLiteral("sozcuk_bakis");
inline const QString NOT = QStringLiteral("sozcuk_notu");
inline const QString ACILIS = QStringLiteral("madde_acilis");
inline const QString GIZLI = QStringLiteral("tdv_gizli");
inline const QString RENK = QStringLiteral("kelime_rengi");
inline const QString TEKRAR = QStringLiteral("kelime_tekrar");
inline const QString SOLMA = QStringLiteral("kelime_solma");
} // namespace sozluk_ns

// Sekiz sözlük ad alanından biri mi.
bool sozlukAdAlani(const QString& ns);
// Bir çekme sayfasında uygulama önceliği (küçük önce): açılış/gizli/renk/tekrar/solma 0, sözcük 1, bakış/not 2; başka her ns 0.
int sozlukOnceligi(const QString& ns);

inline const QString TUR_DOGRUDAN = QStringLiteral("dogrudan");
inline const QString TUR_ILGILI = QStringLiteral("ilgili");

// `sozcuk` anahtarı: madde çifti düz `|` ile ("" = o sözlükte madde yok).
QString sozcukAnahtari(const QString& tdvId, const QString& kubbealtiId);
// İlk `|`'den bölünür; `|` yoksa ya da iki yan da boşsa nullopt.
std::optional<std::pair<QString, QString>> sozcukCifti(const QString& key);

// `madde_acilis` anahtarı: site ilk `:` öncesi, cihaz son `:` sonrası, madde kimliği aradaki (`:` içerebilir);
// üçü de boş olmamalı.
struct AcilisAnahtari {
    QString site, maddeId, cihaz;
};
std::optional<AcilisAnahtari> acilisAnahtari(const QString& key);
QString acilisAnahtariKur(const QString& site, const QString& maddeId, const QString& cihaz);

struct Sozcuk {
    QString gorunen, katliAnahtar, tdvId, kubbealtiId, tdvBaslik, tdvTanim, tdvTur;
    bool favori = false;
    std::optional<qint64> favoriTarih;
    qint64 ilkBakis = 0, sonBakis = 0;

    // taban'daki bilinmeyen alanlar korunur; 9 alanın hepsi yazılır (favoriTarih yoksa null).
    QJsonObject belge(const QJsonObject& taban = {}) const;
    static Sozcuk belgeden(const QString& tdvId, const QString& kubbealtiId, const QJsonObject& doc, qint64 damgaMs);
    QString anahtar() const;
    bool operator==(const Sozcuk&) const = default;
};

struct Bakis {
    QString anahtar, sozcuk, kitapId;
    int bolum = 0, konum = 0;
    std::optional<QString> locatorJson;
    QString cevreMetin;
    qint64 tarih = 0;
    QString katliYazilis;

    // taban'daki bilinmeyen alanlar korunur; 8 alanın hepsi yazılır (locatorJson yoksa null).
    QJsonObject belge(const QJsonObject& taban = {}) const;
    // sozcuk alanı geçerli bir sözcük anahtarı değilse nullopt.
    static std::optional<Bakis> belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs);
    bool operator==(const Bakis&) const = default;
};

struct SozcukNotu {
    QString anahtar, sozcuk, metin;
    qint64 olusturma = 0, guncelleme = 0;

    // taban'daki bilinmeyen alanlar korunur.
    QJsonObject belge(const QJsonObject& taban = {}) const;
    // sozcuk alanı geçerli bir sözcük anahtarı değilse nullopt.
    static std::optional<SozcukNotu> belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs);
    bool operator==(const SozcukNotu&) const = default;
};

struct Acilis {
    int sayi = 0;
    qint64 son = 0;

    // taban'daki bilinmeyen alanlar korunur.
    QJsonObject belge(const QJsonObject& taban = {}) const;
    static Acilis belgeden(const QJsonObject& doc, qint64 damgaMs);
    bool operator==(const Acilis&) const = default;
};

// `tdv_gizli` belgesi.
QJsonObject gizliBelgesi(qint64 tarih);

// `kelime_rengi` belgesi: bir yazılışın kaldırılan (kapali) ya da geri getirilen rengi. Birlikte kaldırılanların tarih'i ve kok'u
// (düğmeye basılan katlı yazılış) aynıdır.
struct RenkKaydi {
    bool kapali = false;
    qint64 tarih = 0;
    QString kok;

    // taban'daki bilinmeyen alanlar korunur.
    QJsonObject belge(const QJsonObject& taban = {}) const;
    // kapali yoksa nullopt; kok yoksa anahtarın kendisi.
    static std::optional<RenkKaydi> belgeden(const QString& anahtar, const QJsonObject& doc, qint64 damgaMs);
    bool operator==(const RenkKaydi&) const = default;
};

// Yerel bakışın sözcük güncellemesi (SozlukDao.sozcukUpsert + doldurma kuralı); okuma modelinin iyimser yolu da
// bunu kullanır. eski varsa: sonBakis = simdi; tdvBaslik/tdvTanim yalnız yeni dolu ise; tdvTur = (yeni ==
// "dogrudan" || eski == "") ? yeni : eski; gorunen/katliAnahtar/favori/favoriTarih/ilkBakis kalır. Yoksa:
// gorunen = Kubbealtı başlığı ?: TDV başlığı ?: sonuc.kelime (boşluktan ibaret olmayan ilk), katliAnahtar =
// katliAnahtar(gorunen), ilkBakis = sonBakis = simdi. Sonuçta iki sözlük de yoksa nullopt.
std::optional<Sozcuk> sozcukGuncelle(const std::optional<Sozcuk>& eski, const BakSonucu& sonuc, qint64 simdi);

} // namespace kelam
