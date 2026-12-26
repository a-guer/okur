#include "arayuz/KitapServisi.h"

#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/kitaplarim/EksikSayaci.h"
#include "cekirdek/kitaplarim/KitapAktarimi.h"
#include "cekirdek/kitaplarim/KitapKenari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QDirIterator>
#include <QFile>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QScopeGuard>

#include <algorithm>
#include <cmath>
#include <utility>

Q_LOGGING_CATEGORY(lcKitapServisi, "kelam.kitap.servis")

using namespace Qt::StringLiterals;

namespace kelam {

namespace M = KitapMetinleri;

namespace {

bool pdfMi(const KitaplarimKaydi& k)
{
    return k.kaynakBicimi.compare(u"pdf", Qt::CaseInsensitive) == 0;
}

// Çevirisi süren ya da duraklamış PDF'in durumu: yoklanır.
bool pdfSuruyor(const QString& durum)
{
    return durum == u"donusturuluyor" || durum == u"duraklatildi";
}

// Kendiliğinden geçebilecek indirme hatası (Android `geciciMi`): ağ, sunucu hatası, istek sınırı.
bool geciciHata(const KitapHatasi& h)
{
    return h.kod == u"ag" || h.durum >= 500 || h.durum == 429;
}

// Art arda eksik çıkan paketin yerel hata kodu (kart "indirilemedi" der; yenidenDene sınıra dek yeniden indirir).
const QString EKSIK_KODU = QStringLiteral("eksik");

} // namespace

KitapServisi::KitapServisi(KimlikKaynagi kimlik, QObject* ebeveyn)
    : KitapServisi(std::move(kimlik), Kaynaklar::kitaplarimKoku(), ortakKulliyat(), ebeveyn)
{
}

KitapServisi::KitapServisi(KimlikKaynagi kimlik, QString kok, std::shared_ptr<const Kulliyat> kulliyat,
                           QObject* ebeveyn)
    : QObject(ebeveyn), kimlik_(std::move(kimlik)), kok_(QDir::cleanPath(std::move(kok))),
      kulliyat_(std::move(kulliyat)), sayfaKoku_(Kaynaklar::sayfaGoruntusuKoku()),
      saat_([] { return qint64(QDeadlineTimer::current(Qt::PreciseTimer).deadline()); }),
      grupOnbellegi_(QFileInfo(kok_).absolutePath())
{
    qRegisterMetaType<QList<kelam::KitaplarimKaydi>>();
    yoklama_ = new QTimer(this);   // çocuk: servisle birlikte kendi iş parçacığına taşınır
    connect(yoklama_, &QTimer::timeout, this, &KitapServisi::yoklamaTiki);
}

KitapServisi::~KitapServisi() = default;

void KitapServisi::kapat()
{
    kapaniyor_.store(true);
}

void KitapServisi::iptalEt(Gorunen is)
{
    if (is == Gorunen::AsilIndirme ? asilIniyor_.load() : yukleniyor_.load())
        (is == Gorunen::AsilIndirme ? asilIptal_ : yuklemeIptal_).store(true);
    QMetaObject::invokeMethod(this, [this, is] { iptal(is); }, Qt::QueuedConnection);
}

void KitapServisi::indirmeyiKes(const QString& kitap)
{
    QMutexLocker kilit(&indirilenKilidi_);
    if (!indirilenAtomik_.isEmpty() && indirilenAtomik_ == kitap)
        indirmeIptal_.store(true);
}

std::unique_ptr<KitapSunucusu> KitapServisi::sunucuAl(const std::atomic<bool>* iptal, QString* hesap, int zamanAsimiMs)
{
    const std::optional<VeriServisi::SunucuKimligi> kimlik = kimlik_ ? kimlik_() : std::nullopt;
    if (!kimlik)
        return nullptr;
    if (hesap)
        *hesap = kimlik->sunucu.toString() + u'\n' + kimlik->token;
    std::unique_ptr<KitapSunucusu> sunucu =
        fabrika_ ? fabrika_(*kimlik)
                 : std::make_unique<HttpKitapSunucusu>(kimlik->sunucu, kimlik->token, zamanAsimiMs, [this, iptal] {
                       return kapaniyor_.load() || (iptal && iptal->load());
                   });
    if (sunucu)
        sunucu->sahip = kimlik->sahip();
    return sunucu;
}

// ---- onay ----

void KitapServisi::onayDurumuAl(KitapSunucusu& sunucu, const QString& hesap)
{
    const OnayDurumu d = sunucu.onayDurumu();
    onayliHesap_ = d.kabul ? hesap : QString();
    emit onayDurumu(d.surum, d.kabul, d.kullanim, d.kota);
}

bool KitapServisi::onayVar(KitapSunucusu& sunucu, const QString& hesap)
{
    if (onayliHesap_ != hesap)
        onayDurumuAl(sunucu, hesap);
    return onayliHesap_ == hesap;
}

// ---- yükleme ----

void KitapServisi::ekle(const QString& dosyaYolu)
{
    kuyrugaAl(dosyaYolu, {});
}

void KitapServisi::kuyrugaAl(const QString& yol, const QString& sahip)
{
    if (kapaniyor_)
        return;
    const QString bagli = bagliSahip();
    const bool bos = yuklemeler_.isEmpty() && onayBekleyen_.yol.isEmpty();
    if (bagli.isEmpty() || (!sahip.isEmpty() && sahip != bagli)) {
        if (sahip.isEmpty()) {
            geciciyiBirak(yol);
            emit hata(QString(), M::ESITLEME_KAPALI);
        } else {
            bekletilenler_.append({yol, sahip});
        }
        if (bos && !yukleniyor_.load())
            emit kuyrukBosaldi();   // vekil "ekleniyor" göstermeye başlamıştı
        return;
    }
    // Yeni tur (kuyruk boş): onay yeniden sorulur, başka cihazdan geri çekilmiş olabilir (K22). Kuyruk doluyken
    // eklenen dosya bu turun yanıtını kullanır.
    if (bos && !yuklemeSuruyor_)
        onayliHesap_.clear();
    yuklemeler_.append({yol, bagli});
    isleriYurut();
}

void KitapServisi::geciciEkle(const QString& dosyaYolu, const QString& sahip)
{
    geciciler_.insert(dosyaYolu);
    if (kapaniyor_) {
        geciciyiBirak(dosyaYolu);
        return;
    }
    kuyrugaAl(dosyaYolu, sahip);
}

QString KitapServisi::bagliSahip() const
{
    const std::optional<VeriServisi::SunucuKimligi> kimlik = kimlik_ ? kimlik_() : std::nullopt;
    return kimlik ? kimlik->sahip() : QString();
}

bool KitapServisi::onayBaskasinin(const QString& sahip) const
{
    return (!onayBekleyen_.yol.isEmpty() && onayBekleyen_.sahip != sahip)
        || ((!onayBekleyenEklemeler_.isEmpty() || !onayBekleyenPaylasimlar_.isEmpty()) && grupOnaySahibi_ != sahip);
}

void KitapServisi::hesapDegisti()
{
    if (kapaniyor_)
        return;
    if (onayBaskasinin(bagliSahip())) {   // sorulan onay önceki hesabındı: dosyası bekler, dönünce yeniden sorulur
        if (!onayBekleyen_.yol.isEmpty())
            bekletilenler_.append(std::exchange(onayBekleyen_, {}));
        grupBekleyenleriDusur(M::ESITLEME_GEREKLI);
        if (yuklemeler_.isEmpty() && !yukleniyor_.load())
            emit kuyrukBosaldi();
    }
    const QString bagli = bagliSahip();
    const QList<Yukleme> bekleyenler = std::exchange(bekletilenler_, {});
    for (const Yukleme& y : bekleyenler)
        (y.sahip == bagli ? yuklemeler_ : bekletilenler_).append(y);
    isleriYurut();
}

void KitapServisi::geciciyiBirak(const QString& yol)
{
    if (!geciciler_.remove(yol))
        return;
    baglanti::geciciPaketiSil(yol);
}

void KitapServisi::onayVer(bool kabul)
{
    if (!onayBekliyor())
        return;
    if (onayBaskasinin(bagliSahip())) {   // pencere açıkken hesap değişti: yanıt bu hesabın onayı sayılmaz (denetim I-1)
        hesapDegisti();
        return;
    }
    if (!kabul) {
        onayiDusur();
        return;
    }
    QString hesap;
    const auto sunucu = sunucuAl(nullptr, &hesap);
    if (!sunucu) {
        emit hata(QString(), M::ESITLEME_KAPALI);
        onayiDusur();
        return;
    }
    if (onayBaskasinin(sunucu->sahip)) {   // hesap tam bu arada değişti: onay yeni hesabın adına yazılmaz (denetim m-2)
        hesapDegisti();
        return;
    }
    try {
        sunucu->onay(true);
    } catch (const KitapHatasi& h) {
        emit hata(QString(), h.kullaniciMetni);
        onayiDusur();
        return;
    }
    onayliHesap_ = hesap;
    if (!onayBekleyen_.yol.isEmpty())
        yuklemeler_.prepend(onayBekleyen_);
    onayBekleyen_ = {};
    const QStringList eklemeler = std::exchange(onayBekleyenEklemeler_, {});
    const auto paylasimlar = std::exchange(onayBekleyenPaylasimlar_, {});
    try {
        onayDurumuAl(*sunucu, hesap);   // Ayarlar'daki kitap alanı satırı
    } catch (const KitapHatasi&) {
    }
    for (const QString& kitap : eklemeler)   // gruptan eklemeler ve paylaşmalar kısa istektir: yüklemelerden önce
        grupEklemesiniYap(kitap);
    for (const auto& [kitap, ad] : paylasimlar)
        paylasimiYap(kitap, ad);
    isleriYurut();
}

void KitapServisi::onayiDusur()
{
    const bool yukleme = !yuklemeler_.isEmpty() || !onayBekleyen_.yol.isEmpty();
    geciciyiBirak(onayBekleyen_.yol);
    for (const Yukleme& y : std::as_const(yuklemeler_))
        geciciyiBirak(y.yol);
    onayBekleyen_ = {};
    yuklemeler_.clear();
    grupBekleyenleriDusur(M::PAYLASIM_ONAYSIZ);
    if (yukleme)
        emit kuyrukBosaldi();
}

void KitapServisi::grupBekleyenleriDusur(const QString& paylasimMetni)
{
    const QStringList eklemeler = std::exchange(onayBekleyenEklemeler_, {});
    const auto paylasimlar = std::exchange(onayBekleyenPaylasimlar_, {});
    for (const QString& kitap : eklemeler)
        emit gruptanEklemeBitti(kitap, false);
    for (const auto& paylasim : paylasimlar)
        emit paylasimBitti(paylasim.first, paylasimMetni);
}

void KitapServisi::onayiGeriCek()
{
    if (kapaniyor_)
        return;
    iptal(Gorunen::Yukleme);   // süren ve bekleyen yüklemeler: onaysız zaten geri çevrilir
    grupBekleyenleriDusur(M::PAYLASIM_ONAYSIZ);
    onayliHesap_.clear();
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        emit hata(QString(), M::ESITLEME_GEREKLI);
        return;
    }
    try {
        sunucu->onay(false);
    } catch (const KitapHatasi& h) {
        emit hata(QString(), h.kullaniciMetni);
        return;
    }
    grupSonBasari_.reset();   // silinen kitaplardan gruptakiler yeniden eklenebilir: liste döngü sonunda yenilenir
    emit onayDurumu(0, false, 0, 0);
    emit esitlemeIstendi();   // silinen kitapların mezarları gelsin
}

