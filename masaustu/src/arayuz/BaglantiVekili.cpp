#include "arayuz/BaglantiVekili.h"

#include "arayuz/OnizlemeModeli.h"
#include "cekirdek/baglanti/AdresDenetimi.h"
#include "cekirdek/baglanti/GuvenliIndirici.h"
#include "cekirdek/baglanti/ParcaBirlestirici.h"
#include "cekirdek/baglanti/ZipYazici.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJSEngine>
#include <QPointer>
#include <QScopeGuard>
#include <QSet>
#include <QThread>
#include <QUuid>

#include <algorithm>
#include <limits>

using namespace Qt::StringLiterals;

namespace kelam {

namespace M = KitapMetinleri;
using namespace baglanti;

namespace {

const QString BOS = u"bos"_s;
const QString INDIRILIYOR = u"indiriliyor"_s;
const QString AYIKLANIYOR = u"ayiklaniyor"_s;
const QString HAZIR = u"hazir"_s;
const QString EKLENIYOR = u"ekleniyor"_s;
const QString HATA = u"hata"_s;

const QString R_BEKLIYOR = u"bekliyor"_s;
const QString R_HAZIR = u"hazir"_s;
const QString R_ALINAMADI = u"alinamadi"_s;

constexpr qint64 ARTIK_OMRU_SN = 24 * 3600;
// Sunucudaki önizlemeyi silme isteği en çok bu kadar sürer (en iyi çaba; KitapServisi'nin oturum kapatma süresiyle
// aynı): yavaş ya da ulaşılamayan sunucu havuzun iş parçacığını 60 sn tutmaz.
constexpr qint64 SILME_SURESI_MS = 5000;

struct Vazgecildi {};

qint64 simdiMs()
{
    return QDeadlineTimer::current().deadline();
}

KitapHatasi hazirlanamadi()
{
    return KitapHatasi(u"onizleme_hazirlanamadi"_s, M::ONIZLEME_HAZIRLANAMADI);
}

// Klasör kökün altında mı (yalnız böyle klasörler silinir).
bool kokunAltinda(const QString& kok, const QString& yol)
{
    if (kok.isEmpty() || yol.isEmpty())
        return false;
    return QDir::cleanPath(yol).startsWith(QDir::cleanPath(kok) + u'/');
}

QStringList resimKimlikleri(const Parca& p)
{
    QStringList l;
    for (const QJsonValue& b : p.bloklar) {
        const QJsonObject o = b.toObject();
        if (o.value(u"type").toString() == u"image" && !o.value(u"asset").toString().isEmpty())
            l << o.value(u"asset").toString();
    }
    return l;
}

} // namespace

// ---- iç yapılar ----

struct BaglantiVekili::IsIptali {
    std::atomic<bool> iptal{false};
    // Uzun yoklamanın son anı (QDeadlineTimer ms): geçince süren sunucu isteği kesilir.
    std::atomic<qint64> sonTarih{std::numeric_limits<qint64>::max()};
    std::shared_ptr<IsIptali> ust;   // iş iptali (vazgeç) alt işleri de keser
    QString kok;
};

struct BaglantiVekili::OnayBekleyen {
    std::shared_ptr<IsIptali> si;
    std::shared_ptr<KitapSunucusu> s;
    std::shared_ptr<SayfaIndirici> ind;
    std::shared_ptr<IndirilenSayfa> sayfa;
};

struct BaglantiVekili::ResimYazimi {
    int sira = 0;      // sonuc.resimler'deki sıra
    QString durum;     // R_HAZIR | R_ALINAMADI
    QString yol;
};

namespace {

struct IcParca {
    Parca p;
    bool cikarildi = false;
    bool duzenlendi = false;
    Parca yayim() const
    {
        Parca y = p;
        if (cikarildi)
            y.durum = Parca::Cikarildi;
        return y;
    }
};

struct ResimHali {
    QString kimlik, alt;
    QString durum = R_BEKLIYOR;
    QString yol;
};

} // namespace

struct BaglantiVekili::Is {
    OnizlemeSonucu sonuc;
    QString klasor, alanAdi;
    QString sahip;   // önizlemeyi hazırlayan hesap
    QList<IcParca> parcalar;
    QList<ResimHali> resimler;
    QString baslik, yazar;
    QList<int> geriYigini;
    int resimBitti = 0, resimToplam = 0;
    bool resimlerBitti = false;
    bool mdUcusta = false;
    QStringList bekleyenMd;   // sıralı küme (kimlik)
    bool cokUzun = false;
    QString uyari;
    QSet<QString> guncellenenler;   // Ekle'nin başarılı yeniden çiziminin değiştirdiği gösterilen parçalar (B33)
    bool ekleniyor = false;

