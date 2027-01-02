#include "cekirdek/kitaplarim/KitapKenari.h"

#include "cekirdek/kulliyat/Kulliyat.h"

#include <QDir>
#include <QFileInfo>

namespace kelam::kitapKenari {

namespace {
QString kenarKoku(const QString& kok) { return kok + QStringLiteral("/.kenar"); }
QString yer(const QString& kok, const QString& sahip, const QString& kitap)
{
    return kenarKoku(kok) + u'/' + sahip + u'/' + kitap;
}
bool klasorMu(const QString& yol)
{
    const QFileInfo f(yol);
    return f.isDir() && !f.isSymLink();
}
QStringList altlar(const QString& yol) { return QDir(yol).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot); }
void boslariKaldir(const QString& kok)
{
    for (const QString& sahip : altlar(kenarKoku(kok)))
        QDir().rmdir(kenarKoku(kok) + u'/' + sahip);   // yalnız boşsa kalkar
    QDir().rmdir(kenarKoku(kok));
}
} // namespace

Alma al(const QString& kok, const QString& sahip, const QString& kitap)
{
    if (sahip.isEmpty() || !kitaplarimKimligi(kitap))
        return Alma::Alinamadi;
    const QString hedef = yer(kok, sahip, kitap);
    if (klasorMu(hedef))
        return Alma::Bakilmis;
    if (!QDir().mkpath(QFileInfo(hedef).path()))
        return Alma::Alinamadi;
    for (const QString& kaynak : {kok + u'/' + kitap, kok + QStringLiteral("/.eski-") + kitap})
        if (klasorMu(kaynak))
            return QDir().rename(kaynak, hedef) ? Alma::Alindi : Alma::Alinamadi;
    return QDir().mkdir(hedef) ? Alma::Alindi : Alma::Alinamadi;
}

bool yeriVar(const QString& kok, const QString& sahip, const QString& kitap) { return klasorMu(yer(kok, sahip, kitap)); }

QStringList kitaplar(const QString& kok, const QString& sahip)
{
    QStringList l;
    if (sahip.isEmpty())
        return l;
    for (const QString& kitap : altlar(kenarKoku(kok) + u'/' + sahip))
        if (kitaplarimKimligi(kitap))
            l.append(kitap);
    return l;
}

bool geriKoy(const QString& kok, const QString& sahip, const QString& kitap)
{
    const QString kenardaki = yer(kok, sahip, kitap);
    const bool tamam = QDir().rmdir(kenardaki) || QDir().rename(kenardaki, kok + u'/' + kitap);   // rmdir yalnız boşu siler
    boslariKaldir(kok);
    return tamam;
}

void yalnizBunlarKalsin(const QString& kok, const QHash<QString, QSet<QString>>& kalan)
{
    for (const QString& sahip : altlar(kenarKoku(kok)))
        for (const QString& kitap : altlar(kenarKoku(kok) + u'/' + sahip))
            if (kitaplarimKimligi(kitap) && !kalan.value(sahip).contains(kitap))
                QDir(yer(kok, sahip, kitap)).removeRecursively();
    boslariKaldir(kok);
}

} // namespace kelam::kitapKenari
