#include "arayuz/orman/OrmanKamerasi.h"

#include "cekirdek/orman/Fdlibm.h"
#include "cekirdek/orman/OrmanModelleri.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <functional>
#include <numbers>

namespace kelam::orman {

namespace {

using Matris = std::array<float, 16>;   // sütun öncelikli (android.opengl.Matrix)

// Java Math.toRadians (JDK 9+): angdeg × DEGREES_TO_RADIANS.
double radyan(double derece)
{
    return derece * 0.017453292519943295;
}

float uzunluk(float x, float y, float z)
{
    return float(std::sqrt(double(x * x + y * y + z * z)));
}

// android.opengl.Matrix.multiplyMM / multiplyMV (sütun öncelikli; toplam 0'dan, k sırasıyla).
Matris carp(const Matris& sol, const Matris& sag)
{
    Matris r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k)
                s += sol[i + 4 * k] * sag[k + 4 * j];
            r[i + 4 * j] = s;
        }
    return r;
}

std::array<float, 4> carp(const Matris& m, const std::array<float, 4>& v)
{
    std::array<float, 4> r{};
    for (int i = 0; i < 4; ++i) {
        float s = 0.0f;
        for (int k = 0; k < 4; ++k)
            s += m[i + 4 * k] * v[k];
        r[i] = s;
    }
    return r;
}

// android.opengl.Matrix.setLookAtM (yukarı 0, 1, 0) ve translateM.
Matris bakis(float gx, float gy, float gz, float hx, float hy, float hz)
{
    const float ux0 = 0.0f, uy0 = 1.0f, uz0 = 0.0f;
    float fx = hx - gx;
    float fy = hy - gy;
    float fz = hz - gz;
    const float rlf = 1.0f / uzunluk(fx, fy, fz);
    fx *= rlf;
    fy *= rlf;
    fz *= rlf;
    float sx = fy * uz0 - fz * uy0;
    float sy = fz * ux0 - fx * uz0;
    float sz = fx * uy0 - fy * ux0;
    const float rls = 1.0f / uzunluk(sx, sy, sz);
    sx *= rls;
    sy *= rls;
    sz *= rls;
    const float ux = sy * fz - sz * fy;
    const float uy = sz * fx - sx * fz;
    const float uz = sx * fy - sy * fx;
    Matris m = {sx, ux, -fx, 0.0f, sy, uy, -fy, 0.0f, sz, uz, -fz, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 4; ++i)
        m[12 + i] += m[i] * -gx + m[4 + i] * -gy + m[8 + i] * -gz;
    return m;
}

// android.opengl.Matrix.perspectiveM.
Matris perspektif(float gorusAcisi, float enBoy, float yakin, float uzak)
{
    const float f = 1.0f / float(std::tan(double(gorusAcisi) * (std::numbers::pi / 360.0)));
    const float aralik = 1.0f / (yakin - uzak);
    Matris m{};
    m[0] = f / enBoy;
    m[5] = f;
    m[10] = (uzak + yakin) * aralik;
    m[11] = -1.0f;
    m[14] = 2.0f * uzak * yakin * aralik;
    return m;
}

// android.opengl.Matrix.orthoM.
Matris dik(float sol, float sag, float alt, float ust, float yakin, float uzak)
{
    const float rEn = 1.0f / (sag - sol);
    const float rBoy = 1.0f / (ust - alt);
    const float rDerinlik = 1.0f / (uzak - yakin);
    Matris m{};
    m[0] = 2.0f * rEn;
    m[5] = 2.0f * rBoy;
    m[10] = -2.0f * rDerinlik;
    m[12] = -(sag + sol) * rEn;
    m[13] = -(ust + alt) * rBoy;
    m[14] = -(uzak + yakin) * rDerinlik;
    m[15] = 1.0f;
    return m;
}

QMatrix4x4 qMatris(const Matris& m)
{
    QMatrix4x4 q;
    std::copy(m.begin(), m.end(), q.data());   // data(): sütun öncelikli
    return q;
}

// Kotlin: ForestCamera (fieldOfView 28 sabit).
struct Kamera {
    float hx, hy, hz;
    float uzaklik;
    float yaw;
    float egim;
    float isikDonusu = 0.0f;

    static constexpr float GORUS_ACISI = 28.0f;

