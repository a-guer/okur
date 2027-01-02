#include "cekirdek/kulliyat/Kulliyat.h"

#include "cekirdek/HataGunlugu.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kulliyat/HtmlBloklari.h"
#include "cekirdek/kulliyat/MetinKurucu.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QMetaType>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QVariant>

#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>

namespace kelam {

Q_LOGGING_CATEGORY(lcKulliyat, "kelam.kulliyat")

namespace {

constexpr qsizetype onbellekBoyu = 6;
constexpr int arapcaAgirlikEsigi = 60;   // yüzde
// Paket v2 sınırları (sunucu bunları aşan tabloyu düz paragrafa indirir); bozuk sayı dizgide dev ayırma olmasın.
constexpr int tabloSutunAzami = 64;
constexpr int listeDerinlikAzami = 4;
constexpr int listeNumarasiAzami = 999'999'999;   // sunucunun _TAMSAYI_MAX'ı
constexpr int resimKenariAzami = 16384;          // R2
constexpr qint64 resimPikseliAzami = 40'000'000; // R2
constexpr int altAzami = 1000;                   // kod noktası (sunucunun ALT_MAX'ı)
constexpr int etiketAzami = 16;                  // kod noktası (sunucunun SAYFA_ETIKETI_MAX'ı)
// Özel varlık paketi olmayan derlemenin (açık depo) uygulama kökü: kütüphane boş, hata değil. Başka kökte dosya eksikse hata.
bool kulliyatsizKok(const QString& kok) { return kok == Kaynaklar::herkulKoku() && Kaynaklar::kulliyatsiz(); }
constexpr int kaynakSayfaAzami = 9999;           // sunucunun sayfa görüntüsü deseni (≤ 4 hane)

// Herkul dışa aktarımının birebir yinelediği makaleler (Sonsuz Nur 1 son 11 makalesini,
// Yaratılış Gerçeği ve Evrim bir makalesini yineler). Eski paketli kitaplarda yineleme yoktu.
const QSet<QString>& yinelenenMakaleler()
{
    static const QSet<QString> k = {
        QStringLiteral("7907987e-1041-41a4-ae8f-9480d19d4db3"), QStringLiteral("365d96fd-47e3-4bc6-a13a-690a100ad850"),
        QStringLiteral("cd87203f-e1ee-46d8-b247-3a347560210b"), QStringLiteral("89b614dd-08cb-4431-b4a2-0214a3f2ba2b"),
        QStringLiteral("3b8e611a-a0b7-4d9c-ab59-0af4becddd78"), QStringLiteral("0529ad72-2c84-464c-85df-ed2a25c6a34c"),
        QStringLiteral("f4987c9a-5b4b-47b7-b68d-4f09040c9afb"), QStringLiteral("b9ab2c9f-2dda-438b-9226-4b757a04faaa"),
        QStringLiteral("41142e9e-4a11-4959-8377-a158b845e6db"), QStringLiteral("97a243be-f122-4103-a4c2-fbe6725c7594"),
        QStringLiteral("027e2881-181d-4fbb-a746-6c1546dff37e"), QStringLiteral("30b4d9a7-75f0-48b0-8c1b-4f409f117049"),
    };
    return k;
}

// --- HerkulJson.kt'deki obj/list/str/int karşılıkları ---

QJsonObject nesne(const QJsonValue& v) { return v.toObject(); }
// const döner: `for (… : dizi(x))` const begin()/end() çağırır; paylaşılan dizi ayrılmaz (detach
// yok). Sabit olmayan bir geçici dizi önbellekteki belgenin verisini her döngüde kopyalardı.
const QJsonArray dizi(const QJsonValue& v) { return v.toArray(); }

std::optional<QString> dizgi(const QJsonObject& o, QStringView anahtar)
{
    const QJsonValue v = o.value(anahtar);
    if (v.isString())
        return v.toString();
    return std::nullopt;
}

QString dizgiYaDaBos(const QJsonObject& o, QStringView anahtar)
{
    return dizgi(o, anahtar).value_or(QString());
}

// Kotlin String.toIntOrNull (onluk; işaret; taşmada null).
std::optional<int> kotlinTamsayi(const QString& s)
{
    if (s.isEmpty())
        return std::nullopt;
    qsizetype i = 0;
    bool eksi = false;
    if (s[0] == u'-' || s[0] == u'+') {
        if (s.size() == 1)
            return std::nullopt;
        eksi = s[0] == u'-';
        i = 1;
    }
    qint64 deger = 0;
    for (; i < s.size(); ++i) {
        const int basamak = s[i].digitValue();
        if (basamak < 0)
            return std::nullopt;
        deger = deger * 10 + basamak;
        if (deger > qint64(INT_MAX) + (eksi ? 1 : 0))
            return std::nullopt;
    }
    return int(eksi ? -deger : deger);
}

// Pırlanta sayfa numaralarını dizgi, Risale sayı olarak tutar.
std::optional<int> tamsayi(const QJsonObject& o, QStringView anahtar)
{
    const QJsonValue v = o.value(anahtar);
    if (v.isDouble()) {
        const QVariant x = v.toVariant();
        if (x.typeId() == QMetaType::LongLong)
            return int(quint32(quint64(x.toLongLong())));   // Long.toInt(): alt 32 bit
        const double d = v.toDouble();                        // Double.toInt(): kesme, doyma
        if (std::isnan(d))
            return 0;
        if (d >= double(INT_MAX))
            return INT_MAX;
        if (d <= double(INT_MIN))
            return INT_MIN;
        return int(d);
    }
    if (v.isString())
        return kotlinTamsayi(v.toString());
    return std::nullopt;
}

Hiza risaleHizasi(const std::optional<QString>& deger)
{
    if (!deger || *deger == u"justify")
        return Hiza::IkiYana;
    if (*deger == u"left")
        return Hiza::Sol;
    if (*deger == u"right")
        return Hiza::Sag;
    if (*deger == u"center")
        return Hiza::Orta;
    throw KulliyatHatasi(QStringLiteral("Bilinmeyen Risale hizası '%1'").arg(*deger));
}

// v2 hizası: bilinmeyen değer bölümü düşürmez, eksik değer gibi varsayılana düşer (bozuk sayıların kırpılması gibi).
Hiza v2Hizasi(const std::optional<QString>& deger, Hiza varsayilan)
{
    if (deger == u"justify")
        return Hiza::IkiYana;
    if (deger == u"left")
        return Hiza::Sol;
    if (deger == u"right")
        return Hiza::Sag;
    if (deger == u"center")
        return Hiza::Orta;
    return varsayilan;
}

// En çok `enCok` kod noktası; vekil çifti bölünmez.
QString kisalt(const QString& s, int enCok)
{
    qsizetype i = 0;
    for (int n = 0; i < s.size() && n < enCok; ++n)
        i += s[i].isHighSurrogate() && i + 1 < s.size() && s[i + 1].isLowSurrogate() ? 2 : 1;
    return i < s.size() ? s.left(i) : s;
}

// v2: öğelerdeki bağlantılar da okunur (eklenen kitap).
QList<Parca> risaleParcalari(const QJsonArray& ogeler, const QHash<QString, QString>& baglar, MetinKurucu& metin, bool v2)
{
    QList<Parca> parcalar;
    parcalar.reserve(ogeler.size());
    for (const QJsonValue& v : ogeler) {
        const QJsonObject oge = nesne(v);
        const QString deger = dizgiYaDaBos(oge, u"text");
        const std::optional<QString> tur = dizgi(oge, u"type");
        if (tur == u"lineBreak") {
            parcalar << metin.satirSonu();   // metne katkısı yok
        } else if (tur == u"arabic") {
            parcalar << metin.parca(deger, ParcaTuru::Arapca);
        } else if (tur == u"footnoteRef") {
            const QString bag = dizgiYaDaBos(oge, u"refId");
            parcalar << metin.parca(u'[' + deger + u']', ParcaTuru::DipnotIsareti, {}, false, false,
                                    baglar.value(bag, bag));
        } else {
            const QJsonValue kalin = oge.value(u"bold");
            const QJsonValue egik = oge.value(u"italic");
            parcalar << metin.parca(deger, ParcaTuru::Metin, dizgiYaDaBos(oge, u"anlam"), kalin.isBool() && kalin.toBool(),
                                    egik.isBool() && egik.toBool());
        }
        if (v2)
            parcalar.last().baglanti = dizgiYaDaBos(oge, u"link");
    }
    return parcalar;
}

// --- Paket v2 blokları (eklenen kitap) ---

// assets/ altındaki dosya adı: klasörden çıkamaz, yalnız sunucunun doğruladığı resim türleri.
bool varlikAdi(const QString& ad)
{
    static const QRegularExpression kalip(
        QRegularExpression::anchoredPattern(QStringLiteral("[0-9a-f]{64}\\.(?:jpg|png|gif|webp)")));
    return kalip.match(ad).hasMatch();
}

std::optional<ListeOgesi> listeOgesi(const QJsonValue& deger)
{
    if (!deger.isObject())
        return std::nullopt;
    const QJsonObject o = nesne(deger);
    ListeOgesi l;
    l.sirali = o.value(u"ordered").toBool();
    l.numara = std::clamp(tamsayi(o, u"number").value_or(0), -listeNumarasiAzami, listeNumarasiAzami);
    l.derinlik = std::clamp(tamsayi(o, u"depth").value_or(1), 1, listeDerinlikAzami);
    const QString stil = dizgiYaDaBos(o, u"style");
    if (stil.size() == 1 && QStringView(u"aAiI").contains(stil[0]))
        l.stil = stil;
    l.devam = o.value(u"devam").toBool();
    return l;
}

ResimVerisi resimVerisi(const QJsonObject& blok)
{
    ResimVerisi r;
    r.genislik = std::max(0, tamsayi(blok, u"width").value_or(0));
    r.yukseklik = std::max(0, tamsayi(blok, u"height").value_or(0));
    r.alt = kisalt(dizgiYaDaBos(blok, u"alt"), altAzami);
    const QString varlik = dizgiYaDaBos(blok, u"asset");
    // R2 dışı ölçü (bozuk paket) yer tutucudur: çizimde genişlik × yükseklik taşmaz.
    if (r.genislik > 0 && r.yukseklik > 0 && r.genislik <= resimKenariAzami && r.yukseklik <= resimKenariAzami
        && qint64(r.genislik) * r.yukseklik <= resimPikseliAzami && varlikAdi(varlik))
        r.varlik = varlik;
    return r;
}

// Hücre metinleri satır ve hücre sırasıyla bölüm metnine girer.
std::shared_ptr<const Tablo> tabloOku(const QJsonObject& blok, const QHash<QString, QString>& baglar, MetinKurucu& metin)
{
    auto t = std::make_shared<Tablo>();
    t->sutunSayisi = std::clamp(tamsayi(blok, u"cols").value_or(1), 1, tabloSutunAzami);
    const QJsonArray satirlar = dizi(blok.value(u"rows"));
    const int satirSayisi = int(satirlar.size());
    t->satirlar.reserve(satirSayisi);
    for (int s = 0; s < satirSayisi; ++s) {
        TabloSatiri satir;
        const QJsonArray hucreler = dizi(nesne(satirlar[s]).value(u"cells"));
        satir.hucreler.reserve(hucreler.size());
        for (const QJsonValue& hv : hucreler) {
            const QJsonObject h = nesne(hv);
            TabloHucresi hucre;
            hucre.sutun = std::clamp(tamsayi(h, u"col").value_or(0), 0, t->sutunSayisi - 1);
            hucre.sutunAyir = std::clamp(tamsayi(h, u"colspan").value_or(1), 1, t->sutunSayisi - hucre.sutun);
            hucre.satirAyir = std::clamp(tamsayi(h, u"rowspan").value_or(1), 1, satirSayisi - s);
            hucre.baslik = h.value(u"header").toBool();
            if (const auto hiza = dizgi(h, u"alignment"))
                hucre.hiza = v2Hizasi(hiza, Hiza::Sol);
            hucre.parcalar = risaleParcalari(dizi(h.value(u"content")), baglar, metin, true);
            satir.hucreler << std::move(hucre);
        }
        t->satirlar << std::move(satir);
    }
    return t;
}

// Paket v3 `kaynakSayfa`: 1..9999 tamsayı; başka her değer (dizgi, kesirli, eksik, sınır dışı) 0 (Android kaynakSayfasi).
int kaynakSayfasi(const QJsonValue& v)
{
    if (!v.isDouble())
        return 0;
    const double d = v.toDouble();
    return d >= 1 && d <= kaynakSayfaAzami && d == std::floor(d) ? int(d) : 0;
}

// Paket v3'ün bölüm durumları (`meta.bolumDurumu`; sıra = toc sayfa numarası − 1). Yalnız biçim ≥ 3'te okunur (paket
// denetimiyle aynı koşul): v1/v2'de ya da alan dizi değilse yok.
std::optional<QJsonArray> bolumDurumu(const QJsonObject& kok)
{
    const QJsonObject meta = kok.value(u"meta").toObject();
    const QJsonValue surum = meta.value(u"bicimSurumu");
    if (!surum.isDouble() || surum.toDouble() < 3 || surum.toDouble() != std::floor(surum.toDouble()))
        return std::nullopt;
    const QJsonValue d = meta.value(u"bolumDurumu");
    return d.isArray() ? std::optional(d.toArray()) : std::nullopt;
}

// Bölümün bütün sayfaları hazır mı (yalnız "hazir" dizgisi hazırdır; öteki: "bekliyor").
bool hazirMi(const QJsonArray& durumlar, const QList<int>& sayfalar)
{
    for (const int s : sayfalar)
        if (s < 1 || s > durumlar.size() || durumlar.at(s - 1).toString() != u"hazir")
            return false;
    return true;
}

// Metni `content`te olmayan v2 bloğu; öteki türlerde false (blok paragraf ya da başlıktır).
bool metinsizBlok(const QJsonObject& blok, const QHash<QString, QString>& baglar, MetinKurucu& metin, Blok& b)
{
    const std::optional<QString> tur = dizgi(blok, u"type");
    if (tur == u"image") {
        b.tur = BlokTuru::Resim;
        b.resim = resimVerisi(blok);
    } else if (tur == u"table") {
        b.tur = BlokTuru::Tablo;
        b.tablo = tabloOku(blok, baglar, metin);
    } else if (tur == u"pageMarker") {
        b.tur = BlokTuru::SayfaIsareti;
        b.etiket = kisalt(dizgiYaDaBos(blok, u"label"), etiketAzami);
        b.kaynakSayfa = kaynakSayfasi(blok.value(u"kaynakSayfa"));
        const std::optional<QString> denetim = dizgi(blok, u"denetim");
        b.denetim = denetim == u"kontrol"         ? SayfaDenetimi::Kontrol
                    : denetim == u"denetlenemedi" ? SayfaDenetimi::Denetlenemedi
                                                  : SayfaDenetimi::Tamam;   // "tamam" ve bilinmeyen değer
    } else {
        return false;
    }
    return true;
}

// v2: eklenen kitabın alanları da okunur. Risale'de kapalıdır: külliyatın modeli değişmez.
Sayfa risaleSayfasi(const QJsonObject& sayfa, MetinKurucu& metin, bool v2)
{
    const int no = tamsayi(sayfa, u"pageNumber").value_or(0);
    const QJsonArray notlar = dizi(sayfa.value(u"footnotes"));
    QStringList kaynakKimlikler;
    for (const QJsonValue& n : notlar)
        kaynakKimlikler << dizgiYaDaBos(nesne(n), u"id");
    // Bazı sayfalarda fn_0_N işaretleri ve fn_SAYFA_? hedefleri var; kaynak sırası korunur.
    QStringList notKimlikleri;
    QHash<QString, QString> baglar;
    for (qsizetype i = 0; i < kaynakKimlikler.size(); ++i) {
        const QString& kimlik = kaynakKimlikler[i];
        notKimlikleri << (!kimlik.contains(u'?') && kaynakKimlikler.count(kimlik) == 1
                              ? kimlik
                              : QStringLiteral("fn-%1-%2").arg(no).arg(i + 1));
        baglar.insert(QStringLiteral("fn_0_%1").arg(i + 1), notKimlikleri.last());
    }

    Sayfa s;
    s.no = no;
    for (const QJsonValue& bv : dizi(sayfa.value(u"blocks"))) {
        const QJsonObject blok = nesne(bv);
        Blok b;
        b.kimlik = dizgiYaDaBos(blok, u"id");
        if (v2) {
            b.yer = int(metin.metin().size());
            if (metinsizBlok(blok, baglar, metin, b)) {
                s.bloklar << b;
                continue;
            }
            b.liste = listeOgesi(blok.value(u"listItem"));
            b.alinti = blok.value(u"quote").toBool();
            b.altyazi = blok.value(u"caption").toBool();
        }
        const QJsonArray icerik = dizi(blok.value(u"content"));
        bool yalnizArapca = true;
        for (const QJsonValue& ov : icerik) {
            const QJsonObject o = nesne(ov);
            const std::optional<QString> tur = dizgi(o, u"type");
            const std::optional<QString> yazi = dizgi(o, u"text");
            if (!(tur == u"arabic" || tur == u"footnoteRef" || !yazi || ic::kotlinBos(*yazi))) {
                yalnizArapca = false;
                break;
            }
        }
        b.tur = dizgi(blok, u"type") == u"heading" ? BlokTuru::Baslik
                : yalnizArapca                     ? BlokTuru::Arapca
                                                   : BlokTuru::Paragraf;
        b.derinlik = std::clamp(tamsayi(blok, u"depth").value_or(1), 1, 6);
        b.hiza = v2 ? v2Hizasi(dizgi(blok, u"alignment"), Hiza::IkiYana) : risaleHizasi(dizgi(blok, u"alignment"));
        b.parcalar = risaleParcalari(icerik, baglar, metin, v2);
        s.bloklar << b;
    }
    for (qsizetype i = 0; i < notlar.size(); ++i) {
        Blok b;
        b.kimlik = notKimlikleri[i];
        b.tur = BlokTuru::Dipnot;
        b.derinlik = 1;
        b.hiza = Hiza::IkiYana;
        if (v2)
            b.yer = int(metin.metin().size());
        b.parcalar = risaleParcalari(dizi(nesne(notlar[i]).value(u"content")), baglar, metin, v2);
        s.dipnotlar << b;
    }
    return s;
}

std::optional<IcindekilerDugumu> icindekilerDugumu(const QJsonValue& deger)
{
    const QJsonObject o = nesne(deger);
    IcindekilerDugumu d;
    d.baslik = ic::kotlinKirp(dizgiYaDaBos(o, u"title"));
    for (const QJsonValue& c : dizi(o.value(u"children")))
        if (auto cocuk = icindekilerDugumu(c))
            d.cocuklar << *cocuk;
    if (d.baslik.isEmpty() && d.cocuklar.isEmpty())
        return std::nullopt;
    if (const auto aciklama = dizgi(o, u"description"))
        d.aciklama = ic::kotlinKirp(ic::javaBosluklariTekle(*aciklama));
    d.sayfaNo = tamsayi(o, u"pageNumber");
    return d;
}

QString kotlinOndalik(double d)
{
    if (std::isnan(d))
        return QStringLiteral("NaN");
    if (std::isinf(d))
        return d > 0 ? QStringLiteral("Infinity") : QStringLiteral("-Infinity");
    if (d == 0)
        return std::signbit(d) ? QStringLiteral("-0.0") : QStringLiteral("0.0");
    const double mutlak = std::fabs(d);
    if (mutlak >= 1e-3 && mutlak < 1e7) {
        QString s = QString::number(d, 'f', QLocale::FloatingPointShortest);
        if (!s.contains(u'.'))
            s += QStringLiteral(".0");
        return s;
    }
    const QString s = QString::number(d, 'e', QLocale::FloatingPointShortest);
    const qsizetype e = s.indexOf(u'e');
    QString mantis = s.left(e);
    if (!mantis.contains(u'.'))
        mantis += QStringLiteral(".0");
    return mantis + u'E' + QString::number(s.mid(e + 1).toInt());
}

} // namespace

// --- İç yardımcılar (MetinKurucu.h) ---

namespace ic {

bool kotlinBosluk(QChar c)
{
    const char16_t u = c.unicode();
    if ((u >= 0x09 && u <= 0x0D) || (u >= 0x1C && u <= 0x1F))
        return true;
    const QChar::Category k = c.category();
    return k == QChar::Separator_Space || k == QChar::Separator_Line || k == QChar::Separator_Paragraph;
}

bool kotlinBos(QStringView s)
{
    return std::all_of(s.begin(), s.end(), kotlinBosluk);
}

QString kotlinKirp(QStringView s)
{
    qsizetype b = 0, e = s.size();
    while (b < e && kotlinBosluk(s[b]))
        ++b;
    while (e > b && kotlinBosluk(s[e - 1]))
        --e;
    return s.mid(b, e - b).toString();
}

QString javaBosluklariTekle(const QString& s)
{
    const auto bosluk = [](QChar c) {
        return c == u' ' || c == u'\t' || c == u'\n' || c == u'\x0B' || c == u'\f' || c == u'\r';
    };
    QString cikti;
    cikti.reserve(s.size());
    for (qsizetype i = 0; i < s.size();) {
        if (bosluk(s[i])) {
            cikti += u' ';
            while (i < s.size() && bosluk(s[i]))
                ++i;
        } else {
            cikti += s[i++];
        }
    }
    return cikti;
}

QString kotlinMetni(const QJsonValue& deger)
{
    switch (deger.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return QStringLiteral("null");
    case QJsonValue::Bool:
        return deger.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QJsonValue::String:
        return deger.toString();
    case QJsonValue::Double: {
        const QVariant x = deger.toVariant();
        if (x.typeId() == QMetaType::LongLong)
            return QString::number(x.toLongLong());
        return kotlinOndalik(deger.toDouble());
    }
    case QJsonValue::Array: {
        QStringList ogeler;
        const QJsonArray d = deger.toArray();   // const: döngü diziyi ayırmaz
        for (const QJsonValue& v : d)
            ogeler << kotlinMetni(v);
        return u'[' + ogeler.join(QStringLiteral(", ")) + u']';
    }
    case QJsonValue::Object: {
        // Kotlin LinkedHashMap.toString; anahtar sırası burada QJsonObject sırasıdır (külliyatta yok).
        QStringList ogeler;
        const QJsonObject o = deger.toObject();
        for (auto it = o.begin(); it != o.end(); ++it)
            ogeler << it.key() + u'=' + kotlinMetni(it.value());
        return u'{' + ogeler.join(QStringLiteral(", ")) + u'}';
    }
    }
    return {};
}

namespace {

class AnahtarTarayici {
public:
    AnahtarTarayici(QByteArrayView json, QHash<QString, QStringList>& cikti) : m_j(json), m_cikti(cikti) {}

