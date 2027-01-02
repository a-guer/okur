// Sözlüğün veri iş parçacığı uçları ve GUI'nin iyimser önbelleği (Task 5). Gerçek VeriVekili (geçici dizinde,
// "kelam-veri" iş parçacığı) + SahteEsitlemeSunucusu; SozlukVekili GUI iş parçacığında.

#include <QtTest>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTemporaryDir>

#include <atomic>

#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "yardimci/SahteEsitlemeSunucusu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

const QString TELEFON = u"t1e5c0ffee0000000000000000000001"_s;
const QString IHLAS = u"ihlas|694355"_s;

BakSonucu fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return sozluk_json::bak(f.readAll());
}

const BakisYeri YER{u"herkul:risale:sozler"_s, 3, 120, u"{\"version\":2}"_s, u"bağlam metni"_s};

qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }

bool tdvListesinde(const SozlukOzeti& o, const QString& tdvId)
{
    for (const TdvSatiri& s : o.tdvListesi())
        if (s.tdvId == tdvId)
            return true;
    return false;
}

struct Ortam {
    QTemporaryDir dizin;
    SahteEsitlemeSunucusu sunucu{[] { return simdi(); }};
    VeriVekili* veri = VeriVekili::ornek();
    SozlukVekili* sozluk = SozlukVekili::ornek();
    int anlikGoruntu = 0;   // VeriVekili'den gelen anlık görüntü sayısı
    QMetaObject::Connection baglanti;

    Ortam()
    {
        baglanti = QObject::connect(veri, &VeriVekili::sozlukOzeti, veri, [this] { ++anlikGoruntu; });
    }
    // Veri iş parçacığı açılır ve ilk anlık görüntü gelir.
    bool baslat()
    {
        veri->sunucuFabrikasiAyarla([this](const QUrl&, const QString& t) { return sunucu.istemci(t); });
        veri->baslat(dizin.path());
        return QTest::qWaitFor([this] { return veri->hazir() && anlikGoruntu > 0; }, 10000);
    }
    // Kimlik + onay: eşitleme açık.
    bool esitlemeAc()
    {
        veri->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"tok"_s, u"u1"_s);
        veri->onayVer();
        return QTest::qWaitFor([this] { return veri->esitlemeDurumu().value(u"acik"_s).toBool(); }, 5000);
    }
    // Bütün yerel yazımlar anlık görüntüye girdi.
    bool yerlesti()
    {
        return QTest::qWaitFor([this] {
            return sozluk->bekleyenYazimSayisi() == 0 && sozluk->ozet().sonYazim == sozluk->yazimSayaci();
        }, 10000);
    }
    ~Ortam()
    {
        QObject::disconnect(baglanti);
        veri->durdur();
        veri->sunucuFabrikasiAyarla({});
    }
};

} // namespace

class TstSozlukVekili : public QObject {
    Q_OBJECT

private slots:
    void tekil_ayni_ornek()
    {
        QCOMPARE(SozlukVekili::create(nullptr, nullptr), SozlukVekili::ornek());
    }

