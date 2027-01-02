#include "arayuz/KitapVekili.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/KitapServisi.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/ResimOnbellegi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/kitaplarim/BilgiMetni.h"
#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KartMetni.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/YalnizBuradaMetinleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QMutex>
#include <QPointer>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <utility>

Q_LOGGING_CATEGORY(lcKitapVekili, "kelam.kitap.vekil")

using namespace Qt::StringLiterals;

namespace kelam {

namespace M = KitapMetinleri;

struct KitapVekili::SunucuKutusu {
    QMutex kilit;
    std::function<std::optional<VeriServisi::SunucuKimligi>()> kimlik;
    SunucuFabrikasi fabrika;
};

void KitapVekili::sunucuFabrikasiAyarla(SunucuFabrikasi f)
{
    fabrika_ = f;
    QMutexLocker k(&kutu_->kilit);
    kutu_->fabrika = std::move(f);
}

KitapVekili::BaglantiSunucusu KitapVekili::baglantiSunucusu() const
{
    return [kutu = kutu_](const std::function<bool()>& iptal) -> std::shared_ptr<KitapSunucusu> {
        std::function<std::optional<VeriServisi::SunucuKimligi>()> kimlik;
        SunucuFabrikasi fabrika;
        {
            QMutexLocker k(&kutu->kilit);
            kimlik = kutu->kimlik;
            fabrika = kutu->fabrika;
        }
        const auto k = kimlik ? kimlik() : std::nullopt;
        if (!k)
            return nullptr;
        std::shared_ptr<KitapSunucusu> s;
        if (fabrika)
            s = fabrika(k->sunucu, k->token);
        else
            s = std::make_shared<HttpKitapSunucusu>(k->sunucu, k->token, KitapServisi::ISTEK_ZAMAN_ASIMI_MS, iptal);
        if (s)
            s->sahip = k->sahip();
        return s;
    };
}

KitapVekili* KitapVekili::ornek()
{
    // Uygulama nesnesinin çocuğu (VeriVekili gibi).
    static QPointer<KitapVekili> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new KitapVekili(VeriVekili::ornek(), QCoreApplication::instance());
    }
    return tek;
}

KitapVekili* KitapVekili::create(QQmlEngine*, QJSEngine*)
{
    KitapVekili* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

KitapVekili::KitapVekili(VeriVekili* veri, QObject* ebeveyn)
    : QObject(ebeveyn), veri_(veri), kutu_(std::make_shared<SunucuKutusu>())
{
    Q_ASSERT(veri);
    qRegisterMetaType<QList<kelam::KitaplarimKaydi>>();
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &KitapVekili::durdur,
            Qt::UniqueConnection);
    connect(veri, &VeriVekili::kitaplarimDegisti, this, [this] {
        kayitlarDegisti();
        // m1: kaydı kalmayan (mezar, başka cihaz, hesap değişimi, kitap onayının geri çekilmesi) kitabın not taslağı
        // silinir. Yalnız veri servisinin okuduğu listeyle (kurucudaki ilk okuma kuyruktaki listeden önce olabilir).
        if (kayitlarOkundu_)
            Ayarlar::ornek()->notTaslaklariniSuz(bilinenler_);
    });
    connect(veri, &VeriVekili::hazirDegisti, this, [this] {
        kayitlarOkundu_ = false;   // hazırdan sonra ilk kitaplarimDegisti getirir
        if (veri_->hazir())
            servisiBaslat();
        else
            durdur();
        ipucuYenile();
    });
    // Boş raf ipucu (M12): kayıtlar, yükleme ve kalıcı bayrak her değişince yeniden bakılır.
    connect(this, &KitapVekili::kitaplarDegisti, this, &KitapVekili::ipucuYenile);
    connect(this, &KitapVekili::eklemeDegisti, this, &KitapVekili::ipucuYenile);
    connect(Ayarlar::ornek(), &Ayarlar::degisti, this, &KitapVekili::ipucuYenile);
    saat_.start();
    // m1: eşitleme onayı bu ya da başka cihazda geri alındı: eklenen kitapların not taslakları silinir. Yalnız kapanışın
    // kendisinde (I1: onay kapalıyken saklanan taslak sonraki açılışlarda durur; Android kapanisiBitir kancası).
    connect(veri, &VeriVekili::esitlemeKapandi, this, [] { Ayarlar::ornek()->notTaslaklariniSil(); });
    connect(veri, &VeriVekili::esitlemeDurumuDegisti, this, [this] {
        eklenebilirYenile();
        cekmeDurumunuGonder();
        // Başarılı her eşitleme döngüsünden sonra başarısız indirmeler yeniden denenir.
        const QVariant son = veri_->esitlemeDurumu().value(u"son"_s);
        const qint64 s = son.isNull() ? 0 : son.toLongLong();
        if (s != sonEsitleme_) {
            sonEsitleme_ = s;
            if (servis_ && s != 0)
                QMetaObject::invokeMethod(servis_, [servis = servis_, acik = eklenebilir_] {
                    servis->yenidenDene();
                    if (acik)
                        servis->grubuYenile(false);
                }, Qt::QueuedConnection);
        }
    });
    // Açılışta hesap okununca eşitleme kapalıysa: önceki oturum önbelleği silemeden kapanmış olabilir.
    connect(veri, &VeriVekili::hesapDegisti, this, &KitapVekili::kapaliysaGrubuTemizle);
    eklenebilir_ = veri->esitlemeDurumu().value(u"acik"_s).toBool();
    if (veri->hazir())
        servisiBaslat();
    kayitlarDegisti();   // liste okunduysa (kitaplarimOkundu) süpürme de buradan; hazır ile liste arasındaysa sinyalden
}

KitapVekili::~KitapVekili()
{
    durdur();
}

void KitapVekili::eklenebilirYenile()
{
    const bool acik = veri_->esitlemeDurumu().value(u"acik"_s).toBool();
    if (acik == eklenebilir_)
        return;
    eklenebilir_ = acik;
    onayiUnut();   // başka hesap olabilir; görünen Ayarlar sayfası yeniden sorar
    if (servis_)   // bekleyen eklemeler başlatıldıkları hesaba bağlı (denetim I-1)
        QMetaObject::invokeMethod(servis_, &KitapServisi::hesapDegisti, Qt::QueuedConnection);
    if (acik) {
        if (servis_)
            QMetaObject::invokeMethod(servis_, &KitapServisi::grubuGoster, Qt::QueuedConnection);
    } else {
        grubuUnut();
        kapaliysaGrubuTemizle();
    }
    emit eklenebilirDegisti();
}

