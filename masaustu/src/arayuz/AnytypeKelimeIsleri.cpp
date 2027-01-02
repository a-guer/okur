// AnytypeServisi'nin Kelime sayfası işleri (Aşama 2 Görev 5 ve 7): `kelime_sayfasi:<anahtar>` işleyicisi (notlarıyla),
// `kelime_cek:<anahtar>` (notların Anytype'tan çekilmesi) ve `cift_birlestir:kelime:<anahtar>`. Servisin geri kalanı
// AnytypeServisi.cpp'de.

#include "arayuz/AnytypeServisi.h"

#include "arayuz/HerkulAnlamDeposu.h"
#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/KelimeTekrar.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/sozluk/SozlukYazici.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QTimeZone>

#include <algorithm>
#include <exception>
#include <utility>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {
Q_LOGGING_CATEGORY(lcAnytypeKelime, "kelam.anytype.servis")

const QString KUBBEALTI_ONEKI = u"anytype.kubbealti."_s;
const QString ANAHTAR_CIHAZ = u"cihaz.kurulum"_s;   // Hlc cihazı (AnytypeServisi.cpp'deki gibi)
const QString SALT_OKUNUR_ONEKI = anytype::KelimeYazici::saltOkunurAnahtari(QString());
const QString KELIME_TURU = u"okur_kelime"_s;   // Kelime türünün API anahtarı (kelimeSemasiniHazirla açar)
constexpr qint64 HERKUL_ERTELEME_MS = 5'000;
// Uyarıdan sonra (kalıcı eksik dizin, M1) kuyruk boşuna dönmesin: uyarı süresinin üçte biri, en çok 60 sn (varsayılan 3 dk → 60 sn).
constexpr qint64 HERKUL_UZUN_ERTELEME_MS = 60'000;
const QString HERKUL_BEKLEME_UYARISI = u"Herkul anlam dizini hazırlanamıyor (kitaplardan biri okunamadı olabilir); Kelime "
                                       u"sayfaları bekliyor. Okur'u yeniden başlatmayı dene."_s;

// Lügat'sız yazılmış sayfaların işaretleri (I4): Lügat'ın çalıştığı görülünce her biri için kelime_sayfasi eklenir, işaret
// silinir (iş yine Lügat'sız biterse yeniden işaretler). Tarayan iş kendi sayfası Lügat'tayken tarar (N2): Lügat'a eklemesi hep
// düşen işaretli kelimeler birbirini kuyruğa koymaz.
void lugatsizlariEkle(Depo& depo, const QString& haric, const std::function<void(const QString&)>& ekle)
{
    const QString& onek = anytype::KelimeYazici::LUGATSIZ_ONEKI;
    try {
        for (const auto& [a, d] : depo.durumlar(onek)) {
            const QString anahtar = a.mid(onek.size());
            if (anahtar == haric) continue;
            depo.durumSil(a);
            if (!anahtar.isEmpty()) ekle(anahtar);
        }
    } catch (const std::exception& e) {
        qCWarning(lcAnytypeKelime) << "Lügat'sız sayfa işaretleri okunamadı:" << e.what();
    }
}

// Bakışın kitap/bölüm/basılı sayfa bilgisi (bir iş boyunca önbellekli). Kitabı ya da bölümü okunamayan bakış `okunamayan`'a
// girer: o yer satırı bu cihazda yazılmaz, sayfadaki korunur (öbür cihazın doğru etiketi kimlikli yedekle ezilmesin; M3).
class YerBulucu {
public:
    explicit YerBulucu(std::shared_ptr<const Kulliyat> k) : k_(std::move(k)) {}

    QSet<QString> okunamayan;   // bakış anahtarları

