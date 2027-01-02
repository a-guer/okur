#include "cekirdek/baglanti/Onizleme.h"

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/baglanti/AdresDenetimi.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/KitapSunucusu.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace kelam::baglanti {

namespace {

constexpr int SONUC_SURUMU = 1;
constexpr int AD_AZAMI_HARF = 120;
constexpr int AD_AZAMI_BAYT = 200;

struct Bozuk {};

[[noreturn]] void bozuk()
{
    throw Bozuk{};
}

QString dize(const QJsonObject& o, QStringView ad)
{
    const QJsonValue v = o.value(ad);
    if (!v.isString())
        bozuk();
    return v.toString();
}

bool mantik(const QJsonObject& o, QStringView ad)
{
    const QJsonValue v = o.value(ad);
    if (!v.isBool())
        bozuk();
    return v.toBool();
}

QJsonArray dizi(const QJsonObject& o, QStringView ad)
{
    const QJsonValue v = o.value(ad);
    if (!v.isArray())
        bozuk();
    return v.toArray();
}

QList<QJsonObject> nesneler(const QJsonArray& a)
{
    QList<QJsonObject> l;
    l.reserve(a.size());
    for (const QJsonValue& v : a) {
        if (!v.isObject())
            bozuk();
        l.append(v.toObject());
    }
    return l;
}

void surumDenetle(const QJsonObject& json)
{
    const QJsonValue s = json.value(u"surum");
    if (!s.isDouble() || s.toDouble() != SONUC_SURUMU)
        bozuk();
}

Parca parcaAyristir(const QJsonObject& o, bool turlu)
{
    Parca p;
    p.kimlik = dize(o, u"kimlik");
    p.tur = turlu ? dize(o, u"tur") : QString();
    p.md = dize(o, u"md");
    p.bloklar = dizi(o, u"bloklar");
    p.listeBas = mantik(o, u"liste_bas");
    p.listeSon = mantik(o, u"liste_son");
    return p;
}

template <class F>
auto ayristir(F&& f) -> decltype(f())
{
    try {
        return f();
    } catch (const Bozuk&) {
        throw KitapHatasi(u"onizleme_hazirlanamadi"_s, KitapMetinleri::ONIZLEME_HAZIRLANAMADI);
    }
}

bool gorunmez(char32_t k)
{
    switch (QChar::category(k)) {
    case QChar::Other_Control:
    case QChar::Other_Surrogate:
    case QChar::Other_Format:
        return true;
    default: return false;
    }
}

bool asciiBosluk(char32_t k)
{
    return k == u' ' || k == u'\t' || k == u'\n' || k == 0x0B || k == u'\f' || k == u'\r';
}

} // namespace

OnizlemeSonucu onizlemeAyristir(const QJsonObject& json)
{
    return ayristir([&] {
        surumDenetle(json);
        OnizlemeSonucu s;
        s.baslik = dize(json, u"baslik");
        s.yazar = dize(json, u"yazar");
        s.taban = dize(json, u"taban");
        for (const QJsonObject& o : nesneler(dizi(json, u"parcalar")))
            s.parcalar.append(parcaAyristir(o, true));
        for (const QJsonObject& o : nesneler(dizi(json, u"resimler")))
            s.resimler.append({dize(o, u"kimlik"), dize(o, u"kaynak"), o.value(u"alt").toString()});
        return s;
    });
}

QList<Parca> mdYanitiAyristir(const QJsonObject& json)
{
    return ayristir([&] {
        surumDenetle(json);
        QList<Parca> l;
        for (const QJsonObject& o : nesneler(dizi(json, u"parcalar")))
            l.append(parcaAyristir(o, false));
        return l;
    });
}

QString onizlemeHataMetni(const KitapHatasi& h, bool ilkIstek)
{
    namespace M = KitapMetinleri;
    if (h.kod == u"onizleme_bos")
        return M::ONIZLEME_BOS;
    if (h.kod == u"yazi_cok_uzun")
        return M::YAZI_COK_UZUN;
    if (h.kod == u"onizleme_sinirli")
        return M::ONIZLEME_YOGUN;
    if (h.kod == u"onizleme_hazirlanamadi" || h.kod == u"bad_onizleme")
        return M::ONIZLEME_HAZIRLANAMADI;
    if (h.kod == u"sayfa_cok_buyuk")
        return M::SAYFA_COK_BUYUK;
    if (h.kod == u"not_found" || h.durum == 404)
        return ilkIstek ? M::ONIZLEME_DESTEKLENMIYOR : M::ONIZLEME_HAZIRLANAMADI;
    return h.kullaniciMetni;
}

bool hamYetkiGecersiz(const QString& adres)
{
    static const QRegularExpression semaOneki(u"^[A-Za-z][A-Za-z0-9+.-]*:"_s);
    const QString t = adres.trimmed();
    const QRegularExpressionMatch m = semaOneki.match(t);
    const qsizetype bas = m.hasMatch() ? m.capturedLength() : 0;
    qsizetype i = bas;
    while (i < t.size() && (t.at(i) == u'/' || t.at(i) == u'\\'))
        ++i;
    if (i - bas < 2)
        return false;
    qsizetype son = i;
    while (son < t.size() && t.at(son) != u'/' && t.at(son) != u'?' && t.at(son) != u'#')
        ++son;
    const QStringView yetki = QStringView(t).mid(i, son - i);
    return yetki.contains(u'@') || yetki.contains(u'\\') || yetki.contains(u"%5c"_s, Qt::CaseInsensitive);
}

std::optional<QUrl> resimAdresi(const QUrl& sayfa, const QString& taban, const QString& kaynak)
{
    const QString t = taban.trimmed();
    QUrl tabanUrl = sayfa;
    if (!t.isEmpty() && !hamYetkiGecersiz(t)) {
        const QUrl g(t, QUrl::TolerantMode);
        if (g.isValid()) {
            const QUrl c = sayfa.resolved(g);
            if (c.isValid() && !c.host().isEmpty())
                tabanUrl = c;
        }
    }
    const QString k = kaynak.trimmed();
    if (k.isEmpty() || hamYetkiGecersiz(k))
        return std::nullopt;
    const QUrl g(k, QUrl::TolerantMode);
    if (!g.isValid())
        return std::nullopt;
    QUrl u = tabanUrl.resolved(g);
    if (!u.isValid() || adresHatasi(u))
        return std::nullopt;
    u.setFragment(QString());
    if (u.port() == 443)
        u.setPort(-1);
    if (const auto ip = yaziliIp(u); ip && ip->protocol() == QAbstractSocket::IPv4Protocol)
        u.setHost(ip->toString());
    return u;
}

bool resimKimligiGecerli(const QString& kimlik)
{
    static const QRegularExpression desen(QRegularExpression::anchoredPattern(u"r[0-9]{1,6}"_s));
    return desen.match(kimlik).hasMatch();
}

bool resimBoyutuUygun(int g, int y)
{
    return g > 0 && y > 0 && qint64(g) * y <= PIKSEL_AZAMI && std::max(g, y) <= KENAR_AZAMI
           && std::min(g, y) >= SUS_KENAR;
}

namespace {

// Android KitapKopyasi.gorunurMu: denetim, satır/paragraf ayırıcı, vekil, özel kullanım ve atanmamış kod noktaları
// atılır; biçim karakterlerinden yalnız ZWNJ/ZWJ kalır.
bool dosyaAdindaGorunur(char32_t k)
{
    switch (QChar::category(k)) {
    case QChar::Other_Control:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
    case QChar::Other_Surrogate:
    case QChar::Other_PrivateUse:
    case QChar::Other_NotAssigned:
        return false;
    case QChar::Other_Format:
        return k == 0x200C || k == 0x200D;
    default:
        return true;
    }
}

// Android KitapKopyasi.kisalt: 200 bayt / 120 UTF-16 birimi (uzantı dahil), sonda boşluk yok, boşsa "kitap".
QString dosyaAdiKisalt(const QString& govde, const QString& uzanti)
{
    QString sonuc;
    qint64 bayt = uzanti.toUtf8().size();
    for (const char32_t k : govde.toUcs4()) {
        const QString h = QString::fromUcs4(&k, 1);
        bayt += k < 0x80 ? 1 : k < 0x800 ? 2 : k < 0x10000 ? 3 : 4;
        if (bayt > AD_AZAMI_BAYT || sonuc.size() + h.size() + uzanti.size() > AD_AZAMI_HARF)
            break;
        sonuc += h;
    }
    while (!sonuc.isEmpty() && sonuc.back().isSpace())
        sonuc.chop(1);
    return (sonuc.isEmpty() ? u"kitap"_s : sonuc) + uzanti;
}

} // namespace

QString paketAdi(const QString& baslik)
{
    // Android BaglantiAkisi.paketAdi ile aynı iki aşama. 1) Cc/Cs/Cf atılır, yol ayırıcısı `_`, ASCII boşluklar teke
    // iner, baştaki noktalar atılır; boşsa "Adsız yazı".
    QString temiz;
    for (const char32_t k : baslik.toUcs4()) {
        if (gorunmez(k))
            continue;
        temiz += (k == U'/' || k == U'\\') ? QString(u'_') : QString::fromUcs4(&k, 1);
    }
    QStringList kelimeler;
    QString kelime;
    for (const char32_t k : temiz.toUcs4()) {
        if (asciiBosluk(k)) {
            if (!kelime.isEmpty())
                kelimeler << std::exchange(kelime, {});
        } else {
            kelime += QString::fromUcs4(&k, 1);
        }
    }
    if (!kelime.isEmpty())
        kelimeler << kelime;
    QString govde = kelimeler.join(u' ');
    while (govde.startsWith(u'.'))
        govde.remove(0, 1);
    if (govde.isEmpty())
        govde = KitapMetinleri::ADSIZ_YAZI;
    // 2) kitapDosyaAdi(govde + ".textpack"): görünmezler atılır, uçlardaki boşluk (baştaki nokta da) kırpılır, ad
    // ".textpack" uzantısıyla kısaltılır. Uzantının noktası da kırpıldıysa (gövde bütünüyle görünmezdi) Android gibi
    // uzantısız "textpack" kalır.
    QString ad;
    for (const char32_t k : (govde + u".textpack"_s).toUcs4()) {
        if (dosyaAdindaGorunur(k))
            ad += QString::fromUcs4(&k, 1);
    }
    while (!ad.isEmpty() && ad.back().isSpace())
        ad.chop(1);
    while (!ad.isEmpty() && (ad.front() == u'.' || ad.front().isSpace()))
        ad.remove(0, 1);
    if (!ad.contains(u'.'))
        return dosyaAdiKisalt(ad.isEmpty() ? u"kitap"_s : ad, {});
    const qsizetype nokta = ad.lastIndexOf(u'.');
    return dosyaAdiKisalt(ad.left(nokta), ad.mid(nokta));
}

QString geciciKok()
{
    return QDir::cleanPath(Kaynaklar::onbellekDizini() + u"/baglanti"_s);
}

void geciciPaketiSil(const QString& yol, const QString& kok)
{
    const QString temiz = QDir::cleanPath(QFileInfo(yol).absoluteFilePath());
    const QString klasor = QFileInfo(temiz).absolutePath();
    if (!kok.isEmpty() && QFileInfo(klasor).absolutePath() == QDir::cleanPath(kok) && klasor != QDir::cleanPath(kok))
        QDir(klasor).removeRecursively();
    else
        QFile::remove(temiz);
}

bool onizlemeKimligiGecerli(const QString& kimlik)
{
    static const QRegularExpression desen(QRegularExpression::anchoredPattern(u"o[A-Za-z0-9_-]{22}"_s));
    return desen.match(kimlik).hasMatch();
}

} // namespace kelam::baglanti
