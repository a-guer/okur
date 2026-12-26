#include "arayuz/BolumHtml.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/CizimDugumleri.h"
#include "arayuz/Tema.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QFont>
#include <QFontMetricsF>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

// Tabloda metin hücrelerdedir (paket v2): bütün akışlar.
bool bosMu(const Blok& b)
{
    return !b.parcaBul([](const Parca& p) { return p.tur != ParcaTuru::SatirSonu && !p.metin.trimmed().isEmpty(); });
}

// Bölümün dolu blokları metin sırasıyla (her basılı sayfada gövde, sonra dipnotlar).
template <typename F>
void herBlok(const Bolum& bolum, F&& f)
{
    for (const Sayfa& s : bolum.sayfalar)
        for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
            for (const Blok& b : *l)
                if (!bosMu(b))
                    f(b);
}

// `renk`in `zemin` üstünde `alfa` opaklıktaki görünüşü (rich text'te yarı saydam yazı bazı motorlarda çizilmiyor).
QColor karistir(const QColor& renk, const QColor& zemin, double alfa)
{
    const auto k = [alfa](int a, int b) { return int(std::lround(a * alfa + b * (1 - alfa))); };
    return QColor(k(renk.red(), zemin.red()), k(renk.green(), zemin.green()), k(renk.blue(), zemin.blue()));
}

struct BlokBicimi {
    qreal boy = 16;
    QColor renk;
    QString hiza = u"left"_s;
    bool kalin = false, egik = false, mushaf = false;
    qreal satir = 1.6;   // boy'un katı
    int ust = 0, alt = 0, sol = 0;
};

class Uretici {
public:
    Uretici(const Bolum& b, int bas, int son, const QList<anytype::VurguAraligi>& v, const BolumHtml::Ayar& a)
        : bolum_(b), bas_(std::max(0, bas)), son_(std::min(son, int(b.metin.size()))), vurgular_(v), a_(a),
          renkli_(a.bicim == Bicim::Risale || a.bicim == Bicim::Pirlanta)
    {
        for (const anytype::VurguAraligi& r : v)
            for (const int s : {r.bas, r.son})
                sinirlar_ << s;
        std::sort(sinirlar_.begin(), sinirlar_.end());
    }

    QString kur()
    {
        bool ilk = true;
        const Blok* onceki = nullptr;
        herBlok(bolum_, [&](const Blok& b) {
            if (b.bas() < son_ && b.son() > bas_) {
                blokEkle(b, onceki, ilk);
                ilk = false;
            }
            onceki = &b;
        });
        return html_;
    }

private:
    BlokBicimi bicim(const Blok& b, const Blok* onceki) const
    {
        const qreal P = a_.punto;
        const qreal D = std::max(13.0, std::round(0.82 * P));
        const bool pirlanta = a_.bicim == Bicim::Pirlanta;
        BlokBicimi s;
        s.boy = P;
        s.satir = a_.satir;
        s.renk = a_.govde;
        s.alt = int(std::lround(0.6 * P));
        switch (b.tur) {
        case BlokTuru::Baslik: {
            const bool bolumun = !onceki && (b.derinlik == 0 || katliAnahtar(duz(b)) == katliAnahtar(bolum_.baslik));
            s.kalin = true;
            s.boy = std::lround((bolumun ? 1.25 : b.derinlik <= 1 ? 1.12 : 1.0) * P);
            s.satir = 1.3;
            s.renk = bolumun ? a_.murekkep : a_.govde;
            s.ust = onceki ? int(std::lround(0.5 * P)) : 0;
            break;
        }
        case BlokTuru::Arapca:
            s.mushaf = true;
            s.boy = std::lround((pirlanta ? 1.5 : 1.3) * P);
            s.satir = 1.8;
            s.renk = renkli_ ? a_.vurgulu : a_.govde;
            s.hiza = pirlanta || !renkli_ ? u"right"_s : u"center"_s;
            break;
        case BlokTuru::Farsca:
            s.mushaf = true;
            s.boy = std::lround(1.3 * P);
            s.satir = 1.9;
            s.hiza = u"right"_s;
            break;
        case BlokTuru::Siir:
            s.egik = true;
            s.sol = int(P);
            break;
        case BlokTuru::Imza:
            s.boy = D;
            s.egik = true;
            s.hiza = u"right"_s;
            s.renk = karistir(a_.govde, a_.zemin, 0.8);
            break;
        case BlokTuru::Kaynakca:
        case BlokTuru::Dipnot:
            s.boy = D;
            s.renk = karistir(a_.govde, a_.zemin, 0.86);
            break;
        case BlokTuru::Paragraf:
        case BlokTuru::Liste:
        // Eklenen kitabın (paket v2) resim, tablo ve sayfa işareti blokları: düz paragraf gibi (resim ve sayfa işaretinin
        // metni yok, herBlok atlar).
        case BlokTuru::Resim:
        case BlokTuru::Tablo:
        case BlokTuru::SayfaIsareti:
            if (b.hiza == Hiza::Orta)
                s.hiza = u"center"_s;
            else if (b.hiza == Hiza::Sag)
                s.hiza = u"right"_s;
            break;
        }
        return s;
    }

