#pragma once

// Programın hata dosyası (kayıt tasarımı A1–A5; telefonun HataGunlugu.kt'siyle aynı satır biçimi ve özet): <veriDizini>/kayit/
// hata.jsonl + hata.1.jsonl, her biri en çok 128 KB; 14 günden eski satır silinir. Her zaman açıktır; okurun "Hata özetlerini
// gönder" anahtarı yalnız göndermeyi yönetir.
//
// Yazılanlar: zaman, sürüm, sabit kod, hatanın türü (istisna sınıfı ya da ileti kategorisi) ve yeri (`Dosya.cpp:satır`;
// çökmede modüle göre adres). İletinin ve istisnanın metni hiç okunmaz: kitap metni, not, kelime, ad, yol, adres ve belirteç bu
// yoldan yazılamaz. Dosyaya yalnız yazıcı iş parçacığı dokunur; yazan işlevler bekletmez, sırada 64 hata varken yenisi düşer.
// Aynı hata 10 dakikada bir satırdır, aradakiler sayılır. Zamanlayıcı yoktur.
//
// Gönderme izni hesabındır: her satır, hatanın olduğu andaki hesabın izini taşır ve özeti yalnız o hesapla gider. Oturum yokken
// olan hata hiç gitmez. Dosya hesap değişince silinmez. İz, telefondaki gibi hesap kodunun özetidir (kod yazılmaz; çökme işleyicisi de okuyabilsin
// diye tek sayıdır). Hesap açılışta geç okunur: o ana dekiler, önceki açılışın çökmesi de, ilk belirlenen hesabın sayılır
// (hesap ancak belirlendikten sonra değişebilir).

#include "cekirdek/ArkaYazici.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QtLogging>

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <source_location>
#include <utility>

class QJsonObject;

namespace kelam {

// Hatanın yakalandığı iş. Uyari ve Kritik: Qt'nin ileti işleyicisinden gelenler.
enum class HataKodu { Cokme, Uyari, Kritik, Acilis, Esitleme, Kutuphane, Hesap, Ayar, Okuyucu, Sozluk, Bildirim };

// Hatadan önce ne yapıldığını anlatan sabit kodlar (1–63; çökme dosyasında sayıyla durur, sıraları değişmez).
enum class Iz : quint8 { OneGeldi = 1, ArkayaGecti, OkuyucuAcildi, TdvAcildi, EsitlemeBitti, BildirimBitti };

// Bir hatanın özeti (tasarım §6 `hata_ozetleri`): aynı kod, tür, yer ve sürüm tek özettir. Metin alanları yalnız
// [A-Za-z0-9_.$:<>|+-] taşır; bilinmeyen değer "-". yer en çok 5 parçadır, `|` ile ayrılır, parça başına en çok 120 karakter; iz
// kodları `>` ile ayırır, sonuncusu en yenidir, toplamı 120'yi aşmaz. sayi cihazdaki dosyada kalan toplamdır.
struct HataOzeti {
    QString imza, surum, kod, tur, yer, iz;
    bool cokme = false;
    qint64 ilk = 0;
    qint64 son = 0;
    qint64 sayi = 0;
    bool operator==(const HataOzeti&) const = default;
};

class HataGunlugu {
public:
    static constexpr qint64 DOSYA_AZAMI = 128 * 1024;
    static constexpr int SATIR_AZAMI = 1024;
    static constexpr int SIRA_AZAMI = 64;
    static constexpr qint64 SIKLIK_MS = 10 * 60 * 1000;
    static constexpr qint64 GUN_MS = 24LL * 60 * 60 * 1000;
    static constexpr qint64 OMUR_MS = 14 * GUN_MS;

    explicit HataGunlugu(QString dizin, const QString& surum, std::function<qint64()> saat = {},
                         std::shared_ptr<ArkaYazici> yazici = {});
    ~HataGunlugu();
    HataGunlugu(const HataGunlugu&) = delete;
    HataGunlugu& operator=(const HataGunlugu&) = delete;

    // Yakalanan istisna: yalnız sınıfının adı ve yakalandığı satır. Beklemez.
    void yaz(HataKodu kod, const std::exception& hata,
             const std::source_location& yer = std::source_location::current());
    // Qt iletisi: uyarı ve üstünün kategorisi, dosyası, satırı (metni parametre bile değildir). Ötekiler yok sayılır. Beklemez.
    void ileti(QtMsgType tur, const QMessageLogContext& baglam);

