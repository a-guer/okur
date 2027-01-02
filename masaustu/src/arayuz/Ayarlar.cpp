#include "arayuz/Ayarlar.h"

#include "arayuz/OkumaOlculeri.h"
#include "arayuz/Tema.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/hesap/KayitIzinleri.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/kitaplarim/GrupKitaplari.h"

#include <QJSEngine>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace kelam {

namespace {

const QString GRUP = QStringLiteral("gorunum/");
const QString METIN_GENISLIGI = QStringLiteral("gorunum/metinGenisligi");
const QString SAYFA_GENISLIGI = QStringLiteral("gorunum/sayfaGenisligi");   // eski sürümlerin anahtarı
const QString SOZLUK_ONAY = QStringLiteral("sozluk/onaySurumu");
const QString SOZLUK_KAPALI = QStringLiteral("sozluk/kapali");
const QString HESAP_ONAY = QStringLiteral("hesap/onaySurumu");
const QString NOT_PAYLASIMI = QStringLiteral("hesap/notPaylasimi");
const QString CANLI_ONAY = QStringLiteral("hesap/canliPaylasimOnaySurumu");
const QString SON_PAYLASIM_ADI = QStringLiteral("kitap/sonPaylasimAdi");
const QString IPUCU_KAPANDI = QStringLiteral("kitap/ipucuKapandi");

int tamsayi(const QVariant& v, int varsayilan)
{
    bool tamam = false;
    const int d = v.toInt(&tamam);
    return tamam ? d : varsayilan;
}

// Kayıtlı sütun genişliği. Yeni anahtar, eskisiyle çelişmiyorsa (yazarken ikisi birlikte yazılır); çelişiyorsa genişlik
// sonradan eski sürümde değiştirilmiştir. İkisi de yoksa Otomatik.
int metinGenisligiOku(const QSettings& a)
{
    const int yeni = tamsayi(a.value(METIN_GENISLIGI), okuma_olculeri::TAM - 1);
    const int eski = tamsayi(a.value(SAYFA_GENISLIGI), -1);
    const bool eskiVar = eski >= 0 && eski <= 2;
    if (okuma_olculeri::gecerli(yeni) && (!eskiVar || okuma_olculeri::basamak(yeni) == eski))
        return yeni;
    return eskiVar ? okuma_olculeri::basamakOlcusu(eski) : okuma_olculeri::OTOMATIK;
}

const QString KAYIT = QStringLiteral("kayit");

// Hesap kodu tek anahtar parçası olsun diye kaçışlanır.
QHash<QString, KayitIzni> kayitIzinleriniOku(QSettings& a)
{
    QHash<QString, KayitIzni> sonuc;
    a.beginGroup(KAYIT);
    for (const QString& grup : a.childGroups()) {
        const auto sayi = [&](const char* ad) { return std::max(0, tamsayi(a.value(grup + QLatin1String(ad)), 0)); };
        sonuc.insert(QUrl::fromPercentEncoding(grup.toLatin1()),
                     KayitIzni{sayi("/sorulan"), sayi("/kapatilan"),
                               {a.value(grup + QStringLiteral("/sure"), false).toBool(), sayi("/sureKapatma"), sayi("/sureSilinen")},
                               {a.value(grup + QStringLiteral("/hata"), false).toBool(), sayi("/hataKapatma"), sayi("/hataSilinen")}});
    }
    a.endGroup();
    return sonuc;
}

// Döner: diske yazıldı. a yeni kurulmuş olmalı: status() ilk hatayı nesne ömrünce tutar.
bool kayitIzniniYaz(QSettings& a, const QString& hesap, const KayitIzni& i)
{
    a.beginGroup(KAYIT + u'/' + QString::fromLatin1(QUrl::toPercentEncoding(hesap)));
    a.setValue(QStringLiteral("sorulan"), i.sorulan);
    a.setValue(QStringLiteral("kapatilan"), i.kapatilan);
    a.setValue(QStringLiteral("sure"), i.sure.acik);
    a.setValue(QStringLiteral("sureKapatma"), i.sure.kapatma);
    a.setValue(QStringLiteral("sureSilinen"), i.sure.silinen);
    a.setValue(QStringLiteral("hata"), i.hata.acik);
    a.setValue(QStringLiteral("hataKapatma"), i.hata.kapatma);
    a.setValue(QStringLiteral("hataSilinen"), i.hata.silinen);
    a.endGroup();
    a.sync();   // geri alınan izin çökmeyle geri gelmesin
    return a.status() == QSettings::NoError;
}

} // namespace

Ayarlar* Ayarlar::ornek()
{
    static Ayarlar* ayarlar = new Ayarlar(QString());
    return ayarlar;
}

