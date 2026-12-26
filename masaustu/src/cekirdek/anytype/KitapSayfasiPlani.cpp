#include "cekirdek/anytype/KitapSayfasiPlani.h"

#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QMap>
#include <QRegularExpression>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

using kelam::Blok;
using kelam::Bolum;
using kelam::ParcaTuru;
using kelam::Sayfa;

bool bitirici(QChar c)
{
    switch (c.unicode()) {
    case u'.': case u'!': case u'?': case 0x2026 /* … */: case 0x061F /* ؟ */: case 0x06D4 /* ۔ */:
        return true;
    default:
        return false;
    }
}

bool kapatici(QChar c)
{
    switch (c.unicode()) {
    case u'"': case u'\'': case 0x201D /* ” */: case 0x2019 /* ’ */: case 0x00BB /* » */: case 0x203A /* › */:
    case u')': case u']': case u'}':
        return true;
    default:
        return false;
    }
}

// "3.5" gibi iki rakam arasındaki nokta cümle bitirmez.
bool cumleBitirir(const QString& m, int i)
{
    if (i < 0 || i >= m.size() || !bitirici(m[i]))
        return false;
    if (m[i] == u'.' && i > 0 && i + 1 < m.size() && m[i - 1].isDigit() && m[i + 1].isDigit())
        return false;
    return true;
}

// Blok metin ofsetleri [bas, son); satır sonu parçaları sayılmaz.
bool bosBlok(const Blok& b)
{
    return !b.parcaBul([](const kelam::Parca& p) { return p.tur != ParcaTuru::SatirSonu; });
}

const kelam::Parca* dipnotIsaretiBitisi(const Blok& b, int son)
{
    return b.parcaBul([son](const kelam::Parca& p) { return p.tur == ParcaTuru::DipnotIsareti && p.son() == son; });
}

const kelam::Parca* dipnotIsaretiBasi(const Blok& b, int bas)
{
    return b.parcaBul([bas](const kelam::Parca& p) { return p.tur == ParcaTuru::DipnotIsareti && p.bas == bas; });
}

struct BlokYeri {
    const Blok* blok = nullptr;
    const Sayfa* sayfa = nullptr;
    bool dipnot = false;
};

// Seçimin bittiği (ofset, dışlayan uç) blok: önce gövde, sonra dipnotlar; ofset 0 gibi uçlarda kapsayan blok.
BlokYeri blokBul(const Bolum& bolum, int ofset)
{
    for (int gecis = 0; gecis < 3; ++gecis) {
        for (const Sayfa& s : bolum.sayfalar) {
            for (int dip = 0; dip < 2; ++dip) {
                if (gecis == 0 && dip == 1) continue;
                if (gecis == 1 && dip == 0) continue;
                for (const Blok& b : dip ? s.dipnotlar : s.bloklar) {
                    if (bosBlok(b)) continue;
                    const bool icinde = gecis < 2 ? (b.bas() < ofset && ofset <= b.son())
                                                  : (b.bas() <= ofset && ofset <= b.son());
                    if (icinde)
                        return {&b, &s, dip == 1};
                }
            }
        }
    }
    return {};
}

int dipnottanBloguSonu(const Bolum& bolum, const BlokYeri& y)
{
    const QString& kimlik = y.blok->kimlik;
    if (!kimlik.isEmpty()) {
        const auto baglayan = [&](const Sayfa& s) -> const Blok* {
            for (const Blok& b : s.bloklar)
                if (b.parcaBul([&](const kelam::Parca& p) { return p.tur == ParcaTuru::DipnotIsareti && p.hedef == kimlik; }))
                    return &b;
            return nullptr;
        };
        if (const Blok* b = baglayan(*y.sayfa))
            return b->son();
        for (const Sayfa& s : bolum.sayfalar)
            if (const Blok* b = baglayan(s))
                return b->son();
    }
    // Bağlı blok bulunamadı: dipnotun sayfasının son gövde bloğu.
    for (auto it = y.sayfa->bloklar.crbegin(); it != y.sayfa->bloklar.crend(); ++it)
        if (!bosBlok(*it))
            return it->son();
    return y.blok->son();
}

