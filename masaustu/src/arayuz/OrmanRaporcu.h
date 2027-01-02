#pragma once

// Takip'e rapor zamanlaması (masaüstü Orman Task 13; Android ForestSync'in masaüstü karşılığı). Yalnız istek üretir:
// raporla(RaporIstegi) sinyalini bagla VeriVekili::ormanRaporla'ya bağlar (rapor veri iş parçacığında kurulur, gün
// kaydı ondan hemen önce; GUI iş parçacığı beklemez). Tam rapor mu, yalnız durum mu, hiçbir şey mi kararı orada
// (OrmanRaporu raporTuru). Paylaşım ayarları (paylasimAyarla: not paylaşımı, canlı paylaşım) her isteğe yazılır;
// biri değişince hemen baglandi isteği gider (Android'de ayar değişince REASON_CONNECTED): not paylaşımı kapanınca
// sunucudaki kutu silinsin (orman hazır değilse istek bekler: kutu ilk raporla silinir), canlı paylaşım değişince
// Takip bunu hemen görsün.
//
// Hesap onayı (onayAyarla; Ayarlar.hesapOnaySurumu >= HesapOnayiMetinleri::SURUM): güncel değilken (sürüm 2
// bildiriminden önce bağlanmış kurulum, bildirim yanıtlanmadı) hiçbir istek çıkmaz — rapor (not kutusu), yalnız durum,
// kapanış; istekler aşağıdaki tek bekleyende birleşir ve bildirimin iki düğmesinden biri sürümü yazınca gider. Eski
// metin notların bu bilgisayardan sorumluya gitmeyeceğini söylüyordu. Gün kaydı (19:00 devri, kapanış) bundan
// bağımsızdır (yerel; eşitleme açıksa eşitlenir). ayarlariIzle ikisini de Ayarlar'dan besler (main.cpp).
//
// Canlı durum (Task 14, spec §6; liveData = canliVeri): okuyucunun şu anki okuması canliKaynak'tan sorulur (yalnız
// okunurken vardır). Canlı paylaşım açıkken liveData yalnız şunlarda eklenir: okuma durumu değişti (kitap açıldı /
// kapandı, okumaDegisti: duraklat / devam / boştan dönüş, DURUM_GECIKMESI_MS içindekiler tek istekte birleşir; boşta
// kalma 2 dakikalık tikte fark edilir) ya da kitap okunuyor. Kitap okunurken 2 dakikada bir yalnız durum gider (son liveData'dan 2 dakika sonra); okunmuyorsa ve durum
// değişmediyse hiç gitmez: masaüstü boşta açık dururken telefonun canlı okumasını silmez. Okuma bitince (kapandı,
// duraklatıldı, boşta, uygulama kapanıyor) bir kez reading:null. Canlı paylaşım açılınca okunan kitap yoksa liveData
// eklenmez (telefonun canlı okuması silinmesin). Canlı paylaşım kapalıyken liveData hiç eklenmez; yalnız kapatıldığı
// an bir kez {liveSharing:false, reading:null} gider (Takip'teki son okuma silinsin). Orman hazır
// değilken de canlı durum yalnız durum olarak hemen gider (rapor isteği bekletilse de).
//
// Nedenler: acilis (baslat), kitap_acildi / kitap_kapandi (okuyucu), zamanlayici (5 dakikada bir, hangi ekran açık
// olursa olsun), baglandi (Bağlan bitti), planlar_degisti (Takip'in atadığı planlar değişti), kapanis (uygulama
// kapanırken; VeriVekili::kapanisBasladi). Orman hazır değilken (eşitleme kapalı ya da ilk tam çekme sürüyor) istek
// bekletilir: tek bekleyen tutulur (baglandi / planlar_degisti diğerlerinin yerine geçer, tersi olmaz) ve hazır olunca
// gönderilir. Hazır değilken zamanlayıcı ve kapanış isteği bekletilmez.
//
// 19:00 devri: devirden DEVIR_PAYI_MS önce gunKaydi(an) yayılır (an o an): okur 19:00'dan hemen önce bitirdiyse
// günü, sonraki 5 dakikalık tik yeni okuma gününe geçmeden kaydedilir. Uyku yüzünden geç tetiklense de an devirden
// öncedir (o günün değerlendirmesi). Vadesi geçmiş devir her rapordan önce yayılır (denetle, iste, bekleyen, kapanis):
// uykudan uyanınca ilk olay bir rapor isteği olsa da biten günün kaydı rapordan önce kuyruğa girer (aynı kuyruk:
// VeriVekili), rapor onu kuru yazmaz.
//
// Sanal saat kipi (sınamalar): saat verilirse QTimer kurulmaz; denetle() elle çağrılır.

