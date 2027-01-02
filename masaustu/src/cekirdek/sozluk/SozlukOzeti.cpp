#include "cekirdek/sozluk/SozlukOzeti.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"

#include <QCollator>
#include <QLocale>

#include <algorithm>
#include <limits>

namespace kelam {

namespace {

bool bosluk(const QString& s)
{
    return s.trimmed().isEmpty();
}

int doygunTopla(int a, int b)
{
    const qint64 t = qint64(a) + qint64(b);
    return int(std::clamp<qint64>(t, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}

// Temsilci sırası: sonBakis büyük olan, eşitte anahtar büyük olan.
bool dahaYeni(const Sozcuk& a, const Sozcuk& b)
{
    if (a.sonBakis != b.sonBakis)
        return a.sonBakis > b.sonBakis;
    return a.anahtar() > b.anahtar();
}

QCollator turkceSiralayici()
{
    return QCollator(QLocale(QLocale::Turkish, QLocale::Turkey));
}

const QString SITE_TDV = QStringLiteral("tdv");
const QString SITE_KUBBEALTI = QStringLiteral("kubbealti");

} // namespace

SozlukOzeti SozlukOzeti::kur(const Depo& depo)
{
    SozlukOzeti o;
    for (const Kayit& k : depo.kayitlar(sozluk_ns::SOZCUK)) {
        if (k.silindi || !k.doc)
            continue;
        const auto cift = sozcukCifti(k.key);
        if (!cift)
            continue;
        o.sozcukler.insert(k.key, Sozcuk::belgeden(cift->first, cift->second, *k.doc, Hlc::ms(k.hlc)));
    }
    for (const Kayit& k : depo.kayitlar(sozluk_ns::BAKIS)) {
        if (k.silindi || !k.doc)
            continue;
        std::optional<Bakis> b = Bakis::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
        if (b && o.sozcukler.contains(b->sozcuk))
            o.bakislar[b->sozcuk].append(std::move(*b));
    }
    for (const Kayit& k : depo.kayitlar(sozluk_ns::NOT)) {
        if (k.silindi || !k.doc)
            continue;
        std::optional<SozcukNotu> n = SozcukNotu::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
        if (n && o.sozcukler.contains(n->sozcuk))
            o.notlar[n->sozcuk].append(std::move(*n));
    }
    for (const Kayit& k : depo.kayitlar(sozluk_ns::ACILIS)) {
        if (k.silindi || !k.doc)
            continue;
        const auto a = acilisAnahtari(k.key);
        if (!a)
            continue;
        int& toplam = o.acilislar[a->site][a->maddeId];
        toplam = doygunTopla(toplam, Acilis::belgeden(*k.doc, Hlc::ms(k.hlc)).sayi);
    }
    for (const Kayit& k : depo.kayitlar(sozluk_ns::GIZLI))
        if (!k.silindi && k.doc)
            o.gizliler.insert(k.key);
    for (const Kayit& k : depo.kayitlar(sozluk_ns::RENK))
        if (!k.silindi && k.doc)
            if (auto r = RenkKaydi::belgeden(k.key, *k.doc, Hlc::ms(k.hlc)))
                o.renkler.insert(k.key, std::move(*r));
    for (const Kayit& k : depo.kayitlar(sozluk_ns::TEKRAR))
        if (!k.silindi && k.doc)
            o.tekrarlar.insert(k.key, TekrarKaydi::belgeden(*k.doc));
    for (const Kayit& k : depo.kayitlar(sozluk_ns::SOLMA))
        if (!k.silindi && k.doc)
            if (auto gunler = kelime_solma::gunleri(*k.doc))
                o.solmalar.insert(k.key, std::move(*gunler));

    for (QList<Bakis>& l : o.bakislar)
        std::sort(l.begin(), l.end(), [](const Bakis& a, const Bakis& b) {
            return a.tarih != b.tarih ? a.tarih > b.tarih : a.anahtar > b.anahtar;
        });
    for (QList<SozcukNotu>& l : o.notlar)
        std::sort(l.begin(), l.end(), [](const SozcukNotu& a, const SozcukNotu& b) {
            return a.guncelleme != b.guncelleme ? a.guncelleme > b.guncelleme : a.anahtar > b.anahtar;
        });
    return o;
}

namespace {

bool bakisOnce(const Bakis& a, const Bakis& b)
{
    return a.tarih != b.tarih ? a.tarih > b.tarih : a.anahtar > b.anahtar;
}

bool notOnce(const SozcukNotu& a, const SozcukNotu& b)
{
    return a.guncelleme != b.guncelleme ? a.guncelleme > b.guncelleme : a.anahtar > b.anahtar;
}

// Sıralı listeye yerleştirir (kur'un sırası).
template <typename T, typename Once>
void sirayaKoy(QList<T>& liste, T deger, Once once)
{
    const auto yer = std::lower_bound(liste.begin(), liste.end(), deger, once);
    liste.insert(yer, std::move(deger));
}

// Notu bütün sözcüklerin listelerinden çıkarır (kur boş liste bırakmaz).
std::optional<SozcukNotu> notCikar(QHash<QString, QList<SozcukNotu>>& notlar, const QString& anahtar)
{
    for (auto it = notlar.begin(); it != notlar.end(); ++it) {
        QList<SozcukNotu>& l = it.value();
        for (qsizetype i = 0; i < l.size(); ++i) {
            if (l.at(i).anahtar != anahtar)
                continue;
            SozcukNotu n = l.takeAt(i);
            if (l.isEmpty())
                notlar.erase(it);
            return n;
        }
    }
    return std::nullopt;
}

} // namespace

void SozlukOzeti::iyimserUygula(const IyimserYazim& y)
{
    // Kurallar SozlukYazici'nınkilerle birebir (tst_sozluk_deposu iyimser_yazim_yaziciyla_ayni).
    switch (y.tur) {
    case IyimserYazim::Tur::Bakis: {
        if ((!y.sonuc.tdv && !y.sonuc.kubbealti) || (y.yer && y.anahtar.isEmpty()))
            return;
        const QString anahtar = sozcukAnahtari(y.sonuc.tdv ? y.sonuc.tdv->id : QString(),
                                               y.sonuc.kubbealti ? y.sonuc.kubbealti->id : QString());
        if (!sozcukCifti(anahtar))
            return;
        const auto eski = sozcukler.constFind(anahtar);
        const std::optional<Sozcuk> s = sozcukGuncelle(
            eski == sozcukler.cend() ? std::nullopt : std::optional<Sozcuk>(*eski), y.sonuc, y.zaman);
        if (!s)
            return;
        sozcukler.insert(anahtar, *s);
        if (y.yer) {
            Bakis b;
            b.anahtar = y.anahtar;
            b.sozcuk = anahtar;
            b.kitapId = y.yer->kitapId;
            b.bolum = y.yer->bolum;
            b.konum = y.yer->konum;
            b.locatorJson = y.yer->locatorJson;
            b.cevreMetin = y.yer->cevreMetin;
            b.tarih = y.zaman;
            b.katliYazilis = katliAnahtar(y.basilan);
            QList<Bakis>& l = bakislar[anahtar];
            l.removeIf([&](const Bakis& v) { return v.anahtar == b.anahtar; });
            sirayaKoy(l, std::move(b), bakisOnce);
        }
        return;
    }
    case IyimserYazim::Tur::Acilis: {
        if (y.site.isEmpty() || y.maddeId.isEmpty())
            return;
        int& toplam = acilislar[y.site][y.maddeId];
        toplam = doygunTopla(toplam, 1);
        if (y.site == SITE_TDV)
            gizliler.remove(y.maddeId);
        return;
    }
    case IyimserYazim::Tur::NotKaydet: {
        const QString kirpik = y.metin.trimmed();
        if (kirpik.isEmpty() || y.anahtar.isEmpty() || !sozcukCifti(y.sozcuk))
            return;
        const std::optional<SozcukNotu> eski = notCikar(notlar, y.anahtar);
        if (eski && eski->metin == kirpik && eski->sozcuk == y.sozcuk) {
            sirayaKoy(notlar[eski->sozcuk], *eski, notOnce);   // aynı metin: yazılmaz
            return;
        }
        // Ebeveyni görünmeyen not (BEKLET) yazılır ama okuma modelinde görünmez.
        if (!sozcukler.contains(y.sozcuk))
            return;
        sirayaKoy(notlar[y.sozcuk], SozcukNotu{y.anahtar, y.sozcuk, kirpik, eski ? eski->olusturma : y.zaman, y.zaman},
                  notOnce);
        return;
    }
    case IyimserYazim::Tur::NotSil:
        notCikar(notlar, y.anahtar);
        return;
    case IyimserYazim::Tur::Gizle:
        if (!y.anahtar.isEmpty())
            gizliler.insert(y.anahtar);
        return;
    case IyimserYazim::Tur::RenkKaldir:
        renkler.insert(kaldirilacaklar(katliAnahtar(y.basilan), y.zaman));
        return;
    case IyimserYazim::Tur::RenkGeriGetir:
        renkler.insert(renklendirilecekler(katliAnahtar(y.basilan), y.zaman));
        return;
    case IyimserYazim::Tur::TekrarBas:
        if (const auto a = tekrarAdayi(y.sozcuk))
            tekrarlar.insert(y.sozcuk, kelime_tekrar::basildi(a->kayit, y.dugme, y.zaman, kelime_tekrar::yerelDilim()));
        return;
    case IyimserYazim::Tur::TekrarGeriAl:
        if (const auto k = tekrarlar.find(y.sozcuk); k != tekrarlar.end() && *k == y.beklenen)
            *k = y.onceki;
        return;
    case IyimserYazim::Tur::SolmaGunu:
        for (const QString& yazilis : solmaYazilacaklar(y.yazilislar, y.gun))
            solmalar.insert(yazilis, kelime_solma::birlestir(solmalar.value(yazilis), {y.gun}));
        return;
    }
}

std::optional<kelime_tekrar::Aday> SozlukOzeti::tekrarAdayi(const QString& sozcuk) const
{
    const auto s = sozcukler.constFind(sozcuk);
    if (s == sozcukler.cend())
        return std::nullopt;
    const auto k = tekrarlar.constFind(sozcuk);
    return kelime_tekrar::Aday{sozcuk, s->sonBakis, !s->kubbealtiId.isEmpty(), s->tdvTur, gizliler.contains(s->tdvId),
                               k != tekrarlar.cend() ? std::optional(*k) : std::nullopt};
}

QList<kelime_tekrar::Aday> SozlukOzeti::tekrarAdaylari() const
{
    QList<kelime_tekrar::Aday> l;
    l.reserve(sozcukler.size());
    for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it)
        l.append(*tekrarAdayi(it.key()));
    return l;
}

int SozlukOzeti::acilis(const QString& site, const QString& maddeId) const
{
    const auto s = acilislar.constFind(site);
    return s == acilislar.cend() ? 0 : s->value(maddeId, 0);
}

bool SozlukOzeti::tdvAcildi(const QString& slug) const
{
    return acilis(SITE_TDV, slug) > 0 && !gizliler.contains(slug);
}

std::optional<Sozcuk> SozlukOzeti::tdvSozcugu(const QString& tdvId) const
{
    if (tdvId.isEmpty())
        return std::nullopt;
    const Sozcuk* en = nullptr;
    for (const Sozcuk& s : sozcukler)
        if (s.tdvId == tdvId && (!en || dahaYeni(s, *en)))
            en = &s;
    return en ? std::optional<Sozcuk>(*en) : std::nullopt;
}

QList<TdvSatiri> SozlukOzeti::tdvListesi() const
{
    struct Madde {
        const Sozcuk* temsilci = nullptr;
        qint64 eklenme = std::numeric_limits<qint64>::max();
        int notSayisi = 0;
        bool dogrudan = false;
    };
    QHash<QString, Madde> maddeler;
    for (const Sozcuk& s : sozcukler) {
        if (s.tdvId.isEmpty())
            continue;
        Madde& m = maddeler[s.tdvId];
        if (!m.temsilci || dahaYeni(s, *m.temsilci))
            m.temsilci = &s;
        m.eklenme = std::min(m.eklenme, s.ilkBakis);
        m.notSayisi = doygunTopla(m.notSayisi, int(notlar.value(s.anahtar()).size()));
        m.dogrudan = m.dogrudan || s.tdvTur == TUR_DOGRUDAN;
    }
    QList<TdvSatiri> satirlar;
    for (auto it = maddeler.cbegin(); it != maddeler.cend(); ++it) {
        const QString& tdvId = it.key();
        const Madde& m = it.value();
        const int sayi = acilis(SITE_TDV, tdvId);
        if ((!m.dogrudan && sayi <= 0) || gizliler.contains(tdvId))
            continue;
        const Sozcuk& t = *m.temsilci;
        satirlar.append(TdvSatiri{t.anahtar(), tdvId, t.kubbealtiId, bosluk(t.tdvBaslik) ? t.gorunen : t.tdvBaslik,
                                  t.tdvTanim, m.eklenme, sayi, m.notSayisi});
    }
    return satirlar;
}

QList<KelimeSatiri> SozlukOzeti::kelimelerim() const
{
    QList<KelimeSatiri> satirlar;
    satirlar.reserve(sozcukler.size());
    for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it) {
        const Sozcuk& s = it.value();
        satirlar.append(KelimeSatiri{it.key(), s.gorunen, s.sonBakis, !s.tdvId.isEmpty(),
                                     int(bakislar.value(it.key()).size()), int(notlar.value(it.key()).size()),
                                     s.katliAnahtar});
    }
    std::sort(satirlar.begin(), satirlar.end(), [](const KelimeSatiri& a, const KelimeSatiri& b) {
        return a.sonBakis != b.sonBakis ? a.sonBakis > b.sonBakis : a.sozcuk > b.sozcuk;
    });
    return satirlar;
}

bool SozlukOzeti::acilmis(const Sozcuk& s) const
{
    return (!s.tdvId.isEmpty() && acilis(SITE_TDV, s.tdvId) > 0)
           || (!s.kubbealtiId.isEmpty() && acilis(SITE_KUBBEALTI, s.kubbealtiId) > 0);
}

QSet<QString> SozlukOzeti::yazilislari(const QString& anahtar, const Sozcuk& s) const
{
    QSet<QString> l;
    // Çok kelimeli madde başlığı ("lisan ı hal") kendi başına boyanmaz.
    if (!bosluk(s.katliAnahtar) && !s.katliAnahtar.contains(u' '))
        l.insert(s.katliAnahtar);
    if (const auto b = bakislar.constFind(anahtar); b != bakislar.cend())
        for (const Bakis& bakis : *b)
            if (!bosluk(bakis.katliYazilis))
                l.insert(bakis.katliYazilis);
    return l;
}

bool SozlukOzeti::kapali(const Sozcuk& s, const QSet<QString>& yazilislar) const
{
    if (s.katliAnahtar.contains(u' '))
        return false;
    const auto baslik = renkler.constFind(s.katliAnahtar);
    return baslik != renkler.cend() && baslik->kapali
           && std::none_of(yazilislar.cbegin(), yazilislar.cend(), [this](const QString& y) {
                  const auto r = renkler.constFind(y);
                  return r != renkler.cend() && !r->kapali;
              });
}

bool SozlukOzeti::kapaliydi(const QString& anahtar, const QString& yazilis, qint64 t0) const
{
    const Sozcuk s = sozcukler.value(anahtar);
    const auto kayit = [this, t0](const QString& y, bool kapali) {   // t0'dan önce böyle bir kaydı var mı
        const auto r = renkler.constFind(y);
        return r != renkler.cend() && r->kapali == kapali && r->tarih < t0;
    };
    if (!s.katliAnahtar.isEmpty() && !s.katliAnahtar.contains(u' ')) {
        const QSet<QString> l = yazilislari(anahtar, s);
        return kayit(s.katliAnahtar, true) && std::none_of(l.cbegin(), l.cend(), [&](const QString& y) { return kayit(y, false); });
    }
    // Boşluklu başlığın rengi yoktur: o güne kadarki öbür yazılışlarına bakılır.
    bool kapali = false;
    for (const Bakis& b : bakislar.value(anahtar)) {
        if (b.tarih >= t0 || b.katliYazilis == yazilis || bosluk(b.katliYazilis))
            continue;
        if (!renkler.contains(b.katliYazilis) || kayit(b.katliYazilis, false))
            return false;
        kapali = kapali || kayit(b.katliYazilis, true);
    }
    return kapali;
}

QHash<QString, QStringList> SozlukOzeti::kapaliBaslayanlar(const QSet<QString>& adaylar) const
{
    QHash<QString, QStringList> kapali;
    if (adaylar.isEmpty())
        return kapali;
    QHash<QString, qint64> ilk;   // yazılış → ilk bakış
    for (const QList<Bakis>& l : bakislar)
        for (const Bakis& b : l)
            if (adaylar.contains(b.katliYazilis)) {
                const auto t = ilk.find(b.katliYazilis);
                if (t == ilk.end())
                    ilk.insert(b.katliYazilis, b.tarih);
                else
                    *t = std::min(*t, b.tarih);
            }
    if (ilk.isEmpty())
        return kapali;
    QSet<QString> acik;
    const auto tasiyan = [&](const QString& yazilis, const QString& sozcuk, qint64 tarih) {
        const auto t = ilk.constFind(yazilis);
        if (t == ilk.cend() || tarih > *t || acik.contains(yazilis) || kapali.value(yazilis).contains(sozcuk))
            return;
        if (kapaliydi(sozcuk, yazilis, *t))
            kapali[yazilis].append(sozcuk);
        else
            acik.insert(yazilis);
    };
    for (auto it = bakislar.cbegin(); it != bakislar.cend(); ++it)
        for (const Bakis& b : it.value())
            tasiyan(b.katliYazilis, it.key(), b.tarih);
    for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it)
        if (!it->katliAnahtar.contains(u' '))
            tasiyan(it->katliAnahtar, it.key(), it->ilkBakis);
    kapali.removeIf([&](const std::pair<const QString&, QStringList&>& k) { return acik.contains(k.first); });
    return kapali;
}

