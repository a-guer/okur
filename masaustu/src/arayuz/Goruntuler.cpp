#include "arayuz/Goruntuler.h"

#include "arayuz/KagitDokusu.h"
#include "arayuz/ResimOnbellegi.h"

#include <QImageReader>
#include <QPainter>
#include <QQmlEngine>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

namespace kelam {

namespace {

constexpr qreal KOSE_ETKISI = 2.5;   // σ cinsinden: köşenin gölgesi kenar boyunca bu kadar uzağa etki eder
constexpr qreal GOLGE_KUYRUGU = 3;   // σ cinsinden: gölgenin kutudan taşması (Φ(−3) × 0.45 × 255 < 0.2 düzey)

// Yuvarlatılmış kutunun kenar yumuşatmalı kaplaması [0, 1] (Alpha8 → float).
std::vector<float> kaplama(int g, int y, const QRectF& kutu, qreal yaricap)
{
    QImage maske(g, y, QImage::Format_Alpha8);
    maske.fill(0);
    {
        QPainter p(&maske);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawRoundedRect(kutu, yaricap, yaricap);
    }
    std::vector<float> v(size_t(g) * y);
    for (int j = 0; j < y; ++j) {
        const uchar* satir = maske.constScanLine(j);
        for (int i = 0; i < g; ++i)
            v[size_t(j) * g + i] = satir[i] / 255.0f;
    }
    return v;
}

// Ayrılabilir Gauss bulanıklığı (kenarlar 0), çekirdek yarıçapı ⌈3σ⌉.
void bulaniklastir(std::vector<float>& v, int g, int y, qreal sigma)
{
    if (sigma <= 0)
        return;
    const int r = int(std::ceil(3 * sigma));
    std::vector<float> cekirdek(2 * r + 1);
    float toplam = 0;
    for (int i = -r; i <= r; ++i)
        toplam += cekirdek[i + r] = float(std::exp(-(i * i) / (2 * sigma * sigma)));
    for (float& c : cekirdek)
        c /= toplam;
    std::vector<float> ara(v.size());
    for (int j = 0; j < y; ++j)
        for (int i = 0; i < g; ++i) {
            float s = 0;
            for (int k = std::max(-r, -i); k <= std::min(r, g - 1 - i); ++k)
                s += cekirdek[k + r] * v[size_t(j) * g + i + k];
            ara[size_t(j) * g + i] = s;
        }
    for (int j = 0; j < y; ++j)
        for (int i = 0; i < g; ++i) {
            float s = 0;
            for (int k = std::max(-r, -j); k <= std::min(r, y - 1 - j); ++k)
                s += cekirdek[k + r] * ara[size_t(j + k) * g + i];
            v[size_t(j) * g + i] = s;
        }
}

} // namespace

QImage kapakGoruntusu(const QString& yol, const QSize& boyut, qreal yaricapOrani)
{
    if (boyut.isEmpty())
        return {};
    // İstemci dalgası m3: başkasının kapağı da (Gruptan rafı; dosyanın uzantısı yok) yalnız beyaz listedeki biçimle
    // çözülür (A2 m2 kuralı): SVG/ICO/BMP içerik kendi çözücüsüne hiç varmaz.
    const QByteArray bicim = ResimOnbellegi::beyazListeBicimi(yol);
    if (bicim.isEmpty())
        return {};
    QImageReader okuyucu(yol, bicim);
    okuyucu.setDecideFormatFromContent(false);
    okuyucu.setAutoTransform(true);
    okuyucu.setQuality(100);   // JPEG: DCT ölçeklemeden sonra yumuşak küçültme
    const QSize asil = okuyucu.size();
    // A4 m5: başkasının paylaştığı kitabın kapağı da buradan çözülür: R2 sınırını aşan başlık okunmaz, büyük tam
    // çözüm (PNG küçültülmeden çözülür) ResimOnbellegi'nin sırasıyla tek tek.
    if (!ResimOnbellegi::boyutKabul(asil))
        return {};
    // object-fit: cover — kutuyu dolduracak en küçük ölçek, ortadan kırp.
    const qreal olcek = std::max(qreal(boyut.width()) / asil.width(), qreal(boyut.height()) / asil.height());
    const QSize olcekli(std::max(boyut.width(), qCeil(asil.width() * olcek)),
                        std::max(boyut.height(), qCeil(asil.height() * olcek)));
    okuyucu.setScaledSize(olcekli);
    okuyucu.setScaledClipRect(QRect(QPoint((olcekli.width() - boyut.width()) / 2,
                                           (olcekli.height() - boyut.height()) / 2),
                                    boyut));
    QImage resim = ResimOnbellegi::sirayliOku(okuyucu, asil);
    if (resim.isNull())
        return {};
    if (resim.size() != boyut)
        resim = resim.scaled(boyut, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    resim = resim.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    const qreal yaricap = std::clamp(yaricapOrani * boyut.width(), 0.0, boyut.width() / 2.0);
    if (yaricap > 0) {
        QImage maske(boyut, QImage::Format_ARGB32_Premultiplied);
        maske.fill(Qt::transparent);
        {
            QPainter p(&maske);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::black);
            p.drawRoundedRect(QRectF(QPointF(0, 0), QSizeF(boyut)), yaricap, yaricap);
        }
        QPainter p(&resim);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.drawImage(0, 0, maske);
    }
    return resim;
}

GolgeOlcusu GolgeOlcusu::hesapla(qreal yaricap, qreal bulanik, qreal oy)
{
    GolgeOlcusu o;
    o.yaricap = yaricap;
    o.sigma = bulanik / 2;
    o.oy = oy;
    const qreal etki = yaricap + KOSE_ETKISI * o.sigma;
    // Üstte gölge kutusunun köşesi oy kadar aşağıda başlar; altta oy kadar dışarı taşar. Kesik kutunun kendi
    // köşesi (yarıçap) her iki dilimde de kalmalı.
    o.ust = std::ceil(std::max(etki + oy, yaricap));
    o.alt = std::ceil(std::max(etki - oy, yaricap));
    o.sol = o.sag = std::ceil(etki);
    o.kutu = std::max(o.ust + o.alt, o.sol + o.sag) + 2;
    o.pay = std::ceil(GOLGE_KUYRUGU * o.sigma + std::abs(oy));
    return o;
}

QImage golgeGoruntusu(const GolgeOlcusu& o, const QColor& renk, qreal alfa)
{
    const int g = int(o.kutu + 2 * o.pay);
    const QRectF kutu(o.pay, o.pay, o.kutu, o.kutu);
    std::vector<float> golge = kaplama(g, g, kutu.translated(0, o.oy), o.yaricap);
    bulaniklastir(golge, g, g, o.sigma);
    const std::vector<float> ic = kaplama(g, g, kutu, o.yaricap);   // CSS: gölge kutunun içine düşmez

    QImage resim(g, g, QImage::Format_ARGB32_Premultiplied);
    const float r = renk.redF(), gr = renk.greenF(), b = renk.blueF();
    for (int j = 0; j < g; ++j) {
        auto* satir = reinterpret_cast<QRgb*>(resim.scanLine(j));
        for (int i = 0; i < g; ++i) {
            const size_t n = size_t(j) * g + i;
            const float a = std::clamp(float(alfa) * golge[n] * (1.0f - ic[n]), 0.0f, 1.0f);
            const auto kanal = [a](float c) { return int(std::lround(c * a * 255)); };
            satir[i] = qRgba(kanal(r), kanal(gr), kanal(b), int(std::lround(a * 255)));
        }
    }
    return resim;
}

KapakSaglayici::KapakSaglayici() : QQuickImageProvider(QQuickImageProvider::Image) {}

// kimlik: "<yarıçap oranı>/<kapak dosya adresi>" (adres yüzde kodlu ya da Qt'nin çözdüğü haliyle).
QImage KapakSaglayici::requestImage(const QString& kimlik, QSize* boyut, const QSize& istenen)
{
    const qsizetype bolu = kimlik.indexOf(u'/');
    if (bolu < 0)
        return {};
    const qreal oran = kimlik.left(bolu).toDouble();
    const QUrl adres(QUrl::fromPercentEncoding(kimlik.mid(bolu + 1).toUtf8()));
    const QString yol = adres.isLocalFile() ? adres.toLocalFile() : adres.toString();
    // Boyut verilmediyse (sourceSize yok) 2:3, 300 px genişlik.
    const QSize hedef = istenen.isEmpty() ? QSize(300, 450) : istenen;
    QImage resim = kapakGoruntusu(yol, hedef, oran);
    if (boyut)
        *boyut = resim.size();
    return resim;
}

GolgeSaglayici::GolgeSaglayici() : QQuickImageProvider(QQuickImageProvider::Image) {}

// kimlik: "<yaricap>/<bulanik>/<oy>/<r>/<g>/<b>/<alfa>"
QImage GolgeSaglayici::requestImage(const QString& kimlik, QSize* boyut, const QSize&)
{
    const QStringList p = kimlik.split(u'/');
    if (p.size() != 7)
        return {};
    const GolgeOlcusu o = GolgeOlcusu::hesapla(p[0].toDouble(), p[1].toDouble(), p[2].toDouble());
    QImage resim = golgeGoruntusu(o, QColor(p[3].toInt(), p[4].toInt(), p[5].toInt()), p[6].toDouble());
    if (boyut)
        *boyut = resim.size();
    return resim;
}

void goruntuSaglayicilariniKur(QQmlEngine& motor)
{
    if (!motor.imageProvider(QStringLiteral("kapak")))
        motor.addImageProvider(QStringLiteral("kapak"), new KapakSaglayici);
    if (!motor.imageProvider(QStringLiteral("golge")))
        motor.addImageProvider(QStringLiteral("golge"), new GolgeSaglayici);
    if (!motor.imageProvider(QStringLiteral("kagit-dokusu")))
        motor.addImageProvider(QStringLiteral("kagit-dokusu"), new KagitDokusuSaglayici);
}

Goruntuler* Goruntuler::create(QQmlEngine* motor, QJSEngine*)
{
    if (motor)
        goruntuSaglayicilariniKur(*motor);
    return new Goruntuler;   // motor sahiplenir (JS sahipliği)
}

QString Goruntuler::kapakAdresi(const QUrl& kapak, qreal yaricapOrani) const
{
    if (kapak.isEmpty())
        return {};
    return QStringLiteral("image://kapak/%1/%2")
        .arg(QString::number(yaricapOrani, 'f', 5),
             QString::fromLatin1(QUrl::toPercentEncoding(kapak.toString(QUrl::FullyEncoded))));
}

QString Goruntuler::golgeAdresi(qreal yaricap, qreal bulanik, qreal oy, const QColor& renk) const
{
    return QStringLiteral("image://golge/%1/%2/%3/%4/%5/%6/%7")
        .arg(yaricap)
        .arg(bulanik)
        .arg(oy)
        .arg(renk.red())
        .arg(renk.green())
        .arg(renk.blue())
        .arg(QString::number(renk.alphaF(), 'f', 4));
}

QString Goruntuler::kagitDokusuAdresi(bool koyu) const
{
    return koyu ? QStringLiteral("image://kagit-dokusu/koyu") : QStringLiteral("image://kagit-dokusu/acik");
}

QVariantMap Goruntuler::golgeOlcusu(qreal yaricap, qreal bulanik, qreal oy) const
{
    const GolgeOlcusu o = GolgeOlcusu::hesapla(yaricap, bulanik, oy);
    return {{QStringLiteral("pay"), o.pay}, {QStringLiteral("kutu"), o.kutu}, {QStringLiteral("ust"), o.ust},
            {QStringLiteral("alt"), o.alt}, {QStringLiteral("sol"), o.sol}, {QStringLiteral("sag"), o.sag}};
}

} // namespace kelam
