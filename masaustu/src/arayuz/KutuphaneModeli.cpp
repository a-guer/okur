#include "arayuz/KutuphaneModeli.h"

#include "arayuz/KitapVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kitaplarim/KartMetni.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/konum/Konum.h"

#include <QDateTime>
#include <QImageReader>
#include <QLocale>
#include <QLoggingCategory>
#include <QSet>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <climits>
#include <utility>
#include <cmath>

Q_LOGGING_CATEGORY(lcKutuphane, "kelam.kutuphane")

namespace kelam {

namespace {

const QLocale& turkce()
{
    static const QLocale l(QLocale::Turkish, QLocale::Turkey);
    return l;
}

QString dilim(int saat)
{
    if (saat >= 5 && saat < 12)
        return QStringLiteral("sabah");
    if (saat >= 12 && saat < 17)
        return QStringLiteral("öğleden sonra");
    if (saat >= 17 && saat < 21)
        return QStringLiteral("akşam");
    return QStringLiteral("gece");
}

} // namespace

QString goreceZaman(qint64 ms, qint64 simdi)
{
    const qint64 fark = simdi - ms;
    if (fark < 60'000 && fark > -60'000)
        return QStringLiteral("az önce");
    if (fark > 0 && fark < 3'600'000)
        return QStringLiteral("%1 dk önce").arg(fark / 60'000);
    const QDateTime zaman = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate bugun = QDateTime::fromMSecsSinceEpoch(simdi).date();
    const qint64 gun = zaman.date().daysTo(bugun);
    if (gun == 0)
        return QStringLiteral("bugün ") + dilim(zaman.time().hour());
    if (gun == 1)
        return QStringLiteral("dün ") + dilim(zaman.time().hour());
    return turkce().toString(zaman.date(), zaman.date().year() == bugun.year() ? QStringLiteral("d MMM")
                                                                               : QStringLiteral("d MMM yyyy"));
}

QString durumMetni(const KitapDurumu& d)
{
    // Eşitlemeden bozuk sayı (NaN, sonsuz) gelebilir: 0 sayılır (int dönüşümü tanımsız olurdu).
    const double ilerleme = std::isfinite(d.ilerleme) ? d.ilerleme : 0.0;
    if (ilerleme >= 0.99)
        return QStringLiteral("Bitti");
    if (d.sonOkuma <= 0 && ilerleme <= 0)
        return QStringLiteral("Başlanmadı");
    const int yuzde = std::clamp(int(std::floor(ilerleme * 100 + 1e-9)), 1, 98);
    return QStringLiteral("%%1 okundu").arg(yuzde);
}

KaldigiYer kaldigiYer(const Kulliyat& kulliyat, const KitapBilgisi& kitap, const KitapDurumu& durum)
{
    KaldigiYer y;
    const QList<BolumBilgisi> bolumler = kulliyat.bolumler(kitap);
    y.bolumSayisi = int(bolumler.size());
    if (bolumler.isEmpty())
        return y;
    for (const BolumBilgisi& b : bolumler)
        for (int no : b.sayfaNolari)
            if (!y.sonBasiliNo || no > *y.sonBasiliNo)
                y.sonBasiliNo = no;
    const konum::Baslangic bas = konum::geriYukle(durum.konumJson, durum.ilerleme, y.bolumSayisi);
    y.bolum = std::clamp(bas.bolum, 0, y.bolumSayisi - 1);
    y.bolumBasligi = bolumler[y.bolum].baslik;
    if (y.sonBasiliNo) {
        const Bolum bolum = kulliyat.bolum(kitap, y.bolum);
        const int ham = konum::coz(bolum.metin, bas.konumJson).value_or(0);
        const int sayfa = konum::sayfaSirasi(bolum, ham);
        if (sayfa >= 0 && sayfa < bolum.sayfalar.size())
            y.basiliNo = bolum.sayfalar[sayfa].no;
    }
    if (!y.basiliNo)
        y.sonBasiliNo.reset();   // ikisi birlikte: "Sayfa N / M" ya da "Bölüm N / M"
    return y;
}

std::shared_ptr<const Kulliyat> ortakKulliyat()
{
    static const auto kulliyat = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku(), Kaynaklar::kitaplarimKoku());
    return kulliyat;
}

KitapBilgisi kitaplarimBilgisi(const KitaplarimKaydi& k)
{
    const QString kok = Kaynaklar::kitaplarimKoku();
    const auto [baslik, yazar] = kitaplarimKunyesi(kok, k.kimlik, k.baslik, k.yazar);   // S20: kaydınki, boşsa paketinki
    return kitaplarimBilgisi(kok, k.kimlik, baslik, yazar);
}

// ---- KutuphaneSatirlari ----

// Satırlar (rafSirasi, raftakiSira) anahtarıyla sıralıdır (başlık −1). Yeniden kurulurken eski ve yeni liste bu
// anahtarla birleştirilir: yalnız biten satır çıkarılır, yeni satır eklenir, içeriği (kitapların ogeler_ indisleri)
// ya da kitaplarından birinin durumu değişen satır dataChanged alır. Sıfırlama yalnız istenince (süzgeç, yükleme).
class KutuphaneSatirlari : public QAbstractListModel {
    Q_OBJECT

public:
    enum Rol { TurRol = Qt::UserRole + 1, BaslikRol, EtiketRol, KitaplarRol, IlkRol };

