#include "cekirdek/arama/AramaDizini.h"

#include "cekirdek/kulliyat/KulliyatParmakIzi.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSet>
#include <QThread>

#include <algorithm>
#include <array>

Q_LOGGING_CATEGORY(lcArama, "kelam.arama")

namespace kelam {

// ---- Katlama ----

namespace {

using KarakterTablosu = std::array<char16_t, 0x10000>;

KarakterTablosu tabloKur(bool sapkasiz)
{
    KarakterTablosu t{};
    for (char32_t u = 0; u < 0x10000; ++u) {
        char16_t k = char16_t(u);
        if (QChar::isSurrogate(u)) {
            t[u] = k;
            continue;
        }
        switch (u) {
        case u'I': k = u'ı'; break;
        case 0x0130: k = u'i'; break;   // İ
        default: {
            const char32_t l = QChar::toLower(u);
            k = l < 0x10000 ? char16_t(l) : char16_t(u);
        }
        }
        switch (k) {
        // kesme türleri (Katlama.cpp APOSTROPHES ile aynı küme)
        case 0x2019: case 0x2018: case u'`': case 0x00B4: case 0x02BC: case 0x02B9: case 0x02BB:
            k = u'\'';
            break;
        case u'\n': case u'\r': case u'\t': case 0x00A0: case 0x2028: case 0x2029:
            k = u' ';
            break;
        default:
            break;
        }
        if (sapkasiz) {
            switch (k) {
            case 0x00E2: k = u'a'; break;   // â
            case 0x00EE: k = u'i'; break;   // î
            case 0x00FB: k = u'u'; break;   // û
            default: break;
            }
        }
        t[u] = k;
    }
    return t;
}

const KarakterTablosu& tablo(bool sapkasiz)
{
    static const KarakterTablosu sapkali = tabloKur(false);
    static const KarakterTablosu sapkasizT = tabloKur(true);
    return sapkasiz ? sapkasizT : sapkali;
}

// Tarama tablosu: katlama + atlanacak (sözcük içinde görünmez) karakterler ATLA olur: U+00AD, U+200E, U+200F; şapkasızda
// ayrık şapka U+0302 (külliyatta ~2085 yumuşak tire, 87 LRM, 26 ayrık şapka). ATLA (U+FFFF) bir karakter değildir.
constexpr char16_t ATLA = 0xFFFF;

KarakterTablosu taramaTablosuKur(bool sapkasiz)
{
    KarakterTablosu t = tablo(sapkasiz);
    t[0x00AD] = t[0x200E] = t[0x200F] = ATLA;
    if (sapkasiz)
        t[0x0302] = ATLA;
    t[0xFFFF] = 0xFFFE;   // metindeki U+FFFF eşleşmesin
    return t;
}

const KarakterTablosu& taramaTablosu(bool sapkasiz)
{
    static const KarakterTablosu sapkali = taramaTablosuKur(false);
    static const KarakterTablosu sapkasizT = taramaTablosuKur(true);
    return sapkasiz ? sapkasizT : sapkali;
}

bool gorunmez(char16_t c)
{
    return c == 0x00AD || c == 0x200E || c == 0x200F;
}

bool parcacikBoslugu(QChar c)
{
    switch (c.unicode()) {
    case u'\n': case u'\r': case u'\t': case 0x2028: case 0x2029:
        return true;
    default:
        return false;
    }
}

} // namespace

QString aramaKatla(const QString& metin, bool sapkasiz)
{
    const KarakterTablosu& t = tablo(sapkasiz);
    QString sonuc(metin.size(), Qt::Uninitialized);
    const char16_t* g = reinterpret_cast<const char16_t*>(metin.constData());
    char16_t* c = reinterpret_cast<char16_t*>(sonuc.data());
    for (qsizetype i = 0; i < metin.size(); ++i)
        c[i] = t[g[i]];
    return sonuc;
}

// Karar 9a: önce Risale-i Nur (alışılmış sıra; listede olmayanlar books.json sırasıyla ardından), sonra Pırlanta
// (books.json), sonra Dua, Tesbihat, Arapça eserler (raflar() sırası); hiçbir rafta olmayan kitap sonda.
QList<KitapBilgisi> aramaKitapSirasi(const Kulliyat& kulliyat, const QList<KitapBilgisi>& ekKitaplar)
{
    static const QStringList risale = {
        QStringLiteral("sozler"), QStringLiteral("mektubat"), QStringLiteral("lemalar"), QStringLiteral("sualar"),
        QStringLiteral("asa-yi-musa"), QStringLiteral("isaratulicaz"), QStringLiteral("mesnevi-i-nuriye"),
        QStringLiteral("barla-lahikasi"), QStringLiteral("kastamonu-lahikasi"), QStringLiteral("emirdag-lahikasi"),
        QStringLiteral("sikke-i-tasdik-i-gaybi"), QStringLiteral("muhakemat"),
        QStringLiteral("iman-ve-kufur-muvazeneleri"), QStringLiteral("tarihce-i-hayat"),
        QStringLiteral("ilk-donem-eserleri")};
    QList<KitapBilgisi> sonuc;
    QSet<QString> konan;
    const auto ekle = [&](const KitapBilgisi& k) {
        if (!konan.contains(k.kimlik)) {
            konan.insert(k.kimlik);
            sonuc << k;
        }
    };
    const QList<Raf> raflar = kulliyat.raflar();
    for (const Raf& r : raflar) {
        QList<KitapBilgisi> l = r.kitaplar;
        if (!l.isEmpty() && l.first().koleksiyon == QLatin1String("risale"))
            std::stable_sort(l.begin(), l.end(), [](const KitapBilgisi& a, const KitapBilgisi& b) {
                const auto sira = [](const QString& slug) {
                    const qsizetype i = risale.indexOf(slug);
                    return i < 0 ? risale.size() : i;
                };
                return sira(a.slug) < sira(b.slug);
            });
        for (const KitapBilgisi& k : std::as_const(l))
            ekle(k);
    }
    for (const KitapBilgisi& k : kulliyat.kitaplar())
        ekle(k);
    for (const KitapBilgisi& k : ekKitaplar)
        ekle(k);
    return sonuc;
}

// ---- Dizin verisi ----

struct AramaDizini::Bolum {
    QString metin;                // özgün bölüm metni (Kulliyat::bolum().metin)
    QString baslik;
    QList<qint32> sayfaBaslari;   // basılı sayfa başı (blok + dipnot başlarının en küçüğü); −1: boş sayfa
    QList<qint32> sayfaNolari;    // 0: numarasız
    QList<qint32> bloklar;        // blok ve tablo hücresi başları, sıralı (parçacık blok sınırında kesilir; metinde ayraç yok)
    QList<qint32> isaretler;      // dipnot işaretleri [bas, son) çiftleri, sıralı (parçacıkta gösterilmez)
    QList<qint32> hucreSinirlari; // tablo hücresi başları ve tablo sonları, sıralı: eşleşme bunları aşmaz
};

struct AramaDizini::Kitap {
    QString kimlik, baslik;
    bool risale = false;
    QList<Bolum> bolumler;
};

struct AramaDizini::Veri {
    QList<std::shared_ptr<const Kitap>> kitaplar;
    QHash<QString, int> sira;
};

namespace {

constexpr quint32 BICIM_IMI = 0x4B415241;   // "KARA"
constexpr quint32 BICIM_SURUMU = 4;   // 2: arama sırası, dipnot işaretleri, külliyat geneli anahtar; 3: hücre sınırları
                                      // (kitap-k5) ya da InDesign/Word/Calibre işaretleri (okuma-duzeni, Görev 9); 4: ikisi birlikte
constexpr quint32 EN_COK_LISTE = 1'000'000;      // bit kaymasında dev ayırma olmasın
constexpr qint32 EN_COK_METIN = 50'000'000;
constexpr quint32 SON_IMI = 0x534F4E21;     // "SON!"
const QString DOSYA_ADI = QStringLiteral("arama-v1.bin");

using KitapP = std::shared_ptr<const AramaDizini::Kitap>;

std::shared_ptr<AramaDizini::Kitap> kitapKur(const Kulliyat& k, const KitapBilgisi& kb, const std::function<bool()>& dur)
{
    auto kitap = std::make_shared<AramaDizini::Kitap>();
    kitap->kimlik = kb.kimlik;
    kitap->baslik = kb.baslik;
    kitap->risale = kb.koleksiyon == QLatin1String("risale");
    const QList<BolumBilgisi> bilgiler = k.bolumler(kb);
    kitap->bolumler.reserve(bilgiler.size());
    for (int i = 0; i < bilgiler.size(); ++i) {
        if (dur && dur())
            return nullptr;
        const kelam::Bolum b = k.bolum(kb, i);
        AramaDizini::Bolum d;
        d.metin = b.metin;
        d.baslik = !b.baslik.isEmpty() ? b.baslik
                   : !bilgiler[i].baslik.isEmpty() ? bilgiler[i].baslik
                                                   : QStringLiteral("Bölüm %1").arg(i + 1);
        for (const Sayfa& s : b.sayfalar) {
            std::optional<int> bas;
            for (const QList<Blok>* bloklar : {&s.bloklar, &s.dipnotlar})
                for (const Blok& bl : *bloklar) {
                    bas = std::min(bas.value_or(bl.bas()), bl.bas());
                    d.bloklar << bl.bas();
                    if (bl.tablo)
                        d.hucreSinirlari << bl.son();
                    bl.herAkis([&](const QList<Parca>& akis) {
                        if (bl.tablo && !akis.isEmpty()) {
                            d.bloklar << akis.first().bas;   // hücre de sınırdır
                            d.hucreSinirlari << akis.first().bas;
                        }
                        for (const Parca& p : akis)
                            if (p.tur == ParcaTuru::DipnotIsareti && p.son() > p.bas)
                                d.isaretler << p.bas << p.son();
                    });
                }
            d.sayfaBaslari << bas.value_or(-1);
            d.sayfaNolari << s.no.value_or(0);
        }
        {
            QList<std::pair<qint32, qint32>> c;
            for (qsizetype j = 0; j + 1 < d.isaretler.size(); j += 2)
                c.append({d.isaretler[j], d.isaretler[j + 1]});
            std::sort(c.begin(), c.end());
            d.isaretler.clear();
            for (const auto& [a, b2] : c)
                d.isaretler << a << b2;
        }
        for (QList<qint32>* l : {&d.bloklar, &d.hucreSinirlari}) {
            std::sort(l->begin(), l->end());
            l->erase(std::unique(l->begin(), l->end()), l->end());
        }
        kitap->bolumler << std::move(d);
    }
    return kitap;
}

// Önbellek anahtarı: külliyat parmak izi (corpus/ altındaki her dosyanın göreli yolu + boyu + değişme zamanı SHA-1'i,
// dosya sayısı, uygulama sürümü; KulliyatParmakIzi.h) ve biçim sürümü. Külliyat depodan canlı okunur (git pull):
// herhangi bir parça dosyası değişince önbellek eskir. ~6 bin dosya, yalnız stat (iş parçacığında).
QString onbellekAnahtari(const QString& kok)
{
    return QString::fromUtf8(kulliyatParmakIzi(kok)) + u'|' + QString::number(BICIM_SURUMU);
}

void listeYaz(QDataStream& g, const QList<qint32>& l)
{
    g << quint32(l.size());
    for (qint32 v : l)
        g << v;
}

bool listeOku(QDataStream& g, QList<qint32>& l)
{
    quint32 n = 0;
    g >> n;
    if (g.status() != QDataStream::Ok || n > EN_COK_LISTE)
        return false;
    l.clear();
    l.reserve(n);
    for (quint32 i = 0; i < n && g.status() == QDataStream::Ok; ++i) {
        qint32 v = 0;
        g >> v;
        l << v;
    }
    return g.status() == QDataStream::Ok;
}

std::shared_ptr<AramaDizini::Veri> veriKur(QList<KitapP> kitaplar)
{
    auto v = std::make_shared<AramaDizini::Veri>();
    v->kitaplar = std::move(kitaplar);
    for (int i = 0; i < v->kitaplar.size(); ++i)
        v->sira.insert(v->kitaplar[i]->kimlik, i);
    return v;
}

// Bozuk dosyada (okuma hatası, sınır dışı sayı, sıkıştırma hatası) nullptr; çağıran ayrıca istisnaları yakalar.
std::shared_ptr<AramaDizini::Veri> onbellektenOku(const QString& dosya, const QString& anahtar,
                                                  const std::atomic<bool>& dur)
{
    QFile f(dosya);
    if (!f.open(QIODevice::ReadOnly))
        return nullptr;
    QDataStream g(&f);
    g.setVersion(QDataStream::Qt_6_5);
    quint32 im = 0, surum = 0, kitapSayisi = 0;
    QString okunanAnahtar;
    g >> im >> surum >> okunanAnahtar >> kitapSayisi;
    if (g.status() != QDataStream::Ok || im != BICIM_IMI || surum != BICIM_SURUMU || okunanAnahtar != anahtar)
        return nullptr;
    QList<KitapP> kitaplar;
    for (quint32 i = 0; i < kitapSayisi; ++i) {
        if (dur.load())
            return nullptr;
        auto k = std::make_shared<AramaDizini::Kitap>();
        quint32 bolumSayisi = 0;
        g >> k->kimlik >> k->baslik >> k->risale >> bolumSayisi;
        if (g.status() != QDataStream::Ok || bolumSayisi > 100000 || kitapSayisi > 100000)
            return nullptr;
        k->bolumler.reserve(bolumSayisi);
        for (quint32 j = 0; j < bolumSayisi; ++j) {
            AramaDizini::Bolum b;
            qint32 uzunluk = 0;
            QByteArray sikisik;
            g >> b.baslik;
            if (!listeOku(g, b.sayfaBaslari) || !listeOku(g, b.sayfaNolari) || !listeOku(g, b.bloklar)
                || !listeOku(g, b.isaretler) || !listeOku(g, b.hucreSinirlari))
                return nullptr;
            g >> uzunluk;
            if (g.status() != QDataStream::Ok || uzunluk < 0 || uzunluk > EN_COK_METIN)
                return nullptr;
            g >> sikisik;
            if (g.status() != QDataStream::Ok)
                return nullptr;
            const QByteArray ham = qUncompress(sikisik);
            if (ham.size() != qsizetype(uzunluk) * 2)
                return nullptr;
            b.metin = QString(reinterpret_cast<const QChar*>(ham.constData()), ham.size() / 2);
            k->bolumler << std::move(b);
        }
        kitaplar << k;
    }
    quint32 son = 0;
    g >> son;
    if (g.status() != QDataStream::Ok || son != SON_IMI)
        return nullptr;
    return veriKur(std::move(kitaplar));
}

bool onbellegeYaz(const QString& dosya, const QString& anahtar, const AramaDizini::Veri& v)
{
    if (!QDir().mkpath(QFileInfo(dosya).path()))
        return false;
    QSaveFile f(dosya);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    QDataStream g(&f);
    g.setVersion(QDataStream::Qt_6_5);
    g << BICIM_IMI << BICIM_SURUMU << anahtar << quint32(v.kitaplar.size());
    for (const KitapP& k : v.kitaplar) {
        g << k->kimlik << k->baslik << k->risale << quint32(k->bolumler.size());
        for (const AramaDizini::Bolum& b : k->bolumler) {
            const QByteArray ham = QByteArray::fromRawData(reinterpret_cast<const char*>(b.metin.constData()),
                                                           b.metin.size() * 2);
            g << b.baslik;
            listeYaz(g, b.sayfaBaslari);
            listeYaz(g, b.sayfaNolari);
            listeYaz(g, b.bloklar);
            listeYaz(g, b.isaretler);
            listeYaz(g, b.hucreSinirlari);
            g << qint32(b.metin.size()) << qCompress(ham, 1);
        }
    }
    g << SON_IMI;
    return g.status() == QDataStream::Ok && f.commit();
}

QString yerMetni(const AramaDizini::Bolum& b, int ham)
{
    // konum::sayfaSirasi kuralı: başı ≤ ham olan son sayfa (boş sayfa atlanır); hiçbiri değilse ilk sayfa.
    int bulunan = 0;
    for (int i = 0; i < b.sayfaBaslari.size(); ++i)
        if (b.sayfaBaslari[i] >= 0 && b.sayfaBaslari[i] <= ham)
            bulunan = i;
    const int no = bulunan < b.sayfaNolari.size() ? b.sayfaNolari[bulunan] : 0;
    return no > 0 ? QStringLiteral("%1 · s. %2").arg(b.baslik).arg(no) : b.baslik;
}

// Parçacık: eşleşmenin önünden en çok ONCE, ardından en çok SONRA karakter; blok sınırında kesilir (bölüm metninde
// bloklar ayraçsız bitişiktir), pencere sınırında sözcük başına/sonuna çekilir ve "…" alır.
constexpr int ONCE = 70;
constexpr int SONRA = 110;

void parcacikKur(const AramaDizini::Bolum& b, int ham, int n, AramaSonucu& s)
{
    const QString& m = b.metin;
    const int uzunluk = int(m.size());
    // Eşleşmeyi içeren bloğun sınırları.
    auto it = std::upper_bound(b.bloklar.cbegin(), b.bloklar.cend(), ham);
    const int blokBas = it == b.bloklar.cbegin() ? 0 : *std::prev(it);
    auto sonIt = std::upper_bound(b.bloklar.cbegin(), b.bloklar.cend(), ham + n - 1);
    const int blokSon = sonIt == b.bloklar.cend() ? uzunluk : *sonIt;

    int bas = std::max(blokBas, ham - ONCE);
    bool basKesik = false;
    if (bas > blokBas) {
        int i = bas;
        while (i < ham && !m.at(i).isSpace())
            ++i;
        if (i < ham)
            bas = i + 1;
        basKesik = true;
    }
    int son = std::min(blokSon, ham + n + SONRA);
    bool sonKesik = false;
    if (son < blokSon) {
        int i = son;
        while (i > ham + n && !m.at(i - 1).isSpace())
            --i;
        if (i > ham + n)
            son = i - 1;
        sonKesik = true;
    }
    // Gösterim: dipnot işaretleri ve görünmez karakterler atılır, satır sonları boşluk olur.
    const auto temiz = [&](int a, int z) {
        QString t;
        t.reserve(z - a);
        auto it = std::upper_bound(b.isaretler.cbegin(), b.isaretler.cend(), a);   // çiftler: çift indis = bas
        qsizetype k = it - b.isaretler.cbegin();
        if (k % 2 == 1)
            --k;   // a bir işaretin içinde
        else if (k > 0)
            k -= 2;
        for (int i = a; i < z; ++i) {
            while (k + 1 < b.isaretler.size() && b.isaretler[k + 1] <= i)
                k += 2;
            if (k + 1 < b.isaretler.size() && b.isaretler[k] <= i && i < b.isaretler[k + 1])
                continue;
            const QChar c = m.at(i);
            if (gorunmez(c.unicode()))
                continue;
            t += parcacikBoslugu(c) ? QChar(u' ') : c;
        }
        return t;
    };
    s.once = temiz(bas, ham);
    s.eslesme = temiz(ham, ham + n);
    s.sonra = temiz(ham + n, son);
    if (basKesik)
        s.once.prepend(u'…');
    if (sonKesik)
        s.sonra.append(u'…');
}

} // namespace

// ---- AramaDizini ----

AramaDizini::AramaDizini(const Kulliyat& kulliyat, QString onbellekDizini, QObject* ebeveyn)
    : QObject(ebeveyn), kulliyat_(kulliyat), onbellekDizini_(std::move(onbellekDizini))
{
}

AramaDizini::~AramaDizini()
{
    durdur();
}

void AramaDizini::durdur()
{
    durdur_ = true;
    ekIptal_ = true;
    for (QThread** is : {&is_, &ekIs_})
        if (*is) {
            (*is)->wait();
            delete *is;
            *is = nullptr;
        }
}

bool AramaDizini::hazir() const
{
    return hazir_;
}

QString AramaDizini::hata() const
{
    return hata_;
}

bool AramaDizini::onbellektenYuklendi() const
{
    return onbellekten_;
}

std::shared_ptr<const AramaDizini::Veri> AramaDizini::veri() const
{
    QMutexLocker k(&kilit_);
    return veri_;
}

std::shared_ptr<const AramaDizini::Veri> AramaDizini::ek() const
{
    QMutexLocker k(&kilit_);
    return ek_;
}

// ---- eklenen kitaplar ----

void AramaDizini::ekKitaplarAyarla(const QList<KitapBilgisi>& kitaplar)
{
    const auto ayni = [](const KitapBilgisi& a, const KitapBilgisi& b) {
        return a.kimlik == b.kimlik && a.baslik == b.baslik && a.kaynak == b.kaynak;
    };
    if (durdur_ || std::equal(kitaplar.cbegin(), kitaplar.cend(), ekIstenen_.cbegin(), ekIstenen_.cend(), ayni))
        return;
    ekIstenen_ = kitaplar;
    ekYenilenecek_.removeIf([&](const QString& k) {
        return std::none_of(kitaplar.cbegin(), kitaplar.cend(), [&](const KitapBilgisi& kb) { return kb.kimlik == k; });
    });
    for (const KitapBilgisi& okunan : std::as_const(ekOkunan_))
        if (std::none_of(kitaplar.cbegin(), kitaplar.cend(), [&](const KitapBilgisi& kb) {
                return kb.kimlik == okunan.kimlik && kb.kaynak == okunan.kaynak;
            }))
            ekGecersiz_.insert(okunan.kimlik);
    ekYerlestir({});
    if (!ekIs_)
        ekKur();   // sürüyorsa bitince eksik kalanlar okunur
}

void AramaDizini::ekKitapYenile(const QString& kimlik)
{
    const auto bu = [&](const KitapBilgisi& kb) { return kb.kimlik == kimlik; };
    if (durdur_ || std::none_of(ekIstenen_.cbegin(), ekIstenen_.cend(), bu))
        return;
    ekYenilenecek_.insert(kimlik);
    if (std::any_of(ekOkunan_.cbegin(), ekOkunan_.cend(), bu))
        ekGecersiz_.insert(kimlik);   // şu an okunan, değişmeden önceki paket olabilir: sonucu atılır, yeniden okunur
    if (!ekIs_)
        ekKur();   // sürüyorsa bitince okunur
}

// Dizin = istenen listenin eldeki (dizinde olan + yeni okunan) kitapları, liste sırasıyla.
void AramaDizini::ekYerlestir(const QList<std::shared_ptr<const Kitap>>& okunan)
{
    QHash<QString, KitapP> eldeki;
    if (const auto onceki = ek())
        for (const KitapP& k : onceki->kitaplar)
            eldeki.insert(k->kimlik, k);
    for (const KitapP& k : okunan)
        eldeki.insert(k->kimlik, k);
    QList<KitapP> sirali;
    for (const KitapBilgisi& kb : std::as_const(ekIstenen_)) {
        KitapP k = eldeki.value(kb.kimlik);
        if (!k)
            continue;
        if (k->baslik != kb.baslik) {
            auto yeni = std::make_shared<Kitap>(*k);   // bölümler örtük paylaşılır
            yeni->baslik = kb.baslik;
            k = yeni;
        }
        sirali << k;
    }
    QMutexLocker k(&kilit_);
    ek_ = veriKur(std::move(sirali));
    ++ekNesil_;
    if (sonKitap_ && sonKitap_->kimlik.startsWith(QLatin1String("u-")))
        sonKitap_.reset();   // silinmiş ya da yeniden inmiş olabilir
}

void AramaDizini::ekKur()
{
    const auto var = ek();
    QList<KitapBilgisi> eksik;
    for (const KitapBilgisi& kb : std::as_const(ekIstenen_))
        if (!var->sira.contains(kb.kimlik) || ekYenilenecek_.contains(kb.kimlik))
            eksik << kb;
    for (const KitapBilgisi& kb : std::as_const(eksik))
        ekYenilenecek_.remove(kb.kimlik);
    if (eksik.isEmpty()) {
        emit ekKitaplarHazir();
        return;
    }
    if (QCoreApplication::instance())
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &AramaDizini::durdur,
                Qt::UniqueConnection);
    ekIptal_ = false;
    ekOkunan_ = eksik;
    ekGecersiz_.clear();
    ekIs_ = QThread::create([this, eksik, kok = kulliyat_.kok()] {
        const Kulliyat yerel(kok);   // okuyucunun önbelleği ve kilidiyle çekişmez (kitabın yolu kitap bilgisindedir)
        QList<KitapP> kurulan;
        for (const KitapBilgisi& kb : eksik) {
            if (ekIptal_)
                break;
            try {
                if (auto k = kitapKur(yerel, kb, [this] { return ekIptal_.load(); }))
                    kurulan << k;
            } catch (const std::exception& h) {
                qCWarning(lcArama).noquote() << "Eklenen kitap dizine alınamadı:" << kb.kimlik << h.what();
            }
        }
        QMetaObject::invokeMethod(this, [this, kurulan] {
            if (!ekIs_)
                return;   // durduruldu
            ekIs_->wait();
            delete ekIs_;
            ekIs_ = nullptr;
            if (durdur_)
                return;
            QList<KitapP> gecerli;
            for (const KitapP& k : kurulan)
                if (!ekGecersiz_.contains(k->kimlik))
                    gecerli << k;
            QSet<QString> denenen;
            for (const KitapBilgisi& kb : std::as_const(ekOkunan_))
                if (!ekGecersiz_.contains(kb.kimlik))
                    denenen.insert(kb.kimlik);
            ekOkunan_.clear();
            ekGecersiz_.clear();
            ekYerlestir(gecerli);
            emit ekKitaplarHazir();
            // Okunurken listeye girenler (ve çıkıp dönenler) sırada; okunamayan kitap tek başına yeni iş başlatmaz.
            const auto v = ek();
            if (!ekIs_ && std::any_of(ekIstenen_.cbegin(), ekIstenen_.cend(), [&](const KitapBilgisi& kb) {
                    return (!v->sira.contains(kb.kimlik) && !denenen.contains(kb.kimlik))
                           || ekYenilenecek_.contains(kb.kimlik);
                }))
                ekKur();
        }, Qt::QueuedConnection);
    });
    ekIs_->setObjectName(QStringLiteral("kelam-arama-ek"));
    ekIs_->start(QThread::LowPriority);
}

