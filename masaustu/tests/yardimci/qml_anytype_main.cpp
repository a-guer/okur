#include "arayuz/AnytypeVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/dizgi/YaziTipleri.h"

#include <QFile>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQuickTest>

// Anytype kurulum kapısı ve ayarları QML sınamaları (qml/tst_anytype_kurulum.qml, qml/tst_anytype_ayarlari.qml): gerçek AnytypeVekili tekili, ama
// motorsuz ve iş parçacıksız; durumunu QML'e verilen KelamSinama.AnytypeSinama tekili sürer, QML'in çağrıları
// (girisYap, hesapOlustur, yenidenDene, cikis) servise gitmez, kayda geçer. Kurulum qml_test_main.cpp'deki gibi.

namespace {

class AnytypeSinamasi : public QObject {
    Q_OBJECT

public:
    AnytypeSinamasi()
    {
        kelam::AnytypeVekili::ornek()->sinamaKancasi([this](const QString& ad, const QString& arguman) {
            // Ayarlar her gösterildiğinde yoklar: kullanıcının çağrılarına karışmasın, ayrı sayılır.
            if (ad == QLatin1String("anytypeUygulamasiniYokla")) {
                ++uygulamaYoklamasi_;
                return;
            }
            cagrilar_.append(arguman.isEmpty() ? ad : ad + QLatin1Char(':') + arguman);
        });
        // Göstergenin kısa eşitleme süzgeci C++'ta sınanır (tst_anytype_servis); burada durum hemen gösterilir.
        kelam::AnytypeVekili::ornek()->sinamaGostergeHemen(true);
    }

    // durum: 0 Kurulmamış, 1 Başlatılıyor, 2 Hazır, 3 Eşitleniyor, 4 Hata
    Q_INVOKABLE void durumAyarla(int durum, bool kurulu, bool kuruluBelli, const QString& motorSurumu = {})
    {
        kelam::AnytypeVekili::ornek()->sinamaDurumu(static_cast<kelam::AnytypeVekili::Durum>(durum), kurulu,
                                                    kuruluBelli, motorSurumu);
    }
    // Servisten yeni ifade gelmesi gibi: onay bayrağı düşer, ifadeHazir yayılır.
    Q_INVOKABLE void acilamiyorAyarla(const QString& neden) { kelam::AnytypeVekili::ornek()->sinamaAcilamiyor(neden); }
    Q_INVOKABLE void ifadeGonder(const QString& ifade) { kelam::AnytypeVekili::ornek()->ifadeGeldi(ifade); }
    Q_INVOKABLE void onayAyarla(bool onaylandi) { kelam::AnytypeVekili::ornek()->ifadeOnayiAyarla(onaylandi); }
    // Ayar dosyasındaki (kalıcı) onay bayrağı; kayıt yoksa true.
    Q_INVOKABLE bool kayitliOnay() const
    {
        return kelam::ayarDosyasi()->value(QStringLiteral("anytype/ifadeOnaylandi"), true).toBool();
    }
    // Servisten hata gelmesi gibi (vekilin son hatası da olur).
    Q_INVOKABLE void hataGonder(const QString& metin) { kelam::AnytypeVekili::ornek()->sinamaHata(metin); }
    Q_INVOKABLE void aktarimAyarla(int biten, int toplam) { kelam::AnytypeVekili::ornek()->sinamaAktarim(biten, toplam); }
    Q_INVOKABLE void kelimeAktarimAyarla(int biten, int toplam)
    {
        kelam::AnytypeVekili::ornek()->sinamaKelimeAktarim(biten, toplam);
    }
    Q_INVOKABLE void beklemeAyarla(int durum) { kelam::AnytypeVekili::ornek()->sinamaAktarimBeklemesi(durum); }
    Q_INVOKABLE void alanAyarla(int sorun, bool ikiAlan) { kelam::AnytypeVekili::ornek()->sinamaAlan(sorun, ikiAlan); }
    Q_INVOKABLE void agAyarla(bool cevrimdisi) { kelam::AnytypeVekili::ornek()->sinamaAg(cevrimdisi); }
    Q_INVOKABLE void yuklenmemisAyarla(int n) { kelam::AnytypeVekili::ornek()->sinamaYuklenmemis(n); }
    Q_INVOKABLE void kelimeBeklemesiAyarla(bool b) { kelam::AnytypeVekili::ornek()->sinamaKelimeBeklemesi(b); }
    Q_INVOKABLE void bekleyenAyarla(int bekleyen, double sonEsitleme, int guncellemeBekleyen = 0)
    {
        kelam::AnytypeVekili::ornek()->sinamaBekleyen(bekleyen, qint64(sonEsitleme), guncellemeBekleyen);
    }
    Q_INVOKABLE void ifadeSaklamasiAyarla(bool kalici, bool yenidenGir)
    {
        kelam::AnytypeVekili::ornek()->sinamaIfadeSaklamasi(kalici, yenidenGir);
    }
    Q_INVOKABLE void kapiAyarla(int neden) { kelam::AnytypeVekili::ornek()->sinamaYazmaKapisi(neden); }
    Q_INVOKABLE void cikisBeklemesiAyarla(bool bekliyor, int kalan)
    {
        kelam::AnytypeVekili::ornek()->sinamaCikisBeklemesi(bekliyor, kalan);
    }
    Q_INVOKABLE void oturumAyarla(const QString& durum, const QString& baskaCihaz)
    {
        kelam::AnytypeVekili::ornek()->sinamaOturum(durum, baskaCihaz);
    }
    // Arapça yazı tipi seçeneği (Ayarlar › Anytype): uygulama "yok" | "hazir" | "cssKapali".
    Q_INVOKABLE void arapcaYaziTipiAyarla(bool acik, const QString& uygulama, const QString& hata)
    {
        kelam::AnytypeVekili::ornek()->sinamaArapcaYaziTipi(acik, uygulama, hata);
    }
    Q_INVOKABLE int uygulamaYoklamasi() const { return uygulamaYoklamasi_; }
    Q_INVOKABLE QStringList cagrilar() const { return cagrilar_; }
    Q_INVOKABLE void sifirla()
    {
        cagrilar_.clear();
        acilamiyorAyarla({});
        uygulamaYoklamasi_ = 0;
        arapcaYaziTipiAyarla(false, QStringLiteral("yok"), {});
        kelam::AnytypeVekili::ornek()->sinamaHata({});
        kelam::AnytypeVekili::ornek()->ifadeOnayiAyarla(true);
        aktarimAyarla(0, 0);
        kelimeAktarimAyarla(0, 0);
        beklemeAyarla(0);
        alanAyarla(0, false);
        agAyarla(false);
        yuklenmemisAyarla(0);
        kelimeBeklemesiAyarla(false);
        bekleyenAyarla(0, 0);
        kapiAyarla(0);
        cikisBeklemesiAyarla(false, -1);
        ifadeSaklamasiAyarla(true, false);
        kelam::AnytypeVekili::ornek()->sinamaOturum(QStringLiteral("serbest"), {});
        durumAyarla(0, false, false);
    }

private:
    QStringList cagrilar_;
    int uygulamaYoklamasi_ = 0;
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
        qmlRegisterSingletonInstance("KelamSinama", 1, 0, "AnytypeSinama", new AnytypeSinamasi);
    }
};

}  // namespace

QUICK_TEST_MAIN_WITH_SETUP(kelamanytype, Kurulum)
#include "qml_anytype_main.moc"
