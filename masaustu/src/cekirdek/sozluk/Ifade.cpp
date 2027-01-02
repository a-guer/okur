#include "cekirdek/sozluk/Ifade.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/sozluk/Baglam.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace kelam {
namespace {

QString kenariAt(const QString& s)
{
    static const QString KENAR = QStringLiteral(" \t\n.,;:!?…()[]{}«»‹›\"“”„*/|-—―");
    qsizetype bas = 0, son = s.size();
    while (bas < son && KENAR.contains(s.at(bas)))
        ++bas;
    while (son > bas && KENAR.contains(s.at(son - 1)))
        --son;
    return s.mid(bas, son - bas);
}

bool tireCesidi(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= 0x2010 && u <= 0x2013) || u == 0x2212 || u == 0xFE63 || u == 0xFF0D;
}

QString bitisikAnahtar(const QString& s)
{
    static const QRegularExpression yinelenen(QStringLiteral("(\\p{L})\\1+"), QRegularExpression::UseUnicodePropertiesOption);
    return katliAnahtar(s).remove(u' ').replace(QChar(0x0131), u'i').replace(yinelenen, QStringLiteral("\\1"));
}

// Uzatmalı harflerin bitisikAnahtar'daki yerleri.
QSet<qsizetype> uzatmalar(const QString& s)
{
    const QString harfler = gucluAnahtar(s).remove(u' ').remove(u'\'');
    QSet<qsizetype> yerler;
    for (qsizetype i = 0; i < harfler.size(); ++i)
        if (katliAnahtar(harfler.at(i)) != harfler.at(i))
            yerler.insert(bitisikAnahtar(harfler.first(i + 1)).size() - 1);
    return yerler;
}

} // namespace

QString ifadeDuzelt(const QString& s)
{
    static const QRegularExpression yumusakBolunme(QStringLiteral("\\x{00AD}\\s*\\n\\s*"),
                                                   QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression bolunme(QStringLiteral("(?<=\\w)-\\s+(?=\\w)"), QRegularExpression::UseUnicodePropertiesOption);
    QString n = s.normalized(QString::NormalizationForm_C);
    for (QChar& c : n)
        if (tireCesidi(c))
            c = u'-';
    n.remove(yumusakBolunme);
    QString t;
    t.reserve(n.size());
    for (const QChar c : std::as_const(n)) {
        if (c.isSpace() || c.category() == QChar::Other_Control)
            t += u' ';
        else if (c.category() != QChar::Other_Format)
            t += c;
    }
    t = t.simplified();
    t.remove(bolunme);
    return kenariAt(t);
}

QStringList ifadeParcalari(const QString& s)
{
    static const QRegularExpression ek(QStringLiteral("^-?(y?[ıiuü])$"));
    QStringList sonuc;
    const QStringList hamlar = ifadeDuzelt(s).split(u' ', Qt::SkipEmptyParts);
    for (const QString& ham : hamlar) {
        QString kucuk = ham;
        kucuk = kucuk.replace(QChar(0x0130), u'i').replace(u'I', QChar(0x0131)).toLower();
        if (const auto m = ek.match(kucuk); m.hasMatch() && !sonuc.isEmpty()) {
            sonuc.last() += u'-' + m.captured(1);
            continue;
        }
        const QString kelime = kenariAt(ham);
        if (!katliAnahtar(kelime).isEmpty())
            sonuc << kelime;
    }
    return sonuc;
}

SecimTuru secimTuru(const QString& s)
{
    const qsizetype n = ifadeParcalari(s).size();
    if (n < 2)
        return SecimTuru::Tek;
    return n <= EN_COK_IFADE_KELIMESI && ifadeDuzelt(s).toUcs4().size() <= EN_UZUN_IFADE ? SecimTuru::Obek : SecimTuru::Uzun;
}

QList<BakIstegi> parcaIstekleri(const BakIstegi& secim)
{
    static const QSet<QString> ATLANAN{QStringLiteral("ve"), QStringLiteral("ile"), QStringLiteral("bir"), QStringLiteral("bu"),
                                       QStringLiteral("o"), QStringLiteral("da"), QStringLiteral("de"), QStringLiteral("ki")};
    const QStringList kelimeler = ifadeParcalari(secim.kelime);
    const QString metin = secim.genisSol + kelimeler.join(u' ') + secim.genisSag;
    QList<BakIstegi> l;
    int konum = int(secim.genisSol.size());
    for (const QString& k : kelimeler) {
        const int bas = konum;
        konum += int(k.size()) + 1;
        if (l.size() < EN_COK_IFADE_PARCASI && !ATLANAN.contains(gucluAnahtar(k)))
            l << bakIstegi(metin, bas, k);
    }
    return l;
}

bool baslikObeginMi(const QString& baslik, const QString& ifade)
{
    static const QRegularExpression parantez(QStringLiteral("\\s*\\([^)]*\\)"));
    static const QRegularExpression ayrac(QStringLiteral("\\s*[–—]\\s*"));
    const QString obek = ifadeParcalari(ifade).join(u' ');
    const QString aranan = bitisikAnahtar(obek);
    if (aranan.isEmpty())
        return false;
    const QStringList yazilislar = QString(baslik).remove(parantez).split(ayrac);
    const QSet<qsizetype> uzun = uzatmalar(obek);
    return std::any_of(yazilislar.cbegin(), yazilislar.cend(), [&](const QString& y) {
        if (bitisikAnahtar(y) != aranan)
            return false;
        const QSet<qsizetype> u = uzatmalar(y);
        return u.contains(uzun) || uzun.contains(u);
    });
}

QString ifadeOneki(const QString& ifade, QStringView surum)
{
    return QStringLiteral("ifade") + surum.toString() + u'|' + gucluAnahtar(ifadeDuzelt(ifade));
}

QString ifadeAnahtari(const BakIstegi& istek, QStringView surum)
{
    return ifadeOneki(istek.kelime, surum) + u'|' + gucluAnahtar(istek.genisSol) + u'|' + gucluAnahtar(istek.genisSag);
}

} // namespace kelam