void KitapServisi::onayDurumuSor()
{
    if (kapaniyor_)
        return;
    QString hesap;
    const auto sunucu = sunucuAl(nullptr, &hesap);
    if (!sunucu) {
        emit onayDurumu(0, false, 0, 0);
        return;
    }
    try {
        onayDurumuAl(*sunucu, hesap);
    } catch (const KitapHatasi& h) {
        // Ayarlar açılınca kendiliğinden sorulur: ulaşılamazsa kullanıcıya bildirilmez, satır eldeki hâliyle kalır.
        qCDebug(lcKitapServisi) << "Onay durumu alınamadı:" << h.kod;
    }
}

void KitapServisi::iptal(Gorunen is)
{
    bool bekliyordu = false;
    if (is == Gorunen::AsilIndirme) {
        bekliyordu = !asilIsleri_.isEmpty();
        asilIsleri_.clear();   // görünen ve sırasını bekleyen asıl indirmeler; kitap eklemeleri sürer
        if (asilIniyor_.load()) {
            asilIptal_.store(true);   // süren iş bırakılır; kuyrukBosaldi o iş bitince yayılır
            return;
        }
    } else {
        bekliyordu = !yuklemeler_.isEmpty() || !onayBekleyen_.yol.isEmpty();
        geciciyiBirak(onayBekleyen_.yol);
        for (const Yukleme& y : std::as_const(yuklemeler_))
            geciciyiBirak(y.yol);
        yuklemeler_.clear();   // asıl indirmeler sürer
        onayBekleyen_ = {};
        if (yukleniyor_.load()) {
            yuklemeIptal_.store(true);
            return;
        }
    }
    if (bekliyordu && yuklemeler_.isEmpty() && onayBekleyen_.yol.isEmpty() && asilIsleri_.isEmpty() && !yukleniyor_.load()
        && !asilIniyor_.load())
        emit kuyrukBosaldi();
}

void KitapServisi::dosyayiYukle(const Yukleme& is)
{
    const QString yol = is.yol;
    QString hesap;
    // Kimlik ve sunucu aynı okumadan: buradan sonraki istekler hesap değişse de dosyanın hesabına gider.
    const auto sunucu = sunucuAl(&yuklemeIptal_, &hesap);
    if (!sunucu || sunucu->sahip != is.sahip) {
        bekletilenler_.append(is);
        return;
    }
    const auto baskasinin = [&] { return bagliSahip() != is.sahip; };   // yükleme sürerken hesap değişti
    yuklemeIptal_.store(false);
    yukleniyor_.store(true);
    yuklemeSuruyor_ = true;
    const auto bitince = qScopeGuard([this] { yuklemeSuruyor_ = false; });
    const QString ad = QFileInfo(yol).fileName();
    emit ekleniyor(ad, 0);
    QString oturum;   // sunucuda açık kalan yükleme
    const auto onayIste = [&] {
        yukleniyor_.store(false);
        if (baskasinin()) {
            bekletilenler_.append(is);
            return;
        }
        const bool soruluyor = onayBekliyor();   // açık pencere bunu da yanıtlar
        onayBekleyen_ = is;
        if (!soruluyor)
            emit onayGerekli(yol);
    };
    try {
        kitapDosyasiniDenetle(yol);   // eklenemeyecek dosya için onay sorulmaz
        const bool onayli = onayVar(*sunucu, hesap);
        if (kapaniyor_ || yuklemeIptal_.load())
            throw AktarimIptali();
        if (!onayli) {
            onayIste();
            return;
        }
        const QString kitap = kitapYukle(*sunucu, yol, ad, [&](qint64 bitti, qint64 toplam) {
            emit ekleniyor(ad, toplam > 0 ? double(bitti) / double(toplam) : 0.0);
            QCoreApplication::processEvents();
            return !kapaniyor_.load() && !yuklemeIptal_.load();
        }, &oturum);
        silinenler_.remove(kitap);   // az önce silinen kitap yeniden eklendi: eski silme işareti geçersiz
        if (!baskasinin()) {   // değilse kitap kendi hesabına eklendi; yeni hesabın ekranında söylenmez
            emit eklendi(kitap);
            emit esitlemeIstendi();
            yoklamayaAl(kitap, false, u"donusturuluyor"_s);
        }
    } catch (const AktarimIptali&) {
        qCDebug(lcKitapServisi) << "Yükleme bırakıldı.";
    } catch (const KitapHatasi& h) {
        if (kapaniyor_ || yuklemeIptal_.load()) {   // kullanıcı iptali açık isteği kesti: hata değil
            qCDebug(lcKitapServisi) << "Yükleme bırakıldı.";
        } else if (h.kod == u"kitap_onayi_gerekli") {   // bilinen onay başka cihazdan geri çekilmiş
            onayliHesap_.clear();
            onayIste();
            return;
        } else if (baskasinin()) {   // hatası da (dosya adıyla) sahibinindir: dönünce yeniden denenir
            yukleniyor_.store(false);
            bekletilenler_.append(is);
            return;
        } else {
            emit hata(QString(), M::dosyaHatasi(yol, h.kullaniciMetni));   // çok dosyada hangisi olduğu görünsün
            if (h.kod == u"kota_doldu" && !oturum.isEmpty())   // kanıt doğru, dosya paya sığmıyor: oturum açık kaldı
                kapatilacakOturumlar_.append(oturum);
        }
    }
    // Kullanıcının bıraktığı yükleme sunucuda açık kalmasın (açık oturum sayısı sınırlı). Kapanışta ve ağ hatasında
    // kalır: aynı dosya yeniden eklenince kaldığı yerden sürer.
    if (!oturum.isEmpty() && yuklemeIptal_.load() && !kapaniyor_)
        kapatilacakOturumlar_.append(oturum);
    yukleniyor_.store(false);
    geciciyiBirak(yol);   // onay beklenen dosya yukarıda döner, kuyrukta kalır
}

bool KitapServisi::oturumKapatmayiYurut()
{
    if (kapatilacakOturumlar_.isEmpty())
        return false;
    const QString oturum = kapatilacakOturumlar_.takeFirst();
    const auto sunucu = sunucuAl(nullptr, nullptr, OTURUM_KAPATMA_ZAMAN_ASIMI_MS);
    if (!sunucu)
        return true;
    try {
        sunucu->yuklemeIptal(oturum);
    } catch (const KitapHatasi& h) {   // kullanıcıyı ilgilendirmez
        qCDebug(lcKitapServisi) << "Yükleme oturumu kapatılamadı:" << h.kod;
        if (h.durum == 404)
            emit esitlemeIstendi();   // son parça iptalden önce işlenmiş olabilir: kitap eklendiyse rafta görünsün
    }
    return true;
}

bool KitapServisi::yuklemeyiYurut()
{
    if (onayBekliyor() || yuklemeler_.isEmpty())
        return false;
    dosyayiYukle(yuklemeler_.takeFirst());
    if (yuklemeler_.isEmpty() && onayBekleyen_.yol.isEmpty())
        emit kuyrukBosaldi();
    return true;
}

void KitapServisi::yoklamayaAl(const QString& kitap, bool pdf, const QString& durum)
{
    const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
    donusenler_.insert(kitap, {simdi, simdi, pdf, durum});
    if (!yoklama_->isActive())
        yoklama_->start(yoklamaAraMs_);
}

