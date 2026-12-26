#include "cekirdek/kulliyat/KulliyatParmakIzi.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>

namespace kelam {

QByteArray kulliyatParmakIzi(const QString& corpusKoku)
{
    const QString corpus = corpusKoku + QStringLiteral("/corpus");
    QStringList satirlar;
    QDirIterator it(corpus, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo f = it.nextFileInfo();
        satirlar << QStringLiteral("%1|%2|%3").arg(f.filePath().mid(corpus.size()))
                        .arg(f.size()).arg(f.lastModified().toMSecsSinceEpoch());
    }
    std::sort(satirlar.begin(), satirlar.end());
    const QByteArray ozet = QCryptographicHash::hash(satirlar.join(u'\n').toUtf8(), QCryptographicHash::Sha1).toHex();
    return ozet + '|' + QByteArray::number(satirlar.size()) + '|' + QByteArrayLiteral(KELAM_SURUM);
}

} // namespace kelam