    // Üst üste aynı kod bir kez durur. Kilitsizdir.
    void iz(Iz iz);
    // Son 10 iz, 6'şar bit, en yenisi düşük bitlerde (çökme işleyicisi okur).
    const std::atomic<quint64>* izler() const { return &izler_; }

    // Oturumdaki hesap belirlendi ya da değişti; oturum yoksa boş. Beklemez.
    void hesapAyarla(const QString& hesap);
    const std::atomic<quint64>* hesapIzi() const { return &hesap_; }

    // Önceki açılışın çökme kayıtlarını (cokme::kur'un dosyası) satıra çevirir ve dosyayı siler. Beklemez.
    void cokmeleriAl(const QString& dosya);

    // Hesabın son gönderiminden sonra yeniden olmuş hatalarının özetleri, yeniden eskiye; öntanımlı enCok sunucunun bir istekte aldığı
    // kadardır, kalanı sonraki çağrıda gelir. Bekler: GUI iş parçacığından çağrılmaz.
    QList<HataOzeti> ozetler(const QString& hesap, int enCok = 20);
    // ozetler()'den alınan imzalar sunucuya ulaştı. Aradan sonra yeniden olan hata yine bekler. Bekler.
    void gonderildi(const QString& hesap, const QStringList& imzalar);

    // Sıradakiler ve aradaki sayılar dosyaya geçer (program kapanırken). Bekler.
    void bosalt();

private:
    struct Olay {
        qint64 an = 0;
        quint64 hesap = 0;
        QString surum, kod, tur, yer, iz;
        bool cokme = false;
        qint64 sayi = 1;
        QString imza() const;
        std::pair<quint64, QString> anahtar() const { return {hesap, imza()}; }
    };
    struct Pencere {
        Olay olay;   // an: son yazılan satırınki
        qint64 bekleyen = 0;
        qint64 son = 0;
    };
    struct Toplam;

    void sirala(HataKodu kod, const QString& tur, const QString& yer);
    void arkada(std::function<void()> is);
    void arkadaBekle(const std::function<void()>& is);

    // Yalnız yazıcı iş parçacığında:
    void isle(Olay o);
    void bekleyenleriYaz();
    void yazBekleyen(Pencere& p);
    void olayEkle(const Olay& o);
    void ekle(const QJsonObject& satir);
    void sahipsizleriVer(quint64 hesap);
    void temizle();
    // Süzgecin boş döndürdüğü satır silinir; hiçbiri değişmezse dosyaya dokunulmaz.
    void satirlariSuz(const std::function<QByteArray(const QByteArray&)>& suzgec);
    QList<Toplam> oku(quint64 hesap) const;

    const QString dizin_, dosya_, eskiDosya_;
    const QString surum_;
    const std::function<qint64()> saat_;
    std::atomic<int> sirada_ = 0;
    std::atomic<quint64> izler_ = 0;
    std::atomic<quint64> hesap_ = 0;   // 0: daha belirlenmedi

    // Yazıcı iş parçacığında:
    QMap<std::pair<quint64, QString>, Pencere> pencereler_;   // son yazılan hatalar (hesap, imza)
    quint64 ilkHesap_ = 0;   // hesap belirlenirken sırada kalmış, izi 0 olan hatalar da onundur
    std::optional<qint64> temizlendi_;
    bool sonuDenetlendi_ = false;
    QMap<std::pair<quint64, QString>, qint64> sonOzetler_;   // son ozetler()'in verdiği sayılar: gonderildi() o ana dek olanları işaretler

    std::shared_ptr<ArkaYazici> yazici_;
};

// Sürecin günlüğüne her yerden ulaşan kapı. Yalnız main.cpp açar (tek süreç kilidinden sonra); açılmadığı süreçte (ekran
// görüntüsü kipi, ikinci Okur, sınamalar) bütün çağrılar boştur.
namespace HataKaydi {

// Günlüğü, Qt ileti işleyicisini (öncekine zincirli: stderr çıktısı değişmez) ve çökme yakalayıcıyı kurar.
void ac(const QString& dizin, const QString& surum);
// Program kapanıyor: sıradakiler yazılır, sonraki çağrılar boştur. Çökme yakalayıcı süreç bitene dek kurulu kalır.
void kapat();
HataGunlugu* gunluk();
void yaz(HataKodu kod, const std::exception& hata, const std::source_location& yer = std::source_location::current());
void iz(Iz iz);
void hesapAyarla(const QString& hesap);

} // namespace HataKaydi

} // namespace kelam