    IcParca* parca(const QString& kimlik)
    {
        for (IcParca& p : parcalar)
            if (p.p.kimlik == kimlik)
                return &p;
        return nullptr;
    }
    QList<QPair<QString, QString>> bekleyenleriAl()
    {
        QList<QPair<QString, QString>> l;
        for (const QString& k : std::as_const(bekleyenMd))
            if (const IcParca* p = parca(k))
                l.append({k, p->p.md});
        bekleyenMd.clear();
        return l;
    }
};

// ---- havuz yardımcıları ----

template <class F>
void BaglantiVekili::havuzda(F&& is)
{
    havuz_.start(std::function<void()>(std::forward<F>(is)));
}

template <class F>
void BaglantiVekili::gonder(F&& f)
{
    QMetaObject::invokeMethod(this, std::function<void()>(std::forward<F>(f)), Qt::QueuedConnection);
}

std::shared_ptr<BaglantiVekili::IsIptali> BaglantiVekili::altIptal(const std::shared_ptr<IsIptali>& ust) const
{
    auto a = std::make_shared<IsIptali>();
    a->ust = ust;
    a->kok = ust ? ust->kok : kok_;
    return a;
}

bool BaglantiVekili::iptalMi(const IsIptali& i) const
{
    return kapaniyor_->load() || i.iptal.load() || (i.ust && i.ust->iptal.load());
}

std::function<bool()> BaglantiVekili::iptalIslevi(const std::shared_ptr<IsIptali>& iptal) const
{
    return [iptal, kap = kapaniyor_] {
        return kap->load() || iptal->iptal.load() || (iptal->ust && iptal->ust->iptal.load())
               || simdiMs() > iptal->sonTarih.load();
    };
}

template <class F>
void BaglantiVekili::isle(F&& blok)
{
    if (!is_ || is_->ekleniyor)
        return;
    blok(*is_);
    yayinlaIs();
}

// ---- kurulum ----

namespace {
QPointer<BaglantiVekili>& tekil()
{
    static QPointer<BaglantiVekili> tek;
    return tek;
}
} // namespace

BaglantiVekili::BaglantiVekili(IndiriciFabrikasi indiriciFabrikasi, SunucuSaglayici sunucu, QObject* ebeveyn)
    : QObject(ebeveyn), indiriciFabrikasi_(std::move(indiriciFabrikasi)), sunucu_(std::move(sunucu)),
      kok_(geciciKok()), model_(new OnizlemeModeli(this)),
      kapaniyor_(std::make_shared<std::atomic<bool>>(false))
{
    model_->kokAyarla(kok_);
    havuz_.setMaxThreadCount(4);
    havuz_.setObjectName(u"kelam-baglanti"_s);
}

BaglantiVekili::~BaglantiVekili()
{
    kapaniyor_->store(true);   // süren indirme ve istekler kesilir; sunucuya silme gitmez (işi 10 dk'da düşer)
    birak();
    havuz_.waitForDone();
}

BaglantiVekili* BaglantiVekili::ornek()
{
    if (!tekil()) {
        Q_ASSERT(QCoreApplication::instance());
        tekil() = new BaglantiVekili({}, {}, QCoreApplication::instance());
    }
    return tekil();
}

void BaglantiVekili::ornekAyarla(BaglantiVekili* vekil)
{
    tekil() = vekil;
}

BaglantiVekili* BaglantiVekili::create(QQmlEngine*, QJSEngine*)
{
    BaglantiVekili* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

void BaglantiVekili::kokAyarla(const QString& kok)
{
    kok_ = QDir::cleanPath(kok);
    model_->kokAyarla(kok_);
}

bool BaglantiVekili::islerBitti(int ms)
{
    return havuz_.waitForDone(ms);
}

void BaglantiVekili::supur()
{
    const QString kok = kok_, suren = aktifKlasor_;
    havuzda([kok, suren] {
        const QDateTime sinir = QDateTime::currentDateTimeUtc().addSecs(-ARTIK_OMRU_SN);
        const QFileInfoList girdiler =
            QDir(kok).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo& f : girdiler) {
            if (f.absoluteFilePath() == suren || f.lastModified().toUTC() >= sinir)
                continue;
            if (f.isDir() && !f.isSymLink())
                QDir(f.absoluteFilePath()).removeRecursively();
            else
                QFile::remove(f.absoluteFilePath());
        }
    });
}

// ---- giriş ----

QString BaglantiVekili::adresDenetle(const QString& adres) const
{
    if (adres.trimmed().isEmpty())
        return {};
    const auto url = adresiNormallestir(adres);
    if (!url || hamYetkiGecersiz(adres))
        return M::ADRES_GECERSIZ;
    if (const auto h = adresHatasi(*url))
        return baglanti::hataMetni(*h);
    return {};
}

void BaglantiVekili::al(const QString& adres)
{
    birak();
    sonGirdi_ = adres;
    const quint64 n = ++nesil_;
    durumKoy(BOS);
    const auto url = adresiNormallestir(adres);
    QString hata;
    if (!url || hamYetkiGecersiz(adres))
        hata = M::ADRES_GECERSIZ;
    else if (const auto h = adresHatasi(*url))
        hata = baglanti::hataMetni(*h);
    if (!hata.isEmpty()) {
        durumKoy(HATA, hata);
        return;
    }
    iptal_ = std::make_shared<IsIptali>();
    iptal_->kok = kok_;
    const auto iptal = iptal_;
    const QUrl adresi = *url;
    havuzda([this, n, iptal, adresi] {
        const auto si = altIptal(iptal);
        std::shared_ptr<KitapSunucusu> s;
        try {
            if (sunucu_)
                s = sunucu_(iptalIslevi(si));
        } catch (...) {
        }
        if (!s)
            return gonder([this, n] { bitir(n, HATA, M::ESITLEME_KAPALI); });
        gonder([this, n] { yayinla(n, INDIRILIYOR); });
        try {
            std::shared_ptr<SayfaIndirici> ind = indiriciFabrikasi_ ? indiriciFabrikasi_() : nullptr;
            if (!ind)
                throw hazirlanamadi();
            auto sayfa = std::make_shared<IndirilenSayfa>();
            try {
                *sayfa = ind->sayfaIndir(adresi, iptalIslevi(iptal));
            } catch (const IndirmeHatasi& e) {
                const bool kullanici = e.tur == Hata::Iptal;
                const QString metin = baglanti::hataMetni(e.tur, e.httpKodu);
                return gonder([this, n, kullanici, metin] { bitir(n, kullanici ? BOS : HATA, metin); });
            }
            gonder([this, n] { yayinla(n, AYIKLANIYOR); });
            onizle(n, si, s, ind, sayfa, false);
        } catch (...) {
            // Sözleşme dışı istisna: akış asılı kalmaz, iş temizlenir.
            gonder([this, n] { bitir(n, HATA, M::ONIZLEME_HAZIRLANAMADI); });
        }
    });
}

void BaglantiVekili::onizle(quint64 n, std::shared_ptr<IsIptali> si, std::shared_ptr<KitapSunucusu> s,
                            std::shared_ptr<SayfaIndirici> ind, std::shared_ptr<IndirilenSayfa> sayfa,
                            bool onayVerildi)
{
    OnizlemeYaniti y;
    try {
        y = s->onizlemeBaslat(sayfa->govde, sayfa->kodlama);
    } catch (const KitapHatasi& h) {
        if (iptalMi(*si))
            return gonder([this, n] { bitir(n, BOS); });
        if (h.kod == u"kitap_onayi_gerekli" && !onayVerildi) {
            auto b = std::make_shared<OnayBekleyen>(OnayBekleyen{si, s, ind, sayfa});
            return gonder([this, n, b] { onayIste(n, b); });
        }
        const QString metin = onizlemeHataMetni(h, true);
        return gonder([this, n, metin] { bitir(n, HATA, metin); });
    }
    const QString ilkKimlik = y.kimlik;
    gonder([this, n, ilkKimlik] { kimlikKoy(n, ilkKimlik); });
    try {
        y = bekle(n, *si, *s, y);
        const OnizlemeSonucu sonuc = onizlemeAyristir(y.sonuc);
        if (iptalMi(*si))
            return gonder([this, n] { bitir(n, BOS); });
        const QString klasor = si->kok + u'/' + QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!QDir().mkpath(klasor))
            throw hazirlanamadi();
        if (iptalMi(*si)) {   // klasör bırakılan işe yazıldı: artık kalmaz
            QDir(klasor).removeRecursively();
            return;
        }
        const QUrl son = sayfa->sonAdres;
        gonder([this, n, sahip = s->sahip, sonuc, klasor, son, ind] { hazirla(n, sahip, sonuc, klasor, son, ind); });
    } catch (const Vazgecildi&) {
        gonder([this, n] { bitir(n, BOS); });
    } catch (const KitapHatasi& h) {
        const QString metin = onizlemeHataMetni(h, false);
        gonder([this, n, metin] { bitir(n, HATA, metin); });
    }
}

