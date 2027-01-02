#include "arayuz/VeriServisi.h"

#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/hesap/KayitIstemcisi.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/kitaplarim/GrupKitaplari.h"
#include "cekirdek/isaret/IsaretYazici.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/Surum.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"
#include "cekirdek/orman/NotKutusu.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/plan/Muhur.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/sozluk/SozlukYazici.h"

#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QThread>
#include <QTimer>

#include <array>
#include <chrono>
#include <utility>

Q_LOGGING_CATEGORY(lcVeri, "kelam.veri")

namespace kelam {

namespace {
const QString KURULUM = QStringLiteral("cihaz.kurulum");
const QString HLC_SON = QStringLiteral("hlc.son");

qint64 steadyMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

qint64 duvarSaati()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QString yeniKurulumKimligi()
{
    std::array<quint32, 4> rastgele;
    QRandomGenerator::system()->fillRange(rastgele.data(), rastgele.size());
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(rastgele.data()), sizeof(rastgele)).toHex());
}
} // namespace

VeriServisi::VeriServisi(QObject* ebeveyn) : QObject(ebeveyn)
{
}

VeriServisi::~VeriServisi()
{
    // Kitap iş parçacığının elindeki kaynak, servis gittikten sonra eski kimliği vermesin.
    QMutexLocker kilit(&kimlikKutusu_->kilit);
    kimlikKutusu_->deger.reset();
}

Depo* VeriServisi::depo() const
{
    Q_ASSERT_X(QThread::currentThread() == thread(), "VeriServisi::depo", "yalnız veri iş parçacığında");
    return depo_.get();
}

Hlc* VeriServisi::hlc() const
{
    Q_ASSERT_X(QThread::currentThread() == thread(), "VeriServisi::hlc", "yalnız veri iş parçacığında");
    return hlc_.get();
}

QString VeriServisi::kurulumKimligi() const
{
    QMutexLocker kilit(&kurulumKilidi_);
    return kurulum_;
}

std::optional<VeriServisi::SunucuKimligi> VeriServisi::kitapKimligi() const
{
    if (!baglantiVar())
        return std::nullopt;
    QMutexLocker kilit(&kimlikKutusu_->kilit);
    return kimlikKutusu_->deger;
}

std::function<std::optional<VeriServisi::SunucuKimligi>()> VeriServisi::kitapKimligiKaynagi() const
{
    return [kutu = kimlikKutusu_]() -> std::optional<SunucuKimligi> {
        if (!baglantiVar())
            return std::nullopt;
        QMutexLocker kilit(&kutu->kilit);
        return kutu->deger;
    };
}

void VeriServisi::kitapKimliginiYenile(bool acik)
{
    QMutexLocker kilit(&kimlikKutusu_->kilit);
    if (acik && kimlik_)
        kimlikKutusu_->deger = SunucuKimligi{kimlik_->sunucu, kimlik_->token, kimlik_->hesap};
    else
        kimlikKutusu_->deger.reset();
}

bool VeriServisi::baglantiVar()
{
    return !varsayilanSunucu().isEmpty();
}

QByteArray VeriServisi::yoneticiNoktasi() const
{
    return yoneticiNoktasi_.isEmpty() ? muhur::yoneticiNoktasi() : yoneticiNoktasi_;
}

bool VeriServisi::kurulumKimligiGecerli(const QString& kimlik)
{
    static const QRegularExpression desen(QStringLiteral("^[0-9a-f]{32}\\z"));
    return desen.match(kimlik).hasMatch();
}

void VeriServisi::baslat(const QString& veriDizini)
{
    if (depo_)
        return;
    if (!QDir().mkpath(veriDizini)) {
        qCWarning(lcVeri) << "Veri dizini kurulamadı:" << veriDizini;
        emit acilamadi(QStringLiteral("Veri dizini kurulamadı"));
        return;
    }
    auto depo = std::make_unique<Depo>(QDir(veriDizini).filePath(QStringLiteral("kelam.sqlite")));
    if (!depo->ac()) {
        emit acilamadi(QStringLiteral("Yerel depo açılamadı"));
        return;
    }
    try {
        QString kurulum = depo->durum(KURULUM).value_or(QString());
        if (!kurulumKimligiGecerli(kurulum)) {
            if (!kurulum.isEmpty())
                qCWarning(lcVeri) << "Geçersiz kurulum kimliği yenilendi.";
            kurulum = yeniKurulumKimligi();
            depo->durumYaz(KURULUM, kurulum);
        }
        hlc_ = std::make_unique<Hlc>(kurulum, [] { return QDateTime::currentMSecsSinceEpoch(); },
                                     depo->durum(HLC_SON).value_or(QString()));
        QMutexLocker kilit(&kurulumKilidi_);
        kurulum_ = kurulum;
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
        emit acilamadi(QStringLiteral("Yerel depo okunamadı"));
        return;
    }
    depo_ = std::move(depo);
    veriDizini_ = veriDizini;
    blob_ = std::make_unique<BlobDeposu>(QDir(veriDizini).filePath(QStringLiteral("esitleme/blob")));
    motor_ = std::make_unique<EsitlemeMotoru>(*depo_, *hlc_, *blob_, &duvarSaati);
    try {
        motor_->notIsaretiniKur();
        motor_->saklananlariGeriKoy();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();   // sonraki açılışta yeniden denenir
    }
    motor_->uygulandiginda([this](const QString& ns, const QString& key) { uygulananlar_.append({ns, key}); });
    emit hazir(kurulumKimligi());
    esitlemeDurumunuGonder();
    kitaplarimiGonder();
}

bool VeriServisi::yazimaIzinVar(const char* ad) const
{
    if (kaydediyor_.load())
        return true;
    qCDebug(lcVeri) << "Kaydetmeyen kip: yazım yapılmadı:" << ad;
    return false;
}

bool VeriServisi::eskiHesap(quint64 hesapNesli, const char* ad) const
{
    if (hesapNesli == HER_HESAP || hesapNesli == hesapNesli_)
        return false;
    // Genel denetim K2 (Görev 9 düzeltme 3'ün sözlük kuralı): GUI önceki hesabın verisi silinmeden önce kuyruğa koydu.
    qCInfo(lcVeri).noquote() << QStringLiteral("Önceki hesabın yazımı yazılmadı (%1).").arg(QLatin1String(ad));
    return true;
}

void VeriServisi::hlcSakla()
{
    // Yerel yazımın HLC'si kalıcı olsun: yeniden açılışta saat geri gitmişse bile damgalar gerilemez. Yalnız büyütülür (A2-32
    // N2): Anytype iş parçacığı kendi Hlc'siyle daha büyüğünü saklamış, haberi henüz buraya ulaşmamış olabilir.
    depo_->durumBuyut(HLC_SON, hlc_->son());   // koşullu tek ifade: iş parçacıkları arası yarışta da küçülmez
}

void VeriServisi::konumYaz(const QString& kitap, const QString& konumJson, double ilerleme, quint64 hesapNesli)
{
    if (!depo_)
        return;
    if (eskiHesap(hesapNesli, "konum") || !yazimaIzinVar("konum")) {
        yerelSonucBildir(kitap, std::nullopt);   // GUI'nin iyimser değeri depodaki hâline döner
        return;
    }
    int oncekiYuzde = 0, yuzde = 0;
    try {
        const std::optional<Kayit> eski = depo_->kayit(QStringLiteral("kitap"), kitap);
        if (eski)
            oncekiYuzde = qRound(KitapDurumu::belgeden(kitap, eski->doc, eski->silindi).ilerleme * 100);
        const KitapDurumu durum =
            KitapYazici(*depo_, *hlc_).konumYaz(kitap, konumJson, ilerleme, QDateTime::currentMSecsSinceEpoch());
        yuzde = qRound(durum.ilerleme * 100);
        yerelSonucBildir(kitap, durum);   // yazım kalıcı; hlc.son'un yazılamaması bildirimi engellemez
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Konum yazılamadı:" << h.what();
        yerelSonucBildir(kitap, std::nullopt);
        return;
    }
    gidenBildir();
    try {
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Konum yazıldı, HLC (hlc.son) saklanamadı:" << h.what();
    }
    if (yuzde != oncekiYuzde)
        emit okumaKayitlariDegisti();   // her sayfa çevirmede değil
}

void VeriServisi::sonOkumaYaz(const QString& kitap, const QString& yedekKonumJson, double yedekIlerleme,
                              quint64 hesapNesli)
{
    if (!depo_)
        return;
    if (eskiHesap(hesapNesli, "son okuma") || !yazimaIzinVar("son okuma")) {
        yerelSonucBildir(kitap, std::nullopt);
        return;
    }
    std::optional<KitapDurumu> durum;
    try {
        durum = KitapYazici(*depo_, *hlc_).sonOkumaYaz(kitap, QDateTime::currentMSecsSinceEpoch());
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Son okuma yazılamadı:" << h.what();
        yerelSonucBildir(kitap, std::nullopt);
        return;
    }
    if (!durum) {
        if (!yedekKonumJson.isEmpty())
            konumYaz(kitap, yedekKonumJson, yedekIlerleme);   // sonucu o bildirir
        else
            yerelSonucBildir(kitap, std::nullopt);
        return;
    }
    yerelSonucBildir(kitap, *durum);
    try {
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Son okuma yazıldı, HLC (hlc.son) saklanamadı:" << h.what();
    }
    gidenBildir();
}

