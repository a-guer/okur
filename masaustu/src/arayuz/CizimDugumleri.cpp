#include "arayuz/CizimDugumleri.h"

#include <QSGFlatColorMaterial>
#include <QSGVertexColorMaterial>

#include <algorithm>
#include <cmath>

namespace kelam::cizim {

namespace {

constexpr int DILIM = 6;                          // köşe başına
constexpr int KENAR_NOKTASI = 4 * (DILIM + 1);

// Köşeleri yuvarlatılmış dikdörtgenin kenar noktaları (saat yönünde, sağ üst köşeden).
void kenarNoktalari(const QRectF& r, qreal yaricap, QPointF (&kenar)[KENAR_NOKTASI])
{
    const qreal y = std::min({yaricap, r.width() / 2, r.height() / 2});
    const QPointF merkezler[4] = {{r.right() - y, r.top() + y}, {r.right() - y, r.bottom() - y},
                                  {r.left() + y, r.bottom() - y}, {r.left() + y, r.top() + y}};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= DILIM; ++i) {
            const qreal aci = (-90.0 + 90.0 * c + 90.0 * i / DILIM) * M_PI / 180.0;
            kenar[c * (DILIM + 1) + i] = merkezler[c] + QPointF(std::cos(aci) * y, std::sin(aci) * y);
        }
}

QSGGeometryNode* ucgenDugumu(QSGGeometry* g, const QColor& renk)
{
    auto* dugum = new QSGGeometryNode;
    dugum->setGeometry(g);
    dugum->setFlag(QSGNode::OwnsGeometry);
    auto* m = new QSGFlatColorMaterial;
    m->setColor(renk);
    dugum->setMaterial(m);
    dugum->setFlag(QSGNode::OwnsMaterial);
    return dugum;
}

// sRGB kanalı ↔ doğrusal ışık.
double dogrusal(double v)
{
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double srgb(double v)
{
    return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
}

} // namespace

// Köşeleri yuvarlatılmış dikdörtgenlerin tek düğümü (üçgenler). Tuvalde boya `border-radius: 3px`.
QSGGeometryNode* yuvarlakDikdortgenler(const QList<QRectF>& dikdortgenler, const QColor& renk, qreal yaricap)
{
    const int n = int(dikdortgenler.size());
    auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), n * KENAR_NOKTASI * 3);
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::Point2D* v = g->vertexDataAsPoint2D();
    int k = 0;
    for (const QRectF& r : dikdortgenler) {
        QPointF kenar[KENAR_NOKTASI];
        kenarNoktalari(r, yaricap, kenar);
        const QPointF o = r.center();
        for (int i = 0; i < KENAR_NOKTASI; ++i) {
            const QPointF& a = kenar[i];
            const QPointF& b = kenar[(i + 1) % KENAR_NOKTASI];
            v[k++].set(float(o.x()), float(o.y()));
            v[k++].set(float(a.x()), float(a.y()));
            v[k++].set(float(b.x()), float(b.y()));
        }
    }
    return ucgenDugumu(g, renk);
}

// Hap kutuları (köşe 4) tek düğümde, kenarları yumuşak: kutular satırda kesirli x'te durur ve köşeleri küçüktür, düz
// üçgenlerin basamağı görünürdü. Kenarın iki yanında yarım piksellik (aygıt pikseli) saydamlık geçişi.
QSGGeometryNode* hapKutulari(const QList<QRectF>& kutular, const QColor& renk, qreal yaricap, qreal pikselOrani)
{
    const qreal yarim = 0.5 / std::max(1.0, pikselOrani);
    const int n = int(kutular.size());
    auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), n * KENAR_NOKTASI * 9);
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::ColoredPoint2D* v = g->vertexDataAsColoredPoint2D();
    int k = 0;
    const qreal a = renk.alphaF();   // renk alfayla çarpılı verilir
    const auto koy = [&](const QPointF& p, bool dolu) {
        v[k++].set(float(p.x()), float(p.y()), dolu ? uchar(qRound(renk.red() * a)) : 0, dolu ? uchar(qRound(renk.green() * a)) : 0,
                   dolu ? uchar(qRound(renk.blue() * a)) : 0, dolu ? uchar(qRound(255 * a)) : 0);
    };
    for (const QRectF& r : kutular) {
        QPointF ic[KENAR_NOKTASI], dis[KENAR_NOKTASI];
        kenarNoktalari(r.adjusted(yarim, yarim, -yarim, -yarim), yaricap - yarim, ic);
        kenarNoktalari(r.adjusted(-yarim, -yarim, yarim, yarim), yaricap + yarim, dis);
        for (int i = 0; i < KENAR_NOKTASI; ++i) {
            const int j = (i + 1) % KENAR_NOKTASI;
            koy(r.center(), true);
            koy(ic[i], true);
            koy(ic[j], true);
            koy(ic[i], true);
            koy(dis[i], false);
            koy(dis[j], false);
            koy(ic[i], true);
            koy(dis[j], false);
            koy(ic[j], true);
        }
    }
    auto* dugum = new QSGGeometryNode;
    dugum->setGeometry(g);
    dugum->setFlag(QSGNode::OwnsGeometry);
    auto* m = new QSGVertexColorMaterial;
    m->setFlag(QSGMaterial::Blending);
    dugum->setMaterial(m);
    dugum->setFlag(QSGNode::OwnsMaterial);
    return dugum;
}

