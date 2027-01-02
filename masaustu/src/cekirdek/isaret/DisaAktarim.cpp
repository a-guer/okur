#include "cekirdek/isaret/DisaAktarim.h"

#include "cekirdek/konum/CapaCozucu.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <climits>

namespace kelam {

namespace {

constexpr int OZET_KOD_NOKTASI = 5;   // EXCERPT_CODE_POINTS

// Kotlin String.trim(): baştan ve sondan Char.isWhitespace() karakterleri.
QString kirp(const QString& s)
{
    qsizetype bas = 0, son = s.size();
    while (bas < son && CapaCozucu::bos(s.mid(bas, 1)))
        ++bas;
    while (son > bas && CapaCozucu::bos(s.mid(son - 1, 1)))
        --son;
    return s.mid(bas, son - bas);
}

// collapseWhitespace: Java \s+ (yalnız [ \t\n\x0B\f\r]) → " ", sonra trim.
QString bosluklariBirlestir(const QString& s)
{
    static const QRegularExpression bosluk(QStringLiteral("[ \\t\\n\\x0B\\f\\r]+"));
    return kirp(QString(s).replace(bosluk, QStringLiteral(" ")));
}

// n kod noktasından sonraki UTF-16 ofseti (offsetByCodePoints; vekil çifti tek kod noktası).
qsizetype kodNoktasiOfseti(const QString& s, qsizetype n)
{
    qsizetype i = 0;
    for (; i < s.size() && n > 0; --n)
        i += s.at(i).isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate() ? 2 : 1;
    return i;
}

qsizetype kodNoktasi(const QString& s)
{
    qsizetype n = 0;
    for (qsizetype i = 0; i < s.size(); ++n)
        i += s.at(i).isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate() ? 2 : 1;
    return n;
}

QString ilkKodNoktalari(const QString& s, int n)
{
    return s.left(kodNoktasiOfseti(s, n));
}

QString sonKodNoktalari(const QString& s, int n)
{
    return s.mid(kodNoktasiOfseti(s, std::max<qsizetype>(0, kodNoktasi(s) - n)));
}

QString bolumBasligi(int bolum, const QHash<int, QString>& basliklar, const DisaAktarimEtiketleri& e)
{
    const QString b = kirp(basliklar.value(bolum));
    return b.isEmpty() ? e.bolumNo(bolum + 1) : b;
}

// Kotlin trimEnd().
QString sonuKirp(const QString& s)
{
    qsizetype son = s.size();
    while (son > 0 && CapaCozucu::bos(s.mid(son - 1, 1)))
        --son;
    return s.left(son);
}

} // namespace

QString disaAktarimMetni(const QString& kitapBasligi, const QList<Isaret>& isaretler,
                         const QList<DisaAktarimYerImi>& yerImleri, const QHash<int, QString>& bolumBasliklari,
                         const DisaAktarimEtiketleri& e)
{
    QString m;
    const auto satir = [&m](const QString& s = {}) {
        m += s;
        m += u'\n';
    };
    const auto baslik = [&](const QString& ad) { satir(QStringLiteral("【") + ad + QStringLiteral("：】")); };
    const auto alan = [&](const QString& ad, const QString& deger) {
        satir(QStringLiteral("【") + ad + QStringLiteral("】") + deger);
    };

    baslik(e.vurgular);
    for (const Isaret& i : isaretler) {
        if (i.notlu() || i.tur == TUR_BOLUM)
            continue;
        satir();
        alan(e.vurgulananMetin, kirp(i.secili));
        alan(e.bolum, bolumBasligi(i.bolum, bolumBasliklari, e));
        alan(e.kitap, kitapBasligi);
    }

    satir();
    baslik(e.notlar);
    for (const Isaret& i : isaretler) {
        if (!i.notlu())
            continue;
        satir();
        alan(e.kaynakMetin, kirp(i.secili));
        alan(e.not_, kirp(i.notMetni));
        alan(e.bolum, bolumBasligi(i.bolum, bolumBasliklari, e));
        alan(e.kitap, kitapBasligi);
    }

    satir();
    baslik(e.yerImleri);
    for (const DisaAktarimYerImi& y : yerImleri) {
        satir();
        alan(e.yerImiMetni, sayfaOzeti(y.sayfaMetni, y.yerImi.baslik, e.sayfaYok));
        const QString b = kirp(y.bolumBasligi);
        alan(e.bolum, b.isEmpty() ? e.bolumNo(y.yerImi.bolum + 1) : b);
        alan(e.kitap, kitapBasligi);
    }
    return sonuKirp(m) + u'\n';
}

QString sayfaOzeti(const std::optional<QString>& sayfaMetni, const QString& yedek, const QString& sayfaYok)
{
    const QString sayfa = kirp(QString(sayfaMetni.value_or(QString()))
                                   .replace(QStringLiteral("\r\n"), QStringLiteral("\n"))
                                   .replace(u'\r', u'\n'));
    if (CapaCozucu::bos(sayfa)) {
        const QString y = kirp(yedek);
        return CapaCozucu::bos(y) ? sayfaYok : y;
    }
    QString ilkParagraf;
    for (const QString& s : sayfa.split(u'\n')) {
        const QString k = kirp(s);
        if (!k.isEmpty()) {
            ilkParagraf = bosluklariBirlestir(k);
            break;
        }
    }
    const QString duz = bosluklariBirlestir(sayfa);
    if (kodNoktasi(duz) <= OZET_KOD_NOKTASI * 2)
        return duz;
    return ilkKodNoktalari(ilkParagraf, OZET_KOD_NOKTASI) + u'…' + sonKodNoktalari(duz, OZET_KOD_NOKTASI);
}

QString onerilenDosyaAdi(const QString& kitapBasligi, const QString& ek)
{
    static const QRegularExpression gecersiz(QStringLiteral("[\\\\/:*?\"<>|]"));
    QString ad = kirp(QString(kitapBasligi).replace(gecersiz, QStringLiteral("_")));
    if (CapaCozucu::bos(ad))
        ad = QStringLiteral("Okur");
    return ad + u'-' + ek + QStringLiteral(".txt");
}

std::optional<QString> yerImiSayfaMetni(const Bolum& bolum, const YerImi& yerImi)
{
    const auto enKucukBas = [](const Sayfa& s) {
        int bas = INT_MAX;
        for (const Blok& b : s.bloklar)
            bas = std::min(bas, b.bas());
        return bas;
    };
    const Sayfa* sayfa = nullptr;
    if (const std::optional<int> ofset = yerImi.karakter()) {
        for (const Sayfa& s : bolum.sayfalar)
            if (enKucukBas(s) <= *ofset)
                sayfa = &s;
        if (!sayfa && !bolum.sayfalar.isEmpty())
            sayfa = &bolum.sayfalar.first();
    } else {
        const qsizetype sira = qsizetype(yerImi.konum);
        if (sira >= 0 && sira < bolum.sayfalar.size())
            sayfa = &bolum.sayfalar.at(sira);
        else if (!bolum.sayfalar.isEmpty())
            sayfa = &bolum.sayfalar.last();
    }
    if (!sayfa || sayfa->bloklar.isEmpty())
        return std::nullopt;
    const int bas = enKucukBas(*sayfa);
    int son = 0;
    for (const Blok& b : sayfa->bloklar)
        son = std::max(son, b.son());
    if (bas < 0 || son < bas || son > bolum.metin.size())
        return std::nullopt;
    return bolum.metin.mid(bas, son - bas);
}

} // namespace kelam
