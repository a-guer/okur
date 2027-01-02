#include "arayuz/VeriVekili.h"

#include "arayuz/VeriServisi.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/OnayMetinleri.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QJSEngine>
#include <QLocale>
#include <QLoggingCategory>
#include <QPointer>
#include <QThread>

Q_LOGGING_CATEGORY(lcVekil, "kelam.vekil")

namespace kelam {

QString sonEsitlemeMetni(const EsitlemeDurumu& d, qint64 simdi)
{
    namespace M = EsitlemeAyarMetinleri;
    if (d.baskaCihazdaKapandi)
        return M::BASKA_CIHAZDA_KAPANDI;
    if (d.alanDoldu)
        return M::ALAN_DOLDU;
    if (d.desteklenmiyor)
        return M::DESTEKLENMIYOR;
    if (!d.son)
        return M::HENUZ_YOK;
    const QDateTime son = QDateTime::fromMSecsSinceEpoch(*d.son);
    const bool yilla = son.date().year() != QDateTime::fromMSecsSinceEpoch(simdi).date().year();
    return M::SON_ONEKI
        + QLocale(QLocale::Turkish, QLocale::Turkey)
              .toString(son, yilla ? QStringLiteral("d MMM yyyy HH:mm") : QStringLiteral("d MMM HH:mm"));
}

VeriVekili::VeriVekili(QObject* ebeveyn) : QObject(ebeveyn)
{
    // Kuyruklu (iş parçacıkları arası) sinyal bağımsız değişkenleri.
    qRegisterMetaType<kelam::SozlukOzeti>();
    qRegisterMetaType<kelam::IsaretOzeti>();
    qRegisterMetaType<kelam::IsaretPlani>();
    qRegisterMetaType<kelam::Isaret>();
    qRegisterMetaType<kelam::YerImi>();
    qRegisterMetaType<kelam::PlanVerisi>();
    qRegisterMetaType<QList<kelam::KitaplarimKaydi>>();
}

std::function<std::optional<VeriServisi::SunucuKimligi>()> VeriVekili::kitapKimligiKaynagi() const
{
    if (!servis_)
        return [] { return std::optional<VeriServisi::SunucuKimligi>(); };
    return servis_->kitapKimligiKaynagi();
}

VeriVekili::~VeriVekili()
{
    // Yıkıcıda sinyal yayılmaz ve bekleme süreli: uygulama nesnesi yıkılırken kuyruktaki kapanış işlenmeyebilir
    // (önizleme aracında yeniden üretildi; sonsuz bekliyordu). Normalde aboutToQuit'te zaten durmuştur.
    kapat(false, 5000);
}

VeriVekili* VeriVekili::ornek()
{
    // Uygulama nesnesinin çocuğu: uygulama kapanırken veri iş parçacığı durdurulup beklenir.
    static QPointer<VeriVekili> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new VeriVekili(QCoreApplication::instance());
    }
    return tek;
}

