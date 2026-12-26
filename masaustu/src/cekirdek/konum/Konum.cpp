#include "cekirdek/konum/Konum.h"

#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/JsonAlani.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <limits>

namespace kelam::konum {

namespace {

constexpr int ALINTI = 96;
constexpr int BAGLAM = 32;

std::optional<QJsonObject> nesne(const QString& json)
{
    if (json.isEmpty())
        return std::nullopt;
    const QJsonDocument d = QJsonDocument::fromJson(json.toUtf8());
    if (!d.isObject())
        return std::nullopt;
    return d.object();
}

} // namespace

QString href(int bolum)
{
    return QStringLiteral("OEBPS/chapter-%1.xhtml").arg(bolum, 4, 10, QLatin1Char('0'));
}

std::optional<int> hreftenBolum(const QString& href)
{
    static const QRegularExpression desen(QStringLiteral("(?:^|/)chapter-([0-9]{4})\\.xhtml$"));
    const qsizetype diyez = href.indexOf(u'#');
    const QRegularExpressionMatch m = desen.match(diyez < 0 ? href : href.left(diyez));
    if (!m.hasMatch())
        return std::nullopt;
    return m.captured(1).toInt();
}

QString olustur(const Bolum& bolum, int ham, int basiliSira, int basiliSayisi)
{
    const QString& metin = bolum.metin;
    const int uzunluk = int(metin.size());
    const int konum = std::clamp(ham, 0, uzunluk);
    const int alintiSonu = std::min(konum + ALINTI, uzunluk);
    const int onekBasi = std::max(konum - BAGLAM, 0);
    const double ilerleme = basiliSayisi > 1 ? double(basiliSira) / (basiliSayisi - 1)
                                             : double(konum) / std::max(1, uzunluk);
    // QJsonObject anahtarları sıralar; sözleşmedeki sıra (Android locatorJson) için elle dizilir.
    return QStringLiteral("{\"version\":2,\"textPosition\":%1,\"textLength\":%2,\"exact\":%3,\"prefix\":%4,"
                          "\"suffix\":%5,\"progression\":%6,\"href\":%7}")
        .arg(konum)
        .arg(uzunluk)
        .arg(json::yaz(metin.mid(konum, alintiSonu - konum)), json::yaz(metin.mid(onekBasi, konum - onekBasi)),
             json::yaz(metin.mid(alintiSonu, std::min(alintiSonu + BAGLAM, uzunluk) - alintiSonu)), json::yaz(ilerleme),
             json::yaz(href(bolum.sira)));
}

Baslangic geriYukle(const QString& konumJson, double ilerleme, int bolumSayisi)
{
    const int son = std::max(bolumSayisi - 1, 0);
    // Android: (Float readingProgress × chapterCount).toInt().coerceIn(0, son) — aynı yuvarlama için float.
    const float carpim = float(ilerleme) * float(bolumSayisi);
    const int ilerlemedenBolum = std::isnan(carpim) ? 0 : int(std::clamp(carpim, 0.0f, float(son)));

    const auto o = nesne(konumJson);
    if (!o)
        return {ilerlemedenBolum, {}};

    if (json::optString(*o, QStringLiteral("type")) == QLatin1String("lumi_reader_position")) {
        // Eski sayfalı motorun konumu: bölüm + bölüm kesri (+ karakter ofseti).
        const int bolum = std::clamp(json::optInt(*o, QStringLiteral("chapterIndex"), ilerlemedenBolum), 0, son);
        const double kesir = json::optDouble(*o, QStringLiteral("chapterFraction"), 0.0);
        QJsonObject eski{{QStringLiteral("progression"), std::isfinite(kesir) ? kesir : 0.0},
                         {QStringLiteral("href"), href(bolum)}};
        if (o->contains(QStringLiteral("characterOffset")))
            eski.insert(QStringLiteral("textPosition"), json::optInt(*o, QStringLiteral("characterOffset"), 0));
        return {bolum, QString::fromUtf8(QJsonDocument(eski).toJson(QJsonDocument::Compact))};
    }

    const auto bolum = hreftenBolum(json::optString(*o, QStringLiteral("href")));
    return {bolum && *bolum <= son ? *bolum : ilerlemedenBolum, konumJson};
}

std::optional<int> coz(const QString& bolumMetni, const QString& konumJson)
{
    const auto o = nesne(konumJson);
    if (!o)
        return std::nullopt;
    const int uzunluk = int(bolumMetni.size());
    const int konum = json::optInt(*o, QStringLiteral("textPosition"), -1);
    const QString exact = json::optString(*o, QStringLiteral("exact"));
    if (!CapaCozucu::bos(exact)) {
        // Uçlar CapaCozucu'nun kendi kırpmasıyla aynı biçimde önceden kırpılır (taşmasın diye).
        const int bas = std::clamp(konum, 0, uzunluk);
        const int son = int(std::clamp<qint64>(qint64(std::max(konum, 0)) + exact.size(), bas, uzunluk));
        if (const auto aralik = CapaCozucu::coz(bolumMetni, bas, son, exact, CapaCozucu::referans(konumJson, konumJson, exact)))
            return aralik->bas;
    }
    if (konum >= 0)
        return std::min(konum, uzunluk);
    const double ilerleme = json::optDouble(*o, QStringLiteral("progression"), std::numeric_limits<double>::quiet_NaN());
    if (!std::isfinite(ilerleme))
        return std::nullopt;
    // Android kırpmaz ((progression × uzunluk).toInt()); pageOf aralık dışını ilk/son sayfaya düşürür. Burada
    // ofset [0, uzunluk]'a kırpılır: sayfa sonucu aynıdır, sonraki adımlar aralık dışı ofset görmez.
    return int(std::clamp(ilerleme * uzunluk, 0.0, double(uzunluk)));
}

int sayfaSirasi(const Bolum& bolum, int ham)
{
    int bulunan = 0;
    for (int i = 0; i < bolum.sayfalar.size(); ++i) {
        const Sayfa& s = bolum.sayfalar[i];
        std::optional<int> bas;
        for (const QList<Blok>* bloklar : {&s.bloklar, &s.dipnotlar})
            for (const Blok& b : *bloklar)
                bas = std::min(bas.value_or(b.bas()), b.bas());
        if (bas && *bas <= ham)
            bulunan = i;
    }
    return bulunan;
}

double ilerleme(int bolum, int bolumSayisi, int sayfa, int sayfaSayisi)
{
    if (bolumSayisi <= 0)
        return 0;
    const int b = std::clamp(bolum, 0, bolumSayisi - 1);
    const double bolumIlerlemesi = sayfaSayisi <= 0 ? 0.0 : std::clamp((sayfa + 1.0) / sayfaSayisi, 0.0, 1.0);
    return std::clamp((b + bolumIlerlemesi) / bolumSayisi, 0.0, 1.0);
}

} // namespace kelam::konum
