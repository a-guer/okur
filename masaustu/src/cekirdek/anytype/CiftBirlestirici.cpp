#include "cekirdek/anytype/CiftBirlestirici.h"

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/SayfaAgaci.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <climits>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

const QString ID = u"id"_s;
const QString OP = u"op"_s;

// insert_blocks'un yeniden yazabildiği türler (AnyBlock v2 SPEC §5). Tablo, veri görünümü, düzen sütunları, özellik ve
// yapısal bloklar yük olarak yazılamaz ya da sayfaya özgüdür: onlar varsa sayfa birleştirilmez.
const QSet<QString> KOPYALANABILIR{u"paragraph"_s, u"heading_1"_s, u"heading_2"_s, u"heading_3"_s, u"quote"_s, u"code"_s,
    u"checkbox"_s, u"bulleted_list_item"_s, u"numbered_list_item"_s, u"toggle"_s, u"callout"_s, u"toggle_heading_1"_s,
    u"toggle_heading_2"_s, u"toggle_heading_3"_s, u"divider"_s, u"link"_s, u"bookmark"_s, u"file"_s, u"image"_s, u"video"_s,
    u"audio"_s, u"pdf"_s, u"embed"_s, u"table_of_contents"_s};

// Motorun yazılanı kanonikleştirmesine dayanıklı imza (SayfaYazici'deki gibi): tür + metnin etiketsiz harf ve rakamları.
QString imza(const QJsonObject& blok)
{
    static const QRegularExpression etiket(u"<[^>]*>"_s);
    QString m = blok.value(u"text"_s).toString();
    m.remove(etiket);
    QString s;
    for (const QChar c : m)
        if (c.isLetterOrNumber()) s += c.toLower();
    return ozet(blok.value(u"type"_s).toString() + u'\x1f' + s, 12);
}

// Okunan bloğun yük hâli: kimlik, mutlak girinti ve çıktıya özgü `fields` atılır.
QJsonObject yukBlogu(QJsonObject o, int goreli)
{
    for (const QString& a : {ID, u"indent"_s, u"fields"_s, u"relative_indent"_s}) o.remove(a);
    if (goreli > 0) o.insert(u"relative_indent"_s, goreli);
    return o;
}

// Düz okunuş + ağaç.
struct Belge {
    QJsonArray ham;
    Agac agac;
    explicit Belge(const QJsonArray& bloklar) : ham(bloklar), agac(bloklar) {}
    QJsonObject blok(int i) const { return ham.at(i).toObject(); }
    int boy() const { return int(agac.b.size()); }
};

// `secilen` indisleri (belge sırasıyla) tek bir yük dizisi: girinti, seçilen atalarının sayısıdır (seçilmemiş ata atlanır).
// Üst düzey sınırlarda BLOK_SINIRI'lik parçalara bölünür; tek alt ağaç sınırı aşarsa nullopt.
std::optional<QList<std::pair<QJsonArray, QStringList>>> parcalara(const Belge& b, QList<int> secilen, int ilkParcaBasi)
{
    std::sort(secilen.begin(), secilen.end());
    const QSet<int> kume(secilen.begin(), secilen.end());
    struct Oge {
        int i, derinlik;
    };
    QList<QList<Oge>> agaclar;
    for (const int i : std::as_const(secilen)) {
        int d = 0;
        for (int e = b.agac.b[i].ebeveyn; e >= 0; e = b.agac.b[e].ebeveyn) d += kume.contains(e);
        if (d == 0 || agaclar.isEmpty()) agaclar.append(QList<Oge>{});
        agaclar.last().append(Oge{i, d});
    }
    QList<std::pair<QJsonArray, QStringList>> sonuc;
    int yer = SayfaYazici::BLOK_SINIRI - ilkParcaBasi;
    for (const QList<Oge>& a : std::as_const(agaclar)) {
        if (a.size() > SayfaYazici::BLOK_SINIRI - (sonuc.isEmpty() ? ilkParcaBasi : 0)) return std::nullopt;
        if (sonuc.isEmpty() || a.size() > yer) {
            if (!sonuc.isEmpty()) yer = SayfaYazici::BLOK_SINIRI;
            sonuc.append(std::pair<QJsonArray, QStringList>{});
        }
        for (const Oge& o : a) {
            sonuc.last().first.append(yukBlogu(b.blok(o.i), o.derinlik));
            sonuc.last().second.append(b.agac.b[o.i].id);
        }
        yer -= int(a.size());
    }
    return sonuc;
}

bool altinda(const Belge& b, int i, int ata)
{
    for (int e = b.agac.b[i].ebeveyn; e >= 0; e = b.agac.b[e].ebeveyn)
        if (e == ata) return true;
    return false;
}

// Kayıttaki `surum` kimliklerinden gruplar: kök (ebeveyni grupta olmayan) ve ağaçta altındakiler, belge sırasıyla.
QList<QList<int>> surumGruplari(const Belge& b, const QMap<QString, QString>& surum)
{
    QList<int> kokler;
    for (auto it = surum.cbegin(); it != surum.cend(); ++it) {
        const int i = b.agac.bul(it.key());
        if (i < 0) continue;
        const int e = b.agac.b[i].ebeveyn;
        if (e >= 0 && surum.contains(b.agac.b[e].id)) continue;
        kokler << i;
    }
    std::sort(kokler.begin(), kokler.end());
    QList<QList<int>> l;
    for (const int k : std::as_const(kokler)) {
        QList<int> g{k};
        for (int j = k + 1; j < b.boy() && altinda(b, j, k); ++j) g << j;
        l << g;
    }
    return l;
}

QString grupImzasi(const Belge& b, const QList<int>& g)
{
    QJsonArray a;
    for (const int i : g) a << b.blok(i);
    return CiftBirlestirici::surumGrubuImzasi(a);
}

QStringList imzalari(const Belge& b, const QStringList& kimlikler)
{
    QStringList l;
    for (const QString& id : kimlikler) l << CiftBirlestirici::kopyaImzasi(b.blok(b.agac.bul(id)));
    return l;
}

bool hepsiSayfada(const Belge& b, const QStringList& kimlikler)
{
    return !kimlikler.isEmpty()
        && std::all_of(kimlikler.begin(), kimlikler.end(), [&](const QString& id) { return b.agac.bul(id) >= 0; });
}

QString jsonMetni(const QJsonValue& v)
{
    return QString::fromUtf8(v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)
                                         : QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
}

// ---- Yerel defter (anytype.sayfa.cift.<kitap>): yazılmakta ya da kimlikleri kayda henüz girmemiş not partileri ----
struct DefterGirdisi {
    QString fazla, not_;
    bool surum = false;
    QStringList fazlaBloklari;   // yükteki fazla blokları (sürüm partisinde başlık hariç)
    QStringList fazlaImzalari;   // onların kopya imzaları (`ta`ya yazılan): niyet uygulandı mı
    QStringList imzalar;         // yükün her bloğunun imzası
    QStringList kimlikler;       // oluşan kimlikler; boş: PATCH'in sonucu bilinmiyor (niyet)
    QString notKaydi;            // not partisinde fazla notunun kaydı (yalnız o notlu EslemeKaydi::yaz): kayda katmak için
};

