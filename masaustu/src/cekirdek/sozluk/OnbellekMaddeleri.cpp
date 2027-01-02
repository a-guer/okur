#include "cekirdek/sozluk/OnbellekMaddeleri.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace kelam {

namespace {

// Cevabın kendisi, ardından `kelime_maddeleri`nin öğeleri: hepsinde maddeler aynı adlarla durur.
QList<BakSonucu> sonuclar(const QByteArray& cevap)
{
    QList<BakSonucu> l{sozluk_json::bak(cevap)};
    const QJsonArray kelimeler = QJsonDocument::fromJson(cevap).object().value(QLatin1String("kelime_maddeleri")).toArray();
    for (const QJsonValue& k : kelimeler)
        if (k.isObject())
            l << sozluk_json::bak(QJsonDocument(k.toObject()).toJson(QJsonDocument::Compact));
    return l;
}

bool bosluk(const QString& s)
{
    return s.trimmed().isEmpty();
}

} // namespace

std::optional<KubbealtiMadde> onbellekKubbealti(const QByteArray& cevap, const QString& id)
{
    for (const BakSonucu& s : sonuclar(cevap)) {
        if (!s.kubbealti || s.kubbealti->id != id)
            continue;
        const KubbealtiOzet& k = *s.kubbealti;
        if (bosluk(k.baslik) || (k.anlamlar.isEmpty() && bosluk(k.giris.value_or(QString()))))
            continue;
        KubbealtiMadde m;
        m.id = k.id;
        m.baslik = k.baslik;
        m.arapca = k.arapca;
        m.gramer = k.gramer;
        m.giris = k.giris;
        m.anlamlar = k.anlamlar;
        return m;
    }
    return std::nullopt;
}

std::optional<SozunMaddesi> onbellekSozu(const QByteArray& cevap, const QString& id, const QString& katliYazilis)
{
    BakSonucu s = sozluk_json::bak(cevap);
    if (bosluk(s.kelime))   // /v1/ifade
        s = sozluk_json::ifade(cevap).madde;
    if (bosluk(katliYazilis))
        return std::nullopt;
    const auto maddesi = [](const KubbealtiOzet& k) {
        return SozunMaddesi{true, k.bicim && k.bicim->cokKelimeli() ? k.bicim : std::nullopt};
    };
    for (const KelimeMaddesi& k : s.kelimeMaddeleri)
        if (k.kubbealti && k.kubbealti->id == id && katliAnahtar(k.soz) == katliYazilis)
            return maddesi(*k.kubbealti);
    if (katliAnahtar(s.kelime) != katliYazilis && katliAnahtar(s.ifade.value_or(QString())) != katliYazilis)
        return std::nullopt;
    return s.kubbealti && s.kubbealti->id == id ? maddesi(*s.kubbealti) : SozunMaddesi{};
}

std::optional<QString> onbellekTdvOzeti(const QByteArray& cevap, const QString& slug)
{
    for (const BakSonucu& s : sonuclar(cevap)) {
        if (!s.tdv || s.tdv->id != slug)
            continue;
        const QString metin = bosluk(s.tdv->ozet) ? s.tdv->tanim : s.tdv->ozet;
        if (!bosluk(metin))
            return metin.trimmed();
    }
    return std::nullopt;
}

} // namespace kelam
