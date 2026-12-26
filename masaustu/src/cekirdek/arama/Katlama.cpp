#include "cekirdek/arama/Katlama.h"

#include <QHash>

namespace kelam {

namespace {

// Java Character.getType: L*, N*, M* (Normallestirme.kt isLetterDigitOrMark).
bool harfRakamIsaret(QChar c)
{
    return c.isLetterOrNumber() || c.isMark();
}

// APOSTROPHES = ' ’ ‘ ` ´ ʼ ʹ ʻ
bool kesme(QChar c)
{
    switch (c.unicode()) {
    case u'\'': case 0x2019: case 0x2018: case u'`': case 0x00B4: case 0x02BC: case 0x02B9: case 0x02BB:
        return true;
    default:
        return false;
    }
}

// Normallestirme.kt collapseWhitespace: buraya yalnız ' ' (ve harf/işaret) gelir.
QString bosluklariTekle(const QString& s)
{
    QString sonuc;
    sonuc.reserve(s.size());
    bool bosluk = false;
    for (QChar c : s) {
        if (c == u' ') {
            bosluk = !sonuc.isEmpty();
            continue;
        }
        if (bosluk)
            sonuc += u' ';
        bosluk = false;
        sonuc += c;
    }
    return sonuc;
}

} // namespace

QString gucluAnahtar(const QString& deger)
{
    QString n = deger.normalized(QString::NormalizationForm_C);
    n.replace(u'I', u'ı').replace(QChar(0x0130), u'i');
    n = n.toLower();
    QString s;
    s.reserve(n.size());
    for (QChar c : std::as_const(n)) {
        if (harfRakamIsaret(c))
            s += c;
        else if (kesme(c))
            s += u'\'';
        else
            s += u' ';
    }
    return bosluklariTekle(s);
}

QString katliAnahtar(const QString& deger)
{
    const QString ayrik = gucluAnahtar(deger).normalized(QString::NormalizationForm_D);
    QString s;
    s.reserve(ayrik.size());
    for (QChar c : ayrik) {
        if (c.unicode() == 0x0302 || c.unicode() == 0x0304 || kesme(c))
            continue;
        s += harfRakamIsaret(c) ? c : QChar(u' ');
    }
    return bosluklariTekle(s).normalized(QString::NormalizationForm_C);
}

const QRegularExpression& kelimeDeseni()
{
    static const QRegularExpression desen(QStringLiteral(u"[\\p{L}\\p{M}]+(?:['’\\-][\\p{L}\\p{M}]+)*"),
                                          QRegularExpression::UseUnicodePropertiesOption);
    return desen;
}

QList<std::pair<int, int>> boyamaAraliklari(const QString& metin, const QSet<QString>& kume)
{
    QList<std::pair<int, int>> sonuc;
    if (kume.isEmpty())
        return sonuc;
    // Kaynaktaki yumuşak tire (U+00AD, "Haz­reti") kelimeyi bölmesin: tiresiz metinde aranır, harita tiresiz ofseti
    // özgün ofsete çevirir (kelimeDokunusu ile aynı kural). Tire yoksa metin olduğu gibi kullanılır.
    const bool tireli = metin.contains(QChar(0x00AD));
    QString temiz;
    QList<int> harita;
    if (tireli) {
        temiz.reserve(metin.size());
        harita.reserve(metin.size());
        for (int i = 0; i < metin.size(); ++i) {
            if (metin.at(i).unicode() == 0x00AD)
                continue;
            temiz += metin.at(i);
            harita << i;
        }
    }
    const QString& aranan = tireli ? temiz : metin;
    QHash<QString, QString> katlanmis;
    for (auto it = kelimeDeseni().globalMatch(aranan); it.hasNext();) {
        const QRegularExpressionMatch e = it.next();
        const QString kelime = e.captured();
        auto k = katlanmis.constFind(kelime);
        if (k == katlanmis.cend())
            k = katlanmis.insert(kelime, katliAnahtar(kelime));
        if (!kume.contains(*k))
            continue;
        const int bas = int(e.capturedStart()), son = int(e.capturedEnd());
        sonuc.append(tireli ? std::pair<int, int>{harita[bas], harita[son - 1] + 1} : std::pair<int, int>{bas, son});
    }
    return sonuc;
}

} // namespace kelam
