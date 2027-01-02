#include "sunum/GrupPaketleri.h"

#include "cekirdek/kitaplarim/KitapAktarimi.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QCollator>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLocale>
#include <QLoggingCategory>
#include <QMutex>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace kelam::sunum {
namespace {

Q_LOGGING_CATEGORY(lcPaket, "kelam.sunum")   // kitabın adı ve kimliği yazılmaz

QString kitapYolu(const QString& kitap)
{
    return QStringLiteral("v1/sunum/kitap/") + QString::fromLatin1(QUrl::toPercentEncoding(kitap)) + u'/';
}

template <typename Is>
auto cevir(Is&& is) -> decltype(is())
{
    try {
        return is();
    } catch (const SunucuHatasi& h) {
        throw KitapHatasi(h.kod, kitapHataMetni(h.kod), h.durum);
    } catch (const AgHatasi&) {
        throw KitapHatasi(QStringLiteral("ag"), {});
    }
}

} // namespace

SunumPaketKaynagi::SunumPaketKaynagi(const QUrl& sunucu, QString anahtar, int zamanAsimiMs, AgIptali iptal)
    : istemci_(sunucu, zamanAsimiMs, std::move(iptal)), anahtar_(std::move(anahtar))
{
}

PaketManifesti SunumPaketKaynagi::paket(QString kitap)
{
    return cevir([&] { return paketManifesti(istemci_.cagir("GET", kitapYolu(kitap) + QStringLiteral("paket"), anahtar_)); });
}

QByteArray SunumPaketKaynagi::dosyaParcasi(QString kitap, QString yol, qint64 ofset)
{
    return cevir([&] { return istemci_.hamCagir("GET", kitapYolu(kitap) + paketDosyasiYolu(yol, ofset), anahtar_); });
}

// GUI'nin yazdığı, işçinin okuduğu istek. İşçi uzun bir indirmenin ortasında da buna bakar.
struct GrupPaketleri::Ortak {
    QMutex kilit;
    quint64 nesil = 0;   // baslat/durdur
    QUrl sunucu;
    QString anahtar;     // boş: durdu
    QHash<QString, KitaplarimKaydi> istenen;
    bool kapaniyor = false;

    bool gecerli(quint64 n, const QString& kitap)
    {
        const QMutexLocker k(&kilit);
        return !kapaniyor && n == nesil && istenen.contains(kitap);
    }
};

class GrupPaketleri::Isci : public QObject {
public:
    Isci(GrupPaketleri* sahip, std::shared_ptr<Ortak> ortak, QString kok, std::shared_ptr<const Kulliyat> kulliyat,
         PaketSureleri sureler)
        : sahip_(sahip), ortak_(std::move(ortak)), kok_(std::move(kok)), kulliyat_(std::move(kulliyat)), sureler_(sureler)
    {
        zaman_.setSingleShot(true);
        connect(&zaman_, &QTimer::timeout, this, &Isci::adim);
        saat_.start();
    }

    // Önceki koşudan kalan kopyalar.
    void acilis()
    {
        const QDir d(kok_);
        kullanilir_ = !d.exists() || QFileInfo::exists(d.filePath(ISARET))
                      || d.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (!kullanilir_)
            qCWarning(lcPaket) << "Kitap kopyalarının klasörü tanınmıyor; grubun kitapları açılmayacak.";
        kokuSil();
    }
    void kapat()
    {
        zaman_.stop();
        kaynak_.reset();
        kokuSil();
    }
    void durt() { zaman_.start(0); }

private:
    struct Kitap {
        QString ozet;           // kökteki kopyanınki; boş: kopya yok
        qint64 vakit = 0;       // sonraki soru
    };