    explicit KutuphaneSatirlari(KutuphaneModeli* model) : QAbstractListModel(model), m_(model) {}

    int rowCount(const QModelIndex& ust = {}) const override { return ust.isValid() ? 0 : int(satirlar_.size()); }

    QVariant data(const QModelIndex& indis, int rol) const override
    {
        if (!indis.isValid() || indis.row() >= satirlar_.size())
            return {};
        const Satir& s = satirlar_.at(indis.row());
        switch (rol) {
        case TurRol:
            return s.raftakiSira < 0 ? QStringLiteral("raf") : QStringLiteral("kitaplar");
        case BaslikRol:
            return s.baslik;
        case EtiketRol:
            return s.raftakiSira < 0 ? turkce().toUpper(s.baslik) : QString();
        case IlkRol:
            return s.ogeler.isEmpty() ? -1 : s.ogeler.first();
        case KitaplarRol: {
            QVariantList l;
            for (int oge : s.ogeler)
                l.append(m_->ogeHaritasi(oge));
            return l;
        }
        }
        return {};
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return {{TurRol, "tur"}, {BaslikRol, "baslik"}, {EtiketRol, "etiket"}, {KitaplarRol, "kitaplar"},
                {IlkRol, "ilk"}};
    }

    // degisen: durumu değişen kitaplar (ogeler_ indisi); onları içeren satırlar dataChanged alır.
    void kur(bool sifirla, const QSet<int>& degisen = {})
    {
        const QList<Satir> yeni = hesapla();
        if (sifirla) {
            beginResetModel();
            satirlar_ = yeni;
            endResetModel();
            dizinKur();
            return;
        }
        qsizetype i = 0, j = 0;
        while (i < satirlar_.size() || j < yeni.size()) {
            if (j == yeni.size() || (i < satirlar_.size() && satirlar_.at(i).anahtar() < yeni.at(j).anahtar())) {
                beginRemoveRows({}, int(i), int(i));
                satirlar_.removeAt(i);
                endRemoveRows();
            } else if (i == satirlar_.size() || yeni.at(j).anahtar() < satirlar_.at(i).anahtar()) {
                beginInsertRows({}, int(i), int(i));
                satirlar_.insert(i, yeni.at(j));
                endInsertRows();
                ++i;
                ++j;
            } else {
                bool farkli = satirlar_.at(i).ogeler != yeni.at(j).ogeler;
                for (int oge : yeni.at(j).ogeler)
                    farkli = farkli || degisen.contains(oge);
                satirlar_[i] = yeni.at(j);
                if (farkli)
                    emit dataChanged(index(int(i)), index(int(i)), {KitaplarRol, IlkRol});
                ++i;
                ++j;
            }
        }
        dizinKur();
    }

    int kitapSatiri(int ogeIndisi) const { return kitapSatiri_.value(ogeIndisi, -1); }

private:
    struct Satir {
        int rafSirasi = 0;
        int raftakiSira = -1;   // −1: raf başlığı
        QString baslik;          // raf adı
        QList<int> ogeler;       // ogeler_ indisleri
        std::pair<int, int> anahtar() const { return {rafSirasi, raftakiSira}; }
    };

    QList<Satir> hesapla() const
    {
        QList<Satir> l;
        const QList<int>& gorunen = m_->gorunen_;
        const int sutun = std::max(1, m_->sutun_);
        for (qsizetype i = 0; i < gorunen.size();) {
            const auto& ilk = m_->ogeler_.at(gorunen.at(i));
            l.append({ilk.rafSirasi, -1, ilk.raf, {}});
            qsizetype son = i;
            while (son < gorunen.size() && m_->ogeler_.at(gorunen.at(son)).rafSirasi == ilk.rafSirasi)
                ++son;
            int sira = 0;
            for (qsizetype b = i; b < son; b += sutun)
                l.append({ilk.rafSirasi, sira++, ilk.raf, gorunen.mid(b, std::min<qsizetype>(sutun, son - b))});
            i = son;
        }
        // Gruptan rafı en sonda (düz modelde yok).
        const QList<int>& grup = m_->grupSira_;
        if (m_->grupGorunur() && !grup.isEmpty()) {
            l.append({INT_MAX, -1, KitapMetinleri::GRUP_RAF_BASLIGI, {}});
            int sira = 0;
            for (qsizetype b = 0; b < grup.size(); b += sutun)
                l.append({INT_MAX, sira++, KitapMetinleri::GRUP_RAF_BASLIGI, grup.mid(b, sutun)});
        }
        return l;
    }

