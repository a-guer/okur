#include "cekirdek/anytype/SayfaYazici.h"

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/sozluk/KelimeTekrar.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <tuple>
#include <climits>
#include <cmath>
#include <exception>
#include <utility>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

const QString OP = u"op"_s;
const QString ID = u"id"_s;
const QString EKLE = u"insert_blocks"_s;

QString gri(const QString& kacisli) { return u"<font color=\"grey\">%1</font>"_s.arg(kacisli); }

QJsonObject blok(const QString& tur, const QString& metin, const QString& hiza = {})
{
    QJsonObject o{{u"type"_s, tur}, {u"text"_s, metin}};
    if (!hiza.isEmpty()) o[u"align"_s] = hiza;
    return o;
}

// (bölüm, ofset); bölüm sonundaki ofset INT_MAX'a normalleşir (bölüm sonu = sonraki bölümün başından önce).
using Konum = std::pair<int, int>;

int bolumUzunlugu(const IcerikKaynagi& icerik, int sira)
{
    const Bolum* b = icerik.bolum ? icerik.bolum(sira) : nullptr;
    return b ? int(b->metin.size()) : -1;
}

Konum sonNormal(int bolum, int ofset, const IcerikKaynagi& icerik)
{
    const int n = bolumUzunlugu(icerik, bolum);
    return {bolum, n >= 0 && ofset >= n ? INT_MAX : ofset};
}

QString bolumAnahtari(const PlanBolumu& p)
{
    if (p.tur == PlanBolumu::Okunmadi) return u"u%1-%2"_s.arg(p.basBolum).arg(p.sonBolum);
    return u"%1.%2-%3.%4"_s.arg(p.basBolum).arg(p.basOfset).arg(p.sonBolum).arg(p.sonOfset);
}

Konum planSonu(const PlanBolumu& p, const IcerikKaynagi& icerik)
{
    if (p.tur == PlanBolumu::Okunmadi) return {p.sonBolum, INT_MAX};
    return sonNormal(p.sonBolum, p.sonOfset, icerik);
}

// Kayıttaki bölüm anahtarının sonu; çözülemezse nullopt.
std::optional<Konum> anahtarSonu(const QString& k, const IcerikKaynagi& icerik)
{
    static const QRegularExpression metin(uR"(^(\d+)\.(\d+)-(\d+)\.(\d+)$)"_s);
    static const QRegularExpression okunmadi(uR"(^u(\d+)-(\d+)$)"_s);
    if (const auto m = metin.match(k); m.hasMatch()) return sonNormal(m.captured(3).toInt(), m.captured(4).toInt(), icerik);
    if (const auto m = okunmadi.match(k); m.hasMatch()) return Konum{m.captured(2).toInt(), INT_MAX};
    return std::nullopt;
}

// --- Bölüm aralığının kitap metni ---------------------------------------------------------------------------

bool bosBlok(const Blok& b)
{
    return !b.parcaBul([](const Parca& p) { return p.tur != ParcaTuru::SatirSonu; });
}

// [a, z) içindeki parçalar; sınırdaki metin parçası kesilir, satır sonu ve dipnot işareti bölünmez (başına göre bir
// tarafa düşer).
QList<Parca> parcalariKirp(const QList<Parca>& parcalar, int a, int z)
{
    QList<Parca> k;
    for (const Parca& p : parcalar) {
        if (p.tur == ParcaTuru::SatirSonu || p.tur == ParcaTuru::DipnotIsareti) {
            if (p.bas >= a && p.bas < z) k << p;
            continue;
        }
        const int s = std::max(p.bas, a), e = std::min(p.son(), z);
        if (s >= e) continue;
        Parca q = p;
        q.bas = s;
        q.metin = p.metin.mid(s - p.bas, e - s);
        k << q;
    }
    return k;
}

// Bloğun [a, z) içindeki kısmı. Dışarıda kalan blok boşalır (çevirici atlar; dipnot sırası korunur). Tabloda dışarıda
// kalan dolu hücre düşer; asıl boş hücre (metinsiz) iki yarıda da kalır, ayracı da öyle ("a | " / " | b").
Blok blokKirp(const Blok& b, int a, int z)
{
    Blok k = b;
    k.parcalar = parcalariKirp(b.parcalar, a, z);
    if (b.tablo) {
        auto t = std::make_shared<Tablo>();
        t->sutunSayisi = b.tablo->sutunSayisi;
        for (const TabloSatiri& s : b.tablo->satirlar) {
            TabloSatiri ks;
            for (TabloHucresi h : s.hucreler) {
                const bool dolu = !h.parcalar.isEmpty();
                h.parcalar = parcalariKirp(h.parcalar, a, z);
                if (!dolu || !h.parcalar.isEmpty()) ks.hucreler << h;
            }
            t->satirlar << ks;
        }
        k.tablo = t;
    }
    // Yalnız satır sonu kalan blok boştur.
    if (bosBlok(k)) {
        k.parcalar.clear();
        k.tablo.reset();
    }
    return k;
}

// Bölümün [a, z) aralığı: kesişmeyen sayfalar düşer; sayfa ayracı yalnız sayfanın sonunu içeren parçada kalır.
Bolum bolumKirp(const Bolum& b, int a, int z)
{
    Bolum k;
    k.sira = b.sira;
    k.baslik = b.baslik;
    k.metin = b.metin;
    for (const Sayfa& s : b.sayfalar) {
        int bas = INT_MAX, son = INT_MIN;
        for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
            for (const Blok& bl : *l)
                if (!bosBlok(bl)) {
                    bas = std::min(bas, bl.bas());
                    son = std::max(son, bl.son());
                }
        if (bas == INT_MAX || son <= a || bas >= z) continue;
        Sayfa ks;
        ks.no = son > a && son <= z ? s.no : std::nullopt;
        for (const Blok& bl : s.bloklar) ks.bloklar << blokKirp(bl, a, z);
        for (const Blok& bl : s.dipnotlar) ks.dipnotlar << blokKirp(bl, a, z);
        k.sayfalar << ks;
    }
    return k;
}

// Blok ortasındaki bir sınırı (öncesi ve kendisi aynı satırda) ardındaki boşlukların sonuna kaydırır.
int sinirBoslugu(const QString& metin, int o)
{
    if (o <= 0 || o >= metin.size() || metin[o - 1] == u'\n') return o;
    while (o < metin.size() && (metin[o] == u' ' || metin[o] == u'\t')) ++o;
    return o;
}

// --- Yer imleri ----------------------------------------------------------------------------------------------

std::optional<int> sayfaNo(const Bolum& b, int ofset)
{
    const Sayfa* secilen = nullptr;
    int enBas = -1;
    for (const Sayfa& s : b.sayfalar) {
        int bas = INT_MAX;
        for (const QList<Blok>* l : {&s.bloklar, &s.dipnotlar})
            for (const Blok& bl : *l)
                if (!bosBlok(bl)) bas = std::min(bas, bl.bas());
        if (bas == INT_MAX) continue;
        if (bas <= ofset && bas >= enBas) {
            secilen = &s;
            enBas = bas;
        }
    }
    if (!secilen && !b.sayfalar.isEmpty()) secilen = &b.sayfalar.first();
    if (secilen && secilen->no && *secilen->no > 0) return secilen->no;
    return std::nullopt;
}

QString yerImiSatiri(const YerImi& y, const IcerikKaynagi& icerik)
{
    const Bolum* b = icerik.bolum ? icerik.bolum(y.bolum) : nullptr;
    if (!b) return u"· "_s + (y.baslik.isEmpty() ? u"%1. bölüm"_s.arg(y.bolum + 1) : y.baslik);
    int ofset = 0;
    if (const auto k = y.karakter()) {
        ofset = std::clamp(*k, 0, int(b->metin.size()));
    } else if (y.konum >= 0 && int(y.konum) < b->sayfalar.size()) {
        const Sayfa& s = b->sayfalar[int(y.konum)];
        if (!s.bloklar.isEmpty()) ofset = s.bloklar.first().bas();
    }
    QString satir = u"· "_s + b->baslik;   // §6.1: liste satırı
    if (const auto no = sayfaNo(*b, ofset)) satir += u", s.%1"_s.arg(*no);
    static const QRegularExpression bosluk(u"\\s+"_s);
    static const QRegularExpression dipnot(uR"(\[\d+\])"_s);
    QString parca = b->metin.mid(ofset, 400);
    parca.remove(dipnot);
    const QStringList kelimeler = parca.split(bosluk, Qt::SkipEmptyParts).mid(0, 6);
    if (!kelimeler.isEmpty()) satir += u" — "_s + kesilmisAlinti(kelimeler.join(u' '));
    return satir;
}

// Geçerli `yyyy-MM` ay anahtarı (EslemeKaydi'nin okuyabildiği: dört haneli yıl, iki haneli ay).
bool gecerliAy(const QString& ay) { return ay.size() == 7 && QDate::fromString(ay + u"-01"_s, u"yyyy-MM-dd"_s).isValid(); }

}  // namespace

// =============================================================================================================

SayfaYazici::SayfaYazici(Baglam baglam) : baglam_(std::move(baglam)) {}

QJsonArray SayfaYazici::bolumMetni(const PlanBolumu& p, const KitapSayfasiPlani& plan, const IcerikKaynagi& icerik)
{
    QJsonArray sonuc;
    if (p.tur != PlanBolumu::Metin || !icerik.bolum) return sonuc;
    for (int b = p.basBolum; b <= p.sonBolum; ++b) {
        const Bolum* bl = icerik.bolum(b);
        if (!bl) continue;
        // Blok ortasındaki sınırda ardından gelen boşluk ilk parçada kalır (ikinci parça boşlukla başlamaz).
        const int a = sinirBoslugu(bl->metin, b == p.basBolum ? p.basOfset : 0);
        const int z = sinirBoslugu(bl->metin, b == p.sonBolum ? p.sonOfset : int(bl->metin.size()));
        if (a >= z) continue;
        CeviriAyari ayar;
        ayar.vurgular = plan.vurgular(b);
        ayar.kelimeNesnesi = icerik.kelimeNesnesi;   // K6: Kelime sayfası bağlantıları (Görev 6)
        for (const QJsonValue& v : bolumBloklari(bolumKirp(*bl, a, z), ayar, 1)) sonuc << v;
    }
    return sonuc;
}

int SayfaYazici::paketBoyu(int belgeBloklari)
{
    // Kullanıcının set görünümleri gibi ağır blokları için %25 pay.
    const double birim = std::max(1.0, belgeBloklari * 1.25 + 64);
    return std::clamp(int(PATCH_RENDER_SINIRI / birim), 1, int(ISLEM_SINIRI));
}

QList<QJsonArray> SayfaYazici::paketle(const QList<QJsonObject>& islemler, int enCok)
{
    enCok = std::clamp(enCok, 1, int(ISLEM_SINIRI));
    QList<QJsonArray> paketler;
    QJsonArray simdiki;
    for (const QJsonObject& o : islemler) {
        if (o.value(OP).toString() == EKLE) continue;
        simdiki << o;
        if (simdiki.size() >= enCok) {
            paketler << simdiki;
            simdiki = {};
        }
    }
    if (!simdiki.isEmpty()) paketler << simdiki;
    return paketler;
}

// -------------------------------------------------------------------------------------------------------------
// hesapla: sayfa + kayıt + plan → işlemler. Aşamalar ayrı yöntemlerde (Hesap), çalıştırma sırasıyla.

namespace {

enum class OkurTuru { YerBaslik, YerListe, Bas, Metin, KelimeBaslik, KelimeListe, GunlukBaslik, GunlukAy, Diger };
struct OkurRef {
    OkurTuru tur = OkurTuru::Diger;
    int kaynak = -1;
    int kelime = -1;   // 🔤 paragrafının kayıttaki sırası
};
bool kelimeTuru(OkurTuru t) { return t == OkurTuru::KelimeBaslik || t == OkurTuru::KelimeListe; }
bool gunlukTuru(OkurTuru t) { return t == OkurTuru::GunlukBaslik || t == OkurTuru::GunlukAy; }

// Kayıttaki "e" altında, yalnız silinmeyi bekleyen (eşleşmeye girmeyen) Okur blokları: yer imleri, yarıda kalmış
// yazımın not ve etiket blokları, silinemeyenler.
const QString DIGER_ANAHTARI = u"~"_s;

struct Istenen {
    QString k;
    PlanBolumu::Tur tur = PlanBolumu::Metin;
    QJsonObject bas;
    QString basOzet;
    QJsonArray cocuklar;
    QStringList cocukOzet;
    QStringList notlar;
    Konum son;
};

// Anahtarın uçları: "a.b-c.d" → ("a.b", "c.d"); okunmadı "u3-5" → ("u3", "u-5"); çözülemezse boş.
std::pair<QString, QString> anahtarUclari(const QString& k)
{
    const int t = int(k.indexOf(u'-'));
    if (t <= 0 || k == DIGER_ANAHTARI) return {};
    const QString son = k.mid(t + 1);
    return {k.left(t), k.startsWith(u'u') ? u"u-"_s + son : son};
}

// Bloğu hedefe döndürür: metin (ve varsa hiza); tür yalnız farklıysa (aynı türü yeniden yazmak gerekmez).
QJsonObject guncellemeIslemi(const QString& id, const QJsonObject& hedef, const QString& simdikiTur = {})
{
    QJsonObject set{{u"text"_s, hedef.value(u"text"_s).toString()}};
    if (hedef.contains(u"align"_s)) set[u"align"_s] = hedef.value(u"align"_s);
    if (!simdikiTur.isEmpty() && simdikiTur != hedef.value(u"type"_s).toString()) {
        set[u"type"_s] = hedef.value(u"type"_s);
        if (simdikiTur == u"checkbox"_s) set[u"checked"_s] = QJsonValue::Null;   // motor başka türde `checked` kabul etmez
    }
    return QJsonObject{{OP, u"update_block"_s}, {ID, id}, {u"set"_s, set}};
}

// insert_blocks / move_block hedefleri.
QJsonObject sonrasina(const QString& id) { return QJsonObject{{u"after"_s, id}}; }
QJsonObject oncesine(const QString& id) { return QJsonObject{{u"before"_s, id}}; }
QJsonObject icine(const QString& id, const QString& konum) { return QJsonObject{{u"inside"_s, id}, {u"position"_s, konum}}; }
QJsonObject belgede(const QString& konum) { return QJsonObject{{u"position"_s, konum}}; }
QJsonObject birlestir(QJsonObject a, const QJsonObject& b)
{
    for (auto it = b.begin(); it != b.end(); ++it) a.insert(it.key(), it.value());
    return a;
}
const QStringList CAPA_ALANLARI{u"after"_s, u"before"_s, u"inside"_s, u"position"_s};
QJsonObject capasi(const QJsonObject& islem)
{
    QJsonObject c;
    for (const QString& a : CAPA_ALANLARI)
        if (islem.contains(a)) c.insert(a, islem.value(a));
    return c;
}

// `ogeler`in bloklarını (yer tutucu kimlikli) en çok BLOK_SINIRI'lık insert_blocks işlemlerine böler; bölünme yalnız üst
// blok başında (üst blok girintili alt bloklarından ayrılmaz). "after" hedefinde sonraki işlem bir öncekinin son üst
// bloğunun ardına.
void eklemeleriYaz(QList<QJsonObject>* l, QJsonObject capa, const QList<QJsonArray>& ogeler)
{
    QJsonArray parca;
    auto bitir = [&] {
        if (parca.isEmpty()) return;
        l->append(birlestir(QJsonObject{{OP, EKLE}, {u"blocks"_s, parca}}, capa));
        if (capa.contains(u"after"_s)) {
            for (qsizetype i = parca.size() - 1; i >= 0; --i)
                if (parca[i].toObject().value(u"relative_indent"_s).toInt() == 0) {
                    capa = sonrasina(parca[i].toObject().value(ID).toString());
                    break;
                }
        }
        parca = QJsonArray();
    };
    for (const QJsonArray& o : ogeler)
        for (qsizetype i = 0; i < o.size();) {
            qsizetype z = i + 1;   // [i, z): üst blok ve altındakiler
            while (z < o.size() && o[z].toObject().value(u"relative_indent"_s).toInt() > 0) ++z;
            if (!parca.isEmpty() && parca.size() + (z - i) > SayfaYazici::BLOK_SINIRI) bitir();
            for (; i < z; ++i) parca << o[i];
        }
    bitir();
}

class Hesap {
public:
    Hesap(const KitapSayfasiPlani& plan, const EslemeKaydi& kayit, const QJsonArray& bloklar, const IcerikKaynagi& icerik,
        const QJsonObject& ozellikler, int butce)
        : plan_(plan), kayit_(kayit), icerik_(icerik), ozellikler_(ozellikler), agac_(bloklar), butce_(std::max(1, butce))
    {
        // Ağır işlemin (taşıma, güncelleme, silme, bir ekleme işlemi) birimi: motor her birinde bütün belgeyi yeniden
        // işler. Bütün bütçe ağır işleme gitse bir işin motor işi en çok SayfaYazici::IS_RENDER_BUTCESI olsun.
        if (butce < INT_MAX)
            agirlik_ = std::max(1, int(std::ceil(double(butce_) * double(agac_.b.size()) / SayfaYazici::IS_RENDER_BUTCESI)));
        // Kitap metninin kelime bağlantıları (C12, A2-3): yerel nesne; yoksa ve dizin tam değilse kayıttaki (başka cihazın)
        // bağlantı. Yazılan her bağlantı yeni kayda (kl.n). Sözlük okunamadıysa (A2-25) dizin tam sayılmaz, 🔤'ye
        // dokunulmaz ve kl.n aynen taşınır.
        dizinTam_ = icerik_.kelimeDizinTam && !icerik_.kelimeVerisiYok;
        kelimeKoru_ = icerik_.kelimeVerisiYok;
        if (kelimeKoru_) yazilanNesneler_ = kayit_.kelimeler.nesneler;
        metinIcerigi_ = icerik_;
        if (icerik_.kelimeNesnesi || ((!dizinTam_ || icerik_.kelimeBilinmiyor) && !kayit_.kelimeler.nesneler.isEmpty()))
            metinIcerigi_.kelimeNesnesi = [this](const QString& yazilis) {
                QString n = icerik_.kelimeNesnesi ? icerik_.kelimeNesnesi(yazilis) : QString();
                if (n.isEmpty() && bilinmiyor(yazilis)) n = kayit_.kelimeler.nesneler.value(yazilis);
                if (!n.isEmpty()) yazilanNesneler_.insert(yazilis, n);
                return n;
            };
        // Okuma günlüğü ve özellikler (Görev 5): okuma verisi kayda (son taban) göre bir kez hesaplanır. Veri yoksa (Aşama
        // 1/2 yolu) ya da günlük izi taşıyan (s≥3) kayıt eksik parçalıysa (C7) günlüğe dokunulmaz.
        if (icerik_.okuma) okuma_ = icerik_.okuma(kayit_);
        eksikOkuma_ = okuma_.has_value() && kayit_.eksikParca && (kayit_.okunanSurum >= 3 || kayit_.gerekliSurum() >= 3);
        gunlukKoru_ = !okuma_ || eksikOkuma_;
    }

    SayfaYazimi calistir()
    {
        istenenleriKur();
        sahipligiKur();
        metniEsle();
        baslariAta();
        supheliAyikla();
        cocuklariKur();
        gunluguKur();
        ustSirayiKur();
        isleriDagit();
        islemleriYaz();
        kaydiYaz();
        return std::move(sonuc_);
    }

private:
    struct Kaynak {
        const EslemeKaydi::Bolum* b;
        int atanan = -1;   // başı (toggle / okunmadı satırı) bu plan bölümüne geçti
        int grup = -1;     // notsuz kullanıcı bloklarının gideceği plan bölümü (-1 = sayfa başı)
        Konum bas{INT_MAX, INT_MAX};   // anahtarın başlangıcı (kayıt sırası)
    };
    struct Cocuk {
        int xi = 0;
        int mevcut = -1;   // toggle içindeki sırası; başka yerdeyse ya da yeniyse -1
        bool yerinde = false, guncelle = false;
        bool yapildi = false;       // yerinde ya da bu işte yerine gidiyor (ekleme/taşıma)
        bool guncellendi = false;   // güncellemesi bu işte
        QString id;        // mevcut kimlik ya da (eklenirse) yer tutucu
    };
    enum class OgeTuru { YerBaslik, YerListe, Bas, Not, YeniNot, Kullanici, Etiket, KelimeBaslik, KelimeListe, Gunluk };
    struct Oge {
        QString id;
        int blok = -1;            // sayfa indisi (mevcut öge)
        int mevcut = -1;          // üst düzeydeki sırası (yalnız üst düzeydeyse)
        QJsonArray yeni;          // yeni ögenin blokları (ilki öge; girintili alt bloklar), kimlikleri yer tutucu
        OgeTuru tur = OgeTuru::Kullanici;
        int bolum = -1;
        QString notAnahtari;
        QJsonObject guncelleme;   // yer imi bloğunun metni
        bool yerinde = false, yapildi = false;
        // Serbest öge (günlük bloğu ve ardındaki kullanıcı bloğu): hiç taşınmaz. Sırası yerinde kalanlarla tutuyorsa çapa olur
        // (yerinde), tutmuyorsa sıradan çıkar (atla: çapa olmaz, öncül sayılmaz).
        bool serbest = false, atla = false;
        QString sonId() const
        {
            for (qsizetype i = yeni.size() - 1; i >= 0; --i)
                if (yeni[i].toObject().value(u"relative_indent"_s).toInt() == 0) return yeni[i].toObject().value(ID).toString();
            return id;
        }
    };
    struct Birim {
        int sira;
        QList<int> bloklar;
        QString not_ = {};   // birlikte yerleşen not; `bloklar` boşsa sayfaya yeni girer
    };

