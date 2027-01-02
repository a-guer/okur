// EsitlemeMotoru: gerçek Depo (geçici dosya) + SahteEsitlemeSunucusu, elle saat.

#include <QtTest>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/HesapBagi.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/esitleme/Paket.h"
#include "cekirdek/isaret/IsaretYazici.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
namespace D = kelam::esitleme_durum;

namespace {

const QString KURULUM = u"0123456789abcdef0123456789abcdef"_s;
const QString MASAUSTU = u"masaustu"_s;   // token
const QString TELEFON = u"telefon01"_s;
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString LEMALAR = u"herkul:risale:lemalar"_s;
const qint64 BASLANGIC = 1'764'600'000'000;

QString konum(int n) { return QStringLiteral(R"({"version":2,"textPosition":%1,"href":"OEBPS/chapter-0001.xhtml"})").arg(n); }

QString telefonHlc(qint64 ms) { return Hlc::bicim(ms, 0, TELEFON); }

const QStringList SOZLESME_AD_ALANLARI{
    u"kitap"_s, u"klasor"_s, u"klasor_bag"_s, u"etiket"_s, u"etiket_bag"_s, u"yer_imi"_s, u"not"_s,
    u"okuma_kaydi"_s, u"okuma_araligi"_s, u"plan_gunu_ozeti"_s, u"orman_gunu"_s, u"orman_adasi"_s,
    u"sozcuk"_s, u"sozcuk_bakis"_s, u"sozcuk_notu"_s, u"madde_acilis"_s, u"tdv_gizli"_s,
    u"ayar"_s, u"ayar_cihaz"_s, u"profil"_s, u"koy"_s};

struct Ortam {
    QTemporaryDir dizin;
    qint64 saat = BASLANGIC;
    Depo depo{dizin.filePath(u"kelam.sqlite"_s)};
    Hlc hlc{KURULUM, [this] { return saat; }};
    BlobDeposu blob{dizin.filePath(u"blob"_s)};
    SahteEsitlemeSunucusu sunucu{[this] { return saat; }};
    std::unique_ptr<EsitlemeSunucusu> istemci = sunucu.istemci(MASAUSTU);
    std::unique_ptr<EsitlemeSunucusu> telefon = sunucu.istemci(TELEFON);
    EsitlemeMotoru motor{depo, hlc, blob, [this] { return saat; }};
    QList<std::pair<QString, QString>> uygulananlar;

    Ortam()
    {
        if (!depo.ac())
            qFatal("depo açılamadı");
        motor.uygulandiginda([this](const QString& ns, const QString& key) { uygulananlar.append({ns, key}); });
    }
    bool onayla() { return motor.onayVer(*istemci) == DonguSonucu::Tamam; }
    DonguSonucu dongu() { return motor.dongu(*istemci); }
    void konumYaz(const QString& kitap, int n, double ilerleme = 0.3)
    {
        KitapYazici(depo, hlc).konumYaz(kitap, konum(n), ilerleme, saat);
    }
    void notYaz(const QString& key, const QString& ns = u"not"_s)
    {
        depo.yerelYaz(ns, key, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, key}}, hlc.damga());
    }
    // Bütün kayıtlar (mezarlar dahil), içerikleriyle. Sıra yok: bilinmeyen kayıt saklanırken sırası 0 olur.
    QStringList hepsi() const
    {
        QStringList l;
        for (const Kayit& k : depo.butunKayitlar())
            l << QStringList{k.ns, k.key, k.hlc, QString::number(k.silindi),
                     k.doc ? QString::fromUtf8(QJsonDocument(*k.doc).toJson(QJsonDocument::Compact)) : u"-"_s}.join(u'|');
        return l;
    }
    // Bir sözcük ve o sözcüğün Sözler'deki bakışı.
    void kelimeYaz()
    {
        Sozcuk z;
        z.tdvId = u"t1"_s;
        z.gorunen = z.katliAnahtar = u"hakikat"_s;
        z.tdvTur = TUR_DOGRUDAN;
        z.ilkBakis = z.sonBakis = saat;
        depo.yerelYaz(sozluk_ns::SOZCUK, sozcukAnahtari(z.tdvId, {}), z.belge(), hlc.damga());
        Bakis b;
        b.anahtar = u"44444444-4444-4444-8444-444444444444"_s;
        b.sozcuk = sozcukAnahtari(z.tdvId, {});
        b.kitapId = SOZLER;
        b.cevreMetin = u"çevre"_s;
        b.tarih = saat;
        b.katliYazilis = z.katliAnahtar;
        depo.yerelYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), hlc.damga());
    }
    QString notMetni(const QString& key) const
    {
        const auto k = depo.kayit(u"not"_s, key);
        return !k ? u"<yok>"_s : k->silindi || !k->doc ? u"<silindi>"_s : k->doc->value(u"note"_s).toString();
    }
    // Eşitleme her cihazda kapanır (A2A-42): "buradan", "baska-cihazdan", "donuste" (hesap gidip dönmüş, çekmeden önce buradan)
    // ya da sunucu yalnız sıfırlanır ("epoch").
    void herCihazdaKapat(const QString& yol)
    {
        if (yol == u"baska-cihazdan") {
            telefon->onay(true);
            telefon->onay(false);
            QCOMPARE(dongu(), DonguSonucu::Kapandi);
        } else if (yol == u"epoch") {
            sunucu.bosalt();
            QCOMPARE(dongu(), DonguSonucu::Tamam);
        } else {
            if (yol == u"donuste") {
                QVERIFY(motor.hesabaBaglanildi(u"u2"_s));
                QVERIFY(motor.hesabaBaglanildi(u"u1"_s));
            }
            QCOMPARE(motor.onayiGeriAl(*istemci), DonguSonucu::Kapandi);
        }
        QVERIFY(sunucu.kayitlar().isEmpty());
    }
    // Öbür cihaz yeni sunucuya önce yazdı: bu cihaz dökemez.
    void telefonDoldurur()
    {
        sunucu.telefonYazar(u"kitap"_s, LEMALAR, QJsonObject{{u"rafta"_s, true}}, telefonHlc(saat - 10));
    }
    // Telefonun yeniden dökümü ("Evet"): `not` ve `sozcuk_notu` saklanan damgasıyla, öbürleri satırın saatinden yeniden kurulan
    // damgayla (Android Hlc.eski: sayaç 0, telefonun kimliği) gider. Mezar dökülmez; sunucudaki yeni kayıt eskiyi reddeder.
    void telefonDoker(const QHash<QPair<QString, QString>, SahteEsitlemeSunucusu::Kayit>& satirlar)
    {
        for (auto it = satirlar.cbegin(); it != satirlar.cend(); ++it) {
            const auto& [ns, key] = it.key();
            const QString hlc = ns == u"not" || ns == u"sozcuk_notu" ? it->hlc : telefonHlc(Hlc::ms(it->hlc));
            const auto var = sunucu.kayit(ns, key);
            if (!it->silindi && (!var || var->hlc < hlc)) sunucu.telefonYazar(ns, key, it->doc, hlc);
        }
    }
    QString durum(const QString& a) const { return depo.durum(a).value_or(QString()); }
    // Sunucunun baştan çekmede vermediği eklenen kitap (cihazda kalır, gönderilmez).
    bool yalnizBurada(const QString& kitap) const
    {
        return depo.durum(u"esitleme.yalniz_burada."_s + kitap).has_value();
    }
    int cagriSayisi(const QString& uc) const
    {
        int n = 0;
        for (const QString& c : sunucu.cagrilar())
            if (c.section(u':', 0, 0) == MASAUSTU && c.section(u':', 1, 1) == uc)
                ++n;
        return n;
    }
};

QString kitapAnahtari(QChar harf) { return u"u-"_s + QString(32, harf); }

QJsonObject sunucuBelgesi(const Ortam& o, const QString& ns, const QString& key)
{
    const auto k = o.sunucu.kayit(ns, key);
    return k && k->doc ? *k->doc : QJsonObject{};
}

// Depo dosyasına ikinci bağlantıdan SQL (tetik kurmak, bozmak).
bool dosyadaCalistir(const QString& dosya, const QString& sql)
{
    bool tamam = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"yan"_s);
        db.setDatabaseName(dosya);
        tamam = db.open() && QSqlQuery(db).exec(sql);
        db.close();
    }
    QSqlDatabase::removeDatabase(u"yan"_s);
    return tamam;
}

// `ret`teki anahtarı kabul etmeyen sunucu: kazananı vermez ya da bozuk verir.
class KazanansizRet : public EsitlemeSunucusu {
public:
    KazanansizRet(EsitlemeSunucusu& asil, QString ret, std::optional<UzakKayit> kazanan = {})
        : asil_(asil), ret_(std::move(ret)), kazanan_(std::move(kazanan))
    {
    }
    qint64 onay(bool kabul) override { return asil_.onay(kabul); }
    GonderYaniti gonder(const QList<GidenDegisiklik>& d) override
    {
        GonderYaniti y = asil_.gonder(d);
        for (GonderSonucu& s : y.sonuclar)
            if (s.key == ret_)
                s.kabul = false, s.kazanan = kazanan_;
        return y;
    }
    CekYaniti cek(qint64 since, int limit) override { return asil_.cek(since, limit); }
    void blobKoy(const QString& sha, const QByteArray& veri) override { asil_.blobKoy(sha, veri); }
    std::optional<QByteArray> blobAl(const QString& sha) override { return asil_.blobAl(sha); }
    HesapDurumu hesapDurumu() override { return asil_.hesapDurumu(); }

private:
    EsitlemeSunucusu& asil_;
    QString ret_;
    std::optional<UzakKayit> kazanan_;
};

// onay(false): asıl sunucuya (istenirse) uygulanır, sonra yanıt yerine hata gelir.
class OnayHatasi : public EsitlemeSunucusu {
public:
    OnayHatasi(EsitlemeSunucusu& asil, bool uygula, std::function<void()> firlat)
        : asil_(asil), uygula_(uygula), firlat_(std::move(firlat))
    {
    }
    qint64 onay(bool kabul) override
    {
        const qint64 epoch = uygula_ || kabul ? asil_.onay(kabul) : 0;
        if (!kabul)
            firlat_();
        return epoch;
    }
    GonderYaniti gonder(const QList<GidenDegisiklik>& d) override { return asil_.gonder(d); }
    CekYaniti cek(qint64 since, int limit) override { return asil_.cek(since, limit); }
    void blobKoy(const QString& sha, const QByteArray& veri) override { asil_.blobKoy(sha, veri); }
    std::optional<QByteArray> blobAl(const QString& sha) override { return asil_.blobAl(sha); }
    HesapDurumu hesapDurumu() override { return asil_.hesapDurumu(); }

private:
    EsitlemeSunucusu& asil_;
    bool uygula_;
    std::function<void()> firlat_;
};

} // namespace