VeriVekili* VeriVekili::create(QQmlEngine*, QJSEngine*)
{
    VeriVekili* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

void VeriVekili::baslat(const QString& veriDizini)
{
    durdur();
    // Uygulama kapanırken kuyruk (son konum, oturum) boşaltılarak durulur; hangi giriş noktası açtıysa.
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &VeriVekili::durdur,
            Qt::UniqueConnection);
    const quint64 nesil = ++nesil_;
    hesapNesli_ = 0;
    if (sunucuCekmesi_ != 0) {   // yeni servis: Okur sunucusunun ilk çekmesi yeniden beklenir (Anytype yazma kapısı)
        sunucuCekmesi_ = 0;
        emit sunucuCekmesiDegisti(0);
    }
    is_ = new QThread(this);
    is_->setObjectName(QStringLiteral("kelam-veri"));
    servis_ = new VeriServisi;
    servis_->kaydetmeAyarla(kaydetme_);
    if (fabrika_)
        servis_->sunucuFabrikasiAyarla(fabrika_);
    if (sirFabrikasi_)
        servis_->sirDeposuFabrikasiAyarla(sirFabrikasi_);
    if (saat_)
        servis_->saatAyarla(saat_);
    if (kayitGonder_)
        servis_->kayitGonderimiAyarla(kayitIzinleri_, kayitGonder_);
    baslatildi_ = true;
    hesapBelirlendi_ = false;
    sunumKapatmalari_ = 0;
    sunucuFarkliGuncelle();   // hesap yeniden okunana dek bilinmiyor
    servis_->moveToThread(is_);
    // Servis (ve içindeki Depo bağlantısı) açıldığı veri iş parçacığında yok edilir.
    connect(is_, &QThread::finished, servis_, &QObject::deleteLater);
    // Kuyruktaki eski bir "hazır" yeni oturuma karışmasın (durdur → baslat arasında).
    connect(servis_, &VeriServisi::hazir, this, [this, nesil](const QString& kurulum) {
        if (nesil != nesil_)
            return;
        hazir_ = true;
        kurulum_ = kurulum;
        emit hazirDegisti();
        if (servis_) {
            QMetaObject::invokeMethod(servis_, &VeriServisi::kitapDurumlariniGonder, Qt::QueuedConnection);
            QMetaObject::invokeMethod(servis_, &VeriServisi::sozlukOzetiniGonder, Qt::QueuedConnection);
            QMetaObject::invokeMethod(servis_, &VeriServisi::isaretOzetiniGonder, Qt::QueuedConnection);
            QMetaObject::invokeMethod(servis_, &VeriServisi::planVerisiniGonder, Qt::QueuedConnection);
        }
    });
    connect(servis_, &VeriServisi::kitapDurumlari, this, [this, nesil](const QList<KitapDurumu>& durumlar) {
        if (nesil != nesil_)
            return;
        // Sonucu beklenen yerel yazımın iyimser değeri korunur (bu liste ondan önce okunmuş olabilir).
        QHash<QString, KitapDurumu> yeni;
        for (const KitapDurumu& d : durumlar)
            yeni.insert(d.kimlik, d);
        for (auto it = yerelBekleyen_.cbegin(); it != yerelBekleyen_.cend(); ++it)
            if (kitapDurumlari_.contains(it.key()))
                yeni.insert(it.key(), kitapDurumlari_.value(it.key()));
        kitapDurumlari_ = yeni;
        emit kitapDurumlariYenilendi();
    });
    connect(servis_, &VeriServisi::kitapDurumuDegisti, this, [this, nesil](const KitapDurumu& d) {
        if (nesil != nesil_ || yerelBekleyen_.value(d.kimlik) > 0)
            return;   // bekleyen yerel yazımın sonucu bunu da içerecek
        kitapDurumlari_.insert(d.kimlik, d);
        emit kitapDurumuDegisti(d.kimlik);
    });
    connect(servis_, &VeriServisi::yerelKitapYazildi, this, [this, nesil](const KitapDurumu& d) {
        if (nesil != nesil_)
            return;
        const int kalan = yerelBekleyen_.value(d.kimlik) - 1;
        if (kalan > 0) {
            yerelBekleyen_.insert(d.kimlik, kalan);   // daha yeni iyimser yazım bekliyor: önbellek onu gösterir
            return;
        }
        yerelBekleyen_.remove(d.kimlik);
        kitapDurumlari_.insert(d.kimlik, d);
        emit kitapDurumuDegisti(d.kimlik);
    });
    connect(servis_, &VeriServisi::solmaAdimlari, this, [this, nesil](const QHash<QString, int>& adimlar) {
        if (nesil == nesil_)
            solmaAdimlariGoster(adimlar);
    });
    connect(servis_, &VeriServisi::boyamaKumesi, this, [this, nesil](const QSet<QString>& kume) {
        if (nesil != nesil_ || kume == boyamaKumesi_)
            return;
        boyamaKumesi_ = kume;
        emit boyamaKumesiDegisti();
    });
    connect(servis_, &VeriServisi::sozlukOzeti, this, [this, nesil](const SozlukOzeti& ozet) {
        if (nesil == nesil_)
            emit sozlukOzeti(ozet);
    });
    connect(servis_, &VeriServisi::isaretOzeti, this, [this, nesil](const IsaretOzeti& ozet) {
        if (nesil == nesil_)
            emit isaretOzeti(ozet);
    });
    connect(servis_, &VeriServisi::defterVerisi, this, [this, nesil](const anytype::DefterVerisi& v) {
        if (nesil == nesil_)
            emit defterVerisi(v);
    });
    connect(servis_, &VeriServisi::kelimeTaslaklari, this,
            [this, nesil](const QString& json, bool silindi, quint64 hesapNesli) {
                if (nesil != nesil_)
                    return;
                hesapNesli_ = hesapNesli;   // GUI duymadan önce: bundan sonraki yazımlar yeni hesabın
                emit kelimeTaslaklariGeldi(json, silindi);
            });
    connect(servis_, &VeriServisi::kelimeTaslagiYazildi, this, [this, nesil](const QString& taslak, bool yazildi) {
        if (nesil == nesil_)
            emit kelimeTaslagiYazildi(taslak, yazildi);
    });
    connect(servis_, &VeriServisi::defterTaslaklari, this, [this, nesil](const QVariantMap& taslaklar, bool silindi) {
        if (nesil == nesil_)
            emit defterTaslaklariGeldi(taslaklar, silindi);
    });
    connect(servis_, &VeriServisi::kelimeNotuDegisti, this, [this, nesil](const QString& katliAnahtar) {
        if (nesil == nesil_)
            emit kelimeNotuDegisti(katliAnahtar);
    });
    connect(servis_, &VeriServisi::defterNotuYazildi, this,
            [this, nesil](const QString& kitap, const QString& anahtar, const QString& metin) {
                if (nesil == nesil_)
                    emit defterNotuYazildi(kitap, anahtar, metin);
            });
    connect(servis_, &VeriServisi::defterNotuYazilamadi, this,
            [this, nesil](const QString& kitap, const QString& anahtar, const QString& metin, const QString& taban,
                          const QString& taslak, const QString& taslakJson, const QStringList& yaninda, quint64 yazim) {
                if (nesil == nesil_)
                    emit defterNotuYazilamadi(kitap, anahtar, metin, taban, taslak, taslakJson, yaninda, yazim);
            });
    connect(servis_, &VeriServisi::okurHesabiDegisti, this, [this, nesil] {
        if (nesil == nesil_)
            emit okurHesabiDegisti();
    });
    connect(servis_, &VeriServisi::anytypeKayitlariDegisti, this, [this, nesil] {
        if (nesil == nesil_)
            emit anytypeKayitlariDegisti();
    });
    connect(servis_, &VeriServisi::okumaKayitlariDegisti, this, [this, nesil] {
        if (nesil == nesil_)
            emit okumaKayitlariDegisti();
    });
    connect(servis_, &VeriServisi::sunucuCekmesiDegisti, this, [this, nesil](int durum) {
        if (nesil != nesil_ || sunucuCekmesi_ == durum)
            return;
        sunucuCekmesi_ = durum;
        emit sunucuCekmesiDegisti(durum);
    });
    connect(servis_, &VeriServisi::planVerisi, this, [this, nesil](const PlanVerisi& v) {
        if (nesil != nesil_ || v == planVerisi_)
            return;
        planVerisi_ = v;
        emit planVerisiDegisti();
    });
    connect(servis_, &VeriServisi::kitaplarimAdlari, this, [this, nesil](const QHash<QString, QString>& adlar) {
        if (nesil == nesil_)
            kitaplarimAdlari_ = adlar;
    });
    connect(servis_, &VeriServisi::kitapKenariOkundu, this, [this, nesil](const KitapKenari& kenar) {
        if (nesil == nesil_)
            kitapKenari_ = kenar;
    });
    connect(servis_, &VeriServisi::kitaplarimDegisti, this, [this, nesil](const QList<KitaplarimKaydi>& liste) {
        if (nesil != nesil_)
            return;
        kitaplarim_ = liste;
        kitaplarimOkundu_ = true;
        emit kitaplarimDegisti();
    });
    connect(servis_, &VeriServisi::planlarDegisti, this, [this, nesil] {
        if (nesil == nesil_)
            emit planlarDegisti();
    });
    connect(servis_, &VeriServisi::ormanHazirDegisti, this, [this, nesil](bool hazir) {
        if (nesil == nesil_)
            ormanHazirAyarla(hazir);
    });
    connect(servis_, &VeriServisi::esitlemeDurumuDegisti, this, [this, nesil](const EsitlemeDurumu& d) {
        if (nesil != nesil_ || d == esitlemeDurumu_)
            return;
        esitlemeDurumu_ = d;
        emit esitlemeDurumuDegisti();
    });
    connect(servis_, &VeriServisi::kimlikReddedildi, this, [this, nesil](quint64 kimlikNesli) {
        // Reddedilen kimlik GUI'de hâlâ geçerliyse: aradaki yeniden bağlanma yeni bir nesil açmıştır.
        if (nesil == nesil_ && kimlikNesli == kimlikNesli_)
            emit kimlikReddedildi();
    });
    connect(servis_, &VeriServisi::gidenDegisti, this, [this, nesil](int bekleyen) {
        if (nesil != nesil_)
            return;
        // Ayarlar'daki Çıkış metni güncel sayıyı göstersin (durum yalnız döngülerde gelir).
        if (esitlemeDurumu_.bekleyen != bekleyen) {
            esitlemeDurumu_.bekleyen = bekleyen;
            emit esitlemeDurumuDegisti();
        }
        emit gidenDegisti(bekleyen);
    });
    connect(servis_, &VeriServisi::onayGeriAlmaBitti, this, [this, nesil](bool basarili) {
        if (nesil == nesil_)
            emit onayGeriAlindi(basarili);
    });
    connect(servis_, &VeriServisi::esitlemeKapandi, this, [this, nesil] {
        if (nesil == nesil_)
            emit esitlemeKapandi();
    });
    connect(servis_, &VeriServisi::acilamadi, this, [this, nesil](const QString& neden) {
        if (nesil == nesil_)
            emit acilamadi(neden);
    });
    connect(servis_, &VeriServisi::hesapDegisti, this, [this, nesil](const HesapBilgisi& h) {
        if (nesil != nesil_ || (hesapBelirlendi_ && h == hesap_))
            return;
        hesapBelirlendi_ = true;
        hesap_ = h;
        emit hesapDegisti();
        emit sunumDegisti();
        sunucuFarkliGuncelle();
    });
    connect(servis_, &VeriServisi::sunumKapatmaAlindi, this, [this, nesil] {
        if (nesil != nesil_ || sunumKapatmalari_ == 0)
            return;
        --sunumKapatmalari_;
        emit sunumDegisti();
    });
    connect(servis_, &VeriServisi::sunumSonucu, this, [this, nesil](bool basarili, const QString& ileti) {
        if (nesil == nesil_)
            emit sunumSonucu(basarili, ileti);
    });
    connect(servis_, &VeriServisi::kayitBitti, this, [this, nesil](const KayitSonucu& s) {
        if (nesil == nesil_)
            emit kayitBitti(s);
    });
    is_->start();
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, veriDizini] { s->baslat(veriDizini); }, Qt::QueuedConnection);
    // Kimlik yalnız bellekte: her baslat'ta yeniden okunur, eşitleme isteklerinden önce (kuyruk sırası).
    const quint64 kimlikNesli = ++kimlikNesli_;
    QMetaObject::invokeMethod(s, [s, kimlikNesli] { s->hesapYukle(kimlikNesli); }, Qt::QueuedConnection);
}

