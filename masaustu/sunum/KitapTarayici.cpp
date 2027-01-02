#include "sunum/KitapTarayici.h"

#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "sunum/BolumYerleri.h"

#include <QSet>

#include <algorithm>
#include <utility>

namespace kelam::sunum {
namespace {

KitapYerleri tara(const Kulliyat& kulliyat, const KisiOzeti& ozet, const QString& kimlik, const std::atomic_bool& iptal)
{
    KitapYerleri y;
    const auto k = ozet.kitaplar.constFind(kimlik);
    std::optional<KitapBilgisi> kitap;
    QList<BolumBilgisi> bolumler;
    try {
        kitap = kulliyat.kitap(kimlik);
        if (kitap)
            bolumler = kulliyat.bolumler(*kitap);
    } catch (const KulliyatHatasi&) {
        return y;
    }
    if (!kitap)
        return y;
    y.kitapVar = true;
    y.baslik = kitap->baslik;
    y.sayfali = std::ranges::any_of(bolumler, [](const BolumBilgisi& b) { return !b.sayfaNolari.isEmpty(); });
    if (k == ozet.kitaplar.cend())
        return y;
    const QSet<int> izli = QSet<int>(k->bolumNotlari.keyBegin(), k->bolumNotlari.keyEnd())
                           + QSet<int>(k->bolumBakislari.keyBegin(), k->bolumBakislari.keyEnd());
    for (const int b : izli) {
        if (iptal.load())
            return y;
        const auto hepsiYersiz = [&] {
            for (const qsizetype n : k->bolumNotlari.value(b))
                y.yersizler.insert(k->notlar.at(n).isaret.anahtar);
            for (const qsizetype n : k->bolumBakislari.value(b))
                y.yersizler.insert(k->bakislar.at(n).bakis.anahtar);
        };
        if (b < 0 || b >= bolumler.size()) {
            hepsiYersiz();
            continue;
        }
        y.bolumBasliklari.insert(b, bolumler.at(b).baslik);
        try {
            const BolumMetni metin(kulliyat.bolum(*kitap, b));
            const KisiBolumu bulunan = yerBul(metin, ozet, kimlik, b, iptal);
            y.yersizler.unite(bulunan.yersizler);
            for (const KisiIsareti& i : bulunan.isaretler) {
                KitapYerleri::Yer yer{b, i.bas, i.son, 0};
                const int s = konum::sayfaSirasi(metin.bolum(), i.bas);
                if (s >= 0 && s < metin.bolum().sayfalar.size())
                    yer.sayfa = metin.bolum().sayfalar.at(s).no.value_or(0);
                y.yerler.insert(i.anahtar, yer);
            }
        } catch (const KulliyatHatasi&) {
            hepsiYersiz();   // bölüm okunamadı
        }
    }
    return y;
}

} // namespace

KitapTarayici::KitapTarayici(std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QObject(ebeveyn), kulliyat_(std::move(kulliyat))
{
    havuz_.setObjectName(QStringLiteral("kelam-sunum-tara"));
    havuz_.setMaxThreadCount(1);
    havuz_.setThreadPriority(QThread::LowPriority);
}

KitapTarayici::~KitapTarayici()
{
    kapaniyor_->store(true);
    havuz_.clear();
    havuz_.waitForDone();
}

KitapYerleriP KitapTarayici::yerler(const QString& id, const KisiOzetiP& ozet, const QString& kitap)
{
    if (!ozet)
        return nullptr;
    Sonuc& s = sonuclar_[{id, kitap}];
    if (s.ozet == ozet || s.aranan == ozet)
        return s.yerler;
    s.aranan = ozet;
    havuz_.start([this, id, ozet, kitap, kulliyat = kulliyat_, kapaniyor = kapaniyor_] {
        auto y = std::make_shared<const KitapYerleri>(tara(*kulliyat, *ozet, kitap, *kapaniyor));
        if (kapaniyor->load())
            return;
        QMetaObject::invokeMethod(this, [this, id, kitap, ozet, y = std::move(y)] {
            const auto s = sonuclar_.find({id, kitap});
            if (s == sonuclar_.end() || s->aranan != ozet)   // kişi düştü, kitap değişti ya da yeni özeti aranıyor
                return;
            *s = {ozet, nullptr, y};
            emit hazir(id, kitap);
        }, Qt::QueuedConnection);
    });
    return s.yerler;
}

void KitapTarayici::at(const QString& id)
{
    sonuclar_.removeIf([&](const auto& s) { return s.key().first == id; });
}

void KitapTarayici::kitapDegisti(const QString& kitap)
{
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
