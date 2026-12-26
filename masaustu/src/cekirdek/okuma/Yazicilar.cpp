#include "cekirdek/okuma/Yazicilar.h"

#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QDateTime>

#include <algorithm>

namespace kelam {

namespace {
const QString KITAP = QStringLiteral("kitap");
const QString OKUMA_KAYDI = QStringLiteral("okuma_kaydi");
const QString OKUMA_ARALIGI = QStringLiteral("okuma_araligi");
const QString SURE = QStringLiteral("duration");
const QString BASLANGIC = QStringLiteral("startTime");
const QString BITIS = QStringLiteral("endTime");
const QString KITAP_KIMLIGI = QStringLiteral("bookId");
const QString BASLANGIC_BOLUMU = QStringLiteral("startChapter");
const QString BITIS_BOLUMU = QStringLiteral("endChapter");
} // namespace

// Eklenen kitabın rafta olması yalnız `kitaplarim` kaydındandır; `kitap` kaydında kalmış rafta=false yazımla düzelir
// (denetim I-2).
static void eklenenRafta(const QString& kitap, QJsonObject& doc)
{
    if (kitaplarimKimligi(kitap))
        doc.insert(QStringLiteral("rafta"), true);
}

KitapDurumu KitapYazici::konumYaz(const QString& kitap, const QString& konumJson, double ilerleme, qint64 simdi)
{
    const std::optional<Kayit> eski = depo_.kayit(KITAP, kitap);
    const bool silindi = eski && eski->silindi;
    // Var olan belge temeldir (isFavorite, rafta ve bilinmeyen alanlar korunur). Silinmiş kayıt (raftan
    // kaldırılmış) belgesiz sayılır; eksik sözleşme alanları belgeden()'in varsayılanlarıyla (silinmişse
    // rafta=false) tamamlanır.
    QJsonObject doc = eski && !silindi && eski->doc ? *eski->doc : QJsonObject();
    const QJsonObject varsayilan = KitapDurumu::belgeden(kitap, eski ? eski->doc : std::nullopt, silindi).belge();
    for (auto it = varsayilan.begin(); it != varsayilan.end(); ++it)
        if (!doc.contains(it.key()))
            doc.insert(it.key(), it.value());
    eklenenRafta(kitap, doc);

    KitapDurumu yeni = KitapDurumu::belgeden(kitap, doc, false);
    yeni.ilerleme = ilerleme;
    yeni.konumJson = konumJson;
    yeni.sonOkuma = simdi;
    const QJsonObject konumAlanlari = yeni.belge();
    for (const QString& alan : {QStringLiteral("readingProgress"), QStringLiteral("locatorJson"), QStringLiteral("lastReadTime")})
        doc.insert(alan, konumAlanlari.value(alan));

    const QString hlc = hlc_.damga(simdi);
    // Gerçek konum değişikliği: bekleyen yazım artık "yalnız son okuma" değildir (taban işareti kalkar).
    if (!depo_.islem([&] {
            depo_.yerelYaz(KITAP, kitap, doc, hlc);
            depo_.durumSil(SON_OKUMA_TABANI + kitap);
        }))
        throw DepoHatasi("KitapYazici/konumYaz: işlem geri alındı");
    return yeni;
}

std::optional<KitapDurumu> KitapYazici::sonOkumaYaz(const QString& kitap, qint64 simdi)
{
    const std::optional<Kayit> eski = depo_.kayit(KITAP, kitap);
    if (!eski || eski->silindi || !eski->doc || KitapDurumu::belgeden(kitap, eski->doc, false).konumJson.isEmpty())
        return std::nullopt;
    QJsonObject doc = *eski->doc;
    doc.insert(QStringLiteral("lastReadTime"), simdi);   // qint64 → tam sayı
    eklenenRafta(kitap, doc);
    // Bekleyen yazım yoksa bu yazım "yalnız son okuma"dır: üstüne yazıldığı kaydın HLC'si taban olarak saklanır.
    // Eşitleme, tabandan daha yeni bir uzak kayıt görürse konumu uzaktan alır (inceleme 1). Gerçek bir konum
    // yazımı bekliyorsa (taban yok) ona dokunulmaz; önceki son okumanın tabanı varsa o kalır.
    const bool bekleyen = depo_.gidenHlc(KITAP, kitap).has_value();
    const QString hlc = hlc_.damga(simdi);
    if (!depo_.islem([&] {
            depo_.yerelYaz(KITAP, kitap, doc, hlc);
            if (!bekleyen)
                depo_.durumYaz(SON_OKUMA_TABANI + kitap, eski->hlc);
        }))
        throw DepoHatasi("KitapYazici/sonOkumaYaz: işlem geri alındı");
    return KitapDurumu::belgeden(kitap, doc, false);
}

QString OkumaKaydiYazici::kayitAnahtari(const QString& kitap, qint64 son, const QString& cihaz)
{
    const QDate tarih = QDateTime::fromMSecsSinceEpoch(son).date();   // yerel saat
    return kitap + u':' + QString::asprintf("%04d-%02d-%02d", tarih.year(), tarih.month(), tarih.day()) + u':' + cihaz;
}

void OkumaKaydiYazici::oturumYaz(const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum)
{
    if (son <= bas)
        return;
    const bool tamam = depo_.islem([&] {
        // okuma_kaydi: gün başına bir satır (ReaderViewModel.saveReadingSession + updateRecordDuration).
        const QString anahtar = kayitAnahtari(kitap, son, cihaz_);
        const std::optional<Kayit> eski = depo_.kayit(OKUMA_KAYDI, anahtar);
        QJsonObject kayit;
        if (eski && !eski->silindi && eski->doc) {
            kayit = *eski->doc;
            kayit.insert(SURE, json::optLong(kayit, SURE, 0) + (son - bas));
            kayit.insert(BITIS, son);
            if (!kayit.contains(BASLANGIC))
                kayit.insert(BASLANGIC, bas);
        } else {
            kayit = QJsonObject{{SURE, son - bas}, {BASLANGIC, bas}, {BITIS, son}};
        }
        // Günün başladığı bölüm ilk bilinen değerdir; bittiği bölüm son bilinen.
        if (basBolum >= 0 && !kayit.contains(BASLANGIC_BOLUMU))
            kayit.insert(BASLANGIC_BOLUMU, basBolum);
        if (sonBolum >= 0)
            kayit.insert(BITIS_BOLUMU, sonBolum);
        depo_.yerelYaz(OKUMA_KAYDI, anahtar, kayit, hlc_.damga());

        // okuma_araligi (recordReadingInterval): son aralık sürüyorsa uzar, değilse yeni aralık.
        std::optional<qint64> sonBas;
        std::optional<Kayit> sonAralik;
        if (const auto sonAnahtar = depo_.durum(SON_ARALIK)) {
            bool sayi = false;
            const qint64 b = sonAnahtar->mid(sonAnahtar->indexOf(u':') + 1).toLongLong(&sayi);
            sonAralik = depo_.kayit(OKUMA_ARALIGI, *sonAnahtar);
            if (sayi && sonAralik && !sonAralik->silindi && sonAralik->doc)
                sonBas = b;
        }
        if (sonBas) {
            QJsonObject d = *sonAralik->doc;
            const qint64 sonBitis = json::optLong(d, BITIS, *sonBas);
            if (json::optString(d, KITAP_KIMLIGI) == kitap && bas >= *sonBas && bas - sonBitis <= ARALIK_BIRLESME_MS) {
                d.insert(BITIS, std::max(sonBitis, son));
                depo_.yerelYaz(OKUMA_ARALIGI, sonAralik->key, d, hlc_.damga());
                return;
            }
        }
        const QString yeni = cihaz_ + u':' + QString::number(bas);
        depo_.yerelYaz(OKUMA_ARALIGI, yeni, QJsonObject{{BITIS, son}, {KITAP_KIMLIGI, kitap}}, hlc_.damga());
        // Android'de "son aralık" en büyük startTime'lı olandır: geriye giden saatle açılan aralık onu değiştirmez.
        if (!sonBas || bas >= *sonBas)
            depo_.durumYaz(SON_ARALIK, yeni);
    });
    if (!tamam)
        throw DepoHatasi("OkumaKaydiYazici/oturumYaz: işlem geri alındı");
}

} // namespace kelam
