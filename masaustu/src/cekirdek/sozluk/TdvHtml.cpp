#include "cekirdek/sozluk/TdvHtml.h"

#include "cekirdek/kulliyat/MetinKurucu.h"   // ic::kotlinKirp, ic::kotlinBos

#include <QRegularExpression>
#include <QTextDocumentFragment>

namespace kelam {
namespace {

const QRegularExpression& blokEtiketi()
{
    static const QRegularExpression d(
        QStringLiteral(R"(<\s*/?\s*(?:p|h[1-6]|li|blockquote|div|ul|ol|table|tr|td|th|section|article)\b[^>]*>)"),
        QRegularExpression::CaseInsensitiveOption);
    return d;
}

const QRegularExpression& etiket()
{
    static const QRegularExpression d(QStringLiteral("<[^>]*>"));
    return d;
}

const QRegularExpression& boslukVarligi()
{
    static const QRegularExpression d(QStringLiteral("&(?:nbsp|#160|#xa0);"), QRegularExpression::CaseInsensitiveOption);
    return d;
}

// İçeriğiyle atılan öğeler; kapanışı yoksa belgenin sonuna dek.
const QRegularExpression& tehlikeliOge()
{
    static const QRegularExpression d(
        QStringLiteral(R"(<\s*(script|style|iframe|object|noscript|template|svg|math|title|head|textarea|select|)"
                       R"(audio|video|canvas|applet|frameset)\b[^>]*>.*?(?:<\s*/\s*\1\s*>|$))"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    return d;
}

const QRegularExpression& yorum()
{
    static const QRegularExpression d(QStringLiteral("<!--.*?(?:-->|$)"), QRegularExpression::DotMatchesEverythingOption);
    return d;
}

const QRegularExpression& etiketParcalari()
{
    static const QRegularExpression d(QStringLiteral(R"(^<\s*(/?)\s*([A-Za-z][A-Za-z0-9]*)(.*)>$)"),
                                      QRegularExpression::DotMatchesEverythingOption);
    return d;
}

const QRegularExpression& hrefOzniteligi()
{
    static const QRegularExpression d(QStringLiteral(R"h((?:^|\s)href\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+)))h"),
                                      QRegularExpression::CaseInsensitiveOption);
    return d;
}

bool izinliEtiket(const QString& ad)
{
    static const QStringList izinli{
        // satır içi
        QStringLiteral("b"), QStringLiteral("i"), QStringLiteral("em"), QStringLiteral("strong"), QStringLiteral("sup"),
        QStringLiteral("sub"), QStringLiteral("a"), QStringLiteral("br"), QStringLiteral("p"),
        // tdvParagraflari'nın böldüğü blok etiketleri (paragraf içinde kalmazlar)
        QStringLiteral("h1"), QStringLiteral("h2"), QStringLiteral("h3"), QStringLiteral("h4"), QStringLiteral("h5"),
        QStringLiteral("h6"), QStringLiteral("li"), QStringLiteral("blockquote"), QStringLiteral("div"),
        QStringLiteral("ul"), QStringLiteral("ol"), QStringLiteral("table"), QStringLiteral("tr"), QStringLiteral("td"),
        QStringLiteral("th"), QStringLiteral("section"), QStringLiteral("article")};
    return izinli.contains(ad);
}

QString metniKacir(QStringView metin)
{
    QString s = metin.toString();
    s.replace(u'<', QStringLiteral("&lt;"));
    return s;
}

QString guvenliHref(const QRegularExpressionMatch& m)
{
    QString deger = !m.captured(1).isNull() ? m.captured(1) : !m.captured(2).isNull() ? m.captured(2) : m.captured(3);
    deger = deger.trimmed();
    for (const QLatin1StringView yasak : {QLatin1StringView("javascript:"), QLatin1StringView("data:"),
                                          QLatin1StringView("vbscript:")})
        if (deger.startsWith(yasak, Qt::CaseInsensitive))
            return {};
    return deger.replace(u'"', QStringLiteral("&quot;")).replace(u'<', QStringLiteral("&lt;")).replace(u'>', QStringLiteral("&gt;"));
}

QString duzMetin(const QString& html)
{
    return QTextDocumentFragment::fromHtml(html).toPlainText();
}

bool dolu(const std::optional<QString>& s)
{
    return s && !ic::kotlinBos(*s);
}

// Sunucunun kisalt()'ı (aday.py).
QString kisalt(const QString& metin)
{
    constexpr qsizetype SINIR = 240;
    const QString m = metin.simplified();
    if (m.size() <= SINIR)
        return m;
    QString kesik = m.left(SINIR);
    if (const qsizetype b = kesik.lastIndexOf(u' '); b >= 0)
        kesik.truncate(b);
    while (kesik.endsWith(u',') || kesik.endsWith(u';') || kesik.endsWith(u':'))
        kesik.chop(1);
    return kesik + u'…';
}

} // namespace

QStringList tdvParagraflari(const QString& html)
{
    QStringList sonuc;
    for (const QString& parca : html.split(blokEtiketi())) {
        QString kirpik = ic::kotlinKirp(parca);
        if (kirpik.isEmpty())
            continue;
        QString gorunen = kirpik;
        gorunen.remove(etiket()).replace(boslukVarligi(), QStringLiteral(" "));
        if (!ic::kotlinBos(gorunen))
            sonuc << std::move(kirpik);
    }
    return sonuc;
}

QString tdvGuvenliHtml(const QString& html)
{
    QString temiz = html;
    temiz.remove(yorum()).remove(tehlikeliOge());
    QString sonuc;
    sonuc.reserve(temiz.size());
    qsizetype son = 0;
    QRegularExpressionMatchIterator it = etiket().globalMatch(temiz);
    while (it.hasNext()) {
        const QRegularExpressionMatch e = it.next();
        sonuc += metniKacir(QStringView(temiz).sliced(son, e.capturedStart() - son));
        son = e.capturedEnd();
        const QRegularExpressionMatch p = etiketParcalari().matchView(e.capturedView());
        if (!p.hasMatch())
            continue;
        const QString ad = p.captured(2).toLower();
        if (!izinliEtiket(ad))
            continue;
        const bool kapanis = !p.capturedView(1).isEmpty();
        if (ad == u"br") {
            sonuc += QStringLiteral("<br>");
        } else if (kapanis) {
            sonuc += QStringLiteral("</") + ad + u'>';
        } else if (ad == u"a") {
            const QRegularExpressionMatch h = hrefOzniteligi().matchView(p.capturedView(3));
            const QString href = h.hasMatch() ? guvenliHref(h) : QString();
            sonuc += href.isEmpty() ? QStringLiteral("<a>") : QStringLiteral("<a href=\"%1\">").arg(href);
        } else {
            sonuc += u'<' + ad + u'>';
        }
    }
    sonuc += metniKacir(QStringView(temiz).sliced(son));
    return sonuc;
}

TdvGorunumu tdvGorunumu(const TdvMadde& m)
{
    using Tur = TdvOgesi::Tur;
    QList<TdvOgesi> ogeler;
    const auto duz = [&](Tur tur, const QString& metin) { ogeler << TdvOgesi{tur, metin, metin}; };
    const auto html = [&](Tur tur, const QString& metin) { ogeler << TdvOgesi{tur, metin, duzMetin(metin)}; };

    if (!ic::kotlinBos(m.tanim))
        duz(Tur::Tanim, ic::kotlinKirp(m.tanim));
    QString kisa = ic::kotlinKirp(m.tanim);
    for (const TdvBolum& b : m.bolumler) {
        if (dolu(b.baslik))
            duz(Tur::BolumBasligi, ic::kotlinKirp(*b.baslik));
        if (!b.muellifler.isEmpty())
            duz(Tur::Muellif, b.muellifler.join(QStringLiteral(", ")));
        const qsizetype govdeBasi = ogeler.size();
        for (const QString& p : tdvParagraflari(tdvGuvenliHtml(b.govdeHtml))) {
            const int no = int(ogeler.size() - govdeBasi);
            html(Tur::Paragraf, p);
            ogeler.last().bolumSira = b.sira;
            ogeler.last().paragraf = no;
        }
        if (kisa.isEmpty()) {
            QStringList govde;
            for (const TdvOgesi& o : std::as_const(ogeler).sliced(govdeBasi))
                govde << o.duz;
            kisa = kisalt(govde.join(u' '));
        }
        const QStringList bibliyografya =
            b.bibliyografyaHtml ? tdvParagraflari(tdvGuvenliHtml(*b.bibliyografyaHtml)) : QStringList();
        if (!bibliyografya.isEmpty()) {
            duz(Tur::BibliyografyaBasligi, QStringLiteral("Bibliyografya"));
            for (const QString& p : bibliyografya)
                html(Tur::Bibliyografya, p);
        }
        if (dolu(b.kunye))
            duz(Tur::Kunye, ic::kotlinKirp(*b.kunye));
    }
    TdvGorunumu g;
    g.baslik = m.baslik;
    if (dolu(m.arapca))
        g.arapca = m.arapca;
    g.url = m.url;
    g.kisa = std::move(kisa);
    g.ogeler = std::move(ogeler);
    return g;
}

} // namespace kelam