void AramaDizini::hazirla()
{
    if (is_ || hazir_)
        return;
    durdur_ = false;
    hata_.clear();
    if (QCoreApplication::instance())
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &AramaDizini::durdur,
                Qt::UniqueConnection);
    const QString kok = kulliyat_.kok();
    const QString dosya = onbellekDizini_.isEmpty() ? QString() : onbellekDizini_ + u'/' + DOSYA_ADI;
    is_ = QThread::create([this, kok, dosya] {
        QElapsedTimer t;
        t.start();
        const QString anahtar = onbellekAnahtari(kok);
        std::shared_ptr<Veri> v;
        if (!dosya.isEmpty()) {
            try {   // bit kayması bad_alloc/istisna verse de süreç sonlanmaz; yeniden kurulur
                v = onbellektenOku(dosya, anahtar, durdur_);
            } catch (const std::exception& h) {
                qCWarning(lcArama).noquote() << "Arama önbelleği okunamadı, yeniden kurulacak:" << h.what();
                v.reset();
            }
        }
        const bool onbellekten = bool(v);
        QString hata;
        if (!v && !durdur_) {
            try {
                // Kendi Kulliyat örneği: okuyucunun önbelleği ve kilidiyle çekişmez; bitince belleği bırakılır.
                const Kulliyat yerel(kok);
                const QList<KitapBilgisi> kitaplar = aramaKitapSirasi(yerel);
                QList<KitapP> kurulan;
                for (int i = 0; i < kitaplar.size() && !durdur_; ++i) {
                    try {
                        if (auto k = kitapKur(yerel, kitaplar[i], [this] { return durdur_.load(); }))
                            kurulan << k;
                    } catch (const std::exception& h) {
                        qCWarning(lcArama).noquote() << "Kitap dizine alınamadı:" << kitaplar[i].kimlik << h.what();
                    }
                    QMetaObject::invokeMethod(this, [this, i, n = int(kitaplar.size())] { emit ilerledi(i + 1, n); },
                                              Qt::QueuedConnection);
                }
                if (!durdur_) {
                    v = veriKur(std::move(kurulan));
                    if (!dosya.isEmpty() && !onbellegeYaz(dosya, anahtar, *v))
                        qCWarning(lcArama).noquote() << "Arama önbelleği yazılamadı:" << dosya;
                }
            } catch (const std::exception& h) {
                hata = QString::fromStdString(h.what());
            }
        }
        if (durdur_)
            return;
        const qint64 sure = t.elapsed();
        QMetaObject::invokeMethod(this, [this, v, onbellekten, hata, sure] {
            if (is_) {
                is_->wait();
                delete is_;
                is_ = nullptr;
            }
            if (v) {
                {
                    QMutexLocker k(&kilit_);
                    veri_ = v;
                    sonKitap_.reset();
                }
                onbellekten_ = onbellekten;
                hazir_ = true;
                qCInfo(lcArama).noquote() << QStringLiteral("Arama dizini hazır: %1 ms (%2)")
                                                 .arg(sure)
                                                 .arg(onbellekten ? QStringLiteral("önbellekten") : QStringLiteral("kuruldu"));
            } else {
                hata_ = hata.isEmpty() ? QStringLiteral("Arama dizini kurulamadı") : hata;
                qCWarning(lcArama).noquote() << hata_;
            }
            emit hazirlandi();
        }, Qt::QueuedConnection);
    });
    is_->setObjectName(QStringLiteral("kelam-arama-dizini"));
    is_->start(QThread::LowPriority);
}

