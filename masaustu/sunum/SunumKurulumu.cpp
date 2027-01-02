#include "sunum/SunumKurulumu.h"

#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/sozluk/SozlukIstemci.h"
#include "sunum/SunumOrtami.h"

#include <QCoreApplication>
#include <QFile>
#include <QFuture>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QtConcurrentRun>

#include <optional>
#include <utility>

namespace kelam {
namespace {

QString duzelt(QString metin)
{
    static const QRegularExpression bosluk(QStringLiteral("[\\s\\x{200B}\\x{2060}\\x{FEFF}]+"));
    return metin.remove(bosluk);
}

const QString DOSYA_HATASI =
    QStringLiteral("Dosyadaki sunum anahtarı geçersiz. Sorumlundan yeni dosya iste ya da anahtarı buraya yapıştır.");

// Bağlantı dosyasındaki sunum anahtarı: alan yoksa nullopt, metin değilse boş. Dosyanın geri kalanına bakılmaz.
std::optional<QString> dosyadakiAnahtar(const QUrl& dosya)
{
    QFile f(dosya.toLocalFile());
    if (f.fileName().isEmpty() || !f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonValue alan = QJsonDocument::fromJson(f.read(baglantiDosyasi::AZAMI_BOYUT)).object().value(u"sunum_anahtari");
    return alan.isUndefined() ? std::nullopt : std::optional(alan.toString());
}

} // namespace

// Yalnız havuz_ iş parçacığında kullanılır.
struct SunumKurulumu::Depo {
    SirFabrikasi fabrika;
    std::unique_ptr<SirDeposu> sirlar;
    SirDeposu& ac()
    {
        if (!sirlar)
            sirlar = fabrika();
        return *sirlar;
    }
};

SunumKurulumu* SunumKurulumu::ornek()
{
    static QPointer<SunumKurulumu> tek;
    if (!tek) {
        Q_ASSERT(QCoreApplication::instance());
        tek = new SunumKurulumu(&sunum::sirDeposu, QCoreApplication::instance());
    }
    return tek;
}

SunumKurulumu* SunumKurulumu::create(QQmlEngine*, QJSEngine*)
{
    SunumKurulumu* k = ornek();
    QJSEngine::setObjectOwnership(k, QJSEngine::CppOwnership);
    return k;
}

SunumKurulumu::SunumKurulumu(SirFabrikasi sirlar, QObject* ebeveyn)
    : QObject(ebeveyn), depo_(std::make_shared<Depo>(Depo{std::move(sirlar), nullptr}))
{
    havuz_.setMaxThreadCount(1);
    baglantiyaBak();
    connect(VeriVekili::ornek(), &VeriVekili::baglantiDegisti, this, &SunumKurulumu::baglantiyaBak);
}

SunumKurulumu::~SunumKurulumu()
{
    havuz_.waitForDone();
}

void SunumKurulumu::baglantiyaBak()
{
    const bool var = VeriServisi::baglantiVar() && !SozlukIstemci::varsayilanAdres().isEmpty();
    if (std::exchange(baglantiVar_, var) != var)
        emit degisti();
}

QString SunumKurulumu::baglantiIceAktar(const QUrl& dosya)
{
    if (mesgul_)
        return QStringLiteral("Sunum anahtarı kaydediliyor. Bitince yeniden dene.");
    const std::optional<QString> yeni = dosyadakiAnahtar(dosya);
    const Anahtar onceki = anahtar_;
    if (yeni) {
        // Bağlantı değişirken eldeki eski anahtar kullanılmaz: ne yeni sunucuya gider (SunumOrtami, mesgul) ne de ilk
        // kurulumu bitirir (zincirde önceki kurulumdan kalmış olabilir).
        if (!hazir())
            anahtar_ = Anahtar::Yok;
        mesgul_ = true;
    }
    const QString hata = VeriVekili::ornek()->baglantiIceAktar(dosya);
    if (yeni)
        mesgul_ = false;
    if (!hata.isEmpty()) {
        anahtar_ = onceki;
        return hata;
    }
    if (yeni && anahtarGecerli(*yeni)) {
        sakla(*yeni);
        return {};
    }
    if (yeni) {
        hata_ = DOSYA_HATASI;
        emit degisti();
    } else if (hata_ == DOSYA_HATASI) {   // önceki dosyanın uyarısı
        hatayiSil();
    }
    emit anahtarGerekli();
    return {};
}

void SunumKurulumu::anahtariOku()
{
    struct Sonuc {
        bool var = false, okunamadi = false;
    };
    hata_.clear();
    anahtar_ = Anahtar::Bilinmiyor;
    emit degisti();
    QtConcurrent::run(&havuz_, [depo = depo_] {
        SirDeposu& s = depo->ac();
        s.reddiUnut();
        const auto deger = s.oku(ANAHTAR_ADI);
        const bool var = deger && anahtarGecerli(QString::fromUtf8(*deger));
        return Sonuc{var, !deger && s.sonHata() != SirHatasi::Yok};
    }).then(this, [this](Sonuc s) {
        if (anahtar_ != Anahtar::Bilinmiyor)
            return;   // bu arada yeni anahtar yazıldı
        anahtar_ = s.var ? Anahtar::Var : Anahtar::Yok;
        if (s.okunamadi)
            hata_ = QStringLiteral("Kayıtlı anahtar okunamadı: bilgisayarın anahtar zinciri izin vermedi ya da yanıt "
                                   "vermedi. Yeniden dene ya da anahtarı yeniden yaz.");
        emit degisti();
    });
}

bool SunumKurulumu::anahtarGecerli(const QString& metin)
{
    static const QRegularExpression bicim(QStringLiteral("\\A(?:[A-Za-z0-9_-]{43}=?|[0-9a-fA-F]{64})\\z"));
    return bicim.match(duzelt(metin)).hasMatch();
}

void SunumKurulumu::anahtarKaydet(const QString& metin)
{
    if (!mesgul_ && anahtarGecerli(metin))
        sakla(metin);
}

void SunumKurulumu::sakla(const QString& anahtar)
{
    struct Sonuc {
        bool yazildi = false, oturum = false;
    };
    mesgul_ = true;
    hata_.clear();
    emit degisti();
    QtConcurrent::run(&havuz_, [depo = depo_, deger = duzelt(anahtar).toUtf8()] {
        SirDeposu& s = depo->ac();
        const bool yazildi = s.yaz(ANAHTAR_ADI, deger);
        return Sonuc{yazildi, s.tur() == SirTuru::Oturum};
    }).then(this, [this](Sonuc s) {
        mesgul_ = false;
        if (s.yazildi)
            anahtar_ = Anahtar::Var;
        else
            hata_ = QStringLiteral("Anahtar bu bilgisayarda saklanamadı. Yeniden dene.");
        emit degisti();
        if (s.yazildi)
            emit anahtarKaydedildi(s.oturum);
        else
            emit anahtarGerekli();
    });
}

void SunumKurulumu::anahtariAl(QObject* alici, std::function<void(const QString&)> ver)
{
    QtConcurrent::run(&havuz_, [depo = depo_] { return depo->ac().oku(ANAHTAR_ADI); })
        .then(alici, [ver = std::move(ver)](const std::optional<QByteArray>& deger) {
            if (deger && anahtarGecerli(QString::fromUtf8(*deger)))
                ver(QString::fromUtf8(*deger));
        });
}

void SunumKurulumu::hatayiSil()
{
    if (hata_.isEmpty())
        return;
    hata_.clear();
    emit degisti();
}

} // namespace kelam
