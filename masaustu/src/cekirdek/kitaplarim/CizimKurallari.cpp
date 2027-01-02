#include "cekirdek/kitaplarim/CizimKurallari.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QStringList>
#include <QStringView>
#include <QHostAddress>
#include <QUrl>

namespace kelam::cizim {

namespace {

constexpr int URL_ENCOK = 2048;               // sunucudaki URL_MAX
constexpr int SATIR_ENCOK = 1 << 20;          // tablo sınırı 10.000 hücre; bunun ötesi bozuk girdidir
constexpr int KIMLIK_HANE_ENCOK = 9;          // int'e sığar

// NaN ve sonsuz "değer yok" sayılır.
qreal sonlu(qreal x, qreal yoksa = 0)
{
    return std::isfinite(x) ? x : yoksa;
}

// 1 → a, 26 → z, 27 → aa (iki tabanlı 26). n ≥ 1.
QString harfSayaci(qint64 n, bool buyuk)
{
    QString s;
    const char16_t taban = buyuk ? u'A' : u'a';
    while (n > 0) {
        --n;
        s.prepend(QChar(char16_t(taban + n % 26)));
        n /= 26;
    }
    return s;
}

QString romaSayisi(int n, bool buyuk)
{
    static const struct {
        int deger;
        const char* rakam;
    } tablo[] = {{1000, "m"}, {900, "cm"}, {500, "d"}, {400, "cd"}, {100, "c"}, {90, "xc"}, {50, "l"},
                 {40, "xl"},  {10, "x"},   {9, "ix"},  {5, "v"},    {4, "iv"},  {1, "i"}};
    QString s;
    for (const auto& t : tablo) {
        while (n >= t.deger) {
            s += QLatin1String(t.rakam);
            n -= t.deger;
        }
    }
    return buyuk ? s.toUpper() : s;
}

bool ondalikHane(QChar c)
{
    return c >= u'0' && c <= u'9';
}

// Baştaki sıfırsız, en çok KIMLIK_HANE_ENCOK haneli ondalık sayı. `sifirOlur`: "0" geçerli.
std::optional<int> sayiOku(QStringView s, bool sifirOlur)
{
    if (s.isEmpty() || s.size() > KIMLIK_HANE_ENCOK)
        return std::nullopt;
    for (QChar c : s)
        if (!ondalikHane(c))
            return std::nullopt;
    if (s.size() > 1 && s.front() == u'0')
        return std::nullopt;
    const int n = s.toInt();
    if (n == 0 && !sifirOlur)
        return std::nullopt;
    return n;
}

bool yasakKarakter(char32_t k)
{
    switch (QChar::category(k)) {
    case QChar::Other_Control:
    case QChar::Other_Format:
    case QChar::Other_Surrogate:
    case QChar::Separator_Space:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return true;
    default:
        return false;
    }
}

bool onaltilikHane(QChar c)
{
    return ondalikHane(c) || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F');
}

// IPv6 adresinin sondaki noktalı IPv4 kuyruğu: tam 4 sekizli, her biri 1–3 ASCII hane, baştaki sıfır yok, ≤ 255.
bool ipv4Kuyrugu(QStringView s)
{
    const QList<QStringView> sekizliler = s.split(u'.');
    if (sekizliler.size() != 4)
        return false;
    for (QStringView o : sekizliler) {
        if (o.isEmpty() || o.size() > 3 || (o.size() > 1 && o.front() == u'0'))
            return false;
        for (QChar c : o)
            if (!ondalikHane(c))
                return false;
        if (o.toInt() > 255)
            return false;
    }
    return true;
}

// Python `ipaddress.IPv6Address` ile aynı dilbilgisi: isteğe bağlı `%kapsam` (boş değil, `%` yok), 1–4 onaltılık haneli
// gruplar, en çok bir "::" (en az bir grup yerine), sonda isteğe bağlı noktalı IPv4 (iki grup sayılır), toplam 8 grup.
bool ipv6Gecerli(QStringView s)
{
    const qsizetype yuzde = s.indexOf(u'%');
    if (yuzde >= 0) {
        const QStringView kapsam = s.mid(yuzde + 1);
        if (kapsam.isEmpty() || kapsam.contains(u'%'))
            return false;
        s = s.left(yuzde);
    }
    QList<QStringView> parca = s.split(u':');
    if (parca.size() < 3)
        return false;
    if (parca.back().contains(u'.')) {
        if (!ipv4Kuyrugu(parca.back()))
            return false;
        parca.back() = QStringView(u"0");
        parca.append(QStringView(u"0"));
    }
    if (parca.size() > 9)
        return false;
    qsizetype atla = -1;
    for (qsizetype i = 1; i + 1 < parca.size(); ++i) {
        if (parca[i].isEmpty()) {
            if (atla >= 0)
                return false;
            atla = i;
        }
    }
    qsizetype bas, son;   // gerçek grupların aralıkları: [0, bas) ve [parca.size() − son, parca.size())
    if (atla >= 0) {
        bas = atla;
        son = parca.size() - atla - 1;
        if (parca.front().isEmpty() && --bas != 0)
            return false;
        if (parca.back().isEmpty() && --son != 0)
            return false;
        if (8 - (bas + son) < 1)
            return false;
    } else {
        if (parca.size() != 8)
            return false;
        bas = 8;
        son = 0;
    }
    auto grupGecerli = [](QStringView g) {
        if (g.isEmpty() || g.size() > 4)
            return false;
        for (QChar c : g)
            if (!onaltilikHane(c))
                return false;
        return true;
    };
    for (qsizetype i = 0; i < bas; ++i)
        if (!grupGecerli(parca[i]))
            return false;
    for (qsizetype i = parca.size() - son; i < parca.size(); ++i)
        if (!grupGecerli(parca[i]))
            return false;
    return true;
}

// Köşeli parantez içi: küçük harf `v`, ≥ 1 onaltılık hane, ".", ≥ 1 karakter (IPvFuture) ya da IPv6. IPv4 olmaz.
bool koseliAnaMakine(QStringView h)
{
    if (h.startsWith(u'v')) {
        qsizetype i = 1;
        while (i < h.size() && onaltilikHane(h[i]))
            ++i;
        return i > 1 && i < h.size() && h[i] == u'.' && i + 1 < h.size();
    }
    return ipv6Gecerli(h);
}

// Yetki bölümünün (`//` ile ilk `/ ? #` arası) ana makinesi geçerli mi. Sunucunun `urlsplit(...).hostname` davranışını
// ve onun ValueError'larını taklit eder (Python 3.13+):
//  1. Yetkide ASCII olmayan karakter varsa: `@ : # ?` çıkarıldıktan sonra NFKC `/ ? # @ :` içermemeli.
//  2. `[` ile `]` ya birlikte vardır ya hiç yoktur.
//  3. İkisi de varsa (kullanıcı bilgisinde bile), son `@`'tan sonraki bölüm ana makine + kapıdır: `[` ile başlıyorsa
//     `]`'ten sonrası boş ya da `:` ile başlar, aksi hâlde ana makine ilk `:`'ye kadardır; her iki durumda ana makine
//     koseliAnaMakine'den geçmek zorundadır (düz bir ad "u[x]@a.org" gibi yetkilerde bu yüzden reddedilir).
//  4. Ana makine boş olamaz.
bool anaMakineGecerli(QStringView yetki)
{
    bool ascii = true;
    for (QChar c : yetki)
        if (c.unicode() > 0x7f) {
            ascii = false;
            break;
        }
    if (!ascii) {
        QString n = yetki.toString();
        n.remove(u'@').remove(u':').remove(u'#').remove(u'?');
        const QString kc = n.normalized(QString::NormalizationForm_KC);
        for (QChar c : kc)
            if (c == u'/' || c == u'?' || c == u'#' || c == u'@' || c == u':')
                return false;
    }
    const bool acik = yetki.contains(u'['), kapali = yetki.contains(u']');
    if (acik != kapali)
        return false;
    const QStringView bilgi = yetki.mid(yetki.lastIndexOf(u'@') + 1);
    QStringView ana;
    const qsizetype ac = bilgi.indexOf(u'[');
    if (ac >= 0) {
        if (ac != 0)
            return false;
        const qsizetype kapat = bilgi.indexOf(u']');
        ana = bilgi.mid(1, kapat < 0 ? -1 : kapat - 1);
        const QStringView kapi = kapat < 0 ? QStringView() : bilgi.mid(kapat + 1);
        if (!kapi.isEmpty() && kapi.front() != u':')
            return false;
    } else {
        const qsizetype iki = bilgi.indexOf(u':');
        ana = iki >= 0 ? bilgi.left(iki) : bilgi;
    }
    if (acik && !koseliAnaMakine(ana))
        return false;
    return !ana.isEmpty();
}

}   // namespace

QString listeIsareti(const ListeOgesi& oge)
{
    if (oge.devam)
        return {};
    if (!oge.sirali) {
        if (oge.derinlik <= 1)
            return QStringLiteral("•");
        return oge.derinlik == 2 ? QStringLiteral("◦") : QStringLiteral("▪");
    }
    const int n = oge.numara;
    if ((oge.stil == u"a" || oge.stil == u"A") && n >= 1)
        return harfSayaci(n, oge.stil == u"A") + u'.';
    if ((oge.stil == u"i" || oge.stil == u"I") && n >= 1 && n <= 3999)
        return romaSayisi(n, oge.stil == u"I") + u'.';
    return QString::number(n) + u'.';
}

QString sayfaIsareti(const QString& etiket)
{
    return QStringLiteral("— ") + etiket + QStringLiteral(" —");
}

std::optional<QList<qreal>> sutunGenislikleri(const QList<qreal>& enAz, const QList<qreal>& enCok, qreal genislik,
                                              qreal enAzSinir, qreal enAzTavan)
{
    if (enAz.size() != enCok.size() || !std::isfinite(genislik))
        return std::nullopt;
    const qreal sinir = std::max<qreal>(sonlu(enAzSinir), 0);
    const qreal tavan = std::max(sonlu(enAzTavan, sinir), sinir);
    const qsizetype n = enAz.size();
    QList<qreal> a(n), c(n);
    qreal toplamA = 0, toplamC = 0;
    for (qsizetype i = 0; i < n; ++i) {
        a[i] = std::clamp(std::max<qreal>(sonlu(enAz[i]), 0), sinir, tavan);
        c[i] = std::max(a[i], std::max<qreal>(sonlu(enCok[i]), 0));
        toplamA += a[i];
        toplamC += c[i];
    }
    constexpr qreal EPS = 1e-9;
    if (toplamA > genislik + EPS)
        return std::nullopt;
    if (toplamC <= genislik + EPS)
        return c;
    const qreal oran = (genislik - toplamA) / (toplamC - toplamA);
    QList<qreal> w(n);
    for (qsizetype i = 0; i < n; ++i)
        w[i] = a[i] + oran * (c[i] - a[i]);
    return w;
}

QList<qreal> satirYukseklikleri(int satirSayisi, const QList<HucreYuksekligi>& hucreler)
{
    if (satirSayisi <= 0 || satirSayisi > SATIR_ENCOK)
        return {};
    QList<qreal> h(satirSayisi, 0.0);
    struct Uzun {
        int satir, son;
        qreal yukseklik;
    };
    QList<Uzun> uzunlar;
    for (const HucreYuksekligi& hu : hucreler) {
        if (hu.satir < 0 || hu.satir >= satirSayisi)
            continue;
        const qreal y = std::max<qreal>(sonlu(hu.yukseklik), 0);
        const qint64 son = std::min<qint64>(satirSayisi, qint64(hu.satir) + std::max(hu.satirAyir, 1));
        if (hu.satirAyir <= 1)
            h[hu.satir] = std::max(h[hu.satir], y);
        else
            uzunlar.append({hu.satir, int(son), y});
    }
    std::stable_sort(uzunlar.begin(), uzunlar.end(), [](const Uzun& x, const Uzun& y) { return x.satir < y.satir; });
    for (const Uzun& u : std::as_const(uzunlar)) {
        qreal toplam = 0;
        for (int r = u.satir; r < u.son; ++r)
            toplam += h[r];
        if (u.yukseklik > toplam)
            h[u.son - 1] += u.yukseklik - toplam;
    }
    return h;
}

QSizeF resimBoyutu(QSizeF dogal, qreal sutun, qreal sinir)
{
    const qreal w = dogal.width(), hh = dogal.height();
    if (!(w > 0) || !(hh > 0) || !std::isfinite(w) || !std::isfinite(hh) || !(sutun > 0))
        return {0, 0};
    qreal o = std::min<qreal>(1, sutun / w);
    if (sinir > 0)
        o = std::min(o, sinir / hh);
    return {w * o, hh * o};
}

bool baglantiGuvenli(const QString& adres)
{
    // 2048 kod noktası; UTF-16 birimi en çok iki katıdır, uzun girdi daha taranmadan atılır.
    if (adres.size() > 2 * URL_ENCOK)
        return false;
    qsizetype kodNoktasi = 0;
    for (qsizetype i = 0; i < adres.size(); ++i) {
        char32_t k = adres[i].unicode();
        if (QChar::isHighSurrogate(k) && i + 1 < adres.size() && QChar::isLowSurrogate(adres[i + 1].unicode()))
            k = QChar::surrogateToUcs4(char16_t(k), adres[i++ + 1].unicode());
        // Eşsiz vekil Cs sayılır ve yasaktır.
        if (++kodNoktasi > URL_ENCOK || k == U'\\' || yasakKarakter(k))
            return false;
    }
    const qsizetype iki = adres.indexOf(u':');
    if (iki < 0)
        return false;
    const QString sema = adres.left(iki).toLower();
    const QStringView kalan = QStringView(adres).mid(iki + 1);
    if (sema == u"mailto")
        return !kalan.isEmpty() && !kalan.contains(u'?');   // sorgu (`?attach=` gibi) hiç kabul edilmez
    if ((sema != u"http" && sema != u"https") || !kalan.startsWith(u"//"))
        return false;
    QStringView yetki = kalan.mid(2);
    for (qsizetype i = 0; i < yetki.size(); ++i) {
        if (yetki[i] == u'/' || yetki[i] == u'?' || yetki[i] == u'#') {
            yetki = yetki.left(i);
            break;
        }
    }
    return anaMakineGecerli(yetki);
}

namespace {

// UTS46'nın sapma karakterleri ve büyük ẞ (Android SAPMA_KARAKTERLERI).
bool sapmaVar(QStringView ad)
{
    for (const QChar c : ad)
        if (c == u'\u00DF' || c == u'\u1E9E' || c == u'\u03C2' || c == u'\u200C' || c == u'\u200D')
            return true;
    return false;
}

// Kuralı geçen adresin şeması (küçük harf) ve ham hedefi: mailto'da alıcı kısmı, öbürlerinde kullanıcı bilgisi ve kapısı
// atılmış ana makine (IPv6 köşeli parantezle).
std::optional<std::pair<QString, QString>> hamHedef(const QString& adres)
{
    if (!baglantiGuvenli(adres))
        return std::nullopt;
    const qsizetype iki = adres.indexOf(u':');
    const QString sema = adres.left(iki).toLower();
    const QString kalan = adres.mid(iki + 1);
    if (sema == u"mailto")
        return std::make_pair(sema, kalan);
    QString yetki = kalan.mid(2);   // "//"
    for (qsizetype i = 0; i < yetki.size(); ++i)
        if (yetki[i] == u'/' || yetki[i] == u'?' || yetki[i] == u'#') {
            yetki.truncate(i);
            break;
        }
    const QString ana = yetki.mid(yetki.lastIndexOf(u'@') + 1);   // kural ana makinede "@" bırakmaz
    if (ana.startsWith(u'['))
        return std::make_pair(sema, ana.left(ana.indexOf(u']') + 1));
    const qsizetype kapi = ana.indexOf(u':');
    return std::make_pair(sema, kapi < 0 ? ana : ana.left(kapi));
}

QString aceYaDaBos(const QString& ad)
{
    return sapmaVar(ad) ? QString() : QString::fromLatin1(QUrl::toAce(ad)).toLower();
}

int haneDegeri(QChar c)
{
    const char16_t u = c.unicode();
    return u <= u'9' ? u - u'0' : (u | 0x20) - u'a' + 10;
}

// "%XX" dizilerini UTF-8 olarak çözer (Android `yuzdeKodunuCoz`): yalnız ASCII onaltılık hane; "+" boşluk sayılmaz
// (mailto form kodlaması değildir); bozuk dizi ("%zz", sondaki "%2") olduğu gibi kalır; geçersiz UTF-8 U+FFFD olur.
// QUrl::fromPercentEncoding kullanılmaz: bozuk diziyi baytlara çevirir.
QString yuzdeKodunuCoz(const QString& metin)
{
    if (!metin.contains(u'%'))
        return metin;
    QString sonuc;
    sonuc.reserve(metin.size());
    QByteArray baytlar;
    for (qsizetype i = 0; i < metin.size();) {
        if (metin[i] == u'%' && i + 2 < metin.size() && onaltilikHane(metin[i + 1]) && onaltilikHane(metin[i + 2])) {
            baytlar.append(char(haneDegeri(metin[i + 1]) * 16 + haneDegeri(metin[i + 2])));
            i += 3;
            continue;
        }
        if (!baytlar.isEmpty()) {
            sonuc += QString::fromUtf8(baytlar);
            baytlar.clear();
        }
        sonuc += metin[i++];
    }
    if (!baytlar.isEmpty())
        sonuc += QString::fromUtf8(baytlar);
    return sonuc;
}

// Çözülmüş metinde görünmez ya da yerleşimi bozan karakter (kuralın yasakladıkları: denetim, biçim (yön işaretleri),
// satır/paragraf ayırıcı, U+0020 dışındaki boşluklar): böyle alıcı açılmaz, pencerede çözülmeden gösterilir.
bool gizliKarakterVar(const QString& metin)
{
    for (qsizetype i = 0; i < metin.size(); ++i) {
        char32_t k = metin[i].unicode();
        if (QChar::isHighSurrogate(k) && i + 1 < metin.size() && QChar::isLowSurrogate(metin[i + 1].unicode()))
            k = QChar::surrogateToUcs4(char16_t(k), metin[i++ + 1].unicode());
        if (k != U' ' && yasakKarakter(k))
            return true;
    }
    return false;
}

// Çözülmüş tek mailto alıcısı belirsiz değil (Android `aliciTek`): "#" yok, en çok bir "@", "?" yok (sorgu), gizli
// karakter yok. Değilse gösterilen alıcı e-posta istemcisinin yazacağından başka olabilir.
bool aliciTek(const QString& alici)
{
    return !alici.contains(u'#') && alici.count(u'@') <= 1 && !alici.contains(u'?') && !gizliKarakterVar(alici);
}

// '%' ardından iki ASCII onaltılık hane gelmiyor ("%zz", sondaki "%2"): e-posta istemcileri böyle diziyi farklı okur
// (kimi reddeder, kimi "%25" sayar); gösterilen alıcı gidilenle aynı olmayabilir (eşlik düzeltme m4; Android
// bozukYuzdeKoduVar).
bool bozukYuzdeKoduVar(const QString& metin)
{
    for (qsizetype i = 0; i < metin.size(); ++i)
        if (metin[i] == u'%' && !(i + 2 < metin.size() && onaltilikHane(metin[i + 1]) && onaltilikHane(metin[i + 2])))
            return true;
    return false;
}

// Çözülmüş e-posta alanının ASCII karakterleri yalnız harf, rakam, '-' ve '.' (boşluk, '_', köşeli parantezli IP yok):
// QUrl::toAce (UTS46) ile Android IDN (IDNA2003, STD3 denetimsiz) böyle adda ayrışır; emin değilsen açma (m4; Android
// alanGecerli).
bool alanGecerli(const QString& alan)
{
    for (const QChar c : alan) {
        const char16_t u = c.unicode();
        if (u < 0x80 && !((u >= u'a' && u <= u'z') || (u >= u'A' && u <= u'Z') || (u >= u'0' && u <= u'9') || u == u'-'
                          || u == u'.'))
            return false;
    }
    return true;
}

// Pencerede bir alıcı: yerel kısım olduğu gibi, alan ACE'de (http'deki ana makine gibi); çevrilemeyen ya da
// alanGecerli olmayan alan küçük harfle.
QString aliciGosterimi(const QString& alici)
{
    const qsizetype et = alici.lastIndexOf(u'@');
    if (et < 0)
        return alici;
    const QString alan = alici.mid(et + 1);
    const QString ace = alan.isEmpty() || !alanGecerli(alan) ? QString() : aceYaDaBos(alan);
    return alici.left(et + 1) + (ace.isEmpty() ? alan.toLower() : ace);
}

}   // namespace

QString baglantiAnaMakinesi(const QString& adres)
{
    const auto h = hamHedef(adres);
    if (!h)
        return {};
    const auto& [sema, ham] = *h;
    if (sema == u"mailto") {
        // m6: alıcılar yüzde kodu çözülmüş gösterilir (gerçek alan görünür: "banka.com.tr%2Ekotu.com" →
        // "banka.com.tr.kotu.com"; "%2C" ikinci alıcıyı ayırır). Çözülünce gizli karakter çıkıyorsa (CR/LF, yön işareti)
        // hiçbiri çözülmez: ham hâli gösterilir (adres zaten açılmaz).
        const QString cozulmus = yuzdeKodunuCoz(ham);
        const bool gizli = gizliKarakterVar(cozulmus);
        QStringList alicilar;
        for (const QString& a : (gizli ? ham : cozulmus).split(u','))
            if (const QString t = a.trimmed(); !t.isEmpty())
                alicilar << (gizli ? t : aliciGosterimi(t));
        return alicilar.join(u", ");
    }
    if (ham.startsWith(u'['))
        return ham.toLower();
    const QString ace = aceYaDaBos(ham);
    return ace.isEmpty() ? ham.toLower() : ace;
}

bool baglantiAcilabilir(const QString& adres)
{
    const auto h = hamHedef(adres);
    if (!h)
        return false;
    const auto& [sema, ham] = *h;
    if (sema != u"mailto")
        return ham.startsWith(u'[') || !aceYaDaBos(ham).isEmpty();
    // '#' (alanda ya da yerel kısımda): QUrl '#'den sonrasını parça sayar, gösterilen alıcı
    // ("destek@kotu.com#@banka.com.tr") gidilenden başka olurdu (Android baglantiAcilabilir ile aynı).
    if (ham.contains(u'#') || bozukYuzdeKoduVar(ham))
        return false;
    // m4/m7: e-posta istemcisi alıcıyı çözer ("%23" → "#", "%40" → "@"); kural çözülmüş alıcılara uygulanır (Android
    // baglantiAcilabilir ile aynı; ortak fikstür "baglantiAcilabilir"). Alan denetimi de çözülmüş adla.
    for (const QString& a : yuzdeKodunuCoz(ham).split(u',')) {
        if (!aliciTek(a))
            return false;
        if (!a.contains(u'@'))
            continue;
        const QString alan = a.mid(a.lastIndexOf(u'@') + 1).trimmed();
        if (!alanGecerli(alan) || (!alan.isEmpty() && aceYaDaBos(alan).isEmpty()))
            return false;
    }
    return true;
}

QUrl acilacakAdres(const QString& adres)
{
    // Karar ortak kuralındır (baglantiAcilabilir; fikstürle sabit). QUrl kuralı geçen adresi kurar: TolerantMode,
    // yolda bozuk yüzde dizisini ("%zz") "%25zz" yapar (StrictMode adresi geçersiz sayar, "Aç" açmazdı; eşlik düzeltme
    // m4). Ek savunma: QUrl sorgu ya da parça görüyorsa ya da başka bir ana makine anladıysa açılmaz.
    if (!baglantiAcilabilir(adres))
        return {};
    const QUrl url(adres, QUrl::TolerantMode);
    const QString sema = url.scheme().toLower();
    if (!url.isValid() || (sema != u"http" && sema != u"https" && sema != u"mailto"))
        return {};
    if (sema == u"mailto") {
        if (url.hasQuery() || url.hasFragment())
            return {};
    } else {
        const QString gosterilen = baglantiAnaMakinesi(adres);
        const QString acilan = url.host(QUrl::EncodeUnicode).toLower();
        if (gosterilen.startsWith(u'[')) {
            // IPv6: QUrl yeniden biçimler (kapsam, gömülü IPv4); adres olarak karşılaştırılır.
            const QHostAddress a(QUrl::fromPercentEncoding(gosterilen.mid(1, gosterilen.size() - 2).toUtf8()));
            if (a.isNull() || a != QHostAddress(acilan))
                return {};
        } else if (acilan != gosterilen) {
            return {};   // QUrl başka bir ana makine anladı: gösterilmeyen yere gidilmez
        }
    }
    return url;
}

std::optional<std::pair<int, QString>> icBaglanti(const QString& link)
{
    constexpr int ONEK = 3;   // "#b_"
    if (link.size() > 2 + 2 * KIMLIK_HANE_ENCOK + ONEK || !link.startsWith(u"#b_"))
        return std::nullopt;
    const QStringView govde = QStringView(link).mid(ONEK);
    const qsizetype alt = govde.indexOf(u'_');
    if (alt < 0)
        return std::nullopt;
    const auto bolum = sayiOku(govde.left(alt), false);
    const auto blok = sayiOku(govde.mid(alt + 1), true);
    if (!bolum || !blok)
        return std::nullopt;
    return std::make_pair(*bolum - 1, link.mid(1));
}

}   // namespace kelam::cizim