    // A2A-40: not gerçekten yazılınca ya da silinince kelimesi (katlı anahtar) duyurulur; Anytype'taki sayfası hemen işe girer.
    // Metni değişmeyen kayıt, olmayan notun silinmesi ve kapalı kapı duyurulmaz.
    void not_yazilinca_kelimesi_duyurulur()
    {
        Ortam o;
        {
            Depo depo(o.dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            const QString hlc = Hlc::bicim(1'764'600'000'000, 0, TELEFON);
            QVERIFY(depo.islem([&] {
                depo.birlesikYaz(sozluk_ns::SOZCUK, IHLAS, sozcukGuncelle(std::nullopt, fikstur(u"bak-ihlas"_s), 1000)->belge(), hlc, 1);
            }));
        }
        QVERIFY(o.baslat());
        const QString katli = o.sozluk->sozcukKimlikleri(IHLAS).value(u"katliAnahtar"_s).toString();
        QVERIFY(!katli.isEmpty());
        QSignalSpy degisti(o.veri, &VeriVekili::kelimeNotuDegisti);
        const auto bariyer = [&] {
            QMetaObject::invokeMethod(o.veri->servis(), [] {}, Qt::BlockingQueuedConnection);
            QTest::qWait(100);
        };
        const QString n = o.sozluk->notKaydet(IHLAS, QString(), u"ilk"_s);
        QVERIFY(!n.isEmpty());
        QTRY_COMPARE(degisti.size(), 1);
        QCOMPARE(degisti.at(0).at(0).toString(), katli);
        o.sozluk->notKaydet(IHLAS, n, u" ilk "_s);
        bariyer();
        QCOMPARE(degisti.size(), 1);
        o.sozluk->notKaydet(IHLAS, n, u"ikinci"_s);
        QTRY_COMPARE(degisti.size(), 2);
        o.veri->kaydetmeAyarla(false);
        const auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        o.sozluk->notSil(n);
        bariyer();
        QCOMPARE(degisti.size(), 2);
        o.veri->kaydetmeAyarla(true);
        o.sozluk->notSil(n);
        QTRY_COMPARE(degisti.size(), 3);
        QCOMPARE(degisti.at(2).at(0).toString(), katli);
        o.sozluk->notSil(n);
        bariyer();
        QCOMPARE(degisti.size(), 3);
    }

    // Hazır olunca depodaki sözlük verisi anlık görüntü olarak gelir (GUI SQLite'a dokunmaz).
    void ozet_hazir_olunca_gelir()
    {
        Ortam o;
        {
            Depo depo(o.dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(depo.ac());
            const QString hlc = Hlc::bicim(1'764'600'000'000, 0, TELEFON);
            QVERIFY(depo.islem([&] {
                depo.birlesikYaz(sozluk_ns::SOZCUK, IHLAS,
                                 sozcukGuncelle(std::nullopt, fikstur(u"bak-ihlas"_s), 1000)->belge(), hlc, 1);
                depo.birlesikYaz(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, TELEFON),
                                 Acilis{2, 1000}.belge(), hlc, 2);
            }));
        }
        QSignalSpy degisti(o.sozluk, &SozlukVekili::ozetDegisti);
        QVERIFY(o.baslat());
        QVERIFY(degisti.size() >= 1);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 2);
        QCOMPARE(o.sozluk->ozet().kelimelerim().size(), 1);
        QVERIFY(tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        // Boyama kümesi aynı anlık görüntüden (açılmış madde).
        QTRY_VERIFY_WITH_TIMEOUT(o.veri->boyamaKumesi().contains(u"ihlas"_s), 5000);
    }

    // Yerel yazım: GUI'de hemen; veri iş parçacığının anlık görüntüsü o yazımı kapsayınca bekleyen kalmaz.
    void yerel_yazim_ozeti_yeniler()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
        const quint64 surum = o.sozluk->surum();
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        QVERIFY(o.sozluk->surum() > surum);
        const quint64 yazim = o.sozluk->yazimSayaci();
        QVERIFY(yazim > 0);
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->ozet().sonYazim, yazim, 5000);
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
    }

    // Telefonun payı eşitlemeyle gelir → anlık görüntü yenilenir.
    void uzaktan_gelen_sozluk_kaydi_ozeti_yeniler()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, TELEFON),
                              Acilis{3, simdi()}.belge(), Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 3, 5000);
        // Yerel pay üstüne eklenir (toplam).
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 4);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 4);
    }

    // Telefonda basılan kart eşitlemeyle gelir → özet yenilenir (Tekrar sekmesi bununla güncellenir); Anytype tetiklenmez.
    void uzaktan_gelen_kart_ozeti_yeniler()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        QSignalSpy anytype(o.veri, &VeriVekili::anytypeKayitlariDegisti);
        const TekrarKaydi k{2, 900, 100, 300, 2, false};
        o.sunucu.telefonYazar(sozluk_ns::TEKRAR, IHLAS, k.belge(), Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->ozet().tekrarlar.value(IHLAS), k, 5000);
        QCOMPARE(anytype.count(), 0);
    }

    // Bakış aynı olay döngüsü turunda özette (Kelimelerim, bakışlar); anlık görüntü gelince değişmez.
    void iyimser_bakis_hemen_gorunur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, YER);
        const QList<Bakis> b = o.sozluk->ozet().bakislar.value(IHLAS);
        QCOMPARE(b.size(), 1);
        QCOMPARE(b.first().kitapId, YER.kitapId);
        QCOMPARE(b.first().cevreMetin, YER.cevreMetin);
        QCOMPARE(b.first().katliYazilis, u"ihlas"_s);
        QCOMPARE(b.first().anahtar.size(), 36);
        QCOMPARE(b.first().anahtar, b.first().anahtar.toLower());
        QCOMPARE(o.sozluk->ozet().kelimelerim().size(), 1);
        QVERIFY(o.yerlesti());
        const QList<Bakis> sonra = o.sozluk->ozet().bakislar.value(IHLAS);
        QCOMPARE(sonra.size(), 1);
        QCOMPARE(sonra.first().anahtar, b.first().anahtar);   // aynı anahtarla yazıldı
        QCOMPARE(o.sozluk->ozet().kelimelerim().size(), 1);
        // Sözlüksüz sonuç yazılmaz; özet de değişmez.
        o.sozluk->bakisKaydet(fikstur(u"bak-bos"_s), u"yok"_s, YER);
        QCOMPARE(o.sozluk->ozet().kelimelerim().size(), 1);
    }

    // Review Focus: eşitleme döngüsü veri iş parçacığını tutarken okur bakar ve büyük pencereyi iki kez açar →
    // sayı hemen 2 ve bakış görünür; döngü bitip gelen her anlık görüntüden sonra da 2 (iki kez sayılmaz).
    void iyimser_yazim_ozetle_iki_kez_sayilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        o.sozluk->maddeAcildi(u"tdv"_s, u"baska"_s);   // gönderilecek bir yerel yazım
        QVERIFY(o.yerlesti());
        QSemaphore girdi, birak;
        std::atomic<bool> engelle{true};
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.gonderIcinde = [&](const QList<GidenDegisiklik>&) {
                if (engelle.exchange(false)) {
                    girdi.release();
                    birak.acquire();
                }
            };
        });
        // Telefonun başka bir maddedeki payı bu döngüde çekilir: döngü sonunda (bekleyen yazımlardan önce) anlık
        // görüntü yayılır; bekleyenler onun üstüne yeniden uygulanmalı.
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"telefonun"_s, TELEFON),
                              Acilis{3, simdi()}.belge(), Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"engel"_s);
        QVERIFY(girdi.tryAcquire(1, 5000));   // veri iş parçacığı gönderimde bekliyor
        const int anlik = o.anlikGoruntu;
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        // Bundan sonraki her özet değişiminde (her anlık görüntü) sayı 2 kalmalı.
        QList<int> gorulen;
        QObject baglam;   // bağlantı bu sınamayla biter (tekil vekil yaşamaya devam eder)
        QObject::connect(o.sozluk, &SozlukVekili::ozetDegisti, &baglam,
                         [&] { gorulen << o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s); });
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 2);
        QCOMPARE(o.sozluk->ozet().bakislar.value(IHLAS).size(), 1);
        QTest::qWait(300);
        QCOMPARE(o.anlikGoruntu, anlik);   // veri iş parçacığı hâlâ tutuluyor
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 2);
        const quint64 son = o.sozluk->yazimSayaci();
        birak.release();
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->ozet().sonYazim, son, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->acilisSayisi(u"tdv"_s, u"telefonun"_s), 3, 5000);
        QVERIFY(o.anlikGoruntu >= anlik + 2);   // döngünün anlık görüntüsü + yazımların anlık görüntüsü
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 2);
        QCOMPARE(o.sozluk->ozet().bakislar.value(IHLAS).size(), 1);
        QVERIFY(gorulen.size() >= 2);   // döngünün anlık görüntüsü + yazımların anlık görüntüsü
        for (int sayi : std::as_const(gorulen))
            QCOMPARE(sayi, 2);
    }

    // Okunan sayfa: boyalı yazılışın günü yazılır, adım bu çağrının içinde değişir; veri işi bitince de öyledir. Aynı gün ikinci kez,
    // bakılmamış yazılış ve kaydetmeyen kip kuyruğa girmez.
    void okunan_sayfa_rengi_hemen_soldurur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.veri->boyamaKumesi().contains(u"ihlas"_s), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->bekleyenYazimSayisi(), 0, 5000);
        QTest::qWait(100);
        QCOMPARE(o.veri->solmaAdimlari().value(u"ihlas"_s, 0), 0);
        const qint64 bugun = kelime_solma::gun(QDateTime::currentMSecsSinceEpoch());
        QVERIFY(!o.sozluk->sayfaOkundu({u"bakılmamış"_s}, bugun));
        QSignalSpy kume(o.veri, &VeriVekili::boyamaKumesiDegisti);
        for (int i = 1; i <= 8; ++i) {
            QVERIFY(o.sozluk->sayfaOkundu({u"ihlas"_s, u"bakılmamış"_s}, bugun + i));
            QCOMPARE(o.veri->solmaAdimlari().value(u"ihlas"_s, 0), i / 2);
            QVERIFY(!o.sozluk->sayfaOkundu({u"ihlas"_s}, bugun + i));
        }
        QVERIFY(!o.sozluk->sayfaOkundu({u"ihlas"_s}, bugun + 9));   // rengi bitti: gün de yazılmaz
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->bekleyenYazimSayisi(), 0, 5000);
        QTest::qWait(100);
        QCOMPARE(o.veri->solmaAdimlari().value(u"ihlas"_s), 4);
        QCOMPARE(kume.count(), 0);   // boya kümesi aynı: bölüm yeniden dizilmez
        // Yeniden bakınca tam renk.
        QVERIFY(o.sozluk->rengiKaldir(u"ihlâs"_s));
        QVERIFY(!o.veri->solmaAdimlari().contains(u"ihlas"_s));
        QVERIFY(!o.sozluk->sayfaOkundu({u"ihlas"_s}, bugun + 10));
    }

    // Rengi kaldırma: görünen özet ve okuyucunun boya kümesi bu çağrının içinde değişir (veri iş parçacığı bir eşitlemede ağ
    // beklerken de); yazım işlenince de öyle kalır. Anytype'a iş çıkarmaz (rengin orada karşılığı yok).
    void renk_kaldirma_hemen_gorunur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QTRY_VERIFY_WITH_TIMEOUT(o.veri->boyamaKumesi().contains(u"ihlas"_s), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->bekleyenYazimSayisi(), 0, 5000);
        QTest::qWait(100);
        QSignalSpy anytype(o.veri, &VeriVekili::anytypeKayitlariDegisti);
        QVERIFY(o.sozluk->rengiKaldir(u"ihlâs"_s));
        QVERIFY(o.sozluk->ozet().boyamaKumesi().isEmpty());
        QVERIFY(o.veri->boyamaKumesi().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->bekleyenYazimSayisi(), 0, 5000);
        QVERIFY(o.sozluk->ozet().renkler.value(u"ihlas"_s).kapali);
        QVERIFY(o.veri->boyamaKumesi().isEmpty());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        QVERIFY(o.sozluk->rengiGeriGetir(u"ihlâs"_s));
        QVERIFY(o.veri->boyamaKumesi().contains(u"ihlas"_s));
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->bekleyenYazimSayisi(), 0, 5000);
        QVERIFY(o.sozluk->ozet().renkler.contains(u"ihlas"_s) && !o.sozluk->ozet().renkler.value(u"ihlas"_s).kapali);
        QCOMPARE(anytype.count(), 0);
        QVERIFY(!o.sozluk->rengiKaldir(u"bakılmamış"_s));   // yazılacak bir şey yok
        QVERIFY(!o.sozluk->rengiGeriGetir(u"ihlâs"_s));
    }

    // Kelime kartının düğmesi hemen görünür, depoya aynı kayıt yazılır; Geri al son hâli döndürür. Anytype tetiklenmez.
    void tekrar_hemen_gorunur_ve_geri_alinir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(!o.sozluk->tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum));   // sözcük yok
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        QVERIFY(o.yerlesti());
        QTest::qWait(100);
        QSignalSpy anytype(o.veri, &VeriVekili::anytypeKayitlariDegisti);
        QSignalSpy degisti(o.sozluk, &SozlukVekili::ozetDegisti);
        QVERIFY(o.sozluk->tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum));
        const TekrarKaydi bir = o.sozluk->ozet().tekrarlar.value(IHLAS);
        QCOMPARE(bir.basamak, 1);
        QCOMPARE(degisti.count(), 1);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().tekrarlar.value(IHLAS), bir);   // depodaki, iyimserin aynısı
        QVERIFY(!o.sozluk->tekrarGeriAl(IHLAS, {}, {}));          // beklenen değil
        QVERIFY(o.sozluk->tekrarGeriAl(IHLAS, bir, {}));
        QCOMPARE(o.sozluk->ozet().tekrarlar.value(IHLAS), TekrarKaydi{});
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().tekrarlar.value(IHLAS), TekrarKaydi{});
        QCOMPARE(anytype.count(), 0);
    }

    // Veri iş parçacığı yokken yazım düşer: çökmez, özet değişmez, sıra verilmez.
    void veri_is_parcacigi_yokken_yazim_duser()
    {
        VeriVekili::ornek()->durdur();
        SozlukVekili* s = SozlukVekili::ornek();
        const quint64 surum = s->surum();
        const quint64 sira = s->yazimSayaci();
        s->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        s->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        s->listedenCikar(u"ihlas"_s);
        QVERIFY(!s->rengiKaldir(u"ihlâs"_s));
        QVERIFY(!s->tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum));
        s->notSil(u"n1"_s);
        QCOMPARE(s->notKaydet(IHLAS, QString(), u"not"_s), QString());
        QCOMPARE(s->surum(), surum);
        QCOMPARE(s->yazimSayaci(), sira);
        QCOMPARE(s->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
        QVERIFY(s->ozet().sozcukler.isEmpty());
    }

    // Task 5 devri: veri iş parçacığı hazır olmadan durursa o aradaki yazım yeni oturumda iki kez sayılmamalı. Hazır
    // olmadan yazım kabul edilmez (bekleyende kalmaz); hazırken yapılan yazım yeniden başlatmada depodan bir kez gelir.
    void hazir_olmadan_durunca_iki_kez_sayilmaz()
    {
        Ortam o;
        o.veri->sunucuFabrikasiAyarla([&o](const QUrl&, const QString& t) { return o.sunucu.istemci(t); });
        o.veri->baslat(o.dizin.path());
        QVERIFY(o.veri->servis());
        QVERIFY(!o.veri->hazir());
        const quint64 sira = o.sozluk->yazimSayaci();
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);   // hazır değil: reddedilir
        QCOMPARE(o.sozluk->yazimSayaci(), sira);
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
        o.veri->durdur();   // hazır olmadan (hazirDegisti yayılmaz)

        QVERIFY(o.baslat());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        QVERIFY(o.yerlesti());
        o.veri->durdur();
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
        o.anlikGoruntu = 0;
        QVERIFY(o.baslat());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
    }

    // Task 5 devri: depo açılamadıysa (veri iş parçacığı çalışıyor ama hazır değil) yazım reddedilir, bekleyende
    // kalmaz.
    void depo_acilamadiysa_yazim_reddedilir()
    {
        Ortam o;
        QVERIFY(QDir(o.dizin.path()).mkdir(u"kelam.sqlite"_s));   // depo dosyasının yerinde bir dizin
        QSignalSpy acilamadi(o.veri, &VeriVekili::acilamadi);
        o.veri->baslat(o.dizin.path());
        QVERIFY(acilamadi.wait(10000));
        QVERIFY(o.veri->servis());
        QVERIFY(!o.veri->hazir());
        const quint64 sira = o.sozluk->yazimSayaci();
        const quint64 surum = o.sozluk->surum();
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        o.sozluk->listedenCikar(u"ihlas"_s);
        QCOMPARE(o.sozluk->notKaydet(IHLAS, QString(), u"not"_s), QString());
        QCOMPARE(o.sozluk->yazimSayaci(), sira);
        QCOMPARE(o.sozluk->surum(), surum);
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
    }

    // Veri iş parçacığı durunca özet ve bekleyenler boşalır.
    void durunca_ozet_bosalir()
    {
        {
            Ortam o;
            QVERIFY(o.baslat());
            o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
            QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        }
        QCOMPARE(SozlukVekili::ornek()->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
        QCOMPARE(SozlukVekili::ornek()->bekleyenYazimSayisi(), 0);
    }

    // Listeden çıkar → listede yok; TDV maddesi açılınca → listede (hemen ve anlık görüntüden sonra).
    void iyimser_gizle_ve_ac()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        QVERIFY(tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        o.sozluk->listedenCikar(u"ihlas"_s);
        QVERIFY(!tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        QVERIFY(o.yerlesti());
        QVERIFY(!tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QVERIFY(tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        QVERIFY(o.yerlesti());
        QVERIFY(tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        // Kubbealtı açılışı gizliliği kaldırmaz.
        o.sozluk->listedenCikar(u"ihlas"_s);
        o.sozluk->maddeAcildi(u"kubbealti"_s, u"694355"_s);
        QVERIFY(!tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
        QVERIFY(o.yerlesti());
        QVERIFY(!tdvListesinde(o.sozluk->ozet(), u"ihlas"_s));
    }

    // Not: yeni anahtar üretilir (UUID, küçük harf), ikinci yazım aynı anahtar; geçersiz girdi boş döner ve kuyruğa
    // girmez; silinince gider.
    void not_kaydet_ve_sil()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        const QString n = o.sozluk->notKaydet(IHLAS, QString(), u"  ilk not "_s);
        QCOMPARE(n.size(), 36);
        QCOMPARE(n, n.toLower());
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).value(0).metin, u"ilk not"_s);
        QCOMPARE(o.sozluk->notKaydet(IHLAS, n, u"değişti"_s), n);
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).size(), 1);
        const quint64 sira = o.sozluk->yazimSayaci();
        QCOMPARE(o.sozluk->notKaydet(u"gecersiz"_s, QString(), u"metin"_s), QString());
        QCOMPARE(o.sozluk->notKaydet(IHLAS, n, u"   "_s), QString());
        QCOMPARE(o.sozluk->yazimSayaci(), sira);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).size(), 1);
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).first().metin, u"değişti"_s);
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).first().anahtar, n);
        o.sozluk->notSil(n);
        QVERIFY(o.sozluk->ozet().notlar.value(IHLAS).isEmpty());
        QVERIFY(o.yerlesti());
        QVERIFY(o.sozluk->ozet().notlar.value(IHLAS).isEmpty());
    }

    // Notun güncelleme zamanı iyimser yazımınki: veri iş parçacığı yazımı geç işlese de kayıttaki zaman aynı kalır.
    // Yoksa iyimser ve kayıtlı zamanlar ayrışır, yeni-eski sırası özet gelince yer değiştirir (Görev 9 A2-17:
    // kelimeler_ekrani test_notlar kararsızlığı).
    void not_zamani_iyimser_yazimin_zamani()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"ihlâs"_s, YER);
        QVERIFY(o.yerlesti());
        // Veri iş parçacığı bir süre meşgul: yazım kuyrukta bekler.
        QSemaphore girdi, birak;
        QMetaObject::invokeMethod(o.veri->servis(), [&] {
            girdi.release();
            birak.acquire();
        }, Qt::QueuedConnection);
        QVERIFY(girdi.tryAcquire(1, 5000));
        const QString n = o.sozluk->notKaydet(IHLAS, QString(), u"geç yazılan not"_s);
        QVERIFY(!n.isEmpty());
        const qint64 iyimser = o.sozluk->ozet().notlar.value(IHLAS).value(0).guncelleme;
        QVERIFY(iyimser > 0);
        QTest::qWait(30);
        birak.release();
        QVERIFY(o.yerlesti());
        const SozcukNotu kayitli = o.sozluk->ozet().notlar.value(IHLAS).value(0);
        QCOMPARE(kayitli.anahtar, n);
        QCOMPARE(kayitli.guncelleme, iyimser);
        QCOMPARE(kayitli.olusturma, iyimser);
    }

    // Anytype Aşama 2 Görev 8 (C4): her başarılı sözlük yazımı ve Okur sunucusundan uygulanan sözlük kaydı Anytype eşitleyicisine
    // haber verir (yalnız tetik: kelime işlerini görüntü uzlaştırması üretir). Kaydetmeyen kipte yazım da haber de yok.
    void sozluk_yazimi_anytype_haberi_verir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        QSignalSpy haber(o.veri, &VeriVekili::anytypeKayitlariDegisti);
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, YER);
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 1, 5000);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 2, 5000);
        o.veri->kaydetmeAyarla(false);
        o.sozluk->listedenCikar(u"ihlas"_s);
        QVERIFY(o.yerlesti());
        QTest::qWait(300);
        QCOMPARE(haber.size(), 2);
        o.veri->kaydetmeAyarla(true);
        QTest::qWait(200);
        haber.clear();
        o.sunucu.telefonYazar(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, TELEFON), Acilis{3, simdi()}.belge(),
            Hlc::bicim(simdi(), 0, TELEFON));
        o.veri->esitle(u"sinama"_s);
        QTRY_COMPARE_WITH_TIMEOUT(haber.size(), 1, 5000);
    }

    // Görev 8: bakışın Kubbealtı sonucu yerel önbelleğe (`anytype.kubbealti.<id>`, kubbealtiJson) bakışla aynı Depo işleminde.
    void kubbealti_onbellegi_yazilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const BakSonucu b = fikstur(u"bak-ihlas"_s);
        QVERIFY(b.kubbealti);
        o.sozluk->bakisKaydet(b, u"İhlâs"_s, YER);
        QVERIFY(o.yerlesti());
        o.veri->durdur();
        Depo depo(o.dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const auto d = depo.durum(u"anytype.kubbealti."_s + b.kubbealti->id);
        QVERIFY(d);
        QCOMPARE(QJsonDocument::fromJson(d->toUtf8()).object(), anytype::kubbealtiJson(*b.kubbealti));
        QVERIFY(anytype::kubbealtiJsondan(QJsonDocument::fromJson(d->toUtf8()).object()));
    }

    // Gerileme (K10): kaydetmeyen kipte bakış, not, açılış ve gizleme Depo'ya yazılmaz, giden boş, önbellek yok; sonYazim
    // yine ilerler (GUI'nin iyimser hâli özetle düzelir).
    void kaydetmeyen_kipte_sozluk_yazilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.veri->kaydetmeAyarla(false);
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, YER);
        o.sozluk->notKaydet(IHLAS, QString(), u"yazılmamalı"_s);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.sozluk->listedenCikar(u"ihlas"_s);
        QVERIFY(o.sozluk->tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum));   // ekran zaten izin vermez; yine de yazılmaz
        const quint64 yazim = o.sozluk->yazimSayaci();
        QVERIFY(yazim > 0);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().sonYazim, yazim);
        o.veri->kaydetmeAyarla(true);
        o.veri->durdur();
        Depo depo(o.dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        for (const QString& ns : {sozluk_ns::SOZCUK, sozluk_ns::BAKIS, sozluk_ns::NOT, sozluk_ns::ACILIS, sozluk_ns::GIZLI,
                                  sozluk_ns::TEKRAR})
            QVERIFY2(depo.kayitlar(ns).isEmpty(), qPrintable(ns));
        QCOMPARE(depo.gidenSayisi(), 0);
        QVERIFY(depo.durumlar(u"anytype.kubbealti."_s).isEmpty());
    }

    // Task 3 devri: her sözlük yazımından sonra hlc.son kalıcı (eşitleme döngüsü olmadan da).
    void sozluk_yazimi_hlc_son_saklar()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QVERIFY(o.yerlesti());
        const QString kurulum = o.veri->kurulumKimligi();
        o.veri->durdur();   // kimlik yok: çıkış döngüsü ağa çıkmaz, hlc.son'u o yazmaz
        Depo depo(o.dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const QString hlcSon = depo.durum(u"hlc.son"_s).value_or(QString());
        const std::optional<Kayit> k =
            depo.kayit(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"ihlas"_s, kurulum));
        QVERIFY(k);
        QVERIFY2(!hlcSon.isEmpty(), "hlc.son yazılmadı");
        QVERIFY(hlcSon >= k->hlc);
    }

    // Task 3 devri: aynı olay döngüsü turunda kuyruklanan yazım patlaması tek özet kurulumuyla yansır.
    void yazim_patlamasi_tek_ozet()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.esitlemeAc());
        QSemaphore girdi, birak;
        std::atomic<bool> engelle{true};
        o.sunucu.ayarla([&](SahteEsitlemeSunucusu::Ayar& a) {
            a.cekIcinde = [&] {
                if (engelle.exchange(false)) {
                    girdi.release();
                    birak.acquire();
                }
            };
        });
        o.veri->esitle(u"engel"_s);
        QVERIFY(girdi.tryAcquire(1, 5000));
        const int anlik = o.anlikGoruntu;
        for (int i = 0; i < 20; ++i)
            o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 20);
        birak.release();
        QVERIFY(o.yerlesti());
        QTest::qWait(300);
        QCOMPARE(o.anlikGoruntu, anlik + 1);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 20);
    }
    // Görev 9 düzeltme 3 (kararsız sınama kökü: tst_lugat.qml test_bekleyen_duzenleme_uzak_degisikligi_ezmez): notlar
    // güncelleme zamanına göre sıralanır, eşitlikte rastgele anahtara göre. Aynı milisaniyede art arda yazılan iki notun
    // hangisinin "en yeni" olduğu rastgeleydi. Bu cihazın yazımları kesin artan zaman alır: sonra yazılan en yenidir
    // (iyimser görünümde de, özet gelince de).
    void ayni_milisaniyede_yazilan_notlarin_sonuncusu_en_yenidir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, YER);
        QVERIFY(o.yerlesti());
        QStringList beklenen;   // en yeniden eskiye
        for (int i = 0; i < 20; ++i) {
            const QString a = u"a%1"_s.arg(i), b = u"b%1"_s.arg(i);
            QVERIFY(!o.sozluk->notKaydet(IHLAS, QString(), a).isEmpty());
            const QString bAnahtari = o.sozluk->notKaydet(IHLAS, QString(), b);
            QVERIFY(!bAnahtari.isEmpty());
            QCOMPARE(o.sozluk->sozcukKimlikleri(IHLAS).value(u"notAnahtari"_s).toString(), bAnahtari);
            beklenen.prepend(a);
            beklenen.prepend(b);
        }
        QVERIFY(o.yerlesti());
        QStringList sira;
        for (const SozcukNotu& n : o.sozluk->ozet().notlar.value(IHLAS))
            sira << n.metin;
        QCOMPARE(sira, beklenen);
    }

    // Görev 9 N4 (dal sonu): kesin artan zaman yalnız aynı milisaniyedeki yığılmayı çözer. Sistem saati ileri sıçrayıp
    // düzeltilince bu oturumda sonra yazılan notlar ileri tarihle damgalanmaz (başka cihazların sonraki notlarının üstünde
    // "en yeni" sayılmaz).
    void saat_geri_donunce_notlar_ileri_tarih_almaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, YER);
        QVERIFY(o.yerlesti());
        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        auto saat = std::make_shared<qint64>(simdi + 365LL * 24 * 3600 * 1000);
        o.sozluk->sinamaSaat([saat] { return *saat; });
        QVERIFY(!o.sozluk->notKaydet(IHLAS, QString(), u"ileri"_s).isEmpty());
        *saat = simdi;   // saat düzeltildi
        QVERIFY(!o.sozluk->notKaydet(IHLAS, QString(), u"sonra"_s).isEmpty());
        QVERIFY(!o.sozluk->notKaydet(IHLAS, QString(), u"ayni ms"_s).isEmpty());
        QVERIFY(o.yerlesti());
        o.sozluk->sinamaSaat({});
        QHash<QString, qint64> zaman;
        for (const SozcukNotu& n : o.sozluk->ozet().notlar.value(IHLAS))
            zaman.insert(n.metin, n.guncelleme);
        QCOMPARE(zaman.value(u"sonra"_s), simdi);
        QCOMPARE(zaman.value(u"ayni ms"_s), simdi + 1);   // aynı milisaniyede: yine kesin artan
    }

    // Görev 9 düzeltme 3 (m1): kelime notu taslağının yazımı. Not gerçekten yazılınca taslak AYNI işlemde yerel depodan
    // ("taslak.kelime"nin `g` bölümü) düşer, sonuç taslakNotuBitti(kimlik, true); GUI'nin sonradan gelen bayat kopyası
    // yazılmaz. Reddedilen yazımda (sözcüğün kaydı yok) taslak yerel depoda kalır, sonuç false.
    void taslak_notu_yazilinca_ayni_islemde_duser_reddedilince_kalir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.sozluk->bakisKaydet(fikstur(u"bak-ihlas"_s), u"İhlâs"_s, YER);
        QVERIFY(o.yerlesti());
        QSignalSpy bitti(o.sozluk, &SozlukVekili::taslakNotuBitti);
        VeriServisi* s = o.veri->servis();
        const auto durum = [s] {
            std::optional<QString> d;
            QMetaObject::invokeMethod(s, [s, &d] { d = s->depo()->durum(u"taslak.kelime"_s); }, Qt::BlockingQueuedConnection);
            return d;
        };
        const QString ikisi = uR"({"g":{"k1":{"y":"t","s":"ihlas|694355","m":"yazılacak"},)"
                              uR"("k2":{"y":"t","s":"yok|1","m":"reddedilecek"}},"t":{"zaman|1":"kalan"}})"_s;
        o.veri->kelimeTaslaklariYaz(ikisi);
        QCOMPARE(durum(), std::optional<QString>(ikisi));
        QVERIFY(!o.sozluk->taslakNotuYaz(IHLAS, QString(), u"yazılacak"_s, u"k1"_s).isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(bitti.count(), 1, 5000);
        QCOMPARE(bitti.at(0), (QVariantList{u"k1"_s, true}));
        const QString birYok = uR"({"g":{"k2":{"m":"reddedilecek","s":"yok|1","y":"t"}},"t":{"zaman|1":"kalan"}})"_s;
        QCOMPARE(durum(), std::optional<QString>(birYok));
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).size(), 1);
        // GUI'nin sonucu duymadan yazdığı bayat kopya: yazılmış taslak geri gelmez.
        o.veri->kelimeTaslaklariYaz(ikisi);
        QCOMPARE(durum(), std::optional<QString>(birYok));
        // Reddedilen: kalır.
        QVERIFY(!o.sozluk->taslakNotuYaz(u"yok|1"_s, QString(), u"reddedilecek"_s, u"k2"_s).isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(bitti.count(), 2, 5000);
        QCOMPARE(bitti.at(1), (QVariantList{u"k2"_s, false}));
        QCOMPARE(durum(), std::optional<QString>(birYok));
        // Taslaksız not yazımı sonuç yaymaz.
        QVERIFY(!o.sozluk->notKaydet(IHLAS, QString(), u"düz not"_s).isEmpty());
        QVERIFY(o.yerlesti());
        QTest::qWait(100);
        QCOMPARE(bitti.count(), 2);
    }
};

QTEST_MAIN(TstSozlukVekili)
#include "tst_sozluk_vekili.moc"
