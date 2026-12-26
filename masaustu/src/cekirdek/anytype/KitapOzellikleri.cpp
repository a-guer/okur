#include "cekirdek/anytype/KitapOzellikleri.h"

#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QMap>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <numeric>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

// Bu okumanın sayılan kayıtları: son'u sonBitirme'den büyük (yoksa hepsi), bölümü aralıkta, her bölüm bir kez (en büyük
// son'uyla). Yalnız Durum için (yeniden okunan): ilk'i de sonBitirme'den büyük olan (bitirmeden sonra ilk kez okunan
// kuyruk; A3-6) ve bitirmenin eşiği geçen bölümü (o bölümün devamı; Görev 4) sayılmaz.
struct DurumSuzgeci {
    bool kuyrukHaric = false;
    int esikBolumu = -1;
};
QMap<int, qint64> sayilanlar(int bolumSayisi, const QList<OkunanBolumKaydi>& okunan, std::optional<qint64> sonBitirme,
    DurumSuzgeci suzgec = {})
{
    QMap<int, qint64> l;
    for (const OkunanBolumKaydi& k : okunan) {
        if (k.bolum < 0 || k.bolum >= bolumSayisi || (sonBitirme && k.son <= *sonBitirme)) continue;
        if (suzgec.kuyrukHaric && sonBitirme && (k.ilk > *sonBitirme || k.bolum == suzgec.esikBolumu)) continue;
        auto it = l.find(k.bolum);
        if (it == l.end()) l.insert(k.bolum, k.son);
        else *it = std::max(*it, k.son);
    }
    return l;
}

double oran(const QList<int>& uzunluklar, const QMap<int, qint64>& sayilan)
{
    const qint64 toplam = std::accumulate(uzunluklar.cbegin(), uzunluklar.cend(), qint64(0));
    if (toplam <= 0) return 0;
    qint64 okunan = 0;
    for (auto it = sayilan.cbegin(); it != sayilan.cend(); ++it) okunan += uzunluklar[it.key()];
    return double(okunan) / double(toplam);
}

// Bitirmelerin en geç olanı (birleşik listede sonuncu; sırasız girdi için en büyük an).
std::optional<Bitirme> enGecBitirme(const QList<Bitirme>& l)
{
    if (l.isEmpty()) return std::nullopt;
    return *std::max_element(l.cbegin(), l.cend(), [](const Bitirme& a, const Bitirme& b) { return a.an < b.an; });
}
std::optional<qint64> anOf(const std::optional<Bitirme>& b) { return b ? std::optional<qint64>(b->an) : std::nullopt; }

// Tarih kaynağı: 0 ve altı an "bilinmiyor"dur (lastReadTime'ın varsayılanı 0).
void enErken(std::optional<qint64>& sonuc, qint64 an)
{
    if (an > 0 && (!sonuc || an < *sonuc)) sonuc = an;
}
void enGec(std::optional<qint64>& sonuc, qint64 an)
{
    if (an > 0 && (!sonuc || an > *sonuc)) sonuc = an;
}
qint64 oncekiAn(const QJsonObject& onceki, const QString& ad)
{
    return ozellik_degeri::tarihMs(onceki.value(ad)).value_or(0);
}

// A3-14: oran yüzdeden önce 32 bit float'a indirilir. Telefon ilerlemeyi Float saklar, masaüstü double; yarıma yakın
// değerde (0,345) iki istemci ayrı tam sayı yazıp birbirini düzeltmesin. Önce 0–1'e kırpılır (sonuç aynı; float'a sığmayan
// double'ın dönüşümü tanımsız olmasın).
int yuzde(double ilerleme)
{
    if (std::isnan(ilerleme)) return 0;
    return qRound(double(float(std::clamp(ilerleme, 0.0, 1.0))) * 100.0);
}

}  // namespace

double buOkumadaOran(const QList<int>& bolumUzunluklari, const QList<OkunanBolumKaydi>& okunan,
    std::optional<qint64> sonBitirme)
{
    return oran(bolumUzunluklari, sayilanlar(int(bolumUzunluklari.size()), okunan, sonBitirme));
}

std::optional<Bitirme> yeniBitirme(const QList<int>& bolumUzunluklari, const QList<OkunanBolumKaydi>& okunan,
    const QList<Bitirme>& bitirmeler)
{
    const std::optional<qint64> son = anOf(enGecBitirme(bitirmeler));
    const QMap<int, qint64> sayilan = sayilanlar(int(bolumUzunluklari.size()), okunan, son);
    if (sayilan.isEmpty() || oran(bolumUzunluklari, sayilan) < BITIRME_ORANI) return std::nullopt;
    // Anı veren kayıt (en büyük son; eşitlikte büyük sıra): eşiği geçen bölüm.
    auto en = sayilan.cbegin();
    for (auto it = sayilan.cbegin(); it != sayilan.cend(); ++it)
        if (it.value() >= en.value()) en = it;
    if (son && en.value() - *son < BITIRME_BIRLESME_MS) return std::nullopt;
    return Bitirme{en.value(), en.key()};
}