void VeriVekili::durdur()
{
    kapat(true);
}

void VeriVekili::kapat(bool bildir, int sureMs)
{
    if (!is_)
        return;
    ++nesil_;
    // quit() doğrudan çağrılırsa o anda işlenen olay toplu işinden sonra kuyruğa girmiş çağrılar (son konum,
    // oturum) atılır. Kapanış isteği kuyruğun sonuna eklenir: önce gönderilen her şey sırayla işlenir.
    QThread* is = is_;
    // Çıkışta son döngü: kuyruktaki son konum/oturumdan SONRA çalışır (onları sunucuya taşır). Ağ en çok
    // CIKIS_DONGUSU_MS bekler: o süre dolunca süren çağrı kesilir ve kuyruktaki eşitleme istekleri ağa çıkmaz;
    // bu yüzden kapanış ağ yüzünden takılmaz (Task 4 devri). Kimlik yoksa döngü ağa çıkmadan biter.
    servis_->kapanisBaslat(CIKIS_DONGUSU_MS);
    VeriServisi* servis = servis_;
    // Gün kaydı son döngüden önce (masaüstü Orman Task 13; Görev 11 devri): okur günü bitirip uygulamayı hemen
    // kapatırsa (hiçbir ekran yeniden hesaplamadan, 19:00 geçmeden) bugün yine tamam yazılır ve son döngü onu taşır.
    QMetaObject::invokeMethod(servis, &VeriServisi::ormanGunleriniKaydet, Qt::QueuedConnection);
    QMetaObject::invokeMethod(servis, [servis] { servis->esitle(QStringLiteral("cikis")); }, Qt::QueuedConnection);
    // Kapanış raporu (OrmanRaporcu) son döngüden sonra, aynı süre içinde kuyruğa girer.
    if (bildir)
        emit kapanisBasladi();
    if (!QMetaObject::invokeMethod(servis_, [is] { is->quit(); }, Qt::QueuedConnection)) {
        // Kuyruğa eklenemediyse (olmamalı) doğrudan bitir: wait() hiçbir koşulda sonsuza dek beklemesin.
        qCWarning(lcVekil) << "Kapanış isteği kuyruğa eklenemedi; iş parçacığı doğrudan durduruluyor.";
        is_->quit();
    }
    if (sureMs < 0) {
        is_->wait();
    } else if (!is_->wait(QDeadlineTimer(sureMs))) {
        qCWarning(lcVekil) << "Veri iş parçacığı" << sureMs
                           << "ms içinde bitmedi; doğrudan durduruluyor (kuyruktaki yazımlar kaybolabilir).";
        is_->quit();
        if (!is_->wait(QDeadlineTimer(1000))) {
            // Çalışan QThread silinemez (süreç çöker): bırakılır.
            qCWarning(lcVekil) << "Veri iş parçacığı durmadı; bırakılıyor.";
            is_->setParent(nullptr);
            is_ = nullptr;
            servis_ = nullptr;
            const bool hazirdi = hazir_ || !kurulum_.isEmpty();
            hazir_ = false;
            kurulum_.clear();
            kitapDurumlari_.clear();
            yerelBekleyen_.clear();
            const bool kumeVardi = !boyamaKumesi_.isEmpty();
            boyamaKumesi_.clear();
            const bool solmaVardi = !solmaAdimlari_.isEmpty();
            solmaAdimlari_.clear();
            const bool planVardi = !(planVerisi_ == PlanVerisi{});
            planVerisi_ = {};
            const bool kitaplarimVardi = !kitaplarim_.isEmpty();
            kitaplarim_.clear();
            kitaplarimOkundu_ = false;
            // Zorla durdurmada da bildirilir: SozlukVekili bekleyen yazımlarını bırakır (Task 5 devri).
            if (bildir && hazirdi)
                emit hazirDegisti();
            if (bildir && kumeVardi)
                emit boyamaKumesiDegisti();
            if (bildir && solmaVardi)
                emit solmaAdimlariDegisti();
            if (bildir && planVardi)
                emit planVerisiDegisti();
            if (bildir && kitaplarimVardi)
                emit kitaplarimDegisti();
            if (bildir)
                ormanHazirAyarla(false);
            else
                ormanHazir_ = false;
            return;
        }
    }
    delete is_;
    is_ = nullptr;
    servis_ = nullptr;
    const bool durumVardi = !(esitlemeDurumu_ == EsitlemeDurumu{});
    esitlemeDurumu_ = {};
    if (bildir && durumVardi)
        emit esitlemeDurumuDegisti();
    const bool degisti = hazir_ || !kurulum_.isEmpty();
    hazir_ = false;
    kurulum_.clear();
    kitapDurumlari_.clear();
    yerelBekleyen_.clear();
    const bool kumeVardi = !boyamaKumesi_.isEmpty();
    boyamaKumesi_.clear();
    const bool solmaVardi = !solmaAdimlari_.isEmpty();
    solmaAdimlari_.clear();
    const bool planVardi = !(planVerisi_ == PlanVerisi{});
    planVerisi_ = {};
    const bool kitaplarimVardi = !kitaplarim_.isEmpty();
    kitaplarim_.clear();
    kitaplarimOkundu_ = false;
    if (bildir && degisti)
        emit hazirDegisti();
    if (bildir && kumeVardi)
        emit boyamaKumesiDegisti();
    if (bildir && solmaVardi)
        emit solmaAdimlariDegisti();
    if (bildir && planVardi)
        emit planVerisiDegisti();
    if (bildir && kitaplarimVardi)
        emit kitaplarimDegisti();
    if (bildir)
        ormanHazirAyarla(false);
    else
        ormanHazir_ = false;
}

