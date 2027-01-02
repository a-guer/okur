#include "cekirdek/esitleme/BlobDeposu.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

namespace kelam {

BlobDeposu::BlobDeposu(QString dizin) : dizin_(std::move(dizin))
{
}

QString BlobDeposu::yol(const QString& sha) const
{
    return QDir(dizin_).filePath(sha);
}

bool BlobDeposu::var(const QString& sha) const
{
    return gecerliSha(sha) && QFileInfo(yol(sha)).isFile();
}

bool BlobDeposu::yaz(const QString& sha_, const QByteArray& veri)
{
    if (!gecerliSha(sha_) || sha(veri) != sha_)
        return false;
    if (!QDir().mkpath(dizin_))
        return false;
    QSaveFile dosya(yol(sha_));
    if (!dosya.open(QIODevice::WriteOnly) || dosya.write(veri) != veri.size())
        return false;
    return dosya.commit();
}

std::optional<QByteArray> BlobDeposu::oku(const QString& sha) const
{
    if (!gecerliSha(sha))
        return std::nullopt;
    QFile dosya(yol(sha));
    if (!dosya.open(QIODevice::ReadOnly))
        return std::nullopt;
    return dosya.readAll();
}

QString BlobDeposu::sha(const QByteArray& veri)
{
    return QString::fromLatin1(QCryptographicHash::hash(veri, QCryptographicHash::Sha256).toHex());
}

bool BlobDeposu::gecerliSha(const QString& sha)
{
    static const QRegularExpression desen(QStringLiteral("^[0-9a-f]{64}\\z"));
    return desen.match(sha).hasMatch();
}

QStringList bloblar(const QString& ns, const QString& key, const QJsonObject& doc)
{
    QString sha;
    if (ns == u"klasor")
        sha = doc.value(u"kapak").toString();
    else if (ns == u"profil" && key == u"avatar")
        sha = doc.value(u"sha256").toString();
    return sha.isEmpty() ? QStringList{} : QStringList{sha};
}

} // namespace kelam