OnizlemeYaniti BaglantiVekili::bekle(quint64 n, IsIptali& iptal, KitapSunucusu& s, OnizlemeYaniti y)
{
    if (y.hazir)
        return y;
    const qint64 son = simdiMs() + onizlemeMs_;
    iptal.sonTarih.store(son);
    const auto geri = qScopeGuard([&iptal] { iptal.sonTarih.store(std::numeric_limits<qint64>::max()); });
    while (!y.hazir) {
        // Sunucu beklemeden 202 dönerse (yoğun) art arda sorulmaz.
        const qint64 araSonu = simdiMs() + yoklamaMs_;
        while (simdiMs() < araSonu) {
            if (iptalMi(iptal))
                throw Vazgecildi{};
            if (simdiMs() > son)
                throw hazirlanamadi();
            QThread::msleep(ulong(std::clamp<qint64>(araSonu - simdiMs(), 1, 25)));
        }
        if (iptalMi(iptal))
            throw Vazgecildi{};
        if (simdiMs() > son || y.kimlik.isEmpty())
            throw hazirlanamadi();
        try {
            y = s.onizlemeAl(y.kimlik);
        } catch (const KitapHatasi&) {
            if (iptalMi(iptal))
                throw Vazgecildi{};
            if (simdiMs() >= son)   // süre doldu, istek kesildi
                throw hazirlanamadi();
            throw;
        }
        const QString kimlik = y.kimlik;
        gonder([this, n, kimlik] { kimlikKoy(n, kimlik); });
    }
    return y;
}

void BaglantiVekili::onayIste(quint64 n, std::shared_ptr<OnayBekleyen> bekleyen)
{
    if (n != nesil_)
        return;
    onayBekleyen_ = std::move(bekleyen);
    emit onayGerekli();
}

