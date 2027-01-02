#pragma once

// gRPC-Web (HTTP/1.1, `application/grpc-web+proto`) istemcisi: Anytype motorunun `anytype.ClientCommands`
// hizmetine tek-yanıtlı (unary) çağrı yapar. Eşzamanlıdır: yerel bir QEventLoop ile bekler (zaman aşımlı).

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <optional>
#include <utility>

class QNetworkAccessManager;

namespace kelam::anytype {

class GrpcWeb {
public:
    using UstVeri = QList<std::pair<QByteArray, QByteArray>>;

    GrpcWeb(QNetworkAccessManager* ag, QUrl taban);

    // Başarıda yanıt mesajı (ham protobuf) döner ve *hata temizlenir. Hatada boş döner, *hata dolar
    // (ağ hatası, zaman aşımı, bozuk çerçeve ya da grpc-status ≠ 0 → "grpc <kod>: <ileti>").
    QByteArray cagir(const QString& yontem, const QByteArray& istek, const UstVeri& ustVeri, QString* hata,
        int zamanAsimiMs = 30000);

    // Çerçeve: 1 bayt bayrak (0 = veri) + 4 bayt büyük-sonlu uzunluk + mesaj.
    static QByteArray cerceveyle(const QByteArray& mesaj);

    struct CozulmusYanit {
        QByteArray mesaj;                       // ilk veri çerçevesi (yoksa boş)
        QList<std::pair<QByteArray, QByteArray>> trailer;  // 0x80 çerçevesindeki başlıklar (küçük harf anahtar)
    };
    // Gövdeyi çerçevelere böler; kesik/bozuksa boş.
    static std::optional<CozulmusYanit> cerceveleriCoz(const QByteArray& govde);

private:
    QNetworkAccessManager* m_ag;
    QUrl m_taban;
};

}  // namespace kelam::anytype
