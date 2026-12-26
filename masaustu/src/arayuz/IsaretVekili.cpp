#include "arayuz/IsaretVekili.h"

#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"

#include <QCoreApplication>
#include <QJSEngine>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcIsaretVekili, "kelam.isaret.vekil")

namespace kelam {

IsaretVekili* IsaretVekili::ornek()
{
    // Uygulama nesnesinin çocuğu (VeriVekili gibi).
    static QPointer<IsaretVekili> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new IsaretVekili(VeriVekili::ornek(), QCoreApplication::instance());
    }
    return tek;
}

IsaretVekili* IsaretVekili::create(QQmlEngine*, QJSEngine*)
{
    IsaretVekili* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

IsaretVekili::IsaretVekili(VeriVekili* veri, QObject* ebeveyn) : QObject(ebeveyn), veri_(veri)
{
    Q_ASSERT(veri);
    connect(veri, &VeriVekili::isaretOzeti, this, &IsaretVekili::anlikGoruntu);
    connect(veri, &VeriVekili::hazirDegisti, this, [this] {
        if (veri_ && !veri_->hazir())
            bosalt();   // veri iş parçacığı durdu: kuyruktaki yazımlar o oturumla gitti
    });
    // Sonradan kurulduysa (veri iş parçacığı zaten hazır) özet ayrıca istenir.
    if (veri->hazir())
        veri->isaretOzetiIste();
}

IsaretVekili::~IsaretVekili() = default;

void IsaretVekili::anlikGoruntu(const IsaretOzeti& ozet)
{
    taban_ = ozet;
    ozetVar_ = true;
    // Anlık görüntünün kapsadığı yazımlar bırakılır; kalanlar onun üstüne yeniden uygulanır (iki kez uygulanmaz).
    // Başka veri oturumunun bekleyenleri de düşer (SozlukVekili::anlikGoruntu).
    const quint64 nesil = veri_ ? veri_->nesil() : 0;
    bekleyen_.removeIf([&](const Bekleyen& b) { return b.nesil != nesil || b.yazim.sira <= ozet.sonYazim; });
    yenidenKur();
}

void IsaretVekili::yenidenKur()
{
    gorunen_ = taban_;
    for (const Bekleyen& b : std::as_const(bekleyen_))
        gorunen_.iyimserUygula(b.yazim);
    ++surum_;
    emit ozetDegisti();
}

void IsaretVekili::bosalt()
{
    taban_ = IsaretOzeti();
    ozetVar_ = false;
    bekleyen_.clear();
    yenidenKur();
}

bool IsaretVekili::yaz(IsaretYazimi y, std::function<void(VeriServisi*, quint64, quint64)> planYazici)
{
    // Hazır değilken (açılıyor ya da depo açılamadı) yazım kuyruğa girmez: bekleyende kalıp sonraki oturumda iki kez
    // uygulanmasın (SozlukVekili::yaz).
    VeriServisi* s = veri_ && veri_->hazir() ? veri_->servis() : nullptr;
    if (!s) {
        qCWarning(lcIsaretVekili) << "Veri iş parçacığı hazır değil; işaret yazımı düştü.";
        return false;
    }
    y.sira = ++sira_;
    const quint64 sira = y.sira;
    // Genel denetim K2: GUI'nin bildiği hesap nesli; hesap arada değişip önceki hesabın verisi silindiyse yazılmaz.
    const quint64 h = veri_->hesapNesli();
    if (planYazici)
        QMetaObject::invokeMethod(s, [s, sira, h, f = std::move(planYazici)] { f(s, sira, h); }, Qt::QueuedConnection);
    else if (!y.plan.bos())
        QMetaObject::invokeMethod(s, [s, sira, h, plan = y.plan] { s->isaretPlaniYaz(sira, plan, h); },
                                  Qt::QueuedConnection);
    if (y.yerImi)
        QMetaObject::invokeMethod(s, [s, sira, h, yer = *y.yerImi] { s->yerImiYaz(sira, yer, h); }, Qt::QueuedConnection);
    if (!y.silinenYerImi.isEmpty())
        QMetaObject::invokeMethod(s, [s, sira, h, anahtar = y.silinenYerImi] { s->yerImiSil(sira, anahtar, h); },
                                  Qt::QueuedConnection);
    gorunen_.iyimserUygula(y);
    bekleyen_.append(Bekleyen{std::move(y), veri_->nesil()});
    ++surum_;
    emit ozetDegisti();
    return true;
}

void IsaretVekili::planUygula(const IsaretPlani& plan)
{
    if (plan.bos())
        return;
    IsaretYazimi y;
    y.plan = plan;
    yaz(std::move(y));
}

quint64 IsaretVekili::notYaz(const anytype::DefterYazimi& d)
{
    if (d.anahtar.isEmpty() || d.plan.bos())
        return 0;
    IsaretYazimi y;
    y.plan = d.plan;
    // Hesap nesli yaz()'dan gelir (genel denetim K2; ileri birleşme m1): önceki hesabın yazımı yeni hesaba gitmez.
    if (!yaz(std::move(y), [d](VeriServisi* s, quint64 sira, quint64 h) { s->defterNotuYaz(sira, d, h); }))
        return 0;
    const quint64 sira = sira_;
    sonNotYazimi_.insert(d.anahtar, sira);
    emit defterNotuIstendi(d);
    return sira;
}

void IsaretVekili::yazimDustu(quint64 sira)
{
    if (bekleyen_.removeIf([&](const Bekleyen& b) { return b.yazim.sira == sira; }))
        yenidenKur();
}

void IsaretVekili::yerImiYaz(const YerImi& yer)
{
    if (yer.anahtar.isEmpty())
        return;   // IsaretYazici yazmaz: kuyruğa da girmez
    IsaretYazimi y;
    y.yerImi = yer;
    yaz(std::move(y));
}

void IsaretVekili::yerImiSil(const QString& anahtar)
{
    if (anahtar.isEmpty())
        return;
    IsaretYazimi y;
    y.silinenYerImi = anahtar;
    yaz(std::move(y));
}

} // namespace kelam
