// Bağlantıdan ekle akışı (MD8/MD9, tasarım eki §4; Android BaglantiAkisiTest'in eşi): BaglantiVekili sahte
// KitapSunucusu ve sahte SayfaIndirici ile (kurucudan verilir; alanlar .test, ağ yok), önizleme istemcisi
// (HttpKitapSunucusu, yalnız 127.0.0.1'deki sahte HTTP sunucusuna), parça birleştirme ve sınırlar (ortak fikstürler
// app/src/test/resources/baglanti) ve panel modeli (Ruling B6). Geçici paketin silinmesi tst_kitap_servisi'nde.

#include "arayuz/BaglantiVekili.h"
#include "arayuz/OnizlemeModeli.h"
#include "cekirdek/baglanti/AdresDenetimi.h"
#include "cekirdek/baglanti/GuvenliIndirici.h"
#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/baglanti/ParcaBirlestirici.h"
#include "cekirdek/baglanti/ZipYazici.h"
#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahteKitapSunucusu.h"

#include <QBuffer>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QMutex>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

#include <atomic>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

using namespace kelam;
using namespace kelam::baglanti;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace M = kelam::KitapMetinleri;

namespace {

// ---- günlük (K27) ----

QMutex gunlukKilidi;
QStringList gunluk;
QtMessageHandler oncekiIsleyici = nullptr;

void gunlukYakala(QtMsgType tur, const QMessageLogContext& baglam, const QString& ileti)
{
    {
        QMutexLocker k(&gunlukKilidi);
        gunluk << ileti;
    }
    if (oncekiIsleyici)
        oncekiIsleyici(tur, baglam, ileti);
}

// ---- fikstürler ----

QString fiksturYolu(const QString& ad)
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU", QStringLiteral(KELAM_DEPO_KOKU)) +
           QStringLiteral("/app/src/test/resources/baglanti/") + ad;
}

