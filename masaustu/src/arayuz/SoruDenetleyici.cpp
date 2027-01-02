#include "arayuz/SoruDenetleyici.h"

#include "arayuz/SozlukVekili.h"
#include "arayuz/SureIzleyici.h"

#include <utility>

using namespace Qt::StringLiterals;

namespace kelam {

SoruDenetleyici::SoruDenetleyici(QObject* ebeveyn) : SoruDenetleyici(SozlukVekili::ornek(), ebeveyn) {}

SoruDenetleyici::SoruDenetleyici(SozlukVekili* vekil, QObject* ebeveyn) : QObject(ebeveyn), vekil_(vekil)
{
    Q_ASSERT(vekil);
    connect(vekil, &SozlukVekili::soruGeldi, this, &SoruDenetleyici::soruGeldi);
    connect(vekil, &SozlukVekili::tdvSorVarDegisti, this, &SoruDenetleyici::degisti);
    connect(vekil, &SozlukVekili::agDurumuDegisti, this, &SoruDenetleyici::degisti);
}

void SoruDenetleyici::setGenel(bool genel)
{
    if (genel == genel_)
        return;
    genel_ = genel;
    emit degisti();
}

void SoruDenetleyici::setOneriYok(bool yok)
{
    if (yok == oneriYok_)
        return;
    oneriYok_ = yok;
    emit degisti();
}

void SoruDenetleyici::setMadde(MaddeDenetleyici* madde)
{
    if (madde == madde_)
        return;
    if (madde_)
        madde_->disconnect(this);
    madde_ = madde;
    if (madde_)
        connect(madde_, &MaddeDenetleyici::degisti, this, &SoruDenetleyici::maddeyeBak);
    emit maddeDegisti();
    maddeyeBak();
}

// MaddeDenetleyici'nin degisti'si yalnız madde açılınca, yüklenince ve kapanınca gelir: metin her seferinde yenidir.
void SoruDenetleyici::maddeyeBak()
{
    const bool acik = madde_ && madde_->acik() && madde_->site() == "tdv"_L1;
    const bool tam = acik && madde_->durum() == "hazir"_L1 && madde_->tam();
    acikMadde_ = tam ? madde_->maddeId() : QString();
    katli_.reset();
    temizle();
    if (hedef_ && (!acik || hedef_->cevap.yerler.at(hedef_->sira).slug != madde_->maddeId()))
        hedef_.reset();
    if (!tam)
        return;
    if (vekil_)
        vekil_->tdvSorVarMi();
    if (const auto h = std::exchange(hedef_, std::nullopt))
        hedefiGoster(*h);
}

// Sözcük aramasının yeri başka pencerede yalnız vurgudur: iletisi ve listesi sorulan penceredeydi.
void SoruDenetleyici::hedefiGoster(const Hedef& h)
{
    cevap_ = h.cevap;
    cevabiGoster(h.sira);
    if (h.cevap.sonuc != SoruSonucu::Aranamadi)
        return;
    cevap_.reset();
    cevapSirasi_ = -1;
    emit degisti();
}

void SoruDenetleyici::setMetin(const QString& metin)
{
    const QString yeni = metin.left(EN_UZUN);
    if (yeni == metin_)
        return;
    metin_ = yeni;
    soruyuBirak();
    yerler_.clear();
    sira_ = 0;
    if (!acikMadde_.isEmpty() && araniyor()) {
        if (!katli_)
            katli_ = aramayaKatla(madde_->tdvOgeleri());
        yerler_ = katlidaBul(*katli_, metin_);
    }
    yerYap(yerler_.isEmpty() ? std::nullopt : std::optional(yerler_.first()));
}

void SoruDenetleyici::ilerle(int adim)
{
    if (soruDurumu() == "madde"_L1) {
        const QList<int> l = buradakiler();
        cevabiGoster(l.at((l.indexOf(cevapSirasi_) + adim + l.size()) % l.size()));
        return;
    }
    if (cevap_ || yerler_.isEmpty())
        return;
    sira_ = int((sira_ + adim + yerler_.size()) % yerler_.size());
    yerYap(yerler_.at(sira_));
}

void SoruDenetleyici::temizle()
{
    metin_.clear();
    soruyuBirak();
    yerler_.clear();
    sira_ = 0;
    yerYap(std::nullopt);
}

void SoruDenetleyici::yerYap(const std::optional<MetinYeri>& yer)
{
    vurgu_ = yer;
    emit degisti();
    if (yer)
        emit yereGidilecek(yer->oge, yer->bas, yer->son);
}

bool SoruDenetleyici::araniyor() const
{
    return metin_.trimmed().size() >= 2;
}

bool SoruDenetleyici::soruGibi() const
{
    return genel_ ? soruSozlu() || (oneriYok_ && araniyor()) : soruMu(metin_, eslesmeSayisi());
}

bool SoruDenetleyici::soruSozlu() const
{
    return soruMu(metin_, 1) || (genel_ && metin_.trimmed().size() > EN_UZUN_BASLIK);
}

QVariantMap SoruDenetleyici::vurgu() const
{
    if (!vurgu_ || vurgu_->son <= vurgu_->bas)
        return {};
    return {{u"oge"_s, vurgu_->oge}, {u"bas"_s, vurgu_->bas}, {u"son"_s, vurgu_->son}};
}

// ---- soru ----

bool SoruDenetleyici::sorVar() const
{
    return vekil_ && (genel_ ? vekil_->tdvSorGenelVar() && vekil_->agIzinli() : vekil_->tdvSorVar());
}

bool SoruDenetleyici::enterSorar() const
{
    // Cevabı gösterilen soru Enter'la yeniden sorulmaz (günlük hak); Enter yerler arasında gezer.
    const QString d = soruDurumu();
    return sorVar() && soruGibi() && d != "soruluyor"_L1 && d != "madde"_L1 && d != "baska"_L1;
}

void SoruDenetleyici::gir()
{
    if (enterSorar())
        sor();
    else
        sonraki();
}

void SoruDenetleyici::sor()
{
    const QString soru = metin_.trimmed();
    if ((!genel_ && acikMadde_.isEmpty()) || soru.size() < 2 || !vekil_ || (!sorVar() && !soruHatasi_) || (soruIstegi_ != 0 && soru == sorulan_))
        return;
    soruyuBirak();
    sorulan_ = soru;
    soruIstegi_ = vekil_->tdvSor(soru, acikMadde_);
    emit degisti();
}

void SoruDenetleyici::vazgec()
{
    if (soruIstegi_ == 0)
        return;
    soruyuBirak();
    emit degisti();
}

void SoruDenetleyici::soruyuBirak()
{
    soruIstegi_ = 0;
    sorulan_.clear();
    soruHatasi_ = false;
    cevap_.reset();
    cevapSirasi_ = -1;
    gosterilen_.reset();
}

void SoruDenetleyici::soruGeldi(quint64 istek, CevapTuru tur, const SoruCevabi& cevap)
{
    if (istek == 0 || istek != soruIstegi_)
        return;
    soruyuBirak();
    vurgu_.reset();
    if (tur != CevapTuru::Tamam) {
        soruHatasi_ = true;
        emit degisti();
        return;
    }
    cevap_ = cevap;
    // Sözcük aramasının yerlerine kendiliğinden gidilmez.
    if (cevap.sonuc == SoruSonucu::Madde || cevap.sonuc == SoruSonucu::Baska)
        cevabiGoster(0);
    else
        emit degisti();
}

void SoruDenetleyici::yerSec(int i)
{
    if (cevap_ && i >= 0 && i < cevap_->yerler.size())
        cevabiGoster(i);
}

void SoruDenetleyici::cevabiGoster(int i)
{
    cevapSirasi_ = i;
    const SoruYeri& y = cevap_->yerler.at(i);
    if (burada(i)) {
        gosterilen_ = Hedef{*cevap_, i};
        yerYap(alintiYeri(madde_->tdvOgeleri(), y.sira, y.paragraf, y.alinti));
        return;
    }
    yerYap(std::nullopt);
    emit baskaMaddeAc(yerHaritasi(*cevap_, i));   // alıcı bu denetleyicinin maddesini de değiştirebilir
}

bool SoruDenetleyici::burada(int i) const
{
    return !acikMadde_.isEmpty() && cevap_->yerler.at(i).slug == acikMadde_;
}

QList<int> SoruDenetleyici::buradakiler() const
{
    QList<int> l;
    for (int i = 0; cevap_ && i < cevap_->yerler.size(); ++i)
        if (burada(i))
            l << i;
    return l;
}

QString SoruDenetleyici::soruDurumu() const
{
    if (soruIstegi_ != 0)
        return u"soruluyor"_s;
    if (soruHatasi_)
        return u"hata"_s;
    if (!cevap_)
        return u"bos"_s;
    switch (cevap_->sonuc) {
    case SoruSonucu::Madde:
    case SoruSonucu::Baska:
        return burada(cevapSirasi_) ? u"madde"_s : u"baska"_s;
    case SoruSonucu::Yok:
        return u"yok"_s;
    case SoruSonucu::Aranamadi:
        break;
    }
    return u"kelime"_s;
}

QString SoruDenetleyici::ileti() const
{
    const QString d = soruDurumu();
    if (d == "soruluyor"_L1)
        return u"Aranıyor…"_s;
    if (d == "hata"_L1)
        return u"Sunucuya ulaşılamadı."_s;
    if (d == "madde"_L1)
        return cevap_->emin ? u"Cevap bu bölümde"_s : u"Yakın görünen bölüm (emin değil)"_s;
    if (d == "baska"_L1 && genel_)
        return cevap_->emin ? u"Cevap burada:"_s : u"Yakın görünen yerler (emin değil):"_s;
    if (d == "baska"_L1)
        return u"Bu maddede yok. Gösterilen: %1 ›"_s.arg(cevap_->yerler.at(cevapSirasi_).baslik);
    if (d == "yok"_L1)
        return u"TDV İslâm Ansiklopedisi'nde bu sorunun cevabı bulunamadı."_s;
    if (d == "kelime"_L1)
        return (cevap_->sinirDoldu ? u"Bugünkü soru hakkı doldu."_s : u"Yapay zekâya şu an ulaşılamadı."_s)
               + (cevap_->yerler.isEmpty() ? QString() : u" Kelimelere göre yakın yerler:"_s);
    return {};
}

QVariantList SoruDenetleyici::yerler() const
{
    QVariantList l;
    if (!cevap_)
        return l;
    for (const SoruYeri& y : cevap_->yerler) {
        const QString& alt = y.araBaslik.isEmpty() ? y.bolumBasligi : y.araBaslik;
        l << QVariantMap{{u"slug"_s, y.slug}, {u"baslik"_s, y.baslik}, {u"sira"_s, y.sira}, {u"paragraf"_s, y.paragraf},
                         {u"yazi"_s, alt.isEmpty() ? y.baslik : y.baslik + u" · "_s + alt}, {u"alinti"_s, y.alinti}};
    }
    return l;
}

QString SoruDenetleyici::yerSayaci() const
{
    if (soruDurumu() != "madde"_L1)
        return {};
    const QList<int> l = buradakiler();
    return l.size() < 2 ? QString() : u"%1 / %2"_s.arg(l.indexOf(cevapSirasi_) + 1).arg(l.size());
}

QVariantList SoruDenetleyici::ayrica() const
{
    QVariantList l;
    const QString d = soruDurumu();
    if (d != "madde"_L1 && d != "baska"_L1)
        return l;
    QStringList gorulen{cevap_->yerler.at(cevapSirasi_).slug};
    for (int i = 0; i < cevap_->yerler.size(); ++i) {
        const SoruYeri& y = cevap_->yerler.at(i);
        if (gorulen.contains(y.slug))
            continue;
        gorulen << y.slug;
        l << QVariantMap{{u"yer"_s, i}, {u"baslik"_s, y.baslik}};
    }
    return l;
}

// ---- pencereler arası ----

QVariantMap SoruDenetleyici::yerHaritasi(const SoruCevabi& cevap, int i)
{
    const SoruYeri& y = cevap.yerler.at(i);
    return {{u"slug"_s, y.slug}, {u"baslik"_s, y.baslik}, {u"cevap"_s, QVariant::fromValue(cevap)}, {u"sira"_s, i}};
}

QVariantMap SoruDenetleyici::gosterilen() const
{
    return gosterilen_ ? yerHaritasi(gosterilen_->cevap, gosterilen_->sira) : QVariantMap();
}

void SoruDenetleyici::hedefAyarla(const QVariantMap& yer)
{
    hedef_.reset();
    const SoruCevabi c = yer.value(u"cevap"_s).value<SoruCevabi>();
    const int i = yer.value(u"sira"_s, -1).toInt();
    if (i < 0 || i >= c.yerler.size() || !madde_ || !madde_->acik() || madde_->maddeId() != c.yerler.at(i).slug)
        return;
    if (acikMadde_.isEmpty()) {
        hedef_ = Hedef{c, i};   // madde yüklenince (maddeyeBak)
        return;
    }
    metin_.clear();
    yerler_.clear();
    sira_ = 0;
    soruyuBirak();
    hedefiGoster({c, i});
}

} // namespace kelam