Ayarlar* Ayarlar::create(QQmlEngine*, QJSEngine*)
{
    Ayarlar* a = ornek();
    QJSEngine::setObjectOwnership(a, QJSEngine::CppOwnership);
    return a;
}

Ayarlar::Ayarlar(const QString& dosya, QObject* ebeveyn) : QObject(ebeveyn), ayar_(ayarDosyasi(dosya))
{
    const int kip = tamsayi(ayar_->value(GRUP + QStringLiteral("temaKipi")), 2);
    temaKipi_ = kip >= 0 && kip <= 2 ? kip : 2;
    const int yazi = tamsayi(ayar_->value(GRUP + QStringLiteral("kitapYazisi")), 2);
    kitapYazisi_ = yazi >= 0 && yazi <= 2 ? yazi : 2;
    const int okuma = tamsayi(ayar_->value(GRUP + QStringLiteral("okumaTemasi")), -1);
    okumaTemasi_ = okuma >= 0 && okuma < OkuyucuPaleti::SAYI ? okuma : -1;
    punto_ = puntoSinirla(tamsayi(ayar_->value(GRUP + QStringLiteral("punto")), 19));
    bool tamam = false;
    const double satir = ayar_->value(GRUP + QStringLiteral("satir")).toDouble(&tamam);
    satir_ = tamam ? satirSinirla(satir) : 1.85;
    ikiYana_ = ayar_->value(GRUP + QStringLiteral("ikiYana"), true).toBool();
    metinGenisligi_ = metinGenisligiOku(*ayar_);
    kagitDokusu_ = ayar_->value(GRUP + QStringLiteral("kagitDokusu"), false).toBool();
    ciftSayfa_ = ayar_->value(GRUP + QStringLiteral("ciftSayfa"), false).toBool();
    boyama_ = ayar_->value(GRUP + QStringLiteral("boyama"), true).toBool();
    solma_ = ayar_->value(GRUP + QStringLiteral("solma"), false).toBool();
    sozlukOnaySurumu_ = std::max(0, tamsayi(ayar_->value(SOZLUK_ONAY), 0));
    sozlukKapali_ = ayar_->value(SOZLUK_KAPALI, false).toBool();
    hesapOnaySurumu_ = std::max(0, tamsayi(ayar_->value(HESAP_ONAY), 0));
    notPaylasimi_ = ayar_->value(NOT_PAYLASIMI, true).toBool();
    canliPaylasimOnaySurumu_ = std::max(0, tamsayi(ayar_->value(CANLI_ONAY), 0));
    sonPaylasimAdi_ = paylasimAdi(ayar_->value(SON_PAYLASIM_ADI).toString());
    kitaplarimIpucuKapandi_ = ayar_->value(IPUCU_KAPANDI, false).toBool();
    // Kendi QSettings'iyle: gönderici biten silmeyi arkadan yazar (aynı dosyaya ayrı nesneler iş parçacığı güvenlidir).
    kayitIzinleri_ = std::make_shared<KayitIzinleri>(
        kayitIzinleriniOku(*ayar_), [dosya](const QString& hesap, const KayitIzni& i) {
            // İkinci deneme: dosyadaki bozuk satır da hata sayılır, ama ilk yazım onu düzeltmiştir.
            return kayitIzniniYaz(*ayarDosyasi(dosya), hesap, i) || kayitIzniniYaz(*ayarDosyasi(dosya), hesap, i);
        });
}

Ayarlar::~Ayarlar() = default;

int Ayarlar::puntoSinirla(int punto) { return std::clamp(punto, PUNTO_EN_AZ, PUNTO_EN_COK); }

double Ayarlar::satirSinirla(double satir)
{
    if (!std::isfinite(satir))
        return 1.85;
    const double adimli = std::round(satir / SATIR_ADIM) / std::round(1 / SATIR_ADIM);
    return std::clamp(adimli, SATIR_EN_AZ, SATIR_EN_COK);
}

void Ayarlar::yaz(const QString& anahtar, const QVariant& deger)
{
    tamYaz(GRUP + anahtar, deger);
}

void Ayarlar::tamYaz(const QString& tamAnahtar, const QVariant& deger)
{
    ayar_->setValue(tamAnahtar, deger);
    emit degisti();
}

void Ayarlar::temaKipiAyarla(int kip)
{
    if (kip < 0 || kip > 2 || kip == temaKipi_)
        return;
    temaKipi_ = kip;
    yaz(QStringLiteral("temaKipi"), kip);
}