QList<DefterGirdisi> defterCoz(const QString& metin)
{
    QList<DefterGirdisi> l;
    const QJsonArray a = QJsonDocument::fromJson(metin.toUtf8()).object().value(u"b"_s).toArray();
    for (const QJsonValue& v : a) {
        const QJsonObject o = v.toObject();
        DefterGirdisi g;
        g.fazla = o.value(u"f"_s).toString();
        g.not_ = o.value(u"n"_s).toString();
        g.surum = o.value(u"s"_s).toBool();
        g.notKaydi = o.value(u"r"_s).toString();
        for (const auto& [ad, hedef] : {std::pair{u"fb"_s, &g.fazlaBloklari}, std::pair{u"fi"_s, &g.fazlaImzalari},
                 std::pair{u"d"_s, &g.imzalar}, std::pair{u"k"_s, &g.kimlikler}})
            for (const QJsonValue& x : o.value(ad).toArray()) *hedef << x.toString();
        if (!g.fazla.isEmpty() && !g.not_.isEmpty() && !g.imzalar.isEmpty()) l << g;
    }
    return l;
}

QString defterYaz(const QList<DefterGirdisi>& l)
{
    if (l.isEmpty()) return {};
    QJsonArray a;
    for (const DefterGirdisi& g : l) {
        QJsonObject o{{u"f"_s, g.fazla}, {u"n"_s, g.not_}, {u"fb"_s, QJsonArray::fromStringList(g.fazlaBloklari)},
            {u"fi"_s, QJsonArray::fromStringList(g.fazlaImzalari)}, {u"d"_s, QJsonArray::fromStringList(g.imzalar)}};
        if (g.surum) o.insert(u"s"_s, true);
        if (!g.notKaydi.isEmpty()) o.insert(u"r"_s, g.notKaydi);
        if (!g.kimlikler.isEmpty()) o.insert(u"k"_s, QJsonArray::fromStringList(g.kimlikler));
        a << o;
    }
    return jsonMetni(QJsonObject{{u"b"_s, a}});
}

// Oluşan kimlikleri kalanın kaydına işler (fazlanın notuyla eşleyerek). Kayıtta zaten duran not ezilmez (kitap sayfası yazımı
// katmış ya da yazmış olabilir; I3); sürüm kimliklerinin bilinen özetleri korunur.
void girdiyiKat(EslemeKaydi* k, const DefterGirdisi& g)
{
    if (g.surum) {
        auto it = k->notlar.find(g.not_);
        if (it == k->notlar.end()) return;   // kalan not bu arada gitti: sürüm blokları kullanıcının
        for (const QString& id : g.kimlikler)
            if (!it->surum.contains(id)) it->surum.insert(id, u"-"_s);
        return;
    }
    if (k->notlar.contains(g.not_)) return;
    const EslemeKaydi fazlaKaydi = EslemeKaydi::coz(g.notKaydi);
    QHash<QString, QString> esle;
    for (int i = 0; i < g.fazlaBloklari.size() && i < g.kimlikler.size(); ++i) esle.insert(g.fazlaBloklari[i], g.kimlikler[i]);
    const auto liste = [&](const QStringList& l) {
        QStringList r;
        for (const QString& s : l)
            if (const QString c = esle.value(s); !c.isEmpty()) r << c;
        return r;
    };
    const auto harita = [&](const QMap<QString, QString>& m) {
        QMap<QString, QString> r;
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            if (const QString c = esle.value(it.key()); !c.isEmpty()) r.insert(c, it.value());
        return r;
    };
    EslemeKaydi::Not n = fazlaKaydi.notlar.value(g.not_);
    n.bloklar = liste(n.bloklar);
    n.kendi = liste(n.kendi);
    n.zemin = harita(n.zemin);
    n.surum = harita(n.surum);
    n.komsu.clear();   // kalanda komşuluk bilinmez: notun sınırı yeniden öğrenilir
    n.serbest.clear();
    n.ote.clear();
    if (n.bloklar.isEmpty()) n.bloklar = g.kimlikler.mid(0, g.fazlaBloklari.size());
    k->notlar.insert(g.not_, n);
}

// Yanıtı kaybolan partinin blokları: kalanda kayıtsız bloklar arasında imzaları art arda tutan dizi (sonuncusu).
QStringList imzayla(const Belge& b, const QStringList& imzalar, const QSet<QString>& sahipli)
{
    QStringList bulunan;
    const int n = int(imzalar.size());
    for (int bas = 0; bas + n <= b.boy(); ++bas) {
        bool tutar = true;
        for (int j = 0; j < n && tutar; ++j)
            tutar = !sahipli.contains(b.agac.b[bas + j].id) && imza(b.blok(bas + j)) == imzalar[j];
        if (!tutar) continue;
        bulunan.clear();
        for (int j = 0; j < n; ++j) bulunan << b.agac.b[bas + j].id;
    }
    return bulunan;
}

// Sonucu bilinmeyen partiler (niyet; `yalniz` boşsa her fazlanınki): imleç kayıtta aynı imzalarla duruyorsa uygulanmıştır
// (atomik PATCH), kimlikler imzayla aranır; uygulanmamış ya da bulunamayan niyet düşer (bloklar varsa kullanıcınındır).
bool niyetleriCoz(QList<DefterGirdisi>* l, const EslemeKaydi& kayit, const Belge& kb, const QString& yalniz)
{
    QSet<QString> sahipli = kayit.kimlikler();
    for (const auto& n : std::as_const(kayit.notlar))
        for (auto it = n.surum.cbegin(); it != n.surum.cend(); ++it) sahipli.insert(it.key());
    bool degisti = false;
    for (qsizetype i = 0; i < l->size();) {
        DefterGirdisi& g = (*l)[i];
        if ((!yalniz.isEmpty() && g.fazla != yalniz) || !g.kimlikler.isEmpty()) {
            ++i;
            continue;
        }
        const QMap<QString, QString> ta = kayit.tasinan.value(g.fazla);
        bool uygulandi = !g.fazlaBloklari.isEmpty();
        for (int j = 0; j < g.fazlaBloklari.size() && uygulandi; ++j)
            uygulandi = ta.contains(g.fazlaBloklari[j]) && (j >= g.fazlaImzalari.size() || ta.value(g.fazlaBloklari[j]) == g.fazlaImzalari[j]);
        if (uygulandi) {
            g.kimlikler = imzayla(kb, g.imzalar, sahipli);
            for (const QString& id : std::as_const(g.kimlikler)) sahipli.insert(id);
        }
        degisti = true;
        if (g.kimlikler.isEmpty())
            l->removeAt(i);
        else
            ++i;
    }
    return degisti;
}

QJsonObject setIslemi(const QJsonObject& set) { return QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, set}}; }

QString degismeDamgasi(const QJsonObject& okunan)
{
    const QJsonObject g = nesneGovdesi(okunan);
    return okunan.value(u"etag"_s).toString() + u'|' + QString::number(tarihOzelligi(g, u"last_modified_date"_s).value_or(0));
}

bool etagTutmadi(const QString& h) { return h.contains(u"409"_s) && h.contains(u"etag"_s); }

}  // namespace

// ------------------------------------------------------------------------------------------------------------------ seçim

