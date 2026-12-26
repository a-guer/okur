#pragma once

// İçerik adresli eşitleme dosyaları (klasör kapağı, avatar): <dizin>/<sha256>. Masaüstü bu alt projede blob'lu
// belge yazmaz; yalnız pull'da gelenleri saklar ve (boş sunucuya döküm gibi) gönderirken yükler (K10).

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace kelam {

class BlobDeposu {
public:
    explicit BlobDeposu(QString dizin);
    QString yol(const QString& sha) const;
    bool var(const QString& sha) const;
    // sha geçerli (64 küçük onaltılık) ve verinin SHA-256'sı olmalı; değilse false, dosyaya dokunulmaz.
    // Geçici dosyaya yazılıp yerine taşınır (yarım dosya hiç yol(sha) olmaz).
    bool yaz(const QString& sha, const QByteArray& veri);
    std::optional<QByteArray> oku(const QString& sha) const;
    static QString sha(const QByteArray& veri);
    static bool gecerliSha(const QString& sha);

private:
    QString dizin_;
};

// Bir belgenin başvurduğu bloblar (Android AdAlani.bloblar): `klasor` → kapak; `profil`/`avatar` → sha256.
QStringList bloblar(const QString& ns, const QString& key, const QJsonObject& doc);

} // namespace kelam