    static QString duz(const Blok& b)
    {
        QString t;
        b.herAkis([&](const QList<Parca>& akis) {
            for (const Parca& p : akis)
                if (p.tur != ParcaTuru::DipnotIsareti)
                    t += p.tur == ParcaTuru::SatirSonu ? u" "_s : p.metin;
        });
        return t;
    }

    // `satir` × boy yüksekliğinin, yazının kendi satır yüksekliğine oranı (CSS yüzdesi Qt'de ona göredir).
    static int satirYuzdesi(const QString& aile, qreal boy, qreal satir)
    {
        QFont f(aile);
        f.setPixelSize(int(boy));
        const QFontMetricsF m(f);
        return int(std::lround(100 * std::max(1.0, satir * boy / std::max(1.0, m.ascent() + m.descent()))));
    }

    void blokEkle(const Blok& b, const Blok* onceki, bool ilk)
    {
        if (b.tablo) {
            tabloEkle(b, onceki, ilk);
            return;
        }
        const BlokBicimi s = bicim(b, onceki);
        paragrafAc(s, ilk);
        for (const Parca& p : b.parcalar)
            parcaEkle(p, s);
        html_ += u"</p>\n"_s;
    }

    // Eklenen kitabın tablosu (birleşme kitap-k5 → anytype): her satır bir paragraf, hücreler okuma sırasıyla, aralarında
    // geniş boşluk (harf sayılmaz: metinYeri bozulmaz); başlık hücresi kalın. Aralığa düşmeyen satır yazılmaz.
    void tabloEkle(const Blok& b, const Blok* onceki, bool ilk)
    {
        const BlokBicimi s = bicim(b, onceki);
        const auto aralikta = [&](const TabloHucresi& h) {
            return std::any_of(h.parcalar.cbegin(), h.parcalar.cend(), [&](const Parca& p) {
                return p.tur != ParcaTuru::SatirSonu && std::max(p.bas, bas_) < std::min(p.son(), son_);
            });
        };
        for (const TabloSatiri& satir : b.tablo->satirlar) {
            if (std::none_of(satir.hucreler.cbegin(), satir.hucreler.cend(), aralikta))
                continue;
            paragrafAc(s, ilk);
            ilk = false;
            bool ilkHucre = true;
            for (const TabloHucresi& h : satir.hucreler) {
                if (!aralikta(h))
                    continue;
                if (!ilkHucre)
                    html_ += u"\u2003\u2003"_s;
                ilkHucre = false;
                html_ += h.baslik ? u"<b>"_s : QString();
                for (const Parca& p : h.parcalar)
                    parcaEkle(p, s);
                html_ += h.baslik ? u"</b>"_s : QString();
            }
            html_ += u"</p>\n"_s;
        }
    }

    void paragrafAc(const BlokBicimi& s, bool ilk)
    {
        const QString aile = s.mushaf ? YaziTipleri::arapcaAilesi() : a_.govdeAilesi;
        html_ += u"<p%1 style=\"margin:%2px 0px %3px %4px; line-height:%5%; text-align:%6; font-family:'%7'; font-size:%8px; "
                 "color:%9;%10%11\">"_s
                     .arg(s.mushaf ? u" dir=\"rtl\""_s : u" dir=\"ltr\""_s)
                     .arg(ilk ? 0 : s.ust)
                     .arg(s.alt)
                     .arg(s.sol)
                     .arg(satirYuzdesi(aile, s.boy, s.satir))
                     // dir="rtl" iken Qt "left"i satırın başı (sağ) sayar.
                     .arg(s.mushaf && s.hiza == u"right"_s ? u"left"_s : s.hiza, aile)
                     .arg(int(s.boy))
                     .arg(s.renk.name(), s.kalin ? u" font-weight:700;"_s : QString(), s.egik ? u" font-style:italic;"_s : QString());
    }