CiftSecimi CiftBirlestirici::sec(QList<std::pair<qint64, QString>> adaylar)
{
    std::sort(adaylar.begin(), adaylar.end());
    CiftSecimi s;
    for (const auto& [zaman, id] : std::as_const(adaylar)) {
        if (id.isEmpty() || id == s.kalan || s.fazlalar.contains(id)) continue;
        if (s.kalan.isEmpty())
            s.kalan = id;
        else
            s.fazlalar << id;
    }
    return s;
}

std::optional<CiftSecimi> CiftBirlestirici::secOkuyarak(AnytypeIstemcisi& istemci, const QString& alan, const QJsonArray& arama,
    QString* hata)
{
    QList<std::pair<qint64, QString>> adaylar;
    for (const QJsonValue& v : arama) {
        const QJsonObject o = v.toObject();
        if (const QString id = o.value(ID).toString(); !id.isEmpty())
            adaylar << std::pair{tarihOzelligi(o, u"created_date"_s).value_or(LLONG_MAX), id};
    }
    // Arama satırı oluşturma tarihini taşımaz (v0.51.15: yalnız id, name, type): birden çok adayda her biri okunur. Okunamayan
    // aday varsa seçim yapılmaz: Okur'un az önce yazdığı sayfa yanlışlıkla fazla sayılmasın.
    if (adaylar.size() > 1)
        for (auto& [zaman, id] : adaylar) {
            if (zaman != LLONG_MAX) continue;
            QString h;
            const auto o = istemci.nesneOku(alan, id, &h);
            if (!o) {
                if (hata) *hata = h.isEmpty() ? u"çift sayfa adayı okunamadı"_s : h;
                return std::nullopt;
            }
            zaman = tarihOzelligi(nesneGovdesi(*o), u"created_date"_s).value_or(LLONG_MAX);
            if (zaman == LLONG_MAX) {   // m4: tarihsiz adayla iki cihaz farklı kalan seçebilirdi
                if (hata) *hata = u"çift sayfa adayının oluşturma tarihi okunamadı"_s;
                return std::nullopt;
            }
        }
    return sec(adaylar);
}

QString CiftBirlestirici::kitapSuzgeci(const QString& bookId)
{
    QString d = bookId;
    d.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s);
    return u"%1 = \"%2\""_s.arg(SayfaYazici::OZELLIK_KITAP, d);
}

// ------------------------------------------------------------------------------------------------------------------ taşıma

QString CiftBirlestirici::kopyaImzasi(const QJsonObject& blok)
{
    QJsonObject o = blok;
    for (const QString& a : {ID, u"indent"_s, u"fields"_s, u"relative_indent"_s}) o.remove(a);
    return ozet(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)), 12);
}

QString CiftBirlestirici::surumGrubuImzasi(const QJsonArray& grup)
{
    const int taban = grup.isEmpty() ? 0 : grup.first().toObject().value(u"indent"_s).toInt();
    QString s;
    for (const QJsonValue& v : grup)
        s += QString::number(v.toObject().value(u"indent"_s).toInt() - taban) + u':' + imza(v.toObject()) + u'\n';
    return ozet(s, 12);
}