QSet<QString> SozlukOzeti::boyamaKumesi() const
{
    QSet<QString> kume;
    if (renkler.isEmpty()) {
        for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it)
            if (acilmis(it.value()))
                kume.unite(yazilislari(it.key(), it.value()));
        return kume;
    }
    QSet<QString> adaylar;   // kapalı başlayabilecekler: ilk taşıyanlarının hepsinin kapalı kayıtlı bir yazılışı vardır
    for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it) {
        const QSet<QString> l = yazilislari(it.key(), it.value());
        const bool acik = acilmis(it.value()), kapaliSozcuk = kapali(it.value(), l);
        const bool kapaliYazilisli = std::any_of(l.cbegin(), l.cend(), [this](const QString& y) {
            const auto r = renkler.constFind(y);
            return r != renkler.cend() && r->kapali;
        });
        for (const QString& y : l) {
            const auto r = renkler.constFind(y);
            if (acik && (r != renkler.cend() ? !r->kapali : !kapaliSozcuk))
                kume.insert(y);
            if (kapaliYazilisli && r == renkler.cend())
                adaylar.insert(y);
        }
    }
    const auto kapaliBaslayan = kapaliBaslayanlar(adaylar.intersect(kume));
    for (auto it = kapaliBaslayan.cbegin(); it != kapaliBaslayan.cend(); ++it)
        kume.remove(it.key());
    return kume;
}