void VeriVekili::ormanHazirAyarla(bool hazir)
{
    const bool onceki = ormanHazir();
    ormanHazir_ = hazir;
    if (ormanHazir() != onceki)
        emit ormanHazirDegisti();
}

void VeriVekili::ormanHazirSabitle(std::optional<bool> hazir)
{
    const bool onceki = ormanHazir();
    ormanHazirSabit_ = hazir;
    if (ormanHazir() != onceki)
        emit ormanHazirDegisti();
}

void VeriVekili::kaydetmeAyarla(bool kaydet, bool sirayla)
{
    kaydetme_ = kaydet;
    const quint64 sira = ++*kapiSirasi_;
    if (!servis_)
        return;
    if (!sirayla) {
        servis_->kaydetmeAyarla(kaydet);
        return;
    }
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, kaydet, sira, kapi = kapiSirasi_] {
        if (kapi->load() == sira)
            s->kaydetmeAyarla(kaydet);
    }, Qt::QueuedConnection);
}

void VeriVekili::konumYaz(const QString& kitap, const QString& konumJson, double ilerleme)
{
    if (!servis_) {
        qCWarning(lcVekil) << "Veri iş parçacığı çalışmıyor; konum yazılmadı.";
        return;
    }
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, kitap, konumJson, ilerleme, h = hesapNesli_] { s->konumYaz(kitap, konumJson, ilerleme, h); },
                              Qt::QueuedConnection);
    iyimserYaz(kitap, konumJson, ilerleme);
}