void BaglantiVekili::onayYaniti(bool kabul)
{
    const auto b = std::exchange(onayBekleyen_, nullptr);
    if (!b)
        return;
    const quint64 n = nesil_;
    if (!kabul) {
        bitir(n, BOS);   // sunucuya başka çağrı gitmez
        return;
    }
    havuzda([this, n, b] {
        try {
            b->s->onay(true);
        } catch (const KitapHatasi& h) {
            const QString metin = iptalMi(*b->si) ? QString() : onizlemeHataMetni(h, true);   // Android ile aynı
            return gonder([this, n, metin] { bitir(n, metin.isEmpty() ? BOS : HATA, metin); });
        } catch (...) {
            return gonder([this, n] { bitir(n, HATA, M::ONIZLEME_HAZIRLANAMADI); });
        }
        try {
            onizle(n, b->si, b->s, b->ind, b->sayfa, true);
        } catch (...) {
            gonder([this, n] { bitir(n, HATA, M::ONIZLEME_HAZIRLANAMADI); });
        }
    });
}

void BaglantiVekili::yenidenDene()
{
    if (durum_ == HATA && !sonGirdi_.isEmpty())
        al(sonGirdi_);
}

void BaglantiVekili::vazgec()
{
    ++nesil_;
    birak();
    durumKoy(BOS);
}

// ---- iş bitişi ----

void BaglantiVekili::birak()
{
    if (iptal_)
        iptal_->iptal.store(true);
    iptal_.reset();
    onayBekleyen_.reset();
    const QString klasor = std::exchange(aktifKlasor_, {});
    const QString kimlik = std::exchange(sunucuKimligi_, {});
    is_.reset();
    model_->temizle();
    if (!klasor.isEmpty() || !kimlik.isEmpty())
        silmeyeGonder(klasor, kimlik);
}

void BaglantiVekili::silmeyeGonder(const QString& klasor, const QString& kimlik)
{
    const QString kok = kok_;
    havuzda([this, kok, klasor, kimlik] {
        if (kokunAltinda(kok, klasor))
            QDir(klasor).removeRecursively();
        if (kimlik.isEmpty() || kapaniyor_->load() || !sunucu_)
            return;
        try {   // B23: en iyi çaba; sunucu işi 10 dk'da kendisi siler
            const qint64 son = simdiMs() + SILME_SURESI_MS;
            if (const auto s = sunucu_([kap = kapaniyor_, son] { return kap->load() || simdiMs() > son; }))
                s->onizlemeSil(kimlik);
        } catch (...) {
        }
    });
}

void BaglantiVekili::bitir(quint64 n, const QString& durum, const QString& hata)
{
    if (n != nesil_)
        return;
    ++nesil_;   // aynı işin geç gelen sonuçları yok sayılır, geç kimliği silinir
    birak();
    durumKoy(durum, hata);
}

void BaglantiVekili::yayinla(quint64 n, const QString& durum)
{
    if (n == nesil_ && !is_)
        durumKoy(durum);
}

void BaglantiVekili::kimlikKoy(quint64 n, const QString& kimlik)
{
    if (kimlik.isEmpty())
        return;
    if (n == nesil_)
        sunucuKimligi_ = kimlik;   // Markdown kipi işi sunucuda öncekinin yerine geçer: son kimlik tutulur
    else
        silmeyeGonder({}, kimlik);   // bırakılmış işin geç gelen kimliği sahipsiz kalmasın (B23)
}

void BaglantiVekili::durumKoy(const QString& durum, const QString& hata)
{
    durum_ = durum;
    hata_ = hata;
    emit guncellendi();
}

// ---- panel ----