QHash<QString, int> SozlukOzeti::solmaPuanlari(const QSet<QString>& boyali) const
{
    QHash<QString, int> puanlar;
    if (boyali.isEmpty())
        return puanlar;
    QHash<QString, QList<qint64>> bakislari;
    QHash<QString, qint64> basliklar;
    for (const QList<Bakis>& l : bakislar)
        for (const Bakis& b : l)
            if (boyali.contains(b.katliYazilis))
                bakislari[b.katliYazilis].append(b.tarih);
    for (const Sozcuk& s : sozcukler) {
        if (!boyali.contains(s.katliAnahtar))
            continue;
        const auto it = basliklar.find(s.katliAnahtar);
        if (it == basliklar.end())
            basliklar.insert(s.katliAnahtar, s.ilkBakis);
        else
            *it = std::min(*it, s.ilkBakis);
    }
    for (const QString& y : boyali) {
        const auto r = renkler.constFind(y);
        const auto b = basliklar.constFind(y);
        if (const auto p = kelime_solma::puan(bakislari.value(y), solmalar.value(y),
                                              r != renkler.cend() ? std::optional(*r) : std::nullopt,
                                              b != basliklar.cend() ? std::optional(*b) : std::nullopt))
            puanlar.insert(y, *p);
    }
    return puanlar;
}