TasimaPlani CiftBirlestirici::tasima(const TasimaGirdisi& kalan, const TasimaGirdisi& fazla, const QJsonObject& fazlaBelge,
    qint64 simdi, const QTimeZone& dilim)
{
    TasimaPlani p;
    const auto engel = [&p](const QString& neden) {
        p = TasimaPlani{};
        p.birlestirilemez = true;
        p.neden = neden;
        return p;
    };
    if (fazla.bozuk || fazla.eksikParca) return engel(NEDEN_BOZUK);
    if (fazla.yeniSurum) return engel(NEDEN_YENI);
    const QJsonObject govde = nesneGovdesi(fazlaBelge);
    if (!fazlaBelge.value(u"warnings"_s).toArray().isEmpty() || !govde.value(u"warnings"_s).toArray().isEmpty())
        return engel(NEDEN_KOPYA);
    const QString fazlaId = govde.value(ID).toString(fazlaBelge.value(ID).toString());
    const Belge b(govde.value(u"blocks"_s).toArray());
    const QMap<QString, QString> ta = kalan.tasinan.value(fazlaId);
    // Kopyalanmış: kalanın `ta`sında. Taşınmış: üstelik kopya anındaki imzasıyla (değiştiyse yeniden taşınır, I1).
    const auto kopyalanmis = [&](int i) { return ta.contains(b.agac.b[i].id); };
    const auto tasinmis = [&](int i) {
        const auto it = ta.constFind(b.agac.b[i].id);
        // İmzasız (2ebd108'in dizi biçimli imleci; m-c) taşınmış sayılır.
        return it != ta.cend() && (it->isEmpty() || *it == kopyaImzasi(b.blok(i)));
    };
    QList<int> tasinacak;   // kopyalanamayan tür denetimi için

    // Notların satırları ve sürüm grupları; notlar ilk bloklarının yerine göre sıralı.
    struct NotYeri {
        QList<int> satir, hepsi;
        QList<QList<int>> gruplar;
    };
    QSet<int> notunki;
    QHash<QString, NotYeri> yerler;
    QList<std::pair<int, QString>> notSirasi;
    for (auto it = fazla.notlar.cbegin(); it != fazla.notlar.cend(); ++it) {
        NotYeri y;
        for (const QString& id : it->bloklar)
            if (const int i = b.agac.bul(id); i >= 0) y.satir << i;
        std::sort(y.satir.begin(), y.satir.end());
        y.gruplar = surumGruplari(b, it->surum);
        y.hepsi = y.satir;
        for (const QList<int>& g : std::as_const(y.gruplar)) y.hepsi << g;
        std::sort(y.hepsi.begin(), y.hepsi.end());
        y.hepsi.erase(std::unique(y.hepsi.begin(), y.hepsi.end()), y.hepsi.end());
        if (y.hepsi.isEmpty()) continue;
        for (const int i : std::as_const(y.hepsi)) notunki.insert(i);
        notSirasi << std::pair{y.hepsi.first(), it.key()};
        yerler.insert(it.key(), y);
    }
    std::sort(notSirasi.begin(), notSirasi.end());

    // Kayıtsız (kullanıcı) bloklar: taşınmamış ya da kopyadan sonra değişmiş.
    QList<int> serbest;
    bool etiketVar = false, degisen = false;
    for (int i = 0; i < b.boy(); ++i) {
        if (fazla.okurBloklari.contains(b.agac.b[i].id) || notunki.contains(i)) continue;
        if (kopyalanmis(i)) {
            etiketVar = true;   // önceki bir koşu etiketi ve ilk blokları zaten taşıdı
            if (tasinmis(i)) continue;
            degisen = true;
        }
        serbest << i;
    }

    // Notlar. Kullanıcı blokları önce eklenir (A2-5): sona eklenen notun ardındaki kullanıcı blokları A1 yazıcısınca notuna
    // bağlanıp notla birlikte bölümüne taşınırdı.
    QList<TasimaPartisi> notPartileri;
    for (const auto& [ilk, n] : std::as_const(notSirasi)) {
        const NotYeri& y = yerler[n];
        if (kalan.silinmis.contains(n)) continue;   // §7.3: kalanda Anytype'ta silinmiş not geri getirilmez
        const auto kalanNot = kalan.notlar.constFind(n);
        if (kalanNot == kalan.notlar.cend()) {
            if (std::none_of(y.hepsi.begin(), y.hepsi.end(), kopyalanmis)) {
                const auto parcalar = parcalara(b, y.hepsi, 0);
                if (!parcalar || parcalar->size() != 1) return engel(NEDEN_KOPYA);   // notun kimlik eşlemesi tek partide
                const auto& [yuk, kimlik] = parcalar->first();
                notPartileri << TasimaPartisi{QJsonObject{{u"position"_s, u"last"_s}}, yuk, kimlik, imzalari(b, kimlik), n, false};
                tasinacak << y.hepsi;
                continue;
            }
            // Kopyalanmış ama kalanın kaydında yok (kimliği bulunamadı): değişen blokları kullanıcı bloğu gibi taşınır.
            for (const int i : y.hepsi)
                if (!tasinmis(i)) {
                    serbest << i;
                    degisen = etiketVar = true;
                }
            continue;
        }
        // Kalanda da var. (a) Satırlar farklı ve bu hâliyle taşınmamışsa "Önceki sürüm · Çift sayfa" (K27, P35).
        QJsonArray yuk;
        QStringList fb;
        QJsonArray eski;
        QStringList satirKimlikleri;
        for (const int i : y.satir) {
            eski << b.blok(i);
            satirKimlikleri << b.agac.b[i].id;
        }
        const bool satirTasinmis = !y.satir.isEmpty() && std::all_of(y.satir.begin(), y.satir.end(), tasinmis);
        if (!eski.isEmpty() && !kalanNot->bloklar.isEmpty() && !satirTasinmis && NotBloklari::ozet(eski) != kalanNot->ozet) {
            // Fazla sayfanın son değişmesi (yoksa notun zamanı, o da yoksa şimdi).
            const EslemeKaydi::Not& fn = fazla.notlar[n];
            const qint64 zaman = tarihOzelligi(govde, u"last_modified_date"_s).value_or(fn.zaman > 0 ? fn.zaman : simdi);
            for (const QJsonValue& v : NotEsitleyici::surumBloklari(SURUM_BASLIGI, SURUM_CIHAZI, zaman, eski, dilim)) yuk << v;
            fb << satirKimlikleri;
            tasinacak << y.satir;
        }
        // (b) Fazla notun kendi sürüm grupları (kullanıcının; I2): bu hâliyle taşınmamış ve kalan notun altında aynısı yoksa.
        const QSet<QString> duran = kalan.surumImzalari.value(n);
        for (const QList<int>& g : y.gruplar) {
            if (std::all_of(g.begin(), g.end(), tasinmis) || duran.contains(grupImzasi(b, g))) continue;
            const auto parcalar = parcalara(b, g, 0);
            if (!parcalar || parcalar->size() != 1) return engel(NEDEN_KOPYA);
            for (const QJsonValue& v : parcalar->first().first) yuk << v;
            fb << parcalar->first().second;
            tasinacak << g;
        }
        if (yuk.isEmpty()) continue;
        if (yuk.size() > SayfaYazici::BLOK_SINIRI) return engel(NEDEN_KOPYA);
        notPartileri << TasimaPartisi{QJsonObject{{u"after"_s, kalanNot->bloklar.last()}}, yuk, fb, imzalari(b, fb), n, true};
    }

    // Kopyalanamayan blok (taşınacaklar arasında) birleştirmeyi durdurur.
    tasinacak << serbest;
    for (const int i : std::as_const(tasinacak))
        if (!KOPYALANABILIR.contains(b.blok(i).value(u"type"_s).toString())) return engel(NEDEN_KOPYA);

    // Kullanıcı blokları: sıra ve girintileriyle sona; önlerinde bir kez soluk etiket (değişenlerde "(değişti)").
    if (!serbest.isEmpty()) {
        const QString etiket = !etiketVar ? ETIKET : degisen ? ETIKET + u" (değişti)"_s : QString();
        const int bas = etiket.isEmpty() ? 0 : 1;
        const auto parcalar = parcalara(b, serbest, bas);
        if (!parcalar) return engel(NEDEN_KOPYA);
        for (int j = 0; j < parcalar->size(); ++j) {
            QJsonArray yuk = (*parcalar)[j].first;
            if (j == 0 && bas)
                yuk.prepend(QJsonObject{{u"type"_s, u"paragraph"_s},
                    {u"text"_s, u"<font color=\"grey\">%1 · %2</font>"_s.arg(kacis(etiket), kacis(kisa_tarih::gun(simdi, dilim)))}});
            const QStringList& kimlik = (*parcalar)[j].second;
            p.partiler << TasimaPartisi{QJsonObject{{u"position"_s, u"last"_s}}, yuk, kimlik, imzalari(b, kimlik), {}, false};
        }
    }
    p.partiler << notPartileri;
    return p;
}

// ------------------------------------------------------------------------------------------------------------------ tarama

CiftTaramasi CiftBirlestirici::tara(const QList<std::pair<QString, QString>>& durumlar, qint64 simdi)
{
    CiftTaramasi t;
    QHash<QString, QString> d;
    for (const auto& [a, v] : durumlar) d.insert(a, v);
    const auto kume = [](const QString& metin) {
        QSet<QString> s;
        for (const QJsonValue& v : QJsonDocument::fromJson(metin.toUtf8()).array())
            if (!v.toString().isEmpty()) s.insert(v.toString());
        return s;
    };
    for (const auto& [anahtar, deger] : durumlar) {
        if (!anahtar.startsWith(CIFT_ONEKI)) continue;
        if (anahtar.endsWith(ENGEL_SONEKI)) {
            const QString taban = anahtar.chopped(ENGEL_SONEKI.size());
            if (kume(d.value(taban)).isEmpty()) t.silinecek << anahtar;   // sahipsiz engel
            continue;
        }
        const QString ad = anahtar.mid(CIFT_ONEKI.size());
        const QString engelAnahtari = anahtar + ENGEL_SONEKI;
        const QSet<QString> fazlalar = kume(deger);
        if (fazlalar.isEmpty()) {
            t.silinecek << anahtar;
            continue;   // engeli varsa yukarıda sahipsiz diye silinir
        }
        const bool kelime = ad.startsWith(u"kelime."_s);
        const QString tur = kelime ? u"kelime"_s : u"kitap"_s;
        const QString isAdi = kelime ? ad.mid(7) : ad;
        const QJsonObject engel = QJsonDocument::fromJson(d.value(engelAnahtari).toUtf8()).object();
        QSet<QString> engelli;
        for (const QJsonValue& v : engel.value(u"f"_s).toArray())
            if (!v.toString().isEmpty()) engelli.insert(v.toString());
        if (engelli.intersects(fazlalar))
            t.uyarilar << CiftTaramasi::Uyari{tur, isAdi, engel.value(u"n"_s).toString()};
        // m1: engel bayatladıysa (gün doldu) ya da başka bir kayıt sürümünündüyse (Okur güncellendi) yeniden denenir.
        const qint64 zaman = qint64(engel.value(u"z"_s).toDouble());
        const bool yeniden = !engel.isEmpty()
            && (engel.value(u"s"_s).toInt() != EslemeKaydi::SURUM || zaman <= 0 || simdi - zaman >= ENGEL_YENIDEN_MS);
        if (engelli != fazlalar || yeniden) t.isler << tur + u':' + isAdi;
    }
    if (const QString l = d.value(LUGAT_ENGELI); !l.isEmpty()) {
        const QJsonObject o = QJsonDocument::fromJson(l.toUtf8()).object();
        t.uyarilar << CiftTaramasi::Uyari{u"lugat"_s, {}, o.value(u"n"_s).toString()};
    }
    return t;
}

