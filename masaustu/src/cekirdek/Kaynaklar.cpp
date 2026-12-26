#include "cekirdek/Kaynaklar.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace kelam::Kaynaklar {

namespace {
// Uygulama adından bağımsız: AppDataLocation, kurum adı yokken ve uygulama adı `kelam-okur`
// iken aynı dizini verir; sınama yürütülebilirleri de aynı yolu görür.
const QString uygulamaAdi = QStringLiteral("kelam-okur");
}

QString herkulKoku()
{
    const QString ortam = qEnvironmentVariable("KELAM_HERKUL");
    if (!ortam.isEmpty())
        return ortam;
    if (QCoreApplication::instance()) {
        const QString dizin = QCoreApplication::applicationDirPath();
        for (const QString& aday : {dizin + QStringLiteral("/../Resources/herkul"),
                                    dizin + QStringLiteral("/../share/kelam-okur/herkul")}) {
            if (QFileInfo::exists(aday + QStringLiteral("/corpus/books.json")))
                return QDir::cleanPath(aday);
        }
    }
    return QStringLiteral(KELAM_HERKUL_DIZINI);   // src/CMakeLists.txt: özel varlık dizininin assets/herkul'u
}

bool kulliyatsiz()
{
#ifdef KELAM_KULLIYATSIZ
    return !QFileInfo::exists(herkulKoku() + QStringLiteral("/corpus"));
#else
    return false;
#endif
}

QString veriDizini()
{
    const QString ortam = qEnvironmentVariable("KELAM_VERI_DIZINI");
    if (!ortam.isEmpty())
        return ortam;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u'/' + uygulamaAdi;
}

QString kitaplarimKoku()
{
    return veriDizini() + QStringLiteral("/kitaplarim");
}

QString onbellekDizini()
{
    const QString ortam = qEnvironmentVariable("KELAM_ONBELLEK_DIZINI");
    if (!ortam.isEmpty())
        return ortam;
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u'/' + uygulamaAdi;
}

QString sayfaGoruntusuKoku()
{
    const QString kok = onbellekDizini() + QStringLiteral("/kitap-sayfa");
    const QString veri = QDir::cleanPath(veriDizini());
    const QString ontanimli =
        QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u'/' + uygulamaAdi);
    if (veri == ontanimli)
        return kok;
    // Başka veri dizini: kök onun içinde (ortak önbellekte kardeş açılıp birikmesin; dizinle birlikte silinsin).
    return veri + QStringLiteral("/onbellek/kitap-sayfa");
}

} // namespace kelam::Kaynaklar