    QString etiket(const Bakis& b)
    {
        QString kitapAdi = b.kitapId, baslik;
        std::optional<int> sayfa;
        bool okundu = false;
        try {
            const std::optional<KitapBilgisi>& kitap = kitapAl(b.kitapId);
            if (kitap) {
                if (!kitap->baslik.isEmpty()) kitapAdi = kitap->baslik;
                if (const Bolum* bolum = bolumAl(*kitap, b.bolum)) {
                    okundu = true;
                    baslik = bolum->baslik;
                    if (!bolum->sayfalar.isEmpty()) {
                        int ofset = b.konum;
                        if (b.locatorJson)
                            ofset = konum::coz(bolum->metin, *b.locatorJson).value_or(b.konum);
                        const int sira = std::clamp(konum::sayfaSirasi(*bolum, ofset), 0, int(bolum->sayfalar.size()) - 1);
                        sayfa = bolum->sayfalar.at(sira).no;
                    }
                }
            }
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeKelime) << "Geçtiği yer okunamadı:" << b.kitapId << b.bolum << e.what();
        }
        if (!okundu) okunamayan.insert(b.anahtar);
        return anytype::yerEtiketi(kitapAdi, baslik, sayfa, b.cevreMetin, b.tarih, kelime_tekrar::yerelDilim());
    }

private:
    const std::optional<KitapBilgisi>& kitapAl(const QString& id)
    {
        auto it = kitaplar_.find(id);
        if (it == kitaplar_.end()) it = kitaplar_.insert(id, k_ ? k_->kitap(id) : std::nullopt);
        return *it;
    }
    const Bolum* bolumAl(const KitapBilgisi& kitap, int sira)
    {
        const std::pair<QString, int> a{kitap.kimlik, sira};
        auto it = bolumler_.find(a);
        if (it == bolumler_.end()) {
            std::optional<Bolum> b;
            if (sira >= 0 && k_) b = k_->bolum(kitap, sira);
            it = bolumler_.insert(a, b);
        }
        return *it ? &**it : nullptr;
    }

    std::shared_ptr<const Kulliyat> k_;
    QHash<QString, std::optional<KitapBilgisi>> kitaplar_;
    QHash<std::pair<QString, int>, std::optional<Bolum>> bolumler_;
};

}  // namespace

anytype::KelimeYazici::Baglam AnytypeServisi::kelimeBaglami(const QString& lugat)
{
    anytype::KelimeYazici::Baglam b;
    b.durumOku = [this](const QString& a) { return depo_ ? depo_->durum(a) : std::nullopt; };
    // Boş değer anahtarı siler (yazıcı ve defter "boşalt"ı böyle söyler).
    b.durumYaz = [this](const QString& a, const QString& d) {
        if (d.isEmpty())
            alanSil(a);
        else
            durumKaydet(a, d);
    };
    // Yazım kapısı (§5.5): kaydetmeyen kipte ya da oturum belirsizken Anytype'a yazılmaz; her PATCH'ten önce sorulur.
    b.yazimIzni = [this] { return yazabilir(); };
    b.saat = [] { return QDateTime::currentMSecsSinceEpoch(); };
    b.kelimeTuru = KELIME_TURU;
    b.lugat = lugat;
    return b;
}

void AnytypeServisi::herkulBeklemesiniIsle()
{
    const qint64 simdiMs = simdi();
    if (herkulBeklemeBasi_ == 0) herkulBeklemeBasi_ = simdiMs;
    // Görev 2 N1: dizin uzun süre gelmiyorsa (kalıcı okunamayan bölüm) kullanıcı görsün; günlük yetmez.
    if (!herkulUyarildi_ && simdiMs - herkulBeklemeBasi_ >= herkulUyariMs_) {
        herkulUyarildi_ = true;
        hataBildir(HERKUL_BEKLEME_UYARISI);
    }
}

