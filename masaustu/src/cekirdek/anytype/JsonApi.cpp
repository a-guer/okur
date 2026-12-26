#include "cekirdek/anytype/JsonApi.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>

namespace kelam::anytype {

using namespace Qt::StringLiterals;

JsonApi::JsonApi(QNetworkAccessManager* ag, QUrl taban, QByteArray anahtar)
    : JsonApi(ag, std::move(taban), std::move(anahtar), Ayar{})
{
}

JsonApi::JsonApi(QNetworkAccessManager* ag, QUrl taban, QByteArray anahtar, Ayar ayar)
    : m_ag(ag), m_taban(std::move(taban)), m_anahtar(std::move(anahtar)), m_ayar(ayar)
{
}

namespace {

void bekle(int ms)
{
    if (ms <= 0) return;
    QEventLoop d;
    QTimer::singleShot(ms, &d, &QEventLoop::quit);
    d.exec();
}

// Hata zarfı → okunur metin. Zarf değilse (eski biçim ya da düz metin) ham gövdeden kısa bir parça.
QString zarfMetni(const QByteArray& govde, int http, const QString& yedek)
{
    const QJsonObject z = QJsonDocument::fromJson(govde).object();
    if (z.isEmpty()) return u"HTTP %1: %2"_s.arg(http).arg(yedek);
    const QString kod = z.value("code"_L1).toString();
    QString m = kod.isEmpty() ? u"HTTP %1: %2"_s.arg(http).arg(z.value("message"_L1).toString())
                              : u"HTTP %1 %2: %3"_s.arg(http).arg(kod, z.value("message"_L1).toString());
    QStringList sorunlar;
    for (const QJsonValue& v : z.value("issues"_L1).toArray()) {
        const QJsonObject s = v.toObject();
        QString satir = s.value("path"_L1).toString();
        if (!satir.isEmpty()) satir += u": "_s;
        satir += s.value("message"_L1).toString();
        const QString ipucu = s.value("hint"_L1).toString();
        if (!ipucu.isEmpty()) satir += u" (ipucu: "_s + ipucu + u')';
        sorunlar << satir;
    }
    if (!sorunlar.isEmpty()) m += u" ["_s + sorunlar.join(u"; "_s) + u']';
    return m;
}

}  // namespace

std::optional<QJsonObject> JsonApi::cagir(const QByteArray& yontem, const QString& yol, const Sorgu& sorgu,
    const std::optional<QJsonObject>& govde, const UstVeri& ustVeri, QString* hata)
{
    const QString etiket = u"JSON API %1 %2"_s.arg(QString::fromLatin1(yontem), yol);
    auto hataYaz = [&](const QString& m) {
        if (hata) *hata = etiket + u": "_s + m;
        return std::optional<QJsonObject>();
    };
    if (hata) hata->clear();

    QUrl url = m_taban;
    url.setPath(yol, QUrl::TolerantMode);  // yol çağıranda bir kez kodlanmıştır (%2F korunur)
    if (!sorgu.isEmpty()) {
        QUrlQuery q;
        for (const auto& [k, v] : sorgu) q.addQueryItem(k, v);
        url.setQuery(q);
    }
    const QByteArray yuk = govde ? QJsonDocument(*govde).toJson(QJsonDocument::Compact) : QByteArray();

    for (int deneme = 1;; ++deneme) {
        QNetworkRequest r(url);
        r.setRawHeader("Authorization", "Bearer " + m_anahtar);
        r.setRawHeader("Accept", "application/json");
        r.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        if (govde) r.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
        for (const auto& [k, v] : ustVeri) r.setRawHeader(k, v);

        QNetworkReply* yanit = m_ag->sendCustomRequest(r, yontem, yuk);
        QEventLoop dongu;
        QTimer zaman;
        zaman.setSingleShot(true);
        bool zamanAsti = false;
        QObject::connect(yanit, &QNetworkReply::finished, &dongu, &QEventLoop::quit);
        QObject::connect(&zaman, &QTimer::timeout, &dongu, [&] {
            zamanAsti = true;
            dongu.quit();
        });
        zaman.start(m_ayar.zamanAsimiMs);
        if (!yanit->isFinished()) dongu.exec();

        struct Temizle {
            QNetworkReply* y;
            ~Temizle()
            {
                QObject::disconnect(y, nullptr, nullptr, nullptr);
                if (!y->isFinished()) y->abort();
                delete y;
            }
        } temizle{yanit};

        if (zamanAsti) return hataYaz(u"zaman aşımı (%1 ms)"_s.arg(m_ayar.zamanAsimiMs));
        const QByteArray cevap = yanit->readAll();
        const int http = yanit->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (http == 0) return hataYaz(yanit->errorString());

        if (http >= 200 && http < 300) {
            if (cevap.trimmed().isEmpty()) return QJsonObject();
            QJsonParseError pe;
            const QJsonDocument d = QJsonDocument::fromJson(cevap, &pe);
            if (pe.error != QJsonParseError::NoError || !d.isObject()) return hataYaz(u"bozuk JSON yanıtı"_s);
            QJsonObject o = d.object();
            // Nesne okumasında etag yalnız başlıktadır (PATCH yanıtında gövdede de var).
            QByteArray etag = yanit->rawHeader("ETag").trimmed();
            if (etag.startsWith("W/")) etag.remove(0, 2);
            if (etag.size() > 2 && etag.startsWith('"') && etag.endsWith('"')) etag = etag.mid(1, etag.size() - 2);
            if (!etag.isEmpty() && !o.contains("etag"_L1)) o.insert("etag"_L1, QString::fromLatin1(etag));
            return o;
        }

        if (http == 503 && deneme < m_ayar.enFazlaDeneme
            && QJsonDocument::fromJson(cevap).object().value("code"_L1).toString() == "space_loading"_L1) {
            bool ok = false;
            const double sn = yanit->rawHeader("Retry-After").trimmed().toDouble(&ok);
            const int ms = ok ? static_cast<int>(std::clamp(sn, 0.0, 3600.0) * 1000) : 1000;
            bekle(std::min(ms, m_ayar.beklemeTavaniMs));
            continue;
        }
        return hataYaz(zarfMetni(cevap, http, yanit->errorString()));
    }
}

}  // namespace kelam::anytype
