#include "arayuz/SozlukVekili.h"

#include "arayuz/Ayarlar.h"
#include "arayuz/SozlukServisi.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QThread>
#include <QUuid>

#include <algorithm>
#include <utility>

Q_LOGGING_CATEGORY(lcSozlukVekili, "kelam.sozluk.vekil")

namespace kelam {

SozlukVekili* SozlukVekili::ornek()
{
    // Uygulama nesnesinin çocuğu (VeriVekili gibi).
    static QPointer<SozlukVekili> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new SozlukVekili(VeriVekili::ornek(), QCoreApplication::instance());
    }
    return tek;
}

SozlukVekili* SozlukVekili::create(QQmlEngine*, QJSEngine*)
{
    SozlukVekili* v = ornek();
    QJSEngine::setObjectOwnership(v, QJSEngine::CppOwnership);
    return v;
}

SozlukVekili::SozlukVekili(VeriVekili* veri, QObject* ebeveyn) : QObject(ebeveyn), veri_(veri)
{
    Q_ASSERT(veri);
    qRegisterMetaType<kelam::BakIstegi>();
    qRegisterMetaType<kelam::IfadeSonucu>();
    qRegisterMetaType<kelam::PencereDurumu>();
    qRegisterMetaType<kelam::CevapTuru>();
    qRegisterMetaType<kelam::TdvGorunumu>();
    qRegisterMetaType<kelam::KubbealtiMadde>();
    qRegisterMetaType<QList<kelam::KokMaddesi>>();
    qRegisterMetaType<QList<kelam::Oneri>>();
    qRegisterMetaType<kelam::SoruCevabi>();
    nabiz_ = new SozlukNabzi([this](std::function<void(bool)> geri) { saglikIste(std::move(geri)); },
                             20000, this);
    connect(nabiz_, &SozlukNabzi::durumDegisti, this, [this] {
        if (!baglantiSabit_)
            baglantiYap(nabiz_->durum());
    });
    connect(veri, &VeriVekili::sozlukOzeti, this, &SozlukVekili::anlikGoruntu);
    connect(veri, &VeriVekili::kelimeTaslagiYazildi, this, &SozlukVekili::taslakNotuBitti);
    connect(veri, &VeriVekili::hesapDegisti, this, &SozlukVekili::agDurumunuYenile);
    connect(Ayarlar::ornek(), &Ayarlar::degisti, this, &SozlukVekili::agDurumunuYenile);
    onayBekliyor_ = onayBekliyor();
    agKapali_ = agKapali();
    connect(veri, &VeriVekili::hazirDegisti, this, [this] {
        if (veri_ && !veri_->hazir())
            bosalt();   // veri iş parçacığı durdu: kuyruktaki yazımlar o oturumla gitti
    });
    // Sonradan kurulduysa (veri iş parçacığı zaten hazır) özet ayrıca istenir.
    if (veri->hazir())
        veri->sozlukOzetiIste();
}

void SozlukVekili::anlikGoruntu(const SozlukOzeti& ozet)
{
    taban_ = ozet;
    ozetHazir_ = true;
    // Anlık görüntünün kapsadığı yazımlar bırakılır; kalanlar onun üstüne yeniden uygulanır (iki kez sayılmaz).
    // Başka veri oturumunun bekleyenleri de düşer: yeni servisin sonYazim'ı sıfırdan başlar ve eski oturumun
    // işlenmiş yazımları depodan zaten gelir (Task 5 devri).
    const quint64 nesil = veri_ ? veri_->nesil() : 0;
    bekleyen_.removeIf([&](const Bekleyen& b) { return b.nesil != nesil || b.yazim.sira <= ozet.sonYazim; });
    yenidenKur();
    // Bu görüntü bekleyen bir renk ya da okuma günü yazımından önce kurulduysa onunla gelen boya eskidir: iyimseri yeniden gösterilir.
    const bool renk = std::any_of(bekleyen_.cbegin(), bekleyen_.cend(), [](const Bekleyen& b) {
        return b.yazim.tur == IyimserYazim::Tur::RenkKaldir || b.yazim.tur == IyimserYazim::Tur::RenkGeriGetir
               || b.yazim.tur == IyimserYazim::Tur::SolmaGunu;
    });
    if (renk && veri_)
        boyayiGoster();
}