void KitapServisi::yoklamaTiki()
{
    if (donusenler_.isEmpty() || kapaniyor_) {
        yoklama_->stop();
        return;
    }
    if (calisiyor_)
        return;   // iş sürerken ağa ikinci bir yoldan çıkılmaz; sonraki vuruşta
    const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
    QStringList sirasiGelen;   // EPUB/TXT her vuruşta, PDF kendi aralığında
    for (auto it = donusenler_.cbegin(); it != donusenler_.cend(); ++it)
        if (!it->pdf || simdi - it->sonYoklama >= pdfYoklamaAraMs_)
            sirasiGelen << it.key();
    if (sirasiGelen.isEmpty())
        return;
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        // EPUB/TXT yoklaması biter. PDF'ler unutulmaz: sonraki kayıt gelişinde (eşitleme) yoklama sürer.
        for (auto it = donusenler_.begin(); it != donusenler_.end();)
            it = it->pdf ? std::next(it) : donusenler_.erase(it);
        yoklama_->stop();
        return;
    }
    bool esitle = false;
    for (const QString& kitap : std::as_const(sirasiGelen)) {
        if (!donusenler_.contains(kitap))
            continue;
        donusenler_[kitap].sonYoklama = simdi;
        QString durum;
        bool silindi = false;
        try {
            durum = sunucu->durum(kitap).durum;
        } catch (const KitapHatasi& h) {
            silindi = h.durum == 404;   // öbür hatalar: sonraki vuruşta yeniden
        }
        const auto it = donusenler_.find(kitap);   // istek sürerken kayıt düşmüş olabilir
        if (it == donusenler_.end())
            continue;
        if (silindi) {
            donusenler_.erase(it);
            esitle = true;
            continue;
        }
        if (it->pdf) {
            if (durum.isEmpty())
                continue;
            if (!pdfSuruyor(durum)) {   // hazır, hata ya da başka: kayıt eşitlemeyle gelir
                donusenler_.erase(it);
                esitle = true;
            } else if (durum != it->sonDurum) {   // durakladı ya da sürdü
                it->sonDurum = durum;
                esitle = true;
            }
            continue;
        }
        if (!durum.isEmpty() && durum != u"donusturuluyor") {
            donusenler_.erase(it);
            esitle = true;
        } else if (simdi - it->baslangic > yoklamaAzamiMs_) {
            donusenler_.erase(it);   // sonraki olağan eşitleme getirir
        }
    }
    if (esitle)
        emit esitlemeIstendi();
    if (donusenler_.isEmpty())
        yoklama_->stop();
}

// ---- asıl dosya ----

void KitapServisi::asliniIndir(const QString& kitap, const QString& hedefYol)
{
    if (kapaniyor_)
        return;
    asilIsleri_.append({kitap, hedefYol});
    isleriYurut();
}

bool KitapServisi::asilIsiniYurut()
{
    if (asilIsleri_.isEmpty())
        return false;
    const AsilIsi is = asilIsleri_.takeFirst();
    // Şeritte görünür: ilerler ve İptal onu durdurur (hedefteki dosya yazılmaz).
    asilIptal_.store(false);
    asilIniyor_.store(true);
    const auto sunucu = sunucuAl(&asilIptal_);
    if (!sunucu) {
        asilIniyor_.store(false);
        emit hata(is.kitap, M::ESITLEME_GEREKLI);
        if (yuklemeler_.isEmpty() && onayBekleyen_.yol.isEmpty() && asilIsleri_.isEmpty())
            emit kuyrukBosaldi();   // vekil şeridi açmıştı
        return true;
    }
    const QString ad = QFileInfo(is.hedef).fileName();
    emit asilIniyor(ad, 0);
    try {
        asilIndir(*sunucu, is.kitap, is.hedef, [&](qint64 bitti, qint64 toplam) {
            emit asilIniyor(ad, toplam > 0 ? double(bitti) / double(toplam) : 0.0);
            QCoreApplication::processEvents();
            return !kapaniyor_.load() && !asilIptal_.load();
        });
        emit asilIndirildi(is.kitap);
    } catch (const AktarimIptali&) {
    } catch (const KitapHatasi& h) {
        if (!kapaniyor_ && !asilIptal_.load())
            emit hata(is.kitap, h.kullaniciMetni);
    }
    asilIniyor_.store(false);
    if (yuklemeler_.isEmpty() && onayBekleyen_.yol.isEmpty() && asilIsleri_.isEmpty())
        emit kuyrukBosaldi();
    return true;
}

// ---- silme ----

void KitapServisi::sil(const QString& kitap)
{
    if (kapaniyor_)
        return;
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        emit hata(kitap, M::ESITLEME_GEREKLI);
        return;
    }
    try {
        sunucu->sil(kitap);
    } catch (const KitapHatasi& h) {
        if (h.durum != 404) {   // zaten silinmişse amaç gerçekleşmiş sayılır
            emit hata(kitap, h.kullaniciMetni);
            return;
        }
    }
    silinenler_.insert(kitap);
    kayitlar_.remove(kitap);
    donusenler_.remove(kitap);
    ozetDegisti_.remove(kitap);
    basarisiz_.remove(kitap);
    degerlendirilen_.remove(kitap);
    sunucusuzKalan_.remove(kitap);
    guncelleUnut(kitap);
    if (indirilen_ == kitap)
        indirmeIptal_.store(true);   // iş bitince kayıt yok: kopya temizlenir
    else
        yerelTemizle(kitap);
    // Gruptaki kitap silindiyse Gruptan rafına dönebilir: liste bu silmenin eşitlemesinden sonra yenilenir.
    grupSonDeneme_.reset();
    grupSonBasari_.reset();
    emit silindi(kitap);
    emit esitlemeIstendi();
}

// ---- indirme ----

bool KitapServisi::yerindeKalmali(const QString& kitap) const
{
    if (!kenar_)
        return false;
    for (auto it = kenar_->kitaplar.cbegin(); it != kenar_->kitaplar.cend(); ++it)
        if (it->contains(kitap) && (it.key() == kenar_->sahip || !kitapKenari::yeriVar(kok_, it.key(), kitap)))
            return true;
    return false;
}

void KitapServisi::kenariUzlastir(const QHash<QString, KitaplarimKaydi>& yeni)
{
    kenarBekliyor_ = false;
    if (!kenar_)
        return;
    const auto iniyor = [this](const QString& id) {
        if (indirilen_ != id)
            return false;
        indirmeIptal_.store(true);
        kenarBekliyor_ = true;
        return true;
    };
    const auto bastan = [&](const QString& id) {   // paketi değişti: kitap ilk kez görülmüş gibi
        donusenler_.remove(id);
        basarisiz_.remove(id);
        degerlendirilen_.remove(id);
        sunucusuzKalan_.remove(id);
        yalnizDenetlendi_.remove(id);
        ozetDegisti_.remove(id);
        guncelleUnut(id);
        yerelTemizle(id);
        if (kayitlar_.remove(id) && yeni.contains(id))
            emit kitapGuncellendi(id);   // aynı kimlik iki hesapta: öbürünün açık kopyası kapanır
    };
    const QString sahip = kenar_->sahip;
    QHash<QString, QSet<QString>> kalan = kenar_->kitaplar;
    for (auto it = kenar_->kitaplar.cbegin(); it != kenar_->kitaplar.cend(); ++it) {
        if (it.key() == sahip)
            continue;   // kaydı yerine konamamış: paketi nerede duruyorsa kalır
        for (const QString& id : *it) {
            if (kitapKenari::yeriVar(kok_, it.key(), id) || iniyor(id))
                continue;
            if (kitapKenari::al(kok_, it.key(), id) == kitapKenari::Alma::Alindi)
                bastan(id);
            else
                qCWarning(lcKitapServisi) << "Eklenen kitap kenara alınamadı; sonra yeniden denenecek";
        }
    }
    for (const QString& id : kitapKenari::kitaplar(kok_, sahip)) {
        if (!yeni.contains(id) || kalan.value(sahip).contains(id))
            continue;
        if (!iniyor(id)) {
            bastan(id);
            if (kitapKenari::geriKoy(kok_, sahip, id))
                continue;
            qCWarning(lcKitapServisi) << "Kenardaki kitap yerine konamadı; sonra yeniden denenecek";
        }
        kalan[sahip].insert(id);
    }
    kitapKenari::yalnizBunlarKalsin(kok_, kalan);
}

