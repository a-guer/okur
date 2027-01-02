#include "arayuz/orman/OrmanOgesi.h"

#include "arayuz/orman/OrmanCizici.h"

#include <QDebug>
#include <QList>
#include <QQuickWindow>
#include <QWheelEvent>
#include <QSGRendererInterface>

#include <algorithm>

namespace kelam {

namespace {

// Kotlin ForestTextureView.FRAME_MILLIS: rüzgâr yavaştır, karelerin yarısı pilin yarısı.
constexpr int KARE_MS = 33;

// Pencere yokken ön tahmin: sahne grafiğinin isteyeceği API. Asıl karar pencerenin kendi arayüzünden
// (pencereyiDenetle): GL'siz bir makinede OpenGL istenir ama pencere yazılım arka ucuna düşer.
bool rhiIstenir()
{
    return QSGRendererInterface::isApiRhiBased(QQuickWindow::graphicsApi());
}

bool qtUyumluMu()
{
    static const bool uyumlu = [] {
        const QString calisan = QString::fromLatin1(qVersion());
        const bool u = OrmanOgesi::qtSurumuUyumlu(calisan);
        if (!u)
            qWarning().noquote() << QStringLiteral("Okur Qt %1 ile derlendi, Qt %2 ile çalışıyor: orman çizilmiyor. "
                                                   "Okur'u bu Qt ile yeniden derleyin.")
                                        .arg(QStringLiteral(QT_VERSION_STR), calisan);
        return u;
    }();
    return uyumlu;
}

} // namespace

bool OrmanOgesi::qtSurumuUyumlu(QStringView calisan, int ana, int ara)
{
    const QList<QStringView> parcalar = calisan.split(u'.');
    if (parcalar.size() < 2)
        return false;
    bool anaTamam = false, araTamam = false;
    const int calisanAna = parcalar.at(0).toInt(&anaTamam);
    const int calisanAra = parcalar.at(1).toInt(&araTamam);
    return anaTamam && araTamam && calisanAna == ana && calisanAra == ara;
}

OrmanOgesi::OrmanOgesi(QQuickItem* ebeveyn)
    : QQuickRhiItem(ebeveyn), qtUyumlu_(qtUyumluMu())
{
    setSampleCount(4);
    setAlphaBlending(true);
    if (!qtUyumlu_)
        setFlag(ItemHasContents, false);   // çizici (QRhi) hiç kurulmasın
    cizilebilir_ = qtUyumlu_ && rhiIstenir();
    kare_.setInterval(KARE_MS);
    connect(&kare_, &QTimer::timeout, this, &QQuickItem::update);
}

OrmanOgesi::~OrmanOgesi() = default;

QVariant OrmanOgesi::sahne() const
{
    return sahne_ ? QVariant::fromValue(OrmanSahnesiKutusu{sahne_}) : QVariant();
}

void OrmanOgesi::setSahne(const QVariant& sahne)
{
    std::shared_ptr<const orman::OrmanSahnesi> yeni;
    if (sahne.canConvert<OrmanSahnesiKutusu>())
        yeni = sahne.value<OrmanSahnesiKutusu>().sahne;
    if (yeni == sahne_)
        return;
    sahne_ = std::move(yeni);
    yuzuYenidenSec();
    yerlesimiYenile();
    emit sahneDegisti();
    update();
}

void OrmanOgesi::gorusAyarla(const orman::OrmanGorusu& gorus)
{
    if (gorus.tur == gorus_.tur && gorus.yaw == gorus_.yaw && gorus.egim == gorus_.egim &&
        gorus.yakinlik == gorus_.yakinlik && gorus.kaydirma == gorus_.kaydirma)
        return;
    gorus_ = gorus;
    emit gorusDegisti();
    update();
}

void OrmanOgesi::setTur(int tur)
{
    orman::OrmanGorusu g = gorus_;
    g.tur = static_cast<orman::OrmanGorusu::Tur>(std::clamp(tur, int(orman::OrmanGorusu::Ada),
                                                            int(orman::OrmanGorusu::Fidan)));
    if (g.tur != gorus_.tur)
        yerlesimiYenile();
    gorusAyarla(g);
}

void OrmanOgesi::setYaw(qreal yaw)
{
    orman::OrmanGorusu g = gorus_;
    g.yaw = float(yaw);
    gorusAyarla(g);
}

void OrmanOgesi::setEgim(qreal egim)
{
    orman::OrmanGorusu g = gorus_;
    g.egim = float(egim);
    gorusAyarla(g);
}

void OrmanOgesi::setYakinlik(qreal yakinlik)
{
    orman::OrmanGorusu g = gorus_;
    g.yakinlik = float(yakinlik);
    gorusAyarla(g);
}

void OrmanOgesi::setKaydirma(const QVector2D& kaydirma)
{
    orman::OrmanGorusu g = gorus_;
    g.kaydirma = kaydirma;
    gorusAyarla(g);
}

void OrmanOgesi::ilkGorunus()
{
    orman::OrmanGorusu g;
    g.tur = gorus_.tur;
    gorusAyarla(g);
    yuzuYenidenSec();
    update();
}

void OrmanOgesi::yuzuYenidenSec()
{
    yuzSecilecek_ = true;
    polish();
}

void OrmanOgesi::yuzuSec()
{
    if (!yuzSecilecek_ || !sahne_ || width() <= 0 || height() <= 0)
        return;
    yuzSecilecek_ = false;
    // Kotlin seçimi (o anki eğimle), sonra sabit.
    const float yuz = orman::kameraKur(*sahne_, gorus_, float(width() / height())).yuz;
    sabitYuz_ = yuz;
    yerlesimKirli_ = true;
    update();
    if (yuz_ != qreal(yuz)) {
        yuz_ = qreal(yuz);
        emit yuzDegisti();
    }
}

void OrmanOgesi::updatePolish()
{
    QQuickRhiItem::updatePolish();
    yuzuSec();
    yerlesimiHesapla();
}

void OrmanOgesi::geometryChange(const QRectF& yeni, const QRectF& eski)
{
    QQuickRhiItem::geometryChange(yeni, eski);
    if (yeni.size() != eski.size())
        yerlesimiYenile();
    if (yuzSecilecek_)
        polish();
}

QRectF OrmanOgesi::sahneSiniri() const
{
    if (!sahne_)
        return {};
    return QRectF(QPointF(sahne_->minX, sahne_->minZ), QPointF(sahne_->maxX, sahne_->maxZ));
}

void OrmanOgesi::setCerceveAlani(const QRectF& alan)
{
    if (alan == cerceveAlani_)
        return;
    cerceveAlani_ = alan;
    yerlesimiYenile();
    emit yerlesimDegisti();
}

void OrmanOgesi::setCerceveCarpani(qreal carpan)
{
    if (carpan == cerceveCarpani_)
        return;
    cerceveCarpani_ = carpan;
    yerlesimiYenile();
    emit yerlesimDegisti();
}

void OrmanOgesi::setCizilenOrtada(bool ortada)
{
    if (ortada == cizilenOrtada_)
        return;
    cizilenOrtada_ = ortada;
    yerlesimiYenile();
    emit yerlesimDegisti();
}

void OrmanOgesi::yerlesimiYenile()
{
    yerlesimKirli_ = true;
    polish();
    update();
}

void OrmanOgesi::yerlesimiHesapla()
{
    yuzuSec();
    if (!yerlesimKirli_ || yuzSecilecek_)
        return;
    yerlesimKirli_ = false;
    QMatrix4x4 m;
    if (sahne_ && !cerceveAlani_.isEmpty() && width() > 0 && height() > 0) {
        // Tuvalin kuralı ilk görünüşe göre: kullanıcının o anki görüşünden bağımsız (sürüklemede sabit).
        orman::OrmanGorusu ilk;
        ilk.tur = gorus_.tur;
        const QSizeF boyut = size();
        const orman::KameraSonucu k = orman::kameraKur(*sahne_, ilk, float(width() / height()), sabitYuz_);
        const auto kutu = orman::konuKutusu(k, sahne_->cerceve, boyut);
        const auto cizilen = cizilenOrtada_ ? orman::konuKutusu(k, sahne_->ornekler, boyut) : kutu;
        if (kutu && cizilen)
            m = orman::yerlesimMatrisi(*kutu, cizilen->center(), cerceveAlani_, cerceveCarpani_, boyut);
    }
    if (m != yerlesim_) {
        yerlesim_ = m;
        update();
    }
}

std::optional<orman::KameraSonucu> OrmanOgesi::kamera()
{
    yerlesimiHesapla();
    if (!sahne_ || width() <= 0 || height() <= 0)
        return std::nullopt;
    orman::KameraSonucu k = orman::kameraKur(*sahne_, gorus_, float(width() / height()), sabitYuz_);
    // Etkileşim ekrandaki yerleşimi görür: imleç altındaki nokta çizildiği yerdeki noktadır.
    k.gorunumIzdusum = yerlesim_ * k.gorunumIzdusum;
    return k;
}

QVariant OrmanOgesi::zeminNoktasi(qreal x, qreal y)
{
    const auto k = kamera();
    if (!k)
        return {};
    const auto p = orman::zeminNoktasi(*k, QPointF(2 * x / width() - 1, 1 - 2 * y / height()));
    return p ? QVariant::fromValue(*p) : QVariant();
}

QVariant OrmanOgesi::ekranNoktasi(const QVector3D& nokta)
{
    const auto k = kamera();
    if (!k)
        return {};
    const QPointF n = orman::ndcNoktasi(*k, nokta);
    return QVariant::fromValue(QPointF((n.x() + 1) / 2 * width(), (1 - n.y()) / 2 * height()));
}

void OrmanOgesi::setGece(bool gece)
{
    if (gece == gece_)
        return;
    gece_ = gece;
    emit geceDegisti();
    update();
}

void OrmanOgesi::setCanli(bool canli)
{
    if (canli == canli_)
        return;
    if (canli) {
        // Kaldığı yerden sürer: durmuş zamana yeni saatin geçen süresi eklenir.
        saat_.start();
        kare_.start();
    } else {
        durmusZaman_ = zaman();
        kare_.stop();
    }
    canli_ = canli;
    emit canliDegisti();
    update();
}

float OrmanOgesi::zaman() const
{
    if (!canli_ || !saat_.isValid())
        return durmusZaman_;
    return durmusZaman_ + float(saat_.elapsed()) / 1000.0f;
}

void OrmanOgesi::cizilebilirAyarla(bool cizilebilir, bool hata)
{
    const bool onceki = this->cizilebilir();
    cizilebilir_ = cizilebilir;
    cizicininHatasi_ = hata;
    if (this->cizilebilir() != onceki)
        emit cizilebilirDegisti();
}

void OrmanOgesi::ciziciDurumu(bool basarili)
{
    // synchronize'dan (çizim iş parçacığı): bildirim GUI iş parçacığına sıralanır; öğe silinirse düşer.
    QMetaObject::invokeMethod(
        this, [this, basarili] { cizilebilirAyarla(cizilebilir_, !basarili); }, Qt::QueuedConnection);
}

void OrmanOgesi::pencereyiDenetle()
{
    const QQuickWindow* p = window();
    if (!p)
        return;
    // rendererInterface()->graphicsApi() pencere kurulur kurulmaz geçerlidir (Qt belgesi) ve düşülen arka ucu söyler.
    // Qt sürümü uyumsuzsa QRhi'li pencerede de çizilmez (qtSurumuUyumlu).
    const bool rhiVar = qtUyumlu_ && QSGRendererInterface::isApiRhiBased(p->rendererInterface()->graphicsApi());
    // QRhi'siz pencerede içerik yok: QQuickRhiItem görünmezken bile düğüm kurmaya çalışıp her pencerede "No QRhi
    // found" uyarısı veriyordu.
    setFlag(ItemHasContents, rhiVar);
    cizilebilirAyarla(rhiVar, cizicininHatasi_);
}

void OrmanOgesi::itemChange(ItemChange degisim, const ItemChangeData& veri)
{
    QQuickRhiItem::itemChange(degisim, veri);
    if (degisim != ItemSceneChange)
        return;
    disconnect(pencereBaglantisi_);
    if (pencere_)
        pencere_->removeEventFilter(this);
    pencere_ = veri.window;
    if (!veri.window)
        return;
    veri.window->installEventFilter(this);
    // Sahne grafiği kurulunca (çizim iş parçacığında yayılır) yeniden bakılır: asıl arka uç o an kesindir.
    pencereBaglantisi_ = connect(veri.window, &QQuickWindow::sceneGraphInitialized, this,
                                 &OrmanOgesi::pencereyiDenetle, Qt::QueuedConnection);
    pencereyiDenetle();
}

bool OrmanOgesi::eventFilter(QObject* nesne, QEvent* olay)
{
    if (olay->type() == QEvent::Wheel)
        tekerlekZamani_ = static_cast<QWheelEvent*>(olay)->timestamp();   // yalnız kaydedilir; olay öğelere gider
    return QQuickRhiItem::eventFilter(nesne, olay);
}

QQuickRhiItemRenderer* OrmanOgesi::createRenderer()
{
    return new orman::OrmanCizici;
}

} // namespace kelam