// Kesik çizgilerin parçaları (CSS `1px dashed`): 3 dolu, 2 boş; son parça çizginin ucunda kesilir.
QList<QRectF> kesikler(const QList<QLineF>& cizgiler)
{
    constexpr int DOLU = 3, BOS = 2;
    QList<QRectF> l;
    for (const QLineF& c : cizgiler) {
        const qreal son = std::round(c.x2());
        for (qreal x = std::round(c.x1()); x < son; x += DOLU + BOS)
            l << QRectF(x, c.y1(), std::min<qreal>(DOLU, son - x), 1);
    }
    return l;
}

// Dikdörtgenlerin dışında halka (CSS `outline: <dis − ic>px; outline-offset: <ic>px`): iç kenar ic, dış kenar dis px
// dışarıda; köşe yarıçapları dışarı açıldıkça büyür (Chromium outline'ı gibi).
QSGGeometryNode* halkalar(const QList<QRectF>& dikdortgenler, const QColor& renk, qreal yaricap, qreal ic, qreal dis)
{
    const int n = int(dikdortgenler.size());
    auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), n * KENAR_NOKTASI * 6);
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::Point2D* v = g->vertexDataAsPoint2D();
    int k = 0;
    for (const QRectF& r : dikdortgenler) {
        QPointF icK[KENAR_NOKTASI], disK[KENAR_NOKTASI];
        kenarNoktalari(r.adjusted(-ic, -ic, ic, ic), yaricap + ic, icK);
        kenarNoktalari(r.adjusted(-dis, -dis, dis, dis), yaricap + dis, disK);
        for (int i = 0; i < KENAR_NOKTASI; ++i) {
            const int j = (i + 1) % KENAR_NOKTASI;
            for (const QPointF& p : {icK[i], disK[i], disK[j], icK[i], disK[j], icK[j]})
                v[k++].set(float(p.x()), float(p.y()));
        }
    }
    return ucgenDugumu(g, renk);
}

// Köşesiz dikdörtgenlerin tek düğümü.
QSGGeometryNode* dikdortgenler(const QList<QRectF>& l, const QColor& renk)
{
    auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), int(l.size()) * 6);
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::Point2D* v = g->vertexDataAsPoint2D();
    int k = 0;
    for (const QRectF& r : l)
        for (const QPointF& p : {r.topLeft(), r.topRight(), r.bottomRight(), r.topLeft(), r.bottomRight(), r.bottomLeft()})
            v[k++].set(float(p.x()), float(p.y()));
    return ucgenDugumu(g, renk);
}

// WCAG göreli parlaklık ve karşıtlık oranı.
double parlaklik(const QColor& c)
{
    return 0.2126 * dogrusal(c.redF()) + 0.7152 * dogrusal(c.greenF()) + 0.0722 * dogrusal(c.blueF());
}

double karsitlik(const QColor& a, const QColor& b)
{
    const double x = parlaklik(a), y = parlaklik(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

// İki rengin üst üste göründüğü renk; alt opaksa (kâğıt) sonuç da opaktır.
QColor ustune(const QColor& ust, const QColor& alt)
{
    const float a = ust.alphaF(), b = alt.alphaF() * (1 - a), t = a + b;
    if (t <= 0)
        return QColor(0, 0, 0, 0);
    return QColor::fromRgbF((ust.redF() * a + alt.redF() * b) / t, (ust.greenF() * a + alt.greenF() * b) / t,
                            (ust.blueF() * a + alt.blueF() * b) / t, std::min(1.0f, t));
}

// Vurgu dolgusu yazıyı okunur bırakır: renklerden birinin karşıtlığı yetmezse dolgunun alfası düşer (yazı dolgunun
// üstündedir, rengi sabittir).
QColor okunurDolgu(QColor dolgu, const QColor& zemin, const QList<QColor>& yazilar, float enAzAlfa)
{
    const auto okunur = [&] {
        const QColor c = QColor::fromRgba(ustune(dolgu, zemin).rgba());   // 8 bit: ekrandaki ve Defter'in yazdığı renk
        return std::all_of(yazilar.cbegin(), yazilar.cend(), [&c](const QColor& y) { return karsitlik(y, c) >= YAZI_KARSITLIGI; });
    };
    while (dolgu.alphaF() > enAzAlfa && !okunur())
        dolgu.setAlphaF(dolgu.alphaF() - 0.01f);
    return dolgu;
}

// Koyu kâğıtta karşıtlık sınırı dolgunun alfasını %14–17'ye indirir, paletin soluk renkleri birbirine karışır. Rengin
// parlaklığı aynı kalarak doygunluğu artırılır: okunurluğu parlaklık, renklerin ayrımını doygunluk belirler. Yalnız
// çizimde; saklanan renk değişmez.
QColor doygun(const QColor& c)
{
    const double g = parlaklik(c);
    const auto kanal = [g](double v) { return float(srgb(std::clamp(g + (dogrusal(v) - g) * KOYU_DOYGUNLUK, 0.0, 1.0))); };
    return QColor::fromRgbF(kanal(c.redF()), kanal(c.greenF()), kanal(c.blueF()), c.alphaF());
}

QColor vurguDolgusu(const QList<QColor>& eskidenYeniye, const QColor& zemin, const QList<QColor>& yazilar, bool koyu)
{
    QColor renk(0, 0, 0, 0);
    for (const QColor& c : eskidenYeniye)
        renk = ustune(koyu ? doygun(c) : c, renk);
    return renk.alpha() > 0 ? okunurDolgu(renk, zemin, yazilar) : renk;
}

} // namespace kelam::cizim
