#pragma once

// "Okuma sürelerimi paylaş" ve "Hata özetlerini gönder"in arayüz yanı (kayıt tasarımı §5): izin penceresi (KayitOnayPenceresi) ve
// Ayarlar › Eşitleme'deki iki anahtar. Seçimi KayitIzinleri saklar (Ayarlar); burada bağlı hesabın ve sunucusunun durumuyla
// birleşir. bagla(): anahtar değişince ölçüm durur ya da başlar, sunucudaki kopyanın silinmesi istenir ve rapor gider.

#include "cekirdek/hesap/KayitIzinleri.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <qqmlintegration.h>

#include <memory>

class QJSEngine;
class QQmlEngine;

namespace kelam {

class KayitGonderici;
class OrmanRaporcu;
class SureIzleyici;
class VeriVekili;

class KayitPaylasimi : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // İzin penceresi gösterilecek hesap; sorulmayacaksa boş. Bağlı, eşitlemesi açık (kayıtlar yalnız o zaman gider), sunucusu
    // kayıtlardan en az birini alıyor ve pencereyi yanıtlamamış.
    Q_PROPERTY(QString soran READ soran NOTIFY degisti)
    // Ayarlar'da görünen anahtarlar: sunucunun aldığı ya da açık kalmış olanlar.
    Q_PROPERTY(bool sureGorunur READ sureGorunur NOTIFY degisti)
    Q_PROPERTY(bool hataGorunur READ hataGorunur NOTIFY degisti)
    Q_PROPERTY(bool sureAcik READ sureAcik NOTIFY degisti)
    Q_PROPERTY(bool hataAcik READ hataAcik NOTIFY degisti)
    // Okurun son seçimi diske yazılamadı: yazılana dek anahtarın altında metinler.kaydedilemedi durur.
    Q_PROPERTY(bool sureKaydedilemedi READ sureKaydedilemedi NOTIFY degisti)
    Q_PROPERTY(bool hataKaydedilemedi READ hataKaydedilemedi NOTIFY degisti)
    Q_PROPERTY(QString hesap READ hesap NOTIFY degisti)
    // KayitOnayiMetinleri: baslik, giris, sure, sureMetni, hata, hataMetni, sonra, tamam, kapatinca, sil, sureSilSorusu,
    // hataSilSorusu, silOnayi, vazgec, silinecek; bir de kaydedilemedi.
    Q_PROPERTY(QVariantMap metinler READ metinler CONSTANT)

public:
    // Silinemeyen sunucu kopyası ve diske yazılamayan seçim bu aralıkla yeniden denenir.
    static constexpr int SILME_ARALIGI_MS = 5 * 60 * 1000;

    explicit KayitPaylasimi(std::shared_ptr<KayitIzinleri> izinler, QObject* ebeveyn = nullptr);
    ~KayitPaylasimi() override;
    static KayitPaylasimi* ornek();   // Ayarlar::ornek()'in izinleri, VeriVekili::ornek()'in hesabı
    static KayitPaylasimi* create(QQmlEngine*, QJSEngine*);

    // Bağlı hesap (bağlı değilse boş), sunucusunun aldığı kayıtlar ve eşitleme anahtarı.
    // Uygulamada izle() verir; QML'den yalnız sınamalar çağırır.
    Q_INVOKABLE void durumAyarla(const QString& hesap, const QStringList& yetenek, bool esitlemeAcik);
    void izle(VeriVekili* vekil);

    QString hesap() const { return hesap_; }
    QString soran() const;
    bool sureGorunur() const { return gorunur(KayitTuru::Sure); }
    bool hataGorunur() const { return gorunur(KayitTuru::Hata); }
    bool sureAcik() const { return izinler_->acik(hesap_, KayitTuru::Sure); }
    bool hataAcik() const { return izinler_->acik(hesap_, KayitTuru::Hata); }
    bool sureKaydedilemedi() const { return izinler_->kaydedilemedi(hesap_, KayitTuru::Sure); }
    bool hataKaydedilemedi() const { return izinler_->kaydedilemedi(hesap_, KayitTuru::Hata); }
    QVariantMap metinler() const;

    // Pencerenin yanıtı ("Tamam") ve yanıtlanmadan kapanışı; hesap pencerenin açıldığı hesaptır.
    Q_INVOKABLE void yanitla(const QString& hesap, bool sure, bool hata);
    Q_INVOKABLE void kapatildi(const QString& hesap);
    Q_INVOKABLE void surePaylas(bool acik) { paylas(KayitTuru::Sure, acik); }
    Q_INVOKABLE void hataPaylas(bool acik) { paylas(KayitTuru::Hata, acik); }
    // Kapalı anahtarın altındaki "Sunucudaki kayıtlarımı sil": hesabın bütün cihazlarından gidenler.
    Q_INVOKABLE void sureleriSil() { sil(KayitTuru::Sure); }
    Q_INVOKABLE void hatalariSil() { sil(KayitTuru::Hata); }

    // Uygulamadaki zincir (main.cpp). Hepsi bu nesneden uzun yaşar.
    void bagla(SureIzleyici* sure, OrmanRaporcu* raporcu, VeriVekili* vekil, KayitGonderici* gonderici);

signals:
    void degisti();
    void izinDegisti();   // okur bir anahtarı değiştirdi
    void silmeIstendi();

private:
    bool gorunur(KayitTuru tur) const { return yetenek_.contains(kayitYetenegi(tur)) || izinler_->acik(hesap_, tur); }
    void paylas(KayitTuru tur, bool acik);
    void sil(KayitTuru tur);

    const std::shared_ptr<KayitIzinleri> izinler_;
    QString hesap_;
    QStringList yetenek_;
    bool esitlemeAcik_ = false;
    QTimer silme_{this};
};

} // namespace kelam