// `pos`'tan sonra gelen kapanış tırnak/parantezleri, ek bitiriciler ve dipnot işaretlerini yutar (blok sonunu aşmaz).
int sonEkleriYut(const QString& m, const Blok& blok, int pos)
{
    const int son = std::min(blok.son(), int(m.size()));
    while (pos < son) {
        if (kapatici(m[pos]) || cumleBitirir(m, pos)) {
            ++pos;
        } else if (const kelam::Parca* p = dipnotIsaretiBasi(blok, pos)) {
            pos = p->son();
        } else {
            break;
        }
    }
    return std::min(pos, son);
}

// Cümlenin başlangıcı: `pos`'tan geriye, aynı blokta önceki bitiricinin (ve eklerinin) sonrası.
int cumleBasi(const QString& m, const Blok& blok, int pos)
{
    const int bas = blok.bas();
    int i = std::min(pos, int(m.size())) - 1;
    // Konumun kendisindeki bitiriciyi ve eklerini atla.
    while (i >= bas && (kapatici(m[i]) || m[i].isSpace() || cumleBitirir(m, i) || dipnotIsaretiBitisi(blok, i + 1)))
        i = dipnotIsaretiBitisi(blok, i + 1) ? dipnotIsaretiBitisi(blok, i + 1)->bas - 1 : i - 1;
    for (; i >= bas; --i)
        if (cumleBitirir(m, i))
            return sonEkleriYut(m, blok, i + 1);
    return bas;
}

QString sozcukleriKirp(QString metin)
{
    static const QRegularExpression isaret(uR"(\[\d+\])"_s);
    metin.remove(isaret);
    return metin.simplified();
}

// 6 kelimeyi ya da 40 karakteri aşmayan en uzun önek (en az bir kelime).
QString alinti(const QString& ham)
{
    const QStringList kelimeler = sozcukleriKirp(ham).split(u' ', Qt::SkipEmptyParts);
    QStringList secilen;
    int uzunluk = 0;
    for (const QString& k : kelimeler) {
        const int yeni = uzunluk + (secilen.isEmpty() ? 0 : 1) + int(k.size());
        if (secilen.size() >= 6 || (!secilen.isEmpty() && yeni > 40))
            break;
        secilen << k;
        uzunluk = yeni;
    }
    return secilen.join(u' ');
}

// --- Bölüm başlığı aralığı ---------------------------------------------------------------------------------

QString trKucuk(QString s)
{
    s.replace(u'İ', u'i').replace(u'I', u'ı');
    return s.toLower();
}

// "Birinci", "Yirmi Beşinci", "Otuz Üçüncü" gibi sıra sayısı sözcükleri; tanınmazsa boş.
std::optional<int> sozcukSayisi(const QString& s)
{
    static const QHash<QString, int> sozluk = {
        {u"birinci"_s, 1}, {u"ikinci"_s, 2}, {u"üçüncü"_s, 3}, {u"dördüncü"_s, 4}, {u"beşinci"_s, 5},
        {u"altıncı"_s, 6}, {u"yedinci"_s, 7}, {u"sekizinci"_s, 8}, {u"dokuzuncu"_s, 9}, {u"onuncu"_s, 10},
        {u"yirminci"_s, 20}, {u"otuzuncu"_s, 30}, {u"kırkıncı"_s, 40}, {u"ellinci"_s, 50}, {u"altmışıncı"_s, 60},
        {u"yetmişinci"_s, 70}, {u"sekseninci"_s, 80}, {u"doksanıncı"_s, 90}, {u"yüzüncü"_s, 100},
        {u"on"_s, -10}, {u"yirmi"_s, -20}, {u"otuz"_s, -30}, {u"kırk"_s, -40}, {u"elli"_s, -50},
        {u"altmış"_s, -60}, {u"yetmiş"_s, -70}, {u"seksen"_s, -80}, {u"doksan"_s, -90}, {u"yüz"_s, -100}};
    const QStringList k = trKucuk(s).split(u' ', Qt::SkipEmptyParts);
    if (k.isEmpty())
        return std::nullopt;
    int toplam = 0;
    for (qsizetype i = 0; i < k.size(); ++i) {
        const auto it = sozluk.constFind(k[i]);
        if (it == sozluk.constEnd())
            return std::nullopt;
        const bool son = i == k.size() - 1;
        if (son != (it.value() > 0))   // yalnız sonuncu sözcük sıra eki alır
            return std::nullopt;
        toplam += std::abs(it.value());
    }
    return toplam;
}