void BaglantiVekili::hazirla(quint64 n, const QString& sahip, const OnizlemeSonucu& sonuc, const QString& klasor,
                             const QUrl& sayfa,
                             std::shared_ptr<SayfaIndirici> indirici)
{
    if (n != nesil_) {
        silmeyeGonder(klasor, {});
        return;
    }
    auto is = std::make_unique<Is>();
    is->sonuc = sonuc;
    is->klasor = klasor;
    is->sahip = sahip;
    is->alanAdi = anaMakineAdi(sayfa);
    is->baslik = sonuc.baslik;
    is->yazar = sonuc.yazar;
    for (const Parca& p : sonuc.parcalar)
        is->parcalar.append({p, false, false});
    struct Gidecek {
        int sira;
        QString kimlik;
        QUrl adres;
    };
    QList<Gidecek> gidecek;
    QSet<QString> gorulen;
    for (int i = 0; i < sonuc.resimler.size(); ++i) {
        const ResimKaydi& r = sonuc.resimler.at(i);
        ResimHali h{r.kimlik, r.alt, R_BEKLIYOR, {}};
        std::optional<QUrl> adres;
        if (resimKimligiGecerli(r.kimlik) && !gorulen.contains(r.kimlik))
            adres = resimAdresi(sayfa, sonuc.taban, r.kaynak);
        if (adres && gidecek.size() < RESIM_SAYI_AZAMI) {
            gorulen.insert(r.kimlik);
            gidecek.append({i, r.kimlik, *adres});
        } else {
            h.durum = R_ALINAMADI;
        }
        is->resimler.append(h);
    }
    is->resimToplam = int(gidecek.size());
    is->resimlerBitti = gidecek.isEmpty();
    aktifKlasor_ = klasor;
    is_ = std::move(is);
    parcalarDegisti();
    yayinlaIs();
    if (gidecek.isEmpty())
        return;
    const auto iptal = iptal_;
    havuzda([this, n, iptal, indirici, gidecek, sayfa, klasor] {
        QList<QUrl> adresler;
        for (const Gidecek& g : gidecek)
            adresler << g.adres;
        QList<baglanti::ResimSonucu> sonuclar;
        try {
            sonuclar = indirici->resimleriIndir(adresler, sayfa, [this, n](int bitti, int) {
                gonder([this, n, bitti] { resimIlerleme(n, bitti); });
            }, iptalIslevi(iptal));
        } catch (...) {   // iptal (ya da sözleşme dışı hata): hepsi alınamadı
        }
        QList<ResimYazimi> yazimlar;
        for (int i = 0; i < gidecek.size(); ++i) {
            const Gidecek& g = gidecek.at(i);
            ResimYazimi y{g.sira, R_ALINAMADI, {}};
            const baglanti::ResimSonucu* r = i < sonuclar.size() ? &sonuclar.at(i) : nullptr;
            try {   // sözleşme dışı istisna (bellek) havuzda terminate'e varmaz: resim alınamadı sayılır
                if (r && !r->hata && !r->bayt.isEmpty() && !iptalMi(*iptal)) {
                    const QString yol = klasor + u'/' + g.kimlik;
                    QFile f(yol);
                    bool yazildi = f.open(QIODevice::WriteOnly) && f.write(r->bayt) == r->bayt.size();
                    f.close();
                    QSize boyut;
                    if (yazildi) {
                        QImageReader okuyucu(yol);
                        boyut = okuyucu.size();   // yalnız başlık okunur, resim çözülmez (B21)
                    }
                    if (yazildi && boyut.isValid() && resimBoyutuUygun(boyut.width(), boyut.height())) {
                        y.durum = R_HAZIR;
                        y.yol = yol;
                    } else {
                        QFile::remove(yol);
                    }
                }
            } catch (...) {
                y = {g.sira, R_ALINAMADI, {}};
                QFile::remove(klasor + u'/' + g.kimlik);
            }
            yazimlar.append(y);
        }
        if (iptalMi(*iptal))   // bırakılan işin klasörüne yazılmış olabilir
            QDir(klasor).removeRecursively();
        gonder([this, n, klasor, yazimlar] { resimlerBitti(n, klasor, yazimlar); });
    });
}

void BaglantiVekili::resimIlerleme(quint64 n, int bitti)
{
    if (n != nesil_ || !is_ || bitti <= is_->resimBitti || is_->resimlerBitti)
        return;
    is_->resimBitti = std::min(bitti, is_->resimToplam);
    emit guncellendi();   // yalnız sayaç değişti: model resimlerBitti'de bir kez güncellenir
}

void BaglantiVekili::resimlerBitti(quint64 n, const QString& klasor, const QList<ResimYazimi>& sonuclar)
{
    if (n != nesil_ || !is_) {
        if (klasor != aktifKlasor_)
            silmeyeGonder(klasor, {});
        return;
    }
    for (const ResimYazimi& y : sonuclar) {
        if (y.sira < 0 || y.sira >= is_->resimler.size())
            continue;
        is_->resimler[y.sira].durum = y.durum;
        is_->resimler[y.sira].yol = y.yol;
    }
    is_->resimBitti = is_->resimToplam;
    is_->resimlerBitti = true;
    yayinlaIs();
}

void BaglantiVekili::parcaCikar(int i)
{
    isle([&](Is& is) {
        if (i < 0 || i >= is.parcalar.size() || is.parcalar[i].cikarildi)
            return;
        is.parcalar[i].cikarildi = true;
        is.geriYigini.append(i);
        parcalarDegisti();
    });
}

void BaglantiVekili::geriAl()
{
    isle([&](Is& is) {
        if (is.geriYigini.isEmpty())
            return;
        is.parcalar[is.geriYigini.takeLast()].cikarildi = false;
        parcalarDegisti();
    });
}

void BaglantiVekili::geriKoy(int i)
{
    isle([&](Is& is) {
        if (!is.geriYigini.removeOne(i))
            return;
        is.parcalar[i].cikarildi = false;
        parcalarDegisti();
    });
}

void BaglantiVekili::parcaDuzenle(int i, const QString& md)
{
    isle([&](Is& is) {
        if (i < 0 || i >= is.parcalar.size())
            return;
        IcParca& p = is.parcalar[i];
        if (md.trimmed().isEmpty()) {
            if (!p.cikarildi) {
                p.cikarildi = true;
                is.geriYigini.append(i);
                parcalarDegisti();
            }
            return;
        }
        if (md == p.p.md && p.p.durum == Parca::Normal)
            return;
        p.p.md = md;
        p.p.durum = Parca::Guncelleniyor;
        p.duzenlendi = true;
        if (!is.bekleyenMd.contains(p.p.kimlik))
            is.bekleyenMd.append(p.p.kimlik);
        if (!is.mdUcusta)
            mdGonder(false, is.bekleyenleriAl());
        parcalarDegisti();
    });
}

