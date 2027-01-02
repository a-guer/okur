#include "arayuz/IsaretlerModeli.h"

#include "arayuz/IsaretVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/DisaAktarim.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/SecimGosterimi.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent>

#include <algorithm>

Q_LOGGING_CATEGORY(lcIsaretler, "kelam.isaret.notlar")

namespace kelam {

namespace {

const QString SATIR_YER_IMI = isaret_ns::YER_IMI;   // yer imi satırının türü
constexpr QChar AYIRAC(0x1f);

QLocale turkce()
{
    return QLocale(QLocale::Turkish, QLocale::Turkey);
}

QString tarihEtiketi(qint64 olusturma, qint64 simdi)
{
    const QDate t = QDateTime::fromMSecsSinceEpoch(olusturma).date();
    const QDate bugun = QDateTime::fromMSecsSinceEpoch(simdi).date();
    if (t == bugun)
        return QStringLiteral("bugün");
    if (t == bugun.addDays(-1))
        return QStringLiteral("dün");
    return turkce().toString(t, t.year() == bugun.year() ? QStringLiteral("d MMMM") : QStringLiteral("d MMMM yyyy"));
}

QString bolumYedegi(int bolum)
{
    return DisaAktarimEtiketleri().bolumNo(bolum + 1);
}

QString isaretIzi(const Isaret& i)
{
    return QStringList{QString::number(i.bolum), QString::number(i.bas), QString::number(i.son),
                       i.basKonum.value_or(QString()), i.secili, i.tur}
        .join(AYIRAC);
}

QString yerImiIzi(const YerImi& y)
{
    return QStringList{QString::number(y.bolum), QString::number(y.konum, 'g', 17), y.konumJson.value_or(QString())}
        .join(AYIRAC);
}

bool arapcaMi(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= 0x0600 && u <= 0x06FF) || (u >= 0x0750 && u <= 0x077F) || (u >= 0x08A0 && u <= 0x08FF)
           || (u >= 0xFB50 && u <= 0xFDFF) || (u >= 0xFE70 && u <= 0xFEFF);
}

int hizaNo(Hiza h)
{
    switch (h) {
    case Hiza::IkiYana:
        return 0;
    case Hiza::Sol:
        return 1;
    case Hiza::Orta:
        return 2;
    case Hiza::Sag:
        return 3;
    }
    return 0;
}

// Havuzda: bölümleri bir kez yükleyen yardımcı (külliyat hataları boş bölüm verir).
class BolumOnbellegi {
public:
    BolumOnbellegi(std::shared_ptr<const Kulliyat> k, const QString& kitap) : k_(std::move(k))
    {
        try {
            kitap_ = k_->kitap(kitap);
            if (kitap_)
                bolumler_ = k_->bolumler(*kitap_);
        } catch (const std::exception& e) {
            qCWarning(lcIsaretler) << "Kitap okunamadı:" << kitap << e.what();
            kitap_.reset();
        }
    }
    const std::optional<KitapBilgisi>& kitap() const { return kitap_; }
    const QList<BolumBilgisi>& bolumler() const { return bolumler_; }
    QString baslik(int sira) const
    {
        const QString b = sira >= 0 && sira < bolumler_.size() ? bolumler_.at(sira).baslik.trimmed() : QString();
        return b.isEmpty() ? bolumYedegi(sira) : b;
    }
    const Bolum* bolum(int sira)
    {
        if (!kitap_ || sira < 0)
            return nullptr;
        auto it = onbellek_.constFind(sira);
        if (it == onbellek_.cend()) {
            std::shared_ptr<const Bolum> b;
            try {
                b = std::make_shared<const Bolum>(k_->bolum(*kitap_, sira));
            } catch (const std::exception& e) {
                qCWarning(lcIsaretler) << "Bölüm okunamadı:" << kitap_->kimlik << sira << e.what();
            }
            it = onbellek_.insert(sira, b);
        }
        return it->get();
    }

private:
    std::shared_ptr<const Kulliyat> k_;
    std::optional<KitapBilgisi> kitap_;
    QList<BolumBilgisi> bolumler_;
    QHash<int, std::shared_ptr<const Bolum>> onbellek_;
};

// Ofsetin basılı sayfa numarası (bölümde basılı sayfa yoksa boş).
std::optional<int> sayfaNo(const Bolum& b, int ofset)
{
    if (b.sayfalar.isEmpty())
        return std::nullopt;
    return b.sayfalar.at(std::clamp(konum::sayfaSirasi(b, ofset), 0, int(b.sayfalar.size()) - 1)).no;
}

// Yer iminin bölüm ofseti: karakter ofseti, yoksa konum metni, yoksa eski sayfa sırasının başı, yoksa 0.
int yerImiOfseti(const Bolum* b, const YerImi& y)
{
    if (const std::optional<int> k = y.karakter())
        return b ? std::clamp(*k, 0, int(b->metin.size())) : *k;
    if (!b)
        return 0;
    if (y.konumJson)
        if (const std::optional<int> o = konum::coz(b->metin, *y.konumJson))
            return *o;
    const qsizetype sira = qsizetype(y.konum);
    if (sira >= 0 && sira < b->sayfalar.size() && !b->sayfalar.at(sira).bloklar.isEmpty())
        return b->sayfalar.at(sira).bloklar.first().bas();
    return 0;
}

// Bloğun içindeki satır kırılmaları (metinde ayırıcı karakteri yok): satır sonları ve tabloda hücre başları.
QList<int> blokKesmeleri(const Blok& blok)
{
    QList<int> l;
    blok.herAkis([&](const QList<Parca>& akis) {
        if (blok.tablo && !akis.isEmpty())
            l << akis.first().bas;
        for (const Parca& p : akis)
            if (p.tur == ParcaTuru::SatirSonu)
                l << p.bas;
    });
    return l;
}

// [bas, son) metni; aralıktaki blok başlarında ve satır sonlarında (metinde ayırıcı karakteri yok; okuyucu satırı
// kırar) boşluk eklenir.
QString gorunenAlinti(const Bolum& b, int bas, int son)
{
    QList<int> kesmeler;
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& blok : s.bloklar) {
            if (blok.bas() > bas && blok.bas() < son)
                kesmeler << blok.bas();
            for (const int k : blokKesmeleri(blok))
                if (k > bas && k < son)
                    kesmeler << k;
        }
    std::sort(kesmeler.begin(), kesmeler.end());
    kesmeler.erase(std::unique(kesmeler.begin(), kesmeler.end()), kesmeler.end());
    QString sonuc;
    int x = bas;
    for (const int k : kesmeler) {
        sonuc += QStringView(b.metin).mid(x, k - x);
        sonuc += u' ';
        x = k;
    }
    sonuc += QStringView(b.metin).mid(x, son - x);
    return sonuc;
}

