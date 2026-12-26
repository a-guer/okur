// Orman karşılaştırma aracı (masaüstü Orman Task 8, araclar/orman-karsilastir.sh): bir altın sahneyi
// (tests/veri/orman/sahne-<vaka>.json.qz) masaüstü çizicisiyle (OrmanCizimi) PNG'ye çizer; yanına aynı sahneyi
// tools/forest/preview.html'in okuduğu biçimde ve kameranın matrislerini yazar, preview.html aynı kamerayla çizsin.
//
//   kelam-orman-ciz <vaka> <island|world|sapling> <çıktı dizini> [--boyut 1280x800] [--zemin #cfe6ee] [--gece]
//
// Çıktılar: <dizin>/<ad>.png (masaüstü), <dizin>/<ad>.sahne.json, <dizin>/<ad>.kamera.json; ad = <vaka>-<anahtar>
// (gece: -gece eki). Qt Quick RHI'siz çalışıyorsa (yazılım çizicisi) 3 ile çıkar: xvfb-run + QT_QPA_PLATFORM=xcb.

#include "arayuz/orman/OrmanKamerasi.h"
#include "arayuz/orman/OrmanOgesi.h"
#include "yardimci/OrmanFiksturu.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QElapsedTimer>

#include <cstdio>
#include <memory>

using namespace kelam;
using namespace kelam::orman;

namespace {

QJsonArray dizi(const float* d, int n)
{
    QJsonArray a;
    for (int i = 0; i < n; ++i)
        a.append(double(d[i]));
    return a;
}

QJsonArray dizi(const QList<float>& d)
{
    return dizi(d.constData(), int(d.size()));
}

QJsonArray vektor(const QVector3D& v)
{
    return {double(v.x()), double(v.y()), double(v.z())};
}

// preview.html'in sahne biçimi (tools/forest/preview.html: bounds, box, instances, mask, caps).
QJsonObject onizlemeSahnesi(const OrmanSahnesi& s)
{
    QJsonObject o;
    const QJsonArray sinirlar = {double(s.minX), double(s.maxX), double(s.minZ), double(s.maxZ), double(s.maxY)};
    o[QStringLiteral("bounds")] = sinirlar;
    o[QStringLiteral("box")] = sinirlar;
    QJsonArray ornekler;
    for (const ModelOrnegi& m : s.ornekler)
        ornekler.append(QJsonArray{m.model, m.renk, double(m.x), double(m.y), double(m.z), double(m.yaw),
                                   double(m.olcek), int(m.salinim), double(m.faz), m.zemin ? 1 : 0});
    o[QStringLiteral("instances")] = ornekler;
    if (s.maske) {
        const KurulukMaskesiVerisi& k = *s.maske;
        o[QStringLiteral("mask")] = QJsonObject{
            {QStringLiteral("bounds"), QJsonArray{double(k.minX), double(k.minZ), double(k.maxX), double(k.maxZ)}},
            {QStringLiteral("width"), k.en},
            {QStringLiteral("height"), k.boy},
            {QStringLiteral("data"), QString::fromLatin1(k.kum.toBase64())},
            {QStringLiteral("levels"), QString::fromLatin1(k.seviyeler.toBase64())}};
    }
    QJsonArray kapaklar;
    for (const ZeminKapagi& k : s.kapaklar) {
        QJsonArray indeksler;
        for (const quint32 i : k.indeksler)
            indeksler.append(qint64(i));
        kapaklar.append(QJsonArray{k.renk, double(k.tepe), dizi(k.konumlar), dizi(k.iceride), indeksler});
    }
    o[QStringLiteral("caps")] = kapaklar;
    return o;
}

bool yaz(const QString& yol, const QJsonObject& o)
{
    QFile f(yol);
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)) > 0;
}

int kullanim()
{
    std::fprintf(stderr, "Kullanım: kelam-orman-ciz <vaka> <island|world|sapling> <dizin> [--boyut GxY] "
                         "[--zemin #rrggbb] [--gece]\n");
    return 2;
}

} // namespace

int main(int argc, char** argv)
{
    QGuiApplication uygulama(argc, argv);
    const QStringList a = uygulama.arguments();
    if (a.size() < 4)
        return kullanim();
    const QString vaka = a[1];
    const QString anahtar = a[2];
    const QString dizin = a[3];
    QSize boyut(1280, 800);
    QColor zemin(QStringLiteral("#cfe6ee"));
    bool gece = false;
    for (int i = 4; i < a.size(); ++i) {
        if (a[i] == QLatin1String("--gece"))
            gece = true;
        else if (a[i] == QLatin1String("--boyut") && i + 1 < a.size()) {
            const QStringList p = a[++i].split(QLatin1Char('x'));
            if (p.size() != 2)
                return kullanim();
            boyut = QSize(p[0].toInt(), p[1].toInt());
        } else if (a[i] == QLatin1String("--zemin") && i + 1 < a.size())
            zemin = QColor(a[++i]);
        else
            return kullanim();
    }
    const QJsonObject dosya = fiksturOku(QStringLiteral("sahne-%1.json.qz").arg(vaka)).object();
    if (!dosya.contains(anahtar))
        return kullanim();
    const auto sahne = std::make_shared<const OrmanSahnesi>(sahneOku(dosya[anahtar].toObject()));
    const QString ad = QStringLiteral("%1-%2%3").arg(vaka, anahtar, gece ? QStringLiteral("-gece") : QString());
    QDir().mkpath(dizin);

    // preview.html'e aynı kamera: OrmanCizici'nin kurduğu (OpenGL kırpma uzayı; preview WebGL'dir).
    const KameraSonucu k = kameraKur(*sahne, OrmanGorusu{}, float(boyut.width()) / float(boyut.height()));
    const QJsonObject kamera{{QStringLiteral("viewProjection"), dizi(k.gorunumIzdusum.constData(), 16)},
                             {QStringLiteral("eye"), vektor(k.goz)},
                             {QStringLiteral("sun"), vektor(k.gunesYonu)},
                             {QStringLiteral("lightMatrix"), dizi(k.gunes.constData(), 16)},
                             {QStringLiteral("radius"), double(k.gunesYaricapi)}};
    if (!yaz(dizin + QLatin1Char('/') + ad + QStringLiteral(".kamera.json"), kamera) ||
        !yaz(dizin + QLatin1Char('/') + ad + QStringLiteral(".sahne.json"), onizlemeSahnesi(*sahne)))
        return 4;

    QQuickWindow pencere;
    pencere.setColor(zemin);
    pencere.resize(boyut);
    auto* oge = new OrmanOgesi(pencere.contentItem());
    oge->setSize(boyut);
    oge->setSahne(QVariant::fromValue(OrmanSahnesiKutusu{sahne}));
    oge->setGece(gece);
    pencere.show();
    QElapsedTimer bekleme;
    bekleme.start();
    while (!pencere.isExposed() && bekleme.elapsed() < 10000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const QSGRendererInterface* ri = pencere.rendererInterface();
    if (!pencere.isExposed() || !ri || ri->graphicsApi() == QSGRendererInterface::Software) {
        std::fprintf(stderr, "RHI yok (yazılım çizicisi): xvfb-run ile QT_QPA_PLATFORM=xcb deneyin\n");
        return 3;
    }
    // İlk kare kaynakları kurar (MSAA desteklenmiyorsa örnek sayısı 1'e iner ve bir kare daha gerekir).
    pencere.grabWindow();
    const QImage g = pencere.grabWindow();
    if (!oge->cizilebilir() || !g.save(dizin + QLatin1Char('/') + ad + QStringLiteral(".png")))
        return 4;
    return 0;
}
