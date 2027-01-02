#include "sunum/BolumYerleri.h"

#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/Dokunus.h"

#include <QLoggingCategory>
#include <QMutex>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

namespace kelam::sunum {
namespace {

Q_LOGGING_CATEGORY(lcYer, "kelam.sunum")

constexpr char16_t YUMUSAK_TIRE = 0x00AD;
// Bundan kısa çevre metni (boşluksuz) birden çok yerde geçiyorsa hangisi olduğu bilinemez.
constexpr int AYIRT_EDEN_CEVRE = 24;
constexpr int ONBELLEK_BOLUMU = 4;

QString tiresiz(QString s)
{
    return s.remove(QChar(YUMUSAK_TIRE));
}

QString sikistir(const QString& s)
{
    QString o;
    o.reserve(s.size());
    for (QChar c : s)
        if (!c.isSpace() && c.unicode() != YUMUSAK_TIRE)
            o.append(c);
    return o;
}

using Aralik = std::pair<int, int>;

class KelimeYeri {
public:
    KelimeYeri(const BolumMetni& m, const KisiOzeti& o) : m_(m), ozet_(o), metin_(m.bolum().metin) {}

    std::optional<Aralik> bul(const Bakis& b) const
    {
        const int konum = konum::coz(metin_, b.locatorJson.value_or(QString())).value_or(-1);
        for (const int k : {konum, b.konum})
            if (const auto i = kelimeSirasi(k))
                if (const auto a = eslesen(*i, b))
                    return a;
        return cevreden(b);
    }

private:
    // Ofsetteki kelime; ofset kelimenin önündeki noktalamadaysa ardından gelen.
    std::optional<qsizetype> kelimeSirasi(int ofset) const
    {
        if (ofset < 0)
            return std::nullopt;
        const auto& l = m_.kelimeler();
        const auto it = std::partition_point(l.cbegin(), l.cend(), [&](const Aralik& a) { return a.second <= ofset; });
        if (it == l.cend() || it->first > ofset + 2)
            return std::nullopt;
        return it - l.cbegin();
    }

    // i. kelimeden başlayan söz bakılan yazılış mı (birkaç kelime olabilir).
    std::optional<Aralik> eslesen(qsizetype i, const Bakis& b) const
    {
        const auto& l = m_.kelimeler();
        const int bas = l.at(i).first;
        if (b.katliYazilis.trimmed().isEmpty()) {   // eski kayıt: yazılış yok, kelime çevre metninde ya da sözcüğün kendisi
            const QString kelime = tiresiz(metin_.mid(bas, l.at(i).second - bas));
            const bool ayni = b.cevreMetin.isEmpty()
                                  ? katliAnahtar(kelime) == ozet_.sozcukler.value(b.sozcuk).katliAnahtar
                                  : b.cevreMetin.contains(kelime);
            return ayni ? std::optional(l.at(i)) : std::nullopt;
        }
        for (qsizetype j = i; j < l.size(); ++j) {
            const QString katli = katliAnahtar(tiresiz(metin_.mid(bas, l.at(j).second - bas)));
            if (katli == b.katliYazilis)
                return Aralik{bas, l.at(j).second};
            if (katli.size() >= b.katliYazilis.size() || !b.katliYazilis.startsWith(katli))
                break;
        }
        return std::nullopt;
    }