void KitapServisi::kayitlarDegisti(const QList<kelam::KitaplarimKaydi>& kayitlar, const std::optional<kelam::KitapKenari>& kenar)
{
    if (kenar)
        kenar_ = kenar;
    QHash<QString, KitaplarimKaydi> yeni;
    QSet<QString> listedeki;
    for (const KitaplarimKaydi& k : kayitlar) {
        listedeki.insert(k.kimlik);
        if (!silinenler_.contains(k.kimlik))
            yeni.insert(k.kimlik, k);
    }
    silinenler_.intersect(listedeki);   // listeden düşenler artık anılmaz
    kenariUzlastir(yeni);

    const QStringList eskiler = kayitlar_.keys();
    for (const QString& id : eskiler) {
        if (yeni.contains(id))
            continue;
        donusenler_.remove(id);
        basarisiz_.remove(id);
        degerlendirilen_.remove(id);
        sunucusuzKalan_.remove(id);
        guncelleUnut(id);
        ozetDegisti_.remove(id);
        if (indirilen_ == id)
            indirmeIptal_.store(true);   // indirme kesilir; iş bitince temizlenir
        else
            yerelTemizle(id);
    }
    for (auto it = yeni.cbegin(); it != yeni.cend(); ++it) {
        const auto eski = kayitlar_.constFind(it.key());
        // Çevirisi süren ya da duraklamış PDF yoklanır (yeni kayıtta ya da durumu değişince; yoklamanın bıraktığı bayat
        // kayıt yeniden alınmaz). Kayıt başka duruma geçtiyse yoklama biter.
        const auto yoklanan = donusenler_.find(it.key());
        if (pdfMi(*it) && pdfSuruyor(it->durum) && !it->yalnizBurada) {
            if (yoklanan != donusenler_.end() && yoklanan->pdf)
                yoklanan->sonDurum = it->durum;
            else if (eski == kayitlar_.cend() || eski->durum != it->durum)
                yoklamayaAl(it.key(), true, it->durum);
        } else if (yoklanan != donusenler_.end() && yoklanan->pdf) {
            donusenler_.erase(yoklanan);
        }
        if (it->yalnizBurada) {
            // Sunucuda yok: indirilmez, yoklanmaz; kurulu kopyaya yalnizBuradakileriYurut bakar.
            if (eski == kayitlar_.cend() || !eski->yalnizBurada) {
                donusenler_.remove(it.key());
                denetlenecek_.remove(it.key());
                basarisiz_.remove(it.key());
                yalnizDenetlendi_.remove(it.key());
                sunucusuzKalan_.remove(it.key());
                guncelleUnut(it.key());
                if (indirilen_ == it.key())
                    indirmeIptal_.store(true);
            }
            continue;
        }
        if (eski != kayitlar_.cend() && eski->yalnizBurada) {   // sunucuda yeniden belirdi: olağan kitap, baştan bakılır
            basarisiz_.remove(it.key());
            degerlendirilen_.remove(it.key());
            ozetDegisti_.remove(it.key());
            guncelleUnut(it.key());
            continue;
        }
        if (eski == kayitlar_.cend()) {
            // A3-42: önceki oturumda bu özet "guncelle" çıktıysa kart hemen "guncelle"dir (hazıra dönüp manifest
            // isteğiyle yeniden "guncelle"ye geçmez, sunucuya sorulmaz); diskte kopya varsa denetlenip açılır.
            if (!guncelleOzeti_.contains(it.key()) && !it->paketOzeti.isEmpty()) {
                const QString isaret = guncelleIsareti::ozet(kok_, it.key());
                if (isaret == it->paketOzeti) {
                    guncelleOzeti_.insert(it.key(), isaret);
                    yerelAyarla(it.key(), u"guncelle"_s, 0);
                    if (!kuruluOzeti(it.key()).isEmpty())
                        guncelleDenetimi_.insert(it.key());
                } else if (!isaret.isEmpty() || QFileInfo::exists(kok_ + u"/.guncelle-"_s + it.key())) {
                    guncelleIsareti::sil(kok_, it.key());   // eski özet ya da eski sürümün kararı
                }
            }
            continue;
        }
        if (eski->paketOzeti != it->paketOzeti) {   // yeni dönüştürme: eski deneme sonucu geçersiz
            basarisiz_.remove(it.key());
            sunucusuzKalan_.remove(it.key());
            guncelleUnut(it.key());
            ozetDegisti_.remove(it.key());
            if (indirilen_ == it.key())
                indirmeIptal_.store(true);   // eski özetle iniyordu: kesilip yenisiyle yeniden başlar
        }
    }
    kayitlar_ = yeni;
    if (!donusenler_.isEmpty() && !yoklama_->isActive())
        yoklama_->start(yoklamaAraMs_);   // sunucusuz kalınca duran PDF yoklaması sürer
    isleriYurut();
}

void KitapServisi::kayitsizlariSupur(const QDateTime& oncesi)
{
    if (kapaniyor_)
        return;
    // Bağ izlenmez (QDir::removeRecursively bağın hedefini boşaltırdı): bağ ve dosya yalnız kendisi silinir.
    const auto kaldir = [](const QString& yol) {
        const QFileInfo f(yol);
        if (f.isSymLink() || !f.isDir())
            QFile::remove(yol);
        else
            QDir(yol).removeRecursively();
    };
    const auto kayitsiz = [this](const QString& id) {
        return kitaplarimKimligi(id) && !kayitlar_.contains(id) && indirilen_ != id && !yerindeKalmali(id);
    };
    const auto eski = [&oncesi](const QString& yol) {   // bağın zamanı hedefinindir: bağa bakılmaz
        const QFileInfo f(yol);
        const QDateTime degisme = f.lastModified();
        return f.isSymLink() || (degisme.isValid() && degisme < oncesi);
    };
    const QDir::Filters tumu = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
    QSet<QString> supurulen;
    const QString indirme = kok_ + u"/.indirme"_s;
    if (!QFileInfo(indirme).isSymLink())
        for (const QString& ad : QDir(indirme).entryList(tumu))
            if (kayitsiz(ad) && eski(indirme + u'/' + ad)) {
                kaldir(indirme + u'/' + ad);
                supurulen.insert(ad);
            }
    for (const QString& ad : QDir(kok_).entryList(tumu)) {
        QString id = ad;
        for (const QString& onek : {u".eski-"_s, u".eksik-"_s, u".guncelle-"_s})
            if (id.startsWith(onek)) {
                id = id.mid(onek.size());
                break;
            }
        if (kayitsiz(id) && eski(kok_ + u'/' + ad)) {
            kaldir(kok_ + u'/' + ad);
            supurulen.insert(id);
        }
    }
    if (!sayfaKoku_.isEmpty())
        for (const QString& ad : QDir(sayfaKoku_).entryList(tumu))
            if (kayitsiz(ad) && eski(sayfaKoku_ + u'/' + ad)) {
                kaldir(sayfaKoku_ + u'/' + ad);
                supurulen.insert(ad);
            }
    for (const QString& id : std::as_const(supurulen)) {
        guncelleIsareti::sil(kok_, id);
        guncelleUnut(id);
        yerelTemizle(id);   // diskte kalan yok; önbellek, külliyat kaydı ve yerel durum
    }
    if (!supurulen.isEmpty())
        qCInfo(lcKitapServisi) << "Kayıtsız kitap izi süpürüldü:" << supurulen.size();
}

void KitapServisi::cekmeDurumuAl(bool bitti)
{
    if (cekmeBitti_ == bitti)
        return;
    cekmeBitti_ = bitti;
    if (!bitti || sunucusuzKalan_.isEmpty())
        return;
    // Sunucuda olmayan kitap işaretini aldı (kayitlarDegisti çıkardı); öbürlerine olağan yoldan yeniden bakılır.
    const QSet<QString> kalanlar = std::exchange(sunucusuzKalan_, {});
    for (const QString& id : kalanlar) {
        if (guncelleOzeti_.contains(id))
            guncelleDenetimi_.insert(id);
        else
            yerelAyarla(id, u"yok"_s, 0);
    }
    isleriYurut();
}

void KitapServisi::yenidenDene()
{
    basarisiz_.clear();
    ozetDegisti_.clear();   // eşitlemeden sonra kayıt hâlâ eskiyse bir kez daha sorulur (her döngüde bir manifest)
    isleriYurut();
}

// ---- PDF ----

void KitapServisi::bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar)
{
    if (kapaniyor_)
        return;
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        emit bilgiBitti(kitap, M::ESITLEME_GEREKLI);
        return;
    }
    try {
        sunucu->bilgiYaz(kitap, baslik, yazar);
    } catch (const KitapHatasi& h) {
        if (!kapaniyor_)
            emit bilgiBitti(kitap, h.kullaniciMetni);
        return;
    }
    emit bilgiBitti(kitap, QString());
    emit esitlemeIstendi();   // yeni ad kayıtla gelir
}

void KitapServisi::sayfaGoruntusuIste(const QString& kitap, int sayfa)
{
    if (kapaniyor_)
        return;
    // Alınamadı: neden ve "Yeniden dene" anlamlı mı (Android asilHataYenidenDenenir; A3 genel denetim M3).
    const auto alinamadi = [&](const QString& metin, bool yeniden) {
        emit sayfaGoruntusu(kitap, sayfa, QString(), metin, yeniden);
    };
    // Kimlik dosya yolunun parçasıdır; geçersiz numara sunucuya hiç sorulmaz.
    if (!kitaplarimKimligi(kitap) || sayfa < 1 || sayfa > KitapSunucusu::SAYFA_NUMARASI_AZAMI) {
        alinamadi(M::SAYFA_GORUNTUSU_YOK, false);
        return;
    }
    // Önbellek hesaba bağlı (A3 genel denetim M4; Android T17 m4): başka hesabın görüntüsü verilmez. Kimlik yokken
    // (eşitleme kapalı; kapanırken grubuTemizle önbelleği boşaltır) yalnız önbellekteki görüntü verilir.
    const auto sunucu = sunucuAl(nullptr);
    if (sunucu)
        sayfaOnbelleginiSahibeBagla(grupHesabi());
    const QString klasor = sayfaKoku_ + u'/' + kitap;
    const QString yol = klasor + QStringLiteral("/%1.webp").arg(sayfa);
    if (const QFileInfo bilgi(yol); bilgi.isFile() && !bilgi.isSymLink() && bilgi.size() > 0) {
        QFile f(yol);   // en son kullanılan en son düşer
        if (f.open(QIODevice::ReadWrite))
            f.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
        emit sayfaGoruntusu(kitap, sayfa, yol, QString(), false);
        return;
    }
    if (!sunucu) {
        alinamadi(M::ESITLEME_GEREKLI, true);
        return;
    }
    const quint64 kusak = sayfaKusagi_;
    const bool kayitliydi = kayitlar_.contains(kitap);
    QByteArray veri;
    try {
        veri = sunucu->sayfaGoruntusu(kitap, sayfa);
    } catch (const KitapHatasi& h) {
        if (!kapaniyor_)
            alinamadi(h.kullaniciMetni, h.kod != u"sayfa_yok" && h.kod != u"yerel" && h.durum != 404);
        return;
    }
    // WebP olmayan yanıt (araya giren vekilin HTML'i, hatalı sunucu) kalıcı önbelleğe girmez.
    if (veri.size() < 12 || !veri.startsWith("RIFF") || veri.mid(8, 4) != "WEBP") {
        alinamadi(M::SAYFA_GORUNTUSU_YOK, false);
        return;
    }
    // İstek sürerken önbellek boşaldı (eşitleme kapandı, hesap değişti) ya da kitap düştü (klasörü silindi): görüntü
    // yazılmaz, silinmiş klasör yeniden kurulup yetim kalmaz.
    if (kusak != sayfaKusagi_) {
        alinamadi(M::SAYFA_GORUNTUSU_YOK, true);
        return;
    }
    if (kayitliydi && !kayitlar_.contains(kitap)) {
        alinamadi(M::SAYFA_GORUNTUSU_YOK, false);
        return;
    }
    QDir().mkpath(klasor);
    QSaveFile f(yol);
    if (!f.open(QIODevice::WriteOnly) || f.write(veri) != veri.size() || !f.commit()) {
        alinamadi(M::SAYFA_GORUNTUSU_YOK, true);   // disk dolu ya da yazılamıyor
        return;
    }
    sayfaOnbelleginiBuda(yol);
    emit sayfaGoruntusu(kitap, sayfa, yol, QString(), false);
}