bool AnytypeServisi::kelimeSayfasiYaz(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata)
{
    if (!depo_ || alan_.isEmpty()) {
        if (hata) *hata = u"kelime sayfası: depo ya da alan hazır değil"_s;
        return false;
    }
    const QString anahtar = is.anahtar;
    // C5: Herkul anlam dizini arka planda kurulur; hazır değilse iş ertelenir (deneme sayılmaz).
    const std::shared_ptr<const HerkulAnlamlari> herkul = sinamaHerkul_ ? sinamaHerkul_() : herkul_->al();
    if (!herkul) {
        herkulBeklemesiniIsle();
        isiErtele(herkulUyarildi_ ? std::clamp(herkulUyariMs_ / 3, HERKUL_ERTELEME_MS, HERKUL_UZUN_ERTELEME_MS)
                                  : HERKUL_ERTELEME_MS);
        if (hata) *hata = u"Herkul anlam dizini hazırlanıyor"_s;
        return false;
    }
    herkulBeklemeBasi_ = 0;
    herkulUyarildi_ = false;

    std::optional<anytype::KelimeGirdisi> girdi;
    QHash<QString, anytype::KubbealtiKaydi> kubbealti;
    try {
        const SozlukOzeti ozet = SozlukOzeti::kur(*depo_);
        girdi = anytype::KelimeDizini::tekGirdi(ozet, anahtar, [this](const QString& n) {
            const auto r = depo_->kayit(sozluk_ns::NOT, n);
            return r ? r->hlc : QString();
        });
        if (girdi)
            for (const Sozcuk& s : std::as_const(girdi->sozcukler)) {
                if (s.kubbealtiId.isEmpty() || kubbealti.contains(s.kubbealtiId)) continue;
                const auto d = depo_->durum(KUBBEALTI_ONEKI + s.kubbealtiId);
                if (!d) continue;
                if (const auto k = anytype::kubbealtiJsondan(QJsonDocument::fromJson(d->toUtf8()).object()))
                    kubbealti.insert(s.kubbealtiId, *k);
            }
    } catch (const std::exception& e) {
        HataKaydi::yaz(HataKodu::Esitleme, e);
        if (hata) *hata = u"kelime sayfası: sözlük okunamadı: "_s + QString::fromUtf8(e.what());
        return false;
    }
    if (!girdi)
        return true;   // sözlükte (artık) yok: sayfaya dokunulmaz

    YerBulucu yer(ortakKulliyat());
    anytype::KelimeSayfasiPlani plan
        = anytype::kelimePlani(*girdi, *herkul, kubbealti, [&yer](const Bakis& b) { return yer.etiket(b); });
    for (const QString& b : std::as_const(yer.okunamayan)) {
        const QString k = u"yer:"_s + b;
        plan.okurBloklari.removeIf([&k](const anytype::PlanBlogu& p) { return p.k == k; });
        plan.korunacakOnekler.insert(k);
    }

    // Lügat (K34): yoksa açılır; kullanıcı arşivlediyse (A2-15) sayfa yine yazılır, yalnız Lügat'a eklenmez. İzin yoksa ertelenir.
    using LK = anytype::LugatKoleksiyonu;
    LK::Hazirlik hz = LK::Hazirlik::Hata;
    QString lh;
    const QString lugat = lugatHazirla(istemci, &lh, &hz);
    if (hz == LK::Hazirlik::Izinsiz) {
        if (hata) *hata = lh;
        return false;
    }
    if (lugat.isEmpty() && hz != LK::Hazirlik::Arsivde)
        qCWarning(lcAnytypeKelime) << "Lügat hazır değil; kelime sayfası Lügat'sız yazılıyor (Lügat hazır olunca eklenir):"
                                   << anytype::AnytypeIstemcisi::gunlukHatasi(lh);

    ++sayfaIsiSayisi_;
    // Görev 7: notlar da (Okur → Anytype ve Anytype'ta değişen not Okur'a). Cihaz kimliği yoksa yalnız bloklar.
    const QString cihaz = depo_->durum(ANAHTAR_CIHAZ).value_or(QString());
    Hlc hlc(cihaz, [] { return QDateTime::currentMSecsSinceEpoch(); }, depo_->durum(u"hlc.son"_s).value_or(QString()));
    anytype::KelimeYazici::Baglam kb = kelimeBaglami(lugat);
    if (!cihaz.isEmpty()) {
        kb.notlar = kelimeNotBaglami(hlc, anahtar);
    } else {
        // M2: cihaz kimliğini VeriServisi ilk açılışta üretir; o zamana dek notlar bu kelimenin sonraki işine kalır.
        static bool uyarildi = false;
        if (!std::exchange(uyarildi, true))
            qCWarning(lcAnytypeKelime) << "Cihaz kimliği henüz yok: kelime sayfası notlarsız yazılıyor (notlar sonraki işte).";
    }
    anytype::KelimeYazici yazici(std::move(kb));
    anytype::KelimeYazici::Sonuc sonuc;
    const bool yazildi = yazici.yaz(istemci, alan_, *girdi, plan, &sonuc, hata);
    kelimeNotSonucunuIsle(sonuc.notlar);
    if (!yazildi) {
        // Sayfa daha yeni bir Okur'un kaydını taşıyor: yazılmaz, iş bekler; kullanıcıya bir kez söylenir.
        if (sonuc.guncelle) guncelleBildir(u"kelime:"_s + anahtar, anytype::KelimeYazici::GUNCELLE_HATASI);
        return false;
    }
    // I4: Lügat'a girmemiş sayfa (Lügat açılamadı ya da eklenemedi) işaretlenir; Lügat hazır olunca yeniden yazılır (blokları 0
    // işlem, yalnız Lügat'a ekleme). Arşivdeki Lügat (A2-15) ve arşivdeki sayfa işaretlenmez.
    const QString isaret = anytype::KelimeYazici::LUGATSIZ_ONEKI + anahtar;
    if (!sonuc.arsivde && !sonuc.lugatta && hz != LK::Hazirlik::Arsivde)
        durumKaydet(isaret, u"1"_s);
    else if (depo_->durum(isaret))
        alanSil(isaret);
    if (sonuc.lugatta && !lugat.isEmpty())
        lugatsizlariEkle(*depo_, anahtar, [this](const QString& k) { isEkle({KELIME_SAYFASI_ISI, k, {}}); });
    // Yayılım (Görev 6, K19): kelimenin okunmuş ya da sayfada metni olan bir bölümde geçtiği kitapların sayfaları yeniden
    // yazılır. Kimlik aynıyken yalnız eklenen ya da düşen yazılışlar (M1 b, c; M2: büyük kelimede bütün yazılışların bölümleri
    // taranmaz); yeni kimlik, kullanıcının yeni arşivlediği sayfa (M1 d) ya da birleştirmeden gelen iş ("baglanti") → bütün
    // yazılışlar ve bakışların kitapları (🔤). Bakış kitapları kümesinin değişimini görüntü uzlaştırması işler (M1 a).
    const bool zorla = is.veri.value(u"baglanti"_s).toBool();
    const QSet<QString> yazilislar = anytype::KelimeYazici::yayilimYazilislari(sonuc, girdi->yazilislar, zorla);
    const bool hepsi = sonuc.yeniKimlik || sonuc.arsivYeni || zorla;
    if (!yazilislar.isEmpty() || hepsi) {
        QStringList bakisKitaplari;
        if (hepsi)
            for (const Bakis& b : std::as_const(girdi->bakislar))
                if (!bakisKitaplari.contains(b.kitapId)) bakisKitaplari << b.kitapId;
        const QStringList kitaplar = anytype::SayfaYazici::kelimeYayilimi(*depo_, yazilislar,
            [&herkul](const QString& y) { return herkul->gectigiBolumler(y); }, bakisKitaplari);
        kitapYayilimi(kitaplar, is.veri.value(anytype::kelime_durum::AKTARIM_ISARETI).toBool());
        qCDebug(lcAnytypeKelime) << "Kelime sayfası bağlantısı değişti; yeniden yazılacak kitap sayfası:" << kitaplar.size();
    }
    return true;
}

