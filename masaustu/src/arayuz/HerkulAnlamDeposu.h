#pragma once

// Herkul anlam dizininin sahibi (Karar C5; Android HerkulAnlamDeposu, Karar 3 eşi). AnytypeServisi'nin üyesidir:
// kelime_sayfasi işleyicisi al() boşken işi isiErtele(5'000) ile erteler.
//
// al(): dizin hazırsa onu döner; değilse nullptr döner ve (sürmüyorsa) kurmayı tek iş parçacıklı kendi
// QThreadPool'unda başlatır: önce önbellek dosyasından yükler (parmak izi kulliyatParmakIzi + "|" + biçim), yoksa
// kurar ve kaydeder. Servis iş parçacığı kurma sırasında hiç beklemez (nabız, oturum tiki, 10 sn kapanış sürer).
// Kurma başarısızsa (külliyat okunamadı) ya da dizin eksikse (bir bölüm okunamadı; HerkulAnlamlari::eksik) dizin
// verilmez ve kaydedilmez: al() boş kalır, bekleme dolunca (5 sn, her başarısızlıkta iki katı, tavan 5 dk) sonraki al()
// yeniden dener. Kurma düşük öncelikli iş parçacığındadır. Dizin bir kez hazır olunca değişmez (külliyat
// süreç içinde değişmez; parmak izi sonraki açılışta bakılır).
// durdur(): kapanışta; süren kurma bölüm arasında bırakılır (en çok 1 sn beklenir), yarım dizin kaydedilmez, sonra
// al() yeni kurma başlatmaz. Yıkıcı da durdurur ve havuzun bitmesini bekler.
//
// al() ve durdur() her iş parçacığından çağrılabilir (servis iş parçacığında çağrılır).

#include <QElapsedTimer>
#include <QMutex>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <memory>

namespace kelam {

class HerkulAnlamlari;
class Kulliyat;

// Önbellek dosyasının adı (AramaDizini'ninkiyle aynı dizinde: Kaynaklar::onbellekDizini()).
inline const QString HERKUL_ANLAM_DOSYASI = QStringLiteral("herkul-anlamlari-v1.bin");

class HerkulAnlamDeposu {
public:
    using KulliyatFabrikasi = std::function<std::shared_ptr<const Kulliyat>()>;

    // kulliyat: kurma iş parçacığında çağrılır (okuyucunun önbelleğiyle çekişmesin diye kendi örneği önerilir).
    // onbellekDosyasi boşsa önbellek kullanılmaz.
    HerkulAnlamDeposu(KulliyatFabrikasi kulliyat, QString onbellekDosyasi);
    ~HerkulAnlamDeposu();
    HerkulAnlamDeposu(const HerkulAnlamDeposu&) = delete;
    HerkulAnlamDeposu& operator=(const HerkulAnlamDeposu&) = delete;

    std::shared_ptr<const HerkulAnlamlari> al();
    void durdur();
    // Hazır dizinin parmak izi (kulliyatParmakIzi + "|" + biçim; Görev 8 kelime görüntüsü, A2-12); hazır değilse boş.
    QByteArray parmakIzi() const;

    // yalnız sınamalar
    int sinamaIsSayisi() const { return isSayisi_.load(); }        // başlatılan arka plan işi
    int sinamaKurmaSayisi() const { return kurmaSayisi_.load(); }  // önbellek tutmayıp kurulan
    bool sinamaOnbellektenYuklendi() const { return onbellekten_.load(); }
    bool sinamaCalisiyor() const;
    // Başarısız/eksik kurmadan sonra yeniden deneme beklemesi (varsayılan 5 sn, her başarısızlıkta iki katı, tavan 5 dk).
    void sinamaYenidenDeneme(int ilkMs, int tavanMs);

private:
    void calis();   // havuz iş parçacığında

    KulliyatFabrikasi kulliyat_;
    QString dosya_;
    mutable QMutex kilit_;
    std::shared_ptr<const HerkulAnlamlari> hazir_;   // kilit_ ile
    QByteArray iz_;                                  // kilit_ ile; hazir_'ın parmak izi
    bool calisiyor_ = false;                         // kilit_ ile
    QElapsedTimer saat_;
    qint64 sonrakiDenemeMs_ = 0;                     // kilit_ ile; saat_ göre
    int beklemeMs_ = 5'000, tavanBeklemeMs_ = 5 * 60'000;   // kilit_ ile
    std::atomic_bool dur_{false};
    std::atomic<int> isSayisi_{0}, kurmaSayisi_{0};
    std::atomic_bool onbellekten_{false};
    QThreadPool havuz_;   // en son üye: ilk yok edilir (iş bitene dek bekler)
};

} // namespace kelam