void VeriServisi::yerelSonucBildir(const QString& kitap, const std::optional<KitapDurumu>& durum)
{
    if (durum) {
        emit yerelKitapYazildi(*durum);
        return;
    }
    // Yazılamadı ya da yazılacak bir şey yoktu: GUI'nin iyimser değeri depodaki hâlle düzeltilir.
    KitapDurumu d;
    d.kimlik = kitap;
    try {
        if (const std::optional<Kayit> k = depo_->kayit(QStringLiteral("kitap"), kitap))
            d = KitapDurumu::belgeden(kitap, k->doc, k->silindi);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
    emit yerelKitapYazildi(d);
}

void VeriServisi::gidenBildir()
{
    try {
        emit gidenDegisti(depo_->gidenSayisi());
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
}

void VeriServisi::oturumYaz(const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum, quint64 hesapNesli)
{
    if (!depo_ || eskiHesap(hesapNesli, "okuma günlüğü") || !yazimaIzinVar("okuma günlüğü"))
        return;
    try {
        OkumaKaydiYazici(*depo_, *hlc_, kurulumKimligi()).oturumYaz(kitap, bas, son, basBolum, sonBolum);
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Okuma kaydı yazılamadı:" << h.what();
    }
    gidenBildir();
    planVerisiniGonder();   // Plan ekranının okuma serisi
    emit okumaKayitlariDegisti();
}

void VeriServisi::bolumOkundu(const QString& kitap, int bolum, qint64 simdi, quint64 hesapNesli)
{
    if (!depo_ || eskiHesap(hesapNesli, "okunan bölüm") || !yazimaIzinVar("okunan bölüm"))
        return;
    try {
        if (!OkunanBolumYazici(*depo_, *hlc_).yaz(kitap, bolum, simdi))
            return;   // kısma: yeni bir şey yazılmadı
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Okunan bölüm yazılamadı:" << h.what();
    }
    gidenBildir();
    emit anytypeKayitlariDegisti();
}

void VeriServisi::kitapDurumlariniGonder()
{
    if (!depo_)
        return;
    try {
        QList<KitapDurumu> durumlar;
        for (const Kayit& k : depo_->kayitlar(QStringLiteral("kitap")))
            durumlar.append(KitapDurumu::belgeden(k.key, k.doc, k.silindi));
        emit kitapDurumlari(durumlar);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
}

void VeriServisi::kayitlariGonder(const QString& ns)
{
    if (!depo_)
        return;
    try {
        emit kayitlar(ns, depo_->kayitlar(ns));
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
}

// ---- Sözlük (alt proje 3) ----

bool VeriServisi::sozlukYaz(quint64 yazim, quint64 hesapNesli, const char* ad,
                            const std::function<void(SozlukYazici&)>& is, bool anytype)
{
    if (!depo_)
        return false;
    sonYazim_ = std::max(sonYazim_, yazim);   // yazılamasa da işlendi: GUI'nin iyimser değeri özetle düzelir
    if (hesapNesli != HER_HESAP && hesapNesli != hesapNesli_) {
        // Görev 9 düzeltme 3 (m3): GUI önceki hesabın verisi silinmeden önce kuyruğa koydu: yeni hesaba yazılmaz.
        qCInfo(lcVeri).noquote() << QStringLiteral("Önceki hesabın sözlük yazımı yazılmadı (%1).").arg(QLatin1String(ad));
        sozlukOzetiPlanla();
        return false;
    }
    if (!yazimaIzinVar(ad)) {
        sozlukOzetiPlanla();
        return false;
    }
    try {
        SozlukYazici yazici(*depo_, *hlc_, &duvarSaati);
        is(yazici);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri).noquote() << QStringLiteral("Sözlük yazılamadı (%1):").arg(QLatin1String(ad)) << h.what();
        sozlukOzetiPlanla();
        return false;
    }
    try {
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Sözlük yazıldı, HLC (hlc.son) saklanamadı:" << h.what();
    }
    gidenBildir();
    sozlukOzetiPlanla();
    if (anytype)
        emit anytypeKayitlariDegisti();   // Görev 8 (C4): yalnız tetik; kelime işlerini görüntü uzlaştırması üretir
    return true;
}

void VeriServisi::sozlukOzetiPlanla()
{
    // Kuyruğun sonuna tek kurulum: o ana dek kuyruklanmış bütün yazımlar işlendikten sonra çalışır (yazım
    // patlamasında her yazım için ~60 ms/20 000 bakışlık tam kurulum yapılmaz).
    if (ozetPlanli_)
        return;
    ozetPlanli_ = true;
    QMetaObject::invokeMethod(this, [this] {
        ozetPlanli_ = false;
        sozlukOzetiniGonder();
    }, Qt::QueuedConnection);
}

void VeriServisi::sozlukBakisKaydet(quint64 yazim, const BakSonucu& sonuc, const QString& basilan,
                                    const std::optional<BakisYeri>& yer, const QString& bakisAnahtari, quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, "bakisKaydet", [&](SozlukYazici& y) {
        // Görev 8: Kubbealtı sonucu Kelime sayfası için yerel önbelleğe (eşitlenmez), bakışla aynı işlemde.
        bool yazildi = false;
        const bool tamam = depo_->islem([&] {
            yazildi = y.bakisKaydet(sonuc, basilan, yer, bakisAnahtari).has_value();
            if (yazildi && sonuc.kubbealti && !sonuc.kubbealti->id.isEmpty())
                depo_->durumYaz(QStringLiteral("anytype.kubbealti.") + sonuc.kubbealti->id,
                    QString::fromUtf8(QJsonDocument(anytype::kubbealtiJson(*sonuc.kubbealti)).toJson(QJsonDocument::Compact)));
        });
        if (!tamam)
            throw DepoHatasi("bakış ve Kubbealtı önbelleği yazılamadı");
        if (!yazildi)
            qCDebug(lcVeri) << "Bakış yazılmadı (sözlük sonucu ya da bakış anahtarı yok).";
    });
}

void VeriServisi::sozlukMaddeAcildi(quint64 yazim, const QString& site, const QString& maddeId, quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, "maddeAcildi", [&](SozlukYazici& y) { y.maddeAcildi(site, maddeId); });
}

namespace {

// Sözcüğün (canlı) katlı anahtarı; yoksa boş.
QString katliSozcuk(const Depo& depo, const QString& sozcuk)
{
    const auto cift = sozcukCifti(sozcuk);
    const auto k = depo.kayit(sozluk_ns::SOZCUK, sozcuk);
    return cift && k && !k->silindi && k->doc ? Sozcuk::belgeden(cift->first, cift->second, *k->doc, Hlc::ms(k->hlc)).katliAnahtar
                                              : QString();
}

QString kayitHlc(const Depo& depo, const QString& notAnahtari)
{
    const auto k = depo.kayit(sozluk_ns::NOT, notAnahtari);
    return k ? k->hlc : QString();
}

}  // namespace

void VeriServisi::sozlukNotKaydet(quint64 yazim, const QString& notAnahtari, const QString& sozcuk,
                                  const QString& metin, qint64 zaman, const QString& taslak, quint64 hesapNesli)
{
    bool yazildi = false;
    QString degisen;   // notu değişen kelime
    const bool tamam = sozlukYaz(yazim, hesapNesli, "notKaydet", [&](SozlukYazici& y) {
        const QString once = kayitHlc(*depo_, notAnahtari);
        yazildi = taslakla(taslak, [&] {
            return y.notKaydet(notAnahtari, sozcuk, metin, zaman > 0 ? std::optional<qint64>(zaman) : std::nullopt);
        });
        if (!yazildi)
            qCWarning(lcVeri) << "Not reddedildi (boş metin, geçersiz anahtar ya da sözcük silinmiş); yazılmadı.";
        if (kayitHlc(*depo_, notAnahtari) != once)
            degisen = katliSozcuk(*depo_, sozcuk);
    });
    if (tamam && !degisen.isEmpty())
        emit kelimeNotuDegisti(degisen);
    if (!taslak.isEmpty())
        emit kelimeTaslagiYazildi(taslak, yazildi);
}

void VeriServisi::sozlukNotSil(quint64 yazim, const QString& notAnahtari, const QString& taslak, quint64 hesapNesli)
{
    bool silindi = false;
    QString degisen;
    const bool tamam = sozlukYaz(yazim, hesapNesli, "notSil", [&](SozlukYazici& y) {
        if (const auto k = depo_->kayit(sozluk_ns::NOT, notAnahtari); k && !k->silindi && k->doc)
            degisen = katliSozcuk(*depo_, k->doc->value(QStringLiteral("sozcuk")).toString());
        silindi = taslakla(taslak, [&] {
            y.notSil(notAnahtari);
            return true;
        });
    });
    if (tamam && silindi && !degisen.isEmpty())
        emit kelimeNotuDegisti(degisen);
    if (!taslak.isEmpty())
        emit kelimeTaslagiYazildi(taslak, silindi);
}

void VeriServisi::sozlukListedenCikar(quint64 yazim, const QString& tdvId, quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, "listedenCikar", [&](SozlukYazici& y) { y.listedenCikar(tdvId); });
}

void VeriServisi::sozlukRengiDegistir(quint64 yazim, const QString& kelime, bool kaldir, quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, kaldir ? "rengiKaldir" : "rengiGeriGetir", [&](SozlukYazici& y) {
        kaldir ? y.rengiKaldir(kelime) : y.rengiGeriGetir(kelime);
    }, false);
}

void VeriServisi::sozlukTekrarBas(quint64 yazim, const QString& sozcuk, kelime_tekrar::Dugme dugme, qint64 zaman,
                                  quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, "tekrarBas", [&](SozlukYazici& y) { y.tekrarBas(sozcuk, dugme, zaman); }, false);
}

void VeriServisi::sozlukTekrarGeriAl(quint64 yazim, const QString& sozcuk, const TekrarKaydi& beklenen,
                                     const TekrarKaydi& onceki, quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, "tekrarGeriAl", [&](SozlukYazici& y) { y.tekrarGeriAl(sozcuk, beklenen, onceki); }, false);
}

void VeriServisi::sozlukSayfaOkundu(quint64 yazim, const QStringList& yazilislar, qint64 gun, quint64 hesapNesli)
{
    sozlukYaz(yazim, hesapNesli, "sayfaOkundu", [&](SozlukYazici& y) { y.sayfaOkundu(yazilislar, gun); }, false);
}

bool VeriServisi::taslakla(const QString& taslak, const std::function<bool()>& is)
{
    if (taslak.isEmpty())
        return is();
    bool yazildi = false;
    const bool tamam = depo_->islem([&] {
        yazildi = is();
        if (yazildi)
            taslagiDusur(taslak);
    });
    if (!tamam)
        throw DepoHatasi("Kelime notu taslağı yazılamadı; işlem geri alındı");
    return yazildi;
}

void VeriServisi::sozlukOzetiniGonder()
{
    if (!depo_)
        return;
    try {
        SozlukOzeti ozet = SozlukOzeti::kur(*depo_);
        ozet.sonYazim = sonYazim_;
        const QSet<QString> boyali = ozet.boyamaKumesi();
        emit solmaAdimlari(ozet.solmaAdimlari(boyali));
        emit boyamaKumesi(boyali);
        emit sozlukOzeti(ozet);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Sözlük özeti kurulamadı:" << h.what();
    }
}

// ---- İşaretler (okuma araçları) ----

void VeriServisi::isaretYaz(quint64 yazim, const char* ad, const std::function<void(IsaretYazici&)>& is,
                            quint64 hesapNesli)
{
    if (!depo_)
        return;
    isaretSonYazim_ = std::max(isaretSonYazim_, yazim);   // yazılamasa da işlendi: GUI'nin iyimser hâli özetle düzelir
    if (eskiHesap(hesapNesli, ad) || !yazimaIzinVar(ad)) {
        isaretOzetiPlanla();
        return;
    }
    try {
        IsaretYazici yazici(*depo_, *hlc_);
        is(yazici);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri).noquote() << QStringLiteral("İşaret yazılamadı (%1):").arg(QLatin1String(ad)) << h.what();
        isaretOzetiPlanla();
        return;
    }
    try {
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "İşaret yazıldı, HLC (hlc.son) saklanamadı:" << h.what();
    }
    gidenBildir();
    emit anytypeKayitlariDegisti();
    isaretOzetiPlanla();
}

void VeriServisi::isaretOzetiPlanla()
{
    // sozlukOzetiPlanla gibi: kuyruğun sonuna tek kurulum.
    if (isaretOzetPlanli_)
        return;
    isaretOzetPlanli_ = true;
    QMetaObject::invokeMethod(this, [this] {
        isaretOzetPlanli_ = false;
        isaretOzetiniGonder();
    }, Qt::QueuedConnection);
}

void VeriServisi::isaretPlaniYaz(quint64 yazim, const IsaretPlani& plan, quint64 hesapNesli)
{
    isaretYaz(yazim, "planYaz", [&](IsaretYazici& y) { y.planYaz(plan); }, hesapNesli);
}

namespace {
const QString KELIME_TASLAKLARI = QStringLiteral("taslak.kelime");   // "taslak." öneki hesapla gidip gelir (EsitlemeMotoru)
const QString DEFTER_TASLAKLARI = QStringLiteral("taslak.defter.");  // + not anahtarı (birleşme k5, Ö-1)
}

