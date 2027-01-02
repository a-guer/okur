#include "sunum/KisiIstatistigi.h"

#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/anytype/KitapOzellikleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/PencereSunumu.h"

#include <QLoggingCategory>
#include <QMutex>

#include <algorithm>
#include <utility>

namespace kelam::sunum {
namespace {

Q_LOGGING_CATEGORY(lcIstatistik, "kelam.sunum")

template <typename Is>
void kitaplarda(const KisiOzeti& o, const QString& kitap, Is&& is)
{
    for (auto k = o.kitaplar.cbegin(); k != o.kitaplar.cend(); ++k)
        if (kitap.isEmpty() || k.key() == kitap)
            is(k.key(), k.value());
}

bool acmis(const KisiKitabi& k)
{
    return k.durum && (k.durum->ilerleme > 0 || !k.durum->konumJson.isEmpty() || k.durum->sonOkuma > 0);
}

} // namespace

KitapIstatistigi hazirIstatistik(const KisiOzeti& ozet, const QString& kitap)
{
    KitapIstatistigi i;
    i.genelSure = ozet.genelSure;
    i.genelGun = ozet.genelGun;
    if (const auto k = ozet.kitaplar.constFind(kitap); k != ozet.kitaplar.cend()) {
        i.sure = k->sure;
        i.gunler = k->gunler.keys();
    }
    return i;
}

QList<NotSatiri> notSatirlari(const KisiOzeti& ozet, const QString& kitap)
{
    QList<std::pair<qint64, NotSatiri>> l;   // seq, satır
    kitaplarda(ozet, kitap, [&](const QString& kimlik, const KisiKitabi& k) {
        const QString baslik = ozet.eklenenler.value(kimlik).baslik;
        for (const KisiNotu& n : k.notlar) {
            NotSatiri s;
            s.tur = n.bolumNotu()                         ? NotSatiri::Tur::BolumNotu
                    : n.notAl()                           ? NotSatiri::Tur::Not
                    : n.isaret.tur == TUR_ALT_CIZGI       ? NotSatiri::Tur::AltiCizili
                                                          : NotSatiri::Tur::Vurgu;
            s.anahtar = n.isaret.anahtar;
            s.kitap = kimlik;
            s.kitapBasligi = baslik;
            s.bolum = n.isaret.bolum;
            s.alinti = n.isaret.secili;
            s.metin = n.isaret.notlu() ? n.isaret.notMetni : QString();
            s.gun = n.isaret.olusturma;
            l.append({n.seq, std::move(s)});
        }
    });
    std::sort(l.begin(), l.end(), [](const auto& a, const auto& b) {
        return a.second.gun != b.second.gun ? a.second.gun > b.second.gun : a.first > b.first;
    });
    QList<NotSatiri> sonuc;
    sonuc.reserve(l.size());
    for (auto& s : l)
        sonuc << std::move(s.second);
    return sonuc;
}

QList<KelimeListeSatiri> kelimeSatirlari(const KisiOzeti& ozet, const QString& kitap)
{
    struct Yer {
        qint64 gun, seq;
        KelimeYeriSatiri satir;
    };
    QHash<QString, QList<Yer>> yerler;
    kitaplarda(ozet, kitap, [&](const QString& kimlik, const KisiKitabi& k) {
        const QString baslik = ozet.eklenenler.value(kimlik).baslik;
        for (const KisiBakisi& b : k.bakislar)
            yerler[b.bakis.sozcuk].append(
                {b.bakis.tarih, b.seq,
                 {b.bakis.anahtar, kimlik, baslik, b.bakis.bolum, kartAlintisi(b.bakis), b.bakis.tarih}});
    });
    struct Satir {
        qint64 gun, seq;
        KelimeListeSatiri satir;
    };
    QList<Satir> l;
    for (auto s = ozet.sozcukler.cbegin(); s != ozet.sozcukler.cend(); ++s) {
        QList<Yer> y = yerler.value(s.key());
        if (y.isEmpty() && !kitap.isEmpty())
            continue;
        std::sort(y.begin(), y.end(),
                  [](const Yer& a, const Yer& b) { return a.gun != b.gun ? a.gun > b.gun : a.seq > b.seq; });
        Satir r{y.isEmpty() ? s->sonBakis : y.first().gun, y.isEmpty() ? 0 : y.first().seq, {}};
        r.satir.sozcuk = s.key();
        r.satir.gorunen = s->gorunen;
        r.satir.tdvBaslik = s->tdvBaslik;
        r.satir.tdvTanim = s->tdvTanim;
        r.satir.gun = r.gun;
        for (Yer& x : y)
            r.satir.yerler << std::move(x.satir);
        for (const KisiKelimeNotu& n : ozet.kelimeNotlari.value(s.key()))
            r.satir.notlar << n.icerik.metin;
        l << std::move(r);
    }
    std::sort(l.begin(), l.end(), [](const Satir& a, const Satir& b) {
        if (a.gun != b.gun)
            return a.gun > b.gun;
        return a.seq != b.seq ? a.seq > b.seq : a.satir.sozcuk < b.satir.sozcuk;
    });
    QList<KelimeListeSatiri> sonuc;
    sonuc.reserve(l.size());
    for (Satir& s : l)
        sonuc << std::move(s.satir);
    return sonuc;
}

// ---- ListeBulucu ----

ListeBulucu::ListeBulucu(QObject* ebeveyn) : QObject(ebeveyn)
{
    havuz_.setObjectName(QStringLiteral("kelam-sunum-liste"));
    havuz_.setMaxThreadCount(1);
}

ListeBulucu::~ListeBulucu()
{
    havuz_.clear();
    havuz_.waitForDone();
}

KisiListesiP ListeBulucu::liste(const QString& id, const KisiOzetiP& ozet, const QString& kitap)
{
    if (!ozet)
        return nullptr;
    Sonuc& s = sonuclar_[{id, kitap}];
    if (s.ozet == ozet || s.aranan == ozet)
        return s.liste;
    s.aranan = ozet;
    havuz_.start([this, id, ozet, kitap] {
        auto l = std::make_shared<const KisiListesi>(KisiListesi{notSatirlari(*ozet, kitap), kelimeSatirlari(*ozet, kitap)});
        QMetaObject::invokeMethod(this, [this, id, kitap, ozet, l = std::move(l)] {
            const auto s = sonuclar_.find({id, kitap});
            if (s == sonuclar_.end() || s->aranan != ozet)   // kişi düştü ya da yeni özetininki kuruluyor
                return;
            *s = {ozet, nullptr, l};
            emit hazir(id, kitap);
        }, Qt::QueuedConnection);
    });
    return s.liste;
}

void ListeBulucu::at(const QString& id)
{
    sonuclar_.removeIf([&](const auto& s) { return s.key().first == id; });
}

// ---- IstatistikBulucu ----

// Kitap → bölümlerin metin uzunluğu. Bütün bölümler bir kez okunur.
struct IstatistikBulucu::Uzunluklar {
    QMutex kilit;
    QHash<QString, QList<int>> kitaplar;
    quint64 nesil = 0;   // unut artırır: süren ölçüm eski paketi saklamasın

