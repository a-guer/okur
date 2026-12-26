#include "arayuz/ArkaPlan.h"

#include <QPainter>
#include <QQuickWindow>
#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace kelam {

namespace {

// 8×8 Bayer eşikleri, (b + 0.5) / 64 ∈ (0, 1).
constexpr int BAYER[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26},
                             {12, 44, 4, 36, 14, 46, 6, 38},  {60, 28, 52, 20, 62, 30, 54, 22},
                             {3, 35, 11, 43, 1, 33, 9, 41},   {51, 19, 59, 27, 49, 17, 57, 25},
                             {15, 47, 7, 39, 13, 45, 5, 37},  {63, 31, 55, 23, 61, 29, 53, 21}};

struct Leke {
    float mx, my, yaricap, durak, alfa, r, g, b;
};

} // namespace

ArkaPlan::ArkaPlan(QQuickItem* ebeveyn) : QQuickPaintedItem(ebeveyn)
{
    setOpaquePainting(true);
    connect(Tema::ornek(), &Tema::degisti, this, [this] { update(); });
}

QImage ArkaPlan::goruntu(const QSize& boyut, const QRectF& basvuru, const TemaDegerleri& tema)
{
    QImage resim(boyut, QImage::Format_RGB32);
    if (resim.isNull())
        return resim;

    // CSS sırasının tersi: son leke önce (en altta) birleştirilir.
    std::vector<Leke> lekeler;
    for (qsizetype i = tema.desen.size() - 1; i >= 0; --i) {
        const RadyalLeke& l = tema.desen.at(i);
        const qreal mx = basvuru.left() + l.merkez.x() * basvuru.width();
        const qreal my = basvuru.top() + l.merkez.y() * basvuru.height();
        const qreal rx = std::max(mx - basvuru.left(), basvuru.right() - mx);
        const qreal ry = std::max(my - basvuru.top(), basvuru.bottom() - my);
        const qreal yaricap = std::hypot(rx, ry);
        if (yaricap <= 0 || l.durak <= 0)
            continue;
        lekeler.push_back({float(mx), float(my), float(yaricap), float(l.durak), float(l.renk.alphaF()),
                           float(l.renk.redF() * 255), float(l.renk.greenF() * 255), float(l.renk.blueF() * 255)});
    }
    const float zr = float(tema.zemin.redF() * 255), zg = float(tema.zemin.greenF() * 255),
                zb = float(tema.zemin.blueF() * 255);

    auto satirlar = [&](int bas) {
        const int son = std::min(bas + 16, boyut.height());
        for (int y = bas; y < son; ++y) {
            auto* hedef = reinterpret_cast<QRgb*>(resim.scanLine(y));
            const float py = float(y) + 0.5f;
            for (int x = 0; x < boyut.width(); ++x) {
                const float px = float(x) + 0.5f;
                float r = zr, g = zg, b = zb;
                for (const Leke& l : lekeler) {
                    const float t = std::hypot(px - l.mx, py - l.my) / l.yaricap;
                    if (t >= l.durak)
                        continue;
                    const float a = l.alfa * (1.0f - t / l.durak);
                    r += (l.r - r) * a;
                    g += (l.g - g) * a;
                    b += (l.b - b) * a;
                }
                const float esik = (float(BAYER[y & 7][x & 7]) + 0.5f) / 64.0f;
                auto kanal = [esik](float v) { return std::clamp(int(std::floor(v + esik)), 0, 255); };
                hedef[x] = qRgb(kanal(r), kanal(g), kanal(b));
            }
        }
    };
    std::vector<int> baslar((boyut.height() + 15) / 16);
    std::iota(baslar.begin(), baslar.end(), 0);
    for (int& b : baslar)
        b *= 16;
    QtConcurrent::blockingMap(baslar, satirlar);
    return resim;
}

TemaDegerleri ArkaPlan::zeminDegerleri(const TemaDegerleri& cerceve, int okumaTemasi)
{
    TemaDegerleri t = cerceve;
    if (okumaTemasi < 0)
        return t;
    const OkuyucuPaleti p = OkuyucuPaleti::al(okumaTemasi);
    t.zemin = p.sayfa;
    const std::pair<QColor, float> lekeler[] = {{p.yumusakVurgu, .55f}, {p.vurguCizgisi, .30f}, {p.yumusakVurgu, .80f}};
    for (qsizetype i = 0; i < std::min<qsizetype>(t.desen.size(), std::size(lekeler)); ++i) {
        t.desen[i].renk = lekeler[i].first;
        t.desen[i].renk.setAlphaF(lekeler[i].second);
    }
    return t;
}

void ArkaPlan::paint(QPainter* p)
{
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QRectF alan = boundingRect();
    const QSize piksel = (alan.size() * dpr).toSize();
    const QRectF basvuru(QPointF(tasma_, tasma_) * dpr, (alan.size() - QSizeF(2 * tasma_, 2 * tasma_)) * dpr);
    QImage resim = goruntu(piksel, basvuru, zeminDegerleri(Tema::ornek()->degerler(), okumaTemasi_));
    resim.setDevicePixelRatio(dpr);
    p->drawImage(QPointF(0, 0), resim);
}

void ArkaPlan::tasmaAyarla(qreal tasma)
{
    if (qFuzzyCompare(tasma, tasma_))
        return;
    tasma_ = tasma;
    emit tasmaDegisti();
    update();
}

void ArkaPlan::okumaTemasiAyarla(int tema)
{
    if (tema == okumaTemasi_)
        return;
    okumaTemasi_ = tema;
    update();
    emit okumaTemasiDegisti();
}

} // namespace kelam
