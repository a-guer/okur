// Defter panelinin modeli ve yerel kaydı (Anytype Aşama 1 Task 8): gerçek VeriVekili (geçici dizin, "kelam-veri"), gerçek
// külliyat. Başka yoldan gelen notlar (telefon, Anytype) ikinci bir bağlantıyla depoya yazılıp isaretlerDisaridanYazildi()
// ile bildirilir; Anytype iş parçacığının yaptığı gibi.

#include <QtTest>
#include <QScopeGuard>

#include "arayuz/AnytypeVekili.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/DefterModeli.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/dizgi/NotMetni.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/Konum.h"
#include "yardimci/Varlik.h"

#include <QAbstractItemModelTester>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSemaphore>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTextDocumentFragment>
#include <QDir>
#include <QMutex>
#include <QThread>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString KITAP = u"herkul:risale:sozler"_s;
const QString TELEFON = u"7e1e5c0ffee00000000000000000000a"_s;
const int BOLUM = 2;

std::shared_ptr<const Kulliyat> kulliyat()
{
    sinama::kulliyatGerek();
    static const auto k = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku());
    return k;
}
qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }

QString zamanMetni(qint64 ms)
{
    return QLocale(QLocale::Turkish, QLocale::Turkey).toString(QDateTime::fromMSecsSinceEpoch(ms), u"dd MMM yyyy HH:mm"_s);
}

struct Ortam {
    QTemporaryDir dizin;
    VeriVekili* veri = VeriVekili::ornek();
    IsaretVekili* isaret = IsaretVekili::ornek();
    std::unique_ptr<Depo> depo;
    std::unique_ptr<DefterModeli> m;
    QList<QStringList> isler;   // defterNotuYazildi: kitap, anahtar, metin
    std::optional<qint64> saat; // modelin durdurulmuş saati; yoksa gerçek saat
    QMetaObject::Connection bag;

    bool baslat()
    {
        bag = QObject::connect(veri, &VeriVekili::defterNotuYazildi, veri,
            [this](const QString& k, const QString& a, const QString& metin) { isler << QStringList{k, a, metin}; });
        veri->baslat(dizin.path());
        if (!QTest::qWaitFor([&] { return veri->hazir(); }, 10000))
            return false;
        depo = std::make_unique<Depo>(dizin.filePath(u"kelam.sqlite"_s));
        return depo->ac();
    }
    bool modelKur(const QString& kitap = KITAP, std::shared_ptr<const Kulliyat> k = kulliyat())
    {
        m = std::make_unique<DefterModeli>(veri, isaret, nullptr, std::move(k));
        m->saatAyarla([this] { return saat.value_or(simdi()); });
        new QAbstractItemModelTester(m.get(), QAbstractItemModelTester::FailureReportingMode::Fatal, m.get());
        m->kitapAyarla(kitap);
        return QTest::qWaitFor([&] { return m->hazir(); }, 20000);
    }
    QString notEkle(const QString& metin, int bolum = BOLUM, int bas = 200, int boy = 40, const QString& renk = {})
    {
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), bolum);
        Isaret i = yeniNot(b, KITAP, bas, bas + boy, 0, int(b.sayfalar.size()), metin, simdi());
        if (!renk.isEmpty())
            i.renk = renk;
        IsaretPlani p;
        p.eklenen << i;
        isaret->planUygula(p);
        yerlesti();
        return i.anahtar;
    }
    // Telefonda alınmış not: kaydın HLC cihazı `cihaz`, adı (TELEFON ise) hesapta biliniyor.
    QString telefonNotu(const QString& metin, const QString& cihaz = TELEFON)
    {
        const QString n = notEkle(u"-"_s);
        anytype::defter_kaydi::cihazlariYaz(*depo, {{TELEFON, u"Telefon"_s}});
        disaridanYaz(n, metin, cihaz);
        return QTest::qWaitFor([&] { return isaret->ozet().isaret(n)->notMetni == metin; }) ? n : QString();
    }
    static int sonrakiSayfa(int ofset)
    {
        return anytype::notSayfasi(kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM), ofset).son;
    }
    bool yerlesti()
    {
        return QTest::qWaitFor([this] {
            return isaret->bekleyenYazimSayisi() == 0 && isaret->ozet().sonYazim == isaret->yazimSayaci();
        }, 10000);
    }
    // Ö-1: Okur'un yerel deposundaki Defter taslağının metni (`durum` "taslak.defter.<not anahtarı>"); yoksa boş.
    std::optional<QString> taslakMetni(const QString& n) const
    {
        const auto d = depo->durum(u"taslak.defter."_s + n);
        if (!d)
            return std::nullopt;
        return QJsonDocument::fromJson(d->toUtf8()).object().value(u"m"_s).toString();
    }
    // Uygulamanın yeniden açılışı (ya da çökmeden sonra): veri iş parçacığı durup yeniden başlar, bellekteki bekleyenler
    // yitmiştir; Defter taslakları yalnız yerel depodan gelir.
    bool yenidenAc()
    {
        veri->durdur();
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        veri->baslat(dizin.path());
        return QTest::qWaitFor([&] { return veri->hazir() && DefterBekleyenleri::ornek()->yuklendi(); }, 10000);
    }
    QString notMetni(const QString& n)
    {
        const auto k = depo->kayit(isaret_ns::NOT, n);
        return k && !k->silindi && k->doc ? k->doc->value(u"note"_s).toString() : u"<silinmiş>"_s;
    }
    // Not başka yoldan değişir (cihaz: HLC'nin sahibi).
    void disaridanYaz(const QString& n, const QString& metin, const QString& cihaz = TELEFON)
    {
        const auto k = depo->kayit(isaret_ns::NOT, n);
        Isaret i = Isaret::belgeden(n, *k->doc, 0);
        i.notMetni = metin;
        depo->yerelYaz(isaret_ns::NOT, n, i.belge(), Hlc::bicim(std::max(simdi(), Hlc::ms(k->hlc) + 1), 0, cihaz));
        veri->isaretlerDisaridanYazildi();
    }
    void disaridanSil(const QString& n)
    {
        const auto k = depo->kayit(isaret_ns::NOT, n);
        depo->yerelSil(isaret_ns::NOT, n, Hlc::bicim(std::max(simdi(), Hlc::ms(k->hlc) + 1), 0, TELEFON));
        veri->isaretlerDisaridanYazildi();
    }
    // Yerel depodaki Defter taslaklarının metinleri ve kitabın notlarının (vurgularının) metinleri, sıralı.
    QStringList taslaklar() const
    {
        QStringList l;
        for (const auto& [a, d] : depo->durumlar(u"taslak.defter."_s))
            l << QJsonDocument::fromJson(d.toUtf8()).object().value(u"m"_s).toString();
        l.sort();
        return l;
    }
    QStringList notlar() const
    {
        QStringList l;
        for (const Isaret& i : isaret->kitapIsaretleri(KITAP))
            l << i.notMetni;
        l.sort();
        return l;
    }
    // Sıradakiler işlenir; haberleri olay döngüsü dönene dek bu tarafa ulaşmaz.
    void veriIslesin() { QMetaObject::invokeMethod(veri->servis(), [] {}, Qt::BlockingQueuedConnection); }
    // Kapanışını yapamadan yeniden açılış; bekleyen taslaklar yazılır, Defter açılır.
    bool cokupAc()
    {
        veri->kaydetmeAyarla(true);
        veri->durdur();
        m.reset();
        return yenidenAc() && modelKur() && QTest::qWaitFor([&] {
            return isaret->ozetVar() && taslaklar().isEmpty() && isaret->bekleyenYazimSayisi() == 0;
        }, 5000);
    }
    QString notAl(int bolum, int bas)
    {
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), bolum);
        const QString n = m->notAl(QVariant::fromValue(
            notAlTaslagi(b, KITAP, bas, bas + 40, anytype::cumleSonu(b, bas + 40), 0, int(b.sayfalar.size()), simdi())));
        return QTest::qWaitFor([&] { return m->notaKay(n) >= 0; }) ? n : QString();
    }
    QVariant rol(int satir, DefterModeli::Rol r) const { return m->data(m->index(satir), r); }
    QString tur(int satir) const { return rol(satir, DefterModeli::TurRolu).toString(); }
    QString gosterilen(const QString& n) const { return rol(m->notaKay(n), DefterModeli::DuzenlemeMetniRolu).toString(); }
    QStringList turler() const
    {
        QStringList l;
        for (int i = 0; i < m->rowCount(); ++i)
            l << tur(i);
        return l;
    }
    ~Ortam()
    {
        m.reset();
        QObject::disconnect(bag);
        depo.reset();
        veri->durdur();
    }
};

// Veri iş parçacığını bekletir: kapatıldıktan sonra sıraya girenler `ac`a dek yoldadır.
struct Kapi {
    VeriVekili* veri;
    std::shared_ptr<QSemaphore> s = {};
    void kapat()
    {
        s = std::make_shared<QSemaphore>();
        QMetaObject::invokeMethod(veri->servis(), [s = s] { s->acquire(); }, Qt::QueuedConnection);
    }
    void ac()
    {
        if (s)
            std::exchange(s, nullptr)->release();
    }
    ~Kapi() { ac(); }
};

// Motorsuz Anytype servisi kendi iş parçacığında (tst_anytype_servis'teki gibi): yalnız oturum denetimi sürülür.
struct OturumServisi {
    // Başka cihazda canlı oturum ("Dizüstü"): ilk denetimin kararı "kaydetmiyor".
    struct Kayit : anytype::OturumKaynagi {
        QMutex kilit;
        anytype::OturumKaydi kayit;
        std::optional<anytype::OturumKaydi> oku(QString*) override
        {
            QMutexLocker l(&kilit);
            return kayit;
        }
        bool yaz(const anytype::OturumKaydi& k, QString*) override
        {
            QMutexLocker l(&kilit);
            kayit = k;
            return true;
        }
    } kayit;
    QTemporaryDir dizin;
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;

    OturumServisi()
    {
        kayit.kayit.cihaz = u"B"_s;
        kayit.kayit.ad = u"Dizüstü"_s;
        kayit.kayit.acilis = 500;
        kayit.kayit.nabiz = simdi() + 3600000;
        AnytypeServisi::Ayar a;
        a.veriDizini = dizin.path();
        a.ag = anytype::AgKipi::YalnizYerel;
        a.otomatikBaslat = false;
        a.kendiliginden = false;
        a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        a.oturumAcik = true;
        a.cihaz = u"A"_s;
        a.cihazAdi = u"Ev"_s;
        a.oturumAraligiMs = 100;
        servis = std::make_unique<AnytypeServisi>(std::move(a));
        servis->moveToThread(&is);
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
    }
    ~OturumServisi()
    {
        AnytypeServisi* s = servis.release();
        QMetaObject::invokeMethod(s, [s] { s->deleteLater(); }, Qt::QueuedConnection);
        is.quit();
        is.wait();
    }
    // Oturum denetimini kurar: ilk tik'in sinyalleri (karar, durum) servisin sırasıyla yayılır.
    void oturumKur()
    {
        AnytypeServisi* s = servis.get();
        QMetaObject::invokeMethod(s, [s, this] {
            s->sinamaHazirYap();
            s->sinamaOturumKur(kayit, u"A"_s, u"Ev"_s, 1000);
        }, Qt::BlockingQueuedConnection);
    }
};

// Bir notta silme ve yazma dizisi (telefondaki DefterModeliTest.Silme gibi): her değişiklikten sonra `ara` ms geçer; 1 sn duran ya
// da 5 sn'dir kaydedilmeyen yazı kaydedilir.
struct Silme {
    Ortam& o;
    QString n = {}, alan = {};
    qint64 sayac = 0;
    int kayit = 0;

    static bool ac(Ortam& o)
    {
        o.saat = simdi();
        return o.baslat() && o.modelKur();
    }
    bool hazirla(const QString& metin)
    {
        o.m->kitapAyarla(KITAP);
        n = o.notEkle(u"x"_s);
        o.m->notYaz(n, metin);
        kaydet();
        const QString oteki = o.notEkle(u"öteki"_s, BOLUM, 600);
        o.m->notYaz(oteki, u"yazma bitti"_s);   // başka notta yazmak öncekini unutturur
        kaydet();
        alan = metin;
        return QTest::qWaitFor([&] { return o.m->hazir() && o.m->notaKay(n) >= 0 && o.gosterilen(n) == metin; }, 20000);
    }
    void kaydet()
    {
        sayac = 0;
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
    }
    // Yazı durdu mu (1 sn ya da kayıt).
    bool yaz(const QString& s, qint64 ara = 0)
    {
        o.m->notYaz(n, s);
        alan = s;
        *o.saat += ara;
        sayac += ara;
        if (ara < 1000 && sayac < 5000)
            return false;
        if (++kayit % 8 == 0) {
            kaydet();
        } else {   // çoğunda yazım yoldayken sürer
            sayac = 0;
            o.m->yazimlariBosalt();
        }
        return ara >= 1000 || !anytype::NotBloklari::duzMetin(anytype::NotBloklari::bloklar(s)).trimmed().isEmpty();
    }
    void sil(qint64 ara = 0, int kalan = 0)
    {
        while (alan.size() > kalan)
            yaz(alan.chopped(1), ara);
    }
    void ekle(const QString& ek, qint64 ara = 0)
    {
        for (const QChar c : ek)
            yaz(alan + c, ara);
    }
    void dursun()
    {
        *o.saat += 600000;
        kaydet();
    }
    QStringList saklananlar() const
    {
        QStringList l;
        for (const auto& s : anytype::defter_kaydi::oncekiler(*o.depo, n))
            l << s.metin;
        return l;
    }
    // Geri gelen biçimli metin, ardından "Önceki sürüm"ler.
    QStringList bitti(bool kapat)
    {
        if (o.m->silmeBekleyen() != n)
            return {u"soru yok"_s};
        if (kapat)
            o.m->kitapAyarla(QString());
        else
            o.m->notGeriAl(n);
        if (!o.yerlesti())
            return {u"yerleşmedi"_s};
        const auto b = anytype::defter_kaydi::notOku(*o.depo, n);
        return QStringList{b ? b->metin : o.notMetni(n)} + saklananlar();
    }
};

const QString UZUN_NOT = u"- süt al\n# Başlık burada\nBu sayfada **çok önemli** bir şey yazıyor, unutma"_s;

} // namespace