    void parcaEkle(const Parca& p, const BlokBicimi& s)
    {
        if (p.tur == ParcaTuru::SatirSonu) {
            if (p.bas > bas_ && p.bas < son_)
                html_ += u"<br/>"_s;
            return;
        }
        const int a = std::max(p.bas, bas_), z = std::min(p.son(), son_);
        if (a >= z)
            return;
        if (p.tur == ParcaTuru::DipnotIsareti && !p.numara) {
            hapEkle(p, a, z);
            return;
        }
        QString stil;
        if (p.kalin && !s.kalin)
            stil += u"font-weight:700;"_s;
        if (p.egik && !s.egik && !s.mushaf) {
            stil += u"font-style:italic;"_s;
            if (renkli_)
                stil += u"color:%1;"_s.arg(a_.vurgulu.name());
        }
        if (p.numara)
            stil = u"font-weight:700; color:%1;"_s.arg(a_.vurgu.name());
        // Parça vurgu sınırlarında ve Arapça/Latin geçişlerinde bölünür.
        QString ic;
        for (int i = a; i < z;) {
            int j = z;
            for (auto k = std::upper_bound(sinirlar_.cbegin(), sinirlar_.cend(), i); k != sinirlar_.cend() && *k < j; ++k)
                j = *k;
            const bool ar = !s.mushaf && arapcaBurada(p, i);
            if (!s.mushaf && p.tur != ParcaTuru::Arapca) {
                int k = i + 1;
                while (k < j && arapcaBurada(p, k) == ar)
                    ++k;
                j = k;
            }
            QString st = zemin(i);
            if (ar) {
                st += u"font-family:'%1'; font-size:%2px; font-weight:400; font-style:normal;"_s.arg(YaziTipleri::arapcaAilesi())
                          .arg(int(std::lround(1.3 * s.boy)));
                if (renkli_)
                    st += u"color:%1;"_s.arg(a_.vurgulu.name());
            }
            const QString yazi = bolum_.metin.mid(i, j - i).toHtmlEscaped();
            ic += st.isEmpty() ? yazi : u"<span style=\"%1\">%2</span>"_s.arg(st, yazi);
            i = j;
        }
        if (!stil.isEmpty())
            ic = u"<span style=\"%1\">%2</span>"_s.arg(stil, ic);
        if (!p.anlam.isEmpty()) {
            const QString renk = p.egik && renkli_ && !s.egik ? a_.vurgulu.name() : s.renk.name();
            ic = u"<a href=\"kelime:%1\" style=\"color:%2; text-decoration:none;\">%3</a>"_s
                     .arg(katliAnahtar(p.metin).toHtmlEscaped(), renk, ic);
        }
        html_ += ic;
    }

    // Arapça harf ya da iki Arapça harf arasındaki boşluk/hareke (koşu bölünmesin: sözler ters sıraya düşerdi).
    bool arapcaBurada(const Parca& p, int i) const
    {
        if (p.tur == ParcaTuru::Arapca || arapcaKarakteri(bolum_.metin[i]))
            return true;
        const auto gecirir = [](QChar c) { return c == u' ' || c.isMark() || c.unicode() == 0x200C || c.unicode() == 0x200D; };
        if (!gecirir(bolum_.metin[i]))
            return false;
        int k = i, m = i;
        while (k > p.bas && gecirir(bolum_.metin[k]))
            --k;
        while (m + 1 < p.son() && gecirir(bolum_.metin[m]))
            ++m;
        return arapcaKarakteri(bolum_.metin[k]) && arapcaKarakteri(bolum_.metin[m]);
    }

    // Dipnot işareti: üst simge rakam, sayfadaki hapın yazısı (hapMetni: "[12]" → "12"); geri kalanı (ayraç, nokta,
    // boşluk) yer tutar (hapın iç boşluğu) ama görünmez. Yazısı boş kalan işaret sayfada çizilmez: burada da hap olmaz.
    void hapEkle(const Parca& p, int a, int z)
    {
        if (hapMetni(p.metin).isEmpty()) {
            html_ += bolum_.metin.mid(a, z - a).toHtmlEscaped();
            return;
        }
        // Qt üst simgeyi yazılan boyun 2/3'ünde çizer.
        const int boy = int(std::lround(1.5 * std::max(11.0, 0.63 * a_.punto)));
        QString ic;
        for (int i = a; i < z; ++i) {
            const QChar c = bolum_.metin[i];
            if (hapMetni(QString(c)).isEmpty())
                ic += u"<span style=\"color:transparent; font-size:%1px;\">%2</span>"_s.arg(boy).arg(QString(c).toHtmlEscaped());
            else
                ic += QString(c).toHtmlEscaped();
        }
        html_ += u"<a href=\"dipnot:%1\" style=\"color:%2; text-decoration:none; font-family:'%3'; font-weight:700; font-size:%4px; "
                 "font-style:normal; vertical-align:super;\">%5</a>"_s
                     .arg(p.bas)
                     .arg(a_.vurgu.name(), a_.arayuzAilesi)
                     .arg(boy)
                     .arg(ic);
    }

