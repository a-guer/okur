#pragma once

// İndirilen Kitaplarım paketinin denetimi: paket biçimi sürümü ve her bölümün metninin sunucunun yazdığı
// SHA-256 özetiyle (meta.metinOzetleri) aynı olup olmadığı. Aynı olmayan metin, kayıtlı konumların
// (bölüm sırası + ofset) başka bir yere kaymasına yol açacağından kitap açılmaz.

#include <QJsonObject>
#include <QPair>
#include <QString>

namespace kelam {

class Kulliyat;

// Bu uygulamanın okuduğu en yeni paket biçimi (meta.bicimSurumu). 2: resim, tablo, liste, alıntı, bağlantı, sayfa işareti
// (Aşama 2); 3: PDF'in büyüyen paketi: bekleyen bölüm, sayfa işaretinin kaynak sayfası ve denetimi (Aşama 3). 1 ve 2
// açılmaya devam eder. Android KitapPaketDenetimi.kt ile aynı.
inline constexpr int DESTEKLENEN_BICIM_SURUMU = 3;

enum class PaketDenetimi {
    Tamam,
    Eksik,             // dosya ya da bölüm okunamıyor
    YeniSurumGerekli,  // meta.bicimSurumu bu uygulamanın bildiğinden büyük
    MetinUyusmuyor,    // bir bölümün metin özeti sunucununkiyle aynı değil
};

// Diskteki paketi denetler (önce önbelleği düşürür). `ayrinti` (varsa) başarısızlıkta Türkçe bir açıklama alır.
// v3'ün bekleyen bölümü (`bolumDurumu "bekliyor"`, özeti null) atlanır: metni yoktur, hazır olunca paket yeniden iner.
// v3'te hazır bölümün özeti yoksa, bekleyen bölüm özet taşıyorsa ya da `bolumDurumu` bölüm sayısını tutmuyorsa
// MetinUyusmuyor (bölümler okunmadan). Fırlatmaz.
PaketDenetimi kitaplarimPaketiniDenetle(const Kulliyat& kulliyat, const QString& kimlik, QString* ayrinti = nullptr);

// Büyüme kuralı (paket v3; Android `paketBuyudu`): yeni pakette, eskide hazır olan her bölümün metin özeti
// (`metinOzetleri[i]`) aynıysa paket "büyümüştür": yayımlanmış bölümlerin metni ve sırası değişmedi, açık kitap kapanmaz,
// notların ofsetleri geçerli kalır (R14 yalnız bu tutmazsa uygulanır). Bölüm sayısı azalamaz; eskide bekleyen bölümün
// (özeti dize değil) yenide ne olduğu önemsizdir. Yalnız büyüyen paket (iki meta da `bolumDurumu` dizisi taşır)
// büyüyebilir: EPUB/TXT'nin yeni dönüştürmesi metni aynı olsa da büyüme sayılmaz. Bağımsız değişkenler `book.json`'ın
// `meta`'sıdır.
bool paketBuyudu(const QJsonObject& eskiMeta, const QJsonObject& yeniMeta);

// Kurulu paketin (`<kok>/<kimlik>/book.json`) `meta`'sı; paket, dosya ya da meta yoksa, dosya 8 MiB'tan büyükse ya da
// okunamıyorsa boş. Bağ izlenmez.
QJsonObject kuruluPaketMetasi(const QString& kok, const QString& kimlik);

// S20 başlık üstünlüğü: eklenen kitabın gösterilecek (başlık, yazar)'ı. Eşitleme kaydının başlığı doluysa kaydınki
// (kişinin düzenlediği ya da kitabın kendi bilgisi, sunucu verir); boşsa kurulu paketin `meta.title/author`'ı (ikisi
// birlikte; Kulliyat::kitap ile aynı kural). Paket yoksa ya da okunamıyorsa boş çift. Kayıt başlığı boşken diske dokunur
// (book.json, kuruluPaketMetasi); fırlatmaz. Raf, arama ve Notlar bunu kullanır; okuma ekranı Kulliyat::kitap'ı.
QPair<QString, QString> kitaplarimKunyesi(const QString& kok, const QString& kimlik, const QString& kayitBasligi,
                                          const QString& kayitYazari);

} // namespace kelam
