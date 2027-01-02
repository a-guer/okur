#pragma once

#include "arayuz/AnytypeVekili.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/DefterModeli.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/KitapVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/OrmanDenetleyici.h"
#include "arayuz/PlanDenetleyici.h"
#include "arayuz/ResimOnbellegi.h"
#include "arayuz/SayfaOgesi.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/kitaplarim/KitapAktarimi.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/plan/PlanAlici.h"

#include <QAccessible>
#include <QBuffer>
#include <QClipboard>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QImage>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QQmlEngine>
#include <QDateTime>
#include <QTemporaryDir>
#include <QUrl>
#include <QTextLayout>
#include <QUrl>

#include <algorithm>
#include <memory>

// Gerçek veri iş parçacığıyla QML sınaması (qml/tst_okuma.qml: yer imi yazımı, IsaretVekili): VeriVekili
// ("kelam-veri") geçici bir dizinde çalışır. Kurulum qml_test_main.cpp'deki gibi (Basic stil, yerel metin çizimi,
// uygulama yazı tipleri, sıfır ayar dosyası). QML'e KelamSinama.Sinama tekili verilir: sifirla() veri iş parçacığını
// yeni boş bir dizinle yeniden başlatır (önceki sınamanın yer imleri ve işaretleri kalmaz). Notlar sınaması
// (qml/tst_notlar.qml) için işaret ve yer imi tohumları IsaretVekili'yle yazılır (gerçek bölüm metninden, vurgu
// konumlarıyla); oncesiMs olusturmayı şimdiden o kadar geri alır. Plan sınaması (qml/tst_plan.qml):
// planlarlaSifirla() planları `durum`'a doğrudan (mühürsüz), okurun yerini, okuma kayıtlarını ve gün özetlerini
// veri iş parçacığı başlamadan depoya yazar; planDenetleyici() sabit saatli denetleyici kurar. Orman sınaması
// (qml/tst_orman.qml): tohumun ormanGunleri'si `orman_gunu` kayıtlarıdır; ormanDenetleyici() sabit saatli Orman
// denetleyicisi kurar, ormanHazirSabitle() eşitleme kapısını, ormanBugunuSabitle() bugünün hâlini sabitler.
// Kitaplarım: kitaplarimTohumla() bir `kitaplarim` kaydını eşitlemeden gelmiş gibi uygular (paketler süreç boyunca aynı
// geçici kökte; sifirla() boşaltır).
class VeriSinamasi : public QObject {
    Q_OBJECT
    Q_PROPERTY(int planIstekleri READ planIstekleri NOTIFY planIstekleriDegisti)

public:
    VeriSinamasi()
    {
        connect(kelam::VeriVekili::ornek(), &kelam::VeriVekili::planlarIstendi, this, [this] {
            ++planIstekleri_;
            emit planIstekleriDegisti();
        });
        // main.cpp'deki gibi: Defter'de yazılan not kayda girince Anytype işi.
        connect(kelam::VeriVekili::ornek(), &kelam::VeriVekili::defterNotuYazildi, kelam::AnytypeVekili::ornek(),
                &kelam::AnytypeVekili::defterNotuYazildi);
        // Dış bağlantı (Görev 9): QDesktopServices::openUrl tarayıcı açmaz, adres acilanAdresler'e yazılır.
        for (const char* sema : ACILAN_SEMALAR)
            QDesktopServices::setUrlHandler(QString::fromLatin1(sema), this, "adresAcildi");
    }
    ~VeriSinamasi() override
    {
        for (const char* sema : ACILAN_SEMALAR)
            QDesktopServices::unsetUrlHandler(QString::fromLatin1(sema));
    }

    // QDesktopServices::openUrl ile açılan adresler (sifirla boşaltır).
    Q_INVOKABLE QStringList acilanAdresler() const { return acilanAdresler_; }
    Q_INVOKABLE void acilanAdresleriTemizle() { acilanAdresler_.clear(); }

    // Tohumlanmış Kitaplarım paketinin parça (chunks/*.json) dosyalarında `aranan`ın ilk geçtiği yeri `yeni` yapar
    // (metne katkısız `link` alanı için: metin özeti bozulmaz) ve külliyatın önbelleğinden düşürür. Bulunmazsa false.
    Q_INVOKABLE bool kitaplarimDuzenle(const QString& kimlik, const QString& aranan, const QString& yeni)
    {
        QDirIterator it(kelam::Kaynaklar::kitaplarimKoku() + u'/' + kimlik + QStringLiteral("/chunks"), {QStringLiteral("*.json")},
                        QDir::Files);
        while (it.hasNext()) {
            QFile f(it.next());
            if (!f.open(QIODevice::ReadWrite))
                return false;
            QByteArray icerik = f.readAll();
            const qsizetype i = icerik.indexOf(aranan.toUtf8());
            if (i < 0)
                continue;
            icerik.replace(i, aranan.toUtf8().size(), yeni.toUtf8());
            f.resize(0);
            f.seek(0);
            if (f.write(icerik) != icerik.size())
                return false;
            f.close();
            kelam::ortakKulliyat()->kitaplarimUnut(kimlik);
            return true;
        }
        return false;
    }