void VeriServisi::defterNotuYaz(quint64 yazim, const anytype::DefterYazimi& verilen, quint64 hesapNesli)
{
    using anytype::NotBloklari;
    namespace dk = anytype::defter_kaydi;
    if (depo_ && eskiHesap(hesapNesli, "defterNotuYaz")) {
        // Genel denetim K2 / ileri birleşme m1: GUI önceki hesabın verisi silinmeden önce kuyruğa koydu: yeni hesaba yazılmaz;
        // düşen yazım olarak da bildirilmez (defterNotuYazilamadi yayılsaydı önceki hesabın metni bu hesabın bekleyeni olurdu).
        isaretSonYazim_ = std::max(isaretSonYazim_, yazim);
        isaretOzetiPlanla();
        return;
    }
    anytype::DefterYazimi istenen = verilen;
    const bool silme = istenen.metin.trimmed().isEmpty();
    const auto dusen = dusenYazimlar_.constFind(istenen.anahtar);
    const bool dusenUstune = dusen != dusenYazimlar_.cend() && NotBloklari::ayniMetin(istenen.taban, dusen->duz);
    const bool ekleme = !istenen.plan.eklenen.isEmpty() || (dusenUstune && dusen->ekleme);
    if (dusenUstune) {
        istenen.taban = dusen->taban;
        if (!silme) {
            const QStringList kendi = std::exchange(istenen.yaninda, dusen->yaninda);
            for (const QString& m : kendi)
                if (!istenen.yaninda.contains(m))
                    istenen.yaninda << m;
        }
    }
    anytype::DefterYazimi d = istenen;
    bool yazildi = false;
    isaretYaz(yazim, "defterNotuYaz", [&](IsaretYazici& y) {
        const auto k = depo_->kayit(isaret_ns::NOT, d.anahtar);
        if (!k && ekleme && !silme)   // notun ilk yazımı düşmüştü: kaydı bu yazım doğurur
            d.plan.eklenen << std::exchange(d.plan.guncellenen, {});
        if (k && !k->silindi && k->doc) {
            const Isaret simdiki = Isaret::belgeden(d.anahtar, *k->doc, Hlc::ms(k->hlc));
            if (NotBloklari::ayniMetin(simdiki.notMetni, verilen.taban))
                d.taban = verilen.taban;   // kayıt sonradan o metne gelmiş
            // Silme, kullanıcının gördüğü metne verilmiş bir karardır: not o arada başka yerde değiştiyse silinmez (8c düzeltme
            // turu 1, M4). Model bunu soruda yakalar; bu, değişikliğin silme yoldayken indiği dar pencere.
            if (silme && simdiki.notlu() && !NotBloklari::ayniMetin(simdiki.notMetni, d.taban))
                return;
            if (!silme) {
                const QString cihaz = Hlc::cihazi(k->hlc);
                // Bu cihazın damgasıyla Anytype'tan gelen metin yazılır.
                const QString ad = cihaz == hlc_->cihaz() ? QStringLiteral("Anytype")
                                                          : dk::cihazlar(*depo_).value(cihaz, QStringLiteral("başka cihaz"));
                const anytype::YazimKarari karar = anytype::yazimKarari(simdiki.notMetni, dk::notOku(*depo_, d.anahtar),
                                                                        d.taban, d.metin, ad, Hlc::ms(k->hlc));
                if (karar.metin != d.metin) {   // öteki hâl nota yalnız satır eklemiş: ikisi de kalır (P27)
                    d.metin = karar.metin;
                    for (Isaret& i : d.plan.guncellenen)
                        if (i.anahtar == d.anahtar)
                            i.notMetni = NotBloklari::duzMetin(NotBloklari::bloklar(d.metin));
                }
                if (karar.onceki)
                    dk::oncekiYaz(*depo_, d.anahtar, *karar.onceki);
            }
        }
        // Biçimli metin önce: arada kesilirse düz hâli kayıtla tutmaz, yok sayılır. Silinmiş nota (yazıcı diriltmez) yazılmaz.
        const bool ekleniyor = std::any_of(d.plan.eklenen.cbegin(), d.plan.eklenen.cend(),
                                           [&](const Isaret& i) { return i.anahtar == d.anahtar; });
        if (silme)
            dk::notunHepsiniSil(*depo_, d.anahtar);
        else if (ekleniyor || (k && !k->silindi))
            dk::notYaz(*depo_, d.anahtar, {d.metin, false, true});
        // Yerel depodaki taslak (Ö-1) ancak not yazılınca ve yazımla aynı işlemde düşer: önce değil. Taslak o arada yenilendiyse
        // (kullanıcı yazmayı sürdürdü) kalır. Eşitleyici sürümü adı ve zamanıyla tanır: yanında kalanların zamanları ayrı.
        const QString taslak = DEFTER_TASLAKLARI + istenen.anahtar;
        if (!depo_->islem([&] {
                y.planYaz(d.plan);
                if (ekleniyor || (k && !k->silindi)) {
                    qint64 z = QDateTime::currentMSecsSinceEpoch();
                    for (const QString& m : istenen.yaninda)
                        dk::oncekiYaz(*depo_, d.anahtar, {QString(), dk::cihazAdi(*depo_), z++, m});
                }
                if (const auto t = depo_->durum(taslak)) {
                    const QJsonObject o = QJsonDocument::fromJson(t->toUtf8()).object();
                    const QJsonArray kalan = o.value(QStringLiteral("y")).toArray();
                    if (o.value(QStringLiteral("m")).toString() == istenen.metin
                        && std::all_of(kalan.cbegin(), kalan.cend(),
                                       [&](const QJsonValue& m) { return istenen.yaninda.contains(m.toString()); }))
                        depo_->durumSil(taslak);
                }
                // Sürdürülen yazı yeni anahtardadır. Eski anahtarı bilmeyen modelin yazımında düşen yazımdan bilinir.
                for (const QString& eski : {istenen.taslak, dusen != dusenYazimlar_.cend() ? dusen->taslak : QString()})
                    if (!eski.isEmpty() && eski != istenen.anahtar)
                        depo_->durumSil(DEFTER_TASLAKLARI + eski);
            }))
            throw DepoHatasi("Defter notu yazılamadı; işlem geri alındı");
        yazildi = true;
    });
    if (yazildi) {
        dusenYazimlar_.remove(d.anahtar);
        emit defterNotuYazildi(d.kitap, d.anahtar, d.metin);
    } else {
        if (!silme)
            dusenYazimlar_.insert(istenen.anahtar, {NotBloklari::duzMetin(NotBloklari::bloklar(istenen.metin)), istenen.taban,
                                                    istenen.yaninda, ekleme, yazim});
        defterYazimiDustu(yazim, istenen);
    }
}

// Yazım düştü: yerel depodaki taslak (düşmedi) da gönderilir; Defter'i kapanmış kitabın kaydı onun anahtarı ve bayraklarıyla
// (son bilinen yer, devam, "Not al") alınır (ileri birleşme M-3). Okunamazsa boş: alan eski bilgiyle yetinir.
void VeriServisi::defterYazimiDustu(quint64 yazim, const anytype::DefterYazimi& d)
{
    QString taslak = d.anahtar, json;
    if (depo_) {
        try {
            json = depo_->durum(DEFTER_TASLAKLARI + taslak).value_or(QString());
            if (json.isEmpty() && !d.taslak.isEmpty()) {   // yeni anahtara daha taşınmamış
                json = depo_->durum(DEFTER_TASLAKLARI + d.taslak).value_or(QString());
                if (!json.isEmpty())
                    taslak = d.taslak;
            }
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Defter taslağı okunamadı:" << h.what();
        }
    }
    // Düşen yazımın taslağı saklanır (defterTaslagiYaz'ın yoldaki'si geri koyar): bayrakları depodakinin, metni ve tabanı düşenin.
    // Depoda yoksa (kurtarılan metnin yazımı) notu yazımdaki hâliyle; o hâl GUI'ye de gider (notun yeri başka yerde yok). Kaydı
    // doğmamışsa "Not al" taslağı gibidir: kendi anahtarıyla eklenir.
    if (const auto dusen = dusenYazimlar_.find(d.anahtar); dusen != dusenYazimlar_.end() && dusen->yazim == yazim) {
        QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
        if (o.isEmpty()) {
            o = {{QStringLiteral("k"), d.kitap},
                 {QStringLiteral("s"), dusen->ekleme ? QStringLiteral("taslak") : QStringLiteral("not")}};
            for (Isaret i : d.plan.eklenen + d.plan.guncellenen)
                if (i.anahtar == d.anahtar) {
                    if (dusen->ekleme)
                        i.notMetni.clear();
                    o.insert(QStringLiteral("i"), i.belge());
                    o.insert(QStringLiteral("g"), double(i.guncelleme));
                }
        }
        // Art arda yazımda taslak, öncekinin iyimser kaydı özetteyken kurulmuştu: kaydı var sanır. Eski anahtardaki taslak
        // (silinenin yerine yazılıyordu) kendi kaydınındır, olduğu gibi kalır.
        if (dusen->ekleme && taslak == d.anahtar) {
            const auto dogmamis = [](QJsonObject& t) {
                t.insert(QStringLiteral("s"), QStringLiteral("taslak"));
                if (QJsonObject i = t.value(QStringLiteral("i")).toObject(); !i.isEmpty()) {
                    i.insert(QStringLiteral("note"), QString());
                    t.insert(QStringLiteral("i"), i);
                }
            };
            dogmamis(o);
            if (QJsonObject t = QJsonDocument::fromJson(json.toUtf8()).object(); !t.isEmpty()) {
                dogmamis(t);
                json = QString::fromUtf8(QJsonDocument(t).toJson(QJsonDocument::Compact));
            }
        }
        o.insert(QStringLiteral("m"), d.metin);
        o.insert(QStringLiteral("t"), d.taban);
        if (d.yaninda.isEmpty())
            o.remove(QStringLiteral("y"));
        else
            o.insert(QStringLiteral("y"), QJsonArray::fromStringList(d.yaninda));
        dusen->taslak = taslak;
        dusen->json = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
        if (json.isEmpty())
            json = dusen->json;
    }
    emit defterNotuYazilamadi(d.kitap, d.anahtar, d.metin, d.taban, taslak, json, d.yaninda, yazim);
}