anytype::KelimeNotBaglami AnytypeServisi::kelimeNotBaglami(Hlc& hlc, const QString& anahtar)
{
    anytype::KelimeNotBaglami b;
    Depo* depo = depo_.get();
    b.oku = [depo](const QString& n) -> std::optional<anytype::KelimeNotuHali> {
        const auto k = depo->kayit(sozluk_ns::NOT, n);
        if (!k) return std::nullopt;
        anytype::KelimeNotuHali h;
        h.hlc = k->hlc;
        h.silindi = k->silindi || !k->doc;
        if (k->doc) h.metin = k->doc->value(u"metin"_s).toString();
        return h;
    };
    // C14, K24: Okur'a yazım bu iş parçacığında, servisin Depo'suna, HLC karşılaştırmalı (SozlukYazici). Depo hatası yazılmamış
    // sayılır (sonraki çekme yeniden dener).
    auto yazici = std::make_shared<SozlukYazici>(*depo, hlc, [] { return QDateTime::currentMSecsSinceEpoch(); });
    b.yaz = [this, &hlc, yazici](const QString& n, const QString& beklenen, const QString& metin) -> std::optional<QString> {
        try {
            const auto d = yazici->notMetniYaz(n, beklenen, metin);
            if (d) hlcSakla(hlc);   // A2-30: VeriServisi'nin bir sonraki açılışı da bu damganın altına inmesin
            return d;
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeKelime) << "Kelime notu Okur'a yazılamadı:" << e.what();
            return std::nullopt;
        }
    };
    b.sil = [this, &hlc, yazici](const QString& n, const QString& beklenen) {
        try {
            const bool silindi = yazici->notSilKosullu(n, beklenen);
            if (silindi) hlcSakla(hlc);   // A2-30
            return silindi;
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeKelime) << "Kelime notu Okur'da silinemedi:" << e.what();
            return false;
        }
    };
    b.durumOku = [depo](const QString& a) { return depo->durum(a); };
    b.durumYaz = [this](const QString& a, const QString& d) {
        if (d.isEmpty())
            alanSil(a);
        else
            durumKaydet(a, d);
    };
    b.yazimIzni = [this] { return yazabilir(); };
    b.saat = [] { return QDateTime::currentMSecsSinceEpoch(); };
    b.cihaz = hlc.cihaz();
    b.cihazAdi = ayar_.cihazAdi.isEmpty() ? anytype::defter_kaydi::cihazAdi(*depo) : ayar_.cihazAdi;
    const QString defterOneki = anytype::KelimeYazici::durumAnahtari(anahtar) + u'.';
    b.defter.oku = [depo, defterOneki](const QString& ad) { return depo->durum(defterOneki + ad).value_or(QString()); };
    b.defter.yaz = [this, defterOneki](const QString& ad, const QString& d) {
        if (d.isEmpty())
            alanSil(defterOneki + ad);
        else
            durumKaydet(defterOneki + ad, d);
    };
    return b;
}