QHash<QString, IsaretlerModeli::Etiket> etiketleriHazirla(const std::shared_ptr<const Kulliyat>& k,
                                                          const QString& kitap, const QList<Isaret>& isaretler,
                                                          const QList<YerImi>& yerImleri)
{
    QHash<QString, IsaretlerModeli::Etiket> sonuc;
    BolumOnbellegi o(k, kitap);
    for (const Isaret& i : isaretler) {
        IsaretlerModeli::Etiket e;
        e.iz = isaretIzi(i);
        e.bolumBasligi = o.baslik(i.bolum);
        e.bas = i.bas;
        e.son = i.son;
        if (const Bolum* b = o.bolum(i.bolum)) {
            const int uzunluk = int(b->metin.size());
            if (i.tur == TUR_BOLUM) {
                if (i.basKonum)
                    if (const std::optional<int> c = konum::coz(b->metin, *i.basKonum))
                        e.bas = e.son = *c;
            } else {
                const auto ref = CapaCozucu::referans(i.basKonum.value_or(QString()), i.sonKonum.value_or(QString()),
                                                      i.secili);
                if (const auto a = CapaCozucu::coz(b->metin, i.bas, i.son, i.secili, ref); a && a->son > a->bas) {
                    e.bas = a->bas;
                    e.son = a->son;
                }
            }
            e.bas = std::clamp(e.bas, 0, uzunluk);
            e.son = std::clamp(e.son, e.bas, uzunluk);
            e.sayfaNo = sayfaNo(*b, e.bas);
            // Çözülen aralık kayıtlı seçili metinle (boşluklar dışında; secimOrtusur, Defter sözüyle aynı kural) aynıysa
            // kart onu boşluklu gösterir. Eklenen kitapta kopyanın ve Android not kartının kuralıyla (secimGosterimi:
            // hücreler " | ", satırlar satır sonu; istemci dalgası m6).
            if (i.tur != TUR_BOLUM && secimOrtusur(*b, e.bas, e.son, i.secili))
                e.alinti = kitaplarimKimligi(kitap) ? secimGosterimi(*b, e.bas, e.son) : gorunenAlinti(*b, e.bas, e.son);
        }
        sonuc.insert(i.anahtar, e);
    }
    for (const YerImi& y : yerImleri) {
        IsaretlerModeli::Etiket e;
        e.iz = yerImiIzi(y);
        e.bolumBasligi = o.baslik(y.bolum);
        const Bolum* b = o.bolum(y.bolum);
        e.bas = e.son = yerImiOfseti(b, y);
        if (b)
            e.sayfaNo = sayfaNo(*b, e.bas);
        sonuc.insert(y.anahtar, e);
    }
    return sonuc;
}