void KitapServisi::sayfaOnbelleginiBosalt()
{
    QDir(sayfaKoku_).removeRecursively();
    ++sayfaKusagi_;   // yoldaki görüntü yazılmaz
}

void KitapServisi::sayfaOnbelleginiSahibeBagla(const QString& hesap)
{
    const QString isaret = sayfaKoku_ + u"/.sahip"_s;
    QFile f(isaret);
    if (f.open(QIODevice::ReadOnly) && QString::fromLatin1(f.readAll()) == hesap)
        return;
    f.close();
    sayfaOnbelleginiBosalt();   // başka hesabın (ya da sahibi bilinmeyen eski) görüntüleri
    QDir().mkpath(sayfaKoku_);
    QSaveFile y(isaret);
    if (y.open(QIODevice::WriteOnly) && y.write(hesap.toLatin1()) == hesap.size())
        y.commit();
}

void KitapServisi::sayfaOnbelleginiBuda(const QString& korunan)
{
    struct Dosya {
        QString yol;
        qint64 boyut;
        QDateTime zaman;
    };
    QList<Dosya> dosyalar;
    qint64 toplam = 0;
    QDirIterator it(sayfaKoku_, {u"*.webp"_s}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo b = it.fileInfo();
        dosyalar.append({b.filePath(), b.size(), b.lastModified()});
        toplam += b.size();
    }
    if (toplam <= sayfaOnbellegiAzami_)
        return;
    std::sort(dosyalar.begin(), dosyalar.end(), [](const Dosya& a, const Dosya& b) { return a.zaman < b.zaman; });
    for (const Dosya& d : std::as_const(dosyalar)) {
        if (toplam <= sayfaOnbellegiAzami_)
            break;
        if (d.yol == korunan || !QFile::remove(d.yol))
            continue;
        toplam -= d.boyut;
        QDir().rmdir(QFileInfo(d.yol).path());   // boşaldıysa kitabın klasörü de kalkar
    }
}

void KitapServisi::yerelAyarla(const QString& kitap, const QString& durum, double oran, const QString& hataKodu,
                               bool kopya)
{
    const QString kod = durum == u"hata" ? hataKodu : QString();
    kopya = kopya && (durum == u"hata" || durum == u"guncelle");
    YerelDurum& y = yerel_[kitap];
    const bool ayrinti = y.hataKodu != kod || y.kopya != kopya;
    if (!ayrinti) {
        if (y.durum == durum && y.oran == oran)
            return;
        if (y.durum == durum && durum == u"indiriliyor" && oran < 1 && std::abs(oran - y.oran) < 0.01)
            return;   // yüzde adımına süzülür
    }
    y.durum = durum;
    y.oran = oran;
    y.hataKodu = kod;
    y.kopya = kopya;
    if (ayrinti)
        emit yerelAyrintiDegisti(kitap, kod, kopya);
    emit yerelDegisti(kitap, durum, oran);
}

bool KitapServisi::kopyaKaldi(const QString& kitap) const
{
    return !kuruluPaketOzeti(kok_, kitap).isEmpty() && QFileInfo::exists(kok_ + u'/' + kitap + u"/book.json"_s);
}

void KitapServisi::guncelleKaydet(const QString& kitap, const QString& ozet)
{
    guncelleOzeti_.insert(kitap, ozet);
    guncelleIsareti::yaz(kok_, kitap, ozet);
}

void KitapServisi::guncelleUnut(const QString& kitap)
{
    guncelleOzeti_.remove(kitap);
    guncelleDenetimi_.remove(kitap);
    guncelleIsareti::sil(kok_, kitap);
}

void KitapServisi::paketiSil(const QString& kitap)
{
    QDir(kok_ + u'/' + kitap).removeRecursively();
    QDir(kok_ + u"/.indirme/"_s + kitap).removeRecursively();
    QDir(kok_ + u"/.eski-"_s + kitap).removeRecursively();   // paket değişirken kenara alınmış eski kopya
    QDir().rmdir(kok_ + u"/.indirme"_s);   // boşsa kalkar
    eksikSayaci::sil(kok_, kitap);
    kuruluOzet_.remove(kitap);
    kopyaDenetlendi_.remove(kitap);
    okunanAday_.remove(kitap);
    kulliyat_->kitaplarimUnut(kitap);
}

void KitapServisi::gecmeyeniKoru(const QString& kitap, PaketDenetimi sonuc)
{
    sunucusuzKalan_.insert(kitap);
    yerelAyarla(kitap, sonuc == PaketDenetimi::Eksik ? u"yok"_s : u"guncelle"_s, 0);
    emit kitapGuncellendi(kitap);   // R14: kopya açıktıysa okuyucu kapanır
}

void KitapServisi::eksikPaketiSil(const QString& kitap, const QString& ozet)
{
    const int onceki = eksikSayaci::sayi(kok_, kitap, ozet);   // paketiSil sayacı da kaldırır: önce okunur
    paketiSil(kitap);
    eksikSayaci::yaz(kok_, kitap, ozet, onceki + 1);
}

void KitapServisi::yerelTemizle(const QString& kitap)
{
    if (yerindeKalmali(kitap)) {
        kuruluOzet_.remove(kitap);
        kulliyat_->kitaplarimUnut(kitap);
    } else {
        paketiSil(kitap);
    }
    if (kitaplarimKimligi(kitap))
        QDir(sayfaKoku_ + u'/' + kitap).removeRecursively();   // "Aslını göster" görüntüleri
    denetlenecek_.remove(kitap);
    const auto it = yerel_.find(kitap);
    if (it == yerel_.end())
        return;
    const bool degisecek = it->durum != u"yok";
    const bool ayrinti = !it->hataKodu.isEmpty() || it->kopya;
    yerel_.erase(it);
    if (ayrinti)
        emit yerelAyrintiDegisti(kitap, QString(), false);
    if (degisecek)
        emit yerelDegisti(kitap, u"yok"_s, 0);
}

