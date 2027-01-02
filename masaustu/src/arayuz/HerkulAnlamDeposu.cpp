#include "arayuz/HerkulAnlamDeposu.h"

#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/KulliyatParmakIzi.h"

#include <QElapsedTimer>
#include <QLoggingCategory>

#include <algorithm>
#include <stdexcept>

Q_LOGGING_CATEGORY(lcHerkulDeposu, "kelam.anytype.herkul.depo")

namespace kelam {

HerkulAnlamDeposu::HerkulAnlamDeposu(KulliyatFabrikasi kulliyat, QString onbellekDosyasi)
    : kulliyat_(std::move(kulliyat)), dosya_(std::move(onbellekDosyasi))
{
    saat_.start();
    havuz_.setMaxThreadCount(1);
    havuz_.setThreadPriority(QThread::LowPriority);   // açılışta arama dizini ve arayüzle yarışmasın (Android eşi gibi)
    havuz_.setObjectName(QStringLiteral("kelam-herkul-anlam"));
}

HerkulAnlamDeposu::~HerkulAnlamDeposu()
{
    durdur();
    // Süresiz bekleme güvenli: iş yalnız deponun kendi üyelerine ve fabrikanın verdiği Kulliyat'a dokunur (fabrika
    // servise başvurmaz); dur_'u her bölüm arasında ve her aşamadan önce okur. havuz_ yıkıcısı da bekler.
    havuz_.waitForDone();
}

std::shared_ptr<const HerkulAnlamlari> HerkulAnlamDeposu::al()
{
    QMutexLocker k(&kilit_);
    if (hazir_ || calisiyor_ || dur_ || saat_.elapsed() < sonrakiDenemeMs_)
        return hazir_;
    calisiyor_ = true;
    ++isSayisi_;
    havuz_.start([this] { calis(); });
    return nullptr;
}

QByteArray HerkulAnlamDeposu::parmakIzi() const
{
    QMutexLocker k(&kilit_);
    return hazir_ ? iz_ : QByteArray();
}

void HerkulAnlamDeposu::durdur()
{
    {
        QMutexLocker k(&kilit_);   // al() ile yarışmasın: durdur'dan sonra iş başlamaz (M4)
        dur_ = true;
    }
    if (!havuz_.waitForDone(1000))
        qCWarning(lcHerkulDeposu) << "Herkul anlam dizini kurması 1 sn içinde bırakılmadı";
}

bool HerkulAnlamDeposu::sinamaCalisiyor() const
{
    QMutexLocker k(&kilit_);
    return calisiyor_;
}

void HerkulAnlamDeposu::sinamaYenidenDeneme(int ilkMs, int tavanMs)
{
    QMutexLocker k(&kilit_);
    beklemeMs_ = ilkMs;
    tavanBeklemeMs_ = tavanMs;
    sonrakiDenemeMs_ = 0;
}

void HerkulAnlamDeposu::calis()
{
    QElapsedTimer t;
    t.start();
    std::shared_ptr<const HerkulAnlamlari> sonuc;
    QByteArray sonucIzi;
    bool onbellekten = false;
    try {
        const std::shared_ptr<const Kulliyat> kulliyat = dur_ ? nullptr : kulliyat_();
        if (!kulliyat)
            throw std::runtime_error(dur_ ? "durduruldu" : "külliyat verilmedi");
        const QByteArray iz = kulliyatParmakIzi(kulliyat->kok()) + '|' + QByteArray::number(HerkulAnlamlari::BICIM_SURUMU);
        std::optional<HerkulAnlamlari> h;
        if (!dosya_.isEmpty() && !dur_) {
            h = HerkulAnlamlari::yukle(dosya_, iz);
            onbellekten = h.has_value();
        }
        if (!h && !dur_) {
            ++kurmaSayisi_;
            h = HerkulAnlamlari::kur(*kulliyat, nullptr, &dur_);
            if (h && h->eksik()) {
                // I1: eksik dizin ne kaydedilir ne verilir (kelime_sayfasi eksik anlamla yazmasın); beklemeyle yeniden denenir.
                qCWarning(lcHerkulDeposu) << "Herkul anlam dizini eksik kuruldu (" << h->atlananBolum()
                                          << "bölüm okunamadı); kullanılmıyor, yeniden denenecek";
                h.reset();
            } else if (h && !dur_ && !dosya_.isEmpty() && !h->kaydet(dosya_, iz)) {
                qCWarning(lcHerkulDeposu) << "Herkul anlam dizini önbelleği yazılamadı";
            }
        }
        if (h && !dur_) {
            sonuc = std::make_shared<const HerkulAnlamlari>(std::move(*h));
            sonucIzi = iz;
        }
    } catch (const std::exception& e) {
        if (!dur_)
            qCWarning(lcHerkulDeposu).noquote() << "Herkul anlam dizini kurulamadı:" << e.what();
    }
    if (sonuc)
        qCInfo(lcHerkulDeposu).noquote() << QStringLiteral("Herkul anlam dizini hazır: %1 kelime, %2 ms (%3)")
                                                .arg(sonuc->kelimeSayisi()).arg(t.elapsed())
                                                .arg(onbellekten ? QStringLiteral("önbellek") : QStringLiteral("kuruldu"));
    QMutexLocker k(&kilit_);
    onbellekten_ = onbellekten && sonuc;
    hazir_ = sonuc;
    iz_ = sonucIzi;
    calisiyor_ = false;
    if (!sonuc && !dur_) {   // başarısız ya da eksik: artan bekleme (M2), her ertelenen işte yeniden kurulmasın
        sonrakiDenemeMs_ = saat_.elapsed() + beklemeMs_;
        beklemeMs_ = std::min(tavanBeklemeMs_, std::max(1, beklemeMs_) * 2);
    }
}

} // namespace kelam