// İşaretin bloğu ± bir blok; en çok BAGLAM_EN_COK karakter (işaret ortada kalacak biçimde kırpılır).
QList<IsaretlerModeli::BaglamParagrafi> baglamHazirla(const std::shared_ptr<const Kulliyat>& k, const QString& kitap,
                                                      int bolum, int bas, int son)
{
    QList<IsaretlerModeli::BaglamParagrafi> sonuc;
    BolumOnbellegi o(k, kitap);
    const Bolum* b = o.bolum(bolum);
    if (!b)
        return sonuc;
    QList<const Blok*> bloklar;
    for (const Sayfa& s : b->sayfalar)
        for (const Blok& blok : s.bloklar)
            if (blok.tur != BlokTuru::Resim && blok.tur != BlokTuru::SayfaIsareti)   // metinsiz: komşu sayılmaz
                bloklar << &blok;
    if (bloklar.isEmpty())
        return sonuc;
    int i = 0;
    for (int j = 0; j < bloklar.size(); ++j)
        if (bloklar.at(j)->bas() <= bas)
            i = j;
    const int alt = std::max(0, i - 1), ust = std::min(int(bloklar.size()) - 1, i + 1);
    const QString& metin = b->metin;
    int wBas = bloklar.at(alt)->bas(), wSon = std::max(wBas, bloklar.at(ust)->son());
    const int enCok = IsaretlerModeli::BAGLAM_EN_COK;
    if (wSon - wBas > enCok) {
        const int uzunluk = std::min(std::max(0, son - bas), enCok);
        const int basla = std::clamp(bas - (enCok - uzunluk) / 2, wBas, wSon - enCok);
        wBas = basla;
        wSon = basla + enCok;
        if (wBas > 0 && wBas < metin.size() && metin.at(wBas).isLowSurrogate())
            ++wBas;
        if (wSon > 0 && wSon <= metin.size() && metin.at(wSon - 1).isHighSurrogate())
            --wSon;
    }
    for (int j = alt; j <= ust; ++j) {
        const Blok& blok = *bloklar.at(j);
        const int pb = std::max(blok.bas(), wBas), ps = std::min(blok.son(), wSon);
        if (ps <= pb)
            continue;
        IsaretlerModeli::BaglamParagrafi p;
        p.hiza = hizaNo(blok.hiza);
        p.arapca = blok.tur == BlokTuru::Arapca;
        p.baslik = blok.tur == BlokTuru::Baslik;
        p.kesikBas = pb > blok.bas();
        p.kesikSon = ps < blok.son();
        // Satır sonları (şiir, Arapça satırlar) parçalardan; Arapça sözler karakterden (okuyucudaki gibi).
        QList<int> satirSonlari;
        for (const int k : blokKesmeleri(blok))
            if (k > pb && k < ps)
                satirSonlari << k;
        std::sort(satirSonlari.begin(), satirSonlari.end());
        int x = pb;
        const auto ekle = [&](int a, int z) {
            int y = a;
            while (y < z) {
                const bool ar = p.arapca || arapcaMi(metin.at(y));
                int w = y + 1;
                // Arapça koşu, aradaki boşluklarla birlikte sürer.
                while (w < z) {
                    const QChar c = metin.at(w);
                    const bool car = p.arapca || arapcaMi(c);
                    if (car != ar && !(ar && c.isSpace()))
                        break;
                    ++w;
                }
                if (ar && !p.arapca)
                    while (w > y + 1 && metin.at(w - 1).isSpace())
                        --w;
                p.parcalar << IsaretlerModeli::BaglamParcasi{metin.mid(y, w - y), y, ar, false};
                y = w;
            }
        };
        for (const int ss : satirSonlari) {
            ekle(x, ss);
            p.parcalar << IsaretlerModeli::BaglamParcasi{QString(), ss, false, true};
            x = ss;
        }
        ekle(x, ps);
        sonuc << p;
    }
    return sonuc;
}

std::optional<Isaret> bolumNotuHazirla(const std::shared_ptr<const Kulliyat>& k, const QString& kitap,
                                       const QString& konumJson, double ilerleme, const QString& metin, qint64 simdi)
{
    BolumOnbellegi o(k, kitap);
    if (!o.kitap() || o.bolumler().isEmpty())
        return std::nullopt;
    const konum::Baslangic g = konum::geriYukle(konumJson, ilerleme, int(o.bolumler().size()));
    const Bolum* b = o.bolum(std::clamp(g.bolum, 0, int(o.bolumler().size()) - 1));
    if (!b)
        return std::nullopt;
    const int ofset = g.konumJson.isEmpty() ? 0
                                            : std::clamp(konum::coz(b->metin, g.konumJson).value_or(0), 0,
                                                         int(b->metin.size()));
    const int sira = b->sayfalar.isEmpty() ? 0 : konum::sayfaSirasi(*b, ofset);
    return yeniBolumNotu(*b, kitap, ofset, sira, std::max(1, int(b->sayfalar.size())), metin, simdi);
}

bool disaAktarimYaz(const std::shared_ptr<const Kulliyat>& k, const QString& kitap, const QString& baslik,
                    const QList<Isaret>& isaretler, const QList<YerImi>& yerImleri, const QString& yol)
{
    BolumOnbellegi o(k, kitap);
    QHash<int, QString> basliklar;
    for (int i = 0; i < o.bolumler().size(); ++i)
        basliklar.insert(i, o.bolumler().at(i).baslik);
    QList<DisaAktarimYerImi> l;
    for (const YerImi& y : yerImleri) {
        const Bolum* b = o.bolum(y.bolum);
        l << DisaAktarimYerImi{y, b ? yerImiSayfaMetni(*b, y) : std::nullopt, basliklar.value(y.bolum)};
    }
    const QString metin = disaAktarimMetni(o.kitap() ? o.kitap()->baslik : baslik, isaretler, l, basliklar);
    QSaveFile f(yol);
    if (!f.open(QIODevice::WriteOnly)) {
        qCWarning(lcIsaretler) << "Dışa aktarma dosyası açılamadı:" << yol << f.errorString();
        return false;
    }
    const QByteArray b = metin.toUtf8();
    if (f.write(b) != b.size()) {
        qCWarning(lcIsaretler) << "Dışa aktarma yazılamadı:" << yol << f.errorString();
        f.cancelWriting();
        f.commit();
        return false;
    }
    if (!f.commit()) {
        qCWarning(lcIsaretler) << "Dışa aktarma kaydedilemedi:" << yol << f.errorString();
        return false;
    }
    return true;
}

} // namespace

QString alintiGosterimi(const QString& alinti)
{
    return QStringLiteral("\u200E“\u2068") + alinti + QStringLiteral("\u2069”");
}

QString yerEtiketi(std::optional<int> sayfaNo, int bolum, qint64 olusturma, qint64 simdi)
{
    const QString yer = sayfaNo ? QStringLiteral("s. %1").arg(*sayfaNo) : bolumYedegi(bolum);
    return yer + QStringLiteral(" · ") + tarihEtiketi(olusturma, simdi);
}

namespace {
std::function<qint64()>& varsayilanSaat()
{
    static std::function<qint64()> saat;
    return saat;
}
} // namespace

void IsaretlerModeli::varsayilanSaatAyarla(std::function<qint64()> saat) { varsayilanSaat() = std::move(saat); }

qint64 IsaretlerModeli::varsayilanSimdi()
{
    const auto& saat = varsayilanSaat();
    return saat ? saat() : QDateTime::currentMSecsSinceEpoch();
}