    std::array<float, 3> goz() const
    {
        const double y = radyan(double(yaw));
        const double e = radyan(double(egim));
        return {float(double(hx) + double(uzaklik) * fdlibm::cos(e) * fdlibm::sin(y)),
                float(double(hy) + double(uzaklik) * fdlibm::sin(e)),
                float(double(hz) + double(uzaklik) * fdlibm::cos(e) * fdlibm::cos(y))};
    }

    Matris gorunum() const
    {
        const auto g = goz();
        return bakis(g[0], g[1], g[2], hx, hy, hz);
    }
};

struct ModelOlcusu {
    std::function<float(const QString&)> boy;
    std::function<float(const QString&)> erim;
};

// Kotlin: ForestCamera.framing (margin 0,04).
Kamera cercevele(const OrmanSahnesi& sahne, float enBoy, const ModelOlcusu& olcu, float yaw, float egim)
{
    const QList<ModelOrnegi>& modeller = sahne.cerceve;
    if (modeller.isEmpty())
        return {0.0f, 0.0f, 0.0f, 10.0f, yaw, egim};
    float minX = FLT_MAX, maxX = -FLT_MAX;
    float minZ = FLT_MAX, maxZ = -FLT_MAX;
    float minY = FLT_MAX, maxY = -FLT_MAX;
    for (const ModelOrnegi& m : modeller) {
        const float r = olcu.erim(m.model) * m.olcek;
        minX = std::min(minX, m.x - r);
        maxX = std::max(maxX, m.x + r);
        minZ = std::min(minZ, m.z - r);
        maxZ = std::max(maxZ, m.z + r);
        minY = std::min(minY, m.y - 0.3f);
        maxY = std::max(maxY, m.y + olcu.boy(m.model) * m.olcek);
    }
    const float tanY = float(std::tan(radyan(double(Kamera::GORUS_ACISI) / 2.0))) * (1.0f - 0.04f);
    const float tanX = tanY * enBoy;
    Matris gorunum{};
    // Her modelin ayağı ve tepesi kameranın çerçevesinde, erimi yanlara eklenerek.
    const auto herNokta = [&](const auto& is) {
        for (const ModelOrnegi& m : modeller) {
            const float r = olcu.erim(m.model) * m.olcek;
            for (const float y : {m.y - 0.3f, m.y + olcu.boy(m.model) * m.olcek}) {
                const auto v = carp(gorunum, std::array<float, 4>{m.x, y, m.z, 1.0f});
                is(v[0], v[1], v[2], r);
            }
        }
    };
    Kamera kamera{(minX + maxX) / 2.0f, (minY + maxY) / 2.0f, (minZ + maxZ) / 2.0f, 1.0f, yaw, egim};
    gorunum = kamera.gorunum();
    float sol = FLT_MAX, sag = -FLT_MAX, alt = FLT_MAX, ust = -FLT_MAX;
    herNokta([&](float x, float y, float, float r) {
        sol = std::min(sol, x - r);
        sag = std::max(sag, x + r);
        alt = std::min(alt, y - r * 0.6f);
        ust = std::max(ust, y + r * 0.6f);
    });
    const float yana = (sol + sag) / 2.0f;
    const float yukari = (alt + ust) / 2.0f;
    // Görünüm matrisinin ilk iki satırı kameranın dünyadaki sağı ve yukarısıdır.
    kamera.hx = kamera.hx + gorunum[0] * yana + gorunum[1] * yukari;
    kamera.hy = kamera.hy + gorunum[4] * yana + gorunum[5] * yukari;
    kamera.hz = kamera.hz + gorunum[8] * yana + gorunum[9] * yukari;
    gorunum = kamera.gorunum();
    // Bir nokta d uzaklıkta sığar: (|x| + erim) / (d - 1 - z) <= tanX (z kameraya doğru, 1 birim uzaktan).
    float gereken = 0.0f;
    herNokta([&](float x, float y, float z, float r) {
        const float derinlik = z + 1.0f;
        gereken = std::max(gereken, derinlik + (std::abs(x) + r) / tanX);
        gereken = std::max(gereken, derinlik + (std::abs(y) + r * 0.6f) / tanY);
    });
    kamera.uzaklik = gereken;
    return kamera;
}

// Kotlin: ForestRenderer.turned.
QVector3D dondur(const QVector3D& yon, float derece)
{
    if (derece == 0.0f)
        return yon;
    const double r = radyan(double(derece));
    const float c = float(fdlibm::cos(r));
    const float s = float(fdlibm::sin(r));
    return {yon.x() * c + yon.z() * s, yon.y(), -yon.x() * s + yon.z() * c};
}

