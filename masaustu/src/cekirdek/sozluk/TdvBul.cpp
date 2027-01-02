#include "cekirdek/sozluk/TdvBul.h"

#include <QRegularExpression>

namespace kelam {
namespace {

// Metinde görünmeyen ya da düz metinde resmin yerini tutan karakterler.
bool gorunmez(char32_t c)
{
    return c == 0x00AD || (c >= 0x200B && c <= 0x200F) || c == 0x2060 || c == 0xFEFF || c == 0xFFFC;
}

// Kesme, ayn ve hemze imleri.
bool kesme(char32_t c)
{
    switch (c) {
    case U'\'': case U'`': case U'´': case U'′':
    case 0x2018: case 0x2019: case 0x201A: case 0x201B:   // ‘ ’ ‚ ‛
    case 0x02B9: case 0x02BB: case 0x02BC: case 0x02BD: case 0x02BE: case 0x02BF: case 0x02C0: case 0x02C1:
        return true;
    default:
        return false;
    }
}

bool isaretMi(char32_t c)
{
    return QChar::isMark(c);
}

// Türkçede ayrı harf yapan işaretler: ç ş (çengel), ğ (kısa), ö ü (iki nokta).
bool harfinIsareti(char32_t harf, char32_t isaret)
{
    return (isaret == 0x0327 && (harf == U'c' || harf == U's')) || (isaret == 0x0306 && harf == U'g')
           || (isaret == 0x0308 && (harf == U'o' || harf == U'u'));
}

char32_t kucuk(char32_t c)
{
    return c == U'I' || c == U'İ' || c == U'ı' ? U'i' : QChar::toLower(c);
}

qsizetype uzunluk(char32_t c)
{
    return QChar::requiresSurrogates(c) ? 2 : 1;
}

char32_t kodNoktasi(const QString& s, qsizetype i)
{
    const QChar c = s.at(i);
    if (c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate())
        return QChar::surrogateToUcs4(c, s.at(i + 1));
    return c.unicode();
}

void ekle(KatliMetin& k, QStringView harfler, qsizetype bas, qsizetype son)
{
    for (const QChar c : harfler) {
        k.metin += c;
        k.bas << int(bas);
        k.son << int(son);
    }
}

// Boşluk türleri teke iner (baştaki ve sondaki düşer), görünmeyenler atılır; harfler aynen kalır.
KatliMetin sade(const QString& metin)
{
    KatliMetin k;
    for (qsizetype i = 0; i < metin.size(); ++i) {
        const QChar c = metin.at(i);
        if (gorunmez(c.unicode()))
            continue;
        if (!c.isSpace())
            ekle(k, QStringView(&c, 1), i, i + 1);
        else if (!k.metin.isEmpty() && !k.metin.endsWith(u' '))
            ekle(k, u" ", i, i + 1);
    }
    if (k.metin.endsWith(u' ')) {
        k.metin.chop(1);
        k.bas.removeLast();
        k.son.removeLast();
    }
    return k;
}

bool aranir(TdvOgesi::Tur t)
{
    using Tur = TdvOgesi::Tur;
    return t == Tur::Tanim || t == Tur::BolumBasligi || t == Tur::Paragraf || t == Tur::Bibliyografya;
}

} // namespace

KatliMetin aramayaKatla(const QString& metin)
{
    KatliMetin k;
    k.metin.reserve(metin.size());
    k.bas.reserve(metin.size());
    k.son.reserve(metin.size());
    for (qsizetype i = 0; i < metin.size();) {
        const qsizetype bas = i;
        const char32_t c = kodNoktasi(metin, i);
        i += uzunluk(c);
        if (gorunmez(c) || kesme(c))
            continue;
        if (QChar::isSpace(c)) {
            if (!k.metin.isEmpty() && !k.metin.endsWith(u' '))
                ekle(k, u" ", bas, i);
            continue;
        }
        // Harf, kendi ayrışımı ve ardındaki birleşen işaretleriyle bir bütündür (ḥ, ka + şapka).
        const bool isaretli = i < metin.size() && isaretMi(kodNoktasi(metin, i));
        if (c < 0x80 && !isaretli) {
            const QChar h(ushort(kucuk(c)));
            ekle(k, QStringView(&h, 1), bas, i);
            continue;
        }
        while (i < metin.size() && isaretMi(kodNoktasi(metin, i)))
            i += uzunluk(kodNoktasi(metin, i));
        const QList<uint> parcalar = metin.sliced(bas, i - bas).normalized(QString::NormalizationForm_D).toUcs4();
        QString harfler;
        char32_t son = 0;
        for (const uint p : parcalar) {
            if (!isaretMi(p)) {
                son = kucuk(p);
                harfler += QString::fromUcs4(&son, 1);
            } else if (harfinIsareti(son, p)) {
                const char32_t im = p;
                harfler += QString::fromUcs4(&im, 1);
            }
        }
        ekle(k, harfler.normalized(QString::NormalizationForm_C), bas, i);
    }
    return k;
}

QList<KatliMetin> aramayaKatla(const QList<TdvOgesi>& ogeler)
{
    QList<KatliMetin> l;
    l.reserve(ogeler.size());
    for (const TdvOgesi& o : ogeler)
        l << (aranir(o.tur) ? aramayaKatla(o.duz) : KatliMetin{});
    return l;
}

QList<MetinYeri> katlidaBul(const QList<KatliMetin>& katli, const QString& aranan)
{
    const QString a = aramayaKatla(aranan).metin.trimmed();
    QList<MetinYeri> l;
    if (a.toUcs4().size() < 2)
        return l;
    for (qsizetype o = 0; o < katli.size(); ++o) {
        const KatliMetin& k = katli.at(o);
        for (qsizetype i = k.metin.indexOf(a); i >= 0; i = k.metin.indexOf(a, i + a.size()))
            l << MetinYeri{int(o), k.bas.at(i), k.son.at(i + a.size() - 1)};
    }
    return l;
}

QList<MetinYeri> tdvdeBul(const QList<TdvOgesi>& ogeler, const QString& aranan)
{
    return katlidaBul(aramayaKatla(ogeler), aranan);
}

std::optional<MetinYeri> alintiYeri(const QList<TdvOgesi>& ogeler, int sira, int paragraf, const QString& alinti)
{
    const QString a = sade(alinti).metin;
    const auto ara = [&](qsizetype i) -> std::optional<MetinYeri> {
        const KatliMetin k = sade(ogeler.at(i).duz);
        const qsizetype b = a.isEmpty() ? -1 : k.metin.indexOf(a);
        if (b < 0)
            return std::nullopt;
        return MetinYeri{int(i), k.bas.at(b), k.son.at(b + a.size() - 1)};
    };
    qsizetype hedef = -1;
    QList<qsizetype> bolumde, otekiler;
    for (qsizetype i = 0; i < ogeler.size(); ++i) {
        const TdvOgesi& o = ogeler.at(i);
        if (o.tur != TdvOgesi::Tur::Paragraf)
            continue;
        if (o.bolumSira == sira && o.paragraf == paragraf)
            hedef = i;
        else
            (o.bolumSira == sira ? bolumde : otekiler) << i;
    }
    if (hedef >= 0)
        if (const auto y = ara(hedef))
            return y;
    for (const qsizetype i : bolumde + otekiler)
        if (const auto y = ara(i))
            return y;
    if (hedef < 0)
        return std::nullopt;
    return MetinYeri{int(hedef), 0, 0};
}

bool soruMu(const QString& metin, int eslesme)
{
    const QString m = aramayaKatla(metin).metin.trimmed();
    if (m.toUcs4().size() < 2)
        return false;
    if (m.endsWith(u'?') || eslesme == 0)
        return true;
    // Katlı metinde ı ve i birdir; ç yerine c yazan da sayılır.
    static const QRegularExpression soz(
        QStringLiteral("(?<!\\p{L})(?:"
                       "kim(?:ler)?(?:i|e|de|den|in|le)?(?:dir)?|"
                       "ne(?:ler)?(?:yi|ye|yin|i|e|de|den|in|yle|le)?(?:dir)?|"
                       "ni[çc]in(?:dir)?|niye(?:dir)?|nasil(?:dir)?|"
                       "nere(?:si|ler|li)?(?:ye|yi|de|den|nin)?(?:dir)?|"
                       "hangi(?:si|leri)?(?:ni|ne|nde|nden|nin)?(?:dir)?|"
                       "ka[çc](?:a|i|ta|tan|inci)?(?:tir|dir)?|"
                       "m[iuü](?:dir|dur|dür|dirlar|dirler|durlar|dürler|ydi|ydu|ydü|ymis|ymiş|ymuş|ymüş|yim|yiz|sin|siniz|yken)?"
                       ")(?!\\p{L})"),
        QRegularExpression::UseUnicodePropertiesOption);
    return soz.match(m).hasMatch();
}

} // namespace kelam