void BaglantiVekili::resimAlinamadi(const QString& kimlik)
{
    // Son denetim M2: Ekle sürerken de işlenir (metni değiştirmez); yoksa resim panelde sonsuza dek iskelet kalır ve
    // ikinci Ekle onu pakete koyar. O sırada paket yazılıyor olabilir: dosya silinmez, iş klasörüyle gider.
    if (!is_)
        return;
    for (ResimHali& r : is_->resimler) {
        if (r.kimlik != kimlik || r.durum != R_HAZIR)
            continue;
        if (!is_->ekleniyor && kokunAltinda(kok_, r.yol))
            QFile::remove(r.yol);
        r.durum = R_ALINAMADI;
        r.yol.clear();
        yayinlaIs();
        return;
    }
}

void BaglantiVekili::baslikYaz(const QString& baslik)
{
    isle([&](Is& is) { is.baslik = baslik; });
}

void BaglantiVekili::yazarYaz(const QString& yazar)
{
    isle([&](Is& is) { is.yazar = yazar; });
}

// ---- düzeltmeler (K11) ----

void BaglantiVekili::mdGonder(bool ekleIcin, const QList<QPair<QString, QString>>& gidecek)
{
    is_->mdUcusta = true;
    const quint64 n = nesil_;
    const auto iptal = iptal_;
    havuzda([this, n, sahip = is_->sahip, iptal, ekleIcin, gidecek] {
        const MdSonucu sonuc = mdIste(n, sahip, iptal, gidecek);
        gonder([this, n, ekleIcin, gidecek, sonuc] { mdBitti(n, ekleIcin, gidecek, sonuc); });
    });
}

BaglantiVekili::MdSonucu BaglantiVekili::mdIste(quint64 n, const QString& sahip, std::shared_ptr<IsIptali> iptal,
                                                const QList<QPair<QString, QString>>& gidecek)
{
    try {
        const auto si = altIptal(iptal);
        const auto s = sunucu_ ? sunucu_(iptalIslevi(si)) : nullptr;
        if (!s || s->sahip != sahip)
            return std::nullopt;
        QJsonArray parcalar;
        for (const auto& [kimlik, md] : gidecek)
            parcalar.append(QJsonObject{{u"kimlik"_s, kimlik}, {u"md"_s, md}});
        OnizlemeYaniti y = s->onizlemeMd(parcalar);
        const QString kimlik = y.kimlik;
        gonder([this, n, kimlik] { kimlikKoy(n, kimlik); });
        y = bekle(n, *si, *s, y);
        QHash<QString, Parca> sonuc;
        for (const Parca& p : mdYanitiAyristir(y.sonuc))
            sonuc.insert(p.kimlik, p);
        return sonuc;
    } catch (...) {
        return std::nullopt;
    }
}

void BaglantiVekili::uygula(const QList<QPair<QString, QString>>& gidecek, const MdSonucu& sonuc)
{
    for (const auto& [kimlik, md] : gidecek) {
        if (is_->bekleyenMd.contains(kimlik))   // uçarken yeniden düzeltildi: eski yanıt ezmez
            continue;
        IcParca* p = is_->parca(kimlik);
        if (!p)
            continue;
        if (sonuc && sonuc->contains(kimlik)) {
            const Parca& d = sonuc->value(kimlik);
            p->p.md = d.md;   // yalıtılmış hâl (Ruling B4)
            p->p.bloklar = d.bloklar;
            p->p.listeBas = d.listeBas;
            p->p.listeSon = d.listeSon;
            p->p.durum = Parca::Normal;
        } else {
            p->p.durum = Parca::GuncellenemediDuz;
        }
    }
}

void BaglantiVekili::mdBitti(quint64 n, bool ekleIcin, const QList<QPair<QString, QString>>& gidecek,
                             const MdSonucu& sonuc)
{
    if (n != nesil_ || !is_)
        return;
    is_->mdUcusta = false;
    uygula(gidecek, sonuc);
    parcalarDegisti();
    if (ekleIcin) {
        const bool kaldi = std::any_of(is_->parcalar.cbegin(), is_->parcalar.cend(), [](const IcParca& p) {
            return !p.cikarildi && p.p.durum == Parca::GuncellenemediDuz;
        });
        if (!sonuc || kaldi) {
            geriDon(M::ONIZLEME_GUNCELLENEMEDI);
            return;
        }
        // Ruling B33 (B4, gösterilen = eklenen): sunucunun yalıtılmış hâli kullanıcı görmeden pakete girmez. Panel yeni
        // hâli gösterir, değişen (gösterilen) parçalar vurgulanır; Ekle'ye yeniden basılınca eklenir.
        for (const auto& [kimlik, md] : gidecek)
            if (const IcParca* p = is_->parca(kimlik); p && !p->cikarildi)
                is_->guncellenenler.insert(kimlik);
        geriDon(M::ONIZLEME_GUNCELLENDI);
        return;
    }
    if (is_->ekleniyor) {   // Ekle bu yanıtı bekliyordu; bekleyenler Ekle'nin isteğine katılır
        ekleSurdur();
        return;
    }
    if (!is_->bekleyenMd.isEmpty())
        mdGonder(false, is_->bekleyenleriAl());
    yayinlaIs();
}

