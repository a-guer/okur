#include "cekirdek/sozluk/Dokunus.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/sozluk/Ifade.h"

#include <QRegularExpression>

#include <algorithm>

namespace kelam {
namespace {

constexpr char16_t yumusakTire = 0x00AD;

// Kelimenin aşamadığı metin aralıkları [bas, son): sayfaların gövde ve dipnot blokları; tabloda her hücre ayrı (komşu
// hücrelerin metni bitişiktir). `her` true dönerse durur.
template <typename F>
void herAralik(const Bolum& bolum, F&& her)
{
    for (const Sayfa& s : bolum.sayfalar)
        for (const QList<Blok>* liste : {&s.bloklar, &s.dipnotlar})
            for (const Blok& b : *liste) {
                if (!b.tablo) {
                    if (her(b.bas(), b.son()))
                        return;
                    continue;
                }
                for (const TabloSatiri& satir : b.tablo->satirlar)
                    for (const TabloHucresi& h : satir.hucreler)
                        if (!h.parcalar.isEmpty() && her(h.parcalar.first().bas, h.parcalar.last().son()))
                            return;
            }
}

// ham'ı içeren aralık.
std::optional<std::pair<int, int>> blokAraligi(const Bolum& bolum, int ham)
{
    std::optional<std::pair<int, int>> bulunan;
    herAralik(bolum, [&](int bas, int son) {
        if (bas <= ham && ham < son)
            bulunan = std::pair{bas, son};
        return bulunan.has_value();
    });
    return bulunan;
}

// Bloğun yumuşak tiresiz metni ve her karakterinin bölüm ofseti.
struct TemizBlok {
    QString metin;
    QList<int> harita;   // metin[i]'nin bölüm ofseti
    // Bölüm ofsetinin temiz metindeki yeri: ofseti ≥ ham olan ilk karakter (tirenin üstündeyse ardından gelen harf).
    int yer(int ham) const
    {
        return int(std::lower_bound(harita.cbegin(), harita.cend(), ham) - harita.cbegin());
    }
};

TemizBlok temizBlok(const Bolum& bolum, int blokBasi, int blokSonu)
{
    TemizBlok t;
    t.metin.reserve(blokSonu - blokBasi);
    t.harita.reserve(blokSonu - blokBasi);
    for (int i = blokBasi; i < blokSonu; ++i) {
        const QChar c = bolum.metin.at(i);
        if (c.unicode() == yumusakTire)
            continue;
        t.metin += c;
        t.harita << i;
    }
    return t;
}

QString anlamBul(const QList<EtkinAralik>& etkinler, int ham, int bas, int son)
{
    for (const EtkinAralik& e : etkinler)
        if (e.tur == EtkinAralik::Anlam && e.bas <= ham && ham < e.son)
            return e.deger;
    for (const EtkinAralik& e : etkinler)
        if (e.tur == EtkinAralik::Anlam && e.bas < son && bas < e.son)
            return e.deger;
    return {};
}

} // namespace

std::optional<std::pair<int, int>> kelimeAraligi(const QString& metin, int konum)
{
    auto it = kelimeDeseni().globalMatch(metin);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const int bas = int(m.capturedStart()), son = int(m.capturedEnd());
        if (bas > konum)
            break;
        if (konum < son)
            return std::pair{bas, son};
    }
    return std::nullopt;
}

QList<std::pair<int, int>> bolumKelimeleri(const Bolum& bolum)
{
    QList<std::pair<int, int>> l;
    const int uzunluk = int(bolum.metin.size());
    herAralik(bolum, [&](int bas, int son) {
        if (bas < 0 || son > uzunluk || bas >= son)
            return false;
        const TemizBlok t = temizBlok(bolum, bas, son);
        auto it = kelimeDeseni().globalMatch(t.metin);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            l.append({t.harita[m.capturedStart()], t.harita[m.capturedEnd() - 1] + 1});
        }
        return false;
    });
    std::sort(l.begin(), l.end());
    return l;
}