QList<Bitirme> bitirmeleriBirlestir(QList<Bitirme> bitirmeler)
{
    // An artan; eşit anda bölüm azalan: yeniBitirme'nin eşitlik kuralı (büyük sıra), bilinen bölüm −1'den önce kalır.
    std::sort(bitirmeler.begin(), bitirmeler.end(),
        [](const Bitirme& a, const Bitirme& b) { return std::pair(a.an, b.bolum) < std::pair(b.an, a.bolum); });
    QList<Bitirme> l;
    for (const Bitirme& b : std::as_const(bitirmeler))
        if (l.isEmpty() || b.an - l.constLast().an >= BITIRME_BIRLESME_MS) l << b;
    return l;
}

int notSayisi(const QList<kelam::Isaret>& isaretler, const QList<kelam::Bolum>& bolumler)
{
    int sayi = 0;
    QSet<std::pair<int, int>> sayfalar;   // (bölüm, notSayfasi.bas): Defter'de tek not gibi akan grup
    for (const Isaret& i : isaretler) {
        if (!i.notlu()) continue;
        if (!vurgusuz(i) || i.bolum < 0 || i.bolum >= bolumler.size()) {
            ++sayi;
            continue;
        }
        if (const auto s = std::pair{i.bolum, notSayfasi(bolumler.at(i.bolum), i).bas}; !sayfalar.contains(s)) {
            sayfalar.insert(s);
            ++sayi;
        }
    }
    return sayi;
}

int vurguSayisi(const QList<kelam::Isaret>& isaretler)
{
    return int(std::count_if(isaretler.cbegin(), isaretler.cend(),
        [](const Isaret& i) { return i.tur == TUR_ALT_CIZGI || !metinBoyanmaz(i.tur, i.renk); }));
}

KitapOzellikSonucu kitapOzellikleri(const OzellikGirdisi& g)
{
    const QList<Bitirme> onceki = bitirmeleriBirlestir(g.bitirmeler);
    QList<Bitirme> bitirmeler = onceki;
    if (const auto yeni = yeniBitirme(g.bolumUzunluklari, g.okunan, onceki)) bitirmeler << *yeni;
    bitirmeler = bitirmeleriBirlestir(bitirmeler);

    std::optional<qint64> baslama, sonOkuma;
    for (const auto& gun : g.katkilar)
        for (const GunKatkisi& k : gun) {
            if (k.sure > 0) enErken(baslama, k.basZaman);
            enGec(sonOkuma, k.sonZaman);
        }
    for (const OkunanBolumKaydi& k : g.okunan) enErken(baslama, k.ilk);
    enErken(baslama, oncekiAn(g.oncekiDegerler, u"okur_baslama"_s));
    enGec(sonOkuma, g.kitap.sonOkuma);
    enGec(sonOkuma, oncekiAn(g.oncekiDegerler, u"okur_son_okuma"_s));

    // Durum: bitirmeden sonraki okuma tam bir okumaysa (24 saat birleşmesiyle düşmüş bitirme; A3-7) ya da bitirmeden önce
    // okunmuş bölümlerin yeniden okunanları %10'un altındaysa (ilk kez okunan kuyruk, A3-6, ve eşiği geçen bölümün devamı,
    // Görev 4, sayılmaz) "Bitti".
    const std::optional<Bitirme> son = enGecBitirme(bitirmeler);
    const std::optional<qint64> sonBitirme = anOf(son);
    const int n = int(g.bolumUzunluklari.size());
    const bool bitti = son
        && (oran(g.bolumUzunluklari, sayilanlar(n, g.okunan, sonBitirme)) >= BITIRME_ORANI
            || oran(g.bolumUzunluklari, sayilanlar(n, g.okunan, sonBitirme, {true, son->bolum})) < DURUM_ORANI);

    QJsonObject o{{u"okur_ilerleme"_s, yuzde(g.kitap.ilerleme)}, {u"okur_okuma_sayisi"_s, int(bitirmeler.size())},
        {u"okur_favori"_s, g.kitap.favori}, {u"okur_not_sayisi"_s, g.notSayisi}, {u"okur_vurgu_sayisi"_s, g.vurguSayisi},
        {u"okur_yer_imi_sayisi"_s, g.yerImiSayisi}, {u"okur_durum"_s, bitti ? u"Bitti"_s : u"Okunuyor"_s}};
    if (baslama) o[u"okur_baslama"_s] = kisa_tarih::rfc3339(*baslama);
    if (sonOkuma) o[u"okur_son_okuma"_s] = kisa_tarih::rfc3339(*sonOkuma);
    if (sonBitirme) o[u"okur_bitirme"_s] = kisa_tarih::rfc3339(*sonBitirme);
    if (!g.kelimeSayisiBilinmiyor) o[u"okur_kelime_sayisi"_s] = g.kelimeSayisi;
    return {o, bitirmeler};
}

}  // namespace kelam::anytype