void KitapVekili::cekmeDurumunuGonder()
{
    if (servis_)
        QMetaObject::invokeMethod(
            servis_, [s = servis_, bitti = veri_->esitlemeDurumu().value(u"cekmeBitti"_s).toBool()] { s->cekmeDurumuAl(bitti); },
            Qt::QueuedConnection);
}

void KitapVekili::kapaliysaGrubuTemizle()
{
    // Çıkış, 401 ya da eşitlemenin kapatılması: önbellek de silinir. Veri servisi dururken de buraya gelinir (önce
    // eşitleme kapanır, sonra hazır düşer); o zaman önbellek kalır: karar bir sonraki olay döngüsünde verilir.
    QMetaObject::invokeMethod(this, [this, nesil = nesil_] {
        if (nesil == nesil_ && servis_ && veri_->hazir() && veri_->hesapBelirlendi() && !eklenebilir_ && !sinamada_)
            QMetaObject::invokeMethod(servis_, &KitapServisi::grubuTemizle, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void KitapVekili::onayiUnut()
{
    if (onay_.isEmpty())
        return;
    onay_.clear();
    emit onayDegisti();
}

void KitapVekili::servisiBaslat()
{
    if (servis_)
        return;
    const quint64 nesil = ++nesil_;
    supuruldu_ = false;
    servisBaslangici_ = QDateTime::currentDateTime();
    is_ = new QThread(this);
    is_->setObjectName(QStringLiteral("kelam-kitap"));
    servis_ = new KitapServisi(veri_->kitapKimligiKaynagi());
    {
        QMutexLocker k(&kutu_->kilit);
        kutu_->kimlik = veri_->kitapKimligiKaynagi();
    }
    if (servisSaati_)
        servis_->saatAyarla(servisSaati_);
    if (fabrika_) {
        const SunucuFabrikasi f = fabrika_;
        servis_->sunucuFabrikasiAyarla([f](const VeriServisi::SunucuKimligi& k) { return f(k.sunucu, k.token); });
    }
    servis_->moveToThread(is_);
    // Servis kendi iş parçacığında yok edilir.
    connect(is_, &QThread::finished, servis_, &QObject::deleteLater);
    // Eski oturumun kuyrukta kalmış sinyalleri yeni oturuma karışmasın (nesil denetimi).
    connect(servis_, &KitapServisi::onayGerekli, this, [this, nesil](const QString&) {
        if (nesil == nesil_)
            emit onaySoruldu();
    });
    connect(servis_, &KitapServisi::ekleniyor, this, [this, nesil](const QString& ad, double oran) {
        if (nesil != nesil_)
            return;
        yuklenenAd_ = ad;   // eklendi bu dosyanınkidir (sinyaller sırayla gelir)
        if (yuklemeIptalEdildi_)
            return;
        ekleme_ = {{u"ad"_s, ad}, {u"oran"_s, oran}};
        emit eklemeDegisti();
    });
    connect(servis_, &KitapServisi::eklendi, this, [this, nesil](const QString& kitap) {
        if (nesil == nesil_)
            eklendi(kitap, yuklenenAd_);
    });
    connect(servis_, &KitapServisi::asilIniyor, this, [this, nesil](const QString& ad, double oran) {
        if (nesil != nesil_ || indirmeIptalEdildi_)
            return;
        ekleme_ = {{u"ad"_s, ad}, {u"oran"_s, oran}, {u"tur"_s, u"indirme"_s}};
        emit eklemeDegisti();
    });
    connect(servis_, &KitapServisi::kuyrukBosaldi, this, [this, nesil] {
        if (nesil != nesil_)
            return;
        yuklemeIptalEdildi_ = indirmeIptalEdildi_ = false;
        if (ekleme_.isEmpty())
            return;
        ekleme_.clear();
        emit eklemeDegisti();
    });
    connect(servis_, &KitapServisi::esitlemeIstendi, this, [this, nesil] {
        if (nesil == nesil_)
            veri_->esitle(u"kitap"_s);
    });
    connect(servis_, &KitapServisi::yerelDegisti, this,
            [this, nesil](const QString& kitap, const QString& durum, double oran) {
                if (nesil != nesil_)
                    return;
                if (durum == u"yok")
                    yerel_.remove(kitap);
                else
                    yerel_.insert(kitap, {durum, oran});
                if (durum != u"hazir" && durum != u"denetleniyor" && !yerelAyrinti_.value(kitap).second)
                    kapaklar_.remove(kitap);
                ogeleriKur();
            });
    // Ayrıntı yerel durumdan hemen önce gelir; kart onunla birlikte kurulur.
    connect(servis_, &KitapServisi::yerelAyrintiDegisti, this,
            [this, nesil](const QString& kitap, const QString& kod, bool kopya) {
                if (nesil != nesil_)
                    return;
                if (kod.isEmpty() && !kopya)
                    yerelAyrinti_.remove(kitap);
                else
                    yerelAyrinti_.insert(kitap, {kod, kopya});
            });
    connect(servis_, &KitapServisi::bilgiBitti, this, [this, nesil](const QString& kimlik, const QString& metin) {
        if (nesil != nesil_ || !bilgiSuren_.remove(kimlik))
            return;
        emit bilgiYazilanlarDegisti();
        emit bilgiBitti(kimlik, metin);
    });
    connect(servis_, &KitapServisi::onayDurumu, this, [this, nesil](int, bool kabul, qint64 kullanim, qint64 kota) {
        if (nesil != nesil_)
            return;
        onay_ = {{u"kabul"_s, kabul}, {u"kullanim"_s, kullanim}, {u"kota"_s, kota}};
        emit onayDegisti();
    });
    connect(servis_, &KitapServisi::hata, this, [this, nesil](const QString&, const QString& metin) {
        if (nesil == nesil_)
            emit bildirim(metin);
    });
    connect(servis_, &KitapServisi::asilIndirildi, this, [this, nesil] {
        if (nesil == nesil_)
            emit bildirim(M::ASLI_KAYDEDILDI);
    });
    connect(servis_, &KitapServisi::silindi, this, [this, nesil](const QString& kimlik) {
        if (nesil != nesil_ || bildirilenSilmeler_.contains(kimlik))
            return;
        bildirilenSilmeler_.insert(kimlik);
        ResimOnbellegi::ornek()->unut(ortakKulliyat()->kitaplarimKlasoru(kimlik));   // çözme yollarıyla aynı biçim
        emit kitapSilindi(kimlik);
    });
    connect(servis_, &KitapServisi::kitapGuncellendi, this, [this, nesil](const QString& kimlik) {
        // Aynı yoldaki yeni dosya yeniden çözülsün (eskinin çözümü ve başarısızlığı unutulur).
        ResimOnbellegi::ornek()->unut(ortakKulliyat()->kitaplarimKlasoru(kimlik));   // çözme yollarıyla aynı biçim
        if (nesil == nesil_)
            emit kitapGuncellendi(kimlik);
    });
    connect(servis_, &KitapServisi::paketBuyudu, this, [this, nesil](const QString& kimlik) {
        // Yeni bölümlerin resimleri çözülsün (bekleyen bölümün eksik resmi başarısız diye hatırlanmasın).
        ResimOnbellegi::ornek()->unut(ortakKulliyat()->kitaplarimKlasoru(kimlik));
        if (nesil == nesil_)
            emit paketBuyudu(kimlik);
    });
    connect(servis_, &KitapServisi::sayfaGoruntusu, this,
            [this, nesil](const QString& kimlik, int sayfa, const QString& yol, const QString& hata, bool yeniden) {
                if (nesil == nesil_)
                    emit sayfaGoruntusu(kimlik, sayfa, yol.isEmpty() ? QString() : QUrl::fromLocalFile(yol).toString(),
                                        hata, yeniden);
            });
    connect(servis_, &KitapServisi::grupDegisti, this, [this, nesil](const QList<GrupKitabi>& kitaplar) {
        if (nesil != nesil_ || !eklenebilir_ || sinamada_)
            return;
        grup_ = kitaplar;
        QSet<QString> bendekiler, kapaklar;
        for (const GrupKitabi& k : kitaplar) {
            kapaklar.insert(k.kapak);
            if (k.bende)
                bendekiler.insert(k.kimlik);
        }
        // Eklendi ama kaydı gelmeden silinmiş (başka cihazdan ya da onay geri çekilerek): kart yeniden basılabilir.
        gruptanEklenen_.removeIf([&](const auto& e) { return e.value() && !bendekiler.contains(e.key()); });
        // Listeden düşen kitabın kapak dosyası silinir; dönerse kapak yeniden inene dek boş kalır.
        grupKapaklari_.removeIf([&](const auto& e) { return !kapaklar.contains(e.key()); });
        grubuKur();
    });
    connect(servis_, &KitapServisi::grupKapagiHazir, this, [this, nesil](const QString& sha, const QString& yol) {
        if (nesil != nesil_ || !eklenebilir_ || sinamada_)
            return;
        grupKapaklari_.insert(sha, yol);
        grubuKur();
    });
    connect(servis_, &KitapServisi::gruptanEklemeBitti, this, [this, nesil](const QString& kimlik, bool eklendi) {
        if (nesil != nesil_)
            return;
        if (eklendi) {   // kart kaydı gelene dek "ekleniyor" kalır
            if (gruptanEklenen_.contains(kimlik))
                gruptanEklenen_.insert(kimlik, true);
            emit gruptanEklemeBitti(kimlik, true);
            return;
        }
        gruptanEklenen_.remove(kimlik);
        grubuKur();
        emit gruptanEklemeBitti(kimlik, false);
    });
    connect(servis_, &KitapServisi::paylasimBitti, this, [this, nesil](const QString& kimlik, const QString& metin) {
        if (nesil != nesil_)
            return;
        const auto suren = paylasimSuren_.constFind(kimlik);
        const bool biliniyor = suren != paylasimSuren_.cend();
        const bool paylasildi = biliniyor && *suren;
        paylasimSuren_.remove(kimlik);
        const bool grupta = halaGrupta_.remove(kimlik);
        if (metin.isEmpty() && biliniyor) {
            // A4 I1 (Android PaylasimDenetcisi.sunucuYaniti): rozet ve menü hemen; ileti pencere kapanmadan önce.
            yerelPaylasim_.insert(kimlik, {paylasildi, saat_.elapsed()});
            yerelPaylasimlariDusur();
            ogeleriKur();
            emit bildirim(paylasildi ? M::PAYLASILDI : grupta ? M::HALA_GRUPTA : M::PAYLASIM_BIRAKILDI);
        }
        emit paylasimBitti(kimlik, metin);
    });
    connect(servis_, &KitapServisi::halaGrupta, this, [this, nesil](const QString& kimlik) {
        if (nesil == nesil_)
            halaGrupta_.insert(kimlik);
    });
    is_->start();
    // Eldeki kayıtlarla başlar (servis kayıtları kendi listesinden kurar).
    const QList<KitaplarimKaydi> liste = veri_->kitaplarim();
    QMetaObject::invokeMethod(
        servis_, [s = servis_, liste, kenar = veri_->kitapKenari()] { s->kayitlarDegisti(liste, kenar); }, Qt::QueuedConnection);
    cekmeDurumunuGonder();
    if (eklenebilir_)
        QMetaObject::invokeMethod(servis_, &KitapServisi::grubuGoster, Qt::QueuedConnection);
}

void KitapVekili::durdur()
{
    // Oturum bitti (veri durdu, hesap değişti): birleşik "eklendi" iletisi önceki oturumun adlarını anmaz (m4).
    sonIletiAdlari_.clear();
    sonIletiAni_ = -1;
    if (!is_)
        return;
    {
        QMutexLocker k(&kutu_->kilit);
        kutu_->kimlik = nullptr;   // oturum bitti: bağlantı akışı sunucuya gitmez
    }
    ++nesil_;
    onayiUnut();
    grubuUnut();   // yalnız ekrandaki; önbellek sonraki açılışta gösterilir
    gecisBekleyen_.clear();   // oturum bitti (çıkış, hesap değişimi): bekleyen "eklendi" iletileri düşer
    if (!sonEklenen_.isEmpty()) {
        sonEklenen_.clear();
        emit sonEklenenDegisti();
    }
    const QHash<QString, bool> yanitsiz = std::exchange(paylasimSuren_, {});
    halaGrupta_.clear();
    yerelPaylasim_.clear();   // oturum bitti (çıkış, hesap değişimi): yerel bilgi başka hesabın kaydına karışmaz
    for (auto it = yanitsiz.cbegin(); it != yanitsiz.cend(); ++it)
        emit paylasimBitti(it.key(), M::SUNUCUYA_ULASILAMADI);
    if (const QSet<QString> bilgiYanitsiz = std::exchange(bilgiSuren_, {}); !bilgiYanitsiz.isEmpty()) {
        emit bilgiYazilanlarDegisti();
        for (const QString& kimlik : bilgiYanitsiz)
            emit bilgiBitti(kimlik, M::SUNUCUYA_ULASILAMADI);
    }
    KitapServisi* s = servis_;
    QThread* is = is_;
    s->kapat();   // süren aktarım ve ağ çağrısı kesilir (atomik, kuyruğa girmez)
    QMetaObject::invokeMethod(s, [is] { is->quit(); }, Qt::QueuedConnection);
    if (!is_->wait(QDeadlineTimer(5000))) {
        qCWarning(lcKitapVekili) << "Kitap iş parçacığı 5 sn içinde bitmedi; bırakılıyor.";
        is_->quit();
        if (!is_->wait(QDeadlineTimer(1000))) {
            is_->setParent(nullptr);   // çalışan QThread silinemez
            is_ = nullptr;
            servis_ = nullptr;
            yerel_.clear();
            yerelAyrinti_.clear();
            kapaklar_.clear();
            ogeleriKur();
            return;
        }
    }
    delete is_;
    is_ = nullptr;
    servis_ = nullptr;
    yerel_.clear();
    yerelAyrinti_.clear();
    kapaklar_.clear();
    if (!ekleme_.isEmpty()) {
        ekleme_.clear();
        emit eklemeDegisti();
    }
    ogeleriKur();
}

QVariantMap KitapVekili::metinler() const
{
    QVariantMap m;
    for (const auto& [ad, metin] : M::tumu())
        m.insert(ad, metin);
    m.insert(u"ONAY_PARAGRAFLARI"_s, M::onayParagraflari());
    m.insert(u"SIL_YALNIZ_BURADA_METNI"_s, YalnizBuradaMetinleri::SIL_METNI);
    return m;
}

// ---- kayıtlar ----

void KitapVekili::kayitlarDegisti()
{
    const QList<KitaplarimKaydi> liste = veri_->kitaplarim();
    // Hazır ile kitaplarimDegisti arasında (tembel kurulan tekil) liste henüz boştur: o boşlukla süpürülmez.
    kayitlarOkundu_ = veri_->hazir() && veri_->kitaplarimOkundu();
    if (!liste.isEmpty())   // R22: raf ilk kez dolu geldi (bu cihazdan, başka cihazdan ya da Gruptan)
        Ayarlar::ornek()->kitaplarimIpucunuKapat();
    QSet<QString> simdi, sunucuda;
    for (const KitaplarimKaydi& k : liste) {
        simdi.insert(k.kimlik);
        if (!k.yalnizBurada)
            sunucuda.insert(k.kimlik);
        bildirilenSilmeler_.remove(k.kimlik);
        if (const auto y = yerelPaylasim_.constFind(k.kimlik); y != yerelPaylasim_.cend() && y->deger == k.paylasildi)
            yerelPaylasim_.erase(y);   // kayıt aynı değerle geldi (Android kayitlarGeldi)
    }
    yerelPaylasim_.removeIf([&](const auto& e) { return !simdi.contains(e.key()); });   // kitap gitti
    QStringList dusenler;
    for (const QString& id : std::as_const(bilinenler_))
        if (!simdi.contains(id))
            dusenler.append(id);
    bilinenler_ = simdi;
    // Kaydı geldi: silinirse kartı yeniden eklenebilir görünür.
    gruptanEklenen_.removeIf([&](const auto& e) { return sunucuda.contains(e.key()); });
    if (!liste.isEmpty() || baslikVerildi_) {   // okuma yüzeyleri paketin değil kaydın adını gösterir
        QHash<QString, QPair<QString, QString>> basliklar;
        for (const KitaplarimKaydi& k : liste)
            basliklar.insert(k.kimlik, {k.baslik, k.yazar});
        ortakKulliyat()->kitaplarimBasliklariAyarla(basliklar);
        baslikVerildi_ = !basliklar.isEmpty();
    }
    if (servis_) {
        for (const QString& id : std::as_const(dusenler))
            servis_->indirmeyiKes(id);   // süren indirme (açık HTTP isteği dahil) hemen kesilir
        QMetaObject::invokeMethod(
            servis_, [s = servis_, liste, kenar = veri_->kitapKenari()] { s->kayitlarDegisti(liste, kenar); }, Qt::QueuedConnection);
        // A1 m8 (Android uzlaştırması): veri servisinin okuduğu ilk listeyle bir kez, kayıtsız kitap izleri süpürülür.
        // Liste bu oturumda okunmadıysa (kayitlarOkundu_ değil; kurucu hazır ile liste arasında) süpürülmez.
        if (kayitlarOkundu_ && !supuruldu_) {
            supuruldu_ = true;
            QMetaObject::invokeMethod(
                servis_, [s = servis_, oncesi = servisBaslangici_.addSecs(-1)] { s->kayitsizlariSupur(oncesi); },
                Qt::QueuedConnection);
        }
    }
    // Veri servisi durup yeniden başlarken liste boşalır: gerçek silme değil, bildirilmez.
    const bool gercekSilme = servis_ && veri_->hazir();
    for (const QString& id : std::as_const(dusenler)) {
        yerel_.remove(id);
        yerelAyrinti_.remove(id);
        kapaklar_.remove(id);
        if (gercekSilme && !bildirilenSilmeler_.contains(id)) {
            bildirilenSilmeler_.insert(id);
            emit kitapSilindi(id);
        }
    }
    ogeleriKur();
    grubuKur();
}

namespace {

QString kapakBul(const QString& kitap)
{
    const QDir klasor(Kaynaklar::kitaplarimKoku() + u'/' + kitap);
    const QStringList adaylar = klasor.entryList({u"cover.*"_s}, QDir::Files, QDir::Name);
    return adaylar.isEmpty() ? QString() : klasor.filePath(adaylar.first());
}

} // namespace

void KitapVekili::ogeleriKur()
{
    QList<KitaplarimKaydi> liste = veri_->kitaplarim();
    for (KitaplarimKaydi& k : liste)   // A4 I1: kayıt eşitlenene dek bu cihazdaki son paylaşma işlemi geçerli
        if (const auto y = yerelPaylasim_.constFind(k.kimlik); y != yerelPaylasim_.cend())
            k.paylasildi = y->deger;
    QHash<QString, KitaplarimOgesi> sabit;   // sınama durumunun öğeleri (EkranAl)
    for (const KitaplarimOgesi& o : std::as_const(sinamaOgeleri_)) {
        sabit.insert(o.kayit.kimlik, o);
        liste.append(o.kayit);
    }
    std::sort(liste.begin(), liste.end(), [](const KitaplarimKaydi& a, const KitaplarimKaydi& b) {
        return a.eklenme != b.eklenme ? a.eklenme > b.eklenme : a.kimlik < b.kimlik;
    });
    QList<KitaplarimOgesi> ogeler;
    QVariantList degerler;
    QSet<QString> gizlenen;
    for (KitaplarimKaydi& k : liste) {
        if (k.yalnizBurada)
            k.paylasildi = false;   // sunucuda olmayan kitap grupta da değildir
        KitaplarimOgesi o;
        o.kayit = k;
        if (const auto s = sabit.constFind(k.kimlik); s != sabit.cend()) {
            ogeler.append(*s);
            degerler.append(QVariantMap{{u"kimlik"_s, k.kimlik},       {u"baslik"_s, k.baslik},
                                        {u"yazar"_s, k.yazar},         {u"bicim"_s, bicimRozeti(k.kaynakBicimi)},
                                        {u"durum"_s, k.durum},         {u"yerelDurum"_s, s->yerelDurum},
                                        {u"paylasildi"_s, k.paylasildi}, {u"gruptan"_s, k.gruptan},
                                        {u"acilabilir"_s, kitapAcilir(*s)}});
            continue;
        }
        const auto y = yerel_.value(k.kimlik, {u"yok"_s, 0.0});
        o.yerelDurum = y.first;
        o.oran = y.second;
        const auto ayrinti = yerelAyrinti_.value(k.kimlik);
        o.yerelHata = ayrinti.first;
        o.kopyaVar = ayrinti.second;
        if (!raftaGosterilir(o)) {
            gizlenen.insert(k.kimlik);
            continue;
        }
        if (o.yerelDurum == u"hazir" || o.yerelDurum == u"denetleniyor" || o.kopyaVar) {   // inmiş kopya
            auto it = kapaklar_.find(k.kimlik);
            if (it == kapaklar_.end())
                it = kapaklar_.insert(k.kimlik, kapakBul(k.kimlik));
            o.kapakYolu = *it;
        }
        ogeler.append(o);
        degerler.append(QVariantMap{
            {u"kimlik"_s, k.kimlik},
            {u"baslik"_s, k.baslik},
            {u"yazar"_s, k.yazar},
            {u"bicim"_s, bicimRozeti(k.kaynakBicimi)},
            {u"asilAdi"_s, k.asilAdi},
            {u"durum"_s, k.durum},
            {u"hata"_s, k.hata},
            {u"yerelDurum"_s, o.yerelDurum},
            {u"oran"_s, o.oran},
            {u"yerelHata"_s, o.yerelHata},
            {u"acilabilir"_s, kitapAcilir(o)},
            {u"kapak"_s, o.kapakYolu.isEmpty() ? QString() : QUrl::fromLocalFile(o.kapakYolu).toString()},
            {u"eklenme"_s, k.eklenme},
            {u"paylasildi"_s, k.paylasildi},
            {u"gruptan"_s, k.gruptan},
            {u"pdf"_s, k.pdf ? QVariant(QVariantMap{{u"sayfa"_s, k.pdf->sayfa},
                                                     {u"biten"_s, k.pdf->biten},
                                                     {u"tahminiSn"_s, k.pdf->tahminiSn},
                                                     {u"neden"_s, k.pdf->neden},
                                                     {u"devamZamani"_s, k.pdf->devamZamani}})
                             : QVariant()},
            {u"kontrol"_s, k.denetim.kontrol},
            {u"taranmis"_s, k.denetim.taranmis},
            {u"duzenlendi"_s, k.duzenlendi},
            {u"yalnizBurada"_s, k.yalnizBurada},
        });
    }
    const bool gizliDegisti = std::exchange(gizlenenler_, gizlenen) != gizlenen;
    ogeler_ = ogeler;
    kitaplar_ = degerler;
    emit ogelerDegisti();
    emit kitaplarDegisti();
    if (gizliDegisti)
        grubuKur();   // gizlenen kitap Gruptan rafında yeniden eklenebilir
}

// ---- işlemler ----

namespace {

QString asilUzantisi(const KitaplarimKaydi& k)
{
    // Markdown paketinin aslı paket olarak kaydedilir; asıl adı .zip ise .zip kalır (MD6).
    if (k.kaynakBicimi.compare(u"textpack", Qt::CaseInsensitive) == 0)
        return k.asilAdi.endsWith(u".zip", Qt::CaseInsensitive) ? u"zip"_s : u"textpack"_s;
    return bicimRozeti(k.kaynakBicimi).toLower();
}

// Seçilen addaki uzantı kitabın uzantısı sayılır mı: Markdown'da .md ve .markdown, Markdown paketinde .textpack ve
// .zip birbirinin yerine geçer.
bool uzantiKitabin(const QString& secilen, const QString& uzanti)
{
    const auto ikili = [&](QStringView a, QStringView b) {
        return (uzanti == a || uzanti == b) && (secilen == a || secilen == b);
    };
    return secilen == uzanti || ikili(u"md", u"markdown") || ikili(u"textpack", u"zip");
}

} // namespace

bool KitapVekili::panoyaKopyala(const QString& metin)
{
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        return false;
    QClipboard* pano = QGuiApplication::clipboard();
    if (!pano)
        return false;
    pano->setText(metin);
    if (pano->text() != metin)
        return false;
    emit bildirim(M::YONERGE_KOPYALANDI);
    return true;
}

QVariantMap KitapVekili::baglantiBilgisi(const QString& adres) const
{
    return {{u"guvenli"_s, cizim::baglantiGuvenli(adres)},
            {u"anaMakine"_s, cizim::baglantiAnaMakinesi(adres)},
            {u"acilabilir"_s, cizim::baglantiAcilabilir(adres)}};
}

bool KitapVekili::disBaglantiAc(const QString& adres)
{
    // Karar ortak kuralın (cizim::acilacakAdres → baglantiAcilabilir; R16'nın istemci kapısı: yüzde kodlu "?", "#",
    // "@", satır sonu, bozuk yüzde dizisi dahil); pencerede "Aç" görünen adres burada da açılır (eşlik düzeltme m4).
    const QUrl url = cizim::acilacakAdres(adres);
    return url.isValid() && QDesktopServices::openUrl(url);
}

QString KitapVekili::acilmazNedeni(const QString& kimlik) const
{
    if (!kitaplarimKimligi(kimlik))
        return {};
    for (const KitaplarimOgesi& o : ogeler_) {
        if (o.kayit.kimlik != kimlik)
            continue;
        // Kart ile aynı kural (KartMetni): PDF'in biten bölümleri çeviri sürerken de, kalıcı indirme hatasında ve
        // "guncelle"de (A3-42) diskteki denetlenmiş kopya okunur.
        if (kitapAcilir(o))
            return {};
        if (o.kayit.durum == u"hata" && !o.kayit.yalnizBurada)
            return o.kayit.hata.isEmpty() ? M::DONUSTURULEMEDI : o.kayit.hata;
        if (o.yerelDurum == u"guncelle")
            return M::GUNCELLE;
        return kartHatali(o) ? kartMetni(o) : M::HENUZ_HAZIR_DEGIL;
    }
    return gizlenenler_.contains(kimlik) ? YalnizBuradaMetinleri::DOSYASI_YOK : M::KITAP_SILINDI;
}

void KitapVekili::ekle(const QUrl& dosya)
{
    const QString yol = dosya.isLocalFile() ? dosya.toLocalFile() : dosya.toString();
    if (!servis_ || !eklenebilir_) {
        emit bildirim(M::ESITLEME_KAPALI);
        return;
    }
    yuklemeIptalEdildi_ = false;
    sonEkleme_ = saat_.elapsed();
    if (ekleme_.isEmpty()) {   // kuyruğa giren sonraki dosyalar sürenin adını değiştirmez
        ekleme_ = {{u"ad"_s, QFileInfo(yol).fileName()}, {u"oran"_s, 0.0}};
        emit eklemeDegisti();
    }
    QMetaObject::invokeMethod(servis_, [s = servis_, yol] { s->ekle(yol); }, Qt::QueuedConnection);
}

void KitapVekili::geciciPaketiEkle(const QString& yol, const QString& sahip)
{
    if (!servis_ || !eklenebilir_) {
        emit bildirim(M::ESITLEME_KAPALI);
        baglanti::geciciPaketiSil(yol);   // kuyruğa girmeyen paket kalmaz (<önbellek>/baglanti/<iş>/ ise klasörüyle)
        return;
    }
    yuklemeIptalEdildi_ = false;
    sonEkleme_ = saat_.elapsed();
    if (ekleme_.isEmpty()) {
        ekleme_ = {{u"ad"_s, QFileInfo(yol).fileName()}, {u"oran"_s, 0.0}};
        emit eklemeDegisti();
    }
    QMetaObject::invokeMethod(servis_, [s = servis_, yol, sahip] { s->geciciEkle(yol, sahip); }, Qt::QueuedConnection);
}

void KitapVekili::onayla(bool kabul)
{
    if (!servis_)
        return;
    if (kabul)
        sonEkleme_ = saat_.elapsed();   // onay metnini okurken geçen süre sayılmaz (M13)
    // Gruptan ekleme de onay sorar: o sırada şeritte asıl indirme varsa yerinde kalır.
    if (!kabul && !ekleme_.isEmpty() && ekleme_.value(u"tur"_s).toString() != u"indirme") {
        ekleme_.clear();
        emit eklemeDegisti();
    }
    QMetaObject::invokeMethod(servis_, [s = servis_, kabul] { s->onayVer(kabul); }, Qt::QueuedConnection);
}

void KitapVekili::onayiGeriCek()
{
    if (!servis_ || !eklenebilir_) {
        emit bildirim(M::ESITLEME_GEREKLI);
        return;
    }
    kes(false);   // asıl indirme sürer
    QMetaObject::invokeMethod(servis_, &KitapServisi::onayiGeriCek, Qt::QueuedConnection);
}

QUrl KitapVekili::asilKayitAdresi(const QString& kimlik) const
{
    QString ad = u"kitap.epub"_s;
    for (const KitaplarimOgesi& o : ogeler_)
        if (o.kayit.kimlik == kimlik)
            ad = !o.kayit.asilAdi.isEmpty()
                     ? o.kayit.asilAdi
                     : (o.kayit.baslik.isEmpty() ? u"kitap"_s : o.kayit.baslik) + u'.' + asilUzantisi(o.kayit);
    ad.replace(u'/', u'-').replace(u'\\', u'-');   // ad yol olamaz
    QString d = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (d.isEmpty() || !QDir(d).exists())
        d = QDir::homePath();
    return QUrl::fromLocalFile(QDir(d).filePath(ad));
}

QString KitapVekili::dosyaHatasi(const QUrl& dosya, const QString& metin) const
{
    return M::dosyaHatasi(dosya.isLocalFile() ? dosya.toLocalFile() : dosya.path(), metin);
}

QVariantMap KitapVekili::asilHedefi(const QString& kimlik, const QUrl& secilen) const
{
    QString uzanti = u"epub"_s;
    for (const KitaplarimOgesi& o : ogeler_)
        if (o.kayit.kimlik == kimlik)
            uzanti = asilUzantisi(o.kayit);
    // Markdown'ın iki uzantısı da kitabın uzantısıdır ("Uzun.markdown" → "Uzun.markdown.md" olmaz); paketin de
    // ("yazi.zip" → "yazi.zip.textpack" olmaz).
    const QString secilenUzanti = QFileInfo(secilen.toLocalFile()).suffix().toLower();
    const bool uzantiTutar = uzantiKitabin(secilenUzanti, uzanti.toLower());
    QUrl adres = secilen;
    bool uzerineYazar = false;
    if (secilen.isLocalFile() && !uzantiTutar) {
        const QString yol = secilen.toLocalFile() + u'.' + uzanti;
        adres = QUrl::fromLocalFile(yol);
        uzerineYazar = QFileInfo::exists(yol);
    }
    return {{u"adres"_s, adres}, {u"ad"_s, adres.fileName()}, {u"uzerineYazar"_s, uzerineYazar}};
}

void KitapVekili::sil(const QString& kimlik)
{
    for (const KitaplarimOgesi& o : std::as_const(ogeler_))
        if (o.kayit.kimlik == kimlik && o.kayit.yalnizBurada) {   // sunucuda yok: eşitleme kapalıyken de kalkar
            veri_->yalnizBuradakiKitabiSil(kimlik);               // listeden düşünce paketi servis siler
            return;
        }
    if (!servis_)
        return;
    servis_->indirmeyiKes(kimlik);
    QMetaObject::invokeMethod(servis_, [s = servis_, kimlik] { s->sil(kimlik); }, Qt::QueuedConnection);
}

void KitapVekili::asliniIndir(const QString& kimlik, const QUrl& hedef)
{
    if (!servis_)
        return;
    const QString yol = hedef.isLocalFile() ? hedef.toLocalFile() : hedef.toString();
    indirmeIptalEdildi_ = false;
    if (ekleme_.isEmpty()) {   // şerit hemen açılır; sırası gelince ilerler
        ekleme_ = {{u"ad"_s, QFileInfo(yol).fileName()}, {u"oran"_s, 0.0}, {u"tur"_s, u"indirme"_s}};
        emit eklemeDegisti();
    }
    QMetaObject::invokeMethod(servis_, [s = servis_, kimlik, yol] { s->asliniIndir(kimlik, yol); },
                              Qt::QueuedConnection);
}

void KitapVekili::bilgiYaz(const QString& kimlik, const QString& baslik, const QString& yazar)
{
    if (bilgiSuren_.contains(kimlik))
        return;   // çift basış: süren istek yanıtlanır
    if (!servis_) {
        emit bilgiBitti(kimlik, M::ESITLEME_GEREKLI);
        return;
    }
    bilgiSuren_.insert(kimlik);
    emit bilgiYazilanlarDegisti();
    QMetaObject::invokeMethod(servis_, [s = servis_, kimlik, baslik, yazar] { s->bilgiYaz(kimlik, baslik, yazar); },
                              Qt::QueuedConnection);
}

void KitapVekili::sayfaGoruntusuIste(const QString& kimlik, int sayfa)
{
    if (!servis_) {
        emit sayfaGoruntusu(kimlik, sayfa, QString(), KitapMetinleri::ESITLEME_GEREKLI, true);
        return;
    }
    QMetaObject::invokeMethod(servis_, [s = servis_, kimlik, sayfa] { s->sayfaGoruntusuIste(kimlik, sayfa); },
                              Qt::QueuedConnection);
}

void KitapVekili::iptal()
{
    if (!servis_)
        return;
    // Yalnız şeritte görünen iş kesilir.
    kes(ekleme_.value(u"tur"_s).toString() == u"indirme");
}

void KitapVekili::kes(bool indirme)
{
    (indirme ? indirmeIptalEdildi_ : yuklemeIptalEdildi_) = true;
    if (!ekleme_.isEmpty() && (ekleme_.value(u"tur"_s).toString() == u"indirme") == indirme) {
        ekleme_.clear();
        emit eklemeDegisti();
    }
    // Atomik bayrak: süren istek hemen kesilir.
    servis_->iptalEt(indirme ? KitapServisi::Gorunen::AsilIndirme : KitapServisi::Gorunen::Yukleme);
}

void KitapVekili::sinamaDurumu(const std::optional<SinamaDurumu>& durum)
{
    if (!durum && !sinamada_)
        return;
    sinamada_ = durum.has_value();
    sinamaIpucu_ = durum && durum->rafIpucu;
    const bool ogelerDegisti = !sinamaOgeleri_.isEmpty() || (durum && !durum->ogeler.isEmpty());
    sinamaOgeleri_ = durum ? durum->ogeler : QList<KitaplarimOgesi>{};
    if (ogelerDegisti)
        ogeleriKur();
    eklenebilir_ = durum ? durum->eklenebilir : veri_->esitlemeDurumu().value(u"acik"_s).toBool();
    ekleme_ = durum ? durum->ekleme : QVariantMap{};
    onay_ = durum ? durum->onay : QVariantMap{};
    grubuUnut();
    if (durum) {
        grup_ = durum->grup;
        grupKapaklari_ = durum->grupKapaklari;
        for (const QString& k : durum->grupEkleniyor)
            gruptanEklenen_.insert(k, false);
        grubuKur();
    } else if (servis_ && eklenebilir_) {   // gerçek liste yeniden gösterilir
        QMetaObject::invokeMethod(servis_, &KitapServisi::grubuGoster, Qt::QueuedConnection);
    }
    emit eklenebilirDegisti();
    emit eklemeDegisti();
    emit onayDegisti();
    ipucuYenile();
}

void KitapVekili::onayiYenile()
{
    if (!servis_ || sinamada_)
        return;
    QMetaObject::invokeMethod(servis_, &KitapServisi::onayDurumuSor, Qt::QueuedConnection);
}

// ---- grupla paylaşma ----

QString KitapVekili::paylasanMetni(const QString& paylasan)
{
    return paylasan.isEmpty() ? M::PAYLASAN_ADSIZ : M::PAYLASAN.arg(paylasan);
}

QVariantMap KitapVekili::paylasimAdiSigdir(const QString& onceki, const QString& yeni) const
{
    const SigdirilmisAd s = kelam::paylasimAdiSigdir(onceki, yeni);
    return {{u"metin"_s, s.metin}, {u"imlec"_s, s.imlec}};
}

QVariantMap KitapVekili::bilgiAlaniSigdir(const QString& onceki, const QString& yeni) const
{
    const SigdirilmisAd s = kelam::bilgiAlaniSigdir(onceki, yeni);
    return {{u"metin"_s, s.metin}, {u"imlec"_s, s.imlec}};
}

QStringList KitapVekili::bilgiYazilanlar() const
{
    QStringList l(bilgiSuren_.cbegin(), bilgiSuren_.cend());
    l.sort();
    return l;
}

QString KitapVekili::paylasanOnizlemesi(const QString& ad) const
{
    return paylasanMetni(paylasimAdi(ad));
}

QSet<QString> KitapVekili::gruptanEklenenler() const
{
    const QList<QString> l = gruptanEklenen_.keys();
    return {l.cbegin(), l.cend()};
}

void KitapVekili::grubuKur()
{
    QVariantList l;
    QList<GrupKitabi> ogeler;
    if (eklenebilir_) {
        QList<GrupKitabi> sirali = grup_;
        std::stable_sort(sirali.begin(), sirali.end(),
                         [](const GrupKitabi& a, const GrupKitabi& b) { return a.paylasma > b.paylasma; });
        for (const GrupKitabi& k : std::as_const(sirali)) {
            if (k.bende || k.benim || (bilinenler_.contains(k.kimlik) && !gizlenenler_.contains(k.kimlik)))
                continue;   // G18; kaydı gelen kitap listeyi beklemez
            const QString kapak = k.kapak.isEmpty() ? QString() : grupKapaklari_.value(k.kapak);
            GrupKitabi oge = k;
            oge.kapakYolu = kapak;
            oge.paylasanMetni = paylasanMetni(k.paylasan);
            ogeler.append(oge);
            l.append(QVariantMap{
                {u"kimlik"_s, k.kimlik},
                {u"baslik"_s, k.baslik},
                {u"yazar"_s, k.yazar},
                {u"bicim"_s, bicimRozeti(k.bicim)},
                {u"kapak"_s, kapak.isEmpty() ? QString() : QUrl::fromLocalFile(kapak).toString()},
                {u"paylasanMetni"_s, paylasanMetni(k.paylasan)},
                {u"ekleniyor"_s, gruptanEklenen_.contains(k.kimlik)},
            });
        }
    }
    if (l == grupKitaplari_)
        return;
    grupKitaplari_ = l;
    grupOgeleri_ = ogeler;
    emit grupKitaplariDegisti();
}

void KitapVekili::grubuUnut()
{
    grup_.clear();
    grupKapaklari_.clear();
    gruptanEklenen_.clear();
    grubuKur();
}

void KitapVekili::yerelPaylasimSuresiAyarla(int ms)
{
    yerelPaylasimMs_ = ms;
    yerelPaylasimlariDusur();
}

void KitapVekili::yerelPaylasimlariDusur()
{
    const qint64 simdi = saat_.elapsed();
    const bool dustu = yerelPaylasim_.removeIf([&](const auto& e) { return simdi - e.value().zaman >= yerelPaylasimMs_; });
    if (dustu)
        ogeleriKur();
    if (!yerelPaylasimSaati_) {
        yerelPaylasimSaati_ = new QTimer(this);
        yerelPaylasimSaati_->setSingleShot(true);
        connect(yerelPaylasimSaati_, &QTimer::timeout, this, &KitapVekili::yerelPaylasimlariDusur);
    }
    if (yerelPaylasim_.isEmpty()) {
        yerelPaylasimSaati_->stop();
        return;
    }
    qint64 ilk = simdi;
    for (const YerelPaylasim& y : std::as_const(yerelPaylasim_))
        ilk = std::min(ilk, y.zaman);
    yerelPaylasimSaati_->start(int(std::clamp<qint64>(ilk + yerelPaylasimMs_ - simdi, 0, yerelPaylasimMs_)));
}

QString KitapVekili::sonPaylasimAdi() const
{
    return Ayarlar::ornek()->sonPaylasimAdi();
}

bool KitapVekili::paylasimBaslat(const QString& kimlik, bool paylas)
{
    if (paylasimSuren_.contains(kimlik))
        return false;
    if (!servis_ || !eklenebilir_) {
        emit paylasimBitti(kimlik, M::ESITLEME_GEREKLI);
        return false;
    }
    paylasimSuren_.insert(kimlik, paylas);
    return true;
}

void KitapVekili::paylas(const QString& kimlik, const QString& ad)
{
    if (!paylasimBaslat(kimlik, true))
        return;
    const QString onceki = sonPaylasimAdi();
    Ayarlar::ornek()->sonPaylasimAdiAyarla(paylasimAdi(ad));   // sunucuya gideceği gibi (NFC, düzeltilmiş)
    if (sonPaylasimAdi() != onceki)
        emit sonPaylasimAdiDegisti();
    QMetaObject::invokeMethod(servis_, [s = servis_, kimlik, ad] { s->paylas(kimlik, ad); }, Qt::QueuedConnection);
}

void KitapVekili::birak(const QString& kimlik)
{
    if (paylasimBaslat(kimlik, false))
        QMetaObject::invokeMethod(servis_, [s = servis_, kimlik] { s->birak(kimlik); }, Qt::QueuedConnection);
}

void KitapVekili::gruptanEkle(const QString& kimlik)
{
    if (gruptanEklenen_.contains(kimlik))
        return;
    if (!servis_ || !eklenebilir_) {
        emit bildirim(M::ESITLEME_GEREKLI);
        return;
    }
    gruptanEklenen_.insert(kimlik, false);
    grubuKur();
    QMetaObject::invokeMethod(servis_, [s = servis_, kimlik] { s->gruptanEkle(kimlik); }, Qt::QueuedConnection);
}

void KitapVekili::grubuYenile()
{
    if (servis_ && eklenebilir_ && !sinamada_)
        QMetaObject::invokeMethod(servis_, [s = servis_] { s->grubuYenile(true); }, Qt::QueuedConnection);
}

// ---- boş raf ipucu ve "eklendi" (A1 kapanışı) ----

bool KitapVekili::rafIpucu() const
{
    if (sinamada_)
        return sinamaIpucu_;
    const bool yukleniyor = !ekleme_.isEmpty() && ekleme_.value(u"tur"_s).toString() != u"indirme";
    return kayitlarOkundu_ && veri_->hazir() && kitaplar_.isEmpty() && !yukleniyor
           && !Ayarlar::ornek()->kitaplarimIpucuKapandi();
}

void KitapVekili::ipucuYenile()
{
    const bool yeni = rafIpucu();
    if (yeni == rafIpucu_)
        return;
    rafIpucu_ = yeni;
    emit rafIpucuDegisti();
}

void KitapVekili::ipucuKapat()
{
    Ayarlar::ornek()->kitaplarimIpucunuKapat();   // değişince Ayarlar::degisti → ipucuYenile
}

void KitapVekili::eklendi(const QString& kitap, const QString& ad)
{
    ipucuKapat();   // R22: kayıt eşitlemeyle sonra gelir; o arada da ipucu dönmez
    const bool azOnce = sonEkleme_ && saat_.elapsed() - *sonEkleme_ <= gecisSuresiMs_;
    if (!azOnce) {   // uzun yükleme: raf geçmez, hemen söylenir
        eklendiginiSoyle(ad);
        return;
    }
    const quint64 jeton = ++gecisJetonu_;
    gecisBekleyen_.insert(kitap, jeton);
    if (sonEklenen_ != kitap) {
        sonEklenen_ = kitap;
        emit sonEklenenDegisti();
    }
    QTimer::singleShot(gecisSuresiMs_, this, [this, kitap, ad, jeton] {
        const auto it = gecisBekleyen_.constFind(kitap);
        if (it == gecisBekleyen_.cend() || *it != jeton)
            return;   // raf geçti (görüldü) ya da oturum bitti
        gecisBekleyen_.erase(it);
        if (sonEklenen_ == kitap) {
            sonEklenen_.clear();
            emit sonEklenenDegisti();
        }
        eklendiginiSoyle(ad);
    });
}

void KitapVekili::eklendiginiSoyle(const QString& ad)
{
    // Önceki "eklendi" iletisi daha ekrandaysa yenisi onu da anar: art arda iki eklemede ikisi de söylenmiş olur. Araya
    // herhangi bir başka ileti girdiyse (iletiGosterildi; eklendi iletisi silindi) liste baştan başlar; en çok son 3 ad
    // (A1 kapanış m4, eşlik düzeltme m7).
    const qint64 simdi = saat_.elapsed();
    if (sonIletiAni_ < 0 || simdi - sonIletiAni_ > ILETI_SURESI_MS || baskaIletiGeldi_)
        sonIletiAdlari_.clear();
    baskaIletiGeldi_ = false;
    sonIletiAdlari_.append(ad);
    while (sonIletiAdlari_.size() > ILETI_AD_ENCOK)
        sonIletiAdlari_.removeFirst();
    sonIletiAni_ = simdi;
    sonEklendiMetni_ = M::KITAP_EKLENDI.arg(sonIletiAdlari_.join(u", "_s));
    emit bildirim(sonEklendiMetni_);
}

void KitapVekili::iletiGosterildi(const QString& metin)
{
    if (metin != sonEklendiMetni_)
        baskaIletiGeldi_ = true;
}

void KitapVekili::sonEklenenGoruldu()
{
    gecisBekleyen_.clear();   // Kitaplarım bekleyenlerin hepsini gösterir
    if (sonEklenen_.isEmpty())
        return;
    sonEklenen_.clear();
    emit sonEklenenDegisti();
}

} // namespace kelam
