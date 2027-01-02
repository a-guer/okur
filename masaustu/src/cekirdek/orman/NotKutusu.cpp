#include "cekirdek/orman/NotKutusu.h"

#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/plan/Muhur.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <utility>

namespace kelam {

namespace {

using namespace not_kutusu;

// AOSP org.json JSONStringer.string: ", \ ve / ters bölüyle; \t \b \n \r \f; diğer denetim karakterleri \u00xx.
QString dize(const QString& v)
{
    QString s;
    s.reserve(v.size() + 2);
    s += u'"';
    for (const QChar c : v) {
        switch (c.unicode()) {
        case u'"':
        case u'\\':
        case u'/':
            s += u'\\';
            s += c;
            break;
        case u'\t': s += QLatin1String("\\t"); break;
        case u'\b': s += QLatin1String("\\b"); break;
        case u'\n': s += QLatin1String("\\n"); break;
        case u'\r': s += QLatin1String("\\r"); break;
        case u'\f': s += QLatin1String("\\f"); break;
        default:
            if (c.unicode() <= 0x1F)
                s += QStringLiteral("\\u%1").arg(int(c.unicode()), 4, 16, QLatin1Char('0'));
            else
                s += c;
        }
    }
    s += u'"';
    return s;
}

// org.json değer yazımı: tam sayı değerli sayı tam sayı olarak (JSONObject.numberToString), diğerleri Qt yazıcısıyla.
QString deger(const QJsonValue& v)
{
    switch (v.type()) {
    case QJsonValue::String: return dize(v.toString());
    case QJsonValue::Bool: return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QJsonValue::Null: return QStringLiteral("null");
    case QJsonValue::Double: {
        const double d = v.toDouble();
        if (std::isfinite(d) && d == std::trunc(d) && std::fabs(d) < 9.0e18)
            return QString::number(v.toInteger(qint64(d)));
        return json::yaz(v);
    }
    default: return json::yaz(v);
    }
}

using Alanlar = QList<std::pair<QString, QJsonValue>>;

QString nesne(const Alanlar& alanlar)
{
    QString s = QStringLiteral("{");
    for (qsizetype i = 0; i < alanlar.size(); ++i) {
        if (i > 0)
            s += u',';
        s += dize(alanlar.at(i).first);
        s += u':';
        s += deger(alanlar.at(i).second);
    }
    return s + u'}';
}

// sharedNotes'un ekleme sırası; nesnede olmayan alan atlanır, sıradışı alanlar sonra (anahtar sırasıyla).
const QStringList NOT_ALANLARI{QStringLiteral("id"),        QStringLiteral("bookId"),       QStringLiteral("bookTitle"),
                               QStringLiteral("type"),      QStringLiteral("text"),         QStringLiteral("note"),
                               QStringLiteral("color"),     QStringLiteral("chapterIndex"), QStringLiteral("createdAt"),
                               QStringLiteral("updatedAt")};

QString notMetni(const QJsonObject& o)
{
    Alanlar alanlar;
    for (const QString& ad : NOT_ALANLARI)
        if (o.contains(ad))
            alanlar.append({ad, o.value(ad)});
    for (auto it = o.constBegin(); it != o.constEnd(); ++it)
        if (!NOT_ALANLARI.contains(it.key()))
            alanlar.append({it.key(), it.value()});
    return nesne(alanlar);
}

qint64 bayt(const QString& s) { return s.toUtf8().size(); }

const QString ZARF = QStringLiteral("{\"notes\":[],\"sozcukNotlari\":[],\"favoriler\":[]}");

} // namespace

QString notKutusuMetni(const QJsonArray& notlar, const QList<KelimeNotuPaylasim>& sozcukNotlari,
                       const QList<FavoriPaylasim>& favoriler, int butce)
{
    QStringList kitap, kelime, fav;
    for (const QJsonValue& v : notlar)
        kitap << notMetni(v.toObject());
    for (const KelimeNotuPaylasim& k : sozcukNotlari)
        kelime << nesne({{QStringLiteral("sozcuk"), k.sozcuk},
                         {QStringLiteral("tdv_id"), k.tdvId},
                         {QStringLiteral("kubbealti_id"), k.kubbealtiId},
                         {QStringLiteral("metin"), k.metin.left(KELIME_NOTU_METIN_SINIRI)},
                         {QStringLiteral("tarih"), k.tarih}});
    for (const FavoriPaylasim& f : favoriler)
        fav << nesne({{QStringLiteral("sozcuk"), f.sozcuk},
                      {QStringLiteral("tdv_id"), f.tdvId},
                      {QStringLiteral("kubbealti_id"), f.kubbealtiId},
                      {QStringLiteral("tarih"), f.tarih}});
    qsizetype kitapSayisi = kitap.size(), kelimeSayisi = kelime.size(), favSayisi = fav.size();
    const auto boyutlar = [](const QStringList& l) {
        QList<qint64> b;
        for (const QString& s : l)
            b << bayt(s);
        return b;
    };
    const QList<qint64> kitapB = boyutlar(kitap), kelimeB = boyutlar(kelime), favB = boyutlar(fav);
    const auto listeBoyutu = [](const QList<qint64>& b, qsizetype n) {
        qint64 t = std::max<qint64>(0, n - 1);
        for (qsizetype i = 0; i < n; ++i)
            t += b.at(i);
        return t;
    };
    const auto toplam = [&] {
        return bayt(ZARF) + listeBoyutu(kitapB, kitapSayisi) + listeBoyutu(kelimeB, kelimeSayisi)
            + listeBoyutu(favB, favSayisi);
    };
    while (toplam() > butce && (kitapSayisi > 0 || kelimeSayisi > 0 || favSayisi > 0)) {
        if (favSayisi > 0)
            --favSayisi;
        else if (kelimeSayisi > 0)
            --kelimeSayisi;
        else
            --kitapSayisi;
    }
    const auto dizi = [](const QStringList& l, qsizetype n) { return u'[' + l.first(n).join(u',') + u']'; };
    return QStringLiteral("{\"notes\":") + dizi(kitap, kitapSayisi) + QStringLiteral(",\"sozcukNotlari\":")
        + dizi(kelime, kelimeSayisi) + QStringLiteral(",\"favoriler\":") + dizi(fav, favSayisi) + u'}';
}

QJsonArray paylasilanNotlar(const Depo& depo, const QHash<QString, QString>& kitapAdlari)
{
    // NoteDao.getNotesForSharing: type NOT LIKE 'pdf_ink_%' (SQLite LIKE: ASCII büyük/küçük harf duyarsız, '_' tek
    // karakter) ORDER BY updatedAt DESC LIMIT NOTES_SHARED_MAX.
    static const QRegularExpression murekkep(QStringLiteral("^pdf.ink."),
                                             QRegularExpression::CaseInsensitiveOption
                                                 | QRegularExpression::DotMatchesEverythingOption);
    QList<Isaret> isaretler;
    for (const Kayit& k : depo.kayitlar(isaret_ns::NOT)) {
        if (k.silindi || !k.doc)
            continue;
        Isaret i = Isaret::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
        if (murekkep.match(i.tur).hasMatch())
            continue;
        isaretler.append(std::move(i));
    }
    std::stable_sort(isaretler.begin(), isaretler.end(),
                     [](const Isaret& a, const Isaret& b) { return a.guncelleme > b.guncelleme; });
    if (isaretler.size() > NOTES_SHARED_MAX)
        isaretler.resize(NOTES_SHARED_MAX);
    QJsonArray notlar;
    qint64 kalan = NOTES_SHARED_BYTES;
    for (const Isaret& i : std::as_const(isaretler)) {
        const QJsonObject n{{QStringLiteral("id"), i.anahtar},
                            {QStringLiteral("bookId"), i.kitap},
                            {QStringLiteral("bookTitle"), kitapAdlari.value(i.kitap)},
                            {QStringLiteral("type"), i.tur},
                            {QStringLiteral("text"), i.secili.left(NOTE_TEXT_MAX)},
                            {QStringLiteral("note"), i.notMetni.left(NOTE_TEXT_MAX)},
                            {QStringLiteral("color"), i.renk},
                            {QStringLiteral("chapterIndex"), i.bolum},
                            {QStringLiteral("createdAt"), i.olusturma},
                            {QStringLiteral("updatedAt"), i.guncelleme}};
        kalan -= bayt(notMetni(n));
        if (kalan < 0)
            break;
        notlar.append(n);
    }
    return notlar;
}

QList<KelimeNotuPaylasim> paylasilacakKelimeNotlari(const SozlukOzeti& ozet, int sinir)
{
    struct Satir {
        KelimeNotuPaylasim n;
        QString anahtar;
    };
    QList<Satir> satirlar;
    for (auto it = ozet.notlar.cbegin(); it != ozet.notlar.cend(); ++it) {
        const auto sozcuk = ozet.sozcukler.constFind(it.key());   // INNER JOIN sozcuk
        if (sozcuk == ozet.sozcukler.cend())
            continue;
        for (const SozcukNotu& n : it.value())
            satirlar.append(
                Satir{KelimeNotuPaylasim{sozcuk->gorunen, sozcuk->tdvId, sozcuk->kubbealtiId, n.metin, n.guncelleme},
                      n.anahtar});
    }
    // ORDER BY n.guncelleme DESC, n.id DESC (yerel satır kimliği yerine not anahtarı).
    std::sort(satirlar.begin(), satirlar.end(), [](const Satir& a, const Satir& b) {
        return a.n.tarih != b.n.tarih ? a.n.tarih > b.n.tarih : a.anahtar > b.anahtar;
    });
    QList<KelimeNotuPaylasim> sonuc;
    for (qsizetype i = 0; i < satirlar.size() && i < sinir; ++i)
        sonuc << satirlar.at(i).n;
    return sonuc;
}

QList<FavoriPaylasim> paylasilacakFavoriler(const SozlukOzeti& ozet)
{
    QList<FavoriPaylasim> sonuc;
    for (const TdvSatiri& s : tdvSuz(ozet.tdvListesi(), QString(), Siralama::Eklenme))
        sonuc << FavoriPaylasim{s.baslik, s.tdvId, s.kubbealtiId, s.eklenme};
    return sonuc;
}

std::optional<QString> notKutusuMuhurle(const QByteArray& yoneticiNoktasi, const QString& kullanici,
                                        const QString& metin)
{
    return muhur::kutuMuhurle(yoneticiNoktasi, metin.toUtf8(), QStringLiteral("notes:") + kullanici);
}

} // namespace kelam
