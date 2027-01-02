#include "arayuz/AnytypeVekili.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/TekrarDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "yardimci/SozlukTohumu.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtQuickTest>

#include <memory>

// Kelimeler ekranı QML sınaması (qml/tst_kelimeler.qml): gerçek VeriVekili ("kelam-veri", geçici dizin) ve
// SozlukVekili ("kelam-sozluk"; sözlük sunucusu KELAM_SOZLUK_SUNUCU'daki kapalı kapı: büyük pencere "Sunucuya
// ulaşılamadı"). Kurulum qml_test_main.cpp'deki gibi. QML'e KelamSinama.Sinama tekili verilir: tohumla(ad) iş
// parçacıklarını durdurur, yeni bir dizinde depoyu tohumlar ("sinama": tst_kelimeler'in 5 sözcüğü, "ilgili": yalnız ilgili TDV
// maddeli tek sözcük, "deyim": madde içi deyimle bakılmış tek sözcük, "tuval":
// tuvaldeki 6 TDV satırı, "zararli": metinleri zengin metin etiketli tek sözcük, "bos") ve yeniden başlatır.

class KelimelerSinamasi : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE bool tohumla(const QString& ad)
    {
        kelam::SozlukVekili* sozluk = kelam::SozlukVekili::ornek();
        kelam::VeriVekili* veri = kelam::VeriVekili::ornek();
        sozluk->durdur();
        veri->durdur();
        const QList<kelam::sinama::TohumSozcuk> t = ad == QLatin1String("sinama") ? kelam::sinama::kelimelerTohumu()
                                                   : ad == QLatin1String("tuval")   ? kelam::sinama::tuvalTohumu()
                                                   : ad == QLatin1String("zararli") ? kelam::sinama::zararliTohum()
                                                   : ad == QLatin1String("ilgili")  ? ilgiliTohum()
                                                   : ad == QLatin1String("deyim")   ? QList{kelam::sinama::deyimTohumu()}
                                                                                    : QList<kelam::sinama::TohumSozcuk>{};
        dizin_ = std::make_unique<QTemporaryDir>();
        if (!kelam::sinama::tohumla(dizin_->filePath(QStringLiteral("kelam.sqlite")), t))
            return false;
        veri->baslat(dizin_->path());
        const QDeadlineTimer son(10000);
        while (!(veri->hazir() && sozluk->ozet().sozcukler.size() == t.size()) && !son.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        sozluk->baslat(dizin_->path());
        return veri->hazir() && sozluk->ozet().sozcukler.size() == t.size();
    }

    // Tek cihazda açık sınaması: oturum durumunu motorsuz sürer ("serbest", "kaydetmiyor", ...).
    Q_INVOKABLE void oturumSur(const QString& durum, const QString& ad)
    {
        kelam::AnytypeVekili::ornek()->sinamaOturum(durum, ad);
    }
    // Kartların çift basış koruması: kapalıyken (her sınamanın başı) sınamanın art arda basışları tutulmaz.
    Q_INVOKABLE void ciftBasisKorumasi(bool acik)
    {
        std::function<qint64()> saat;
        if (!acik)
            saat = [n = qint64(0)]() mutable { return n += kelam::TekrarDenetleyici::CIFT_BASIS_MS; };
        kelam::TekrarDenetleyici::sinamaGecen(std::move(saat));
    }
    // Soğuk açılışın oturum kararını bekletir (AnytypeVekili::kararBekle): sinirMs'de gelmezse verilmiş sayılır.
    Q_INVOKABLE void kararBekle(int sinirMs) { kelam::AnytypeVekili::ornek()->kararBekle(sinirMs); }
    // Salt okunur kelime notları (Aşama 2 Görev 9, K30): servisin listesi gelmiş gibi.
    Q_INVOKABLE void saltOkunurSur(const QStringList& notlar)
    {
        kelam::AnytypeVekili::ornek()->sinamaKelimeSaltOkunur(notlar);
    }

    void durdur()
    {
        kelam::SozlukVekili::ornek()->durdur();
        kelam::VeriVekili::ornek()->durdur();
    }

private:
    static QList<kelam::sinama::TohumSozcuk> ilgiliTohum()
    {
        kelam::sinama::TohumSozcuk t = kelam::sinama::kelimelerTohumu().constLast();
        t.kubbealtiId.clear();
        return {t};
    }

    std::unique_ptr<QTemporaryDir> dizin_;
};

class Kurulum : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
        const QString ayar = qEnvironmentVariable("KELAM_AYAR_DOSYASI");
        if (!ayar.isEmpty())
            QFile::remove(ayar);
        if (!kelam::YaziTipleri::yukle())
            qFatal("Yazı tipleri yüklenemedi");
        sinama_ = new KelimelerSinamasi;
        qmlRegisterSingletonInstance("KelamSinama", 1, 0, "Sinama", sinama_);
    }
    void cleanupTestCase()
    {
        if (sinama_)
            sinama_->durdur();
    }

private:
    KelimelerSinamasi* sinama_ = nullptr;   // QML tekili; süreç sonuna dek yaşar
};

QUICK_TEST_MAIN_WITH_SETUP(kelamkelimeler, Kurulum)
#include "qml_kelimeler_main.moc"
