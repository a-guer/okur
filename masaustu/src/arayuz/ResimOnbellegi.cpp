#include "arayuz/ResimOnbellegi.h"

#include <QCoreApplication>
#include <QFile>
#include <QImageIOHandler>
#include <QImageReader>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSemaphore>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace kelam {

ResimOnbellegi* ResimOnbellegi::ornek()
{
    static ResimOnbellegi* o = [] {
        auto* r = new ResimOnbellegi;   // süreç sonuna dek (GUI iş parçacığında kurulur)
        if (QCoreApplication* uygulama = QCoreApplication::instance())
            QObject::connect(uygulama, &QCoreApplication::aboutToQuit, r, &ResimOnbellegi::durdur);
        return r;
    }();
    return o;
}

ResimOnbellegi::ResimOnbellegi(qint64 sinirBayt, QObject* ebeveyn) : QObject(ebeveyn)
{
    onbellek_.setMaxCost(sinirBayt);
    havuz_.setMaxThreadCount(2);
    havuz_.setObjectName(QStringLiteral("kelam-resim"));
}

ResimOnbellegi::~ResimOnbellegi()
{
    durdur();   // süren çözme bu nesneye dönmeden bitmeli (kuyruktaki olaylar nesneyle silinir)
}

void ResimOnbellegi::durdur()
{
    havuz_.clear();
    havuz_.waitForDone();
}

void ResimOnbellegi::unut(const QString& yolOneki)
{
    if (yolOneki.isEmpty())
        return;
    for (const QString& a : onbellek_.keys())
        if (a.startsWith(yolOneki))
            onbellek_.remove(a);
    for (auto it = basarisiz_.begin(); it != basarisiz_.end();)
        it = it->startsWith(yolOneki) ? basarisiz_.erase(it) : std::next(it);
}

QString ResimOnbellegi::anahtar(const QString& yol, QSize boyut)
{
    return yol + u'|' + QString::number(boyut.width()) + u'x' + QString::number(boyut.height());
}

QImage ResimOnbellegi::al(const QString& yol, QSize boyut)
{
    if (yol.isEmpty())
        return {};
    const QString a = anahtar(yol, boyut);
    if (const QImage* r = onbellek_.object(a))   // object() kullanım sırasını tazeler (LRU)
        return *r;
    if (suren_.contains(a) || basarisiz_.contains(a))
        return {};
    suren_.insert(a);
    ++cozmeSayisi_;
    havuz_.start([this, yol, boyut] {
        const QImage r = coz(yol, boyut);
        QMetaObject::invokeMethod(this, [this, yol, boyut, r] { bitti(yol, boyut, r); }, Qt::QueuedConnection);
    });
    return {};
}

void ResimOnbellegi::bitti(const QString& yol, QSize boyut, const QImage& resim)
{
    const QString a = anahtar(yol, boyut);
    suren_.remove(a);
    if (resim.isNull()) {
        basarisiz_.insert(a);
        emit basarisiz(yol);
        return;
    }
    // Sınırdan büyük tek resim (QCache onu eklemeden silerdi; "hazır" deyip önbelleğe koymamak her al()'da yeniden
    // çözme döngüsü kurardı: I2) sınırın yarısına sığacak kadar küçültülüp eklenir.
    QImage r = resim;
    if (r.sizeInBytes() > onbellek_.maxCost()) {
        const double o = std::sqrt(double(onbellek_.maxCost()) / 2 / double(r.sizeInBytes()));
        r = r.scaled(std::max(1, int(r.width() * o)), std::max(1, int(r.height() * o)), Qt::KeepAspectRatio,
                     Qt::SmoothTransformation);
    }
    onbellek_.insert(a, new QImage(r), r.sizeInBytes());
    emit hazir(yol, boyut);
}

bool ResimOnbellegi::basarisizMi(const QString& yol, QSize boyut) const
{
    return basarisiz_.contains(anahtar(yol, boyut));
}