QJsonDocument fikstur(const QString& ad)
{
    QFile f(fiksturYolu(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("fikstür açılamadı");
    return QJsonDocument::fromJson(f.readAll());
}

QByteArray png(int g, int y)
{
    QImage resim(g, y, QImage::Format_RGB32);
    resim.fill(Qt::darkGreen);
    QByteArray b;
    QBuffer tampon(&b);
    tampon.open(QIODevice::WriteOnly);
    resim.save(&tampon, "PNG");
    return b;
}

// Yalnız başlığı geçerli dev PNG (20000×20000): çözülmeden boyutu okunur.
QByteArray devPng()
{
    const auto parca = [](const QByteArray& tur, const QByteArray& veri) {
        QByteArray b(4, 0);
        qToBigEndian<quint32>(quint32(veri.size()), b.data());
        b += tur + veri;
        QByteArray crc(4, 0);
        qToBigEndian<quint32>(crc32(tur + veri), crc.data());
        return b + crc;
    };
    QByteArray ihdr(13, 0);
    qToBigEndian<quint32>(20000, ihdr.data());
    qToBigEndian<quint32>(20000, ihdr.data() + 4);
    ihdr[8] = 8;
    ihdr[9] = 2;
    return QByteArray::fromHex("89504e470d0a1a0a") + parca("IHDR", ihdr) +
           parca("IDAT", QByteArray::fromHex("78da630000000100 01")) + parca("IEND", {});
}

QJsonObject metinBlogu(const QString& id, const QJsonArray& icerik)
{
    return {{u"id"_s, id}, {u"type"_s, u"paragraph"_s}, {u"alignment"_s, u"justify"_s}, {u"content"_s, icerik}};
}

QJsonObject duzMetin(const QString& metin)
{
    return {{u"type"_s, u"text"_s}, {u"text"_s, metin}};
}

QJsonObject resimBlogu(const QString& id, const QString& asset, const QString& alt)
{
    return {{u"id"_s, id}, {u"type"_s, u"image"_s}, {u"asset"_s, asset}, {u"width"_s, 0}, {u"height"_s, 0},
            {u"alt"_s, alt}};
}

QJsonObject parcaJson(const QString& kimlik, const QString& tur, const QString& md, const QJsonArray& bloklar,
                      bool listeBas = false, bool listeSon = false)
{
    return {{u"kimlik"_s, kimlik}, {u"tur"_s, tur},           {u"md"_s, md},
            {u"bloklar"_s, bloklar}, {u"liste_bas"_s, listeBas}, {u"liste_son"_s, listeSon}};
}

QJsonObject paragraf(const QString& kimlik, const QString& md)
{
    return parcaJson(kimlik, u"paragraf"_s, md, {metinBlogu(kimlik + u"_0"_s, {duzMetin(md)})});
}

QJsonObject resimParcasi(const QString& kimlik, const QString& asset, const QString& alt)
{
    return parcaJson(kimlik, u"resim"_s, u"![%1](assets/%2)"_s.arg(alt, asset),
                     {resimBlogu(kimlik + u"_0"_s, asset, alt)});
}

QJsonObject sonucKur(const QJsonArray& parcalar, const QJsonArray& resimler = {}, const QString& taban = {},
                     const QString& baslik = u"Kuşların Göç Yolları"_s)
{
    return {{u"surum"_s, 1},          {u"baslik"_s, baslik},     {u"yazar"_s, u"Ayşe Yılmaz"_s},
            {u"taban"_s, taban},      {u"parcalar"_s, parcalar}, {u"resimler"_s, resimler}};
}

QJsonObject resimKaydi(const QString& kimlik, const QString& kaynak, const QString& alt = u"açıklama"_s)
{
    return {{u"kimlik"_s, kimlik}, {u"kaynak"_s, kaynak}, {u"alt"_s, alt}};
}

// .textpack girdileri (STORED, yerel başlıklardan).
QHash<QString, QByteArray> paketGirdileri(const QByteArray& z, QStringList* sira = nullptr)
{
    QHash<QString, QByteArray> g;
    qsizetype k = 0;
    while (k + 30 <= z.size() && qFromLittleEndian<quint32>(z.constData() + k) == 0x04034b50) {
        const quint32 boy = qFromLittleEndian<quint32>(z.constData() + k + 18);
        const quint16 adBoyu = qFromLittleEndian<quint16>(z.constData() + k + 26);
        const QString ad = QString::fromUtf8(z.mid(k + 30, adBoyu));
        g.insert(ad, z.mid(k + 30 + adBoyu, boy));
        if (sira)
            *sira << ad;
        k += 30 + adBoyu + boy;
    }
    return g;
}

QString onizlemeKimligi(int n)
{
    return u"o"_s + QString::number(n).rightJustified(22, u'0');
}

// ---- sahte indirici ----

struct IndiriciOrtak {
    QMutex kilit;
    QByteArray html = "<html><body><p>Merhaba</p></body></html>";
    QString kodlama = u"windows-1254"_s;
    QUrl sonAdres = QUrl(u"https://ornek.test/yazi/1"_s);
    std::optional<Hata> sayfaHatasi;
    bool sayfaBeklet = false;                  // iptal gelene dek bekler
    QHash<QString, QByteArray> resimler;       // adres → bayt; yoksa varsayilanResim
    QHash<QString, Hata> resimHatalari;
    QByteArray varsayilanResim = png(16, 12);
    QList<QUrl> istenenSayfalar;
    QList<QUrl> istenenResimler;
    std::atomic<bool> sayfaIstendi{false};
    std::atomic<bool> iptalGoruldu{false};
    std::atomic<int> kurulan{0}, yikilan{0};
};

class SahteIndirici : public SayfaIndirici {
public:
    explicit SahteIndirici(std::shared_ptr<IndiriciOrtak> o) : o_(std::move(o)) { ++o_->kurulan; }
    ~SahteIndirici() override { ++o_->yikilan; }

    IndirilenSayfa sayfaIndir(const QUrl& adres, const Iptal& iptal) override
    {
        bool beklet;
        {
            QMutexLocker k(&o_->kilit);
            o_->istenenSayfalar << adres;
            beklet = o_->sayfaBeklet;
        }
        o_->sayfaIstendi = true;
        if (beklet) {
            while (!iptal())
                QThread::msleep(5);
            o_->iptalGoruldu = true;
            throw IndirmeHatasi(Hata::Iptal);
        }
        QMutexLocker k(&o_->kilit);
        if (o_->sayfaHatasi)
            throw IndirmeHatasi(*o_->sayfaHatasi);
        return {o_->html, o_->sonAdres, o_->kodlama};
    }

    QList<ResimSonucu> resimleriIndir(const QList<QUrl>& adresler, const QUrl&,
                                      const std::function<void(int, int)>& ilerleme, const Iptal&) override
    {
        QList<ResimSonucu> l;
        for (const QUrl& a : adresler) {
            ResimSonucu r;
            r.adres = a;
            {
                QMutexLocker k(&o_->kilit);
                o_->istenenResimler << a;
                const QString s = a.toString();
                if (o_->resimHatalari.contains(s))
                    r.hata = o_->resimHatalari.value(s);
                else
                    r.bayt = o_->resimler.value(s, o_->varsayilanResim);
            }
            l << r;
            ilerleme(int(l.size()), int(adresler.size()));
        }
        return l;
    }

private:
    std::shared_ptr<IndiriciOrtak> o_;
};

// ---- sahte sunucu ----

class OnizlemeSahtesi : public SahteKitapSunucusu {
public:
    mutable QMutex k;
    QJsonObject sonuc;
    int bekletAl = 0;              // önce 202, sonra onizlemeAl bu kadar 202 döner
    bool hepBeklet = false;
    QString baslatHatasi, alHatasi;
    int baslatHataDurumu = 0, alHataDurumu = 0;
    bool onayGerekli = false;
    int mdHataSayisi = 0;          // ilk bu kadar onizlemeMd 503 alır
    QList<bool> mdHataPlani;       // doluysa her onizlemeMd sıradakini alır: true → 503 (mdHataSayisi'nden önce)
    QString onayHatasi;            // doluysa onay(true) bu kodla düşer
    int onayHataDurumu = 0;
    std::function<QString(const QString&)> yalit;   // md kipinin döndürdüğü (yalıtılmış) md
    QSemaphore mdKapisi{0};
    bool mdKapali = false;         // her onizlemeMd kapıdan geçer

    // kayıt
    QList<QByteArray> govdeler;
    QStringList kodlamalar, alinanlar, silinenler;
    QList<QJsonArray> mdIstekleri;
    int onayCagrisi = 0, baslatSayisi = 0;
    std::atomic<int> mdUcan{0}, mdUcanAzami{0}, mdBekleyen{0};
    int sayac = 0;

    void onay(bool kabul) override
    {
        QMutexLocker l(&k);
        ++onayCagrisi;
        if (!onayHatasi.isEmpty())
            throw KitapHatasi(onayHatasi, kitapHataMetni(onayHatasi), onayHataDurumu);
        if (kabul)
            onayGerekli = false;
    }

    OnizlemeYaniti onizlemeBaslat(const QByteArray& html, const QString& kodlama) override
    {
        QMutexLocker l(&k);
        ++baslatSayisi;
        govdeler << html;
        kodlamalar << kodlama;
        if (onayGerekli)
            throw KitapHatasi(u"kitap_onayi_gerekli"_s, M::ESITLEME_KAPALI, 403);
        if (!baslatHatasi.isEmpty())
            throw KitapHatasi(baslatHatasi, kitapHataMetni(baslatHatasi), baslatHataDurumu);
        const QString kimlik = onizlemeKimligi(++sayac);
        if (hepBeklet || bekletAl > 0)
            return {false, kimlik, {}};
        return {true, kimlik, sonuc};
    }

    OnizlemeYaniti onizlemeAl(const QString& kimlik) override
    {
        QMutexLocker l(&k);
        alinanlar << kimlik;
        if (!alHatasi.isEmpty())
            throw KitapHatasi(alHatasi, kitapHataMetni(alHatasi), alHataDurumu);
        if (hepBeklet || --bekletAl > 0)
            return {false, kimlik, {}};
        return {true, kimlik, sonuc};
    }

    OnizlemeYaniti onizlemeMd(const QJsonArray& parcalar) override
    {
        const int ucan = ++mdUcan;
        for (int e = mdUcanAzami; ucan > e && !mdUcanAzami.compare_exchange_weak(e, ucan);) {
        }
        bool kapali;
        {
            QMutexLocker l(&k);
            mdIstekleri << parcalar;
            kapali = mdKapali;
        }
        if (kapali) {
            ++mdBekleyen;
            mdKapisi.tryAcquire(1, 10000);
            --mdBekleyen;
        }
        QMutexLocker l(&k);
        const auto bitince = qScopeGuard([this] { --mdUcan; });
        if (!mdHataPlani.isEmpty() && mdHataPlani.takeFirst())
            throw KitapHatasi(u"onizleme_hazirlanamadi"_s, M::ONIZLEME_HAZIRLANAMADI, 503);
        if (mdHataSayisi > 0) {
            --mdHataSayisi;
            throw KitapHatasi(u"onizleme_hazirlanamadi"_s, M::ONIZLEME_HAZIRLANAMADI, 503);
        }
        QJsonArray donen;
        for (const QJsonValue& v : parcalar) {
            const QString kimlik = v.toObject().value(u"kimlik").toString();
            const QString md = yalit ? yalit(v.toObject().value(u"md").toString()) : v.toObject().value(u"md").toString();
            donen.append(parcaJson(kimlik, {}, md, {metinBlogu(kimlik + u"_0"_s, {duzMetin(md)})}));
        }
        return {true, onizlemeKimligi(++sayac), QJsonObject{{u"surum"_s, 1}, {u"parcalar"_s, donen},
                                                            {u"resimler"_s, QJsonArray()}}};
    }

    void onizlemeSil(const QString& kimlik) override
    {
        QMutexLocker l(&k);
        silinenler << kimlik;
    }

    QStringList silinenKopya() const
    {
        QMutexLocker l(&k);
        return silinenler;
    }
    QList<QJsonArray> mdKopya() const
    {
        QMutexLocker l(&k);
        return mdIstekleri;
    }
    // Sunucuya giden her şey tek metinde (adres sızıntısı denetimi).
    QString gidenHerSey() const
    {
        QMutexLocker l(&k);
        QString s;
        for (const QByteArray& g : govdeler)
            s += QString::fromUtf8(g);
        s += kodlamalar.join(u' ') + alinanlar.join(u' ');
        for (const QJsonArray& a : mdIstekleri)
            s += QString::fromUtf8(QJsonDocument(a).toJson());
        return s;
    }
};

const QString ADRES = u"ornek.test/yazi"_s;

} // namespace

class BaglantiAkisiTesti : public QObject {
    Q_OBJECT

    std::shared_ptr<IndiriciOrtak> ind_;
    std::unique_ptr<OnizlemeSahtesi> sahte_;
    std::atomic<bool> sunucuVar_{true};
    std::atomic<int> saglayiciCagrisi_{0};
    std::unique_ptr<QTemporaryDir> gecici_;
    QStringList eklenenler_;
    QStringList eklenenSahipler_;
    QList<QByteArray> eklenenPaketler_;
    QStringList durumlar_;
    std::unique_ptr<BaglantiVekili> vekil_;
    QStringList gizliler_;   // günlükte geçmemesi gerekenler (adres, alan adı, kaynak, başlık, yol)

    QString kok() const { return gecici_->path() + u"/baglanti"_s; }

    void vekilKur()
    {
        vekil_ = std::make_unique<BaglantiVekili>(
            [o = ind_] { return std::unique_ptr<SayfaIndirici>(std::make_unique<SahteIndirici>(o)); },
            [this](const std::function<bool()>&) -> std::shared_ptr<KitapSunucusu> {
                ++saglayiciCagrisi_;
                if (!sunucuVar_)
                    return nullptr;
                return std::shared_ptr<KitapSunucusu>(sahte_.get(), [](KitapSunucusu*) {});
            });
        vekil_->kokAyarla(kok());
        vekil_->zamanlamaAyarla(5000, 10);
        vekil_->ekleyiciAyarla([this](const QString& yol, const QString& sahip) {
            eklenenler_ << yol;
            eklenenSahipler_ << sahip;
            QFile f(yol);
            eklenenPaketler_ << (f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray());
        });
        connect(vekil_.get(), &BaglantiVekili::guncellendi, this, [this] {
            if (durumlar_.isEmpty() || durumlar_.last() != vekil_->durum())
                durumlar_ << vekil_->durum();
        });
        gizliler_ << kok() << u"ornek.test"_s << u"/yazi"_s;
    }

    OnizlemeModeli* model() const { return vekil_->parcalar(); }
    QVariant veri(int satir, int rol) const { return model()->data(model()->index(satir), rol); }
    QString parcaDurumu(int satir) const { return veri(satir, OnizlemeModeli::DurumRolu).toString(); }
    bool guncellendi(int satir) const { return veri(satir, OnizlemeModeli::GuncellendiRolu).toBool(); }
    QList<int> guncellenenler() const
    {
        QList<int> l;
        for (int i = 0; i < vekil_->parcalar()->rowCount(); ++i)
            if (guncellendi(i))
                l << i;
        return l;
    }
    QVariantList satirlar(int satir) const { return veri(satir, OnizlemeModeli::SatirlarRolu).toList(); }

    // Paneldeki resim hâli (kimlik → resimDurumu), bütün parçalardan.
    QHash<QString, QString> resimDurumlari() const
    {
        QHash<QString, QString> h;
        for (int i = 0; i < model()->rowCount(); ++i)
            for (const QVariant& s : satirlar(i))
                if (s.toMap().value(u"tur"_s) == u"resim"_s)
                    h.insert(s.toMap().value(u"resim"_s).toString(), s.toMap().value(u"resimDurumu"_s).toString());
        return h;
    }

    bool hazirVeResimlerBitti() const
    {
        return vekil_->durum() == u"hazir" && vekil_->resimBitti() == vekil_->resimToplam()
               && vekil_->asamaMetni().isEmpty();
    }

private slots:
    void initTestCase()
    {
        oncekiIsleyici = qInstallMessageHandler(gunlukYakala);
    }

    void init()
    {
        ind_ = std::make_shared<IndiriciOrtak>();
        sahte_ = std::make_unique<OnizlemeSahtesi>();
        sahte_->sonuc = fikstur(u"onizleme-ornek.json"_s).object();
        sunucuVar_ = true;
        saglayiciCagrisi_ = 0;
        gecici_ = std::make_unique<QTemporaryDir>();
        eklenenler_.clear();
        eklenenSahipler_.clear();
        eklenenPaketler_.clear();
        durumlar_.clear();
        vekilKur();
    }

    void cleanup()
    {
        sahte_->mdKapisi.release(100);
        {
            QMutexLocker k(&ind_->kilit);
            ind_->sayfaBeklet = false;
        }
        vekil_->vazgec();
        vekil_.reset();   // havuzdaki işler biter
        sahte_.reset();
    }

    // ---- saf kurallar ----

    void birlestirme_fiksturu()
    {
        const QJsonArray durumlar = fikstur(u"birlestirme.json"_s).array();
        QVERIFY(!durumlar.isEmpty());
        for (const QJsonValue& d : durumlar) {
            QList<BirlesimParcasi> parcalar;
            for (const QJsonValue& p : d.toObject().value(u"parcalar").toArray())
                parcalar.append({p.toObject().value(u"md").toString(), p.toObject().value(u"liste_bas").toBool(),
                                 p.toObject().value(u"liste_son").toBool()});
            QCOMPARE(parcalariBirlestir(parcalar), d.toObject().value(u"beklenen").toString());
        }
    }

    void sinirlar_fiksturle_ayni()
    {
        const QJsonObject kok = fikstur(u"sinirlar.json"_s).object();
        const QJsonObject d = kok.value(u"degerler").toObject();
        const QList<QPair<QString, qint64>> sabitler = {
            {u"ONIZLEME_SURESI_MS"_s, ONIZLEME_SURESI_MS},    {u"PAKET_AZAMI"_s, PAKET_AZAMI},
            {u"PIKSEL_AZAMI"_s, PIKSEL_AZAMI},                {u"KENAR_AZAMI"_s, KENAR_AZAMI},
            {u"SUS_KENAR"_s, SUS_KENAR},                      {u"ONIZLEME_HTML_MAX"_s, ONIZLEME_HTML_MAX},
            {u"MD_KAYNAK_MAX"_s, MdSinirlari::MD_KAYNAK_MAX}, {u"MD_SATIR_MAX"_s, MdSinirlari::MD_SATIR_MAX},
            {u"MD_BORU_MAX"_s, MdSinirlari::MD_BORU_MAX},     {u"MD_DIPNOT_MAX"_s, MdSinirlari::MD_DIPNOT_MAX},
        };
        for (const auto& [ad, deger] : sabitler) {
            QVERIFY2(d.contains(ad), qPrintable(ad));
            QCOMPARE(d.value(ad).toInteger(), deger);
        }
        const QJsonArray ornekler = kok.value(u"md_ornekleri").toArray();
        QVERIFY(ornekler.size() >= 8);
        for (const QJsonValue& v : ornekler) {
            const QJsonObject o = v.toObject();
            const QString tur = o.value(u"uret").toObject().value(u"tur").toString();
            const int adet = o.value(u"uret").toObject().value(u"adet").toInt();
            QString md;
            if (tur == u"satir")
                md = u"a\n"_s.repeated(adet);
            else if (tur == u"bayt")
                md = u"ş"_s + u"a"_s.repeated(adet - 2);
            else if (tur == u"boru")
                md = u"|"_s.repeated(adet);
            else if (tur == u"dipnot")
                md = u"[^1]"_s.repeated(adet);
            else
                QFAIL("bilinmeyen üretim türü");
            QVERIFY2(MdSinirlari::asar(md) == o.value(u"asar").toBool(), qPrintable(o.value(u"ad").toString()));
        }
    }

    void sonuc_ayristirilir()
    {
        const OnizlemeSonucu s = onizlemeAyristir(fikstur(u"onizleme-ornek.json"_s).object());
        QCOMPARE(s.parcalar.size(), 17);
        QCOMPARE(s.parcalar.at(0).tur, u"baslik"_s);
        QCOMPARE(s.parcalar.at(3).tur, u"resim"_s);
        QCOMPARE(s.parcalar.at(8).tur, u"tablo"_s);
        QVERIFY(s.parcalar.at(10).listeBas && s.parcalar.at(10).listeSon);
        QCOMPARE(s.resimler.size(), 3);
        QCOMPARE(s.resimler.at(0).kimlik, u"r1"_s);
        QCOMPARE(s.resimler.at(0).kaynak, u"/resimler/leylek-1600.jpg"_s);
        QCOMPARE(s.taban, u"https://ornek.org/haber/"_s);
        // Bilinmeyen alan yok sayılır.
        QJsonObject fazla = fikstur(u"onizleme-ornek.json"_s).object();
        fazla.insert(u"yeni_alan"_s, 5);
        QCOMPARE(onizlemeAyristir(fazla).parcalar.size(), 17);
        // Zorunlu alan eksik ya da türü yanlış → ONIZLEME_HAZIRLANAMADI.
        for (const QString& eksik : {u"baslik"_s, u"parcalar"_s, u"resimler"_s, u"surum"_s, u"taban"_s}) {
            QJsonObject o = fikstur(u"onizleme-ornek.json"_s).object();
            o.remove(eksik);
            try {
                onizlemeAyristir(o);
                QFAIL(qPrintable(eksik));
            } catch (const KitapHatasi& h) {
                QCOMPARE(h.kullaniciMetni, M::ONIZLEME_HAZIRLANAMADI);
            }
        }
        QJsonObject o = sonucKur({QJsonObject{{u"kimlik"_s, u"p1"_s}, {u"tur"_s, u"paragraf"_s}}});
        QVERIFY_THROWS_EXCEPTION(KitapHatasi, onizlemeAyristir(o));
    }

    void paket_adi()
    {
        QCOMPARE(paketAdi(u"Kuşların Göç Yolları"_s), u"Kuşların Göç Yolları.textpack"_s);
        QCOMPARE(paketAdi(u"  "_s), u"Adsız yazı.textpack"_s);
        QCOMPARE(paketAdi(u"a/b\\c"_s), u"a_b_c.textpack"_s);
        QCOMPARE(paketAdi(u"..gizli \u200Bad\t  x"_s), u"gizli ad x.textpack"_s);
        // Android kitapDosyaAdi'nin ikinci aşaması: satır/paragraf ayırıcı, özel kullanım ve atanmamış kod noktaları da
        // atılır; gövde bütünüyle görünmezse uzantının noktası da kırpılır (Android'de de "textpack").
        QCOMPARE(paketAdi(u"a\u2028b\u2029c"_s), u"abc.textpack"_s);
        QCOMPARE(paketAdi(u"x\uE000y\U000F0000z"_s), u"xyz.textpack"_s);
        QCOMPARE(paketAdi(u"\uE000"_s), u"textpack"_s);
        QCOMPARE(paketAdi(u"Ad\u00A0"_s), u"Ad.textpack"_s);
        QCOMPARE(paketAdi(u"\u200C\u0641\u200Dر"_s), u"\u0641ر.textpack"_s);   // ilk aşama Cf'yi (ZWJ dahil) atar
        const QString uzun = paketAdi(u"ş"_s.repeated(300));
        QVERIFY(uzun.toUtf8().size() <= 200 && uzun.endsWith(u".textpack"_s));
    }

    // ---- akış ----

    void akis_hazir()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(durumlar_.mid(durumlar_.indexOf(u"indiriliyor"_s)),
                 QStringList({u"indiriliyor"_s, u"ayiklaniyor"_s, u"hazir"_s}));
        QCOMPARE(sahte_->govdeler, QList<QByteArray>{ind_->html});   // sunucuya giden gövde indirilen HTML
        QCOMPARE(sahte_->kodlamalar, QStringList{u"windows-1254"_s});
        QCOMPARE(ind_->istenenSayfalar, QList<QUrl>{QUrl(u"https://ornek.test/yazi"_s)});
        QCOMPARE(model()->rowCount(), 17);
        QCOMPARE(vekil_->baslik(), u"Kuşların Göç Yolları Değişiyor"_s);
        QCOMPARE(vekil_->yazar(), u"Ayşe Yılmaz"_s);
        QCOMPARE(vekil_->resimToplam(), 3);
        QCOMPARE(vekil_->alinamayanResim(), 0);
        QVERIFY(vekil_->eklenebilir());
        QVERIFY(!vekil_->degisti());
        QVERIFY(vekil_->bilgiSatiri().startsWith(u"ornek.test · ~"_s));
        QVERIFY(vekil_->bilgiSatiri().endsWith(u" · 3 resim"_s));
        QCOMPARE(resimDurumlari().value(u"r1"_s), u"hazir"_s);
        QCOMPARE(ind_->istenenResimler.first(), QUrl(u"https://ornek.org/resimler/leylek-1600.jpg"_s));
        QTRY_COMPARE(ind_->yikilan.load(), 1);   // iş bitince indirici bırakılır
        // Sayfa adresi sunucuya hiçbir çağrıda gitmez.
        vekil_->parcaDuzenle(1, u"Yeni metin"_s);
        QTRY_COMPARE(parcaDurumu(1), u"normal"_s);
        QVERIFY(!sahte_->gidenHerSey().contains(u"ornek.test"_s));
        QVERIFY(!sahte_->gidenHerSey().contains(u"/yazi"_s));
        QVERIFY(QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1);
    }

    void bekliyor_sonra_al()
    {
        sahte_->bekletAl = 2;
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(sahte_->alinanlar.size(), 2);
        QCOMPARE(sahte_->alinanlar.at(0), onizlemeKimligi(1));
    }

    void bekleme_suresi_dolar()
    {
        sahte_->hepBeklet = true;
        vekil_->zamanlamaAyarla(300, 20);
        vekil_->al(ADRES);
        QTRY_COMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), M::ONIZLEME_HAZIRLANAMADI);
        QTRY_VERIFY(sahte_->silinenKopya().contains(onizlemeKimligi(1)));   // B23
    }

    void resim_cozumu()
    {
        sahte_->sonuc = sonucKur(
            {paragraf(u"p1"_s, u"Metin."_s), resimParcasi(u"p2"_s, u"r1"_s, u"a"_s), resimParcasi(u"p3"_s, u"r2"_s, u"b"_s),
             resimParcasi(u"p4"_s, u"r3"_s, u"c"_s), resimParcasi(u"p5"_s, u"r4"_s, u"d"_s),
             resimParcasi(u"p6"_s, u"r5"_s, u"e"_s), resimParcasi(u"p7"_s, u"r6"_s, u"f"_s)},
            {resimKaydi(u"r1"_s, u"img/a.png"_s), resimKaydi(u"r2"_s, u"http://x.org/a.png"_s),
             resimKaydi(u"r3"_s, u"https://10.0.0.1/a.png"_s), resimKaydi(u"r4"_s, u"https://2130706433/a.png"_s),
             resimKaydi(u"r5"_s, u"https://[::1]/a.png"_s), resimKaydi(u"r6"_s, u"https://@x.org/a.png"_s)},
            u"/belge/"_s);
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(ind_->istenenResimler, QList<QUrl>{QUrl(u"https://ornek.test/belge/img/a.png"_s)});
        const auto d = resimDurumlari();
        QCOMPARE(d.value(u"r1"_s), u"hazir"_s);
        for (const QString& k : {u"r2"_s, u"r3"_s, u"r4"_s, u"r5"_s, u"r6"_s})
            QCOMPARE(d.value(k), u"alinamadi"_s);
        QCOMPARE(vekil_->alinamayanResim(), 5);
        QCOMPARE(vekil_->resimToplam(), 1);
        // Saf çözüm: taban sayfaya, kaynak tabana göre.
        QCOMPARE(resimAdresi(QUrl(u"https://ornek.test/yazi/1"_s), u""_s, u"//cdn.ornek.test/r.png"_s).value(),
                 QUrl(u"https://cdn.ornek.test/r.png"_s));
        QVERIFY(!resimAdresi(QUrl(u"https://ornek.test/"_s), {}, u"data:image/png;base64,AAAA"_s));
        QVERIFY(!resimAdresi(QUrl(u"https://ornek.test/"_s), {}, u"https://ornek.test:8443/a.png"_s));
        QVERIFY(!resimAdresi(QUrl(u"https://ornek.test/"_s), {}, u"https://x\\@y.org/a.png"_s));
    }

    void resim_alinamadi()
    {
        ind_->resimHatalari.insert(u"https://ornek.org/resimler/turna.jpg"_s, Hata::ResimGecersiz);
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(resimDurumlari().value(u"r2"_s), u"alinamadi"_s);
        QCOMPARE(vekil_->alinamayanResim(), 1);
        QVERIFY(vekil_->eklenebilir());
        const int r2 = 11;   // p12
        QCOMPARE(veri(r2, OnizlemeModeli::ErisilebilirAdRolu).toString(),
                 M::RESIM_ALINAMADI + u": Turna kuşları gölde"_s);
    }

    void buyuk_resim_gosterilmez()
    {
        sahte_->sonuc = sonucKur({paragraf(u"p1"_s, u"Metin."_s), resimParcasi(u"p2"_s, u"r1"_s, u"dev"_s),
                                  resimParcasi(u"p3"_s, u"r2"_s, u"süs"_s), resimParcasi(u"p4"_s, u"r3"_s, u"iyi"_s)},
                                 {resimKaydi(u"r1"_s, u"/dev.png"_s), resimKaydi(u"r2"_s, u"/sus.png"_s),
                                  resimKaydi(u"r3"_s, u"/iyi.png"_s)});
        ind_->resimler.insert(u"https://ornek.test/dev.png"_s, devPng());
        ind_->resimler.insert(u"https://ornek.test/sus.png"_s, png(4, 4));
        ind_->resimler.insert(u"https://ornek.test/iyi.png"_s, png(8, 8));
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        const auto d = resimDurumlari();
        QCOMPARE(d.value(u"r1"_s), u"alinamadi"_s);
        QCOMPARE(d.value(u"r2"_s), u"alinamadi"_s);
        QCOMPARE(d.value(u"r3"_s), u"hazir"_s);
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QStringList sira;
        paketGirdileri(eklenenPaketler_.first(), &sira);
        QCOMPARE(sira, QStringList({u"text.md"_s, u"info.json"_s, u"assets/r3"_s}));   // gösterilen = eklenen
    }

    // Ruling B6: hiçbir satır işaretleme yorumlamaz; resim adresi yalnız indirilmiş yerel dosya.
    void metin_kacisi()
    {
        const QStringList metinler = {u"<img src=\"https://127.0.0.1:1/x\">"_s,
                                      u"<a href=\"javascript:alert(1)\" onclick=\"x\">t</a>"_s, u"&lt;b&gt;"_s,
                                      u"&amp;"_s, u"\""_s};
        QJsonArray parcalar;
        for (int i = 0; i < metinler.size(); ++i)
            parcalar.append(paragraf(u"p%1"_s.arg(i + 1), metinler.at(i)));
        parcalar.append(parcaJson(u"p9"_s, u"paragraf"_s, u"x"_s,
                                  {metinBlogu(u"p9_0"_s, {duzMetin(u"düz "_s),
                                                          QJsonObject{{u"type"_s, u"text"_s}, {u"text"_s, u"kalın"_s},
                                                                      {u"bold"_s, true}},
                                                          QJsonObject{{u"type"_s, u"text"_s},
                                                                      {u"text"_s, u"bağ"_s},
                                                                      {u"link"_s, u"javascript:alert(1)"_s}}})}));
        parcalar.append(resimParcasi(u"p10"_s, u"r1"_s, u"<b>alt</b>"_s));
        parcalar.append(resimParcasi(u"p11"_s, u"r2"_s, u"inmeyen"_s));
        sahte_->sonuc = sonucKur(parcalar, {resimKaydi(u"r1"_s, u"https://ornek.test/a.png"_s),
                                            resimKaydi(u"r2"_s, u"https://ornek.test/b.png"_s)});
        ind_->resimHatalari.insert(u"https://ornek.test/b.png"_s, Hata::Ulasilamadi);
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        for (int i = 0; i < metinler.size(); ++i) {
            const QVariantMap s = satirlar(i).first().toMap();
            QCOMPARE(s.value(u"metin"_s).toString(), metinler.at(i));
            QVERIFY(s.value(u"araliklar"_s).toList().isEmpty());
        }
        const QVariantMap b = satirlar(5).first().toMap();
        QCOMPARE(b.value(u"metin"_s).toString(), u"düz kalınbağ"_s);
        const QVariantList a = b.value(u"araliklar"_s).toList();
        QCOMPARE(a.size(), 2);
        QCOMPARE(a.at(0).toMap().value(u"bas"_s).toInt(), 4);
        QCOMPARE(a.at(0).toMap().value(u"son"_s).toInt(), 9);
        QVERIFY(a.at(0).toMap().value(u"kalin"_s).toBool());
        QVERIFY(!a.at(0).toMap().value(u"baglanti"_s).toBool());
        QVERIFY(a.at(1).toMap().value(u"baglanti"_s).toBool());
        QVERIFY(!b.contains(u"baglantiAdresi"_s));   // adres panele hiç gelmez
        const QVariantMap r1 = satirlar(6).first().toMap();
        QCOMPARE(r1.value(u"alt"_s).toString(), u"<b>alt</b>"_s);
        QVERIFY(r1.value(u"resimAdresi"_s).toString().startsWith(u"file:"_s));
        QVERIFY(QUrl(r1.value(u"resimAdresi"_s).toString()).toLocalFile().startsWith(kok() + u'/'));
        QCOMPARE(satirlar(7).first().toMap().value(u"resimAdresi"_s).toString(), QString());   // inmeyen: boş
        for (int i = 0; i < model()->rowCount(); ++i)
            for (const QVariant& s : satirlar(i)) {
                const QString adres = s.toMap().value(u"resimAdresi"_s).toString();
                QVERIFY(adres.isEmpty() || adres.startsWith(u"file:"_s));
            }
        // İndirilmemiş (bekleyen) resim de boş: saf işlevde dış adres hiç çıkmaz.
        const QVariantList bekleyen = OnizlemeModeli::satirlar(
            QJsonArray{resimBlogu(u"x"_s, u"r1"_s, u"a"_s)}, {{u"r1"_s, {u"bekliyor"_s, {}}}}, kok());
        QCOMPARE(bekleyen.first().toMap().value(u"resimAdresi"_s).toString(), QString());
        // Kök dışındaki "hazır" yol da adres olmaz.
        const QVariantList disarida = OnizlemeModeli::satirlar(
            QJsonArray{resimBlogu(u"x"_s, u"r1"_s, u"a"_s)}, {{u"r1"_s, {u"hazir"_s, u"/etc/r1"_s}}}, kok());
        QCOMPARE(disarida.first().toMap().value(u"resimAdresi"_s).toString(), QString());
    }

    // Ruling B28: panelin çözemediği (inmiş) resim pakete de girmez; kullanıcı değişikliği sayılmaz.
    void resim_cozulemedi_pakete_girmez()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        const QString yol = QUrl(satirlar(3).first().toMap().value(u"resimAdresi"_s).toString()).toLocalFile();
        QVERIFY(QFileInfo::exists(yol));
        vekil_->resimAlinamadi(u"r9"_s);   // bilinmeyen: etkisiz
        QCOMPARE(vekil_->alinamayanResim(), 0);
        vekil_->resimAlinamadi(u"r1"_s);
        QCOMPARE(resimDurumlari().value(u"r1"_s), u"alinamadi"_s);
        QCOMPARE(vekil_->alinamayanResim(), 1);
        QVERIFY(!vekil_->degisti());
        QVERIFY(!QFileInfo::exists(yol));
        QCOMPARE(satirlar(3).first().toMap().value(u"resimAdresi"_s).toString(), QString());
        QCOMPARE(veri(3, OnizlemeModeli::ErisilebilirAdRolu).toString(),
                 M::RESIM_ALINAMADI + u": Göç eden leylek sürüsü"_s);
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QStringList sira;
        const auto g = paketGirdileri(eklenenPaketler_.first(), &sira);
        QCOMPARE(sira, QStringList({u"text.md"_s, u"info.json"_s, u"assets/r2"_s, u"assets/r3"_s}));
        QVERIFY(QString::fromUtf8(g.value(u"text.md"_s)).contains(u"![Göç eden leylek sürüsü](assets/r1)"_s));
    }

    // Son denetim M2: panel resmi Ekle sürerken çözemezse de bildirim işlenir (metni değiştirmez); resim "alınamadı"
    // olur, sonraki Ekle onu pakete koymaz. Dosya o sırada paketleniyor olabilir: silinmez, iş klasörüyle gider.
    void resim_cozulemedi_eklenirken()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataSayisi = 1;
        vekil_->parcaDuzenle(1, u"Düzeltme"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        sahte_->mdKapali = true;
        vekil_->ekle();
        QCOMPARE(vekil_->durum(), u"ekleniyor"_s);
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        vekil_->resimAlinamadi(u"r1"_s);
        QCOMPARE(resimDurumlari().value(u"r1"_s), u"alinamadi"_s);
        QCOMPARE(vekil_->alinamayanResim(), 1);
        QCOMPARE(vekil_->durum(), u"ekleniyor"_s);
        sahte_->mdKapali = false;
        sahte_->mdKapisi.release(1);
        QTRY_COMPARE(vekil_->durum(), u"hazir"_s);
        QCOMPARE(resimDurumlari().value(u"r1"_s), u"alinamadi"_s);
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QStringList sira;
        paketGirdileri(eklenenPaketler_.first(), &sira);
        QVERIFY(!sira.contains(u"assets/r1"_s));
        QVERIFY(sira.contains(u"assets/r2"_s));
    }

    // Ruling B27: liste işareti okuyucunun kuralıyla (cizim::listeIsareti), derinlik 1–4, devam işaretsiz, altyazı
    // madde değil, alıntı ayrı bayrak; madde sayısı devamları saymaz.
    void liste_okuyucuyla_ayni()
    {
        const auto madde = [](const QString& id, const QString& metin, const QJsonObject& li, bool quote = false,
                              bool caption = false) {
            QJsonObject b = metinBlogu(id, {duzMetin(metin)});
            b.insert(u"listItem"_s, li);
            if (quote)
                b.insert(u"quote"_s, true);
            if (caption)
                b.insert(u"caption"_s, true);
            return b;
        };
        const QJsonArray bloklar = {
            madde(u"a"_s, u"bir"_s, {{u"ordered"_s, true}, {u"number"_s, 3}, {u"style"_s, u"a"_s}}),
            madde(u"b"_s, u"devam"_s, {{u"ordered"_s, true}, {u"number"_s, 3}, {u"devam"_s, true}}),
            madde(u"c"_s, u"derin"_s, {{u"depth"_s, 7}}),
            madde(u"d"_s, u"roma"_s, {{u"ordered"_s, true}, {u"number"_s, 4}, {u"style"_s, u"i"_s}, {u"depth"_s, 2}},
                  true),
            madde(u"e"_s, u"altyazı"_s, {{u"ordered"_s, true}, {u"number"_s, 9}}, false, true),
        };
        const QVariantList s = OnizlemeModeli::satirlar(bloklar, {}, kok());
        QCOMPARE(s.size(), 5);
        QCOMPARE(s.at(0).toMap().value(u"isaret"_s).toString(), u"c."_s);
        QCOMPARE(s.at(0).toMap().value(u"girinti"_s).toInt(), 1);
        QCOMPARE(s.at(1).toMap().value(u"tur"_s).toString(), u"liste"_s);
        QCOMPARE(s.at(1).toMap().value(u"isaret"_s).toString(), QString());
        QCOMPARE(s.at(1).toMap().value(u"girinti"_s).toInt(), 1);
        QCOMPARE(s.at(2).toMap().value(u"girinti"_s).toInt(), 4);
        QCOMPARE(s.at(2).toMap().value(u"isaret"_s).toString(),
                 cizim::listeIsareti(ListeOgesi{false, 0, 4, {}, false}));
        QCOMPARE(s.at(3).toMap().value(u"isaret"_s).toString(), u"iv."_s);
        QVERIFY(s.at(3).toMap().value(u"alinti"_s).toBool());
        QCOMPARE(s.at(4).toMap().value(u"tur"_s).toString(), u"altyazi"_s);
        QCOMPARE(s.at(4).toMap().value(u"isaret"_s).toString(), QString());
        QCOMPARE(s.at(4).toMap().value(u"girinti"_s).toInt(), 0);
        baglanti::Parca p;
        p.kimlik = u"p1"_s;
        p.tur = u"liste"_s;
        p.bloklar = bloklar;
        p.durum = baglanti::Parca::Normal;
        QVERIFY(OnizlemeModeli::erisilebilirAd(p, false).startsWith(M::TUR_LISTE.arg(3) + u": "_s));
    }

    void erisilebilir_ad()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(veri(0, OnizlemeModeli::ErisilebilirAdRolu).toString(),
                 M::TUR_BASLIK.arg(1) + u": Kuşların Göç Yolları Değişiyor"_s);
        QVERIFY(veri(1, OnizlemeModeli::ErisilebilirAdRolu).toString().startsWith(M::TUR_PARAGRAF + u": Bilim"_s));
        QVERIFY(veri(1, OnizlemeModeli::ErisilebilirAdRolu).toString().endsWith(u"…"_s));
        QCOMPARE(veri(3, OnizlemeModeli::ErisilebilirAdRolu).toString(), M::TUR_RESIM + u": Göç eden leylek sürüsü"_s);
        QCOMPARE(veri(8, OnizlemeModeli::ErisilebilirAdRolu).toString(), M::TUR_TABLO.arg(3).arg(4));
        QVERIFY(veri(10, OnizlemeModeli::ErisilebilirAdRolu).toString().startsWith(M::TUR_LISTE.arg(3) + u": "_s));
        QCOMPARE(satirlar(10).at(1).toMap().value(u"isaret"_s).toString(), u"2."_s);
        QVERIFY(veri(13, OnizlemeModeli::ErisilebilirAdRolu).toString().startsWith(M::TUR_ALINTI + u": "_s));
        QVERIFY(satirlar(15).first().toMap().value(u"araliklar"_s).toList().first().toMap().value(u"arapca"_s).toBool());
    }

    void cikar_geri_al()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        vekil_->parcaCikar(2);
        QCOMPARE(parcaDurumu(2), u"cikarildi"_s);
        QVERIFY(vekil_->degisti());
        QVERIFY(vekil_->geriAlinabilir());
        vekil_->geriAl();
        QCOMPARE(parcaDurumu(2), u"normal"_s);
        QVERIFY(!vekil_->geriAlinabilir());
        QVERIFY(!vekil_->degisti());
        vekil_->parcaCikar(2);
        vekil_->parcaCikar(5);
        vekil_->geriAl();
        QCOMPARE(parcaDurumu(5), u"normal"_s);
        QCOMPARE(parcaDurumu(2), u"cikarildi"_s);
        vekil_->geriAl();
        QCOMPARE(parcaDurumu(2), u"normal"_s);
        // geriKoy: yalnız seçilen parça.
        vekil_->parcaCikar(1);
        vekil_->parcaCikar(4);
        vekil_->geriKoy(1);
        QCOMPARE(parcaDurumu(1), u"normal"_s);
        QCOMPARE(parcaDurumu(4), u"cikarildi"_s);
        vekil_->geriKoy(1);   // yığında değil: hiçbir şey
        vekil_->geriAl();
        QCOMPARE(parcaDurumu(4), u"normal"_s);
    }

    void duzenle()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdKapali = true;
        vekil_->parcaDuzenle(1, u"Yeni **metin**"_s);
        QCOMPARE(parcaDurumu(1), u"guncelleniyor"_s);   // hemen
        QVERIFY(!vekil_->eklenebilir());                 // B13
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        QCOMPARE(sahte_->mdKopya().first(),
                 QJsonArray({QJsonObject{{u"kimlik"_s, u"p2"_s}, {u"md"_s, u"Yeni **metin**"_s}}}));
        sahte_->mdKapisi.release();
        QTRY_COMPARE(parcaDurumu(1), u"normal"_s);
        QCOMPARE(satirlar(1).first().toMap().value(u"metin"_s).toString(), u"Yeni **metin**"_s);   // dönen bloklar
        QVERIFY(vekil_->degisti());
        QVERIFY(vekil_->eklenebilir());
        // Sunucu hatası → guncellenemedi, düzeltme korunur.
        sahte_->mdKapali = false;
        sahte_->mdHataSayisi = 1;
        vekil_->parcaDuzenle(2, u"Bozuk düzeltme"_s);
        QTRY_COMPARE(parcaDurumu(2), u"guncellenemedi"_s);
        QCOMPARE(veri(2, OnizlemeModeli::MdRolu).toString(), u"Bozuk düzeltme"_s);
        // Boş metin → çıkarıldı (geri alınabilir).
        vekil_->parcaDuzenle(4, u"  "_s);
        QCOMPARE(parcaDurumu(4), u"cikarildi"_s);
        QVERIFY(vekil_->geriAlinabilir());
    }

    // K11: istek uçarken gelen düzeltmeler bekler, yanıttan sonra tek istekte gider.
    void duzenle_sirali()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdKapali = true;
        vekil_->parcaDuzenle(1, u"bir"_s);
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        vekil_->parcaDuzenle(1, u"bir son"_s);
        vekil_->parcaDuzenle(2, u"iki"_s);
        QTest::qWait(50);
        QCOMPARE(sahte_->mdKopya().size(), 1);   // ikinci istek ilk yanıttan önce gitmez
        sahte_->mdKapali = false;
        sahte_->mdKapisi.release();
        QTRY_COMPARE(sahte_->mdKopya().size(), 2);
        QTRY_VERIFY(parcaDurumu(1) == u"normal" && parcaDurumu(2) == u"normal");
        QCOMPARE(sahte_->mdKopya().at(1), QJsonArray({QJsonObject{{u"kimlik"_s, u"p2"_s}, {u"md"_s, u"bir son"_s}},
                                                       QJsonObject{{u"kimlik"_s, u"p3"_s}, {u"md"_s, u"iki"_s}}}));
        QCOMPARE(veri(1, OnizlemeModeli::MdRolu).toString(), u"bir son"_s);   // eski yanıt ezmedi
        QCOMPARE(sahte_->mdUcanAzami.load(), 1);
        QTest::qWait(30);
        QCOMPARE(sahte_->mdKopya().size(), 2);
    }

    // Ruling B4: dönen (yalıtılmış) md kullanıcının girdisinin yerine geçer; paket onu taşır.
    void duzenle_yalitilmis_md()
    {
        sahte_->yalit = [](const QString& md) { return md + u"\n```"_s; };
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        vekil_->parcaDuzenle(1, u"```kod"_s);
        QTRY_COMPARE(parcaDurumu(1), u"normal"_s);
        QCOMPARE(veri(1, OnizlemeModeli::MdRolu).toString(), u"```kod\n```"_s);
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        const QString md = QString::fromUtf8(paketGirdileri(eklenenPaketler_.first()).value(u"text.md"_s));
        QVERIFY(md.contains(u"```kod\n```\n\n"_s));
        QList<BirlesimParcasi> l;
        for (const baglanti::Parca& p : onizlemeAyristir(sahte_->sonuc).parcalar)
            l.append({p.kimlik == u"p2" ? u"```kod\n```"_s : p.md, p.listeBas, p.listeSon});
        QCOMPARE(md, parcalariBirlestir(l));
    }

    // Ruling B33 (B4, gösterilen = eklenen): Ekle'nin yeniden önizlemesi başarılıysa paket hemen yüklenmez; panel
    // yalıtılmış hâli gösterir, parça "güncellendi" vurgusu alır, ileti verilir; ikinci Ekle (yeni istek açmadan) yükler.
    void ekle_dogrulanmamis_parca()
    {
        sahte_->yalit = [](const QString& md) { return md + u" (yalıtılmış)"_s; };
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataSayisi = 1;
        vekil_->parcaDuzenle(1, u"Düzeltme"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        QVERIFY(vekil_->eklenebilir());
        QVERIFY(guncellenenler().isEmpty());
        vekil_->ekle();
        QTRY_COMPARE(vekil_->durum(), u"hazir"_s);
        QCOMPARE(sahte_->mdKopya().size(), 2);
        QVERIFY(eklenenler_.isEmpty());
        QCOMPARE(parcaDurumu(1), u"normal"_s);
        QCOMPARE(veri(1, OnizlemeModeli::MdRolu).toString(), u"Düzeltme (yalıtılmış)"_s);
        QCOMPARE(guncellenenler(), QList<int>{1});
        QCOMPARE(vekil_->hataMetni(), M::ONIZLEME_GUNCELLENDI);
        QVERIFY(vekil_->eklenebilir());
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QCOMPARE(sahte_->mdKopya().size(), 2);   // ikinci Ekle yeni istek açmaz
        const QString md = QString::fromUtf8(paketGirdileri(eklenenPaketler_.first()).value(u"text.md"_s));
        QVERIFY(md.contains(u"Düzeltme (yalıtılmış)"_s));
        QCOMPARE(vekil_->durum(), u"bos"_s);
    }

    // B33: "güncellendi" vurgusu ve iletisi bir sonraki değişiklikte kalkar.
    void guncellendi_vurgusu_degisiklikte_kalkar()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataSayisi = 1;
        vekil_->parcaDuzenle(1, u"Düzeltme"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        vekil_->ekle();
        QTRY_COMPARE(guncellenenler(), QList<int>{1});
        vekil_->parcaCikar(3);
        QVERIFY(guncellenenler().isEmpty());
        QVERIFY(vekil_->hataMetni().isEmpty());
    }

    void ekle_dogrulanmamis_parca_yine_olmazsa()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataSayisi = 2;
        vekil_->parcaDuzenle(1, u"Düzeltme"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        vekil_->ekle();
        QTRY_COMPARE(sahte_->mdKopya().size(), 2);
        QTRY_COMPARE(vekil_->durum(), u"hazir"_s);
        QCOMPARE(vekil_->hataMetni(), M::ONIZLEME_GUNCELLENEMEDI);
        QVERIFY(eklenenler_.isEmpty());
        // Uyarının dayanağı kalkınca (parça çıkarıldı) uyarı da kalkar.
        vekil_->parcaCikar(1);
        QCOMPARE(vekil_->hataMetni(), QString());
    }

    // K11 + Ekle: çıkarılmış parçanın uçan düzeltmesi bitmeden Ekle ikinci istek açmaz.
    void ekle_ucan_duzeltmeyle()
    {
        sahte_->yalit = [](const QString& md) { return md + u" (yalıtılmış)"_s; };
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataSayisi = 1;
        vekil_->parcaDuzenle(1, u"A"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        sahte_->mdKapali = true;
        vekil_->parcaDuzenle(2, u"B"_s);
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        vekil_->parcaCikar(2);
        QVERIFY(vekil_->eklenebilir());
        vekil_->ekle();
        QTest::qWait(50);
        QCOMPARE(sahte_->mdKopya().size(), 2);   // Ekle beklemede
        sahte_->mdKapali = false;
        sahte_->mdKapisi.release();
        // B33: yalıtılmış hâl önce panelde gösterilir; ikinci Ekle yükler.
        QTRY_COMPARE(guncellenenler(), QList<int>{1});
        QCOMPARE(vekil_->durum(), u"hazir"_s);
        QVERIFY(eklenenler_.isEmpty());
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QCOMPARE(sahte_->mdUcanAzami.load(), 1);
        QCOMPARE(sahte_->mdKopya().size(), 3);
        QCOMPARE(sahte_->mdKopya().at(2), QJsonArray({QJsonObject{{u"kimlik"_s, u"p2"_s}, {u"md"_s, u"A"_s}}}));
        const QString md = QString::fromUtf8(paketGirdileri(eklenenPaketler_.first()).value(u"text.md"_s));
        QVERIFY(md.contains(u"A (yalıtılmış)"_s));
        QVERIFY(!md.contains(u"B (yalıtılmış)"_s));
    }

    void onay_gerekli_sonra_surer()
    {
        sahte_->onayGerekli = true;
        QSignalSpy onay(vekil_.get(), &BaglantiVekili::onayGerekli);
        vekil_->al(ADRES);
        QTRY_COMPARE(onay.size(), 1);
        QCOMPARE(sahte_->onayCagrisi, 0);
        vekil_->onayYaniti(true);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(sahte_->onayCagrisi, 1);
        QCOMPARE(sahte_->baslatSayisi, 2);
        QCOMPARE(sahte_->govdeler.at(1), sahte_->govdeler.at(0));   // aynı HTML
    }

    // Denetim I-1: önizleme başlatıldığı hesaba bağlıdır. Hesap değişince düzeltme de paket de yeni hesaba gitmez;
    // panel düzenlemeleriyle durur, aynı hesaba dönünce sürer.
    void onizleme_baska_hesaba_gitmez()
    {
        sahte_->sahip = u"A"_s;
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->sahip = u"B"_s;
        vekil_->ekle();
        QTRY_COMPARE(vekil_->hataMetni(), M::ESITLEME_KAPALI);
        QCOMPARE(vekil_->durum(), u"hazir"_s);
        vekil_->parcaDuzenle(1, u"Düzeltme"_s);
        QVERIFY(vekil_->islerBitti(5000));
        QTest::qWait(30);
        QVERIFY(sahte_->mdIstekleri.isEmpty());
        QVERIFY(eklenenler_.isEmpty());

        sunucuVar_ = false;   // çıkış: panel yine durur
        vekil_->ekle();
        QTRY_VERIFY(vekil_->durum() == u"hazir" && !vekil_->hataMetni().isEmpty());
        QVERIFY(eklenenler_.isEmpty());

        sunucuVar_ = true;
        sahte_->sahip = u"A"_s;
        vekil_->ekle();   // doğrulanmamış düzeltme önce yeniden önizlenir (B33)
        QTRY_COMPARE(vekil_->hataMetni(), M::ONIZLEME_GUNCELLENDI);
        QCOMPARE(sahte_->mdIstekleri.size(), 1);
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QCOMPARE(eklenenSahipler_, QStringList{u"A"_s});
    }

    void onay_reddedilince_bos()
    {
        sahte_->onayGerekli = true;
        QSignalSpy onay(vekil_.get(), &BaglantiVekili::onayGerekli);
        vekil_->al(ADRES);
        QTRY_COMPARE(onay.size(), 1);
        vekil_->onayYaniti(false);
        QCOMPARE(vekil_->durum(), u"bos"_s);
        QTest::qWait(50);
        QCOMPARE(sahte_->baslatSayisi, 1);
        QCOMPARE(sahte_->onayCagrisi, 0);
        vekil_->onayYaniti(true);   // bekleyen yok: hiçbir şey
        QTest::qWait(30);
        QCOMPARE(sahte_->onayCagrisi, 0);
    }

    void ekle_paketi()
    {
        sahte_->yalit = [](const QString& md) { return md; };
        ind_->resimHatalari.insert(u"https://ornek.org/resimler/turna.jpg"_s, Hata::ResimGecersiz);
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        const QString kimlik = onizlemeKimligi(1);
        vekil_->parcaCikar(2);
        vekil_->parcaCikar(12);   // r3'ün parçası: hazır ama kullanılmıyor → pakete girmez
        vekil_->parcaDuzenle(4, u"Düzeltilmiş *paragraf*."_s);
        QTRY_COMPARE(parcaDurumu(4), u"normal"_s);
        vekil_->baslikYaz(u"Yeni/Başlık"_s);
        vekil_->yazarYaz(u"Yeni Yazar"_s);
        QVERIFY(vekil_->degisti());
        const QString beklenen = [&] {
            QList<BirlesimParcasi> l;
            const OnizlemeSonucu s = onizlemeAyristir(sahte_->sonuc);
            for (int i = 0; i < s.parcalar.size(); ++i) {
                if (i == 2 || i == 12)
                    continue;
                l.append({i == 4 ? u"Düzeltilmiş *paragraf*."_s : s.parcalar.at(i).md, s.parcalar.at(i).listeBas,
                          s.parcalar.at(i).listeSon});
            }
            return parcalariBirlestir(l);
        }();
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QCOMPARE(QFileInfo(eklenenler_.first()).fileName(), u"Yeni_Başlık.textpack"_s);
        QVERIFY(eklenenler_.first().startsWith(kok() + u'/'));
        QStringList sira;
        const auto g = paketGirdileri(eklenenPaketler_.first(), &sira);
        QCOMPARE(sira, QStringList({u"text.md"_s, u"info.json"_s, u"assets/r1"_s}));   // r2 alınamadı, r3 çıkarıldı
        QCOMPARE(QString::fromUtf8(g.value(u"text.md"_s)), beklenen);
        const QJsonObject okur = QJsonDocument::fromJson(g.value(u"info.json"_s)).object().value(u"okur").toObject();
        QCOMPARE(okur.value(u"baslik").toString(), u"Yeni/Başlık"_s);
        QCOMPARE(okur.value(u"yazar").toString(), u"Yeni Yazar"_s);
        QCOMPARE(vekil_->durum(), u"bos"_s);
        QCOMPARE(model()->rowCount(), 0);
        // Ekleme sonrası önizleme silinir: yalnız son kimlik (md kipi işi sunucuda öncekinin yerine geçti, B20/B23).
        QVERIFY(vekil_->islerBitti(5000));
        QCOMPARE(kimlik, onizlemeKimligi(1));
        QCOMPARE(sahte_->silinenKopya(), QStringList{onizlemeKimligi(2)});
        // Paket klasörü yerinde (kuyruk siler).
        QVERIFY(QFile::exists(eklenenler_.first()));
    }

    // B23: bırakılmış işin geç gelen kimliği de silinir (vazgeç sırasında uçan düzeltmenin md kipi işi).
    void gec_gelen_kimlik_silinir()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdKapali = true;
        vekil_->parcaDuzenle(1, u"Uçarken bırakılan"_s);
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        vekil_->vazgec();
        QTRY_COMPARE(sahte_->silinenKopya(), QStringList{onizlemeKimligi(1)});   // o anki kimlik
        sahte_->mdKapisi.release();   // md yanıtı (kimlik 2) iş bırakıldıktan sonra gelir
        QTRY_COMPARE(sahte_->silinenKopya(), QStringList({onizlemeKimligi(1), onizlemeKimligi(2)}));
        QVERIFY(vekil_->islerBitti(5000));
        QCOMPARE(vekil_->durum(), u"bos"_s);
        QCOMPARE(model()->rowCount(), 0);
    }

    // Android M4 eşi: paket yazılırken vazgeç ya da yeni Al → ekleyici çağrılmaz, iş klasörü kalmaz. Paket yazımı
    // resim dosyasının yerine konan FIFO'da durdurulur (yazar açılana dek okuma bekler): yarış belirlenimli.
    void ekle_sirasinda_birakilir_data()
    {
        QTest::addColumn<bool>("yeniAl");
        QTest::newRow("vazgec") << false;
        QTest::newRow("yeni al") << true;
    }

    void ekle_sirasinda_birakilir()
    {
        QFETCH(bool, yeniAl);
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        const QStringList isler = QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        QCOMPARE(isler.size(), 1);
        const QString r1 = kok() + u'/' + isler.first() + u"/r1"_s;
        QVERIFY(QFile::remove(r1));
        QCOMPARE(::mkfifo(QFile::encodeName(r1).constData(), 0600), 0);
        vekil_->ekle();
        QCOMPARE(vekil_->durum(), u"ekleniyor"_s);
        // Okuyucu (paket yazımı) FIFO'yu açınca yazar tıkanmadan açılır. QTRY_VERIFY ifadeyi bir kez daha değerlendirir:
        // açma elle döngüde (fazladan açık yazar ucu okuyucuya EOF'u hiç göstermezdi).
        int fd = -1;
        for (QDeadlineTimer son(5000); fd < 0 && !son.hasExpired(); QTest::qWait(5))
            fd = ::open(QFile::encodeName(r1).constData(), O_WRONLY | O_NONBLOCK);
        QVERIFY(fd >= 0);
        if (yeniAl) {
            vekil_->al(ADRES);
            QTRY_VERIFY(hazirVeResimlerBitti());   // eski işin paket sonucu yeni panel açıkken gelir
        } else {
            vekil_->vazgec();
        }
        const QByteArray bayt = png(16, 12);
        QCOMPARE(::write(fd, bayt.constData(), size_t(bayt.size())), ssize_t(bayt.size()));
        ::close(fd);
        QVERIFY(vekil_->islerBitti(5000));
        QCoreApplication::processEvents();
        QVERIFY(vekil_->islerBitti(5000));
        QVERIFY(eklenenler_.isEmpty());
        const QStringList kalan = QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        QVERIFY(!kalan.contains(isler.first()));
        QCOMPARE(kalan.size(), yeniAl ? 1 : 0);
        // Bayat sonuç yeni işe dokunmaz: uyarı yok, panel hazır ve dolu.
        QCOMPARE(vekil_->hataMetni(), QString());
        QCOMPARE(vekil_->durum(), yeniAl ? u"hazir"_s : u"bos"_s);
        QCOMPARE(model()->rowCount(), yeniAl ? 17 : 0);
    }

    // Ekle'nin yeniden deneme isteğine bekleyen (çıkarılmış) düzeltme katılır; tek uçuş korunur (Android eşi).
    void ekle_bekleyen_duzeltmeyi_katar()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataSayisi = 1;
        vekil_->parcaDuzenle(1, u"A"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        sahte_->mdKapali = true;
        vekil_->parcaDuzenle(4, u"B"_s);
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        vekil_->parcaDuzenle(6, u"C"_s);   // B uçarken: bekler
        vekil_->parcaCikar(4);
        vekil_->parcaCikar(6);
        vekil_->ekle();
        QTest::qWait(30);
        QCOMPARE(sahte_->mdKopya().size(), 2);
        sahte_->mdKapali = false;
        sahte_->mdKapisi.release();
        // B33: yalnız gösterilen (çıkarılmamış) parça vurgulanır; ikinci Ekle yükler.
        QTRY_COMPARE(guncellenenler(), QList<int>{1});
        QVERIFY(eklenenler_.isEmpty());
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        const auto parca = [](const QString& k, const QString& md) {
            return QJsonObject{{u"kimlik"_s, k}, {u"md"_s, md}};
        };
        QCOMPARE(sahte_->mdKopya(),
                 QList<QJsonArray>({QJsonArray{parca(u"p2"_s, u"A"_s)}, QJsonArray{parca(u"p5"_s, u"B"_s)},
                                    QJsonArray{parca(u"p2"_s, u"A"_s), parca(u"p7"_s, u"C"_s)}}));
        QCOMPARE(sahte_->mdUcanAzami.load(), 1);
    }

    // Yeniden deneme olmazsa ardında bekleyen düzeltme takılı kalmaz: hiçbir parça "güncelleniyor"da kalmaz.
    void ekle_olmazsa_bekleyen_surer()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        sahte_->mdHataPlani = {true, false, true};   // A olmaz, B olur, Ekle'nin A+C denemesi olmaz
        vekil_->parcaDuzenle(1, u"A"_s);
        QTRY_COMPARE(parcaDurumu(1), u"guncellenemedi"_s);
        sahte_->mdKapali = true;
        vekil_->parcaDuzenle(4, u"B"_s);
        QTRY_COMPARE(sahte_->mdBekleyen.load(), 1);
        vekil_->parcaDuzenle(6, u"C"_s);
        vekil_->parcaCikar(6);
        vekil_->parcaCikar(4);
        vekil_->ekle();
        sahte_->mdKapali = false;
        sahte_->mdKapisi.release();
        QTRY_COMPARE(vekil_->durum(), u"hazir"_s);
        QVERIFY(vekil_->islerBitti(5000));
        QCOMPARE(sahte_->mdKopya().size(), 3);
        QCOMPARE(sahte_->mdUcanAzami.load(), 1);
        QVERIFY(eklenenler_.isEmpty());
        QCOMPARE(vekil_->hataMetni(), M::ONIZLEME_GUNCELLENEMEDI);
        for (int i = 0; i < model()->rowCount(); ++i)
            QVERIFY2(parcaDurumu(i) != u"guncelleniyor", qPrintable(QString::number(i)));
        QCOMPARE(parcaDurumu(1), u"guncellenemedi"_s);
    }

    // Onay verilirken sunucu hatası Android gibi eşlenir (eski sunucu 404 → DESTEKLENMIYOR).
    void onay_hatasi_eslenir()
    {
        sahte_->onayGerekli = true;
        sahte_->onayHatasi = u"not_found"_s;
        sahte_->onayHataDurumu = 404;
        QSignalSpy onay(vekil_.get(), &BaglantiVekili::onayGerekli);
        vekil_->al(ADRES);
        QTRY_COMPARE(onay.size(), 1);
        vekil_->onayYaniti(true);
        QTRY_COMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), M::ONIZLEME_DESTEKLENMIYOR);
    }

    void ekle_adsiz()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        vekil_->baslikYaz(u"   "_s);
        vekil_->ekle();
        QTRY_COMPARE(eklenenler_.size(), 1);
        QCOMPARE(QFileInfo(eklenenler_.first()).fileName(), u"Adsız yazı.textpack"_s);
    }

    void cok_uzun()
    {
        sahte_->sonuc = sonucKur({paragraf(u"p1"_s, u"Kısa."_s), paragraf(u"p2"_s, u"a"_s.repeated(512 * 1024 - 6))});
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QVERIFY(vekil_->cokUzun());   // "Kısa." + "\n\n" + … = 512 KiB + 1
        QVERIFY(!vekil_->eklenebilir());
        vekil_->ekle();
        QTest::qWait(30);
        QVERIFY(eklenenler_.isEmpty());
        QCOMPARE(vekil_->durum(), u"hazir"_s);
        vekil_->parcaCikar(0);
        QVERIFY(!vekil_->cokUzun());
        QVERIFY(vekil_->eklenebilir());
    }

    void vazgec_temizler()
    {
        // İndirme sürerken: indirici iptal görür, hiçbir şey eklenmez.
        ind_->sayfaBeklet = true;
        vekil_->al(ADRES);
        QTRY_VERIFY(ind_->sayfaIstendi.load());
        QCOMPARE(vekil_->durum(), u"indiriliyor"_s);
        vekil_->vazgec();
        QCOMPARE(vekil_->durum(), u"bos"_s);
        QTRY_VERIFY(ind_->iptalGoruldu.load());
        QVERIFY(eklenenler_.isEmpty());
        // Panel açıkken: klasör silinir, önizleme silinir.
        {
            QMutexLocker k(&ind_->kilit);
            ind_->sayfaBeklet = false;
        }
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QCOMPARE(QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
        vekil_->vazgec();
        QCOMPARE(model()->rowCount(), 0);
        QTRY_VERIFY(sahte_->silinenKopya().contains(onizlemeKimligi(1)));
        QTRY_COMPARE(QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 0);
        QVERIFY(eklenenler_.isEmpty());
    }

    void yeniden_al_oncekini_birakir()
    {
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        vekil_->al(ADRES);
        QTRY_VERIFY(hazirVeResimlerBitti());
        QTRY_VERIFY(sahte_->silinenKopya().contains(onizlemeKimligi(1)));
        QTRY_COMPARE(QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    }

    void hata_esleme_data()
    {
        QTest::addColumn<QString>("baslatHatasi");
        QTest::addColumn<int>("durum");
        QTest::addColumn<QString>("alHatasi");
        QTest::addColumn<QString>("beklenen");
        QTest::newRow("bos") << u"onizleme_bos"_s << 422 << QString() << M::ONIZLEME_BOS;
        QTest::newRow("uzun") << u"yazi_cok_uzun"_s << 422 << QString() << M::YAZI_COK_UZUN;
        QTest::newRow("sinirli") << u"onizleme_sinirli"_s << 429 << QString() << M::ONIZLEME_YOGUN;
        QTest::newRow("post 404") << u"not_found"_s << 404 << QString() << M::ONIZLEME_DESTEKLENMIYOR;
        QTest::newRow("get 404") << QString() << 404 << u"not_found"_s << M::ONIZLEME_HAZIRLANAMADI;
        QTest::newRow("413") << u"sayfa_cok_buyuk"_s << 413 << QString() << M::SAYFA_COK_BUYUK;
        QTest::newRow("bad") << u"bad_onizleme"_s << 400 << QString() << M::ONIZLEME_HAZIRLANAMADI;
        QTest::newRow("503") << u"onizleme_hazirlanamadi"_s << 503 << QString() << M::ONIZLEME_HAZIRLANAMADI;
        QTest::newRow("bilinmeyen") << u"disk_dolu"_s << 507 << QString() << kitapHataMetni(u"disk_dolu"_s);
    }

    void hata_esleme()
    {
        QFETCH(QString, baslatHatasi);
        QFETCH(int, durum);
        QFETCH(QString, alHatasi);
        QFETCH(QString, beklenen);
        sahte_->baslatHatasi = baslatHatasi;
        sahte_->baslatHataDurumu = durum;
        if (!alHatasi.isEmpty()) {
            sahte_->bekletAl = 1;
            sahte_->alHatasi = alHatasi;
            sahte_->alHataDurumu = durum;
        }
        vekil_->al(ADRES);
        QTRY_COMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), beklenen);
        QVERIFY(vekil_->asamaMetni().isEmpty());
        if (!alHatasi.isEmpty())
            QTRY_VERIFY(sahte_->silinenKopya().contains(onizlemeKimligi(1)));   // B23
        QTRY_COMPARE(ind_->yikilan.load(), ind_->kurulan.load());
        QTRY_COMPARE(QDir(kok()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 0);
        // Yeniden dene aynı adresle baştan.
        sahte_->baslatHatasi.clear();
        sahte_->alHatasi.clear();
        sahte_->bekletAl = 0;
        vekil_->yenidenDene();
        QTRY_VERIFY(hazirVeResimlerBitti());
    }

    void hata_esleme_yerel()
    {
        ind_->sayfaHatasi = Hata::YerelAdres;
        vekil_->al(ADRES);
        QTRY_COMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), M::ADRES_YEREL);
        QCOMPARE(sahte_->baslatSayisi, 0);
        // Adres alanı kuralları panel açılmadan.
        QCOMPARE(vekil_->adresDenetle(u""_s), QString());
        QCOMPARE(vekil_->adresDenetle(u"ornek.test/a"_s), QString());
        QCOMPARE(vekil_->adresDenetle(u"http://ornek.test/a"_s), QString());   // https'e çevrilir
        QCOMPARE(vekil_->adresDenetle(u"https://127.0.0.1/"_s), M::ADRES_YEREL);
        QCOMPARE(vekil_->adresDenetle(u"ftp://ornek.test/"_s), M::ADRES_GECERSIZ);
        QCOMPARE(vekil_->adresDenetle(u"https://@ornek.test/"_s), M::ADRES_GECERSIZ);
        vekil_->al(u"https://localhost/"_s);
        QCOMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), M::ADRES_YEREL);
    }

    void esitleme_kapali_ag_yok()
    {
        sunucuVar_ = false;
        vekil_->al(ADRES);
        QTRY_COMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), M::ESITLEME_KAPALI);
        QCOMPARE(ind_->kurulan.load(), 0);   // indirici kurulmadı, sayfaya gidilmedi
        QVERIFY(ind_->istenenSayfalar.isEmpty());
        QCOMPARE(sahte_->baslatSayisi, 0);
        QVERIFY(!durumlar_.contains(u"indiriliyor"_s));
    }

    void beklenmeyen_istisna_hata_olur()
    {
        sahte_->sonuc = QJsonObject{{u"surum"_s, 2}};   // bozuk sonuç
        vekil_->al(ADRES);
        QTRY_COMPARE(vekil_->durum(), u"hata"_s);
        QCOMPARE(vekil_->hataMetni(), M::ONIZLEME_HAZIRLANAMADI);
        QTRY_VERIFY(sahte_->silinenKopya().contains(onizlemeKimligi(1)));
    }

    void artik_supurulur()
    {
        const QString eski = kok() + u"/eski-is"_s, yeni = kok() + u"/yeni-is"_s;
        QVERIFY(QDir().mkpath(eski) && QDir().mkpath(yeni));
        QFile artik(eski + u"/r1"_s);
        QVERIFY(artik.open(QIODevice::WriteOnly));
        artik.close();
        const auto yaslandir = [](const QString& yol, qint64 sn) {
            const time_t t = time_t(QDateTime::currentSecsSinceEpoch() - sn);
            utimbuf z{t, t};
            return ::utime(QFile::encodeName(yol).constData(), &z) == 0;
        };
        QVERIFY(yaslandir(eski, 25 * 3600));
        QVERIFY(yaslandir(yeni, 3600));
        vekil_->supur();
        QVERIFY(vekil_->islerBitti(5000));
        QVERIFY(!QFileInfo::exists(eski));
        QVERIFY(QFileInfo::exists(yeni));
    }

    // ---- önizleme istemcisi (HttpKitapSunucusu; yalnız 127.0.0.1) ----

    void http_onizleme_uclari()
    {
        const QString K = onizlemeKimligi(7);
        const QByteArray sonuc = QJsonDocument(fikstur(u"onizleme-ornek.json"_s).object()).toJson();
        SahteHttpSunucusu sunucu([&](const SahteHttpSunucusu::Istek& i) -> SahteHttpSunucusu::Yanit {
            if (i.yontem == "POST" && i.yol.startsWith("/v1/kitap/onizleme?"))
                return {202, QJsonDocument(QJsonObject{{u"kimlik"_s, K}, {u"durum"_s, u"bekliyor"_s}}).toJson()};
            if (i.yontem == "GET" && i.yol == "/v1/kitap/onizleme/" + K.toLatin1())
                return {200, sonuc, false, false, 0, {{"X-Onizleme-Kimlik", K.toLatin1()}}};
            if (i.yontem == "POST" && i.yol == "/v1/kitap/onizleme/md")
                return {200, R"({"surum":1,"parcalar":[],"resimler":[]})", false, false, 0,
                        {{"X-Onizleme-Kimlik", "kotu kimlik"}}};
            if (i.yontem == "DELETE")
                return {404, R"({"error":"not_found"})"};
            return {500, "{}"};
        });
        HttpKitapSunucusu s(sunucu.adres(), u"tok"_s, 5000);
        const OnizlemeYaniti b = s.onizlemeBaslat("<p>ş</p>", u"windows-1254"_s);
        QVERIFY(!b.hazir);
        QCOMPARE(b.kimlik, K);
        const OnizlemeYaniti a = s.onizlemeAl(K);
        QVERIFY(a.hazir);
        QCOMPARE(a.kimlik, K);
        QCOMPARE(onizlemeAyristir(a.sonuc).parcalar.size(), 17);
        const OnizlemeYaniti m = s.onizlemeMd({QJsonObject{{u"kimlik"_s, u"p1"_s}, {u"md"_s, u"Yeni"_s}}});
        QVERIFY(m.hazir);
        QCOMPARE(m.kimlik, QString());   // biçimi bozuk başlık kimlik sayılmaz
        s.onizlemeSil(K);                // 404 sessiz
        // Biçimi bozuk kimlik sunucuya gitmez.
        QVERIFY_THROWS_EXCEPTION(KitapHatasi, s.onizlemeAl(u"../kitap/x"_s));
        s.onizlemeSil(u"../kitap/x"_s);
        const auto istekler = sunucu.istekler();
        QCOMPARE(istekler.size(), 4);
        QCOMPARE(istekler.at(0).yol, QByteArray("/v1/kitap/onizleme?kodlama=windows-1254"));
        QCOMPARE(istekler.at(0).govde, QByteArray("<p>ş</p>"));
        QVERIFY(istekler.at(0).basliklar.value("content-type").startsWith("text/html"));
        QCOMPARE(istekler.at(0).basliklar.value("authorization"), QByteArray("Bearer tok"));
        const QJsonObject md = QJsonDocument::fromJson(istekler.at(2).govde).object();
        QCOMPARE(md.value(u"surum").toInt(), 1);
        QCOMPARE(md.value(u"parcalar").toArray().first().toObject().value(u"md").toString(), u"Yeni"_s);
        QCOMPARE(istekler.at(3).yontem, QByteArray("DELETE"));
        QCOMPARE(istekler.at(3).yol, "/v1/kitap/onizleme/" + K.toLatin1());
    }

    void http_onizleme_hatalari()
    {
        int kod = 422;
        QByteArray govde = R"({"error":"onizleme_bos","message":"x"})";
        SahteHttpSunucusu sunucu([&](const SahteHttpSunucusu::Istek&) { return SahteHttpSunucusu::Yanit{kod, govde}; });
        HttpKitapSunucusu s(sunucu.adres(), u"tok"_s, 5000);
        const auto hata = [&] {
            try {
                s.onizlemeBaslat("<p>a</p>", {});
            } catch (const KitapHatasi& h) {
                return h;
            }
            return KitapHatasi(u"yok"_s, {});
        };
        KitapHatasi h = hata();
        QCOMPARE(h.kod, u"onizleme_bos"_s);
        QCOMPARE(h.durum, 422);
        QCOMPARE(onizlemeHataMetni(h, true), M::ONIZLEME_BOS);
        kod = 413;
        govde = R"({"error":"sayfa_cok_buyuk"})";
        QCOMPARE(onizlemeHataMetni(hata(), true), M::SAYFA_COK_BUYUK);
        kod = 404;
        govde = "";
        h = hata();
        QCOMPARE(onizlemeHataMetni(h, true), M::ONIZLEME_DESTEKLENMIYOR);
        QCOMPARE(onizlemeHataMetni(h, false), M::ONIZLEME_HAZIRLANAMADI);
        kod = 200;
        govde = "JSON değil";
        h = hata();
        QCOMPARE(h.kullaniciMetni, M::ONIZLEME_HAZIRLANAMADI);
        QVERIFY(!sunucu.istekler().first().yol.contains("kodlama"));   // boş kodlama gönderilmez
    }

    // K27: bütün akış sınamaları boyunca günlükte adres, alan adı, resim kaynağı, başlık ve geçici yol geçmez.
    void gunluk_adres_yok()
    {
        QMutexLocker k(&gunlukKilidi);
        const QStringList yasak = {u"ornek.test"_s, u"ornek.org"_s, u"leylek"_s, u"turna.jpg"_s, u"Kuşların"_s,
                                   u"Yeni/Başlık"_s, u"/baglanti/"_s, u"textpack"_s};
        for (const QString& satir : std::as_const(gunluk))
            for (const QString& y : yasak)
                QVERIFY2(!satir.contains(y), qPrintable(u"günlükte: "_s + y));
    }
};

QTEST_GUILESS_MAIN(BaglantiAkisiTesti)
#include "tst_baglanti_akisi.moc"