    void deger(const QString& yol)
    {
        bosluk();
        if (m_i >= m_j.size())
            return;
        const char c = m_j[m_i];
        if (c == '{') {
            ++m_i;
            QStringList anahtarlar;
            bosluk();
            if (m_i < m_j.size() && m_j[m_i] == '}') {
                ++m_i;
            } else {
                while (m_i < m_j.size()) {
                    bosluk();
                    if (m_i >= m_j.size() || m_j[m_i] != '"')
                        break;
                    const QString anahtar = dizgi();
                    if (!anahtarlar.contains(anahtar))   // LinkedHashMap: ilk konum kalır
                        anahtarlar << anahtar;
                    bosluk();
                    if (m_i >= m_j.size() || m_j[m_i] != ':')
                        break;
                    ++m_i;
                    QString kacisli = anahtar;
                    kacisli.replace(u'~', QStringLiteral("~0")).replace(u'/', QStringLiteral("~1"));
                    deger(yol + u'/' + kacisli);
                    bosluk();
                    if (m_i >= m_j.size())
                        break;
                    const char d = m_j[m_i++];
                    if (d != ',')
                        break;
                }
            }
            m_cikti.insert(yol, anahtarlar);
        } else if (c == '[') {
            ++m_i;
            bosluk();
            if (m_i < m_j.size() && m_j[m_i] == ']') {
                ++m_i;
                return;
            }
            for (int sira = 0; m_i < m_j.size(); ++sira) {
                deger(yol + u'/' + QString::number(sira));
                bosluk();
                if (m_i >= m_j.size() || m_j[m_i++] != ',')
                    return;
            }
        } else if (c == '"') {
            dizgiAtla();
        } else {
            while (m_i < m_j.size() && !QByteArrayView(",]} \t\r\n").contains(m_j[m_i]))
                ++m_i;
        }
    }

private:
    void bosluk()
    {
        while (m_i < m_j.size() && (m_j[m_i] == ' ' || m_j[m_i] == '\n' || m_j[m_i] == '\r' || m_j[m_i] == '\t'))
            ++m_i;
    }

