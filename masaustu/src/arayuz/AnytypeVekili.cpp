#include "arayuz/AnytypeVekili.h"

#include "arayuz/VeriVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/SayfaYazici.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QPointer>
#include <QThread>
#include <QTimer>

Q_LOGGING_CATEGORY(lcAnytypeVekili, "kelam.anytype.vekil")

namespace kelam {

AnytypeVekili* AnytypeVekili::ornek()
{
    static QPointer<AnytypeVekili> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new AnytypeVekili(QCoreApplication::instance());
    }
    return tek;
}

AnytypeVekili* AnytypeVekili::create(QQmlEngine*, QJSEngine*)
{
    AnytypeVekili* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

namespace {
const QString ONAY_ANAHTARI = QStringLiteral("anytype/ifadeOnaylandi");
}

// Kayıt yoksa (eski kurulum, ifade zaten girilmiş) onaylı sayılır: kimseye ifadeyi yeniden göstermeyiz.
AnytypeVekili::AnytypeVekili(QObject* ebeveyn) : QObject(ebeveyn)
{
    onayAnahtari_ = ONAY_ANAHTARI;
    ifadeOnaylandi_ = ayarDosyasi()->value(onayAnahtari_, true).toBool();
    gostergeSaati_.start();
    gostergeZamani_ = new QTimer(this);
    gostergeZamani_->setSingleShot(true);
    connect(gostergeZamani_, &QTimer::timeout, this, &AnytypeVekili::gostergeyiGuncelle);
    kararSaati_ = new QTimer(this);
    kararSaati_->setSingleShot(true);
    connect(kararSaati_, &QTimer::timeout, this, &AnytypeVekili::kararVer);
    // Göstergenin girdileri: hepsi tek hesaptan geçer.
    for (auto sinyal : {&AnytypeVekili::durumDegisti, &AnytypeVekili::kuruluDegisti, &AnytypeVekili::aktarimDegisti,
             &AnytypeVekili::alanDegisti, &AnytypeVekili::oturumDegisti})
        connect(this, sinyal, this, &AnytypeVekili::gostergeyiGuncelle);
    gostergeyiGuncelle();
}

void AnytypeVekili::yazmaKapisiAyarla(int neden)
{
    if (yazmaKapisi_ == neden)
        return;
    yazmaKapisi_ = neden;
    gostergeyiGuncelle();
    emit gostergeDegisti();   // yazmaKapisi özelliği (gösterge aynı kalsa da)
}

void AnytypeVekili::cikisBeklemesiAyarla(bool bekliyor, int kalan)
{
    if (cikisBekleniyor_ == bekliyor && cikisKalan_ == kalan)
        return;
    cikisBekleniyor_ = bekliyor;
    cikisKalan_ = kalan;
    emit cikisBeklemesiDegisti();
}

void AnytypeVekili::okurCekmesiAyarla(int durum)
{
    okurCekmesi_ = durum;
    if (servis_)
        sirasiyla([durum](AnytypeServisi* s) { s->okurCekmesiAyarla(durum); });
}

void AnytypeVekili::cikisIcinBekle()
{
    cikisBirakildi_ = false;
    cikisBeklemesiAyarla(true, cikisKalan_);
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("cikisIcinBekle"), {});
    sirasiyla([](AnytypeServisi* s) { s->cikisIcinBekle(); });
}

void AnytypeVekili::cikisBeklemesiniBirak()
{
    cikisBirakildi_ = true;
    cikisBeklemesiAyarla(false, cikisKalan_);
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("cikisBeklemesiniBirak"), {});
    sirasiyla([](AnytypeServisi* s) { s->cikisBeklemesiniBirak(); });
}

void AnytypeVekili::arapcaYaziTipiDurumuAyarla(bool acik, const QString& uygulama, const QString& hata)
{
    if (arapcaYaziTipi_ == acik && anytypeUygulamasi_ == uygulama && arapcaYaziTipiHatasi_ == hata)
        return;
    arapcaYaziTipi_ = acik;
    anytypeUygulamasi_ = uygulama;
    arapcaYaziTipiHatasi_ = hata;
    emit arapcaYaziTipiDegisti();
}

void AnytypeVekili::arapcaYaziTipiAyarla(bool acik)
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("arapcaYaziTipiAyarla"), acik ? QStringLiteral("true") : QStringLiteral("false"));
    sirasiyla([acik](AnytypeServisi* s) { s->arapcaYaziTipiAyarla(acik); });
}

void AnytypeVekili::anytypeUygulamasiniYokla()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("anytypeUygulamasiniYokla"), {});
    if (servis_)
        sirasiyla([](AnytypeServisi* s) { s->arapcaYaziTipiniTazele(); });
}

void AnytypeVekili::cevrimdisiAyarla(bool cevrimdisi)
{
    if (cevrimdisi_ == cevrimdisi)
        return;
    cevrimdisi_ = cevrimdisi;
    emit esitlemeBilgisiDegisti();
    gostergeyiGuncelle();
}

void AnytypeVekili::yuklenmemisAyarla(int n)
{
    if (yuklenmemis_ == n)
        return;
    yuklenmemis_ = n;
    emit yuklenmemisDegisti();
}

