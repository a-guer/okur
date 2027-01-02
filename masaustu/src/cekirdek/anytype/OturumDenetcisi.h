#pragma once

// Oturum kilidinin durum makinesi (tasarım §5.5): bir cihazın, paylaşılan oturum kaydı (OturumKaynagi) üzerinden
// "kaydeden" ya da "kaydetmeyen" olmasını yürütür. Saat ve kaynak dışarıdan verilir (motorlu sınamada iki cihaz,
// aynı kayıt nesnesine iki ayrı denetçiyle yazar). Tek iş parçacığında kullanılır; her tik() kaynağı okur, karar verir,
// gerekirse yazar. Çağıran tik()'i kaydeden cihazda ~5 sn'de bir (nabız yazımı kendiliğinden 30 sn'de bir),
// bekleyen cihazda 2 sn'de bir çalıştırır (aralik()).

#include "cekirdek/anytype/OturumKilidi.h"

#include <QString>

#include <functional>
#include <optional>

namespace kelam::anytype {

// Paylaşılan oturum kaydı. Okuma: kayıt nesnesi henüz yoksa boş kayıt; okunamazsa nullopt (*hata dolar).
class OturumKaynagi {
public:
    virtual ~OturumKaynagi() = default;
    virtual std::optional<OturumKaydi> oku(QString* hata) = 0;
    virtual bool yaz(const OturumKaydi& kayit, QString* hata) = 0;
};

class OturumDenetcisi {
public:
    enum class Durum {
        Serbest,       // kaydeden (oturum bizde ya da henüz belli değil/çevrimdışı)
        Kaydetmiyor,   // başka cihazda canlı oturum var
        Bekleniyor,    // o cihazdan kapanmasını istedik
        YanitYok,      // istek 60 sn yanıtsız
        Kapatiliyor,   // bu cihazdan kapanması istendi: uyarı süresi (bekleyen yazımlar bitirilir)
        Belirsiz       // henüz başarılı bir tik olmadı (kayıt okunamadı/nesne hazır değil): Anytype'a yazılmaz
    };
    struct Ayar {
        QString cihaz;
        QString ad;
        qint64 acilis = 0;
        std::function<qint64()> saat;   // ms (epoch)
        std::function<void(int)> bekle;  // ms; boşsa iş parçacığı uyur (birak() yeniden denemesi)
    };
    // birak(): kayıt okunamaz/yazılamazsa kısa aralıkla yeniden denenir.
    static constexpr int BIRAK_DENEME = 2;
    static constexpr int BIRAK_ARA_MS = 500;
    struct Sonuc {
        bool durumDegisti = false;
        bool kaydetmeBasladi = false;   // kaydetmeyen/bekleyen durumdan oturum alındı: konum hemen yazılmalı
        bool kapanmaBasladi = false;    // Kapatiliyor'a girildi
    };

    OturumDenetcisi(Ayar ayar, OturumKaynagi& kaynak);

