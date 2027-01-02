#include "arayuz/LugatDenetleyici.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QFuture>
#include <QUuid>
#include <QtConcurrent>

#include <algorithm>
#include <utility>

namespace kelam {

namespace {

const QString SITE_TDV = QStringLiteral("tdv");
const QString SITE_KUBBEALTI = QStringLiteral("kubbealti");

QString turAdi(PencereSatiri::Tur t)
{
    switch (t) {
    case PencereSatiri::Tur::Tdv:
        return QStringLiteral("tdv");
    case PencereSatiri::Tur::HerkulAnlami:
        return QStringLiteral("herkul");
    case PencereSatiri::Tur::Kubbealti:
        return QStringLiteral("kubbealti");
    case PencereSatiri::Tur::EminDegil:
        return QStringLiteral("eminDegil");
    case PencereSatiri::Tur::IlgiliTdv:
        return QStringLiteral("ilgiliTdv");
    case PencereSatiri::Tur::Parca:
        return QStringLiteral("parca");
    case PencereSatiri::Tur::ObekDurumu:
        return QStringLiteral("obekDurumu");
    case PencereSatiri::Tur::ParcalarBasligi:
        return QStringLiteral("parcalarBasligi");
    case PencereSatiri::Tur::SozlukteYok:
        return QStringLiteral("sozlukteYok");
    case PencereSatiri::Tur::BaskaAnlam:
        return QStringLiteral("baskaAnlam");
    case PencereSatiri::Tur::DigerMadde:
        return QStringLiteral("digerMadde");
    case PencereSatiri::Tur::KelimeBasligi:
        return QStringLiteral("kelimeBasligi");
    case PencereSatiri::Tur::Ayrinti:
        return QStringLiteral("ayrinti");
    case PencereSatiri::Tur::Kok:
        return QStringLiteral("kok");
    case PencereSatiri::Tur::Ileti:
        break;
    }
    return QStringLiteral("ileti");
}

// Sonucun sözcük anahtarı (SozlukYazici'nın yazacağı; BakSonucu::kaydedilecek); iki sözlük de boşsa boş.
QString sonucSozcugu(const PencereDurumu& d)
{
    if (d.tur != PencereDurumu::Tur::Sonuc)
        return {};
    const BakSonucu s = d.sonuc.kaydedilecek();
    const QString tdv = s.tdv ? s.tdv->id : QString();
    const QString kub = s.kubbealti ? s.kubbealti->id : QString();
    return tdv.isEmpty() && kub.isEmpty() ? QString() : sozcukAnahtari(tdv, kub);
}

} // namespace

QVariantList satirHaritalari(const QList<PencereSatiri>& satirlar)
{
    QVariantList l;
    for (const PencereSatiri& s : satirlar) {
        QVariantMap m{{QStringLiteral("tur"), turAdi(s.tur)},
                      {QStringLiteral("baslik"), s.baslik},
                      {QStringLiteral("etiket"), satirEtiketi(s)},
                      {QStringLiteral("metin"), s.metin},
                      {QStringLiteral("anlamlar"), s.anlamlar},
                      {QStringLiteral("sayi"), s.sayi}};
        if (!s.ayirt.isEmpty())
            m.insert(QStringLiteral("ayirt"), s.ayirt);
        if (s.tur == PencereSatiri::Tur::Parca) {
            m.insert(QStringLiteral("sira"), s.sira);
            m.insert(QStringLiteral("acilir"), !s.maddeId.isEmpty());
            m.insert(QStringLiteral("emin"), s.emin);
        } else if (!s.maddeId.isEmpty()) {
            m.insert(QStringLiteral("site"), s.site);
            m.insert(QStringLiteral("maddeId"), s.maddeId);
        } else if (s.tur == PencereSatiri::Tur::ObekDurumu) {
            m.insert(QStringLiteral("araniyor"), s.araniyor);
        }
        if (s.buyukBaslik)
            m.insert(QStringLiteral("buyukBaslik"), true);
        if (!s.dipnot.isEmpty())
            m.insert(QStringLiteral("dipnot"), s.dipnot);
        if (!s.yonlendirme.isEmpty())
            m.insert(QStringLiteral("yonlendirme"), s.yonlendirme);
        l << m;
    }
    return l;
}

LugatDenetleyici::LugatDenetleyici(QObject* ebeveyn) : LugatDenetleyici(SozlukVekili::ornek(), ortakKulliyat(), ebeveyn)
{
}

LugatDenetleyici::LugatDenetleyici(SozlukVekili* vekil, std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QObject(ebeveyn), vekil_(vekil), kulliyat_(std::move(kulliyat))
{
    Q_ASSERT(vekil);
    connect(vekil, &SozlukVekili::bakildi, this, &LugatDenetleyici::bakildi);
    connect(vekil, &SozlukVekili::ifadeGeldi, this, &LugatDenetleyici::ifadeGeldi);
    connect(vekil, &SozlukVekili::koklerGeldi, this, &LugatDenetleyici::koklerGeldi);
    // Görev 9 düzeltme 3 (m1): bakış taslağının yazım sonucu.
    connect(vekil, &SozlukVekili::taslakNotuBitti, this, [this](const QString& taslak, bool yazildi) {
        const auto it = taslakYazimlari_.constFind(taslak);
        if (it == taslakYazimlari_.cend())
            return;
        const TaslakYazimi t = it.value();
        taslakYazimlari_.erase(it);
        emit aramaTaslagiBitti(t.kelime, t.sozcuk, t.metin, yazildi, false);
    });
    // m3: başka hesaba bağlanılıp önceki hesabın verisi silindi: süren bakışların taslakları (önceki hesapta yazıldı) yeni
    // hesaba yazılmaz; düşer (yerel deposu da silindi).
    connect(VeriVekili::ornek(), &VeriVekili::kelimeTaslaklariGeldi, this, [this](const QString&, bool silindi) {
        if (!silindi)
            return;
        for (Istek& i : bekleyen_)
            i.taslak.clear();
        taslakYazimlari_.clear();
    });
    connect(vekil, &SozlukVekili::ozetDegisti, this, [this] {
        if (acik_)
            ozettenYenile();
    });
    connect(Ayarlar::ornek(), &Ayarlar::degisti, this, [this] {   // "Bakılan kelimelerin altını çiz"
        if (acik_)
            ozettenYenile();
    });
    sozlukKapali_ = vekil->agKapali();
    connect(vekil, &SozlukVekili::agDurumuDegisti, this, [this] {
        const bool kapali = vekil_ && vekil_->agKapali();
        if (kapali == sozlukKapali_)
            return;
        const Gorunum onceki = gorunum();
        const QString oncekiNot = notMetni_;
        sozlukKapali_ = kapali;
        if (acik_)
            satirlariKur();
        emit sozlukKapaliDegisti();
        bildir(onceki, oncekiNot);
    });
}

LugatDenetleyici::~LugatDenetleyici()
{
    if (okuyucu_)
        okuyucu_->seciliTemizle();
}

QString LugatDenetleyici::durum() const
{
    if (!acik_)
        return {};
    if (obek_ == Obek::Uzun)
        return QStringLiteral("uzun");
    if (obek_ == Obek::Parcalar) {
        bool ulasilamadi = arama_ == ObekAramasi::Sorulamadi;
        for (const ObekParcasi& p : parcalar_) {
            if (p.durum.tur == PencereDurumu::Tur::Yukleniyor || (p.durum.tur == PencereDurumu::Tur::Sonuc && p.durum.sonuc.ustteMaddeVar()))
                return QStringLiteral("parcalar");
            ulasilamadi |= p.durum.tur == PencereDurumu::Tur::Ulasilamadi;
        }
        if (arama_ == ObekAramasi::AnlamiBaska)
            return QStringLiteral("parcalar");
        if (!ulasilamadi)
            return QStringLiteral("bulunamadi");
        return sozlukKapali_ ? QStringLiteral("kapali") : QStringLiteral("ulasilamadi");
    }
    switch (pencere_.tur) {
    case PencereDurumu::Tur::Yukleniyor:
        return QStringLiteral("araniyor");
    case PencereDurumu::Tur::Sonuc:   // yalnız tamlamanın öbür kelimesi bulunduysa basılan kelime yoktur
        return pencere_.sonuc.ustteMaddeVar() ? QStringLiteral("sonuc") : QStringLiteral("bulunamadi");
    case PencereDurumu::Tur::Bulunamadi:
        return QStringLiteral("bulunamadi");
    case PencereDurumu::Tur::Ulasilamadi:
        break;
    }
    return sozlukKapali_ ? QStringLiteral("kapali") : QStringLiteral("ulasilamadi");
}

QString LugatDenetleyici::baslik() const
{
    const QString ust = pencere_.tur == PencereDurumu::Tur::Sonuc ? ustBaslik(pencere_.sonuc) : QString();
    return ust.isEmpty() || ust == pencere_.sonuc.kelime ? kelime_ : ust;
}

bool LugatDenetleyici::sozlukKapali() const
{
    return sozlukKapali_;
}

void LugatDenetleyici::sozluguAc()
{
    if (!vekil_)
        return;
    vekil_->sozluguAc();   // agDurumuDegisti → sozlukKapali_ false
    yenidenBak();
}

void LugatDenetleyici::yenidenBak()
{
    if (acik_ && !dokunus_.isEmpty())
        ac(okuyucu_, QVariantMap(dokunus_));
}

void LugatDenetleyici::ac(OkuyucuDenetleyici* okuyucu, const QVariantMap& dokunus)
{
    const QString kelime = dokunus.value(QStringLiteral("kelime")).toString();
    if (kelime.trimmed().isEmpty() || !vekil_)
        return;
    const int bolum = dokunus.value(QStringLiteral("bolum")).toInt();
    const int bas = dokunus.value(QStringLiteral("bas")).toInt();
    const int son = dokunus.value(QStringLiteral("son")).toInt();

    // Seçili işaret yeni kelimeye geçer (okuyucu değiştiyse eskisininki kalkar).
    if (okuyucu_ && okuyucu_ != okuyucu)
        okuyucu_->seciliTemizle();
    okuyucu_ = okuyucu;
    if (okuyucu) {
        okuyucu->seciliAyarla(bolum, bas, son);
        okuyucu->sozlugeBakildi();
    }

    const Istek istek = istekKur(dokunus, okuyucu ? okuyucu->kitap() : QString());

    const Gorunum onceki = gorunum();
    const QString oncekiNot = notMetni_;
    notHedefi_.reset();
    dokunus_ = dokunus;
    kitap_ = istek.yer ? istek.yer->kitapId : QString();
    acik_ = true;
    kelime_ = kelime;
    // Herkul anlamı yalnız Risale'de (Android HerkulBookReader).
    herkul_ = okuyucu && okuyucu->koleksiyon() == QLatin1String("risale")
        ? dokunus.value(QStringLiteral("anlam")).toString()
        : QString();
    pencere_ = PencereDurumu{};   // Yukleniyor
    kokleriBirak();
    obegiBirak();
    const SecimTuru tur = secimTuru(kelime);
    obek_ = tur == SecimTuru::Tek ? Obek::Yok : tur == SecimTuru::Obek ? Obek::Araniyor : Obek::Uzun;
    kok_.clear();
    sozcuk_.clear();
    notMetni_.clear();
    notAnahtari_.clear();
    satirlariKur();
    rengiOku();
    const bool yerVardi = !yerler_.isEmpty();
    yerler_.clear();
    yerAnahtarlari_.clear();
    ++yerNesli_;   // süren hazırlık yazılmaz

    istek_ = 0;
    if (obek_ != Obek::Uzun)
        istek_ = bakisIste(istek);
    if (obek_ == Obek::Araniyor)
        parcalariIste(istek.bak);
    bildir(onceki, oncekiNot);
    if (yerVardi)
        emit yerlerDegisti();
}

void LugatDenetleyici::kapat()
{
    if (okuyucu_)
        okuyucu_->seciliTemizle();
    // Kapatılmış paneli geç gelen cevap açmaz; o cevabın bakışı (ve taslağı) yine kaydedilir (bekleyen_ durur).
    istek_ = 0;
    notHedefi_.reset();
    dokunus_.clear();
    kitap_.clear();
    const bool yerVardi = !yerler_.isEmpty();
    yerler_.clear();
    yerAnahtarlari_.clear();
    ++yerNesli_;
    if (!acik_ && !yerVardi)
        return;
    const Gorunum onceki = gorunum();
    const QString oncekiNot = notMetni_;
    acik_ = false;
    kokleriBirak();
    obegiBirak();
    kelime_.clear();
    kok_.clear();
    herkul_.clear();
    sozcuk_.clear();
    renk_.clear();
    notMetni_.clear();
    notAnahtari_.clear();
    pencere_ = PencereDurumu{};
    satirlar_.clear();
    bildir(onceki, oncekiNot);
    if (yerVardi)
        emit yerlerDegisti();
}

LugatDenetleyici::Istek LugatDenetleyici::istekKur(const QVariantMap& dokunus, const QString& kitap)
{
    Istek istek;
    istek.kelime = dokunus.value(QStringLiteral("kelime")).toString();
    const QString baglam = dokunus.value(QStringLiteral("baglam")).toString();
    istek.bak = bakIstegi(baglam.isEmpty() ? istek.kelime : baglam, dokunus.value(QStringLiteral("baglamOfseti")).toInt(), istek.kelime);
    if (!kitap.isEmpty()) {
        BakisYeri yer;
        yer.kitapId = kitap;
        yer.bolum = dokunus.value(QStringLiteral("bolum")).toInt();
        yer.konum = dokunus.value(QStringLiteral("bas")).toInt();
        const QString konumJson = dokunus.value(QStringLiteral("konumJson")).toString();
        if (!konumJson.isEmpty())
            yer.locatorJson = konumJson;
        yer.cevreMetin = dokunus.value(QStringLiteral("baglam")).toString();
        istek.yer = yer;
    }
    return istek;
}

QVariantMap LugatDenetleyici::aramaBilgisi() const
{
    if (!acik_ || dokunus_.isEmpty())
        return {};
    QVariantMap b;
    for (const char* a : {"kelime", "bolum", "bas", "son", "baglam", "baglamOfseti", "konumJson"})
        b.insert(QLatin1String(a), dokunus_.value(QLatin1String(a)));
    b.insert(QStringLiteral("kitap"), kitap_);
    return b;
}

void LugatDenetleyici::taslakIcinBak(const QVariantMap& bilgi, const QString& taslak)
{
    const QString kelime = bilgi.value(QStringLiteral("kelime")).toString();
    const QString temiz = taslak.trimmed();
    if (kelime.trimmed().isEmpty() || temiz.isEmpty() || !vekil_)
        return;
    Istek istek = istekKur(bilgi, bilgi.value(QStringLiteral("kitap")).toString());
    istek.taslak = temiz;
    bakisIste(istek);
}

quint64 LugatDenetleyici::bakisIste(const Istek& istek)
{
    const quint64 kimlik =
        secimTuru(istek.kelime) == SecimTuru::Obek ? vekil_->ifade(istek.bak) : vekil_->bak(istek.bak, false);
    bekleyen_.insert(kimlik, istek);
    return kimlik;
}

void LugatDenetleyici::obegiBirak()
{
    obek_ = Obek::Yok;
    parcalar_.clear();
    parcaIstekleri_.clear();
    parcaYedekleri_.clear();
    arama_ = ObekAramasi::Sorulamadi;
    eskiUc_ = false;
    baskaAnlam_ = {};
}

void LugatDenetleyici::ifadeGeldi(quint64 istek, CevapTuru tur, const IfadeSonucu& s)
{
    if (!bekleyen_.contains(istek))
        return;   // başka bir çağıranın isteği
    if (tur != CevapTuru::Tamam) {
        butunObegeBak(istek, tur);
    } else if (s.madde.tdv || s.madde.kubbealti) {
        PencereDurumu d;   // öbeğin kendi maddesi: tek kelimenin sonucu gibi (kayıt, not alanı, sayılar)
        d.tur = PencereDurumu::Tur::Sonuc;
        d.sonuc = s.madde;
        bakildi(istek, d);
    } else if (s.durum == IfadeSonucu::Durum::Madde) {
        maddesizObek(istek, ObekAramasi::AnlamiBaska, true, s.madde);
    } else {
        maddesizObek(istek, ObekAramasi::Bulunamadi, s.durum == IfadeSonucu::Durum::Yok);
    }
}

void LugatDenetleyici::butunObegeBak(quint64 istek, CevapTuru tur)
{
    Istek bilgi = bekleyen_.take(istek);
    bilgi.ifadeCevabi = tur;
    const quint64 yeni = vekil_->bak(bilgi.bak, false, tur == CevapTuru::Ulasilamadi);
    bekleyen_.insert(yeni, bilgi);
    if (istek == istek_)
        istek_ = yeni;
    if (notHedefi_ && notHedefi_->istek == istek)
        notHedefi_->istek = yeni;
}

void LugatDenetleyici::maddesizObek(quint64 istek, ObekAramasi arama, bool kesin, const BakSonucu& baska)
{
    const Istek bilgi = bekleyen_.take(istek);
    if (!bilgi.taslak.isEmpty())   // öbeğin sözcüğü yok: not yazılamaz, çağırana geri verilir
        emit aramaTaslagiBitti(bilgi.kelime, QString(), bilgi.taslak, false, kesin);
    if (istek != istek_ || !acik_)
        return;
    const Gorunum onceki = gorunum();
    const QString oncekiNot = notMetni_;
    obek_ = Obek::Parcalar;
    arama_ = arama;
    eskiUc_ = bilgi.ifadeCevabi.has_value();
    baskaAnlam_ = baska;
    parcaYedekleri_ = baska.kelimeMaddeleri;
    dusenleriYedekle();
    sozcuk_ = obeginNotluSozcugu();
    notuOku();
    satirlariKur();
    bildir(onceki, oncekiNot);
}

void LugatDenetleyici::parcalariIste(const BakIstegi& secim)
{
    arama_ = ObekAramasi::Araniyor;
    for (const BakIstegi& b : parcaIstekleri(secim)) {
        parcalar_ << ObekParcasi{b.kelime, PencereDurumu{}};
        parcaIstekleri_ << vekil_->bak(b, true);
    }
    satirlariKur();
}

void LugatDenetleyici::parcaGeldi(qsizetype i, const PencereDurumu& d)
{
    const Gorunum onceki = gorunum();
    parcaIstekleri_[i] = 0;
    parcalar_[i].durum = d;
    dusenleriYedekle();
    satirlariKur();
    bildir(onceki, notMetni_);
}

void LugatDenetleyici::dusenleriYedekle()
{
    for (ObekParcasi& p : parcalar_)
        for (const KelimeMaddesi& m : std::as_const(parcaYedekleri_))
            if (p.durum.tur == PencereDurumu::Tur::Ulasilamadi && m.soz == p.kelime) {
                p.durum.tur = PencereDurumu::Tur::Sonuc;
                p.durum.sonuc = {};
                p.durum.sonuc.kelime = m.soz;
                p.durum.sonuc.tdv = m.tdv;
                p.durum.sonuc.kubbealti = m.kubbealti;
            }
}

void LugatDenetleyici::bakildi(quint64 istek, const PencereDurumu& gelen)
{
    PencereDurumu d = gelen;
    if (const qsizetype i = parcaIstekleri_.indexOf(istek); istek != 0 && i >= 0) {
        parcaGeldi(i, d);
        return;
    }
    const auto it = bekleyen_.constFind(istek);
    if (it == bekleyen_.cend())
        return;   // başka bir çağıranın (büyük pencere, TDV metnindeki kelime) bakışı
    // Eski yoldan aranan öbek: yalnız başlığı bütün öbek olan madde onundur; öbür sözlüğünki (ehl-i sünnet → EHLÎ) atılır.
    if (it->ifadeCevabi) {
        const auto ayikla = [&](auto& m) {
            if (m && !baslikObeginMi(m->baslik, it->kelime))
                m.reset();
        };
        ayikla(d.sonuc.tdv);
        ayikla(d.sonuc.kubbealti);
        d.sonuc.kelimeMaddeleri.clear();
        if (d.tur != PencereDurumu::Tur::Sonuc || !(d.sonuc.tdv || d.sonuc.kubbealti)) {
            const bool ulasilamadi = *it->ifadeCevabi == CevapTuru::Ulasilamadi || d.tur == PencereDurumu::Tur::Ulasilamadi;
            maddesizObek(istek, ulasilamadi ? ObekAramasi::Sorulamadi : ObekAramasi::Bulunamadi, false);
            return;
        }
    }
    const Istek bilgi = it.value();
    bekleyen_.erase(it);
    // Eski bakış da kaydedilir (Android: önbelleğe ve geçmişe yine yazılır). Kayıt iyimser: özet hemen değişir. Kaydetmeyen
    // kipte (§5.5) denenmez: veri kapısı yazmaz, iyimser kayıt bir an görünüp düşerdi.
    // Aranırken yazılan taslak, sözcük yazıldıktan sonra YENİ not olarak (var olan notlara dokunmaz). Yazılamazsa
    // (kaydetmeyen kip, sonuç yok) yitmesin diye aramaTaslagiBitti ile geri verilir (Görev 9 düzeltme 2, I1).
    const bool kaydediyor = vekil_ && vekil_->kaydediyor();
    const QString sozcuk = sonucSozcugu(d);
    if (!sozcuk.isEmpty() && kaydediyor)   // üstte madde yoksa (yalnız tamlamanın öbür kelimesi bulundu) kaydedilecek de yoktur
        vekil_->bakisKaydet(d.sonuc.kaydedilecek(), bilgi.kelime, bilgi.yer);
    if (!bilgi.taslak.isEmpty()) {
        // Düzeltme 3 (m1): yazım denendiyse "yazıldı" ancak veri iş parçacığının sonucu gelince söylenir (taslakNotuBitti).
        const QString taslak = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (kaydediyor && !sozcuk.isEmpty() && !vekil_->taslakNotuYaz(sozcuk, QString(), bilgi.taslak, taslak).isEmpty())
            taslakYazimlari_.insert(taslak, TaslakYazimi{bilgi.kelime, sozcuk, bilgi.taslak});
        else
            emit aramaTaslagiBitti(bilgi.kelime, sozcuk, bilgi.taslak, false,
                                  d.tur == PencereDurumu::Tur::Bulunamadi || (d.tur == PencereDurumu::Tur::Sonuc && sozcuk.isEmpty()));
    }
    if (istek != istek_ || !acik_)
        return;
    const Gorunum onceki = gorunum();
    const QString oncekiNot = notMetni_;
    pencere_ = d;
    const auto uygun = [](const auto& m) { return m && m->uyum == AnlamUyumu::Uygun; };
    if ((d.sonuc.baskaTdv || d.sonuc.baskaKubbealti) && !uygun(d.sonuc.tdv) && !uygun(d.sonuc.kubbealti)) {
        obek_ = Obek::Yok;   // cümleye uyduğu bilinen madde yok: parçalar kalır, kelimeler onlarda zaten var
        parcaYedekleri_ = std::exchange(pencere_.sonuc.kelimeMaddeleri, {});
        dusenleriYedekle();
    } else {
        obegiBirak();   // aranırken gösterilen parçalar gider
    }
    eskiUc_ = bilgi.ifadeCevabi.has_value();
    if (d.tur == PencereDurumu::Tur::Sonuc && secimTuru(kelime_) == SecimTuru::Tek)
        if (const std::optional<QString> kub = kokuSorulan(d.sonuc))
            kokIstegi_ = vekil_->kokler(*kub);
    if (d.tur == PencereDurumu::Tur::Sonuc)
        ozettenOku();
    else
        satirlariKur();
    bildir(onceki, oncekiNot);
}

void LugatDenetleyici::kokleriBirak()
{
    kokIstegi_ = 0;
    kokMaddeleri_.clear();
}

void LugatDenetleyici::koklerGeldi(quint64 istek, const QList<KokMaddesi>& kokler)
{
    if (istek == 0 || istek != kokIstegi_ || !acik_)
        return;
    const Gorunum onceki = gorunum();
    kokIstegi_ = 0;
    kokMaddeleri_ = kokler;
    satirlariKur();
    bildir(onceki, notMetni_);
}

void LugatDenetleyici::kokMaddesiAc(const QString& maddeId)
{
    if (std::any_of(kokMaddeleri_.cbegin(), kokMaddeleri_.cend(), [&](const KokMaddesi& k) { return k.id == maddeId; }))
        emit maddeAcIstendi(SITE_KUBBEALTI, maddeId);
}

void LugatDenetleyici::ozettenYenile()
{
    const Gorunum onceki = gorunum();
    const QString oncekiNot = notMetni_;
    if (pencere_.tur == PencereDurumu::Tur::Sonuc) {
        ozettenOku();
    } else if (obek_ == Obek::Parcalar) {
        sozcuk_ = obeginNotluSozcugu();
        notuOku();
    }
    rengiOku();
    bildir(onceki, oncekiNot);
}

void LugatDenetleyici::rengiOku()
{
    renk_.clear();
    if (!acik_ || !vekil_ || !Ayarlar::ornek()->boyama())
        return;
    const KelimeRengi r = vekil_->ozet().renkDurumu(kelime_);
    if (r != KelimeRengi::Yok)
        renk_ = r == KelimeRengi::Boyali ? QStringLiteral("boyali") : QStringLiteral("kaldirilmis");
}

void LugatDenetleyici::rengiDegistir()
{
    if (!acik_ || renk_.isEmpty() || !vekil_ || !vekil_->kaydediyor())
        return;
    renk_ == QLatin1String("boyali") ? vekil_->rengiKaldir(kelime_) : vekil_->rengiGeriGetir(kelime_);   // ozetDegisti → rengiOku
}

void LugatDenetleyici::ozettenOku()
{
    if (!vekil_)
        return;
    const SozlukOzeti& ozet = vekil_->ozet();
    const QString anahtar = sonucSozcugu(pencere_);
    const std::optional<Sozcuk> sozcuk = ozet.sozcukler.contains(anahtar)
        ? std::optional<Sozcuk>(ozet.sozcukler.value(anahtar))
        : sozcukGuncelle(std::nullopt, pencere_.sonuc.kaydedilecek(), 0);
    sozcuk_ = ozet.sozcukler.contains(anahtar) ? anahtar : QString();
    kok_ = sozcuk && baslik() == kelime_ ? kokYazisi(sozcuk->gorunen, kelime_) : QString();

    if (ozet.notlar.value(sozcuk_).isEmpty()) {   // eski sürümde yazılmış not başka maddede: yitmiş görünmesin
        QString notlu = obeginNotluSozcugu();
        if (notlu.isEmpty())
            notlu = eskiKimliginNotluSozcugu();
        if (!notlu.isEmpty())
            sozcuk_ = notlu;
    }
    notuOku();
    satirlariKur();

    const QList<Bakis> bakislar = sozcuk_.isEmpty() ? QList<Bakis>() : ozet.bakislar.value(sozcuk_).mid(0, YER_SINIRI);
    yerleriHazirla(bakislar);
}

void LugatDenetleyici::notuOku()
{
    const QList<SozcukNotu> notlar = vekil_ && !sozcuk_.isEmpty() ? vekil_->ozet().notlar.value(sozcuk_) : QList<SozcukNotu>();
    notAnahtari_ = notlar.isEmpty() ? QString() : notlar.first().anahtar;
    notMetni_ = notlar.isEmpty() ? QString() : notlar.first().metin;
}

QString LugatDenetleyici::eskiKimliginNotluSozcugu() const
{
    const BakSonucu s = pencere_.sonuc.kaydedilecek();
    if (!vekil_ || !s.tdv)
        return {};
    const SozlukOzeti& ozet = vekil_->ozet();
    const auto& ust = pencere_.sonuc;
    const bool yalnizTdv = !s.kubbealti && ust.kubbealti && ust.tdv && ust.tdv->id == s.tdv->id;
    const QString kub = yalnizTdv ? ust.kubbealti->id : s.kubbealti ? s.kubbealti->id : QString();
    QStringList eskiler;
    if (yalnizTdv)
        eskiler << sozcukAnahtari(s.tdv->id, kub);
    if (s.tdv->yonlendirdigi)
        eskiler << sozcukAnahtari(s.tdv->yonlendirdigi->id, kub);
    const QString katli = katliAnahtar(ifadeDuzelt(kelime_));
    for (const QString& e : std::as_const(eskiler)) {
        const QList<Bakis> bakislar = ozet.bakislar.value(e);
        if (ozet.sozcukler.contains(e) && !ozet.notlar.value(e).isEmpty()
            && std::any_of(bakislar.cbegin(), bakislar.cend(), [&](const Bakis& b) { return b.katliYazilis == katli; }))
            return e;
    }
    return {};
}

QString LugatDenetleyici::obeginNotluSozcugu() const
{
    if (!vekil_ || secimTuru(kelime_) != SecimTuru::Obek)
        return {};
    const SozlukOzeti& ozet = vekil_->ozet();
    const QString katli = katliAnahtar(ifadeDuzelt(kelime_));
    QString bulunan;
    qint64 tarih = 0;
    for (auto it = ozet.notlar.cbegin(); it != ozet.notlar.cend(); ++it) {
        if (it.value().isEmpty() || !ozet.sozcukler.contains(it.key()))
            continue;
        for (const Bakis& b : ozet.bakislar.value(it.key()))
            if (b.katliYazilis == katli && (bulunan.isEmpty() || b.tarih > tarih)) {
                bulunan = it.key();
                tarih = b.tarih;
            }
    }
    return bulunan;
}

void LugatDenetleyici::satirlariKur()
{
    const auto sayi = [this](const QString& site, const auto& madde) {
        return vekil_ && madde ? vekil_->acilisSayisi(site, madde->id) : 0;
    };
    QList<std::pair<int, int>> kelimeSayilari;
    for (const KelimeMaddesi& m : pencere_.sonuc.kelimeMaddeleri)
        kelimeSayilari << std::pair(sayi(SITE_TDV, m.tdv), sayi(SITE_KUBBEALTI, m.kubbealti));
    const QString simdi = durum();
    QList<PencereSatiri> satirlar;
    const bool kapali = simdi == QLatin1String("kapali");
    if (obek_ != Obek::Yok)
        satirlar = obekSatirlari(parcalar_, herkul_, arama_,
                                 obek_ == Obek::Uzun                               ? SECIM_UZUN
                                 : kapali || simdi == QLatin1String("ulasilamadi") ? ULASILAMADI
                                                                                   : BULUNAMADI,
                                 baskaAnlam_, eskiUc_ ? kelime_ : QString());
    else {
        satirlar = pencereSatirlari(pencere_, herkul_, false, sayi(SITE_TDV, pencere_.sonuc.tdv), sayi(SITE_KUBBEALTI, pencere_.sonuc.kubbealti),
                                    secimTuru(kelime_) == SecimTuru::Obek, kelimeSayilari);
        satirlar += kokSatirlari(kokMaddeleri_, pencere_.sonuc, satirlar);
    }
    if (obek_ == Obek::Yok && !parcalar_.isEmpty()) {   // cümleye uyduğu bilinen madde yok: "anlamı farklı"nın üstünde parçalar
        const auto baska = std::find_if(satirlar.cbegin(), satirlar.cend(),
                                        [](const PencereSatiri& s) { return s.tur == PencereSatiri::Tur::BaskaAnlam; });
        satirlar = satirlar.first(baska - satirlar.cbegin())
                   + obekSatirlari(parcalar_, {}, ObekAramasi::AnlamiBaska, {}, pencere_.sonuc);
    }
    if (kapali)   // "kapali": genel ileti yerine panelin satırı
        satirlar.removeIf([](const PencereSatiri& s) { return s.tur == PencereSatiri::Tur::Ileti; });
    if (eskiUc_)   // öbek o sözlükte aranmadı: "yok" denmez
        satirlar.removeIf([](const PencereSatiri& s) { return s.tur == PencereSatiri::Tur::SozlukteYok; });
    satirlar_ = satirHaritalari(satirlar);
    tdvMaddeleri_ = gorunenTdvMaddeleri(pencere_, satirlar);
}

void LugatDenetleyici::yerleriHazirla(const QList<Bakis>& bakislar)
{
    QStringList anahtarlar;
    for (const Bakis& b : bakislar)
        anahtarlar << b.anahtar;
    if (anahtarlar == yerAnahtarlari_)
        return;   // aynı bakışlar: gösterilen (ya da hazırlanan) satırlar geçerli
    yerAnahtarlari_ = anahtarlar;
    const quint64 nesil = ++yerNesli_;
    if (bakislar.isEmpty()) {
        if (!yerler_.isEmpty()) {
            yerler_.clear();
            emit yerlerDegisti();
        }
        return;
    }
    // Etiketler külliyattan (kitap bilgisi, bölüm): havuzda; GUI iş parçacığı külliyata dokunmaz.
    const QHash<QString, QString> adlar = vekil_ ? vekil_->eklenenKitapAdlari() : QHash<QString, QString>{};
    QtConcurrent::run([k = kulliyat_, bakislar, adlar] {
        QVariantList l;
        for (const Bakis& b : bakislar) {
            const GecisYeri y = gecisYeri(*k, b, adlar);
            l << QVariantMap{{QStringLiteral("etiket"), y.etiket},
                             {QStringLiteral("alinti"), y.alinti},
                             {QStringLiteral("kitap"), b.kitapId},
                             {QStringLiteral("bolum"), b.bolum},
                             {QStringLiteral("konum"), b.konum},
                             {QStringLiteral("uzunluk"), y.uzunluk},
                             {QStringLiteral("acilir"), y.acilir}};
        }
        return l;
    }).then(this, [this, nesil](const QVariantList& l) {
        if (nesil != yerNesli_)
            return;   // bu arada başka kelime açıldı ya da bakışlar değişti
        yerler_ = l;
        emit yerlerDegisti();
    });
}

void LugatDenetleyici::maddeAc(const QString& tur)
{
    if (pencere_.tur != PencereDurumu::Tur::Sonuc)
        return;
    const std::optional<TdvOzet>& tdv = pencere_.sonuc.tdv;
    const std::optional<KubbealtiOzet>& kub = pencere_.sonuc.kubbealti;
    if (tur == QLatin1String("tdv") && tdv && tdv->tur == TdvTur::Dogrudan && !tdv->id.isEmpty())
        emit maddeAcIstendi(SITE_TDV, tdv->id);
    else if (tur == QLatin1String("ilgiliTdv") && tdv && tdv->tur == TdvTur::Ilgili && !tdv->id.isEmpty())
        emit maddeAcIstendi(SITE_TDV, tdv->id);
    else if (tur == QLatin1String("kubbealti") && kub && !kub->id.isEmpty())
        emit maddeAcIstendi(SITE_KUBBEALTI, kub->id);
}

void LugatDenetleyici::digerMaddeAc(const QString& site, const QString& id)
{
    const BakSonucu& s = obek_ == Obek::Parcalar ? baskaAnlam_ : pencere_.sonuc;
    const auto ayrintisi = [&](const std::optional<TdvOzet>& t) { return site == SITE_TDV && t && t->yonlendirdigi && t->yonlendirdigi->id == id; };
    if (ayrintisi(s.tdv)
        || std::any_of(s.kelimeMaddeleri.cbegin(), s.kelimeMaddeleri.cend(),
                    [&](const KelimeMaddesi& m) {
                        return ayrintisi(m.tdv) || (site == SITE_TDV && m.tdv && m.tdv->id == id) || (site == SITE_KUBBEALTI && m.kubbealti && m.kubbealti->id == id);
                    })
        || (site == SITE_TDV && s.baskaTdv && s.baskaTdv->id == id)
        || (site == SITE_KUBBEALTI && s.baskaKubbealti && s.baskaKubbealti->id == id)
        || std::any_of(s.digerleri.cbegin(), s.digerleri.cend(), [&](const DigerMadde& m) { return m.site == site && m.id == id; }))
        emit maddeAcIstendi(site, id);
}

void LugatDenetleyici::parcaAc(int sira)
{
    if (sira < 0 || sira >= parcalar_.size())
        return;
    for (const PencereSatiri& s : obekSatirlari({parcalar_.at(sira)}, {}, ObekAramasi::Sorulamadi, {}))
        if (s.tur == PencereSatiri::Tur::Parca && !s.maddeId.isEmpty())
            emit maddeAcIstendi(s.site, s.maddeId);
}

void LugatDenetleyici::notDuzenlemeBasladi()
{
    if (!acik_)
        return;
    notHedefi_ = NotHedefi{istek_, sozcuk_, notAnahtari_, notMetni_};
}

void LugatDenetleyici::notYaz(const QString& metin)
{
    if (!acik_)
        return;
    // Odak alındığındaki hedef (yoksa şimdiki: odaksız çağrı, ör. panel kapanırken).
    const NotHedefi hedef = std::exchange(notHedefi_, std::nullopt)
                                .value_or(NotHedefi{istek_, sozcuk_, notAnahtari_, notMetni_});
    if (hedef.sozcuk.isEmpty()) {
        // Odak aranırken alındı. Bakış hâlâ sürüyorsa bu bakışın taslağı (boş metin taslağı siler; hiçbir notu
        // silmez).
        const auto it = bekleyen_.find(hedef.istek);
        if (it != bekleyen_.end()) {
            it->taslak = metin.trimmed();
            return;
        }
        // Sonuç düzenleme sürerken geldi: kullanıcı not görmeden yazdı → yeni not (var olana dokunmaz).
        if (hedef.istek == istek_ && !sozcuk_.isEmpty())
            notuYaz(metin, NotHedefi{istek_, sozcuk_, QString(), QString()});
        return;
    }
    notuYaz(metin, hedef);
}

void LugatDenetleyici::notuYaz(const QString& metin, const NotHedefi& hedef)
{
    if (!vekil_ || hedef.sozcuk.isEmpty())
        return;
    const QString temiz = metin.trimmed();
    // Genel denetim I-3 (Görev 9 K1): odak alındığından beri not arada (başka cihazda, Anytype'ta) değiştiyse yazılan metin
    // onun üstüne yazılmaz, yeni not olur; boşaltmak onu silmez. Not o arada silindiyse de metin yeni nottur.
    bool degisti = false;
    if (!hedef.anahtar.isEmpty()) {
        const QVariantMap bugun = vekil_->notBilgisi(hedef.anahtar);
        degisti = bugun.isEmpty() || bugun.value(QStringLiteral("metin")).toString() != hedef.metin;
    }
    if (temiz.isEmpty()) {
        if (!hedef.anahtar.isEmpty() && !degisti)
            vekil_->notSil(hedef.anahtar);   // özet değişir: notMetni/notAnahtari özetten yenilenir
        return;
    }
    if (temiz == hedef.metin)
        return;
    vekil_->notKaydet(hedef.sozcuk, degisti ? QString() : hedef.anahtar, temiz);
}

void LugatDenetleyici::bildir(const Gorunum& onceki, const QString& oncekiNot)
{
    if (okuyucu_)
        okuyucu_->sozlukMaddeleriAyarla(acik_ ? tdvMaddeleri_ : QList<TdvMaddesi>());
    if (!(gorunum() == onceki))
        emit degisti();
    if (notMetni_ != oncekiNot)
        emit notDegisti();
}

void LugatDenetleyici::yereGit(int satir)
{
    if (satir < 0 || satir >= yerler_.size())
        return;
    const QVariantMap y = yerler_.at(satir).toMap();
    if (!y.value(QStringLiteral("acilir")).toBool())
        return;   // kitap bu bilgisayarda yok: açılamayan okuma ekranı açılmaz
    emit konumaGitIstendi(y.value(QStringLiteral("kitap")).toString(), y.value(QStringLiteral("bolum")).toInt(),
                          y.value(QStringLiteral("konum")).toInt(), y.value(QStringLiteral("uzunluk")).toInt());
}

} // namespace kelam