#include "cekirdek/orman/OrmanRaporu.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <optional>

namespace kelam {

class Ayarlar;
class VeriVekili;

class OrmanRaporcu : public QObject {
    Q_OBJECT
public:
    static constexpr int ARALIK_MS = 5 * 60 * 1000;
    static constexpr int CANLI_ARALIK_MS = 2 * 60 * 1000;
    static constexpr int DEVIR_PAYI_MS = 2000;
    // Okuma durumu değişimleri bu süre içinde birleşir (pencereler arasında hızla gidip gelme tek durum isteği).
    static constexpr int DURUM_GECIKMESI_MS = 2000;

    explicit OrmanRaporcu(QObject* ebeveyn = nullptr);
    explicit OrmanRaporcu(std::function<qint64()> saat, QObject* ebeveyn = nullptr);

    // Uygulamadaki zincir (main.cpp; tst_kayit_sunucu da bunu kullanır). vekil bu nesneden uzun yaşar.
    void bagla(VeriVekili* vekil);
    void baslat();    // acilis isteği; 5 dakikalık ve devir zamanlayıcıları kurulur
    void durdur();    // bundan sonra istek üretilmez
    void hazirAyarla(bool hazir);   // VeriVekili::ormanHazir
    void kitapAcildi();
    void kitapKapandi();
    void baglandi();
    void planlarDegisti();
    void kapanis();   // kapanis isteği (hazırsa) ve durdur
    // Canlı durum: okuyucunun şu anki okuması (yoksa okunmuyor) ve okuma durumunun değiştiği bildirimi.
    void canliKaynakAyarla(std::function<std::optional<CanliOkuma>()> kaynak) { kaynak_ = std::move(kaynak); }
    void okumaDegisti();
    // Ayarlar: "Notlarımı sorumlumla paylaş" ve "Şu an okuduğum kitabı paylaş". Değişince baglandi isteği.
    void paylasimAyarla(bool notPaylasimi, bool canliPaylasim);
    // Hesap onayı güncel mi (Ayarlar.hesapOnaySurumu >= HesapOnayiMetinleri::SURUM). Değilken hiçbir istek çıkmaz.
    void onayAyarla(bool guncel);
    // Ayarlar'ı izler: paylasimAyarla ve onayAyarla şimdi ve her değişiklikte (main.cpp).
    void ayarlariIzle(Ayarlar* ayarlar);
    // Vadesi gelen 5 dakikalık tiki ve devir kaydını üretir (gerçek kipte QTimer çağırır).
    void denetle();
    std::optional<QString> bekleyen() const { return bekleyen_; }

signals:
    void raporla(const kelam::RaporIstegi& istek);
    void gunKaydi(qint64 an);

private:
    void iste(const QString& neden, bool canliZorla = false);
    void bekle(const QString& neden);   // hazır ya da onay yokken: tek bekleyen
    void bekleyeniGonder();             // hazır ve onaylıysa bekleyen rapor
    // liveData eklenecekse onu döndürür ve son bildirilen okumayı günceller (sınıf açıklamasındaki kural).
    std::optional<QJsonObject> canliHazirla(const QString& neden, bool zorla, bool kapaniyor = false);
    void gonder(const QString& neden, std::optional<QJsonObject> canli, bool yalnizDurum);
    void devirDenetle(qint64 t);   // vadesi geçmişse gunKaydi(devir anı), bir kez
    qint64 simdi() const;
    qint64 sonrakiDevir(qint64 sonra) const;   // sonra'dan büyük ilk (19:00 − DEVIR_PAYI_MS), yerel saat
    void kur();

    std::function<qint64()> saat_;
    bool sanal_ = false;
    QTimer tik_, devir_;
    bool calisiyor_ = false;
    bool hazir_ = false;
    std::optional<QString> bekleyen_;
    qint64 sonrakiTik_ = 0;
    qint64 sonrakiDevir_ = 0;
    // Canlı durum.
    QTimer canliTik_;
    std::function<std::optional<CanliOkuma>()> kaynak_;
    std::optional<QString> bildirilenOkuma_;   // son liveData'daki okunan kitap (reading null ise yok)
    qint64 sonrakiCanli_ = 0;
    QTimer durumTik_;
    std::optional<qint64> durumVadesi_;   // birleşen okuma durumu değişiminin bildirileceği an
    bool kitapAcik_ = false;
    bool notPaylasimi_ = true;
    bool canliPaylasim_ = false;
    bool onay_ = false;
};

} // namespace kelam