// ---------------------------------------------------------------------------------------------------------------- yürütücü

namespace {

struct Yurutucu {
    SayfaHedefi& kalan;
    const std::function<bool(const QString&, QString*)>& arsivle;
    const SayfaYazici::YerelDefter& defter;
    const std::function<bool()>& yazimIzni;
    qint64 simdi;
    const QTimeZone& dilim;
    CiftBirlestirici::Sonuc* sonuc;
    QString* hata;
    const CiftBirlestirici::KayitKapisi& kapi;

    static constexpr int DENEME = 6;   // etag tutmazsa (kalana eşzamanlı yazım) yeniden okuma

    struct KalanOkunusu {
        QJsonObject okunan, govde, ozellikler;
        EslemeKaydi kayit;
        QString etag;
    };

    bool hataVer(const QString& h)
    {
        if (hata) *hata = h;
        return false;
    }

    bool izin()
    {
        if (yazimIzni && !yazimIzni()) return hataVer(u"Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)"_s);
        return true;
    }

    QList<DefterGirdisi> defterOku() const
    {
        return defterCoz(defter.oku ? defter.oku(CiftBirlestirici::DEFTER_ADI) : QString());
    }
    void defteriYaz(const QList<DefterGirdisi>& l) const
    {
        if (defter.yaz) defter.yaz(CiftBirlestirici::DEFTER_ADI, defterYaz(l));
    }

    // Kalanı okur; kaydı yazılamazsa (daha yeni Okur, bozuk, eksik parça) false ve sonuç işaretlenir.
    bool kalaniOku(KalanOkunusu* k)
    {
        QString h;
        const auto o = kalan.oku(&h);
        if (!o) return hataVer(h.isEmpty() ? u"kalan sayfa okunamadı"_s : h);
        k->okunan = *o;
        k->govde = nesneGovdesi(*o);
        k->ozellikler = k->govde.value(u"properties"_s).toObject();
        k->etag = o->value(u"etag"_s).toString();
        k->kayit = kapi.oku(k->govde);
        if (k->kayit.yeniSurum) {
            sonuc->guncelle = true;
            return hataVer(kapi.guncelleHatasi);
        }
        if (k->kayit.bozuk || k->kayit.eksikParca) {
            // Kaydı önce kitap sayfası yazımı onarsın (bozuk kaydı yedekleyip yeniden yazar): birleştirme bekler.
            sonuc->ertele = true;
            sonuc->kalanOnarilmali = true;
            return hataVer(u"kalan sayfanın Okur kaydı okunamadı; birleştirme bekliyor"_s);
        }
        return true;
    }

    // Defterde bu fazlanın kimliği bilinen girdileri: blokları sayfada değilse düşer (kullanıcı sildi), değilse kayda katılır.
    // Katılacak girdi varsa true.
    bool bekleyenleriKat(QList<DefterGirdisi>* l, const QString& fazla, const Belge& kb, EslemeKaydi* yeni) const
    {
        const qsizetype once = l->size();
        l->erase(std::remove_if(l->begin(), l->end(),
                     [&](const DefterGirdisi& g) { return g.fazla == fazla && !g.kimlikler.isEmpty() && !hepsiSayfada(kb, g.kimlikler); }),
            l->end());
        if (l->size() != once) defteriYaz(*l);
        bool bekleyen = false;
        for (const DefterGirdisi& g : std::as_const(*l))
            if (g.fazla == fazla && !g.kimlikler.isEmpty()) {
                girdiyiKat(yeni, g);
                bekleyen = true;
            }
        return bekleyen;
    }
    void bilinenleriSil(QList<DefterGirdisi>* l, const QString& fazla) const
    {
        l->erase(std::remove_if(l->begin(), l->end(),
                     [&](const DefterGirdisi& g) { return g.fazla == fazla && !g.kimlikler.isEmpty(); }),
            l->end());
    }

    // Kalanın kaydında, kalanda blokları duran notlar ve şimdiki metinlerinin özeti, altlarındaki sürüm gruplarının imzaları;
    // blokları sayfadan silinmiş notlar (tasima'nın beklediği girdi).
    static TasimaGirdisi kalanGirdisi(const EslemeKaydi& kayit, const Belge& b)
    {
        TasimaGirdisi g = kayit.tasimaGirdisi();
        for (auto it = g.notlar.begin(); it != g.notlar.end();) {
            QList<int> satir;
            for (const QString& id : it->bloklar)
                if (const int i = b.agac.bul(id); i >= 0) satir << i;
            if (satir.isEmpty()) {
                if (!it->bloklar.isEmpty()) g.silinmis.insert(it.key());
                it = g.notlar.erase(it);
                continue;
            }
            std::sort(satir.begin(), satir.end());
            QJsonArray bloklar;
            QStringList kimlik;
            for (const int i : std::as_const(satir)) {
                bloklar << b.blok(i);
                kimlik << b.agac.b[i].id;
            }
            it->ozet = NotBloklari::ozet(bloklar);
            it->bloklar = kimlik;   // son: belge sırasıyla son satır (sürüm çapası)
            for (const QList<int>& grup : surumGruplari(b, it->surum)) g.surumImzalari[it.key()].insert(grupImzasi(b, grup));
            ++it;
        }
        return g;
    }

    // "after" çapası notun bir satırıysa notun son üst satırına çekilir (alt satırın ardı iç içe olurdu).
    static QJsonObject capaCoz(const QJsonObject& capa, const EslemeKaydi& kayit, const Belge& b, const QString& not_)
    {
        if (!capa.contains(u"after"_s) || not_.isEmpty()) return capa;
        const QStringList satirlar = kayit.notlar.value(not_).bloklar;
        const QSet<QString> kume(satirlar.begin(), satirlar.end());
        int son = -1;
        for (const QString& id : satirlar) {
            const int i = b.agac.bul(id);
            if (i < 0) continue;
            const int e = b.agac.b[i].ebeveyn;
            if (e >= 0 && kume.contains(b.agac.b[e].id)) continue;
            son = std::max(son, i);
        }
        return son < 0 ? capa : QJsonObject{{u"after"_s, b.agac.b[son].id}};
    }

    void engelKoy(const QString& fazla, const QString& neden) const
    {
        sonuc->engel = true;
        if (!sonuc->engelFazlalar.contains(fazla)) sonuc->engelFazlalar << fazla;
        sonuc->engelNedenleri.insert(fazla, neden);
        QStringList nedenler;
        for (const QString& f : std::as_const(sonuc->engelFazlalar))
            if (const QString n = sonuc->engelNedenleri.value(f); !n.isEmpty() && !nedenler.contains(n)) nedenler << n;
        sonuc->engelNedeni = nedenler.join(u", "_s);
    }

