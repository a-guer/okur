#include "arayuz/AramaModeli.h"

#include "arayuz/KitapVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kitaplarim/KartMetni.h"

#include <QCoreApplication>
#include <QFuture>
#include <QLocale>
#include <QThreadPool>
#include <QtConcurrent>

#include <algorithm>
#include <limits>

namespace kelam {

std::shared_ptr<AramaDizini> ortakAramaDizini()
{
    static const auto d = [] {
        const auto d = std::make_shared<AramaDizini>(*ortakKulliyat(), Kaynaklar::onbellekDizini());
        // "Tümü" bu cihazda rafta açılan eklenen kitapları da tarar (aranacakEkKitaplar; liste eklenme azalan);
        // çevirisi süren PDF'in inmiş bölümleri de (bekleyen bölümün metni yok).
        KitapVekili* kitaplar = KitapVekili::ornek();
        const auto ver = [kitaplar, dizin = d.get()] {
            dizin->ekKitaplarAyarla(aranacakEkKitaplar(kitaplar->ogeler()));
        };
        QObject::connect(kitaplar, &KitapVekili::ogelerDegisti, d.get(), ver);
        // Paket yerinde değişti (büyüyen PDF'in yeni bölümü, yeniden inen paket): kitap yeniden okunur.
        QObject::connect(kitaplar, &KitapVekili::paketBuyudu, d.get(), [dizin = d.get()](const QString& kimlik) {
            dizin->ekKitapYenile(kimlik);
        });
        QObject::connect(kitaplar, &KitapVekili::kitapGuncellendi, d.get(), [dizin = d.get()](const QString& kimlik) {
            dizin->ekKitapYenile(kimlik);
        });
        ver();
        return d;
    }();
    return d;
}

QList<KitapBilgisi> aranacakEkKitaplar(const QList<KitaplarimOgesi>& ogeler)
{
    QList<KitapBilgisi> l;
    for (const KitaplarimOgesi& o : ogeler)
        if (kitapAcilir(o))
            l << kitaplarimBilgisi(o.kayit);
    return l;
}

namespace {

QString sayi(int n)
{
    static const QLocale tr(QLocale::Turkish, QLocale::Turkey);
    return tr.toString(n);
}

AramaKapsami::Tur turDizgiden(const QString& k, bool* gecerli)
{
    *gecerli = true;
    if (k == QLatin1String("tumu"))
        return AramaKapsami::Tumu;
    if (k == QLatin1String("risale"))
        return AramaKapsami::Risale;
    if (k == QLatin1String("kitap"))
        return AramaKapsami::Kitap;
    *gecerli = false;
    return AramaKapsami::Tumu;
}

} // namespace

AramaModeli::AramaModeli(QObject* ebeveyn) : AramaModeli(ortakAramaDizini(), ebeveyn) {}

AramaModeli::AramaModeli(std::shared_ptr<AramaDizini> dizin, QObject* ebeveyn)
    : QAbstractListModel(ebeveyn), dizin_(std::move(dizin)), havuz_(new QThreadPool(this)),
      sonNesil_(std::make_shared<std::atomic<quint64>>(0))
{
    havuz_->setObjectName(QStringLiteral("kelam-arama"));
    havuz_->setMaxThreadCount(1);   // en yeni istek sıraya girer; öncekiler iptal bayrağıyla hızla biter
    yazmaSaati_.setSingleShot(true);
    yazmaSaati_.setInterval(200);
    connect(&yazmaSaati_, &QTimer::timeout, this, &AramaModeli::baslat);
    connect(dizin_.get(), &AramaDizini::ilerledi, this, [this](int bitti, int toplam) {
        dizinIlerlemesi_ = toplam > 0 ? bitti * 100 / toplam : -1;
        if (hazirBekleniyor_)
            emit sonuclarDegisti();
    });
    connect(dizin_.get(), &AramaDizini::hazirlandi, this, [this] {
        emit hazirDegisti();
        if (hazirBekleniyor_) {
            hazirBekleniyor_ = false;
            baslat();
        } else if (aranmis_ && tur_ == AramaKapsami::Kitap && dizin_->hazir()) {
            baslat();   // panel (taban kapsamın sayıları) artık doldurulabilir
        }
    });
    // Eklenen kitap geldi ya da silindi: "Tümü" sonuçları ve paneli tazelenir.
    connect(dizin_.get(), &AramaDizini::ekKitaplarHazir, this, [this] {
        if ((aranmis_ || suren_ > 0) && taban_ == AramaKapsami::Tumu)
            baslat();
    });
    if (QCoreApplication::instance())
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this] {
            sonNesil_->store(std::numeric_limits<quint64>::max());
            havuz_->clear();
            havuz_->waitForDone();
        });
    dizin_->hazirla();
}

AramaModeli::~AramaModeli()
{
    sonNesil_->store(std::numeric_limits<quint64>::max());   // süren arama bölüm arasında bırakır
    havuz_->clear();
    havuz_->waitForDone();
}

void AramaModeli::classBegin()
{
    kuruluyor_ = true;
}

