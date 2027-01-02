#include "arayuz/TekrarDenetleyici.h"

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/LugatDenetleyici.h"
#include "arayuz/SozlukVekili.h"
#include "cekirdek/sozluk/PencereSunumu.h"

#include <QScopedValueRollback>
#include <QtConcurrent>

#include <algorithm>
#include <chrono>

namespace kelam {

namespace {

using kelime_tekrar::yerelDilim;

bool bosluk(const QString& s)
{
    return s.trimmed().isEmpty();
}

// Sözcüğün kartında gösterilecek TDV maddesi (yoksa boş).
QString tdvMaddesi(const Sozcuk& s, const kelime_tekrar::Aday& a)
{
    return a.tdvTur == TUR_DOGRUDAN && !a.tdvGizli ? s.tdvId : QString();
}

std::function<qint64()>& sinamaSaati()
{
    static std::function<qint64()> saat;
    return saat;
}

qint64 gecen()
{
    using namespace std::chrono;
    return sinamaSaati() ? sinamaSaati()() : duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Kartın cümlesi: son bakış.
Bakis sonBakis(const SozlukOzeti& o, const QString& sozcuk)
{
    const QList<Bakis> bakislar = o.bakislar.value(sozcuk);
    const auto son = std::max_element(bakislar.cbegin(), bakislar.cend(), [](const Bakis& a, const Bakis& b) {
        return a.tarih != b.tarih ? a.tarih < b.tarih : a.anahtar < b.anahtar;
    });
    return son != bakislar.cend() ? *son : Bakis{};
}

KartSozu kartSozu(const SozlukOzeti& o, const QString& sozcuk)
{
    return kelam::kartSozu(sonBakis(o, sozcuk), o.sozcukler.value(sozcuk).gorunen);
}

QString maddeleri(const SozlukOzeti& o, const QString& sozcuk)
{
    const Sozcuk s = o.sozcukler.value(sozcuk);
    const auto a = o.tekrarAdayi(sozcuk);
    return s.kubbealtiId + QLatin1Char('|') + (s.kubbealtiId.isEmpty() ? QString() : sonBakis(o, sozcuk).anahtar) + QLatin1Char('|')
           + (a && !tdvMaddesi(s, *a).isEmpty() ? s.tdvId + QLatin1Char('|') + s.tdvTanim : QString());
}

// Kapatılmış da olsa kart olabilir mi.
bool maddesiVar(kelime_tekrar::Aday a)
{
    a.kayit.reset();
    return kelime_tekrar::kartOlur(a);
}

bool kapaliMi(const kelime_tekrar::Aday& a)
{
    return a.kayit && a.kayit->kapali;
}

QString gunMetni(int gun)
{
    return gun == 0 ? QStringLiteral("Bugün") : gun == 1 ? QStringLiteral("Yarın") : QStringLiteral("%1 gün sonra").arg(gun);
}

} // namespace

void TekrarDenetleyici::sinamaGecen(std::function<qint64()> saat)
{
    sinamaSaati() = std::move(saat);
}

TekrarDenetleyici::TekrarDenetleyici(QObject* ebeveyn) : TekrarDenetleyici(SozlukVekili::ornek(), ortakKulliyat(), ebeveyn) {}

TekrarDenetleyici::TekrarDenetleyici(SozlukVekili* vekil, std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QObject(ebeveyn), vekil_(vekil), kulliyat_(std::move(kulliyat))
{
    Q_ASSERT(vekil);
    gunZamanlayici_.setSingleShot(true);
    connect(&gunZamanlayici_, &QTimer::timeout, this, &TekrarDenetleyici::yenile);
    connect(vekil, &SozlukVekili::ozetDegisti, this, [this] {
        if (!yaziliyor_)
            yenile();
    });
    connect(vekil, &SozlukVekili::kubbealtiGeldi, this, &TekrarDenetleyici::kubbealtiGeldi);
    connect(vekil, &SozlukVekili::tdvGeldi, this, &TekrarDenetleyici::tdvGeldi);
    yenile();
}

void TekrarDenetleyici::bildir()
{
    ++surum_;
    emit degisti();
}

void TekrarDenetleyici::gunuKur()
{
    const qint64 simdi = vekil_->simdi();
    const qint64 kalan = kelime_tekrar::gunBasi(simdi, yerelDilim(), 1) - simdi;
    gunZamanlayici_.start(int(std::clamp<qint64>(kalan, 1, GUN_YOKLAMASI_MS)));
}

void TekrarDenetleyici::yenile()
{
    if (!vekil_)
        return;
    gunuKur();
    const SozlukOzeti& o = vekil_->ozet();
    const QList<kelime_tekrar::Aday> adaylar = o.tekrarAdaylari();
    const qint64 simdi = vekil_->simdi();
    const QStringList sira = kelime_tekrar::gostermeSirasi(adaylar, simdi, yerelDilim());
    bugun_ = int(sira.size());
    yarin_ = int(kelime_tekrar::sira(adaylar, kelime_tekrar::gunBasi(simdi, yerelDilim(), 1), yerelDilim()).size());
    // Kayıt basıştan sonra değiştiyse (başka cihaz, başka hesap) geri alınacak bir şey yok.
    if (geri_ && o.tekrarlar.value(geri_->sozcuk) != geri_->sonra)
        geri_.reset();

    if (!sira.contains(sozcuk_))
        kartaGec(sira.value(0));
    // Gösterilen sözcüğün maddesi değişti (listeden çıkarıldı, başka cihazda madde bulundu): eski mana kalmaz.
    if (!sozcuk_.isEmpty() && maddeleri(o, sozcuk_) != maddeleri_) {
        manayiSifirla();
        manayiIste(acik_);
    }
    if (!sozcuk_.isEmpty()) {
        durum_ = acik_ ? Cevap : Soru;
        cumleyiKur();
    } else if (!vekil_->ozetHazir()) {
        durum_ = Yukleniyor;
    } else {
        durum_ = std::any_of(adaylar.cbegin(), adaylar.cend(), maddesiVar) ? Bitti : Bos;
    }
    bildir();
}

void TekrarDenetleyici::kartaGec(const QString& sozcuk)
{
    sozcuk_ = sozcuk;
    acik_ = false;
    kart_.clear();
    bakis_.clear();
    kaynak_.clear();
    ++kaynakNesli_;
    manayiSifirla();
    if (sozcuk_.isEmpty())
        return;
    ++kartNo_;
    kartGeldi_ = gecen();
    manayiIste(false);
}

void TekrarDenetleyici::manayiSifirla()
{
    kubIstegi_ = tdvIstegi_ = 0;
    kub_.reset();
    kubYok_ = tdvYok_ = false;
    tdvTanim_.clear();
    mana_.clear();
    manaDurumu_ = ManaYukleniyor;
    maddeleri_ = maddeleri(vekil_->ozet(), sozcuk_);
}

void TekrarDenetleyici::cumleyiKur()
{
    const SozlukOzeti& o = vekil_->ozet();
    const Sozcuk s = o.sozcukler.value(sozcuk_);
    const Bakis b = sonBakis(o, sozcuk_);
    if (b.anahtar != bakis_) {
        bakis_ = b.anahtar;
        kaynak_.clear();
        const quint64 nesil = ++kaynakNesli_;
        // Kaynak ("Sözler · s. 312") külliyattan, havuzda (GUI iş parçacığı külliyata dokunmaz).
        if (kulliyat_ && !b.anahtar.isEmpty())
            QtConcurrent::run([k = kulliyat_, b, adlar = vekil_->eklenenKitapAdlari()] { return gecisEtiketi(*k, b, adlar); })
                .then(this, [this, nesil](const QString& etiket) {
                    if (nesil != kaynakNesli_)
                        return;
                    kaynak_ = etiket;
                    kart_.insert(QStringLiteral("kaynak"), kaynak_);
                    bildir();
                });
    }
    const KartCumlesi c = kartCumlesi(b);
    const auto kayit = o.tekrarlar.constFind(sozcuk_);
    kart_ = {{QStringLiteral("sozcuk"), sozcuk_},
             {QStringLiteral("baslik"), bosluk(s.gorunen) ? s.tdvBaslik : s.gorunen},
             {QStringLiteral("once"), c.once},
             {QStringLiteral("kelime"), c.kelime},
             {QStringLiteral("sonra"), c.sonra},
             {QStringLiteral("kaynak"), kaynak_},
             {QStringLiteral("yeni"), kayit == o.tekrarlar.cend() || kayit->ilk == 0}};
}

void TekrarDenetleyici::manayiIste(bool ag)
{
    const SozlukOzeti& o = vekil_->ozet();
    const auto a = o.tekrarAdayi(sozcuk_);
    if (!a)
        return;
    const Sozcuk s = o.sozcukler.value(sozcuk_);
    const QString tdv = tdvMaddesi(s, *a);
    if (!tdv.isEmpty() && tdvTanim_.isEmpty())
        tdvTanim_ = s.tdvTanim.trimmed();
    if (!s.kubbealtiId.isEmpty() && !kub_ && !kubYok_ && (kubIstegi_ == 0 || (ag && !kubAg_))) {
        kubAg_ = ag;
        kubIstegi_ = vekil_->kubbealtiMana(s.kubbealtiId, kartSozu(o, sozcuk_), ag);
    }
    // Kayıtta tanım boş olabilir (tanımsız madde, eski kayıt): maddenin kendisinden (önbellekten ya da sunucudan).
    if (!tdv.isEmpty() && tdvTanim_.isEmpty() && !tdvYok_ && (tdvIstegi_ == 0 || (ag && !tdvAg_))) {
        tdvAg_ = ag;
        tdvIstegi_ = vekil_->tdvMana(tdv, ag);
    }
    manayiKur();
}

void TekrarDenetleyici::manayiKur()
{
    const SozlukOzeti& o = vekil_->ozet();
    const Sozcuk s = o.sozcukler.value(sozcuk_);
    const auto a = o.tekrarAdayi(sozcuk_);
    QList<PencereSatiri> l;
    if (kub_) {
        PencereSatiri p;
        p.tur = PencereSatiri::Tur::Kubbealti;
        p.baslik = bosluk(kub_->baslik) ? s.gorunen : kub_->baslik;
        if (kub_->bicim) {
            p.anlamlar << bicimSatiri(*kub_->bicim);
        } else if (kub_->icinde) {
            p.metin = ICINDE_GECIYOR.arg(p.baslik);
            p.site = QStringLiteral("kubbealti");
            p.maddeId = s.kubbealtiId;
        }
        if (kub_->giris && !bosluk(*kub_->giris))
            p.anlamlar << kub_->giris->trimmed();
        for (qsizetype i = 0; i < kub_->anlamlar.size(); ++i) {
            const KubbealtiAnlam& m = kub_->anlamlar.at(i);
            p.anlamlar << QStringLiteral("%1. ").arg(m.sira > 0 ? m.sira : int(i) + 1) + m.metin;
        }
        l << p;
    }
    if (!tdvTanim_.isEmpty()) {
        PencereSatiri p;
        p.tur = PencereSatiri::Tur::Tdv;
        p.baslik = bosluk(s.tdvBaslik) ? s.gorunen : s.tdvBaslik;
        p.metin = tdvTanim_;
        l << p;
    }
    mana_ = satirHaritalari(l);
    const bool kubEksik = !s.kubbealtiId.isEmpty() && !kub_ && !kubYok_;
    const bool tdvEksik = a && !tdvMaddesi(s, *a).isEmpty() && tdvTanim_.isEmpty() && !tdvYok_;
    // Yalnız önbelleğe bakan isteğin boş dönmesi sonuç değildir: mana gösterilince sunucudan istenir.
    const bool bekliyor = kubIstegi_ != 0 || tdvIstegi_ != 0 || !acik_;
    manaDurumu_ = !kubEksik && !tdvEksik ? (l.isEmpty() ? ManaBulunamadi : ManaHazir)
                  : bekliyor             ? ManaYukleniyor
                  : l.isEmpty()          ? ManaYok
                                         : ManaEksik;
}

void TekrarDenetleyici::kubbealtiGeldi(quint64 istek, CevapTuru tur, const KubbealtiMadde& m)
{
    if (istek == 0 || istek != kubIstegi_)
        return;
    kubIstegi_ = 0;
    if (tur == CevapTuru::Tamam)
        kub_ = m;
    kubYok_ = tur == CevapTuru::Yok;
    manayiKur();
    bildir();
}

void TekrarDenetleyici::tdvGeldi(quint64 istek, CevapTuru tur, const TdvGorunumu& g)
{
    if (istek == 0 || istek != tdvIstegi_)
        return;
    tdvIstegi_ = 0;
    if (tur == CevapTuru::Tamam)
        tdvTanim_ = g.kisa;   // tanımı olmayan maddede ilk bölümü, Lügat penceresindeki gibi
    tdvYok_ = tur != CevapTuru::Ulasilamadi && tdvTanim_.isEmpty();
    manayiKur();
    bildir();
}

void TekrarDenetleyici::goster()
{
    if (durum_ != Soru || !vekil_ || gecen() - kartGeldi_ < CIFT_BASIS_MS)
        return;
    kartGeldi_ = gecen();   // yerine Tekrar sor ve Biliyorum gelir
    acik_ = true;
    durum_ = Cevap;
    manayiIste(true);
    bildir();
}

void TekrarDenetleyici::yenidenDene()
{
    if (durum_ != Cevap || !vekil_)
        return;
    manayiIste(true);
    bildir();
}

bool TekrarDenetleyici::yaz(const QString& sozcuk, Dugme dugme, bool karttan)
{
    if (!vekil_ || !vekil_->kaydediyor())
        return false;
    const auto a = vekil_->ozet().tekrarAdayi(sozcuk);
    if (!a || !maddesiVar(*a) || kapaliMi(*a) != (dugme == YenidenSor))
        return false;
    const auto d = dugme == Biliyorum    ? kelime_tekrar::Dugme::Biliyorum
                   : dugme == Sorma      ? kelime_tekrar::Dugme::Sorma
                   : dugme == YenidenSor ? kelime_tekrar::Dugme::YenidenSor
                                         : kelime_tekrar::Dugme::TekrarSor;
    const QScopedValueRollback kilit(yaziliyor_, true);
    if (!vekil_->tekrarBas(sozcuk, d))
        return false;
    const TekrarKaydi sonra = vekil_->ozet().tekrarlar.value(sozcuk);
    geri_ = Basis{sozcuk, a->kayit.value_or(TekrarKaydi{}), sonra, karttan, acik_};
    basisMetni_ = dugme == Sorma        ? QStringLiteral("Bu kelime artık sorulmayacak")
                  : dugme == YenidenSor ? QStringLiteral("Bu kelime yeniden sorulacak")
                                        : gunMetni(kelime_tekrar::kalanGun(sonra, vekil_->simdi(), yerelDilim()))
                                              + QStringLiteral(" yeniden sorulacak");
    return true;
}

bool TekrarDenetleyici::bas(Dugme dugme)
{
    if (sozcuk_.isEmpty() || (dugme != Sorma && durum_ != Cevap) || gecen() - kartGeldi_ < CIFT_BASIS_MS
        || !yaz(sozcuk_, dugme, true))
        return false;
    kartaGec({});   // tek kart kaldıysa "Tekrar sor" onu baştan sorar
    yenile();
    return true;
}

bool TekrarDenetleyici::sozcugeBas(const QString& sozcuk, Dugme dugme)
{
    if (gecen() - sagaBasildi_ < CIFT_BASIS_MS || !yaz(sozcuk, dugme, false))
        return false;
    sagaBasildi_ = gecen();
    yenile();
    return true;
}

bool TekrarDenetleyici::geriAl()
{
    if (!geri_ || !vekil_ || !vekil_->kaydediyor())
        return false;
    const Basis b = *geri_;
    geri_.reset();
    bool oldu = false;
    {
        const QScopedValueRollback kilit(yaziliyor_, true);
        oldu = vekil_->tekrarGeriAl(b.sozcuk, b.sonra, b.once);
    }
    if (oldu && b.karttan) {
        kartaGec(b.sozcuk);
        acik_ = b.acikti;
        if (acik_)
            manayiIste(true);
    }
    yenile();
    return oldu;
}

QVariantMap TekrarDenetleyici::sozcukBilgisi(const QString& sozcuk) const
{
    const auto a = vekil_ ? vekil_->ozet().tekrarAdayi(sozcuk) : std::nullopt;
    if (!a)
        return {{QStringLiteral("kartVar"), false}, {QStringLiteral("kapali"), false}, {QStringLiteral("metin"), QString()}};
    const bool maddeli = maddesiVar(*a), kapali = maddeli && kapaliMi(*a);
    const QString metin = !maddeli ? QStringLiteral("Sözlükte kendi maddesi yok; kartı sorulmaz")
                          : kapali ? QStringLiteral("Bu kelime sorulmuyor")
                          : !a->kayit || a->kayit->ilk == 0
                              ? QStringLiteral("Yeni kelime")
                              : gunMetni(kelime_tekrar::kalanGun(*a->kayit, vekil_->simdi(), yerelDilim())) + QStringLiteral(" sorulacak");
    return {{QStringLiteral("kartVar"), maddeli && !kapali}, {QStringLiteral("kapali"), kapali}, {QStringLiteral("metin"), metin}};
}

} // namespace kelam