class TstDefterModeli : public QObject {
    Q_OBJECT

private slots:
    void test_satirlar()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.modelKur());
        QVERIFY(o.m->bos());
        QCOMPARE(o.turler(), QStringList());   // okunmamış kitabın planı boştur
        const QString n = o.notEkle(u"Bir *not*"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QVERIFY(!o.m->bos());
        QCOMPARE(o.turler(), (QStringList{u"okunmadi"_s, u"bolum"_s, u"not"_s, u"bolum"_s}));
        const int s = o.m->notaKay(n);
        QCOMPARE(s, 2);
        QCOMPARE(o.gosterilen(n), u"Bir \\*not\\*"_s);   // düz metin: yazı olan yıldız kaçışlı
        QVERIFY(!o.rol(s, DefterModeli::SaltOkunurRolu).toBool());
        QCOMPARE(o.rol(s, DefterModeli::TarihRolu).toString(), QLocale(QLocale::Turkish).toString(QDate::currentDate(), u"d MMM yyyy"_s));
        QCOMPARE(o.rol(s, DefterModeli::HedefRolu).toMap(), (QVariantMap{{u"bolum"_s, BOLUM}, {u"ham"_s, 200}, {u"uzunluk"_s, 40}}));
        // Aç: bölümün metni parça parça satır olur; kapat: gider. Aç/kapa notun yerini bozmaz.
        QVERIFY(!o.rol(1, DefterModeli::AcikRolu).toBool());
        o.m->acKapa(1);
        QVERIFY(o.rol(1, DefterModeli::AcikRolu).toBool());
        QCOMPARE(o.tur(2), u"metin"_s);
        QVERIFY(o.rol(2, DefterModeli::HtmlRolu).toString().contains(u"<p"_s));
        QVERIFY(o.m->notaKay(n) > 2);
        o.m->acKapa(1);
        QCOMPARE(o.m->notaKay(n), 2);
        QCOMPARE(o.m->notaKay(u"yok"_s), -1);
        // Açık bölüm sonraki sayfadaki yeni bir notla ikiye ayrılınca iki parçası da açık kalır.
        o.m->acKapa(3);
        const QString n2 = o.notEkle(u"İkinci"_s, BOLUM, o.sonrakiSayfa(200) + 5, 20);
        QTRY_VERIFY(o.m->notaKay(n2) >= 0);
        QVERIFY(o.m->notaKay(n2) > o.m->notaKay(n));
        QVERIFY(o.rol(o.m->notaKay(n) + 1, DefterModeli::AcikRolu).toBool());
        QVERIFY(o.rol(o.m->notaKay(n2) + 1, DefterModeli::AcikRolu).toBool());
        QVERIFY(!o.rol(1, DefterModeli::AcikRolu).toBool());
    }

    // ---- Sayfanın notları tek not gibi akar (P27, P29) ----

    // Telefonun notunun sonuna bu bilgisayarda yazılan, telefonun kaydına dokunmaz: kendi kaydı olur, aynı grupta akar.
    void baska_cihazin_notunun_sonuna_yazmak_eski_kaydi_degistirmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.telefonNotu(u"telefonda"_s);
        const QString hlc = o.depo->kayit(isaret_ns::NOT, n)->hlc;
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const int s = o.m->notaKay(n);
        const qint64 ms = o.isaret->ozet().isaret(n)->guncelleme;
        QCOMPARE(o.rol(s, DefterModeli::IsaretMetniRolu).toString(), u"Telefon · "_s + zamanMetni(ms));
        // Yazılacak yer: aynı grubun son satırı; boşken kayıt değildir.
        QCOMPARE(o.tur(s + 1), u"not"_s);
        QVERIFY(o.rol(s + 1, DefterModeli::DevamRolu).toBool());
        QVERIFY(!o.rol(s, DefterModeli::DevamRolu).toBool());
        const QString grup = o.rol(s, DefterModeli::GrupRolu).toString();
        QVERIFY(!grup.isEmpty());
        QCOMPARE(o.rol(s + 1, DefterModeli::GrupRolu).toString(), grup);
        QVERIFY(o.rol(s, DefterModeli::GrupBasiRolu).toBool() && !o.rol(s, DefterModeli::GrupSonuRolu).toBool());
        QVERIFY(!o.rol(s + 1, DefterModeli::GrupBasiRolu).toBool() && o.rol(s + 1, DefterModeli::GrupSonuRolu).toBool());
        const QString yeni = o.rol(s + 1, DefterModeli::NotAnahtariRolu).toString();
        QCOMPARE(o.m->bosDevam(n), yeni);
        QCOMPARE(o.rol(s + 1, DefterModeli::IsaretMetniRolu).toString(), QString());
        o.m->notYaz(yeni, u"  \n"_s);
        QCOMPARE(o.m->bekleyenYazim(), 0);
        o.m->notYaz(yeni, u"- masada"_s);
        QCOMPARE(o.m->bosDevam(n), QString());
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        QSignalSpy silinen(o.m.get(), &QAbstractItemModel::rowsRemoved);
        o.m->yazimlariBosalt();
        QTRY_COMPARE(o.isler.size(), 1);
        QCOMPARE(o.isler[0], (QStringList{KITAP, yeni, u"- masada"_s}));
        QVERIFY(o.yerlesti());
        QCOMPARE(o.depo->kayit(isaret_ns::NOT, n)->hlc, hlc);
        QCOMPARE(o.notMetni(n), u"telefonda"_s);
        QCOMPARE(o.notMetni(yeni), u"masada"_s);
        const Isaret ek = *o.isaret->ozet().isaret(yeni);
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        QCOMPARE(ek.tur, TUR_BOLUM);
        QCOMPARE(ek.bolum, BOLUM);
        QCOMPARE(anytype::notSayfasi(b, ek), anytype::notSayfasi(b, *o.isaret->ozet().isaret(n)));
        // Satır yerinde kalır (yazılan alan yıkılmaz), ardından yeni boş satır gelmez: son parça artık bu cihazın.
        QTRY_VERIFY(!o.rol(s + 1, DefterModeli::DevamRolu).toBool());
        QTest::qWait(300);
        QCOMPARE(silinen.size(), 0);
        QCOMPARE(yeniden.size(), 0);
        QCOMPARE(o.m->notaKay(yeni), s + 1);
        QVERIFY(o.tur(s + 2) != u"not"_s);
        QCOMPARE(o.gosterilen(yeni), u"- masada"_s);
        QCOMPARE(o.rol(s + 1, DefterModeli::IsaretMetniRolu).toString(), anytype::defter_kaydi::cihazAdi(*o.depo) + u" · "_s + zamanMetni(ek.guncelleme));
        // Yazmayı sürdürmek aynı kaydı uzatır.
        o.m->notYaz(yeni, u"- masada\n- yine"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(yeni), u"masada\nyine"_s);
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 2);
    }

    // 8c düzeltme turu 1 (M1, §7.9): grubun ortasındaki yabancı parçanın sonuna yazılan o kaydı değiştirmez. Sonraki parça bu
    // cihazınsa yazı onun başına yeni satır olarak girer (ekrandaki yeri aynı); sonraki de yabancıysa bugünkü gibi.
    void ortadaki_yabanci_parcanin_sonuna_yazilan_sonrakine_girer()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.telefonNotu(u"telefonda"_s);
        const QString hlc = o.depo->kayit(isaret_ns::NOT, n)->hlc;
        QTest::qWait(5);
        const QString benim = o.notEkle(u"masada"_s, BOLUM, 205);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0 && o.m->notaKay(benim) >= 0);
        const int s = o.m->notaKay(n);
        QCOMPARE(o.m->notaKay(benim), s + 1);
        QCOMPARE(o.rol(s + 1, DefterModeli::GrupRolu), o.rol(s, DefterModeli::GrupRolu));
        QCOMPARE(o.m->bosDevam(n), QString());
        QCOMPARE(o.m->basinaYazilacak(n), benim);
        QCOMPARE(o.m->basinaYazilacak(benim), QString());   // kendi parçasının sonu kendisini uzatır
        // Panelin yaptığı: ek, sonraki parçanın başına yeni satır.
        o.m->notYaz(benim, u"ve\nmasada"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(benim), u"ve\nmasada"_s);
        QCOMPARE(o.notMetni(n), u"telefonda"_s);
        QCOMPARE(o.depo->kayit(isaret_ns::NOT, n)->hlc, hlc);
        // Sonraki parça da yabancıysa yer yok: bugünkü davranış (yazı o parçaya girer).
        const QString ikinci = o.telefonNotu(u"yine telefonda"_s);
        QTRY_VERIFY(o.m->notaKay(ikinci) >= 0);
        QCOMPARE(o.m->basinaYazilacak(benim), QString());
        o.disaridanYaz(benim, u"ve\nmasada"_s);   // artık telefonun yazdığı: ortadaki iki parça yabancı
        QTRY_VERIFY(o.rol(o.m->notaKay(benim), DefterModeli::IsaretMetniRolu).toString().startsWith(u"Telefon"_s));
        QCOMPARE(o.m->basinaYazilacak(n), QString());
    }

    // 8c düzeltme turu 1 (M2): Anytype'ta düzeltilen yazı Okur'a bu bilgisayarın damgasıyla yazılır; işaret yine de
    // "Anytype · <Anytype'taki değişme zamanı>" der. Defter'de yeniden yazılınca bu cihazın adına döner.
    void anytypeta_yazilanin_isareti_anytype_der()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"masada"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const QString kurulum = o.depo->durum(u"cihaz.kurulum"_s).value_or(QString());
        QVERIFY(!kurulum.isEmpty());
        // Anytype iş parçacığının yaptığı (NotEsitleyici::depoBaglami): kayıt bu cihazın HLC'siyle, yazanı Anytype.
        Hlc hlc(kurulum, [] { return simdi(); });
        const qint64 anytypeZamani = simdi() - 3'600'000;
        auto b = anytype::NotEsitleyici::depoBaglami(*o.depo, hlc);
        const auto yeni = b.yaz(n, o.depo->kayit(isaret_ns::NOT, n)->hlc, u"Anytype'ta düzeltildi"_s);
        QVERIFY(yeni);
        QVERIFY(b.anytypeYazdi);
        b.anytypeYazdi(n, *yeni, anytypeZamani);
        o.veri->isaretlerDisaridanYazildi();
        o.m->kitapAyarla(KITAP);   // Anytype'ın "defterDegisti"si
        QTRY_COMPARE(o.rol(o.m->notaKay(n), DefterModeli::IsaretMetniRolu).toString(), u"Anytype · "_s + zamanMetni(anytypeZamani));
        QCOMPARE(o.gosterilen(n), u"Anytype'ta düzeltildi"_s);
        // Defter'de yazılınca yazan yine bu bilgisayar.
        o.m->notYaz(n, u"Anytype'ta düzeltildi, masada sürdü"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(o.rol(o.m->notaKay(n), DefterModeli::IsaretMetniRolu).toString().startsWith(anytype::defter_kaydi::cihazAdi(*o.depo)));
    }

    void ayni_cihaz_ayni_kaydi_uzatir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"masada"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const int s = o.m->notaKay(n);
        QVERIFY(o.rol(s, DefterModeli::GrupBasiRolu).toBool() && o.rol(s, DefterModeli::GrupSonuRolu).toBool());
        QVERIFY(o.tur(s + 1) != u"not"_s);
        QCOMPARE(o.m->bosDevam(n), QString());
        o.m->notYaz(n, u"masada\nyine"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"masada\nyine"_s);
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 1);
    }

    void eski_parca_duzenlenince_kendi_kaydi_degisir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.telefonNotu(u"telefonda"_s);
        const QString n2 = o.notEkle(u"masada"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n2) >= 0);
        QCOMPARE(o.m->notaKay(n2), o.m->notaKay(n) + 1);
        const QString hlc = o.depo->kayit(isaret_ns::NOT, n2)->hlc;
        o.m->notYaz(n, u"telefonda, düzeltildi"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"telefonda, düzeltildi"_s);
        QCOMPARE(o.depo->kayit(isaret_ns::NOT, n2)->hlc, hlc);
        QTest::qWait(200);
        QCOMPARE(o.m->notaKay(n2), o.m->notaKay(n) + 1);
        QVERIFY(o.tur(o.m->notaKay(n2) + 1) != u"not"_s);
    }

    void bir_parca_silinince_oteki_kalir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.telefonNotu(u"telefonda"_s);
        const QString n2 = o.notEkle(u"masada"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n2) >= 0);
        o.m->notSil(n2);
        QTRY_COMPARE(o.m->notaKay(n2), -1);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"telefonda"_s);
        const int s = o.m->notaKay(n);
        QTRY_VERIFY(o.rol(s + 1, DefterModeli::DevamRolu).toBool());   // sona yine yazılabilir
        const QString n3 = o.notEkle(u"yine masada"_s);
        QTRY_VERIFY(o.m->notaKay(n3) >= 0);
        o.m->notSil(n);
        QTRY_COMPARE(o.m->notaKay(n), -1);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n3), u"yine masada"_s);
        QTRY_VERIFY(o.rol(o.m->notaKay(n3), DefterModeli::GrupBasiRolu).toBool());
    }

    // Aynı nota düzenleme sürerken başka yoldan yalnız satır eklendi: ikisi de kalır, önceki sürüm saklanmaz.
    void iki_taraf_da_ekledi_ikisi_de_durur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy saklanan(o.m.get(), &DefterModeli::oncekiSaklandi);
        o.m->notYaz(n, u"asıl\n**benim**"_s);
        o.disaridanYaz(n, u"asıl\nöteki"_s);
        QTRY_COMPARE(o.isaret->ozet().isaret(n)->notMetni, u"asıl\nöteki"_s);
        o.m->yazimlariBosalt();
        QTRY_COMPARE(o.isler.size(), 1);
        QCOMPARE(o.isler[0][2], u"asıl\nöteki\n**benim**"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"asıl\nöteki\nbenim"_s);
        QTRY_COMPARE(o.gosterilen(n), u"asıl\nöteki\n**benim**"_s);
        QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, n).isEmpty());
        QCOMPARE(saklanan.size(), 0);
    }

    // Renkli vurgunun notu gruba girmez (sırası ve görünüşü Görev 9b); kaydetmeyen kipte yazılacak yer gösterilmez;
    // cihazın adı bilinmiyorsa işaret yalnız tarihtir.
    void test_grup_kosullari()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.telefonNotu(u"telefonda"_s, u"bilinmeyen"_s);
        const QString v = o.notEkle(u"vurgunun notu"_s, BOLUM, 260, 20, renkBasvurusu(1, TUR_VURGU));
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(v) >= 0);
        const int s = o.m->notaKay(n);
        QCOMPARE(o.m->notaKay(v), s + 2);
        QCOMPARE(o.rol(s + 2, DefterModeli::GrupRolu).toString(), QString());
        QCOMPARE(o.rol(s, DefterModeli::IsaretMetniRolu).toString(), zamanMetni(o.isaret->ozet().isaret(n)->guncelleme));
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        QTRY_COMPARE(o.m->notaKay(v), s + 1);
        QVERIFY(o.rol(s, DefterModeli::GrupSonuRolu).toBool());
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QTRY_COMPARE(o.m->notaKay(v), s + 2);
        // Adı sonradan öğrenilir.
        anytype::defter_kaydi::cihazlariYaz(*o.depo, {{u"bilinmeyen"_s, u"Tablet"_s}});
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.rol(s, DefterModeli::IsaretMetniRolu).toString().startsWith(u"Tablet · "_s));
    }

    void test_yazilan_bir_saniye_sonra_kaydedilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"eski"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QElapsedTimer t;
        t.start();
        o.m->notYaz(n, u"- **yeni**"_s);
        QCOMPARE(o.gosterilen(n), u"- **yeni**"_s);
        QCOMPARE(o.m->bekleyenYazim(), 1);
        QTest::qWait(300);
        QCOMPARE(o.isler.size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(o.isler.size(), 1, 5000);
        QVERIFY(t.elapsed() >= DefterModeli::YAZIM_MS - 100);
        QCOMPARE(o.isler[0], (QStringList{KITAP, n, u"- **yeni**"_s}));
        QCOMPARE(o.notMetni(n), u"yeni"_s);   // iş eklendiğinde kayıt depoda (bayat sayılmasın)
        QCOMPARE(o.m->bekleyenYazim(), 0);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.gosterilen(n), u"- **yeni**"_s);
        const auto d = anytype::defter_kaydi::notOku(*o.depo, n);
        QVERIFY(d && d->bekliyor);
        QCOMPARE(d->metin, u"- **yeni**"_s);
        // Yeniden açılınca biçimli hâli görünür.
        QVERIFY(o.modelKur());
        QTRY_COMPARE(o.gosterilen(n), u"- **yeni**"_s);
        QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, n).isEmpty());
    }

    void test_kapanirken_bekleyen_yazilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"eski"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, u"yarım"_s);
        o.m.reset();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"yarım"_s);
    }

    // Telefondan gelmiş, Anytype'a henüz yazılmamış metin: saklı biçimli hâl eskidir, `not.note` gösterilir.
    void test_telefondan_gelen_metin_gosterilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"masada"_s);
        anytype::defter_kaydi::notYaz(*o.depo, n, {u"**masada**"_s, false, false});
        QVERIFY(o.modelKur());
        QTRY_COMPARE(o.gosterilen(n), u"**masada**"_s);
        QSignalSpy degisen(o.m.get(), &QAbstractItemModel::dataChanged);
        o.disaridanYaz(n, u"telefonda"_s);
        QTRY_COMPARE(o.gosterilen(n), u"telefonda"_s);
        QVERIFY(!degisen.isEmpty());
        QCOMPARE(o.isler.size(), 0);   // göstermek yazmak değildir
        // Üstüne yazılınca taban yeni metindir: eski sürüm saklanmaz.
        o.m->notYaz(n, u"telefonda ve burada"_s);
        o.m->yazimlariBosalt();
        QTRY_COMPARE(o.isler.size(), 1);
        QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, n).isEmpty());
    }

    // AA14 (Android I1'in karşılığı): yazım veri iş parçacığında sırada beklerken (özeti henüz yayılmamış) başlayan yeni
    // düzenlemenin tabanı ilk yazılan metindir; kullanıcının kendi yazdığı "Önceki sürüm" olarak saklanmaz.
    void yazim_surerken_yazilan_sahte_surum_uretmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"tek satır"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy saklanan(o.m.get(), &DefterModeli::oncekiSaklandi);
        // Veri iş parçacığı durur: ilk yazım sıraya girer ama işlenmez, anlık görüntüsü gelmez.
        QSemaphore kapi;
        QMetaObject::invokeMethod(o.veri->servis(), [&kapi] { kapi.acquire(); }, Qt::QueuedConnection);
        // Sınama aşağıda düşerse de veri iş parçacığı kapıda asılı kalmasın (AA14 m2).
        bool acildi = false;
        const auto kapiyiAc = qScopeGuard([&] {
            if (!acildi)
                kapi.release();
        });
        o.m->notYaz(n, u"tek satır uzadı"_s);
        o.m->yazimlariBosalt();
        QCOMPARE(o.m->bekleyenYazim(), 0);
        QTest::qWait(50);   // GUI tarafında gelen her şey işlensin; veri iş parçacığı hâlâ kapıda
        o.m->notYaz(n, u"tek satır uzadı\ndaha"_s);
        o.m->yazimlariBosalt();
        kapi.release();
        acildi = true;
        QTRY_COMPARE(o.isler.size(), 2);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"tek satır uzadı\ndaha"_s);
        QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, n).isEmpty());
        QTest::qWait(200);
        QCOMPARE(saklanan.size(), 0);
        QCOMPARE(o.rol(o.m->notaKay(n), DefterModeli::OncekilerRolu).toList(), QVariantList());
    }

    // §7.9: düzenleme sürerken not başka yoldan değişti; kullanıcının yazdığı geçer, öteki "Önceki sürüm" olur.
    void test_duzenlerken_degisen_not_saklanir_data()
    {
        QTest::addColumn<bool>("anytypetan");
        QTest::addColumn<QString>("ad");
        QTest::newRow("telefon") << false << u"başka cihaz"_s;
        QTest::newRow("Anytype") << true << u"Anytype"_s;
    }
    void test_duzenlerken_degisen_not_saklanir()
    {
        QFETCH(bool, anytypetan);
        QFETCH(QString, ad);
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy saklanan(o.m.get(), &DefterModeli::oncekiSaklandi);
        o.m->notYaz(n, u"benim yazdığım"_s);
        if (anytypetan)
            anytype::defter_kaydi::notYaz(*o.depo, n, {u"- **öteki** hâl"_s, false, false});
        const QString cihaz = o.depo->kayit(isaret_ns::NOT, n)->hlc.section(u'-', 2);
        o.disaridanYaz(n, u"öteki hâl"_s, anytypetan ? cihaz : TELEFON);
        QTRY_COMPARE(o.isaret->ozet().isaret(n)->notMetni, u"öteki hâl"_s);
        QCOMPARE(o.gosterilen(n), u"benim yazdığım"_s);   // yazarken alan değişmez
        QTRY_COMPARE_WITH_TIMEOUT(o.isler.size(), 1, 5000);
        QCOMPARE(o.notMetni(n), u"benim yazdığım"_s);
        const auto l = anytype::defter_kaydi::oncekiler(*o.depo, n);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].ad, ad);
        QCOMPARE(l[0].metin, anytypetan ? u"- **öteki** hâl"_s : u"öteki hâl"_s);
        QTRY_COMPARE(saklanan.size(), 1);
        const QVariantList gorunen = o.rol(o.m->notaKay(n), DefterModeli::OncekilerRolu).toList();
        QCOMPARE(gorunen.size(), 1);
        QVERIFY(gorunen[0].toMap().value(u"baslik"_s).toString().startsWith(u"Önceki sürüm · "_s + ad));
        QCOMPARE(gorunen[0].toMap().value(u"metin"_s).toString(), anytypetan ? u"- **öteki** hâl"_s : u"öteki hâl"_s);
    }

    // P25: sürüm Anytype'a gidip yerel kaydı silinince de notun altında kalır (sayfadan geri okunan hâliyle); Görev 6'nın
    // çakışma sürümleri de görünür. Aynı metin iki yoldan gelirse bir kez.
    void test_onceki_surum_kalici()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        anytype::defter_kaydi::oncekiYaz(*o.depo, n, {QString(), u"başka cihaz"_s, simdi(), u"telefonda"_s});
        anytype::defter_kaydi::surumlerYaz(*o.depo, n, {{u"Okur'daki sürüm · Ofis Mac · 01 Ara 2026 10:00"_s, u"- çakışan"_s}});
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const auto basliklar = [&] {
            QStringList l;
            for (const QVariant& v : o.rol(o.m->notaKay(n), DefterModeli::OncekilerRolu).toList())
                l << v.toMap().value(u"baslik"_s).toString() + u" | "_s + v.toMap().value(u"metin"_s).toString();
            return l;
        };
        QCOMPARE(basliklar().size(), 2);
        QCOMPARE(basliklar()[0], u"Okur'daki sürüm · Ofis Mac · 01 Ara 2026 10:00 | - çakışan"_s);
        QVERIFY(basliklar()[1].startsWith(u"Önceki sürüm · başka cihaz · "_s));
        QVERIFY(basliklar()[1].endsWith(u" | telefonda"_s));
        // `not_yaz` sürümü sayfaya ekledi: yerel kayıt gider, sayfadan okunan gelir.
        for (const anytype::OncekiNot& e : anytype::defter_kaydi::oncekiler(*o.depo, n))
            o.depo->durumSil(e.kayit);
        anytype::defter_kaydi::surumlerYaz(*o.depo, n, {{u"Okur'daki sürüm · Ofis Mac · 01 Ara 2026 10:00"_s, u"- çakışan"_s},
                                                       {u"Önceki sürüm · başka cihaz · 02 Ara 2026 11:00"_s, u"telefonda"_s}});
        o.m->kitapAyarla(KITAP);   // Anytype iş parçacığının defterDegisti'si yerine
        QTRY_COMPARE(basliklar().size(), 2);
        QTRY_COMPARE(basliklar()[1], u"Önceki sürüm · başka cihaz · 02 Ara 2026 11:00 | telefonda"_s);
        // Yerel kayıt sayfadakiyle aynı metindeyse bir kez.
        anytype::defter_kaydi::oncekiYaz(*o.depo, n, {QString(), u"Anytype"_s, simdi(), u"telefonda"_s});
        o.m->kitapAyarla(KITAP);
        QTest::qWait(300);
        QCOMPARE(basliklar().size(), 2);
        // Sürümün sonuncusu kalkınca satır da bildirilir (bayat sürüm satırı kalmaz).
        for (const anytype::OncekiNot& e : anytype::defter_kaydi::oncekiler(*o.depo, n))
            o.depo->durumSil(e.kayit);
        anytype::defter_kaydi::surumlerYaz(*o.depo, n, {});
        QSignalSpy degisti(o.m.get(), &QAbstractItemModel::dataChanged);
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(basliklar().isEmpty());
        QTRY_VERIFY(std::any_of(degisti.cbegin(), degisti.cend(), [&](const QList<QVariant>& s) {
            return s[0].toModelIndex().row() == o.m->notaKay(n) && s[2].value<QList<int>>().contains(DefterModeli::OncekilerRolu);
        }));
        // Değişmeyen sürüm listesi bildirilmez.
        degisti.clear();
        o.m->kitapAyarla(KITAP);
        QTest::qWait(300);
        QCOMPARE(degisti.size(), 0);
        anytype::defter_kaydi::oncekiYaz(*o.depo, n, {QString(), u"Anytype"_s, simdi(), u"telefonda"_s});
        // Not silinince kayıtları da gider.
        o.m->notSil(n);
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(anytype::defter_kaydi::oncekiler(*o.depo, n).isEmpty());
        QVERIFY(!o.depo->durum(anytype::defter_kaydi::SURUM_ONEKI + n));
    }

    void test_duzenlerken_silinen_not_kaybolmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        o.m->notYaz(n, u"uzun emek"_s);
        o.disaridanSil(n);
        QTRY_VERIFY(!o.isaret->ozet().isaret(n));
        QTRY_COMPARE_WITH_TIMEOUT(yeniden.size(), 1, 5000);
        const QString yeni = yeniden[0].at(0).toString();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"<silinmiş>"_s);
        QCOMPARE(o.notMetni(yeni), u"uzun emek"_s);
        QTRY_VERIFY(o.m->notaKay(yeni) >= 0);
    }

    // ---- Not al (Görev 9) ----

    // "Not al"ın taslağı: Defter'de yazılacak boş satır, kayıt değildir; ilk yazıyla kendi anahtarı, yeri ve alıntısıyla
    // NOT_RENGI kaydı olur (metni boyamaz). Boş bırakılan taslak kaybolur, kayıt doğmaz.
    void not_al_taslagi_ilk_yaziyla_kaydolur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.modelKur());
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        const int nokta = anytype::cumleSonu(b, 240);
        const Isaret t = notAlTaslagi(b, KITAP, 200, 240, nokta, 0, int(b.sayfalar.size()), simdi());
        QSignalSpy biten(o.m.get(), &DefterModeli::taslakBitti);
        QCOMPARE(o.m->notAl(QVariant::fromValue(t)), t.anahtar);
        QTRY_VERIFY(o.m->notaKay(t.anahtar) >= 0);
        const int s = o.m->notaKay(t.anahtar);
        QVERIFY(o.rol(s, DefterModeli::DevamRolu).toBool());   // boşalınca silme sorulmaz
        QVERIFY(o.rol(s, DefterModeli::TaslakRolu).toBool());
        QCOMPARE(o.gosterilen(t.anahtar), QString());
        QVERIFY(o.isaret->kitapIsaretleri(KITAP).isEmpty());
        // Panel hangi sayfanın notu olduğunu söyler: taslakta, kayıtta, başka sayfada; bilinmeyen anahtarda boş.
        const auto yer = [&](int ofset) { return u"s. %1"_s.arg(b.sayfalar.at(konum::sayfaSirasi(b, ofset)).no.value_or(-1)); };
        QCOMPARE(o.m->notYeri(t.anahtar), yer(nokta - 1));
        QCOMPARE(o.m->notYeri(u"yok"_s), QString());
        o.m->notYaz(t.anahtar, u"- ilk **söz**"_s);
        o.m->yazimlariBosalt();
        QTRY_COMPARE(o.isler.size(), 1);
        QCOMPARE(o.isler[0], (QStringList{KITAP, t.anahtar, u"- ilk **söz**"_s}));
        QVERIFY(o.yerlesti());
        const Isaret i = *o.isaret->ozet().isaret(t.anahtar);
        QCOMPARE(i.notMetni, u"ilk söz"_s);
        QCOMPARE(o.m->notYeri(t.anahtar), yer(nokta - 1));
        QCOMPARE(i.renk, NOT_RENGI);
        QCOMPARE(i.tur, TUR_VURGU);
        QCOMPARE(i.secili, t.secili);
        QCOMPARE(i.sonKonum, t.sonKonum);
        QTRY_VERIFY(!o.rol(o.m->notaKay(t.anahtar), DefterModeli::TaslakRolu).toBool());
        QCOMPARE(biten.size(), 1);
        QCOMPARE(biten.first().at(0).toString(), t.anahtar);
        QVERIFY(biten.first().at(1).toBool());   // kaydoldu: okuyucu noktayı kayıt gelene dek tutar

        // İkinci taslak boş bırakılır: satır gider, kayıt doğmaz.
        const int ileri = Ortam::sonrakiSayfa(200) + 5;
        const Isaret t2 = notAlTaslagi(b, KITAP, ileri, ileri + 20, anytype::cumleSonu(b, ileri + 20), 0,
                                       int(b.sayfalar.size()), simdi());
        QCOMPARE(o.m->notAl(QVariant::fromValue(t2)), t2.anahtar);
        QTRY_VERIFY(o.m->notaKay(t2.anahtar) >= 0);
        QCOMPARE(o.m->notYeri(t2.anahtar), yer(ileri));
        QVERIFY(o.m->notYeri(t2.anahtar) != o.m->notYeri(t.anahtar));
        o.m->notYaz(t2.anahtar, u"  "_s);
        o.m->taslakBirak(t2.anahtar);
        QTRY_COMPARE(o.m->notaKay(t2.anahtar), -1);
        QCOMPARE(biten.size(), 2);
        QCOMPARE(biten.last().first().toString(), t2.anahtar);
        QVERIFY(!biten.last().at(1).toBool());   // bırakıldı
        QVERIFY(!o.isaret->ozet().isaret(t2.anahtar));
        QCOMPARE(o.isler.size(), 1);
    }

    // Boş bırakılan taslağın satırı plan gelene dek listede kalır. O arada aynı sayfaya yeniden "Not al" ölmekte olan satıra
    // bağlanmaz: bağlanırsa satır gidince imleç komşu nota düşer, yazılanlar başka sayfanın notuna karışırdı.
    void not_al_birakilan_taslagin_satirina_baglanmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.modelKur());
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        const auto taslak = [&] {
            return notAlTaslagi(b, KITAP, 200, 240, anytype::cumleSonu(b, 240), 0, int(b.sayfalar.size()), simdi());
        };
        const Isaret t1 = taslak(), t2 = taslak();
        QVERIFY(t1.anahtar != t2.anahtar);
        QCOMPARE(o.m->notAl(QVariant::fromValue(t1)), t1.anahtar);
        QTRY_VERIFY(o.m->notaKay(t1.anahtar) >= 0);
        o.m->taslakBirak(t1.anahtar);
        QVERIFY(o.m->notaKay(t1.anahtar) >= 0);   // satır daha duruyor
        QCOMPARE(o.m->notAl(QVariant::fromValue(t2)), t2.anahtar);
        QTRY_VERIFY(o.m->notaKay(t2.anahtar) >= 0 && o.m->notaKay(t1.anahtar) < 0);
        QTest::qWait(200);
        QVERIFY(o.rol(o.m->notaKay(t2.anahtar), DefterModeli::TaslakRolu).toBool());
    }

    // Aynı kitap sayfasında vurgusuz not varsa "Not al" yeni kayıt açmaz, o grubun devamıdır (§7.9, 8c): son parça bu
    // cihazınsa imleç onun sonunda; başka cihazınsa grubun devam satırında.
    void not_al_ayni_sayfada_grubun_devami()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"benim"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        const auto taslak = [&](int bas) {
            return notAlTaslagi(b, KITAP, bas, bas + 10, anytype::cumleSonu(b, bas + 10), 0, int(b.sayfalar.size()), simdi());
        };
        const int satirlar = o.m->rowCount();
        QCOMPARE(o.m->notAl(QVariant::fromValue(taslak(205))), n);
        QTest::qWait(200);
        QCOMPARE(o.m->rowCount(), satirlar);

        const QString tel = o.telefonNotu(u"telefonda"_s);
        QTRY_VERIFY(o.m->notaKay(tel) >= 0 && !o.m->bosDevam(tel).isEmpty());
        const QString devam = o.m->bosDevam(tel);
        QCOMPARE(o.m->notAl(QVariant::fromValue(taslak(210))), devam);
        QVERIFY(!o.m->notYeri(devam).isEmpty());
        QCOMPARE(o.m->notYeri(devam), o.m->notYeri(n));
    }

    // Vurgunun notu: kaydı olan notsuz vurgu da taslak satırı açar; yazılan vurgunun kendi kaydına gider (renk kalır).
    void not_al_vurgunun_notu()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString v = o.notEkle(u"x"_s, BOLUM, 200, 40, renkBasvurusu(2, TUR_VURGU));
        Isaret bos = *o.isaret->ozet().isaret(v);
        bos.notMetni.clear();
        IsaretPlani p;
        p.guncellenen << bos;
        o.isaret->planUygula(p);
        QVERIFY(o.yerlesti());
        QVERIFY(o.modelKur());
        QCOMPARE(o.m->notaKay(v), -1);
        QCOMPARE(o.m->notAl(QVariant::fromValue(*o.isaret->ozet().isaret(v))), v);
        QTRY_VERIFY(o.m->notaKay(v) >= 0);
        o.m->notYaz(v, u"vurgunun notu"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(v), u"vurgunun notu"_s);
        QCOMPARE(o.isaret->ozet().isaret(v)->renk, renkBasvurusu(2, TUR_VURGU));
        QCOMPARE(o.isaret->kitapIsaretleri(KITAP).size(), 1);
    }

    // Görev 9b (§7.10): vurgu notu vurgunun rengini taşır (renkYuvasi; vurgusuzda -1); vurgunun rengi değişince notun da
    // değişir (satır yerinde güncellenir). Sayfada vurgu notları vurgusuzların altında, metindeki sırayla.
    void renk_degisince_not_rengi_degisir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"vurgusuz"_s, BOLUM, 260, 20);
        const QString sonra = o.notEkle(u"metinde sonra"_s, BOLUM, 240, 10, renkBasvurusu(2, TUR_VURGU));
        const QString once = o.notEkle(u"metinde önce"_s, BOLUM, 200, 10, renkBasvurusu(4, TUR_VURGU));
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0 && o.m->notaKay(sonra) >= 0 && o.m->notaKay(once) >= 0);
        QVERIFY(o.m->notaKay(n) < o.m->notaKay(once));
        QVERIFY(o.m->notaKay(once) < o.m->notaKay(sonra));
        QCOMPARE(o.rol(o.m->notaKay(n), DefterModeli::RenkYuvasiRolu).toInt(), -1);
        QCOMPARE(o.rol(o.m->notaKay(sonra), DefterModeli::RenkYuvasiRolu).toInt(), 2);
        QCOMPARE(o.rol(o.m->notaKay(once), DefterModeli::RenkYuvasiRolu).toInt(), 4);
        const int satir = o.m->notaKay(sonra);
        QSignalSpy degisim(o.m.get(), &QAbstractItemModel::dataChanged);
        Isaret i = *o.isaret->ozet().isaret(sonra);
        i.renk = renkBasvurusu(5, TUR_VURGU);
        IsaretPlani p;
        p.guncellenen << i;
        o.isaret->planUygula(p);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.rol(o.m->notaKay(sonra), DefterModeli::RenkYuvasiRolu).toInt(), 5);
        QCOMPARE(o.m->notaKay(sonra), satir);   // yerinde
        QVERIFY(!degisim.isEmpty());
        QCOMPARE(o.gosterilen(sonra), u"metinde sonra"_s);
    }

    // Silme onayından sonra (§7.3): "Not al"ın kaydı (metni boyamayan) bütünüyle silinir; renkli vurgunun yalnız notu.
    void not_silinince_vurgu_kalir_not_al_kaydi_gider()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"not alınan"_s);
        const QString v = o.notEkle(u"vurgunun"_s, BOLUM, Ortam::sonrakiSayfa(200) + 5, 20, renkBasvurusu(1, TUR_VURGU));
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0 && o.m->notaKay(v) >= 0);
        o.m->notYaz(n, QString());
        o.m->notSil(n);
        o.m->notYaz(v, QString());
        o.m->notSil(v);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"<silinmiş>"_s);
        QTRY_COMPARE(o.notMetni(v), QString());
        QCOMPARE(o.isaret->ozet().isaret(v)->renk, renkBasvurusu(1, TUR_VURGU));
        QTRY_VERIFY(o.m->notaKay(n) < 0 && o.m->notaKay(v) < 0);
    }

    // Notlar ekranının düzenleyicisi aynı metni görür: düzenleme metni (biçimli) ve salt okunurluk.
    void not_durumu_defterdekiyle_ayni()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"Bir *not*"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const QVariantMap d = o.m->notDurumu(n);
        QCOMPARE(d.value(u"metin"_s).toString(), o.gosterilen(n));
        QCOMPARE(d.value(u"saltOkunur"_s).toBool(), false);
        QVERIFY(o.m->notDurumu(u"yok"_s).isEmpty());
    }

    void test_bosalan_not_sorulmadan_silinmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, u"  \n"_s);
        o.m->yazimlariBosalt();
        QTest::qWait(100);
        QCOMPARE(o.notMetni(n), u"asıl"_s);
        o.m->notGeriAl(n);
        QCOMPARE(o.gosterilen(n), u"asıl"_s);
        QCOMPARE(o.m->bekleyenYazim(), 0);
        o.m->notYaz(n, QString());
        o.m->notSil(n);
        QTRY_COMPARE(o.isler.size(), 1);
        QCOMPARE(o.isler[0], (QStringList{KITAP, n, QString()}));
        QVERIFY(o.notMetni(n).isEmpty() || o.notMetni(n) == u"<silinmiş>"_s);
        QTRY_COMPARE(o.m->notaKay(n), -1);
    }

    // Silme tuşuyla ağır ağır boşaltılan not: kısalan hâli arada kendiliğinden kaydedilir. "Hayır" ve kapanıştaki sessiz geri
    // dönüş silmeye başlamadan önceki metni getirir, yazar.
    void silinirken_kisalan_not_butunuyle_doner()
    {
        const QString tam = u"Bu bahiste kalbin hâlleri anlatılır; üçüncü söz de burada."_s;
        Ortam o;
        o.saat = simdi();
        QVERIFY(o.baslat());
        const QString n = o.notEkle(tam);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const auto bosalt = [&](QString s) {
            while (!s.isEmpty()) {
                s.chop(1);
                o.m->notYaz(n, s);
                if (s.size() == 27 || s.size() == 4) {   // saat dolmuş gibi
                    o.m->yazimlariBosalt();
                    if (!o.yerlesti() || o.notMetni(n) != s.trimmed())
                        return false;
                }
            }
            return true;
        };
        QVERIFY(bosalt(tam));
        QCOMPARE(o.m->silmeBekleyen(), n);
        o.m->notGeriAl(n);
        QCOMPARE(o.gosterilen(n), tam);
        QCOMPARE(o.m->bekleyenYazim(), 0);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), tam);
        // Silmeden önce yazılan ek de geri gelir.
        const QString ekli = tam + u" Bir de bu."_s;
        o.m->notYaz(n, ekli);
        *o.saat += 1000;
        QVERIFY(bosalt(ekli));
        o.m->notGeriAl(n);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), ekli);
        // Soru sorulmadan kapanış: başka kitap ve pencerenin yıkılması.
        QVERIFY(bosalt(ekli));
        o.m->kitapAyarla(QString());
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), ekli);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QVERIFY(bosalt(ekli));
        o.m.reset();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), ekli);
    }

    // Her blok ve satır içi işaretle: önekin boşluğunun, işaretin silinmesi yazı sayılmaz. Hızlı silmede kayıt araya girmez, yavaşta
    // her adım kaydedilir.
    void silinirken_isaretler_yazi_sayilmaz_data()
    {
        QTest::addColumn<QString>("tam");
        QTest::addColumn<bool>("yavas");
        for (const QString& s : {u"düz yazı"_s, u"# başlık"_s, u"## başlık"_s, u"### başlık"_s, u"- madde"_s, u"1. sıra"_s, u"> alıntı"_s,
                                 u"[ ] yapılacak"_s, u"[x] bitti"_s, u"söz **kalın**"_s, u"*italik* söz"_s, u"***ikisi***"_s,
                                 u"yıldız \\* ve tire"_s, u"\\- tireyle"_s, u"giriş\n- bir **kalın**\n- iki\n[ ] üç"_s})
            for (const bool yavas : {false, true})
                QTest::addRow("%s%s", qPrintable(QString(s).replace(u'\n', u'|')), yavas ? " yavaş" : " hızlı") << s << yavas;
    }
    void silinirken_isaretler_yazi_sayilmaz()
    {
        QFETCH(QString, tam);
        QFETCH(bool, yavas);
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"x"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, tam);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        o.m->kitapAyarla(QString());   // yazma bitti
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QTRY_COMPARE(o.gosterilen(n), tam);
        const QString kayit = o.notMetni(n);
        for (QString s = tam; !s.isEmpty();) {
            s.chop(1);
            o.m->notYaz(n, s);
            if (yavas) {
                o.m->yazimlariBosalt();
                QVERIFY(o.yerlesti());
            }
        }
        QCOMPARE(o.m->silmeBekleyen(), n);
        o.m->notGeriAl(n);
        QVERIFY(o.yerlesti());
        QTest::qWait(20);
        QCOMPARE(o.gosterilen(n), tam);
        QCOMPARE(o.notMetni(n), kayit);
    }

    // Telefonla ortak durumlar (tasarım N6), her biri üç hızla ("Hayır"la ve yanıtsız kapanışla): 1500 ms'de her hâl durur ve kaydedilir.
    // `beklenen`: geri gelen metin, ardından "Önceki sürüm" olarak saklananlar.
    void silinen_notta_duran_yazi_yitmez_data()
    {
        using Adim = std::function<void(Silme&, qint64)>;
        QTest::addColumn<QString>("metin");
        QTest::addColumn<QStringList>("beklenen");
        QTest::addColumn<Adim>("adim");
        QTest::addColumn<qint64>("ara");
        const QList<qint64> hepsi{5, 300, 1500}, hizli{5, 300}, yavas{1500};
        const auto ekle = [&](const char* ad, const QString& metin, const QStringList& beklenen, const QList<qint64>& aralar, const Adim& adim) {
            for (const qint64 ara : aralar)
                QTest::addRow("%s, %lld ms", ad, static_cast<long long>(ara)) << metin << beklenen << adim << ara;
        };
        const QString& u = UZUN_NOT;
        // Silerken girip hemen silinen harf iz bırakmaz; durduysa iki metin de kalır.
        const Adim ikiHarf = [](Silme& d, qint64 a) { d.sil(a, 40); d.ekle(u"s"_s, a); d.sil(a, 12); d.ekle(u"x"_s, a); d.sil(a); };
        ekle("yalnız silme", u, {u}, hepsi, [](Silme& d, qint64 a) { d.sil(a); });
        ekle("iki kaçak harf", u, {u}, hizli, ikiHarf);
        ekle("duran iki kaçak harf", u, {u, u.first(12) + u"x"_s}, yavas, ikiHarf);
        ekle("uzun parçada duran harf", u, {u.first(40) + u"s"_s, u}, yavas, [](Silme& d, qint64 a) { d.sil(a, 40); d.ekle(u"s"_s, a); d.sil(a); });
        const QString ucta = QString(u).remove(50, 10);
        ekle("iki ayrı yerden silerken", u, {QString(ucta).remove(20, 10), u}, hizli, [ucta](Silme& d, qint64 a) {
            for (const QString& y : {ucta, QString(ucta).insert(20, u's'), ucta, QString(ucta).remove(20, 10)})
                d.yaz(y, a);
            d.dursun();
            d.sil(a);
        });
        // Yanlışlıkla girip hemen silinen yazı, ne kadar uzun olsa da sayılmaz.
        for (const QString& soz : {u"karşılaştırma"_s, u"https://ornek.org/uzun/bir/adres/ki/notun/yarisindan/uzun"_s}) {
            ekle(qPrintable(u"silip "_s + soz), u, {u}, {5}, [soz](Silme& d, qint64) { d.yaz(QString()); d.yaz(soz, 300); d.yaz(QString()); });
            ekle(qPrintable(u"notun içine "_s + soz), u, {u}, hepsi, [soz](Silme& d, qint64 a) {
                d.sil(a, 30); d.kaydet(); d.yaz(d.alan + soz, 300); d.sil(5);
            });
        }
        // Duran düzeltme geri gelir; ondan uzun eskisinde onda olmayan söz varsa eskisi de saklanır.
        const auto dene = [&](const char* ad, const QString& metin, const QStringList& beklenen, const QList<qint64>& aralar, const Adim& adim) {
            ekle(ad, metin, beklenen, aralar, [adim](Silme& d, qint64 a) { adim(d, a); d.dursun(); d.sil(a); });
        };
        const QString saat = u"saat 5'te"_s, yedi = u"saat 7'de"_s;
        dene("saat", saat, {yedi}, hepsi, [](Silme& d, qint64 a) { d.sil(a, 5); d.ekle(u"7'de"_s, a); });
        dene("fazla harfi silip bırakmak", saat, {yedi}, hizli, [](Silme& d, qint64 a) { d.sil(a, 5); d.ekle(u"7'dee"_s, a); d.sil(a, 9); });
        dene("kısa söz", u"sut"_s, {u"cay"_s}, hepsi, [](Silme& d, qint64 a) { d.yaz(QString(), a); d.yaz(u"cay"_s, a); });
        const QString sonu = u.chopped(10) + u"tamam"_s, yeni = u"Baştan yazdığım not, eskisinin yarısından uzun oldu"_s;
        dene("son sözler", u, {sonu, u}, hepsi, [sonu](Silme& d, qint64 a) { d.sil(a, int(sonu.size()) - 5); d.yaz(sonu, a); });
        dene("sonuna eklemek", u, {u + u"!"_s}, hepsi, [](Silme& d, qint64 a) { d.ekle(u"!"_s, a); });
        dene("sonuna söz eklemek", u, {u + u" bugün"_s}, hepsi, [](Silme& d, qint64 a) { d.yaz(d.alan + u" bugün"_s, a); });
        dene("üstüne yapıştırmak", u, {yeni, u}, hepsi, [yeni](Silme& d, qint64 a) { d.yaz(yeni, a); });
        // Durmuş kısa yazı önceki metnin yanında saklanır; birkaçı varsa sonuncusu.
        dene("yerine kısa söz", u, {u, u"çay al"_s}, hepsi, [](Silme& d, qint64 a) { d.sil(a); d.yaz(u"çay al"_s, a); });
        dene("iki kısa söz", u, {u, u"tamam"_s}, hepsi, [](Silme& d, qint64 a) {
            d.yaz(QString(), a); d.yaz(u"cumaya sorulacak"_s, a); d.dursun(); d.yaz(QString(), a); d.yaz(u"tamam"_s, a);
        });
        dene("sözleri zaten notta", u, {u}, hepsi, [](Silme& d, qint64 a) { d.sil(a); d.yaz(u"süt al"_s, a); });
        const QString uzadi = u + u"\nyeni bir paragraf"_s;
        dene("yeni paragraf", u, {uzadi.first(50) + u"s"_s, uzadi}, hepsi, [uzadi](Silme& d, qint64 a) {
            d.ekle(uzadi.sliced(UZUN_NOT.size()), a); d.dursun(); d.sil(a, 50); d.ekle(u"s"_s, a);
        });
        // Geri almak ve silineni yeniden yazmak önceki metni parçaya indirmez: parça durduysa ikisi de kalır.
        const auto geriAl = [&](const char* ad, const QString& parca, const Adim& adim) {
            ekle(ad, u, {u}, {5}, adim);
            ekle(ad, u, {parca, u}, yavas, adim);
        };
        geriAl("kısmi geri al", u.first(50), [](Silme& d, qint64 a) { d.sil(a, 5); d.yaz(UZUN_NOT.first(50), a); d.sil(a); });
        geriAl("silineni yeniden yazmak", u.first(40), [](Silme& d, qint64 a) { d.sil(a, 10); d.ekle(UZUN_NOT.sliced(10, 30), a); d.sil(a); });
        const QString bir = QString(u).remove(40, 12), iki = QString(bir).remove(20, 10);
        geriAl("ayrı yerlerden silip bir adım geri almak", bir, [bir, iki](Silme& d, qint64 a) {
            for (const QString& y : {bir, iki, iki.sliced(8), iki, bir})
                d.yaz(y, a);
            d.sil(a);
        });
        // Ara vermeden yazılıp yalnız 5 sn sınırıyla kaydedilen yazı da durmuş sayılır.
        const QString uzunYazi = u"hiç durmadan yazılan uzun bir not"_s;
        for (const QString& eski : {u"kısa not"_s, UZUN_NOT})
            ekle(eski.size() < 10 ? "durmadan yazılan, kısa nottan" : "durmadan yazılan, uzun nottan", eski,
                 eski.size() < 10 ? QStringList{uzunYazi.first(24)} : QStringList{eski, uzunYazi.first(24)}, {200},
                 [uzunYazi](Silme& d, qint64 a) {
                     d.yaz(QString(), a);
                     d.ekle(uzunYazi.first(24), a);   // 25. değişiklikte 5 sn dolar
                     d.yaz(QString(), a);
                 });
        // Yazısı olmayan işaret (boş madde, boş kutu) geri gelecek metin sayılmaz.
        for (const QString& isaret : {u"[ ] "_s, u"- "_s, u"  \n"_s})
            dene(qPrintable(u"çıplak işaret '"_s + isaret.trimmed() + u"'"_s), u"sut"_s, {u"sut"_s}, hepsi,
                 [isaret](Silme& d, qint64 a) { d.yaz(QString(), a); d.yaz(isaret, a); });
    }
    void silinen_notta_duran_yazi_yitmez()
    {
        using Adim = std::function<void(Silme&, qint64)>;
        QFETCH(QString, metin);
        QFETCH(QStringList, beklenen);
        QFETCH(Adim, adim);
        QFETCH(qint64, ara);
        Ortam o;
        QVERIFY(Silme::ac(o));
        for (const bool kapat : {false, true}) {
            Silme d{o};
            QVERIFY(d.hazirla(metin));
            QSignalSpy saklanan(o.m.get(), &DefterModeli::oncekiSaklandi);
            adim(d, ara);
            QCOMPARE(d.bitti(kapat), beklenen);
            QCOMPARE(saklanan.size(), 0);   // kendi yazısı "başka yerde değişmiş" sayılmaz
        }
    }

    // Tohumlu rastgele silme, yazma ve geri alma: duran (1 sn ya da kayıt), yazısı olan ve yalnız kısaltma olmayan metinlerle ilk
    // metnin en uzununun ve sonuncusunun her sözcüğü sonunda notta ya da saklanan sürümdedir. Hiçbiri durmadıysa not olduğu gibi döner.
    void rastgele_dizilerde_duran_yazi_yitmez()
    {
        const auto sozler = [](const QString& m) {
            const QString duz = anytype::NotBloklari::duzMetin(anytype::NotBloklari::bloklar(m));
            const QStringList l = duz.split(QRegularExpression(u"\\s+"_s), Qt::SkipEmptyParts);
            return QSet<QString>(l.cbegin(), l.cend());
        };
        const auto kisaltma = [](const QString& uzun, const QString& kisa) {
            for (qsizetype i = 0; kisa.size() <= uzun.size() && i <= kisa.size(); ++i)
                if (uzun.startsWith(kisa.first(i)) && uzun.endsWith(kisa.sliced(i)))
                    return true;
            return false;
        };
        const QString harfler = u"abcçdeğıü "_s;
        Ortam o;
        QVERIFY(Silme::ac(o));
        QRandomGenerator r(20261225);
        int saklanan = 0, ciplak = 0;
        for (int tur = 0; tur < 80; ++tur) {
            const QByteArray ad = "tur " + QByteArray::number(tur);
            Silme d{o};
            QVERIFY2(d.hazirla(UZUN_NOT), ad);
            QStringList yigin{UZUN_NOT}, ekleyen{UZUN_NOT};
            QString duran = UZUN_NOT;
            for (int i = 0; i < 30; ++i) {
                QString y = d.alan;
                const int secim = r.bounded(20);
                if (secim < 10 && !y.isEmpty()) {
                    y.remove(r.bounded(int(y.size())), r.bounded(1, 25));
                } else if (secim < 14 && yigin.size() > 1) {
                    yigin.removeLast();
                    y = yigin.takeLast();
                } else if (secim == 14) {
                    y = QStringList{QString(), u"[ ] "_s, u"- "_s}.at(r.bounded(3));
                } else {
                    QString ek;
                    for (int k = r.bounded(1, 15); k > 0; --k)
                        ek += harfler.at(r.bounded(int(harfler.size())));
                    y.insert(r.bounded(int(y.size()) + 1), ek);
                }
                yigin << y;
                if (y == d.alan)
                    continue;
                if (!d.yaz(y, QList<qint64>{50, 300, 700, 1200}.at(r.bounded(4))))
                    continue;
                if (sozler(y).isEmpty())
                    ++ciplak;
                else if (!kisaltma(duran, y))
                    ekleyen << y;
                duran = y;
            }
            d.yaz(QString());
            if (o.m->silmeBekleyen() != d.n)
                continue;
            const QStringList kalan = d.bitti(tur % 4 == 0);
            saklanan += int(kalan.size()) - 1;
            QSet<QString> hepsi;
            for (const QString& m : kalan)
                hepsi += sozler(m);
            QString enUzun;
            for (const QString& m : std::as_const(ekleyen))
                if (m.size() >= enUzun.size())
                    enUzun = m;
            QVERIFY2(hepsi.contains(sozler(enUzun)), ad + ": " + enUzun.toUtf8() + " / " + kalan.join(u" | "_s).toUtf8());
            QVERIFY2(hepsi.contains(sozler(ekleyen.last())), ad + ": " + ekleyen.last().toUtf8() + " / " + kalan.join(u" | "_s).toUtf8());
            if (ekleyen.size() == 1)
                QCOMPARE(kalan, QStringList{UZUN_NOT});
        }
        QVERIFY2(saklanan > 25, QByteArray::number(saklanan));
        QVERIFY2(ciplak > 10, QByteArray::number(ciplak));
    }

    // Başka nota geçmek önceki metni unutturur; yazısı silinip sorusu yanıtlanmamış notunki kalır.
    void baska_nota_yazmak_onceki_metni_unutturur()
    {
        Ortam o;
        QVERIFY(Silme::ac(o));
        const QString n2 = o.notEkle(u"öteki not"_s, BOLUM, 400);
        Silme a{o};
        QVERIFY(a.hazirla(UZUN_NOT));
        a.sil(100);
        o.m->notYaz(n2, u"öteki not uzadı"_s);
        a.kaydet();
        QCOMPARE(a.bitti(true), QStringList{UZUN_NOT});
        QCOMPARE(o.notMetni(n2), u"öteki not uzadı"_s);
        Silme b{o};
        QVERIFY(b.hazirla(UZUN_NOT));
        b.sil(100, 30);
        o.m->notYaz(n2, u"öteki not"_s);
        b.kaydet();
        b.sil(100);
        QCOMPARE(b.bitti(false), QStringList{UZUN_NOT.first(30)});
    }

    // Yanındaki yazı, yazım düşünce de o arada yeniden yazılınca da yitmez; kayıt zaten önceki metinse de yazılır. "Evet" ikisini de
    // unutturur.
    void yanindaki_yazi_yazim_dusse_de_yitmez()
    {
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        for (const bool aradaYaz : {false, true}) {
            Silme d{o};
            QVERIFY(d.hazirla(UZUN_NOT));
            d.yaz(QString());
            d.yaz(u"çay al"_s);
            *o.saat += 2000;
            d.yaz(QString());
            o.veri->kaydetmeAyarla(false);
            o.m->notGeriAl(d.n);
            if (aradaYaz)   // düşen yazımın haberi gelmeden
                o.m->notYaz(d.n, UZUN_NOT + u" ek"_s);
            QVERIFY(o.yerlesti());
            QTRY_COMPARE(o.m->bekleyenYazim(), 1);
            QCOMPARE(d.saklananlar(), QStringList());
            QTRY_VERIFY(o.depo->durum(u"taslak.defter."_s + d.n).value_or(QString()).contains(u"çay al"_s));
            o.veri->kaydetmeAyarla(true);
            d.kaydet();
            QCOMPARE(anytype::defter_kaydi::notOku(*o.depo, d.n)->metin, aradaYaz ? UZUN_NOT + u" ek"_s : UZUN_NOT);
            QCOMPARE(d.saklananlar(), QStringList{u"çay al"_s});
            QVERIFY(!anytype::defter_kaydi::oncekiler(*o.depo, d.n).first().ad.isEmpty());
            QTRY_COMPARE(o.taslakMetni(d.n), std::nullopt);
        }
        Silme e{o};
        QVERIFY(e.hazirla(UZUN_NOT));
        e.yaz(QString());
        e.yaz(u"çay al"_s);
        e.dursun();
        e.yaz(QString());
        o.m->notSil(e.n);
        QVERIFY(o.yerlesti());
        QCOMPARE(e.saklananlar(), QStringList());
    }

    // Yazım düşerken sürdürülen düzenleme kaydın gerçek hâline göre yazılmıştır: kendi eski metnimiz "Önceki sürüm" olmaz; sonra
    // silinirse "Hayır", kapanış ve çökme duran metni getirir, "Evet" siler.
    void dusen_yazimin_ustune_yazilan_yitmez_data()
    {
        QTest::addColumn<QString>("son");
        for (const char* son : {"yazma", "hayır", "kapanış", "çökme", "evet"})
            QTest::newRow(son) << QString::fromUtf8(son);
    }
    void dusen_yazimin_ustune_yazilan_yitmez()
    {
        QFETCH(QString, son);
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        Silme d{o};
        QVERIFY(d.hazirla(u"eski not"_s));
        const QString duran = u"eski notun yerine yazılan, kaydı düşen metin"_s, ekli = duran + u" ve eki"_s;
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(d.n, duran);
        o.m->yazimlariBosalt();
        o.m->notYaz(d.n, son == u"yazma" ? ekli : QString());   // düşen yazımın haberi gelmeden
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(d.n), u"eski not"_s);
        QTRY_COMPARE(o.taslakMetni(d.n), std::optional<QString>(son == u"yazma" ? ekli : duran));
        o.veri->kaydetmeAyarla(true);
        if (son == u"yazma") {
            d.kaydet();
        } else if (son == u"hayır") {
            o.m->notGeriAl(d.n);
        } else if (son == u"kapanış") {
            o.m->kitapAyarla(QString());
        } else if (son == u"evet") {
            o.m->notSil(d.n);
        } else {
            o.veri->durdur();
            o.m.reset();
            QVERIFY(o.yenidenAc());
            QTRY_VERIFY(o.notMetni(d.n) != u"eski not"_s);
        }
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(d.n), son == u"evet" ? u"<silinmiş>"_s : son == u"yazma" ? ekli : duran);
        QCOMPARE(d.saklananlar(), QStringList());
        QTRY_COMPARE(o.taslakMetni(d.n), std::nullopt);
    }

    // Aynı notun yeni yazımı sıradayken eskisi düştü (veritabanı kilitliydi): düşen metin alana dönmez, yenisinin üstüne yazılmaz;
    // yenisi kaydın gerçek hâline göre yazılır ve düşenin yanındaki yazıyı da taşır.
    void yenisi_siradayken_dusen_yazim_onu_ezmez_data()
    {
        QTest::addColumn<QString>("son");
        for (const char* son : {"yazma", "yanındaki", "ikisi de düşer", "ikisi de düşer, kapanış", "evet", "yeni not", "yeni not, kapanış", "kapanış"})
            QTest::newRow(son) << QString::fromUtf8(son);
    }
    void yenisi_siradayken_dusen_yazim_onu_ezmez()
    {
        QFETCH(QString, son);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        Silme d{o};
        QVERIFY(d.hazirla(u"eski not"_s));
        const bool yeniNot = son.startsWith(u"yeni not"), kapanis = son.endsWith(u"kapanış"), ikisi = son.startsWith(u"ikisi");
        if (yeniNot) {
            const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
            const Isaret t = notAlTaslagi(b, KITAP, 900, 940, anytype::cumleSonu(b, 940), 0, int(b.sayfalar.size()), simdi());
            d.n = o.m->notAl(QVariant::fromValue(t));
        }
        if (son == u"yanındaki") {
            o.m->notYaz(d.n, UZUN_NOT);
            *o.saat += 2000;
            o.m->notYaz(d.n, u"çay"_s);
            *o.saat += 2000;
            o.m->notYaz(d.n, QString());
        }
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        const QString eski = u"önce yazılan metin"_s, yeni = u"sonra yazılan daha uzun metin"_s;
        o.veri->kaydetmeAyarla(false);
        if (son == u"yanındaki") {
            o.m->notGeriAl(d.n);
        } else {
            o.m->notYaz(d.n, eski);
            o.m->yazimlariBosalt();
        }
        if (!ikisi)
            o.veri->kaydetmeAyarla(true, true);   // veri iş parçacığının sırasında: ilk yazım düştükten sonra
        if (son == u"evet") {
            o.m->notYaz(d.n, QString());
            o.m->notSil(d.n);
        } else {
            o.m->notYaz(d.n, yeni);
            o.m->yazimlariBosalt();
        }
        if (kapanis)
            o.m.reset();
        QVERIFY(o.yerlesti());
        QTest::qWait(50);
        if (ikisi) {
            if (kapanis) {
                QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
                QVERIFY(o.modelKur());
            }
            QTRY_COMPARE(o.gosterilen(d.n), yeni);
            o.veri->kaydetmeAyarla(true);
        }
        if (o.m) {
            QCOMPARE(o.m->bekleyenYazim(), ikisi ? 1 : 0);
            d.kaydet();
            QCOMPARE(yeniden.size(), 0);
        }
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QCOMPARE(o.notMetni(d.n), son == u"evet" ? u"<silinmiş>"_s : yeni);
        QCOMPARE(d.saklananlar(), son == u"yanındaki" ? QStringList{u"çay"_s} : QStringList());
        QTRY_COMPARE(o.taslakMetni(d.n), std::nullopt);
    }

    // Hiç kaydedilememiş yeni not ("Not al" ya da başka yerde silinenin yerine) her denemede kendi anahtarıyla ve tek taslakla
    // bekler: yeniden açılınca bütün metniyle tek nottur, "Evet"ten sonra hiç yoktur.
    void reddedilen_yeni_not_tek_kalir_data()
    {
        QTest::addColumn<bool>("yerine");
        QTest::addColumn<int>("red");
        QTest::addColumn<QString>("son");
        for (const bool yerine : {false, true})
            for (const int red : {1, 4})
                for (const char* son : {"kayıt", "yeniden açılış", "kapanış", "evet", "haberden önce evet", "haberden önce hayır"})
                    QTest::addRow("%s, %d red, %s", yerine ? "silinenin yerine" : "not al", red, son) << yerine << red << QString::fromUtf8(son);
    }
    void reddedilen_yeni_not_tek_kalir()
    {
        QFETCH(bool, yerine);
        QFETCH(int, red);
        QFETCH(QString, son);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const auto taslaklar = [&] {
            QStringList l;
            for (const auto& [a, d] : o.depo->durumlar(u"taslak.defter."_s))
                l << a.sliced(14);
            return l;
        };
        QString n, metin = u"ilk parça"_s;
        o.veri->kaydetmeAyarla(false);
        if (yerine) {
            o.veri->kaydetmeAyarla(true);
            n = o.notEkle(u"asıl"_s);
            QTRY_VERIFY(o.m->notaKay(n) >= 0);
            o.veri->kaydetmeAyarla(false);
            o.m->notYaz(n, metin);
            o.disaridanSil(n);
            QTRY_VERIFY(!o.isaret->ozet().isaret(n));
        } else {
            const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
            n = o.m->notAl(QVariant::fromValue(
                notAlTaslagi(b, KITAP, 900, 940, anytype::cumleSonu(b, 940), 0, int(b.sayfalar.size()), simdi())));
            o.m->notYaz(n, metin);
        }
        for (int i = 0; i < red; ++i) {
            o.m->yazimlariBosalt();
            QVERIFY(o.yerlesti());
            if (i == 0 && yerine) {   // anahtar yalnız silinenin yerine yazılırken, bir kez değişir
                QTRY_VERIFY(taslaklar().size() == 1 && taslaklar().first() != n);
                n = taslaklar().first();
            }
            QTRY_COMPARE(taslaklar(), QStringList{n});
            QTRY_COMPARE(o.m->bekleyenYazim(), 1);
            QTRY_VERIFY(o.m->notaKay(n) >= 0);
            QCOMPARE(o.gosterilen(n), metin);
            metin += u" ve %1. ek"_s.arg(i + 1);
            o.m->notYaz(n, metin);
            QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(metin));
            QCOMPARE(taslaklar(), QStringList{n});
        }
        const bool silindi = son.endsWith(u"evet");
        if (son.startsWith(u"haberden önce"))
            o.m->yazimlariBosalt();
        if (silindi) {
            o.m->notYaz(n, QString());
            if (son != u"evet")
                QVERIFY(o.yerlesti());
            o.m->notSil(n);
            QVERIFY(o.yerlesti());
            QTRY_COMPARE(taslaklar(), QStringList());
            QTRY_COMPARE(o.m->bekleyenYazim(), 0);
        }
        if (son == u"haberden önce hayır") {   // kaydı doğmadan silinen yazı da döner
            o.m->notYaz(n, QString());
            QVERIFY(o.yerlesti());
            QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(metin));
            QCOMPARE(o.m->silmeBekleyen(), n);
            o.m->notGeriAl(n);
            QCOMPARE(o.gosterilen(n), metin);
        }
        if (son == u"kapanış")
            o.m.reset();
        QVERIFY(o.yerlesti());
        o.veri->kaydetmeAyarla(true);
        if (son == u"kayıt") {
            o.m->yazimlariBosalt();
            QVERIFY(o.yerlesti());
            QTRY_COMPARE(taslaklar(), QStringList());
        }
        // Yeniden açılış (kapanışını yapamadan).
        o.veri->durdur();
        o.m.reset();
        QVERIFY(o.yenidenAc());
        QVERIFY(o.modelKur());
        QTRY_COMPARE(taslaklar(), QStringList());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QTRY_VERIFY(o.isaret->ozetVar() && o.isaret->bekleyenYazimSayisi() == 0);
        QStringList notlar;
        for (const Isaret& i : o.isaret->kitapIsaretleri(KITAP))
            notlar << i.notMetni;
        QCOMPARE(notlar, silindi ? QStringList() : QStringList{metin});
    }

    // Yazım yoldayken alan boşaltıldı, yazım düştü ve uygulama soru yanıtlanmadan kapandı (ya da haber işlenmeden çöktü):
    // düşen metin yerel depodaki taslağındadır, yeniden açılınca döner; "Hayır"dan sonra da. Yazım başardıysa ya da "Evet"
    // dendiyse taslak kalmaz. Harf harf silinirken taslağa yazılan yarım metin düşen metnin yerini almaz.
    void yazim_yoldayken_bosaltilan_notun_metni_yitmez_data()
    {
        QTest::addColumn<QString>("not_");
        QTest::addColumn<bool>("harfHarf");
        QTest::addColumn<QString>("son");
        for (const char* n : {"yeni", "kayıtlı", "silinenin yerine"})
            for (const bool harf : {false, true})
                for (const char* son : {"kapanış", "kapanış, kayıt", "çökme", "hayır, çökme", "evet", "kaydedildi"})
                    QTest::addRow("%s, %s, %s", n, harf ? "harf harf" : "bir kerede", son)
                        << QString::fromUtf8(n) << harf << QString::fromUtf8(son);
    }
    void yazim_yoldayken_bosaltilan_notun_metni_yitmez()
    {
        QFETCH(QString, not_);
        QFETCH(bool, harfHarf);
        QFETCH(QString, son);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        // Uygulamadaki gibi: ölü modelin düşen yazımı belleğe alınsın (bağı Anytype'lı ilk model kurar).
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        QString n;
        if (not_ == u"yeni") {
            const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
            n = o.m->notAl(QVariant::fromValue(
                notAlTaslagi(b, KITAP, 900, 940, anytype::cumleSonu(b, 940), 0, int(b.sayfalar.size()), simdi())));
        } else {
            n = o.notEkle(u"asıl"_s);
        }
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const QString metin = u"yoldaki metin"_s;
        const QString kayitli = not_ == u"kayıtlı" ? u"asıl"_s : QString();
        o.veri->kaydetmeAyarla(son == u"kaydedildi");
        if (not_ == u"silinenin yerine") {
            o.m->notYaz(n, metin);
            o.disaridanSil(n);
            QTRY_VERIFY(!o.isaret->ozet().isaret(n));
        }
        // Olay döngüsü dönmeden: yazımın sonucu geldiğinde alan çoktan boş.
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        o.m->notYaz(n, metin);
        o.m->yazimlariBosalt();
        if (not_ == u"silinenin yerine") {
            QCOMPARE(yeniden.size(), 1);
            n = yeniden.at(0).at(0).toString();
        }
        if (harfHarf)
            for (qsizetype boy = metin.size() - 1; boy > 0; --boy)
                o.m->notYaz(n, metin.first(boy));
        o.m->notYaz(n, QString());
        if (son == u"evet")
            o.m->notSil(n);
        if (son.startsWith(u"hayır"))
            o.m->notGeriAl(n);
        if (son.startsWith(u"kapanış"))
            o.m.reset();
        if (son.endsWith(u"çökme"))
            o.veri->durdur();   // sıradakiler işlenir, haberleri bu tarafa ulaşmaz
        else
            QVERIFY(o.yerlesti());
        if (o.veri->servis())   // özet, sıradaki taslak yazımlarından önce gelebilir
            QMetaObject::invokeMethod(o.veri->servis(), [] {}, Qt::BlockingQueuedConnection);
        const auto taslaklar = [&] {   // metin ← taban
            QStringList l;
            for (const auto& [a, d] : o.depo->durumlar(u"taslak.defter."_s)) {
                const QJsonObject t = QJsonDocument::fromJson(d.toUtf8()).object();
                l << t.value(u"m"_s).toString() + u" ← "_s + t.value(u"t"_s).toString();
            }
            return l;
        };
        const auto notlar = [&] {
            QStringList l;
            for (const auto& i : o.isaret->kitapIsaretleri(KITAP))
                l << i.notMetni;
            return l;
        };
        if (son == u"kaydedildi" || son == u"evet")
            QCOMPARE(taslaklar(), QStringList());
        else if (not_ != u"silinenin yerine")
            QCOMPARE(taslaklar(), QStringList{metin + u" ← "_s + kayitli});
        else
            QVERIFY2(taslaklar().size() == 1 && taslaklar().first().startsWith(metin + u" ← "_s), qPrintable(taslaklar().join(u'|')));
        o.veri->kaydetmeAyarla(true);
        if (son == u"kapanış, kayıt") {   // Defter yeniden açılır, bekleyen metin kaydedilir
            QVERIFY(o.modelKur());
            o.m->yazimlariBosalt();
            QVERIFY(o.yerlesti());
            QCOMPARE(taslaklar(), QStringList());
            QCOMPARE(notlar(), QStringList{metin});
        }
        o.veri->durdur();
        o.m.reset();
        QVERIFY(o.yenidenAc());
        QVERIFY(o.modelKur());
        QTRY_COMPARE(taslaklar(), QStringList());
        QTRY_VERIFY(o.isaret->ozetVar() && o.isaret->bekleyenYazimSayisi() == 0);
        // Silme de kaydetmeyen kipte düştü: kayıtlı not duruyor.
        QCOMPARE(notlar(), son != u"evet" ? QStringList{metin} : kayitli.isEmpty() ? QStringList() : QStringList{kayitli});
        for (const auto& i : o.isaret->kitapIsaretleri(KITAP))
            QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, i.anahtar).isEmpty());
    }

    // Kaydı sayılan yazım silinmiş nota gitmişti (taslağı düştü), kurtarılan metnin yeni not olarak yazımı da düştü: taslağı hiç
    // yoktu. Alan o arada boşaltılıp uygulama çökse de metin yeniden açılınca döner.
    void kurtarilirken_dusen_metin_yitmez()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const QString metin = u"kurtarılan metin"_s;
        // İlk yazım işlendi, özeti daha gelmedi: bundan sonrakiler düşer.
        connect(o.veri, &VeriVekili::defterNotuYazildi, o.m.get(), [&] { o.veri->kaydetmeAyarla(false); });
        QString yeni;
        connect(o.m.get(), &DefterModeli::yenidenEklendi, o.m.get(), [&](const QString& a) {
            if (!yeni.isEmpty())
                return;
            yeni = a;
            for (qsizetype boy = metin.size() - 1; boy >= 0; --boy)
                o.m->notYaz(a, metin.first(boy));
            o.veri->durdur();   // haberler bu tarafa ulaşmaz
        });
        const auto k = o.depo->kayit(isaret_ns::NOT, n);
        o.depo->yerelSil(isaret_ns::NOT, n, Hlc::bicim(std::max(simdi(), Hlc::ms(k->hlc) + 1), 0, TELEFON));
        o.m->notYaz(n, metin);
        o.m->yazimlariBosalt();
        QTRY_VERIFY(!yeni.isEmpty());
        const auto taslaklar = o.depo->durumlar(u"taslak.defter."_s);
        QCOMPARE(taslaklar.size(), 1);
        QCOMPARE(QJsonDocument::fromJson(taslaklar.begin()->second.toUtf8()).object().value(u"m"_s).toString(), metin);
        o.m.reset();
        o.veri->kaydetmeAyarla(true);
        QVERIFY(o.yenidenAc());
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.depo->durumlar(u"taslak.defter."_s).isEmpty());
        QTRY_VERIFY(o.isaret->ozetVar() && o.isaret->bekleyenYazimSayisi() == 0);
        const auto l = o.isaret->kitapIsaretleri(KITAP);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().notMetni, metin);
    }

    // Alan boşaltılmadan silinen not (Notlar ekranının "Sil"i): yoldaki yazımı düşerse taslağı da kalmaz, yeniden açılışta metin
    // geri gelmez. Yazımı başka bir model (Defter paneli) başlatmış olabilir; onun yazılmamış yeni metni ise yitmez.
    void listeden_silinen_notun_dusen_metni_geri_gelmez_data()
    {
        QTest::addColumn<bool>("vurgu");
        QTest::addColumn<QString>("silen");
        QTest::addColumn<bool>("islendi");
        QTest::addColumn<bool>("duser");
        for (const bool vurgu : {false, true})
            for (const char* silen : {"aynı model", "ikinci model", "ikinci model, süren yazı"})
                for (const bool islendi : {false, true})
                    for (const bool duser : {true, false})
                        QTest::addRow("%s, %s, %s, %s", vurgu ? "vurgu" : "kayıtlı", silen, islendi ? "haberi gelmeden" : "yolda",
                                      duser ? "düşer" : "yazılır")
                            << vurgu << QString::fromUtf8(silen) << islendi << duser;
    }
    void listeden_silinen_notun_dusen_metni_geri_gelmez()
    {
        QFETCH(bool, vurgu);
        QFETCH(QString, silen);
        QFETCH(bool, islendi);
        QFETCH(bool, duser);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notEkle(u"asıl"_s, BOLUM, 200, 40, vurgu ? renkBasvurusu(2, TUR_VURGU) : QString());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        DefterModeli ikinci(o.veri, o.isaret, nullptr, kulliyat());
        ikinci.kitapAyarla(KITAP);
        QTRY_VERIFY(ikinci.hazir());
        const bool suren = silen.endsWith(u"süren yazı");
        Kapi kapi{o.veri};
        kapi.kapat();
        o.veri->kaydetmeAyarla(!duser);
        o.m->notYaz(n, u"yazılan"_s);
        o.m->yazimlariBosalt();
        if (suren)
            o.m->notYaz(n, u"yazılan ve süren"_s);
        o.veri->kaydetmeAyarla(true, true);   // yalnız ilk yazım düşer
        if (islendi) {
            kapi.ac();
            o.veriIslesin();
        }
        DefterModeli& m = silen == u"aynı model" ? *o.m : ikinci;
        QCOMPARE(m.gorulenNotuSil(n, u"yazılan"_s), DefterModeli::SilmeSonucu::Silindi);
        kapi.ac();
        QVERIFY(o.yerlesti());
        o.veriIslesin();
        QCOMPARE(o.taslaklar(), suren ? QStringList{u"yazılan ve süren"_s} : QStringList());
        QCOMPARE(o.notlar(), vurgu ? QStringList{QString()} : QStringList());
        ikinci.kitapAyarla(QString());
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), suren ? QStringList{u"yazılan ve süren"_s} : vurgu ? QStringList{QString()} : QStringList());
    }

    // Defter'in yazdığı not yoldayken bu bilgisayarda başka yoldan silindi (üstte açılan Notlar ekranı, okuma sayfası): "başka
    // yerde silinmişti" denip yeni not olarak geri eklenmez; yazımı düşse de.
    void baska_yoldan_silinen_not_geri_eklenmez_data()
    {
        QTest::addColumn<QString>("yol");
        QTest::addColumn<bool>("islendi");
        QTest::addColumn<bool>("duser");
        QTest::addColumn<bool>("kapanir");
        for (const char* yol : {"notlar", "sayfa"})
            for (const bool islendi : {false, true})
                for (const bool duser : {false, true})
                    for (const bool kapanir : {false, true})
                        QTest::addRow("%s, %s, %s%s", yol, islendi ? "haberi gelmeden" : "yolda", duser ? "düşer" : "yazılır",
                                      kapanir ? ", defter kapanır" : "")
                            << QString::fromUtf8(yol) << islendi << duser << kapanir;
    }
    void baska_yoldan_silinen_not_geri_eklenmez()
    {
        QFETCH(QString, yol);
        QFETCH(bool, islendi);
        QFETCH(bool, duser);
        QFETCH(bool, kapanir);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        Kapi kapi{o.veri};
        kapi.kapat();
        o.veri->kaydetmeAyarla(!duser);
        o.m->notYaz(n, u"yazılan"_s);
        o.m->yazimlariBosalt();
        o.veri->kaydetmeAyarla(true, true);
        if (islendi) {
            kapi.ac();
            o.veriIslesin();
        }
        if (yol == u"notlar") {
            DefterModeli notlar(o.veri, o.isaret, nullptr, kulliyat());
            notlar.kitapAyarla(KITAP);
            QCOMPARE(notlar.gorulenNotuSil(n, u"yazılan"_s), DefterModeli::SilmeSonucu::Silindi);
        } else {
            IsaretPlani p;
            p.silinen << *o.isaret->ozet().isaret(n);
            o.isaret->planUygula(p);
        }
        if (kapanir)
            o.m.reset();
        kapi.ac();
        QVERIFY(o.yerlesti());
        QTest::qWait(20);
        QVERIFY(o.yerlesti());
        o.veriIslesin();
        QCOMPARE(yeniden.size(), 0);
        QCOMPARE(o.notlar(), QStringList());
        QCOMPARE(o.taslaklar(), QStringList());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), QStringList());
    }

    // Başka cihazda silinen notun kurtarılan metninin yazımı düştü, haber Defter kapandıktan sonra geldi: taslak notun yeriyle
    // yazılır; Defter ya da uygulama yeniden açılınca metin tek not olur.
    void kurtarilirken_dusen_metin_defter_kapaninca_yitmez_data()
    {
        QTest::addColumn<bool>("harfHarf");
        QTest::addColumn<QString>("son");
        for (const bool harf : {false, true})
            for (const char* son : {"defter açılır", "uygulama açılır"})
                QTest::addRow("%s, %s", harf ? "yarım yazı" : "dokunulmadan", son) << harf << QString::fromUtf8(son);
    }
    void kurtarilirken_dusen_metin_defter_kapaninca_yitmez()
    {
        QFETCH(bool, harfHarf);
        QFETCH(QString, son);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const QString metin = u"kurtarılan metin"_s;
        Kapi kapi{o.veri};
        // İlk yazım işlendi, özeti yolda: bundan sonrakiler bekler ve düşer.
        connect(o.veri, &VeriVekili::defterNotuYazildi, o.m.get(), [&] {
            kapi.kapat();
            o.veri->kaydetmeAyarla(false);
        });
        QString yeni;
        connect(o.m.get(), &DefterModeli::yenidenEklendi, o.m.get(), [&](const QString& a) { yeni = a; });
        const auto k = o.depo->kayit(isaret_ns::NOT, n);
        o.depo->yerelSil(isaret_ns::NOT, n, Hlc::bicim(std::max(simdi(), Hlc::ms(k->hlc) + 1), 0, TELEFON));
        o.m->notYaz(n, metin);
        o.m->yazimlariBosalt();
        QTRY_VERIFY(!yeni.isEmpty());
        if (harfHarf) {
            o.m->notYaz(yeni, metin.first(5));
            o.m->notYaz(yeni, QString());
            o.m->notGeriAl(yeni);   // yoldakiyle aynı metin: taslağı bırakılır
        }
        o.m.reset();
        kapi.ac();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        o.veriIslesin();
        QCOMPARE(o.taslaklar(), QStringList{metin});
        o.veri->kaydetmeAyarla(true);
        if (son == u"defter açılır") {
            QVERIFY(o.modelKur());
            o.m->yazimlariBosalt();
            QVERIFY(o.yerlesti());
            QCOMPARE(o.taslaklar(), QStringList());
            QCOMPARE(o.notlar(), QStringList{metin});
        }
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), QStringList{metin});
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Yazımı başlatan Defter kapandı, not açık öteki Defter'de boşaltıldı: düşen metin orada da taslağında kalır ("Hayır"dan sonra
    // da); "Evet" ya da başarılı yazım taslak bırakmaz (silinenin yerine yazılan notun eski anahtarında da).
    void oteki_defterde_bosaltilan_notun_metni_yitmez_data()
    {
        QTest::addColumn<QString>("not_");
        QTest::addColumn<bool>("harfHarf");
        QTest::addColumn<QString>("son");
        for (const char* n : {"yeni", "kayıtlı", "silinenin yerine"})
            for (const bool harf : {false, true})
                for (const char* son : {"çökme", "hayır, çökme", "haber, hayır", "yazma", "evet", "kaydedildi"})
                    QTest::addRow("%s, %s, %s", n, harf ? "harf harf" : "bir kerede", son)
                        << QString::fromUtf8(n) << harf << QString::fromUtf8(son);
    }
    void oteki_defterde_bosaltilan_notun_metni_yitmez()
    {
        QFETCH(QString, not_);
        QFETCH(bool, harfHarf);
        QFETCH(QString, son);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        QString n = not_ == u"yeni" ? o.notAl(BOLUM, 900) : o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        std::unique_ptr<DefterModeli> ilk = std::move(o.m);
        QVERIFY(o.modelKur());
        connect(ilk.get(), &DefterModeli::yenidenEklendi, o.m.get(), [&n](const QString& a) { n = a; });
        if (not_ == u"silinenin yerine") {
            o.disaridanSil(n);
            QTRY_VERIFY(!o.isaret->ozet().isaret(n));
        }
        const QString metin = u"yoldaki metin"_s;
        Kapi kapi{o.veri};
        kapi.kapat();
        o.veri->kaydetmeAyarla(son == u"kaydedildi");
        ilk->notYaz(n, metin);
        ilk->yazimlariBosalt();
        o.veri->kaydetmeAyarla(true, true);
        ilk.reset();
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QCOMPARE(o.gosterilen(n), metin);
        if (harfHarf)
            for (qsizetype boy = metin.size() - 1; boy > 0; --boy)
                o.m->notYaz(n, metin.first(boy));
        o.m->notYaz(n, son == u"yazma" ? metin + u" ve eki"_s : QString());
        if (son == u"yazma")
            o.m->yazimlariBosalt();
        if (son.startsWith(u"hayır"))
            o.m->notGeriAl(n);
        if (son == u"evet")
            o.m->notSil(n);
        kapi.ac();
        if (son.endsWith(u"çökme"))
            o.veri->durdur();   // sıradakiler işlenir, haberleri bu tarafa ulaşmaz
        else
            QVERIFY(o.yerlesti());
        if (son == u"haber, hayır") {
            o.m->notGeriAl(n);
            QVERIFY(o.yerlesti());
        }
        if (o.veri->servis())
            o.veriIslesin();
        const bool durur = son.endsWith(u"çökme");
        QCOMPARE(o.taslaklar(), durur ? QStringList{metin} : QStringList());
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), son == u"evet" ? QStringList() : QStringList{son == u"yazma" ? metin + u" ve eki"_s : metin});
        for (const auto& i : o.isaret->kitapIsaretleri(KITAP))
            QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, i.anahtar).isEmpty());
    }

    // İki not aynı turda yazılırken biri, ikisi ya da hiçbiri düşer; o arada birine yazılır, silinir, vazgeçilir ya da Defter
    // kapanır: ötekinin metni de hedefinki de yitmez, silinen geri gelmez, taslak ve "Önceki sürüm" artmaz. Bütün satırlar `yavas`
    // etiketli kendi girdisinde koşar; ana girdide (CI) her yedincisi: 7 ile 6 eylem aralarında asal, her eylem ve durum düşer.
    void ayni_turda_iki_not_data()
    {
        QTest::addColumn<QString>("not_");
        QTest::addColumn<int>("hedef");     // önce ya da sonra yazılan
        QTest::addColumn<int>("dusen");     // 1: önceki, 2: sonraki, 3: ikisi
        QTest::addColumn<bool>("islendi");
        QTest::addColumn<QString>("eylem");
        int sira = 0;
        for (const char* n : {"kayıtlı", "yeni", "vurgu"})
            for (const int dusen : {0, 1, 2, 3})
                for (const int hedef : {0, 1})
                    for (const bool islendi : {false, true})
                        for (const char* e : {"yazma", "hayır", "evet", "listeden", "kapanış", "çökme"}) {
                            if ((hedef && dusen % 3 == 0) || (islendi && !dusen))   // yazılış sırası ve haber fark etmez
                                continue;
                            if (n == "vurgu"_L1 && e != "evet"_L1 && e != "listeden"_L1)   // yalnız silinmesi ayrı
                                continue;
                            if (sira++ % 7 != 0 && qEnvironmentVariableIsSet("KELAM_YAVAS_ATLA"))
                                continue;
                            QTest::addRow("%s, %s, %s, %s, %s", n, hedef ? "sonraki" : "önceki",
                                          std::array{"düşen yok", "önceki düşer", "sonraki düşer", "ikisi düşer"}[dusen],
                                          islendi ? "haberi gelmeden" : "yolda", e)
                                << QString::fromUtf8(n) << hedef << dusen << islendi << QString::fromUtf8(e);
                        }
    }
    void ayni_turda_iki_not()
    {
        QFETCH(QString, not_);
        QFETCH(int, hedef);
        QFETCH(int, dusen);
        QFETCH(bool, islendi);
        QFETCH(QString, eylem);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        QStringList n;
        for (const int bolum : {BOLUM, BOLUM + 1})
            n << (not_ == u"yeni" ? o.notAl(bolum, 900)
                                  : o.notEkle(u"asıl %1"_s.arg(bolum), bolum, 200, 40,
                                              not_ == u"vurgu" ? renkBasvurusu(2, TUR_VURGU) : QString()));
        QTRY_VERIFY(o.m->notaKay(n[0]) >= 0 && o.m->notaKay(n[1]) >= 0);
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi), degisti(o.m.get(), &DefterModeli::silmedenDegisti);
        Kapi kapi{o.veri};
        kapi.kapat();
        QStringList sira;   // yazılış sırasıyla
        const auto bag = connect(o.isaret, &IsaretVekili::defterNotuIstendi, o.m.get(), [&](const anytype::DefterYazimi& d) {
            sira << d.anahtar;
            if (sira.size() == 1)
                QMetaObject::invokeMethod(o.veri->servis(), [s = o.veri->servis(), y = !(dusen & 2)] { s->kaydetmeAyarla(y); },
                                          Qt::QueuedConnection);
        });
        o.veri->kaydetmeAyarla(!(dusen & 1));
        const auto metni = [&](const QString& a) { return u"yazılan %1"_s.arg(n.indexOf(a)); };
        for (const QString& a : std::as_const(n))
            o.m->notYaz(a, metni(a));
        o.m->yazimlariBosalt();
        disconnect(bag);
        QCOMPARE(sira.size(), 2);
        o.veri->kaydetmeAyarla(true, true);
        if (islendi) {
            kapi.ac();
            o.veriIslesin();
        }
        const QString h = sira[hedef], oteki = sira[1 - hedef];
        if (eylem == u"yazma")
            o.m->notYaz(h, metni(h) + u" ve eki"_s);
        else if (eylem == u"listeden")
            QCOMPARE(o.m->gorulenNotuSil(h, metni(h)), DefterModeli::SilmeSonucu::Silindi);
        else
            o.m->notYaz(h, QString());
        if (eylem == u"hayır")
            o.m->notGeriAl(h);
        else if (eylem == u"evet")
            o.m->notSil(h);
        else if (eylem == u"kapanış")
            o.m.reset();
        kapi.ac();
        if (eylem != u"çökme") {
            QVERIFY(o.yerlesti());
            if (o.m) {
                o.m->yazimlariBosalt();
                QVERIFY(o.yerlesti());
                QCOMPARE(o.m->bekleyenYazim(), 0);
                QCOMPARE(yeniden.size(), 0);
                QCOMPARE(degisti.size(), 0);
                o.veriIslesin();
                QCOMPARE(o.taslaklar(), QStringList());
            }
        }
        QStringList beklenen{metni(oteki)};
        if (eylem == u"yazma")
            beklenen << metni(h) + u" ve eki"_s;
        else if (eylem != u"evet" && eylem != u"listeden")
            beklenen << metni(h);
        else if (not_ == u"vurgu")
            beklenen << QString();
        beklenen.sort();
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), beklenen);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        for (const auto& i : o.isaret->kitapIsaretleri(KITAP))
            QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, i.anahtar).isEmpty());
    }

    // Defter kapanırken yazdığı metin yoldayken aynı kitap yeniden açıldı, sonra yazım düştü: haber, notu hiç tanımayan yeni
    // Defter'e gelir. Metin notun yeriyle orada görünür, taslağı yerini yitirmez; yazılınca ya da çökmeden sonra tek not olur.
    void kapanista_dusen_metin_yeniden_acilan_defterde_yitmez_data()
    {
        QTest::addColumn<QString>("not_");
        QTest::addColumn<QString>("oteki");   // kapananın dışındaki Defter
        QTest::addColumn<bool>("coker");
        for (const char* n : {"yeni", "silinenin yerine", "kayıtlı", "kurtarılan"})
            for (const char* oteki : {"yok", "açık", "açık, planlı", "yeniden açılır", "ikisi yeniden açılır"})
                for (const bool coker : {false, true})
                    QTest::addRow("%s, %s, %s", n, oteki, coker ? "çökme" : "kapanış")
                        << QString::fromUtf8(n) << QString::fromUtf8(oteki) << coker;
    }
    void kapanista_dusen_metin_yeniden_acilan_defterde_yitmez()
    {
        QFETCH(QString, not_);
        QFETCH(QString, oteki);
        QFETCH(bool, coker);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = not_ == u"yeni" ? o.notAl(BOLUM, 900) : o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        std::unique_ptr<DefterModeli> ilk = std::move(o.m), ikinci;
        if (oteki.startsWith(u"açık"))
            QVERIFY(o.modelKur());
        const QString metin = u"son yazı"_s;
        Kapi kapi{o.veri};
        if (not_ == u"kurtarılan") {   // not başka cihazda silinmişti: yeniden eklenen metnin yazımı yolda, taslağı yok
            connect(o.veri, &VeriVekili::defterNotuYazildi, ilk.get(), [&] {
                kapi.kapat();
                o.veri->kaydetmeAyarla(false);
            });
            QSignalSpy yeniden(ilk.get(), &DefterModeli::yenidenEklendi);
            const auto k = o.depo->kayit(isaret_ns::NOT, n);
            o.depo->yerelSil(isaret_ns::NOT, n, Hlc::bicim(std::max(simdi(), Hlc::ms(k->hlc) + 1), 0, TELEFON));
            ilk->notYaz(n, metin);
            ilk->yazimlariBosalt();
            QTRY_COMPARE(yeniden.size(), 1);
        } else {
            ilk->notYaz(n, metin);
            if (not_ == u"silinenin yerine") {
                o.disaridanSil(n);
                QTRY_VERIFY(!o.isaret->ozet().isaret(n));
                QVERIFY(o.yerlesti());
            }
            kapi.kapat();
            o.veri->kaydetmeAyarla(false);
        }
        ilk.reset();
        o.veri->kaydetmeAyarla(true, true);   // yalnız o yazım düşer
        const auto yeniDefter = [&] {
            auto m = std::make_unique<DefterModeli>(o.veri, o.isaret, nullptr, kulliyat());
            m->kitapAyarla(KITAP);
            return m;
        };
        if (oteki.endsWith(u"yeniden açılır"))
            o.m = yeniDefter();
        if (oteki.startsWith(u"ikisi"))
            ikinci = yeniDefter();
        if (oteki == u"açık, planlı")
            QTest::qWait(300);
        kapi.ac();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), ikinci ? 2 : 1);
        o.veriIslesin();
        QCOMPARE(o.taslaklar(), QStringList{metin});
        for (const auto& [a, d] : o.depo->durumlar(u"taslak.defter."_s))
            QVERIFY2(QJsonDocument::fromJson(d.toUtf8()).object().value(u"i"_s).isObject(), qPrintable(d));
        const auto gorunur = [&](const DefterModeli& m) {
            for (int s = 0; s < m.rowCount(); ++s)
                if (m.data(m.index(s), DefterModeli::DuzenlemeMetniRolu).toString() == metin)
                    return true;
            return false;
        };
        QTRY_VERIFY(!o.m || gorunur(*o.m));
        QTRY_VERIFY(!ikinci || gorunur(*ikinci));
        if (coker) {
            o.veri->durdur();   // kapanışın yazacağı yer yok
        } else if (o.m) {
            o.m->yazimlariBosalt();
            if (ikinci)
                ikinci->yazimlariBosalt();
            QVERIFY(o.yerlesti());
            o.veriIslesin();
            QCOMPARE(o.taslaklar(), QStringList());
            QCOMPARE(o.notlar(), QStringList{metin});
        }
        ikinci.reset();
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), QStringList{metin});
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Aynı notun art arda iki yazımı yoldayken Defter kapanıp yeniden açılır; biri ya da ikisi düşer. Metin Defter'de görünür ve
    // tek nottur. Kitap iki Defter'de açıksa düşen metni ikisi de gösterir, ilk dokunulan alır: silinen not ötekinden geri
    // gelmez, eski metin yenisinin üstüne yazılmaz.
    void art_arda_dusen_yazim_iki_defterde_tek_nottur_data()
    {
        QTest::addColumn<QString>("not_");
        QTest::addColumn<QString>("dusen");
        QTest::addColumn<QString>("oteki");   // yeniden açılanın yanındaki Defter
        QTest::addColumn<QString>("eylem");   // yeniden açılanda
        const auto satirlar = [](const char* n, const char* dusen, const char* oteki, std::initializer_list<const char*> eylemler) {
            for (const char* e : eylemler)
                QTest::addRow("%s, %s, öteki %s, %s", n, dusen, oteki, e)
                    << QString::fromUtf8(n) << QString::fromUtf8(dusen) << QString::fromUtf8(oteki) << QString::fromUtf8(e);
        };
        satirlar("yeni", "ikisi düşer", "yok", {"kapanış", "silme", "çökme"});
        satirlar("yeni", "ikisi düşer", "yeniden açılır", {"kapanış", "silme"});
        satirlar("yeni", "ikisi düşer", "açık", {"kapanış", "silme", "ekleme"});
        satirlar("silinenin yerine", "ikisi düşer", "yok", {"kapanış"});
        satirlar("silinenin yerine", "ikisi düşer", "yeniden açılır", {"kapanış"});
        satirlar("silinenin yerine", "ikisi düşer", "açık", {"kapanış", "ekleme"});
        satirlar("yeni", "tek yazım düşer", "yeniden açılır", {"silme", "ekleme", "yarım ekleme", "boşaltma"});
        satirlar("yeni", "tek yazım düşer", "açık", {"silme", "ekleme"});
        satirlar("yeni", "ikincisi düşer", "açık", {"silme"});
        satirlar("yeni", "birincisi düşer", "açık", {"kapanış", "ekleme"});
        satirlar("kayıtlı", "tek yazım düşer", "yeniden açılır", {"silme", "ekleme", "yarım ekleme", "kayıttan sonra ekleme"});
        satirlar("kayıtlı", "tek yazım düşer", "açık", {"silme", "ekleme"});
        satirlar("kayıtlı", "ikisi düşer", "açık", {"ekleme"});
        satirlar("vurgu", "tek yazım düşer", "açık", {"silme"});
    }
    void art_arda_dusen_yazim_iki_defterde_tek_nottur()
    {
        QFETCH(QString, not_);
        QFETCH(QString, dusen);
        QFETCH(QString, oteki);
        QFETCH(QString, eylem);
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        QString n = not_ == u"yeni" ? o.notAl(BOLUM, 900)
                                    : o.notEkle(u"asıl"_s, BOLUM, 200, 40, not_ == u"vurgu" ? renkBasvurusu(2, TUR_VURGU) : QString());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        std::unique_ptr<DefterModeli> ilk = std::move(o.m), a, b;
        const auto yeniDefter = [&] {
            auto m = std::make_unique<DefterModeli>(o.veri, o.isaret, nullptr, kulliyat());
            m->kitapAyarla(KITAP);
            return m;
        };
        if (oteki == u"açık") {
            b = yeniDefter();
            QTRY_VERIFY(b->hazir());
        }
        connect(ilk.get(), &DefterModeli::yenidenEklendi, o.veri, [&n](const QString& yeni) { n = yeni; });
        if (not_ == u"silinenin yerine") {
            ilk->notYaz(n, u"s"_s);
            o.disaridanSil(n);
            QTRY_VERIFY(!o.isaret->ozet().isaret(n));
            QVERIFY(o.yerlesti());
        }
        const auto kaydetsin = [&](bool k) {   // sıradaki yazımlar arasında
            QMetaObject::invokeMethod(o.veri->servis(), [s = o.veri->servis(), k] { s->kaydetmeAyarla(k); }, Qt::QueuedConnection);
        };
        const QString metin = u"son yazı"_s, ekli = metin + u" ve eki"_s;
        Kapi kapi{o.veri};
        kapi.kapat();
        if (dusen != u"tek yazım düşer") {
            kaydetsin(dusen == u"ikincisi düşer");
            ilk->notYaz(n, u"son"_s);
            ilk->yazimlariBosalt();
        }
        kaydetsin(dusen == u"birincisi düşer");
        ilk->notYaz(n, metin);
        ilk.reset();
        kaydetsin(true);
        a = yeniDefter();
        if (oteki == u"yeniden açılır")
            b = yeniDefter();
        kapi.ac();
        QVERIFY(o.yerlesti());
        o.veriIslesin();
        const auto gosteren = [&](const DefterModeli& m) {   // metni gösteren satırların notları
            QStringList l;
            for (int s = 0; s < m.rowCount(); ++s)
                if (m.data(m.index(s), DefterModeli::DuzenlemeMetniRolu).toString() == metin)
                    l << m.data(m.index(s), DefterModeli::NotAnahtariRolu).toString();
            return l;
        };
        QTRY_COMPARE(gosteren(*a), QStringList{n});
        QTRY_VERIFY(!b || gosteren(*b) == QStringList{n});
        if (eylem == u"silme") {
            a->notSil(n);
        } else if (eylem == u"boşaltma") {   // kaydı doğmamış not sorulmadan bırakılır
            a->notYaz(n, QString());
        } else if (eylem.endsWith(u"ekleme")) {
            if (eylem.startsWith(u"kayıttan")) {
                a->yazimlariBosalt();
                QVERIFY(o.yerlesti());
            }
            a->notYaz(n, ekli);
        }
        if (eylem == u"ekleme") {
            a->yazimlariBosalt();
            QVERIFY(o.yerlesti());
        }
        if (eylem == u"çökme")
            o.veri->durdur();   // kapanışın yazacağı yer yok
        if (eylem == u"yarım ekleme")
            b.reset();          // yazı sürerken öteki kapanır
        a.reset();
        b.reset();
        if (eylem != u"çökme") {
            QVERIFY(o.yerlesti());
            o.veriIslesin();
            QCOMPARE(o.taslaklar(), QStringList());
        }
        QVERIFY(o.cokupAc());
        const bool silindi = eylem == u"silme" || eylem == u"boşaltma";
        QCOMPARE(o.notlar(), !silindi ? QStringList{eylem.endsWith(u"ekleme") ? ekli : metin}
                             : not_ == u"vurgu" ? QStringList{QString()}
                                                : QStringList());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        for (const auto& i : o.isaret->kitapIsaretleri(KITAP))
            QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, i.anahtar).isEmpty());
    }

    // Düşen metin iki Defter'de de duruyor; biri kaydetmeyen kipte kapandı, not ötekinde sürdürülüp kaydedildi: kapananın eski
    // kopyası sonradan notun üstüne yazılmaz.
    void kaydetmeyen_kipte_kapanan_defterin_kopyasi_yazilmaz()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        AnytypeVekili* any = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([&] {
            any->sinamaOturum(u"serbest"_s, QString());
            o.veri->kaydetmeAyarla(true);
        });
        const QString n = o.notEkle(u"asıl"_s);
        const auto defter = [&] {
            auto m = std::make_unique<DefterModeli>(o.veri, o.isaret, any, kulliyat());
            m->kitapAyarla(KITAP);
            return m;
        };
        std::unique_ptr<DefterModeli> a = defter(), b = defter();
        QTRY_VERIFY(a->notaKay(n) >= 0 && b->notaKay(n) >= 0);
        o.veri->kaydetmeAyarla(false);
        a->notYaz(n, u"son yazı"_s);
        a->yazimlariBosalt();
        QTRY_VERIFY(a->bekleyenYazim() == 1 && b->bekleyenYazim() == 1);
        any->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);   // bekleyen yazılmayı bir kez daha dener, yine düşer
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(a->bekleyenYazim() == 1 && b->bekleyenYazim() == 1);
        b.reset();
        o.veri->kaydetmeAyarla(true);
        any->sinamaOturum(u"serbest"_s, QString());
        a->notYaz(n, u"son yazı ve eki"_s);
        a.reset();
        QVERIFY(o.yerlesti());
        any->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        any->sinamaOturum(u"serbest"_s, QString());   // sahipsiz bekleyenler yazılır
        QVERIFY(o.yerlesti());
        o.veriIslesin();
        QCOMPARE(o.notMetni(n), u"son yazı ve eki"_s);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, n).isEmpty());
    }

    // Yeni notun iki yazımı da Defter kapandıktan sonra düştü: yeniden açılan Defter'de kendi anahtarıyla taslaktır; boşaltılınca
    // alanda düşen ilk metin belirmez.
    void kapandiktan_sonra_dusen_yeni_not_taslak_kalir()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        AnytypeVekili* any = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([&] {
            any->sinamaOturum(u"serbest"_s, QString());
            o.veri->kaydetmeAyarla(true);
        });
        { DefterModeli bagKuran(o.veri, o.isaret, any, kulliyat()); }
        const QString n = o.notAl(BOLUM, 900);
        QVERIFY(!n.isEmpty());
        Kapi kapi{o.veri};
        kapi.kapat();
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"son"_s);
        o.m->yazimlariBosalt();
        o.m->notYaz(n, u"son yazı"_s);
        o.m.reset();
        kapi.ac();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        any->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);   // yeniden açılan Defter kendiliğinden yazmasın
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, any, kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        QCOMPARE(o.gosterilen(n), u"son yazı"_s);
        QVERIFY(o.rol(o.m->notaKay(n), DefterModeli::TaslakRolu).toBool());
        o.m->notYaz(n, QString());
        QCOMPARE(o.gosterilen(n), QString());
        o.veriIslesin();
        QCOMPARE(o.taslaklar(), QStringList());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Düşen metin yalnız bir Defter'deyken sonradan açılan Defter'de aynı nota başka metin yazıldı: ikisi de durur.
    void sonradan_acilan_defterde_yazilan_otekinin_metnini_sildirmez()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"son yazı"_s);
        o.m->yazimlariBosalt();
        QTRY_COMPARE(o.m->bekleyenYazim(), 1);
        DefterModeli sonraki(o.veri, o.isaret, nullptr, kulliyat());
        sonraki.kitapAyarla(KITAP);
        QTRY_VERIFY(sonraki.notaKay(n) >= 0);
        sonraki.notYaz(n, u"başka"_s);
        sonraki.yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(sonraki.bekleyenYazim(), 1);   // o da düştü
        o.veri->kaydetmeAyarla(true);
        sonraki.notYaz(n, u"başka metin"_s);
        QCOMPARE(o.gosterilen(n), u"son yazı"_s);
        sonraki.kitapAyarla(QString());
        o.m->kitapAyarla(QString());
        QVERIFY(o.yerlesti());
        o.veriIslesin();
        QStringList hepsi{o.notMetni(n)};
        for (const auto& x : anytype::defter_kaydi::oncekiler(*o.depo, n))
            hepsi << x.metin;
        hepsi.sort();
        QCOMPARE(hepsi, (QStringList{u"başka metin"_s, u"son yazı"_s}));
    }

    // Başka cihazda silinen notun yerine yazılan metin Defter kapandıktan sonra düştü: yazılınca yine yeni nottur, silinen dirilmez.
    void kapandiktan_sonra_dusen_metin_silineni_diriltmez()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, u"son yazı"_s);
        o.disaridanSil(n);
        QTRY_VERIFY(!o.isaret->ozet().isaret(n));
        QVERIFY(o.yerlesti());
        o.veri->kaydetmeAyarla(false);
        o.m.reset();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        QVERIFY(o.cokupAc());
        QCOMPARE(o.notlar(), QStringList{u"son yazı"_s});
        QCOMPARE(o.notMetni(n), u"<silinmiş>"_s);
    }

    // Yeni notun ilk yazımı düştü, ikincisi yolda: not özette kalır (satırı kalkıp dönmez); ikincisi de düşünce kayıtlı sanılmaz.
    void ikinci_yazimi_yoldayken_dusen_not_ozetten_kalkmaz()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notAl(BOLUM, 900);
        QVERIFY(!n.isEmpty());
        Kapi ilk{o.veri}, ikinci{o.veri};
        ilk.kapat();
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"son"_s);
        o.m->yazimlariBosalt();
        ikinci.kapat();
        o.m->notYaz(n, u"son yazı"_s);
        o.m->yazimlariBosalt();
        QSignalSpy dusen(o.veri, &VeriVekili::defterNotuYazilamadi);
        QStringList gorulen;
        connect(o.isaret, &IsaretVekili::ozetDegisti, o.m.get(), [&] {
            const auto i = o.isaret->ozet().isaret(n);
            gorulen << (i ? i->notMetni : u"yok"_s);
        });
        ilk.ac();
        QTRY_COMPARE(dusen.size(), 1);
        QCOMPARE(gorulen, QStringList{u"son yazı"_s});
        ikinci.ac();
        QTRY_COMPARE(dusen.size(), 2);
        QCOMPARE(gorulen.value(1), u"yok"_s);
        QCOMPARE(o.gosterilen(n), u"son yazı"_s);
    }

    // Notun yerini bilmeden yazılan taslak yerlisinin yerini ve türünü alır; eskisi ancak yeri yenisine geçtiyse silinir.
    void yersiz_taslak_yerliyi_silmez_data()
    {
        QTest::addColumn<bool>("ayniAnahtar");
        QTest::newRow("üstüne") << true;
        QTest::newRow("eski anahtarda") << false;
    }
    void yersiz_taslak_yerliyi_silmez()
    {
        QFETCH(bool, ayniAnahtar);
        Ortam o;
        QVERIFY(o.baslat());
        const QJsonObject yer{{u"b"_s, 3}};
        const auto json = [](const QJsonObject& ek) {
            QJsonObject d{{u"k"_s, KITAP}, {u"t"_s, QString()}};
            for (auto it = ek.begin(); it != ek.end(); ++it)
                d.insert(it.key(), it.value());
            return QString::fromUtf8(QJsonDocument(d).toJson(QJsonDocument::Compact));
        };
        const QString eski = ayniAnahtar ? u"n"_s : u"e"_s;
        o.veri->defterTaslagiYaz(eski, json({{u"m"_s, u"önce"_s}, {u"s"_s, u"taslak"_s}, {u"i"_s, yer}, {u"g"_s, 5}}));
        o.veri->defterTaslagiYaz(u"n"_s, json({{u"m"_s, u"sonra"_s}, {u"s"_s, u"not"_s}}), ayniAnahtar ? QString() : eski);
        o.veriIslesin();
        const auto l = o.depo->durumlar(u"taslak.defter."_s);
        QCOMPARE(l.size(), 1);
        const QJsonObject d = QJsonDocument::fromJson(o.depo->durum(u"taslak.defter.n"_s).value_or(QString()).toUtf8()).object();
        QCOMPARE(d.value(u"m"_s).toString(), u"sonra"_s);
        QCOMPARE(d.value(u"i"_s).toObject(), yer);
        QCOMPARE(d.value(u"g"_s).toInt(), 5);
        QCOMPARE(d.value(u"s"_s).toString(), u"taslak"_s);
        o.veri->defterTaslagiYaz(u"n"_s, QString());
        o.veriIslesin();
        QCOMPARE(o.taslaklar(), QStringList());
    }

    // İlk yazımı düşen yeni notun satırı listede kalır: kalkıp dönseydi yazılan alan yıkılır, imleç yiterdi.
    void ilk_yazimi_dusen_notun_satiri_kalkmaz()
    {
        Ortam o;
        QVERIFY(Silme::ac(o));
        QSemaphore kapi;
        auto ac = qScopeGuard([&] {
            kapi.release();
            o.veri->kaydetmeAyarla(true);
        });
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        const QString n = o.m->notAl(QVariant::fromValue(
            notAlTaslagi(b, KITAP, 900, 940, anytype::cumleSonu(b, 940), 0, int(b.sayfalar.size()), simdi())));
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy kalkan(o.m.get(), &QAbstractItemModel::rowsRemoved);
        QSignalSpy biten(o.m.get(), &DefterModeli::taslakBitti);
        QSignalSpy kurulan(o.m.get(), &DefterModeli::satirlarDegisti);
        o.veri->kaydetmeAyarla(false);
        // Yazım yoldayken plan kurulup biter: not orada kayıtlı sayılır, taslaklıktan çıkar.
        QMetaObject::invokeMethod(o.veri->servis(), [&kapi] { kapi.acquire(); }, Qt::QueuedConnection);
        o.m->notYaz(n, u"düşen metin"_s);
        o.m->yazimlariBosalt();
        QTRY_COMPARE(biten.size(), 1);
        kurulan.clear();
        QTRY_VERIFY(kurulan.size() > 0);
        kurulan.clear();
        kapi.release();
        QTRY_COMPARE(o.m->bekleyenYazim(), 1);   // haber geldi: düşen metin alana döndü
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(kurulan.size() >= 2);        // haberle başlayan plan ve ardından gelen
        QCOMPARE(kalkan.size(), 0);
        QCOMPARE(o.gosterilen(n), u"düşen metin"_s);
    }

    // Not başka yerde silinmişken yazım yoldaydı ve kullanıcı yazmayı sürdürdü: sürdürülen yazı yeni nota geçer.
    void silinenin_yerine_yazilirken_surdurulen_yazi_yeni_nota_gecer()
    {
        Ortam o;
        QVERIFY(Silme::ac(o));
        const QString n = o.notEkle(u"asıl"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        o.disaridanSil(n);
        o.m->notYaz(n, u"yoldaki"_s);
        o.m->yazimlariBosalt();
        o.m->notYaz(n, u"yoldaki ve sonrası"_s);
        QTRY_COMPARE(yeniden.size(), 1);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        const QString yeni = yeniden.at(0).at(0).toString();
        QCOMPARE(o.notMetni(yeni), u"yoldaki ve sonrası"_s);
        QVERIFY(anytype::defter_kaydi::oncekiler(*o.depo, yeni).isEmpty());
        QCOMPARE(o.m->bekleyenYazim(), 0);
        QTRY_VERIFY(o.depo->durumlar(u"taslak.defter."_s).isEmpty());
    }

    // Düşen yazımın haberi geldi ama işaret özeti daha gelmedi (sırada başka yazım bekliyor): yeniden denenen metin "zaten kayıtlı"
    // sanılıp taslağıyla bırakılmaz.
    void dusen_metin_ozet_gelmeden_yeniden_yazilir()
    {
        Ortam o;
        QVERIFY(Silme::ac(o));
        Silme d{o};
        QVERIFY(d.hazirla(u"eski not"_s));
        QSemaphore kapi;
        auto ac = qScopeGuard([&] {
            kapi.release();
            o.veri->kaydetmeAyarla(true);
        });
        QSignalSpy dusen(o.veri, &VeriVekili::defterNotuYazilamadi);
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(d.n, u"düşen metin"_s);
        o.m->yazimlariBosalt();
        QMetaObject::invokeMethod(o.veri->servis(), [&kapi] { kapi.acquire(); }, Qt::QueuedConnection);
        QTRY_COMPARE(dusen.size(), 1);
        o.veri->kaydetmeAyarla(true);
        o.m->yazimlariBosalt();
        kapi.release();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(d.n), u"düşen metin"_s);
        QCOMPARE(d.saklananlar(), QStringList());
    }

    // Aynısı Defter kapanıp yeniden açılınca: hiç kaydedilememiş not kayıtlı sanılıp yazılmadan bırakılmaz.
    void kapanista_dusen_metin_ozet_gelmeden_yeniden_yazilir()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(Silme::ac(o));
        { DefterModeli bagKuran(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat()); }
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        const QString n = o.notAl(BOLUM, 900);
        QVERIFY(!n.isEmpty());
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"düşen metin"_s);
        Kapi once{o.veri}, sonra{o.veri};
        once.kapat();
        o.m.reset();
        sonra.kapat();   // düşen yazımın özeti bunun ardında
        once.ac();
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        o.veri->kaydetmeAyarla(true);
        DefterModeli yeni(o.veri, o.isaret, nullptr, kulliyat());
        yeni.kitapAyarla(KITAP);
        QCOMPARE(yeni.bekleyenYazim(), 1);
        yeni.yazimlariBosalt();
        sonra.ac();
        QVERIFY(o.yerlesti());
        o.veriIslesin();
        QCOMPARE(o.notlar(), QStringList{u"düşen metin"_s});
        QCOMPARE(o.taslaklar(), QStringList());
    }

    // Geri gelen metin yazılırken notun başka yerde silindiği anlaşılırsa yanındaki yazı yeni notla gider.
    void yanindaki_yazi_yeniden_eklenen_nota_gecer()
    {
        Ortam o;
        QVERIFY(Silme::ac(o));
        Silme d{o};
        QVERIFY(d.hazirla(UZUN_NOT));
        d.yaz(QString());
        d.yaz(u"çay al"_s);
        d.dursun();
        d.yaz(QString());
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        o.disaridanSil(d.n);
        o.m->notGeriAl(d.n);
        QTRY_COMPARE(yeniden.size(), 1);
        QVERIFY(o.yerlesti());
        QCOMPARE(d.saklananlar(), QStringList());
        d.n = yeniden.at(0).at(0).toString();
        QCOMPARE(anytype::defter_kaydi::notOku(*o.depo, d.n)->metin, UZUN_NOT);
        QCOMPARE(d.saklananlar(), QStringList{u"çay al"_s});
    }

    // Boş nottan başlayıp hiç durmadan yazılıp silinen yazıda "Hayır" kaydedilmiş olanı gösterir.
    void bos_nottan_durmadan_yazilip_silinen()
    {
        Ortam o;
        o.saat = simdi();
        QVERIFY(o.baslat());
        const QString v = o.notEkle(u"x"_s, BOLUM, 200, 40, renkBasvurusu(2, TUR_VURGU));
        Isaret bos = *o.isaret->ozet().isaret(v);
        bos.notMetni.clear();
        IsaretPlani p;
        p.guncellenen << bos;
        o.isaret->planUygula(p);
        QVERIFY(o.yerlesti());
        QVERIFY(o.modelKur());
        QCOMPARE(o.m->notAl(QVariant::fromValue(*o.isaret->ozet().isaret(v))), v);
        QTRY_VERIFY(o.m->notaKay(v) >= 0);
        Silme d{o, v, QString()};
        d.ekle(u"durmadan yazılan"_s, 400);   // 13. harfte (5,2 sn) kaydedilir
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(v), u"durmadan yazı"_s);
        d.yaz(QString());
        QCOMPARE(o.m->silmeBekleyen(), v);
        o.m->notGeriAl(v);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.m->silmeBekleyen(), QString());
        QCOMPARE(o.gosterilen(v), u"durmadan yazı"_s);
        QCOMPARE(d.saklananlar(), QStringList());
    }

    // Kısaltılıp kaydedilen not sonra başka cihazda değişti ve burada o metin silindi: dönülecek yer artık o metindir.
    void disaridan_gelen_metnin_silinmesi_onu_geri_getirir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"bizim uzun not"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, u"bizim"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        o.disaridanYaz(n, u"telefonda yazılan"_s);
        QTRY_COMPARE(o.gosterilen(n), u"telefonda yazılan"_s);
        o.m->notYaz(n, u"telefon"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        o.m->notYaz(n, QString());
        o.m->notGeriAl(n);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"telefonda yazılan"_s);
    }

    // Kısalmış hâli kaydedildikten sonra boşaltılan notun silmeden önceki metni yerel taslakta bekler: uygulama soru
    // yanıtlanmadan çökse de döner. "Evet" taslağı da siler.
    void silinen_notun_onceki_metni_cokmeden_sonra_doner()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"eski not"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, QString());   // hiç kaydedilmedi: kayıt zaten bütün
        QTest::qWait(50);
        QCOMPARE(o.taslakMetni(n), std::nullopt);
        o.m->notGeriAl(n);
        o.m->notYaz(n, u"eski"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"eski"_s);
        o.m->notYaz(n, QString());
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"eski not"_s));
        o.m->notYaz(n, u"çay"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        o.m->notYaz(n, QString());
        QTRY_VERIFY(o.depo->durum(u"taslak.defter."_s + n).value_or(QString()).contains(u"çay"_s));
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"eski not"_s));
        // Çökme: ekrandaki model kapanışını yapmadan kaybolur (veri iş parçacığı önce durur).
        o.veri->durdur();
        o.m.reset();
        QVERIFY(o.yenidenAc());
        QVERIFY(o.modelKur());
        QTRY_COMPARE_WITH_TIMEOUT(o.notMetni(n), u"eski not"_s, 5000);
        QVERIFY(o.yerlesti());
        QCOMPARE(anytype::defter_kaydi::oncekiler(*o.depo, n).value(0).metin, u"çay"_s);
        o.m->notYaz(n, u"eski"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        o.m->notYaz(n, QString());
        o.m->notSil(n);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
    }

    // Boşaltılmayan kısaltma bugünkü gibi yazılır; araya yazı girerse dönülecek yer o yazının sonudur; "Evet" siler. Not o
    // arada başka cihazda değiştiyse: kısalmış hâl kaydedilmemişse onun metni gösterilir, kaydedilmişse iki metin de kalır.
    void kisaltma_kurallari()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"uzunca bir not"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const auto yaz = [&](const QString& s) {
            o.m->notYaz(n, s);   // kaydedilen yazı durmuş sayılır
            o.m->yazimlariBosalt();
            return o.yerlesti();
        };
        QVERIFY(yaz(u"uzunca"_s));
        QCOMPARE(o.notMetni(n), u"uzunca"_s);
        QVERIFY(yaz(u"uzunca yoldan gelen"_s));
        QVERIFY(yaz(u"uzunca"_s));
        QVERIFY(yaz(QString()));
        o.m->notGeriAl(n);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.notMetni(n), u"uzunca yoldan gelen"_s);
        // Başka cihaz, kısalmış hâl kaydedilmiş: silmeden önceki metin yazılır, öteki "Önceki sürüm" olur.
        QVERIFY(yaz(u"uzun"_s));
        o.m->notYaz(n, QString());
        o.disaridanYaz(n, u"öteki"_s);
        QTRY_COMPARE(o.isaret->ozet().isaret(n)->notMetni, u"öteki"_s);
        o.m->notGeriAl(n);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.gosterilen(n), u"uzunca yoldan gelen"_s);
        QCOMPARE(o.notMetni(n), u"uzunca yoldan gelen"_s);
        const auto eskiler = anytype::defter_kaydi::oncekiler(*o.depo, n);
        QCOMPARE(eskiler.size(), 1);
        QCOMPARE(eskiler[0].metin, u"öteki"_s);
        // Kaydedilmemiş: öteki gösterilir.
        o.m->notYaz(n, QString());
        o.disaridanYaz(n, u"telefondan"_s);
        QTRY_COMPARE(o.isaret->ozet().isaret(n)->notMetni, u"telefondan"_s);
        o.m->notGeriAl(n);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.gosterilen(n), u"telefondan"_s);
        QCOMPARE(o.notMetni(n), u"telefondan"_s);
        // "Evet".
        QVERIFY(yaz(u"tel"_s));
        o.m->notYaz(n, QString());
        o.m->notSil(n);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.m->notaKay(n), -1);
        QVERIFY(o.notMetni(n).isEmpty() || o.notMetni(n) == u"<silinmiş>"_s);
        // Hiç kaydedilmemiş yazı silinince kayıt doğmaz.
        const QString d = o.m->bosDevam(o.notEkle(u"öteki"_s, BOLUM, 400));
        if (!d.isEmpty()) {
            o.m->notYaz(d, u"yaz"_s);
            o.m->notYaz(d, QString());
            o.m.reset();
            QVERIFY(o.yerlesti());
            QVERIFY(!o.isaret->ozet().isaret(d));
        }
    }

    // 8c düzeltme turu 1 (M4): silme sorulurken not başka yerde uzadıysa silinmez; alan yeni yazıyı gösterir, kullanıcıya
    // söylenir. Veri iş parçacığı da eski tabanla gelen silmeyi yapmaz (yarış: değişiklik silme yolda iken inmiş).
    void silme_sorulurken_gelen_ek_silinmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy degisti(o.m.get(), &DefterModeli::silmedenDegisti);
        o.m->notYaz(n, QString());   // bütün yazı silindi, soru açık
        o.disaridanYaz(n, u"asıl\ntelefon eki"_s);
        QTRY_COMPARE(o.isaret->ozet().isaret(n)->notMetni, u"asıl\ntelefon eki"_s);
        QCOMPARE(o.gosterilen(n), QString());   // alan kullanıcının boşalttığı hâlde
        o.m->notSil(n);
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(o.m->bekleyenYazim(), 0);
        QCOMPARE(o.gosterilen(n), u"asıl\ntelefon eki"_s);
        QVERIFY(o.yerlesti());
        QTest::qWait(100);
        QCOMPARE(o.notMetni(n), u"asıl\ntelefon eki"_s);
        QCOMPARE(o.isler.size(), 0);
        // Veri iş parçacığı: taban artık notun metni değilse silme yazılmaz, saklanan sürüm de silinmez.
        Isaret bos = *o.isaret->ozet().isaret(n);
        bos.notMetni.clear();
        anytype::DefterYazimi y;
        y.anahtar = n;
        y.kitap = KITAP;
        y.taban = u"asıl"_s;
        y.plan.guncellenen << bos;
        QVERIFY(o.isaret->notYaz(y));
        QVERIFY(o.yerlesti());
        QTest::qWait(100);
        QCOMPARE(o.notMetni(n), u"asıl\ntelefon eki"_s);
        QCOMPARE(o.isler.size(), 0);
    }

    // 8c düzeltme turu 1 (M8): kaydetmeyen kipte devam satırına yazılıp Defter kapanınca, dönüşte yazı kendi anahtarıyla
    // eklenir: "başka yerde silinmişti" denmez, yeni anahtar üretilmez.
    void sahipsiz_devam_sessizce_yazilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.telefonNotu(u"telefonda"_s);
        for (const bool acik : {true, false}) {
            o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
            o.m->kitapAyarla(KITAP);
            QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
            const QString d = o.m->bosDevam(n);
            QVERIFY(!d.isEmpty());
            AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
            o.m->notYaz(d, u"devam %1"_s.arg(acik));
            o.m.reset();   // Defter kapandı, yazı sahipsiz
            QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
            if (acik) {   // Defter yeniden açılınca: devam satırı yazıyla yerinde
                o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
                o.m->kitapAyarla(KITAP);
                QTRY_VERIFY(o.m->hazir() && o.m->notaKay(d) >= 0);
                QCOMPARE(o.gosterilen(d), u"devam 1"_s);
            }
            std::optional<QSignalSpy> yeniden;
            if (acik)
                yeniden.emplace(o.m.get(), &DefterModeli::yenidenEklendi);
            AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
            QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
            QVERIFY(o.yerlesti());
            QTRY_COMPARE(o.notMetni(d), u"devam %1"_s.arg(acik));
            QCOMPARE(yeniden ? yeniden->size() : 0, 0);
            QCOMPARE(o.notMetni(n), u"telefonda"_s);
            o.m.reset();
            // Sonraki tur için devam yazısı silinir: telefonun parçası yine son.
            o.disaridanSil(d);
            QTRY_VERIFY(!o.isaret->ozet().isaret(d));
        }
    }

    // P25 I3: kaydetmeyen kipe geçmeden önce bekleyen metin yazılır.
    void test_kaydetmeyen_kipe_gecerken_bekleyen_yazilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        o.m->notYaz(n, u"yarım kalan"_s);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"yarım kalan"_s);
        QCOMPARE(o.m->bekleyenYazim(), 0);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
    }

    // Yazım veri iş parçacığında düşerse metin alanda kalır, bekleyen sayılır; kapı açılınca yazılır.
    void test_yazilamayan_metin_alanda_kalir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"eski"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"düşecek"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.m->bekleyenYazim(), 1);
        QCOMPARE(o.gosterilen(n), u"düşecek"_s);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        // Model kapanınca da sayılır (uygulama açık kaldıkça bekler).
        o.m.reset();
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);   // son yazım düşünce sahipsiz kalır
        o.veri->kaydetmeAyarla(true);
        QVERIFY(o.modelKur());
        QTRY_COMPARE(o.notMetni(n), u"düşecek"_s);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Bekleyen metnin notu o arada başka yerde silinmişse metin yeni not olarak yazılır: yazılamadan sorulup durmaz.
    void test_silinen_notun_sahipsiz_metni_yazilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        for (const bool acik : {false, true}) {
            const QString n = o.notEkle(u"eski"_s);
            o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
            o.m->kitapAyarla(KITAP);
            QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
            AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
            o.m->notYaz(n, u"**emek** %1"_s.arg(acik));
            o.m.reset();   // Defter kapandı
            QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
            o.disaridanSil(n);
            QTRY_VERIFY(!o.isaret->ozet().isaret(n));
            if (acik) {   // Defter yeniden açılınca da
                o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
                o.m->kitapAyarla(KITAP);
                QTRY_VERIFY(o.m->hazir());
            }
            AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
            QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
            QVERIFY(o.yerlesti());
            const auto l = o.isaret->kitapIsaretleri(KITAP);
            QCOMPARE(std::count_if(l.cbegin(), l.cend(), [&](const Isaret& i) {
                return i.anahtar != n && i.notMetni == u"emek %1"_s.arg(acik) && i.bolum == BOLUM && i.bas == 200;
            }), 1);
            QCOMPARE(o.notMetni(n), u"<silinmiş>"_s);
        }
    }

    // ---- Defter taslakları yerel depoda (birleşme k5, Ö-1) ----

    // Defter'de yazılıp kaydedilemeyen metin Okur'un yerel deposunda kalır (kaydetmeyen kipte de, Görev 9'un kelime notu
    // taslakları gibi): uygulama çökse ya da kapansa da yeniden açılınca kitabın Defter'inde geri gelir; kaydetmeye dönünce
    // yazılır, taslak ancak yazım başarılı olunca silinir.
    void defter_taslagi_yerel_depoda_kalir_yeniden_acilinca_gelir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"**yarım** kalan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"**yarım** kalan"_s));
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        QCOMPARE(DefterBekleyenleri::ornek()->saklanan(), 1);   // kapanış penceresi "yitirilir" demez
        QCOMPARE(DefterBekleyenleri::ornek()->yitecek(), 0);
        o.m.reset();
        // Veri deposu kapalıyken bellekteki metin yerel depoya gidemez: kapanış penceresi onu "yitirilir" diye sayar.
        o.veri->durdur();
        QTRY_COMPARE(DefterBekleyenleri::ornek()->yitecek(), 1);
        QCOMPARE(DefterBekleyenleri::ornek()->saklanan(), 0);
        QVERIFY(o.yenidenAc());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        QCOMPARE(DefterBekleyenleri::ornek()->yitecek(), 0);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        QCOMPARE(o.gosterilen(n), u"**yarım** kalan"_s);
        QCOMPARE(o.m->bekleyenYazim(), 1);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"**yarım** kalan"_s));
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"yarım kalan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // "Not al"ın henüz kaydı olmayan taslağı da yerel depoda kalır: yeniden açılışta aynı yerde, kendi anahtarıyla taslak
    // satırı olarak gelir; kaydetmeye dönünce ilk kaydı o anahtarla yazılır.
    void not_al_taslagi_yeniden_acilinca_gelir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir());
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        const Isaret t = notAlTaslagi(b, KITAP, 200, 240, anytype::cumleSonu(b, 240), 0, int(b.sayfalar.size()), simdi());
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        QCOMPARE(o.m->notAl(QVariant::fromValue(t)), t.anahtar);
        QTRY_VERIFY(o.m->notaKay(t.anahtar) >= 0);
        o.m->notYaz(t.anahtar, u"- ilk **söz**"_s);
        QTRY_COMPARE(o.taslakMetni(t.anahtar), std::optional<QString>(u"- ilk **söz**"_s));
        o.m.reset();
        QVERIFY(o.yenidenAc());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(t.anahtar) >= 0);
        QVERIFY(o.rol(o.m->notaKay(t.anahtar), DefterModeli::TaslakRolu).toBool());
        QCOMPARE(o.gosterilen(t.anahtar), u"- ilk **söz**"_s);
        QVERIFY(!o.isaret->ozet().isaret(t.anahtar));
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(o.isaret->ozet().isaret(t.anahtar));
        const Isaret i = *o.isaret->ozet().isaret(t.anahtar);
        QCOMPARE(i.notMetni, u"ilk söz"_s);
        QCOMPARE(i.secili, t.secili);
        QTRY_COMPARE(o.taslakMetni(t.anahtar), std::nullopt);
    }

    // Taslak yazımdan önce silinmez: yazım veri iş parçacığında düşerse taslak yerel depoda kalır; yazım gerçekten başarılı
    // olunca (aynı işlemde) silinir.
    void taslak_yazim_basarili_olunca_silinir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"eski"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"düşecek"_s);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.m->bekleyenYazim(), 1);
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"düşecek"_s));
        o.veri->kaydetmeAyarla(true);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"düşecek"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        // Yazım sürerken yeniden yazılan yeni metin, eskinin yazımıyla silinmez.
        o.m->notYaz(n, u"ikinci"_s);
        o.m->yazimlariBosalt();
        o.m->notYaz(n, u"üçüncü"_s);
        // Düzeltme 1 (m3): "üçüncü"nün yazımı (YAZIM_MS saati) denetimden önce gelmesin: kapı, "ikinci"nin yazımından sonra
        // (sırayla) kapanır; saat dolarsa yazım düşer, taslak kalır.
        o.veri->kaydetmeAyarla(false, true);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"ikinci"_s);
        // "üçüncü"nün taslağı "ikinci"den sonra kuyrukta: "ikinci" depoda görününce henüz yazılmamış olabilir. Beklemeli
        // karşılaştırma değil: düşen yazımın taslağı yeniden koyması yanlış silmeyi örtmesin.
        QMetaObject::invokeMethod(o.veri->servis(), [] {}, Qt::BlockingQueuedConnection);
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"üçüncü"_s));
        o.veri->kaydetmeAyarla(true);
        o.m->yazimlariBosalt();
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        // Denetim düzeltme 1 (M-6): model yıkıldıktan sonra düşen yazım da taslağı silmez. Model artık geri koyamaz; taslak
        // yazımdan önce silinseydi metin yalnız bellekte kalırdı.
        o.veri->kaydetmeAyarla(false);
        o.m->notYaz(n, u"ölü modelde"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"ölü modelde"_s));
        o.m.reset();   // kapanış yazımı veri iş parçacığında düşer
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"ölü modelde"_s));
        QCOMPARE(o.notMetni(n), u"üçüncü"_s);
    }

    // İleri birleşme (M-3): Defter kapandıktan sonra düşen "Not al" yazımı hayalet bekleyen bırakmaz. Kayıt yerel depodaki
    // taslağın anahtarı ve bayraklarıyla (son bilinen yer, "Not al") alınır: kaydetmeye dönünce Defter açılmadan yazılır,
    // kapanış penceresi her çıkışta "1 not" demeye devam etmez.
    void olu_modelin_dusen_not_al_yazimi_yazilir()
    {
        // Önceki sınamaların bellekte bıraktığı bekleyenler (tekil) sayıma karışmasın: veri başlamadan boşaltılır (başlarken
        // bellektekiler yeni depoya yazılırdı).
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        QTRY_VERIFY(DefterBekleyenleri::ornek()->yuklendi());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        auto geriAl = qScopeGuard([&] {
            o.veri->kaydetmeAyarla(true);
            AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        });
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir());
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), BOLUM);
        const Isaret t = notAlTaslagi(b, KITAP, 200, 240, anytype::cumleSonu(b, 240), 0, int(b.sayfalar.size()), simdi());
        QCOMPARE(o.m->notAl(QVariant::fromValue(t)), t.anahtar);
        QTRY_VERIFY(o.m->notaKay(t.anahtar) >= 0);
        o.m->notYaz(t.anahtar, u"- kapanışta **düşen**"_s);
        QTRY_COMPARE(o.taslakMetni(t.anahtar), std::optional<QString>(u"- kapanışta **düşen**"_s));
        o.veri->kaydetmeAyarla(false);
        o.m.reset();   // kapanış yazımı veri iş parçacığında düşer; model artık geri alamaz
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        QVERIFY(!o.isaret->ozet().isaret(t.anahtar));
        o.veri->kaydetmeAyarla(true);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(o.isaret->ozet().isaret(t.anahtar));
        QCOMPARE(o.isaret->ozet().isaret(t.anahtar)->notMetni, u"kapanışta düşen"_s);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QTRY_COMPARE(o.taslakMetni(t.anahtar), std::nullopt);
        // Yeniden açılışta da sayılmaz (yinelenen, işaretsiz taslak kalmadı).
        QVERIFY(o.yenidenAc());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Geri alınan düzenlemenin taslağı kalmaz; yazılmadan eski metnine dönen düzenlemenin de.
    void geri_alinan_taslak_yerel_depodan_silinir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->saatAyarla([t = simdi()] { return t; });
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"vazgeçilecek"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"vazgeçilecek"_s));
        o.m->notGeriAl(n);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        o.m->notYaz(n, u"boşalacak"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"boşalacak"_s));
        o.m->notYaz(n, QString());
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);   // durmadı, kaydedilmedi: dönülecek metin kayıttaki
        o.m->notGeriAl(n);
        QCOMPARE(o.gosterilen(n), u"eski"_s);
        o.m->notYaz(n, u"dönecek"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"dönecek"_s));
        o.m->notYaz(n, u"eski"_s);
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Yeniden açılışta kaydediliyorsa yerel depodan gelen taslak kitabın Defter'i açılmadan da yazılır (işaret özeti
    // geldikten sonra: notun bugünkü hâli bilinmeden yeni not sanılmaz).
    void yeniden_acilista_kaydediyorsa_taslak_yazilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"sonra yazılacak"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"sonra yazılacak"_s));
        o.m.reset();
        o.veri->durdur();
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        o.veri->baslat(o.dizin.path());
        QTRY_VERIFY(o.veri->hazir());
        QTRY_COMPARE(o.notMetni(n), u"sonra yazılacak"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        const auto l = o.isaret->kitapIsaretleri(KITAP);
        QCOMPARE(l.size(), 1);   // yeni not açılmadı
    }

    // İleri birleşme, soğuk açılış (Android 8712867 ile aynı ilke): oturumun varsayılanı ("serbest") bir karar değildir.
    // Oturum kararından önce yerel depodan gelen Defter taslağı yazılmaz (Defter açılmadan da, açılınca da): oturum başka
    // cihazdaysa kaydetmeyen kipin metni yazılmasın. Karar "kaydetmiyor" ise yine yazılmaz; kaydetmeye dönünce yazılır.
    // Karar hiç gelmezse sınırda (P10: yerel kapı açık) yazılır.
    // k5-ileri yeniden denetimi m-a: verilmiş karar geri alınınca (servis yeniden başlıyor: kararBekle) NOTIFY de yayılır;
    // özelliğe bağlanan QML bayat kalmaz. Karar zaten yokken yeniden bekleme yayın yapmaz.
    void karar_geri_alininca_bildirilir()
    {
        AnytypeVekili* a = AnytypeVekili::ornek();
        a->kararBekle(0);   // sınır 0: hemen verilmiş sayılır
        QTRY_VERIFY(a->oturumKarari());
        QSignalSpy karar(a, &AnytypeVekili::oturumKarariDegisti);
        a->kararBekle(60000);
        QVERIFY(!a->oturumKarari());
        QCOMPARE(karar.size(), 1);
        a->kararBekle(60000);
        QCOMPARE(karar.size(), 1);
        a->kararBekle(0);
        QTRY_VERIFY(a->oturumKarari());
        QCOMPARE(karar.size(), 2);
    }

    // k5 dalga denetimi Minor 1: karar geri alınmışken bekleyen Defter taslağı yazılmaz; karar yeniden gelince yazılır.
    // Kaydetmeye dönüş (kaydediyorDegisti) kararın önünde yayılır: o anda taslak hâlâ beklemede olmalı (yazimlariBosalt'ın
    // iç koruması; dış dinleyiciler gevşese de bu düşer).
    void karar_geri_alininca_taslak_yazilmaz_karar_gelince_yazilir()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        AnytypeVekili* a = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([a] { a->sinamaOturum(u"serbest"_s, QString()); });
        a->kararBekle(0);
        QTRY_VERIFY(a->oturumKarari());
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, a, kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"karar beklerken"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"karar beklerken"_s));
        QCOMPARE(o.m->bekleyenMetin(), 1);
        a->kararBekle(60000);   // karar geri alındı
        QVERIFY(!a->oturumKarari());
        QTest::qWait(DefterModeli::YAZIM_MS + 300);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        QList<std::pair<bool, int>> donusler;   // kaydetmeye dönüş anında: (karar, bekleyen metin)
        const auto prob = connect(a, &AnytypeVekili::kaydediyorDegisti, o.m.get(), [&] {
            if (a->kaydediyor())
                donusler << std::pair{a->oturumKarari(), o.m->bekleyenMetin()};
        });
        a->sinamaOturum(u"serbest"_s, QString());   // önce kaydediyorDegisti (karar yok), sonra karar
        disconnect(prob);
        QCOMPARE(donusler, (QList<std::pair<bool, int>>{{false, 1}}));
        QVERIFY(a->oturumKarari());
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"karar beklerken"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QCOMPARE(o.m->bekleyenMetin(), 0);
    }

    void soguk_acilista_oturum_kararindan_once_taslak_yazilmaz()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();   // önceki sınamaların bellekteki bekleyenleri karışmasın
        Ortam o;
        QVERIFY(o.baslat());
        AnytypeVekili* a = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([a] { a->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        const QString n2 = o.notEkle(u"öteki"_s, BOLUM, 400);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, a, kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0 && o.m->notaKay(n2) >= 0);
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"başka cihazdayken yazılan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"başka cihazdayken yazılan"_s));
        o.m.reset();
        // Soğuk açılış: oturum varsayılanı "serbest", karar henüz yok (sinirMs içinde gelmezse verilmiş sayılır).
        const auto soguk = [&](int sinirMs) {
            o.veri->durdur();
            DefterBekleyenleri::ornek()->sinamaYenidenAc();
            a->sinamaOturum(u"serbest"_s, QString());
            a->kararBekle(sinirMs);
            o.veri->baslat(o.dizin.path());
            return QTest::qWaitFor([&] { return o.veri->hazir() && DefterBekleyenleri::ornek()->yuklendi(); }, 10000);
        };
        QVERIFY(soguk(60000));
        QVERIFY(!a->oturumKarari());
        QTRY_VERIFY(o.isaret->ozetVar());
        // (Veri yeniden başladı: yeni yazım olmadan yerlesti() anlamsız, süre beklenir.)
        QTest::qWait(DefterModeli::YAZIM_MS + 500);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        // Defter açılınca da karar beklenir: metin alanında görünür, yazılmaz.
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, a, kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        QTRY_COMPARE(o.gosterilen(n), u"başka cihazdayken yazılan"_s);
        QTest::qWait(DefterModeli::YAZIM_MS + 500);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        // Karar: oturum başka cihazda; yine yazılmaz.
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        QVERIFY(a->oturumKarari());
        QTest::qWait(300);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        // Kaydetmeye dönünce yazılır.
        a->sinamaOturum(u"serbest"_s, QString());
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(n), u"başka cihazdayken yazılan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        // Karar hiç gelmezse sınırda yazılır (Defter kapalı: DefterBekleyenleri yazar).
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n2, u"sınırda yazılacak"_s);
        QTRY_COMPARE(o.taslakMetni(n2), std::optional<QString>(u"sınırda yazılacak"_s));
        o.m.reset();
        QVERIFY(soguk(1500));
        QTRY_VERIFY(a->oturumKarari());
        QTRY_COMPARE(o.notMetni(n2), u"sınırda yazılacak"_s);
        QTRY_COMPARE(o.taslakMetni(n2), std::nullopt);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Düzeltme 1: kaydetmeyen kipte yeniden açılınca yerel depodan gelen taslak, kaydetmeye dönünce (Defter kapalı) bir kez
    // yazılır. Yazım IsaretVekili::ozetDegisti'yi eşzamanlı yayar; yuklenenleriYaz sahipsizleriYaz'a yeniden girip aynı kaydı
    // ikinci kez yazar, dolaşılan listeyi değiştirirdi (QHash çöküşü).
    void kaydetmeyen_kipte_gelen_taslak_kaydetmeye_donunce_bir_kez_yazilir()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        AnytypeVekili* a = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([a] { a->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, a, kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"kaydetmeyen kipte yazılan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"kaydetmeyen kipte yazılan"_s));
        o.m.reset();
        QVERIFY(o.yenidenAc());
        QTRY_VERIFY(o.isaret->ozetVar());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        o.isler.clear();
        a->sinamaOturum(u"serbest"_s, QString());
        QTRY_COMPARE(o.notMetni(n), u"kaydetmeyen kipte yazılan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QTest::qWait(200);
        QCOMPARE(o.isler.size(), 1);   // bir kez yazıldı
    }

    // Düzeltme 1 (I-1): soğuk açılışta servisin ilk oturum denetimi "başka cihazda" derse yerel depodaki Defter taslağı
    // yazılmaz. Motorsuz gerçek servis vekile baslat'taki gibi bağlanır: kararın sinyali oturum durumundan önce gelseydi
    // vekil kararı varsayılan "serbest"le verir, taslak başka cihazdaki oturumun üstüne yazılırdı.
    void soguk_acilista_servis_baska_cihaz_derse_taslak_yazilmaz()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        AnytypeVekili* a = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([a] { a->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, a, kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"başka cihazdayken yazılan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"başka cihazdayken yazılan"_s));
        o.m.reset();
        // Soğuk açılış: oturum varsayılanı "serbest", karar servisin ilk denetimini bekler.
        o.veri->durdur();
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        a->sinamaOturum(u"serbest"_s, QString());
        a->kararBekle(60000);
        o.veri->baslat(o.dizin.path());
        QVERIFY(QTest::qWaitFor([&] { return o.veri->hazir() && DefterBekleyenleri::ornek()->yuklendi(); }, 10000));
        QTRY_VERIFY(o.isaret->ozetVar());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        OturumServisi s;
        a->sinamaServisBagla(s.servis.get());
        s.oturumKur();
        QTRY_VERIFY_WITH_TIMEOUT(a->oturumKarari(), 5000);
        QTRY_COMPARE(a->oturumDurumu(), u"kaydetmiyor"_s);
        QTest::qWait(DefterModeli::YAZIM_MS + 500);
        QCOMPARE(o.notMetni(n), u"eski"_s);
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"başka cihazdayken yazılan"_s));
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        // Oturum bırakılınca (B kapattı) servis "serbest" der: taslak yazılır.
        s.kayit.yaz(anytype::OturumKaydi{}, nullptr);
        QTRY_COMPARE_WITH_TIMEOUT(a->oturumDurumu(), u"serbest"_s, 5000);
        QTRY_COMPARE(o.notMetni(n), u"başka cihazdayken yazılan"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // M-4, A3-29: başka hesaba bağlanınca Defter taslağı sahibinin kasasına gider: öbür hesapta görünmez, yazılmaz; sahibi
    // dönünce gelir ve kaydetme mümkün olunca kendi notuna yazılır. Ayar dosyasında kalan eski sürüm taslağı silinir.
    void hesap_degisince_defter_taslaklari_sahibiyle_doner()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"önceki hesabın"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"önceki hesabın"_s));
        o.m.reset();
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        Ayarlar::ornek()->notTaslagiYaz(KITAP, u"eski sürümün taslağı"_s);
        Ayarlar::ornek()->notTaslagiYaz(u"u-"_s + QString(32, u'a'), u"eklenen kitabın"_s);
        VeriServisi* s = o.veri->servis();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QCOMPARE(o.taslakMetni(n), std::nullopt);
        QVERIFY(o.depo->durumlar(u"taslak.defter."_s).isEmpty());
        QCOMPARE(Ayarlar::ornek()->notTaslagi(KITAP), QString());
        QCOMPARE(Ayarlar::ornek()->notTaslagi(u"u-"_s + QString(32, u'a')), QString());
        // Yeni hesabın kendi taslağı; üçüncü hesapta ikisi de yok.
        QTRY_VERIFY(DefterBekleyenleri::ornek()->yuklendi());
        const QString json = u"{\"k\":\"%1\",\"m\":\"yeni hesabın\",\"t\":\"\",\"s\":\"not\"}"_s.arg(KITAP);
        o.veri->defterTaslagiYaz(u"b-notu"_s, json);
        const auto gec = [s](const QString& hesap) {
            QMetaObject::invokeMethod(s, [s, hesap] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, hesap); },
                                      Qt::BlockingQueuedConnection);
        };
        gec(u"hesap-c"_s);
        QVERIFY(o.depo->durumlar(u"taslak."_s).isEmpty());
        gec(u"hesap-b"_s);
        QCOMPARE(o.depo->durum(u"taslak.defter.b-notu"_s), std::optional<QString>(json));
        QCOMPARE(o.taslakMetni(n), std::nullopt);
        gec(u"hesap-a"_s);
        QCOMPARE(o.taslakMetni(n), std::optional<QString>(u"önceki hesabın"_s));
        QCOMPARE(o.depo->durumlar(u"taslak."_s).size(), 1);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QTRY_COMPARE(o.notMetni(n), u"önceki hesabın"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // İleri birleşme (M-1): hesap değişirken GUI'nin önceki hesap için kuyruğa koyduğu Defter taslağı yazımı (silinmeyi henüz
    // duymadan: ör. eski taslak taşıması) yeni hesabın deposuna yazılmaz; yazım hesap nesliyle etiketlenir (kelime notu
    // taslakları gibi, Görev 9 düzeltme 3 m3). Nesil yetişince yazım yine olur.
    void hesap_degisirken_eski_hesabin_defter_taslagi_yazilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        VeriServisi* s = o.veri->servis();
        const auto bekle = [s] { QMetaObject::invokeMethod(s, [] {}, Qt::BlockingQueuedConnection); };
        const QString json = u"{\"k\":\"%1\",\"m\":\"önceki hesabın\",\"t\":\"\",\"s\":\"not\"}"_s.arg(KITAP);
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QCoreApplication::processEvents();
        const quint64 onceki = o.veri->hesapNesli();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        // GUI silinmeyi henüz duymadı (kuyrukta): bu yazım önceki hesabın.
        QCOMPARE(o.veri->hesapNesli(), onceki);
        o.veri->defterTaslagiYaz(u"onceki-hesap"_s, json);
        bekle();
        QCOMPARE(o.depo->durum(u"taslak.defter.onceki-hesap"_s), std::nullopt);
        QTRY_VERIFY(o.veri->hesapNesli() > onceki);
        o.veri->defterTaslagiYaz(u"yeni-hesap"_s, json);
        bekle();
        QVERIFY(o.depo->durum(u"taslak.defter.yeni-hesap"_s).has_value());
    }

    // Düzeltme 1 (m1): GUI hesabın değiştiğini duymadan kuyruğa giren Defter notu yazımı da yeni hesaba yazılmaz (sözlük
    // yazımları gibi hesap nesliyle düşer); düşen yazım bekleyen olarak geri konmaz.
    void hesap_degisirken_eski_hesabin_defter_notu_yazilmaz()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        VeriServisi* s = o.veri->servis();
        const auto bekle = [s] { QMetaObject::invokeMethod(s, [] {}, Qt::BlockingQueuedConnection); };
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QTest::qWait(100);
        const QString n = o.notEkle(u"eski"_s);
        QVERIFY(o.yerlesti());
        Isaret i = *o.isaret->ozet().isaret(n);
        const quint64 onceki = o.veri->hesapNesli();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        // GUI silinmeyi henüz duymadı (kuyrukta): bu yazım önceki hesabın.
        QCOMPARE(o.veri->hesapNesli(), onceki);
        i.notMetni = u"önceki hesabın notu"_s;
        i.guncelleme = simdi();
        anytype::DefterYazimi d;
        d.plan.guncellenen << i;
        d.anahtar = n;
        d.kitap = KITAP;
        d.metin = i.notMetni;
        d.taban = u"eski"_s;
        QVERIFY(o.isaret->notYaz(d) > 0);
        bekle();
        QTRY_VERIFY(o.veri->hesapNesli() > onceki);
        QVERIFY(o.yerlesti());
        QVERIFY(o.notMetni(n) != u"önceki hesabın notu"_s);
        for (const QStringList& is : std::as_const(o.isler))
            QVERIFY2(is.value(1) != n, qPrintable(is.join(u'|')));
        QTest::qWait(200);
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // Düzeltme 1 (m2): Defter'i kapanmış kitabın düşen yazımının yerel taslağı yoksa (okunamadı) kayıt bellekte kalmakla
    // yetinmez, yerel depoya yeniden yazılır: kapanış penceresinin "bu bilgisayarda saklanıyor"u doğrudur, yeniden açılışta da
    // kalır, kaydetmeye dönünce yazılır.
    void taslagi_olmayan_dusen_yazim_yerel_depoya_yazilir()
    {
        DefterBekleyenleri::ornek()->sinamaYenidenAc();
        Ortam o;
        QVERIFY(o.baslat());
        QTRY_VERIFY(DefterBekleyenleri::ornek()->yuklendi());
        AnytypeVekili* a = AnytypeVekili::ornek();
        auto geriAl = qScopeGuard([a] { a->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.taslakMetni(n), std::nullopt);
        a->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        Isaret i = *o.isaret->ozet().isaret(n);
        i.notMetni = u"taslaksız düşen"_s;
        i.guncelleme = simdi();
        anytype::DefterYazimi d;
        d.plan.guncellenen << i;
        d.anahtar = n;
        d.kitap = KITAP;
        d.metin = i.notMetni;
        d.taban = u"eski"_s;
        QVERIFY(o.isaret->notYaz(d) > 0);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"taslaksız düşen"_s));
        QVERIFY(o.yenidenAc());
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 1);
        a->sinamaOturum(u"serbest"_s, QString());
        QTRY_COMPARE(o.notMetni(n), u"taslaksız düşen"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
    }

    // İleri birleşme (M-1): hesap değişince açık Defter'in kaydedilmemiş metni de bırakılır (kelime notu taslakları gibi,
    // KelimeTaslaklari.yukle(…, true)): önceki hesabın metni yeni hesaba yazılmaz, kapanışta sayılmaz.
    void hesap_degisince_acik_defterin_bekleyeni_birakilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        auto geriAl = qScopeGuard([] { AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString()); });
        const QString n = o.notEkle(u"eski"_s);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, AnytypeVekili::ornek(), kulliyat());
        o.m->kitapAyarla(KITAP);
        QTRY_VERIFY(o.m->hazir() && o.m->notaKay(n) >= 0);
        AnytypeVekili::ornek()->sinamaOturum(u"kaydetmiyor"_s, u"Dizüstü"_s);
        o.m->notYaz(n, u"önceki hesabın"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::optional<QString>(u"önceki hesabın"_s));
        QCOMPARE(o.m->bekleyenYazim(), 1);
        VeriServisi* s = o.veri->servis();
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-b"_s); },
                                  Qt::BlockingQueuedConnection);
        QTRY_COMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        QCOMPARE(o.m->bekleyenYazim(), 0);
        AnytypeVekili::ornek()->sinamaOturum(u"serbest"_s, QString());
        QTest::qWait(DefterModeli::YAZIM_MS + 500);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.taslakMetni(n), std::nullopt);
        for (const Isaret& i : o.isaret->kitapIsaretleri(KITAP))
            QVERIFY2(!i.notMetni.contains(u"önceki hesabın"_s), qPrintable(i.anahtar));
        QCOMPARE(DefterBekleyenleri::ornek()->sayi(), 0);
        // A3-29: sahibi dönünce açık Defter'e gelir, yazılır.
        QMetaObject::invokeMethod(s, [s] { s->kimlikAyarla(QUrl(u"http://127.0.0.1:9/"_s), u"t"_s, u"hesap-a"_s); },
                                  Qt::BlockingQueuedConnection);
        QTRY_COMPARE(o.notMetni(n), u"önceki hesabın"_s);
        QTRY_COMPARE(o.taslakMetni(n), std::nullopt);
    }

    // I-1: eski sürümün (kitap-k5) kitap başına not taslağı ("notTaslaklari/<kitap>", yerel ayar dosyası) açılışta Defter
    // taslağına taşınır: görünür (eskiTaslak), atılabilir, geri alınabilir; görülmeden silinmez (eşitleme kapanınca, kitap
    // kaydı gidince ayar dosyasının temizliği ona dokunmaz). Ayar dosyasından ancak yerel depoya yazıldığı görülünce silinir.
    void eski_surumun_not_taslagi_defter_taslagina_tasinir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString eklenen = u"u-"_s + QString(32, u'b');
        Ayarlar::ornek()->notTaslagiYaz(KITAP, u"Külliyat notu"_s);
        Ayarlar::ornek()->notTaslagiYaz(eklenen, u"Eklenen kitabın notu"_s);
        QVERIFY(o.yenidenAc());
        DefterBekleyenleri* d = DefterBekleyenleri::ornek();
        QCOMPARE(d->eskiTaslak(KITAP), u"Külliyat notu"_s);
        QCOMPARE(d->eskiTaslak(eklenen), u"Eklenen kitabın notu"_s);
        QTRY_COMPARE(Ayarlar::ornek()->notTaslagi(KITAP), QString());
        QTRY_COMPARE(Ayarlar::ornek()->notTaslagi(eklenen), QString());
        QCOMPARE(o.depo->durumlar(u"taslak.defter.eski."_s).size(), 2);
        QCOMPARE(d->sayi(), 0);   // yazılacak bir şey değil (yeri yok): kapanışta sorulmaz
        // Eşitleme kapanınca ve kitap kaydı gidince ayar dosyası temizlenir; taşınan taslak kalır.
        Ayarlar::ornek()->notTaslaklariniSil();
        Ayarlar::ornek()->notTaslaklariniSuz({});
        QVERIFY(o.yenidenAc());
        QCOMPARE(d->eskiTaslak(eklenen), u"Eklenen kitabın notu"_s);
        // At: yerel depodan da gider; geri al: döner.
        QSignalSpy degisti(d, &DefterBekleyenleri::eskiTaslaklarDegisti);
        d->eskiTaslagiAt(eklenen);
        QCOMPARE(d->eskiTaslak(eklenen), QString());
        QVERIFY(degisti.size() >= 1);
        QTRY_COMPARE(o.depo->durumlar(u"taslak.defter.eski."_s).size(), 1);
        d->eskiTaslagiGeriKoy(eklenen, u"Eklenen kitabın notu"_s);
        QCOMPARE(d->eskiTaslak(eklenen), u"Eklenen kitabın notu"_s);
        QTRY_COMPARE(o.depo->durumlar(u"taslak.defter.eski."_s).size(), 2);
        QVERIFY(o.yenidenAc());
        QCOMPARE(d->eskiTaslak(eklenen), u"Eklenen kitabın notu"_s);
        d->eskiTaslagiAt(eklenen);
        d->eskiTaslagiAt(KITAP);
        QTRY_VERIFY(o.depo->durumlar(u"taslak.defter.eski."_s).isEmpty());
    }

    // Denetim düzeltme 1 (M-4): yerel depo eski taslağı hiç yazamıyorsa taşıma veri ve GUI iş parçacıkları arasında
    // durmadan yeniden denenmez (sınırlı deneme); taslak ayar dosyasında kalır ve Defter'de görünür.
    void eski_taslak_yazilamazsa_tasima_donmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"tetik"_s);
            db.setDatabaseName(o.dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY2(q.exec(u"CREATE TRIGGER eski_yazilamaz BEFORE INSERT ON durum WHEN NEW.anahtar LIKE 'taslak.defter.eski.%' "
                            "BEGIN SELECT RAISE(ABORT, 'yazilamaz'); END"_s),
                     qPrintable(q.lastError().text()));
            db.close();
        }
        QSqlDatabase::removeDatabase(u"tetik"_s);
        auto temizle = qScopeGuard([] { Ayarlar::ornek()->notTaslagiYaz(KITAP, QString()); });
        Ayarlar::ornek()->notTaslagiYaz(KITAP, u"Yazılamayan eski not"_s);
        QVERIFY(o.yenidenAc());
        DefterBekleyenleri* d = DefterBekleyenleri::ornek();
        QCOMPARE(d->eskiTaslak(KITAP), u"Yazılamayan eski not"_s);
        QTest::qWait(1500);
        QVERIFY2(d->tasimaDenemesi() <= 3, qPrintable(QString::number(d->tasimaDenemesi())));
        QCOMPARE(Ayarlar::ornek()->notTaslagi(KITAP), u"Yazılamayan eski not"_s);
        QCOMPARE(d->eskiTaslak(KITAP), u"Yazılamayan eski not"_s);
    }

    // m1: Defter verisi işaret özetinden önce gelse de başka yerde silinen nota yazılan metin kurtarılır.
    void test_veri_ozetten_once_gelse_de_kurtarilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QSignalSpy yeniden(o.m.get(), &DefterModeli::yenidenEklendi);
        o.m->notYaz(n, u"kurtarılacak emek"_s);
        const auto k = o.depo->kayit(isaret_ns::NOT, n);
        o.depo->yerelSil(isaret_ns::NOT, n, Hlc::bicim(std::max(simdi(), Hlc::ms(k->hlc) + 1), 0, TELEFON));
        o.m->yazimlariBosalt();
        anytype::DefterVerisi v;
        v.kitap = KITAP;
        v.sonYazim = o.isaret->yazimSayaci();
        emit o.veri->defterVerisi(v);   // özetten önce
        o.veri->isaretlerDisaridanYazildi();
        QTRY_COMPARE_WITH_TIMEOUT(yeniden.size(), 1, 5000);
        QVERIFY(o.yerlesti());
        QTRY_COMPARE(o.notMetni(yeniden[0].at(0).toString()), u"kurtarılacak emek"_s);
    }

    // m3, m4: Anytype'ın blok sınırından doğan "(devam)" parçaları Defter'de tek satır; notun alıntısı bölüm başlığında
    // varsa yinelenmez.
    void test_devam_birlesir_alinti_yinelenmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        anytype::defter_kaydi::sayfadakileriYaz(*o.depo, KITAP, {10});
        QVERIFY(o.modelKur());
        QStringList basliklar;
        for (int i = 0; i < o.m->rowCount(); ++i)
            if (o.tur(i) == u"bolum"_s)
                basliklar << o.rol(i, DefterModeli::BaslikRolu).toString();
        QCOMPARE(basliklar.size(), 1);
        QVERIFY2(!basliklar[0].contains(u"devam"_s), qPrintable(basliklar[0]));
        // Açınca bütün bölümün metni.
        o.m->acKapa(o.turler().indexOf(u"bolum"_s));
        QVERIFY(o.turler().contains(u"metin"_s));
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(KITAP), 10);
        QString hepsi;
        for (int i = 0; i < o.m->rowCount(); ++i)
            if (o.tur(i) == u"metin"_s)
                hepsi += QTextDocumentFragment::fromHtml(o.rol(i, DefterModeli::HtmlRolu).toString()).toPlainText();
        const QRegularExpression bosluk(u"[\\s\\x{200b}-\\x{200f}\\x{feff}]"_s, QRegularExpression::UseUnicodePropertiesOption);
        hepsi.remove(bosluk);
        QString beklenen = b.metin;
        beklenen.remove(bosluk);
        // Bütün bölüm (birleşen parçaların arası dahil) sırayla.
        int fark = 0;
        while (fark < std::min(hepsi.size(), beklenen.size()) && hepsi[fark] == beklenen[fark])
            ++fark;
        QVERIFY2(fark == beklenen.size() && hepsi.size() == beklenen.size(),
                 qPrintable(u"%1/%2: …%3 | …%4"_s.arg(fark).arg(beklenen.size()).arg(hepsi.mid(fark - 20, 40), beklenen.mid(fark - 20, 40))));

        // Alıntı: notla biten bölümün başlığında görünüyorsa notun satırında yinelenmez.
        const QString n = o.notEkle(u"not"_s);
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        const int s = o.m->notaKay(n);
        QCOMPARE(o.tur(s - 1), u"bolum"_s);
        QVERIFY(o.rol(s - 1, DefterModeli::BaslikRolu).toString().contains(u"“"_s));
        QCOMPARE(o.rol(s, DefterModeli::BaslikRolu).toString(), QString());
    }

    // Görev 9 düzeltme 1 (I1 sınıfı "alan düzenlenemez olurken yazılmamış metin", Defter üyesi): yazarken not salt okunura
    // dönerse (Anytype'ta biçimlendi) ilk tuşta modele geçen metin yitmez, yazım saatinde yazılır.
    void test_yazarken_salt_okunura_donen_not_yitmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"asıl"_s);
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        o.m->notYaz(n, u"benim yazdığım"_s);
        anytype::defter_kaydi::notYaz(*o.depo, n, {u"- **biçimli** asıl"_s, true, false});
        o.m->yazimlariBosalt();
        QTRY_COMPARE(o.notMetni(n), u"benim yazdığım"_s);
        QCOMPARE(o.m->bekleyenYazim(), 0);
    }

    void test_salt_okunur_not_yazilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QString n = o.notEkle(u"[resim]"_s);
        anytype::defter_kaydi::notYaz(*o.depo, n, {QString(), true, false});
        QVERIFY(o.modelKur());
        QTRY_VERIFY(o.m->notaKay(n) >= 0);
        QVERIFY(o.rol(o.m->notaKay(n), DefterModeli::SaltOkunurRolu).toBool());
        o.m->notYaz(n, u"olmaz"_s);
        QCOMPARE(o.m->bekleyenYazim(), 0);
    }

    // Külliyatın en uzun kitabı (blok sayısıyla) bütünüyle okunmuş: GUI iş parçacığı takılmaz.
    // Birleşme (okuma-duzeni → anytype): Defter'deki dipnot işaretinin penceresi sayfadakiyle aynı notu verir: NotMetni
    // (numara, biçimli gövde, düz metin). Kırık Testi 14'ün notları son bölümde (Görev 9): pencere boş kalmaz.
    void dipnot_penceresi_sayfadakiyle_ayni_data()
    {
        QTest::addColumn<QString>("kitap");
        QTest::addColumn<int>("bolum");
        QTest::addColumn<QString>("isaret");   // bölümde bakılan işaret ve beklenen notu
        QTest::addColumn<QString>("numara");
        QTest::addColumn<QString>("duz");
        // tst_not_metni'nin baska_bolumdeki_not'u: basılı 1. sayfadaki işaret.
        const auto bolumu = [](const QString& kitap, const QString& isaret) {
            const KitapBilgisi k = *kulliyat()->kitap(kitap);
            for (int i = 0; i < kulliyat()->bolumler(k).size(); ++i)
                for (const Sayfa& s : kulliyat()->bolum(k, i).sayfalar)
                    for (const Blok& x : s.bloklar)
                        for (const Parca& p : x.parcalar)
                            if (s.no == 1 && p.tur == ParcaTuru::DipnotIsareti && !p.numara && p.metin.trimmed() == isaret)
                                return i;
            return -1;
        };
        const QString kt14 = u"herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170"_s;
        const QString hitap = u"herkul:pirlanta:hitap-cicekleri-192"_s;
        QTest::newRow("kt14") << kt14 << bolumu(kt14, u"1"_s) << u"1"_s << u"1"_s << u"Enfâl sûresi, 8/60."_s;
        QTest::newRow("hitap-calibre") << hitap << bolumu(hitap, u"[8]"_s) << u"[8]"_s << u"8"_s << u"HACC [22]: 8"_s;
        QTest::newRow("risale") << KITAP << 1 << QString() << QString() << QString();
    }

    void dipnot_penceresi_sayfadakiyle_ayni()
    {
        QFETCH(QString, kitap);
        QFETCH(int, bolum);
        QFETCH(QString, isaret);
        QFETCH(QString, numara);
        QFETCH(QString, duz);
        QVERIFY(bolum >= 0);
        Ortam o;
        QVERIFY(o.baslat());
        anytype::defter_kaydi::sayfadakileriYaz(*o.depo, kitap, {bolum});
        QVERIFY(o.modelKur(kitap));
        int bolumSatiri = -1;
        for (int i = 0; i < o.m->rowCount() && bolumSatiri < 0; ++i)
            if (o.tur(i) == u"bolum"_s && o.rol(i, DefterModeli::HedefRolu).toMap().value(u"bolum"_s).toInt() == bolum)
                bolumSatiri = i;
        QVERIFY2(bolumSatiri >= 0, qPrintable(o.turler().join(u' ')));
        o.m->acKapa(bolumSatiri);
        const Bolum b = kulliyat()->bolum(*kulliyat()->kitap(kitap), bolum);
        static const QRegularExpression adres(u"href=\"dipnot:(\\d+)\""_s);
        int bakilan = 0;
        bool beklenenBulundu = isaret.isEmpty();
        for (int i = bolumSatiri + 1; i < o.m->rowCount() && o.tur(i) == u"metin"_s; ++i) {
            const QString html = o.rol(i, DefterModeli::HtmlRolu).toString();
            for (auto e = adres.globalMatch(html); e.hasNext();) {
                const int bas = e.next().captured(1).toInt();
                std::optional<NotMetni> beklenen;
                QString yazi;
                for (int si = 0; si < b.sayfalar.size(); ++si)
                    for (const QList<Blok>* l : {&b.sayfalar[si].bloklar, &b.sayfalar[si].dipnotlar})
                        for (const Blok& x : *l)
                            for (const Parca& p : x.parcalar)
                                if (p.tur == ParcaTuru::DipnotIsareti && p.bas == bas) {
                                    beklenen = notMetni(b, si, p.hedef, p.metin);
                                    yazi = p.metin.trimmed();
                                }
                const QVariantMap d = o.m->dipnot(i, bas);
                QCOMPARE(d.value(u"numara"_s).toString(), beklenen ? beklenen->numara : QString());
                QCOMPARE(d.value(u"html"_s).toString(), beklenen ? beklenen->html : QString());
                QCOMPARE(d.value(u"metin"_s).toString(), beklenen ? beklenen->duz : QString());
                if (yazi == isaret && beklenen) {
                    beklenenBulundu = true;
                    QCOMPARE(d.value(u"numara"_s).toString(), numara);
                    QVERIFY2(d.value(u"metin"_s).toString().startsWith(duz), qPrintable(d.value(u"metin"_s).toString()));
                }
                ++bakilan;
            }
        }
        QVERIFY2(bakilan > 0, "Defter'in metninde dipnot işareti yok");
        QVERIFY2(beklenenBulundu, qPrintable(isaret));
        // Başka satırda ya da işaretin dışında: boş.
        QVERIFY(o.m->dipnot(bolumSatiri, 0).isEmpty());
        QVERIFY(o.m->dipnot(-1, 0).isEmpty());
    }

    // Birleşme (kitap-k5 → anytype): eklenen kitabın (paket v2) tablosundaki dipnot işareti hücrededir. Defter'in metni
    // tablonun hücrelerini gösterir, hücredeki işaret hap olur ve penceresi notu açar.
    void eklenen_kitabin_tablosundaki_dipnot()
    {
        const QString kimlik = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        const auto k = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku(),
                                                        qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        const KitapBilgisi kitap = *k->kitap(kimlik);
        int bolum = -1, isaretBasi = -1;
        for (int i = 0; i < k->bolumler(kitap).size() && bolum < 0; ++i)
            for (const Sayfa& s : k->bolum(kitap, i).sayfalar)
                for (const Blok& x : s.bloklar)
                    if (x.tablo)
                        if (const Parca* p = x.parcaBul([](const Parca& y) { return y.tur == ParcaTuru::DipnotIsareti; })) {
                            bolum = i;
                            isaretBasi = p->bas;
                        }
        QVERIFY(bolum >= 0);
        Ortam o;
        QVERIFY(o.baslat());
        anytype::defter_kaydi::sayfadakileriYaz(*o.depo, kimlik, {bolum});
        QVERIFY(o.modelKur(kimlik, k));
        int bolumSatiri = -1;
        for (int i = 0; i < o.m->rowCount() && bolumSatiri < 0; ++i)
            if (o.tur(i) == u"bolum"_s && o.rol(i, DefterModeli::HedefRolu).toMap().value(u"bolum"_s).toInt() == bolum)
                bolumSatiri = i;
        QVERIFY2(bolumSatiri >= 0, qPrintable(o.turler().join(u' ')));
        o.m->acKapa(bolumSatiri);
        int satir = -1;
        QString html;
        for (int i = bolumSatiri + 1; i < o.m->rowCount() && o.tur(i) == u"metin"_s; ++i) {
            html += o.rol(i, DefterModeli::HtmlRolu).toString();
            if (o.rol(i, DefterModeli::HtmlRolu).toString().contains(u"dipnot:%1\""_s.arg(isaretBasi)))
                satir = i;
        }
        QVERIFY2(html.contains(u"güneş"_s) && html.contains(u"ışık"_s), "tablonun hücreleri Defter'de yok");
        QVERIFY2(satir >= 0, "hücredeki dipnot işareti hap değil");
        const QVariantMap d = o.m->dipnot(satir, isaretBasi);
        QVERIFY2(!d.value(u"metin"_s).toString().isEmpty(), "hücredeki işaretin notu açılmadı");
    }

    // İstemci dalgası m6 (A2 I1'in not kartı yarısı): eklenen kitapta tablo hücrelerini kapsayan notun sözü Defter'de
    // (ve not balonunda) bitişik değil, kopyanın ve Android not kartının kuralıyla: aynı satırın hücreleri " | ".
    void eklenen_kitapta_not_sozu_hucreleri_ayirir()
    {
        const QString kimlik = u"u-e3a00a1b3009423802bf8cd3c5057077"_s;
        const auto k = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku(),
                                                        qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim"_s);
        const Bolum b = k->bolum(*k->kitap(kimlik), 2);
        const int bas = int(b.metin.indexOf(u"güneş"_s)), son = int(b.metin.indexOf(u"12ısı"_s)) + 2;
        QVERIFY(bas >= 0 && son > bas);
        Ortam o;
        QVERIFY(o.baslat());
        const Isaret n = yeniNot(b, kimlik, bas, son, 0, int(b.sayfalar.size()), u"tablodaki not"_s, simdi());
        QCOMPARE(n.secili, u"güneşışık12"_s);
        IsaretPlani p;
        p.eklenen << n;
        o.isaret->planUygula(p);
        QVERIFY(o.yerlesti());
        QVERIFY(o.modelKur(kimlik, k));
        QTRY_VERIFY(o.m->notaKay(n.anahtar) >= 0);
        QCOMPARE(o.rol(o.m->notaKay(n.anahtar), DefterModeli::SozRolu).toString(), u"güneş | ışık | 12"_s);
        // k5 dalga denetimi Minor 4: erişim adındaki söz ayraçsız okunur (", ").
        QCOMPARE(o.rol(o.m->notaKay(n.anahtar), DefterModeli::SozErisimRolu).toString(), u"güneş, ışık, 12"_s);
        // k5 dalga denetimi Minor 3: kayıtlı ofset kaymış (paket yenilendi) ama çapa notu buluyor. Defter sözü Notlar
        // kartıyla aynı çözülmüş aralığa bakar (CapaCozucu): ikisi de " | " gösterir.
        Isaret kaymis = yeniNot(b, kimlik, bas, son, 0, int(b.sayfalar.size()), u"kaymış not"_s, simdi());
        kaymis.bas += 7;
        kaymis.son += 7;
        IsaretPlani p2;
        p2.eklenen << kaymis;
        o.isaret->planUygula(p2);
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(o.m->notaKay(kaymis.anahtar) >= 0);
        QCOMPARE(o.rol(o.m->notaKay(kaymis.anahtar), DefterModeli::SozRolu).toString(), u"güneş | ışık | 12"_s);
        // k5 dalga 2 denetimi Minor 2: çözülen aralık kayıtlı sözden yalnız boşlukla ayrılıyor (satır sonu/boşluk
        // değişmiş). Notlar kartının kuralı (secimOrtusur: boşluklar yok sayılır) Defter'de de geçerli: bitişik değil " | ".
        Isaret bosluklu = yeniNot(b, kimlik, bas, son, 0, int(b.sayfalar.size()), u"boşluklu not"_s, simdi());
        bosluklu.bas += 7;
        bosluklu.son += 7;
        bosluklu.secili = u"güneş\nışık 12"_s;
        IsaretPlani p3;
        p3.eklenen << bosluklu;
        o.isaret->planUygula(p3);
        QVERIFY(o.yerlesti());
        QTRY_VERIFY(o.m->notaKay(bosluklu.anahtar) >= 0);
        QCOMPARE(o.rol(o.m->notaKay(bosluklu.anahtar), DefterModeli::SozRolu).toString(), u"güneş | ışık | 12"_s);
    }

    void test_buyuk_kitapta_takilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KitapBilgisi enBuyuk;
        int enCok = 0;
        for (const KitapBilgisi& k : kulliyat()->kitaplar()) {
            int n = 0;
            for (int i = 0; i < kulliyat()->bolumler(k).size(); ++i)
                for (const Sayfa& s : kulliyat()->bolum(k, i).sayfalar)
                    n += int(s.bloklar.size() + s.dipnotlar.size());
            if (n > enCok) {
                enCok = n;
                enBuyuk = k;
            }
        }
        QSet<int> hepsi;
        for (int i = 0; i < kulliyat()->bolumler(enBuyuk).size(); ++i)
            hepsi.insert(i);
        anytype::defter_kaydi::sayfadakileriYaz(*o.depo, enBuyuk.kimlik, hepsi);
        o.m = std::make_unique<DefterModeli>(o.veri, o.isaret, nullptr, kulliyat());
        // GUI'nin en uzun takılması: 5 ms'lik saatin gecikmesi.
        qint64 enUzun = 0;
        QElapsedTimer son, toplam;
        QTimer saat;
        connect(&saat, &QTimer::timeout, this, [&] { enUzun = std::max(enUzun, son.restart()); });
        son.start();
        toplam.start();
        saat.start(5);
        o.m->kitapAyarla(enBuyuk.kimlik);
        QTRY_VERIFY_WITH_TIMEOUT(o.m->hazir(), 60000);
        qInfo().noquote() << enBuyuk.baslik << enCok << "blok," << o.m->rowCount() << "satır; hazır:" << toplam.elapsed()
                          << "ms; GUI'nin en uzun takılması:" << enUzun << "ms";
        QVERIFY2(enUzun < 250, qPrintable(QString::number(enUzun)));
        QVERIFY(o.m->rowCount() > 20);
        toplam.restart();
        o.m->acKapa(0);
        const qint64 ac = toplam.elapsed();
        QString h = o.rol(1, DefterModeli::HtmlRolu).toString();
        qInfo().noquote() << "bölüm açma:" << ac << "ms, ilk parça:" << toplam.elapsed() - ac << "ms," << o.m->rowCount() << "satır";
        QVERIFY(!h.isEmpty());
        QVERIFY(toplam.elapsed() < 250);
    }
};

QTEST_MAIN(TstDefterModeli)
#include "tst_defter_modeli.moc"