    // `i`deki vurguların zemini, sayfadaki dolguyla aynı kural (cizim::vurguDolgusu): yazı okunur kalır, koyu kâğıtta renk
    // doygunlaşır, üst üste binenlerde en yeni üstte (vurgular_ yeniden eskiye). Rich text'te opak: kâğıtla karışık.
    QString zemin(int i) const
    {
        QString st;
        QList<QColor> renkler;   // eskiden yeniye
        bool altiCizili = false;
        for (auto v = vurgular_.crbegin(); v != vurgular_.crend(); ++v) {
            if (i < v->bas || i >= v->son)
                continue;
            if (v->altiCizili)
                altiCizili = true;
            else if (!v->renk.isEmpty())
                if (const QColor r = renkCoz(v->renk, a_.koyu); r.alpha() > 0)
                    renkler << r;
        }
        if (altiCizili)
            st += u"text-decoration:underline;"_s;
        if (!renkler.isEmpty())
            st += u"background-color:%1;"_s.arg(
                cizim::ustune(cizim::vurguDolgusu(renkler, a_.zemin, {a_.govde, a_.vurgulu}, a_.koyu), a_.zemin).name());
        return st;
    }

    const Bolum& bolum_;
    int bas_, son_;
    const QList<anytype::VurguAraligi>& vurgular_;
    const BolumHtml::Ayar& a_;
    bool renkli_;
    QList<int> sinirlar_;
    QString html_;
};

} // namespace

BolumHtml::Ayar BolumHtml::gecerliAyar(Bicim bicim)
{
    Ayarlar* ayar = Ayarlar::ornek();
    const OkuyucuPaleti p = OkuyucuPaleti::al(Tema::ornek()->okumaTemasi(), bicim == Bicim::Risale);
    Ayar a;
    a.bicim = bicim;
    a.punto = std::clamp(int(std::lround(0.8 * ayar->punto())), 14, 20);
    a.satir = std::clamp(ayar->satir() * 0.9, 1.4, 1.8);
    a.govdeAilesi = Tema::ornek()->govdeAilesi();
    a.arayuzAilesi = YaziTipleri::arayuzAilesi();
    a.zemin = p.yuzey;
    a.murekkep = p.murekkep;
    a.govde = p.govde;
    a.vurgu = p.vurgu;
    a.vurgulu = p.vurgulu;
    a.koyu = Tema::ornek()->okumaKoyu();
    return a;
}

QString BolumHtml::uret(const Bolum& bolum, int bas, int son, const QList<anytype::VurguAraligi>& vurgular)
{
    return uret(bolum, bas, son, vurgular, gecerliAyar(Bicim::Risale));
}

QString BolumHtml::uret(const Bolum& bolum, int bas, int son, const QList<anytype::VurguAraligi>& vurgular, const Ayar& ayar)
{
    return Uretici(bolum, bas, son, vurgular, ayar).kur();
}

QList<std::pair<int, int>> BolumHtml::parcalar(const Bolum& bolum, int bas, int son, int enCokBlok)
{
    constexpr int ENCOK_HARF = 4000;
    QList<std::pair<int, int>> l;
    int basla = bas, sayi = 0;
    herBlok(bolum, [&](const Blok& b) {
        if (b.bas() >= son || b.son() <= bas)
            return;
        if (sayi > 0 && b.bas() > basla && (sayi >= enCokBlok || b.son() - basla > ENCOK_HARF)) {
            l << std::pair{basla, b.bas()};
            basla = b.bas();
            sayi = 0;
        }
        ++sayi;
    });
    if (sayi > 0)
        l << std::pair{basla, son};
    return l;
}

int BolumHtml::metinYeri(const Bolum& bolum, int bas, int son, int harf)
{
    son = std::min(son, int(bolum.metin.size()));
    for (int i = std::max(0, bas); i < son; ++i)
        if (!bolum.metin[i].isSpace() && harf-- == 0)
            return i;
    return son;
}

} // namespace kelam
