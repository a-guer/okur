#include "cekirdek/dizgi/TabloDizgisi.h"

#include "cekirdek/kitaplarim/CizimKurallari.h"

#include <QMap>

#include <algorithm>
#include <cmath>

namespace kelam::tablo {

int hucreSayisi(const Tablo& t)
{
    int n = 0;
    for (const TabloSatiri& s : t.satirlar)
        n += int(s.hucreler.size());
    return n;
}

std::optional<QList<qreal>> sutunSinirlari(const Tablo& t, const QList<HucreOlcusu>& olculer, qreal genislik, const Olculer& o)
{
    const int n = t.sutunSayisi;
    if (n <= 0 || !(genislik > 0) || olculer.size() != hucreSayisi(t))
        return std::nullopt;
    QList<qreal> enAz(n, -1), enCok(n, -1);
    int sira = 0;
    for (const TabloSatiri& s : t.satirlar) {
        for (const TabloHucresi& h : s.hucreler) {
            const HucreOlcusu& olcu = olculer[sira++];
            if (h.sutunAyir != 1 || h.sutun < 0 || h.sutun >= n)
                continue;
            enAz[h.sutun] = std::max(enAz[h.sutun], olcu.enAz + 2 * o.yatayBosluk);
            enCok[h.sutun] = std::max(enCok[h.sutun], olcu.enCok + 2 * o.yatayBosluk);
        }
    }
    for (int i = 0; i < n; ++i) {   // tek sütunlu hücresi olmayan sütun
        if (enAz[i] < 0)
            enAz[i] = enCok[i] = o.enAzSinir;
    }
    const auto w = cizim::sutunGenislikleri(enAz, enCok, genislik, o.enAzSinir, o.enAzTavan);
    if (!w)
        return std::nullopt;
    QList<qreal> sinirlar{0};
    qreal toplam = 0;
    const qreal enCokSinir = std::floor(genislik);
    for (const qreal x : *w) {
        toplam += x;
        sinirlar << std::min(enCokSinir, qreal(std::round(toplam)));
    }
    for (qsizetype i = 1; i < sinirlar.size(); ++i)   // yuvarlama sütunu yok etmesin
        if (sinirlar[i] <= sinirlar[i - 1])
            return std::nullopt;
    return sinirlar;
}

qreal yaziGenisligi(const QList<qreal>& sutunlar, const TabloHucresi& h, const Olculer& o)
{
    const int son = std::clamp(h.sutun + std::max(1, h.sutunAyir), 0, int(sutunlar.size()) - 1);
    const int bas = std::clamp(h.sutun, 0, son);
    return std::max<qreal>(1, sutunlar[son] - sutunlar[bas] - 2 * o.yatayBosluk);
}

std::optional<Izgara> izgaraKur(const Tablo& t, const QList<qreal>& sutunlar, const QList<qreal>& yaziYukseklikleri,
                                const Olculer& o)
{
    Izgara g;
    g.sutunlar = sutunlar;
    const int satirSayisi = int(t.satirlar.size());
    const int sutunSayisi = int(sutunlar.size()) - 1;
    QList<cizim::HucreYuksekligi> yukseklikler;
    int sira = 0;
    for (int r = 0; r < satirSayisi; ++r) {
        for (const TabloHucresi& h : t.satirlar[r].hucreler) {
            IzgaraHucresi c;
            c.sira = sira;
            c.satir = r;
            c.sutun = std::clamp(h.sutun, 0, std::max(0, sutunSayisi - 1));
            c.sutunAyir = std::clamp(h.sutunAyir, 1, std::max(1, sutunSayisi - c.sutun));
            c.satirAyir = std::clamp(h.satirAyir, 1, satirSayisi - r);
            c.baslik = h.baslik;
            const qreal yazi = yaziYukseklikleri.value(sira);
            yukseklikler << cizim::HucreYuksekligi{r, c.satirAyir, yazi + 2 * o.dikeyBosluk};
            g.hucreler << c;
            ++sira;
        }
    }
    const QList<qreal> satirBoylari = cizim::satirYukseklikleri(satirSayisi, yukseklikler);
    if (satirBoylari.size() != satirSayisi)
        return std::nullopt;   // dizin dışı okunmaz: kart
    g.satirlar << 0;
    for (const qreal h : satirBoylari)
        g.satirlar << g.satirlar.last() + std::ceil(h - 1e-6);
    for (IzgaraHucresi& c : g.hucreler) {
        const qreal x1 = g.sutunlar[c.sutun], x2 = g.sutunlar[c.sutun + c.sutunAyir];
        const qreal y1 = g.satirlar[c.satir], y2 = g.satirlar[c.satir + c.satirAyir];
        c.kutu = QRectF(x1, y1, x2 - x1, y2 - y1);
        const qreal yazi = yaziYukseklikleri.value(c.sira);
        const qreal bos = std::max<qreal>(0, c.kutu.height() - 2 * o.dikeyBosluk - yazi);
        c.yazi = QRectF(x1 + o.yatayBosluk, y1 + o.dikeyBosluk + bos / 2, std::max<qreal>(1, x2 - x1 - 2 * o.yatayBosluk), yazi);
    }
    int enUzak = 0;   // şimdiye dek başlayan hücrelerin satır kapsamının sonu
    qsizetype k = 0;
    for (int r = 0; r < satirSayisi; ++r) {
        enUzak = std::max(enUzak, r + 1);
        for (; k < g.hucreler.size() && g.hucreler[k].satir == r; ++k)
            enUzak = std::max(enUzak, r + g.hucreler[k].satirAyir);
        if (enUzak <= r + 1)
            g.grupSonlari << r + 1;
    }
    return g;
}

namespace {

// Aynı doğrudaki çakışan ve bitişik parçaları birleştirir (yatay: anahtar y, aralık x; dikey: anahtar x, aralık y).
void birlestir(QMap<qreal, QList<std::pair<qreal, qreal>>>& dogrular, bool yatay, QList<SusCizgisi>& sonuc)
{
    for (auto it = dogrular.begin(); it != dogrular.end(); ++it) {
        QList<std::pair<qreal, qreal>>& l = it.value();
        std::sort(l.begin(), l.end());
        qsizetype i = 0;
        while (i < l.size()) {
            qreal a = l[i].first, b = l[i].second;
            qsizetype j = i + 1;
            while (j < l.size() && l[j].first <= b + 1e-6) {
                b = std::max(b, l[j].second);
                ++j;
            }
            const qreal d = it.key();
            sonuc << SusCizgisi{yatay ? QLineF(a, d, b, d) : QLineF(d, a, d, b), 1};
            i = j;
        }
    }
}

}   // namespace

QList<SusCizgisi> izgaraCizgileri(const Izgara& g, int basSatir, int sonSatir)
{
    QList<SusCizgisi> sonuc;
    const int satirSayisi = int(g.satirlar.size()) - 1;
    const int sutunSayisi = int(g.sutunlar.size()) - 1;
    basSatir = std::clamp(basSatir, 0, satirSayisi);
    sonSatir = std::clamp(sonSatir, basSatir, satirSayisi);
    if (basSatir == sonSatir || sutunSayisi <= 0)
        return sonuc;
    const qreal sag = g.sutunlar.last();
    const qreal alt = g.satirlar[sonSatir];
    QMap<qreal, QList<std::pair<qreal, qreal>>> yataylar, dikeyler;
    const auto kenarlar = [&](const QRectF& k) {
        const qreal x1 = k.left() + 0.5, x2 = k.right() >= sag ? k.right() - 0.5 : k.right() + 0.5;
        const qreal y1 = k.top() + 0.5, y2 = k.bottom() >= alt ? k.bottom() - 0.5 : k.bottom() + 0.5;
        yataylar[y1] << std::pair{k.left(), k.right()};
        yataylar[y2] << std::pair{k.left(), k.right()};
        dikeyler[x1] << std::pair{k.top(), k.bottom()};
        dikeyler[x2] << std::pair{k.top(), k.bottom()};
    };
    // Hücresiz gözler (eksik hücreli satır) de çerçevelenir: ızgaranın kenarı kesintisiz kalır.
    QList<bool> dolu(qsizetype(satirSayisi) * sutunSayisi, false);
    for (const IzgaraHucresi& c : g.hucreler) {
        for (int r = c.satir; r < c.satir + c.satirAyir; ++r)
            for (int s = c.sutun; s < c.sutun + c.sutunAyir; ++s)
                dolu[qsizetype(r) * sutunSayisi + s] = true;
        if (c.satir >= basSatir && c.satir < sonSatir)
            kenarlar(c.kutu);
    }
    for (int r = basSatir; r < sonSatir; ++r)
        for (int s = 0; s < sutunSayisi; ++s)
            if (!dolu[qsizetype(r) * sutunSayisi + s])
                kenarlar(QRectF(g.sutunlar[s], g.satirlar[r], g.sutunlar[s + 1] - g.sutunlar[s], g.satirlar[r + 1] - g.satirlar[r]));
    birlestir(yataylar, true, sonuc);
    birlestir(dikeyler, false, sonuc);
    return sonuc;
}

}   // namespace kelam::tablo