bool KitapServisi::indir(const KitaplarimKaydi& k)
{
    const QString id = k.kimlik;
    const auto sunucu = sunucuAl(&indirmeIptal_);
    if (!sunucu)
        return false;
    indirilen_ = id;
    indirmeIptal_.store(false);
    {
        QMutexLocker kilit(&indirilenKilidi_);
        indirilenAtomik_ = id;
    }
    // Yerinde bir kopya varsa bu indirme onu değiştirir (aynı özetli kopya denetimiYurut'ta kalır, buraya gelmez).
    const bool degisecek = QFileInfo::exists(kok_ + u'/' + id + u"/book.json"_s);
    // Okunan PDF (A3-37): denetlenmiş kopyası diskte ve rafta hazır. Büyüyen paketin yeni bölümleri inerken yerel durum
    // değişmez (açık kitap kilitlenmez, kart "indiriliyor"a dönmez); iptal ve geçici hata da değiştirmez, yalnız kalıcı
    // hata "hata" yazar. EPUB/TXT'nin yeni dönüştürmesinde ve "hata"/"yok" kopyada olağan yol: "indiriliyor" + oran.
    // Kalıcı hatada ya da "guncelle"de (A3-42) okunur kalmış kopya da okunandır.
    const YerelDurum onceki = yerel_.value(id);
    const bool kopyaVardi = degisecek && (onceki.durum == u"hazir" || onceki.kopya);
    const bool okunan = kopyaVardi && pdfMi(k);
    // Hata sonunda diskte okunabilir kopya kaldı mı (paketIndir yarıda kalınca eskisini geri koyar).
    const auto kopya = [&] { return kopyaVardi && kopyaKaldi(id); };
    const QJsonObject eskiMeta = degisecek ? kuruluPaketMetasi(kok_, id) : QJsonObject();   // büyüme kuralı için
    const auto yerelYaz = [&](const QString& durum) {
        if (!okunan && kayitlar_.contains(id))
            yerelAyarla(id, durum, 0);
    };
    yerelYaz(u"indiriliyor"_s);
    try {
        const QString kurulan = paketIndir(*sunucu, kok_, id, k.paketOzeti, [&](qint64 bitti, qint64 toplam) {
            if (!okunan)
                yerelAyarla(id, u"indiriliyor"_s, toplam > 0 ? double(bitti) / double(toplam) : 0.0);
            QCoreApplication::processEvents();
            return !kapaniyor_.load() && !indirmeIptal_.load();
        }, {}, DESTEKLENEN_BICIM_SURUMU);
        kulliyat_->kitaplarimUnut(id);
        bool buyudu = false;
        // Yerel durum yazıldıktan sonra, kurulur kurulmaz: büyüdüyse açık kitap açık kalır (paketBuyudu), değilse kapanır
        // (R14, raf yenidir).
        const auto bildir = qScopeGuard([&] {
            if (!degisecek)
                return;
            if (buyudu)
                emit paketBuyudu(id);
            else
                emit kitapGuncellendi(id);
        });
        QString ayrinti;
        switch (kitaplarimPaketiniDenetle(*kulliyat_, id, &ayrinti)) {
        case PaketDenetimi::Tamam:
            degerlendirilen_.insert(id, k.paketOzeti);
            kuruluOlarakIsaretle(kok_, id, kurulan);   // A3-41: yeniden açılışta okunan kopya tanınır
            buyudu = kelam::paketBuyudu(eskiMeta, kuruluPaketMetasi(kok_, id));
            sonHata_.remove(id);
            eksikSayaci::sil(kok_, id);
            yerelAyarla(id, u"hazir"_s, 1);
            break;
        case PaketDenetimi::YeniSurumGerekli:
        case PaketDenetimi::MetinUyusmuyor:
            // Bu uygulama bu paketi okuyamaz (yeni biçim) ya da metin kayar: kopya tutulmaz.
            paketiSil(id);
            guncelleKaydet(id, k.paketOzeti);
            yerelAyarla(id, u"guncelle"_s, 0);
            break;
        case PaketDenetimi::Eksik:
            eksikPaketiSil(id, k.paketOzeti);
            basarisiz_.insert(id);
            yerelAyarla(id, u"hata"_s, 0, EKSIK_KODU);
            emit hata(id, M::YUKLEME_BOZULDU);
            break;
        }
    } catch (const AktarimIptali&) {
        // Kayıt düştüyse aşağıda temizlenir; yoksa (özet değişti, kapanış) yarım indirme .indirme'de kalır.
        yerelYaz(u"yok"_s);
    } catch (const KitapHatasi& h) {
        if (kapaniyor_ || indirmeIptal_.load()) {   // iptal açık isteği kesti: başarısızlık sayılmaz
            yerelYaz(u"yok"_s);
        } else if (h.kod == YENI_BICIM_GEREKLI) {
            // Manifest bu sürümün okuyamayacağı biçimi bildirdi: hiçbir dosya inmedi, okunabilen kopya (varsa) yerinde
            // kalır ve açılır (A3-42); aynı özetle yeniden denenmez, karar yeniden açılışa da kalır (Android
            // YeniBicimGerekli → GUNCELLE).
            guncelleKaydet(id, k.paketOzeti);
            yerelAyarla(id, u"guncelle"_s, 0, {}, kopya());
        } else if (h.kod == PAKET_OZETI_DEGISTI) {
            // Sunucudaki paket kayıttakinden önde (büyüyen paket yayımlandı, kayıt henüz gelmedi): hata değil; aynı
            // kayıtla yeniden denenmez, yeni kayıt (ya da eşitleme döngüsü) yeni işi kurar.
            ozetDegisti_.insert(id, k.paketOzeti);
            yerelYaz(u"yok"_s);
        } else if (okunan && geciciHata(h)) {
            // Okunan kopya yerinde kalır; sonraki eşitleme döngüsünde (yenidenDene) yeniden denenir. Görünmez: önceki
            // kalıcı hatanın kodu da kalkar (Android N-1). Önceki "guncelle" eski özetin kararıydı (yeni özet geldi,
            // karar unutuldu): kart "Okur'u güncelle"de kalmaz (A3 genel denetim M8; Android GUNCELLE'yi sıfırlar).
            basarisiz_.insert(id);
            if (onceki.durum == u"hata" || onceki.durum == u"guncelle")
                yerelAyarla(id, u"hazir"_s, 1);
        } else {
            // Kalıcı hata görünür, kodu kartta (A3-38; okunan PDF'te de, kopya diskte kalır ve açılır). Geçici hata
            // kodsuzdur: kart olağan metinde kalır, sonraki döngüde yeniden denenir.
            basarisiz_.insert(id);
            yerelAyarla(id, u"hata"_s, 0, geciciHata(h) ? QString() : (h.kod.isEmpty() ? u"hata"_s : h.kod), kopya());
            if (sonHata_.value(id) != h.kullaniciMetni) {   // kalıcı arızada her döngüde aynı bildirim yinelenmez
                sonHata_.insert(id, h.kullaniciMetni);
                emit hata(id, h.kullaniciMetni);
            }
        }
    }
    // paketIndir klasörü değiştirmiş (ya da yarıda kalmış eski kopyayı geri koymuş) olabilir: işaret diskten yeniden okunur.
    kuruluOzet_.remove(id);
    kopyaDenetlendi_.remove(id);
    indirilen_.clear();
    {
        QMutexLocker kilit(&indirilenKilidi_);
        indirilenAtomik_.clear();
    }
    if (kenarBekliyor_) {   // iş sürerken hesap değişti
        const QSet<QString> silinenler = silinenler_;   // liste onlarsız veriliyor: unutulmasınlar
        kayitlarDegisti(kayitlar_.values());
        silinenler_ = silinenler;
    }
    if (!kayitlar_.contains(id))
        yerelTemizle(id);
    return true;
}

QString KitapServisi::kuruluOzeti(const QString& kitap) const
{
    auto it = kuruluOzet_.constFind(kitap);
    if (it == kuruluOzet_.cend())
        it = kuruluOzet_.insert(kitap, kuruluPaketOzeti(kok_, kitap));
    return *it;
}

QList<KitaplarimKaydi> KitapServisi::bekleyenHazirlar() const
{
    QList<KitaplarimKaydi> l;
    for (const KitaplarimKaydi& k : kayitlar_)
        if (indirilebilir(k) && !k.yalnizBurada && !basarisiz_.contains(k.kimlik)
            && !sunucusuzKalan_.contains(k.kimlik)
            && guncelleOzeti_.value(k.kimlik) != k.paketOzeti     // bu uygulama okuyamıyor
            && degerlendirilen_.value(k.kimlik) != k.paketOzeti   // zaten indirilmiş ve denetlenmiş
            && !(yerel_.value(k.kimlik).durum == u"hazir"         // kurulu kopya zaten bu özet (indirilirken
                 && kuruluOzeti(k.kimlik) == k.paketOzeti)        //   büyüyüp kayıttan önce kurulmuş)
            && ozetDegisti_.value(k.kimlik) != k.paketOzeti)      // sunucu bu kayıttan önde: yeni kayıt beklenir
            l.append(k);
    std::sort(l.begin(), l.end(), [](const KitaplarimKaydi& a, const KitaplarimKaydi& b) {
        return a.eklenme != b.eklenme ? a.eklenme < b.eklenme : a.kimlik < b.kimlik;
    });
    return l;
}

bool KitapServisi::denetimiYurut()
{
    // Önce hepsi işaretlenir: sırasını bekleyen inmiş kitap rafta "İndirilecek" görünmez.
    // Denetlenen: özeti kayıtla aynı kopya (kurulu işaret; tutmazsa dosyalardan hesap: işaretsiz eski kopya ya da
    // dosyaları yerinde değişmiş kopya, R14) ya da okunan PDF kopyası (A3-41): yeniden açılışta kayıt büyümüş ya da
    // geride kalmış olsa da diskteki geçerli kopya bir kez denetlenip "hazır" olur; yeni bölümleri indir() okunan
    // yoldan, yerel durumu değiştirmeden indirir.
    const auto denetlenebilir = [this](const KitaplarimKaydi& k) {
        okunanAday_.remove(k.kimlik);
        const QString kurulu = kuruluOzeti(k.kimlik);
        if (kurulu == k.paketOzeti || yerelPaketOzeti(kok_, k.kimlik) == k.paketOzeti)
            return true;
        const QString yerelDurum = yerel_.value(k.kimlik).durum;
        if (pdfMi(k) && !kurulu.isEmpty() && kopyaDenetlendi_.value(k.kimlik) != kurulu
            && yerelDurum != u"hazir" && yerelDurum != u"hata"     // "hata"dan sonra olağan yol (Android N-1)
            && yerelDurum != u"guncelle") {                        // "guncelle"nin kopyası ayrı denetlenir
            okunanAday_.insert(k.kimlik, kurulu);
            return true;
        }
        return false;
    };
    std::optional<KitaplarimKaydi> siradaki;
    for (const KitaplarimKaydi& k : bekleyenHazirlar()) {
        const QString& id = k.kimlik;
        if (denetlenecek_.value(id) != k.paketOzeti) {
            if (!denetlenebilir(k)) {
                denetlenecek_.remove(id);
                if (yerel_.value(id).durum == u"denetleniyor")
                    yerelAyarla(id, u"yok"_s, 0);   // beklerken kaydın özeti değişti: yeniden inecek
                continue;
            }
            denetlenecek_.insert(id, k.paketOzeti);
            yerelAyarla(id, u"denetleniyor"_s, 0);
        }
        siradaki = k;   // sonuncusu en yeni eklenen
    }
    if (!siradaki)
        return kopyaDenetiminiYurut();
    const QString id = siradaki->kimlik;
    denetlenecek_.remove(id);
    const std::optional<QString> okunan =
        okunanAday_.contains(id) ? std::optional(okunanAday_.take(id)) : std::nullopt;
    const PaketDenetimi sonuc = kitaplarimPaketiniDenetle(*kulliyat_, id);
    if (sonuc != PaketDenetimi::Tamam && !silinebilir()) {
        gecmeyeniKoru(id, sonuc);
        return true;
    }
    switch (sonuc) {
    case PaketDenetimi::Tamam:
        if (okunan) {
            kopyaDenetlendi_.insert(id, *okunan);   // okunan PDF: kayıt farklı, indirme sırada kalır
        } else {
            if (kuruluOzeti(id) != siradaki->paketOzeti) {   // işaretsiz ya da işareti eski: dosyalar kayıtla aynı
                kuruluOlarakIsaretle(kok_, id, siradaki->paketOzeti);
                kuruluOzet_.remove(id);
            }
            degerlendirilen_.insert(id, siradaki->paketOzeti);
        }
        eksikSayaci::sil(kok_, id);
        yerelAyarla(id, u"hazir"_s, 1);
        break;
    case PaketDenetimi::YeniSurumGerekli:
    case PaketDenetimi::MetinUyusmuyor:
        // Okunamayan ya da metni kaymış kopya tutulmaz (Kulliyat onu yine açardı); yeniden inmez.
        paketiSil(id);
        guncelleKaydet(id, siradaki->paketOzeti);
        yerelAyarla(id, u"guncelle"_s, 0);
        emit kitapGuncellendi(id);   // R14: kopya açıktıysa (servis yeniden kurulduysa) okuyucu kapanır
        break;
    case PaketDenetimi::Eksik:
        eksikPaketiSil(id, siradaki->paketOzeti);   // yarım kalmış kopya: yeniden indirilir (sınıra dek)
        yerelAyarla(id, u"yok"_s, 0);
        emit kitapGuncellendi(id);
        break;
    }
    return true;
}