namespace {

QSemaphore& tamCozumSirasi()
{
    static QSemaphore s(1);
    return s;
}
std::atomic<int> surenTamCozum{0}, enCokTamCozum{0};

} // namespace

int ResimOnbellegi::enCokEszamanliTamCozum() { return enCokTamCozum.load(); }
void ResimOnbellegi::eszamanliTamCozumSifirla() { enCokTamCozum.store(surenTamCozum.load()); }

QByteArray ResimOnbellegi::beyazListeBicimi(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QByteArray b = f.read(12);
    if (b.startsWith("\x89PNG\r\n\x1a\n"))
        return "png";
    if (b.startsWith("\xff\xd8\xff"))
        return "jpeg";
    if (b.startsWith("GIF87a") || b.startsWith("GIF89a"))
        return "gif";
    if (b.size() == 12 && b.startsWith("RIFF") && b.mid(8) == "WEBP")
        return "webp";
    return {};
}

bool ResimOnbellegi::boyutKabul(QSize saklanan)
{
    return saklanan.isValid() && !saklanan.isEmpty() && saklanan.width() <= KENAR_AZAMI
           && saklanan.height() <= KENAR_AZAMI && qint64(saklanan.width()) * saklanan.height() <= PIKSEL_AZAMI;
}

QImage ResimOnbellegi::sirayliOku(QImageReader& okuyucu, QSize saklanan)
{
    const bool kuculur = okuyucu.format() == "jpeg" && okuyucu.scaledSize().isValid();   // DCT ölçekleme
    if (kuculur || qint64(saklanan.width()) * saklanan.height() * 4 <= TAM_COZUM_BAYT)
        return okuyucu.read();
    tamCozumSirasi().acquire();
    const QSemaphoreReleaser birak(tamCozumSirasi());
    const int n = ++surenTamCozum;
    for (int e = enCokTamCozum.load(); n > e && !enCokTamCozum.compare_exchange_weak(e, n);) {
    }
    QImage r = okuyucu.read();
    --surenTamCozum;
    return r;
}

