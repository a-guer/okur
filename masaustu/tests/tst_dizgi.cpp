#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QtEndian>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRawFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QMap>
#include <QPainterPath>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QThread>
#include <QTextLayout>
#include <QtConcurrent>
#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/NotMetni.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/kulliyat/HtmlBloklari.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/MetinKurucu.h"
#include "yardimci/SureOlcer.h"
#include "yardimci/Varlik.h"
#include "yardimci/Yavas.h"

using namespace kelam;

namespace {

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

KitapBilgisi kitap(const QString& kimlik)
{
    const auto k = kulliyat().kitap(kimlik);
    if (!k)
        qFatal("Kitap yok: %s", qPrintable(kimlik));
    return *k;
}

DizgiAyarlari ayarlar(QSizeF kutu = {632, 560})
{
    DizgiAyarlari a;
    a.kutu = kutu;
    a.renk = {.yazi = QColor(0x2A3450), .murekkep = QColor(0x121C3A), .soluk = QColor(0x7A85A3), .vurgu = QColor(0x2D458E),
              .yumusakVurgu = QColor(0xE8ECF8), .vurguCizgisi = QColor(0xCDD5EF), .cizgi = QColor(0xDFE4F2),
              .vurgulu = QColor(0xB91C1C), .anlamCizgisi = QColor(0xFBBF24), .ikincil = QColor(0x4A5470),
              .altyazi = QColor(0x4A5470)};
    return a;
}

// Uygulamanın varsayılan görünümü (Lora 19 / 1.85, tek sayfa).
DizgiAyarlari loraAyarlari(qreal genislik = 660)
{
    DizgiAyarlari a = ayarlar({genislik, 0});
    a.yazi = GovdeYazisi::Lora;
    a.punto = 19;
    a.satir = 1.85;
    a.kaydirmali = true;
    return a;
}

QColor saydam(QColor c, qreal alfa)
{
    c.setAlphaF(float(alfa));
    return c;
}

// Yapay bölüm: her blok parça listesinden; hepsi tek basılı sayfada.
struct YapayBolum {
    MetinKurucu m;
    QList<Blok> bloklar;

    Blok& ekle(BlokTuru tur, const QList<Parca>& parcalar, Hiza hiza = Hiza::IkiYana, int derinlik = 1)
    {
        Blok b;
        b.tur = tur;
        b.derinlik = derinlik;
        b.hiza = hiza;
        b.parcalar = parcalar;
        bloklar << b;
        return bloklar.last();
    }
    Blok& ekle(BlokTuru tur, const QString& metin, Hiza hiza = Hiza::IkiYana, int derinlik = 1)
    {
        return ekle(tur, {m.parca(metin)}, hiza, derinlik);
    }
    // Dizeleri SatirSonu ile ayrılmış blok (kıta).
    Blok& kita(BlokTuru tur, const QStringList& dizeler)
    {
        QList<Parca> l;
        for (const QString& z : dizeler) {
            if (!l.isEmpty())
                l << m.satirSonu();
            l << m.parca(z);
        }
        return ekle(tur, l);
    }
    Bolum bolum(const QString& baslik = QStringLiteral("Deneme"), int sira = 0) const
    {
        return Bolum{sira, baslik, {Sayfa{1, bloklar, {}}}, m.metin()};
    }
};

const QRegularExpression& arapcaDeseni()
{
    static const QRegularExpression d(QStringLiteral(
        "[\\x{0600}-\\x{06FF}\\x{0750}-\\x{077F}\\x{08A0}-\\x{08FF}\\x{FB50}-\\x{FDFF}\\x{FE70}-\\x{FEFF}]+"));
    return d;
}

bool yalnizBosluk(QStringView s)
{
    for (QChar c : s)
        if (!c.isSpace())
            return false;
    return true;
}

// Sayfadaki, verilen bölüm ofsetini taşıyan parça (yoksa null).
const SatirParcasi* parcaBul(const EkranSayfasi& s, int ham)
{
    for (const SatirParcasi& p : s.parcalar)
        if (p.hamBas() <= ham && ham < p.hamSon())
            return &p;
    return nullptr;
}

// Düzende `gorunen` konumu kapsayan biçim aralığının yazı ailesi.
QString bicimAilesi(const QTextLayout& d, int gorunen)
{
    QString aile;
    for (const QTextLayout::FormatRange& f : d.formats())
        if (f.start <= gorunen && gorunen < f.start + f.length && f.format.hasProperty(QTextFormat::FontFamilies))
            aile = f.format.font().families().value(0);
    return aile;
}

constexpr char16_t lrm = 0x200E;
constexpr char16_t yumusakTire = 0x00AD;
constexpr char16_t sozcukBaglayici = 0x2060;

QFont konumdakiYazi(const QTextLayout& d, int gorunen)
{
    QFont f = d.font();
    for (const QTextLayout::FormatRange& r : d.formats())
        if (r.start <= gorunen && gorunen < r.start + r.length && r.format.hasProperty(QTextFormat::FontFamilies))
            f = r.format.font();
    return f;
}

// Görünen karakterin rengi: kendi biçimi yoksa sayfanın gövde rengi (SayfaOgesi düğümün rengini öyle verir).
QColor konumdakiRenk(const QTextLayout& d, int gorunen, const QColor& govde)
{
    QColor c = govde;
    for (const QTextLayout::FormatRange& r : d.formats())
        if (r.start <= gorunen && gorunen < r.start + r.length && r.format.hasProperty(QTextFormat::ForegroundBrush))
            c = r.format.foreground().color();
    return c;
}

int yatayHiza(const QTextLayout& d)
{
    return int(d.textOption().alignment() & Qt::AlignHorizontal_Mask & ~int(Qt::AlignAbsolute));
}

// Satırın mürekkep kutusu (düzen koordinatı): gliflerin gerçek sınırları.
QRectF murekkepKutusu(const QTextLine& satir)
{
    QRectF kutu;
    for (const QGlyphRun& g : satir.glyphRuns()) {
        const QList<quint32> gl = g.glyphIndexes();
        const QList<QPointF> konum = g.positions();
        for (qsizetype i = 0; i < gl.size(); ++i) {
            const QRectF r = g.rawFont().boundingRect(gl[i]);
            if (!r.isEmpty())
                kutu = kutu.isNull() ? r.translated(konum[i]) : kutu.united(r.translated(konum[i]));
        }
    }
    return kutu;
}

// Üst satırın bir glifi alt satırınkine değiyor mu: kutuları kesişen gliflerin çizgileri (QRawFont::pathForGlyph) kesişir.
// kutuDegen: yalnız kutuları kesişse de true olur (hareke kutularının köşeleri boştur).
bool glifleriDegiyor(const QTextLine& ust, const QTextLine& alt, bool* kutuDegen = nullptr)
{
    struct Glif { QRectF kutu; QRawFont yazi; quint32 no; QPointF konum; };
    const auto glifler = [](const QTextLine& satir) {
        QList<Glif> l;
        for (const QGlyphRun& g : satir.glyphRuns()) {
            const QList<quint32> gl = g.glyphIndexes();
            const QList<QPointF> konum = g.positions();
            for (qsizetype i = 0; i < gl.size(); ++i)
                if (const QRectF r = g.rawFont().boundingRect(gl[i]); !r.isEmpty())
                    l << Glif{r.translated(konum[i]), g.rawFont(), gl[i], konum[i]};
        }
        return l;
    };
    const QList<Glif> altGlifler = glifler(alt);
    for (const Glif& a : glifler(ust))
        for (const Glif& b : altGlifler) {
            if (!a.kutu.intersects(b.kutu))
                continue;
            if (kutuDegen)
                *kutuDegen = true;
            if (a.yazi.pathForGlyph(a.no).translated(a.konum).intersects(b.yazi.pathForGlyph(b.no).translated(b.konum)))
                return true;
        }
    return false;
}

// Sayfadaki dipnot işaretlerinin hapları: her işarete bir hap, yazısı ayraçsız işaret, arayüz yazısı 700 (yedeğe
// düşmez), kutusu en az 20×20 ve satırlarının içinde. Uymayanların iletileri.
QStringList isaretHatalari(const EkranSayfasi& e, const QString& bolumMetni)
{
    QStringList hatalar;
    qsizetype isaret = 0;
    for (const EtkinAralik& r : e.etkinler) {
        if (r.tur != EtkinAralik::Dipnot)
            continue;
        ++isaret;
        QString beklenen = bolumMetni.mid(r.bas, r.son - r.bas);
        beklenen.remove(QRegularExpression(QStringLiteral("[\\[\\]().\\s]")));
        int sayi = 0;
        for (const Hap& h : e.haplar) {
            if (h.bas != r.bas || h.son != r.son)
                continue;
            ++sayi;
            const QFont f = h.yazi->font();
            const qreal sagBosluk = h.kutu.right() - h.konum.x() - h.yazi->lineAt(0).naturalTextWidth();
            const SatirParcasi* p = nullptr;
            for (const SatirParcasi& x : e.parcalar)
                if (x.hamBas() <= h.bas && h.bas < x.hamSon() && x.sinir().adjusted(-0.01, -0.01, 0.01, 0.01).contains(h.kutu))
                    p = &x;
            if (h.yazi->text() != beklenen || f.family() != QStringLiteral("Plus Jakarta Sans") || f.weight() != 700 || !p
                || h.kutu.width() < 20 || h.kutu.height() < 20 || qAbs(h.konum.x() - h.kutu.left() - sagBosluk) > 0.01 || sagBosluk < 3.99)
                hatalar << QStringLiteral("@%1 '%2' %3x%4 %5").arg(r.bas).arg(h.yazi->text()).arg(h.kutu.width()).arg(h.kutu.height()).arg(f.family());
            for (const QChar c : h.yazi->text())
                if (!QFontMetricsF(f).inFontUcs4(c.unicode()))
                    hatalar << QStringLiteral("@%1 U+%2 yazıda yok").arg(r.bas).arg(int(c.unicode()), 4, 16, QChar(u'0'));
        }
        if (sayi != 1)
            hatalar << QStringLiteral("@%1: %2 hap").arg(r.bas).arg(sayi);
    }
    if (e.haplar.size() != isaret)
        hatalar << QStringLiteral("%1 işaret, %2 hap").arg(isaret).arg(e.haplar.size());
    return hatalar;
}

// [bas, son) aralığının sayfalarda dizilen metni (dizgi işaretleri silinmiş, boşluklar daraltılmış); satırların sırasıyla.
QString dizilenMetin(const QList<EkranSayfasi>& sayfalar, int bas, int son)
{
    QString t;
    for (const EkranSayfasi& e : sayfalar)
        for (const SatirParcasi& p : e.parcalar)
            for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
                const QTextLine l = p.duzen->lineAt(k);
                for (int i = l.textStart(); i < l.textStart() + l.textLength(); ++i)
                    if (p.bilgi->ofsetler[i] >= bas && p.bilgi->ofsetler[i] < son)
                        t += p.duzen->text()[i];
            }
    return dizgiIsaretleriSil(t).simplified();
}

QString blokMetni(const Blok& b)
{
    QString t;
    for (const Parca& p : b.parcalar)
        t += p.tur == ParcaTuru::SatirSonu ? QStringLiteral(" ") : p.metin;
    return t.simplified();
}

// Bloğun ilk görünen karakterinin bölüm ofseti.
int ilkGorunen(const Blok& b, const QString& bolumMetni)
{
    int i = b.bas();
    while (i < b.son() && bolumMetni[i].isSpace())
        ++i;
    return i;
}

int baslikSayisi(const EkranSayfasi& e, const QString& baslik)
{
    return int(std::count_if(e.ekMetinler.cbegin(), e.ekMetinler.cend(), [&](const EkMetin& m) { return m.duzen->text() == baslik; }));
}

// Liste başlıkları: "Dipnotlar" ve (Pırlanta'da notu başka sayfada da gösterilen asıl notların) "Bölümün dipnotları".
int dipnotlarBasligi(const EkranSayfasi& e)
{
    return baslikSayisi(e, QStringLiteral("Dipnotlar")) + baslikSayisi(e, QStringLiteral("Bölümün dipnotları"));
}

// Not kopyalarının çizilen başı: kopyanın ilk satırı, önünde ayrı numara (EkMetin) varsa onunla. Sınıfsız <p> notunda
// numara metindeyse ayrıca konmamalı ("1 1 Bkz." olmaz).
QStringList kopyaBaslari(const EkranSayfasi& e)
{
    static const QRegularExpression rakam(QStringLiteral("^\\d+$"));
    QStringList l;
    for (qsizetype x = 0; x < e.ekMetinler.size(); ++x) {
        const EkMetin& m = e.ekMetinler[x];
        if (!m.dipnot || m.ilkSatir != 0)
            continue;
        const QTextLine satir = m.duzen->lineAt(0);
        QString bas = dizgiIsaretleriSil(m.duzen->text().mid(satir.textStart(), satir.textLength())).trimmed();
        if (x > 0 && !e.ekMetinler[x - 1].dipnot && rakam.match(e.ekMetinler[x - 1].duzen->text()).hasMatch())
            bas = e.ekMetinler[x - 1].duzen->text() + u' ' + bas;
        l << bas;
    }
    return l;
}

// Aynı sayı art arda iki kez ("1 1 Bkz.", "1. 1 Bkz.").
bool ciftNumarali(const QString& bas)
{
    static const QRegularExpression d(QStringLiteral("^(\\d+)[\\s.)\\x{00A0}]+\\1(?!\\d)"));
    return d.match(bas).hasMatch();
}

QList<QRectF> dipnotCizgileri(const EkranSayfasi& e);

// Önceki yapraktan taşan listenin başlığı (Karar O13): yaprağın en üstünde, çizginin altında; listenin kendi adıyla.
const QString NOTLAR_SURUYOR = QStringLiteral("Dipnotlar (sürüyor)");
const QString BOLUM_NOTLARI_SURUYOR = QStringLiteral("Bölümün dipnotları (sürüyor)");
int surenBasligi(const EkranSayfasi& e)
{
    return baslikSayisi(e, NOTLAR_SURUYOR) + baslikSayisi(e, BOLUM_NOTLARI_SURUYOR);
}

// Taşan listenin yaprağı: üstte (y 0) tam genişlik çizgi ve `baslik`, ilk not satırı başlığın altında. Boşsa düzgün.
QString surenListeHatasi(const EkranSayfasi& e, qreal genislik, const QString& baslik)
{
    if (baslikSayisi(e, baslik) != 1)
        return QStringLiteral("'%1' yok").arg(baslik);
    if (surenBasligi(e) != 1)
        return QStringLiteral("%1 sürüyor başlığı").arg(surenBasligi(e));
    const QList<QRectF> c = dipnotCizgileri(e);
    if (c.isEmpty() || c.first().top() > 0.01 || std::abs(c.first().width() - genislik) > 0.01)
        return QStringLiteral("üstte çizgi yok");
    const EkMetin* b = nullptr;
    for (const EkMetin& m : e.ekMetinler)
        if (m.duzen->text() == baslik)
            b = &m;
    qreal ilkNot = std::numeric_limits<qreal>::max();
    for (const EkMetin& m : e.ekMetinler)
        if (m.dipnot)
            ilkNot = std::min(ilkNot, m.ust);
    for (const SatirYeri& y : e.satirYerleri)
        ilkNot = std::min(ilkNot, y.ust);
    if (b->ust < c.first().bottom() - 0.01 || b->alt > ilkNot + 0.01)
        return QStringLiteral("başlık %1–%2, çizgi %3, ilk not %4").arg(b->ust).arg(b->alt).arg(c.first().bottom()).arg(ilkNot);
    return {};
}

// Pırlanta'da başka sayfadaki notların işaretin sayfasındaki ofsetsiz kopyaları (Karar O10).
QList<const EkMetin*> notKopyalari(const EkranSayfasi& e)
{
    QList<const EkMetin*> l;
    for (const EkMetin& m : e.ekMetinler)
        if (m.dipnot)
            l << &m;
    return l;
}

int ekSatirSonu(const EkMetin& m)
{
    return m.satirSayisi < 0 ? m.duzen->lineCount() : m.ilkSatir + m.satirSayisi;
}

// EkMetin'in çizilen satırlarının metni (dizgi işaretleri silinmiş).
QString ekMetni(const EkMetin& m)
{
    QString t;
    for (int k = m.ilkSatir; k < ekSatirSonu(m); ++k) {
        const QTextLine l = m.duzen->lineAt(k);
        t += m.duzen->text().mid(l.textStart(), l.textLength());
    }
    return dizgiIsaretleriSil(t);
}

// EkMetin'in çizilen satırlarının sayfadaki kutuları (yazının satırı: üstü ve QTextLine yüksekliği). Dizginin satır
// kutusundan biraz taşabilir (yazının ascent + descent'i kutudan büyükse: 40 px başlıkta 1.1 satırda iki yanda ~4 px);
// sınamalar yüksekliğin altıda biri kadar pay bırakır, bütün bir satırın taşması yine görünür.
QList<QRectF> ekSatirlari(const EkMetin& m)
{
    QList<QRectF> l;
    for (int k = m.ilkSatir; k < ekSatirSonu(m); ++k) {
        const QTextLine s = m.duzen->lineAt(k);
        l << QRectF(m.konum + QPointF(s.x(), s.y()), QSizeF(s.naturalTextWidth(), s.height()));
    }
    return l;
}

// Yaprakların not kopyaları, kopya başına bir metin (yapraklara bölünen kopyanın satırları birleşir); boşluksuz.
QStringList kopyaMetinleri(const QList<EkranSayfasi>& yapraklar)
{
    QStringList l;
    const QTextLayout* onceki = nullptr;
    for (const EkranSayfasi& e : yapraklar) {
        for (const EkMetin* m : notKopyalari(e)) {
            const QString t = ekMetni(*m).remove(u' ');
            if (m->duzen.get() == onceki)
                l.last() += t;
            else
                l << t;
            onceki = m->duzen.get();
        }
    }
    return l;
}

// Yaprakların ofsetleri: metinli yapraklarda hamBas kesin artar, her yaprak öncekinin sonundan başlar. Metni olmayan yaprak
// (taşan ofsetsiz not, bölünen bölüm başlığı) yalnız EkMetin taşır ve ofset almaz: hamBas = hamSon = önceki yaprağın
// hamSon'u, bölüm başındaysa ilk metinli yaprağın hamBas'ı. Uymayanların iletileri.
QStringList ofsetHatalari(const QList<EkranSayfasi>& s)
{
    QStringList hatalar;
    int sonMetinli = -1;
    for (qsizetype n = 0; n < s.size(); ++n) {
        const EkranSayfasi& e = s[n];
        if (n > 0 && s[n - 1].hamSon > e.hamBas)
            hatalar << QStringLiteral("yaprak %1: önceki %2'de bitiyor, bu %3'te başlıyor").arg(n).arg(s[n - 1].hamSon).arg(e.hamBas);
        if (!e.parcalar.isEmpty()) {
            if (sonMetinli >= 0 && s[sonMetinli].hamBas >= e.hamBas)
                hatalar << QStringLiteral("yaprak %1: hamBas %2 artmıyor").arg(n).arg(e.hamBas);
            sonMetinli = int(n);
            continue;
        }
        if (s.size() == 1)
            continue;
        const auto metinli = std::find_if(s.cbegin() + n, s.cend(), [](const EkranSayfasi& x) { return !x.parcalar.isEmpty(); });
        const int beklenen = n > 0 ? s[n - 1].hamSon : metinli == s.cend() ? -1 : metinli->hamBas;
        if (e.ekMetinler.isEmpty() || e.hamBas != beklenen || e.hamSon != e.hamBas || !e.satirYerleri.isEmpty()
            || !e.etkinler.isEmpty() || !e.haplar.isEmpty())
            hatalar << QStringLiteral("metinsiz yaprak %1: [%2, %3), beklenen %4").arg(n).arg(e.hamBas).arg(e.hamSon).arg(beklenen);
    }
    return hatalar;
}

// --- Görev 9'dan bağımsız işaret aralıkları (duzmetin_isaretsiz_degismez) ---

// InDesign, Kırık Testi 19, Word ve Calibre dipnot işareti (Görev 9'un tanıdığı biçimler; geri bağlantı değil). Sınamanın
// kendi kuralıdır: dizgi kodundan bağımsız, Görev 9'dan önceki kodda da aynı aralıkları verir.
bool yeniIsaretOgesi(const html::Dugum& d)
{
    if (d.ad != u"a")
        return false;
    const QString href = d.oznitelik(u"href");
    const qsizetype diyez = href.lastIndexOf(u'#');
    if (diyez < 0)
        return false;
    const QString parca = href.mid(diyez + 1);
    if (parca.endsWith(u"-backlink"))
        return false;
    static const QRegularExpression word(QStringLiteral("^_(ftn|edn)\\d+$")), calibre(QStringLiteral("^(dipnotlar|default)\\d+$"));
    return d.oznitelik(u"class").toLower().contains(u"_idfootnotelink") || word.match(parca).hasMatch()
           || calibre.match(parca).hasMatch() || (diyez == 0 && parca.startsWith(u"footnote-"));
}

// HTML'in metin düğümleri ağaç sırasıyla bölüm metnidir (HtmlBloklari; atlanan öğelerin metni girmez).
void htmlMetni(const html::Agac& a, int i, bool isaret, QString& metin, QList<std::pair<int, int>>& araliklar)
{
    const html::Dugum& d = a.dugum(i);
    if (d.metinMi) {
        QString s = d.metin;
        s.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(u'\r', u'\n');
        if (isaret)
            araliklar.append({int(metin.size()), int(metin.size() + s.size())});
        metin += s;
        return;
    }
    if (d.ad == u"script" || d.ad == u"iframe" || d.ad == u"object" || d.ad == u"img" || d.ad == u"style")
        return;
    isaret = isaret || yeniIsaretOgesi(d);
    for (int c : d.cocuklar)
        htmlMetni(a, c, isaret, metin, araliklar);
}

// Pırlanta bölümünün işaret ofsetleri: bölümün DipnotIsareti parçaları ve kaynaktaki yeni biçimli işaretler. Bölüm,
// kitabın makalelerinde j'den başlayarak metni aynı olan ilk makaledir (yinelenen makaleler atlanır); bulunmazsa boş.
std::optional<QList<bool>> isaretOfsetleri(const Bolum& b, const QJsonArray& makaleler, qsizetype& j)
{
    for (; j < makaleler.size(); ++j) {
        const QJsonObject m = makaleler[j].toObject();
        QString metin = m.value(u"title").toString();
        QList<std::pair<int, int>> araliklar;
        const QJsonArray sayfalar = m.value(u"pages").toArray();
        for (const QJsonValue& s : sayfalar) {
            const html::Agac a = html::parcala(s.toObject().value(u"content").toString());
            for (int k : a.kokler)
                htmlMetni(a, k, false, metin, araliklar);
        }
        if (metin != b.metin)
            continue;
        ++j;
        QList<bool> isaret(b.metin.size() + 1, false);
        for (const auto& [bas, son] : std::as_const(araliklar))
            std::fill(isaret.begin() + bas, isaret.begin() + son, true);
        for (const Sayfa& s : b.sayfalar)
            for (const Blok& k : s.bloklar)
                for (const Parca& p : k.parcalar)
                    if (p.tur == ParcaTuru::DipnotIsareti)
                        std::fill(isaret.begin() + p.bas, isaret.begin() + p.son(), true);
        return isaret;
    }
    return std::nullopt;
}

// Bölümde capalar'ı hedefi içeren ilk blok (dipnotMetni gibi); yoksa null.
const Blok* hedefBlogu(const Bolum& b, const QString& hedef)
{
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& k : s.bloklar)
            if (k.capalar.contains(hedef))
                return &k;
    return nullptr;
}

// Bloğu içeren basılı sayfanın sırası (yoksa -1).
int blokSayfasi(const Bolum& b, const Blok* blok)
{
    for (int si = 0; si < b.sayfalar.size(); ++si)
        for (const Blok& k : b.sayfalar[si].bloklar)
            if (&k == blok)
                return si;
    return -1;
}

bool numarali(const Blok& b)
{
    return std::any_of(b.parcalar.cbegin(), b.parcalar.cend(), [](const Parca& p) { return p.numara; });
}

// Basılı sayfadaki işaretlerin başka sayfadaki notları, işaret sırasıyla ve her not bir kez: hedef blok ve (Dipnot ise)
// ardındaki numarasız Dipnot blokları (sonraki basılı sayfalarda da). Boşluksuz metinler.
QStringList beklenenKopyalar(const Bolum& b, int si)
{
    QStringList l;
    QSet<QString> gorulen;
    for (const Blok& blok : b.sayfalar[si].bloklar) {
        for (const Parca& p : blok.parcalar) {
            if (p.tur != ParcaTuru::DipnotIsareti || p.numara || p.hedef.isEmpty() || gorulen.contains(p.hedef))
                continue;
            const Blok* h = hedefBlogu(b, p.hedef);
            if (!h || blokSayfasi(b, h) == si)
                continue;
            gorulen << p.hedef;
            l << blokMetni(*h).remove(u' ');
            const auto devamlar = [&] {
                bool sonraki = false;
                for (int s = blokSayfasi(b, h); s < b.sayfalar.size() && s != si; ++s) {
                    for (const Blok& d : b.sayfalar[s].bloklar) {
                        if (sonraki && (d.tur != BlokTuru::Dipnot || numarali(d)))
                            return;
                        if (sonraki)
                            l << blokMetni(d).remove(u' ');
                        sonraki = sonraki || &d == h;
                    }
                }
            };
            if (h->tur == BlokTuru::Dipnot)
                devamlar();
        }
    }
    return l;
}

QList<QRectF> dipnotCizgileri(const EkranSayfasi& e)
{
    QList<QRectF> l;
    for (const SusKutusu& c : e.susler)
        if (c.tur == SusKutusu::DipnotCizgisi)
            l << c.kutu;
    return l;
}

// Basılı sayfanın sonundaki kesintisiz Dipnot blokları (listeye girenler).
QList<Blok> listeBloklari(const Sayfa& s)
{
    QList<Blok> l = s.dipnotlar;
    for (auto it = s.bloklar.crbegin(); it != s.bloklar.crend() && it->tur == BlokTuru::Dipnot; ++it)
        l.prepend(*it);
    return l;
}

// Görünen metindeki ilk karakter (biçim karakterleri — LRM, yumuşak tire — atlanır) ofseti ham olan.
std::optional<int> gorunenKarakter(const SatirParcasi& p, int ham)
{
    int g = p.bilgi->gorunen(ham);
    const QString metin = p.duzen->text();
    while (g < metin.size() && p.bilgi->ofsetler[g] == ham && metin[g].category() == QChar::Other_Format)
        ++g;
    if (g >= metin.size() || p.bilgi->ofsetler[g] != ham)
        return std::nullopt;
    return g;
}

