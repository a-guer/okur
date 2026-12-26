#include "cekirdek/anytype/KisaTarih.h"

#include <QDateTime>

#include <cstdlib>

using namespace Qt::StringLiterals;

namespace kelam::anytype::kisa_tarih {

namespace {

const char16_t* const AYLAR[12] = {u"Oca", u"Şub", u"Mar", u"Nis", u"May", u"Haz", u"Tem", u"Ağu", u"Eyl", u"Eki", u"Kas",
    u"Ara"};

QString ay(const QDate& g) { return QString::fromUtf16(AYLAR[g.month() - 1]); }
QString iki(int x) { return QString::number(x).rightJustified(2, u'0'); }
// En az dört haneli yıl. Qt'nin "yyyy"si kullanılmaz: Qt 6.12, 9999'dan büyük yılın başına '+' koyar, eskileri koymaz.
QString yil(int y) { return (y < 0 ? u"-"_s : QString()) + QString::number(std::abs(y)).rightJustified(4, u'0'); }

}  // namespace

QString gun(const QDate& tarih)
{
    if (!tarih.isValid())
        return {};   // ay tablosunun dışı okunmaz
    return QString::number(tarih.day()) + u' ' + ay(tarih) + u' ' + QString::number(tarih.year());
}

QString gun(qint64 ms, const QTimeZone& dilim)
{
    return gun(QDateTime::fromMSecsSinceEpoch(ms, dilim).date());
}

QString dakika(qint64 ms, const QTimeZone& dilim)
{
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms, dilim);
    if (!t.isValid())
        return {};
    return iki(t.date().day()) + u' ' + ay(t.date()) + u' ' + QString::number(t.date().year()) + u' ' + iki(t.time().hour())
        + u':' + iki(t.time().minute());
}

QString yilAy(const QDate& tarih)
{
    if (!tarih.isValid())
        return {};
    return yil(tarih.year()) + u'-' + iki(tarih.month());
}

QString rfc3339(qint64 ms)
{
    const qint64 saniye = ms >= 0 ? ms / 1000 : -((-ms + 999) / 1000);
    const QDateTime t = QDateTime::fromSecsSinceEpoch(saniye, QTimeZone::UTC);
    if (!t.isValid())
        return {};
    return yilAy(t.date()) + u'-' + iki(t.date().day()) + u'T' + iki(t.time().hour()) + u':' + iki(t.time().minute()) + u':'
        + iki(t.time().second()) + u'Z';
}

}  // namespace kelam::anytype::kisa_tarih
