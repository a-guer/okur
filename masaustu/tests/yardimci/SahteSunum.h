#pragma once

// Sunumun kişi uçlarının sahtesi (server/sunum.py'nin sözleşmesi) ve uydurma kişi kayıtları. Sunucunun gerçeğine karşı
// sınama: tst_sunum_sunucu.

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/SahteHttpSunucusu.h"

#include <QCryptographicHash>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QTimeZone>
#include <QUrlQuery>

#include <memory>

namespace kelam::sinama {

using namespace Qt::StringLiterals;

inline QString okurKimligi(int n)
{
    return u'o' + u"%1"_s.arg(n, 24, 16, QChar(u'0'));   // çıplak u'0' Qt 6.8'de arg(double, …) seçtirir
}
inline qint64 gunBasi(int gun)   // 2026-01-<gun>, UTC
{
    return QDate(2026, 1, 1).addDays(gun - 1).startOfDay(QTimeZone::UTC).toMSecsSinceEpoch();
}

class SahteSunum {
public:
    enum class Ariza { Yok, BaskaEpoch, Yanlis401, Yok403, Yok404, Cok429, Bozuk500, Kopuk, Yanitsiz };

    SahteSunum() : sunucu_([this](const SahteHttpSunucusu::Istek& i) { return isle(i); }) {}

    QUrl adres() const { return sunucu_.adres(); }
    SahteHttpSunucusu& http() { return sunucu_; }
    static inline const QString ANAHTAR = QString(43, u'k');

    void okur(const QString& id, const QString& ad)
    {
        const QMutexLocker k(&kilit_);
        okurlar_.append({id, ad, ++saat_, 1, 0, {}});
    }
    void cikar(const QString& id)
    {
        const QMutexLocker k(&kilit_);
        okurlar_.removeIf([&](const Okur& o) { return o.id == id; });
    }
    void bosListe(bool bos)   // sunucu ayakta, kimse izin vermemiş
    {
        const QMutexLocker k(&kilit_);
        bosListe_ = bos;
    }
    void adDegistir(const QString& id, const QString& ad)
    {
        const QMutexLocker k(&kilit_);
        bul(id)->ad = ad;
    }
    void izinYenile(const QString& id)   // kapatıp açtı
    {
        const QMutexLocker k(&kilit_);
        bul(id)->verildi = ++saat_;
    }
    void epochArtir(const QString& id)   // sunucudaki kayıtları silindi
    {
        const QMutexLocker k(&kilit_);
        Okur* o = bul(id);
        ++o->epoch;
        o->seq = 0;
        o->kayitlar.clear();
    }
    // Aynı anahtarın eskisinin yerine geçer; doc boşsa silinmiş kayıt.
    void kayit(const QString& id, const QString& ns, const QString& key, const QJsonObject& doc, bool silindi = false)
    {
        const QMutexLocker k(&kilit_);
        Okur* o = bul(id);
        o->kayitlar.removeIf([&](const QJsonObject& r) { return r[u"ns"].toString() == ns && r[u"key"].toString() == key; });
        ekle(*o, ns, key, doc, silindi);
    }
    // Çok kayıt (anahtarlar yeni olmalı): eskiyi aramadan.
    void kayitlar(const QString& id, const QList<std::tuple<QString, QString, QJsonObject>>& l)
    {
        const QMutexLocker k(&kilit_);
        Okur* o = bul(id);
        for (const auto& [ns, key, doc] : l)
            ekle(*o, ns, key, doc, false);
    }
    // Verilmeyen bir ad alanı değişti: seq ilerler, kayıt çıkmaz.
    void gizliDegisiklik(const QString& id)
    {
        const QMutexLocker k(&kilit_);
        ++bul(id)->seq;
    }
    void ariza(Ariza a, const QByteArray& yolParcasi = {})   // yolParcasi: yalnız bunu içeren isteklerde
    {
        const QMutexLocker k(&kilit_);
        ariza_ = a;
        arizaYolu_ = yolParcasi;
    }
    // app/src/test/resources/kitaplarim/v1 fikstüründeki kitap.
    void paylas(const QString& kitap, bool paylasiliyor)
    {
        const QMutexLocker k(&kilit_);
        if (paylasiliyor)
            paylasilan_.insert(kitap);
        else
            paylasilan_.remove(kitap);
    }

