#include "cekirdek/konum/CapaCozucu.h"

#include "cekirdek/konum/JsonAlani.h"

#include <QJsonDocument>
#include <QList>

#include <algorithm>
#include <cmath>

namespace kelam {

namespace {

constexpr int BAGLAM = 32;   // CONTEXT_LENGTH

// Kotlin Char.isWhitespace(): Character.isWhitespace || Character.isSpaceChar, yani Zs/Zl/Zp kategorileri
// (NBSP dahil) ile U+0009–U+000D ve U+001C–U+001F. (QChar::isSpace U+001C–1F'i almaz, U+0085'i alır.)
bool kotlinBoslugu(QChar c)
{
    const char16_t u = c.unicode();
    if ((u >= 0x09 && u <= 0x0D) || (u >= 0x1C && u <= 0x1F))
        return true;
    switch (c.category()) {
    case QChar::Separator_Space:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return true;
    default:
        return false;
    }
}

bool capaBoslugu(QChar c)   // isAnchorWhitespace
{
    const char16_t u = c.unicode();
    return kotlinBoslugu(c) || u == 0x00A0 || u == 0x200B || u == 0x200C || u == 0x200D || u == 0x2060 || u == 0xFEFF;
}

struct Olagan {
    QString deger;
    QList<int> kaynak;   // deger[i]'nin kaynak metindeki ofseti
};

Olagan olaganlastir(const QString& s)
{
    Olagan o;
    o.deger.reserve(s.size());
    o.kaynak.reserve(s.size());
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (!capaBoslugu(s[i])) {
            o.deger.append(s[i]);
            o.kaynak.append(int(i));
        }
    }
    return o;
}

QString olagan(const QString& s)
{
    QString o;
    o.reserve(s.size());
    for (QChar c : s)
        if (!capaBoslugu(c))
            o.append(c);
    return o;
}

int ortakSon(QStringView kaynak, QStringView beklenen)   // commonSuffixLength
{
    int n = 0;
    while (n < kaynak.size() && n < beklenen.size() && kaynak[kaynak.size() - 1 - n] == beklenen[beklenen.size() - 1 - n])
        ++n;
    return n;
}

int ortakBas(QStringView kaynak, QStringView beklenen)   // commonPrefixLength
{
    int n = 0;
    while (n < kaynak.size() && n < beklenen.size() && kaynak[n] == beklenen[n])
        ++n;
    return n;
}

std::optional<double> beklenenKonum(const std::optional<MetinReferansi>& r, qsizetype olaganUzunluk)
{
    if (!r)
        return std::nullopt;
    if (r->textPosition && r->textLength && *r->textLength > 0)
        return double(std::max(0, *r->textPosition)) / *r->textLength * double(olaganUzunluk);
    if (r->progression && std::isfinite(*r->progression))
        return std::clamp(*r->progression, 0.0, 1.0) * double(olaganUzunluk);
    return std::nullopt;
}

// Kayıtlı aralık, v2 konumunun gösterdiği yerle uyuşuyor mu (aynı alıntının başka bir geçişi değil mi)?
bool kayitliAralikUyusur(int depoBas, qsizetype uzunluk, const QString& exact, const std::optional<MetinReferansi>& r)
{
    if (!r || !r->textPosition)
        return true;
    if (!r->textLength || *r->textLength <= 0)
        return true;
    if (uzunluk <= 0)
        return true;
    const double kayitli = double(depoBas) / double(uzunluk);
    const double konum = double(*r->textPosition) / *r->textLength;
    const double payi = double(olagan(exact).size()) / double(uzunluk) * 2.0;
    return std::abs(kayitli - konum) <= std::max(0.02, payi);
}

std::optional<QJsonObject> nesne(const QString& json)
{
    if (json.isNull())
        return std::nullopt;
    const QJsonDocument d = QJsonDocument::fromJson(json.toUtf8());
    if (!d.isObject())
        return std::nullopt;
    return d.object();
}

} // namespace

bool CapaCozucu::bosluk(QChar c)
{
    return kotlinBoslugu(c);
}

bool CapaCozucu::bos(const QString& metin)
{
    return std::all_of(metin.cbegin(), metin.cend(), kotlinBoslugu);
}