    // Bir fazla sayfayı kalana taşır ve arşivler. Engel hata değildir (true). ertele/guncelle: false, sonuç işaretli.
    bool fazlayiIsle(const CiftBirlestirici::Fazla& f)
    {
        QString h;
        const auto fo = f.hedef->oku(&h);
        if (!fo) return hataVer(h.isEmpty() ? u"fazla sayfa okunamadı"_s : h);
        QJsonObject fgovde = nesneGovdesi(*fo);
        if (arsivde(fgovde)) return taSil(f.kimlik, /*arsivlendi=*/true);
        const QString damga = degismeDamgasi(*fo);
        const EslemeKaydi fazlaKaydi = kapi.oku(fgovde);
        fgovde.insert(ID, f.kimlik);
        const TasimaGirdisi fazlaGirdisi = fazlaKaydi.tasimaGirdisi();

        QList<DefterGirdisi> defterL = defterOku();
        QStringList olusan;   // bu koşuda oluşan kimlikler (doğrulama)
        QString engelNedeni;
        for (int tur = 0, deneme = 0;; ++tur) {
            KalanOkunusu k;
            if (!kalaniOku(&k)) return false;
            const Belge kb(k.govde.value(u"blocks"_s).toArray());
            // Sonucu bilinmeyen partiler: imleç kayıtta ise uygulanmıştır (atomik PATCH), kimlikler imzayla aranır.
            if (niyetleriCoz(&defterL, k.kayit, kb, f.kimlik)) defteriYaz(defterL);

            // Bekleyen kimlikleri kayda işle (bir sonraki PATCH'te ya da sonda ayrı).
            EslemeKaydi yeni = k.kayit;
            const bool bekleyen = bekleyenleriKat(&defterL, f.kimlik, kb, &yeni);
            const TasimaPlani plan = engelNedeni.isEmpty()
                ? CiftBirlestirici::tasima(kalanGirdisi(yeni, kb), fazlaGirdisi, fgovde, simdi, dilim)
                : TasimaPlani{};
            if (plan.birlestirilemez) engelNedeni = plan.neden;
            if (plan.partiler.isEmpty() && !bekleyen) break;

            QJsonArray islemler;
            DefterGirdisi niyet;
            const TasimaPartisi* parti = plan.partiler.isEmpty() ? nullptr : &plan.partiler.first();
            if (parti) {
                QJsonObject ekle = capaCoz(parti->capa, yeni, kb, parti->surum ? parti->not_ : QString());
                ekle.insert(OP, u"insert_blocks"_s);
                ekle.insert(u"blocks"_s, parti->bloklar);
                islemler = QJsonArray{ekle};
                QMap<QString, QString>& ta = yeni.tasinan[f.kimlik];
                for (int j = 0; j < parti->fazlaBloklari.size(); ++j)
                    ta.insert(parti->fazlaBloklari[j], parti->fazlaImzalari.value(j));
                if (!parti->not_.isEmpty()) {
                    niyet.fazla = f.kimlik;
                    niyet.not_ = parti->not_;
                    niyet.surum = parti->surum;
                    niyet.fazlaBloklari = parti->fazlaBloklari;
                    niyet.fazlaImzalari = parti->fazlaImzalari;
                    for (const QJsonValue& v : parti->bloklar) niyet.imzalar << imza(v.toObject());
                    if (!parti->surum) {
                        EslemeKaydi tek;
                        tek.notlar.insert(parti->not_, fazlaKaydi.notlar.value(parti->not_));
                        niyet.notKaydi = tek.yaz();
                    }
                }
            }
            const QJsonObject set = kapi.degisen(yeni, k.ozellikler);
            if (!set.isEmpty()) islemler << setIslemi(set);
            if (islemler.isEmpty()) {
                // Bekleyen kimlikler zaten kayıtta (önceki koşunun PATCH'i uygulanmış ya da kitap sayfası yazımı katmış).
                if (bekleyen) {
                    bilinenleriSil(&defterL, f.kimlik);
                    defteriYaz(defterL);
                }
                break;
            }
            if (!izin()) return false;
            QList<DefterGirdisi> yazilacak = defterL;
            if (!niyet.not_.isEmpty()) {
                yazilacak << niyet;
                defteriYaz(yazilacak);
            }
            const auto y = kalan.yamalaKosullu(islemler, k.etag, &h);
            if (!y) {
                const bool kesin = etagTutmadi(h) || AnytypeIstemcisi::uygulanmadigiKesin(h);
                if (kesin && !niyet.not_.isEmpty()) defteriYaz(defterL);   // uygulanmadı: niyet düşer
                if (etagTutmadi(h) && ++deneme < DENEME) continue;
                return hataVer(h.isEmpty() ? u"kalan sayfaya yazılamadı"_s : h);
            }
            // Uygulandı: bekleyen kimlikler kayda girdi; bu partinin kimlikleri deftere.
            bilinenleriSil(&defterL, f.kimlik);
            if (parti) {
                const QJsonObject c = y->value(u"created_blocks"_s).toObject();
                QStringList kimlik;
                for (int j = 0; j < parti->bloklar.size(); ++j)
                    kimlik << c.value(u"ops[0].blocks[%1]"_s.arg(j)).toString();
                const bool tam = std::none_of(kimlik.begin(), kimlik.end(), [](const QString& s) { return s.isEmpty(); });
                if (tam) olusan << kimlik;
                if (!niyet.not_.isEmpty()) {
                    if (tam) niyet.kimlikler = kimlik;   // yanıt eksikse sonraki tur imzayla arar
                    defterL << niyet;
                }
            }
            defteriYaz(defterL);
            deneme = 0;
            if (tur > 4 * SayfaYazici::BLOK_SINIRI) return hataVer(u"çift birleştirme ilerlemiyor"_s);
        }

        if (!engelNedeni.isEmpty()) {
            engelKoy(f.kimlik, engelNedeni);
            return true;
        }

        // 5. Geri okuma: bu koşuda oluşan her blok kalanda.
        KalanOkunusu k;
        if (!kalaniOku(&k)) return false;
        {
            const Belge kb(k.govde.value(u"blocks"_s).toArray());
            for (const QString& id : std::as_const(olusan))
                if (kb.agac.bul(id) < 0) return hataVer(u"kopyalanan blok kalan sayfada bulunamadı: "_s + id);
        }
        // 6. Fazla kopyadan sonra değiştiyse arşivlenmez: sonraki koşu yeni ya da değişmiş içeriği taşır (I1).
        const auto fo2 = f.hedef->oku(&h);
        if (!fo2) return hataVer(h.isEmpty() ? u"fazla sayfa yeniden okunamadı"_s : h);
        if (arsivde(nesneGovdesi(*fo2))) return taSil(f.kimlik, true);
        if (degismeDamgasi(*fo2) != damga) {
            sonuc->ertele = true;
            return hataVer(u"fazla sayfa birleştirme sırasında değişti; birleştirme sürecek"_s);
        }
        // 7. Arşiv (kalıcı silme yok), sonra imleç.
        if (!izin()) return false;
        if (!arsivle(f.kimlik, &h)) return hataVer(h.isEmpty() ? u"fazla sayfa arşivlenemedi"_s : h);
        return taSil(f.kimlik, true);
    }

