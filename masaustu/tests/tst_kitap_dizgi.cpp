// Eklenen kitabın dizgisi (paket v2; plan Görev 8): liste, alıntı, altyazı, sayfa işareti, resim, tablo (ızgara ve kart),
// bağlantı. Ölçüler plan R6/R11'den: punto 20, satır 1,8 (L = 36), kutu 600 × 900, sayfalı kip.

#include <QFontInfo>
#include <QTextLayout>
#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/TabloDizgisi.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/MetinKurucu.h"
#include "yardimci/Yavas.h"

#include <QElapsedTimer>
#include <QRegularExpression>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

constexpr qreal P = 20;
constexpr qreal L = 36;   // P × 1,8
constexpr qreal W = 600, H = 900;
const QString v2Kimligi = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;

DizgiAyarlari ayarlar(QSizeF kutu = {W, H})
{
    DizgiAyarlari a;
    a.kutu = kutu;
    a.renk = {.yazi = QColor(0x2A3450), .murekkep = QColor(0x121C3A), .soluk = QColor(0x7A85A3), .vurgu = QColor(0x2D458E),
              .yumusakVurgu = QColor(0xE8ECF8), .vurguCizgisi = QColor(0xCDD5EF), .cizgi = QColor(0xDFE4F2),
              .vurgulu = QColor(0xB91C1C), .anlamCizgisi = QColor(0xFBBF24), .ikincil = QColor(0x4A5470),
              .altyazi = QColor(0x4A5470)};
    return a;
}

QList<EkranSayfasi> diz(const Bolum& b, const DizgiAyarlari& a = ayarlar())
{
    return Dizgici(a).diz(b, Bicim::Kitaplarim);
}

// Yapay bölüm: tek basılı sayfa, bloklar sırasıyla; ardışık bloklar arasında metne "\n" girer (paket gibi değil, ama
// ofsetler bloklar arasında boşluk bırakır: görünen karakter bloklar arası boşluğa eşlenmesin).
struct YapayBolum {
    MetinKurucu m;
    QList<Blok> bloklar;
    int sayac = 0;

    Blok& paragraf(const QString& metin)
    {
        Blok b;
        b.kimlik = u"b_1_%1"_s.arg(sayac++);
        b.yer = int(m.metin().size());
        b.parcalar << m.parca(metin);
        m.atla(u"\n"_s);
        bloklar << b;
        return bloklar.last();
    }
    Blok& madde(const QString& metin, ListeOgesi l)
    {
        Blok& b = paragraf(metin);
        b.liste = l;
        return b;
    }
    Blok& resim(int g, int y, const QString& varlik = u"a.png"_s, const QString& alt = {})
    {
        Blok b;
        b.kimlik = u"b_1_%1"_s.arg(sayac++);
        b.tur = BlokTuru::Resim;
        b.yer = int(m.metin().size());
        b.resim = ResimVerisi{varlik, g, y, alt};
        bloklar << b;
        return bloklar.last();
    }
    Blok& isaret(const QString& etiket)
    {
        Blok b;
        b.kimlik = u"b_1_%1"_s.arg(sayac++);
        b.tur = BlokTuru::SayfaIsareti;
        b.yer = int(m.metin().size());
        b.etiket = etiket;
        bloklar << b;
        return bloklar.last();
    }
    // satirlar × sutunlar tablo; hucre(r, s) hücrenin metni (boşsa hücre metinsiz).
    Blok& tablo(int satirlar, int sutunlar, const std::function<QString(int, int)>& hucre, bool baslikSatiri = false)
    {
        Blok b;
        b.kimlik = u"b_1_%1"_s.arg(sayac++);
        b.tur = BlokTuru::Tablo;
        b.yer = int(m.metin().size());
        auto t = std::make_shared<Tablo>();
        t->sutunSayisi = sutunlar;
        for (int r = 0; r < satirlar; ++r) {
            TabloSatiri s;
            for (int c = 0; c < sutunlar; ++c) {
                TabloHucresi h;
                h.sutun = c;
                h.baslik = baslikSatiri && r == 0;
                const QString metin = hucre(r, c);
                if (!metin.isEmpty())
                    h.parcalar << m.parca(metin);
                s.hucreler << h;
            }
            t->satirlar << s;
        }
        m.atla(u"\n"_s);
        b.tablo = t;
        bloklar << b;
        return bloklar.last();
    }
    Bolum bolum(const QString& baslik = {}) const { return Bolum{0, baslik, {Sayfa{std::nullopt, bloklar, {}}}, m.metin()}; }
};

QString uzunMetin(int sozcuk)
{
    static const QStringList s = {u"ırmak"_s, u"kıyısında"_s, u"söz"_s, u"sürer"_s, u"yol"_s, u"uzar"_s, u"kuşlar"_s, u"susar"_s};
    QStringList l;
    for (int i = 0; i < sozcuk; ++i)
        l << s[i % s.size()];
    return l.join(u' ') + u'.';
}

QString yazi(const SatirParcasi& p)
{
    const QTextLine ilk = p.duzen->lineAt(p.ilkSatir), son = p.duzen->lineAt(p.ilkSatir + p.satirSayisi - 1);
    return dizgiIsaretleriSil(p.duzen->text().mid(ilk.textStart(), son.textStart() + son.textLength() - ilk.textStart()));
}

QString yazi(const SusYazisi& s)
{
    return dizgiIsaretleriSil(s.duzen->text());
}

// Sayfalardaki görünen her karakter bölüm metnindeki kendi karakterine eşlenir (dizginin görünmez eklentileri ve
// daraltılmış boşluklar dışında); ofsetler parça içinde azalmaz.
QStringList esleme(const QList<EkranSayfasi>& sayfalar, const QString& metin)
{
    QStringList hatalar;
    for (const EkranSayfasi& e : sayfalar) {
        for (const SatirParcasi& p : e.parcalar) {
            const QString t = p.duzen->text();
            const QList<int>& o = p.bilgi->ofsetler;
            if (o.size() != t.size() + 1)
                hatalar << u"ofset sayısı %1, metin %2"_s.arg(o.size()).arg(t.size());
            for (qsizetype i = 0; i < t.size(); ++i) {
                if (i > 0 && o[i] < o[i - 1])
                    hatalar << u"ofset geri gidiyor: %1"_s.arg(t);
                const QChar c = t[i];
                if (c.category() == QChar::Other_Format || c == QChar(0x00AD) || c == QChar(0x2028))
                    continue;
                // Dipnot hapının rakamları işaretin başını ("[") gösterir.
                if (std::any_of(p.bilgi->haplar.cbegin(), p.bilgi->haplar.cend(),
                                [&](const Hap& h) { return i >= h.ilk && i < h.ilk + h.adet; }))
                    continue;
                const QChar m = o[i] >= 0 && o[i] < metin.size() ? metin.at(o[i]) : QChar();
                if (c == u' ' ? !m.isSpace() : c != m)
                    hatalar << u"'%1' → %2 ('%3')"_s.arg(c).arg(o[i]).arg(m);
            }
        }
    }
    return hatalar;
}

// Bölüm ofsetini taşıyan parçanın sayfası (yoksa -1).
int parcaninSayfasi(const QList<EkranSayfasi>& sayfalar, int ham)
{
    for (qsizetype n = 0; n < sayfalar.size(); ++n)
        for (const SatirParcasi& p : sayfalar[n].parcalar)
            if (p.hamBas() <= ham && ham < p.hamSon())
                return int(n);
    return -1;
}

const SatirParcasi* parcaBul(const EkranSayfasi& e, int ham)
{
    for (const SatirParcasi& p : e.parcalar)
        if (p.hamBas() <= ham && ham < p.hamSon())
            return &p;
    return nullptr;
}

QString v2Koku()
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s;
}

Bolum v2Bolumu(int sira)
{
    const Kulliyat k(Kaynaklar::herkulKoku(), v2Koku());
    const auto kitap = k.kitap(v2Kimligi);
    if (!kitap)
        qFatal("v2 fikstür kitabı yok");
    return k.bolum(*kitap, sira);
}

const Blok* blokBul(const Bolum& b, const QString& kimlik)
{
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& x : s.bloklar)
            if (x.kimlik == kimlik)
                return &x;
    return nullptr;
}

bool yakin(qreal a, qreal b, qreal pay = 0.01)
{
    return std::abs(a - b) <= pay;
}

void satirYerleriArtan(const EkranSayfasi& e)
{
    for (qsizetype i = 1; i < e.satirYerleri.size(); ++i) {
        QVERIFY2(e.satirYerleri[i].ust >= e.satirYerleri[i - 1].alt - 0.01,
                 qPrintable(u"y: %1 < %2"_s.arg(e.satirYerleri[i].ust).arg(e.satirYerleri[i - 1].alt)));
        QVERIFY2(e.satirYerleri[i].ham >= e.satirYerleri[i - 1].ham,
                 qPrintable(u"ham: %1 < %2"_s.arg(e.satirYerleri[i].ham).arg(e.satirYerleri[i - 1].ham)));
    }
}

}   // namespace

