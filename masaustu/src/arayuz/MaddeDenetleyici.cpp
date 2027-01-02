#include "arayuz/MaddeDenetleyici.h"

#include "arayuz/LugatDenetleyici.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/SureIzleyici.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/sozluk/PencereSunumu.h"

#include <algorithm>

namespace kelam {

namespace {

const QString SITE_TDV = QStringLiteral("tdv");
const QString SITE_KUBBEALTI = QStringLiteral("kubbealti");
const QString YUKLENIYOR = QStringLiteral("yukleniyor");
const QString HAZIR = QStringLiteral("hazir");
const QString YOK = QStringLiteral("yok");
const QString HATA = QStringLiteral("hata");

QString ogeTuru(TdvOgesi::Tur t)
{
    switch (t) {
    case TdvOgesi::Tur::Tanim:
        return QStringLiteral("tanim");
    case TdvOgesi::Tur::BolumBasligi:
        return QStringLiteral("bolumBasligi");
    case TdvOgesi::Tur::Muellif:
        return QStringLiteral("muellif");
    case TdvOgesi::Tur::Paragraf:
        return QStringLiteral("paragraf");
    case TdvOgesi::Tur::BibliyografyaBasligi:
        return QStringLiteral("bibliyografyaBasligi");
    case TdvOgesi::Tur::Bibliyografya:
        return QStringLiteral("bibliyografya");
    case TdvOgesi::Tur::Kunye:
        break;
    }
    return QStringLiteral("kunye");
}

QVariantMap oge(const QString& tur, const QString& metin, const QString& duz)
{
    return QVariantMap{{QStringLiteral("tur"), tur}, {QStringLiteral("metin"), metin}, {QStringLiteral("duz"), duz}};
}

QString dolu(const std::optional<QString>& s)
{
    return s ? s->trimmed() : QString();
}

QVariantList anlamHaritalari(const QList<KubbealtiAnlam>& anlamlar)
{
    QVariantList l;
    for (qsizetype i = 0; i < anlamlar.size(); ++i) {
        const KubbealtiAnlam& a = anlamlar.at(i);
        l << QVariantMap{{QStringLiteral("no"), QStringLiteral("%1.").arg(a.sira > 0 ? a.sira : int(i) + 1)},
                         {QStringLiteral("metin"), a.metin}};
    }
    return l;
}

QString kucukDurum(PencereDurumu::Tur t)
{
    switch (t) {
    case PencereDurumu::Tur::Yukleniyor:
        return QStringLiteral("araniyor");
    case PencereDurumu::Tur::Sonuc:
        return QStringLiteral("sonuc");
    case PencereDurumu::Tur::Bulunamadi:
        return QStringLiteral("bulunamadi");
    case PencereDurumu::Tur::Ulasilamadi:
        break;
    }
    return QStringLiteral("ulasilamadi");
}

} // namespace

MaddeDenetleyici::MaddeDenetleyici(QObject* ebeveyn) : MaddeDenetleyici(SozlukVekili::ornek(), ebeveyn)
{
    sure_ = SureIzleyici::ornek();
}

MaddeDenetleyici::~MaddeDenetleyici()
{
    if (sure_)
        sure_->pencereKalkti(this);
}

MaddeDenetleyici::MaddeDenetleyici(SozlukVekili* vekil, QObject* ebeveyn) : QObject(ebeveyn), vekil_(vekil)
{
    Q_ASSERT(vekil);
    kucukPencere_ = QVariantMap{{QStringLiteral("acik"), false}};
    connect(vekil, &SozlukVekili::tdvGeldi, this, &MaddeDenetleyici::tdvGeldi);
    connect(vekil, &SozlukVekili::kubbealtiGeldi, this, &MaddeDenetleyici::kubbealtiGeldi);
    connect(vekil, &SozlukVekili::bakildi, this, &MaddeDenetleyici::bakildi);
    connect(vekil, &SozlukVekili::koklerGeldi, this, &MaddeDenetleyici::koklerGeldi);
    connect(vekil, &SozlukVekili::ozetDegisti, this, &MaddeDenetleyici::sayiyiYenile);
}

void MaddeDenetleyici::sureAyarla(SureIzleyici* sure)
{
    sure_ = sure;
}

void MaddeDenetleyici::ac(const QString& site, const QString& maddeId, bool say)
{
    if (maddeId.isEmpty() || (site != SITE_TDV && site != SITE_KUBBEALTI) || !vekil_)
        return;
    kucukPencereyiKapat();
    acik_ = true;
    site_ = site;
    maddeId_ = maddeId;
    yukle(say);
}

void MaddeDenetleyici::yenidenDene()
{
    if (!acik_ || !vekil_)
        return;
    kucukPencereyiKapat();
    yukle(false);
}

void MaddeDenetleyici::yukle(bool say)
{
    ayniBakis_ = sure_ && site_ == SITE_TDV && sure_->tdvGorunuyor(maddeId_);
    durum_ = YUKLENIYOR;
    icerigiBosalt();
    // Önce say, sonra yükle (SozlukVekili::maddeYukle); sayı görünen özete hemen girer (ozetDegisti → sayiyiYenile).
    istek_ = vekil_->maddeYukle(site_, maddeId_, say);
    sayiyiYenile();
    bildir();
}

void MaddeDenetleyici::kapat()
{
    kucukPencereyiKapat();
    istek_ = 0;   // geç gelen cevap kapatılmış pencereyi açmaz
    if (!acik_)
        return;
    acik_ = false;
    site_.clear();
    maddeId_.clear();
    durum_.clear();
    icerigiBosalt();
    if (sayi_ != 0) {
        sayi_ = 0;
        emit sayiDegisti();
    }
    bildir();
}

void MaddeDenetleyici::bildir()
{
    if (sure_ && acik_) {
        QList<TdvMaddesi> tdv;
        if (site_ == SITE_TDV && durum_ == HAZIR && !ogeler_.isEmpty())
            tdv << TdvMaddesi{maddeId_, baslik_};
        sure_->pencere(this, tdv, ayniBakis_);
    } else if (sure_) {
        sure_->pencereKalkti(this);
    }
    emit degisti();
}

void MaddeDenetleyici::icerigiBosalt()
{
    baslik_.clear();
    arapca_.clear();
    url_.clear();
    giris_.clear();
    tam_ = true;
    ogeler_.clear();
    tdvOgeleri_.clear();
    etiketler_.clear();
    anlamlar_.clear();
    kokleriBirak();
}

void MaddeDenetleyici::tdvGeldi(quint64 istek, CevapTuru tur, const TdvGorunumu& g)
{
    if (istek == 0 || istek != istek_ || !acik_)
        return;
    istek_ = 0;
    icerigiBosalt();
    switch (tur) {
    case CevapTuru::Tamam:
        durum_ = HAZIR;
        baslik_ = g.baslik;
        arapca_ = dolu(g.arapca);
        url_ = g.url;
        tam_ = g.tam;
        tdvOgeleri_ = g.ogeler;
        for (const TdvOgesi& o : g.ogeler) {
            QVariantMap m = oge(ogeTuru(o.tur), o.metin, o.duz);
            if (o.paragraf >= 0) {
                m.insert(QStringLiteral("bolumSira"), o.bolumSira);
                m.insert(QStringLiteral("paragraf"), o.paragraf);
            }
            ogeler_ << m;
        }
        break;
    case CevapTuru::Yok:
        durum_ = YOK;
        break;
    case CevapTuru::Ulasilamadi: {
        // Android maddeIcerigiYukle: kayıtlı sözcüğün TDV başlığı varsa yalnız başlık + kısa tanım.
        const std::optional<Sozcuk> s = vekil_ ? vekil_->ozet().tdvSozcugu(maddeId_) : std::nullopt;
        if (s && !s->tdvBaslik.trimmed().isEmpty()) {
            durum_ = HAZIR;
            baslik_ = s->tdvBaslik.trimmed();
            tam_ = false;
            const QString tanim = s->tdvTanim.trimmed();
            if (!tanim.isEmpty())
                ogeler_ << oge(QStringLiteral("tanim"), tanim, tanim);
        } else {
            durum_ = HATA;
        }
        break;
    }
    }
    bildir();
}

void MaddeDenetleyici::kubbealtiGeldi(quint64 istek, CevapTuru tur, const KubbealtiMadde& m)
{
    if (istek == 0 || istek != istek_ || !acik_)
        return;
    istek_ = 0;
    icerigiBosalt();
    switch (tur) {
    case CevapTuru::Tamam: {
        durum_ = HAZIR;
        baslik_ = m.baslik;
        arapca_ = dolu(m.arapca);
        const std::pair<QString, QString> etiketler[] = {{QStringLiteral("Telaffuz"), dolu(m.telaffuz)},
                                                         {QStringLiteral("Köken"), dolu(m.koken)},
                                                         {QStringLiteral("Gramer"), dolu(m.gramer)}};
        for (const auto& [etiket, deger] : etiketler)
            if (!deger.isEmpty())
                etiketler_ << QVariantMap{{QStringLiteral("etiket"), etiket}, {QStringLiteral("deger"), deger}};
        giris_ = dolu(m.giris);
        anlamlar_ = anlamHaritalari(m.anlamlar);
        if (vekil_)
            kokIstegi_ = vekil_->kokler(maddeId_);
        break;
    }
    case CevapTuru::Yok:
        durum_ = YOK;
        break;
    case CevapTuru::Ulasilamadi:
        durum_ = HATA;
        break;
    }
    bildir();
}

void MaddeDenetleyici::kokleriBirak()
{
    kokIstegi_ = 0;
    if (kokler_.isEmpty())
        return;
    kokler_.clear();
    emit koklerDegisti();
}

void MaddeDenetleyici::koklerGeldi(quint64 istek, const QList<KokMaddesi>& kokler)
{
    if (istek == 0)
        return;
    if (istek == kucukKokIstegi_) {
        kucukKokIstegi_ = 0;
        if (!kokler.isEmpty())
            kucukPencereKur(kucukKelime_, kucukDurum_, kokler);
        return;
    }
    if (istek != kokIstegi_ || !acik_)
        return;
    kokIstegi_ = 0;
    for (const PencereSatiri& s : kokSatirlari(kokler, {})) {
        const auto k = std::find_if(kokler.cbegin(), kokler.cend(), [&](const KokMaddesi& k) { return k.id == s.maddeId; });
        kokler_ << QVariantMap{{QStringLiteral("maddeId"), s.maddeId},
                               {QStringLiteral("etiket"), satirEtiketi(s)},
                               {QStringLiteral("giris"), k->acik ? dolu(k->giris) : QString()},
                               {QStringLiteral("anlamlar"), k->acik ? anlamHaritalari(k->anlamlar) : QVariantList()}};
    }
    if (!kokler_.isEmpty())
        emit koklerDegisti();
}

void MaddeDenetleyici::sayiyiYenile()
{
    const int yeni = acik_ && vekil_ ? vekil_->acilisSayisi(site_, maddeId_) : 0;
    if (yeni == sayi_)
        return;
    sayi_ = yeni;
    emit sayiDegisti();
}

void MaddeDenetleyici::kelimeBak(int ogeNo, int konum)
{
    if (!acik_ || !vekil_ || site_ != SITE_TDV || durum_ != HAZIR || ogeNo < 0 || ogeNo >= ogeler_.size())
        return;
    const QString duz = ogeler_.at(ogeNo).toMap().value(QStringLiteral("duz")).toString();
    if (konum < 0 || konum >= duz.size())
        return;
    const std::optional<std::pair<int, int>> aralik = kelimeAraligi(duz, konum);
    if (!aralik)
        return;
    const auto [bas, son] = *aralik;
    const QString kelime = duz.mid(bas, son - bas);
    // Kayıtsız bakış: sonucu yalnız bu pencere gösterir (LugatDenetleyici kimliği tanımaz, bakış kaydetmez).
    kucukIstek_ = vekil_->bak(bakIstegi(duz, bas, kelime), true);
    kucukKelime_ = kelime;
    kucukKokIstegi_ = 0;
    kucukPencereKur(kelime, PencereDurumu{});
}

void MaddeDenetleyici::bakildi(quint64 istek, const PencereDurumu& d)
{
    if (istek == 0 || istek != kucukIstek_)
        return;
    kucukIstek_ = 0;
    kucukDurum_ = d;
    kucukPencereKur(kucukKelime_, d);
    if (d.tur == PencereDurumu::Tur::Sonuc)
        if (const std::optional<QString> kub = kokuSorulan(d.sonuc))
            kucukKokIstegi_ = vekil_->kokler(*kub);
}

void MaddeDenetleyici::kucukPencereKur(const QString& kelime, const PencereDurumu& d, const QList<KokMaddesi>& kokler)
{
    // Android KubbealtiPenceresi: pencereSatirlari(durum, null, yalnizKubbealti = true) — sayılar gösterilmez.
    const QList<PencereSatiri> satirlar = pencereSatirlari(d, {}, true, 0, 0);
    kucukPencere_ = QVariantMap{{QStringLiteral("acik"), true},
                                {QStringLiteral("durum"), kucukDurum(d.tur)},
                                {QStringLiteral("kelime"), kelime},
                                {QStringLiteral("satirlar"), satirHaritalari(satirlar + kokSatirlari(kokler, d.sonuc, satirlar))}};
    emit kucukPencereDegisti();
}

void MaddeDenetleyici::kucukPencereyiKapat()
{
    kucukIstek_ = 0;
    kucukKokIstegi_ = 0;
    kucukKelime_.clear();
    if (!kucukPencere_.value(QStringLiteral("acik")).toBool())
        return;
    kucukPencere_ = QVariantMap{{QStringLiteral("acik"), false}};
    emit kucukPencereDegisti();
}

} // namespace kelam