void AnytypeServisi::kelimeNotSonucunuIsle(const anytype::KelimeNotSonucu& sonuc)
{
    if (!sonuc.degisen.isEmpty())
        emit sozlukDisaridanYazildi(sonuc.degisen);
    if (sonuc.saltOkunurDegisti)
        kelimeSaltOkunurlariYay();
}

void AnytypeServisi::kelimeSaltOkunurlariYay()
{
    QStringList l;
    if (depo_) {
        try {
            for (const auto& [a, d] : depo_->durumlar(SALT_OKUNUR_ONEKI))
                if (d == u"1"_s) l << a.mid(SALT_OKUNUR_ONEKI.size());
        } catch (const std::exception& e) {
            qCWarning(lcAnytypeKelime) << "Salt okunur kelime notları okunamadı:" << e.what();
            return;
        }
    }
    l.sort();
    emit kelimeSaltOkunurlarDegisti(l);
}

bool AnytypeServisi::kelimeNotlariniCek(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata)
{
    const QString cihaz = depo_ ? depo_->durum(ANAHTAR_CIHAZ).value_or(QString()) : QString();
    if (!depo_ || alan_.isEmpty() || cihaz.isEmpty()) {
        if (hata) *hata = u"kelime notları: depo, alan ya da cihaz kimliği hazır değil"_s;
        return false;
    }
    const QString anahtar = is.anahtar;
    const QString nesne = depo_->durum(anytype::KelimeYazici::durumAnahtari(anahtar)).value_or(QString());
    QStringList sira;
    try {
        const SozlukOzeti ozet = SozlukOzeti::kur(*depo_);
        if (const auto g = anytype::KelimeDizini::tekGirdi(ozet, anahtar, {}))
            for (const anytype::KelimeNotu& n : g->notlar) sira << n.not_.anahtar;
    } catch (const std::exception& e) {
        HataKaydi::yaz(HataKodu::Esitleme, e);
        if (hata) *hata = u"kelime notları: sözlük okunamadı: "_s + QString::fromUtf8(e.what());
        return false;
    }
    if (nesne.isEmpty()) {
        // Sayfası yok (ya da bu cihaz bilmiyor): yazıcı arar, açar, notları da yazar.
        if (!sira.isEmpty()) isEkle({KELIME_SAYFASI_ISI, anahtar, {}});
        return true;
    }
    Hlc hlc(cihaz, [] { return QDateTime::currentMSecsSinceEpoch(); }, depo_->durum(u"hlc.son"_s).value_or(QString()));
    anytype::KelimeNotSonucu sonuc;
    QString h;
    anytype::KelimeNotBaglami nb = kelimeNotBaglami(hlc, anahtar);
    // A2-37: kapı kapalıyken (Anytype eşitli, çevrimiçi) çekme Okur'a inenleri uygular; Anytype'a yazılacaklar kelime_kaydi'ye.
    nb.yerelSurebilir = [this] { return cekebilir(); };
    const bool tamam
        = anytype::KelimeYazici::notlariEsitle(*anytype::SayfaYazici::hedefYap(istemci, alan_, nesne), sira, nb, &sonuc, &h);
    kelimeNotSonucunuIsle(sonuc);
    if (sonuc.kayitBekliyor)
        devamEkle({KELIME_KAYDI_ISI, anahtar, {}});
    if (!tamam && h.contains(QRegularExpression(u"(^|[^0-9A-Za-z])HTTP 4(04|10)\\b"_s))) {
        // Sayfa artık yok: arşiv kuralını yazıcı uygular (yeni bakışa dek açmaz).
        isEkle({KELIME_SAYFASI_ISI, anahtar, {}});
        return true;
    }
    if (sonuc.sayfaYaz) isEkle({KELIME_SAYFASI_ISI, anahtar, {}});
    if (!tamam && hata) *hata = h;
    return tamam;
}

