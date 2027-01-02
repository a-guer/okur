#include "cekirdek/sozluk/SozlukAdAlanlari.h"

#include "cekirdek/depo/Hlc.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace kelam {

namespace {

// Bakış/not belgesinin anılan sözcük anahtarı (org.json optString("sozcuk")).
QString anilanSozcuk(const QJsonObject& doc)
{
    return sozluk_json::degerMetni(doc.value(QStringLiteral("sozcuk"))).value_or(QString());
}

} // namespace

SozlukAdAlanlari::SozlukAdAlanlari(Depo& depo, QString kurulum) : depo_(depo), kurulum_(std::move(kurulum)) {}

std::optional<Kayit> SozlukAdAlanlari::canli(const QString& ns, const QString& key) const
{
    std::optional<Kayit> k = depo_.kayit(ns, key);
    if (!k || k->silindi || !k->doc)
        return std::nullopt;
    return k;
}

SozlukSonucu SozlukAdAlanlari::uygula(const UzakKayit& k, bool yerelBekliyor)
{
    if (k.ns == sozluk_ns::SOZCUK)
        return sozcuk(k, yerelBekliyor);
    if (k.ns == sozluk_ns::BAKIS)
        return bakis(k);
    if (k.ns == sozluk_ns::NOT)
        return sozcukNotu(k, yerelBekliyor);
    if (k.ns == sozluk_ns::ACILIS)
        return acilis(k);
    if (k.ns == sozluk_ns::GIZLI || k.ns == sozluk_ns::RENK || k.ns == sozluk_ns::TEKRAR)
        return gizli(k, yerelBekliyor);
    if (k.ns == sozluk_ns::SOLMA)
        return solma(k, yerelBekliyor);
    return SozlukSonucu::Yoksay;
}

SozlukSonucu SozlukAdAlanlari::sozcuk(const UzakKayit& k, bool yerelBekliyor)
{
    const auto cift = sozcukCifti(k.key);
    if (!cift)
        return SozlukSonucu::Yoksay;
    const std::optional<Kayit> yerel = canli(sozluk_ns::SOZCUK, k.key);
    if (k.silindi) {
        // Yerelde gönderilmemiş değişiklik (yeni bakış) silmeden yenidir: sözcük kalır, yerel gönderilir.
        if (yerelBekliyor && yerel)
            return SozlukSonucu::Yoksay;
        if (yerel) {
            // Bakışlar ve notlar kademeyle gider: uzak ebeveyn silmesi bekleyen çocuk düzenlemesini de yener
            // (Android'de yabancı anahtar kademesi). Ebeveyn canlı değilken bekleyen (ham) çocuklara dokunulmaz.
            // Anan çocuklar SQL'de bulunur (json_extract): belgeler ayrıştırılmaz.
            for (const QString& ns : {sozluk_ns::BAKIS, sozluk_ns::NOT})
                for (const QString& cocuk : depo_.alanDegeriyleAnahtarlar(ns, QStringLiteral("sozcuk"), k.key))
                    depo_.kademeliSil(ns, cocuk);
            depo_.kademeliSil(sozluk_ns::SOZCUK, k.key);
        }
        return SozlukSonucu::Uygulandi;
    }
    if (!k.doc)
        return SozlukSonucu::Yoksay;
    const Sozcuk uzak = Sozcuk::belgeden(cift->first, cift->second, *k.doc, Hlc::ms(k.hlc));
    if (!yerel) {
        depo_.birlesikYaz(sozluk_ns::SOZCUK, k.key, uzak.belge(*k.doc), k.hlc, k.seq);
        return SozlukSonucu::Uygulandi;
    }
    const Sozcuk yerelSozcuk = Sozcuk::belgeden(cift->first, cift->second, *yerel->doc, Hlc::ms(yerel->hlc));
    Sozcuk birlesik = yerelBekliyor ? yerelSozcuk : uzak;
    birlesik.ilkBakis = std::min(yerelSozcuk.ilkBakis, uzak.ilkBakis);
    birlesik.sonBakis = std::max(yerelSozcuk.sonBakis, uzak.sonBakis);
    if (yerelSozcuk.tdvTur == TUR_DOGRUDAN || uzak.tdvTur == TUR_DOGRUDAN)
        birlesik.tdvTur = TUR_DOGRUDAN;
    if (birlesik == uzak) {
        depo_.birlesikYaz(sozluk_ns::SOZCUK, k.key, uzak.belge(*k.doc), k.hlc, k.seq);
        return SozlukSonucu::Uygulandi;
    }
    depo_.birlesikYaz(sozluk_ns::SOZCUK, k.key, birlesik.belge(*k.doc), k.hlc, k.seq);
    return SozlukSonucu::GeriGonder;
}

