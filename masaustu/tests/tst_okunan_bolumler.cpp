// Okunan bölüm kaydı (Anytype Aşama 1 Task 3): 10 sn eşiği (sanal saat), yazıcı (ilk korunur, son ilerler),
// okunanBolumler, birleşme (EsitlemeMotoru) ve kaydetmeyen kip kapısı (VeriServisi).
#include <QJsonDocument>
#include <QtTest>

#include <QTemporaryDir>

#include "arayuz/VeriServisi.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/esitleme/BlobDeposu.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {
const QString KURULUM = u"0123456789abcdef0123456789abcdef"_s;
const QString TELEFON = u"telefon01"_s;
const QString KITAP = u"herkul:risale:sozler"_s;
const qint64 T0 = 1'764'600'000'000;

QJsonObject belge(const QString& kitap, int bolum, qint64 ilk, qint64 son)
{
    return {{u"bookId"_s, kitap}, {u"bolum"_s, bolum}, {u"ilk"_s, ilk}, {u"son"_s, son}};
}

struct Ortam {
    QTemporaryDir dizin;
    qint64 saat = T0;
    Depo depo{dizin.filePath(u"kelam.sqlite"_s)};
    Hlc hlc{KURULUM, [this] { return saat; }};
    BlobDeposu blob{dizin.filePath(u"blob"_s)};
    SahteEsitlemeSunucusu sunucu{[this] { return saat; }};
    std::unique_ptr<EsitlemeSunucusu> istemci = sunucu.istemci(u"masaustu"_s);
    EsitlemeMotoru motor{depo, hlc, blob, [this] { return saat; }};
    Ortam()
    {
        if (!depo.ac())
            qFatal("depo açılamadı");
    }
};
} // namespace

class TstOkunanBolumler : public QObject {
    Q_OBJECT
private slots:
    void anahtar_kitap_ve_bolum()
    {
        QCOMPARE(okunan_bolum::anahtar(KITAP, 3), u"herkul:risale:sozler:3"_s);
    }

