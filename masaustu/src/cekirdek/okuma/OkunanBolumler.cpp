#include "cekirdek/okuma/OkunanBolumler.h"

#include <algorithm>
#include <optional>

namespace kelam {

namespace {
const QString KITAP_KIMLIGI = QStringLiteral("bookId");
const QString BOLUM = QStringLiteral("bolum");
const QString ILK = QStringLiteral("ilk");
const QString SON = QStringLiteral("son");
} // namespace

QString okunan_bolum::anahtar(const QString& kitap, int bolum)
{
    return kitap + u':' + QString::number(bolum);
}

QJsonObject okunanBolumBirlestir(const QJsonObject& a, const QJsonObject& b)
{
    // Eksik ya da sayı olmayan ilk/son o tarafta yok sayılır (0 sayılsaydı ilk 0'a çökerdi).
    const auto birles = [&](const QString& alan, bool kucuk) {
        std::optional<qint64> sonuc;
        for (const QJsonObject* o : {&a, &b}) {
            const QJsonValue v = o->value(alan);
            if (!v.isDouble())
                continue;
            const qint64 d = v.toInteger();
            sonuc = !sonuc ? d : (kucuk ? std::min(*sonuc, d) : std::max(*sonuc, d));
        }
        return sonuc;
    };
    QJsonObject sonuc = a;
    if (const auto ilk = birles(ILK, true))
        sonuc.insert(ILK, *ilk);   // qint64 → tam sayı
    if (const auto son = birles(SON, false))
        sonuc.insert(SON, *son);
    return sonuc;
}

bool OkunanBolumYazici::yaz(const QString& kitap, int bolum, qint64 simdi)
{
    const QString key = okunan_bolum::anahtar(kitap, bolum);
    bool yazildi = false;
    if (!depo_.islem([&] {
            const std::optional<Kayit> eski = depo_.kayit(okunan_bolum::NS, key);
            QJsonObject yeni{{KITAP_KIMLIGI, kitap}, {BOLUM, bolum}, {ILK, simdi}, {SON, simdi}};
            if (eski && !eski->silindi && eski->doc) {
                // Kısma: canlı kaydın son'undan en çok SON_ARALIGI_MS geçmediyse yazılmaz (eşitleme trafiği).
                if (simdi - eski->doc->value(SON).toInteger() < okunan_bolum::SON_ARALIGI_MS)
                    return;
                yeni = okunanBolumBirlestir(yeni, *eski->doc);
            }
            depo_.yerelYaz(okunan_bolum::NS, key, yeni, hlc_.damga(simdi));
            yazildi = true;
        }))
        throw DepoHatasi("OkunanBolumYazici/yaz: işlem geri alındı");
    return yazildi;
}

QSet<int> okunanBolumler(const Depo& depo, const QString& kitap)
{
    QSet<int> kume;
    for (const Kayit& k : depo.kayitlar(okunan_bolum::NS)) {
        if (k.silindi || !k.doc || k.doc->value(KITAP_KIMLIGI).toString() != kitap)
            continue;
        const QJsonValue b = k.doc->value(BOLUM);
        if (!b.isDouble() || b.toInt(-1) < 0)
            continue;
        kume.insert(b.toInt());
    }
    return kume;
}

void BolumGorunumIzleyici::gorundu(const QString& kitap, int bolum, int sayfa, qint64 simdi)
{
    if (izliyor_ && kitap == kitap_ && bolum == bolum_ && sayfa == sayfa_)
        return;   // aynı sayfa: süre sürer
    izliyor_ = true;
    bildirildi_ = false;
    kitap_ = kitap;
    bolum_ = bolum;
    sayfa_ = sayfa;
    bas_ = simdi;
}

void BolumGorunumIzleyici::birak()
{
    izliyor_ = false;
    bildirildi_ = false;
}

std::optional<BolumGorunumIzleyici::Okundu> BolumGorunumIzleyici::kontrol(qint64 simdi)
{
    if (!izliyor_ || bildirildi_ || simdi - bas_ < okunan_bolum::ESIK_MS)
        return std::nullopt;
    bildirildi_ = true;
    return Okundu{kitap_, bolum_};
}

} // namespace kelam