// Bakış değişmez: aynı anahtar ikinci kez gelirse yok sayılır. Silme (sözcük silinince kademeyle) uygulanır.
SozlukSonucu SozlukAdAlanlari::bakis(const UzakKayit& k)
{
    if (k.silindi) {
        depo_.kademeliSil(sozluk_ns::BAKIS, k.key);
        return SozlukSonucu::Uygulandi;
    }
    if (canli(sozluk_ns::BAKIS, k.key))
        return SozlukSonucu::Yoksay;
    if (!k.doc)
        return SozlukSonucu::Yoksay;
    const std::optional<Bakis> uzak = Bakis::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
    if (!uzak)   // sozcuk ayrıştırılamıyor
        return SozlukSonucu::Yoksay;
    const QString& sozcukAnahtar = uzak->sozcuk;
    depo_.birlesikYaz(sozluk_ns::BAKIS, k.key, uzak->belge(*k.doc), k.hlc, k.seq);
    return canli(sozluk_ns::SOZCUK, sozcukAnahtar) ? SozlukSonucu::Uygulandi : SozlukSonucu::Beklet;
}

SozlukSonucu SozlukAdAlanlari::sozcukNotu(const UzakKayit& k, bool yerelBekliyor)
{
    if (yerelBekliyor)
        return SozlukSonucu::Yoksay;
    if (k.silindi) {
        depo_.kademeliSil(sozluk_ns::NOT, k.key);
        return SozlukSonucu::Uygulandi;
    }
    if (!k.doc)
        return SozlukSonucu::Yoksay;
    const QString sozcukAnahtar = anilanSozcuk(*k.doc);
    if (!sozcukCifti(sozcukAnahtar))
        return SozlukSonucu::Yoksay;
    QJsonObject doc = *k.doc;
    // Android: olusturma = doc.optLong("olusturma", onceki?.olusturma ?: damga).
    const QJsonValue olusturma = doc.value(QStringLiteral("olusturma"));
    if (olusturma.isUndefined() || olusturma.isNull()) {
        if (const std::optional<Kayit> onceki = canli(sozluk_ns::NOT, k.key))
            if (const auto n = SozcukNotu::belgeden(onceki->key, *onceki->doc, Hlc::ms(onceki->hlc)))
                doc.insert(QStringLiteral("olusturma"), n->olusturma);
    }
    const std::optional<SozcukNotu> uzak = SozcukNotu::belgeden(k.key, doc, Hlc::ms(k.hlc));
    if (!uzak)
        return SozlukSonucu::Yoksay;
    depo_.birlesikYaz(sozluk_ns::NOT, k.key, uzak->belge(doc), k.hlc, k.seq);
    return canli(sozluk_ns::SOZCUK, sozcukAnahtar) ? SozlukSonucu::Uygulandi : SozlukSonucu::Beklet;
}

// G-sayaç: her cihaz yalnız kendi anahtarını yazar, payların her biri yalnız büyür. Bu cihazın anahtarı uzaktan
// gelirse (yeniden kurulum, imleç sıfırlama) yerel pay max(yerel, uzak) olur.
SozlukSonucu SozlukAdAlanlari::acilis(const UzakKayit& k)
{
    const auto a = acilisAnahtari(k.key);
    if (!a || k.silindi || !k.doc)
        return SozlukSonucu::Yoksay;
    const Acilis uzak = Acilis::belgeden(*k.doc, Hlc::ms(k.hlc));
    const std::optional<Kayit> yerel = canli(sozluk_ns::ACILIS, k.key);
    const Acilis onceki = yerel ? Acilis::belgeden(*yerel->doc, Hlc::ms(yerel->hlc)) : Acilis{};
    const Acilis birlesik{std::max(onceki.sayi, uzak.sayi), std::max(onceki.son, uzak.son)};
    if (birlesik == uzak) {
        depo_.birlesikYaz(sozluk_ns::ACILIS, k.key, uzak.belge(*k.doc), k.hlc, k.seq);
        return SozlukSonucu::Uygulandi;
    }
    depo_.birlesikYaz(sozluk_ns::ACILIS, k.key, birlesik.belge(*k.doc), k.hlc, k.seq);
    return a->cihaz == kurulum_ ? SozlukSonucu::GeriGonder : SozlukSonucu::Uygulandi;
}