QHash<QString, int> SozlukOzeti::solmaAdimlari(const QSet<QString>& boyali) const
{
    // Hiç okunmamış yazılış tam renktedir: puanı yalnız okunan gün artırır.
    QSet<QString> okunmus;
    for (auto it = solmalar.cbegin(); it != solmalar.cend(); ++it)
        if (boyali.contains(it.key()))
            okunmus.insert(it.key());
    QHash<QString, int> adimlar = solmaPuanlari(okunmus);
    for (int& a : adimlar)
        a = kelime_solma::adim(a);
    adimlar.removeIf([](const auto& a) { return a.value() == 0; });
    return adimlar;
}

QStringList SozlukOzeti::solmaYazilacaklar(const QStringList& yazilislar, qint64 gun) const
{
    QSet<QString> aday;
    for (const QString& y : yazilislar)
        if (!solmalar.value(y).contains(gun))
            aday.insert(y);
    if (aday.isEmpty())
        return {};
    const QHash<QString, int> puanlar = solmaPuanlari(aday.intersect(boyamaKumesi()));
    QStringList l;
    for (auto it = puanlar.cbegin(); it != puanlar.cend(); ++it)
        if (it.value() < kelime_solma::EN_COK_PUAN)
            l.append(it.key());
    l.sort();
    return l;
}

