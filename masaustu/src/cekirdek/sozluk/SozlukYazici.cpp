#include "cekirdek/sozluk/SozlukYazici.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace kelam {

namespace {

const QString SITE_TDV = QStringLiteral("tdv");

std::optional<Kayit> canli(const Depo& depo, const QString& ns, const QString& key)
{
    std::optional<Kayit> k = depo.kayit(ns, key);
    if (!k || k->silindi || !k->doc)
        return std::nullopt;
    return k;
}

} // namespace

SozlukYazici::SozlukYazici(Depo& depo, Hlc& hlc, std::function<qint64()> saat)
    : depo_(depo), hlc_(hlc), saat_(std::move(saat))
{
}

void SozlukYazici::islem(const char* ad, const std::function<void()>& is)
{
    // Depo::islem istisnayı yutar: asıl neden (sorgu adı + SQLite hata metni; belge içeriği değil) iletiye taşınır.
    std::string neden;
    const bool tamam = depo_.islem([&] {
        try {
            is();
        } catch (const std::exception& h) {
            neden = h.what();
            throw;
        }
    });
    if (!tamam)
        throw DepoHatasi(std::string("SozlukYazici::") + ad + ": işlem geri alındı"
                         + (neden.empty() ? std::string() : ": " + neden));
}

std::optional<QString> SozlukYazici::bakisKaydet(const BakSonucu& sonuc, const QString& basilan,
                                                 const std::optional<BakisYeri>& yer, const QString& bakisAnahtari)
{
    if (!sonuc.tdv && !sonuc.kubbealti)
        return std::nullopt;
    if (yer && bakisAnahtari.isEmpty())   // anahtarsız bakış eşitlenemez: hiçbir şey yazılmaz
        return std::nullopt;
    const QString anahtar = sozcukAnahtari(sonuc.tdv ? sonuc.tdv->id : QString(),
                                           sonuc.kubbealti ? sonuc.kubbealti->id : QString());
    const auto cift = sozcukCifti(anahtar);
    if (!cift)   // iki kimlik de boş: eşitlenemeyecek sözcük yazılmaz
        return std::nullopt;
    std::optional<QString> yazilan;
    islem("bakisKaydet", [&] {
        const qint64 simdi = saat_();
        const std::optional<Kayit> eskiKayit = canli(depo_, sozluk_ns::SOZCUK, anahtar);
        std::optional<Sozcuk> eski;
        if (eskiKayit)
            eski = Sozcuk::belgeden(cift->first, cift->second, *eskiKayit->doc, Hlc::ms(eskiKayit->hlc));
        const std::optional<Sozcuk> s = sozcukGuncelle(eski, sonuc, simdi);
        if (!s)
            return;
        depo_.yerelYaz(sozluk_ns::SOZCUK, anahtar, s->belge(eskiKayit ? *eskiKayit->doc : QJsonObject()),
                       hlc_.damga());
        if (yer) {
            Bakis b;
            b.anahtar = bakisAnahtari;
            b.sozcuk = anahtar;
            b.kitapId = yer->kitapId;
            b.bolum = yer->bolum;
            b.konum = yer->konum;
            b.locatorJson = yer->locatorJson;
            b.cevreMetin = yer->cevreMetin;
            b.tarih = simdi;
            b.katliYazilis = katliAnahtar(basilan);
            depo_.yerelYaz(sozluk_ns::BAKIS, bakisAnahtari, b.belge(), hlc_.damga());
        }
        yazilan = anahtar;
    });
    return yazilan;
}

void SozlukYazici::maddeAcildi(const QString& site, const QString& maddeId)
{
    const QString anahtar = acilisAnahtariKur(site, maddeId, hlc_.cihaz());
    islem("maddeAcildi", [&] {
        const qint64 simdi = saat_();
        const std::optional<Kayit> eski = canli(depo_, sozluk_ns::ACILIS, anahtar);
        Acilis a = eski ? Acilis::belgeden(*eski->doc, Hlc::ms(eski->hlc)) : Acilis{};
        a.sayi = a.sayi < std::numeric_limits<int>::max() ? a.sayi + 1 : a.sayi;
        a.son = simdi;
        depo_.yerelYaz(sozluk_ns::ACILIS, anahtar, a.belge(eski ? *eski->doc : QJsonObject()), hlc_.damga());
        // TDV maddesi açılınca listeye döner (gizliliği kaldırmak = silme).
        if (site == SITE_TDV)
            depo_.yerelSil(sozluk_ns::GIZLI, maddeId, hlc_.damga());
    });
}