// Yeri (`i`) olmayan taslak hiçbir nota yazılamaz: üstüne yazılacak ya da silinecek taslakların (yoksa düşen yazımınkinin)
// yerini ve türünü alır.
QString VeriServisi::yerliTaslak(const QString& json, const QStringList& eskiler, const QString& dusen) const
{
    const auto coz = [](const QString& m) { return QJsonDocument::fromJson(m.toUtf8()).object(); };
    QJsonObject o = coz(json);
    if (o.isEmpty() || o.contains(QStringLiteral("i")))
        return json;
    QStringList kaynaklar;
    for (const QString& a : eskiler)
        if (!a.isEmpty())
            kaynaklar << depo_->durum(DEFTER_TASLAKLARI + a).value_or(QString());
    kaynaklar << dusen;
    for (const QString& k : std::as_const(kaynaklar)) {
        const QJsonObject e = coz(k);
        if (!e.value(QStringLiteral("i")).isObject())
            continue;
        for (const auto& alan : {QStringLiteral("i"), QStringLiteral("g"), QStringLiteral("s")})
            o.insert(alan, e.value(alan));
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
    return json;
}

void VeriServisi::defterTaslagiYaz(const QString& anahtar, const QString& json, quint64 hesapNesli, const QString& eskiAnahtar,
                                   quint64 yoldaki)
{
    if (!depo_ || anahtar.isEmpty())
        return;
    if (hesapNesli != HER_HESAP && hesapNesli != hesapNesli_) {
        qCInfo(lcVeri) << "Önceki hesabın Defter taslağı yazılmadı.";
        return;
    }
    const DusenYazim dusen = dusenYazimlar_.value(anahtar);
    const bool geri = json.isEmpty() && yoldaki && dusen.yazim == yoldaki;   // silinirken yerine konacak
    // Yazılamadıysa Depo günlüğe yazar.
    depo_->islem([&] {
        if (json.isEmpty())
            depo_->durumSil(DEFTER_TASLAKLARI + anahtar);
        else
            depo_->durumYaz(DEFTER_TASLAKLARI + anahtar, yerliTaslak(json, {anahtar, eskiAnahtar, dusen.taslak}, dusen.json));
        for (const QString& eski : {eskiAnahtar, dusen.taslak})   // yazımı başka model başlattıysa GUI eskisini bilmez
            if (!eski.isEmpty() && eski != anahtar)
                depo_->durumSil(DEFTER_TASLAKLARI + eski);
        if (geri)   // notun eski anahtarında olabilir: silmelerden sonra
            depo_->durumYaz(DEFTER_TASLAKLARI + dusen.taslak, dusen.json);
    });
}

void VeriServisi::defterTaslaklariniGonder()
{
    if (!depo_)
        return;
    QVariantMap m;
    try {
        for (const auto& [a, d] : depo_->durumlar(DEFTER_TASLAKLARI))
            m.insert(a.mid(DEFTER_TASLAKLARI.size()), d);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Defter taslakları okunamadı:" << h.what();
        return;
    }
    emit defterTaslaklari(m, false);
}

namespace {
// "taslak.kelime"nin bölümleri (KelimeTaslaklari.qml json()): d düzenlemeler, t yeni not taslakları, a arama notları, g yazımı
// süren taslaklar (kimlik → taslak). Burada yalnız `g` bilinir.
bool taslakYok(const QJsonObject& o)
{
    for (const char* b : {"d", "t", "a", "g"})
        if (!o.value(QLatin1String(b)).toObject().isEmpty())
            return false;
    return true;
}
} // namespace

QString VeriServisi::bitenleriSuz(const QString& json) const
{
    if (bitenTaslaklar_.isEmpty() || json.isEmpty())
        return json;
    const QJsonDocument belge = QJsonDocument::fromJson(json.toUtf8());
    if (!belge.isObject())
        return json;
    QJsonObject o = belge.object();
    QJsonObject g = o.value(QLatin1String("g")).toObject();
    bool degisti = false;
    for (const QString& k : bitenTaslaklar_) {
        if (g.contains(k)) {
            g.remove(k);
            degisti = true;
        }
    }
    if (!degisti)
        return json;
    if (g.isEmpty())
        o.remove(QLatin1String("g"));
    else
        o.insert(QLatin1String("g"), g);
    return taslakYok(o) ? QString() : QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void VeriServisi::taslagiDusur(const QString& taslak)
{
    bitenTaslaklar_.insert(taslak);
    const std::optional<QString> eski = depo_->durum(KELIME_TASLAKLARI);
    if (!eski)
        return;
    const QString yeni = bitenleriSuz(*eski);
    if (yeni == *eski)
        return;
    if (yeni.isEmpty())
        depo_->durumSil(KELIME_TASLAKLARI);
    else
        depo_->durumYaz(KELIME_TASLAKLARI, yeni);
}

void VeriServisi::kelimeTaslaklariniYaz(const QString& json, quint64 hesapNesli)
{
    if (!depo_)
        return;
    if (hesapNesli != HER_HESAP && hesapNesli != hesapNesli_) {
        qCInfo(lcVeri) << "Önceki hesabın kelime notu taslakları yazılmadı.";
        return;
    }
    try {
        const QString suzulmus = bitenleriSuz(json);
        if (suzulmus.isEmpty())
            depo_->durumSil(KELIME_TASLAKLARI);
        else
            depo_->durumYaz(KELIME_TASLAKLARI, suzulmus);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Kelime notu taslakları yazılamadı:" << h.what();
    }
}

void VeriServisi::kelimeTaslaklariniGonder()
{
    if (!depo_)
        return;
    QString json;
    try {
        json = depo_->durum(KELIME_TASLAKLARI).value_or(QString());
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Kelime notu taslakları okunamadı:" << h.what();
        return;
    }
    emit kelimeTaslaklari(json, false, hesapNesli_);
}

void VeriServisi::defterVerisiniGonder(const QString& kitap)
{
    if (!depo_)
        return;
    anytype::DefterVerisi v;
    v.kitap = kitap;
    try {
        v = anytype::defter_kaydi::oku(*depo_, kitap);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Defter verisi okunamadı:" << h.what();
    }
    v.sonYazim = isaretSonYazim_;
    emit defterVerisi(v);
}

void VeriServisi::yerImiYaz(quint64 yazim, const YerImi& yer, quint64 hesapNesli)
{
    isaretYaz(yazim, "yerImiYaz", [&](IsaretYazici& y) { y.yerImiYaz(yer); }, hesapNesli);
}

void VeriServisi::yerImiSil(quint64 yazim, const QString& anahtar, quint64 hesapNesli)
{
    isaretYaz(yazim, "yerImiSil", [&](IsaretYazici& y) { y.yerImiSil(anahtar); }, hesapNesli);
}

void VeriServisi::isaretOzetiniGonder()
{
    if (!depo_)
        return;
    try {
        IsaretOzeti ozet = IsaretOzeti::kur(*depo_);
        ozet.sonYazim = isaretSonYazim_;
        emit isaretOzeti(ozet);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "İşaret özeti kurulamadı:" << h.what();
    }
}

void VeriServisi::disaridanGozle(const QString& ns, const QStringList& anahtarlar)
{
    if (anahtarlar.isEmpty() || !hlc_)
        return;
    try {
        for (const QString& a : anahtarlar)
            if (const std::optional<Kayit> k = depo_->kayit(ns, a))
                hlc_->gozlem(k->hlc);
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Dışarıdan yazılan kayıtların HLC'si gözlenemedi:" << h.what();
    }
}

void VeriServisi::sozlukDisaridanYazildi(const QStringList& notlar)
{
    if (!depo_)
        return;
    disaridanGozle(sozluk_ns::NOT, notlar);
    sozlukOzetiPlanla();
    gidenBildir();
}

void VeriServisi::isaretlerDisaridanYazildi(const QStringList& anahtarlar)
{
    if (!depo_)
        return;
    disaridanGozle(isaret_ns::NOT, anahtarlar);
    isaretOzetiniGonder();
    gidenBildir();
}

// ---- Eşitleme ----

void VeriServisi::kapanisBaslat(int sureMs)
{
    kapanisSiniri_.store(steadyMs() + std::max(0, sureMs));
}

bool VeriServisi::kapaniyor() const
{
    const qint64 sinir = kapanisSiniri_.load();
    return sinir != 0 && steadyMs() >= sinir;
}

bool VeriServisi::esitlemeIstegiAyir()
{
    return !istekBekliyor_.exchange(true);
}

EsitlemeSunucusu* VeriServisi::sunucu()
{
    // Bağlantı dosyası yoksa hesap (eski sürümle bağlanmış olsa da) ağa çıkmaz; içe aktarılınca aynı kimlikle sürer.
    if (!kimlik_ || !baglantiVar())
        return nullptr;
    if (!sunucu_) {
        if (fabrika_)
            sunucu_ = fabrika_(kimlik_->sunucu, kimlik_->token);
        else
            sunucu_ = std::make_unique<HttpEsitlemeSunucusu>(kimlik_->sunucu, kimlik_->token, ISTEK_ZAMAN_ASIMI_MS,
                                                              [this] { return kapaniyor(); });
    }
    return sunucu_.get();
}

void VeriServisi::hesapVerisiSilindi()
{
    qCInfo(lcVeri) << "Başka bir hesaba bağlanıldı; önceki hesabın sunucuda olduğu bilinmeyen kayıtları saklandı, yerel verisi kaldırıldı.";
    emit okurHesabiDegisti();
    ++hesapNesli_;
    dusenYazimlar_.clear();
    bitenTaslaklar_.clear();
    // Defter belleği nesil ilerlemeden temizlenir (m1): arada önceki hesabın Defter metni yeni nesille yazılamasın.
    emit defterTaslaklari({}, true);
    emit kelimeTaslaklari(QString(), true, hesapNesli_);
    kitapDurumlariniGonder();
    sozlukOzetiniGonder();
    isaretOzetiniGonder();
    planVerisiniGonder();
    kitaplarimiGonder();
    // Yeni hesabın kasasından dönen taslaklar (A3-29); notlarının özetinden sonra: yazılacakları yer görülsün.
    defterTaslaklariniGonder();
    kelimeTaslaklariniGonder();
    emit anytypeKayitlariDegisti();   // R1-m4 (dal sonu): eşitleyicinin kelime dizini önbelleği eski hesabın kelimelerini tutmasın
}

bool VeriServisi::kimlikAyarla(const QUrl& sunucu, const QString& token, const QString& hesap, quint64 nesil)
{
    if (!depo_)
        return false;
    bool tamam = true;
    if (!hesap.isEmpty()) {
        try {
            if (motor_->hesabaBaglanildi(hesap))
                hesapVerisiSilindi();
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Hesap değişimi yazılamadı; bağlanılmadı:" << h.what();
            tamam = false;
        }
    }
    sunucu_.reset();
    planSunucusu_.reset();
    raporSunucusu_.reset();
    anahtarReddedildi_ = false;
    beklenenKimlik_.reset();
    kimlik_.reset();
    if (tamam)
        kimlik_ = Kimlik{sunucu, token, nesil, hesap};
    sunucuCekmesiAyarla(0);   // yeni kimlik: o sunucudan ilk çekme beklenir
    esitlemeDurumunuGonder();
    return tamam;
}

void VeriServisi::sunucuCekmesiAyarla(int durum)
{
    if (sunucuCekmesi_ == durum)
        return;
    sunucuCekmesi_ = durum;
    emit sunucuCekmesiDegisti(durum);
}

void VeriServisi::kimlikSil()
{
    // Çıkış: yerel onay kapanır (imleç, giden, hesap kaydı kalır); yeniden bağlanınca okur yeniden onaylar.
    sunucu_.reset();
    planSunucusu_.reset();
    raporSunucusu_.reset();
    anahtarReddedildi_ = false;
    if (std::exchange(beklenenKimlik_, std::nullopt))
        sunucuCekmesiAyarla(1);   // çekilecek sunucu yok
    kimlik_.reset();
    if (motor_) {
        try {
            motor_->yerelOnayiKapat();
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Eşitleme onayı kapatılamadı:" << h.what();
        }
    }
    esitlemeDurumunuGonder();
}

void VeriServisi::onayiReddet()
{
    if (!motor_)
        return;
    try {
        motor_->onayiYereldeReddet();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Eşitleme reddi yazılamadı:" << h.what();
    }
    esitlemeDurumunuGonder();
}

void VeriServisi::sonucIsle(DonguSonucu sonuc, const QString& token)
{
    if (sonuc == DonguSonucu::Kapandi) {
        try {
            if (HesapDeposu(*depo_, nullptr).sunumIzniBitti())   // sunucudaki izin eşitleme onayıyla birlikte silindi
                hesapBildir();
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << h.what();   // sıradaki gelen kutusu düzeltir
        }
        emit esitlemeKapandi();
    }
    // Kimlik yalnız reddedilen token hâlâ geçerliyse unutulur (arada yeniden bağlanıldıysa yeni kimlik kalır).
    if (sonuc == DonguSonucu::KimlikReddedildi && kimlik_ && kimlik_->token == token) {
        const quint64 nesil = kimlik_->nesil;
        kimlik_.reset();
        sunucu_.reset();
        planSunucusu_.reset();
        raporSunucusu_.reset();
        anahtarReddedildi_ = false;
        try {
            motor_->yerelOnayiKapat();   // Android: 401 bağlantıyı ve onayı unutur; imleç/giden/hesap kalır
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Eşitleme onayı kapatılamadı:" << h.what();
        }
        try {
            HesapDeposu(*depo_, sirlar()).reddedildi();   // token silinir; hesap.* ve veri kalır
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Bağlantı reddi yazılamadı:" << h.what();
        }
        qCWarning(lcVeri) << "Sunucu bu cihazın bağlantısını tanımıyor (401); kimlik ve onay unutuldu, veri yerinde.";
        hesapBildir();
        emit kimlikReddedildi(nesil);
    }
}

void VeriServisi::uygulananlariBildir()
{
    bool sozluk = false, isaret = false, plan = false, anytype = false, kitaplarim = false, okuma = false;
    QSet<QString> kitaplar;
    for (const auto& [ns, key] : std::as_const(uygulananlar_)) {
        if (ns == u"kitaplarim")
            kitaplarim = true;
        else if (ns == u"kitap")
            kitaplar.insert(key);
        else if (ns == u"okuma_kaydi" || ns == u"plan_gunu_ozeti" || ns == orman_ns::ORMAN_GUNU)
            plan = true;
        else if (ns == sozluk_ns::RENK || ns == sozluk_ns::TEKRAR || ns == sozluk_ns::SOLMA)
            sozluk = true;   // sayfadaki boya ve kelime kartları; Anytype'ta karşılığı yok
        else if (sozlukAdAlani(ns))
            sozluk = anytype = true;   // Görev 8 (C4): kelime sayfaları
        else if (ns == isaret_ns::NOT || ns == isaret_ns::YER_IMI)
            isaret = anytype = true;
        else if (ns == okunan_bolum::NS)
            anytype = true;
        okuma = okuma || ns == u"okuma_kaydi" || ns == u"kitap";
    }
    uygulananlar_.clear();
    try {
        for (const QString& kitap : std::as_const(kitaplar)) {
            const std::optional<Kayit> k = depo_->kayit(QStringLiteral("kitap"), kitap);
            if (k)
                emit kitapDurumuDegisti(KitapDurumu::belgeden(kitap, k->doc, k->silindi));
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
    // Hemen (birleştirilmeden): kuyrukta bekleyen yerel yazımlar bu özetin sonYazim'ından büyük kalır; GUI onları
    // bu özetin üstüne yeniden uygular.
    if (sozluk)
        sozlukOzetiniGonder();
    if (isaret)
        isaretOzetiniGonder();
    if (plan)
        planVerisiniGonder();
    if (anytype)
        emit anytypeKayitlariDegisti();
    if (okuma)
        emit okumaKayitlariDegisti();
    if (kitaplarim)
        kitaplarimiGonder();
}

void VeriServisi::kitaplarimiGonder()
{
    if (!depo_)
        return;
    QList<KitaplarimKaydi> liste;
    KitapKenari kenar;
    try {
        kenar = motor_->kitapKenari();
        for (const Kayit& k : depo_->kayitlar(QStringLiteral("kitaplarim"))) {
            if (k.silindi || !k.doc)
                continue;
            if (auto kayit = KitaplarimKaydi::coz(k.key, *k.doc)) {
                kayit->yalnizBurada = depo_->durum(esitleme_durum::YALNIZ_BURADA_ONEKI + k.key).has_value();
                liste.append(*kayit);
            }
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
        return;
    }
    emit kitaplarimAdlari(kitaplarimAdlariniYenile(liste));
    emit kitapKenariOkundu(kenar);
    emit kitaplarimDegisti(liste);
}

void VeriServisi::yalnizBuradakiKitabiSil(const QString& kitap, quint64 hesapNesli)
{
    if (!depo_ || eskiHesap(hesapNesli, "kitap silme") || !yazimaIzinVar("kitap silme"))
        return;
    try {
        const QString isaret = esitleme_durum::YALNIZ_BURADA_ONEKI + kitap;
        if (!depo_->durum(isaret))
            return;   // bu arada sunucuda yeniden belirdi: olağan kitap, silmek için sunucuya sorulur
        const bool tamam = depo_->islem([&] {
            depo_->kademeliSil(QStringLiteral("kitaplarim"), kitap);   // giden'e yazılmaz: yalnız bu cihaz
            depo_->durumSil(isaret);
        });
        if (!tamam)
            return;
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
        return;
    }
    kitaplarimiGonder();
}

QHash<QString, QString> VeriServisi::kitaplarimAdlariniYenile(const QList<KitaplarimKaydi>& liste)
{
    const QString anahtar = QStringLiteral("kitaplarim_adlari");
    QHash<QString, QString> adlar;
    try {
        const QJsonObject eski =
            QJsonDocument::fromJson(depo_->durum(anahtar).value_or(QString()).toUtf8()).object();
        QJsonObject yeni = eski;
        // S20: kaydın adı; boşsa inmiş paketinki (raf ve aramayla aynı, kitaplarimKunyesi), o da yoksa asıl dosyanın adı.
        const QString kok = Kaynaklar::kitaplarimKoku();
        for (const KitaplarimKaydi& k : liste) {
            QString ad = kitaplarimKunyesi(kok, k.kimlik, k.baslik, k.yazar).first;
            if (ad.isEmpty())
                ad = k.asilAdi;
            if (!ad.isEmpty())
                yeni.insert(k.kimlik, ad);
        }
        for (auto it = yeni.constBegin(); it != yeni.constEnd(); ++it)
            adlar.insert(it.key(), it.value().toString());
        if (yeni != eski)
            depo_->durumYaz(anahtar, QString::fromUtf8(QJsonDocument(yeni).toJson(QJsonDocument::Compact)));
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
    return adlar;
}

void VeriServisi::esitle(const QString& neden)
{
    istekBekliyor_.store(false);
    if (!depo_ || kapaniyor())
        return;
    sunumKapatmayiGonder();
    EsitlemeSunucusu* s = sunucu();
    if (!s) {
        if (!beklenenKimlik_)   // token'ın yanıtı gelince hesapYukle yeniden çağırır
            sunucuCekmesiAyarla(1);   // çekilecek sunucu yok (kimlik ya da bağlantı dosyası yok)
        esitlemeDurumunuGonder();
        return;
    }
    const QString token = kimlik_->token;
    calisiyor_ = true;
    esitlemeDurumunuGonder();
    const DonguSonucu sonuc = motor_->dongu(*s);
    calisiyor_ = false;
    // Tekrar (ağ ya da depo hatası) dışında döngü çekmeyi bitirdi ya da çekilecek bir şey yok (onaysız, desteklenmiyor, kapandı,
    // kimlik reddedildi).
    if (sonuc != DonguSonucu::Tekrar)
        sunucuCekmesiAyarla(1);
    else if (sunucuCekmesi_ != 1)
        sunucuCekmesiAyarla(2);   // ilk çekme bitmedi (ağ, 5xx ya da yerel depo hatası; Y-m5): ipucu "Okur sunucusuyla eşitlenemiyor"
    qCDebug(lcVeri).noquote() << "Eşitleme döngüsü (" + neden + "):" << int(sonuc);
    uygulananlariBildir();
    sonucIsle(sonuc, token);
    esitlemeDurumunuGonder();
    // Okuma planları (onaydan bağımsız; 401 sonrası kimlik yoktur, sorulmaz): son denemeden 5 dk geçtiyse.
    planlariYenile(false);
}

void VeriServisi::onayVer()
{
    if (!depo_)
        return;
    EsitlemeSunucusu* s = sunucu();
    if (!s) {
        qCWarning(lcVeri) << "Kimlik ya da bağlantı yok; eşitleme onayı verilemedi.";
        return;
    }
    const QString token = kimlik_->token;
    sonucIsle(motor_->onayVer(*s), token);
    esitlemeDurumunuGonder();
}

void VeriServisi::onayiGeriAl()
{
    if (!depo_) {
        emit onayGeriAlmaBitti(false);
        return;
    }
    EsitlemeSunucusu* s = sunucu();
    if (!s) {
        qCWarning(lcVeri) << "Kimlik ya da bağlantı yok; eşitleme onayı geri alınamadı.";
        emit onayGeriAlmaBitti(false);
        return;
    }
    const QString token = kimlik_->token;
    const DonguSonucu sonuc = motor_->onayiGeriAl(*s);
    if (sonuc != DonguSonucu::Kapandi)
        qCWarning(lcVeri) << "Eşitleme onayı geri alınamadı; yerel durum değişmedi.";
    sonucIsle(sonuc, token);
    esitlemeDurumunuGonder();
    emit onayGeriAlmaBitti(sonuc == DonguSonucu::Kapandi);
}

// ---- Hesap (Task 11) ----

SirDeposu* VeriServisi::sirlar()
{
    if (!sirlarKuruldu_) {
        sirlarKuruldu_ = true;
        if (sirFabrikasi_)
            sirlar_ = sirFabrikasi_(veriDizini_);
    }
    return sirlar_.get();
}

void VeriServisi::sirTuruEkle(HesapBilgisi& b) const
{
    if (!sirlar_)
        return;
    switch (sirlar_->tur()) {
    case SirTuru::AnahtarZinciri: b.sirDeposu = QStringLiteral("anahtarZinciri"); break;
    case SirTuru::Dosya: b.sirDeposu = QStringLiteral("dosya"); break;
    case SirTuru::Oturum: b.sirDeposu = QStringLiteral("oturum"); break;
    }
}

void VeriServisi::hesapBildir()
{
    HesapBilgisi b;
    if (depo_) {
        try {
            b = HesapDeposu(*depo_, nullptr).bilgi();
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Hesap bilgisi okunamadı:" << h.what();
        }
    }
    b.bagli = kimlik_.has_value() && !b.kullanici.isEmpty();
    b.kimlikBekleniyor = beklenenKimlik_.has_value();
    sirTuruEkle(b);
    emit hesapDegisti(b);
}

void VeriServisi::hesapYukle(quint64 nesil)
{
    if (!depo_) {
        emit hesapDegisti(HesapBilgisi{});
        return;
    }
    const bool bekleniyordu = std::exchange(beklenenKimlik_, std::nullopt).has_value();
    try {
        auto [bilgi, kimlik] = HesapDeposu(*depo_, sirlar()).yukle();
        // Hesap değişimi denetimi açılışta da yapılır: bağlanma yazımı ile hesap değişimi arasında kesilen bir
        // oturum başka hesabın verisini bu hesaba eşitleyemez.
        if (kimlik) {
            const QString onceki = depo_->durum(esitleme_durum::HESAP).value_or(kimlik->kullaniciKimligi);
            // Başka hesabın gönderilmemiş notu burada sormadan kaldırılmaz: bağlı değil sayılır, yeniden bağlanınca sorulur.
            const bool sorulmali = onceki != kimlik->kullaniciKimligi && motor_->silinecekNotlar().sayi > 0;
            if (sorulmali || !kimlikAyarla(kimlik->sunucu, kimlik->token, kimlik->kullaniciKimligi, nesil)) {
                bilgi.bagli = false;
                bilgi.kimlikOkunamadi = true;
            }
        }
        if (bilgi.kimlikBekleniyor) {
            beklenenKimlik_ = nesil;
            QTimer::singleShot(KIMLIK_YOKLAMA_MS, this, [this, nesil] {
                if (beklenenKimlik_ == nesil && kapanisSiniri_.load() == 0)
                    hesapYukle(nesil);
            });
        }
        sirTuruEkle(bilgi);
        emit hesapDegisti(bilgi);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Hesap okunamadı:" << h.what();
        emit hesapDegisti(HesapBilgisi{});
    }
    if (bekleniyordu && !beklenenKimlik_)
        esitle(QStringLiteral("kimlik-belli"));   // açılış eşitlemesi beklemişti; kimlik verilmediyse ilk çekme beklenmez
}

struct VeriServisi::BekleyenKayit {
    kelam::Kimlik kimlik;
    qint64 onayZamani = 0;
    OkuyucuAnahtari::Cift anahtar;
    quint64 nesil = 0;
    int sorulanNot = 0;   // soruda gösterilen sayı
};

KayitSonucu VeriServisi::kaydiTamamla(const BekleyenKayit& b)
{
    KayitSonucu s;
    s.ileti = BaglanMetinleri::KAYDEDILEMEDI;
    try {
        // Önce saklama: yazılamıyorsa eski hesabın bağlantısına ve sırlarına dokunulmaz.
        motor_->degisimeHazirla(b.kimlik.kullaniciKimligi);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Eski hesabın kayıtları saklanamadı; hesap değiştirilmedi:" << h.what();
        s.ileti = HesapDegisimiMetinleri::SAKLANAMADI;
        return s;
    }
    const auto geriKoy = qScopeGuard([&] {   // hesap değişmediyse saklananlar depoda durur (değiştiyse yapacak iş yok)
        try {
            motor_->saklananlariGeriKoy();
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << h.what();   // sonraki açılışta yeniden denenir
        }
    });
    try {
        HesapDeposu hesap(*depo_, sirlar());
        bool silindi = false;
        if (!hesap.kaydet(b.kimlik, b.onayZamani, b.anahtar,
                          [&] { silindi = motor_->hesabaBaglanildi(b.kimlik.kullaniciKimligi); }))
            return s;
        if (silindi)
            hesapVerisiSilindi();
        if (!kimlikAyarla(b.kimlik.sunucu, b.kimlik.token, b.kimlik.kullaniciKimligi, b.nesil))
            return s;
        s.hesap = hesap.bilgi();
        s.hesap.bagli = true;
        sirTuruEkle(s.hesap);
        s.tur = KayitSonucu::Tur::Tamam;
        s.ileti.clear();
        qCInfo(lcVeri) << "Sunucuya bağlanıldı.";
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Bağlantı yazılamadı:" << h.what();
        if (SirDeposu* sir = sirlar())
            sir->sil(HesapDeposu::TOKEN);
    }
    return s;
}

KayitSonucu VeriServisi::hesapDegisimiSor(std::unique_ptr<BekleyenKayit> b, const SilinecekNotlar& notlar)
{
    KayitSonucu s;
    s.tur = KayitSonucu::Tur::HesapDegisimi;
    s.silinecekNot = notlar.sayi;
    s.kanitsiz = notlar.kanitsiz;
    b->sorulanNot = notlar.sayi;
    bekleyenKayit_ = std::move(b);
    qCInfo(lcVeri) << "Kod başka bir hesabın; eski hesabın sunucuda olduğu bilinmeyen notları var, soruluyor.";
    return s;
}

void VeriServisi::hesapDegisiminiYanitla(bool degistir)
{
    std::unique_ptr<BekleyenKayit> b = std::move(bekleyenKayit_);
    if (!degistir)
        return;
    KayitSonucu s;
    s.ileti = BaglanMetinleri::KAYDEDILEMEDI;   // soru açıkken veri servisi yeniden başlamış: bağlantı bellekte kalmadı
    if (b && depo_) {
        try {
            // Soru açıkken not eklendiyse yanıt eski sayıya verilmiştir: yeniden sorulur.
            const SilinecekNotlar simdi = motor_->silinecekNotlar();
            if (simdi.sayi > b->sorulanNot) {
                s = hesapDegisimiSor(std::move(b), simdi);
            } else {
                s = kaydiTamamla(*b);
            }
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Saklanacak notlar sayılamadı; hesap değiştirilmedi:" << h.what();
        }
    }
    emit kayitBitti(s);
    if (s.tur == KayitSonucu::Tur::Tamam)
        emit hesapDegisti(s.hesap);
}

void VeriServisi::kayitOl(const QUrl& sunucu, const QString& kod, qint64 onayZamani, quint64 nesil)
{
    KayitSonucu s;
    if (!depo_) {
        s.ileti = BaglanMetinleri::DEPO_YOK;
        emit kayitBitti(s);
        return;
    }
    if (sunucu.isEmpty()) {
        s.ileti = BaglanMetinleri::BAGLANTI_DOSYASI_YOK;
        emit kayitBitti(s);
        return;
    }
    bekleyenKayit_.reset();
    QString oncekiHesap;
    SilinecekNotlar silinecek;   // bu slot bitene dek değişemez: yerel yazımlar da bu iş parçacığında
    try {
        oncekiHesap = depo_->durum(esitleme_durum::HESAP).value_or(QString());
        silinecek = motor_->silinecekNotlar();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Hesap durumu okunamadı; kod gönderilmedi:" << h.what();
        s.ileti = BaglanMetinleri::HAZIRLANAMADI;
        emit kayitBitti(s);
        return;
    }
    try {
        // Her bağlanma kendi anahtar çiftiyle (Android HesapDeposu.newReaderKeyPair): önceki bağlantının özel
        // anahtarıyla bu bağlantıya mühürlenen veri açılamaz; yönetici yeni parmak izini onaylar.
        const OkuyucuAnahtari::Cift anahtar = OkuyucuAnahtari::uret();
        KayitIstegi istek;
        istek.kod = kod;
        istek.onayZamani = onayZamani;
        istek.okuyucuAnahtari = OkuyucuAnahtari::acikBase64(anahtar.acikNokta);
        istek.kurulumKimligi = kurulumKimligi();
        const kelam::Kimlik k = KayitIstemcisi(sunucu, KayitIstemcisi::ZAMAN_ASIMI_MS, [this] { return kapaniyor(); })
                             .kayitOl(istek);
        BekleyenKayit b{k, onayZamani, anahtar, nesil};
        if (!oncekiHesap.isEmpty() && oncekiHesap != k.kullaniciKimligi && silinecek.sayi > 0) {
            s = hesapDegisimiSor(std::make_unique<BekleyenKayit>(std::move(b)), silinecek);
        } else {
            s = kaydiTamamla(b);
        }
    } catch (const SunucuHatasi& h) {
        s.tur = KayitSonucu::Tur::Sunucu;
        s.durum = h.durum;
        s.kod = h.kod;
        s.ileti = h.ileti;
        qCInfo(lcVeri).noquote() << "Bağlanılamadı: sunucu" << h.durum << h.kod;
    } catch (const AgHatasi& h) {
        s.tur = KayitSonucu::Tur::Ag;
        qCInfo(lcVeri) << "Bağlanılamadı:" << h.what();
    } catch (const std::runtime_error& h) {   // anahtar üretimi
        qCWarning(lcVeri) << "Bağlanılamadı:" << h.what();
        s.ileti = BaglanMetinleri::KAYDEDILEMEDI;
    }
    emit kayitBitti(s);
    if (s.tur == KayitSonucu::Tur::Tamam)
        emit hesapDegisti(s.hesap);
}

void VeriServisi::cikis()
{
    sunumKapatmayiGonder();   // token silinince bu cihaz artık gönderemez
    kimlikSil();   // kimlik ve yerel onay; imleç, giden ve hesap kaydı (esitleme.hesap) kalır
    if (depo_) {
        try {
            HesapDeposu(*depo_, sirlar()).cikis();
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Çıkış yazılamadı:" << h.what();
        }
    }
    qCInfo(lcVeri) << "Çıkış yapıldı; veri yerinde.";
    hesapBildir();
}

// ---- Sunum izni (Okur Sunum tasarımı §3) ----

void VeriServisi::sunumAc(const QString& hesap, const QString& ad, bool yalnizAd)
{
    namespace M = SunumMetinleri;
    const QString temizAd = paylasimAdi(ad);   // sunucunun kuralı
    QString hata = M::YANIT_YOK;
    std::optional<QString> reddedilen;   // 401 alan token
    try {
        if (depo_ && kimlik_ && baglantiVar() && !kapaniyor()) {
            HesapDeposu h(*depo_, nullptr);
            const HesapBilgisi b = h.bilgi();
            const QString token = kimlik_->token;
            if (b.kullanici != hesap) {
                hata = M::ACILAMADI;
            } else if (b.sunumKapaniyor) {
                hata = M::BEKLIYOR;
            } else if (!motor_->durum().acik) {
                hata = M::ESITLEME_GEREKLI;
            } else if (temizAd.isEmpty()) {
                hata = M::AD_GEREKLI;
            } else {
                // Ad değiştirilirken izin zaten açıktır: belirsizlik yalnız açmada olur.
                const bool onceden = depo_->durum(HesapDeposu::SUNUM_BELIRSIZ).has_value();
                bool yanitsiz = false;   // istek ulaşmış, yalnız yanıtı kaybolmuş olabilir
                try {
                    PlanSunucusu* s = raporSunucusu();
                    if (yalnizAd)
                        h.yetenekUygula(s->gelenKutusu());
                    if (yalnizAd && !h.bilgi().sunumAcik) {
                        hata = M::BASKA_CIHAZDA_KAPANDI;
                    } else {
                        if (!yalnizAd)
                            h.sunumBelirsizYaz(true);
                        const QJsonObject yanit = s->sunumIzni(true, temizAd);
                        yanitsiz = !yanit.value(QStringLiteral("sunumIzni")).toBool();
                        if (!yanitsiz) {
                            h.sunumAcildi(yanit.value(QStringLiteral("ad")).toString());
                            hata.clear();
                        }
                    }
                } catch (const SunucuHatasi& e) {
                    qCInfo(lcVeri).noquote() << "Sunum izni açılamadı: sunucu" << e.durum << e.kod;
                    yanitsiz = e.durum < 400 || e.durum >= 500;
                    if (!yanitsiz) {
                        hata = e.kod == u"sync_consent_required" ? M::ESITLEME_GEREKLI
                               : e.kod == u"bad_name"            ? M::AD_GEREKLI
                                                                 : M::ACILAMADI;
                        if (!yalnizAd && !onceden)   // önceki istek yine de açmış olabilir
                            h.sunumBelirsizYaz(false);
                    }
                    if (e.durum == 401)
                        reddedilen = token;
                } catch (const AgHatasi& e) {
                    qCInfo(lcVeri) << "Sunum izni açılamadı:" << e.what();
                    yanitsiz = true;
                }
                if (yanitsiz) {
                    depo_->durumSil(plan_durum::SON_DENEME);   // sıradaki eşitleme gelen kutusunu beklemeden sorar
                    if (!yalnizAd && sunumAcilmis())
                        hata.clear();
                }
            }
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Sunum izni yazılamadı:" << h.what();
        hata = M::KAYDEDILEMEDI;
    }
    if (reddedilen) {
        sonucIsle(DonguSonucu::KimlikReddedildi, *reddedilen);
        esitlemeDurumunuGonder();
    }
    hesapBildir();
    emit sunumSonucu(hata.isEmpty(), hata);
}

bool VeriServisi::sunumAcilmis()
{
    // Yalnız "açık" yazılır. "Kapalı" kesin değildir (açma isteği hâlâ yolda olabilir): belirsizlik kalır, sıradaki
    // eşitlemenin gelen kutusu bitirir. O ve buradaki istekler bu iş parçacığında tek tek gider: açmadan önce sorulmuş bir
    // gelen kutusunun yanıtı açmadan sonra yazılamaz.
    try {
        const QDeadlineTimer son(SUNUM_SORMA_MS);
        const std::unique_ptr<PlanSunucusu> s =
            planFabrikasi_ ? planFabrikasi_(kimlik_->sunucu, kimlik_->token)
                           : std::make_unique<HttpPlanSunucusu>(kimlik_->sunucu, kimlik_->token, SUNUM_SORMA_MS,
                                                                [this, son] { return kapaniyor() || son.hasExpired(); });
        const QJsonObject gelen = s->gelenKutusu();
        if (!gelen.value(QStringLiteral("sunumIzni")).toBool())
            return false;
        HesapDeposu(*depo_, nullptr).yetenekUygula(gelen);
        return true;
    } catch (const SunucuHatasi& e) {
        qCInfo(lcVeri).noquote() << "Sunum izninin açıldığı sorulamadı: sunucu" << e.durum << e.kod;
    } catch (const AgHatasi& e) {
        qCInfo(lcVeri) << "Sunum izninin açıldığı sorulamadı:" << e.what();
    }
    return false;
}

void VeriServisi::sunumKapat(const QString& hesap)
{
    bool yazildi = false;
    if (depo_ && !hesap.isEmpty()) {
        try {
            HesapDeposu(*depo_, nullptr).sunumKapatmaIste(hesap);
            yazildi = true;
        } catch (const DepoHatasi& h) {
            qCWarning(lcVeri) << "Sunum izninin kapatılması yazılamadı:" << h.what();
        }
        hesapBildir();
    }
    // Yazılamadıysa istek yine gider; ulaşmazsa okura söylenir (bekleyen yok, izin açık).
    const bool dogrudan = !yazildi && kimlik_ && kimlik_->hesap == hesap;
    if (!sunumKapatmayiGonder(dogrudan) && !yazildi)
        emit sunumSonucu(false, SunumMetinleri::KAYDEDILEMEDI);
    emit sunumKapatmaAlindi();
}

bool VeriServisi::sunumKapatmayiGonder(bool istendi)
{
    if (!depo_ || !kimlik_ || kapaniyor() || !baglantiVar())
        return false;
    const QString token = kimlik_->token;
    try {
        HesapDeposu h(*depo_, nullptr);
        const HesapBilgisi b = h.bilgi();
        if (!b.sunumKapaniyor && !istendi)
            return false;
        const QJsonValue izin = raporSunucusu()->sunumIzni(false, {}).value(QStringLiteral("sunumIzni"));
        if (!izin.isBool() || izin.toBool()) {
            qCInfo(lcVeri) << "Sunum izni kapatılamadı: beklenmeyen yanıt.";
            return false;
        }
        h.sunumKapandi(b.kullanici);
    } catch (const SunucuHatasi& e) {
        // Her hatada (404: sunucu eski sürüme dönmüş) bekler, sıradaki eşitleme isteğinde yinelenir.
        qCInfo(lcVeri).noquote() << "Sunum izni kapatılamadı: sunucu" << e.durum << e.kod;
        if (e.durum == 401) {
            sonucIsle(DonguSonucu::KimlikReddedildi, token);
            esitlemeDurumunuGonder();
        }
        return false;
    } catch (const AgHatasi& e) {
        qCInfo(lcVeri) << "Sunum izni kapatılamadı:" << e.what();
        return false;
    } catch (const DepoHatasi& e) {
        qCWarning(lcVeri) << "Sunum izninin kapandığı yazılamadı:" << e.what();
        return false;
    }
    hesapBildir();
    return true;
}

// ---- Okuma planları (okuma araçları Task 9) ----

PlanSunucusu* VeriServisi::planSunucusu()
{
    if (!kimlik_)
        return nullptr;
    if (!planSunucusu_) {
        if (planFabrikasi_)
            planSunucusu_ = planFabrikasi_(kimlik_->sunucu, kimlik_->token);
        else
            // Eşitlemeden farklı olarak kapanış BAŞLAYINCA (sürenin dolmasını beklemeden) kesilir: çıkıştaki son
            // eşitleme döngüsünün süresi plan isteğine harcanmaz.
            planSunucusu_ = std::make_unique<HttpPlanSunucusu>(kimlik_->sunucu, kimlik_->token, ISTEK_ZAMAN_ASIMI_MS,
                                                               [this] { return kapanisSiniri_.load() != 0; });
    }
    return planSunucusu_.get();
}

void VeriServisi::planlariYenile(bool ekran)
{
    // Kapanış başladıysa sorulmaz: çıkıştaki son eşitleme döngüsünün süresi yalnız eşitlemeye kalır. Bağlantı ya da
    // yönetici noktası yoksa sessizce sorulmaz (anahtar zincirine ve son denemeye dokunulmaz): içe aktarılınca ilk
    // fırsatta sorulur.
    if (!depo_ || kapanisSiniri_.load() != 0 || !kimlik_ || anahtarReddedildi_ || !baglantiVar())
        return;
    const QByteArray yonetici = yoneticiNoktasi();
    if (yonetici.isEmpty())
        return;
    const qint64 simdi = saat_ ? saat_() : duvarSaati();
    const qint64 aralik = ekran ? PLAN_EKRAN_ARALIGI_MS : PLAN_ARALIGI_MS;
    PlanSonucu sonuc = PlanSonucu::Tekrar;
    bool profilDegisti = false;
    const QString token = kimlik_->token;
    try {
        const QString kullanici = depo_->durum(HesapDeposu::KULLANICI).value_or(QString());
        if (kullanici.isEmpty())
            return;
        if (const std::optional<QString> son = depo_->durum(plan_durum::SON_DENEME)) {
            bool tamam = false;
            const qint64 sonDeneme = son->toLongLong(&tamam);
            // Saat geri gittiyse (simdi < son) beklenmez: yoksa planlar saat yetişene dek sorulmazdı.
            if (tamam && simdi >= sonDeneme && simdi - sonDeneme < aralik)
                return;
        }
        SirDeposu* sir = sirlar();
        std::optional<QByteArray> ozel = sir ? sir->oku(HesapDeposu::OZEL_ANAHTAR) : std::nullopt;
        // Özel anahtarın bu kopyası her yolda (istisna dahil) sıfırlanarak bırakılır. Elden gelen bu kadar: QByteArray
        // paylaşımlı (copy-on-write) olduğundan başka kopyalar (sır deposunun içi gibi) bellekte kalabilir.
        const auto silgec = qScopeGuard([&ozel] {
            if (ozel && !ozel->isEmpty())
                ozel->fill('\0');
        });
        if (!ozel || ozel->isEmpty()) {
            const SirHatasi hata = sir ? sir->sonHata() : SirHatasi::Yok;
            if (hata == SirHatasi::Reddedildi) {
                // Okur anahtar zincirini reddetti: bu kimlikte yeniden sorulmaz (parola penceresi her 5 dk'da bir
                // açılmasın); kimlik değişince ya da uygulama yeniden açılınca yeniden denenir. Yanıt gelmediyse sonraki
                // istek süren okumaya katılır (AnahtarZinciriDeposu), yeni pencere açılmaz.
                anahtarReddedildi_ = true;
                qCInfo(lcVeri) << "Anahtar zinciri okuyucu anahtarını vermedi; bu bağlantıda planlar sorulmayacak.";
            } else {
                qCDebug(lcVeri) << "Okuyucu özel anahtarı yok; planlar sorulmadı.";
            }
            return;
        }
        depo_->durumYaz(plan_durum::SON_DENEME, QString::number(simdi));
        if (!bolumUzunlugu_)
            bolumUzunlugu_ = kulliyatBolumUzunlugu(ortakKulliyat());
        PlanSunucusu* s = planSunucusu();
        PlanAlici alici(*depo_, yonetici, bolumUzunlugu_);
        sonuc = alici.yenile(*s, kullanici, *ozel, simdi);
        qCDebug(lcVeri) << "Plan yenileme:" << int(sonuc);
        if (sonuc != PlanSonucu::KimlikReddedildi)
            ormanBaslangiciniUygula(alici.gelenKutusu());
        // Aynı gelen kutusundaki Takip'in imzalı profili (yöneticinin verdiği ad; Android applyProfile).
        if (sonuc != PlanSonucu::KimlikReddedildi && !alici.gelenKutusu().isEmpty()) {
            try {
                HesapDeposu hesap(*depo_, nullptr);
                profilDegisti = hesap.yetenekUygula(alici.gelenKutusu());
                profilDegisti = hesap.profilUygula(alici.gelenKutusu(), yonetici, *ozel) || profilDegisti;
            } catch (const DepoHatasi& h) {
                qCWarning(lcVeri) << "Takip'in profili yazılamadı:" << h.what();
            }
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Planlar yenilenemedi:" << h.what();
        return;
    }
    if (profilDegisti)
        hesapBildir();
    switch (sonuc) {
    case PlanSonucu::Tamam:
        planVerisiniGonder();
        ormanGunleriniKaydet();
        emit planlarDegisti();   // Android REASON_PLANS_CHANGED: Takip yeni planın durumunu beklemeden görsün
        break;
    case PlanSonucu::Eksik:
        planVerisiniGonder();
        break;
    case PlanSonucu::KimlikReddedildi:
        sonucIsle(DonguSonucu::KimlikReddedildi, token);
        esitlemeDurumunuGonder();
        break;
    case PlanSonucu::Degismedi:
        ormanGunleriniKaydet();   // liste yeniden onaylandı: bekleyen geçmiş günler
        break;
    case PlanSonucu::ListeYok:
    case PlanSonucu::Eski:
    case PlanSonucu::Tekrar:
        break;
    }
}

void VeriServisi::planVerisiniGonder()
{
    if (!depo_)
        return;
    try {
        emit planVerisi(planVerisiKur(*depo_));
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Plan verisi kurulamadı:" << h.what();
    }
}

// ---- Orman günleri (masaüstü Orman Task 11) ----

bool VeriServisi::ormanHazir() const
{
    Q_ASSERT_X(QThread::currentThread() == thread(), "VeriServisi::ormanHazir", "yalnız veri iş parçacığında");
    return depo_ && motor_ && kimlik_ && motor_->durum().acik && motor_->ilkCekmeBitti();
}

void VeriServisi::ormanHazirBildir()
{
    bool hazir = false;
    try {
        hazir = ormanHazir();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
        return;
    }
    if (hazir != ormanHazir_) {
        ormanHazir_ = hazir;
        emit ormanHazirDegisti(hazir);
    }
}

QList<PlanGunHali> VeriServisi::planHalleri(const QList<OkumaPlani>& planlar, const QDate& gun, QList<QDate>* tarihler)
{
    if (!kulliyat_)
        kulliyat_ = ortakKulliyat();
    QHash<QString, KitapDurumu> kitaplar;
    QHash<QString, SayfaBilgisi> sayfalar;
    for (const OkumaPlani& p : planlar) {
        if (const std::optional<Kayit> k = depo_->kayit(QStringLiteral("kitap"), p.kitap))
            kitaplar.insert(p.kitap, KitapDurumu::belgeden(p.kitap, k->doc, k->silindi));
        auto s = sayfaOnbellegi_.constFind(p.kitap);
        if (s == sayfaOnbellegi_.cend()) {
            std::optional<SayfaBilgisi> b = kulliyatSayfaBilgisi(kulliyat_, p.kitap);
            if (b) {
                // Gün durumu yalnız ulaşılabilir günlere (sonSayfaBasi) ve bölüm uzunluklarına bağlı; basılı sayfa
                // numaraları ve başlıklar ekranındır: onlar için bölüm yüklenmesin.
                b->basiliNo = {};
                b->bolumBasligi = {};
            }
            s = sayfaOnbellegi_.insert(p.kitap, std::move(b));
        }
        if (*s)
            sayfalar.insert(p.kitap, **s);
        if (tarihler)
            for (const PlanGunu& g : p.gunler)
                *tarihler << g.tarih;
    }
    return planGunHalleri(planlar, kitaplar, sayfalar, gun);
}

void VeriServisi::ormanGunleriniKaydet()
{
    gunKaydi(saat_ ? saat_() : duvarSaati());
}

void VeriServisi::devirKaydi(qint64 an)
{
    gunKaydi(an);
}

void VeriServisi::gunKaydi(qint64 simdi)
{
    if (!depo_ || !yazimaIzinVar("orman günü"))
        return;
    bool yazildi = false;
    try {
        if (!ormanHazir())
            return;
        const QList<OkumaPlani> planlar = PlanAlici::planlar(*depo_);
        if (planlar.isEmpty())
            return;
        const QDate gun = okumaGunu(QDateTime::fromMSecsSinceEpoch(simdi));
        QList<QDate> tarihler;
        const QList<PlanGunHali> haller = planHalleri(planlar, gun, &tarihler);
        const GunKaydiSonucu sonuc =
            gunuKaydet(haller, tarihler, ormanGunleriOku(*depo_),
                       depo_->kayit(orman_ns::PLAN_GUNU_OZETI, gun.toString(Qt::ISODate)), gun, simdi,
                       ormanSiniriOku(*depo_, simdi));
        if (sonuc.yazilacaklar.isEmpty())
            return;
        const bool tamam = depo_->islem([&] {
            for (const Kayit& k : sonuc.yazilacaklar)
                depo_->yerelYaz(k.ns, k.key, *k.doc, hlc_->damga());
            yazildi = true;
        });
        if (!tamam) {
            qCWarning(lcVeri) << "Orman günleri yazılamadı.";
            return;
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Orman günleri kaydedilemedi:" << h.what();
        return;
    }
    try {
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Orman günleri yazıldı, HLC (hlc.son) saklanamadı:" << h.what();
    }
    gidenBildir();
    if (yazildi)
        planVerisiniGonder();   // gün özeti ve orman günleri (Orman ekranı)
}

void VeriServisi::ormanBaslangiciniUygula(const QJsonObject& gelen)
{
    try {
        const QDate bugun = okumaGunu(QDateTime::fromMSecsSinceEpoch(saat_ ? saat_() : duvarSaati()));
        const QDate baslangic = yeniOrmanBaslangici(*depo_, gelen, bugun);
        if (!baslangic.isValid() || !yazimaIzinVar("orman başlangıcı"))
            return;
        if (!depo_->islem([&] { kelam::ormanBaslangiciUygula(*depo_, *hlc_, baslangic); })) {
            qCWarning(lcVeri) << "Ağaçların başlangıç günü yazılamadı; sonraki yanıtla yeniden denenecek.";
            return;
        }
        qCInfo(lcVeri) << "Ağaçlar yeniden başladı:" << baslangic;
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Ağaçların başlangıç günü uygulanamadı:" << h.what();
        return;
    }
    try {
        hlcSakla();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Ağaçların başlangıcı yazıldı, HLC (hlc.son) saklanamadı:" << h.what();
    }
    gidenBildir();
    planVerisiniGonder();
}

// ---- Takip'e rapor (masaüstü Orman Task 13) ----

PlanSunucusu* VeriServisi::raporSunucusu()
{
    if (!kimlik_)
        return nullptr;
    if (!raporSunucusu_) {
        if (planFabrikasi_)
            raporSunucusu_ = planFabrikasi_(kimlik_->sunucu, kimlik_->token);
        else
            // Plan alımından farklı olarak kapanış süresi DOLUNCA kesilir: kapanış raporu o süre içinde gidebilir.
            raporSunucusu_ = std::make_unique<HttpPlanSunucusu>(kimlik_->sunucu, kimlik_->token, ISTEK_ZAMAN_ASIMI_MS,
                                                                [this] { return kapaniyor(); });
    }
    return raporSunucusu_.get();
}

QList<std::pair<QString, QString>> VeriServisi::kutuphane()
{
    if (!kulliyat_)
        kulliyat_ = ortakKulliyat();
    QList<std::pair<QString, QString>> sonuc;
    if (!kulliyat_)
        return sonuc;
    try {
        for (const KitapBilgisi& k : kulliyat_->kitaplar())
            sonuc.append({k.kimlik, k.baslik});
    } catch (const std::exception& h) {
        qCWarning(lcVeri) << "Rapor için kitap adları okunamadı:" << h.what();
    }
    return sonuc;
}

void VeriServisi::ormanRaporla(const RaporIstegi& istek)
{
    if (!depo_ || !kimlik_ || kapaniyor())
        return;
    if (istek.yalnizDurum && !istek.canli)
        return;
    // Rapordan önce gün kaydı (Android buildPayload: evaluate + record); hazır değilse hiçbir şey yazmaz. Yalnız
    // durumda (canlı durumun 2 dakikalık tiki, okuma durumu değişimi) rapor yok: gün kaydı da yok.
    if (!istek.yalnizDurum)
        ormanGunleriniKaydet();
    if (!baglantiVar())
        return;   // bağlantı dosyası yok: gün kaydı yerelde kaldı, Takip'e bir şey gitmez (her tikte sessiz)
    const qint64 simdi = saat_ ? saat_() : duvarSaati();
    const QString token = kimlik_->token;
    RaporTuru tur = RaporTuru::Yok;
    QJsonObject rapor;
    QString ozet;
    std::optional<QString> kutuMetni;
    QString kullanici;
    bool hazir = false;
    try {
        kullanici = depo_->durum(HesapDeposu::KULLANICI).value_or(QString());
        hazir = ormanHazir();
        if (istek.yalnizDurum) {
            tur = RaporTuru::Durum;
        } else if (!hazir || kullanici.isEmpty()) {
            // Spec §6 "Ön koşul": orman bilinmiyorken rapor yok; canlı durum yine gider.
            tur = istek.canli ? RaporTuru::Durum : RaporTuru::Yok;
        } else {
            const QList<OkumaPlani> planlar = PlanAlici::planlar(*depo_);
            const QDate gun = okumaGunu(QDateTime::fromMSecsSinceEpoch(simdi));
            const QList<std::pair<QString, QString>> kitaplar = kutuphane();
            RaporGirdisi girdi = raporGirdisiKur(*depo_, planHalleri(planlar, gun, nullptr), gun, kitaplar,
                                                 istek.canliPaylasim, simdi, surum());
            girdi.notPaylasimi = istek.notPaylasimi;
            if (kayitIzinleri_ && HesapDeposu(*depo_, nullptr).bilgi().yetenek.contains(kayitYetenegi(KayitTuru::Sure)))
                girdi.surePaylasimi = kayitIzinleri_->acik(kullanici, KayitTuru::Sure);
            if (istek.notPaylasimi) {
                QHash<QString, QString> adlar;
                for (const auto& [kimlik, baslik] : kitaplar)
                    adlar.insert(kimlik, baslik);
                const QJsonArray notlar = paylasilanNotlar(*depo_, adlar);
                const SozlukOzeti sozluk = SozlukOzeti::kur(*depo_);
                const QList<KelimeNotuPaylasim> kelime =
                    paylasilacakKelimeNotlari(sozluk, not_kutusu::NOTES_SHARED_MAX);
                kutuMetni = notKutusuMetni(notlar, kelime, paylasilacakFavoriler(sozluk),
                                           not_kutusu::NOTES_SHARED_BYTES);
                girdi.notSayisi = int(notlar.size() + kelime.size());
            }
            girdi.neden = istek.neden;
            girdi.gonderim = simdi;
            rapor = raporVerisi(girdi);
            // Özet mühürlü kutudan değil düz metinden (kutu her mühürlemede farklı).
            ozet = raporOzeti(rapor, kutuMetni.value_or(QString()));
            std::optional<qint64> sonTam;
            if (const std::optional<QString> z = depo_->durum(rapor_durum::SON_TAM)) {
                bool tamam = false;
                const qint64 ms = z->toLongLong(&tamam);
                if (tamam)
                    sonTam = ms;
            }
            tur = raporTuru(ozet, depo_->durum(rapor_durum::SON_OZET), sonTam, simdi, istek.neden,
                            istek.canli.has_value());
        }
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Rapor kurulamadı:" << h.what();
        return;
    }
    const bool kayitGider = hazir && !istek.yalnizDurum && !kullanici.isEmpty();
    if (tur == RaporTuru::Yok) {
        if (kayitGider)
            kayitGonder(istek.okunuyor, false);
        return;
    }
    std::optional<QString> notesBox;
    if (tur == RaporTuru::Tam && kutuMetni) {
        const QByteArray yonetici = yoneticiNoktasi();
        if (yonetici.isEmpty())
            return;   // yönetici anahtarı yok ("bağlantı yok" gibi): boş noktayla mühür denenmez, kutusuz rapor gitmez
        notesBox = notKutusuMuhurle(yonetici, kullanici, *kutuMetni);
        if (!notesBox) {
            // Kutusuz rapor sunucudaki not kutusunu silerdi: bu sefer hiç gönderilmez.
            qCWarning(lcVeri) << "Not kutusu mühürlenemedi; rapor gönderilmedi.";
            return;
        }
    }
    PlanSunucusu* s = raporSunucusu();
    try {
        const QJsonObject yanit = tur == RaporTuru::Tam ? s->rapor(rapor, istek.canli, notesBox) : s->durum(*istek.canli);
        yetenekYaz(yanit);
        ormanBaslangiciniUygula(yanit);
    } catch (const SunucuHatasi& h) {
        if (h.durum == 401) {
            sonucIsle(DonguSonucu::KimlikReddedildi, token);
            esitlemeDurumunuGonder();
        } else {
            qCInfo(lcVeri).noquote() << "Takip raporu gönderilemedi: sunucu" << h.durum << h.kod;
        }
        return;
    } catch (const AgHatasi& h) {
        qCInfo(lcVeri) << "Takip raporu gönderilemedi:" << h.what();
        return;
    }
    if (kayitGider)
        kayitGonder(istek.okunuyor, false);
    if (tur != RaporTuru::Tam)
        return;
    HataKaydi::iz(Iz::BildirimBitti);
    try {
        depo_->islem([&] {
            depo_->durumYaz(rapor_durum::SON_TAM, QString::number(simdi));
            depo_->durumYaz(rapor_durum::SON_OZET, ozet);
        });
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Rapor durumu yazılamadı:" << h.what();
    }
    qCDebug(lcVeri).noquote() << "Takip raporu gönderildi (" + istek.neden + ").";
}

void VeriServisi::yetenekYaz(const QJsonObject& gelen)
{
    try {
        if (HesapDeposu(*depo_, nullptr).yetenekUygula(gelen))
            hesapBildir();
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Sunucunun aldığı kayıtlar yazılamadı:" << h.what();
    }
}

void VeriServisi::kayitSilmeleriniYap()
{
    if (depo_ && kimlik_ && !kapaniyor() && baglantiVar())
        kayitGonder(false, true);
}

void VeriServisi::kayitGonder(bool okunuyor, bool yalnizSil)
{
    if (!kayitGonder_ || !kimlik_)
        return;
    try {
        const HesapBilgisi b = HesapDeposu(*depo_, nullptr).bilgi();
        if (!b.kullanici.isEmpty() && !b.yetenek.isEmpty())
            kayitGonder_({kimlik_->sunucu, kimlik_->token, b.kullanici, yoneticiNoktasi(), b.yetenek, okunuyor, yalnizSil});
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << "Kayıtlar göndericiye verilemedi:" << h.what();
    }
}

void VeriServisi::esitlemeDurumunuGonder()
{
    if (!motor_)
        return;
    try {
        EsitlemeDurumu d = motor_->durum();
        d.acik = d.acik && kimlik_.has_value();
        kitapKimliginiYenile(d.acik);
        d.calisiyor = calisiyor_;
        emit esitlemeDurumuDegisti(d);
    } catch (const DepoHatasi& h) {
        qCWarning(lcVeri) << h.what();
    }
    ormanHazirBildir();
}

} // namespace kelam