    // Çok resimli bölüm (Görev 9 I1): v2 fikstür kitabının 1. bölümüne, b_1_1'den sonra `sayi` resim bloğu eklenir
    // (resimler metne katkısızdır: metin özetleri değişmez). Varlıklar düz renkli genislik×yukseklik PNG (ilk `bozuk`
    // tanesi rastgele bayt); paket özeti yeni ağaçtan hesaplanıp kayıt "hazir" uygulanır.
    Q_INVOKABLE bool kitaplarimResimEkle(const QString& kimlik, int sayi, int genislik, int yukseklik, int bozuk = 0)
    {
        const QString fikstur = QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/") + kimlik;
        const QString hedef = kelam::Kaynaklar::kitaplarimKoku() + u'/' + kimlik;
        QDirIterator it(fikstur, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString yol = it.next();
            const QString h = hedef + yol.mid(fikstur.size());
            if (!QDir().mkpath(QFileInfo(h).path()) || (!QFile::exists(h) && !QFile::copy(yol, h)))
                return false;
            QFile::setPermissions(h, QFile::ReadOwner | QFile::WriteOwner);
        }
        QJsonArray yeniler;
        for (int i = 0; i < sayi; ++i) {
            QByteArray veri;
            if (i < bozuk) {
                veri = QCryptographicHash::hash(QByteArray::number(i), QCryptographicHash::Sha512).repeated(40);
            } else {
                QImage r(genislik, yukseklik, QImage::Format_RGB32);
                r.fill(QColor::fromHsv((i * 37) % 360, 120, 210));
                QBuffer b(&veri);
                b.open(QIODevice::WriteOnly);
                r.save(&b, "PNG");
            }
            const QString ad = QString::fromLatin1(QCryptographicHash::hash(veri, QCryptographicHash::Sha256).toHex())
                               + QStringLiteral(".png");
            QFile f(hedef + QStringLiteral("/assets/") + ad);
            if (!f.open(QIODevice::WriteOnly) || f.write(veri) != veri.size())
                return false;
            yeniler.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("b_1_%1").arg(100 + i)},
                                       {QStringLiteral("type"), QStringLiteral("image")}, {QStringLiteral("asset"), ad},
                                       {QStringLiteral("width"), genislik}, {QStringLiteral("height"), yukseklik},
                                       {QStringLiteral("alt"), QStringLiteral("Resim %1").arg(i + 1)}});
        }
        QFile p(hedef + QStringLiteral("/chunks/1-3.json"));
        if (!p.open(QIODevice::ReadOnly))
            return false;
        QJsonArray sayfalar = QJsonDocument::fromJson(p.readAll()).array();
        p.close();
        QJsonObject ilk = sayfalar.at(0).toObject();
        QJsonArray bloklar = ilk.value(QStringLiteral("blocks")).toArray();
        QJsonArray yeni;
        for (const QJsonValue& b : bloklar) {
            yeni.append(b);
            if (b.toObject().value(QStringLiteral("id")).toString() == QLatin1String("b_1_1"))
                for (const QJsonValue& r : yeniler)
                    yeni.append(r);
        }
        ilk.insert(QStringLiteral("blocks"), yeni);
        sayfalar.replace(0, ilk);
        if (!p.open(QIODevice::WriteOnly | QIODevice::Truncate) || p.write(QJsonDocument(sayfalar).toJson(QJsonDocument::Compact)) < 0)
            return false;
        p.close();
        kelam::ortakKulliyat()->kitaplarimUnut(kimlik);
        const QString ozet = kelam::yerelPaketOzeti(kelam::Kaynaklar::kitaplarimKoku(), kimlik);
        return kitaplarimTohumla(kimlik, QStringLiteral("hazir"), QStringLiteral("hazir"), {},
                                 {{QStringLiteral("paketOzeti"), ozet}});
    }
    // Açık kitabın paketi bu cihazda değişti (R14 uçtan uca): parçada `aranan` → `yeni` (metin değişir), kayıt yeni
    // ağaç özetiyle gelir; servisin açılış denetimi metni tutmayan kopyayı siler ("guncelle") ve kitapGuncellendi yayar.
    Q_INVOKABLE bool kitaplarimPaketiDegisti(const QString& kimlik, const QString& aranan, const QString& yeni)
    {
        if (!kitaplarimDuzenle(kimlik, aranan, yeni))
            return false;
        const QString ozet = kelam::yerelPaketOzeti(kelam::Kaynaklar::kitaplarimKoku(), kimlik);
        return kitaplarimTohumla(kimlik, QStringLiteral("hazir"), QStringLiteral("guncelle"), {},
                                 {{QStringLiteral("paketOzeti"), ozet}});
    }
    // ---- PDF (kitap ekleme Aşama 3 Görev 14) ----
    // Ortak PDF fikstürü (pdf/<agac>/<kimlik>; agac "kismi" | "tam" | "taranmis") diske konur (öncekinin yerine) ve
    // kaydı paket özetiyle "durum"da uygulanır (çevirisi süren PDF: "donusturuluyor"; servis kopyayı denetleyip "hazir"
    // der). Kimliği döner (boş: olmadı).
    Q_INVOKABLE QString kitaplarimPdfTohumla(const QString& agac, const QString& durum)
    {
        const QString kimlik = agac == QLatin1String("taranmis") ? QStringLiteral("u-2dae48907107d6bc4d2ee0614e7de53e")
                                                                 : QStringLiteral("u-2d011e5ceabbfd3e957e505227f3a535");
        if (!pdfKopyala(agac, kimlik))
            return {};
        const QString kok = QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/pdf/") + agac;
        QFile m(kok + QStringLiteral("/manifestler/") + kimlik + QStringLiteral(".json"));
        QFile b(kok + u'/' + kimlik + QStringLiteral("/book.json"));
        if (!m.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly))
            return {};
        const QString ozet = QJsonDocument::fromJson(m.readAll()).object().value(QStringLiteral("paketOzeti")).toString();
        const QJsonObject meta = QJsonDocument::fromJson(b.readAll()).object().value(QStringLiteral("meta")).toObject();
        const QVariantMap ek{{QStringLiteral("paketOzeti"), ozet},
                             {QStringLiteral("kaynakBicimi"), QStringLiteral("pdf")},
                             {QStringLiteral("title"), meta.value(QStringLiteral("title")).toString()},
                             {QStringLiteral("author"), meta.value(QStringLiteral("author")).toString()},
                             {QStringLiteral("asilAdi"), QStringLiteral("kitap.pdf")}};
        return kitaplarimTohumla(kimlik, durum, QStringLiteral("hazir"), {}, ek) ? kimlik : QString();
    }
    // Açık PDF'in paketi bu cihazda büyüdü: "tam" ağacı yerine konur, külliyat unutur, KitapVekili.paketBuyudu yayılır
    // (servisin büyüme kararından sonraki gibi; kuralın kendisi Görev 11'in sınamalarında).
    Q_INVOKABLE bool kitaplarimPdfBuyut()
    {
        const QString kimlik = QStringLiteral("u-2d011e5ceabbfd3e957e505227f3a535");
        if (!pdfKopyala(QStringLiteral("tam"), kimlik))
            return false;
        emit kelam::KitapVekili::ornek()->paketBuyudu(kimlik);
        return true;
    }
    // "Aslını göster" önbelleğine (<sayfaGoruntusuKoku>/<kitap>/<n>.webp; süreç kendi veri dizininde) görüntü konur (PNG içerik: çözücü biçimi
    // içerikten anlar; bu makinenin Qt'sinde WebP eklentisi olmayabilir). genislik × yukseklik, düz renk. Dosyanın
    // adresi (file URL; KitapVekili.sayfaGoruntusu'nun verdiği gibi) döner, olmazsa boş.
    Q_INVOKABLE QString sayfaGoruntusuKoy(const QString& kitap, int sayfa, int genislik = 600, int yukseklik = 840)
    {
        const QString klasor = kelam::Kaynaklar::sayfaGoruntusuKoku() + u'/' + kitap;
        if (!QDir().mkpath(klasor))
            return {};
        QImage r(genislik, yukseklik, QImage::Format_RGB32);
        r.fill(QColor::fromHsv((sayfa * 47) % 360, 40, 235));
        QByteArray veri;
        QBuffer t(&veri);
        t.open(QIODevice::WriteOnly);
        r.save(&t, "PNG");
        QFile f(klasor + QStringLiteral("/%1.webp").arg(sayfa));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(veri) != veri.size())
            return {};
        return QUrl::fromLocalFile(f.fileName()).toString();
    }
    Q_INVOKABLE void sayfaGoruntuleriniSil(const QString& kitap)
    {
        if (kelam::kitaplarimKimligi(kitap))
            QDir(kelam::Kaynaklar::sayfaGoruntusuKoku() + u'/' + kitap).removeRecursively();
    }
    // Kitabın kayıtlı okuma konumu (VeriVekili'nin kitap durumları; yoksa boş).
    Q_INVOKABLE QVariantMap kitapKaydi(const QString& kitap) const
    {
        const kelam::KitapDurumu d = kelam::VeriVekili::ornek()->kitapDurumlari().value(kitap);
        return {{QStringLiteral("konum"), d.konumJson}, {QStringLiteral("ilerleme"), d.ilerleme}};
    }
    Q_INVOKABLE void taranmisUyarisiniSifirla(const QString& kitap) { kelam::Ayarlar::ornek()->taranmisGosterildiSil(kitap); }

    // Resim önbelleği (tekil): sınır, başlatılan çözme sayısı, maliyet.
    Q_INVOKABLE void resimSiniriAyarla(double bayt) { kelam::ResimOnbellegi::ornek()->sinirAyarla(qint64(bayt)); }
    Q_INVOKABLE int resimCozmeSayisi() const { return kelam::ResimOnbellegi::ornek()->cozmeSayisi(); }
    Q_INVOKABLE double resimOnbellekMaliyeti() const { return double(kelam::ResimOnbellegi::ornek()->maliyet()); }
    // Sayfa öğesinin düğüm kurulum sayısı (kaydırma düğüm kurmaz).
    Q_INVOKABLE double dugumKurulumu(QObject* sayfa) const
    {
        const auto* s = qobject_cast<kelam::SayfaOgesi*>(sayfa);
        return s ? double(s->dugumKurulumu()) : -1;
    }
    Q_INVOKABLE QString panoMetni() const { return QGuiApplication::clipboard()->text(); }
    Q_INVOKABLE void panoyaYaz(const QString& metin) const { QGuiApplication::clipboard()->setText(metin); }
    // Sayfanın resim kutularının dikey aralıkları [{ust, alt}] (sınama: görünür pencere hesabı).
    Q_INVOKABLE QVariantList resimKutulari(QObject* sayfa) const
    {
        QVariantList l;
        if (const auto* s = qobject_cast<kelam::SayfaOgesi*>(sayfa))
            for (const QRectF& r : s->resimKutulari())
                l << QVariantMap{{QStringLiteral("ust"), r.top()}, {QStringLiteral("alt"), r.bottom()}};
        return l;
    }