    void dizinKur()
    {
        kitapSatiri_.clear();
        for (int i = 0; i < satirlar_.size(); ++i)
            for (int oge : satirlar_.at(i).ogeler)
                kitapSatiri_.insert(oge, i);
    }

    KutuphaneModeli* m_;
    QList<Satir> satirlar_;
    QHash<int, int> kitapSatiri_;   // ogeler_ indisi → satır
};

// ---- KutuphaneModeli ----

KutuphaneModeli::KutuphaneModeli(QObject* ebeveyn) : KutuphaneModeli(ortakKulliyat(), VeriVekili::ornek(), ebeveyn)
{
    KitapVekili* kitaplar = KitapVekili::ornek();
    connect(kitaplar, &KitapVekili::ogelerDegisti, this, [this, kitaplar] { kitaplarimAyarla(kitaplar->ogeler()); });
    kitaplarimAyarla(kitaplar->ogeler());
    const auto grup = [this, kitaplar] {
        ekleniyorAyarla(kitaplar->gruptanEklenenler());
        grupAyarla(kitaplar->grupOgeleri());
    };
    connect(kitaplar, &KitapVekili::grupKitaplariDegisti, this, grup);
    grup();
}

KutuphaneModeli::KutuphaneModeli(std::shared_ptr<const Kulliyat> kulliyat, VeriVekili* vekil, QObject* ebeveyn)
    : QAbstractListModel(ebeveyn), kulliyat_(std::move(kulliyat)), vekil_(vekil),
      saat_([] { return QDateTime::currentMSecsSinceEpoch(); }), satirlar_(new KutuphaneSatirlari(this))
{
    zamanSaati_.setInterval(60'000);
    connect(&zamanSaati_, &QTimer::timeout, this, &KutuphaneModeli::devamMetniniYaz);

    if (vekil_) {
        durumlar_ = vekil_->kitapDurumlari();
        connect(vekil_, &VeriVekili::kitapDurumlariYenilendi, this,
                [this] { durumlariAyarla(vekil_->kitapDurumlari()); });
        connect(vekil_, &VeriVekili::kitapDurumuDegisti, this, [this](const QString& kimlik) {
            const QHash<QString, KitapDurumu> h = vekil_->kitapDurumlari();
            if (const auto it = h.constFind(kimlik); it != h.cend())
                durumGuncelle(*it);
        });
    }

    // Raflar ve kapak yolları iş parçacığında (books.json, Risale book.json'ları, covers/ listesi).
    QtConcurrent::run([k = kulliyat_] {
        Yuklenen y;
        try {
            int sira = 0, rafSirasi = 0;
            for (const Raf& r : k->raflar()) {
                for (const KitapBilgisi& b : r.kitaplar) {
                    // Okunamayan kapak (ör. adı .jpeg olan WebP, eklentisi yoksa) renkli bloğa düşer; yalnız başlık
                    // okunur.
                    const QString yol = k->kapakYolu(b);
                    const bool okunur = !yol.isEmpty() && QImageReader(yol).canRead();
                    Oge o;
                    o.kitap = b;
                    o.raf = r.baslik;
                    o.kapak = okunur ? QUrl::fromLocalFile(yol) : QUrl();
                    o.sira = sira++;
                    o.rafSirasi = rafSirasi;
                    y.ogeler.append(o);
                }
                ++rafSirasi;
            }
        } catch (const KulliyatHatasi& h) {
            y.ogeler.clear();
            y.hata = QString::fromStdString(h.what());
        }
        return y;
    }).then(this, [this](const Yuklenen& y) { yuklemeBitti(y); });
}

KutuphaneModeli::~KutuphaneModeli() = default;

void KutuphaneModeli::yuklemeBitti(const Yuklenen& y)
{
    if (!y.hata.isEmpty())
        qCWarning(lcKutuphane).noquote() << "Külliyat okunamadı:" << y.hata;
    beginResetModel();
    ogeler_ = y.ogeler;
    kulliyatSayisi_ = int(ogeler_.size());
    ogeSirasi_.clear();
    for (int i = 0; i < ogeler_.size(); ++i)
        ogeSirasi_.insert(ogeler_.at(i).kitap.kimlik, i);
    eklenenleriYerlestir();
    grupOgesi_.clear();
    grupSira_.clear();
    gruplariYerlestir();
    gorunen_ = suzulmus();
    hata_ = y.hata;
    yuklendi_ = true;
    endResetModel();
    satirlar_->kur(true);
    devamiGuncelle();
    emit yuklendiDegisti();
}

int KutuphaneModeli::rowCount(const QModelIndex& ust) const
{
    return ust.isValid() ? 0 : int(gorunen_.size());
}

QVariant KutuphaneModeli::data(const QModelIndex& indis, int rol) const
{
    if (!indis.isValid() || indis.row() >= gorunen_.size())
        return {};
    return ogeVerisi(gorunen_.at(indis.row()), rol);
}

QVariant KutuphaneModeli::ogeVerisi(int ogeIndisi, int rol) const
{
    const Oge& o = ogeler_.at(ogeIndisi);
    if (o.gruptan) {   // henüz kitaplığımda değil: okuma durumu yok
        switch (rol) {
        case DurumMetniRol:
            return QString();
        case IlerlemeRol:
            return 0.0;
        case GruptanRol:
            return true;
        case PaylasanRol:
            return o.paylasan;
        case EkleniyorRol:
            return ekleniyor_.contains(o.kitap.kimlik);
        default:
            break;
        }
    }
    switch (rol) {
    case KimlikRol:
        return o.kitap.kimlik;
    case BaslikRol:
        return o.kitap.baslik;
    case YazarRol:
        return o.kitap.yazar;
    case KapakRol:
        return o.kapak;
    case RafRol:
        return o.raf;
    case DurumMetniRol:
        return durumMetni(durumu(o.kitap.kimlik));
    case IlerlemeRol: {
        const double i = durumu(o.kitap.kimlik).ilerleme;
        return std::isfinite(i) ? i : 0.0;
    }
    case SiraRol:
        return o.sira;
    case BicimRol:
        return o.bicim;
    case HazirlikRol:
        return o.hazirlik;
    case HazirlikHatasiRol:
        return o.hazirlikHatasi;
    case HazirlikAciklamasiRol:
        return o.hazirlikAciklamasi;
    case AcilabilirRol:
        return o.acilabilir;
    case EklenenRol:
        return o.eklenen;
    case HataRol:
        return o.hata;
    case GruptanRol:
        return o.gruptan;
    case PaylasanRol:
        return o.paylasan;
    case EkleniyorRol:
        return false;
    case PaylasildiRol:
        return o.paylasildi;
    }
    return {};
}

QHash<int, QByteArray> KutuphaneModeli::roleNames() const
{
    return {{KimlikRol, "kimlik"},         {BaslikRol, "baslik"},     {YazarRol, "yazar"},
            {KapakRol, "kapak"},           {RafRol, "raf"},           {DurumMetniRol, "durumMetni"},
            {IlerlemeRol, "ilerleme"},     {SiraRol, "sira"},         {BicimRol, "bicim"},
            {HazirlikRol, "hazirlik"},     {AcilabilirRol, "acilabilir"}, {EklenenRol, "eklenen"},
            {HataRol, "hata"},             {GruptanRol, "gruptan"},   {PaylasanRol, "paylasan"},
            {EkleniyorRol, "ekleniyor"},   {PaylasildiRol, "paylasildi"}, {HazirlikHatasiRol, "hazirlikHatasi"},
            {HazirlikAciklamasiRol, "hazirlikAciklamasi"}};
}

QVariantMap KutuphaneModeli::ogeHaritasi(int ogeIndisi) const
{
    QVariantMap m;
    const QHash<int, QByteArray> adlar = roleNames();
    for (auto it = adlar.cbegin(); it != adlar.cend(); ++it)
        m.insert(QString::fromLatin1(it.value()), ogeVerisi(ogeIndisi, it.key()));
    return m;
}

QAbstractItemModel* KutuphaneModeli::satirlar() const
{
    return satirlar_;
}

void KutuphaneModeli::suzgecAyarla(const QString& suzgec)
{
    if (suzgec == suzgec_)
        return;
    if (suzgec != u"tumu" && suzgec != u"okunuyor" && suzgec != u"bitenler") {
        qCWarning(lcKutuphane) << "Bilinmeyen süzgeç:" << suzgec;
        return;
    }
    suzgec_ = suzgec;
    yenidenKur();
    emit degisti();
}

void KutuphaneModeli::sutunAyarla(int sutun)
{
    sutun = std::max(1, sutun);
    if (sutun == sutun_)
        return;
    emit satirlarDegisecek();
    sutun_ = sutun;
    satirlar_->kur(false);
    emit satirlarDegisti();
    emit sutunDegisti();
}

KitapDurumu KutuphaneModeli::durumu(const QString& kimlik) const
{
    if (const auto it = durumlar_.constFind(kimlik); it != durumlar_.cend())
        return *it;
    KitapDurumu d;
    d.kimlik = kimlik;
    return d;
}

bool KutuphaneModeli::gorunur(const KitapDurumu& d) const
{
    // Eklenen kitabın rafta olması yalnız `kitaplarim` kaydındandır (satırı oradan kurulur): `kitap` kaydındaki rafta
    // ya da mezar, silinip yeniden eklenen kitabı gizlemez (denetim I-2; Android KutuphaneAdAlanlari ile aynı).
    return kitaplarimKimligi(d.kimlik) || (d.rafta && !d.silindi);
}

bool KutuphaneModeli::suzgectenGecer(const KitapDurumu& d) const
{
    if (!gorunur(d))
        return false;
    if (suzgec_ == u"okunuyor")
        return d.sonOkuma > 0 && d.ilerleme < 0.99;
    if (suzgec_ == u"bitenler")
        return d.ilerleme >= 0.99;
    return true;
}

QList<int> KutuphaneModeli::suzulmus() const
{
    QList<int> l;
    for (int i = 0; i < ogeler_.size(); ++i)
        if (ogeler_.at(i).canli && !ogeler_.at(i).gruptan && suzgectenGecer(durumu(ogeler_.at(i).kitap.kimlik)))
            l.append(i);
    std::sort(l.begin(), l.end(), [this](int a, int b) { return once(a, b); });
    return l;
}

bool KutuphaneModeli::once(int a, int b) const
{
    if (a < kulliyatSayisi_ || b < kulliyatSayisi_)
        return a < b;   // külliyat kendi sırasında, eklenenler ondan sonra
    const Oge& x = ogeler_.at(a);
    const Oge& y = ogeler_.at(b);
    if (x.eklenme != y.eklenme)
        return x.eklenme > y.eklenme;
    const int k = x.kitap.kimlik.compare(y.kitap.kimlik);
    return k != 0 ? k < 0 : a < b;
}

// ---- Kitaplarım ----

KutuphaneModeli::Oge KutuphaneModeli::eklenenOge(const KitaplarimOgesi& k) const
{
    namespace M = KitapMetinleri;
    Oge o;
    o.kitap = kitaplarimBilgisi(k.kayit);
    o.raf = M::RAF_BASLIGI;
    o.kapak = k.kapakYolu.isEmpty() ? QUrl() : QUrl::fromLocalFile(k.kapakYolu);
    o.rafSirasi = INT_MAX - 1;   // Gruptan (INT_MAX) ondan sonra
    o.bicim = bicimRozeti(k.kayit.kaynakBicimi);
    o.eklenen = true;
    o.paylasildi = k.kayit.paylasildi;
    o.eklenme = k.kayit.eklenme;
    o.acilabilir = false;
    // Düz kapağın rengi kimlikten (özetin ilk 7 hanesi): sıraya ve öteki kitaplara bağlı değil, her cihazda aynı.
    o.sira = k.kayit.kimlik.mid(2, 7).toInt(nullptr, 16);
    // Durum satırı, rengi ve açılabilirlik ortak kurallardan (KartMetni; Android ile aynı fikstür).
    o.hazirlik = kartMetni(k);
    o.hazirlikAciklamasi = kartAciklamasi(k);
    o.hazirlikHatasi = kartHatali(k);
    o.acilabilir = kitapAcilir(k);
    // Açılamayan karta basınca söylenen (boşsa "henüz hazır değil"): dönüştürülemeyen kitabın nedeni (Aşama 1'deki gibi
    // EPUB/TXT'de de), "Okur'u güncelle" ya da PDF'in kalıcı indirme hatası.
    if (!o.acilabilir) {
        if (k.kayit.durum == u"hata" && !k.kayit.yalnizBurada)
            o.hata = k.kayit.hata.isEmpty() ? M::DONUSTURULEMEDI : k.kayit.hata;
        else if (k.yerelDurum == u"guncelle")
            o.hata = M::GUNCELLE;
        else if (o.hazirlikHatasi)
            o.hata = o.hazirlik;
    }
    // İnmiş, açılış denetimi sürüyor: kart öteki kitaplar gibi görünür (ve "devam" adayıdır).
    o.denetleniyor = k.yerelDurum == u"denetleniyor"
                     && (k.kayit.yalnizBurada || k.kayit.durum == u"hazir" || indirilebilir(k.kayit));
    return o;
}

QSet<int> KutuphaneModeli::eklenenleriYerlestir()
{
    QSet<int> degisen, kalan;
    for (const KitaplarimOgesi& k : std::as_const(kitaplarim_)) {
        const Oge yeni = eklenenOge(k);
        const int i = ogeSirasi_.value(k.kayit.kimlik, -1);
        if (i >= 0 && ogeler_.at(i).eklenme == yeni.eklenme) {
            const Oge& eski = ogeler_.at(i);
            if (eski.kitap.baslik != yeni.kitap.baslik || eski.kitap.yazar != yeni.kitap.yazar || eski.kapak != yeni.kapak
                || eski.bicim != yeni.bicim || eski.hazirlik != yeni.hazirlik
                || eski.hazirlikAciklamasi != yeni.hazirlikAciklamasi
                || eski.hata != yeni.hata || eski.acilabilir != yeni.acilabilir
                || eski.hazirlikHatasi != yeni.hazirlikHatasi
                || eski.denetleniyor != yeni.denetleniyor || eski.paylasildi != yeni.paylasildi) {
                ogeler_[i] = yeni;
                degisen.insert(i);
            }
            kalan.insert(i);
            continue;
        }
        // Yeni kitap (ya da silinip yeniden eklenen: yeri değişir): yeni indis.
        ogeSirasi_.insert(k.kayit.kimlik, int(ogeler_.size()));
        kalan.insert(int(ogeler_.size()));
        ogeler_.append(yeni);
    }
    for (int i = kulliyatSayisi_; i < ogeler_.size(); ++i) {
        if (!ogeler_.at(i).canli || ogeler_.at(i).gruptan || kalan.contains(i))
            continue;
        ogeler_[i].canli = false;
        const QString& kimlik = ogeler_.at(i).kitap.kimlik;
        if (ogeSirasi_.value(kimlik, -1) == i)
            ogeSirasi_.remove(kimlik);
    }
    return degisen;
}

// ---- Gruptan ----

KutuphaneModeli::Oge KutuphaneModeli::grupOgesi(const GrupKitabi& k) const
{
    Oge o;
    o.kitap.kimlik = k.kimlik;
    o.kitap.baslik = k.baslik;
    o.kitap.yazar = k.yazar;
    o.raf = KitapMetinleri::GRUP_RAF_BASLIGI;
    o.kapak = k.kapakYolu.isEmpty() ? QUrl() : QUrl::fromLocalFile(k.kapakYolu);
    o.rafSirasi = INT_MAX;
    o.bicim = bicimRozeti(k.bicim);
    o.acilabilir = false;
    o.gruptan = true;
    o.paylasan = k.paylasanMetni;   // vekil doldurur (G31: metin tek yerde)
    o.sira = k.kimlik.mid(2, 7).toInt(nullptr, 16);   // düz kapağın rengi Kitaplarım'daki gibi kimlikten
    return o;
}

QSet<int> KutuphaneModeli::gruplariYerlestir()
{
    QSet<int> degisen, gorulen;
    QList<int> sira;
    for (const GrupKitabi& k : std::as_const(grup_)) {
        const Oge yeni = grupOgesi(k);
        int i = grupOgesi_.value(k.kimlik, -1);
        if (i < 0) {
            i = int(ogeler_.size());
            ogeler_.append(yeni);
            grupOgesi_.insert(k.kimlik, i);
        } else if (gorulen.contains(i)) {
            continue;   // yinelenen kimlik: ilki kalır
        } else if (!ogeler_.at(i).canli) {
            ogeler_[i] = yeni;   // listeye dönen kitap eski yerini alır (ogeler_ büyümez)
            degisen.insert(i);
        } else {
            const Oge& eski = ogeler_.at(i);
            if (eski.kitap.baslik != yeni.kitap.baslik || eski.kitap.yazar != yeni.kitap.yazar
                || eski.kapak != yeni.kapak || eski.bicim != yeni.bicim || eski.paylasan != yeni.paylasan) {
                ogeler_[i] = yeni;
                degisen.insert(i);
            }
        }
        gorulen.insert(i);
        sira.append(i);
    }
    for (int i : std::as_const(grupSira_))
        if (!gorulen.contains(i))
            ogeler_[i].canli = false;   // yeri boş kalır (indisler kimliktir); kimlik eşlemede kalır, dönerse kullanılır
    grupSira_ = sira;
    return degisen;
}

void KutuphaneModeli::grupAyarla(const QList<GrupKitabi>& kitaplar)
{
    grup_ = kitaplar;
    if (!yuklendi_)
        return;   // yuklemeBitti yerleştirir
    const QList<int> onceki = grupSira_;
    const QSet<int> degisen = gruplariYerlestir();
    const bool yapisal = onceki != grupSira_;
    if (!grupGorunur() || (!yapisal && degisen.isEmpty()))
        return;
    if (yapisal)
        emit satirlarDegisecek();
    satirlar_->kur(false, degisen);
    if (yapisal)
        emit satirlarDegisti();
}

void KutuphaneModeli::ekleniyorAyarla(const QSet<QString>& kimlikler)
{
    QSet<int> degisen;
    for (const QString& k : (kimlikler - ekleniyor_) + (ekleniyor_ - kimlikler))
        if (const int i = grupOgesi_.value(k, -1); i >= 0)
            degisen.insert(i);
    ekleniyor_ = kimlikler;
    if (yuklendi_ && grupGorunur() && !degisen.isEmpty())
        satirlar_->kur(false, degisen);
}

void KutuphaneModeli::kitaplarimAyarla(const QList<KitaplarimOgesi>& ogeler)
{
    kitaplarim_ = ogeler;
    if (!yuklendi_)
        return;   // yuklemeBitti yerleştirir
    gorunenleriGuncelle(eklenenleriYerlestir());
}

void KutuphaneModeli::yenidenKur()
{
    beginResetModel();
    gorunen_ = suzulmus();
    endResetModel();
    satirlar_->kur(true);
}

void KutuphaneModeli::durumlariAyarla(const QHash<QString, KitapDurumu>& durumlar)
{
    const QHash<QString, KitapDurumu> onceki = std::exchange(durumlar_, durumlar);
    if (yuklendi_)
        durumlarDegisti(onceki, true);
}

void KutuphaneModeli::durumGuncelle(const KitapDurumu& durum)
{
    QHash<QString, KitapDurumu> onceki{{durum.kimlik, durumu(durum.kimlik)}};
    durumlar_.insert(durum.kimlik, durum);
    if (yuklendi_)
        durumlarDegisti(onceki, false);
}

// onceki: değişmiş olabilecek kitapların eski durumları; tamTablo ise bütün eski tablo (orada olmayan kitabın eski
// durumu varsayılandır). Eşitleme turu ve telefondan gelen raf değişikliği kaydırma konumunu bozmasın diye
// sıfırlama yapılmaz.
void KutuphaneModeli::durumlarDegisti(const QHash<QString, KitapDurumu>& onceki, bool tamTablo)
{
    QSet<int> degisen;
    const auto bak = [&](const QString& kimlik) {
        const auto o = ogeSirasi_.constFind(kimlik);
        if (o == ogeSirasi_.cend())
            return;
        KitapDurumu varsayilan;
        varsayilan.kimlik = kimlik;
        const KitapDurumu eski = onceki.value(kimlik, varsayilan);
        const KitapDurumu yeni = durumu(kimlik);
        // NaN != NaN: bozuk ilerleme her turda "değişti" sayılmasın (gösterilen değerle karşılaştırılır).
        const auto ilerleme = [](double i) { return std::isfinite(i) ? i : 0.0; };
        if (ilerleme(eski.ilerleme) != ilerleme(yeni.ilerleme) || eski.sonOkuma != yeni.sonOkuma
            || gorunur(eski) != gorunur(yeni))
            degisen.insert(*o);
    };
    for (auto it = onceki.cbegin(); it != onceki.cend(); ++it)
        bak(it.key());
    if (tamTablo)
        for (auto it = durumlar_.cbegin(); it != durumlar_.cend(); ++it)
            if (!onceki.contains(it.key()))
                bak(it.key());   // yeni gelen durum (öncesi varsayılan)
    gorunenleriGuncelle(degisen);
}

// Görünen liste: iki sıralı (once) listenin birleşimi, tek tek çıkar/ekle. Üyelik aynıysa yalnız dataChanged: çapa
// sinyalleri yayılmaz (ekran konumu ellemez, süren kaydırma durmaz).
void KutuphaneModeli::gorunenleriGuncelle(const QSet<int>& degisen)
{
    const QList<int> yeni = suzulmus();
    const bool yapisal = yeni != gorunen_;
    if (!yapisal && degisen.isEmpty()) {
        devamiGuncelle();
        return;
    }
    if (yapisal)
        emit satirlarDegisecek();
    qsizetype i = 0, j = 0;
    while (i < gorunen_.size() || j < yeni.size()) {
        if (j == yeni.size() || (i < gorunen_.size() && once(gorunen_.at(i), yeni.at(j)))) {
            beginRemoveRows({}, int(i), int(i));
            gorunen_.removeAt(i);
            endRemoveRows();
        } else if (i == gorunen_.size() || once(yeni.at(j), gorunen_.at(i))) {
            beginInsertRows({}, int(i), int(i));
            gorunen_.insert(i, yeni.at(j));
            endInsertRows();
            ++i;
            ++j;
        } else {
            if (degisen.contains(gorunen_.at(i)))
                // Külliyat kitabında yalnız okuma durumu değişebilir; eklenende her şey (durum, kapak, ad...).
                emit dataChanged(index(int(i)), index(int(i)),
                                 gorunen_.at(i) < kulliyatSayisi_ ? QList<int>{DurumMetniRol, IlerlemeRol} : QList<int>{});
            ++i;
            ++j;
        }
    }
    satirlar_->kur(false, degisen);
    if (yapisal)
        emit satirlarDegisti();
    devamiGuncelle();
}

void KutuphaneModeli::durumAyarla(const QString& kimlik, double ilerleme, qint64 sonOkuma, bool rafta)
{
    KitapDurumu d = durumu(kimlik);
    d.ilerleme = ilerleme;
    d.sonOkuma = sonOkuma;
    d.rafta = rafta;
    durumGuncelle(d);
}

QString KutuphaneModeli::satirKitabi(int satir) const
{
    for (int i = std::max(0, satir); i < satirlar_->rowCount(); ++i) {
        const int oge = satirlar_->data(satirlar_->index(i, 0), KutuphaneSatirlari::IlkRol).toInt();
        if (oge >= 0)
            return ogeler_.at(oge).kitap.kimlik;
    }
    return {};
}

QStringList KutuphaneModeli::satirKitaplari(int satir, int sayi) const
{
    QStringList l;
    const int son = std::min(satirlar_->rowCount(), std::max(0, satir) + std::max(0, sayi));
    for (int i = std::max(0, satir); i < son; ++i)
        for (const QVariant& k : satirlar_->data(satirlar_->index(i, 0), KutuphaneSatirlari::KitaplarRol).toList())
            l << k.toMap().value(QStringLiteral("kimlik")).toString();
    return l;
}

int KutuphaneModeli::kitapSatiri(const QString& kimlik) const
{
    if (const auto o = ogeSirasi_.constFind(kimlik); o != ogeSirasi_.cend())
        if (const int s = satirlar_->kitapSatiri(*o); s >= 0)
            return s;
    const auto g = grupOgesi_.constFind(kimlik);
    return g == grupOgesi_.cend() ? -1 : satirlar_->kitapSatiri(*g);
}

void KutuphaneModeli::simdiAyarla(std::function<qint64()> saat)
{
    saat_ = std::move(saat);
    devamMetniniYaz();
}

void KutuphaneModeli::devamiGuncelle(bool yerZorla)
{
    int en = -1;
    qint64 enZaman = 0;
    for (auto it = durumlar_.cbegin(); it != durumlar_.cend(); ++it) {
        const KitapDurumu& d = it.value();
        if (d.sonOkuma <= 0 || !gorunur(d))
            continue;
        const auto o = ogeSirasi_.constFind(d.kimlik);
        if (o == ogeSirasi_.cend())
            continue;   // rafta olmayan kitap (ör. telefondaki başka bir kaynak)
        if (!ogeler_.at(*o).acilabilir && !ogeler_.at(*o).denetleniyor)
            continue;   // eklenen kitap daha bu cihazda değil
        if (d.sonOkuma > enZaman || (d.sonOkuma == enZaman && *o < en)) {
            en = *o;
            enZaman = d.sonOkuma;
        }
    }
    if (en < 0) {
        zamanSaati_.stop();
        ++devamNesli_;
        devamOge_ = -1;
        devamYeri_.reset();
        if (!devam_.isEmpty()) {
            devam_.clear();
            emit devamDegisti();
        }
        return;
    }

    const KitapDurumu d = durumu(ogeler_.at(en).kitap.kimlik);
    const bool yerAyni = en == devamOge_ && d.konumJson == devamDurumu_.konumJson
                         && d.ilerleme == devamDurumu_.ilerleme;
    devamOge_ = en;
    devamDurumu_ = d;
    if (!yerAyni || yerZorla) {
        devamYeri_.reset();
        const quint64 nesil = ++devamNesli_;
        QtConcurrent::run([k = kulliyat_, kitap = ogeler_.at(en).kitap, d]() -> std::optional<KaldigiYer> {
            try {
                return kaldigiYer(*k, kitap, d);
            } catch (const KulliyatHatasi& h) {
                qCWarning(lcKutuphane).noquote() << "Kaldığı yer bulunamadı:" << kitap.kimlik << h.what();
                return std::nullopt;
            }
        }).then(this, [this, nesil](const std::optional<KaldigiYer>& yer) {
            if (nesil != devamNesli_)
                return;   // bu arada başka bir kitap/konum geldi
            devamYeri_ = yer;
            devamMetniniYaz();
        });
    }
    devamMetniniYaz();
    zamanSaati_.start();
}

void KutuphaneModeli::devamMetniniYaz()
{
    if (devamOge_ < 0 || devamOge_ >= ogeler_.size())
        return;
    const Oge& o = ogeler_.at(devamOge_);
    const QString zaman = goreceZaman(devamDurumu_.sonOkuma, saat_());
    QString satir1 = o.kitap.baslik;
    QString satir2 = zaman;
    if (devamYeri_) {
        if (!devamYeri_->bolumBasligi.isEmpty() && devamYeri_->bolumBasligi != o.kitap.baslik)
            satir1 += QStringLiteral(" · ") + devamYeri_->bolumBasligi;
        if (devamYeri_->basiliNo && devamYeri_->sonBasiliNo)
            satir2 = QStringLiteral("Sayfa %1 / %2 · %3")
                         .arg(*devamYeri_->basiliNo)
                         .arg(*devamYeri_->sonBasiliNo)
                         .arg(zaman);
        else if (devamYeri_->bolumSayisi > 0)
            satir2 = QStringLiteral("Bölüm %1 / %2 · %3")
                         .arg(devamYeri_->bolum + 1)
                         .arg(devamYeri_->bolumSayisi)
                         .arg(zaman);
    }
    const QVariantMap yeni{{QStringLiteral("kimlik"), o.kitap.kimlik},
                           {QStringLiteral("baslik"), o.kitap.baslik},
                           {QStringLiteral("yazar"), o.kitap.yazar},
                           {QStringLiteral("kapak"), o.kapak},
                           {QStringLiteral("sira"), o.sira},
                           {QStringLiteral("satir1"), satir1},
                           {QStringLiteral("satir2"), satir2},
                           {QStringLiteral("ilerleme"),
                            std::isfinite(devamDurumu_.ilerleme) ? devamDurumu_.ilerleme : 0.0}};
    if (yeni != devam_) {
        devam_ = yeni;
        emit devamDegisti();
    }
}

} // namespace kelam

#include "KutuphaneModeli.moc"
