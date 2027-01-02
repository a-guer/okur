#pragma once

// Anytype motorunun yerel JSON API v2 istemcisi (HTTP ayrıntısı). Eşzamanlıdır: yerel bir QEventLoop ile
// bekler (zaman aşımlı), GrpcWeb gibi. Genel kapı AnytypeIstemcisi'dir; bu sınıf onu besler.
// Bearer anahtarı günlüğe/hata metnine yazılmaz.

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUrl>

#include <optional>
#include <utility>

class QNetworkAccessManager;

namespace kelam::anytype {

class JsonApi {
public:
    using UstVeri = QList<std::pair<QByteArray, QByteArray>>;
    using Sorgu = QList<std::pair<QString, QString>>;

    struct Ayar {
        int zamanAsimiMs = 30000;     // tek HTTP denemesi
        int enFazlaDeneme = 6;        // 503 space_loading için toplam deneme
        int beklemeTavaniMs = 10000;  // Retry-After beklemesinin üst sınırı
    };

    JsonApi(QNetworkAccessManager* ag, QUrl taban, QByteArray anahtar);
    JsonApi(QNetworkAccessManager* ag, QUrl taban, QByteArray anahtar, Ayar ayar);

    // Başarıda yanıt gövdesi (JSON nesnesi; boş gövde → boş nesne; ETag başlığı varsa "etag" alanında). Hatada nullopt ve *hata dolu:
    // "JSON API <yöntem> <yol>: HTTP <kod> <code>: <message> [yol: ileti; …]".
    // 503 + code=space_loading: Retry-After kadar (tavanlı) bekleyip yeniden dener.
    std::optional<QJsonObject> cagir(const QByteArray& yontem, const QString& yol, const Sorgu& sorgu,
        const std::optional<QJsonObject>& govde, const UstVeri& ustVeri, QString* hata);

private:
    QNetworkAccessManager* m_ag;
    QUrl m_taban;
    QByteArray m_anahtar;
    Ayar m_ayar;
};

}  // namespace kelam::anytype