void Ayarlar::okumaTemasiAyarla(int tema)
{
    if (tema < -1 || tema >= OkuyucuPaleti::SAYI || tema == okumaTemasi_)
        return;
    okumaTemasi_ = tema;
    yaz(QStringLiteral("okumaTemasi"), tema);
}

void Ayarlar::temaKipiSec(int kip)
{
    if (kip < 0 || kip > 2 || (kip == temaKipi_ && okumaTemasi_ == -1))
        return;
    temaKipi_ = kip;
    okumaTemasi_ = -1;
    ayar_->setValue(GRUP + QStringLiteral("temaKipi"), kip);
    yaz(QStringLiteral("okumaTemasi"), -1);
}

void Ayarlar::kitapYazisiAyarla(int yazi)
{
    if (yazi < 0 || yazi > 2 || yazi == kitapYazisi_)
        return;
    kitapYazisi_ = yazi;
    yaz(QStringLiteral("kitapYazisi"), yazi);
}

void Ayarlar::puntoAyarla(int punto)
{
    punto = puntoSinirla(punto);
    if (punto == punto_)
        return;
    punto_ = punto;
    yaz(QStringLiteral("punto"), punto);
}

void Ayarlar::satirAyarla(double satir)
{
    satir = satirSinirla(satir);
    if (satir == satir_)
        return;
    satir_ = satir;
    yaz(QStringLiteral("satir"), satir);
}

void Ayarlar::ikiYanaAyarla(bool acik)
{
    if (acik == ikiYana_)
        return;
    ikiYana_ = acik;
    yaz(QStringLiteral("ikiYana"), acik);
}

int Ayarlar::sayfaGenisligi() const { return okuma_olculeri::basamak(metinGenisligi_); }

int Ayarlar::metinOlcusu() const
{
    return metinGenisligi_ == okuma_olculeri::OTOMATIK ? okuma_olculeri::NORMAL
           : metinGenisligi_ == okuma_olculeri::TAM    ? okuma_olculeri::EN_COK
                                                       : metinGenisligi_;
}

void Ayarlar::metinGenisligiAyarla(int genislik)
{
    if (!okuma_olculeri::gecerli(genislik))
        return;
    const bool degisen = genislik != metinGenisligi_;
    // Aynı değer de ilk seçişte yazılır: Otomatik açılan kullanıcının Otomatik'e basması seçimdir.
    if (!degisen && tamsayi(ayar_->value(METIN_GENISLIGI), okuma_olculeri::TAM - 1) == genislik)
        return;
    metinGenisligi_ = genislik;
    ayar_->setValue(METIN_GENISLIGI, genislik);
    ayar_->setValue(SAYFA_GENISLIGI, okuma_olculeri::basamak(genislik));
    if (degisen)
        emit degisti();
}

void Ayarlar::sayfaGenisligiAyarla(int basamak)
{
    if (basamak >= 0 && basamak <= 2)
        metinGenisligiAyarla(okuma_olculeri::basamakOlcusu(basamak));
}

void Ayarlar::kagitDokusuAyarla(bool acik)
{
    if (acik == kagitDokusu_)
        return;
    kagitDokusu_ = acik;
    yaz(QStringLiteral("kagitDokusu"), acik);
}

void Ayarlar::ciftSayfaAyarla(bool acik)
{
    if (acik == ciftSayfa_)
        return;
    ciftSayfa_ = acik;
    yaz(QStringLiteral("ciftSayfa"), acik);
}

void Ayarlar::solmaAyarla(bool acik)
{
    if (acik == solma_)
        return;
    solma_ = acik;
    yaz(QStringLiteral("solma"), acik);
}

void Ayarlar::boyamaAyarla(bool acik)
{
    if (acik == boyama_)
        return;
    boyama_ = acik;
    yaz(QStringLiteral("boyama"), acik);
}

void Ayarlar::sozlukOnaySurumuAyarla(int surum)
{
    surum = std::max(0, surum);
    if (surum == sozlukOnaySurumu_)
        return;
    sozlukOnaySurumu_ = surum;
    tamYaz(SOZLUK_ONAY, surum);
}

void Ayarlar::hesapOnaySurumuAyarla(int surum)
{
    surum = std::max(0, surum);
    if (surum == hesapOnaySurumu_)
        return;
    hesapOnaySurumu_ = surum;
    tamYaz(HESAP_ONAY, surum);
}

bool Ayarlar::canliPaylasim() const
{
    return canliPaylasimOnaySurumu_ >= CanliPaylasimMetinleri::SURUM;
}

void Ayarlar::notPaylasimiAyarla(bool acik)
{
    if (acik == notPaylasimi_)
        return;
    notPaylasimi_ = acik;
    tamYaz(NOT_PAYLASIMI, acik);
}