void AnytypeVekili::kelimeBeklemesiAyarla(bool b)
{
    if (kelimeBeklemesi_ == b)
        return;
    kelimeBeklemesi_ = b;
    emit kelimeBeklemesiDegisti();
}

void AnytypeVekili::ciftUyarilariAyarla(const QStringList& l)
{
    if (ciftUyarilari_ == l)
        return;
    ciftUyarilari_ = l;
    emit ciftUyarilariDegisti();
}

bool AnytypeVekili::lugatArsivde() const
{
    return ciftUyarilari_.contains(anytype::LugatKoleksiyonu::ARSIVDE_UYARISI);
}

QString AnytypeVekili::kelimeDurumu(const QString& anahtar) const
{
    return kurulu_ ? kelimeDurumlari_.value(anahtar) : QString();
}

void AnytypeVekili::kelimeDurumuAyarla(const QString& anahtar, const QString& durum)
{
    if (anahtar.isEmpty() || kelimeDurumlari_.value(anahtar) == durum)
        return;
    if (durum.isEmpty())
        kelimeDurumlari_.remove(anahtar);
    else
        kelimeDurumlari_.insert(anahtar, durum);
    emit kelimeDurumlariDegisti();
}

void AnytypeVekili::kelimeDurumlariniAyarla(const QHash<QString, QString>& durumlar)
{
    if (kelimeDurumlari_ == durumlar)
        return;
    kelimeDurumlari_ = durumlar;
    emit kelimeDurumlariDegisti();
}

void AnytypeVekili::kelimeSaltOkunurAyarla(const QStringList& notlar)
{
    const QSet<QString> yeni(notlar.cbegin(), notlar.cend());
    if (yeni == kelimeSaltOkunur_)
        return;
    kelimeSaltOkunur_ = yeni;
    emit kelimeNotlariDegisti();
}

void AnytypeVekili::sinamaKelimeDurumu(const QString& anahtar, const QString& durum) { kelimeDurumuAyarla(anahtar, durum); }
void AnytypeVekili::sinamaKelimeDurumlariniSil() { kelimeDurumlariniAyarla({}); }
void AnytypeVekili::sinamaKelimeSaltOkunur(const QStringList& notlar) { kelimeSaltOkunurAyarla(notlar); }

void AnytypeVekili::yuklenmemisiYokla()
{
    // I4: yanıt gelene dek "denetleniyor" (çıkış onayı kısa süre soluk); gelmezse "denetlenemedi", 0 sayılmaz.
    yuklenmemisAyarla(YUKLENMEMIS_DENETLENIYOR);
    const int nesil = ++yoklamaNesli_;
    QTimer::singleShot(YOKLAMA_MS, this, [this, nesil] {
        if (nesil == yoklamaNesli_ && yuklenmemis_ == YUKLENMEMIS_DENETLENIYOR)
            yuklenmemisAyarla(YUKLENMEMIS_BILINMIYOR);
    });
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("yuklenmemisiYokla"), {});
    if (servis_)
        sirasiyla([](AnytypeServisi* s) { s->yuklenmemisiYokla(); });
}

void AnytypeVekili::bekleyenAyarla(int bekleyen, qint64 sonEsitleme, int guncellemeBekleyen)
{
    if (bekleyen_ == bekleyen && sonEsitleme_ == sonEsitleme && guncellemeBekleyen_ == guncellemeBekleyen)
        return;
    const bool sayi = bekleyen_ != bekleyen || guncellemeBekleyen_ != guncellemeBekleyen;
    // Sayfası daha yeni bir Okur'un olan iş kalmadı: bayat ret iletisi Ayarlar'da kalmasın.
    if (guncellemeBekleyen_ > 0 && guncellemeBekleyen == 0 && sonHata_ == guncelleHatasi())
        sonHataAyarla({});
    guncellemeBekleyen_ = guncellemeBekleyen;
    bekleyen_ = bekleyen;
    sonEsitleme_ = sonEsitleme;
    if (sayi)
        emit esitlemeBilgisiDegisti();
    gostergeyiGuncelle();
}

void AnytypeVekili::bekleyenKelimeAyarla(int n)
{
    if (std::exchange(bekleyenKelime_, n) == n)
        return;
    emit esitlemeBilgisiDegisti();
    gostergeyiGuncelle();
}

QString AnytypeVekili::guncelleHatasi()
{
    return anytype::SayfaYazici::GUNCELLE_HATASI;
}

void AnytypeVekili::sonHataAyarla(const QString& metin)
{
    if (sonHata_ == metin)
        return;
    sonHata_ = metin;
    emit sonHataDegisti();
}

void AnytypeVekili::sinamaHata(const QString& metin)
{
    sonHataAyarla(metin);
    if (!metin.isEmpty())
        emit hataOlustu(metin);
}

void AnytypeVekili::sinamaGostergeHemen(bool hemen)
{
    suzgec_.hemenAyarla(hemen);
    gostergeyiGuncelle();
}

