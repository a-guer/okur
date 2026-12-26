#pragma once

// "Okuma sürelerimi paylaş" ve "Hata özetlerini gönder" (kayıt tasarımı §5; telefonun HesapDeposu'ndaki kayit_* ile aynı kurallar).
// Seçim hesabındır: çıkışta kalır, başka hesaba geçmez, ikisi de kapalı başlar. Ayarlar kurar ve saklar. GUI iş parçacığı
// değiştirir; gönderici (KayitGonderici) her istekten hemen önce bakar ve biten silmeyi kendi iş parçacığından yazar.

#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>

#include <array>
#include <functional>

namespace kelam {

enum class KayitTuru { Sure, Hata };
inline constexpr std::array KAYIT_TURLERI{KayitTuru::Sure, KayitTuru::Hata};
// Sunucunun gelen kutusu yanıtındaki "yetenek" adı.
inline QString kayitYetenegi(KayitTuru tur)
{
    return tur == KayitTuru::Sure ? QStringLiteral("sure1") : QStringLiteral("hata1");
}

struct KayitAnahtari {
    bool acik = false;
    int kapatma = 0;   // kaç kez kapatıldı ya da silme istendi
    int silinen = 0;   // sunucudan silindiğindeki kapatma: ikisi farklıysa sunucudakiler silinecektir (yeniden açılmış olsa da)
    bool operator==(const KayitAnahtari&) const = default;
};

struct KayitIzni {
    int sorulan = 0;     // yanıtlanan onay sürümü (KayitOnayiMetinleri::SURUM)
    int kapatilan = 0;   // pencere yanıtlanmadan kaç kez kapatıldı
    KayitAnahtari sure, hata;
    const KayitAnahtari& anahtar(KayitTuru tur) const { return tur == KayitTuru::Sure ? sure : hata; }
    KayitAnahtari& anahtar(KayitTuru tur) { return tur == KayitTuru::Sure ? sure : hata; }
    bool operator==(const KayitIzni&) const = default;
};

class KayitIzinleri {
public:
    static constexpr int KAPATMA_AZAMI = 3;
    // Değiştiren iş parçacığında çağrılır; döner: diske yazıldı.
    using Yazici = std::function<bool(const QString& hesap, const KayitIzni& izin)>;

    explicit KayitIzinleri(QHash<QString, KayitIzni> saklananlar = {}, Yazici yazici = {});

    KayitIzni izin(const QString& hesap) const;
    bool acik(const QString& hesap, KayitTuru tur) const { return izin(hesap).anahtar(tur).acik; }
    // Pencere bu hesaba gösterilsin mi: yanıtlamadı, KAPATMA_AZAMI kez kapatmadı ve bu açılışta kapatmadı.
    bool sorulmali(const QString& hesap) const;

    // "Tamam": anahtarların o anki hâli seçimdir. Bir daha sorulmaz.
    void yanitla(const QString& hesap, bool sure, bool hata);
    // Yanıtlanmadan kapatıldı (Esc, dışarı basmak): anahtarlar kapalı kalır, sonraki açılışta yeniden sorulur.
    void kapatildi(const QString& hesap);
    // Ayarlar'daki anahtar; seçim yapan hesaba pencere sorulmaz. Kapatmak hemen, açmak ancak diske yazılınca geçerlidir: yazılamayan
    // açma kapalı kalır.
    void paylas(const QString& hesap, KayitTuru tur, bool acik);
    // "Sunucudaki kayıtlarımı sil": anahtara ve pencereye dokunmaz.
    void silmeIste(const QString& hesap, KayitTuru tur);
    bool silinecek(const QString& hesap, KayitTuru tur) const;
    // kapatma: isteğin öncesindeki; o sürerken yeniden istenen silme beklemede kalır.
    void silindi(const QString& hesap, KayitTuru tur, int kapatma);

    // Okurun son seçimi diske yazılamadı (disk dolu): kaydetmeyiDene ya da hesabın sonraki yazımı başarana dek.
    bool kaydedilemedi(const QString& hesap, KayitTuru tur) const;
    void kaydetmeyiDene();
    // kaydedilemedi değişince, değiştiren iş parçacığında ve kilit altındayken çağrılır; boş işlev bırakır.
    void dinle(std::function<void()> dinleyici);

private:
    void degistir(const QString& hesap, const QList<KayitTuru>& secilen, const std::function<void(KayitIzni&)>& is);
    void sonucuIsle(const QString& hesap, const QList<KayitTuru>& secilen, bool yazildi);

    QMutex yazim_;   // yazici_'ye verilen hâller değişme sırasıyla gider
    mutable QMutex kilit_;
    QHash<QString, KayitIzni> izinler_;
    QHash<QString, QList<KayitTuru>> kaydedilemeyen_;   // hesap → seçimi bekleyen anahtarlar (yalnız iç durumsa boş)
    QString buAcilistaKapatan_;
    std::function<void()> dinleyici_;   // yazim_ altında
    const Yazici yazici_;
};

} // namespace kelam
