#include "arayuz/IsaretVekili.h"

#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"

#include <QCoreApplication>
#include <QJSEngine>
#include <QLoggingCategory>

#include <algorithm>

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
    // Ardında yenisi olan düşmüş yazımı modeller geri almaz; özette kalsaydı sonuncusu da düşünce not kayıtlı sanılırdı.
    connect(veri, &VeriVekili::defterNotuYazilamadi, this,
            [this](const QString&, const QString& anahtar, const QString&, const QString&, const QString&, const QString&,
                   const QStringList&, quint64 yazim) {
                if (sonNotYazimi(anahtar) > yazim)
                    yazimDustu(yazim);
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
    const bool defterNotu = bool(planYazici);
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
    for (const Isaret& i : std::as_const(y.plan.silinen)) {   // özet yayılmadan önce bilinsin
        sonNotYazimi_.insert(i.anahtar, sira);
        sonSilme_.insert(i.anahtar, sira);
    }
    gorunen_.iyimserUygula(y);
    bekleyen_.append(Bekleyen{std::move(y), veri_->nesil(), defterNotu});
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

quint64 IsaretVekili::yoldakiNotYazimi(const QString& anahtar) const
{
    const quint64 son = sonNotYazimi(anahtar);
    return std::any_of(bekleyen_.cbegin(), bekleyen_.cend(), [&](const Bekleyen& b) { return b.yazim.sira == son; }) ? son : 0;
}

void IsaretVekili::yazimDustu(quint64 sira)
{
    const auto dusen = std::find_if(bekleyen_.begin(), bekleyen_.end(), [&](const Bekleyen& b) { return b.yazim.sira == sira; });
    if (dusen == bekleyen_.end())
        return;
    const QList<Isaret> dogmayan = dusen->yazim.plan.eklenen;
    const auto sonraki = bekleyen_.erase(dusen);
    // Kaydı notun sıradaki yazımı doğurur (VeriServisi::defterNotuYaz): görüntüde de o ekler, not arada kaybolmaz.
    for (const Isaret& e : dogmayan) {
        const auto ayni = [&](const Isaret& i) { return i.anahtar == e.anahtar && i.notlu(); };
        for (auto b = sonraki; b != bekleyen_.end(); ++b) {
            QList<Isaret>& guncellenen = b->yazim.plan.guncellenen;
            const auto i = std::find_if(guncellenen.begin(), guncellenen.end(), ayni);
            if (!b->defterNotu || i == guncellenen.end())
                continue;
            b->yazim.plan.eklenen << *i;
            guncellenen.erase(i);
            break;
        }
    }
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