void AnytypeVekili::gostergeyiGuncelle()
{
    anytype::GostergeGirdisi g;
    // Servis kurulu olup olmadığını henüz söylemediyse açılıyor sayılır ("kurulmadı" bir an görünmesin); kapı kapalıysa
    // (sınamalar, ekran görüntüleri) Anytype yoktur.
    g.kurulu = kuruluBelli_ ? kurulu_ : acilamiyor_ || kapiAcik();
    g.baslatiliyor = durum_ == Baslatiliyor;
    g.calisiyor = durum_ == Esitleniyor;
    g.hazir = durum_ == Hazir || durum_ == Esitleniyor;
    g.hata = durum_ == Hata || acilamiyor_;
    g.cevrimdisi = cevrimdisi_;
    g.alanSorunu = alanSorunu_;
    g.alanBekleniyor = aktarimToplam_ <= 0 && bekleme_ > 0;
    std::tie(g.aktarimBiten, g.aktarimToplam) = gorunenAktarim();
    g.aktarimKelime = kelimeAktariliyor();
    g.bekleyen = bekleyen_;
    g.bekleyenKelime = bekleyenKelime_;
    g.guncellemeBekleyen = guncellemeBekleyen_;
    g.sonEsitleme = sonEsitleme_;
    g.baskaCihaz = acikCihazAdi();
    g.kapiNedeni = yazmaKapisi_;
    const anytype::Gosterge ham = anytype::gostergeHesapla(g);
    const anytype::Gosterge yeni = suzgec_.ver(ham, gostergeSaati_.elapsed());
    gostergeZamani_->stop();
    if (const auto sonraki = suzgec_.sonraki())
        gostergeZamani_->start(int(std::max<qint64>(*sonraki - gostergeSaati_.elapsed(), 0)) + 1);
    const QString saat = sonEsitleme_ > 0 ? QDateTime::fromMSecsSinceEpoch(sonEsitleme_).toString(QStringLiteral("HH:mm"))
                                          : QString();
    // Gösterilen durum hamdan geride olabilir (süzgeç): açıklama gösterilen durumun.
    const QString aciklama = anytype::gostergeAciklamasi(yeni, g, saat);
    const QString baslik = anytype::gostergeBasligi(yeni, g);
    const int sayi = anytype::gostergeSayisi(yeni, g);
    const QString ad = anytype::gostergeAdi(yeni, g);
    if (yeni == gosterge_ && ad == ad_ && aciklama == aciklama_ && baslik == baslik_ && sayi == gostergeSayisi_)
        return;
    ad_ = ad;
    gostergeSayisi_ = sayi;
    gosterge_ = yeni;
    aciklama_ = aciklama;
    baslik_ = baslik;
    emit gostergeDegisti();
}

void AnytypeVekili::ifadeOnayiAyarla(bool onaylandi)
{
    {
        const auto ayar = ayarDosyasi();
        if (onaylandi)
            ayar->remove(onayAnahtari_);   // varsayılan zaten onaylı
        else
            ayar->setValue(onayAnahtari_, false);
        ayar->sync();
    }
    if (ifadeOnaylandi_ == onaylandi)
        return;
    ifadeOnaylandi_ = onaylandi;
    if (servis_)
        servis_->onayAyarla(onaylandi);
    emit ifadeOnayiDegisti();
}

void AnytypeVekili::ifadeSaklamasiAyarla(bool kalici, bool yenidenGir)
{
    if (ifadeKalici_ == kalici && yenidenGir_ == yenidenGir)
        return;
    ifadeKalici_ = kalici;
    yenidenGir_ = yenidenGir;
    emit ifadeSaklamasiDegisti();
}

void AnytypeVekili::ifadeGeldi(const QString& ifade)
{
    ifadeOnayiAyarla(false);
    emit ifadeHazir(ifade);
}

void AnytypeVekili::ifadeyiYenidenGoster()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("ifadeyiYenidenGoster"), {});
    sirasiyla([](AnytypeServisi* s) { s->ifadeyiYenidenYayinla(); });
}

AnytypeVekili::~AnytypeVekili()
{
    durdur();
}

void AnytypeVekili::baslat(const QString& veriDizini)
{
    durdur();
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &AnytypeVekili::durdur,
        Qt::UniqueConnection);
    veriDizini_ = veriDizini;
    sirYuvasi_ = std::make_shared<AnytypeServisi::SirYuvasi>();
    servisiKur();
}

void AnytypeVekili::okurHesabiniIzle(VeriVekili* veri)
{
    connect(veri, &VeriVekili::okurHesabiDegisti, this, [this] {
        okurCekmesi_ = 0;   // yeni hesabın kayıtları henüz inmedi (VeriServisi::kimlikAyarla da 0 bildirir)
        servisiYenile();
    });
    // Yerel verisi silinmeyen geçişler (bu bilgisayarın ilk hesabı, açılışta belirsiz kalan hesap): servis kendisi bakar.
    connect(veri, &VeriVekili::hesapDegisti, this, [this] {
        if (servis_)
            sirasiyla([](AnytypeServisi* s) { s->hesabiDenetle(); });
    });
}

void AnytypeVekili::servisiYenile()
{
    if (!is_)
        return;   // çalışmıyor ya da zaten yenileniyor (yenisi bilgisayardaki son hesaba bakar)
    kapanan_ = servisiBirak();
    aynayiSifirla();
    connect(kapanan_, &QThread::finished, this, [this, eski = kapanan_] {
        if (kapanan_ != eski)
            return;   // durdur() çağrıldı
        kapanan_ = nullptr;
        eski->deleteLater();
        servisiKur();
    });
    if (kapanan_->isFinished())   // bağlanmadan bitti
        QMetaObject::invokeMethod(this, [this, eski = kapanan_] {
            if (kapanan_ != eski)
                return;
            kapanan_ = nullptr;
            eski->deleteLater();
            servisiKur();
        }, Qt::QueuedConnection);
}

