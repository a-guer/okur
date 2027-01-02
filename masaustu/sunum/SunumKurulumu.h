#pragma once

// İlk açılış (QML tekili SunumKurulumu): bağlantı dosyası ve sunum anahtarı var mı; anahtarın saklanması. Bağlantı
// dosyası Sunum'un kendi ayar dosyasına alınır (VeriVekili::baglantiIceAktar; Okur'unki okunmaz, değişmez). Sunum
// anahtarı yalnız sır deposunda durur (SunumOrtami::sirDeposu, ad "sunum-anahtari"): QML'e geri verilmez, günlüğe ya da
// ayar dosyasına yazılmaz. Bağlantı dosyası anahtarı da taşıyabilir (okur-sunum-baglanti.json: okur-baglanti.json +
// "sunum_anahtari"); o zaman ayrıca sorulmaz. Sır deposu çağrıları (anahtar zinciri saniyeler sürebilir) kendi iş
// parçacığındadır.

#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>

class QJSEngine;
class QQmlEngine;

namespace kelam {

class SirDeposu;

class SunumKurulumu : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Kayıt ve sözlük sunucusunun adresi biliniyor (bağlantı dosyası ya da KELAM_SUNUCU + KELAM_SOZLUK_SUNUCU).
    Q_PROPERTY(bool baglantiVar READ baglantiVar NOTIFY degisti)
    Q_PROPERTY(bool anahtarVar READ anahtarVar NOTIFY degisti)
    Q_PROPERTY(bool belli READ belli NOTIFY degisti)     // kayıtlı anahtar okundu (var ya da yok)
    Q_PROPERTY(bool hazir READ hazir NOTIFY degisti)     // ikisi de var: kitaplık açılır
    Q_PROPERTY(bool mesgul READ mesgul NOTIFY degisti)   // anahtar saklanıyor
    Q_PROPERTY(QString hata READ hata NOTIFY degisti)

public:
    using SirFabrikasi = std::function<std::unique_ptr<SirDeposu>()>;
    static inline const QString ANAHTAR_ADI = QStringLiteral("sunum-anahtari");

    static SunumKurulumu* ornek();
    static SunumKurulumu* create(QQmlEngine*, QJSEngine*);
    // Varsayılan kurucu yok (bilerek): QML tekili create() ile kurulsun.
    explicit SunumKurulumu(SirFabrikasi sirlar, QObject* ebeveyn = nullptr);
    ~SunumKurulumu() override;

    bool baglantiVar() const { return baglantiVar_; }
    bool anahtarVar() const { return anahtar_ == Anahtar::Var; }
    bool belli() const { return anahtar_ != Anahtar::Bilinmiyor; }
    bool hazir() const { return baglantiVar_ && anahtarVar(); }
    bool mesgul() const { return mesgul_; }
    QString hata() const { return hata_; }

    // Bağlantı dosyasını alır (VeriVekili::baglantiIceAktar; dönüşü aynı: "" ya da Türkçe hata, o zaman hiçbir şey
    // alınmaz). "sunum_anahtari" alanı geçerliyse anahtarKaydet gibi saklanır ve sonunda anahtarKaydedildi yayılır; alan
    // yoksa, geçersizse (`hata` söyler) ya da saklanamadıysa anahtarGerekli.
    Q_INVOKABLE QString baglantiIceAktar(const QUrl& dosya);
    // Kayıtlı anahtarı arar (açılışta; "Yeniden dene": reddedilen izin bir daha sorulur).
    Q_INVOKABLE void anahtariOku();
    // 32 baytlık anahtarın yazılışı: base64url (43 karakter, sonda '=' olabilir) ya da 64 onaltılık hane. Boşluk ve satır
    // sonları sayılmaz (kopyalarken girer). Yalnız biçim: sunucuya sorulmaz.
    Q_INVOKABLE static bool anahtarGecerli(const QString& metin);
    // Saklar; bitince anahtarKaydedildi ya da `hata`. Geçersiz metinde ve süren kayıtta bir şey yapmaz.
    Q_INVOKABLE void anahtarKaydet(const QString& metin);
    Q_INVOKABLE void hatayiSil();
    // Kayıtlı anahtarın kendisi, yalnız C++ için (SunumVerisi'nin bağlantısı): `alici` yaşıyorsa onun iş parçacığında
    // verilir. Anahtar yoksa ya da okunamadıysa çağrılmaz.
    void anahtariAl(QObject* alici, std::function<void(const QString&)> ver);

signals:
    void degisti();
    // yalnizOturum: anahtar zinciri yazdırmadı; anahtar program kapanınca unutulur.
    void anahtarKaydedildi(bool yalnizOturum);
    // Dosya alındı ama anahtar elde yok ya da yenisi alınamadı: anahtar adımı açılır.
    void anahtarGerekli();

private:
    enum class Anahtar { Bilinmiyor, Yok, Var };
    struct Depo;
    void baglantiyaBak();
    void sakla(const QString& anahtar);

    std::shared_ptr<Depo> depo_;
    QThreadPool havuz_;   // tek iş parçacığı: sır deposu çağrıları sıralı
    bool baglantiVar_ = false;
    bool mesgul_ = false;
    Anahtar anahtar_ = Anahtar::Bilinmiyor;
    QString hata_;
};

} // namespace kelam