    // Metin değişmiş ya da konum kaymış: çevre metninin bölümdeki geçişi, içinde ortaya en yakın bakılan yazılış.
    std::optional<Aralik> cevreden(const Bakis& b) const
    {
        const QString aranan = sikistir(b.cevreMetin);
        const QString& s = m_.sikisik();
        if (aranan.isEmpty() || b.katliYazilis.trimmed().isEmpty())
            return std::nullopt;
        qsizetype enIyi = -1;
        int uzaklik = std::numeric_limits<int>::max(), sayi = 0;
        for (qsizetype i = s.indexOf(aranan); i >= 0; i = s.indexOf(aranan, i + 1)) {
            ++sayi;
            if (const int u = std::abs(m_.ofset(i) - b.konum); u < uzaklik) {
                uzaklik = u;
                enIyi = i;
            }
        }
        if (enIyi < 0 || (sayi > 1 && aranan.size() < AYIRT_EDEN_CEVRE))
            return std::nullopt;
        const int bas = m_.ofset(enIyi), son = m_.ofset(enIyi + aranan.size() - 1) + 1;
        const auto& l = m_.kelimeler();
        std::optional<Aralik> bulunan;
        int en = std::numeric_limits<int>::max();
        const auto ilk = std::partition_point(l.cbegin(), l.cend(), [&](const Aralik& a) { return a.first < bas; });
        for (auto it = ilk; it != l.cend() && it->first < son; ++it) {
            const auto a = eslesen(it - l.cbegin(), b);
            if (!a || a->second > son)
                continue;
            // Çevre, bakılanın iki yanından en çok BAGLAM_KARAKTERI harftir; paragraf ucunda bir yanı kısadır.
            const int u = std::min(std::abs(a->first - bas - BAGLAM_KARAKTERI), std::abs(son - a->second - BAGLAM_KARAKTERI));
            if (u < en) {
                en = u;
                bulunan = a;
            }
        }
        return bulunan;
    }

    const BolumMetni& m_;
    const KisiOzeti& ozet_;
    const QString& metin_;
};

std::optional<KisiIsareti> notYeri(const Bolum& bolum, const KisiNotu& n)
{
    const Isaret& i = n.isaret;
    KisiIsareti k;
    k.anahtar = i.anahtar;
    k.alinti = i.secili;
    k.notMetni = i.notlu() ? i.notMetni : QString();
    k.gun = i.olusturma;
    k.seq = n.seq;
    if (n.bolumNotu()) {
        k.tur = KisiIsareti::Tur::BolumNotu;
        return k;
    }
    const auto referans = CapaCozucu::referans(i.basKonum.value_or(QString()), i.sonKonum.value_or(QString()), i.secili);
    const auto a = CapaCozucu::coz(bolum.metin, i.bas, i.son, i.secili, referans);
    if (!a || a->son <= a->bas)
        return std::nullopt;
    k.bas = a->bas;
    k.son = a->son;
    if (n.notAl()) {
        k.tur = KisiIsareti::Tur::Not;
        k.bas = k.son = anytype::cumleSonu(bolum, a->son);
    } else if (i.tur == TUR_ALT_CIZGI) {
        k.tur = KisiIsareti::Tur::AltiCizili;
    }
    return k;
}

} // namespace

BolumMetni::BolumMetni(Bolum bolum) : bolum_(std::make_unique<const Bolum>(std::move(bolum)))
{
    kelimeler_ = bolumKelimeleri(*bolum_);
    const QString& m = bolum_->metin;
    sikisik_.reserve(m.size());
    harita_.reserve(m.size());
    for (int i = 0; i < int(m.size()); ++i) {
        if (m.at(i).isSpace() || m.at(i).unicode() == YUMUSAK_TIRE)
            continue;
        sikisik_.append(m.at(i));
        harita_.append(i);
    }
}

BolumMetni::~BolumMetni() = default;

KisiBolumu yerBul(const BolumMetni& metin, const KisiOzeti& ozet, const QString& kitap, int bolum,
                  const std::atomic_bool& iptal)
{
    KisiBolumu y;
    const auto k = ozet.kitaplar.constFind(kitap);
    if (k == ozet.kitaplar.cend())
        return y;
    for (const qsizetype i : k->bolumNotlari.value(bolum)) {
        if (iptal.load(std::memory_order_relaxed))
            return y;
        const KisiNotu& n = k->notlar.at(i);
        if (auto isaret = notYeri(metin.bolum(), n))
            y.isaretler.append(*std::move(isaret));
        else
            y.yersizler.insert(n.isaret.anahtar);
    }
    const KelimeYeri yer(metin, ozet);
    QSet<std::pair<QString, Aralik>> gorulen;
    for (const qsizetype i : k->bolumBakislari.value(bolum)) {   // yeniden eskiye: ilk görülen en yenisi
        if (iptal.load(std::memory_order_relaxed))
            return y;
        const KisiBakisi& b = k->bakislar.at(i);
        const auto a = yer.bul(b.bakis);
        if (!a) {
            y.yersizler.insert(b.bakis.anahtar);
            continue;
        }
        const std::pair anahtar{b.bakis.sozcuk, *a};
        if (gorulen.contains(anahtar))
            continue;
        gorulen.insert(anahtar);
        KisiIsareti isaret;
        isaret.tur = KisiIsareti::Tur::Kelime;
        isaret.anahtar = b.bakis.anahtar;
        isaret.bas = a->first;
        isaret.son = a->second;
        isaret.alinti = tiresiz(metin.bolum().metin.mid(a->first, a->second - a->first)).simplified();
        isaret.sozcuk = b.bakis.sozcuk;
        isaret.gun = b.bakis.tarih;
        isaret.seq = b.seq;
        y.isaretler.append(std::move(isaret));
    }
    std::stable_sort(y.isaretler.begin(), y.isaretler.end(), [](const KisiIsareti& a, const KisiIsareti& b) {
        if (a.bas != b.bas)
            return a.bas < b.bas;
        return a.gun != b.gun ? a.gun > b.gun : a.seq > b.seq;
    });
    return y;
}

// ---- YerBulucu ----

// Son bölümlerin hazır metni (havuz iş parçacıkları paylaşır).
struct YerBulucu::Onbellek {
    QMutex kilit;
    QList<std::pair<std::pair<QString, int>, std::shared_ptr<const BolumMetni>>> bolumler;   // en yeni sonda

