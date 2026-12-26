#include "arayuz/SozlukNabzi.h"

#include <QPointer>

namespace kelam {

SozlukNabzi::SozlukNabzi(std::function<void(std::function<void(bool)>)> yokla, int aralikMs, QObject* ebeveyn)
    : QObject(ebeveyn), yokla_(std::move(yokla)), aralikMs_(aralikMs)
{
    zamanlayici_.setSingleShot(true);
    zamanlayici_.setInterval(aralikMs_);
    connect(&zamanlayici_, &QTimer::timeout, this, &SozlukNabzi::yokla);
}

void SozlukNabzi::baslat()
{
    if (calisiyor_)
        return;
    calisiyor_ = true;
    ++nesil_;
    hata_ = 0;
    durumYap(Bilinmiyor);
    yokla();
}

void SozlukNabzi::durdur()
{
    if (!calisiyor_)
        return;
    calisiyor_ = false;
    ++nesil_;
    zamanlayici_.stop();
}

int SozlukNabzi::kalanMs() const
{
    return zamanlayici_.isActive() ? zamanlayici_.remainingTime() : -1;
}

void SozlukNabzi::yokla()
{
    const quint64 nesil = nesil_;
    QPointer<SozlukNabzi> ben(this);
    yokla_([this, ben, nesil](bool basarili) {
        if (!ben || nesil != nesil_)
            return;   // durduruldu (ya da yeniden başlatıldı): eski yoklamanın cevabı
        if (basarili) {
            hata_ = 0;
            durumYap(Var);
        } else if (++hata_ >= KIRMIZI_ESIGI) {
            durumYap(Yok);
        }
        zamanlayici_.start();   // sonraki yoklama bu cevaptan aralikMs sonra
    });
}

void SozlukNabzi::durumYap(int d)
{
    if (durum_ == d)
        return;
    durum_ = d;
    emit durumDegisti();
}

} // namespace kelam