    const KitapSayfasiPlani& plan_;
    const EslemeKaydi& kayit_;
    const IcerikKaynagi& icerik_;
    const QJsonObject& ozellikler_;
    const Agac agac_;
    int butce_;
    int agirlik_ = 1;
    bool kesildi_ = false;
    bool harcandi_ = false;   // bu işte bütçeden bir şey harcandı
    SayfaYazimi sonuc_;
    int yerTutucu_ = 0;

    QList<Istenen> istenen_;
    int P_ = 0;
    QHash<QString, int> notunBolumu_;   // plandaki not → plan bölümü
    QStringList yerImiSatirlari_;
    QJsonObject yerBaslikBlogu_, yerListeBlogu_;

    QList<Kaynak> kaynaklar_;
    QHash<QString, OkurRef> okur_;
    QHash<QString, int> metinSirasi_;    // kitap metni bloğu → kaynağının metin listesindeki sırası
    QHash<QString, QString> notBlogu_;   // blok → not anahtarı
    QSet<QString> supheli_;

    QList<std::pair<int, int>> x_;   // (plan bölümü, çocuk sırası), plan sırasıyla
    QList<int> xBas_;                // plan bölümü → x_ içindeki ilk indis (P_+1 öge)
    QList<int> eslesen_;             // x → sayfa indisi (-1 yok)
    QList<bool> tam_;                // üretim özetiyle eşleşti (false: aralıkta türce eşlendi, güncellenir)
    QHash<int, int> hedefBolum_;     // kitap metni bloğu (sayfa indisi) → eşlendiği plan bölümü
    QHash<int, int> cocukSirasi_;    // kitap metni bloğu → cocuklar_[bölüm] içindeki sırası

    QStringList basKimlik_;          // plan bölümü → baş kimliği ya da yer tutucu
    QList<int> basMevcut_;           // plan bölümü → sayfa indisi (-1 yeni)
    QList<int> basKaynagi_;          // plan bölümü → kaynak (-1 yeni)

    QList<QList<Cocuk>> cocuklar_;
    QList<bool> ters_;               // bölümün taşınan blokları önceki bir toggle'dan geliyor: sondan başa
    QList<int> grupBasi_, grupSonu_; // aynı toggle'dan ters taşınan ardışık bölümler: sondan başa, birlikte
    QList<bool> sonErtelenir_;       // bölümün son bloğunun güncellemesi sonraki bölümün ilk bloğundan sonra

    QList<Oge> sira_;                // üst düzeyin istenen sırası
    QList<int> basOgesi_;            // plan bölümü → sira_ içindeki baş ögesi
    QHash<int, int> ogesi_;          // sayfa indisi → sira_ indisi
    QHash<QString, EslemeKaydi::Not> yeniNotlar_;
    QList<bool> basGuncellenir_, basErtelendi_;
    QSet<int> silinir_;
    QList<int> silmeSirasi_;         // aşağıdan yukarı

    int yerBas_ = -1, yerListe_ = -1;
    bool yerImiIstenir_ = false, yerTutulur_ = false;

    QList<QJsonObject> ekleme_, tasima_, guncelleme_, silme_;

    // Görev 6: kelime bağlantıları ve 🔤 listesi.
    IcerikKaynagi metinIcerigi_;               // bolumMetni'nin içeriği (bağlantı kuralıyla)
    QMap<QString, QString> yazilanNesneler_;   // bu planda yazılan bağlantılar (kl.n): katlı yazılış / girdi anahtarı → nesne
    bool dizinTam_ = false;                    // yerelde olmayan bağlantı kaldırılabilir (A2-3)
    // Kelimenin sayfası bilinmiyor: kayıttaki (başka cihazın) bağlantısı kalır. Dizin tam değilse hepsi; tamsa yalnız işi
    // bekleyen ya da görüntüsü olmayanlar (A2-41).
    bool bilinmiyor(const QString& k) const { return !dizinTam_ || (icerik_.kelimeBilinmiyor && icerik_.kelimeBilinmiyor(k)); }
    bool kelimeKoru_ = false;                  // sözlük okunamadı: kayıttaki 🔤 olduğu gibi kalır (A2-25)
    QJsonObject kelimeBaslikBlogu_;
    QList<QJsonObject> kelimeParagraflari_;
    bool kelimeIstenir_ = false;
    QSet<int> kelimeKullanilan_;               // yeniden kullanılan 🔤 blokları (sayfa indisi)
    int kelimeOgesi_ = -1;                     // sira_ içinde 🔤 başlığı

    // Görev 5 (Aşama 3): 📖 okuma günlüğü ve kitap özellikleri.
    std::optional<KitapOkumasi> okuma_;        // icerik_.okuma(kayit_)
    bool eksikOkuma_ = false;                  // C7: kayıt eksik parçalı; günlük, bitirme, okuma sayısı ve Durum yazılmaz
    bool gunlukKoru_ = false;                  // günlüğe dokunulmaz: okuma verisi yok ya da eksik parça
    struct GunlukOgesi {
        QString ay;              // boş: başlık
        QJsonObject hedef;       // istenen blok
        int blok = -1;           // yeniden kullanılan blok (sayfa indisi)
        QString id;              // kimliği ya da (eklenirse) yer tutucusu; eklenemediyse boş
        int oge = -1;            // sira_ içindeki yeni ögesi (günlük sayfada hiç yokken)
        bool guncelle = false, guncellendi = false, eklendi = false;
    };
    QList<GunlukOgesi> gunluk_;                // [başlık, istenen aylar (tarih sırasıyla)]; istenen ay yoksa boş
    QHash<QString, QString> gunlukAyi_;        // kayıttaki ay bloğu → ayı
    QSet<QString> gunlukKorunan_;              // okunamayan ayların blokları (A3-8): hiç dokunulmaz
    QSet<int> gunlukTutulan_;                  // sayfada kalan (silinmeyen, altındaki bloğa dokunulmayan) günlük blokları

    QString yeniKimlik() { return SayfaYazici::YENI_ONEKI + QString::number(++yerTutucu_); }
    QString kimlik(int i) const { return agac_.b[i].id; }
    bool okurMu(int i) const { return i >= 0 && okur_.contains(agac_.b[i].id); }
    OkurRef okurRef(int i) const { return i >= 0 ? okur_.value(agac_.b[i].id) : OkurRef{}; }
    QJsonObject beklenen(int xi) const { return istenen_[x_[xi].first].cocuklar[x_[xi].second].toObject(); }
    QString beklenenOzet(int xi) const { return istenen_[x_[xi].first].cocukOzet[x_[xi].second]; }

    // Sayfadaki blok, beklenen blokla birebir mi (tür, hiza, metin).
    bool birebir(int i, const QJsonObject& b) const
    {
        const SayfaBlogu& s = agac_.b[i];
        return s.tur == b.value(u"type"_s).toString() && s.hiza == hizaNormal(b.value(u"align"_s).toString())
            && s.metin == b.value(u"text"_s).toString();
    }

    QString kayitliUretim(int i) const
    {
        const OkurRef r = okurRef(i);
        return r.kaynak >= 0 ? kaynaklar_[r.kaynak].b->uretimOzet.value(kimlik(i)) : QString();
    }
    QString kayitliMetin(int i) const
    {
        const OkurRef r = okurRef(i);
        return r.kaynak >= 0 ? kaynaklar_[r.kaynak].b->metinOzet.value(kimlik(i)) : QString();
    }

    // Anytype'ta elle değişti mi (R14: geri okunan metnin özetine göre; özet yoksa metne göre).
    bool elleDegisti(int i, const QString& hedefMetin, const QString& kayitliMetinOzeti) const
    {
        const QString simdi = EslemeKaydi::metinOzeti(agac_.b[i].metin);
        if (!kayitliMetinOzeti.isEmpty()) return kayitliMetinOzeti != simdi;
        return agac_.b[i].metin != hedefMetin && simdi != EslemeKaydi::metinOzeti(hedefMetin);
    }

    // Bütçe. Yapısal işler (üst düzey sıra, kitap metni) sırayla harcar: biri sığmazsa sonrakilerin hiçbiri yapılmaz
    // (her işin sonu, planın bir önekinin yerinde olduğu tutarlı bir sayfadır). Başlık güncellemesi ve silme sıraya
    // bağlı değildir: kalan bütçeyle. İşin ilk harcaması bütçeyi aşsa da yapılır (ör. ~1450 satırdan uzun not): yoksa o
    // iş ve ardındakiler hiçbir zaman yapılamazdı.
    bool harca(int bedel)
    {
        if (bedel <= 0) return true;
        if (kesildi_ || (butce_ < bedel && harcandi_)) {
            kesildi_ = true;
            sonuc_.eksik = true;
            return false;
        }
        butce_ -= bedel;
        harcandi_ = true;
        return true;
    }
    bool serbestHarca(int bedel)
    {
        if (bedel <= 0) return true;
        if (butce_ < bedel && harcandi_) {
            sonuc_.eksik = true;
            return false;
        }
        butce_ -= bedel;
        harcandi_ = true;
        return true;
    }

    // ---- 1. İstenen yapı ----
    void istenenleriKur()
    {
        for (const PlanBolumu& p : plan_.bolumler) {
            Istenen x;
            x.k = bolumAnahtari(p);
            x.tur = p.tur;
            x.notlar = p.notlar;
            x.son = planSonu(p, icerik_);
            if (p.tur == PlanBolumu::Metin) {
                x.bas = blok(u"toggle"_s, kacis(p.baslik));
                x.cocuklar = SayfaYazici::bolumMetni(p, plan_, metinIcerigi_);
                for (const QJsonValue& v : x.cocuklar) x.cocukOzet << EslemeKaydi::uretimOzeti(v.toObject());
            } else {
                x.bas = blok(u"paragraph"_s, gri(u"· "_s + kacis(p.baslik) + u" ·"_s), u"center"_s);
            }
            x.basOzet = EslemeKaydi::uretimOzeti(x.bas);
            istenen_ << x;
        }
        P_ = int(istenen_.size());
        for (int p = 0; p < P_; ++p)
            for (const QString& n : istenen_[p].notlar)
                if (!notunBolumu_.contains(n)) notunBolumu_.insert(n, p);
        for (const YerImi& y : plan_.yerImleri) yerImiSatirlari_ << kacis(yerImiSatiri(y, icerik_));
        yerImiIstenir_ = !yerImiSatirlari_.isEmpty();
        yerBaslikBlogu_ = blok(u"heading_3"_s, kacis(SayfaYazici::YER_IMLERI_BASLIGI));
        yerListeBlogu_ = blok(u"paragraph"_s, yerImiSatirlari_.join(u'\n'));
        // 🔤 listesi (P36): nesnesi olan kelimeler sırayla, paragraf başına en çok KELIME_PARAGRAF_SINIRI. Nesne (A2-25):
        // yerel; yoksa ve dizin tam değilse kayıttaki (başka cihazın, girdi anahtarıyla); ikisi de yoksa öğe atlanır.
        QStringList ogeler;
        for (const BakilanKelime& b : kelimeKoru_ ? QList<BakilanKelime>() : icerik_.bakilanKelimeler) {
            QString n = b.nesne;
            if (n.isEmpty() && !b.anahtar.isEmpty() && bilinmiyor(b.anahtar)) n = kayit_.kelimeler.nesneler.value(b.anahtar);
            if (b.gorunen.isEmpty() || n.isEmpty()) continue;
            if (!b.anahtar.isEmpty()) yazilanNesneler_.insert(b.anahtar, n);
            ogeler << nesneBaglantisi(b.gorunen, n);
        }
        for (qsizetype i = 0; i < ogeler.size(); i += SayfaYazici::KELIME_PARAGRAF_SINIRI)
            kelimeParagraflari_
                << blok(u"paragraph"_s, ogeler.mid(i, SayfaYazici::KELIME_PARAGRAF_SINIRI).join(SayfaYazici::KELIME_AYRACI));
        kelimeIstenir_ = !kelimeParagraflari_.isEmpty();
        kelimeBaslikBlogu_ = blok(u"heading_3"_s, kacis(SayfaYazici::KELIME_BASLIGI));
        // 📖 günlüğü: başlık + ay başına bir paragraf (satırlar `\n` ile). Okunamayan ay (A3-8) ve anahtarı kayda yazılamayacak
        // ay (geçerli `yyyy-MM` değil: bozuk bitirme anı) istenmez; istenen ay yoksa başlık da yoktur.
        if (!gunlukKoru_) {
            const auto gunlukEkle = [&](const QString& ay, const QJsonObject& hedef) {
                GunlukOgesi o;
                o.ay = ay;
                o.hedef = hedef;
                gunluk_ << o;
            };
            for (const GunlukAyi& a : okuma_->aylar) {
                if (a.satirlar.isEmpty() || !gecerliAy(a.ay) || kayit_.gunluk.okunamayan.contains(a.ay)) continue;
                if (gunluk_.isEmpty()) gunlukEkle(QString(), blok(u"heading_3"_s, kacis(SayfaYazici::GUNLUK_BASLIGI)));
                QStringList satirlar;
                for (const QString& satir : a.satirlar) satirlar << kacis(satir);
                gunlukEkle(a.ay, blok(u"paragraph"_s, satirlar.join(u'\n')));
            }
        }
    }

    // ---- 2. Kayıttaki Okur blokları (yalnız kayıttan: kayıtta olmayan her blok kullanıcınındır) ----
    void sahipligiKur()
    {
        supheli_ = kayit_.supheli;
        for (const auto& b : kayit_.bolumler) kaynaklar_ << Kaynak{&b};
        for (const auto& b : kayit_.eski) kaynaklar_ << Kaynak{&b};
        static const QRegularExpression baslangic(uR"(^(\d+)\.(\d+)$)"_s);
        for (Kaynak& k : kaynaklar_)
            if (const auto m = baslangic.match(anahtarUclari(k.b->k).first); m.hasMatch())
                k.bas = {m.captured(1).toInt(), m.captured(2).toInt()};
        if (!kayit_.yerImleri.baslik.isEmpty()) okur_.insert(kayit_.yerImleri.baslik, {OkurTuru::YerBaslik});
        if (!kayit_.yerImleri.liste.isEmpty() && !okur_.contains(kayit_.yerImleri.liste))
            okur_.insert(kayit_.yerImleri.liste, {OkurTuru::YerListe});
        const auto& kl = kayit_.kelimeler;
        if (!kl.baslik.isEmpty() && !okur_.contains(kl.baslik)) okur_.insert(kl.baslik, {OkurTuru::KelimeBaslik});
        for (int j = 0; j < kl.liste.size(); ++j)
            if (!kl.liste[j].isEmpty() && !okur_.contains(kl.liste[j])) okur_.insert(kl.liste[j], {OkurTuru::KelimeListe, -1, j});
        // 📖 günlüğü: başlık, ay paragrafları ve okunamayan ay girdilerinin blokları (A3-8: korunur).
        const auto& gk = kayit_.gunluk;
        if (!gk.baslik.isEmpty() && !okur_.contains(gk.baslik)) okur_.insert(gk.baslik, {OkurTuru::GunlukBaslik});
        for (auto it = gk.aylar.cbegin(); it != gk.aylar.cend(); ++it)
            if (!it->blok.isEmpty() && !okur_.contains(it->blok)) {
                okur_.insert(it->blok, {OkurTuru::GunlukAy});
                gunlukAyi_.insert(it->blok, it.key());
            }
        for (const QJsonValue& v : gk.okunamayan)
            if (const QString id = v.toObject().value(u"i"_s).toString(); !id.isEmpty() && !okur_.contains(id)) {
                okur_.insert(id, {OkurTuru::GunlukAy});
                gunlukKorunan_.insert(id);
            }
        for (int s = 0; s < kaynaklar_.size(); ++s) {
            const auto* b = kaynaklar_[s].b;
            const bool diger = b->k == DIGER_ANAHTARI;
            if (!b->toggle.isEmpty() && !okur_.contains(b->toggle))
                okur_.insert(b->toggle, {diger ? OkurTuru::Diger : OkurTuru::Bas, s});
            for (int j = 0; j < b->metin.size(); ++j) {
                const QString& m = b->metin[j];
                if (m.isEmpty() || okur_.contains(m)) continue;
                okur_.insert(m, {diger ? OkurTuru::Diger : OkurTuru::Metin, s});
                metinSirasi_.insert(m, j);
            }
        }
        for (auto it = kayit_.notlar.cbegin(); it != kayit_.notlar.cend(); ++it)
            for (const QString& id : it->bloklar)
                if (!okur_.contains(id) && !notBlogu_.contains(id)) notBlogu_.insert(id, it.key());
        yerBas_ = agac_.bul(kayit_.yerImleri.baslik);
        yerListe_ = agac_.bul(kayit_.yerImleri.liste);
        yerTutulur_ = yerImiIstenir_ && yerBas_ >= 0 && yerListe_ >= 0 && agac_.b[yerBas_].ebeveyn < 0
            && agac_.b[yerListe_].ebeveyn < 0 && okurRef(yerBas_).tur == OkurTuru::YerBaslik
            && okurRef(yerListe_).tur == OkurTuru::YerListe;
    }

    // ---- 3. Kitap metni eşlemesi: beklenen bloklar (X) ↔ sayfadaki Okur kitap metni blokları (Y) ----
    void metniEsle()
    {
        for (int p = 0; p < P_; ++p) {
            xBas_ << int(x_.size());
            for (int m = 0; m < istenen_[p].cocuklar.size(); ++m) x_ << std::pair{p, m};
        }
        xBas_ << int(x_.size());
        const int X = int(x_.size());
        eslesen_.fill(-1, X);
        tam_.fill(false, X);

        // Y kaydın sırasıyla (sayfadaki konum değil: kullanıcı bir toggle'ı taşısa da metin sırası bozulmaz): bölüm
        // başlangıcı, aynı başlangıçta önce "b" sonra "e" kaynakları, kaynakta metin listesinin sırası.
        QList<int> y;
        for (int i = 0; i < agac_.b.size(); ++i)
            if (okurRef(i).tur == OkurTuru::Metin) y << i;
        std::stable_sort(y.begin(), y.end(), [&](int a, int b) {
            const int ka = okurRef(a).kaynak, kb = okurRef(b).kaynak;
            return std::tuple(kaynaklar_[ka].bas, ka, metinSirasi_.value(kimlik(a)))
                < std::tuple(kaynaklar_[kb].bas, kb, metinSirasi_.value(kimlik(b)));
        });
        // Aynı özetin k. geçişi k. geçişiyle; sonra iki tarafta da sırası tutan en uzun dizi. Şüpheli blok (niyetle
        // bulunan) yalnız beklenen blokla birebir tutuyorsa aday olur.
        QHash<QString, int> ozetinX;
        for (int xi = 0; xi < X; ++xi)
            if (!ozetinX.contains(beklenenOzet(xi))) ozetinX.insert(beklenenOzet(xi), xi);
        QHash<QString, QList<int>> ozeteGore;
        for (int j = 0; j < y.size(); ++j) {
            const QString h = kayitliUretim(y[j]);
            if (h.isEmpty()) continue;
            if (supheli_.contains(kimlik(y[j]))) {
                const auto it = ozetinX.constFind(h);
                if (it == ozetinX.cend() || !birebir(y[j], beklenen(*it))) continue;
            }
            ozeteGore[h] << j;
        }
        QHash<QString, int> kacinci;
        QList<std::pair<int, int>> aday;   // (x, y sırası)
        for (int xi = 0; xi < X; ++xi) {
            const QString h = beklenenOzet(xi);
            const auto it = ozeteGore.constFind(h);
            if (it == ozeteGore.cend()) continue;
            int& k = kacinci[h];
            if (k < it->size()) aday << std::pair{xi, (*it)[k]};
            ++k;
        }
        QList<std::pair<int, int>> lisGirdi;
        for (int a = 0; a < aday.size(); ++a) lisGirdi << std::pair{a, aday[a].second};
        const QSet<int> tut = enUzunArtan(lisGirdi);
        QList<std::pair<int, int>> ciftler{{-1, -1}};
        for (int a = 0; a < aday.size(); ++a) {
            if (!tut.contains(a)) continue;
            ciftler << aday[a];
            eslesen_[aday[a].first] = y[aday[a].second];
            tam_[aday[a].first] = true;
        }
        ciftler << std::pair{X, int(y.size())};
        // Eşleşmeyen aralıklar: aynı türden bloklar sırayla eşlenir, metni güncellenir (bölünen/birleşen sınır
        // bloğu, vurgusu değişen blok). Şüpheli blok güncellenmez: bu yola girmez.
        for (int c = 0; c + 1 < ciftler.size(); ++c) {
            for (int a = ciftler[c].first + 1, b = ciftler[c].second + 1; a < ciftler[c + 1].first && b < ciftler[c + 1].second;
                 ++a, ++b)
                if (!supheli_.contains(kimlik(y[b])) && agac_.b[y[b]].tur == beklenen(a).value(u"type"_s).toString())
                    eslesen_[a] = y[b];
        }
        for (int xi = 0; xi < X; ++xi)
            if (eslesen_[xi] >= 0) hedefBolum_.insert(eslesen_[xi], x_[xi].first);
    }