void AnytypeVekili::servisiKur()
{
    const quint64 nesil = ++nesil_;
    kararBekle(ILK_DENETIM_SINIRI_MS);   // soğuk açılış: varsayılan "serbest" karar değildir
    AnytypeServisi::Ayar ayar;
    ayar.veriDizini = veriDizini_;
    ayar.sirYuvasi = sirYuvasi_;
    ayar.sirFabrikasi = sirFabrikasi_;
    ayar.okurCekmesiBekle = true;   // yazma kapısı (A2-28 R1): Okur sunucusunun ilk çekmesi (okurCekmesiAyarla) beklenir
    if (ayarDegistirici_)
        ayarDegistirici_(ayar);
    is_ = new QThread(this);
    is_->setObjectName(QStringLiteral("kelam-anytype"));
    servis_ = new AnytypeServisi(std::move(ayar));
    servis_->onayAyarla(false);   // onay kurulumun sahibinindir: sahipBelli'de
    servis_->moveToThread(is_);
    // Servis (Depo bağlantısı, istemci, QNetworkAccessManager) kendi iş parçacığında yok edilir.
    connect(is_, &QThread::finished, servis_, &QObject::deleteLater);
    // Servis işini bitirince iş parçacığı da biter (çalışan iş varsa onun bitişinde).
    connect(servis_, &AnytypeServisi::kapatildi, is_, &QThread::quit, Qt::DirectConnection);
    // Eski oturumun kuyrukta kalmış sinyalleri yeni oturuma karışmasın.
    connect(servis_, &AnytypeServisi::durumDegisti, this, [this, nesil](AnytypeDurumu d) {
        if (nesil != nesil_)
            return;
        const Durum onceki = durum_;
        durum_ = static_cast<Durum>(d);
        if (onceki == Baslatiliyor && durum_ == Hazir)
            sonHataAyarla({});   // motor/hesap yeniden hazırlandı: eski hata geçerli değil
        emit durumDegisti();
    });
    connect(servis_, &AnytypeServisi::hesapUyusmadi, this, [this, nesil] {
        if (nesil == nesil_)
            servisiYenile();
    });
    connect(servis_, &AnytypeServisi::sahipBelli, this, [this, nesil](const QString& ek) {
        if (nesil != nesil_)
            return;
        onayAnahtari_ = ONAY_ANAHTARI + ek;
        const bool onayli = ayarDosyasi()->value(onayAnahtari_, true).toBool();
        servis_->onayAyarla(onayli);
        if (std::exchange(ifadeOnaylandi_, onayli) != onayli)
            emit ifadeOnayiDegisti();
    });
    connect(servis_, &AnytypeServisi::kuruluDegisti, this, [this, nesil](bool k) {
        if (nesil != nesil_)
            return;
        const bool yenidenOnce = ifadeYenidenGirilmeli();
        kurulu_ = k;
        kuruluBelli_ = true;
        if (std::exchange(acilamiyor_, false))
            sonHataAyarla({});
        emit kuruluDegisti();
        gostergeyiGuncelle();
        if (yenidenOnce != ifadeYenidenGirilmeli())
            emit ifadeSaklamasiDegisti();
        if (!k)
            kararVer();   // Anytype yok: tek cihaz denetimi yok, karar beklenmez
    });
    connect(servis_, &AnytypeServisi::acilamadi, this, [this, nesil](const QString& neden) {
        if (nesil == nesil_)
            acilamadiAyarla(neden);
    });
    servisOturumunuBagla(servis_);
    connect(servis_, &AnytypeServisi::ifadeSaklamasi, this, [this, nesil](bool kalici, bool yenidenGir) {
        if (nesil == nesil_)
            ifadeSaklamasiAyarla(kalici, yenidenGir);
    });
    connect(servis_, &AnytypeServisi::motorSurumuBelli, this, [this, nesil](const QString& s) {
        if (nesil != nesil_ || motorSurumu_ == s)
            return;
        motorSurumu_ = s;
        emit motorSurumuDegisti();
    });
    connect(servis_, &AnytypeServisi::yeniIfade, this, [this, nesil](const QString& i) {
        if (nesil == nesil_)
            ifadeGeldi(i);
    });
    connect(servis_, &AnytypeServisi::kapanmaIstendi, this, [this, nesil](const QString& ad) {
        if (nesil == nesil_)
            emit kapanmaIstendi(ad);
    });
    connect(servis_, &AnytypeServisi::kapanisHazir, this, [this, nesil] {
        if (nesil == nesil_)
            emit kapanisHazir();
    });
    connect(servis_, &AnytypeServisi::hata, this, [this, nesil](const QString& m) {
        if (nesil != nesil_)
            return;
        // Arapça yazı tipi seçeneğinin hatası (durumu hemen önce geldi) kendi satırında durur; çalışma hatasını ezmez.
        if (m != arapcaYaziTipiHatasi_)
            sonHataAyarla(m);
        emit hataOlustu(m);
    });
    connect(servis_, &AnytypeServisi::arapcaYaziTipiDurumu, this,
        [this, nesil](bool acik, const QString& uygulama, const QString& h) {
            if (nesil == nesil_)
                arapcaYaziTipiDurumuAyarla(acik, uygulama, h);
        });
    connect(servis_, &AnytypeServisi::notlarDegisti, this, [this, nesil](const QString& kitap, const QStringList& anahtarlar) {
        if (nesil == nesil_)
            emit notlarDegisti(kitap, anahtarlar);
    });
    connect(servis_, &AnytypeServisi::sozlukDisaridanYazildi, this, [this, nesil](const QStringList& notlar) {
        if (nesil == nesil_)
            emit sozlukDisaridanYazildi(notlar);
    });
    connect(servis_, &AnytypeServisi::kelimeSaltOkunurlarDegisti, this, [this, nesil](const QStringList& notlar) {
        if (nesil == nesil_)
            kelimeSaltOkunurAyarla(notlar);
    });
    connect(servis_, &AnytypeServisi::defterDegisti, this, [this, nesil](const QString& kitap) {
        if (nesil == nesil_)
            emit defterDegisti(kitap);
    });
    // Görev 9 (K11): kelime sayfalarının durumu (Lügat panelinin noktası).
    connect(servis_, &AnytypeServisi::isDurumu, this, [this, nesil](const QString& tur, const QString& anahtar, const QString& durum) {
        if (nesil == nesil_ && tur == KELIME_SAYFASI_ISI)
            kelimeDurumuAyarla(anahtar, durum);
    });
    connect(servis_, &AnytypeServisi::kelimeDurumlari, this, [this, nesil](const QVariantMap& m) {
        if (nesil != nesil_)
            return;
        QHash<QString, QString> h;
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            h.insert(it.key(), it.value().toString());
        kelimeDurumlariniAyarla(h);
    });
    connect(servis_, &AnytypeServisi::aktarimDegisti, this, [this, nesil](int biten, int toplam) {
        if (nesil == nesil_)
            aktarimAyarla(biten, toplam);
    });
    connect(servis_, &AnytypeServisi::kelimeAktarimDegisti, this, [this, nesil](int biten, int toplam) {
        if (nesil == nesil_)
            kelimeAktarimAyarla(biten, toplam);
    });
    connect(servis_, &AnytypeServisi::aktarimBeklemesi, this, [this, nesil](int durum) {
        if (nesil == nesil_)
            beklemeAyarla(durum);
    });
    connect(servis_, &AnytypeServisi::alanDurumu, this, [this, nesil](int sorun, bool ikiAlan) {
        if (nesil == nesil_)
            alanAyarla(sorun, ikiAlan);
    });
    connect(servis_, &AnytypeServisi::cevrimdisiDegisti, this, [this, nesil](bool c) {
        if (nesil == nesil_)
            cevrimdisiAyarla(c);
    });
    connect(servis_, &AnytypeServisi::bekleyenDegisti, this, [this, nesil](int bekleyen, qint64 son, int bekletilen) {
        if (nesil == nesil_)
            bekleyenAyarla(bekleyen, son, bekletilen);
    });
    connect(servis_, &AnytypeServisi::bekleyenKelimeDegisti, this, [this, nesil](int n) {
        if (nesil == nesil_)
            bekleyenKelimeAyarla(n);
    });
    connect(servis_, &AnytypeServisi::yuklenmemisDegisti, this, [this, nesil](int n) {
        if (nesil == nesil_)
            yuklenmemisAyarla(n);
    });
    connect(servis_, &AnytypeServisi::ciftUyarilariDegisti, this, [this, nesil](const QStringList& l) {
        if (nesil == nesil_)
            ciftUyarilariAyarla(l);
    });
    connect(servis_, &AnytypeServisi::kelimeBeklemesiDegisti, this, [this, nesil](bool b) {
        if (nesil == nesil_)
            kelimeBeklemesiAyarla(b);
    });
    connect(servis_, &AnytypeServisi::yazmaKapisiDegisti, this, [this, nesil](int neden) {
        if (nesil == nesil_)
            yazmaKapisiAyarla(neden);
    });
    connect(servis_, &AnytypeServisi::cikisBeklemesiDegisti, this, [this, nesil](bool bekliyor, int kalan) {
        if (nesil != nesil_)
            return;
        // Bekleme gönderip çıkışla bitti: cikis()'ın vekildeki işleri (bırakılan bekleme çıkış değildir).
        if (!bekliyor && cikisBekleniyor_ && !cikisBirakildi_ && kalan == 0) {
            sonHataAyarla({});
            ifadeOnayiAyarla(true);
        }
        if (cikisBirakildi_ && bekliyor)
            return;   // "Vazgeç"ten önce yola çıkmış eski yayın
        cikisBeklemesiAyarla(bekliyor, kalan);
    });
    for (const auto& [tur, isleyici] : std::as_const(bekleyenIsleyiciler_))
        servis_->isleyiciEkle(tur, isleyici);
    is_->start();
    AnytypeServisi* s = servis_;
    QMetaObject::invokeMethod(s, &AnytypeServisi::baslat, Qt::QueuedConnection);
    sirasiyla([durum = okurCekmesi_](AnytypeServisi* sv) { sv->okurCekmesiAyarla(durum); });
}

