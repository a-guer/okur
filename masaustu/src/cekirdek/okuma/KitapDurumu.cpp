#include "cekirdek/okuma/KitapDurumu.h"

#include "cekirdek/konum/JsonAlani.h"

namespace kelam {

namespace {
const QString ILERLEME = QStringLiteral("readingProgress");
const QString KONUM = QStringLiteral("locatorJson");
const QString SON_OKUMA = QStringLiteral("lastReadTime");
const QString FAVORI = QStringLiteral("isFavorite");
const QString RAFTA = QStringLiteral("rafta");
} // namespace

KitapDurumu KitapDurumu::belgeden(const QString& kimlik, const std::optional<QJsonObject>& doc, bool silindi)
{
    KitapDurumu d;
    d.kimlik = kimlik;
    d.silindi = silindi;
    if (doc) {
        d.ilerleme = json::optDouble(*doc, ILERLEME, 0.0);
        d.konumJson = json::optString(*doc, KONUM);   // null/eksik → boş (metinYaDaNull)
        d.sonOkuma = json::optLong(*doc, SON_OKUMA, 0);
        d.favori = json::optBoolean(*doc, FAVORI, false);
        d.rafta = json::optBoolean(*doc, RAFTA, true);
    }
    if (silindi)
        d.rafta = false;   // kitap satırı silinmez; silme = raftan kaldırma
    return d;
}

QJsonObject KitapDurumu::belge() const
{
    return QJsonObject{
        {ILERLEME, ilerleme},
        {KONUM, konumJson.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(konumJson)},
        {SON_OKUMA, sonOkuma},   // qint64 → tam sayı yazılır
        {FAVORI, favori},
        {RAFTA, rafta},
    };
}

QJsonObject kitapBirlestir(const QJsonObject& yerel, const QJsonObject& uzak)
{
    const KitapDurumu y = KitapDurumu::belgeden({}, yerel, false);
    const KitapDurumu u = KitapDurumu::belgeden({}, uzak, false);
    KitapDurumu b = y;
    b.favori = u.favori;
    b.rafta = u.rafta;
    QJsonObject sonuc = uzak;
    const QJsonObject alanlar = b.belge();
    for (auto it = alanlar.begin(); it != alanlar.end(); ++it)
        sonuc.insert(it.key(), it.value());
    return sonuc;
}

} // namespace kelam
