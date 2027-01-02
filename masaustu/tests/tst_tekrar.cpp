// Kelime kartlarının denetleyicisi (Tekrar sekmesi): sıra, basışlar, geri alma, gece yarısı, kaydetmeyen kip, eşitlemeden gelen
// kayıt, mana (önbellek, sunucu, çevrimdışı). Gerçek VeriVekili ve SozlukVekili (geçici dizin), sahte sözlük sunucusu; saat
// sınamanındır. Kuralın kendisi: tst_kelime_tekrar.

#include <QtTest>

#include <QElapsedTimer>
#include <QFile>
#include <QMutex>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <ctime>

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/SozlukServisi.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/TekrarDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/PencereSunumu.h"
#include "cekirdek/sozluk/SozlukOnbellegi.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SozlukTohumu.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;
using D = TekrarDenetleyici;
using Istek = SahteHttpSunucusu::Istek;
using Yanit = SahteHttpSunucusu::Yanit;

namespace {

const QString TEFEKKUR = u"tefekkur|700001"_s;
const QString IHLAS = u"ihlas|694355"_s;
const QString HIKMET = u"hikmet|"_s;
const QString SEBAT = u"|800001"_s;
const QString ZAMAN = u"zaman|900001"_s;

QByteArray kubbealti(const QString& id)
{
    return uR"({"id":"%1","baslik":"KUB %1","arapca":null,"gramer":null,"giris":null,)"
           uR"("anlamlar":[{"sira":1,"metin":"birinci: “örnek.”"},{"sira":2,"metin":"ikinci"},{"sira":3,"metin":"üçüncü"},)"
           uR"({"sira":4,"metin":"dördüncü"}],"url":"u"})"_s.arg(id).toUtf8();
}

using SakliCevaplar = QList<std::pair<QString, QByteArray>>;   // önbellek anahtarı, json

BakIstegi istek(const QString& cevre, const QString& soz)
{
    return bakIstegi(cevre, int(cevre.indexOf(soz)), soz);
}

// "baş kaldırmıştı"nın sunucudaki cevabı: BAŞ maddesi, içindeki deyimle (bicim "null": maddenin kendisi).
QByteArray deyimCevabi(const QByteArray& bas,
                       const QByteArray& bicim = R"({"baslik":"Baş kaldırmak","metin":"1. Düzene karşı ayaklanmak; 2. İşten başını kaldırmak"})")
{
    return "{" + bas + R"(,"tdv":null,"kubbealti":{"id":"739809","baslik":"BAŞ","giris":null,"anlamlar":[{"sira":1,"metin":"İnsan vücûdunun üst kısmı"}],"emin":true,"uyum":"uygun","anlam_sira":2,"bicim":)"
           + bicim + "}}";
}

struct Ortam {
    QTemporaryDir dizin;
    QMutex kilit;
    int kubDurum = 200;
    QByteArray tdv;   // doluysa /v1/tdv/<slug> yanıtı
    SahteHttpSunucusu sunucu{[this](const Istek& i) {
        QMutexLocker k(&kilit);
        if (i.yol.startsWith("/v1/kubbealti/") && kubDurum == 200)
            return Yanit{200, kubbealti(QString::fromUtf8(i.yol.mid(14)))};
        if (i.yol.startsWith("/v1/tdv/") && !tdv.isEmpty())
            return Yanit{200, tdv};
        return Yanit{kubDurum == 200 ? 404 : kubDurum, "{}"};
    }};
    bool cevrimdisi = false;
    QUrl adres = sunucu.adres();
    qint64 taban = gun(2026, 12, 4, 14);
    QElapsedTimer gecen;
    VeriVekili* veri = VeriVekili::ornek();
    SozlukVekili* sozluk = SozlukVekili::ornek();

    // Tohumdaki 5 sözcük de karttır ("zaman" Kubbealtı'sıyla); yeniler son bakışa göre ZAMAN, TEFEKKÜR, İHLÂS, HİKMET, SEBAT.
    bool baslat(const QList<TohumSozcuk>& t = kelimelerTohumu())
    {
        gecen.start();
        // Çift basış koruması sınamaların art arda basışlarını tutmasın: her soruşta bir süre geçmiş sayılır.
        TekrarDenetleyici::sinamaGecen([n = qint64(0)]() mutable { return n += TekrarDenetleyici::CIFT_BASIS_MS; });
        if (!tohumla(dizin.filePath(u"kelam.sqlite"_s), t))
            return false;
        sozluk->sinamaSaat([this] { return taban + gecen.elapsed(); });
        sozluk->adresAyarla([this] { return cevrimdisi ? QUrl(u"http://127.0.0.1:9/"_s) : adres; });
        sozluk->baslat(dizin.path());
        veri->baslat(dizin.path());
        return QTest::qWaitFor([this, n = t.size()] {
            return veri->hazir() && sozluk->ozetHazir() && sozluk->ozet().sozcukler.size() == n;
        }, 10000);
    }
    // baslat'tan önce: sözlük önbelleği.
    bool sakla(const SakliCevaplar& l)
    {
        SozlukOnbellegi onbellek(dizin.filePath(SozlukServisi::ONBELLEK_DOSYASI));
        if (!onbellek.ac())
            return false;
        for (const auto& [anahtar, json] : l)
            onbellek.yaz(anahtar, json, 1, false);
        return true;
    }
    bool yerlesti()
    {
        return QTest::qWaitFor([this] {
            return sozluk->bekleyenYazimSayisi() == 0 && sozluk->ozet().sonYazim == sozluk->yazimSayaci();
        }, 10000);
    }
    TekrarKaydi kayit(const QString& s) const { return sozluk->ozet().tekrarlar.value(s); }
    int maddeIstegi() const { return int(sunucu.istekler().size()); }
    ~Ortam()
    {
        TekrarDenetleyici::sinamaGecen({});
        veri->kaydetmeAyarla(true);
        sozluk->durdur();
        sozluk->adresAyarla({});
        veri->durdur();
        sozluk->sinamaSaat({});
    }
};

QString gosterilen(const D& d) { return d.kart().value(u"sozcuk"_s).toString(); }

QList<TohumSozcuk> yalniz(const QStringList& anahtarlar)
{
    QList<TohumSozcuk> l;
    for (const TohumSozcuk& t : kelimelerTohumu())
        if (anahtarlar.contains(t.anahtar()))
            l << t;
    return l;
}

} // namespace

