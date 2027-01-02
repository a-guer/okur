#include "sunum/SunumVerisi.h"

#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "sunum/IzHaritasi.h"
#include "sunum/KisiPaleti.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJSEngine>
#include <QPointer>
#include <QTimeZone>

#include <algorithm>
#include <utility>

namespace kelam {

using namespace sunum;

SunumVerisi* SunumVerisi::ornek()
{
    static QPointer<SunumVerisi> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new SunumVerisi(ortakKulliyat(), Kaynaklar::kitaplarimKoku(), {}, {}, QCoreApplication::instance());
        // Uygulama nesnesinden önce, olay döngüsü biterken: iş parçacıkları biter, geçici paketler silinir.
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, tek, [] { delete tek; });
    }
    return tek;
}

SunumVerisi* SunumVerisi::create(QQmlEngine*, QJSEngine*)
{
    SunumVerisi* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

SunumVerisi::SunumVerisi(std::shared_ptr<const Kulliyat> kulliyat, const QString& paketKoku, SunumSureleri sureler,
                         PaketSureleri paketSureleri, QObject* ebeveyn)
    : QObject(ebeveyn), sureler_(sureler), kulliyat_(std::move(kulliyat)), kisiler_(new KisilerModeli(this)),
      yerler_(new YerBulucu(kulliyat_, this)), sayilar_(new IstatistikBulucu(kulliyat_, this)), listeler_(new ListeBulucu(this)),
      tarayici_(new KitapTarayici(kulliyat_, this)),
      paketler_(std::make_unique<GrupPaketleri>(paketKoku, kulliyat_, paketSureleri))
{
    gizleme_.setObjectName(QStringLiteral("gizleme"));
    gizleme_.setSingleShot(true);
    gizleme_.setInterval(sureler_.gizlemeMs);
    connect(&gizleme_, &QTimer::timeout, this, [this] {
        gizle(true);
        if (durum_ == Durum::Bagli)   // hata da gelmedi: istek asılı
            durumAyarla(Durum::Ulasilamiyor);
    });
    connect(yerler_, &YerBulucu::degisti, this, &SunumVerisi::isaretlerDegisti);
    connect(sayilar_, &IstatistikBulucu::hazir, this, &SunumVerisi::istatistikHazir);
    connect(listeler_, &ListeBulucu::hazir, this, &SunumVerisi::listeHazir);
    connect(tarayici_, &KitapTarayici::hazir, this, &SunumVerisi::yerlerHazir);
    connect(this, &SunumVerisi::grupKitabiDegisti, this, &SunumVerisi::grupRafiDegisti);
    connect(kisiler_, &KisilerModeli::secimDegisti, this, [this] {
        QMetaObject::invokeMethod(isci_, [i = isci_, l = kisiler_->secililer()] { i->secilenler(l); });
        gorunumuYenile();
    });
    connect(paketler_.get(), &GrupPaketleri::degisti, this, &SunumVerisi::grupKitabiDegisti);
    connect(paketler_.get(), &GrupPaketleri::paketDegisti, this, [this](const QString& kitap) {
        yerler_->kitapDegisti(kitap);
        sayilar_->kitapDegisti(kitap);
        tarayici_->kitapDegisti(kitap);
        emit kitapPaketiDegisti(kitap);
    });

    is_.setObjectName(QStringLiteral("kelam-sunum"));
    isci_ = new SunumIscisi(sureler_, nesil_);
    isci_->moveToThread(&is_);
    const auto guncel = [this](quint64 n) { return n == nesil_->load(); };
    connect(isci_, &SunumIscisi::listeGeldi, this, [this, guncel](quint64 n, const QList<Okur>& l) {
        if (guncel(n))
            listeAl(l);
    });
    connect(isci_, &SunumIscisi::hataOldu, this, [this, guncel](quint64 n, SunumHatasi::Tur t) {
        if (guncel(n))
            hataAl(t);
    });
    connect(isci_, &SunumIscisi::kisiAtildi, this, [this, guncel](quint64 n, const QString& id) {
        if (!guncel(n))
            return;
        at(id);
        gorunumuYenile();
    });
    connect(isci_, &SunumIscisi::kisiGeldi, this, [this, guncel](quint64 n, const Okur& izin, const KisiOzetiP& ozet) {
        const auto o = kisiler_->okur(izin.id);
        if (!guncel(n) || !o || !o->ayniIzin(izin))
            return;
        veriler_.insert(izin.id, {izin, ozet});
        kisiler_->hazirAyarla(izin.id, true);
        gorunumuYenile();
        istenenPaketleriVer();
    });
    is_.start();
}

SunumVerisi::~SunumVerisi()
{
    nesil_->fetch_add(1);   // süren istek kesilir
    disconnect(isci_, nullptr, this, nullptr);
    disconnect(kisiler_, nullptr, this, nullptr);
    disconnect(paketler_.get(), nullptr, this, nullptr);
    QMetaObject::invokeMethod(isci_, [i = isci_] { delete i; }, Qt::BlockingQueuedConnection);
    is_.quit();
    is_.wait();
    kulliyat_->kitaplarimBasliklariAyarla({});   // külliyat daha uzun yaşar
}

void SunumVerisi::baslat(const QUrl& sunucu, const QString& anahtar)
{
    if (sunucu.isEmpty() || anahtar.isEmpty())
        return durdur();
    if (sunucu == sunucu_ && anahtar == anahtar_ && durum_ != Durum::Kapali && durum_ != Durum::AnahtarGecersiz)
        return;
    durdur();
    sunucu_ = sunucu;
    anahtar_ = anahtar;
    const quint64 n = nesil_->fetch_add(1) + 1;
    durumAyarla(Durum::Baglaniyor);
    QMetaObject::invokeMethod(isci_, [i = isci_, n, sunucu, anahtar] { i->baslat(n, sunucu, anahtar); });
    paketler_->baslat(sunucu, anahtar);
}

void SunumVerisi::durdur()
{
    if (durum_ == Durum::Kapali)
        return;
    nesil_->fetch_add(1);
    QMetaObject::invokeMethod(isci_, [i = isci_] { i->durdur(); });
    sunucu_.clear();
    anahtar_.clear();
    hepsiniAt();
    durumAyarla(Durum::Kapali);
}

void SunumVerisi::yenidenDene()
{
    if (durum_ == Durum::Kapali)
        return;
    if (durum_ == Durum::AnahtarGecersiz)
        return baslat(QUrl(sunucu_), QString(anahtar_));   // kopya: durdur() üyeleri boşaltır
    QMetaObject::invokeMethod(isci_, [i = isci_] { i->hemenYokla(); });
}

QString SunumVerisi::durumMetni() const
{
    switch (durum_) {
    case Durum::Kapali:
    case Durum::Bagli:
        return {};
    case Durum::Baglaniyor:
        return QStringLiteral("Bağlanıyor…");
    case Durum::AnahtarGecersiz:
        return QStringLiteral("Sunum anahtarı geçerli değil. Bağlantı ekranından yeni anahtarı yaz.");
    case Durum::SunucuEski:
        return QStringLiteral("Sunucu, sunumda kişileri göstermeyi henüz bilmiyor.");
    case Durum::CokIstek:
        return QStringLiteral("Sunucu biraz beklememizi istedi. Kendiliğinden yeniden denenecek.");
    case Durum::Ulasilamiyor:
        break;
    }
    return QStringLiteral("Sunucuya ulaşılamıyor. Kendiliğinden yeniden denenecek.");
}

void SunumVerisi::durumAyarla(Durum d)
{
    if (std::exchange(durum_, d) != d)
        emit durumDegisti();
}

void SunumVerisi::gizle(bool gizli)
{
    if (std::exchange(gizli_, gizli) == gizli)
        return;
    emit durumDegisti();
    gorunumuYenile();
    for (const PaylasilanKitap& k : paketler_->kitaplar())
        emit grupKitabiDegisti(k.kayit.kimlik);
}

qint64 SunumVerisi::sonBasaridanBeri() const
{
    return std::max(basari_.isValid() ? basari_.elapsed() : 0, QDateTime::currentMSecsSinceEpoch() - basariAni_);
}

void SunumVerisi::listeAl(const QList<Okur>& okurlar)
{
    // Önce düşenler ve izni yenilenenler: gizliyken dönen liste onları bir an bile göstermesin.
    QHash<QString, Okur> yeni;
    for (const Okur& o : okurlar)
        yeni.insert(o.id, o);
    for (const QString& id : veriler_.keys())
        if (const auto y = yeni.constFind(id); y == yeni.cend() || !y->ayniIzin(veriler_.value(id).izin))
            at(id);
    kisiler_->ayarla(okurlar);
    basari_.start();
    basariAni_ = QDateTime::currentMSecsSinceEpoch();
    gizleme_.start();
    const bool ilk = !std::exchange(listeGeldi_, true);
    gorunumuYenile();
    gizle(false);
    if (durum_ != Durum::Bagli)
        durumAyarla(Durum::Bagli);
    else if (ilk)
        emit durumDegisti();
}

void SunumVerisi::hataAl(SunumHatasi::Tur tur)
{
    switch (tur) {
    case SunumHatasi::Tur::AnahtarGecersiz:
        hepsiniAt();
        return durumAyarla(Durum::AnahtarGecersiz);
    case SunumHatasi::Tur::UcYok:
        durumAyarla(Durum::SunucuEski);
        break;
    case SunumHatasi::Tur::CokIstek:
        durumAyarla(Durum::CokIstek);
        break;
    case SunumHatasi::Tur::IzinYok:
    case SunumHatasi::Tur::Ulasilamadi:
        durumAyarla(Durum::Ulasilamiyor);
        break;
    }
    if (listeGeldi_ && sonBasaridanBeri() >= sureler_.gizlemeMs)   // bilgisayar uyumuş olabilir
        gizle(true);
}

// Bir kişinin verisi, işaretleri ve sayıları. Görünümü yenilemek çağıranındır.
void SunumVerisi::at(const QString& id)
{
    if (!veriler_.remove(id))
        return;
    sayilar_->at(id);
    listeler_->at(id);
    tarayici_->at(id);
    kisiler_->hazirAyarla(id, false);
    istenenPaketleriVer();
}

void SunumVerisi::hepsiniAt()
{
    gizleme_.stop();
    for (const QString& id : veriler_.keys()) {
        sayilar_->at(id);
        listeler_->at(id);
        tarayici_->at(id);
    }
    veriler_.clear();
    istenenPaketleriVer();   // kişilerin kitap adları külliyattan da gider
    paketler_->durdur();
    listeGeldi_ = false;
    gizli_ = false;
    kisiler_->bosalt();
    gorunumuYenile();
}

void SunumVerisi::gorunumuYenile()
{
    const QList<Gorunen> yeni = gorunenler();
    if (yeni == sonGorunenler_)   // olağan yoklama: hiçbir şey değişmedi
        return;
    sonGorunenler_ = yeni;
    QList<YerBulucu::Kisi> l;
    for (const Gorunen& g : yeni)
        l << YerBulucu::Kisi{g.id, g.ozet};
    yerler_->kisiler(l);
    emit gorunenlerDegisti();
}

void SunumVerisi::istenenPaketleriVer()
{
    QHash<QString, KitaplarimKaydi> l;
    QHash<QString, QPair<QString, QString>> basliklar;
    for (const Kisi& k : std::as_const(veriler_))
        for (const KitaplarimKaydi& e : k.ozet->eklenenler) {
            l.insert(e.kimlik, e);
            basliklar.insert(e.kimlik, {e.baslik, e.yazar});
        }
    kulliyat_->kitaplarimBasliklariAyarla(basliklar);
    paketler_->istenenler(l.values());
}

void SunumVerisi::sec(const QString& kimlik, bool secili)
{
    kisiler_->sec(kimlik, secili);
}

void SunumVerisi::hepsiniSec(bool secili)
{
    for (const Okur& o : QList<Okur>(kisiler_->okurlar()))
        kisiler_->sec(o.id, secili);
}

QColor SunumVerisi::cizgiRengi(int yuva, int okumaTemasi)
{
    return kisi_paleti::cizgi(yuva, okumaTemasi);
}

QColor SunumVerisi::dolguRengi(int yuva, int okumaTemasi)
{
    return kisi_paleti::dolgu(yuva, okumaTemasi);
}

QList<SunumVerisi::Gorunen> SunumVerisi::gorunenler() const
{
    QList<Gorunen> l;
    if (gizli_)
        return l;
    for (const QString& id : kisiler_->secililer())
        if (const auto v = veriler_.constFind(id); v != veriler_.cend())
            l << Gorunen{id, kisiler_->etiket(id), kisiler_->yuva(id), v->ozet};
    return l;
}

QStringList SunumVerisi::gorunenEtiketler() const
{
    QStringList l;
    for (const Gorunen& g : gorunenler())
        l << g.etiket;
    return l;
}

KisiOzetiP SunumVerisi::ozet(const QString& kimlik) const
{
    return gizli_ || !kisiler_->seciliMi(kimlik) ? nullptr : veriler_.value(kimlik).ozet;
}

void SunumVerisi::bolumleriIste(const QString& kitap, const QList<int>& bolumler)
{
    yerler_->iste(kitap, bolumler);
}

KisiBolumuP SunumVerisi::bolumIsaretleri(const QString& kimlik, const QString& kitap, int bolum) const
{
    return ozet(kimlik) ? yerler_->bolum(kimlik, kitap, bolum) : nullptr;
}

KitapIstatistigi SunumVerisi::istatistik(const QString& kimlik, const QString& kitap)
{
    return sayilar_->istatistik(kimlik, ozet(kimlik), kitap);
}

KisiListesiP SunumVerisi::liste(const QString& kimlik, const QString& kitap)
{
    return listeler_->liste(kimlik, ozet(kimlik), kitap);
}

KitapYerleriP SunumVerisi::yerler(const QString& kimlik, const QString& kitap)
{
    return tarayici_->yerler(kimlik, ozet(kimlik), kitap);
}

QVariantMap SunumVerisi::kisi(const QString& kimlik) const
{
    if (!kisiler_->okur(kimlik))
        return {};
    if (gizli_)
        return {{QStringLiteral("kimlik"), kimlik}, {QStringLiteral("secili"), kisiler_->seciliMi(kimlik)}, {QStringLiteral("hazir"), false}};
    return {{QStringLiteral("kimlik"), kimlik}, {QStringLiteral("etiket"), kisiler_->etiket(kimlik)},
            {QStringLiteral("yuva"), kisiler_->yuva(kimlik)}, {QStringLiteral("secili"), kisiler_->seciliMi(kimlik)},
            {QStringLiteral("hazir"), ozet(kimlik) != nullptr}};
}

QVariantMap SunumVerisi::iz(const QString& kimlik, const QString& kitap, const QString& anahtar) const
{
    const KisiOzetiP o = ozet(kimlik);
    const auto k = o ? o->kitaplar.constFind(kitap) : QHash<QString, KisiKitabi>::const_iterator{};
    if (!o || k == o->kitaplar.cend())
        return {};
    QVariantMap m{{QStringLiteral("kimlik"), kimlik}, {QStringLiteral("etiket"), kisiler_->etiket(kimlik)},
                  {QStringLiteral("yuva"), kisiler_->yuva(kimlik)}, {QStringLiteral("kitap"), kitap},
                  {QStringLiteral("anahtar"), anahtar}};
    const auto ekle = [&](KisiIsareti::Tur tur, int bolum, const QString& alinti, const QString& metin, const QString& sozcuk, qint64 gun) {
        m.insert({{QStringLiteral("tur"), turAdi(tur)}, {QStringLiteral("bolum"), bolum},
                  {QStringLiteral("alinti"), alinti.simplified()}, {QStringLiteral("metin"), metin},
                  {QStringLiteral("sozcuk"), sozcuk}, {QStringLiteral("gun"), gunMetni(gun)}});
        return m;
    };
    for (const KisiNotu& n : k->notlar)
        if (n.isaret.anahtar == anahtar)
            return ekle(n.bolumNotu() ? KisiIsareti::Tur::BolumNotu
                        : n.notAl()   ? KisiIsareti::Tur::Not
                        : n.isaret.tur == TUR_ALT_CIZGI ? KisiIsareti::Tur::AltiCizili : KisiIsareti::Tur::Vurgu,
                        n.isaret.bolum, n.isaret.secili, n.isaret.notMetni, {}, n.isaret.olusturma);
    for (const KisiBakisi& b : k->bakislar)
        if (b.bakis.anahtar == anahtar)
            return ekle(KisiIsareti::Tur::Kelime, b.bakis.bolum, o->sozcukler.value(b.bakis.sozcuk).gorunen, {}, b.bakis.sozcuk, b.bakis.tarih);
    return {};
}

QVariantMap SunumVerisi::kelime(const QString& kimlik, const QString& sozcuk) const
{
    const KisiOzetiP o = ozet(kimlik);
    const auto s = o ? o->sozcukler.constFind(sozcuk) : QHash<QString, Sozcuk>::const_iterator{};
    if (!o || s == o->sozcukler.cend())
        return {};
    QStringList notlar;
    for (const KisiKelimeNotu& n : o->kelimeNotlari.value(sozcuk))
        notlar << n.icerik.metin;
    return {{QStringLiteral("gorunen"), s->gorunen}, {QStringLiteral("baslik"), s->tdvBaslik},
            {QStringLiteral("tanim"), s->tdvTanim}, {QStringLiteral("notlar"), notlar}};
}

QVariantMap SunumVerisi::izSayisi(const QString& kimlik, const QString& kitap) const
{
    qsizetype notSayisi = 0, kelimeSayisi = 0;
    if (const KisiOzetiP o = ozet(kimlik)) {
        QSet<QString> sozcukler;
        for (auto k = o->kitaplar.cbegin(); k != o->kitaplar.cend(); ++k) {
            if (!kitap.isEmpty() && k.key() != kitap)
                continue;
            notSayisi += k->notlar.size();
            for (const KisiBakisi& b : k->bakislar)
                sozcukler.insert(b.bakis.sozcuk);
        }
        kelimeSayisi = kitap.isEmpty() ? o->sozcukler.size() : sozcukler.size();
    }
    return {{QStringLiteral("not"), notSayisi}, {QStringLiteral("kelime"), kelimeSayisi}};
}

QVariantMap SunumVerisi::sayilar(const QString& kimlik, const QString& kitap)
{
    const KisiOzetiP o = ozet(kimlik);
    if (!o)
        return {};
    const KitapIstatistigi i = istatistik(kimlik, kitap);
    QMap<QString, qint64> gunler;
    for (auto k = o->kitaplar.cbegin(); k != o->kitaplar.cend(); ++k)
        if (kitap.isEmpty() || k.key() == kitap)
            for (auto g = k->gunler.cbegin(); g != k->gunler.cend(); ++g)
                gunler[g.key()] += g.value();
    constexpr int GUN = 30;
    const QDate bugun = QDate::currentDate();
    qint64 enCok = 1;
    for (int n = 0; n < GUN; ++n)
        enCok = std::max(enCok, gunler.value(bugun.addDays(-n).toString(Qt::ISODate)));
    QVariantList son;
    for (int n = GUN - 1; n >= 0; --n) {
        const QDate g = bugun.addDays(-n);
        const qint64 ms = gunler.value(g.toString(Qt::ISODate));
        son << QVariantMap{{QStringLiteral("gun"), gunMetni(g.startOfDay(QTimeZone::UTC).toMSecsSinceEpoch())},
                           {QStringLiteral("sure"), ms > 0 ? okumaSuresi(ms) : QStringLiteral("Okuma yok")},
                           {QStringLiteral("oran"), double(ms) / double(enCok)}};
    }
    return {{QStringLiteral("sure"), okumaSuresi(kitap.isEmpty() ? i.genelSure : i.sure)},
            {QStringLiteral("gun"), kitap.isEmpty() ? i.genelGun : int(i.gunler.size())},
            {QStringLiteral("yer"), i.yer}, {QStringLiteral("bolum"), i.bolumBasligi}, {QStringLiteral("oran"), i.oran},
            {QStringLiteral("yerBelli"), i.yerBelli}, {QStringLiteral("genelSure"), okumaSuresi(i.genelSure)},
            {QStringLiteral("genelGun"), i.genelGun}, {QStringLiteral("gunler"), son}};
}

QVariantList SunumVerisi::grupRafi() const
{
    using D = PaylasilanKitap::Durum;
    QVariantList l;
    for (const PaylasilanKitap& k : grupKitaplari()) {
        const QString durum = k.durum == D::Hazir  ? QString()
                              : k.durum == D::Hata ? QStringLiteral("İnemedi, yeniden denenecek")
                              : k.oran > 0         ? QStringLiteral("İniyor, %%1").arg(int(k.oran * 100))
                                                   : QStringLiteral("İniyor…");
        l << QVariantMap{{QStringLiteral("kimlik"), k.kayit.kimlik}, {QStringLiteral("baslik"), k.kayit.baslik},
                         {QStringLiteral("yazar"), k.kayit.yazar},
                         {QStringLiteral("sira"), k.kayit.kimlik.mid(2, 7).toInt(nullptr, 16)},   // Okur'daki renk
                         {QStringLiteral("hazir"), k.durum == D::Hazir}, {QStringLiteral("hatali"), k.durum == D::Hata},
                         {QStringLiteral("durum"), durum}};
    }
    return l;
}

QList<PaylasilanKitap> SunumVerisi::grupKitaplari() const
{
    QList<PaylasilanKitap> l;
    if (gizli_)
        return l;
    for (const PaylasilanKitap& k : paketler_->kitaplar())
        if (k.durum != PaylasilanKitap::Durum::Soruluyor && k.durum != PaylasilanKitap::Durum::Paylasilmamis)
            l << k;
    return l;
}

} // namespace kelam