    int istekSayisi(const QByteArray& parca) const
    {
        int n = 0;
        for (const auto& i : sunucu_.istekler())
            n += i.yol.contains(parca);
        return n;
    }

private:
    struct Okur {
        QString id, ad;
        qint64 verildi, epoch, seq;
        QList<QJsonObject> kayitlar;   // seq artan
    };
    Okur* bul(const QString& id)
    {
        for (Okur& o : okurlar_)
            if (o.id == id)
                return &o;
        return nullptr;
    }
    static void ekle(Okur& o, const QString& ns, const QString& key, const QJsonObject& doc, bool silindi)
    {
        const qint64 seq = ++o.seq;
        o.kayitlar.append({{u"ns"_s, ns}, {u"key"_s, key}, {u"doc"_s, silindi ? QJsonValue() : QJsonValue(doc)},
                           {u"hlc"_s, u"%1-0000-c%2"_s.arg(gunBasi(1) + seq, 13, 10, QChar(u'0')).arg(QString(16, u'a'))},
                           {u"deleted"_s, silindi}, {u"seq"_s, seq}});
    }
    static SahteHttpSunucusu::Yanit json(const QJsonObject& o, int durum = 200)
    {
        return {durum, QJsonDocument(o).toJson(QJsonDocument::Compact)};
    }

    SahteHttpSunucusu::Yanit isle(const SahteHttpSunucusu::Istek& i)
    {
        const QMutexLocker k(&kilit_);
        if (i.yol.contains(arizaYolu_)) {
            switch (ariza_) {
            case Ariza::Yanlis401:
                return json({{u"error"_s, u"sunum_unauthorized"_s}}, 401);
            case Ariza::Yok403:
                return json({{u"error"_s, u"sunum_izni_yok"_s}}, 403);
            case Ariza::Yok404:
                return json({{u"error"_s, u"not_found"_s}}, 404);
            case Ariza::Cok429:
                return json({{u"error"_s, u"rate_limited"_s}}, 429);
            case Ariza::Bozuk500:
                return json({}, 500);
            case Ariza::Kopuk:
                return {.kopar = true};
            case Ariza::Yanitsiz:
                return {.yanitsiz = true};
            case Ariza::Yok:
            case Ariza::BaskaEpoch:
                break;
            }
        }
        if (i.yontem != "GET" || i.basliklar.value("authorization") != "Bearer " + ANAHTAR.toLatin1())
            return json({{u"error"_s, u"sunum_unauthorized"_s}}, 401);
        const QUrl u(QString::fromLatin1(i.yol));
        const QStringList y = u.path().split(u'/', Qt::SkipEmptyParts);   // v1 sunum …
        const QUrlQuery s(u);
        if (y.value(2) == u"okurlar") {
            QJsonArray l;
            for (const Okur& o : bosListe_ ? QList<Okur>() : okurlar_)
                l << QJsonObject{{u"id"_s, o.id}, {u"ad"_s, o.ad}, {u"verildi"_s, o.verildi}, {u"epoch"_s, o.epoch}, {u"seq"_s, o.seq}};
            return json({{u"okurlar"_s, l}});
        }
        if (y.value(2) == u"okur" && y.value(4) == u"kayitlar") {
            const Okur* o = bul(y.value(3));
            if (!o)
                return json({{u"error"_s, u"sunum_izni_yok"_s}}, 403);
            const qint64 since = s.queryItemValue(u"since"_s).toLongLong();
            const int sinir = s.queryItemValue(u"limit"_s).toInt();
            QJsonArray l;
            bool more = false;
            qint64 next = since;
            const auto ilk = std::partition_point(o->kayitlar.cbegin(), o->kayitlar.cend(),
                                                  [&](const QJsonObject& r) { return r[u"seq"].toInteger() <= since; });
            for (auto r = ilk; r != o->kayitlar.cend(); ++r) {
                if (l.size() == sinir) {
                    more = true;
                    break;
                }
                l << *r;
                next = (*r)[u"seq"].toInteger();
            }
            return json({{u"changes"_s, l}, {u"next"_s, more ? next : std::max(next, o->seq)}, {u"more"_s, more},
                         {u"epoch"_s, o->epoch + (ariza_ == Ariza::BaskaEpoch ? 1 : 0)}});
        }
        if (y.value(2) == u"kitap" && paylasilan_.contains(y.value(3))) {
            const QString kok = u"" KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/v1/"_s;
            QFile f(y.value(4) == u"paket" ? kok + u"manifestler/"_s + y.value(3) + u".json"_s
                                           : kok + y.value(3) + u'/' + y.mid(5).join(u'/'));
            if (f.open(QIODevice::ReadOnly) && f.seek(s.queryItemValue(u"ofset"_s).toLongLong()))
                return {200, f.readAll()};
        }
        return json({{u"error"_s, u"not_found"_s}}, 404);
    }