bool SozlukYazici::notKaydet(const QString& notAnahtari, const QString& sozcuk, const QString& metin,
                             std::optional<qint64> zaman)
{
    const QString kirpik = metin.trimmed();
    // Ayrıştırılamayan sözcük anahtarı: telefon da yok sayar. Anahtarsız not eşitlenemez.
    if (kirpik.isEmpty() || notAnahtari.isEmpty() || !sozcukCifti(sozcuk))
        return false;
    bool yazilir = true;
    islem("notKaydet", [&] {
        // Ebeveyni canlı olmayan not (yetim) yazılmaz ve gönderilmez: sözcük hiç yok ya da başka cihazdan silindi.
        if (!canli(depo_, sozluk_ns::SOZCUK, sozcuk)) {
            yazilir = false;
            return;
        }
        const qint64 simdi = zaman.value_or(saat_());
        const std::optional<Kayit> eskiKayit = canli(depo_, sozluk_ns::NOT, notAnahtari);
        std::optional<SozcukNotu> eski;
        if (eskiKayit)
            eski = SozcukNotu::belgeden(notAnahtari, *eskiKayit->doc, Hlc::ms(eskiKayit->hlc));
        if (eski && eski->metin == kirpik && eski->sozcuk == sozcuk)
            return;
        const SozcukNotu n{notAnahtari, sozcuk, kirpik, eski ? eski->olusturma : simdi, simdi};
        depo_.yerelYaz(sozluk_ns::NOT, notAnahtari, n.belge(eskiKayit ? *eskiKayit->doc : QJsonObject()),
                       damga(notAnahtari));
    });
    return yazilir;
}

void SozlukYazici::notSil(const QString& notAnahtari)
{
    islem("notSil", [&] { depo_.yerelSil(sozluk_ns::NOT, notAnahtari, damga(notAnahtari)); });
}

// A2-32 N2: kaydı başka bir Hlc (Anytype iş parçacığı) daha ileri bir damgayla yazmış olabilir; onu henüz görmemiş bu yazıcının
// damgası yine de ondan büyük olsun (Okur düzenlemesi eski sayılıp ezilmesin). Mezar da gözlenir.
QString SozlukYazici::damga(const QString& notAnahtari)
{
    if (const std::optional<Kayit> k = depo_.kayit(sozluk_ns::NOT, notAnahtari))
        hlc_.gozlem(k->hlc);
    return hlc_.damga();
}

std::optional<QString> SozlukYazici::notMetniYaz(const QString& notAnahtari, const QString& beklenenHlc,
                                                 const QString& metin)
{
    const QString kirpik = metin.trimmed();
    if (kirpik.isEmpty() || notAnahtari.isEmpty())
        return std::nullopt;
    std::optional<QString> yeni;
    islem("notMetniYaz", [&] {
        const std::optional<Kayit> k = canli(depo_, sozluk_ns::NOT, notAnahtari);
        if (!k || k->hlc != beklenenHlc)
            return;
        const QString sozcuk = k->doc->value(QStringLiteral("sozcuk")).toString();
        if (!canli(depo_, sozluk_ns::SOZCUK, sozcuk))   // yetim not yazılmaz (notKaydet'teki gibi)
            return;
        const std::optional<SozcukNotu> eski = SozcukNotu::belgeden(notAnahtari, *k->doc, Hlc::ms(k->hlc));
        if (eski && eski->metin == kirpik) {
            yeni = k->hlc;   // metin zaten bu: yazım yok
            return;
        }
        hlc_.gozlem(k->hlc);
        const QString d = hlc_.damga();
        const SozcukNotu n{notAnahtari, sozcuk, kirpik, eski ? eski->olusturma : saat_(), saat_()};
        depo_.yerelYaz(sozluk_ns::NOT, notAnahtari, n.belge(*k->doc), d);
        yeni = d;
    });
    return yeni;
}