    // ---- 4. Bölüm başları: en az taşıma ----
    // Eski bir toggle, çocuklarından en çoğu eşleşen bölüme geçer (bölünmede büyük parça toggle'ı tutar, küçük parça
    // taşınır; motorda her taşıma bütün belgeyi yeniden işler). Kalanlar: aynı başlangıçlı (okunmadı satırında aynı
    // sonlu) eski baş, yoksa yeni. Şüpheli baş yalnız birebir tutarsa.
    void baslariAta()
    {
        basMevcut_.fill(-1, P_);
        basKaynagi_.fill(-1, P_);
        QSet<int> atanmis;
        auto uygun = [&](int s, int p) {
            const QJsonObject& bas = istenen_[p].bas;
            const int i = agac_.bul(kaynaklar_[s].b->toggle);
            if (i < 0 || atanmis.contains(i) || agac_.b[i].tur != bas.value(u"type"_s).toString()) return -1;
            if (supheli_.contains(kimlik(i)) && !birebir(i, bas)) return -1;
            const OkurRef r = okurRef(i);
            return r.tur == OkurTuru::Bas && r.kaynak == s ? i : -1;
        };
        auto ata = [&](int p, int i, int s) {
            atanmis.insert(i);
            basMevcut_[p] = i;
            basKaynagi_[p] = s;
            kaynaklar_[s].atanan = p;
        };
        QList<std::tuple<int, int, int>> oylar;   // (-çocuk sayısı, bölüm, toggle)
        for (int p = 0; p < P_; ++p) {
            if (istenen_[p].tur != PlanBolumu::Metin) continue;
            QHash<int, int> say;
            for (int xi = xBas_[p]; xi < xBas_[p + 1]; ++xi)
                if (eslesen_[xi] >= 0)
                    if (const int e = agac_.b[eslesen_[xi]].ebeveyn; okurRef(e).tur == OkurTuru::Bas) ++say[e];
            for (auto it = say.cbegin(); it != say.cend(); ++it) oylar << std::tuple{-it.value(), p, it.key()};
        }
        std::sort(oylar.begin(), oylar.end());
        for (const auto& [eksi, p, t] : oylar) {
            if (basMevcut_[p] >= 0) continue;
            const int s = okurRef(t).kaynak;
            if (uygun(s, p) == t) ata(p, t, s);
        }
        for (int p = 0; p < P_; ++p) {
            if (basMevcut_[p] >= 0) continue;
            const Istenen& x = istenen_[p];
            const auto [bas, son] = anahtarUclari(x.k);
            // Okunmadı satırı aynı sonla da yeniden kullanılır (okunan koşu aralığın başını yer).
            for (int yol = 0; yol < 2 && basMevcut_[p] < 0; ++yol) {
                if (yol == 1 && x.tur != PlanBolumu::Okunmadi) break;
                for (int s = 0; s < kaynaklar_.size() && basMevcut_[p] < 0; ++s) {
                    const auto [kb, ks] = anahtarUclari(kaynaklar_[s].b->k);
                    if (yol == 0 ? (kb.isEmpty() || kb != bas) : (ks.isEmpty() || ks != son)) continue;
                    if (const int i = uygun(s, p); i >= 0) ata(p, i, s);
                }
            }
        }
        for (int p = 0; p < P_; ++p) basKimlik_ << (basMevcut_[p] >= 0 ? kimlik(basMevcut_[p]) : yeniKimlik());
        // Notsuz kullanıcı blokları eski bölümün SONUNA göre gruplanır (bölünmede ilk notun önündekiler o notla gider),
        // anahtarsız kaynakta başın geçtiği bölüme.
        for (Kaynak& k : kaynaklar_)
            k.grup = anahtarSonu(k.b->k, icerik_) ? sonaGoreGrup(k.b->k) : (k.atanan >= 0 ? k.atanan : -1);
    }

    int sonaGoreGrup(const QString& k) const
    {
        if (P_ == 0) return -1;
        const auto son = anahtarSonu(k, icerik_);
        if (!son) return -1;
        for (int p = 0; p < P_; ++p)
            if (istenen_[p].son >= *son) return p;
        return P_ - 1;
    }

    // ---- 5. Niyetle bulunan (şüpheli) bloklardan birebir kullanılmayanlar kullanıcınındır ----
    void supheliAyikla()
    {
        for (const QString& id : supheli_) {
            const int i = agac_.bul(id);
            if (i < 0 || !okur_.contains(id)) continue;
            const OkurRef r = okurRef(i);
            const bool kullanilir = r.tur == OkurTuru::Metin ? hedefBolum_.contains(i)
                : r.tur == OkurTuru::Bas                    ? r.kaynak >= 0 && kaynaklar_[r.kaynak].atanan >= 0
                : gunlukTuru(r.tur)                         ? gunlukHedefiyleBirebir(i)
                                                            : false;
            if (!kullanilir) okur_.remove(id);
        }
    }

    // Kayıttaki günlük bloğunun (başlık ya da ay) istenen karşılığı; istenmiyorsa nullptr.
    GunlukOgesi* gunlukOgesi(const QString& id)
    {
        const OkurRef r = okur_.value(id);
        if (!gunlukTuru(r.tur) || gunluk_.isEmpty() || gunlukKorunan_.contains(id)) return nullptr;
        if (r.tur == OkurTuru::GunlukBaslik) return &gunluk_[0];
        const QString ay = gunlukAyi_.value(id);
        for (qsizetype k = 1; k < gunluk_.size(); ++k)
            if (gunluk_[k].ay == ay) return &gunluk_[k];
        return nullptr;
    }
    // Niyetle bulunan (şüpheli) günlük bloğu istenen blokla birebir tutuyorsa Okur'undur. Ay bloğu, Okur'un kesilen eklemede
    // yazdığı blokla (izden gelen üretim özeti) birebir tutuyorsa da: ayın metni o günden beri değişmiş olabilir (aynı gün biraz
    // daha okundu) — A3-17'nin "önceki hesap"ı; güncellenir, ay ikilenmez. İkisi de tutmuyorsa kullanıcınındır.
    bool gunlukHedefiyleBirebir(int i)
    {
        const GunlukOgesi* o = gunlukOgesi(kimlik(i));
        if (!o) return false;
        if (birebir(i, o->hedef)) return true;
        if (o->ay.isEmpty()) return false;
        const QString eklenen = kayit_.gunluk.aylar.value(o->ay).uretimOzet;
        QJsonObject sayfadaki = o->hedef;
        sayfadaki[u"text"_s] = agac_.b[i].metin;
        return !eklenen.isEmpty() && birebir(i, sayfadaki) && EslemeKaydi::uretimOzeti(sayfadaki) == eklenen;
    }

    // ---- 6b. 📖 günlüğü: kayıttaki bloklardan yeniden kullanılanlar, sayfada kalanlar ----
    // Yeniden kullanılır: sayfada duran, ebeveyni Okur bloğu olmayan (üst düzeyde ya da kullanıcının bloğunun altında) kayıtlı
    // blok; yeri düzeltilmez. Okur bloğunun (bölüm toggle'ı) içine alınmış günlük bloğu kullanılmaz (silinir, yenisi eklenir).
    void gunluguKur()
    {
        const auto& gk = kayit_.gunluk;
        const auto sayfada = [&](const QString& id) {
            const int i = id.isEmpty() ? -1 : agac_.bul(id);
            if (i < 0 || !gunlukTuru(okurRef(i).tur)) return -1;
            const int e = agac_.b[i].ebeveyn;
            return e >= 0 && okurMu(e) ? -1 : i;
        };
        QStringList kayitli{gk.baslik};
        for (const auto& a : gk.aylar) kayitli << a.blok;
        if (gunlukKoru_) {
            for (const QString& id : std::as_const(kayitli))
                if (const int i = id.isEmpty() ? -1 : agac_.bul(id); i >= 0 && gunlukTuru(okurRef(i).tur)) gunlukTutulan_.insert(i);
        } else {
            for (const QString& id : std::as_const(kayitli)) {
                const int i = sayfada(id);
                if (i < 0) continue;
                if (GunlukOgesi* o = gunlukOgesi(id); o && o->blok < 0) {
                    const bool baslik = o->ay.isEmpty();
                    const QString uretim = baslik ? gk.baslikUretim : gk.aylar.value(o->ay).uretimOzet;
                    const QString metin = baslik ? gk.baslikMetin : gk.aylar.value(o->ay).metinOzet;
                    o->blok = i;
                    o->id = id;
                    o->guncelle = (!uretim.isEmpty() && uretim != EslemeKaydi::uretimOzeti(o->hedef)) || !birebirTur(i, o->hedef)
                        || elleDegisti(i, o->hedef.value(u"text"_s).toString(), metin);
                    gunlukTutulan_.insert(i);
                } else if (!agac_.cocuklar[i].isEmpty()) {
                    gunlukTutulan_.insert(i);   // istenmiyor ama altında blok var: silinemez, kayıtta olduğu gibi kalır
                }
            }
        }
        // Okunamayan ayların blokları: nerede olursa olsun dokunulmaz.
        for (const QString& id : std::as_const(gunlukKorunan_))
            if (const int i = agac_.bul(id); i >= 0 && okurRef(i).tur == OkurTuru::GunlukAy) gunlukTutulan_.insert(i);
        if (!gunlukKoru_) sahipsizAyBloklariniBenimse();
    }

    // A3-17 (C7 onarımının ardı: parçası kaybolan ayın bloğu sayfada sahipsiz kalır). Kaydında bloğu olmayan istenen ay için,
    // günlük bölümünün içindeki (üst düzeyde, sayfada kalan bir günlük bloğunu izleyen; araya başka Okur bloğu ya da not bloğu
    // girmemiş) sahipsiz paragraf, metni Okur'un o ay için ürettiği metne BİREBİR eşitse benimsenir: bugünkü metne (blok
    // olduğu gibi kalır) ya da önceki bir hesaba (bugünkü satırların baştan bir kısmı: sonraki günler okunmadan önceki
    // metin; blok güncellenir). Tutmayan bloğa dokunulmaz, ay yeni blokla yazılır (A2-20; ayın çift görünmesi kabul).
    void sahipsizAyBloklariniBenimse()
    {
        bool icinde = false;
        for (const int t : agac_.ustler) {
            const QString id = kimlik(t);
            if (okurMu(t) || notBlogu_.contains(id)) {
                icinde = gunlukTutulan_.contains(t);
                continue;
            }
            const QString& metin = agac_.b[t].metin;
            if (!icinde || metin.isEmpty()) continue;
            for (qsizetype k = 1; k < gunluk_.size(); ++k) {
                GunlukOgesi& o = gunluk_[k];
                if (o.blok >= 0) continue;
                const QString hedef = o.hedef.value(u"text"_s).toString();
                const bool tam = metin == hedef;
                const bool onceki = !tam && hedef.startsWith(metin) && hedef.at(metin.size()) == u'\n';
                QJsonObject ayni = o.hedef;
                ayni[u"text"_s] = metin;
                if (!(tam || onceki) || !birebir(t, ayni)) continue;
                okur_.insert(id, {OkurTuru::GunlukAy});
                gunlukAyi_.insert(id, o.ay);
                gunlukTutulan_.insert(t);
                o.blok = t;
                o.id = id;
                o.guncelle = !tam;
                break;
            }
        }
    }

    // ---- 6. Kitap metni: her bölümün çocukları; yerinde olanlar kalır, gerisi taşınır/eklenir ----
    void cocuklariKur()
    {
        cocuklar_.resize(P_);
        for (int p = 0; p < P_; ++p) {
            const int T = basMevcut_[p];
            QHash<int, int> sira;
            if (T >= 0)
                for (const int c : agac_.cocuklar[T]) sira.insert(c, int(sira.size()));
            QList<Cocuk>& l = cocuklar_[p];
            for (int xi = xBas_[p]; xi < xBas_[p + 1]; ++xi) {
                Cocuk c;
                c.xi = xi;
                const int e = eslesen_[xi];
                if (e >= 0) {
                    const QJsonObject b = beklenen(xi);
                    c.mevcut = sira.value(e, -1);
                    c.id = kimlik(e);
                    c.guncelle = !tam_[xi] || agac_.b[e].tur != b.value(u"type"_s).toString()
                        || agac_.b[e].hiza != hizaNormal(b.value(u"align"_s).toString())
                        || elleDegisti(e, b.value(u"text"_s).toString(), kayitliMetin(e));
                    cocukSirasi_.insert(e, int(l.size()));
                }
                l << c;
            }
            QList<std::pair<int, int>> g;
            for (int i = 0; i < l.size(); ++i)
                if (l[i].mevcut >= 0) g << std::pair{i, l[i].mevcut};
            const QSet<int> lis = enUzunArtan(g);
            for (int i = 0; i < l.size(); ++i) l[i].yerinde = lis.contains(i);
        }
        // Yön: taşınacak bloklar sayfada hedef toggle'dan ÖNCEki bir toggle'dan (T) geliyorsa (bölünmede sonraki
        // parçalar) T'nin kuyruğundan alınır: aynı T'den ters taşınan ardışık bölümler bir grup olur, grup son
        // bölümünden başa, her bölüm sondan başa taşınır (her blok hedefin başına). Sonraki bir toggle'dan geliyorsa
        // plan sırasıyla, baştan. Böylece işler arasında kitap metni hiçbir zaman karışık sırada görünmez.
        ters_.fill(false, P_);
        QList<int> kaynak(P_, -1);
        for (int p = 0; p < P_; ++p) {
            const int T = basMevcut_[p];
            // Sıralı: eşit sayıda blok iki toggle'dan geliyorsa kaynak en küçük indisli olandır (Android aynı kuralla; QHash
            // sırası süreçten sürece değişir, Görev 5 denetimi M1).
            QMap<int, int> geri;
            int ileri = 0, toplamGeri = 0;
            for (const Cocuk& c : cocuklar_[p]) {
                const int e = eslesen_[c.xi];
                if (e < 0 || c.yerinde) continue;
                const int kap = agac_.b[e].ebeveyn;
                if (kap < 0 || kap == T) continue;
                bool once = false;
                if (T >= 0) {
                    once = kap < T;
                } else {
                    const OkurRef r = okurRef(kap);
                    const int q = r.tur == OkurTuru::Bas ? kaynaklar_[r.kaynak].atanan : -1;
                    if (q < 0) continue;
                    once = q < p;
                }
                if (once) {
                    ++geri[kap];
                    ++toplamGeri;
                } else {
                    ++ileri;
                }
            }
            ters_[p] = toplamGeri > ileri;
            for (auto it = geri.cbegin(); it != geri.cend(); ++it)
                if (kaynak[p] < 0 || it.value() > geri.value(kaynak[p])) kaynak[p] = it.key();
        }
        grupBasi_.resize(P_);
        grupSonu_.resize(P_);
        for (int p = 0; p < P_; ++p)
            grupBasi_[p] = p > 0 && ters_[p] && ters_[p - 1] && kaynak[p] == kaynak[p - 1] ? grupBasi_[p - 1] : p;
        for (int p = P_ - 1; p >= 0; --p) grupSonu_[p] = p + 1 < P_ && grupBasi_[p + 1] == grupBasi_[p] ? grupSonu_[p + 1] : p;
        // Sınırda bölünen blok (bölümün son bloğu, güncellenir): sonraki bölümün ilk bloğu (ikinci parçası) yerine
        // gitmeden kısalmasın. Grup içinde sıra bunu zaten sağlar (sonraki bölüm önce).
        sonErtelenir_.fill(false, P_);
        for (int p = 0; p + 1 < P_; ++p)
            sonErtelenir_[p] = istenen_[p].tur == PlanBolumu::Metin && !cocuklar_[p].isEmpty()
                && cocuklar_[p].last().guncelle && grupBasi_[p + 1] != grupBasi_[p];
    }

