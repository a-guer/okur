#include "arayuz/KayitPaylasimi.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/OrmanRaporcu.h"
#include "arayuz/SureIzleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/hesap/KayitGonderici.h"
#include "cekirdek/hesap/OnayMetinleri.h"

#include <QCoreApplication>
#include <QJSEngine>

#include <utility>

namespace kelam {

KayitPaylasimi::KayitPaylasimi(std::shared_ptr<KayitIzinleri> izinler, QObject* ebeveyn)
    : QObject(ebeveyn), izinler_(std::move(izinler))
{
    // Biten silmeyi yazan gönderici iş parçacığından da gelir.
    izinler_->dinle([this] { QMetaObject::invokeMethod(this, &KayitPaylasimi::degisti, Qt::QueuedConnection); });
}

KayitPaylasimi::~KayitPaylasimi() { izinler_->dinle({}); }

KayitPaylasimi* KayitPaylasimi::ornek()
{
    static KayitPaylasimi* paylasim = [] {
        auto* p = new KayitPaylasimi(Ayarlar::ornek()->kayitIzinleri(), qApp);
        p->izle(VeriVekili::ornek());
        return p;
    }();
    return paylasim;
}

KayitPaylasimi* KayitPaylasimi::create(QQmlEngine*, QJSEngine*)
{
    KayitPaylasimi* p = ornek();
    QJSEngine::setObjectOwnership(p, QJSEngine::CppOwnership);
    return p;
}

void KayitPaylasimi::durumAyarla(const QString& hesap, const QStringList& yetenek, bool esitlemeAcik)
{
    if (hesap == hesap_ && yetenek == yetenek_ && esitlemeAcik == esitlemeAcik_)
        return;
    hesap_ = hesap;
    yetenek_ = yetenek;
    esitlemeAcik_ = esitlemeAcik;
    emit degisti();
}

void KayitPaylasimi::izle(VeriVekili* vekil)
{
    const auto uygula = [this, vekil] {
        const HesapBilgisi h = vekil->hesapBilgisi();
        const bool bagli = vekil->hesapBelirlendi() && h.bagli;
        durumAyarla(bagli ? h.kullanici : QString(), bagli ? h.yetenek : QStringList(), vekil->esitlemeDurumuHam().acik);
    };
    connect(vekil, &VeriVekili::hesapDegisti, this, uygula);
    connect(vekil, &VeriVekili::esitlemeDurumuDegisti, this, uygula);
    uygula();
}

QString KayitPaylasimi::soran() const
{
    bool alinir = false;
    for (const KayitTuru tur : KAYIT_TURLERI)
        alinir = alinir || yetenek_.contains(kayitYetenegi(tur));
    return alinir && esitlemeAcik_ && izinler_->sorulmali(hesap_) ? hesap_ : QString();
}

QVariantMap KayitPaylasimi::metinler() const
{
    namespace M = KayitOnayiMetinleri;
    return {
        {QStringLiteral("baslik"), M::BASLIK},       {QStringLiteral("giris"), M::GIRIS},
        {QStringLiteral("sure"), M::SURE},           {QStringLiteral("sureMetni"), M::SURE_METNI},
        {QStringLiteral("hata"), M::HATA},           {QStringLiteral("hataMetni"), M::HATA_METNI},
        {QStringLiteral("sonra"), M::SONRA},         {QStringLiteral("tamam"), M::TAMAM},
        {QStringLiteral("kapatinca"), M::KAPATINCA}, {QStringLiteral("sil"), M::SIL},
        {QStringLiteral("sureSilSorusu"), M::SURE_SIL_SORUSU}, {QStringLiteral("hataSilSorusu"), M::HATA_SIL_SORUSU},
        {QStringLiteral("silOnayi"), M::SIL_ONAYI},  {QStringLiteral("vazgec"), M::VAZGEC},
        {QStringLiteral("silinecek"), M::SILINECEK},
        {QStringLiteral("kaydedilemedi"), QStringLiteral("Seçimin kaydedilemedi; diskte yer açıp yeniden dene.")},
    };
}

void KayitPaylasimi::yanitla(const QString& hesap, bool sure, bool hata)
{
    izinler_->yanitla(hesap, sure, hata);
    emit degisti();
    if ((sure && izinler_->acik(hesap, KayitTuru::Sure)) || (hata && izinler_->acik(hesap, KayitTuru::Hata)))
        emit izinDegisti();
}

void KayitPaylasimi::kapatildi(const QString& hesap)
{
    izinler_->kapatildi(hesap);
    emit degisti();
}

void KayitPaylasimi::paylas(KayitTuru tur, bool acik)
{
    if (hesap_.isEmpty() || izinler_->acik(hesap_, tur) == acik)
        return;
    izinler_->paylas(hesap_, tur, acik);
    emit degisti();
    if (izinler_->acik(hesap_, tur) == acik)   // kaydedilemeyen açma kapalı kalır
        emit izinDegisti();
}

void KayitPaylasimi::sil(KayitTuru tur)
{
    if (hesap_.isEmpty() || !yetenek_.contains(kayitYetenegi(tur)) || izinler_->acik(hesap_, tur))
        return;
    izinler_->silmeIste(hesap_, tur);
    emit silmeIstendi();
}

void KayitPaylasimi::bagla(SureIzleyici* sure, OrmanRaporcu* raporcu, VeriVekili* vekil, KayitGonderici* gonderici)
{
    // Hesap değişirken işleyen süre çıkan hesaba yazılır; kapatınca bu hesabın cihazdaki süreleri hemen silinir.
    const auto olc = [this, sure, onceki = QString(), vekil]() mutable {
        sure->izinDegisti(hesap_, sureAcik());
        // Önceki oturumda gidememiş silme: hesap belli olunca ve sunucunun aldıkları (yeniden) öğrenilince.
        const QString simdiki = hesap_.isEmpty() || yetenek_.isEmpty() ? QString() : hesap_ + u' ' + yetenek_.join(u' ');
        if (std::exchange(onceki, simdiki) != simdiki && !simdiki.isEmpty())
            vekil->kayitSilmeleriniYap();
    };
    connect(this, &KayitPaylasimi::degisti, sure, olc);
    // Silme raporu (ve eşitlemenin açık olmasını) beklemez; açılan kayıt raporun ardından gider.
    connect(this, &KayitPaylasimi::izinDegisti, vekil, &VeriVekili::kayitSilmeleriniYap);
    connect(this, &KayitPaylasimi::silmeIstendi, vekil, &VeriVekili::kayitSilmeleriniYap);
    connect(this, &KayitPaylasimi::izinDegisti, raporcu, &OrmanRaporcu::baglandi);
    connect(&silme_, &QTimer::timeout, vekil, [vekil, gonderici] {
        if (gonderici->silmeBekliyor())
            vekil->kayitSilmeleriniYap();
    });
    const auto kaydet = [this] { izinler_->kaydetmeyiDene(); };
    connect(&silme_, &QTimer::timeout, this, kaydet);
    connect(qApp, &QCoreApplication::aboutToQuit, this, kaydet);
    silme_.start(SILME_ARALIGI_MS);
    emit degisti();
}

} // namespace kelam
