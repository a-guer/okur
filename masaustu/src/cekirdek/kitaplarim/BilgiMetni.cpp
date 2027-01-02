#include "cekirdek/kitaplarim/BilgiMetni.h"

#include <QChar>
#include <QList>

namespace kelam {

namespace {

// Python `str.isspace` kümesi (sunucu bununla böler): \t–\r, U+001C–U+001F, U+0085 ve Unicode boşlukları (Zs, Zl, Zp).
bool pyBosluk(char32_t c)
{
    if ((c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x1F) || c == 0x20 || c == 0x85)
        return true;
    const auto k = QChar::category(c);
    return k == QChar::Separator_Space || k == QChar::Separator_Line || k == QChar::Separator_Paragraph;
}

// Süzülmüş, NFC, boşlukları teke inmiş (baştaki ve sondaki atılmış) kod noktaları; sırası sunucununkiyle aynı.
QList<char32_t> bilgiKodlari(const QString& ham)
{
    QString suzulen;
    suzulen.reserve(ham.size());
    for (qsizetype i = 0; i < ham.size(); ++i) {
        const QChar c = ham.at(i);
        if (c.isHighSurrogate() && i + 1 < ham.size() && ham.at(i + 1).isLowSurrogate()) {
            const char32_t kod = QChar::surrogateToUcs4(c, ham.at(i + 1));
            const auto k = QChar::category(kod);
            if (pyBosluk(kod) || (k != QChar::Other_Control && k != QChar::Other_Format))
                suzulen.append(c).append(ham.at(i + 1));
            ++i;
            continue;
        }
        if (c.isSurrogate())
            continue;   // yalnız vekil: sunucu (Cs) atar
        const char32_t kod = c.unicode();
        const auto k = QChar::category(kod);
        if (pyBosluk(kod) || kod == 0x200C || kod == 0x200D || (k != QChar::Other_Control && k != QChar::Other_Format))
            suzulen.append(c);
    }
    const QString nfc = suzulen.normalized(QString::NormalizationForm_C);
    QList<char32_t> kalan;
    kalan.reserve(nfc.size());
    for (const char32_t kod : nfc.toUcs4()) {
        if (pyBosluk(kod)) {
            if (!kalan.isEmpty() && kalan.last() != U' ')
                kalan.append(U' ');
        } else {
            kalan.append(kod);
        }
    }
    if (!kalan.isEmpty() && kalan.last() == U' ')
        kalan.removeLast();
    return kalan;
}

} // namespace

QString bilgiMetni(const QString& ham)
{
    QList<char32_t> kodlar = bilgiKodlari(ham);
    if (kodlar.size() > BILGI_AZAMI)
        kodlar.resize(BILGI_AZAMI);
    while (!kodlar.isEmpty() && pyBosluk(kodlar.last()))
        kodlar.removeLast();
    QString metin = QString::fromUcs4(kodlar.constData(), kodlar.size());
    for (const QChar c : std::as_const(metin))
        if (c != QChar(0x200C) && c != QChar(0x200D) && c != u' ')
            return metin;
    return {};
}

int bilgiUzunlugu(const QString& ham) { return int(bilgiKodlari(ham).size()); }

SigdirilmisAd bilgiAlaniSigdir(const QString& onceki, const QString& yeni)
{
    return alanSigdir(onceki, yeni, BILGI_AZAMI, bilgiUzunlugu);
}

} // namespace kelam