    // ---- 7. Üst düzey sıra: yer imleri, bölüm başları, notlar, kullanıcı blokları ----
    void ustSirayiKur()
    {
        const int N = int(agac_.b.size());
        auto plandakiNot = [&](int i) -> QString {
            const QString n = notBlogu_.value(kimlik(i));
            return !n.isEmpty() && notunBolumu_.contains(n) ? n : QString();
        };
        auto okurGrubu = [&](int i) {
            const OkurRef r = okurRef(i);
            if (kelimeTuru(r.tur) || gunlukTuru(r.tur)) return P_;   // 🔤 ya da silinecek 📖 bloğunun içine konan: sayfanın sonuna
            if (r.tur == OkurTuru::Metin && hedefBolum_.contains(i)) return hedefBolum_.value(i);
            if (r.tur == OkurTuru::Bas && kaynaklar_[r.kaynak].atanan >= 0) return kaynaklar_[r.kaynak].atanan;
            return (r.tur == OkurTuru::Bas || r.tur == OkurTuru::Metin) && r.kaynak >= 0 ? kaynaklar_[r.kaynak].grup : -1;
        };

        // Okur bloğunun içindeki yabancı bloklar (en üsttekiler): not alanına taşınır. Plandaki notların blokları
        // notlarıyla birlikte yerleşir (etiket yok).
        QHash<int, QList<int>> eklenenler;   // grup → bloklar (sayfa sırası)
        for (int i = 0; i < N; ++i) {
            const int e = agac_.b[i].ebeveyn;
            if (e < 0 || okurMu(i) || !okurMu(e) || !plandakiNot(i).isEmpty()) continue;
            if (gunlukTutulan_.contains(e)) continue;   // sayfada kalan günlük bloğunun altındaki blok yerinde kalır
            eklenenler[okurGrubu(e)] << i;
        }

        // Üst düzeyde yürüyüş: notsuz kullanıcı blokları bölümün başına, notun ardındakiler o nota bağlanır, 🔤 bloğunun
        // ardındakiler o bloğa.
        QHash<int, QList<int>> onBloklar;     // kaynak → bölüm başı ile ilk not arasındaki bloklar
        QList<int> basBloklari;               // sayfa başı (ilk bölümden önce)
        QHash<QString, QList<int>> notArdi;   // not → ardındaki kullanıcı blokları
        QHash<QString, QList<int>> kelimeArdi;   // 🔤 bloğu → ardındaki kullanıcı blokları
        QStringList kelimeSirasi;                // kelimeArdi anahtarları, sayfa sırasıyla
        QHash<QString, QList<int>> gunlukArdi;   // 📖 bloğu → ardındaki kullanıcı blokları (yerlerinde kalır)
        QStringList gunlukSirasi;                // üst düzeydeki 📖 blokları, sayfa sırasıyla
        {
            int kaynak = -1;
            QString sonNot, sonKelime, sonGunluk;
            for (const int t : agac_.ustler) {
                if (okurMu(t)) {
                    const OkurRef r = okurRef(t);
                    if (r.tur == OkurTuru::Bas) {
                        kaynak = r.kaynak;
                        sonNot.clear();
                        sonKelime.clear();
                        sonGunluk.clear();
                    } else if (kelimeTuru(r.tur)) {
                        sonKelime = kimlik(t);
                        sonNot.clear();
                        sonGunluk.clear();
                    } else if (gunlukTuru(r.tur)) {
                        sonGunluk = kimlik(t);
                        gunlukSirasi << sonGunluk;
                        sonNot.clear();
                        sonKelime.clear();
                    } else {
                        sonGunluk.clear();   // başka Okur bloğu (yer imleri): ardındaki blok günlüğün değil
                    }
                    continue;
                }
                if (const QString n = plandakiNot(t); !n.isEmpty()) {
                    sonNot = n;
                    sonGunluk.clear();
                    continue;
                }
                if (!sonNot.isEmpty()) {
                    notArdi[sonNot] << t;
                } else if (!sonGunluk.isEmpty()) {
                    gunlukArdi[sonGunluk] << t;
                } else if (!sonKelime.isEmpty()) {
                    if (!kelimeArdi.contains(sonKelime)) kelimeSirasi << sonKelime;
                    kelimeArdi[sonKelime] << t;
                } else if (kaynak >= 0) {
                    onBloklar[kaynak] << t;
                } else {
                    basBloklari << t;
                }
            }
        }

        auto mevcutOge = [&](int i, OgeTuru tur, int bolum = -1) {
            Oge o;
            o.id = kimlik(i);
            o.blok = i;
            o.mevcut = agac_.ustSira.value(i, -1);
            o.tur = tur;
            o.bolum = bolum;
            ogesi_.insert(i, int(sira_.size()));
            sira_ << o;
        };
        auto yeniOge = [&](QJsonArray bloklar, OgeTuru tur, int bolum = -1, QString id = {}) {
            if (id.isEmpty()) id = yeniKimlik();
            QJsonObject ilk = bloklar[0].toObject();
            ilk[ID] = id;
            bloklar[0] = ilk;
            Oge o;
            o.id = id;
            o.yeni = bloklar;
            o.tur = tur;
            o.bolum = bolum;
            sira_ << o;
            return id;
        };
        auto kullaniciOgesi = [&](int i) { mevcutOge(i, notBlogu_.contains(kimlik(i)) ? OgeTuru::Not : OgeTuru::Kullanici); };
        auto eklenenleriYaz = [&](int grup) {
            const QList<int> l = eklenenler.value(grup);
            if (l.isEmpty()) return;
            yeniOge(QJsonArray{blok(u"paragraph"_s, SayfaYazici::EKLENDI_ETIKETI)}, OgeTuru::Etiket, grup);
            for (const int i : l) mevcutOge(i, OgeTuru::Kullanici, grup);
        };
        // Yer imi ve 🔤 blokları: üretim özeti değiştiyse ya da elle değiştirildiyse (R14) güncellenir.
        auto okurGuncellemesi = [&](int i, const QJsonObject& hedef, const QMap<QString, QString>& uretimOzet,
                                    const QMap<QString, QString>& metinOzet) {
            const QString id = kimlik(i);
            const QString kayitli = uretimOzet.value(id);
            const bool uretim = (!kayitli.isEmpty() && kayitli != EslemeKaydi::uretimOzeti(hedef)) || !birebirTur(i, hedef);
            if (uretim || elleDegisti(i, hedef.value(u"text"_s).toString(), metinOzet.value(id)))
                return guncellemeIslemi(id, hedef, agac_.b[i].tur);
            return QJsonObject();
        };
        auto yerImiGuncellemesi = [&](int i, const QJsonObject& hedef) {
            return okurGuncellemesi(i, hedef, kayit_.yerImleri.uretimOzet, kayit_.yerImleri.metinOzet);
        };

        // Sayfa başı: yer imleri + kullanıcının başa koyduğu bloklar (yerinde) + başa düşen gruplar.
        {
            QList<Birim> birimler;
            for (const int i : basBloklari) birimler << Birim{i, {i}};
            for (int s = 0; s < kaynaklar_.size(); ++s)
                if (kaynaklar_[s].grup < 0 && onBloklar.contains(s)) birimler << Birim{onBloklar[s].first(), onBloklar[s]};
            std::stable_sort(birimler.begin(), birimler.end(), [](const Birim& a, const Birim& b) { return a.sira < b.sira; });
            bool yerYazildi = !yerImiIstenir_;
            auto yerImleriniYaz = [&] {
                if (yerTutulur_) {
                    mevcutOge(yerBas_, OgeTuru::YerBaslik);
                    sira_.last().guncelleme = yerImiGuncellemesi(yerBas_, yerBaslikBlogu_);
                    mevcutOge(yerListe_, OgeTuru::YerListe);
                    sira_.last().guncelleme = yerImiGuncellemesi(yerListe_, yerListeBlogu_);
                } else {
                    yeniOge(QJsonArray{yerBaslikBlogu_}, OgeTuru::YerBaslik);
                    yeniOge(QJsonArray{yerListeBlogu_}, OgeTuru::YerListe);
                }
                yerYazildi = true;
            };
            if (!yerYazildi && !yerTutulur_) yerImleriniYaz();   // yeni yer imleri en üste
            for (const Birim& b : birimler) {
                if (!yerYazildi && b.sira > yerBas_) yerImleriniYaz();
                for (const int i : b.bloklar) kullaniciOgesi(i);
            }
            if (!yerYazildi) yerImleriniYaz();
            eklenenleriYaz(-1);
        }

        // Plan bölümleri.
        basOgesi_.fill(-1, P_);
        for (int p = 0; p < P_; ++p) {
            const Istenen& x = istenen_[p];
            basOgesi_[p] = int(sira_.size());
            if (basMevcut_[p] >= 0)
                mevcutOge(basMevcut_[p], OgeTuru::Bas, p);
            else
                yeniOge(QJsonArray{x.bas}, OgeTuru::Bas, p, basKimlik_[p]);
            QList<Birim> birimler;
            for (int t = 0; t < kaynaklar_.size(); ++t)
                if (kaynaklar_[t].grup == p && onBloklar.contains(t)) birimler << Birim{onBloklar[t].first(), onBloklar[t]};
            QStringList yeniler;
            for (const QString& n : x.notlar) {
                if (notunBolumu_.value(n) != p) continue;
                if (!kayit_.notlar.contains(n)) {
                    yeniler << n;
                    continue;
                }
                // Not sayfada kimlikle var mı; yerleştirilecek blokları üst düzeyde ya da bir Okur bloğunun
                // içindekiler. Kullanıcı bloğunun altına alınmış not yerinde kalır, yeniden yazılmaz.
                QList<int> bloklar;
                for (const QString& id : kayit_.notlar[n].bloklar) {
                    const int i = agac_.bul(id);
                    if (i >= 0 && notBlogu_.value(id) == n && (agac_.b[i].ebeveyn < 0 || okurMu(agac_.b[i].ebeveyn)))
                        bloklar << i;
                }
                std::sort(bloklar.begin(), bloklar.end());
                if (bloklar.isEmpty()) continue;   // yok ya da kullanıcı bloğunun altında (silinenNotlar ayrı)
                const int ilk = bloklar.first();
                bloklar << notArdi.value(n);
                birimler << Birim{ilk, bloklar, n};
            }
            std::stable_sort(birimler.begin(), birimler.end(), [](const Birim& a, const Birim& b) { return a.sira < b.sira; });
            // Yeni not plandaki sırasına girer: kendinden önceki en yakın notun (ve ona bağlı kullanıcı bloklarının) ardına,
            // öyle not yoksa sonraki ilk notun önüne. Var olan bloklar yerinden oynamaz.
            for (const QString& n : std::as_const(yeniler)) {
                const auto yeri = [&](const QString& a) -> qsizetype {
                    for (qsizetype i = 0; i < birimler.size(); ++i)
                        if (birimler[i].not_ == a) return i;
                    return -1;
                };
                const qsizetype s = x.notlar.indexOf(n);
                qsizetype yer = -1;
                for (qsizetype i = s - 1; i >= 0 && yer < 0; --i)
                    if (const qsizetype o = yeri(x.notlar[i]); o >= 0) yer = o + 1;
                for (qsizetype i = s + 1; i < x.notlar.size() && yer < 0; ++i) yer = yeri(x.notlar[i]);
                birimler.insert(yer < 0 ? birimler.size() : yer, Birim{-1, {}, n});
            }
            const auto yeniNotYaz = [&](const QString& n) {
                const auto ic = icerik_.notIcerigi ? icerik_.notIcerigi(n) : std::nullopt;
                if (!ic || ic->bloklar.isEmpty()) return;
                EslemeKaydi::Not nt;
                QJsonArray bloklar;
                for (const QJsonValue& v : ic->bloklar) {
                    QJsonObject o = v.toObject();
                    const int girinti = o.value(u"indent"_s).toInt();
                    o.remove(u"indent"_s);
                    if (girinti > 0) o[u"relative_indent"_s] = girinti;
                    o[ID] = bloklar.isEmpty() ? QString() : yeniKimlik();   // ilki ögenin kimliği (yeniOge koyar)
                    bloklar << o;
                }
                const QString id = yeniOge(bloklar, OgeTuru::YeniNot, p);
                sira_.last().notAnahtari = n;
                for (const QJsonValue& v : sira_.last().yeni) nt.bloklar << v.toObject().value(ID).toString();
                Q_ASSERT(nt.bloklar.value(0) == id);
                nt.zaman = icerik_.simdi;
                nt.hlc = ic->hlc;
                yeniNotlar_.insert(n, nt);
            };
            for (const Birim& b : std::as_const(birimler)) {
                if (b.bloklar.isEmpty()) yeniNotYaz(b.not_);
                for (const int i : b.bloklar) kullaniciOgesi(i);
            }
            eklenenleriYaz(p);
        }

        // 📖 günlüğü: son plan bölümünün ardında, 🔤'nın önünde. Sayfadaki günlük blokları ve ardlarındaki kullanıcı blokları
        // serbest ögedir (taşınmaz; yeri tutuyorsa çapa olur). Günlük sayfada hiç yoksa istenen bloklar yeni öge olarak buraya
        // girer; varsa eksikleri var olanların yanına eklenir (gunlukIsleri).
        {
            const auto serbestOge = [&](int i, OgeTuru tur) {
                mevcutOge(i, tur);
                sira_.last().serbest = true;
            };
            for (const QString& id : std::as_const(gunlukSirasi)) {
                if (const int i = agac_.bul(id); gunlukTutulan_.contains(i)) serbestOge(i, OgeTuru::Gunluk);
                for (const int i : gunlukArdi.value(id)) serbestOge(i, OgeTuru::Kullanici);
            }
            const bool sayfadaVar = std::any_of(gunluk_.cbegin(), gunluk_.cend(), [](const GunlukOgesi& o) { return o.blok >= 0; });
            if (!sayfadaVar)
                for (GunlukOgesi& o : gunluk_) {
                    o.oge = int(sira_.size());
                    o.id = yeniOge(QJsonArray{o.hedef}, OgeTuru::Gunluk);
                }
        }

        // 🔤 listesi, sayfanın sonunda: başlık, paragraflar; her birinin ardındaki kullanıcı blokları onunla. Yalnız üst
        // düzeydeki, kayıttaki yerinde (paragraf sırası) blok yeniden kullanılır.
        {
            const auto& kl = kayit_.kelimeler;
            QSet<QString> yazilan;
            auto ardini = [&](const QString& id) {
                if (id.isEmpty() || yazilan.contains(id)) return;
                yazilan.insert(id);
                for (const int i : kelimeArdi.value(id)) kullaniciOgesi(i);
            };
            auto mevcutKelime = [&](const QString& id, OkurTuru tur, int j) {
                const int i = agac_.bul(id);
                if (i < 0 || agac_.b[i].ebeveyn >= 0) return -1;
                const OkurRef r = okurRef(i);
                return r.tur == tur && r.kelime == j ? i : -1;
            };
            auto kelimeOgesi = [&](const QString& id, OkurTuru tur, int j, const QJsonObject& hedef, OgeTuru ot) {
                if (const int i = mevcutKelime(id, tur, j); i >= 0) {
                    mevcutOge(i, ot);
                    sira_.last().guncelleme = okurGuncellemesi(i, hedef, kl.uretimOzet, kl.metinOzet);
                    kelimeKullanilan_.insert(i);
                } else {
                    yeniOge(QJsonArray{hedef}, ot);
                }
                ardini(id);
            };
            if (kelimeKoru_) {
                // Sözlük okunamadı: kayıttaki 🔤 blokları güncellenmeden yerinde (silinen geri konmaz).
                auto koru = [&](const QString& id, OkurTuru tur, int j, OgeTuru ot) {
                    if (const int i = mevcutKelime(id, tur, j); i >= 0) {
                        mevcutOge(i, ot);
                        kelimeKullanilan_.insert(i);
                    }
                    ardini(id);
                };
                koru(kl.baslik, OkurTuru::KelimeBaslik, -1, OgeTuru::KelimeBaslik);
                for (int j = 0; j < kl.liste.size(); ++j) koru(kl.liste[j], OkurTuru::KelimeListe, j, OgeTuru::KelimeListe);
            } else if (kelimeIstenir_) {
                kelimeOgesi_ = int(sira_.size());
                kelimeOgesi(kl.baslik, OkurTuru::KelimeBaslik, -1, kelimeBaslikBlogu_, OgeTuru::KelimeBaslik);
                for (int j = 0; j < kelimeParagraflari_.size(); ++j)
                    kelimeOgesi(kl.liste.value(j), OkurTuru::KelimeListe, j, kelimeParagraflari_[j], OgeTuru::KelimeListe);
            }
            for (const QString& id : std::as_const(kelimeSirasi)) ardini(id);   // silinen 🔤 bloklarının ardındakiler
            eklenenleriYaz(P_);
        }

        // Yerinde kalanlar: en uzun artan alt dizi (mevcut üst düzey ögeler); diğerleri taşınır ya da eklenir.
        QList<std::pair<int, int>> mevcutlar;
        for (int i = 0; i < sira_.size(); ++i)
            if (sira_[i].mevcut >= 0 && !sira_[i].serbest) mevcutlar << std::pair{i, sira_[i].mevcut};
        const QSet<int> yerinde = enUzunArtan(mevcutlar);
        for (int i = 0; i < sira_.size(); ++i) sira_[i].yerinde = yerinde.contains(i);
        // Serbest ögeler taşınmaz: yerinde kalanların arasına sırasıyla düşenler (kendi aralarında da en uzun artan dizi)
        // çapa olur; düşmeyenler (kullanıcı 📖'yı başka yere almış) sıradan çıkar.
        const int n = int(sira_.size());
        QList<int> onceki(n, -1), sonraki(n, INT_MAX);
        for (int i = 0, m = -1; i < n; ++i) {
            onceki[i] = m;
            if (sira_[i].yerinde) m = sira_[i].mevcut;
        }
        for (int i = n - 1, m = INT_MAX; i >= 0; --i) {
            sonraki[i] = m;
            if (sira_[i].yerinde) m = sira_[i].mevcut;
        }
        QList<std::pair<int, int>> serbestler;
        for (int i = 0; i < n; ++i)
            if (sira_[i].serbest && onceki[i] < sira_[i].mevcut && sira_[i].mevcut < sonraki[i])
                serbestler << std::pair{i, sira_[i].mevcut};
        const QSet<int> tutan = enUzunArtan(serbestler);
        for (int i = 0; i < n; ++i)
            if (sira_[i].serbest) {
                sira_[i].yerinde = tutan.contains(i);
                sira_[i].atla = !sira_[i].yerinde;
            }
    }

    bool birebirTur(int i, const QJsonObject& b) const
    {
        return agac_.b[i].tur == b.value(u"type"_s).toString() && agac_.b[i].hiza == hizaNormal(b.value(u"align"_s).toString());
    }

    // ---- 8. Bütçe: üst düzey sırayla, her bölüm başının ardından o bölümün kitap metni ----
    void isleriDagit()
    {
        int zincir = 0;   // ardışık eklenen üst düzey bloklar (aynı ekleme işlemi)
        for (int i = 0; i < sira_.size(); ++i) {
            Oge& o = sira_[i];
            if (o.atla) continue;   // sıradan çıkmış serbest öge: iş yok
            int bedel = 0;
            if (!o.yeni.isEmpty()) {
                if (!(i > 0 && !sira_[i - 1].yeni.isEmpty() && sira_[i - 1].yapildi)) zincir = 0;
                const int n = int(o.yeni.size());
                const int islem = zincir == 0 ? (n - 1) / SayfaYazici::BLOK_SINIRI + 1
                                              : (zincir + n - 1) / SayfaYazici::BLOK_SINIRI - (zincir - 1) / SayfaYazici::BLOK_SINIRI;
                bedel = n + agirlik_ * islem;
            } else if (!o.yerinde) {
                bedel = agirlik_;
            }
            if (!o.guncelleme.isEmpty()) bedel += agirlik_;
            o.yapildi = harca(bedel);
            if (o.yapildi && !o.yeni.isEmpty()) zincir += int(o.yeni.size());
            if (o.tur == OgeTuru::Bas) bolumIsleri(o.bolum);
        }
        // Başlıklar: bölümün içeriği tamamlanınca (toggle'da başka bölümün bloğu kalmayınca) güncellenir.
        basGuncellenir_.fill(false, P_);
        basErtelendi_.fill(false, P_);
        for (int p = 0; p < P_; ++p) {
            if (basMevcut_[p] < 0 || !baslikDegisti(p)) continue;
            if (!bolumTamam(p) || !serbestHarca(agirlik_)) {
                basErtelendi_[p] = true;
                sonuc_.eksik = true;
                continue;
            }
            basGuncellenir_[p] = true;
        }
        gunlukIsleri();
        silinecekleriSec();
    }

    // 📖 günlüğünün işleri (kalan bütçeyle; sıraya bağlı değil): var olan blokların güncellemesi ve, günlük sayfada varken,
    // eksik blokların eklenmesi (ardışık eksikler bir ekleme: önceki günlük bloğunun ardına; eksik başlık ilk var olan ayın
    // önüne). Günlük sayfada hiç yokken bloklar üst düzey sıranın yeni ögeleridir (bütçesi orada harcandı).
    void gunlukIsleri()
    {
        bool sayfadaVar = false;
        for (GunlukOgesi& o : gunluk_) {
            if (o.oge >= 0) {
                o.eklendi = sira_[o.oge].yapildi;
                if (!o.eklendi) o.id.clear();
            } else if (o.blok >= 0) {
                sayfadaVar = true;
                o.guncellendi = o.guncelle && serbestHarca(agirlik_);
            }
        }
        if (!sayfadaVar) return;
        for (qsizetype a = 0; a < gunluk_.size();) {
            if (gunluk_[a].blok >= 0) {
                ++a;
                continue;
            }
            qsizetype b = a;
            while (b < gunluk_.size() && gunluk_[b].blok < 0) ++b;
            if (serbestHarca(int(b - a) + agirlik_))
                for (qsizetype k = a; k < b; ++k) {
                    gunluk_[k].id = yeniKimlik();
                    gunluk_[k].eklendi = true;
                }
            a = b;
        }
    }

    void bolumIsleri(int p)
    {
        if (ters_[p]) {
            if (grupSonu_[p] != p) return;   // grup son bölümünde, sondan başa
            for (int q = p; q >= grupBasi_[p]; --q) {
                int zincir = 0;
                for (int k = int(cocuklar_[q].size()) - 1; k >= 0; --k)
                    cocukIsi(q, k, zincir, q == p && k == int(cocuklar_[q].size()) - 1 && sonErtelenir_[q]);
            }
            if (grupBasi_[p] > 0) ertelenmisGuncelleme(grupBasi_[p] - 1);
            return;
        }
        const int n = int(cocuklar_[p].size());
        int zincir = 0;
        for (int k = 0; k < n; ++k) {
            cocukIsi(p, k, zincir, k == n - 1 && sonErtelenir_[p]);
            if (k == 0 && p > 0) ertelenmisGuncelleme(p - 1);
        }
        if (n == 0 && p > 0) ertelenmisGuncelleme(p - 1);
    }

    void cocukIsi(int p, int k, int& zincir, bool guncellemeErtelenir)
    {
        Cocuk& c = cocuklar_[p][k];
        const int e = eslesen_[c.xi];
        const int bedel = e < 0 ? 1 + (zincir % SayfaYazici::BLOK_SINIRI == 0 ? agirlik_ : 0) : agirlik_ * int(!c.yerinde);
        c.yapildi = harca(bedel);
        zincir = e < 0 && c.yapildi ? zincir + 1 : 0;
        if (!guncellemeErtelenir) c.guncellendi = c.guncelle && c.yapildi && harca(agirlik_);
    }

    void ertelenmisGuncelleme(int p)
    {
        if (!sonErtelenir_[p]) return;
        Cocuk& c = cocuklar_[p].last();
        c.guncellendi = c.guncelle && c.yapildi && harca(agirlik_);
    }

    bool baslikDegisti(int p) const
    {
        const int b = basMevcut_[p];
        const Istenen& x = istenen_[p];
        const auto* kaynak = kaynaklar_[basKaynagi_[p]].b;
        const QString id = kimlik(b);
        const QString kayitli = kaynak->uretimOzet.value(id);
        const bool uretim = (kayitli.isEmpty() ? agac_.b[b].metin != x.bas.value(u"text"_s).toString() : kayitli != x.basOzet)
            || !birebirTur(b, x.bas);
        return uretim || elleDegisti(b, x.bas.value(u"text"_s).toString(), kaynak->metinOzet.value(id));
    }

    // Bölümün bütün kitap metni yerinde (ya da bu işte yerine gidiyor) ve toggle'ında başka bölümün bloğu kalmıyor.
    bool bolumTamam(int p) const
    {
        for (const Cocuk& c : cocuklar_[p])
            if (!c.yapildi || (c.guncelle && !c.guncellendi)) return false;
        const int T = basMevcut_[p];
        if (T < 0) return true;
        for (const int ch : agac_.cocuklar[T]) {
            if (okurRef(ch).tur != OkurTuru::Metin || !hedefBolum_.contains(ch)) continue;
            const int q = hedefBolum_.value(ch);
            if (q != p && !cocuklar_[q][cocukSirasi_.value(ch)].yapildi) return false;
        }
        return true;
    }

    // ---- 9. Silinecekler: kullanılmayan Okur blokları, aşağıdan yukarı; içinde kalacak blok olmayanlar ----
    void silinecekleriSec()
    {
        QList<int> aday;
        for (int i = 0; i < agac_.b.size(); ++i) {
            if (!okurMu(i)) continue;
            const OkurRef r = okurRef(i);
            bool kullanilir = false;
            switch (r.tur) {
            case OkurTuru::YerBaslik:
            case OkurTuru::YerListe: kullanilir = yerTutulur_ && (i == yerBas_ || i == yerListe_); break;
            case OkurTuru::Bas: kullanilir = kaynaklar_[r.kaynak].atanan >= 0; break;
            case OkurTuru::Metin: kullanilir = hedefBolum_.contains(i); break;
            case OkurTuru::KelimeBaslik:
            case OkurTuru::KelimeListe: kullanilir = kelimeKoru_ || kelimeKullanilan_.contains(i); break;
            case OkurTuru::GunlukBaslik:
            case OkurTuru::GunlukAy: kullanilir = gunlukTutulan_.contains(i); break;
            case OkurTuru::Diger: break;
            }
            if (!kullanilir) aday << i;
        }
        // Çocuk bu işte dışarı çıkıyor mu (taşınan kitap metni, not alanına giden blok, silinen Okur bloğu).
        auto ayrilir = [&](int ch) {
            if (silinir_.contains(ch)) return true;
            if (okurRef(ch).tur == OkurTuru::Metin && hedefBolum_.contains(ch))
                return cocuklar_[hedefBolum_.value(ch)][cocukSirasi_.value(ch)].yapildi;
            if (ogesi_.contains(ch)) return sira_[ogesi_.value(ch)].yapildi;
            return false;
        };
        for (qsizetype a = aday.size() - 1; a >= 0; --a) {
            const int i = aday[a];
            bool bos = true;
            for (const int ch : agac_.cocuklar[i]) bos = bos && ayrilir(ch);
            if (!bos) {
                sonuc_.eksik = true;
                continue;
            }
            if (!serbestHarca(agirlik_)) continue;
            silinir_.insert(i);
            silmeSirasi_ << i;
        }
    }