KelimeRengi SozlukOzeti::renkDurumu(const QString& kelime) const
{
    // Boyama sayfada kelime kelimedir: seçim tek kelime değilse hiçbir yazılış onu boyamaz.
    const QString katli = katliAnahtar(kelime);
    return katli.isEmpty() || boyamaAraliklari(kelime, {katli}).isEmpty() ? KelimeRengi::Yok : yazilisRengi(katli);
}

KelimeRengi SozlukOzeti::yazilisRengi(const QString& katli) const
{
    const auto kayit = renkler.constFind(katli);
    bool tasiyan = false, boyayan = false;
    for (auto it = sozcukler.cbegin(); it != sozcukler.cend() && !boyayan; ++it) {
        if (!acilmis(it.value()))
            continue;
        const QSet<QString> l = yazilislari(it.key(), it.value());
        if (!l.contains(katli))
            continue;
        tasiyan = true;
        boyayan = kayit != renkler.cend() ? !kayit->kapali : !kapali(it.value(), l);
    }
    if (!tasiyan)
        return KelimeRengi::Yok;
    if (boyayan && kayit == renkler.cend() && !renkler.isEmpty())
        boyayan = !kapaliBaslayanlar({katli}).contains(katli);
    return boyayan ? KelimeRengi::Boyali : KelimeRengi::Kaldirilmis;
}

