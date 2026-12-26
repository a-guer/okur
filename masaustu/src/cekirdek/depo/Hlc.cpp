#include "cekirdek/depo/Hlc.h"

#include <algorithm>
#include <utility>

namespace kelam {

Hlc::Hlc(QString cihaz, std::function<qint64()> saat, const QString& son)
    : cihaz_(std::move(cihaz)), saat_(std::move(saat))
{
    const QRegularExpressionMatch m = desen().match(son);
    if (m.hasMatch()) {
        l_ = m.captured(1).toLongLong();
        sayac_ = m.captured(2).toInt();
    }
}

QString Hlc::son() const
{
    QMutexLocker kilit(&kilit_);
    return bicim(l_, sayac_, cihaz_);
}

QString Hlc::damga()
{
    return damga(saat_());
}

QString Hlc::damga(qint64 fizikselMs)
{
    QMutexLocker kilit(&kilit_);
    if (fizikselMs > l_) {
        l_ = fizikselMs;
        sayac_ = 0;
    } else {
        ilerlet();
    }
    return bicim(l_, sayac_, cihaz_);
}

void Hlc::gozlem(const QString& uzak)
{
    const QRegularExpressionMatch m = desen().match(uzak);
    if (!m.hasMatch())
        return;
    const qint64 uzakMs = m.captured(1).toLongLong();
    const int uzakSayac = m.captured(2).toInt();
    QMutexLocker kilit(&kilit_);
    if (uzakMs > l_) {
        l_ = uzakMs;
        sayac_ = uzakSayac;
    } else if (uzakMs == l_) {
        sayac_ = std::max(sayac_, uzakSayac);
        ilerlet();
    }
}

void Hlc::ilerlet()
{
    if (sayac_ >= SAYAC_SINIRI) {
        l_ += 1;
        sayac_ = 0;
    } else {
        sayac_ += 1;
    }
}

const QRegularExpression& Hlc::desen()
{
    static const QRegularExpression d(QStringLiteral("^([0-9]{13})-([0-9]{4})-([A-Za-z0-9_-]{1,64})\\z"));
    return d;
}

QString Hlc::bicim(qint64 ms, int sayac, const QString& cihaz)
{
    // Kotlin padStart gibi: uzun sayı kesilmez.
    return QString::number(ms).rightJustified(13, u'0') + u'-' + QString::number(sayac).rightJustified(4, u'0')
         + u'-' + cihaz;
}

QString Hlc::eski(qint64 ms, const QString& cihaz)
{
    return bicim(std::max<qint64>(ms, 0), 0, cihaz);
}

qint64 Hlc::ms(const QString& hlc)
{
    return QStringView(hlc).left(hlc.indexOf(u'-')).toLongLong();
}

} // namespace kelam
