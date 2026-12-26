#include "arayuz/BicimUygulayici.h"

#include <QColor>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

constexpr int ArapcaOzelligi = QTextFormat::UserProperty + 1;
constexpr qreal ARAPCA_SATIR = 1.8;   // okuyucu: Arapçalı satır en az 1.8 × Arapça boyu (Dizgici)

QColor renk(const QVariantMap& renkler, const QString& ad)
{
    const QVariant v = renkler.value(ad);
    return v.canConvert<QColor>() ? v.value<QColor>() : QColor();
}

} // namespace

void BicimUygulayici::belgeyeUygula(QTextDocument* belge, const QVariantList& araliklar, const QVariantMap& renkler)
{
    if (!belge)
        return;
    const int uzunluk = belge->characterCount() - 1;   // son paragraf ayırıcısı hariç
    QTextCursor imlec(belge);
    imlec.beginEditBlock();
    imlec.select(QTextCursor::Document);
    imlec.setCharFormat(QTextCharFormat());

    const QColor egikRengi = renk(renkler, u"egik"_s), baglantiRengi = renk(renkler, u"baglanti"_s),
                 arapcaRengi = renk(renkler, u"arapca"_s);
    const QString arapcaAilesi = renkler.value(u"arapcaAilesi"_s).toString();
    const qreal arapcaPunto = renkler.value(u"arapcaPunto"_s).toReal();
    int arapcaKarakter = 0;
    for (const QVariant& v : araliklar) {
        if (v.metaType().id() != QMetaType::QVariantMap)
            continue;
        const QVariantMap a = v.toMap();
        const int bas = std::clamp(a.value(u"bas"_s).toInt(), 0, uzunluk);
        const int son = std::clamp(a.value(u"son"_s).toInt(), 0, uzunluk);
        if (son <= bas)
            continue;
        QTextCharFormat f;
        if (a.value(u"kalin"_s).toBool())
            f.setFontWeight(QFont::Bold);
        if (a.value(u"egik"_s).toBool()) {
            f.setFontItalic(true);
            if (egikRengi.isValid())
                f.setForeground(egikRengi);
        }
        if (a.value(u"arapca"_s).toBool()) {
            f.setProperty(ArapcaOzelligi, true);
            if (!arapcaAilesi.isEmpty())
                f.setFontFamilies(QStringList{arapcaAilesi});
            if (arapcaPunto > 0)
                f.setProperty(QTextFormat::FontPixelSize, int(std::lround(arapcaPunto)));
            if (arapcaRengi.isValid())
                f.setForeground(arapcaRengi);
            arapcaKarakter += son - bas;
        }
        if (a.value(u"baglanti"_s).toBool()) {
            f.setFontUnderline(true);
            if (baglantiRengi.isValid())
                f.setForeground(baglantiRengi);
        }
        imlec.setPosition(bas);
        imlec.setPosition(son, QTextCursor::KeepAnchor);
        imlec.mergeCharFormat(f);
    }

    // Blok biçimi: satır yüksekliği ve yön (önceki uygulamanınki üstüne yazılır).
    QTextBlockFormat bf;
    const qreal satir = renkler.value(u"satirYuksekligi"_s).toReal();
    if (satir > 0)
        bf.setLineHeight(arapcaKarakter > 0 && arapcaPunto > 0 ? std::max(satir, ARAPCA_SATIR * arapcaPunto) : satir,
                         QTextBlockFormat::FixedHeight);
    const bool sagdan = uzunluk > 0 && arapcaKarakter >= uzunluk;
    bf.setLayoutDirection(sagdan ? Qt::RightToLeft : Qt::LeftToRight);
    imlec.select(QTextCursor::Document);
    imlec.mergeBlockFormat(bf);
    imlec.endEditBlock();
}

QVariantMap BicimUygulayici::belgedeBicim(QTextDocument* belge, int konum)
{
    if (!belge || konum < 0 || konum >= belge->characterCount() - 1)
        return {};
    QTextCursor imlec(belge);
    imlec.setPosition(konum + 1);   // charFormat imlecin solundaki karakterin biçimi
    const QTextCharFormat f = imlec.charFormat();
    const QTextBlockFormat bf = imlec.blockFormat();
    return {{u"kalin"_s, f.fontWeight() >= QFont::Bold},
            {u"egik"_s, f.fontItalic()},
            {u"altiCizili"_s, f.fontUnderline()},
            {u"arapca"_s, f.boolProperty(ArapcaOzelligi)},
            {u"sagdanSola"_s, bf.layoutDirection() == Qt::RightToLeft},
            {u"renk"_s, f.hasProperty(QTextFormat::ForegroundBrush) ? f.foreground().color() : QColor()}};
}

void BicimUygulayici::uygula(QQuickTextDocument* belge, const QVariantList& araliklar, const QVariantMap& renkler) const
{
    belgeyeUygula(belge ? belge->textDocument() : nullptr, araliklar, renkler);
}

QVariantMap BicimUygulayici::bicimAt(QQuickTextDocument* belge, int konum) const
{
    return belgedeBicim(belge ? belge->textDocument() : nullptr, konum);
}

} // namespace kelam