SozlukSonucu SozlukAdAlanlari::gizli(const UzakKayit& k, bool yerelBekliyor)
{
    if (yerelBekliyor)
        return SozlukSonucu::Yoksay;
    if (k.silindi) {
        depo_.kademeliSil(k.ns, k.key);
        return SozlukSonucu::Uygulandi;
    }
    if (!k.doc)
        return SozlukSonucu::Yoksay;
    QJsonObject doc = *k.doc;
    // Android: tarih = doc.optLong("tarih", Hlc.ms(k.hlc)). Kelime kartının belgesinde tarih yok.
    if (k.ns != sozluk_ns::TEKRAR)
        doc.insert(QStringLiteral("tarih"), json::optLong(doc, QStringLiteral("tarih"), Hlc::ms(k.hlc)));
    depo_.birlesikYaz(k.ns, k.key, doc, k.hlc, k.seq);
    return SozlukSonucu::Uygulandi;
}

// Okunan günler yalnız çoğalır: iki cihazın günleri birleşir. Silme son yazan kazanır.
SozlukSonucu SozlukAdAlanlari::solma(const UzakKayit& k, bool yerelBekliyor)
{
    if (k.silindi) {
        if (yerelBekliyor)
            return SozlukSonucu::Yoksay;
        depo_.kademeliSil(sozluk_ns::SOLMA, k.key);
        return SozlukSonucu::Uygulandi;
    }
    const auto uzak = k.doc ? kelime_solma::gunleri(*k.doc) : std::nullopt;
    if (!uzak)
        return SozlukSonucu::Yoksay;
    const std::optional<Kayit> yerel = canli(sozluk_ns::SOLMA, k.key);
    if (!yerel && yerelBekliyor)   // gönderilmemiş yerel silme
        return SozlukSonucu::Yoksay;
    const QList<qint64> birlesik =
        yerel ? kelime_solma::birlestir(kelime_solma::gunleri(*yerel->doc).value_or(QList<qint64>()), *uzak) : *uzak;
    depo_.birlesikYaz(sozluk_ns::SOLMA, k.key, kelime_solma::belge(birlesik, *k.doc), k.hlc, k.seq);
    return birlesik == *uzak ? SozlukSonucu::Uygulandi : SozlukSonucu::GeriGonder;
}

bool SozlukAdAlanlari::ebeveyniCanli(const Kayit& cocuk) const
{
    if (cocuk.ns != sozluk_ns::BAKIS && cocuk.ns != sozluk_ns::NOT)
        return true;
    if (cocuk.silindi || !cocuk.doc)
        return false;
    const QString anahtar = anilanSozcuk(*cocuk.doc);
    return sozcukCifti(anahtar) && canli(sozluk_ns::SOZCUK, anahtar);
}

bool SozlukAdAlanlari::dokulur(const Kayit& k) const
{
    if (k.silindi || !k.doc)
        return false;
    if (k.ns == sozluk_ns::ACILIS) {
        // Öbür cihazın payının sahibi o cihazdır: bu cihazın dökümüne girmez.
        const auto a = acilisAnahtari(k.key);
        return a && a->cihaz == kurulum_;
    }
    return ebeveyniCanli(k);
}

int SozlukAdAlanlari::acilisToplami(const QString& site, const QString& maddeId) const
{
    qint64 toplam = 0;
    for (const Kayit& k : depo_.kayitlar(sozluk_ns::ACILIS)) {
        if (k.silindi || !k.doc)
            continue;
        const auto a = acilisAnahtari(k.key);
        if (a && a->site == site && a->maddeId == maddeId)
            toplam += Acilis::belgeden(*k.doc, Hlc::ms(k.hlc)).sayi;
    }
    return int(std::clamp<qint64>(toplam, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}

} // namespace kelam