// ---- ekle ----

void BaglantiVekili::ekle()
{
    if (!is_ || is_->ekleniyor || !eklenebilirIc())
        return;
    is_->ekleniyor = true;
    is_->uyari.clear();
    is_->guncellenenler.clear();
    durumKoy(EKLENIYOR);
    ekleSurdur();
}

void BaglantiVekili::ekleSurdur()
{
    if (is_->mdUcusta)   // K11: uçan düzeltme önce biter; Ekle ikinci istek açmaz
        return;
    QList<QPair<QString, QString>> gidecek;
    for (const IcParca& p : std::as_const(is_->parcalar))
        if (!p.cikarildi && p.p.durum == Parca::GuncellenemediDuz)
            gidecek.append({p.p.kimlik, p.p.md});
    if (!gidecek.isEmpty()) {
        // Doğrulanmamış parça: bir kez yeniden önizlenir; bekleyen (çıkarılmış) düzeltmeler aynı isteğe katılır.
        for (const auto& k : is_->bekleyenleriAl())
            if (std::none_of(gidecek.cbegin(), gidecek.cend(), [&](const auto& g) { return g.first == k.first; }))
                gidecek.append(k);
        mdGonder(true, gidecek);
        return;
    }
    paketle();
}

void BaglantiVekili::paketle()
{
    if (is_->cokUzun) {
        geriDon({});
        return;
    }
    const QString md = birlesik();
    QSet<QString> kullanilan;
    for (const IcParca& p : std::as_const(is_->parcalar))
        if (!p.cikarildi)
            for (const QString& k : resimKimlikleri(p.p))
                kullanilan.insert(k);
    QList<QPair<QString, QString>> resimler;   // (kimlik, yol): yalnız kalan parçaların kullandığı hazır resimler
    for (const ResimHali& r : std::as_const(is_->resimler))
        if (r.durum == R_HAZIR && kullanilan.contains(r.kimlik))
            resimler.append({r.kimlik, r.yol});
    const QString baslik = is_->baslik.trimmed(), yazar = is_->yazar.trimmed();
    const QString klasor = is_->klasor;
    const QString hedef = klasor + u'/' + paketAdi(baslik);
    const quint64 n = nesil_;
    const auto iptal = iptal_;
    havuzda([this, n, sahip = is_->sahip, iptal, md, resimler, baslik, yazar, klasor, hedef] {
        bool bagli = false;
        try {
            const auto s = sunucu_ ? sunucu_(iptalIslevi(iptal)) : nullptr;
            bagli = s && s->sahip == sahip;
        } catch (...) {
        }
        if (!bagli)   // düzenlemeler panelde kalır
            return gonder([this, n] {
                if (n == nesil_ && is_)
                    geriDon(M::ESITLEME_KAPALI);
            });
        bool yazildi = false;
        try {   // sözleşme dışı istisna (bellek: paket ~70 MiB) → yazılamadı → ONIZLEME_HAZIRLANAMADI (Android M5)
            // Klasör önizlemede yaratıldı; yoksa iş bırakılmıştır, yeniden yaratılmaz.
            if (!iptalMi(*iptal) && QFileInfo(klasor).isDir()) {
                QList<QPair<QString, QByteArray>> baytlar;
                bool okundu = true;
                for (const auto& [kimlik, yol] : resimler) {
                    QFile f(yol);
                    if (!f.open(QIODevice::ReadOnly)) {
                        okundu = false;
                        break;
                    }
                    baytlar.append({kimlik, f.readAll()});
                }
                if (okundu) {
                    const QByteArray veri = textpackYaz(md, baytlar, baslik, yazar);
                    if (veri.size() <= PAKET_AZAMI) {
                        QFile f(hedef);
                        yazildi = f.open(QIODevice::WriteOnly) && f.write(veri) == veri.size();
                        f.close();
                        if (!yazildi)
                            QFile::remove(hedef);
                    }
                }
            }
        } catch (...) {
            yazildi = false;
            QFile::remove(hedef);
        }
        if (iptalMi(*iptal))
            QDir(klasor).removeRecursively();
        gonder([this, n, klasor, hedef, yazildi] { paketYazildi(n, klasor, hedef, yazildi); });
    });
}

void BaglantiVekili::paketYazildi(quint64 n, const QString& klasor, const QString& hedef, bool yazildi)
{
    if (n != nesil_ || !is_) {
        if (klasor != aktifKlasor_)
            silmeyeGonder(klasor, {});
        return;
    }
    if (!yazildi) {
        geriDon(M::ONIZLEME_HAZIRLANAMADI);
        return;
    }
    // Klasör artık kuyruğun: yükleme bitince KitapServisi siler.
    const QString kimlik = std::exchange(sunucuKimligi_, {});
    const QString sahip = is_->sahip;
    aktifKlasor_.clear();
    is_.reset();
    iptal_.reset();
    ++nesil_;
    model_->temizle();
    durumKoy(BOS);
    if (ekleyici_)
        ekleyici_(hedef, sahip);
    else
        silmeyeGonder(klasor, {});
    if (!kimlik.isEmpty())
        silmeyeGonder({}, kimlik);
}