struct BolumAdi {
    std::optional<int> sayi;   // baştaki sıra sayısı (rakamla ya da sözcükle)
    QString onek;              // sayı olmayan ilk kısım (sayı varsa boş)
    QString sonek;             // ortak sonek adayı: "Söz"
};

BolumAdi adiAyir(const QString& baslik)
{
    BolumAdi a;
    const QString b = baslik.simplified();
    static const QRegularExpression rakam(uR"(^(\d+)\.?(?:\s+(.*))?$)"_s);
    if (const auto m = rakam.match(b); m.hasMatch()) {
        a.sayi = m.captured(1).toInt();
        a.sonek = m.captured(2);
        return a;
    }
    const QStringList k = b.split(u' ', Qt::SkipEmptyParts);
    for (qsizetype n = k.size() - 1; n >= 1; --n) {   // en az bir sözcük sonek kalır
        if (const auto s = sozcukSayisi(k.mid(0, n).join(u' '))) {
            a.sayi = *s;
            a.sonek = k.mid(n).join(u' ');
            return a;
        }
    }
    a.onek = b;
    return a;
}

QString ortakSonek(const QString& a, const QString& b)
{
    const QStringList x = a.split(u' ', Qt::SkipEmptyParts), y = b.split(u' ', Qt::SkipEmptyParts);
    qsizetype n = 0;
    while (n < x.size() - 1 && n < y.size() - 1 && x[x.size() - 1 - n] == y[y.size() - 1 - n])
        ++n;   // her iki başlıkta da en az bir sözcük baş kalır
    return x.mid(x.size() - n).join(u' ');
}

} // namespace

QString bolumAraligi(const QList<kelam::Bolum>& bolumler, int ilk, int son)
{
    const QString a = bolumler[ilk].baslik.simplified(), b = bolumler[son].baslik.simplified();
    const BolumAdi x = adiAyir(a), y = adiAyir(b);
    if (ilk == son) {
        if (x.sayi)
            return QStringLiteral("%1.%2").arg(*x.sayi).arg(x.sonek.isEmpty() ? QString() : u' ' + x.sonek);
        return a;
    }
    if (x.sayi && y.sayi && x.sonek == y.sonek)
        return QStringLiteral("%1.–%2.%3").arg(*x.sayi).arg(*y.sayi).arg(x.sonek.isEmpty() ? QString() : u' ' + x.sonek);
    const QString ek = ortakSonek(a, b);
    if (!ek.isEmpty()) {
        const QString a2 = a.left(a.size() - ek.size()).trimmed(), b2 = b.left(b.size() - ek.size()).trimmed();
        return a2 + u" – "_s + b2 + u' ' + ek;
    }
    return a + u" – "_s + b;
}

namespace {

// --- Konumlar ------------------------------------------------------------------------------------------------

struct Konum {
    int bolum = 0, ofset = 0;
    auto operator<=>(const Konum&) const = default;
};

std::optional<int> sayfaNosu(const Bolum& bolum, int ofset)
{
    // ofset'i kapsayan son sayfa (başlangıcı ofset'ten büyük olmayan).
    const Sayfa* secilen = nullptr;
    int enBas = -1;
    for (const Sayfa& s : bolum.sayfalar) {
        int bas = INT_MAX;
        for (const Blok& b : s.bloklar)
            if (!bosBlok(b)) bas = std::min(bas, b.bas());
        for (const Blok& b : s.dipnotlar)
            if (!bosBlok(b)) bas = std::min(bas, b.bas());
        if (bas == INT_MAX)
            continue;
        if (bas <= ofset && bas >= enBas) {
            secilen = &s;
            enBas = bas;
        }
    }
    if (!secilen && !bolum.sayfalar.isEmpty())
        secilen = &bolum.sayfalar.first();
    if (secilen && secilen->no && *secilen->no > 0)
        return secilen->no;
    return std::nullopt;
}

} // namespace