    void dizgiAtla()
    {
        ++m_i;
        while (m_i < m_j.size() && m_j[m_i] != '"')
            m_i += m_j[m_i] == '\\' ? 2 : 1;
        ++m_i;
    }

    QString dizgi()
    {
        ++m_i;
        QString cikti;
        qsizetype bas = m_i;
        const auto aktar = [&] { cikti += QString::fromUtf8(m_j.sliced(bas, m_i - bas)); };
        while (m_i < m_j.size() && m_j[m_i] != '"') {
            if (m_j[m_i] != '\\') {
                ++m_i;
                continue;
            }
            aktar();
            const char e = m_i + 1 < m_j.size() ? m_j[m_i + 1] : '\0';
            m_i += 2;
            switch (e) {
            case 'b': cikti += u'\b'; break;
            case 'f': cikti += u'\f'; break;
            case 'n': cikti += u'\n'; break;
            case 'r': cikti += u'\r'; break;
            case 't': cikti += u'\t'; break;
            case 'u':
                cikti += QChar(char16_t(QByteArrayView(m_j.sliced(m_i, std::min<qsizetype>(4, m_j.size() - m_i)))
                                            .toUShort(nullptr, 16)));
                m_i += 4;
                break;
            default: cikti += QChar::fromLatin1(e); break;
            }
            bas = m_i;
        }
        aktar();
        ++m_i;
        return cikti;
    }