    // ---- 10. İşlemler: eklemeler (yerine), taşımalar, güncellemeler, silmeler ----
    void islemleriYaz()
    {
        // Değişmez: "sabit" ögeler (yerinde kalanlar + bu işte eklenenler) her an kendi aralarında doğru sıradadır.
        // Eklemeler taşımalardan önce yapıldığı için sonraki ekleme ve taşımalar eklenenleri de görmeli; yalnız
        // yerinde kalanlara bakan çapa, az önce eklenen metnin yanlış yanına düşer ("2, 1, 3" sırası).
        auto sabit = [&](int j) { return sira_[j].yerinde || (!sira_[j].yeni.isEmpty() && sira_[j].yapildi); };
        // Üst düzey: ardışık yapılmış yeni ögeler bir ekleme; hedef: önceki sabit öge, yoksa sonraki yerinde (sonraki
        // yeniler henüz eklenmedi), yoksa son.
        auto oncekiSabit = [&](int i) {
            for (int j = i - 1; j >= 0; --j)
                if (sabit(j)) return j;
            return -1;
        };
        auto sonrakiYerinde = [&](int i) {
            for (int j = i; j < sira_.size(); ++j)
                if (sira_[j].yerinde) return j;
            return -1;
        };
        for (int i = 0; i < sira_.size();) {
            if (sira_[i].yeni.isEmpty() || !sira_[i].yapildi) {
                ++i;
                continue;
            }
            QList<QJsonArray> grup;
            int j = i;
            for (; j < sira_.size() && !sira_[j].yeni.isEmpty() && sira_[j].yapildi; ++j) grup << sira_[j].yeni;
            QJsonObject capa;
            if (const int a = oncekiSabit(i); a >= 0)
                capa = sonrasina(sira_[a].sonId());
            else if (const int b = sonrakiYerinde(j); b >= 0)
                capa = oncesine(sira_[b].id);
            else
                capa = belgede(u"last"_s);
            eklemeleriYaz(&ekleme_, capa, grup);
            i = j;
        }
        // Üst düzey taşımalar: öncülünün ardına (öncüller bu işte yerindedir: bütçe sırayla).
        int ilkSabit = -1;
        for (int i = 0; i < sira_.size() && ilkSabit < 0; ++i)
            if (sabit(i)) ilkSabit = i;
        for (int i = 0; i < sira_.size(); ++i) {
            const Oge& o = sira_[i];
            if (o.yapildi && !o.guncelleme.isEmpty()) guncelleme_ << o.guncelleme;
            if (!o.yapildi || o.yerinde || !o.yeni.isEmpty()) continue;
            QJsonObject op{{OP, u"move_block"_s}, {ID, o.id}};
            int oncul = i - 1;
            while (oncul >= 0 && sira_[oncul].atla) --oncul;   // sıradan çıkmış serbest öge öncül olmaz
            if (oncul >= 0)
                op = birlestir(op, sonrasina(sira_[oncul].sonId()));
            else if (ilkSabit >= 0)
                op = birlestir(op, oncesine(sira_[ilkSabit].id));
            else
                op = birlestir(op, belgede(u"first"_s));
            tasima_ << op;
        }
        // Kitap metni, bölüm bölüm.
        for (int p = 0; p < P_; ++p) {
            if (basMevcut_[p] < 0 && !sira_[basOgesi_[p]].yapildi) continue;
            const QString T = basKimlik_[p];
            QList<Cocuk>& l = cocuklar_[p];
            QList<int> yer;   // yerinde ya da bu işte yerine giden, plan sırasıyla
            for (int k = 0; k < l.size(); ++k)
                if (l[k].yerinde || l[k].yapildi) yer << k;
            for (const int k : yer)
                if (eslesen_[l[k].xi] < 0) l[k].id = yeniKimlik();
            auto cocukSabit = [&](int a) { return l[yer[a]].yerinde || eslesen_[l[yer[a]].xi] < 0; };   // (yukarıdaki değişmez)
            // Eklemeler: ardışık yeniler bir grup; hedef önceki sabit blok, yoksa sonraki yerinde, yoksa toggle'ın sonu.
            for (int a = 0; a < yer.size();) {
                if (eslesen_[l[yer[a]].xi] >= 0) {
                    ++a;
                    continue;
                }
                int b = a;
                QList<QJsonArray> grup;
                for (; b < yer.size() && eslesen_[l[yer[b]].xi] < 0; ++b) {
                    QJsonObject o = beklenen(l[yer[b]].xi);
                    o.remove(u"indent"_s);
                    o[ID] = l[yer[b]].id;
                    grup << QJsonArray{o};
                }
                QJsonObject capa;
                for (int j = a - 1; j >= 0 && capa.isEmpty(); --j)
                    if (cocukSabit(j)) capa = sonrasina(l[yer[j]].id);
                for (int j = b; j < yer.size() && capa.isEmpty(); ++j)
                    if (l[yer[j]].yerinde) capa = oncesine(l[yer[j]].id);
                if (capa.isEmpty()) capa = icine(T, u"last"_s);
                eklemeleriYaz(&ekleme_, capa, grup);
                a = b;
            }
            int ilk = -1;
            for (int a = 0; a < yer.size() && ilk < 0; ++a)
                if (cocukSabit(a)) ilk = a;
            for (int a = 0; a < yer.size(); ++a) {
                const Cocuk& c = l[yer[a]];
                if (c.yerinde || eslesen_[c.xi] < 0) continue;
                QJsonObject op{{OP, u"move_block"_s}, {ID, c.id}};
                if (a > 0)
                    op = birlestir(op, sonrasina(l[yer[a - 1]].id));
                else if (ilk >= 0)
                    op = birlestir(op, oncesine(l[yer[ilk]].id));
                else
                    op = birlestir(op, icine(T, u"first"_s));
                tasima_ << op;
            }
            for (const int k : yer)
                if (l[k].guncellendi) guncelleme_ << guncellemeIslemi(l[k].id, beklenen(l[k].xi), agac_.b[eslesen_[l[k].xi]].tur);
        }
        for (int p = 0; p < P_; ++p)
            if (basGuncellenir_[p]) guncelleme_ << guncellemeIslemi(basKimlik_[p], istenen_[p].bas, agac_.b[basMevcut_[p]].tur);
        // 📖 günlüğü: var olanların yanına eklenenler (öbür eklemelerden sonra: üst düzey sıranın eklediği blok aynı çapanın
        // ardına önce düşer, günlük bloğu çapasının hemen yanında kalır) ve güncellemeler.
        for (qsizetype a = 0; a < gunluk_.size();) {
            if (gunluk_[a].oge >= 0 || gunluk_[a].blok >= 0 || !gunluk_[a].eklendi) {
                ++a;
                continue;
            }
            qsizetype b = a;
            QList<QJsonArray> grup;
            for (; b < gunluk_.size() && gunluk_[b].blok < 0 && gunluk_[b].eklendi; ++b) {
                QJsonObject o = gunluk_[b].hedef;
                o[ID] = gunluk_[b].id;
                grup << QJsonArray{o};
            }
            eklemeleriYaz(&ekleme_, a > 0 ? sonrasina(gunluk_[a - 1].id) : oncesine(gunluk_[b].id), grup);
            a = b;
        }
        for (const GunlukOgesi& o : std::as_const(gunluk_))
            if (o.guncellendi) guncelleme_ << guncellemeIslemi(o.id, o.hedef, agac_.b[o.blok].tur);
        ozellikleriYaz();
        for (const int i : silmeSirasi_) silme_ << QJsonObject{{OP, u"delete_block"_s}, {ID, kimlik(i)}};
        sonuc_.islemler << ekleme_ << tasima_ << guncelleme_ << silme_;
    }

    // Özellikler: elle değiştirilene bir daha yazılmaz. Karşılaştırma motorun okuma biçimine dayanıklı (ozellik_degeri, C2):
    // seçim tek öğeli ad dizisi okunur, tarih milisaniyesiz; başka sürümlerde milisaniyeli tarih, hiç okunmayan 0 ve false.
    // set_properties işlemini yürütücü bloklarla değil, kayıtla aynı PATCH'te gönderir (Görev 5 denetimi I1).
    void ozellikleriYaz()
    {
        using ozellik_degeri::ayniDeger;
        EslemeKaydi& yeni = sonuc_.yeniKayit;
        yeni.ozellikler = kayit_.ozellikler;
        yeni.elle = kayit_.elle;
        yeni.tasinan = kayit_.tasinan;   // süren çift birleştirmesi (CiftBirlestirici) kayıtla yaşar
        // Okuma verisinin özellikleri (Görev 5) istenenlere katılır. Eksik parçada (C7) bitirme, okuma sayısı ve Durum
        // yazılmaz: bitirmeler bu yazımda kayda da girmez.
        QJsonObject istenen = icerik_.ozellikler;
        if (okuma_)
            for (auto it = okuma_->ozellikler.begin(); it != okuma_->ozellikler.end(); ++it) istenen.insert(it.key(), it.value());
        if (eksikOkuma_)
            for (const QString& ad : SayfaYazici::EKSIK_KAYITTA_YAZILMAYANLAR) istenen.remove(ad);
        QJsonObject yazilacak;
        for (auto it = istenen.begin(); it != istenen.end(); ++it) {
            const QString ad = it.key();
            if (yeni.elle.contains(ad)) continue;
            const QJsonValue mevcut = ozellikler_.value(ad);
            const bool kayitli = kayit_.ozellikler.contains(ad);
            // Sayfadaki değer Okur'un şimdi yazacağı değerse çelişki yoktur (kesilmiş bir yazımın izi olabilir: I1;
            // KelimeYazici'deki kural).
            if (!ayniDeger(mevcut, it.value())
                && (kayitli ? !ayniDeger(mevcut, kayit_.ozellikler.value(ad)) : !ozellik_degeri::bos(mevcut))) {
                yeni.ozellikler.remove(ad);   // kullanıcı değiştirdi
                yeni.elle << ad;
                continue;
            }
            // Kayıtta olmayan ve sayfada hiç bulunmayan özellik boş değeriyle de (0, false) bir kez yazılır (KelimeYazici gibi).
            if (!ayniDeger(mevcut, it.value()) || (!kayitli && mevcut.isUndefined())) yazilacak.insert(ad, it.value());
            yeni.ozellikler.insert(ad, it.value());
        }
        if (!yazilacak.isEmpty()) guncelleme_ << QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, yazilacak}};
    }

    // ---- 11. Yeni kayıt: işin sonundaki sayfa ----
    void kaydiYaz()
    {
        EslemeKaydi& yeni = sonuc_.yeniKayit;
        // Bir bloğun kaydı: güncellemesi bekleyen blok eski özetleriyle (sonraki iş yine güncellesin), güncellenen
        // ve eklenen blokta okunan özet boş (yürütücü geri okur), dokunulmayanda şimdiki metnin özeti.
        auto ozetler = [&](QMap<QString, QString>* uretim, QMap<QString, QString>* metin, const QString& id, int i,
                           const QString& beklenenUretim, bool guncelle, bool yapildi, const QString& eskiUretim,
                           const QString& eskiMetin) {
            if (guncelle && !yapildi) {
                if (!eskiUretim.isEmpty()) uretim->insert(id, eskiUretim);
                if (!eskiMetin.isEmpty()) metin->insert(id, eskiMetin);
                return;
            }
            uretim->insert(id, beklenenUretim);
            if (!guncelle && i >= 0) metin->insert(id, EslemeKaydi::metinOzeti(agac_.b[i].metin));
        };
        if (yerImiIstenir_) {
            const int a = [&] {
                for (int i = 0; i < sira_.size(); ++i)
                    if (sira_[i].tur == OgeTuru::YerBaslik) return i;
                return -1;
            }();
            if (a >= 0 && a + 1 < sira_.size() && (sira_[a].yapildi || sira_[a].blok >= 0)) {
                auto& y = yeni.yerImleri;
                y.baslik = sira_[a].id;
                y.liste = sira_[a + 1].id;
                for (const auto& [o, hedef] : {std::pair{&sira_[a], yerBaslikBlogu_}, std::pair{&sira_[a + 1], yerListeBlogu_}})
                    ozetler(&y.uretimOzet, &y.metinOzet, o->id, o->blok, EslemeKaydi::uretimOzeti(hedef),
                        !o->guncelleme.isEmpty() || o->blok < 0, o->yapildi, kayit_.yerImleri.uretimOzet.value(o->id),
                        kayit_.yerImleri.metinOzet.value(o->id));
            }
        }
        QList<EslemeKaydi::Bolum> bekleyen;   // başı bu işte yazılamayan bölümlerin eşleşmiş blokları
        for (int p = 0; p < P_; ++p) {
            const Istenen& x = istenen_[p];
            const int b = basMevcut_[p];
            if (b < 0 && !sira_[basOgesi_[p]].yapildi) {
                // Bloklar başka toggle'larda bekler: kayıtta bu bölümün anahtarıyla, plan sırasıyla ("e"; eski
                // anahtarlarıyla kalsalar sonraki eşleme sıralarını karıştırırdı).
                EslemeKaydi::Bolum e;
                e.k = x.k;
                for (const Cocuk& c : cocuklar_[p]) {
                    const int m = eslesen_[c.xi];
                    if (m < 0) continue;
                    e.metin << c.id;
                    ozetler(&e.uretimOzet, &e.metinOzet, c.id, m, beklenenOzet(c.xi), c.guncelle, false,
                        kayitliUretim(m), kayitliMetin(m));
                }
                if (!e.metin.isEmpty()) bekleyen << e;
                continue;
            }
            EslemeKaydi::Bolum kb;
            kb.k = x.k;
            kb.notlar = x.notlar;
            kb.toggle = basKimlik_[p];
            if (b >= 0) {
                const auto* kaynak = kaynaklar_[basKaynagi_[p]].b;
                ozetler(&kb.uretimOzet, &kb.metinOzet, kb.toggle, b, x.basOzet, basGuncellenir_[p] || basErtelendi_[p],
                    basGuncellenir_[p], kaynak->uretimOzet.value(kb.toggle), kaynak->metinOzet.value(kb.toggle));
            } else {
                kb.uretimOzet.insert(kb.toggle, x.basOzet);
            }
            for (const Cocuk& c : cocuklar_[p]) {
                const int e = eslesen_[c.xi];
                if (e < 0 && !c.yapildi) continue;
                kb.metin << c.id;
                if (e < 0)
                    kb.uretimOzet.insert(c.id, beklenenOzet(c.xi));
                else
                    ozetler(&kb.uretimOzet, &kb.metinOzet, c.id, e, beklenenOzet(c.xi), c.guncelle, c.guncellendi,
                        kayitliUretim(e), kayitliMetin(e));
            }
            yeni.bolumler << kb;
        }
        // Notlar: kayıttakiler (içerikleri Task 6'nın) + bu işte eklenenler.
        for (auto it = kayit_.notlar.cbegin(); it != kayit_.notlar.cend(); ++it) {
            yeni.notlar.insert(it.key(), *it);
            bool var = false;
            for (const QString& id : it->bloklar) var = var || agac_.bul(id) >= 0;
            if (!var) sonuc_.silinenNotlar << it.key();
        }
        for (const Oge& o : sira_) {
            if (!o.yapildi) continue;
            if (o.tur == OgeTuru::YeniNot) yeni.notlar.insert(o.notAnahtari, yeniNotlar_.value(o.notAnahtari));
            if (o.tur == OgeTuru::Etiket) sonuc_.etiketler << o.id;
        }
        // 🔤 listesi ve kitap metninde yazılan bağlantılar.
        {
            auto& kl = yeni.kelimeler;
            kl.nesneler = yazilanNesneler_;
            if (kelimeKoru_) {   // kayıttaki 🔤, sayfada kalanlarıyla, özetleriyle aynen
                const auto& eski = kayit_.kelimeler;
                auto kalan = [&](const QString& id) {
                    if (id.isEmpty() || agac_.bul(id) < 0) return QString();
                    if (eski.uretimOzet.contains(id)) kl.uretimOzet.insert(id, eski.uretimOzet.value(id));
                    if (eski.metinOzet.contains(id)) kl.metinOzet.insert(id, eski.metinOzet.value(id));
                    return id;
                };
                kl.baslik = kalan(eski.baslik);
                for (const QString& id : eski.liste) kl.liste << kalan(id);
                while (!kl.liste.isEmpty() && kl.liste.last().isEmpty()) kl.liste.removeLast();
            } else if (kelimeIstenir_ && kelimeOgesi_ >= 0) {
                const auto& eski = kayit_.kelimeler;
                auto kaydet = [&](const Oge& o, const QJsonObject& hedef) -> QString {
                    if (!o.yapildi && o.blok < 0) return {};   // eklenemedi: yeri boş kalır
                    ozetler(&kl.uretimOzet, &kl.metinOzet, o.id, o.blok, EslemeKaydi::uretimOzeti(hedef),
                        !o.guncelleme.isEmpty() || o.blok < 0, o.yapildi, eski.uretimOzet.value(o.id), eski.metinOzet.value(o.id));
                    return o.id;
                };
                kl.baslik = kaydet(sira_[kelimeOgesi_], kelimeBaslikBlogu_);
                int j = 0;
                for (int i = kelimeOgesi_ + 1; i < sira_.size() && j < kelimeParagraflari_.size(); ++i)
                    if (sira_[i].tur == OgeTuru::KelimeListe) kl.liste << kaydet(sira_[i], kelimeParagraflari_[j++]);
                while (!kl.liste.isEmpty() && kl.liste.last().isEmpty()) kl.liste.removeLast();
            }
        }
        gunluguKaydet();
        // Sayfada kalan, yeni kayda girmeyen Okur blokları "e" altında (sonraki iş kullanır ya da siler).
        yeni.eski << bekleyen;
        QSet<QString> sahipli{yeni.yerImleri.baslik, yeni.yerImleri.liste, yeni.kelimeler.baslik, yeni.gunluk.baslik};
        for (const QString& id : yeni.kelimeler.liste) sahipli.insert(id);
        for (const auto& a : std::as_const(yeni.gunluk.aylar)) sahipli.insert(a.blok);
        sahipli.unite(gunlukKorunan_);
        for (const auto* l : {&yeni.bolumler, &yeni.eski})
            for (const auto& kb : *l) {
                sahipli.insert(kb.toggle);
                for (const QString& m : kb.metin) sahipli.insert(m);
            }
        QHash<int, int> kaynagin;   // kaynak → yeni.eski indisi
        EslemeKaydi::Bolum diger;
        diger.k = DIGER_ANAHTARI;
        for (int i = 0; i < agac_.b.size(); ++i) {
            if (!okurMu(i) || silinir_.contains(i) || sahipli.contains(kimlik(i))) continue;
            const OkurRef r = okurRef(i);
            const QString id = kimlik(i);
            if (r.kaynak < 0 || r.tur == OkurTuru::Diger) {
                diger.metin << id;
                continue;
            }
            const auto* kb = kaynaklar_[r.kaynak].b;
            if (!kaynagin.contains(r.kaynak)) {
                kaynagin.insert(r.kaynak, int(yeni.eski.size()));
                EslemeKaydi::Bolum e;
                e.k = kb->k;
                yeni.eski << e;
            }
            EslemeKaydi::Bolum& e = yeni.eski[kaynagin.value(r.kaynak)];
            if (r.tur == OkurTuru::Bas)
                e.toggle = id;
            else
                e.metin << id;
            if (kb->uretimOzet.contains(id)) e.uretimOzet.insert(id, kb->uretimOzet.value(id));
            if (kb->metinOzet.contains(id)) e.metinOzet.insert(id, kb->metinOzet.value(id));
        }
        if (!diger.metin.isEmpty()) yeni.eski << diger;
    }

    // Yeni kayıtta 📖 günlüğü ve bitirmeler. Okunamayan ay girdileri aynen (A3-8). Günlüğe dokunulmuyorsa (okuma verisi yok,
    // eksik parça) kayıttakiler aynen. Değilse: birleşik katkılar ay ay (bloğu olmayan ay da: süresi eşiğin altında kalan gün
    // kaybolmasın), istenen blokların kimlik ve özetleri (eklenemeyenin yeri boş; güncellemesi bekleyen eski özetleriyle),
    // istenmeyip sayfada kalan blok kayıtta olduğu gibi.
    void gunluguKaydet()
    {
        EslemeKaydi& yeni = sonuc_.yeniKayit;
        const auto& eski = kayit_.gunluk;
        if (gunlukKoru_) {
            yeni.gunluk = eski;
            yeni.bitirmeler = kayit_.bitirmeler;
            return;
        }
        auto& g = yeni.gunluk;
        g.okunamayan = eski.okunamayan;
        yeni.bitirmeler = okuma_->bitirmeler;
        for (auto it = okuma_->katkilar.cbegin(); it != okuma_->katkilar.cend(); ++it) {
            const QString ay = it.key().left(7);
            // Kayda yalnız geri okunabilecek gün girer (yyyy-MM-dd); okunamayan ayın girdisine dokunulmaz.
            if (it->isEmpty() || it.key().size() != 10 || !QDate::fromString(it.key(), u"yyyy-MM-dd"_s).isValid()
                || eski.okunamayan.contains(ay))
                continue;
            g.aylar[ay].katkilar.insert(it.key().mid(8), *it);
        }
        const auto blokYaz = [&](const GunlukOgesi& o, QString* blok, QString* uretim, QString* metin, const QString& eskiUretim,
                                 const QString& eskiMetin) {
            if (o.blok < 0 && !o.eklendi) return;   // eklenemedi: yeri boş kalır, sonraki iş ekler
            *blok = o.id;
            if (o.blok >= 0 && o.guncelle && !o.guncellendi) {   // güncellemesi bekliyor: eski özetleriyle
                *uretim = eskiUretim;
                *metin = eskiMetin;
                return;
            }
            *uretim = EslemeKaydi::uretimOzeti(o.hedef);
            if (o.blok >= 0 && !o.guncelle) *metin = EslemeKaydi::metinOzeti(agac_.b[o.blok].metin);   // değilse yürütücü geri okur
        };
        for (const GunlukOgesi& o : std::as_const(gunluk_)) {
            if (o.ay.isEmpty()) {
                blokYaz(o, &g.baslik, &g.baslikUretim, &g.baslikMetin, eski.baslikUretim, eski.baslikMetin);
            } else {
                const auto e = eski.aylar.value(o.ay);
                auto& a = g.aylar[o.ay];
                blokYaz(o, &a.blok, &a.uretimOzet, &a.metinOzet, e.uretimOzet, e.metinOzet);
            }
        }
        // İstenmeyen ama sayfada kalan (altında blok olan) kayıtlı blok: kayıtta olduğu gibi.
        const auto kaldi = [&](const QString& id) {
            const int i = id.isEmpty() ? -1 : agac_.bul(id);
            return i >= 0 && gunlukTutulan_.contains(i) && gunlukTuru(okurRef(i).tur) && !gunlukKorunan_.contains(id);
        };
        if (g.baslik.isEmpty() && gunluk_.isEmpty() && kaldi(eski.baslik)) {
            g.baslik = eski.baslik;
            g.baslikUretim = eski.baslikUretim;
            g.baslikMetin = eski.baslikMetin;
        }
        for (auto it = eski.aylar.cbegin(); it != eski.aylar.cend(); ++it) {
            if (!kaldi(it->blok) || gunlukAyi_.value(it->blok) != it.key()) continue;
            const bool istenir = std::any_of(gunluk_.cbegin(), gunluk_.cend(), [&](const GunlukOgesi& o) { return o.ay == it.key(); });
            if (istenir) continue;
            auto& a = g.aylar[it.key()];
            a.blok = it->blok;
            a.uretimOzet = it->uretimOzet;
            a.metinOzet = it->metinOzet;
        }
        g.aylar.removeIf([](const std::pair<const QString&, const EslemeKaydi::GunlukAyiKaydi&>& a) {
            return a.second.blok.isEmpty() && a.second.katkilar.isEmpty();
        });
    }
};

}  // namespace