void VeriVekili::iyimserYaz(const QString& kitap, const QString& konumJson, double ilerleme)
{
    // KitapYazici'nın kuralları: konum alanları ve lastReadTime değişir; isFavorite/rafta ve silinmiş kaydın
    // rafta=false'ı kalır. konumJson boşsa (son okuma) yalnız lastReadTime.
    KitapDurumu d = kitapDurumlari_.value(kitap);
    d.kimlik = kitap;
    if (!konumJson.isEmpty()) {
        d.konumJson = konumJson;
        d.ilerleme = ilerleme;
        d.silindi = false;
    }
    d.sonOkuma = QDateTime::currentMSecsSinceEpoch();
    yerelBekleyen_[kitap] += 1;
    kitapDurumlari_.insert(kitap, d);
    emit kitapDurumuDegisti(kitap);
}

void VeriVekili::oturumYaz(const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum)
{
    if (!servis_) {
        qCWarning(lcVekil) << "Veri iş parçacığı çalışmıyor; okuma oturumu yazılmadı.";
        return;
    }
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, kitap, bas, son, basBolum, sonBolum, h = hesapNesli_] {
        s->oturumYaz(kitap, bas, son, basBolum, sonBolum, h);
    }, Qt::QueuedConnection);
}

void VeriVekili::bolumOkundu(const QString& kitap, int bolum, qint64 simdi)
{
    if (!servis_) {
        qCWarning(lcVekil) << "Veri iş parçacığı çalışmıyor; okunan bölüm yazılmadı.";
        return;
    }
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, kitap, bolum, simdi, h = hesapNesli_] { s->bolumOkundu(kitap, bolum, simdi, h); },
                              Qt::QueuedConnection);
}

void VeriVekili::sonOkumaYaz(const QString& kitap, const QString& yedekKonumJson, double yedekIlerleme)
{
    if (!servis_) {
        qCWarning(lcVekil) << "Veri iş parçacığı çalışmıyor; son okuma yazılmadı.";
        return;
    }
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, kitap, yedekKonumJson, yedekIlerleme, h = hesapNesli_] {
        s->sonOkumaYaz(kitap, yedekKonumJson, yedekIlerleme, h);
    },
                              Qt::QueuedConnection);
    // Depoda konum varsa yalnız lastReadTime ilerler, yoksa yedek konum yazılır (VeriServisi::sonOkumaYaz).
    const KitapDurumu eski = kitapDurumlari_.value(kitap);
    const bool konumVar = !eski.silindi && !eski.konumJson.isEmpty();
    iyimserYaz(kitap, konumVar ? QString() : yedekKonumJson, yedekIlerleme);
}

void VeriVekili::sozlukOzetiIste()
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::sozlukOzetiniGonder, Qt::QueuedConnection);
}

void VeriVekili::isaretOzetiIste()
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::isaretOzetiniGonder, Qt::QueuedConnection);
}

void VeriVekili::kelimeTaslaklariYaz(const QString& json)
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, [s = servis_, json, h = hesapNesli_] { s->kelimeTaslaklariniYaz(json, h); },
                                  Qt::QueuedConnection);
}

void VeriVekili::kelimeTaslaklariniIste()
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::kelimeTaslaklariniGonder, Qt::QueuedConnection);
}

void VeriVekili::defterTaslagiYaz(const QString& anahtar, const QString& json, const QString& eskiAnahtar, quint64 yoldaki)
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, [s = servis_, anahtar, json, eskiAnahtar, yoldaki, h = hesapNesli_] {
            s->defterTaslagiYaz(anahtar, json, h, eskiAnahtar, yoldaki);
        }, Qt::QueuedConnection);
}

void VeriVekili::yalnizBuradakiKitabiSil(const QString& kitap)
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, [s = servis_, kitap, h = hesapNesli_] { s->yalnizBuradakiKitabiSil(kitap, h); },
                                  Qt::QueuedConnection);
}

void VeriVekili::defterTaslaklariniIste()
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::defterTaslaklariniGonder, Qt::QueuedConnection);
}

void VeriVekili::defterVerisiIste(const QString& kitap)
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, [s = servis_, kitap] { s->defterVerisiniGonder(kitap); }, Qt::QueuedConnection);
}

void VeriVekili::isaretlerDisaridanYazildi(const QStringList& anahtarlar)
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, [s = servis_, anahtarlar] { s->isaretlerDisaridanYazildi(anahtarlar); },
                                  Qt::QueuedConnection);
}

void VeriVekili::sozlukDisaridanYazildi(const QStringList& notlar)
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, [s = servis_, notlar] { s->sozlukDisaridanYazildi(notlar); }, Qt::QueuedConnection);
}