    void esik_dokuz_saniye_kayit_yok_on_saniye_kayit()
    {
        BolumGorunumIzleyici iz;
        iz.gorundu(KITAP, 2, 0, T0);
        QVERIFY(!iz.kontrol(T0 + 9'999));
        const auto o = iz.kontrol(T0 + 10'000);
        QVERIFY(o);
        QCOMPARE(o->kitap, KITAP);
        QCOMPARE(o->bolum, 2);
        QVERIFY(!iz.kontrol(T0 + 20'000));   // aynı görünüm için ikinci bildirim yok
    }

    void sayfa_degisince_sure_sifirlanir()
    {
        BolumGorunumIzleyici iz;
        iz.gorundu(KITAP, 2, 0, T0);
        iz.gorundu(KITAP, 2, 0, T0 + 5'000);        // aynı sayfa yeniden bildirildi: süre sürer
        iz.gorundu(KITAP, 2, 1, T0 + 8'000);        // başka sayfa: sıfırlanır
        QVERIFY(!iz.kontrol(T0 + 17'999));
        QVERIFY(iz.kontrol(T0 + 18'000));
        iz.gorundu(KITAP, 3, 0, T0 + 30'000);       // başka bölüm
        QVERIFY(!iz.kontrol(T0 + 39'999));
        QCOMPARE(iz.kontrol(T0 + 40'000)->bolum, 3);
    }

    void birakinca_sayilmaz()
    {
        BolumGorunumIzleyici iz;
        iz.gorundu(KITAP, 2, 0, T0);
        iz.birak();
        QVERIFY(!iz.izliyor());
        QVERIFY(!iz.kontrol(T0 + 60'000));
    }

    void yazici_ilk_korunur_son_ilerler()
    {
        Ortam o;
        OkunanBolumYazici y(o.depo, o.hlc);
        y.yaz(KITAP, 4, T0);
        QCOMPARE(*o.depo.kayit(okunan_bolum::NS, okunan_bolum::anahtar(KITAP, 4))->doc, belge(KITAP, 4, T0, T0));
        o.saat += 300'000;
        QVERIFY(y.yaz(KITAP, 4, T0 + 300'000));
        const Kayit k = *o.depo.kayit(okunan_bolum::NS, okunan_bolum::anahtar(KITAP, 4));
        QCOMPARE(*k.doc, belge(KITAP, 4, T0, T0 + 300'000));
        QVERIFY(o.depo.gidenHlc(okunan_bolum::NS, k.key));
        // Tam sayı olarak yazılır (çift duyarlı sayı değil).
        QVERIFY(k.doc->value(u"ilk"_s).isDouble());
        QCOMPARE(QJsonDocument(*k.doc).toJson(QJsonDocument::Compact).contains("e+"), false);
    }

    // Kısma: son'dan 5 dk geçmeden ikinci yazım yok (giden'e de girmez); 5 dk sonra son ilerler, ilk kalır.
    void yazici_5_dakikadan_once_yazmaz()
    {
        Ortam o;
        OkunanBolumYazici y(o.depo, o.hlc);
        const QString key = okunan_bolum::anahtar(KITAP, 4);
        QVERIFY(y.yaz(KITAP, 4, T0));
        o.depo.gonderildi(okunan_bolum::NS, key, *o.depo.gidenHlc(okunan_bolum::NS, key));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        const QString hlc = o.depo.kayit(okunan_bolum::NS, key)->hlc;
        QVERIFY(!y.yaz(KITAP, 4, T0 + 299'999));
        QCOMPARE(o.depo.gidenSayisi(), 0);
        QCOMPARE(o.depo.kayit(okunan_bolum::NS, key)->hlc, hlc);
        QCOMPARE(*o.depo.kayit(okunan_bolum::NS, key)->doc, belge(KITAP, 4, T0, T0));
        QVERIFY(y.yaz(KITAP, 4, T0 + 300'000));
        QCOMPARE(*o.depo.kayit(okunan_bolum::NS, key)->doc, belge(KITAP, 4, T0, T0 + 300'000));
        QCOMPARE(o.depo.gidenSayisi(), 1);
    }

    void birlestir_eksik_ya_da_sayi_olmayan_alani_yok_sayar()
    {
        const QJsonObject tam = belge(KITAP, 2, T0 + 10, T0 + 20);
        QJsonObject eksik{{u"bookId"_s, KITAP}, {u"bolum"_s, 2}};
        QJsonObject metin = eksik;
        metin.insert(u"ilk"_s, u"x"_s);
        metin.insert(u"son"_s, QJsonValue());
        for (const QJsonObject& bozuk : {eksik, metin}) {
            QCOMPARE(okunanBolumBirlestir(tam, bozuk), tam);
            QCOMPARE(okunanBolumBirlestir(bozuk, tam), tam);
        }
        QCOMPARE(okunanBolumBirlestir(tam, belge(KITAP, 2, T0, T0 + 5)), belge(KITAP, 2, T0, T0 + 20));
    }

    void okunanBolumler_silineni_ve_baska_kitabi_saymaz()
    {
        Ortam o;
        OkunanBolumYazici y(o.depo, o.hlc);
        y.yaz(KITAP, 1, T0);
        y.yaz(KITAP, 5, T0);
        y.yaz(u"herkul:risale:lemalar"_s, 7, T0);
        QCOMPARE(okunanBolumler(o.depo, KITAP), (QSet<int>{1, 5}));
        o.depo.yerelSil(okunan_bolum::NS, okunan_bolum::anahtar(KITAP, 5), o.hlc.damga());
        QCOMPARE(okunanBolumler(o.depo, KITAP), (QSet<int>{1}));
        // Bozuk belge atlanır.
        o.depo.yerelYaz(okunan_bolum::NS, u"x:9"_s, QJsonObject{{u"bookId"_s, KITAP}}, o.hlc.damga());
        QCOMPARE(okunanBolumler(o.depo, KITAP), (QSet<int>{1}));
    }

    // Uzaktan gelen eski `ilk` birleşmede kazanır (uzak HLC daha yeni: yerel ilk/son uzak belgeyle birleşir).
    void birlesme_uzak_eski_ilk_kazanir()
    {
        Ortam o;
        QVERIFY(o.motor.onayVer(*o.istemci) == DonguSonucu::Tamam);
        const QString key = okunan_bolum::anahtar(KITAP, 2);
        OkunanBolumYazici(o.depo, o.hlc).yaz(KITAP, 2, T0 + 5'000);   // yerel ilk = T0+5000
        QCOMPARE(o.motor.dongu(*o.istemci), DonguSonucu::Tamam);       // gönderildi
        o.saat += 1000;
        o.sunucu.telefonYazar(okunan_bolum::NS, key, belge(KITAP, 2, T0, T0 + 2'000), Hlc::bicim(o.saat, 0, TELEFON));
        o.saat += 1000;
        QCOMPARE(o.motor.dongu(*o.istemci), DonguSonucu::Tamam);
        const Kayit k = *o.depo.kayit(okunan_bolum::NS, key);
        QCOMPARE(*k.doc, belge(KITAP, 2, T0, T0 + 5'000));   // ilk = uzak (küçük), son = yerel (büyük)
        QCOMPARE(*o.sunucu.kayit(okunan_bolum::NS, key)->doc, belge(KITAP, 2, T0, T0 + 5'000));   // geri gönderildi
        QCOMPARE(o.depo.gidenSayisi(), 0);
    }

    // Yerel HLC daha yeni (uzak eski): uzak yine de ilk'i küçültür.
    void birlesme_yerel_daha_yeni_hlc()
    {
        Ortam o;
        QVERIFY(o.motor.onayVer(*o.istemci) == DonguSonucu::Tamam);
        const QString key = okunan_bolum::anahtar(KITAP, 2);
        o.sunucu.telefonYazar(okunan_bolum::NS, key, belge(KITAP, 2, T0 - 9'000, T0 - 8'000),
                              Hlc::bicim(T0 - 8'000, 0, TELEFON));
        o.saat += 5'000;
        OkunanBolumYazici(o.depo, o.hlc).yaz(KITAP, 2, o.saat);   // bekleyen yerel, uzaktan yeni HLC
        QCOMPARE(o.motor.dongu(*o.istemci), DonguSonucu::Tamam);
        const Kayit k = *o.depo.kayit(okunan_bolum::NS, key);
        QCOMPARE(k.doc->value(u"ilk"_s).toInteger(), T0 - 9'000);
        QCOMPARE(k.doc->value(u"son"_s).toInteger(), T0 + 5'000);
    }

    // Uzak silme (mezar taşı) normal HLC-LWW ile uygulanır.
    void uzak_silme_uygulanir()
    {
        Ortam o;
        QVERIFY(o.motor.onayVer(*o.istemci) == DonguSonucu::Tamam);
        const QString key = okunan_bolum::anahtar(KITAP, 2);
        OkunanBolumYazici(o.depo, o.hlc).yaz(KITAP, 2, T0);
        QCOMPARE(o.motor.dongu(*o.istemci), DonguSonucu::Tamam);
        o.saat += 1000;
        o.sunucu.telefonYazar(okunan_bolum::NS, key, std::nullopt, Hlc::bicim(o.saat, 0, TELEFON));
        o.saat += 1000;
        QCOMPARE(o.motor.dongu(*o.istemci), DonguSonucu::Tamam);
        QVERIFY(o.depo.kayit(okunan_bolum::NS, key)->silindi);
        QVERIFY(okunanBolumler(o.depo, KITAP).isEmpty());
    }

    // §5.5: kaydetmeyen kipte okunan bölüm kaydı yazılmaz, giden'e de bir şey girmez; kapı açılınca yazılır.
    void kaydetmeyen_kipte_yazilmaz()
    {
        QTemporaryDir dizin;
        VeriServisi s;
        s.baslat(dizin.path());
        Depo& depo = *s.depo();
        s.kaydetmeAyarla(false);
        s.bolumOkundu(KITAP, 3, T0);
        QVERIFY(depo.kayitlar(okunan_bolum::NS).isEmpty());
        QCOMPARE(depo.gidenSayisi(), 0);
        s.kaydetmeAyarla(true);
        s.bolumOkundu(KITAP, 3, T0);
        QCOMPARE(okunanBolumler(depo, KITAP), (QSet<int>{3}));
        QCOMPARE(depo.gidenSayisi(), 1);
    }
};

QTEST_MAIN(TstOkunanBolumler)
#include "tst_okunan_bolumler.moc"