class TstKitapDizgi : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(YaziTipleri::yukle()); }

    // Sıralı madde: "3." süs yazısıdır, metinde ve ofsetlerde yok; girintinin 0,4 em solunda biter. Derinlik 2'nin
    // satırları 2 × 1,6 em'de başlar.
    void liste_isareti_metne_girmez()
    {
        YapayBolum y;
        y.madde(uzunMetin(30), ListeOgesi{true, 3, 1, {}, false});
        y.madde(uzunMetin(30), ListeOgesi{false, 0, 2, {}, false});
        y.madde(u"devamı"_s, ListeOgesi{false, 0, 2, {}, true});
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QCOMPARE(s.size(), 1);
        const EkranSayfasi& e = s.first();
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        QCOMPARE(e.parcalar.size(), 3);
        for (const SatirParcasi& p : e.parcalar)
            QVERIFY(!yazi(p).contains(u"3."_s) && !yazi(p).contains(u'◦'));
        QStringList isaretler;
        for (const SusYazisi& x : e.susYazilari)
            isaretler << yazi(x);
        QCOMPARE(isaretler, (QStringList{u"3."_s, u"◦"_s}));   // devam maddesinde işaret yok
        const SatirParcasi& ilk = e.parcalar[0];
        QCOMPARE(ilk.konum.x(), 1.6 * P);
        const SusYazisi& uc = e.susYazilari[0];
        const qreal ilkSatirX = ilk.konum.x() + ilk.duzen->lineAt(0).naturalTextRect().left();
        const qreal isaretSagi = uc.konum.x() + uc.duzen->lineAt(0).naturalTextWidth();
        QVERIFY2(isaretSagi < ilkSatirX, qPrintable(u"%1 ≥ %2"_s.arg(isaretSagi).arg(ilkSatirX)));
        QVERIFY(yakin(isaretSagi, ilk.konum.x() - 0.4 * P, 0.5));
        // İşaret ilk satırın taban çizgisinde.
        const qreal taban = ilk.konum.y() + ilk.duzen->lineAt(0).y() + ilk.duzen->lineAt(0).ascent();
        QVERIFY(yakin(uc.konum.y() + uc.duzen->lineAt(0).ascent(), taban, 0.5));
        for (int i : {1, 2}) {
            const SatirParcasi& p = e.parcalar[i];
            QCOMPARE(p.konum.x(), 2 * 1.6 * P);
            QVERIFY(p.sinir().right() <= W + 0.01);   // girinti genişlikten düşer
            QVERIFY(p.bilgi->satirlar.first().width() <= W - 2 * 1.6 * P + 0.01);
        }
        QVERIFY(e.parcalar[1].satirSayisi > 1);
    }

    // A2 I2 (M4, Android `liste_maddeleri_siki` ile aynı): aynı listenin ardışık maddeleri arası paragraf aralığının yarısı;
    // listenin başı ve sonu tam aralık; araya giren başlık (ya da resim, tablo) sıkılığı bozar.
    void liste_maddeleri_siki()
    {
        YapayBolum y;
        y.paragraf(u"Birinci paragraf."_s);
        y.paragraf(u"İkinci paragraf."_s);
        y.madde(u"Bir."_s, ListeOgesi{false, 0, 1, {}, false});
        y.madde(u"İki."_s, ListeOgesi{false, 0, 1, {}, false});
        y.madde(u"Alt madde."_s, ListeOgesi{true, 1, 2, {}, false});
        y.paragraf(u"Listeden sonra."_s);
        y.madde(u"Yeni liste."_s, ListeOgesi{false, 0, 1, {}, false});
        y.paragraf(u"Ara başlık"_s).tur = BlokTuru::Baslik;
        y.madde(u"Başlıktan sonra."_s, ListeOgesi{false, 0, 1, {}, false});
        const QList<EkranSayfasi> s = diz(y.bolum());
        QCOMPARE(s.size(), 1);
        const QList<SatirParcasi>& p = s.first().parcalar;
        QCOMPARE(p.size(), 9);
        const auto ara = [&](int i) { return p[i].sinir().top() - p[i - 1].sinir().bottom(); };
        const qreal tam = ara(1);   // iki paragraf arası
        QVERIFY(tam > 1);
        QVERIFY2(yakin(ara(2), tam), qPrintable(u"liste başı %1 ≠ %2"_s.arg(ara(2)).arg(tam)));
        QVERIFY2(yakin(ara(3), tam / 2), qPrintable(u"madde arası %1 ≠ %2"_s.arg(ara(3)).arg(tam / 2)));
        QVERIFY2(yakin(ara(4), tam / 2), qPrintable(u"alt madde %1 ≠ %2"_s.arg(ara(4)).arg(tam / 2)));
        QVERIFY2(yakin(ara(5), tam), qPrintable(u"liste sonu %1 ≠ %2"_s.arg(ara(5)).arg(tam)));
        QVERIFY2(yakin(ara(6), tam), qPrintable(u"yeni liste %1 ≠ %2"_s.arg(ara(6)).arg(tam)));
        QVERIFY2(ara(8) > tam / 2 + 0.5, qPrintable(u"başlıktan sonraki madde %1"_s.arg(ara(8))));
    }

    // Alıntı: 1,2 em girinti, 0,4 em'de 2 px dikey çizgi bloğun ilk satırının üstünden son satırının altına.
    void alinti_cizgisi()
    {
        YapayBolum y;
        y.paragraf(u"Önce düz bir söz."_s);
        y.paragraf(uzunMetin(40)).alinti = true;
        const QList<EkranSayfasi> s = diz(y.bolum());
        QCOMPARE(s.size(), 1);
        const EkranSayfasi& e = s.first();
        const SatirParcasi& p = e.parcalar[1];
        QCOMPARE(p.konum.x(), 1.2 * P);
        QVERIFY(p.satirSayisi > 1);
        QCOMPARE(e.cizgiler.size(), 1);
        const SusCizgisi& c = e.cizgiler.first();
        QCOMPARE(c.kalinlik, 2.0);
        QCOMPARE(c.cizgi.x1(), 0.4 * P);
        QCOMPARE(c.cizgi.x2(), 0.4 * P);
        QVERIFY(yakin(c.cizgi.y1(), p.sinir().top()));
        QVERIFY(yakin(c.cizgi.y2(), p.sinir().bottom()));
        // Alıntıdaki madde: alıntı + liste girintisi; çizgi yerinde.
        YapayBolum z;
        z.paragraf(u"Alıntı."_s).alinti = true;
        z.madde(u"Alıntıdaki madde."_s, ListeOgesi{true, 1, 1, {}, false}).alinti = true;
        const EkranSayfasi f = diz(z.bolum()).first();
        QCOMPARE(f.parcalar[1].konum.x(), 1.2 * P + 1.6 * P);
        QCOMPARE(f.cizgiler.size(), 1);   // bitişik alıntılar tek çizgi
        QVERIFY(yakin(f.cizgiler.first().cizgi.y2(), f.parcalar[1].sinir().bottom()));
    }

    // Altyazı: 0,85 em, satırları ortalı; li içindeki altyazı (caption + listItem) işaretsiz ve girintisiz.
    void altyazi_kucuk_ortali()
    {
        YapayBolum y;
        y.paragraf(uzunMetin(30)).altyazi = true;
        Blok& li = y.madde(u"Şekil 2. Liste içindeki resmin altyazısı"_s, ListeOgesi{true, 2, 1, {}, false});
        li.altyazi = true;
        const EkranSayfasi e = diz(y.bolum()).first();
        QVERIFY(e.susYazilari.isEmpty());
        for (const SatirParcasi& p : e.parcalar) {
            QCOMPARE(p.duzen->font().pixelSize(), qRound(0.85 * P));
            QCOMPARE(p.konum.x(), 0.0);
            const qreal genislik = p.bilgi->satirlar.first().width();
            for (int k = 0; k < p.duzen->lineCount(); ++k) {
                const QRectF r = p.duzen->lineAt(k).naturalTextRect();
                QVERIFY2(yakin(r.center().x(), genislik / 2, 1), qPrintable(u"satır %1: %2"_s.arg(k).arg(r.center().x())));
            }
        }
        QVERIFY(e.parcalar.first().satirSayisi > 1);
        // Ruling B34: altyazı okunur soluk rolüyle (renk.altyazi; normal metin karşıtlığı), süs soluğuyla değil; eğik de.
        for (const SatirParcasi& p : e.parcalar) {
            const QList<QTextLayout::FormatRange> bicim = p.duzen->formats();
            QVERIFY(!bicim.isEmpty());
            for (const QTextLayout::FormatRange& b : bicim)
                QCOMPARE(b.format.foreground().color(), ayarlar().renk.altyazi);
        }
    }

    // Sayfa işareti: "— 85 —" soluk süs yazısı; sayfanın ofsetleri ve etkinleri işaretsiz dizgiyle aynı.
    void sayfa_isareti_metinsiz()
    {
        YapayBolum y;
        y.paragraf(u"Birinci söz."_s);
        y.isaret(u"85"_s);
        y.paragraf(u"İkinci söz."_s);
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QCOMPARE(s.size(), 1);
        const EkranSayfasi& e = s.first();
        QCOMPARE(e.susYazilari.size(), 1);
        QCOMPARE(yazi(e.susYazilari.first()), u"— 85 —"_s);
        QVERIFY(e.susYazilari.first().soluk);
        const qreal orta = e.susYazilari.first().konum.x() + e.susYazilari.first().duzen->lineAt(0).naturalTextWidth() / 2;
        QVERIFY(yakin(orta, W / 2, 1));
        // İşaret iki paragrafın arasında.
        QVERIFY(e.susYazilari.first().konum.y() > e.parcalar[0].sinir().bottom());
        QVERIFY(e.susYazilari.first().konum.y() < e.parcalar[1].sinir().top());
        Bolum isaretsiz = b;
        isaretsiz.sayfalar[0].bloklar.removeAt(1);
        const EkranSayfasi f = diz(isaretsiz).first();
        QCOMPARE(e.hamBas, f.hamBas);
        QCOMPARE(e.hamSon, f.hamSon);
        QCOMPARE(e.etkinler.size(), f.etkinler.size());
        QCOMPARE(e.satirYerleri.size(), f.satirYerleri.size());
        for (qsizetype i = 0; i < e.satirYerleri.size(); ++i)
            QCOMPARE(e.satirYerleri[i].ham, f.satirYerleri[i].ham);
    }

    // Görev 14: PDF sayfasının denetim işareti (kontrol) "— 85 —"un altında soluk, ortalı metindir (SAYFA_KONTROL).
    // Metne girmez: ofsetler, satır yerleri ve etkinler işaretsiz dizgiyle aynı. Basılınca aslı açılsın diye kutusu ve
    // PDF sayfası asilIsaretleri'nde; kutu dokunma hedefi kadar yüksek (en az 24 px) ve yazıyı kapsar.
    void kontrol_isareti_metinsiz()
    {
        YapayBolum y;
        y.paragraf(u"Birinci söz."_s);
        Blok& i = y.isaret(u"85"_s);
        i.kaynakSayfa = 97;
        i.denetim = SayfaDenetimi::Kontrol;
        y.paragraf(u"İkinci söz."_s);
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QCOMPARE(s.size(), 1);
        const EkranSayfasi& e = s.first();
        QCOMPARE(e.susYazilari.size(), 2);
        const SusYazisi& etiket = e.susYazilari[0];
        const SusYazisi& not_ = e.susYazilari[1];
        QCOMPARE(yazi(etiket), u"— 85 —"_s);
        QCOMPARE(yazi(not_), KitapMetinleri::SAYFA_KONTROL);
        QVERIFY(not_.soluk);
        // Etiketin altında, ortalı (satırın ortası kutunun ortasında).
        QVERIFY(not_.konum.y() >= etiket.konum.y() + etiket.duzen->lineAt(0).height() - 0.5);
        const QTextLine l = not_.duzen->lineAt(0);
        const qreal ortaX = not_.konum.x() + l.naturalTextRect().center().x();   // hizalama payı naturalTextRect'te
        QVERIFY2(yakin(ortaX, W / 2, 1.5), qPrintable(u"%1"_s.arg(ortaX)));
        // Yazının rengi gövdeninkinden soluk, ama süs yazısı soluğu (cokSoluk) değil: küçük yazıda okunur renk.
        const QList<QTextLayout::FormatRange> bicim = not_.duzen->formats();
        QVERIFY(!bicim.isEmpty());
        QCOMPARE(bicim.first().format.foreground().color(), ayarlar().renk.ikincil);
        // İsabet kutusu: sayfası 97, yazıyı kapsar, iki paragrafın arasında.
        QCOMPARE(e.asilIsaretleri.size(), 1);
        const AsilIsareti& a = e.asilIsaretleri.first();
        QCOMPARE(a.sayfa, 97);
        QVERIFY(a.kutu.height() >= 24);
        const QPointF orta(ortaX, not_.konum.y() + l.y() + l.height() / 2);
        QVERIFY(a.kutu.contains(orta));
        QVERIFY(a.kutu.top() >= e.parcalar[0].sinir().bottom() - 0.5);
        QVERIFY(a.kutu.bottom() <= e.parcalar[1].sinir().top() + 0.5);
        // Metne girmez.
        Bolum isaretsiz = b;
        isaretsiz.sayfalar[0].bloklar.removeAt(1);
        const EkranSayfasi f = diz(isaretsiz).first();
        QCOMPARE(e.hamBas, f.hamBas);
        QCOMPARE(e.hamSon, f.hamSon);
        QCOMPARE(e.etkinler.size(), f.etkinler.size());
        QCOMPARE(e.satirYerleri.size(), f.satirYerleri.size());
        for (qsizetype k = 0; k < e.satirYerleri.size(); ++k)
            QCOMPARE(e.satirYerleri[k].ham, f.satirYerleri[k].ham);
        QVERIFY(esleme(s, b.metin).isEmpty());
        // Tamam işaretinin isabeti yok (yalnız "— 85 —").
        YapayBolum t;
        t.paragraf(u"Birinci söz."_s);
        t.isaret(u"85"_s).kaynakSayfa = 97;
        const EkranSayfasi g = diz(t.bolum()).first();
        QCOMPARE(g.susYazilari.size(), 1);
        QVERIFY(g.asilIsaretleri.isEmpty());
    }

    // T17'nin kararı: boş etiketli Tamam işareti hiç yer kaplamaz ("—  —" çizilmez); boş etiketli kontrol işaretinde
    // yalnız denetim satırı çizilir.
    void bos_isaret_yer_kaplamaz()
    {
        YapayBolum y;
        y.paragraf(u"Birinci söz."_s);
        y.isaret(QString()).kaynakSayfa = 4;
        y.isaret(u"   "_s).kaynakSayfa = 5;
        y.paragraf(u"İkinci söz."_s);
        const Bolum b = y.bolum();
        const EkranSayfasi e = diz(b).first();
        QVERIFY(e.susYazilari.isEmpty());
        QVERIFY(e.asilIsaretleri.isEmpty());
        Bolum isaretsiz = b;
        isaretsiz.sayfalar[0].bloklar.remove(1, 2);
        const EkranSayfasi f = diz(isaretsiz).first();
        QCOMPARE(e.yukseklik, f.yukseklik);
        QCOMPARE(e.parcalar[1].sinir().top(), f.parcalar[1].sinir().top());

        YapayBolum k;
        k.paragraf(u"Birinci söz."_s);
        Blok& i = k.isaret(QString());
        i.kaynakSayfa = 6;
        i.denetim = SayfaDenetimi::Kontrol;
        k.paragraf(u"İkinci söz."_s);
        const EkranSayfasi g = diz(k.bolum()).first();
        QCOMPARE(g.susYazilari.size(), 1);
        QCOMPARE(yazi(g.susYazilari.first()), KitapMetinleri::SAYFA_KONTROL);
        QCOMPARE(g.asilIsaretleri.size(), 1);
        QCOMPARE(g.asilIsaretleri.first().sayfa, 6);
    }

    // S12: taranmış kitapta (DizgiAyarlari::taranmis) `denetlenemedi` işareti çizilmez (sayfaların çoğu öyledir; kitap
    // başına PDF_TARANMIS bir kez söylenir); `kontrol` yine çizilir. Taranmamış kitapta SAYFA_DENETLENEMEDI çizilir.
    void taranmis_kitapta_denetlenemedi_cizilmez()
    {
        YapayBolum y;
        y.paragraf(u"Birinci söz."_s);
        Blok& d = y.isaret(u"2"_s);
        d.kaynakSayfa = 2;
        d.denetim = SayfaDenetimi::Denetlenemedi;
        y.paragraf(u"İkinci söz."_s);
        Blok& k = y.isaret(u"3"_s);
        k.kaynakSayfa = 3;
        k.denetim = SayfaDenetimi::Kontrol;
        y.paragraf(u"Üçüncü söz."_s);
        const Bolum b = y.bolum();

        const auto yazilar = [](const EkranSayfasi& e) {
            QStringList l;
            for (const SusYazisi& x : e.susYazilari)
                l << yazi(x);
            return l;
        };
        const EkranSayfasi acik = diz(b).first();
        QCOMPARE(yazilar(acik), (QStringList{u"— 2 —"_s, KitapMetinleri::SAYFA_DENETLENEMEDI, u"— 3 —"_s,
                                             KitapMetinleri::SAYFA_KONTROL}));
        QCOMPARE(acik.asilIsaretleri.size(), 2);
        QCOMPARE(acik.asilIsaretleri[0].sayfa, 2);
        QCOMPARE(acik.asilIsaretleri[1].sayfa, 3);

        DizgiAyarlari a = ayarlar();
        a.taranmis = true;
        const EkranSayfasi taranmis = diz(b, a).first();
        QCOMPARE(yazilar(taranmis), (QStringList{u"— 2 —"_s, u"— 3 —"_s, KitapMetinleri::SAYFA_KONTROL}));
        QCOMPARE(taranmis.asilIsaretleri.size(), 1);
        QCOMPARE(taranmis.asilIsaretleri.first().sayfa, 3);
        QVERIFY(taranmis.yukseklik < acik.yukseklik);
        QCOMPARE(taranmis.hamBas, acik.hamBas);
        QCOMPARE(taranmis.hamSon, acik.hamSon);
    }

    // Bölümü bekleyen (kaynakSayfa'sı 0) işaretin denetim satırı çizilir ama basılmaz (Android: sourcePage 0 dokunulmaz).
    void kaynak_sayfasiz_isaret_basilmaz()
    {
        YapayBolum y;
        y.paragraf(u"Birinci söz."_s);
        y.isaret(u"9"_s).denetim = SayfaDenetimi::Kontrol;
        const EkranSayfasi e = diz(y.bolum()).first();
        QCOMPARE(e.susYazilari.size(), 2);
        QVERIFY(e.asilIsaretleri.isEmpty());
    }

    void resim_kutusu()
    {
        {
            YapayBolum y;
            y.resim(800, 400);
            y.resim(100, 50);
            const EkranSayfasi e = diz(y.bolum()).first();
            QCOMPARE(e.resimler.size(), 2);
            QCOMPARE(e.resimler[0].kutu.size(), QSizeF(600, 300));
            QCOMPARE(e.resimler[0].kutu.left(), 0.0);
            QCOMPARE(e.resimler[1].kutu.size(), QSizeF(100, 50));
            QCOMPARE(e.resimler[1].kutu.left(), 250.0);
            QCOMPARE(e.resimler[1].varlik, u"a.png"_s);
            QCOMPARE(e.resimler[0].blok, u"b_1_0"_s);
            QVERIFY(e.resimler[1].kutu.top() >= e.resimler[0].kutu.bottom());
        }
        {
            YapayBolum y;
            y.resim(600, 2000);
            DizgiAyarlari a = ayarlar();
            a.resimSiniri = 900;
            const EkranSayfasi e = diz(y.bolum(), a).first();
            QCOMPARE(e.resimler.first().kutu.size(), QSizeF(270, 900));
            QCOMPARE(e.resimler.first().kutu.left(), 165.0);
            // Sınır verilmese de sayfalı kipte resim kutudan yüksek dizilmez.
            QCOMPARE(diz(y.bolum()).first().resimler.first().kutu.size(), QSizeF(270, 900));
        }
        {
            // 700 px'lik resimden sonra kalan yer (900 − 700 − ara) 300 px'lik resme yetmez: sonraki sayfanın başında.
            YapayBolum y;
            y.resim(600, 700);
            y.resim(600, 300);
            const QList<EkranSayfasi> s = diz(y.bolum());
            QCOMPARE(s.size(), 2);
            QCOMPARE(s[1].resimler.size(), 1);
            QCOMPARE(s[1].resimler.first().kutu.top(), 0.0);
            QCOMPARE(s[1].hamBas, s[0].hamSon);   // metinsiz yaprak
            // Kaydırmalıda bölünmez.
            DizgiAyarlari a = ayarlar({W, 0});
            a.kaydirmali = true;
            QCOMPARE(diz(y.bolum(), a).size(), 1);
        }
    }

    // Yer tutucu: sütun genişliğinde, 3 satır yüksekliğinde; ortasında "Resim gösterilemiyor" ve alt.
    void yer_tutucu_resim()
    {
        YapayBolum y;
        y.paragraf(u"Kayıp resim aşağıda."_s);
        y.resim(0, 0, QString(), u"Çözülemeyen harita"_s);
        const EkranSayfasi e = diz(y.bolum()).first();
        QCOMPARE(e.resimler.size(), 1);
        const ResimYeri& r = e.resimler.first();
        QCOMPARE(r.kutu.size(), QSizeF(W, 3 * L));
        QCOMPARE(r.alt, u"Çözülemeyen harita"_s);
        QVERIFY(r.varlik.isEmpty());
        QVERIFY(r.yerTutucuYazisi);
        const QString t = dizgiIsaretleriSil(r.yerTutucuYazisi->text());
        QVERIFY2(t.contains(u"Resim gösterilemiyor"_s) && t.contains(u"Çözülemeyen harita"_s), qPrintable(t));
        // Yazı kutunun içinde.
        const QRectF sinir = r.yerTutucuYazisi->boundingRect().translated(r.kutu.topLeft() + r.yerTutucuKonumu);
        QVERIFY2(r.kutu.adjusted(-0.5, -0.5, 0.5, 0.5).contains(sinir), qPrintable(u"%1,%2 %3×%4"_s.arg(sinir.x()).arg(sinir.y()).arg(sinir.width()).arg(sinir.height())));
        QCOMPARE(e.hamSon, diz(y.bolum()).first().hamSon);
    }

    // R13 (Görev 9): varlık yolu çözülemezse (dosya yok, bağ, geçersiz ad) resim yer tutucudur; çözülürse kendi boyunda,
    // yolu ResimYeri'nde (çizen yeniden diske bakmaz).
    void varlik_cozulemezse_yer_tutucu()
    {
        YapayBolum y;
        y.resim(100, 50, QString(64, u'a') + u".png"_s, u"Kayıp"_s);
        DizgiAyarlari a = ayarlar();
        QStringList sorulan;
        a.varlikYolu = [&](const QString& v) { sorulan << v; return QString(); };
        const ResimYeri r = diz(y.bolum(), a).first().resimler.first();
        QCOMPARE(sorulan, QStringList{QString(64, u'a') + u".png"_s});
        QCOMPARE(r.kutu.size(), QSizeF(W, 3 * L));
        QVERIFY(r.varlik.isEmpty() && r.yol.isEmpty());
        QVERIFY(r.yerTutucuYazisi);
        a.varlikYolu = [](const QString& v) { return u"/kok/u-x/assets/"_s + v; };
        const ResimYeri c = diz(y.bolum(), a).first().resimler.first();
        QCOMPARE(c.kutu.size(), QSizeF(100, 50));
        QCOMPARE(c.yol, u"/kok/u-x/assets/"_s + QString(64, u'a') + u".png"_s);
        QCOMPARE(c.varlik, QString(64, u'a') + u".png"_s);
    }

    // Sütun sınırları: R11 sutunGenislikleri'nin toplamları (tam piksele yuvarlı); tek sütunlu hücre yoksa enAzSinir.
    void sutun_sinirlari_kurala_uyar()
    {
        Tablo t;
        t.sutunSayisi = 3;
        TabloHucresi a, b, c, genis;
        b.sutun = 1;
        c.sutun = 2;
        genis.sutunAyir = 3;
        t.satirlar << TabloSatiri{{a, b, c}} << TabloSatiri{{genis}};
        const tablo::Olculer o{8, 5, 60, 240};
        const QList<tablo::HucreOlcusu> olcu{{30, 50}, {90, 400}, {10, 20}, {500, 900}};
        const auto s = tablo::sutunSinirlari(t, olcu, W, o);
        QVERIFY(s);
        const auto w = cizim::sutunGenislikleri({60, 106, 60}, {66, 416, 60}, W, 60, 240);
        QVERIFY(w);
        QList<qreal> beklenen{0};
        for (const qreal x : *w)
            beklenen << std::round(beklenen.last() + x);
        QCOMPARE(*s, beklenen);
        QVERIFY(!tablo::sutunSinirlari(t, olcu, 170, o));   // Σa = 226 > 170: kart
    }

    // Fikstür tablosu (b_3_3, 3 sütun, colspan ve rowspan'lı) 600 px'e sığar: hücreler sütun sınırlarında, isabet ve
    // aralık hücrede, başlık hücreleri dolgulu, her tablo satırı tek SatirYeri.
    void tablo_izgara()
    {
        const Bolum b = v2Bolumu(2);
        const QList<EkranSayfasi> s = diz(b);
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        const Blok* tb = blokBul(b, u"b_3_3"_s);
        QVERIFY(tb && tb->tablo);
        const Tablo& t = *tb->tablo;
        const int sayfa = parcaninSayfasi(s, tb->bas());
        QVERIFY(sayfa >= 0);
        const EkranSayfasi& e = s[sayfa];
        const qreal bosluk = 0.4 * P;
        // Kutudan dar tablo ortalı: tablonun solu = en soldaki hücre yazısının x'i − iç boşluk.
        qreal tabloSolu = W;
        for (const TabloSatiri& satir : t.satirlar)
            for (const TabloHucresi& hc : satir.hucreler)
                if (hc.sutun == 0 && !hc.parcalar.isEmpty())
                    if (const SatirParcasi* p = parcaBul(e, hc.parcalar.first().bas))
                        tabloSolu = std::min(tabloSolu, p->konum.x() - bosluk);
        QMap<int, qreal> sol;   // sütun → sol sınır (tablonun solundan)
        QList<const SatirParcasi*> hucreParcalari;
        for (const TabloSatiri& satir : t.satirlar) {
            for (const TabloHucresi& hc : satir.hucreler) {
                if (hc.parcalar.isEmpty())
                    continue;
                const SatirParcasi* p = parcaBul(e, hc.parcalar.first().bas);
                QVERIFY2(p, qPrintable(hc.parcalar.first().metin));
                hucreParcalari << p;
                const qreal x = p->konum.x() - bosluk - tabloSolu;
                QVERIFY2(x == std::round(x), qPrintable(QString::number(x)));
                if (sol.contains(hc.sutun))
                    QCOMPARE(x, sol[hc.sutun]);
                sol[hc.sutun] = x;
            }
        }
        QCOMPARE(sol.keys(), (QList<int>{0, 1, 2}));
        QCOMPARE(sol[0], 0.0);
        const SatirParcasi* deger = hucreParcalari[1];   // başlıkta "değer" (colspan 2)
        const qreal sag = sol[1] + deger->bilgi->satirlar.first().width() + 2 * bosluk;
        QVERIFY(sag <= W);
        // Tablo 600 px'e tek satırlarıyla sığar (Σc ≤ W): sütun = max(3 em, en uzun tek satır + 2 × iç boşluk), sınırlar
        // bunların yuvarlanmış toplamları (ölçü tam piksele yukarı yuvarlı, 1 px paylı); tablo ortalı.
        QMap<int, qreal> enCok;
        qsizetype sira = 0;
        for (const TabloSatiri& satir : t.satirlar) {
            for (const TabloHucresi& hc : satir.hucreler) {
                if (hc.parcalar.isEmpty())
                    continue;
                const SatirParcasi* p = hucreParcalari[sira++];
                if (hc.sutunAyir != 1)
                    continue;
                for (int k = 0; k < p->duzen->lineCount(); ++k)
                    enCok[hc.sutun] = std::max(enCok.value(hc.sutun), p->duzen->lineAt(k).naturalTextWidth());
            }
        }
        QList<qreal> beklenen{0};
        qreal toplam = 0;
        for (int c = 0; c < 3; ++c) {
            toplam += std::max(3 * P, std::ceil(enCok.value(c)) + 1 + 2 * bosluk);
            beklenen << std::round(toplam);
        }
        QCOMPARE((QList<qreal>{sol[0], sol[1], sol[2], sag}), beklenen);
        QVERIFY(sol[1] > 3 * P);   // "güneş" 3 em'den geniş
        QCOMPARE(tabloSolu, std::round((W - sag) / 2));
        // Tek satıra sığan hücre yazısı tek satırdır (yuvarlama son sözcüğü alt satıra düşürmez).
        for (const SatirParcasi* p : hucreParcalari)
            QVERIFY2(p->duzen->lineCount() == 1 || yazi(*p).contains(u"gündüz"_s), qPrintable(yazi(*p)));
        // Isabet: ikinci hücrenin içindeki nokta o hücrenin ofsetini verir.
        const QRectF yer = deger->duzen->lineAt(0).naturalTextRect().translated(deger->konum);
        const std::optional<int> ham = e.hamKonum(yer.center());
        const Parca& dp = t.satirlar[0].hucreler[1].parcalar.first();
        QVERIFY(ham && *ham >= dp.bas && *ham < dp.son());
        // Birinci ve ikinci hücreyi kapsayan aralık iki hücrede de dikdörtgen verir.
        const Parca& ap = t.satirlar[0].hucreler[0].parcalar.first();
        const QList<QRectF> d = e.araliginDikdortgenleri(ap.bas, dp.son());
        const auto kesisir = [&](const SatirParcasi* p) {
            return std::any_of(d.cbegin(), d.cend(), [&](const QRectF& r) { return r.intersects(p->sinir()); });
        };
        QVERIFY(kesisir(hucreParcalari[0]) && kesisir(deger));
        QCOMPARE(d.size(), 2);
        // Başlık hücreleri dolgulu.
        QCOMPARE(e.dolgular.size(), 2);
        for (int i : {0, 1})
            QVERIFY(std::any_of(e.dolgular.cbegin(), e.dolgular.cend(),
                                [&](const QRectF& r) { return r.contains(hucreParcalari[i]->sinir().center()); }));
        // Çizgiler: tablonun dış çerçevesi ve iç sınırlar 1 px, tam piksel ortasında; tablonun içinde. Sayfanın öteki
        // çizgisi alıntılarınki (b_3_8–b_3_10 bitişik: tek, 2 px).
        int tabloCizgisi = 0, alinti = 0;
        const QRectF tabloKutusu(tabloSolu, hucreParcalari.first()->sinir().top() - P, sag, 1000);
        for (const SusCizgisi& c : e.cizgiler) {
            if (c.kalinlik == 2) {
                ++alinti;
                continue;
            }
            QCOMPARE(c.kalinlik, 1.0);
            ++tabloCizgisi;
            const qreal sabit = c.cizgi.x1() == c.cizgi.x2() ? c.cizgi.x1() : c.cizgi.y1();
            QCOMPARE(sabit - std::floor(sabit), 0.5);
            QVERIFY(tabloKutusu.contains(c.cizgi.p1()) && tabloKutusu.contains(c.cizgi.p2()));
        }
        QVERIFY(tabloCizgisi >= 8);   // 6 satır sınırı ve 4 sütun sınırı (birleşmiş parçalar)
        QCOMPARE(alinti, 1);
        // Her tablo satırı tek SatirYeri (5 satır, hepsi metinli); sayfanın satır yerleri artan.
        int tabloSatiri = 0;
        const int tabloBas = tb->bas(), tabloSon = tb->son();
        for (const SatirYeri& y : e.satirYerleri)
            tabloSatiri += y.ham >= tabloBas && y.ham < tabloSon;
        QCOMPARE(tabloSatiri, 5);
        satirYerleriArtan(e);
        // Hücredeki dipnot hapı hücrenin içinde.
        bool hapVar = false;
        for (const Hap& hp : e.haplar) {
            if (hp.bas >= tabloBas && hp.bas < tabloSon) {
                hapVar = true;
                QVERIFY(hp.kutu.left() >= tabloSolu + sol[1] && hp.kutu.right() <= tabloSolu + sol[2] + 1);
            }
        }
        QVERIFY(hapVar);
    }

    // 60 satırlık tablo sayfalı kipte birden çok sayfaya satır sınırından bölünür; her hücre ofseti kendi sayfasında.
    void tablo_satir_sinirindan_bolunur()
    {
        YapayBolum y;
        y.paragraf(u"Tablodan önce."_s);
        const Blok& tb = y.tablo(60, 3, [](int r, int c) { return u"satır %1 hücre %2"_s.arg(r).arg(c); }, true);
        const Blok tablo = tb;
        y.paragraf(u"Tablodan sonra."_s);
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QVERIFY(s.size() > 1);
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        for (qsizetype n = 0; n < s.size(); ++n) {
            satirYerleriArtan(s[n]);
            for (const SatirYeri& sy : s[n].satirYerleri)
                QVERIFY(sy.alt <= H + 0.01);
            for (const SatirParcasi& p : s[n].parcalar)
                QVERIFY(p.sinir().bottom() <= H + 0.01);
            if (n > 0)
                QVERIFY(s[n].hamBas > s[n - 1].hamBas);
        }
        for (const TabloSatiri& satir : tablo.tablo->satirlar) {
            QSet<int> sayfalar;
            for (const TabloHucresi& hc : satir.hucreler) {
                const int ham = hc.parcalar.first().bas;
                const int n = parcaninSayfasi(s, ham);
                QVERIFY(n >= 0);
                sayfalar << n;
                // Konum: ofsetin sayfası hücrenin sayfası; yazılıp geri yüklenen konum da aynı ofset.
                QCOMPARE(sayfaBul(s, ham), n);
                const QString k = konum::olustur(b, ham, 0, 1);
                QCOMPARE(konum::coz(b.metin, konum::geriYukle(k, 0.5, 1).konumJson), std::optional<int>(ham));
            }
            QCOMPARE(sayfalar.size(), 1);
        }
        // Bölünen tablonun her parçası kendi çerçevesiyle: sayfanın çizgileri sayfanın içinde.
        for (const EkranSayfasi& e : s)
            for (const SusCizgisi& c : e.cizgiler)
                QVERIFY(c.cizgi.y1() >= 0 && c.cizgi.y2() <= H);
    }

    // 20 sütun 600 px'e sığmaz: kart düzeni. Başlık satırı sütun şeridi (R19), veri hücreleri tam genişlikte alt alta,
    // kartlar arasında tam genişlik çizgi; metin sırası ve ofsetler ızgaradakiyle aynı (geniş kutuda ızgara).
    void tablo_kart_duzeni()
    {
        YapayBolum y;
        const Blok& tb = y.tablo(3, 20, [](int r, int c) { return u"h%1x%2"_s.arg(r).arg(c); }, true);
        const Blok tablo = tb;
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> kart = diz(b, ayarlar({W, 4000}));
        const QStringList h = esleme(kart, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        int parca = 0, cizgi = 0;
        for (const EkranSayfasi& e : kart) {
            QVERIFY(e.dolgular.isEmpty());
            for (const SatirParcasi& p : e.parcalar) {
                if (parca++ < 20)   // şerit
                    continue;
                QCOMPARE(p.konum.x(), 0.0);
                QCOMPARE(p.bilgi->satirlar.first().width(), W);
            }
            for (const SusCizgisi& c : e.cizgiler) {
                ++cizgi;
                QCOMPARE(c.cizgi.y1(), c.cizgi.y2());
                QCOMPARE(c.cizgi.x1(), 0.0);
                QCOMPARE(c.cizgi.x2(), W);
            }
        }
        QCOMPARE(parca, 60);
        QCOMPARE(cizgi, 2);   // şerit ve iki kart, iki ara (hepsi bir sayfada)
        // Başlık satırından sonraki kartlarda her hücrenin üstünde sütunun adı (ofsetsiz): 2 × 20.
        QStringList adlar;
        for (const EkMetin& m : kart.first().ekMetinler)
            adlar << dizgiIsaretleriSil(m.duzen->text());
        QCOMPARE(adlar.size(), 40);
        QCOMPARE(adlar.first(), u"h0x0"_s);
        QCOMPARE(adlar.last(), u"h0x19"_s);
        // Ad değerin hemen üstünde: değerin yazısı adın altından başlar, adın üstü değerin satır kutusunun üstünde.
        const SatirParcasi& deger = kart.first().parcalar[20];
        const QTextLine dl = deger.duzen->lineAt(0);
        QVERIFY(kart.first().ekMetinler[0].alt <= deger.konum.y() + dl.y() + 1);
        QVERIFY(kart.first().ekMetinler[0].ust < deger.sinir().top());
        QCOMPARE(kart.size(), 1);
        // Kartlar arası çizgi iki kartın arasında.
        const EkranSayfasi& e = kart.first();
        const qreal ilkKartSonu = e.parcalar[19].sinir().bottom(), ikinciKartBasi = e.parcalar[20].sinir().top();
        QVERIFY(e.cizgiler.first().cizgi.y1() > ilkKartSonu && e.cizgiler.first().cizgi.y1() < ikinciKartBasi);
        // Başlık satırı kalın (kart etiketinin yazısıyla).
        QVERIFY(e.parcalar[0].duzen->font().weight() >= QFont::DemiBold);
        QCOMPARE(e.parcalar[0].duzen->font().pixelSize(), qRound(0.75 * P));
        const QList<EkranSayfasi> izgara = diz(b, ayarlar({2000, 4000}));
        QVERIFY(!izgara.first().dolgular.isEmpty());
        const auto dokum = [](const QList<EkranSayfasi>& l) {
            QStringList t;
            QList<QList<int>> o;
            for (const EkranSayfasi& e : l)
                for (const SatirParcasi& p : e.parcalar) {
                    t << yazi(p);
                    o << p.bilgi->ofsetler;
                }
            return std::pair{t, o};
        };
        QCOMPARE(dokum(kart), dokum(izgara));
        // 300'den çok hücre her genişlikte karttır (Android'deki sınır).
        YapayBolum z;
        z.tablo(31, 10, [](int r, int c) { return u"%1.%2"_s.arg(r).arg(c); });
        const QList<EkranSayfasi> cok = diz(z.bolum(), ayarlar({1400, H}));
        QVERIFY(cok.first().dolgular.isEmpty());
        for (const SatirParcasi& p : cok.first().parcalar)
            QCOMPARE(p.konum.x(), 0.0);
    }

    // Tek hücresi 50 satırlık olan satır sayfadan uzun: tablo kart düzeninde, dizgi sonlanır, bütün hücre metni sayfalarda.
    void sayfadan_uzun_satir_karta_gecer()
    {
        YapayBolum y;
        const QString uzun = uzunMetin(50 * 6);
        const Blok& tb = y.tablo(2, 2, [&](int r, int c) { return r == 1 && c == 1 ? uzun : u"kısa"_s; });
        const Blok tablo = tb;
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QVERIFY(s.size() > 1);
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        for (const EkranSayfasi& e : s) {
            QVERIFY(e.dolgular.isEmpty());
            for (const SatirParcasi& p : e.parcalar) {
                QCOMPARE(p.konum.x(), 0.0);
                QVERIFY(p.sinir().bottom() <= H + 0.01);
            }
        }
        const Parca& u = tablo.tablo->satirlar[1].hucreler[1].parcalar.first();
        for (int ham = u.bas; ham < u.son(); ham += 97)
            QVERIFY2(parcaninSayfasi(s, ham) >= 0, qPrintable(QString::number(ham)));
        QVERIFY(parcaninSayfasi(s, u.son() - 1) >= 0);
        // Kaydırmalıda sayfa yok: aynı tablo ızgarada kalır.
        DizgiAyarlari a = ayarlar({W, 0});
        a.kaydirmali = true;
        const QList<EkranSayfasi> k = diz(b, a);
        QVERIFY(std::any_of(k.first().parcalar.cbegin(), k.first().parcalar.cend(),
                            [](const SatirParcasi& p) { return p.konum.x() > 0; }));   // ikinci sütun
    }

    // A2 m1: hücre sayısı ızgara sınırının altında ama satır sayısı satır yüksekliği kuralının sınırını (1 << 20) aşan
    // tablo (düşman paket: hücresiz satırlar) dizin dışına çıkmaz; Android gibi kart düzenine düşer.
    void hucresiz_dev_tablo_karta_duser()
    {
        YapayBolum y;
        y.paragraf(u"Önce."_s);
        Blok& tb = y.tablo(2, 2, [](int r, int c) { return u"h%1%2"_s.arg(r).arg(c); });
        auto t = std::make_shared<Tablo>(*tb.tablo);
        t->satirlar.resize(t->satirlar.size() + (1 << 20));   // hücresiz satırlar
        tb.tablo = t;
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QVERIFY(!s.isEmpty());
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        for (const EkranSayfasi& e : s) {
            QVERIFY(e.dolgular.isEmpty());
            for (const SatirParcasi& p : e.parcalar)
                QCOMPARE(p.konum.x(), 0.0);   // kart: hücreler tam genişlikte, ikinci sütun yok
        }
        for (int r = 0; r < 2; ++r)
            for (int c = 0; c < 2; ++c)
                QVERIFY(parcaninSayfasi(s, tb.tablo->satirlar[r].hucreler[c].parcalar.first().bas) >= 0);
    }

    // R19: kartta başlık satırı sütun şeridi: hücreler yan yana (az satır), aynı y'de x artan, aralarında ofsetsiz "·";
    // her şerit satırı tek SatirYeri; isabet şerit hücresinde.
    void kart_baslik_seridi()
    {
        YapayBolum y;
        y.tablo(3, 9, [](int r, int c) { return r == 0 ? u"Sütun %1"_s.arg(c) : u"değer %1.%2"_s.arg(r).arg(c); }, true);
        const Bolum b = y.bolum();
        const EkranSayfasi e = diz(b).first();
        const QStringList h = esleme({e}, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        QMap<qreal, QList<qreal>> satirlar;   // y → x'ler
        for (int i = 0; i < 9; ++i) {
            const SatirParcasi& p = e.parcalar[i];
            QCOMPARE(yazi(p), u"Sütun %1"_s.arg(i));
            satirlar[p.konum.y()] << p.konum.x();
        }
        QVERIFY2(satirlar.size() <= 2, qPrintable(QString::number(satirlar.size())));
        for (const QList<qreal>& x : satirlar) {
            QCOMPARE(x.first(), 0.0);
            QVERIFY(std::is_sorted(x.cbegin(), x.cend()));
        }
        int nokta = 0;
        for (const SusYazisi& s : e.susYazilari)
            nokta += yazi(s) == u"·"_s;
        QCOMPARE(nokta, 9 - int(satirlar.size()));
        satirYerleriArtan(e);
        const SatirParcasi& ucuncu = e.parcalar[2];
        const std::optional<int> ham = e.hamKonum(ucuncu.duzen->lineAt(0).naturalTextRect().translated(ucuncu.konum).center());
        QVERIFY(ham && *ham >= ucuncu.hamBas() && *ham < ucuncu.hamSon());
        // Şeridin altında kart çizgisi, ilk veri kartı ondan sonra.
        QVERIFY(e.cizgiler.first().cizgi.y1() > e.parcalar[8].sinir().bottom());
        QVERIFY(e.cizgiler.first().cizgi.y1() < e.parcalar[9].sinir().top());
        // Sağdan sola başlıklar sağdan sola akar.
        YapayBolum z;
        z.tablo(2, 12, [](int r, int c) { return r == 0 ? u"عمود %1"_s.arg(c) : u"x%1"_s.arg(c); }, true);
        const EkranSayfasi f = diz(z.bolum()).first();
        QVERIFY(f.dolgular.isEmpty());   // kart
        QVERIFY(f.parcalar[0].konum.x() > f.parcalar[1].konum.x() || f.parcalar[0].konum.y() != f.parcalar[1].konum.y());
        QVERIFY(f.parcalar[0].sinir().right() >= W - 2);
    }

    // R19: yaprağa bölünen ızgaranın sonraki yaprakları başlık satırının ofsetsiz kopyasıyla açılır.
    void bolunen_izgarada_baslik_yinelenir()
    {
        YapayBolum y;
        y.tablo(60, 3, [](int r, int c) { return r == 0 ? u"Başlık %1"_s.arg(c) : u"satır %1 hücre %2"_s.arg(r).arg(c); }, true);
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QVERIFY(s.size() > 1);
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        for (qsizetype n = 1; n < s.size(); ++n) {
            QStringList kopya;
            for (const EkMetin& m : s[n].ekMetinler)
                kopya << dizgiIsaretleriSil(m.duzen->text());
            QCOMPARE(kopya, (QStringList{u"Başlık 0"_s, u"Başlık 1"_s, u"Başlık 2"_s}));
            QCOMPARE(s[n].dolgular.size(), 3);
            for (const SatirParcasi& p : s[n].parcalar)
                QVERIFY(!yazi(p).startsWith(u"Başlık"_s));
            // Kopya yaprağın üstünde, ilk satır yeri onun altında; kopyanın alt çizgisi tek (çift çizgi yok).
            QVERIFY(s[n].satirYerleri.first().ust >= s[n].ekMetinler.first().alt);
            QSet<qreal> yataylar;
            for (const SusCizgisi& c : s[n].cizgiler)
                if (c.cizgi.y1() == c.cizgi.y2()) {
                    QVERIFY2(!yataylar.contains(c.cizgi.y1() - 1) && !yataylar.contains(c.cizgi.y1() + 1),
                             qPrintable(QString::number(c.cizgi.y1())));
                    yataylar << c.cizgi.y1();
                }
            for (const SatirYeri& sy : s[n].satirYerleri)
                QVERIFY(sy.alt <= H + 0.01);
        }
    }

    // Başlık + en yüksek satır grubu kutuya sığmıyorsa kopya konmaz (ızgara kararı değişmez).
    void baslik_kopyasi_sigmazsa_yok()
    {
        YapayBolum y;
        const QString uzunBaslik = uzunMetin(40);
        y.tablo(12, 2, [&](int r, int c) { return r == 0 && c == 0 ? uzunBaslik : r > 0 && c == 1 ? uzunMetin(25) : u"k"_s; }, true);
        const QList<EkranSayfasi> s = diz(y.bolum(), ayarlar({W, 420}));
        QVERIFY(s.size() > 1);
        QVERIFY(!s.first().dolgular.isEmpty());   // ızgara
        for (qsizetype n = 1; n < s.size(); ++n)
            QVERIFY(s[n].ekMetinler.isEmpty());
    }

    // R19: ortasından yaprağa bölünen kartın devamı "<ilk hücre> (sürüyor)" ile açılır (ofsetsiz).
    void bolunen_kart_suruyor_etiketi()
    {
        YapayBolum y;
        y.tablo(6, 12, [](int r, int c) { return r == 0 ? u"Ad %1"_s.arg(c) : c == 0 ? u"Gün %1"_s.arg(r) : u"değer %1"_s.arg(c); }, true);
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b, ayarlar({W, 500}));
        QVERIFY(s.size() > 2);
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        int suren = 0;
        for (qsizetype n = 1; n < s.size(); ++n) {
            if (s[n].ekMetinler.isEmpty())
                continue;
            const QString ilk = dizgiIsaretleriSil(s[n].ekMetinler.first().duzen->text());
            if (!ilk.endsWith(u" (sürüyor)"_s))
                continue;
            ++suren;
            QVERIFY2(QRegularExpression(u"^Gün \\d+ \\(sürüyor\\)$"_s).match(ilk).hasMatch(), qPrintable(ilk));
            QCOMPARE(s[n].ekMetinler.first().ust, 0.0);
            // Yaprağın ilk parçası o kartın ilk hücresi değil (kart ortasından sürüyor).
            QVERIFY(!yazi(s[n].parcalar.first()).startsWith(u"Gün"_s));
        }
        QVERIFY(suren > 0);
        // Kart başında başlayan yaprakta "(sürüyor)" yok.
        for (const EkranSayfasi& e : s)
            if (!e.parcalar.isEmpty() && yazi(e.parcalar.first()).startsWith(u"Gün"_s))
                for (const EkMetin& m : e.ekMetinler)
                    QVERIFY(!dizgiIsaretleriSil(m.duzen->text()).endsWith(u"(sürüyor)"_s));
    }

    // Minor: alıntı çubuğu her puntoda tam pikselde (2 px, orta hat tam sayı).
    void alinti_cizgisi_tam_pikselde()
    {
        YapayBolum y;
        y.paragraf(u"Alıntı."_s).alinti = true;
        DizgiAyarlari a = ayarlar();
        a.punto = 19;
        const EkranSayfasi e = diz(y.bolum(), a).first();
        QCOMPARE(e.cizgiler.size(), 1);
        QCOMPARE(e.cizgiler.first().cizgi.x1(), std::round(e.cizgiler.first().cizgi.x1()));
        QCOMPARE(e.cizgiler.first().cizgi.x1(), 8.0);
    }

    // Minor: sayfa alıntısı tablo hücresiyle başlayan yaprakta hücreyi atmaz; başlık bloğuyla başlayanda atar.
    void sayfa_ozeti_tablo_hucresiyle_baslar()
    {
        YapayBolum y;
        y.tablo(4, 2, [](int r, int c) { return u"h%1x%2"_s.arg(r).arg(c); });
        const Bolum b = y.bolum();
        const EkranSayfasi e = diz(b).first();
        QVERIFY(sayfaAlintisi(e, b).startsWith(u"h0x0 h0x1"_s));
        YapayBolum z;
        z.paragraf(u"Başlık"_s).tur = BlokTuru::Baslik;
        z.paragraf(u"Gövde metni."_s);
        const Bolum c = z.bolum();
        QCOMPARE(sayfaAlintisi(diz(c).first(), c), u"Gövde metni."_s);
    }

    // N1 (Görev 8 denetimi): başlığın ilk parçası daraltılan boşlukla başlıyorsa (Pırlanta HTML'inin kaynak biçimi)
    // hamBas bloğun başından ileridedir; başlık yine tanınır, alıntıya girmez.
    void sayfa_ozeti_bosluklu_baslik()
    {
        YapayBolum z;
        z.paragraf(u"\n    Başlık"_s).tur = BlokTuru::Baslik;
        z.paragraf(u"Gövde metni."_s);
        const Bolum c = z.bolum();
        const EkranSayfasi e = diz(c).first();
        QVERIFY(e.parcalar.first().hamBas() > c.sayfalar.first().bloklar.first().bas());
        QCOMPARE(sayfaAlintisi(e, c), u"Gövde metni."_s);
        // Başlık olmayan boşluklu paragraf alıntıda kalır.
        YapayBolum y;
        y.paragraf(u"\n  Besmele"_s);
        y.paragraf(u"Gövde."_s);
        const Bolum d = y.bolum();
        QCOMPARE(sayfaAlintisi(diz(d).first(), d), u"Besmele Gövde."_s);
    }

    // N2: kart düzeninde sayfa boyundan uzun bir başlık hücresi şeridi kutudan taşırırdı (şerit satırı bölünmez):
    // sayfalı kipte şerit kurulmaz, başlık satırı satır satır bölünen başlık kartına düşer; metin ve ofsetler aynı.
    void kart_seridi_sayfadan_uzun_baslik()
    {
        YapayBolum y;
        y.tablo(3, 9, [](int r, int c) {
            return r == 0 ? (c == 4 ? uzunMetin(900) : u"Sütun %1"_s.arg(c)) : u"değer %1.%2"_s.arg(r).arg(c);
        }, true);
        const Bolum b = y.bolum();
        const QList<EkranSayfasi> s = diz(b);
        QVERIFY(s.size() > 1);
        const QStringList h = esleme(s, b.metin);
        QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
        for (const EkranSayfasi& e : s) {
            for (const SatirParcasi& p : e.parcalar)
                QVERIFY2(p.sinir().bottom() <= H + 0.5, qPrintable(QString::number(p.sinir().bottom())));
            for (const SusYazisi& y : e.susYazilari)
                QVERIFY(yazi(y) != u"·"_s);   // şerit yok
            satirYerleriArtan(e);
        }
        // Başlık hücreleri kartın satırları: alt alta (her biri tam genişlikte, x = 0).
        QCOMPARE(yazi(s.first().parcalar.at(0)), u"Sütun 0"_s);
        QCOMPARE(s.first().parcalar.at(0).konum.x(), 0.0);
        QVERIFY(s.first().parcalar.at(1).konum.y() > s.first().parcalar.at(0).konum.y());
        // Kaydırmalı kipte (sayfa sınırı yok) şerit kalır.
        DizgiAyarlari a = ayarlar();
        a.kaydirmali = true;
        a.kutu.setHeight(0);
        bool nokta = false;
        const QList<EkranSayfasi> kaydirmali = diz(b, a);
        for (const SusYazisi& y : kaydirmali.first().susYazilari)
            nokta = nokta || yazi(y) == u"·"_s;
        QVERIFY(nokta);
    }

    // Minor (R5'in sınırı): 10.000 hücreli tablo kartta sınırlı sürede dizilir (Release).
    void buyuk_tablo_kartta_sinirli()
    {
#ifndef NDEBUG
        QSKIP("Süre yalnız Release derlemede ölçülür.");
#endif
        KELAM_YAVAS();
        YapayBolum y;
        y.tablo(1000, 10, [](int r, int c) { return r == 0 ? u"Sütun %1"_s.arg(c) : u"%1. satırın %2. değeri"_s.arg(r).arg(c); }, true);
        const Bolum b = y.bolum();
        QElapsedTimer t;
        t.start();
        const QList<EkranSayfasi> s = diz(b);
        const qint64 ms = t.elapsed();
        qInfo("10.000 hücre kartta: %lld ms, %lld yaprak", ms, qlonglong(s.size()));
        QVERIFY(s.size() > 100);
        // aarch64 Release, boş makinede 67 ms (750 yaprak); sınır yüklü makineye pay bırakır.
        QVERIFY2(ms < 1000, qPrintable(QString::number(ms)));
    }

    // Bağlantı: güvenli (iç ya da http/https/mailto) bağlantının aralığı EtkinAralik::Baglanti; güvensiz olanınki yok.
    void baglanti_etkin_aralik()
    {
        YapayBolum y;
        Blok& b = y.paragraf(u"Önce "_s);
        Parca ic = y.m.parca(u"birinci bölüme"_s);
        ic.baglanti = u"#b_2_0"_s;
        Parca ara = y.m.parca(u" ve "_s);
        Parca kotu = y.m.parca(u"tehlikeli"_s);
        kotu.baglanti = u"javascript:alert(1)"_s;
        Parca dis = y.m.parca(u" siteye"_s);
        dis.baglanti = u"https://ornek.org/kitap"_s;
        b.parcalar << ic << ara << kotu << dis;
        const EkranSayfasi e = diz(y.bolum()).first();
        QList<EtkinAralik> baglantilar;
        for (const EtkinAralik& x : e.etkinler)
            if (x.tur == EtkinAralik::Baglanti)
                baglantilar << x;
        QCOMPARE(baglantilar.size(), 2);
        QCOMPARE(baglantilar[0].bas, ic.bas);
        QCOMPARE(baglantilar[0].son, ic.son());
        QCOMPARE(baglantilar[0].deger, u"#b_2_0"_s);
        QCOMPARE(baglantilar[1].deger, u"https://ornek.org/kitap"_s);
        // Bağlantı vurgu renginde ve altı çizili (yalnız güvenli olan).
        const SatirParcasi& p = e.parcalar.first();
        bool cizili = false, kotuCizili = false;
        for (const QTextLayout::FormatRange& f : p.duzen->formats()) {
            const int ham = p.bilgi->ofsetler[f.start];
            if (f.format.fontUnderline()) {
                cizili = cizili || (ham >= ic.bas && ham < ic.son());
                kotuCizili = kotuCizili || (ham >= kotu.bas && ham < kotu.son());
            }
        }
        QVERIFY(cizili);
        QVERIFY(!kotuCizili);
    }

    // Yalnız resimli bölüm: bölüm başlığı (ek yazı) ve resim tek yaprakta; konum bölümde kalır.
    void yalniz_resimli_bolum_baslikli()
    {
        YapayBolum y;
        y.resim(800, 400, u"a.png"_s, u"Harita"_s);
        const Bolum b = y.bolum(u"Harita Bölümü"_s);
        for (const bool kaydirmali : {false, true}) {
            DizgiAyarlari a = kaydirmali ? ayarlar({W, 0}) : ayarlar();
            a.kaydirmali = kaydirmali;
            const QList<EkranSayfasi> s = diz(b, a);
            QCOMPARE(s.size(), 1);
            const EkranSayfasi& e = s.first();
            QVERIFY(e.bolumBasi);
            QCOMPARE(e.ekMetinler.size(), 1);
            QCOMPARE(dizgiIsaretleriSil(e.ekMetinler.first().duzen->text()), u"Harita Bölümü"_s);
            QCOMPARE(e.resimler.size(), 1);
            QVERIFY(e.resimler.first().kutu.top() > e.ekMetinler.first().alt);
            QCOMPARE(e.hamBas, 0);
            QCOMPARE(e.hamSon, 0);
            QCOMPARE(sayfaBul(s, 0), 0);
            QVERIFY(e.yukseklik >= e.resimler.first().kutu.bottom());
        }
    }

    // v2 fikstürünün bütün bölümleri tek, çift ve kaydırmalı kipte: eşleme, resim ve işaret sayısı, sayfa ofsetleri.
    void fikstur_bolumleri_dizilir()
    {
        for (int sira = 0; sira < 3; ++sira) {
            const Bolum b = v2Bolumu(sira);
            int resim = 0, isaret = 0;
            for (const Sayfa& sy : b.sayfalar)
                for (const Blok& x : sy.bloklar) {
                    resim += x.tur == BlokTuru::Resim;
                    isaret += x.tur == BlokTuru::SayfaIsareti;
                }
            for (int kip = 0; kip < 3; ++kip) {
                DizgiAyarlari a = kip == 2 ? ayarlar({W, 0}) : ayarlar(kip == 1 ? QSizeF(420, 500) : QSizeF(W, H));
                a.kaydirmali = kip == 2;
                a.ciftSayfa = kip == 1;
                const QList<EkranSayfasi> s = diz(b, a);
                const QStringList h = esleme(s, b.metin);
                QVERIFY2(h.isEmpty(), qPrintable(h.join(u'\n')));
                int r = 0, i = 0;
                for (qsizetype n = 0; n < s.size(); ++n) {
                    r += int(s[n].resimler.size());
                    for (const SusYazisi& x : s[n].susYazilari)
                        i += yazi(x).startsWith(u"— "_s);
                    satirYerleriArtan(s[n]);
                    if (n > 0)
                        QVERIFY(s[n].hamBas >= s[n - 1].hamSon);
                }
                QCOMPARE(r, resim);
                QCOMPARE(i, isaret);
            }
        }
        // Bölüm 1'in işaretleri "— 12 —", bölüm 2'ninki "— 13 —".
        QStringList isaretler;
        for (int sira : {0, 1})
            for (const EkranSayfasi& e : diz(v2Bolumu(sira)))
                for (const SusYazisi& x : e.susYazilari)
                    if (x.soluk)
                        isaretler << yazi(x);
        QCOMPARE(isaretler, (QStringList{u"— 12 —"_s, u"— 13 —"_s}));
    }

    // Birleşme denetimi minor 2: eklenen kitabın tablosundaki dipnot işareti notun numarasını verir (Risale yolu, Kitaplarım
    // biçimi): fikstür bölüm 3'teki "[2]" hücrede, not sayfa altı listesinde "2" numarasıyla.
    void kitaplarim_tablosundaki_not_numarasi()
    {
        const Bolum b = v2Bolumu(2);
        QStringList numaralar;
        bool dipnotlar = false;
        for (const EkranSayfasi& e : diz(b))
            for (const EkMetin& m : e.ekMetinler) {
                const QString t = dizgiIsaretleriSil(m.duzen->text());
                dipnotlar = dipnotlar || t == u"Dipnotlar"_s;
                if (QRegularExpression(u"^\\d+$"_s).match(t).hasMatch())
                    numaralar << t;
            }
        QVERIFY(dipnotlar);
        QCOMPARE(numaralar, QStringList{u"2"_s});
    }
};

QTEST_MAIN(TstKitapDizgi)
#include "tst_kitap_dizgi.moc"