void VeriVekili::planlariYenile()
{
    if (!servis_)
        return;
    QMetaObject::invokeMethod(servis_, [s = servis_] { s->planlariYenile(true); }, Qt::QueuedConnection);
    emit planlarIstendi();
}

void VeriVekili::ormanGunleriniKaydet()
{
    if (!servis_)
        return;
    QMetaObject::invokeMethod(servis_, &VeriServisi::ormanGunleriniKaydet, Qt::QueuedConnection);
    emit ormanKaydiIstendi();
}

void VeriVekili::kitapKapandi()
{
    emit kitapKapatildi();
}

void VeriVekili::kitapAcildi()
{
    emit kitapAcilisi();
}

void VeriVekili::canliKaynakAyarla(QObject* sahip, std::function<std::optional<CanliOkuma>()> kaynak)
{
    canliSahibi_ = sahip;
    canliKaynak_ = std::move(kaynak);
}

void VeriVekili::canliKaynakBirak(QObject* sahip)
{
    if (canliSahibi_ != sahip)
        return;
    canliSahibi_.clear();
    canliKaynak_ = {};
}

std::optional<CanliOkuma> VeriVekili::canliOkuma() const
{
    if (!canliSahibi_ || !canliKaynak_)
        return std::nullopt;
    return canliKaynak_();
}

void VeriVekili::okumaDegisti()
{
    emit okumaDurumuDegisti();
}

void VeriVekili::ormanRaporla(const RaporIstegi& istek)
{
    if (!servis_)
        return;
    QMetaObject::invokeMethod(servis_, [s = servis_, istek] { s->ormanRaporla(istek); }, Qt::QueuedConnection);
}

void VeriVekili::kayitSilmeleriniYap()
{
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::kayitSilmeleriniYap, Qt::QueuedConnection);
}

void VeriVekili::devirKaydi(qint64 an)
{
    if (!servis_)
        return;
    QMetaObject::invokeMethod(servis_, [s = servis_, an] { s->devirKaydi(an); }, Qt::QueuedConnection);
}

void VeriVekili::baglantiYenile()
{
    emit baglantiDegisti();
    sunucuFarkliGuncelle();
    if (baglantiVar())
        esitle(QStringLiteral("baglanti"));
}

QString VeriVekili::baglantiSunucusu() const
{
    return varsayilanSunucu().host();
}

bool VeriVekili::baglantiOrtamdan() const
{
    return !qEnvironmentVariable("KELAM_SUNUCU").trimmed().isEmpty();
}

void VeriVekili::sunucuFarkliGuncelle()
{
    bool farkli = false;
    if (hesapBelirlendi_ && !hesap_.sunucu.isEmpty()) {
        const QUrl etkin = varsayilanSunucu();
        farkli = !etkin.isEmpty() && !baglantiDosyasi::ayniSunucu(hesap_.sunucu, etkin);
    }
    if (farkli == sunucuFarkli_)
        return;
    sunucuFarkli_ = farkli;
    emit baglantiSunucusuFarkliDegisti();
}

QString VeriVekili::baglantiIceAktar(const QUrl& dosya)
{
    const baglantiDosyasi::OkumaSonucu s = baglantiDosyasi::oku(dosya.isLocalFile() ? dosya.toLocalFile() : QString());
    if (!s.bilgi)
        return s.hata;
    {
        const std::unique_ptr<QSettings> ayarlar = ayarDosyasi();
        baglantiDosyasi::kaydet(*ayarlar, *s.bilgi);
        ayarlar->sync();
        if (ayarlar->status() != QSettings::NoError) {
            qCWarning(lcVekil) << "Bağlantı dosyası ayarlara yazılamadı:" << ayarlar->fileName();
            return QStringLiteral("Bağlantı dosyası kaydedilemedi.");
        }
    }
    // Hesap (hesap.* kayıtlı; token reddedilmiş olsa da) başka bir sunucuya bağlı: hesap silinmez, yalnız uyarılır.
    const bool sunucuDegisti =
        !hesap_.sunucu.isEmpty() && !baglantiDosyasi::ayniSunucu(hesap_.sunucu, s.bilgi->kayitSunucusu);
    baglantiYenile();
    if (sunucuDegisti)
        emit baglantiSunucuDegisti();
    return {};
}

void VeriVekili::esitle(const QString& neden)
{
    if (!servis_ || !servis_->esitlemeIstegiAyir())
        return;   // çalışmıyor ya da kuyrukta zaten bir istek var (birleşir)
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, neden] { s->esitle(neden); }, Qt::QueuedConnection);
}

void VeriVekili::onayVer()
{
    if (!servis_)
        return;
    QMetaObject::invokeMethod(servis_, &VeriServisi::onayVer, Qt::QueuedConnection);
}

void VeriVekili::onayiGeriAl()
{
    if (!servis_) {
        emit onayGeriAlindi(false);
        return;
    }
    QMetaObject::invokeMethod(servis_, &VeriServisi::onayiGeriAl, Qt::QueuedConnection);
}

void VeriVekili::onayiReddet()
{
    if (!servis_)
        return;
    QMetaObject::invokeMethod(servis_, &VeriServisi::onayiReddet, Qt::QueuedConnection);
}

void VeriVekili::esitlemeyiAc()
{
    if (!servis_)
        return;
    // Bekleyen bir istek varsa bu döngü onunla birleşmiş sayılsın (bayrak); döngü yine de onaydan sonra çalışır.
    servis_->esitlemeIstegiAyir();
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s] {
        s->onayVer();
        s->esitle(QStringLiteral("onay"));
    }, Qt::QueuedConnection);
}

