#include "arayuz/NotBicimleyici.h"

#include <QList>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

// `\` ve ardından ASCII noktalama: düzenleme metninin kaçışı (NotBloklari; NotAlani.qml'deki kaçış kalıbıyla aynı).
bool kacisMi(const QString& t, qsizetype i)
{
    if (i + 1 >= t.size() || t[i] != u'\\')
        return false;
    const char16_t c = t[i + 1].unicode();
    return c < 128 && (t[i + 1].isPunct() || t[i + 1].isSymbol());
}

class Boyaci : public QSyntaxHighlighter {
public:
    Boyaci(QTextDocument* d, const NotBicimleyici* b) : QSyntaxHighlighter(d), b_(b) {}

protected:
    void highlightBlock(const QString& t) override
    {
        if (!b_)
            return;
        QTextCharFormat satir;
        int bas = 0;
        struct Onek { QLatin1StringView ad; bool baslik, alinti, bitti; };
        for (const Onek& o : {Onek{"### "_L1, true, false, false}, Onek{"## "_L1, true, false, false}, Onek{"# "_L1, true, false, false},
                              Onek{"- "_L1, false, false, false}, Onek{"1. "_L1, false, false, false}, Onek{"> "_L1, false, true, false},
                              Onek{"[ ] "_L1, false, false, false}, Onek{"[x] "_L1, false, false, true}}) {
            if (!t.startsWith(o.ad))
                continue;
            bas = int(o.ad.size());
            if (o.baslik)
                satir.setFontWeight(QFont::Bold);
            if (o.alinti || o.bitti)
                satir.setForeground(b_->solukRenk());
            satir.setFontStrikeOut(o.bitti);
            QTextCharFormat im = satir;
            im.setFontStrikeOut(false);
            im.setForeground(b_->isaretRengi());
            setFormat(0, bas, im);
            break;
        }
        if (satir.propertyCount() > 0)
            setFormat(bas, int(t.size()) - bas, satir);
        // Satır içi: kapanan `**` / `*` (NotBloklari'nin sınırlayıcı kuralının görünüşe yeten hâli).
        struct Acik { int yer, boy; };
        QList<Acik> yigin;
        struct Aralik { int bas, son, boy; };
        QList<Aralik> vurgular;
        for (int i = bas; i < t.size();) {
            if (t[i] == u'\\') {
                if (kacisMi(t, i)) {
                    // Kaçış (telefonun "- süt"ü "\- süt" olur, 8c düzeltme turu 1): yazı değiştirilmez, ters bölü görünmez.
                    QTextCharFormat f = format(i);
                    f.setForeground(Qt::transparent);
                    f.setFontPointSize(0.01);
                    f.setFontLetterSpacingType(QFont::AbsoluteSpacing);
                    f.setFontLetterSpacing(0);
                    setFormat(i, 1, f);
                }
                i += 2;
                continue;
            }
            if (t[i] != u'*') {
                ++i;
                continue;
            }
            int n = 0;
            while (i + n < t.size() && t[i + n] == u'*')
                ++n;
            const bool acar = i + n < t.size() && !t[i + n].isSpace();
            const bool kapar = i > bas && !t[i - 1].isSpace();
            int yer = i;
            i += n;
            while (n > 0) {
                if (kapar && !yigin.isEmpty() && yigin.last().boy <= n && yigin.last().yer + yigin.last().boy < yer) {
                    const Acik a = yigin.takeLast();
                    vurgular << Aralik{a.yer, yer + a.boy, a.boy};
                    yer += a.boy;
                    n -= a.boy;
                } else if (acar) {
                    const int boy = n >= 2 ? 2 : 1;
                    yigin << Acik{yer, boy};
                    yer += boy;
                    n -= boy;
                } else {
                    break;
                }
            }
        }
        for (const Aralik& v : std::as_const(vurgular))
            for (int i = v.bas; i < v.son; ++i) {
                QTextCharFormat f = format(i);
                if (i < v.bas + v.boy || i >= v.son - v.boy)
                    f.setForeground(b_->isaretRengi());
                else if (v.boy == 2)
                    f.setFontWeight(QFont::Bold);
                else
                    f.setFontItalic(true);
                setFormat(i, 1, f);
            }
    }

private:
    QPointer<const NotBicimleyici> b_;
};

} // namespace

void NotBicimleyici::belgeAyarla(QQuickTextDocument* b)
{
    if (b == belge_)
        return;
    delete boyaci_;
    if (belge_ && belge_->textDocument())
        disconnect(belge_->textDocument(), nullptr, this, nullptr);
    belge_ = b;
    if (b && b->textDocument()) {
        boyaci_ = new Boyaci(b->textDocument(), this);
        connect(b->textDocument(), &QTextDocument::contentsChanged, this, &NotBicimleyici::satirAraligiVer);
        satirAraligiVer();
    }
    emit belgeDegisti();
}

void NotBicimleyici::isaretRengiAyarla(const QColor& r)
{
    if (r == isaretRengi_)
        return;
    isaretRengi_ = r;
    yenile();
}

void NotBicimleyici::solukRenkAyarla(const QColor& r)
{
    if (r == solukRenk_)
        return;
    solukRenk_ = r;
    yenile();
}

// Bütün metin değişince (alana yeni metin konunca) paragraf biçimi sıfırlanır, yazarken açılan satır öncekinden alır: bu yüzden
// yalnız ilk satıra bakılır. Metin baştan konduğunda geri alma geçmişi zaten boştur; biçim o geçmişe girmez.
void NotBicimleyici::satirAraligiVer()
{
    QTextDocument* d = belge_ ? belge_->textDocument() : nullptr;
    if (!d || d->firstBlock().blockFormat().lineHeight() == SATIR_YUZDESI)
        return;
    const bool geriAlma = d->isUndoRedoEnabled();
    d->setUndoRedoEnabled(false);
    QTextCursor i(d);
    i.select(QTextCursor::Document);
    QTextBlockFormat f;
    f.setLineHeight(SATIR_YUZDESI, QTextBlockFormat::ProportionalHeight);
    i.mergeBlockFormat(f);
    d->setUndoRedoEnabled(geriAlma);
}

void NotBicimleyici::yenile()
{
    if (boyaci_)
        boyaci_->rehighlight();
    emit renkDegisti();
}

} // namespace kelam