int cumleSonu(const Bolum& bolum, int ofset)
{
    const QString& m = bolum.metin;
    ofset = std::clamp(ofset, 0, int(m.size()));
    const BlokYeri y = blokBul(bolum, ofset);
    if (!y.blok)
        return ofset;
    if (y.dipnot)
        return dipnottanBloguSonu(bolum, y);
    const Blok& b = *y.blok;
    // Seçim bir cümlenin tam sonunda bitiyorsa (bitirici, kapanışlar ve boşluklardan önce) yerinde kalır.
    int p = ofset;
    while (p > b.bas()) {
        if (const kelam::Parca* d = dipnotIsaretiBitisi(b, p))
            p = d->bas;
        else if (kapatici(m[p - 1]) || m[p - 1].isSpace())
            --p;
        else
            break;
    }
    if (p > b.bas() && cumleBitirir(m, p - 1))
        return std::max(ofset, sonEkleriYut(m, b, p));   // eklere bitiricinin hemen sonrasından bakılır
    for (int i = ofset; i < std::min(b.son(), int(m.size())); ++i)
        if (cumleBitirir(m, i))
            return sonEkleriYut(m, b, i + 1);
    return b.son();
}

std::optional<std::pair<int, int>> sayfaNotuAraligi(const Bolum& bolum, int ekranBas, int ekranSon)
{
    const QString& m = bolum.metin;
    ekranBas = std::clamp(ekranBas, 0, int(m.size()));
    ekranSon = std::clamp(ekranSon, ekranBas, int(m.size()));
    // [bas, son) uçlarındaki boşluksuz; harf ya da rakam yoksa (süs, tek başına noktalama) boş.
    const auto yazi = [&m](int bas, int son) -> std::optional<std::pair<int, int>> {
        while (bas < son && m[bas].isSpace())
            ++bas;
        while (son > bas && m[son - 1].isSpace())
            --son;
        const auto harf = [](QChar c) { return c.isLetterOrNumber(); };
        if (std::none_of(m.cbegin() + bas, m.cbegin() + son, harf))
            return std::nullopt;
        return std::pair{bas, son};
    };
    std::optional<std::pair<int, int>> cumle, gorunen;
    for (const Sayfa& s : bolum.sayfalar)
        for (const Blok& b : s.bloklar) {
            if (bosBlok(b))
                continue;
            const int bas = std::max(ekranBas, b.bas()), son = std::min(ekranSon, b.son());
            if (bas >= son)
                continue;
            if (const auto y = yazi(bas, son))
                gorunen = y;
            for (int i = son - 1; i >= bas; --i) {
                if (!cumleBitirir(m, i))
                    continue;
                if (const auto c = yazi(std::max(bas, cumleBasi(m, b, i + 1)), std::min(son, sonEkleriYut(m, b, i + 1)))) {
                    cumle = c;
                    break;
                }
            }
        }
    return cumle ? cumle : gorunen;
}

NotSayfasi notSayfasi(const Bolum& bolum, int ofset)
{
    const int uzunluk = int(bolum.metin.size());
    ofset = std::clamp(ofset, 0, uzunluk);
    NotSayfasi s{0, uzunluk};
    std::optional<int> no;      // içinde bulunulan sayfanın numarası
    int parcaBasi = 0, oncekiSon = 0;
    bool ilk = true;
    const auto numara = [](const Sayfa& y) { return y.no && *y.no > 0 ? y.no : std::nullopt; };
    for (const Sayfa& y : bolum.sayfalar)
        for (const Blok& b : y.bloklar) {
            if (bosBlok(b))
                continue;
            const bool sinir = !ilk && (numara(y) != no || (!no && oncekiSon - parcaBasi >= NUMARASIZ_SAYFA_BOYU));
            if (sinir) {
                if (ofset < b.bas())
                    return {s.bas, b.bas()};
                s.bas = parcaBasi = b.bas();
            }
            ilk = false;
            no = numara(y);
            oncekiSon = b.son();
        }
    return s;
}