// İki yana yaslı satırlarda (paragraf sonu hariç) sözcük arası ek boşluğun ortalaması (px).
double ortalamaEkBosluk(const QList<EkranSayfasi>& sayfalar)
{
    double toplam = 0;
    int sayi = 0;
    for (const EkranSayfasi& e : sayfalar) {
        for (const SatirParcasi& p : e.parcalar) {
            if (!(p.duzen->textOption().alignment() & Qt::AlignJustify) || p.duzen->font().weight() != 400)
                continue;
            for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
                if (k == p.duzen->lineCount() - 1)
                    continue;   // paragrafın son satırı yaslanmaz
                const QTextLine l = p.duzen->lineAt(k);
                const QString t = p.duzen->text().mid(l.textStart(), l.textLength());
                const int bosluk = int(t.trimmed().count(u' '));
                if (bosluk == 0 || t.contains(QChar(0x2028)))
                    continue;
                toplam += (l.width() - l.naturalTextWidth()) / bosluk;
                ++sayi;
            }
        }
    }
    return sayi ? toplam / sayi : 0;
}

// Sayfada blok başlangıcındaki parçalar: (önceki parça, bu parça); önceki kendi düzeninin sonu.
QList<std::pair<const SatirParcasi*, const SatirParcasi*>> ardisikBloklar(const EkranSayfasi& e)
{
    QList<std::pair<const SatirParcasi*, const SatirParcasi*>> sonuc;
    for (qsizetype i = 1; i < e.parcalar.size(); ++i) {
        const SatirParcasi& a = e.parcalar[i - 1];
        const SatirParcasi& b = e.parcalar[i];
        if (a.ilkSatir + a.satirSayisi == a.duzen->lineCount() && b.ilkSatir == 0)
            sonuc.append(std::pair{&a, &b});
    }
    return sonuc;
}

// Satırdaki gliflerin en sağ kenarı (düzen koordinatı): yaslı satırda genişliğe ulaşır, sola dayalıda kısa kalır.
qreal sagKenar(const QTextLine& satir)
{
    qreal sag = satir.x();
    for (const QGlyphRun& g : satir.glyphRuns()) {
        const QList<quint32> gl = g.glyphIndexes();
        const QList<QPointF> ilerleme = g.rawFont().advancesForGlyphIndexes(gl);
        const QList<QPointF> konum = g.positions();
        for (qsizetype i = 0; i < gl.size(); ++i)
            sag = std::max(sag, konum[i].x() + ilerleme[i].x());
    }
    return sag;
}

bool govdeParagrafi(const SatirParcasi& p, const QString& aile = QStringLiteral("Literata"))
{
    const QFont f = p.duzen->font();
    return f.family() == aile && f.pixelSize() == 20 && f.weight() <= 400
           && p.duzen->textOption().textDirection() == Qt::LeftToRight;
}

struct DuzmetinOzeti {
    int bolum = 0;
    qint64 karakter = 0, atlanan = 0;
    QByteArray ozet;
    QString eslesmeyen;   // isaretsiz: kaynağında bulunamayan bölüm
};

// Bütün Pırlanta bölümleri tek sayfada (Lora): sayfa başına basılı sıra, hamBas, hamSon; sonra her görünen karakterin
// ofseti ve kendisi (biçim karakterleri hariç). isaretsiz: ofseti bir işaretin içinde olan karakter atlanır.
DuzmetinOzeti duzmetinOzeti(bool isaretsiz)
{
    DuzmetinOzeti o;
    QCryptographicHash ozet(QCryptographicHash::Sha256);
    QList<qint32> sayilar;
    QString metin;
    const auto sayilariEkle = [&] {
        for (qint32& v : sayilar)
            v = qToLittleEndian(v);
        ozet.addData(QByteArrayView(reinterpret_cast<const char*>(sayilar.constData()), sayilar.size() * qsizetype(sizeof(qint32))));
        ozet.addData(metin.toUtf8());
        sayilar.clear();
        metin.clear();
    };
    for (const KitapBilgisi& k : kulliyat().kitaplar()) {
        if (k.bicim != Bicim::Pirlanta)
            continue;
        QJsonArray makaleler;
        qsizetype makale = 0;
        if (isaretsiz) {
            QFile f(kulliyat().kok() + QStringLiteral("/corpus/") + k.kaynak);
            if (!f.open(QIODevice::ReadOnly))
                qFatal("Okunamadı: %s", qPrintable(f.fileName()));
            makaleler = QJsonDocument::fromJson(f.readAll()).array();
        }
        for (int i = 0; i < int(kulliyat().bolumler(k).size()); ++i) {
            const Bolum b = kulliyat().bolum(k, i);
            ++o.bolum;
            std::optional<QList<bool>> isaret;
            if (isaretsiz) {
                isaret = isaretOfsetleri(b, makaleler, makale);
                if (!isaret && o.eslesmeyen.isEmpty())
                    o.eslesmeyen = QStringLiteral("%1 %2. bölümün kaynağı bulunamadı").arg(k.kimlik).arg(i);
            }
            for (const EkranSayfasi& e : Dizgici(loraAyarlari()).diz(b, k.bicim)) {
                sayilar << e.basiliSira << e.hamBas << e.hamSon;
                for (const SatirParcasi& p : e.parcalar) {
                    const QString& t = p.duzen->text();
                    const QTextLine ilk = p.duzen->lineAt(p.ilkSatir);
                    const QTextLine son = p.duzen->lineAt(p.ilkSatir + p.satirSayisi - 1);
                    for (int g = ilk.textStart(); g < son.textStart() + son.textLength(); ++g) {
                        if (t[g].category() == QChar::Other_Format)
                            continue;
                        const int ofset = p.bilgi->ofsetler[g];
                        if (isaret && isaret->value(ofset)) {
                            ++o.atlanan;
                            continue;
                        }
                        sayilar << ofset;
                        metin += t[g] == QChar(0x2028) ? QChar(u' ') : t[g];
                        ++o.karakter;
                    }
                }
                sayilariEkle();
            }
        }
    }
    o.ozet = ozet.result().toHex();
    return o;
}

} // namespace