    // Kalanın kaydından ta[fazla]'yı siler; defterde bu fazlanın kimliği bilinen (ya da imleçle uygulandığı anlaşılan) not
    // partileri önce aynı PATCH'te kayda girer (m3: fazla birleştirme ortasında arşivlenmiş olabilir). Defter sonra temizlenir.
    bool taSil(const QString& fazla, bool arsivlendi)
    {
        if (arsivlendi && !sonuc->arsivlenen.contains(fazla)) sonuc->arsivlenen << fazla;
        QList<DefterGirdisi> l = defterOku();
        const auto defteriTemizle = [&] {
            const qsizetype once = l.size();
            l.erase(std::remove_if(l.begin(), l.end(), [&](const DefterGirdisi& g) { return g.fazla == fazla; }), l.end());
            if (l.size() != once) defteriYaz(l);
            return true;
        };
        for (int deneme = 0; deneme < DENEME; ++deneme) {
            KalanOkunusu k;
            if (!kalaniOku(&k)) return false;
            const Belge kb(k.govde.value(u"blocks"_s).toArray());
            QList<DefterGirdisi> cozulen = l;
            niyetleriCoz(&cozulen, k.kayit, kb, fazla);
            EslemeKaydi yeni = k.kayit;
            for (const DefterGirdisi& g : std::as_const(cozulen))
                if (g.fazla == fazla && hepsiSayfada(kb, g.kimlikler)) girdiyiKat(&yeni, g);
            yeni.tasinan.remove(fazla);
            const QJsonObject set = kapi.degisen(yeni, k.ozellikler);
            if (set.isEmpty()) return defteriTemizle();
            if (!izin()) return false;
            QString h;
            if (kalan.yamalaKosullu(QJsonArray{setIslemi(set)}, k.etag, &h)) return defteriTemizle();
            if (!etagTutmadi(h)) return hataVer(h.isEmpty() ? u"kalan sayfanın kaydı yazılamadı"_s : h);
        }
        return hataVer(u"kalan sayfa sürekli değişiyor"_s);
    }
};

}  // namespace

bool CiftBirlestirici::birlestir(SayfaHedefi& kalan, const QList<Fazla>& fazlalar,
    const std::function<bool(const QString& fazla, QString* hata)>& arsivle, const SayfaYazici::YerelDefter& defter,
    const std::function<bool()>& yazimIzni, qint64 simdi, const QTimeZone& dilim, Sonuc* sonuc, QString* hata,
    const KayitKapisi& kapi)
{
    Sonuc yerel;
    if (!sonuc) sonuc = &yerel;
    Yurutucu y{kalan, arsivle, defter, yazimIzni, simdi, dilim, sonuc, hata, kapi};
    bool tamam = true;
    for (const Fazla& f : fazlalar) {
        if (!f.hedef || f.kimlik.isEmpty()) continue;
        if (y.fazlayiIsle(f)) continue;
        if (sonuc->guncelle) return false;   // kalan yazılamaz: öbür fazlalar da beklesin
        if (!sonuc->ertele) return false;    // hata: iş yeniden denenir
        tamam = false;                       // ertelenen fazla: öbürleri sürer
    }
    return tamam;
}

namespace {

// Uçtan uca birleştirmenin sayfa türüne göre değişen yanları (kitap, kelime).
struct UctanUca {
    QString tur, suzgec;              // arama
    QString ciftAnahtari;             // anytype.cift.<…>; engeli `.engel`
    QString kalanAnahtari;            // kalan sayfanın kimliği buraya (anytype.sayfa.<kitap> | anytype.kelime.<anahtar>)
    CiftBirlestirici::KayitKapisi kapi;
    SayfaYazici::YerelDefter defter;
    std::function<bool(const QString& fazla, QString* hata)> arsivOncesi;   // arşivden hemen önce (Lügat'tan çıkarma)
    std::function<std::optional<QString>(const QString&)> durumOku;
    std::function<void(const QString&, const QString&)> durumYaz;
    std::function<bool()> yazimIzni;
    std::function<qint64()> saat;
};

bool uctanUca(AnytypeIstemcisi& istemci, const QString& alan, const UctanUca& u, CiftBirlestirici::Sonuc* sonuc, QString* hata)
{
    const QString engelAnahtari = u.ciftAnahtari + CiftBirlestirici::ENGEL_SONEKI;
    const auto oku = [&](const QString& a) { return u.durumOku ? u.durumOku(a).value_or(QString()) : QString(); };
    const auto yaz = [&](const QString& a, const QString& d) {
        if (u.durumYaz && oku(a) != d) u.durumYaz(a, d);
    };
    QString h;
    const QJsonArray bulunan = istemci.ara(alan, u.tur, u.suzgec, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return false;
    }
    const auto secim = CiftBirlestirici::secOkuyarak(istemci, alan, bulunan, hata);
    if (!secim) return false;
    sonuc->kalan = secim->kalan;
    if (secim->fazlalar.isEmpty()) {
        yaz(u.ciftAnahtari, QString());
        yaz(engelAnahtari, QString());
        return true;
    }
    const auto kalanHedef = SayfaYazici::hedefYap(istemci, alan, secim->kalan);
    std::vector<std::unique_ptr<SayfaHedefi>> hedefler;
    QList<CiftBirlestirici::Fazla> fazlalar;
    for (const QString& f : secim->fazlalar) {
        hedefler.push_back(SayfaYazici::hedefYap(istemci, alan, f));
        fazlalar << CiftBirlestirici::Fazla{f, hedefler.back().get()};
    }
    const auto arsivle = [&](const QString& f, QString* h2) {
        if (u.arsivOncesi && !u.arsivOncesi(f, h2)) return false;
        QString e;
        if (istemci.istek("DELETE", u"/v2/spaces/%1/objects/%2"_s.arg(QString::fromLatin1(QUrl::toPercentEncoding(alan)),
                              QString::fromLatin1(QUrl::toPercentEncoding(f))),
                std::nullopt, &e))
            return true;
        // Yanıt kayboldu ya da zaten çöpteydi: nesne çöpteyse arşivlenmiş sayılır.
        QString e2;
        if (const auto o = istemci.nesneOku(alan, f, &e2); o && arsivde(nesneGovdesi(*o))) return true;
        if (h2) *h2 = e;
        return false;
    };
    const qint64 simdi = u.saat ? u.saat() : QDateTime::currentMSecsSinceEpoch();
    const bool tamam = CiftBirlestirici::birlestir(*kalanHedef, fazlalar, arsivle, u.defter, u.yazimIzni, simdi,
        QTimeZone(QTimeZone::LocalTime), sonuc, hata, u.kapi);
    if (sonuc->guncelle) return false;
    // Durum: kalan sayfa önbelleğe; kalan fazlalar (engel ya da ertelenen) çift anahtarında; engel ayrı anahtarda.
    yaz(u.kalanAnahtari, secim->kalan);
    QJsonArray kalanlar;
    for (const QString& f : secim->fazlalar)
        if (!sonuc->arsivlenen.contains(f)) kalanlar << f;
    yaz(u.ciftAnahtari, kalanlar.isEmpty() ? QString() : jsonMetni(kalanlar));
    if (sonuc->engel) {
        QJsonObject fn;
        for (auto it = sonuc->engelNedenleri.cbegin(); it != sonuc->engelNedenleri.cend(); ++it) fn.insert(it.key(), it.value());
        // Sürüm ve zaman: Okur güncellenince ya da bir gün sonra yeniden denenir (m1).
        yaz(engelAnahtari, jsonMetni(QJsonObject{{u"f"_s, QJsonArray::fromStringList(sonuc->engelFazlalar)},
                               {u"n"_s, sonuc->engelNedeni}, {u"fn"_s, fn}, {u"s"_s, EslemeKaydi::SURUM}, {u"z"_s, double(simdi)}}));
    }
    else if (kalanlar.isEmpty())
        yaz(engelAnahtari, QString());
    return tamam;
}

}  // namespace