bool KitapServisi::kopyaDenetiminiYurut()
{
    // A3 genel denetim I2: indirilemeyen PDF kaydı (sunucuda "hata"ya düşmüş, yarıda kalmış çeviri; biten
    // bölümler sunucuda da yerinde, A3-22) bekleyenHazirlar'a girmez, ama bu cihazdaki kurulu kopyası okunur
    // kalmalı (Android KitapAcilisi: diskteki denetlenmiş kopya kaydın durumundan bağımsız açılır). Yeniden
    // açılışta kopya bir kez denetlenip "hazır" olur; indirme yok (bu kaydın paketi sunucuda verilmez). Her
    // çağrıda bir kitap.
    for (const KitaplarimKaydi& k : std::as_const(kayitlar_)) {
        const QString& id = k.kimlik;
        if (!pdfMi(k) || indirilebilir(k) || k.yalnizBurada || sunucusuzKalan_.contains(id))
            continue;
        const QString durum = yerel_.value(id).durum;
        if (durum == u"hazir" || durum == u"guncelle" || durum == u"hata" || durum == u"denetleniyor"
            || durum == u"indiriliyor")
            continue;   // zaten açılıyor, ayrı yoldan denetleniyor ("guncelle", A3-42) ya da kalıcı hatası görünür
        const QString kurulu = kuruluOzeti(id);
        if (kurulu.isEmpty() || kopyaDenetlendi_.value(id) == kurulu)
            continue;
        const PaketDenetimi sonuc = kitaplarimPaketiniDenetle(*kulliyat_, id);
        if (sonuc == PaketDenetimi::Tamam) {
            kopyaDenetlendi_.insert(id, kurulu);
            eksikSayaci::sil(kok_, id);
            yerelAyarla(id, u"hazir"_s, 1);
        } else if (!silinebilir()) {
            gecmeyeniKoru(id, sonuc);
        } else {
            // Okunamayan, metni kaymış ya da yarım kopya tutulmaz (yeniden inmez: kart sunucunun hata metninde kalır).
            paketiSil(id);
            emit kitapGuncellendi(id);   // R14: kopya açıktıysa okuyucu kapanır
        }
        return true;
    }
    return false;
}

bool KitapServisi::guncelleDenetiminiYurut()
{
    while (!guncelleDenetimi_.isEmpty()) {
        const QString id = *guncelleDenetimi_.cbegin();
        guncelleDenetimi_.remove(id);
        const auto k = kayitlar_.constFind(id);
        if (k == kayitlar_.cend() || guncelleOzeti_.value(id) != k->paketOzeti || yerel_.value(id).durum != u"guncelle")
            continue;   // bu arada kayıt değişti ya da düştü
        const QString kurulu = kuruluOzeti(id);
        if (kurulu.isEmpty())
            continue;
        if (kitaplarimPaketiniDenetle(*kulliyat_, id) == PaketDenetimi::Tamam) {
            kopyaDenetlendi_.insert(id, kurulu);
            yerelAyarla(id, u"guncelle"_s, 0, {}, true);
        } else if (silinebilir()) {
            paketiSil(id);   // okunamayan kopya tutulmaz; kart "guncelle"de kalır
        } else {
            sunucusuzKalan_.insert(id);   // kopya da kalır; çekme bitince yeniden bakılır
        }
        return true;
    }
    return false;
}

bool KitapServisi::yalnizBuradakileriYurut()
{
    std::optional<QString> siradaki;
    for (const KitaplarimKaydi& k : std::as_const(kayitlar_)) {
        const QString& id = k.kimlik;
        if (!k.yalnizBurada || indirilen_ == id || yalnizDenetlendi_.contains(id))
            continue;
        if (yerel_.value(id).durum == u"hazir") {   // bu oturumda denetlenmiş kopya
            yalnizDenetlendi_.insert(id);
        } else if (!QFileInfo::exists(kok_ + u'/' + id + u"/book.json"_s)) {
            yalnizDenetlendi_.insert(id);
            yerelAyarla(id, u"yok"_s, 0);
        } else {
            yerelAyarla(id, u"denetleniyor"_s, 0);   // sırasını beklerken de rafta görünür
            siradaki = id;
        }
    }
    if (!siradaki)
        return false;
    yalnizDenetlendi_.insert(*siradaki);
    switch (kitaplarimPaketiniDenetle(*kulliyat_, *siradaki)) {
    case PaketDenetimi::Tamam:
        eksikSayaci::sil(kok_, *siradaki);
        yerelAyarla(*siradaki, u"hazir"_s, 1);
        break;
    case PaketDenetimi::YeniSurumGerekli:
    case PaketDenetimi::MetinUyusmuyor:
        yerelAyarla(*siradaki, u"guncelle"_s, 0);
        break;
    case PaketDenetimi::Eksik:
        yerelAyarla(*siradaki, u"yok"_s, 0);
        break;
    }
    return true;
}

void KitapServisi::eksikleriAyir()
{
    for (const KitaplarimKaydi& k : bekleyenHazirlar())
        if (eksikSayaci::sayi(kok_, k.kimlik, k.paketOzeti) >= eksikSayaci::SINIR) {
            basarisiz_.insert(k.kimlik);   // yenidenDene temizler, burada yeniden konur
            yerelAyarla(k.kimlik, u"hata"_s, 0, EKSIK_KODU);
        }
}

bool KitapServisi::indirmeyiYurut()
{
    eksikleriAyir();
    // İnmiş paketler sunucusuz da açılır (eşitleme kapalı, kimlik daha yüklenmedi); indirmek kimlik ister.
    if (!bagli())
        return false;
    const QList<KitaplarimKaydi> l = bekleyenHazirlar();
    return !l.isEmpty() && indir(l.first());
}

// ---- grupla paylaşma ----

namespace {

QString hesapDamgasi(const QString& hesap)
{
    if (hesap.isEmpty())
        return {};
    return QString::fromLatin1(QCryptographicHash::hash(hesap.toUtf8(), QCryptographicHash::Sha256).toHex());
}

// Gruptan rafında görünebilecek kitap; yalnız bunların kapağı indirilir.
bool raftaGorunur(const GrupKitabi& k)
{
    return !k.bende && !k.benim;
}

} // namespace

void KitapServisi::paylas(const QString& kitap, const QString& ad)
{
    const auto buKitap = [&](const auto& p) { return p.first == kitap; };
    if (kapaniyor_ || std::any_of(onayBekleyenPaylasimlar_.cbegin(), onayBekleyenPaylasimlar_.cend(), buKitap))
        return;
    paylasimiYap(kitap, ad);
}

void KitapServisi::paylasimiYap(const QString& kitap, const QString& ad)
{
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        emit paylasimBitti(kitap, M::ESITLEME_GEREKLI);
        return;
    }
    try {
        sunucu->paylas(kitap, paylasimAdi(ad));
    } catch (const KitapHatasi& h) {
        if (h.kod == u"kitap_onayi_gerekli") {   // onay başka cihazdan geri çekilmiş: eklemedeki gibi sorulur
            onayliHesap_.clear();
            const bool soruluyor = onayBekliyor();
            onayBekleyenPaylasimlar_.append({kitap, ad});
            grupOnaySahibi_ = sunucu->sahip;
            if (!soruluyor)
                emit onayGerekli(QString());
            return;
        }
        hesapReddedildi(h);
        emit paylasimBitti(kitap, h.kullaniciMetni);
        return;
    }
    emit paylasimBitti(kitap, QString());
    emit esitlemeIstendi();   // kaydın `paylasildi` alanı
}

void KitapServisi::birak(const QString& kitap)
{
    if (kapaniyor_)
        return;
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        emit paylasimBitti(kitap, M::ESITLEME_GEREKLI);
        return;
    }
    bool grupta = false;
    try {
        grupta = sunucu->birak(kitap);
    } catch (const KitapHatasi& h) {
        hesapReddedildi(h);
        emit paylasimBitti(kitap, h.kullaniciMetni);
        return;
    }
    if (grupta)   // paylasimBitti'den önce: vekil başarı iletisini seçerken bilir (Android'deki `when` sırası)
        emit halaGrupta(kitap);
    emit paylasimBitti(kitap, QString());
    emit esitlemeIstendi();
}

void KitapServisi::gruptanEkle(const QString& kitap)
{
    if (kapaniyor_ || onayBekleyenEklemeler_.contains(kitap))
        return;
    if (!kitaplarimKimligi(kitap)) {
        emit gruptanEklemeBitti(kitap, false);
        return;
    }
    grupEklemesiniYap(kitap);
}