std::shared_ptr<const AramaDizini::Kitap> AramaDizini::kitapVerisi(const QString& kimlik,
                                                                   const std::function<bool()>& iptal) const
{
    const auto v = veri();
    for (const auto& d : {v, ek()})
        if (d)
            if (const auto it = d->sira.constFind(kimlik); it != d->sira.cend())
                return d->kitaplar.at(*it);
    // Dizin hazırsa külliyatın bütün kitapları oradadır; eklenen kitap (ek dizine daha girmemişse) diskten okunur.
    if (v && !kimlik.startsWith(QLatin1String("u-")))
        return nullptr;
    quint64 nesil = 0;
    {
        QMutexLocker k(&kilit_);
        if (sonKitap_ && sonKitap_->kimlik == kimlik)
            return sonKitap_;
        nesil = ekNesil_;
    }
    try {
        const std::optional<KitapBilgisi> kb = kulliyat_.kitap(kimlik);
        if (!kb)
            return nullptr;
        KitapP kitap = kitapKur(kulliyat_, *kb, iptal);
        if (!kitap)
            return nullptr;   // iptal: yarım kitap saklanmaz
        QMutexLocker k(&kilit_);
        if (nesil == ekNesil_)   // okunurken eklenen kitapların listesi değişmediyse
            sonKitap_ = kitap;
        return kitap;
    } catch (const std::exception& h) {
        qCWarning(lcArama).noquote() << "Kitap aranamadı:" << kimlik << h.what();
        return nullptr;
    }
}