class TstTekrar : public QObject {
    Q_OBJECT

private slots:
    void sira_ve_basislar()
    {
        Ortam o;
        QVERIFY(o.baslat());
        D d(o.sozluk, ortakKulliyat());
        QCOMPARE(d.durum(), D::Soru);
        QCOMPARE(d.bugun(), 5);
        QCOMPARE(gosterilen(d), ZAMAN);   // en son bakılan yeni
        QCOMPARE(d.kart().value(u"yeni"_s), true);
        QVERIFY(!d.bas(D::Biliyorum));    // cevap görülmeden değerlendirilmez
        QVERIFY(!d.bas(D::TekrarSor));
        QVERIFY(o.sozluk->ozet().tekrarlar.isEmpty());

        d.goster();
        QCOMPARE(d.durum(), D::Cevap);
        QVERIFY(d.bas(D::TekrarSor));
        QCOMPARE(d.basisMetni(), u"Bugün yeniden sorulacak"_s);
        QCOMPARE(d.bugun(), 5);           // bugün yine sorulacak
        QCOMPARE(gosterilen(d), TEFEKKUR);
        QCOMPARE(d.durum(), D::Soru);     // yeni kartın manası kapalı
        for (const QString& s : {TEFEKKUR, IHLAS, HIKMET, SEBAT}) {
            QCOMPARE(gosterilen(d), s);
            d.goster();
            QVERIFY(d.bas(D::Biliyorum));
            QCOMPARE(d.basisMetni(), u"Yarın yeniden sorulacak"_s);
        }
        QCOMPARE(d.bugun(), 1);
        QCOMPARE(gosterilen(d), ZAMAN);   // "Tekrar sor" denen sona kaldı
        QCOMPARE(d.kart().value(u"yeni"_s), false);
        d.goster();
        QVERIFY(d.bas(D::TekrarSor));     // tek kart: yeniden, kapalı olarak
        QCOMPARE(gosterilen(d), ZAMAN);
        QCOMPARE(d.durum(), D::Soru);
        d.goster();
        QVERIFY(d.bas(D::Biliyorum));
        QCOMPARE(d.durum(), D::Bitti);
        QCOMPARE(d.bugun(), 0);
        QCOMPARE(d.yarin(), 5);
        QVERIFY(d.kart().isEmpty());
        QVERIFY(!d.bas(D::Biliyorum));
        QVERIFY(o.yerlesti());
        QCOMPARE(d.durum(), D::Bitti);
        QCOMPARE(o.kayit(ZAMAN).sayi, 3);
        QCOMPARE(o.kayit(ZAMAN).basamak, 1);
    }