QVector3D renk(quint32 argb)
{
    return {float((argb >> 16) & 0xFF) / 255.0f, float((argb >> 8) & 0xFF) / 255.0f, float(argb & 0xFF) / 255.0f};
}

OrmanIsigi isik(quint32 ton)
{
    return {gunesYonuBirim(), renk(0xFFFFEAC7), 0.95f, renk(0xFFD4E6FA), renk(0xFF9CA676), 0.8f, renk(0xFF9EA3E0),
            renk(ton), 0.22f};
}

constexpr float YUZLER[] = {20.0f, 110.0f, 200.0f, 290.0f};
constexpr float TASARIM_YAW = 45.0f;   // Kotlin ForestViewpoint.DESIGNED_YAW: ışığın ayarlandığı görüş

} // namespace

QVector3D gunesYonuBirim()
{
    const float x = -0.55f, y = 0.9f, z = 0.75f;
    const float l = uzunluk(x, y, z);
    return {x / l, y / l, z / l};
}

const OrmanIsigi GUNDUZ_ISIGI = isik(0xFFFFFFFF);
const OrmanIsigi GECE_ISIGI = isik(0xFFC9D2E8);

KameraSonucu kameraKur(const OrmanSahnesi& sahne, const OrmanGorusu& gorus, float enBoy, std::optional<float> sabitYuz)
{
    const auto modeller = OrmanModelleri::yukle();
    const ModelOlcusu olcu{
        [&](const QString& ad) {
            const OrmanModeli* m = modeller ? modeller->bul(ad) : nullptr;
            return m ? m->maxY : 0.0f;
        },
        [&](const QString& ad) {
            const OrmanModeli* m = modeller ? modeller->bul(ad) : nullptr;
            return m ? m->yaricap : 0.0f;
        }};
    const float egim = std::clamp(gorus.egim, 15.0f, 70.0f);
    const float yakinlik = std::clamp(gorus.yakinlik, 0.8f, 6.0f);
    // Önce görüşü en iyi dolduran yüzden (geniş görüşte uzun kenarı; biraz dönük, derinliği kalsın), sonra nereye
    // döndürülürse oradan çerçevelenir: ada her yönden bütün görünür. Güneş ilk yüzle döner. Eşitlikte ilk yüz.
    float yuz = sabitYuz.value_or(YUZLER[0]);
    float enKisa = sabitYuz ? 0.0f : cercevele(sahne, enBoy, olcu, YUZLER[0], egim).uzaklik;
    for (int i = 1; i < 4 && !sabitYuz; ++i) {
        const float d = cercevele(sahne, enBoy, olcu, YUZLER[i], egim).uzaklik;
        if (d < enKisa) {
            enKisa = d;
            yuz = YUZLER[i];
        }
    }
    Kamera kamera = cercevele(sahne, enBoy, olcu, yuz + gorus.yaw, egim);
    kamera.isikDonusu = yuz - TASARIM_YAW;
    kamera.hx = kamera.hx + gorus.kaydirma.x();
    kamera.hz = kamera.hz + gorus.kaydirma.y();
    kamera.uzaklik = kamera.uzaklik / yakinlik;

    KameraSonucu k;
    const auto goz = kamera.goz();
    k.goz = QVector3D(goz[0], goz[1], goz[2]);
    k.hedef = QVector3D(kamera.hx, kamera.hy, kamera.hz);
    k.uzaklik = kamera.uzaklik;
    k.yaw = kamera.yaw;
    k.egim = kamera.egim;
    k.gorusAcisi = Kamera::GORUS_ACISI;
    k.isikDonusu = kamera.isikDonusu;
    k.yuz = yuz;
    k.yakin = std::max(0.5f, kamera.uzaklik * 0.05f);
    k.uzak = kamera.uzaklik * 4.0f;
    const Matris gorunum = kamera.gorunum();
    const Matris izdusum = perspektif(Kamera::GORUS_ACISI, enBoy, k.yakin, k.uzak);
    k.gorunum = qMatris(gorunum);
    k.izdusum = qMatris(izdusum);
    k.gorunumIzdusum = qMatris(carp(izdusum, gorunum));

    // Kotlin: ForestRenderer.lightMatrices: güneşten, bütün sahneyi tutan dik görüş.
    const QVector3D d = dondur(GUNDUZ_ISIGI.gunesYonu, kamera.isikDonusu);
    const float cx = (sahne.minX + sahne.maxX) / 2.0f;
    const float cz = (sahne.minZ + sahne.maxZ) / 2.0f;
    const float cy = sahne.maxY / 2.0f;
    const float dx = sahne.maxX - sahne.minX;
    const float dz = sahne.maxZ - sahne.minZ;
    const float r = float(std::sqrt(double(dx * dx + dz * dz + sahne.maxY * sahne.maxY))) / 2.0f + 1.0f;
    const Matris gunesBakisi =
        bakis(cx + d.x() * r * 2.0f, cy + d.y() * r * 2.0f, cz + d.z() * r * 2.0f, cx, cy, cz);
    const Matris gunesIzdusumu = dik(-r, r, -r, r, r * 0.5f, r * 3.5f);
    k.gunes = qMatris(carp(gunesIzdusumu, gunesBakisi));
    k.gunesYonu = d;
    k.gunesYaricapi = r;
    return k;
}