    std::shared_ptr<const BolumMetni> al(const Kulliyat& kulliyat, const QString& kitap, int bolum)
    {
        const std::pair anahtar{kitap, bolum};
        {
            const QMutexLocker k(&kilit);
            for (qsizetype i = 0; i < bolumler.size(); ++i)
                if (bolumler.at(i).first == anahtar) {
                    bolumler.move(i, bolumler.size() - 1);
                    return bolumler.last().second;
                }
        }
        const auto bilgi = kulliyat.kitap(kitap);
        if (!bilgi)
            return nullptr;
        auto m = std::make_shared<const BolumMetni>(kulliyat.bolum(*bilgi, bolum));
        const QMutexLocker k(&kilit);
        bolumler.append({anahtar, m});
        if (bolumler.size() > ONBELLEK_BOLUMU)
            bolumler.removeFirst();
        return m;
    }
    void unut(const QString& kitap)
    {
        const QMutexLocker k(&kilit);
        bolumler.removeIf([&](const auto& b) { return b.first.first == kitap; });
    }
};

YerBulucu::YerBulucu(std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QObject(ebeveyn), kulliyat_(std::move(kulliyat)), onbellek_(std::make_shared<Onbellek>())
{
    havuz_.setObjectName(QStringLiteral("kelam-sunum-yer"));
    havuz_.setMaxThreadCount(2);
}

YerBulucu::~YerBulucu()
{
    birak();
    havuz_.waitForDone();
}

void YerBulucu::birak()
{
    for (BolumDurumu& b : bolumler_)
        b.iptal->store(true);
    bolumler_.clear();
}

KisiBolumuP YerBulucu::bolum(const QString& id, const QString& kitap, int bolum) const
{
    if (kitap != kitap_)
        return nullptr;
    const auto b = bolumler_.constFind(bolum);
    return b == bolumler_.cend() ? nullptr : b->sonuclar.value(id).yerler;
}

void YerBulucu::kisiler(const QList<Kisi>& liste)
{
    kisiler_ = liste;
    QSet<QString> kalan;
    for (const Kisi& k : liste)
        kalan.insert(k.id);
    QList<int> degisen;
    for (auto b = bolumler_.begin(); b != bolumler_.end(); ++b) {
        const auto dustu = b->sonuclar.removeIf([&](const auto& s) { return !kalan.contains(s.key()); });
        b->aranan.removeIf([&](const auto& s) { return !kalan.contains(s.key()); });
        if (dustu > 0)
            degisen << b.key();
    }
    const QString kitap = kitap_;
    for (const int b : std::as_const(degisen))
        emit degisti(kitap, b);
    baslat();
}

void YerBulucu::iste(const QString& kitap, const QList<int>& bolumler)
{
    if (kitap != kitap_) {
        birak();
        kitap_ = kitap;
    }
    istenen_ = bolumler;
    bolumler_.removeIf([&](const auto& b) {
        if (bolumler.contains(b.key()))
            return false;
        b.value().iptal->store(true);
        return true;
    });
    baslat();
}

void YerBulucu::kitapDegisti(const QString& kitap)
{
    onbellek_->unut(kitap);
    if (kitap != kitap_)
        return;
    birak();
    for (const int b : std::as_const(istenen_))
        emit degisti(kitap, b);
    baslat();
}

void YerBulucu::baslat()
{
    int oncelik = int(istenen_.size());
    for (const int bolum : std::as_const(istenen_)) {
        BolumDurumu& d = bolumler_[bolum];
        QList<Kisi> is;
        for (const Kisi& k : std::as_const(kisiler_)) {
            if (d.sonuclar.value(k.id).ozet == k.ozet || d.aranan.value(k.id) == k.ozet)
                continue;
            d.aranan.insert(k.id, k.ozet);
            is << k;
        }
        --oncelik;
        if (is.isEmpty())
            continue;
        havuz_.start([this, is, kitap = kitap_, bolum, iptal = d.iptal, kulliyat = kulliyat_, onbellek = onbellek_] {
            std::shared_ptr<const BolumMetni> metin;
            for (const Kisi& k : is) {
                if (iptal->load())
                    return;
                auto y = std::make_shared<KisiBolumu>();
                const auto kitapVar = k.ozet->kitaplar.constFind(kitap);
                // Bu bölümde izi olmayan için bölüm okunmaz.
                if (kitapVar != k.ozet->kitaplar.cend()
                    && (kitapVar->bolumNotlari.contains(bolum) || kitapVar->bolumBakislari.contains(bolum))) {
                    try {
                        if (!metin)
                            metin = onbellek->al(*kulliyat, kitap, bolum);
                        if (metin)
                            *y = yerBul(*metin, *k.ozet, kitap, bolum, *iptal);
                    } catch (const KulliyatHatasi&) {
                        qCWarning(lcYer) << "Bölüm okunamadı";   // ileti kitabın kimliğini taşır: yazılmaz
                    }
                }
                if (iptal->load())
                    return;
                // Yıkıcı havuzu bekler: this iş sürerken yaşar; kuyruktaki çağrı nesneyle birlikte düşer.
                QMetaObject::invokeMethod(this, [this, kitap, bolum, iptal, id = k.id, ozet = k.ozet, y] {
                    al(kitap, bolum, iptal, id, ozet, y);
                }, Qt::QueuedConnection);
            }
        }, oncelik);
    }
}

void YerBulucu::al(const QString& kitap, int bolum, const std::shared_ptr<std::atomic_bool>& is, const QString& id,
                   const KisiOzetiP& ozet, const KisiBolumuP& yerler)
{
    if (is->load() || kitap != kitap_)
        return;
    const auto b = bolumler_.find(bolum);
    if (b == bolumler_.end() || b->aranan.value(id) != ozet)   // kişi düştü ya da yeni özeti aranıyor
        return;
    b->aranan.remove(id);
    b->sonuclar.insert(id, {ozet, yerler});
    emit degisti(kitap, bolum);
}

} // namespace kelam::sunum