std::optional<CapaCozucu::Aralik> CapaCozucu::coz(const QString& metin, int depoBas, int depoSon, const QString& secili,
                                                  const std::optional<MetinReferansi>& referans)
{
    const QString exact = referans && !bos(referans->exact) ? referans->exact : secili;
    if (metin.isEmpty() || bos(exact))
        return std::nullopt;

    const int uzunluk = int(metin.size());
    const int bas = std::clamp(depoBas, 0, uzunluk);
    const int son = std::clamp(depoSon, bas, uzunluk);
    if (bas < son && olagan(metin.mid(bas, son - bas)) == olagan(exact)
        && kayitliAralikUyusur(bas, uzunluk, exact, referans))
        return Aralik{bas, son};

    const Olagan kaynak = olaganlastir(metin);
    const QString aranan = olagan(exact);
    if (aranan.isEmpty() || kaynak.deger.isEmpty())
        return std::nullopt;

    const QString onek = olagan(referans ? referans->prefix : QString()).right(BAGLAM);
    const QString sonek = olagan(referans ? referans->suffix : QString()).left(BAGLAM);
    const double beklenen = beklenenKonum(referans, kaynak.deger.size())
                                .value_or(double(bas) / double(uzunluk) * double(kaynak.deger.size()));

    // En iyi aday: bağlam puanı en yüksek, sonra beklenen konuma en yakın, sonra ilk.
    struct Aday {
        qsizetype bas;
        int puan;
        double uzaklik;
    };
    std::optional<Aday> enIyi;
    const QStringView kv(kaynak.deger);
    for (qsizetype imlec = 0; imlec <= kaynak.deger.size() - aranan.size();) {
        const qsizetype bulunan = kaynak.deger.indexOf(aranan, imlec);
        if (bulunan < 0)
            break;
        const int puan = ortakSon(kv.left(bulunan), onek) + ortakBas(kv.mid(bulunan + aranan.size()), sonek);
        const Aday a{bulunan, puan, std::abs(double(bulunan) - beklenen)};
        if (!enIyi || a.puan > enIyi->puan || (a.puan == enIyi->puan && a.uzaklik < enIyi->uzaklik))
            enIyi = a;   // eşitlikte ilk (küçük bas) kalır: adaylar artan sırada gelir
        imlec = bulunan + 1;
    }
    if (!enIyi)
        return std::nullopt;
    const int kaynakBas = kaynak.kaynak[enIyi->bas];
    const int kaynakSon = kaynak.kaynak[enIyi->bas + aranan.size() - 1] + 1;
    return Aralik{kaynakBas, std::min(kaynakSon, uzunluk)};
}

std::optional<MetinReferansi> CapaCozucu::referans(const QString& basJson, const QString& sonJson, const QString& secili)
{
    const auto bas = nesne(basJson);
    if (!bas)
        return std::nullopt;
    const auto son = nesne(sonJson);
    MetinReferansi r;
    const int surum = json::optInt(*bas, QStringLiteral("version"), 1);
    const QString exact = json::optString(*bas, QStringLiteral("exact"));
    r.exact = bos(exact) ? secili : exact;
    r.prefix = json::optString(*bas, QStringLiteral("prefix"));
    r.suffix = surum >= 2 ? json::optString(*bas, QStringLiteral("suffix")) : QString();
    if (bas->contains(QStringLiteral("textPosition")))
        r.textPosition = std::max(0, json::optInt(*bas, QStringLiteral("textPosition"), 0));
    auto uzunluk = [](const QJsonObject& o) -> std::optional<int> {
        const int n = json::optInt(o, QStringLiteral("textLength"), 0);
        return n > 0 ? std::optional(n) : std::nullopt;
    };
    if (bas->contains(QStringLiteral("textLength")))
        r.textLength = uzunluk(*bas);
    else if (son && son->contains(QStringLiteral("textLength")))
        r.textLength = uzunluk(*son);
    const double ilerleme = json::optDouble(*bas, QStringLiteral("progression"), std::nan(""));
    if (std::isfinite(ilerleme))
        r.progression = ilerleme;
    return r;
}

} // namespace kelam