void SozlukVekili::yenidenKur()
{
    gorunen_ = taban_;
    for (const Bekleyen& b : std::as_const(bekleyen_))
        gorunen_.iyimserUygula(b.yazim);
    ++surum_;
    emit ozetDegisti();
}

void SozlukVekili::bosalt()
{
    taban_ = SozlukOzeti();
    ozetHazir_ = false;
    bekleyen_.clear();
    yenidenKur();
}

bool SozlukVekili::yaz(IyimserYazim y)
{
    // Hazır değilken (açılıyor ya da depo açılamadı) yazım kuyruğa girmez: bekleyende kalıp sonraki oturumda iki kez
    // sayılmasın (Task 5 devri).
    VeriServisi* s = veri_ && veri_->hazir() ? veri_->servis() : nullptr;
    if (!s) {
        qCWarning(lcSozlukVekili) << "Veri iş parçacığı hazır değil; sözlük yazımı düştü.";
        return false;
    }
    y.sira = ++sira_;
    // Bu cihazın yazımları kesin artan zaman alır: notlar güncelleme zamanına göre sıralanır (eşitlikte rastgele anahtara
    // göre); aynı milisaniyede art arda yazılan iki nottan sonrakinin "en yeni" olması rastlantıya kalmasın. N4 (dal sonu): artış
    // yalnız yığılmada (son damga şimdiden en çok 2 sn ileride); saat ileri sıçrayıp düzeltildiyse damga şimdiye döner, sıçrama
    // oturumun geri kalanına taşınmaz.
    const qint64 an = simdi();
    sonZaman_ = sonZaman_ >= an && sonZaman_ - an < 2000 ? sonZaman_ + 1 : an;
    y.zaman = sonZaman_;
    const quint64 sira = y.sira;
    // Görev 9 düzeltme 3 (m3): GUI'nin bildiği hesap nesli; hesap arada değişip önceki hesabın verisi silindiyse yazılmaz.
    const quint64 h = veri_->hesapNesli();
    switch (y.tur) {
    case IyimserYazim::Tur::Bakis:
        QMetaObject::invokeMethod(s, [s, sira, h, sonuc = y.sonuc, basilan = y.basilan, yer = y.yer, anahtar = y.anahtar] {
            s->sozlukBakisKaydet(sira, sonuc, basilan, yer, anahtar, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::Acilis:
        QMetaObject::invokeMethod(s, [s, sira, h, site = y.site, madde = y.maddeId] {
            s->sozlukMaddeAcildi(sira, site, madde, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::NotKaydet:
        // Kayıttaki zaman iyimser yazımınki: veri iş parçacığı geç işlese de notların sırası özet gelince değişmez.
        QMetaObject::invokeMethod(s, [s, sira, h, anahtar = y.anahtar, sozcuk = y.sozcuk, metin = y.metin, zaman = y.zaman,
                                      taslak = y.taslak] {
            s->sozlukNotKaydet(sira, anahtar, sozcuk, metin, zaman, taslak, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::NotSil:
        QMetaObject::invokeMethod(s, [s, sira, h, anahtar = y.anahtar, taslak = y.taslak] {
            s->sozlukNotSil(sira, anahtar, taslak, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::Gizle:
        QMetaObject::invokeMethod(s, [s, sira, h, tdvId = y.anahtar] { s->sozlukListedenCikar(sira, tdvId, h); },
                                  Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::RenkKaldir:
    case IyimserYazim::Tur::RenkGeriGetir:
        QMetaObject::invokeMethod(s, [s, sira, h, kelime = y.basilan, kaldir = y.tur == IyimserYazim::Tur::RenkKaldir] {
            s->sozlukRengiDegistir(sira, kelime, kaldir, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::TekrarBas:
        QMetaObject::invokeMethod(s, [s, sira, h, sozcuk = y.sozcuk, dugme = y.dugme, zaman = y.zaman] {
            s->sozlukTekrarBas(sira, sozcuk, dugme, zaman, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::TekrarGeriAl:
        QMetaObject::invokeMethod(s, [s, sira, h, sozcuk = y.sozcuk, beklenen = y.beklenen, onceki = y.onceki] {
            s->sozlukTekrarGeriAl(sira, sozcuk, beklenen, onceki, h);
        }, Qt::QueuedConnection);
        break;
    case IyimserYazim::Tur::SolmaGunu:
        QMetaObject::invokeMethod(s, [s, sira, h, yazilislar = y.yazilislar, gun = y.gun] {
            s->sozlukSayfaOkundu(sira, yazilislar, gun, h);
        }, Qt::QueuedConnection);
        break;
    }
    gorunen_.iyimserUygula(y);
    bekleyen_.append(Bekleyen{std::move(y), veri_->nesil()});
    ++surum_;
    emit ozetDegisti();
    return true;
}

void SozlukVekili::bakisKaydet(const BakSonucu& sonuc, const QString& basilan, const std::optional<BakisYeri>& yer)
{
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::Bakis;
    y.sonuc = sonuc;
    y.basilan = basilan;
    y.yer = yer;
    if (yer)
        y.anahtar = QUuid::createUuid().toString(QUuid::WithoutBraces);   // Java UUID.randomUUID() biçimi
    yaz(std::move(y));
}

void SozlukVekili::maddeAcildi(const QString& site, const QString& maddeId)
{
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::Acilis;
    y.site = site;
    y.maddeId = maddeId;
    // Açılış yazıldıysa TDV maddesinin önbellekteki tam metni sabitlenir (Android SozlukDeposu.maddeAcildi).
    if (yaz(std::move(y)) && site == QLatin1String("tdv"))
        sabitle(QStringLiteral("tdv|") + maddeId, true);
}

QString SozlukVekili::notKaydet(const QString& sozcuk, const QString& notAnahtari, const QString& metin)
{
    return taslakNotuYaz(sozcuk, notAnahtari, metin, QString());
}

void SozlukVekili::notSil(const QString& notAnahtari)
{
    taslakNotuSil(notAnahtari, QString());
}

QString SozlukVekili::taslakNotuYaz(const QString& sozcuk, const QString& notAnahtari, const QString& metin,
                                    const QString& taslak)
{
    // SozlukYazici::notKaydet'in reddedeceği girdi kuyruğa girmez: çağıran boş dizeyle bilir.
    if (metin.trimmed().isEmpty() || !sozcukCifti(sozcuk) || !veri_ || !veri_->hazir() || !veri_->servis())
        return {};
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::NotKaydet;
    y.anahtar = notAnahtari.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : notAnahtari;
    y.sozcuk = sozcuk;
    y.metin = metin;
    y.taslak = taslak;
    const QString anahtar = y.anahtar;
    return yaz(std::move(y)) ? anahtar : QString();
}

bool SozlukVekili::taslakNotuSil(const QString& notAnahtari, const QString& taslak)
{
    if (notAnahtari.isEmpty())
        return false;
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::NotSil;
    y.anahtar = notAnahtari;
    y.taslak = taslak;
    return yaz(std::move(y));
}

void SozlukVekili::listedenCikar(const QString& tdvId)
{
    if (tdvId.isEmpty())
        return;
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::Gizle;
    y.anahtar = tdvId;
    // Gizlenen maddenin tam metni LRU'ya döner (Android SozlukDeposu.listedenCikar).
    if (yaz(std::move(y)))
        sabitle(QStringLiteral("tdv|") + tdvId, false);
}

bool SozlukVekili::rengiKaldir(const QString& kelime)
{
    return renkYaz(IyimserYazim::Tur::RenkKaldir, kelime);
}

bool SozlukVekili::rengiGeriGetir(const QString& kelime)
{
    return renkYaz(IyimserYazim::Tur::RenkGeriGetir, kelime);
}

qint64 SozlukVekili::simdi() const
{
    return saat_ ? saat_() : QDateTime::currentMSecsSinceEpoch();
}

bool SozlukVekili::tekrarBas(const QString& sozcuk, kelime_tekrar::Dugme dugme)
{
    if (!gorunen_.sozcukler.contains(sozcuk))
        return false;
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::TekrarBas;
    y.sozcuk = sozcuk;
    y.dugme = dugme;
    return yaz(std::move(y));
}

bool SozlukVekili::tekrarGeriAl(const QString& sozcuk, const TekrarKaydi& beklenen, const TekrarKaydi& onceki)
{
    const auto k = gorunen_.tekrarlar.constFind(sozcuk);
    if (k == gorunen_.tekrarlar.cend() || *k != beklenen)
        return false;
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::TekrarGeriAl;
    y.sozcuk = sozcuk;
    y.beklenen = beklenen;
    y.onceki = onceki;
    return yaz(std::move(y));
}

bool SozlukVekili::sayfaOkundu(const QStringList& yazilislar, qint64 gun)
{
    if (!veri_ || !veri_->kaydediyor())
        return false;
    IyimserYazim y;
    y.tur = IyimserYazim::Tur::SolmaGunu;
    y.yazilislar = gorunen_.solmaYazilacaklar(yazilislar, gun);
    y.gun = gun;
    if (y.yazilislar.isEmpty() || !yaz(std::move(y)))
        return false;
    boyayiGoster();
    return true;
}

void SozlukVekili::boyayiGoster()
{
    const QSet<QString> boyali = gorunen_.boyamaKumesi();
    veri_->solmaAdimlariGoster(gorunen_.solmaAdimlari(boyali));
    veri_->boyamaKumesiGoster(boyali);
}

bool SozlukVekili::renkYaz(IyimserYazim::Tur tur, const QString& kelime)
{
    const QString katli = katliAnahtar(kelime);
    if ((tur == IyimserYazim::Tur::RenkKaldir ? gorunen_.kaldirilacaklar(katli, 0) : gorunen_.renklendirilecekler(katli, 0)).isEmpty())
        return false;
    IyimserYazim y;
    y.tur = tur;
    y.basilan = kelime;
    if (!yaz(std::move(y)))
        return false;
    boyayiGoster();
    return true;
}

int SozlukVekili::acilisSayisi(const QString& site, const QString& maddeId) const
{
    return gorunen_.acilis(site, maddeId);
}

QVariantMap SozlukVekili::sozcukKimlikleri(const QString& sozcuk) const
{
    const auto it = gorunen_.sozcukler.constFind(sozcuk);
    if (sozcuk.isEmpty() || it == gorunen_.sozcukler.cend())
        return {};
    QVariantMap m{{QStringLiteral("katliAnahtar"), it->katliAnahtar}};
    const QList<SozcukNotu> notlar = gorunen_.notlar.value(sozcuk);
    if (!notlar.isEmpty())
        m.insert(QStringLiteral("notAnahtari"), notlar.first().anahtar);
    return m;
}

QVariantMap SozlukVekili::notBilgisi(const QString& notAnahtari) const
{
    if (notAnahtari.isEmpty())
        return {};
    for (auto it = gorunen_.notlar.cbegin(); it != gorunen_.notlar.cend(); ++it)
        for (const SozcukNotu& n : it.value())
            if (n.anahtar == notAnahtari)
                return {{QStringLiteral("sozcuk"), it.key()}, {QStringLiteral("metin"), n.metin}};
    return {};
}

bool SozlukVekili::kaydediyor() const
{
    return veri_ && veri_->kaydediyor();
}

SozlukVekili::~SozlukVekili()
{
    durdur();
}

void SozlukVekili::baslat(const QString& veriDizini)
{
    isParcacigiBaslat([veriDizini](SozlukServisi* s) { s->baslat(veriDizini); });
}

void SozlukVekili::kayitsizBaslat()
{
    isParcacigiBaslat([](SozlukServisi* s) { s->kayitsizBaslat(); });
    kayitsizKip_ = true;
}

void SozlukVekili::kayitsizDestekYap(int destek)
{
    if (destek == kayitsizDestek_)
        return;
    const bool vardi = tdvSorVar(), genelVardi = tdvSorGenelVar();
    kayitsizDestek_ = destek;
    emit kayitsizDestekDegisti();
    if (tdvSorVar() != vardi || tdvSorGenelVar() != genelVardi)
        emit tdvSorVarDegisti();
}

void SozlukVekili::tdvSorYap(bool var, bool genel)
{
    const bool vardi = tdvSorVar(), genelVardi = tdvSorGenelVar();
    tdvSor_ = var;
    tdvSorGenel_ = genel;
    if (tdvSorVar() != vardi || tdvSorGenelVar() != genelVardi)
        emit tdvSorVarDegisti();
}

void SozlukVekili::tdvSorVarMi(bool genel)
{
    if (servis_ && agIzinli() && !(genel ? tdvSorGenelVar() : tdvSorVar()))
        saglikIste([](bool) {});
}

void SozlukVekili::isParcacigiBaslat(std::function<void(SozlukServisi*)> ac)
{
    durdur();
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &SozlukVekili::durdur,
            Qt::UniqueConnection);
    const quint64 nesil = ++sozlukNesli_;
    is_ = new QThread(this);
    is_->setObjectName(QStringLiteral("kelam-sozluk"));
    servis_ = new SozlukServisi(adres_ ? adres_ : std::function<QUrl()>(&SozlukIstemci::varsayilanAdres),
                                [] { return QDateTime::currentMSecsSinceEpoch(); });
    servis_->moveToThread(is_);
    // Servis (istemci, QNetworkAccessManager, önbellek bağlantısı) kendi iş parçacığında yok edilir.
    connect(is_, &QThread::finished, servis_, &QObject::deleteLater);
    // Eski oturumun kuyrukta kalmış sinyalleri yeni oturuma karışmasın.
    connect(servis_, &SozlukServisi::bakildi, this, [this, nesil](quint64 istek, const PencereDurumu& d) {
        if (nesil == sozlukNesli_)
            emit bakildi(istek, d);
    });
    connect(servis_, &SozlukServisi::ifadeGeldi, this, [this, nesil](quint64 istek, CevapTuru tur, const IfadeSonucu& s) {
        if (nesil == sozlukNesli_)
            emit ifadeGeldi(istek, tur, s);
    });
    connect(servis_, &SozlukServisi::tdvGeldi, this,
            [this, nesil](quint64 istek, CevapTuru tur, const TdvGorunumu& g) {
                if (nesil == sozlukNesli_)
                    emit tdvGeldi(istek, tur, g);
            });
    connect(servis_, &SozlukServisi::kubbealtiGeldi, this,
            [this, nesil](quint64 istek, CevapTuru tur, const KubbealtiMadde& m) {
                if (nesil == sozlukNesli_)
                    emit kubbealtiGeldi(istek, tur, m);
            });
    connect(servis_, &SozlukServisi::koklerGeldi, this, [this, nesil](quint64 istek, const QList<KokMaddesi>& l) {
        if (nesil == sozlukNesli_)
            emit koklerGeldi(istek, l);
    });
    connect(servis_, &SozlukServisi::onerilerGeldi, this, [this, nesil](quint64 istek, CevapTuru tur, const QList<Oneri>& l) {
        if (nesil == sozlukNesli_)
            emit onerilerGeldi(istek, tur, l);
    });
    connect(servis_, &SozlukServisi::soruGeldi, this, [this, nesil](quint64 istek, CevapTuru tur, const SoruCevabi& c) {
        if (nesil != sozlukNesli_)
            return;
        if (tur == CevapTuru::Yok)
            tdvSorYap(false, false);   // sunucu eski sürüme dönmüş olabilir; sağlık yeniden bildirince gelir
        emit soruGeldi(istek, tur, c);
    });
    connect(servis_, &SozlukServisi::tdvSorBilindi, this, [this, nesil](bool var, bool genel) {
        if (nesil == sozlukNesli_)
            tdvSorYap(var, genel);
    });
    connect(servis_, &SozlukServisi::saglikSonucu, this, [this, nesil](bool saglikli) {
        if (nesil != sozlukNesli_ || saglikBekleyen_.isEmpty())
            return;
        const std::function<void(bool)> geri = saglikBekleyen_.takeFirst();
        geri(saglikli);
        if (saglikBekleyen_.isEmpty())
            emit saglikSoruluyorDegisti();
    });
    connect(servis_, &SozlukServisi::kayitsizDestekDegisti, this, [this, nesil](int destek) {
        if (nesil == sozlukNesli_)
            kayitsizDestekYap(destek);
    });
    is_->start();
    SozlukServisi* s = servis_;
    QMetaObject::invokeMethod(s, [s, ac = std::move(ac)] { ac(s); }, Qt::QueuedConnection);
}

void SozlukVekili::durdur()
{
    if (!is_)
        return;
    ++sozlukNesli_;
    tdvSorYap(false, false);
    kayitsizDestekYap(0);
    kayitsizKip_ = false;
    if (!std::exchange(saglikBekleyen_, {}).isEmpty())
        emit saglikSoruluyorDegisti();
    nabiz_->durdur();
    // Kapanış kuyruğun sonuna girer: önce kuyruktaki istekler başlar, sonra süren her istek kesilir (geri çağrısı
    // yoktur, ağ beklenmez) ve iş parçacığı biter.
    SozlukServisi* s = servis_;
    QThread* is = is_;
    QMetaObject::invokeMethod(s, [s, is] {
        s->kapat();
        is->quit();
    }, Qt::QueuedConnection);
    if (!is_->wait(QDeadlineTimer(5000))) {
        qCWarning(lcSozlukVekili) << "Sözlük iş parçacığı 5 sn içinde bitmedi; bırakılıyor.";
        is_->quit();
        if (!is_->wait(QDeadlineTimer(1000))) {
            is_->setParent(nullptr);   // çalışan QThread silinemez
            is_ = nullptr;
            servis_ = nullptr;
            return;
        }
    }
    delete is_;
    is_ = nullptr;
    servis_ = nullptr;
}

bool SozlukVekili::onayBekliyor() const
{
    if (!veri_ || !veri_->hesapBelirlendi() || !veri_->hesapBilgisi().bagli)
        return false;
    // Kapalı tutulan sözlükten zaten bir şey gitmez; bildirimin "Tamam"ı onu okur istemeden açardı. Yeniden açılınca sorulur.
    return !agKapali() && Ayarlar::ornek()->sozlukOnaySurumu() < SozlukOnayiMetinleri::SURUM;
}

bool SozlukVekili::agKapali() const
{
    return Ayarlar::ornek()->sozlukKapali();
}

void SozlukVekili::agDurumunuYenile()
{
    const bool bekliyor = onayBekliyor();
    const bool kapali = agKapali();
    if (bekliyor == onayBekliyor_ && kapali == agKapali_)
        return;
    onayBekliyor_ = bekliyor;
    agKapali_ = kapali;
    emit agDurumuDegisti();
}

void SozlukVekili::sozlukOnayi(bool acik)
{
    Ayarlar* a = Ayarlar::ornek();
    a->sozlukKapaliAyarla(!acik);
    a->sozlukOnaySurumuAyarla(std::max(a->sozlukOnaySurumu(), SozlukOnayiMetinleri::SURUM));
    agDurumunuYenile();
}

void SozlukVekili::sozluguAc()
{
    Ayarlar::ornek()->sozlukKapaliAyarla(false);
    agDurumunuYenile();
}

QVariantMap SozlukVekili::onayMetinleri()
{
    namespace S = SozlukOnayiMetinleri;
    return QVariantMap{{QStringLiteral("baslik"), S::BASLIK}, {QStringLiteral("giris"), S::GIRIS},
                       {QStringLiteral("metin"), S::METIN},   {QStringLiteral("tamam"), S::TAMAM},
                       {QStringLiteral("kapaliTut"), S::KAPALI_TUT}};
}

quint64 SozlukVekili::bak(const BakIstegi& istek, bool kayitsiz, bool yalnizOnbellek)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_) {
        const bool ag = !yalnizOnbellek && agIzinli();   // izin yoksa yalnız önbellek
        QMetaObject::invokeMethod(s, [s, id, istek, kayitsiz, ag] { s->bak(id, istek, kayitsiz, ag); },
                                  Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, [this, id] {
            PencereDurumu d;
            d.tur = PencereDurumu::Tur::Ulasilamadi;
            emit bakildi(id, d);
        }, Qt::QueuedConnection);
    }
    return id;
}

quint64 SozlukVekili::ifade(const BakIstegi& istek)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_) {
        const bool ag = agIzinli();
        QMetaObject::invokeMethod(s, [s, id, istek, ag] { s->ifade(id, istek, ag); }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, [this, id] { emit ifadeGeldi(id, CevapTuru::Ulasilamadi, {}); }, Qt::QueuedConnection);
    }
    return id;
}

quint64 SozlukVekili::tdvMadde(const QString& slug)
{
    const quint64 id = ++istekSayaci_;
    // Büyük pencerede açılmış ve gizli olmayan madde sabit yazılır (görünen özet: iyimser yazımlar dahil).
    const bool sabit = gorunen_.tdvAcildi(slug);
    if (SozlukServisi* s = servis_) {
        const bool ag = agIzinli();
        QMetaObject::invokeMethod(s, [s, id, slug, sabit, ag] { s->tdvMadde(id, slug, sabit, ag); },
                                  Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, [this, id] { emit tdvGeldi(id, CevapTuru::Ulasilamadi, TdvGorunumu{}); },
                                  Qt::QueuedConnection);
    }
    return id;
}

quint64 SozlukVekili::maddeYukle(const QString& site, const QString& maddeId, bool say)
{
    const bool tdv = site == QLatin1String("tdv");
    if (maddeId.isEmpty() || (!tdv && site != QLatin1String("kubbealti")))
        return 0;
    // Sıra önemli: sayım görünen özete hemen girer, tdvMadde sabitliği oradan okur (sayamamak yüklemeyi engellemez).
    if (say)
        maddeAcildi(site, maddeId);
    return tdv ? tdvMadde(maddeId) : kubbealtiMadde(maddeId);
}

quint64 SozlukVekili::kubbealtiMadde(const QString& id_)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_) {
        const bool ag = agIzinli();
        QMetaObject::invokeMethod(s, [s, id, id_, ag] { s->kubbealtiMadde(id, id_, ag); }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, [this, id] {
            emit kubbealtiGeldi(id, CevapTuru::Ulasilamadi, KubbealtiMadde{});
        }, Qt::QueuedConnection);
    }
    return id;
}

quint64 SozlukVekili::kokler(const QString& kubbealtiId)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_)
        QMetaObject::invokeMethod(s, [s, id, kubbealtiId, ag = agIzinli()] { s->kokler(id, kubbealtiId, ag); }, Qt::QueuedConnection);
    else
        QMetaObject::invokeMethod(this, [this, id] { emit koklerGeldi(id, {}); }, Qt::QueuedConnection);
    return id;
}

quint64 SozlukVekili::oneri(const QString& q)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_)
        QMetaObject::invokeMethod(s, [s, id, q, ag = agIzinli()] { s->oneri(id, q, ag); }, Qt::QueuedConnection);
    else
        QMetaObject::invokeMethod(this, [this, id] { emit onerilerGeldi(id, CevapTuru::Ulasilamadi, {}); }, Qt::QueuedConnection);
    return id;
}

quint64 SozlukVekili::tdvSor(const QString& soru, const QString& slug)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_)
        QMetaObject::invokeMethod(s, [s, id, soru, slug, kayitsiz = !kaydediyor(), ag = agIzinli()] { s->tdvSor(id, soru, slug, kayitsiz, ag); },
                                  Qt::QueuedConnection);
    else
        QMetaObject::invokeMethod(this, [this, id] { emit soruGeldi(id, CevapTuru::Ulasilamadi, {}); }, Qt::QueuedConnection);
    return id;
}

quint64 SozlukVekili::kubbealtiMana(const QString& maddeId, const KartSozu& soz, bool ag)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_) {
        QMetaObject::invokeMethod(s, [s, id, maddeId, soz, ag = ag && agIzinli()] { s->kubbealtiMana(id, maddeId, soz, ag); },
                                  Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, [this, id] {
            emit kubbealtiGeldi(id, CevapTuru::Ulasilamadi, KubbealtiMadde{});
        }, Qt::QueuedConnection);
    }
    return id;
}

quint64 SozlukVekili::tdvMana(const QString& slug, bool ag)
{
    const quint64 id = ++istekSayaci_;
    if (SozlukServisi* s = servis_)
        QMetaObject::invokeMethod(s, [s, id, slug, ag = ag && agIzinli()] { s->tdvMana(id, slug, ag); }, Qt::QueuedConnection);
    else
        QMetaObject::invokeMethod(this, [this, id] { emit tdvGeldi(id, CevapTuru::Ulasilamadi, TdvGorunumu{}); },
                                  Qt::QueuedConnection);
    return id;
}

void SozlukVekili::sabitle(const QString& anahtar, bool sabit)
{
    if (SozlukServisi* s = servis_)
        QMetaObject::invokeMethod(s, [s, anahtar, sabit] { s->sabitle(anahtar, sabit); }, Qt::QueuedConnection);
}

void SozlukVekili::saglikIste(std::function<void(bool)> geri)
{
    SozlukServisi* s = agIzinli() ? servis_ : nullptr;
    if (!s) {
        // Sözlük iş parçacığı yok ya da ağ izni yok: yoklama başarısız (çağrıdan sonra; nabız eşzamansızlık bekler).
        QMetaObject::invokeMethod(this, [geri = std::move(geri)] { geri(false); }, Qt::QueuedConnection);
        return;
    }
    saglikBekleyen_.append(std::move(geri));
    if (saglikBekleyen_.size() == 1)
        emit saglikSoruluyorDegisti();
    QMetaObject::invokeMethod(s, [s] { s->saglikYokla(); }, Qt::QueuedConnection);
}

void SozlukVekili::nabizBaslat()
{
    nabiz_->baslat();
}

void SozlukVekili::nabizDurdur()
{
    nabiz_->durdur();
}

bool SozlukVekili::nabizCalisiyor() const
{
    return nabiz_->calisiyor();
}

void SozlukVekili::baglantiSabitle(int durum)
{
    baglantiSabit_ = true;
    baglantiYap(durum);
}

void SozlukVekili::baglantiYap(int durum)
{
    if (baglanti_ == durum)
        return;
    baglanti_ = durum;
    emit baglantiDegisti();
}

QHash<QString, QString> SozlukVekili::eklenenKitapAdlari() const
{
    return veri_ ? veri_->eklenenKitapAdlari() : QHash<QString, QString>{};
}

} // namespace kelam
