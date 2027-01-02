#include "sunum/SunumTurleri.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/Tema.h"

#include <QDateTime>

namespace kelam {
namespace {

OkuyucuBaglantilari yalnizSaat()
{
    OkuyucuBaglantilari b;
    b.saat = [] { return QDateTime::currentMSecsSinceEpoch(); };
    return b;
}

} // namespace

SunumOkuyucusu::SunumOkuyucusu(QObject* ebeveyn)
    : OkuyucuDenetleyici(ortakKulliyat(), yalnizSaat(), Ayarlar::ornek(), Tema::ornek(), ebeveyn)
{
}

SunumKutuphanesi::SunumKutuphanesi(QObject* ebeveyn) : KutuphaneModeli(ortakKulliyat(), nullptr, ebeveyn) {}

SunumLugati::SunumLugati(QObject* ebeveyn) : LugatDenetleyici(SozlukVekili::ornek(), ortakKulliyat(), ebeveyn) {}

} // namespace kelam