QThread* AnytypeVekili::servisiBirak()
{
    ++nesil_;
    AnytypeServisi* s = servis_;
    s->kapanisIste();   // yeni iş başlamaz; süren iş bitince kapat() işler
    QMetaObject::invokeMethod(s, &AnytypeServisi::kapat, Qt::QueuedConnection);
    servis_ = nullptr;
    return std::exchange(is_, nullptr);
}

void AnytypeVekili::durdur()
{
    QThread* t = is_ ? servisiBirak() : std::exchange(kapanan_, nullptr);   // yenilenirken yalnız eskisi vardır
    if (!t)
        return;
    if (!t->wait(QDeadlineTimer(KAPANIS_MS))) {
        qCWarning(lcAnytypeVekili) << "Anytype iş parçacığı" << KAPANIS_MS
                                   << "ms içinde bitmedi; bırakılıyor (motor yaşam hattıyla kendi kapanır).";
        t->setParent(nullptr);   // çalışan QThread silinemez
    } else {
        delete t;
    }
    aynayiSifirla();
}

void AnytypeVekili::aynayiSifirla()
{
    aktarimAyarla(0, 0);
    kelimeAktarimAyarla(0, 0);
    beklemeAyarla(0);
    alanAyarla(0, false);
    cevrimdisiAyarla(false);
    yuklenmemisAyarla(0);
    ciftUyarilariAyarla({});
    kelimeDurumlariniAyarla({});
    kelimeBeklemesiAyarla(false);
    bekleyenAyarla(0, 0);
    bekleyenKelimeAyarla(0);
    yazmaKapisiAyarla(0);
    cikisBeklemesiAyarla(false, -1);
    arapcaYaziTipiDurumuAyarla(false, QStringLiteral("yok"), {});
    sonHataAyarla({});
    ifadeSaklamasiAyarla(true, false);
    oturumAyarla(QStringLiteral("serbest"), {});   // servis yokken kural: kaydeder (kapıyı kilitli bırakmayız)
    const bool durumDegisti_ = durum_ != Kurulmamis;
    const bool kuruluDegisti_ = kurulu_ || kuruluBelli_ || acilamiyor_;
    durum_ = Kurulmamis;
    kurulu_ = false;
    kuruluBelli_ = false;
    acilamiyor_ = false;
    if (durumDegisti_)
        emit durumDegisti();
    if (kuruluDegisti_)
        emit kuruluDegisti();
}