void AramaModeli::componentComplete()
{
    kuruluyor_ = false;
    if (!sorgu_.trimmed().isEmpty())
        istekle(true);
}

int AramaModeli::rowCount(const QModelIndex& ust) const
{
    return ust.isValid() ? 0 : int(sonuclar_.size());
}

QVariant AramaModeli::data(const QModelIndex& indis, int rol) const
{
    if (!indis.isValid() || indis.row() < 0 || indis.row() >= sonuclar_.size())
        return {};
    const AramaSonucu& s = sonuclar_.at(indis.row());
    switch (rol) {
    case KitapBasligiRol: return basliklar_.value(s.kitap);
    case YerRol: return s.yer;
    case OnceRol: return s.once;
    case EslesmeRol: return s.eslesme;
    case SonraRol: return s.sonra;
    case KimlikRol: return s.kitap;
    case BolumRol: return s.bolum;
    case HamRol: return s.ham;
    case UzunlukRol: return s.uzunluk;
    default: return {};
    }
}

QHash<int, QByteArray> AramaModeli::roleNames() const
{
    return {
        {KitapBasligiRol, "kitapBasligi"}, {YerRol, "yer"}, {OnceRol, "once"}, {EslesmeRol, "eslesme"},
        {SonraRol, "sonra"}, {KimlikRol, "kimlik"}, {BolumRol, "bolum"}, {HamRol, "ham"},
        {UzunlukRol, "uzunluk"},
    };
}

void AramaModeli::ac(int satir)
{
    if (satir < 0 || satir >= sonuclar_.size())
        return;
    const AramaSonucu& s = sonuclar_.at(satir);
    emit konumaGit(s.kitap, s.bolum, s.ham, s.uzunluk);
}

void AramaModeli::simdiAra()
{
    istekle(true);
}

bool AramaModeli::bosta() const
{
    return !yazmaSaati_.isActive() && suren_ == 0 && !hazirBekleniyor_;
}

void AramaModeli::sorguAyarla(const QString& s)
{
    if (s == sorgu_)
        return;
    sorgu_ = s;
    emit sorguDegisti();
    istekle(false);
}

QString AramaModeli::kapsam() const
{
    switch (tur_) {
    case AramaKapsami::Risale: return QStringLiteral("risale");
    case AramaKapsami::Kitap: return QStringLiteral("kitap");
    case AramaKapsami::Tumu: break;
    }
    return QStringLiteral("tumu");
}

void AramaModeli::kapsamAyarla(const QString& k)
{
    bool gecerli = false;
    const AramaKapsami::Tur t = turDizgiden(k, &gecerli);
    if (!gecerli || t == tur_)
        return;
    tur_ = t;
    if (t != AramaKapsami::Kitap)
        taban_ = t;
    emit kapsamDegisti();
    istekle(true);
}

void AramaModeli::kitapAyarla(const QString& k)
{
    if (k == kitap_)
        return;
    kitap_ = k;
    emit kapsamDegisti();
    if (tur_ == AramaKapsami::Kitap)
        istekle(true);
}

void AramaModeli::sapkasizAyarla(bool s)
{
    if (s == sapkasiz_)
        return;
    sapkasiz_ = s;
    emit sapkasizDegisti();
    istekle(true);
}

bool AramaModeli::hazir() const
{
    return dizin_->hazir();
}

QString AramaModeli::ozet() const
{
    if (hazirBekleniyor_) {
        if (!dizin_->hata().isEmpty())
            return QStringLiteral("Arama dizini kurulamadı");
        return dizinIlerlemesi_ >= 0 ? QStringLiteral("Dizin hazırlanıyor… %%1").arg(dizinIlerlemesi_)
                                     : QStringLiteral("Dizin hazırlanıyor…");
    }
    if (!aranmis_)
        return {};
    if (toplam_ == 0)
        return QStringLiteral("Sonuç bulunamadı");
    QString s = QStringLiteral("%1 kitapta %2 sonuç").arg(sayi(kitapSayisi_), sayi(toplam_));
    if (toplam_ > SINIR)
        s += QStringLiteral(" · ilk %1").arg(SINIR);
    return s;
}

AramaKapsami AramaModeli::etkinKapsam() const
{
    return {tur_, tur_ == AramaKapsami::Kitap ? kitap_ : QString()};
}

AramaKapsami AramaModeli::tabanKapsam() const
{
    return {taban_, {}};
}

void AramaModeli::mesgulAyarla(bool m)
{
    if (m == mesgul_)
        return;
    mesgul_ = m;
    emit mesgulDegisti();
}

void AramaModeli::istekle(bool hemen)
{
    if (kuruluyor_)
        return;
    if (hemen) {
        yazmaSaati_.stop();
        baslat();
    } else {
        yazmaSaati_.start();
    }
}