    mutable QMutex kilit_;
    QList<Okur> okurlar_;
    bool bosListe_ = false;
    QSet<QString> paylasilan_;
    qint64 saat_ = 1'700'000'000'000;
    Ariza ariza_ = Ariza::Yok;
    QByteArray arizaYolu_;
    SahteHttpSunucusu sunucu_;   // en son: işleyicisi üyelere bakar
};

// ---- uydurma belgeler (sunucunun verdiği alanlar) ----

inline QJsonObject notBelgesi(const QString& kitap, const Bolum& b, const QString& secili, const QString& not_, const QString& renk,
                              const QString& tur = u"highlight"_s, int gun = 2)
{
    const int bas = int(b.metin.indexOf(secili)), son = bas + int(secili.size());
    return {{u"bookId"_s, kitap}, {u"chapterIndex"_s, b.sira}, {u"startPosition"_s, bas}, {u"endPosition"_s, son},
            {u"startLocatorJson"_s, QJsonValue()}, {u"endLocatorJson"_s, QJsonValue()}, {u"selectedText"_s, secili},
            {u"note"_s, not_}, {u"color"_s, renk}, {u"type"_s, tur}, {u"createdAt"_s, gunBasi(gun)}};
}
inline QJsonObject sozcukBelgesi(const QString& gorunen, int gun = 2)
{
    return {{u"gorunen"_s, gorunen}, {u"katliAnahtar"_s, katliAnahtar(gorunen)}, {u"tdvBaslik"_s, gorunen.toUpper()},
            {u"tdvTanim"_s, u"Uydurma tanım."_s}, {u"tdvTur"_s, u"dogrudan"_s}, {u"ilkBakis"_s, gunBasi(gun)}, {u"sonBakis"_s, gunBasi(gun)}};
}
// Bölümün `ofset`inden sonraki ilk `kelime`ye bakış.
inline QJsonObject bakisBelgesi(const QString& sozcuk, const QString& kitap, const Bolum& b, const QString& kelime, int ofset = 0,
                                int gun = 2)
{
    const int konum = int(b.metin.indexOf(kelime, ofset));
    const int bas = std::max(0, konum - 60);
    return {{u"sozcuk"_s, sozcuk}, {u"kitapId"_s, kitap}, {u"bolum"_s, b.sira}, {u"konum"_s, konum}, {u"locatorJson"_s, QJsonValue()},
            {u"cevreMetin"_s, b.metin.mid(bas, konum - bas + kelime.size() + 60)}, {u"tarih"_s, gunBasi(gun)},
            {u"katliYazilis"_s, katliAnahtar(kelime)}};
}
inline QJsonObject eklenenBelgesi(const QString& baslik, const QString& ozet = u"var"_s)
{
    return {{u"title"_s, baslik}, {u"author"_s, u"Uydurma Yazar"_s}, {u"kaynakBicimi"_s, u"epub"_s},
            {u"durum"_s, u"hazir"_s}, {u"paketOzeti"_s, ozet}};
}
inline QJsonObject kelimeNotuBelgesi(const QString& sozcuk, const QString& metin, int gun = 2)
{
    return {{u"sozcuk"_s, sozcuk}, {u"metin"_s, metin}, {u"olusturma"_s, gunBasi(gun)}, {u"guncelleme"_s, gunBasi(gun)}};
}
inline QJsonObject sureBelgesi(qint64 ms)
{
    return {{u"duration"_s, ms}, {u"startTime"_s, 0}, {u"endTime"_s, 0}};
}

// Pırlanta düzeninde tek kitaplık külliyat: `makaleler` makale, her birinde `sayfalar` sayfa; metin(m, s) sayfanın yazısı.
inline bool kulliyatYaz(const QString& kok, const QString& ad, int makaleler, int sayfalar,
                        const std::function<QString(int, int)>& metin)
{
    const auto yaz = [](const QString& yol, const QByteArray& icerik) {
        QFile f(yol);
        return QDir().mkpath(QFileInfo(yol).path()) && f.open(QIODevice::WriteOnly) && f.write(icerik) == icerik.size();
    };
    QJsonArray l;
    for (int m = 0; m < makaleler; ++m) {
        QJsonArray sayfa;
        for (int s = 0; s < sayfalar; ++s)
            sayfa << QJsonObject{{u"pageNumber"_s, m * sayfalar + s + 1}, {u"content"_s, u"<p>"_s + metin(m, s) + u"</p>"_s}};
        l << QJsonObject{{u"id"_s, u"m%1"_s.arg(m)}, {u"title"_s, u"Makale %1"_s.arg(m + 1)}, {u"pages"_s, sayfa}};
    }
    return yaz(kok + u"/corpus/books.json"_s, "[]")
           && yaz(kok + u"/corpus/pirlanta/"_s + ad + u".json"_s, QJsonDocument(l).toJson(QJsonDocument::Compact));
}

} // namespace kelam::sinama