SayfaYazimi SayfaYazici::hesapla(const KitapSayfasiPlani& plan, const EslemeKaydi& kayit, const QJsonArray& mevcutBloklar,
    const IcerikKaynagi& icerik, const QJsonObject& mevcutOzellikler, int blokButcesi)
{
    return Hesap(plan, kayit, mevcutBloklar, icerik, mevcutOzellikler, blokButcesi).calistir();
}

// -------------------------------------------------------------------------------------------------------------
// Yarıda kalan eklemelerin yerel izi (YerelDefter "yetim").
//
//   {"b":[["<id>","<üretim özeti|''>","<tür: b|m|e|~>","<bölüm anahtarı>","<ebeveyn>","<imza>","<?: şüpheli>"],…],
//    "n":{"i":"<ebeveyn|''>","a":"<öncül|''>","u":[…],"t":[…],"k":[…],"d":["<imza>",…]}}   // süren ekleme
//
// "b": eklendiği bilinen bloklar — kayda girene dek Okur'undur. Tür "b": bölüm başı (aynı başlangıçlı bölüme yeniden
// kullanılır), "m": bölümün kitap metni (eşlemeye girer), "e": etiket (ardından kullanıcı bloğu geliyorsa
// kullanıcıya bırakılır, yoksa silinir), "k": 🔤 bloğu (bölüm alanında paragraf sırası, başlık -1; kayıttaki yeri boşsa
// oraya girer ve yeniden kullanılır, niyetle bulunan kullanıcınındır), "g": 📖 bloğu (bölüm alanında ay `yyyy-MM`, başlık
// boş; kayıttaki yeri boşsa oraya girer; niyetle bulunan, bölüm başı gibi, yalnız istenen blokla birebirse kullanılır),
// "~": yalnız silinir (not, yer imi). Kesin bloklar
// (motor kimliği döndürdü) yalnız hâlâ eklendikleri ebeveyndeyse ve imzaları tutuyorsa sahiplenilir (başka cihaz ya
// da kullanıcı taşımış/değiştirmişse kullanıcınındır).
// "n": yanıtı gelmemiş ekleme (motor uygulamış olabilir). İsteğin uygulanmadığı kesinse (istemci meşgul, 4xx) hemen
// silinir. Sonraki yazım `i`'nin çocuklarında TAM `a`'nın ardında tür + harf/rakam imzası birebir tutan ardışık
// bloklar bulursa onları "şüpheli" sayar: yalnız beklenen blokla birebir tutarsa yeniden kullanılır, asla silinmez ya
// da güncellenmez; not, yer imi, etiket hiç sahiplenilmez. Yanlış eşleşme en çok bir kopya bırakır, kullanıcı bloğuna
// dokunmaz.

namespace {

struct YetimBlok {
    QString id, uretim, tur, k, ebeveyn, imza;
    bool supheli = false;
};

// Motorun yazılanı kanonikleştirmesine dayanıklı imza: tür + metnin etiketsiz harf ve rakamları.
QString imza(const QString& tur, const QString& metin)
{
    static const QRegularExpression etiket(u"<[^>]*>"_s);
    QString m = metin;
    m.remove(etiket);
    QString s;
    for (const QChar c : m)
        if (c.isLetterOrNumber()) s += c.toLower();
    return ozet(tur + u'\x1f' + s, 12);
}

struct Yetim {
    QList<YetimBlok> bloklar;
    struct Niyet {
        QString iceri, oncul;
        QStringList uretim, tur, anahtar, imza;
    };
    std::optional<Niyet> niyet;

    bool bos() const { return bloklar.isEmpty() && !niyet; }

    YetimBlok* bul(const QString& id)
    {
        for (YetimBlok& x : bloklar)
            if (x.id == id) return &x;
        return nullptr;
    }
    void ekle(const YetimBlok& b)
    {
        if (YetimBlok* x = bul(b.id))
            *x = b;
        else
            bloklar << b;
    }

    static Yetim coz(const QString& metin)
    {
        Yetim y;
        const QJsonObject o = QJsonDocument::fromJson(metin.toUtf8()).object();
        for (const QJsonValue& v : o.value(u"b"_s).toArray()) {
            const QJsonArray a = v.toArray();
            if (!a.at(0).toString().isEmpty())
                y.bloklar << YetimBlok{a.at(0).toString(), a.at(1).toString(), a.at(2).toString(), a.at(3).toString(),
                    a.at(4).toString(), a.at(5).toString(), a.at(6).toString() == u"?"_s};
        }
        if (o.value(u"n"_s).isObject()) {
            const QJsonObject n = o.value(u"n"_s).toObject();
            Niyet nt;
            nt.iceri = n.value(u"i"_s).toString();
            nt.oncul = n.value(u"a"_s).toString();
            for (const auto& [ad, l] : {std::pair{u"u"_s, &nt.uretim}, std::pair{u"t"_s, &nt.tur}, std::pair{u"k"_s, &nt.anahtar},
                     std::pair{u"d"_s, &nt.imza}})
                for (const QJsonValue& v : n.value(ad).toArray()) *l << v.toString();
            const qsizetype k = nt.imza.size();
            if (k > 0 && nt.uretim.size() == k && nt.tur.size() == k && nt.anahtar.size() == k) y.niyet = nt;
        }
        return y;
    }

