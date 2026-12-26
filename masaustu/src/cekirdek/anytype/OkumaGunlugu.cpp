#include "cekirdek/anytype/OkumaGunlugu.h"

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/konum/JsonAlani.h"

#include <QDateTime>
#include <QRegularExpression>

#include <optional>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

const QString OKUMA_KAYDI = u"okuma_kaydi"_s;

// Bölüm alanı: yoksa, sayı değilse ya da eksiyse bilinmiyor (−1).
int bolumAlani(const QJsonObject& belge, const QString& ad)
{
    const int b = json::optInt(belge, ad, -1);
    return b >= 0 ? b : -1;
}

QString bolumAdi(const QList<kelam::Bolum>& bolumler, int sira)
{
    return sira >= 0 && sira < bolumler.size() ? bolumAraligi(bolumler, sira, sira) : QString();
}

}  // namespace

QString cihazOzeti(const QString& cihaz) { return ozet(cihaz, 8); }

QHash<QString, GunlukKatkilari> butunYerelKatkilar(const kelam::Depo& depo)
{
    // Kitap kimliği ':' içerir (herkul:risale:sozler), cihaz kimliği içermez: anahtar sağdan çözülür (K12).
    static const QRegularExpression anahtar(uR"(^(.*):(\d{4}-\d{2}-\d{2}):([^:]+)$)"_s);
    QHash<QString, GunlukKatkilari> l;
    for (const Kayit& k : depo.kayitlar(OKUMA_KAYDI)) {
        if (k.silindi || !k.doc)
            continue;
        const QRegularExpressionMatch m = anahtar.match(k.key);
        if (!m.hasMatch() || !QDate::fromString(m.captured(2), u"yyyy-MM-dd"_s).isValid())
            continue;
        const QJsonObject& d = *k.doc;
        const auto sure = json::sayi(d.value(u"duration"_s)), bas = json::sayi(d.value(u"startTime"_s)),
                   son = json::sayi(d.value(u"endTime"_s));
        if (!sure || !bas || !son || *sure < 0)
            continue;   // bozuk kayıt
        l[m.captured(1)][m.captured(2)][cihazOzeti(m.captured(3))] = GunKatkisi{json::optLong(d, u"duration"_s, 0),
            json::optLong(d, u"startTime"_s, 0), bolumAlani(d, u"startChapter"_s), json::optLong(d, u"endTime"_s, 0),
            bolumAlani(d, u"endChapter"_s)};
    }
    return l;
}

GunlukKatkilari yerelKatkilar(const kelam::Depo& depo, const QString& kitap)
{
    return butunYerelKatkilar(depo).value(kitap);
}

GunlukKatkilari katkilariBirlestir(const GunlukKatkilari& yerel, const GunlukKatkilari& kayitta)
{
    // A3-19: yereldeki satır öbür cihazın bayat kopyası olabilir (Okur eşitlemesi geç kalmış ya da kapalı); okuma_kaydi
    // yalnız büyür, kısa olan eskidir. Kayıttaki uzun süre ezilmez.
    GunlukKatkilari l = kayitta;
    for (auto g = yerel.cbegin(); g != yerel.cend(); ++g) {
        QMap<QString, GunKatkisi>& gun = l[g.key()];
        for (auto c = g.value().cbegin(); c != g.value().cend(); ++c) {
            const auto k = gun.constFind(c.key());
            if (k == gun.cend() || c.value().sure >= k->sure) gun[c.key()] = c.value();
        }
    }
    return l;
}