    QList<int> al(const Kulliyat& kulliyat, const KitapBilgisi& kitap, const std::atomic_bool& iptal)
    {
        quint64 n;
        {
            const QMutexLocker k(&kilit);
            if (const auto i = kitaplar.constFind(kitap.kimlik); i != kitaplar.cend())
                return *i;
            n = nesil;
        }
        QList<int> l;
        const qsizetype sayi = kulliyat.bolumler(kitap).size();
        for (int i = 0; i < int(sayi); ++i) {
            if (iptal.load())
                return {};
            l << int(kulliyat.bolum(kitap, i).metin.size());
        }
        const QMutexLocker k(&kilit);
        if (n == nesil)
            kitaplar.insert(kitap.kimlik, l);
        return l;
    }
    void unut(const QString& kitap)
    {
        const QMutexLocker k(&kilit);
        ++nesil;
        kitaplar.remove(kitap);
    }
};

IstatistikBulucu::IstatistikBulucu(std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QObject(ebeveyn), kulliyat_(std::move(kulliyat)), uzunluklar_(std::make_shared<Uzunluklar>())
{
    havuz_.setObjectName(QStringLiteral("kelam-sunum-sayim"));
    havuz_.setMaxThreadCount(1);
    havuz_.setThreadPriority(QThread::LowPriority);   // yer bulmanın ve dizginin önüne geçmesin
}

IstatistikBulucu::~IstatistikBulucu()
{
    kapaniyor_->store(true);
    havuz_.waitForDone();
}

KitapIstatistigi IstatistikBulucu::istatistik(const QString& id, const KisiOzetiP& ozet, const QString& kitap)
{
    if (!ozet)
        return {};
    KitapIstatistigi i = hazirIstatistik(*ozet, kitap);
    Sonuc& s = sonuclar_[{id, kitap}];
    if (s.ozet) {
        i.yerBelli = true;
        i.yer = s.deger.yer;
        i.bolumBasligi = s.deger.bolumBasligi;
        i.oran = s.deger.oran;
    }
    if (s.ozet == ozet || s.aranan == ozet)
        return i;
    s.aranan = ozet;
    havuz_.start([this, id, ozet, kitap, kulliyat = kulliyat_, uzunluklar = uzunluklar_, kapaniyor = kapaniyor_] {
        KitapIstatistigi d;
        try {
            const auto bilgi = kulliyat->kitap(kitap);
            const auto k = ozet->kitaplar.constFind(kitap);
            if (bilgi && k != ozet->kitaplar.cend()) {
                if (acmis(*k)) {
                    const KaldigiYer y = kaldigiYer(*kulliyat, *bilgi, *k->durum);
                    d.bolumBasligi = y.bolumBasligi;
                    if (y.basiliNo && y.sonBasiliNo)
                        d.yer = QStringLiteral("Sayfa %1 / %2").arg(*y.basiliNo).arg(*y.sonBasiliNo);
                    else if (y.bolumSayisi > 0)
                        d.yer = QStringLiteral("Bölüm %1 / %2").arg(y.bolum + 1).arg(y.bolumSayisi);
                }
                if (!k->okunan.isEmpty())
                    d.oran = anytype::buOkumadaOran(uzunluklar->al(*kulliyat, *bilgi, *kapaniyor), k->okunan, std::nullopt);
            }
        } catch (const KulliyatHatasi&) {
            qCWarning(lcIstatistik) << "Kitap okunamadı";   // ileti kitabın kimliğini taşır: yazılmaz
        }
        if (kapaniyor->load())
            return;
        QMetaObject::invokeMethod(this, [this, id, kitap, ozet, d] {
            const auto s = sonuclar_.find({id, kitap});
            if (s == sonuclar_.end() || s->aranan != ozet)   // kişi düştü, kitap değişti ya da yeni özeti aranıyor
                return;
            s->ozet = ozet;
            s->aranan.reset();
            s->deger = d;
            emit hazir(id, kitap);
        }, Qt::QueuedConnection);
    });
    return i;
}

void IstatistikBulucu::at(const QString& id)
{
    sonuclar_.removeIf([&](const auto& s) { return s.key().first == id; });
}

void IstatistikBulucu::kitapDegisti(const QString& kitap)
{
    uzunluklar_->unut(kitap);
    QStringList kisiler;
    sonuclar_.removeIf([&](const auto& s) {
        if (s.key().second != kitap)
            return false;
        kisiler << s.key().first;
        return true;
    });
    for (const QString& id : std::as_const(kisiler))
        emit hazir(id, kitap);   // yeniden sorulur
}

} // namespace kelam::sunum