void AnytypeVekili::acilamadiAyarla(const QString& neden)
{
    sonHataAyarla(neden);
    if (!std::exchange(acilamiyor_, true))
        emit kuruluDegisti();
    gostergeyiGuncelle();
}

void AnytypeVekili::sinamaAcilamiyor(const QString& neden)
{
    sinamaDurumu(Kurulmamis, false, false, motorSurumu_);
    if (!neden.isEmpty())
        return acilamadiAyarla(neden);
    if (std::exchange(acilamiyor_, false))
        emit kuruluDegisti();
    gostergeyiGuncelle();
}

void AnytypeVekili::sirasiyla(std::function<void(AnytypeServisi*)> f)
{
    if (!servis_) {
        qCWarning(lcAnytypeVekili) << "Anytype iş parçacığı çalışmıyor; çağrı düştü.";
        return;
    }
    AnytypeServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, f = std::move(f)] { f(s); }, Qt::QueuedConnection);
}

QString AnytypeVekili::aktarimMetni() const
{
    if (kelimeAktariliyor())
        return QStringLiteral("Anytype'a aktarılıyor: kelimeler %1/%2").arg(kelimeBiten_).arg(kelimeToplam_);
    if (aktarimToplam_ <= 0) {
        if (bekleme_ == 1)
            return QStringLiteral("Anytype hesabın eşitleniyor; aktarım sonra başlayacak");
        if (bekleme_ == 2)
            return QStringLiteral("Anytype hesabın henüz eşitlenmedi; aktarım bekliyor");
        if (bekleme_ == 3)
            return QStringLiteral("Anytype'taki \"Kitaplar\" bu cihaza daha inmedi. Öbür cihazında Anytype ya da Okur'u açık tut.");
        return {};
    }
    return QStringLiteral("Anytype'a aktarılıyor: %1/%2 kitap").arg(aktarimBiten_).arg(aktarimToplam_);
}

void AnytypeVekili::beklemeAyarla(int durum)
{
    if (bekleme_ == durum)
        return;
    bekleme_ = durum;
    emit aktarimDegisti();
}

void AnytypeVekili::alanAyarla(int sorun, bool ikiAlan)
{
    if (alanSorunu_ == sorun && ikiAlan_ == ikiAlan)
        return;
    alanSorunu_ = sorun;
    ikiAlan_ = ikiAlan;
    emit alanDegisti();
}

void AnytypeVekili::alaniYenidenAra()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("alaniYenidenAra"), {});
    sirasiyla([](AnytypeServisi* s) { s->alaniYenidenAra(); });
}

void AnytypeVekili::yeniAlanAc()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("yeniAlanAc"), {});
    sirasiyla([](AnytypeServisi* s) { s->yeniAlanAc(); });
}

