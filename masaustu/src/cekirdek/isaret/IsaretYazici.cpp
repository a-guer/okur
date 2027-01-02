#include "cekirdek/isaret/IsaretYazici.h"

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretRenkleri.h"

#include <string>

namespace kelam {

namespace {

// Depodaki canlı belge (yoksa boş): yeni belge onun üstüne yazılır, bilinmeyen alanlar korunur.
QJsonObject taban(const Depo& depo, const QString& ns, const QString& key)
{
    const std::optional<Kayit> k = depo.kayit(ns, key);
    return k && !k->silindi && k->doc ? *k->doc : QJsonObject();
}

} // namespace

IsaretYazici::IsaretYazici(Depo& depo, Hlc& hlc) : depo_(depo), hlc_(hlc) {}

void IsaretYazici::islem(const char* ad, const std::function<void()>& is)
{
    // Depo::islem istisnayı yutar: asıl neden (sorgu adı + SQLite hata metni; belge içeriği değil) iletiye taşınır.
    std::string neden;
    const bool tamam = depo_.islem([&] {
        try {
            is();
        } catch (const std::exception& h) {
            neden = h.what();
            throw;
        }
    });
    if (!tamam)
        throw DepoHatasi(std::string("IsaretYazici::") + ad + ": işlem geri alındı"
                         + (neden.empty() ? std::string() : ": " + neden));
}

QString IsaretYazici::damga(const QString& ns, const QString& anahtar)
{
    if (const std::optional<Kayit> k = depo_.kayit(ns, anahtar))
        hlc_.gozlem(k->hlc);
    return hlc_.damga();
}

void IsaretYazici::notTabaniKoy(const QString& anahtar)
{
    // Bekleyen yazım varken taban o yazımın başladığı hâldir, değişmez. Kayıt yoksa (yeni not) uzaktan aynı anahtar gelemez.
    if (depo_.gidenHlc(isaret_ns::NOT, anahtar))
        return;
    const std::optional<Kayit> k = depo_.kayit(isaret_ns::NOT, anahtar);
    if (!k || k->silindi || !k->doc) {
        depo_.durumSil(NOT_TABANI + anahtar);
        return;
    }
    depo_.durumYaz(NOT_TABANI + anahtar, k->doc->value(QStringLiteral("note")).toString());
    depo_.durumYaz(NOT_TABANI_HLC + anahtar, k->hlc);
}

void IsaretYazici::planYaz(const IsaretPlani& plan)
{
    islem("planYaz", [&] {
        for (const Isaret& i : plan.silinen)
            if (!i.anahtar.isEmpty()) {
                notTabaniKoy(i.anahtar);
                depo_.yerelSil(isaret_ns::NOT, i.anahtar, damga(isaret_ns::NOT, i.anahtar));
            }
        // Güncelleme yalnız canlı kayda (Room @Update: satır yoksa hiçbir şey): bayat görünümden yapılan düzenleme
        // uzaktan silinmiş işareti diriltmez.
        for (const Isaret& i : plan.guncellenen) {
            if (i.anahtar.isEmpty())
                continue;
            const std::optional<Kayit> k = depo_.kayit(isaret_ns::NOT, i.anahtar);
            if (!k || k->silindi || !k->doc)
                continue;
            notTabaniKoy(i.anahtar);
            depo_.yerelYaz(isaret_ns::NOT, i.anahtar, i.belge(*k->doc), damga(isaret_ns::NOT, i.anahtar));
        }
        for (const Isaret& i : plan.eklenen)
            if (!i.anahtar.isEmpty()) {
                notTabaniKoy(i.anahtar);
                depo_.yerelYaz(isaret_ns::NOT, i.anahtar, i.belge(taban(depo_, isaret_ns::NOT, i.anahtar)),
                               damga(isaret_ns::NOT, i.anahtar));
            }
    });
}

void IsaretYazici::yerImiYaz(const YerImi& y)
{
    if (y.anahtar.isEmpty())
        return;
    islem("yerImiYaz", [&] {
        // Kayıt yoksa ekleme (yeni anahtar); varsa güncelleme ve yalnız canlıysa (Room @Update): silinmiş yer imi
        // dirilmez.
        const std::optional<Kayit> k = depo_.kayit(isaret_ns::YER_IMI, y.anahtar);
        if (k && (k->silindi || !k->doc))
            return;
        depo_.yerelYaz(isaret_ns::YER_IMI, y.anahtar, y.belge(k ? *k->doc : QJsonObject()), hlc_.damga());
    });
}

void IsaretYazici::yerImiSil(const QString& anahtar)
{
    if (anahtar.isEmpty())
        return;
    islem("yerImiSil", [&] { depo_.yerelSil(isaret_ns::YER_IMI, anahtar, hlc_.damga()); });
}

std::optional<QString> IsaretYazici::notMetniYaz(const QString& anahtar, const QString& beklenen, const QString& metin)
{
    std::optional<QString> yeni;
    islem("notMetniYaz", [&] {
        const std::optional<Kayit> k = depo_.kayit(isaret_ns::NOT, anahtar);
        if (!k || k->silindi || !k->doc || k->hlc != beklenen)
            return;
        notTabaniKoy(anahtar);
        QJsonObject doc = *k->doc;
        doc[QStringLiteral("note")] = metin;
        const QString d = damga(isaret_ns::NOT, anahtar);
        depo_.yerelYaz(isaret_ns::NOT, anahtar, doc, d);
        yeni = d;
    });
    return yeni;
}

bool IsaretYazici::notSil(const QString& anahtar, const QString& beklenen)
{
    bool silindi = false;
    islem("notSil", [&] {
        const std::optional<Kayit> k = depo_.kayit(isaret_ns::NOT, anahtar);
        if (!k || k->silindi || k->hlc != beklenen)
            return;
        notTabaniKoy(anahtar);
        const QString d = damga(isaret_ns::NOT, anahtar);
        const Isaret i = k->doc ? Isaret::belgeden(anahtar, *k->doc, 0) : Isaret();
        // Renkli vurgunun notu silinince vurgu kalır; metni boyamayan kayıt (bölüm notu, "Not al"; P38) bütünüyle gider.
        if (!metinBoyanmaz(i.tur, i.renk) && i.son > i.bas) {
            QJsonObject doc = *k->doc;   // vurgu kalır
            doc[QStringLiteral("note")] = QString();
            depo_.yerelYaz(isaret_ns::NOT, anahtar, doc, d);
        } else {
            depo_.yerelSil(isaret_ns::NOT, anahtar, d);
        }
        silindi = true;
    });
    return silindi;
}

} // namespace kelam
