#include "arayuz/SureIzleyici.h"

#include "cekirdek/HataGunlugu.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/sozluk/KelimeTekrar.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPointerEvent>
#include <QQmlEngine>
#include <QQuickWindow>

#include <algorithm>

namespace kelam {

namespace {

SureIzleyici* g_ornek = nullptr;

bool yalnizDegistirici(int tus)
{
    return tus == Qt::Key_Shift || tus == Qt::Key_Control || tus == Qt::Key_Alt || tus == Qt::Key_AltGr || tus == Qt::Key_Meta
           || tus == Qt::Key_Super_L || tus == Qt::Key_Super_R;
}

} // namespace

SureIzleyici::Baglantilar SureIzleyici::Baglantilar::varsayilan(const QString& dizin)
{
    Baglantilar b;
    b.tekduze = uykusuzTekduzeMs;
    b.duvar = [] { return QDateTime::currentMSecsSinceEpoch(); };
    b.bolge = [] { return kelime_tekrar::yerelDilim(); };
    b.depoKur = [dizin] { return std::make_shared<SureDeposu>(dizin); };
    b.dosyaVar = [dizin] { return SureDeposu::dosyaVar(dizin); };
    return b;
}

SureIzleyici::SureIzleyici(Baglantilar baglantilar, QObject* ebeveyn) : QObject(ebeveyn), b_(std::move(baglantilar)) {}

SureIzleyici::~SureIzleyici()
{
    if (g_ornek == this)
        g_ornek = nullptr;
}

SureIzleyici* SureIzleyici::ornek()
{
    if (!g_ornek)
        g_ornek = new SureIzleyici(Baglantilar::varsayilan(Kaynaklar::veriDizini() + QStringLiteral("/kayit")),
                                   QCoreApplication::instance());
    return g_ornek;
}

void SureIzleyici::ornekAyarla(SureIzleyici* izleyici)
{
    g_ornek = izleyici;
}

SureIzleyici* SureIzleyici::create(QQmlEngine*, QJSEngine*)
{
    SureIzleyici* o = ornek();
    QQmlEngine::setObjectOwnership(o, QQmlEngine::CppOwnership);
    return o;
}

std::shared_ptr<SureDeposu> SureIzleyici::depo()
{
    QMutexLocker k(&depoKilidi_);
    if (!depo_)
        depo_ = b_.depoKur();
    return depo_;
}

bool SureIzleyici::depoKuruldu() const
{
    QMutexLocker k(&depoKilidi_);
    return depo_ != nullptr;
}

QString SureIzleyici::olculenHesap() const
{
    const QMutexLocker k(&depoKilidi_);
    return hesap_;
}

void SureIzleyici::izinDegisti(const QString& hesap, bool acik)
{
    if (!hesap.isEmpty() && !acik) {
        // Bu hesap geri aldı: işleyen görünüm atılır, bilgisayardaki süreleri silinir.
        const bool kapatti = hesap == hesap_;
        if (kapatti)
            sayac_.reset();
        arka_.gonder([this, hesap, kapatti] {
            if (!depoKuruldu() && !b_.dosyaVar())
                return;
            // Kapalı hesabın kalıntı temizliği sırada beklerken okur açtıysa yeni süreleri silinmesin.
            if (kapatti || olculenHesap() != hesap)
                depo()->sil(hesap);
        });
    }
    const QString yeni = acik ? hesap : QString();
    if (yeni == hesap_)
        return;
    bitir();
    {
        const QMutexLocker k(&depoKilidi_);
        hesap_ = yeni;
    }
    sayac_.reset();
    if (!yeni.isEmpty())
        sayac_ = std::make_unique<SureSayaci>(b_.tekduze, b_.duvar, b_.bolge, [this, yeni](const SureParcasi& p) {
            depo()->ekle(yeni, p);
            yazildi_ = true;
        });
    uygula();
}

void SureIzleyici::kaydetmeDegisti(bool kaydediyor)
{
    kaydediyor_ = kaydediyor;
    uygula();
}

void SureIzleyici::ondeAyarla(bool onde)
{
    if (onde == onde_)
        return;
    onde_ = onde;
    onde ? uygula() : bitir();
}

void SureIzleyici::bitir()
{
    if (!sayac_)
        return;
    sayac_->maddeyiBirak();
    sayac_->sayfayiBirak();
    yazildi_ = false;
    depo()->kaydet(true);
}

void SureIzleyici::yuzey(const QObject* sahip, const Yuzey& y)
{
    if (sahip == yuzeySahibi_ && y == yuzey_)
        return;
    const bool maddeVardi = sahip == sonYuzeySahibi_ && !yuzey_.maddeler.isEmpty();
    if (!maddeVardi && !y.maddeler.isEmpty()) {
        HataKaydi::iz(Iz::TdvAcildi);
        yuzeyAyniBakis_ = false;
    }
    yuzeySahibi_ = sonYuzeySahibi_ = sahip;
    yuzey_ = y;
    uygula();
}

void SureIzleyici::yuzeyKalkti(const QObject* sahip)
{
    if (sahip != yuzeySahibi_)
        return;   // kapanan ekran yenisininkini bırakmasın
    yuzeySahibi_ = nullptr;
    uygula();
}

void SureIzleyici::kitapKapandi(const QObject* sahip)
{
    yuzeyKalkti(sahip);
    if (sayac_)
        depo()->kaydet(true);
}

void SureIzleyici::pencere(const QObject* sahip, const QList<TdvMaddesi>& maddeler, bool ayniBakis)
{
    auto it = std::find_if(pencereler_.begin(), pencereler_.end(), [&](const Pencere& p) { return p.sahip == sahip; });
    if (it == pencereler_.end())
        it = pencereler_.insert(pencereler_.end(), Pencere{sahip, {}, false});
    if (it->maddeler.isEmpty() && !maddeler.isEmpty()) {
        HataKaydi::iz(Iz::TdvAcildi);
        it->ayniBakis = ayniBakis;
    }
    it->maddeler = maddeler;
    uygula();
}

void SureIzleyici::pencereKalkti(const QObject* sahip)
{
    if (pencereler_.removeIf([&](const Pencere& p) { return p.sahip == sahip; }) > 0)
        uygula();
}

bool SureIzleyici::tdvGorunuyor(const QString& kimlik) const
{
    const auto var = [&](const QList<TdvMaddesi>& l) {
        return std::any_of(l.cbegin(), l.cend(), [&](const TdvMaddesi& m) { return m.kimlik == kimlik; });
    };
    return (yuzeySahibi_ && var(yuzey_.maddeler))
           || std::any_of(pencereler_.cbegin(), pencereler_.cend(), [&](const Pencere& p) { return var(p.maddeler); });
}

void SureIzleyici::ortu(QObject* pencere, bool acik)
{
    if (ortuler_.contains(pencere) == acik)
        return;
    if (acik) {
        ortuler_ << pencere;
        connect(pencere, &QObject::destroyed, this, [this, pencere] {
            if (ortuler_.removeAll(pencere) > 0)
                uygula();
        });
    } else {
        ortuler_.removeAll(pencere);
        disconnect(pencere, &QObject::destroyed, this, nullptr);
    }
    uygula();
}

void SureIzleyici::bolgeAyarla(QQuickItem* oge, Yer yer)
{
    if (!oge)
        return;
    bolgeler_.removeIf([&](const auto& b) { return !b.first || b.first == oge; });
    bolgeler_.append({oge, yer});
    // Not alanı ekrandan kalkınca okur sayfadadır (kapatma düğmesi bölgenin içindeydi).
    if (yer == Not)
        connect(oge, &QQuickItem::visibleChanged, this, [this, oge] {
            if (!oge->isVisible() && yer_ == Not)
                yerAyarla(Sayfa);
        });
}

void SureIzleyici::pencereyiIzle(QWindow* pencere)
{
    if (pencere_ == pencere)
        return;
    if (pencere_) {
        pencere_->removeEventFilter(this);
        disconnect(pencere_, nullptr, this, nullptr);
    }
    disconnect(qGuiApp, &QGuiApplication::focusWindowChanged, this, nullptr);
    disconnect(qGuiApp, &QGuiApplication::focusObjectChanged, this, nullptr);
    pencere_ = pencere;
    if (pencere) {
        pencere->installEventFilter(this);
        connect(pencere, &QWindow::visibilityChanged, this, &SureIzleyici::ondeHesapla);
        connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &SureIzleyici::ondeHesapla);
        connect(qGuiApp, &QGuiApplication::focusObjectChanged, this, &SureIzleyici::odagiIzle);
    }
    odagiIzle(pencere ? QGuiApplication::focusObject() : nullptr);
    ondeHesapla();
}

