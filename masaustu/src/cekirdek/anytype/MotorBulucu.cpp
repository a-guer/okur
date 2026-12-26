#include "cekirdek/anytype/MotorBulucu.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSysInfo>

namespace kelam::anytype {

QString motorHedefi(const QString& cekirdek, const QString& mimari)
{
    if (cekirdek != QLatin1String("darwin") && cekirdek != QLatin1String("linux"))
        return QString();
    if (mimari == QLatin1String("arm64") || mimari == QLatin1String("aarch64"))
        return cekirdek + QStringLiteral("-arm64");
    return mimari == QLatin1String("x86_64") ? cekirdek + QStringLiteral("-amd64") : QString();
}

QString motorHedefi()
{
    return motorHedefi(QSysInfo::kernelType(), QSysInfo::currentCpuArchitecture());
}

namespace {
// Var olan, düz dosya ve çalıştırılabilir (yürütme biti).
bool calistirilabilir(const QString& yol)
{
    const QFileInfo f(yol);
    return f.isFile() && f.isExecutable();
}
}  // namespace

QString motorYolu(const QString& uygulamaDizini, const QString& depoKoku, const QString& hedef)
{
    const QString ortam = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
    if (!ortam.isEmpty() && calistirilabilir(ortam))
        return ortam;
    QStringList adaylar;
    if (!uygulamaDizini.isEmpty()) {
        adaylar << uygulamaDizini + QStringLiteral("/../Resources/anytype/grpc-server")
                << uygulamaDizini + QStringLiteral("/../lib/kelam-okur/anytype/grpc-server");
    }
    if (!depoKoku.isEmpty() && !hedef.isEmpty())
        adaylar << depoKoku + QStringLiteral("/masaustu/anytype/.indirilen/") + hedef + QStringLiteral("/grpc-server");
    for (const QString& aday : adaylar) {
        if (calistirilabilir(aday))
            return QDir::cleanPath(aday);
    }
    return QString();
}

QString motorYolu()
{
    const QString dizin = QCoreApplication::instance() ? QCoreApplication::applicationDirPath() : QString();
    return motorYolu(dizin, QStringLiteral(KELAM_DEPO_KOKU), motorHedefi());
}

}  // namespace kelam::anytype