NotSayfasi notSayfasi(const Bolum& bolum, const Isaret& i)
{
    if (!vurgusuz(i))
        return notSayfasi(bolum, i.bas);
    // Nokta, bittiği cümlenin sonudur (dışlayan uç): sayfanın tam sonunda biten cümle o sayfanındır.
    return notSayfasi(bolum, std::max(0, cumleSonu(bolum, i.son) - 1));
}

int vurguRenkYuvasi(const Bolum& bolum, const QList<Isaret>& bolumIsaretleri, int bas)
{
    const NotSayfasi sayfa = notSayfasi(bolum, bas);
    QList<Isaret> sayfadakiler;
    for (const Isaret& i : bolumIsaretleri)
        if (notSayfasi(bolum, i.bas) == sayfa)
            sayfadakiler << i;
    return siradakiRenkYuvasi(sayfadakiler);
}

NotNoktasi notNoktasi(const Isaret& isaret, const Bolum& bolum)
{
    return {isaret.anahtar, isaret.bolum, cumleSonu(bolum, isaret.son)};
}

QList<VurguAraligi> KitapSayfasiPlani::vurgularYenidenEskiye(int bolum) const
{
    QList<VurguAraligi> sonuc;
    for (const Isaret& i : vurguIsaretleri) {
        if (i.bolum != bolum || i.bas < 0 || i.son <= i.bas)
            continue;
        const bool altCizgi = i.tur == TUR_ALT_CIZGI;
        sonuc << VurguAraligi{i.bas, i.son, altCizgi ? QString() : i.renk, altCizgi};
    }
    return sonuc;
}

QList<VurguAraligi> KitapSayfasiPlani::vurgular(int bolum) const
{
    QList<VurguAraligi> sonuc = vurgularYenidenEskiye(bolum);
    std::stable_sort(sonuc.begin(), sonuc.end(), [](const VurguAraligi& a, const VurguAraligi& b) { return a.bas < b.bas; });
    return sonuc;
}

QString planMetni(const PlanBolumu& p, const QList<Bolum>& bolumler)
{
    if (p.tur != PlanBolumu::Metin)
        return {};
    QString s;
    for (int b = p.basBolum; b <= p.sonBolum && b < bolumler.size(); ++b) {
        const QString& m = bolumler[b].metin;
        const int bas = b == p.basBolum ? p.basOfset : 0;
        const int son = b == p.sonBolum ? p.sonOfset : int(m.size());
        if (son > bas)
            s += m.mid(bas, son - bas);
    }
    return s;
}

