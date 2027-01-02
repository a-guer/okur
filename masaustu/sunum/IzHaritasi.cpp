#include "sunum/IzHaritasi.h"

#include "cekirdek/anytype/OkumaGunlugu.h"

#include <QDateTime>
#include <QLocale>
#include <QTimeZone>

namespace kelam::sunum {

QString gunMetni(qint64 ms)
{
    if (ms <= 0)
        return {};
    return QLocale(QLocale::Turkish, QLocale::Turkey).toString(QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).date(),
                                                               QStringLiteral("d MMMM yyyy"));
}

QString turAdi(KisiIsareti::Tur tur)
{
    using T = KisiIsareti::Tur;
    switch (tur) {
    case T::Vurgu:
        return QStringLiteral("vurgu");
    case T::AltiCizili:
        return QStringLiteral("cizgi");
    case T::Not:
        return QStringLiteral("not");
    case T::BolumNotu:
        return QStringLiteral("bolum");
    case T::Kelime:
        break;
    }
    return QStringLiteral("kelime");
}

QString turAdi(NotSatiri::Tur tur)
{
    using T = NotSatiri::Tur;
    switch (tur) {
    case T::Vurgu:
        return turAdi(KisiIsareti::Tur::Vurgu);
    case T::AltiCizili:
        return turAdi(KisiIsareti::Tur::AltiCizili);
    case T::Not:
        return turAdi(KisiIsareti::Tur::Not);
    case T::BolumNotu:
        break;
    }
    return turAdi(KisiIsareti::Tur::BolumNotu);
}

QString okumaSuresi(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("Süre yok");
    const QString s = anytype::sureMetni(ms);
    return s.isEmpty() ? QStringLiteral("1 dk’dan az") : s;
}

} // namespace kelam::sunum
