#pragma once

// Bağlan akışı ve uygulamanın kapısı (GUI iş parçacığı). Kayıt, sırlar ve depo VeriVekili üzerinden veri iş
// parçacığında yapılır; burada yalnız adım durumu ve metinler tutulur.
//
// Adımlar: 0 veri paylaşım onayı → 1 kod → 2 bağlanıyor → 3 bağlandı (hesap · cihaz, parmak izi) → 4 eşitleme
// onayı → tamamlandi (kapı "uygulama"). Paylaşım onayı her yeni bağlanmada sorulur; 401 ve Çıkış'ta (aynı oturumda
// verilmiş onay bilindiği için) kod adımına dönülür.
//
// Kapı (`kapi`): "" henüz belli değil (veri iş parçacığı hesabı okuyor), "baglan" Bağlan ekranı, "uygulama"
// kütüphane. Veri iş parçacığı hiç başlatılmamışsa (sınamalar) kapı yoktur: "uygulama". Main.qml kapıyı izler.
// Eşitleme onayı: kabul → onayVer + ilk döngü; red → onayiReddet (yalnız yerel; onayiGeriAl DEĞİL).

#include "cekirdek/hesap/HesapDeposu.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>

namespace kelam {

class VeriVekili;

class BaglanDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int adim READ adim NOTIFY degisti)
    Q_PROPERTY(QString hata READ hata NOTIFY degisti)
    Q_PROPERTY(QString bilgi READ bilgi NOTIFY degisti)
    Q_PROPERTY(QString hesapSatiri READ hesapSatiri NOTIFY degisti)
    Q_PROPERTY(QString parmakIzi READ parmakIzi NOTIFY degisti)
    // Kod başka hesabındı ve değişim notları silecek: sorunun metni (yanıtlanınca boşalır). Bu sırada adım Baglaniyor'dur
    // ve hiçbir şey yazılmamıştır.
    Q_PROPERTY(QString hesapDegisimiMetni READ hesapDegisimiMetni NOTIFY degisti)
    Q_PROPERTY(QString kapi READ kapi NOTIFY kapiDegisti)
    // Güncel onay metninden önce bağlanmış kurulum: kapı "uygulama", hesap bağlı ve Ayarlar.hesapOnaySurumu <
    // HesapOnayiMetinleri::SURUM. HesapOnayPenceresi bir kez gösterir (canlı paylaşımı sorar). Takip raporu yanıtı
    // bekler (OrmanRaporcu::onayAyarla); plan sorgusu beklemez.
    Q_PROPERTY(bool hesapBildirimiBekliyor READ hesapBildirimiBekliyor NOTIFY hesapBildirimiDegisti)
    // Ekranın birebir metinleri (OnayMetinleri.h; QML'de yinelenmez).
    Q_PROPERTY(QVariantMap metinler READ metinler CONSTANT)

public:
    enum Adim { PaylasimOnayi = 0, Kod = 1, Baglaniyor = 2, Baglandi = 3, EsitlemeOnayi = 4 };
    Q_ENUM(Adim)

    explicit BaglanDenetleyici(QObject* ebeveyn = nullptr);

    int adim() const { return adim_; }
    QString hata() const { return hata_; }
    QString bilgi() const { return bilgi_; }
    QString hesapSatiri() const { return hesapSatiri_; }
    QString parmakIzi() const { return parmakIzi_; }
    QString hesapDegisimiMetni() const { return hesapDegisimiMetni_; }
    QString kapi() const { return kapi_; }
    static QVariantMap metinler();
    bool hesapBildirimiBekliyor() const;

    // Kayıt sunucusu: sunucuAyarla verilmediyse (sınamalar verir) her bağlanmada varsayilanSunucu() (KELAM_SUNUCU,
    // bağlantı dosyası ya da boş): denetleyici kurulduktan sonra içe aktarılan dosya da görülür. Boşsa baglan ağa
    // çıkmaz, hata BaglanMetinleri::BAGLANTI_DOSYASI_YOK olur (içe aktarılınca, VeriVekili::baglantiDegisti, kalkar).
    void sunucuAyarla(const QUrl& sunucu) { sunucu_ = sunucu; }
    QUrl sunucu() const;
    // Sınamalar: "şimdi" (paylaşım onayının zamanı).
    void saatAyarla(std::function<qint64()> saat) { saat_ = std::move(saat); }

    Q_INVOKABLE void paylasimiKabulEt();
    Q_INVOKABLE void paylasimiReddet();   // "Vazgeç": ekranda kalınır
    Q_INVOKABLE void baglan(const QString& kod);
    // Hesap değişimi sorusu: true → eski hesabın kayıtları saklanıp bağlanılır; false → hiçbir şey değişmez, kod adımına dönülür
    // (kod harcanmıştır). Soru yokken yok sayılır.
    Q_INVOKABLE void hesapDegisiminiYanitla(bool degistir);
    Q_INVOKABLE void devam();
    Q_INVOKABLE void esitlemeOnayi(bool kabul);
    Q_INVOKABLE void cikisYap();
    // Hesap bildirimi yanıtlandı: önce not paylaşımı bildirimdeki anahtarın hâliyle yazılır (güncelleyen kurulumda
    // kapalı başlar; final inceleme I2), sonra sürüm; bildirim bir daha gösterilmez. "Aç" (canliPaylasimiAc) canlı
    // paylaşımı açar; "Şimdi değil" ve kapatmak (false) ona dokunmaz. Bekleyen bildirim yokken hiçbir şey yapmaz.
    Q_INVOKABLE void hesapBildirimiYanitla(bool canliPaylasimiAc, bool notlariPaylas);
    // Ekranın kod alanı için (QML): girdi temizlenince 8 hane mi.
    Q_INVOKABLE bool kodGecerli(const QString& kod) const;

signals:
    void degisti();
    void kapiDegisti();
    void hesapBildirimiDegisti();
    void tamamlandi();

private:
    void hesapDegisti();
    void kayitBitti(const KayitSonucu& sonuc);
    void kapiAyarla(const QString& kapi);
    void durumAyarla(int adim, const QString& hata = {}, const QString& bilgi = {});
    // Bağlı değilken açılan ekranın adımı (onay zamanı biliniyorsa kod, değilse paylaşım onayı) ve bilgi.
    void baglanEkraninaDon(const QString& bilgi);

    QPointer<VeriVekili> vekil_;
    QUrl sunucu_;
    std::function<qint64()> saat_;
    int adim_ = PaylasimOnayi;
    QString hata_, bilgi_, hesapSatiri_, parmakIzi_, kapi_, hesapDegisimiMetni_;
    qint64 onayZamani_ = 0;
};

} // namespace kelam