QHash<QString, RenkKaydi> SozlukOzeti::kaldirilacaklar(const QString& katli, qint64 simdi) const
{
    if (yazilisRengi(katli) != KelimeRengi::Boyali)
        return {};
    QSet<QString> aday, kalan;   // onu taşıyan sözcüklerin yazılışları; taşımayan, kapalı olmayan sözcüklerinkiler
    for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it) {
        if (!acilmis(it.value()))
            continue;
        const QSet<QString> l = yazilislari(it.key(), it.value());
        if (l.contains(katli))
            aday.unite(l);
        else if (!kapali(it.value(), l))
            kalan.unite(l);
    }
    QHash<QString, RenkKaydi> kayitlar{{katli, {true, simdi, katli}}};
    for (const QString& y : aday.intersect(boyamaKumesi()).subtract(kalan))
        kayitlar.insert(y, {true, simdi, katli});
    return kayitlar;
}

QHash<QString, RenkKaydi> SozlukOzeti::renklendirilecekler(const QString& katli, qint64 simdi) const
{
    if (yazilisRengi(katli) != KelimeRengi::Kaldirilmis)
        return {};
    // Dayanak: birlikte dönecek kaldırma. Kaydı olmayan yazılışınki, sözcüklerinin son kaldırılan yazılışınınkidir.
    std::optional<std::pair<QString, RenkKaydi>> dayanak;
    if (const auto r = renkler.constFind(katli); r != renkler.cend()) {
        dayanak = {katli, *r};
    } else {
        QStringList tasiyanlar = kapaliBaslayanlar({katli}).value(katli);
        if (tasiyanlar.isEmpty())
            for (auto it = sozcukler.cbegin(); it != sozcukler.cend(); ++it)
                if (acilmis(it.value()) && yazilislari(it.key(), it.value()).contains(katli))
                    tasiyanlar.append(it.key());
        for (const QString& s : std::as_const(tasiyanlar))
            for (const QString& y : yazilislari(s, sozcukler.value(s)))
                if (const auto k = renkler.constFind(y); k != renkler.cend() && k->kapali
                    && (!dayanak || std::pair(k->tarih, y) > std::pair(dayanak->second.tarih, dayanak->first)))
                    dayanak = {y, *k};
    }
    QHash<QString, RenkKaydi> kayitlar{{katli, {false, simdi, katli}}};
    if (dayanak)
        for (auto it = renkler.cbegin(); it != renkler.cend(); ++it)
            if (it.value() == dayanak->second)
                kayitlar.insert(it.key(), {false, simdi, katli});
    return kayitlar;
}

