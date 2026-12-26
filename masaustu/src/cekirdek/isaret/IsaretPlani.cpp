#include "cekirdek/isaret/IsaretPlani.h"

#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/konum/Konum.h"

#include <algorithm>
#include <optional>
#include <tuple>

namespace kelam {

namespace {

constexpr int BAGLAM = 32;

bool gecerliAralik(const QString& metin, int bas, int son)
{
    return bas >= 0 && son > bas && son <= metin.size();
}

bool kesisir(int ilkBas, int ilkSon, int ikinciBas, int ikinciSon)
{
    return ilkBas < ikinciSon && ilkSon > ikinciBas;
}

// resizeExisting / newRemainder: yeni sınırlar, konumlar boş, seçili metin yeniden.
Isaret boyutla(Isaret i, const QString& metin, int bas, int son)
{
    i.bas = bas;
    i.son = son;
    i.basKonum.reset();
    i.sonKonum.reset();
    i.secili = metin.mid(bas, son - bas);
    return i;
}

// P44 ("not kaybolmaz"): metni boyamayan kayıtlara ("Not al", bölüm notu) hiç dokunulmaz; notlu işaret (silinecek
// değilse) korunur: kırpılmaz, silinmez, yeni işaret onunla çakışan kısma düşmez.
bool dokunulmaz(const Isaret& i, const QString& silinecek)
{
    return metinBoyanmaz(i.tur, i.renk) || (i.notlu() && i.anahtar != silinecek);
}

bool ilgili(const Isaret& i, const QString& kitap, int bolum, const QString& tur)
{
    return i.kitap == kitap && i.bolum == bolum && i.tur == tur && i.bas >= 0 && i.son > i.bas;
}

// [bas, son) eksi `kesenler` (sıralı, kesişebilir aralıklar): kalan parçalar sırayla.
QList<std::pair<int, int>> eksilt(int bas, int son, QList<std::pair<int, int>> kesenler)
{
    std::sort(kesenler.begin(), kesenler.end());
    QList<std::pair<int, int>> kalan;
    int imlec = bas;
    for (const auto& [kb, ks] : kesenler) {
        if (ks <= imlec || kb >= son)
            continue;
        if (kb > imlec)
            kalan.append({imlec, kb});
        imlec = std::max(imlec, ks);
    }
    if (imlec < son)
        kalan.append({imlec, son});
    return kalan;
}

QList<std::pair<int, int>> korunanAraliklar(const QList<Isaret>& mevcut, const QString& kitap, int bolum,
                                            const QString& tur, const QString& silinecek)
{
    QList<std::pair<int, int>> l;
    for (const Isaret& i : mevcut)
        if (ilgili(i, kitap, bolum, tur) && !metinBoyanmaz(i.tur, i.renk) && dokunulmaz(i, silinecek))
            l.append({i.bas, i.son});
    return l;
}

IsaretPlani duzenle(const QList<Isaret>& mevcut, const QString& metin, const QString& kitap, int bolum, int bas,
                    int son, const QString& tur, const Isaret* yeni, const QString& silinecek)
{
    if (!gecerliAralik(metin, bas, son))
        return {};
    // Yeni işaretin (ya da kaldırmanın) etki ettiği parçalar: korunan notlu işaretlerin dışı.
    const QList<std::pair<int, int>> parcalar =
        eksilt(bas, son, korunanAraliklar(mevcut, kitap, bolum, tur, silinecek));
    IsaretPlani plan;
    if (parcalar.isEmpty() && silinecek.isEmpty())
        return plan;
    for (const Isaret& i : mevcut) {
        if (!ilgili(i, kitap, bolum, tur) || dokunulmaz(i, silinecek))
            continue;
        // Sil'in kendi işareti (soru sorulmuştur) başka bir notlu işaretle çakışsa da seçimin tamamından düşülür:
        // kırpılıp notuyla kalmaz (dal denetimi M2, 9b n1).
        const QList<std::pair<int, int>> etki =
            !silinecek.isEmpty() && i.anahtar == silinecek ? QList<std::pair<int, int>>{{bas, son}} : parcalar;
        if (std::none_of(etki.cbegin(), etki.cend(),
                         [&](const auto& p) { return kesisir(i.bas, i.son, p.first, p.second); }))
            continue;
        // Kalanlar: ilki anahtarını ve notunu korur (güncellenen), ötekiler notsuz kalıntı (eklenen); yoksa silinir.
        const QList<std::pair<int, int>> kalan = eksilt(i.bas, i.son, etki);
        if (kalan.isEmpty()) {
            plan.silinen << i;
            continue;
        }
        plan.guncellenen << boyutla(i, metin, kalan.first().first, kalan.first().second);
        for (qsizetype k = 1; k < kalan.size(); ++k) {
            Isaret kalinti = boyutla(i, metin, kalan[k].first, kalan[k].second);
            kalinti.anahtar.clear();
            kalinti.notMetni.clear();
            plan.eklenen << kalinti;
        }
    }
    if (yeni)
        for (const auto& [pb, ps] : parcalar)
            plan.eklenen << boyutla(*yeni, metin, pb, ps);
    std::stable_sort(plan.guncellenen.begin(), plan.guncellenen.end(),
                     [](const Isaret& a, const Isaret& b) { return a.bas < b.bas; });
    std::stable_sort(plan.eklenen.begin(), plan.eklenen.end(), [](const Isaret& a, const Isaret& b) {
        return std::pair(a.bas, a.son) < std::pair(b.bas, b.son);
    });
    return plan;
}

// Bir konum metni: "{" + ("ad":değer)'lerin virgüllü dizisi + "}"; değerler json::yaz ile.
QString konumMetni(const QList<std::pair<QString, QJsonValue>>& alanlar)
{
    QString s = QStringLiteral("{");
    for (const auto& [ad, deger] : alanlar) {
        if (s.size() > 1)
            s += u',';
        s += json::yaz(ad) + u':' + json::yaz(deger);
    }
    return s + u'}';
}

QString onEk(const QString& metin, int bas)
{
    const int onekBasi = std::max(0, bas - BAGLAM);
    return metin.mid(onekBasi, bas - onekBasi);
}

QString sonEk(const QString& metin, int son)
{
    return metin.mid(son, std::min<qsizetype>(metin.size(), son + BAGLAM) - son);
}

} // namespace

IsaretPlani araligiDegistir(const QList<Isaret>& mevcut, const QString& bolumMetni, const QString& kitap, int bolum,
                            int bas, int son, const QString& tur, const QString& renk, qint64 simdi)
{
    if (!gecerliAralik(bolumMetni, bas, son))
        return {};
    Isaret yeni;
    yeni.kitap = kitap;
    yeni.bolum = bolum;
    yeni.bas = bas;
    yeni.son = son;
    yeni.secili = bolumMetni.mid(bas, son - bas);
    yeni.renk = renk;
    yeni.tur = tur;
    yeni.olusturma = simdi;
    yeni.guncelleme = simdi;
    return duzenle(mevcut, bolumMetni, kitap, bolum, bas, son, tur, &yeni, {});
}

IsaretPlani araligiKaldir(const QList<Isaret>& mevcut, const QString& bolumMetni, const QString& kitap, int bolum,
                          int bas, int son, const QString& tur, const QString& silinecek)
{
    return duzenle(mevcut, bolumMetni, kitap, bolum, bas, son, tur, nullptr, silinecek);
}

QList<std::pair<int, int>> korunmayanAraliklar(const QList<Isaret>& mevcut, const QString& kitap, int bolum, int bas,
                                               int son, const QString& tur)
{
    if (bas < 0 || son <= bas)
        return {};
    return eksilt(bas, son, korunanAraliklar(mevcut, kitap, bolum, tur, {}));
}

void planiHazirla(IsaretPlani& plan, const QString& bolumMetni, int bolum, qint64 simdi)
{
    const QString href = konum::href(bolum);
    const auto konumla = [&](Isaret& i) {
        auto [bas, son] = vurguKonumlari(bolumMetni, i.bas, i.son, i.secili, href);
        i.basKonum = std::move(bas);
        i.sonKonum = std::move(son);
        i.guncelleme = simdi;
    };
    for (Isaret& i : plan.guncellenen)
        konumla(i);
    for (Isaret& i : plan.eklenen) {
        konumla(i);
        i.anahtar = yeniAnahtar();
    }
}

std::pair<QString, QString> vurguKonumlari(const QString& metin, int bas, int son, const QString& secili,
                                           const QString& href)
{
    const int uzunluk = int(metin.size());
    const int b = std::clamp(bas, 0, uzunluk);
    const int s = std::clamp(son, b, uzunluk);
    const QString exact = CapaCozucu::bos(secili) ? metin.mid(b, s - b) : secili;
    const QString prefix = onEk(metin, b);
    const QString suffix = sonEk(metin, s);
    const double ilerleme = std::clamp(double(b) / std::max(1, uzunluk), 0.0, 1.0);
    const auto konum = [&](int ofset) {
        QList<std::pair<QString, QJsonValue>> alanlar{{QStringLiteral("version"), 2}};
        if (!CapaCozucu::bos(href))
            alanlar.append({QStringLiteral("href"), href});
        alanlar.append({{QStringLiteral("textPosition"), ofset},
                        {QStringLiteral("textLength"), uzunluk},
                        {QStringLiteral("exact"), exact},
                        {QStringLiteral("prefix"), prefix},
                        {QStringLiteral("suffix"), suffix},
                        {QStringLiteral("progression"), ilerleme}});
        return konumMetni(alanlar);
    };
    return {konum(b), konum(s)};
}

namespace {
std::pair<QString, QString> secimKonumlariNoktali(const Bolum& b, int bas, int son, int basiliSira, int basiliSayisi,
                                                  std::optional<int> nokta);
}

std::pair<QString, QString> secimKonumlari(const Bolum& b, int bas, int son, int basiliSira, int basiliSayisi)
{
    return secimKonumlariNoktali(b, bas, son, basiliSira, basiliSayisi, std::nullopt);
}

namespace {
// Son konumun textPosition'ı `nokta` (verilirse; "Not al"ın not noktası), değilse seçimin sonu.
std::pair<QString, QString> secimKonumlariNoktali(const Bolum& b, int bas, int son, int basiliSira, int basiliSayisi,
                                                  std::optional<int> nokta)
{
    const QString& metin = b.metin;
    const int uzunluk = int(metin.size());
    const int ilk = std::clamp(bas, 0, uzunluk);
    const int sonuncu = std::clamp(son, ilk, uzunluk);
    const QString secili = metin.mid(ilk, sonuncu - ilk);
    const QString prefix = onEk(metin, ilk);
    const QString suffix = sonEk(metin, sonuncu);
    const double ilerleme = basiliSayisi > 1 ? double(basiliSira) / (basiliSayisi - 1) : 0.0;
    const QString href = konum::href(b.sira);
    const auto konum = [&](int ofset) {
        return konumMetni({{QStringLiteral("version"), 2},
                           {QStringLiteral("textPosition"), ofset},
                           {QStringLiteral("textLength"), uzunluk},
                           {QStringLiteral("exact"), secili},
                           {QStringLiteral("prefix"), prefix},
                           {QStringLiteral("suffix"), suffix},
                           {QStringLiteral("progression"), ilerleme},
                           {QStringLiteral("href"), href}});
    };
    return {konum(ilk), konum(nokta ? std::clamp(*nokta, sonuncu, uzunluk) : sonuncu)};
}
} // namespace

Isaret yeniNot(const Bolum& b, const QString& kitap, int bas, int son, int basiliSira, int basiliSayisi,
               const QString& metin, qint64 simdi)
{
    const int uzunluk = int(b.metin.size());
    Isaret i;
    i.anahtar = yeniAnahtar();
    i.kitap = kitap;
    i.bolum = b.sira;
    i.bas = std::clamp(bas, 0, uzunluk);
    i.son = std::clamp(son, i.bas, uzunluk);
    auto [basKonum, sonKonum] = secimKonumlari(b, i.bas, i.son, basiliSira, basiliSayisi);
    i.basKonum = std::move(basKonum);
    i.sonKonum = std::move(sonKonum);
    i.secili = b.metin.mid(i.bas, i.son - i.bas);
    i.notMetni = metin;
    i.renk = NOT_RENGI;
    i.tur = TUR_VURGU;
    i.olusturma = simdi;
    i.guncelleme = simdi;
    return i;
}

Isaret notAlTaslagi(const Bolum& b, const QString& kitap, int bas, int son, int nokta, int basiliSira, int basiliSayisi,
                    qint64 simdi)
{
    Isaret i = yeniNot(b, kitap, bas, son, basiliSira, basiliSayisi, QString(), simdi);
    i.sonKonum = secimKonumlariNoktali(b, i.bas, i.son, basiliSira, basiliSayisi, nokta).second;
    return i;
}

Isaret yeniBolumNotu(const Bolum& b, const QString& kitap, int ofset, int basiliSira, int basiliSayisi,
                     const QString& metin, qint64 simdi)
{
    Isaret i;
    i.anahtar = yeniAnahtar();
    i.kitap = kitap;
    i.bolum = b.sira;
    i.bas = ofset;
    i.son = ofset;
    i.basKonum = konum::olustur(b, ofset, basiliSira, basiliSayisi);
    i.sonKonum = i.basKonum;
    i.notMetni = metin;
    i.renk = BOLUM_NOTU_RENGI;
    i.tur = TUR_BOLUM;
    i.olusturma = simdi;
    i.guncelleme = simdi;
    return i;
}

YerImi yeniYerImi(const Bolum& b, const QString& kitap, int ofset, int basiliSira, int basiliSayisi, qint64 simdi)
{
    YerImi y;
    y.anahtar = yeniAnahtar();
    y.kitap = kitap;
    y.bolum = b.sira;
    y.konum = YerImi::karakterKonumu(ofset);
    y.konumJson = konum::olustur(b, ofset, basiliSira, basiliSayisi);
    const std::optional<int> no =
        basiliSira >= 0 && basiliSira < b.sayfalar.size() ? b.sayfalar[basiliSira].no : std::nullopt;
    y.baslik = no ? QStringLiteral("s. %1").arg(*no)
                  : QStringLiteral("Bölüm %1, sayfa %2").arg(b.sira + 1).arg(basiliSira + 1);
    y.olusturma = simdi;
    y.guncelleme = simdi;
    return y;
}

bool notSirasindaOnce(const Isaret& a, const Isaret& b)
{
    const bool av = !vurgusuz(a), bv = !vurgusuz(b);
    if (av != bv)
        return bv;
    if (av && std::tuple(a.bolum, a.bas, a.son) != std::tuple(b.bolum, b.bas, b.son))
        return std::tuple(a.bolum, a.bas, a.son) < std::tuple(b.bolum, b.bas, b.son);
    if (!av && a.olusturma != b.olusturma)
        return a.olusturma < b.olusturma;
    return a.anahtar < b.anahtar;
}

QStringList sayfaNotSirasi(const QList<Isaret>& isaretler)
{
    QList<const Isaret*> l;
    for (const Isaret& i : isaretler)
        if (i.notlu() || i.tur == TUR_BOLUM)
            l << &i;
    std::stable_sort(l.begin(), l.end(), [](const Isaret* a, const Isaret* b) { return notSirasindaOnce(*a, *b); });
    QStringList sonuc;
    for (const Isaret* i : l)
        sonuc << i->anahtar;
    return sonuc;
}

} // namespace kelam