void KitapServisi::grupEklemesiniYap(const QString& kitap)
{
    const auto sunucu = sunucuAl(nullptr);
    if (!sunucu) {
        emit hata(kitap, M::ESITLEME_GEREKLI);
        emit gruptanEklemeBitti(kitap, false);
        return;
    }
    try {
        sunucu->ekle(kitap);
    } catch (const KitapHatasi& h) {
        if (h.kod == u"kitap_onayi_gerekli") {
            onayliHesap_.clear();
            const bool soruluyor = onayBekliyor();   // açık pencere bunu da yanıtlar
            onayBekleyenEklemeler_.append(kitap);
            grupOnaySahibi_ = sunucu->sahip;
            if (!soruluyor)
                emit onayGerekli(QString());
            return;
        }
        if (!kapaniyor_)   // kapanış açık isteği kesti: hata değil
            emit hata(kitap, h.kullaniciMetni);
        emit gruptanEklemeBitti(kitap, false);
        if (!hesapReddedildi(h) && h.durum == 404 && grubuHazirla()) {
            // Eldeki liste bayat: kitap raftan hemen kalkar, liste aralık beklenmeden baştan alınır.
            grup_.kitaplar.removeIf([&](const GrupKitabi& k) { return k.kimlik == kitap; });
            grup_.surum.clear();
            grubuKaydet();
            grubuBildir();
            grupIstendi_ = !grupDesteklenmiyor_;
            // Kuyruklu: onaydan sonraki öbür eklemeler ve paylaşmalar yükleme kuyruğunun arkasına düşmesin.
            QMetaObject::invokeMethod(this, [this] { isleriYurut(); }, Qt::QueuedConnection);
        }
        return;
    }
    silinenler_.remove(kitap);   // silinip yeniden eklendi: eski silme işareti geçersiz
    for (GrupKitabi& k : grup_.kitaplar) {
        if (k.kimlik != kitap)
            continue;
        // Eldeki listeden yapılan bir bildirim kitabı "bende değil" göstermesin; gerçeği sonraki liste (baştan) söyler.
        k.bende = true;
        grup_.surum.clear();
        if (k.bicim == u"pdf")   // çevirisi sürüyor olabilir: bitince eşitlenir
            yoklamayaAl(kitap, true, u"donusturuluyor"_s);
    }
    emit gruptanEklemeBitti(kitap, true);
    emit esitlemeIstendi();
}

QString KitapServisi::grupHesabi() const
{
    const std::optional<VeriServisi::SunucuKimligi> kimlik = kimlik_ ? kimlik_() : std::nullopt;
    return kimlik ? hesapDamgasi(kimlik->sunucu.toString() + u'\n' + kimlik->token) : QString();
}

bool KitapServisi::grubuHazirla()
{
    const QString hesap = grupHesabi();
    if (hesap.isEmpty())
        return false;
    if (hesap == grupHesabi_)
        return true;
    const bool gosteriliyordu = !grup_.kitaplar.isEmpty();
    grupHesabi_ = hesap;
    grupDesteklenmiyor_ = false;
    grupSonDeneme_.reset();
    grupSonBasari_.reset();
    hazirKapaklar_.clear();
    bozukKapaklar_.clear();
    bekleyenKapaklar_.clear();
    grup_ = grupOnbellegi_.oku(hesap);
    if (grup_ == GrupListesi{})
        grupOnbellegi_.sil();   // başka hesabın ya da okunamayan önbellek
    if (gosteriliyordu || !grup_.kitaplar.isEmpty())
        grubuBildir();
    return true;
}

void KitapServisi::grubuGoster()
{
    if (kapaniyor_)
        return;
    const QString onceki = grupHesabi_;
    if (grubuHazirla() && onceki == grupHesabi_) {   // zaten okunmuştu: yeniden gösterilir
        hazirKapaklar_.clear();
        grubuBildir();
    }
}

void KitapServisi::grubuYenile(bool ekran)
{
    if (kapaniyor_ || !grubuHazirla() || grupDesteklenmiyor_)
        return;
    const qint64 simdi = saat_();
    if (grupSonDeneme_ && simdi - *grupSonDeneme_ < GRUP_EKRAN_ARALIGI_MS)
        return;
    if (!ekran && grupSonBasari_ && simdi - *grupSonBasari_ < GRUP_DONGU_ARALIGI_MS)
        return;
    grupIstendi_ = true;
    isleriYurut();
}

void KitapServisi::grubuTemizle()
{
    grupIstendi_ = false;
    grubuBosalt();
    sayfaOnbelleginiBosalt();   // "Aslını göster" görüntüleri de (A3 genel denetim M4; Android eşitleme kapanınca)
    grupHesabi_.clear();
    grupBekleyenleriDusur(M::ESITLEME_GEREKLI);
}

void KitapServisi::grubuBosalt()
{
    const bool gosteriliyordu = !grup_.kitaplar.isEmpty();
    grup_ = {};
    hazirKapaklar_.clear();
    bozukKapaklar_.clear();
    bekleyenKapaklar_.clear();
    grupOnbellegi_.sil();
    if (gosteriliyordu)
        grubuBildir();
}

bool KitapServisi::hesapReddedildi(const KitapHatasi& h)
{
    if (h.durum != 401 && h.kod != u"sync_consent_required")
        return false;
    grubuBosalt();
    return true;
}

void KitapServisi::grubuKaydet()
{
    if (!grupOnbellegi_.yaz(grup_, grupHesabi_)) {
        qCWarning(lcKitapServisi) << "Gruptan listesi bu cihaza yazılamadı.";   // raf yine gösterilir
        return;
    }
    grupOnbellegi_.kapaklariBuda(grup_);
}

void KitapServisi::grubuBildir()
{
    for (const GrupKitabi& k : std::as_const(grup_.kitaplar))
        if (raftaGorunur(k) && !hazirKapaklar_.contains(k.kapak) && grupOnbellegi_.kapakVar(k.kapak)) {
            hazirKapaklar_.insert(k.kapak);
            emit grupKapagiHazir(k.kapak, grupOnbellegi_.kapakYolu(k.kapak));
        }
    emit grupDegisti(grup_.kitaplar);
}

bool KitapServisi::grubuYurut()
{
    if (grupIstendi_) {
        grupIstendi_ = false;
        grubuAl();
        return true;
    }
    if (grup_.kitaplar.isEmpty() || grupHesabi() != grupHesabi_)
        return false;
    for (const GrupKitabi& k : std::as_const(grup_.kitaplar)) {
        if (!raftaGorunur(k) || k.kapak.isEmpty() || hazirKapaklar_.contains(k.kapak)
            || bozukKapaklar_.contains(k.kapak) || bekleyenKapaklar_.contains(k.kapak))
            continue;
        const GrupKitabi kitap = k;   // iş arasında liste değişebilir
        grupKapagiIndir(kitap);
        return true;
    }
    return false;
}

void KitapServisi::grubuAl()
{
    QString hesap;
    const auto sunucu = sunucuAl(nullptr, &hesap, GRUP_ZAMAN_ASIMI_MS);
    if (!sunucu || hesapDamgasi(hesap) != grupHesabi_)
        return;
    grupSonDeneme_ = saat_();
    try {
        const std::optional<GrupListesi> yeni = sunucu->grupKitaplari(grup_.surum);
        if (grupHesabi() != grupHesabi_)   // istek sürerken çıkış yapıldı ya da hesap değişti
            return;
        grupSonBasari_ = saat_();
        bekleyenKapaklar_.clear();
        if (!yeni || *yeni == grup_)
            return;
        grup_ = *yeni;
        grubuKaydet();
        hazirKapaklar_.clear();   // budananlar düşsün; kalanlar grubuBildir'de yeniden işaretlenir
        grubuBildir();
    } catch (const KitapHatasi& h) {
        qCDebug(lcKitapServisi) << "Gruptan listesi alınamadı:" << h.kod;   // kullanıcıya bildirilmez
        if (grupHesabi() != grupHesabi_)   // eski hesabın yanıtı: yenisinin listesine dokunmaz
            return;
        if (!hesapReddedildi(h) && h.durum == 404) {   // eski sunucu
            grupDesteklenmiyor_ = true;
            grubuBosalt();
        }
    }
}

void KitapServisi::grupKapagiIndir(const GrupKitabi& k)
{
    const QString hesap = grupHesabi_;
    const auto sunucu = sunucuAl(nullptr, nullptr, GRUP_ZAMAN_ASIMI_MS);
    if (!sunucu) {
        bekleyenKapaklar_.insert(k.kapak);
        return;
    }
    QByteArray kapak;
    try {
        for (;;) {
            const QByteArray dilim = sunucu->grupKapagi(k.kimlik, kapak.size());
            kapak += dilim;
            if (kapak.size() > GrupOnbellegi::KAPAK_AZAMI || dilim.size() < KITAP_PARCA_BAYT)
                break;
            QCoreApplication::processEvents();
            if (kapaniyor_)
                return;
        }
    } catch (const KitapHatasi& h) {
        qCDebug(lcKitapServisi) << "Gruptan kapağı alınamadı:" << h.kod;
        if (grupHesabi_ != hesap || grupHesabi() != hesap)   // eski hesabın yanıtı: yenisinin listesine dokunmaz
            return;
        if (hesapReddedildi(h))
            return;
        bekleyenKapaklar_.insert(k.kapak);
        if (h.kod == u"ag")   // ağ yok: ötekiler de tek tek zaman aşımını beklemesin
            for (const GrupKitabi& o : std::as_const(grup_.kitaplar))
                bekleyenKapaklar_.insert(o.kapak);
        return;
    }
    if (grupHesabi_ != hesap || grupHesabi() != hesap)   // indirilirken çıkış yapıldı: yazılmaz
        return;
    if (!grupOnbellegi_.kapakYaz(k.kapak, kapak)) {   // özeti tutmadı, çok büyük ya da yazılamadı
        bozukKapaklar_.insert(k.kapak);
        return;
    }
    hazirKapaklar_.insert(k.kapak);
    emit grupKapagiHazir(k.kapak, grupOnbellegi_.kapakYolu(k.kapak));
}

void KitapServisi::isleriYurut()
{
    isGeldi_ = true;
    if (calisiyor_ || kapaniyor_)
        return;
    calisiyor_ = true;
    bool is = true;
    while ((is || isGeldi_) && !kapaniyor_) {
        isGeldi_ = false;
        is = oturumKapatmayiYurut() || yuklemeyiYurut() || asilIsiniYurut() || denetimiYurut() || guncelleDenetiminiYurut()
             || yalnizBuradakileriYurut() || grubuYurut()
             || indirmeyiYurut();
        // İşler arasında bekleyen yuvalar (iptal, düşen kayıt) işlenir: kesilen iş hemen yeniden başlamasın.
        QCoreApplication::processEvents();
    }
    calisiyor_ = false;
}

} // namespace kelam