public slots:
    void adresAcildi(const QUrl& adres) { acilanAdresler_ << adres.toString(QUrl::FullyEncoded); }

public:

    int planIstekleri() const { return planIstekleri_; }

    // Görünen bölümün dizilen metni (dizginin görünmez karakterleri olmadan).
    Q_INVOKABLE QString dizilenMetin(QObject* okuyucu) const
    {
        QString t;
        const auto* d = okuyucuOf(okuyucu);
        for (const kelam::EkranSayfasi& s : d->sayfaVerisi(d->sira()).bolum->sayfalar)
            for (const kelam::SatirParcasi& p : s.parcalar)
                t += kelam::dizgiIsaretleriSil(p.duzen->text()) + QLatin1Char(' ');
        return t;
    }
    Q_INVOKABLE bool sifirla() { return planlarlaSifirla({}); }
    Q_INVOKABLE QString pano() const { return QGuiApplication::clipboard()->text(); }
    Q_INVOKABLE QString panoHtml() const { return QGuiApplication::clipboard()->mimeData()->html(); }
    Q_INVOKABLE bool birincilVar() const { return QGuiApplication::clipboard()->supportsSelection(); }
    Q_INVOKABLE QString birincil() const { return QGuiApplication::clipboard()->text(QClipboard::Selection); }

    // Veri iş parçacığı aynı dizinle yeniden başlar (uygulama kapanıp açılmış gibi).
    Q_INVOKABLE bool yenidenBaslat()
    {
        kelam::VeriVekili::ornek()->durdur();
        kelam::VeriVekili::ornek()->baslat(dizin_->path());
        return bekle([] { return kelam::VeriVekili::ornek()->hazir(); });
    }

    // Okuma ekranı (qml/tst_okuma.qml): okuyucunun bekleyen işi (yeniden dizgi, ön yükleme, sayım) kalmadı; bütün iş
    // parçacıklarının dizgi sayacı; görünümün üst satırının bölüm ofseti.
    Q_INVOKABLE bool okuyucuBosta(QObject* okuyucu) const { return okuyucuOf(okuyucu)->bosta(true); }
    Q_INVOKABLE double toplamDizmeSayaci() const { return double(kelam::Dizgici::toplamDizmeSayaci()); }
    // Ekran okuyucunun yaptığı: öğenin erişilebilirlik arayüzünden eylem ("Toggle", "Press"). Eylem sunulmuyorsa false.
    Q_INVOKABLE bool erisimEylemi(QObject* oge, const QString& eylem) const
    {
        QAccessibleInterface* arayuz = QAccessible::queryAccessibleInterface(oge);
        QAccessibleActionInterface* eylemler = arayuz ? arayuz->actionInterface() : nullptr;
        if (!eylemler || !eylemler->actionNames().contains(eylem))
            return false;
        eylemler->doAction(eylem);
        return true;
    }
    // Okuma ekranının oturumu şu an sayıyor mu (canlı okuma; qml/tst_okuma.qml: altta kalan ekran saymaz).
    Q_INVOKABLE bool okunuyor(QObject* okuyucu) const { return okuyucuOf(okuyucu)->canliOkuma().has_value(); }
    // Takip raporuna giden canlı okumanın kitabı ("" = yok).
    Q_INVOKABLE QString canliKitap() const
    {
        const auto c = kelam::VeriVekili::ornek()->canliOkuma();
        return c ? c->kitap : QString();
    }
    Q_INVOKABLE int ustSatirHami(QObject* okuyucu) const { return okuyucuOf(okuyucu)->ustSatirHami(); }

    // Tek cihazda açık sınaması (qml/tst_kaydetmeyen_kip.qml): AnytypeVekili'nin kapatmaIste/yineDeKaydet çağrıları
    // servise gitmez, adlarıyla kaydedilir. istekleriKaydet(false) kancayı kaldırır.
    Q_INVOKABLE void istekleriKaydet(bool ac)
    {
        istekler_.clear();
        argumanlar_.clear();
        if (ac)
            kelam::AnytypeVekili::ornek()->sinamaKancasi(
                [this](const QString& ad, const QString& arguman) {
                    istekler_ << ad;
                    argumanlar_ << std::pair{ad, arguman};
                });
        else
            kelam::AnytypeVekili::ornek()->sinamaKancasi({});
    }
    Q_INVOKABLE void oturumSur(const QString& durum, const QString& ad)
    {
        kelam::AnytypeVekili::ornek()->sinamaOturum(durum, ad);
    }
    Q_INVOKABLE QStringList istekler() const { return istekler_; }
    Q_INVOKABLE QStringList argumanlar(const QString& ad) const
    {
        QStringList l;
        for (const auto& [a, arguman] : argumanlar_)
            if (a == ad)
                l << arguman;
        return l;
    }

    // Defter paneli (qml/tst_defter.qml): depodaki not metni, notun Anytype'tan okunmuş biçimli hâli, sayfadaki bölümler
    // (Anytype iş parçacığının yazdığı gibi ikinci bağlantıyla).
    Q_INVOKABLE QString notMetni(const QString& anahtar) const
    {
        const auto d = ikinciBaglanti();
        const auto k = d->kayit(kelam::isaret_ns::NOT, anahtar);
        return k && k->doc ? k->doc->value(QStringLiteral("note")).toString() : QString();
    }
    Q_INVOKABLE void defterNotuYaz(const QString& anahtar, const QString& metin, bool saltOkunur)
    {
        kelam::anytype::defter_kaydi::notYaz(*ikinciBaglanti(), anahtar, {metin, saltOkunur, false});
    }
    // Notun altında sayfada duran sürüm (Anytype'tan okunmuş gibi).
    Q_INVOKABLE void defterSurumuYaz(const QString& anahtar, const QString& baslik, const QString& metin)
    {
        kelam::anytype::defter_kaydi::surumlerYaz(*ikinciBaglanti(), anahtar, {{baslik, metin}});
    }
    Q_INVOKABLE void sayfadaGoster(const QString& kitap, const QVariantList& bolumler)
    {
        QSet<int> l;
        for (const QVariant& b : bolumler)
            l.insert(b.toInt());
        kelam::anytype::defter_kaydi::sayfadakileriYaz(*ikinciBaglanti(), kitap, l);
    }

    // tohum: {planlar: [{kitap, baslik, gunler: [{tarih: "yyyy-MM-dd", bolum, ofset}]}] (ofset < 0: bölüm sonu),
    //         konumlar: {kitap: {bolum, ofset}}, okunanGunler: ["yyyy-MM-dd"],
    //         gunOzetleri: [{tarih, buyume, tamam}], ormanGunleri: {"yyyy-MM-dd": tamam}}
    Q_INVOKABLE bool planlarlaSifirla(const QVariantMap& tohum)
    {
        kelam::VeriVekili* veri = kelam::VeriVekili::ornek();
        veri->durdur();
        kelam::DefterBekleyenleri::ornek()->sinamaYenidenAc();   // önceki sınamanın bekleyen Defter metinleri yeni depoya gitmesin
        QDir(kelam::Kaynaklar::kitaplarimKoku()).removeRecursively();
        acilanAdresler_.clear();
        dizin_ = std::make_unique<QTemporaryDir>();
        if (!tohum.isEmpty() && !tohumla(tohum))
            return false;
        veri->baslat(dizin_->path());
        const QDeadlineTimer son(10000);
        while (!veri->hazir() && !son.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        const int planSayisi = int(tohum.value(QStringLiteral("planlar")).toList().size());
        const int gunSayisi = int(tohum.value(QStringLiteral("ormanGunleri")).toMap().size());
        const auto tamam = [&] {
            return veri->hazir() && veri->planVerisi().planlar.size() == planSayisi &&
                   veri->planVerisi().ormanGunleri.size() == gunSayisi;
        };
        while (!tamam() && !son.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        return tamam();
    }

    // Sabit saatli (yerel ISO zaman, ör. "2026-12-05T14:00") denetleyici; ebeveyniyle yok olur.
    Q_INVOKABLE kelam::PlanDenetleyici* planDenetleyici(const QString& saat, QObject* ebeveyn)
    {
        const QDateTime an = QDateTime::fromString(saat, Qt::ISODate);
        auto* d = new kelam::PlanDenetleyici(kelam::VeriVekili::ornek(), kelam::ortakKulliyat(),
                                             [an] { return an; }, ebeveyn);
        QQmlEngine::setObjectOwnership(d, QQmlEngine::CppOwnership);
        return d;
    }

    // Sabit saatli Orman denetleyicisi; ebeveyniyle yok olur.
    Q_INVOKABLE kelam::OrmanDenetleyici* ormanDenetleyici(const QString& saat, QObject* ebeveyn)
    {
        const QDateTime an = QDateTime::fromString(saat, Qt::ISODate);
        auto* d = new kelam::OrmanDenetleyici(kelam::VeriVekili::ornek(), kelam::ortakKulliyat(),
                                              [an] { return an; }, ebeveyn);
        QQmlEngine::setObjectOwnership(d, QQmlEngine::CppOwnership);
        return d;
    }

    // Eşitleme kapısı: true/false sabitler, null (undefined) gerçek değere bırakır.
    Q_INVOKABLE void ormanHazirSabitle(const QVariant& hazir)
    {
        kelam::VeriVekili::ornek()->ormanHazirSabitle(hazir.isValid() && !hazir.isNull()
                                                          ? std::optional<bool>(hazir.toBool())
                                                          : std::nullopt);
    }

    Q_INVOKABLE void ormanBugunuSabitle(kelam::OrmanDenetleyici* d, bool atama, double buyume, bool tamam)
    {
        if (d)
            d->bugunSabitle(kelam::OrmanBugunu{atama, buyume, tamam});
    }

    // Basılı sayfa no'nun başladığı yer {bolum, ofset}; yoksa boş.
    Q_INVOKABLE QVariantMap sayfaYeri(const QString& kitap, int no)
    {
        const auto k = kelam::ortakKulliyat();
        const auto bilgi = k->kitap(kitap);
        const QList<kelam::BolumBilgisi> bolumler = k->bolumler(*bilgi);
        for (int i = 0; i < bolumler.size(); ++i) {
            const int sira = int(bolumler.at(i).sayfaNolari.indexOf(no));
            if (sira < 0)
                continue;
            const kelam::Bolum b = k->bolum(*bilgi, i);
            // sayfaSirasi ofsette artar: sayfanın ilk ofseti ikili aramayla.
            int alt = 0, ust = int(b.metin.size());
            while (alt < ust) {
                const int orta = (alt + ust) / 2;
                if (kelam::konum::sayfaSirasi(b, orta) < sira)
                    alt = orta + 1;
                else
                    ust = orta;
            }
            return {{QStringLiteral("bolum"), i}, {QStringLiteral("ofset"), alt}};
        }
        return {};
    }

    // Basılı sayfası olmayan ilk kitap (Plan'ın yüzde kipi).
    Q_INVOKABLE QString sayfasizKitap()
    {
        const auto k = kelam::ortakKulliyat();
        for (const kelam::KitapBilgisi& b : k->kitaplar()) {
            const QList<kelam::BolumBilgisi> bolumler = k->bolumler(b);
            if (bolumler.size() >= 2 && std::all_of(bolumler.cbegin(), bolumler.cend(), [](const kelam::BolumBilgisi& x) {
                    return x.sayfaNolari.isEmpty();
                }))
                return b.kimlik;
        }
        return {};
    }

    void durdur() { kelam::VeriVekili::ornek()->durdur(); }

    // [bas, son) işareti (tur: highlight / underline / section); anahtarı döner.
    Q_INVOKABLE QString isaretYaz(const QString& kitap, int bolum, int bas, int son, const QString& tur,
                                  const QString& notMetni, qint64 oncesiMs = 0)
    {
        const kelam::Bolum b = bolumAl(kitap, bolum);
        kelam::Isaret i;
        i.anahtar = kelam::yeniAnahtar();
        i.kitap = kitap;
        i.bolum = bolum;
        i.bas = bas;
        i.son = son;
        i.secili = b.metin.mid(bas, son - bas);
        if (tur == kelam::TUR_BOLUM) {
            i.basKonum = kelam::konum::olustur(b, bas, kelam::konum::sayfaSirasi(b, bas), int(b.sayfalar.size()));
            i.sonKonum = i.basKonum;
            i.secili.clear();
            i.renk = kelam::BOLUM_NOTU_RENGI;
        } else {
            const auto [bk, sk] = kelam::vurguKonumlari(b.metin, bas, son, i.secili, kelam::konum::href(bolum));
            i.basKonum = bk;
            i.sonKonum = sk;
            i.renk = kelam::renkBasvurusu(0, tur);
        }
        i.notMetni = notMetni;
        i.tur = tur;
        i.olusturma = i.guncelleme = QDateTime::currentMSecsSinceEpoch() - oncesiMs;
        kelam::IsaretPlani p;
        p.eklenen << i;
        kelam::IsaretVekili::ornek()->planUygula(p);
        return i.anahtar;
    }

    // Bu bilgisayarda olmayan kitabın notu (telefondan eşitlenmiş gibi; külliyatta yok); anahtarı döner.
    Q_INVOKABLE QString kitapsizNot(const QString& kitap, const QString& secili, const QString& metin)
    {
        kelam::Isaret i;
        i.anahtar = kelam::yeniAnahtar();
        i.kitap = kitap;
        i.bolum = 1;
        i.bas = 10;
        i.son = 10 + int(secili.size());
        i.secili = secili;
        i.notMetni = metin;
        i.renk = kelam::NOT_RENGI;
        i.olusturma = i.guncelleme = QDateTime::currentMSecsSinceEpoch();
        kelam::IsaretPlani p;
        p.eklenen << i;
        kelam::IsaretVekili::ornek()->planUygula(p);
        return i.anahtar;
    }
    // "Not al"la düşülmüş (vurgusuz) not; anahtarı döner.
    Q_INVOKABLE QString notAl(const QString& kitap, int bolum, int bas, int son, const QString& metin, qint64 oncesiMs = 0)
    {
        kelam::IsaretPlani p;
        p.eklenen << vurgusuzNot(kitap, bolum, bas, son, metin, oncesiMs);
        kelam::IsaretVekili::ornek()->planUygula(p);
        return p.eklenen.first().anahtar;
    }
    // Aynısı başka cihazda (kaydın HLC cihazı onun), adı hesapta biliniyor.
    Q_INVOKABLE QString telefonNotu(const QString& kitap, int bolum, int bas, int son, const QString& metin, const QString& ad)
    {
        // 1 ms ileride: aynı milisaniyede alınmış (sınamanın init'indeki) nottan hep sonra sıralanır; eşitlikte sıra anahtara
        // kalıyor, devam parçası sınamaları arada düşüyordu.
        const kelam::Isaret i = vurgusuzNot(kitap, bolum, bas, son, metin, -1);
        const QString cihaz = QStringLiteral("7e1e5c0ffee00000000000000000000a");
        const auto d = ikinciBaglanti();
        kelam::anytype::defter_kaydi::cihazlariYaz(*d, {{cihaz, ad}});
        d->yerelYaz(kelam::isaret_ns::NOT, i.anahtar, i.belge(), kelam::Hlc::bicim(i.guncelleme, 0, cihaz));
        kelam::VeriVekili::ornek()->isaretlerDisaridanYazildi();
        return i.anahtar;
    }

    Q_INVOKABLE QString yerImiYaz(const QString& kitap, int bolum, int ofset, qint64 oncesiMs = 0)
    {
        const kelam::Bolum b = bolumAl(kitap, bolum);
        const kelam::YerImi y = kelam::yeniYerImi(b, kitap, ofset, kelam::konum::sayfaSirasi(b, ofset),
                                                  int(b.sayfalar.size()),
                                                  QDateTime::currentMSecsSinceEpoch() - oncesiMs);
        kelam::IsaretVekili::ornek()->yerImiYaz(y);
        return y.anahtar;
    }

    // Kitabın son okuması şimdi (Notlar'ın varsayılan kitabı).
    Q_INVOKABLE void okundu(const QString& kitap) { kelam::VeriVekili::ornek()->konumYaz(kitap, {}, 0.1); }

    Q_INVOKABLE QString bolumMetni(const QString& kitap, int bolum, int bas, int son)
    {
        return bolumAl(kitap, bolum).metin.mid(bas, son - bas);
    }
    Q_INVOKABLE QString bolumBasligi(const QString& kitap, int bolum) { return bolumAl(kitap, bolum).baslik; }
    Q_INVOKABLE int basiliNo(const QString& kitap, int bolum, int ofset)
    {
        const kelam::Bolum b = bolumAl(kitap, bolum);
        return b.sayfalar.at(kelam::konum::sayfaSirasi(b, ofset)).no.value_or(-1);
    }
    // Sınama dizininde bir dosyanın adresi (dışa aktarma).
    Q_INVOKABLE QUrl dosyaAdresi(const QString& ad) const { return QUrl::fromLocalFile(dizin_->filePath(ad)); }
    Q_INVOKABLE QString dosyaOku(const QUrl& adres) const
    {
        QFile f(adres.toLocalFile());
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }

    // Kitaplarım kaydı (kimlik, durum) eşitlemeden gelmiş gibi uygulanır; KitapVekili öğeyi yerelDurum'la gösterene dek
    // bekler. yerelDurum "hazir" ise ortak v1 fikstür paketi önce diske konur (servis onu kendisi denetler).
    // ek: kaydın öbür alanları (ör. {paylasildi: true}, {ekleyen: "grup"}, {kaynakBicimi: "pdf"}); fikstürünkini ezer.
    Q_INVOKABLE bool kitaplarimTohumla(const QString& kimlik, const QString& durum, const QString& yerelDurum,
                                       const QString& hata = {}, const QVariantMap& ek = {})
    {
        // v1 fikstüründe olmayan kimlik (u-e3a00a1b…: resimli, tablolu v2 kitap) v2 fikstüründen.
        QString fikstur = QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/v1/");
        if (!QFileInfo::exists(fikstur + kimlik))
            fikstur = QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/");
        const auto oku = [](const QString& yol) {
            QFile f(yol);
            return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
        };
        if (yerelDurum == QLatin1String("hazir")) {
            const QString hedef = kelam::Kaynaklar::kitaplarimKoku() + u'/' + kimlik;
            QDirIterator it(fikstur + kimlik, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString yol = it.next();
                const QString h = hedef + yol.mid((fikstur + kimlik).size());
                if (!QDir().mkpath(QFileInfo(h).path()) || (!QFile::exists(h) && !QFile::copy(yol, h)))
                    return false;
            }
        }
        kelam::ortakKulliyat()->kitaplarimUnut(kimlik);   // önceki sınamanın (düzenlenmiş) paketi önbellekte kalmasın
        const QJsonObject meta = oku(fikstur + kimlik + QStringLiteral("/book.json")).value(QStringLiteral("meta")).toObject();
        const QString ozet = oku(fikstur + QStringLiteral("manifestler/") + kimlik + QStringLiteral(".json"))
                                 .value(QStringLiteral("paketOzeti")).toString();
        const QJsonObject doc{
            {QStringLiteral("title"), meta.value(QStringLiteral("title")).toString(QStringLiteral("Yeni Kitap"))},
            {QStringLiteral("author"), meta.value(QStringLiteral("author")).toString()},
            {QStringLiteral("kaynakBicimi"), meta.value(QStringLiteral("kaynakBicimi")).toString(QStringLiteral("epub"))},
            {QStringLiteral("durum"), durum},
            {QStringLiteral("hata"), hata},
            {QStringLiteral("paketOzeti"), durum == QLatin1String("hazir") ? ozet : QString()},
            {QStringLiteral("asilAdi"), QStringLiteral("kitap.epub")},
            {QStringLiteral("boyut"), 1000},
            // Aynı kitabın sonraki hâlinde eklenme değişmez (sunucu gibi); silinip yeniden eklenince yenidir.
            {QStringLiteral("eklenme"), eklenmesi(kimlik).value_or(QDateTime::currentMSecsSinceEpoch() + ++kitaplarimSayaci_)}};
        QJsonObject tam = doc;
        for (auto it = ek.cbegin(); it != ek.cend(); ++it)
            tam.insert(it.key(), QJsonValue::fromVariant(it.value()));
        if (!kitaplarimKaydi(kimlik, tam))
            return false;
        return bekle([&] {
            for (const kelam::KitaplarimOgesi& o : kelam::KitapVekili::ornek()->ogeler())
                if (o.kayit.kimlik == kimlik)
                    return o.kayit.durum == durum && o.yerelDurum == yerelDurum
                           && o.kayit.paylasildi == tam.value(QStringLiteral("paylasildi")).toBool()
                           && o.kayit.gruptan == (tam.value(QStringLiteral("ekleyen")).toString() == QLatin1String("grup"));
            return false;
        });
    }
    // Kitap başka cihazdan silindi (mezar taşı); KitapVekili kitapSilindi'yi yayana dek bekler.
    Q_INVOKABLE bool kitaplarimSil(const QString& kimlik)
    {
        bool silindi = false;
        const auto b = connect(kelam::KitapVekili::ornek(), &kelam::KitapVekili::kitapSilindi, this,
                               [&](const QString& k) { silindi = silindi || k == kimlik; });
        const bool tamam = kitaplarimKaydi(kimlik, std::nullopt) && bekle([&] { return silindi; });
        disconnect(b);
        return tamam;
    }

    // Kitabın işaretleri (IsaretVekili).
    Q_INVOKABLE QVariantList isaretler(const QString& kitap) const
    {
        QVariantList l;
        for (const kelam::Isaret& i : kelam::IsaretVekili::ornek()->kitapIsaretleri(kitap))
            l << QVariantMap{{QStringLiteral("kitap"), i.kitap}, {QStringLiteral("tur"), i.tur},
                             {QStringLiteral("secili"), i.secili}, {QStringLiteral("anahtar"), i.anahtar},
                             {QStringLiteral("not"), i.notMetni}, {QStringLiteral("renk"), i.renk},
                             {QStringLiteral("bolum"), i.bolum}, {QStringLiteral("bas"), i.bas}, {QStringLiteral("son"), i.son}};
        return l;
    }
    // Ekrandaki sayfalarda `metin`in dizildiği yazı: {aile, egik, renk}; yoksa boş.
    Q_INVOKABLE QVariantMap yaziBicimi(QObject* okuyucu, const QString& metin) const
    {
        const kelam::OkuyucuDenetleyici* o = okuyucuOf(okuyucu);
        for (int s = 0; const kelam::EkranSayfasi* e = o->sayfa(s); ++s)
            for (const kelam::SatirParcasi& p : e->parcalar) {
                // Hecelemenin yumuşak tireleri atlanarak aranır; i, görünen metindeki yer.
                QString duz;
                QList<int> yerler;
                for (int k = 0; k < p.duzen->text().size(); ++k)
                    if (p.duzen->text().at(k) != QChar(0x00AD)) {
                        duz += p.duzen->text().at(k);
                        yerler << k;
                    }
                const int bulunan = int(duz.indexOf(metin));
                if (bulunan < 0)
                    continue;
                const int i = yerler.at(bulunan);
                QTextCharFormat f;
                f.setFont(p.duzen->font());
                for (const QTextLayout::FormatRange& r : p.duzen->formats())
                    if (r.start <= i && i < r.start + r.length)
                        f.merge(r.format);
                return {{QStringLiteral("aile"), f.font().family()}, {QStringLiteral("egik"), f.font().italic()},
                        {QStringLiteral("renk"), f.foreground().color()}};
            }
        return {};
    }

signals:
    void planIstekleriDegisti();

protected:
    // pdf/<agac>/<kimlik> ağacını Kitaplarım köküne koyar (eski kopya silinir) ve külliyata unutturur.
    static bool pdfKopyala(const QString& agac, const QString& kimlik)
    {
        const QString kaynak = QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/pdf/") + agac + u'/' + kimlik;
        const QString hedef = kelam::Kaynaklar::kitaplarimKoku() + u'/' + kimlik;
        QDir(hedef).removeRecursively();
        QDirIterator it(kaynak, QDir::Files, QDirIterator::Subdirectories);
        bool bulundu = false;
        while (it.hasNext()) {
            const QString yol = it.next();
            const QString h = hedef + yol.mid(kaynak.size());
            if (!QDir().mkpath(QFileInfo(h).path()) || !QFile::copy(yol, h))
                return false;
            QFile::setPermissions(h, QFile::ReadOwner | QFile::WriteOwner);
            bulundu = true;
        }
        kelam::ortakKulliyat()->kitaplarimUnut(kimlik);
        return bulundu;
    }
    static std::optional<qint64> eklenmesi(const QString& kimlik)
    {
        for (const kelam::KitaplarimKaydi& k : kelam::VeriVekili::ornek()->kitaplarim())
            if (k.kimlik == kimlik)
                return k.eklenme;
        return std::nullopt;
    }
    template <typename F> static bool bekle(F kosul, int ms = 5000)
    {
        const QDeadlineTimer son(ms);
        while (!kosul() && !son.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        return kosul();
    }

    // Eşitleme sunucusu olan düzenek kaydı orada da tutar: baştan çekmede sunucuda olmayan `kitaplarim` kaydı kalkar.
    virtual void kitaplarimSunucuya(const QString&, const std::optional<QJsonObject>&, const QString&) {}

    // Uzak kayıt (doc boş: silinmiş) depoya uygulanır, veri servisi listeyi yeniden gönderir.
    bool kitaplarimKaydi(const QString& kimlik, const std::optional<QJsonObject>& doc)
    {
        {
            kelam::Depo depo(dizin_->filePath(QStringLiteral("kelam.sqlite")));
            if (!depo.ac())
                return false;
            kelam::Kayit k;
            k.ns = QStringLiteral("kitaplarim");
            k.key = kimlik;
            k.doc = doc;
            k.silindi = !doc;
            k.hlc = kelam::Hlc::bicim(QDateTime::currentMSecsSinceEpoch(), ++kitaplarimSayaci_,
                                      QStringLiteral("fedcba9876543210fedcba9876543210"));
            kitaplarimSunucuya(kimlik, doc, k.hlc);
            if (depo.uzaktanUygula(k) != kelam::Depo::Uygulama::Uygulandi)
                return false;
        }
        kelam::VeriServisi* servis = kelam::VeriVekili::ornek()->servis();
        return QMetaObject::invokeMethod(servis, &kelam::VeriServisi::kitaplarimiGonder, Qt::QueuedConnection);
    }

    bool tohumla(const QVariantMap& tohum)
    {
        kelam::Depo depo(dizin_->filePath(QStringLiteral("kelam.sqlite")));
        if (!depo.ac())
            return false;
        const QString cihaz = QStringLiteral("0123456789abcdef0123456789abcdef");
        const qint64 ms = QDateTime::currentMSecsSinceEpoch();
        kelam::Hlc hlc(cihaz, [ms] { return ms; });
        int sayac = 0;
        const auto damga = [&] { return kelam::Hlc::bicim(ms, ++sayac, cihaz); };

        int planNo = 0;
        for (const QVariant& pv : tohum.value(QStringLiteral("planlar")).toList()) {
            const QVariantMap p = pv.toMap();
            const QString kitap = p.value(QStringLiteral("kitap")).toString();
            QJsonArray gunler;
            int gunNo = 0;
            QString ilk;
            for (const QVariant& gv : p.value(QStringLiteral("gunler")).toList()) {
                const QVariantMap g = gv.toMap();
                const int bolum = g.value(QStringLiteral("bolum")).toInt();
                const int uzunluk = int(bolumAl(kitap, bolum).metin.size());
                const int ofset = g.value(QStringLiteral("ofset")).toInt() < 0
                                      ? uzunluk
                                      : std::min(uzunluk, g.value(QStringLiteral("ofset")).toInt());
                const QString tarih = g.value(QStringLiteral("tarih")).toString();
                if (ilk.isEmpty())
                    ilk = tarih;
                gunler.append(QJsonObject{
                    {QStringLiteral("gun"), ++gunNo},
                    {QStringLiteral("tarih"), tarih},
                    {QStringLiteral("hedef"),
                     QJsonObject{{QStringLiteral("chapterIndex"), bolum},
                                 {QStringLiteral("href"), kelam::konum::href(bolum)},
                                 {QStringLiteral("locator"), QJsonObject{{QStringLiteral("version"), 2},
                                                                         {QStringLiteral("href"), kelam::konum::href(bolum)},
                                                                         {QStringLiteral("textPosition"), ofset},
                                                                         {QStringLiteral("textLength"), uzunluk},
                                                                         {QStringLiteral("exact"), QStringLiteral("x")}}}}}});
            }
            const QJsonObject dosya{{QStringLiteral("kitap_id"), kitap},
                                    {QStringLiteral("kitap"), p.value(QStringLiteral("baslik")).toString()},
                                    {QStringLiteral("baslangic_tarihi"), ilk},
                                    {QStringLiteral("gunler"), gunler}};
            depo.durumYaz(kelam::plan_durum::KITAP_ONEKI + kitap,
                          QString::fromUtf8(QJsonDocument(QJsonObject{
                              {QStringLiteral("planId"), QStringLiteral("p-%1").arg(++planNo)},
                              {QStringLiteral("revision"), 1},
                              {QStringLiteral("json"), QString::fromUtf8(QJsonDocument(dosya).toJson(QJsonDocument::Compact))}})
                                                .toJson(QJsonDocument::Compact)));
        }

        const QVariantMap konumlar = tohum.value(QStringLiteral("konumlar")).toMap();
        for (auto it = konumlar.cbegin(); it != konumlar.cend(); ++it) {
            const QVariantMap y = it.value().toMap();
            const kelam::Bolum b = bolumAl(it.key(), y.value(QStringLiteral("bolum")).toInt());
            const int ofset = std::min(int(b.metin.size()), y.value(QStringLiteral("ofset")).toInt());
            kelam::KitapYazici(depo, hlc).konumYaz(
                it.key(), kelam::konum::olustur(b, ofset, kelam::konum::sayfaSirasi(b, ofset), int(b.sayfalar.size())),
                0.1, ms);
        }
        for (const QVariant& t : tohum.value(QStringLiteral("okunanGunler")).toList())
            depo.yerelYaz(QStringLiteral("okuma_kaydi"),
                          QStringLiteral("herkul:risale:sozler:%1:masaustu").arg(t.toString()),
                          QJsonObject{{QStringLiteral("duration"), 1'800'000}}, damga());
        for (const QVariant& ov : tohum.value(QStringLiteral("gunOzetleri")).toList()) {
            const QVariantMap o = ov.toMap();
            depo.yerelYaz(QStringLiteral("plan_gunu_ozeti"), o.value(QStringLiteral("tarih")).toString(),
                          QJsonObject{{QStringLiteral("growth"), o.value(QStringLiteral("buyume")).toDouble()},
                                      {QStringLiteral("complete"), o.value(QStringLiteral("tamam")).toBool()},
                                      {QStringLiteral("hasAssignment"), true},
                                      {QStringLiteral("booksJson"), QStringLiteral("[]")}},
                          damga());
        }
        const QVariantMap orman = tohum.value(QStringLiteral("ormanGunleri")).toMap();
        for (auto it = orman.cbegin(); it != orman.cend(); ++it)
            depo.yerelYaz(kelam::orman_ns::ORMAN_GUNU, it.key(),
                          QJsonObject{{QStringLiteral("completed"), it.value().toBool()},
                                      {QStringLiteral("recordedAt"), ms}},
                          damga());
        return true;
    }

    kelam::Isaret vurgusuzNot(const QString& kitap, int bolum, int bas, int son, const QString& metin, qint64 oncesiMs) const
    {
        const kelam::Bolum b = bolumAl(kitap, bolum);
        return kelam::yeniNot(b, kitap, bas, son, 0, int(b.sayfalar.size()), metin, QDateTime::currentMSecsSinceEpoch() - oncesiMs);
    }

    std::unique_ptr<kelam::Depo> ikinciBaglanti() const
    {
        auto d = std::make_unique<kelam::Depo>(dizin_->filePath(QStringLiteral("kelam.sqlite")));
        if (!d->ac())
            qFatal("depo açılamadı");
        return d;
    }

    static const kelam::OkuyucuDenetleyici* okuyucuOf(QObject* o)
    {
        const auto* d = qobject_cast<const kelam::OkuyucuDenetleyici*>(o);
        if (!d)
            qFatal("OkuyucuDenetleyici değil");
        return d;
    }

    static kelam::Bolum bolumAl(const QString& kitap, int bolum)
    {
        const auto k = kelam::ortakKulliyat();
        return k->bolum(*k->kitap(kitap), bolum);
    }

    std::unique_ptr<QTemporaryDir> dizin_;
    QStringList istekler_;
    QList<std::pair<QString, QString>> argumanlar_;
    int planIstekleri_ = 0;
    int kitaplarimSayaci_ = 0;
    QStringList acilanAdresler_;
    static constexpr const char* ACILAN_SEMALAR[] = {"http", "https", "mailto", "javascript", "file"};
};