QString VeriVekili::esitlemeSatiri(const QVariantMap& m) const
{
    EsitlemeDurumu d;
    d.acik = m.value(QStringLiteral("acik")).toBool();
    d.desteklenmiyor = m.value(QStringLiteral("desteklenmiyor")).toBool();
    d.baskaCihazdaKapandi = m.value(QStringLiteral("baskaCihazdaKapandi")).toBool();
    d.alanDoldu = m.value(QStringLiteral("alanDoldu")).toBool();
    const QVariant son = m.value(QStringLiteral("son"));
    if (son.isValid() && !son.isNull())
        d.son = son.toLongLong();
    if (!d.acik && !d.baskaCihazdaKapandi && !d.desteklenmiyor)
        return EsitlemeAyarMetinleri::KAPALI;
    return sonEsitlemeMetni(d, QDateTime::currentMSecsSinceEpoch());
}

QString VeriVekili::cikisMetni(int bekleyen) const
{
    return CikisMetinleri::metin(bekleyen);
}

QString VeriVekili::yalnizBuradaMetni(int bekleyen) const
{
    return EsitlemeAyarMetinleri::yalnizBuradaMetni(bekleyen);
}

QString VeriVekili::parmakIziSatiri(const QString& parmakIzi) const
{
    return BaglanMetinleri::parmakIziSatiri(parmakIzi);
}

QVariantMap VeriVekili::metinler() const
{
    namespace E = EsitlemeAyarMetinleri;
    namespace O = EsitlemeOnayiMetinleri;
    namespace S = SunumMetinleri;
    return QVariantMap{
        {QStringLiteral("sunum"), QVariantMap{
            {QStringLiteral("baslik"), S::BASLIK},           {QStringLiteral("anahtar"), S::ANAHTAR},
            {QStringLiteral("metin"), S::METIN},             {QStringLiteral("ac"), S::AC},
            {QStringLiteral("vazgec"), S::VAZGEC},           {QStringLiteral("adAlani"), S::AD_ALANI},
            {QStringLiteral("adDegistir"), S::AD_DEGISTIR},  {QStringLiteral("adDegistirBaslik"), S::AD_DEGISTIR_BASLIK},
            {QStringLiteral("kaydet"), S::KAYDET},           {QStringLiteral("kapali"), S::KAPALI},
            {QStringLiteral("acik"), S::ACIK},               {QStringLiteral("bekliyor"), S::BEKLIYOR},
            {QStringLiteral("esitlemeGerekli"), S::ESITLEME_GEREKLI},
            {QStringLiteral("baglantiGerekli"), S::BAGLANTI_GEREKLI},
            {QStringLiteral("adSatiri"), S::AD_SATIRI},      {QStringLiteral("cikisUyarisi"), S::CIKIS_UYARISI},
            {QStringLiteral("yanitYok"), S::YANIT_YOK},      {QStringLiteral("cikisAcik"), S::CIKIS_ACIK},
        }},
        {QStringLiteral("anahtar"), E::ANAHTAR},
        {QStringLiteral("kapali"), E::KAPALI},
        {QStringLiteral("simdiEsitle"), E::SIMDI_ESITLE},
        {QStringLiteral("esitleniyor"), E::ESITLENIYOR},
        {QStringLiteral("kapatBaslik"), E::KAPAT_BASLIK},
        {QStringLiteral("kapatMetni"), E::KAPAT_METNI},
        {QStringLiteral("kapat"), E::KAPAT},
        {QStringLiteral("vazgec"), E::VAZGEC},
        {QStringLiteral("kapatilamadi"), E::KAPATILAMADI},
        {QStringLiteral("herCihazda"), E::HER_CIHAZDA},
        {QStringLiteral("herCihazdaMetni"), E::HER_CIHAZDA_METNI},
        {QStringLiteral("herCihazdaDugme"), E::HER_CIHAZDA_DUGME},
        {QStringLiteral("yalnizBurada"), E::YALNIZ_BURADA},
        {QStringLiteral("yalnizBuradaDugme"), E::YALNIZ_BURADA_DUGME},
        {QStringLiteral("onceEsitle"), E::ONCE_ESITLE},
        {QStringLiteral("onayBaslik"), O::BASLIK},
        {QStringLiteral("onayMetni"), O::METIN},
        {QStringLiteral("onayKabul"), O::KABUL},
        {QStringLiteral("onayRed"), O::RED},
        {QStringLiteral("cikisBaslik"), CikisMetinleri::BASLIK},
        {QStringLiteral("cikisYap"), CikisMetinleri::CIKIS_YAP},
        {QStringLiteral("sirAnahtarZinciri"), E::SIR_ANAHTAR_ZINCIRI},
        {QStringLiteral("sirDosya"), BaglanMetinleri::SIR_DOSYADA},
        {QStringLiteral("sirOturum"), BaglanMetinleri::SIR_OTURUMDA},
        {QStringLiteral("paylasimBaslik"), PaylasimAyarMetinleri::BASLIK},
        {QStringLiteral("paylasimAciklama"), PaylasimAyarMetinleri::ACIKLAMA},
        {QStringLiteral("notAnahtari"), PaylasimAyarMetinleri::NOT_ANAHTARI},
        {QStringLiteral("notAcik"), PaylasimAyarMetinleri::NOT_ACIK},
        {QStringLiteral("notKapali"), PaylasimAyarMetinleri::NOT_KAPALI},
        {QStringLiteral("canliAnahtari"), PaylasimAyarMetinleri::CANLI_ANAHTARI},
        {QStringLiteral("canliMetni"), PaylasimAyarMetinleri::CANLI_METNI},
    };
}

