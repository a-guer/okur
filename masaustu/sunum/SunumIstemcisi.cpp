#include "sunum/SunumIstemcisi.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

#include <utility>

namespace kelam::sunum {
namespace {

constexpr qint64 LISTE_AZAMI = 1024 * 1024;
constexpr qint64 SAYFA_AZAMI = 16 * 1024 * 1024;   // sunucunun sayfası en çok 4 MiB
constexpr int AD_AZAMI = 60;

const char* metin(SunumHatasi::Tur t)
{
    switch (t) {
    case SunumHatasi::Tur::AnahtarGecersiz:
        return "Sunum anahtarı geçersiz";
    case SunumHatasi::Tur::IzinYok:
        return "Kişinin izni yok";
    case SunumHatasi::Tur::UcYok:
        return "Sunucuda sunum uçları yok";
    case SunumHatasi::Tur::CokIstek:
        return "Sunucu beklememizi istedi";
    case SunumHatasi::Tur::Ulasilamadi:
        break;
    }
    return "Sunucuya ulaşılamadı";
}

} // namespace

SunumHatasi::SunumHatasi(Tur t) : std::runtime_error(metin(t)), tur(t) {}

SunumIstemcisi::SunumIstemcisi(const QUrl& sunucu, QString anahtar, int zamanAsimiMs, AgIptali iptal)
    : istemci_(sunucu, zamanAsimiMs, std::move(iptal)), anahtar_(std::move(anahtar))
{
}

QJsonObject SunumIstemcisi::al(const QString& yol, qint64 enCokBayt)
{
    using Tur = SunumHatasi::Tur;
    try {
        return istemci_.cagir("GET", yol, anahtar_, std::nullopt, enCokBayt);
    } catch (const SunucuHatasi& h) {
        throw SunumHatasi(h.durum == 401   ? Tur::AnahtarGecersiz
                          : h.durum == 403 ? Tur::IzinYok
                          : h.durum == 404 ? Tur::UcYok
                          : h.durum == 429 ? Tur::CokIstek
                                           : Tur::Ulasilamadi);
    } catch (const AgHatasi&) {
        throw SunumHatasi(Tur::Ulasilamadi);
    }
}

QList<Okur> SunumIstemcisi::okurlar()
{
    static const QRegularExpression kimlik(QStringLiteral("\\Ao[0-9a-f]{24}\\z"));
    const QJsonValue liste = al(QStringLiteral("v1/sunum/okurlar"), LISTE_AZAMI).value(u"okurlar");
    if (!liste.isArray())
        throw SunumHatasi(SunumHatasi::Tur::Ulasilamadi);
    QList<Okur> l;
    QSet<QString> gorulen;
    for (const QJsonValue& v : liste.toArray()) {
        const QJsonObject o = v.toObject();
        Okur k;
        k.id = o.value(u"id").toString();
        if (!kimlik.match(k.id).hasMatch() || gorulen.contains(k.id))
            continue;
        gorulen.insert(k.id);
        k.ad = o.value(u"ad").toString().simplified().left(AD_AZAMI).trimmed();
        if (k.ad.isEmpty())
            k.ad = QStringLiteral("Okur");
        k.verildi = o.value(u"verildi").toInteger();
        k.epoch = o.value(u"epoch").toInteger();
        k.seq = o.value(u"seq").toInteger();
        l << k;
    }
    return l;
}

CekYaniti SunumIstemcisi::kayitlar(const QString& id, qint64 since, int limit)
{
    try {
        return cekYanitiCoz(al(QStringLiteral("v1/sunum/okur/%1/kayitlar?since=%2&limit=%3").arg(id).arg(since).arg(limit),
                               SAYFA_AZAMI),
                            since);
    } catch (const AgHatasi&) {
        throw SunumHatasi(SunumHatasi::Tur::Ulasilamadi);
    }
}

} // namespace kelam::sunum