class TstDizgi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QVERIFY(YaziTipleri::yukle()); }

    void yazi_tipleri_yuklenir()
    {
        sinama::herkulYazilariGerek();   // geri düşüşün eşlemesi: herkul_aileleri_gomulu_yaziya_cozulur
        QVERIFY(YaziTipleri::yukle());   // ikinci çağrı da doğru (yeniden kaydetmez)
        const QStringList aileler = QFontDatabase::families();
        const QFont literata = YaziTipleri::govde(GovdeYazisi::Literata, 20);
        const QFont souven = YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20);
        const QFont arapca = YaziTipleri::arapca(29);
        const QFont arayuz = YaziTipleri::arayuz(14);
        for (const QFont& f : {literata, souven, arapca, arayuz}) {
            QVERIFY2(aileler.contains(f.family()), qPrintable(f.family()));
            QCOMPARE(QFontInfo(f).family(), f.family());   // yedeğe düşmedi
        }
        QCOMPARE(literata.family(), QStringLiteral("Literata"));
        QCOMPARE(arapca.family(), QStringLiteral("Shaikh Hamdullah Mushaf"));
        QCOMPARE(arayuz.family(), QStringLiteral("Plus Jakarta Sans"));
        QCOMPARE(literata.pixelSize(), 20);
        QCOMPARE(arapca.pixelSize(), 29);
        // Eğik Literata kendi dosyasından gelir; Herkul Souven ağırlıkları ayrı dosyalarda.
        QCOMPARE(QFontInfo(YaziTipleri::govde(GovdeYazisi::Literata, 20, 400, true)).styleName(), QStringLiteral("Italic"));
        QCOMPARE(QFontInfo(YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20, 300)).styleName(), QStringLiteral("Light"));
        QCOMPARE(QFontInfo(YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20, 600)).styleName(), QStringLiteral("Demi"));
    }

    // Herkul gövde ve Arapça yazıları gömülü yazı tiplerinden birine çözülür, sistem yazısına düşmez: özel varlıklarla
    // kendi ailesine, OFL geri düşüşte (özel varlık paketi yok; src/CMakeLists.txt) Lora'ya.
    void herkul_aileleri_gomulu_yaziya_cozulur()
    {
        const QStringList gomulu{QStringLiteral("Souvenir"), QStringLiteral("Souvenir Lt BT"),
                                 QStringLiteral("SouvenirSaid"), QStringLiteral("Shaikh Hamdullah Mushaf"),
                                 QStringLiteral("Lora")};
        for (const QFont& f : {YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20, 300),
                               YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20, 400),
                               YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20, 400, true),
                               YaziTipleri::govde(GovdeYazisi::HerkulSouven, 20, 600), YaziTipleri::arapca(29)})
            QVERIFY2(gomulu.contains(QFontInfo(f).family()),
                     qPrintable(f.family() + QStringLiteral(" → ") + QFontInfo(f).family()));
    }

    // KAYNAK.txt'deki her "<sha256>  <ad>" satırı diskteki dosyanın SHA-256'sı (yazı tipi dosyası elle değişmedi).
    void lora_kaynakla_ayni()
    {
        const QString dizin = QStringLiteral(KELAM_YAZI_TIPLERI_DIZINI "/lora/");
        QFile kaynak(dizin + QStringLiteral("KAYNAK.txt"));
        QVERIFY(kaynak.open(QIODevice::ReadOnly | QIODevice::Text));
        static const QRegularExpression satirDeseni(QStringLiteral("^([0-9a-f]{64})  (.+)$"));
        int sayi = 0;
        for (const QString& satir : QString::fromUtf8(kaynak.readAll()).split(u'\n')) {
            const QRegularExpressionMatch m = satirDeseni.match(satir.trimmed());
            if (!m.hasMatch())
                continue;
            QFile dosya(dizin + m.captured(2));
            QVERIFY2(dosya.open(QIODevice::ReadOnly), qPrintable(m.captured(2)));
            const QString ozet = QString::fromLatin1(QCryptographicHash::hash(dosya.readAll(), QCryptographicHash::Sha256).toHex());
            QCOMPARE(ozet, m.captured(1));
            // Uygulamaya gömülen kopya da aynı dosya.
            const QString gomulu = m.captured(2) == QStringLiteral("Lora[wght].ttf") ? QStringLiteral(":/yazitipleri/Lora.ttf")
                                   : m.captured(2) == QStringLiteral("Lora-Italic[wght].ttf") ? QStringLiteral(":/yazitipleri/Lora-Italic.ttf")
                                                                                              : QString();
            if (!gomulu.isEmpty()) {
                QFile g(gomulu);
                QVERIFY2(g.open(QIODevice::ReadOnly), qPrintable(gomulu));
                QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(g.readAll(), QCryptographicHash::Sha256).toHex()), m.captured(1));
            }
            ++sayi;
        }
        QVERIFY2(sayi >= 3, qPrintable(QString::number(sayi)));
    }

    void lora_yuklenir()
    {
        const QFont duz = YaziTipleri::govde(GovdeYazisi::Lora, 19);
        QCOMPARE(duz.family(), QStringLiteral("Lora"));
        QCOMPARE(QFontInfo(duz).family(), QStringLiteral("Lora"));   // yedeğe düşmedi
        QCOMPARE(YaziTipleri::loraAilesi(), QStringLiteral("Lora"));
        QCOMPARE(YaziTipleri::govdeAilesi(GovdeYazisi::Lora), QStringLiteral("Lora"));
        QCOMPARE(duz.pixelSize(), 19);
        const QFont egik = YaziTipleri::govde(GovdeYazisi::Lora, 19, 400, true);
        QCOMPARE(QFontInfo(egik).family(), QStringLiteral("Lora"));
        QCOMPARE(QFontInfo(egik).styleName(), QStringLiteral("Italic"));
        QCOMPARE(YaziTipleri::govde(GovdeYazisi::Lora, 19, 500).variableAxisValue(QFont::Tag("wght")), 500.0f);
        QCOMPARE(YaziTipleri::govde(GovdeYazisi::Lora, 19, 700).variableAxisValue(QFont::Tag("wght")), 700.0f);
        QCOMPARE(YaziTipleri::govde(GovdeYazisi::Lora, 19, 300).variableAxisValue(QFont::Tag("wght")), 400.0f);   // 400–700'e sıkışır
        QCOMPARE(YaziTipleri::govde(GovdeYazisi::Lora, 19, 900).variableAxisValue(QFont::Tag("wght")), 700.0f);
        QCOMPARE(duz.variableAxisValue(QFont::Tag("opsz")), 0.0f);   // optik boy ekseni ayarlı değil
        const QString s = QStringLiteral("Okumanın sabrı");
        QVERIFY(QFontMetricsF(YaziTipleri::govde(GovdeYazisi::Lora, 19, 700)).horizontalAdvance(s)
                > QFontMetricsF(YaziTipleri::govde(GovdeYazisi::Lora, 19, 400)).horizontalAdvance(s));
    }

    void lora_glifleri_tam()
    {
        const QString turkce = QStringLiteral("ğĞşŞıİçÇöÖüÜâÂîÎûÛ’‘“”–—…0123456789");
        const struct { int agirlik; bool egik; } kipler[] = {{400, false}, {400, true}, {700, false}};
        for (const auto& k : kipler) {
            const QRawFont ham = QRawFont::fromFont(YaziTipleri::govde(GovdeYazisi::Lora, 40, k.agirlik, k.egik));
            QVERIFY(ham.isValid());
            QCOMPARE(ham.familyName(), QStringLiteral("Lora"));
            for (const QChar c : turkce)
                QVERIFY2(ham.supportsCharacter(c), qPrintable(QStringLiteral("U+%1 (%2/%3)").arg(uint(c.unicode()), 4, 16, QLatin1Char('0')).arg(k.agirlik).arg(k.egik)));
        }
    }

    void agirlik_ekseni_isler()
    {
        const QString s = QStringLiteral("Okumanın sabrı");
        QVERIFY(QFontMetricsF(YaziTipleri::arayuz(20, 700)).horizontalAdvance(s)
                > QFontMetricsF(YaziTipleri::arayuz(20, 400)).horizontalAdvance(s));
        QVERIFY(QFontMetricsF(YaziTipleri::govde(GovdeYazisi::Literata, 20, 700)).horizontalAdvance(s)
                > QFontMetricsF(YaziTipleri::govde(GovdeYazisi::Literata, 20, 400)).horizontalAdvance(s));
        const QFont f = YaziTipleri::govde(GovdeYazisi::Literata, 100);
        QCOMPARE(f.variableAxisValue(QFont::Tag("opsz")), 72.0f);   // opsz = clamp(px, 7, 72)
        QCOMPARE(YaziTipleri::govde(GovdeYazisi::Literata, 5).variableAxisValue(QFont::Tag("opsz")), 7.0f);
        QCOMPARE(YaziTipleri::govde(GovdeYazisi::Literata, 20, 600).variableAxisValue(QFont::Tag("wght")), 600.0f);
    }

    void basili_sayfa_yeni_ekran_sayfasinda_baslar()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        QVERIFY(s.size() > b.sayfalar.size());
        QCOMPARE(s.first().alt, 0);
        int gecis = 0;
        for (qsizetype k = 0; k < s.size(); ++k) {
            QCOMPARE(s[k].bolum, 3);
            QCOMPARE(s[k].basiliSayisi, int(b.sayfalar.size()));
            QCOMPARE(s[k].basiliNo, b.sayfalar[s[k].basiliSira].no);
            QVERIFY(s[k].alt < s[k].altSayisi);
            if (k + 1 < s.size() && s[k].basiliNo != s[k + 1].basiliNo) {
                ++gecis;
                QCOMPARE(s[k + 1].alt, 0);
                QCOMPARE(s[k].alt, s[k].altSayisi - 1);   // önceki basılı sayfanın son alt sayfası
            } else if (k + 1 < s.size()) {
                QCOMPARE(s[k + 1].alt, s[k].alt + 1);
            }
        }
        QVERIFY(gecis >= b.sayfalar.size() - 1);
    }

    void uzun_sayfa_alt_sayfalara_bolunur()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        const DizgiAyarlari a = ayarlar();
        const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Risale);
        bool bolundu = false;
        for (qsizetype k = 0; k < s.size(); ++k) {
            bolundu = bolundu || s[k].altSayisi > 1;
            QVERIFY(!s[k].parcalar.isEmpty());
            for (const SatirParcasi& p : s[k].parcalar) {
                QVERIFY2(p.sinir().bottom() <= a.kutu.height() + 0.01,
                         qPrintable(QStringLiteral("sayfa %1: %2").arg(k).arg(p.sinir().bottom())));
                QVERIFY(p.sinir().top() >= -0.01);
            }
            QVERIFY(s[k].hamBas < s[k].hamSon);
            if (k + 1 < s.size()) {
                QVERIFY2(s[k].hamBas < s[k + 1].hamBas, qPrintable(QString::number(k)));
                QVERIFY(s[k].hamSon <= s[k + 1].hamBas);
                QVERIFY2(yalnizBosluk(QStringView(b.metin).mid(s[k].hamSon, s[k + 1].hamBas - s[k].hamSon)),
                         qPrintable(QStringLiteral("%1: '%2'").arg(k).arg(b.metin.mid(s[k].hamSon, s[k + 1].hamBas - s[k].hamSon))));
            }
        }
        QVERIFY(bolundu);
        QCOMPARE(s.first().hamBas, b.sayfalar.first().bloklar.first().bas());
        QVERIFY(yalnizBosluk(QStringView(b.metin).mid(s.last().hamSon)));
    }

    // Task 8b: tek sayfada (kaydirmali) basılı sayfa bölünmez: her dolu basılı sayfa tek ekran sayfası, yüksekliği
    // içeriği kadar; aynı metni alt sayfalara bölünmüş dizgiyle aynı ofset aralığında taşır.
    void kaydirmali_basili_sayfa_bolunmez()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        DizgiAyarlari a = ayarlar();
        const QList<EkranSayfasi> bolunmus = Dizgici(a).diz(b, Bicim::Risale);
        a.kaydirmali = true;
        a.kutu.setHeight(0);   // görünüm yüksekliği dizgiye girmez
        const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Risale);
        // Basılı sayfa → (ilk alt sayfanın hamBas, son alt sayfanın hamSon)
        QMap<int, std::pair<int, int>> beklenen;
        for (const EkranSayfasi& e : bolunmus) {
            if (!beklenen.contains(e.basiliSira))
                beklenen.insert(e.basiliSira, {e.hamBas, e.hamSon});
            beklenen[e.basiliSira].second = e.hamSon;
        }
        QCOMPARE(s.size(), beklenen.size());
        QVERIFY(s.size() < bolunmus.size());   // bölünmüş dizgide en az bir basılı sayfa iki ekran sayfasıydı
        bool uzun = false;
        for (qsizetype k = 0; k < s.size(); ++k) {
            const EkranSayfasi& e = s[k];
            QCOMPARE(e.alt, 0);
            QCOMPARE(e.altSayisi, 1);
            QVERIFY(beklenen.contains(e.basiliSira));
            QCOMPARE(e.hamBas, beklenen[e.basiliSira].first);
            QCOMPARE(e.hamSon, beklenen[e.basiliSira].second);
            qreal enAlt = 0;
            for (const SatirParcasi& p : e.parcalar)
                enAlt = std::max(enAlt, p.sinir().bottom());
            QVERIFY2(std::abs(e.yukseklik - enAlt) < 0.01, qPrintable(QStringLiteral("%1 ≠ %2").arg(e.yukseklik).arg(enAlt)));
            uzun = uzun || e.yukseklik > 560;
            if (k > 0)
                QVERIFY(s[k - 1].basiliSira < e.basiliSira);
        }
        QVERIFY(uzun);
        // Bölünmüş dizgide de yükseklik dolu: kutuyu aşmaz.
        for (const EkranSayfasi& e : bolunmus)
            QVERIFY(e.yukseklik > 0 && e.yukseklik <= 560.01);
    }

    // Satır yerleri (y → ofset): sayfanın üstündeki tamamı görünen satır ve bir ofsetin satırının üstü.
    void satir_yerleri_ve_ust_satir()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        DizgiAyarlari a = ayarlar();
        a.kaydirmali = true;
        const QList<EkranSayfasi> sayfalar = Dizgici(a).diz(b, Bicim::Risale);
        const EkranSayfasi* uzun = nullptr;
        for (const EkranSayfasi& e : sayfalar)
            if (!uzun && e.yukseklik > 900)
                uzun = &e;
        QVERIFY(uzun);
        const EkranSayfasi& s = *uzun;
        int satirSayisi = 0;
        for (const SatirParcasi& p : s.parcalar)
            satirSayisi += p.satirSayisi;
        QCOMPARE(s.satirYerleri.size(), satirSayisi);
        for (qsizetype i = 0; i < s.satirYerleri.size(); ++i) {
            const SatirYeri& y = s.satirYerleri[i];
            QVERIFY(y.alt > y.ust);
            if (i > 0) {
                QVERIFY(y.ust >= s.satirYerleri[i - 1].alt - 0.01);
                QVERIFY(y.ham > s.satirYerleri[i - 1].ham);
            }
            // Satırın ofseti o satırdaki ilk karakter: isabet sınaması onu satırın içinde bulur.
            // İlk satırda sayfanın başı (bölüm başlığının etiketi satırın üstündedir).
            QCOMPARE(s.hamUstu(y.ham), i == 0 ? 0.0 : y.ust);
        }
        QCOMPARE(s.satirYerleri.first().ham, s.hamBas);
        QCOMPARE(s.ustSatirHami(0), s.hamBas);
        QCOMPARE(s.ustSatirHami(-50), s.hamBas);
        // Ortadaki bir y: üstü y'de ya da altında olan ilk satır (tamamı görünen ilk satır).
        const SatirYeri& orta = s.satirYerleri[s.satirYerleri.size() / 2];
        QCOMPARE(s.ustSatirHami(orta.ust), orta.ham);
        QCOMPARE(s.ustSatirHami(orta.ust - 3), orta.ham);   // önceki satırın altı görünmüyor
        // Satır kutusunun üst çeyreği (satır aralığının üst yarısı, yazı değil) kesilse de satır görünür sayılır.
        const qreal h = orta.alt - orta.ust;
        QCOMPARE(s.ustSatirHami(orta.ust + h / 4 - 0.5), orta.ham);
        const SatirYeri& sonraki = s.satirYerleri[s.satirYerleri.size() / 2 + 1];
        QCOMPARE(s.ustSatirHami(orta.ust + h / 4 + 0.5), sonraki.ham);
        // Satırın ortasındaki ofset o satırın üstüne düşer.
        QCOMPARE(s.hamUstu(orta.ham + 3), orta.ust);
        QCOMPARE(s.hamUstu(s.hamBas - 10), 0.0);
        QCOMPARE(s.ustSatirHami(s.yukseklik + 100), s.satirYerleri.last().ham);
    }

    void arapca_blok_sagdan_sola()
    {
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        for (int i = 0; i < kulliyat().bolumler(sozler).size(); ++i) {
            const Bolum b = kulliyat().bolum(sozler, i);
            for (const Sayfa& sayfa : b.sayfalar) {
                for (const Blok& blok : sayfa.bloklar) {
                    if (blok.tur != BlokTuru::Arapca)
                        continue;
                    int ham = blok.bas();   // baştaki boşluk görünmez
                    while (b.metin[ham].isSpace())
                        ++ham;
                    const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
                    const SatirParcasi* p = parcaBul(s[sayfaBul(s, ham)], ham);
                    QVERIFY(p);
                    QCOMPARE(p->duzen->textOption().textDirection(), Qt::RightToLeft);
                    QCOMPARE(p->duzen->font().family(), QStringLiteral("Shaikh Hamdullah Mushaf"));
                    QCOMPARE(p->duzen->font().pixelSize(), 26);   // 1.3 × 20
                    QCOMPARE(yatayHiza(*p->duzen), int(Qt::AlignHCenter));
                    QCOMPARE(p->bilgi->satirlar.first().height(), 1.8 * 26);
                    return;
                }
            }
        }
        QFAIL("Sözler'de Arapça blok yok");
    }

    void metindeki_arapca_mushaf_alir()
    {
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        for (int i = 0; i < kulliyat().bolumler(sozler).size(); ++i) {
            const Bolum b = kulliyat().bolum(sozler, i);
            for (const Sayfa& sayfa : b.sayfalar) {
                for (const Blok& blok : sayfa.bloklar) {
                    if (blok.tur != BlokTuru::Paragraf)
                        continue;
                    for (const Parca& parca : blok.parcalar) {
                        const auto e = arapcaDeseni().match(parca.metin);
                        if (!e.hasMatch() || parca.tur == ParcaTuru::DipnotIsareti)
                            continue;
                        const int ham = parca.bas + int(e.capturedStart());
                        const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
                        const SatirParcasi* p = parcaBul(s[sayfaBul(s, ham)], ham);
                        QVERIFY(p);
                        QCOMPARE(p->duzen->textOption().textDirection(), Qt::LeftToRight);
                        QCOMPARE(bicimAilesi(*p->duzen, p->bilgi->gorunen(ham)), QStringLiteral("Shaikh Hamdullah Mushaf"));
                        QCOMPARE(konumdakiYazi(*p->duzen, p->bilgi->gorunen(ham)).pixelSize(), 26);   // 1.3 × 20
                        QCOMPARE(konumdakiRenk(*p->duzen, p->bilgi->gorunen(ham), {}), ayarlar().renk.vurgulu);
                        // Arapçalı satır en az 1.8 × Arapça boyu.
                        const int satir = p->duzen->lineForTextPosition(p->bilgi->gorunen(ham)).lineNumber();
                        QVERIFY(p->bilgi->satirlar[satir].height() >= 1.8 * 26 - 0.01);
                        return;
                    }
                }
            }
        }
        QFAIL("Sözler'de Arapça içeren paragraf yok");
    }

    // Plan Görev 5 tablosu: P = 19, satır 1.85, Lora. Blok iki gövde paragrafının arasında.
    void blok_bicimleri_data()
    {
        QTest::addColumn<Bicim>("bicim");
        QTest::addColumn<BlokTuru>("tur");
        QTest::addColumn<int>("derinlik");
        QTest::addColumn<Hiza>("hiza");
        QTest::addColumn<QString>("aile");
        QTest::addColumn<int>("boy");
        QTest::addColumn<int>("agirlik");
        QTest::addColumn<bool>("egik");
        QTest::addColumn<qreal>("satirYuk");
        QTest::addColumn<int>("beklenenHiza");
        QTest::addColumn<QColor>("renk");
        QTest::addColumn<qreal>("ust");
        QTest::addColumn<qreal>("alt");
        const SayfaRenkleri r = loraAyarlari().renk;
        const QString lora = QStringLiteral("Lora"), mushaf = QStringLiteral("Shaikh Hamdullah Mushaf");
        const qreal L = 19 * 1.85;
        const auto satir = [](const char* ad, Bicim b, BlokTuru t, int d, Hiza h, const QString& aile, int boy, int ag, bool eg,
                              qreal yuk, Qt::AlignmentFlag bh, const QColor& renk, qreal ust, qreal alt) {
            QTest::newRow(ad) << b << t << d << h << aile << boy << ag << eg << yuk << int(bh) << renk << ust << alt;
        };
        const Bicim P = Bicim::Pirlanta, R = Bicim::Risale;
        const Hiza Y = Hiza::IkiYana;
        satir("Pırlanta paragraf", P, BlokTuru::Paragraf, 1, Y, lora, 19, 400, false, L, Qt::AlignJustify, r.yazi, 24, 24);
        satir("Pırlanta ara başlığı", P, BlokTuru::Baslik, 1, Hiza::Orta, lora, 18, 700, false, 28, Qt::AlignLeft, r.yazi, 24, 16);
        satir("Pırlanta ara başlığı 5", P, BlokTuru::Baslik, 5, Hiza::Orta, lora, 18, 700, false, 28, Qt::AlignLeft, r.yazi, 24, 16);
        satir("Pırlanta Arapça", P, BlokTuru::Arapca, 1, Y, mushaf, 29, 400, false, 1.8 * 29, Qt::AlignRight, r.vurgulu, 24, 24);
        satir("Farsça", P, BlokTuru::Farsca, 1, Y, mushaf, 25, 400, false, 1.9 * 25, Qt::AlignRight, r.yazi, 24, 24);
        satir("Şiir", P, BlokTuru::Siir, 1, Y, lora, 19, 400, true, L, Qt::AlignLeft, r.yazi, 24, 24);
        satir("Spot-Siir", P, BlokTuru::Siir, 1, Hiza::Orta, lora, 19, 400, true, L, Qt::AlignLeft, r.yazi, 24, 24);
        satir("İmza", P, BlokTuru::Imza, 1, Y, lora, 14, 400, true, 20, Qt::AlignRight, saydam(r.yazi, .7), 24, 24);
        satir("Kaynakça", P, BlokTuru::Kaynakca, 1, Y, lora, 14, 400, false, 20, Qt::AlignJustify, saydam(r.yazi, .8), 24, 24);
        satir("Liste", P, BlokTuru::Liste, 1, Y, lora, 19, 400, false, L, Qt::AlignJustify, r.yazi, 24, 24);
        satir("Risale paragraf", R, BlokTuru::Paragraf, 1, Y, lora, 19, 400, false, L, Qt::AlignJustify, r.yazi, 12, 12);
        satir("Risale orta paragraf", R, BlokTuru::Paragraf, 1, Hiza::Orta, lora, 19, 400, false, L, Qt::AlignHCenter, r.yazi, 12, 12);
        satir("Risale sağ paragraf", R, BlokTuru::Paragraf, 1, Hiza::Sag, lora, 19, 400, false, L, Qt::AlignRight, r.yazi, 12, 12);
        satir("Risale başlığı 1", R, BlokTuru::Baslik, 1, Hiza::Orta, lora, 23, 700, false, 1.25 * 23, Qt::AlignHCenter, r.yazi, 12, 12);
        satir("Risale başlığı 2", R, BlokTuru::Baslik, 2, Hiza::Orta, lora, 21, 700, false, 28, Qt::AlignHCenter, r.yazi, 12, 12);
        satir("Risale başlığı 3", R, BlokTuru::Baslik, 3, Hiza::Orta, lora, 19, 700, false, 28, Qt::AlignHCenter, r.yazi, 12, 12);
        satir("Risale başlığı 3 sol", R, BlokTuru::Baslik, 3, Hiza::Sol, lora, 19, 700, false, 28, Qt::AlignLeft, r.yazi, 12, 12);
        satir("Risale Arapça", R, BlokTuru::Arapca, 1, Y, mushaf, 25, 400, false, 45, Qt::AlignHCenter, r.vurgulu, 12, 12);
        satir("Risale Arapça sağ", R, BlokTuru::Arapca, 1, Hiza::Sag, mushaf, 25, 400, false, 45, Qt::AlignRight, r.vurgulu, 12, 12);
        // P15: tümü Arapça kitaplar eski Arapça ölçüsünü ve gövde rengini korur; satırı 1.8 boydur.
        satir("Dua Arapça", Bicim::Dua, BlokTuru::Arapca, 1, Hiza::Orta, mushaf, 28, 400, false, 1.8 * 28, Qt::AlignHCenter, r.yazi, 19, 19);
    }

    void blok_bicimleri()
    {
        QFETCH(Bicim, bicim);
        QFETCH(BlokTuru, tur);
        QFETCH(int, derinlik);
        QFETCH(Hiza, hiza);
        QFETCH(QColor, renk);
        const bool ar = tur == BlokTuru::Arapca || tur == BlokTuru::Farsca;
        YapayBolum y;
        y.ekle(BlokTuru::Paragraf, QStringLiteral("Önceki paragraf."));
        y.ekle(tur, ar ? QStringLiteral("بِسْمِ اللّٰهِ الرَّحْمٰنِ الرَّحِيمِ") : QStringLiteral("Sınanan blok"), hiza, derinlik);
        y.ekle(BlokTuru::Paragraf, QStringLiteral("Sonraki paragraf."));
        const DizgiAyarlari a = loraAyarlari();
        const QList<EkranSayfasi> s = Dizgici(a).diz(y.bolum(), bicim);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].parcalar.size(), 3);
        const SatirParcasi& p = s[0].parcalar[1];
        QTEST(p.duzen->font().family(), "aile");
        QTEST(p.duzen->font().pixelSize(), "boy");
        QTEST(int(p.duzen->font().weight()), "agirlik");
        QTEST(p.duzen->font().italic(), "egik");
        QTEST(p.bilgi->satirlar.first().height(), "satirYuk");
        QTEST(yatayHiza(*p.duzen), "beklenenHiza");
        QCOMPARE(p.duzen->textOption().textDirection(), ar ? Qt::RightToLeft : Qt::LeftToRight);
        for (int i = 0; i < p.duzen->text().size(); ++i)
            QCOMPARE(konumdakiRenk(*p.duzen, i, a.renk.yazi), renk);
        QCOMPARE(p.duzen->font().letterSpacing(), 0.0);
        QTEST(p.sinir().top() - s[0].parcalar[0].sinir().bottom(), "ust");
        QTEST(s[0].parcalar[2].sinir().top() - p.sinir().bottom(), "alt");
        const QTextLine ilk = p.duzen->lineAt(0);
        // Yazı gerçekten o kenarda (sağdan sola blokta "sağ" ters yüz olmaz).
        const QRectF yazi = ilk.naturalTextRect();
        const int bh = yatayHiza(*p.duzen);
        if (bh == Qt::AlignRight)
            QVERIFY2(qAbs(yazi.right() - 660) <= 1, qPrintable(QString::number(yazi.right())));
        else if (bh == Qt::AlignHCenter)
            QVERIFY2(qAbs(yazi.center().x() - 330) < 1, qPrintable(QString::number(yazi.center().x())));
        else
            QVERIFY2(qAbs(yazi.left() - ilk.x()) < 1, qPrintable(QString::number(yazi.left())));
        QCOMPARE(ilk.x(), tur == BlokTuru::Siir ? 26.0 : 0.0);
        QCOMPARE(ilk.width(), tur == BlokTuru::Siir ? 634.0 : 660.0);
        QCOMPARE(s[0].susler.size(), (tur == BlokTuru::Siir ? 1 : 0) + (bicim == Bicim::Dua ? 0 : 1));   // bölüm başlığının çizgisi
    }

    // P10: küçük boylar büyük puntoda yazıyla büyür.
    void kucuk_boylar_puntoyla_buyur()
    {
        YapayBolum y;
        y.ekle(BlokTuru::Kaynakca, QStringLiteral("Kaynak"));
        y.ekle(BlokTuru::Imza, QStringLiteral("İmza"));
        y.ekle(BlokTuru::Baslik, QStringLiteral("Ara başlık"), Hiza::Orta, 3);
        DizgiAyarlari a = loraAyarlari();
        a.punto = 27;
        const EkranSayfasi s = Dizgici(a).diz(y.bolum(), Bicim::Pirlanta).first();
        QCOMPARE(s.parcalar[0].duzen->font().pixelSize(), 20);
        QCOMPARE(s.parcalar[0].bilgi->satirlar.first().height(), 29.0);
        QCOMPARE(s.parcalar[1].duzen->font().pixelSize(), 20);
        QCOMPARE(s.parcalar[2].duzen->font().pixelSize(), 26);
        QCOMPARE(s.parcalar[2].bilgi->satirlar.first().height(), 32.5);
        a.punto = 15;
        const EkranSayfasi k = Dizgici(a).diz(y.bolum(), Bicim::Pirlanta).first();
        QCOMPARE(k.parcalar[0].duzen->font().pixelSize(), 14);
        QCOMPARE(k.parcalar[2].duzen->font().pixelSize(), 18);
    }

    // Aynı Arapça söz: Risale 1.3 P orta kırmızı, Pırlanta 1.5 P sağ kırmızı, Farsça 1.3 P sağ gövde rengi, Dua gövde rengi.
    void arapca_ve_farsca_bicimi()
    {
        const QString soz = QStringLiteral("خُدَايَا تُو بِدِه");
        const SayfaRenkleri r = loraAyarlari().renk;
        struct Durum { Bicim bicim; BlokTuru tur; int boy; int hiza; qreal oran; QColor renk; };
        const Durum durumlar[] = {{Bicim::Risale, BlokTuru::Arapca, 25, Qt::AlignHCenter, 1.8, r.vurgulu},
                                  {Bicim::Pirlanta, BlokTuru::Arapca, 29, Qt::AlignRight, 1.8, r.vurgulu},
                                  {Bicim::Pirlanta, BlokTuru::Farsca, 25, Qt::AlignRight, 1.9, r.yazi},
                                  {Bicim::Dua, BlokTuru::Arapca, 28, Qt::AlignJustify, 1.8, r.yazi}};
        for (const Durum& d : durumlar) {
            // Parça düz metin, Arapça parça ya da eğik de olsa blok aynı yazıyla ve renkle dizilir.
            for (const int kip : {0, 1, 2}) {
                YapayBolum y;
                y.ekle(d.tur, {y.m.parca(soz, kip == 1 ? ParcaTuru::Arapca : ParcaTuru::Metin, {}, false, kip == 2)});
                const EkranSayfasi s = Dizgici(loraAyarlari()).diz(y.bolum(), d.bicim).first();
                const SatirParcasi& p = s.parcalar.first();
                QCOMPARE(p.duzen->textOption().textDirection(), Qt::RightToLeft);
                QCOMPARE(yatayHiza(*p.duzen), d.hiza);
                for (int i = 0; i < p.duzen->text().size(); ++i) {
                    QCOMPARE(konumdakiYazi(*p.duzen, i).family(), QStringLiteral("Shaikh Hamdullah Mushaf"));
                    QCOMPARE(konumdakiYazi(*p.duzen, i).pixelSize(), d.boy);
                    QCOMPARE(konumdakiRenk(*p.duzen, i, r.yazi), d.renk);
                }
                QCOMPARE(p.bilgi->satirlar.first().height(), d.oran * d.boy);
            }
        }
    }

    // Kırmızı (vurgulu) yalnız eğik vurguda ve Arapçada; kalın, başlık ve bloğun kendi eğiği (şiir, imza) gövde renginde.
    void kirmizi_yalniz_vurgu_ve_arapca()
    {
        const SayfaRenkleri r = loraAyarlari().renk;
        const QString arapca = QStringLiteral("اللّٰه");
        for (const BlokTuru tur : {BlokTuru::Paragraf, BlokTuru::Siir, BlokTuru::Imza, BlokTuru::Kaynakca, BlokTuru::Liste, BlokTuru::Baslik}) {
            for (const Bicim bicim : {Bicim::Pirlanta, Bicim::Risale, Bicim::Dua}) {
                YapayBolum y;
                y.ekle(tur, {y.m.parca(QStringLiteral("düz ")), y.m.parca(QStringLiteral("kalın "), ParcaTuru::Metin, {}, true, false),
                             y.m.parca(QStringLiteral("eğik "), ParcaTuru::Metin, {}, false, true),
                             y.m.parca(QStringLiteral("ikisi "), ParcaTuru::Metin, {}, true, true), y.m.parca(arapca, ParcaTuru::Arapca),
                             y.m.parca(QStringLiteral(" son"))},
                       Hiza::IkiYana, 2);
                const Bolum b = y.bolum();
                const EkranSayfasi s = Dizgici(loraAyarlari()).diz(b, bicim).first();
                const SatirParcasi& p = s.parcalar.first();
                const qreal alfa = tur == BlokTuru::Imza ? .7 : tur == BlokTuru::Kaynakca ? .8 : 1;
                const QColor govde = alfa < 1 ? saydam(r.yazi, alfa) : r.yazi;
                const QColor kirmizi = bicim == Bicim::Dua ? govde : alfa < 1 ? saydam(r.vurgulu, alfa) : r.vurgulu;
                const bool blokEgik = tur == BlokTuru::Siir || tur == BlokTuru::Imza;
                const auto bak = [&](const QString& soz) { return p.bilgi->gorunen(int(b.metin.indexOf(soz))); };
                struct Beklenen { QString soz; QColor renk; bool egik; bool kalin; };
                for (const Beklenen& x : {Beklenen{QStringLiteral("düz"), govde, blokEgik, false}, {QStringLiteral("kalın"), govde, blokEgik, true},
                                          {QStringLiteral("eğik"), kirmizi, true, false}, {QStringLiteral("ikisi"), kirmizi, true, true},
                                          {QStringLiteral("son"), govde, blokEgik, false}}) {
                    const int i = bak(x.soz);
                    QCOMPARE(konumdakiRenk(*p.duzen, i, r.yazi), x.renk);
                    QCOMPARE(konumdakiYazi(*p.duzen, i).italic(), x.egik);
                    if (tur != BlokTuru::Baslik)
                        QCOMPARE(int(konumdakiYazi(*p.duzen, i).weight()), x.kalin ? 700 : 400);
                }
                const int a = bak(arapca);
                QCOMPARE(konumdakiRenk(*p.duzen, a, r.yazi), kirmizi);
                QCOMPARE(konumdakiYazi(*p.duzen, a).family(), QStringLiteral("Shaikh Hamdullah Mushaf"));
                if (tur == BlokTuru::Paragraf)
                    QCOMPARE(konumdakiYazi(*p.duzen, a).pixelSize(), bicim == Bicim::Dua ? 28 : 25);
            }
        }
    }

    // P14: dize başına blok (<p>) tek çizgili şiirdir; kıtaların arası 24 px; SatirSonu yeni satır.
    void siir_blogu()
    {
        const auto cizgiler = [](const EkranSayfasi& e) {
            QList<QRectF> l;
            for (const SusKutusu& k : e.susler)
                if (k.tur == SusKutusu::SiirCizgisi)
                    l << k.kutu;
            return l;
        };
        const DizgiAyarlari a = loraAyarlari();
        {
            YapayBolum y;
            for (const char* z : {"Bir bîçare âşığım, ey yâr, senden dönmezem", "Hançer ile yüreğimi yar senden dönmezem", "Toprağımı savursalar,"})
                y.ekle(BlokTuru::Siir, QString::fromUtf8(z));
            const EkranSayfasi s = Dizgici(a).diz(y.bolum(), Bicim::Pirlanta).first();
            QCOMPARE(s.parcalar.size(), 3);
            for (int i = 1; i < 3; ++i)
                QCOMPARE(s.parcalar[i].sinir().top(), s.parcalar[i - 1].sinir().bottom());
            QCOMPARE(cizgiler(s), (QList<QRectF>{QRectF(0, s.parcalar[0].sinir().top(), 2, 3 * 19 * 1.85)}));
        }
        {
            YapayBolum y;
            const QStringList kita{QStringLiteral("Ezelden hudbînim elifi bâya"), QStringLiteral("Hak kulun emeğin vermesin zâya")};
            y.kita(BlokTuru::Siir, kita);
            y.kita(BlokTuru::Siir, kita);
            y.ekle(BlokTuru::Siir, QStringLiteral("(Hayalî)"));   // kıtanın altındaki tek satır ona yapışıktır
            y.ekle(BlokTuru::Imza, QStringLiteral("Nesimî"));
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Düz yazı."));
            const EkranSayfasi s = Dizgici(a).diz(y.bolum(), Bicim::Pirlanta).first();
            QCOMPARE(s.parcalar.size(), 5);
            QCOMPARE(s.parcalar[0].satirSayisi, 2);   // SatirSonu yeni satır
            for (int k = 0; k < 2; ++k)
                QCOMPARE(s.parcalar[0].duzen->lineAt(k).x(), 26.0);
            QCOMPARE(s.parcalar[1].sinir().top() - s.parcalar[0].sinir().bottom(), 24.0);
            QCOMPARE(s.parcalar[2].sinir().top(), s.parcalar[1].sinir().bottom());
            // Şiirin hemen altındaki imza: sola, dik, 14/20, 4 px aşağıda, çizginin yanında.
            const SatirParcasi& imza = s.parcalar[3];
            QCOMPARE(imza.sinir().top() - s.parcalar[2].sinir().bottom(), 4.0);
            QCOMPARE(yatayHiza(*imza.duzen), int(Qt::AlignLeft));
            QVERIFY(!imza.duzen->font().italic());
            QCOMPARE(imza.duzen->font().pixelSize(), 14);
            QCOMPARE(imza.duzen->lineAt(0).x(), 26.0);
            QCOMPARE(s.parcalar[4].sinir().top() - imza.sinir().bottom(), 24.0);
            const QList<QRectF> c = cizgiler(s);
            QCOMPARE(c.size(), 2);
            QCOMPARE(c[0], s.parcalar[0].sinir() & QRectF(0, 0, 2, 1e6));
            QCOMPARE(c[1], QRectF(QPointF(0, s.parcalar[1].sinir().top()), QPointF(2, imza.sinir().bottom())));
        }
        {
            // Çift sayfada yapraklara bölünen şiirin çizgisi her yaprakta kendi satırlarını kaplar.
            YapayBolum y;
            for (int i = 0; i < 30; ++i)
                y.ekle(BlokTuru::Siir, QStringLiteral("Dize %1").arg(i));
            DizgiAyarlari cift = loraAyarlari(486);
            cift.kaydirmali = false;
            cift.ciftSayfa = true;
            cift.kutu.setHeight(520);
            const QList<EkranSayfasi> s = Dizgici(cift).diz(y.bolum(), Bicim::Pirlanta);
            QVERIFY(s.size() > 1);
            for (const EkranSayfasi& e : s) {
                const QList<QRectF> c = cizgiler(e);
                QCOMPARE(c.size(), 1);
                QCOMPARE(c[0].top(), e.parcalar.first().sinir().top());
                QCOMPARE(c[0].bottom(), e.parcalar.last().sinir().bottom());
                QVERIFY(c[0].bottom() <= 520.01);
            }
        }
    }

    // Bölüm başlığı (P12): etiket, başlık, 64×2 çizgi.
    void bolum_basligi()
    {
        const SayfaRenkleri r = loraAyarlari().renk;
        const auto denetle = [&](const EkranSayfasi& s, const QString& etiket, const QTextLayout& baslik, qreal baslikUst, int satirlar,
                                 qreal metinUst, int boy) {
            const EkMetin& e = s.ekMetinler.first();
            QCOMPARE(e.duzen->text(), etiket);
            QCOMPARE(e.konum, QPointF(0, 0));
            QCOMPARE(e.duzen->font().family(), QStringLiteral("Plus Jakarta Sans"));
            QCOMPARE(e.duzen->font().pixelSize(), 11);
            QCOMPARE(int(e.duzen->font().weight()), 700);
            QVERIFY(qAbs(e.duzen->font().letterSpacing() - 1.76) <= 1.0 / 64);
            QCOMPARE(konumdakiRenk(*e.duzen, 0, r.yazi), r.vurgu);
            QCOMPARE(baslik.font().family(), QStringLiteral("Lora"));
            QCOMPARE(baslik.font().pixelSize(), boy);
            QCOMPARE(int(baslik.font().weight()), 500);
            QVERIFY(qAbs(baslik.font().letterSpacing() + 0.02 * boy) <= 1.0 / 64);
            QCOMPARE(yatayHiza(baslik), int(Qt::AlignLeft));
            QCOMPARE(konumdakiRenk(baslik, 0, r.yazi), r.murekkep);
            QCOMPARE(baslik.lineCount(), satirlar);
            QCOMPARE(baslikUst, 34.0);
            QCOMPARE(s.susler.first().tur, SusKutusu::BaslikCizgisi);
            QCOMPARE(s.susler.first().kutu, QRectF(0, 34 + satirlar * 1.1 * boy + 24, 64, 2));
            QCOMPARE(metinUst, 34 + satirlar * 1.1 * boy + 24 + 2 + 44);
        };
        {
            // Pırlanta: derinlik 0 bloğu başlığın kendisi.
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, QStringLiteral("Önsöz"), Hiza::Orta, 0);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Kur’ân-ı Kerim öyle bir kitaptır ki…"));
            Bolum b = y.bolum(QStringLiteral("Önsöz"), 1);
            b.sayfalar << Sayfa{2, {Blok(y.bloklar[1])}, {}};
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, Bicim::Pirlanta);
            QCOMPARE(s[0].ekMetinler.size(), 1);
            denetle(s[0], QStringLiteral("2. BÖLÜM"), *s[0].parcalar[0].duzen, s[0].parcalar[0].sinir().top(), 1, s[0].parcalar[1].sinir().top(), 40);
            QCOMPARE(s[0].hamBas, 0);
            QVERIFY(s[0].bolumBasi && !s[1].bolumBasi);
            QVERIFY(s[1].ekMetinler.isEmpty() && s[1].susler.isEmpty());   // yalnız bölümün ilk ekran sayfasında
            // Dar kutuda 30 px.
            const EkranSayfasi dar = Dizgici(loraAyarlari(400)).diz(b, Bicim::Pirlanta).first();
            denetle(dar, QStringLiteral("2. BÖLÜM"), *dar.parcalar[0].duzen, dar.parcalar[0].sinir().top(), 1, dar.parcalar[1].sinir().top(), 30);
        }
        {
            // Risale: ilk blok bölüm adıysa (katlanmış, dipnot işareti sayılmaz) o blok.
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, {y.m.parca(QStringLiteral("YİRMİ ÜÇÜNCÜ SÖZ")), y.m.parca(QStringLiteral("[1]"), ParcaTuru::DipnotIsareti)}, Hiza::Orta, 1);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("İMANIN binler mehâsininden"));
            const EkranSayfasi s = Dizgici(loraAyarlari()).diz(y.bolum(QStringLiteral("Yirmi Üçüncü Söz"), 22), Bicim::Risale).first();
            QCOMPARE(s.ekMetinler.size(), 1);
            denetle(s, QStringLiteral("23. BÖLÜM"), *s.parcalar[0].duzen, s.parcalar[0].sinir().top(), 1, s.parcalar[1].sinir().top(), 40);
        }
        {
            // Eşleşmezse başlık ofsetsiz yazı, metindeki başlık olduğu gibi (1.2 P).
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, QStringLiteral("Asâ-yı Mûsâ'dan"), Hiza::Orta, 1);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Denizli Hapsinin"));
            const EkranSayfasi s = Dizgici(loraAyarlari()).diz(y.bolum(QStringLiteral("Birinci Kısım")), Bicim::Risale).first();
            QCOMPARE(s.ekMetinler.size(), 2);
            denetle(s, QStringLiteral("1. BÖLÜM"), *s.ekMetinler[1].duzen, s.ekMetinler[1].konum.y(), 1, s.parcalar[0].sinir().top(), 40);
            QCOMPARE(s.ekMetinler[1].duzen->text(), QStringLiteral("Birinci Kısım"));
            QCOMPARE(s.parcalar[0].duzen->font().pixelSize(), 23);
        }
        {
            // Gerçek kitap: her bölümün yalnız ilk ekran sayfasında; uzun başlık çok satır; çift sayfada bölünmez.
            DizgiAyarlari cift = loraAyarlari(486);
            cift.kaydirmali = false;
            cift.ciftSayfa = true;
            cift.kutu.setHeight(520);
            const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 22);
            const QList<EkranSayfasi> s = Dizgici(cift).diz(b, Bicim::Risale);
            QCOMPARE(s[0].ekMetinler.first().duzen->text(), QStringLiteral("23. BÖLÜM"));
            QVERIFY(s[0].parcalar.size() > 1);
            QVERIFY(s[0].bolumBasi);
            int dipnotlu = 0;
            for (qsizetype i = 1; i < s.size(); ++i) {
                QVERIFY(!s[i].bolumBasi);   // "Dipnotlar" yazısı sayfayı bölüm başı yapmaz
                dipnotlu += dipnotlarBasligi(s[i]);
                for (const SusKutusu& c : s[i].susler)
                    QCOMPARE(c.tur, SusKutusu::DipnotCizgisi);
            }
            QVERIFY(dipnotlu > 0);
        }
        {
            // Dua, Arapça kitap ve tesbihatta bölüm başlığı eklenmez.
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Metin"));
            for (const Bicim b : {Bicim::Dua, Bicim::ArapcaKitap, Bicim::Tesbihat}) {
                const EkranSayfasi s = Dizgici(loraAyarlari()).diz(y.bolum(), b).first();
                QVERIFY(s.ekMetinler.isEmpty() && s.susler.isEmpty());
            }
        }
    }

    // Eklenen kitaplar (K16) yeni biçimde: Risale'nin aralıkları, Arapça ve eğik vurgu kırmızı, bölüm başlığı ve çizgisi;
    // "N. BÖLÜM" etiketi yok (kapak, önsöz yanlış numaralanırdı).
    void kitaplarim_bicimi()
    {
        const DizgiAyarlari a = loraAyarlari();
        const SayfaRenkleri& r = a.renk;
        {
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, QStringLiteral("ÖNSÖZ"), Hiza::Orta, 1);
            Parca egik = y.m.parca(QStringLiteral("vurgu"));
            egik.egik = true;
            Parca kalin = y.m.parca(QStringLiteral(" kalın "));
            kalin.kalin = true;
            y.ekle(BlokTuru::Paragraf, {egik, kalin, y.m.parca(QStringLiteral("الصبر"), ParcaTuru::Arapca)});
            y.ekle(BlokTuru::Paragraf, QStringLiteral("İkinci paragraf."));
            y.ekle(BlokTuru::Arapca, {y.m.parca(QStringLiteral("بسم الله"), ParcaTuru::Arapca)}, Hiza::Orta);
            y.ekle(BlokTuru::Baslik, QStringLiteral("Ara başlık"), Hiza::Orta, 2);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Son."));
            const Bolum b = y.bolum(QStringLiteral("Önsöz"), 3);
            const EkranSayfasi s = Dizgici(a).diz(b, Bicim::Kitaplarim).first();
            const EkranSayfasi risale = Dizgici(a).diz(b, Bicim::Risale).first();
            // Etiket yok: başlık sayfanın en üstünde; çizgisi ve altındaki boşluk Risale'deki gibi.
            QVERIFY(s.ekMetinler.isEmpty());
            QCOMPARE(s.parcalar[0].sinir().top(), 0.0);
            QCOMPARE(s.parcalar[0].duzen->font().pixelSize(), 40);
            QCOMPARE(konumdakiRenk(*s.parcalar[0].duzen, 0, r.yazi), r.murekkep);
            QCOMPARE(s.susler.size(), 1);
            QCOMPARE(s.susler[0].tur, SusKutusu::BaslikCizgisi);
            QCOMPARE(s.susler[0].kutu, QRectF(0, 44 + 24, 64, 2));
            // Renkler.
            const QTextLayout& p = *s.parcalar[1].duzen;
            QCOMPARE(konumdakiRenk(p, 0, r.yazi), r.vurgulu);
            QCOMPARE(konumdakiRenk(p, int(p.text().indexOf(QStringLiteral("kalın"))), r.yazi), r.yazi);
            QCOMPARE(konumdakiRenk(p, int(p.text().indexOf(QStringLiteral("الصبر"))), r.yazi), r.vurgulu);
            QCOMPARE(konumdakiRenk(*s.parcalar[3].duzen, 0, r.yazi), r.vurgulu);
            // Geri kalan her şey Risale'deki yerinde (etiketin 34 pikseli dışında).
            QCOMPARE(s.parcalar.size(), risale.parcalar.size());
            for (qsizetype i = 0; i < s.parcalar.size(); ++i) {
                QCOMPARE(s.parcalar[i].sinir().top(), risale.parcalar[i].sinir().top() - 34);
                QCOMPARE(s.parcalar[i].sinir().height(), risale.parcalar[i].sinir().height());
                QCOMPARE(s.parcalar[i].duzen->font(), risale.parcalar[i].duzen->font());
            }
        }
        {
            // Bölüm adı metinde yoksa (düz metnin "Bölüm 1"i) ofsetsiz başlık; etiket yine yok.
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Metin."));
            const EkranSayfasi s = Dizgici(a).diz(y.bolum(QStringLiteral("Bölüm 1")), Bicim::Kitaplarim).first();
            QCOMPARE(s.ekMetinler.size(), 1);
            QCOMPARE(s.ekMetinler[0].duzen->text(), QStringLiteral("Bölüm 1"));
            QCOMPARE(s.ekMetinler[0].konum, QPointF(0, 0));
            QCOMPARE(s.ekMetinler[0].duzen->font().pixelSize(), 40);
            QCOMPARE(s.susler.size(), 1);
            QCOMPARE(s.parcalar[0].sinir().top(), 44.0 + 24 + 2 + 44);
            QCOMPARE(s.hamBas, 0);
        }
    }

    // K17: çoğu Arapça olan eklenen kitapta Arapça gövde yazısıdır, kırmızı yok (eğikte de); ölçüler ve yerler karışık
    // kitaptakiyle aynı.
    void kitaplarim_arapca_agirlikli()
    {
        const DizgiAyarlari a = loraAyarlari();
        const SayfaRenkleri& r = a.renk;
        YapayBolum y;
        y.ekle(BlokTuru::Baslik, {y.m.parca(QStringLiteral("باب الصبر"), ParcaTuru::Arapca)}, Hiza::Orta, 2);
        Parca egik = y.m.parca(QStringLiteral("açıklama "));
        egik.egik = true;
        y.ekle(BlokTuru::Paragraf, {egik, y.m.parca(QStringLiteral("الصبر"), ParcaTuru::Arapca)});
        y.ekle(BlokTuru::Arapca, {y.m.parca(QStringLiteral("بسم الله الرحمن الرحيم"), ParcaTuru::Arapca)});
        Bolum b = y.bolum(QStringLiteral("Bölüm 1"));
        const EkranSayfasi karisik = Dizgici(a).diz(b, Bicim::Kitaplarim).first();
        b.arapcaAgirlikli = true;
        const EkranSayfasi s = Dizgici(a).diz(b, Bicim::Kitaplarim).first();
        QCOMPARE(s.parcalar.size(), karisik.parcalar.size());
        bool kirmizi = false;
        for (qsizetype i = 0; i < s.parcalar.size(); ++i) {
            const QTextLayout& d = *s.parcalar[i].duzen;
            for (int j = 0; j < d.text().size(); ++j) {
                QCOMPARE(konumdakiRenk(d, j, r.yazi), r.yazi);
                kirmizi = kirmizi || konumdakiRenk(*karisik.parcalar[i].duzen, j, r.yazi) == r.vurgulu;
            }
            QCOMPARE(s.parcalar[i].sinir(), karisik.parcalar[i].sinir());
            QCOMPARE(d.font(), karisik.parcalar[i].duzen->font());
        }
        QVERIFY(kirmizi);   // sınamanın kendisi: karışık kitapta kırmızı var
    }

    // Sayfadan uzun bölüm başlığı çift sayfada: satırları ve altındaki çizgi kutudan taşmaz, çizgi son satırının altındadır.
    void uzun_bolum_basligi_cift_sayfada()
    {
        int uzunlar = 0;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Pirlanta)
                continue;
            const QList<BolumBilgisi> bolumler = kulliyat().bolumler(k);
            for (int i = 0; i < bolumler.size(); ++i) {
                if (bolumler[i].baslik.size() <= 250)
                    continue;
                ++uzunlar;
                const Bolum b = kulliyat().bolum(k, i);
                for (int yuk = 300; yuk <= 620; yuk += 10) {
                    DizgiAyarlari a = loraAyarlari(486);
                    a.kaydirmali = false;
                    a.ciftSayfa = true;
                    a.kutu.setHeight(yuk);
                    int cizgi = 0;
                    const QList<EkranSayfasi> s = Dizgici(a).diz(b, k.bicim);
                    for (const EkranSayfasi& e : s) {
                        QCOMPARE(e.bolumBasi, &e == &s.first());
                        for (const SusKutusu& c : e.susler)
                            if (c.tur == SusKutusu::BaslikCizgisi) {
                                ++cizgi;
                                QVERIFY2(c.kutu.bottom() <= yuk + 0.01, qPrintable(QStringLiteral("%1 #%2 %3: %4").arg(k.kimlik).arg(i).arg(yuk).arg(c.kutu.bottom())));
                                bool ustunde = false;
                                for (const SatirParcasi& p : e.parcalar)
                                    ustunde = ustunde || qAbs(p.sinir().bottom() + 24 - c.kutu.top()) < 0.01;
                                QVERIFY(ustunde);
                            }
                    }
                    QCOMPARE(cizgi, 1);
                }
            }
        }
        QVERIFY(uzunlar >= 3);
    }

    // Süslerin ve ek yazıların ofseti yoktur: isabet, satır yerleri ve sayfa ofsetleri yalnız metinden.
    void sus_ofsete_girmez()
    {
        for (const auto& [kimlik, sira] : {std::pair{QStringLiteral("herkul:risale:asa-yi-musa"), 0},      // başlık EkMetin
                                           std::pair{QStringLiteral("herkul:risale:sozler"), 22},         // başlık ilk blok
                                           std::pair{QStringLiteral("herkul:pirlanta:kirik-testi1-kirik-testi-182"), 1}}) {
            const KitapBilgisi k = kitap(kimlik);
            const Bolum b = kulliyat().bolum(k, sira);
            for (const EkranSayfasi& e : Dizgici(loraAyarlari()).diz(b, k.bicim)) {
                for (qsizetype i = 1; i < e.satirYerleri.size(); ++i)
                    QVERIFY(e.satirYerleri[i - 1].ham <= e.satirYerleri[i].ham);
                QCOMPARE(e.satirYerleri.first().ham, e.hamBas);
                QCOMPARE(e.hamUstu(e.hamBas), 0.0);   // sayfa başına gidince bölüm başlığı da görünür
                QCOMPARE(e.ustSatirHami(0), e.hamBas);
                for (const EkMetin& m : e.ekMetinler)
                    for (qreal y = m.konum.y() + 1; y < m.konum.y() + m.duzen->boundingRect().height(); y += 3)
                        for (qreal x = 1; x < 400; x += 7) {
                            const auto ham = e.hamKonum({x, y});
                            QVERIFY2(!ham || (*ham >= e.hamBas && y >= e.satirYerleri.first().ust), qPrintable(kimlik));
                        }
                for (const SusKutusu& c : e.susler)
                    if (c.tur == SusKutusu::BaslikCizgisi)
                        QVERIFY(!e.hamKonum(c.kutu.center()));
                // Bütün sayfanın seçimi yalnız satırları kapsar.
                const QList<QRectF> d = e.araliginDikdortgenleri(e.hamBas, e.hamSon);
                QCOMPARE(d.size(), e.satirYerleri.size());
            }
        }
    }

    // Bloğun sonundaki satır sonu çizilmez; içindekiler korunur.
    void sondaki_satir_sonu_cizilmez()
    {
        for (const BlokTuru tur : {BlokTuru::Paragraf, BlokTuru::Siir}) {
            YapayBolum y;
            y.ekle(tur, {y.m.parca(QStringLiteral("a"))});
            y.ekle(tur, {y.m.parca(QStringLiteral("a")), y.m.satirSonu()});
            y.ekle(tur, {y.m.parca(QStringLiteral("a")), y.m.satirSonu(), y.m.parca(QStringLiteral(" \n")), y.m.satirSonu()});
            y.ekle(tur, {y.m.parca(QStringLiteral("a")), y.m.satirSonu(), y.m.satirSonu(), y.m.parca(QStringLiteral("b")), y.m.satirSonu()});
            const EkranSayfasi s = Dizgici(loraAyarlari()).diz(y.bolum(), Bicim::Pirlanta).first();
            QCOMPARE(s.parcalar.size(), 4);
            QCOMPARE(s.parcalar[1].sinir().height(), s.parcalar[0].sinir().height());
            QCOMPARE(s.parcalar[2].sinir().height(), s.parcalar[0].sinir().height());
            QCOMPARE(s.parcalar[3].satirSayisi, 3);
            QCOMPARE(s.hamSon, y.m.metin().size());
        }
    }

    // Terkip eki (-i, -ı, -u, -ü, -yı…) tek başına alt satıra düşmez; metin ve ofsetler değişmez.
    void terkip_eki_bolunmez()
    {
        YapayBolum y;
        const QString cumle = QStringLiteral("İnsan, nur-u iman ile âlâ-yı illiyyîne çıkar; zulmet-i küfür ile esfel-i sâfilîne düşer, Sâni-i Zülcelâline "
                                             "nisbet, san'at-ı İlâhiye ve nukuş-u esmâ-i Rabbâniye itibarıyla kıymet alır, Cenâb-ı Hakk’ın lütf-ü keremi "
                                             "ve mâ-yi hayat el-Hakk ile yirmi-otuz sene; kat'-ı nazar, şer’-i şerif, nev'-i insan ve cüz’-ü ihtiyarî.");
        y.ekle(BlokTuru::Paragraf, cumle);
        y.ekle(BlokTuru::Siir, cumle);
        y.ekle(BlokTuru::Baslik, cumle, Hiza::Orta, 2);
        const Bolum b = y.bolum();
        static const QRegularExpression ek(QStringLiteral("^[\\x{00AD}\\x{2060}]*y?[iıuü](?![\\p{L}])"),
                                           QRegularExpression::UseUnicodePropertiesOption);
        int tireSonu = 0;
        for (const bool heceli : {true, false}) {
            for (int g = 180; g <= 700; g += 7) {
                DizgiAyarlari a = loraAyarlari(g);
                a.heceleme = heceli;
                const EkranSayfasi s = Dizgici(a).diz(b, Bicim::Risale).first();
                for (const SatirParcasi& p : s.parcalar) {
                    const QString t = p.duzen->text();
                    for (int k = 0; k < p.duzen->lineCount(); ++k) {
                        const QTextLine l = p.duzen->lineAt(k);
                        const QString yazi = t.mid(l.textStart(), l.textLength());
                        QVERIFY2(k == 0 || !ek.match(yazi).hasMatch(), qPrintable(QStringLiteral("%1: %2").arg(g).arg(yazi)));
                        tireSonu += yazi.endsWith(u'-');   // öteki tirelerden sonra bölünebilir
                        for (int i = l.textStart(); i + 1 < l.textStart() + l.textLength(); ++i)
                            if (t[i] == QChar(sozcukBaglayici))
                                QVERIFY(qAbs(l.cursorToX(i + 1) - l.cursorToX(i)) < 0.01);
                    }
                    // Görünmezler atılınca metin aynıdır; ofsetler azalmaz ve her görünür karakter kendi ofsetindedir.
                    QCOMPARE(dizgiIsaretleriSil(t), cumle);
                    for (int i = 0; i < t.size(); ++i) {
                        QVERIFY(p.bilgi->ofsetler[i] <= p.bilgi->ofsetler[i + 1]);
                        if (t[i].category() != QChar::Other_Format)
                            QCOMPARE(t[i], b.metin[p.bilgi->ofsetler[i]]);
                    }
                    // Bağlayıcının (yazıda glifi yok) yerine görünür bir glif gelmez. Satır sonundaki hece tiresi ayrı:
                    // Lora'da U+00AD olmadığından tireyi yedek yazı çizer.
                    for (int k = 0; k < p.duzen->lineCount(); ++k) {
                        const QTextLine l = p.duzen->lineAt(k);
                        if (t[l.textStart() + l.textLength() - 1] == QChar(yumusakTire))
                            continue;
                        for (const QGlyphRun& gr : l.glyphRuns())
                            for (const quint32 gl : gr.glyphIndexes())
                                QVERIFY(gr.rawFont().familyName() == QStringLiteral("Lora") || gr.rawFont().boundingRect(gl).isEmpty());
                    }
                }
            }
        }
        QVERIFY(tireSonu > 0);
        // Kesme işaretiyle süren sözcük ek değildir: "Hakkı'l-İ'câz" ek sayılıp bağlanmaz, "kat'-ı" bağlanır.
        YapayBolum z;
        z.ekle(BlokTuru::Paragraf, QStringLiteral("İşârâtü'l-İ'câz ve kat'-ı"));
        QString t = Dizgici(loraAyarlari()).diz(z.bolum(), Bicim::Risale).first().parcalar.first().duzen->text();
        t.remove(QChar(yumusakTire));
        QCOMPARE(t, QStringLiteral("İşârâtü'l-İ'câz ve kat'-\u2060ı"));
    }

    // Alt alta iki Arapça satırda harekeler birbirine değmez (Sözler s. 417: "تَقْوِيمٍ"in tenvini ile alt satırın şeddesi).
    void arapca_satirlarin_harekeleri_degmez()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 22);
        const int ham = int(b.metin.indexOf(QStringLiteral("تَقْوِيمٍ")));
        QVERIFY(ham > 0);
        int denenen = 0;
        for (const qreal punto : {15.0, 19.0, 20.0, 27.0}) {
            for (int g = 400; g <= 780; g += 20) {
                DizgiAyarlari a = loraAyarlari(g);
                a.punto = punto;
                const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Risale);
                const SatirParcasi* p = parcaBul(s.first(), ham);
                QVERIFY(p);
                for (int k = 1; k < p->duzen->lineCount(); ++k) {
                    const qreal ust = murekkepKutusu(p->duzen->lineAt(k - 1)).bottom(), alt = murekkepKutusu(p->duzen->lineAt(k)).top();
                    // Kutular tam piksele yuvarlanır: ortak kenar değme değildir (Qt 6.8 satırı 1/64 px yukarı koyar; çizgiler 1,25 px ayrı).
                    QVERIFY2(ust <= alt, qPrintable(QStringLiteral("%1 px, %2: %3 > %4").arg(punto).arg(g).arg(ust).arg(alt)));
                    ++denenen;
                }
            }
        }
        QVERIFY(denenen > 20);
    }

    // P15: tümü Arapça kitaplarda (Arapça kitap, dua, tesbihat) yazı ölçüsü eskisi gibi, satır aralığı harekeler alttaki
    // satıra değmeyecek kadardır (1.8 boy; 1.5'te 19 160 satır çiftinin 3 254'ünde glif kutuları kesişiyordu).
    void arapca_kitaplarda_harekeler_degmez()
    {
        KELAM_YAVAS();
        int cift = 0, kutusuDegen = 0;
        QStringList degenler;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim == Bicim::Risale || k.bicim == Bicim::Pirlanta)
                continue;
            for (int i = 0; i < int(kulliyat().bolumler(k).size()); ++i) {
                for (const EkranSayfasi& e : Dizgici(loraAyarlari()).diz(kulliyat().bolum(k, i), k.bicim)) {
                    for (const SatirParcasi& p : e.parcalar) {
                        const QString t = p.duzen->text();
                        for (int s = p.ilkSatir + 1; s < p.ilkSatir + p.satirSayisi; ++s) {
                            const QTextLine ust = p.duzen->lineAt(s - 1), alt = p.duzen->lineAt(s);
                            if (!arapcaDeseni().match(t.mid(ust.textStart(), ust.textLength() + alt.textLength())).hasMatch())
                                continue;
                            ++cift;
                            bool kutuDegen = false;
                            if (glifleriDegiyor(ust, alt, &kutuDegen))
                                degenler << QStringLiteral("%1 #%2 @%3: %4").arg(k.kimlik).arg(i).arg(p.bilgi->ofsetler[alt.textStart()]).arg(t.mid(alt.textStart(), 40));
                            kutusuDegen += kutuDegen;
                        }
                    }
                }
            }
        }
        qInfo("%d Arapçalı satır çifti; %d çiftte glif kutuları, %d çiftte glifler kesişiyor", cift, kutusuDegen, int(degenler.size()));
        QVERIFY(cift > 15000);
        // Bir yerde (Yakaran Gönüller 413: "عِلْمٍ"in tenvini alttaki "اللّٰهُمَّ"ın hemzesine) kalem ucu kadar değme kalır.
        QVERIFY2(degenler.size() <= 1, qPrintable(degenler.join(u'\n')));
    }

    // Risale: sayfa altı listesi — metinden 24 px sonra tam genişlik 1 px çizgi, 16, "Dipnotlar", 8, öğeler (14/20, %80).
    // Numara metinde yoktur: ofsetsiz yazıdır, ilk satır onun 5 px sağından başlar.
    void dipnotlar_sayfa_sonunda()
    {
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        const DizgiAyarlari a = loraAyarlari();
        int denenen = 0;
        for (int i = 0; i < 12; ++i) {
            const Bolum b = kulliyat().bolum(sozler, i);
            for (const EkranSayfasi& e : Dizgici(a).diz(b, Bicim::Risale)) {
                const Sayfa& sayfa = b.sayfalar[e.basiliSira];
                const QList<QRectF> cizgiler = dipnotCizgileri(e);
                QCOMPARE(cizgiler.size(), sayfa.dipnotlar.isEmpty() ? 0 : 1);
                QCOMPARE(dipnotlarBasligi(e), int(cizgiler.size()));
                if (cizgiler.isEmpty())
                    continue;
                ++denenen;
                const QRectF cizgi = cizgiler.first();
                QCOMPARE(cizgi.left(), 0.0);
                QCOMPARE(cizgi.size(), QSizeF(660, 1));
                const int dipnotBas = sayfa.dipnotlar.first().bas();
                qreal metinAlt = 0;
                QList<const SatirParcasi*> ogeler;
                for (const SatirParcasi& p : e.parcalar) {
                    if (p.hamBas() >= dipnotBas)
                        ogeler << &p;
                    else
                        metinAlt = p.sinir().bottom();
                }
                QCOMPARE(ogeler.size(), sayfa.dipnotlar.size());
                QCOMPARE(cizgi.top(), metinAlt + 24);
                const EkMetin& baslik = *std::find_if(e.ekMetinler.cbegin(), e.ekMetinler.cend(),
                                                      [](const EkMetin& m) { return m.duzen->text() == QStringLiteral("Dipnotlar"); });
                QCOMPARE(baslik.konum, QPointF(0, cizgi.bottom() + 16));
                QCOMPARE(baslik.duzen->font().pixelSize(), 14);
                QCOMPARE(int(baslik.duzen->font().weight()), 700);
                QCOMPARE(baslik.duzen->font().family(), QStringLiteral("Lora"));
                QCOMPARE(konumdakiRenk(*baslik.duzen, 0, a.renk.yazi), saydam(a.renk.yazi, .6));
                QCOMPARE(ogeler.first()->sinir().top(), baslik.konum.y() + 20 + 8);
                for (qsizetype n = 0; n < ogeler.size(); ++n) {
                    const SatirParcasi& p = *ogeler[n];
                    if (n > 0)
                        QCOMPARE(p.sinir().top(), ogeler[n - 1]->sinir().bottom() + 8);
                    QCOMPARE(p.duzen->font().pixelSize(), 14);
                    QCOMPARE(yatayHiza(*p.duzen), int(Qt::AlignJustify));
                    // Numara: sayfadaki işaretin sayısı (yoksa sıra), 700, vurgu, ilk satırın taban çizgisinde.
                    QStringList gosteren;
                    for (const Blok& bl : sayfa.bloklar)
                        for (const Parca& pr : bl.parcalar)
                            if (pr.tur == ParcaTuru::DipnotIsareti && pr.hedef == sayfa.dipnotlar[n].kimlik)
                                gosteren << pr.metin.mid(1, pr.metin.size() - 2);
                    const EkMetin* numara = nullptr;
                    for (const EkMetin& m : e.ekMetinler)
                        if (&m != &baslik && m.konum.y() >= p.sinir().top() - 0.01 && m.konum.y() < p.sinir().top() + p.bilgi->satirlar.first().height())
                            numara = &m;
                    QVERIFY(numara);
                    QCOMPARE(numara->duzen->text(), gosteren.value(0, QString::number(n + 1)));
                    QCOMPARE(int(numara->duzen->font().weight()), 700);
                    QCOMPARE(numara->duzen->font().pixelSize(), 14);
                    QCOMPARE(konumdakiRenk(*numara->duzen, 0, {}), a.renk.vurgu);
                    const QTextLine ilk = p.duzen->lineAt(0), no = numara->duzen->lineAt(0);
                    QCOMPARE(numara->konum.x() + no.x(), 4.0);
                    QVERIFY(qAbs(p.konum.y() + ilk.y() + ilk.ascent() - numara->konum.y() - no.y() - no.ascent()) < 0.02);
                    QVERIFY(qAbs(ilk.x() - (4 + no.naturalTextWidth() + 5)) < 0.02);
                    QVERIFY(qAbs(ilk.x() + ilk.width() - 656) < 0.02);
                    if (p.duzen->lineCount() > 1) {
                        QCOMPARE(p.duzen->lineAt(1).x(), 4.0);
                        QCOMPARE(p.duzen->lineAt(1).width(), 652.0);
                    }
                    // Satır 20 px, Arapçalıysa 1.8 × 18; metin %80, Arapçası 18 px ve vurgulu.
                    for (int k = 0; k < p.duzen->lineCount(); ++k) {
                        const QTextLine l = p.duzen->lineAt(k);
                        const bool ar = arapcaDeseni().match(p.duzen->text().mid(l.textStart(), l.textLength())).hasMatch();
                        QCOMPARE(p.bilgi->satirlar[k].height(), ar ? 1.8 * 18 : 20.0);
                    }
                    for (int g = 0; g < p.duzen->text().size(); ++g) {
                        const bool ar = arapcaKarakteri(p.duzen->text()[g]);
                        if (ar)
                            QCOMPARE(konumdakiYazi(*p.duzen, g).pixelSize(), 18);
                        if (ar || konumdakiYazi(*p.duzen, g).family() == QStringLiteral("Lora"))
                            QCOMPARE(konumdakiRenk(*p.duzen, g, a.renk.yazi), saydam(ar || konumdakiYazi(*p.duzen, g).italic() ? a.renk.vurgulu : a.renk.yazi, .8));
                    }
                    QCOMPARE(dizilenMetin({e}, sayfa.dipnotlar[n].bas(), sayfa.dipnotlar[n].son()).remove(u' ').size() > 0, true);
                }
                const QStringList h = isaretHatalari(e, b.metin);
                QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
            }
        }
        QVERIFY2(denenen > 20, qPrintable(QString::number(denenen)));
    }

    // Pırlanta'da dipnotlar basılı sayfanın sonundaki bloklardır; numara metnin kendisidir (ikincisi eklenmez). Her not bir
    // kez, kendi sayfasının metninin altında; yalnız dipnot taşıyan basılı sayfa da görünür.
    void pirlanta_dipnotlari_listede()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:asrin-getirdigi-tereddutler1-144"));
        const DizgiAyarlari a = loraAyarlari();
        int notlar = 0, numaralar = 0, devamlar = 0, yalnizDipnot = 0;
        for (int i = 0; i < int(kulliyat().bolumler(k).size()); ++i) {
            const Bolum b = kulliyat().bolum(k, i);
            const QList<EkranSayfasi> s = Dizgici(a).diz(b, k.bicim);
            for (int si = 0; si < b.sayfalar.size(); ++si) {
                const QList<Blok> liste = listeBloklari(b.sayfalar[si]);
                if (liste.isEmpty())
                    continue;
                const auto e = std::find_if(s.cbegin(), s.cend(), [si](const EkranSayfasi& x) { return x.basiliSira == si; });
                QVERIFY(e != s.cend());
                yalnizDipnot += liste.size() == b.sayfalar[si].bloklar.size();
                // Sayfanın işaretlerinin başka sayfadaki notları ayrı bir listede, asıl notlardan sonra (Karar O10).
                const int kopyaListesi = notKopyalari(*e).isEmpty() ? 0 : 1;
                QCOMPARE(dipnotCizgileri(*e).size(), 1 + kopyaListesi);
                QCOMPARE(dipnotlarBasligi(*e), 1 + kopyaListesi);
                const qsizetype ekler = e->ekMetinler.size() - notKopyalari(*e).size() - kopyaListesi;
                QCOMPARE(ekler, 1 + (e->bolumBasi ? 1 + (ekler > 2) : 0));   // not numarası eklenmez
                const qreal cizgi = dipnotCizgileri(*e).first().top();
                for (const SatirParcasi& p : e->parcalar)
                    QCOMPARE(p.sinir().top() > cizgi, p.hamBas() >= liste.first().bas());
                for (const Blok& d : liste) {
                    ++notlar;
                    QCOMPARE(dizilenMetin(s, d.bas(), d.son()).remove(u' '), blokMetni(d).remove(u' '));
                    const SatirParcasi* p = parcaBul(*e, ilkGorunen(d, b.metin));
                    QVERIFY(p);
                    QCOMPARE(p->ilkSatir, 0);
                    QCOMPARE(p->duzen->font().pixelSize(), 14);
                    const bool numarali = std::any_of(d.parcalar.cbegin(), d.parcalar.cend(), [](const Parca& x) { return x.numara; });
                    (numarali ? numaralar : devamlar)++;
                    QCOMPARE(p->duzen->lineAt(0).x(), 4.0);   // numara metindedir: girinti yok
                    for (const Parca& x : d.parcalar) {
                        if (!x.numara)
                            continue;
                        for (int ham = x.bas; ham < x.son(); ++ham) {
                            const int g = p->bilgi->gorunen(ham);
                            QCOMPARE(p->duzen->text()[g], b.metin[ham]);
                            QCOMPARE(int(konumdakiYazi(*p->duzen, g).weight()), 700);
                            QCOMPARE(konumdakiYazi(*p->duzen, g).family(), QStringLiteral("Lora"));
                            QCOMPARE(konumdakiRenk(*p->duzen, g, {}), a.renk.vurgu);
                        }
                    }
                    if (!numarali)
                        QVERIFY(int(konumdakiYazi(*p->duzen, 0).weight()) < 700 || d.parcalar.first().kalin);
                }
                const QStringList h = isaretHatalari(*e, b.metin);
                QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
            }
        }
        qInfo("%d not: %d numaralı, %d devam; yalnız dipnotlu %d sayfa", notlar, numaralar, devamlar, yalnizDipnot);
        QVERIFY(notlar > 50 && numaralar > 50);
    }

    // Bağlantılı numara (DipnotIsareti parçası) hap olmaz; ardında boşluk yoksa ("1Kehf") metinle arası 5 px açılır.
    void bitisik_not_numarasi()
    {
        for (const ParcaTuru tur : {ParcaTuru::Metin, ParcaTuru::DipnotIsareti}) {
            for (const bool boslukla : {false, true}) {
                YapayBolum y;
                Parca no = y.m.parca(QStringLiteral("12"), tur, {}, false, false, tur == ParcaTuru::Metin ? QString() : QStringLiteral("geri"));
                no.numara = true;
                y.ekle(BlokTuru::Paragraf, QStringLiteral("Metin."));
                y.ekle(BlokTuru::Dipnot, {no, y.m.parca(boslukla ? QStringLiteral(" Kehf sûresi") : QStringLiteral("Kehf sûresi"))});
                const EkranSayfasi e = Dizgici(loraAyarlari()).diz(y.bolum(), Bicim::Pirlanta).first();
                QVERIFY(e.haplar.isEmpty() && e.etkinler.isEmpty());
                const SatirParcasi& p = e.parcalar[1];
                QCOMPARE(dizgiIsaretleriSil(p.duzen->text()), boslukla ? QStringLiteral("12 Kehf sûresi") : QStringLiteral("12Kehf sûresi"));
                QTextLayout yalin(QStringLiteral("12"), YaziTipleri::govde(GovdeYazisi::Lora, 14, 700));
                QTextOption o;
                o.setUseDesignMetrics(true);
                yalin.setTextOption(o);
                yalin.beginLayout();
                const QTextLine l = yalin.createLine();
                yalin.endLayout();
                const qreal ara = p.duzen->lineAt(0).cursorToX(p.bilgi->gorunen(y.m.metin().indexOf(u'K'))) - 4 - l.naturalTextWidth();
                if (boslukla)
                    QVERIFY2(ara > 2 && ara < 5, qPrintable(QString::number(ara)));
                else
                    QVERIFY2(qAbs(ara - 5) < 0.05, qPrintable(QString::number(ara)));
            }
        }
    }

    // Paragraf içindeki parçalar ağırlığıyla (wght) ve Literata'da optik boyuyla (opsz) şekillenir: genişlik, aynı yazıyla
    // tek başına dizilen sözünkidir (19 px'te opsz 12 ile 19 arası 0,6 piksel, 400 ile 700 arası 7 piksel).
    void parca_ekseni_cizilir()
    {
        const QString soz = QStringLiteral("muvaffakiyetin");
        const auto yalinGenislik = [&soz](const QFont& f) {
            QTextLayout yalin(soz, f);
            QTextOption o;
            o.setUseDesignMetrics(true);
            yalin.setTextOption(o);
            yalin.beginLayout();
            const QTextLine l = yalin.createLine();
            yalin.endLayout();
            return l.cursorToX(int(soz.size()));   // ilerleme; naturalTextWidth eğikte sağ taşmayı da sayar
        };
        for (const GovdeYazisi yazi : {GovdeYazisi::Lora, GovdeYazisi::Literata, GovdeYazisi::HerkulSouven}) {
            for (const int boy : {19, 40}) {
                QList<qreal> genislikler;
                for (const bool kalin : {false, true}) {
                    for (const bool egik : {false, true}) {
                        YapayBolum y;
                        y.ekle(BlokTuru::Paragraf, {y.m.parca(QStringLiteral("Evvelki ")), y.m.parca(soz, ParcaTuru::Metin, {}, kalin, egik),
                                                    y.m.parca(QStringLiteral(" sonraki"))});
                        DizgiAyarlari a = loraAyarlari();
                        a.yazi = yazi;
                        a.punto = boy;
                        a.heceleme = false;
                        const EkranSayfasi e = Dizgici(a).diz(y.bolum(), Bicim::Pirlanta).first();
                        const int bas = int(y.m.metin().indexOf(soz));
                        const int agirlik = kalin ? 700 : yazi == GovdeYazisi::HerkulSouven ? 300 : 400;
                        const QFont tek = YaziTipleri::govde(yazi, boy, agirlik, egik);
                        const qreal beklenen = yalinGenislik(tek);
                        const qreal g = e.araliginDikdortgenleri(bas, bas + int(soz.size())).value(0).width();
                        const QString durum = QStringLiteral("yazı %1 boy %2 kalın %3 eğik %4: %5 ≠ %6")
                                                  .arg(int(yazi)).arg(boy).arg(kalin).arg(egik).arg(g).arg(beklenen);
                        QVERIFY2(qAbs(g - beklenen) < 0.1, qPrintable(durum));
                        // Optik boy ekseni de yerinde: adlı örneklerin opsz 12'si 40 px'te ölçülebilir biçimde başkadır.
                        if (yazi == GovdeYazisi::Literata && boy == 40) {
                            QFont kucuk = tek;
                            kucuk.setVariableAxis(QFont::Tag("opsz"), 12);
                            QVERIFY2(qAbs(yalinGenislik(kucuk) - beklenen) > 1, qPrintable(durum));
                        }
                        genislikler << g;
                    }
                }
                QVERIFY(genislikler[2] > genislikler[0] + 2);   // 700 gerçekten daha geniş
            }
        }
    }

    // `dip-siir` sınıflı 5 blok (Asrın Getirdiği Tereddütler 2): sayfada görünür, dizeleri ayrı satırdadır.
    void dip_siir_notlari_gorunur()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:asrin-getirdigi-tereddutler2-152"));
        QStringList basliklar{QStringLiteral("Me’vâ-yı Nâzenîn"), QStringLiteral("Nûn ve’l-kalem”"), QStringLiteral("Miftâh-ı sûre-i “Kâf”"),
                              QStringLiteral("Hâ-yi Hû” ile âhir"), QStringLiteral("Ey Pâdişâh-ı Fahhâm")};
        for (int i = 0; i < int(kulliyat().bolumler(k).size()); ++i) {
            const Bolum b = kulliyat().bolum(k, i);
            if (!b.metin.contains(basliklar.value(0)))
                continue;
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, k.bicim);
            for (const Sayfa& sayfa : b.sayfalar)
                for (const Blok& d : sayfa.bloklar) {
                    const QString metin = blokMetni(d);
                    const auto it = std::find_if(basliklar.begin(), basliklar.end(), [&](const QString& x) { return metin.contains(x) && metin.size() < 200; });
                    if (it == basliklar.end())
                        continue;
                    QCOMPARE(d.tur, BlokTuru::Dipnot);
                    QCOMPARE(dizilenMetin(s, d.bas(), d.son()).remove(u' '), QString(metin).remove(u' '));
                    const EkranSayfasi& e = s[sayfaBul(s, d.bas())];
                    const SatirParcasi* p = parcaBul(e, ilkGorunen(d, b.metin));
                    QVERIFY(p);
                    QVERIFY(p->satirSayisi >= 2);
                    QVERIFY(p->sinir().top() > dipnotCizgileri(e).value(0).top());
                    basliklar.erase(it);
                }
            break;
        }
        QVERIFY2(basliklar.isEmpty(), qPrintable(basliklar.join(u" | ")));
    }

    // Külliyatın en çok dipnotlu sayfası, çift sayfa kutusunda: liste yapraklara taşar, hiçbir not kaybolmaz, başlık bir kez
    // yazılır ve ilk notun ilk satırıyla aynı yapraktadır. Notlar başka sayfaların altında da gösterilir: başlık "Bölümün
    // dipnotları".
    void cok_dipnotlu_sayfa()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:kalbin-zumrut-tepeleri4-184"));
        const Bolum b = kulliyat().bolum(k, 9);
        int si = 0;
        for (int i = 0; i < b.sayfalar.size(); ++i)
            if (listeBloklari(b.sayfalar[i]).size() > listeBloklari(b.sayfalar[si]).size())
                si = i;
        const QList<Blok> liste = listeBloklari(b.sayfalar[si]);
        QVERIFY2(liste.size() >= 40, qPrintable(QString::number(liste.size())));
        for (const int yuk : {420, 520, 610}) {
            DizgiAyarlari a = loraAyarlari(486);
            a.kaydirmali = false;
            a.ciftSayfa = true;
            a.kutu.setHeight(yuk);
            const QList<EkranSayfasi> s = Dizgici(a).diz(b, k.bicim);
            QList<EkranSayfasi> yapraklar;
            for (const EkranSayfasi& e : s)
                if (e.basiliSira == si)
                    yapraklar << e;
            int listeli = 0, baslik = 0, suren = 0;
            bool listeBasladi = false;
            for (const EkranSayfasi& e : yapraklar) {
                // Liste önceki yaprakta başladıysa bu yaprak "Bölümün dipnotları (sürüyor)" ile açılır.
                if (listeBasladi) {
                    const QString hata = surenListeHatasi(e, 486, BOLUM_NOTLARI_SURUYOR);
                    QVERIFY2(hata.isEmpty(), qPrintable(hata));
                    ++suren;
                } else {
                    QCOMPARE(surenBasligi(e), 0);
                }
                listeBasladi = listeBasladi || dipnotlarBasligi(e) > 0;
                bool notVar = false;
                for (const SatirParcasi& p : e.parcalar) {
                    notVar = notVar || p.hamBas() >= liste.first().bas();
                    QVERIFY(p.sinir().bottom() <= yuk + 0.01);
                }
                listeli += notVar;
                QCOMPARE(dipnotCizgileri(e).size(), dipnotlarBasligi(e) + surenBasligi(e));
                if (baslikSayisi(e, QStringLiteral("Bölümün dipnotları"))) {
                    ++baslik;
                    QVERIFY(e.satirYerleri.last().ham >= liste.first().bas());   // başlığın altında en az bir satır
                    const SatirParcasi* ilk = parcaBul(e, ilkGorunen(liste.first(), b.metin));
                    QVERIFY(ilk && ilk->ilkSatir == 0);
                }
            }
            QVERIFY2(listeli > 1, qPrintable(QString::number(listeli)));
            QCOMPARE(baslik, 1);
            QCOMPARE(suren, listeli - 1);
            for (const Blok& d : liste)
                QCOMPARE(dizilenMetin(yapraklar, d.bas(), d.son()).remove(u' '), blokMetni(d).remove(u' '));
            const QStringList h = ofsetHatalari(s);
            QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
            int onceki = -1;
            for (const EkranSayfasi& e : s) {
                for (const SatirYeri& y : e.satirYerleri) {
                    QVERIFY(y.ham >= onceki);
                    onceki = y.ham;
                }
            }
        }
    }

    // Sayfadan uzun tek not: yapraklara bölünür, sonludur; aynı nota iki işaret: not bir kez, numarası ilk işaretinki.
    void uzun_dipnot_ve_iki_isaret()
    {
        MetinKurucu m;
        Blok metin;
        metin.parcalar << m.parca(QStringLiteral("Bir söz")) << m.parca(QStringLiteral("[7]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("fn1"))
                       << m.parca(QStringLiteral(" ve yine")) << m.parca(QStringLiteral("[8]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("fn1"))
                       << m.parca(QStringLiteral(" bitti."));
        Blok uzun, kisa;
        uzun.tur = kisa.tur = BlokTuru::Dipnot;
        uzun.kimlik = QStringLiteral("fn1");
        kisa.kimlik = QStringLiteral("fn2");
        uzun.parcalar << m.parca(QStringLiteral("Uzun dipnot metni sürer gider. ").repeated(220).trimmed());
        kisa.parcalar << m.parca(QStringLiteral("Kısa not."));
        const Bolum b{0, QStringLiteral("Deneme"), {Sayfa{1, {metin}, {uzun, kisa}}}, m.metin()};
        DizgiAyarlari a = loraAyarlari(486);
        a.kaydirmali = false;
        a.ciftSayfa = true;
        a.kutu.setHeight(520);
        const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Risale);
        QVERIFY(s.size() > 3 && s.size() < 40);
        int baslik = 0;
        QStringList numaralar;
        for (const EkranSayfasi& e : s) {
            baslik += dipnotlarBasligi(e);
            QVERIFY(e.yukseklik <= 520.01);
            for (const EkMetin& x : e.ekMetinler)
                if (QRegularExpression(QStringLiteral("^\\d+$")).match(x.duzen->text()).hasMatch())
                    numaralar << x.duzen->text();
        }
        QCOMPARE(baslik, 1);
        QCOMPARE(numaralar, (QStringList{QStringLiteral("7"), QStringLiteral("2")}));   // ikinci notun işareti yok: sırası
        QCOMPARE(dizilenMetin(s, uzun.bas(), uzun.son()), blokMetni(uzun));
        QCOMPARE(dizilenMetin(s, kisa.bas(), kisa.son()), blokMetni(kisa));
        QCOMPARE(s.first().haplar.size(), 2);
    }

    // P13: ardından metin gelen dipnot yerinde, liste öğesi biçiminde kalır; listeye yalnız sondakiler girer.
    void ortadaki_dipnot_yerinde()
    {
        YapayBolum y;
        y.ekle(BlokTuru::Paragraf, QStringLiteral("Birinci metin."));
        y.ekle(BlokTuru::Dipnot, QStringLiteral("Ortadaki not."));
        y.ekle(BlokTuru::Paragraf, QStringLiteral("İkinci metin."));
        y.ekle(BlokTuru::Dipnot, QStringLiteral("Sondaki not."));
        const EkranSayfasi e = Dizgici(loraAyarlari()).diz(y.bolum(), Bicim::Pirlanta).first();
        QCOMPARE(e.parcalar.size(), 4);
        for (int i = 0; i < 4; ++i)
            QCOMPARE(e.parcalar[i].hamBas(), y.bloklar[i].bas());
        for (const int i : {1, 3}) {
            QCOMPARE(e.parcalar[i].duzen->font().pixelSize(), 14);
            QCOMPARE(e.parcalar[i].duzen->lineAt(0).x(), 4.0);
        }
        QCOMPARE(e.parcalar[1].sinir().top() - e.parcalar[0].sinir().bottom(), 24.0);
        QCOMPARE(e.parcalar[2].sinir().top() - e.parcalar[1].sinir().bottom(), 24.0);
        QCOMPARE(dipnotCizgileri(e).size(), 1);
        QCOMPARE(dipnotCizgileri(e).first().top(), e.parcalar[2].sinir().bottom() + 24);
        QCOMPARE(dipnotlarBasligi(e), 1);
    }

    // Karar O10: Pırlanta'da işaretin notu başka basılı sayfadaysa işaretin sayfasının altına Görev 6'nın listesi gibi ofsetsiz
    // (EkMetin) dizilir; bölüm sonundaki asıl bloklar ofsetleriyle yerinde kalır. Kırık Testi 1, Önsöz: s. 1'in altında tek
    // not, metni hedef blokla aynı; s. 14'te kopya yok, asıl notların başlığı "Bölümün dipnotları".
    void pirlanta_notu_isaretin_sayfasinda()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:kirik-testi1-kirik-testi-182"));
        const Bolum b = kulliyat().bolum(k, 0);
        QCOMPARE(b.baslik, QStringLiteral("Önsöz"));
        QCOMPARE(b.sayfalar.size(), 14);
        const DizgiAyarlari a = loraAyarlari();
        const QList<EkranSayfasi> s = Dizgici(a).diz(b, k.bicim);
        QCOMPARE(s.size(), 14);
        const EkranSayfasi& e = s.first();
        QCOMPARE(e.haplar.size(), 1);
        QCOMPARE(e.haplar.first().yazi->text(), QStringLiteral("1"));
        const auto isaret = std::find_if(e.etkinler.cbegin(), e.etkinler.cend(), [](const EtkinAralik& r) { return r.tur == EtkinAralik::Dipnot; });
        QVERIFY(isaret != e.etkinler.cend());
        const Blok* hedef = hedefBlogu(b, isaret->deger);
        QVERIFY(hedef);
        QCOMPARE(hedef->tur, BlokTuru::Dipnot);
        QCOMPARE(blokSayfasi(b, hedef), 13);
        const QList<const EkMetin*> kopyalar = notKopyalari(e);
        QCOMPARE(kopyalar.size(), 1);
        const EkMetin& n = *kopyalar.first();
        QCOMPARE(ekMetni(n).remove(u' '), blokMetni(*hedef).remove(u' '));
        QVERIFY2(ekMetni(n).startsWith(QStringLiteral("1 Bkz.")), qPrintable(ekMetni(n)));   // numara işaretinki
        QCOMPARE(ekSatirSonu(n), n.duzen->lineCount());
        // Liste: metnin altından 24 px çizgi, 16 px "Dipnotlar", 8 px, not (14 px Lora, numara 700 ve vurgu, metin %80,
        // iki yana, 4 px içeriden).
        const QList<QRectF> cizgiler = dipnotCizgileri(e);
        QCOMPARE(cizgiler.size(), 1);
        QCOMPARE(cizgiler.first(), QRectF(0, e.parcalar.last().sinir().bottom() + 24, 660, 1));
        QCOMPARE(baslikSayisi(e, QStringLiteral("Dipnotlar")), 1);
        const EkMetin& baslik = *std::find_if(e.ekMetinler.cbegin(), e.ekMetinler.cend(),
                                              [](const EkMetin& m) { return m.duzen->text() == QStringLiteral("Dipnotlar"); });
        QCOMPARE(baslik.konum, QPointF(0, cizgiler.first().bottom() + 16));
        QCOMPARE(n.konum, QPointF(0, baslik.konum.y() + 20 + 8));
        QCOMPARE(n.duzen->lineAt(0).x(), 4.0);
        QCOMPARE(n.duzen->font().pixelSize(), 14);
        QCOMPARE(n.duzen->font().family(), QStringLiteral("Lora"));
        QCOMPARE(yatayHiza(*n.duzen), int(Qt::AlignJustify));
        QCOMPARE(int(konumdakiYazi(*n.duzen, 0).weight()), 700);
        QCOMPARE(konumdakiRenk(*n.duzen, 0, {}), a.renk.vurgu);
        const int g = int(n.duzen->text().indexOf(QStringLiteral("Bkz")));
        QCOMPARE(konumdakiRenk(*n.duzen, g, a.renk.yazi), saydam(a.renk.yazi, .8));
        QVERIFY(e.yukseklik + 1 >= ekSatirlari(n).last().bottom());
        // Kopya ofset almaz: ofsetli satırlar listenin üstünde biter.
        QVERIFY(e.satirYerleri.last().alt < cizgiler.first().top());
        // İşaretli her sayfa (1, 2, 6, 8) kendi notunu alır; s. 14'te asıl notlar "Bölümün dipnotları" başlığıyla.
        int kopyali = 0;
        for (const EkranSayfasi& x : s) {
            QCOMPARE(kopyaMetinleri({x}), beklenenKopyalar(b, x.basiliSira));
            kopyali += !notKopyalari(x).isEmpty();
        }
        QCOMPARE(kopyali, 4);
        const EkranSayfasi& son = s.last();
        QCOMPARE(baslikSayisi(son, QStringLiteral("Bölümün dipnotları")), 1);
        QCOMPARE(baslikSayisi(son, QStringLiteral("Dipnotlar")), 0);
        QCOMPARE(dipnotCizgileri(son).size(), 1);
    }

    // Aynı nota iki işaret: not sayfada bir kez. Birden çok paragraflı not bütün paragraflarıyla (devamı sonraki basılı
    // sayfada olsa da). Hedefi bulunmayan işaret ve notu kendi sayfasında olan işaret (son sayfa) kopya vermez. Asıl
    // notların başlığı, biri başka sayfada gösterildiyse "Bölümün dipnotları", değilse "Dipnotlar".
    void ayni_not_bir_kez()
    {
        for (const bool ilkSayfadaIsaret : {true, false}) {
            MetinKurucu m;
            const auto isaret = [&m](const QString& no, const QString& hedef) {
                return m.parca(u'[' + no + u']', ParcaTuru::DipnotIsareti, {}, false, false, hedef);
            };
            const auto blok = [&m](BlokTuru tur, const QList<Parca>& parcalar, const QString& capa = {}) {
                Blok b;
                b.tur = tur;
                b.parcalar = parcalar;
                if (!capa.isEmpty())
                    b.capalar = {capa};
                m.atla(QStringLiteral("\n"));
                return b;
            };
            const auto not_ = [&](const QString& no, const QString& metin, const QString& capa) {
                Parca n = m.parca(no);
                n.numara = true;
                return blok(BlokTuru::Dipnot, {n, m.parca(u' ' + metin)}, capa);
            };
            // s. 2'nin sonunda n1 başlar, s. 3'ün başında sürer (bölünmüş not); s. 3 yalnız not; s. 4'te işaretiyle n3.
            Sayfa s1{1, {}, {}}, s2{2, {}, {}}, s3{3, {}, {}}, s4{4, {}, {}};
            if (ilkSayfadaIsaret)
                s1.bloklar << blok(BlokTuru::Paragraf, {m.parca(QStringLiteral("Birinci sayfa")), isaret(QStringLiteral("1"), QStringLiteral("n1")),
                                                         m.parca(QStringLiteral(" ve yine")), isaret(QStringLiteral("1"), QStringLiteral("n1")),
                                                         m.parca(QStringLiteral(" sonra")), isaret(QStringLiteral("2"), QStringLiteral("n2")),
                                                         m.parca(QStringLiteral(" ve")), isaret(QStringLiteral("9"), QStringLiteral("yok")),
                                                         m.parca(QStringLiteral(" bitti."))});
            else
                s1.bloklar << blok(BlokTuru::Paragraf, {m.parca(QStringLiteral("Birinci sayfa bitti."))});
            s2.bloklar << blok(BlokTuru::Paragraf, {m.parca(QStringLiteral("İkinci sayfa."))})
                       << not_(QStringLiteral("1"), QStringLiteral("Birinci not."), QStringLiteral("n1"));
            s3.bloklar << blok(BlokTuru::Dipnot, {m.parca(QStringLiteral("Birinci notun devamı."))})
                       << not_(QStringLiteral("2"), QStringLiteral("İkinci not."), QStringLiteral("n2"));
            s4.bloklar << blok(BlokTuru::Paragraf, {m.parca(QStringLiteral("Son sayfa")), isaret(QStringLiteral("3"), QStringLiteral("n3")),
                                                     m.parca(QStringLiteral(" bitti."))})
                       << not_(QStringLiteral("3"), QStringLiteral("Üçüncü not."), QStringLiteral("n3"));
            const Bolum b{0, QStringLiteral("Deneme"), {s1, s2, s3, s4}, m.metin()};
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, Bicim::Pirlanta);
            QCOMPARE(s.size(), 4);
            const QString durum = ilkSayfadaIsaret ? QStringLiteral("işaretli") : QStringLiteral("işaretsiz");
            if (ilkSayfadaIsaret) {
                QCOMPARE(s[0].haplar.size(), 4);
                QCOMPARE(kopyaMetinleri({s[0]}), (QStringList{QStringLiteral("1Birincinot."), QStringLiteral("Birincinotundevamı."),
                                                              QStringLiteral("2İkincinot.")}));
                QCOMPARE(baslikSayisi(s[0], QStringLiteral("Dipnotlar")), 1);
            } else {
                QVERIFY(notKopyalari(s[0]).isEmpty());
                QCOMPARE(dipnotlarBasligi(s[0]), 0);
            }
            for (const int i : {1, 2, 3}) {
                QVERIFY2(notKopyalari(s[i]).isEmpty(), qPrintable(durum));
                const bool bolumun = ilkSayfadaIsaret && i < 3;   // n3'ün işareti kendi sayfasında: kopyası yok
                QCOMPARE(baslikSayisi(s[i], QStringLiteral("Bölümün dipnotları")), bolumun ? 1 : 0);
                QCOMPARE(baslikSayisi(s[i], QStringLiteral("Dipnotlar")), bolumun ? 0 : 1);
            }
            QCOMPARE(kopyaMetinleri({s[0]}), beklenenKopyalar(b, 0));
        }
        // Gerçek kitapta da her not sayfasında bir kez.
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:asrin-getirdigi-tereddutler1-144"));
        int kopya = 0;
        for (int i = 0; i < int(kulliyat().bolumler(k).size()); ++i) {
            const Bolum b = kulliyat().bolum(k, i);
            for (const EkranSayfasi& e : Dizgici(loraAyarlari()).diz(b, k.bicim)) {
                const QStringList l = kopyaMetinleri({e});
                QCOMPARE(l, beklenenKopyalar(b, e.basiliSira));
                QCOMPARE(QSet<QString>(l.cbegin(), l.cend()).size(), l.size());
                kopya += int(l.size());
            }
        }
        QVERIFY2(kopya > 50, qPrintable(QString::number(kopya)));
    }

    // Görev 9 (Word): Notice bloğunda birden çok not var; işaretin kopyası yalnız kendi notunu (kendi _ftnN çapasından
    // sonrakine dek) alır. Not 2 sayfa sonunda bölünmüş: kalanı sonraki sayfanın Notice'inin başındadır; kopyada tek
    // paragraf olur (tümcenin ortasında yeni paragraf açılmaz).
    void word_notu_kopyasi_kendi_dilimi()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:bir-icaz-hecelemesi-197"));
        const Bolum b = kulliyat().bolum(k, 0);
        const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, k.bicim);
        QCOMPARE(s.at(1).haplar.size(), 4);
        QCOMPARE(kopyaMetinleri({s.at(1)}),
                 (QStringList{QStringLiteral("1Birİ’câzHecelemesi,s.28."), QStringLiteral("2Birİ’câzHecelemesi,s.27-28."),
                              QStringLiteral("3Birİ’câzHecelemesi,s.29-30."),
                              QStringLiteral("4Birİ’câzHecelemesi,s.31.")}));
    }

    // Görev 9 düzeltme turu 2 (P41d): Pırlanta notunun ofsetsiz kopyasında 📓 ne yer tutar ne çıkar; not noktası dipnotun
    // içindeyse tek işaret notun kendi (ofsetli) yerindedir. Kırık Testi 1, Önsöz: s. 1'in notu s. 14'te, kopyası s. 1'de.
    void pirlanta_kopyasinda_not_yeri_yok()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:kirik-testi1-kirik-testi-182"));
        const Bolum b = kulliyat().bolum(k, 0);
        const DizgiAyarlari a = loraAyarlari();
        const QList<EkranSayfasi> duz = Dizgici(a).diz(b, k.bicim);
        const EkranSayfasi& e = duz.first();
        const auto isaret = std::find_if(e.etkinler.cbegin(), e.etkinler.cend(), [](const EtkinAralik& r) { return r.tur == EtkinAralik::Dipnot; });
        QVERIFY(isaret != e.etkinler.cend());
        const Blok* hedef = hedefBlogu(b, isaret->deger);
        QVERIFY(hedef);
        QCOMPARE(notKopyalari(e).size(), 1);
        const int nokta = hedef->son();
        const QList<EkranSayfasi> notlu = Dizgici(a).diz(b, k.bicim, {}, {nokta});
        QCOMPARE(notlu.size(), duz.size());
        int yer = 0;
        qsizetype yaprak = -1;
        for (qsizetype i = 0; i < notlu.size(); ++i) {
            yer += int(notlu[i].notYerleri.size());
            if (!notlu[i].notYerleri.isEmpty())
                yaprak = i;
        }
        QCOMPARE(yer, 1);
        QCOMPARE(notlu[yaprak].notYerleri.first().ofset, nokta);
        QVERIFY(notlu[yaprak].hamBas < nokta && nokta <= notlu[yaprak].hamSon);
        QVERIFY(yaprak > 0);
        // Kopyanın yazısı notsuz dizgidekiyle bir: yer tutucu (bağlayıcı, yön işareti, saydam rakam) yok.
        QCOMPARE(notKopyalari(notlu.first()).size(), 1);
        QCOMPARE(notKopyalari(notlu.first()).first()->duzen->text(), notKopyalari(e).first()->duzen->text());
    }

    // R3-m2 (Görev 9b): bölüm notunun 📓'ü (P42) üç yoldan yerleşir; üçü de sınanır. (a) Başlık metinde (Pırlanta'nın
    // derinlik 0 başlığı, eklenen kitap): başlık bloğunun son harfinin sağında. (b) Başlık ofsetsiz yazı (bolumUstu):
    // o yazının son harfinin sağında. (c) Başlık hiç yazılmıyor (adsız bölüm): ilk yazılı bloğun sonunda.
    static QList<NotYeri> notYerleri(const QList<EkranSayfasi>& l)
    {
        QList<NotYeri> y;
        for (const EkranSayfasi& e : l)
            y << e.notYerleri;
        return y;
    }
    void bolum_notu_isareti_uc_yolda()
    {
        const DizgiAyarlari a = loraAyarlari();
        {   // (a) metindeki başlık
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, QStringLiteral("Önsöz"), Hiza::Orta, 0);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Kur’ân-ı Kerim öyle bir kitaptır ki…"));
            const Bolum b = y.bolum(QStringLiteral("Önsöz"), 1);
            const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Pirlanta, {}, {Dizgici::BASLIK_NOTU});
            const QList<NotYeri> n = notYerleri(s);
            QCOMPARE(n.size(), 1);
            QCOMPARE(n[0].ofset, int(Dizgici::BASLIK_NOTU));
            QCOMPARE(s[0].notYerleri.size(), 1);
            const QRectF baslik = s[0].parcalar[0].sinir();
            QVERIFY2(baslik.contains(n[0].kutu.center()), "📓 başlığın satırında değil");
            const QList<QRectF> harf = s[0].araliginDikdortgenleri(y.bloklar[0].son() - 1, y.bloklar[0].son());
            QVERIFY(!harf.isEmpty());
            QVERIFY2(n[0].kutu.left() >= harf.last().right() - 0.5 && n[0].kutu.left() <= harf.last().right() + 6,
                     qPrintable(QStringLiteral("%1 / %2").arg(n[0].kutu.left()).arg(harf.last().right())));
        }
        {   // (b) ofsetsiz başlık (metindeki başlık bölüm adıyla eşleşmiyor)
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, QStringLiteral("Asâ-yı Mûsâ'dan"), Hiza::Orta, 1);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Denizli Hapsinin"));
            const QList<EkranSayfasi> s = Dizgici(a).diz(y.bolum(QStringLiteral("Birinci Kısım")), Bicim::Risale, {},
                                                         {Dizgici::BASLIK_NOTU});
            const QList<NotYeri> n = notYerleri(s);
            QCOMPARE(n.size(), 1);
            QCOMPARE(n[0].ofset, int(Dizgici::BASLIK_NOTU));
            QVERIFY2(n[0].kutu.bottom() <= s[0].parcalar[0].sinir().top(), "📓 ofsetsiz başlıkta değil");
        }
        {   // (c) adsız bölüm: ilk yazılı blok
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Birinci paragraf burada biter."));
            y.ekle(BlokTuru::Paragraf, QStringLiteral("İkinci paragraf."));
            const QList<EkranSayfasi> s = Dizgici(a).diz(y.bolum(QString(), 2), Bicim::Risale, {}, {Dizgici::BASLIK_NOTU});
            const QList<NotYeri> n = notYerleri(s);
            QCOMPARE(n.size(), 1);
            QCOMPARE(n[0].ofset, int(Dizgici::BASLIK_NOTU));
            QVERIFY2(s[0].parcalar[0].sinir().contains(n[0].kutu.center()), "📓 ilk bloğun sonunda değil");
        }
    }

    // P43 (R3-m3): başlık metindeyken son harfinde başka bir notun 📓'ü da varsa bölüm notunun 📓'ü onun hemen sağına konur;
    // iki işaret yan yana, ikisi de başlığın satırında (bölüm notuna okuma ekranından ulaşılır).
    void baslikta_iki_not_yan_yana()
    {
        YapayBolum y;
        y.ekle(BlokTuru::Baslik, QStringLiteral("Önsöz"), Hiza::Orta, 0);
        y.ekle(BlokTuru::Paragraf, QStringLiteral("Kur’ân-ı Kerim öyle bir kitaptır ki…"));
        const Bolum b = y.bolum(QStringLiteral("Önsöz"), 1);
        const int baslikSonu = y.bloklar[0].son();
        const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, Bicim::Pirlanta, {}, {Dizgici::BASLIK_NOTU, baslikSonu});
        const QList<NotYeri> n = notYerleri(s);
        QCOMPARE(n.size(), 2);
        const auto metindeki = std::find_if(n.cbegin(), n.cend(), [&](const NotYeri& x) { return x.ofset == baslikSonu; });
        const auto bolumNotu = std::find_if(n.cbegin(), n.cend(), [](const NotYeri& x) { return x.ofset == Dizgici::BASLIK_NOTU; });
        QVERIFY(metindeki != n.cend() && bolumNotu != n.cend());
        QCOMPARE(metindeki->satir, bolumNotu->satir);
        QVERIFY2(bolumNotu->kutu.left() >= metindeki->kutu.right() - 0.5
                     && bolumNotu->kutu.left() <= metindeki->kutu.right() + 8,
                 qPrintable(QStringLiteral("%1 / %2").arg(bolumNotu->kutu.left()).arg(metindeki->kutu.right())));
        QVERIFY(qAbs(bolumNotu->kutu.top() - metindeki->kutu.top()) < 0.5);
        // Arapça başlık: aynı kural paragrafın yönünde (sağdan solada aynalı).
        YapayBolum r;
        r.ekle(BlokTuru::Baslik, {r.m.parca(QStringLiteral("باب الصبر"), ParcaTuru::Arapca)}, Hiza::Orta, 0);
        r.ekle(BlokTuru::Paragraf, QStringLiteral("Metin."));
        const Bolum rb = r.bolum(QStringLiteral("باب الصبر"), 1);
        const QList<NotYeri> rn = notYerleri(Dizgici(loraAyarlari()).diz(rb, Bicim::Pirlanta, {},
                                                                          {Dizgici::BASLIK_NOTU, r.bloklar[0].son()}));
        QCOMPARE(rn.size(), 2);
        const auto rm = std::find_if(rn.cbegin(), rn.cend(), [&](const NotYeri& x) { return x.ofset != Dizgici::BASLIK_NOTU; });
        const auto rbn = std::find_if(rn.cbegin(), rn.cend(), [](const NotYeri& x) { return x.ofset == Dizgici::BASLIK_NOTU; });
        QCOMPARE(rbn->satir, rm->satir);
        QCOMPARE(rbn->sagdanSola, rm->sagdanSola);
        // Paragrafın yönünde ardı: soldan sağa paragrafta sağında, sağdan sola paragrafta solunda; üst üste binmezler.
        if (rbn->sagdanSola)
            QVERIFY2(rbn->kutu.right() <= rm->kutu.left() + 0.5,
                     qPrintable(QStringLiteral("%1 / %2").arg(rbn->kutu.right()).arg(rm->kutu.left())));
        else
            QVERIFY2(rbn->kutu.left() >= rm->kutu.right() - 0.5,
                     qPrintable(QStringLiteral("%1 / %2").arg(rbn->kutu.left()).arg(rm->kutu.right())));
        QVERIFY(!rbn->kutu.intersects(rm->kutu.adjusted(0.5, 0, -0.5, 0)));
    }

    // O18 (Görev 9 minor 6): yeni biçimli (InDesign, Word, Calibre) bütün kitaplarda her sayfa altı kopyası, dipnot
    // penceresinin metniyle (numarası önde, boşluksuz) aynı. İşaretin sayfasında kesilen not (devamı o sayfada) atlanır.
    void yeni_bicim_kopyalari_pencereyle_ayni()
    {
        KELAM_YAVAS();
        int kopya = 0, kitapSayisi = 0;
        QStringList farklar;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Pirlanta)
                continue;
            // Kitabın yeni biçimli işaretlerinin hedefleri: kaynak HTML'den (HtmlBloklari::dogrulanacakHedefler).
            QSet<QString> yeni;
            {
                QFile f(Kaynaklar::herkulKoku() + QStringLiteral("/corpus/") + k.kaynak);
                QVERIFY(f.open(QIODevice::ReadOnly));
                for (const QJsonValue& m : QJsonDocument::fromJson(f.readAll()).array())
                    for (const QJsonValue& sayfa : m.toObject().value(u"pages").toArray()) {
                        MetinKurucu mk;
                        HtmlBloklari h(mk);
                        h.ayristir(sayfa.toObject().value(u"content").toString());
                        yeni.unite(h.dogrulanacakHedefler());
                    }
            }
            if (yeni.isEmpty())
                continue;
            bool yeniVar = false;
            for (int i = 0; i < kulliyat().bolumler(k).size(); ++i) {
                const Bolum b = kulliyat().bolum(k, i);
                // Basılı sayfa başına kopyası olacak notların metni, işaret sırasıyla bitişik (çok paragraflı not birden çok
                // kopya düzeni olur: sayfa bütünüyle karşılaştırılır); sayfada kesilen not varsa sayfa atlanır.
                QList<QString> beklenen(b.sayfalar.size());
                QList<bool> kesik(b.sayfalar.size(), false);
                QList<int> notSayisi(b.sayfalar.size(), 0);
                bool bolumdeYeni = false;
                for (qsizetype si = 0; si < b.sayfalar.size(); ++si) {
                    QSet<QString> gorulen;
                    for (const Blok& x : b.sayfalar[si].bloklar)
                        for (const Parca& p : x.parcalar) {
                            if (p.tur != ParcaTuru::DipnotIsareti || p.numara || p.hedef.isEmpty() || hapMetni(p.metin).isEmpty()
                                || gorulen.contains(p.hedef))
                                continue;
                            bolumdeYeni = bolumdeYeni || yeni.contains(p.hedef);
                            const QList<NotDilimi> d = notBul(b, int(si), p.hedef);
                            const auto sayfada = [&](const NotDilimi& n) {
                                for (const Blok& y : b.sayfalar[si].bloklar)
                                    if (&y == n.blok)
                                        return true;
                                return false;
                            };
                            if (d.isEmpty() || sayfada(d.first()))
                                continue;
                            gorulen << p.hedef;
                            const auto n = notMetni(b, int(si), p.hedef, p.metin);
                            if (std::any_of(d.cbegin(), d.cend(), sayfada) || !n)
                                kesik[si] = true;
                            else   // numarasız notun (Prizma 9 _ftn1) numarası kopyada ayrı çizilir (Risale'deki gibi), metinde yok
                                beklenen[si] += (notunNumarasi(d).isEmpty() ? QString() : hapMetni(p.metin)) + n->duz;
                            ++notSayisi[si];
                        }
                }
                if (!bolumdeYeni)
                    continue;
                yeniVar = true;
                const QList<EkranSayfasi> e = Dizgici(loraAyarlari()).diz(b, k.bicim);
                QList<QString> olan(b.sayfalar.size());
                for (const EkranSayfasi& y : e)
                    olan[y.basiliSira] += kopyaMetinleri({y}).join(QString());
                for (qsizetype si = 0; si < b.sayfalar.size(); ++si) {
                    beklenen[si] = dizgiIsaretleriSil(beklenen[si]);   // pencerenin yumuşak tirelerini kopya taşımaz
                    beklenen[si].removeIf([](QChar c) { return c.isSpace(); });
                    if (kesik[si] || notSayisi[si] == 0) {
                        QVERIFY(kesik[si] || olan[si].isEmpty());
                        continue;
                    }
                    kopya += notSayisi[si];
                    if (olan[si] != beklenen[si])
                        farklar << QStringLiteral("%1 b%2 s%3: %4 ≠ %5").arg(k.slug).arg(i + 1).arg(si + 1)
                                       .arg(olan[si], beklenen[si]);
                }
            }
            kitapSayisi += yeniVar;
        }
        qInfo("%d kitap, %d kopya karşılaştırıldı", kitapSayisi, kopya);
        QVERIFY2(farklar.isEmpty(), qPrintable(farklar.mid(0, 15).join(u'\n')));
        QCOMPARE(kitapSayisi, 21);
    }

    // Görev 9: notu kitabın başka bölümünde olan işaret (Kırık Testi 14; notlar son bölümde) kopyasını işaretin
    // sayfasının altında alır; not bu bölümün hiçbir sayfasında dizilmez. Kopya ofset almaz.
    void baska_bolumdeki_not_isaretin_sayfasinda()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170"));
        const Bolum b = kulliyat().bolum(k, 0);
        const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, k.bicim);
        QCOMPARE(s.first().haplar.size(), 1);
        QCOMPARE(s.first().haplar.first().yazi->text(), QStringLiteral("1"));
        QCOMPARE(kopyaMetinleri({s.first()}), QStringList{QStringLiteral("1Enfâlsûresi,8/60.")});
        QCOMPARE(baslikSayisi(s.first(), QStringLiteral("Dipnotlar")), 1);
        // Bölümün iki işareti, iki kopya; bölümde "Bölümün dipnotları" listesi yok.
        int kopya = 0;
        for (const EkranSayfasi& e : s) {
            kopya += int(kopyaMetinleri({e}).size());
            QCOMPARE(baslikSayisi(e, QStringLiteral("Bölümün dipnotları")), 0);
            QVERIFY(e.satirYerleri.isEmpty() || notKopyalari(e).isEmpty()
                    || e.satirYerleri.last().alt < dipnotCizgileri(e).last().top());
        }
        QCOMPARE(kopya, 2);
    }

    // Sınıfsız <p> notunun kopyası (Dizgici notKopyasi): numara ayrı parçaysa ya da parçanın başındaysa numara biçimini
    // alır, ayrıca numara konmaz; metinde numara hiç yoksa işaretin sayısı konur. Her durumda sayı bir kez görünür.
    void sinifsiz_not_numarasi_bir_kez()
    {
        struct Durum { QList<QString> parcalar; QString beklenen; };
        for (const Durum& d : {Durum{{QStringLiteral("1"), QStringLiteral(" Bkz. Buhârî.")}, QStringLiteral("1 Bkz. Buhârî.")},
                               Durum{{QStringLiteral("1 Bkz. Buhârî.")}, QStringLiteral("1 Bkz. Buhârî.")},
                               Durum{{QStringLiteral("1. Bkz. Buhârî.")}, QStringLiteral("1. Bkz. Buhârî.")},
                               Durum{{QStringLiteral("Bkz. Buhârî.")}, QStringLiteral("1 Bkz. Buhârî.")},
                               Durum{{QStringLiteral("12 yerine")}, QStringLiteral("1 12 yerine")}}) {
            MetinKurucu m;
            Blok metin, not_;
            metin.parcalar << m.parca(QStringLiteral("Bir söz")) << m.parca(QStringLiteral("[1]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("n1"))
                           << m.parca(QStringLiteral(" bitti."));
            m.atla(QStringLiteral("\n"));
            Blok ikinci;
            ikinci.parcalar << m.parca(QStringLiteral("İkinci sayfa."));
            m.atla(QStringLiteral("\n"));
            not_.tur = BlokTuru::Paragraf;   // sınıfsız <p>
            not_.capalar = {QStringLiteral("n1")};
            for (const QString& p : d.parcalar)
                not_.parcalar << m.parca(p);
            const Bolum b{0, QStringLiteral("Deneme"), {Sayfa{1, {metin}, {}}, Sayfa{2, {ikinci, not_}, {}}}, m.metin()};
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, Bicim::Pirlanta);
            const QStringList baslar = kopyaBaslari(s.first());
            QCOMPARE(baslar.size(), 1);
            QCOMPARE(baslar.first(), d.beklenen);
            QVERIFY(!ciftNumarali(baslar.first()));
        }
    }

    // Birleşme (okuma-duzeni × kitap-k5): eklenen kitapta "N. BÖLÜM" etiketi yoktur (BolumUstu::etiket boş). Bölüm başı
    // yalnız başlıkla kurulur; kısa kutuda yapraklara bölünen uzun başlık da çökmez. bolumBasi (üst başlığı gizler)
    // bölümün ilk yaprağında doğrudur; başlık metindeyse sayfa başında ek yazı yoktur.
    void etiketsiz_kitap_acilir()
    {
        const auto ekYazilar = [](const QList<EkranSayfasi>& l) {
            QStringList t;
            for (const EkranSayfasi& e : l)
                for (const EkMetin& m : e.ekMetinler)
                    t << ekMetni(m);
            return t;
        };
        {
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Birinci paragraf."));
            const Bolum b = y.bolum(QStringLiteral("Birinci Bölüm"), 2);
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, Bicim::Kitaplarim);
            QCOMPARE(s.size(), 1);
            QVERIFY(s.first().bolumBasi);
            QCOMPARE(ekYazilar(s), QStringList{QStringLiteral("Birinci Bölüm")});
            QCOMPARE(s.first().susler.size(), 1);
            QCOMPARE(s.first().susler.first().tur, SusKutusu::BaslikCizgisi);
            // Risale'de aynı bölüm etiketiyle başlar.
            const QList<EkranSayfasi> r = Dizgici(loraAyarlari()).diz(b, Bicim::Risale);
            QVERIFY(r.first().bolumBasi);
            QCOMPARE(ekYazilar(r), (QStringList{QStringLiteral("3. BÖLÜM"), QStringLiteral("Birinci Bölüm")}));
        }
        {
            // Başlık metinde: ek yazı yok; yaprak yine bölüm başı (üst başlık "Kökün işi" gibi sonraki ara başlığı
            // göstermez).
            YapayBolum y;
            y.ekle(BlokTuru::Baslik, QStringLiteral("Birinci Bölüm"), Hiza::Orta, 1);
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Birinci paragraf."));
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(y.bolum(QStringLiteral("Birinci Bölüm")), Bicim::Kitaplarim);
            QCOMPARE(s.size(), 1);
            QVERIFY(s.first().bolumBasi);
            QVERIFY(s.first().ekMetinler.isEmpty());
        }
        {
            // Kısa kutuda çift sayfa: uzun başlık satır sınırında bölünür, çizgi bir kez, son satırının altında.
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Metin."));
            QString uzun;
            while (uzun.size() < 400)
                uzun += QStringLiteral("Çok uzun bir bölüm başlığı ");
            const Bolum b = y.bolum(uzun.trimmed());
            DizgiAyarlari a = loraAyarlari(486);
            a.kaydirmali = false;
            a.ciftSayfa = true;
            a.kutu.setHeight(200);
            const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Kitaplarim);
            QVERIFY(s.size() > 1);
            int cizgi = 0;
            for (const EkranSayfasi& e : s) {
                QCOMPARE(e.bolumBasi, &e == &s.first());
                for (const SusKutusu& c : e.susler)
                    cizgi += c.tur == SusKutusu::BaslikCizgisi;
                for (const EkMetin& m : e.ekMetinler)
                    QVERIFY(m.alt <= 200 + 0.01);
            }
            QCOMPARE(cizgi, 1);
            QVERIFY(!ekYazilar(s).join(QString()).contains(QStringLiteral("BÖLÜM")));
            const QStringList h = ofsetHatalari(s);
            QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        }
    }

    // Birleşme: yalnız resim taşıyan eklenen kitap bölümü (paket v2'nin metinsiz bloğu; dizgide öğe vermez) bir ekran
    // sayfası verir ve okuma konumu o bölümde kalır: konum yazılıp geri yüklenince aynı bölüme ve ofsete döner.
    void yalniz_resimli_bolumde_konum_kalir()
    {
        Blok resim;
        resim.kimlik = QStringLiteral("b_2_1");
        resim.tur = BlokTuru::Resim;
        resim.resim = ResimVerisi{QString(), 0, 0, QStringLiteral("Harita")};
        resim.yer = 0;
        const Bolum b{1, QStringLiteral("Harita"), {Sayfa{std::nullopt, {resim}, {}}}, QString()};
        for (const bool cift : {false, true}) {
            DizgiAyarlari a = loraAyarlari();
            a.ciftSayfa = cift;
            const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Kitaplarim);
            QCOMPARE(s.size(), 1);
            const EkranSayfasi& e = s.first();
            QCOMPARE(e.bolum, 1);
            QCOMPARE(e.hamBas, 0);
            QCOMPARE(e.hamSon, 0);
            QVERIFY(e.parcalar.isEmpty());
            const QString k = konum::olustur(b, e.hamBas, e.basiliSira, e.basiliSayisi);
            const konum::Baslangic geri = konum::geriYukle(k, 0.0, 3);   // ilerleme 0 olsa da href'ten
            QCOMPARE(geri.bolum, 1);
            QCOMPARE(konum::coz(b.metin, geri.konumJson), std::optional<int>(0));
            QCOMPARE(konum::sayfaSirasi(b, 0), 0);
        }
    }

    // Birleşme: tablonun metni hücrelerdedir (Blok::herAkis). Hücredeki işaretin notu başka basılı sayfadaysa sayfa altı
    // kopyası gelir (notKopyalari); Risale'de hücredeki işaret notun numarasını verir (notNumarasi); metinli tablo
    // görünür sayılır: ardından tablo gelen not yerinde kalır, sayfa altı listesine girmez.
    void tablodaki_isaretler()
    {
        const auto tabloBlogu = [](MetinKurucu& m, const QList<Parca>& hucre) {
            Blok t;
            t.tur = BlokTuru::Tablo;
            auto tablo = std::make_shared<Tablo>();
            tablo->sutunSayisi = 2;
            TabloHucresi bas;
            bas.parcalar << m.parca(QStringLiteral("Sütun"));
            TabloHucresi ikinci;
            ikinci.sutun = 1;
            ikinci.parcalar = hucre;
            tablo->satirlar << TabloSatiri{{bas, ikinci}};
            t.tablo = tablo;
            return t;
        };
        {
            // Pırlanta: hücredeki [1] → sonraki sayfadaki not.
            MetinKurucu m;
            Blok metin;
            metin.parcalar << m.parca(QStringLiteral("Bir söz."));
            m.atla(QStringLiteral("\n"));
            const Blok tablo = tabloBlogu(m, {m.parca(QStringLiteral("Hücre")),
                                               m.parca(QStringLiteral("[1]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("n1"))});
            m.atla(QStringLiteral("\n"));
            Blok ikinci;
            ikinci.parcalar << m.parca(QStringLiteral("İkinci sayfa."));
            m.atla(QStringLiteral("\n"));
            Blok not_;
            not_.tur = BlokTuru::Dipnot;
            not_.capalar = {QStringLiteral("n1")};
            not_.parcalar << m.parca(QStringLiteral("Hücrenin notu."));   // numara işaretten
            const Bolum b{0, QStringLiteral("Deneme"), {Sayfa{1, {metin, tablo}, {}}, Sayfa{2, {ikinci, not_}, {}}}, m.metin()};
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari()).diz(b, Bicim::Pirlanta);
            QCOMPARE(kopyaBaslari(s.first()), QStringList{QStringLiteral("1 Hücrenin notu.")});
        }
        {
            // Risale: sayfanın notu yalnız hücredeki [3] işaretiyle gösteriliyor: numarası 3 (sıra 1 değil).
            MetinKurucu m;
            Blok metin;
            metin.parcalar << m.parca(QStringLiteral("Bir söz."));
            m.atla(QStringLiteral("\n"));
            const Blok tablo = tabloBlogu(m, {m.parca(QStringLiteral("Hücre")),
                                               m.parca(QStringLiteral("[3]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("d1"))});
            m.atla(QStringLiteral("\n"));
            Blok not_;
            not_.tur = BlokTuru::Dipnot;
            not_.kimlik = QStringLiteral("d1");
            not_.parcalar << m.parca(QStringLiteral("Risale notu."));
            const Bolum b{0, QStringLiteral("Deneme"), {Sayfa{1, {metin, tablo}, {not_}}}, m.metin()};
            // Eklenen kitap (gerçek tablolar yalnız orada) aynı yoldan: hücredeki işaretin sayısı (birleşme denetimi minor 2;
            // paketin kendi tablosu tst_kitap_dizgi::kitaplarim_tablosundaki_not_numarasi).
            for (const Bicim bicim : {Bicim::Risale, Bicim::Kitaplarim}) {
                QStringList numaralar;
                for (const EkranSayfasi& e : Dizgici(loraAyarlari()).diz(b, bicim))
                    for (const EkMetin& x : e.ekMetinler)
                        if (QRegularExpression(QStringLiteral("^\\d+$")).match(x.duzen->text()).hasMatch())
                            numaralar << x.duzen->text();
                QCOMPARE(numaralar, QStringList{QStringLiteral("3")});
            }
        }
        {
            // Pırlanta: [metin, not, metinli tablo]: not yerinde, "Dipnotlar" başlığı yok.
            MetinKurucu m;
            Blok metin;
            metin.parcalar << m.parca(QStringLiteral("Bir söz"))
                           << m.parca(QStringLiteral("[2]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("n2"));
            m.atla(QStringLiteral("\n"));
            Blok not_;
            not_.tur = BlokTuru::Dipnot;
            not_.capalar = {QStringLiteral("n2")};
            not_.parcalar << m.parca(QStringLiteral("2 Aynı sayfadaki not."));
            m.atla(QStringLiteral("\n"));
            const Blok tablo = tabloBlogu(m, {m.parca(QStringLiteral("Hücre"))});
            const Bolum b{0, QStringLiteral("Deneme"), {Sayfa{1, {metin, not_, tablo}, {}}}, m.metin()};
            // Tablo artık dizilir (eklenen kitabın ızgarası): "görünür" sayılması doğru; hücre yazısı notun ardında.
            QString yazilar;
            for (const EkranSayfasi& e : Dizgici(loraAyarlari()).diz(b, Bicim::Pirlanta)) {
                for (const EkMetin& x : e.ekMetinler)
                    QVERIFY2(!ekMetni(x).startsWith(QStringLiteral("Dipnotlar")), qPrintable(ekMetni(x)));
                for (const SusKutusu& c : e.susler)
                    QVERIFY(c.tur != SusKutusu::DipnotCizgisi);
                for (const SatirParcasi& p : e.parcalar)
                    yazilar += dizgiIsaretleriSil(p.duzen->text()) + u'|';
            }
            QVERIFY2(yazilar.endsWith(QStringLiteral("Aynı sayfadaki not.|Sütun|Hücre|")), qPrintable(yazilar));
        }
    }

    // Not listesi yaprağa sığmazsa metin kısalmaz: liste sonraki yaprağa "Dipnotlar (sürüyor)" başlığıyla
    // taşar. Metni olmayan yaprak ofset
    // almaz: hamBas = hamSon = önceki yaprağın hamSon'u. Tek sayfada sayfa uzar (kaydırılır). Kısa kutuda uzun ofsetsiz bölüm
    // başlığı da yapraklara bölünür (Görev 5'ten kalan kusur). Hiçbir satır kutudan taşmaz.
    void cok_notlu_sayfa_tasar()
    {
        const KitapBilgisi k = kitap(QStringLiteral("herkul:pirlanta:kalbin-zumrut-tepeleri4-184"));
        const Bolum b = kulliyat().bolum(k, 10);
        const int si = 1;   // külliyatta en çok kopya alan basılı sayfa (30 not)
        const QStringList beklenen = beklenenKopyalar(b, si);
        QVERIFY2(beklenen.size() >= 30, qPrintable(QString::number(beklenen.size())));
        // Kopyasız eş: işaretlerin hedefi silinince kopya olmaz; ofsetli dizgi kopyadan önceki gibidir.
        Bolum yalin = b;
        for (Sayfa& sayfa : yalin.sayfalar)
            for (Blok& blok : sayfa.bloklar)
                for (Parca& p : blok.parcalar)
                    if (p.tur == ParcaTuru::DipnotIsareti && !p.numara)
                        p.hedef.clear();
        const auto tasan = [](const EkranSayfasi& e, qreal yuk) {
            QStringList l;
            for (const SatirParcasi& p : e.parcalar)
                if (p.sinir().bottom() > yuk + 0.01)
                    l << QStringLiteral("parça %1").arg(p.sinir().bottom());
            // Dizgi kutusu (satırın kendi ölçüsü) kesin: 14 px not satırında 1 px'lik kayma da görünür.
            for (const EkMetin& m : e.ekMetinler)
                if (m.ust < -0.01 || m.alt > yuk + 0.01 || m.alt <= m.ust)
                    l << QStringLiteral("ek '%1' %2–%3").arg(ekMetni(m).left(30)).arg(m.ust).arg(m.alt);
            for (const SusKutusu& c : e.susler)
                if (c.kutu.top() < -0.01 || c.kutu.bottom() > yuk + 0.01)
                    l << QStringLiteral("süs %1").arg(c.kutu.bottom());
            return l.join(QStringLiteral("; "));
        };
        for (const int yuk : {300, 420, 610}) {
            DizgiAyarlari a = loraAyarlari(486);
            a.kaydirmali = false;
            a.ciftSayfa = true;
            a.kutu.setHeight(yuk);
            const QList<EkranSayfasi> s = Dizgici(a).diz(b, k.bicim);
            const QList<EkranSayfasi> once = Dizgici(a).diz(yalin, k.bicim);
            QList<EkranSayfasi> metinli, yapraklar;
            int metinsiz = 0;
            for (qsizetype n = 0; n < s.size(); ++n) {
                const EkranSayfasi& e = s[n];
                QVERIFY2(tasan(e, yuk).isEmpty(), qPrintable(QStringLiteral("%1: yaprak %2: %3").arg(yuk).arg(n).arg(tasan(e, yuk))));
                if (e.basiliSira == si)
                    yapraklar << e;
                if (!e.parcalar.isEmpty()) {
                    metinli << e;
                    continue;
                }
                ++metinsiz;
                QVERIFY(n > 0);
                QCOMPARE(e.hamBas, s[n - 1].hamSon);
                QCOMPARE(e.hamSon, e.hamBas);
                QVERIFY(e.satirYerleri.isEmpty() && e.etkinler.isEmpty() && e.haplar.isEmpty());
                QVERIFY(!notKopyalari(e).isEmpty());
                QCOMPARE(e.basiliSira, s[n - 1].basiliSira);
            }
            if (yuk == 300)
                QVERIFY(metinsiz > 0);
            // Metin kısalmaz: ofsetli yapraklar kopyasız dizgininkilerle aynı.
            QCOMPARE(metinli.size(), once.size());
            for (qsizetype n = 0; n < once.size(); ++n) {
                QCOMPARE(metinli[n].hamBas, once[n].hamBas);
                QCOMPARE(metinli[n].hamSon, once[n].hamSon);
                QCOMPARE(metinli[n].satirYerleri.size(), once[n].satirYerleri.size());
                for (qsizetype r = 0; r < once[n].satirYerleri.size(); ++r) {
                    QCOMPARE(metinli[n].satirYerleri[r].ham, once[n].satirYerleri[r].ham);
                    QCOMPARE(metinli[n].satirYerleri[r].ust, once[n].satirYerleri[r].ust);
                }
            }
            // Bütün notlar sırayla; "Dipnotlar" bir kez, ilk notun ilk satırıyla aynı yaprakta.
            QCOMPARE(kopyaMetinleri(yapraklar), beklenen);
            int baslik = 0, suren = 0;
            bool kopyaBasladi = false;
            for (const EkranSayfasi& e : yapraklar) {
                // Kopya listesi önceki yaprakta başladıysa bu yaprak "Dipnotlar (sürüyor)" ile açılır.
                if (kopyaBasladi && !notKopyalari(e).isEmpty()) {
                    const QString hata = surenListeHatasi(e, 486, NOTLAR_SURUYOR);
                    QVERIFY2(hata.isEmpty(), qPrintable(QStringLiteral("%1: %2").arg(yuk).arg(hata)));
                    ++suren;
                }
                if (!baslikSayisi(e, QStringLiteral("Dipnotlar")))
                    continue;
                kopyaBasladi = true;
                ++baslik;
                QVERIFY(!notKopyalari(e).isEmpty() && notKopyalari(e).first()->ilkSatir == 0);
            }
            QCOMPARE(baslik, 1);
            if (yuk == 300)
                QVERIFY(suren > 0);
        }
        // Tek sayfada basılı sayfa bölünmez: bütün kopyalar sayfada, sayfa onlar kadar uzar.
        {
            const QList<EkranSayfasi> s = Dizgici(loraAyarlari(486)).diz(b, k.bicim);
            const auto e = std::find_if(s.cbegin(), s.cend(), [si](const EkranSayfasi& x) { return x.basiliSira == si; });
            QVERIFY(e != s.cend());
            QCOMPARE(kopyaMetinleri({*e}), beklenen);
            QVERIFY(e->yukseklik + 1 >= ekSatirlari(*notKopyalari(*e).last()).last().bottom());
        }
        // Kısa kutuda metinde olmayan uzun bölüm başlığı (Risale, P12): başlık yapraklara bölünür, metin sonraki yaprakta başlar.
        {
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, QStringLiteral("Bölümün ilk paragrafı burada başlar ve biraz sürer."));
            const QString ad = QStringLiteral("Çok uzun bir bölüm başlığı ").repeated(8).trimmed();
            DizgiAyarlari a = loraAyarlari(486);
            a.kaydirmali = false;
            a.ciftSayfa = true;
            a.kutu.setHeight(200);
            const QList<EkranSayfasi> s = Dizgici(a).diz(y.bolum(ad), Bicim::Risale);
            QVERIFY(s.size() >= 3);
            QString baslikMetni;
            int cizgi = 0;
            for (qsizetype n = 0; n < s.size(); ++n) {
                const EkranSayfasi& e = s[n];
                QVERIFY2(tasan(e, 200).isEmpty(), qPrintable(QStringLiteral("%1: %2").arg(n).arg(tasan(e, 200))));
                QCOMPARE(e.bolumBasi, n == 0);
                QCOMPARE(e.parcalar.isEmpty(), n + 1 < s.size());
                QCOMPARE(e.hamBas, s.last().hamBas);
                for (const EkMetin& m : e.ekMetinler)
                    if (m.duzen->font().pixelSize() == 40)
                        baslikMetni += ekMetni(m);
                for (const SusKutusu& c : e.susler)
                    cizgi += c.tur == SusKutusu::BaslikCizgisi;
            }
            QCOMPARE(baslikMetni.remove(u' '), QString(ad).remove(u' '));
            QCOMPARE(cizgi, 1);
            QCOMPARE(s.last().parcalar.first().hamBas(), 0);
        }
    }

    void baslik_ve_ust_baslik()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")), 2);
        const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Pirlanta);
        const SatirParcasi& baslik = s.first().parcalar.first();
        QCOMPARE(baslik.duzen->font().family(), QStringLiteral("Literata"));
        QCOMPARE(baslik.duzen->font().pixelSize(), 40);
        QCOMPARE(baslik.duzen->font().weight(), 500);
        QCOMPARE(yatayHiza(*baslik.duzen), int(Qt::AlignLeft));
        QCOMPARE(baslik.sinir().top(), 18.0 + 16.0);   // "N. BÖLÜM" etiketinin altında
        for (const EkranSayfasi& e : s)
            QVERIFY(!e.ustBaslik.isEmpty());
        QCOMPARE(s.first().ustBaslik, b.baslik.simplified());
    }

    void ayni_ayar_ayni_sonuc()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        const auto hamlar = [](const QList<EkranSayfasi>& s) {
            QList<int> h;
            for (const EkranSayfasi& e : s)
                h << e.hamBas;
            return h;
        };
        const QList<EkranSayfasi> bir = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        const quint64 once = Dizgici::dizmeSayaci();
        const QList<EkranSayfasi> iki = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        QCOMPARE(Dizgici::dizmeSayaci(), once + 1);
        QCOMPARE(bir.size(), iki.size());
        QCOMPARE(hamlar(bir), hamlar(iki));
        // QtConcurrent ile dizgi aynı sonucu verir (gerçek iş parçacığı: is_parcaciginda_dizilen_ana_iste_okunur).
        const QList<EkranSayfasi> uc = QtConcurrent::run([&] { return Dizgici(ayarlar()).diz(b, Bicim::Risale); }).result();
        QCOMPARE(hamlar(uc), hamlar(bir));
        // Daha büyük yazı daha çok sayfa demektir.
        DizgiAyarlari buyuk = ayarlar();
        buyuk.punto = 28;
        QVERIFY(Dizgici(buyuk).diz(b, Bicim::Risale).size() > bir.size());
    }

    void isabet_ve_dikdortgenler()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        int denenen = 0;
        for (const EkranSayfasi& e : s.mid(0, 6)) {
            for (const SatirParcasi& p : e.parcalar) {
                for (int ham = p.hamBas(); ham < p.hamSon(); ham += 37) {
                    if (b.metin[ham].isSpace() || b.metin[ham].isMark())   // harekeye ayrıca basılamaz
                        continue;
                    const QList<QRectF> d = e.araliginDikdortgenleri(ham, ham + 1);
                    QCOMPARE(d.size(), 1);
                    QVERIFY(d.first().width() > 0);
                    QCOMPARE(e.hamKonum(d.first().center()), std::optional<int>(ham));
                    ++denenen;
                }
            }
            QVERIFY(!e.hamKonum({-50, -50}));
        }
        QVERIFY(denenen > 50);
    }

    void isabet_arapca_ve_dipnot_satirlari()
    {
        // Arapça bloklu ve dipnotlu sayfalarda her harf (hareke ve boşluk hariç) gidiş-dönüş.
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        int denenen = 0, arapca = 0, haplar = 0;
        QStringList hatalar, arapcaHatalar;
        for (int i = 0; i < 6; ++i) {
            const Bolum b = kulliyat().bolum(sozler, i);
            const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
            for (const EkranSayfasi& e : s) {
                // Hapın her noktası işareti verir.
                for (const Hap& h : e.haplar) {
                    ++haplar;
                    for (qreal x = h.kutu.left() + 0.5; x < h.kutu.right(); x += 2)
                        for (qreal y = h.kutu.top() + 0.5; y < h.kutu.bottom(); y += 3) {
                            const auto ham = e.hamKonum({x, y});
                            QVERIFY(ham && h.bas <= *ham && *ham < h.son);
                        }
                }
                for (const SatirParcasi& p : e.parcalar) {
                    for (int ham = p.hamBas(); ham < p.hamSon(); ++ham) {
                        const QChar c = b.metin[ham];
                        if (c.isSpace() || c.isMark() || !gorunenKarakter(p, ham))
                            continue;   // boşluk, hareke ya da görünmeyen (dipnot ayracı)
                        const QList<QRectF> d = e.araliginDikdortgenleri(ham, ham + 1);
                        const auto geri = d.size() == 1 ? e.hamKonum(d.first().center()) : std::nullopt;
                        ++denenen;
                        const bool ar = c.script() == QChar::Script_Arabic;
                        arapca += ar;
                        if (geri != std::optional<int>(ham))
                            (ar ? arapcaHatalar : hatalar) << QStringLiteral("%1 '%2' -> %3").arg(ham).arg(c).arg(geri.value_or(-1));
                    }
                }
            }
        }
        qInfo("%d karakter, %d Arapça; Arapça bağlaç kayması: %s", denenen, arapca, qPrintable(arapcaHatalar.join(u' ')));
        QVERIFY(arapca > 100 && haplar > 20);
        // Mushaf'ın birkaç kümesinde (ör. harekeli يا) basılan harf kümenin ilk harfine düşer; yüzde birin altı.
        QVERIFY2(arapcaHatalar.size() * 100 < arapca, qPrintable(arapcaHatalar.join(u' ')));
        QVERIFY2(hatalar.isEmpty(), qPrintable(hatalar.join(u'\n')));
    }

    void sayfa_bul()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        QVERIFY(s.size() > 4);
        QCOMPARE(sayfaBul(s, s[3].hamBas + 1), 3);
        QCOMPARE(sayfaBul(s, s[3].hamBas), 3);
        QCOMPARE(sayfaBul(s, 0), 0);
        QCOMPARE(sayfaBul(s, int(b.metin.size())), int(s.size()) - 1);
        QCOMPARE(sayfaBul({}, 5), -1);
    }

    void butun_bicimler_dizilir()
    {
        for (const QString& kimlik : {QStringLiteral("herkul:dua:ekd"), QStringLiteral("herkul:dua:cevsen"),
                                      QStringLiteral("herkul:dua:tesbihat"), QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")}) {
            const KitapBilgisi k = kitap(kimlik);
            const Bolum b = kulliyat().bolum(k, 0);
            const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, k.bicim);
            QVERIFY2(!s.isEmpty() && !s.first().parcalar.isEmpty(), qPrintable(kimlik));
            QCOMPARE(s.first().basiliNo.has_value(), k.bicim == Bicim::Pirlanta);
        }
    }

    void kucuk_kutu_sonlanir()
    {
        // Satırdan alçak kutu: her satır kendi sayfasına taşar ama dizgi biter, sayfa boş kalmaz.
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 0);
        const QList<EkranSayfasi> s = Dizgici(ayarlar({120, 10})).diz(b, Bicim::Risale);
        QVERIFY(s.size() > 100);
        // Bölümün başı (etiket, başlık) ilk satırla sığmaz: kendi yapraklarında, metinsiz; sonra her yaprakta metin var.
        QVERIFY(s.first().bolumBasi && s.first().parcalar.isEmpty());
        qsizetype k = 0;
        while (k < s.size() && s[k].parcalar.isEmpty())
            ++k;
        for (; k < s.size(); ++k)
            QVERIFY(!s[k].parcalar.isEmpty() && !s[k].bolumBasi);
        const QStringList h = ofsetHatalari(s);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
    }

    void butun_kulliyat_dizilir()
    {
        KELAM_YAVAS();
        const DizgiAyarlari a = ayarlar({632, 560});
        int bolumSayisi = 0, sayfaSayisi = 0, isaretSayisi = 0, metinsiz = 0, kopyaSayisi = 0;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            const int sayi = int(kulliyat().bolumler(k).size());
            for (int i = 0; i < sayi; ++i) {
                const Bolum b = kulliyat().bolum(k, i);
                const QList<EkranSayfasi> s = Dizgici(a).diz(b, k.bicim);
                const QString yer = QStringLiteral("%1 #%2").arg(k.kimlik).arg(i);
                QVERIFY2(!s.isEmpty(), qPrintable(yer));
                for (qsizetype n = 0; n < s.size(); ++n) {
                    QVERIFY2(!s[n].parcalar.isEmpty() || !s[n].ekMetinler.isEmpty() || s.size() == 1, qPrintable(yer));
                    metinsiz += s[n].parcalar.isEmpty() && s.size() > 1;
                    for (const SatirParcasi& p : s[n].parcalar)
                        QVERIFY2(p.sinir().bottom() <= a.kutu.height() + 0.01 || p.satirSayisi == 1,
                                 qPrintable(yer));
                    // EkMetin'in dizgi kutusu (satırlarının kendi ölçüsü) yaprağın içinde; pay yok.
                    for (const EkMetin& m : s[n].ekMetinler)
                        QVERIFY2(m.ust >= -0.01 && m.alt <= a.kutu.height() + 0.01 && m.alt > m.ust,
                                 qPrintable(yer + QStringLiteral(" yaprak %1: '%2' %3–%4").arg(n).arg(ekMetni(m).left(40)).arg(m.ust).arg(m.alt)));
                }
                const QStringList oh = ofsetHatalari(s);
                QVERIFY2(oh.isEmpty(), qPrintable(yer + u' ' + oh.join(u' ')));
                for (const EkranSayfasi& e : s) {
                    // Satır ofsetleri y sırasıyla azalmaz (EkranSayfasi::hamUstu bunu varsayar; dipnotlar gövdeden sonra;
                    // yalnız görünmez karakterli satırda ofset sonrakiyle aynı olabilir, ör. Pırlanta bir-icaz #0).
                    for (qsizetype r = 1; r < e.satirYerleri.size(); ++r)
                        QVERIFY2(e.satirYerleri[r - 1].ham <= e.satirYerleri[r].ham,
                                 qPrintable(yer + QStringLiteral(" satır %1").arg(r)));
                    const QStringList h = isaretHatalari(e, b.metin);
                    QVERIFY2(h.isEmpty(), qPrintable(yer + u' ' + h.join(u' ')));
                    // Not kopyasında numara bir kez (sınıfsız <p> notu dahil).
                    for (const QString& bas : kopyaBaslari(e)) {
                        QVERIFY2(!ciftNumarali(bas), qPrintable(yer + QStringLiteral(" kopya '%1'").arg(bas.left(40))));
                        ++kopyaSayisi;
                    }
                    isaretSayisi += int(std::count_if(e.etkinler.cbegin(), e.etkinler.cend(),
                                                      [](const EtkinAralik& r) { return r.tur == EtkinAralik::Dipnot; }));
                }
                ++bolumSayisi;
                sayfaSayisi += int(s.size());
            }
        }
        qInfo("%d bölüm, %d ekran sayfası (%d metinsiz), %d dipnot işareti (hepsi hap), %d not kopyası", bolumSayisi,
              sayfaSayisi, metinsiz, isaretSayisi, kopyaSayisi);
        QVERIFY(kopyaSayisi > 1000);
        QVERIFY(isaretSayisi > 20000);
        QCOMPARE(bolumSayisi, 5382);
    }

    // İşaret küçük haptır: yazısı ayraçsız, kutusu ≥ 20×20, genişliği satırın yaslanmasından ve satır yüksekliğinden
    // bağımsız; atılan ayraçların ofsetleri rakama düşer.
    void isaret_hapi()
    {
        const QString dolgu = QStringLiteral("Bir kimse bu sözü işitince derin bir tefekküre dalar ve uzun uzun düşünür idi. ");
        const auto kur = [&](const QString& isaret, Hiza hiza) {
            YapayBolum y;
            y.ekle(BlokTuru::Paragraf, {y.m.parca(dolgu + QStringLiteral("Evvelki söz")),
                                        y.m.parca(isaret, ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("a")),
                                        y.m.parca(QStringLiteral(" ve ") + dolgu + dolgu)}, hiza);
            return y.bolum();
        };
        struct Durum { QString isaret, gorunen; qreal genislik; };
        for (const Durum& d : {Durum{QStringLiteral("[1]"), QStringLiteral("1"), 20}, Durum{QStringLiteral("[12]"), QStringLiteral("12"), 0},
                               Durum{QStringLiteral("123"), QStringLiteral("123"), 0}, Durum{QStringLiteral("?"), QStringLiteral("?"), 20}}) {
            for (const GovdeYazisi yazi : {GovdeYazisi::Lora, GovdeYazisi::Literata, GovdeYazisi::HerkulSouven}) {
                QList<qreal> genislikler;
                for (const Hiza hiza : {Hiza::IkiYana, Hiza::Sol, Hiza::Orta}) {
                    DizgiAyarlari a = loraAyarlari();
                    a.yazi = yazi;
                    const Bolum b = kur(d.isaret, hiza);
                    const EkranSayfasi e = Dizgici(a).diz(b, Bicim::Pirlanta).first();
                    const QStringList h = isaretHatalari(e, b.metin);
                    QVERIFY2(h.isEmpty(), qPrintable(h.join(u' ')));
                    QCOMPARE(e.haplar.size(), 1);
                    const Hap& hap = e.haplar.first();
                    QCOMPARE(hap.yazi->text(), d.gorunen);
                    QVERIFY(dizgiIsaretleriSil(e.parcalar[0].duzen->text()).contains(QStringLiteral("Evvelki söz") + d.gorunen + QStringLiteral(" ve")));
                    QCOMPARE(hap.yazi->font().pixelSize(), 12);
                    QCOMPARE(konumdakiRenk(*hap.yazi, 0, {}), a.renk.vurgu);
                    QCOMPARE(hap.kutu.height(), 20.0);
                    if (d.genislik > 0)
                        QVERIFY(qAbs(hap.kutu.width() - d.genislik) < 0.05);
                    genislikler << hap.kutu.width();
                    // Satır yüksekliği L; düzenin içindeki rakamlar saydamdır (hapın yazısı ayrıca çizilir).
                    for (const QRectF& satir : e.parcalar[0].bilgi->satirlar)
                        QCOMPARE(satir.height(), 19 * 1.85);
                    const int bas = int(b.metin.indexOf(d.isaret, dolgu.size()));
                    const int son = bas + int(d.isaret.size());
                    QCOMPARE(konumdakiRenk(*e.parcalar[0].duzen, hap.ilk, {}).alpha(), 0);
                    // Dışında iki yanda 2 px; ayraç dahil her karakterin yeri hapın bütünüdür.
                    const QRectF yer = e.araliginDikdortgenleri(bas, son).value(0);
                    QVERIFY(qAbs(yer.left() - (hap.kutu.left() - 2)) < 0.05 && qAbs(yer.right() - (hap.kutu.right() + 2)) < 0.05);
                    for (int ham = bas; ham < son; ++ham)
                        QCOMPARE(e.araliginDikdortgenleri(ham, ham + 1), QList<QRectF>{yer});
                    // Önceki harfle ve sonraki boşlukla bitişik: yeri esnemez, örtüşmez.
                    QVERIFY(qAbs(e.araliginDikdortgenleri(bas - 1, bas).value(0).right() - yer.left()) < 0.05);
                    for (qreal x = yer.left() + 0.3; x < yer.right() - 0.2; x += 0.7)
                        for (qreal dy = yer.top() + 1; dy < yer.bottom(); dy += 6) {
                            const auto ham = e.hamKonum({x, dy});
                            QVERIFY(ham && *ham >= bas && *ham < son);
                        }
                }
                for (const qreal g : genislikler)
                    QVERIFY(qAbs(g - genislikler.first()) <= 0.5);
            }
        }
        // Büyük puntoda yazısıyla büyür.
        DizgiAyarlari a = loraAyarlari();
        a.punto = 27;
        const EkranSayfasi e = Dizgici(a).diz(kur(QStringLiteral("[1]"), Hiza::IkiYana), Bicim::Pirlanta).first();
        QCOMPARE(e.haplar.first().yazi->font().pixelSize(), 17);
        QCOMPARE(e.haplar.first().kutu.height(), 28.0);
        QCOMPARE(e.parcalar[0].bilgi->satirlar.first().height(), 27 * 1.85);
    }

    // Hap bitişik olduğu sözden kopup alt satıra düşmez (arada boşluk varsa satır orada bölünebilir).
    void hap_sozunden_kopmaz()
    {
        YapayBolum y;
        QList<Parca> l;
        for (const char* soz : {"Allah birdir!", "dedi ki:", "“Oku!”", "(bak)", "nihayet…", "nur-", "اللّٰهُ"}) {
            l << y.m.parca(QStringLiteral("Evvel zaman içinde ") + QString::fromUtf8(soz));
            l << y.m.parca(QStringLiteral("[12]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("a")) << y.m.parca(QStringLiteral(" sonra "));
        }
        y.ekle(BlokTuru::Paragraf, l);
        const Bolum b = y.bolum();
        for (int g = 200; g < 700; g += 3) {
            const EkranSayfasi e = Dizgici(loraAyarlari(g)).diz(b, Bicim::Pirlanta).first();
            QCOMPARE(e.haplar.size(), 7);
            const SatirParcasi& p = e.parcalar.first();
            for (const Hap& h : e.haplar)
                QVERIFY2(p.duzen->lineAt(h.satir).textStart() < p.bilgi->gorunen(h.bas), qPrintable(QStringLiteral("%1 @%2").arg(g).arg(h.bas)));
        }
    }

    // Sağdan sola satırda hap okuma sırasındadır: önceki sözün solunda, sonrakinin sağında.
    void hap_arapca_satirda_yerinde()
    {
        for (const Bicim bicim : {Bicim::Risale, Bicim::Pirlanta}) {
            YapayBolum y;
            y.ekle(BlokTuru::Arapca, {y.m.parca(QStringLiteral("لَقَدْ خَلَقْنَا"), ParcaTuru::Arapca), y.m.parca(QStringLiteral("[12]"), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("a")),
                                      y.m.parca(QStringLiteral(" الْاِنْسَانَ"), ParcaTuru::Arapca)});
            const Bolum b = y.bolum();
            const EkranSayfasi e = Dizgici(loraAyarlari()).diz(b, bicim).first();
            QCOMPARE(isaretHatalari(e, b.metin), QStringList());
            const QRectF hap = e.haplar.first().kutu;
            const int bas = e.haplar.first().bas;
            const QRectF once = e.araliginDikdortgenleri(0, bas).value(0), sonra = e.araliginDikdortgenleri(bas + 5, int(b.metin.size())).value(0);
            QVERIFY2(qAbs(once.left() - hap.right() - 2) < 0.1, qPrintable(QStringLiteral("%1 %2").arg(once.left()).arg(hap.right())));
            QVERIFY(sonra.right() < hap.left());
            QCOMPARE(e.haplar.first().yazi->text(), QStringLiteral("12"));
        }
    }

    // Şiirin içindeki hap sol çizgiyi bölmez.
    void siir_cizgisi_hapla_surer()
    {
        YapayBolum y;
        for (int i = 1; i <= 3; ++i)
            y.ekle(BlokTuru::Siir, {y.m.parca(QStringLiteral("Dize sözü")), y.m.parca(QStringLiteral("[%1]").arg(i), ParcaTuru::DipnotIsareti, {}, false, false, QStringLiteral("a"))});
        y.ekle(BlokTuru::Imza, QStringLiteral("Nesimî"));
        const EkranSayfasi e = Dizgici(loraAyarlari()).diz(y.bolum(), Bicim::Pirlanta).first();
        QCOMPARE(e.haplar.size(), 3);
        QList<QRectF> c;
        for (const SusKutusu& k : e.susler)
            if (k.tur == SusKutusu::SiirCizgisi)
                c << k.kutu;
        QCOMPARE(c, QList<QRectF>{QRectF(QPointF(0, e.parcalar.first().sinir().top()), QPointF(2, e.parcalar.last().sinir().bottom()))});
    }

    // Alt çizgi yazının inişinin altındadır; satır sonunda bölünen sözcükte iki parçadır.
    void alt_cizgiler_satir_satir()
    {
        YapayBolum y;
        y.ekle(BlokTuru::Paragraf, QStringLiteral("Evvelki zamanlarda muvaffakiyetsizliklerimizden bahsedilirdi ve mahviyetkârlıklarımızdan."));
        const Bolum b = y.bolum();
        const int bas = int(b.metin.indexOf(QStringLiteral("muvaffakiyetsizliklerimizden"))), son = bas + 28;
        bool bolundu = false;
        for (int g = 200; g < 620; g += 20) {
            const EkranSayfasi e = Dizgici(loraAyarlari(g)).diz(b, Bicim::Risale).first();
            QList<qreal> tabanlar;
            const QList<QRectF> r = e.araliginDikdortgenleri(bas, son, &tabanlar);
            const QList<QLineF> c = e.altCizgiler(bas, son);
            QCOMPARE(c.size(), r.size());
            bolundu = bolundu || c.size() == 2;
            const qreal inis = QFontMetricsF(e.parcalar[0].duzen->font()).descent();
            for (qsizetype i = 0; i < c.size(); ++i) {
                QVERIFY(qAbs(c[i].x1() - r[i].left()) < 0.01 && qAbs(c[i].x2() - r[i].right()) < 0.01);
                QCOMPARE(c[i].y1(), c[i].y2());
                QVERIFY(qAbs(c[i].y1() - (tabanlar[i] + inis)) <= 0.5);
                QCOMPARE(c[i].y1(), qRound(c[i].y1()) * 1.0);
                QVERIFY(c[i].y1() + 1 <= r[i].bottom());
            }
        }
        QVERIFY(bolundu);
    }

    void heceleme_gorunen_metinde()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        int tire = 0;
        for (const EkranSayfasi& e : s) {
            for (const SatirParcasi& p : e.parcalar) {
                const QString t = p.duzen->text();
                for (int i = 0; i < t.size(); ++i) {
                    if (t[i] != QChar(yumusakTire))
                        continue;
                    ++tire;
                    QCOMPARE(p.bilgi->ofsetler[i], p.bilgi->ofsetler[i + 1]);   // sonraki harfin ofseti
                    QVERIFY(t[i + 1].isLetter() && t[i - 1].isLetter());
                }
            }
        }
        qInfo("Sözler 3: %d yumuşak tire", tire);
        QVERIFY(tire > 200);
        DizgiAyarlari hecesiz = ayarlar();
        hecesiz.heceleme = false;
        for (const EkranSayfasi& e : Dizgici(hecesiz).diz(b, Bicim::Risale))
            for (const SatirParcasi& p : e.parcalar)
                QVERIFY(!p.duzen->text().contains(QChar(yumusakTire)));
    }

    void heceleme_bosluklari_daraltir()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        DizgiAyarlari hecesiz = ayarlar();
        hecesiz.heceleme = false;
        const double ile = ortalamaEkBosluk(Dizgici(ayarlar()).diz(b, Bicim::Risale));
        const double siz = ortalamaEkBosluk(Dizgici(hecesiz).diz(b, Bicim::Risale));
        DizgiAyarlari dar = ayarlar({486, 520});
        dar.ciftSayfa = true;
        DizgiAyarlari darHecesiz = dar;
        darHecesiz.heceleme = false;
        const double darIle = ortalamaEkBosluk(Dizgici(dar).diz(b, Bicim::Risale));
        const double darSiz = ortalamaEkBosluk(Dizgici(darHecesiz).diz(b, Bicim::Risale));
        qInfo("Sözler 3, sözcük arası ek boşluk ortalaması: 632 px %.2f → %.2f px, 486 px %.2f → %.2f px", siz, ile, darSiz, darIle);
        QVERIFY(siz > 0.5);
        QVERIFY(ile < siz);
        QVERIFY(darIle < darSiz);
    }

    void baslik_degerleri()
    {
        // Risale: gövde yazısı 700; derinlik 1/2/≥3 → 1.2/1.1/1.0 P, satır max(28, 1.25 boy), üst ve alt 12. Bölümün ilk
        // bloğu bölüm adıysa bölüm başlığıdır (40 px, 500, harf aralığı -0.02 em).
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        QMap<int, bool> goruldu;
        bool ustBoslukGoruldu = false;
        for (int i = 0; i < kulliyat().bolumler(sozler).size() && (goruldu.size() < 3 || !ustBoslukGoruldu); ++i) {
            const Bolum b = kulliyat().bolum(sozler, i);
            const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, Bicim::Risale);
            for (const Sayfa& sayfa : b.sayfalar) {
                for (const Blok& blok : sayfa.bloklar) {
                    if (blok.tur != BlokTuru::Baslik)
                        continue;
                    int ham = blok.bas();
                    while (b.metin[ham].isSpace())
                        ++ham;
                    const EkranSayfasi& e = s[sayfaBul(s, ham)];
                    const SatirParcasi* p = parcaBul(e, ham);
                    QVERIFY(p);
                    const QFont f = p->duzen->font();
                    if (&blok == &b.sayfalar.first().bloklar.first() && f.pixelSize() == 40)
                        continue;   // bölüm başlığı (bolum_basligi sınaması)
                    const int d = std::min(blok.derinlik, 3);
                    const int boy[] = {0, 24, 22, 20};
                    QCOMPARE(f.pixelSize(), boy[d]);
                    QCOMPARE(f.family(), QStringLiteral("Literata"));
                    QCOMPARE(f.weight(), 700);
                    QCOMPARE(f.letterSpacing(), 0.0);
                    goruldu[d] = true;
                    for (const auto& [onceki, bu] : ardisikBloklar(e))
                        if (bu == p && govdeParagrafi(*onceki)) {
                            QCOMPARE(bu->sinir().top() - onceki->sinir().bottom(), 12.0);
                            ustBoslukGoruldu = true;
                        }
                }
            }
        }
        QCOMPARE(goruldu.size(), 3);
        QVERIFY(ustBoslukGoruldu);
        const Bolum p = kulliyat().bolum(kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")), 2);
        const QFont baslik = Dizgici(ayarlar()).diz(p, Bicim::Pirlanta).first().parcalar.first().duzen->font();
        QCOMPARE(baslik.letterSpacingType(), QFont::AbsoluteSpacing);
        QVERIFY(qAbs(baslik.letterSpacing() + 0.8) <= 1.0 / 64);   // QFont 26.6 sabit noktalı tutar
    }

    void cift_ve_tek_sayfa_paragraflari()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 18);
        for (const bool cift : {false, true}) {
            DizgiAyarlari a = ayarlar(cift ? QSizeF(486, 520) : QSizeF(632, 560));
            a.ciftSayfa = cift;
            int denenen = 0;
            for (const EkranSayfasi& e : Dizgici(a).diz(b, Bicim::Risale)) {
                for (const auto& [onceki, bu] : ardisikBloklar(e)) {
                    if (!govdeParagrafi(*onceki) || !govdeParagrafi(*bu))
                        continue;
                    QCOMPARE(bu->sinir().top() - onceki->sinir().bottom(), 12.0);
                    QCOMPARE(bu->duzen->lineAt(0).position().x(), 0.0);   // girinti yok (çift sayfada da)
                    QCOMPARE(bu->duzen->lineAt(0).width(), a.kutu.width());
                    ++denenen;
                }
            }
            QVERIFY2(denenen > 5, qPrintable(QStringLiteral("%1: %2 çift").arg(cift).arg(denenen)));
        }
    }

    void iki_yana_kapali_sola_dayali()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        DizgiAyarlari a = ayarlar();
        a.ikiYana = false;
        int satir = 0, girintili = 0;
        for (const EkranSayfasi& e : Dizgici(a).diz(b, Bicim::Risale)) {
            for (const SatirParcasi& p : e.parcalar) {
                if (!govdeParagrafi(p))
                    continue;
                QCOMPARE(p.duzen->textOption().alignment() & Qt::AlignHorizontal_Mask, Qt::AlignLeft);
                for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k, ++satir)
                    if (k < p.duzen->lineCount() - 1 && sagKenar(p.duzen->lineAt(k)) < p.duzen->lineAt(k).width() - 8)
                        ++girintili;
            }
        }
        QVERIFY(satir > 50);
        // Sola dayalı: son olmayan satırların çoğu sağda boşluk bırakır (yaslı dizgide hiçbiri bırakmaz).
        QVERIFY2(girintili > satir / 2, qPrintable(QStringLiteral("%1 / %2").arg(girintili).arg(satir)));
        int yasliGirintili = 0;
        for (const EkranSayfasi& e : Dizgici(ayarlar()).diz(b, Bicim::Risale))
            for (const SatirParcasi& p : e.parcalar)
                if (govdeParagrafi(p))
                    for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k)
                        if (k < p.duzen->lineCount() - 1 && sagKenar(p.duzen->lineAt(k)) < p.duzen->lineAt(k).width() - 8)
                            ++yasliGirintili;
        QCOMPARE(yasliGirintili, 0);
    }

    // Satır sonunda bölünen sözcüğün yumuşak tiresi çizimde "-" olur (glyphRuns, dolayısıyla addTextLayout); satır
    // ortasındaki yumuşak tire görünmez (glif yok ya da genişliksiz).
    void yumusak_tire_satir_sonunda_cizilir()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        int sonda = 0, ortada = 0;
        for (const EkranSayfasi& e : Dizgici(ayarlar()).diz(b, Bicim::Risale)) {
            for (const SatirParcasi& p : e.parcalar) {
                if (!govdeParagrafi(p))
                    continue;
                const QString t = p.duzen->text();
                for (int k = p.ilkSatir; k < p.ilkSatir + p.satirSayisi; ++k) {
                    const QTextLine satir = p.duzen->lineAt(k);
                    const QString yazi = t.mid(satir.textStart(), satir.textLength());
                    const int gercekTire = int(yazi.count(u'-'));
                    const int yumusak = int(yazi.count(QChar(yumusakTire)));
                    const bool sondaTire = yazi.endsWith(QChar(yumusakTire));
                    int tireGlifi = 0;
                    for (const QGlyphRun& g : satir.glyphRuns()) {
                        const quint32 tire = g.rawFont().glyphIndexesForString(QStringLiteral("-")).value(0);
                        QVERIFY(tire != 0);
                        tireGlifi += int(g.glyphIndexes().count(tire));
                    }
                    QCOMPARE(tireGlifi, gercekTire + (sondaTire ? 1 : 0));
                    if (sondaTire)
                        ++sonda;
                    ortada += yumusak - (sondaTire ? 1 : 0);
                }
            }
        }
        qInfo("Sözler 3: satır sonunda %d, satır ortasında %d yumuşak tire", sonda, ortada);
        QVERIFY(sonda > 10);
        QVERIFY(ortada > 100);
    }

    void herkul_souven_govdesi()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 3);
        DizgiAyarlari a = ayarlar();
        a.yazi = GovdeYazisi::HerkulSouven;
        const QList<EkranSayfasi> s = Dizgici(a).diz(b, Bicim::Risale);
        int paragraf = 0;
        for (const EkranSayfasi& e : s) {
            for (const SatirParcasi& p : e.parcalar) {
                if (!govdeParagrafi(p, QStringLiteral("Souvenir Lt BT")))
                    continue;
                QCOMPARE(QFontInfo(p.duzen->font()).styleName(), QStringLiteral("Light"));
                QCOMPARE(p.duzen->textOption().alignment() & Qt::AlignHorizontal_Mask, Qt::AlignJustify);
                ++paragraf;
            }
            QVERIFY2(isaretHatalari(e, b.metin).isEmpty(), qPrintable(isaretHatalari(e, b.metin).join(u' ')));
        }
        QVERIFY(paragraf > 5);
        QVERIFY(s.size() != Dizgici(ayarlar()).diz(b, Bicim::Risale).size() || paragraf > 0);
    }

    // İptal her basılı sayfadan önce sorulur: uygulama büyük bölümün dizgisi bitene dek beklemez. Sonuç boştur.
    void iptal_dizgiyi_sayfa_arasinda_durdurur()
    {
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 0);
        QVERIFY(b.sayfalar.size() > 5);
        qsizetype soru = 0;
        QVERIFY(Dizgici(ayarlar()).diz(b, Bicim::Risale, [&soru] { return ++soru == 3; }).isEmpty());
        QCOMPARE(soru, 3);
        soru = 0;
        QCOMPARE(Dizgici(ayarlar()).diz(b, Bicim::Risale, [&soru] { return ++soru < 0; }).size(),
                 Dizgici(ayarlar()).diz(b, Bicim::Risale).size());
        QCOMPARE(soru, b.sayfalar.size());
    }

    void is_parcaciginda_dizilen_ana_iste_okunur()
    {
        // Düzenler bir iş parçacığında kurulup başka birinde (eşzamanlı olmadan) okunabilir.
        const Bolum b = kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 0);
        const quint64 ana = Dizgici::dizmeSayaci();
        // QThread: QFuture::result() başlamamış işi çağıran iş parçacığında koşturabilir.
        QList<EkranSayfasi> arka;
        quint64 arkaSayac = 0;
        std::unique_ptr<QThread> is(QThread::create([&] {
            arka = Dizgici(ayarlar()).diz(b, Bicim::Risale);
            arkaSayac = Dizgici::dizmeSayaci();
        }));
        is->start();
        QVERIFY(is->wait(30000));
        QCOMPARE(arkaSayac, quint64(1));
        QCOMPARE(Dizgici::dizmeSayaci(), ana);   // sayaç çağıran iş parçacığınındır
        const QList<EkranSayfasi> on = Dizgici(ayarlar()).diz(b, Bicim::Risale);
        QCOMPARE(Dizgici::dizmeSayaci(), ana + 1);
        QCOMPARE(arka.size(), on.size());
        for (qsizetype n = 0; n < std::min<qsizetype>(on.size(), 6); ++n) {
            QCOMPARE(arka[n].parcalar.size(), on[n].parcalar.size());
            for (qreal y = 3; y < 560; y += 17)
                for (qreal x = 2; x < 632; x += 23)
                    QCOMPARE(arka[n].hamKonum({x, y}), on[n].hamKonum({x, y}));
            for (qsizetype i = 0; i < on[n].parcalar.size(); ++i) {
                const SatirParcasi& pa = arka[n].parcalar[i];
                const SatirParcasi& po = on[n].parcalar[i];
                for (int k = po.ilkSatir; k < po.ilkSatir + po.satirSayisi; ++k) {
                    const QList<QGlyphRun> ra = pa.duzen->lineAt(k).glyphRuns();
                    const QList<QGlyphRun> ro = po.duzen->lineAt(k).glyphRuns();
                    QCOMPARE(ra.size(), ro.size());
                    for (qsizetype g = 0; g < ro.size(); ++g) {
                        QCOMPARE(ra[g].glyphIndexes(), ro[g].glyphIndexes());
                        QCOMPARE(ra[g].positions(), ro[g].positions());
                    }
                }
            }
        }
    }

    // Not ve vurgu çapaları, arama ve Anytype kaydı ofsetlere dayanır. Bütün Pırlanta bölümleri tek sayfada dizilir; düz
    // metnin her görünen karakteri ve ofseti, sayfaların basılı sırası, hamBas ve hamSon'u Görev 6b'den önceki dizgininkiyle
    // aynıdır (özet 95f297f'te alındı). Tek sayfada basılı sayfa bölünmez, dizginin eklediği biçim karakterleri (yumuşak
    // tire, LRM, sözcük bağlayıcı) sayılmaz: özet satır kırılımından, yazı tipinden ve Qt sürümünden bağımsızdır.
    void duzmetin_degismez()
    {
        KELAM_YAVAS();
        const DuzmetinOzeti o = duzmetinOzeti(false);
        qInfo("%d bölüm, %lld karakter, özet %s", o.bolum, o.karakter, o.ozet.constData());
        QVERIFY2(o.eslesmeyen.isEmpty(), qPrintable(o.eslesmeyen));
        QCOMPARE(o.bolum, 3490);
        // Görev 9'da yenilendi (724c66ae…f008e1 → e14e22b9…d7f1db → 4d3cca2e…8914e2): 3044, sonra notu başka bölümde
        // olan 235 InDesign/Word/Calibre işareti düz rakam yerine hap oldu; hap "[1]" yerine "1" çizer ve hanelerinin
        // hepsi işaretin başını gösterir. Değişikliğin yalnız bu olduğunu duzmetin_isaretsiz_degismez denetler (işaret
        // karakterleri atlanınca özet Görev 9'dan öncekiyle aynı).
        QCOMPARE(o.ozet, QByteArray("4d3cca2ed1fb00017eef402f40d8482314c66ee4fafa1231c44909ba686914e2"));
    }

    // Görev 9 (O14, O16): duzmetin_degismez'in özeti, dipnot işaretlerinin karakterleri atlanarak. İşaretler bugünkü
    // DipnotIsareti parçaları ve Görev 9'un tanıyacağı InDesign/Word/Calibre işaretleridir (yeniIsaretOgesi, kaynağın
    // HTML'inden). Özet Görev 9'dan önceki kodda (e1f7c6c) alındı: işaretlerin hapa dönmesi metnin geri kalanını ve
    // ofsetlerini değiştirmemelidir.
    void duzmetin_isaretsiz_degismez()
    {
        KELAM_YAVAS();
        const DuzmetinOzeti o = duzmetinOzeti(true);
        qInfo("%d bölüm, %lld karakter, %lld işaret karakteri atlandı, özet %s", o.bolum, o.karakter, o.atlanan, o.ozet.constData());
        QVERIFY2(o.eslesmeyen.isEmpty(), qPrintable(o.eslesmeyen));
        QCOMPARE(o.bolum, 3490);
        QCOMPARE(o.ozet, QByteArray("d5f4db0cc450bfabd21488cf3dc976935bfb471eb588f0288e9b5d9e23428d51"));
    }

    // Görev 9: notu başka bölümde olan kitabın bölümü ilk açılışta bütün kitabı bir kez ayrıştırır (Kulliyat::disNotlar).
    // Soğuk Kulliyat'la bölümün okunması 150 ms'nin (kullanıcının hissettiği eşik) altında kalmalı.
    void baska_bolum_notlu_acilis_150ms_altinda()
    {
        sinama::kulliyatGerek();
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        const qint64 sinir = qEnvironmentVariableIsSet("KELAM_ACILIS_SINIRI_MS")
                                 ? qEnvironmentVariableIntValue("KELAM_ACILIS_SINIRI_MS") / 2
                                 : 150;
        for (const auto& [kimlik, sira] : {std::pair{QStringLiteral("herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170"), 1},
                                           std::pair{QStringLiteral("herkul:pirlanta:hitap-cicekleri-192"), 0}}) {
            SureOlcer sure;
            sure.baslat();
            const Kulliyat soguk(Kaynaklar::herkulKoku());
            const KitapBilgisi k = *soguk.kitap(kimlik);
            const Bolum b = soguk.bolum(k, sira);
            const qint64 okuma = sure.olcu();
            const QList<EkranSayfasi> e = Dizgici(ayarlar()).diz(b, k.bicim);
            const qint64 toplam = sure.olcu();
            qInfo("%s bölüm %d: dış not %lld, okuma %lld ms, toplam %lld ms (duvar %lld, işlemci %lld)", qPrintable(kimlik),
                  sira, b.disNotlar.size(), okuma, toplam, sure.duvarMs(), sure.islemciMs());
            QVERIFY(!b.disNotlar.isEmpty());
            QVERIFY2(toplam < sinir, qPrintable(QStringLiteral("%1 %2: %3 ms (sınır %4)").arg(kimlik).arg(sira).arg(toplam).arg(sinir)));
        }
    }

    void kitap_acilisi_300ms_altinda()
    {
        sinama::kulliyatGerek();
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        // Kendi CTest girdisinde (taze süreç) koşar: külliyat, yazı tipi motorları ve glif önbelleği
        // soğuk. Bölüm -1: kitabın ortası; 24: Sözler'in en büyük bölümü (Yirmi Beşinci Söz).
        // En büyük bölüm ilk sırada: süreçteki ilk ölçüm en soğuk olandır (yazı tipi motorları, books.json).
        const QList<std::pair<QString, int>> kitaplar = {{QStringLiteral("herkul:risale:sozler"), 24},
                                                         {QStringLiteral("herkul:risale:sozler"), -1},
                                                         {QStringLiteral("herkul:pirlanta:sonsuz-nur1-148"), -1},
                                                         // En çok not kopyası alan Pırlanta bölümleri (Karar O10).
                                                         {QStringLiteral("herkul:pirlanta:kalbin-zumrut-tepeleri4-184"), 10},
                                                         {QStringLiteral("herkul:pirlanta:kuranin-altin-ikliminde-165"), 8},
                                                         {QStringLiteral("herkul:dua:ekd"), -1}};
        // Hedef 300 ms geliştirme makinesinde (global kısıt); paylaşımlı ya da yavaş makineler (CI) sınırı
        // KELAM_ACILIS_SINIRI_MS ile gevşetir.
        const qint64 sinir = qEnvironmentVariableIsSet("KELAM_ACILIS_SINIRI_MS")
                                 ? qEnvironmentVariableIntValue("KELAM_ACILIS_SINIRI_MS")
                                 : 300;
        // Ölçü SureOlcer'in (duvar saati ile işlemci süresinin küçüğü): makine yüklüyken duvar saati işten bağımsız uzar.
        for (const auto& [kimlik, istenen] : kitaplar) {
            SureOlcer sure;
            sure.baslat();
            const Kulliyat soguk(Kaynaklar::herkulKoku());
            const KitapBilgisi k = *soguk.kitap(kimlik);
            const int sira = istenen >= 0 ? istenen : int(soguk.bolumler(k).size()) / 2;
            const Bolum b = soguk.bolum(k, sira);
            const qint64 okuma = sure.olcu();
            const QList<EkranSayfasi> s = Dizgici(ayarlar()).diz(b, k.bicim);
            const qint64 toplam = sure.olcu();
            qInfo("%s bölüm %d: %d karakter, %d ekran sayfası, okuma %lld ms, toplam %lld ms (duvar %lld, işlemci %lld)",
                  qPrintable(kimlik), sira, int(b.metin.size()), int(s.size()), okuma, toplam, sure.duvarMs(),
                  sure.islemciMs());
            QVERIFY2(toplam < sinir, qPrintable(QStringLiteral("%1 %2: %3 ms (sınır %4; duvar %5)").arg(kimlik).arg(sira).arg(toplam).arg(sinir).arg(sure.duvarMs())));
        }
        // 24 gerçekten en büyük bölüm (süreden sonra denetlenir).
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        const qsizetype enBuyuk = kulliyat().bolum(sozler, 24).metin.size();
        for (int i = 0; i < kulliyat().bolumler(sozler).size(); ++i)
            QVERIFY(kulliyat().bolum(sozler, i).metin.size() <= enBuyuk);
    }
};

QTEST_MAIN(TstDizgi)
#include "tst_dizgi.moc"