void SureIzleyici::odagiIzle(QObject* nesne)
{
    if (odak_ == nesne)
        return;
    if (odak_ && odak_ != pencere_)
        odak_->removeEventFilter(this);
    odak_ = nesne;
    if (nesne && nesne != pencere_)
        nesne->installEventFilter(this);
}

void SureIzleyici::ondeHesapla()
{
    ondeAyarla(pencere_ && QGuiApplication::focusWindow() == pencere_ && pencere_->isVisible()
               && !(pencere_->windowStates() & Qt::WindowMinimized));
}

bool SureIzleyici::eventFilter(QObject* nesne, QEvent* olay)
{
    if (nesne != pencere_ && (nesne != odak_ || olay->type() != QEvent::InputMethod))
        return false;
    std::optional<Yer> yer;
    switch (olay->type()) {
    case QEvent::InputMethod: {
        // Ölü tuş ve giriş yöntemi: tuş pencereye uğramadan odaktaki alana yazı olarak gelir. Boş olay (alan sıfırlandı) tuş değildir.
        const auto* e = static_cast<QInputMethodEvent*>(olay);
        const auto* oge = qobject_cast<QQuickItem*>(nesne);
        if (!oge || oge->window() != pencere_ || (e->preeditString().isEmpty() && e->commitString().isEmpty()))
            return false;
        yer = ogeninYeri(oge);
        break;
    }
    case QEvent::KeyPress: {
        if (yalnizDegistirici(static_cast<QKeyEvent*>(olay)->key()))
            return false;   // Alt+Tab: okur bir yere dönmedi
        const auto* p = qobject_cast<QQuickWindow*>(pencere_);
        yer = ogeninYeri(p ? p->activeFocusItem() : nullptr);
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
    case QEvent::NativeGesture: {
        const auto* e = static_cast<QPointerEvent*>(olay);
        if (e->pointCount() > 0)
            yer = noktaninYeri(e->points().constFirst().position());
        break;
    }
    case QEvent::MouseMove:
    case QEvent::TouchUpdate:
        break;
    default:
        return false;
    }
    if (sayac_)
        sayac_->etkinlik();
    // Örten pencerede (büyük madde, görünüm paneli) dokunulan yer altındakinin değildir.
    if (yer && pencereler_.isEmpty() && ortuler_.isEmpty())
        yerAyarla(*yer);
    return false;
}

SureIzleyici::Yer SureIzleyici::ogeninYeri(const QQuickItem* oge) const
{
    for (; oge; oge = oge->parentItem())
        for (const auto& [o, yer] : bolgeler_)
            if (o == oge)
                return yer;
    return Sayfa;
}

SureIzleyici::Yer SureIzleyici::noktaninYeri(const QPointF& nokta) const
{
    const QQuickItem* icteki = nullptr;
    for (const auto& [o, yer] : bolgeler_) {
        if (o && o->window() == pencere_ && o->isVisible() && o->contains(o->mapFromScene(nokta))
            && (!icteki || icteki->isAncestorOf(o)))
            icteki = o;
    }
    return ogeninYeri(icteki);
}

void SureIzleyici::yerAyarla(Yer yer)
{
    if (yer == yer_)
        return;
    yer_ = yer;
    uygula();
}

void SureIzleyici::uygula()
{
    if (!sayac_)
        return;
    QList<SayfaYeri> sayfalar;
    const QList<TdvMaddesi>* maddeler = nullptr;
    bool* ayniBakis = nullptr;
    if (onde_ && kaydediyor_) {
        if (!pencereler_.isEmpty()) {
            maddeler = &pencereler_.last().maddeler;
            ayniBakis = &pencereler_.last().ayniBakis;
        } else if (ortuler_.isEmpty() && yuzeySahibi_) {
            sayfalar = yuzey_.sayfalar;
            if (yer_ == Sozluk) {
                maddeler = &yuzey_.maddeler;
                ayniBakis = &yuzeyAyniBakis_;
            }
        }
    }
    const bool madde = maddeler && !maddeler->isEmpty();
    if (!madde)
        sayac_->maddeyiBirak();
    sayac_->beklet(yer_ == Not && pencereler_.isEmpty());
    sayac_->sayfa(sayfalar);
    if (madde) {
        sayac_->maddeler(*maddeler, *ayniBakis);
        *ayniBakis = true;   // kapanmadan sayfaya ya da arkaya geçip dönmek yeni bakış değildir
    }
    if (yazildi_) {
        yazildi_ = false;
        depo()->kaydet(false);
    }
}

} // namespace kelam
