#include "cekirdek/kitaplarim/EksikSayaci.h"

#include "cekirdek/kulliyat/Kulliyat.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

namespace kelam::eksikSayaci {

namespace {
QString yol(const QString& kok, const QString& kitap)
{
    return kitaplarimKimligi(kitap) ? kok + QStringLiteral("/.eksik-") + kitap : QString();
}
} // namespace

int sayi(const QString& kok, const QString& kitap, const QString& ozet, const QString& surum)
{
    const QString dosya = yol(kok, kitap);
    if (dosya.isEmpty() || !QFileInfo(dosya).isFile())
        return 0;
    QFile f(dosya);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 128)
        return 0;
    const QStringList parcalar = QString::fromUtf8(f.readAll()).split(u' ');
    return parcalar.size() == 3 && parcalar[0] == ozet && parcalar[2] == surum ? parcalar[1].toInt() : 0;
}

void yaz(const QString& kok, const QString& kitap, const QString& ozet, int sayi, const QString& surum)
{
    const QString dosya = yol(kok, kitap);
    if (dosya.isEmpty())
        return;
    QDir().mkpath(kok);
    QFile f(dosya);
    if (f.open(QIODevice::WriteOnly))
        f.write(QStringLiteral("%1 %2 %3").arg(ozet, QString::number(sayi), surum).toUtf8());
}

void sil(const QString& kok, const QString& kitap)
{
    if (const QString dosya = yol(kok, kitap); !dosya.isEmpty())
        QFile::remove(dosya);
}

} // namespace kelam::eksikSayaci

namespace kelam::guncelleIsareti {

namespace {
QString yol(const QString& kok, const QString& kitap)
{
    return kitaplarimKimligi(kitap) ? kok + QStringLiteral("/.guncelle-") + kitap : QString();
}
} // namespace

QString ozet(const QString& kok, const QString& kitap, const QString& surum)
{
    const QString dosya = yol(kok, kitap);
    if (dosya.isEmpty() || !QFileInfo(dosya).isFile())
        return {};
    QFile f(dosya);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 128)
        return {};
    const QStringList parcalar = QString::fromUtf8(f.readAll()).split(u' ');
    return parcalar.size() == 2 && parcalar[1] == surum ? parcalar[0] : QString();
}

void yaz(const QString& kok, const QString& kitap, const QString& ozet, const QString& surum)
{
    const QString dosya = yol(kok, kitap);
    if (dosya.isEmpty())
        return;
    QDir().mkpath(kok);
    QFile f(dosya);
    if (f.open(QIODevice::WriteOnly))
        f.write(QStringLiteral("%1 %2").arg(ozet, surum).toUtf8());
}

void sil(const QString& kok, const QString& kitap)
{
    if (const QString dosya = yol(kok, kitap); !dosya.isEmpty())
        QFile::remove(dosya);
}

} // namespace kelam::guncelleIsareti