namespace {

struct Kesit {
    QStringList notlar;
    QString alintiKaynagi;   // sayfadaki ilk seçili metin; yoksa ilk notun cümlesi
    int ilkNokta = 0;        // ilk notun noktası (sayfanın bölümünde)
};

// Kitap boyunca sabit kesim noktaları: her ~TOGGLE_BLOK_SINIRI blokta (gövde + dipnot blokları, sayfa ayraçları)
// bir gövde bloğunun başı. Yalnız kitaba bağlıdır.
QList<Konum> kesimNoktalari(const QList<Bolum>& bolumler)
{
    QList<Konum> l;
    int sayac = 0, son = 0;
    for (int b = 0; b < bolumler.size(); ++b)
        for (const Sayfa& s : bolumler[b].sayfalar) {
            for (const Blok& bl : s.bloklar) {
                if (bosBlok(bl))
                    continue;
                if (sayac - son >= TOGGLE_BLOK_SINIRI) {
                    l << Konum{b, bl.bas()};
                    son = sayac;
                }
                ++sayac;
            }
            for (const Blok& bl : s.dipnotlar)
                sayac += !bosBlok(bl);
            sayac += s.no.has_value();
        }
    return l;
}

PlanBolumu metinBolumu(const QList<Bolum>& bolumler, Konum bas, Konum son, const Kesit* kesit, bool devam = false)
{
    PlanBolumu p;
    p.tur = PlanBolumu::Metin;
    // Bölüm sonunda biten/başlayan konumları komşu bölüme kaydır (başlık aralığı ve sayfa için).
    Konum b = bas, s = son;
    if (b.bolum < s.bolum && b.ofset >= bolumler[b.bolum].metin.size())
        b = {b.bolum + 1, 0};
    if (s.bolum > b.bolum && s.ofset == 0)
        s = {s.bolum - 1, int(bolumler[s.bolum - 1].metin.size())};
    p.basBolum = bas.bolum; p.basOfset = bas.ofset;
    p.sonBolum = son.bolum; p.sonOfset = son.ofset;
    if (kesit)
        p.notlar = kesit->notlar;

    QString baslik = bolumAraligi(bolumler, b.bolum, s.bolum);
    if (devam)
        baslik += u" (devam)"_s;
    const auto no1 = sayfaNosu(bolumler[b.bolum], b.ofset);
    const auto no2 = sayfaNosu(bolumler[s.bolum], std::max(0, s.ofset - 1));
    if (no1 && no2)
        baslik += *no1 == *no2 ? QStringLiteral(" · s.%1").arg(*no1) : QStringLiteral(" · s.%1–%2").arg(*no1).arg(*no2);
    else if (no1 || no2)
        baslik += QStringLiteral(" · s.%1").arg(no1 ? *no1 : *no2);
    if (kesit) {
        QString kaynak = kesit->alintiKaynagi;
        if (sozcukleriKirp(kaynak).isEmpty()) {
            const Bolum& bl = bolumler[son.bolum];
            const BlokYeri y = blokBul(bl, kesit->ilkNokta);
            const int cb = y.blok ? cumleBasi(bl.metin, *y.blok, kesit->ilkNokta) : 0;
            kaynak = bl.metin.mid(cb, std::max(0, kesit->ilkNokta - cb));
        }
        if (const QString q = alinti(kaynak); !q.isEmpty())
            baslik += u" · "_s + kesilmisAlinti(q);
    }
    p.baslik = baslik;
    return p;
}

} // namespace

QString kesilmisAlinti(const QString& soz)
{
    static const QString atilan = u".,;:…–—- "_s;
    qsizetype n = soz.size();
    while (n > 0 && atilan.contains(soz[n - 1]))
        --n;
    return u'“' + (n > 0 ? soz.left(n) : soz) + u"…”"_s;
}