IsaretlerModeli::IsaretlerModeli(QObject* ebeveyn)
    : IsaretlerModeli(IsaretVekili::ornek(), VeriVekili::ornek(), ortakKulliyat(), &IsaretlerModeli::varsayilanSimdi,
                      ebeveyn)
{
}

IsaretlerModeli::IsaretlerModeli(IsaretVekili* vekil, VeriVekili* veri, std::shared_ptr<const Kulliyat> kulliyat,
                                 std::function<qint64()> saat, QObject* ebeveyn)
    : QAbstractListModel(ebeveyn), vekil_(vekil), veri_(veri), kulliyat_(std::move(kulliyat)), saat_(std::move(saat))
{
    Q_ASSERT(vekil);
    connect(vekil, &IsaretVekili::ozetDegisti, this, [this] { yenile(false); });
    if (veri) {
        connect(veri, &VeriVekili::kitapDurumuDegisti, this, [this] { yenile(false); });
        connect(veri, &VeriVekili::kitapDurumlariYenilendi, this, [this] { yenile(false); });
        connect(veri, &VeriVekili::kitaplarimDegisti, this, [this] { yenile(false); });   // adlar
    }
    basliklariIste();
    yenile(true);
}

IsaretlerModeli::~IsaretlerModeli() = default;

int IsaretlerModeli::rowCount(const QModelIndex& ebeveyn) const
{
    return ebeveyn.isValid() ? 0 : int(satirlar_.size());
}