class TstEsitlemeMotoru : public QObject {
    Q_OBJECT

private slots:
    // Ruling 5b + Review Focus: telefonda favori/gizli kitap, masaüstü ilk eşitlemeden önce okur.
    void ilk_eslemede_once_cekilir_favori_ve_raf_korunur()
    {
        Ortam o;
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER,
                              QJsonObject{{u"readingProgress"_s, 0.1}, {u"locatorJson"_s, konum(5)},
                                          {u"lastReadTime"_s, BASLANGIC - 60000}, {u"isFavorite"_s, true},
                                          {u"rafta"_s, false}, {u"gelecekAlan"_s, u"x"_s}},
                              telefonHlc(BASLANGIC - 60000));
        o.konumYaz(SOZLER, 900, 0.6);   // yerel belge isFavorite=false, rafta=true (henüz çekilmedi)
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QStringList c = o.sunucu.cagrilar();
        QVERIFY(c.indexOf(MASAUSTU + u":cek"_s) < c.indexOf(MASAUSTU + u":gonder"_s));
        const QJsonObject s = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        QCOMPARE(s.value(u"locatorJson"_s).toString(), konum(900));
        QCOMPARE(s.value(u"isFavorite"_s), QJsonValue(true));
        QCOMPARE(s.value(u"rafta"_s), QJsonValue(false));
        QCOMPARE(s.value(u"gelecekAlan"_s).toString(), u"x"_s);   // uzak belgenin bilinmeyen alanı korunur
        QCOMPARE(o.sunucu.kayit(u"kitap"_s, SOZLER)->hlc.section(u'-', 2), KURULUM);
        const Kayit yerel = *o.depo.kayit(u"kitap"_s, SOZLER);
        QCOMPARE(yerel.doc->value(u"isFavorite"_s), QJsonValue(true));
        QCOMPARE(yerel.doc->value(u"rafta"_s), QJsonValue(false));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.uygulananlar.contains(std::pair{u"kitap"_s, SOZLER}));
    }

    // Ruling 5b her döngüde: ilk eşitlemeden sonra da telefonun daha yeni favori değişikliği, masaüstünün daha da
    // yeni konum yazımıyla ezilmez.
    void her_dongude_push_oncesi_cekilir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 10);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        QJsonObject tel = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        tel.insert(u"isFavorite"_s, true);
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telefonHlc(o.saat));
        o.saat += 1000;
        o.konumYaz(SOZLER, 20);   // yerel belge hâlâ isFavorite=false; HLC'si telefonunkinden büyük
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject s = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        QCOMPARE(s.value(u"isFavorite"_s), QJsonValue(true));
        QCOMPARE(s.value(u"locatorJson"_s).toString(), konum(20));
    }

    void masaustu_konumu_telefona_gider_ve_geri_gelir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 100);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(100));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.depo.durum(D::SON));
        // Telefon okur: daha yeni konum masaüstüne gelir.
        o.saat += 60000;
        QJsonObject tel = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        tel.insert(u"locatorJson"_s, konum(555));
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telefonHlc(o.saat));
        o.uygulananlar.clear();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.kayit(u"kitap"_s, SOZLER)->doc->value(u"locatorJson"_s).toString(), konum(555));
        QVERIFY(o.uygulananlar.contains(std::pair{u"kitap"_s, SOZLER}));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        // Sonraki yerel damga gözlenen telefon damgasından büyük.
        QVERIFY(o.hlc.damga() > telefonHlc(o.saat));
        QVERIFY(Hlc::ms(o.durum(D::HLC_SON)) >= o.saat);   // hlc.son döngü sonunda yazılır
    }

    // A2-32 N2 (i): hlc.son yalnız büyür. Anytype iş parçacığı (kendi Hlc'siyle) daha büyük bir damgayı saklamışken döngünün
    // sonundaki yazım onu küçültmez; döngünün kendi damgası büyükse o yazılır.
    void hlc_son_yalniz_buyur()
    {
        Ortam o;
        QVERIFY(o.onayla());
        const QString buyuk = Hlc::bicim(o.saat + 600'000, 7, KURULUM);
        o.depo.durumYaz(D::HLC_SON, buyuk);
        o.konumYaz(SOZLER, 100);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.durum(D::HLC_SON), buyuk);
        o.saat += 900'000;
        o.konumYaz(SOZLER, 101);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY2(o.durum(D::HLC_SON) > buyuk, qPrintable(o.durum(D::HLC_SON)));
        QCOMPARE(o.durum(D::HLC_SON), o.hlc.son());
    }

    // Ruling 8a: kitap açıkken telefondan daha yeni konum gelir; sayfa çevirmeden kapatmak (zorla yazım) uzak
    // konumu korur, yalnız lastReadTime ilerler.
    void zorla_yazim_uzak_konumu_diriltmez()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 100);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 60000;
        QJsonObject tel = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        tel.insert(u"locatorJson"_s, konum(777));
        tel.insert(u"readingProgress"_s, 0.77);
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 5000;
        const auto d = KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat);
        QVERIFY(d);
        QCOMPARE(d->konumJson, konum(777));
        const Kayit k = *o.depo.kayit(u"kitap"_s, SOZLER);
        QCOMPARE(k.doc->value(u"locatorJson"_s).toString(), konum(777));
        QCOMPARE(k.doc->value(u"readingProgress"_s).toDouble(), 0.77);
        QCOMPARE(k.doc->value(u"lastReadTime"_s).toInteger(), o.saat);
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(777));
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"lastReadTime"_s).toInteger(), o.saat);
        // Kaydı olmayan kitapta hiçbir şey yazılmaz.
        QVERIFY(!KitapYazici(o.depo, o.hlc).sonOkumaYaz(LEMALAR, o.saat));
        QVERIFY(!o.depo.kayit(u"kitap"_s, LEMALAR));
    }

    // Sözlük dışı her ad alanı (bilinmeyenler dahil) olduğu gibi saklanır. Beş sözlük ad alanı birleşir
    // (SozlukAdAlanlari; tst_sozluk_esitleme).
    void butun_ad_alanlari_saklanir_degistirilmez()
    {
        Ortam o;
        QStringList adlar;
        for (const QString& ns : SOZLESME_AD_ALANLARI)
            if (!sozlukAdAlani(ns))
                adlar.append(ns);
        adlar.append(u"gelecek_ns"_s);
        QCOMPARE(SOZLESME_AD_ALANLARI.size(), 21);
        QCOMPARE(adlar.size(), 21 - 5 + 1);
        for (int i = 0; i < adlar.size(); ++i)
            o.sunucu.telefonYazar(adlar[i], u"anahtar-%1"_s.arg(i),
                                  QJsonObject{{u"deger"_s, i}, {u"ic"_s, QJsonObject{{u"z"_s, 1.5}, {u"a"_s, QJsonArray{1, u"ş"_s}}}}},
                                  telefonHlc(BASLANGIC - 1000 + i));
        const auto once = o.sunucu.kayitlar();
        QVERIFY(o.onayla());
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            o.saat += 30000;
        }
        for (int i = 0; i < adlar.size(); ++i) {
            const auto k = o.depo.kayit(adlar[i], u"anahtar-%1"_s.arg(i));
            QVERIFY2(k, qPrintable(adlar[i]));
            QCOMPARE(k->doc->value(u"deger"_s).toInt(), i);
            QCOMPARE(k->doc->value(u"ic"_s).toObject().value(u"a"_s).toArray().at(1).toString(), u"ş"_s);
            QCOMPARE(k->hlc, telefonHlc(BASLANGIC - 1000 + i));
        }
        QCOMPARE(o.sunucu.kayitlar().size(), once.size());
        for (auto it = once.cbegin(); it != once.cend(); ++it) {
            QCOMPARE(o.sunucu.kayit(it.key().first, it.key().second)->seq, it->seq);
            QCOMPARE(o.sunucu.kayit(it.key().first, it.key().second)->hlc, it->hlc);
        }
        QCOMPARE(o.cagriSayisi(u"gonder"_s), 0);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    void bozuk_kayit_dongu_durdurmaz()
    {
        Ortam o;
        o.sunucu.bozukKayitEkle(u"not"_s, u"bozuk"_s, telefonHlc(BASLANGIC - 10));
        o.sunucu.telefonYazar(u"not"_s, u"saglam"_s, QJsonObject{{u"metin"_s, u"a"_s}}, telefonHlc(BASLANGIC - 5));
        o.sunucu.telefonYazar(u"not"_s, u"bozuk_hlc"_s, QJsonObject{{u"metin"_s, u"b"_s}}, u"bozuk"_s);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(u"not"_s, u"saglam"_s));
        QVERIFY(!o.depo.kayit(u"not"_s, u"bozuk"_s));
        QVERIFY(!o.depo.kayit(u"not"_s, u"bozuk_hlc"_s));
        QCOMPARE(o.durum(D::DUSEN), u"2"_s);
        QVERIFY(!o.durum(D::IMLEC).isEmpty());
    }

    void paketleme_500_ve_4mb()
    {
        QList<GidenDegisiklik> kucuk;
        for (int i = 0; i < 600; ++i)
            kucuk.append({u"okuma_kaydi"_s, u"k%1"_s.arg(i), QJsonObject{{u"duration"_s, i}}, telefonHlc(BASLANGIC + i), false});
        const auto p1 = paket::paketle(kucuk);
        QCOMPARE(p1.size(), 2);
        QCOMPARE(p1[0].size(), 500);
        QCOMPARE(p1[1].size(), 100);
        QCOMPARE(p1[1].first().key, u"k500"_s);

        QList<GidenDegisiklik> buyuk;
        for (int i = 0; i < 30; ++i)
            buyuk.append({u"koy"_s, u"b%1"_s.arg(i), QJsonObject{{u"t"_s, QString(200 * 1024, u'a')}}, telefonHlc(BASLANGIC), false});
        const auto p2 = paket::paketle(buyuk);
        QVERIFY(p2.size() >= 2);
        int toplam = 0;
        for (const auto& p : p2) {
            QVERIFY(paket::govde(p).size() <= 4194304);
            toplam += p.size();
        }
        QCOMPARE(toplam, 30);
        QCOMPARE(p2.first().size(), 20);   // 20 × ~205 KB ≤ 4 MB, 21 aşar
        // Gövde = zarf + parçalar + virgüller (paketleme ölçüsü gönderilen baytlarla aynı).
        qsizetype beklenen = 14 + 19;
        for (const GidenDegisiklik& g : p2.first())
            beklenen += paket::degisiklikJson(g).size();
        QCOMPARE(paket::govde(p2.first()).size(), beklenen);
    }

    void yerel_denetim_kurallari()
    {
        const qint64 s = BASLANGIC;
        auto d = [](QString ns, QString key, QString hlc, std::optional<QJsonObject> doc = QJsonObject{}) {
            return GidenDegisiklik{ns, key, doc, hlc, !doc};
        };
        const QString h = telefonHlc(s);
        auto kod = [](const GidenDegisiklik& g, qint64 simdi) { return paket::yerelDenetim(g, simdi).value_or(u"-"_s); };
        QCOMPARE(kod(d(u"kitap"_s, u"a"_s, h), s), u"-"_s);
        QCOMPARE(kod(d(u"Kitap"_s, u"a"_s, h), s), u"bad_ns"_s);
        QCOMPARE(kod(d(QString(33, u'a'), u"a"_s, h), s), u"bad_ns"_s);
        QCOMPARE(kod(d(u"kitap"_s, QString(), h), s), u"bad_key"_s);
        QCOMPARE(kod(d(u"kitap"_s, QString(257, u'a'), h), s), u"bad_key"_s);
        QCOMPARE(kod(d(u"kitap"_s, QString(256, u'ş'), h), s), u"-"_s);
        // 256 kod noktası, 512 UTF-16 birimi (Python len kod noktası sayar).
        QString emoji;
        for (int i = 0; i < 256; ++i)
            emoji += QString::fromUcs4(U"\U0001F600", 1);
        QCOMPARE(kod(d(u"kitap"_s, emoji, h), s), u"-"_s);
        QCOMPARE(kod(d(u"kitap"_s, u"a\u0007b"_s, h), s), u"bad_key"_s);
        QCOMPARE(kod(d(u"kitap"_s, u"a\u0085b"_s, h), s), u"bad_key"_s);   // C1 de Cc
        QCOMPARE(kod(d(u"kitap"_s, QString(QChar(0xD800)), h), s), u"bad_key"_s);
        QCOMPARE(kod(d(u"kitap"_s, u"a"_s, u"1764600000000-0000-ş"_s), s), u"bad_hlc"_s);
        QCOMPARE(kod(d(u"kitap"_s, u"a"_s, telefonHlc(s + 86'400'000)), s), u"-"_s);
        QCOMPARE(kod(d(u"kitap"_s, u"a"_s, telefonHlc(s + 86'400'001)), s), u"hlc_future"_s);
        // Belge boyu Python json.dumps(ensure_ascii=False) ile: {"t":"…"} = 8 bayt + içerik.
        const QJsonObject sinirda{{u"t"_s, QString(262144 - 8, u'a')}};
        QCOMPARE(paket::sunucuJsonBoyu(sinirda), 262144);
        QCOMPARE(kod(d(u"koy"_s, u"a"_s, h, sinirda), s), u"-"_s);
        QCOMPARE(kod(d(u"koy"_s, u"a"_s, h, QJsonObject{{u"t"_s, QString(262144 - 7, u'a')}}), s),
                 u"too_large"_s);
        // Kaçışlar: " \ \n iki bayt, U+0001 altı, ş iki, € üç, 😀 dört, '/' bir.
        QCOMPARE(paket::sunucuJsonBoyu(QJsonValue(u"\"\\\n\u0001ş€/"_s + QString::fromUcs4(U"\U0001F600", 1))),
                 2 + 2 + 2 + 2 + 6 + 2 + 3 + 1 + 4);
        QCOMPARE(paket::sunucuJsonBoyu(QJsonObject{{u"a"_s, QJsonArray{1, true, QJsonValue::Null}}, {u"b"_s, false}}),
                 qsizetype(QByteArray(R"({"a":[1,true,null],"b":false})").size()));
        // Gerçek sunucunun ölçüsüyle (python3: len(json.dumps(doc, ensure_ascii=False, separators=(",", ":"))
        // .encode())) hesaplanmış vektörler: istemcinin kendi denetleyicisinden bağımsız sapma yakalayıcı.
        QCOMPARE(paket::sunucuJsonBoyu(QJsonObject{
                     {u"a"_s, u"</script>\u2028\u0085x"_s},
                     {u"b"_s, QJsonArray{1, 2.5, -3, true, QJsonValue::Null}},
                     {u"c"_s, QJsonObject{{u"ş"_s, u"€"_s + QString::fromUcs4(U"\U0001F600", 1)}}}}),
                 69);
        QCOMPARE(paket::sunucuJsonBoyu(QJsonObject{{u"t"_s, QString::fromUtf16(u"\b\f\n\r\t\u0000\u001f\"\\/\u007f", 11)}}), 36);
        QCOMPARE(paket::sunucuJsonBoyu(QJsonObject{
                     {u"metin"_s, u"بِسْمِ اللّٰهِ الرَّحْمٰنِ الرَّحِيمِ"_s}, {u"sayfa"_s, 0.125},
                     {u"bos"_s, QJsonObject{}}, {u"dizi"_s, QJsonArray{}}}),
                 116);
        QCOMPARE(paket::sunucuJsonBoyu(QJsonObject{
                     {u"readingProgress"_s, 0.3}, {u"locatorJson"_s, uR"({"version":2,"textPosition":900})"_s},
                     {u"lastReadTime"_s, qint64(1764600000000)}, {u"isFavorite"_s, false}, {u"rafta"_s, true}}),
                 137);
        // Silme kaydı belgesiz.
        QCOMPARE(kod(d(u"kitap"_s, u"a"_s, h, std::nullopt), s), u"-"_s);
    }

    void yerel_denetim_dusurur()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.depo.yerelYaz(u"kitap"_s, u"a\u0007b"_s, QJsonObject{{u"rafta"_s, true}}, o.hlc.damga());
        o.depo.yerelYaz(u"kitap"_s, u"gelecek"_s, QJsonObject{{u"rafta"_s, true}},
                        Hlc::bicim(o.saat + 2 * EsitlemeMotoru::GUN_MS, 0, KURULUM));
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));
        QVERIFY(!o.sunucu.kayit(u"kitap"_s, u"a\u0007b"_s));
        QVERIFY(!o.sunucu.kayit(u"kitap"_s, u"gelecek"_s));
        QCOMPARE(o.durum(D::DUSEN), u"2"_s);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.depo.kayit(u"kitap"_s, u"gelecek"_s));   // yerel kayıt kalır, yalnız gönderilmez
    }

    void index_hatasi_yalniz_o_degisikligi_dusurur()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(u"kitap-a"_s, 1);
        o.konumYaz(u"kitap-b"_s, 2);
        o.konumYaz(u"kitap-c"_s, 3);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) {
            a.reddet = [](const GidenDegisiklik& g) -> std::optional<QString> {
                return g.key == u"kitap-b" ? std::optional<QString>(u"bad_doc"_s) : std::nullopt;
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, u"kitap-a"_s));
        QVERIFY(!o.sunucu.kayit(u"kitap"_s, u"kitap-b"_s));
        QVERIFY(o.sunucu.kayit(u"kitap"_s, u"kitap-c"_s));
        QCOMPARE(o.durum(D::DUSEN), u"1"_s);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.cagriSayisi(u"gonder"_s), 2);
    }

    void body_too_large_yariya_boler()
    {
        Ortam o;
        QVERIFY(o.onayla());
        for (int i = 0; i < 4; ++i)
            o.depo.yerelYaz(u"koy"_s, u"k%1"_s.arg(i), QJsonObject{{u"t"_s, QString(1000, u'a')}}, o.hlc.damga());
        o.depo.yerelYaz(u"koy"_s, u"dev"_s, QJsonObject{{u"t"_s, QString(5000, u'a')}}, o.hlc.damga());
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.govdeSiniri = 2500; });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (int i = 0; i < 4; ++i)
            QVERIFY(o.sunucu.kayit(u"koy"_s, u"k%1"_s.arg(i)));
        QVERIFY(!o.sunucu.kayit(u"koy"_s, u"dev"_s));
        QCOMPARE(o.durum(D::DUSEN), u"1"_s);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        for (const auto& p : o.sunucu.gonderilenler())
            QVERIFY(p.size() <= 2);
    }

    void sync_quota_duraklatir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = true; });
        QCOMPARE(o.dongu(), DonguSonucu::AlanDoldu);
        QVERIFY(o.motor.durum().alanDoldu);
        QCOMPARE(o.durum(D::ALAN_DOLDU), QString::number(o.saat));
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QVERIFY(!o.depo.durum(D::SON));
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = false; });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.motor.durum().alanDoldu);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    void ucustayken_degisen_kayit_gidende_kalir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        bool bir = true;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (!bir)
                    return;
                bir = false;
                o.saat += 10;
                o.konumYaz(SOZLER, 2);
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(1));
        const auto giden = o.depo.giden(-1);
        QCOMPARE(giden.size(), 1);
        QCOMPARE(giden[0].hlc, o.depo.kayit(u"kitap"_s, SOZLER)->hlc);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(2));
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    void reddedilen_push_kazanani_benimser()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        const QString telHlc = telefonHlc(o.saat + 600000);   // telefon saati ileride
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (!o.sunucu.kayit(u"kitap"_s, SOZLER))
                    o.sunucu.telefonYazar(u"kitap"_s, SOZLER,
                                          QJsonObject{{u"locatorJson"_s, konum(42)}, {u"isFavorite"_s, true}}, telHlc);
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const Kayit k = *o.depo.kayit(u"kitap"_s, SOZLER);
        QCOMPARE(k.hlc, telHlc);
        QCOMPARE(k.doc->value(u"locatorJson"_s).toString(), konum(42));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.hlc.damga() > telHlc);
        QVERIFY(o.uygulananlar.contains(std::pair{u"kitap"_s, SOZLER}));
    }

    void kimlik_reddi_401()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.konumYaz(SOZLER, 2);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizUclar = {u"cek"_s}; });
        QCOMPARE(o.dongu(), DonguSonucu::KimlikReddedildi);
        QVERIFY(o.depo.kayit(u"kitap"_s, SOZLER));
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QCOMPARE(o.durum(D::ONAY), u"1"_s);
        QVERIFY(!o.durum(D::IMLEC).isEmpty());
    }

    void eski_sunucu_404()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.destekYok = true; });
        QCOMPARE(o.dongu(), DonguSonucu::Desteklenmiyor);
        QVERIFY(o.motor.durum().desteklenmiyor);
        const int n = o.sunucu.cagrilar().size();
        o.saat += EsitlemeMotoru::GUN_MS - 1;
        QCOMPARE(o.dongu(), DonguSonucu::Desteklenmiyor);
        QCOMPARE(o.sunucu.cagrilar().size(), n);   // 24 saat içinde ağa çıkılmaz
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.destekYok = false; });
        o.saat += 2;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.motor.durum().desteklenmiyor);
    }

    void onay_baska_cihazda_geri_alininca_kapanir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.durum(D::EPOCH), u"1"_s);
        o.depo.durumYaz(D::BLOB_ONEKI + u"ab"_s.repeated(32), u"1"_s);
        o.konumYaz(SOZLER, 2);
        QCOMPARE(o.telefon->onay(true), 1);
        QCOMPARE(o.telefon->onay(false), 2);   // telefon geri aldı: sunucu boş, bütün onaylar 0
        QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
        const EsitlemeDurumu d = o.motor.durum();
        QVERIFY(!d.acik);
        QVERIFY(d.baskaCihazdaKapandi);
        QCOMPARE(o.durum(D::ONAY), u"0"_s);
        QCOMPARE(o.durum(D::KAPANIYOR), u"1"_s);
        QVERIFY(!o.depo.durum(D::IMLEC));
        QVERIFY(!o.depo.durum(D::EPOCH));
        QVERIFY(!o.depo.durum(D::BLOB_ONEKI + u"ab"_s.repeated(32)));
        QCOMPARE(o.depo.gidenSayisi(), 1);           // gönderilmemiş konum bekler (A2-51)
        QVERIFY(o.depo.kayit(u"kitap"_s, SOZLER));   // yerel veri kalır
        QCOMPARE(o.cagriSayisi(u"onay"_s), 1);       // onay kendiliğinden yenilenmedi
        const int n = o.sunucu.cagrilar().size();
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);
        QCOMPARE(o.sunucu.cagrilar().size(), n);
        // Yalnız okurun onayı yeniden açar.
        QVERIFY(o.onayla());
        QVERIFY(!o.motor.durum().baskaCihazdaKapandi);
        QVERIFY(!o.depo.durum(D::KAPANIYOR));
        QCOMPARE(o.durum(D::EPOCH), u"2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));   // boş sunucuya döküldü
    }

    // Baştan çekmede gelmeyen `kitaplarim` kaydı silinmez (denetim C-1, Ö-1): yalnız bu cihazda diye işaretlenir, işaret
    // hiçbir yere gönderilmez. Sunucuda yeniden belirince işaret kalkar; kaydı yalnız gerçek mezar siler.
    void sunucuda_olmayan_kitaplarim_isaretlenir_data()
    {
        QTest::addColumn<bool>("sunucuBos");
        QTest::addColumn<bool>("yedektenDondu");
        QTest::newRow("kapatip acma, bos sunucu") << true << false;
        QTest::newRow("kapatip acma, dolu sunucu") << false << false;
        QTest::newRow("yedekten donus, bos sunucu") << true << true;
        QTest::newRow("yedekten donus, dolu sunucu") << false << true;
    }

    void sunucuda_olmayan_kitaplarim_isaretlenir()
    {
        QFETCH(bool, sunucuBos);
        QFETCH(bool, yedektenDondu);
        const QString ns = u"kitaplarim"_s, eksik = kitapAnahtari(u'a'), kalan = kitapAnahtari(u'b');
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        for (const QString& k : {eksik, kalan})
            o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // imleçli çekme hiçbir şey işaretlemez
        QVERIFY(!o.yalnizBurada(eksik) && !o.yalnizBurada(kalan));

        if (yedektenDondu) {
            o.sunucu.bosalt();   // epoch yükselir
        } else {
            o.telefon->onay(true);
            o.telefon->onay(false);
            QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
            QVERIFY(o.onayla());
        }
        if (!sunucuBos)
            o.sunucu.telefonYazar(ns, kalan, QJsonObject{{u"baslik"_s, u"Yeni"_s}}, telefonHlc(o.saat - 5));
        if (yedektenDondu)
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // yeni epoch görülür, imleç silinir
        o.uygulananlar.clear();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.depo.kayit(ns, eksik)->silindi);
        QVERIFY(o.depo.kayit(ns, eksik)->doc);
        QVERIFY(o.yalnizBurada(eksik));
        QVERIFY(o.uygulananlar.contains(std::pair(ns, eksik)));   // raf yenilenir
        QVERIFY(!o.depo.kayit(ns, kalan)->silindi);
        QCOMPARE(o.yalnizBurada(kalan), sunucuBos);
        QVERIFY(!o.depo.kayit(u"kitap"_s, SOZLER)->silindi);
        QVERIFY(!o.sunucu.kayit(ns, eksik));   // ne kayıt ne mezar gönderilir
        QVERIFY(!o.depo.gidenHlc(ns, eksik));

        // Artımlı çekmede yeniden belirir: işaret kalkar.
        o.uygulananlar.clear();
        o.sunucu.telefonYazar(ns, eksik, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 20));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.yalnizBurada(eksik));
        QVERIFY(o.uygulananlar.contains(std::pair(ns, eksik)));

        // Gerçek mezar siler.
        o.sunucu.telefonYazar(ns, eksik, std::nullopt, telefonHlc(o.saat - 3));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, eksik)->silindi);
        QVERIFY(!o.yalnizBurada(eksik));
    }

    // Üçüncü birleşme: aynı baştan çekmede hem gelmeyen `kitaplarim` kaydı işaretlenir (k5) hem de eski sürümü gelen not
    // kendi metniyle kalıp gönderilir (A2-51); ikisi de bildirilir (raf ve Defter yenilenir).
    void bastan_cekmede_isaret_ve_eski_surum_birlikte()
    {
        const QString ns = u"kitaplarim"_s, k = kitapAnahtari(u'a');
        Ortam o;
        o.motor.hesabaBaglanildi(u"u1"_s);
        QVERIFY(o.onayla());
        o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QString yerelHlc = o.depo.kayit(u"not"_s, u"n1"_s)->hlc;

        o.sunucu.bosalt();
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"daha eski metin"_s}},
                              telefonHlc(o.saat - 5000));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // yeni epoch görülür, imleç silinir
        o.uygulananlar.clear();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.yalnizBurada(k));
        QVERIFY(!o.depo.kayit(ns, k)->silindi);
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"n1"_s);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"n1"_s).value(u"note"_s).toString(), u"n1"_s);
        QCOMPARE(o.sunucu.kayit(u"not"_s, u"n1"_s)->hlc, yerelHlc);
        QVERIFY(!o.sunucu.kayit(ns, k));
        QVERIFY(o.uygulananlar.contains(std::pair(ns, k)));
        QVERIFY(o.uygulananlar.contains(std::pair(u"not"_s, u"n1"_s)));
    }

    // İşaretliyken mezarı gelen kayıt silinir, işareti kalmaz; hesap değişince işaretler de gider.
    void isaretli_kitaplarim_mezari_ve_hesap()
    {
        const QString ns = u"kitaplarim"_s, a = kitapAnahtari(u'a'), b = kitapAnahtari(u'b');
        Ortam o;
        o.motor.hesabaBaglanildi(u"u1"_s);
        QVERIFY(o.onayla());
        for (const QString& k : {a, b})
            o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.sunucu.bosalt();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.yalnizBurada(a) && o.yalnizBurada(b));
        o.sunucu.telefonYazar(ns, a, std::nullopt, telefonHlc(o.saat - 5));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, a)->silindi);
        QVERIFY(!o.yalnizBurada(a));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(!o.yalnizBurada(b));
    }

    // Birleşik dal denetimi I1 (A3-28): hesap değişince sunucuda kopyası bilinmeyen kitabın kaydı sahibinin kasasına gider,
    // öbür hesapta görünmez, sahibi dönünce kendi HLC'siyle ve "yalnız bu cihazda" diye gelir; hiç gönderilmez. Bilinen kitap
    // saklanmaz (yeniden iner).
    void kopyasi_bilinmeyen_kitap_sahibiyle_doner_data()
    {
        QTest::addColumn<QString>("yol");
        QTest::addColumn<bool>("saklanir");
        QTest::newRow("bilinen") << u"bilinen"_s << false;
        QTest::newRow("cikis yapilmis") << u"cikis"_s << true;   // A3-30
        QTest::newRow("401 almis") << u"401"_s << true;
        QTest::newRow("her cihazda kapatilmis") << u"kapat"_s << true;
        QTest::newRow("isaretli") << u"isaretli"_s << true;
        QTest::newRow("bu surecte cekilmemis") << u"surec"_s << true;
        QTest::newRow("epoch degisti, cekme bitmedi") << u"epoch"_s << true;
    }
    void kopyasi_bilinmeyen_kitap_sahibiyle_doner()
    {
        QFETCH(QString, yol);
        QFETCH(bool, saklanir);
        const QString ns = u"kitaplarim"_s, a = kitapAnahtari(u'a');
        Ortam o;
        o.motor.hesabaBaglanildi(u"u1"_s);
        QVERIFY(o.onayla());
        const QString hlc = telefonHlc(o.saat - 10);
        o.sunucu.telefonYazar(ns, a, QJsonObject{{u"baslik"_s, u"Ad"_s}}, hlc);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        EsitlemeMotoru yeni(o.depo, o.hlc, o.blob, [&o] { return o.saat; });
        EsitlemeMotoru& motor = yol == u"surec" ? yeni : o.motor;
        if (yol == u"cikis") {
            o.motor.yerelOnayiKapat();
        } else if (yol == u"401") {
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.insert(MASAUSTU); });
            QCOMPARE(o.dongu(), DonguSonucu::KimlikReddedildi);
            o.motor.yerelOnayiKapat();   // VeriServisi::sonucIsle
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.clear(); });
        } else if (yol == u"kapat") {
            QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        } else if (yol == u"isaretli" || yol == u"epoch") {
            o.sunucu.bosalt();
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            if (yol == u"isaretli")
                QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QCOMPARE(o.yalnizBurada(a), yol == u"isaretli");
        }
        const auto gorunmez = [&] {
            return !o.depo.kayit(ns, a) && !o.yalnizBurada(a) && o.depo.gidenSayisi() == 0;
        };
        QVERIFY(motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(gorunmez());
        QVERIFY(motor.hesabaBaglanildi(u"u3"_s));
        QVERIFY(gorunmez());
        QVERIFY(motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.depo.kayit(ns, a).has_value(), saklanir);
        QCOMPARE(o.yalnizBurada(a), saklanir);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.depo.durumlar(u"saklanan."_s).isEmpty());
        if (!saklanir)
            return;
        QCOMPARE(o.depo.kayit(ns, a)->hlc, hlc);
        QCOMPARE(o.depo.kayit(ns, a)->doc->value(u"baslik"_s).toString(), u"Ad"_s);
        // Çekmeden yine gidip döner; sonra sunucu kaydı verir: işaret kalkar.
        QVERIFY(motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(gorunmez());
        QVERIFY(motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.yalnizBurada(a));
        o.sunucu.bosalt();
        o.sunucu.telefonYazar(ns, a, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 5));
        QCOMPARE(motor.onayVer(*o.istemci), DonguSonucu::Tamam);
        QCOMPARE(motor.dongu(*o.istemci), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, a) && !o.yalnizBurada(a));
        for (const auto& paket : o.sunucu.gonderilenler())
            for (const GidenDegisiklik& d : paket)
                QVERIFY(d.ns != ns);
    }

    // Dönen kitapta karar k5'in mezar kuralıdır: eldeki kayıttan yeni mezar siler, eskisi silmez.
    void donen_kitabin_mezari()
    {
        const QString ns = u"kitaplarim"_s, a = kitapAnahtari(u'a'), b = kitapAnahtari(u'b');
        Ortam o;
        o.motor.hesabaBaglanildi(u"u1"_s);
        QVERIFY(o.onayla());
        for (const QString& k : {a, b})
            o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        EsitlemeMotoru yeni(o.depo, o.hlc, o.blob, [&o] { return o.saat; });
        QVERIFY(yeni.hesabaBaglanildi(u"u2"_s));
        QVERIFY(yeni.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.yalnizBurada(a) && o.yalnizBurada(b));
        o.sunucu.telefonYazar(ns, a, std::nullopt, telefonHlc(o.saat - 5));
        o.sunucu.telefonYazar(ns, b, std::nullopt, telefonHlc(o.saat - 20));
        QCOMPARE(yeni.onayVer(*o.istemci), DonguSonucu::Tamam);
        QCOMPARE(yeni.dongu(*o.istemci), DonguSonucu::Tamam);
        QVERIFY(!o.yalnizBurada(a) && (!o.depo.kayit(ns, a) || o.depo.kayit(ns, a)->silindi));
        QVERIFY(o.yalnizBurada(b) && !o.depo.kayit(ns, b)->silindi);
    }

    // Yeniden denetim m-1: kitap silinip yeniden eklendi, sonra sunucu silindiği ana döndü. Eldeki kayıttan eski mezar
    // kaydı silmez, işaretler; sonradan silinen kitabın mezarı siler.
    void yedekten_donen_eski_mezar_isaretler()
    {
        const QString ns = u"kitaplarim"_s, k = kitapAnahtari(u'a');
        const QJsonObject belge{{u"baslik"_s, u"Ad"_s}};
        Ortam o;
        const QString mezar = telefonHlc(o.saat - 40);
        QVERIFY(o.onayla());
        o.sunucu.telefonYazar(ns, k, belge, telefonHlc(o.saat - 50));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.sunucu.telefonYazar(ns, k, std::nullopt, mezar);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, k)->silindi);
        QVERIFY(!o.yalnizBurada(k));
        o.sunucu.telefonYazar(ns, k, belge, telefonHlc(o.saat - 30));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.depo.kayit(ns, k)->silindi);

        o.sunucu.bosalt();   // epoch yükselir
        o.sunucu.telefonYazar(ns, k, std::nullopt, mezar);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // yeni epoch görülür, imleç silinir
        for (int tur = 0; tur < 2; ++tur) {
            o.uygulananlar.clear();
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QVERIFY(!o.depo.kayit(ns, k)->silindi);
            QCOMPARE(o.depo.kayit(ns, k)->doc, std::optional(belge));
            QVERIFY(o.yalnizBurada(k));
            QCOMPARE(o.uygulananlar.contains(std::pair(ns, k)), tur == 0);   // raf bir kez yenilenir
            QVERIFY(!o.depo.gidenHlc(ns, k));
            o.depo.durumSil(D::IMLEC);   // mezar bir daha gelir
        }

        // Yeniden eklenir, sonra gerçekten silinir.
        o.sunucu.telefonYazar(ns, k, belge, telefonHlc(o.saat - 20));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.yalnizBurada(k));
        o.sunucu.telefonYazar(ns, k, std::nullopt, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, k)->silindi);
        QVERIFY(!o.yalnizBurada(k));
    }

    // Denetim m-5: baştan çekme çok sayfalıyken ve yarıda kesilip yeniden başlayınca yalnız gerçekten gelmeyen kayıt
    // işaretlenir; çekme bitmeden hiçbir kayıt işaretlenmez.
    void yarida_kesilen_bastan_cekme_isaretlemez()
    {
        const QString ns = u"kitaplarim"_s;
        const QStringList hepsi{kitapAnahtari(u'a'), kitapAnahtari(u'b'), kitapAnahtari(u'c'), kitapAnahtari(u'd')};
        Ortam o;
        QVERIFY(o.onayla());
        for (const QString& k : hepsi)
            o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.sunucu.bosalt();
        for (const QString& k : hepsi.mid(0, 3))   // sonuncu yedekte yok
            o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // yeni epoch
        int cekme = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            a.cekIcinde = [&] {
                if (++cekme == 3)
                    throw AgHatasi("kesildi");
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);   // iki sayfa geldi, üçüncüde ağ gitti
        QVERIFY(!o.depo.durum(D::IMLEC));
        for (const QString& k : hepsi)
            QVERIFY(!o.yalnizBurada(k));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(cekme, 6);   // baştan, üç sayfa
        for (const QString& k : hepsi) {
            QVERIFY(!o.depo.kayit(ns, k)->silindi);
            QCOMPARE(o.yalnizBurada(k), k == hepsi.last());
        }
    }

    // Denetim m-4: "devamı var" deyip ilerlemeyen yanıt çekmenin sonu sayılmaz; eksik listeden sonuç çıkarılmaz.
    void ilerlemeyen_cekme_isaretlemez()
    {
        class Ilerlemeyen : public KazanansizRet {
        public:
            using KazanansizRet::KazanansizRet;
            CekYaniti cek(qint64 since, int) override
            {
                CekYaniti y;
                y.epoch = epoch;
                y.next = since;
                y.more = true;
                return y;
            }
            qint64 epoch = 0;
        };
        const QString ns = u"kitaplarim"_s, k = kitapAnahtari(u'a');
        Ortam o;
        QVERIFY(o.onayla());
        o.sunucu.telefonYazar(ns, k, QJsonObject{{u"baslik"_s, u"Ad"_s}}, telefonHlc(o.saat - 10));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.depo.durumSil(D::IMLEC);   // baştan çekilecek, kayıt durur (yerelde kapatmak imleci silmez, A2-50)
        o.depo.durumSil(D::ILK_CEKME);
        Ilerlemeyen kotu(*o.istemci, QString());
        kotu.epoch = o.sunucu.epoch();
        o.motor.dongu(kotu);
        QVERIFY(!o.depo.kayit(ns, k)->silindi);
        QVERIFY(!o.yalnizBurada(k));
        // Çekme bitmiş de sayılmaz: sağlam sunucuyla baştan çekilir.
        QVERIFY(!o.depo.durum(D::IMLEC));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.yalnizBurada(k));
        QVERIFY(o.motor.ilkCekmeBitti());
    }

    // Yarıda kalmış kapanış (onay "1" kaldı ama kapanış işareti var): onay asla kendiliğinden yenilenmez.
    void kapanis_isareti_onayi_kapatir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.depo.durumYaz(D::KAPANIYOR, u"1"_s);
        const int n = o.sunucu.cagrilar().size();
        QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
        QCOMPARE(o.durum(D::ONAY), u"0"_s);
        QCOMPARE(o.sunucu.cagrilar().size(), n);
    }

    void ayni_epochta_403_onayi_yeniler()
    {
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.sunucu.onayKaldir(MASAUSTU);   // ör. sunucuda cihaz satırı yenilendi; epoch aynı
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.cagriSayisi(u"onay"_s), 2);
        QCOMPARE(o.cagriSayisi(u"hesapDurumu"_s), 1);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));
        // Yenilenen onay yine 403 alırsa döngü sonsuza dek dönmez.
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizUclar.clear(); });
        o.sunucu.onayKaldir(MASAUSTU);
        o.sunucu.sonrakiHata(u"onay"_s, SunucuHatasi(500, u"internal"_s, u""_s));
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
    }

    void epoch_degisince_imlec_silinir_ve_doker()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        o.depo.uzaktanUygula(Kayit{u"not"_s, u"n1"_s, QJsonObject{{u"m"_s, 1}}, telefonHlc(BASLANGIC - 5), false, 3});
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));
        o.sunucu.bosalt();   // sunucu verisi silindi, epoch 2 (onay bu cihazda açık kaldı)
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.durum(D::EPOCH), u"2"_s);
        QVERIFY(!o.depo.durum(D::IMLEC));
        QVERIFY(o.sunucu.kayitlar().isEmpty());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
        QCOMPARE(o.sunucu.kayit(u"kitap"_s, SOZLER)->hlc, o.depo.kayit(u"kitap"_s, SOZLER)->hlc);
        QCOMPARE(o.sunucu.kayit(u"not"_s, u"n1"_s)->hlc, telefonHlc(BASLANGIC - 5));   // kendi HLC'siyle
    }

    void bos_sunucuda_ilk_eslemede_doker()
    {
        Ortam o;
        o.depo.uzaktanUygula(Kayit{u"not"_s, u"n1"_s, QJsonObject{{u"m"_s, 1}}, telefonHlc(BASLANGIC - 50), false, 7});
        o.depo.uzaktanUygula(Kayit{u"not"_s, u"silik"_s, std::nullopt, telefonHlc(BASLANGIC - 40), true, 8});
        o.konumYaz(SOZLER, 1);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
        QCOMPARE(o.sunucu.kayit(u"not"_s, u"n1"_s)->hlc, telefonHlc(BASLANGIC - 50));
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));
        QVERIFY(!o.sunucu.kayit(u"not"_s, u"silik"_s));   // silinmişler dökülmez
        QCOMPARE(o.depo.gidenSayisi(), 0);
        // Dolu sunucuda (ikinci cihaz) döküm yok: yalnız kendi yazdıkları gider.
        Ortam p;
        p.sunucu.telefonYazar(u"kitap"_s, LEMALAR, QJsonObject{{u"rafta"_s, true}}, telefonHlc(BASLANGIC - 10));
        p.depo.uzaktanUygula(Kayit{u"not"_s, u"eski"_s, QJsonObject{{u"m"_s, 1}}, telefonHlc(BASLANGIC - 50), false, 7});
        QVERIFY(p.onayla());
        QCOMPARE(p.dongu(), DonguSonucu::Tamam);
        QVERIFY(!p.sunucu.kayit(u"not"_s, u"eski"_s));
        QCOMPARE(p.cagriSayisi(u"gonder"_s), 0);
    }

    void blob_once_yuklenir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // imleç kurulsun (sonra döküm olmasın)
        const QByteArray kapak("kapak-baytlari");
        const QString sha = BlobDeposu::sha(kapak);
        QVERIFY(o.blob.yaz(sha, kapak));
        o.depo.yerelYaz(u"klasor"_s, u"k1"_s, QJsonObject{{u"ad"_s, u"Raf"_s}, {u"kapak"_s, sha}}, o.hlc.damga());
        o.depo.yerelYaz(u"klasor"_s, u"k2"_s, QJsonObject{{u"ad"_s, u"Raf 2"_s}, {u"kapak"_s, sha}}, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QStringList c = o.sunucu.cagrilar();
        const qsizetype koy = c.indexOf(MASAUSTU + u":blobKoy:"_s + sha);
        QVERIFY(koy >= 0);
        QVERIFY(koy < c.lastIndexOf(MASAUSTU + u":gonder"_s));
        QCOMPARE(o.cagriSayisi(u"blobKoy"_s), 1);
        QCOMPARE(o.sunucu.bloblar().value(sha), kapak);
        QCOMPARE(o.durum(D::BLOB_ONEKI + sha), u"1"_s);
        QVERIFY(o.sunucu.kayit(u"klasor"_s, u"k1"_s));
    }

    void pull_bloblari_indir_sha_dogrular()
    {
        Ortam o;
        const QByteArray dogru("dogru"), yanlis("yanlis");
        const QString sha1 = BlobDeposu::sha(dogru), sha2 = BlobDeposu::sha("baska"), sha3 = BlobDeposu::sha("yok");
        o.sunucu.blobKoyDogrudan(sha1, dogru);
        o.sunucu.blobKoyDogrudan(sha2, yanlis);   // sha tutmuyor
        o.sunucu.telefonYazar(u"klasor"_s, u"a"_s, QJsonObject{{u"kapak"_s, sha1}}, telefonHlc(BASLANGIC - 3));
        o.sunucu.telefonYazar(u"klasor"_s, u"b"_s, QJsonObject{{u"kapak"_s, sha2}}, telefonHlc(BASLANGIC - 2));
        o.sunucu.telefonYazar(u"klasor"_s, u"c"_s, QJsonObject{{u"kapak"_s, sha3}}, telefonHlc(BASLANGIC - 1));
        o.sunucu.telefonYazar(u"profil"_s, u"avatar"_s, QJsonObject{{u"sha256"_s, sha1}}, telefonHlc(BASLANGIC));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.blob.var(sha1));
        QCOMPARE(*o.blob.oku(sha1), dogru);
        QVERIFY(!o.blob.var(sha2));
        QVERIFY(!o.blob.var(sha3));
        QCOMPARE(o.cagriSayisi(u"blobAl"_s), 3);   // sha1 bir kez
        for (const QString& k : {u"a"_s, u"b"_s, u"c"_s})
            QVERIFY(o.depo.kayit(u"klasor"_s, k));
        QVERIFY(o.depo.kayit(u"profil"_s, u"avatar"_s));
        QVERIFY(!BlobDeposu(o.dizin.filePath(u"x"_s)).yaz(sha2, yanlis));
    }

    void okuma_kayitlari_kurulum_kimligiyle_gider()
    {
        Ortam o;
        QVERIFY(o.onayla());
        const QDateTime yerel(QDate(2026, 12, 2), QTime(10, 0));
        const qint64 bas = yerel.toMSecsSinceEpoch(), son = bas + 600000;
        o.saat = son;
        OkumaKaydiYazici(o.depo, o.hlc, KURULUM).oturumYaz(SOZLER, bas, son);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QString kayitAnahtari = SOZLER + u":2026-12-02:"_s + KURULUM;
        QVERIFY(o.sunucu.kayit(u"okuma_kaydi"_s, kayitAnahtari));
        QCOMPARE(o.sunucu.kayit(u"okuma_kaydi"_s, kayitAnahtari)->doc->value(u"duration"_s).toInteger(), 600000);
        QVERIFY(o.sunucu.kayit(u"okuma_araligi"_s, KURULUM + u':' + QString::number(bas)));
    }

    void ag_hatasi_tekrar()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = true; });
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QVERIFY(!o.depo.durum(D::SON));
    }

    void onayi_geri_al_kapatir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = true; });
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Tekrar);
        QCOMPARE(o.durum(D::ONAY), u"1"_s);   // ağ hatasında yerel durum değişmez
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = false; });
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        QVERIFY(o.sunucu.kayitlar().isEmpty());
        QCOMPARE(o.durum(D::ONAY), u"0"_s);
        QVERIFY(!o.motor.durum().acik);
        QVERIFY(!o.motor.durum().baskaCihazdaKapandi);
        QVERIFY(o.depo.kayit(u"kitap"_s, SOZLER));
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);
    }

    void hesap_degisince_yerel_veri_silinir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        o.depo.durumYaz(u"cihaz.kurulum"_s, KURULUM);
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));   // aynı hesap: veri kalır
        QVERIFY(o.depo.kayit(u"kitap"_s, SOZLER));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(!o.depo.kayit(u"kitap"_s, SOZLER));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(!o.depo.durum(D::ONAY));
        QCOMPARE(o.durum(D::HESAP), u"u2"_s);
        QCOMPARE(o.durum(u"cihaz.kurulum"_s), KURULUM);
    }

    void durum_alanlari()
    {
        Ortam o;
        QCOMPARE(o.motor.durum(), EsitlemeDurumu{});
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        EsitlemeDurumu d = o.motor.durum();
        QVERIFY(d.acik);
        QCOMPARE(d.bekleyen, 1);
        QVERIFY(!d.son);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        d = o.motor.durum();
        QCOMPARE(d.son, std::optional<qint64>(o.saat));
        QCOMPARE(d.bekleyen, 0);
    }

    // İnceleme 1 (Ruling 8a, çekmeden önce kapanış): telefon daha yeni konumu gönderdi, masaüstü henüz çekmedi;
    // okur sayfa çevirmeden kapatır (yalnız lastReadTime). Sonraki döngüde telefonun konumu kazanır, lastReadTime
    // ikisinin büyüğü olur; telefonun konumu hiçbir yerde silinmez.
    void kapanis_cekmeden_once_telefon_konumu_kazanir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 100, 0.1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 60000;
        QJsonObject tel = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        tel.insert(u"locatorJson"_s, konum(777));
        tel.insert(u"readingProgress"_s, 0.77);
        tel.insert(u"lastReadTime"_s, o.saat);
        tel.insert(u"isFavorite"_s, true);
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telefonHlc(o.saat));
        o.saat += 5000;   // masaüstü (çekmeden) kapanır: HLC'si telefonunkinden büyük
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat));
        const qint64 kapanis = o.saat;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const Kayit k = *o.depo.kayit(u"kitap"_s, SOZLER);
        QCOMPARE(k.doc->value(u"locatorJson"_s).toString(), konum(777));
        QCOMPARE(k.doc->value(u"readingProgress"_s).toDouble(), 0.77);
        QCOMPARE(k.doc->value(u"lastReadTime"_s).toInteger(), kapanis);
        QCOMPARE(k.doc->value(u"isFavorite"_s), QJsonValue(true));
        const QJsonObject s = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        QCOMPARE(s.value(u"locatorJson"_s).toString(), konum(777));
        QCOMPARE(s.value(u"lastReadTime"_s).toInteger(), kapanis);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(!o.depo.durum(KitapYazici::SON_OKUMA_TABANI + SOZLER));   // gönderilince taban işareti kalkar
        // Ardışık iki kapanış da (taban ilk kapanışın tabanı kalır) telefonun konumunu ezmez.
        o.saat += 60000;
        tel.insert(u"locatorJson"_s, konum(888));
        tel.insert(u"lastReadTime"_s, o.saat);
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telefonHlc(o.saat));
        o.saat += 1000;
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat));
        o.saat += 1000;
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(888));
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"lastReadTime"_s).toInteger(), o.saat);
    }

    // Gerçek yerel konum değişikliği (konumYaz) bekliyorsa üstündeki kapanış onu "yalnız son okuma"ya çevirmez:
    // daha eski uzak konum yerel konumu ezmez (K7).
    void son_okuma_gercek_yerel_konumu_ezmez()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 100);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        QJsonObject tel = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        tel.insert(u"locatorJson"_s, konum(200));
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telefonHlc(o.saat));
        o.saat += 1000;
        o.konumYaz(SOZLER, 300);   // okur sayfa çevirdi (telefondan sonra)
        o.saat += 1000;
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat));
        QVERIFY(!o.depo.durum(KitapYazici::SON_OKUMA_TABANI + SOZLER));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(300));
        // Yeni bir konum yazımı eski taban işaretini kaldırır.
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat + 10));
        QVERIFY(o.depo.durum(KitapYazici::SON_OKUMA_TABANI + SOZLER));
        o.konumYaz(SOZLER, 400);
        QVERIFY(!o.depo.durum(KitapYazici::SON_OKUMA_TABANI + SOZLER));
    }

    // İnceleme 4: 401/Çıkış yerel onayı kapatır; imleç, giden ve hesap kaydı kalır.
    void yerel_onay_kapanir_imlec_ve_giden_kalir()
    {
        Ortam o;
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s) == false);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.konumYaz(SOZLER, 1);
        o.motor.yerelOnayiKapat();
        QCOMPARE(o.durum(D::ONAY), u"0"_s);
        QVERIFY(o.depo.durum(D::IMLEC));
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QCOMPARE(o.durum(D::HESAP), u"u1"_s);
        const int n = o.sunucu.cagrilar().size();
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);   // okur yeniden onaylamadan sunucu onayı sessizce yenilenmez
        QCOMPARE(o.sunucu.cagrilar().size(), n);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));
    }

    // Task 11 "Şimdi değil" (A2-50): yalnız yerel ret; kuyruk, tabanlar ve imleç kalır, sunucuya hiçbir şey gitmez.
    void onay_yerelde_reddedilir()
    {
        Ortam o;
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s) == false);
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.konumYaz(SOZLER, 2);
        o.konumYaz(LEMALAR, 3);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(LEMALAR, o.saat + 1));
        o.konumYaz(SOZLER, 4);
        o.notYaz(u"n1"_s);
        o.depo.durumYaz(IsaretYazici::NOT_TABANI + u"n1"_s, u"taban"_s);
        const int n = o.sunucu.cagrilar().size();
        o.motor.onayiYereldeReddet();
        QCOMPARE(o.durum(D::ONAY), u"0"_s);
        QCOMPARE(o.depo.gidenSayisi(), 3);
        QVERIFY(o.depo.durum(D::IMLEC));
        QVERIFY(!o.motor.ilkCekmeBitti());
        QVERIFY(o.depo.durum(KitapYazici::SON_OKUMA_TABANI + LEMALAR));
        QCOMPARE(o.durum(IsaretYazici::NOT_TABANI + u"n1"_s), u"taban"_s);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{1, false}));   // kuyrukta: sayı kesin
        QCOMPARE(o.durum(D::HESAP), u"u1"_s);
        QVERIFY(o.depo.kayit(u"kitap"_s, SOZLER));
        QVERIFY(o.sunucu.kayit(u"kitap"_s, SOZLER));   // sunucu verisi silinmedi
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);
        QCOMPARE(o.sunucu.cagrilar().size(), n);
        QCOMPARE(o.depo.gidenSayisi(), 3);
    }

    // A2-50. "Şimdi değil"den sonra eşitlemeyi açmak: reddetmeden önce ve sonra yapılan yerel düzenleme kendi HLC'siyle yarışır,
    // çevrimdışı silinen dirilmez; bekleyen yazımı olmayan kayıtta telefonun değişikliği geçer. Onay kapalıyken hiçbir şey gitmez.
    // Hesap değiştirmemiş, dönüşte reddeden ve reddettikten sonra gidip dönen A için aynıdır.
    void reddedip_acinca_yerel_degisiklik_yarisir_data()
    {
        QTest::addColumn<QString>("hal");
        for (const char* h : {"duz", "donuste", "sonra-degisim"}) QTest::newRow(h) << QString::fromLatin1(h);
    }
    void reddedip_acinca_yerel_degisiklik_yarisir()
    {
        QFETCH(QString, hal);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const char* n : {"yerelYeni", "telefonYeni", "silinen", "sonraDuzenlenen", "sonraSilinen", "temiz", "telefondaSilinen"})
            o.notYaz(QString::fromLatin1(n));
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto yaz = [&](const QString& n, const QString& m) {
            o.depo.yerelYaz(u"not"_s, n, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, m}}, o.hlc.damga());
        };
        const auto git_gel = [&] { return o.motor.hesabaBaglanildi(u"u2"_s) && o.motor.hesabaBaglanildi(u"u1"_s); };
        const auto sunucudaki = [&] {
            QMap<QString, QString> l;
            const auto k = o.sunucu.kayitlar();
            for (auto it = k.cbegin(); it != k.cend(); ++it) l.insert(it.key().second, it->hlc);
            return l;
        };
        o.saat += 1000;
        yaz(u"yerelYeni"_s, u"yerel"_s);
        yaz(u"telefonYeni"_s, u"yerel"_s);
        o.depo.yerelSil(u"not"_s, u"silinen"_s, o.hlc.damga());
        if (hal == u"donuste"_s) QVERIFY(git_gel());
        const auto once = sunucudaki();
        const qsizetype gonderilen = o.sunucu.gonderilenler().size();
        o.motor.onayiYereldeReddet();
        o.saat += 1000;
        yaz(u"sonraDuzenlenen"_s, u"yerel"_s);
        o.depo.yerelSil(u"not"_s, u"sonraSilinen"_s, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);
        if (hal == u"sonra-degisim"_s) QVERIFY(git_gel());
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);
        QCOMPARE(sunucudaki(), once);
        QCOMPARE(o.sunucu.gonderilenler().size(), gonderilen);
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"telefonYeni"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"telefon"_s}}, telefonHlc(o.saat));
        o.sunucu.telefonYazar(u"not"_s, u"telefondaSilinen"_s, std::nullopt, telefonHlc(o.saat));

        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QMap<QString, QString> beklenen{{u"yerelYeni"_s, u"yerel"_s}, {u"telefonYeni"_s, u"telefon"_s}, {u"silinen"_s, u"<silindi>"_s},
            {u"sonraDuzenlenen"_s, u"yerel"_s}, {u"sonraSilinen"_s, u"<silindi>"_s}, {u"temiz"_s, u"temiz"_s},
            {u"telefondaSilinen"_s, u"<silindi>"_s}};
        QMap<QString, QString> burada, sunucuda;
        for (auto it = beklenen.cbegin(); it != beklenen.cend(); ++it) {
            const auto y = o.depo.kayit(u"not"_s, it.key());
            const auto u = o.sunucu.kayit(u"not"_s, it.key());
            burada.insert(it.key(), y->silindi ? u"<silindi>"_s : y->doc->value(u"note"_s).toString());
            sunucuda.insert(it.key(), u->silindi ? u"<silindi>"_s : u->doc->value(u"note"_s).toString());
        }
        QCOMPARE(burada, beklenen);
        QCOMPARE(sunucuda, beklenen);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // İnceleme 5: boş sunucu dökümü imleçle aynı işlemde; döküm yazılamazsa imleç de yazılmaz, sonraki döngü döker.
    void bos_sunucu_dokumu_imlecle_ayni_islemde()
    {
        Ortam o;
        o.depo.uzaktanUygula(Kayit{u"not"_s, u"n1"_s, QJsonObject{{u"m"_s, 1}}, telefonHlc(BASLANGIC - 5), false, 3});
        QVERIFY(o.onayla());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"tetik"_s);
            db.setDatabaseName(o.depo.dosya());
            QVERIFY(db.open());
            QVERIFY(QSqlQuery(db).exec(u"CREATE TRIGGER dokum_bozuk BEFORE INSERT ON giden "
                                       "BEGIN SELECT RAISE(ABORT, 'sinama'); END"_s));
            db.close();
        }
        QSqlDatabase::removeDatabase(u"tetik"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u".*"_s));
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        QVERIFY(!o.depo.durum(D::IMLEC));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"tetik"_s);
            db.setDatabaseName(o.depo.dosya());
            QVERIFY(db.open());
            QVERIFY(QSqlQuery(db).exec(u"DROP TRIGGER dokum_bozuk"_s));
            db.close();
        }
        QSqlDatabase::removeDatabase(u"tetik"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
    }

    // ---- hesap değişiminde silinecek notlar (K25, K26) ----

    // İşaret yokken: yalnız gönderilmemiş canlı notlar ve yer imleri sayılır (her kitaptan; konum ve silmeler değil).
    void silinecek_not_yalniz_gonderilmemisler()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"y1"_s, u"yer_imi"_s);
        o.notYaz(u"k1"_s, u"sozcuk_notu"_s);
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{3, false}));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
        o.notYaz(u"n2"_s);
        o.depo.yerelSil(u"yer_imi"_s, u"y1"_s, o.hlc.damga());
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{1, false}));
    }

    // Giden kuyruğunun ya da sunucudaki kopyanın kaybolduğu her yol işaret koyar: sonra yeniden eşitlense de (sunucu
    // boş değil, döküm yok) kaybolan notun kopyası yoktur; bütün notlar "kopyası olmayabilir" sayılır.
    // Birleşme k5 M2 (a): `not`un kazanansız reddinde işaret konur, P34 tabanı da gider (bayat taban kalmaz), giden boşalır;
    // yerel kayıt durur.
    void not_kazanansiz_reddinde_taban_gider_isaret_kalir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.telefonDoldurur();
        o.notYaz(u"gonderilen"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.depo.durum(D::NOT_KANITSIZ));
        o.notYaz(u"kaybolan"_s);
        o.depo.durumYaz(IsaretYazici::NOT_TABANI + u"kaybolan"_s, u"sunucudaki eski metin"_s);
        KazanansizRet s(*o.istemci, u"kaybolan"_s);
        QCOMPARE(o.motor.dongu(s), DonguSonucu::Tamam);
        QCOMPARE(o.durum(D::NOT_KANITSIZ), u"1"_s);
        QVERIFY(!o.depo.durum(IsaretYazici::NOT_TABANI + u"kaybolan"_s));
        QVERIFY(!o.depo.gidenHlc(u"not"_s, u"kaybolan"_s));
        const std::optional<Kayit> k = o.depo.kayit(u"not"_s, u"kaybolan"_s);
        QVERIFY(k && !k->silindi);
    }

    void kayip_yollari_isaret_koyar_data()
    {
        QTest::addColumn<QString>("yol");
        for (const char* yol : {"her cihazda kapatıldı", "başka cihazda kapatıldı", "sunucu reddetti",
                                "kazanansız ret", "bozuk kazanan", "bozuk kazanan, kelime notu",
                                "gövde çok büyük", "epoch değişti"})
            QTest::newRow(yol) << QString::fromUtf8(yol);
    }
    void kayip_yollari_isaret_koyar()
    {
        QFETCH(QString, yol);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.telefonDoldurur();
        o.notYaz(u"gonderilen"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
        const QString ns = yol == u"bozuk kazanan, kelime notu" ? u"sozcuk_notu"_s : u"not"_s;
        o.notYaz(u"kaybolan"_s, ns);
        if (yol == u"her cihazda kapatıldı") {
            QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        } else if (yol == u"başka cihazda kapatıldı") {
            o.sunucu.onayVer(TELEFON);
            o.telefon->onay(false);
            QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
        } else if (yol == u"sunucu reddetti") {
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) {
                a.reddet = [](const GidenDegisiklik& g) {
                    return g.key == u"kaybolan" ? std::optional<QString>(u"bad_doc"_s) : std::nullopt;
                };
            });
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.reddet = {}; });
        } else if (yol == u"kazanansız ret") {
            KazanansizRet s(*o.istemci, u"kaybolan"_s);
            QCOMPARE(o.motor.dongu(s), DonguSonucu::Tamam);
        } else if (yol.startsWith(u"bozuk kazanan")) {
            KazanansizRet s(*o.istemci, u"kaybolan"_s,
                            UzakKayit{ns, u"kaybolan"_s, QJsonObject{}, u"bozuk damga"_s, false, 9});
            QCOMPARE(o.motor.dongu(s), DonguSonucu::Tamam);
        } else if (yol == u"gövde çok büyük") {
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.govdeSiniri = 10; });
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.govdeSiniri = 6 * 1024 * 1024; });
        } else {
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // gönderildi, sonra sunucunun verisi silindi
            o.sunucu.bosalt();
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        }
        QCOMPARE(o.depo.gidenSayisi(), yol.endsWith(u"kapatıldı") ? 1 : 0);   // kapatma kuyruğu silmez (A2-51)
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{2, true}));

        // Yeniden açılıp eşitlenir; öbür cihazın verisi olduğundan bu cihaz dökmez. Sonraki not gönderilir.
        o.saat += 60000;
        o.telefonDoldurur();
        QVERIFY(o.onayla());
        o.notYaz(u"sonraki"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"sonraki"_s));
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{3, true}));
    }

    // K28: her cihazda kapatma isteği sunucudaki kopyaları siler. İşaret istekten önce konur; yalnız kesin rette ve bu
    // istek koyduysa kalkar (yanıt yolda kaybolduysa sunucunun silip silmediği bilinmez).
    void onay_geri_cekilirken_isaret_onceden_konur_data()
    {
        QTest::addColumn<bool>("uygula");
        QTest::addColumn<int>("durum");   // 0: ağ hatası
        QTest::addColumn<bool>("onceden");
        QTest::addColumn<SilinecekNotlar>("beklenen");
        QTest::newRow("yanıt yolda kayboldu") << true << 0 << false << SilinecekNotlar{2, true};
        QTest::newRow("5xx") << true << 502 << false << SilinecekNotlar{2, true};
        QTest::newRow("401") << false << 401 << false << SilinecekNotlar{0, false};
        QTest::newRow("400") << false << 400 << false << SilinecekNotlar{0, false};
        QTest::newRow("401, işaret önceden var") << false << 401 << true << SilinecekNotlar{2, true};
        QTest::newRow("404") << false << 404 << false << SilinecekNotlar{2, true};   // yerelde kapanır, kuyruk silinir
    }
    void onay_geri_cekilirken_isaret_onceden_konur()
    {
        QFETCH(bool, uygula);
        QFETCH(int, durum);
        QFETCH(bool, onceden);
        QFETCH(SilinecekNotlar, beklenen);
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        if (onceden)
            o.depo.durumYaz(D::NOT_KANITSIZ, u"1"_s);
        bool istekte = false;
        OnayHatasi s(*o.istemci, uygula, [&] {
            istekte = o.depo.durum(D::NOT_KANITSIZ).has_value();
            if (durum == 0)
                throw AgHatasi("sınama");
            throw SunucuHatasi(durum, u"sinama"_s, {});
        });
        QCOMPARE(o.motor.onayiGeriAl(s), durum == 401   ? DonguSonucu::KimlikReddedildi
                                         : durum == 404 ? DonguSonucu::Kapandi
                                                        : DonguSonucu::Tekrar);
        QVERIFY(istekte);   // istek sürerken uygulama ölse de işaret diskte
        QCOMPARE(o.durum(D::ONAY), durum == 404 ? u"0"_s : u"1"_s);
        QCOMPARE(o.motor.silinecekNotlar(), beklenen);
    }

    // Kaybolan not yoksa işaret konmaz: bekleyen yalnız konum ya da silme; kapanışta bu cihazda hiç not yok.
    void not_kaybolmazsa_isaret_yok()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.konumYaz(SOZLER, 1);
        o.depo.yerelSil(u"not"_s, u"n2"_s, o.hlc.damga());
        o.motor.onayiYereldeReddet();
        QCOMPARE(o.depo.gidenSayisi(), 2);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));

        Ortam p;
        QVERIFY(p.onayla());
        p.konumYaz(SOZLER, 1);
        QCOMPARE(p.motor.onayiGeriAl(*p.istemci), DonguSonucu::Kapandi);
        p.telefonDoldurur();
        QVERIFY(p.onayla());
        p.notYaz(u"sonra"_s);
        QCOMPARE(p.dongu(), DonguSonucu::Tamam);
        QCOMPARE(p.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
    }

    // Boş sunucuya tam döküm: bütün notlar kuyruğa girdi, işaret aynı işlemde kalkar.
    void dokum_isareti_kaldirir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{1, true}));
        QVERIFY(o.onayla());
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = true; });
        QCOMPARE(o.dongu(), DonguSonucu::AlanDoldu);   // döküldü, henüz gönderilmedi
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{1, false}));
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = false; });
        o.saat += EsitlemeMotoru::GUN_MS;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
    }

    // İşareti bilmeyen sürüm kuyruğu işaretsiz boşaltmış olabilir: imleç yok, kuyrukta olmayan not var. Açılışta bir kez
    // bakılır; sonraki "Şimdi değil"lerde (gönderilmemiş not yokken) yanlış alarm olmaz.
    void eski_surumun_deposunda_isaret_kurulur()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        o.notYaz(u"n1"_s);
        o.depo.gidenTemizle();
        o.motor.notIsaretiniKur();
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{1, true}));

        Ortam p;
        p.motor.notIsaretiniKur();
        QVERIFY(!p.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(p.onayla());
        p.notYaz(u"n1"_s);
        QCOMPARE(p.dongu(), DonguSonucu::Tamam);
        p.motor.onayiYereldeReddet();
        p.motor.notIsaretiniKur();
        QCOMPARE(p.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
    }

    // Eski sürüm "Şimdi değil"den sonra yeniden eşitlemişse imleç vardır; kaybolan not sunucu sırası (seq) hiç
    // gelmemiş olmasından bulunur. Kaybolan yoksa (bekleyen ve geri çekilmiş notlar) işaret konmaz.
    void eski_surumde_kaybolan_not_imlec_varken_bulunur()
    {
        for (const bool kayip : {true, false}) {
            Ortam o;
            QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
            QVERIFY(o.onayla());
            o.telefonDoldurur();
            o.notYaz(u"gonderilen"_s);
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            if (kayip) {
                o.notYaz(u"kaybolan"_s);
                o.depo.gidenTemizle();
            }
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // gönderilenin sırası geri çekilir
            QVERIFY(o.depo.kayit(u"not"_s, u"gonderilen"_s)->seq > 0);
            o.notYaz(u"bekleyen"_s);
            QVERIFY(o.depo.durum(D::IMLEC));
            o.motor.notIsaretiniKur();
            QCOMPARE(o.motor.silinecekNotlar(), kayip ? (SilinecekNotlar{3, true}) : (SilinecekNotlar{1, false}));
        }
    }

    // K28 minor: eski sürüm kapanırken son döngüde not gönderdiyse notun sunucu sırası (seq) daha gelmemiştir. İmleç
    // varken açılış denetimi ilk başarılı çekmeden sonraya kalır; o çekme gönderilen notun sırasını getirir, yanlış
    // alarm olmaz. Gerçekten kaybolan not yine bulunur. Çekmeden önce sorulursa eski kural geçer (fazla sayım).
    void guncellemeden_sonra_son_gonderim_alarm_vermez()
    {
        for (const bool kayip : {false, true}) {
            Ortam o;
            QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
            QVERIFY(o.onayla());
            o.telefonDoldurur();
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            o.notYaz(u"son"_s);
            if (kayip) {
                o.notYaz(u"kaybolan"_s);
                o.depo.gidenDusur(u"not"_s, u"kaybolan"_s);
            }
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // eski sürüm "son"u gönderdi ve kapandı
            QCOMPARE(o.depo.gidenSayisi(), 0);
            o.depo.sirayiSifirla(u"not"_s, u"son"_s);   // eski sürüm gönderimin yanıtındaki sırayı saklamazdı
            QCOMPARE(o.depo.kayit(u"not"_s, u"son"_s)->seq, 0);
            QVERIFY(o.depo.durum(D::IMLEC));
            QVERIFY(!o.depo.durum(D::NOT_ISARETI_KURULDU));

            EsitlemeMotoru yeni{o.depo, o.hlc, o.blob, [&o] { return o.saat; }};
            yeni.notIsaretiniKur();
            QVERIFY(!o.depo.durum(D::NOT_KANITSIZ));
            QVERIFY(!o.depo.durum(D::NOT_ISARETI_KURULDU));
            QCOMPARE(yeni.silinecekNotlar(), (SilinecekNotlar{kayip ? 2 : 1, true}));
            QCOMPARE(yeni.dongu(*o.istemci), DonguSonucu::Tamam);
            QVERIFY(o.depo.kayit(u"not"_s, u"son"_s)->seq > 0);
            QVERIFY(o.depo.durum(D::NOT_ISARETI_KURULDU));
            QCOMPARE(o.depo.durum(D::NOT_KANITSIZ).has_value(), kayip);
            QCOMPARE(yeni.silinecekNotlar(), kayip ? (SilinecekNotlar{2, true}) : (SilinecekNotlar{0, false}));
        }
    }

    // İşaret kayıpla aynı işlemde: yazılamıyorsa kuyruk da boşalmaz, epoch da ilerlemez (sonra yeniden denenir).
    void isaret_yazilamazsa_kuyruk_bosalmaz()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.telefonDoldurur();
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QString imlec = o.durum(D::IMLEC);
        QVERIFY(dosyadaCalistir(o.depo.dosya(), u"CREATE TRIGGER isaret_bozuk BEFORE INSERT ON durum WHEN NEW.anahtar = "
                                                "'esitleme.not_kanitsiz' BEGIN SELECT RAISE(ABORT, 'sinama'); END"_s));
        o.sunucu.bosalt();
        o.dongu();
        QCOMPARE(o.durum(D::EPOCH), u"1"_s);
        QCOMPARE(o.durum(D::IMLEC), imlec);
        o.notYaz(u"n2"_s);
        const int onaylar = o.cagriSayisi(u"onay"_s);
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Tekrar);
        QCOMPARE(o.cagriSayisi(u"onay"_s), onaylar);   // sunucuya gidilmedi: kopyalar duruyor
        QCOMPARE(o.depo.gidenSayisi(), 1);
        QCOMPARE(o.durum(D::ONAY), u"1"_s);
        QVERIFY(dosyadaCalistir(o.depo.dosya(), u"DROP TRIGGER isaret_bozuk"_s));
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{2, true}));
    }

    // Hesap değişince notlar, kuyruk (silme kayıtları dahil) ve işaret birlikte gider; yeni hesaba silme gönderilmez.
    void hesap_degisince_silmeler_ve_isaret_gitmez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"silinen"_s);
        o.notYaz(u"kalan"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.motor.onayiGeriAl(*o.istemci);
        o.depo.yerelSil(u"not"_s, u"silinen"_s, o.hlc.damga());
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{1, true}));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
        QVERIFY(!o.depo.durum(D::NOT_KANITSIZ));
        const int once = o.cagriSayisi(u"gonder"_s);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.cagriSayisi(u"gonder"_s), once);
        // Yeni hesabın ilk notu gönderilince kanıtlıdır (işaret gerçekten kalktı).
        o.notYaz(u"yeni"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.motor.silinecekNotlar(), (SilinecekNotlar{0, false}));
    }

    // İnceleme 6: /v1/inbox epoch vermezse (ya da ≤ 0) epoch bilinmiyor: kapanış ya da onay yenileme yok, Tekrar.
    void inbox_epoch_bilinmiyorsa_tekrar()
    {
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.sunucu.onayKaldir(MASAUSTU);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.inboxEpochYok = true; });
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        QCOMPARE(o.cagriSayisi(u"onay"_s), 1);
        QCOMPARE(o.durum(D::ONAY), u"1"_s);
        QCOMPARE(o.durum(D::EPOCH), u"1"_s);
        QVERIFY(!o.motor.durum().baskaCihazdaKapandi);
        // Kayıtlı epoch yokken de (ilk eşitlemeden önce) bilinmeyen epoch onay yenilemez.
        Ortam p;
        p.depo.durumYaz(D::ONAY, u"1"_s);
        p.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.inboxEpochYok = true; });
        QCOMPARE(p.dongu(), DonguSonucu::Tekrar);
        QCOMPARE(p.cagriSayisi(u"onay"_s), 0);
    }

    // VeriServisi üzerinden: ağ çağrıları veri iş parçacığında (GUI iş parçacığında değil).
    void ag_ana_is_parcaciginda_degil()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* vekil = VeriVekili::ornek();
        QStringList tokenlar;
        vekil->sunucuFabrikasiAyarla([&sunucu, &tokenlar](const QUrl&, const QString& token) {
            tokenlar.append(token);
            return sunucu.istemci(token);
        });
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        QSignalSpy durum(vekil, &VeriVekili::esitlemeDurumuDegisti);
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-1"_s, u"u1"_s);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        vekil->konumYaz(SOZLER, konum(3), 0.1);
        vekil->esitle(u"sinama"_s);
        QTRY_VERIFY_WITH_TIMEOUT(sunucu.kayit(u"kitap"_s, SOZLER).has_value(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
        QVERIFY(!sunucu.cagiranIsParcaciklari().isEmpty());
        for (QThread* t : sunucu.cagiranIsParcaciklari())
            QVERIFY(t != qApp->thread());
        QVERIFY(!tokenlar.isEmpty());
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // Anytype eşitlemesinin haberi (Anytype Aşama 1 Task 7): not, yer imi ve okunan bölüm yazımında, yerelde de Okur
    // sunucusundan gelince de. Anytype'ın kendi yazımı, kaydetmeyen kip ve başka ad alanları haber vermez.
    void anytype_kayitlari_degisince_haber_verir()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& token) { return sunucu.istemci(token); });
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        QSignalSpy haber(vekil, &VeriVekili::anytypeKayitlariDegisti);
        YerImi y;
        y.anahtar = u"y1"_s;
        y.kitap = SOZLER;
        VeriServisi* servis = vekil->servis();
        QMetaObject::invokeMethod(servis, [servis, y] { servis->yerImiYaz(1, y); }, Qt::QueuedConnection);   // IsaretVekili gibi
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 1, 5000);
        const qint64 t = QDateTime::currentMSecsSinceEpoch();
        vekil->bolumOkundu(SOZLER, 3, t);
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 2, 5000);
        vekil->bolumOkundu(SOZLER, 3, t + 1000);   // kısma: hiçbir şey yazılmaz
        vekil->konumYaz(SOZLER, konum(3), 0.1);
        vekil->isaretlerDisaridanYazildi();
        vekil->kaydetmeAyarla(false);
        vekil->bolumOkundu(SOZLER, 5, t);
        QTest::qWait(300);
        QCOMPARE(haber.size(), 2);
        vekil->kaydetmeAyarla(true);

        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-1"_s, u"u1"_s);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        vekil->esitle(u"bos"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
        QTest::qWait(200);
        auto telefon = [&](const QString& ns, const QString& key, const std::optional<QJsonObject>& doc) {
            haber.clear();
            sunucu.telefonYazar(ns, key, doc, Hlc::bicim(QDateTime::currentMSecsSinceEpoch(), 0, u"telefon"_s));
            vekil->esitle(u"sinama"_s);
        };
        telefon(u"okunan_bolum"_s, SOZLER + u":7"_s,
            QJsonObject{{u"bookId"_s, SOZLER}, {u"bolum"_s, 7}, {u"ilk"_s, 1}, {u"son"_s, 2}});
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 1, 5000);
        Isaret i;
        i.kitap = SOZLER;
        i.notMetni = u"telefondan"_s;
        telefon(u"not"_s, u"n1"_s, i.belge());
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 1, 5000);
        telefon(u"not"_s, u"n1"_s, std::nullopt);   // mezar
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 1, 5000);
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // Okuma sinyali (Aşama 3 Görev 6): yerel oturum, tam yüzdesi değişen konum ve Okur sunucusundan uygulanan `okuma_kaydi` ile
    // `kitap` okumaKayitlariDegisti yayar; hiçbiri anytypeKayitlariDegisti yaymaz (kelime dizini yeniden kurulmasın).
    void uzaktan_okuma_kaydi_okuma_sinyali()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& token) { return sunucu.istemci(token); });
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        QSignalSpy okuma(vekil, &VeriVekili::okumaKayitlariDegisti);
        QSignalSpy haber(vekil, &VeriVekili::anytypeKayitlariDegisti);
        const qint64 t = QDateTime::currentMSecsSinceEpoch();
        vekil->oturumYaz(SOZLER, t - 60000, t, 0, 1);
        QTRY_COMPARE_WITH_TIMEOUT(okuma.size(), 1, 5000);
        vekil->konumYaz(SOZLER, konum(3), 0.101);   // 0 → 10
        QTRY_COMPARE_WITH_TIMEOUT(okuma.size(), 2, 5000);
        vekil->konumYaz(SOZLER, konum(4), 0.104);   // aynı yüzde
        vekil->sonOkumaYaz(SOZLER, konum(5), 0.9);
        vekil->kaydetmeAyarla(false, true);
        vekil->oturumYaz(SOZLER, t, t + 60000, 0, 1);
        vekil->konumYaz(SOZLER, konum(6), 0.5);
        QTest::qWait(300);
        QCOMPARE(okuma.size(), 2);
        vekil->kaydetmeAyarla(true);
        vekil->sonOkumaYaz(LEMALAR, konum(1), 0.2);   // kayıtlı konum yok: yedek konum yazılır
        QTRY_COMPARE_WITH_TIMEOUT(okuma.size(), 3, 5000);

        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-1"_s, u"u1"_s);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        vekil->esitle(u"bos"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->esitlemeDurumu().value(u"son"_s).isNull(), 5000);
        QTest::qWait(200);
        haber.clear();
        const auto telefon = [&](const QString& ns, const QString& key, const QJsonObject& doc) {
            okuma.clear();
            sunucu.telefonYazar(ns, key, doc, Hlc::bicim(QDateTime::currentMSecsSinceEpoch() + 1000, 0, u"telefon"_s));
            vekil->esitle(u"sinama"_s);
        };
        telefon(u"okuma_kaydi"_s, SOZLER + u":2026-12-14:telefon"_s,
            QJsonObject{{u"duration"_s, 600000}, {u"startTime"_s, t - 600000}, {u"endTime"_s, t}});
        QTRY_COMPARE_WITH_TIMEOUT(okuma.size(), 1, 5000);
        telefon(u"kitap"_s, SOZLER,
            QJsonObject{{u"readingProgress"_s, 0.6}, {u"locatorJson"_s, konum(7)}, {u"lastReadTime"_s, t + 1000},
                {u"isFavorite"_s, true}, {u"rafta"_s, true}});
        QTRY_COMPARE_WITH_TIMEOUT(okuma.size(), 1, 5000);
        telefon(orman_ns::ORMAN_GUNU, u"2026-12-14"_s, QJsonObject{{u"x"_s, 1}});   // başka ad alanı
        QTest::qWait(500);
        QCOMPARE(okuma.size(), 0);
        QCOMPARE(haber.size(), 0);
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // Anytype yazma kapısının (c) koşulu (A2-28 R1): bu açılışta Okur sunucusunun ilk çekmesi bitti mi. Çekilecek sunucu yoksa
    // (kimlik yok) bitmiş sayılır; yeni kimlikte o sunucudan çekme beklenir; ağ hatası (Tekrar) bitirmez, başarılı döngü bitirir.
    void okur_ilk_cekmesi_bildirilir()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& token) { return sunucu.istemci(token); });
        QSignalSpy cekme(vekil, &VeriVekili::sunucuCekmesiDegisti);
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        QVERIFY(!vekil->sunucuCekmesiBitti());
        vekil->esitle(u"kimliksiz"_s);
        QTRY_VERIFY_WITH_TIMEOUT(vekil->sunucuCekmesiBitti(), 5000);
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-1"_s, u"u1"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->sunucuCekmesiBitti(), 5000);
        vekil->onayVer();
        QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
        sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = true; });
        vekil->esitle(u"agsiz"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->esitlemeDurumu().value(u"calisiyor"_s).toBool(), 5000);
        QTest::qWait(300);
        QVERIFY(!vekil->sunucuCekmesiBitti());
        // Düzeltme 1 (I1): ağ hatasıyla biten ilk çekme "ulaşılamıyor" (2) olarak bildirilir: Anytype ipucu bunu söyler.
        QTRY_COMPARE_WITH_TIMEOUT(vekil->sunucuCekmesi(), 2, 5000);
        QCOMPARE(cekme.last().at(0).toInt(), 2);
        sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = false; });
        vekil->esitle(u"ag"_s);
        QTRY_VERIFY_WITH_TIMEOUT(vekil->sunucuCekmesiBitti(), 5000);
        QVERIFY(sunucu.cagrilar().contains(u"tok-1:cek"_s));
        QCOMPARE(cekme.last().at(0).toInt(), 1);
        // Bittikten sonraki bir ağ hatası kapıyı yeniden kapatmaz (bu açılışın ilk çekmesi bitti).
        sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.agYok = true; });
        vekil->esitle(u"agsiz-2"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!vekil->esitlemeDurumu().value(u"calisiyor"_s).toBool(), 5000);
        QTest::qWait(300);
        QCOMPARE(vekil->sunucuCekmesi(), 1);
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // İnceleme 4: geçerli token'a 401 ve Çıkış (kimlikSil) yerel onayı "0" yapar; imleç, giden ve hesap kalır.
    void kimlik_reddi_ve_cikis_onayi_kapatir()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& token) { return sunucu.istemci(token); });
        auto oku = [&dizin](const QString& anahtar) {
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            return depo.ac() ? depo.durum(anahtar) : std::nullopt;
        };
        for (const bool cikis : {false, true}) {
            vekil->baslat(dizin.path());
            QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
            sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.clear(); });
            vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, u"u1"_s);
            vekil->onayVer();
            vekil->konumYaz(SOZLER, konum(3), 0.1);
            vekil->esitle(u"ilk"_s);
            QTRY_VERIFY_WITH_TIMEOUT(sunucu.kayit(u"kitap"_s, SOZLER).has_value(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(vekil->esitlemeDurumu().value(u"bekleyen"_s).toInt() == 0, 5000);
            vekil->konumYaz(SOZLER, konum(4), 0.2);
            QSignalSpy red(vekil, &VeriVekili::kimlikReddedildi);
            if (cikis) {
                vekil->kimlikSil();
            } else {
                sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar = {u"tok"_s}; });
                vekil->esitle(u"red"_s);
                QTRY_COMPARE_WITH_TIMEOUT(red.size(), 1, 5000);
            }
            QTRY_VERIFY_WITH_TIMEOUT(!vekil->esitlemeDurumu().value(u"acik"_s).toBool(), 5000);
            vekil->durdur();
            QCOMPARE(oku(u"esitleme.onay"_s), std::optional<QString>(u"0"_s));
            QVERIFY(oku(u"esitleme.imlec"_s));
            QCOMPARE(oku(u"esitleme.hesap"_s), std::optional<QString>(u"u1"_s));
            Depo depo(dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            QCOMPARE(depo.gidenSayisi(), 1);
        }
        vekil->sunucuFabrikasiAyarla({});
    }

    // 401 yalnız reddedilen token hâlâ geçerliyse kimliği unutturur: arada yeniden bağlanıldıysa yeni kimlik kalır.
    void kimlik_reddi_yalniz_ayni_kimlikte()
    {
        QTemporaryDir dizin;
        SahteEsitlemeSunucusu sunucu([] { return QDateTime::currentMSecsSinceEpoch(); });
        sunucu.onayVer(u"tok-eski"_s);
        sunucu.onayVer(u"tok-yeni"_s);
        VeriVekili* vekil = VeriVekili::ornek();
        vekil->sunucuFabrikasiAyarla([&sunucu](const QUrl&, const QString& token) { return sunucu.istemci(token); });
        vekil->baslat(dizin.path());
        QTRY_VERIFY_WITH_TIMEOUT(vekil->hazir(), 5000);
        QSignalSpy red(vekil, &VeriVekili::kimlikReddedildi);
        // Reddedilen token hâlâ geçerli: kimlik unutulur, sinyal gelir.
        sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar = {u"tok-eski"_s}; });
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-eski"_s, u"u1"_s);
        vekil->onayVer();   // 401 (yerel onay yazıldı, kalır)
        QTRY_COMPARE_WITH_TIMEOUT(red.size(), 1, 5000);
        vekil->esitle(u"kimliksiz"_s);
        QTest::qWait(100);
        QVERIFY(!sunucu.cagrilar().contains(u"tok-eski:cek"_s));   // kimlik unutuldu: ağa çıkılmaz
        // Eski token'la döngü kuyruktayken GUI yeniden bağlanır: eski döngünün 401'i yeni kimliği unutturmaz.
        red.clear();
        sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.yetkisizTokenlar.clear(); });
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-eski"_s, u"u1"_s);
        vekil->onayVer();   // 401 yerel onayı kapattı; okur yeniden onaylar
        sunucu.sonrakiHata(u"cek"_s, SunucuHatasi(401, u"unknown_user"_s, u""_s));   // eski token'ın döngüsü reddedilir
        vekil->esitle(u"a"_s);
        vekil->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok-yeni"_s, u"u1"_s);
        vekil->onayVer();   // Bağlan akışı yeniden bağlanınca onayı yeniden ister (401 yerel onayı kapatır)
        vekil->esitle(u"birlesir"_s);   // "a" henüz başlamadı: onunla birleşir (kuyrukta tek istek)
        QTRY_VERIFY_WITH_TIMEOUT(sunucu.cagrilar().contains(u"tok-eski:cek"_s), 5000);
        vekil->esitle(u"c"_s);
        QTRY_VERIFY_WITH_TIMEOUT(sunucu.cagrilar().contains(u"tok-yeni:cek"_s), 5000);
        QCOMPARE(sunucu.cagrilar().count(u"tok-eski:cek"_s), 1);
        QTest::qWait(100);
        QCOMPARE(red.size(), 0);
        vekil->durdur();
        vekil->sunucuFabrikasiAyarla({});
    }

    // ---- orman_gunu VEYA kuralı (masaüstü Orman Task 11; Android OkumaAdAlanlari.ormanGunu) ----

    // Yerel true, uzak false (daha yeni HLC) ya da silme: yerel kalır, taze HLC'yle yeniden gönderilir (GERI_GONDER);
    // yerel değişmediği için uygulandı bildirilmez. Gönderilmemiş yerel true da (uzaktan eski HLC'de) kalır.
    void veya_yerel_true_uzak_false()
    {
        const QString ns = orman_ns::ORMAN_GUNU;
        const QString gun = u"2026-12-01"_s;
        const QJsonObject tamam{{u"completed"_s, true}, {u"recordedAt"_s, BASLANGIC}};
        Ortam o;
        QVERIFY(o.onayla());
        o.depo.yerelYaz(ns, gun, tamam, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, ns, gun), tamam);

        for (const bool silme : {false, true}) {
            o.saat += 1000;
            o.sunucu.telefonYazar(ns, gun,
                                  silme ? std::nullopt
                                        : std::optional<QJsonObject>(QJsonObject{{u"completed"_s, false},
                                                                                 {u"recordedAt"_s, o.saat}}),
                                  telefonHlc(o.saat));
            o.saat += 1000;
            o.uygulananlar.clear();
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            const Kayit yerel = *o.depo.kayit(ns, gun);
            QVERIFY(!yerel.silindi);
            QCOMPARE(*yerel.doc, tamam);
            QVERIFY(yerel.hlc > telefonHlc(o.saat - 1000));   // taze damga, uzak kazananı geçer
            QCOMPARE(sunucuBelgesi(o, ns, gun), tamam);           // aynı döngüde geri gönderildi
            QVERIFY(!o.sunucu.kayit(ns, gun)->silindi);
            QCOMPARE(o.sunucu.kayit(ns, gun)->hlc, yerel.hlc);
            QCOMPARE(o.depo.gidenSayisi(), 0);
            QVERIFY(!o.uygulananlar.contains(std::pair{ns, gun}));
        }

        // Bekleyen (henüz gönderilmemiş) yerel true, uzaktaki daha yeni false: son-yazan-kazanır olsaydı false olurdu.
        const QString gun2 = u"2026-12-02"_s;
        o.depo.yerelYaz(ns, gun2, tamam, o.hlc.damga());
        o.saat += 1000;
        o.sunucu.telefonYazar(ns, gun2, QJsonObject{{u"completed"_s, false}, {u"recordedAt"_s, o.saat}},
                              telefonHlc(o.saat));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(*o.depo.kayit(ns, gun2)->doc, tamam);
        QCOMPARE(sunucuBelgesi(o, ns, gun2), tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Yerel false (bekleyen, uzaktakinden yeni HLC), uzak true: true olur (uzak belge, recordedAt dahil), bekleyen
    // false gönderilmez; telefonun true'su sunucuda kalır. İkisi de false ya da yerel yok: olağan uygulama.
    void veya_yerel_false_uzak_true()
    {
        const QString ns = orman_ns::ORMAN_GUNU;
        const QString gun = u"2026-12-01"_s;
        Ortam o;
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QJsonObject telefon{{u"completed"_s, true}, {u"recordedAt"_s, BASLANGIC - 5000}};
        o.sunucu.telefonYazar(ns, gun, telefon, telefonHlc(BASLANGIC - 5000));
        o.depo.yerelYaz(ns, gun, QJsonObject{{u"completed"_s, false}, {u"recordedAt"_s, BASLANGIC}}, o.hlc.damga());
        o.uygulananlar.clear();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const Kayit yerel = *o.depo.kayit(ns, gun);
        QCOMPARE(*yerel.doc, telefon);
        QCOMPARE(yerel.hlc, telefonHlc(BASLANGIC - 5000));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(sunucuBelgesi(o, ns, gun), telefon);
        QCOMPARE(o.sunucu.kayit(ns, gun)->hlc, telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.uygulananlar.contains(std::pair{ns, gun}));

        // Yerel yok, uzak false: yazılır. Yerel false, uzak daha yeni false: olağan (uzak).
        const QString gun2 = u"2026-12-02"_s;
        o.saat += 1000;
        const QJsonObject kuru{{u"completed"_s, false}, {u"recordedAt"_s, o.saat}};
        o.sunucu.telefonYazar(ns, gun2, kuru, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(*o.depo.kayit(ns, gun2)->doc, kuru);
        QVERIFY(!ormanGunleriOku(o.depo).value(QDate(2026, 12, 2), true));
    }

    // ---- Başlangıç günü (ağaç sıfırlama İ1/İ2) ----

    // Eski sürümlü telefon yeşil günü taze damgayla geri gönderir: burada yok sayılır, silme de yeniden gönderilmez
    // (karşılıklı gönderme döngüsü olmaz). Sunucunun ve telefonun silmesi uygulanır. B ve sonrasında VEYA kuralı sürer.
    void baslangictan_onceki_gun_donmez()
    {
        const QString ns = orman_ns::ORMAN_GUNU;
        const QString gun = u"2026-12-01"_s, kuru = u"2026-12-02"_s, bGunu = u"2026-12-03"_s;
        const QJsonObject tamam{{u"completed"_s, true}, {u"recordedAt"_s, BASLANGIC}};
        Ortam o;
        QVERIFY(o.onayla());
        for (const QString& g : {gun, bGunu})
            o.depo.yerelYaz(ns, g, tamam, o.hlc.damga());
        o.depo.yerelYaz(ns, kuru, {{u"completed"_s, false}}, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        QVERIFY(o.depo.islem([&] { ormanBaslangiciUygula(o.depo, o.hlc, QDate(2026, 12, 3)); }));
        QCOMPARE(o.depo.gidenSayisi(), 2);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(ns, gun)->silindi && o.sunucu.kayit(ns, kuru)->silindi);
        QCOMPARE(o.depo.gidenSayisi(), 0);

        const qsizetype gonderilen = o.sunucu.gonderilenler().size();
        for (int tur = 0; tur < 3; ++tur) {
            o.saat += 1000;
            for (const QString& g : {gun, kuru})
                o.sunucu.telefonYazar(ns, g, tamam, telefonHlc(o.saat));
            o.uygulananlar.clear();
            o.saat += 1000;
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QVERIFY(o.depo.kayit(ns, gun)->silindi && o.depo.kayit(ns, kuru)->silindi);
            QCOMPARE(o.depo.gidenSayisi(), 0);
            QVERIFY(o.uygulananlar.isEmpty());
        }
        QCOMPARE(o.sunucu.gonderilenler().size(), gonderilen);
        QVERIFY(o.durum(D::DUSEN).isEmpty());

        // Başlangıçtan önceki günün silmesi: yerel yeşil kalmışsa da uygulanır, geri gönderilmez.
        const QString kalan = u"2026-11-30"_s;
        o.depo.yerelYaz(ns, kalan, tamam, o.hlc.damga());
        o.saat += 1000;
        o.sunucu.telefonYazar(ns, kalan, std::nullopt, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, kalan)->silindi);
        QVERIFY(o.sunucu.kayit(ns, kalan)->silindi);
        QCOMPARE(o.sunucu.gonderilenler().size(), gonderilen);

        // B günü: eski kural (yerel yeşil silinmez, geri gönderilir).
        o.saat += 1000;
        o.sunucu.telefonYazar(ns, bGunu, std::nullopt, telefonHlc(o.saat));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(*o.depo.kayit(ns, bGunu)->doc, tamam);
        QCOMPARE(sunucuBelgesi(o, ns, bGunu), tamam);
    }

    // Silme yoldayken telefon günü daha yeni damgayla yazmış: sunucu silmeyi reddeder. Kazanan uygulanmaz, silme her döngüde
    // yeniden denenmez. Hiç görülmemiş eski gün de (yeni kurulum) yazılmaz.
    void baslangictan_onceki_gun_ret_kazanani()
    {
        const QString ns = orman_ns::ORMAN_GUNU;
        const QString gun = u"2026-12-01"_s;
        const QJsonObject tamam{{u"completed"_s, true}};
        Ortam o;
        QVERIFY(o.onayla());
        o.depo.yerelYaz(ns, gun, tamam, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        QVERIFY(o.depo.islem([&] { ormanBaslangiciUygula(o.depo, o.hlc, QDate(2026, 12, 3)); }));
        bool yazildi = false;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (std::exchange(yazildi, true))
                    return;
                o.sunucu.telefonYazar(ns, gun, tamam, telefonHlc(o.saat + 500));
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(yazildi);
        QVERIFY(o.depo.kayit(ns, gun)->silindi);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        o.sunucu.telefonYazar(ns, u"2026-11-29"_s, tamam, telefonHlc(o.saat + 600));
        o.saat += 1000;
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(ns, gun)->silindi);
        QVERIFY(!o.depo.kayit(ns, u"2026-11-29"_s));
        QCOMPARE(o.cagriSayisi(u"gonder"_s), 2);
        QVERIFY(o.durum(D::DUSEN).isEmpty());
    }

    // Başlangıç günü ve liste onayı hesabındır: hesap değişince gider. Yarım kalmış değişimin kasasından aynı hesaba dönen
    // eski gün de yazılmaz.
    void baslangic_hesapla_gider()
    {
        const QString ns = orman_ns::ORMAN_GUNU;
        const QJsonObject tamam{{u"completed"_s, true}};
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        o.depo.yerelYaz(ns, u"2026-12-01"_s, tamam, o.hlc.damga());
        o.depo.yerelYaz(ns, u"2026-12-04"_s, tamam, o.hlc.damga());
        o.motor.degisimeHazirla(u"u2"_s);   // kasada; değişim olmadı
        for (const QString& g : {u"2026-12-01"_s, u"2026-12-04"_s})
            o.depo.uzaktanUygula({ns, g, std::nullopt, QString(), true, 0});
        QVERIFY(o.depo.islem([&] { ormanBaslangiciUygula(o.depo, o.hlc, QDate(2026, 12, 3)); }));
        o.depo.durumYaz(plan_durum::LISTE_ONAYI, QString::number(o.saat));
        o.motor.saklananlariGeriKoy();
        QCOMPARE(ormanGunleriOku(o.depo), (QHash<QDate, bool>{{QDate(2026, 12, 4), true}}));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(!o.depo.durum(plan_durum::ORMAN_BASLANGICI));
        QVERIFY(!o.depo.durum(plan_durum::LISTE_ONAYI));
    }

    // Yeniden denetim k-1: okunamayan kitap kopyasını silme izni. Önceki oturumun çekmesi, yarıda kalan çekme ve yeni
    // epoch'u yalnız gören döngü sayılmaz; gönderim başarısız olsa da biten çekme sayılır. Kapanış düşürür.
    void oturumda_biten_cekme()
    {
        Ortam o;
        const auto bitti = [&] { return o.motor.durum().cekmeBitti; };
        QVERIFY(o.onayla());
        {
            EsitlemeMotoru onceki{o.depo, o.hlc, o.blob, [&] { return o.saat; }};
            QCOMPARE(onceki.dongu(*o.istemci), DonguSonucu::Tamam);
            QVERIFY(onceki.durum().cekmeBitti);
        }
        QVERIFY(o.motor.ilkCekmeBitti());
        QVERIFY(!bitti());

        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, QJsonObject{{u"m"_s, 1}}, telefonHlc(BASLANGIC - 10));
        o.sunucu.telefonYazar(u"not"_s, u"n2"_s, QJsonObject{{u"m"_s, 2}}, telefonHlc(BASLANGIC - 9));
        int cekme = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            a.cekIcinde = [&] {
                if (++cekme == 2)
                    throw AgHatasi("ağ koptu");
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        QVERIFY(!bitti());
        o.notYaz(u"n3"_s);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = true; });
        QCOMPARE(o.dongu(), DonguSonucu::AlanDoldu);
        QVERIFY(bitti());
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.kotaDolu = false; });

        o.sunucu.bosalt();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!bitti());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(bitti());

        o.telefon->onay(false);   // öbür cihazda kapatıldı
        QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
        QVERIFY(!bitti());
        QVERIFY(o.onayla());
        QVERIFY(!bitti());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(bitti());
        o.motor.yerelOnayiKapat();
        QVERIFY(!bitti());
        QVERIFY(o.onayla());
        QVERIFY(!bitti());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.motor.hesabaBaglanildi(u"u1"_s);   // hesap ilk kez yazılır: veri silinmez
        QVERIFY(bitti());
        // Hesap değişince düşer; her hesap (dönülen de) kendi çekmesini bekler.
        for (const QString& hesap : {u"u2"_s, u"u1"_s}) {
            QVERIFY(o.motor.hesabaBaglanildi(hesap));
            QVERIFY(!bitti());
            QVERIFY(o.onayla());
            QVERIFY(!bitti());
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QVERIFY(bitti());
        }
    }

    // İlk tam çekme işareti: ilk çekme `more` bitene dek tamamlanınca yazılır; imleçle birlikte (yerel ret, kapanış,
    // epoch değişimi) ve yerel onay kapanınca (Çıkış/401) silinir; sonraki tam çekmede yeniden yazılır.
    void ilk_cekme_isareti()
    {
        Ortam o;
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.sayfaSiniri = 1; });
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, QJsonObject{{u"m"_s, 1}}, telefonHlc(BASLANGIC - 10));
        o.sunucu.telefonYazar(u"not"_s, u"n2"_s, QJsonObject{{u"m"_s, 2}}, telefonHlc(BASLANGIC - 9));
        QVERIFY(!o.motor.ilkCekmeBitti());
        QVERIFY(o.onayla());
        QVERIFY(!o.motor.ilkCekmeBitti());
        bool ikinciSayfada = false;
        int cekme = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.cekIcinde = [&] {
                if (++cekme == 2)
                    ikinciSayfada = !o.motor.ilkCekmeBitti();   // ilk sayfa uygulandı, çekme sürüyor
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(ikinciSayfada);
        QVERIFY(o.motor.ilkCekmeBitti());
        QCOMPARE(o.durum(D::ILK_CEKME), u"1"_s);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });

        o.motor.yerelOnayiKapat();   // Çıkış / 401
        QVERIFY(!o.motor.ilkCekmeBitti());
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // imleçten çekme: yine tam çekme
        QVERIFY(o.motor.ilkCekmeBitti());

        o.sunucu.bosalt();   // epoch değişti: imleç silinir, döngü biter
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(!o.motor.ilkCekmeBitti());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.motor.ilkCekmeBitti());

        o.motor.onayiYereldeReddet();
        QVERIFY(!o.motor.ilkCekmeBitti());
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.motor.ilkCekmeBitti());
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        QVERIFY(!o.motor.ilkCekmeBitti());
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.motor.ilkCekmeBitti());
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s) == false);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));   // başka hesap: esitleme.* silinir
        QVERIFY(!o.motor.ilkCekmeBitti());
    }

    // ---- A2-48: hesap değişince sunucuda olduğu bilinmeyen kayıtlar sahibine bağlı saklanır ----

    // Eşitlemesi kapalı A'nın bütün kayıtları (vurgu, not, sözcük, bakış, kitap) A→B→A'dan eksiksiz döner; B onları görmez ve
    // B'nin sunucusuna gitmezler. A sonra eşitlemeyi açınca kendi sunucusuna giderler.
    void esitlemesiz_hesabin_kayitlari_doner_data()
    {
        QTest::addColumn<QString>("hal");
        for (const char* h : {"hic", "reddedilmis", "reddedilmis-yalniz-kelime", "geri-alinmis"}) QTest::newRow(h) << QString::fromLatin1(h);
    }
    void esitlemesiz_hesabin_kayitlari_doner()
    {
        QFETCH(QString, hal);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        const bool geriAlinmis = hal == u"geri-alinmis"_s;
        if (geriAlinmis) QVERIFY(o.onayla());
        if (hal != u"reddedilmis-yalniz-kelime"_s) {
            o.notYaz(u"n1"_s);
            o.notYaz(u"y1"_s, u"yer_imi"_s);
            o.konumYaz(SOZLER, 7);
        }
        o.kelimeYaz();
        if (geriAlinmis) {
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // gönderdikleri geri çekildi: sıraları var
            QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        } else if (hal != u"hic"_s) {
            const int giden = o.depo.gidenSayisi();
            o.motor.onayiYereldeReddet();
            QCOMPARE(o.depo.gidenSayisi(), giden);
        }
        const QStringList once = o.hepsi();
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.depo.butunKayitlar().isEmpty());
        QCOMPARE(o.depo.gidenSayisi(), 0);
        SahteEsitlemeSunucusu bSunucu{[&] { return o.saat; }};
        const auto b = bSunucu.istemci(MASAUSTU);
        QCOMPARE(o.motor.onayVer(*b), DonguSonucu::Tamam);
        o.notYaz(u"b1"_s);
        QCOMPARE(o.motor.dongu(*b), DonguSonucu::Tamam);
        QCOMPARE(bSunucu.kayitlar().size(), 1);

        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.hepsi(), once);
        QVERIFY(!o.depo.durum(D::ONAY));   // eşitleme kendiliğinden açılmaz
        // Eşitleme kapalıyken (dönüşte sorulmamış ya da "Şimdi değil" denmiş) sonraki gidiş dönüşlerde de eksilmez.
        for (const bool reddet : {false, true}) {
            if (reddet) o.motor.onayiYereldeReddet();
            QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
            QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
            QCOMPARE(o.hepsi(), once);
        }
        SahteEsitlemeSunucusu aSunucu{[&] { return o.saat; }};
        const auto a = aSunucu.istemci(MASAUSTU);
        QCOMPARE(o.motor.onayVer(*a), DonguSonucu::Tamam);
        QCOMPARE(o.motor.dongu(*a), DonguSonucu::Tamam);
        QCOMPARE(aSunucu.kayitlar().size(), once.size());
        QCOMPARE(o.depo.butunKayitlar().size(), once.size());
        QVERIFY(!aSunucu.kayit(u"not"_s, u"b1"_s));
    }

    // Çevrimdışıyken değişen kayıtlar: dönüşte sunucudaki daha yeni sürüm kazanır, eskisi kazanmaz; silinen dirilmez, telefonda
    // silinen de; ama burada gönderilmemiş metin düzeltmesi olan not telefonda silinse de kalır (karar P34). Yalnız sunucudaki kayıtlar çekmeyle gelir. İkinci gidiş dönüş de aynıdır.
    void donen_hesapta_yeni_olan_kazanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const QString& n : {u"yerelYeni"_s, u"telefonYeni"_s, u"silinen"_s, u"telefondaSilinen"_s, u"duzenlenipSilinen"_s, u"gonderilmis"_s}) o.notYaz(n);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        const auto duzenle = [&](const QString& n) {
            o.depo.yerelYaz(u"not"_s, n, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"yerel"_s}}, o.hlc.damga());
        };
        duzenle(u"yerelYeni"_s);
        duzenle(u"telefonYeni"_s);
        duzenle(u"duzenlenipSilinen"_s);
        o.depo.yerelSil(u"not"_s, u"silinen"_s, o.hlc.damga());
        o.notYaz(u"yeni"_s);
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"telefonYeni"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"telefon"_s}}, telefonHlc(o.saat));
        o.sunucu.telefonYazar(u"not"_s, u"telefondaSilinen"_s, std::nullopt, telefonHlc(o.saat));
        o.sunucu.telefonYazar(u"not"_s, u"duzenlenipSilinen"_s, std::nullopt, telefonHlc(o.saat));
        for (int tur = 0; tur < 2; ++tur) {
            QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
            QVERIFY(o.depo.butunKayitlar().isEmpty());
            QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        }
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto metin = [&](const QString& n) {
            const auto k = o.depo.kayit(u"not"_s, n);
            return !k ? u"<yok>"_s : k->silindi ? u"<silindi>"_s : k->doc->value(u"note"_s).toString();
        };
        QCOMPARE(metin(u"yerelYeni"_s), u"yerel"_s);
        QCOMPARE(metin(u"telefonYeni"_s), u"telefon"_s);
        QCOMPARE(metin(u"silinen"_s), u"<silindi>"_s);
        QCOMPARE(metin(u"telefondaSilinen"_s), u"<silindi>"_s);
        QCOMPARE(metin(u"duzenlenipSilinen"_s), u"yerel"_s);
        QCOMPARE(metin(u"gonderilmis"_s), u"gonderilmis"_s);
        QCOMPARE(metin(u"yeni"_s), u"yeni"_s);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"yerelYeni"_s).value(u"note"_s).toString(), u"yerel"_s);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"silinen"_s)->silindi);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"yeni"_s));
    }

    // D1: A→B→A→B→A. İlk dönüşten sonra eşitlenen kayıtların sunucuda olduğu bilinir: ikinci gidişte "bekleyen düzenleme"
    // sayılmazlar, arada telefonda silinen yazılı not dirilmez, telefonda değişen favori geri dönmez.
    void ikinci_donuste_telefondaki_degisiklik_kalir_data()
    {
        QTest::addColumn<QString>("hal");
        // cevrimdisi: ilk gidişte gönderilmemiş not var. reddetmis: A önce "Şimdi değil" demiş, sonra açmış. dusen: sunucu bir
        // kaydı almamış. eskiDepo: aynısı, işaretleri hiç yazılmamış depoda. Son üçünde sonuç ilk gidiş dönüşte de aynıdır.
        for (const char* h : {"cevrimdisi", "reddetmis", "dusen", "eskiDepo"}) QTest::newRow(h) << QString::fromLatin1(h);
    }
    void ikinci_donuste_telefondaki_degisiklik_kalir()
    {
        QFETCH(QString, hal);
        Ortam o;
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.sayfaSiniri = 1; });
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        const QString kelime = sozcukAnahtari(u"t1"_s, {});
        o.notYaz(u"temiz"_s);
        o.notYaz(u"temiz2"_s);
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        if (hal == u"cevrimdisi"_s) {
            o.notYaz(u"cevrimdisi"_s);
            QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
            QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
            QVERIFY(o.depo.kayit(u"not"_s, u"cevrimdisi"_s));
            QVERIFY(o.onayla());
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // tek döngü: gönderildi, henüz geri çekilmedi
            QVERIFY(o.sunucu.kayit(u"not"_s, u"cevrimdisi"_s));
        } else if (hal == u"reddetmis"_s) {
            o.motor.onayiYereldeReddet();
            QVERIFY(o.onayla());
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        } else {
            if (hal == u"eskiDepo"_s) o.depo.durumSil(D::KAYIT_KANITSIZ);
            o.notYaz(u"reddedilen"_s);
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) {
                a.reddet = [](const GidenDegisiklik& g) {
                    return g.key == u"reddedilen" ? std::optional<QString>(u"bad_doc"_s) : std::nullopt;
                };
            });
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        }
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.saat += 1000;
        QStringList silinenler{u"temiz"_s};
        if (hal == u"cevrimdisi"_s) silinenler << u"cevrimdisi"_s;
        for (const QString& n : silinenler) o.sunucu.telefonYazar(u"not"_s, n, std::nullopt, telefonHlc(o.saat));
        QJsonObject favorili = sunucuBelgesi(o, sozluk_ns::SOZCUK, kelime);
        QCOMPARE(favorili.value(u"favori"_s), QJsonValue(false));
        favorili.insert(u"favori"_s, true);
        favorili.insert(u"favoriTarih"_s, o.saat);
        o.sunucu.telefonYazar(sozluk_ns::SOZCUK, kelime, favorili, telefonHlc(o.saat));
        o.saat += 1000;
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QStringList geriAlinan;
        for (const QString& n : silinenler) {
            if (!o.sunucu.kayit(u"not"_s, n)->silindi) geriAlinan << n + u" sunucuda dirildi"_s;
            if (const auto k = o.depo.kayit(u"not"_s, n); k && !k->silindi) geriAlinan << n + u" burada dirildi"_s;
        }
        if (!sunucuBelgesi(o, sozluk_ns::SOZCUK, kelime).value(u"favori"_s).toBool()) geriAlinan << u"favori sunucuda geri döndü"_s;
        if (!o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc->value(u"favori"_s).toBool()) geriAlinan << u"favori burada geri döndü"_s;
        QVERIFY2(geriAlinan.isEmpty(), qPrintable(geriAlinan.join(u", "_s)));
        QCOMPARE(o.depo.kayit(u"not"_s, u"temiz2"_s)->doc->value(u"note"_s).toString(), u"temiz2"_s);
        // Sunucunun almadığı not yine saklanmıştır.
        if (hal == u"dusen"_s || hal == u"eskiDepo"_s) {
            const auto k = o.depo.kayit(u"not"_s, u"reddedilen"_s);
            QVERIFY(k && k->doc);
        }
    }

    // Dönen A'nın ilk çekmesi yarıda kalır (ağ) ve hesap yine değişir: çekilen, çekilmeyen ve gönderilmemiş kayıtların hepsi döner.
    void yarim_kalan_ilk_cekmede_hepsi_doner()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const QString& n : {u"n1"_s, u"n2"_s, u"n3"_s}) o.notYaz(n);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.motor.onayiYereldeReddet();
        o.saat += 1000;
        o.notYaz(u"gonderilmemis"_s);
        o.kelimeYaz();
        const qsizetype sayi = o.hepsi().size();
        for (int tur = 0; tur < 2; ++tur) {
            QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
            QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
            QCOMPARE(o.hepsi().size(), sayi);
            QVERIFY(o.onayla());
            int sayfa = 0;
            o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
                a.sayfaSiniri = 1;
                a.cekIcinde = [&] { if (++sayfa == 2) throw AgHatasi("sınama"); };
            });
            QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
            QVERIFY(!o.depo.durum(D::IMLEC));
            QCOMPARE(sayfa, 2);
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });
        }
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.hepsi().size(), sayi);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.sunucu.kayitlar().size(), sayi);
        QCOMPARE(o.depo.butunKayitlar().size(), sayi);
    }

    // Sunucunun verisi silinip öbür cihaz önce yazdıysa bu cihaz dökmez: baştan çekmede görülmeyen kayıt, eskiden sunucudan
    // gelmiş (sırası var) olsa da bilinmeyendir ve dönüşte geri gelir.
    void bastan_cekmede_gorulmeyen_kayit_saklanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s)->seq > 0);
        o.sunucu.bosalt();
        o.telefonDoldurur();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // epoch değişti
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // baştan çekildi
        QVERIFY(o.depo.durum(D::IMLEC));
        QVERIFY(!o.sunucu.kayit(u"not"_s, u"n1"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s));
        QVERIFY(o.depo.kayit(sozluk_ns::SOZCUK, sozcukAnahtari(u"t1"_s, {})));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
    }

    // İmleç dururken de sunucudaki kopyaların kaybolmuş olabileceği hâller. Kapatma isteğinin yanıtı gelmediyse kayıt kendi
    // kanıtıyla saklanır (A2A-42; baştan çekmenin kararını bekler); eski deponun işareti varken temiz görünen kayıtlar da
    // bilinmeyendir (dönüşte kuyruğa girer). Sunucunun kesin reddinde işaret önceki hâline döner. Kayıt her hâlde döner.
    void kanitsiz_isareti_varken_hepsi_saklanir_data()
    {
        QTest::addColumn<int>("durum");   // kapatma isteğinin yanıtı; 0: ağ hatası, -1: istek yok
        QTest::addColumn<QString>("onceki");   // istekten önceki KAYIT_KANITSIZ ("-": yok, NOT_KANITSIZ var)
        QTest::addColumn<bool>("dusen");       // sonra sunucu bir kaydı almaz
        QTest::addColumn<bool>("bilinmeyen");
        QTest::newRow("yanıt yok") << 0 << u"0"_s << false << false;
        QTest::newRow("yanıt yok, sonra düşen kayıt") << 0 << u"0"_s << true << false;
        QTest::newRow("ret") << 400 << u"0"_s << false << false;
        QTest::newRow("ret, işaret önceden var") << 400 << u"1"_s << false << true;
        QTest::newRow("eski deponun not işareti") << -1 << u"-"_s << false << true;
        QTest::newRow("eski deponun not işareti, sonra düşen kayıt") << -1 << u"-"_s << true << true;
    }
    void kanitsiz_isareti_varken_hepsi_saklanir()
    {
        QFETCH(int, durum);
        QFETCH(QString, onceki);
        QFETCH(bool, dusen);
        QFETCH(bool, bilinmeyen);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        if (onceki == u"-"_s) {
            o.depo.durumSil(D::KAYIT_KANITSIZ);
            o.depo.durumYaz(D::NOT_KANITSIZ, u"1"_s);
        } else {
            o.depo.durumYaz(D::KAYIT_KANITSIZ, onceki);
        }
        if (durum >= 0) {
            OnayHatasi s(*o.istemci, false, [&] {
                if (durum == 0)
                    throw AgHatasi("sınama");
                throw SunucuHatasi(durum, u"sinama"_s, {});
            });
            QCOMPARE(o.motor.onayiGeriAl(s), DonguSonucu::Tekrar);
        }
        if (dusen) {
            o.notYaz(u"dusen"_s);
            KazanansizRet s(*o.istemci, u"dusen"_s);
            QCOMPARE(o.motor.dongu(s), DonguSonucu::Tamam);
            QCOMPARE(o.depo.gidenSayisi(), 0);
        }
        QVERIFY(o.depo.durum(D::IMLEC));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s));
        QCOMPARE(o.depo.gidenHlc(u"not"_s, u"n1"_s).has_value(), bilinmeyen);
        QCOMPARE(o.depo.kayit(u"not"_s, u"dusen"_s).has_value(), dusen);
    }

    // Boş sunucuyla başlayan hesapta imleç 0'dır: sonraki çekme de 0'dan sürer ama baştan çekme değildir. Yarıda kalırsa sunucunun
    // kabul ettiği kayıtlar bilinmeyene dönmez, telefonda silinen dirilmez.
    void imlec_sifirken_yarim_cekme_kaniti_silmez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.durum(D::IMLEC), u"0"_s);
        int sayfa = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            a.cekIcinde = [&] { if (++sayfa == 2) throw AgHatasi("sınama"); };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.saat += 1000;
        for (const QString& n : {u"n1"_s, u"n2"_s}) o.sunucu.telefonYazar(u"not"_s, n, std::nullopt, telefonHlc(o.saat));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (const QString& n : {u"n1"_s, u"n2"_s}) QVERIFY2(o.sunucu.kayit(u"not"_s, n)->silindi, qPrintable(n));
    }

    // Geri konurken kuyruğa alınmayan kayıt (sözcüğü olmayan bakış) gönderilmez; imleç dursa da bilinmeyen kalır ve sonraki
    // değişimde yine saklanır.
    void kuyruga_alinmayan_yetim_yine_saklanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.telefonDoldurur();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        Bakis b;
        b.anahtar = u"44444444-4444-4444-8444-444444444444"_s;
        b.sozcuk = sozcukAnahtari(u"t1"_s, {});
        b.kitapId = SOZLER;
        b.tarih = o.saat;
        o.depo.uzaktanUygula({sozluk_ns::BAKIS, b.anahtar, b.belge(), telefonHlc(o.saat), false, 5});
        o.depo.durumYaz(D::KAYIT_KANITSIZ, u"1"_s);
        o.motor.degisimeHazirla(u"u2"_s);
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s), u"DELETE FROM kayit WHERE ns = 'sozcuk_bakis'"_s));
        o.depo.durumSil(D::KAYIT_KANITSIZ);
        o.motor.saklananlariGeriKoy();
        QVERIFY(o.depo.kayit(sozluk_ns::BAKIS, b.anahtar));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.depo.durum(D::IMLEC));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.depo.kayit(sozluk_ns::BAKIS, b.anahtar));
    }

    // Kuyruğu boşalmışken (eski sürümde "her cihazda kapat" silerdi) duran silme de saklanır: sunucuya öbür cihazdan dönen eski hâl diriltmez.
    void kuyruksuz_silme_de_saklanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto sunucuda = o.sunucu.kayitlar();
        o.saat += 1000;
        o.depo.yerelSil(u"not"_s, u"n1"_s, o.hlc.damga());
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        o.depo.gidenTemizle();
        o.depo.durumYaz(D::KAYIT_KANITSIZ, u"1"_s);   // o sürümün kapatması bu işareti koyardı
        for (auto it = sunucuda.cbegin(); it != sunucuda.cend(); ++it)
            o.sunucu.telefonYazar(it.key().first, it.key().second, it->doc, it->hlc);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s)->silindi);
        QVERIFY(!o.depo.kayit(u"not"_s, u"n2"_s)->silindi);
    }

    // Sunucunun almadığı (kuyruktan düşen) kelime sürümü de bilinmeyendir.
    void sunucunun_reddettigi_kelime_saklanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        const QString anahtar = sozcukAnahtari(u"t1"_s, {});
        QJsonObject doc = *o.depo.kayit(sozluk_ns::SOZCUK, anahtar)->doc;
        doc.insert(u"deneme"_s, u"yeni"_s);
        o.depo.yerelYaz(sozluk_ns::SOZCUK, anahtar, doc, o.hlc.damga());
        KazanansizRet ret(*o.istemci, anahtar);
        QCOMPARE(o.motor.dongu(ret), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        const auto k = o.depo.kayit(sozluk_ns::SOZCUK, anahtar);
        QVERIFY(k && k->doc);
        QCOMPARE(k->doc->value(u"deneme"_s).toString(), u"yeni"_s);
    }

    // Sunucu kelime notunun yeni sürümünü almadı, bildirdiği kazanan da okunamadığından uygulanmadı: buradaki sürüm bilinmeyendir.
    void kazanani_uygulanamayan_kelime_notu_saklanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.kelimeYaz();
        const QString anahtar = u"55555555-5555-4555-8555-555555555555"_s;
        SozcukNotu n;
        n.anahtar = anahtar;
        n.sozcuk = sozcukAnahtari(u"t1"_s, {});
        n.metin = u"eski"_s;
        n.olusturma = n.guncelleme = o.saat;
        o.depo.yerelYaz(sozluk_ns::NOT, anahtar, n.belge(), o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(sozluk_ns::NOT, anahtar)->seq > 0);
        o.saat += 1000;
        n.metin = u"yeni"_s;
        o.depo.yerelYaz(sozluk_ns::NOT, anahtar, n.belge(), o.hlc.damga());
        KazanansizRet ret(*o.istemci, anahtar,
                          UzakKayit{sozluk_ns::NOT, anahtar, QJsonObject{{u"sozcuk"_s, u"bozuk"_s}}, telefonHlc(o.saat + 1), false, 99});
        QCOMPARE(o.motor.dongu(ret), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        const auto k = o.depo.kayit(sozluk_ns::NOT, anahtar);
        QVERIFY(k && k->doc);
        QCOMPARE(k->doc->value(u"metin"_s).toString(), u"yeni"_s);
    }

    // Bu sürümden önce kapatılmış eşitleme: kapanış bütün kayıtların işaretini koymamıştı. İmleç yoksa gönderilmiş kayıtlar da
    // bilinmeyendir.
    void eski_surumde_kapatilmis_esitlemede_hepsi_saklanir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QStringList once = o.hepsi();
        o.motor.onayiYereldeReddet();
        o.depo.gidenTemizle();                // eski sürüm "Şimdi değil"de kuyruğu ve imleci silerdi
        o.depo.durumSil(D::IMLEC);
        o.depo.durumSil(D::KAYIT_KANITSIZ);   // işareti bilmiyordu
        QVERIFY(!o.depo.durum(D::NOT_KANITSIZ));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.hepsi(), once);
        QCOMPARE(o.depo.gidenSayisi(), once.size());
    }

    // ---- A2-49: sunucuda olduğu bilinen kayıtlar da saklanır; dönüşte kararı baştan tam çekme verir ----

    // C-1. Sunucu, A'nın bilgisayarda "bilinen" kayıtlarını sonradan kaybeder: telefondan her cihazda kapatma (boş kalan ya da
    // telefonun yeniden doldurduğu sunucu) ya da yedekten dönüş (epoch aynı). A dönünce hepsi hemen görünür, kuyruğa ancak
    // çekmede görülmeyince ve kendi HLC'siyle girer; silinmiş kayıt silinmiş gider.
    void sunucunun_kaybettigi_bilinen_kayit_doner_data()
    {
        QTest::addColumn<QString>("yol");
        for (const char* y : {"kapatildi-bos", "kapatildi-dolu", "yedek"}) QTest::newRow(y) << QString::fromLatin1(y);
    }
    void sunucunun_kaybettigi_bilinen_kayit_doner()
    {
        QFETCH(QString, yol);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"silinen"_s);
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.depo.yerelSil(u"not"_s, u"silinen"_s, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.durum(D::KAYIT_KANITSIZ), u"0"_s);
        const QStringList once = o.hepsi();
        const QList<Kayit> kayitlar = o.depo.butunKayitlar();
        QCOMPARE(once.size(), 4);
        o.motor.yerelOnayiKapat();   // A çıkış yaptı
        if (yol == u"yedek"_s) {
            for (const Kayit& y : kayitlar) o.sunucu.unut(y.ns, y.key);
        } else {
            o.sunucu.onayVer(TELEFON);
            o.telefon->onay(false);
            if (yol == u"kapatildi-dolu"_s) o.telefonDoldurur();
        }
        QVERIFY(o.sunucu.kayitlar().size() <= 1);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.depo.butunKayitlar().isEmpty());
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.hepsi(), once);
        QCOMPARE(o.depo.gidenSayisi(), 0);   // karar çekmenin
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (const Kayit& y : kayitlar) {
            const auto k = o.sunucu.kayit(y.ns, y.key);
            QVERIFY2(k, qPrintable(y.ns + u' ' + y.key));
            QCOMPARE(k->hlc, y.hlc);
            QCOMPARE(k->silindi, y.silindi);
        }
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(!o.depo.saklananVar(anytype::hesap_bagi::etiket(u"u1"_s)));
        for (const QString& satir : once) QVERIFY2(o.hepsi().contains(satir), qPrintable(satir));
    }

    // Dönen A'nın çekmesi yarıda kalır (ağ ya da son işlemin yazılamaması), uygulama yeniden açılır: o ana dek hiçbir bilinen kayıt
    // kuyruğa girmez, saklanandan düşmez. Sonraki tam çekmede yalnız görülmeyen gönderilir; arada telefonda silinen silinir.
    void yarim_cekmede_bilinen_kayit_karar_bekler_data()
    {
        QTest::addColumn<bool>("ag");
        QTest::newRow("ağ") << true;
        QTest::newRow("son işlem yazılamadı") << false;
    }
    void yarim_cekmede_bilinen_kayit_karar_bekler()
    {
        QFETCH(bool, ag);
        const QString sahip = anytype::hesap_bagi::etiket(u"u1"_s);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const QString& n : {u"n1"_s, u"n2"_s, u"n3"_s, u"kayip"_s}) o.notYaz(n);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const QString kayipHlc = o.depo.kayit(u"not"_s, u"kayip"_s)->hlc;
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.sunucu.unut(u"not"_s, u"kayip"_s);
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        const qsizetype gonderilen = o.sunucu.gonderilenler().size();
        int sayfa = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            if (ag) a.cekIcinde = [&] { if (++sayfa == 3) throw AgHatasi("sınama"); };
        });
        if (!ag)
            QVERIFY(dosyadaCalistir(o.depo.dosya(), u"CREATE TRIGGER imlec_bozuk BEFORE INSERT ON durum WHEN NEW.anahtar = "
                                                    "'esitleme.imlec' BEGIN SELECT RAISE(ABORT, 'sinama'); END"_s));
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });
        if (!ag) QVERIFY(dosyadaCalistir(o.depo.dosya(), u"DROP TRIGGER imlec_bozuk"_s));
        // Yeniden açılış.
        EsitlemeMotoru yeni(o.depo, o.hlc, o.blob, [&o] { return o.saat; });
        yeni.notIsaretiniKur();
        yeni.saklananlariGeriKoy();
        QVERIFY(o.depo.saklananVar(sahip));
        QCOMPARE(o.depo.saklananlar(sahip).size(), 4);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.depo.butunKayitlar().size(), 4);
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, std::nullopt, telefonHlc(o.saat));
        QCOMPARE(yeni.dongu(*o.istemci), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s)->silindi);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s)->silindi);
        QCOMPARE(o.sunucu.kayit(u"not"_s, u"kayip"_s)->hlc, kayipHlc);
        QVERIFY(!o.depo.saklananVar(sahip));
        QStringList gidenler;
        for (const auto& paket : o.sunucu.gonderilenler().mid(gonderilen))
            for (const GidenDegisiklik& g : paket) gidenler << g.key;
        QCOMPARE(gidenler, QStringList{u"kayip"_s});
    }

    // D1, karar beklerken: A döner ama eşitlemeden (ya da çekmesi yarıda kalarak) yine gider. Bilinen kayıt bilinen kalır; sonra
    // telefonda silinen not dirilmez. Arada burada düzenlenen not bekleyen yazımdır.
    void karar_beklerken_yine_gidip_gelen_bilinen_kalir_data()
    {
        QTest::addColumn<bool>("yarimCekme");
        QTest::newRow("eşitlemeden") << false;
        QTest::newRow("yarım çekme") << true;
    }
    void karar_beklerken_yine_gidip_gelen_bilinen_kalir()
    {
        QFETCH(bool, yarimCekme);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const QString& n : {u"n1"_s, u"n2"_s, u"n3"_s, u"duzenlenen"_s, u"telefonda yeni"_s, u"geri getirilen"_s}) o.notYaz(n);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.depo.yerelSil(u"not"_s, u"geri getirilen"_s, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (int tur = 0; tur < 2; ++tur) {
            QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
            QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
            if (tur == 0) {
                o.saat += 1000;
                o.depo.yerelYaz(u"not"_s, u"duzenlenen"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"yerel"_s}}, o.hlc.damga());
            }
            QCOMPARE(o.depo.gidenSayisi(), 1);   // yalnız düzenlenen
            for (const Depo::Saklanan& s : o.depo.saklananlar(anytype::hesap_bagi::etiket(u"u1"_s)))
                QVERIFY2(s.bilinen(), qPrintable(s.kayit.key));   // bilinmeyen depoya dönünce saklananda kalmaz
            if (!yarimCekme) continue;
            QVERIFY(o.onayla());
            int sayfa = 0;
            o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
                a.sayfaSiniri = 1;
                a.cekIcinde = [&] { if (++sayfa == 3) throw AgHatasi("sınama"); };
            });
            QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
            o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });
        }
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.saat += 1000;
        for (const QString& n : {u"n1"_s, u"n2"_s, u"n3"_s}) o.sunucu.telefonYazar(u"not"_s, n, std::nullopt, telefonHlc(o.saat));
        for (const QString& n : {u"telefonda yeni"_s, u"geri getirilen"_s})
            o.sunucu.telefonYazar(u"not"_s, n, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"telefon"_s}}, telefonHlc(o.saat));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (const QString& n : {u"n1"_s, u"n2"_s, u"n3"_s}) {
            QVERIFY2(o.sunucu.kayit(u"not"_s, n)->silindi, qPrintable(n));
            QVERIFY2(o.depo.kayit(u"not"_s, n)->silindi, qPrintable(n));
        }
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"duzenlenen"_s).value(u"note"_s).toString(), u"yerel"_s);
        for (const QString& n : {u"telefonda yeni"_s, u"geri getirilen"_s}) {
            QCOMPARE(o.depo.kayit(u"not"_s, n)->doc.value_or(QJsonObject{}).value(u"note"_s).toString(), u"telefon"_s);
            QCOMPARE(sunucuBelgesi(o, u"not"_s, n).value(u"note"_s).toString(), u"telefon"_s);
        }
        QVERIFY(o.depo.durumlar(u"anytype.onceki.telefonda yeni"_s).isEmpty());   // bilinen metin "Önceki sürüm" olmaz
    }

    // Sunucu yedekten eski sürümlerle döndü (epoch aynı): görülen sürüm buradakinden eskiyse sunucu bizimkini kaybetmiştir.
    // Buradaki metin, favori ve silme kalır ve gönderilir.
    void yedekten_donen_eski_surum_bilineni_ezmez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        const QString kelime = sozcukAnahtari(u"t1"_s, {});
        o.notYaz(u"n1"_s);
        o.notYaz(u"silinen"_s);
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto yedek = o.sunucu.kayitlar();
        o.saat += 1000;
        o.depo.yerelYaz(u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"son metin"_s}}, o.hlc.damga());
        o.depo.yerelSil(u"not"_s, u"silinen"_s, o.hlc.damga());
        QJsonObject favorili = *o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc;
        favorili.insert(u"favori"_s, true);
        favorili.insert(u"favoriTarih"_s, o.saat);
        o.depo.yerelYaz(sozluk_ns::SOZCUK, kelime, favorili, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        for (auto it = yedek.cbegin(); it != yedek.cend(); ++it)
            o.sunucu.telefonYazar(it.key().first, it.key().second, it->doc, it->hlc);
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"son metin"_s);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"n1"_s).value(u"note"_s).toString(), u"son metin"_s);
        QVERIFY(o.depo.kayit(u"not"_s, u"silinen"_s)->silindi);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"silinen"_s)->silindi);
        QVERIFY(o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc->value(u"favori"_s).toBool());
        QVERIFY(sunucuBelgesi(o, sozluk_ns::SOZCUK, kelime).value(u"favori"_s).toBool());
        QVERIFY(!o.depo.saklananVar(anytype::hesap_bagi::etiket(u"u1"_s)));
    }

    // Aynı dönüşte, çekme sürerken telefon eski kalan notu yeniler: önceki sayfada görülen eski sürüm sonradan uygulanmaz.
    void cekme_surerken_yenilenen_kaydi_eski_surum_ezmez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        const auto metin = [](const QString& m) { return QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, m}}; };
        o.sunucu.unut(u"not"_s, u"n1"_s);
        o.sunucu.unut(u"not"_s, u"n2"_s);
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, metin(u"yedekteki"_s), telefonHlc(BASLANGIC - 5000));
        o.sunucu.telefonYazar(u"not"_s, u"n2"_s, metin(u"yedekteki"_s), telefonHlc(BASLANGIC - 5000));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.saat += 1000;
        int sayfa = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            a.cekIcinde = [&] {
                if (++sayfa == 2) o.sunucu.telefonYazar(u"not"_s, u"n1"_s, metin(u"telefonun yenisi"_s), telefonHlc(o.saat));
            };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"telefonun yenisi"_s);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"n1"_s).value(u"note"_s).toString(), u"telefonun yenisi"_s);
        QVERIFY(anytype::defter_kaydi::oncekiler(o.depo, u"n1"_s).isEmpty());   // eski sürüm hiç uygulanmadı
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"n2"_s).value(u"note"_s).toString(), u"n2"_s);
    }

    // Karar beklerken "her cihazda kapat" sunucudaki kopyaları siler (eski sürümde kuyruğu da): gönderilmemiş düzenleme bilinen
    // sayılmaz, sonraki gidiş dönüşte bekleyen yazım olarak döner.
    void karar_beklerken_kapatilirsa_duzenleme_bilinmeyendir()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        o.saat += 1000;
        o.depo.yerelYaz(u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"yerel"_s}}, o.hlc.damga());
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        o.depo.gidenTemizle();
        o.depo.durumYaz(D::KAYIT_KANITSIZ, u"1"_s);   // o sürümün kapatması bu işareti koyardı
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"yerel"_s);
        QVERIFY(o.depo.gidenHlc(u"not"_s, u"n1"_s));
    }

    // A2A-42: her cihazda kapatma (kim kapatırsa kapatsın) sunucudaki kopyayı siler ama burada değişmemiş kaydı "gönderilmemiş
    // düzenleme" yapmaz. Hesap gidip dönerken öbür cihaz eşitlemeyi açıp notu sildiyse silme geçer, değiştirdiyse yenisi "Önceki
    // sürüm"süz gelir. epoch: sunucu yalnız sıfırlandı. donuste: hesap dönmüş, daha çekmeden kapatılmış.
    void kapatilip_hesap_gidip_donunce_silinen_dirilmez_data()
    {
        QTest::addColumn<QString>("yol");
        for (const char* y : {"buradan", "baska-cihazdan", "epoch", "donuste"}) QTest::newRow(y) << QString::fromLatin1(y);
    }
    void kapatilip_hesap_gidip_donunce_silinen_dirilmez()
    {
        QFETCH(QString, yol);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const QString& n : {u"silinen"_s, u"degisen"_s, u"ayni"_s, u"gorulmeyen"_s}) o.notYaz(n);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto eski = o.sunucu.kayitlar();
        o.saat += 1000;
        o.herCihazdaKapat(yol);
        QCOMPARE(o.depo.gidenSayisi(), 0);   // burada hiçbir şey değişmedi
        QVERIFY(!o.depo.durum(D::IMLEC));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        // Öbür cihaz eşitlemeyi açar, kendindekileri döker ("gorulmeyen" onda yok), sonra siler ve değiştirir.
        const auto ayni = eski.constFind({u"not"_s, u"ayni"_s});
        o.sunucu.telefonYazar(u"not"_s, u"ayni"_s, ayni->doc, ayni->hlc);
        o.sunucu.telefonYazar(u"not"_s, u"silinen"_s, std::nullopt, telefonHlc(o.saat));
        o.sunucu.telefonYazar(u"not"_s, u"degisen"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"bambaşka"_s}}, telefonHlc(o.saat));
        o.saat += 1000;
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY2(o.sunucu.kayit(u"not"_s, u"silinen"_s)->silindi, "silinen sunucuda dirildi");
        QVERIFY2(o.depo.kayit(u"not"_s, u"silinen"_s)->silindi, "silinen burada dirildi");
        QCOMPARE(o.notMetni(u"degisen"_s), u"bambaşka"_s);
        QCOMPARE(o.notMetni(u"ayni"_s), u"ayni"_s);
        QVERIFY(anytype::defter_kaydi::oncekiler(o.depo, u"degisen"_s).isEmpty());
        QVERIFY(anytype::defter_kaydi::oncekiler(o.depo, u"silinen"_s).isEmpty());
        // Sunucunun kaybettiği, kimsenin silmediği not yine gider.
        QCOMPARE(o.notMetni(u"gorulmeyen"_s), u"gorulmeyen"_s);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"gorulmeyen"_s).value(u"note"_s).toString(), u"gorulmeyen"_s);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(!o.depo.saklananVar(anytype::hesap_bagi::etiket(u"u1"_s)));
    }

    // Aynı yolda gönderilmemiş metin hiç kaybolmaz: kapalıyken düzenlenen (kuyrukta) ve hesaba hiç gitmemiş, izi olmayan metin
    // (yedekten dönen; kuyrukta da kanıtta da yok). Öbür cihazın yenisi görünürse "Önceki sürüm" olur, silmesine karşı düzeltme
    // kazanır; en son burada düzenlenen kazanır.
    void kapatilip_hesap_gidip_donunce_gonderilmemis_korunur_data()
    {
        QTest::addColumn<QString>("yol");
        for (const char* y : {"buradan", "baska-cihazdan", "epoch", "donuste"}) QTest::newRow(y) << QString::fromLatin1(y);
    }
    void kapatilip_hesap_gidip_donunce_gonderilmemis_korunur()
    {
        QFETCH(QString, yol);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        const QStringList notlar{u"duzenlenen"_s, u"duzenlenenSilinen"_s, u"kanitsiz"_s, u"kanitsizSilinen"_s, u"sonBurada"_s};
        for (const QString& n : notlar) o.notYaz(n);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        o.herCihazdaKapat(yol);
        o.saat += 1000;
        const auto belge = [](const QString& metin) { return QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, metin}}; };
        const auto burada = [](const QString& n) { return n + u" yalnız burada yazılan"_s; };
        for (const QString& n : {u"duzenlenen"_s, u"duzenlenenSilinen"_s}) o.depo.yerelYaz(u"not"_s, n, belge(burada(n)), o.hlc.damga());
        for (const QString& n : {u"kanitsiz"_s, u"kanitsizSilinen"_s})
            o.depo.uzaktanUygula({u"not"_s, n, belge(burada(n)), o.hlc.damga(), false, 0});
        QCOMPARE(o.depo.gidenSayisi(), 2);
        o.saat += 1000;
        for (const QString& n : {u"duzenlenen"_s, u"kanitsiz"_s, u"sonBurada"_s})
            o.sunucu.telefonYazar(u"not"_s, n, belge(u"öbür cihazın yenisi"_s), telefonHlc(o.saat));
        for (const QString& n : {u"duzenlenenSilinen"_s, u"kanitsizSilinen"_s})
            o.sunucu.telefonYazar(u"not"_s, n, std::nullopt, telefonHlc(o.saat));
        o.saat += 1000;
        o.depo.yerelYaz(u"not"_s, u"sonBurada"_s, belge(burada(u"sonBurada"_s)), o.hlc.damga());
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        for (const QString& n : notlar) QCOMPARE(o.notMetni(n), burada(n));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (const QString& n : {u"duzenlenen"_s, u"kanitsiz"_s}) {
            QCOMPARE(o.notMetni(n), u"öbür cihazın yenisi"_s);
            const auto l = anytype::defter_kaydi::oncekiler(o.depo, n);
            QVERIFY2(l.size() == 1 && l[0].metin.contains(burada(n)), qPrintable(n));
        }
        for (const QString& n : {u"duzenlenenSilinen"_s, u"kanitsizSilinen"_s, u"sonBurada"_s}) {
            QCOMPARE(o.notMetni(n), burada(n));
            QCOMPARE(sunucuBelgesi(o, u"not"_s, n).value(u"note"_s).toString(), burada(n));
        }
    }

    // Açılışta geri konamamış saklananlar baştan çekmeden önce konur: karar depodaki kayda verilir.
    void acilista_konamayan_saklanan_cekmeden_once_konur()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.motor.degisimeHazirla(u"u2"_s);
        QVERIFY(dosyadaCalistir(o.depo.dosya(), u"DELETE FROM kayit"_s));
        o.depo.durumSil(D::IMLEC);
        o.sunucu.unut(u"not"_s, u"n1"_s);
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"n2"_s, std::nullopt, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s));
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n2"_s)->silindi);
        QVERIFY(!o.depo.saklananVar(anytype::hesap_bagi::etiket(u"u1"_s)));
    }

    // Hesap değişmedi, saklanan kopya kaldı (geri koyma da yazılamadı). Sonra sunucunun almadığı düzenleme eski kopya yüzünden
    // "sunucuda biliniyor" sayılmaz: sonraki gidiş dönüşte bekleyen yazımdır.
    void kalan_kopya_dusen_duzenlemeyi_bilinen_yapmaz()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.motor.degisimeHazirla(u"u2"_s);
        o.saat += 1000;
        o.depo.yerelYaz(u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"yerel"_s}}, o.hlc.damga());
        KazanansizRet ret(*o.istemci, u"n1"_s);
        QCOMPARE(o.motor.dongu(ret), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"yerel"_s);
        QVERIFY(o.depo.gidenHlc(u"not"_s, u"n1"_s));
    }

    // Saklanan kopya depodakinden yeniyse (geri konamadan yine saklanıyor) eski hâl onu ezmez.
    void saklanan_yeni_kopyayi_eski_ezmez()
    {
        Ortam o;
        const QString sahip = anytype::hesap_bagi::etiket(u"u1"_s);
        const auto yaz = [&](const QString& m, const QString& hlc) {
            o.depo.uzaktanUygula({u"not"_s, u"n1"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, m}}, hlc, false, 1});
        };
        const QString eski = o.hlc.damga();
        o.saat += 1000;
        yaz(u"yeni"_s, o.hlc.damga());
        o.depo.kayitlariSakla(sahip, false);
        QVERIFY(dosyadaCalistir(o.depo.dosya(), u"DELETE FROM kayit"_s));
        yaz(u"eski"_s, eski);
        o.depo.kayitlariSakla(sahip, false);
        const QList<Depo::Saklanan> l = o.depo.saklananlar(sahip);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].kayit.doc->value(u"note"_s).toString(), u"yeni"_s);
    }

    // Öbür cihazın madde açılış payı bilinen ama sunucuda görülmeyen kayıt olsa da bu cihazdan gönderilmez (dökümdeki süzgeç);
    // burada kalır.
    void gorulmeyen_yabanci_acilis_payi_gonderilmez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        const QString pay = acilisAnahtariKur(u"tdv"_s, u"m1"_s, TELEFON);
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, pay, QJsonObject{{u"sayi"_s, 3}, {u"son"_s, BASLANGIC}}, telefonHlc(o.saat));
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(sozluk_ns::ACILIS, pay));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.sunucu.unut(sozluk_ns::ACILIS, pay);
        o.sunucu.unut(u"not"_s, u"n1"_s);
        o.telefonDoldurur();
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
        QVERIFY(!o.sunucu.kayit(sozluk_ns::ACILIS, pay));
        QVERIFY(o.depo.kayit(sozluk_ns::ACILIS, pay));
    }

    // Sunucudaki sürüm okunamıyorsa (bozuk belge) kayıt görülmüş sayılmaz: buradaki okunur sürüm kalır.
    void okunamayan_uzak_surum_bilineni_dusurmez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        o.sunucu.bozukKayitEkle(u"not"_s, u"n1"_s, telefonHlc(o.saat + 1000));
        o.saat += 2000;
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        const int onceki = o.cagriSayisi(u"gonder"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.cagriSayisi(u"gonder"_s), onceki + 1);
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"n1"_s);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"n1"_s);
    }

    // Etkin hesabın bilinen kayıtları saklananda kalmış, imleç de var. Depoda duruyorlarsa (hesap değişmedi) saklanan kopya kalkar,
    // imleç kalır. Depoda yoksa (arada koşmuş eski sürüm) geri konur ve kararı baştan çekme verir.
    void imlec_varken_kalan_bilinen_saklanan()
    {
        const QString sahip = anytype::hesap_bagi::etiket(u"u1"_s);
        for (const bool eksik : {false, true}) {
            Ortam o;
            QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
            QVERIFY(o.onayla());
            o.notYaz(u"n1"_s);
            o.notYaz(u"n2"_s);
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QVERIFY(o.motor.ilkCekmeBitti());
            o.motor.degisimeHazirla(u"u2"_s);
            if (eksik) {
                QVERIFY(dosyadaCalistir(o.depo.dosya(), u"DELETE FROM kayit WHERE key = 'n1'"_s));
                o.sunucu.unut(u"not"_s, u"n1"_s);
            }
            o.motor.saklananlariGeriKoy();
            QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s));
            QCOMPARE(o.depo.gidenSayisi(), 0);
            QCOMPARE(o.depo.saklananVar(sahip), eksik);
            QCOMPARE(o.depo.durum(D::IMLEC).has_value(), !eksik);
            QCOMPARE(o.motor.ilkCekmeBitti(), !eksik);
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s));
            QVERIFY(o.sunucu.kayit(u"not"_s, u"n2"_s));
            QVERIFY(!o.depo.saklananVar(sahip));
        }
    }

    // Etkin hesabın saklananları depoda kaldıysa (yarım değişim, arada koşmuş eski sürüm) açılışta döner; depoda daha yeni
    // düzenleme varsa o kalır.
    void kalan_saklananlar_acilista_doner()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        o.motor.degisimeHazirla(u"u1"_s);   // aynı hesap: saklanacak şey yok
        const QString sahip = anytype::hesap_bagi::etiket(u"u1"_s);
        QVERIFY(!o.depo.saklananVar(sahip));
        o.motor.degisimeHazirla(u"u2"_s);
        QVERIFY(o.depo.saklananVar(sahip));
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s), u"DELETE FROM kayit WHERE key = 'n1'"_s));
        o.saat += 1000;
        o.depo.yerelYaz(u"not"_s, u"n2"_s, QJsonObject{{u"note"_s, u"daha yeni"_s}}, o.hlc.damga());
        o.notYaz(u"n3"_s);
        o.motor.degisimeHazirla(u"u2"_s);
        o.saat += 1000;   // n3'ün daha yeni hâli sunucudan geldi: kuyrukta değil
        o.depo.gidenDusur(u"not"_s, u"n3"_s);
        o.depo.uzaktanUygula({u"not"_s, u"n3"_s, QJsonObject{{u"note"_s, u"telefon"_s}}, telefonHlc(o.saat), false, 9});
        o.motor.saklananlariGeriKoy();
        QCOMPARE(o.depo.kayit(u"not"_s, u"n3"_s)->doc->value(u"note"_s).toString(), u"telefon"_s);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s));
        QCOMPARE(o.depo.kayit(u"not"_s, u"n2"_s)->doc->value(u"note"_s).toString(), u"daha yeni"_s);
        QVERIFY(!o.depo.saklananVar(sahip));
    }

    // Bekleyen notun tabanı (P34 birleştirmesi) kaydıyla gidip gelir.
    void not_tabani_kaydiyla_doner()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        o.notYaz(u"n1"_s);
        o.depo.durumYaz(IsaretYazici::NOT_TABANI + u"n1"_s, u"taban"_s);
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.depo.durumlar(IsaretYazici::NOT_TABANI).isEmpty());
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.durum(IsaretYazici::NOT_TABANI + u"n1"_s), u"taban"_s);
    }

    // ---- A2-51: "her cihazda kapat"tan sonra sunucudaki eski sürüm buradakini ezmez ----

    // Kapatma (buradan ya da başka cihazdan) kuyruğu silmez ve hiçbir şey göndermez. Telefon eşitlemeyi önce açıp kendi eski
    // kayıtlarını döker: buradaki yeni sürüm, gönderilmiş de olsa kuyrukta da beklese, kendi HLC'siyle kazanır; silinen dirilmez.
    // Telefonda sonradan yazılan ve silinen geçer (D1).
    void kapatilip_acinca_eski_surum_ezmez_data()
    {
        QTest::addColumn<bool>("baskaCihaz");
        QTest::newRow("buradan") << false;
        QTest::newRow("baska-cihazdan") << true;
    }
    void kapatilip_acinca_eski_surum_ezmez()
    {
        QFETCH(bool, baskaCihaz);
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        QVERIFY(o.onayla());
        for (const char* n : {"gonderilen", "kuyrukta", "silinen", "kuyruktaSilinen", "telefonYeni", "telefonSildi", "ayni"})
            o.notYaz(QString::fromLatin1(n));
        o.notYaz(u"ayniYerImi"_s, u"yer_imi"_s);
        o.kelimeYaz();
        o.konumYaz(SOZLER, 1);
        o.sunucu.telefonYazar(u"kitaplarim"_s, u"k"_s, QJsonObject{{u"v"_s, 1}}, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);   // gönderdikleri geri çekildi
        const auto eski = o.sunucu.kayitlar();
        const QString kelime = sozcukAnahtari(u"t1"_s, {});
        const auto yaz = [&](const QString& ns, const QString& key, const QString& alan, const QJsonValue& v) {
            QJsonObject doc = *o.depo.kayit(ns, key)->doc;
            doc.insert(alan, v);
            o.depo.yerelYaz(ns, key, doc, o.hlc.damga());
        };
        o.saat += 1000;
        yaz(u"not"_s, u"gonderilen"_s, u"note"_s, u"son"_s);
        yaz(sozluk_ns::SOZCUK, kelime, u"favori"_s, true);
        yaz(u"kitap"_s, SOZLER, u"isFavorite"_s, true);
        o.konumYaz(SOZLER, 5);
        o.depo.yerelSil(u"not"_s, u"silinen"_s, o.hlc.damga());
        o.sunucu.telefonYazar(u"kitaplarim"_s, u"k"_s, QJsonObject{{u"v"_s, 2}}, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QVERIFY(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"isFavorite"_s).toBool());
        const QString gonderilenHlc = o.depo.kayit(u"not"_s, u"gonderilen"_s)->hlc;
        o.saat += 1000;
        yaz(u"not"_s, u"kuyrukta"_s, u"note"_s, u"son"_s);
        o.depo.yerelSil(u"not"_s, u"kuyruktaSilinen"_s, o.hlc.damga());
        const qsizetype gonderilen = o.sunucu.gonderilenler().size();
        if (baskaCihaz) {
            o.telefon->onay(true);
            o.telefon->onay(false);
            QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
        } else {
            QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        }
        QCOMPARE(o.depo.gidenSayisi(), 2);
        QCOMPARE(o.dongu(), DonguSonucu::Atlandi);
        QCOMPARE(o.sunucu.gonderilenler().size(), gonderilen);
        QVERIFY(o.sunucu.kayitlar().isEmpty());

        for (auto it = eski.cbegin(); it != eski.cend(); ++it)
            o.sunucu.telefonYazar(it.key().first, it.key().second, it->doc, it->hlc);
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"telefonYeni"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"telefon"_s}}, telefonHlc(o.saat));
        o.sunucu.telefonYazar(u"not"_s, u"telefonSildi"_s, std::nullopt, telefonHlc(o.saat));
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QSet<QString> gidenNotlar;
        for (const auto& paket : o.sunucu.gonderilenler().mid(gonderilen))
            for (const GidenDegisiklik& g : paket)
                if (g.ns == u"not" || g.ns == u"yer_imi") gidenNotlar << g.key;
        QCOMPARE(gidenNotlar, (QSet<QString>{u"gonderilen"_s, u"kuyrukta"_s, u"silinen"_s, u"kuyruktaSilinen"_s}));   // aynı sürüm gitmez

        const QMap<QString, QString> beklenen{{u"gonderilen"_s, u"son"_s}, {u"kuyrukta"_s, u"son"_s}, {u"silinen"_s, u"<silindi>"_s},
            {u"kuyruktaSilinen"_s, u"<silindi>"_s}, {u"telefonYeni"_s, u"telefon"_s}, {u"telefonSildi"_s, u"<silindi>"_s},
            {u"ayni"_s, u"ayni"_s}};
        QMap<QString, QString> burada, sunucuda;
        for (auto it = beklenen.cbegin(); it != beklenen.cend(); ++it) {
            const auto y = o.depo.kayit(u"not"_s, it.key());
            const auto u = o.sunucu.kayit(u"not"_s, it.key());
            burada.insert(it.key(), y->silindi ? u"<silindi>"_s : y->doc->value(u"note"_s).toString());
            sunucuda.insert(it.key(), u->silindi ? u"<silindi>"_s : u->doc->value(u"note"_s).toString());
        }
        QCOMPARE(burada, beklenen);
        QCOMPARE(sunucuda, beklenen);
        QCOMPARE(o.sunucu.kayit(u"not"_s, u"gonderilen"_s)->hlc, gonderilenHlc);   // kendi damgasıyla
        for (const auto& belge : {*o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc, sunucuBelgesi(o, sozluk_ns::SOZCUK, kelime)})
            QVERIFY(belge.value(u"favori"_s).toBool());
        for (const auto& belge : {*o.depo.kayit(u"kitap"_s, SOZLER)->doc, sunucuBelgesi(o, u"kitap"_s, SOZLER)}) {
            QCOMPARE(belge.value(u"locatorJson"_s).toString(), konum(5));
            QVERIFY(belge.value(u"isFavorite"_s).toBool());
        }
        // `kitaplarim`ı yalnız sunucu yazar: sunucudaki hâli geçer.
        QCOMPARE(o.depo.kayit(u"kitaplarim"_s, u"k"_s)->doc->value(u"v"_s).toInt(), 1);
        // Kaybeden metin notta "Önceki sürüm"dür: öbür cihazda bilerek yazılmış olabilir.
        const auto onceki = anytype::defter_kaydi::oncekiler(o.depo, u"gonderilen"_s);
        QCOMPARE(onceki.size(), 1);
        QVERIFY(onceki[0].metin.contains(u"gonderilen"_s));
        QVERIFY(anytype::defter_kaydi::oncekiler(o.depo, u"silinen"_s).isEmpty());
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Telefonda silinmiş (burada kademeyle silinen) kelime, sıfırlanan sunucuya dönen eski sürümüyle dirilmez.
    void kapatilip_acinca_silinmis_kelime_dirilmez()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.kelimeYaz();
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto eski = o.sunucu.kayitlar();
        const QString kelime = sozcukAnahtari(u"t1"_s, {});
        o.saat += 1000;
        QJsonObject favorili = *o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc;
        favorili.insert(u"favori"_s, true);
        o.depo.yerelYaz(sozluk_ns::SOZCUK, kelime, favorili, o.hlc.damga());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        o.sunucu.telefonYazar(sozluk_ns::SOZCUK, kelime, std::nullopt, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(sozluk_ns::SOZCUK, kelime)->silindi);
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        for (auto it = eski.cbegin(); it != eski.cend(); ++it)
            o.sunucu.telefonYazar(it.key().first, it.key().second, it->doc, it->hlc);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(sozluk_ns::SOZCUK, kelime)->silindi);
        QVERIFY(o.sunucu.kayit(sozluk_ns::SOZCUK, kelime)->silindi);
    }

    // Sıfırlanan sunucuya eski sürümü dönen kayıtlardan yalnız birleşen alanlar alınır: tamamlanmış orman günü, okunan bölümün ilk
    // zamanı, kelimenin ilk bakışı, açılış sayısı. Gerisi (bakışı gelmemiş yetim kelime notu, iki tarafta da tamam gün, yer imi)
    // buradaki gibi kalır; eski silme de geçmez.
    void eski_surumden_yalniz_birlesen_alinir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        const QString kelime = sozcukAnahtari(u"t1"_s, {});
        const QString kelimeNotu = u"55555555-5555-4555-8555-555555555555"_s;
        const QString pay = acilisAnahtariKur(u"tdv"_s, u"m1"_s, TELEFON);
        const auto telefon = [&](bool yeni) {
            const QString hlc = telefonHlc(o.saat + (yeni ? 0 : -60000));
            const QString s = yeni ? u"yeni"_s : u"eski"_s;
            const auto y = [&](const QString& ns, const QString& key, const QJsonObject& doc) { o.sunucu.telefonYazar(ns, key, doc, hlc); };
            y(orman_ns::ORMAN_GUNU, u"2026-12-01"_s, {{u"completed"_s, true}, {u"s"_s, s}});
            y(orman_ns::ORMAN_GUNU, u"2026-12-02"_s, {{u"completed"_s, !yeni}, {u"s"_s, s}});
            y(okunan_bolum::NS, u"b"_s, {{u"ilk"_s, yeni ? 200 : 100}, {u"son"_s, yeni ? 300 : 250}, {u"s"_s, s}});
            Sozcuk z;
            z.tdvId = u"t1"_s;
            z.gorunen = z.katliAnahtar = u"hakikat"_s;
            z.tdvTur = TUR_DOGRUDAN;
            z.ilkBakis = yeni ? 200 : 100;
            z.sonBakis = 300;
            y(sozluk_ns::SOZCUK, kelime, z.belge());
            SozcukNotu n;
            n.anahtar = kelimeNotu;
            n.sozcuk = sozcukAnahtari(u"t9"_s, {});   // sözcüğü yok
            n.metin = s;
            n.olusturma = n.guncelleme = 100;
            y(sozluk_ns::NOT, kelimeNotu, n.belge());
            y(sozluk_ns::ACILIS, pay, {{u"sayi"_s, yeni ? 2 : 3}, {u"son"_s, 300}});
            y(u"yer_imi"_s, u"y1"_s, {{u"s"_s, s}});
            if (yeni) y(u"not"_s, u"geri"_s, {{u"note"_s, s}});
            else o.sunucu.telefonYazar(u"not"_s, u"geri"_s, std::nullopt, hlc);
        };
        telefon(true);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        telefon(false);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto burada = [&](const QString& ns, const QString& key) { return o.depo.kayit(ns, key)->doc.value_or(QJsonObject{}); };
        QCOMPARE(burada(orman_ns::ORMAN_GUNU, u"2026-12-01"_s).value(u"s"_s).toString(), u"yeni"_s);
        QVERIFY(ormanGunuTamam(burada(orman_ns::ORMAN_GUNU, u"2026-12-02"_s)));
        QCOMPARE(burada(okunan_bolum::NS, u"b"_s), (QJsonObject{{u"ilk"_s, 100}, {u"son"_s, 300}, {u"s"_s, u"yeni"_s}}));
        QCOMPARE(burada(sozluk_ns::SOZCUK, kelime).value(u"ilkBakis"_s).toInt(), 100);
        QCOMPARE(burada(sozluk_ns::NOT, kelimeNotu).value(u"metin"_s).toString(), u"yeni"_s);
        QCOMPARE(burada(sozluk_ns::ACILIS, pay).value(u"sayi"_s).toInt(), 3);
        QCOMPARE(burada(u"yer_imi"_s, u"y1"_s).value(u"s"_s).toString(), u"yeni"_s);
        QCOMPARE(burada(u"not"_s, u"geri"_s).value(u"note"_s).toString(), u"yeni"_s);
        QCOMPARE(sunucuBelgesi(o, u"yer_imi"_s, u"y1"_s).value(u"s"_s).toString(), u"yeni"_s);
        QCOMPARE(sunucuBelgesi(o, sozluk_ns::NOT, kelimeNotu).value(u"metin"_s).toString(), u"eski"_s);   // yetim gönderilmez (dökümdeki süzgeç)
        QVERIFY(!o.sunucu.kayit(u"not"_s, u"geri"_s)->silindi);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Bekleyen yalnız son okuma: kapatıp açınca da neyin üstüne yazıldığı bilinir, telefonda arada ilerletilen konum geri gitmez.
    void kapatilip_acinca_son_okuma_telefon_konumunu_ezmez()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.konumYaz(SOZLER, 100);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        o.saat += 1000;
        QJsonObject tel = sunucuBelgesi(o, u"kitap"_s, SOZLER);
        tel.insert(u"locatorJson"_s, konum(777));
        const QString telHlc = telefonHlc(o.saat);
        o.saat += 1000;
        QVERIFY(KitapYazici(o.depo, o.hlc).sonOkumaYaz(SOZLER, o.saat));
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        o.sunucu.telefonYazar(u"kitap"_s, SOZLER, tel, telHlc);
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(777));
        QCOMPARE(o.depo.kayit(u"kitap"_s, SOZLER)->doc->value(u"locatorJson"_s).toString(), konum(777));
    }

    // I-1. Sıfırlanan sunucuda baştan çekmede görülmeyen kayda telefonun dökümü sonradan gelir: buradaki yeni sürüm ezilmez,
    // silinen dirilmez; buradaki kendi HLC'siyle bir kez gönderilir.
    // once-bilgisayar: eşitlemeyi önce bilgisayar açar (sunucu boş: yalnız canlılar dökülür). dokum-surerken: telefonun ilk paketi
    // gelmiş, bilgisayarın çekmesi biter, gerisi sonra gelir.
    void sonradan_gelen_eski_surum_ezmez_data()
    {
        QTest::addColumn<bool>("onceBilgisayar");
        QTest::newRow("once-bilgisayar") << true;
        QTest::newRow("dokum-surerken") << false;
    }
    void sonradan_gelen_eski_surum_ezmez()
    {
        QFETCH(bool, onceBilgisayar);
        Ortam o;
        QVERIFY(o.onayla());
        for (const char* n : {"son", "silinen", "telefonYeni", "ayni"}) {
            o.notYaz(QString::fromLatin1(n));
            o.notYaz(QString::fromLatin1(n), u"yer_imi"_s);
        }
        o.kelimeYaz();
        o.konumYaz(SOZLER, 1);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const auto telefonda = o.sunucu.kayitlar();
        const QString kelime = sozcukAnahtari(u"t1"_s, {});
        o.saat += 1000;
        for (const QString& ns : {u"not"_s, u"yer_imi"_s}) {
            o.depo.yerelYaz(ns, u"son"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"yeni metin"_s}}, o.hlc.damga());
            o.depo.yerelSil(ns, u"silinen"_s, o.hlc.damga());
        }
        QJsonObject favorili = *o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc;
        favorili.insert(u"favori"_s, true);
        o.depo.yerelYaz(sozluk_ns::SOZCUK, kelime, favorili, o.hlc.damga());
        o.konumYaz(SOZLER, 5);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const QString sonHlc = o.depo.kayit(u"not"_s, u"son"_s)->hlc;

        o.telefon->onay(true);
        o.telefon->onay(false);
        QCOMPARE(o.dongu(), DonguSonucu::Kapandi);
        if (!onceBilgisayar) o.telefonDoldurur();   // dökümün ilk paketi
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.durum(D::IMLEC));
        o.saat += 1000;
        o.telefonDoker(telefonda);
        for (const QString& ns : {u"not"_s, u"yer_imi"_s})
            o.sunucu.telefonYazar(ns, u"telefonYeni"_s, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"telefon"_s}}, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const int gonderim = o.cagriSayisi(u"gonder"_s);
        for (int i = 0; i < 3; ++i) QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.cagriSayisi(u"gonder"_s), gonderim);

        const auto hal = [](const auto& k) {
            return !k ? u"<yok>"_s : k->silindi ? u"<silindi>"_s : k->doc->value(u"note"_s).toString();
        };
        for (const QString& ns : {u"not"_s, u"yer_imi"_s}) {
            const QMap<QString, QString> beklenen{{u"son"_s, u"yeni metin"_s}, {u"silinen"_s, u"<silindi>"_s},
                                                  {u"telefonYeni"_s, u"telefon"_s}, {u"ayni"_s, u"ayni"_s}};
            QMap<QString, QString> burada, sunucuda;
            for (const QString& n : beklenen.keys()) {
                burada.insert(n, hal(o.depo.kayit(ns, n)));
                sunucuda.insert(n, hal(o.sunucu.kayit(ns, n)));
            }
            QCOMPARE(burada, beklenen);
            QCOMPARE(sunucuda, beklenen);
        }
        QCOMPARE(o.sunucu.kayit(u"not"_s, u"son"_s)->hlc, sonHlc);
        QVERIFY(o.depo.kayit(sozluk_ns::SOZCUK, kelime)->doc->value(u"favori"_s).toBool());
        QVERIFY(sunucuBelgesi(o, sozluk_ns::SOZCUK, kelime).value(u"favori"_s).toBool());
        QCOMPARE(o.depo.kayit(u"kitap"_s, SOZLER)->doc->value(u"locatorJson"_s).toString(), konum(5));
        QCOMPARE(sunucuBelgesi(o, u"kitap"_s, SOZLER).value(u"locatorJson"_s).toString(), konum(5));
        if (!onceBilgisayar) {   // önce bilgisayar açtıysa sunucu eski metni hiç almaz
            const auto onceki = anytype::defter_kaydi::oncekiler(o.depo, u"son"_s);
            QCOMPARE(onceki.size(), 1);
            QVERIFY(onceki[0].metin.contains(u"son"_s));
        }
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // D1, aynı aralıkta: baştan çekmede görülmeyen kaydı telefon sonradan siler. Mezar buradakinden yenidir, olağan kuralla geçer.
    void sonradan_gelen_silme_gecer()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"y1"_s, u"yer_imi"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        o.telefonDoldurur();
        QVERIFY(o.onayla());
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->seq, 0);
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, std::nullopt, telefonHlc(o.saat));
        o.sunucu.telefonYazar(u"yer_imi"_s, u"y1"_s, std::nullopt, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        for (const auto& [ns, key] : {std::pair{u"not"_s, u"n1"_s}, std::pair{u"yer_imi"_s, u"y1"_s}}) {
            QVERIFY(o.depo.kayit(ns, key)->silindi);
            QVERIFY(o.sunucu.kayit(ns, key)->silindi);
        }
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // A2-52. Sunucunun reddedip kuyruktan düşen yeni metin, sonradan gelen eski sürümle ezilmez; bir kez daha kuyruğa girer. Yine
    // reddedilirse düşer ve yeni bir uzak sürüm gelene dek denenmez (gönder-reddet döngüsü yok).
    void dusen_yeni_metin_ezilmez_bir_kez_daha_denenir()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        const qint64 arada = o.saat + 500;
        o.saat += 1000;
        const auto belge = [](const QString& m) { return QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, m}}; };
        const auto burada = [&] { return o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(); };
        o.depo.yerelYaz(u"not"_s, u"n1"_s, belge(u"yerel"_s), o.hlc.damga());
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) {
            a.reddet = [](const GidenDegisiklik& g) { return g.key == u"n1" ? std::optional<QString>(u"bad_doc"_s) : std::nullopt; };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const int once = o.cagriSayisi(u"gonder"_s);

        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, belge(u"telefon"_s), telefonHlc(arada));
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(o.dongu(), DonguSonucu::Tamam);
            QCOMPARE(burada(), u"yerel"_s);
            QCOMPARE(o.cagriSayisi(u"gonder"_s), once + 1);   // yalnız ilk döngüde denendi
            QCOMPARE(o.depo.gidenSayisi(), 0);
        }
        // Yeni bir uzak sürüm (yine buradakinden eski) bir deneme daha açar; sunucu bu kez alır.
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.reddet = {}; });
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.cagriSayisi(u"gonder"_s), once + 1);
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, belge(u"telefon 2"_s), telefonHlc(arada + 100));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.cagriSayisi(u"gonder"_s), once + 2);
        QCOMPARE(burada(), u"yerel"_s);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"n1"_s).value(u"note"_s).toString(), u"yerel"_s);
    }

    // Sırası olan (sunucunun aldığı bilinen) kayıtta imleçten çekme değişmedi: sunucunun verdiği geçer.
    void sirasi_olan_kayitta_imlecten_cekilen_gecer()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s)->seq > 0);
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, QJsonObject{{u"note"_s, u"telefon"_s}}, telefonHlc(o.saat - 5000));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.depo.kayit(u"not"_s, u"n1"_s)->doc->value(u"note"_s).toString(), u"telefon"_s);
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Eski sürüm gördükten sonra çekme yarıda kalırsa burada hiçbir şey değişmez ve kuyruğa girmez; arada telefonda silinen not
    // sonraki çekmede silinir.
    void eski_surum_karari_yarim_cekmede_verilmez()
    {
        Ortam o;
        QVERIFY(o.onayla());
        o.notYaz(u"n1"_s);
        o.notYaz(u"n2"_s);
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QCOMPARE(o.motor.onayiGeriAl(*o.istemci), DonguSonucu::Kapandi);
        for (const QString& n : {u"n1"_s, u"n2"_s})
            o.sunucu.telefonYazar(u"not"_s, n, QJsonObject{{u"bookId"_s, SOZLER}, {u"note"_s, u"eski"_s}}, telefonHlc(o.saat - 5000));
        QVERIFY(o.onayla());
        const QStringList once = o.hepsi();
        int sayfa = 0;
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.sayfaSiniri = 1;
            a.cekIcinde = [&] { if (++sayfa == 2) throw AgHatasi("sınama"); };
        });
        QCOMPARE(o.dongu(), DonguSonucu::Tekrar);
        QCOMPARE(o.hepsi(), once);
        QCOMPARE(o.depo.gidenSayisi(), 0);
        o.sunucu.ayarla([](SahteEsitlemeSunucusu::Ayar& a) { a.cekIcinde = {}; });
        o.saat += 1000;
        o.sunucu.telefonYazar(u"not"_s, u"n1"_s, std::nullopt, telefonHlc(o.saat));
        QCOMPARE(o.dongu(), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(u"not"_s, u"n1"_s)->silindi);
        QVERIFY(o.sunucu.kayit(u"not"_s, u"n1"_s)->silindi);
        QCOMPARE(sunucuBelgesi(o, u"not"_s, u"n2"_s).value(u"note"_s).toString(), u"n2"_s);
    }

    // Saklama yazılamazsa hiçbir şey silinmez, hesap değişmez.
    void saklanamazsa_hesap_degismez()
    {
        Ortam o;
        QVERIFY(!o.motor.hesabaBaglanildi(u"u1"_s));
        o.notYaz(u"n1"_s);
        o.kelimeYaz();
        const QStringList once = o.hepsi();
        const int giden = o.depo.gidenSayisi();
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s),
            u"CREATE TRIGGER dolu BEFORE INSERT ON saklanan BEGIN SELECT RAISE(ABORT, 'dolu'); END"_s));
        QVERIFY_THROWS_EXCEPTION(DepoHatasi, o.motor.hesabaBaglanildi(u"u2"_s));
        QCOMPARE(o.hepsi(), once);
        QCOMPARE(o.depo.gidenSayisi(), giden);
        QCOMPARE(o.durum(D::HESAP), u"u1"_s);
        QVERIFY(dosyadaCalistir(o.dizin.filePath(u"kelam.sqlite"_s), u"DROP TRIGGER dolu"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u2"_s));
        QVERIFY(o.motor.hesabaBaglanildi(u"u1"_s));
        QCOMPARE(o.hepsi(), once);
    }
};

QTEST_MAIN(TstEsitlemeMotoru)
#include "tst_esitleme_motoru.moc"