bool AnytypeServisi::kelimeCiftiBirlestir(anytype::AnytypeIstemcisi& istemci, const AnytypeIsi& is, QString* hata)
{
    const QString anahtar = is.anahtar.mid(7);   // "kelime:"
    using LK = anytype::LugatKoleksiyonu;
    LK::Hazirlik hz = LK::Hazirlik::Hata;
    const QString lugat = lugatHazirla(istemci, hata, &hz);
    if (hz == LK::Hazirlik::Izinsiz)
        return false;   // lugatHazirla erteledi
    if (lugat.isEmpty() && hz != LK::Hazirlik::Arsivde)
        return false;   // Lügat'tan çıkarmadan arşivlemek Lügat'ta ölü üye bırakır (K17): sonra yeniden denenir
    anytype::CiftBirlestirici::Sonuc sonuc;
    const bool tamam
        = anytype::CiftBirlestirici::kelimeBirlestir(istemci, alan_, anahtar, kelimeBaglami(lugat), &sonuc, hata);
    if (sonuc.guncelle) {
        guncelleBildir(is.anahtar, anytype::KelimeYazici::GUNCELLE_HATASI);
        return false;
    }
    // Taşınan notlar ve bağlantılar kalana: Kelime sayfası yeniden yazılır (bozuk kalan kaydını da o onarır).
    if (!sonuc.arsivlenen.isEmpty() || sonuc.kalanOnarilmali)
        isEkle({KELIME_SAYFASI_ISI, anahtar, QJsonObject{{u"baglanti"_s, true}}});
    if (sonuc.kalanOnarilmali && ++ciftOnarim_[is.anahtar] > CIFT_ONARIM_SINIRI) {
        isiBeklet_ = true;
        return false;
    }
    if (!sonuc.kalanOnarilmali)
        ciftOnarim_.remove(is.anahtar);
    if (sonuc.ertele) {
        isiErtele(anytype::CiftBirlestirici::ERTELEME_MS);
        return false;
    }
    if (tamam)
        ciftBekcisi_.bitti(is.anahtar);
    return tamam;
}

}  // namespace kelam