    // Kart açmak ve basmak bakış, açılış ve sözcük kaydını değiştirmez.
    void bakis_ve_acilis_saymaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const SozlukOzeti once = o.sozluk->ozet();
        D d(o.sozluk, ortakKulliyat());
        for (int i = 0; i < 5; ++i) {
            d.goster();
            QTRY_VERIFY(d.manaDurumu() != D::ManaYukleniyor);
            QVERIFY(d.bas(D::Biliyorum));
        }
        QVERIFY(o.yerlesti());
        const SozlukOzeti& son = o.sozluk->ozet();
        QVERIFY(son.sozcukler == once.sozcukler);
        QVERIFY(son.bakislar == once.bakislar);
        QVERIFY(son.acilislar == once.acilislar);
        QVERIFY(son.gizliler == once.gizliler);
    }

    void cumle_son_bakistan()
    {
        Ortam o;
        QVERIFY(o.baslat(yalniz({TEFEKKUR})));
        D d(o.sozluk, ortakKulliyat());
        const QVariantMap k = d.kart();
        QCOMPARE(k.value(u"baslik"_s), u"tefekkür"_s);
        QCOMPARE(k.value(u"once"_s), u"bir saat "_s);
        QCOMPARE(k.value(u"kelime"_s), u"tefekkür"_s);
        QCOMPARE(k.value(u"sonra"_s), u" bir sene ibadetten hayırlıdır denildi"_s);
        QTRY_VERIFY(!d.kart().value(u"kaynak"_s).toString().isEmpty());
        // Kelimeye yeniden bakılınca cümle onunki olur; gösterilen kart yerinde.
        d.goster();
        BakSonucu r;
        r.kelime = u"tefekkür"_s;
        r.tdv = TdvOzet{};
        r.tdv->id = u"tefekkur"_s;
        r.tdv->baslik = u"TEFEKKÜR"_s;
        r.kubbealti = KubbealtiOzet{};
        r.kubbealti->id = u"700001"_s;
        o.sozluk->bakisKaydet(r, u"tefekkür"_s, BakisYeri{TOHUM_KITABI, 0, 7, {}, u"yeni tefekkür yeri"_s});
        QCOMPARE(d.kart().value(u"once"_s), u"yeni "_s);
        QCOMPARE(d.durum(), D::Cevap);
    }

    void geri_al()
    {
        Ortam o;
        QVERIFY(o.baslat());
        D d(o.sozluk, ortakKulliyat());
        QVERIFY(!d.geriAlinabilir());
        QVERIFY(!d.geriAl());
        d.goster();
        QVERIFY(d.bas(D::Biliyorum));
        QCOMPARE(gosterilen(d), TEFEKKUR);
        QVERIFY(d.geriAlinabilir());
        QVERIFY(o.yerlesti());
        QVERIFY(d.geriAlinabilir());   // depodan gelen özet aynı kayıt
        QVERIFY(d.geriAl());
        QCOMPARE(gosterilen(d), ZAMAN);
        QCOMPARE(d.durum(), D::Cevap);   // okur manayı görmüştü
        QCOMPARE(d.kart().value(u"yeni"_s), true);
        QCOMPARE(d.bugun(), 5);
        QVERIFY(!d.geriAlinabilir());    // bir adım
        QVERIFY(!d.geriAl());
        QVERIFY(o.yerlesti());
        QCOMPARE(o.kayit(ZAMAN), TekrarKaydi{});

        // "Bu kelimeyi sorma" cevap görülmeden de; o da geri alınır.
        QVERIFY(d.bas(D::Sorma));
        QCOMPARE(d.basisMetni(), u"Bu kelime artık sorulmayacak"_s);
        QCOMPARE(d.bugun(), 4);
        QCOMPARE(d.sozcukBilgisi(ZAMAN).value(u"kartVar"_s), false);
        QCOMPARE(gosterilen(d), TEFEKKUR);
        QVERIFY(d.bas(D::Sorma));
        QVERIFY(d.geriAl());
        QCOMPARE(gosterilen(d), TEFEKKUR);   // yalnız son basış
        QCOMPARE(d.durum(), D::Soru);        // manayı görmeden basılmıştı
        QVERIFY(o.kayit(ZAMAN).kapali);
    }

    // Gösterilen kart eşitlemede yerinde durur; başka cihazda bitirilirse sonrakine geçilir ve eski basış geri alınmaz.
    void baska_cihazdan_gelen()
    {
        Ortam o;
        QVERIFY(o.baslat());
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QVERIFY(d.bas(D::Biliyorum));
        QCOMPARE(gosterilen(d), TEFEKKUR);
        d.goster();
        // Başka cihaz: İHLÂS'ı bitirdi, ZAMAN'ı da ilerletti (aynı yoldan yazılmış gibi).
        QVERIFY(o.sozluk->tekrarBas(IHLAS, kelime_tekrar::Dugme::Biliyorum));
        QCOMPARE(gosterilen(d), TEFEKKUR);
        QCOMPARE(d.durum(), D::Cevap);
        QCOMPARE(d.bugun(), 3);
        QVERIFY(d.geriAlinabilir());
        QVERIFY(o.sozluk->tekrarBas(ZAMAN, kelime_tekrar::Dugme::Biliyorum));
        QVERIFY(!d.geriAlinabilir());
        QVERIFY(!d.geriAl());
        QCOMPARE(o.kayit(ZAMAN).basamak, 2);
        QVERIFY(o.sozluk->tekrarBas(TEFEKKUR, kelime_tekrar::Dugme::Biliyorum));
        QCOMPARE(gosterilen(d), HIKMET);
        QCOMPARE(d.durum(), D::Soru);
    }

    // Ekran açıkken gece yarısı: "Bugünlük bitti" kendiliğinden yeni günün kartlarına döner.
    void gece_yarisi_acik_ekranda()
    {
        Ortam o;
        o.taban = gun(2026, 12, 5, 0) - 1500;
        QList<TohumSozcuk> t = yalniz({TEFEKKUR, IHLAS});
        t[0].tekrar = TekrarKaydi{1, gun(2026, 12, 5, 0), gun(2026, 12, 4), gun(2026, 12, 4), 1, false};
        t[1].tekrar = TekrarKaydi{2, gun(2026, 12, 7, 0), gun(2026, 12, 3), gun(2026, 12, 4), 2, false};
        QVERIFY(o.baslat(t));
        o.taban = gun(2026, 12, 5, 0) - 4000 - o.gecen.elapsed();
        D d(o.sozluk, ortakKulliyat());
        QCOMPARE(d.durum(), D::Bitti);
        QCOMPARE(d.bugun(), 0);
        QCOMPARE(d.yarin(), 1);
        QCOMPARE(d.sozcukBilgisi(TEFEKKUR).value(u"metin"_s), u"Yarın sorulacak"_s);
        QCOMPARE(d.sozcukBilgisi(IHLAS).value(u"metin"_s), u"3 gün sonra sorulacak"_s);
        QSignalSpy degisti(&d, &D::degisti);
        QTRY_COMPARE_WITH_TIMEOUT(d.durum(), D::Soru, 20000);
        QVERIFY(degisti.count() > 0);
        QCOMPARE(gosterilen(d), TEFEKKUR);
        QCOMPARE(d.bugun(), 1);
        QCOMPARE(d.sozcukBilgisi(TEFEKKUR).value(u"metin"_s), u"Bugün sorulacak"_s);
        QCOMPARE(d.sozcukBilgisi(IHLAS).value(u"metin"_s), u"2 gün sonra sorulacak"_s);
    }

    // Gün, bilgisayarın yerel saatinindir; Qt dilimin adını bulamasa da (/etc/localtime bağ değil düz dosya, ya da hiç yok).
    // Orada QTimeZone::systemTimeZone() geçersiz ya da "UTC+00:00:01" döner; burada dilim adsız, dosya yoluyla verilir.
    void gun_dilimin_adi_bilinmeden()
    {
        const QByteArray dosya = "/usr/share/zoneinfo/Europe/Istanbul";
        if (!QFile::exists(QString::fromLatin1(dosya)))
            QSKIP("Saat dilimi verisi yok");
        const bool vardi = qEnvironmentVariableIsSet("TZ");
        const QByteArray eski = qgetenv("TZ");
        qputenv("TZ", dosya);
        tzset();
        const auto geri = qScopeGuard([&] {
            vardi ? qputenv("TZ", eski) : qunsetenv("TZ");
            tzset();
        });
        const auto utc = [](int g, int saat, int dakika = 0) {
            return QDateTime(QDate(2026, 12, g), QTime(saat, dakika), QTimeZone::UTC).toMSecsSinceEpoch();
        };
        QCOMPARE(gun(2026, 12, 5, 0), utc(4, 21));   // yerel saat gerçekten İstanbul'un

        Ortam o;
        o.taban = utc(4, 22, 30);   // İstanbul'da 5 Aralık 01.30, UTC'de daha 4 Aralık
        QList<TohumSozcuk> t = yalniz({TEFEKKUR, IHLAS});
        t[0].tekrar = TekrarKaydi{1, utc(4, 21), utc(3, 12), utc(3, 12), 1, false};   // vadesi 5 Aralık
        t[1].tekrar = TekrarKaydi{1, utc(5, 21), utc(4, 21), utc(4, 21), 1, false};   // vadesi 6 Aralık
        QVERIFY(o.baslat(t));
        D d(o.sozluk, ortakKulliyat());
        QCOMPARE(d.bugun(), 1);
        QCOMPARE(d.yarin(), 2);
        QCOMPARE(gosterilen(d), TEFEKKUR);
        QCOMPARE(d.sozcukBilgisi(TEFEKKUR).value(u"metin"_s), u"Bugün sorulacak"_s);
        QCOMPARE(d.sozcukBilgisi(IHLAS).value(u"metin"_s), u"Yarın sorulacak"_s);
        d.goster();
        QVERIFY(d.bas(D::Biliyorum));   // ikinci basamak: 3 gün sonra, 8 Aralık
        QCOMPARE(d.basisMetni(), u"3 gün sonra yeniden sorulacak"_s);
        QCOMPARE(o.kayit(TEFEKKUR).vade, utc(7, 21));   // ekrandaki özet
        QVERIFY(o.yerlesti());
        QCOMPARE(o.kayit(TEFEKKUR).vade, utc(7, 21));   // depoya yazılan
    }

    void bos_ve_bitti()
    {
        {
            Ortam o;
            QVERIFY(o.baslat({}));
            D d(o.sozluk, ortakKulliyat());
            QCOMPARE(d.durum(), D::Bos);
            QCOMPARE(d.bugun(), 0);
        }
        {
            Ortam o;   // yalnız ilgili TDV maddeli kelime: kart yok
            QList<TohumSozcuk> t = yalniz({ZAMAN});
            t[0].kubbealtiId.clear();
            QVERIFY(o.baslat(t));
            D d(o.sozluk, ortakKulliyat());
            QCOMPARE(d.durum(), D::Bos);
            const QVariantMap b = d.sozcukBilgisi(u"zaman|"_s);
            QCOMPARE(b.value(u"kartVar"_s), false);
            QCOMPARE(b.value(u"metin"_s), u"Sözlükte kendi maddesi yok; kartı sorulmaz"_s);
            QVERIFY(!d.sozcugeBas(u"zaman|"_s, D::Biliyorum));
        }
        {
            Ortam o;   // tek kart kapatılmış: bugün iş yok, "kartlar burada birikecek" denmez
            QList<TohumSozcuk> t = yalniz({SEBAT});
            t[0].tekrar = TekrarKaydi{0, 0, 0, 0, 0, true};
            QVERIFY(o.baslat(t));
            D d(o.sozluk, ortakKulliyat());
            QCOMPARE(d.durum(), D::Bitti);
            QCOMPARE(d.yarin(), 0);
        }
    }

    // Kelimelerim'deki sağ kartın düğmeleri: aynı kural, gösterilen kart değişmez, geri alınca da.
    void sagdaki_dugmeler()
    {
        Ortam o;
        QVERIFY(o.baslat());
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QCOMPARE(gosterilen(d), ZAMAN);
        QCOMPARE(d.sozcukBilgisi(SEBAT).value(u"metin"_s), u"Yeni kelime"_s);
        QVERIFY(d.sozcugeBas(SEBAT, D::Biliyorum));
        QCOMPARE(o.kayit(SEBAT).basamak, 1);
        QCOMPARE(d.sozcukBilgisi(SEBAT).value(u"metin"_s), u"Yarın sorulacak"_s);
        QCOMPARE(d.bugun(), 4);
        QCOMPARE(gosterilen(d), ZAMAN);
        QCOMPARE(d.durum(), D::Cevap);
        QVERIFY(d.sozcugeBas(SEBAT, D::Biliyorum));
        QCOMPARE(d.basisMetni(), u"3 gün sonra yeniden sorulacak"_s);
        QVERIFY(d.geriAl());
        QCOMPARE(o.kayit(SEBAT).basamak, 1);
        QCOMPARE(gosterilen(d), ZAMAN);
        QVERIFY(!d.sozcugeBas(u"yok|"_s, D::Biliyorum));
        QVERIFY(!d.sozcugeBas({}, D::Biliyorum));
        // Gösterilen karta sağdan basılırsa sıradan çıkar.
        QVERIFY(d.sozcugeBas(ZAMAN, D::Biliyorum));
        QCOMPARE(gosterilen(d), TEFEKKUR);
    }

    // Kart geldikten, mana açıldıktan ya da sağdaki karta basıldıktan sonraki 300 ms içinde basış yok sayılır.
    void cift_basis()
    {
        Ortam o;
        QVERIFY(o.baslat());
        qint64 an = 10000;
        TekrarDenetleyici::sinamaGecen([&an] { return an; });
        D d(o.sozluk, ortakKulliyat());
        an += D::CIFT_BASIS_MS;
        QVERIFY(d.bas(D::Sorma));
        QCOMPARE(gosterilen(d), TEFEKKUR);
        an += D::CIFT_BASIS_MS - 1;
        QVERIFY(!d.bas(D::Sorma));
        d.goster();
        QCOMPARE(d.durum(), D::Soru);
        an += 1;
        d.goster();
        QCOMPARE(d.durum(), D::Cevap);
        QVERIFY(!d.bas(D::Biliyorum));
        an += D::CIFT_BASIS_MS;
        QVERIFY(d.bas(D::Biliyorum));
        QCOMPARE(d.bugun(), 3);
        QVERIFY(d.geriAl());                 // geri gelen kart da yeni gelmiş sayılır
        QVERIFY(!d.bas(D::Biliyorum));
        QCOMPARE(d.durum(), D::Cevap);
        // Sağdaki kart.
        QVERIFY(d.sozcugeBas(SEBAT, D::Biliyorum));
        QVERIFY(!d.sozcugeBas(SEBAT, D::Biliyorum));
        QCOMPARE(o.kayit(SEBAT).sayi, 1);
        an += D::CIFT_BASIS_MS;
        QVERIFY(d.sozcugeBas(SEBAT, D::Biliyorum));
    }

    // Kapatılan kelime yeniden açılır: yalnız kapali değişir, kart kaldığı yerden sürer.
    void yeniden_sor()
    {
        Ortam o;
        QVERIFY(o.baslat());
        D d(o.sozluk, ortakKulliyat());
        QVERIFY(!d.sozcugeBas(SEBAT, D::YenidenSor));   // kapatılmamış
        QVERIFY(d.sozcugeBas(SEBAT, D::Biliyorum));
        const TekrarKaydi once = o.kayit(SEBAT);
        QVERIFY(d.sozcugeBas(SEBAT, D::Sorma));
        QCOMPARE(d.sozcukBilgisi(SEBAT).value(u"kapali"_s), true);
        QCOMPARE(d.sozcukBilgisi(SEBAT).value(u"kartVar"_s), false);
        QVERIFY(!d.sozcugeBas(SEBAT, D::Biliyorum));
        QVERIFY(d.sozcugeBas(SEBAT, D::YenidenSor));
        QCOMPARE(d.basisMetni(), u"Bu kelime yeniden sorulacak"_s);
        QCOMPARE(o.kayit(SEBAT), once);
        QCOMPARE(d.sozcukBilgisi(SEBAT).value(u"kapali"_s), false);
        QCOMPARE(d.sozcukBilgisi(SEBAT).value(u"metin"_s), u"Yarın sorulacak"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.kayit(SEBAT), once);
        QVERIFY(d.geriAl());
        QVERIFY(o.kayit(SEBAT).kapali);
        // Hiç sorulmamış kelime yeni kart olarak bugünün sırasına döner.
        const int bugun = d.bugun();
        QVERIFY(d.bas(D::Sorma));
        QCOMPARE(d.bugun(), bugun - 1);
        QVERIFY(d.sozcugeBas(ZAMAN, D::YenidenSor));
        QCOMPARE(d.bugun(), bugun);
        QCOMPARE(d.sozcukBilgisi(ZAMAN).value(u"metin"_s), u"Yeni kelime"_s);
        o.veri->kaydetmeAyarla(false);
        QVERIFY(d.sozcukBilgisi(ZAMAN).value(u"kartVar"_s).toBool());
        QVERIFY(!d.sozcugeBas(SEBAT, D::YenidenSor));
    }

    void kaydetmeyen_kipte_yazilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.veri->kaydetmeAyarla(false);
        D d(o.sozluk, ortakKulliyat());
        const quint64 yazim = o.sozluk->yazimSayaci();
        d.goster();                      // mana yine açılır
        QCOMPARE(d.durum(), D::Cevap);
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        for (const D::Dugme b : {D::TekrarSor, D::Biliyorum, D::Sorma})
            QVERIFY(!d.bas(b));
        QVERIFY(!d.sozcugeBas(IHLAS, D::Biliyorum));
        QCOMPARE(gosterilen(d), ZAMAN);
        QCOMPARE(o.sozluk->yazimSayaci(), yazim);
        o.veri->kaydetmeAyarla(true);
        QVERIFY(d.bas(D::Biliyorum));
        o.veri->kaydetmeAyarla(false);
        QVERIFY(!d.geriAl());
        QVERIFY(d.geriAlinabilir());     // kaydetmeye dönünce alınabilir
    }

    // Kubbealtı'nın bütün anlamları, sonra TDV'nin tanımı; metin sözlükteki gibi.
    void mana_aynen()
    {
        Ortam o;
        QVERIFY(o.baslat(yalniz({TEFEKKUR})));
        D d(o.sozluk, ortakKulliyat());
        QTest::qWait(100);
        QCOMPARE(o.maddeIstegi(), 0);    // mana gösterilmeden ağa çıkılmaz
        QCOMPARE(d.manaDurumu(), D::ManaYukleniyor);
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QCOMPARE(d.mana().size(), 2);
        const QVariantMap kub = d.mana().at(0).toMap(), tdv = d.mana().at(1).toMap();
        QCOMPARE(kub.value(u"tur"_s), u"kubbealti"_s);
        QCOMPARE(kub.value(u"etiket"_s), u"KUBBEALTI · KUB 700001"_s);
        QCOMPARE(kub.value(u"anlamlar"_s).toStringList(),
                 (QStringList{u"1. birinci: “örnek.”"_s, u"2. ikinci"_s, u"3. üçüncü"_s, u"4. dördüncü"_s}));
        QCOMPARE(tdv.value(u"tur"_s), u"tdv"_s);
        QCOMPARE(tdv.value(u"etiket"_s), u"TDV · TEFEKKÜR"_s);
        QCOMPARE(tdv.value(u"metin"_s), u"Bir konu üzerinde derinlemesine düşünme."_s);
        QCOMPARE(kub.value(u"sayi"_s).toInt() + tdv.value(u"sayi"_s).toInt(), 0);   // açılış sayısı yazılmaz
    }

    // İlgili maddenin tanımı kelimenin manası değildir; listeden çıkarılan madde de gösterilmez.
    void mana_yalniz_kendi_maddesinden()
    {
        for (const bool ilgili : {true, false}) {
            Ortam o;
            QList<TohumSozcuk> t = yalniz({TEFEKKUR});
            if (ilgili)
                t[0].tdvTur = TUR_ILGILI;
            else
                t[0].gizli = true;
            QVERIFY(o.baslat(t));
            D d(o.sozluk, ortakKulliyat());
            d.goster();
            QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
            QCOMPARE(d.mana().size(), 1);
            QCOMPARE(d.mana().at(0).toMap().value(u"tur"_s), u"kubbealti"_s);
        }
    }

    // Maddenin içindeki deyim (telefonla aynı örnekler): kartın cümlesinin saklı cevabındaki deyimin kendi manası; o yoksa başka
    // cümlelerin cevapları, hepsi aynı deyimi veriyorsa; yoksa nerede geçtiği. Maddenin öbür anlamları, madde önbellekte olsa da,
    // deyimin manası diye yazılmaz. Sunucuya gidilmez.
    void mana_madde_ici_deyim_data()
    {
        QTest::addColumn<SakliCevaplar>("cevaplar");
        QTest::addColumn<QString>("bakilan");
        QTest::addColumn<QStringList>("anlamlar");   // boş: "Bu söz BAŞ maddesinin içinde geçiyor."
        const QString cevre = deyimTohumu().bakislar.first().cevreMetin, obek = u"baş kaldırmıştı"_s, kelime = u"kaldırmıştı"_s;
        const QString cumlede = ifadeAnahtari(istek(cevre, obek)), baskaCumlede = u"ifade2|baş kaldırmıştı|dün|yine"_s;
        const QByteArray OBEK = R"("ifade":"baş kaldırmıştı","durum":"madde")", AYRI = R"({"baslik":"Baş kaldırmak","metin":"Başka mana"})";
        const QStringList deyim{u"Baş kaldırmak: 1. Düzene karşı ayaklanmak; 2. İşten başını kaldırmak"_s};
        QTest::newRow("ifade cevabı") << SakliCevaplar{{cumlede, deyimCevabi(OBEK)}} << obek << deyim;
        QTest::newRow("önceki sürümün ifade cevabı") << SakliCevaplar{{ifadeAnahtari(istek(cevre, obek), u""), deyimCevabi(OBEK)}} << obek << deyim;
        QTest::newRow("bak cevabı, kelimenin maddesi yok")
            << SakliCevaplar{{bakAnahtari(istek(cevre, kelime)), deyimCevabi(R"("kelime":"kaldırmıştı","ifade":"baş kaldırmıştı","yontem":"yz")")}} << kelime << deyim;
        QTest::newRow("kartın cümlesininki önce") << SakliCevaplar{{cumlede, deyimCevabi(OBEK)}, {baskaCumlede, deyimCevabi(OBEK, AYRI)}} << obek << deyim;
        QTest::newRow("başka cümlelerde, hepsi aynı deyim")
            << SakliCevaplar{{baskaCumlede, deyimCevabi(OBEK)}, {u"ifade2|baş kaldırmıştı||"_s, deyimCevabi(OBEK)}} << obek << deyim;
        QTest::newRow("başka cümlelerde ayrı deyimler")
            << SakliCevaplar{{baskaCumlede, deyimCevabi(OBEK)}, {u"ifade2|baş kaldırmıştı||"_s, deyimCevabi(OBEK, AYRI)}} << obek << QStringList();
        QTest::newRow("başka cümlelerde, birinde anlamı başka")
            << SakliCevaplar{{baskaCumlede, deyimCevabi(OBEK)}, {u"ifade2|baş kaldırmıştı||"_s, deyimCevabi(OBEK).replace("uygun", "baska")}} << obek << QStringList();
        QTest::newRow("başka cümlede, kelimeye bakılırken")
            << SakliCevaplar{{bakAnahtari(istek(u"dün baş kaldırmıştı"_s, kelime)), deyimCevabi(R"("kelime":"kaldırmıştı","ifade":"baş kaldırmıştı")")}} << obek << deyim;
        QTest::newRow("başka cümlede deyim değil") << SakliCevaplar{{baskaCumlede, deyimCevabi(OBEK, "null")}} << obek << QStringList();
        QTest::newRow("anlamı başka") << SakliCevaplar{{cumlede, deyimCevabi(OBEK).replace("uygun", "baska")}} << obek << QStringList();
        QTest::newRow("saklı cevap yok") << SakliCevaplar{} << obek << QStringList();
        QTest::newRow("saklı cevap başka sözün") << SakliCevaplar{{u"ifade2|baş kesmek||"_s, deyimCevabi(R"("ifade":"baş kesmek","durum":"madde")")}} << obek << QStringList();
    }
    void mana_madde_ici_deyim()
    {
        QFETCH(SakliCevaplar, cevaplar);
        QFETCH(QString, bakilan);
        QFETCH(QStringList, anlamlar);
        for (const bool eskiKayit : {false, true}) {   // eski sürüm bütünün TDV'siyle birlikte yazardı: TDV kendi manasıdır
            Ortam o;
            TohumSozcuk t = deyimTohumu();
            t.bakislar[0].katliYazilis = katliAnahtar(bakilan);
            if (eskiKayit) {
                t.tdvId = u"t"_s;
                t.tdvBaslik = u"T"_s;
                t.tdvTanim = u"tanım"_s;
            }
            QVERIFY(o.sakla(SakliCevaplar{{u"kub|739809"_s, kubbealti(u"739809"_s)}} + cevaplar));
            QVERIFY(o.baslat({t}));
            D d(o.sozluk, ortakKulliyat());
            QCOMPARE(d.kart().value(u"baslik"_s).toString(), u"BAŞ"_s);
            QCOMPARE(d.kart().value(u"kelime"_s).toString(), bakilan);
            d.goster();
            QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
            QCOMPARE(d.mana().size(), eskiKayit ? 2 : 1);
            const QVariantMap kub = d.mana().at(0).toMap();
            QCOMPARE(kub.value(u"tur"_s), u"kubbealti"_s);
            QCOMPARE(kub.value(u"etiket"_s), u"KUBBEALTI · BAŞ"_s);
            QCOMPARE(kub.value(u"anlamlar"_s).toStringList(), anlamlar);
            QCOMPARE(kub.value(u"metin"_s).toString(), anlamlar.isEmpty() ? u"Bu söz BAŞ maddesinin içinde geçiyor."_s : QString());
            QCOMPARE(kub.value(u"site"_s).toString(), anlamlar.isEmpty() ? u"kubbealti"_s : QString());
            QCOMPARE(kub.value(u"maddeId"_s).toString(), anlamlar.isEmpty() ? u"739809"_s : QString());
            if (eskiKayit)
                QCOMPARE(d.mana().at(1).toMap().value(u"metin"_s), u"tanım"_s);
            QCOMPARE(o.maddeIstegi(), 0);
        }
    }

    // Kartın sözü maddenin kendisiyse bütün anlamları: başlığın (bitişik de olsa) yazılışı, tireli tek kelime, deyimin içinde basılmış
    // ama maddesi kendisi olan kelime, kartın cümlesindeki cevabı deyim demeyen öbek, başka cümlede deyimin içinde basılmış kelime.
    void mana_deyim_degilse_maddenin_anlamlari()
    {
        struct Vaka { QString baslik, cevre, bakilan; SakliCevaplar cevaplar; };
        const QString ravza = u"o gün Ravza-i mutahhara açıktı"_s, bas = u"zulme baş kaldırmıştı"_s;
        for (const Vaka& v : {Vaka{u"HOŞGÖRÜ – HOŞ GÖRÜ"_s, u"ona hoş görü gösterdi"_s, u"hoş görü"_s, {}},
                              Vaka{u"MECLİSİMEB’ÛSAN"_s, u"bugün Meclis-i meb’ûsan toplandı"_s, u"Meclis-i meb’ûsan"_s, {}},
                              Vaka{u"RAVZA"_s, ravza, u"Ravza-i"_s, {}},
                              Vaka{u"BAŞ"_s, bas, u"baş"_s, {{bakAnahtari(istek(bas, u"baş"_s)),
                                   deyimCevabi(R"("kelime":"baş","ifade":"baş kaldırmıştı","kelime_maddeleri":[{"soz":"baş","tdv":null,"kubbealti":{"id":"739809","baslik":"BAŞ","giris":"g","emin":true}}])")}}},
                              Vaka{u"RAVZA"_s, ravza, u"Ravza-i mutahhara"_s, {{ifadeAnahtari(istek(ravza, u"Ravza-i mutahhara"_s)),
                                   deyimCevabi(R"("ifade":"Ravza-i mutahhara","durum":"madde")", "null")}}},
                              Vaka{u"SÖZ"_s, u"bir söz söyledi"_s, u"söz"_s, {{bakAnahtari(istek(u"sonunda söz aldı"_s, u"söz"_s)),
                                   deyimCevabi(R"("kelime":"söz","ifade":"söz aldı","yontem":"yz")", R"({"baslik":"Söz almak","metin":"Konuşmak için izin almak"})")}}}}) {
            Ortam o;
            TohumSozcuk t = deyimTohumu();
            t.gorunen = v.baslik;
            t.bakislar = {{v.cevre, katliAnahtar(v.bakilan)}};
            QVERIFY(o.sakla(SakliCevaplar{{u"kub|739809"_s, kubbealti(u"739809"_s)}} + v.cevaplar));
            QVERIFY(o.baslat({t}));
            D d(o.sozluk, ortakKulliyat());
            d.goster();
            QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
            QCOMPARE(d.mana().size(), 1);
            QVERIFY2(d.mana().at(0).toMap().value(u"anlamlar"_s).toStringList().size() == 4, qPrintable(v.bakilan));
        }
        // Aynı cevap, kartın cümlesi onunki: yalnız Söz almak.
        Ortam o;
        TohumSozcuk t = deyimTohumu();
        t.gorunen = u"SÖZ"_s;
        t.bakislar = {{u"sonunda söz aldı"_s, u"söz"_s}};
        QVERIFY(o.sakla({{bakAnahtari(istek(u"sonunda söz aldı"_s, u"söz"_s)),
                          deyimCevabi(R"("kelime":"söz","ifade":"söz aldı","yontem":"yz")", R"({"baslik":"Söz almak","metin":"Konuşmak için izin almak"})")}}));
        QVERIFY(o.baslat({t}));
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QCOMPARE(d.mana().at(0).toMap().value(u"anlamlar"_s).toStringList(), QStringList{u"Söz almak: Konuşmak için izin almak"_s});
    }

    // Saklı cevabın cümlesi kartınki mi (telefonla aynı örnekler): çevreler uçlarından ayrı kesilmiş olabilir, ortak kısımları tutmalıdır.
    void mana_ayni_cumle()
    {
        const QString kelime = u"kaldırdı"_s, sol = u"Köyün ihtiyarları o sabah meydanda toplandı ve sonunda "_s,
                      sag = u" diye konuştular; kimse de onlara karşı çıkmadı o gün."_s;
        const auto anahtar = [&](const QString& cumle) { return bakAnahtari(istek(cumle, kelime)); };
        struct Vaka { QString sakli, kart; bool ayni; };
        for (const Vaka& v : {Vaka{anahtar(sol + kelime + sag), sol.right(32) + kelime + sag.left(32), true},
                              Vaka{anahtar(sol + kelime + sag), u"Çocuk ağacın altındaki taşı yavaşça "_s + kelime + sag.left(32), false},
                              Vaka{anahtar(kelime + sag), u"önceki paragrafın sonu.\n"_s + kelime + sag.left(32), true},
                              Vaka{anahtar(kelime + u" o."_s), u"Taşı yerinden "_s + kelime + u" o. Sonra gitti."_s, false},
                              Vaka{anahtar(u"sonunda "_s + kelime + u" aldı"_s), u"sonunda "_s + kelime + u" söyledi"_s, false},
                              Vaka{anahtar(kelime), kelime, false},   // çevresi olmayan bakış cümlesini söylemez
                              Vaka{darBakAnahtari(istek(u"sonunda "_s + kelime + u" aldı"_s, kelime), ESKI_BAKIS_SURUMU), u"sonunda "_s + kelime + u" aldı"_s, false}}) {
            Ortam o;
            TohumSozcuk t = deyimTohumu();
            t.bakislar = {{v.kart, katliAnahtar(kelime)}};
            QVERIFY(o.sakla({{u"kub|739809"_s, kubbealti(u"739809"_s)}, {v.sakli, deyimCevabi(R"("kelime":"kaldırdı","ifade":"baş kaldırdı","yontem":"yz")")}}));
            QVERIFY(o.baslat({t}));
            D d(o.sozluk, ortakKulliyat());
            d.goster();
            QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
            QVERIFY2((d.mana().at(0).toMap().value(u"anlamlar"_s).toStringList().size() == (v.ayni ? 1 : 4)), qPrintable(v.sakli + u" / "_s + v.kart));
        }
    }

    // Söz cümlede iki kez geçiyor, basılan paragraf başına yakın: solunda 60 harf yok, basılan yeri sağındaki 60 harf söyler.
    void mana_iki_gecisten_basilanin()
    {
        const QString kelime = u"söz"_s, sol = u"Toplantıda "_s,
                      sag = u" aldı; uzun uzun konuştu, sonra da bize söz verdi ve herkesin önünde bunu yineledi."_s;
        Ortam o;
        TohumSozcuk t = deyimTohumu();
        t.gorunen = u"SÖZ"_s;
        t.bakislar = {{sol + kelime + sag.left(60), kelime}};
        QVERIFY(o.sakla({{u"kub|739809"_s, kubbealti(u"739809"_s)}, {bakAnahtari(istek(sol + kelime + sag, kelime)),
                          deyimCevabi(R"("kelime":"söz","ifade":"söz aldı","yontem":"yz")", R"({"baslik":"Söz almak","metin":"Konuşmak için izin almak"})")}}));
        QVERIFY(o.baslat({t}));
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QCOMPARE(d.mana().at(0).toMap().value(u"anlamlar"_s).toStringList(), QStringList{u"Söz almak: Konuşmak için izin almak"_s});
    }

    // Saklı cevap yoksa ölçüt yazılıştır (telefonla aynı örnekler): söz çok kelimeli, başlığın bütün yazılışları tek kelime, söz o başlık değil.
    void kart_sozu_deyim_olabilir()
    {
        for (const auto& [baslik, soz, olabilir] :
             {std::tuple{u"BAŞ"_s, u"baş kaldırmıştı"_s, true}, {u"MUTAHHAR (Ar.)"_s, u"Ravza-i mutahhara"_s, true},
              {u"HİLİM – HİLM"_s, u"hilm sahibi"_s, true}, {u"HOŞGÖRÜ – HOŞ GÖRÜ"_s, u"hoş görü sahibi"_s, false}, {u"BAŞ"_s, u"başını"_s, false},
              {u"RAVZA"_s, u"Ravza-i"_s, false}, {u"HAK"_s, u"el-Hakk"_s, false}, {u"LİSÂN-I HÂL"_s, u"lisan-ı hâl ile"_s, false},
              {u"MECLİSİMEB’ÛSAN"_s, u"Meclis-i meb’ûsan"_s, false}, {u"BAŞ"_s, QString(), false}}) {
            Bakis b;
            b.cevreMetin = u"o gün "_s + soz + u" dedi"_s;
            b.katliYazilis = katliAnahtar(soz);
            QVERIFY2(kelam::kartSozu(b, baslik).deyimOlabilir == olabilir, qPrintable(baslik + u" / "_s + soz));
        }
    }

    // Cümle son bakışındır: kart açıkken aynı maddeye kelimenin kendisiyle bakılınca (başka cihazdan da) mana da onunki olur.
    void mana_son_bakisin_sozunun()
    {
        Ortam o;
        QVERIFY(o.baslat({deyimTohumu()}));
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QVERIFY(d.mana().at(0).toMap().value(u"anlamlar"_s).toStringList().isEmpty());
        const int no = d.kartNo();
        BakSonucu r;
        r.kelime = u"başını"_s;
        r.kubbealti = KubbealtiOzet{};
        r.kubbealti->id = u"739809"_s;
        r.kubbealti->baslik = u"BAŞ"_s;
        o.sozluk->bakisKaydet(r, u"başını"_s, BakisYeri{TOHUM_KITABI, 0, 7, {}, u"yere başını koydu"_s});
        QCOMPARE(d.kart().value(u"kelime"_s), u"başını"_s);
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QTRY_COMPARE(d.mana().at(0).toMap().value(u"anlamlar"_s).toStringList().size(), 4);
        QCOMPARE(d.kartNo(), no);
        QCOMPARE(d.durum(), D::Cevap);
    }

    // Kart açıkken sözcüğün maddesi değişirse (başka cihazda listeden çıkarıldı) mana yeniden kurulur; kart yerinde kalır.
    void mana_acikken_madde_degisir()
    {
        Ortam o;
        QVERIFY(o.baslat(yalniz({TEFEKKUR})));
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QTRY_COMPARE(d.mana().size(), 2);
        const int no = d.kartNo();
        o.sozluk->listedenCikar(u"tefekkur"_s);
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QTRY_COMPARE(d.mana().size(), 1);
        QCOMPARE(d.mana().at(0).toMap().value(u"tur"_s), u"kubbealti"_s);
        QCOMPARE(d.durum(), D::Cevap);
        QCOMPARE(d.kartNo(), no);
    }

    // Tanımı boş TDV maddesinde Lügat penceresinin gösterdiği metin: maddenin ilk bölümü (sunucunun `ozet`i).
    void mana_tanimsiz_tdv()
    {
        const QByteArray bas = R"({"slug":"hikmet","baslik":"HİKMET","arapca":null,"tanim":"","url":"u","bolumler":[)";
        for (const bool bolumVar : {true, false}) {
            Ortam o;
            o.tdv = bas + (bolumVar ? QByteArray(R"({"baslik":"Giriş","muellifler":["Yazar"],"govde_html":"<p>İlk <i>bölümün</i> metni.</p>",)"
                                                 R"("bibliyografya_html":null,"kunye":null},{"baslik":null,"muellifler":[],)"
                                                 R"("govde_html":"<p>İkinci bölüm.</p>","bibliyografya_html":null,"kunye":null})")
                                    : QByteArray()) + "]}";
            QList<TohumSozcuk> t = yalniz({HIKMET});
            t[0].tdvTanim.clear();
            QVERIFY(o.baslat(t));
            D d(o.sozluk, ortakKulliyat());
            d.goster();
            QTRY_COMPARE(d.manaDurumu(), bolumVar ? D::ManaHazir : D::ManaBulunamadi);
            QCOMPARE(d.mana().size(), bolumVar ? 1 : 0);
            if (bolumVar) {
                QCOMPARE(d.mana().at(0).toMap().value(u"tur"_s), u"tdv"_s);
                QCOMPARE(d.mana().at(0).toMap().value(u"metin"_s), u"İlk bölümün metni."_s);
            }
        }
    }

    // Lügat penceresinin özeti cihazdaysa odur: bağlantısız da görünür, sunucuya gidilmez.
    void mana_tanimsiz_tdv_onbellekten()
    {
        for (const bool kelimeMaddesi : {false, true}) {
            Ortam o;
            QList<TohumSozcuk> t = yalniz({HIKMET});
            t[0].tdvTanim.clear();
            {
                SozlukOnbellegi onbellek(o.dizin.filePath(SozlukServisi::ONBELLEK_DOSYASI));
                QVERIFY(onbellek.ac());
                const QByteArray tdv = R"("tdv":{"id":"hikmet","baslik":"HİKMET","tanim":null,"ozet":"İlk bölümün, <kesilmiş> başı…"})";
                onbellek.yaz(kelimeMaddesi ? u"bak2||x|"_s : u"bak||hikmet|"_s,
                             kelimeMaddesi ? R"({"kelime":"x","tdv":null,"kubbealti":null,"kelime_maddeleri":[{"soz":"hikmet","kubbealti":null,)" + tdv + "}]}"
                                           : R"({"kelime":"hikmet","kubbealti":null,)" + tdv + "}",
                             1, false);
            }
            QVERIFY(o.baslat(t));
            D d(o.sozluk, ortakKulliyat());
            d.goster();
            QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
            QCOMPARE(d.mana().size(), 1);
            QCOMPARE(d.mana().at(0).toMap().value(u"metin"_s), u"İlk bölümün, <kesilmiş> başı…"_s);
            QCOMPARE(o.maddeIstegi(), 0);
        }
    }

    void mana_cevrimdisi()
    {
        Ortam o;
        QVERIFY(o.baslat(yalniz({TEFEKKUR, SEBAT})));
        o.cevrimdisi = true;
        D d(o.sozluk, ortakKulliyat());
        // TDV tanımı yerelde: o gösterilir, Kubbealtı eksik.
        QCOMPARE(gosterilen(d), TEFEKKUR);
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaEksik);
        QCOMPARE(d.mana().size(), 1);
        QVERIFY(d.bas(D::Biliyorum));
        // Yalnız Kubbealtı'lı kelime: mana yok ama düğmeler çalışır.
        QCOMPARE(gosterilen(d), SEBAT);
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaYok);
        QVERIFY(d.mana().isEmpty());
        QVERIFY(d.bas(D::TekrarSor));
        QCOMPARE(gosterilen(d), SEBAT);
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaYok);
        // Bağlantı gelince yeniden dene; sonra çevrimdışı da önbellekten, "Manayı göster"de hemen.
        o.cevrimdisi = false;
        d.yenidenDene();
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QCOMPARE(d.mana().size(), 1);
        o.cevrimdisi = true;
        QVERIFY(d.bas(D::TekrarSor));
        QCOMPARE(d.durum(), D::Soru);
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        d.goster();
        QCOMPARE(d.manaDurumu(), D::ManaHazir);
    }

    void mana_sunucuda_yok()
    {
        Ortam o;
        QVERIFY(o.baslat(yalniz({SEBAT})));
        o.kubDurum = 404;
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QTRY_COMPARE(d.manaDurumu(), D::ManaBulunamadi);
        QVERIFY(d.bas(D::Biliyorum));
    }

    // Geç gelen mana sonraki karta yazılmaz.
    void mana_eski_istegin_cevabi_sonraki_karta_gecmez()
    {
        Ortam o;
        QVERIFY(o.baslat(yalniz({SEBAT, HIKMET})));
        D d(o.sozluk, ortakKulliyat());
        QCOMPARE(gosterilen(d), HIKMET);
        d.goster();
        QCOMPARE(d.manaDurumu(), D::ManaHazir);   // TDV tanımı yerelde
        QVERIFY(d.bas(D::Biliyorum));
        QCOMPARE(gosterilen(d), SEBAT);
        d.goster();                       // Kubbealtı isteği yolda
        QVERIFY(d.bas(D::Biliyorum));
        QVERIFY(d.geriAl());
        QTRY_COMPARE(d.manaDurumu(), D::ManaHazir);
        QCOMPARE(d.mana().size(), 1);
        QCOMPARE(d.mana().at(0).toMap().value(u"etiket"_s), u"KUBBEALTI · KUB 800001"_s);
    }

    // Veri oturumu bitince (hesap değişimi, kapanış) eski kart ve geri alma kalmaz.
    void veri_oturumu_bitince_bosalir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        D d(o.sozluk, ortakKulliyat());
        d.goster();
        QVERIFY(d.bas(D::Biliyorum));
        QVERIFY(o.yerlesti());
        o.veri->durdur();
        QCOMPARE(d.durum(), D::Yukleniyor);
        QVERIFY(d.kart().isEmpty());
        QCOMPARE(d.bugun(), 0);
        QVERIFY(!d.geriAlinabilir());
        QVERIFY(!d.geriAl());
        QVERIFY(!d.sozcugeBas(IHLAS, D::Biliyorum));
    }
};

QTEST_MAIN(TstTekrar)
#include "tst_tekrar.moc"
