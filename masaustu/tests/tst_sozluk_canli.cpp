// Canlı sözlük sunucusu (SozlukIstemci::varsayilanAdres: KELAM_SOZLUK_SUNUCU ya da içe aktarılmış bağlantı dosyası).
// Yalnız KELAM_SOZLUK_CANLI=1 ile koşar; CTest etiketi `canli` (CI `-LE "yavas|canli"` ile dışarıda bırakır). Kimlik
// ya da sır kullanılmaz.

#include <QFile>
#include <QSettings>
#include <QtTest>

#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/SozlukIstemci.h"
#include "cekirdek/sozluk/SozlukJson.h"

#include <memory>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

struct Cevap {
    bool geldi = false;
    CevapTuru tur = CevapTuru::Ulasilamadi;
    QByteArray govde;
};

template <typename F>
Cevap bekle(F&& cagri)
{
    auto c = std::make_shared<Cevap>();
    cagri([c](CevapTuru t, QByteArray g) {
        c->geldi = true;
        c->tur = t;
        c->govde = std::move(g);
    });
    (void)QTest::qWaitFor([c] { return c->geldi; }, 30000);
    return *c;
}

} // namespace

class TestSozlukCanli : public QObject {
    Q_OBJECT

private slots:
    // Ayar dosyası sınama yalıtımında geçicidir (yardimci/SinamaYalitimi.cpp); kullanıcının bağlantısı onun kopyasından
    // okunur, aslına yazılmaz.
    void initTestCase()
    {
        if (qgetenv("KELAM_SOZLUK_CANLI") != "1")
            return;
        const QString asil = QSettings(QSettings::IniFormat, QSettings::UserScope, u"kelam-okur"_s, u"kelam-okur"_s)
                                 .fileName();
        const QString kopya = qEnvironmentVariable("KELAM_AYAR_DOSYASI");
        QVERIFY(!kopya.isEmpty() && kopya != asil);
        if (QFile::exists(asil) && !QFile::exists(kopya))
            QVERIFY(QFile::copy(asil, kopya));
    }

    void init()
    {
        if (qgetenv("KELAM_SOZLUK_CANLI") != "1")
            QSKIP("Canlı sözlük sınaması: KELAM_SOZLUK_CANLI=1 ile koşar.");
    }

    void saglik_dogru()
    {
        SozlukIstemci istemci(&SozlukIstemci::varsayilanAdres);
        auto sonuc = std::make_shared<std::optional<bool>>();
        istemci.saglik([sonuc](bool b) { *sonuc = b; });
        QVERIFY(QTest::qWaitFor([sonuc] { return sonuc->has_value(); }, 30000));
        QVERIFY(**sonuc);
    }

    void ihlas_bakisi()
    {
        SozlukIstemci istemci(&SozlukIstemci::varsayilanAdres);
        const QString baglam = u"Amellerinde ihlâs ile çalışmak gerektir."_s;
        const Cevap c = bekle([&](auto g) { istemci.bak(bakIstegi(baglam, 12, u"ihlâs"_s), g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Tamam);
        const BakSonucu s = sozluk_json::bak(c.govde);
        QVERIFY(s.tdv);
        QCOMPARE(s.tdv->id, u"ihlas"_s);
        QCOMPARE(s.tdv->tur, TdvTur::Dogrudan);
        QVERIFY(s.kubbealti);
        QCOMPARE(s.kubbealti->id, u"694355"_s);
    }

    void tdv_ihlas_maddesi()
    {
        SozlukIstemci istemci(&SozlukIstemci::varsayilanAdres);
        const Cevap c = bekle([&](auto g) { istemci.tdvMadde(u"ihlas"_s, g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Tamam);
        const TdvMadde m = sozluk_json::tdvMadde(c.govde);
        QCOMPARE(m.baslik, u"İHLÂS"_s);
        QVERIFY(!m.bolumler.isEmpty());
    }

    void kubbealti_694355()
    {
        SozlukIstemci istemci(&SozlukIstemci::varsayilanAdres);
        const Cevap c = bekle([&](auto g) { istemci.kubbealtiMadde(u"694355"_s, g); });
        QVERIFY(c.geldi);
        QCOMPARE(c.tur, CevapTuru::Tamam);
        const KubbealtiMadde m = sozluk_json::kubbealtiMadde(c.govde);
        QVERIFY2(m.anlamlar.size() >= 3, qPrintable(QString::number(m.anlamlar.size())));
    }
};

QTEST_MAIN(TestSozlukCanli)
#include "tst_sozluk_canli.moc"