    QByteArrayView m_j;
    QHash<QString, QStringList>& m_cikti;
    qsizetype m_i = 0;
};

} // namespace

QHash<QString, QStringList> anahtarSiralari(QByteArrayView json)
{
    QHash<QString, QStringList> cikti;
    AnahtarTarayici(json, cikti).deger(QString(u""));
    return cikti;
}

} // namespace ic

// --- Kulliyat ---

Kulliyat::Kulliyat(QString herkulKoku, QString kitaplarimKoku)
    : m_kok(std::move(herkulKoku)),
      m_kitaplarimKoku(kitaplarimKoku.isEmpty() ? QString()
                                                : QDir::cleanPath(QFileInfo(kitaplarimKoku).absoluteFilePath()))
{
}

namespace {
thread_local quint64 isParcacigiErisimi = 0;
}

quint64 Kulliyat::buIsParcacigindakiErisim()
{
    return isParcacigiErisimi;
}

Kulliyat::BelgeP Kulliyat::json(const QString& yol) const
{
    ++isParcacigiErisimi;
    QMutexLocker kilit(&m_kilit);
    for (qsizetype i = 0; i < m_onbellek.size(); ++i) {
        if (m_onbellek[i].first == yol) {
            auto girdi = m_onbellek.takeAt(i);
            m_onbellek.append(girdi);
            return girdi.second;
        }
    }
    // Mutlak yol: Kitaplarım paketi (corpus/ önekisiz).
    QFile dosya(QDir::isAbsolutePath(yol) ? yol : m_kok + QStringLiteral("/corpus/") + yol);
    if (!dosya.open(QIODevice::ReadOnly))
        throw KulliyatHatasi(QStringLiteral("Külliyat dosyası açılamadı: %1").arg(dosya.fileName()));
    const QByteArray veri = dosya.readAll();
    QJsonParseError hata;
    const QJsonDocument belge = QJsonDocument::fromJson(veri, &hata);
    if (hata.error != QJsonParseError::NoError)
        throw KulliyatHatasi(QStringLiteral("Külliyat dosyası bozuk: %1 (%2)").arg(yol, hata.errorString()));
    auto b = std::make_shared<Belge>();
    b->kok = belge.isArray() ? QJsonValue(belge.array()) : QJsonValue(belge.object());
    // Tesbihat bölümleri ve Arapça kitap ekleri nesne anahtarlarının yazıldığı sırayla gelir.
    if (yol.startsWith(u"tesbihat/") || yol.startsWith(u"arabicbooks/"))
        b->anahtarSirasi = ic::anahtarSiralari(veri);
    ++m_okuma;
    m_onbellek.append({yol, b});
    while (m_onbellek.size() > onbellekBoyu)
        m_onbellek.removeFirst();
    return b;
}

quint64 Kulliyat::dosyaOkumaSayaci() const
{
    QMutexLocker kilit(&m_kilit);
    return m_okuma;
}

QStringList Kulliyat::dosyalar(const QString& dizin) const
{
    ++isParcacigiErisimi;
    QStringList adlar;
    for (const QString& ad : QDir(m_kok + QStringLiteral("/corpus/") + dizin).entryList(QDir::Files))
        if (ad.endsWith(u".json"))
            adlar << ad;
    std::sort(adlar.begin(), adlar.end());   // UTF-16 birim sırası (Kotlin sorted())
    return adlar;
}

QList<KitapBilgisi> Kulliyat::kitaplar() const
{
    QMutexLocker kilit(&m_kitapKilidi);
    if (m_kitaplar)
        return *m_kitaplar;
    if (kulliyatsizKok(m_kok))
        return {};

    QHash<QString, std::optional<QString>> basliklar;
    for (const QJsonValue& kategori : dizi(json(QStringLiteral("books.json"))->kok)) {
        for (const QJsonValue& k : dizi(nesne(kategori).value(u"books"))) {
            const QJsonObject o = nesne(k);
            if (const auto slug = dizgi(o, u"slug"))
                basliklar.insert(*slug, dizgi(o, u"title"));
        }
    }

    QList<KitapBilgisi> kitaplar;
    const auto ekle = [&](const QString& koleksiyon, const QString& slug, const QString& baslik,
                          const QString& yazar, const QString& kaynak, Bicim bicim) {
        kitaplar << KitapBilgisi{QStringLiteral("herkul:%1:%2").arg(koleksiyon, slug), koleksiyon, slug,
                                 baslik, yazar, kaynak, bicim};
    };
    const auto slugOf = [](const QString& ad) { return ad.chopped(5); };   // ".json"

    for (const QString& ad : dosyalar(QStringLiteral("pirlanta"))) {
        const QString slug = slugOf(ad);
        ekle(QStringLiteral("pirlanta"), slug, basliklar.value(slug).value_or(slug),
             QStringLiteral("M. Fethullah Gülen"), QStringLiteral("pirlanta/") + ad, Bicim::Pirlanta);
    }
    QStringList klasorler = QDir(m_kok + QStringLiteral("/corpus/risale")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    std::sort(klasorler.begin(), klasorler.end());
    for (const QString& klasor : klasorler) {
        const QString kaynak = QStringLiteral("risale/%1/book.json").arg(klasor);
        const QJsonObject meta = nesne(nesne(json(kaynak)->kok).value(u"meta"));
        ekle(QStringLiteral("risale"), klasor, dizgiYaDaBos(meta, u"title"),
             dizgiYaDaBos(meta, u"author"), kaynak, Bicim::Risale);
    }
    for (const QString& ad : dosyalar(QStringLiteral("arabicbooks"))) {
        const QString kaynak = QStringLiteral("arabicbooks/") + ad;
        const QString baslik = dizgiYaDaBos(nesne(nesne(json(kaynak)->kok).value(u"title")), u"tr");
        ekle(QStringLiteral("dua"), slugOf(ad), baslik, {}, kaynak, Bicim::ArapcaKitap);
    }
    for (const QString& ad : dosyalar(QStringLiteral("dua"))) {
        const QString kaynak = QStringLiteral("dua/") + ad;
        ekle(QStringLiteral("dua"), slugOf(ad), dizgiYaDaBos(nesne(json(kaynak)->kok), u"title"),
             {}, kaynak, Bicim::Dua);
    }
    for (const QString& ad : dosyalar(QStringLiteral("tesbihat"))) {
        const QString slug = slugOf(ad);
        QString baslik = QStringLiteral("Tesbihat");
        if (slug.contains(u'_'))
            baslik += QStringLiteral(" — ") + slug.mid(slug.lastIndexOf(u'_') + 1).toUpper();
        ekle(QStringLiteral("dua"), slug, baslik, {}, QStringLiteral("tesbihat/") + ad,
             Bicim::Tesbihat);
    }
    m_kitaplar = kitaplar;
    return kitaplar;
}

bool kitaplarimKimligi(const QString& kimlik)
{
    static const QRegularExpression kalip(
        QRegularExpression::anchoredPattern(QStringLiteral("u-[0-9a-f]{32}")));
    return kalip.match(kimlik).hasMatch();
}

KitapBilgisi kitaplarimBilgisi(const QString& kok, const QString& kimlik, const QString& baslik, const QString& yazar)
{
    return KitapBilgisi{kimlik, QStringLiteral("kitaplarim"), kimlik, baslik, yazar,
                        kok + u'/' + kimlik + QStringLiteral("/book.json"), Bicim::Kitaplarim};
}

std::optional<KitapBilgisi> Kulliyat::kitap(const QString& kimlik) const
{
    if (kitaplarimKimligi(kimlik)) {
        if (m_kitaplarimKoku.isEmpty())
            return std::nullopt;
        KitapBilgisi b = kitaplarimBilgisi(m_kitaplarimKoku, kimlik, {}, {});
        if (!QFileInfo::exists(b.kaynak))
            return std::nullopt;
        BelgeP belge;
        try {
            belge = json(b.kaynak);
        } catch (const KulliyatHatasi&) {
            if (!QFileInfo::exists(b.kaynak))
                return std::nullopt;   // denetimle okuma arasında taşındı ya da silindi (KitapServisi, kendi iş parçacığı)
            throw;
        }
        const QJsonObject meta = nesne(nesne(belge->kok).value(u"meta"));
        b.baslik = dizgiYaDaBos(meta, u"title");
        b.yazar = dizgiYaDaBos(meta, u"author");
        QMutexLocker k(&m_baslikKilidi);
        if (const auto kayit = m_basliklar.constFind(kimlik); kayit != m_basliklar.cend() && !kayit->first.isEmpty()) {
            b.baslik = kayit->first;
            b.yazar = kayit->second;
        }
        return b;
    }
    for (const KitapBilgisi& k : kitaplar())
        if (k.kimlik == kimlik)
            return k;
    return std::nullopt;
}

QList<Raf> Kulliyat::raflar() const
{
    const QList<KitapBilgisi> hepsi = kitaplar();
    if (hepsi.isEmpty() && kulliyatsizKok(m_kok))
        return {};
    QHash<QString, int> sira;   // books.json'daki ilk konum
    int i = 0;
    for (const QJsonValue& kategori : dizi(json(QStringLiteral("books.json"))->kok))
        for (const QJsonValue& k : dizi(nesne(kategori).value(u"books")))
            if (const auto slug = dizgi(nesne(k), u"slug"); slug && !sira.contains(*slug))
                sira.insert(*slug, i++);

    const auto raf = [&](const QString& baslik, Bicim bicim, bool sirali) {
        Raf r{baslik, {}};
        for (const KitapBilgisi& k : hepsi)
            if (k.bicim == bicim)
                r.kitaplar << k;
        if (sirali)
            std::stable_sort(r.kitaplar.begin(), r.kitaplar.end(), [&](const KitapBilgisi& a, const KitapBilgisi& b) {
                return sira.value(a.slug, INT_MAX) < sira.value(b.slug, INT_MAX);
            });
        return r;
    };
    return {raf(QStringLiteral("Risale-i Nur"), Bicim::Risale, true),
            raf(QStringLiteral("Pırlanta"), Bicim::Pirlanta, true),
            raf(QStringLiteral("Dua"), Bicim::Dua, false),
            raf(QStringLiteral("Tesbihat"), Bicim::Tesbihat, false),
            raf(QStringLiteral("Arapça eserler"), Bicim::ArapcaKitap, false)};
}

QList<BolumBilgisi> Kulliyat::bolumler(const KitapBilgisi& kitap) const
{
    QList<BolumBilgisi> sonuc;
    switch (kitap.bicim) {
    case Bicim::Risale:
        for (auto& [baslik, sayfalar] : risaleBolumleri(kitap))
            sonuc << BolumBilgisi{baslik, sayfalar};
        break;
    case Bicim::Kitaplarim:   // basılı sayfa numarası yok
        for (auto& [baslik, sayfalar] : risaleBolumleri(kitap))
            sonuc << BolumBilgisi{baslik, {}};
        break;
    case Bicim::Pirlanta:
        for (const QJsonValue& m : makaleler(kitap)) {
            const QJsonObject makale = nesne(m);
            BolumBilgisi b{dizgiYaDaBos(makale, u"title"), {}};
            for (const QJsonValue& s : dizi(makale.value(u"pages")))
                if (const auto no = tamsayi(nesne(s), u"pageNumber"))
                    b.sayfaNolari << *no;
            sonuc << b;
        }
        break;
    default:
        for (const QString& baslik : girdiBasliklari(kitap))
            sonuc << BolumBilgisi{baslik, {}};
    }
    return sonuc;
}

QList<IcindekilerDugumu> Kulliyat::icindekiler(const KitapBilgisi& kitap) const
{
    QList<IcindekilerDugumu> sonuc;
    if (kitap.bicim == Bicim::Risale) {
        for (const QJsonValue& d : dizi(nesne(json(kitap.kaynak)->kok).value(u"toc")))
            if (auto dugum = icindekilerDugumu(d))
                sonuc << *dugum;
        return sonuc;
    }
    for (const BolumBilgisi& b : bolumler(kitap)) {
        IcindekilerDugumu d;
        d.baslik = b.baslik;
        if (!b.sayfaNolari.isEmpty())
            d.sayfaNo = b.sayfaNolari.first();
        sonuc << d;
    }
    return sonuc;
}

Bolum Kulliyat::bolum(const KitapBilgisi& kitap, int sira) const
{
    const auto aralikDisi = [&] {
        return KulliyatHatasi(QStringLiteral("%1: %2. bölüm yok").arg(kitap.kimlik).arg(sira));
    };
    switch (kitap.bicim) {
    case Bicim::Risale:
        return risaleBolumu(kitap, sira);
    case Bicim::Kitaplarim: {
        Bolum b = kitaplarimBolumu(kitap, sira);
        b.arapcaAgirlikli = arapcaAgirlikli(kitap);
        return b;
    }
    case Bicim::Pirlanta: {
        const QJsonArray m = makaleler(kitap);
        if (sira < 0 || sira >= m.size())
            throw aralikDisi();
        return pirlantaBolumu(kitap, sira, m);
    }
    default: {
        const QStringList basliklar = girdiBasliklari(kitap);
        if (sira < 0 || sira >= basliklar.size())
            throw aralikDisi();
        MetinKurucu metin;
        Sayfa sayfa;
        girdiKur(kitap, sira, metin, sayfa.bloklar);
        return Bolum{sira, basliklar[sira], {sayfa}, metin.metin()};
    }
    }
}

// --- Risale: 20 sayfalık parçalarda basılı sayfalar; bölümler üst düzey içindekiler sayfalarında başlar ---

QList<std::pair<QString, QList<int>>> Kulliyat::risaleBolumleri(const KitapBilgisi& kitap) const
{
    const BelgeP belge = json(kitap.kaynak);
    const QJsonObject kok = nesne(belge->kok);
    QHash<int, QString> sinirlar;
    for (const QJsonValue& d : dizi(kok.value(u"toc"))) {
        const QJsonObject o = nesne(d);
        if (const auto no = tamsayi(o, u"pageNumber"))
            sinirlar.insert(*no, dizgiYaDaBos(o, u"title"));   // Kotlin associate: sonuncu kalır
    }
    QList<int> sayfalar;
    // Paket v3: pagesIndex yalnız hazır bölümleri taşır; bölüm listesi bütün bölümlerin durumundan (sayfa i+1 = bölüm i).
    if (const auto durumlar = kitap.bicim == Bicim::Kitaplarim ? bolumDurumu(kok) : std::nullopt) {
        for (int i = 1; i <= int(durumlar->size()); ++i)
            sayfalar << i;
    } else {
        for (const QJsonValue& s : dizi(kok.value(u"pagesIndex")))
            if (const auto no = tamsayi(nesne(s), u"pageNumber"))
                sayfalar << *no;
        std::sort(sayfalar.begin(), sayfalar.end());
    }

    QList<std::pair<QString, QList<int>>> bolumler;
    QString baslik = dizgiYaDaBos(nesne(kok.value(u"meta")), u"title");
    QList<int> simdiki;
    for (int sayfa : sayfalar) {
        if (const auto it = sinirlar.constFind(sayfa); it != sinirlar.constEnd()) {
            if (!simdiki.isEmpty())
                bolumler.append({baslik, simdiki});
            baslik = *it;
            simdiki.clear();
        }
        simdiki << sayfa;
    }
    if (!simdiki.isEmpty())
        bolumler.append({baslik, simdiki});
    return bolumler;
}

namespace {
// Paket klasöründen çıkamayan göreli yol: mutlak, "\\", boş/"."/".." parçası yok.
bool guvenliGoreliYol(const QString& yol)
{
    if (yol.isEmpty() || yol.startsWith(u'/') || yol.contains(u'\\') || yol.contains(QChar(0)) || yol.contains(u':'))
        return false;
    for (const QString& parca : yol.split(u'/'))
        if (parca.isEmpty() || parca == u"." || parca == u"..")
            return false;
    return true;
}
} // namespace

Bolum Kulliyat::risaleBolumu(const KitapBilgisi& kitap, int sira) const
{
    const auto bolumler = risaleBolumleri(kitap);
    if (sira < 0 || sira >= bolumler.size())
        throw KulliyatHatasi(QStringLiteral("%1: %2. bölüm yok").arg(kitap.kimlik).arg(sira));
    const auto& [baslik, nolar] = bolumler[sira];
    const QSet<int> istenen(nolar.begin(), nolar.end());
    const qsizetype bolu = kitap.kaynak.lastIndexOf(u'/');
    const QString klasor = bolu < 0 ? kitap.kaynak : kitap.kaynak.left(bolu);

    QList<std::pair<int, QJsonObject>> sayfalar;
    const QJsonArray parcalar = dizi(nesne(json(kitap.kaynak)->kok).value(u"chunksIndex"));
    for (const QJsonValue& pv : parcalar) {
        const QJsonObject parca = nesne(pv);
        const int ilk = tamsayi(parca, u"firstPage").value_or(0);
        const int son = tamsayi(parca, u"lastPage").value_or(-1);
        if (nolar.isEmpty() || ilk > nolar.last() || son < nolar.first())
            continue;
        const QString goreli = dizgi(parca, u"path").value_or(QStringLiteral("null"));
        if (kitap.bicim == Bicim::Kitaplarim && !guvenliGoreliYol(goreli))
            throw KulliyatHatasi(QStringLiteral("%1: geçersiz parça yolu").arg(kitap.kimlik));
        const QString yol = klasor + u'/' + goreli;
        const BelgeP belge = json(yol);
        for (const QJsonValue& sv : dizi(belge->kok)) {
            const QJsonObject s = nesne(sv);
            const auto no = tamsayi(s, u"pageNumber");
            if (no && istenen.contains(*no))
                sayfalar.append({*no, s});
        }
    }
    std::stable_sort(sayfalar.begin(), sayfalar.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    if (sayfalar.size() != nolar.size())
        throw KulliyatHatasi(
            QStringLiteral("%1: %2. bölümün sayfaları parçalarda eksik").arg(kitap.kimlik).arg(sira));

    MetinKurucu metin;
    Bolum b{sira, baslik, {}, {}};
    for (const auto& [no, sayfa] : sayfalar)
        b.sayfalar << risaleSayfasi(sayfa, metin, kitap.bicim == Bicim::Kitaplarim);
    b.metin = metin.metin();
    return b;
}

// --- Pırlanta: makale başına bir bölüm, sayfa içeriği HTML ---

QJsonArray Kulliyat::makaleler(const KitapBilgisi& kitap) const
{
    QJsonArray sonuc;
    for (const QJsonValue& m : dizi(json(kitap.kaynak)->kok)) {
        const auto kimlik = dizgi(nesne(m), u"id");
        if (!kimlik || !yinelenenMakaleler().contains(*kimlik))
            sonuc.append(QJsonValue(nesne(m)));
    }
    return sonuc;
}

Bolum Kulliyat::pirlantaHam(int sira, const QJsonObject& makale, QSet<QString>* dogrulanacak) const
{
    MetinKurucu metin;
    const QString baslik = dizgiYaDaBos(makale, u"title");
    // Derinlik 0: Herkul'ün bölüm başlığı gibi çizilen makale başlığı.
    Blok baslikBlogu;
    baslikBlogu.tur = BlokTuru::Baslik;
    baslikBlogu.derinlik = 0;
    baslikBlogu.hiza = Hiza::Orta;
    baslikBlogu.parcalar = {metin.parca(baslik)};

    Bolum b{sira, baslik, {}, {}};
    const QJsonArray sayfalar = dizi(makale.value(u"pages"));
    for (qsizetype i = 0; i < sayfalar.size(); ++i) {
        const QJsonObject sayfa = nesne(sayfalar[i]);
        HtmlBloklari html(metin);
        QList<Blok> bloklar = html.ayristir(dizgiYaDaBos(sayfa, u"content"));
        if (dogrulanacak)
            dogrulanacak->unite(html.dogrulanacakHedefler());
        if (i == 0)
            bloklar.prepend(baslikBlogu);
        b.sayfalar << Sayfa{tamsayi(sayfa, u"pageNumber"), bloklar, {}};
    }
    b.metin = metin.metin();
    return b;
}

namespace {

// Görev 9 biçimli işaretlerden bölümde notu bulunmayanların hedefleri ve (ilk işaretin) sayısı.
QHash<QString, QString> cozulmeyenler(const Bolum& b, const QSet<QString>& dogrulanacak)
{
    static const QRegularExpression sayi(QStringLiteral("\\d+"));
    QHash<QString, QString> sonuc;
    QSet<QString> bakilan;
    const NotDizini dizin(b);
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& k : s.bloklar)
            for (const Parca& p : k.parcalar) {
                if (p.tur != ParcaTuru::DipnotIsareti || !dogrulanacak.contains(p.hedef) || ic::kotlinBos(p.metin)
                    || bakilan.contains(p.hedef))
                    continue;
                bakilan << p.hedef;
                if (notBul(dizin, -1, p.hedef).isEmpty())
                    sonuc.insert(p.hedef, sayi.match(p.metin).captured());
            }
    return sonuc;
}

// Notun yazısı yalnız numarası mı (Hitap Çiçekleri'nin "Dipnotlar"ında altı not boştur: "[32.]")?
bool yalnizNumara(const QList<NotDilimi>& not_)
{
    QString yazi;
    for (const NotDilimi& d : not_)
        for (const Parca& p : d.kesit().parcalar)
            if (p.tur != ParcaTuru::SatirSonu)
                yazi += p.metin;
    static const QRegularExpression numara(QStringLiteral("^\\s*[\\[(]?\\s*\\d+\\.?\\s*[\\])]?\\s*$"));
    return numara.match(yazi).hasMatch();
}

} // namespace

Kulliyat::DisNotlarP Kulliyat::disNotlar(const KitapBilgisi& kitap, const QJsonArray& makaleler) const
{
    {
        const QMutexLocker kilit(&m_disNotKilidi);
        if (const DisNotlarP d = m_disNotlar.value(kitap.kaynak))
            return d;
    }
    // Kilitsiz kurulur: başka kitabın tablosu (ya da GUI'nin bölümü) beklemez. Aynı kitabı iki iş parçacığı birden
    // kurarsa ilk yazan kazanır (ikisi de aynı içeriği kurar).
    // Bütün makaleler bir kez ayrıştırılır: çözülmeyen hedefler toplanır, sonra her bölümde aranır. Ayrıştırılamayan
    // makale aday üretmez; istenen bölüm yine açılır.
    QList<Bolum> bolumler;
    QSet<QString> aranan;
    for (qsizetype i = 0; i < makaleler.size(); ++i) {
        QSet<QString> dogrulanacak;
        try {
            bolumler << pirlantaHam(int(i), nesne(makaleler[i]), &dogrulanacak);
        } catch (const KulliyatHatasi&) {
            qCWarning(lcKulliyat) << "Bölüm dışı notlar: makale" << i << "ayrıştırılamadı";
            continue;
        }
        for (const QString& h : cozulmeyenler(bolumler.last(), dogrulanacak).keys())
            aranan << h;
    }
    auto notlar = std::make_shared<QHash<QString, QList<DisNot>>>();
    for (const Bolum& b : std::as_const(bolumler)) {
        const NotDizini dizin(b);
        for (const QString& h : std::as_const(aranan)) {
            const QList<NotDilimi> n = notBul(dizin, -1, h);
            if (n.isEmpty() || yalnizNumara(n))   // boş not ölü hap olurdu
                continue;
            DisNot d{b.sira, notunNumarasi(n), notBloklari(n)};
            (*notlar)[h] << d;
        }
    }
    if (m_disNotKancasi)
        m_disNotKancasi(kitap.kaynak);
    const QMutexLocker kilit(&m_disNotKilidi);
    if (const DisNotlarP d = m_disNotlar.value(kitap.kaynak))
        return d;
    m_disNotlar.insert(kitap.kaynak, notlar);
    return notlar;
}

Bolum Kulliyat::pirlantaBolumu(const KitapBilgisi& kitap, int sira, const QJsonArray& makaleler) const
{
    QSet<QString> dogrulanacak;
    Bolum b = pirlantaHam(sira, nesne(makaleler[sira]), &dogrulanacak);
    const QHash<QString, QString> disarida = cozulmeyenler(b, dogrulanacak);
    if (!disarida.isEmpty()) {
        // Başka bölümdeki not: numarası işaretinkini tutan ilk aday (KT14'te 5 hedefin iki adayı var). Numarası tutmayan
        // not alınmaz: yalnız kimliğe bakmak yanlış nota götürür (O16).
        const DisNotlarP adaylar = disNotlar(kitap, makaleler);
        for (auto it = disarida.cbegin(); it != disarida.cend(); ++it)
            for (const DisNot& d : adaylar->value(it.key()))
                if (d.sira != sira && !it.value().isEmpty() && d.numara == it.value()) {
                    b.disNotlar.insert(it.key(), d.bloklar);
                    break;
                }
    }
    isaretleriDogrula(b, dogrulanacak);
    return b;
}

void isaretleriDogrula(Bolum& b, const QSet<QString>& dogrulanacak)
{
    if (dogrulanacak.isEmpty())
        return;
    static const QRegularExpression sayi(QStringLiteral("\\d+"));
    QSet<QString> notsuz;
    QHash<QString, QString> numarasi;   // hedef → notun numarası (bulunanlar)
    const NotDizini dizin(b);
    for (const QString& h : dogrulanacak) {
        const QList<NotDilimi> n = notBul(dizin, -1, h);
        if (n.isEmpty())
            notsuz << h;
        else
            numarasi.insert(h, notunNumarasi(n));
    }
    // Numara da tutmalı (iki yanda da varsa): kimlik bir not kaymışsa yanlış nota gidilmez. Numarasız not (Prizma 9
    // _ftn1: bağlantı notun bütün metnini sarar) ve rakamsız parça (bağlantının boşluk düğümü) denetlenmez.
    for (const Sayfa& s : std::as_const(b.sayfalar))
        for (const Blok& k : s.bloklar)
            for (const Parca& p : k.parcalar) {
                if (p.tur != ParcaTuru::DipnotIsareti || !numarasi.contains(p.hedef))
                    continue;
                const QString isaretin = sayi.match(p.metin).captured(), notun = numarasi.value(p.hedef);
                if (!isaretin.isEmpty() && !notun.isEmpty() && isaretin != notun)
                    notsuz << p.hedef;
            }
    if (notsuz.isEmpty())
        return;
    for (Sayfa& s : b.sayfalar)
        for (Blok& k : s.bloklar)
            for (Parca& p : k.parcalar)
                if (p.tur == ParcaTuru::DipnotIsareti && notsuz.contains(p.hedef)) {
                    p.tur = ParcaTuru::Metin;
                    p.hedef.clear();
                }
}

// --- Dua, Arapça kitaplar ve tesbihat: Herkul'ün işaretli dizgileri ---

namespace {

std::pair<QJsonArray, QString> arapcaGirdiler(const QJsonObject& kok)
{
    const QJsonValue sayfalar = kok.value(u"pages");
    if (!sayfalar.isNull() && !sayfalar.isUndefined())
        return {dizi(sayfalar), QStringLiteral("pages")};
    return {dizi(kok.value(u"babs")), QStringLiteral("babs")};
}

bool bosDeger(const QJsonValue& v)
{
    return v.isNull() || v.isUndefined();
}

} // namespace

QStringList Kulliyat::girdiBasliklari(const KitapBilgisi& kitap) const
{
    const BelgeP belge = json(kitap.kaynak);
    const QJsonObject kok = nesne(belge->kok);
    QStringList basliklar;
    switch (kitap.bicim) {
    case Bicim::ArapcaKitap: {
        const QString baslik = dizgiYaDaBos(nesne(kok.value(u"title")), u"tr");
        const QJsonArray girdiler = arapcaGirdiler(kok).first;
        for (qsizetype i = 0; i < girdiler.size(); ++i) {
            const QJsonObject g = nesne(girdiler[i]);
            QJsonValue etiket = g.value(u"page");
            if (bosDeger(etiket))
                etiket = g.value(u"bab");
            basliklar << baslik + QStringLiteral(" — ")
                             + (bosDeger(etiket) ? QString::number(i + 1) : ic::kotlinMetni(etiket));
        }
        break;
    }
    case Bicim::Dua: {
        const QString baslik = dizgiYaDaBos(kok, u"title");
        for (const QJsonValue& g : dizi(kok.value(u"entries")))
            basliklar << baslik + QStringLiteral(" — ") + ic::kotlinMetni(nesne(g).value(u"order"));
        break;
    }
    default:
        basliklar = belge->anahtarSirasi.value(QString(u""));
    }
    return basliklar;
}

void Kulliyat::girdiKur(const KitapBilgisi& kitap, int sira, MetinKurucu& metin, QList<Blok>& bloklar) const
{
    const BelgeP belge = json(kitap.kaynak);
    const QJsonObject kok = nesne(belge->kok);
    const QString ar = QStringLiteral("ar"), tr = QStringLiteral("tr");
    switch (kitap.bicim) {
    case Bicim::ArapcaKitap: {
        const auto [girdiler, alan] = arapcaGirdiler(kok);
        const QJsonObject g = nesne(girdiler[sira]);
        const QJsonObject ekler = nesne(g.value(u"extras"));
        QStringList sira_ = belge->anahtarSirasi.value(QStringLiteral("/%1/%2/extras").arg(alan).arg(sira));
        if (sira_.isEmpty())
            sira_ = ekler.keys();
        for (const QString& anahtar : sira_) {
            const QJsonValue ek = ekler.value(anahtar);
            if (!ek.isObject())
                continue;
            for (const QString& dil : {ar, tr})
                ic::isaretli(nesne(ek).value(dil), dil, metin, bloklar);
        }
        for (const QString& dil : {ar, tr})
            ic::isaretli(g.value(dil), dil, metin, bloklar);
        break;
    }
    case Bicim::Dua: {
        const QJsonObject g = nesne(dizi(kok.value(u"entries"))[sira]);
        ic::isaretli(g.value(u"arabic"), ar, metin, bloklar);
        ic::isaretli(g.value(u"meaning"), tr, metin, bloklar);
        break;
    }
    default: {
        const QString anahtar = belge->anahtarSirasi.value(QString(u"")).value(sira);
        ic::tesbihat(kok.value(anahtar), metin, bloklar);
    }
    }
}

// --- Kitaplarım: Risale düzeni; basılı sayfa numarası yok, kitap bütünüyle Arapça ağırlıklı olabilir ---

Bolum Kulliyat::kitaplarimBolumu(const KitapBilgisi& kitap, int sira) const
{
    // Bekleyen bölüm (paket v3): başlığıyla, metni boş ve bloksuz tek sayfa; parçası henüz pakette yok, hata değil.
    if (const auto durumlar = bolumDurumu(nesne(json(kitap.kaynak)->kok))) {
        const auto bolumler = risaleBolumleri(kitap);
        if (sira >= 0 && sira < bolumler.size() && !hazirMi(*durumlar, bolumler[sira].second))
            return Bolum{sira, bolumler[sira].first, {Sayfa{}}, {}};
    }
    Bolum b = risaleBolumu(kitap, sira);
    for (Sayfa& s : b.sayfalar)
        s.no.reset();
    return b;
}

void Kulliyat::kitaplarimTara(const KitapBilgisi& kitap, const std::function<bool(const Bolum&)>& her) const
{
    // Yalnız harfler sayılır (hareke, rakam, noktalama değil); Arap harfi: Unicode'un Arapça yazısı.
    qint64 harf = 0, arap = 0;
    const int n = int(bolumler(kitap).size());
    for (int i = 0; i < n; ++i) {
        const Bolum b = kitaplarimBolumu(kitap, i);
        for (const QChar c : b.metin) {
            if (!c.isLetter())
                continue;
            ++harf;
            if (c.script() == QChar::Script_Arabic)
                ++arap;
        }
        if (!her(b))
            return;
    }
    QMutexLocker kilit(&m_agirlikKilidi);
    m_arapcaAgirlikli.insert(kitap.kimlik, harf > 0 && arap * 100 >= harf * arapcaAgirlikEsigi);
}

bool Kulliyat::arapcaAgirlikli(const KitapBilgisi& kitap) const
{
    const auto bak = [&]() -> std::optional<bool> {
        QMutexLocker kilit(&m_agirlikKilidi);
        const auto it = m_arapcaAgirlikli.constFind(kitap.kimlik);
        return it == m_arapcaAgirlikli.cend() ? std::nullopt : std::optional(*it);
    };
    if (const auto v = bak())
        return *v;
    // Uygulamada buraya düşülmez: kitap ancak paket denetimi (kitaplarimTara) bittikten sonra açılabilir.
    try {
        kitaplarimTara(kitap, [](const Bolum&) { return true; });
    } catch (const KulliyatHatasi& h) {
        HataKaydi::yaz(HataKodu::Kutuphane, h);
        return false;   // paketin başka bir parçası okunamadı: istenen bölüm yine açılır, sonuç saklanmaz
    }
    return bak().value_or(false);
}

void Kulliyat::kitaplarimUnut(const QString& kimlik) const
{
    if (m_kitaplarimKoku.isEmpty() || !kitaplarimKimligi(kimlik))
        return;
    {
        QMutexLocker kilit(&m_agirlikKilidi);
        m_arapcaAgirlikli.remove(kimlik);
    }
    const QString onek = m_kitaplarimKoku + u'/' + kimlik + u'/';
    QMutexLocker kilit(&m_kilit);
    m_onbellek.removeIf([&](const auto& girdi) { return girdi.first.startsWith(onek); });
}

bool Kulliyat::bolumHazir(const QString& kimlik, int bolum) const
{
    if (!kitaplarimKimligi(kimlik))
        return true;   // külliyatın bekleyen bölümü yok (Android HerkulLibrary.bolumHazir)
    try {
        const std::optional<KitapBilgisi> k = kitap(kimlik);
        if (!k)
            return false;
        const auto bolumler = risaleBolumleri(*k);
        if (bolum < 0 || bolum >= bolumler.size())
            return false;
        const auto durumlar = bolumDurumu(nesne(json(k->kaynak)->kok));
        return !durumlar || hazirMi(*durumlar, bolumler[bolum].second);
    } catch (const KulliyatHatasi& h) {
        HataKaydi::yaz(HataKodu::Kutuphane, h);
        return false;
    }
}

PdfBilgisi Kulliyat::pdfBilgisi(const QString& kimlik) const
{
    if (!kitaplarimKimligi(kimlik))
        return {};
    try {
        const std::optional<KitapBilgisi> k = kitap(kimlik);
        if (!k)
            return {};
        const QJsonObject kok = nesne(json(k->kaynak)->kok);
        const QJsonObject meta = kok.value(u"meta").toObject();
        const QJsonValue surum = meta.value(u"bicimSurumu");
        const std::optional<int> sayi = tamsayi(meta, u"kaynakSayfaSayisi");
        if (!surum.isDouble() || surum.toDouble() < 3 || !sayi || *sayi < 1)
            return {};
        PdfBilgisi p;
        p.sayfaSayisi = std::min(*sayi, kaynakSayfaAzami);
        p.taranmis = meta.value(u"denetim").toObject().value(u"taranmis").toBool();
        QHash<int, int> tocSayfasi;   // toc pageNumber → kaynakSayfa
        for (const QJsonValue& d : dizi(kok.value(u"toc"))) {
            const QJsonObject o = nesne(d);
            if (const auto no = tamsayi(o, u"pageNumber"); no && !tocSayfasi.contains(*no))
                tocSayfasi.insert(*no, kaynakSayfasi(o.value(u"kaynakSayfa")));
        }
        const auto durumlar = bolumDurumu(kok);
        for (const auto& [baslik, nolar] : risaleBolumleri(*k)) {
            Q_UNUSED(baslik);
            p.ilkSayfalar << (nolar.isEmpty() ? 0 : tocSayfasi.value(nolar.first(), 0));
            p.bekleyen << (durumlar && !hazirMi(*durumlar, nolar));
        }
        return p;
    } catch (const KulliyatHatasi&) {
        return {};
    }
}

int Kulliyat::kaynakSayfa(const QString& kimlik, int sira, int ham) const
{
    if (!kitaplarimKimligi(kimlik))
        return 0;
    try {
        const std::optional<KitapBilgisi> k = kitap(kimlik);
        if (!k)
            return 0;
        const auto bolumler = risaleBolumleri(*k);
        if (sira < 0 || sira >= bolumler.size())
            return 0;
        const QJsonObject kok = nesne(json(k->kaynak)->kok);
        const QList<int>& nolar = bolumler[sira].second;
        int sayfa = 0;   // bölümün ilk sayfası: içindekilerdeki kaynakSayfa
        if (!nolar.isEmpty())
            for (const QJsonValue& d : dizi(kok.value(u"toc"))) {
                const QJsonObject o = nesne(d);
                if (tamsayi(o, u"pageNumber") == nolar.first()) {
                    sayfa = kaynakSayfasi(o.value(u"kaynakSayfa"));
                    break;
                }
            }
        if (const auto durumlar = bolumDurumu(kok); durumlar && !hazirMi(*durumlar, nolar))
            return sayfa;
        // Ağırlık ölçülmeden (kitaplarimBolumu): yalnız işaretlerin ofseti gerekir.
        const Bolum b = kitaplarimBolumu(*k, sira);
        for (const Sayfa& s : b.sayfalar)
            for (const Blok& blok : s.bloklar) {
                if (blok.tur != BlokTuru::SayfaIsareti || blok.kaynakSayfa == 0)
                    continue;
                if (blok.bas() > ham)
                    return sayfa;
                sayfa = blok.kaynakSayfa;
            }
        return sayfa;
    } catch (const KulliyatHatasi&) {
        return 0;
    }
}

void Kulliyat::kitaplarimBasliklariAyarla(const QHash<QString, QPair<QString, QString>>& basliklar) const
{
    QMutexLocker k(&m_baslikKilidi);
    m_basliklar = basliklar;
}

QString Kulliyat::kitaplarimVarligi(const QString& kimlik, const QString& varlik) const
{
    if (m_kitaplarimKoku.isEmpty() || !kitaplarimKimligi(kimlik) || !varlikAdi(varlik))
        return {};
    ++isParcacigiErisimi;   // diske dokunur (stat)
    // R18: kitap klasörü, assets ve dosyanın kendisi sembolik bağ olamaz (bağ izlenirse yol paketin dışına çıkar).
    const QString kitap = m_kitaplarimKoku + u'/' + kimlik;
    const QString klasor = kitap + QStringLiteral("/assets");
    for (const QString& k : {kitap, klasor})
        if (const QFileInfo f(k); f.isSymLink() || !f.isDir())
            return {};
    const QString yol = klasor + u'/' + varlik;
    const QFileInfo f(yol);
    return !f.isSymLink() && f.isFile() ? yol : QString();
}

QString Kulliyat::kitaplarimKlasoru(const QString& kimlik) const
{
    if (m_kitaplarimKoku.isEmpty() || !kitaplarimKimligi(kimlik))
        return {};
    return m_kitaplarimKoku + u'/' + kimlik + u'/';
}

QString Kulliyat::kapakYolu(const KitapBilgisi& kitap) const
{
    ++isParcacigiErisimi;
    if (kitap.bicim == Bicim::Kitaplarim) {
        const QDir klasor(kitap.kaynak.left(kitap.kaynak.lastIndexOf(u'/')));
        const QStringList adaylar = klasor.entryList({QStringLiteral("cover.*")}, QDir::Files, QDir::Name);
        return adaylar.isEmpty() ? QString() : klasor.filePath(adaylar.first());
    }
    const QDir kapaklar(m_kok + QStringLiteral("/covers"));
    QMutexLocker kilit(&m_kapakKilidi);
    if (!m_kapaklar)   // covers/ bir kez listelenir (ad sırasıyla)
        m_kapaklar = kapaklar.entryList(QDir::Files, QDir::Name);
    // QDir ad süzgeci "<slug>.*" gibi: büyük/küçük harf duyarsız, ilk eşleşen ad.
    const QString onek = kitap.slug + u'.';
    for (const QString& ad : std::as_const(*m_kapaklar))
        if (ad.startsWith(onek, Qt::CaseInsensitive))
            return kapaklar.filePath(ad);
    return {};
}

bool notDevami(const Blok& blok)
{
    return blok.tur == BlokTuru::Dipnot && blok.notCapalari.isEmpty()
           && std::none_of(blok.parcalar.cbegin(), blok.parcalar.cend(), [](const Parca& p) { return p.numara; });
}

Blok NotDilimi::kesit() const
{
    Blok b = *blok;
    if (bas == INT_MIN && son == INT_MAX)
        return b;
    b.parcalar.clear();
    for (const Parca& p : blok->parcalar) {
        if (p.tur == ParcaTuru::SatirSonu) {
            if (p.bas > bas && p.bas < son)
                b.parcalar << p;
            continue;
        }
        const int ib = std::max(p.bas, bas), is = std::min(p.son(), son);
        if (ib >= is)
            continue;
        Parca k = p;
        k.bas = ib;
        k.metin = p.metin.mid(ib - p.bas, is - ib);
        b.parcalar << k;
    }
    return b;
}

namespace {

bool yaziVar(const Blok& b)
{
    return std::any_of(b.parcalar.cbegin(), b.parcalar.cend(),
                       [](const Parca& p) { return p.tur != ParcaTuru::SatirSonu && !ic::kotlinBos(p.metin); });
}

} // namespace

NotDizini::NotDizini(const Bolum& bolum) : bolum_(&bolum)
{
    for (const Sayfa& s : bolum.sayfalar)
        for (const Blok& b : s.bloklar)
            bloklar_ << &b;
    // Hedefi içeren ilk blok kazanır: sondan başa kurulur, QHash::insert üstüne yazar.
    for (qsizetype i = bloklar_.size() - 1; i >= 0; --i) {
        for (auto it = bloklar_[i]->notCapalari.cbegin(); it != bloklar_[i]->notCapalari.cend(); ++it)
            notCapasi_.insert(it.key(), i);
        for (const QString& c : bloklar_[i]->capalar)
            capasi_.insert(c, i);
    }
}

QList<NotDilimi> notBul(const Bolum& bolum, int sayfaSirasi, const QString& hedef)
{
    if (hedef.isEmpty())
        return {};
    return notBul(NotDizini(bolum), sayfaSirasi, hedef);
}

QList<NotDilimi> notBul(const NotDizini& dizin, int sayfaSirasi, const QString& hedef)
{
    if (hedef.isEmpty())
        return {};
    const Bolum& bolum = *dizin.bolum_;
    if (sayfaSirasi >= 0 && sayfaSirasi < bolum.sayfalar.size())
        for (const Blok& d : bolum.sayfalar[sayfaSirasi].dipnotlar)
            if (d.kimlik == hedef)
                return {NotDilimi{&d}};
    const QList<const Blok*>& bloklar = dizin.bloklar_;
    qsizetype i = dizin.notCapasi_.value(hedef, -1);
    const bool capasi = i >= 0;
    if (!capasi)
        i = dizin.capasi_.value(hedef, -1);
    if (i < 0) {
        QList<NotDilimi> dis;
        if (const auto it = bolum.disNotlar.constFind(hedef); it != bolum.disNotlar.cend())
            for (const Blok& b : *it)   // const: işaretçiler bolum'daki listeye gider
                dis << NotDilimi{&b};
        return dis;
    }
    const Blok* ilk = bloklar[i];
    QList<NotDilimi> sonuc{NotDilimi{ilk}};
    if (capasi) {
        NotDilimi& d = sonuc.first();
        d.bas = ilk->notCapalari.value(hedef);
        for (const int baska : ilk->notCapalari)
            if (baska > d.bas && baska < d.son)
                d.son = baska;
        if (d.son != INT_MAX)
            return sonuc;   // bloktaki sonraki notta biter
        d.bas = d.bas <= ilk->bas() ? INT_MIN : d.bas;
    }
    // InDesign sayfa sonunda bölünen notun kalanını sonraki sayfada aynı kimlikli _idFootnote'a koyar (Kırık Testi 14'te
    // beş not): o blok da devamdır.
    const auto ayniNot = [&](const Blok& b) {
        return b.tur == BlokTuru::Dipnot && b.notCapalari.size() == 1 && b.notCapalari.contains(hedef)
               && std::none_of(b.parcalar.cbegin(), b.parcalar.cend(), [](const Parca& p) { return p.numara; });
    };
    qsizetype j = i + 1;
    if (ilk->tur == BlokTuru::Dipnot)
        for (; j < bloklar.size() && (notDevami(*bloklar[j]) || ayniNot(*bloklar[j])); ++j)
            sonuc << NotDilimi{bloklar[j], INT_MIN, INT_MAX, ayniNot(*bloklar[j])};
    if (capasi) {
        // Sonraki not bloğu başka bir notla başlamıyorsa baştaki yazı bu notun devamıdır (Word, sayfa sonunda bölünen not).
        // Çapasız Notice paragrafı bütünüyle devamdır (kendi "[n]" numarasıyla başlamıyorsa: o ayrı, çapası yitik nottur);
        // aradaki gövde blokları (sonraki sayfanın metni) atlanır.
        static const QRegularExpression numarali(QStringLiteral("^\\s*\\[\\d+\\]"));
        for (; j < bloklar.size(); ++j) {
            const Blok* b = bloklar[j];
            if (b->notCapalari.isEmpty() && !b->wordNotu)
                continue;
            if (b->notCapalari.isEmpty()) {
                QString yazi;
                for (const Parca& p : b->parcalar)
                    yazi += p.metin;
                if (!yaziVar(*b) || numarali.match(yazi).hasMatch())
                    break;
                sonuc << NotDilimi{b, INT_MIN, INT_MAX, true};
                continue;
            }
            const int ilkNot = *std::min_element(b->notCapalari.cbegin(), b->notCapalari.cend());
            const NotDilimi devam{b, INT_MIN, ilkNot, true};
            if (ilkNot > b->bas() && yaziVar(devam.kesit()))
                sonuc << devam;
            break;
        }
    }
    return sonuc;
}

QList<Blok> notBloklari(const QList<NotDilimi>& not_)
{
    QList<Blok> sonuc;
    for (const NotDilimi& d : not_) {
        Blok k = d.kesit();
        if (!d.akis || sonuc.isEmpty()) {
            sonuc << std::move(k);
            continue;
        }
        QList<Parca>& o = sonuc.last().parcalar;
        while (!o.isEmpty() && o.last().tur == ParcaTuru::SatirSonu)
            o.removeLast();
        while (!k.parcalar.isEmpty() && k.parcalar.first().tur == ParcaTuru::SatirSonu)
            k.parcalar.removeFirst();
        if (o.isEmpty() || k.parcalar.isEmpty()) {
            o += k.parcalar;
            continue;
        }
        const QString& sol = o.last().metin;
        const QString& sag = k.parcalar.first().metin;
        if (!sol.isEmpty() && !sag.isEmpty() && !sol.back().isSpace() && !sag.front().isSpace()) {
            Parca bosluk = k.parcalar.first();
            bosluk.tur = ParcaTuru::Metin;
            bosluk.numara = false;
            bosluk.metin = QStringLiteral(" ");
            o << bosluk;
        }
        o += k.parcalar;
    }
    return sonuc;
}

QString notunNumarasi(const QList<NotDilimi>& not_)
{
    if (not_.isEmpty())
        return {};
    QString yazi;
    for (const Parca& p : not_.first().kesit().parcalar) {
        if (p.tur == ParcaTuru::SatirSonu)
            continue;
        yazi += p.metin;
        if (!ic::kotlinBos(yazi))
            break;
    }
    static const QRegularExpression sayi(QStringLiteral("^\\s*[\\[(]?\\s*(\\d+)"));
    return sayi.match(yazi).captured(1);
}

QString dipnotMetni(const Bolum& bolum, int sayfaSirasi, const QString& hedef)
{
    const QList<NotDilimi> not_ = notBul(bolum, sayfaSirasi, hedef);
    if (not_.isEmpty())
        return {};
    QString s;
    for (const Parca& p : not_.first().kesit().parcalar)
        if (p.tur != ParcaTuru::SatirSonu)
            s += p.metin;
    return ic::kotlinKirp(ic::javaBosluklariTekle(s));
}

} // namespace kelam