CiftBirlestirici::KayitKapisi CiftBirlestirici::kitapKapisi()
{
    return KayitKapisi{[](const QJsonObject& govde) { return EslemeKaydi::parcalardan(govde.value(u"properties"_s).toObject()); },
        [](const EslemeKaydi& yeni, const QJsonObject& oz) { return yeni.degisenParcalar(oz); }, SayfaYazici::GUNCELLE_HATASI};
}

CiftBirlestirici::KayitKapisi CiftBirlestirici::kelimeKapisi()
{
    return KayitKapisi{
        [](const QJsonObject& govde) {
            const QString metin = govde.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString();
            EslemeKaydi e = KelimeEslemesi::coz(metin).kitapKaydi();
            // Kaydı boş ama blokları olan sayfa (ilk yazımı kayıttan önce kesilmiş): blokların sahibi bilinmez; Okur blokları
            // kullanıcı içeriği gibi taşınmasın, birleştirilemez sayılır.
            if (metin.trimmed().isEmpty() && !govde.value(u"blocks"_s).toArray().isEmpty()) e.bozuk = true;
            return e;
        },
        [](const EslemeKaydi& yeni, const QJsonObject& oz) {
            const QString simdiki = oz.value(KelimeEslemesi::OZELLIK).toString();
            KelimeEslemesi k = KelimeEslemesi::coz(simdiki);
            if (k.bozuk || k.yeniSurum) return QJsonObject();   // kalaniOku bunları zaten durdurur
            k.kitapKaydindanAl(yeni);
            const QString metin = k.yaz();
            return metin == simdiki ? QJsonObject() : QJsonObject{{KelimeEslemesi::OZELLIK, metin}};
        },
        KelimeYazici::GUNCELLE_HATASI};
}

bool CiftBirlestirici::kitapBirlestir(AnytypeIstemcisi& istemci, const QString& alan, const QString& bookId,
    const SayfaYazici::Baglam& baglam, Sonuc* sonuc, QString* hata)
{
    Sonuc yerel;
    if (!sonuc) sonuc = &yerel;
    *sonuc = {};
    const SayfaYazici yazici(baglam);
    UctanUca u;
    u.tur = baglam.kitapTuru;
    u.suzgec = kitapSuzgeci(bookId);
    u.ciftAnahtari = CIFT_ONEKI + bookId;
    u.kalanAnahtari = u"anytype.sayfa."_s + bookId;
    u.kapi = kitapKapisi();
    u.defter = yazici.yerelDefter(bookId);
    u.durumOku = baglam.durumOku;
    u.durumYaz = baglam.durumYaz;
    u.yazimIzni = baglam.yazimIzni;
    u.saat = baglam.saat;
    return uctanUca(istemci, alan, u, sonuc, hata);
}

bool CiftBirlestirici::kelimeBirlestir(AnytypeIstemcisi& istemci, const QString& alan, const QString& anahtar,
    const KelimeYazici::Baglam& baglam, Sonuc* sonuc, QString* hata)
{
    Sonuc yerel;
    if (!sonuc) sonuc = &yerel;
    *sonuc = {};
    const KelimeYazici yazici(baglam);
    UctanUca u;
    u.tur = baglam.kelimeTuru;
    u.suzgec = KelimeYazici::suzgec(anahtar);
    u.ciftAnahtari = KelimeYazici::ciftAnahtari(anahtar);
    u.kalanAnahtari = KelimeYazici::durumAnahtari(anahtar);
    u.kapi = kelimeKapisi();
    u.defter = yazici.yerelDefter(anahtar);
    // K17: fazla Lügat'tan arşivden hemen önce çıkarılır (Lügat'ta tek üye kalsın). Yazım kapısı her yazımdan önce (A2-16).
    if (!baglam.lugat.isEmpty())
        u.arsivOncesi = [&istemci, &alan, &baglam](const QString& fazla, QString* h) {
            if (baglam.yazimIzni && !baglam.yazimIzni()) {
                if (h) *h = u"Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)"_s;
                return false;
            }
            return LugatKoleksiyonu::cikar(istemci, alan, baglam.lugat, {fazla}, h);
        };
    u.durumOku = baglam.durumOku;
    u.durumYaz = baglam.durumYaz;
    u.yazimIzni = baglam.yazimIzni;
    u.saat = baglam.saat;
    return uctanUca(istemci, alan, u, sonuc, hata);
}

// ------------------------------------------------------------------------------------------- kitap sayfası yazımı (I3)

void CiftBirlestirici::defteriKat(const QString& defterMetni, EslemeKaydi* kayit, const QJsonArray& sayfaBloklari)
{
    QList<DefterGirdisi> l = defterCoz(defterMetni);
    if (l.isEmpty() || !kayit) return;
    const Belge kb(sayfaBloklari);
    niyetleriCoz(&l, *kayit, kb, {});
    for (const DefterGirdisi& g : std::as_const(l))
        if (hepsiSayfada(kb, g.kimlikler)) girdiyiKat(kayit, g);
}

QString CiftBirlestirici::defterdenSil(const QString& defterMetni, const QSet<QString>& fazlalar)
{
    QList<DefterGirdisi> l = defterCoz(defterMetni);
    l.erase(std::remove_if(l.begin(), l.end(), [&](const DefterGirdisi& g) { return fazlalar.contains(g.fazla); }), l.end());
    return defterYaz(l);
}

// ------------------------------------------------------------------------------------------------- ne zaman (A2-7)

void CiftBekcisi::yazabilir(bool acik, qint64 simdi)
{
    if (!acik)
        yazabilirBasi_ = -1;
    else if (yazabilirBasi_ < 0)
        yazabilirBasi_ = simdi;
}

void CiftBekcisi::bitti(const QString& is) { algilama_.remove(is); }

bool CiftBekcisi::alanHazir(const QJsonObject& esitleme)
{
    const QString durum = esitleme.value(u"status"_s).toString();
    if (durum == u"local_only"_s) return true;   // yalnız yerel alan: başka cihaz yok
    const QJsonValue bekleyen = esitleme.value(u"pending_object_count"_s);
    return durum == u"synced"_s && bekleyen.isDouble() && bekleyen.toInt(-1) == 0;
}

qint64 CiftBekcisi::bekleme(const QString& is, qint64 simdi, const QJsonObject& esitleme)
{
    const qint64 algilama = algilama_.contains(is) ? algilama_.value(is) : algilama_.insert(is, simdi).value();
    if (yazabilirBasi_ < 0) return BASLAMA_MS;
    if (const qint64 kalan = std::max(algilama, yazabilirBasi_) + BASLAMA_MS - simdi; kalan > 0) return kalan;
    return alanHazir(esitleme) ? 0 : CiftBirlestirici::ERTELEME_MS;
}

}  // namespace kelam::anytype
