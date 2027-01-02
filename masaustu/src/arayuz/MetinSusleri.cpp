#include "arayuz/MetinSusleri.h"

#include "arayuz/CizimDugumleri.h"

#include <QAbstractTextDocumentLayout>
#include <QGlyphRun>
#include <QRawFont>
#include <QQuickWindow>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

// Bağlantı parçasının [bas, son) satırlardaki kutuları: f(satır, kutu). Kutunun üstü/altı satırınki.
template <typename F>
void parcaKutulari(const QTextBlock& blok, int bas, int son, F&& f)
{
    const QTextLayout* d = blok.layout();
    if (!d)
        return;
    const QPointF kok = d->position();
    for (int i = 0; i < d->lineCount(); ++i) {
        const QTextLine s = d->lineAt(i);
        const int a = std::max(bas, s.textStart()), z = std::min(son, s.textStart() + s.textLength());
        if (a >= z)
            continue;
        const qreal x1 = s.cursorToX(a), x2 = s.cursorToX(z);
        f(s, QRectF(kok.x() + std::min(x1, x2), kok.y() + s.y(), std::abs(x2 - x1), s.height()), kok, a, z);
    }
}

} // namespace

MetinSusleri::MetinSusleri(QQuickItem* ebeveyn) : QQuickItem(ebeveyn)
{
    setFlag(ItemHasContents);
    connect(this, &MetinSusleri::renkDegisti, this, &QQuickItem::update);
}

void MetinSusleri::belgeAyarla(QQuickTextDocument* b)
{
    if (b == belge_)
        return;
    for (const auto& c : std::as_const(baglar_))
        disconnect(c);
    baglar_.clear();
    belge_ = b;
    if (b && b->textDocument()) {
        QTextDocument* d = b->textDocument();
        baglar_ << connect(d, &QTextDocument::contentsChanged, this, &MetinSusleri::tazele)
                << connect(d->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, &MetinSusleri::tazele)
                << connect(d->documentLayout(), &QAbstractTextDocumentLayout::update, this, &MetinSusleri::tazele);
    }
    tazele();
    emit belgeDegisti();
}

void MetinSusleri::tazele() { polish(); }

int MetinSusleri::harfSayisi(int konum) const
{
    if (!belge_)
        return 0;
    const QString t = belge_->textDocument()->toRawText().left(std::max(0, konum));
    return int(std::count_if(t.cbegin(), t.cend(), [](QChar c) { return !c.isSpace(); }));
}

int MetinSusleri::baglantiHarfi(int konum, const QString& adres) const
{
    if (!belge_)
        return 0;
    const QTextBlock b = belge_->textDocument()->findBlock(konum);
    for (auto i = b.begin(); !i.atEnd(); ++i)
        if (const QTextFragment f = i.fragment();
            f.charFormat().anchorHref() == adres && konum >= f.position() && konum <= f.position() + f.length())
            return harfSayisi(f.position());
    return harfSayisi(konum);
}

QRectF MetinSusleri::baglantiKutusu(int konum, const QString& adres) const
{
    if (!belge_)
        return {};
    const QTextBlock b = belge_->textDocument()->findBlock(konum);
    QRectF r;
    for (auto i = b.begin(); !i.atEnd(); ++i) {
        const QTextFragment f = i.fragment();
        if (f.charFormat().anchorHref() != adres || konum < f.position() || konum > f.position() + f.length())
            continue;
        const int yer = konum - b.position();
        parcaKutulari(b, f.position() - b.position(), f.position() + f.length() - b.position(),
                      [&](const QTextLine&, const QRectF& k, const QPointF&, int a, int z) {
                          if (yer >= a && yer <= z)
                              r = r.united(k);
                      });
    }
    return r;
}

void MetinSusleri::updatePolish()
{
    haplar_.clear();
    cizgiler_.clear();
    if (belge_) {
        QTextDocument* d = belge_->textDocument();
        d->documentLayout()->documentSize();   // bekleyen düzen kurulsun
        for (QTextBlock b = d->begin(); b.isValid(); b = b.next()) {
            QString hapAdresi;   // hap parçaları (ayraç, rakam) tek kutu
            int hapBas = 0, hapSon = 0;
            const auto hapKapat = [&] {
                if (hapAdresi.isEmpty())
                    return;
                parcaKutulari(b, hapBas, hapSon, [&](const QTextLine& s, const QRectF& k, const QPointF& kok, int a, int z) {
                    // Üst simge satırın tabanından kendi yüksekliğinin yarısı kadar yukarıda çizilir (QTextLine::draw).
                    qreal taban = kok.y() + s.y() + s.ascent(), boy = s.ascent();
                    for (const QGlyphRun& g : s.glyphRuns(a, z - a))
                        if (!g.positions().isEmpty()) {
                            const QRawFont f = g.rawFont();
                            taban = kok.y() + s.y() + s.ascent() - (f.ascent() + f.descent()) / 2;
                            boy = f.capHeight();
                        }
                    const qreal yuk = std::round(boy + 7);
                    const qreal gen = std::max(k.width(), yuk);
                    haplar_ << QRectF(k.center().x() - gen / 2, std::round(taban - boy / 2 - yuk / 2), gen, yuk);
                });
                hapAdresi.clear();
            };
            for (auto i = b.begin(); !i.atEnd(); ++i) {
                const QTextFragment f = i.fragment();
                const QString adres = f.charFormat().isAnchor() ? f.charFormat().anchorHref() : QString();
                const int a = f.position() - b.position(), z = a + f.length();
                if (adres.startsWith("dipnot:"_L1)) {
                    if (adres != hapAdresi) {
                        hapKapat();
                        hapAdresi = adres;
                        hapBas = a;
                    }
                    hapSon = z;
                    continue;
                }
                hapKapat();
                if (adres.startsWith("kelime:"_L1))
                    parcaKutulari(b, a, z, [&](const QTextLine& s, const QRectF& k, const QPointF& kok, int, int) {
                        const qreal y = std::round(kok.y() + s.y() + s.ascent() + 3);
                        if (k.width() > 1)
                            cizgiler_ << QLineF(k.left(), y, k.right(), y);
                    });
            }
            hapKapat();
        }
    }
    update();
}

QSGNode* MetinSusleri::updatePaintNode(QSGNode* eski, UpdatePaintNodeData*)
{
    delete eski;
    if (haplar_.isEmpty() && cizgiler_.isEmpty())
        return nullptr;
    auto* kok = new QSGNode;
    if (!cizgiler_.isEmpty())
        kok->appendChildNode(cizim::dikdortgenler(cizim::kesikler(cizgiler_), cizgiRengi_));
    if (!haplar_.isEmpty())
        kok->appendChildNode(
            cizim::hapKutulari(haplar_, hapRengi_, cizim::HAP_KOSESI, window() ? window()->effectiveDevicePixelRatio() : 1));
    return kok;
}

} // namespace kelam