    QString yaz() const
    {
        if (bos()) return {};
        QJsonArray b;
        for (const YetimBlok& x : bloklar)
            b << QJsonArray{x.id, x.uretim, x.tur, x.k, x.ebeveyn, x.imza, x.supheli ? u"?"_s : QString()};
        QJsonObject o{{u"b"_s, b}};
        if (niyet)
            o.insert(u"n"_s, QJsonObject{{u"i"_s, niyet->iceri}, {u"a"_s, niyet->oncul},
                                 {u"u"_s, QJsonArray::fromStringList(niyet->uretim)},
                                 {u"t"_s, QJsonArray::fromStringList(niyet->tur)},
                                 {u"k"_s, QJsonArray::fromStringList(niyet->anahtar)},
                                 {u"d"_s, QJsonArray::fromStringList(niyet->imza)}});
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
};

// Bloğun ebeveyninin kimliği (üst düzey: boş).
QString ebeveynKimligi(const Agac& agac, int i)
{
    const int e = agac.b[i].ebeveyn;
    return e >= 0 ? agac.b[e].id : QString();
}

// Niyetteki eklemeyi sayfada arar: `iceri`'nin çocuklarında TAM `oncul`'ün ardında (öncülsüzse başta) imzası birebir
// tutan ardışık dizi.
QStringList niyetiBul(const Yetim::Niyet& n, const Agac& agac, const QSet<QString>& kayitli)
{
    QList<int> cocuklar;
    if (n.iceri.isEmpty()) {
        cocuklar = agac.ustler;
    } else {
        const int e = agac.bul(n.iceri);
        if (e < 0) return {};
        cocuklar = agac.cocuklar[e];
    }
    int bas = 0;
    if (!n.oncul.isEmpty()) {
        const int o = agac.bul(n.oncul);
        bas = o < 0 ? -1 : int(cocuklar.indexOf(o)) + 1;
        if (bas <= 0) return {};
    }
    const int k = int(n.imza.size());
    if (bas + k > cocuklar.size()) return {};
    QStringList l;
    for (int j = 0; j < k; ++j) {
        const SayfaBlogu& b = agac.b[cocuklar[bas + j]];
        if (kayitli.contains(b.id) || imza(b.tur, b.metin) != n.imza[j]) return {};
        l << b.id;
    }
    return l;
}

// Yetim izini sayfayla doğrular: niyeti arar (bulunanlar şüpheli), kesin blokları ebeveyn ve imzayla denetler.
void yetimiDogrula(Yetim* y, const Agac& agac, const QSet<QString>& kayitli)
{
    if (y->niyet) {
        const Yetim::Niyet& nt = *y->niyet;
        const QStringList bulunan = niyetiBul(nt, agac, kayitli);
        for (int j = 0; j < bulunan.size(); ++j) {
            YetimBlok b{bulunan[j], nt.uretim[j], nt.tur[j], nt.anahtar[j], nt.iceri, nt.imza[j], true};
            if (YetimBlok* x = y->bul(b.id)) {
                // Türü niyetten; kesinliği izden: kimliği motordan bilinen (sayısı tutmayan yanıt) kesin kalır, önceki
                // denemede de yalnız niyetle bulunmuş olan şüpheli kalır (art arda iki belirsiz kesinti).
                b.supheli = x->supheli;
                *x = b;
            } else if (b.tur == u"b"_s || b.tur == u"m"_s || b.tur == u"g"_s) {
                y->bloklar << b;   // not, yer imi, etiket: niyetle bulunan kullanıcınındır
            }
        }
        y->niyet.reset();
    }
    y->bloklar.removeIf([&](const YetimBlok& b) {
        if (b.supheli) return false;
        const int i = agac.bul(b.id);
        if (i < 0 || ebeveynKimligi(agac, i) != b.ebeveyn) return true;
        return !b.imza.isEmpty() && imza(agac.b[i].tur, agac.b[i].metin) != b.imza;
    });
}

// Sayfanın düzeni değişince (yeni bölüm başı, bölümle taşınan kullanıcı bloğu) notun kayıtlı komşuları: yerini Okur'un
// değiştirdiği eski yazı, notun yanına kullanıcının sonradan yazdığı satır sanılmasın. Kullanıcının henüz eşitlenmemiş yeni
// satırı da eski komşu diye yazılmasın.
void komsulariTasi(EslemeKaydi::Not* n, const Agac& once, const Agac& sonra, const QSet<QString>& okurun)
{
    if (n->komsu.size() != 2) return;
    const QList<int> a = notSatirlari(once, n->bloklar), z = notSatirlari(sonra, n->bloklar);
    if (a.isEmpty() || z.isEmpty()) {
        n->komsu.clear();
        return;
    }
    for (const int yon : {-1, 1}) {
        QString& komsu = n->komsu[yon > 0];
        const auto eski = komsuyaKadar(once, yon > 0 ? a.last() : a.first(), yon, komsu);
        if (!eski) {
            komsu = EslemeKaydi::BILINMEYEN_KOMSU;
            continue;
        }
        const int satir = yon > 0 ? z.last() : z.first(), bitisik = sonra.kardes(satir, yon);
        const QString id = bitisik < 0 ? QString() : sonra.b[bitisik].id;
        if (eski->isEmpty() && (bitisik < 0 || okurun.contains(id) || once.bul(id) >= 0)) {
            komsu = id;
            continue;
        }
        QSet<QString> bilinen;
        for (const int i : *eski) bilinen.insert(once.b[i].id);
        const auto yeni = komsuyaKadar(sonra, satir, yon, komsu);
        if (!yeni || std::any_of(yeni->begin(), yeni->end(), [&](int i) {
                const QString& x = sonra.b[i].id;
                return !bilinen.contains(x) && once.bul(x) >= 0;
            }))
            komsu = EslemeKaydi::BILINMEYEN_KOMSU;
    }
}

// Yetim 🔤 bloğunun kayıttaki yeri ("-1": başlık, "<j>": j. paragraf); dolu ya da geçersizse nullptr. G6 R3 (dal sonu): yerdeki
// kimlik sayfada yoksa (kullanıcı silmiş) yer boş sayılır; yoksa yeni blok '~'ye düşer, sonraki iş aynı yere bir daha yazar.
QString* kelimeYeri(EslemeKaydi::Kelimeler* kl, const QString& sira, const Agac& agac)
{
    bool tamam = false;
    const int j = sira.toInt(&tamam);
    if (!tamam || j < -1 || j >= 100000) return nullptr;
    const auto bos = [&](const QString& id) { return id.isEmpty() || agac.bul(id) < 0; };
    if (j == -1) return bos(kl->baslik) ? &kl->baslik : nullptr;
    while (kl->liste.size() <= j) kl->liste << QString();
    return bos(kl->liste[j]) ? &kl->liste[j] : nullptr;
}

// Yetim 📖 bloğunun kayıttaki yeri (ay boş: başlık). Yer doluysa (kimliği sayfada duran blok), ay geçersizse ya da ayın
// girdisi okunamıyorsa (A3-8: o girdiye dokunulmaz) false. Girerse üretim özeti yetimden, metin özeti boş.
bool gunlukYerineKoy(EslemeKaydi::Gunluk* g, const YetimBlok& b, const Agac& agac)
{
    const auto bos = [&](const QString& id) { return id.isEmpty() || agac.bul(id) < 0; };
    if (b.k.isEmpty()) {
        if (!bos(g->baslik)) return false;
        g->baslik = b.id;
        g->baslikUretim = b.uretim;
        g->baslikMetin.clear();
        return true;
    }
    if (!gecerliAy(b.k) || g->okunamayan.contains(b.k)) return false;
    if (g->aylar.contains(b.k) && !bos(g->aylar[b.k].blok)) return false;
    auto& a = g->aylar[b.k];
    a.blok = b.id;
    a.uretimOzet = b.uretim;
    a.metinOzet.clear();
    return true;
}

// Yetim blokları kayda katar ("e" altında): bölüm başları kendi anahtarlarıyla, kitap metni bölümüne göre (eklenme
// sırasıyla), 🔤 ve 📖 blokları kayıttaki boş yerlerine (yeri doluysa '~' gibi), gerisi '~'. Şüpheliler kaydın `supheli`
// kümesine. Etiket ("e" türü): ardından bir kullanıcı bloğu geliyorsa (taşıma yapılmış) artık kullanıcınındır,
// bırakılır; yoksa (taşıma yarıda kaldı) sahipsiz, silinir.
void yetimleriKat(EslemeKaydi* k, const Yetim& y, const Agac& agac)
{
    const QSet<QString> kayitli = k->kimlikler();
    QSet<QString> okurun = kayitli;
    for (const YetimBlok& b : y.bloklar)
        if (!b.supheli) okurun.insert(b.id);
    auto etiketBirakilir = [&](const QString& id) {
        const int i = agac.bul(id);
        if (i < 0) return false;
        const int e = agac.b[i].ebeveyn;
        const QList<int>& kardesler = e < 0 ? agac.ustler : agac.cocuklar[e];
        const qsizetype j = kardesler.indexOf(i) + 1;
        return j < kardesler.size() && !okurun.contains(agac.b[kardesler[j]].id);
    };
    QHash<QString, int> metinBolumu;
    EslemeKaydi::Bolum diger;
    diger.k = DIGER_ANAHTARI;
    for (const YetimBlok& b : y.bloklar) {
        if (kayitli.contains(b.id)) continue;
        if (b.supheli) k->supheli.insert(b.id);
        if (b.tur == u"e"_s) {
            if (!etiketBirakilir(b.id)) diger.metin << b.id;
        } else if (b.tur == u"b"_s && !b.k.isEmpty()) {
            EslemeKaydi::Bolum e;
            e.k = b.k;
            e.toggle = b.id;
            if (!b.uretim.isEmpty()) e.uretimOzet.insert(b.id, b.uretim);
            k->eski << e;
        } else if (QString* yer = b.tur == u"k"_s && !b.supheli ? kelimeYeri(&k->kelimeler, b.k, agac) : nullptr) {
            if (!yer->isEmpty()) k->kelimeler.uretimOzet.remove(*yer);   // sayfadan silinmiş eski blok
            *yer = b.id;   // 🔤: kayıttaki boş yerine (sonraki iş yeniden kullanır)
            if (!b.uretim.isEmpty()) k->kelimeler.uretimOzet.insert(b.id, b.uretim);
        } else if (b.tur == u"g"_s && gunlukYerineKoy(&k->gunluk, b, agac)) {
            // 📖: kayıttaki boş yerine (sonraki iş yeniden kullanır; şüpheliyse yalnız birebir tutarsa)
        } else if (b.tur == u"m"_s) {
            if (!metinBolumu.contains(b.k)) {
                metinBolumu.insert(b.k, int(k->eski.size()));
                EslemeKaydi::Bolum e;
                e.k = b.k;
                k->eski << e;
            }
            EslemeKaydi::Bolum& e = k->eski[metinBolumu.value(b.k)];
            e.metin << b.id;
            if (!b.uretim.isEmpty()) e.uretimOzet.insert(b.id, b.uretim);
        } else {
            diger.metin << b.id;
        }
    }
    if (!diger.metin.isEmpty()) k->eski << diger;
}

}  // namespace

QSet<int> SayfaYazici::yazilmisBolumler(const EslemeKaydi& kayit)
{
    static const QRegularExpression anahtar(u"^(\\d+)\\.(\\d+)-(\\d+)\\.(\\d+)$"_s);
    QSet<int> s;
    for (const auto* liste : {&kayit.bolumler, &kayit.eski})
        for (const EslemeKaydi::Bolum& b : *liste) {
            const auto m = anahtar.match(b.k);
            if (!m.hasMatch()) continue;   // okunmadı satırı ("u…") ya da bölümü bilinmeyen bloklar ("~")
            const int bas = m.capturedView(1).toInt();
            // Aralık son bölümün 0 ofsetinde bitiyorsa o bölümde metin yok (D11): okunmuş sayılmaz.
            const int son = m.capturedView(3).toInt() - (m.capturedView(4).toInt() == 0 ? 1 : 0);
            for (int i = bas; i <= son && i - bas < 100000; ++i) s.insert(i);
        }
    return s;
}

QSet<int> SayfaYazici::okunmusBolumler(const QSet<int>& yerel, const EslemeKaydi& kayit)
{
    QSet<int> s = yerel;
    s.unite(yazilmisBolumler(kayit));
    return s;
}

bool SayfaYazici::sayfayiYaz(SayfaHedefi& hedef, const KitapSayfasiPlani& plan, const IcerikKaynagi& icerik,
    const std::function<bool()>& yazimIzni, QString* hata, int blokButcesi, bool* devamVar, const YerelDefter* defter,
    bool* yeniSurum)
{
    return sayfayiYaz(hedef, PlanKurucu([&plan](const EslemeKaydi&) { return plan; }), icerik, yazimIzni, hata, blokButcesi,
        devamVar, defter, yeniSurum);
}

bool SayfaYazici::sayfayiYaz(SayfaHedefi& hedef, const PlanKurucu& planKur, const IcerikKaynagi& icerik,
    const std::function<bool()>& yazimIzni, QString* hata, int blokButcesi, bool* devamVar, const YerelDefter* defter,
    bool* yeniSurum)
{
    if (devamVar) *devamVar = false;
    if (yeniSurum) *yeniSurum = false;
    auto izinVar = [&] {
        if (yazimIzni && !yazimIzni()) {
            if (hata) *hata = u"Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)"_s;
            return false;
        }
        return true;
    };
    const auto okunan = hedef.oku(hata);
    if (!okunan) return false;
    const QJsonObject nesne = nesneGovdesi(*okunan);
    const QJsonObject ozellikler = nesne.value(u"properties"_s).toObject();
    const QJsonArray sayfaBloklari = nesne.value(u"blocks"_s).toArray();
    EslemeKaydi kayit = EslemeKaydi::parcalardan(ozellikler);
    if (kayit.yeniSurum) {
        // Başka bir cihazdaki daha yeni Okur yazmış: bu sürüm kaydı anlamaz, dokunmaz (iş kuyrukta kalır).
        if (yeniSurum) *yeniSurum = true;
        if (hata) *hata = GUNCELLE_HATASI;
        return false;
    }
    // A2-31 R2 (Görev 8): kayıt eksik parçalıyken (başka cihazın eşzamanlı yazımıyla karışmış; bir parçanın "kn"si görünmüyor)
    // kelime dizini tam olmayan cihaz başka cihazın kelime bağlantılarını ve 🔤'sünü koruyamaz: yazmaz, çağıran işi erteler.
    // Parçalar gelince ya da kelime aktarımı bitince (dizin tam) yazılır.
    // Kelime izi taşıyamayan kayıt (s:1, Aşama 1 biçimi) ertelenmez: Aşama 1'deki gibi yazılır ve onarılır (8a düzeltme 1,
    // m2). s:2'de eksik parça kelime bağlantılarını (kn) taşıyor olabilir: kelime izi görünmese de (taşınan notlar) ertelenir.
    // Sayfası bilinmeyen kelime varken dizin tam sayılmaz (A2-41).
    // R1-m3: eksik parça iki yazımın karışımı olabilir (baş parça s:1, görünen parçalar s:2 yazıcıdan kn ile): görünen kelime
    // verisi de iz sayılır.
    const bool kelimeIzi = kayit.okunanSurum >= 2 || !kayit.kelimeler.bos() || !kayit.tasinan.isEmpty();
    const bool dizinTam = icerik.kelimeDizinTam && !icerik.kelimeVerisiYok && !icerik.kelimeBilinmiyor;
    if (icerik.eksikKayitta && kayit.eksikParca && kelimeIzi && !dizinTam) {
        icerik.eksikKayitta();
        if (hata) *hata = u"sayfanın kaydı eksik görünüyor, kelime dizini tam değil: yazım ertelendi"_s;
        return false;
    }
    auto defterYaz = [&](const QString& ad, const QString& deger) {
        if (defter && defter->yaz) defter->yaz(ad, deger);
    };
    // Genel denetim I-2 (R3-m1, R2-m3): kapı kapalıyken uygulanıp yazılamamış kayıt, sayfanın kaydı o zamandan beri değişmediyse
    // taban olur (NotEsitleyici::esitle ile aynı kural). Yoksa bu yazım tabanı düşürür ve sonraki not eşitlemesi bayat tabanla
    // iki eki çoğaltır ya da yanlış "Önceki sürüm" ekler.
    if (defter && defter->oku && !kayit.bozuk && !kayit.eksikParca)
        if (const QJsonObject bekleyen = QJsonDocument::fromJson(defter->oku(KAYIT_BEKLER_DEFTERI).toUtf8()).object();
            !bekleyen.isEmpty() && bekleyen.value(u"t"_s).toString() == kayit.yaz())
            if (EslemeKaydi k = EslemeKaydi::coz(bekleyen.value(u"k"_s).toString()); !k.bozuk && !k.yeniSurum) kayit = std::move(k);
    // Bozuk kaydın aslı, üzerine yazılmadan önce yerelde (teşhis, kurtarma).
    if (kayit.bozuk) defterYaz(u"bozuk"_s, EslemeKaydi::parcalarMetni(ozellikler));

    // Yarıda kalmış eklemeler: kimliği bilinenler (yerlerindeyse) ve niyeti tutanlar (şüpheli) Okur'un.
    const Agac agac(sayfaBloklari);
    Yetim yetim = Yetim::coz(defter && defter->oku ? defter->oku(u"yetim"_s) : QString());
    const bool yetimVardi = !yetim.bos();
    if (yetimVardi) {
        yetimiDogrula(&yetim, agac, kayit.kimlikler());
        defterYaz(u"yetim"_s, yetim.yaz());
    }
    EslemeKaydi kayitIle = kayit;
    // Önceki yazım düzeni değiştirip kaydı yazamadan kesilmiş: notların kayıtlı komşuları artık tutmaz.
    const bool duzenVardi = defter && defter->oku && !defter->oku(DUZEN_DEFTERI).isEmpty();
    if (duzenVardi)
        for (auto& nt : kayitIle.notlar) nt.komsu.clear();
    yetimleriKat(&kayitIle, yetim, agac);
    // Yarım çift birleştirmenin kalana kopyaladığı notlar (kimliği bilinen ya da imleçle uygulandığı anlaşılan): kayda katılır,
    // yeniden yazılmaz (I3). Defteri birleştirme temizler.
    const QString ciftDefteri = defter && defter->oku ? defter->oku(CiftBirlestirici::DEFTER_ADI) : QString();
    if (!ciftDefteri.isEmpty()) CiftBirlestirici::defteriKat(ciftDefteri, &kayitIle, sayfaBloklari);
    // Kalmış çift birleştirme imleci: fazla arşivlenmiş (ya da yok) ise imleç silinir (kayıt sürümü 1'e dönebilir); defterdeki
    // girdileri (yukarıda kayda katıldı) kayıt yazılınca silinir.
    QSet<QString> oluFazlalar;
    if (icerik.fazlaYasiyor)
        for (const QString& f : kayit.tasinan.keys())
            if (!icerik.fazlaYasiyor(f)) {
                kayitIle.tasinan.remove(f);
                oluFazlalar.insert(f);
            }
    const auto ciftDefteriniTemizle = [&] {
        if (!oluFazlalar.isEmpty() && !ciftDefteri.isEmpty())
            defterYaz(CiftBirlestirici::DEFTER_ADI, CiftBirlestirici::defterdenSil(ciftDefteri, oluFazlalar));
    };
    // Bölümüyle birlikte kaybolmuş (ya da kaydı eksik okunmuş) notlar: kayıttan düşer, plan onları yeniden ekler.
    {
        const QSet<QString> kayitli = kayit.kimlikler();
        const bool bosaltilmis = std::none_of(kayitli.begin(), kayitli.end(), [&](const QString& id) { return agac.bul(id) >= 0; });
        // Bölümü sayfada olanlar; hiçbir bölümün listesinde olmayan not da (iki cihazın kayıt parçaları birleşince) yeniden
        // eklenir.
        QSet<QString> bolumuVar, bolumuYok;
        for (const auto& b : kayit.bolumler)
            for (const QString& n : b.notlar) (agac.bul(b.toggle) < 0 ? bolumuYok : bolumuVar).insert(n);
        bolumuVar.subtract(bolumuYok);
        for (auto it = kayit.notlar.cbegin(); it != kayit.notlar.cend(); ++it)
            if ((bosaltilmis || kayit.eksikParca || !bolumuVar.contains(it.key()))
                && std::none_of(it->bloklar.begin(), it->bloklar.end(), [&](const QString& id) { return agac.bul(id) >= 0; }))
                kayitIle.notlar.remove(it.key());
    }

    const KitapSayfasiPlani plan = planKur(kayit);
    const SayfaYazimi y = hesapla(plan, kayitIle, sayfaBloklari, icerik, ozellikler, blokButcesi);
    // Özellikler bloklarla değil, kayıtla AYNI PATCH'te yazılır (Görev 5 denetimi I1; KelimeYazici'deki gibi): arada
    // kesilen iş sayfada Okur'un kayıtsız değerini bırakmaz, sonraki koşu da onu "elle değişti" sayıp özelliği dondurmaz.
    QJsonObject ozellikSet;
    for (const QJsonObject& o : y.islemler)
        if (o.value(OP).toString() == u"set_properties"_s) {
            const QJsonObject set = o.value(u"set"_s).toObject();
            for (auto it = set.begin(); it != set.end(); ++it) ozellikSet.insert(it.key(), it.value());
        }
    // Kayıt yalnız değişen parçalarıyla ve iş başına bir kez yazılır (her yazım nesnenin geçmişine değerin tamamını
    // ekler).
    // Motor özellikli yamayı kesin reddederse (4xx: kullanıcı Durum'un seçeneğini silmiş ya da adını değiştirmiş) kayıt
    // özelliksiz yazılır: blok işlemleri uygulandı; kaydı yazılmayan blok sonraki işlerde sahipsiz kalır ve sayfada
    // ikilenirdi. Yazılmayan özellikler kayda girmez (p ve el eski hâlinde; yoksa sonraki iş onları "elle değişti" sayar)
    // ve iş düşer: kuyruk özellikleri yeniden dener. Belirsiz hatada (uygulanmış olabilir) özelliksiz kayıt yazılmaz.
    enum class KayitYazimi { Yazildi, Ozelliksiz, Yazilamadi };
    auto kayitYaz = [&](EslemeKaydi k) {
        QString h;
        const auto gonder = [&](QJsonObject set) {
            const QJsonObject parcalar = k.degisenParcalar(ozellikler);
            for (auto it = parcalar.begin(); it != parcalar.end(); ++it) set.insert(it.key(), it.value());
            if (set.isEmpty()) return true;
            return izinVar() && hedef.yamala(QJsonArray{QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, set}}}, &h);
        };
        if (gonder(ozellikSet)) return KayitYazimi::Yazildi;
        if (h.isEmpty()) return KayitYazimi::Yazilamadi;   // kapı kapalı (hata yazıldı)
        if (hata) *hata = h;
        if (ozellikSet.isEmpty() || !AnytypeIstemcisi::uygulanmadigiKesin(h)) return KayitYazimi::Yazilamadi;
        k.ozellikler = kayitIle.ozellikler;
        k.elle = kayitIle.elle;
        return gonder({}) ? KayitYazimi::Ozelliksiz : KayitYazimi::Yazilamadi;
    };
    if (y.islemler.isEmpty()) {   // özellik de yok: özelliksiz yazıma düşmez
        if (kayitYaz(y.yeniKayit) != KayitYazimi::Yazildi) return false;
        if (yetimVardi) defterYaz(u"yetim"_s, QString());   // sayfada kalmamış izler
        if (duzenVardi) defterYaz(DUZEN_DEFTERI, QString());
        ciftDefteriniTemizle();
        return true;
    }
    if (!izinVar()) return false;

    QHash<QString, QString> esle;   // yer tutucu → motor kimliği
    auto coz = [&](const QString& s) { return s.startsWith(YENI_ONEKI) ? esle.value(s) : s; };
    auto cozumle = [&](const QStringList& l) {
        QStringList r;
        for (const QString& s : l)
            if (const QString c = coz(s); !c.isEmpty()) r << c;
        return r;
    };
    auto haritaCoz = [&](const QMap<QString, QString>& m) {
        QMap<QString, QString> r;
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            if (const QString c = coz(it.key()); !c.isEmpty()) r.insert(c, it.value());
        return r;
    };
    auto kayitCoz = [&](EslemeKaydi k) {
        k.yerImleri.baslik = coz(k.yerImleri.baslik);
        k.yerImleri.liste = coz(k.yerImleri.liste);
        k.yerImleri.metinOzet = haritaCoz(k.yerImleri.metinOzet);
        k.yerImleri.uretimOzet = haritaCoz(k.yerImleri.uretimOzet);
        for (auto* l : {&k.bolumler, &k.eski})
            for (auto& b : *l) {
                b.toggle = coz(b.toggle);
                b.metin = cozumle(b.metin);
                b.metinOzet = haritaCoz(b.metinOzet);
                b.uretimOzet = haritaCoz(b.uretimOzet);
            }
        for (auto& n : k.notlar) n.bloklar = cozumle(n.bloklar);
        // 🔤 paragrafları yerleriyle (eklenemeyenin yeri boş).
        k.kelimeler.baslik = coz(k.kelimeler.baslik);
        for (QString& id : k.kelimeler.liste) id = coz(id);
        while (!k.kelimeler.liste.isEmpty() && k.kelimeler.liste.last().isEmpty()) k.kelimeler.liste.removeLast();
        k.kelimeler.metinOzet = haritaCoz(k.kelimeler.metinOzet);
        k.kelimeler.uretimOzet = haritaCoz(k.kelimeler.uretimOzet);
        // 📖 günlüğü (eklenemeyenin yeri boş; okunamayan ay girdileri aynen).
        k.gunluk.baslik = coz(k.gunluk.baslik);
        for (auto& a : k.gunluk.aylar) a.blok = coz(a.blok);
        return k;
    };

    // Yer tutucunun yetim türü ve bölümü: bölüm başı "b", kitap metni "m", 🔤 "k" (bölüm yerine paragraf sırası, başlık
    // -1), 📖 "g" (bölüm yerine ay, başlık boş), gerisi '~'.
    QHash<QString, std::pair<QString, QString>> tutucuTuru;
    for (const auto& b : y.yeniKayit.bolumler) {
        tutucuTuru.insert(b.toggle, {u"b"_s, b.k});
        for (const QString& m : b.metin) tutucuTuru.insert(m, {u"m"_s, b.k});
    }
    tutucuTuru.insert(y.yeniKayit.kelimeler.baslik, {u"k"_s, u"-1"_s});
    for (int j = 0; j < y.yeniKayit.kelimeler.liste.size(); ++j)
        tutucuTuru.insert(y.yeniKayit.kelimeler.liste[j], {u"k"_s, QString::number(j)});
    tutucuTuru.insert(y.yeniKayit.gunluk.baslik, {u"g"_s, QString()});
    for (auto it = y.yeniKayit.gunluk.aylar.cbegin(); it != y.yeniKayit.gunluk.aylar.cend(); ++it)
        tutucuTuru.insert(it->blok, {u"g"_s, it.key()});
    tutucuTuru.remove(QString());
    for (const QString& e : y.etiketler) tutucuTuru.insert(e, {u"e"_s, QString()});
    // Canlı ağaç (ebeveyn → çocuklar; üst düzey ""): niyetin öncülü ve eklenen blokların ebeveyni için.
    QHash<QString, QStringList> cocuklari;
    QHash<QString, QString> ebeveyni;
    for (int i = 0; i < agac.b.size(); ++i) {
        const QString e = ebeveynKimligi(agac, i);
        cocuklari[e] << agac.b[i].id;
        ebeveyni.insert(agac.b[i].id, e);
    }

    // 1) Eklemeler (hesapla hepsini başa koyar, yerlerine): aynı hedefe ardışık olanlar, tek PATCH'lik (EKLEME_SINIRI)
    //    çağrılarla. Her çağrıdan önce niyet, sonra oluşan kimlikler yerel deftere: yarıda kalırsa sonraki yazım
    //    bunları bilir.
    int i = 0;
    const int n = int(y.islemler.size());
    bool eklendi = false;
    while (i < n && y.islemler[i].value(OP).toString() == EKLE) {
        const QJsonObject capa = capasi(y.islemler[i]);
        QJsonArray bloklar;
        QStringList tutucular;
        for (; i < n && y.islemler[i].value(OP).toString() == EKLE && capasi(y.islemler[i]) == capa
               && (bloklar.isEmpty()   // en az bir işlem: sınırı tek başına aşan işlem döngüyü durdurmasın
                   || bloklar.size() + y.islemler[i].value(u"blocks"_s).toArray().size() <= EKLEME_SINIRI);
             ++i) {
            for (const QJsonValue& v : y.islemler[i].value(u"blocks"_s).toArray()) {
                QJsonObject o = v.toObject();
                tutucular << o.take(ID).toString();
                bloklar << o;
            }
        }
        QJsonObject gercek = capa;
        for (const QString& alan : {u"after"_s, u"before"_s, u"inside"_s}) {
            if (!capa.contains(alan)) continue;
            const QString c = coz(capa.value(alan).toString());
            if (c.isEmpty()) {
                if (hata) *hata = u"yer tutucu çözülemedi: "_s + capa.value(alan).toString();
                return false;
            }
            gercek[alan] = c;
        }
        if (!izinVar()) return false;
        // Eklemenin yeri (canlı ağaçta): ebeveyn ve sıra.
        QString iceri;
        int konum = 0;
        const bool basa = gercek.value(u"position"_s).toString() == u"first"_s;
        if (gercek.contains(u"after"_s) || gercek.contains(u"before"_s)) {
            const QString x = gercek.value(gercek.contains(u"after"_s) ? u"after"_s : u"before"_s).toString();
            iceri = ebeveyni.value(x);
            konum = int(cocuklari[iceri].indexOf(x)) + (gercek.contains(u"after"_s) ? 1 : 0);
        } else {
            iceri = gercek.value(u"inside"_s).toString();
            konum = basa ? 0 : int(cocuklari[iceri].size());
        }
        konum = std::clamp(konum, 0, int(cocuklari[iceri].size()));
        Yetim::Niyet niyet;
        niyet.iceri = iceri;
        niyet.oncul = konum > 0 ? cocuklari[iceri][konum - 1] : QString();
        bool duz = true;   // niyet yalnız düz eklemede aranır (girintili not blokları Task 6)
        for (int k = 0; k < bloklar.size(); ++k) {
            const QJsonObject o = bloklar[k].toObject();
            duz = duz && o.value(u"relative_indent"_s).toInt() == 0;
            const auto tur = tutucuTuru.value(tutucular[k], {DIGER_ANAHTARI, QString()});
            niyet.uretim << EslemeKaydi::uretimOzeti(o);
            niyet.tur << tur.first;
            niyet.anahtar << tur.second;
            niyet.imza << imza(o.value(u"type"_s).toString(), o.value(u"text"_s).toString());
        }
        if (duz && defter) {
            yetim.niyet = niyet;
            defterYaz(u"yetim"_s, yetim.yaz());
        }
        QStringList kimlikler;
        QString h;
        const bool tamam = hedef.bloklariEkle(gercek, bloklar, &kimlikler, &h);
        const bool sayiTutar = kimlikler.size() == tutucular.size();
        if (tamam && sayiTutar) {
            QStringList yigin;   // girinti → son blok
            int yerimiz = konum;
            for (int k = 0; k < tutucular.size(); ++k) {
                const int r = bloklar[k].toObject().value(u"relative_indent"_s).toInt();
                const QString id = kimlikler[k];
                const QString ust = r == 0 || yigin.isEmpty() ? iceri : yigin[std::min(r, int(yigin.size())) - 1];
                if (r == 0) {
                    cocuklari[iceri].insert(yerimiz++, id);
                    yigin = {id};
                } else {
                    cocuklari[ust] << id;
                    yigin = yigin.mid(0, r);
                    yigin << id;
                }
                ebeveyni.insert(id, ust);
                esle.insert(tutucular[k], id);
                yetim.ekle(YetimBlok{id, niyet.uretim[k], niyet.tur[k], niyet.anahtar[k], ust, niyet.imza[k], false});
            }
            yetim.niyet.reset();
        } else {
            // Kesin oluşanlar (sırası belirsiz): Okur'un, silinmek üzere. Niyet, isteğin uygulanıp uygulanmadığı
            // belirsizse kalır (kalanını imzayla bulur); uygulanmadığı kesinse silinir.
            for (const QString& id : kimlikler) yetim.ekle(YetimBlok{id, QString(), DIGER_ANAHTARI, QString(), iceri, QString(), false});
            if (!tamam && AnytypeIstemcisi::uygulanmadigiKesin(h)) yetim.niyet.reset();
        }
        if (defter) defterYaz(u"yetim"_s, yetim.yaz());
        if (!tamam) {
            if (hata) *hata = h;
            return false;
        }
        if (!sayiTutar) {
            if (hata) *hata = u"eklenen blok sayısı tutmuyor (%1/%2)"_s.arg(kimlikler.size()).arg(tutucular.size());
            return false;
        }
        eklendi = true;
    }

    // 2) Diğer işlemler, yer tutucular çözülmüş; silmeler en sonda, ayrı PATCH'lerde. set_properties burada gitmez:
    //    kayıtla birlikte (kayitYaz).
    QList<QJsonObject> kalan, silmeler;
    for (; i < n; ++i) {
        QJsonObject o = y.islemler[i];
        if (o.value(OP).toString() == u"set_properties"_s) continue;
        if (o.value(OP).toString() == EKLE) {
            if (hata) *hata = u"ekleme işlemleri başta olmalı"_s;
            return false;
        }
        for (const QString& alan : {ID, u"after"_s, u"before"_s, u"inside"_s})
            if (o.contains(alan)) o[alan] = coz(o.value(alan).toString());
        (o.value(OP).toString() == u"delete_block"_s ? silmeler : kalan) << o;
    }
    // PATCH boyu belgeye göre (motor: yeniden işleyen işlem × belge bloğu ≤ PATCH_RENDER_SINIRI); motor yine de
    // reddederse (ör. kullanıcının ağır bir set görünümü) yarıya inerek yeniden denenir — reddedilen PATCH uygulanmaz.
    // Silmede görmediğimiz bir çocuk ("has N descendant") o bloğu ve atalarını bırakır; gerisi sürer.
    const int belgeBoyu = int(sayfaBloklari.size()) + int(esle.size());
    auto gonder = [&](QList<QJsonObject> l, bool silme) {
        int enCok = paketBoyu(belgeBoyu);
        for (int k = 0; k < l.size();) {
            if (!izinVar()) return false;
            const QJsonArray paket = paketle(l.mid(k, enCok), enCok).value(0);
            QString h;
            if (hedef.yamala(paket, &h)) {
                k += int(paket.size());
                continue;
            }
            if (h.contains(u"re-rendering work"_s) && enCok > 1) {
                enCok = std::max(1, enCok / 2);
                continue;
            }
            static const QRegularExpression cocuklu(uR"re(block "([^"]+)" has \d+ descendant)re"_s);
            if (const auto m = cocuklu.match(h); silme && m.hasMatch()) {
                QSet<QString> birak{m.captured(1)};
                for (QString e = ebeveyni.value(m.captured(1)); !e.isEmpty(); e = ebeveyni.value(e)) birak.insert(e);
                const qsizetype once = l.size();
                for (qsizetype j = l.size() - 1; j >= k; --j)
                    if (birak.contains(l[j].value(ID).toString())) l.removeAt(j);
                if (l.size() < once) continue;
            }
            if (hata) *hata = h;
            return false;
        }
        return true;
    };
    if (!kalan.isEmpty() && !kayit.notlar.isEmpty()) defterYaz(DUZEN_DEFTERI, u"1"_s);
    if (!gonder(kalan, false) || !gonder(silmeler, true)) return false;

    // 3) Geri oku: eklenen ve güncellenen blokların okunan özetleri motorun okuduğu metinden (ruling R14), sonra kayıt.
    const auto geri = hedef.oku(hata);
    if (!geri) return false;
    QHash<QString, QJsonObject> okunanBloklar;
    QStringList okunanSira;
    for (const QJsonValue& v : nesneGovdesi(*geri).value(u"blocks"_s).toArray()) {
        okunanBloklar.insert(v.toObject().value(ID).toString(), v.toObject());
        okunanSira << v.toObject().value(ID).toString();
    }
    EslemeKaydi son = kayitCoz(y.yeniKayit);
    const QJsonObject geriOzellikler = nesneGovdesi(*geri).value(u"properties"_s).toObject();
    ozellik_degeri::isteDegiseniBirak(&ozellikSet, &son.ozellikler, kayitIle.ozellikler, ozellikler, geriOzellikler,
        EslemeKaydi::parcalardan(geriOzellikler).ozellikler);
    auto ozetYaz = [&](const QString& id, QMap<QString, QString>* m) {
        if (!m->contains(id) && okunanBloklar.contains(id))
            m->insert(id, EslemeKaydi::metinOzeti(okunanBloklar[id].value(u"text"_s).toString()));
    };
    for (const QString& id : {son.yerImleri.baslik, son.yerImleri.liste})
        if (!id.isEmpty()) ozetYaz(id, &son.yerImleri.metinOzet);
    for (auto& b : son.bolumler) {
        ozetYaz(b.toggle, &b.metinOzet);
        for (const QString& id : b.metin) ozetYaz(id, &b.metinOzet);
    }
    for (const QString& id : QStringList{son.kelimeler.baslik} + son.kelimeler.liste)
        if (!id.isEmpty()) ozetYaz(id, &son.kelimeler.metinOzet);
    // 📖: bu işte eklenen ya da güncellenen bloğun okunan metninin özeti (R14: sonraki işte elle değişiklik buna göre).
    const auto gunlukOzeti = [&](const QString& id, QString* ozet) {
        if (ozet->isEmpty() && !id.isEmpty() && okunanBloklar.contains(id))
            *ozet = EslemeKaydi::metinOzeti(okunanBloklar[id].value(u"text"_s).toString());
    };
    gunlukOzeti(son.gunluk.baslik, &son.gunluk.baslikMetin);
    for (auto& a : son.gunluk.aylar) gunlukOzeti(a.blok, &a.metinOzet);
    const Agac geriAgac(nesneGovdesi(*geri).value(u"blocks"_s).toArray());
    const QSet<QString> sonKimlikler = son.kimlikler();
    for (auto it = son.notlar.begin(); it != son.notlar.end(); ++it) {
        if (!it->ozet.isEmpty()) {
            komsulariTasi(&*it, agac, geriAgac, sonKimlikler);
            continue;
        }
        if (const QList<int> satirlar = notSatirlari(geriAgac, it->bloklar); !satirlar.isEmpty()) {
            const int a = geriAgac.kardes(satirlar.first(), -1), z = geriAgac.kardes(satirlar.last(), 1);
            it->komsu = {a < 0 ? QString() : geriAgac.b[a].id, z < 0 ? QString() : geriAgac.b[z].id};
        }
        QJsonArray bloklar;
        for (const QString& id : it->bloklar)
            if (okunanBloklar.contains(id)) bloklar << okunanBloklar[id];
        it->kendi = it->bloklar;
        it->ozet = NotBloklari::ozet(bloklar);
        it->duzOzet = NotBloklari::duzOzet(NotBloklari::duzMetin(bloklar));
    }
    // Silinemeyen (motor reddi) eski Okur blokları kayıttan düşmesin: '~' (sonraki iş yeniden dener).
    {
        QSet<QString> eskiler = kayitIle.kimlikler();
        eskiler.subtract(kayitIle.supheli);
        const QSet<QString> sahipli = son.kimlikler();
        EslemeKaydi::Bolum diger;
        diger.k = DIGER_ANAHTARI;
        for (const QString& id : okunanSira)
            if (eskiler.contains(id) && !sahipli.contains(id)) diger.metin << id;
        if (!diger.metin.isEmpty()) son.eski << diger;
    }
    const KayitYazimi yazim = kayitYaz(son);
    if (yazim == KayitYazimi::Yazilamadi) return false;
    if (eklendi || yetimVardi) defterYaz(u"yetim"_s, QString());
    if (duzenVardi || !kalan.isEmpty()) defterYaz(DUZEN_DEFTERI, QString());
    ciftDefteriniTemizle();
    if (yazim == KayitYazimi::Ozelliksiz) return false;   // hata: motorun reddi
    if (devamVar) *devamVar = y.eksik;
    return true;
}

// -------------------------------------------------------------------------------------------------------------

namespace {

class IstemciHedefi : public SayfaHedefi {
public:
    IstemciHedefi(AnytypeIstemcisi& i, QString alan, QString nesne) : i_(i), alan_(std::move(alan)), nesne_(std::move(nesne)) {}
    bool bloklariEkle(const QJsonObject& capa, const QJsonArray& bloklar, QStringList* kimlikler, QString* hata) override
    {
        return i_.bloklariKonumaEkle(alan_, nesne_, capa, bloklar, kimlikler, hata);
    }
    bool yamala(const QJsonArray& islemler, QString* hata) override
    {
        return i_.yamala(alan_, nesne_, islemler, hata).has_value();
    }
    std::optional<QJsonObject> yamalaKosullu(const QJsonArray& islemler, const QString& etag, QString* hata) override
    {
        return i_.yamala(alan_, nesne_, islemler, hata, etag);
    }
    std::optional<QJsonObject> oku(QString* hata) override { return i_.nesneOku(alan_, nesne_, hata); }

private:
    AnytypeIstemcisi& i_;
    QString alan_, nesne_;
};

}  // namespace

std::unique_ptr<SayfaHedefi> SayfaYazici::hedefYap(AnytypeIstemcisi& istemci, const QString& alan, const QString& nesne)
{
    return std::make_unique<IstemciHedefi>(istemci, alan, nesne);
}

SayfaYazici::YerelDefter SayfaYazici::yerelDefter(const QString& kitap) const
{
    YerelDefter defter;
    defter.oku = [this, kitap](const QString& ad) {
        return baglam_.durumOku ? baglam_.durumOku(u"anytype.sayfa.%1.%2"_s.arg(ad, kitap)).value_or(QString()) : QString();
    };
    defter.yaz = [this, kitap](const QString& ad, const QString& deger) {
        // Boşaltma null QString ile gelir; durum.deger NOT NULL (null yazılamaz, eski iz kalırdı).
        if (baglam_.durumYaz) baglam_.durumYaz(u"anytype.sayfa.%1.%2"_s.arg(ad, kitap), deger.isNull() ? u""_s : deger);
    };
    return defter;
}

// Aramayla (tekillik: okur_kitap_kimligi); birden çoksa en eski (created_date, eşitlikte kimlik), öbürleri durum anahtarına.
QString SayfaYazici::enEskiSayfa(AnytypeIstemcisi& istemci, const QString& alan, const QString& kitap, QString* hata,
    int* sayfaSayisi)
{
    QString h;
    const QJsonArray bulunan = istemci.ara(alan, baglam_.kitapTuru, CiftBirlestirici::kitapSuzgeci(kitap), &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return {};
    }
    const auto secim = CiftBirlestirici::secOkuyarak(istemci, alan, bulunan, &h);
    if (!secim) {
        if (hata) *hata = h;
        return {};
    }
    if (sayfaSayisi) *sayfaSayisi = secim->kalan.isEmpty() ? 0 : int(secim->fazlalar.size()) + 1;
    const QString ciftAnahtari = u"anytype.cift."_s + kitap;
    if (!secim->fazlalar.isEmpty() && baglam_.durumYaz) {
        const QString deger = QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(secim->fazlalar)).toJson(QJsonDocument::Compact));
        if (!baglam_.durumOku || baglam_.durumOku(ciftAnahtari).value_or(QString()) != deger) baglam_.durumYaz(ciftAnahtari, deger);
    } else if (!secim->kalan.isEmpty() && baglam_.durumYaz && baglam_.durumOku
               && !baglam_.durumOku(ciftAnahtari).value_or(QString()).isEmpty()) {
        baglam_.durumYaz(ciftAnahtari, QString());   // tek sayfa kaldı: yalnız doluysa boşaltılır
    }
    return secim->kalan;
}

