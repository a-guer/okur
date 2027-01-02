#include "sunum/KisiVerisi.h"

#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/okuma/OkunanBolumler.h"

#include <algorithm>
#include <utility>

namespace kelam::sunum {
namespace {

// Yeniden eskiye; eşitlikte anahtar (kararlı sıra).
template <typename T, typename Gun, typename Anahtar>
void yenidenEskiye(QList<T>& l, Gun gun, Anahtar anahtar)
{
    std::sort(l.begin(), l.end(), [&](const T& a, const T& b) {
        if (gun(a) != gun(b))
            return gun(a) > gun(b);
        if (a.seq != b.seq)
            return a.seq > b.seq;
        return anahtar(a) > anahtar(b);
    });
}

template <typename Is>
void canlilar(const Depo& depo, const QString& ns, Is&& is)
{
    for (const Kayit& k : depo.kayitlar(ns))
        if (!k.silindi && k.doc)
            is(k);
}

qint64 damga(const Kayit& k)
{
    return Hlc::ms(k.hlc);
}

} // namespace

bool KisiNotu::notAl() const
{
    return !bolumNotu() && metinBoyanmaz(isaret.tur, isaret.renk);
}

KisiOzeti KisiOzeti::kur(const Depo& depo)
{
    KisiOzeti o;

    QSet<QString> gizliler;
    canlilar(depo, sozluk_ns::GIZLI, [&](const Kayit& k) { gizliler.insert(k.key); });
    canlilar(depo, sozluk_ns::SOZCUK, [&](const Kayit& k) {
        const auto cift = sozcukCifti(k.key);
        if (cift && !(!cift->first.isEmpty() && gizliler.contains(cift->first)))
            o.sozcukler.insert(k.key, Sozcuk::belgeden(cift->first, cift->second, *k.doc, damga(k)));
    });
    canlilar(depo, sozluk_ns::BAKIS, [&](const Kayit& k) {
        auto b = Bakis::belgeden(k.key, *k.doc, damga(k));
        if (b && !b->kitapId.isEmpty() && o.sozcukler.contains(b->sozcuk))
            o.kitaplar[b->kitapId].bakislar.append({*std::move(b), k.seq});
    });
    canlilar(depo, sozluk_ns::NOT, [&](const Kayit& k) {
        auto n = SozcukNotu::belgeden(k.key, *k.doc, damga(k));
        if (n && o.sozcukler.contains(n->sozcuk) && !n->metin.trimmed().isEmpty())
            o.kelimeNotlari[n->sozcuk].append({*std::move(n), k.seq});
    });
    canlilar(depo, isaret_ns::NOT, [&](const Kayit& k) {
        KisiNotu n{Isaret::belgeden(k.key, *k.doc, damga(k)), k.seq};
        // Metni boyamayan işaretin gösterilecek tek şeyi yazısıdır.
        if (n.isaret.kitap.isEmpty() || (!n.isaret.notlu() && (n.bolumNotu() || n.notAl())))
            return;
        o.kitaplar[n.isaret.kitap].notlar.append(std::move(n));
    });
    canlilar(depo, okunan_bolum::NS, [&](const Kayit& k) {
        const QString kitap = json::optString(*k.doc, QStringLiteral("bookId"));
        const int bolum = json::optInt(*k.doc, QStringLiteral("bolum"), -1);
        if (!kitap.isEmpty() && bolum >= 0)
            o.kitaplar[kitap].okunan.append({bolum, json::optLong(*k.doc, QStringLiteral("ilk"), 0),
                                             json::optLong(*k.doc, QStringLiteral("son"), 0)});
    });
    canlilar(depo, QStringLiteral("kitap"), [&](const Kayit& k) {
        o.kitaplar[k.key].durum = KitapDurumu::belgeden(k.key, k.doc, false);
    });
    canlilar(depo, QStringLiteral("kitaplarim"), [&](const Kayit& k) {
        if (auto e = KitaplarimKaydi::coz(k.key, *k.doc))
            o.eklenenler.insert(k.key, *std::move(e));
    });

    QSet<QString> gunler;
    const auto katkilar = anytype::butunYerelKatkilar(depo);
    for (auto kitap = katkilar.cbegin(); kitap != katkilar.cend(); ++kitap) {
        KisiKitabi& k = o.kitaplar[kitap.key()];
        for (auto gun = kitap->cbegin(); gun != kitap->cend(); ++gun) {
            qint64 sure = 0;
            for (const anytype::GunKatkisi& c : *gun)
                sure += c.sure;
            if (sure <= 0)
                continue;
            k.gunler.insert(gun.key(), sure);
            k.sure += sure;
            gunler.insert(gun.key());
        }
        o.genelSure += k.sure;
    }
    o.genelGun = int(gunler.size());

    for (KisiKitabi& k : o.kitaplar) {
        yenidenEskiye(k.notlar, [](const KisiNotu& n) { return n.isaret.olusturma; },
                      [](const KisiNotu& n) { return n.isaret.anahtar; });
        yenidenEskiye(k.bakislar, [](const KisiBakisi& b) { return b.bakis.tarih; },
                      [](const KisiBakisi& b) { return b.bakis.anahtar; });
        for (qsizetype i = 0; i < k.notlar.size(); ++i)
            k.bolumNotlari[k.notlar.at(i).isaret.bolum].append(i);
        for (qsizetype i = 0; i < k.bakislar.size(); ++i)
            k.bolumBakislari[k.bakislar.at(i).bakis.bolum].append(i);
    }
    for (QList<KisiKelimeNotu>& l : o.kelimeNotlari)
        yenidenEskiye(l, [](const KisiKelimeNotu& n) { return n.icerik.guncelleme; },
                      [](const KisiKelimeNotu& n) { return n.icerik.anahtar; });
    return o;
}

KisiKayitlari::KisiKayitlari() : depo_(Depo::BELLEKTE)
{
    if (!depo_.ac())
        throw DepoHatasi("Bellek deposu açılamadı");
}

void KisiKayitlari::uygula(const QList<UzakKayit>& kayitlar)
{
    const bool tamam = depo_.islem([&] {
        for (const UzakKayit& u : kayitlar) {
            if (u.silindi || u.doc)   // belgesi bozuk kayıt atlanır (EsitlemeMotoru gibi)
                depo_.uzaktanUygula({u.ns, u.key, u.doc, u.hlc, u.silindi, u.seq});
        }
    });
    if (!tamam)
        throw DepoHatasi("Kayıtlar belleğe alınamadı");
}

} // namespace kelam::sunum