void BaglantiVekili::geriDon(const QString& uyari)
{
    is_->ekleniyor = false;
    is_->uyari = uyari;
    if (!is_->bekleyenMd.isEmpty() && !is_->mdUcusta)
        mdGonder(false, is_->bekleyenleriAl());
    yayinlaIs();
}

// ---- hesaplar ----

QString BaglantiVekili::birlesik() const
{
    QList<BirlesimParcasi> l;
    for (const IcParca& p : std::as_const(is_->parcalar))
        if (!p.cikarildi)
            l.append({p.p.md, p.p.listeBas, p.p.listeSon});
    return parcalariBirlestir(l);
}

void BaglantiVekili::parcalarDegisti()
{
    is_->cokUzun = MdSinirlari::asar(birlesik());
    // B33: "güncellendi" vurgusu ve iletisi sonraki değişiklikte kalkar.
    is_->guncellenenler.clear();
    if (is_->uyari == M::ONIZLEME_GUNCELLENDI)
        is_->uyari.clear();
    // Uyarının dayanağı kalmadıysa (doğrulanmamış parça düzeldi ya da çıkarıldı) uyarı kalkar.
    if (is_->uyari == M::ONIZLEME_GUNCELLENEMEDI
        && std::none_of(is_->parcalar.cbegin(), is_->parcalar.cend(), [](const IcParca& p) {
               return !p.cikarildi && p.p.durum == Parca::GuncellenemediDuz;
           }))
        is_->uyari.clear();
}

bool BaglantiVekili::eklenebilirIc() const
{
    if (!is_ || is_->ekleniyor || !is_->resimlerBitti || is_->cokUzun)
        return false;
    bool metin = false;
    for (const IcParca& p : std::as_const(is_->parcalar)) {
        if (p.cikarildi)
            continue;
        if (p.p.durum == Parca::Guncelleniyor)
            return false;
        metin = metin || !p.p.md.isEmpty();
    }
    return metin;
}

void BaglantiVekili::yayinlaIs()
{
    if (!is_)
        return;
    if (!is_->ekleniyor) {
        durum_ = HAZIR;
        hata_ = is_->uyari;
    }
    QList<Parca> parcalar;
    for (const IcParca& p : std::as_const(is_->parcalar))
        parcalar.append(p.yayim());
    QHash<QString, OnizlemeModeli::Resim> resimler;
    for (const ResimHali& r : std::as_const(is_->resimler))
        if (!resimler.contains(r.kimlik) || r.durum == R_HAZIR)
            resimler.insert(r.kimlik, {r.durum, r.durum == R_HAZIR ? r.yol : QString()});
    model_->ayarla(parcalar, resimler, is_->guncellenenler);
    emit guncellendi();
}

QString BaglantiVekili::asamaMetni() const
{
    if (durum_ == INDIRILIYOR)
        return M::SAYFA_INDIRILIYOR;
    if (durum_ == AYIKLANIYOR)
        return M::YAZI_AYIKLANIYOR;
    if (durum_ == HAZIR && is_ && is_->resimToplam > 0 && !is_->resimlerBitti)
        return M::RESIMLER_INDIRILIYOR.arg(u"%1/%2"_s.arg(is_->resimBitti).arg(is_->resimToplam));
    return {};
}

QString BaglantiVekili::hataMetni() const
{
    if (durum_ == HATA)
        return hata_;
    return is_ ? is_->uyari : QString();
}

QString BaglantiVekili::baslik() const
{
    return is_ ? is_->baslik : QString();
}

QString BaglantiVekili::yazar() const
{
    return is_ ? is_->yazar : QString();
}

QString BaglantiVekili::bilgiSatiri() const
{
    if (!is_)
        return {};
    QList<Parca> parcalar;
    for (const IcParca& p : std::as_const(is_->parcalar))
        parcalar.append(p.yayim());
    return OnizlemeModeli::bilgiSatiri(is_->alanAdi, parcalar);
}

int BaglantiVekili::resimBitti() const
{
    return is_ ? is_->resimBitti : 0;
}

int BaglantiVekili::resimToplam() const
{
    return is_ ? is_->resimToplam : 0;
}

int BaglantiVekili::alinamayanResim() const
{
    if (!is_)
        return 0;
    return int(std::count_if(is_->resimler.cbegin(), is_->resimler.cend(),
                             [](const ResimHali& r) { return r.durum == R_ALINAMADI; }));
}

bool BaglantiVekili::degisti() const
{
    if (!is_)
        return false;
    return std::any_of(is_->parcalar.cbegin(), is_->parcalar.cend(),
                       [](const IcParca& p) { return p.cikarildi || p.duzenlendi; })
           || is_->baslik != is_->sonuc.baslik || is_->yazar != is_->sonuc.yazar;
}

bool BaglantiVekili::eklenebilir() const
{
    return durum_ == HAZIR && eklenebilirIc();
}

bool BaglantiVekili::cokUzun() const
{
    return is_ && is_->cokUzun;
}

bool BaglantiVekili::geriAlinabilir() const
{
    return is_ && !is_->geriYigini.isEmpty();
}

} // namespace kelam
