// KitapServisi (yükleme, onay, dönüştürme yoklaması, paket indirme, silme), VeriServisi'nin `kitaplarim` sinyali ve
// KitapVekili'nin iş parçacığı kuralı. Servis sahte kitap sunucusuyla; sınama iş parçacığında doğrudan çağrılır.

#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QTcpServer>
#include <QTcpSocket>
#include <QElapsedTimer>

#include <atomic>

#include "arayuz/Ayarlar.h"
#include "arayuz/KitapServisi.h"
#include "arayuz/KitapVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/Surum.h"
#include "cekirdek/anytype/HesapBagi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/kitaplarim/EksikSayaci.h"
#include "cekirdek/kitaplarim/KartMetni.h"
#include "cekirdek/kitaplarim/KitapAktarimi.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "yardimci/SahteEsitlemeSunucusu.h"
#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/baglanti/ZipYazici.h"
#include "yardimci/SahteKitapSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace M = kelam::KitapMetinleri;

Q_DECLARE_METATYPE(QList<kelam::KitaplarimKaydi>)

namespace {

const QString epubKimligi = u"u-b830f1d3c6061c7bceef78e4cd036205"_s;
const QString metinKimligi = u"u-435a4425b1fe4c9fa0a42dd99a1a8b20"_s;
const QString TELEFON = u"7e1e5c0ffee00000000000000000000a"_s;

QString fiksturKlasoru()
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/v1"_s;
}

QString ozetOku(const QString& kimlik, const QString& klasor = fiksturKlasoru())
{
    QFile f(klasor + u"/manifestler/"_s + kimlik + u".json"_s);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(u"paketOzeti").toString();
}

// v1 EPUB fikstürünün büyüyen paket (v3) gibi işaretlenmiş kopyası: meta'ya `bolumDurumu` (hepsi hazır) ve [etiket]
// eklenir; bölümler ve metin özetleri aynı kalır, yalnız book.json değişir. Aynı kitabın iki farklı etiketli kopyası
// büyüme kuralına uyan iki yayımdır. (Masaüstü paket v3'ü Task 12'de okur; büyümenin servis tarafı bugünkü okuyucunun
// açabildiği paketle sınanır.) Döner: manifestiyle birlikte fikstür klasörü.
QString buyuyenKopya(const QString& hedef, const QString& etiket)
{
    const QString kimlik = u"u-b830f1d3c6061c7bceef78e4cd036205"_s;
    const QString kaynak = fiksturKlasoru() + u'/' + kimlik;
    QList<PaketDosyasi> dosyalar;
    QDirIterator it(kaynak, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString yol = it.next();
        const QString goreli = QDir(kaynak).relativeFilePath(yol);
        QFile f(yol);
        if (!f.open(QIODevice::ReadOnly))
            qFatal("fikstür okunamadı");
        QByteArray veri = f.readAll();
        if (goreli == u"book.json") {
            QJsonObject kok = QJsonDocument::fromJson(veri).object();
            QJsonObject meta = kok.value(u"meta").toObject();
            QJsonArray durum;
            for (qsizetype i = 0; i < meta.value(u"metinOzetleri").toArray().size(); ++i)
                durum.append(u"hazir"_s);
            meta.insert(u"bolumDurumu"_s, durum);
            meta.insert(u"sinamaEtiketi"_s, etiket);
            kok.insert(u"meta"_s, meta);
            veri = QJsonDocument(kok).toJson(QJsonDocument::Compact);
        }
        const QString yeni = hedef + u'/' + kimlik + u'/' + goreli;
        QDir().mkpath(QFileInfo(yeni).absolutePath());
        QFile c(yeni);
        if (!c.open(QIODevice::WriteOnly) || c.write(veri) != veri.size())
            qFatal("fikstür kopyası yazılamadı");
        dosyalar.append({goreli, QString::fromLatin1(QCryptographicHash::hash(veri, QCryptographicHash::Sha256).toHex()),
                         veri.size()});
    }
    std::sort(dosyalar.begin(), dosyalar.end(),
              [](const PaketDosyasi& a, const PaketDosyasi& b) { return a.yol.toUtf8() < b.yol.toUtf8(); });
    QByteArray satirlar;
    QJsonArray liste;
    for (const PaketDosyasi& d : std::as_const(dosyalar)) {
        satirlar += (d.yol + u'\t' + d.sha256 + u'\t' + QString::number(d.boyut) + u'\n').toUtf8();
        liste.append(QJsonObject{{u"yol"_s, d.yol}, {u"sha256"_s, d.sha256}, {u"boyut"_s, d.boyut}});
    }
    const QString ozet = QString::fromLatin1(QCryptographicHash::hash(satirlar, QCryptographicHash::Sha256).toHex());
    QDir().mkpath(hedef + u"/manifestler"_s);
    QFile m(hedef + u"/manifestler/"_s + kimlik + u".json"_s);
    if (!m.open(QIODevice::WriteOnly))
        qFatal("manifest yazılamadı");
    m.write(QJsonDocument(QJsonObject{{u"paketOzeti"_s, ozet}, {u"bicimSurumu"_s, 2}, {u"dosyalar"_s, liste}}).toJson());
    return hedef;
}

// Sunucu sınıfı servise kendi türünü vermez: üretici bunu verir, çağrılar sınamanın sahte nesnesine gider.
class Yonlendirici : public KitapSunucusu {
public:
    explicit Yonlendirici(KitapSunucusu& hedef) : h_(hedef) {}
    OnayDurumu onayDurumu() override { return h_.onayDurumu(); }
    void onay(bool kabul) override { h_.onay(kabul); }
    YuklemeBaslangici yuklemeBaslat(QString s, qint64 b, QString a, QString c) override
    {
        return h_.yuklemeBaslat(s, b, a, c);
    }
    ParcaSonucu parcaGonder(QString y, qint64 o, QByteArray p) override { return h_.parcaGonder(y, o, p); }
    void yuklemeIptal(QString y) override { h_.yuklemeIptal(y); }
    KitapDurumuYaniti durum(QString k) override { return h_.durum(k); }
    PaketManifesti paket(QString k) override { return h_.paket(k); }
    QByteArray dosyaParcasi(QString k, QString y, qint64 o) override { return h_.dosyaParcasi(k, y, o); }
    QByteArray asilParcasi(QString k, qint64 o) override { return h_.asilParcasi(k, o); }
    void sil(QString k) override { h_.sil(k); }
    QByteArray sayfaGoruntusu(const QString& k, int n) override { return h_.sayfaGoruntusu(k, n); }
    void bilgiYaz(const QString& k, const QString& b, const QString& y) override { h_.bilgiYaz(k, b, y); }
    QString kanitGonder(QString y, QString o) override { return h_.kanitGonder(y, o); }
    void paylas(QString k, QString a) override { h_.paylas(k, a); }
    bool birak(QString k) override { return h_.birak(k); }
    QString ekle(QString k) override { return h_.ekle(k); }
    std::optional<GrupListesi> grupKitaplari(QString s) override { return h_.grupKitaplari(s); }
    QByteArray grupKapagi(QString k, qint64 o) override { return h_.grupKapagi(k, o); }
    OnizlemeYaniti onizlemeBaslat(const QByteArray& h, const QString& k) override { return h_.onizlemeBaslat(h, k); }
    OnizlemeYaniti onizlemeAl(const QString& k) override { return h_.onizlemeAl(k); }
    OnizlemeYaniti onizlemeMd(const QJsonArray& p) override { return h_.onizlemeMd(p); }
    void onizlemeSil(const QString& k) override { h_.onizlemeSil(k); }

private:
    KitapSunucusu& h_;
};

// 403 kitap_onayi_gerekli: onay verilene dek yükleme başlamaz.
class OnayliSahte : public SahteKitapSunucusu {
public:
    bool onayli = false;
    int onayCagrilari = 0;
    bool sonOnay = false;
    int yuklemeIstekleri = 0;   // geri çevrilenler dahil
    int onaySorgulari = 0;
    bool ulasilamaz = false;    // onayDurumu ağ hatası verir
    QString ekle(QString k) override
    {
        if (!onayli) {
            ++cagriSayisi;
            eklenenler.append(k);
            throw KitapHatasi(u"kitap_onayi_gerekli"_s, M::ESITLEME_KAPALI, 403);
        }
        return SahteKitapSunucusu::ekle(k);
    }
    void paylas(QString k, QString a) override
    {
        if (!onayli) {
            ++cagriSayisi;
            paylasilanlar.append({k, a});
            throw KitapHatasi(u"kitap_onayi_gerekli"_s, M::ESITLEME_KAPALI, 403);
        }
        SahteKitapSunucusu::paylas(k, a);
    }
    YuklemeBaslangici yuklemeBaslat(QString s, qint64 b, QString a, QString c) override
    {
        ++yuklemeIstekleri;
        if (!onayli) {
            ++cagriSayisi;
            throw KitapHatasi(u"kitap_onayi_gerekli"_s, M::ESITLEME_KAPALI, 403);
        }
        return SahteKitapSunucusu::yuklemeBaslat(s, b, a, c);
    }
    void onay(bool kabul) override
    {
        SahteKitapSunucusu::onay(kabul);
        ++onayCagrilari;
        sonOnay = kabul;
        onayli = kabul;
    }
    OnayDurumu onayDurumu() override
    {
        ++onaySorgulari;
        if (ulasilamaz)
            throw KitapHatasi(u"ag"_s, M::SUNUCUYA_ULASILAMADI);
        OnayDurumu d = SahteKitapSunucusu::onayDurumu();
        d.kabul = onayli;
        return d;
    }
};

// İlk durum() "donusturuluyor", sonrakiler "hazir".
class DonusenSahte : public SahteKitapSunucusu {
public:
    int durumCagrilari = 0;
    KitapDurumuYaniti durum(QString k) override
    {
        auto y = SahteKitapSunucusu::durum(k);
        y.durum = ++durumCagrilari < 2 ? u"donusturuluyor"_s : u"hazir"_s;
        return y;
    }
};

// Paketin bir bölüm dosyasında metin değişir; manifest ve özet tutarlı kalır (SHA denetimi geçer, metin özeti geçmez).
class BozukMetinSahte : public SahteKitapSunucusu {
public:
    static constexpr auto YOL = "chunks/1-3.json";

    QByteArray bozuk() const
    {
        QFile f(fiksturKlasoru + u'/' + paketKimligi + u'/' + QString::fromLatin1(YOL));
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return f.readAll().replace("Tablodan", "Tabloden");
    }
    static QString ozet(QList<PaketDosyasi> d)
    {
        std::sort(d.begin(), d.end(), [](const PaketDosyasi& a, const PaketDosyasi& b) { return a.yol.toUtf8() < b.yol.toUtf8(); });
        QByteArray satirlar;
        for (const PaketDosyasi& x : d)
            satirlar += (x.yol + u'\t' + x.sha256 + u'\t' + QString::number(x.boyut) + u'\n').toUtf8();
        return QString::fromLatin1(QCryptographicHash::hash(satirlar, QCryptographicHash::Sha256).toHex());
    }
    PaketManifesti paket(QString k) override
    {
        PaketManifesti p = SahteKitapSunucusu::paket(k);
        const QByteArray b = bozuk();
        for (PaketDosyasi& d : p.dosyalar)
            if (d.yol == QLatin1String(YOL)) {
                d.sha256 = QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex());
                d.boyut = b.size();
            }
        p.paketOzeti = ozet(p.dosyalar);
        return p;
    }
    QByteArray dosyaParcasi(QString k, QString yol, qint64 ofset) override
    {
        if (yol != QLatin1String(YOL))
            return SahteKitapSunucusu::dosyaParcasi(k, yol, ofset);
        ++cagriSayisi;
        istenenDosyalar.append(yol);
        return bozuk().mid(int(ofset));
    }
};

// Özeti tutan ama içinden bölüm dosyası eksik paket: her inişte denetimden Eksik çıkar. duzeldi: tam paket (yeni özet).
class EksikSahte : public SahteKitapSunucusu {
public:
    bool duzeldi = false;
    int paketIstekleri = 0;
    PaketManifesti paket(QString k) override
    {
        ++paketIstekleri;
        PaketManifesti p = SahteKitapSunucusu::paket(k);
        if (!duzeldi) {
            p.dosyalar.removeIf([](const PaketDosyasi& d) { return d.yol.startsWith(u"chunks/"); });
            p.paketOzeti = BozukMetinSahte::ozet(p.dosyalar);
        }
        return p;
    }
};

// Belirli dosya istenirken kanca çalışır (indirme sürerken kayıt düşsün).
class KancaliSahte : public SahteKitapSunucusu {
public:
    QString kancaYolu;
    std::function<void()> kanca;
    QByteArray dosyaParcasi(QString k, QString yol, qint64 ofset) override
    {
        if (yol == kancaYolu && kanca)
            std::exchange(kanca, nullptr)();
        return SahteKitapSunucusu::dosyaParcasi(k, yol, ofset);
    }
};

// Sayaçlar başka iş parçacığından da okunur.
class SayacliSahte : public SahteKitapSunucusu {
public:
    std::atomic<int> yuklemeSayisi{0};
    std::atomic<QThread*> cagiran{nullptr};
    YuklemeBaslangici yuklemeBaslat(QString s, qint64 b, QString a, QString c) override
    {
        cagiran = QThread::currentThread();
        ++yuklemeSayisi;
        return SahteKitapSunucusu::yuklemeBaslat(s, b, a, c);
    }
};

KitaplarimKaydi hazirKayit(const QString& kimlik, const QString& ozet, qint64 eklenme = 1)
{
    KitaplarimKaydi k;
    k.kimlik = kimlik;
    k.baslik = u"Deneme"_s;
    k.kaynakBicimi = u"epub"_s;
    k.durum = u"hazir"_s;
    k.paketOzeti = ozet;
    k.eklenme = eklenme;
    return k;
}

// "kelam-kitap" iş parçacığıyla paylaşılan sahte (vekil sınaması): her çağrı ve her bakış kilitli.
class KilitliSahte {
public:
    void ayarla(const std::function<void(SahteKitapSunucusu&)>& f)
    {
        QMutexLocker k(&kilit_);
        f(sahte_);
    }
    template <class F>
    auto al(F&& f)
    {
        QMutexLocker k(&kilit_);
        return f(sahte_);
    }

    class Uc : public Yonlendirici {
    public:
        explicit Uc(KilitliSahte& s) : Yonlendirici(s.sahte_), kilit_(&s.kilit_) {}

    private:
        QMutexLocker<QMutex> kilit_;   // sunucu nesnesi yaşadıkça (iş bitene dek)
    };

private:
    QMutex kilit_;
    SahteKitapSunucusu sahte_;
};

const QString GRUP1 = u"u-11111111111111111111111111111111"_s;
const QString GRUP2 = u"u-22222222222222222222222222222222"_s;
const QString GRUP3 = u"u-33333333333333333333333333333333"_s;

QString sha(const QByteArray& b)
{
    return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex());
}

GrupKitabi grupKitabi(const QString& kimlik, const QByteArray& kapak = {})
{
    GrupKitabi k;
    k.kimlik = kimlik;
    k.baslik = u"Grup Kitabı"_s;
    k.bicim = u"epub"_s;
    k.paylasan = u"Ahmet %1"_s;
    if (!kapak.isEmpty())
        k.kapak = sha(kapak);
    return k;
}

QStringList kimlikler(const QList<QVariant>& sinyal)
{
    QStringList l;
    for (const GrupKitabi& k : sinyal.at(0).value<QList<GrupKitabi>>())
        l << k.kimlik;
    return l;
}

// Önü WebP imzalı ("RIFF....WEBP") boyut baytlık görüntü.
QByteArray webp(int boyut, char dolgu = 'w')
{
    QByteArray b = QByteArrayLiteral("RIFF") + QByteArray(4, '\0') + QByteArrayLiteral("WEBP");
    b.append(QByteArray(qMax(0, boyut - int(b.size())), dolgu));
    return b;
}

QString yerelDurumlar(const QSignalSpy& s, const QString& kitap)
{
    QStringList l;
    for (const QList<QVariant>& a : s)
        if (a.at(0).toString() == kitap)
            l << a.at(1).toString();
    return l.join(u',');
}

} // namespace

class TstKitapServisi : public QObject {
    Q_OBJECT

    QTemporaryDir veri_;
    QTemporaryDir dosyalar_;

    qint64 simdi_ = 1'000'000;   // Gruptan listesinin saati

    QString kok() const { return Kaynaklar::kitaplarimKoku(); }
    QString sayfaKoku() const { return Kaynaklar::sayfaGoruntusuKoku(); }   // veri dizinine bağlı (m5)
    QString veriKoku() const { return veri_.path(); }   // Gruptan önbelleği burada
    // servisKur'un hesabının damgası (sunucu ve belirtecin özeti).
    static QString hesapDamgasi() { return sha((kimlik().sunucu.toString() + u'\n' + kimlik().token).toUtf8()); }

    QString metinDosyasi()
    {
        const QString yol = dosyalar_.filePath(u"kitap.txt"_s);
        QFile f(yol);
        if (!f.open(QIODevice::WriteOnly) || f.write("Merhaba dunya, bu bir deneme kitabidir.") < 1)
            qFatal("sınama dosyası yazılamadı");
        return yol;
    }

    QString rastgeleMetin(const QString& ad, qint64 boyut)
    {
        static char harf = 'a';   // her dosya ayrı içerik
        const QString yol = dosyalar_.filePath(ad);
        QFile f(yol);
        if (!f.open(QIODevice::WriteOnly) || f.write(QByteArray(int(boyut), harf++)) != boyut)
            qFatal("sınama dosyası yazılamadı");
        return yol;
    }

    static QString sirYolu(const QTemporaryDir& d) { return d.filePath(u"sirlar.json"_s); }
    // Kayıtlı hesap (veri servisi kapalıyken): sonraki açılışta kimlik yüklenir.
    static void hesapYaz(const QTemporaryDir& d, const QString& token)
    {
        Depo depo(d.filePath(u"kelam.sqlite"_s));
        DosyaSirDeposu sirlar(sirYolu(d));
        Kimlik k;
        k.sunucu = QUrl(u"http://127.0.0.1:9/"_s);
        k.kullaniciKimligi = k.hesapAdi = u"u1"_s;
        k.sunucuCihazKimligi = u"c1"_s;
        k.cihazAdi = u"PC"_s;
        k.token = token;
        if (!depo.ac() || !HesapDeposu(depo, &sirlar).kaydet(k, 1, OkuyucuAnahtari::uret()))
            qFatal("sınama hesabı yazılamadı");
    }

    static VeriServisi::SunucuKimligi kimlik() { return {QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s}; }

    // cekildi: bu oturumda biten çekme (kimlikle birlikte geçerli; olağan bağlı hesap).
    std::unique_ptr<KitapServisi> servisKur(SahteKitapSunucusu& sahte, int* fabrikaSayisi = nullptr, bool kimlikVar = true,
                                            bool cekildi = true)
    {
        auto s = std::make_unique<KitapServisi>(
            [kimlikVar]() -> std::optional<VeriServisi::SunucuKimligi> {
                return kimlikVar ? std::optional(kimlik()) : std::nullopt;
            });
        s->yoklamaAyarla(10, 5000);
        s->saatAyarla([this] { return simdi_; });
        s->sunucuFabrikasiAyarla([&sahte, fabrikaSayisi](const VeriServisi::SunucuKimligi&) {
            if (fabrikaSayisi)
                ++*fabrikaSayisi;
            return std::make_unique<Yonlendirici>(sahte);
        });
        s->cekmeDurumuAl(kimlikVar && cekildi);
        return s;
    }

    // İnmiş EPUB fikstürünün bir bölümünü siler (eksik) ya da metnini kaydırır.
    void kopyayiBoz(bool eksik) const
    {
        const QString yol = kok() + u'/' + epubKimligi + u"/chunks/1-3.json"_s;
        QFile f(yol);
        if (!f.open(QIODevice::ReadOnly))
            qFatal("kopya yok");
        const QByteArray bozuk = f.readAll().replace("Tablodan", "Tabloden");
        f.close();
        if (eksik ? !QFile::remove(yol) : !(f.open(QIODevice::WriteOnly) && f.write(bozuk) == bozuk.size()))
            qFatal("kopya bozulamadı");
        f.close();
        ortakKulliyat()->kitaplarimUnut(epubKimligi);
    }

    // Denetim I-1: kuyruktaki dosya başlatıldığı hesaba bağlıdır. İki hesaplı servis: her hesabın kendi sunucusu.
    struct IkiHesap {
        OnayliSahte a, b;
        std::optional<VeriServisi::SunucuKimligi> kimlik = kimligi(u"A"_s);
        std::function<void()> okununca;   // servis kimliği okuduktan hemen sonra (iki okuma arasında hesap değişsin)
        std::unique_ptr<KitapServisi> s;
        static VeriServisi::SunucuKimligi kimligi(const QString& hesap, const QString& token = {})
        {
            return {QUrl(u"http://127.0.0.1:9/"_s), token.isEmpty() ? u"tok"_s + hesap : token, hesap};
        }
        IkiHesap()
            : s(std::make_unique<KitapServisi>([this] {
                  const auto okunan = kimlik;
                  if (okununca)
                      okununca();
                  return okunan;
              }))
        {
            s->yoklamaAyarla(10, 5000);
            s->sunucuFabrikasiAyarla([this](const VeriServisi::SunucuKimligi& k) {
                return std::make_unique<Yonlendirici>(k.hesap == u"A" ? a : b);
            });
        }
        void gec(std::optional<VeriServisi::SunucuKimligi> k)
        {
            kimlik = std::move(k);
            s->hesapDegisti();
        }
    };

    // Uçtan uca: gerçek veri ve kitap servisleri (vekiller), sahte eşitleme ve kitap sunucusu. Eklenen EPUB fikstürü iner.
    struct UctanUca {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme{[] { return QDateTime::currentMSecsSinceEpoch(); }};
        SahteEsitlemeSunucusu esitlemeB{[] { return QDateTime::currentMSecsSinceEpoch(); }};   // u2'nin (belirteci "tok-b")
        KilitliSahte sahte;
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        QSignalSpy silinen{vekil, &KitapVekili::kitapSilindi};
        const QString ozet = ozetOku(epubKimligi);

        UctanUca()
        {
            sahte.ayarla([](SahteKitapSunucusu& s) {
                s.fiksturKlasoru = fiksturKlasoru();
                s.paketKimligi = epubKimligi;
            });
            veri->sunucuFabrikasiAyarla([this](const QUrl&, const QString& token) {
                return (token == u"tok-b" ? esitlemeB : esitleme).istemci(token);
            });
            vekil->sunucuFabrikasiAyarla(
                [this](const QUrl&, const QString&) { return std::make_unique<KilitliSahte::Uc>(sahte); });
            Depo depo(depoYolu());
            if (!depo.ac())
                qFatal("depo açılamadı");
            // Kitabın notu ve konumu: hiçbir yolda silinmemeli.
            const QString hlc = Hlc::bicim(QDateTime::currentMSecsSinceEpoch() - 60000, 0, TELEFON);
            for (const QString& k : {epubKimligi, GRUP1})
                depo.yerelYaz(u"not"_s, u"n-"_s + k, QJsonObject{{u"bookId"_s, k}, {u"noteText"_s, u"notum"_s}}, hlc);
            depo.yerelYaz(u"kitap"_s, epubKimligi, QJsonObject{{u"rafta"_s, true}, {u"progress"_s, 0.4}}, hlc);
        }
        ~UctanUca()
        {
            veri->durdur();
            veri->sunucuFabrikasiAyarla({});
            vekil->sunucuFabrikasiAyarla({});
        }
        QString depoYolu() const { return QDir(dizin.path()).filePath(u"kelam.sqlite"_s); }
        bool baslat()
        {
            veri->baslat(dizin.path());
            return QTest::qWaitFor([&] { return veri->hazir() && veri->hesapBelirlendi() && vekil->servisCalisiyor(); }, 5000);
        }
        bool bagla()
        {
            veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-u"_s, u"u1"_s);
            veri->onayVer();
            return QTest::qWaitFor([&] { return vekil->eklenebilir(); }, 5000);
        }
        // Hesap değişir (u1, u2 ya da u3); eşitleme onaysız.
        void gec(const QString& hesap)
        {
            veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), hesap == u"u2" ? u"tok-b"_s : u"tok-"_s + hesap, hesap);
        }
        static QString klasor(const QString& kimlik = epubKimligi) { return Kaynaklar::kitaplarimKoku() + u'/' + kimlik; }
        static QString kenar(const QString& hesap)
        {
            return Kaynaklar::kitaplarimKoku() + u"/.kenar/"_s + anytype::hesap_bagi::etiket(hesap) + u'/' + epubKimligi;
        }
        // Paketin kimin kopyası olduğu (denetimi etkilemeyen ek dosya).
        static void damgala(const QString& kim)
        {
            QFile f(klasor() + u"/sahip.txt"_s);
            if (!f.open(QIODevice::WriteOnly) || f.write(kim.toUtf8()) < 1)
                qFatal("paket damgalanamadı");
        }
        static QString damga(const QString& yol = klasor())
        {
            QFile f(yol + u"/sahip.txt"_s);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        }
        // Kitap bu hesapta hiçbir yerde yok: kart, külliyat (okuma, arama, bağlantı), kökteki izler.
        bool gorunmuyor() const
        {
            return kart(epubKimligi).isEmpty() && veri->kitaplarim().isEmpty() && !ortakKulliyat()->kitap(epubKimligi)
                   && !QFileInfo::exists(klasor()) && !QFileInfo::exists(Kaynaklar::kitaplarimKoku() + u"/.eski-"_s + epubKimligi);
        }
        // u1'in inmiş kitabı; eşitleme her cihazda kapatılmış: bu bilgisayardaki son kopya.
        bool sonKopya()
        {
            if (!baslat() || !bagla())
                return false;
            sunucuda(epubKimligi, ozet);
            if (!esitleyip([&] { return okunur(epubKimligi); }))
                return false;
            damgala(u"A"_s);
            veri->onayiGeriAl();
            return QTest::qWaitFor([&] { return !vekil->eklenebilir(); }, 5000) && !esitleme.kayit(u"kitaplarim"_s, epubKimligi);
        }
        bool sonKopyaDondu()
        {
            return QTest::qWaitFor([&] {
                return isaretli(epubKimligi) && okunur(epubKimligi) && damga() == u"A" && !QFileInfo::exists(kenar(u"u1"_s));
            }, 5000) && paketVar();
        }
        void sunucuda(const QString& kimlik, const QString& paketOzeti, bool silindi = false,
                      qint64 ms = QDateTime::currentMSecsSinceEpoch())
        {
            const QJsonObject doc{{u"durum"_s, u"hazir"_s}, {u"title"_s, u"Ad"_s}, {u"kaynakBicimi"_s, u"epub"_s},
                                  {u"paketOzeti"_s, paketOzeti}, {u"eklenme"_s, qint64(5)}};
            esitleme.telefonYazar(u"kitaplarim"_s, kimlik, silindi ? std::nullopt : std::optional(doc),
                                  Hlc::bicim(ms, 0, TELEFON));
        }
        QVariantMap kart(const QString& kimlik) const
        {
            for (const QVariant& k : vekil->kitaplar())
                if (k.toMap().value(u"kimlik"_s).toString() == kimlik)
                    return k.toMap();
            return {};
        }
        // Kart kayit bekleyene dek eşitler.
        bool esitleyip(const std::function<bool()>& kosul)
        {
            for (int i = 0; i < 25; ++i) {
                if (kosul())
                    return true;
                veri->esitle(u"sinama"_s);
                if (QTest::qWaitFor(kosul, 200))
                    return true;
            }
            return false;
        }
        bool okunur(const QString& kimlik) const { return kart(kimlik).value(u"acilabilir"_s).toBool(); }
        bool isaretli(const QString& kimlik) const { return kart(kimlik).value(u"yalnizBurada"_s).toBool(); }
        static bool paketVar()
        {
            return QFile::exists(Kaynaklar::kitaplarimKoku() + u'/' + epubKimligi + u"/book.json"_s)
                   && ortakKulliyat()->kitap(epubKimligi).has_value();
        }
        // Veri servisi dururken: notlar ve konum canlı; bu cihaz sunucuya hiçbir silme göndermedi.
        QString verilerYerinde()
        {
            veri->durdur();
            Depo depo(depoYolu());
            if (!depo.ac())
                return u"depo açılamadı"_s;
            const auto canli = [&](const QString& ns, const QString& key) {
                const auto k = depo.kayit(ns, key);
                return k && !k->silindi && k->doc;
            };
            if (!canli(u"not"_s, u"n-"_s + epubKimligi) || !canli(u"not"_s, u"n-"_s + GRUP1))
                return u"not gitti"_s;
            if (!canli(u"kitap"_s, epubKimligi))
                return u"konum gitti"_s;
            for (const auto& paket : esitleme.gonderilenler())
                for (const GidenDegisiklik& d : paket)
                    if (d.silindi || !d.doc || d.ns == u"kitaplarim")
                        return u"sunucuya silme gitti: "_s + d.ns;
            return {};
        }
    };

