#include "arayuz/BaglanDenetleyici.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/OnayMetinleri.h"

#include <QDateTime>

#include <algorithm>

namespace kelam {

namespace {
const QString KAPI_BAGLAN = QStringLiteral("baglan");
const QString KAPI_UYGULAMA = QStringLiteral("uygulama");
} // namespace

BaglanDenetleyici::BaglanDenetleyici(QObject* ebeveyn)
    : QObject(ebeveyn), vekil_(VeriVekili::ornek()), saat_([] { return QDateTime::currentMSecsSinceEpoch(); })
{
    connect(vekil_, &VeriVekili::hesapDegisti, this, &BaglanDenetleyici::hesapDegisti);
    connect(vekil_, &VeriVekili::kayitBitti, this, &BaglanDenetleyici::kayitBitti);
    connect(vekil_, &VeriVekili::baglantiDegisti, this, [this] {
        if (hata_ == BaglanMetinleri::BAGLANTI_DOSYASI_YOK && !sunucu().isEmpty())
            durumAyarla(adim_, {}, bilgi_);
    });
    // Hesap bildiriminin dayandığı her şey: kapı, hesap, Ayarlar.hesapOnaySurumu.
    connect(this, &BaglanDenetleyici::kapiDegisti, this, &BaglanDenetleyici::hesapBildirimiDegisti);
    connect(vekil_, &VeriVekili::hesapDegisti, this, &BaglanDenetleyici::hesapBildirimiDegisti);
    connect(Ayarlar::ornek(), &Ayarlar::degisti, this, &BaglanDenetleyici::hesapBildirimiDegisti);
    // Veri iş parçacığı bu süreçte hiç başlatılmadıysa (QML sınamaları) hesap da kapı da yoktur.
    if (!vekil_->baslatildi())
        kapi_ = KAPI_UYGULAMA;
    else
        hesapDegisti();
}

QVariantMap BaglanDenetleyici::metinler()
{
    namespace P = PaylasimOnayiMetinleri;
    namespace E = EsitlemeOnayiMetinleri;
    namespace B = BaglanMetinleri;
    return QVariantMap{
        {QStringLiteral("paylasimBaslik"), P::BASLIK},
        {QStringLiteral("paylasimGovde"), P::GOVDE},
        {QStringLiteral("paylasimOgeleri"), P::OGELER.split(u'\n')},
        {QStringLiteral("paylasimNeZaman"), P::NE_ZAMAN},
        {QStringLiteral("paylasimGerekli"), P::GEREKLI},
        {QStringLiteral("hesapBildirimiBaslik"), HesapOnayiMetinleri::BASLIK},
        {QStringLiteral("hesapBildirimiMetni"), HesapOnayiMetinleri::METIN},
        {QStringLiteral("hesapBildirimiPlanMetni"), HesapOnayiMetinleri::PLAN_METNI},
        {QStringLiteral("hesapBildirimiCanliSoru"), HesapOnayiMetinleri::CANLI_SORU},
        {QStringLiteral("hesapBildirimiCanliMetni"), CanliPaylasimMetinleri::METIN},
        {QStringLiteral("hesapBildirimiAc"), HesapOnayiMetinleri::AC},
        {QStringLiteral("hesapBildirimiSimdiDegil"), HesapOnayiMetinleri::SIMDI_DEGIL},
        {QStringLiteral("hesapBildirimiNotAnahtari"), HesapOnayiMetinleri::NOT_ANAHTARI},
        {QStringLiteral("hesapBildirimiNotMetni"), HesapOnayiMetinleri::NOT_METNI},
        {QStringLiteral("kabulEdiyorum"), P::KABUL},
        {QStringLiteral("vazgec"), P::VAZGEC},
        {QStringLiteral("baglanBaslik"), B::BASLIK},
        {QStringLiteral("baglanAciklama"), B::ACIKLAMA},
        {QStringLiteral("yerTutucu"), B::YER_TUTUCU},
        {QStringLiteral("yardim"), B::YARDIM},
        {QStringLiteral("baglanDugme"), B::DUGME},
        {QStringLiteral("baglaniyor"), B::BAGLANIYOR},
        {QStringLiteral("hesapDegisimiBaslik"), HesapDegisimiMetinleri::BASLIK},
        {QStringLiteral("hesapDegisimiDegistir"), HesapDegisimiMetinleri::DEGISTIR},
        {QStringLiteral("hesapDegisimiVazgec"), HesapDegisimiMetinleri::VAZGEC},
        {QStringLiteral("baglandi"), B::BAGLANDI},
        {QStringLiteral("parmakIziEtiketi"), B::parmakIziSatiri(QString()).trimmed()},
        {QStringLiteral("parmakIziIpucu"), B::PARMAK_IZI_IPUCU},
        {QStringLiteral("devam"), B::DEVAM},
        {QStringLiteral("esitlemeBaslik"), E::BASLIK},
        {QStringLiteral("esitlemeMetni"), E::METIN},
        {QStringLiteral("esitlemeKabul"), E::KABUL},
        {QStringLiteral("esitlemeRed"), E::RED},
    };
}

QUrl BaglanDenetleyici::sunucu() const
{
    return sunucu_.isEmpty() ? varsayilanSunucu() : sunucu_;
}

void BaglanDenetleyici::kapiAyarla(const QString& kapi)
{
    if (kapi_ == kapi)
        return;
    kapi_ = kapi;
    emit kapiDegisti();
}

void BaglanDenetleyici::durumAyarla(int adim, const QString& hata, const QString& bilgi)
{
    if (adim_ == adim && hata_ == hata && bilgi_ == bilgi)
        return;
    adim_ = adim;
    hata_ = hata;
    bilgi_ = bilgi;
    emit degisti();
}

void BaglanDenetleyici::baglanEkraninaDon(const QString& bilgi)
{
    // Aynı oturumda (ya da hesapta kayıtlı) verilmiş paylaşım onayı biliniyorsa doğrudan kod.
    durumAyarla(onayZamani_ > 0 ? Kod : PaylasimOnayi, {}, bilgi);
}

// Bağlan ekranına neden dönüldüğü.
static QString donusBilgisi(const HesapBilgisi& h)
{
    if (!h.reddedildi)
        return h.kimlikOkunamadi ? BaglanMetinleri::KIMLIK_OKUNAMADI : QString();
    // Reddedilen cihaz bekleyen Sunum kapatmasını gönderemez: izin yeniden bağlanana dek açık kalır.
    return h.sunumKapaniyor ? BaglanMetinleri::BAGLANTI_KALDIRILDI + QStringLiteral("\n\n") + SunumMetinleri::CIKIS_UYARISI
                            : BaglanMetinleri::BAGLANTI_KALDIRILDI;
}

void BaglanDenetleyici::hesapDegisti()
{
    if (!vekil_ || !vekil_->hesapBelirlendi())
        return;
    const HesapBilgisi h = vekil_->hesapBilgisi();
    if (h.onayZamani > 0)
        onayZamani_ = h.onayZamani;   // Çıkış hesap.*'ı siler; bu oturumda verilen onay bellekte kalır
    if (kapi_.isEmpty()) {
        // Açılış kararı.
        if (h.bagli || h.kimlikBekleniyor) {   // izin penceresi açıkken "bağlı değil" denmez; okuma yereldir, sürer
            kapiAyarla(KAPI_UYGULAMA);
            return;
        }
        baglanEkraninaDon(donusBilgisi(h));
        kapiAyarla(KAPI_BAGLAN);
        return;
    }
    // Uygulama açıkken bağlantı gitti: 401 (Takip'ten çıkarıldı) ya da Çıkış. Bağlan akışı sürerken gelen
    // değişiklikler (ör. eski token'ın geç gelen 401'i) akışı bozmaz: akışın sonucu kayitBitti'dir.
    if (kapi_ == KAPI_UYGULAMA && !h.bagli && !h.kimlikBekleniyor) {
        baglanEkraninaDon(donusBilgisi(h));
        kapiAyarla(KAPI_BAGLAN);
    }
}

void BaglanDenetleyici::paylasimiKabulEt()
{
    if (adim_ != PaylasimOnayi)
        return;
    onayZamani_ = saat_();
    // Gösterilen onay metni güncel sözlük maddesini, plan sorgusunu ve Takip raporunu içerir: bir kerelik bildirimler
    // gerekmez. Metin "şu an okuduğun kitap yalnız canlı paylaşımı açarsan gider" der: yeni bağlanmada (önceki bir
    // hesaptan kalmış olsa da) canlı paylaşım kapalı başlar.
    Ayarlar* a = Ayarlar::ornek();
    a->sozlukOnaySurumuAyarla(SozlukOnayiMetinleri::SURUM);
    a->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
    a->canliPaylasimAyarla(false);
    durumAyarla(Kod);
}

bool BaglanDenetleyici::hesapBildirimiBekliyor() const
{
    if (kapi_ != KAPI_UYGULAMA || !vekil_ || !vekil_->hesapBelirlendi() || !vekil_->hesapBilgisi().bagli)
        return false;
    return Ayarlar::ornek()->hesapOnaySurumu() < HesapOnayiMetinleri::SURUM;
}

void BaglanDenetleyici::hesapBildirimiYanitla(bool canliPaylasimiAc, bool notlariPaylas)
{
    Ayarlar* a = Ayarlar::ornek();
    if (a->hesapOnaySurumu() >= HesapOnayiMetinleri::SURUM)
        return;
    // Sıra önemli: sürüm yazılınca bekleyen rapor hemen gider (OrmanRaporcu::onayAyarla); paylaşım seçimleri ondan
    // önce yazılmalı, yoksa ilk rapor Ayarlar'daki varsayılan (açık) not paylaşımıyla, not kutusuyla giderdi.
    a->notPaylasimiAyarla(notlariPaylas);
    if (canliPaylasimiAc)
        a->canliPaylasimAyarla(true);
    a->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
}

void BaglanDenetleyici::paylasimiReddet()
{
    if (adim_ != PaylasimOnayi)
        return;
    durumAyarla(PaylasimOnayi, {}, BaglanMetinleri::ONAY_REDDEDILDI);
}

bool BaglanDenetleyici::kodGecerli(const QString& kod) const
{
    return !kayitKodunuTemizle(kod).isEmpty();
}

void BaglanDenetleyici::baglan(const QString& kod)
{
    // Yalnız kod adımından: onaysız kod gitmez, bağlanırken ikinci basış yok sayılır.
    if (adim_ != Kod)
        return;
    const QString temiz = kayitKodunuTemizle(kod);
    if (temiz.isEmpty()) {
        durumAyarla(Kod, BaglanMetinleri::BICIMSIZ);
        return;
    }
    if (onayZamani_ <= 0) {
        durumAyarla(PaylasimOnayi);
        return;
    }
    const QUrl adres = sunucu();
    if (adres.isEmpty()) {
        durumAyarla(Kod, BaglanMetinleri::BAGLANTI_DOSYASI_YOK);   // ağa çıkmaz
        return;
    }
    durumAyarla(Baglaniyor);
    if (vekil_)
        vekil_->baglan(adres, temiz, onayZamani_);
}

void BaglanDenetleyici::kayitBitti(const KayitSonucu& sonuc)
{
    if (adim_ != Baglaniyor)
        return;
    switch (sonuc.tur) {
    case KayitSonucu::Tur::Tamam:
        hesapSatiri_ = sonuc.hesap.hesapSatiri();
        parmakIzi_ = sonuc.hesap.parmakIzi;
        // Sırlar anahtar zincirinde değilse Bağlandı adımında bir kez söylenir (Ayarlar: VeriVekili.hesap.sirDeposu).
        durumAyarla(Baglandi, {},
                    sonuc.hesap.sirDeposu == u"dosya"    ? BaglanMetinleri::SIR_DOSYADA
                    : sonuc.hesap.sirDeposu == u"oturum" ? BaglanMetinleri::SIR_OTURUMDA
                                                         : QString());   // adım değişti: degisti satırları da kapsar
        return;
    case KayitSonucu::Tur::Sunucu: {
        const QString metin = baglanHataMetni(SunucuHatasi(sonuc.durum, sonuc.kod, sonuc.ileti));
        if (metin.isEmpty()) {   // consent_required: onay yeniden sorulur (yeni zamanla)
            onayZamani_ = 0;
            durumAyarla(PaylasimOnayi);
        } else {
            durumAyarla(Kod, metin);
        }
        return;
    }
    case KayitSonucu::Tur::Ag:
        durumAyarla(Kod, agHataMetni());
        return;
    case KayitSonucu::Tur::HesapDegisimi:
        hesapDegisimiMetni_ = HesapDegisimiMetinleri::metin(sonuc.silinecekNot, sonuc.kanitsiz);
        emit degisti();
        return;
    case KayitSonucu::Tur::Yerel:
        durumAyarla(Kod, sonuc.ileti);
        return;
    }
}

void BaglanDenetleyici::hesapDegisiminiYanitla(bool degistir)
{
    if (hesapDegisimiMetni_.isEmpty())
        return;
    hesapDegisimiMetni_.clear();
    if (vekil_)
        vekil_->hesapDegisiminiYanitla(degistir);
    if (!degistir)
        durumAyarla(Kod, {}, HesapDegisimiMetinleri::BIRAKILDI);
    else
        emit degisti();   // adım Baglaniyor kalır; sonuç kayitBitti ile gelir
}

void BaglanDenetleyici::devam()
{
    if (adim_ == Baglandi)
        durumAyarla(EsitlemeOnayi);
}

void BaglanDenetleyici::esitlemeOnayi(bool kabul)
{
    if (adim_ != EsitlemeOnayi)
        return;
    if (vekil_) {
        if (kabul) {
            vekil_->esitlemeyiAc();          // onay + ardından mutlaka bir döngü (birleşmeye yutulmaz)
        } else {
            vekil_->onayiReddet();           // yalnız yerel; onayiGeriAl sunucudaki veriyi silerdi
        }
    }
    kapiAyarla(KAPI_UYGULAMA);
    emit tamamlandi();
}

void BaglanDenetleyici::cikisYap()
{
    if (vekil_)
        vekil_->cikisYap();   // sonuç hesapDegisti ile gelir: kapı "baglan", kod adımı
}

} // namespace kelam