std::optional<QVector3D> zeminNoktasi(const KameraSonucu& kamera, QPointF ndc)
{
    const QMatrix4x4 ters = kamera.gorunumIzdusum.inverted();
    const QVector3D yakin = ters.map(QVector3D(float(ndc.x()), float(ndc.y()), -1.0f));
    const QVector3D uzak = ters.map(QVector3D(float(ndc.x()), float(ndc.y()), 1.0f));
    const QVector3D yon = uzak - yakin;
    if (yon.y() > -1e-6f)
        return std::nullopt;
    const float t = (kamera.hedef.y() - yakin.y()) / yon.y();
    return yakin + yon * t;
}

QPointF ndcNoktasi(const KameraSonucu& kamera, const QVector3D& nokta)
{
    const QVector3D n = kamera.gorunumIzdusum.map(nokta);
    return {n.x(), n.y()};
}

std::optional<QRectF> konuKutusu(const KameraSonucu& kamera, const QList<ModelOrnegi>& modeller, QSizeF boyut)
{
    const auto paket = OrmanModelleri::yukle();
    double sol = DBL_MAX, sag = -DBL_MAX, ust = DBL_MAX, alt = -DBL_MAX;
    for (const ModelOrnegi& m : modeller) {
        const OrmanModeli* o = paket ? paket->bul(m.model) : nullptr;
        const float r = (o ? o->yaricap : 0.0f) * m.olcek;
        const float boy = (o ? o->maxY : 0.0f) * m.olcek;
        for (const float y : {m.y - 0.3f, m.y + boy})
            for (const float dx : {-r, r})
                for (const float dz : {-r, r}) {
                    const QVector4D p = kamera.gorunumIzdusum.map(QVector4D(m.x + dx, y, m.z + dz, 1.0f));
                    if (p.w() <= 0.0f)
                        return std::nullopt;
                    const double px = (double(p.x()) / p.w() + 1.0) / 2.0 * boyut.width();
                    const double py = (1.0 - double(p.y()) / p.w()) / 2.0 * boyut.height();
                    sol = std::min(sol, px);
                    sag = std::max(sag, px);
                    ust = std::min(ust, py);
                    alt = std::max(alt, py);
                }
    }
    if (modeller.isEmpty() || sag <= sol || alt <= ust)
        return std::nullopt;
    return QRectF(QPointF(sol, ust), QPointF(sag, alt));
}

QMatrix4x4 yerlesimMatrisi(const QRectF& kutu, QPointF merkez, const QRectF& hedef, qreal carpan, QSizeF boyut)
{
    QMatrix4x4 m;
    if (kutu.isEmpty() || hedef.isEmpty() || boyut.isEmpty())
        return m;
    const double s = std::min(hedef.width() / kutu.width(), hedef.height() / kutu.height()) * carpan;
    // Piksel: p' = s (p − merkez) + hedefin ortası; kırpma uzayında x' = s x + tx, y' = s y + ty (y yukarı).
    const QPointF h = hedef.center();
    const double tx = s - 2.0 * s * merkez.x() / boyut.width() + 2.0 * h.x() / boyut.width() - 1.0;
    const double ty = 1.0 - s + 2.0 * s * merkez.y() / boyut.height() - 2.0 * h.y() / boyut.height();
    m(0, 0) = float(s);
    m(1, 1) = float(s);
    m(0, 3) = float(tx);
    m(1, 3) = float(ty);
    return m;
}

} // namespace kelam::orman