// İş parçacığında: arama + (kapsam kitapsa) taban kapsamın sayıları + başlıklar.
AramaModeli::Yanit AramaModeli::hesapla(const AramaDizini& dizin, const Istek& istek,
                                        const std::function<bool()>& iptal)
{
    Yanit y;
    QHash<QString, int> sayilar, panel;
    y.sonuclar = dizin.ara(istek.sorgu, istek.kapsam, istek.sapkasiz, SINIR, &sayilar, iptal);
    if (istek.kapsam.tur == AramaKapsami::Kitap && dizin.hazir())
        dizin.ara(istek.sorgu, istek.panelKapsami, istek.sapkasiz, 0, &panel, iptal);
    else
        panel = sayilar;
    for (int n : std::as_const(sayilar))
        y.toplam += n;
    y.kitapSayisi = int(sayilar.size());
    QList<std::pair<int, QString>> sirali;   // (arama sırası, kimlik) — Karar 9a, sonuçlarla aynı sıra
    for (auto it = panel.cbegin(); it != panel.cend(); ++it)
        sirali.append({dizin.kitapSirasi(it.key()), it.key()});
    std::sort(sirali.begin(), sirali.end());
    for (const auto& [sira, kimlik] : sirali) {
        const QString ad = dizin.kitapBasligi(kimlik);
        y.basliklar.insert(kimlik, ad);
        y.panel.append(QVariantMap{{QStringLiteral("ad"), ad}, {QStringLiteral("sayi"), panel.value(kimlik)},
                                   {QStringLiteral("kimlik"), kimlik}});
    }
    for (const AramaSonucu& s : std::as_const(y.sonuclar))
        if (!y.basliklar.contains(s.kitap))
            y.basliklar.insert(s.kitap, dizin.kitapBasligi(s.kitap));
    return y;
}

void AramaModeli::baslat()
{
    ++nesil_;
    sonNesil_->store(nesil_);   // süren eski iş bölüm arasında bırakır
    const QString s = sorgu_.trimmed();
    if (s.isEmpty()) {
        hazirBekleniyor_ = false;
        Yanit bos;
        yanitiUygula(std::move(bos), Istek{});
        aranmis_ = false;
        emit sonuclarDegisti();
        return;
    }
    const Istek istek{s, etkinKapsam(), tabanKapsam(), sapkasiz_};
    if (istek.kapsam.tur != AramaKapsami::Kitap && !dizin_->hazir()) {
        hazirBekleniyor_ = true;   // hazirlandi gelince koşar
        mesgulAyarla(dizin_->hata().isEmpty());
        emit sonuclarDegisti();
        return;
    }
    hazirBekleniyor_ = false;
    mesgulAyarla(true);
    ++suren_;
    const quint64 benim = nesil_;
    const auto son = sonNesil_;
    const auto dizin = dizin_;
    QtConcurrent::run(havuz_, [dizin, istek, son, benim] {
        return hesapla(*dizin, istek, [son, benim] { return son->load() != benim; });
    }).then(this, [this, benim, istek](Yanit y) {
        --suren_;
        if (benim != nesil_)
            return;   // daha yeni bir istek var: bu sonuç atılır
        yanitiUygula(std::move(y), istek);
    });
}

void AramaModeli::sonuclariYerlestir(QList<AramaSonucu> yeni, QHash<QString, QString> basliklar)
{
    // Ortak baş ve son yerinde kalır; aradaki fark çıkar/girer.
    qsizetype bas = 0, son = 0;
    const qsizetype enAz = std::min(sonuclar_.size(), yeni.size());
    while (bas < enAz && sonuclar_.at(bas) == yeni.at(bas))
        ++bas;
    while (son < enAz - bas && sonuclar_.at(sonuclar_.size() - 1 - son) == yeni.at(yeni.size() - 1 - son))
        ++son;
    if (const qsizetype n = sonuclar_.size() - bas - son; n > 0) {
        beginRemoveRows({}, int(bas), int(bas + n - 1));
        sonuclar_.remove(bas, n);
        endRemoveRows();
    }
    const bool adDegisti = basliklar != basliklar_;
    basliklar_ = std::move(basliklar);
    if (const qsizetype n = yeni.size() - bas - son; n > 0) {
        beginInsertRows({}, int(bas), int(bas + n - 1));
        sonuclar_ = std::move(yeni);
        endInsertRows();
    }
    if (adDegisti && !sonuclar_.isEmpty())
        emit dataChanged(index(0), index(int(sonuclar_.size()) - 1), {KitapBasligiRol});
}

void AramaModeli::yanitiUygula(Yanit y, const Istek& istek)
{
    if (aranmis_ && istek == gosterilen_) {
        sonuclariYerlestir(std::move(y.sonuclar), std::move(y.basliklar));
    } else {
        beginResetModel();
        sonuclar_ = std::move(y.sonuclar);
        basliklar_ = std::move(y.basliklar);
        endResetModel();
    }
    gosterilen_ = istek;
    kitaplar_ = std::move(y.panel);
    toplam_ = y.toplam;
    kitapSayisi_ = y.kitapSayisi;
    aranmis_ = true;
    mesgulAyarla(false);
    emit sonuclarDegisti();
}

} // namespace kelam