std::optional<KelimeDokunusu> kelimeDokunusu(const Bolum& bolum, const QList<EtkinAralik>& etkinler, int ham)
{
    if (ham < 0 || ham >= bolum.metin.size())
        return std::nullopt;
    const auto blok = blokAraligi(bolum, ham);
    if (!blok)
        return std::nullopt;
    const auto [blokBasi, blokSonu] = *blok;

    // Külliyat kaynağındaki yumuşak tireler (≈2000, "Haz­reti") kelimeyi bölmesin: blok metni tiresiz
    // aranır, harita tiresiz ofseti bölüm ofsetine çevirir.
    const TemizBlok t = temizBlok(bolum, blokBasi, blokSonu);
    const QString& temiz = t.metin;
    const QList<int>& harita = t.harita;
    const int hamTemiz = t.yer(ham);
    const auto kelime = kelimeAraligi(temiz, hamTemiz);
    if (!kelime)
        return std::nullopt;
    const auto [kBas, kSon] = *kelime;

    KelimeDokunusu d;
    d.kelime = temiz.mid(kBas, kSon - kBas);
    d.bas = harita[kBas];
    d.son = harita[kSon - 1] + 1;
    const int bas = std::max(kBas - BAGLAM_KARAKTERI, 0);
    const int son = std::min(kSon + BAGLAM_KARAKTERI, int(temiz.size()));
    d.baglam = temiz.mid(bas, son - bas);
    d.baglamOfseti = kBas - bas;
    d.anlam = anlamBul(etkinler, ham, d.bas, d.son);
    return d;
}

std::optional<KelimeDokunusu> secimDokunusu(const Bolum& bolum, const QList<EtkinAralik>& etkinler, int bas, int son)
{
    const int uzunluk = int(bolum.metin.size());
    if (bas < 0 || son <= bas || son > uzunluk)
        return std::nullopt;
    KelimeDokunusu d;
    d.kelime = bolum.metin.mid(bas, son - bas).remove(QChar(yumusakTire)).simplified();
    if (d.kelime.isEmpty())
        return std::nullopt;
    if (d.kelime.toUcs4().size() > SECIM_KELIME_SINIRI) {
        if (secimTuru(d.kelime) == SecimTuru::Tek)
            return std::nullopt;
        // Panel "Seçim uzun" der, istek gitmez: başlığa yetecek kadarı taşınır.
        if (d.kelime.size() > UZUN_SECIM_BASLIGI)
            d.kelime = d.kelime.left(UZUN_SECIM_BASLIGI).trimmed() + u'…';
    }
    d.bas = bas;
    d.son = son;
    // Birkaç kelimelik seçimde anlam yalnız bütününü kapsıyorsa öbeğindir; içindeki tek kelimenin anlamı öbeğinki gibi görünmez.
    int ilk = bas, sonu = son;
    if (secimTuru(d.kelime) != SecimTuru::Tek) {
        while (ilk < son && !bolum.metin.at(ilk).isLetterOrNumber())
            ++ilk;
        while (sonu > ilk && !bolum.metin.at(sonu - 1).isLetterOrNumber())
            --sonu;
    } else {
        sonu = ilk;
    }
    for (const EtkinAralik& e : etkinler)
        if (e.tur == EtkinAralik::Anlam && e.bas < son && bas < e.son && (sonu == ilk || (e.bas <= ilk && e.son >= sonu))) {
            d.anlam = e.deger;
            break;
        }
    const auto blok = blokAraligi(bolum, bas);
    if (!blok)
        return d;   // bloklar arası (görünmez ayırıcı): bağlamsız
    const TemizBlok t = temizBlok(bolum, blok->first, blok->second);
    const int tBas = t.yer(bas);
    const int tSon = std::max(tBas, t.yer(std::min(son, blok->second)));
    const int b = std::max(tBas - BAGLAM_KARAKTERI, 0);
    const int e = std::min(tSon + BAGLAM_KARAKTERI, int(t.metin.size()));
    d.baglam = t.metin.mid(b, e - b);
    d.baglamOfseti = tBas - b;
    return d;
}

} // namespace kelam