    void kokuSil()
    {
        if (!kullanilir_ || !QFileInfo::exists(QDir(kok_).filePath(ISARET)))
            return;
        for (const QString& id : kitaplar_.keys())
            kulliyat_->kitaplarimUnut(id);
        if (!QDir(kok_).removeRecursively())
            qCWarning(lcPaket) << "Kitap kopyaları silinemedi.";
    }
    bool kokuHazirla()
    {
        if (!kullanilir_ || !QDir().mkpath(kok_))
            return false;
        QFile::setPermissions(kok_, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QFile isaret(QDir(kok_).filePath(ISARET));
        return isaret.exists() || isaret.open(QIODevice::WriteOnly);
    }
    void bildir(const QString& id, PaylasilanKitap::Durum durum, double oran = 0, bool paket = false)
    {
        QMetaObject::invokeMethod(sahip_, [s = sahip_, n = nesil_, id, durum, oran, paket] {
            s->durumGeldi(n, id, durum, oran, paket);
        }, Qt::QueuedConnection);
    }
    // Kökteki kopya kalkar. Dönen: kopya vardı.
    bool sil(const QString& id)
    {
        Kitap& k = kitaplar_[id];
        const bool vardi = !k.ozet.isEmpty();
        k.ozet.clear();
        if (kullanilir_ && kitaplarimKimligi(id)) {
            QDir(kok_ + u'/' + id).removeRecursively();
            QDir(kok_ + QStringLiteral("/.indirme/") + id).removeRecursively();
        }
        kulliyat_->kitaplarimUnut(id);
        return vardi;
    }

    void adim()
    {
        QHash<QString, KitaplarimKaydi> istenen;
        {
            const QMutexLocker k(&ortak_->kilit);
            if (ortak_->kapaniyor)
                return;
            istenen = ortak_->istenen;
            if (ortak_->nesil != nesil_ || (!kaynak_ && !ortak_->anahtar.isEmpty())) {
                nesil_ = ortak_->nesil;
                kaynak_.reset();
                for (Kitap& b : kitaplar_)
                    b.vakit = 0;
                if (!ortak_->anahtar.isEmpty())
                    kaynak_ = std::make_unique<SunumPaketKaynagi>(
                        ortak_->sunucu, ortak_->anahtar, sureler_.zamanAsimiMs,
                        [this, o = ortak_] { return !o->gecerli(nesil_, suren_); });
            }
        }
        for (const QString& id : kitaplar_.keys()) {
            if (istenen.contains(id) && kaynak_)
                continue;
            const bool vardi = sil(id);
            kitaplar_.remove(id);
            if (vardi)
                bildir(id, PaylasilanKitap::Durum::Paylasilmamis, 0, true);
        }
        if (!kaynak_ || istenen.isEmpty()) {
            kokuSil();
            return;
        }
        // Vakti en eski olan.
        const qint64 simdi = saat_.elapsed();
        QString sira;
        qint64 en = 0;
        for (const QString& id : istenen.keys()) {
            const qint64 v = kitaplar_[id].vakit;
            if (sira.isEmpty() || v < en || (v == en && id < sira)) {
                en = v;
                sira = id;
            }
        }
        if (en > simdi)
            return zaman_.start(int(en - simdi));
        suren_ = sira;
        sor(sira);
        suren_.clear();
        zaman_.start(0);
    }

    void sor(const QString& id)
    {
        Kitap& k = kitaplar_[id];
        k.vakit = saat_.elapsed() + sureler_.paylasilmamisMs;
        try {
            const PaketManifesti m = kaynak_->paket(id);
            if (m.paketOzeti != k.ozet) {
                if (!kokuHazirla())
                    return bildir(id, PaylasilanKitap::Durum::Hata);
                bildir(id, PaylasilanKitap::Durum::Indiriliyor);
                int son = -1;
                const QString ozet = paketIndir(*kaynak_, kok_, id, m.paketOzeti, [&](qint64 bitti, qint64 toplam) {
                    const int yuzde = toplam > 0 ? int(bitti * 100 / toplam) : 0;
                    if (std::exchange(son, yuzde) != yuzde)
                        bildir(id, PaylasilanKitap::Durum::Indiriliyor, yuzde / 100.0);
                    return ortak_->gecerli(nesil_, id);
                }, {}, DESTEKLENEN_BICIM_SURUMU);
                if (kitaplarimPaketiniDenetle(*kulliyat_, id) != PaketDenetimi::Tamam) {
                    sil(id);
                    return bildir(id, PaylasilanKitap::Durum::Hata, 0, true);
                }
                k.ozet = ozet;
                bildir(id, PaylasilanKitap::Durum::Hazir, 1, true);
            } else {
                bildir(id, PaylasilanKitap::Durum::Hazir, 1);
            }
            k.vakit = saat_.elapsed() + sureler_.yoklamaMs;
        } catch (const KitapHatasi& h) {
            if (h.durum == 404 || h.durum == 401 || h.durum == 403) {   // paylaşım ya da izin kalktı: kopya hemen gider
                const bool vardi = sil(id);
                bildir(id, PaylasilanKitap::Durum::Paylasilmamis, 0, vardi);
            } else if (k.ozet.isEmpty()) {
                if (ortak_->gecerli(nesil_, id))
                    bildir(id, PaylasilanKitap::Durum::Hata);
            }
        } catch (const AktarimIptali&) {
            k.vakit = 0;   // artık istenmiyor ya da durduruldu: sonraki adım siler
        }
    }

    GrupPaketleri* const sahip_;   // Isci'den uzun yaşar (yıkıcı iş parçacığını bekler)
    const std::shared_ptr<Ortak> ortak_;
    const QString kok_;
    const std::shared_ptr<const Kulliyat> kulliyat_;
    const PaketSureleri sureler_;
    std::unique_ptr<SunumPaketKaynagi> kaynak_;
    quint64 nesil_ = 0;
    QHash<QString, Kitap> kitaplar_;
    QString suren_;
    QTimer zaman_{this};
    QElapsedTimer saat_;
    bool kullanilir_ = false;
};

GrupPaketleri::GrupPaketleri(QString kok, std::shared_ptr<const Kulliyat> kulliyat, PaketSureleri sureler, QObject* ebeveyn)
    : QObject(ebeveyn), ortak_(std::make_shared<Ortak>())
{
    is_.setObjectName(QStringLiteral("kelam-sunum-paket"));
    isci_ = new Isci(this, ortak_, std::move(kok), std::move(kulliyat), sureler);
    isci_->moveToThread(&is_);
    is_.start();
    QMetaObject::invokeMethod(isci_, [i = isci_] { i->acilis(); });
}

GrupPaketleri::~GrupPaketleri()
{
    {
        const QMutexLocker k(&ortak_->kilit);
        ortak_->kapaniyor = true;
    }
    QMetaObject::invokeMethod(isci_, [i = isci_] {
        i->kapat();
        delete i;
    }, Qt::BlockingQueuedConnection);
    is_.quit();
    is_.wait();
}

void GrupPaketleri::baslat(const QUrl& sunucu, const QString& anahtar)
{
    {
        const QMutexLocker k(&ortak_->kilit);
        ++ortak_->nesil;
        ortak_->sunucu = sunucu;
        ortak_->anahtar = anahtar;
    }
    QMetaObject::invokeMethod(isci_, [i = isci_] { i->durt(); });
}

void GrupPaketleri::durdur()
{
    baslat({}, {});
    istenenler({});
}

void GrupPaketleri::istenenler(const QList<KitaplarimKaydi>& kayitlar)
{
    QHash<QString, KitaplarimKaydi> yeni;
    for (const KitaplarimKaydi& k : kayitlar)
        if (indirilebilir(k) && !yeni.contains(k.kimlik))
            yeni.insert(k.kimlik, k);
    bool ozetDegisti = false;
    {
        const QMutexLocker k(&ortak_->kilit);
        for (auto i = yeni.cbegin(); i != yeni.cend(); ++i)
            ozetDegisti = ozetDegisti || !ortak_->istenen.contains(i.key());
        ozetDegisti = ozetDegisti || ortak_->istenen.size() != yeni.size();
        ortak_->istenen = yeni;
    }
    QStringList degisen;
    for (const QString& id : kitaplar_.keys())
        if (!yeni.contains(id)) {
            kitaplar_.remove(id);
            degisen << id;
        }
    for (auto i = yeni.cbegin(); i != yeni.cend(); ++i) {
        const auto e = kitaplar_.find(i.key());
        if (e == kitaplar_.end())
            kitaplar_.insert(i.key(), {i.value(), PaylasilanKitap::Durum::Soruluyor, 0});
        else if (e->kayit.baslik == i->baslik && e->kayit.yazar == i->yazar)
            continue;
        else
            e->kayit = i.value();
        degisen << i.key();
    }
    if (ozetDegisti)
        QMetaObject::invokeMethod(isci_, [i = isci_] { i->durt(); });
    for (const QString& id : std::as_const(degisen))
        emit degisti(id);
}

QList<PaylasilanKitap> GrupPaketleri::kitaplar() const
{
    QList<PaylasilanKitap> l = kitaplar_.values();
    QCollator sira{QLocale(QLocale::Turkish)};
    std::sort(l.begin(), l.end(), [&](const PaylasilanKitap& a, const PaylasilanKitap& b) {
        const int s = sira.compare(a.kayit.baslik, b.kayit.baslik);
        return s != 0 ? s < 0 : a.kayit.kimlik < b.kayit.kimlik;
    });
    return l;
}

std::optional<PaylasilanKitap> GrupPaketleri::kitap(const QString& kimlik) const
{
    const auto k = kitaplar_.constFind(kimlik);
    return k == kitaplar_.cend() ? std::nullopt : std::optional(*k);
}

void GrupPaketleri::durumGeldi(quint64 nesil, const QString& kimlik, PaylasilanKitap::Durum durum, double oran, bool paket)
{
    if (const auto k = kitaplar_.find(kimlik); k != kitaplar_.end() && nesil == ortak_->nesil) {
        k->durum = durum;
        k->oran = oran;
        emit degisti(kimlik);
    }
    if (paket)
        emit paketDegisti(kimlik);
}

} // namespace kelam::sunum
