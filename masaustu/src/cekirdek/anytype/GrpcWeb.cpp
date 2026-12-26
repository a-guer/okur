#include "cekirdek/anytype/GrpcWeb.h"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace kelam::anytype {

GrpcWeb::GrpcWeb(QNetworkAccessManager* ag, QUrl taban) : m_ag(ag), m_taban(std::move(taban)) {}

QByteArray GrpcWeb::cerceveyle(const QByteArray& mesaj) {
    QByteArray c;
    c.reserve(5 + mesaj.size());
    c.append('\0');
    const quint32 n = static_cast<quint32>(mesaj.size());
    for (int kay = 24; kay >= 0; kay -= 8) c.append(static_cast<char>((n >> kay) & 0xff));
    c.append(mesaj);
    return c;
}

std::optional<GrpcWeb::CozulmusYanit> GrpcWeb::cerceveleriCoz(const QByteArray& govde) {
    CozulmusYanit y;
    bool veriVar = false;
    qsizetype konum = 0;
    while (konum < govde.size()) {
        if (govde.size() - konum < 5) return std::nullopt;
        const auto bayrak = static_cast<quint8>(govde[konum]);
        quint32 n = 0;
        for (int i = 1; i <= 4; ++i) n = (n << 8) | static_cast<quint8>(govde[konum + i]);
        konum += 5;
        if (static_cast<qsizetype>(n) > govde.size() - konum) return std::nullopt;
        const QByteArray yuk = govde.mid(konum, n);
        konum += n;
        if (bayrak & 0x80) {
            for (const QByteArray& satir : yuk.split('\n')) {
                const QByteArray s = satir.trimmed();
                const int i = s.indexOf(':');
                if (i <= 0) continue;
                y.trailer.append({s.left(i).trimmed().toLower(), s.mid(i + 1).trimmed()});
            }
        } else if (!veriVar) {
            y.mesaj = yuk;
            veriVar = true;
        }
    }
    return y;
}

namespace {

QByteArray baslikDegeri(const QList<std::pair<QByteArray, QByteArray>>& liste, const QByteArray& ad) {
    for (const auto& [k, v] : liste)
        if (k == ad) return v;
    return {};
}

QString hataMetni(int kod, const QByteArray& ileti) {
    const QString metin = QString::fromUtf8(QByteArray::fromPercentEncoding(ileti));
    return QStringLiteral("grpc %1: %2").arg(kod).arg(metin);
}

}  // namespace

QByteArray GrpcWeb::cagir(const QString& yontem, const QByteArray& istek, const UstVeri& ustVeri, QString* hata,
    int zamanAsimiMs) {
    auto hataYaz = [hata](const QString& m) {
        if (hata) *hata = m;
        return QByteArray();
    };
    if (hata) hata->clear();

    QUrl url = m_taban;
    url.setPath(QStringLiteral("/anytype.ClientCommands/") + yontem);
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/grpc-web+proto"));
    r.setRawHeader("X-Grpc-Web", "1");
    r.setRawHeader("Accept", "application/grpc-web+proto");
    r.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    for (const auto& [k, v] : ustVeri) r.setRawHeader(k, v);

    QNetworkReply* yanit = m_ag->post(r, cerceveyle(istek));
    QEventLoop dongu;
    QTimer zaman;
    zaman.setSingleShot(true);
    bool zamanAsti = false;
    QObject::connect(yanit, &QNetworkReply::finished, &dongu, &QEventLoop::quit);
    QObject::connect(&zaman, &QTimer::timeout, &dongu, [&] {
        zamanAsti = true;
        dongu.quit();
    });
    zaman.start(zamanAsimiMs);
    if (!yanit->isFinished()) dongu.exec();

    // Yanıt nesnesi her yoldan silinir (sızıntı yok); abort() finished'i bu noktada yeniden tetikleyebilir.
    struct Temizle {
        QNetworkReply* y;
        ~Temizle() {
            QObject::disconnect(y, nullptr, nullptr, nullptr);
            if (!y->isFinished()) y->abort();
            delete y;
        }
    } temizle{yanit};

    if (zamanAsti) return hataYaz(QStringLiteral("zaman aşımı (%1 ms): %2").arg(zamanAsimiMs).arg(yontem));
    const QByteArray govde = yanit->readAll();
    const int http = yanit->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    // Trailers-only: grpc-status HTTP başlığında gelebilir.
    QList<std::pair<QByteArray, QByteArray>> basliklar;
    for (const auto& [k, v] : yanit->rawHeaderPairs()) basliklar.append({k.toLower(), v});

    if (yanit->error() != QNetworkReply::NoError && http == 0) return hataYaz(yanit->errorString());
    if (http != 200 && baslikDegeri(basliklar, "grpc-status").isEmpty())
        return hataYaz(QStringLiteral("HTTP %1: %2").arg(http).arg(yanit->errorString()));

    const auto cozulmus = cerceveleriCoz(govde);
    if (!cozulmus) return hataYaz(QStringLiteral("bozuk gRPC-Web gövdesi"));

    QByteArray durum = baslikDegeri(cozulmus->trailer, "grpc-status");
    QByteArray ileti = baslikDegeri(cozulmus->trailer, "grpc-message");
    if (durum.isEmpty()) {
        durum = baslikDegeri(basliklar, "grpc-status");
        ileti = baslikDegeri(basliklar, "grpc-message");
    }
    if (durum.isEmpty()) return hataYaz(QStringLiteral("grpc-status yok"));
    bool tamam = false;
    const int kod = durum.toInt(&tamam);
    if (!tamam) return hataYaz(QStringLiteral("bozuk grpc-status"));
    if (kod != 0) return hataYaz(hataMetni(kod, ileti));
    return cozulmus->mesaj;
}

}  // namespace kelam::anytype
