#include "sunum/SayfaIzleri.h"

#include "arayuz/CizimDugumleri.h"

#include <QMap>
#include <QSet>

#include <algorithm>
#include <climits>
#include <cmath>

namespace kelam::sunum {
namespace {

using Tur = KisiIsareti::Tur;

constexpr qreal SERIT = CIZGI_KALINLIGI + 1;
constexpr int EN_COK_SERIT = 3;

bool sayfada(const EkranSayfasi& s, const KisiIsareti& i)
{
    switch (i.tur) {
    case Tur::BolumNotu:
        return s.basiliSira == 0 && s.alt == 0;
    case Tur::Not:
        return i.bas > s.hamBas && i.bas <= s.hamSon;
    default:
        return i.bas < s.hamSon && i.son > s.hamBas;
    }
}

// Satır kutusu değil yazının boyu (OkuyucuDenetleyici::solmaCizimleri'ndeki ölçü): alt alta iki satırın dolguları
// birbirine değmez. serbest: çizginin altında, sonraki satırın yazısına kadar kalan boşluk.
struct Kirpilmis {
    QRectF kutu;
    qreal serbest = 0;
};
Kirpilmis yaziBoyu(QRectF r, const QList<QLineF>& cizgiler)
{
    for (const QLineF& c : cizgiler)
        if (r.top() < c.y1() && c.y1() <= r.bottom() + 1 && c.x1() < r.right() && r.left() < c.x2()) {
            const qreal pay = std::max(0.0, r.bottom() - (c.y1() - 1));
            r.adjust(0, std::max(0.0, pay - 1), 0, -pay);
            return {r, 2 * pay};
        }
    return {r, 0};
}

struct Cizgi {   // ya da parçası
    qreal bas, son;
    qsizetype iz, cizgi;   // izin kaçıncı çizgisi
    bool kesik;
};

// Bir şeritteki aynı türden çizgiler (soldan sağa). Binişmeyen olduğu gibi çizilir; binişenler dilim dilim paylaşır: her dilim
// oradan geçenlerden sırası en çok geçmiş olanındır.
QList<Cizgi> paylasim(const QList<Cizgi>& l, bool kesik)
{
    constexpr qreal KESIK_ADIM = 7, DOLU = 4 / KESIK_ADIM, DUZ_ADIM = 14;
    QList<Cizgi> sonuc;
    for (qsizetype ilk = 0, son; ilk < l.size(); ilk = son) {
        qreal bitis = l[ilk].son, enDar = l[ilk].son - l[ilk].bas;
        for (son = ilk + 1; son < l.size() && l[son].bas < bitis; ++son) {
            bitis = std::max(bitis, l[son].son);
            enDar = std::min(enDar, l[son].son - l[son].bas);
        }
        const qsizetype sayi = son - ilk;
        if (sayi == 1 && !kesik) {
            sonuc << l[ilk];
            continue;
        }
        // Dar sözde dilimler küçülür: herkese en az bir tane düşsün.
        const qreal adim = sayi == 1 ? KESIK_ADIM : std::clamp(std::floor(enDar / qreal(sayi)), 3.0, kesik ? KESIK_ADIM : DUZ_ADIM);
        const qreal boy = kesik ? std::round(adim * DOLU) : adim;
        QList<int> sonSira(sayi, -1);
        int sira = 0;
        for (qreal x = std::round(l[ilk].bas); x < std::round(bitis); ++sira) {
            // Düz çizgide dilim bittiği yerden sürer (delik kalmaz): yalnız x'ten geçenler. Kesikte aralıklar sabittir; dilimin
            // ucuna değen, oradan bütünüyle geçen varken sırasını harcamaz.
            const auto ortak = [&](qsizetype i) {
                const qreal bas = std::round(l[i].bas), uc = std::min(x + boy, std::round(l[i].son));
                return kesik ? uc - std::max(x, bas) : bas <= x ? uc - x : 0;
            };
            qsizetype sec = -1;
            for (qsizetype i = ilk; i < son; ++i) {
                if (ortak(i) <= 0)
                    continue;
                const bool tam = !kesik || ortak(i) >= boy / 2, secTam = sec >= 0 && (!kesik || ortak(sec) >= boy / 2);
                if (sec < 0 || (tam != secTam ? tam : sonSira[i - ilk] < sonSira[sec - ilk]))
                    sec = i;
            }
            if (sec >= 0) {
                sonSira[sec - ilk] = sira;
                Cizgi p = l[sec];
                p.bas = std::max(x, std::round(p.bas));
                p.son = std::min(x + boy, std::round(p.son));
                sonuc << p;
            }
            x = kesik || sec < 0 ? x + adim : sonuc.last().son;
        }
    }
    return sonuc;
}

// Bir şeritte çizilecekler; birbirini örtmezler: düz çizgi, üstündeki kesik çizginin dolu yerlerinde açılır.
QList<Cizgi> seritParcalari(const QList<Cizgi>& l)
{
    QList<Cizgi> duz, kesik;
    for (const Cizgi& c : l)
        (c.kesik ? kesik : duz) << c;
    QList<Cizgi> sonuc = paylasim(kesik, true);
    const QList<Cizgi> dolu = sonuc;
    for (Cizgi d : paylasim(duz, false)) {
        for (const Cizgi& k : dolu) {
            if (k.son <= d.bas || k.bas >= d.son)
                continue;
            if (k.bas > d.bas) {
                sonuc << d;
                sonuc.last().son = k.bas;
            }
            d.bas = k.son;
        }
        if (d.bas < d.son)
            sonuc << d;
    }
    return sonuc;
}

int satirSirasi(const EkranSayfasi& s, qreal y)
{
    const auto& l = s.satirYerleri;
    const auto i = std::partition_point(l.cbegin(), l.cend(), [y](const SatirYeri& a) { return a.alt <= y; });
    return i == l.cend() ? int(l.size()) - 1 : int(i - l.cbegin());
}

} // namespace

SayfaIzleri sayfaIzleri(const EkranSayfasi& s, const QList<KisiYerleri>& kisiler)
{
    SayfaIzleri y;
    struct Serit {
        qreal bas, son, serbest;
        qsizetype iz, cizgi;
    };
    QMap<int, QList<Serit>> seritler;   // çizginin y'si (tam piksel) → o satırdakiler
    QMap<int, QList<int>> satirlar;     // satır → orada başlayan izler
    QMap<int, int> imlecler;            // aynı yerdeki "Not al"lar yan yana
    for (const KisiYerleri& k : kisiler) {
        if (!k.yerler)
            continue;
        for (const KisiIsareti& i : k.yerler->isaretler) {
            if (!sayfada(s, i))
                continue;
            SayfaIzi iz{k.id, k.etiket, k.yuva, i, {}, {}, {}};
            int satir = -1;
            if (i.tur == Tur::BolumNotu) {
                satir = s.satirYerleri.isEmpty() ? -1 : 0;
            } else if (i.tur == Tur::Not) {
                const QList<QRectF> son = s.araliginDikdortgenleri(i.bas - 1, i.bas);
                if (son.isEmpty())
                    continue;
                const QRectF r = yaziBoyu(son.last(), s.altCizgiler(i.bas - 1, i.bas)).kutu;
                iz.kutular << QRectF(std::round(r.right()) + 1 + 3 * imlecler[i.bas]++, r.top(), IMLEC_ENI, r.height());
                satir = satirSirasi(s, son.last().center().y());
            } else {
                const QList<QRectF> hamlar = s.araliginDikdortgenleri(i.bas, i.son);
                if (hamlar.isEmpty())
                    continue;
                const QList<QLineF> cizgiler = s.altCizgiler(i.bas, i.son);
                qreal serbest = 0;
                for (const QRectF& r : hamlar) {
                    const Kirpilmis b = yaziBoyu(r, cizgiler);
                    iz.kutular << b.kutu;
                    serbest = std::max(serbest, b.serbest);
                }
                for (const QLineF& c : cizgiler) {
                    seritler[qRound(c.y1())] << Serit{c.x1(), c.x2(), serbest, y.izler.size(), iz.cizgiler.size()};
                    iz.cizgiler << c;
                }
                satir = satirSirasi(s, hamlar.first().center().y());
            }
            if (satir >= 0)
                satirlar[satir] << int(y.izler.size());
            y.izler << std::move(iz);
        }
    }

    // Çizgiler: binişenler alt alta, her biri kendinden önce gelenlerin boş bıraktığı ilk şeritte. Boş şerit kalmayınca en az
    // çizginin geçtiği şeride katılır; eşitlikte kendi türündekine (kesik ile düz birbirinin arasında daha zor seçilir).
    for (QList<Serit>& l : seritler) {
        std::stable_sort(l.begin(), l.end(), [](const Serit& a, const Serit& b) { return a.bas < b.bas; });
        QList<QList<Cizgi>> dolu;
        for (const Serit& a : std::as_const(l)) {
            const qsizetype enCok = std::clamp(int((a.serbest - 1) / SERIT), 2, EN_COK_SERIT);
            QLineF& c = y.izler[a.iz].cizgiler[a.cizgi];
            const Cizgi yeni{a.bas, a.son, a.iz, a.cizgi, !y.izler[a.iz].notlu()};
            qsizetype yer = 0;
            std::pair<int, bool> enAz{INT_MAX, true};
            for (qsizetype n = 0; n < enCok && enAz.first > 0; ++n) {
                std::pair<int, bool> bu{0, false};   // binişen çizgi sayısı, başka tür var mı
                if (n < dolu.size())
                    for (const Cizgi& o : std::as_const(dolu[n]))
                        if (o.son > a.bas) {
                            ++bu.first;
                            bu.second = bu.second || o.kesik != yeni.kesik;
                        }
                if (bu < enAz) {
                    enAz = bu;
                    yer = n;
                }
            }
            if (yer == dolu.size())
                dolu.append(QList<Cizgi>());
            dolu[yer] << yeni;
            c.translate(0, yer * SERIT);
        }
        for (const QList<Cizgi>& serit : std::as_const(dolu))
            for (const Cizgi& p : seritParcalari(serit))
                y.izler[p.iz].parcalar << QRectF(p.bas, y.izler[p.iz].cizgiler[p.cizgi].y1(), p.son - p.bas, CIZGI_KALINLIGI);
    }

    for (auto i = satirlar.cbegin(); i != satirlar.cend(); ++i) {
        SatirEtiketi e{s.satirYerleri[i.key()].ust, s.satirYerleri[i.key()].alt, i.value(), 1, false};
        std::stable_partition(e.izler.begin(), e.izler.end(), [&](int n) { return y.izler[n].notlu(); });
        QSet<QString> kisi;
        for (const int n : std::as_const(e.izler)) {
            kisi.insert(y.izler[n].kimlik);
            e.notlu = e.notlu || y.izler[n].notlu();
        }
        e.kisiSayisi = int(kisi.size());
        y.etiketler << e;
    }
    return y;
}

QList<DolguParcasi> dolgular(const SayfaIzleri& izler, const std::function<QColor(const SayfaIzi&)>& renk,
                             const QColor& zemin, const QList<QColor>& yazilar)
{
    struct Kutu {
        QRectF r;
        QColor renk;
        bool kelime;
    };
    // Aynı satırdaki kutular (üstleri aynı) kenarlarından parçalara bölünür.
    QMap<int, QList<Kutu>> satirlar;
    for (const SayfaIzi& i : izler.izler) {
        if (!i.dolgulu())
            continue;
        const QColor c = renk(i);
        if (!c.isValid() || c.alpha() == 0)
            continue;
        for (const QRectF& r : i.kutular)
            satirlar[qRound(r.top() * 4)] << Kutu{r, c, i.isaret.tur == Tur::Kelime};
    }
    QList<DolguParcasi> sonuc;
    for (const QList<Kutu>& l : std::as_const(satirlar)) {
        QList<qreal> kenarlar;
        for (const Kutu& k : l)
            kenarlar << k.r.left() << k.r.right();
        std::sort(kenarlar.begin(), kenarlar.end());
        for (qsizetype n = 0; n + 1 < kenarlar.size(); ++n) {
            const qreal x1 = kenarlar[n], x2 = kenarlar[n + 1];
            if (x2 - x1 < 0.01)
                continue;
            QColor c;
            int sayi = 0;
            bool tam = false;
            for (const Kutu& k : l) {
                if (k.r.left() > x1 || k.r.right() < x2)
                    continue;
                c = sayi++ ? cizim::ustune(k.renk, c) : k.renk;
                tam = k.kelime && k.r.left() == x1 && k.r.right() == x2;
            }
            if (sayi)
                sonuc << DolguParcasi{QRectF(QPointF(x1, l.first().r.top()), QPointF(x2, l.first().r.bottom())),
                                      cizim::okunurDolgu(c, zemin, yazilar), sayi == 1 && tam};
        }
    }
    return sonuc;
}

} // namespace kelam::sunum