QList<TdvSatiri> tdvSuz(QList<TdvSatiri> satirlar, const QString& ara, Siralama s)
{
    const QString katli = katliAnahtar(ara);
    if (!katli.isEmpty())
        satirlar.removeIf([&](const TdvSatiri& r) { return !katliAnahtar(r.baslik).contains(katli); });
    const auto sonra = [](const TdvSatiri& a, const TdvSatiri& b) { return a.sozcuk > b.sozcuk; };
    switch (s) {
    case Siralama::Eklenme:
        std::sort(satirlar.begin(), satirlar.end(), [&](const TdvSatiri& a, const TdvSatiri& b) {
            return a.eklenme != b.eklenme ? a.eklenme > b.eklenme : sonra(a, b);
        });
        break;
    case Siralama::EnCok:
        std::sort(satirlar.begin(), satirlar.end(), [&](const TdvSatiri& a, const TdvSatiri& b) {
            if (a.acilis != b.acilis)
                return a.acilis > b.acilis;
            return a.eklenme != b.eklenme ? a.eklenme > b.eklenme : sonra(a, b);
        });
        break;
    case Siralama::Alfabe: {
        const QCollator tr = turkceSiralayici();
        std::sort(satirlar.begin(), satirlar.end(), [&](const TdvSatiri& a, const TdvSatiri& b) {
            const int k = tr.compare(a.baslik, b.baslik);
            return k != 0 ? k < 0 : sonra(a, b);
        });
        break;
    }
    }
    return satirlar;
}

QList<KelimeSatiri> kelimeSuz(QList<KelimeSatiri> satirlar, const QString& ara, Siralama s)
{
    const QString katli = katliAnahtar(ara);
    if (!katli.isEmpty())
        satirlar.removeIf([&](const KelimeSatiri& r) { return !r.katliAnahtar.contains(katli); });
    const auto yeni = [](const KelimeSatiri& a, const KelimeSatiri& b) {
        return a.sonBakis != b.sonBakis ? a.sonBakis > b.sonBakis : a.sozcuk > b.sozcuk;
    };
    switch (s) {
    case Siralama::Eklenme:
        std::sort(satirlar.begin(), satirlar.end(), yeni);
        break;
    case Siralama::EnCok:
        std::sort(satirlar.begin(), satirlar.end(), [&](const KelimeSatiri& a, const KelimeSatiri& b) {
            return a.bakisSayisi != b.bakisSayisi ? a.bakisSayisi > b.bakisSayisi : yeni(a, b);
        });
        break;
    case Siralama::Alfabe: {
        const QCollator tr = turkceSiralayici();
        std::sort(satirlar.begin(), satirlar.end(), [&](const KelimeSatiri& a, const KelimeSatiri& b) {
            const int k = tr.compare(a.gorunen, b.gorunen);
            return k != 0 ? k < 0 : a.sozcuk > b.sozcuk;
        });
        break;
    }
    }
    return satirlar;
}

} // namespace kelam