    // Kaynağı okur, karar verir, uygular (Al: yazar; Surdur: sahipsek nabız zamanı geldiyse yazar).
    Sonuc tik(bool agVar);
    // "O cihazı kapat": yalnız Kaydetmiyor ve YanitYok iken (istek yazılır → Bekleniyor). Bilinen sınır: kayıt tek
    // özellik olarak oku-değiştir-yaz yapılır (atomik değildir). Sahip aynı anda nabız yazarsa biri öbürünü ezebilir:
    // ezilen istek kaybolur ve bu cihaz 60 sn sonra YanitYok'a düşer (kullanıcı yeniden "O cihazı kapat" ya da
    // "Yine de burada kaydet" der); iki yazıcı oluşmaz.
    Sonuc kapatmaIste();
    // "Yine de burada kaydet": Bekleniyor/YanitYok/Kaydetmiyor iken oturumu alır (kayıtta kendi isteğimiz kalır: eski
    // cihaz uyanınca oturumunun alındığını bundan anlar).
    Sonuc yineDeKaydet();
    // Kapanışta: kayıt hâlâ bizimse oturumu bırakır (boş kayıt); başkasınınsa dokunmaz. Okuma/yazma hatasında
    // BIRAK_DENEME kez, BIRAK_ARA_MS arayla dener; günlüğe yalnız hatanın türü yazılır. Bırakılamazsa false döner ve
    // sahiplik sürer: bundan sonra nabız yazılmaz (kayıt 2 dk'da ölür), Kapatılıyor'daki her tik ve kapanış
    // (servis kapatIc) bırakmayı yeniden dener.
    bool birak();
    // Kapanış uyarısı sürerken denetçi yeniden kurulduysa (motor yeniden başladı): Kapatılıyor'da sürer; sahiplik ve
    // isteyenin adı önceki denetçiden gelir. Karar yeniden verilmez (kendi canlı kaydını görüp "Al" deyip isteği silmez).
    void kapanistaSurdur(bool sahip, const QString& isteyenAd);

    Durum durum() const { return durum_; }
    // Yerel kullanıcı verisi yazılır mı (yerel kapı; Belirsiz'de açık: Karar P10, veri yerelde yitmez)? Kapatılıyor'da
    // yalnız oturum hâlâ bizdeyse: zorla alındıysa (yine de burada kaydet) eski cihaz uyarı ve kapanış süresince yerel
    // veriye de yazmaz (konum/okuma oturumu yeni cihazınkini HLC ile ezmesin).
    bool kaydediyor() const
    {
        return durum_ == Durum::Serbest || (durum_ == Durum::Kapatiliyor && !devralindi_) || durum_ == Durum::Belirsiz;
    }
    // Kapatılıyor'da oturum başka cihaza geçti mi.
    bool devralindi() const { return durum_ == Durum::Kapatiliyor && devralindi_; }
    // Anytype'a (kuyruktaki işlerle) yazılır mı? Serbest'te evet; Kapatiliyor'da yalnız oturum başkasına geçmediyse
    // (devralındıysa hiçbir şey yazılmaz); Belirsiz'de hayır (başka cihazın yazıp yazmadığı bilinmiyor).
    bool anytypeYazabilir() const
    {
        return durum_ == Durum::Serbest || (durum_ == Durum::Kapatiliyor && !devralindi_);
    }
    bool sahip() const { return sahip_; }
    // Kaydetmeyen kipte oturumu tutan cihazın adı; Kapatiliyor'da kapanmayı isteyenin adı.
    QString baskaCihazAdi() const { return baskaAd_; }
    // Önerilen sonraki tik aralığı (ms).
    int aralik() const;
    const QString& cihaz() const { return ayar_.cihaz; }
    // Kayıtta görülmüş bütün cihazların (bu cihaz dahil) adları: kurulum kimliği → ad.
    const QMap<QString, QString>& adlar() const { return adlar_; }

private:
    qint64 simdi() const { return ayar_.saat(); }
    bool al(bool devirIsareti, Sonuc* s);
    void durumAyarla(Durum d, Sonuc* s);
    std::optional<OturumKaydi> oku(QString* hata);       // kaynaktan; adları öğrenir
    bool yaz(OturumKaydi k, QString* hata);              // bilinen adlarla

    Ayar ayar_;
    OturumKaynagi& kaynak_;
    Durum durum_ = Durum::Belirsiz;
    bool devralindi_ = false;   // Kapatiliyor: kayıt artık başka cihazın (yine de burada kaydet); yazım yok
    bool birakIstendi_ = false; // birak() çağrıldı: nabız yazılmaz; bırakılamadıysa tik yeniden dener
    NabizIzleyici izleyici_;
    bool sahip_ = false;
    QString baskaAd_;
    qint64 sonNabiz_ = 0;
    std::optional<OturumKaydi> sonKayit_;
    QMap<QString, QString> adlar_;
};

}  // namespace kelam::anytype
