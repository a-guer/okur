#include "cekirdek/isaret/IsaretOzeti.h"

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"

#include <algorithm>
#include <utility>

namespace kelam {

namespace {

// Liste sırası: olusturma azalan, eşitte anahtar azalan (anahtarlar benzersiz: tam sıra).
template <typename T>
bool once(const T& a, const T& b)
{
    return a.olusturma != b.olusturma ? a.olusturma > b.olusturma : a.anahtar > b.anahtar;
}

template <typename T>
void sirala(QHash<QString, QList<T>>& kitaplar)
{
    for (QList<T>& l : kitaplar)
        std::sort(l.begin(), l.end(), once<T>);
}

// Anahtarı taşıyan öğeyi hangi kitapta olursa olsun çıkarır; kitabın listesi boşalırsa kitabı da (kur boş liste
// bırakmaz).
template <typename T>
void cikar(QHash<QString, QList<T>>& kitaplar, const QString& anahtar)
{
    for (auto it = kitaplar.begin(); it != kitaplar.end(); ++it) {
        QList<T>& l = it.value();
        const auto yer = std::find_if(l.begin(), l.end(), [&](const T& t) { return t.anahtar == anahtar; });
        if (yer == l.end())
            continue;
        l.erase(yer);
        if (l.isEmpty())
            kitaplar.erase(it);
        return;
    }
}

// Aynı anahtarlıyı çıkarıp sıralı yerine koyar.
template <typename T>
void koy(QHash<QString, QList<T>>& kitaplar, const T& deger)
{
    cikar(kitaplar, deger.anahtar);
    QList<T>& l = kitaplar[deger.kitap];
    l.insert(std::lower_bound(l.begin(), l.end(), deger, once<T>), deger);
}

} // namespace

IsaretOzeti IsaretOzeti::kur(const Depo& depo)
{
    IsaretOzeti o;
    for (const Kayit& k : depo.kayitlar(isaret_ns::NOT)) {
        if (k.silindi || !k.doc)
            continue;
        Isaret i = Isaret::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
        if (i.notlu())
            o.cihazlar.insert(i.anahtar, Hlc::cihazi(k.hlc));
        o.isaretler[i.kitap].append(std::move(i));
    }
    for (const Kayit& k : depo.kayitlar(isaret_ns::YER_IMI)) {
        if (k.silindi || !k.doc)
            continue;
        YerImi y = YerImi::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
        o.yerImleri[y.kitap].append(std::move(y));
    }
    sirala(o.isaretler);
    sirala(o.yerImleri);
    return o;
}

void IsaretOzeti::iyimserUygula(const IsaretYazimi& y)
{
    // Kurallar IsaretYazici'nınkilerle birebir (tst_isaret_esitleme iyimser_uygulama_planla_ayni).
    for (const QList<Isaret>& l : {y.plan.silinen, y.plan.guncellenen, y.plan.eklenen})
        for (const Isaret& i : l)
            cihazlar.remove(i.anahtar);
    for (const Isaret& i : y.plan.silinen)
        if (!i.anahtar.isEmpty())
            cikar(isaretler, i.anahtar);
    for (const Isaret& i : y.plan.guncellenen)   // yalnız canlı olan (yazıcı silineni diriltmez)
        if (!i.anahtar.isEmpty() && isaret(i.anahtar))
            koy(isaretler, i);
    for (const Isaret& i : y.plan.eklenen)
        if (!i.anahtar.isEmpty())
            koy(isaretler, i);
    if (y.yerImi && !y.yerImi->anahtar.isEmpty())
        koy(yerImleri, *y.yerImi);
    if (!y.silinenYerImi.isEmpty())
        cikar(yerImleri, y.silinenYerImi);
}

std::optional<Isaret> IsaretOzeti::isaret(const QString& anahtar) const
{
    for (const QList<Isaret>& l : isaretler)
        for (const Isaret& i : l)
            if (i.anahtar == anahtar)
                return i;
    return std::nullopt;
}

QStringList IsaretOzeti::isaretliKitaplar() const
{
    QStringList l = isaretler.keys();
    for (auto it = yerImleri.cbegin(); it != yerImleri.cend(); ++it)
        if (!isaretler.contains(it.key()))
            l << it.key();
    l.sort();
    return l;
}

} // namespace kelam
