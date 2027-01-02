#include "cekirdek/dizgi/NotMetni.h"

#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/MetinKurucu.h"

#include <QRegularExpression>

#include <algorithm>

namespace kelam {

namespace {

enum Bicim_ : quint8 { Kalin = 1, Egik = 2, Arapca = 4 };

struct Paragraf {
    QString metin;           // boşlukları daraltılmış; satır sonu \n
    QList<quint8> bicimler;  // karakter başına
};

// Dizgici'nin gorunenMetin'iyle aynı boşluk ve biçim kuralı; numara parçaları atlanır, içteki işaret düz yazıdır.
Paragraf paragraf(const Blok& blok)
{
    Paragraf s;
    const auto ekle = [&s](QChar c, quint8 b) {
        s.metin += c;
        s.bicimler << b;
    };
    bool bosluk = false;   // bekleyen boşluk: satırın başında ve sonunda yazılmaz
    quint8 boslukBicimi = 0;
    for (const Parca& p : blok.parcalar) {
        if (p.numara)
            continue;
        if (p.tur == ParcaTuru::SatirSonu) {
            if (!s.metin.isEmpty())
                ekle(u'\n', 0);
            bosluk = false;
            continue;
        }
        const quint8 bicim = (p.kalin ? Kalin : 0) | (p.egik ? Egik : 0) | (p.tur == ParcaTuru::Arapca ? Arapca : 0);
        for (const QChar c : p.metin) {
            if (ic::kotlinBosluk(c)) {
                boslukBicimi = bosluk ? boslukBicimi : bicim;
                bosluk = !s.metin.isEmpty() && !s.metin.endsWith(u'\n');
                continue;
            }
            if (bosluk)
                ekle(u' ', boslukBicimi);
            bosluk = false;
            ekle(c, bicim | (arapcaKarakteri(c) ? Arapca : 0));
        }
    }
    while (s.metin.endsWith(u'\n')) {
        s.metin.chop(1);
        s.bicimler.removeLast();
    }
    // Arapça koşu: aradaki boşluk ve harekeler de Arapçadır.
    for (qsizetype i = 1, son = -1; i < s.metin.size(); ++i) {
        if (s.bicimler[i - 1] & Arapca)
            son = i - 1;
        if (son < 0 || !(s.bicimler[i] & Arapca))
            continue;
        const bool arasi = std::all_of(s.metin.cbegin() + son + 1, s.metin.cbegin() + i, [](QChar c) {
            return c == u' ' || c.isMark() || c.unicode() == 0x200C || c.unicode() == 0x200D;
        });
        for (qsizetype j = son + 1; arasi && j < i; ++j)
            s.bicimler[j] |= Arapca;
    }
    return s;
}

// Notun metni numarasıyla başlıyorsa ("1 Bkz.", "1İçtihadî"; Word ve Calibre'de ayraçlı: "[5] Buhârî", "[1.] Bakara")
// numara atılır; daha uzun bir sayının başı değilse.
void numarayiAt(Paragraf& p, const QString& numara)
{
    if (numara.isEmpty())
        return;
    qsizetype n = numara.size();
    static const QRegularExpression ayracli(QStringLiteral("^\\[\\s*(\\d+)\\.?\\s*\\]"));
    if (const QRegularExpressionMatch m = ayracli.match(p.metin); m.hasMatch() && m.captured(1) == numara)
        n = m.capturedLength();
    else if (!p.metin.startsWith(numara) || (n < p.metin.size() && p.metin[n].isDigit()))
        return;
    while (n < p.metin.size() && p.metin[n] == u' ')
        ++n;
    p.metin.remove(0, n);
    p.bicimler.remove(0, n);
}

QString sinif(quint8 b)
{
    if (b & Arapca)
        return QStringLiteral("a");
    QString s;
    if (b & Kalin)
        s += u'k';
    if (b & Egik)
        s += u'e';
    return s;
}

QString html(const Paragraf& p, bool devam)
{
    const bool sagdan = std::none_of(p.metin.cbegin(), p.metin.cend(), [](QChar c) { return c.isLetter() && !arapcaKarakteri(c); })
                        && std::any_of(p.metin.cbegin(), p.metin.cend(), arapcaKarakteri);
    QString s = QStringLiteral("<p");
    if (devam)
        s += QStringLiteral(" class=\"d\"");
    if (sagdan)
        s += QStringLiteral(" dir=\"rtl\" align=\"right\"");
    s += u'>';
    for (qsizetype i = 0; i < p.metin.size();) {
        const QString ad = sinif(p.bicimler[i]);
        qsizetype j = i + 1;
        while (j < p.metin.size() && sinif(p.bicimler[j]) == ad)
            ++j;
        const QString yazi = p.metin.mid(i, j - i).toHtmlEscaped().replace(u'\n', QStringLiteral("<br/>"));
        s += ad.isEmpty() ? yazi : QStringLiteral("<span class=\"%1\">").arg(ad) + yazi + QStringLiteral("</span>");
        i = j;
    }
    return s + QStringLiteral("</p>");
}

} // namespace

std::optional<NotMetni> notMetni(const Bolum& bolum, int sayfaSirasi, const QString& hedef, const QString& isaret)
{
    const QList<NotDilimi> dilimler = notBul(bolum, sayfaSirasi, hedef);
    NotMetni n;
    n.numara = hapMetni(isaret);
    // Risale'nin notu numarasızdır; metnin başındaki sayı kendisinindir ("1- Kimim ben?").
    const bool sayfaNotu = !dilimler.isEmpty() && dilimler.first().blok->kimlik == hedef;
    const QList<Blok> bloklar = notBloklari(dilimler);
    for (qsizetype i = 0; i < bloklar.size(); ++i) {
        Paragraf p = paragraf(bloklar[i]);
        if (i == 0 && !sayfaNotu)
            numarayiAt(p, n.numara);
        if (p.metin.isEmpty())
            continue;
        const bool devam = !n.html.isEmpty();
        n.html += html(p, devam);
        n.duz += (devam ? QStringLiteral("\n") : QString()) + p.metin;
    }
    if (n.html.isEmpty())
        return std::nullopt;
    return n;
}

QString notStili(GovdeYazisi yazi, int punto, const QColor& kirmizi)
{
    // Ağırlık ve eğiklik yazı ailesine göre (Herkul Souven'de ayrı aileler).
    const auto bicim = [&](int agirlik, bool egik) {
        const QFont f = YaziTipleri::govde(yazi, punto, agirlik, egik);
        return QStringLiteral("font-family:'%1';font-weight:%2;font-style:%3;")
            .arg(f.family()).arg(int(f.weight())).arg(egik ? QStringLiteral("italic") : QStringLiteral("normal"));
    };
    const QString renk = QStringLiteral("color:%1;").arg(kirmizi.name());
    return QStringLiteral("p{margin:0;} .d{margin-top:%1px;}").arg(qRound(punto * 0.5))
           + QStringLiteral(" .k{%1} .e{%2%3} .ke{%4%3}").arg(bicim(700, false), bicim(400, true), renk, bicim(700, true))
           + QStringLiteral(" .a{font-family:'%1';font-size:%2px;%3}")
                 .arg(YaziTipleri::arapcaAilesi()).arg(qRound(punto * 1.3)).arg(renk);
}

} // namespace kelam
