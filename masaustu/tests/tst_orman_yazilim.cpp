#include <QtTest>

#include <QQuickWindow>
#include <QSGRendererInterface>

#include <memory>

#include "arayuz/orman/OrmanOgesi.h"
#include "yardimci/OrmanFiksturu.h"

using namespace kelam;
using namespace kelam::orman;
using namespace Qt::StringLiterals;

// QRhi'siz sahne grafiği: Qt Quick yazılım arka ucuna düşünce (GL'siz makine; bu sınama xvfb'siz offscreen'de ve
// QT_QUICK_BACKEND=software ile koşar) OrmanCizimi çizilebilir değildir ve bunu bildirir; arayüz yedeğini gösterir.
class TstOrmanYazilim : public QObject {
    Q_OBJECT

private slots:
    // Final inceleme I3: QRhi özel API'dir (Qt yalnız derlendiği sürümle çalışmasını güvenceler). Çalışan Qt'nin
    // ana.ara sürümü derlenenden farklıysa (Arch/CachyOS'ta qt6-base yükseltildi, Okur yeniden derlenmedi) orman
    // çizilmez: "orman çizilemiyor" kartı gösterilir, çizici hiç kurulmaz. Yama sürümü farkı önemsizdir.
    void qt_ara_surumu_data()
    {
        QTest::addColumn<QString>("calisan");
        QTest::addColumn<bool>("uyumlu");
        QTest::newRow("aynı") << u"6.8.2"_s << true;
        QTest::newRow("yalnız yama farklı") << u"6.8.0"_s << true;
        QTest::newRow("ara sürüm yeni") << u"6.9.0"_s << false;
        QTest::newRow("ara sürüm eski") << u"6.7.3"_s << false;
        QTest::newRow("ara sürüm iki basamak") << u"6.18.1"_s << false;
        QTest::newRow("ana sürüm farklı") << u"7.8.0"_s << false;
        QTest::newRow("yamasız") << u"6.8"_s << true;
        QTest::newRow("bozuk") << u"altı"_s << false;
        QTest::newRow("boş") << QString() << false;
    }
    void qt_ara_surumu()
    {
        QFETCH(QString, calisan);
        QFETCH(bool, uyumlu);
        QCOMPARE(OrmanOgesi::qtSurumuUyumlu(calisan, 6, 8), uyumlu);
    }
    void qt_ara_surumu_bu_surecte_uyumlu()
    {
        // Sınama, derlendiği Qt ile koşar: varsayılan karşılaştırma (qVersion ↔ QT_VERSION) uyumludur.
        QVERIFY(OrmanOgesi::qtSurumuUyumlu(QString::fromLatin1(qVersion())));
    }

    void gercek_arka_uc()
    {
        // İstenen API (QQuickWindow::graphicsApi) arka uca düşüşü görmez: öğe yine de pencerenin asıl arka ucuna uyar.
        const bool istenenRhi = QSGRendererInterface::isApiRhiBased(QQuickWindow::graphicsApi());
        const bool yazilimZorla = qEnvironmentVariable("QT_QUICK_BACKEND") == u"software"_s;

        QQuickWindow pencere;
        pencere.resize(320, 200);
        auto* oge = new OrmanOgesi;
        oge->setSize(QSizeF(320, 200));
        const auto s = sahneOku(fiksturOku(u"sahne-ada-doluyor.json.qz"_s).object()[u"island"_s].toObject());
        oge->setSahne(QVariant::fromValue(OrmanSahnesiKutusu{std::make_shared<const OrmanSahnesi>(s)}));
        QCOMPARE(oge->cizilebilir(), istenenRhi);
        QSignalSpy bildirim(oge, &OrmanOgesi::cizilebilirDegisti);

        oge->setParentItem(pencere.contentItem());
        pencere.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pencere));
        (void) pencere.grabWindow();   // bir kare: sahne grafiği kurulu, varsa çizici oluştu
        QCoreApplication::processEvents();

        const auto api = pencere.rendererInterface()->graphicsApi();
        const bool asilRhi = QSGRendererInterface::isApiRhiBased(api);
        qInfo().noquote() << u"istenen API RHI'li: %1, pencerenin API'si: %2"_s.arg(istenenRhi).arg(int(api));
        if (yazilimZorla)
            QCOMPARE(api, QSGRendererInterface::Software);
        QCOMPARE(oge->cizilebilir(), asilRhi);
        QCOMPARE(bildirim.count(), istenenRhi != asilRhi ? 1 : 0);
        if (yazilimZorla)
            QVERIFY(!oge->cizilebilir());
    }
};

QTEST_MAIN(TstOrmanYazilim)
#include "tst_orman_yazilim.moc"