QString SayfaYazici::sayfaBul(AnytypeIstemcisi& istemci, const QString& alan, const QString& kitap, QString* hata)
{
    if (const auto onceki = baglam_.durumOku ? baglam_.durumOku(sayfaDurumAnahtari(kitap)) : std::nullopt;
        onceki && !onceki->isEmpty())
        return *onceki;
    return enEskiSayfa(istemci, alan, kitap, hata);
}

bool SayfaYazici::yaz(AnytypeIstemcisi& istemci, const QString& alan, const QString& kitap, QString* hata)
{
    if (!baglam_.veri) {
        if (hata) *hata = u"kitap verisi kaynağı yok"_s;
        return false;
    }
    auto izinVar = [&] { return !baglam_.yazimIzni || baglam_.yazimIzni(); };
    const auto veri = baglam_.veri(kitap, hata);
    if (!veri) return false;

    QString h;
    devamVar_ = false;
    guncellemeGerekli_ = false;
    const QString sayfaAnahtari = sayfaDurumAnahtari(kitap);
    int sayfaSayisi = 0;
    sayfa_ = enEskiSayfa(istemci, alan, kitap, &h, &sayfaSayisi);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return false;
    }
    QString kullanilamayan;   // önbellekteki ama çöpe atılmış (ya da okunamayan) sayfa
    if (const auto onceki = baglam_.durumOku ? baglam_.durumOku(sayfaAnahtari) : std::nullopt;
        sayfa_.isEmpty() && onceki && !onceki->isEmpty()) {
        // Arama dizini yeni sayfayı henüz görmüyor olabilir. Kullanıcının çöpe attığı sayfa kullanılmaz.
        QString h2;
        if (const auto o = istemci.nesneOku(alan, *onceki, &h2); o && !arsivde(nesneGovdesi(*o)))
            sayfa_ = *onceki;
        else
            kullanilamayan = *onceki;
    }
    if (sayfa_.isEmpty()) {
        if (!izinVar()) {
            if (hata) *hata = u"Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)"_s;
            return false;
        }
        const QJsonObject belge{{u"type"_s, baglam_.kitapTuru},
            {u"properties"_s,
                QJsonObject{{u"name"_s, veri->kitap.baslik.isEmpty() ? kitap : veri->kitap.baslik}, {OZELLIK_KITAP, kitap}}}};
        // Idempotency-Key aynı anahtara eski yanıtı (çöpteki sayfayı) yeniden verir: kullanılamayan sayfa varsa
        // anahtar ona göre ayrılır (yeniden denemede yine aynı anahtar → tek sayfa).
        QString anahtar = u"okur-kitap:"_s + kitap;
        if (!kullanilamayan.isEmpty()) anahtar += u":"_s + kullanilamayan;
        sayfa_ = istemci.nesneOlustur(alan, belge, anahtar, hata);
        if (sayfa_.isEmpty()) return false;
    }
    if (baglam_.durumYaz) baglam_.durumYaz(sayfaAnahtari, sayfa_);

    const PlanKurucu planKur = [&veri](const EslemeKaydi& kayit) {
        return planla(veri->kitap, veri->bolumler, okunmusBolumler(veri->okunan, kayit), veri->isaretler, veri->yerImleri);
    };
    IcerikKaynagi icerik;
    icerik.bolum = [&veri](int i) -> const Bolum* {
        return i >= 0 && i < veri->bolumler.size() ? &veri->bolumler[i] : nullptr;
    };
    icerik.notIcerigi = [&veri](const QString& a) -> std::optional<NotIcerigi> {
        for (const Isaret& i : veri->isaretler)
            if (i.anahtar == a)
                return NotIcerigi{veri->notBloklari.value(a, NotBloklari::duzMetinden(i.notMetni)), veri->notHlc.value(a)};
        return std::nullopt;
    };
    if (!veri->kitap.yazar.isEmpty()) icerik.ozellikler.insert(OZELLIK_YAZAR, veri->kitap.yazar);
    icerik.kelimeNesnesi = veri->kelimeNesnesi;   // K5
    icerik.bakilanKelimeler = veri->bakilanKelimeler;
    icerik.kelimeDizinTam = veri->kelimeDizinTam;
    icerik.kelimeVerisiYok = veri->kelimeVerisiYok;
    icerik.eksikKayitta = baglam_.eksikKayitta;
    icerik.kelimeBilinmiyor = veri->kelimeBilinmiyor;
    // Okuma günlüğü ve özellikler (Görev 5): sayfanın kaydına göre, cihazın saat dilimiyle (C9).
    icerik.okuma = [&veri](const EslemeKaydi& kayit) { return kitapOkumasi(*veri, kayit, kelime_tekrar::yerelDilim()); };
    icerik.simdi = baglam_.saat ? baglam_.saat() : QDateTime::currentMSecsSinceEpoch();
    if (sayfaSayisi == 1)
        icerik.fazlaYasiyor = [&istemci, &alan](const QString& fazla) {
            QString h2;
            const auto o = istemci.nesneOku(alan, fazla, &h2);
            if (o) return !arsivde(nesneGovdesi(*o));
            return !(h2.contains(u"404"_s) || h2.contains(u"410"_s) || h2.contains(u"object_not_found"_s));   // emin değilse kalır
        };
    IstemciHedefi hedef(istemci, alan, sayfa_);
    const YerelDefter defter = yerelDefter(kitap);
    return sayfayiYaz(hedef, planKur, icerik, baglam_.yazimIzni, hata, baglam_.blokButcesi, &devamVar_, &defter,
        &guncellemeGerekli_);
}

KitapOkumasi SayfaYazici::kitapOkumasi(const KitapVerisi& veri, const EslemeKaydi& kayit, const QTimeZone& dilim)
{
    KitapOkumasi o;
    o.katkilar = katkilariBirlestir(veri.yerelKatkilar, kayit.katkilar());
    OzellikGirdisi g;
    for (const Bolum& b : veri.bolumler) g.bolumUzunluklari << int(b.metin.size());
    g.okunan = veri.okunanKayitlari;
    g.bitirmeler = kayit.bitirmeler;
    g.katkilar = o.katkilar;
    g.kitap = veri.durum;
    g.notSayisi = notSayisi(veri.isaretler, veri.bolumler);
    g.vurguSayisi = vurguSayisi(veri.isaretler);
    g.yerImiSayisi = int(veri.yerImleri.size());
    g.kelimeSayisi = veri.kelimeSayisi;
    g.kelimeSayisiBilinmiyor = veri.kelimeVerisiYok;
    g.oncekiDegerler = kayit.ozellikler;
    KitapOzellikSonucu s = kitapOzellikleri(g);
    if (!veri.durumYazilir) s.ozellikler.remove(OZELLIK_DURUM);   // okuma şeması hazır değil (C8)
    o.ozellikler = s.ozellikler;
    o.bitirmeler = s.bitirmeler;
    QList<qint64> anlar;
    for (const Bitirme& b : std::as_const(o.bitirmeler)) anlar << b.an;
    o.aylar = gunlukAylari(o.katkilar, veri.bolumler, anlar, dilim);
    return o;
}

std::optional<SayfaYazici::KitapVerisi> SayfaYazici::kitapVerisi(
    const Depo& depo, const Kulliyat& kulliyat, const QString& kitap, QString* hata)
{
    KitapVerisi v;
    try {
        const auto bilgi = kulliyat.kitap(kitap);
        if (!bilgi) {
            if (hata) *hata = u"kitap külliyatta yok: "_s + kitap;
            return std::nullopt;
        }
        v.kitap = *bilgi;
        const int n = int(kulliyat.bolumler(*bilgi).size());
        for (int i = 0; i < n; ++i) v.bolumler << kulliyat.bolum(*bilgi, i);
    } catch (const std::exception& e) {
        if (hata) *hata = QString::fromUtf8(e.what());
        return std::nullopt;
    }
    v.okunan = okunanBolumler(depo, kitap);
    for (const Kayit& k : depo.kayitlar(isaret_ns::NOT)) {
        if (k.silindi || !k.doc || k.doc->value(u"bookId"_s).toString() != kitap) continue;
        v.isaretler << Isaret::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
        v.notHlc.insert(k.key, k.hlc);
    }
    for (const Kayit& k : depo.kayitlar(isaret_ns::YER_IMI)) {
        if (k.silindi || !k.doc || k.doc->value(u"bookId"_s).toString() != kitap) continue;
        v.yerImleri << YerImi::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
    }
    // Okuma günlüğü ve özelliklerin verisi (Görev 5).
    v.yerelKatkilar = yerelKatkilar(depo, kitap);
    for (const Kayit& k : depo.kayitlar(okunan_bolum::NS)) {
        if (k.silindi || !k.doc || k.doc->value(u"bookId"_s).toString() != kitap) continue;
        const QJsonValue b = k.doc->value(u"bolum"_s);
        if (!b.isDouble() || b.toInt(-1) < 0) continue;   // okunanBolumler ile aynı süzgeç
        v.okunanKayitlari << OkunanBolumKaydi{b.toInt(), qint64(k.doc->value(u"ilk"_s).toDouble()),
            qint64(k.doc->value(u"son"_s).toDouble())};
    }
    const auto durum = depo.kayit(u"kitap"_s, kitap);
    v.durum = durum ? KitapDurumu::belgeden(kitap, durum->doc, durum->silindi) : KitapDurumu::belgeden(kitap, {}, false);
    return v;
}

void SayfaYazici::kelimeVerisiniDoldur(const Depo& depo, const QString& kitap, KitapVerisi* v, QString* hata)
{
    try {
        const bool tam = depo.durum(KELIME_AKTARIM_DURUM).value_or(QString()) == kelime_durum::BITTI;
        // M3 (Görev 6 denetimi): okunan bölümlerde anlamlı parça ve kitapta bakış yoksa (eklenen kitaplar) bağlanacak kelime
        // de 🔤 de yoktur: sözlüğün tamamından dizin kurulmaz.
        const bool anlamli = std::any_of(v->bolumler.cbegin(), v->bolumler.cend(), [](const Bolum& b) {
            for (const Sayfa& s : b.sayfalar)
                for (const Blok& bl : s.bloklar)
                    for (const Parca& p : bl.parcalar)
                        if (!p.anlam.isEmpty()) return true;
            return false;
        });
        if (!anlamli && depo.alanDegeriyleAnahtarlar(sozluk_ns::BAKIS, u"kitapId"_s, kitap).isEmpty()) {
            v->kelimeNesnesi = {};
            v->bakilanKelimeler.clear();
            v->kelimeDizinTam = tam;
            v->kelimeSayisi = 0;
            return;
        }
        const auto dizin = std::make_shared<const KelimeDizini>(KelimeDizini::kur(SozlukOzeti::kur(depo), {}));
        const QString onek = KelimeYazici::durumAnahtari(QString());
        QHash<QString, QString> durum;
        for (const auto& [a, d] : depo.durumlar(onek)) durum.insert(a, d);
        QHash<QString, QString> nesneler;   // girdi anahtarı → Kelime sayfası
        for (const QString& a : dizin->anahtarlar()) {
            const QString n = durum.value(onek + a);
            if (!n.isEmpty() && durum.value(onek + a + u".arsiv"_s).isEmpty()) nesneler.insert(a, n);
        }
        QList<BakilanKelime> bakilan;   // yerel nesnesi olmayan da (boş nesneyle): dizin tam değilse kayıttaki kalır
        for (const QString& a : dizin->kitaptakiler(kitap))
            if (const auto g = dizin->girdi(a)) bakilan << BakilanKelime{a, g->gorunen, nesneler.value(a)};
        v->kelimeNesnesi = [dizin, nesneler](const QString& yazilis) { return nesneler.value(dizin->sayfaAnahtari(yazilis)); };
        // A2-41: yerel sayfası olmayan ve görüntüsü olmayan ya da `kelime_sayfasi` işi kuyrukta bekleyen kelime bilinmiyor.
        // R1-m1: denemesi tükenmiş (kalıcı başarısız ya da bekletilmiş) işin kelimesi beklenmez: tek kelime s:2 eksik kayıtlı
        // kitabı süresiz bekletmesin. Bedeli: o kelimenin eksik parçadaki bağlantısı kayıttan düşebilir (görüneni korunur).
        QSet<QString> goruntulu, bekleyen, bilinmeyen;
        for (const auto& [a, d] : depo.durumlar(kelime_durum::GORUNTU_ONEKI)) goruntulu.insert(a.mid(kelime_durum::GORUNTU_ONEKI.size()));
        for (const auto& [a, d] : depo.durumlar(kelime_durum::KUYRUK_ONEKI)) {
            const QJsonObject is = QJsonDocument::fromJson(d.toUtf8()).object();
            if (is.value(u"tur"_s).toString() == kelime_durum::KELIME_ISI && !is.value(u"tukendi"_s).toBool())
                bekleyen.insert(is.value(u"anahtar"_s).toString());
        }
        for (const QString& a : dizin->anahtarlar())
            if (!nesneler.contains(a) && (!goruntulu.contains(a) || bekleyen.contains(a))) bilinmeyen.insert(a);
        v->kelimeBilinmiyor = {};
        if (!bilinmeyen.isEmpty())
            v->kelimeBilinmiyor = [dizin, bilinmeyen](const QString& k) { return bilinmeyen.contains(dizin->sayfaAnahtari(k)); };
        v->bakilanKelimeler = bakilan;
        v->kelimeDizinTam = tam;
        v->kelimeSayisi = int(dizin->kitaptakiler(kitap).size());
    } catch (const std::exception& e) {
        v->kelimeNesnesi = {};
        v->kelimeBilinmiyor = {};
        v->bakilanKelimeler.clear();
        v->kelimeDizinTam = false;
        v->kelimeVerisiYok = true;
        if (hata) *hata = QString::fromUtf8(e.what());
    }
}

QStringList SayfaYazici::kelimeYayilimi(const Depo& depo, const QSet<QString>& yazilislar,
    const std::function<QList<KitapBolumu>(const QString& katli)>& gectigiBolumler, const QStringList& bakisKitaplari)
{
    const auto sayfasiVar = [&](const QString& kitap) {
        return !depo.durum(sayfaDurumAnahtari(kitap)).value_or(QString()).isEmpty();
    };
    QStringList sirali(yazilislar.begin(), yazilislar.end());
    std::sort(sirali.begin(), sirali.end());
    QMap<QString, QSet<int>> gecen;   // kitap → yazılışların geçtiği bölümler
    if (gectigiBolumler)
        for (const QString& y : std::as_const(sirali))
            for (const KitapBolumu& kb : gectigiBolumler(y)) gecen[kb.kitap].insert(kb.bolum);
    QStringList sonuc;
    for (auto it = gecen.cbegin(); it != gecen.cend(); ++it) {
        if (!sayfasiVar(it.key())) continue;
        QSet<int> aday = okunanBolumler(depo, it.key());
        aday.unite(defter_kaydi::sayfadakiler(depo, it.key()));
        if (aday.intersects(*it)) sonuc << it.key();
    }
    for (const QString& k : bakisKitaplari)
        if (!k.isEmpty() && !sonuc.contains(k) && sayfasiVar(k)) sonuc << k;
    return sonuc;
}

}  // namespace kelam::anytype