void VeriVekili::kimlikAyarla(const QUrl& sunucu, const QString& token, const QString& hesap)
{
    const quint64 nesil = ++kimlikNesli_;
    if (!servis_)
        return;
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, sunucu, token, hesap, nesil] { s->kimlikAyarla(sunucu, token, hesap, nesil); },
                              Qt::QueuedConnection);
}

void VeriVekili::kimlikSil()
{
    ++kimlikNesli_;
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::kimlikSil, Qt::QueuedConnection);
}

void VeriVekili::baglan(const QUrl& sunucu, const QString& kod, qint64 onayZamani)
{
    const quint64 nesil = ++kimlikNesli_;
    if (!servis_) {
        KayitSonucu s;
        s.ileti = BaglanMetinleri::DEPO_YOK;
        emit kayitBitti(s);
        return;
    }
    VeriServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, sunucu, kod, onayZamani, nesil] { s->kayitOl(sunucu, kod, onayZamani, nesil); },
                              Qt::QueuedConnection);
}

void VeriVekili::hesapDegisiminiYanitla(bool degistir)
{
    if (servis_) {
        QMetaObject::invokeMethod(servis_, [s = servis_, degistir] { s->hesapDegisiminiYanitla(degistir); },
                                  Qt::QueuedConnection);
    } else if (degistir) {
        KayitSonucu s;
        s.ileti = BaglanMetinleri::DEPO_YOK;
        emit kayitBitti(s);
    }
}

void VeriVekili::cikisYap()
{
    ++kimlikNesli_;
    if (servis_)
        QMetaObject::invokeMethod(servis_, &VeriServisi::cikis, Qt::QueuedConnection);
}

QVariantMap VeriVekili::hesap() const
{
    const HesapBilgisi& h = hesap_;
    return QVariantMap{
        {QStringLiteral("bagli"), h.bagli},
        {QStringLiteral("satir"), h.kullanici.isEmpty() ? QString() : h.hesapSatiri()},
        {QStringLiteral("parmakIzi"), h.parmakIzi},
        {QStringLiteral("kullanici"), h.kullanici},
        {QStringLiteral("ad"), h.ad},
        {QStringLiteral("cihazAdi"), h.cihazAdi},
        {QStringLiteral("sunucuCihaz"), h.sunucuCihaz},
        {QStringLiteral("reddedildi"), h.reddedildi},
        {QStringLiteral("sirDeposu"), h.sirDeposu},
    };
}

QVariantMap VeriVekili::sunum() const
{
    const bool kapaniyor = hesap_.sunumKapaniyor || sunumKapatmalari_ > 0;
    return QVariantMap{
        {QStringLiteral("gorunur"), hesap_.bagli && hesap_.yetenek.contains(SunumMetinleri::YETENEK)},
        {QStringLiteral("acik"), hesap_.sunumAcik && !kapaniyor},
        {QStringLiteral("kapaniyor"), kapaniyor},
        {QStringLiteral("belirsiz"), hesap_.sunumBelirsiz && !kapaniyor},
        {QStringLiteral("ad"), hesap_.sunumAdi},
    };
}

void VeriVekili::sunumGonder(const QString& ad, bool yalnizAd)
{
    if (!servis_) {
        emit sunumSonucu(false, SunumMetinleri::YANIT_YOK);
        return;
    }
    QMetaObject::invokeMethod(servis_, [s = servis_, hesap = hesap_.kullanici, ad, yalnizAd] { s->sunumAc(hesap, ad, yalnizAd); },
                              Qt::QueuedConnection);
}

void VeriVekili::sunumKapat()
{
    if (!servis_) {
        emit sunumSonucu(false, SunumMetinleri::KAYDEDILEMEDI);
        return;
    }
    ++sunumKapatmalari_;
    emit sunumDegisti();
    QMetaObject::invokeMethod(servis_, [s = servis_, hesap = hesap_.kullanici] { s->sunumKapat(hesap); }, Qt::QueuedConnection);
}

QVariantMap VeriVekili::esitlemeDurumu() const
{
    const EsitlemeDurumu& d = esitlemeDurumu_;
    return QVariantMap{
        {QStringLiteral("acik"), d.acik},
        {QStringLiteral("son"), d.son ? QVariant(*d.son) : QVariant()},
        {QStringLiteral("desteklenmiyor"), d.desteklenmiyor},
        {QStringLiteral("baskaCihazdaKapandi"), d.baskaCihazdaKapandi},
        {QStringLiteral("alanDoldu"), d.alanDoldu},
        {QStringLiteral("calisiyor"), d.calisiyor},
        {QStringLiteral("bekleyen"), d.bekleyen},
        {QStringLiteral("cekmeBitti"), d.cekmeBitti},
    };
}

QString VeriVekili::eklenenKitapAdi(const QString& kimlik) const
{
    return kitaplarimAdlari_.value(kimlik, KitapMetinleri::SILINMIS_KITAP);
}

void VeriVekili::boyamaKumesiGoster(const QSet<QString>& kume)
{
    if (kume == boyamaKumesi_)
        return;
    boyamaKumesi_ = kume;
    emit boyamaKumesiDegisti();
}

void VeriVekili::solmaAdimlariGoster(const QHash<QString, int>& adimlar)
{
    if (adimlar == solmaAdimlari_)
        return;
    solmaAdimlari_ = adimlar;
    emit solmaAdimlariDegisti();
}

} // namespace kelam