KitapSayfasiPlani planla(const KitapBilgisi& kitap, const QList<Bolum>& bolumler, const QSet<int>& okunan,
                         const QList<Isaret>& isaretler, const QList<YerImi>& yerImleri)
{
    KitapSayfasiPlani plan;
    const int n = int(bolumler.size());

    // Not taşıyan ya da bölüm notu olan işaretler, sayfanın not sırasıyla (notSirasindaOnce, §7.10): vurgusuzlar oluşturma
    // sırasıyla, sonra vurgu notları metindeki yerine göre. Sayfalara ayırmak bu sırayı korur.
    struct Aday { const Isaret* isaret; bool vurgu; };
    QList<Aday> adaylar;
    QSet<int> okunmus;
    for (int b : okunan)
        if (b >= 0 && b < n)
            okunmus.insert(b);
    for (const Isaret& i : isaretler) {
        if (i.kitap != kitap.kimlik || i.bolum < 0 || i.bolum >= n)
            continue;
        if (i.tur == TUR_VURGU || i.tur == TUR_ALT_CIZGI)
            plan.vurguIsaretleri << i;
        if (!(i.notlu() || i.tur == TUR_BOLUM))
            continue;
        adaylar.append({&i, !vurgusuz(i)});
        okunmus.insert(i.bolum);   // not alınan bölüm okunmuştur: not sayfadan düşmez
    }
    std::stable_sort(adaylar.begin(), adaylar.end(),
                     [](const Aday& a, const Aday& b) { return notSirasindaOnce(*a.isaret, *b.isaret); });
    QMap<Konum, Kesit> kesitler;   // sayfanın sonu → notları
    for (const Aday& a : adaylar) {
        const Bolum& b = bolumler[a.isaret->bolum];
        Kesit& k = kesitler[Konum{a.isaret->bolum, notSayfasi(b, *a.isaret).son}];
        if (k.notlar.isEmpty())
            k.ilkNokta = cumleSonu(b, a.isaret->son);
        if (sozcukleriKirp(k.alintiKaynagi).isEmpty())
            k.alintiKaynagi = a.isaret->secili;
        k.notlar << a.isaret->anahtar;
    }

    // [a, z) aralığı kesim noktalarında parçalanır; notlar (kesit) son parçada.
    const QList<Konum> kesimler = kesimNoktalari(bolumler);
    auto metinEkle = [&](Konum a, Konum z, const Kesit* kesit) {
        Konum bas = a;
        bool devam = false;
        for (const Konum& g : kesimler) {
            if (g <= bas || g >= z)
                continue;
            plan.bolumler << metinBolumu(bolumler, bas, g, nullptr, devam);
            bas = g;
            devam = true;
        }
        plan.bolumler << metinBolumu(bolumler, bas, z, kesit, devam);
    };

    QList<int> sirali(okunmus.begin(), okunmus.end());
    std::sort(sirali.begin(), sirali.end());
    int onceki = -1;   // bir önceki okunan bölüm
    qsizetype i = 0;
    while (i < sirali.size()) {
        const int basB = sirali[i];
        // Okunmayan aralık (başta ya da iki okunan koşu arasında).
        if (basB - onceki > 1) {
            PlanBolumu o;
            o.tur = PlanBolumu::Okunmadi;
            o.basBolum = onceki + 1; o.basOfset = 0;
            o.sonBolum = basB - 1; o.sonOfset = int(bolumler[basB - 1].metin.size());
            o.baslik = bolumAraligi(bolumler, o.basBolum, o.sonBolum) + u" okunmadı"_s;
            plan.bolumler << o;
        }
        qsizetype j = i;
        while (j + 1 < sirali.size() && sirali[j + 1] == sirali[j] + 1)
            ++j;
        const int sonB = sirali[j];
        Konum imlec{basB, 0};
        const Konum kosuSonu{sonB, int(bolumler[sonB].metin.size())};
        for (auto it = kesitler.constBegin(); it != kesitler.constEnd(); ++it) {
            if (it.key().bolum < basB || it.key().bolum > sonB)
                continue;
            const Konum yer = it.key();
            if (yer > imlec) {
                metinEkle(imlec, yer, &*it);
                imlec = yer;
            } else if (!plan.bolumler.isEmpty() && plan.bolumler.last().tur == PlanBolumu::Metin
                       && plan.bolumler.last().basBolum >= basB) {
                plan.bolumler.last().notlar << it->notlar;   // boş parça: notlar öncekine eklenir, kaybolmaz
            } else {
                plan.bolumler << metinBolumu(bolumler, imlec, yer, &*it);
            }
        }
        if (kosuSonu > imlec)
            metinEkle(imlec, kosuSonu, nullptr);
        onceki = sonB;
        i = j + 1;
    }

    for (const YerImi& y : yerImleri)
        if (y.kitap == kitap.kimlik)
            plan.yerImleri << y;
    std::stable_sort(plan.yerImleri.begin(), plan.yerImleri.end(), [](const YerImi& a, const YerImi& b) {
        return std::pair(a.bolum, a.karakter().value_or(0)) < std::pair(b.bolum, b.karakter().value_or(0));
    });
    return plan;
}

} // namespace kelam::anytype