QString AramaDizini::kitapBasligi(const QString& kimlik) const
{
    for (const auto& d : {veri(), ek()})
        if (d)
            if (const auto it = d->sira.constFind(kimlik); it != d->sira.cend())
                return d->kitaplar.at(*it)->baslik;
    try {
        const std::optional<KitapBilgisi> kb = kulliyat_.kitap(kimlik);
        return kb ? kb->baslik : QString();
    } catch (const std::exception&) {
        return {};
    }
}

int AramaDizini::kitapSirasi(const QString& kimlik) const
{
    const auto v = veri();
    if (!v)
        return -1;
    if (const auto it = v->sira.constFind(kimlik); it != v->sira.cend())
        return *it;
    const auto e = ek();
    const int i = e ? e->sira.value(kimlik, -1) : -1;
    return i < 0 ? -1 : int(v->kitaplar.size()) + i;
}

QList<AramaSonucu> AramaDizini::ara(const QString& sorgu, const AramaKapsami& kapsam, bool sapkasiz, int sinir,
                                    QHash<QString, int>* kitapSayilari, const std::function<bool()>& iptal) const
{
    QList<AramaSonucu> sonuclar;
    if (sorgu.isEmpty())
        return sonuclar;
    QList<KitapP> kitaplar;
    if (kapsam.tur == AramaKapsami::Kitap) {
        if (KitapP k = kitapVerisi(kapsam.kitap, iptal))
            kitaplar << k;
    } else if (const auto v = veri()) {
        for (const KitapP& k : v->kitaplar)
            if (kapsam.tur == AramaKapsami::Tumu || k->risale)
                kitaplar << k;
        if (const auto e = ek(); e && kapsam.tur == AramaKapsami::Tumu)
            kitaplar << e->kitaplar;
    }

    // Sorgu tarama tablosuyla katlanır, görünmez karakterleri atılır.
    const KarakterTablosu& t = taramaTablosu(sapkasiz);
    QString q;
    for (QChar c : sorgu)
        if (t[c.unicode()] != ATLA)
            q += QChar(t[c.unicode()]);
    if (q.isEmpty())
        return sonuclar;
    const char16_t* sq = reinterpret_cast<const char16_t*>(q.constData());
    const qsizetype n = q.size();
    const char16_t q0 = sq[0];
    for (const KitapP& k : kitaplar) {
        int sayi = 0;
        for (int bi = 0; bi < k->bolumler.size(); ++bi) {
            if (iptal && iptal())
                return sonuclar;
            const Bolum& b = k->bolumler[bi];
            const char16_t* m = reinterpret_cast<const char16_t*>(b.metin.constData());
            const qsizetype uzun = b.metin.size();
            for (qsizetype i = 0; i < uzun; ++i) {
                if (t[m[i]] != q0)   // eşleşme görünmez karakterle başlamaz (q0 hiçbir zaman ATLA değil)
                    continue;
                // Sorgunun kalanı; metindeki görünmez karakterler atlanır, sonucun uzunluğu metindeki gerçek aralık.
                qsizetype j = 1, e = i + 1;
                while (j < n && e < uzun) {
                    const char16_t c = t[m[e]];
                    if (c == ATLA) {
                        ++e;
                        continue;
                    }
                    if (c != sq[j])
                        break;
                    ++j;
                    ++e;
                }
                if (j < n)
                    continue;
                // Hücreler metinde ayraçsız bitişik: "1" ile "23" hücreleri "123" vermez (sınırda başlamak serbest).
                if (const auto h = std::upper_bound(b.hucreSinirlari.cbegin(), b.hucreSinirlari.cend(), qint32(i));
                    h != b.hucreSinirlari.cend() && *h < e)
                    continue;
                const int bas = int(i), aralik = int(e - i);
                ++sayi;
                if (sonuclar.size() < sinir) {
                    AramaSonucu s;
                    s.kitap = k->kimlik;
                    s.bolum = bi;
                    s.ham = bas;
                    s.uzunluk = aralik;
                    s.yer = yerMetni(b, bas);
                    parcacikKur(b, bas, aralik, s);
                    sonuclar << std::move(s);
                } else if (!kitapSayilari) {
                    return sonuclar;
                }
                i = e - 1;   // örtüşmeyen eşleşmeler
            }
        }
        if (kitapSayilari && sayi > 0)
            kitapSayilari->insert(k->kimlik, sayi);
    }
    return sonuclar;
}

} // namespace kelam