void AnytypeVekili::kelimeAktarimAyarla(int biten, int toplam)
{
    if (kelimeBiten_ == biten && kelimeToplam_ == toplam)
        return;
    kelimeBiten_ = biten;
    kelimeToplam_ = toplam;
    emit aktarimDegisti();
}

void AnytypeVekili::aktarimAyarla(int biten, int toplam)
{
    if (aktarimBiten_ == biten && aktarimToplam_ == toplam)
        return;
    aktarimBiten_ = biten;
    aktarimToplam_ = toplam;
    emit aktarimDegisti();
}

void AnytypeVekili::kayitlarDegisti()
{
    if (servis_)
        sirasiyla([](AnytypeServisi* s) { s->kayitlarDegisti(); });
}

void AnytypeVekili::okumaDegisti()
{
    if (servis_)
        sirasiyla([](AnytypeServisi* s) { s->okumaDegisti(); });
}

void AnytypeVekili::kitapKapandi(const QString& kitap)
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("kitapKapandi"), kitap);
    if (servis_)
        sirasiyla([kitap](AnytypeServisi* s) { s->kitapKapandi(kitap); });
}

void AnytypeVekili::defterAcildi(const QString& kitap)
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("defterAcildi"), kitap);
    if (servis_)
        sirasiyla([kitap](AnytypeServisi* s) { s->kitapCek(kitap); });
}

void AnytypeVekili::kelimeCek(const QString& katliAnahtar)
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("kelimeCek"), katliAnahtar);
    if (servis_ && !katliAnahtar.isEmpty())
        sirasiyla([katliAnahtar](AnytypeServisi* s) { s->kelimeCek(katliAnahtar); });
}

bool AnytypeVekili::kapiAcik()
{
    return qEnvironmentVariable("KELAM_ANYTYPE_KAPI") != QLatin1String("0");
}

void AnytypeVekili::sinamaDurumu(Durum durum, bool kurulu, bool kuruluBelli, const QString& motorSurumu)
{
    if (motorSurumu_ != motorSurumu) {
        motorSurumu_ = motorSurumu;
        emit motorSurumuDegisti();
    }
    const bool kuruluFarkli = kurulu_ != kurulu || kuruluBelli_ != kuruluBelli;
    const bool yenidenOnce = ifadeYenidenGirilmeli();
    kurulu_ = kurulu;
    kuruluBelli_ = kuruluBelli;
    if (kuruluFarkli)
        emit kuruluDegisti();
    if (yenidenOnce != ifadeYenidenGirilmeli())
        emit ifadeSaklamasiDegisti();
    if (durum_ != durum) {
        durum_ = durum;
        emit durumDegisti();
    }
}

// Oturum durumu: kaydediyor değişirse veri servisinin yazım kapısı HEMEN (aynı GUI turunda, sinyalden önce) ayarlanır;
// kaydediyorDegisti'yi dinleyen okuyucunun konum yazımı böylece açık kapıyı görür.
void AnytypeVekili::oturumAyarla(const QString& durum, const QString& ad, bool devralindi)
{
    const bool onceki = kaydediyor();
    const bool calisiyor = QCoreApplication::instance() && !QCoreApplication::closingDown();
    if (onceki && !kaydeden(durum, durum == QLatin1String("kapatiliyor") && devralindi) && calisiyor)
        emit kaydetmeBitiyor();
    const bool farkli = oturumDurumu_ != durum || baskaCihazAdi_ != ad;
    oturumDurumu_ = durum;
    baskaCihazAdi_ = ad;
    devralindi_ = durum == QLatin1String("kapatiliyor") && devralindi;
    const bool simdiki = kaydediyor();
    // Uygulama yıkılırken (yıkıcı → durdur) veri vekiline dokunulmaz: tekil çoktan gitmiş olabilir.
    if (onceki != simdiki && calisiyor)
        VeriVekili::ornek()->kaydetmeAyarla(simdiki, !simdiki);
    if (farkli || onceki != simdiki)
        emit oturumDegisti();
    if (onceki != simdiki)
        emit kaydediyorDegisti();
}

void AnytypeVekili::sinamaOturum(const QString& durum, const QString& baskaCihazAdi, bool devralindi)
{
    oturumAyarla(durum, baskaCihazAdi, devralindi);
    kararVer();
}

void AnytypeVekili::kararBekle(int sinirMs)
{
    const bool vardi = oturumKarari_;
    oturumKarari_ = false;
    kararSaati_->start(std::max(0, sinirMs));
    if (vardi)
        emit oturumKarariDegisti();   // özelliğe bağlı QML bayat kalmasın (k5-ileri m-a)
}

// Servisin oturum sinyalleri (baslat ve sınamalar): servis aynı nesildeyken oturum durumu ve ilk denetimin kararı.
void AnytypeVekili::servisOturumunuBagla(AnytypeServisi* s)
{
    const quint64 nesil = nesil_;
    connect(s, &AnytypeServisi::oturumKarariVerildi, this, [this, nesil] {
        if (nesil == nesil_)
            kararVer();
    });
    connect(s, &AnytypeServisi::oturumDegisti, this, [this, nesil](int durum, const QString& ad, bool devralindi) {
        if (nesil == nesil_)
            servisOturumu(durum, ad, devralindi);
    });
}