QVariant IsaretlerModeli::data(const QModelIndex& i, int rol) const
{
    if (!checkIndex(i, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Satir& s = satirlar_.at(i.row());
    switch (rol) {
    case AnahtarRol:
        return s.anahtar;
    case TurRol:
        return s.tur;
    case YerRol:
        return s.yer;
    case Qt::DisplayRole:
    case AlintiRol:
        return s.alinti;
    case AlintiErisimRol:
        return erisimMetni(s.alinti);
    case NotRol:
        return s.notMetni;
    case NotluRol:
        return s.notlu;
    case RenkRol:
        return s.renk;
    case YerImiRol:
        return s.yerImi;
    default:
        return {};
    }
}

QHash<int, QByteArray> IsaretlerModeli::roleNames() const
{
    return {{AnahtarRol, "anahtar"}, {TurRol, "tur"},     {YerRol, "yer"},   {AlintiRol, "alinti"},
            {NotRol, "not"},         {NotluRol, "notlu"}, {RenkRol, "renk"}, {YerImiRol, "yerImi"},
            {AlintiErisimRol, "alintiErisim"}};
}

void IsaretlerModeli::kitapAyarla(const QString& kitap)
{
    if (kitap == istenen_ && !kitap_.isEmpty())
        return;
    istenen_ = kitap;
    const QString yeni = kitap.isEmpty() ? varsayilanKitap() : kitap;
    if (yeni == kitap_)
        return;
    kitap_ = yeni;
    ++kitapNesli_;
    etiketler_.clear();
    istenenEtiketler_.clear();
    seciliAnahtar_.clear();
    secili_ = -1;
    bildirilenSecili_ = -2;
    yenile(true);
}

QString IsaretlerModeli::kitapBasligi() const
{
    return kitapAdi(kitap_);
}

QString IsaretlerModeli::kitapAdi(const QString& kimlik) const
{
    if (veri_ && kitaplarimKimligi(kimlik))
        return veri_->eklenenKitapAdi(kimlik);
    return basliklar_.value(kimlik);
}

void IsaretlerModeli::sekmeAyarla(int s)
{
    s = std::clamp(s, 0, 3);
    if (s == sekme_)
        return;
    sekme_ = s;
    seciliAnahtar_.clear();
    secili_ = -1;
    bildirilenSecili_ = -2;
    yenile(true);
}

QString IsaretlerModeli::bosMetin() const
{
    if (!satirlar_.isEmpty())
        return {};
    const bool kitaptaVar = vurgu_ + not_ + yerImi_ > 0;
    if (!kitaptaVar) {
        const bool baskaVar = vekil_ && !vekil_->ozet().isaretliKitaplar().isEmpty();
        return baskaVar ? QStringLiteral("Bu kitapta henüz işaret yok") : QStringLiteral("Henüz notun ya da vurgun yok");
    }
    switch (sekme_) {
    case 1:
        return QStringLiteral("Bu kitapta henüz vurgu yok");
    case 2:
        return QStringLiteral("Bu kitapta henüz not yok");
    case 3:
        return QStringLiteral("Henüz yer imi yok");
    default:
        return QStringLiteral("Bu kitapta henüz vurgu ya da not yok");
    }
}

void IsaretlerModeli::seciliAyarla(int satir)
{
    if (satir < -1 || satir >= satirlar_.size())
        return;
    secili_ = satir;
    seciliAnahtar_ = satir >= 0 ? satirlar_.at(satir).anahtar : QString();
    seciliYenile();
}

QVariantMap IsaretlerModeli::seciliSatir() const
{
    if (secili_ < 0 || secili_ >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(secili_);
    return {{QStringLiteral("anahtar"), s.anahtar}, {QStringLiteral("tur"), s.tur},
            {QStringLiteral("yerImi"), s.yerImi},   {QStringLiteral("secili"), s.secili},
            {QStringLiteral("not"), s.notMetni},    {QStringLiteral("notlu"), s.notlu},
            // Metni boyamayan kayıt ("Not al", bölüm notu): notu silinince kayıt da gider; renkli vurguda vurgu kalır (AA15).
            {QStringLiteral("boyanmaz"), metinBoyanmaz(s.tur, s.renk)}};
}

void IsaretlerModeli::isaretRengiAyarla(const QColor& r)
{
    if (r == isaretRengi_)
        return;
    isaretRengi_ = r;
    baglamiKur();
    emit seciliDegisti();
}

void IsaretlerModeli::puntoAyarla(int p)
{
    if (p == punto_)
        return;
    punto_ = p;
    baglamiKur();
    emit seciliDegisti();
}

QString IsaretlerModeli::varsayilanKitap() const
{
    if (!vekil_)
        return {};
    const QStringList isaretli = vekil_->ozet().isaretliKitaplar();
    const QHash<QString, KitapDurumu> durumlar = veri_ ? veri_->kitapDurumlari() : QHash<QString, KitapDurumu>();
    const auto sonOkunan = [&](const QStringList& adaylar) {
        QString en;
        qint64 zaman = 0;
        for (const QString& k : adaylar) {
            const qint64 z = durumlar.value(k).sonOkuma;
            if (z > zaman || (z == zaman && z > 0 && k < en)) {
                zaman = z;
                en = k;
            }
        }
        return en;
    };
    if (const QString k = sonOkunan(isaretli); !k.isEmpty())
        return k;
    if (const QString k = sonOkunan(durumlar.keys()); !k.isEmpty())
        return k;
    return isaretli.value(0);
}

QVariantMap IsaretlerModeli::git(int satir) const
{
    if (satir < 0 || satir >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(satir);
    int bas = s.bas, son = s.son;
    const auto e = etiketler_.constFind(s.anahtar);
    if (e != etiketler_.cend() && e->iz == s.iz) {
        bas = e->bas;
        son = e->son;
    }
    const bool noktasal = s.yerImi || s.tur == TUR_BOLUM;
    return {{QStringLiteral("kitap"), kitap_},
            {QStringLiteral("bolum"), s.bolum},
            {QStringLiteral("ham"), std::max(0, bas)},
            {QStringLiteral("uzunluk"), noktasal ? 0 : std::max(0, son - bas)}};
}

void IsaretlerModeli::yeniNot(const QString& metin)
{
    if (!vekil_ || kitap_.isEmpty() || CapaCozucu::bos(metin) || !kulliyat_)
        return;
    const KitapDurumu d = veri_ ? veri_->kitapDurumlari().value(kitap_) : KitapDurumu{};
    const quint64 nesil = kitapNesli_;
    QtConcurrent::run([k = kulliyat_, kitap = kitap_, json = d.konumJson, ilerleme = d.ilerleme, metin,
                       simdi = saat_()] { return bolumNotuHazirla(k, kitap, json, ilerleme, metin, simdi); })
        .then(this, [this, nesil](const std::optional<Isaret>& i) {
            if (!i || !vekil_) {
                emit bildirim(QStringLiteral("Not kaydedilemedi; yeniden dene."));
                return;
            }
            // Defter'in yazım yolu (Görev 9): kaydın düz metni, biçimli hâli ve `not_yaz` işi (VeriServisi::defterNotuYaz).
            anytype::DefterYazimi y;
            y.anahtar = i->anahtar;
            y.kitap = i->kitap;
            y.metin = i->notMetni;
            y.plan.eklenen << *i;
            y.plan.eklenen.first().notMetni = anytype::NotBloklari::duzMetin(anytype::NotBloklari::bloklar(i->notMetni));
            if (nesil == kitapNesli_)
                bekleyenSecim_ = i->anahtar;
            if (!vekil_->notYaz(y))   // iyimser: ozetDegisti bu çağrının içinde gelir
                emit bildirim(QStringLiteral("Not kaydedilemedi; yeniden dene."));
        });
}

void IsaretlerModeli::notYaz(const QString& anahtar, const QString& metin)
{
    if (!vekil_ || anahtar.isEmpty())
        return;
    for (Isaret i : vekil_->kitapIsaretleri(kitap_)) {
        if (i.anahtar != anahtar)
            continue;
        IsaretPlani plan;
        if (metinBoyanmaz(i.tur, i.renk) && CapaCozucu::bos(metin)) {
            plan.silinen << i;   // notsuz bölüm notu ve "Not al" kaydı görünmez: silinir (P38)
        } else {
            if (i.notMetni == metin)
                return;
            i.notMetni = metin;
            i.guncelleme = saat_();
            plan.guncellenen << i;
        }
        vekil_->planUygula(plan);
        return;
    }
}

void IsaretlerModeli::sil(const QString& anahtar)
{
    if (!vekil_ || anahtar.isEmpty())
        return;
    for (const Isaret& i : vekil_->kitapIsaretleri(kitap_))
        if (i.anahtar == anahtar) {
            IsaretPlani plan;
            plan.silinen << i;
            vekil_->planUygula(plan);
            return;
        }
    for (const YerImi& y : vekil_->kitapYerImleri(kitap_))
        if (y.anahtar == anahtar) {
            vekil_->yerImiSil(anahtar);
            return;
        }
}

void IsaretlerModeli::disaAktar(const QUrl& dosya)
{
    if (disaAktariliyor_ || !vekil_)
        return;
    if (!dosya.isLocalFile() || !kulliyat_) {
        emit disaAktarildi(false);
        return;
    }
    disaAktariliyor_ = true;
    emit disaAktarimDegisti();
    QtConcurrent::run([k = kulliyat_, kitap = kitap_, baslik = kitapBasligi(), isaretler = vekil_->kitapIsaretleri(kitap_),
                       yerImleri = vekil_->kitapYerImleri(kitap_), yol = dosya.toLocalFile()] {
        return disaAktarimYaz(k, kitap, baslik, isaretler, yerImleri, yol);
    }).then(this, [this](bool basarili) {
        disaAktariliyor_ = false;
        emit disaAktarimDegisti();
        emit disaAktarildi(basarili);
    });
}

QString IsaretlerModeli::dosyaAdi() const
{
    return onerilenDosyaAdi(kitapBasligi(), DisaAktarimEtiketleri().dosyaEki);
}

QUrl IsaretlerModeli::klasor() const
{
    QString d = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (d.isEmpty() || !QDir(d).exists())
        d = QDir::homePath();
    return QUrl::fromLocalFile(d);
}

QUrl IsaretlerModeli::dosyaAdresi() const
{
    return QUrl::fromLocalFile(QDir(klasor().toLocalFile()).filePath(dosyaAdi()));
}

QVariantMap IsaretlerModeli::satir(int satir) const
{
    if (satir < 0 || satir >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(satir);
    return {{QStringLiteral("anahtar"), s.anahtar}, {QStringLiteral("tur"), s.tur},
            {QStringLiteral("yer"), s.yer},         {QStringLiteral("alinti"), s.alinti},
            {QStringLiteral("not"), s.notMetni},    {QStringLiteral("notlu"), s.notlu},
            {QStringLiteral("renk"), s.renk},       {QStringLiteral("yerImi"), s.yerImi},
            {QStringLiteral("olusturma"), s.olusturma}};
}

QList<IsaretlerModeli::Satir> IsaretlerModeli::satirlariKur() const
{
    QList<Satir> l;
    if (!vekil_ || kitap_.isEmpty())
        return l;
    const qint64 simdi = saat_();
    const auto etiket = [this](const QString& anahtar, const QString& iz) -> const Etiket* {
        const auto it = etiketler_.constFind(anahtar);
        return it != etiketler_.cend() && it->iz == iz ? &*it : nullptr;
    };
    if (sekme_ != 3) {
        for (const Isaret& i : vekil_->kitapIsaretleri(kitap_)) {
            const bool notlu = i.notlu();
            if (!notlu && i.tur == TUR_BOLUM)
                continue;
            if ((sekme_ == 1 && notlu) || (sekme_ == 2 && !notlu))
                continue;
            Satir s;
            s.anahtar = i.anahtar;
            s.tur = i.tur;
            s.secili = i.secili;
            s.notMetni = i.notMetni;
            s.renk = i.renk;
            s.notlu = notlu;
            s.bolum = i.bolum;
            s.bas = i.bas;
            s.son = i.son;
            s.olusturma = i.olusturma;
            s.iz = isaretIzi(i);
            const Etiket* e = etiket(s.anahtar, s.iz);
            s.yer = e ? yerEtiketi(e->sayfaNo, i.bolum, i.olusturma, simdi) : tarihEtiketi(i.olusturma, simdi);
            const QString alinti = (e && !e->alinti.isEmpty() ? e->alinti : i.secili).simplified();
            if (i.tur == TUR_BOLUM || alinti.isEmpty())
                s.alinti = e ? e->bolumBasligi : bolumYedegi(i.bolum);
            else
                s.alinti = alintiGosterimi(alinti);
            l << s;
        }
        return l;
    }
    for (const YerImi& y : vekil_->kitapYerImleri(kitap_)) {
        Satir s;
        s.anahtar = y.anahtar;
        s.tur = SATIR_YER_IMI;
        s.yerImi = true;
        s.bolum = y.bolum;
        s.bas = s.son = y.karakter().value_or(0);
        s.olusturma = y.olusturma;
        s.iz = yerImiIzi(y);
        const Etiket* e = etiket(s.anahtar, s.iz);
        s.yer = e ? yerEtiketi(e->sayfaNo, y.bolum, y.olusturma, simdi) : tarihEtiketi(y.olusturma, simdi);
        s.alinti = e ? e->bolumBasligi : bolumYedegi(y.bolum);
        l << s;
    }
    return l;
}

void IsaretlerModeli::kitaplariKur()
{
    QVariantList l;
    if (!vekil_)
        return;
    if (!basliklarGeldi_) {
        kitaplar_.clear();
        return;
    }
    QStringList kimlikler = vekil_->ozet().isaretliKitaplar();
    if (!kitap_.isEmpty() && !kimlikler.contains(kitap_))
        kimlikler << kitap_;
    struct K {
        QString kimlik, baslik;
        int sayi;
    };
    QList<K> ks;
    for (const QString& k : kimlikler) {
        int sayi = int(vekil_->kitapYerImleri(k).size());
        for (const Isaret& i : vekil_->kitapIsaretleri(k))
            if (i.notlu() || i.tur != TUR_BOLUM)
                ++sayi;
        const QString ad = kitapAdi(k);
        ks << K{k, ad.isEmpty() ? k : ad, sayi};
    }
    QCollator c(turkce());
    std::sort(ks.begin(), ks.end(), [&c](const K& a, const K& b) {
        const int r = c.compare(a.baslik, b.baslik);
        return r != 0 ? r < 0 : a.kimlik < b.kimlik;
    });
    for (const K& k : ks)
        l << QVariantMap{{QStringLiteral("kimlik"), k.kimlik},
                         {QStringLiteral("baslik"), k.baslik},
                         {QStringLiteral("sayi"), k.sayi}};
    kitaplar_ = l;
}

void IsaretlerModeli::yenile(bool sifirla)
{
    // Otomatik kitap: boş olmayan bir kitaba çözülene dek varsayılan izlenir.
    if (istenen_.isEmpty() && kitap_.isEmpty()) {
        const QString v = varsayilanKitap();
        if (!v.isEmpty()) {
            kitap_ = v;
            ++kitapNesli_;
            etiketler_.clear();
            istenenEtiketler_.clear();
            sifirla = true;
        }
    }

    vurgu_ = not_ = yerImi_ = 0;
    if (vekil_ && !kitap_.isEmpty()) {
        for (const Isaret& i : vekil_->kitapIsaretleri(kitap_)) {
            if (i.notlu())
                ++not_;
            else if (i.tur != TUR_BOLUM)
                ++vurgu_;
        }
        yerImi_ = int(vekil_->kitapYerImleri(kitap_).size());
    }

    // Yeni not görünmüyorsa (Vurgular / Yer imleri sekmesi) Tümü'ye geçilir.
    if (!bekleyenSecim_.isEmpty() && (sekme_ == 1 || sekme_ == 3)) {
        for (const Isaret& i : vekil_->kitapIsaretleri(kitap_))
            if (i.anahtar == bekleyenSecim_) {
                sekme_ = 0;
                sifirla = true;
            }
    }

    QList<Satir> yeni = satirlariKur();
    if (sifirla || satirlar_.isEmpty() || yeni.isEmpty()) {
        if (!(satirlar_.isEmpty() && yeni.isEmpty())) {
            beginResetModel();
            satirlar_ = std::move(yeni);
            endResetModel();
        }
    } else {
        // Artımlı (KelimelerModeli gibi): eşitleme turları liste kaymasını ve seçimi yerinde bırakır.
        QSet<QString> yeniAnahtarlar;
        for (const Satir& s : yeni)
            yeniAnahtarlar.insert(s.anahtar);
        for (int i = int(satirlar_.size()) - 1; i >= 0;) {
            if (yeniAnahtarlar.contains(satirlar_.at(i).anahtar)) {
                --i;
                continue;
            }
            int j = i;
            while (j > 0 && !yeniAnahtarlar.contains(satirlar_.at(j - 1).anahtar))
                --j;
            beginRemoveRows({}, j, i);
            satirlar_.remove(j, i - j + 1);
            endRemoveRows();
            i = j - 1;
        }
        for (int i = 0; i < yeni.size(); ++i) {
            const Satir& y = yeni.at(i);
            if (i < satirlar_.size() && satirlar_.at(i).anahtar == y.anahtar) {
                if (!(satirlar_.at(i) == y)) {
                    satirlar_[i] = y;
                    emit dataChanged(index(i), index(i));
                }
                continue;
            }
            int j = -1;
            for (int k = i + 1; k < satirlar_.size() && j < 0; ++k)
                if (satirlar_.at(k).anahtar == y.anahtar)
                    j = k;
            if (j >= 0) {
                beginMoveRows({}, j, j, {}, i);
                satirlar_.move(j, i);
                endMoveRows();
                if (!(satirlar_.at(i) == y)) {
                    satirlar_[i] = y;
                    emit dataChanged(index(i), index(i));
                }
            } else {
                beginInsertRows({}, i, i);
                satirlar_.insert(i, y);
                endInsertRows();
            }
        }
        Q_ASSERT(satirlar_ == yeni);
    }

    // Seçim: bekleyen yeni not; yoksa kayıtlı kayıt; yoksa aynı sıradaki satır (ilk kurulumda ilk satır).
    int secim = -1;
    for (const QString& a : {bekleyenSecim_, seciliAnahtar_})
        for (int i = 0; i < satirlar_.size() && secim < 0 && !a.isEmpty(); ++i)
            if (satirlar_.at(i).anahtar == a)
                secim = i;
    if (secim >= 0 && !bekleyenSecim_.isEmpty() && satirlar_.at(secim).anahtar == bekleyenSecim_)
        bekleyenSecim_.clear();
    if (secim < 0 && !satirlar_.isEmpty())
        secim = std::clamp(secili_, 0, int(satirlar_.size()) - 1);
    secili_ = secim;
    seciliAnahtar_ = secim >= 0 ? satirlar_.at(secim).anahtar : QString();

    kitaplariKur();
    etiketleriIste();
    seciliYenile();

    QStringList kitapIzi;
    for (const QVariant& v : kitaplar_) {
        const QVariantMap m = v.toMap();
        kitapIzi << m.value(QStringLiteral("kimlik")).toString() << m.value(QStringLiteral("baslik")).toString()
                 << m.value(QStringLiteral("sayi")).toString();
    }
    const QString iz = QStringList{kitap_, kitapBasligi(), QString::number(sekme_), QString::number(vurgu_),
                                   QString::number(not_), QString::number(yerImi_), QString::number(satirlar_.size()),
                                   bosMetin(), kitapIzi.join(AYIRAC)}
                           .join(QChar(0x1e));
    if (iz != bildirilen_) {
        bildirilen_ = iz;
        emit degisti();
    }
}

void IsaretlerModeli::etiketleriIste()
{
    if (!vekil_ || kitap_.isEmpty() || !kulliyat_)
        return;
    QList<Isaret> isaretler;
    QList<YerImi> yerImleri;
    QStringList istek;
    const auto eksik = [this](const QString& anahtar, const QString& iz) {
        const auto it = etiketler_.constFind(anahtar);
        return (it == etiketler_.cend() || it->iz != iz) && !istenenEtiketler_.contains(anahtar + AYIRAC + iz);
    };
    for (const Isaret& i : vekil_->kitapIsaretleri(kitap_))
        if (const QString iz = isaretIzi(i); eksik(i.anahtar, iz)) {
            isaretler << i;
            istek << i.anahtar + AYIRAC + iz;
        }
    for (const YerImi& y : vekil_->kitapYerImleri(kitap_))
        if (const QString iz = yerImiIzi(y); eksik(y.anahtar, iz)) {
            yerImleri << y;
            istek << y.anahtar + AYIRAC + iz;
        }
    if (istek.isEmpty())
        return;
    for (const QString& s : istek)
        istenenEtiketler_.insert(s);
    const quint64 nesil = kitapNesli_;
    QtConcurrent::run([k = kulliyat_, kitap = kitap_, isaretler, yerImleri] {
        return etiketleriHazirla(k, kitap, isaretler, yerImleri);
    }).then(this, [this, nesil, istek](const QHash<QString, Etiket>& sonuc) {
        if (nesil != kitapNesli_)
            return;   // bu arada başka kitap açıldı
        for (const QString& s : istek)
            istenenEtiketler_.remove(s);
        for (auto it = sonuc.cbegin(); it != sonuc.cend(); ++it)
            etiketler_.insert(it.key(), it.value());
        yenile(false);
    });
}

void IsaretlerModeli::seciliYenile()
{
    // Bağlam: seçili satırın (çözülmüş, yoksa kayıtlı) aralığı; aynı kayıt için yeniden hazırlanmaz.
    QString iz;
    int bolum = 0, bas = 0, son = 0;
    if (secili_ >= 0 && secili_ < satirlar_.size()) {
        const Satir& s = satirlar_.at(secili_);
        const QVariantMap g = git(secili_);
        bolum = s.bolum;
        bas = g.value(QStringLiteral("ham")).toInt();
        son = bas + g.value(QStringLiteral("uzunluk")).toInt();
        iz = QStringList{kitap_, QString::number(bolum), QString::number(bas), QString::number(son)}.join(AYIRAC);
    }
    bool baglamDegisti = false;
    if (iz != baglamIzi_) {
        baglamIzi_ = iz;
        const quint64 nesil = ++baglamNesli_;
        baglamHazir_ = false;
        baglamDegisti = true;
        if (iz.isEmpty()) {
            baglamParagraflari_.clear();
        } else if (kulliyat_) {
            QtConcurrent::run([k = kulliyat_, kitap = kitap_, bolum, bas, son] {
                return baglamHazirla(k, kitap, bolum, bas, son);
            }).then(this, [this, nesil, bas, son](const QList<BaglamParagrafi>& p) {
                if (nesil != baglamNesli_)
                    return;   // bu arada başka satır seçildi
                baglamParagraflari_ = p;
                baglamBas_ = bas;
                baglamSon_ = son;
                baglamHazir_ = true;
                baglamiKur();
                emit seciliDegisti();
            });
        }
        baglamiKur();
    }
    const QVariantMap satir = seciliSatir();
    if (!baglamDegisti && secili_ == bildirilenSecili_ && satir == bildirilenSatir_)
        return;
    bildirilenSecili_ = secili_;
    bildirilenSatir_ = satir;
    emit seciliDegisti();
}

void IsaretlerModeli::baglamiKur()
{
    const QString arapca = QStringLiteral("<span style=\"font-family:'%1'; font-size:%2px\">")
                               .arg(YaziTipleri::arapcaAilesi().toHtmlEscaped())
                               .arg(qRound(punto_ * 1.45));
    const QString dolgu =
        QStringLiteral("<span style=\"background-color:%1\">").arg(isaretRengi_.name(QColor::HexArgb));
    QVariantList paragraflar;
    QString hepsi;
    for (const BaglamParagrafi& p : baglamParagraflari_) {
        QString h;
        if (p.kesikBas)
            h += u'…';
        for (const BaglamParcasi& c : p.parcalar) {
            if (c.satirSonu) {
                h += QStringLiteral("<br/>");
                continue;
            }
            const int cs = c.bas + int(c.metin.size());
            // İşaretle kesişen kısım dolgulu (yer iminde ve bölüm notunda aralık boş).
            const int ib = std::clamp(baglamBas_, c.bas, cs), is = std::clamp(baglamSon_, ib, cs);
            QString parca;
            parca += c.metin.left(ib - c.bas).toHtmlEscaped();
            if (is > ib)
                parca += dolgu + c.metin.mid(ib - c.bas, is - ib).toHtmlEscaped() + QStringLiteral("</span>");
            parca += c.metin.mid(is - c.bas).toHtmlEscaped();
            h += c.arapca ? arapca + parca + QStringLiteral("</span>") : parca;
        }
        if (p.kesikSon)
            h += u'…';
        paragraflar << QVariantMap{{QStringLiteral("metin"), h},
                                   {QStringLiteral("hiza"), p.hiza},
                                   {QStringLiteral("arapca"), p.arapca},
                                   {QStringLiteral("baslik"), p.baslik}};
        hepsi += QStringLiteral("<p>") + h + QStringLiteral("</p>");
    }
    baglam_ = {{QStringLiteral("hazir"), baglamHazir_},
               {QStringLiteral("metin"), hepsi},
               {QStringLiteral("paragraflar"), paragraflar}};
}

void IsaretlerModeli::basliklariIste()
{
    if (basliklarIstendi_ || !kulliyat_)
        return;
    basliklarIstendi_ = true;
    QtConcurrent::run([k = kulliyat_] {
        QHash<QString, QString> b;
        try {
            for (const KitapBilgisi& kb : k->kitaplar())
                b.insert(kb.kimlik, kb.baslik);
        } catch (const std::exception& e) {
            qCWarning(lcIsaretler) << "Kitap başlıkları okunamadı:" << e.what();
        }
        return b;
    }).then(this, [this](const QHash<QString, QString>& b) {
        basliklar_ = b;
        basliklarGeldi_ = true;
        yenile(false);
    });
}

} // namespace kelam