bool SozlukYazici::notSilKosullu(const QString& notAnahtari, const QString& beklenenHlc)
{
    bool silindi = false;
    islem("notSilKosullu", [&] {
        const std::optional<Kayit> k = depo_.kayit(sozluk_ns::NOT, notAnahtari);
        if (!k || k->silindi || k->hlc != beklenenHlc)
            return;
        hlc_.gozlem(k->hlc);
        depo_.yerelSil(sozluk_ns::NOT, notAnahtari, hlc_.damga());
        silindi = true;
    });
    return silindi;
}

void SozlukYazici::listedenCikar(const QString& tdvId)
{
    islem("listedenCikar", [&] {
        const qint64 simdi = saat_();
        QJsonObject doc;
        if (const std::optional<Kayit> eski = canli(depo_, sozluk_ns::GIZLI, tdvId))
            doc = *eski->doc;
        doc.insert(QStringLiteral("tarih"), simdi);   // gizliBelgesi(simdi), bilinmeyen alanlar korunarak
        depo_.yerelYaz(sozluk_ns::GIZLI, tdvId, doc, hlc_.damga());
    });
}

void SozlukYazici::rengiKaldir(const QString& kelime)
{
    islem("rengiKaldir", [&] { renkYaz(SozlukOzeti::kur(depo_).kaldirilacaklar(katliAnahtar(kelime), saat_())); });
}

void SozlukYazici::rengiGeriGetir(const QString& kelime)
{
    islem("rengiGeriGetir", [&] { renkYaz(SozlukOzeti::kur(depo_).renklendirilecekler(katliAnahtar(kelime), saat_())); });
}

void SozlukYazici::tekrarBas(const QString& sozcuk, kelime_tekrar::Dugme dugme, qint64 zaman)
{
    islem("tekrarBas", [&] {
        if (!canli(depo_, sozluk_ns::SOZCUK, sozcuk))
            return;
        const std::optional<Kayit> eski = canli(depo_, sozluk_ns::TEKRAR, sozcuk);
        const QJsonObject taban = eski ? *eski->doc : QJsonObject();
        const TekrarKaydi yeni = kelime_tekrar::basildi(eski ? std::optional(TekrarKaydi::belgeden(taban)) : std::nullopt, dugme,
                                                       zaman, kelime_tekrar::yerelDilim());
        depo_.yerelYaz(sozluk_ns::TEKRAR, sozcuk, yeni.belge(taban), hlc_.damga());
    });
}

void SozlukYazici::tekrarGeriAl(const QString& sozcuk, const TekrarKaydi& beklenen, const TekrarKaydi& onceki)
{
    islem("tekrarGeriAl", [&] {
        const std::optional<Kayit> k = canli(depo_, sozluk_ns::TEKRAR, sozcuk);
        if (k && TekrarKaydi::belgeden(*k->doc) == beklenen)
            depo_.yerelYaz(sozluk_ns::TEKRAR, sozcuk, onceki.belge(*k->doc), hlc_.damga());
    });
}

void SozlukYazici::sayfaOkundu(const QStringList& yazilislar, qint64 gun)
{
    islem("sayfaOkundu", [&] {
        for (const QString& y : SozlukOzeti::kur(depo_).solmaYazilacaklar(yazilislar, gun)) {
            const std::optional<Kayit> eski = canli(depo_, sozluk_ns::SOLMA, y);
            const QJsonObject taban = eski ? *eski->doc : QJsonObject();
            const QList<qint64> gunler = kelime_solma::gunleri(taban).value_or(QList<qint64>());
            depo_.yerelYaz(sozluk_ns::SOLMA, y, kelime_solma::belge(kelime_solma::birlestir(gunler, {gun}), taban), hlc_.damga());
        }
    });
}

void SozlukYazici::renkYaz(const QHash<QString, RenkKaydi>& kayitlar)
{
    for (auto it = kayitlar.cbegin(); it != kayitlar.cend(); ++it) {
        const std::optional<Kayit> eski = canli(depo_, sozluk_ns::RENK, it.key());
        depo_.yerelYaz(sozluk_ns::RENK, it.key(), it->belge(eski ? *eski->doc : QJsonObject()), hlc_.damga());
    }
}

} // namespace kelam