void AnytypeVekili::servisOturumu(int durum, const QString& ad, bool devralindi)
{
    using D = anytype::OturumDenetcisi::Durum;
    QString d;
    switch (static_cast<D>(durum)) {
    case D::Belirsiz:   // servis yayınlamaz; yine de gelirse kaydeden kip (yerel kapı açık, Karar P10)
    case D::Serbest: d = QStringLiteral("serbest"); break;
    case D::Kaydetmiyor: d = QStringLiteral("kaydetmiyor"); break;
    case D::Bekleniyor: d = QStringLiteral("bekleniyor"); break;
    case D::YanitYok: d = QStringLiteral("yanitYok"); break;
    case D::Kapatiliyor: d = QStringLiteral("kapatiliyor"); break;
    }
    oturumAyarla(d, ad, devralindi);
    kararVer();
}

void AnytypeVekili::kararVer()
{
    kararSaati_->stop();
    if (oturumKarari_)
        return;
    oturumKarari_ = true;
    emit oturumKarariDegisti();
}

// Adı bilinmeyen öbür cihaz "Okur … cihazında" sözünde (telefondaki OturumMetinleri.ad).
static QString cihazSozu(const QString& ad)
{
    return ad.trimmed().isEmpty() ? QStringLiteral("başka bir") : ad;
}

QString AnytypeVekili::acikCihazAdi() const
{
    return kaydediyor() ? QString() : cihazSozu(baskaCihazAdi_);
}

QString AnytypeVekili::kaydetmiyorMetni(const QString& durum, const QString& cihazAdi)
{
    const QString ozne = cihazAdi.trimmed().isEmpty() ? QStringLiteral("Öbür cihaz") : cihazAdi;
    if (durum == QLatin1String("bekleniyor"))
        return ozne + QStringLiteral(" kapatılıyor…");
    if (durum == QLatin1String("yanitYok"))
        return ozne + QStringLiteral(" yanıt vermiyor (uykuda ya da çevrimdışı olabilir).");
    return QStringLiteral("Bu oturum kaydedilmiyor — Okur ") + cihazSozu(cihazAdi) + QStringLiteral(" cihazında açık.");
}

void AnytypeVekili::kapatmaIste()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("kapatmaIste"), {});
    sirasiyla([](AnytypeServisi* s) { s->kapatmaIste(); });
}

void AnytypeVekili::yineDeKaydet()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("yineDeKaydet"), {});
    sirasiyla([](AnytypeServisi* s) { s->yineDeKaydet(); });
}

void AnytypeVekili::girisYap(const QString& ifade)
{
    ifadeOnayiAyarla(true);   // ifadeyi kullanıcı kendisi yazdı: yeniden gösterilecek bir şey yok
    sonHataAyarla({});
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("girisYap"), ifade);
    sirasiyla([ifade](AnytypeServisi* s) { s->girisYap(ifade); });
}

void AnytypeVekili::hesapOlustur()
{
    // Hesap oluşmadan önce: ifade sırda saklanıp ekrana gelmeden uygulama çökerse kelimeler yeniden gösterilsin.
    // Hesap hiç oluşmazsa kurulu false kalır, kapı yalnız kurulu'ya bakar: bir şey değişmez.
    ifadeOnayiAyarla(false);
    sonHataAyarla({});
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("hesapOlustur"), {});
    sirasiyla([](AnytypeServisi* s) { s->hesapOlustur(); });
}

void AnytypeVekili::yenidenDene()
{
    sonHataAyarla({});
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("yenidenDene"), {});
    sirasiyla([](AnytypeServisi* s) { s->yenidenDene(); });
}

void AnytypeVekili::kurulumuBirak()
{
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("kurulumuBirak"), {});
    sirasiyla([](AnytypeServisi* s) { s->kurulumuBirak(); });
}

void AnytypeVekili::cikis()
{
    sonHataAyarla({});
    ifadeOnayiAyarla(true);
    if (sinamaKancasi_)
        return sinamaKancasi_(QStringLiteral("cikis"), {});
    sirasiyla([](AnytypeServisi* s) { s->cikis(); });
}

void AnytypeVekili::defterNotuYazildi(const QString& kitap, const QString& anahtar, const QString& metin)
{
    if (sinamaKancasi_)
        return sinamaKancasi_(NOT_YAZ_ISI, anahtar + QLatin1Char('|') + metin);
    if (servis_)
        isEkle({NOT_YAZ_ISI, anahtar, QJsonObject{{QStringLiteral("metin"), metin}, {QStringLiteral("kitap"), kitap}}});
}

void AnytypeVekili::kelimeNotuDegisti(const QString& katliAnahtar)
{
    if (servis_)
        sirasiyla([katliAnahtar](AnytypeServisi* s) { s->kelimeNotuDegisti(katliAnahtar); });
}

void AnytypeVekili::isEkle(const AnytypeIsi& is)
{
    sirasiyla([is](AnytypeServisi* s) { s->isEkle(is); });
}

void AnytypeVekili::isleyiciEkle(const QString& tur, AnytypeServisi::Isleyici isleyici)
{
    bekleyenIsleyiciler_.append({tur, isleyici});
    if (servis_)
        servis_->isleyiciEkle(tur, std::move(isleyici));
}

}  // namespace kelam