QList<GunlukAyi> gunlukAylari(const GunlukKatkilari& katkilar, const QList<kelam::Bolum>& bolumler,
    const QList<qint64>& bitirmeler, const QTimeZone& dilim)
{
    struct Gun {
        qint64 sure = 0;
        const GunKatkisi* bas = nullptr;   // en erken başlayan, bölümü bilinen
        const GunKatkisi* son = nullptr;   // en geç biten, bölümü bilinen
        int okumaSirasi = 0;
    };
    QMap<QDate, Gun> gunler;
    for (auto g = katkilar.cbegin(); g != katkilar.cend(); ++g) {
        const QDate tarih = QDate::fromString(g.key(), u"yyyy-MM-dd"_s);
        if (!tarih.isValid())
            continue;
        Gun& gun = gunler[tarih];
        // Eşitlikte cihaz özeti sırasında ilki (QMap sırası; iki istemci aynı satırı yazsın).
        for (const GunKatkisi& c : g.value()) {
            gun.sure += c.sure;
            if (c.basBolum >= 0 && (!gun.bas || c.basZaman < gun.bas->basZaman))
                gun.bas = &c;
            if (c.sonBolum >= 0 && (!gun.son || c.sonZaman > gun.son->sonZaman))
                gun.son = &c;
        }
    }
    // Bitirme günü (A3-15): an bir katkının [basZaman, sonZaman] aralığındaysa o katkının günü (birden çoksa en erken gün;
    // katkılar kayıtta ortak olduğundan dilimleri farklı iki cihaz aynı günü bulur), değilse `dilim`deki tarih (C9).
    // Başlangıcı bilinmeyen katkı (basZaman <= 0) aralık vermez: yoksa kendinden önceki her bitirmeyi üstüne alırdı.
    const auto bitirmeGunu = [&](qint64 an) {
        for (auto g = katkilar.cbegin(); g != katkilar.cend(); ++g) {   // gün anahtarı sırasıyla: en erken gün
            const QDate tarih = QDate::fromString(g.key(), u"yyyy-MM-dd"_s);
            if (!tarih.isValid())
                continue;
            for (const GunKatkisi& c : g.value())
                if (c.basZaman > 0 && c.basZaman <= an && an <= c.sonZaman)
                    return tarih;
        }
        return QDateTime::fromMSecsSinceEpoch(an, dilim).date();
    };
    // Aynı güne iki bitirme düşerse sonuncunun sırası yazılır (24 sa birleşmesinden sonra pratikte olmaz).
    for (qsizetype i = 0; i < bitirmeler.size(); ++i)
        if (const QDate g = bitirmeGunu(bitirmeler[i]); g.isValid())
            gunler[g].okumaSirasi = int(i + 1);

    QList<GunlukAyi> aylar;
    for (auto it = gunler.cbegin(); it != gunler.cend(); ++it) {
        const Gun& g = it.value();
        if (g.sure < GUN_ESIGI_MS && g.okumaSirasi == 0)
            continue;
        const QString ay = kisa_tarih::yilAy(it.key());
        if (aylar.isEmpty() || aylar.last().ay != ay)
            aylar << GunlukAyi{ay, {}};
        aylar.last().satirlar << gunSatiri(it.key(), g.sure, g.bas ? bolumAdi(bolumler, g.bas->basBolum) : QString(),
            g.son ? bolumAdi(bolumler, g.son->sonBolum) : QString(), g.okumaSirasi);
    }
    return aylar;
}

QString gunSatiri(const QDate& tarih, qint64 sureMs, const QString& basAdi, const QString& sonAdi, int okumaSirasi)
{
    if (!tarih.isValid())
        return {};
    QStringList parcalar{kisa_tarih::gun(tarih)};
    if (const QString s = sureMetni(sureMs); !s.isEmpty())
        parcalar << s;
    if (!basAdi.isEmpty() && !sonAdi.isEmpty() && basAdi != sonAdi)
        parcalar << basAdi + u" → "_s + sonAdi;
    else if (!basAdi.isEmpty() || !sonAdi.isEmpty())
        parcalar << (basAdi.isEmpty() ? sonAdi : basAdi);
    if (okumaSirasi == 1)
        parcalar << u"Kitabı bitirdin"_s;
    else if (okumaSirasi >= 2)
        parcalar << u"Kitabı bitirdin (%1. okuma)"_s.arg(okumaSirasi);
    return parcalar.join(u" · "_s);
}

QString sureMetni(qint64 ms)
{
    const qint64 dakika = ms > 0 ? (ms + 30'000) / 60'000 : 0;
    if (dakika <= 0)
        return {};
    if (dakika < 60)
        return u"%1 dk"_s.arg(dakika);
    const qint64 saat = dakika / 60, kalan = dakika % 60;
    return kalan == 0 ? u"%1 sa"_s.arg(saat) : u"%1 sa %2 dk"_s.arg(saat).arg(kalan);
}

}  // namespace kelam::anytype