QImage ResimOnbellegi::coz(const QString& yol, QSize boyut)
{
    const QByteArray bicim = beyazListeBicimi(yol);
    if (bicim.isEmpty())
        return {};
    QImageReader okuyucu(yol, bicim);
    okuyucu.setDecideFormatFromContent(false);   // imzadan anlaşılan biçimin çözücüsü; başka çözücü denenmez
    okuyucu.setAutoTransform(true);
    const QSize saklanan = okuyucu.size();   // dosyadaki eksenlerde (yön uygulanmadan)
    if (!boyutKabul(saklanan))
        return {};
    const bool dik = okuyucu.transformation().testFlag(QImageIOHandler::TransformationRotate90);
    const QSize dogal = dik ? saklanan.transposed() : saklanan;   // görünen eksenlerde
    QSize hedef = dogal;
    if (boyut.isValid() && !boyut.isEmpty()) {
        // İstenen kutuya oranı koruyarak sığar; büyütmez.
        const double o = std::min({1.0, double(boyut.width()) / dogal.width(), double(boyut.height()) / dogal.height()});
        hedef = QSize(std::max(1, int(std::lround(dogal.width() * o))), std::max(1, int(std::lround(dogal.height() * o))));
    }
    if (hedef != dogal)
        okuyucu.setScaledSize(dik ? hedef.transposed() : hedef);   // ölçek yön uygulanmadan önce, dosyanın eksenlerinde
    QImage r = sirayliOku(okuyucu, saklanan);
    if (r.isNull())
        return {};
    if (r.size() != hedef)   // çözücü ölçeği yuvarladıysa
        r = r.scaled(hedef, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return r;
}

KitapResmi::KitapResmi(QQuickItem* ebeveyn) : QQuickItem(ebeveyn)
{
    setFlag(ItemHasContents);
    connect(ResimOnbellegi::ornek(), &ResimOnbellegi::hazir, this, [this](const QString& yol, QSize) {
        if (yol == yol_ && durum_ == Yukleniyor)
            iste();
    });
    connect(ResimOnbellegi::ornek(), &ResimOnbellegi::basarisiz, this, [this](const QString& yol) {
        if (yol == yol_ && durum_ == Yukleniyor)
            iste();
    });
}

void KitapResmi::setYol(const QString& yol)
{
    if (yol == yol_)
        return;
    yol_ = yol;
    emit yolDegisti();
    iste();
}

QSize KitapResmi::tamEkranIstegi(QSize istek)
{
    if (!istek.isValid() || istek.isEmpty())
        return istek;
    constexpr double KENAR = 8192;
    const double piksel = double(ResimOnbellegi::SINIR_BAYT) / 2 / 4;
    const double o = std::min({1.0, KENAR / istek.width(), KENAR / istek.height(),
                               std::sqrt(piksel / (double(istek.width()) * istek.height()))});
    return o >= 1.0 ? istek : QSize(std::max(1, int(istek.width() * o)), std::max(1, int(istek.height() * o)));
}

void KitapResmi::setIstenen(QSize istek)
{
    const QSize boyut = tamEkranIstegi(istek);
    if (boyut == istenen_)
        return;
    istenen_ = boyut;
    emit istenenDegisti();
    iste();
}

void KitapResmi::iste()
{
    QImage r;
    Durum d = Yok;
    const QString anahtar = yol_ + u'|' + QString::number(istenen_.width()) + u'x' + QString::number(istenen_.height());
    if (!yol_.isEmpty() && istenen_.isValid() && !istenen_.isEmpty()) {
        if (anahtar == resimAnahtari_ && !resim_.isNull())
            return;   // elde: önbellekten düşmüş olsa da yeniden istenmez (I1/I2 döngüsü)
        ResimOnbellegi* o = ResimOnbellegi::ornek();
        r = o->al(yol_, istenen_);
        d = !r.isNull() ? Hazir : o->basarisizMi(yol_, istenen_) ? Hata : Yukleniyor;
    }
    resimAnahtari_ = r.isNull() ? QString() : anahtar;
    if (d == durum_ && r.cacheKey() == resim_.cacheKey())
        return;
    resim_ = r;
    durum_ = d;
    dokuKirli_ = true;
    emit durumDegisti();
    suzgeciGuncelle();
    update();
}

void KitapResmi::setOlcek(qreal o)
{
    if (o == olcek_)
        return;
    olcek_ = o;
    emit olcekDegisti();
    suzgeciGuncelle();
}

void KitapResmi::geometryChange(const QRectF& yeni, const QRectF& eski)
{
    QQuickItem::geometryChange(yeni, eski);
    if (yeni.width() != eski.width())
        suzgeciGuncelle();
}

void KitapResmi::suzgeciGuncelle()
{
    const bool k = !resim_.isNull() && keskinMi(width(), resim_.width(), olcek_);
    if (k == keskin_)
        return;
    keskin_ = k;
    emit keskinDegisti();
    update();
}

QSGNode* KitapResmi::updatePaintNode(QSGNode* eski, UpdatePaintNodeData*)
{
    auto* d = static_cast<QSGImageNode*>(eski);
    if (resim_.isNull() || !window()) {
        delete d;
        return nullptr;
    }
    if (!d) {
        d = window()->createImageNode();
        d->setOwnsTexture(true);
        d->setFiltering(QSGTexture::Linear);
        dokuKirli_ = true;
    }
    if (dokuKirli_) {
        d->setTexture(window()->createTextureFromImage(resim_));   // eskisi düğümün (setOwnsTexture) silinir
        dokuKirli_ = false;
    }
    // Yalnız kullanıcı 3×'in ötesine yakınlaştırınca ve resim mantıksal pikselde 3 katından çok büyükken keskin piksel
    // (keskinMi); varsayılan sığdırma her ekranda doğrusal.
    d->setFiltering(keskin_ ? QSGTexture::Nearest : QSGTexture::Linear);
    d->setRect(boundingRect());
    return d;
}

} // namespace kelam