private slots:
    void initTestCase()
    {
        QVERIFY(veri_.isValid() && dosyalar_.isValid());
        // ortakKulliyat() kitaplarım kökünü ilk çağrıda bir kez okur: önce ayarlanır.
        qputenv("KELAM_VERI_DIZINI", veri_.path().toUtf8());
        // Sınama doğrudan koşulsa da kullanıcının ayar dosyasına yazılmaz (Ayarlar::ornek() ilk kullanımda açar).
        qputenv("KELAM_AYAR_DOSYASI", veri_.filePath(u"sinama-ayar.ini"_s).toUtf8());
        // Sayfa görüntüsü önbelleği (servis kurulurken okunur): kullanıcının önbelleğine yazılmaz.
        qputenv("KELAM_ONBELLEK_DIZINI", veri_.filePath(u"onbellek"_s).toUtf8());
        qRegisterMetaType<QList<kelam::KitaplarimKaydi>>();
    }

    void init()
    {
        QDir(kok()).removeRecursively();
        QDir(sayfaKoku()).removeRecursively();
        GrupOnbellegi(veriKoku()).sil();
    }

    // K26/EKSIK sınırı (Android EksikSayaci): aynı özet üç kez eksik çıkarsa bir daha inmez; yeniden başlatmada da.
    void eksik_paket_uc_kezden_sonra_inmez()
    {
        EksikSahte sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const QString ozet = sahte.paket(epubKimligi).paketOzeti;
        const QString sayac = kok() + u"/.eksik-"_s + epubKimligi;
        sahte.paketIstekleri = 0;
        {
            const auto s = servisKur(sahte);
            s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
            QCOMPARE(sahte.paketIstekleri, 1);
            s->yenidenDene();
            QCOMPARE(sahte.paketIstekleri, 2);
        }
        const auto s = servisKur(sahte);   // sayı oturumlar arasında kalır
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QCOMPARE(sahte.paketIstekleri, 3);
        QCOMPARE(hata.size(), 1);
        for (int i = 0; i < 3; ++i)
            s->yenidenDene();
        QCOMPARE(sahte.paketIstekleri, 3);
        QCOMPARE(hata.size(), 1);          // her döngüde yeniden bildirilmez
        QVERIFY2(yerelDurumlar(yerel, epubKimligi).endsWith(u"hata"_s), qPrintable(yerelDurumlar(yerel, epubKimligi)));

        // Açılışta eşitleme kapalıyken de "İndirilecek" değil "hata" görünür.
        const auto kapali = servisKur(sahte, nullptr, false);
        QSignalSpy kapaliYerel(kapali.get(), &KitapServisi::yerelDegisti);
        kapali->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QCOMPARE(yerelDurumlar(kapaliYerel, epubKimligi), u"hata"_s);

        // Uygulamanın yeni sürümü eksiği giderebilir: sayı baştan başlar.
        QFile f(sayac);
        QVERIFY(f.open(QIODevice::ReadWrite));
        const QByteArray icerik = f.readAll();
        QCOMPARE(icerik, ozet.toLatin1() + " 3 " + surum().toLatin1());
        f.resize(0);
        f.seek(0);
        f.write(ozet.toLatin1() + " 3 0.0.1");
        f.close();
        s->yenidenDene();
        QCOMPARE(sahte.paketIstekleri, 4);

        // Yeni özet (yeniden dönüştürme) iner; başarılı kurulum sayacı siler.
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(ozet.toLatin1() + " 3 " + surum().toLatin1());
        f.close();
        sahte.duzeldi = true;
        s->kayitlarDegisti({hazirKayit(epubKimligi, sahte.SahteKitapSunucusu::paket(epubKimligi).paketOzeti)});
        QCOMPARE(sahte.paketIstekleri, 5);
        QVERIFY2(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s), "yeni paket açılır");
        QVERIFY(!QFile::exists(sayac));
    }

    // Kitap silinince sayaç da gider.
    void eksik_sayaci_kitapla_silinir()
    {
        EksikSahte sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        s->kayitlarDegisti({hazirKayit(epubKimligi, sahte.paket(epubKimligi).paketOzeti)});
        QVERIFY(QFile::exists(kok() + u"/.eksik-"_s + epubKimligi));
        s->sil(epubKimligi);
        QVERIFY(!QFile::exists(kok() + u"/.eksik-"_s + epubKimligi));
    }

    void onay_gerekince_sorar_sonra_yukler()
    {
        OnayliSahte sahte;
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        const QString yol = metinDosyasi();
        s->ekle(yol);
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(sorulan.first().at(0).toString(), yol);
        QCOMPARE(eklendi.size(), 0);
        QCOMPARE(sahte.yuklemeIstekleri, 0);   // onaydan önce dosya adı, özet ve boyut bile gitmez
        const QString ikinci = rastgeleMetin(u"ikinci.txt"_s, 100);
        s->ekle(ikinci);
        QCOMPARE(sahte.yuklemeIstekleri, 0);

        s->onayVer(true);
        QCOMPARE(sahte.onayCagrilari, 1);
        QVERIFY(sahte.sonOnay);
        QCOMPARE(sorulan.size(), 1);   // yeniden sorulmaz
        QCOMPARE(eklendi.size(), 2);   // bekleyen iki dosya da
        QCOMPARE(sahte.yuklemeIstekleri, 2);
        QVERIFY(eklendi.first().at(0).toString().startsWith(u"u-"_s));
    }

    void onay_reddedilirse_yuklenmez()
    {
        OnayliSahte sahte;
        const auto s = servisKur(sahte);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        s->ekle(metinDosyasi());
        s->onayVer(false);
        QCOMPARE(sahte.onayCagrilari, 0);
        QCOMPARE(eklendi.size(), 0);
        QCOMPARE(bosaldi.size(), 1);
    }

    // Bilinen onay yinelenen eklemelerde sunucuya sorulmaz; hesap (belirteç) değişince yeniden sorulur.
    // Kuyruk boşken gelen her eklemede onay sunucuya sorulur; kuyruk doluyken eklenen dosya o turun yanıtını kullanır.
    // Hesap (belirteç) değişince de yeniden sorulur.
    void onay_her_yeni_eklemede_sorulur()
    {
        OnayliSahte sahte;
        sahte.onayli = true;
        QString token = u"bir"_s;
        KitapServisi s([&token]() -> std::optional<VeriServisi::SunucuKimligi> {
            return VeriServisi::SunucuKimligi{QUrl(u"http://127.0.0.1:9/"_s), token};
        });
        s.sunucuFabrikasiAyarla(
            [&sahte](const VeriServisi::SunucuKimligi&) { return std::make_unique<Yonlendirici>(sahte); });
        QSignalSpy sorulan(&s, &KitapServisi::onayGerekli);
        QSignalSpy eklendi(&s, &KitapServisi::eklendi);
        const QString b2 = rastgeleMetin(u"b2.txt"_s, 100);
        bool eklendiMi = false;
        const auto b = connect(&s, &KitapServisi::ekleniyor, &s, [&](const QString& ad, double) {
            if (ad == u"b1.txt" && !std::exchange(eklendiMi, true))
                s.ekle(b2);   // b1 yüklenirken: kuyruk dolu
        });
        s.ekle(rastgeleMetin(u"b1.txt"_s, 100));
        disconnect(b);
        QCOMPARE(eklendi.size(), 2);
        QCOMPARE(sahte.onaySorgulari, 1);

        s.ekle(rastgeleMetin(u"b3.txt"_s, 100));   // yeni tur
        QCOMPARE(eklendi.size(), 3);
        QCOMPARE(sahte.onaySorgulari, 2);

        token = u"iki"_s;
        sahte.onayli = false;
        sahte.yuklemeIstekleri = 0;
        s.ekle(rastgeleMetin(u"b4.txt"_s, 100));
        QCOMPARE(sahte.onaySorgulari, 3);
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(sahte.yuklemeIstekleri, 0);
    }

    void bekleyen_dosya_baska_hesaba_gitmez()
    {
        IkiHesap o;
        o.a.onayli = o.b.onayli = true;
        QSignalSpy eklendi(o.s.get(), &KitapServisi::eklendi), hata(o.s.get(), &KitapServisi::hata),
            bosaldi(o.s.get(), &KitapServisi::kuyrukBosaldi), ekleniyor(o.s.get(), &KitapServisi::ekleniyor);
        const QString ikinci = rastgeleMetin(u"i2.txt"_s, 100);
        bool gecti = false;
        connect(o.s.get(), &KitapServisi::ekleniyor, o.s.get(), [&](const QString&, double oran) {
            if (oran > 0 && !std::exchange(gecti, true)) {   // ilk dosya yüklenirken çıkış, sonra B
                o.s->ekle(ikinci);
                o.gec(std::nullopt);
                o.gec(IkiHesap::kimligi(u"B"_s));
            }
        });
        o.s->ekle(rastgeleMetin(u"i1.txt"_s, 100));
        QVERIFY(gecti);
        QCOMPARE(o.a.yuklemeIstekleri, 1);
        QCOMPARE(o.b.cagriSayisi, 0);    // B'ye tek istek çıkmadı
        QCOMPARE(eklendi.size(), 0);     // A'nın kitabı B'nin ekranında söylenmez
        QCOMPARE(hata.size(), 0);
        QCOMPARE(bosaldi.size(), 1);
        for (const auto& e : ekleniyor)
            QCOMPARE(e.at(0).toString(), u"i1.txt"_s);

        // B'nin kendi eklemesi olağan; A dönünce (yeni belirteçle) bekletilen sürer.
        o.s->ekle(rastgeleMetin(u"i3.txt"_s, 100));
        QCOMPARE(o.b.yuklemeIstekleri, 1);
        QCOMPARE(eklendi.size(), 1);
        o.gec(IkiHesap::kimligi(u"A"_s, u"tok-yeni"_s));
        QCOMPARE(o.a.yuklemeIstekleri, 2);
        QCOMPARE(o.b.yuklemeIstekleri, 1);
        QCOMPARE(eklendi.size(), 2);
        QVERIFY(QFileInfo::exists(ikinci));
    }

    // Hesap değişirken kesilen yüklemenin hatası (dosya adıyla) yeni hesaba söylenmez; sahibi dönünce yeniden denenir.
    void hesap_degisirken_dusen_yukleme_bekler_data()
    {
        QTest::addColumn<bool>("onaysiz");
        QTest::newRow("onay geri çekilmiş") << true;
        QTest::newRow("ağ hatası") << false;
    }

    void hesap_degisirken_dusen_yukleme_bekler()
    {
        QFETCH(bool, onaysiz);
        IkiHesap o;
        o.a.onayli = true;
        QSignalSpy eklendi(o.s.get(), &KitapServisi::eklendi), hata(o.s.get(), &KitapServisi::hata);
        bool gecti = false;
        connect(o.s.get(), &KitapServisi::ekleniyor, o.s.get(), [&] {
            if (!std::exchange(gecti, true)) {   // istek çıkmadan
                (onaysiz ? o.a.onayli : o.a.ulasilamaz) = !onaysiz;
                o.gec(IkiHesap::kimligi(u"B"_s));
            }
        });
        QSignalSpy sorulan(o.s.get(), &KitapServisi::onayGerekli);
        o.s->ekle(rastgeleMetin(u"d1.txt"_s, 100));
        QCOMPARE(hata.size(), 0);
        QCOMPARE(sorulan.size(), 0);   // onay sorusu A'nındır
        QCOMPARE(o.b.cagriSayisi, 0);
        o.a.onayli = true;
        o.a.ulasilamaz = false;
        o.gec(IkiHesap::kimligi(u"A"_s));
        QCOMPARE(eklendi.size(), 1);
    }

    void onay_bekleyen_dosya_baska_hesabin_onayiyla_gitmez()
    {
        IkiHesap o;
        o.b.onayli = true;
        QSignalSpy sorulan(o.s.get(), &KitapServisi::onayGerekli), eklendi(o.s.get(), &KitapServisi::eklendi),
            bosaldi(o.s.get(), &KitapServisi::kuyrukBosaldi);
        o.s->ekle(rastgeleMetin(u"o1.txt"_s, 100));
        QCOMPARE(sorulan.size(), 1);
        o.gec(IkiHesap::kimligi(u"B"_s));
        QCOMPARE(bosaldi.size(), 1);
        o.s->onayVer(true);   // açık kalan pencerenin yanıtı
        QCOMPARE(o.b.cagriSayisi, 0);
        QCOMPARE(o.b.onayCagrilari, 0);
        QCOMPARE(eklendi.size(), 0);
        o.gec(IkiHesap::kimligi(u"A"_s));
        QCOMPARE(sorulan.size(), 2);
        o.s->onayVer(true);
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(o.a.onayCagrilari, 1);
    }

    // Denetim m-2: "Kabul et" ile onay isteği arasında hesap değişirse onay yeni hesabın adına yazılmaz; dosya sahibini
    // bekler.
    void onay_verilirken_hesap_degisirse_yeni_hesaba_yazilmaz()
    {
        IkiHesap o;
        QSignalSpy sorulan(o.s.get(), &KitapServisi::onayGerekli), eklendi(o.s.get(), &KitapServisi::eklendi);
        o.s->ekle(rastgeleMetin(u"m2.txt"_s, 100));
        QCOMPARE(sorulan.size(), 1);
        o.okununca = [&] {
            o.okununca = nullptr;
            o.kimlik = IkiHesap::kimligi(u"B"_s);
        };
        o.s->onayVer(true);
        QCOMPARE(o.b.onayCagrilari, 0);
        QCOMPARE(o.b.cagriSayisi, 0);
        QCOMPARE(eklendi.size(), 0);
        o.gec(IkiHesap::kimligi(u"A"_s));
        QCOMPARE(sorulan.size(), 2);
        o.s->onayVer(true);
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(o.a.onayCagrilari, 1);
    }

    // Eşitleme kuyruk sürerken kapanır: sıradaki geçici paket silinmez, aynı hesap açınca eklenir. Hazırlandığı hesap
    // artık bağlı değilse kuyruğa girerken de bekletilir.
    void esitleme_kapaninca_kuyruk_bekler()
    {
        IkiHesap o;
        o.a.onayli = o.b.onayli = true;
        QSignalSpy eklendi(o.s.get(), &KitapServisi::eklendi), hata(o.s.get(), &KitapServisi::hata);
        const auto paket = [&](const QString& is) {
            const QString yol = baglanti::geciciKok() + u'/' + is + u"/Yazı.textpack"_s;
            QDir().mkpath(QFileInfo(yol).path());
            QFile f(yol);
            if (!f.open(QIODevice::WriteOnly) || f.write(baglanti::textpackYaz(u"# B\n\nM."_s, {}, u"B"_s, {})) <= 0)
                qFatal("paket yazılamadı");
            return yol;
        };
        const QString ikinci = paket(u"h-1"_s), ucuncu = paket(u"h-2"_s);
        bool gecti = false;
        connect(o.s.get(), &KitapServisi::ekleniyor, o.s.get(), [&](const QString&, double oran) {
            if (oran > 0 && !std::exchange(gecti, true)) {
                o.s->geciciEkle(ikinci);
                o.gec(std::nullopt);
            }
        });
        o.s->ekle(rastgeleMetin(u"k1.txt"_s, 100));
        QVERIFY(QFileInfo::exists(ikinci));
        QCOMPARE(hata.size(), 0);
        o.gec(IkiHesap::kimligi(u"B"_s));
        o.s->geciciEkle(ucuncu, IkiHesap::kimligi(u"A"_s).sahip());
        QCOMPARE(o.b.cagriSayisi, 0);
        QVERIFY(QFileInfo::exists(ucuncu));
        o.gec(IkiHesap::kimligi(u"A"_s));
        QCOMPARE(eklendi.size(), 2);
        QCOMPARE(o.b.cagriSayisi, 0);
        QVERIFY(!QFileInfo::exists(ikinci));   // iş bitti: geçici paket silindi
        QVERIFY(!QFileInfo::exists(ucuncu));
    }

    // Onay başka cihazdan geri çekilmiş: yükleme isteği çıkmadan pencere açılır, kabulden sonra dosya yüklenir.
    void baska_cihazdan_geri_cekilen_onay_yeniden_sorulur()
    {
        OnayliSahte sahte;
        sahte.onayli = true;
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->ekle(rastgeleMetin(u"g1.txt"_s, 100));
        QCOMPARE(eklendi.size(), 1);
        sahte.onayli = false;
        const int istekler = sahte.yuklemeIstekleri;
        s->ekle(rastgeleMetin(u"g2.txt"_s, 100));
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(sahte.yuklemeIstekleri, istekler);   // dosya adı, özet ve boyut gitmedi
        s->onayVer(false);
        s->ekle(rastgeleMetin(u"g3.txt"_s, 100));
        QCOMPARE(sorulan.size(), 2);
        QCOMPARE(sahte.yuklemeIstekleri, istekler);
        s->onayVer(true);
        QCOMPARE(eklendi.size(), 2);
        QCOMPARE(hata.size(), 0);
    }

    // Onay sorulduktan hemen sonra geri çekilirse sunucunun onay hatası pencereyi yine açar.
    void yukleme_sirasinda_onay_hatasi_yeniden_sorar()
    {
        struct : OnayliSahte {
            OnayDurumu onayDurumu() override
            {
                OnayDurumu d = OnayliSahte::onayDurumu();
                d.kabul = true;   // GET'ten sonra geri çekildi
                return d;
            }
        } sahte;
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->ekle(rastgeleMetin(u"y1.txt"_s, 100));
        QCOMPARE(sorulan.size(), 1);
        s->onayVer(true);
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(hata.size(), 0);
    }

    void onay_sorgulanamazsa_yuklenmez()
    {
        OnayliSahte sahte;
        sahte.ulasilamaz = true;
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        s->ekle(metinDosyasi());
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), u"kitap.txt: "_s + M::SUNUCUYA_ULASILAMADI);   // ad yalnız ekranda
        QCOMPARE(sorulan.size(), 0);
        QCOMPARE(bosaldi.size(), 1);
        QCOMPARE(sahte.yuklemeIstekleri, 0);
    }

    // Eklenemeyecek dosya için onay da sorulmaz.
    void eklenemeyen_dosya_icin_onay_sorulmaz()
    {
        OnayliSahte sahte;
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->ekle(rastgeleMetin(u"k.mobi"_s, 100));   // PDF'in reddi: pdf_sunucuya_gitmez
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), u"k.mobi: "_s + M::BICIM_DESTEKLENMIYOR);
        QCOMPARE(sorulan.size(), 0);
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    // İptal, sunucudaki yarım oturumu kapatır: kullanıcı başına oturum sınırı (3) dolmaz, dördüncü dosya yüklenir.
    void iptal_sunucudaki_oturumu_kapatir()
    {
        SahteKitapSunucusu sahte;
        sahte.oturumAzami = 3;
        const auto s = servisKur(sahte);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        {
            const auto b = connect(s.get(), &KitapServisi::ekleniyor, s.get(), [&](const QString&, double oran) {
                if (oran > 0)
                    s->iptalEt();
            });
            for (int i = 0; i < 3; ++i) {
                s->ekle(rastgeleMetin(u"i%1.txt"_s.arg(i), 5 << 20));
                QCOMPARE(bosaldi.size(), i + 1);
                QCOMPARE(sahte.iptalIstekleri.size(), i + 1);
                QVERIFY(sahte.acikOturumlar.isEmpty());
            }
            disconnect(b);
        }
        QCOMPARE(eklendi.size(), 0);
        s->ekle(rastgeleMetin(u"i4.txt"_s, 5 << 20));
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(sahte.iptalIstekleri.size(), 3);   // biten yükleme kapatılmaz
        QCOMPARE(hata.size(), 0);
    }

    // Kapatma isteği gidemezse sessiz; ağ hatasında ve uygulama kapanırken oturum kalır (aynı dosya kaldığı yerden
    // sürer).
    void oturum_kapatilamazsa_sessiz_kapanista_kalir()
    {
        SahteKitapSunucusu sahte;
        sahte.iptaleUlasilamaz = true;
        {
            const auto s = servisKur(sahte);
            QSignalSpy hata(s.get(), &KitapServisi::hata);
            connect(s.get(), &KitapServisi::ekleniyor, s.get(), [&](const QString&, double oran) {
                if (oran > 0)
                    s->iptalEt();
            });
            s->ekle(rastgeleMetin(u"k1.txt"_s, 5 << 20));
            QCOMPARE(sahte.iptalIstekleri.size(), 1);
            QCOMPARE(hata.size(), 0);
        }
        const auto s = servisKur(sahte);
        connect(s.get(), &KitapServisi::ekleniyor, s.get(), [&](const QString&, double oran) {
            if (oran > 0)
                s->kapat();
        });
        s->ekle(rastgeleMetin(u"k2.txt"_s, 5 << 20));
        QCOMPARE(sahte.iptalIstekleri.size(), 1);
        QCOMPARE(sahte.acikOturumlar.size(), 2);
    }

    // İptal 404 alırsa son parça önce işlenmiş olabilir: hata sayılmaz, eşitleme istenir (kitap eklendiyse rafa
    // gelsin).
    void iptal_404_alirsa_esitleme_istenir_data()
    {
        QTest::addColumn<bool>("islendi");
        QTest::newRow("son parça önce işlendi (404)") << true;
        QTest::newRow("oturum kapandı (200)") << false;
    }
    void iptal_404_alirsa_esitleme_istenir()
    {
        QFETCH(bool, islendi);
        // Son parça sunucuda işlenir ama yanıtı, iptal açık isteği kestiğinden gelmez.
        struct Kesilen : SahteKitapSunucusu {
            bool islendi = false;
            std::function<void()> iptalEt;
            ParcaSonucu parcaGonder(QString y, qint64 o, QByteArray p) override
            {
                if (islendi)
                    SahteKitapSunucusu::parcaGonder(y, o, p);
                iptalEt();
                throw KitapHatasi(u"ag"_s, M::SUNUCUYA_ULASILAMADI);
            }
        } sahte;
        sahte.islendi = islendi;
        const auto s = servisKur(sahte);
        sahte.iptalEt = [&] { s->iptalEt(); };
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy istek(s.get(), &KitapServisi::esitlemeIstendi);
        s->ekle(rastgeleMetin(u"son%1.txt"_s.arg(islendi), 100));
        QCOMPARE(sahte.iptalIstekleri.size(), 1);
        QCOMPARE(hata.size(), 0);
        QCOMPARE(istek.size(), islendi ? 1 : 0);
    }

    // "Aslını indir…" ilerlemesini bildirir; şeritteki İptal onu durdurur (hedefteki dosya yazılmaz).
    void asil_indirme_ilerler_ve_iptal_edilir()
    {
        struct : SahteKitapSunucusu {
            std::function<void()> kanca;
            QByteArray asilParcasi(QString k, qint64 o) override
            {
                if (kanca)
                    std::exchange(kanca, nullptr)();
                return SahteKitapSunucusu::asilParcasi(k, o);
            }
        } sahte;
        sahte.asil = QByteArray(5 << 20, 'a');
        const QString asil = asilKimligi(sahte.asil);   // A1 m7: inen dosya kimliğe göre doğrulanır
        const auto s = servisKur(sahte);
        QSignalSpy indi(s.get(), &KitapServisi::asilIndirildi);
        QSignalSpy iniyor(s.get(), &KitapServisi::asilIniyor);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        const QString hedef = dosyalar_.filePath(u"Bahçe.epub"_s);
        s->asliniIndir(asil, hedef);
        QCOMPARE(indi.size(), 1);
        QCOMPARE(QFileInfo(hedef).size(), sahte.asil.size());
        QVERIFY(iniyor.size() >= 2);
        QCOMPARE(iniyor.first().at(0).toString(), u"Bahçe.epub"_s);
        QCOMPARE(iniyor.last().at(1).toDouble(), 1.0);
        QCOMPARE(bosaldi.size(), 1);   // şerit kapanır

        const QString ikinci = dosyalar_.filePath(u"İkinci.epub"_s);
        sahte.kanca = [&] { s->iptalEt(KitapServisi::Gorunen::AsilIndirme); };
        s->asliniIndir(asil, ikinci);
        QCOMPARE(indi.size(), 1);
        QVERIFY(!QFileInfo::exists(ikinci));
        QCOMPARE(hata.size(), 0);   // iptal hata değildir
        QCOMPARE(bosaldi.size(), 2);
    }

    // İptal yalnız şeritte görünen işi keser: asıl indirme sürerken eklenen kitap yüklenir.
    void asil_indirme_iptali_eklemeyi_dusurmez()
    {
        struct : SahteKitapSunucusu {
            std::function<void()> kanca;
            QByteArray asilParcasi(QString k, qint64 o) override
            {
                if (kanca)
                    std::exchange(kanca, nullptr)();
                return SahteKitapSunucusu::asilParcasi(k, o);
            }
        } sahte;
        sahte.asil = QByteArray(5 << 20, 'a');
        const auto s = servisKur(sahte);
        QSignalSpy indi(s.get(), &KitapServisi::asilIndirildi);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        const QString kitap = rastgeleMetin(u"sirada.txt"_s, 100);
        sahte.kanca = [&] {
            s->ekle(kitap);   // indirme sürerken eklendi, kuyrukta
            s->iptalEt(KitapServisi::Gorunen::AsilIndirme);
        };
        const QString hedef = dosyalar_.filePath(u"kesilen.epub"_s);
        s->asliniIndir(epubKimligi, hedef);
        QCOMPARE(indi.size(), 0);
        QVERIFY(!QFileInfo::exists(hedef));
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(hata.size(), 0);
        QCOMPARE(bosaldi.size(), 1);
    }

    // Yükleme şeritteyken basılan İptal sırada bekleyen "Aslını indir…"i düşürmez.
    void yukleme_iptali_asil_indirmeyi_dusurmez()
    {
        SahteKitapSunucusu sahte;
        sahte.asil = QByteArray(1000, 'a');
        const QString asil = asilKimligi(sahte.asil);
        const auto s = servisKur(sahte);
        QSignalSpy indi(s.get(), &KitapServisi::asilIndirildi);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        const QString hedef = dosyalar_.filePath(u"bekleyen.epub"_s);
        bool bir = false;
        connect(s.get(), &KitapServisi::ekleniyor, s.get(), [&](const QString&, double oran) {
            if (oran > 0 && !std::exchange(bir, true)) {
                s->asliniIndir(asil, hedef);
                s->iptalEt();   // şeritte yükleme görünüyor
            }
        });
        s->ekle(rastgeleMetin(u"kesilen.txt"_s, 5 << 20));
        QCOMPARE(eklendi.size(), 0);
        QCOMPARE(indi.size(), 1);
        QCOMPARE(QFileInfo(hedef).size(), sahte.asil.size());
        QCOMPARE(hata.size(), 0);
    }

    // Servis görünmeyen bir işle (paket indirme) meşgulken sırasını bekleyen asıl indirmenin İptal'i yok sayılmaz:
    // hiç başlamaz, dosya yazılmaz, "kaydedildi" denmez; şerit kapanır.
    void sirasini_bekleyen_asil_indirme_iptal_edilir()
    {
        struct : SahteKitapSunucusu {
            std::function<void()> kanca;
            int asilIstekleri = 0;
            QByteArray dosyaParcasi(QString k, QString y, qint64 o) override
            {
                if (kanca)
                    std::exchange(kanca, nullptr)();
                return SahteKitapSunucusu::dosyaParcasi(k, y, o);
            }
            QByteArray asilParcasi(QString k, qint64 o) override
            {
                ++asilIstekleri;
                return SahteKitapSunucusu::asilParcasi(k, o);
            }
        } sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        sahte.asil = QByteArray(1000, 'a');
        const auto s = servisKur(sahte);
        QSignalSpy indi(s.get(), &KitapServisi::asilIndirildi);
        QSignalSpy iniyor(s.get(), &KitapServisi::asilIniyor);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        const QString hedef = dosyalar_.filePath(u"beklerken.epub"_s);
        sahte.kanca = [&] {
            s->asliniIndir(epubKimligi, hedef);
            s->iptalEt(KitapServisi::Gorunen::AsilIndirme);
        };
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozetOku(epubKimligi))});
        QVERIFY(!sahte.kanca);   // paket indirmesi sırasında istendi
        QCOMPARE(sahte.asilIstekleri, 0);
        QCOMPARE(iniyor.size(), 0);
        QCOMPARE(indi.size(), 0);
        QVERIFY(!QFileInfo::exists(hedef));
        QCOMPARE(hata.size(), 0);
        QCOMPARE(bosaldi.size(), 1);
    }

    // Ayarlar'daki geri çekme: sunucuya onay(false), ardından durum ve eşitleme (mezarlar gelsin). Penceredeki "Vazgeç"
    // (onayVer(false)) ise sunucuya hiç gitmez: yanlışlıkla bütün kitapları sildirmesin.
    void onay_geri_cekilir()
    {
        OnayliSahte sahte;
        sahte.onayli = true;
        const auto s = servisKur(sahte);
        QSignalSpy durum(s.get(), &KitapServisi::onayDurumu);
        QSignalSpy istek(s.get(), &KitapServisi::esitlemeIstendi);
        s->onayVer(false);
        QCOMPARE(sahte.cagriSayisi, 0);
        s->onayiGeriCek();
        QCOMPARE(sahte.onayCagrilari, 1);
        QVERIFY(!sahte.sonOnay);
        QCOMPARE(durum.size(), 1);
        QCOMPARE(durum.last().at(1).toBool(), false);
        QCOMPARE(istek.size(), 1);

        // Kimlik yoksa hata; onay olduğu gibi kalır.
        const auto s2 = servisKur(sahte, nullptr, false);
        QSignalSpy hata(s2.get(), &KitapServisi::hata);
        s2->onayiGeriCek();
        QCOMPARE(hata.size(), 1);
        QCOMPARE(sahte.onayCagrilari, 1);
    }

    void esitleme_kapaliyken_ekleme_yok()
    {
        SahteKitapSunucusu sahte;
        int fabrika = 0;
        const auto s = servisKur(sahte, &fabrika, false);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->ekle(metinDosyasi());
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), M::ESITLEME_KAPALI);
        QCOMPARE(sahte.cagriSayisi, 0);
        QCOMPARE(fabrika, 0);
    }

    void donusturme_bitince_esitleme_ister()
    {
        DonusenSahte sahte;
        const auto s = servisKur(sahte);
        QSignalSpy istek(s.get(), &KitapServisi::esitlemeIstendi);
        s->ekle(metinDosyasi());
        QCOMPARE(istek.size(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(istek.size(), 2, 5000);
        QCOMPARE(sahte.durumCagrilari, 2);   // iki yoklama: donusturuluyor, hazir
        QTest::qWait(80);
        QCOMPARE(istek.size(), 2);   // yoklama durdu
        QCOMPARE(sahte.durumCagrilari, 2);
    }

    void kayit_gelince_indirir_ve_hazir()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        const QString ozet = ozetOku(epubKimligi);
        QVERIFY(!ozet.isEmpty());
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        const QString d = yerelDurumlar(yerel, epubKimligi);
        QVERIFY2(d.startsWith(u"indiriliyor"_s) && d.endsWith(u",hazir"_s), qPrintable(d));
        QVERIFY(ortakKulliyat()->kitap(epubKimligi).has_value());

        // Aynı kayıt yeniden gelirse yeniden inmez.
        const int dosyaSayisi = sahte.istenenDosyalar.size();
        QVERIFY(dosyaSayisi > 0);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QCOMPARE(sahte.istenenDosyalar.size(), dosyaSayisi);
    }

    // R14: hazır bir yerel paket yeni özetle değiştirilince kitapGuncellendi (yalnız değişimde, ilk indirmede değil); aynı
    // özet yeniden gelince yok. Yeni paket okunamasa (güncelle) da eski kopya gitmiştir: açık kitap kapanmalı.
    void hazir_paket_degisince_kitap_guncellendi()
    {
        const QString kimlik = u"u-435a4425b1fe4c9fa0a42dd99a1a8b20"_s;   // v1 ve v2 fikstüründe aynı kimlik
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = kimlik;
        const auto s = servisKur(sahte);
        QSignalSpy guncellendi(s.get(), &KitapServisi::kitapGuncellendi);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        s->kayitlarDegisti({hazirKayit(kimlik, ozetOku(kimlik))});
        QVERIFY(yerelDurumlar(yerel, kimlik).endsWith(u",hazir"_s));
        QCOMPARE(guncellendi.size(), 0);
        s->kayitlarDegisti({hazirKayit(kimlik, ozetOku(kimlik))});
        QCOMPARE(guncellendi.size(), 0);

        sahte.fiksturKlasoru = qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s;
        const QString yeni = sahte.paket(kimlik).paketOzeti;
        QVERIFY(!yeni.isEmpty() && yeni != ozetOku(kimlik));
        yerel.clear();
        s->kayitlarDegisti({hazirKayit(kimlik, yeni)});
        QVERIFY2(yerelDurumlar(yerel, kimlik).endsWith(u",hazir"_s), qPrintable(yerelDurumlar(yerel, kimlik)));
        QCOMPARE(guncellendi.size(), 1);
        QCOMPARE(guncellendi.first().first().toString(), kimlik);
        QCOMPARE(yerelPaketOzeti(kok(), kimlik), yeni);
        s->kayitlarDegisti({hazirKayit(kimlik, yeni)});
        QCOMPARE(guncellendi.size(), 1);
    }

    void donusturuluyor_kaydi_indirilmez()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        k.durum = u"donusturuluyor"_s;
        s->kayitlarDegisti({k});
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    void metin_uyusmazsa_guncelle()
    {
        BozukMetinSahte sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        const QString ozet = sahte.paket(epubKimligi).paketOzeti;
        QVERIFY(!ozet.isEmpty());
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        const QString d = yerelDurumlar(yerel, epubKimligi);
        QVERIFY2(d.endsWith(u",guncelle"_s), qPrintable(d));
        QVERIFY(!QDir(kok() + u'/' + epubKimligi).exists());

        // Aynı özetle yeniden denenmez (döngü yok).
        const int cagri = sahte.cagriSayisi;
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        s->yenidenDene();
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QCOMPARE(sahte.cagriSayisi, cagri);
    }

    void silinen_kayit_yerel_kopyayi_kaldirir()
    {
        QTemporaryDir depoDizini;
        Depo depo(depoDizini.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        depo.yerelYaz(u"not"_s, u"n1"_s, QJsonObject{{u"metin"_s, u"x"_s}}, Hlc::bicim(1'764'600'000'000, 0, TELEFON));

        KancaliSahte sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        const PaketManifesti m = sahte.paket(epubKimligi);
        QVERIFY(m.dosyalar.size() >= 2);
        sahte.kancaYolu = m.dosyalar[1].yol;   // ikinci dosya istenirken kayıt listeden düşer
        sahte.kanca = [&s] { s->kayitlarDegisti({}); };
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        s->kayitlarDegisti({hazirKayit(epubKimligi, m.paketOzeti)});

        QVERIFY(!sahte.kanca);   // kanca çalıştı: indirme gerçekten sürüyordu
        const QString d = yerelDurumlar(yerel, epubKimligi);
        QVERIFY2(d.startsWith(u"indiriliyor"_s) && d.endsWith(u",yok"_s) && !d.contains(u"hazir"_s), qPrintable(d));
        QVERIFY(!QDir(kok() + u'/' + epubKimligi).exists());
        QVERIFY(!QDir(kok() + u"/.indirme/"_s + epubKimligi).exists());
        QVERIFY(!ortakKulliyat()->kitap(epubKimligi).has_value());
        QVERIFY(depo.kayit(u"not"_s, u"n1"_s).has_value());   // notlar ve vurgular silinmez
    }

    // A1 m8 (Android `kitaplarimYerelKimlikler` + `uzlastirma`): kayıtlarda olmayan kitabın kökteki bütün izleri
    // (paket, yarım indirme, eski kopya, eksik sayacı, güncelle işareti, sayfa görüntüleri) süpürülür; kayıtlı kitabınki,
    // kimlik biçiminde olmayan adlar ve kökün dışı (bağın hedefi) kalır.
    void kayitsiz_klasorler_supurulur()
    {
        const auto yaz = [](const QString& yol, const QByteArray& veri) {
            QFile f(yol);
            return f.open(QIODevice::WriteOnly) && f.write(veri) == veri.size();
        };
        SahteKitapSunucusu sahte;
        const auto s = servisKur(sahte);
        const QString kayitsiz = u"u-0123456789abcdef0123456789abcdef"_s;
        const QString kayitli = u"u-fedcba9876543210fedcba9876543210"_s;
        QTemporaryDir disari;
        QVERIFY(QDir().mkpath(disari.filePath(u"hedef"_s)));
        QVERIFY(yaz(disari.filePath(u"hedef/kalmali.txt"_s), "x"));
        const QStringList izler = {kayitsiz + u"/book.json"_s, u".indirme/"_s + kayitsiz + u"/a.json"_s,
                                   u".eski-"_s + kayitsiz + u"/book.json"_s, u".eksik-"_s + kayitsiz,
                                   u".guncelle-"_s + kayitsiz};
        for (const QString& iz : izler) {
            QVERIFY(QDir().mkpath(QFileInfo(kok() + u'/' + iz).absolutePath()));
            QVERIFY(yaz(kok() + u'/' + iz, "x"));
        }
        const QStringList kalanlar = {kayitli + u"/book.json"_s, u"baska/dosya"_s, u"u-kisa/dosya"_s};
        for (const QString& k : kalanlar) {
            QVERIFY(QDir().mkpath(QFileInfo(kok() + u'/' + k).absolutePath()));
            QVERIFY(yaz(kok() + u'/' + k, "x"));
        }
        const QString bag = kok() + u"/u-11111111111111111111111111111111"_s;   // kayıtsız ama bağ: hedefi silinmez
        QVERIFY(QFile::link(disari.filePath(u"hedef"_s), bag));
        KitaplarimKaydi k = hazirKayit(kayitli, QString(64, u'a'));
        k.durum = u"donusturuluyor"_s;   // indirilmez
        s->kayitlarDegisti({k});
        // Sınırdan sonra yazılan iz (bu oturumun, kaydı yolda olan işi) süpürülmez; sonra sınır geçince süpürülür.
        s->kayitsizlariSupur(QDateTime::currentDateTime().addSecs(-60));
        for (const QString& iz : izler)
            QVERIFY2(QFileInfo::exists(kok() + u'/' + iz), qPrintable(iz));
        s->kayitsizlariSupur(QDateTime::currentDateTime().addSecs(1));
        for (const QString& iz : izler)
            QVERIFY2(!QFileInfo::exists(kok() + u'/' + iz), qPrintable(iz));
        QVERIFY(!QDir(kok() + u'/' + kayitsiz).exists());
        QVERIFY(!QDir(kok() + u"/.eski-"_s + kayitsiz).exists());
        for (const QString& k : kalanlar)
            QVERIFY2(QFileInfo::exists(kok() + u'/' + k), qPrintable(k));
        QVERIFY(QFileInfo::exists(disari.filePath(u"hedef/kalmali.txt"_s)));
        QVERIFY(!QFileInfo(bag).isSymLink() || QFileInfo::exists(disari.filePath(u"hedef/kalmali.txt"_s)));
    }

    // A1 m8, vekil: veri servisi hazır olunca servis oturumunda bir kez süpürülür; oturumdan önce kalmış kayıtsız kitap
    // klasörü gider, oturum başladıktan sonra yazılan (sınama tohumu, kaydı yolda olan iş) kalır.
    void vekil_acilista_kayitsizlari_supurur()
    {
        QTemporaryDir dizin;
        const QString eski = kok() + u"/u-0123456789abcdef0123456789abcdef"_s;
        const QString yeni = kok() + u"/u-abcdefabcdefabcdefabcdefabcdefab"_s;
        QVERIFY(QDir().mkpath(eski));
        QTest::qWait(1100);   // vekil oturum başlangıcından bir saniye öncesine bakar
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->servisCalisiyor(), 5000);
        QVERIFY(QDir().mkpath(yeni));
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(eski), 5000);
        QVERIFY(QFileInfo::exists(yeni));
        veri->durdur();
    }

    // İstemci dalgası m1: vekil veri hazır olup Kitaplarım listesi henüz gelmemişken kurulursa (tembel QML tekili)
    // kurucudaki boş okumayla süpürmez; süpürme veri servisinin okuduğu listeyle olur: kayıtlı kitabın klasörü kalır,
    // kayıtsızınki gider.
    void vekil_liste_gelmeden_kurulursa_kayitliyi_supurmez()
    {
        QTemporaryDir dizin;
        const QString kayitli = u"u-44444444444444444444444444444444"_s;
        {
            Depo depo(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            depo.yerelYaz(u"kitaplarim"_s, kayitli, QJsonObject{{u"durum"_s, u"hazir"_s}},
                          u"1765000000000-0000-sinama"_s);
        }
        const QString kayitliKlasor = kok() + u'/' + kayitli;
        const QString kayitsiz = kok() + u"/u-0123456789abcdef0123456789abcdef"_s;
        QVERIFY(QDir().mkpath(kayitliKlasor));
        QVERIFY(QDir().mkpath(kayitsiz));
        QTest::qWait(1100);   // vekil oturum başlangıcından bir saniye öncesine bakar
        delete KitapVekili::ornek();   // tekil aşağıda, hazır ile liste arasında yeniden kurulur
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = nullptr;
        bool listeYokken = false;
        const auto bag = connect(veri, &VeriVekili::hazirDegisti, this, [&] {
            if (!veri->hazir() || vekil)
                return;
            listeYokken = veri->kitaplarim().isEmpty();
            vekil = KitapVekili::ornek();
        });
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil && vekil->servisCalisiyor(), 5000);
        disconnect(bag);
        QVERIFY(listeYokken);   // vekil gerçekten listeden önce kuruldu
        QTRY_COMPARE_WITH_TIMEOUT(veri->kitaplarim().size(), 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(kayitsiz), 5000);
        QVERIFY(QFileInfo::exists(kayitliKlasor));
        veri->durdur();
        QDir(kayitliKlasor).removeRecursively();
    }

    // Açılışta diskte kalmış paket denetimden geçmezse (metin kaymış) klasör ve külliyat kaydı silinir.
    void acilista_bozuk_paket_silinir()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const QString hedef = kok() + u'/' + epubKimligi;
        QDir().mkpath(kok());
        const QString kaynak = fiksturKlasoru() + u'/' + epubKimligi;
        QDirIterator it(kaynak, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString yol = it.next();
            const QString g = hedef + u'/' + QDir(kaynak).relativeFilePath(yol);
            QVERIFY(QDir().mkpath(QFileInfo(g).absolutePath()));
            QVERIFY(QFile::copy(yol, g));
        }
        QFile c(hedef + u"/chunks/1-3.json"_s);
        QVERIFY(c.open(QIODevice::ReadWrite));
        const QByteArray yeni = c.readAll().replace("Tablodan", "Tabloden");
        c.resize(0);
        c.write(yeni);
        c.close();
        const QString ozet = yerelPaketOzeti(kok(), epubKimligi);   // yerel özet kayıttakiyle aynı: ağa gerek yok
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy guncellendi(s.get(), &KitapServisi::kitapGuncellendi);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"denetleniyor,guncelle"_s);
        QVERIFY(!QDir(hedef).exists());
        // R14 (Görev 9 m1): denetimde silinen kopya açık olabilir (servis yeniden kurulduysa): okuyucu kapanır.
        QCOMPARE(guncellendi.size(), 1);
        QCOMPARE(guncellendi.first().first().toString(), epubKimligi);
        QVERIFY(!ortakKulliyat()->kitap(epubKimligi).has_value());
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    // Önceden inmiş paket sunucu kimliği olmadan da (eşitleme kapalı ya da kimlik daha yüklenmedi) açılır; ağ yalnız
    // indirmek için gerekir.
    void inmis_kitap_kimlik_olmadan_hazir()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const QString ozet = sahte.paket(epubKimligi).paketOzeti;
        {
            const auto s = servisKur(sahte);
            s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
            QVERIFY(QFile::exists(kok() + u'/' + epubKimligi + u"/book.json"_s));
        }
        sahte.cagriSayisi = 0;
        int fabrika = 0;
        const auto s = servisKur(sahte, &fabrika, false);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet), hazirKayit(metinKimligi, QString(64, u'a'))});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"denetleniyor,hazir"_s);
        QCOMPARE(yerelDurumlar(yerel, metinKimligi), QString());   // inmemiş kitap bekler
        QCOMPARE(fabrika, 0);
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    // Açılış: inmiş bütün kitaplar hemen "denetleniyor" (rafta "İndirilecek" görünmez), denetim en yeniden eskiye;
    // kapanış sıradaki kitabı beklemez.
    void acilis_denetimi_sirasi_ve_kapanis()
    {
        for (const QString& id : {epubKimligi, metinKimligi}) {
            const QString kaynak = fiksturKlasoru() + u'/' + id;
            QDirIterator it(kaynak, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString yol = it.next();
                const QString g = kok() + u'/' + id + u'/' + QDir(kaynak).relativeFilePath(yol);
                QVERIFY(QDir().mkpath(QFileInfo(g).absolutePath()));
                QVERIFY(QFile::copy(yol, g));
            }
        }
        const QList<KitaplarimKaydi> kayitlar{hazirKayit(epubKimligi, yerelPaketOzeti(kok(), epubKimligi), 1),
                                              hazirKayit(metinKimligi, yerelPaketOzeti(kok(), metinKimligi), 2)};
        SahteKitapSunucusu sahte;
        const auto sira = [](const QSignalSpy& s) {
            QStringList l;
            for (const QList<QVariant>& a : s)
                l << (a.at(0).toString() == epubKimligi ? u"eski:"_s : u"yeni:"_s) + a.at(1).toString();
            return l;
        };
        {
            const auto s = servisKur(sahte);
            QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
            s->kayitlarDegisti(kayitlar);
            const QStringList l = sira(yerel);
            QCOMPARE(l.size(), 4);
            QVERIFY(l.first(2).contains(u"eski:denetleniyor"_s) && l.first(2).contains(u"yeni:denetleniyor"_s));
            QCOMPARE(l.last(2), (QStringList{u"yeni:hazir"_s, u"eski:hazir"_s}));
        }
        {
            const auto s = servisKur(sahte);
            QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
            connect(s.get(), &KitapServisi::yerelDegisti, s.get(), [&s](const QString&, const QString& durum) {
                if (durum == u"hazir")
                    s->kapat();
            });
            s->kayitlarDegisti(kayitlar);
            QCOMPARE(sira(yerel).filter(u":hazir"_s), QStringList{u"yeni:hazir"_s});
        }
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    // Yanıt vermeyen sunucuda iptal ve kayıt düşmesi, süren HTTP isteğini ≤2 sn'de keser.
    void iptal_yanit_vermeyen_sunucuyu_kesar()
    {
        QTcpServer sunucu;
        QVERIFY(sunucu.listen(QHostAddress::LocalHost));
        QList<QTcpSocket*> soketler;
        connect(&sunucu, &QTcpServer::newConnection, this, [&] { soketler << sunucu.nextPendingConnection(); });
        const QUrl adres(u"http://127.0.0.1:%1/"_s.arg(sunucu.serverPort()));
        QThread is;
        auto* s = new KitapServisi([adres]() -> std::optional<VeriServisi::SunucuKimligi> {
            return VeriServisi::SunucuKimligi{adres, u"tok"_s};
        });
        s->moveToThread(&is);
        connect(&is, &QThread::finished, s, &QObject::deleteLater);
        is.start();
        QSignalSpy bosaldi(s, &KitapServisi::kuyrukBosaldi);
        QSignalSpy hata(s, &KitapServisi::hata);
        QSignalSpy yerel(s, &KitapServisi::yerelDegisti);

        // Yükleme: iptalEt
        const QString yol = metinDosyasi();
        QMetaObject::invokeMethod(s, [s, yol] { s->ekle(yol); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!soketler.isEmpty(), 5000);
        QElapsedTimer t;
        t.start();
        s->iptalEt();
        QTRY_COMPARE_WITH_TIMEOUT(bosaldi.size(), 1, 2000);
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(hata.size(), 0);   // iptal hata değildir

        // İndirme: kayıt düşünce (vekil indirmeyiKes çağırır, ardından liste)
        soketler.clear();
        const KitaplarimKaydi k = hazirKayit(epubKimligi, QString(64, u'a'));
        QMetaObject::invokeMethod(s, [s, k] { s->kayitlarDegisti({k}); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!soketler.isEmpty(), 5000);
        t.restart();
        s->indirmeyiKes(epubKimligi);
        QMetaObject::invokeMethod(s, [s] { s->kayitlarDegisti({}); }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(yerelDurumlar(yerel, epubKimligi).endsWith(u",yok"_s), 2000);
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(hata.size(), 0);
        QCOMPARE(soketler.size(), 1);   // kesilen indirme yeniden denenmedi

        s->kapat();
        is.quit();
        QVERIFY(is.wait(5000));
    }

    // Paket değişirken kenara alınmış eski kopya (.eski-<kimlik>) da kitapla birlikte kalkar.
    void kaldirilan_kitabin_eski_kopyasi_da_silinir()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozetOku(epubKimligi))});
        const QString eski = kok() + u"/.eski-"_s + epubKimligi;
        QVERIFY(QDir().mkpath(eski + u"/chunks"_s));
        s->kayitlarDegisti({});
        QVERIFY(!QFileInfo::exists(eski));
    }

    void listede_olmayan_hazir_kitap_kaldirilir()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        const QString ozet = ozetOku(epubKimligi);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QVERIFY(QDir(kok() + u'/' + epubKimligi).exists());
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        s->kayitlarDegisti({});
        QVERIFY(!QDir(kok() + u'/' + epubKimligi).exists());
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"yok"_s);
    }

    void sil_sunucuya_gider_ve_kopya_kalkar()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        const QString ozet = ozetOku(epubKimligi);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QSignalSpy silindi(s.get(), &KitapServisi::silindi);
        QSignalSpy istek(s.get(), &KitapServisi::esitlemeIstendi);
        s->sil(epubKimligi);
        QCOMPARE(silindi.size(), 1);
        QCOMPARE(istek.size(), 1);
        QVERIFY(!QDir(kok() + u'/' + epubKimligi).exists());
        // Eşitleme henüz mezarı getirmeden eski liste gelse de yeniden inmez.
        const int dosyaSayisi = sahte.istenenDosyalar.size();
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        QCOMPARE(sahte.istenenDosyalar.size(), dosyaSayisi);
        QVERIFY(!QDir(kok() + u'/' + epubKimligi).exists());
    }

    // Silinip hemen yeniden eklenen kitap (aynı içerik, aynı kimlik) bu oturumda da iner.
    void silinip_yeniden_eklenen_kitap_iner()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        const QString yol = rastgeleMetin(u"silinen.txt"_s, 100);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        s->ekle(yol);
        const QString kitap = eklendi.first().at(0).toString();
        const QString ozet = ozetOku(epubKimligi);
        s->sil(kitap);
        s->ekle(yol);
        QCOMPARE(eklendi.size(), 2);
        QVERIFY(sahte.istenenDosyalar.isEmpty());
        s->kayitlarDegisti({hazirKayit(kitap, ozet)});
        QVERIFY(!sahte.istenenDosyalar.isEmpty());
    }

    void kimlik_yokken_indirme_ve_silme_ag_cagirmaz()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte, nullptr, false);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozetOku(epubKimligi))});
        QCOMPARE(sahte.cagriSayisi, 0);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->sil(epubKimligi);
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), M::ESITLEME_GEREKLI);   // "Kitap eklemek için" değil
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    // Eşitleme kapalıyken "Aslını indir…": hata söylenir, vekilin açtığı şerit kapanır.
    void kimlik_yokken_asil_indirme_seridi_kapatir()
    {
        SahteKitapSunucusu sahte;
        const auto s = servisKur(sahte, nullptr, false);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        s->asliniIndir(epubKimligi, dosyalar_.filePath(u"a.epub"_s));
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), M::ESITLEME_GEREKLI);
        QCOMPARE(bosaldi.size(), 1);
        QCOMPARE(sahte.cagriSayisi, 0);
    }

    void veri_servisi_kitaplarim_sinyali()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriServisi s;
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        QSignalSpy spy(&s, &VeriServisi::kitaplarimDegisti);
        QVERIFY(!s.kitapKimligi());
        s.baslat(dizin.path());
        QCOMPARE(spy.size(), 1);   // hazır sonrası bir kez (boş)
        QVERIFY(spy.last().at(0).value<QList<KitaplarimKaydi>>().isEmpty());

        // Kimlik var ama onay yok: kitap kimliği yok. Onaydan sonra var; çıkışta yine yok.
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"masaustu"_s, u"u1"_s);
        QVERIFY(!s.kitapKimligi());
        s.onayVer();
        const auto k = s.kitapKimligi();
        QVERIFY(k.has_value());
        QCOMPARE(k->token, u"masaustu"_s);
        QCOMPARE(k->hesap, u"u1"_s);
        QVERIFY(s.kitapKimligiKaynagi()().has_value());

        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        QJsonObject doc{{u"durum"_s, u"hazir"_s}, {u"title"_s, u"Deneme"_s}, {u"author"_s, u"Yazar"_s},
                        {u"kaynakBicimi"_s, u"txt"_s}, {u"paketOzeti"_s, QString(64, u'a')},
                        {u"eklenme"_s, qint64(7)}, {u"boyut"_s, qint64(99)}};
        esitleme.telefonYazar(u"kitaplarim"_s, epubKimligi, doc, Hlc::bicim(simdi - 5000, 0, TELEFON));
        s.esitle(u"sinama"_s);
        QCOMPARE(spy.size(), 2);
        const auto liste = spy.last().at(0).value<QList<KitaplarimKaydi>>();
        QCOMPARE(liste.size(), 1);
        QCOMPARE(liste[0].kimlik, epubKimligi);
        QCOMPARE(liste[0].baslik, u"Deneme"_s);
        QCOMPARE(liste[0].yazar, u"Yazar"_s);
        QCOMPARE(liste[0].kaynakBicimi, u"txt"_s);
        QCOMPARE(liste[0].durum, u"hazir"_s);
        QCOMPARE(liste[0].eklenme, qint64(7));
        QCOMPARE(liste[0].boyut, qint64(99));

        // Mezar → listeden düşer.
        esitleme.telefonYazar(u"kitaplarim"_s, epubKimligi, std::nullopt, Hlc::bicim(simdi - 1000, 0, TELEFON));
        s.esitle(u"sinama"_s);
        QCOMPARE(spy.size(), 3);
        QVERIFY(spy.last().at(0).value<QList<KitaplarimKaydi>>().isEmpty());

        // kitaplarim hiçbir an giden'de ya da sunucuya giden pakette yok.
        for (const Depo::Giden& g : s.depo()->giden(-1))
            QVERIFY(g.ns != u"kitaplarim");
        for (const auto& paket : esitleme.gonderilenler())
            for (const GidenDegisiklik& d : paket)
                QVERIFY(d.ns != u"kitaplarim");

        s.kimlikSil();
        QVERIFY(!s.kitapKimligi());
    }

    // Sunucu `kitaplarim` satırını geri gönderen eski istemciyi bütün istekle reddeder: giden'de kalmış böyle bir
    // satır (ör. eski sürümden) sunucuya hiç gitmez ve düşürülür.
    void kitaplarim_asla_sunucuya_gonderilmez()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        QStringList denenenAdAlanlari;   // sunucunun denetime aldığı her değişiklik (reddedilenler dahil)
        esitleme.ayarla([&denenenAdAlanlari](SahteEsitlemeSunucusu::Ayar& a) {
            a.reddet = [&denenenAdAlanlari](const GidenDegisiklik& d) -> std::optional<QString> {
                denenenAdAlanlari << d.ns;
                return d.ns == u"kitaplarim" ? std::optional(u"bad_ns"_s) : std::nullopt;
            };
        });
        VeriServisi s;
        s.sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        s.baslat(dizin.path());
        s.kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"masaustu"_s, u"u1"_s);
        s.onayVer();
        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        const QString hlc = Hlc::bicim(simdi - 5000, 0, TELEFON);
        esitleme.telefonYazar(u"kitaplarim"_s, epubKimligi,
                              QJsonObject{{u"durum"_s, u"hazir"_s}}, hlc);
        s.esitle(u"cek"_s);
        s.depo()->gideneEkleYoksa(u"kitaplarim"_s, epubKimligi, hlc);   // eski sürümden kalmış gibi
        // Yerel normal yazım da gitsin: istek bir bütün olarak reddedilmemeli.
        s.depo()->yerelYaz(u"not"_s, u"n1"_s, QJsonObject{{u"metin"_s, u"x"_s}}, s.hlc()->damga());
        s.esitle(u"gonder"_s);
        QVERIFY(denenenAdAlanlari.contains(u"not"_s));
        QVERIFY(!denenenAdAlanlari.contains(u"kitaplarim"_s));
        for (const auto& paket : esitleme.gonderilenler())
            for (const GidenDegisiklik& d : paket)
                QVERIFY(d.ns != u"kitaplarim");
        QVERIFY(esitleme.kayit(u"not"_s, u"n1"_s).has_value());
        for (const Depo::Giden& g : s.depo()->giden(-1))
            QVERIFY(g.ns != u"kitaplarim");
    }

    // Vekil: ağ çağrıları GUI iş parçacığında değil; kayıt yokken hiçbir şey görünmez; onaysız ekleme kapalı.
    void vekil_kitap_isparcaciginda_calisir()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        SayacliSahte sahte;
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        veri->sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        vekil->sunucuFabrikasiAyarla(
            [&sahte](const QUrl&, const QString&) { return std::make_unique<Yonlendirici>(sahte); });
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(veri->hazir(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(vekil->servisCalisiyor(), 5000);
        QVERIFY(vekil->kitaplar().isEmpty());
        QVERIFY(vekil->ekleme().isEmpty());
        QVERIFY(!vekil->eklenebilir());

        QSignalSpy bildirim(vekil, &KitapVekili::bildirim);
        vekil->ekle(QUrl::fromLocalFile(metinDosyasi()));   // eşitleme kapalı: sunucuya gidilmez
        QCOMPARE(bildirim.size(), 1);
        QCOMPARE(bildirim.first().at(0).toString(), M::ESITLEME_KAPALI);
        QCOMPARE(sahte.yuklemeSayisi.load(), 0);

        veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-k"_s, u"u1"_s);
        veri->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->eklenebilir(), 5000);
        vekil->ekle(QUrl::fromLocalFile(metinDosyasi()));
        QTRY_COMPARE_WITH_TIMEOUT(sahte.yuklemeSayisi.load(), 1, 5000);
        QVERIFY(sahte.cagiran.load() != nullptr);
        QVERIFY(sahte.cagiran.load() != QThread::currentThread());
        QCOMPARE(sahte.cagiran.load()->objectName(), u"kelam-kitap"_s);
        QTRY_VERIFY_WITH_TIMEOUT(vekil->ekleme().isEmpty(), 5000);
        QCOMPARE(vekil->onay().value(u"kabul"_s).toBool(), true);

        // Kayıt adı bilinmiyorsa ham kimlik önerilmez.
        QCOMPARE(vekil->asilKayitAdresi(u"u-bilinmeyen"_s).fileName(), u"kitap.epub"_s);

        veri->durdur();
        QVERIFY(vekil->onay().isEmpty());   // sonraki hesaba eskisinin alanı gösterilmez
        QVERIFY(!vekil->servisCalisiyor());
        QVERIFY(!vekil->eklenebilir());
        veri->sunucuFabrikasiAyarla({});
        vekil->sunucuFabrikasiAyarla({});
    }

    // ---- grupla paylaşma (Aşama 4) ----

    void gruptan_ekle_esitleme_ister()
    {
        SahteKitapSunucusu sahte;
        sahte.grup = {grupKitabi(GRUP1)};
        const auto s = servisKur(sahte);
        QSignalSpy esitleme(s.get(), &KitapServisi::esitlemeIstendi);
        QSignalSpy bitti(s.get(), &KitapServisi::gruptanEklemeBitti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->gruptanEkle(GRUP1);
        QCOMPARE(sahte.eklenenler, QStringList{GRUP1});
        QCOMPARE(bitti.size(), 1);
        QCOMPARE(bitti.first(), (QList<QVariant>{GRUP1, true}));
        QCOMPARE(esitleme.size(), 1);   // kayıt eşitlemeyle gelir
        QCOMPARE(hata.size(), 0);

        // Eşitleme kapalıyken ağa çıkılmaz.
        SahteKitapSunucusu kapali;
        const auto k = servisKur(kapali, nullptr, false);
        QSignalSpy hata2(k.get(), &KitapServisi::hata);
        QSignalSpy bitti2(k.get(), &KitapServisi::gruptanEklemeBitti);
        k->gruptanEkle(GRUP1);
        QCOMPARE(hata2.size(), 1);
        QCOMPARE(hata2.first().at(1).toString(), M::ESITLEME_GEREKLI);
        QCOMPARE(bitti2.first(), (QList<QVariant>{GRUP1, false}));
        // Desene uymayan kimlik hiç gönderilmez.
        s->gruptanEkle(u"../x"_s);
        QCOMPARE(sahte.eklenenler.size(), 1);
        QCOMPARE(kapali.cagriSayisi, 0);
    }

    void onaydan_sonra_ekleme_surer()
    {
        OnayliSahte sahte;
        sahte.grup = {grupKitabi(GRUP1), grupKitabi(GRUP2)};
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy bitti(s.get(), &KitapServisi::gruptanEklemeBitti);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->gruptanEkle(GRUP1);
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(bitti.size(), 0);
        s->gruptanEkle(GRUP1);                        // beklerken yeniden basıldı
        QCOMPARE(sahte.eklenenler.size(), 1);
        s->gruptanEkle(GRUP2);                        // pencere açıkken ikinci kitap: yeniden sorulmaz
        s->ekle(rastgeleMetin(u"o1.txt"_s, 100));     // ve bir dosya: pencereyi bekler
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(sahte.yuklemeIstekleri, 0);
        sahte.eklenenler.clear();

        s->onayVer(true);
        QCOMPARE(sahte.onayCagrilari, 1);
        QCOMPARE(sahte.eklenenler, (QStringList{GRUP1, GRUP2}));   // birer kez
        QCOMPARE(bitti.size(), 2);
        QVERIFY(bitti.at(0).at(1).toBool() && bitti.at(1).at(1).toBool());
        QCOMPARE(eklendi.size(), 1);                  // bekleyen dosya da sürdü
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(hata.size(), 0);
    }

    void onay_reddedilirse_eklenmez()
    {
        OnayliSahte sahte;
        sahte.grup = {grupKitabi(GRUP1)};
        const auto s = servisKur(sahte);
        QSignalSpy bitti(s.get(), &KitapServisi::gruptanEklemeBitti);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->gruptanEkle(GRUP1);
        s->onayVer(false);
        QCOMPARE(bitti.size(), 1);
        QCOMPARE(bitti.first(), (QList<QVariant>{GRUP1, false}));
        QCOMPARE(sahte.eklenenler.size(), 1);   // yalnız geri çevrilen ilk istek
        QCOMPARE(sahte.onayCagrilari, 0);
        QCOMPARE(hata.size(), 0);
        QCOMPARE(bosaldi.size(), 0);            // yükleme yoktu: şeritteki başka iş (asıl indirme) silinmesin
        s->onayVer(true);                       // geç gelen ikinci yanıt bir şey yapmaz
        QCOMPARE(sahte.onayCagrilari, 0);

        // Ret ikisini de düşürür.
        s->gruptanEkle(GRUP1);
        s->ekle(rastgeleMetin(u"r1.txt"_s, 100));
        s->onayVer(false);
        QCOMPARE(bitti.size(), 2);
        QCOMPARE(bosaldi.size(), 1);
        QCOMPARE(sahte.yuklemeIstekleri, 0);
    }

    // Yüklemenin iptali onay bekleyen gruptan eklemeyi düşürmez.
    void yukleme_iptali_gruptan_eklemeyi_dusurmez()
    {
        OnayliSahte sahte;
        sahte.grup = {grupKitabi(GRUP1)};
        const auto s = servisKur(sahte);
        QSignalSpy bitti(s.get(), &KitapServisi::gruptanEklemeBitti);
        s->gruptanEkle(GRUP1);
        s->ekle(rastgeleMetin(u"i1.txt"_s, 100));
        s->iptalEt();
        QCoreApplication::processEvents();
        s->onayVer(true);
        QCOMPARE(bitti.size(), 1);
        QVERIFY(bitti.first().at(1).toBool());
        QCOMPARE(sahte.yuklemeIstekleri, 0);
    }

    void bayat_liste_ekle_404()
    {
        SahteKitapSunucusu sahte;
        sahte.grup = {grupKitabi(GRUP1), grupKitabi(GRUP2)};
        const auto s = servisKur(sahte);
        QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bitti(s.get(), &KitapServisi::gruptanEklemeBitti);
        s->grubuYenile(true);
        QCOMPARE(kimlikler(liste.last()), (QStringList{GRUP1, GRUP2}));
        sahte.grup = {grupKitabi(GRUP2)};   // paylaşan bıraktı
        sahte.listeIstekleri.clear();
        s->gruptanEkle(GRUP1);
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), M::GRUPTAN_KALKMIS);
        QCOMPARE(bitti.first(), (QList<QVariant>{GRUP1, false}));
        QCOMPARE(kimlikler(liste.last()), QStringList{GRUP2});    // raftan hemen kalkar
        QCoreApplication::processEvents();
        QCOMPARE(sahte.listeIstekleri, QStringList{QString()});   // aralık beklenmeden, bütün liste
        QCOMPARE(kimlikler(liste.last()), QStringList{GRUP2});
        QCOMPARE(GrupOnbellegi(veriKoku()).oku(hesapDamgasi()).kitaplar.size(), 1);
    }

    // Onaydan sonraki gruptan eklemeler kısa istektir: biri 404 alsa da yükleme kuyruğu ötekilerin önüne geçmez.
    void onaydan_sonra_404_yuklemeyi_one_almaz()
    {
        struct Sirali : OnayliSahte {
            QStringList sira;
            QString ekle(QString k) override
            {
                sira << k;
                return OnayliSahte::ekle(k);
            }
            YuklemeBaslangici yuklemeBaslat(QString s, qint64 b, QString a, QString c) override
            {
                sira << u"yükleme"_s;
                return OnayliSahte::yuklemeBaslat(s, b, a, c);
            }
        } sahte;
        sahte.grup = {grupKitabi(GRUP2)};
        const auto s = servisKur(sahte);
        s->gruptanEkle(GRUP1);   // paylaşan bırakmış
        s->gruptanEkle(GRUP2);
        s->ekle(rastgeleMetin(u"s1.txt"_s, 100));
        sahte.sira.clear();
        s->onayVer(true);
        QCoreApplication::processEvents();
        QCOMPARE(sahte.sira, (QStringList{GRUP1, GRUP2, u"yükleme"_s}));
        QCOMPARE(sahte.listeIstekleri.size(), 1);   // bayat liste yine de yenilendi
    }

    void cevrimdisi_onbellek()
    {
        SahteKitapSunucusu sahte;
        sahte.grup = {grupKitabi(GRUP1)};
        {
            const auto s = servisKur(sahte);
            s->grubuYenile(true);
        }
        sahte.cevrimdisi = true;
        sahte.listeIstekleri.clear();
        const auto s = servisKur(sahte);
        QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->grubuGoster();
        QCOMPARE(liste.size(), 1);
        QCOMPARE(kimlikler(liste.last()), QStringList{GRUP1});
        QVERIFY(sahte.listeIstekleri.isEmpty());   // göstermek ağa çıkmaz
        s->grubuYenile(true);
        QCOMPARE(sahte.listeIstekleri.size(), 1);
        QCOMPARE(liste.size(), 1);                 // ağ yok: liste yerinde
        QCOMPARE(hata.size(), 0);                  // sessiz

        s->gruptanEkle(GRUP1);
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), M::SUNUCUYA_ULASILAMADI);
        QCOMPARE(liste.size(), 1);
        sahte.cevrimdisi = false;
        sahte.eklenenler.clear();
        sahte.listeIstekleri.clear();
        simdi_ += KitapServisi::GRUP_DONGU_ARALIGI_MS;
        s->yenidenDene();
        s->grubuYenile(false);
        QCoreApplication::processEvents();
        QCOMPARE(sahte.listeIstekleri.size(), 1);  // döngü gerçekten koştu
        QVERIFY(sahte.eklenenler.isEmpty());       // ağ gelince kendiliğinden eklenmez
    }

    void donuste_geri_cekilen_kalkar_eklenen_kalir()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        GrupKitabi eklenen = grupKitabi(epubKimligi);
        eklenen.bende = true;
        sahte.grup = {grupKitabi(GRUP1), eklenen};
        const auto s = servisKur(sahte);
        QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        k.gruptan = true;
        s->kayitlarDegisti({k});
        s->grubuYenile(true);
        QCOMPARE(liste.last().at(0).value<QList<GrupKitabi>>().size(), 2);

        sahte.grup.clear();   // cihaz yokken ikisi de geri çekildi
        simdi_ += KitapServisi::GRUP_DONGU_ARALIGI_MS;
        s->grubuYenile(false);
        QVERIFY(liste.last().at(0).value<QList<GrupKitabi>>().isEmpty());
        QVERIFY2(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s), "eklenen kitap yerinde");
        QVERIFY(QFile::exists(kok() + u'/' + epubKimligi + u"/book.json"_s));
    }

    void eski_sunucu_bos_raf()
    {
        SahteKitapSunucusu sahte;
        sahte.grupUcuYok = true;
        const auto s = servisKur(sahte);
        QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->grubuYenile(true);
        simdi_ += 10 * KitapServisi::GRUP_DONGU_ARALIGI_MS;
        s->grubuYenile(true);
        s->grubuYenile(false);
        QCOMPARE(sahte.listeIstekleri.size(), 1);   // sonraki açılışa dek yeniden sorulmaz
        QCOMPARE(hata.size(), 0);
        for (const QList<QVariant>& l : liste)
            QVERIFY(l.at(0).value<QList<GrupKitabi>>().isEmpty());
    }

    void yenileme_araligi()
    {
        SahteKitapSunucusu sahte;
        sahte.grup = {grupKitabi(GRUP1)};
        const auto s = servisKur(sahte);
        const auto sayi = [&] { return int(sahte.listeIstekleri.size()); };
        s->grubuYenile(false);
        simdi_ += 20'000;
        s->grubuYenile(false);
        simdi_ += 39'999;
        s->grubuYenile(false);
        QCOMPARE(sayi(), 1);   // 60 sn içinde üç döngü
        simdi_ += 1;
        s->grubuYenile(false);
        QCOMPARE(sayi(), 2);
        QCOMPARE(sahte.listeIstekleri.at(0), QString());
        QCOMPARE(sahte.listeIstekleri.at(1).size(), 16);   // değişmediyse gövde küçük

        simdi_ += 9'999;
        s->grubuYenile(true);
        QCOMPARE(sayi(), 2);
        simdi_ += 1;
        s->grubuYenile(true);   // Kütüphane: 10 sn
        QCOMPARE(sayi(), 3);

        // Ağ yokken denenen yenileme döngünün 60 sn'sini başlatmaz: bağlantı gelince ilk döngü yeniler.
        sahte.cevrimdisi = true;
        simdi_ += 50'000;
        s->grubuYenile(true);
        QCOMPARE(sayi(), 4);
        sahte.cevrimdisi = false;
        simdi_ += 10'000;
        s->grubuYenile(false);
        QCOMPARE(sayi(), 5);
    }

    void reddedilince_onbellek_silinir_data()
    {
        QTest::addColumn<QString>("kod");
        QTest::addColumn<int>("durum");
        QTest::newRow("401") << u"unauthorized"_s << 401;
        QTest::newRow("eşitleme onayı yok") << u"sync_consent_required"_s << 403;
        QTest::newRow("çıkış ya da eşitleme kapandı") << QString() << 0;
    }
    void reddedilince_onbellek_silinir()
    {
        QFETCH(QString, kod);
        QFETCH(int, durum);
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const QByteArray kapak = "kapak";
        sahte.grup = {grupKitabi(GRUP1, kapak)};
        sahte.kapaklar.insert(GRUP1, kapak);
        const auto s = servisKur(sahte);
        QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->kayitlarDegisti({hazirKayit(epubKimligi, ozetOku(epubKimligi))});
        s->grubuYenile(true);
        QVERIFY(GrupOnbellegi(veriKoku()).kapakVar(sha(kapak)));
        if (kod.isEmpty()) {
            s->kapat();   // uygulama kapanırken de
            s->grubuTemizle();
        } else {
            sahte.grupHatasi = kod;
            sahte.grupHataDurumu = durum;
            simdi_ += KitapServisi::GRUP_DONGU_ARALIGI_MS;
            s->grubuYenile(false);
        }
        QVERIFY(liste.last().at(0).value<QList<GrupKitabi>>().isEmpty());
        QVERIFY(!QFile::exists(veriKoku() + u"/grup-kitaplari.json"_s));
        QVERIFY(!QFile::exists(veriKoku() + u"/grup-kapaklari"_s));
        QCOMPARE(hata.size(), 0);
        QVERIFY(QFile::exists(kok() + u'/' + epubKimligi + u"/book.json"_s));   // inmiş kitap durur
    }

    // Önbellek hesaba bağlıdır: silinmeden kalmış olsa da başka hesaba gösterilmez. İstek sürerken hesap değişirse
    // gelen liste de yazılmaz.
    void baska_hesabin_listesi_gosterilmez()
    {
        QString token = u"bir"_s;
        struct : SahteKitapSunucusu {
            std::function<void()> kanca;
            std::optional<GrupListesi> grupKitaplari(QString surum) override
            {
                auto l = SahteKitapSunucusu::grupKitaplari(surum);
                if (kanca)
                    kanca();
                return l;
            }
        } sahte;
        sahte.grup = {grupKitabi(GRUP1)};
        const auto kur = [&] {
            auto s = std::make_unique<KitapServisi>([&token]() -> std::optional<VeriServisi::SunucuKimligi> {
                return VeriServisi::SunucuKimligi{QUrl(u"http://127.0.0.1:9/"_s), token};
            });
            s->sunucuFabrikasiAyarla(
                [&sahte](const VeriServisi::SunucuKimligi&) { return std::make_unique<Yonlendirici>(sahte); });
            return s;
        };
        kur()->grubuYenile(true);
        token = u"iki"_s;
        const auto s = kur();
        QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
        s->grubuGoster();
        for (const QList<QVariant>& l : liste)
            QVERIFY(l.at(0).value<QList<GrupKitabi>>().isEmpty());
        QVERIFY(!QFile::exists(veriKoku() + u"/grup-kitaplari.json"_s));
        sahte.kanca = [&] { token = u"uc"_s; };
        s->grubuYenile(true);
        QCOMPARE(sahte.listeIstekleri.last(), QString());
        QVERIFY(liste.isEmpty() || liste.last().at(0).value<QList<GrupKitabi>>().isEmpty());
        QVERIFY(!QFile::exists(veriKoku() + u"/grup-kitaplari.json"_s));
        // Belirteç dosyaya açık yazılmaz.
        sahte.kanca = {};
        token = u"gizli-belirtec"_s;
        s->grubuYenile(true);
        QFile f(veriKoku() + u"/grup-kitaplari.json"_s);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(!f.readAll().contains("gizli-belirtec"));
    }

    // Büyük kapağın dilimleri arasında hesap değişirse eski hesabın reddi yeni hesabın listesini silmez.
    void eski_hesabin_reddi_yeni_listeyi_silmez()
    {
        QString token = u"bir"_s;
        struct : SahteKitapSunucusu {
            std::function<void()> kanca;
            QByteArray grupKapagi(QString k, qint64 ofset) override
            {
                if (ofset == 0)
                    return SahteKitapSunucusu::grupKapagi(k, ofset);
                kanca();
                throw KitapHatasi(u"unauthorized"_s, M::SUNUCU_HATASI, 401);
            }
        } sahte;
        const QByteArray buyuk(5 * 1024 * 1024, 'h');
        sahte.grup = {grupKitabi(GRUP1, buyuk)};
        sahte.kapaklar = {{GRUP1, buyuk}};
        KitapServisi s([&token]() -> std::optional<VeriServisi::SunucuKimligi> {
            return VeriServisi::SunucuKimligi{QUrl(u"http://127.0.0.1:9/"_s), token};
        });
        s.sunucuFabrikasiAyarla(
            [&sahte](const VeriServisi::SunucuKimligi&) { return std::make_unique<Yonlendirici>(sahte); });
        const QString yeniHesap = sha("http://127.0.0.1:9/\niki");
        sahte.kanca = [&] {
            token = u"iki"_s;
            QVERIFY(GrupOnbellegi(veriKoku()).yaz({QString(), {grupKitabi(GRUP2)}}, yeniHesap));
            s.grubuGoster();
        };
        QSignalSpy liste(&s, &KitapServisi::grupDegisti);
        s.grubuYenile(true);
        QCOMPARE(kimlikler(liste.last()), QStringList{GRUP2});
        QCOMPARE(GrupOnbellegi(veriKoku()).oku(yeniHesap).kitaplar.size(), 1);
    }

    void grup_kapagi_iner()
    {
        SahteKitapSunucusu sahte;
        const QByteArray buyuk(5 * 1024 * 1024, 'k'), bozuk = "bozuk";
        GrupKitabi bende = grupKitabi(GRUP3, "bende");
        bende.bende = true;   // rafta görünmez: kapağı istenmez
        sahte.grup = {grupKitabi(GRUP1, buyuk), grupKitabi(GRUP2, bozuk), bende};
        sahte.kapaklar = {{GRUP1, buyuk}, {GRUP2, "baska baytlar"}, {GRUP3, "bende"}};
        const auto s = servisKur(sahte);
        QSignalSpy hazir(s.get(), &KitapServisi::grupKapagiHazir);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->grubuYenile(true);
        QCOMPARE(hazir.size(), 1);
        QCOMPARE(hazir.first().at(0).toString(), sha(buyuk));
        QCOMPARE(QFileInfo(hazir.first().at(1).toString()).size(), buyuk.size());
        QCOMPARE(sahte.kapakIstekleri, (QStringList{GRUP1, GRUP1, GRUP2}));   // iki dilim; tutmayan bir kez
        QCOMPARE(hata.size(), 0);

        // Yenilemede inmiş kapak ve tutmayan kapak yeniden istenmez.
        simdi_ += KitapServisi::GRUP_EKRAN_ARALIGI_MS;
        s->grubuYenile(true);
        QCOMPARE(sahte.kapakIstekleri.size(), 3);

        // Sonraki açılışta önbellekten gösterilir; listeden düşenin kapağı silinir.
        const auto s2 = servisKur(sahte);
        QSignalSpy hazir2(s2.get(), &KitapServisi::grupKapagiHazir);
        s2->grubuGoster();
        QCOMPARE(hazir2.size(), 1);
        sahte.grup.clear();
        s2->grubuYenile(true);
        QVERIFY(!GrupOnbellegi(veriKoku()).kapakVar(sha(buyuk)));
    }

    void paylas_ve_birak()
    {
        SahteKitapSunucusu sahte;
        const auto s = servisKur(sahte);
        QSignalSpy bitti(s.get(), &KitapServisi::paylasimBitti);
        QSignalSpy hala(s.get(), &KitapServisi::halaGrupta);
        QSignalSpy esitleme(s.get(), &KitapServisi::esitlemeIstendi);
        s->paylas(GRUP1, u"Ahmet"_s);
        QCOMPARE(sahte.paylasilanlar, (QList<QPair<QString, QString>>{{GRUP1, u"Ahmet"_s}}));
        QCOMPARE(bitti.last(), (QList<QVariant>{GRUP1, QString()}));
        QCOMPARE(esitleme.size(), 1);
        s->birak(GRUP1);
        QCOMPARE(sahte.birakilanlar, QStringList{GRUP1});
        QCOMPARE(bitti.last(), (QList<QVariant>{GRUP1, QString()}));
        QCOMPARE(hala.size(), 0);
        sahte.grupta = true;
        s->birak(GRUP1);
        QCOMPARE(hala.size(), 1);
        QCOMPARE(esitleme.size(), 3);

        sahte.grupHatasi = u"paylasim_yalniz_ekleyen"_s;
        sahte.grupHataDurumu = 403;
        s->paylas(GRUP1, {});
        QCOMPARE(bitti.last(), (QList<QVariant>{GRUP1, M::PAYLASIM_YALNIZ_EKLEYEN}));
        sahte.cevrimdisi = true;
        s->birak(GRUP1);
        QCOMPARE(bitti.last(), (QList<QVariant>{GRUP1, M::SUNUCUYA_ULASILAMADI}));
        QCOMPARE(esitleme.size(), 3);

        const auto kapali = servisKur(sahte, nullptr, false);
        QSignalSpy bitti2(kapali.get(), &KitapServisi::paylasimBitti);
        kapali->paylas(GRUP1, {});
        QCOMPARE(bitti2.last(), (QList<QVariant>{GRUP1, M::ESITLEME_GEREKLI}));
    }

    // G30: paylaşma da kitap onayı isterse gruptan eklemeyle aynı pencere açılır; kabulde kaldığı yerden sürer.
    void paylasma_onay_isterse_sorar()
    {
        OnayliSahte sahte;
        sahte.grup = {grupKitabi(GRUP3)};
        const auto s = servisKur(sahte);
        QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy bitti(s.get(), &KitapServisi::paylasimBitti);
        QSignalSpy eklendi(s.get(), &KitapServisi::gruptanEklemeBitti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->paylas(GRUP1, u"Ahmet"_s);
        QCOMPARE(sorulan.size(), 1);
        QCOMPARE(sorulan.first().at(0).toString(), QString());
        QCOMPARE(bitti.size(), 0);               // yanıt bekleniyor
        s->paylas(GRUP1, u"Ahmet"_s);            // beklerken yeniden basıldı
        s->paylas(GRUP2, {});
        s->gruptanEkle(GRUP3);
        QCOMPARE(sorulan.size(), 1);             // açık pencere hepsini yanıtlar
        sahte.paylasilanlar.clear();

        s->onayVer(true);
        QCOMPARE(sahte.onayCagrilari, 1);
        QCOMPARE(sahte.paylasilanlar, (QList<QPair<QString, QString>>{{GRUP1, u"Ahmet"_s}, {GRUP2, QString()}}));
        QCOMPARE(bitti.size(), 2);
        QCOMPARE(bitti.at(0), (QList<QVariant>{GRUP1, QString()}));
        QCOMPARE(bitti.at(1), (QList<QVariant>{GRUP2, QString()}));
        QCOMPARE(eklendi.size(), 1);
        QCOMPARE(hata.size(), 0);
    }

    // Onay verilmezse (Vazgeç, çıkış, onayı geri çekme) paylaşma nedeniyle biter; pencere açıkta kalmaz.
    void paylasma_onaysiz_biter_data()
    {
        QTest::addColumn<QString>("yol");
        QTest::addColumn<QString>("metin");
        QTest::newRow("vazgeç") << u"ret"_s << M::PAYLASIM_ONAYSIZ;
        QTest::newRow("onay geri çekildi") << u"geri"_s << M::PAYLASIM_ONAYSIZ;
        QTest::newRow("çıkış") << u"cikis"_s << M::ESITLEME_GEREKLI;
    }
    void paylasma_onaysiz_biter()
    {
        QFETCH(QString, yol);
        QFETCH(QString, metin);
        OnayliSahte sahte;
        const auto s = servisKur(sahte);
        QSignalSpy bitti(s.get(), &KitapServisi::paylasimBitti);
        s->paylas(GRUP1, u"Ahmet"_s);
        if (yol == u"ret")
            s->onayVer(false);
        else if (yol == u"geri")
            s->onayiGeriCek();
        else
            s->grubuTemizle();
        QCOMPARE(bitti.size(), 1);
        QCOMPARE(bitti.first(), (QList<QVariant>{GRUP1, metin}));
        s->onayVer(true);                        // geç gelen yanıt bir şey paylaşmaz
        QCOMPARE(sahte.paylasilanlar.size(), 1);
        QCOMPARE(bitti.size(), 1);
    }

    // Doğru kanıttan sonra paya sığmayan dosyanın oturumu sunucuda açık bırakılmaz.
    void kanittan_sonra_kota_dolarsa_oturum_kapanir()
    {
        SahteKitapSunucusu sahte;
        const QString yol = rastgeleMetin(u"kota.txt"_s, 100);
        sahte.kanit = Kanit{QByteArray(16, 'x'), {{0, 100}}};
        sahte.kanitHatasi = u"kota_doldu"_s;
        sahte.kanitHataDurumu = 413;
        const auto s = servisKur(sahte);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->ekle(yol);
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), u"kota.txt: "_s + M::KOTA_DOLDU);
        QCOMPARE(sahte.iptalIstekleri.size(), 1);
        QVERIFY(sahte.acikOturumlar.isEmpty());
    }

    // Silinip gruptan yeniden eklenen kitap (aynı kimlik) iner: eski silme işareti geçersizdir.
    void silinip_gruptan_eklenen_kitap_iner()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        sahte.grup = {grupKitabi(epubKimligi)};
        const auto s = servisKur(sahte);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        k.gruptan = true;
        s->kayitlarDegisti({k});
        s->sil(epubKimligi);
        QVERIFY(!QFile::exists(kok() + u'/' + epubKimligi));
        s->gruptanEkle(epubKimligi);
        s->kayitlarDegisti({k});
        QVERIFY(QFile::exists(kok() + u'/' + epubKimligi + u"/book.json"_s));
    }

    // Gruptan eklenen, çevirisi süren PDF (Aşama 3): biten bölümleri yayımlanmışsa (paket özeti dolu) çeviri sürerken
    // de, duraklamışken de iner; henüz paketi yoksa beklenir. (Rafta "Dönüştürülüyor…": tst_kutuphane.)
    void gruptan_eklenen_donusen_pdf()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        KitaplarimKaydi k = hazirKayit(epubKimligi, QString());
        k.kaynakBicimi = u"pdf"_s;
        k.gruptan = true;
        for (const QString& durum : {u"donusturuluyor"_s, u"duraklatildi"_s}) {
            k.durum = durum;
            s->kayitlarDegisti({k});
            QCOMPARE(sahte.cagriSayisi, 0);
            QCOMPARE(yerel.size(), 0);
        }
        k.paketOzeti = ozetOku(epubKimligi);
        s->kayitlarDegisti({k});
        QVERIFY2(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s), qPrintable(yerelDurumlar(yerel, epubKimligi)));
    }

    // S37: PDF'i yalnız sunucu sahibi ekler. Okur'un "Kitap ekle"si PDF'i (uzantısı ya da içeriği) sunucuya hiç sormadan
    // reddeder; onay da sorulmaz. Bilinmeyen biçim eskisi gibi.
    void pdf_sunucuya_gitmez()
    {
        OnayliSahte sahte;
        int fabrika = 0;
        const auto s = servisKur(sahte, &fabrika);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy onay(s.get(), &KitapServisi::onayGerekli);
        QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
        const QString a = dosyalar_.filePath(u"a.pdf"_s), b = dosyalar_.filePath(u"b.epub"_s);
        const QString c = dosyalar_.filePath(u"c.mobi"_s);
        for (const QString& yol : {a, b, c}) {
            QFile f(yol);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write("%PDF-1.7\n1 0 obj") > 0);
        }
        s->ekle(a);
        s->ekle(b);
        s->ekle(c);
        QCOMPARE(hata.size(), 3);
        QCOMPARE(hata[0].at(1).toString(), M::dosyaHatasi(a, M::PDF_YALNIZ_SAHIP));
        QCOMPARE(hata[1].at(1).toString(), M::dosyaHatasi(b, M::PDF_YALNIZ_SAHIP));
        QCOMPARE(hata[2].at(1).toString(), M::dosyaHatasi(c, M::BICIM_DESTEKLENMIYOR));
        QCOMPARE(sahte.cagriSayisi, 0);
        QCOMPARE(sahte.onaySorgulari, 0);
        QCOMPARE(onay.size(), 0);
        QVERIFY(bosaldi.size() >= 1);
    }

    // Bağlantıdan ekle paketi (<önbellek>/baglanti/<iş>/<ad>.textpack) kuyruğa girer; iş bitince (başarı, kalıcı
    // hata, eşitleme kapalı, onay reddi) paket ve iş klasörü silinir. Olağan dosya (ekle) hiç silinmez.
    void gecici_paket_silinir()
    {
        // Kök gerçek kuraldaki gibi <önbellek>/baglanti (sınamada KELAM_ONBELLEK_DIZINI).
        const QString isKoku = baglanti::geciciKok();
        QVERIFY(isKoku.startsWith(qEnvironmentVariable("KELAM_ONBELLEK_DIZINI")) && !isKoku.isEmpty());
        const auto paketYaz = [&](const QString& is, qint64 resimBoyu = 0) {
            const QString klasor = isKoku + u'/' + is;
            QDir().mkpath(klasor);
            const QString yol = klasor + u"/Yazı.textpack"_s;
            QFile f(yol);
            QList<QPair<QString, QByteArray>> resimler;
            if (resimBoyu > 0)
                resimler.append({u"r1"_s, QByteArray(int(resimBoyu), 'r')});
            const QByteArray veri = baglanti::textpackYaz(u"# Başlık\n\nMetin."_s, resimler, u"Başlık"_s, {});
            if (!f.open(QIODevice::WriteOnly) || f.write(veri) != veri.size())
                qFatal("paket yazılamadı");
            return yol;
        };
        {
            OnayliSahte sahte;
            sahte.onayli = true;
            const auto s = servisKur(sahte);
            QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
            const QString yol = paketYaz(u"is-1"_s);
            s->geciciEkle(yol);
            QCOMPARE(eklendi.size(), 1);
            QVERIFY(!QFileInfo::exists(isKoku + u"/is-1"_s));
            QVERIFY(QFileInfo::exists(isKoku));   // kök kalır
        }
        {
            struct Reddeden : OnayliSahte {
                ParcaSonucu parcaGonder(QString, qint64, QByteArray) override
                {
                    throw KitapHatasi(u"disk_dolu"_s, kitapHataMetni(u"disk_dolu"_s), 507);
                }
            } sahte;
            sahte.onayli = true;
            const auto s = servisKur(sahte);
            QSignalSpy hata(s.get(), &KitapServisi::hata);
            s->geciciEkle(paketYaz(u"is-2"_s));
            QCOMPARE(hata.size(), 1);
            QVERIFY(!QFileInfo::exists(isKoku + u"/is-2"_s));
        }
        {
            SahteKitapSunucusu sahte;
            const auto s = servisKur(sahte, nullptr, false);
            s->geciciEkle(paketYaz(u"is-3"_s));
            QVERIFY(!QFileInfo::exists(isKoku + u"/is-3"_s));
        }
        {
            OnayliSahte sahte;
            const auto s = servisKur(sahte);
            QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
            const QString yol = paketYaz(u"is-4"_s);
            s->geciciEkle(yol);
            QCOMPARE(sorulan.size(), 1);
            QVERIFY(QFileInfo::exists(yol));   // onay beklerken kuyrukta
            s->onayVer(false);
            QVERIFY(!QFileInfo::exists(isKoku + u"/is-4"_s));
        }
        {
            OnayliSahte sahte;
            sahte.onayli = true;
            const auto s = servisKur(sahte);
            const QString yol = paketYaz(u"is-5"_s);
            s->ekle(yol);
            QVERIFY(QFileInfo::exists(yol));
            QDir(isKoku + u"/is-5"_s).removeRecursively();
        }
        {   // Yükleme sürerken iptal: süren paket iş bitince silinir.
            SahteKitapSunucusu sahte;
            const auto s = servisKur(sahte);
            QSignalSpy bosaldi(s.get(), &KitapServisi::kuyrukBosaldi);
            connect(s.get(), &KitapServisi::ekleniyor, s.get(), [&](const QString&, double oran) {
                if (oran > 0)
                    s->iptalEt();
            });
            s->geciciEkle(paketYaz(u"is-6"_s, 5 << 20));
            QCOMPARE(bosaldi.size(), 1);
            QCOMPARE(sahte.iptalIstekleri.size(), 1);
            QVERIFY(!QFileInfo::exists(isKoku + u"/is-6"_s));
        }
        {   // Onay beklerken iptal (şeritteki ×): bekleyen paket kuyruktan düşer, silinir.
            OnayliSahte sahte;
            const auto s = servisKur(sahte);
            QSignalSpy sorulan(s.get(), &KitapServisi::onayGerekli);
            s->geciciEkle(paketYaz(u"is-7"_s));
            QCOMPARE(sorulan.size(), 1);
            s->iptalEt();   // kuyruğa alınır (servis iş parçacığında işlenir)
            QTRY_VERIFY(!QFileInfo::exists(isKoku + u"/is-7"_s));
        }
        {   // Kök düzeninde olmayan geçici yol: yalnız dosya silinir, klasörüne dokunulmaz.
            OnayliSahte sahte;
            sahte.onayli = true;
            const auto s = servisKur(sahte);
            const QString klasor = dosyalar_.filePath(u"baglanti/is-8"_s);   // adı "baglanti" ama kök değil
            QVERIFY(QDir().mkpath(klasor));
            const QString yol = klasor + u"/Yazı.textpack"_s;
            QVERIFY(QFile::copy(paketYaz(u"is-8"_s), yol));
            QFile kalsin(klasor + u"/kalsin.txt"_s);
            QVERIFY(kalsin.open(QIODevice::WriteOnly));
            kalsin.close();
            s->geciciEkle(yol);
            QVERIFY(!QFileInfo::exists(yol));
            QVERIFY(QFileInfo::exists(klasor + u"/kalsin.txt"_s));
            QDir(isKoku + u"/is-8"_s).removeRecursively();
        }
    }

    // Sunucunun içeriğe bakıp verdiği 403 pdf_yalniz_sahip aynı metinle; 507 disk_dolu sunucu sahibinin işi (S29).
    void sunucu_pdf_reddi()
    {
        struct Reddeden : SahteKitapSunucusu {
            QString kod;
            int durum = 0;
            ParcaSonucu parcaGonder(QString, qint64, QByteArray) override
            {
                ++cagriSayisi;
                throw KitapHatasi(kod, kitapHataMetni(kod), durum);
            }
        } sahte;
        const auto s = servisKur(sahte);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy eklendi(s.get(), &KitapServisi::eklendi);
        const QString yol = metinDosyasi();
        sahte.kod = u"pdf_yalniz_sahip"_s;
        sahte.durum = 403;
        s->ekle(yol);
        sahte.kod = u"disk_dolu"_s;
        sahte.durum = 507;
        s->ekle(yol);
        QCOMPARE(hata.size(), 2);
        QCOMPARE(hata[0].at(1).toString(), M::dosyaHatasi(yol, M::PDF_YALNIZ_SAHIP));
        QCOMPARE(hata[1].at(1).toString(), M::dosyaHatasi(yol, M::SUNUCU_DOLU));
        QCOMPARE(eklendi.size(), 0);
    }

    // Sunucu sahibinin eklediği PDF (bu cihazda hiç yok) kayıtla gelir: `hazir` da, biten bölümleri yayımlanmış
    // (özetli) `donusturuluyor` ve `duraklatildi` da iner. Bilinmeyen ya da indirilmeyen durum çökmez, ağa çıkmaz.
    void sahibin_ekledigi_iner()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        k.kaynakBicimi = u"pdf"_s;
        k.pdf = PdfDurumu{12, 4, 300, {}, 0};
        for (const QString& durum : {u"bilinmeyen"_s, u"onay_bekliyor"_s, u"hata"_s, QString()}) {
            k.durum = durum;
            s->kayitlarDegisti({k});
            QCOMPARE(sahte.cagriSayisi, 0);
        }
        QCOMPARE(yerel.size(), 0);
        for (const QString& durum : {u"hazir"_s, u"donusturuluyor"_s, u"duraklatildi"_s}) {
            s->kayitlarDegisti({});   // kopya kalkar: her durum hiç inmemiş kitap gibi
            QVERIFY(!QDir(kok() + u'/' + epubKimligi).exists());
            yerel.clear();
            const int cagri = sahte.cagriSayisi;
            k.durum = durum;
            s->kayitlarDegisti({k});
            QVERIFY2(sahte.cagriSayisi > cagri, qPrintable(durum));
            const QString d = yerelDurumlar(yerel, epubKimligi);
            QVERIFY2(d.startsWith(u"indiriliyor"_s) && d.endsWith(u",hazir"_s), qPrintable(durum + u": "_s + d));
            QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
        }
    }

    // m7: sunucudaki paket kayıttakinden önde (büyüyen paket yayımlandı, kayıt henüz gelmedi): hata değil; aynı kayıtla
    // yeniden denenmez (döngü yok), yeni kayıt gelince iner.
    void ozet_degisti_hata_degil()
    {
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = b;
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi, a));
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"donusturuluyor"_s;
        s->kayitlarDegisti({k});
        QCOMPARE(hata.size(), 0);
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"indiriliyor,yok"_s);
        QCOMPARE(sahte.istenenDosyalar.size(), 0);
        const int cagri = sahte.cagriSayisi;
        s->kayitlarDegisti({k});
        QCOMPARE(sahte.cagriSayisi, cagri);
        k.paketOzeti = ozetOku(epubKimligi, b);
        s->kayitlarDegisti({k});
        QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));
        QCOMPARE(hata.size(), 0);
    }

    // A3-37 ve büyüme: okunan PDF'in (hazır kopyası diskte) büyüyen paketi inerken yerel durum "hazir" kalır (açık
    // kitap kilitlenmez, kart "indiriliyor"a dönmez); yalnız yeni dosyalar iner; büyüme kuralı tutunca kitapGuncellendi
    // yerine paketBuyudu (açık kitap kapanmaz). Kural tutmazsa (yeni paket büyüyen değil) R14: kitapGuncellendi.
    void pdf_buyurken_hazir_kalir()
    {
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = a;
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy guncellendi(s.get(), &KitapServisi::kitapGuncellendi);
        QSignalSpy buyudu(s.get(), &KitapServisi::paketBuyudu);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi, a));
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"donusturuluyor"_s;
        s->kayitlarDegisti({k});
        QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));
        QCOMPARE(guncellendi.size(), 0);   // ilk indirme
        QCOMPARE(buyudu.size(), 0);

        sahte.fiksturKlasoru = b;
        sahte.istenenDosyalar.clear();
        yerel.clear();
        k.paketOzeti = ozetOku(epubKimligi, b);
        s->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), QString());   // hazır kaldı
        QCOMPARE(sahte.istenenDosyalar, QStringList{u"book.json"_s});
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
        QCOMPARE(buyudu.size(), 1);
        QCOMPARE(buyudu.first().first().toString(), epubKimligi);
        QCOMPARE(guncellendi.size(), 0);

        // Büyüyen olmayan paket (bolumDurumu yok): yine hazır kalır ama açık kitap kapanır (R14).
        sahte.fiksturKlasoru = fiksturKlasoru();
        k.paketOzeti = ozetOku(epubKimligi);
        k.durum = u"hazir"_s;
        s->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), QString());
        QCOMPARE(guncellendi.size(), 1);
        QCOMPARE(buyudu.size(), 1);
    }

    // Görev 12: gerçek PDF paketi (biçim 3, bekleyen bölümlü "kismi", sonra "tam") iner ve rafta kalır; Görev 11'de bu
    // sürüm onu indirip "guncelle" diyerek siliyordu. Büyüyünce açık kitap kapanmaz (paketBuyudu).
    void pdf_v3_iner_ve_kalir()
    {
        const QString pdf = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
        const QString agaclar = qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/pdf/"_s;
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = agaclar + u"kismi"_s;
        sahte.paketKimligi = pdf;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy guncellendi(s.get(), &KitapServisi::kitapGuncellendi);
        QSignalSpy buyudu(s.get(), &KitapServisi::paketBuyudu);
        KitaplarimKaydi k = hazirKayit(pdf, ozetOku(pdf, sahte.fiksturKlasoru));
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"donusturuluyor"_s;
        k.pdf = PdfDurumu{12, 7, 300, {}, 0};
        s->kayitlarDegisti({k});
        const QString d = yerelDurumlar(yerel, pdf);
        QVERIFY2(d.endsWith(u",hazir"_s), qPrintable(d));
        QVERIFY(QFile::exists(kok() + u'/' + pdf + u"/chunks/3-3.json"_s));
        QCOMPARE(kuruluPaketOzeti(kok(), pdf), k.paketOzeti);

        sahte.fiksturKlasoru = agaclar + u"tam"_s;
        sahte.istenenDosyalar.clear();
        yerel.clear();
        k.paketOzeti = ozetOku(pdf, sahte.fiksturKlasoru);
        k.durum = u"hazir"_s;
        s->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, pdf), QString());   // okunan kopya hazır kaldı
        const QSet<QString> istenen(sahte.istenenDosyalar.cbegin(), sahte.istenenDosyalar.cend());
        QCOMPARE(istenen, (QSet<QString>{u"book.json"_s, u"chunks/2-2.json"_s, u"chunks/4-4.json"_s}));
        QCOMPARE(kuruluPaketOzeti(kok(), pdf), k.paketOzeti);
        QCOMPARE(buyudu.size(), 1);
        QCOMPARE(guncellendi.size(), 0);
    }

    // Sunucu bu sürümün okuyamayacağı biçimi (4) bildiriyor: hiçbir dosya inmez, "guncelle"; aynı kayıt yeniden gelse de
    // indirilmez (inip silinme döngüsü yok). Sunucu yeni özetle yayımlarsa yeniden denenir.
    void bicim_4_guncelle_ve_dongu_yok()
    {
        struct Bicim4 : SahteKitapSunucusu {
            PaketManifesti paket(QString k) override
            {
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                p.bicimSurumu = 4;
                return p;
            }
        } sahte;
        const QString pdf = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
        sahte.fiksturKlasoru = qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/pdf/tam"_s;
        sahte.paketKimligi = pdf;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        KitaplarimKaydi k = hazirKayit(pdf, ozetOku(pdf, sahte.fiksturKlasoru));
        k.kaynakBicimi = u"pdf"_s;
        s->kayitlarDegisti({k});
        const QString d = yerelDurumlar(yerel, pdf);
        QVERIFY2(d.endsWith(u",guncelle"_s), qPrintable(d));
        QCOMPARE(sahte.istenenDosyalar.size(), 0);
        QVERIFY(!QDir(kok() + u'/' + pdf).exists());
        QCOMPARE(hata.size(), 0);
        const int cagri = sahte.cagriSayisi;
        s->kayitlarDegisti({k});
        s->yenidenDene();
        s->kayitlarDegisti({k});
        QCOMPARE(sahte.cagriSayisi, cagri);
    }

    // A3-41: kurulu özet diske yazılır; yeniden açılışta diskteki geçerli PDF kopyası (kayıt bu arada büyümüş ya da
    // geride kalmış olsa da) hemen "hazır" olur. Büyümüş kayıtta yalnız yeni dosyalar arka planda iner; ağ yoksa kitap
    // açık kalır, hata bildirimi çıkmaz.
    void yeniden_acilista_pdf_hazir_kalir_data()
    {
        QTest::addColumn<QString>("hal");
        QTest::newRow("agli") << u"agli"_s;
        QTest::newRow("agsiz") << u"agsiz"_s;
        QTest::newRow("kopya kayittan yeni") << u"kopya_yeni"_s;
    }

    void yeniden_acilista_pdf_hazir_kalir()
    {
        QFETCH(QString, hal);
        struct Agsiz : SahteKitapSunucusu {
            bool agYok = false;
            PaketManifesti paket(QString kitap) override
            {
                if (agYok) {
                    ++cagriSayisi;
                    throw KitapHatasi(u"ag"_s, M::SUNUCUYA_ULASILAMADI);
                }
                return SahteKitapSunucusu::paket(kitap);
            }
        } sahte;
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        const QString ozetA = ozetOku(epubKimligi, a), ozetB = ozetOku(epubKimligi, b);
        const bool kopyaYeni = hal == u"kopya_yeni";
        sahte.fiksturKlasoru = kopyaYeni ? b : a;
        sahte.paketKimligi = epubKimligi;
        KitaplarimKaydi k = hazirKayit(epubKimligi, kopyaYeni ? ozetB : ozetA);
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"donusturuluyor"_s;
        {
            const auto s1 = servisKur(sahte);
            QSignalSpy yerel(s1.get(), &KitapServisi::yerelDegisti);
            s1->kayitlarDegisti({k});
            QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));
        }
        QCOMPARE(kuruluPaketOzeti(kok(), epubKimligi), k.paketOzeti);   // işaret diske yazıldı

        // Uygulama kapalıyken yeni bölümler yayımlandı (kopya_yeni: kayıt kopyanın gerisinde geldi).
        sahte.fiksturKlasoru = b;
        k.paketOzeti = kopyaYeni ? ozetA : ozetB;
        sahte.agYok = hal == u"agsiz";
        sahte.istenenDosyalar.clear();
        const auto s2 = servisKur(sahte);
        QSignalSpy yerel(s2.get(), &KitapServisi::yerelDegisti);
        QSignalSpy hata(s2.get(), &KitapServisi::hata);
        QSignalSpy buyudu(s2.get(), &KitapServisi::paketBuyudu);
        QSignalSpy guncellendi(s2.get(), &KitapServisi::kitapGuncellendi);
        s2->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"denetleniyor,hazir"_s);   // "indiriliyor" ya da "hata" yok
        QCOMPARE(hata.size(), 0);
        QCOMPARE(guncellendi.size(), 0);
        if (hal == u"agli") {
            QCOMPARE(sahte.istenenDosyalar, QStringList{u"book.json"_s});
            QCOMPARE(buyudu.size(), 1);
            QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetB);
            QCOMPARE(kuruluPaketOzeti(kok(), epubKimligi), ozetB);
        } else if (hal == u"agsiz") {
            QVERIFY(sahte.istenenDosyalar.isEmpty());
            QCOMPARE(buyudu.size(), 0);
            QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetA);   // okunan kopya yerinde
            sahte.agYok = false;
            s2->yenidenDene();   // ağ döndü, eşitleme döngüsü
            QCOMPARE(buyudu.size(), 1);
            QCOMPARE(sahte.istenenDosyalar, QStringList{u"book.json"_s});
            QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"denetleniyor,hazir"_s);
            QCOMPARE(hata.size(), 0);
        } else {
            QVERIFY(sahte.istenenDosyalar.isEmpty());   // sunucu kayıttan önde: ozet_degisti, hata değil
            QCOMPARE(buyudu.size(), 0);
            QCOMPARE(kuruluPaketOzeti(kok(), epubKimligi), ozetB);
            k.paketOzeti = ozetB;   // kayıt yetişti: kurulu kopya zaten bu, inmez
            const int cagri = sahte.cagriSayisi;
            s2->kayitlarDegisti({k});
            QCOMPARE(sahte.cagriSayisi, cagri);
            QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"denetleniyor,hazir"_s);
        }
    }

    // A3 genel denetim I2: sunucuda "hata"ya düşen (yarıda kalan) PDF'in biten bölümleri sunucuda yerinde kalır
    // (A3-22); bu cihazdaki denetlenmiş kopya yeniden açılışta da bir kez denetlenip "hazır" olur ve açılır (Android
    // KitapAcilisi gibi). İndirme yok (hata kaydının paketi 409 verir): sunucuya hiç sorulmaz. Sahip "yeniden"
    // deyince kopya hazır kalır.
    void pdf_hata_kaydinda_kopya_yeniden_acilista_acilir()
    {
        SahteKitapSunucusu sahte;
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s);
        sahte.fiksturKlasoru = a;
        sahte.paketKimligi = epubKimligi;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi, a));
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"donusturuluyor"_s;
        {
            const auto s1 = servisKur(sahte);
            QSignalSpy yerel(s1.get(), &KitapServisi::yerelDegisti);
            s1->kayitlarDegisti({k});
            QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));
        }
        k.durum = u"hata"_s;
        k.hata = u"Çeviri yarıda kaldı."_s;
        const int cagri = sahte.cagriSayisi;
        const auto s2 = servisKur(sahte);
        QSignalSpy yerel(s2.get(), &KitapServisi::yerelDegisti);
        QSignalSpy hata(s2.get(), &KitapServisi::hata);
        QSignalSpy guncellendi(s2.get(), &KitapServisi::kitapGuncellendi);
        s2->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"hazir"_s);
        QCOMPARE(sahte.cagriSayisi, cagri);   // manifest de, dosya da istenmedi
        QCOMPARE(hata.size(), 0);
        QCOMPARE(guncellendi.size(), 0);
        KitaplarimOgesi o;
        o.kayit = k;
        o.yerelDurum = u"hazir"_s;
        QVERIFY(kitapAcilir(o));
        s2->yenidenDene();   // eşitleme döngüsü: yeniden denetlenmez, sorulmaz
        QCOMPARE(sahte.cagriSayisi, cagri);
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"hazir"_s);
        // Sahip "yeniden" dedi: kopya hazır kalır (aynı özet: inecek bir şey yok).
        k.durum = u"donusturuluyor"_s;
        s2->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"hazir"_s);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
    }

    // A3-37: okunan PDF'in büyüme indirmesinde geçici hata (ağ) görünmez, kopya okunur kalır ve sonraki eşitlemede
    // yeniden denenir; kalıcı hata görünür (yerel "hata" + metin).
    void pdf_indirme_hatasi()
    {
        struct Hatali : SahteKitapSunucusu {
            QString kod;
            int durum = 0;
            QByteArray dosyaParcasi(QString k, QString yol, qint64 ofset) override
            {
                if (!kod.isEmpty()) {
                    ++cagriSayisi;
                    throw KitapHatasi(kod, kod == u"ag" ? M::SUNUCUYA_ULASILAMADI : kitapHataMetni(kod), durum);
                }
                return SahteKitapSunucusu::dosyaParcasi(k, yol, ofset);
            }
        } sahte;
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        const QString c = buyuyenKopya(f.filePath(u"c"_s), u"c"_s);
        sahte.fiksturKlasoru = a;
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy buyudu(s.get(), &KitapServisi::paketBuyudu);
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi, a));
        k.kaynakBicimi = u"pdf"_s;
        s->kayitlarDegisti({k});
        QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));

        yerel.clear();
        sahte.fiksturKlasoru = b;
        sahte.kod = u"ag"_s;
        k.paketOzeti = ozetOku(epubKimligi, b);
        s->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), QString());
        QCOMPARE(hata.size(), 0);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetOku(epubKimligi, a));   // eski kopya yerinde
        const int cagri = sahte.cagriSayisi;
        s->kayitlarDegisti({k});
        QCOMPARE(sahte.cagriSayisi, cagri);   // eşitleme döngüsüne dek beklenir
        sahte.kod.clear();
        s->yenidenDene();
        QCOMPARE(buyudu.size(), 1);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), QString());

        sahte.fiksturKlasoru = c;
        sahte.kod = u"not_found"_s;
        sahte.durum = 404;
        k.paketOzeti = ozetOku(epubKimligi, c);
        s->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"hata"_s);
        QCOMPARE(hata.size(), 1);
        QCOMPARE(hata.first().at(1).toString(), M::KITAP_SILINDI);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetOku(epubKimligi, b));   // okunan kopya silinmez
    }

    // A3-38: yerel durumun ayrıntısı (yerelAyrintiDegisti) yerel durumdan önce gelir: kalıcı indirme hatasının kodu ve
    // diskte denetlenmiş bir kopyanın kalıp kalmadığı. Okunan PDF'in kalıcı hatasında kopya kalır (kart "indirilemedi"
    // der, kitap açık kalır); kopyasız kitapta kod gelir, kopya yok; geçici hata kod taşımaz; kurulum ayrıntıyı siler.
    void kalici_hata_ayrintisi()
    {
        struct Hatali : SahteKitapSunucusu {
            QString kod;
            int durum = 0;
            QByteArray dosyaParcasi(QString k, QString yol, qint64 ofset) override
            {
                if (!kod.isEmpty()) {
                    ++cagriSayisi;
                    throw KitapHatasi(kod, kod == u"ag" ? M::SUNUCUYA_ULASILAMADI : kitapHataMetni(kod), durum);
                }
                return SahteKitapSunucusu::dosyaParcasi(k, yol, ofset);
            }
        } sahte;
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        QStringList olaylar;   // sıra: ayrıntı yerel durumdan önce
        connect(s.get(), &KitapServisi::yerelDegisti, s.get(), [&](const QString& k, const QString& d) {
            if (k == epubKimligi)
                olaylar << u"yerel:"_s + d;
        });
        connect(s.get(), &KitapServisi::yerelAyrintiDegisti, s.get(), [&](const QString& k, const QString& kod, bool kopya) {
            if (k == epubKimligi)
                olaylar << u"ayrinti:%1:%2"_s.arg(kod).arg(int(kopya));
        });

        // Kopyasız kitapta kalıcı hata: kod gelir, kopya yok.
        sahte.fiksturKlasoru = a;
        sahte.kod = u"not_found"_s;
        sahte.durum = 404;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi, a));
        k.kaynakBicimi = u"pdf"_s;
        s->kayitlarDegisti({k});
        QCOMPARE(olaylar.join(u' '), u"yerel:indiriliyor ayrinti:not_found:0 yerel:hata"_s);

        // Geçici hata kod taşımaz (eski kod da kalkar): kart olağan metne döner.
        olaylar.clear();
        sahte.kod = u"ag"_s;
        sahte.durum = 0;
        s->yenidenDene();
        QCOMPARE(olaylar.join(u' '), u"ayrinti::0 yerel:indiriliyor yerel:hata"_s);

        // Kurulum: kopya hazır, ayrıntı boş.
        olaylar.clear();
        sahte.kod.clear();
        s->yenidenDene();
        QVERIFY2(olaylar.endsWith(u"yerel:hazir"_s), qPrintable(olaylar.join(u' ')));
        QVERIFY(!olaylar.join(u' ').contains(u"ayrinti:"_s));   // zaten boştu

        // Okunan PDF'in büyüme indirmesinde kalıcı hata: kopya diskte kalır, kart açık kalır.
        olaylar.clear();
        sahte.fiksturKlasoru = b;
        sahte.kod = u"yer_yok"_s;
        sahte.durum = 0;
        k.paketOzeti = ozetOku(epubKimligi, b);
        s->kayitlarDegisti({k});
        QCOMPARE(olaylar.join(u' '), u"ayrinti:yer_yok:1 yerel:hata"_s);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetOku(epubKimligi, a));

        // Kopya okunur kaldığından yeniden deneme de okunan yoldan (kart "indiriliyor"a dönüp kapanmaz). Geçici hata eski
        // kodu siler (Android N-1): kart olağan hâle döner, kopya açık.
        olaylar.clear();
        sahte.kod = u"ag"_s;
        s->yenidenDene();
        QCOMPARE(olaylar.join(u' '), u"ayrinti::0 yerel:hazir"_s);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetOku(epubKimligi, a));

        // Yeniden deneme başarılı: kopya yenisiyle hazır, yerel durum değişmez.
        olaylar.clear();
        sahte.kod.clear();
        s->yenidenDene();
        QCOMPARE(olaylar.join(u' '), QString());
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
    }

    // A3-42: sunucu kitabı bu sürümün okuyamayacağı biçime (4) çıkardı. Okunan kopya yerinde kalır ve açılabilir
    // ("guncelle" + kopya; kart "Okur'u güncelle" der). Yeniden açılışta kart "hazır"a dönüp yeniden "guncelle"ye geçmez,
    // sunucuya da sorulmaz (karar diskte, bu sürüm için). Sunucu yeni özetle yayımlarsa yeniden denenir. Kopyası
    // olmayan kitap yeniden açılışta da "guncelle"dir.
    void bicim_4_okunan_kopya_acik_kalir()
    {
        struct Bicim4 : SahteKitapSunucusu {
            bool dort = false;
            int manifest = 0;   // manifest istekleri (A3-42: yeniden açılışta sorulmaz)
            PaketManifesti paket(QString k) override
            {
                ++manifest;
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                if (dort)
                    p.bicimSurumu = 4;
                return p;
            }
        } sahte;
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        const QString c = buyuyenKopya(f.filePath(u"c"_s), u"c"_s);
        const QString ozetA = ozetOku(epubKimligi, a);
        sahte.paketKimligi = epubKimligi;
        sahte.fiksturKlasoru = a;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetA);   // "hazir": dönüşen PDF'in durum yoklaması sayacı kaydırmasın
        k.kaynakBicimi = u"pdf"_s;
        const auto ayrintiSonu = [](const QSignalSpy& spy) {
            return spy.isEmpty() ? QString() : u"%1:%2"_s.arg(spy.last().at(1).toString()).arg(int(spy.last().at(2).toBool()));
        };
        {
            const auto s1 = servisKur(sahte);
            QSignalSpy yerel(s1.get(), &KitapServisi::yerelDegisti);
            QSignalSpy ayrinti(s1.get(), &KitapServisi::yerelAyrintiDegisti);
            QSignalSpy guncellendi(s1.get(), &KitapServisi::kitapGuncellendi);
            QSignalSpy hata(s1.get(), &KitapServisi::hata);
            s1->kayitlarDegisti({k});
            QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));
            yerel.clear();
            sahte.fiksturKlasoru = b;
            sahte.dort = true;
            k.paketOzeti = ozetOku(epubKimligi, b);
            s1->kayitlarDegisti({k});
            QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"guncelle"_s);   // "indiriliyor"a dönmedi
            QCOMPARE(ayrintiSonu(ayrinti), u":1"_s);                        // okunabilir kopya var
            QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetA);
            QCOMPARE(guncellendi.size(), 0);   // açık kitap kapanmaz
            QCOMPARE(hata.size(), 0);
        }

        // Yeniden açılış: "guncelle" hemen (kopya denetlenene dek kapalı), denetimden sonra kopya açık; hazır yok, istek yok.
        const int cagri = sahte.manifest;
        const auto s2 = servisKur(sahte);
        QSignalSpy yerel(s2.get(), &KitapServisi::yerelDegisti);
        QSignalSpy ayrinti(s2.get(), &KitapServisi::yerelAyrintiDegisti);
        s2->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"guncelle,guncelle"_s);
        QCOMPARE(ayrintiSonu(ayrinti), u":1"_s);
        QCOMPARE(sahte.manifest, cagri);
        s2->yenidenDene();   // eşitleme döngüsü de sormaz
        QCOMPARE(sahte.manifest, cagri);
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"guncelle,guncelle"_s);

        // Sunucu v3 olarak yeniden yayımladı (yeni özet): iner, okunan kopya yerinde büyür.
        yerel.clear();
        sahte.dort = false;
        sahte.fiksturKlasoru = c;
        k.paketOzeti = ozetOku(epubKimligi, c);
        s2->kayitlarDegisti({k});
        QVERIFY2(yerelDurumlar(yerel, epubKimligi).endsWith(u"hazir"_s), qPrintable(yerelDurumlar(yerel, epubKimligi)));
        QCOMPARE(ayrintiSonu(ayrinti), u":0"_s);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
    }

    // A3 genel denetim M8 (T13 m4): "guncelle" kopyalı kitabın yeni özeti (sunucu yeniden yayımladı) geçici hata
    // alınca kart "Okur'u güncelle"de kalmaz: yeni özet yenidir, kopya "hazır" açılır, hata görünmez; ağ dönünce iner.
    void guncelle_kopyasi_yeni_ozette_gecici_hata()
    {
        struct Sahte : SahteKitapSunucusu {
            bool dort = false, agYok = false;
            PaketManifesti paket(QString k) override
            {
                if (agYok) {
                    ++cagriSayisi;
                    throw KitapHatasi(u"ag"_s, M::SUNUCUYA_ULASILAMADI);
                }
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                if (dort)
                    p.bicimSurumu = 4;
                return p;
            }
        } sahte;
        QTemporaryDir f;
        const QString a = buyuyenKopya(f.filePath(u"a"_s), u"a"_s), b = buyuyenKopya(f.filePath(u"b"_s), u"b"_s);
        const QString c = buyuyenKopya(f.filePath(u"c"_s), u"c"_s);
        const QString ozetA = ozetOku(epubKimligi, a);
        sahte.paketKimligi = epubKimligi;
        sahte.fiksturKlasoru = a;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetA);
        k.kaynakBicimi = u"pdf"_s;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        QSignalSpy ayrinti(s.get(), &KitapServisi::yerelAyrintiDegisti);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        s->kayitlarDegisti({k});
        QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",hazir"_s));
        sahte.fiksturKlasoru = b;
        sahte.dort = true;
        k.paketOzeti = ozetOku(epubKimligi, b);
        s->kayitlarDegisti({k});
        QVERIFY(yerelDurumlar(yerel, epubKimligi).endsWith(u",guncelle"_s));
        QVERIFY(!ayrinti.isEmpty() && ayrinti.last().at(2).toBool());   // okunabilir kopya var
        yerel.clear();
        sahte.dort = false;
        sahte.agYok = true;
        sahte.fiksturKlasoru = c;
        k.paketOzeti = ozetOku(epubKimligi, c);
        s->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"hazir"_s);
        QVERIFY(!ayrinti.last().at(2).toBool());
        QCOMPARE(hata.size(), 0);
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), ozetA);   // okunan kopya yerinde
        sahte.agYok = false;
        s->yenidenDene();
        QCOMPARE(yerelPaketOzeti(kok(), epubKimligi), k.paketOzeti);
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"hazir"_s);
        QCOMPARE(hata.size(), 0);
    }

    // A3-42'nin kopyasız hâli: hiç inmemiş kitap v4'te "guncelle" (kopya yok); yeniden açılışta da "guncelle" (kart
    // "İndirilecek"e düşmez), sunucuya sorulmaz.
    void bicim_4_kopyasiz_yeniden_acilista_guncelle()
    {
        struct Bicim4 : SahteKitapSunucusu {
            int manifest = 0;
            PaketManifesti paket(QString k) override
            {
                ++manifest;
                PaketManifesti p = SahteKitapSunucusu::paket(k);
                p.bicimSurumu = 4;
                return p;
            }
        } sahte;
        const QString pdf = u"u-2d011e5ceabbfd3e957e505227f3a535"_s;
        sahte.fiksturKlasoru = qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/pdf/tam"_s;
        sahte.paketKimligi = pdf;
        KitaplarimKaydi k = hazirKayit(pdf, ozetOku(pdf, sahte.fiksturKlasoru));
        k.kaynakBicimi = u"pdf"_s;
        {
            const auto s1 = servisKur(sahte);
            QSignalSpy yerel(s1.get(), &KitapServisi::yerelDegisti);
            s1->kayitlarDegisti({k});
            QVERIFY(yerelDurumlar(yerel, pdf).endsWith(u",guncelle"_s));
            QVERIFY(QFileInfo::exists(kok() + u"/.guncelle-"_s + pdf));   // karar diskte
        }
        const int cagri = sahte.manifest;
        const auto s2 = servisKur(sahte);
        QSignalSpy yerel(s2.get(), &KitapServisi::yerelDegisti);
        QSignalSpy ayrinti(s2.get(), &KitapServisi::yerelAyrintiDegisti);
        s2->kayitlarDegisti({k});
        QCOMPARE(yerelDurumlar(yerel, pdf), u"guncelle"_s);
        QVERIFY(ayrinti.isEmpty() || !ayrinti.last().at(2).toBool());
        QCOMPARE(sahte.manifest, cagri);
        // Kayıt düşünce karar da silinir.
        s2->kayitlarDegisti({});
        QVERIFY(!QFileInfo::exists(kok() + u"/.guncelle-"_s + pdf));
    }

    // Dönüşen PDF 15 sn'de bir, süresiz yoklanır (2 dk sınırı yalnız EPUB/TXT'de): durumu değişince eşitleme istenir;
    // hazır (ya da hata) olunca yoklama durur.
    void duraklayan_kitap_yoklanir()
    {
        SahteKitapSunucusu sahte;
        sahte.durumDegeri = u"duraklatildi"_s;
        const auto s = servisKur(sahte);
        s->yoklamaAyarla(5, 30, 20);
        QSignalSpy istek(s.get(), &KitapServisi::esitlemeIstendi);
        KitaplarimKaydi k = hazirKayit(epubKimligi, QString());   // henüz yayımlanmış bölüm yok: inmez
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"duraklatildi"_s;
        s->kayitlarDegisti({k});
        QTest::qWait(250);   // EPUB/TXT sınırının (burada 30 ms) çok ötesi
        const int yoklama = sahte.cagriSayisi;
        QVERIFY2(yoklama >= 3, qPrintable(QString::number(yoklama)));
        QVERIFY2(yoklama <= 250 / 20 + 1, qPrintable(QString::number(yoklama)));   // PDF aralığıyla
        QCOMPARE(istek.size(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(sahte.cagriSayisi > yoklama, 2000);
        sahte.durumDegeri = u"donusturuluyor"_s;
        QTRY_COMPARE_WITH_TIMEOUT(istek.size(), 1, 2000);
        sahte.durumDegeri = u"hazir"_s;
        QTRY_COMPARE_WITH_TIMEOUT(istek.size(), 2, 2000);
        const int son = sahte.cagriSayisi;
        QTest::qWait(100);
        QCOMPARE(sahte.cagriSayisi, son);   // yoklama durdu

        // Kayıt kendiliğinden değişirse (eşitleme getirdi) yoklama hemen bırakılır.
        sahte.durumDegeri = u"donusturuluyor"_s;
        k.durum = u"donusturuluyor"_s;
        k.kimlik = metinKimligi;
        s->kayitlarDegisti({k});
        QTRY_VERIFY_WITH_TIMEOUT(sahte.cagriSayisi > son, 2000);
        k.durum = u"hata"_s;
        s->kayitlarDegisti({k});
        const int son2 = sahte.cagriSayisi;
        QTest::qWait(100);
        QCOMPARE(sahte.cagriSayisi, son2);

        // EPUB/TXT dönüşümü 2 dk (burada 30 ms) sonra bırakılır.
        SahteKitapSunucusu epub;
        epub.durumDegeri = u"donusturuluyor"_s;
        const auto s2 = servisKur(epub);
        s2->yoklamaAyarla(5, 30, 20);
        s2->ekle(metinDosyasi());
        QTest::qWait(150);
        const int e = epub.cagriSayisi;
        QTest::qWait(100);
        QCOMPARE(epub.cagriSayisi, e);
    }

    // Sunucu alınamayınca (kimlik kısa süre yok) PDF yoklaması durur ama PDF unutulmaz: sonraki kayıt gelişinde
    // (eşitleme aynı kaydı getirse de) yoklama sürer.
    void pdf_yoklamasi_sunucu_donunce_surer()
    {
        SahteKitapSunucusu sahte;
        sahte.durumDegeri = u"duraklatildi"_s;
        bool acik = true;
        auto s = std::make_unique<KitapServisi>([&acik]() -> std::optional<VeriServisi::SunucuKimligi> {
            return acik ? std::optional(kimlik()) : std::nullopt;
        });
        s->yoklamaAyarla(5, 30, 20);
        s->saatAyarla([this] { return simdi_; });
        s->sunucuFabrikasiAyarla(
            [&sahte](const VeriServisi::SunucuKimligi&) { return std::make_unique<Yonlendirici>(sahte); });
        KitaplarimKaydi k = hazirKayit(epubKimligi, QString());
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"duraklatildi"_s;
        s->kayitlarDegisti({k});
        QTRY_VERIFY_WITH_TIMEOUT(sahte.cagriSayisi >= 1, 2000);
        acik = false;
        QTest::qWait(80);
        const int n = sahte.cagriSayisi;
        acik = true;
        s->kayitlarDegisti({k});   // eşitleme aynı kaydı yeniden getirdi
        QTRY_VERIFY_WITH_TIMEOUT(sahte.cagriSayisi > n, 2000);
        s.reset();
    }

    // Başlık/yazar (S20): değerler sunucuya aynen gider; sonuç bilgiBitti ile (başarıda boş metin ve eşitleme isteği,
    // başarısızlıkta metin). Pencere sonucu bununla bilir: ayrıca hata sinyali (bildirim) yayılmaz.
    void bilgi_yazilir()
    {
        SahteKitapSunucusu sahte;
        const auto s = servisKur(sahte);
        QSignalSpy istek(s.get(), &KitapServisi::esitlemeIstendi);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        QSignalSpy bitti(s.get(), &KitapServisi::bilgiBitti);
        s->bilgiYaz(epubKimligi, u"  Fener Defteri "_s, QString());
        QCOMPARE(sahte.bilgiler, (QList<QStringList>{{epubKimligi, u"  Fener Defteri "_s, QString()}}));
        QCOMPARE(istek.size(), 1);
        QCOMPARE(bitti.size(), 1);
        QCOMPARE(bitti.first().at(0).toString(), epubKimligi);
        QCOMPARE(bitti.first().at(1).toString(), QString());
        sahte.bilgiUlasilamaz = true;
        s->bilgiYaz(epubKimligi, u"B"_s, u"Y"_s);
        QCOMPARE(bitti.size(), 2);
        QCOMPARE(bitti.last().at(0).toString(), epubKimligi);
        QCOMPARE(bitti.last().at(1).toString(), M::SUNUCUYA_ULASILAMADI);
        QCOMPARE(istek.size(), 1);
        QCOMPARE(hata.size(), 0);

        SahteKitapSunucusu kapali;
        const auto s2 = servisKur(kapali, nullptr, false);
        QSignalSpy bitti2(s2.get(), &KitapServisi::bilgiBitti);
        QSignalSpy hata2(s2.get(), &KitapServisi::hata);
        s2->bilgiYaz(epubKimligi, u"B"_s, u"Y"_s);
        QCOMPARE(bitti2.size(), 1);
        QCOMPARE(bitti2.first().at(1).toString(), M::ESITLEME_GEREKLI);
        QCOMPARE(hata2.size(), 0);
        QCOMPARE(kapali.cagriSayisi, 0);
    }

    // "Aslını göster": görüntü önbelleğe (<sayfa kökü>/<kitap>/<n>.webp) yazılır, ikinci istek ağa çıkmaz;
    // 404 → SAYFA_GORUNTUSU_YOK; geçersiz numara ve kimlik ağa çıkmaz; toplam sınırı aşılınca en eski düşer; kitap
    // silinince görüntüleri de silinir. Alınamayanın nedeni sinyalin dördüncü değeridir (Görev 14: panel kendisi
    // gösterir); genel `hata` yayılmaz (okuma ekranında ikinci bir bildirim çıkmasın).
    void sayfa_goruntusu_onbellekten()
    {
        SahteKitapSunucusu sahte;
        sahte.sayfalar = {{3, webp(20, '3')}, {4, webp(400, 'd')}, {5, webp(600, 'e')},
                          {6, QByteArray("<html>vekil sayfasi</html>")}, {7, QByteArray("RIFF")}};
        const auto s = servisKur(sahte);
        QSignalSpy goruntu(s.get(), &KitapServisi::sayfaGoruntusu);
        QSignalSpy hata(s.get(), &KitapServisi::hata);
        const QString klasor = sayfaKoku() + u'/' + epubKimligi;
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QCOMPARE(goruntu.size(), 1);
        QCOMPARE(goruntu[0].at(0).toString(), epubKimligi);
        QCOMPARE(goruntu[0].at(1).toInt(), 3);
        QCOMPARE(goruntu[0].at(2).toString(), klasor + u"/3.webp"_s);
        QCOMPARE(goruntu[0].at(3).toString(), QString());
        QFile f(klasor + u"/3.webp"_s);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), webp(20, '3'));
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QCOMPARE(goruntu.size(), 2);
        QCOMPARE(goruntu[1].at(2).toString(), klasor + u"/3.webp"_s);
        QCOMPARE(sahte.sayfaIstekleri, QStringList{epubKimligi + u"/3"_s});   // ikinci istek ağa çıkmadı

        // Beşinci değer: "Yeniden dene" anlamlı mı (A3 genel denetim M3, Android asilHataYenidenDenenir). 404,
        // geçersiz numara ve WebP olmayan yanıt yeniden denenmez; ağ hatası denenir.
        s->sayfaGoruntusuIste(epubKimligi, 9);
        QCOMPARE(goruntu.size(), 3);
        QCOMPARE(goruntu[2].at(2).toString(), QString());
        QCOMPARE(goruntu[2].at(3).toString(), M::SAYFA_GORUNTUSU_YOK);
        QCOMPARE(goruntu[2].at(4).toBool(), false);
        QCOMPARE(hata.size(), 0);
        QVERIFY(!QFile::exists(klasor + u"/9.webp"_s));
        s->sayfaGoruntusuIste(epubKimligi, 0);
        QCOMPARE(goruntu[3].at(4).toBool(), false);
        s->sayfaGoruntusuIste(u"../u-baska"_s, 3);
        QCOMPARE(goruntu.size(), 5);
        QCOMPARE(goruntu[4].at(2).toString(), QString());
        QCOMPARE(goruntu[4].at(3).toString(), M::SAYFA_GORUNTUSU_YOK);
        QCOMPARE(goruntu[4].at(4).toBool(), false);
        QCOMPARE(sahte.sayfaIstekleri.size(), 2);
        sahte.sayfaUlasilamaz = true;
        s->sayfaGoruntusuIste(epubKimligi, 8);
        QCOMPARE(goruntu.last().at(3).toString(), M::SUNUCUYA_ULASILAMADI);
        QCOMPARE(goruntu.last().at(4).toBool(), true);
        sahte.sayfaUlasilamaz = false;
        sahte.sayfaIstekleri.removeLast();

        // WebP olmayan yanıt (araya giren vekil, hatalı sunucu) önbelleğe yazılmaz: sonraki istek yeniden sorar.
        for (int n : {6, 7}) {
            hata.clear();
            s->sayfaGoruntusuIste(epubKimligi, n);
            QCOMPARE(goruntu.last().at(1).toInt(), n);
            QCOMPARE(goruntu.last().at(2).toString(), QString());
            QCOMPARE(goruntu.last().at(3).toString(), M::SAYFA_GORUNTUSU_YOK);
            QCOMPARE(goruntu.last().at(4).toBool(), false);
            QCOMPARE(hata.size(), 0);
            QVERIFY(!QFile::exists(klasor + QStringLiteral("/%1.webp").arg(n)));
        }
        s->sayfaGoruntusuIste(epubKimligi, 6);
        QCOMPARE(sahte.sayfaIstekleri.count(epubKimligi + u"/6"_s), 2);

        s->sayfaOnbellegiAzamiAyarla(1000);
        QTest::qWait(20);
        s->sayfaGoruntusuIste(epubKimligi, 4);
        QTest::qWait(20);
        s->sayfaGoruntusuIste(epubKimligi, 5);   // 20 + 400 + 600 > 1000: en eskisi (3) düşer
        QVERIFY(!QFile::exists(klasor + u"/3.webp"_s));
        QVERIFY(QFile::exists(klasor + u"/4.webp"_s));
        QVERIFY(QFile::exists(klasor + u"/5.webp"_s));

        s->sil(epubKimligi);
        QVERIFY(!QDir(klasor).exists());
    }

    // A3 genel denetim M4 (Android T17 m4/n2 eşi): "Aslını göster" önbelleği hesaba bağlı. Başka hesapla (sunucu ya da
    // belirteç değişti) ilk istekte önceki hesabın görüntüleri silinir; eşitleme kapanınca ya da çıkışta (grubuTemizle)
    // önbellek boşalır. İstek sürerken kitap düştüyse ya da önbellek boşaldıysa gelen görüntü yazılmaz (yetim kalmaz).
    void sayfa_onbellegi_hesaba_bagli()
    {
        struct Kancali : SahteKitapSunucusu {
            std::function<void()> kanca;
            QByteArray sayfaGoruntusu(const QString& k, int n) override
            {
                if (kanca)
                    std::exchange(kanca, nullptr)();
                return SahteKitapSunucusu::sayfaGoruntusu(k, n);
            }
        } sahte;
        sahte.sayfalar = {{3, webp(20, '3')}, {4, webp(20, '4')}};
        QString belirtec = u"tok"_s;
        auto s = std::make_unique<KitapServisi>([&belirtec]() -> std::optional<VeriServisi::SunucuKimligi> {
            return VeriServisi::SunucuKimligi{QUrl(u"http://127.0.0.1:9/"_s), belirtec};
        });
        s->sunucuFabrikasiAyarla(
            [&sahte](const VeriServisi::SunucuKimligi&) { return std::make_unique<Yonlendirici>(sahte); });
        QSignalSpy goruntu(s.get(), &KitapServisi::sayfaGoruntusu);
        const QString klasor = sayfaKoku() + u'/' + epubKimligi;
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QVERIFY(QFile::exists(klasor + u"/3.webp"_s));
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QCOMPARE(sahte.sayfaIstekleri.count(epubKimligi + u"/3"_s), 1);

        belirtec = u"baska"_s;   // başka hesap
        s->sayfaGoruntusuIste(epubKimligi, 4);
        QVERIFY(!QFile::exists(klasor + u"/3.webp"_s));
        QVERIFY(QFile::exists(klasor + u"/4.webp"_s));
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QCOMPARE(sahte.sayfaIstekleri.count(epubKimligi + u"/3"_s), 2);   // önceki hesabın görüntüsü verilmedi

        s->grubuTemizle();   // eşitleme kapandı ya da çıkış
        QVERIFY(!QFileInfo::exists(klasor));

        // İstek sürerken kitap düştü: görüntü yazılmaz, klasör yeniden kurulmaz.
        KitaplarimKaydi k = hazirKayit(epubKimligi, QString(64, u'0'));
        k.kaynakBicimi = u"pdf"_s;
        k.durum = u"hata"_s;
        s->kayitlarDegisti({k});
        sahte.kanca = [&] { s->kayitlarDegisti({}); };
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QVERIFY(!QFileInfo::exists(klasor));
        QCOMPARE(goruntu.last().at(2).toString(), QString());
        // İstek sürerken önbellek boşaldı (eşitleme kapandı): görüntü yazılmaz.
        s->kayitlarDegisti({k});
        sahte.kanca = [&] { s->grubuTemizle(); };
        s->sayfaGoruntusuIste(epubKimligi, 3);
        QVERIFY(!QFileInfo::exists(klasor + u"/3.webp"_s));
        QCOMPARE(goruntu.last().at(2).toString(), QString());
        QCOMPARE(goruntu.last().at(4).toBool(), true);
        s->sayfaGoruntusuIste(epubKimligi, 3);   // sonraki istek olağan
        QVERIFY(QFile::exists(klasor + u"/3.webp"_s));
    }

    // Günlükte başlık, paylaşan adı, kimlik, belirteç ve yol yok (başarı, ret, ağ hatası, önbellek yazılamaması).
    void gunluk_sessiz()
    {
        static QStringList satirlar;
        satirlar.clear();
        QLoggingCategory::setFilterRules(u"kelam.*=true"_s);
        const auto onceki = qInstallMessageHandler(
            [](QtMsgType, const QMessageLogContext&, const QString& m) { satirlar << m; });
        const auto geri = qScopeGuard([&] {
            qInstallMessageHandler(onceki);
            QLoggingCategory::setFilterRules(QString());
        });
        for (const auto& [kod, durum] : QList<QPair<QString, int>>{
                 {QString(), 0}, {u"ag"_s, 0}, {u"internal"_s, 500}, {u"unauthorized"_s, 401}, {u"kota_doldu"_s, 413}}) {
            SahteKitapSunucusu sahte;
            GrupKitabi k = grupKitabi(GRUP1, "kapak");
            k.baslik = u"GizliBaşlık"_s;
            k.paylasan = u"GizliAd"_s;
            sahte.grup = {k};
            const auto s = servisKur(sahte);
            s->grubuYenile(true);   // kapak 404
            sahte.grupHatasi = kod;
            sahte.grupHataDurumu = durum;
            simdi_ += KitapServisi::GRUP_DONGU_ARALIGI_MS;
            s->grubuYenile(false);
            s->paylas(GRUP1, u"GizliAd"_s);
            s->gruptanEkle(GRUP1);
            s->gruptanEkle(GRUP2);
            s->birak(GRUP1);
            s->grubuTemizle();
        }
        {   // önbellek dosyasının yerinde klasör: yazılamaz
            const QString dosya = veriKoku() + u"/grup-kitaplari.json"_s;
            QVERIFY(QDir().mkpath(dosya + u"/dolu"_s));
            SahteKitapSunucusu sahte;
            sahte.grup = {grupKitabi(GRUP1)};
            const auto s = servisKur(sahte);
            QSignalSpy liste(s.get(), &KitapServisi::grupDegisti);
            s->grubuYenile(true);
            QCOMPARE(kimlikler(liste.last()), QStringList{GRUP1});   // raf yine görünür
            QVERIFY(QDir(dosya).removeRecursively());
        }
        QVERIFY(!satirlar.isEmpty());
        for (const QString& satir : std::as_const(satirlar))
            for (const QString& gizli : {u"Gizli"_s, GRUP1, GRUP2, u"tok"_s, veri_.path(), u"grup-k"_s})
                QVERIFY2(!satir.contains(gizli), qPrintable(satir));
    }

    // Vekil: Gruptan rafının süzgeci (G18), kart durumu, son ad, kaydın başlığı; eşitleme kapanınca önbellek gider,
    // uygulama kapanınca kalır.
    void vekil_grup_rafi()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        KilitliSahte sahte;
        sahte.ayarla([](SahteKitapSunucusu& s) {
            GrupKitabi bende = grupKitabi(GRUP2), benim = grupKitabi(GRUP3), adsiz = grupKitabi(epubKimligi);
            bende.bende = true;
            benim.benim = true;
            adsiz.paylasan.clear();
            adsiz.bicim = u"pdf"_s;
            s.grup = {grupKitabi(GRUP1, "kapak"), bende, benim, adsiz};
            s.kapaklar.insert(GRUP1, "kapak");
        });
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        veri->sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        vekil->sunucuFabrikasiAyarla(
            [&sahte](const QUrl&, const QString&) { return std::make_unique<KilitliSahte::Uc>(sahte); });
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->servisCalisiyor(), 5000);
        vekil->grubuYenile();
        QVERIFY(vekil->grupKitaplari().isEmpty());   // eşitleme kapalı: raf yok

        veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-g"_s, u"u1"_s);
        veri->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->eklenebilir(), 5000);
        vekil->grubuYenile();
        QTRY_COMPARE_WITH_TIMEOUT(vekil->grupKitaplari().size(), 2, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->grupKitaplari().at(0).toMap().value(u"kapak"_s).toString().isEmpty(), 5000);
        const QVariantMap ilk = vekil->grupKitaplari().at(0).toMap(), ikinci = vekil->grupKitaplari().at(1).toMap();
        QCOMPARE(ilk.value(u"kimlik"_s).toString(), GRUP1);
        QCOMPARE(ilk.value(u"paylasanMetni"_s).toString(), u"Ahmet %1 paylaştı"_s);
        QCOMPARE(ilk.value(u"bicim"_s).toString(), u"EPUB"_s);
        QCOMPARE(ilk.value(u"ekleniyor"_s).toBool(), false);
        QVERIFY(QUrl(ilk.value(u"kapak"_s).toString()).isLocalFile());
        QCOMPARE(ikinci.value(u"paylasanMetni"_s).toString(), M::PAYLASAN_ADSIZ);
        QCOMPARE(ikinci.value(u"bicim"_s).toString(), u"PDF"_s);

        // Paylaşma: ad sunucunun yazacağı biçimde gider ve bu cihazda hatırlanır; sürerken ikinci basış yok sayılır.
        QSignalSpy bitti(vekil, &KitapVekili::paylasimBitti);
        QSignalSpy bildirim(vekil, &KitapVekili::bildirim);
        QSignalSpy adDegisti(vekil, &KitapVekili::sonPaylasimAdiDegisti);
        vekil->paylas(GRUP3, u"  Ayşe \n K. "_s);
        vekil->paylas(GRUP3, u"  Ayşe \n K. "_s);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.size(), 1, 5000);
        // A4 I1 (Android PaylasimDenetcisi): başarı iletisi, pencerenin kapanmasından (paylasimBitti) önce.
        QCOMPARE(bildirim.size(), 1);
        QCOMPARE(bildirim.last().at(0).toString(), M::PAYLASILDI);
        QCOMPARE(sahte.al([](SahteKitapSunucusu& s) { return s.paylasilanlar; }),
                 (QList<QPair<QString, QString>>{{GRUP3, u"Ayşe K."_s}}));
        QCOMPARE(vekil->sonPaylasimAdi(), u"Ayşe K."_s);
        QCOMPARE(adDegisti.size(), 1);
        sahte.ayarla([](SahteKitapSunucusu& s) { s.grupta = true; });
        vekil->birak(GRUP3);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.size(), 2, 5000);
        QCOMPARE(bildirim.size(), 2);
        QCOMPARE(bildirim.last().at(0).toString(), M::HALA_GRUPTA);   // "bırakıldı" değil (Android'deki sıra)
        sahte.ayarla([](SahteKitapSunucusu& s) { s.grupta = false; });
        vekil->birak(GRUP3);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.size(), 3, 5000);
        QCOMPARE(bildirim.size(), 3);
        QCOMPARE(bildirim.last().at(0).toString(), M::PAYLASIM_BIRAKILDI);

        // Ekleme: kart "ekleniyor" olur, çift basış tek istek; kayıt gelince raftan kalkar ve Kitaplarım'da belirir.
        vekil->gruptanEkle(epubKimligi);
        vekil->gruptanEkle(epubKimligi);
        QCOMPARE(vekil->grupKitaplari().at(1).toMap().value(u"ekleniyor"_s).toBool(), true);
        QTRY_COMPARE_WITH_TIMEOUT(sahte.al([](SahteKitapSunucusu& s) { return int(s.eklenenler.size()); }), 1, 5000);
        esitleme.telefonYazar(u"kitaplarim"_s, epubKimligi,
                              QJsonObject{{u"title"_s, u"Kayıttaki Ad"_s}, {u"author"_s, u"Yazar"_s},
                                          {u"durum"_s, u"donusturuluyor"_s}, {u"kaynakBicimi"_s, u"pdf"_s},
                                          {u"ekleyen"_s, u"grup"_s}, {u"paylasildi"_s, false}},
                              Hlc::bicim(QDateTime::currentMSecsSinceEpoch() - 5000, 0, TELEFON));
        veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(vekil->kitaplar().size(), 1, 5000);
        QCOMPARE(vekil->grupKitaplari().size(), 1);
        const QVariantMap kitap = vekil->kitaplar().first().toMap();
        QCOMPARE(kitap.value(u"baslik"_s).toString(), u"Kayıttaki Ad"_s);
        QCOMPARE(kitap.value(u"bicim"_s).toString(), u"PDF"_s);
        QCOMPARE(kitap.value(u"gruptan"_s).toBool(), true);
        QCOMPARE(kitap.value(u"paylasildi"_s).toBool(), false);
        QCOMPARE(vekil->acilmazNedeni(epubKimligi), M::HENUZ_HAZIR_DEGIL);
        QCOMPARE(sahte.al([](SahteKitapSunucusu& s) { return int(s.eklenenler.size()); }), 1);

        // Okuma yüzeyleri de kaydın adını verir, paketin meta.title'ını değil.
        QVERIFY(QDir().mkpath(kok() + u'/' + epubKimligi));
        QVERIFY(QFile::copy(fiksturKlasoru() + u'/' + epubKimligi + u"/book.json"_s,
                            kok() + u'/' + epubKimligi + u"/book.json"_s));
        QCOMPARE(ortakKulliyat()->kitap(epubKimligi)->baslik, u"Kayıttaki Ad"_s);

        // Uygulama kapanırken önbellek kalır; açılınca ağsız görünür.
        sahte.ayarla([](SahteKitapSunucusu& s) { s.cevrimdisi = true; });
        veri->durdur();
        QVERIFY(vekil->grupKitaplari().isEmpty());
        QVERIFY(QFile::exists(veriKoku() + u"/grup-kitaplari.json"_s));
        hesapYaz(dizin, u"tok-g"_s);   // gerçek uygulamada kimlik açılışta sır deposundan gelir
        veri->sirDeposuFabrikasiAyarla([yol = sirYolu(dizin)](const QString&) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(yol);
        });
        veri->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(vekil->grupKitaplari().size(), 1, 5000);

        // Eşitleme bu cihazda kapandı: raf hemen, önbellek ardından gider.
        veri->onayiReddet();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->grupKitaplari().isEmpty(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(veriKoku() + u"/grup-kitaplari.json"_s), 5000);

        // Çıkışın hemen ardından kapanan uygulama önbelleği silememiş olabilir: sonraki açılışta silinir.
        veri->durdur();
        QVERIFY(GrupOnbellegi(veriKoku()).yaz({QString(), {grupKitabi(GRUP1)}}, u"eski"_s));
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(veriKoku() + u"/grup-kitaplari.json"_s), 5000);

        veri->durdur();
        veri->sirDeposuFabrikasiAyarla({});
        veri->sunucuFabrikasiAyarla({});
        vekil->sunucuFabrikasiAyarla({});
    }

    // Vekil (denetim I-1): başka hesapta hazırlanan paket bekletilir; o hesap bağlanınca kendiliğinden yüklenir.
    void vekil_bekletilen_paket_sahibi_baglaninca_surer()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        KilitliSahte sahte;
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        veri->sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        vekil->sunucuFabrikasiAyarla(
            [&sahte](const QUrl&, const QString&) { return std::make_unique<KilitliSahte::Uc>(sahte); });
        const QUrl adres(u"http://127.0.0.1:9/"_s);
        const auto yuklemeler = [&] { return sahte.al([](SahteKitapSunucusu& s) { return s.yuklemeBaslatSayisi; }); };
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(veri->hazir() && veri->hesapBelirlendi(), 5000);
        veri->kimlikAyarla(adres, u"tok-1"_s, u"u1"_s);
        veri->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->eklenebilir(), 5000);
        QCOMPARE(vekil->baglantiSunucusu()({})->sahip, (VeriServisi::SunucuKimligi{adres, u"tok-1"_s, u"u1"_s}.sahip()));

        vekil->geciciPaketiEkle(rastgeleMetin(u"v1.txt"_s, 100), VeriServisi::SunucuKimligi{adres, {}, u"u2"_s}.sahip());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->ekleme().isEmpty(), 5000);   // şerit asılı kalmaz
        QCOMPARE(yuklemeler(), 0);

        veri->kimlikAyarla(adres, u"tok-2"_s, u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->eklenebilir(), 5000);
        QCOMPARE(yuklemeler(), 0);
        veri->onayVer();
        QTRY_COMPARE_WITH_TIMEOUT(yuklemeler(), 1, 5000);

        veri->durdur();
        veri->sunucuFabrikasiAyarla({});
        vekil->sunucuFabrikasiAyarla({});
    }

    // Vekil: eklenen kitabın kaydı hiç gelmezse (başka cihazdan silinmiş) kart yeni listeyle serbest kalır; raftan düşüp
    // dönen kitabın kapağı yeniden inene dek boş, sonra doludur.
    void vekil_karti_takilmaz_kapak_yenilenir()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        KilitliSahte sahte;
        sahte.ayarla([](SahteKitapSunucusu& s) {
            s.grup = {grupKitabi(GRUP1, "kapak-d"), grupKitabi(GRUP2)};
            s.kapaklar.insert(GRUP1, "kapak-d");
        });
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        veri->sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        vekil->sunucuFabrikasiAyarla(
            [&sahte](const QUrl&, const QString&) { return std::make_unique<KilitliSahte::Uc>(sahte); });
        const auto kart = [&](const QString& kimlik) {
            for (const QVariant& k : vekil->grupKitaplari())
                if (k.toMap().value(u"kimlik"_s).toString() == kimlik)
                    return k.toMap();
            return QVariantMap{};
        };
        // Grupta olmayan kitabı eklemek 404 alır: liste aralık beklenmeden yenilenir.
        const auto listeyiYenilet = [&] {
            const int once = sahte.al([](SahteKitapSunucusu& s) { return int(s.listeIstekleri.size()); });
            vekil->gruptanEkle(GRUP3);
            return QTest::qWaitFor([&] {
                return sahte.al([](SahteKitapSunucusu& s) { return int(s.listeIstekleri.size()); }) > once;
            }, 5000);
        };
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(veri->hazir() && veri->hesapBelirlendi(), 5000);
        veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-d"_s, u"u1"_s);
        veri->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->eklenebilir(), 5000);
        vekil->grubuYenile();
        QTRY_VERIFY_WITH_TIMEOUT(!kart(GRUP1).value(u"kapak"_s).toString().isEmpty(), 5000);

        vekil->gruptanEkle(GRUP2);
        QTRY_COMPARE_WITH_TIMEOUT(sahte.al([](SahteKitapSunucusu& s) { return s.eklenenler.contains(GRUP2); }), true, 5000);
        QCOMPARE(kart(GRUP2).value(u"ekleniyor"_s).toBool(), true);
        sahte.ayarla([](SahteKitapSunucusu& s) {
            s.grup = {grupKitabi(GRUP2)};   // GRUP2 başka cihazdan silindi (bende değil), GRUP1 geçici olarak düştü
            s.kapaklar.clear();
        });
        QVERIFY(listeyiYenilet());
        QTRY_VERIFY_WITH_TIMEOUT(kart(GRUP1).isEmpty(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(kart(GRUP2).contains(u"ekleniyor"_s) && !kart(GRUP2).value(u"ekleniyor"_s).toBool(), 5000);

        sahte.ayarla([](SahteKitapSunucusu& s) { s.grup.append(grupKitabi(GRUP1, "kapak-d")); });
        QVERIFY(listeyiYenilet());
        QTRY_VERIFY_WITH_TIMEOUT(!kart(GRUP1).isEmpty(), 5000);
        QCOMPARE(kart(GRUP1).value(u"kapak"_s).toString(), QString());   // silinmiş dosyanın yolu verilmez
        sahte.ayarla([](SahteKitapSunucusu& s) { s.kapaklar.insert(GRUP1, "kapak-d"); });
        QVERIFY(listeyiYenilet());
        QTRY_VERIFY_WITH_TIMEOUT(!kart(GRUP1).value(u"kapak"_s).toString().isEmpty(), 5000);
        QVERIFY(QFile::exists(QUrl(kart(GRUP1).value(u"kapak"_s).toString()).toLocalFile()));

        veri->durdur();
        veri->sunucuFabrikasiAyarla({});
        vekil->sunucuFabrikasiAyarla({});
    }

    // Sunucuda bulunmayan kitap (yalnizBurada): paketi inmemişse indirilmez; inmişse kaydın durumuna bakılmadan açılır.
    void yalniz_buradaki_kitap_sunucuya_sorulmaz_data()
    {
        QTest::addColumn<QString>("bicim");
        QTest::addColumn<QString>("durum");
        QTest::newRow("epub") << u"epub"_s << u"hazir"_s;
        QTest::newRow("epub, hatali kayit") << u"epub"_s << u"hata"_s;
        QTest::newRow("pdf, suren ceviri") << u"pdf"_s << u"donusturuluyor"_s;
        QTest::newRow("pdf, hatali kayit") << u"pdf"_s << u"hata"_s;
    }

    void yalniz_buradaki_kitap_sunucuya_sorulmaz()
    {
        QFETCH(QString, bicim);
        QFETCH(QString, durum);
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const QString ozet = ozetOku(epubKimligi);
        {
            const auto s = servisKur(sahte);
            s->kayitlarDegisti({hazirKayit(epubKimligi, ozet)});
        }
        sahte.cagriSayisi = 0;
        const auto s = servisKur(sahte);
        s->yoklamaAyarla(5, 5000, 5);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        KitaplarimKaydi inmis = hazirKayit(epubKimligi, QString(64, u'b')), inmemis = hazirKayit(metinKimligi, QString(64, u'a'));
        inmis.kaynakBicimi = bicim;
        inmis.durum = durum;
        inmis.yalnizBurada = inmemis.yalnizBurada = true;
        s->kayitlarDegisti({inmis, inmemis});
        QTest::qWait(50);   // yoklama saati kurulmuş olsaydı sorardı
        s->yenidenDene();
        QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"denetleniyor,hazir"_s);
        QCOMPARE(yerelDurumlar(yerel, metinKimligi), QString());
        QCOMPARE(sahte.cagriSayisi, 0);
        KitaplarimOgesi o;
        o.kayit = inmis;
        o.yerelDurum = u"hazir"_s;
        QVERIFY(kitapAcilir(o) && raftaGosterilir(o));

        // Sunucuda yeniden belirir: olağan kitap; yeni paketi iner.
        inmis.yalnizBurada = false;
        inmis.kaynakBicimi = u"epub"_s;
        inmis.durum = u"hazir"_s;
        inmis.paketOzeti = ozet;
        s->kayitlarDegisti({inmis});
        QCOMPARE(yerel.last().at(1).toString(), u"hazir"_s);
    }

    // Sunucuda olmayan kitabın dosyası son kopyadır: açılış denetiminden geçmese de silinmez.
    void yalniz_buradaki_bozuk_kopya_silinmez_data()
    {
        QTest::addColumn<QString>("dosya");
        QTest::addColumn<QByteArray>("eski");
        QTest::addColumn<QByteArray>("yeni");
        QTest::addColumn<QString>("sonDurum");
        QTest::newRow("metin kaymis") << u"/chunks/1-3.json"_s << QByteArray("Tablodan") << QByteArray("Tabloden") << u"guncelle"_s;
        QTest::newRow("bolum okunamiyor") << u"/chunks/1-3.json"_s << QByteArray("{") << QByteArray("") << QString();
    }

    void yalniz_buradaki_bozuk_kopya_silinmez()
    {
        QFETCH(QString, dosya);
        QFETCH(QByteArray, eski);
        QFETCH(QByteArray, yeni);
        QFETCH(QString, sonDurum);
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        servisKur(sahte)->kayitlarDegisti({k});
        const QString klasor = kok() + u'/' + epubKimligi;
        QFile f(klasor + dosya);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bozuk = f.readAll().replace(eski, yeni);
        f.close();
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(bozuk) == bozuk.size());
        f.close();
        ortakKulliyat()->kitaplarimUnut(epubKimligi);

        k.yalnizBurada = true;
        const auto s = servisKur(sahte);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        s->kayitlarDegisti({k});
        s->yenidenDene();
        QVERIFY(QFile::exists(klasor + u"/book.json"_s) && QFile::exists(klasor + dosya));
        if (sonDurum.isEmpty())
            QVERIFY(yerel.isEmpty() || yerel.last().at(1).toString() != u"hazir");
        else
            QCOMPARE(yerel.last().at(1).toString(), sonDurum);
    }

    // Yeniden denetim m-2, k-1: bu oturumda çekme bitmeden sunucuda kopya olduğu bilinmez (eşitleme burada ya da başka
    // cihazda kapatıldı, ilk çekme yarıda kaldı; kayıt daha işaretlenmedi). Denetimden geçmeyen kopya silinmez, kimlik
    // yüklü olsa ve yenidenDene gelse de (vekil açılışta önceki oturumun "son eşitleme"siyle çağırır). Çekme bitince
    // olağan yol: silinir, eksik olan yeniden iner.
    void cekmesiz_bozuk_kopya_silinmez_data()
    {
        QTest::addColumn<QString>("bicim");
        QTest::addColumn<QString>("durum");
        QTest::addColumn<bool>("eksik");
        QTest::newRow("epub, metin kaymis") << u"epub"_s << u"hazir"_s << false;
        QTest::newRow("epub, dosya eksik") << u"epub"_s << u"hazir"_s << true;
        QTest::newRow("pdf, hatali kayit, metin kaymis") << u"pdf"_s << u"hata"_s << false;
        QTest::newRow("pdf, hatali kayit, dosya eksik") << u"pdf"_s << u"hata"_s << true;
    }

    void cekmesiz_bozuk_kopya_silinmez()
    {
        QFETCH(QString, bicim);
        QFETCH(QString, durum);
        QFETCH(bool, eksik);
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        servisKur(sahte)->kayitlarDegisti({k});
        const QString kitap = kok() + u'/' + epubKimligi + u"/book.json"_s;
        kopyayiBoz(eksik);
        k.kaynakBicimi = bicim;
        k.durum = durum;
        sahte.cagriSayisi = 0;

        const QString beklenen = eksik ? u"yok"_s : u"guncelle"_s;
        for (const bool kimlikVar : {false, true, false, true}) {
            const auto s = servisKur(sahte, nullptr, kimlikVar, false);
            QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
            s->kayitlarDegisti({k});
            s->yenidenDene();
            QVERIFY(QFile::exists(kitap));
            QCOMPARE(yerel.isEmpty() ? u"yok"_s : yerel.last().at(1).toString(), beklenen);
            QVERIFY(!QFile::exists(kok() + u"/.eksik-"_s + epubKimligi));   // indirme denenmedi, sayılmaz
        }
        QCOMPARE(sahte.cagriSayisi, 0);

        // Kopya, sunucuda olmadığı anlaşılınca da kalır.
        KitaplarimKaydi isaretli = k;
        isaretli.yalnizBurada = true;
        servisKur(sahte)->kayitlarDegisti({isaretli});
        QVERIFY(QFile::exists(kitap));

        const auto s = servisKur(sahte, nullptr, true, false);
        QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
        s->kayitlarDegisti({k});
        QVERIFY(QFile::exists(kitap));
        s->cekmeDurumuAl(true);
        const bool iner = eksik && bicim == u"epub";
        QCOMPARE(QFile::exists(kitap), iner);
        QCOMPARE(sahte.cagriSayisi > 0, iner);
        if (bicim == u"epub")
            QCOMPARE(yerel.last().at(1).toString(), iner ? u"hazir"_s : u"guncelle"_s);
    }

    // Kapanış izni hemen düşürür: kimlik gidince de, çekme durumu düşünce de (hesap ya da epoch değişti).
    void cekme_durumu_dusunce_bozuk_kopya_silinmez()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        servisKur(sahte)->kayitlarDegisti({k});
        kopyayiBoz(false);
        for (const bool kimlikKalir : {false, true}) {
            bool kimlikVar = true;
            KitapServisi s([&kimlikVar]() -> std::optional<VeriServisi::SunucuKimligi> {
                return kimlikVar ? std::optional(kimlik()) : std::nullopt;
            });
            s.cekmeDurumuAl(true);
            kimlikVar = kimlikKalir;
            if (kimlikKalir)
                s.cekmeDurumuAl(false);
            s.kayitlarDegisti({k});
            QVERIFY(QFile::exists(kok() + u'/' + epubKimligi + u"/book.json"_s));
        }
    }

    // m-2, üçüncü yer: önceki oturumda "guncelle" kalan kitabın diskteki eski kopyası.
    void cekmesiz_guncelle_kopyasi_silinmez()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        servisKur(sahte)->kayitlarDegisti({k});
        kopyayiBoz(false);
        guncelleIsareti::yaz(kok(), epubKimligi, k.paketOzeti);
        const QString kitap = kok() + u'/' + epubKimligi + u"/book.json"_s;
        for (const bool kimlikVar : {false, true}) {
            const auto s = servisKur(sahte, nullptr, kimlikVar, false);
            QSignalSpy yerel(s.get(), &KitapServisi::yerelDegisti);
            s->kayitlarDegisti({k});
            s->yenidenDene();
            QVERIFY(QFile::exists(kitap));
            if (kimlikVar)
                s->cekmeDurumuAl(true);   // okunamayan kopya tutulmaz (önceki kural)
            QCOMPARE(yerelDurumlar(yerel, epubKimligi), u"guncelle"_s);
            QCOMPARE(QFile::exists(kitap), !kimlikVar);
        }
    }

    // m-2: açılışta kimlik daha yüklenmemişken eksik bulunan kopya, eşitlenince olağan yoldan yeniden iner; kimlik gelir
    // gelmez değil: eşitleme yeniden açıldıysa kayıt önce "yalnız bu cihazda" işaretini alabilmeli.
    void kimliksiz_eksik_kopya_esitlenince_iner()
    {
        SahteKitapSunucusu sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        KitaplarimKaydi k = hazirKayit(epubKimligi, ozetOku(epubKimligi));
        servisKur(sahte)->kayitlarDegisti({k});
        const QString klasor = kok() + u'/' + epubKimligi;
        for (const bool isaretlenir : {false, true}) {   // ilki kopyayı onarır
            kopyayiBoz(true);
            sahte.cagriSayisi = 0;
            bool bagli = false;
            KitapServisi s([&bagli]() -> std::optional<VeriServisi::SunucuKimligi> {
                return bagli ? std::optional(kimlik()) : std::nullopt;
            });
            s.sunucuFabrikasiAyarla([&sahte](const VeriServisi::SunucuKimligi&) { return std::make_unique<Yonlendirici>(sahte); });
            QSignalSpy yerel(&s, &KitapServisi::yerelDegisti);
            s.kayitlarDegisti({k});
            bagli = true;
            s.hesapDegisti();
            s.kayitlarDegisti({k});   // çekme sürerken gelen liste
            s.yenidenDene();
            QVERIFY(QFile::exists(klasor + u"/book.json"_s));
            QCOMPARE(sahte.cagriSayisi, 0);
            KitaplarimKaydi son = k;
            son.yalnizBurada = isaretlenir;
            s.kayitlarDegisti({son});
            s.cekmeDurumuAl(true);
            QVERIFY(QFile::exists(klasor + u"/book.json"_s));
            QCOMPARE(QFile::exists(klasor + u"/chunks/1-3.json"_s), !isaretlenir);
            QCOMPARE(yerel.last().at(1).toString(), isaretlenir ? u"yok"_s : u"hazir"_s);
        }
    }

    // Denetim C-1: eşitleme her cihazda kapatılınca sunucu eklenen kitapları siler. Yeniden açılınca cihaza inmiş kitap
    // yerinde kalır, okunur, notları durur ve "yalnız bu cihazda" diye görünür; yeniden açılışta da. Elle kaldırma
    // sunucusuz, eşitleme kapalıyken de olur.
    void esitleme_kapatilip_acilinca_kitaplar_kalir()
    {
        UctanUca o;
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        QVERIFY(!o.isaretli(epubKimligi));

        o.veri->onayiGeriAl();
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->eklenebilir(), 5000);
        QVERIFY(!o.esitleme.kayit(u"kitaplarim"_s, epubKimligi));
        QVERIFY(o.bagla());
        QVERIFY(o.esitleyip([&] { return o.isaretli(epubKimligi); }));
        QTRY_VERIFY_WITH_TIMEOUT(o.okunur(epubKimligi), 5000);
        QVERIFY(UctanUca::paketVar());
        QCOMPARE(o.vekil->acilmazNedeni(epubKimligi), QString());

        // Yeniden açılış: işaret ve kopya kalır; sunucuya bu kitap için hiçbir şey sorulmaz.
        o.veri->durdur();
        o.sahte.ayarla([](SahteKitapSunucusu& s) { s.cagriSayisi = 0; s.istenenDosyalar.clear(); });
        QVERIFY(o.baslat());
        QTRY_VERIFY_WITH_TIMEOUT(o.isaretli(epubKimligi) && o.okunur(epubKimligi), 5000);
        QVERIFY(UctanUca::paketVar());
        QCOMPARE(o.silinen.size(), 0);

        // Elle kaldırma: eşitleme bu bilgisayarda kapalıyken.
        o.veri->onayiReddet();
        QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->eklenebilir(), 5000);
        QVERIFY(o.isaretli(epubKimligi));
        o.vekil->sil(epubKimligi);
        QTRY_VERIFY_WITH_TIMEOUT(o.kart(epubKimligi).isEmpty(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(kok() + u'/' + epubKimligi), 5000);
        QCOMPARE(o.silinen.size(), 1);
        QCOMPARE(o.sahte.al([](SahteKitapSunucusu& s) { return s.istenenDosyalar.size(); }), 0);
        QCOMPARE(o.verilerYerinde(), QString());
    }

    // Denetim Ö-1: sunucu yedekten döner (epoch yükselir), yedekten sonra eklenen kitap orada yoktur. İnmiş kitap kalır;
    // inmemiş olanın açılamayan satırı rafta ve aramada görünmez ama silinmiş sayılmaz (kitapSilindi yok, notu durur,
    // Gruptan rafından yeniden eklenebilir). Sunucuda yeniden belirince işaret kalkar; gerçek mezar siler.
    void sunucu_yedekten_donunce_kitaplar_kalir()
    {
        UctanUca o;
        o.sahte.ayarla([](SahteKitapSunucusu& s) { s.grup = {grupKitabi(GRUP1)}; });
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet);
        o.sunucuda(GRUP1, QString());   // paketi hiç inmedi
        o.sunucuda(GRUP2, QString());   // yedekte de var
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi) && o.vekil->kitaplar().size() == 3; }));

        o.esitleme.bosalt();
        o.sunucuda(GRUP2, QString());
        QVERIFY(o.esitleyip([&] { return o.isaretli(epubKimligi); }));
        QTRY_VERIFY_WITH_TIMEOUT(o.okunur(epubKimligi), 5000);
        QVERIFY(UctanUca::paketVar());
        QVERIFY(o.kart(GRUP1).isEmpty());
        QVERIFY(!o.kart(GRUP2).isEmpty() && !o.isaretli(GRUP2));
        QCOMPARE(o.vekil->ogeler().size(), 2);
        QVERIFY(o.vekil->acilmazNedeni(GRUP1) != M::KITAP_SILINDI);
        o.vekil->grubuYenile();
        const auto grupta = [&] {
            const QVariantList l = o.vekil->grupKitaplari();
            return std::any_of(l.cbegin(), l.cend(),
                               [](const QVariant& k) { return k.toMap().value(u"kimlik"_s).toString() == GRUP1; });
        };
        QTRY_VERIFY_WITH_TIMEOUT(grupta(), 5000);
        QCOMPARE(o.silinen.size(), 0);

        // Yeniden belirir: işaret kendiliğinden kalkar, kopya okunur kalır, gizlenen satır döner.
        o.sunucuda(epubKimligi, o.ozet);
        o.sunucuda(GRUP1, QString());
        QVERIFY(o.esitleyip([&] { return !o.isaretli(epubKimligi) && !o.kart(GRUP1).isEmpty(); }));
        QVERIFY(o.okunur(epubKimligi));
        QVERIFY(!grupta());
        QCOMPARE(o.silinen.size(), 0);

        o.sunucuda(epubKimligi, {}, true);
        QVERIFY(o.esitleyip([&] { return o.kart(epubKimligi).isEmpty(); }));
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(kok() + u'/' + epubKimligi), 5000);
        QCOMPARE(o.silinen.size(), 1);
        QCOMPARE(o.verilerYerinde(), QString());
    }

    // Yeniden denetim m-1: kitap silinip yeniden eklendi, sonra sunucu silindiği ana döndü (epoch yükselir). Gelen eski
    // mezar inmiş kitabı ve dosyasını silmez, "yalnız bu cihazda" yapar; sonradan silinen kitap dosyasıyla gider.
    void yedekten_donen_eski_mezar_kitabi_silmez()
    {
        const auto simdi = [] { return QDateTime::currentMSecsSinceEpoch(); };
        const QString klasor = kok() + u'/' + epubKimligi;
        UctanUca o;
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet, false, simdi() - 5000);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        const qint64 mezar = simdi() - 4000;
        o.sunucuda(epubKimligi, {}, true, mezar);
        QVERIFY(o.esitleyip([&] { return o.kart(epubKimligi).isEmpty(); }));
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(klasor), 5000);
        o.sunucuda(epubKimligi, o.ozet, false, simdi() - 3000);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        o.silinen.clear();

        o.esitleme.bosalt();
        o.sunucuda(epubKimligi, {}, true, mezar);
        QVERIFY(o.esitleyip([&] { return o.isaretli(epubKimligi) || o.kart(epubKimligi).isEmpty(); }));
        QVERIFY(o.isaretli(epubKimligi));
        QTRY_VERIFY_WITH_TIMEOUT(o.okunur(epubKimligi), 5000);
        QVERIFY(UctanUca::paketVar());
        QCOMPARE(o.silinen.size(), 0);

        o.sunucuda(epubKimligi, o.ozet, false, simdi() - 2000);
        QVERIFY(o.esitleyip([&] { return !o.isaretli(epubKimligi) && o.okunur(epubKimligi); }));
        o.sunucuda(epubKimligi, {}, true, simdi() - 1000);
        QVERIFY(o.esitleyip([&] { return o.kart(epubKimligi).isEmpty(); }));
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(klasor), 5000);
        QCOMPARE(o.silinen.size(), 1);
        QCOMPARE(o.verilerYerinde(), QString());
    }

    // Birleşik dal denetimi I1 (A3-28): sunucuda kopyası kalmamış kitap hesap değişince silinmez; paketi sahibinin kenarında
    // durur, öbür hesaplarda (yeniden açılışta da) görünmez, sahibi dönünce notuyla gelir. A→B→C→A ve A→B→A.
    void hesap_degisince_son_kopya_sahibiyle_doner()
    {
        UctanUca o;
        QVERIFY(o.sonKopya());
        for (const QString& hesap : {u"u2"_s, u"u3"_s}) {
            o.gec(hesap);
            QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
            QCOMPARE(UctanUca::damga(UctanUca::kenar(u"u1"_s)), u"A"_s);
        }
        o.veri->durdur();
        QVERIFY(o.baslat());
        QTest::qWait(1300);   // açılış süpürmesi de
        QVERIFY(o.gorunmuyor());
        QCOMPARE(UctanUca::damga(UctanUca::kenar(u"u1"_s)), u"A"_s);
        o.gec(u"u1"_s);
        QVERIFY(o.sonKopyaDondu());
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        o.gec(u"u1"_s);
        QVERIFY(o.sonKopyaDondu());
        // Baştan çekme: sunucuda yok, işaretli ve okunur kalır; hiçbir şey sorulmaz.
        o.sahte.ayarla([](SahteKitapSunucusu& s) { s.istenenDosyalar.clear(); });
        QVERIFY(o.bagla());
        QVERIFY(o.esitleyip([&] { return o.veri->esitlemeDurumu().value(u"cekmeBitti"_s).toBool(); }));
        QVERIFY(o.sonKopyaDondu());
        QCOMPARE(o.sahte.al([](SahteKitapSunucusu& s) { return s.istenenDosyalar.size(); }), 0);
        QCOMPARE(o.verilerYerinde(), QString());
    }

    // A3-30: oturum bitince (401 ya da çıkış) sunucudaki kopya bilinmez olur. Sunucu kitabı sonradan mezarsız siler (hesap
    // Takip'ten silinir, eşitleme başka cihazda kapatılır), bu bilgisayar öğrenemez: başka hesap bağlanınca kitap kenara
    // alınır, dönünce gelir. Uygulama arada yeniden açılsa da böyledir.
    void oturum_bitince_kitap_kenara_alinir_data()
    {
        QTest::addColumn<bool>("reddedilir");
        QTest::addColumn<bool>("yenidenAcilir");
        QTest::newRow("401") << true << false;
        QTest::newRow("401, yeniden acilir") << true << true;
        QTest::newRow("cikis, baska cihazda kapanir") << false << false;
        QTest::newRow("cikis, baska cihazda kapanir, yeniden acilir") << false << true;
    }
    void oturum_bitince_kitap_kenara_alinir()
    {
        QFETCH(bool, reddedilir);
        QFETCH(bool, yenidenAcilir);
        UctanUca o;
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        UctanUca::damgala(u"A"_s);
        if (reddedilir) {
            o.esitleme.bosalt();
            o.esitleme.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.insert(u"tok-u"_s); });
            QSignalSpy red(o.veri, &VeriVekili::kimlikReddedildi);
            QVERIFY(o.esitleyip([&] { return red.size() == 1; }));
        } else {
            o.veri->cikisYap();
            QTRY_VERIFY_WITH_TIMEOUT(!o.vekil->eklenebilir(), 10000);
            o.esitleme.istemci(u"tok-telefon"_s)->onay(false);
        }
        QVERIFY(!o.esitleme.kayit(u"kitaplarim"_s, epubKimligi));
        QVERIFY(o.okunur(epubKimligi));   // sahibi çıkmışken de kitap yerinde
        if (yenidenAcilir) {
            o.veri->durdur();
            QVERIFY(o.baslat());
        }
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        QCOMPARE(UctanUca::damga(UctanUca::kenar(u"u1"_s)), u"A"_s);
        o.gec(u"u1"_s);
        QVERIFY(o.sonKopyaDondu());
        QCOMPARE(o.verilerYerinde(), QString());
    }

    // Oturum kapanmadan geçilince, sunucuda kopyası bilinen kitap bugünkü gibi silinir, dönünce yeniden iner.
    void hesap_degisince_bilinen_kitap_yeniden_iner()
    {
        UctanUca o;
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        UctanUca::damgala(u"A"_s);
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        QVERIFY(!QFileInfo::exists(kok() + u"/.kenar"_s));
        QVERIFY(o.bagla());
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        QCOMPARE(UctanUca::damga(), QString());
        QVERIFY(!o.isaretli(epubKimligi));
    }

    // Süreç, hesap değişimi yazıldıktan sonra paket taşınmadan ölür: iki yönde de açılış kaldığı yerden sürdürür.
    void hesap_degisirken_surec_olurse_kitap_kaybolmaz()
    {
        const QString klasor = UctanUca::klasor(), kenar = UctanUca::kenar(u"u1"_s);
        UctanUca o;
        QVERIFY(o.sonKopya());
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        o.veri->durdur();
        QVERIFY(QDir().rename(kenar, klasor));   // hiç taşınmamış gibi
        QTest::qWait(1300);
        QVERIFY(o.baslat());
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        QCOMPARE(UctanUca::damga(kenar), u"A"_s);
        o.gec(u"u1"_s);
        QVERIFY(o.sonKopyaDondu());
        o.veri->durdur();
        QVERIFY(QDir().mkpath(QFileInfo(kenar).path()) && QDir().rename(klasor, kenar));   // dönüşte taşınmamış
        QVERIFY(o.baslat());
        QVERIFY(o.sonKopyaDondu());
    }

    // Kimlik dosyanın özetidir: aynı kitap iki hesapta. Herkes kendi kopyasını görür.
    void ayni_kitap_iki_hesapta_karismaz()
    {
        UctanUca o;
        QVERIFY(o.sonKopya());
        o.esitlemeB.telefonYazar(u"kitaplarim"_s, epubKimligi,
                                 QJsonObject{{u"durum"_s, u"hazir"_s}, {u"title"_s, u"Ad"_s}, {u"kaynakBicimi"_s, u"epub"_s},
                                             {u"paketOzeti"_s, o.ozet}, {u"eklenme"_s, qint64(5)}},
                                 Hlc::bicim(QDateTime::currentMSecsSinceEpoch(), 0, TELEFON));
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        o.veri->onayVer();
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi) && !o.isaretli(epubKimligi); }));
        QCOMPARE(UctanUca::damga(), QString());   // kendi indirdiği
        UctanUca::damgala(u"B"_s);
        o.gec(u"u1"_s);   // B'nin kopyası sunucuda biliniyor: silinir
        QVERIFY(o.sonKopyaDondu());
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
        QCOMPARE(UctanUca::damga(UctanUca::kenar(u"u1"_s)), u"A"_s);
        o.gec(u"u1"_s);
        QVERIFY(o.sonKopyaDondu());
    }

    // Kitabın yeni hâli inerken hesap değişir: kopya iş bitince kenara alınır; dönünce yerindedir.
    void indirme_surerken_hesap_degisirse_kopya_kenara_alinir()
    {
        struct Sahte : SahteKitapSunucusu {
            std::function<void()> kanca;
            PaketManifesti paket(QString k) override
            {
                if (kanca)
                    std::exchange(kanca, nullptr)();
                return SahteKitapSunucusu::paket(k);
            }
        } sahte;
        sahte.fiksturKlasoru = fiksturKlasoru();
        sahte.paketKimligi = epubKimligi;
        const auto s = servisKur(sahte);
        const KitapKenari benim{u"a"_s, {}}, baskasinin{u"b"_s, {{u"a"_s, {epubKimligi}}}};
        KitaplarimKaydi kayit = hazirKayit(epubKimligi, sahte.paket(epubKimligi).paketOzeti);
        s->kayitlarDegisti({kayit}, benim);
        QVERIFY(ortakKulliyat()->kitap(epubKimligi).has_value());
        kopyayiBoz(false);   // eldeki, önceki dönüştürmenin kopyası
        kuruluOlarakIsaretle(kok(), epubKimligi, QString(64, u'0'));
        const auto s2 = servisKur(sahte);
        sahte.kanca = [&] { s2->kayitlarDegisti({}, baskasinin); };
        s2->kayitlarDegisti({kayit}, benim);
        QVERIFY(!sahte.kanca);   // indirme gerçekten sürüyordu
        QVERIFY(QFile::exists(kok() + u"/.kenar/a/"_s + epubKimligi + u"/book.json"_s));
        QVERIFY(!QFileInfo::exists(UctanUca::klasor()));
        QVERIFY(!QFileInfo::exists(kok() + u"/.indirme/"_s + epubKimligi));
        QVERIFY(!ortakKulliyat()->kitap(epubKimligi).has_value());
        kayit.yalnizBurada = true;
        s2->kayitlarDegisti({kayit}, benim);
        QVERIFY(UctanUca::paketVar());
        QVERIFY(!QFileInfo::exists(kok() + u"/.kenar"_s));
    }

    // Kenara alınamayan kitap (klasör açılamıyor) silinmez, süpürülmez; sonraki listede yeniden denenir.
    void kenara_alinamayan_kitap_silinmez()
    {
        UctanUca o;
        QVERIFY(o.sonKopya());
        const QString engel = kok() + u"/.kenar"_s;
        QVERIFY(QFile(engel).open(QIODevice::WriteOnly | QIODevice::NewOnly));
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.kart(epubKimligi).isEmpty(), 5000);
        QTest::qWait(1300);
        QCOMPARE(UctanUca::damga(), u"A"_s);
        o.veri->durdur();
        QVERIFY(o.baslat());
        QTest::qWait(300);
        QCOMPARE(UctanUca::damga(), u"A"_s);
        QVERIFY(QFile::remove(engel));
        o.gec(u"u1"_s);
        QVERIFY(o.sonKopyaDondu());
        o.gec(u"u2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.gorunmuyor(), 5000);
    }

    // Yeniden denetim k-1: uygulama kapalıyken eşitleme başka cihazda kapatıldı. Açılışta kimlik ve önceki oturumun "son
    // eşitleme"si var ama sunucuda kitap yok: denetimden geçmeyen kopya 403'e dek de, sonra da kalır; yeniden açılınca
    // "yalnız bu cihazda" olur.
    void baska_cihazda_kapatilinca_bozuk_kopya_kalir()
    {
        UctanUca o;
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        o.veri->durdur();
        kopyayiBoz(true);
        o.esitleme.istemci(u"tok-telefon"_s)->onay(false);
        o.sahte.ayarla([](SahteKitapSunucusu& s) { s.istenenDosyalar.clear(); });

        QVERIFY(o.baslat());
        o.veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-u"_s, u"u1"_s);
        const QString kitap = kok() + u'/' + epubKimligi + u"/book.json"_s;
        QVERIFY(o.esitleyip([&] { return o.veri->esitlemeDurumu().value(u"baskaCihazdaKapandi"_s).toBool(); }));
        QVERIFY(QFile::exists(kitap));
        QVERIFY(o.bagla());
        // Açılamayan işaretli kitabın kartı yoktur: işarete kayıttan bakılır.
        QVERIFY(o.esitleyip([&] {
            const QList<KitaplarimKaydi> l = o.veri->kitaplarim();
            return l.size() == 1 && l.first().yalnizBurada;
        }));
        QTest::qWait(200);
        QVERIFY(QFile::exists(kitap));
        QCOMPARE(o.sahte.al([](SahteKitapSunucusu& s) { return s.istenenDosyalar.size(); }), 0);
        QCOMPARE(o.silinen.size(), 0);
        QCOMPARE(o.verilerYerinde(), QString());
    }

    // Yeniden denetim k-1: açılıştan sonraki çekme yarıda kalır (ağ). Eksik kopya kalır; çekme bitince yeniden iner,
    // gönderim başarısız olsa da (alan dolu: "son eşitleme" yazılmaz).
    void cekme_yarida_kalinca_eksik_kopya_kalir_bitince_iner()
    {
        UctanUca o;
        QVERIFY(o.baslat());
        QVERIFY(o.bagla());
        o.sunucuda(epubKimligi, o.ozet);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        o.veri->durdur();
        kopyayiBoz(true);
        const QString kitap = kok() + u'/' + epubKimligi + u"/book.json"_s;
        const QString bolum = kok() + u'/' + epubKimligi + u"/chunks/1-3.json"_s;
        o.sunucuda(GRUP1, QString());
        o.sunucuda(GRUP2, QString());
        std::atomic_int cekme = 0;
        o.esitleme.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            a.cekIcinde = [&] {
                if (++cekme >= 2)
                    throw AgHatasi("ağ koptu");
            };
        });
        o.sahte.ayarla([](SahteKitapSunucusu& s) { s.cagriSayisi = 0; });

        QVERIFY(o.baslat());
        o.veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-u"_s, u"u1"_s);
        QVERIFY(o.esitleyip([&] { return cekme >= 3; }));
        QTest::qWait(200);
        QVERIFY(!o.veri->esitlemeDurumu().value(u"cekmeBitti"_s).toBool());
        QVERIFY(QFile::exists(kitap));
        QVERIFY(!QFile::exists(bolum));
        QCOMPARE(o.sahte.al([](SahteKitapSunucusu& s) { return s.cagriSayisi; }), 0);

        o.esitleme.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; a.kotaDolu = true; });
        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        o.veri->oturumYaz(epubKimligi, simdi - 60000, simdi, -1, -1);
        QVERIFY(o.esitleyip([&] { return o.okunur(epubKimligi); }));
        QVERIFY(QFile::exists(bolum));
        QVERIFY(o.veri->esitlemeDurumu().value(u"alanDoldu"_s).toBool());
    }

    // Vekil: PDF kaydının alanları (pdf, kontrol, taranmis, duzenlendi; bicim "PDF"); bilgiYaz ve sayfaGoruntusuIste
    // kitap iş parçacığına gider, görüntü file URL olarak döner.
    void vekil_pdf_kaydi()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu esitleme([] { return QDateTime::currentMSecsSinceEpoch(); });
        KilitliSahte sahte;
        sahte.ayarla([](SahteKitapSunucusu& s) { s.sayfalar.insert(2, webp(30, '2')); });
        VeriVekili* veri = VeriVekili::ornek();
        KitapVekili* vekil = KitapVekili::ornek();
        veri->sunucuFabrikasiAyarla([&esitleme](const QUrl&, const QString& token) { return esitleme.istemci(token); });
        vekil->sunucuFabrikasiAyarla(
            [&sahte](const QUrl&, const QString&) { return std::make_unique<KilitliSahte::Uc>(sahte); });
        veri->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(veri->hazir() && veri->hesapBelirlendi(), 5000);
        veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-p"_s, u"u1"_s);
        veri->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->eklenebilir(), 5000);

        const QJsonObject doc{
            {u"durum"_s, u"duraklatildi"_s}, {u"title"_s, u"Fener"_s}, {u"kaynakBicimi"_s, u"pdf"_s},
            {u"duzenlendi"_s, true}, {u"eklenme"_s, qint64(3)},
            {u"pdf"_s, QJsonObject{{u"sayfa"_s, 312}, {u"biten"_s, 140}, {u"tahminiSn"_s, 60}, {u"neden"_s, u"kota"_s},
                                   {u"devamZamani"_s, qint64(1766000000000)}}},
            {u"denetimOzeti"_s, QJsonObject{{u"kontrol"_s, 5}, {u"denetlenemedi"_s, 1}, {u"taranmis"_s, true}}}};
        esitleme.telefonYazar(u"kitaplarim"_s, epubKimligi, doc,
                              Hlc::bicim(QDateTime::currentMSecsSinceEpoch() - 5000, 0, TELEFON));
        veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(vekil->kitaplar().size(), 1, 5000);
        const QVariantMap k = vekil->kitaplar().first().toMap();
        QCOMPARE(k.value(u"bicim"_s).toString(), u"PDF"_s);
        QCOMPARE(k.value(u"durum"_s).toString(), u"duraklatildi"_s);
        QCOMPARE(k.value(u"kontrol"_s).toInt(), 5);
        QCOMPARE(k.value(u"taranmis"_s).toBool(), true);
        QCOMPARE(k.value(u"duzenlendi"_s).toBool(), true);
        const QVariantMap pdf = k.value(u"pdf"_s).toMap();
        QCOMPARE(pdf.value(u"sayfa"_s).toInt(), 312);
        QCOMPARE(pdf.value(u"biten"_s).toInt(), 140);
        QCOMPARE(pdf.value(u"tahminiSn"_s).toInt(), 60);
        QCOMPARE(pdf.value(u"neden"_s).toString(), u"kota"_s);
        QCOMPARE(pdf.value(u"devamZamani"_s).toLongLong(), qint64(1766000000000));

        QSignalSpy goruntu(vekil, &KitapVekili::sayfaGoruntusu);
        vekil->sayfaGoruntusuIste(epubKimligi, 2);
        QTRY_COMPARE_WITH_TIMEOUT(goruntu.size(), 1, 5000);
        QCOMPARE(goruntu.first().at(0).toString(), epubKimligi);
        QCOMPARE(goruntu.first().at(1).toInt(), 2);
        QFile f(QUrl(goruntu.first().at(2).toString()).toLocalFile());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), webp(30, '2'));
        QCOMPARE(goruntu.first().at(3).toString(), QString());
        // Alınamayan sayfa: adres boş, nedeni dördüncü değerde; okuma ekranında ayrıca bildirim çıkmaz.
        QSignalSpy sayfaBildirimi(vekil, &KitapVekili::bildirim);
        vekil->sayfaGoruntusuIste(epubKimligi, 9);
        QTRY_COMPARE_WITH_TIMEOUT(goruntu.size(), 2, 5000);
        QCOMPARE(goruntu.last().at(1).toInt(), 9);
        QCOMPARE(goruntu.last().at(2).toString(), QString());
        QCOMPARE(goruntu.last().at(3).toString(), M::SAYFA_GORUNTUSU_YOK);
        QTest::qWait(50);
        QCOMPARE(sayfaBildirimi.size(), 0);

        // Meşgul durumu vekilde (pencereden bağımsız): sürerken ikinci istek yok sayılır; sonuç bilgiBitti ile.
        QSignalSpy bilgiBitti(vekil, &KitapVekili::bilgiBitti);
        QSignalSpy mesgul(vekil, &KitapVekili::bilgiYazilanlarDegisti);
        vekil->bilgiYaz(epubKimligi, u"Yeni"_s, u"Yazar"_s);
        QCOMPARE(vekil->bilgiYazilanlar(), QStringList{epubKimligi});
        vekil->bilgiYaz(epubKimligi, u"Yeni 2"_s, u"Yazar"_s);   // çift basış
        QTRY_COMPARE_WITH_TIMEOUT(bilgiBitti.size(), 1, 5000);
        QCOMPARE(bilgiBitti.first().at(0).toString(), epubKimligi);
        QCOMPARE(bilgiBitti.first().at(1).toString(), QString());
        QCOMPARE(vekil->bilgiYazilanlar(), QStringList());
        QCOMPARE(mesgul.size(), 2);
        QCOMPARE(sahte.al([](SahteKitapSunucusu& s) { return int(s.bilgiler.size()); }), 1);
        QCOMPARE(sahte.al([](SahteKitapSunucusu& s) { return s.bilgiler.first(); }),
                 (QStringList{epubKimligi, u"Yeni"_s, u"Yazar"_s}));
        sahte.ayarla([](SahteKitapSunucusu& s) { s.bilgiUlasilamaz = true; });
        QSignalSpy bildirim(vekil, &KitapVekili::bildirim);
        vekil->bilgiYaz(epubKimligi, u"B"_s, u"Y"_s);
        QTRY_COMPARE_WITH_TIMEOUT(bilgiBitti.size(), 2, 5000);
        QCOMPARE(bilgiBitti.last().at(1).toString(), M::SUNUCUYA_ULASILAMADI);
        QCOMPARE(bildirim.size(), 0);   // hata pencerede söylenir
        sahte.ayarla([](SahteKitapSunucusu& s) { s.bilgiUlasilamaz = false; });

        // pdf'siz kayıt: pdf alanı boş (null).
        esitleme.telefonYazar(u"kitaplarim"_s, epubKimligi,
                              QJsonObject{{u"durum"_s, u"hata"_s}, {u"kaynakBicimi"_s, u"epub"_s}},
                              Hlc::bicim(QDateTime::currentMSecsSinceEpoch() - 1000, 0, TELEFON));
        veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(vekil->kitaplar().first().toMap().value(u"bicim"_s).toString(), u"EPUB"_s, 5000);
        QVERIFY(!vekil->kitaplar().first().toMap().value(u"pdf"_s).isValid());
        QCOMPARE(vekil->kitaplar().first().toMap().value(u"kontrol"_s).toInt(), 0);

        veri->durdur();
        veri->sunucuFabrikasiAyarla({});
        vekil->sunucuFabrikasiAyarla({});
    }
};

QTEST_MAIN(TstKitapServisi)
#include "tst_kitap_servisi.moc"