void Ayarlar::canliPaylasimOnaySurumuAyarla(int surum)
{
    surum = std::max(0, surum);
    if (surum == canliPaylasimOnaySurumu_)
        return;
    canliPaylasimOnaySurumu_ = surum;
    tamYaz(CANLI_ONAY, surum);
}

void Ayarlar::canliPaylasimAyarla(bool acik)
{
    if (acik == canliPaylasim())
        return;
    canliPaylasimOnaySurumuAyarla(acik ? CanliPaylasimMetinleri::SURUM : 0);
}

void Ayarlar::sozlukKapaliAyarla(bool kapali)
{
    if (kapali == sozlukKapali_)
        return;
    sozlukKapali_ = kapali;
    tamYaz(SOZLUK_KAPALI, kapali);
}

QString Ayarlar::notTaslagi(const QString& kitap) const
{
    return kitap.isEmpty() ? QString() : ayar_->value(QStringLiteral("notTaslaklari/") + kitap).toString();
}

void Ayarlar::notTaslagiYaz(const QString& kitap, const QString& metin)
{
    if (kitap.isEmpty())
        return;
    const QString anahtar = QStringLiteral("notTaslaklari/") + kitap;
    if (metin.trimmed().isEmpty()) {
        if (!ayar_->contains(anahtar))
            return;
        ayar_->remove(anahtar);
        emit degisti();
    } else {
        tamYaz(anahtar, metin);
    }
}

bool Ayarlar::taranmisGosterildi(const QString& kitap) const
{
    return !kitap.isEmpty() && ayar_->value(QStringLiteral("taranmisGosterildi/") + kitap, false).toBool();
}

void Ayarlar::taranmisGosterildiYaz(const QString& kitap)
{
    if (kitap.isEmpty() || taranmisGosterildi(kitap))
        return;
    tamYaz(QStringLiteral("taranmisGosterildi/") + kitap, true);
}

void Ayarlar::taranmisGosterildiSil(const QString& kitap)
{
    const QString anahtar = QStringLiteral("taranmisGosterildi/") + kitap;
    if (!ayar_->contains(anahtar))
        return;
    ayar_->remove(anahtar);
    emit degisti();
}

void Ayarlar::notTaslaklariniSuz(const QSet<QString>& kitaplar)
{
    ayar_->beginGroup(QStringLiteral("notTaslaklari"));
    const QStringList hepsi = ayar_->childKeys();
    bool silindi = false;
    for (const QString& k : hepsi)
        if (k.startsWith(u"u-") && !kitaplar.contains(k)) {   // külliyat taslağı kayıt listesine bağlı değil (m6)
            ayar_->remove(k);
            silindi = true;
        }
    ayar_->endGroup();
    if (silindi) {
        ayar_->sync();
        emit degisti();
    }
}

void Ayarlar::notTaslaklariniSil()
{
    notTaslaklariniSuz({});
}

QHash<QString, QString> Ayarlar::notTaslaklari() const
{
    QHash<QString, QString> l;
    ayar_->beginGroup(QStringLiteral("notTaslaklari"));
    for (const QString& k : ayar_->childKeys())
        if (const QString m = ayar_->value(k).toString(); !m.trimmed().isEmpty())
            l.insert(k, m);
    ayar_->endGroup();
    return l;
}

void Ayarlar::notTaslaklariniHepsiniSil()
{
    ayar_->beginGroup(QStringLiteral("notTaslaklari"));
    const bool vardi = !ayar_->childKeys().isEmpty();
    ayar_->remove(QString());
    ayar_->endGroup();
    if (vardi) {
        ayar_->sync();
        emit degisti();
    }
}

void Ayarlar::sonPaylasimAdiAyarla(const QString& ad)
{
    const QString yeni = paylasimAdi(ad);
    if (yeni == sonPaylasimAdi_)
        return;
    sonPaylasimAdi_ = yeni;
    tamYaz(SON_PAYLASIM_ADI, yeni);
}

void Ayarlar::kitaplarimIpucunuKapat()
{
    if (kitaplarimIpucuKapandi_)
        return;
    kitaplarimIpucuKapandi_ = true;
    tamYaz(IPUCU_KAPANDI, true);
}

void Ayarlar::kitaplarimIpucunuSinamadaSifirla()
{
    if (!kitaplarimIpucuKapandi_ && !ayar_->contains(IPUCU_KAPANDI))
        return;
    kitaplarimIpucuKapandi_ = false;
    ayar_->remove(IPUCU_KAPANDI);
    emit degisti();
}

} // namespace kelam
